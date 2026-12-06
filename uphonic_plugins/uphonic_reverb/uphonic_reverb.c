#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "upl.h"

#define REVERB_LINES 8
#define REVERB_DIFFUSERS 4
#define REVERB_EARLY_TAPS 12
#define REVERB_MAX_PREDELAY_MS 300.0
#define REVERB_MIN_SCALE 0.3f
#define REVERB_SCALE_RANGE 1.4f
#define REVERB_MAX_MOD_MS 0.8f
#define REVERB_SMOOTH_SECONDS 0.02
#define REVERB_SIZE_SMOOTH_SECONDS 0.15
#define REVERB_ANTI_DENORMAL 1e-18f
#define REVERB_TAIL_GAIN 2.0f
#define REVERB_VIEW_RINGS 8
#define REVERB_VIEW_DT (1.0f / 60.0f)
#define REVERB_VIEW_SCATTER 8

enum
{
	REVERB_PARAM_LOW_CUT,
	REVERB_PARAM_HIGH_CUT,
	REVERB_PARAM_PREDELAY,
	REVERB_PARAM_SIZE,
	REVERB_PARAM_DIFFUSION,
	REVERB_PARAM_DECAY,
	REVERB_PARAM_MOD,
	REVERB_PARAM_DAMPING,
	REVERB_PARAM_BASS,
	REVERB_PARAM_CROSSOVER,
	REVERB_PARAM_WIDTH,
	REVERB_PARAM_DRY,
	REVERB_PARAM_EARLY,
	REVERB_PARAM_WET,
	REVERB_PARAM_COUNT
};

static const Upl_ParamInfo reverb__params[REVERB_PARAM_COUNT] = {
	[REVERB_PARAM_LOW_CUT] = { .name = "Low Cut", .unit = "Hz", .min = 20.0, .max = 1000.0, .default_value = 80.0, .flags = UPL_PARAM_LOGARITHMIC },
	[REVERB_PARAM_HIGH_CUT] = { .name = "High Cut", .unit = "Hz", .min = 1000.0, .max = 20000.0, .default_value = 12000.0, .flags = UPL_PARAM_LOGARITHMIC },
	[REVERB_PARAM_PREDELAY] = { .name = "Pre-delay", .unit = "ms", .min = 0.0, .max = REVERB_MAX_PREDELAY_MS, .default_value = 10.0 },
	[REVERB_PARAM_SIZE] = { .name = "Size", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 60.0 },
	[REVERB_PARAM_DIFFUSION] = { .name = "Diffusion", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 80.0 },
	[REVERB_PARAM_DECAY] = { .name = "Decay", .unit = "s", .min = 0.1, .max = 20.0, .default_value = 2.5, .flags = UPL_PARAM_LOGARITHMIC },
	[REVERB_PARAM_MOD] = { .name = "Mod", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 30.0 },
	[REVERB_PARAM_DAMPING] = { .name = "Damping", .unit = "Hz", .min = 1000.0, .max = 20000.0, .default_value = 6000.0, .flags = UPL_PARAM_LOGARITHMIC },
	[REVERB_PARAM_BASS] = { .name = "Bass Mult", .unit = "x", .min = 0.25, .max = 2.5, .default_value = 1.0 },
	[REVERB_PARAM_CROSSOVER] = { .name = "Crossover", .unit = "Hz", .min = 50.0, .max = 2000.0, .default_value = 300.0, .flags = UPL_PARAM_LOGARITHMIC },
	[REVERB_PARAM_WIDTH] = { .name = "Width", .unit = "%", .min = 0.0, .max = 150.0, .default_value = 100.0 },
	[REVERB_PARAM_DRY] = { .name = "Dry", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 100.0 },
	[REVERB_PARAM_EARLY] = { .name = "Early", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 30.0 },
	[REVERB_PARAM_WET] = { .name = "Wet", .unit = "%", .min = 0.0, .max = 100.0, .default_value = 25.0 }
};

static const char *const reverb__features[] = { "audio-effect", "reverb", "stereo", NULL };

static const float reverb__line_ms[REVERB_LINES] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
static const float reverb__line_rate[REVERB_LINES] = { 0.53f, 0.71f, 0.62f, 0.89f, 0.47f, 0.95f, 0.58f, 0.77f };
static const float reverb__diffuser_ms[2][REVERB_DIFFUSERS] = {
	{ 4.771f, 3.595f, 12.73f, 9.307f },
	{ 4.951f, 3.730f, 12.29f, 9.613f }
};
static const float reverb__early_ms[REVERB_EARLY_TAPS] = { 7.1f, 11.3f, 15.7f, 19.9f, 24.3f, 29.1f, 33.8f, 39.2f, 45.5f, 52.3f, 58.9f, 66.1f };

typedef struct
{
	float *data;
	uint32_t mask;
	uint32_t pos;
}
Reverb_Ring;

typedef struct
{
	float b0, b1, b2, a1, a2;
	float z1, z2;
}
Reverb_Biquad;

typedef struct
{
	float *memory;

	double sample_rate;
	Reverb_Ring input[2];
	Reverb_Ring diffuser[2][REVERB_DIFFUSERS];
	Reverb_Ring line[REVERB_LINES];

	Reverb_Biquad low_cut[2];
	Reverb_Biquad high_cut[2];
	float crossover_state[REVERB_LINES];
	float damping_state[REVERB_LINES];
	float lfo_phase[REVERB_LINES];

	float scale;
	float predelay;
	float dry;
	float early;
	float wet;
	float width;

	_Atomic float input_peak;
	_Atomic float tail_peak;
	float ring_age[REVERB_VIEW_RINGS];
	float input_envelope;
	float ring_cooldown;
	float glow;
}
Reverb;

