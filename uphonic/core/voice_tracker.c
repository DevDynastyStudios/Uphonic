#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "voice_tracker.h"

#define UPH_VOICE_FMIN			65.0f
#define UPH_VOICE_FMAX			1100.0f
#define UPH_VOICE_TARGET_RATE	16000.0f
#define UPH_VOICE_YIN_PICK_MARGIN	0.05f
#define UPH_VOICE_YIN_PICK_CAP	0.30f
#define UPH_VOICE_YIN_VOICED	0.25f
#define UPH_VOICE_YIN_VOICED_ACTIVE	0.35f
#define UPH_VOICE_SWITCH_MARGIN	0.5f
#define UPH_VOICE_CAND_SPREAD	0.9f
#define UPH_VOICE_MIN_RETRIGGER_MS	70.0
#define UPH_VOICE_PEAK_DECAY_DB_S	12.0f
#define UPH_VOICE_DIP_FLANK_HOPS	3
#ifndef UPH_VOICE_DIP_NOISE_FACTOR
#define UPH_VOICE_DIP_NOISE_FACTOR	1.6f
#endif
#define UPH_VOICE_DIP_RECOVER_DB	9.0f
#define UPH_VOICE_DIP_CONFIRM_HOPS	15
#define UPH_VOICE_LAG_JUMP_FRAMES	4
#define UPH_VOICE_RETUNE_WINDOW_S	0.25
#define UPH_VOICE_RETUNE_STILL		4
#define UPH_VOICE_DIP_LOOKBACK		40
#define UPH_VOICE_GAP_ENTER_DB		14.0f
#define UPH_VOICE_GAP_EXIT_DB		8.0f
#define UPH_VOICE_GAP_MIN_HOPS		5
#define UPH_VOICE_PRIOR_RANGE		0.30f
#define UPH_VOICE_PRIOR_WINDOW_S	0.35
#define UPH_VOICE_SETTLE_RANGE		0.25f
#ifndef UPH_VOICE_SETTLE_FRAMES
#define UPH_VOICE_SETTLE_FRAMES		5
#endif
#define UPH_VOICE_SETTLE_SLOPE		0.30f
#define UPH_VOICE_SETTLE_TIMEOUT_MS	320.0f
#define UPH_VOICE_VIBRATO_MS		170.0f
#define UPH_VOICE_REVERSAL_STEP		0.12f
#define UPH_VOICE_AMBIGUOUS_MARGIN	0.50f
#define UPH_VOICE_AMBIGUOUS_MS		200.0f
#define UPH_VOICE_WOBBLE_RANGE		0.30f
#define UPH_VOICE_JUMP			1.4f
#define UPH_VOICE_FORCE_MS		320.0f
#define UPH_VOICE_TRAIL_FRAMES		15
#define UPH_VOICE_TRAIL_MARGIN		0.20f
#define UPH_VOICE_PITCH_FRAMES		32

void uph_voice_config_default(Uph_VoiceConfig *config)
{
	config->gate_db = -42.0f;
	config->stable_ms = 32.0f;
	config->change_ms = 45.0f;
	config->release_ms = 70.0f;
	config->retrigger_db = UPH_VOICE_RETRIGGER_DB;
	config->tuning_cents = 0.0f;
	config->scale_snap = false;
	config->scale_mask = 0x0FFF;
	config->scale_root = 0;
	config->chord_mode = UPH_VOICE_CHORD_OFF;
	config->chord_type = UPH_VOICE_CHORD_TYPE_TRIAD;
	config->mode = UPH_VOICE_MODE_SINGLE;
	config->max_voices = 6;
}

static void uph__voice_design_fir(Uph_VoiceTracker *t)
{
	if (t->decim <= 1)
	{
		t->fir_taps = 1;
		t->fir[0] = 1.0f;
		t->fir_delay = 0.0;
		return;
	}

	uint32_t taps = 8 * t->decim + 1;
	if (taps > UPH_VOICE_FIR_MAX) taps = UPH_VOICE_FIR_MAX | 1;
	if ((taps & 1) == 0) taps--;
	t->fir_taps = taps;

	const double cutoff = 0.45 / (double)t->decim;
	const double mid = (double)(taps - 1) * 0.5;
	const double pi = 3.14159265358979323846;
	double sum = 0.0;
	double h[UPH_VOICE_FIR_MAX];
	for (uint32_t k = 0; k < taps; k++)
	{
		const double x = (double)k - mid;
		const double sinc = (x == 0.0) ? 2.0 * cutoff : sin(2.0 * pi * cutoff * x) / (pi * x);
		const double w = 0.42 - 0.5 * cos(2.0 * pi * (double)k / (double)(taps - 1))
			+ 0.08 * cos(4.0 * pi * (double)k / (double)(taps - 1));
		h[k] = sinc * w;
		sum += h[k];
	}
	for (uint32_t k = 0; k < taps; k++)
	{
		t->fir[k] = (float)(h[k] / sum);
	}
	t->fir_delay = mid;
}

void uph_voice_tracker_init(Uph_VoiceTracker *t, float sample_rate)
{
	memset(t, 0, sizeof(*t));
	if (sample_rate < 8000.0f) sample_rate = 8000.0f;
	t->sample_rate = sample_rate;
	t->decim = (uint32_t)lroundf(sample_rate / UPH_VOICE_TARGET_RATE);
	if (t->decim < 1) t->decim = 1;
	if (t->decim > 18) t->decim = 18;
	t->analysis_rate = sample_rate / (float)t->decim;

	t->tau_min = (uint32_t)floorf(t->analysis_rate / UPH_VOICE_FMAX);
	if (t->tau_min < 2) t->tau_min = 2;
	t->tau_max = (uint32_t)ceilf(t->analysis_rate / UPH_VOICE_FMIN);
	if (t->tau_max > UPH_VOICE_TAU_CAP) t->tau_max = UPH_VOICE_TAU_CAP;

	uph__voice_design_fir(t);

	t->state = UPH_VOICE_STATE_IDLE;
	t->last_end_hop = -1;
	t->cur_key = -1;
	t->change_key = -1;
	t->prior_key = -1;
	t->last_key = -1;
	t->last_end_pos = -1e12;
}

static bool uph__voice_in_scale(uint16_t mask, uint8_t root, int key)
{
	const int degree = ((key - (int)(root % 12)) % 12 + 12) % 12;
	return (mask >> degree) & 1;
}

static uint32_t uph__voice_popcount12(uint16_t mask)
{
	uint32_t n = 0;
	for (uint32_t i = 0; i < 12; i++) n += (mask >> i) & 1;
	return n;
}

