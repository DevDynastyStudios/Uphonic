typedef struct
{
	uint32_t resource_index;
	bool resource_exists;
} Uph_ActionTrackCreate;

typedef struct
{
	Uph_ActionTrackRef parent;
	Naui_String name;
	int32_t effect_index;
	uint64_t param_id;
	uint32_t index;
	Uph_AutomationTarget target;
	bool resource_exists;
} Uph_ActionTrackAutomationCreate;

typedef struct
{
	Uph_ActionTrackRef track;
	Uph_Track removed;
	bool deleted;
} Uph_ActionTrackDelete;

typedef struct
{
	Uph_ActionTrackRef track;
	Naui_String old_name;
	Naui_String new_name;
} Uph_ActionTrackRename;

typedef struct
{
	Uph_ActionTrackRef track;
	int32_t old_color;
	int32_t new_color;
} Uph_ActionTrackColor;

typedef struct
{
	Uph_ActionTrackRef track;
	Uph_Plugin stashed;
	Uph_ResourceType stashed_type;
} Uph_ActionTrackInstrument;

typedef struct
{
	Uph_ActionTrackRef group;
	Naui_List(Uph_ActionTrackRef) children;
	Uph_Track shell;
	bool grouped;
} Uph_ActionTrackGroup;

typedef struct
{
	Uph_ActionTrackRef track;
	Uph_TrackState old_state;
	Uph_TrackState new_state;
	bool cleared_solo;
} Uph_ActionTrackState;

typedef struct
{
	Uph_ActionTrackRef track;
	Uph_ActionTrackRef old_solo;
	Uph_ActionTrackRef new_solo;
	bool unmuted;
} Uph_ActionTrackSolo;

typedef uint8_t Uph_ActionTrackValueKind;
enum
{
	UPH_ACTION_TRACK_VALUE_VOLUME,
	UPH_ACTION_TRACK_VALUE_PAN
};

typedef struct
{
	Uph_ActionTrackRef track;
	Uph_ActionTrackValueKind kind;
	float old_value;
	float new_value;
} Uph_ActionTrackValue;

typedef struct
{
	Uph_ActionTrackRef track;
	Uph_ActionTrackValueKind kind;
	float old_value;
	bool active;
} Uph_ActionTrackValueEdit;

static Uph_ActionTrackValueEdit uph__action_track_value_edit;

#pragma region Track References

static Naui_List(Uph_Track) *uph_action_track_list_ptr(Uph_ActionTrackRef owner)
{
	if (owner.depth == 0)
		return &uph_state.project.tracks;

	Uph_Track *track = uph_action_track_resolve(owner);
	return track ? &track->subtracks : NULL;
}

static bool uph_action_track_find(Naui_List(Uph_Track) tracks, const Uph_Track *track, Uph_ActionTrackRef owner, Uph_ActionTrackRef *out)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(tracks); i++)
	{
		const Uph_ActionTrackRef ref = uph_action_track_ref_child(owner, i);
		if (ref.depth == 0)
			return false;

		if (&tracks[i] == track)
		{
			*out = ref;
			return true;
		}

		if (uph_action_track_find(tracks[i].subtracks, track, ref, out))
			return true;
	}

	return false;
}

Uph_Track *uph_action_track_resolve_in(Naui_List(Uph_Track) tracks, Uph_ActionTrackRef ref)
{
	if (ref.depth == 0)
		return NULL;

	Uph_Track *track = NULL;
	for (uint8_t i = 0; i < ref.depth; i++)
	{
		if (ref.path[i] >= (uint32_t)naui_list_len(tracks))
			return NULL;

		track = &tracks[ref.path[i]];
		tracks = track->subtracks;
	}

	return track;
}

Uph_Track *uph_action_track_resolve(Uph_ActionTrackRef ref)
{
	return uph_action_track_resolve_in(uph_state.project.tracks, ref);
}

Uph_ActionTrackRef uph_action_track_ref(const Uph_Track *track)
{
	Uph_ActionTrackRef ref = uph_action_track_ref_root();
	if (!track)
		return ref;

	uint32_t depth = 0;
	for (const Uph_Track *t = track; t; t = t->parent)
		depth++;

	if (depth <= UPH_ACTION_TRACK_MAX_DEPTH)
	{
		ref.depth = (uint8_t)depth;
		for (const Uph_Track *t = track; t; t = t->parent)
			ref.path[--depth] = t->index;

		if (uph_action_track_resolve(ref) == track)
			return ref;
	}

	ref = uph_action_track_ref_root();
	uph_action_track_find(uph_state.project.tracks, track, uph_action_track_ref_root(), &ref);
	return ref;
}

