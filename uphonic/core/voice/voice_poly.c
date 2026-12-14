#define UPH_POLY_NU				0.33f
#define UPH_POLY_ALPHA			52.0f
#define UPH_POLY_BETA			320.0f
#define UPH_POLY_D				0.89f
#ifndef UPH_POLY_GAMMA
#define UPH_POLY_GAMMA			0.60f
#endif
#ifndef UPH_POLY_MIN_REL
#define UPH_POLY_MIN_REL		0.18f
#endif
#define UPH_POLY_HARM_MAX_HZ	6000.0f
#define UPH_POLY_EXCLUDE		6

#define UPH_POLY_DIFF_LAG		3
#ifndef UPH_POLY_NEW_REL
#define UPH_POLY_NEW_REL		0.20f
#endif
#ifndef UPH_POLY_NEW_HITS
#define UPH_POLY_NEW_HITS		3
#endif
#ifndef UPH_POLY_NEW_GAIN
#define UPH_POLY_NEW_GAIN		4.0f
#endif
#define UPH_POLY_REPLUCK_MIN_S	0.10
#define UPH_POLY_REPLUCK_GAIN	3.0f
#ifndef UPH_POLY_REPLUCK_CHANGE
#define UPH_POLY_REPLUCK_CHANGE	2.5f
#endif
#define UPH_POLY_END_DROP		30.0f
#define UPH_POLY_END_FLOOR		6.0f
#define UPH_POLY_OFF_FRAMES		3
#define UPH_POLY_MIN_NOTE_S		0.03
#define UPH_POLY_ONSET_RISE		3.0f
#define UPH_POLY_ONSET_LOOK_S	0.16
#define UPH_POLY_PRES_PARTIALS	8
#define UPH_POLY_SUBHARM_RATIO	0.40f
#define UPH_POLY_SUBHARM_FUND	0.30f
#ifndef UPH_POLY_SMOOTH_DB
#define UPH_POLY_SMOOTH_DB		6.0f
#endif

static float uph__poly_midi_to_hz(float midi)
{
	return 440.0f * exp2f((midi - 69.0f) / 12.0f);
}

static void uph__poly_fft_init(Uph_PolyFFT *fft, uint32_t n)
{
	fft->n = n;
	fft->bits = 0;
	while ((1u << fft->bits) < n) fft->bits++;
	for (uint32_t i = 0; i < n / 2; i++)
	{
		const double a = -2.0 * 3.14159265358979323846 * (double)i / (double)n;
		fft->cos_table[i] = (float)cos(a);
		fft->sin_table[i] = (float)sin(a);
	}
}

static void uph__poly_fft(const Uph_PolyFFT *fft, float *re, float *im, uint32_t n)
{
	uint32_t bits = 0;
	while ((1u << bits) < n) bits++;
	for (uint32_t i = 0; i < n; i++)
	{
		uint32_t r = 0;
		for (uint32_t b = 0; b < bits; b++) r |= ((i >> b) & 1u) << (bits - 1 - b);
		if (r > i)
		{
			float t = re[i]; re[i] = re[r]; re[r] = t;
			t = im[i]; im[i] = im[r]; im[r] = t;
		}
	}
	const uint32_t stride_base = fft->n / n;
	for (uint32_t size = 2; size <= n; size <<= 1)
	{
		const uint32_t half = size >> 1;
		const uint32_t step = (n / size) * stride_base;
		for (uint32_t start = 0; start < n; start += size)
		{
			for (uint32_t k = 0; k < half; k++)
			{
				const float wr = fft->cos_table[k * step];
				const float wi = fft->sin_table[k * step];
				const uint32_t a = start + k, b = a + half;
				const float tr = re[b] * wr - im[b] * wi;
				const float ti = re[b] * wi + im[b] * wr;
				re[b] = re[a] - tr; im[b] = im[a] - ti;
				re[a] += tr; im[a] += ti;
			}
		}
	}
}

static void uph__poly_design_fir(Uph_PolyTracker *t)
{
	if (t->decim <= 1)
	{
		t->fir_taps = 1;
		t->fir[0] = 1.0f;
		t->fir_delay = 0.0;
		return;
	}
	uint32_t taps = 12 * t->decim + 1;
	if (taps > UPH_POLY_FIR_MAX - 1) taps = UPH_POLY_FIR_MAX - 1;
	if ((taps & 1) == 0) taps--;
	t->fir_taps = taps;
	const double cutoff = 0.45 / (double)t->decim;
	const double mid = 0.5 * (double)(taps - 1);
	const double pi = 3.14159265358979323846;
	double sum = 0.0, h[UPH_POLY_FIR_MAX];
	for (uint32_t k = 0; k < taps; k++)
	{
		const double x = (double)k - mid;
		const double sinc = x == 0.0 ? 2.0 * cutoff : sin(2.0 * pi * cutoff * x) / (pi * x);
		const double w = 0.42 - 0.5 * cos(2.0 * pi * k / (taps - 1)) + 0.08 * cos(4.0 * pi * k / (taps - 1));
		h[k] = sinc * w;
		sum += h[k];
	}
	for (uint32_t k = 0; k < taps; k++) t->fir[k] = (float)(h[k] / sum);
	t->fir_delay = mid;
}

