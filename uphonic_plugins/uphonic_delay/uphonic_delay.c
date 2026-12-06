#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "upl.h"

#define DELAY_MAX_SECONDS 4.0
#define DELAY_MAX_OFFSET_MS 50.0
#define DELAY_MAX_MOD_MS 4.0
#define DELAY_DEFAULT_TEMPO 120.0
#define DELAY_GLIDE_SECONDS 0.08
#define DELAY_SMOOTH_SECONDS 0.02
#define DELAY_ANTI_DENORMAL 1e-18f

enum
{
	DELAY_PARAM_SYNC,
	DELAY_PARAM_PING_PONG,
	DELAY_PARAM_TIME,
	DELAY_PARAM_DIVISION,
	DELAY_PARAM_FEEDBACK,
	DELAY_PARAM_OFFSET,
	DELAY_PARAM_DRIVE,
	DELAY_PARAM_LOW_CUT,
	DELAY_PARAM_HIGH_CUT,
	DELAY_PARAM_MOD_RATE,
	DELAY_PARAM_MOD_DEPTH,
	DELAY_PARAM_DRY,
	DELAY_PARAM_WET,
	DELAY_PARAM_COUNT
};

typedef struct
{
	const char *name;
	double beats;
}
Delay_Division;

static const Delay_Division delay__divisions[] = {
	{ "1/64", 1.0 / 16.0 },
	{ "1/32T", 1.0 / 12.0 },
	{ "1/32", 1.0 / 8.0 },
	{ "1/16T", 1.0 / 6.0 },
	{ "1/16", 1.0 / 4.0 },
	{ "1/16D", 3.0 / 8.0 },
	{ "1/8T", 1.0 / 3.0 },
	{ "1/8", 1.0 / 2.0 },
	{ "1/8D", 3.0 / 4.0 },
	{ "1/4T", 2.0 / 3.0 },
	{ "1/4", 1.0 },
	{ "1/4D", 3.0 / 2.0 },
	{ "1/2T", 4.0 / 3.0 },
	{ "1/2", 2.0 },
	{ "1/2D", 3.0 },
	{ "1/1", 4.0 },
	{ "2/1", 8.0 }
};

#define DELAY_DIVISION_COUNT (sizeof(delay__divisions) / sizeof(delay__divisions[0]))

static const Upl_ParamInfo delay__params[DELAY_PARAM_COUNT] = {
	[DELAY_PARAM_SYNC] = { .name = "Sync", .min = 0.0, .max = 1.0, .default_value = 1.0, .flags = UPL_PARAM_STEPPED },
	[DELAY_PARAM_PING_PONG] = { .name = "Ping-Pong", .min = 0.0, .max = 1.0, .default_value = 0.0, .flags = UPL_PARAM_STEPPED },
	[DELAY_PARAM_TIME] = { .name = "Time", .unit = "ms", .min = 1.0, .max = DELAY_MAX_SECONDS * 1000.0, .default_value = 375.0, .flags = UPL_PARAM_LOGARITHMIC },
	[DELAY_PARAM_DIVISION] = { .name = "Division", .min = 0.0, .max = (double)(DELAY_DIVISION_COUNT - 1), .default_value = 8.0, .flags = UPL_PARAM_STEPPED },
	[DELAY_PARAM_FEEDBACK] = { .name = "Feedback", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 40.0 },
	[DELAY_PARAM_OFFSET] = { .name = "Offset", .unit = "ms", .min = -DELAY_MAX_OFFSET_MS, .max = DELAY_MAX_OFFSET_MS, .default_value = 0.0 },
	[DELAY_PARAM_DRIVE] = { .name = "Drive", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 0.0 },
	[DELAY_PARAM_LOW_CUT] = { .name = "Low Cut", .unit = "Hz", .min = 20.0, .max = 2000.0, .default_value = 120.0, .flags = UPL_PARAM_LOGARITHMIC },
	[DELAY_PARAM_HIGH_CUT] = { .name = "High Cut", .unit = "Hz", .min = 500.0, .max = 20000.0, .default_value = 8000.0, .flags = UPL_PARAM_LOGARITHMIC },
	[DELAY_PARAM_MOD_RATE] = { .name = "Mod Rate", .unit = "Hz", .min = 0.05, .max = 10.0, .default_value = 0.5, .flags = UPL_PARAM_LOGARITHMIC },
	[DELAY_PARAM_MOD_DEPTH] = { .name = "Mod Depth", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 0.0 },
	[DELAY_PARAM_DRY] = { .name = "Dry", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 100.0 },
	[DELAY_PARAM_WET] = { .name = "Wet", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 35.0 }
};