static Uph_TrackState *uph_action_track_state_ptr(Uph_ActionTrackRef ref)
{
	Uph_Track *track = uph_action_track_resolve(ref);
	return track ? &track->state : NULL;
}

static float *uph_action_track_value_ptr(Uph_ActionTrackRef ref, Uph_ActionTrackValueKind kind)
{
	Uph_Track *track = uph_action_track_resolve(ref);
	if (!track)
		return NULL;

	return kind == UPH_ACTION_TRACK_VALUE_PAN ? &track->pan : &track->volume;
}

typedef struct
{
	Uph_ActionTrackRef mixer;
	Uph_ActionTrackRef plugin_list;
	Uph_ActionTrackRef automation_list;
	Uph_ActionTrackRef soloed;
	Uph_ActionTrackRef record;
} Uph_ActionTrackPointers;

static Uph_ActionTrackPointers uph_action_track_pointers_capture(void)
{
	return (Uph_ActionTrackPointers){
		.mixer = uph_action_track_ref(uph_state.shared.current_mixer_track),
		.plugin_list = uph_action_track_ref(uph_state.shared.current_plugin_list_track),
		.automation_list = uph_action_track_ref(uph_state.shared.current_automation_list_track),
		.soloed = uph_action_track_ref(uph_state.project.soloed_track),
		.record = uph_action_track_ref(uph_state.shared.record_track)
	};
}

static Uph_Track *uph_action_track_pointer_shift(Uph_ActionTrackRef ref, Uph_ActionTrackRef changed, int32_t delta)
{
	ref = delta > 0 ? uph_action_track_ref_after_insert(ref, changed) : uph_action_track_ref_after_remove(ref, changed);
	return uph_action_track_resolve(ref);
}

static void uph_action_tracks_changed(Uph_ActionTrackPointers before, Uph_ActionTrackRef changed, int32_t delta)
{
	uph_resources_link_tracks(uph_state.project.tracks);
	uph_resources_refresh_param_usage(uph_state.project.tracks);
	uph_state.shared.current_mixer_track = uph_action_track_pointer_shift(before.mixer, changed, delta);
	// The rest of the multi-selection can't be shifted (pointers), so it collapses to the current track.
	naui_list_clear(uph_state.shared.selected_mixer_tracks);
	if (uph_state.shared.current_mixer_track)
		naui_list_push(uph_state.shared.selected_mixer_tracks, uph_state.shared.current_mixer_track);
	uph_state.shared.current_plugin_list_track = uph_action_track_pointer_shift(before.plugin_list, changed, delta);
	uph_state.shared.current_automation_list_track = uph_action_track_pointer_shift(before.automation_list, changed, delta);
	uph_state.project.soloed_track = uph_action_track_pointer_shift(before.soloed, changed, delta);
	uph_state.shared.record_track = uph_action_track_pointer_shift(before.record, changed, delta);
	uph_song_timeline_invalidate_tracks();
}

static void uph_action_track_hide_plugins(Uph_Track *track)
{
	if (track->instrument.loaded)
		uph_plugin_hide_window(&track->instrument);

	for (uint32_t e = 0; e < (uint32_t)naui_list_len(track->effects); e++)
	{
		if (track->effects[e].plugin.loaded)
			uph_plugin_hide_window(&track->effects[e].plugin);
	}

	for (uint32_t s = 0; s < (uint32_t)naui_list_len(track->subtracks); s++)
		uph_action_track_hide_plugins(&track->subtracks[s]);
}

static void uph_action_remove_param_lanes(Uph_Track *track, Uph_Plugin *plugin)
{
	bool removed_lane = false;
	for (int32_t s = (int32_t)naui_list_len(track->subtracks) - 1; s >= 0; s--)
	{
		Uph_Track *lane = &track->subtracks[s];
		if (!uph_resources_lane_targets_plugin(lane, plugin))
			continue;

		const Uph_ActionTrackRef ref = uph_action_track_ref(lane);
		const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();
		uph_resources_remove_track(lane);
		uph_action_tracks_changed(before, ref, -1);
		removed_lane = true;
	}

	if (removed_lane)
		naui_action_clear_history();
}

