#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "audio_to_midi.h"
#include "voice_poly.h"

#define UPH_A2M_CHUNK				4096
#define UPH_A2M_TAIL_S				0.5
#define UPH_A2M_MIN_NOTE_S			0.03
#define UPH_A2M_FFT					4096
#define UPH_A2M_HARMONICS			10
#define UPH_A2M_ENV_HARMONICS		4
#define UPH_A2M_ENV_STEPS			32
#define UPH_A2M_ENV_LEAD			16
#define UPH_A2M_ENV_PEAK_BACK		4
#define UPH_A2M_ENV_HOP_S			0.0075
#define UPH_A2M_BODY_S				0.03
#define UPH_A2M_LONG_NOTE_S			0.25
#define UPH_A2M_HARMONIC_SPREAD		0.03
#define UPH_A2M_FLOOR_DB			-50.0f
#define UPH_A2M_FEATURES			(UPH_A2M_HARMONICS + 5)
#define UPH_A2M_OCTAVE_FUND_DB		-20.0f
#define UPH_A2M_OCTAVE_GAP_DB		15.0f
#define UPH_A2M_MIN_LAYER_NOTES		6
#define UPH_A2M_SILHOUETTE_MIN		0.25f
#define UPH_A2M_MIN_SEPARATION		2.0f
#define UPH_A2M_SILHOUETTE_CAP		600
#define UPH_A2M_KMEANS_ITERS		60
#define UPH_A2M_KMEANS_RESTARTS		4
#define UPH_A2M_PI					3.14159265358979323846

static void uph__a2m_fix_octaves(const float *mono, uint64_t frame_count, double sample_rate, Uph_AudioNote *notes, uint32_t count);

typedef struct
{
	Uph_AudioNote *notes;
	uint32_t count;
	uint32_t capacity;
	double sample_rate;
	double open_start[128];
	uint8_t open_velocity[128];
	bool open[128];
}
Uph__A2MCollector;

static void uph__a2m_close(Uph__A2MCollector *c, uint8_t key, double end_frames)
{
	if (!c->open[key])
		return;

	c->open[key] = false;
	const double start = fmax(0.0, c->open_start[key] / c->sample_rate);
	const double end = end_frames / c->sample_rate;
	if (end - start < UPH_A2M_MIN_NOTE_S)
		return;

	if (c->count == c->capacity)
	{
		const uint32_t capacity = c->capacity ? c->capacity * 2 : 256;
		Uph_AudioNote *grown = realloc(c->notes, capacity * sizeof(*grown));
		if (!grown)
			return;
		c->notes = grown;
		c->capacity = capacity;
	}

	c->notes[c->count++] = (Uph_AudioNote){
		.start_seconds = start,
		.end_seconds = end,
		.key = key,
		.velocity = c->open_velocity[key]
	};
}

static void uph__a2m_emit(void *user, const Uph_VoiceEvent *event)
{
	Uph__A2MCollector *c = user;
	if (event->key >= 128)
		return;

	if (event->retune)
	{
		if (event->from_key >= 128 || !c->open[event->from_key] || event->from_key == event->key)
			return;

		uph__a2m_close(c, event->key, event->position);
		c->open[event->key] = true;
		c->open_start[event->key] = c->open_start[event->from_key];
		c->open_velocity[event->key] = c->open_velocity[event->from_key];
		c->open[event->from_key] = false;
		return;
	}

	uph__a2m_close(c, event->key, event->position);
	if (event->note_on)
	{
		c->open[event->key] = true;
		c->open_start[event->key] = event->position;
		c->open_velocity[event->key] = event->velocity ? event->velocity : 100;
	}
}

static int uph__a2m_compare_start(const void *a, const void *b)
{
	const Uph_AudioNote *x = a;
	const Uph_AudioNote *y = b;
	if (x->start_seconds != y->start_seconds)
		return x->start_seconds < y->start_seconds ? -1 : 1;
	return (int)x->key - (int)y->key;
}