typedef struct
{
	float size;
	float width;
	float diffusion;
	float decay;
	float bass;
	float damping;
	float predelay;
	float early;
	float wet;
	float glow;
	float ring_radius[REVERB_VIEW_RINGS];
	float ring_alpha[REVERB_VIEW_RINGS];
}
Reverb_View;

static uint32_t reverb__pow2(uint32_t value)
{
	uint32_t size = 1;
	while (size < value)
		size <<= 1;
	return size;
}

static uint32_t reverb__ring_size(double samples)
{
	return reverb__pow2((uint32_t)ceil(samples) + 4);
}

static void reverb__ring_init(Reverb_Ring *ring, float **memory, double samples)
{
	const uint32_t size = reverb__ring_size(samples);
	ring->data = *memory;
	ring->mask = size - 1;
	ring->pos = 0;
	*memory += size;
}

static inline void reverb__ring_write(Reverb_Ring *ring, float value)
{
	ring->data[ring->pos] = value;
	ring->pos = (ring->pos + 1) & ring->mask;
}

static inline float reverb__ring_read(const Reverb_Ring *ring, float delay)
{
	const float position = (float)ring->pos - delay;
	const float floored = floorf(position);
	const float frac = position - floored;
	const uint32_t index = (uint32_t)(int32_t)floored;
	const float a = ring->data[index & ring->mask];
	const float b = ring->data[(index + 1) & ring->mask];
	return a + (b - a) * frac;
}

static inline float reverb__ring_read_cubic(const Reverb_Ring *ring, float delay)
{
	const float position = (float)ring->pos - delay;
	const float floored = floorf(position);
	const float t = position - floored;
	const uint32_t index = (uint32_t)(int32_t)floored;
	const float y0 = ring->data[(index - 1) & ring->mask];
	const float y1 = ring->data[index & ring->mask];
	const float y2 = ring->data[(index + 1) & ring->mask];
	const float y3 = ring->data[(index + 2) & ring->mask];
	const float c1 = 0.5f * (y2 - y0);
	const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
	const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
	return ((c3 * t + c2) * t + c1) * t + y1;
}

static inline float reverb__ring_tap(const Reverb_Ring *ring, uint32_t delay)
{
	return ring->data[(ring->pos - delay) & ring->mask];
}

static void reverb__biquad_set(Reverb_Biquad *biquad, double sample_rate, double frequency, bool highpass)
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

static inline float reverb__biquad_run(Reverb_Biquad *biquad, float x)
{
	const float y = biquad->b0 * x + biquad->z1;
	biquad->z1 = biquad->b1 * x - biquad->a1 * y + biquad->z2;
	biquad->z2 = biquad->b2 * x - biquad->a2 * y;
	return y;
}

static float reverb__one_pole(double sample_rate, double frequency)
{
	return (float)(1.0 - exp(-2.0 * M_PI * fmin(frequency, sample_rate * 0.45) / sample_rate));
}

static float reverb__param_scale(Upl_Plugin *plugin)
{
	return REVERB_MIN_SCALE + REVERB_SCALE_RANGE * (float)upl_param(plugin, REVERB_PARAM_SIZE) * 0.01f;
}

static void *reverb__create(Upl_Plugin *plugin)
{
	(void)plugin;
	Reverb *reverb = (Reverb *)calloc(1, sizeof(Reverb));
	if (!reverb)
		return NULL;

	atomic_init(&reverb->input_peak, 0.0f);
	atomic_init(&reverb->tail_peak, 0.0f);
	for (uint32_t i = 0; i < REVERB_VIEW_RINGS; i++)
		reverb->ring_age[i] = 1000.0f;
	return reverb;
}

static void reverb__deactivate(Upl_Plugin *plugin)
{
	Reverb *reverb = (Reverb *)upl_user_data(plugin);
	if (!reverb)
		return;

	free(reverb->memory);
	reverb->memory = NULL;
}

static void reverb__destroy(Upl_Plugin *plugin)
{
	reverb__deactivate(plugin);
	free(upl_user_data(plugin));
}

static void reverb__activate(Upl_Plugin *plugin, double sample_rate, uint32_t max_frame_count)
{
	(void)max_frame_count;
	Reverb *reverb = (Reverb *)upl_user_data(plugin);
	if (!reverb)
		return;

	reverb__deactivate(plugin);

	const double ms = sample_rate * 0.001;
	const float max_scale = REVERB_MIN_SCALE + REVERB_SCALE_RANGE;
	const double input_samples = (REVERB_MAX_PREDELAY_MS + reverb__early_ms[REVERB_EARLY_TAPS - 1] * max_scale) * ms;
	const double mod_samples = REVERB_MAX_MOD_MS * ms + 2.0;

	uint32_t total = 2 * reverb__ring_size(input_samples);
	for (uint32_t c = 0; c < 2; c++)
		for (uint32_t i = 0; i < REVERB_DIFFUSERS; i++)
			total += reverb__ring_size(reverb__diffuser_ms[c][i] * ms);
	for (uint32_t i = 0; i < REVERB_LINES; i++)
		total += reverb__ring_size(reverb__line_ms[i] * max_scale * ms + mod_samples);

	float *memory = (float *)calloc(total, sizeof(float));
	if (!memory)
		return;

	memset(reverb, 0, offsetof(Reverb, input_peak));
	reverb->memory = memory;
	reverb->sample_rate = sample_rate;

	for (uint32_t c = 0; c < 2; c++)
		reverb__ring_init(&reverb->input[c], &memory, input_samples);
	for (uint32_t c = 0; c < 2; c++)
		for (uint32_t i = 0; i < REVERB_DIFFUSERS; i++)
			reverb__ring_init(&reverb->diffuser[c][i], &memory, reverb__diffuser_ms[c][i] * ms);
	for (uint32_t i = 0; i < REVERB_LINES; i++)
	{
		reverb__ring_init(&reverb->line[i], &memory, reverb__line_ms[i] * max_scale * ms + mod_samples);
		reverb->lfo_phase[i] = (float)i * 2.0f * (float)M_PI / (float)REVERB_LINES;
	}

	reverb->scale = reverb__param_scale(plugin);
	reverb->predelay = (float)(upl_param(plugin, REVERB_PARAM_PREDELAY) * ms);
	reverb->dry = (float)upl_param(plugin, REVERB_PARAM_DRY) * 0.01f;
	reverb->early = (float)upl_param(plugin, REVERB_PARAM_EARLY) * 0.01f;
	reverb->wet = (float)upl_param(plugin, REVERB_PARAM_WET) * 0.01f;
	reverb->width = (float)upl_param(plugin, REVERB_PARAM_WIDTH) * 0.01f;
}