void uph_action_track_unload_plugin(Uph_Track *track, Uph_Plugin *plugin)
{
	uph_audio_engine_lock();

	uph_action_remove_param_lanes(track, plugin);
	uph_plugin_unload(plugin);

	uph_audio_engine_unlock();
}

void uph_action_track_set_instrument(Uph_Track *track, Uph_Plugin plugin)
{
	uph_audio_engine_lock();
	uph_action_remove_param_lanes(track, &track->instrument);
	uph_audio_engine_unlock();

	Uph_ActionTrackInstrument data = {
		.track = uph_action_track_ref(track),
		.stashed = plugin,
		.stashed_type = track->type
	};

	if (plugin.loaded || uph_plugin_loading(&plugin))
		data.stashed_type = UPH_RESOURCE_PATTERN;
	else if (naui_list_len(track->blocks) == 0)
		data.stashed_type = UPH_RESOURCE_NONE;

	naui_action_execute_stack(UPH_ACTION_TRACK_INSTRUMENT, data);
}

#pragma endregion

#pragma region Track Create
bool uph__action_track_create_execute(void* userdata)
{
	Uph_ActionTrackCreate* data = userdata;
	const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();

	uph_resources_add_track(naui_string_from_cstr(NAUI_TR("song_timeline.track.title")), uph_resources_random_track_color_index());
	data->resource_index = (uint32_t)naui_list_len(uph_state.project.tracks) - 1;
	data->resource_exists = true;

	uph_action_tracks_changed(before, uph_action_track_ref_top(data->resource_index), 1);
	return true;
}

bool uph__action_track_create_undo(void* userdata)
{
	Uph_ActionTrackCreate* data = userdata;
	if (!data->resource_exists)
		return false;

	const Uph_ActionTrackRef ref = uph_action_track_ref_top(data->resource_index);
	Uph_Track* track = uph_action_track_resolve(ref);
	if (!track)
		return false;

	const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();
	uph_resources_remove_track(track);
	data->resource_exists = false;

	uph_action_tracks_changed(before, ref, -1);
	return true;
}

#pragma endregion

#pragma region Track Delete
bool uph__action_track_delete_execute(void* userdata)
{
	Uph_ActionTrackDelete* data = userdata;
	if (uph_action_track_ref_is_master(data->track))
		return false;

	Uph_Track* track = uph_action_track_resolve(data->track);
	if (!track)
		return false;

	Naui_List(Uph_Track) *list = uph_action_track_list_ptr(uph_action_track_ref_owner(data->track));
	if (!list)
		return false;

	const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();
	data->removed = *track;
	uph_action_track_hide_plugins(&data->removed);

	naui_list_remove(*list, uph_action_track_ref_index(data->track));

	data->deleted = true;
	uph_action_tracks_changed(before, data->track, -1);
	return true;
}


bool uph__action_track_delete_undo(void* userdata)
{
	Uph_ActionTrackDelete* data = userdata;
	if (!data->deleted)
		return false;

	const uint32_t index = uph_action_track_ref_index(data->track);
	Naui_List(Uph_Track) *list = uph_action_track_list_ptr(uph_action_track_ref_owner(data->track));
	if (!list || index > (uint32_t)naui_list_len(*list))
		return false;

	const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();
	naui_list_insert(*list, data->removed, index);

	data->deleted = false;
	uph_action_tracks_changed(before, data->track, 1);
	return true;
}

void uph__action_track_delete_destroy(void* userdata)
{
	Uph_ActionTrackDelete* data = userdata;
	if (!data->deleted)
		return;

	Naui_List(Uph_Track) detached = NULL;
	naui_list_push(detached, data->removed);
	uph_resources_clear_tracks_recursive(detached);
	data->deleted = false;
}

#pragma endregion

#pragma region Track Rename
bool uph__action_track_rename_execute(void* userdata)
{
	Uph_ActionTrackRename* data = userdata;
	Uph_Track* track = uph_action_track_resolve(data->track);
	if (!track)
		return false;

	track->name = data->new_name;
	return true;
}

bool uph__action_track_rename_undo(void* userdata)
{
	Uph_ActionTrackRename* data = userdata;
	Uph_Track* track = uph_action_track_resolve(data->track);
	if (!track)
		return false;

	track->name = data->old_name;
	return true;
}

#pragma endregion

#pragma region Track Color
bool uph__action_track_color_execute(void* userdata)
{
	Uph_ActionTrackColor* data = userdata;
	Uph_Track* track = uph_action_track_resolve(data->track);
	if (!track)
		return false;

	track->color_index = data->new_color;
	return true;
}

