#pragma once

typedef struct
{
	Naui_String name;
	float lifetime;
}
Uph_SampleToMidiPending;

void uph_sample_to_midi_start(Uph_ResourceIndex sample_index, bool layers);

void uph_sample_to_midi_update(void);

void uph_sample_to_midi_cancel_all(void);

uint32_t uph_sample_to_midi_pending_count(void);

Uph_SampleToMidiPending *uph_sample_to_midi_pending(uint32_t index);
