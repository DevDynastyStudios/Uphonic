#define UPH_POLY_N			2048
#define UPH_POLY_NS			512
#define UPH_POLY_HOP_S		128
#define UPH_POLY_RING		4096
#define UPH_POLY_KEY_LO		36
#define UPH_POLY_KEY_HI		96
#define UPH_POLY_GRID		10
#define UPH_POLY_CANDS		((UPH_POLY_KEY_HI - UPH_POLY_KEY_LO) * UPH_POLY_GRID + 1)
#define UPH_POLY_MAX_HARM	24
#define UPH_POLY_SHORT_HARM	12
#define UPH_POLY_MAX_VOICES	8
#define UPH_POLY_HIST		64
#define UPH_POLY_BANDS		30
#define UPH_POLY_FIR_MAX	80

typedef struct
{
	bool active;
	uint8_t new_bits;
	uint8_t misses;
	uint8_t velocity;
	float pres_db;
	float peak_db;
	float pres_hist[8];
	double onset_pos;
	double first_miss_pos;
	double ended_pos;
}
Uph_PolyKey;

typedef struct
{
	uint32_t n;
	uint32_t bits;
	float cos_table[UPH_POLY_N / 2];
	float sin_table[UPH_POLY_N / 2];
}
Uph_PolyFFT;

typedef struct
{
	float sample_rate;
	float analysis_rate;
	uint32_t decim;
	uint32_t fir_taps;
	double fir_delay;
	float fir[UPH_POLY_FIR_MAX];
	float fir_history[UPH_POLY_FIR_MAX * 2];
	uint32_t fir_pos;
	uint32_t decim_phase;
	uint64_t input_count;

	float ring[UPH_POLY_RING];
	uint64_t ring_count;
	uint32_t hop_phase;
	uint64_t short_index;

	Uph_PolyFFT fft;
	float win_long[UPH_POLY_N];
	float win_short[UPH_POLY_NS];
	float re[UPH_POLY_N];
	float im[UPH_POLY_N];

	float mag[UPH_POLY_N / 2 + 1];
	float white[UPH_POLY_N / 2 + 1];
	float resid[UPH_POLY_N / 2 + 1];
	float gamma[UPH_POLY_N / 2 + 1];
	float diff[UPH_POLY_N / 2 + 1];
	float mag_hist[4][UPH_POLY_N / 2 + 1];
	float band_lo[UPH_POLY_BANDS], band_c[UPH_POLY_BANDS], band_hi[UPH_POLY_BANDS];

	uint16_t cand_first[UPH_POLY_CANDS + 1];
	uint16_t h_lo[UPH_POLY_CANDS * UPH_POLY_MAX_HARM];
	uint16_t h_hi[UPH_POLY_CANDS * UPH_POLY_MAX_HARM];
	float h_g[UPH_POLY_CANDS * UPH_POLY_MAX_HARM];
	float salience[UPH_POLY_CANDS];

	float short_db[3][UPH_POLY_NS / 2 + 1];
	uint8_t key_bins[128][UPH_POLY_SHORT_HARM];
	uint16_t pres_lo[128][8];
	uint16_t pres_hi[128][8];
	uint8_t pres_n[128];
	uint8_t key_bin_count[128];
	float rise[UPH_POLY_HIST][128];
	double short_pos[UPH_POLY_HIST];
	float level_db;

	Uph_PolyKey keys[128];
	uint64_t long_index;

	uint8_t readout_keys[UPH_POLY_MAX_VOICES];
	uint32_t readout_count;
	float readout_level_db;
}
Uph_PolyTracker;

void uph_poly_tracker_init(Uph_PolyTracker *tracker, float sample_rate);

void uph_poly_tracker_process(
	Uph_PolyTracker *tracker,
	const Uph_VoiceConfig *config,
	const float *mono,
	uint32_t frame_count,
	Uph_VoiceEventFn emit,
	void *user
);

void uph_poly_tracker_release_all(
	Uph_PolyTracker *tracker,
	Uph_VoiceEventFn emit,
	void *user
);

bool uph_chord_name(
	const uint8_t *keys,
	uint32_t count,
	char *out,
	size_t out_size
);