bool uph__action_track_color_undo(void* userdata)
{
	Uph_ActionTrackColor* data = userdata;
	Uph_Track* track = uph_action_track_resolve(data->track);
	if (!track)
		return false;

	track->color_index = data->old_color;
	return true;
}

#pragma endregion

#pragma region Track Instrument
bool uph__action_track_instrument_execute(void* userdata)
{
	Uph_ActionTrackInstrument* data = userdata;
	Uph_Track* track = uph_action_track_resolve(data->track);
	if (!track)
		return false;

	uph_audio_engine_lock();
	const Uph_Plugin plugin = track->instrument;
	const Uph_ResourceType type = track->type;
	track->instrument = data->stashed;
	track->type = data->stashed_type;
	data->stashed = plugin;
	data->stashed_type = type;
	uph_audio_engine_unlock();

	uph_plugin_hide_window(&data->stashed);
	return true;
}

bool uph__action_track_instrument_undo(void* userdata)
{
	return uph__action_track_instrument_execute(userdata);
}

void uph__action_track_instrument_destroy(void* userdata)
{
	Uph_ActionTrackInstrument* data = userdata;
	uph_plugin_unload(&data->stashed);
}

#pragma endregion

#pragma region Track Group
bool uph__action_track_group_execute(void* userdata)
{
	Uph_ActionTrackGroup* data = userdata;
	const uint32_t count = (uint32_t)naui_list_len(data->children);
	if (count == 0)
		return false;

	if (data->grouped)
	{
		if (!uph_resources_unwrap_tracks(data->group, data->children, count, &data->shell))
			return false;
	}
	else
	{
		Uph_Track *group = uph_resources_wrap_tracks(data->children, count, data->shell);
		if (!group)
			return false;

		data->group = uph_action_track_ref(group);
	}

	data->grouped = !data->grouped;
	return true;
}

bool uph__action_track_group_undo(void* userdata)
{
	return uph__action_track_group_execute(userdata);
}

void uph__action_track_group_destroy(void* userdata)
{
	Uph_ActionTrackGroup* data = userdata;
	if (!data->grouped)
	{
		Naui_List(Uph_Track) detached = NULL;
		naui_list_push(detached, data->shell);
		uph_resources_clear_tracks_recursive(detached);
	}

	naui_list_free(data->children);
	data->children = NULL;
}

#pragma endregion

#pragma region Track Mute
bool uph__action_track_state_execute(void* userdata)
{
	Uph_ActionTrackState* data = userdata;
	Uph_TrackState* state = uph_action_track_state_ptr(data->track);
	if (!state)
		return false;

	const Uph_TrackState mask = data->old_state ^ data->new_state;
	*state = (*state & (Uph_TrackState)~mask) | (data->new_state & mask);

	Uph_Track* track = uph_action_track_resolve(data->track);
	data->cleared_solo = track && (mask & data->new_state & UPH_TRACK_MUTED) && uph_state.project.soloed_track == track;
	if (data->cleared_solo)
		uph_state.project.soloed_track = NULL;
	return true;
}

bool uph__action_track_state_undo(void* userdata)
{
	Uph_ActionTrackState* data = userdata;
	Uph_TrackState* state = uph_action_track_state_ptr(data->track);
	if (!state)
		return false;

	const Uph_TrackState mask = data->old_state ^ data->new_state;
	*state = (*state & (Uph_TrackState)~mask) | (data->old_state & mask);

	if (data->cleared_solo)
		uph_state.project.soloed_track = uph_action_track_resolve(data->track);
	return true;
}

#pragma endregion

#pragma region Track Solo
bool uph__action_track_solo_execute(void* userdata)
{
	Uph_ActionTrackSolo* data = userdata;
	Uph_Track* track = uph_action_track_resolve(data->track);
	// Groups and the tracks inside them can be soloed; automation lanes can't. There is only ever one solo
	// (project->soloed_track), so soloing something un-solos whatever was soloed before, in any group.
	if (!track || track->type == UPH_RESOURCE_AUTOMATION)
		return false;

	Uph_Project* project = &uph_state.project;
	data->old_solo = uph_action_track_ref(project->soloed_track);
	project->soloed_track = (project->soloed_track == track) ? NULL : track;
	data->new_solo = uph_action_track_ref(project->soloed_track);

	data->unmuted = project->soloed_track && (project->soloed_track->state & UPH_TRACK_MUTED);
	if (data->unmuted)
		project->soloed_track->state &= (Uph_TrackState)~UPH_TRACK_MUTED;
	return true;
}

