#define UPH_MIDI_RECORD_RING_CAPACITY 1024
#define UPH_MIDI_RECORD_MAX_OPEN_NOTES 256
#define UPH_MIDI_RECORD_MIN_NOTE_BEATS (1.0 / 32.0)

_Static_assert((UPH_MIDI_RECORD_RING_CAPACITY & (UPH_MIDI_RECORD_RING_CAPACITY - 1)) == 0, "must be power of two");

typedef struct
{
	float time;
	uint8_t key;
	uint8_t velocity;
	bool note_on;
	bool pedal;
	bool retune;
	uint8_t from_key;
}
Uph_MidiRecordEvent;

typedef struct
{
	Uph_MidiRecordEvent buffer[UPH_MIDI_RECORD_RING_CAPACITY];
	_Atomic uint32_t head;
	_Atomic uint32_t tail;
}
Uph_MidiRecordRing;

typedef struct
{
	uint32_t pattern_index;
	uint32_t note_index;
	double raw_start_beat;
	double clock_offset;
	uint8_t key;
	bool sustained;
}
Uph_MidiRecordOpenNote;

typedef struct
{
	Uph_MidiRecordRing ring;
	Uph_MidiRecordEvent events[UPH_MIDI_RECORD_RING_CAPACITY];
	Uph_MidiRecordOpenNote open_notes[UPH_MIDI_RECORD_MAX_OPEN_NOTES];
	uint32_t open_note_count;
	_Atomic bool live_held_keys[128];
	_Atomic uint8_t live_pedals[UPH_MIDI_PEDAL_COUNT];
	double last_end_beat;
	bool sustain_batch;
	bool sustain_down;
	struct
	{
		_Atomic bool armed;
		bool active;
		Uph_ResourceIndex pattern_index;
		double clock;
	}
	pattern_take;
}
Uph_MidiRecorderState;

static Uph_MidiRecorderState uph__midi_recorder_state;

typedef struct
{
	bool active;
	bool committing;
	Uph_ResourceIndex pattern_index;
	Naui_List(Uph_MidiNote) notes;
	Naui_List(Uph_MidiPedalEvent) pedals;
}
Uph_MidiRecordHistory;

static Uph_MidiRecordHistory uph__midi_record_history;

static void uph_midi_record_ring_push(Uph_MidiRecordEvent event)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	uint32_t tail = atomic_load_explicit(&state->ring.tail, memory_order_relaxed);
	uint32_t head = atomic_load_explicit(&state->ring.head, memory_order_acquire);
	if ((uint32_t)(tail - head) >= UPH_MIDI_RECORD_RING_CAPACITY)
		return;

	state->ring.buffer[tail & (UPH_MIDI_RECORD_RING_CAPACITY - 1)] = event;
	atomic_store_explicit(&state->ring.tail, tail + 1, memory_order_release);
}

bool uph_midi_recorder_pattern_armed(void)
{
	return atomic_load_explicit(&uph__midi_recorder_state.pattern_take.armed, memory_order_relaxed);
}

void uph_midi_recorder_discard_take_history(void)
{
	Uph_MidiRecordHistory *history = &uph__midi_record_history;
	naui_list_free(history->notes);
	naui_list_free(history->pedals);
	*history = (Uph_MidiRecordHistory){ 0 };
}

void uph_midi_recorder_set_pattern_armed(bool armed)
{
	Uph_MidiRecordHistory *history = &uph__midi_record_history;
	const bool was_armed = uph_midi_recorder_pattern_armed();
	if (armed && !was_armed)
	{
		uph_midi_recorder_discard_take_history();
		const Uph_ResourceIndex index = uph_state.shared.selected_resource.index;
		if (uph_state.shared.selected_resource.type == UPH_RESOURCE_PATTERN && index < (uint32_t)naui_list_len(uph_state.project.midi_patterns))
		{
			Uph_MidiPattern *pattern = &uph_state.project.midi_patterns[index];
			history->active = true;
			history->pattern_index = index;
			history->notes = naui_list_clone(pattern->notes);
			history->pedals = naui_list_clone(pattern->pedals);
		}
	}
	else if (!armed && was_armed && history->active)
		history->committing = true;

	atomic_store_explicit(&uph__midi_recorder_state.pattern_take.armed, armed, memory_order_relaxed);
}