uint8_t uph_voice_snap_key(float midi, bool snap, uint16_t scale_mask, uint8_t scale_root)
{
	int base = (int)floorf(midi + 0.5f);
	if (base < 0) base = 0;
	if (base > 127) base = 127;
	if (!snap || (scale_mask & 0x0FFF) == 0 || (scale_mask & 0x0FFF) == 0x0FFF)
	{
		return (uint8_t)base;
	}

	int best = -1;
	float best_distance = 1e9f;
	for (int k = base - 7; k <= base + 7; k++)
	{
		if (k < 0 || k > 127) continue;
		if (!uph__voice_in_scale(scale_mask, scale_root, k)) continue;
		const float distance = fabsf(midi - (float)k);
		if (distance < best_distance - 1e-4f)
		{
			best_distance = distance;
			best = k;
		}
	}
	return (uint8_t)(best >= 0 ? best : base);
}

static float uph__voice_key_margin(float midi, bool snap, uint16_t mask, uint8_t root)
{
	const int base = (int)floorf(midi + 0.5f);
	const bool restrict_to_scale = snap && (mask & 0x0FFF) != 0 && (mask & 0x0FFF) != 0x0FFF;
	float d1 = 1e9f, d2 = 1e9f;
	for (int k = base - 8; k <= base + 8; k++)
	{
		if (k < 0 || k > 127) continue;
		if (restrict_to_scale && !uph__voice_in_scale(mask, root, k)) continue;
		const float d = fabsf(midi - (float)k);
		if (d < d1) { d2 = d1; d1 = d; }
		else if (d < d2) { d2 = d; }
	}
	return d2 - d1;
}

typedef struct
{
	uint8_t count;
	int8_t steps[4];
	int8_t semitones[4];
}
Uph__VoiceChordShape;

static const Uph__VoiceChordShape uph__voice_chord_shapes[UPH_VOICE_CHORD_TYPE_COUNT] =
{
	[UPH_VOICE_CHORD_TYPE_TRIAD]   = { 3, { 0, 2, 4, 0 }, { 0, 4, 7, 0 } },
	[UPH_VOICE_CHORD_TYPE_SEVENTH] = { 4, { 0, 2, 4, 6 }, { 0, 4, 7, 11 } },
	[UPH_VOICE_CHORD_TYPE_SUS2]    = { 3, { 0, 1, 4, 0 }, { 0, 2, 7, 0 } },
	[UPH_VOICE_CHORD_TYPE_SUS4]    = { 3, { 0, 3, 4, 0 }, { 0, 5, 7, 0 } },
	[UPH_VOICE_CHORD_TYPE_POWER]   = { 2, { 0, 4, 0, 0 }, { 0, 7, 0, 0 } },
};

uint32_t uph_voice_build_chord(const Uph_VoiceConfig *config, uint8_t key, uint8_t out[UPH_VOICE_MAX_CHORD_KEYS])
{
	out[0] = key;
	if (config->chord_mode == UPH_VOICE_CHORD_OFF || config->chord_type >= UPH_VOICE_CHORD_TYPE_COUNT)
	{
		return 1;
	}

	const Uph__VoiceChordShape *shape = &uph__voice_chord_shapes[config->chord_type];
	const bool top = config->chord_mode == UPH_VOICE_CHORD_TOP;
	const uint16_t mask = config->scale_mask & 0x0FFF;
	const uint32_t scale_size = uph__voice_popcount12(mask);
	uint32_t count = 0;

	if (scale_size == 0 || scale_size > 8)
	{
		const int last = shape->semitones[shape->count - 1];
		for (uint32_t i = 0; i < shape->count; i++)
		{
			const int interval = shape->semitones[i];
			const int k = top ? (int)key - (last - interval) : (int)key + interval;
			if (k < 0 || k > 127) continue;
			out[count++] = (uint8_t)k;
		}
		return count > 0 ? count : 1;
	}

	uint8_t scale_keys[128];
	uint32_t scale_key_count = 0;
	int index = -1;
	for (int k = 0; k < 128; k++)
	{
		if (!uph__voice_in_scale(mask, config->scale_root, k)) continue;
		if (k == (int)key) index = (int)scale_key_count;
		scale_keys[scale_key_count++] = (uint8_t)k;
	}
	if (index < 0)
	{
		out[0] = key;
		return 1;
	}

	const int last = shape->steps[shape->count - 1];
	for (uint32_t i = 0; i < shape->count; i++)
	{
		const int step = shape->steps[i];
		const int j = top ? index - (last - step) : index + step;
		if (j < 0 || j >= (int)scale_key_count) continue;
		out[count++] = scale_keys[j];
	}
	return count > 0 ? count : 1;
}

static uint8_t uph__voice_velocity(float level_db, float gate_db)
{
	const float top_db = -10.0f;
	float amount = (level_db - gate_db) / (top_db - gate_db);
	if (amount < 0.0f) amount = 0.0f;
	if (amount > 1.0f) amount = 1.0f;
	return (uint8_t)(36.0f + amount * 91.0f);
}

static void uph__voice_note_on(
	Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, uint8_t key, uint8_t velocity,
	double position, Uph_VoiceEventFn emit, void *user)
{
	t->active_count = uph_voice_build_chord(cfg, key, t->active_keys);
	t->cur_key = key;
	t->cur_velocity = velocity;
	t->note_onset_pos = position;
	t->note_pitch_sum = 0.0;
	t->note_pitch_n = 0;
	t->retune_open = true;
	t->retune_dir = 0;
	t->retune_still = 0;
	t->retune_prev = -1.0f;
	t->retune_from = (float)key;
	for (uint32_t i = 0; i < t->active_count; i++)
	{
		Uph_VoiceEvent event = { 0 };
		event.position = position;
		event.key = t->active_keys[i];
		event.note_on = true;
		event.velocity = (t->active_keys[i] == key) ? velocity : (uint8_t)((velocity * 9) / 10);
		if (event.velocity < 1) event.velocity = 1;
		if (emit) emit(user, &event);
	}
}

static void uph__voice_note_off(Uph_VoiceTracker *t, double position, Uph_VoiceEventFn emit, void *user);