void uph_poly_tracker_init(Uph_PolyTracker *t, float sample_rate)
{
	memset(t, 0, sizeof(*t));
	if (sample_rate < 16000.0f) sample_rate = 16000.0f;
	t->sample_rate = sample_rate;
	t->decim = (uint32_t)lroundf(sample_rate / 24000.0f);
	if (t->decim < 1) t->decim = 1;
	t->analysis_rate = sample_rate / (float)t->decim;
	uph__poly_design_fir(t);
	uph__poly_fft_init(&t->fft, UPH_POLY_N);

	const double pi = 3.14159265358979323846;
	for (uint32_t i = 0; i < UPH_POLY_N; i++) t->win_long[i] = (float)(0.5 - 0.5 * cos(2.0 * pi * (i + 0.5) / UPH_POLY_N));
	for (uint32_t i = 0; i < UPH_POLY_NS; i++) t->win_short[i] = (float)(0.5 - 0.5 * cos(2.0 * pi * (i + 0.5) / UPH_POLY_NS));

	const float bin_hz = t->analysis_rate / (float)UPH_POLY_N;
	const float nyquist_bin = (float)(UPH_POLY_N / 2);

	for (int b = 0; b < UPH_POLY_BANDS; b++)
	{
		t->band_lo[b] = 229.0f * (powf(10.0f, (float)b / 21.4f) - 1.0f) / bin_hz;
		t->band_c[b] = 229.0f * (powf(10.0f, (float)(b + 1) / 21.4f) - 1.0f) / bin_hz;
		t->band_hi[b] = 229.0f * (powf(10.0f, (float)(b + 2) / 21.4f) - 1.0f) / bin_hz;
		if (t->band_hi[b] > nyquist_bin) t->band_hi[b] = nyquist_bin;
	}

	uint32_t entry = 0;
	const float grid_half = 0.5f * (exp2f(1.0f / (12.0f * UPH_POLY_GRID)) - 1.0f);
	for (uint32_t i = 0; i < UPH_POLY_CANDS; i++)
	{
		t->cand_first[i] = (uint16_t)entry;
		const float f0 = uph__poly_midi_to_hz((float)UPH_POLY_KEY_LO + (float)i / UPH_POLY_GRID);
		for (uint32_t m = 1; m <= UPH_POLY_MAX_HARM; m++)
		{
			const float fm = f0 * (float)m;
			if (fm > UPH_POLY_HARM_MAX_HZ || fm > 0.45f * t->analysis_rate) break;
			const float tol = grid_half + 0.00004f * (float)(m * m);
			int lo = (int)floorf(fm * (1.0f - tol) / bin_hz + 0.5f);
			int hi = (int)floorf(fm * (1.0f + tol) / bin_hz + 0.5f);
			if (lo < 1) lo = 1;
			if (hi < lo) hi = lo;
			if (hi > lo + 3) { const int c = (int)floorf(fm / bin_hz + 0.5f); lo = c - 1; hi = c + 2; }
			t->h_lo[entry] = (uint16_t)lo;
			t->h_hi[entry] = (uint16_t)hi;
			t->h_g[entry] = (f0 + UPH_POLY_ALPHA) / ((float)m * f0 + UPH_POLY_BETA);
			entry++;
		}
	}
	t->cand_first[UPH_POLY_CANDS] = (uint16_t)entry;

	for (int key = 0; key < 128; key++)
	{
		const float f0 = uph__poly_midi_to_hz((float)key);
		uint32_t count = 0;
		for (uint32_t m = 1; m <= 8; m++)
		{
			const float fm = f0 * (float)m;
			if (fm > UPH_POLY_HARM_MAX_HZ || fm > 0.45f * t->analysis_rate) break;
			const float half = fmaxf(bin_hz, 0.02f * fm);
			int lo = (int)floorf((fm - half) / bin_hz + 0.5f), hi = (int)floorf((fm + half) / bin_hz + 0.5f);
			if (lo < 1) lo = 1;
			if (hi > UPH_POLY_N / 2) hi = UPH_POLY_N / 2;
			t->pres_lo[key][count] = (uint16_t)lo;
			t->pres_hi[key][count] = (uint16_t)hi;
			count++;
		}
		t->pres_n[key] = (uint8_t)count;
	}

	const float short_bin_hz = t->analysis_rate / (float)UPH_POLY_NS;
	for (int key = 0; key < 128; key++)
	{
		const float f0 = uph__poly_midi_to_hz((float)key);
		uint32_t count = 0;
		int last = -1;
		for (uint32_t m = 1; m <= 40 && count < UPH_POLY_SHORT_HARM; m++)
		{
			const float fm = f0 * (float)m;
			if (fm < 150.0f) continue;
			if (fm > 5000.0f || fm > 0.45f * t->analysis_rate) break;
			const int bin = (int)floorf(fm / short_bin_hz + 0.5f);
			if (bin == last || bin < 2 || bin > UPH_POLY_NS / 2 - 2) continue;
			t->key_bins[key][count++] = (uint8_t)bin;
			last = bin;
		}
		t->key_bin_count[key] = (uint8_t)count;
	}
}

static void uph__poly_emit(Uph_VoiceEventFn emit, void *user, double pos, uint8_t key, uint8_t velocity, bool on)
{
	if (!emit) return;
	Uph_VoiceEvent event = { 0 };
	event.position = pos > 0.0 ? pos : 0.0;
	event.key = key;
	event.velocity = on ? (velocity ? velocity : 1) : 0;
	event.note_on = on;
	emit(user, &event);
}

