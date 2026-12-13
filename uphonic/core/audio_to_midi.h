#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>

#define UPH_AUDIO_TO_MIDI_MAX_LAYERS 5

typedef struct
{
	double start_seconds;
	double end_seconds;
	uint8_t key;
	uint8_t velocity;
	uint8_t layer;
}
Uph_AudioNote;

uint32_t uph_audio_to_midi_detect(
	const float *mono,
	uint64_t frame_count,
	float sample_rate,
	const atomic_bool *cancel,
	Uph_AudioNote **out_notes
);

uint32_t uph_audio_to_midi_layers(
	const float *mono,
	uint64_t frame_count,
	float sample_rate,
	Uph_AudioNote *notes,
	uint32_t note_count
);