uint32_t uph_audio_to_midi_detect(const float *mono, uint64_t frame_count, float sample_rate, const atomic_bool *cancel, Uph_AudioNote **out_notes)
{
	*out_notes = NULL;
	if (!mono || frame_count == 0 || sample_rate <= 0.0f)
		return 0;

	Uph_PolyTracker *tracker = malloc(sizeof(*tracker));
	Uph__A2MCollector *c = calloc(1, sizeof(*c));
	float *silence = calloc(UPH_A2M_CHUNK, sizeof(float));
	if (!tracker || !c || !silence)
	{
		free(tracker);
		free(c);
		free(silence);
		return 0;
	}

	c->sample_rate = sample_rate;
	uph_poly_tracker_init(tracker, sample_rate);

	Uph_VoiceConfig config;
	uph_voice_config_default(&config);
	config.mode = UPH_VOICE_MODE_POLY;
	config.max_voices = UPH_POLY_MAX_VOICES;

	bool cancelled = false;
	for (uint64_t pos = 0; pos < frame_count; pos += UPH_A2M_CHUNK)
	{
		if (cancel && atomic_load_explicit(cancel, memory_order_relaxed))
		{
			cancelled = true;
			break;
		}

		const uint64_t left = frame_count - pos;
		const uint32_t n = left < UPH_A2M_CHUNK ? (uint32_t)left : UPH_A2M_CHUNK;
		uph_poly_tracker_process(tracker, &config, mono + pos, n, uph__a2m_emit, c);
	}

	if (!cancelled)
	{
		const uint64_t tail = (uint64_t)(UPH_A2M_TAIL_S * sample_rate);
		for (uint64_t fed = 0; fed < tail; fed += UPH_A2M_CHUNK)
			uph_poly_tracker_process(tracker, &config, silence, UPH_A2M_CHUNK, uph__a2m_emit, c);
		uph_poly_tracker_release_all(tracker, uph__a2m_emit, c);

		for (uint32_t key = 0; key < 128; key++)
			uph__a2m_close(c, (uint8_t)key, (double)frame_count);
	}

	const double length = (double)frame_count / sample_rate;
	uint32_t count = 0;
	for (uint32_t i = 0; i < c->count && !cancelled; i++)
	{
		Uph_AudioNote note = c->notes[i];
		note.end_seconds = fmin(note.end_seconds, length);
		if (note.end_seconds - note.start_seconds >= UPH_A2M_MIN_NOTE_S)
			c->notes[count++] = note;
	}

	if (cancelled || count == 0)
	{
		free(c->notes);
		count = 0;
	}
	else
	{
		uph__a2m_fix_octaves(mono, frame_count, sample_rate, c->notes, count);
		qsort(c->notes, count, sizeof(Uph_AudioNote), uph__a2m_compare_start);
		*out_notes = c->notes;
	}

	free(tracker);
	free(c);
	free(silence);
	return count;
}

typedef struct
{
	float *hann[3];
	uint32_t hann_size[3];
	float re[UPH_A2M_FFT];
	float im[UPH_A2M_FFT];
	float frame[UPH_A2M_FFT];
}
Uph__A2MScratch;

static const float *uph__a2m_hann(Uph__A2MScratch *s, uint32_t n)
{
	for (uint32_t i = 0; i < 3; i++)
	{
		if (s->hann_size[i] == n)
			return s->hann[i];
		if (s->hann_size[i] == 0)
		{
			s->hann[i] = malloc(n * sizeof(float));
			if (!s->hann[i])
				return NULL;
			for (uint32_t j = 0; j < n; j++)
				s->hann[i][j] = (float)(0.5 - 0.5 * cos(2.0 * UPH_A2M_PI * j / (double)(n - 1)));
			s->hann_size[i] = n;
			return s->hann[i];
		}
	}
	return NULL;
}