static uint8_t uph__poly_velocity(float level_db, float gate_db)
{
	float amount = (level_db - gate_db) / (-10.0f - gate_db);
	if (amount < 0.0f) amount = 0.0f;
	if (amount > 1.0f) amount = 1.0f;
	return (uint8_t)(36.0f + amount * 91.0f);
}

static int uph__poly_cmp_float(const void *a, const void *b)
{
	const float x = *(const float *)a, y = *(const float *)b;
	return (x > y) - (x < y);
}

static void uph__poly_short_frame(Uph_PolyTracker *t, double centre_pos)
{
	const uint64_t n = t->short_index++;
	float *re = t->re, *im = t->im;
	for (uint32_t i = 0; i < UPH_POLY_NS; i++)
	{
		re[i] = t->ring[(t->ring_count - UPH_POLY_NS + i) & (UPH_POLY_RING - 1)] * t->win_short[i];
		im[i] = 0.0f;
	}
	uph__poly_fft(&t->fft, re, im, UPH_POLY_NS);

	float *db = t->short_db[n % 3];
	for (uint32_t k = 0; k <= UPH_POLY_NS / 2; k++)
		db[k] = 10.0f * log10f(re[k] * re[k] + im[k] * im[k] + 1e-12f);

	t->short_pos[n % UPH_POLY_HIST] = centre_pos;
	float *rise = t->rise[n % UPH_POLY_HIST];
	if (n < 2)
	{
		for (int key = 0; key < 128; key++) rise[key] = 0.0f;
		return;
	}

	const float *old = t->short_db[(n - 2) % 3];
	for (int key = UPH_POLY_KEY_LO; key <= UPH_POLY_KEY_HI; key++)
	{
		const uint32_t count = t->key_bin_count[key];
		if (count < 3) { rise[key] = 0.0f; continue; }
		float r[UPH_POLY_SHORT_HARM];
		for (uint32_t i = 0; i < count; i++)
		{
			const int b = t->key_bins[key][i];
			const float now = fmaxf(db[b], fmaxf(db[b - 1], db[b + 1]));
			const float then = fmaxf(old[b], fmaxf(old[b - 1], old[b + 1]));
			r[i] = now - then;
		}
		qsort(r, count, sizeof(float), uph__poly_cmp_float);
		rise[key] = r[count / 2];
	}
}

static double uph__poly_find_onset(const Uph_PolyTracker *t, int key, double not_before, float min_rise, float *rise_out)
{
	const uint64_t newest = t->short_index;
	const uint64_t look = (uint64_t)(UPH_POLY_ONSET_LOOK_S * t->analysis_rate / UPH_POLY_HOP_S);
	double best_pos = -1.0;
	float best = min_rise;
	for (uint64_t back = 1; back <= look && back < UPH_POLY_HIST && back <= newest; back++)
	{
		const uint64_t n = newest - back;
		const double pos = t->short_pos[n % UPH_POLY_HIST];
		if (pos < not_before) break;
		const float r = t->rise[n % UPH_POLY_HIST][key];
		if (r > best)
		{
			best = r;
			best_pos = pos + 0.25 * UPH_POLY_NS * (double)t->decim - (double)UPH_POLY_HOP_S * (double)t->decim;
		}
	}
	if (rise_out) *rise_out = best;
	return best_pos;
}

static void uph__poly_whiten(Uph_PolyTracker *t)
{
	const uint32_t K = UPH_POLY_N / 2;
	float gamma_b[UPH_POLY_BANDS];
	float total = 0.0f;
	for (uint32_t k = 1; k < K; k++) total += t->mag[k] * t->mag[k];
	const float floor_power = 1e-9f + 1e-7f * total / (float)K;
	for (int b = 0; b < UPH_POLY_BANDS; b++)
	{
		const float lo = t->band_lo[b], c = t->band_c[b], hi = t->band_hi[b];
		float acc = 0.0f, wsum = 0.0f;
		for (uint32_t k = (uint32_t)ceilf(lo); k <= (uint32_t)hi && k < K; k++)
		{
			const float w = (float)k < c ? ((float)k - lo) / (c - lo + 1e-6f) : (hi - (float)k) / (hi - c + 1e-6f);
			if (w <= 0.0f) continue;
			acc += w * t->mag[k] * t->mag[k];
			wsum += w;
		}
		const float sigma = sqrtf(fmaxf(wsum > 0.0f ? acc / wsum : 0.0f, floor_power));
		gamma_b[b] = powf(sigma, UPH_POLY_NU - 1.0f);
	}
	for (uint32_t k = 0; k <= K; k++)
	{
		float g;
		if ((float)k <= t->band_c[0]) g = gamma_b[0];
		else if ((float)k >= t->band_c[UPH_POLY_BANDS - 1]) g = gamma_b[UPH_POLY_BANDS - 1];
		else
		{
			int b = 0;
			while (b + 1 < UPH_POLY_BANDS && (float)k > t->band_c[b + 1]) b++;
			const float u = ((float)k - t->band_c[b]) / (t->band_c[b + 1] - t->band_c[b]);
			g = gamma_b[b] + (gamma_b[b + 1] - gamma_b[b]) * u;
		}
		t->gamma[k] = g;
		t->white[k] = g * t->mag[k];
	}
}

