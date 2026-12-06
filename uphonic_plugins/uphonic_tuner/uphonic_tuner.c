#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "upl.h"

#define TUNER_TARGET_RATE 11025.0
#define TUNER_RING_SIZE 4096
#define TUNER_WINDOW 1536
#define TUNER_TAU_MAX 512
#define TUNER_TAU_MIN 4
#define TUNER_YIN_THRESHOLD 0.15f
#define TUNER_GATE_RMS 0.003f
#define TUNER_HOLD_FRAMES 30
#define TUNER_STALE_FRAMES 15
#define TUNER_IN_TUNE_CENTS 5.0f
#define TUNER_METER_RANGE 50.0f

enum
{
	TUNER_PARAM_REFERENCE,
	TUNER_PARAM_COUNT
};

static const Upl_ParamInfo tuner__params[TUNER_PARAM_COUNT] = {
	[TUNER_PARAM_REFERENCE] = { .name = "Reference A4", .unit = "Hz", .min = 415.0, .max = 466.0, .default_value = 440.0, .flags = UPL_PARAM_STEPPED }
};

static const char *const tuner__features[] = { "audio-effect", "analyzer", "utility", "stereo", NULL };

static const char *const tuner__note_names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

typedef struct
{
	float ring[TUNER_RING_SIZE];
	_Atomic uint32_t write_count;
	_Atomic float decimated_rate;

	uint32_t decimation;
	uint32_t decimation_phase;
	float lowpass_coeff;
	float lowpass[2];

	float window[TUNER_WINDOW];
	float yin[TUNER_TAU_MAX + 1];
	uint32_t last_read_count;
	uint32_t stale_frames;
	uint32_t hold_frames;
	float smoothed_midi;
	float frequency;
	bool has_pitch;
}
Tuner;

typedef struct
{
	char note[8];
	char octave[8];
	char cents_text[24];
	char frequency_text[24];
	float cents;
	bool active;
}
Tuner_Display;

static void *tuner__create(Upl_Plugin *plugin)
{
	(void)plugin;
	Tuner *tuner = (Tuner *)calloc(1, sizeof(Tuner));
	if (!tuner)
		return NULL;

	tuner->decimation = 4;
	atomic_init(&tuner->write_count, 0);
	atomic_init(&tuner->decimated_rate, 0.0f);
	return tuner;
}

static void tuner__destroy(Upl_Plugin *plugin)
{
	free(upl_user_data(plugin));
}

static void tuner__activate(Upl_Plugin *plugin, double sample_rate, uint32_t max_frame_count)
{
	(void)max_frame_count;
	Tuner *tuner = (Tuner *)upl_user_data(plugin);
	if (!tuner)
		return;

	const double decimation = fmax(1.0, floor(sample_rate / TUNER_TARGET_RATE + 0.5));
	const double decimated_rate = sample_rate / decimation;
	const double cutoff = decimated_rate * 0.35;

	tuner->decimation = (uint32_t)decimation;
	tuner->decimation_phase = 0;
	tuner->lowpass_coeff = (float)(1.0 - exp(-2.0 * M_PI * cutoff / sample_rate));
	tuner->lowpass[0] = 0.0f;
	tuner->lowpass[1] = 0.0f;
	atomic_store(&tuner->decimated_rate, (float)decimated_rate);
}

static void tuner__process(Upl_Plugin *plugin, const Upl_AudioBlock *block)
{
	Tuner *tuner = (Tuner *)upl_user_data(plugin);

	for (uint32_t c = 0; c < block->output_channels; c++)
	{
		const float *input = c < block->input_channels ? block->inputs[c] : (block->input_channels > 0 ? block->inputs[0] : NULL);
		float *output = block->outputs[c];
		for (uint32_t i = 0; i < block->frame_count; i++)
			output[i] = input ? input[i] : 0.0f;
	}

	if (!tuner || block->input_channels == 0)
		return;

	const float channel_scale = 1.0f / (float)block->input_channels;
	uint32_t write_count = atomic_load_explicit(&tuner->write_count, memory_order_relaxed);

	for (uint32_t i = 0; i < block->frame_count; i++)
	{
		float sample = 0.0f;
		for (uint32_t c = 0; c < block->input_channels; c++)
			sample += block->inputs[c][i];
		sample *= channel_scale;

		tuner->lowpass[0] += tuner->lowpass_coeff * (sample - tuner->lowpass[0]);
		tuner->lowpass[1] += tuner->lowpass_coeff * (tuner->lowpass[0] - tuner->lowpass[1]);

		if (++tuner->decimation_phase < tuner->decimation)
			continue;

		tuner->decimation_phase = 0;
		tuner->ring[write_count % TUNER_RING_SIZE] = tuner->lowpass[1];
		write_count++;
	}

	atomic_store_explicit(&tuner->write_count, write_count, memory_order_release);
}