static const char *const delay__features[] = { "audio-effect", "delay", "stereo", NULL };

typedef struct
{
	float b0, b1, b2, a1, a2;
	float z1, z2;
}
Delay_Biquad;

typedef struct
{
	float *data;
	uint32_t mask;
	uint32_t pos;
	float delay;
	Delay_Biquad low_cut;
	Delay_Biquad high_cut;
}
Delay_Line;

typedef struct
{
	float *memory;
	double sample_rate;
	Delay_Line line[2];
	float lfo_phase;
	float feedback;
	float dry;
	float wet;
	bool primed;
}
Delay;

static void delay__biquad_set(Delay_Biquad *biquad, double sample_rate, double frequency, bool highpass)
{
	const double w = 2.0 * M_PI * fmin(frequency, sample_rate * 0.45) / sample_rate;
	const double cosw = cos(w);
	const double alpha = sin(w) / (2.0 * M_SQRT1_2);
	const double a0 = 1.0 + alpha;
	const double side = highpass ? (1.0 + cosw) * 0.5 : (1.0 - cosw) * 0.5;

	biquad->b0 = (float)(side / a0);
	biquad->b1 = (float)((highpass ? -2.0 * side : 2.0 * side) / a0);
	biquad->b2 = (float)(side / a0);
	biquad->a1 = (float)(-2.0 * cosw / a0);
	biquad->a2 = (float)((1.0 - alpha) / a0);
}

static inline float delay__biquad_run(Delay_Biquad *biquad, float x)
{
	const float y = biquad->b0 * x + biquad->z1;
	biquad->z1 = biquad->b1 * x - biquad->a1 * y + biquad->z2;
	biquad->z2 = biquad->b2 * x - biquad->a2 * y;
	return y;
}

static inline float delay__read(const Delay_Line *line, float delay)
{
	const float position = (float)line->pos - delay;
	const float floored = floorf(position);
	const float frac = position - floored;
	const uint32_t index = (uint32_t)(int32_t)floored;
	const float a = line->data[index & line->mask];
	const float b = line->data[(index + 1) & line->mask];
	return a + (b - a) * frac;
}

static inline void delay__write(Delay_Line *line, float value)
{
	line->data[line->pos] = value;
	line->pos = (line->pos + 1) & line->mask;
}

static double delay__seconds(Upl_Plugin *plugin, double tempo)
{
	if (upl_param(plugin, DELAY_PARAM_SYNC) < 0.5)
		return upl_param(plugin, DELAY_PARAM_TIME) * 0.001;

	const uint32_t division = (uint32_t)upl_param(plugin, DELAY_PARAM_DIVISION);
	const double bpm = tempo > 0.0 ? tempo : DELAY_DEFAULT_TEMPO;
	return delay__divisions[division < DELAY_DIVISION_COUNT ? division : 0].beats * 60.0 / bpm;
}

static void *delay__create(Upl_Plugin *plugin)
{
	(void)plugin;
	return calloc(1, sizeof(Delay));
}

static void delay__deactivate(Upl_Plugin *plugin)
{
	Delay *delay = (Delay *)upl_user_data(plugin);
	if (!delay)
		return;

	free(delay->memory);
	delay->memory = NULL;
}

static void delay__destroy(Upl_Plugin *plugin)
{
	delay__deactivate(plugin);
	free(upl_user_data(plugin));
}

