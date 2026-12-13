static inline Uph_ActionTrackRef uph_action_track_ref_root(void)
{
	return (Uph_ActionTrackRef){ 0 };
}

static inline Uph_ActionTrackRef uph_action_track_ref_master(void)
{
	return (Uph_ActionTrackRef){ .path = { 0 }, .depth = 1 };
}

static inline bool uph_action_track_ref_is_master(Uph_ActionTrackRef ref)
{
	return ref.depth == 1 && ref.path[0] == 0;
}

static inline bool uph_action_track_ref_valid(Uph_ActionTrackRef ref)
{
	return ref.depth > 0;
}

static inline uint32_t uph_action_track_ref_index(Uph_ActionTrackRef ref)
{
	return ref.depth > 0 ? ref.path[ref.depth - 1] : 0;
}

static inline Uph_ActionTrackRef uph_action_track_ref_child(Uph_ActionTrackRef owner, uint32_t index)
{
	if (owner.depth >= UPH_ACTION_TRACK_MAX_DEPTH)
		return uph_action_track_ref_root();

	owner.path[owner.depth++] = index;
	return owner;
}

static inline Uph_ActionTrackRef uph_action_track_ref_top(uint32_t index)
{
	return uph_action_track_ref_child(uph_action_track_ref_root(), index);
}

static inline Uph_ActionTrackRef uph_action_track_ref_owner(Uph_ActionTrackRef ref)
{
	if (ref.depth > 0)
		ref.depth--;
	return ref;
}

static inline bool uph_action_track_ref_has_prefix(Uph_ActionTrackRef ref, Uph_ActionTrackRef prefix)
{
	if (ref.depth < prefix.depth)
		return false;

	for (uint8_t i = 0; i < prefix.depth; i++)
	{
		if (ref.path[i] != prefix.path[i])
			return false;
	}
	return true;
}

static inline bool uph_action_track_ref_equal(Uph_ActionTrackRef a, Uph_ActionTrackRef b)
{
	return a.depth == b.depth && uph_action_track_ref_has_prefix(a, b);
}

static inline int uph_action_track_ref_compare(Uph_ActionTrackRef a, Uph_ActionTrackRef b)
{
	const uint8_t shared = a.depth < b.depth ? a.depth : b.depth;
	for (uint8_t i = 0; i < shared; i++)
	{
		if (a.path[i] != b.path[i])
			return a.path[i] < b.path[i] ? -1 : 1;
	}

	if (a.depth != b.depth)
		return a.depth < b.depth ? -1 : 1;
	return 0;
}

static inline Uph_ActionTrackRef uph_action_track_ref_after_insert(Uph_ActionTrackRef ref, Uph_ActionTrackRef inserted)
{
	if (inserted.depth == 0)
		return ref;

	const Uph_ActionTrackRef owner = uph_action_track_ref_owner(inserted);
	if (ref.depth <= owner.depth || !uph_action_track_ref_has_prefix(ref, owner))
		return ref;

	if (ref.path[owner.depth] >= inserted.path[owner.depth])
		ref.path[owner.depth]++;
	return ref;
}

static inline Uph_ActionTrackRef uph_action_track_ref_after_remove(Uph_ActionTrackRef ref, Uph_ActionTrackRef removed)
{
	if (removed.depth == 0)
		return ref;

	const Uph_ActionTrackRef owner = uph_action_track_ref_owner(removed);
	if (ref.depth <= owner.depth || !uph_action_track_ref_has_prefix(ref, owner))
		return ref;

	if (ref.path[owner.depth] == removed.path[owner.depth])
		return uph_action_track_ref_root();
	if (ref.path[owner.depth] > removed.path[owner.depth])
		ref.path[owner.depth]--;
	return ref;
}

static inline Uph_ActionTrackRef uph_action_track_ref_after_move(Uph_ActionTrackRef ref, Uph_ActionTrackRef src, Uph_ActionTrackRef dst)
{
	if (src.depth == 0 || !uph_action_track_ref_valid(ref))
		return ref;

	if (uph_action_track_ref_has_prefix(ref, src))
	{
		Uph_ActionTrackRef moved = dst;
		for (uint8_t i = src.depth; i < ref.depth; i++)
			moved = uph_action_track_ref_child(moved, ref.path[i]);
		return moved;
	}

	return uph_action_track_ref_after_insert(uph_action_track_ref_after_remove(ref, src), dst);
}

