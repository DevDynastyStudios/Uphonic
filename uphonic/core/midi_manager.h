void uph_midi_on_input(
	const cmidi_event_t* event,
	void* userdata
);

void uph_midi_dispatch_note(
	bool note_on,
	uint8_t note,
	uint8_t velocity,
	float time
);

void uph_midi_dispatch_retune(
	uint8_t from_note,
	uint8_t to_note,
	uint8_t velocity,
	float time
);
