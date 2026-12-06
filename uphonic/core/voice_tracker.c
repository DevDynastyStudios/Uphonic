#include <math.h>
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
#define UPH_VOICE_MIN_RETRIGGER_MS	80.0
#define UPH_VOICE_PEAK_DECAY_DB_S	12.0f
#define UPH_VOICE_DIP_EXPIRE_MS		150.0
#define UPH_VOICE_AMBIGUOUS_MARGIN	0.50f
#define UPH_VOICE_AMBIGUOUS_MS		200.0f
#define UPH_VOICE_WOBBLE_RANGE		0.30f
#define UPH_VOICE_JUMP			1.4f
#define UPH_VOICE_FORCE_MS		320.0f
#define UPH_VOICE_TRAIL_FRAMES		15
#define UPH_VOICE_TRAIL_MARGIN		0.20
#define UPH_VOICE_PITCH_FRAMES		32

void uph_voice_config_default(Uph_VoiceConfig *config)
{
	config->gate_db = -42.0f;
	config->stable_ms = 32.0f;
	config->change_ms = 45.0f;
	config->release_ms = 70.0f;
	config->retrigger_db = 6.0f;
	config->tuning_cents = 0.0f;
	config->scale_snap = false;
	config->scale_mask = 0x0FFF;
	config->scale_root = 0;
	config->chord_mode = UPH_VOICE_CHORD_OFF;
	config->chord_type = UPH_VOICE_CHORD_TYPE_TRIAD;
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
	for (uint32_t i = 0; i < t->active_count; i++)
	{
		Uph_VoiceEvent event;
		event.position = position;
		event.key = t->active_keys[i];
		event.note_on = true;
		event.velocity = (t->active_keys[i] == key) ? velocity : (uint8_t)((velocity * 9) / 10);
		if (event.velocity < 1) event.velocity = 1;
		if (emit) emit(user, &event);
	}
}

static void uph__voice_note_off(Uph_VoiceTracker *t, double position, Uph_VoiceEventFn emit, void *user)
{
	for (uint32_t i = 0; i < t->active_count; i++)
	{
		Uph_VoiceEvent event;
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

static bool uph__voice_resolve(const float *pitches, uint32_t frames, float hop_ms, const Uph_VoiceConfig *cfg, float *centre_out)
{
	const float elapsed_ms = (float)frames * hop_ms;
	if (frames == 0 || elapsed_ms < cfg->stable_ms) return false;

	const uint32_t stored = frames < UPH_VOICE_PITCH_FRAMES ? frames : UPH_VOICE_PITCH_FRAMES;
	float centre = uph__voice_median(pitches, stored);
	float lo = pitches[0], hi = pitches[0], sum = pitches[0];
	for (uint32_t i = 1; i < stored; i++)
	{
		if (pitches[i] < lo) lo = pitches[i];
		if (pitches[i] > hi) hi = pitches[i];
		sum += pitches[i];
	}

	const bool snap = cfg->scale_snap || cfg->chord_mode != UPH_VOICE_CHORD_OFF;
	const bool wobbly = (hi - lo) > UPH_VOICE_WOBBLE_RANGE;
	const bool unresolved = elapsed_ms < UPH_VOICE_AMBIGUOUS_MS && frames < UPH_VOICE_PITCH_FRAMES
		&& (wobbly || uph__voice_key_margin(centre, snap, cfg->scale_mask, cfg->scale_root) < UPH_VOICE_AMBIGUOUS_MARGIN);
	if (unresolved) return false;

	if (elapsed_ms >= cfg->stable_ms + 40.0f) centre = sum / (float)stored;
	*centre_out = centre;
	return true;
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
			}
			break;
		}

		case UPH_VOICE_STATE_PENDING:
		{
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

			if (forced)
			{
				float sum = 0.0f;
				for (uint32_t i = 0; i < t->recent_count; i++) sum += t->recent[i];
				centre = sum / (float)t->recent_count;
				first_hop = t->pend_first_hop;
				decide = true;
			}
			else if (uph__voice_resolve(t->cand_pitch, t->cand_frames, hop_ms, cfg, &centre))
			{
				decide = true;
			}

			if (decide)
			{
				const uint8_t key = uph_voice_snap_key(centre, snap_now, cfg->scale_mask, cfg->scale_root);
				double onset = uph__voice_find_onset(t, first_hop, cfg->gate_db);
				if (onset < 0.0) onset = 0.0;

				uph__voice_note_on(t, cfg, key, uph__voice_velocity(t->cand_max_db, cfg->gate_db), onset, emit, user);
				t->state = UPH_VOICE_STATE_ACTIVE;
				t->unvoiced_ms = 0.0f;
				t->change_key = -1;
				t->change_frames = 0;
				t->trail_count = 0;
				t->trail_pos = 0;
				t->env_peak = t->cand_max_db;
				t->env_valley = db;
				t->env_dipped = false;
				t->env_valley_age_ms = 0.0;
				t->since_trigger_ms = 0.0;
				t->retrig_pending = false;
			}
			break;
		}

		case UPH_VOICE_STATE_ACTIVE:
		{
			t->since_trigger_ms += hop_ms;

			if (cfg->retrigger_db > 0.0f)
			{
				t->env_peak -= UPH_VOICE_PEAK_DECAY_DB_S * hop_ms * 0.001f;
				if (db >= t->env_peak)
				{
					t->env_peak = db;
					t->env_valley = db;
					t->env_dipped = false;
				}
				else
				{
					if (db < t->env_valley)
					{
						t->env_valley = db;
						t->env_valley_pos = end_pos - hop_len * 0.5;
						t->env_valley_age_ms = 0.0;
					}
					else
					{
						t->env_valley_age_ms += hop_ms;
					}
					if (t->env_peak - t->env_valley >= cfg->retrigger_db) t->env_dipped = true;
					if (t->env_dipped && t->env_valley_age_ms > UPH_VOICE_DIP_EXPIRE_MS)
					{
						t->env_dipped = false;
						t->env_peak = db;
						t->env_valley = db;
					}
				}

				if (t->env_dipped && voiced && !t->retrig_pending
					&& db >= t->env_valley + cfg->retrigger_db * 0.6f
					&& t->since_trigger_ms >= UPH_VOICE_MIN_RETRIGGER_MS)
				{
					t->retrig_pending = true;
					t->retrig_pos = t->env_valley_pos;
					t->retrig_frames = 0;
					t->retrig_sum = 0.0f;
					t->retrig_max_db = db;
					t->env_peak = db;
					t->env_valley = db;
					t->env_dipped = false;
				}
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
						if (uph__voice_resolve(t->retrig_pitch, t->retrig_frames, hop_ms, cfg, &retrig_centre))
						{
							const uint8_t key = uph_voice_snap_key(retrig_centre, snap, cfg->scale_mask, cfg->scale_root);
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

					if ((float)t->change_frames * hop_ms >= cfg->change_ms && trail_agrees)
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