static inline Uph_ActionSampleSettings uph_action_sample_settings_capture(const Uph_Sample *sample)
{
	return (Uph_ActionSampleSettings){
		.time_scale = sample->time_scale,
		.tempo_bpm = sample->tempo_bpm,
		.gain = sample->gain,
		.loop_region = sample->loop_region,
		.pitch = sample->pitch,
		.mode = sample->mode,
		.follow_tempo = sample->follow_tempo,
		.normalized = sample->normalized,
		.reversed = sample->reversed
	};
}

static inline void uph_action_sample_settings_apply(Uph_Sample *sample, const Uph_ActionSampleSettings *settings)
{
	sample->time_scale = settings->time_scale;
	sample->tempo_bpm = settings->tempo_bpm;
	sample->gain = settings->gain;
	sample->loop_region = settings->loop_region;
	sample->pitch = settings->pitch;
	sample->mode = settings->mode;
	sample->follow_tempo = settings->follow_tempo;
	sample->normalized = settings->normalized;
	sample->reversed = settings->reversed;
}

static inline bool uph_action_sample_settings_equal(const Uph_ActionSampleSettings *a, const Uph_ActionSampleSettings *b)
{
	return a->time_scale == b->time_scale
		&& a->tempo_bpm == b->tempo_bpm
		&& a->gain == b->gain
		&& a->loop_region.start == b->loop_region.start
		&& a->loop_region.end == b->loop_region.end
		&& a->pitch == b->pitch
		&& a->mode == b->mode
		&& a->follow_tempo == b->follow_tempo
		&& a->normalized == b->normalized
		&& a->reversed == b->reversed;
}

#define UPH_REGISTER_ACTION(name, prefix, ...) \
	naui_register_action(name, \
	{ \
		.execute = prefix##_execute, \
		.undo = prefix##_undo, \
		__VA_ARGS__ \
	})

void uph_action_refresh_block_defaults(void)
{
	const Uph_ResourceType type = uph_state.shared.selected_resource.type;
	const Uph_ResourceIndex index = uph_state.shared.selected_resource.index;

	uph_state.shared.song_timeline_current_block_start_offset = 0.0;

	if (type == UPH_RESOURCE_PATTERN && index < (uint32_t)naui_list_len(uph_state.project.midi_patterns))
	{
		uph_state.shared.song_timeline_current_block_length = uph_calculate_pattern_length(&uph_state.project.midi_patterns[index]);
	}
	else if (type == UPH_RESOURCE_AUTOMATION && index < (uint32_t)naui_list_len(uph_state.project.automations))
	{
		uph_state.shared.song_timeline_current_block_length = uph_calculate_automation_length(&uph_state.project.automations[index]);
	}
	else if (type == UPH_RESOURCE_SAMPLE && index < (uint32_t)naui_list_len(uph_state.project.samples))
	{
		const Uph_Sample* sample = &uph_state.project.samples[index];
		if (sample->data_index < (uint32_t)naui_list_len(uph_state.project.sample_data))
		{
			const Uph_SampleData* data = &uph_state.project.sample_data[sample->data_index];
			uph_state.shared.song_timeline_current_block_length = uph_sample_block_length_beats(sample, data, 0.0);
		}
	}
}

void uph_action_resource_removed(Uph_ResourceType type, Uph_ResourceIndex index)
{
	Uph_SelectedResourceState *selected = &uph_state.shared.selected_resource;
	selected->renaming = false;
	uph_block_clipboard_clear();
	if (selected->type != type)
		return;

	uint32_t count = 0;
	if (type == UPH_RESOURCE_PATTERN)
		count = (uint32_t)naui_list_len(uph_state.project.midi_patterns);
	else if (type == UPH_RESOURCE_SAMPLE)
		count = (uint32_t)naui_list_len(uph_state.project.samples);
	else if (type == UPH_RESOURCE_AUTOMATION)
		count = (uint32_t)naui_list_len(uph_state.project.automations);

	if (selected->index > index)
		selected->index--;
	else if (selected->index == index)
	{
		if (count == 0)
			selected->type = UPH_RESOURCE_NONE;
		else if (index >= count)
			selected->index = count - 1;
	}

	uph_action_refresh_block_defaults();
}