static float uph__poly_salience_of(const Uph_PolyTracker *t, const float *spec, uint32_t i)
{
	float s = 0.0f;
	for (uint32_t e = t->cand_first[i]; e < t->cand_first[i + 1]; e++)
	{
		float peak = 0.0f;
		for (uint32_t k = t->h_lo[e]; k <= t->h_hi[e]; k++) if (spec[k] > peak) peak = spec[k];
		s += t->h_g[e] * peak;
	}
	return s;
}

#define UPH_POLY_CANCEL_MAX 96
static void uph__poly_cancel(Uph_PolyTracker *t, float pitch)
{
	const float bin_hz = t->analysis_rate / (float)UPH_POLY_N;
	const float f0 = uph__poly_midi_to_hz(pitch);
	const float top = fminf(UPH_POLY_HARM_MAX_HZ, 0.45f * t->analysis_rate);
	float amp[UPH_POLY_CANCEL_MAX];
	int at[UPH_POLY_CANCEL_MAX];
	uint32_t count = 0;
	float prev = 0.0f, spacing = f0;
	for (uint32_t m = 1; m <= UPH_POLY_CANCEL_MAX; m++)
	{
		const float predicted = (m == 1) ? f0 : prev + spacing;
		if (predicted > top) break;
		const float half = fmaxf(1.5f * bin_hz, 0.012f * predicted);
		int lo = (int)floorf((predicted - half) / bin_hz), hi = (int)ceilf((predicted + half) / bin_hz);
		if (lo < 1) lo = 1;
		if (hi > UPH_POLY_N / 2 - 1) hi = UPH_POLY_N / 2 - 1;
		float peak = 0.0f; int pk = (int)lroundf(predicted / bin_hz);
		for (int k = lo; k <= hi; k++) if (t->resid[k] > peak) { peak = t->resid[k]; pk = k; }
		float found = predicted;
		if (pk > lo && pk < hi && peak > 0.0f)
		{
			const float a = t->resid[pk - 1], b = peak, c = t->resid[pk + 1];
			const float den = a - 2.0f * b + c;
			const float off = fabsf(den) > 1e-9f ? fmaxf(-0.5f, fminf(0.5f, 0.5f * (a - c) / den)) : 0.0f;
			found = ((float)pk + off) * bin_hz;
			if (m >= 2) spacing = 0.7f * spacing + 0.3f * (found - prev);
		}
		prev = (pk > lo && pk < hi) ? found : predicted;
		amp[count] = peak;
		at[count] = pk;
		count++;
	}
	for (uint32_t h = 0; h < count; h++)
	{
		if (amp[h] <= 0.0f) continue;
		const uint32_t a = h >= 2 ? h - 2 : 0, b = h + 2 < count ? h + 2 : count - 1;
		float sum = 0.0f;
		for (uint32_t i = a; i <= b; i++) sum += amp[i];
		const float smooth = fminf(amp[h], sum / (float)(b - a + 1));
		const float keep = fmaxf(0.0f, 1.0f - UPH_POLY_D * smooth / amp[h]);
		for (int k = at[h] - 2; k <= at[h] + 2; k++)
		{
			if (k < 1 || k > UPH_POLY_N / 2) continue;
			t->resid[k] *= keep;
		}
	}
}

static uint32_t uph__poly_check_subharmonics(const Uph_PolyTracker *t, uint32_t best)
{
	for (uint32_t d = 2; d <= 3; d++)
	{
		const float steps = 12.0f * log2f((float)d) * UPH_POLY_GRID;
		const int lower = (int)lroundf((float)best - steps);
		if (lower < 0) break;
		const uint32_t first = t->cand_first[lower], count = t->cand_first[lower + 1] - first;
		float shared = 0.0f, unshared = 0.0f, fundamental = 0.0f;
		uint32_t n_shared = 0, n_unshared = 0;
		for (uint32_t h = 0; h < count && h < 12; h++)
		{
			const uint32_t e = first + h;
			float peak = 0.0f;
			for (uint32_t k = t->h_lo[e]; k <= t->h_hi[e]; k++) if (t->resid[k] > peak) peak = t->resid[k];
			if (h == 0) fundamental = peak;
			if ((h + 1) % d == 0) { shared += peak; n_shared++; }
			else { unshared += peak; n_unshared++; }
		}
		if (n_shared == 0 || n_unshared == 0) continue;
		const float shared_mean = shared / (float)n_shared;
		if (unshared / (float)n_unshared >= UPH_POLY_SUBHARM_RATIO * shared_mean && fundamental >= UPH_POLY_SUBHARM_FUND * shared_mean)
		{
			return (uint32_t)lower;
		}
	}
	return best;
}

typedef struct { float pitch; float salience; } Uph_PolyPeak;