static void uph__voice_retune(Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, uint8_t key, Uph_VoiceEventFn emit, void *user)
{
	uint8_t keys[UPH_VOICE_MAX_CHORD_KEYS];
	const uint32_t count = uph_voice_build_chord(cfg, key, keys);
	if (count != t->active_count)
	{
		const double onset = t->note_onset_pos;
		const uint8_t velocity = t->cur_velocity;
		uph__voice_note_off(t, onset, emit, user);
		uph__voice_note_on(t, cfg, key, velocity, onset, emit, user);
		t->retune_open = false;
		return;
	}
	for (uint32_t i = 0; i < count; i++)
	{
		Uph_VoiceEvent event = { 0 };
		event.position = t->note_onset_pos;
		event.key = keys[i];
		event.from_key = t->active_keys[i];
		event.velocity = (keys[i] == key) ? t->cur_velocity : (uint8_t)((t->cur_velocity * 9) / 10);
		if (event.velocity < 1) event.velocity = 1;
		event.note_on = true;
		event.retune = true;
		if (emit && event.from_key != event.key) emit(user, &event);
		t->active_keys[i] = keys[i];
	}
	t->cur_key = key;
	t->note_pitch_sum = 0.0;
	t->note_pitch_n = 0;
	t->retune_open = false;
}

static void uph__voice_note_off(Uph_VoiceTracker *t, double position, Uph_VoiceEventFn emit, void *user)
{
	for (uint32_t i = 0; i < t->active_count; i++)
	{
		Uph_VoiceEvent event = { 0 };
		event.position = position;
		event.key = t->active_keys[i];
		event.velocity = 0;
		event.note_on = false;
		if (emit) emit(user, &event);
	}
	t->active_count = 0;
	t->cur_key = -1;
}

static float uph__voice_yin(Uph_VoiceTracker *t, float *out_cmnd_min)
{
	const uint32_t W = UPH_VOICE_WINDOW;
	const uint32_t tau_min = t->tau_min;
	const uint32_t tau_max = t->tau_max;
	float *x = t->scratch;
	float *d = t->yin_d;
	float *cmnd = t->yin_cmnd;

	const uint64_t start = t->ring_count - (uint64_t)(W + tau_max);
	float mean = 0.0f;
	for (uint32_t i = 0; i < W + tau_max; i++)
	{
		x[i] = t->ring[(start + i) & (UPH_VOICE_RING - 1)];
		mean += x[i];
	}
	mean /= (float)(W + tau_max);
	for (uint32_t i = 0; i < W + tau_max; i++) x[i] -= mean;

	for (uint32_t tau = 1; tau <= tau_max; tau++)
	{
		float sum = 0.0f;
		for (uint32_t j = 0; j < W; j++)
		{
			const float diff = x[j] - x[j + tau];
			sum += diff * diff;
		}
		d[tau] = sum;
	}

	cmnd[0] = 1.0f;
	float running = 0.0f;
	for (uint32_t tau = 1; tau <= tau_max; tau++)
	{
		running += d[tau];
		cmnd[tau] = (running > 1e-12f) ? d[tau] * (float)tau / running : 1.0f;
	}

	float global_min = 1e9f;
	for (uint32_t tau = tau_min; tau < tau_max; tau++)
	{
		if (cmnd[tau] < global_min) global_min = cmnd[tau];
	}
	float pick = global_min + UPH_VOICE_YIN_PICK_MARGIN;
	if (pick > UPH_VOICE_YIN_PICK_CAP) pick = UPH_VOICE_YIN_PICK_CAP;
	if (pick < global_min + 0.02f) pick = global_min + 0.02f;

	int best = -1;
	for (uint32_t tau = tau_min; tau < tau_max; tau++)
	{
		if (cmnd[tau] <= pick)
		{
			while (tau + 1 < tau_max && cmnd[tau + 1] < cmnd[tau]) tau++;
			best = (int)tau;
			break;
		}
	}

	if (best < 1)
	{
		*out_cmnd_min = 1.0f;
		return 0.0f;
	}

	*out_cmnd_min = cmnd[best];

	float refined = (float)best;
	if (best > 1 && (uint32_t)best + 1 <= tau_max)
	{
		const float s0 = cmnd[best - 1];
		const float s1 = cmnd[best];
		const float s2 = cmnd[best + 1];
		const float denom = s0 - 2.0f * s1 + s2;
		if (fabsf(denom) > 1e-9f)
		{
			float shift = 0.5f * (s0 - s2) / denom;
			if (shift > 1.0f) shift = 1.0f;
			if (shift < -1.0f) shift = -1.0f;
			refined += shift;
		}
	}
	return t->analysis_rate / refined;
}

static float uph__voice_median(const float *values, uint32_t count)
{
	float sorted[UPH_VOICE_PITCH_FRAMES];
	if (count > UPH_VOICE_PITCH_FRAMES) count = UPH_VOICE_PITCH_FRAMES;
	for (uint32_t i = 0; i < count; i++) sorted[i] = values[i];
	for (uint32_t i = 1; i < count; i++)
	{
		const float v = sorted[i];
		int j = (int)i - 1;
		while (j >= 0 && sorted[j] > v) { sorted[j + 1] = sorted[j]; j--; }
		sorted[j + 1] = v;
	}
	return sorted[count / 2];
}

static uint32_t uph__voice_reversals(const float *p, uint32_t n)
{
	uint32_t reversals = 0;
	int dir = 0;
	float ext = p[0];
	for (uint32_t i = 1; i < n; i++)
	{
		if (dir <= 0 && p[i] - ext > UPH_VOICE_REVERSAL_STEP) { if (dir < 0) reversals++; dir = 1; ext = p[i]; }
		else if (dir >= 0 && ext - p[i] > UPH_VOICE_REVERSAL_STEP) { if (dir > 0) reversals++; dir = -1; ext = p[i]; }
		else if (dir > 0 && p[i] > ext) ext = p[i];
		else if (dir < 0 && p[i] < ext) ext = p[i];
	}
	return reversals;
}