void uph_action_resource_restored(Uph_ResourceType type, Uph_ResourceIndex index)
{
	uph_state.shared.selected_resource.type = type;
	uph_state.shared.selected_resource.index = index;
	uph_state.shared.selected_resource.renaming = false;
	uph_block_clipboard_clear();
	uph_action_refresh_block_defaults();
}

void uph_action_initialize()
{
	UPH_REGISTER_ACTION(UPH_ACTION_PATTERN_CREATE, uph__action_pattern_create);
	UPH_REGISTER_ACTION(UPH_ACTION_PATTERN_DELETE, uph__action_pattern_delete, .destroy = uph__action_pattern_delete_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_PATTERN_RENAME, uph__action_pattern_rename);
	UPH_REGISTER_ACTION(UPH_ACTION_PATTERN_DUPLICATE, uph__action_pattern_duplicate);
	UPH_REGISTER_ACTION(UPH_ACTION_PATTERN_IMPORT, uph__action_pattern_import, .destroy = uph__action_pattern_import_destroy);

	UPH_REGISTER_ACTION(UPH_ACTION_SAMPLE_DELETE, uph__action_sample_delete, .destroy = uph__action_sample_delete_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_SAMPLE_RENAME, uph__action_sample_rename);
	UPH_REGISTER_ACTION(UPH_ACTION_SAMPLE_DUPLICATE, uph__action_sample_duplicate);
	UPH_REGISTER_ACTION(UPH_ACTION_SAMPLE_EDIT, uph__action_sample_edit);

	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_CREATE, uph__action_track_create);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_DELETE, uph__action_track_delete, .destroy = uph__action_track_delete_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_AUTOMATION_CREATE, uph__action_track_automation_create);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_RENAME, uph__action_track_rename);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_COLOR, uph__action_track_color);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_GROUP, uph__action_track_group, .destroy = uph__action_track_group_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_UNGROUP, uph__action_track_group, .destroy = uph__action_track_group_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_INSTRUMENT, uph__action_track_instrument, .destroy = uph__action_track_instrument_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_MUTE, uph__action_track_state);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_SOLO, uph__action_track_solo, .redo = uph__action_track_solo_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_VOLUME, uph__action_track_value);
	UPH_REGISTER_ACTION(UPH_ACTION_TRACK_PAN, uph__action_track_value);

	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_CREATE, uph__action_automation_create);
	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_DELETE, uph__action_automation_delete, .destroy = uph__action_automation_delete_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_RENAME, uph__action_automation_rename);
	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_DUPLICATE, uph__action_automation_duplicate);
	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_POINT_CREATE, uph__action_automation_point_create, .redo = uph__action_automation_point_create_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_POINT_DELETE, uph__action_automation_point_delete);
	UPH_REGISTER_ACTION(UPH_ACTION_AUTOMATION_POINT_MOVE, uph__action_automation_point_move, .redo = uph__action_automation_point_move_redo);

	UPH_REGISTER_ACTION(UPH_ACTION_BLOCK_CREATE, uph__action_block_create, .redo = uph__action_block_create_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_BLOCK_DELETE, uph__action_block_delete);
	UPH_REGISTER_ACTION(UPH_ACTION_BLOCK_MOVE, uph__action_block_transform, .redo = uph__action_block_transform_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_BLOCK_RESIZE, uph__action_block_transform, .redo = uph__action_block_transform_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_BLOCK_RELINK, uph__action_block_relink);

	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTE_CREATE, uph__action_note_create, .redo = uph__action_note_create_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTE_DELETE, uph__action_note_delete);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTE_MOVE, uph__action_note_transform, .redo = uph__action_note_transform_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTE_RESIZE, uph__action_note_transform, .redo = uph__action_note_transform_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTE_VELOCITY, uph__action_note_velocity, .redo = uph__action_note_velocity_redo);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTES_ERASE, uph__action_notes_erase, .redo = uph__action_notes_erase_redo, .destroy = uph__action_notes_erase_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_PEDALS_EDIT, uph__action_pedals_edit, .redo = uph__action_pedals_edit_redo, .destroy = uph__action_pedals_edit_destroy);
	UPH_REGISTER_ACTION(UPH_ACTION_MIDI_NOTES_RECORD, uph__action_notes_record, .redo = uph__action_notes_record_redo, .destroy = uph__action_notes_record_destroy);
}