static void delay__activate(Upl_Plugin *plugin, double sample_rate, uint32_t max_frame_count)
{
	(void)max_frame_count;
	Delay *delay = (Delay *)upl_user_data(plugin);
	if (!delay)
		return;

	delay__deactivate(plugin);

	const double samples = (DELAY_MAX_SECONDS + (DELAY_MAX_OFFSET_MS + DELAY_MAX_MOD_MS) * 0.001) * sample_rate + 4.0;
	uint32_t size = 1;
	while (size < (uint32_t)samples)
		size <<= 1;

	float *memory = (float *)calloc((size_t)size * 2, sizeof(float));
	if (!memory)
		return;

	*delay = (Delay) { .memory = memory, .sample_rate = sample_rate };
	for (uint32_t c = 0; c < 2; c++)
		delay->line[c] = (Delay_Line) { .data = memory + (size_t)size * c, .mask = size - 1 };
}

static void delay__process(Upl_Plugin *plugin, const Upl_AudioBlock *block)
{
	Delay *delay = (Delay *)upl_user_data(plugin);
	const uint32_t frames = block->frame_count;

	if (!delay || !delay->memory || block->input_channels == 0)
	{
		for (uint32_t c = 0; c < block->output_channels; c++)
			memset(block->outputs[c], 0, frames * sizeof(float));
		return;
	}

	const double sample_rate = delay->sample_rate;
	const double max_delay = DELAY_MAX_SECONDS * sample_rate;
	const double base = fmin(delay__seconds(plugin, block->tempo) * sample_rate, max_delay);
	const double offset = upl_param(plugin, DELAY_PARAM_OFFSET) * 0.001 * sample_rate;
	const float target[2] = {
		(float)fmax(base - fmin(offset, 0.0), 1.0),
		(float)fmax(base + fmax(offset, 0.0), 1.0)
	};
	const bool ping_pong = upl_param(plugin, DELAY_PARAM_PING_PONG) >= 0.5;
	const float drive = 1.0f + 3.0f * (float)upl_param(plugin, DELAY_PARAM_DRIVE) * 0.01f;
	const float mod_depth = (float)(upl_param(plugin, DELAY_PARAM_MOD_DEPTH) * 0.01 * DELAY_MAX_MOD_MS * 0.001 * sample_rate);
	const float lfo_step = (float)(2.0 * M_PI * upl_param(plugin, DELAY_PARAM_MOD_RATE) / sample_rate);
	const float glide = (float)(1.0 - exp(-1.0 / (DELAY_GLIDE_SECONDS * sample_rate)));
	const float smooth = (float)(1.0 - exp(-1.0 / (DELAY_SMOOTH_SECONDS * sample_rate)));
	const float target_feedback = (float)upl_param(plugin, DELAY_PARAM_FEEDBACK) * 0.01f;
	const float target_dry = (float)upl_param(plugin, DELAY_PARAM_DRY) * 0.01f;
	const float target_wet = (float)upl_param(plugin, DELAY_PARAM_WET) * 0.01f;

	for (uint32_t c = 0; c < 2; c++)
	{
		delay__biquad_set(&delay->line[c].low_cut, sample_rate, upl_param(plugin, DELAY_PARAM_LOW_CUT), true);
		delay__biquad_set(&delay->line[c].high_cut, sample_rate, upl_param(plugin, DELAY_PARAM_HIGH_CUT), false);
	}

	if (!delay->primed)
	{
		for (uint32_t c = 0; c < 2; c++)
			delay->line[c].delay = target[c];
		delay->feedback = target_feedback;
		delay->dry = target_dry;
		delay->wet = target_wet;
		delay->primed = true;
	}

	for (uint32_t n = 0; n < frames; n++)
	{
		delay->feedback += (target_feedback - delay->feedback) * smooth;
		delay->dry += (target_dry - delay->dry) * smooth;
		delay->wet += (target_wet - delay->wet) * smooth;

		delay->lfo_phase += lfo_step;
		if (delay->lfo_phase > 2.0f * (float)M_PI)
			delay->lfo_phase -= 2.0f * (float)M_PI;

		const float in_l = block->inputs[0][n];
		const float in_r = block->input_channels > 1 ? block->inputs[1][n] : in_l;
		const float lfo[2] = { sinf(delay->lfo_phase), cosf(delay->lfo_phase) };

		float echo[2];
		for (uint32_t c = 0; c < 2; c++)
		{
			Delay_Line *line = &delay->line[c];
			line->delay += (target[c] - line->delay) * glide;
			const float read = delay__read(line, line->delay + mod_depth * (1.0f + lfo[c]) + 1.0f);
			echo[c] = delay__biquad_run(&line->high_cut, delay__biquad_run(&line->low_cut, read));
		}

		const float fb_l = tanhf(echo[ping_pong ? 1 : 0] * delay->feedback * drive) / drive;
		const float fb_r = tanhf(echo[ping_pong ? 0 : 1] * delay->feedback * drive) / drive;
		const float send_l = ping_pong ? (in_l + in_r) * 0.5f : in_l;
		const float send_r = ping_pong ? 0.0f : in_r;

		delay__write(&delay->line[0], send_l + fb_l + DELAY_ANTI_DENORMAL);
		delay__write(&delay->line[1], send_r + fb_r + DELAY_ANTI_DENORMAL);

		const float out[2] = { in_l * delay->dry + echo[0] * delay->wet, in_r * delay->dry + echo[1] * delay->wet };
		for (uint32_t c = 0; c < block->output_channels; c++)
			block->outputs[c][n] = out[c < 2 ? c : 1];
	}
}