static void reverb__process(Upl_Plugin *plugin, const Upl_AudioBlock *block)
{
	Reverb *reverb = (Reverb *)upl_user_data(plugin);
	const uint32_t frames = block->frame_count;

	if (!reverb || !reverb->memory || block->input_channels == 0)
	{
		for (uint32_t c = 0; c < block->output_channels; c++)
			memset(block->outputs[c], 0, frames * sizeof(float));
		return;
	}

	const double sample_rate = reverb->sample_rate;
	const float ms = (float)(sample_rate * 0.001);
	const float diffusion = (float)upl_param(plugin, REVERB_PARAM_DIFFUSION) * 0.01f * 0.72f;
	const float decay = (float)upl_param(plugin, REVERB_PARAM_DECAY);
	const float bass_decay = decay * (float)upl_param(plugin, REVERB_PARAM_BASS);
	const float crossover = reverb__one_pole(sample_rate, upl_param(plugin, REVERB_PARAM_CROSSOVER));
	const double damping_hz = upl_param(plugin, REVERB_PARAM_DAMPING);
	const float damping = damping_hz >= reverb__params[REVERB_PARAM_DAMPING].max ? 1.0f : reverb__one_pole(sample_rate, damping_hz);
	const float mod_depth = (float)upl_param(plugin, REVERB_PARAM_MOD) * 0.01f * REVERB_MAX_MOD_MS * ms;
	const float smooth = (float)(1.0 - exp(-1.0 / (REVERB_SMOOTH_SECONDS * sample_rate)));
	const float size_smooth = (float)(1.0 - exp(-1.0 / (REVERB_SIZE_SMOOTH_SECONDS * sample_rate)));

	const float target_scale = reverb__param_scale(plugin);
	const float target_predelay = (float)upl_param(plugin, REVERB_PARAM_PREDELAY) * ms;
	const float target_dry = (float)upl_param(plugin, REVERB_PARAM_DRY) * 0.01f;
	const float target_early = (float)upl_param(plugin, REVERB_PARAM_EARLY) * 0.01f;
	const float target_wet = (float)upl_param(plugin, REVERB_PARAM_WET) * 0.01f;
	const float target_width = (float)upl_param(plugin, REVERB_PARAM_WIDTH) * 0.01f;

	float lfo_step[REVERB_LINES];
	float high_gain[REVERB_LINES];
	float low_gain[REVERB_LINES];
	for (uint32_t i = 0; i < REVERB_LINES; i++)
	{
		const float seconds = reverb__line_ms[i] * 0.001f * reverb->scale;
		lfo_step[i] = 2.0f * (float)M_PI * reverb__line_rate[i] / (float)sample_rate;
		high_gain[i] = powf(10.0f, -3.0f * seconds / decay);
		low_gain[i] = fminf(powf(10.0f, -3.0f * seconds / bass_decay), 0.9999f);
	}

	uint32_t diffuser_delay[2][REVERB_DIFFUSERS];
	for (uint32_t c = 0; c < 2; c++)
		for (uint32_t i = 0; i < REVERB_DIFFUSERS; i++)
			diffuser_delay[c][i] = (uint32_t)(reverb__diffuser_ms[c][i] * ms);

	for (uint32_t c = 0; c < 2; c++)
	{
		reverb__biquad_set(&reverb->low_cut[c], sample_rate, upl_param(plugin, REVERB_PARAM_LOW_CUT), true);
		reverb__biquad_set(&reverb->high_cut[c], sample_rate, upl_param(plugin, REVERB_PARAM_HIGH_CUT), false);
	}

	const float line_gain = 1.0f / sqrtf((float)REVERB_LINES);
	const float early_norm = 0.45f;
	float input_peak = 0.0f;
	float tail_peak = 0.0f;

	for (uint32_t n = 0; n < frames; n++)
	{
		reverb->scale += (target_scale - reverb->scale) * size_smooth;
		reverb->predelay += (target_predelay - reverb->predelay) * size_smooth;
		reverb->dry += (target_dry - reverb->dry) * smooth;
		reverb->early += (target_early - reverb->early) * smooth;
		reverb->wet += (target_wet - reverb->wet) * smooth;
		reverb->width += (target_width - reverb->width) * smooth;

		const float in_l = block->inputs[0][n];
		const float in_r = block->input_channels > 1 ? block->inputs[1][n] : in_l;
		const float in[2] = { in_l, in_r };

		for (uint32_t c = 0; c < 2; c++)
			reverb__ring_write(&reverb->input[c], reverb__biquad_run(&reverb->high_cut[c], reverb__biquad_run(&reverb->low_cut[c], in[c])));

		const float predelay = reverb->predelay + 1.0f;
		float early[2] = { 0.0f, 0.0f };
		for (uint32_t t = 0; t < REVERB_EARLY_TAPS; t++)
		{
			const uint32_t side = t & 1;
			const float gain = early_norm / (1.0f + (float)t * 0.35f);
			const float tap = reverb__ring_read(&reverb->input[side], predelay + reverb__early_ms[t] * reverb->scale * ms);
			early[side] += tap * gain;
			early[side ^ 1] -= tap * gain * 0.35f;
		}

		float diffused[2];
		for (uint32_t c = 0; c < 2; c++)
		{
			float x = reverb__ring_read(&reverb->input[c], predelay);
			for (uint32_t i = 0; i < REVERB_DIFFUSERS; i++)
			{
				Reverb_Ring *ring = &reverb->diffuser[c][i];
				const float delayed = reverb__ring_tap(ring, diffuser_delay[c][i]);
				const float v = x + diffusion * delayed;
				reverb__ring_write(ring, v);
				x = delayed - diffusion * v;
			}
			diffused[c] = x;
		}

		float outputs[REVERB_LINES];
		float filtered[REVERB_LINES];
		float sum = 0.0f;
		for (uint32_t i = 0; i < REVERB_LINES; i++)
		{
			reverb->lfo_phase[i] += lfo_step[i];
			if (reverb->lfo_phase[i] > 2.0f * (float)M_PI)
				reverb->lfo_phase[i] -= 2.0f * (float)M_PI;

			const float length = reverb__line_ms[i] * reverb->scale * ms;
			const float delay = length + mod_depth * (1.0f + sinf(reverb->lfo_phase[i])) + 2.0f;
			const float o = reverb__ring_read_cubic(&reverb->line[i], delay);
			outputs[i] = o;


			reverb->crossover_state[i] += crossover * (o - reverb->crossover_state[i]);
			const float low = reverb->crossover_state[i];
			const float mixed = low * low_gain[i] + (o - low) * high_gain[i];
			reverb->damping_state[i] += damping * (mixed - reverb->damping_state[i]);
			filtered[i] = reverb->damping_state[i];
			sum += filtered[i];
		}

		const float householder = sum * (2.0f / (float)REVERB_LINES);
		for (uint32_t i = 0; i < REVERB_LINES; i++)
			reverb__ring_write(&reverb->line[i], filtered[i] - householder + diffused[i & 1] * line_gain + REVERB_ANTI_DENORMAL);

		const float tail_l = (outputs[0] - outputs[1] + outputs[2] - outputs[3] + outputs[4] + outputs[5] - outputs[6] - outputs[7]) * line_gain;
		const float tail_r = (outputs[0] + outputs[1] - outputs[2] - outputs[3] + outputs[4] - outputs[5] + outputs[6] - outputs[7]) * line_gain;
		const float wet_l = early[0] * reverb->early + tail_l * reverb->wet * REVERB_TAIL_GAIN;
		const float wet_r = early[1] * reverb->early + tail_r * reverb->wet * REVERB_TAIL_GAIN;
		input_peak = fmaxf(input_peak, fabsf(in_l + in_r) * 0.5f);
		tail_peak = fmaxf(tail_peak, fmaxf(fabsf(tail_l), fabsf(tail_r)) * REVERB_TAIL_GAIN);

		const float mid = (wet_l + wet_r) * 0.5f;
		const float side = (wet_l - wet_r) * 0.5f * reverb->width;

		const float out[2] = { in_l * reverb->dry + mid + side, in_r * reverb->dry + mid - side };
		for (uint32_t c = 0; c < block->output_channels; c++)
			block->outputs[c][n] = out[c < 2 ? c : 1];
	}

	if (input_peak > atomic_load_explicit(&reverb->input_peak, memory_order_relaxed))
		atomic_store_explicit(&reverb->input_peak, input_peak, memory_order_relaxed);
	if (tail_peak > atomic_load_explicit(&reverb->tail_peak, memory_order_relaxed))
		atomic_store_explicit(&reverb->tail_peak, tail_peak, memory_order_relaxed);
}