static uint32_t uph__poly_estimate(Uph_PolyTracker *t, const float *source, uint32_t max_voices, float floor, Uph_PolyPeak *out)
{
	memcpy(t->resid, source, sizeof(t->resid));
	bool excluded[UPH_POLY_CANDS];
	memset(excluded, 0, sizeof(excluded));
	float sum = 0.0f, prev_score = 0.0f, first = 0.0f;
	uint32_t found = 0;

	for (uint32_t j = 1; j <= max_voices; j++)
	{
		for (uint32_t i = 0; i < UPH_POLY_CANDS; i++) t->salience[i] = excluded[i] ? 0.0f : uph__poly_salience_of(t, t->resid, i);
		uint32_t best = 0;
		for (uint32_t i = 1; i < UPH_POLY_CANDS; i++) if (t->salience[i] > t->salience[best]) best = i;
		if (t->salience[best] <= 0.0f) break;
		best = uph__poly_check_subharmonics(t, best);
		if (excluded[best]) break;
		if (t->salience[best] <= 0.0f) t->salience[best] = uph__poly_salience_of(t, t->resid, best);
		const float s = t->salience[best];

		const float score = (sum + s) / powf((float)j, UPH_POLY_GAMMA);
		if (s < floor) break;
		if (j > 1 && (score <= prev_score || s < UPH_POLY_MIN_REL * first)) break;

		float offset = 0.0f;
		if (best > 0 && best + 1 < UPH_POLY_CANDS)
		{
			const float a = t->salience[best - 1], b = s, c = t->salience[best + 1];
			const float den = a - 2.0f * b + c;
			if (fabsf(den) > 1e-12f) offset = fmaxf(-0.5f, fminf(0.5f, 0.5f * (a - c) / den));
		}
		out[found].pitch = (float)UPH_POLY_KEY_LO + ((float)best + offset) / UPH_POLY_GRID;
		out[found].salience = s;
		found++;
		if (j == 1) first = s;
		sum += s;
		prev_score = score;

		uph__poly_cancel(t, out[found - 1].pitch);
		for (int d = -UPH_POLY_EXCLUDE; d <= UPH_POLY_EXCLUDE; d++)
		{
			const int x = (int)best + d;
			if (x >= 0 && x < UPH_POLY_CANDS) excluded[x] = true;
		}
	}
	return found;
}

static float uph__poly_key_db(const Uph_PolyTracker *t, const float *spec, int key)
{
	float v[8];
	const uint32_t n = t->pres_n[key];
	if (n == 0) return -120.0f;
	for (uint32_t m = 0; m < n; m++)
	{
		float peak = 0.0f;
		for (uint32_t k = t->pres_lo[key][m]; k <= t->pres_hi[key][m]; k++) if (spec[k] > peak) peak = spec[k];
		v[m] = 20.0f * log10f(peak + 1e-9f);
	}
	qsort(v, n, sizeof(float), uph__poly_cmp_float);
	return v[n / 2];
}

static float uph__poly_key_gain_from(const Uph_PolyTracker *t, const float *now, const float *before, int key, uint32_t skip, uint32_t from)
{
	float v[8];
	uint32_t n = 0;
	for (uint32_t m = from - 1; m < t->pres_n[key]; m++)
	{
		if (skip > 1 && (m + 1) % skip == 0) continue;
		float a = 0.0f, b = 0.0f;
		for (uint32_t k = t->pres_lo[key][m]; k <= t->pres_hi[key][m]; k++)
		{
			if (now[k] > a) a = now[k];
			if (before[k] > b) b = before[k];
		}
		v[n++] = 20.0f * log10f((a + 1e-9f) / (b + 1e-9f));
	}
	if (n == 0) return 0.0f;
	qsort(v, n, sizeof(float), uph__poly_cmp_float);
	return v[n / 2];
}

static float uph__poly_key_gain(const Uph_PolyTracker *t, const float *now, const float *before, int key, uint32_t skip)
{
	return uph__poly_key_gain_from(t, now, before, key, skip, 1);
}

static float uph__poly_key_change(const Uph_PolyTracker *t, const float *now, const float *before, int key, uint32_t skip)
{
	float v[8];
	uint32_t n = 0;
	for (uint32_t m = 0; m < t->pres_n[key]; m++)
	{
		if (skip > 1 && (m + 1) % skip == 0) continue;
		float a = 0.0f, b = 0.0f;
		for (uint32_t k = t->pres_lo[key][m]; k <= t->pres_hi[key][m]; k++)
		{
			if (now[k] > a) a = now[k];
			if (before[k] > b) b = before[k];
		}
		v[n++] = fabsf(20.0f * log10f((a + 1e-9f) / (b + 1e-9f)));
	}
	if (n == 0) return 0.0f;
	qsort(v, n, sizeof(float), uph__poly_cmp_float);
	return v[n / 2];
}

static float uph__poly_partial_db(const Uph_PolyTracker *t, int key)
{
	return uph__poly_key_db(t, t->mag, key);
}

static float uph__poly_noise_floor_db(const Uph_PolyTracker *t)
{
	const float bin_hz = t->analysis_rate / (float)UPH_POLY_N;
	const uint32_t lo = (uint32_t)(100.0f / bin_hz), hi = (uint32_t)(UPH_POLY_HARM_MAX_HZ / bin_hz);
	static float tmp[UPH_POLY_N / 2 + 1];
	uint32_t n = 0;
	for (uint32_t k = lo; k <= hi && k <= UPH_POLY_N / 2; k++) tmp[n++] = t->mag[k];
	if (n == 0) return -120.0f;
	qsort(tmp, n, sizeof(float), uph__poly_cmp_float);
	return 20.0f * log10f(tmp[n / 2] + 1e-9f);
}

static float uph__poly_peak_at(const Uph_PolyTracker *t, const float *spec, float hz)
{
	const float bin_hz = t->analysis_rate / (float)UPH_POLY_N;
	int lo = (int)floorf(hz * 0.98f / bin_hz), hi = (int)ceilf(hz * 1.02f / bin_hz);
	if (lo < 1) lo = 1;
	if (hi > (int)(UPH_POLY_N / 2)) hi = (int)(UPH_POLY_N / 2);
	float peak = 0.0f;
	for (int k = lo; k <= hi; k++) if (spec[k] > peak) peak = spec[k];
	return peak;
}