static bool uph_midi_record_accepts_input(bool from_voice)
{
	if (!(from_voice ? uph_state.settings.midi.record_voice : uph_state.settings.midi.record_controller))
		return false;

	return uph_state.shared.song_timeline_playing || (uph_midi_recorder_pattern_armed() && uph_midi_preview_playing());
}

void uph_midi_recorder_input_at(float time, bool note_on, uint8_t key, uint8_t velocity, bool from_voice)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (key > 127)
		return;

	if (note_on && velocity == 0)
		note_on = false;

	atomic_store_explicit(&state->live_held_keys[key], note_on, memory_order_relaxed);

	if (!uph_midi_record_accepts_input(from_voice))
		return;

	uph_midi_record_ring_push((Uph_MidiRecordEvent){
		.time = time,
		.key = key,
		.velocity = velocity,
		.note_on = note_on
	});
}

void uph_midi_recorder_input(bool note_on, uint8_t key, uint8_t velocity)
{
	uph_midi_recorder_input_at(naui_time(), note_on, key, velocity, false);
}

void uph_midi_recorder_retune_at(float time, uint8_t from_key, uint8_t to_key, uint8_t velocity)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (from_key > 127 || to_key > 127)
		return;

	atomic_store_explicit(&state->live_held_keys[from_key], false, memory_order_relaxed);
	atomic_store_explicit(&state->live_held_keys[to_key], true, memory_order_relaxed);

	if (!uph_midi_record_accepts_input(true))
		return;

	uph_midi_record_ring_push((Uph_MidiRecordEvent){
		.time = time,
		.key = to_key,
		.velocity = velocity,
		.note_on = true,
		.retune = true,
		.from_key = from_key
	});
}

static void uph_midi_record_retune(uint32_t pattern_index, uint8_t from_key, uint8_t to_key)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	Uph_Project *project = &uph_state.project;
	if (pattern_index >= naui_list_len(project->midi_patterns))
		return;

	Uph_MidiPattern *pattern = &project->midi_patterns[pattern_index];
	for (uint32_t i = 0; i < state->open_note_count; i++)
	{
		Uph_MidiRecordOpenNote *open = &state->open_notes[i];
		if (open->pattern_index != pattern_index || open->key != from_key)
			continue;

		if (open->note_index < naui_list_len(pattern->notes))
			pattern->notes[open->note_index].key_number = to_key;
		open->key = to_key;
		return;
	}
}

void uph_midi_recorder_pedal_input(uint8_t cc, uint8_t value)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	Uph_MidiPedalType type;
	if (!uph_midi_pedal_from_cc(cc, &type))
		return;

	value &= 0x7F;
	atomic_store_explicit(&state->live_pedals[type], value, memory_order_relaxed);

	if (!uph_midi_record_accepts_input(false))
		return;

	uph_midi_record_ring_push((Uph_MidiRecordEvent){
		.time = naui_time(),
		.key = type,
		.velocity = value,
		.pedal = true
	});
}

uint8_t uph_midi_recorder_pedal_value(Uph_MidiPedalType type)
{
	return type < UPH_MIDI_PEDAL_COUNT ? atomic_load_explicit(&uph__midi_recorder_state.live_pedals[type], memory_order_relaxed) : 0;
}

bool uph_midi_recorder_key_held(uint8_t key)
{
	return key < 128 && atomic_load_explicit(&uph__midi_recorder_state.live_held_keys[key], memory_order_relaxed);
}

static uint32_t uph_midi_record_ring_drain(Uph_MidiRecordEvent *out, uint32_t max_events)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	uint32_t head = atomic_load_explicit(&state->ring.head, memory_order_relaxed);
	uint32_t tail = atomic_load_explicit(&state->ring.tail, memory_order_acquire);

	uint32_t count = tail - head;
	if (count > max_events)
		count = max_events;

	if (out)
	{
		for (uint32_t i = 0; i < count; i++)
			out[i] = state->ring.buffer[(head + i) & (UPH_MIDI_RECORD_RING_CAPACITY - 1)];
	}

	atomic_store_explicit(&state->ring.head, head + count, memory_order_release);
	return count;
}