static bool delay__param_text(uint32_t index, double value, char *buffer, uint32_t size)
{
	switch (index)
	{
		case DELAY_PARAM_SYNC:
		case DELAY_PARAM_PING_PONG:
			snprintf(buffer, size, "%s", value >= 0.5 ? "On" : "Off");
			return true;
		case DELAY_PARAM_DIVISION:
		{
			const uint32_t division = (uint32_t)lround(value);
			snprintf(buffer, size, "%s", delay__divisions[division < DELAY_DIVISION_COUNT ? division : 0].name);
			return true;
		}
		case DELAY_PARAM_TIME:
			if (value >= 1000.0)
				snprintf(buffer, size, "%.2f s", value * 0.001);
			else
				snprintf(buffer, size, "%.0f ms", value);
			return true;
		case DELAY_PARAM_OFFSET:
			snprintf(buffer, size, "%+.1f ms", value);
			return true;
		case DELAY_PARAM_LOW_CUT:
		case DELAY_PARAM_HIGH_CUT:
			if (value >= 1000.0)
				snprintf(buffer, size, "%.1f kHz", value * 0.001);
			else
				snprintf(buffer, size, "%.0f Hz", value);
			return true;
		case DELAY_PARAM_MOD_RATE:
			snprintf(buffer, size, "%.2f Hz", value);
			return true;
		default:
			snprintf(buffer, size, "%.0f%%", value);
			return true;
	}
}

static void delay__knob(uint32_t param, const char *label)
{
	const Upl_Theme *theme = upl_theme();
	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_FIXED((int32_t)UPL_DPI(72)), .height = LEAF_SIZE_FIT },
		.child_alignment = { .x = LEAF_ALIGN_X_CENTER },
		.child_gap = (int32_t)UPL_DPI(6)
	})
	{
		leaf_text(label, { .color = theme->text_dim, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(12)) });
		upl_knob(param, (int32_t)UPL_DPI(50));
		upl_param_label(param, theme->text, (int32_t)UPL_DPI(12));
	}
}

static void delay__toggle(uint32_t param)
{
	const Upl_Theme *theme = upl_theme();
	leaf({
		.direction = LEAF_DIRECTION_HORIZONTAL,
		.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FIT },
		.child_alignment = { .y = LEAF_ALIGN_Y_CENTER },
		.child_gap = (int32_t)UPL_DPI(8)
	})
	{
		leaf_text(delay__params[param].name, { .color = theme->text_dim, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(13)) });
		upl_toggle(param, (int32_t)UPL_DPI(36), (int32_t)UPL_DPI(20));
	}
}

