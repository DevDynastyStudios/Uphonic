#pragma once

#include <stdint.h>
#include <stdbool.h>

#define UPH_VOICE_MAX_CHORD_KEYS 6
#ifndef UPH_VOICE_RETRIGGER_DB
#define UPH_VOICE_RETRIGGER_DB	3.0f
#endif

typedef uint8_t Uph_VoiceChordMode;
enum
{
	UPH_VOICE_CHORD_OFF,
	UPH_VOICE_CHORD_ROOT,
	UPH_VOICE_CHORD_TOP,
	UPH_VOICE_CHORD_MODE_COUNT
};

typedef uint8_t Uph_VoiceMode;
enum
{
	UPH_VOICE_MODE_SINGLE,
	UPH_VOICE_MODE_POLY,
	UPH_VOICE_MODE_COUNT
};

typedef uint8_t Uph_VoiceChordType;
enum
{
	UPH_VOICE_CHORD_TYPE_TRIAD,
	UPH_VOICE_CHORD_TYPE_SEVENTH,
	UPH_VOICE_CHORD_TYPE_SUS2,
	UPH_VOICE_CHORD_TYPE_SUS4,
	UPH_VOICE_CHORD_TYPE_POWER,
	UPH_VOICE_CHORD_TYPE_COUNT
};

typedef struct
{
	float gate_db;
	float stable_ms;
	float change_ms;
	float release_ms;
	float retrigger_db;
	float tuning_cents;
	bool scale_snap;
	uint16_t scale_mask;
	uint8_t scale_root;
	Uph_VoiceChordMode chord_mode;
	Uph_VoiceChordType chord_type;
	Uph_VoiceMode mode;
	uint8_t max_voices;
}
Uph_VoiceConfig;

typedef struct
{
	double position;
	uint8_t key;
	uint8_t velocity;
	bool note_on;
	bool retune;
	uint8_t from_key;
}
Uph_VoiceEvent;

typedef void (*Uph_VoiceEventFn)(void *user, const Uph_VoiceEvent *event);

#define UPH_VOICE_WINDOW		384
#define UPH_VOICE_HOP			128
#define UPH_VOICE_TAU_CAP		400
#define UPH_VOICE_RING			2048
#define UPH_VOICE_FIR_MAX		160
#define UPH_VOICE_HISTORY		128
#define UPH_VOICE_MEDIAN		5

enum
{
	UPH_VOICE_STATE_IDLE,
	UPH_VOICE_STATE_PENDING,
	UPH_VOICE_STATE_ACTIVE
};

typedef struct
{
	float sample_rate;
	float analysis_rate;
	uint32_t decim;
	uint32_t tau_min;
	uint32_t tau_max;

	uint32_t fir_taps;
	double fir_delay;
	float fir[UPH_VOICE_FIR_MAX];
	float fir_history[UPH_VOICE_FIR_MAX * 2];
	uint32_t fir_pos;
	uint32_t decim_phase;

	float ring[UPH_VOICE_RING];
	uint64_t ring_count;
	uint32_t hop_phase;
	uint64_t input_count;

	float scratch[UPH_VOICE_WINDOW + UPH_VOICE_TAU_CAP];
	float yin_d[UPH_VOICE_TAU_CAP + 1];
	float yin_cmnd[UPH_VOICE_TAU_CAP + 1];

	float hop_db[UPH_VOICE_HISTORY];
	double hop_end[UPH_VOICE_HISTORY];
	uint64_t hop_index;

	float pitch_history[UPH_VOICE_MEDIAN];
	uint32_t pitch_history_count;
	uint32_t unvoiced_streak;
	bool loud;

	uint8_t state;
	double last_voiced_end;
	int64_t last_end_hop;

	uint32_t cand_frames;
	uint32_t cand_miss;
	float cand_sum;
	float cand_pitch[32];
	float cand_max_db;
	uint64_t cand_first_hop;
	uint64_t pend_first_hop;
	float pend_ms;
	float recent[24];
	uint32_t recent_count;
	uint32_t recent_pos;

	int32_t cur_key;
	uint8_t cur_velocity;
	float unvoiced_ms;
	int32_t change_key;
	uint32_t change_frames;
	float trail[15];
	uint32_t trail_count;
	uint32_t trail_pos;
	double change_pos;

	float env_peak;
	double since_trigger_ms;

	float per_db[UPH_VOICE_HISTORY];
	float per_peak_db;
	float dip_score[UPH_VOICE_HISTORY];
	float lag_est;
	uint32_t lag_jump_count;
	uint32_t active_hops;
	double pend_floor_pos;
	uint32_t gap_hops;
	double gap_start_pos;
	double last_trigger_pos;
	uint64_t last_trigger_hop;
	uint64_t gap_start_hop;
	bool dip_cand;
	double dip_cand_pos;
	uint64_t dip_cand_hop;
	uint64_t dip_cand_deadline;
	float dip_cand_ref;
	int32_t prior_key;
	int32_t last_key;
	float last_pitch;
	float prior_pitch;
	double note_pitch_sum;
	uint32_t note_pitch_n;
	double last_end_pos;

	bool retrig_pending;
	double retrig_pos;
	uint32_t retrig_frames;
	float retrig_sum;
	float retrig_pitch[32];
	float retrig_max_db;

	uint8_t active_keys[UPH_VOICE_MAX_CHORD_KEYS];
	double note_onset_pos;
	bool retune_open;
	int8_t retune_dir;
	uint32_t retune_still;
	float retune_prev;
	float retune_from;
	uint32_t active_count;

	bool readout_voiced;
	float readout_midi;
	float readout_level_db;
}
Uph_VoiceTracker;

void uph_voice_config_default(Uph_VoiceConfig *config);

void uph_voice_tracker_init(Uph_VoiceTracker *tracker, float sample_rate);

void uph_voice_tracker_process(
	Uph_VoiceTracker *tracker,
	const Uph_VoiceConfig *config,
	const float *mono,
	uint32_t frame_count,
	Uph_VoiceEventFn emit,
	void *user
);

void uph_voice_tracker_release_all(
	Uph_VoiceTracker *tracker,
	Uph_VoiceEventFn emit,
	void *user
);

uint8_t uph_voice_snap_key(
	float midi,
	bool snap,
	uint16_t scale_mask,
	uint8_t scale_root
);

uint32_t uph_voice_build_chord(
	const Uph_VoiceConfig *config,
	uint8_t key,
	uint8_t out[UPH_VOICE_MAX_CHORD_KEYS]
);