static float uph__poly_smooth_excess(const Uph_PolyTracker *t, int lower, uint32_t m)
{
	const float f0 = uph__poly_midi_to_hz((float)lower);
	float v[8];
	uint32_t n = 0;
	for (uint32_t j = 1; n < 8; j++)
	{
		const float h = (float)(m * j);
		if ((h + 1.0f) * f0 > UPH_POLY_HARM_MAX_HZ) break;
		const float target = uph__poly_peak_at(t, t->mag, h * f0);
		const float side = 0.5f * (uph__poly_peak_at(t, t->mag, (h - 1.0f) * f0) + uph__poly_peak_at(t, t->mag, (h + 1.0f) * f0));
		v[n++] = 20.0f * log10f((target + 1e-9f) / (side + 1e-9f));
	}
	if (n == 0) return 100.0f;
	qsort(v, n, sizeof(float), uph__poly_cmp_float);
	return v[n / 2];
}

static uint32_t uph__poly_bits(uint8_t v) { return (v & 1u) + ((v >> 1) & 1u) + ((v >> 2) & 1u); }

static void uph__poly_start(Uph_PolyTracker *t, Uph_PolyKey *k, int key, double onset, uint8_t velocity, Uph_VoiceEventFn emit, void *user)
{
	k->active = true;
	k->misses = 0;
	k->onset_pos = onset;
	k->velocity = velocity;
	k->pres_db = uph__poly_partial_db(t, key);
	k->peak_db = k->pres_db;
	for (int i = 0; i < 8; i++) k->pres_hist[i] = k->pres_db;
	k->new_bits = 0;
	uph__poly_emit(emit, user, onset, (uint8_t)key, velocity, true);
}

static void uph__poly_end(Uph_PolyTracker *t, Uph_PolyKey *k, int key, double pos, Uph_VoiceEventFn emit, void *user)
{
	const double min_end = k->onset_pos + UPH_POLY_MIN_NOTE_S * (double)t->sample_rate;
	if (pos < min_end) pos = min_end;
	k->active = false;
	k->misses = 0;
	k->ended_pos = pos;
	uph__poly_emit(emit, user, pos, (uint8_t)key, 0, false);
}