static float tuner__interpolate(const float *curve, uint32_t tau)
{
	const float s0 = curve[tau - 1];
	const float s1 = curve[tau];
	const float s2 = curve[tau + 1];
	const float denominator = s0 - 2.0f * s1 + s2;
	const float offset = fabsf(denominator) > 1e-9f ? 0.5f * (s0 - s2) / denominator : 0.0f;
	return (float)tau + fmaxf(-1.0f, fminf(1.0f, offset));
}

static float tuner__detect(Tuner *tuner, float sample_rate)
{
	const float *x = tuner->window;
	const uint32_t width = TUNER_WINDOW - TUNER_TAU_MAX;

	float energy = 0.0f;
	for (uint32_t i = 0; i < TUNER_WINDOW; i++)
		energy += x[i] * x[i];
	if (sqrtf(energy / (float)TUNER_WINDOW) < TUNER_GATE_RMS)
		return 0.0f;

	tuner->yin[0] = 1.0f;
	float running = 0.0f;
	for (uint32_t tau = 1; tau <= TUNER_TAU_MAX; tau++)
	{
		float sum = 0.0f;
		for (uint32_t i = 0; i < width; i++)
		{
			const float d = x[i] - x[i + tau];
			sum += d * d;
		}
		running += sum;
		tuner->yin[tau] = running > 0.0f ? sum * (float)tau / running : 1.0f;
	}

	uint32_t best = 0;
	for (uint32_t tau = TUNER_TAU_MIN; tau < TUNER_TAU_MAX; tau++)
	{
		if (tuner->yin[tau] >= TUNER_YIN_THRESHOLD)
			continue;

		while (tau + 1 < TUNER_TAU_MAX && tuner->yin[tau + 1] < tuner->yin[tau])
			tau++;
		best = tau;
		break;
	}

	if (best == 0)
		return 0.0f;

	float period = tuner__interpolate(tuner->yin, best);
	for (float periods = 2.0f; ; periods *= 2.0f)
	{
		const uint32_t center = (uint32_t)lroundf(period * periods);
		if (center + 2 > TUNER_TAU_MAX)
			break;

		uint32_t refined = center;
		if (tuner->yin[center - 1] < tuner->yin[refined])
			refined = center - 1;
		if (tuner->yin[center + 1] < tuner->yin[refined])
			refined = center + 1;
		period = tuner__interpolate(tuner->yin, refined) / periods;
	}

	return sample_rate / period;
}

static void tuner__analyze(Upl_Plugin *plugin, Tuner *tuner)
{
	const uint32_t write_count = atomic_load_explicit(&tuner->write_count, memory_order_acquire);
	const float sample_rate = atomic_load(&tuner->decimated_rate);
	float frequency = 0.0f;

	if (write_count == tuner->last_read_count)
		tuner->stale_frames++;
	else
		tuner->stale_frames = 0;
	tuner->last_read_count = write_count;

	if (write_count >= TUNER_WINDOW && sample_rate > 0.0f && tuner->stale_frames < TUNER_STALE_FRAMES)
	{
		const uint32_t start = write_count - TUNER_WINDOW;
		for (uint32_t i = 0; i < TUNER_WINDOW; i++)
			tuner->window[i] = tuner->ring[(start + i) % TUNER_RING_SIZE];
		frequency = tuner__detect(tuner, sample_rate);
	}

	if (frequency <= 0.0f)
	{
		if (tuner->hold_frames > 0)
			tuner->hold_frames--;
		else
			tuner->has_pitch = false;
		return;
	}

	const float reference = (float)upl_param(plugin, TUNER_PARAM_REFERENCE);
	const float midi = 69.0f + 12.0f * log2f(frequency / reference);

	if (!tuner->has_pitch || fabsf(midi - tuner->smoothed_midi) > 0.5f)
		tuner->smoothed_midi = midi;
	else
		tuner->smoothed_midi += 0.3f * (midi - tuner->smoothed_midi);

	tuner->frequency = reference * exp2f((tuner->smoothed_midi - 69.0f) / 12.0f);
	tuner->has_pitch = true;
	tuner->hold_frames = TUNER_HOLD_FRAMES;
}