static void uph_midi_record_close_note(uint32_t open_index, double end_beat)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	Uph_MidiRecordOpenNote open = state->open_notes[open_index];
	state->open_notes[open_index] = state->open_notes[--state->open_note_count];
	end_beat += open.clock_offset;

	Uph_Project *project = &uph_state.project;
	if (open.pattern_index >= naui_list_len(project->midi_patterns))
		return;

	Uph_MidiPattern *pattern = &project->midi_patterns[open.pattern_index];
	if (open.note_index >= naui_list_len(pattern->notes))
		return;

	Uph_MidiNote *note = &pattern->notes[open.note_index];
	if (uph_state.settings.midi.record_quantize)
	{
		const Uph_SnapResolution grid = (Uph_SnapResolution)uph_state.settings.midi.record_quantize_grid;
		const double division = uph_snap_division(grid, 0.0f);
		note->length_beats = fmax(division, uph_snap_beat_round(end_beat - note->start_beat, grid, 0.0f));
		return;
	}

	const double length = end_beat - open.raw_start_beat;
	note->length_beats = length > UPH_MIDI_RECORD_MIN_NOTE_BEATS ? length : UPH_MIDI_RECORD_MIN_NOTE_BEATS;
}

static bool uph_midi_record_sustain_extends(void)
{
	return uph_state.settings.midi.sustain_extends_notes;
}

static void uph_midi_record_release_note(uint32_t open_index, double end_beat)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (uph_midi_record_sustain_extends() && state->sustain_down)
	{
		state->open_notes[open_index].sustained = true;
		return;
	}
	uph_midi_record_close_note(open_index, end_beat);
}

static void uph_midi_record_sustain_reset(void)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	state->sustain_batch = uph_midi_recorder_pedal_value(UPH_MIDI_PEDAL_SUSTAIN) >= 64;
	state->sustain_down = state->sustain_batch;
}

static void uph_midi_record_sustain_close(uint32_t pattern_index, double end_beat)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	for (uint32_t i = 0; i < state->open_note_count; )
	{
		if (state->open_notes[i].pattern_index == pattern_index && state->open_notes[i].sustained)
			uph_midi_record_close_note(i, end_beat);
		else
			i++;
	}
}

static bool uph_midi_record_sustain_event(uint32_t pattern_index, const Uph_MidiRecordEvent *event, double end_beat)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if ((Uph_MidiPedalType)event->key != UPH_MIDI_PEDAL_SUSTAIN)
		return false;

	state->sustain_down = event->velocity >= 64;
	if (!uph_midi_record_sustain_extends())
		return false;

	if (!state->sustain_down)
		uph_midi_record_sustain_close(pattern_index, end_beat);
	return true;
}

static void uph_midi_record_close_pattern_notes(uint32_t pattern_index, double end_beat)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	for (uint32_t i = 0; i < state->open_note_count; )
	{
		if (state->open_notes[i].pattern_index == pattern_index)
			uph_midi_record_close_note(i, end_beat);
		else
			i++;
	}
}

static void uph_midi_record_drop_pattern_notes(uint32_t pattern_index)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	for (uint32_t i = 0; i < state->open_note_count; )
	{
		if (state->open_notes[i].pattern_index == pattern_index)
			state->open_notes[i] = state->open_notes[--state->open_note_count];
		else
			i++;
	}
}