bool uph__action_track_solo_undo(void* userdata)
{
	Uph_ActionTrackSolo* data = userdata;
	if (data->unmuted)
	{
		Uph_Track* track = uph_action_track_resolve(data->new_solo);
		if (track)
			track->state |= UPH_TRACK_MUTED;
	}
	uph_state.project.soloed_track = uph_action_track_resolve(data->old_solo);
	return true;
}

bool uph__action_track_solo_redo(void* userdata)
{
	Uph_ActionTrackSolo* data = userdata;
	uph_state.project.soloed_track = uph_action_track_resolve(data->new_solo);
	if (data->unmuted && uph_state.project.soloed_track)
		uph_state.project.soloed_track->state &= (Uph_TrackState)~UPH_TRACK_MUTED;
	return true;
}

#pragma endregion

#pragma region Track Volume / Pan
static bool uph_action_track_value_set(Uph_ActionTrackValue* data, float value)
{
	float* target = uph_action_track_value_ptr(data->track, data->kind);
	if (!target)
		return false;

	*target = value;
	return true;
}

bool uph__action_track_value_execute(void* userdata)
{
	Uph_ActionTrackValue* data = userdata;
	return uph_action_track_value_set(data, data->new_value);
}

bool uph__action_track_value_undo(void* userdata)
{
	Uph_ActionTrackValue* data = userdata;
	return uph_action_track_value_set(data, data->old_value);
}

void uph_action_track_value_commit(void)
{
	Uph_ActionTrackValueEdit *edit = &uph__action_track_value_edit;
	if (!edit->active)
		return;

	edit->active = false;
	Uph_Track *track = uph_action_track_resolve(edit->track);
	if (!track)
		return;

	Uph_ActionTrackValue data = {
		.track = edit->track,
		.kind = edit->kind,
		.old_value = edit->old_value,
		.new_value = edit->kind == UPH_ACTION_TRACK_VALUE_PAN ? track->pan : track->volume
	};

	if (data.old_value != data.new_value)
		naui_action_execute_stack(edit->kind == UPH_ACTION_TRACK_VALUE_PAN ? UPH_ACTION_TRACK_PAN : UPH_ACTION_TRACK_VOLUME, data);
}

void uph_action_track_value_begin(Uph_ActionTrackRef ref, Uph_ActionTrackValueKind kind, float before)
{
	Uph_ActionTrackValueEdit *edit = &uph__action_track_value_edit;
	if (edit->active && (edit->kind != kind || !uph_action_track_ref_equal(edit->track, ref)))
		uph_action_track_value_commit();

	if (!edit->active)
	{
		edit->track = ref;
		edit->kind = kind;
		edit->old_value = before;
		edit->active = true;
	}
}

#pragma endregion

#pragma region Automation Track Create
bool uph__action_track_automation_create_execute(void* userdata)
{
	Uph_ActionTrackAutomationCreate* data = userdata;
	Uph_Track* parent = uph_action_track_resolve(data->parent);
	if (!parent)
		return false;

	Uph_PluginParam* param = NULL;
	if (data->target == UPH_AUTOMATION_TARGET_PLUGIN_PARAM)
	{
		param = uph_resources_find_param(parent, data->effect_index, data->param_id);
		if (!param)
			return false;
	}
	else if (uph_resources_track_has_automation_target(parent, data->target))
	{
		return false;
	}

	const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();
	uph_resources_add_automation_track(parent, data->name, data->target, param, uph_resources_random_track_color_index());
	data->index = (uint32_t)naui_list_len(parent->subtracks) - 1;
	data->resource_exists = true;
	uph_action_tracks_changed(before, uph_action_track_ref_child(data->parent, data->index), 1);
	return true;
}

bool uph__action_track_automation_create_undo(void* userdata)
{
	Uph_ActionTrackAutomationCreate* data = userdata;
	if (!data->resource_exists)
		return false;

	const Uph_ActionTrackRef ref = uph_action_track_ref_child(data->parent, data->index);
	Uph_Track* track = uph_action_track_resolve(ref);
	if (!track)
		return false;

	const Uph_ActionTrackPointers before = uph_action_track_pointers_capture();
	uph_resources_remove_track(track);
	data->resource_exists = false;
	uph_action_tracks_changed(before, ref, -1);
	return true;
}

#pragma endregion