static bool uph__voice_resolve(const float *pitches, uint32_t frames, float hop_ms, const Uph_VoiceConfig *cfg, int32_t prior_key, float prior_pitch, float *centre_out)
{
	const float elapsed_ms = (float)frames * hop_ms;
	if (frames == 0 || elapsed_ms < cfg->stable_ms) return false;

	const uint32_t stored = frames < UPH_VOICE_PITCH_FRAMES ? frames : UPH_VOICE_PITCH_FRAMES;
	const uint32_t tail_n = stored < 8 ? stored : 8;
	const float *tail = pitches + (stored - tail_n);
	float lo = pitches[0], hi = pitches[0];
	for (uint32_t i = 1; i < stored; i++)
	{
		if (pitches[i] < lo) lo = pitches[i];
		if (pitches[i] > hi) hi = pitches[i];
	}
	float tail_lo = tail[0], tail_hi = tail[0];
	for (uint32_t i = 1; i < tail_n; i++)
	{
		if (tail[i] < tail_lo) tail_lo = tail[i];
		if (tail[i] > tail_hi) tail_hi = tail[i];
	}

	const bool snap = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;
	const bool vibrato = (hi - lo) > UPH_VOICE_WOBBLE_RANGE && uph__voice_reversals(pitches, stored) >= 2;

	if (vibrato)
	{
		if (elapsed_ms < UPH_VOICE_VIBRATO_MS && stored < UPH_VOICE_PITCH_FRAMES) return false;
		const uint32_t n = stored < 24 ? stored : 24;
		float sum = 0.0f;
		for (uint32_t i = stored - n; i < stored; i++) sum += pitches[i];
		*centre_out = sum / (float)n;
		return true;
	}

	const float centre = uph__voice_median(tail, tail_n);

	float slope = 0.0f;
	{
		const float mid = 0.5f * (float)(tail_n - 1);
		float num = 0.0f, den = 0.0f, mean = 0.0f;
		for (uint32_t i = 0; i < tail_n; i++) mean += tail[i];
		mean /= (float)tail_n;
		for (uint32_t i = 0; i < tail_n; i++)
		{
			num += ((float)i - mid) * (tail[i] - mean);
			den += ((float)i - mid) * ((float)i - mid);
		}
		if (den > 0.0f) slope = num / den;
	}

	const bool settled = stored >= UPH_VOICE_SETTLE_FRAMES && (tail_hi - tail_lo) <= UPH_VOICE_SETTLE_RANGE
		&& fabsf(slope) * (100.0f / hop_ms) <= UPH_VOICE_SETTLE_SLOPE;
	if (settled)
	{
		const bool near_prior = prior_key >= 0 && fabsf(centre - prior_pitch) <= UPH_VOICE_PRIOR_RANGE;
		const bool clear = uph__voice_key_margin(centre, snap, cfg->scale_mask, cfg->scale_root) >= UPH_VOICE_AMBIGUOUS_MARGIN;
		if (near_prior || clear || elapsed_ms >= UPH_VOICE_AMBIGUOUS_MS)
		{
			*centre_out = centre;
			return true;
		}
		return false;
	}

	if (elapsed_ms >= UPH_VOICE_SETTLE_TIMEOUT_MS || stored >= UPH_VOICE_PITCH_FRAMES)
	{
		*centre_out = centre;
		return true;
	}
	return false;
}

static float uph__voice_note_pitch(const Uph_VoiceTracker *t)
{
	return t->note_pitch_n > 0 ? (float)(t->note_pitch_sum / (double)t->note_pitch_n) : (float)t->cur_key;
}

static uint8_t uph__voice_pick_key(float centre, int32_t prior_key, float prior_pitch, bool snap, const Uph_VoiceConfig *cfg)
{
	if (prior_key >= 0 && fabsf(centre - prior_pitch) <= UPH_VOICE_PRIOR_RANGE)
	{
		return (uint8_t)prior_key;
	}
	return uph_voice_snap_key(centre, snap, cfg->scale_mask, cfg->scale_root);
}

static float uph__voice_periodic_db(const Uph_VoiceTracker *t, float lag)
{
	uint32_t base = (uint32_t)(lag + 0.5f);
	if (base < 2) base = 2;
	uint32_t window = (uint32_t)(1.5f * lag);
	if (window < 160) window = 160;
	if (window > 320) window = 320;
	const uint32_t reach = base + (uint32_t)ceilf(0.08f * lag) + 3;
	if ((uint64_t)(window + reach) >= t->ring_count || window + reach >= UPH_VOICE_RING) return -100.0f;

	const uint64_t newest = t->ring_count - 1;
	const uint32_t span = window + reach;
	float mean = 0.0f;
	for (uint32_t j = 0; j < span; j++) mean += t->ring[(newest - j) & (UPH_VOICE_RING - 1)];
	mean /= (float)span;

	uint32_t spread = (uint32_t)ceilf(0.08f * lag);
	if (spread < 1) spread = 1;
	if (base - 1 < spread) spread = base - 1;
	float best = 0.0f;
	for (uint32_t l = base - spread; l <= base + spread; l++)
	{
		float acc = 0.0f;
		for (uint32_t j = 0; j < window; j++)
		{
			const float x = t->ring[(newest - j) & (UPH_VOICE_RING - 1)] - mean;
			const float y = t->ring[(newest - j - l) & (UPH_VOICE_RING - 1)] - mean;
			acc += x * y;
		}
		if (acc > best) best = acc;
	}
	const float power = best / (float)window;
	return 10.0f * log10f(power > 1e-10f ? power : 1e-10f);
}

static double uph__voice_find_onset(const Uph_VoiceTracker *t, uint64_t first_hop, float gate_db)
{
	const double hop_len = (double)UPH_VOICE_HOP * (double)t->decim;
	const float threshold = gate_db - 6.0f;
	uint64_t oldest = 0;
	if (t->hop_index > UPH_VOICE_HISTORY) oldest = t->hop_index - UPH_VOICE_HISTORY + 1;
	if ((int64_t)(t->last_end_hop + 1) > (int64_t)oldest) oldest = (uint64_t)(t->last_end_hop + 1);

	uint64_t h = first_hop;
	while (h > oldest && t->hop_db[(h - 1) % UPH_VOICE_HISTORY] > threshold) h--;
	return t->hop_end[h % UPH_VOICE_HISTORY] - hop_len;
}

static void uph__voice_commit_pending(
	Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, float hop_ms, double end_position,
	Uph_VoiceEventFn emit, void *user)
{
	if ((float)t->cand_frames * hop_ms < cfg->stable_ms) return;

	const bool snap = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;
	const uint32_t stored = t->cand_frames < UPH_VOICE_PITCH_FRAMES ? t->cand_frames : UPH_VOICE_PITCH_FRAMES;
	const float centre = uph__voice_median(t->cand_pitch, stored);
	const uint8_t key = uph_voice_snap_key(centre, snap, cfg->scale_mask, cfg->scale_root);
	double onset = uph__voice_find_onset(t, t->cand_first_hop, cfg->gate_db);
	if (onset < 0.0) onset = 0.0;
	if (end_position < onset + 1.0) end_position = onset + 1.0;

	uph__voice_note_on(t, cfg, key, uph__voice_velocity(t->cand_max_db, cfg->gate_db), onset, emit, user);
	t->last_key = key;
	t->last_pitch = centre;
	t->last_end_pos = end_position;
	uph__voice_note_off(t, end_position, emit, user);
}