static void uph_midi_record_note_on(
	Uph_MidiPattern *pattern,
	uint32_t pattern_index,
	const Uph_TimelineBlock *block,
	double beat,
	uint8_t key,
	uint8_t velocity
)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	for (uint32_t i = 0; i < state->open_note_count; i++)
	{
		if (state->open_notes[i].pattern_index == pattern_index && state->open_notes[i].key == key)
		{
			uph_midi_record_close_note(i, beat - block->start_beat);
			break;
		}
	}

	double start_beat = beat;
	if (uph_state.settings.midi.record_quantize)
		start_beat = uph_snap_beat_round(beat, (Uph_SnapResolution)uph_state.settings.midi.record_quantize_grid, 0.0f);

	start_beat -= block->start_beat;
	if (start_beat < 0.0)
		start_beat = 0.0;

	const uint32_t note_index = (uint32_t)naui_list_len(pattern->notes);
	naui_list_push(pattern->notes, ((Uph_MidiNote){
		.start_beat = start_beat,
		.length_beats = UPH_MIDI_RECORD_MIN_NOTE_BEATS,
		.key_number = key,
		.velocity = velocity
	}));

	if (state->open_note_count < UPH_MIDI_RECORD_MAX_OPEN_NOTES)
	{
		state->open_notes[state->open_note_count++] = (Uph_MidiRecordOpenNote){
			.pattern_index = pattern_index,
			.note_index = note_index,
			.raw_start_beat = beat - block->start_beat,
			.key = key
		};
	}
}

static void uph_midi_record_pedal(Uph_MidiPattern *pattern, double local_beat, Uph_MidiPedalType type, uint8_t value)
{
	for (uint32_t i = (uint32_t)naui_list_len(pattern->pedals); i > 0; i--)
	{
		const Uph_MidiPedalEvent *previous = &pattern->pedals[i - 1];
		if (previous->type != type)
			continue;

		if (previous->value == value)
			return;
		break;
	}

	naui_list_push(pattern->pedals, ((Uph_MidiPedalEvent){
		.beat = local_beat > 0.0 ? local_beat : 0.0,
		.value = value,
		.type = type
	}));
	uph_midi_pedals_sort(pattern->pedals);
}

static void uph_midi_record_note_off(uint32_t pattern_index, const Uph_TimelineBlock *block, double beat, uint8_t key)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	for (uint32_t i = 0; i < state->open_note_count; i++)
	{
		if (state->open_notes[i].pattern_index == pattern_index && state->open_notes[i].key == key && !state->open_notes[i].sustained)
		{
			uph_midi_record_release_note(i, beat - block->start_beat);
			return;
		}
	}
}

static void uph_midi_record_begin_take(Uph_Track *track, double start_beat)
{
	uph_resources_add_pattern();

	const Uph_ResourceIndex pattern_index = (Uph_ResourceIndex)naui_list_len(uph_state.project.midi_patterns) - 1;
	uph_midi_record_drop_pattern_notes(pattern_index);

	Uph_TimelineBlock block = {
		.type = UPH_RESOURCE_PATTERN,
		.start_beat = start_beat,
		.length_beats = uph_time_signature_bar_length(),
		.resource_index = pattern_index
	};

	naui_list_push(track->blocks, block);
	track->armed_block = &track->blocks[naui_list_len(track->blocks) - 1];

	Uph_MidiPattern *pattern = &uph_state.project.midi_patterns[pattern_index];
	for (Uph_MidiPedalType type = 0; type < UPH_MIDI_PEDAL_COUNT; type++)
	{
		const uint8_t value = uph_midi_recorder_pedal_value(type);
		if (value > 0 && !(type == UPH_MIDI_PEDAL_SUSTAIN && uph_midi_record_sustain_extends()))
			uph_midi_record_pedal(pattern, 0.0, type, value);
	}
	uph_midi_record_sustain_reset();
}

void uph_midi_recorder_finish_take(Uph_Track *track)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (track->armed_block == UPH_INVALID_TIMELINE_BLOCK)
		return;

	Uph_Project *project = &uph_state.project;

	if (uph_track_armed_block_in_range(track))
	{
		Uph_TimelineBlock *block = track->armed_block;
		const uint32_t pattern_index = block->resource_index;

		if (pattern_index < naui_list_len(project->midi_patterns))
		{
			const double end_beat = state->last_end_beat - block->start_beat;
			uph_midi_record_close_pattern_notes(pattern_index, end_beat);

			const double pattern_length = uph_calculate_pattern_length(&project->midi_patterns[pattern_index]);
			if (pattern_length > block->length_beats)
				block->length_beats = pattern_length;
		}
	}

	track->armed_block = UPH_INVALID_TIMELINE_BLOCK;
}