static void uph__poly_long_frame(Uph_PolyTracker *t, const Uph_VoiceConfig *cfg, double end_pos, Uph_VoiceEventFn emit, void *user)
{
	const uint64_t frame = t->long_index++;
	float *re = t->re, *im = t->im;
	float energy = 0.0f;
	for (uint32_t i = 0; i < UPH_POLY_N; i++)
	{
		const float x = t->ring[(t->ring_count - UPH_POLY_N + i) & (UPH_POLY_RING - 1)];
		if (i >= UPH_POLY_N - UPH_POLY_NS) energy += x * x;
		re[i] = x * t->win_long[i];
		im[i] = 0.0f;
	}
	uph__poly_fft(&t->fft, re, im, UPH_POLY_N);
	for (uint32_t k = 0; k <= UPH_POLY_N / 2; k++) t->mag[k] = sqrtf(re[k] * re[k] + im[k] * im[k]);

	const float level_db = 10.0f * log10f(energy / (float)UPH_POLY_NS + 1e-12f);
	t->level_db = level_db;
	t->readout_level_db = level_db;

	const double frame_pos = end_pos - 0.5 * (double)UPH_POLY_N * (double)t->decim;
	const float *old = t->mag_hist[(frame + 4 - UPH_POLY_DIFF_LAG) % 4];
	const bool have_old = frame >= UPH_POLY_DIFF_LAG;

	bool fresh[128];
	memset(fresh, 0, sizeof(fresh));
	if (level_db > cfg->gate_db && have_old)
	{
		uph__poly_whiten(t);
		float ref = 0.0f;
		for (uint32_t i = 0; i < UPH_POLY_CANDS; i++)
		{
			const float sal = uph__poly_salience_of(t, t->white, i);
			if (sal > ref) ref = sal;
		}
		for (uint32_t k = 0; k <= UPH_POLY_N / 2; k++)
			t->diff[k] = t->gamma[k] * fmaxf(0.0f, t->mag[k] - old[k]);

		Uph_PolyPeak peaks[UPH_POLY_MAX_VOICES];
		uint32_t max_voices = cfg->max_voices ? cfg->max_voices : 6;
		if (max_voices > UPH_POLY_MAX_VOICES) max_voices = UPH_POLY_MAX_VOICES;
		const uint32_t count = uph__poly_estimate(t, t->diff, max_voices, UPH_POLY_NEW_REL * ref, peaks);
		for (uint32_t i = 0; i < count; i++)
		{
			const float midi = peaks[i].pitch + cfg->tuning_cents * 0.01f;
			const uint8_t key = uph_voice_snap_key(midi, cfg->scale_snap, cfg->scale_mask, cfg->scale_root);
			if (key < UPH_POLY_KEY_LO || key > UPH_POLY_KEY_HI) continue;
			if (uph__poly_key_gain(t, t->mag, old, key, 0) < UPH_POLY_NEW_GAIN) continue;

			bool explained = false;
			for (int lower = UPH_POLY_KEY_LO; lower < key && !explained; lower++)
			{
				if (!t->keys[lower].active || frame_pos - t->keys[lower].onset_pos < UPH_POLY_REPLUCK_MIN_S * (double)t->sample_rate) continue;
				const float ratio = exp2f((float)(key - lower) / 12.0f);
				const uint32_t m = (uint32_t)lroundf(ratio);
				if (m < 2 || m > 16 || fabsf(ratio / (float)m - 1.0f) > 0.03f) continue;
				if (uph__poly_key_change(t, t->mag, old, lower, m) >= UPH_POLY_REPLUCK_CHANGE)
				{
					fresh[lower] = true;
					explained = true;
				}
			}
			if (!explained) fresh[key] = true;
		}
	}
	memcpy(t->mag_hist[frame % 4], t->mag, sizeof(t->mag));

	const float floor_db = uph__poly_noise_floor_db(t);
	const uint8_t velocity = uph__poly_velocity(level_db, cfg->gate_db);
	t->readout_count = 0;

	for (int key = UPH_POLY_KEY_LO; key <= UPH_POLY_KEY_HI; key++)
	{
		Uph_PolyKey *k = &t->keys[key];
		k->new_bits = (uint8_t)(((k->new_bits << 1) | (fresh[key] ? 1u : 0u)) & 7u);
		const bool new_energy = uph__poly_bits(k->new_bits) >= UPH_POLY_NEW_HITS;

		if (!k->active)
		{
			bool shadow = false;
			for (int lower = UPH_POLY_KEY_LO; new_energy && lower < key && !shadow; lower++)
			{
				const Uph_PolyKey *l = &t->keys[lower];
				if (!l->active && l->new_bits == 0) continue;
				const float ratio = exp2f((float)(key - lower) / 12.0f);
				const uint32_t m = (uint32_t)lroundf(ratio);
				if (m < 3 || m > 16 || fabsf(ratio / (float)m - 1.0f) > 0.03f) continue;
				if (uph__poly_smooth_excess(t, lower, m) < UPH_POLY_SMOOTH_DB) shadow = true;
			}
			if (new_energy && !shadow)
			{
				float rise = 0.0f;
				double onset = uph__poly_find_onset(t, key, k->ended_pos, UPH_POLY_ONSET_RISE, &rise);
				if (onset < 0.0) onset = frame_pos - 0.25 * (double)UPH_POLY_N * (double)t->decim;
				if (onset < k->ended_pos) onset = k->ended_pos;
				uph__poly_start(t, k, key, onset, velocity, emit, user);
			}
		}
		else
		{
			k->pres_db = uph__poly_partial_db(t, key);
			float recent_min = k->pres_hist[0];
			for (int i = 1; i < 8; i++) if (k->pres_hist[i] < recent_min) recent_min = k->pres_hist[i];
			for (int i = 7; i > 0; i--) k->pres_hist[i] = k->pres_hist[i - 1];
			k->pres_hist[0] = k->pres_db;
			if (k->pres_db > k->peak_db) k->peak_db = k->pres_db;

			const double since = (frame_pos - k->onset_pos) / (double)t->sample_rate;
			if (new_energy && since >= UPH_POLY_REPLUCK_MIN_S && (k->pres_db - recent_min >= UPH_POLY_REPLUCK_GAIN
				|| (have_old && uph__poly_key_change(t, t->mag, old, key, 0) >= UPH_POLY_REPLUCK_CHANGE)))
			{
				float rise = 0.0f;
				const double not_before = k->onset_pos + 0.08 * (double)t->sample_rate;
				double onset = uph__poly_find_onset(t, key, not_before, UPH_POLY_ONSET_RISE, &rise);
				if (onset < 0.0) onset = frame_pos - 0.25 * (double)UPH_POLY_N * (double)t->decim;
				if (onset < not_before) onset = not_before;
				uph__poly_end(t, k, key, onset, emit, user);
				uph__poly_start(t, k, key, onset, velocity, emit, user);
			}
			else
			{
				const bool gone = level_db <= cfg->gate_db
					|| k->pres_db < k->peak_db - UPH_POLY_END_DROP
					|| k->pres_db < floor_db + UPH_POLY_END_FLOOR;
				if (gone)
				{
					if (k->misses == 0) k->first_miss_pos = frame_pos;
					if (++k->misses >= UPH_POLY_OFF_FRAMES) uph__poly_end(t, k, key, k->first_miss_pos, emit, user);
				}
				else
				{
					k->misses = 0;
				}
			}
		}

		if (k->active && t->readout_count < UPH_POLY_MAX_VOICES) t->readout_keys[t->readout_count++] = (uint8_t)key;
	}
}

void uph_poly_tracker_process(Uph_PolyTracker *t, const Uph_VoiceConfig *cfg, const float *mono, uint32_t frame_count, Uph_VoiceEventFn emit, void *user)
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
			if (++t->fir_pos >= taps) t->fir_pos = 0;
		}
		if (++t->decim_phase < t->decim) continue;
		t->decim_phase = 0;

		float y = x;
		if (taps > 1)
		{
			const float *w = &t->fir_history[t->fir_pos];
			float acc = 0.0f;
			for (uint32_t k = 0; k < taps; k++) acc += t->fir[k] * w[k];
			y = acc;
		}
		t->ring[t->ring_count & (UPH_POLY_RING - 1)] = y;
		t->ring_count++;

		if (++t->hop_phase < UPH_POLY_HOP_S) continue;
		t->hop_phase = 0;
		if (t->ring_count < UPH_POLY_N) continue;

		const double end_pos = (double)t->input_count - t->fir_delay;
		uph__poly_short_frame(t, end_pos - 0.5 * (double)UPH_POLY_NS * (double)t->decim);
		if ((t->short_index & 1u) == 0) uph__poly_long_frame(t, cfg, end_pos, emit, user);
	}
}