static bool reverb__param_text(uint32_t index, double value, char *buffer, uint32_t size)
{
	switch (index)
	{
		case REVERB_PARAM_LOW_CUT:
		case REVERB_PARAM_HIGH_CUT:
		case REVERB_PARAM_DAMPING:
		case REVERB_PARAM_CROSSOVER:
			if (value >= 1000.0)
				snprintf(buffer, size, "%.1f kHz", value * 0.001);
			else
				snprintf(buffer, size, "%.0f Hz", value);
			return true;
		case REVERB_PARAM_DECAY:
			snprintf(buffer, size, value < 10.0 ? "%.2f s" : "%.1f s", value);
			return true;
		case REVERB_PARAM_PREDELAY:
			snprintf(buffer, size, "%.0f ms", value);
			return true;
		case REVERB_PARAM_BASS:
			snprintf(buffer, size, "%.2fx", value);
			return true;
		default:
			snprintf(buffer, size, "%.0f%%", value);
			return true;
	}
}

typedef struct
{
	float x;
	float y;
	float width;
	float height;
}
Reverb_Rect;

typedef struct
{
	float x;
	float y;
}
Reverb_Point;

typedef struct
{
	Reverb_Rect front;
	Reverb_Rect back;
	float depth_ratio;
}
Reverb_Room;

static Leaf_Color reverb__alpha(Leaf_Color color, float alpha)
{
	color.a = (uint8_t)(fmaxf(0.0f, fminf(1.0f, alpha)) * (float)color.a);
	return color;
}