static void uph_midi_record_tracks(
	Naui_List(Uph_Track) tracks,
	uint32_t event_count,
	float callback_time,
	double buffer_start_beat,
	double buffer_end_beat,
	float bpm
)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	Uph_Project *project = &uph_state.project;

	for (uint64_t i = 0; i < naui_list_len(tracks); i++)
	{
		Uph_Track *track = &tracks[i];
		uph_midi_record_tracks(track->subtracks, event_count, callback_time, buffer_start_beat, buffer_end_beat, bpm);

		if (track->type != UPH_RESOURCE_PATTERN)
			continue;

		if (!uph_track_is_recording(track))
		{
			uph_midi_recorder_finish_take(track);
			continue;
		}

		if (track->armed_block == UPH_INVALID_TIMELINE_BLOCK)
		{
			uph_midi_record_begin_take(track, buffer_start_beat);
			if (track->armed_block == UPH_INVALID_TIMELINE_BLOCK)
				continue;
		}

		if (!uph_track_armed_block_in_range(track))
		{
			track->armed_block = UPH_INVALID_TIMELINE_BLOCK;
			continue;
		}

		Uph_TimelineBlock *block = track->armed_block;
		const uint32_t pattern_index = block->resource_index;

		if (pattern_index >= naui_list_len(project->midi_patterns))
		{
			track->armed_block = UPH_INVALID_TIMELINE_BLOCK;
			continue;
		}

		Uph_MidiPattern *pattern = &project->midi_patterns[pattern_index];
		state->sustain_down = state->sustain_batch;

		for (uint32_t e = 0; e < event_count; e++)
		{
			const Uph_MidiRecordEvent *event = &state->events[e];

			double seconds_ago = callback_time - event->time;
			if (seconds_ago < 0.0)
				seconds_ago = 0.0;

			double beat = buffer_start_beat - uph_seconds_to_beats(seconds_ago, bpm);
			if (beat < block->start_beat)
				beat = block->start_beat;

			if (event->retune)
				uph_midi_record_retune(pattern_index, event->from_key, event->key);
			else if (event->pedal)
			{
				if (!uph_midi_record_sustain_event(pattern_index, event, beat - block->start_beat))
					uph_midi_record_pedal(pattern, beat - block->start_beat, (Uph_MidiPedalType)event->key, event->velocity);
			}
			else if (event->note_on)
				uph_midi_record_note_on(pattern, pattern_index, block, beat, event->key, event->velocity);
			else
				uph_midi_record_note_off(pattern_index, block, beat, event->key);
		}

		for (uint32_t o = 0; o < state->open_note_count; o++)
		{
			const Uph_MidiRecordOpenNote *open = &state->open_notes[o];
			if (open->pattern_index != pattern_index || open->note_index >= naui_list_len(pattern->notes))
				continue;

			const double length = (buffer_end_beat - block->start_beat) - open->raw_start_beat;
			pattern->notes[open->note_index].length_beats = length > UPH_MIDI_RECORD_MIN_NOTE_BEATS ? length : UPH_MIDI_RECORD_MIN_NOTE_BEATS;
		}

		block->length_beats = NAUI_MAX(
            uph_time_signature_bar_length(),
            buffer_end_beat - block->start_beat
        );
	}
}

void uph_midi_recorder_process(double buffer_start_beat, uint32_t frame_count, uint32_t sample_rate, float bpm, bool playing)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (!playing || bpm <= 0.0f)
	{
		if (!uph_midi_recorder_pattern_armed())
			uph_midi_record_ring_drain(NULL, UPH_MIDI_RECORD_RING_CAPACITY);
		return;
	}

	const float callback_time = naui_time();
	const uint32_t event_count = uph_midi_record_ring_drain(state->events, UPH_MIDI_RECORD_RING_CAPACITY);
	const double buffer_end_beat = buffer_start_beat + uph_seconds_to_beats((double)frame_count / (double)sample_rate, bpm);
	state->last_end_beat = buffer_end_beat;

	uph_midi_record_tracks(uph_state.project.tracks, event_count, callback_time, buffer_start_beat, buffer_end_beat, bpm);

	for (uint32_t e = 0; e < event_count; e++)
	{
		if (state->events[e].pedal && (Uph_MidiPedalType)state->events[e].key == UPH_MIDI_PEDAL_SUSTAIN)
			state->sustain_batch = state->events[e].velocity >= 64;
	}
}