static void uph__a2m_fft(float *re, float *im, uint32_t n)
{
	for (uint32_t i = 1, j = 0; i < n; i++)
	{
		uint32_t bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j)
		{
			float t = re[i]; re[i] = re[j]; re[j] = t;
			t = im[i]; im[i] = im[j]; im[j] = t;
		}
	}

	for (uint32_t len = 2; len <= n; len <<= 1)
	{
		const double angle = -2.0 * UPH_A2M_PI / (double)len;
		const double w_re = cos(angle), w_im = sin(angle);
		for (uint32_t i = 0; i < n; i += len)
		{
			double c_re = 1.0, c_im = 0.0;
			for (uint32_t k = 0; k < len / 2; k++)
			{
				const uint32_t a = i + k, b = i + k + len / 2;
				const float t_re = (float)(re[b] * c_re - im[b] * c_im);
				const float t_im = (float)(re[b] * c_im + im[b] * c_re);
				re[b] = re[a] - t_re;
				im[b] = im[a] - t_im;
				re[a] += t_re;
				im[a] += t_im;
				const double next = c_re * w_re - c_im * w_im;
				c_im = c_re * w_im + c_im * w_re;
				c_re = next;
			}
		}
	}
}

static double uph__a2m_goertzel(const float *x, const float *window, uint32_t n, double freq, double sample_rate)
{
	const double coeff = 2.0 * cos(2.0 * UPH_A2M_PI * freq / sample_rate);
	double s1 = 0.0, s2 = 0.0;
	for (uint32_t i = 0; i < n; i++)
	{
		const double s0 = (double)(x[i] * window[i]) + coeff * s1 - s2;
		s2 = s1;
		s1 = s0;
	}
	return s1 * s1 + s2 * s2 - coeff * s1 * s2;
}

static void uph__a2m_harmonic_power(const float *mono, uint64_t frame_count, double sample_rate, uint64_t start, double f0, Uph__A2MScratch *s, double power[UPH_A2M_HARMONICS])
{
	const float *window = uph__a2m_hann(s, UPH_A2M_FFT);
	if (!window)
		return;

	for (uint32_t i = 0; i < UPH_A2M_FFT; i++)
	{
		const uint64_t at = start + i;
		s->re[i] = at < frame_count ? mono[at] * window[i] : 0.0f;
		s->im[i] = 0.0f;
	}
	uph__a2m_fft(s->re, s->im, UPH_A2M_FFT);

	const double bin_hz = sample_rate / UPH_A2M_FFT;
	for (uint32_t h = 0; h < UPH_A2M_HARMONICS; h++)
	{
		const double freq = f0 * (h + 1);
		if (freq >= sample_rate * 0.5)
			break;

		const double spread = fmax(freq * UPH_A2M_HARMONIC_SPREAD, bin_hz);
		const uint32_t lo = (uint32_t)fmax(1.0, floor((freq - spread) / bin_hz));
		const uint32_t hi = (uint32_t)fmin(UPH_A2M_FFT / 2 - 1, ceil((freq + spread) / bin_hz));
		double best = 0.0;
		for (uint32_t b = lo; b <= hi; b++)
			best = fmax(best, (double)s->re[b] * s->re[b] + (double)s->im[b] * s->im[b]);
		power[h] += best;
	}
}

static void uph__a2m_relative_db(const double power[UPH_A2M_HARMONICS], float out[UPH_A2M_HARMONICS])
{
	double strongest = 0.0;
	for (uint32_t h = 0; h < UPH_A2M_HARMONICS; h++)
		strongest = fmax(strongest, power[h]);

	for (uint32_t h = 0; h < UPH_A2M_HARMONICS; h++)
	{
		const float rel = strongest > 0.0 ? (float)(10.0 * log10(power[h] / strongest + 1e-12)) : UPH_A2M_FLOOR_DB;
		out[h] = fmaxf(UPH_A2M_FLOOR_DB, rel);
	}
}

static void uph__a2m_free_scratch(Uph__A2MScratch *s)
{
	for (uint32_t i = 0; i < 3; i++)
		free(s->hann[i]);
	free(s);
}