static Leaf_Color reverb__mix(Leaf_Color a, Leaf_Color b, float t)
{
	t = fmaxf(0.0f, fminf(1.0f, t));
	return (Leaf_Color) {
		(uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t),
		(uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t),
		(uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t),
		(uint8_t)((float)a.a + ((float)b.a - (float)a.a) * t)
	};
}

static float reverb__hash(uint32_t seed)
{
	seed ^= seed >> 16;
	seed *= 0x7feb352du;
	seed ^= seed >> 15;
	seed *= 0x846ca68bu;
	seed ^= seed >> 16;
	return (float)(seed & 0xffffu) / 65535.0f;
}

static Reverb_Room reverb__room(Leaf_BoundingBox box, const Reverb_View *view)
{
	const float scale = upl_scale();
	const float pad = 18.0f * scale;
	const float area_w = (float)box.width - pad * 2.0f;
	const float area_h = (float)box.height - pad * 2.0f - 14.0f * scale;
	const float size = view->size;
	const float width = view->width / 1.5f;

	Reverb_Room room;
	room.front.width = area_w * (0.62f + 0.38f * width);
	room.front.height = area_h * (0.66f + 0.34f * size);
	room.front.x = (float)box.x + ((float)box.width - room.front.width) * 0.5f;
	room.front.y = (float)box.y + pad + 14.0f * scale + (area_h - room.front.height) * 0.5f;
	room.depth_ratio = 0.62f - 0.3f * size;
	room.back.width = room.front.width * room.depth_ratio;
	room.back.height = room.front.height * room.depth_ratio;
	room.back.x = room.front.x + (room.front.width - room.back.width) * 0.5f;
	room.back.y = room.front.y + (room.front.height - room.back.height) * 0.42f;
	return room;
}

static Reverb_Point reverb__project(const Reverb_Room *room, float u, float v, float d)
{
	const float z = 1.0f + d * (1.0f / room->depth_ratio - 1.0f);
	const float t = (1.0f - 1.0f / z) / (1.0f - room->depth_ratio);
	const float x = room->front.x + (room->back.x - room->front.x) * t;
	const float y = room->front.y + (room->back.y - room->front.y) * t;
	const float w = room->front.width / z;
	const float h = room->front.height / z;
	return (Reverb_Point) { x + u * w, y + (1.0f - v) * h };
}

static void reverb__line3(const Reverb_Room *room, float u0, float v0, float d0, float u1, float v1, float d1, Leaf_Color color, float width)
{
	const Reverb_Point a = reverb__project(room, u0, v0, d0);
	const Reverb_Point b = reverb__project(room, u1, v1, d1);
	upl_draw_line(a.x, a.y, b.x, b.y, color, width);
}

static void reverb__ray(const Reverb_Room *room, const float *source, const float *hit, const float *listener, Leaf_Color color, float width)
{
	reverb__line3(room, source[0], source[1], source[2], hit[0], hit[1], hit[2], color, width);
	reverb__line3(room, hit[0], hit[1], hit[2], listener[0], listener[1], listener[2], color, width);
	const Reverb_Point p = reverb__project(room, hit[0], hit[1], hit[2]);
	upl_fill_circle(p.x, p.y, width * 1.6f, color);
}