#pragma region Pattern Take

bool uph_midi_recorder_note_recording(uint32_t pattern_index, uint32_t note_index)
{
	const Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (!state->pattern_take.active || state->pattern_take.pattern_index != pattern_index)
		return false;

	for (uint32_t i = 0; i < state->open_note_count; i++)
	{
		if (state->open_notes[i].pattern_index == pattern_index && state->open_notes[i].note_index == note_index)
			return true;
	}
	return false;
}

static void uph_midi_record_finish_pattern_take(void)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	if (!state->pattern_take.active)
		return;

	uph_midi_record_close_pattern_notes(state->pattern_take.pattern_index, state->pattern_take.clock);
	state->pattern_take.active = false;
}

static double uph_midi_record_pattern_local_beat(const Uph_MidiPreviewRange *range, double beats_ago)
{
	double local = range->start_beat - beats_ago;
	const double span = range->loop_end - range->loop_start;
	if (range->loop && local < range->loop_start && span > 0.0)
		local += span;
	return local > 0.0 ? local : 0.0;
}

static void uph_midi_record_pattern_note_on(Uph_MidiPattern *pattern, double local_beat, double clock_beat, uint8_t key, uint8_t velocity)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	const uint32_t pattern_index = state->pattern_take.pattern_index;
	for (uint32_t i = 0; i < state->open_note_count; i++)
	{
		if (state->open_notes[i].pattern_index == pattern_index && state->open_notes[i].key == key)
		{
			uph_midi_record_close_note(i, clock_beat);
			break;
		}
	}

	double start_beat = local_beat;
	if (uph_state.settings.midi.record_quantize)
		start_beat = fmax(0.0, uph_snap_beat_round(local_beat, (Uph_SnapResolution)uph_state.settings.midi.record_quantize_grid, 0.0f));

	const uint32_t note_index = (uint32_t)naui_list_len(pattern->notes);
	naui_list_push(pattern->notes, ((Uph_MidiNote){
		.start_beat = start_beat,
		.length_beats = UPH_MIDI_RECORD_MIN_NOTE_BEATS,
		.key_number = key,
		.velocity = velocity
	}));

	if (state->open_note_count < UPH_MIDI_RECORD_MAX_OPEN_NOTES)
	{
		state->open_notes[state->open_note_count++] = (Uph_MidiRecordOpenNote){
			.pattern_index = pattern_index,
			.note_index = note_index,
			.raw_start_beat = local_beat,
			.clock_offset = local_beat - clock_beat,
			.key = key
		};
	}
}

static void uph_midi_record_pattern_note_off(double clock_beat, uint8_t key)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	for (uint32_t i = 0; i < state->open_note_count; i++)
	{
		if (state->open_notes[i].pattern_index == state->pattern_take.pattern_index && state->open_notes[i].key == key && !state->open_notes[i].sustained)
		{
			uph_midi_record_release_note(i, clock_beat);
			return;
		}
	}
}

static bool uph_midi_record_lists_equal(const void *a, const void *b, size_t element_size)
{
	const size_t count = (size_t)naui_list_len(a);
	return count == (size_t)naui_list_len(b) && (count == 0 || memcmp(a, b, count * element_size) == 0);
}