void uph_poly_tracker_release_all(Uph_PolyTracker *t, Uph_VoiceEventFn emit, void *user)
{
	const double pos = (double)t->input_count;
	for (int key = 0; key < 128; key++)
	{
		Uph_PolyKey *k = &t->keys[key];
		if (k->active) uph__poly_emit(emit, user, pos, (uint8_t)key, 0, false);
		k->active = false;
		k->misses = 0;
		k->new_bits = 0;
	}
	t->readout_count = 0;
}

typedef struct
{
	uint16_t intervals;
	uint16_t optional;
	const char *suffix;
}
Uph_ChordTemplate;

#define UPH_CHORD_BIT(n) (uint16_t)(1u << (n))
#define UPH_CHORD_FIFTH UPH_CHORD_BIT(7)

static const char *const uph__chord_pitch_names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static const Uph_ChordTemplate uph__chord_templates[] = {
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7), 0, "" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(7), 0, "m" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(7), 0, "5" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(6), 0, "dim" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(8), 0, "aug" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(7), 0, "sus2" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(5) | UPH_CHORD_BIT(7), 0, "sus4" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "7" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(11), UPH_CHORD_FIFTH, "maj7" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "m7" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(11), UPH_CHORD_FIFTH, "mMaj7" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(9), 0, "6" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(9), 0, "m6" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(6) | UPH_CHORD_BIT(10), 0, "m7b5" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(6) | UPH_CHORD_BIT(9), 0, "dim7" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(5) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "7sus4" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(8) | UPH_CHORD_BIT(10), 0, "aug7" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7), UPH_CHORD_FIFTH, "add9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(7), UPH_CHORD_FIFTH, "madd9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(5) | UPH_CHORD_BIT(7), 0, "add11" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(11), UPH_CHORD_FIFTH, "maj9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "m9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(9), UPH_CHORD_FIFTH, "6/9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(1) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "7b9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH, "7#9" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(3) | UPH_CHORD_BIT(5) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH | UPH_CHORD_BIT(2), "m11" },
	{ UPH_CHORD_BIT(0) | UPH_CHORD_BIT(2) | UPH_CHORD_BIT(4) | UPH_CHORD_BIT(7) | UPH_CHORD_BIT(9) | UPH_CHORD_BIT(10), UPH_CHORD_FIFTH | UPH_CHORD_BIT(2), "13" },
};

static uint16_t uph__chord_rotate(uint16_t mask, uint32_t root)
{
	uint16_t rotated = 0;
	for (uint32_t pc = 0; pc < 12; pc++)
	{
		if (mask & (1u << pc))
			rotated |= (uint16_t)(1u << ((pc + 12 - root) % 12));
	}
	return rotated;
}

static bool uph__chord_matches(uint16_t intervals, const Uph_ChordTemplate *chord, uint32_t *missing)
{
	if ((intervals & ~chord->intervals) || !(intervals & 1u))
		return false;

	const uint16_t absent = chord->intervals & ~intervals;
	if (absent & ~chord->optional)
		return false;

	*missing = 0;
	for (uint16_t bits = absent; bits; bits &= (uint16_t)(bits - 1))
		(*missing)++;
	return true;
}

bool uph_chord_name(const uint8_t *keys, uint32_t count, char *out, size_t out_size)
{
	if (!keys || count == 0 || !out || out_size == 0)
		return false;

	uint8_t bass = keys[0];
	uint16_t mask = 0;
	for (uint32_t i = 0; i < count; i++)
	{
		if (keys[i] < bass)
			bass = keys[i];
		mask |= (uint16_t)(1u << (keys[i] % 12));
	}

	const uint32_t bass_pc = bass % 12;
	if (mask == (1u << bass_pc))
	{
		snprintf(out, out_size, "%s%d", uph__chord_pitch_names[bass_pc], bass / 12 - 1);
		return true;
	}

	int32_t best_score = INT32_MIN;
	uint32_t best_root = 0;
	const Uph_ChordTemplate *best = NULL;
	const uint32_t template_count = (uint32_t)(sizeof(uph__chord_templates) / sizeof(uph__chord_templates[0]));

	for (uint32_t root = 0; root < 12; root++)
	{
		if (!(mask & (1u << root)))
			continue;

		const uint16_t intervals = uph__chord_rotate(mask, root);
		for (uint32_t t = 0; t < template_count; t++)
		{
			uint32_t missing = 0;
			if (!uph__chord_matches(intervals, &uph__chord_templates[t], &missing))
				continue;

			const int32_t score = (root == bass_pc ? 100 : 0) - (int32_t)missing * 30 - (int32_t)t;
			if (score > best_score)
			{
				best_score = score;
				best_root = root;
				best = &uph__chord_templates[t];
			}
		}
	}

	if (!best)
	{
		snprintf(out, out_size, "%s?", uph__chord_pitch_names[bass_pc]);
		return false;
	}

	if (best_root == bass_pc)
		snprintf(out, out_size, "%s%s", uph__chord_pitch_names[best_root], best->suffix);
	else
		snprintf(out, out_size, "%s%s/%s", uph__chord_pitch_names[best_root], best->suffix, uph__chord_pitch_names[bass_pc]);
	return true;
}