static void reverb__room_draw(Leaf_BoundingBox box, void *user_data)
{
	const Reverb_View *view = (const Reverb_View *)user_data;
	const Upl_Theme *theme = upl_theme();
	const float scale = upl_scale();
	const Reverb_Room room = reverb__room(box, view);
	const float hardness = logf(view->damping / 1000.0f) / logf(20.0f);
	const Leaf_Color wall = reverb__mix(theme->track, theme->text_dim, 0.25f + 0.5f * hardness);
	const Leaf_Color tail_color = reverb__alpha(theme->accent, 0.08f + 0.5f * view->glow * fmaxf(view->wet, 0.15f));
	const float line = 1.0f * scale;

	upl_fill_rect(room.back.x, room.back.y, room.back.width, room.back.height, reverb__mix(theme->panel, theme->track, 0.6f), 0.0f);
	upl_fill_rect(room.back.x, room.back.y, room.back.width, room.back.height, tail_color, 0.0f);

	for (uint32_t i = 1; i < 4; i++)
	{
		const float d = (float)i / 4.0f;
		const Leaf_Color grid = reverb__alpha(wall, 0.35f);
		reverb__line3(&room, 0.0f, 0.0f, d, 1.0f, 0.0f, d, grid, line);
		reverb__line3(&room, 0.0f, 0.0f, d, 0.0f, 1.0f, d, reverb__alpha(grid, 0.6f), line);
		reverb__line3(&room, 1.0f, 0.0f, d, 1.0f, 1.0f, d, reverb__alpha(grid, 0.6f), line);
		reverb__line3(&room, (float)i / 4.0f, 0.0f, 0.0f, (float)i / 4.0f, 0.0f, 1.0f, grid, line);
	}

	for (uint32_t corner = 0; corner < 4; corner++)
	{
		const float u = (float)(corner & 1);
		const float v = (float)(corner >> 1);
		reverb__line3(&room, u, v, 0.0f, u, v, 1.0f, wall, line * 1.5f);
	}
	upl_stroke_rect(room.back.x, room.back.y, room.back.width, room.back.height, wall, line * 1.5f, 0.0f);

	const float source[3] = { 0.28f, 0.22f, 0.68f };
	const float listener[3] = { 0.68f, 0.18f, 0.22f };
	const Reverb_Point source_point = reverb__project(&room, source[0], source[1], source[2]);
	const Reverb_Point listener_point = reverb__project(&room, listener[0], listener[1], listener[2]);
	const float ray_width = 1.25f * scale;

	if (view->early > 0.001f)
	{
		static const float hits[6][3] = {
			{ 0.0f, 0.45f, 0.5f },
			{ 1.0f, 0.4f, 0.42f },
			{ 0.48f, 0.5f, 1.0f },
			{ 0.46f, 1.0f, 0.48f },
			{ 0.47f, 0.0f, 0.45f },
			{ 0.0f, 0.3f, 0.82f }
		};

		for (uint32_t i = 0; i < 6; i++)
			reverb__ray(&room, source, hits[i], listener, reverb__alpha(theme->accent, view->early * (0.85f - 0.1f * (float)i)), ray_width);

		const uint32_t scatter = (uint32_t)lroundf(view->diffusion * REVERB_VIEW_SCATTER);
		for (uint32_t i = 0; i < scatter; i++)
		{
			const uint32_t face = (uint32_t)(reverb__hash(i * 3 + 11) * 5.0f);
			const float a = 0.1f + 0.8f * reverb__hash(i * 3 + 12);
			const float b = 0.1f + 0.8f * reverb__hash(i * 3 + 13);
			const float hit[5][3] = {
				{ 0.0f, a, b },
				{ 1.0f, a, b },
				{ a, b, 1.0f },
				{ a, 1.0f, b },
				{ a, 0.0f, b }
			};
			reverb__ray(&room, source, hit[face], listener, reverb__alpha(theme->accent_hover, view->early * 0.35f), line);
		}
	}

	upl_draw_line(source_point.x, source_point.y, listener_point.x, listener_point.y, reverb__alpha(theme->text, 0.35f), line);

	const float max_radius = room.front.width * 0.75f;
	for (uint32_t i = 0; i < REVERB_VIEW_RINGS; i++)
	{
		if (view->ring_alpha[i] <= 0.0f)
			continue;
		const float radius = view->ring_radius[i] * max_radius;
		upl_stroke_arc(source_point.x, source_point.y, radius, 0.0f, 2.0f * (float)M_PI, reverb__alpha(theme->accent, view->ring_alpha[i]), 2.0f * scale);
	}

	upl_fill_circle(source_point.x, source_point.y, 7.0f * scale, theme->accent);
	upl_fill_circle(source_point.x, source_point.y, 3.0f * scale, theme->panel);
	upl_fill_circle(listener_point.x, listener_point.y, 7.0f * scale, theme->text);
	upl_fill_circle(listener_point.x - 7.0f * scale, listener_point.y, 2.5f * scale, theme->text);
	upl_fill_circle(listener_point.x + 7.0f * scale, listener_point.y, 2.5f * scale, theme->text);

	char text[48];
	const int32_t font = (int32_t)(12.0f * scale);
	const float meters = 4.0f + 36.0f * view->size;
	snprintf(text, sizeof(text), "%.0f x %.0f m", meters * (0.6f + 0.6f * view->width / 1.5f), meters);
	upl_draw_text((float)box.x + 10.0f * scale, (float)box.y + 8.0f * scale, text, font, UPL_DEFAULT_FONT, theme->text_dim);
	snprintf(text, sizeof(text), "RT60 %.2f s", view->decay);
	const Leaf_Dimensions dims = upl_measure_text(text, (uint32_t)strlen(text), font, UPL_DEFAULT_FONT);
	upl_draw_text((float)box.x + (float)box.width - dims.width - 10.0f * scale, (float)box.y + 8.0f * scale, text, font, UPL_DEFAULT_FONT, theme->text_dim);
}

static float reverb__envelope_db(float t, float start, float attack, float level_db, float rt60)
{
	if (t < start)
		return -120.0f;
	const float rise = fminf(1.0f, (t - start) / attack);
	return level_db + 20.0f * log10f(rise + 1e-3f) - 60.0f * (t - start) / rt60;
}