void uph_midi_recorder_update(void)
{
	Uph_MidiRecordHistory *history = &uph__midi_record_history;
	if (!history->committing)
		return;

	Uph_Project *project = &uph_state.project;
	Uph_ActionNotesRecord data = { 0 };
	bool changed = false;

	uph_audio_engine_lock();
	uph_midi_record_finish_pattern_take();
	if (history->pattern_index < (uint32_t)naui_list_len(project->midi_patterns))
	{
		Uph_MidiPattern *pattern = &project->midi_patterns[history->pattern_index];
		changed = !uph_midi_record_lists_equal(pattern->notes, history->notes, sizeof(Uph_MidiNote))
			|| !uph_midi_record_lists_equal(pattern->pedals, history->pedals, sizeof(Uph_MidiPedalEvent));

		if (changed)
		{
			data = (Uph_ActionNotesRecord){
				.pattern_index = history->pattern_index,
				.old_notes = history->notes,
				.new_notes = naui_list_clone(pattern->notes),
				.old_pedals = history->pedals,
				.new_pedals = naui_list_clone(pattern->pedals),
				.applied_live = true
			};
		}
	}
	uph_audio_engine_unlock();

	if (changed)
	{
		*history = (Uph_MidiRecordHistory){ 0 };
		naui_action_execute_stack(UPH_ACTION_MIDI_NOTES_RECORD, data);
	}
	else
		uph_midi_recorder_discard_take_history();
}

void uph_midi_recorder_process_pattern(uint32_t frame_count, uint32_t sample_rate, float bpm)
{
	Uph_MidiRecorderState *state = &uph__midi_recorder_state;
	Uph_Project *project = &uph_state.project;

	Uph_MidiPreviewRange range;
	const bool recording = uph_midi_recorder_pattern_armed()
		&& bpm > 0.0f
		&& sample_rate > 0
		&& uph_midi_preview_buffer_range(&range)
		&& range.pattern_index < naui_list_len(project->midi_patterns);

	if (state->pattern_take.active && (!recording || state->pattern_take.pattern_index != range.pattern_index))
		uph_midi_record_finish_pattern_take();

	if (!recording)
	{
		if (!uph_state.shared.song_timeline_playing)
			uph_midi_record_ring_drain(NULL, UPH_MIDI_RECORD_RING_CAPACITY);
		return;
	}

	if (!state->pattern_take.active)
	{
		uph_midi_record_drop_pattern_notes(range.pattern_index);
		state->pattern_take.active = true;
		state->pattern_take.pattern_index = range.pattern_index;
		state->pattern_take.clock = 0.0;
		uph_midi_record_sustain_reset();
	}

	Uph_MidiPattern *pattern = &project->midi_patterns[range.pattern_index];
	const float callback_time = naui_time();
	const uint32_t event_count = uph_midi_record_ring_drain(state->events, UPH_MIDI_RECORD_RING_CAPACITY);
	const double clock = state->pattern_take.clock;

	for (uint32_t e = 0; e < event_count; e++)
	{
		const Uph_MidiRecordEvent *event = &state->events[e];
		const double seconds_ago = fmax(0.0, (double)(callback_time - event->time));
		const double beats_ago = uph_seconds_to_beats(seconds_ago, bpm);
		const double local_beat = uph_midi_record_pattern_local_beat(&range, beats_ago);
		const double clock_beat = clock - beats_ago;

		if (event->retune)
			uph_midi_record_retune(state->pattern_take.pattern_index, event->from_key, event->key);
		else if (event->pedal)
		{
			if (!uph_midi_record_sustain_event(state->pattern_take.pattern_index, event, clock_beat))
				uph_midi_record_pedal(pattern, local_beat, (Uph_MidiPedalType)event->key, event->velocity);
		}
		else if (event->note_on)
			uph_midi_record_pattern_note_on(pattern, local_beat, clock_beat, event->key, event->velocity);
		else
			uph_midi_record_pattern_note_off(clock_beat, event->key);
	}

	const double clock_end = clock + uph_seconds_to_beats((double)frame_count / (double)sample_rate, bpm);
	for (uint32_t o = 0; o < state->open_note_count; o++)
	{
		const Uph_MidiRecordOpenNote *open = &state->open_notes[o];
		if (open->pattern_index != range.pattern_index || open->note_index >= naui_list_len(pattern->notes))
			continue;

		const double length = clock_end + open->clock_offset - open->raw_start_beat;
		pattern->notes[open->note_index].length_beats = length > UPH_MIDI_RECORD_MIN_NOTE_BEATS ? length : UPH_MIDI_RECORD_MIN_NOTE_BEATS;
	}

	state->pattern_take.clock = clock_end;
}

#pragma endregion