static Leaf_Color tuner__mix(Leaf_Color a, Leaf_Color b, float t)
{
	return (Leaf_Color) {
		(uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t),
		(uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t),
		(uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t),
		(uint8_t)((float)a.a + ((float)b.a - (float)a.a) * t)
	};
}

static void tuner__draw_centered(float cx, float y, const char *text, int32_t font_size, Leaf_Color color)
{
	const Leaf_Dimensions size = upl_measure_text(text, (uint32_t)strlen(text), font_size, UPL_DEFAULT_FONT);
	upl_draw_text(cx - size.width * 0.5f, y, text, font_size, UPL_DEFAULT_FONT, color);
}

static void tuner__display_draw(Leaf_BoundingBox box, void *user_data)
{
	const Tuner_Display *display = (const Tuner_Display *)user_data;
	const Upl_Theme *theme = upl_theme();
	const float scale = upl_scale();
	const Leaf_Color in_tune = { 92, 214, 128, 255 };
	const float abs_cents = fabsf(display->cents);
	const Leaf_Color state_color = !display->active ? theme->text_dim : abs_cents <= TUNER_IN_TUNE_CENTS ? in_tune : tuner__mix(theme->accent, in_tune, fmaxf(0.0f, 1.0f - (abs_cents - TUNER_IN_TUNE_CENTS) / 20.0f));
	const float cx = (float)box.x + (float)box.width * 0.5f;

	const int32_t note_size = (int32_t)(72.0f * scale);
	const int32_t octave_size = (int32_t)(26.0f * scale);
	const Leaf_Dimensions note_dims = upl_measure_text(display->note, (uint32_t)strlen(display->note), note_size, UPL_DEFAULT_FONT);
	const float note_y = (float)box.y + 8.0f * scale;
	upl_draw_text(cx - note_dims.width * 0.5f, note_y, display->note, note_size, UPL_DEFAULT_FONT, state_color);
	upl_draw_text(cx + note_dims.width * 0.5f + 4.0f * scale, note_y + note_dims.height * 0.5f - (float)octave_size * 0.6f, display->octave, octave_size, UPL_DEFAULT_FONT, state_color);

	const float meter_y = note_y + note_dims.height + 18.0f * scale;
	const float meter_width = fminf((float)box.width - 32.0f * scale, 360.0f * scale);
	const float meter_x = cx - meter_width * 0.5f;
	const float meter_height = 10.0f * scale;
	const float zone_width = meter_width * TUNER_IN_TUNE_CENTS / (TUNER_METER_RANGE * 2.0f);

	upl_fill_rect(meter_x, meter_y, meter_width, meter_height, theme->track, meter_height * 0.5f);
	upl_fill_rect(cx - zone_width, meter_y, zone_width * 2.0f, meter_height, tuner__mix(theme->track, in_tune, 0.45f), 0.0f);

	for (int32_t tick = -50; tick <= 50; tick += 10)
	{
		const float tx = cx + meter_width * 0.5f * (float)tick / TUNER_METER_RANGE;
		const float tick_height = tick == 0 ? 10.0f * scale : (tick % 50 == 0 ? 7.0f * scale : 4.0f * scale);
		upl_draw_line(tx, meter_y + meter_height + 3.0f * scale, tx, meter_y + meter_height + 3.0f * scale + tick_height, theme->text_dim, 1.0f * scale);
	}

	const int32_t label_size = (int32_t)(12.0f * scale);
	const float label_y = meter_y + meter_height + 16.0f * scale;
	tuner__draw_centered(meter_x, label_y, "-50", label_size, theme->text_dim);
	tuner__draw_centered(cx, label_y, "0", label_size, theme->text_dim);
	tuner__draw_centered(meter_x + meter_width, label_y, "+50", label_size, theme->text_dim);

	if (display->active)
	{
		const float clamped = fmaxf(-TUNER_METER_RANGE, fminf(TUNER_METER_RANGE, display->cents));
		const float needle_x = cx + meter_width * 0.5f * clamped / TUNER_METER_RANGE;
		upl_fill_rect(needle_x - 2.0f * scale, meter_y - 6.0f * scale, 4.0f * scale, meter_height + 12.0f * scale, state_color, 2.0f * scale);
	}

	const int32_t info_size = (int32_t)(15.0f * scale);
	const float info_y = label_y + 24.0f * scale;
	tuner__draw_centered(cx - meter_width * 0.25f, info_y, display->cents_text, info_size, display->active ? theme->text : theme->text_dim);
	tuner__draw_centered(cx + meter_width * 0.25f, info_y, display->frequency_text, info_size, display->active ? theme->text : theme->text_dim);
}