static void delay__section(const char *title)
{
	const Upl_Theme *theme = upl_theme();
	leaf_text(title, { .color = theme->accent, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(13)) });
}

static void delay__ui(Upl_Plugin *plugin)
{
	const Upl_Theme *theme = upl_theme();
	const bool sync = upl_param(plugin, DELAY_PARAM_SYNC) >= 0.5;

	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_ALL((int32_t)UPL_DPI(14)),
		.child_gap = (int32_t)UPL_DPI(10),
		.color = theme->background
	})
	{
		leaf({
			.direction = LEAF_DIRECTION_HORIZONTAL,
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
			.child_alignment = { .y = LEAF_ALIGN_Y_CENTER },
			.child_gap = (int32_t)UPL_DPI(16)
		})
		{
			leaf_text("Delay", { .color = theme->text, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(18)) });
			leaf({ .size = { .width = LEAF_SIZE_GROW } }) {}
			delay__toggle(DELAY_PARAM_SYNC);
			delay__toggle(DELAY_PARAM_PING_PONG);
		}

		leaf({
			.direction = LEAF_DIRECTION_VERTICAL,
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
			.padding = LEAF_PADDING_ALL((int32_t)UPL_DPI(12)),
			.child_gap = (int32_t)UPL_DPI(10),
			.color = theme->panel,
			.rounding = LEAF_ROUNDING_FIXED((int32_t)UPL_DPI(theme->rounding), LEAF_CORNER_ALL)
		})
		{
			delay__section("Echo");
			leaf({
				.direction = LEAF_DIRECTION_HORIZONTAL,
				.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
				.child_alignment = { .x = LEAF_ALIGN_X_CENTER },
				.child_gap = (int32_t)UPL_DPI(8)
			})
			{
				delay__knob(sync ? DELAY_PARAM_DIVISION : DELAY_PARAM_TIME, "Time");
				delay__knob(DELAY_PARAM_FEEDBACK, "Feedback");
				delay__knob(DELAY_PARAM_OFFSET, "Offset");
				delay__knob(DELAY_PARAM_DRIVE, "Drive");
				delay__knob(DELAY_PARAM_DRY, "Dry");
				delay__knob(DELAY_PARAM_WET, "Wet");
			}
		}

		leaf({
			.direction = LEAF_DIRECTION_VERTICAL,
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
			.padding = LEAF_PADDING_ALL((int32_t)UPL_DPI(12)),
			.child_gap = (int32_t)UPL_DPI(10),
			.color = theme->panel,
			.rounding = LEAF_ROUNDING_FIXED((int32_t)UPL_DPI(theme->rounding), LEAF_CORNER_ALL)
		})
		{
			delay__section("Tone");
			leaf({
				.direction = LEAF_DIRECTION_HORIZONTAL,
				.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
				.child_alignment = { .x = LEAF_ALIGN_X_CENTER },
				.child_gap = (int32_t)UPL_DPI(8)
			})
			{
				delay__knob(DELAY_PARAM_LOW_CUT, "Low Cut");
				delay__knob(DELAY_PARAM_HIGH_CUT, "High Cut");
				delay__knob(DELAY_PARAM_MOD_RATE, "Mod Rate");
				delay__knob(DELAY_PARAM_MOD_DEPTH, "Mod Depth");
			}
		}
	}
}

const Upl_Descriptor upl_descriptor = {
	.id = "com.uphonic.delay",
	.name = "Uphonic Delay",
	.vendor = "Uphonic",
	.version = "1.0.0",
	.description = "Tempo-synced stereo delay with ping-pong, feedback filtering, saturation and modulation",
	.features = delay__features,
	.params = delay__params,
	.param_count = DELAY_PARAM_COUNT,
	.input_channels = 2,
	.output_channels = 2,
	.gui_width = 540,
	.gui_height = 380,
	.create = delay__create,
	.destroy = delay__destroy,
	.activate = delay__activate,
	.deactivate = delay__deactivate,
	.process = delay__process,
	.ui = delay__ui,
	.param_text = delay__param_text
};