static void uph__voice_finish_retrigger(Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, Uph_VoiceEventFn emit, void *user)
{
	const bool snap = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;
	uint8_t key = (uint8_t)(t->prior_key >= 0 ? t->prior_key : t->cur_key);
	if (t->retrig_frames >= UPH_VOICE_SETTLE_FRAMES)
	{
		const uint32_t stored = t->retrig_frames < UPH_VOICE_PITCH_FRAMES ? t->retrig_frames : UPH_VOICE_PITCH_FRAMES;
		const uint32_t tail_n = stored < 8 ? stored : 8;
		key = uph__voice_pick_key(uph__voice_median(t->retrig_pitch + (stored - tail_n), tail_n), t->prior_key, t->prior_pitch, snap, cfg);
	}
	const uint8_t velocity = uph__voice_velocity(t->retrig_max_db, cfg->gate_db);
	uph__voice_note_off(t, t->retrig_pos, emit, user);
	uph__voice_note_on(t, cfg, key, velocity, t->retrig_pos, emit, user);
	t->retrig_pending = false;
}

static bool uph__voice_detect_resing(
	Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, uint64_t h, float hop_ms, double hop_len, double end_pos,
	bool voiced, float pitch)
{
	if (voiced)
	{
		const float freq = 440.0f * exp2f((pitch - cfg->tuning_cents * 0.01f - 69.0f) / 12.0f);
		const float lag = t->analysis_rate / freq;
		const float ratio = t->lag_est > 0.0f ? lag / t->lag_est : 1.0f;
		if (t->lag_est <= 0.0f)
		{
			t->lag_est = lag;
			t->lag_jump_count = 0;
		}
		else if (ratio > 0.89f && ratio < 1.12f)
		{
			t->lag_est = 0.7f * t->lag_est + 0.3f * lag;
			t->lag_jump_count = 0;
		}
		else if (++t->lag_jump_count >= UPH_VOICE_LAG_JUMP_FRAMES)
		{
			t->lag_est = lag;
			t->lag_jump_count = 0;
		}
	}
	const float per = (t->lag_est > 0.0f) ? uph__voice_periodic_db(t, t->lag_est) : -100.0f;
	t->per_db[h % UPH_VOICE_HISTORY] = per;
	t->active_hops++;

	if (cfg->retrigger_db <= 0.0f)
	{
		return false;
	}

	const uint32_t K = UPH_VOICE_DIP_FLANK_HOPS;
	bool trigger = false;
	double trigger_pos = 0.0;
	uint64_t trigger_hop = h;

	if (per > t->per_peak_db) t->per_peak_db = per;
	else t->per_peak_db -= UPH_VOICE_PEAK_DECAY_DB_S * hop_ms * 0.001f;

	if (t->active_hops >= 2 * K + 1)
	{
		const float lm = t->per_db[(h - 2 * K) % UPH_VOICE_HISTORY];
		const float lp = per;
		uint64_t c = h - 1;
		float l0 = t->per_db[c % UPH_VOICE_HISTORY];
		for (uint64_t k = h - 2 * K + 1; k < h; k++)
		{
			if (t->per_db[k % UPH_VOICE_HISTORY] < l0) { l0 = t->per_db[k % UPH_VOICE_HISTORY]; c = k; }
		}
		const float depth = fmaxf(0.0f, (lm < lp ? lm : lp) - l0);

		float recent = 0.0f;
		const uint32_t lookback = t->active_hops < UPH_VOICE_DIP_LOOKBACK ? t->active_hops : UPH_VOICE_DIP_LOOKBACK;
		for (uint32_t k = 2 * K + 1; k < lookback; k++)
		{
			const float v = t->dip_score[(h - k) % UPH_VOICE_HISTORY];
			if (v > recent) recent = v;
		}
		t->dip_score[h % UPH_VOICE_HISTORY] = depth;

		if (depth >= fmaxf(cfg->retrigger_db, UPH_VOICE_DIP_NOISE_FACTOR * recent))
		{
			if (!t->dip_cand)
			{
				t->dip_cand = true;
				t->dip_cand_pos = t->hop_end[c % UPH_VOICE_HISTORY] - hop_len * 0.5;
				t->dip_cand_hop = c;
				t->dip_cand_ref = lm;
				t->dip_cand_deadline = h + UPH_VOICE_DIP_CONFIRM_HOPS;
			}
			for (uint32_t k = 0; k <= 2 * K; k++) t->dip_score[(h - k) % UPH_VOICE_HISTORY] = 0.0f;
		}
	}
	else
	{
		t->dip_score[h % UPH_VOICE_HISTORY] = 0.0f;
	}

	if (t->dip_cand)
	{
		if (per >= t->dip_cand_ref - UPH_VOICE_DIP_RECOVER_DB)
		{
			trigger = true;
			trigger_pos = t->dip_cand_pos;
			trigger_hop = t->dip_cand_hop;
			t->dip_cand = false;
		}
		else if (h >= t->dip_cand_deadline)
		{
			t->dip_cand = false;
		}
	}

	if (per < t->per_peak_db - UPH_VOICE_GAP_ENTER_DB)
	{
		if (t->gap_hops++ == 0) { t->gap_start_pos = end_pos - hop_len; t->gap_start_hop = h; }
	}
	else if (t->gap_hops > 0)
	{
		if (t->gap_hops >= UPH_VOICE_GAP_MIN_HOPS && per > t->per_peak_db - UPH_VOICE_GAP_EXIT_DB && !trigger)
		{
			trigger = true;
			trigger_pos = t->gap_start_pos;
			trigger_hop = t->gap_start_hop;
		}
		t->gap_hops = 0;
	}

	if (trigger && trigger_pos - t->last_trigger_pos >= UPH_VOICE_MIN_RETRIGGER_MS * 0.001 * (double)t->sample_rate)
	{
		t->last_trigger_pos = trigger_pos;
		t->last_trigger_hop = trigger_hop;
		t->per_peak_db = per;
		t->gap_hops = 0;
		return true;
	}
	return false;
}