static void reverb__decay_draw(Leaf_BoundingBox box, void *user_data)
{
	const Reverb_View *view = (const Reverb_View *)user_data;
	const Upl_Theme *theme = upl_theme();
	const float scale = upl_scale();
	const float pad = 10.0f * scale;
	const float x0 = (float)box.x + pad;
	const float y0 = (float)box.y + pad + 12.0f * scale;
	const float w = (float)box.width - pad * 2.0f;
	const float h = (float)box.height - pad * 2.0f - 26.0f * scale;
	const float hardness = logf(view->damping / 1000.0f) / logf(20.0f);
	const float rt_mid = view->decay;
	const float rt_low = view->decay * view->bass;
	const float rt_high = view->decay * (0.25f + 0.75f * hardness);
	const float predelay = view->predelay * 0.001f;
	const float room_scale = REVERB_MIN_SCALE + REVERB_SCALE_RANGE * view->size;
	const float start = predelay + reverb__line_ms[0] * 0.001f * room_scale;
	const float attack = 0.01f + 0.06f * view->diffusion;
	const float level = 20.0f * log10f(view->wet + 1e-4f);
	const float total = fmaxf(0.3f, predelay + fmaxf(rt_mid, fmaxf(rt_low, rt_high)) * 1.05f);
	const Leaf_Color low_color = { 110, 170, 255, 255 };
	const Leaf_Color high_color = theme->thumb;
	const int32_t font = (int32_t)(11.0f * scale);

	for (uint32_t i = 0; i <= 3; i++)
	{
		const float gy = y0 + h * (float)i / 3.0f;
		upl_draw_line(x0, gy, x0 + w, gy, reverb__alpha(theme->track, i == 3 ? 1.0f : 0.6f), 1.0f * scale);
	}

	upl_fill_rect(x0, y0, w * predelay / total, h, reverb__alpha(theme->track, 0.35f), 0.0f);

	const float step = 2.0f * scale;
	float prev[3] = { 0.0f, 0.0f, 0.0f };
	const float rts[3] = { rt_low, rt_mid, rt_high };
	const Leaf_Color colors[3] = { low_color, theme->accent, reverb__alpha(high_color, 0.7f) };
	for (float px = 0.0f; px <= w; px += step)
	{
		const float t = total * px / w;
		for (uint32_t band = 0; band < 3; band++)
		{
			const float db = reverb__envelope_db(t, start, attack, level, rts[band]);
			const float y = y0 + h * fminf(1.0f, -db / 60.0f);
			if (band == 1 && db > -60.0f)
				upl_draw_line(x0 + px, y, x0 + px, y0 + h, reverb__alpha(theme->accent, 0.18f), step);
			if (px > 0.0f && (db > -60.0f || prev[band] < y0 + h))
				upl_draw_line(x0 + px - step, prev[band], x0 + px, y, colors[band], (band == 1 ? 2.0f : 1.25f) * scale);
			prev[band] = y;
		}
	}

	if (view->early > 0.001f)
	{
		for (uint32_t i = 0; i < REVERB_EARLY_TAPS; i++)
		{
			const float t = predelay + reverb__early_ms[i] * 0.001f * room_scale;
			const float db = 20.0f * log10f(view->early / (1.0f + (float)i * 0.35f) + 1e-4f);
			const float y = y0 + h * fminf(1.0f, -db / 60.0f);
			upl_draw_line(x0 + w * t / total, y0 + h, x0 + w * t / total, y, reverb__alpha(theme->accent_hover, 0.8f), 1.0f * scale);
		}
	}

	char text[32];
	upl_draw_text(x0, (float)box.y + pad - 2.0f * scale, "Decay", font, UPL_DEFAULT_FONT, theme->text_dim);
	static const char *const legend[3] = { "Low", "Mid", "High" };
	float lx = x0 + w;
	for (int32_t band = 2; band >= 0; band--)
	{
		const Leaf_Dimensions dims = upl_measure_text(legend[band], (uint32_t)strlen(legend[band]), font, UPL_DEFAULT_FONT);
		lx -= dims.width;
		upl_draw_text(lx, (float)box.y + pad - 2.0f * scale, legend[band], font, UPL_DEFAULT_FONT, colors[band]);
		lx -= 8.0f * scale;
	}

	const float label_y = y0 + h + 4.0f * scale;
	snprintf(text, sizeof(text), "%.2f s", total);
	const Leaf_Dimensions dims = upl_measure_text(text, (uint32_t)strlen(text), font, UPL_DEFAULT_FONT);
	upl_draw_text(x0 + w - dims.width, label_y, text, font, UPL_DEFAULT_FONT, theme->text_dim);
	snprintf(text, sizeof(text), "Pre %.0f ms", view->predelay);
	upl_draw_text(x0, label_y, text, font, UPL_DEFAULT_FONT, theme->text_dim);
}

static void reverb__view_update(Upl_Plugin *plugin, Reverb *reverb, Reverb_View *view)
{
	const float input = atomic_exchange_explicit(&reverb->input_peak, 0.0f, memory_order_relaxed);
	const float tail = atomic_exchange_explicit(&reverb->tail_peak, 0.0f, memory_order_relaxed);
	const float decay = (float)upl_param(plugin, REVERB_PARAM_DECAY);
	const float size = (float)upl_param(plugin, REVERB_PARAM_SIZE) * 0.01f;
	const float travel = 0.35f + 0.65f * size;

	reverb->ring_cooldown -= REVERB_VIEW_DT;
	if (input > 0.02f && input > reverb->input_envelope * 1.5f && reverb->ring_cooldown <= 0.0f)
	{
		uint32_t oldest = 0;
		for (uint32_t i = 0; i < REVERB_VIEW_RINGS; i++)
		{
			if (reverb->ring_age[i] > reverb->ring_age[oldest])
				oldest = i;
		}
		reverb->ring_age[oldest] = 0.0f;
		reverb->ring_cooldown = 0.08f;
	}
	reverb->input_envelope = fmaxf(input, reverb->input_envelope * 0.92f);
	reverb->glow = fmaxf(fminf(1.0f, sqrtf(tail)), reverb->glow * 0.9f);

	*view = (Reverb_View) {
		.size = size,
		.width = (float)upl_param(plugin, REVERB_PARAM_WIDTH) * 0.01f,
		.diffusion = (float)upl_param(plugin, REVERB_PARAM_DIFFUSION) * 0.01f,
		.decay = decay,
		.bass = (float)upl_param(plugin, REVERB_PARAM_BASS),
		.damping = (float)upl_param(plugin, REVERB_PARAM_DAMPING),
		.predelay = (float)upl_param(plugin, REVERB_PARAM_PREDELAY),
		.early = (float)upl_param(plugin, REVERB_PARAM_EARLY) * 0.01f,
		.wet = (float)upl_param(plugin, REVERB_PARAM_WET) * 0.01f,
		.glow = reverb->glow
	};

	for (uint32_t i = 0; i < REVERB_VIEW_RINGS; i++)
	{
		if (reverb->ring_age[i] >= 1000.0f)
			continue;
		reverb->ring_age[i] += REVERB_VIEW_DT;
		const float radius = reverb->ring_age[i] / travel;
		const float alpha = expf(-6.9f * reverb->ring_age[i] / decay) * (1.0f - radius);
		if (radius >= 1.0f || alpha < 0.01f)
		{
			reverb->ring_age[i] = 1000.0f;
			continue;
		}
		view->ring_radius[i] = radius;
		view->ring_alpha[i] = alpha;
	}
}