static void tuner__fill_display(const Tuner *tuner, Tuner_Display *display)
{
	*display = (Tuner_Display) { .active = tuner->has_pitch };

	if (!tuner->has_pitch)
	{
		snprintf(display->note, sizeof(display->note), "-");
		snprintf(display->cents_text, sizeof(display->cents_text), "-- cents");
		snprintf(display->frequency_text, sizeof(display->frequency_text), "-- Hz");
		return;
	}

	const int32_t nearest = (int32_t)lroundf(tuner->smoothed_midi);
	const int32_t pitch_class = ((nearest % 12) + 12) % 12;
	const int32_t octave = (int32_t)floorf((float)nearest / 12.0f) - 1;

	display->cents = (tuner->smoothed_midi - (float)nearest) * 100.0f;
	snprintf(display->note, sizeof(display->note), "%s", tuner__note_names[pitch_class]);
	snprintf(display->octave, sizeof(display->octave), "%d", octave);
	snprintf(display->cents_text, sizeof(display->cents_text), "%+.1f cents", display->cents);
	snprintf(display->frequency_text, sizeof(display->frequency_text), "%.2f Hz", tuner->frequency);
}

static void tuner__ui(Upl_Plugin *plugin)
{
	const Upl_Theme *theme = upl_theme();
	Tuner *tuner = (Tuner *)upl_user_data(plugin);
	Tuner_Display display = { 0 };

	if (tuner)
	{
		tuner__analyze(plugin, tuner);
		tuner__fill_display(tuner, &display);
	}
	upl_redraw();

	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_ALL((int32_t)UPL_DPI(16)),
		.child_gap = (int32_t)UPL_DPI(12),
		.color = theme->background
	})
	{
		leaf({
			.direction = LEAF_DIRECTION_HORIZONTAL,
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
			.child_alignment = { .y = LEAF_ALIGN_Y_CENTER },
			.child_gap = (int32_t)UPL_DPI(8)
		})
		{
			leaf_text("Tuner", { .color = theme->text, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(18)) });
			leaf({ .size = { .width = LEAF_SIZE_GROW } }) {}
			leaf_text("A4", { .color = theme->text_dim, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(13)) });
			upl_slider(TUNER_PARAM_REFERENCE, (int32_t)UPL_DPI(110), (int32_t)UPL_DPI(16));
			upl_param_label(TUNER_PARAM_REFERENCE, theme->text, (int32_t)UPL_DPI(13));
		}

		leaf({
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
			.color = theme->panel,
			.rounding = LEAF_ROUNDING_FIXED((int32_t)UPL_DPI(theme->rounding), LEAF_CORNER_ALL),
			.custom_draw = tuner__display_draw,
			.custom_draw_data = LEAF_DATA_SLICE(display)
		}) {}
	}
}

const Upl_Descriptor upl_descriptor = {
	.id = "com.uphonic.tuner",
	.name = "Uphonic Tuner",
	.vendor = "Uphonic",
	.version = "1.0.0",
	.description = "Chromatic tuner that shows the detected note and how many cents off it is",
	.features = tuner__features,
	.params = tuner__params,
	.param_count = TUNER_PARAM_COUNT,
	.input_channels = 2,
	.output_channels = 2,
	.gui_width = 420,
	.gui_height = 260,
	.create = tuner__create,
	.destroy = tuner__destroy,
	.activate = tuner__activate,
	.process = tuner__process,
	.ui = tuner__ui
};