static void uph__voice_commit_pending_at(Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, float hop_ms, double end_position, int32_t prior_key, float prior_pitch, Uph_VoiceEventFn emit, void *user)
{
	const bool snap = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;
	float centre;
	if ((float)t->cand_frames * hop_ms >= cfg->stable_ms)
	{
		const uint32_t stored = t->cand_frames < UPH_VOICE_PITCH_FRAMES ? t->cand_frames : UPH_VOICE_PITCH_FRAMES;
		centre = uph__voice_median(t->cand_pitch, stored);
	}
	else if ((float)t->recent_count * hop_ms >= cfg->stable_ms)
	{
		float sum = 0.0f;
		for (uint32_t i = 0; i < t->recent_count; i++) sum += t->recent[i];
		centre = sum / (float)t->recent_count;
	}
	else
	{
		return;
	}

	const uint8_t key = uph__voice_pick_key(centre, prior_key, prior_pitch, snap, cfg);
	double onset = uph__voice_find_onset(t, t->pend_first_hop, cfg->gate_db);
	if (onset < t->pend_floor_pos) onset = t->pend_floor_pos;
	if (onset < 0.0) onset = 0.0;
	if (end_position < onset + 1.0) end_position = onset + 1.0;

	uph__voice_note_on(t, cfg, key, uph__voice_velocity(t->cand_max_db, cfg->gate_db), onset, emit, user);
	t->last_key = key;
	t->last_pitch = centre;
	t->last_end_pos = end_position;
	uph__voice_note_off(t, end_position, emit, user);
}