static void reverb__visual(Upl_Plugin *plugin)
{
	const Upl_Theme *theme = upl_theme();
	Reverb *reverb = (Reverb *)upl_user_data(plugin);
	Reverb_View view = { 0 };
	if (reverb)
		reverb__view_update(plugin, reverb, &view);
	upl_redraw();

	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_FIXED((int32_t)UPL_DPI(300)), .height = LEAF_SIZE_GROW },
		.child_gap = (int32_t)UPL_DPI(10)
	})
	{
		leaf({
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
			.color = theme->panel,
			.rounding = LEAF_ROUNDING_FIXED((int32_t)UPL_DPI(theme->rounding), LEAF_CORNER_ALL),
			.clip_children = true
		})
		{
			leaf({
				.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
				.custom_draw = reverb__room_draw,
				.custom_draw_data = LEAF_DATA_SLICE(view)
			}) {}
		}

		leaf({
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIXED((int32_t)UPL_DPI(120)) },
			.color = theme->panel,
			.rounding = LEAF_ROUNDING_FIXED((int32_t)UPL_DPI(theme->rounding), LEAF_CORNER_ALL),
			.custom_draw = reverb__decay_draw,
			.custom_draw_data = LEAF_DATA_SLICE(view)
		}) {}
	}
}

static void reverb__knob(uint32_t param)
{
	const Upl_Theme *theme = upl_theme();
	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_FIXED((int32_t)UPL_DPI(68)), .height = LEAF_SIZE_FIT },
		.child_alignment = { .x = LEAF_ALIGN_X_CENTER },
		.child_gap = (int32_t)UPL_DPI(6)
	})
	{
		leaf_text(reverb__params[param].name, { .color = theme->text_dim, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(12)) });
		upl_knob(param, (int32_t)UPL_DPI(48));
		upl_param_label(param, theme->text, (int32_t)UPL_DPI(12));
	}
}

static void reverb__section(const char *title, const uint32_t *params, uint32_t count)
{
	const Upl_Theme *theme = upl_theme();
	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
		.padding = LEAF_PADDING_ALL((int32_t)UPL_DPI(12)),
		.child_gap = (int32_t)UPL_DPI(10),
		.color = theme->panel,
		.rounding = LEAF_ROUNDING_FIXED((int32_t)UPL_DPI(theme->rounding), LEAF_CORNER_ALL)
	})
	{
		leaf_text(title, { .color = theme->accent, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(13)) });
		leaf({
			.direction = LEAF_DIRECTION_HORIZONTAL,
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
			.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER },
			.child_gap = (int32_t)UPL_DPI(6)
		})
		{
			for (uint32_t i = 0; i < count; i++)
				reverb__knob(params[i]);
		}
	}
}

static void reverb__ui(Upl_Plugin *plugin)
{
	const Upl_Theme *theme = upl_theme();
	static const uint32_t input[] = { REVERB_PARAM_LOW_CUT, REVERB_PARAM_HIGH_CUT, REVERB_PARAM_PREDELAY };
	static const uint32_t space[] = { REVERB_PARAM_SIZE, REVERB_PARAM_DIFFUSION, REVERB_PARAM_DECAY, REVERB_PARAM_MOD };
	static const uint32_t tail[] = { REVERB_PARAM_DAMPING, REVERB_PARAM_BASS, REVERB_PARAM_CROSSOVER, REVERB_PARAM_WIDTH };
	static const uint32_t mix[] = { REVERB_PARAM_DRY, REVERB_PARAM_EARLY, REVERB_PARAM_WET };

	leaf({
		.direction = LEAF_DIRECTION_VERTICAL,
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_ALL((int32_t)UPL_DPI(14)),
		.child_gap = (int32_t)UPL_DPI(10),
		.color = theme->background
	})
	{
		leaf_text("Reverb", { .color = theme->text, .font_size = LEAF_SIZE_FIXED((int32_t)UPL_DPI(18)) });

		leaf({
			.direction = LEAF_DIRECTION_HORIZONTAL,
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
			.child_gap = (int32_t)UPL_DPI(10)
		})
		{
			leaf({
				.direction = LEAF_DIRECTION_VERTICAL,
				.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
				.child_gap = (int32_t)UPL_DPI(10)
			})
			{
				leaf({
					.direction = LEAF_DIRECTION_HORIZONTAL,
					.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
					.child_gap = (int32_t)UPL_DPI(10)
				})
				{
					reverb__section("Input", input, 3);
					reverb__section("Space", space, 4);
				}

				leaf({
					.direction = LEAF_DIRECTION_HORIZONTAL,
					.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_GROW },
					.child_gap = (int32_t)UPL_DPI(10)
				})
				{
					reverb__section("Tail", tail, 4);
					reverb__section("Mix", mix, 3);
				}
			}

			reverb__visual(plugin);
		}
	}
}

const Upl_Descriptor upl_descriptor = {
	.id = "com.uphonic.reverb",
	.name = "Uphonic Reverb",
	.vendor = "Uphonic",
	.version = "1.0.0",
	.description = "Algorithmic stereo reverb with early reflections and a two-band decaying tail",
	.features = reverb__features,
	.params = reverb__params,
	.param_count = REVERB_PARAM_COUNT,
	.input_channels = 2,
	.output_channels = 2,
	.gui_width = 960,
	.gui_height = 420,
	.create = reverb__create,
	.destroy = reverb__destroy,
	.activate = reverb__activate,
	.deactivate = reverb__deactivate,
	.process = reverb__process,
	.ui = reverb__ui,
	.param_text = reverb__param_text
};