static void uph__a2m_fix_octaves(const float *mono, uint64_t frame_count, double sample_rate, Uph_AudioNote *notes, uint32_t count)
{
	Uph__A2MScratch *s = calloc(1, sizeof(*s));
	if (!s)
		return;

	for (uint32_t i = 0; i < count; i++)
	{
		Uph_AudioNote *note = &notes[i];
		if (note->key + 12 >= 128)
			continue;

		const double f0 = 440.0 * pow(2.0, ((double)note->key - 69.0) / 12.0);
		const uint64_t body = (uint64_t)((note->start_seconds + UPH_A2M_BODY_S) * sample_rate);
		double power[UPH_A2M_HARMONICS] = {0};
		uph__a2m_harmonic_power(mono, frame_count, sample_rate, body > UPH_A2M_FFT / 4 ? body - UPH_A2M_FFT / 4 : 0, f0, s, power);

		float rel[UPH_A2M_HARMONICS];
		uph__a2m_relative_db(power, rel);
		const float odd = (rel[0] + rel[2] + rel[4] + rel[6]) / 4.0f;
		const float even = (rel[1] + rel[3] + rel[5] + rel[7]) / 4.0f;
		if (rel[0] < UPH_A2M_OCTAVE_FUND_DB && odd < even - UPH_A2M_OCTAVE_GAP_DB)
			note->key += 12;
	}

	uph__a2m_free_scratch(s);
}

static void uph__a2m_note_features(const float *mono, uint64_t frame_count, double sample_rate, const Uph_AudioNote *note, Uph__A2MScratch *s, float out[UPH_A2M_FEATURES])
{
	const double f0 = 440.0 * pow(2.0, ((double)note->key - 69.0) / 12.0);
	const uint64_t onset = (uint64_t)(note->start_seconds * sample_rate);
	const uint64_t end = (uint64_t)(note->end_seconds * sample_rate);

	uint32_t env_n = 1024;
	while (env_n < UPH_A2M_FFT && env_n * f0 / sample_rate < 6.0)
		env_n <<= 1;
	const float *env_window = uph__a2m_hann(s, env_n);

	float env_db[UPH_A2M_ENV_LEAD + UPH_A2M_ENV_STEPS];
	uint32_t env_count = 0;
	const uint64_t env_hop = (uint64_t)(UPH_A2M_ENV_HOP_S * sample_rate);
	const uint64_t lead = (uint64_t)UPH_A2M_ENV_LEAD * env_hop;
	const uint64_t env_start = onset > lead + env_n / 2 ? onset - lead - env_n / 2 : 0;
	const uint64_t first_center = env_start + env_n / 2;
	const uint32_t onset_step = onset > first_center ? (uint32_t)((onset - first_center) / env_hop) : 0;
	for (uint32_t k = 0; k < UPH_A2M_ENV_LEAD + UPH_A2M_ENV_STEPS && env_window; k++)
	{
		const uint64_t at = env_start + k * env_hop;
		if ((at + env_n / 2 > end && k > onset_step + 2) || at + env_n > frame_count)
			break;

		double power = 0.0;
		for (uint32_t h = 1; h <= UPH_A2M_ENV_HARMONICS && f0 * h < sample_rate * 0.5; h++)
			power += uph__a2m_goertzel(mono + at, env_window, env_n, f0 * h, sample_rate);
		env_db[env_count++] = (float)(10.0 * log10(power + 1e-12));
	}

	uint32_t peak = onset_step < env_count ? onset_step : 0;
	const uint32_t search_from = onset_step > UPH_A2M_ENV_PEAK_BACK ? onset_step - UPH_A2M_ENV_PEAK_BACK : 0;
	for (uint32_t k = search_from; k < env_count; k++)
		if (env_db[k] > env_db[peak])
			peak = k;

	float attack_ms = 1.0f;
	if (env_count > 0)
	{
		uint32_t rise_lo = peak;
		while (rise_lo > 0 && env_db[rise_lo - 1] > env_db[peak] - 20.0f && env_db[rise_lo - 1] < env_db[rise_lo] + 1.0f)
			rise_lo--;
		uint32_t rise_hi = rise_lo;
		while (rise_hi < peak && env_db[rise_hi] < env_db[peak] - 3.0f)
			rise_hi++;
		attack_ms += (float)((rise_hi - rise_lo) * UPH_A2M_ENV_HOP_S * 1000.0);
	}

	float decay = 0.0f;
	if (env_count >= peak + 6)
	{
		const float span_ms = (float)((env_count - 1 - peak) * UPH_A2M_ENV_HOP_S * 1000.0);
		decay = (env_db[env_count - 1] - env_db[peak]) / span_ms * 100.0f;
		decay = fmaxf(-40.0f, fminf(10.0f, decay));
	}
	peak = peak > onset_step ? peak - onset_step : 0;

	double power[UPH_A2M_HARMONICS] = {0};
	const uint64_t body = onset + (uint64_t)(fmax(UPH_A2M_BODY_S, peak * UPH_A2M_ENV_HOP_S) * sample_rate);
	uph__a2m_harmonic_power(mono, frame_count, sample_rate, body > UPH_A2M_FFT / 4 ? body - UPH_A2M_FFT / 4 : 0, f0, s, power);
	if (note->end_seconds - note->start_seconds > UPH_A2M_LONG_NOTE_S)
	{
		const uint64_t middle = onset + (end - onset) / 2;
		uph__a2m_harmonic_power(mono, frame_count, sample_rate, middle > UPH_A2M_FFT / 2 ? middle - UPH_A2M_FFT / 2 : 0, f0, s, power);
	}

	uph__a2m_relative_db(power, out);

	double weighted = 0.0, total = 0.0;
	for (uint32_t h = 0; h < UPH_A2M_HARMONICS; h++)
	{
		const double amplitude = sqrt(power[h]);
		weighted += amplitude * (h + 1);
		total += amplitude;
	}

	out[UPH_A2M_HARMONICS + 0] = total > 0.0 ? (float)log2(weighted / total) : 0.0f;
	out[UPH_A2M_HARMONICS + 1] = log10f(attack_ms);
	out[UPH_A2M_HARMONICS + 2] = decay;
	out[UPH_A2M_HARMONICS + 3] = (float)note->key / 12.0f;
	out[UPH_A2M_HARMONICS + 4] = (out[2] + out[4] + out[6] + out[8]) / 4.0f - (out[1] + out[3] + out[5] + out[7] + out[9]) / 5.0f;
}