static void uph__voice_analyze_hop(Uph_VoiceTracker *t, const Uph_VoiceConfig *cfg, Uph_VoiceEventFn emit, void *user)
{
	const float hop_ms = 1000.0f * (float)UPH_VOICE_HOP / t->analysis_rate;
	const double hop_len = (double)UPH_VOICE_HOP * (double)t->decim;
	const double end_pos = (double)t->input_count - t->fir_delay;
	const uint64_t h = t->hop_index++;

	float energy = 0.0f;
	for (uint32_t i = 0; i < UPH_VOICE_HOP; i++)
	{
		const float v = t->ring[(t->ring_count - 1 - i) & (UPH_VOICE_RING - 1)];
		energy += v * v;
	}
	const float db = 10.0f * log10f(energy / (float)UPH_VOICE_HOP + 1e-12f);
	t->hop_db[h % UPH_VOICE_HISTORY] = db;
	t->hop_end[h % UPH_VOICE_HISTORY] = end_pos;
	t->readout_level_db = db;

	if (t->ring_count < (uint64_t)(UPH_VOICE_WINDOW + t->tau_max))
	{
		return;
	}

	const bool loud = t->loud ? (db > cfg->gate_db - 4.0f) : (db > cfg->gate_db);
	t->loud = loud;

	const uint32_t span_hops = (UPH_VOICE_WINDOW + t->tau_max + UPH_VOICE_HOP - 1) / UPH_VOICE_HOP;
	const uint32_t clean_hops = span_hops;
	bool clean = h + 1 >= clean_hops;
	for (uint32_t k = 0; clean && k < clean_hops; k++)
	{
		if (t->hop_db[(h - k) % UPH_VOICE_HISTORY] <= cfg->gate_db - 6.0f) clean = false;
	}

	bool voiced = false;
	float pitch = 0.0f;
	if (loud)
	{
		float cmnd_min = 1.0f;
		const float freq = uph__voice_yin(t, &cmnd_min);
		const float limit = (t->state == UPH_VOICE_STATE_ACTIVE) ? UPH_VOICE_YIN_VOICED_ACTIVE : UPH_VOICE_YIN_VOICED;
		if (freq >= UPH_VOICE_FMIN * 0.9f && freq <= UPH_VOICE_FMAX * 1.1f && cmnd_min < limit)
		{
			const float midi = 69.0f + 12.0f * log2f(freq / 440.0f) + cfg->tuning_cents * 0.01f;
			if (t->pitch_history_count == UPH_VOICE_MEDIAN)
			{
				for (uint32_t i = 1; i < UPH_VOICE_MEDIAN; i++) t->pitch_history[i - 1] = t->pitch_history[i];
				t->pitch_history[UPH_VOICE_MEDIAN - 1] = midi;
			}
			else
			{
				t->pitch_history[t->pitch_history_count++] = midi;
			}
			pitch = uph__voice_median(t->pitch_history, t->pitch_history_count);
			voiced = true;
		}
	}

	if (voiced)
	{
		t->unvoiced_streak = 0;
		t->last_voiced_end = end_pos;
		t->readout_midi = pitch;
	}
	else
	{
		t->unvoiced_streak++;
		if (t->unvoiced_streak >= 2) t->pitch_history_count = 0;
	}
	t->readout_voiced = voiced;

	const bool resing = t->state != UPH_VOICE_STATE_IDLE && uph__voice_detect_resing(t, cfg, h, hop_ms, hop_len, end_pos, voiced, pitch);

	const double frame_center = end_pos - 0.5 * (double)(UPH_VOICE_WINDOW + t->tau_max) * (double)t->decim;

	switch (t->state)
	{
		case UPH_VOICE_STATE_IDLE:
		{
			if (voiced && clean)
			{
				t->cand_frames = 1;
				t->cand_miss = 0;
				t->cand_sum = pitch;
				t->cand_pitch[0] = pitch;
				t->cand_max_db = db;
				t->cand_first_hop = h;
				t->pend_first_hop = h;
				t->pend_ms = hop_ms;
				t->recent[0] = pitch;
				t->recent_count = 1;
				t->recent_pos = 1;
				t->state = UPH_VOICE_STATE_PENDING;
				t->pend_floor_pos = 0.0;
				t->active_hops = 0;
				t->gap_hops = 0;
				t->per_peak_db = -100.0f;
				t->lag_est = t->analysis_rate / (440.0f * exp2f((pitch - cfg->tuning_cents * 0.01f - 69.0f) / 12.0f));
				t->lag_jump_count = 0;
				t->dip_cand = false;
				t->last_trigger_pos = (double)t->input_count;
			}
			break;
		}

		case UPH_VOICE_STATE_PENDING:
		{
			if (resing)
			{
				int32_t pending_prior = -1;
				if (t->last_key >= 0 && t->pend_first_hop > 0
					&& uph__voice_find_onset(t, t->pend_first_hop, cfg->gate_db) - t->last_end_pos < UPH_VOICE_PRIOR_WINDOW_S * (double)t->sample_rate)
				{
					pending_prior = t->last_key;
				}
				uph__voice_commit_pending_at(t, cfg, hop_ms, t->last_trigger_pos, pending_prior, t->last_pitch, emit, user);
				t->pend_floor_pos = t->last_trigger_pos;
				t->last_end_hop = (int64_t)t->last_trigger_hop;
				t->cand_frames = 0;
				t->cand_sum = 0.0f;
				t->cand_miss = 0;
				t->cand_max_db = db;
				t->cand_first_hop = h;
				t->pend_first_hop = t->last_trigger_hop + 1;
				t->pend_ms = 0.0f;
				t->recent_count = 0;
				t->recent_pos = 0;
				break;
			}

			if (!voiced)
			{
				if (++t->cand_miss > 1)
				{
					uph__voice_commit_pending(t, cfg, hop_ms, t->last_voiced_end, emit, user);
					t->last_end_hop = (int64_t)h;
					t->state = UPH_VOICE_STATE_IDLE;
				}
				break;
			}
			if (!clean)
			{
				break;
			}
			if (end_pos - (double)(UPH_VOICE_WINDOW + t->tau_max) * (double)t->decim < t->pend_floor_pos)
			{
				break;
			}
			if (t->cand_frames == 0)
			{
				t->cand_frames = 1;
				t->cand_sum = pitch;
				t->cand_pitch[0] = pitch;
				t->cand_first_hop = h;
				t->recent[0] = pitch;
				t->recent_count = 1;
				t->recent_pos = 1;
				t->pend_ms = hop_ms;
				if (db > t->cand_max_db) t->cand_max_db = db;
				break;
			}

			const float mean = t->cand_sum / (float)t->cand_frames;
			if (fabsf(pitch - mean) > UPH_VOICE_CAND_SPREAD)
			{
				if (fabsf(pitch - mean) > UPH_VOICE_JUMP) uph__voice_commit_pending(t, cfg, hop_ms, end_pos - hop_len - 0.5 * (double)(UPH_VOICE_WINDOW + t->tau_max) * (double)t->decim, emit, user);
				t->cand_frames = 1;
				t->cand_sum = pitch;
				t->cand_pitch[0] = pitch;
				t->cand_max_db = db;
				t->cand_first_hop = h;
				t->cand_miss = 0;
			}
			else
			{
				if (t->cand_frames < UPH_VOICE_PITCH_FRAMES) t->cand_pitch[t->cand_frames] = pitch;
				t->cand_frames++;
				t->cand_sum += pitch;
				if (db > t->cand_max_db) t->cand_max_db = db;
			}

			t->pend_ms += hop_ms;
			t->recent[t->recent_pos] = pitch;
			t->recent_pos = (t->recent_pos + 1) % 24;
			if (t->recent_count < 24) t->recent_count++;
			if (db > t->cand_max_db) t->cand_max_db = db;

			const bool snap_now = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;
			const bool forced = t->pend_ms >= UPH_VOICE_FORCE_MS;
			float centre = 0.0f;
			uint64_t first_hop = t->cand_first_hop;
			bool decide = false;

			int32_t prior_key = -1;
			if (t->last_key >= 0)
			{
				double onset_estimate = uph__voice_find_onset(t, t->cand_first_hop, cfg->gate_db);
				if (onset_estimate < t->pend_floor_pos) onset_estimate = t->pend_floor_pos;
				if (onset_estimate - t->last_end_pos < UPH_VOICE_PRIOR_WINDOW_S * (double)t->sample_rate) prior_key = t->last_key;
			}

			if (forced)
			{
				float sum = 0.0f;
				for (uint32_t i = 0; i < t->recent_count; i++) sum += t->recent[i];
				centre = sum / (float)t->recent_count;
				first_hop = t->pend_first_hop;
				decide = true;
			}
			else if (uph__voice_resolve(t->cand_pitch, t->cand_frames, hop_ms, cfg, prior_key, t->last_pitch, &centre))
			{
				decide = true;
			}

			if (decide)
			{
				const uint8_t key = uph__voice_pick_key(centre, prior_key, t->last_pitch, snap_now, cfg);
				double onset = uph__voice_find_onset(t, first_hop, cfg->gate_db);
				if (onset < t->pend_floor_pos) onset = t->pend_floor_pos;
				if (onset < 0.0) onset = 0.0;

				uph__voice_note_on(t, cfg, key, uph__voice_velocity(t->cand_max_db, cfg->gate_db), onset, emit, user);
				t->state = UPH_VOICE_STATE_ACTIVE;
				t->unvoiced_ms = 0.0f;
				t->change_key = -1;
				t->change_frames = 0;
				t->trail_count = 0;
				t->trail_pos = 0;
				t->env_peak = t->cand_max_db;
				t->since_trigger_ms = 0.0;
				t->retrig_pending = false;
				t->prior_key = -1;
				if (t->last_trigger_pos < onset) t->last_trigger_pos = onset;
			}
			break;
		}

		case UPH_VOICE_STATE_ACTIVE:
		{
			t->since_trigger_ms += hop_ms;

			t->env_peak -= UPH_VOICE_PEAK_DECAY_DB_S * hop_ms * 0.001f;
			if (db > t->env_peak) t->env_peak = db;

			double resing_pos = 0.0;
			uint64_t resing_hop = 0;
			if (resing)
			{
				resing_pos = t->last_trigger_pos;
				resing_hop = t->last_trigger_hop;
				(void)resing_hop;
				if (t->retrig_pending) uph__voice_finish_retrigger(t, cfg, emit, user);
				t->retrig_pending = true;
				t->retrig_pos = resing_pos;
				t->retrig_frames = 0;
				t->retrig_sum = 0.0f;
				t->retrig_max_db = db;
				t->prior_key = t->cur_key;
				t->prior_pitch = uph__voice_note_pitch(t);
			}

			if (voiced)
			{
				t->unvoiced_ms = 0.0f;
				const bool snap = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;

				if (t->retrig_pending)
				{
					const double window_start = end_pos - (double)(UPH_VOICE_WINDOW + t->tau_max) * (double)t->decim;
					if (window_start >= t->retrig_pos)
					{
						if (t->retrig_frames > 0 && fabsf(pitch - t->retrig_sum / (float)t->retrig_frames) > UPH_VOICE_CAND_SPREAD)
						{
							t->retrig_frames = 0;
							t->retrig_sum = 0.0f;
						}
						if (t->retrig_frames < UPH_VOICE_PITCH_FRAMES) t->retrig_pitch[t->retrig_frames] = pitch;
						t->retrig_frames++;
						t->retrig_sum += pitch;
						if (db > t->retrig_max_db) t->retrig_max_db = db;

						float retrig_centre = 0.0f;
						if (uph__voice_resolve(t->retrig_pitch, t->retrig_frames, hop_ms, cfg, t->prior_key, t->prior_pitch, &retrig_centre))
						{
							const uint8_t key = uph__voice_pick_key(retrig_centre, t->prior_key, t->prior_pitch, snap, cfg);
							const uint8_t velocity = uph__voice_velocity(t->retrig_max_db, cfg->gate_db);
							uph__voice_note_off(t, t->retrig_pos, emit, user);
							uph__voice_note_on(t, cfg, key, velocity, t->retrig_pos, emit, user);
							t->retrig_pending = false;
							t->change_key = -1;
							t->change_frames = 0;
							t->since_trigger_ms = 0.0;
							t->env_peak = t->retrig_max_db;
						}
					}
					break;
				}

				t->note_pitch_sum += pitch;
				t->note_pitch_n++;

				if (t->retune_open)
				{
					if (end_pos - t->note_onset_pos > UPH_VOICE_RETUNE_WINDOW_S * (double)t->sample_rate)
					{
						t->retune_open = false;
					}
					else
					{
						if (t->retune_prev >= 0.0f && fabsf(pitch - t->retune_prev) < 0.03f)
						{
							if (++t->retune_still >= UPH_VOICE_RETUNE_STILL) t->retune_open = false;
						}
						else
						{
							t->retune_still = 0;
						}
						if (fabsf(pitch - t->retune_from) > 0.15f)
						{
							const int8_t dir = pitch > t->retune_from ? 1 : -1;
							if (t->retune_dir == 0) t->retune_dir = dir;
							else if (dir != t->retune_dir) t->retune_open = false;
						}
						t->retune_prev = pitch;
					}
				}

				const uint8_t new_key = uph_voice_snap_key(pitch, snap, cfg->scale_mask, cfg->scale_root);
				const float distance_current = fabsf(pitch - (float)t->cur_key);
				const float distance_new = fabsf(pitch - (float)new_key);

				t->trail[t->trail_pos] = pitch;
				t->trail_pos = (t->trail_pos + 1) % UPH_VOICE_TRAIL_FRAMES;
				if (t->trail_count < UPH_VOICE_TRAIL_FRAMES) t->trail_count++;
				float trail_mean = 0.0f;
				for (uint32_t i = 0; i < t->trail_count; i++) trail_mean += t->trail[i];
				trail_mean /= (float)t->trail_count;
				const uint8_t trail_key = uph_voice_snap_key(trail_mean, snap, cfg->scale_mask, cfg->scale_root);
				const bool trail_agrees = (int32_t)trail_key != t->cur_key
					&& fabsf(trail_mean - (float)t->cur_key) - fabsf(trail_mean - (float)trail_key) > UPH_VOICE_TRAIL_MARGIN;

				if ((int32_t)new_key != t->cur_key && distance_current - distance_new > UPH_VOICE_SWITCH_MARGIN)
				{
					if ((int32_t)new_key == t->change_key)
					{
						t->change_frames++;
					}
					else
					{
						t->change_key = new_key;
						t->change_frames = 1;
						t->change_pos = frame_center;
					}

					const int32_t step = (int32_t)new_key - t->cur_key;
					const bool slide = t->retune_open && t->retune_dir != 0 && abs(step) <= 2 && (step > 0) == (t->retune_dir > 0);
					if (slide && (float)t->change_frames * hop_ms >= cfg->change_ms)
					{
						uph__voice_retune(t, cfg, new_key, emit, user);
						t->trail_count = 0;
						t->trail_pos = 0;
						t->change_key = -1;
						t->change_frames = 0;
					}
					else if ((float)t->change_frames * hop_ms >= cfg->change_ms && trail_agrees)
					{
						t->trail_count = 0;
						t->trail_pos = 0;
						const uint8_t velocity = uph__voice_velocity(t->env_peak, cfg->gate_db);
						double position = t->change_pos;
						if (position < 0.0) position = 0.0;
						uph__voice_note_off(t, position, emit, user);
						uph__voice_note_on(t, cfg, new_key, velocity, position, emit, user);
						t->change_key = -1;
						t->change_frames = 0;
						t->since_trigger_ms = 0.0;
					}
				}
				else
				{
					t->change_key = -1;
					t->change_frames = 0;
				}
			}
			else
			{
				t->unvoiced_ms += hop_ms;
				if (t->unvoiced_ms >= cfg->release_ms)
				{
					if (t->retrig_pending && t->last_voiced_end > t->retrig_pos) uph__voice_finish_retrigger(t, cfg, emit, user);
					t->last_key = t->cur_key;
					t->last_pitch = uph__voice_note_pitch(t);
					t->last_end_pos = t->last_voiced_end;
					uph__voice_note_off(t, t->last_voiced_end, emit, user);
					t->retrig_pending = false;
					t->state = UPH_VOICE_STATE_IDLE;
					t->last_end_hop = (int64_t)h;
				}
			}
			break;
		}
	}
}

void uph_voice_tracker_process(
	Uph_VoiceTracker *t,
	const Uph_VoiceConfig *cfg,
	const float *mono,
	uint32_t frame_count,
	Uph_VoiceEventFn emit,
	void *user)
{
	const uint32_t taps = t->fir_taps;
	for (uint32_t i = 0; i < frame_count; i++)
	{
		const float x = mono[i];
		t->input_count++;

		if (taps > 1)
		{
			t->fir_history[t->fir_pos] = x;
			t->fir_history[t->fir_pos + taps] = x;
			t->fir_pos++;
			if (t->fir_pos >= taps) t->fir_pos = 0;
		}

		if (++t->decim_phase < t->decim)
		{
			continue;
		}
		t->decim_phase = 0;

		float y;
		if (taps > 1)
		{
			const float *window = &t->fir_history[t->fir_pos];
			float sum = 0.0f;
			for (uint32_t k = 0; k < taps; k++) sum += t->fir[k] * window[k];
			y = sum;
		}
		else
		{
			y = x;
		}

		t->ring[t->ring_count & (UPH_VOICE_RING - 1)] = y;
		t->ring_count++;

		if (++t->hop_phase >= UPH_VOICE_HOP)
		{
			t->hop_phase = 0;
			uph__voice_analyze_hop(t, cfg, emit, user);
		}
	}
}

void uph_voice_tracker_release_all(Uph_VoiceTracker *t, Uph_VoiceEventFn emit, void *user)
{
	if (t->state == UPH_VOICE_STATE_ACTIVE && t->active_count > 0)
	{
		uph__voice_note_off(t, (double)t->input_count, emit, user);
	}
	t->state = UPH_VOICE_STATE_IDLE;
	t->retrig_pending = false;
	t->pitch_history_count = 0;
	t->unvoiced_streak = 0;
	t->loud = false;
	t->readout_voiced = false;
	t->last_end_hop = (int64_t)t->hop_index - 1;
}