static float uph__a2m_dist2(const float *a, const float *b)
{
	float sum = 0.0f;
	for (uint32_t i = 0; i < UPH_A2M_FEATURES; i++)
	{
		const float d = a[i] - b[i];
		sum += d * d;
	}
	return sum;
}

static uint32_t uph__a2m_random(uint32_t *seed)
{
	*seed = *seed * 1664525u + 1013904223u;
	return *seed >> 8;
}

static float uph__a2m_kmeans(const float *x, uint32_t n, uint32_t k, uint32_t *seed, uint8_t *labels, float *centroids, float *dist)
{
	memcpy(centroids, x + (uph__a2m_random(seed) % n) * UPH_A2M_FEATURES, UPH_A2M_FEATURES * sizeof(float));
	for (uint32_t c = 1; c < k; c++)
	{
		double total = 0.0;
		for (uint32_t i = 0; i < n; i++)
		{
			float best = INFINITY;
			for (uint32_t j = 0; j < c; j++)
				best = fminf(best, uph__a2m_dist2(x + i * UPH_A2M_FEATURES, centroids + j * UPH_A2M_FEATURES));
			dist[i] = best;
			total += best;
		}

		double pick = (double)(uph__a2m_random(seed) & 0xFFFFFF) / (double)0x1000000 * total;
		uint32_t chosen = n - 1;
		for (uint32_t i = 0; i < n; i++)
		{
			pick -= dist[i];
			if (pick <= 0.0)
			{
				chosen = i;
				break;
			}
		}
		memcpy(centroids + c * UPH_A2M_FEATURES, x + chosen * UPH_A2M_FEATURES, UPH_A2M_FEATURES * sizeof(float));
	}

	float inertia = 0.0f;
	for (uint32_t iter = 0; iter < UPH_A2M_KMEANS_ITERS; iter++)
	{
		bool changed = iter == 0;
		inertia = 0.0f;
		for (uint32_t i = 0; i < n; i++)
		{
			uint8_t best_label = 0;
			float best = INFINITY;
			for (uint32_t c = 0; c < k; c++)
			{
				const float d = uph__a2m_dist2(x + i * UPH_A2M_FEATURES, centroids + c * UPH_A2M_FEATURES);
				if (d < best)
				{
					best = d;
					best_label = (uint8_t)c;
				}
			}
			changed |= labels[i] != best_label;
			labels[i] = best_label;
			dist[i] = best;
			inertia += best;
		}

		if (!changed)
			break;

		uint32_t counts[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
		memset(centroids, 0, k * UPH_A2M_FEATURES * sizeof(float));
		for (uint32_t i = 0; i < n; i++)
		{
			counts[labels[i]]++;
			for (uint32_t f = 0; f < UPH_A2M_FEATURES; f++)
				centroids[labels[i] * UPH_A2M_FEATURES + f] += x[i * UPH_A2M_FEATURES + f];
		}

		for (uint32_t c = 0; c < k; c++)
		{
			if (counts[c] == 0)
			{
				uint32_t farthest = 0;
				for (uint32_t i = 1; i < n; i++)
					if (dist[i] > dist[farthest])
						farthest = i;
				memcpy(centroids + c * UPH_A2M_FEATURES, x + farthest * UPH_A2M_FEATURES, UPH_A2M_FEATURES * sizeof(float));
				dist[farthest] = 0.0f;
				continue;
			}
			for (uint32_t f = 0; f < UPH_A2M_FEATURES; f++)
				centroids[c * UPH_A2M_FEATURES + f] /= (float)counts[c];
		}
	}

	return inertia;
}

static float uph__a2m_silhouette(const float *x, uint32_t n, uint32_t k, const uint8_t *labels)
{
	const uint32_t stride = n > UPH_A2M_SILHOUETTE_CAP ? (n + UPH_A2M_SILHOUETTE_CAP - 1) / UPH_A2M_SILHOUETTE_CAP : 1;
	double total = 0.0;
	uint32_t counted = 0;
	for (uint32_t i = 0; i < n; i += stride)
	{
		double sum[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
		uint32_t count[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
		for (uint32_t j = 0; j < n; j += stride)
		{
			if (i == j)
				continue;
			sum[labels[j]] += sqrt((double)uph__a2m_dist2(x + i * UPH_A2M_FEATURES, x + j * UPH_A2M_FEATURES));
			count[labels[j]]++;
		}

		if (count[labels[i]] == 0)
			continue;

		const double a = sum[labels[i]] / count[labels[i]];
		double b = INFINITY;
		for (uint32_t c = 0; c < k; c++)
			if (c != labels[i] && count[c] > 0)
				b = fmin(b, sum[c] / count[c]);

		if (isfinite(b))
		{
			const double denom = fmax(a, b);
			total += denom > 0.0 ? (b - a) / denom : 0.0;
			counted++;
		}
	}
	return counted ? (float)(total / counted) : -1.0f;
}

static void uph__a2m_scale(float *x, uint32_t n)
{
	static const float scales[UPH_A2M_FEATURES] = {
		0.045f, 0.045f, 0.045f, 0.045f, 0.045f, 0.045f, 0.045f, 0.045f, 0.045f, 0.045f,
		2.0f, 1.25f, 0.25f, 0.25f, 0.1f
	};

	for (uint32_t i = 0; i < n; i++)
		for (uint32_t f = 0; f < UPH_A2M_FEATURES; f++)
			x[i * UPH_A2M_FEATURES + f] *= scales[f];
}

static float uph__a2m_min_separation(const float *x, uint32_t n, uint32_t k, const uint8_t *labels)
{
	float centroids[UPH_AUDIO_TO_MIDI_MAX_LAYERS * UPH_A2M_FEATURES] = {0};
	uint32_t counts[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
	for (uint32_t i = 0; i < n; i++)
	{
		counts[labels[i]]++;
		for (uint32_t f = 0; f < UPH_A2M_FEATURES; f++)
			centroids[labels[i] * UPH_A2M_FEATURES + f] += x[i * UPH_A2M_FEATURES + f];
	}

	for (uint32_t c = 0; c < k; c++)
		for (uint32_t f = 0; f < UPH_A2M_FEATURES; f++)
			centroids[c * UPH_A2M_FEATURES + f] /= (float)(counts[c] ? counts[c] : 1);

	float closest = INFINITY;
	for (uint32_t a = 0; a < k; a++)
		for (uint32_t b = a + 1; b < k; b++)
			closest = fminf(closest, sqrtf(uph__a2m_dist2(centroids + a * UPH_A2M_FEATURES, centroids + b * UPH_A2M_FEATURES)));
	return closest;
}

uint32_t uph_audio_to_midi_layers(const float *mono, uint64_t frame_count, float sample_rate, Uph_AudioNote *notes, uint32_t note_count)
{
	for (uint32_t i = 0; i < note_count; i++)
		notes[i].layer = 0;

	if (note_count < UPH_A2M_MIN_LAYER_NOTES * 2)
		return 1;

	float *x = malloc((size_t)note_count * UPH_A2M_FEATURES * sizeof(float));
	float *dist = malloc(note_count * sizeof(float));
	uint8_t *labels = calloc(note_count, 1);
	uint8_t *best_labels = malloc(note_count);
	Uph__A2MScratch *scratch = calloc(1, sizeof(*scratch));
	if (!x || !dist || !labels || !best_labels || !scratch)
	{
		free(x); free(dist); free(labels); free(best_labels); free(scratch);
		return 1;
	}

	for (uint32_t i = 0; i < note_count; i++)
		uph__a2m_note_features(mono, frame_count, sample_rate, &notes[i], scratch, x + i * UPH_A2M_FEATURES);
	uph__a2m_scale(x, note_count);

	float centroids[UPH_AUDIO_TO_MIDI_MAX_LAYERS * UPH_A2M_FEATURES];
	uint32_t seed = 0x2545F491u;
	uint32_t best_k = 1;
	const uint32_t max_k = note_count / UPH_A2M_MIN_LAYER_NOTES < UPH_AUDIO_TO_MIDI_MAX_LAYERS ? note_count / UPH_A2M_MIN_LAYER_NOTES : UPH_AUDIO_TO_MIDI_MAX_LAYERS;

	for (uint32_t k = 2; k <= max_k; k++)
	{
		float best_inertia = INFINITY;
		for (uint32_t r = 0; r < UPH_A2M_KMEANS_RESTARTS; r++)
		{
			memset(dist, 0, note_count * sizeof(float));
			const float inertia = uph__a2m_kmeans(x, note_count, k, &seed, labels, centroids, dist);
			if (inertia < best_inertia)
			{
				best_inertia = inertia;
				uint32_t counts[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
				for (uint32_t i = 0; i < note_count; i++)
					counts[labels[i]]++;

				bool tiny = false;
				for (uint32_t c = 0; c < k; c++)
					tiny |= counts[c] < UPH_A2M_MIN_LAYER_NOTES;
				if (tiny || uph__a2m_min_separation(x, note_count, k, labels) < UPH_A2M_MIN_SEPARATION)
					continue;

				const float score = uph__a2m_silhouette(x, note_count, k, labels);
				if (score >= UPH_A2M_SILHOUETTE_MIN)
				{
					best_k = k;
					memcpy(best_labels, labels, note_count);
				}
			}
		}
	}

	if (best_k > 1)
	{
		double key_sum[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
		uint32_t key_count[UPH_AUDIO_TO_MIDI_MAX_LAYERS] = {0};
		for (uint32_t i = 0; i < note_count; i++)
		{
			key_sum[best_labels[i]] += notes[i].key;
			key_count[best_labels[i]]++;
		}

		uint8_t order[UPH_AUDIO_TO_MIDI_MAX_LAYERS];
		for (uint32_t c = 0; c < best_k; c++)
			order[c] = (uint8_t)c;
		for (uint32_t a = 0; a < best_k; a++)
			for (uint32_t b = a + 1; b < best_k; b++)
				if (key_sum[order[b]] / key_count[order[b]] < key_sum[order[a]] / key_count[order[a]])
				{
					const uint8_t t = order[a]; order[a] = order[b]; order[b] = t;
				}

		uint8_t rank[UPH_AUDIO_TO_MIDI_MAX_LAYERS];
		for (uint32_t c = 0; c < best_k; c++)
			rank[order[c]] = (uint8_t)c;
		for (uint32_t i = 0; i < note_count; i++)
			notes[i].layer = rank[best_labels[i]];
	}

	uph__a2m_free_scratch(scratch);
	free(x);
	free(dist);
	free(labels);
	free(best_labels);
	return best_k;
}
