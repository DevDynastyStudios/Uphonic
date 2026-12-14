#define UPH_IO_FOLDER_PROJECT "project"
#define UPH_IO_FOLDER_AUTOMATION "automation"
#define UPH_IO_FOLDER_TRACKS "tracks"
#define UPH_IO_FOLDER_SUBTRACKS "subtracks"
#define UPH_IO_FILE_SAMPLES "samples.json"
#define UPH_IO_FILE_PATTERNS "patterns.json"
#define UPH_IO_FILE_AUTOMATION "automation.json"
#define UPH_IO_FILE_TRACKS "tracks.json"
#define UPH_IO_FILE_TRACK_BLOCK "blocks.json"
#define UPH_IO_FILE_INSTRUMENT "instrument.json"
#define UPH_IO_FILE_META "metadata.json"
#define UPH_IO_FILE_EFFECTS "effects.json"
#define UPH_IO_FILE_INSTRUMENT_STATE "instrument.state"
#define UPH_IO_FILE_EFFECT_STATE_FORMAT "effect_%04zu.state"

#define UPH_IO_FORMAT_VERSION 1

static bool uph_io_save_settings(const Uph_Project* project, const Naui_Path save_path);
static bool uph_io_save_patterns(const Uph_Project* project, const Naui_Path save_path);
static bool uph_io_save_samples(const Uph_Project* project, const Naui_Path save_path);
static bool uph_io_save_automation(const Uph_Project* project, const Naui_Path save_path);
static bool uph_io_save_tracks(const Uph_Project* project, const Naui_Path save_path);
static bool uph_io_save_track_list(Naui_List(Uph_Track) tracks, const Naui_Path list_dir, const Uph_Track* parent, const Uph_Track* soloed);
static bool uph_io_save_track(const Uph_Track* track, const Naui_Path track_dir, const Uph_Track* parent, const Uph_Track* soloed);
static bool uph_io_save_track_meta(const Uph_Track* track, const Naui_Path track_dir, const Uph_Track* parent, const Uph_Track* soloed);
static bool uph_io_save_track_blocks(const Uph_Track* track, const Naui_Path track_dir);
static void uph_io_save_track_automation(Naui_Json* json, Naui_JsonValue* object, const Uph_Track* track, const Uph_Track* parent);
static bool uph_io_save_track_plugins(const Uph_Track* track, const Naui_Path track_dir);
static void uph_io_save_plugin(Naui_Json* json, Naui_JsonValue* object, const Uph_Plugin* plugin, const Naui_Path state_dir, const char* state_name);
static void uph_io_save_editor_settings_general(Naui_Json* json, Naui_JsonValue* object, const Uph_GeneralSettings* general);
static void uph_io_save_editor_settings_audio(Naui_Json* json, Naui_JsonValue* object, const Uph_AudioSettings* audio);
static void uph_io_save_editor_settings_midi(Naui_Json* json, Naui_JsonValue* object, const Uph_MIDISettings* midi);
static void uph_io_save_editor_settings_ui(Naui_Json* json, Naui_JsonValue* object, const Uph_UISettings* ui);
static void uph_io_save_editor_settings_plugin(Naui_Json* json, Naui_JsonValue* object, const Uph_PluginSettings* plugin);
static void uph_io_save_editor_settings_browser(Naui_Json* json, Naui_JsonValue* object, const Uph_BrowserSettings* browser);
static void uph_io_save_editor_settings_keybinds(Naui_Json* json, Naui_JsonValue* object);
static bool uph_io_load_settings(Uph_Project* project, const Naui_Path load_path);
static bool uph_io_load_patterns(Uph_Project* project, const Naui_Path load_path);
static bool uph_io_load_samples(Uph_Project* project, const Naui_Path load_path);
static bool uph_io_load_automation(Uph_Project* project, const Naui_Path load_path);
static bool uph_io_load_tracks(Uph_Project* project, const Naui_Path load_path);
static bool uph_io_load_track_list(Naui_List(Uph_Track)* tracks, const Naui_Path list_dir, const Uph_Project* project, bool* complete, Uph_Track* parent, Uph_ActionTrackRef list_ref, Uph_ActionTrackRef* soloed);
static bool uph_io_load_track(Uph_Track* track, const Naui_Path load_dir, const Uph_Project* project, bool* complete, Uph_Track* parent, Uph_ActionTrackRef track_ref, Uph_ActionTrackRef* soloed);
static bool uph_io_load_track_meta(Uph_Track* track, const Naui_Path load_dir, Uph_Track* parent, bool* complete, bool* soloed);
static bool uph_io_load_track_blocks(Uph_Track* track, const Naui_Path load_dir, const Uph_Project* project, bool* complete);
static bool uph_io_load_track_plugins(Uph_Track* track, const Naui_Path load_dir, bool* complete);
static void uph_io_load_track_automation(Uph_Track* track, const Naui_JsonValue* object, Uph_Track* parent, bool* complete);
static void uph_io_load_editor_settings_general(Uph_GeneralSettings* general, const Naui_JsonValue* object);
static void uph_io_load_editor_settings_audio(Uph_AudioSettings* audio, const Naui_JsonValue* object);
static void uph_io_load_editor_settings_midi(Uph_MIDISettings* midi, const Naui_JsonValue* object);
static void uph_io_load_editor_settings_ui(Uph_UISettings* ui, const Naui_JsonValue* object);
static void uph_io_load_editor_settings_plugin(Uph_PluginSettings* plugin, const Naui_JsonValue* object);
static void uph_io_load_editor_settings_browser(Uph_BrowserSettings* browser, const Naui_JsonValue* object);
static void uph_io_load_editor_settings_keybinds(const Naui_JsonValue* object);

#pragma region Helper Functions

static double uph_io_float_json(const float value)
{
	char text[32];
	snprintf(text, sizeof(text), "%.7g", (double)value);
	return strtod(text, NULL);
}

static void uph_io_read_bool(const Naui_JsonValue* object, const char* key, bool* value)
{
	*value = naui_json_get_bool(naui_json_object_get(object, key), *value);
}

static void uph_io_read_uint8(const Naui_JsonValue* object, const char* key, uint8_t* value)
{
	const double number = naui_json_get_number(naui_json_object_get(object, key), (double)*value);
	*value = number < 0.0 ? 0 : (number > (double)UINT8_MAX ? UINT8_MAX : (uint8_t)number);
}

static void uph_io_read_float(const Naui_JsonValue* object, const char* key, float* value)
{
	*value = (float)naui_json_get_number(naui_json_object_get(object, key), *value);
}

static void uph_io_read_int32(const Naui_JsonValue* object, const char* key, int32_t* value)
{
	*value = naui_json_get_int(naui_json_object_get(object, key), *value);
}

static void uph_io_read_uint32(const Naui_JsonValue* object, const char* key, uint32_t* value)
{
	const double number = naui_json_get_number(naui_json_object_get(object, key), (double)*value);
	*value = number < 0.0 ? 0 : (number > (double)UINT32_MAX ? UINT32_MAX : (uint32_t)number);
}

static void uph_io_read_string(const Naui_JsonValue* object, const char* key, Naui_String* value)
{
	const char* text = naui_json_get_string(naui_json_object_get(object, key), NULL);
	if (text)
		*value = naui_string_from_cstr(text);
}

static void uph_io_read_vec2(const Naui_JsonValue* object, const char* key, Naui_Vec2* value)
{
	const Naui_JsonValue* array = naui_json_object_get(object, key);
	if (!array || array->type != NAUI_JSON_ARRAY)
		return;

	value->x = (float)naui_json_get_number(naui_json_array_get(array, 0), value->x);
	value->y = (float)naui_json_get_number(naui_json_array_get(array, 1), value->y);
}

static const char* uph_io_resource_type_name(const Uph_ResourceType type)
{
	switch (type)
	{
		case UPH_RESOURCE_SAMPLE: return "sample";
		case UPH_RESOURCE_PATTERN: return "pattern";
		case UPH_RESOURCE_AUTOMATION: return "automation";
		case UPH_RESOURCE_GROUP: return "group";
		case UPH_RESOURCE_MASTER: return "master";
		default: return "none";
	}
}

static Uph_ResourceType uph_io_resource_type_from_name(const char* name)
{
	if (strcmp(name, "sample") == 0)
		return UPH_RESOURCE_SAMPLE;
	if (strcmp(name, "pattern") == 0)
		return UPH_RESOURCE_PATTERN;
	if (strcmp(name, "automation") == 0)
		return UPH_RESOURCE_AUTOMATION;
	if (strcmp(name, "group") == 0)
		return UPH_RESOURCE_GROUP;
	if (strcmp(name, "master") == 0)
		return UPH_RESOURCE_MASTER;

	return UPH_RESOURCE_NONE;
}

static void uph_io_remove_stale_track_folders(const Naui_Path list_dir, const size_t track_count)
{
	Naui_List(Naui_DirEntry) entries = naui_directory_filter(list_dir, NULL, NULL);
	for (size_t i = 0; i < (size_t)naui_list_len(entries); i++)
	{
		if (!entries[i].is_directory)
			continue;

		const Naui_StringView name = naui_file_filename(&entries[i].path);
		size_t index = 0;
		int consumed = 0;
		if (sscanf(name.data, "track_%zu%n", &index, &consumed) == 1 && name.data[consumed] == '\0' && index >= track_count)
			naui_directory_remove_all(entries[i].path);
	}

	naui_directory_filter_free(entries);
}

static bool uph_io_is_safe_file_name(const char* name)
{
	return name && name[0] && !strpbrk(name, "/\\") && strcmp(name, "..") != 0;
}

static void uph_io_remove_stale_effect_states(const Naui_Path track_dir, const size_t effect_count)
{
	Naui_List(Naui_DirEntry) entries = naui_directory_filter(track_dir, NULL, NAUI_EXTENSIONS(".state"));
	for (size_t i = 0; i < (size_t)naui_list_len(entries); i++)
	{
		if (entries[i].is_directory)
			continue;

		const Naui_StringView name = naui_file_filename(&entries[i].path);
		size_t index = 0;
		int consumed = 0;
		if (sscanf(name.data, "effect_%zu.state%n", &index, &consumed) == 1 && name.data[consumed] == '\0' && index >= effect_count)
			naui_file_delete(entries[i].path);
	}

	naui_directory_filter_free(entries);
}

#pragma endregion
#pragma region Project Saving
static bool uph_io_save_project(const Uph_Project* project, const Naui_Path save_path)
{
	const Naui_Path normal_path = naui_path_normalize(save_path);
	if (!naui_path_exists(normal_path))
		naui_directory_create(normal_path);

	const Naui_Path patterns_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_PATTERNS));
	const Naui_Path samples_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_SAMPLES));
	const Naui_Path automation_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_AUTOMATION));
	const Naui_Path tracks_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_TRACKS));
	naui_directory_create(patterns_dir);
	naui_directory_create(samples_dir);
	naui_directory_create(automation_dir);
	naui_directory_create(tracks_dir);

	bool saved = true;
	saved &= uph_io_save_settings(project, normal_path);
	saved &= uph_io_save_patterns(project, patterns_dir);
	saved &= uph_io_save_samples(project, samples_dir);
	saved &= uph_io_save_automation(project, automation_dir);
	saved &= uph_io_save_tracks(project, tracks_dir);

	if (saved)
		naui_log(NAUI_LOG_INFO, "Saved Project (\"%s\")", normal_path.data);

	return saved;
}

static bool uph_io_save_settings(const Uph_Project* project, const Naui_Path save_path)
{
	if(naui_path_exists(save_path) && !naui_path_is_directory(save_path))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to save. Destination is not a directory (%s)", save_path.data);
		return false;
	}

	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_object(&json);

	Uph_Version version = project->project_version; 
	Naui_JsonValue* version_obj = naui_json_set_array(&json, root, "version");
	naui_json_push_int(&json, version_obj, version.major);
	naui_json_push_int(&json, version_obj, version.minor);
	naui_json_push_int(&json, version_obj, version.patch);
	
	naui_json_set_int(&json, root, "time_created", project->time_created);
	naui_json_set_int(&json, root, "last_accessed", project->last_accessed);
	naui_json_set_int(&json, root, "last_modified", project->last_modified);

	naui_json_set_string(&json, root, "projectName", project->title.data);
	naui_json_set_string(&json, root, "export_name", project->export_name.data);
	naui_json_set_number(&json, root, "bpm", project->bpm);
	naui_json_set_bool(&json, root, "loop_enabled", uph_state.project.loop_enabled);
	naui_json_set_number(&json, root, "loop_start", uph_state.project.loop_region.start);
	naui_json_set_number(&json, root, "loop_end", uph_state.project.loop_region.end);

	Naui_JsonValue* time_sig_obj = naui_json_set_array(&json, root, "time_sig");
	naui_json_push_int(&json, time_sig_obj, project->time_signature.numerator);
	naui_json_push_int(&json, time_sig_obj, project->time_signature.denominator);

	bool written = naui_json_write_file(root, naui_path_join(save_path, NAUI_PATH(UPH_IO_FILE_PROJECT)), true);
	naui_json_free(&json);
	if (!written)
		naui_log(NAUI_LOG_ERROR, "Failed to save project: %s", save_path.data);

	return written;
}

static void uph_io_remove_stale_pattern_files(const Naui_Path patterns_dir, const size_t pattern_count)
{
	Naui_List(Naui_DirEntry) entries = naui_directory_filter(patterns_dir, NULL, NAUI_EXTENSIONS(".mid"));
	for (size_t i = 0; i < (size_t)naui_list_len(entries); i++)
	{
		if (entries[i].is_directory)
			continue;

		const Naui_StringView name = naui_file_filename(&entries[i].path);
		size_t index = 0;
		int consumed = 0;
		if (sscanf(name.data, "pattern_%zu.mid%n", &index, &consumed) == 1 && name.data[consumed] == '\0' && index >= pattern_count)
			naui_file_delete(entries[i].path);
	}

	naui_directory_filter_free(entries);
}

static bool uph_io_save_patterns(const Uph_Project* project, const Naui_Path save_path)
{
	if(naui_path_exists(save_path) && !naui_path_is_directory(save_path))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to save. Destination is not a directory (%s)", save_path.data);
		return false;
	}

	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_array(&json);

	size_t pattern_count = naui_list_len(project->midi_patterns);
	for (size_t i = 0; i < pattern_count; i++)
	{
		const Uph_MidiPattern* pattern = &project->midi_patterns[i];
		char filename[64];
		snprintf(filename, sizeof(filename), "pattern_%04zu.mid", i);
		Naui_Path midi_path = naui_path_join(save_path, naui_path_from_cstr(filename));
		cmidi_file_t* midi_file = uph_midi_convert_to_midi(pattern);

		if (!midi_file)
		{
			naui_log(NAUI_LOG_ERROR, "Failed to convert pattern %zu to MIDI format", i);
		}
		else
		{
			if (!cmidi_file_save(midi_file, midi_path.data))
				naui_log(NAUI_LOG_ERROR, "Failed to save MIDI file %s", midi_path.data);

			cmidi_file_free(midi_file);
		}

		Naui_JsonValue* pattern_obj = naui_json_push_object(&json, root);
		naui_json_set_string(&json, pattern_obj, "name", pattern->name.data);
		naui_json_set_string(&json, pattern_obj, "midi_file", filename);
		if (uph_loop_region_valid(&pattern->loop_region))
		{
			naui_json_set_number(&json, pattern_obj, "loop_start", pattern->loop_region.start);
			naui_json_set_number(&json, pattern_obj, "loop_end", pattern->loop_region.end);
		}
	}
		
	bool written = naui_json_write_file(root, naui_path_join(save_path, NAUI_PATH(UPH_IO_FILE_PATTERNS)), true);
	if (!written)
		naui_log(NAUI_LOG_ERROR, "Failed to save patterns JSON metadata: %s", save_path.data);

	uph_io_remove_stale_pattern_files(save_path, pattern_count);
	return written;
}

static bool uph_io_save_samples(const Uph_Project* project, const Naui_Path save_path)
{
	if(naui_path_exists(save_path) && !naui_path_is_directory(save_path))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to save. Destination is not a directory (%s)", save_path.data);
		return false;
	}

	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_array(&json);

	const size_t sample_count = naui_list_len(project->samples);
	const size_t data_count = naui_list_len(project->sample_data);
	for(size_t i = 0; i < sample_count; i++)
	{
		const Uph_Sample* sample = &project->samples[i];
		if (sample->data_index >= data_count)
		{
			naui_log(NAUI_LOG_ERROR, "Sample '%s' has no audio data, skipping it",sample->name.data);
			continue;
		}

		const Uph_SampleData* sample_data = &project->sample_data[sample->data_index];
		Naui_JsonValue* sample_obj = naui_json_push_object(&json, root);
		naui_json_set_string(&json, sample_obj, "name", sample->name.data);
		naui_json_set_string(&json, sample_obj, "path", sample_data->file_path.data);
		naui_json_set_number(&json, sample_obj, "time_scale", sample->time_scale);
		naui_json_set_number(&json, sample_obj, "pitch", sample->pitch);
		naui_json_set_number(&json, sample_obj, "mode", sample->mode);
		naui_json_set_bool(&json, sample_obj, "follow_tempo", sample->follow_tempo);
		naui_json_set_number(&json, sample_obj, "tempo_bpm", sample->tempo_bpm);
		naui_json_set_bool(&json, sample_obj, "normalized", sample->normalized);
		naui_json_set_bool(&json, sample_obj, "reversed", sample->reversed);
		naui_json_set_number(&json, sample_obj, "gain", sample->gain);
		if (uph_loop_region_valid(&sample->loop_region))
		{
			naui_json_set_number(&json, sample_obj, "loop_start", sample->loop_region.start);
			naui_json_set_number(&json, sample_obj, "loop_end", sample->loop_region.end);
		}
	}

	bool written = naui_json_write_file(root, naui_path_join(save_path, NAUI_PATH(UPH_IO_FILE_SAMPLES)), true); 
	naui_json_free(&json);
	if (!written)
		naui_log(NAUI_LOG_ERROR, "Failed to save samples: %s", save_path.data);

	return written;
}

static bool uph_io_save_automation(const Uph_Project* project, const Naui_Path save_path)
{
	if(naui_path_exists(save_path) && !naui_path_is_directory(save_path))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to save. Destination is not a directory (%s)", save_path.data);
		return false;
	}

	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_array(&json);
	for (size_t i = 0; i < (size_t)naui_list_len(project->automations); i++)
	{
		const Uph_Automation* automation = &project->automations[i];
		Naui_JsonValue* entry = naui_json_push_object(&json, root);
		naui_json_set_string(&json, entry, "name", automation->name.data);
		if (automation->display != UPH_AUTOMATION_DISPLAY_NORMALIZED)
			naui_json_set_number(&json, entry, "display", (double)automation->display);

		Naui_JsonValue* points = naui_json_set_array(&json, entry, "points");
		for (size_t p = 0; p < (size_t)naui_list_len(automation->points); p++)
		{
			Naui_JsonValue* point = naui_json_push_object(&json, points);
			naui_json_set_number(&json, point, "beat", automation->points[p].beat);
			naui_json_set_number(&json, point, "value", uph_io_float_json(automation->points[p].value));
			if (automation->points[p].curve != UPH_AUTOMATION_CURVE_SINGLE)
				naui_json_set_number(&json, point, "curve", (double)automation->points[p].curve);

			if (automation->points[p].tension != 0.0f)
				naui_json_set_number(&json, point, "tension", uph_io_float_json(automation->points[p].tension));
		}
	}

	bool written = naui_json_write_file(root, naui_path_join(save_path, NAUI_PATH(UPH_IO_FILE_AUTOMATION)), true);
	naui_json_free(&json);
	if (!written)
		naui_log(NAUI_LOG_ERROR, "Failed to save automation: %s", save_path.data);

	return written;
}
#pragma endregion

#pragma region Track Saving
static bool uph_io_save_tracks(const Uph_Project* project, const Naui_Path save_path)
{
	if(naui_path_exists(save_path) && !naui_path_is_directory(save_path))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to save. Destination is not a directory (%s)", save_path.data);
		return false;
	}

	return uph_io_save_track_list(project->tracks, save_path, NULL, project->soloed_track);
}

static bool uph_io_save_track_list(Naui_List(Uph_Track) tracks, const Naui_Path list_dir, const Uph_Track* parent, const Uph_Track* soloed)
{
	if (!naui_path_exists(list_dir) && !naui_directories_create(list_dir))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to create track folder: %s", list_dir.data);
		return false;
	}

	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_object(&json);
	naui_json_set_int(&json, root, "version", UPH_IO_FORMAT_VERSION);
	Naui_JsonValue* order = naui_json_set_array(&json, root, "tracks");

	bool saved = true;
	const size_t count = naui_list_len(tracks);
	for (size_t i = 0; i < count; i++)
	{
		char folder[32];
		snprintf(folder, sizeof(folder), "track_%04zu", i);
		naui_json_push_string(&json, order, folder);
		saved &= uph_io_save_track(&tracks[i], naui_path_join(list_dir, naui_path_from_cstr(folder)), parent, soloed);
	}

	saved &= naui_json_write_file(root, naui_path_join(list_dir, NAUI_PATH(UPH_IO_FILE_TRACKS)), true);
	naui_json_free(&json);
	uph_io_remove_stale_track_folders(list_dir, count);
	return saved;
}

static bool uph_io_save_track(const Uph_Track* track, const Naui_Path track_dir, const Uph_Track* parent, const Uph_Track* soloed)
{
	if (!naui_path_exists(track_dir) && !naui_directories_create(track_dir))
	{
		naui_log(NAUI_LOG_ERROR, "Failed to create track folder: %s", track_dir.data);
		return false;
	}

	bool saved = true;
	saved &= uph_io_save_track_meta(track, track_dir, parent, soloed);
	saved &= uph_io_save_track_blocks(track, track_dir);
	saved &= uph_io_save_track_plugins(track, track_dir);

	const Naui_Path subtracks_dir = naui_path_join(track_dir, NAUI_PATH(UPH_IO_FOLDER_SUBTRACKS));
	if (naui_list_len(track->subtracks) > 0)
		saved &= uph_io_save_track_list(track->subtracks, subtracks_dir, track, soloed);
	else if (naui_path_exists(subtracks_dir))
		naui_directory_remove_all(subtracks_dir);

	return saved;
}

static bool uph_io_save_track_meta(const Uph_Track* track, const Naui_Path track_dir, const Uph_Track* parent, const Uph_Track* soloed)
{
	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_object(&json);

	//char color[10];
	//uph_io_color_to_hex(track->color, color);

	naui_json_set_string(&json, root, "name", track->name.data);
	naui_json_set_int(&json, root, "color_index", track->color_index);
	naui_json_set_string(&json, root, "type", uph_io_resource_type_name(track->type));
	naui_json_set_number(&json, root, "volume", uph_io_float_json(track->volume));
	naui_json_set_number(&json, root, "pan", uph_io_float_json(track->pan));
	naui_json_set_bool(&json, root, "muted", (track->state & UPH_TRACK_MUTED) != 0);
	naui_json_set_bool(&json, root, "soloed", track == soloed);

	if (track->type == UPH_RESOURCE_AUTOMATION)
		uph_io_save_track_automation(&json, naui_json_set_object(&json, root, "automation"), track, parent);

	bool written = naui_json_write_file(root, naui_path_join(track_dir, NAUI_PATH(UPH_IO_FILE_META)), true);
	naui_json_free(&json);
	if (!written)
		naui_log(NAUI_LOG_ERROR, "Failed to save track metadata: %s", track_dir.data);

	return written;
}

static bool uph_io_block_offset_in_seconds(Uph_ResourceType type, size_t resource_index, const Uph_Project* project)
{
	return type == UPH_RESOURCE_SAMPLE && resource_index < (size_t)naui_list_len(project->samples) && !project->samples[resource_index].follow_tempo;
}

static bool uph_io_save_track_blocks(const Uph_Track* track, const Naui_Path track_dir)
{
	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_array(&json);

	for (size_t i = 0; i < (size_t)naui_list_len(track->blocks); i++)
	{
		const Uph_TimelineBlock* block = &track->blocks[i];
		Naui_JsonValue* entry = naui_json_push_object(&json, root);
		naui_json_set_string(&json, entry, "type", uph_io_resource_type_name(block->type));
		naui_json_set_number(&json, entry, "resource_index", (double)block->resource_index);
		naui_json_set_number(&json, entry, "start_beat", block->start_beat);
		const bool offset_in_seconds = uph_io_block_offset_in_seconds(block->type, block->resource_index, &uph_state.project);
		naui_json_set_number(&json, entry, offset_in_seconds ? "start_offset_seconds" : "start_offset_beats", block->start_offset);
		naui_json_set_number(&json, entry, "length_beats", block->length_beats);
	}

	bool written = naui_json_write_file(root, naui_path_join(track_dir, NAUI_PATH(UPH_IO_FILE_TRACK_BLOCK)), true);
	naui_json_free(&json);
	if (!written)
		naui_log(NAUI_LOG_ERROR, "Failed to save track blocks: %s", track_dir.data);

	return written;
}

static const char* uph_io_automation_target_name(Uph_AutomationTarget target)
{
	switch (target)
	{
		case UPH_AUTOMATION_TARGET_TRACK_VOLUME: return "volume";
		case UPH_AUTOMATION_TARGET_TRACK_PAN: return "pan";
		case UPH_AUTOMATION_TARGET_TEMPO: return "tempo";
		default: return "param";
	}
}

static Uph_AutomationTarget uph_io_automation_target_from_name(const char* name)
{
	if (strcmp(name, "volume") == 0)
		return UPH_AUTOMATION_TARGET_TRACK_VOLUME;
	if (strcmp(name, "pan") == 0)
		return UPH_AUTOMATION_TARGET_TRACK_PAN;
	if (strcmp(name, "tempo") == 0)
		return UPH_AUTOMATION_TARGET_TEMPO;
	return UPH_AUTOMATION_TARGET_PLUGIN_PARAM;
}

static void uph_io_save_track_automation(Naui_Json* json, Naui_JsonValue* object, const Uph_Track* track, const Uph_Track* parent)
{
	naui_json_set_string(json, object, "target", uph_io_automation_target_name(track->automation_target));
	if (track->automation_target != UPH_AUTOMATION_TARGET_PLUGIN_PARAM)
		return;

	int32_t effect_index;
	if (parent && track->automation_pending_load)
	{
		if (!uph_resources_pending_owner_index(parent, track->automation_pending_load, &effect_index))
			return;

		naui_json_set_number(json, object, "param_id", (double)track->automation_pending_param_id);
		naui_json_set_int(json, object, "effect_index", effect_index);
		return;
	}

	if (!parent || !uph_resources_param_owner_index(parent, track->automation_param, &effect_index))
		return;

	naui_json_set_number(json, object, "param_id", (double)track->automation_param->id);
	naui_json_set_int(json, object, "effect_index", effect_index);	// -1 is the instrument
}

static bool uph_io_save_track_plugins(const Uph_Track* track, const Naui_Path track_dir)
{
	bool saved = true;
	const Naui_Path instrument_file = naui_path_join(track_dir, NAUI_PATH(UPH_IO_FILE_INSTRUMENT));
	if (track->instrument.file_path.data[0])
	{
		Naui_Json json = naui_json_result_create();
		Naui_JsonValue* root = naui_json_object(&json);
		uph_io_save_plugin(&json, root, &track->instrument, track_dir, UPH_IO_FILE_INSTRUMENT_STATE);
		saved &= naui_json_write_file(root, instrument_file, true);
		naui_json_free(&json);
	}
	else
	{
		const Naui_Path instrument_state = naui_path_join(track_dir, NAUI_PATH(UPH_IO_FILE_INSTRUMENT_STATE));
		if (naui_path_exists(instrument_file))
			naui_file_delete(instrument_file);

		if (naui_path_exists(instrument_state))
			naui_file_delete(instrument_state);
	}

	const size_t effect_count = (size_t)naui_list_len(track->effects);
	const Naui_Path effects_file = naui_path_join(track_dir, NAUI_PATH(UPH_IO_FILE_EFFECTS));
	if (effect_count > 0)
	{
		Naui_Json json = naui_json_result_create();
		Naui_JsonValue* root = naui_json_array(&json);
		for (size_t i = 0; i < effect_count; i++)
		{
			char state_name[32];
			snprintf(state_name, sizeof(state_name), UPH_IO_FILE_EFFECT_STATE_FORMAT, i);
			Naui_JsonValue* entry = naui_json_push_object(&json, root);
			naui_json_set_bool(&json, entry, "enabled", track->effects[i].enabled);
			uph_io_save_plugin(&json, entry, &track->effects[i].plugin, track_dir, state_name);
		}

		saved &= naui_json_write_file(root, effects_file, true);
		naui_json_free(&json);
	} else if (naui_path_exists(effects_file))
		naui_file_delete(effects_file);

	uph_io_remove_stale_effect_states(track_dir, effect_count);
	if (!saved)
		naui_log(NAUI_LOG_ERROR, "Failed to save track plugins: %s", track_dir.data);

	return saved;
}

static const char *const uph__io_plugin_format_names[UPH_PLUGIN_FORMAT_COUNT] = {
	[UPH_PLUGIN_CLAP] = "clap",
	[UPH_PLUGIN_VST3] = "vst3",
	[UPH_PLUGIN_VST2] = "vst2"
};

static void uph_io_save_plugin(Naui_Json* json, Naui_JsonValue* object, const Uph_Plugin* plugin, const Naui_Path state_dir, const char* state_name)
{
	naui_json_set_string(json, object, "path", naui_path_normalize(plugin->file_path).data);
	naui_json_set_string(json, object, "name", plugin->name.data);
	naui_json_set_string(json, object, "format", uph__io_plugin_format_names[plugin->format]);

	const Naui_Path state_file = naui_path_join(state_dir, naui_path_from_cstr(state_name));
	if ((plugin->loaded || uph_plugin_loading(plugin)) && uph_plugin_save_state(plugin, state_file))
	{
		naui_json_set_string(json, object, "state", state_name);
		return;
	}

	if (plugin->loaded)
		naui_log(NAUI_LOG_WARNING, "Couldn't get the state of plugin '%s', its settings won't be saved", plugin->name.data);

	if (naui_path_exists(state_file))
		naui_file_delete(state_file);
}

#pragma endregion

#pragma region Editor Saving

static bool uph_io_save_editor_settings(const Uph_State* state, const Naui_Path save_path)
{
	const Uph_Settings* settings = &state->settings;

	Naui_Json json = naui_json_result_create();
	Naui_JsonValue* root = naui_json_object(&json);
	naui_json_set_int(&json, root, "version", UPH_IO_FORMAT_VERSION);

	uph_io_save_editor_settings_general(&json, naui_json_set_object(&json, root, "general"), &settings->general);
	uph_io_save_editor_settings_audio(&json, naui_json_set_object(&json, root, "audio"), &settings->audio);
	uph_io_save_editor_settings_ui(&json, naui_json_set_object(&json, root, "ui"), &settings->ui);
	uph_io_save_editor_settings_midi(&json, naui_json_set_object(&json, root, "midi"), &settings->midi);
	uph_io_save_editor_settings_plugin(&json, naui_json_set_object(&json, root, "plugin"), &settings->plugin);
	uph_io_save_editor_settings_browser(&json, naui_json_set_object(&json, root, "browser"), &settings->browser);
	uph_io_save_editor_settings_keybinds(&json, naui_json_set_object(&json, root, "keybinds"));

	char temp_name[NAUI_PATH_MAX];
	snprintf(temp_name, sizeof(temp_name), "%s.tmp", save_path.data);
	const Naui_Path temp_path = naui_path_from_cstr(temp_name);

	bool written = naui_json_write_file(root, temp_path, true) && naui_file_rename(temp_path, save_path);
	if (!written)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to save settings: %s", save_path.data);
		naui_file_delete(temp_path);
	}

	naui_json_free(&json);
	return written;
}

static void uph_io_save_editor_settings_general(Naui_Json* json, Naui_JsonValue* object, const Uph_GeneralSettings* general)
{
	naui_json_set_string(json, object, "theme", general->theme.data);
	naui_json_set_string(json, object, "language_code", general->language_code.data);
	naui_json_set_string(json, object, "region_code", general->region_code.data);
	naui_json_set_string(json, object, "layout", general->layout.data);
	naui_json_set_string(json, object, "reopen_project", general->reopen_project.data);
	naui_json_set_number(json, object, "ui_scale", uph_io_float_json(general->ui_scale));
	naui_json_set_int(json, object, "autosave_timer", general->autosave_idle_timer);
	naui_json_set_int(json, object, "autosave_force_timer", general->autosave_force_timer);
	naui_json_set_int(json, object, "undo_history_limit", (int)general->undo_history_limit);
	naui_json_set_bool(json, object, "confirm_on_exit", general->confirm_on_exit);
	naui_json_set_bool(json, object, "confirm_on_delete", general->confirm_on_delete);
	naui_json_set_bool(json, object, "copy_resources", general->copy_resources);
	naui_json_set_bool(json, object, "animations", general->animations);
	naui_json_set_bool(json, object, "flash_hints", general->flash_hints);
}

static void uph_io_save_editor_settings_audio(Naui_Json* json, Naui_JsonValue* object, const Uph_AudioSettings* audio)
{
	naui_json_set_string(json, object, "output_device", audio->output_device.name.data);
	naui_json_set_string(json, object, "input_device", audio->input_device.name.data);
	naui_json_set_string(json, object, "driver", audio->driver == UPH_AUDIO_DRIVER_ASIO ? "asio" : "system");
	naui_json_set_string(json, object, "asio_device", audio->asio_device.data);
	naui_json_set_int(json, object, "sample_rate", (int)audio->sample_rate);
	naui_json_set_int(json, object, "buffer_size", (int)audio->buffer_size);
	naui_json_set_int(json, object, "channels", (int)audio->channels);
	naui_json_set_int(json, object, "input_channels", (int)audio->input_channels);
	naui_json_set_int(json, object, "input_channel", (int)audio->input_channel);
	naui_json_set_number(json, object, "monitor_volume_db", audio->monitor_volume_db);
	naui_json_set_bool(json, object, "exclusive_mode", audio->exclusive_mode);
	naui_json_set_bool(json, object, "auto_restart_on_device_change", audio->auto_restart_on_device_change);
	naui_json_set_bool(json, object, "underrun_protection", audio->underrun_protection);
}

static void uph_io_save_vec2(Naui_Json* json, Naui_JsonValue* object, const char* key, const Naui_Vec2 value)
{
	Naui_JsonValue* array = naui_json_set_array(json, object, key);
	naui_json_push_number(json, array, uph_io_float_json(value.x));
	naui_json_push_number(json, array, uph_io_float_json(value.y));
}

static void uph_io_save_editor_settings_ui(Naui_Json* json, Naui_JsonValue* object, const Uph_UISettings* ui)
{
	uph_io_save_vec2(json, object, "scroll_sensitivity", ui->scroll_sensitivity);
	uph_io_save_vec2(json, object, "zoom_sensitivity", ui->zoom_sensitivity);
	naui_json_set_int(json, object, "default_snap", (int)ui->default_snap);
	naui_json_set_number(json, object, "playhead_lock_position", uph_io_float_json(ui->playhead_lock_position));
	naui_json_set_bool(json, object, "follow_playhead", ui->follow_playhead);
	naui_json_set_bool(json, object, "show_tooltips", ui->show_tooltips);
}

static void uph_io_save_editor_settings_midi(Naui_Json* json, Naui_JsonValue* object, const Uph_MIDISettings* midi)
{
	naui_json_set_string(json, object, "input_device", midi->input_device.data);
	naui_json_set_string(json, object, "output_device", midi->output_device.data);
	naui_json_set_bool(json, object, "record_quantize", midi->record_quantize);
	naui_json_set_bool(json, object, "sustain_extends_notes", midi->sustain_extends_notes);
	naui_json_set_bool(json, object, "record_controller", midi->record_controller);
	naui_json_set_bool(json, object, "record_voice", midi->record_voice);
	naui_json_set_int(json, object, "record_quantize_grid", (int)midi->record_quantize_grid);
	naui_json_set_int(json, object, "count_in_bars", (int)midi->count_in_bars);
	naui_json_set_int(json, object, "grid_division", (int)midi->grid_division);
	naui_json_set_int(json, object, "default_velocity", midi->default_velocity);
	naui_json_set_int(json, object, "default_channel", midi->default_channel);
	naui_json_set_bool(json, object, "filter_by_channel", midi->filter_by_channel);
	naui_json_set_bool(json, object, "midi_thru_enabled", midi->midi_thru_enabled);
	naui_json_set_bool(json, object, "record_over_dub", midi->record_over_dub);
	naui_json_set_number(json, object, "voice_gate_db", midi->voice_gate_db);
	naui_json_set_int(json, object, "voice_latency_ms", midi->voice_latency_ms);
	naui_json_set_int(json, object, "voice_chord_type", midi->voice_chord_type);
	naui_json_set_bool(json, object, "voice_scale_snap", midi->voice_scale_snap);
	naui_json_set_bool(json, object, "voice_split_repeats", midi->voice_split_repeats);
	naui_json_set_bool(json, object, "voice_chord_enabled", midi->voice_chord_enabled);
	naui_json_set_bool(json, object, "voice_chord_top", midi->voice_chord_top);
	naui_json_set_int(json, object, "voice_mode", midi->voice_mode);
	naui_json_set_int(json, object, "voice_max_notes", midi->voice_max_notes);
}

static void uph_io_save_editor_settings_plugin(Naui_Json* json, Naui_JsonValue* object, const Uph_PluginSettings* plugin)
{
	Naui_JsonValue* paths = naui_json_set_array(json, object, "plugin_paths");
	for (size_t i = 0; i < (size_t)naui_list_len(plugin->plugin_paths); i++)
		naui_json_push_string(json, paths, plugin->plugin_paths[i].data);

	naui_json_set_bool(json, object, "sandbox_plugins", plugin->sandbox_plugins);
}

static void uph_io_save_editor_settings_browser(Naui_Json* json, Naui_JsonValue* object, const Uph_BrowserSettings* browser)
{
	Naui_JsonValue* folders = naui_json_set_array(json, object, "folders");
	for (size_t i = 0; i < (size_t)naui_list_len(browser->folders); i++)
		naui_json_push_string(json, folders, browser->folders[i].data);

	naui_json_set_number(json, object, "preview_volume", browser->preview_volume);
	naui_json_set_bool(json, object, "auto_preview", browser->auto_preview);
}

static void uph_io_save_editor_settings_keybinds(Naui_Json* json, Naui_JsonValue* object)
{
	uint32_t count = 0;
	const Uph_KeybindInfo* infos = uph_keybind_infos(&count);
	for (uint32_t i = 0; i < count; i++)
	{
		const Naui_String text = naui_keybind_to_string(*infos[i].chord);
		naui_json_set_string(json, object, infos[i].id, text.data);
	}
}

#pragma endregion

#pragma region Project Loading
static bool uph_io_load_project(Uph_Project* project, const Naui_Path load_path)
{
	const Naui_Path normal_path = naui_path_normalize(load_path);
	if (!naui_path_exists(normal_path))
	{
		naui_log(NAUI_LOG_ERROR, "No path exists: %s", normal_path.data);
		return false;
	}

	const Naui_Path patterns_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_PATTERNS));
	const Naui_Path samples_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_SAMPLES));
	const Naui_Path automation_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_AUTOMATION));
	const Naui_Path tracks_dir = naui_path_join(normal_path, NAUI_PATH(UPH_IO_FOLDER_TRACKS));
	naui_directory_create(patterns_dir);
	naui_directory_create(samples_dir);
	naui_directory_create(tracks_dir);

	bool loaded = true;
	loaded &= uph_io_load_settings(project, normal_path);
	loaded &= uph_io_load_patterns(project, patterns_dir);
	loaded &= uph_io_load_samples(project, samples_dir);
	loaded &= uph_io_load_automation(project, automation_dir);
	loaded &= uph_io_load_tracks(project, tracks_dir);

	if (loaded)
		naui_log(NAUI_LOG_INFO, "Loaded Project (\"%s\")", normal_path.data);

	return loaded;
}

static bool uph_io_load_settings(Uph_Project* project, const Naui_Path load_path)
{
	const Naui_Path project_file = naui_path_join(load_path, NAUI_PATH(UPH_IO_FILE_PROJECT));
	Naui_Json json = naui_json_parse_file(project_file);
	if (!json.root || json.root->type != NAUI_JSON_OBJECT)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to read %s", project_file.data);
		if (json.root)
			naui_json_free(&json);

		return false;
	}

	const Naui_JsonValue* root = json.root;
	const char* title = naui_json_get_string(naui_json_object_get(root, "projectName"), NULL);
	if (title && title[0])
		project->title = naui_string_from_cstr(title);

	project->export_name = naui_string_from_cstr(naui_json_get_string(naui_json_object_get(root, "export_name"), ""));

	const double bpm = naui_json_get_number(naui_json_object_get(root, "bpm"), project->bpm);
	project->bpm = bpm > 0.0 ? (float)bpm : 120.0f;

	const Naui_JsonValue* time_sig = naui_json_object_get(root, "time_sig");
	if (time_sig && time_sig->type == NAUI_JSON_ARRAY)
	{
		const int numerator = naui_json_get_int(naui_json_array_get(time_sig, 0), 0);
		const int denominator = naui_json_get_int(naui_json_array_get(time_sig, 1), 0);
		if (numerator > 0 && denominator > 0)
			project->time_signature = (Uph_TimeSignature){ .numerator = (uint32_t)numerator, .denominator = (uint32_t)denominator };
	}

	project->loop_enabled = naui_json_get_bool(naui_json_object_get(root, "loop_enabled"), false);
	project->loop_region.start = naui_json_get_number(naui_json_object_get(root, "loop_start"), 0.0);
	project->loop_region.end = naui_json_get_number(naui_json_object_get(root, "loop_end"), 0.0);

	const Naui_JsonValue* version = naui_json_object_get(root, "version");
	if (version && version->type == NAUI_JSON_ARRAY)
	{
		project->project_version = (Uph_Version){
			.major = (uint8_t)naui_json_get_int(naui_json_array_get(version, 0), 0),
			.minor = (uint8_t)naui_json_get_int(naui_json_array_get(version, 1), 0),
			.patch = (uint16_t)naui_json_get_int(naui_json_array_get(version, 2), 0)
		};
	}

	project->time_created = (uint64_t)naui_json_get_number(naui_json_object_get(root, "time_created"), (double)project->time_created);
	project->last_accessed = (uint64_t)naui_json_get_number(naui_json_object_get(root, "last_accessed"), (double)project->last_accessed);
	project->last_modified = (uint64_t)naui_json_get_number(naui_json_object_get(root, "last_modified"), (double)project->last_modified);
	naui_json_free(&json);
	return true;
}

static bool uph_io_load_patterns(Uph_Project* project, const Naui_Path load_path)
{
	const Naui_Path pattern_file = naui_path_join(load_path, NAUI_PATH(UPH_IO_FILE_PATTERNS));
	Naui_Json json = naui_json_parse_file(pattern_file);
	if (!json.root)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to parse %s", pattern_file.data);
		return false;
	}

	const Naui_JsonValue* root = json.root;
	if (root->type != NAUI_JSON_ARRAY)
	{
		naui_log(NAUI_LOG_ERROR, "%s is in an improper JSON format.", naui_file_filename(&pattern_file).data);
		naui_json_free(&json);
		return false;
	}

	NAUI_JSON_FOREACH(root, key, value)
	{
		Uph_MidiPattern pattern = { 0 };
		const Naui_JsonValue* jname = NULL;

		if (value && value->type == NAUI_JSON_OBJECT)
		{
			jname = naui_json_object_get(value, "name");
			const Naui_JsonValue* jfile = naui_json_object_get(value, "midi_file");
			if (jfile && jfile->type == NAUI_JSON_STRING)
			{
				Naui_Path midi_path = naui_path_join(load_path, naui_path_from_cstr(jfile->string.data));
				pattern = uph_midi_convert_to_pattern(midi_path);
			}
			else
				naui_log(NAUI_LOG_WARNING, "Found malformed file name in patterns, loading it as an empty pattern");
			pattern.loop_region.start = naui_json_get_number(naui_json_object_get(value, "loop_start"), 0.0);
			pattern.loop_region.end = naui_json_get_number(naui_json_object_get(value, "loop_end"), 0.0);
		}
		else
			naui_log(NAUI_LOG_WARNING, "Found malformed pattern entry, loading it as an empty pattern");

		pattern.name = naui_string_from_cstr(naui_json_get_string(jname, NAUI_TR("pattern.default.name")));
		naui_list_push(project->midi_patterns, pattern);
	}

	naui_json_free(&json);
	return true;
}

static bool uph_io_is_in_samples_folder(const Naui_Path path)
{
	const Naui_Path folder = naui_path_parent(path);
	const Naui_StringView folder_name = naui_file_filename(&folder);
	return folder_name.length == strlen(UPH_IO_FOLDER_SAMPLES) && strncmp(folder_name.data, UPH_IO_FOLDER_SAMPLES, folder_name.length) == 0;
}

// The names of the files samples.json defines inside the project's samples folder.
static Naui_List(Naui_String) uph_io_defined_sample_files(const Naui_Path samples_dir)
{
	Naui_List(Naui_String) names = NULL;
	Naui_Json json = naui_json_parse_file(naui_path_join(samples_dir, NAUI_PATH(UPH_IO_FILE_SAMPLES)));
	if (!json.root)
		return names;

	if (json.root->type == NAUI_JSON_ARRAY)
	{
		NAUI_JSON_FOREACH(json.root, key, value)
		{
			if (!value || value->type != NAUI_JSON_OBJECT)
				continue;

			const Naui_JsonValue* jpath = naui_json_object_get(value, "path");
			if (!jpath || jpath->type != NAUI_JSON_STRING)
				continue;

			const Naui_Path saved_path = naui_path_from_cstr(jpath->string.data);
			if (uph_io_is_in_samples_folder(saved_path))
				naui_list_push(names, naui_view_to_string(naui_file_filename(&saved_path)));
		}
	}

	naui_json_free(&json);
	return names;
}

// The names of the MIDI files patterns.json defines
static Naui_List(Naui_String) uph_io_defined_pattern_files(const Naui_Path patterns_dir)
{
	Naui_List(Naui_String) names = NULL;
	Naui_Json json = naui_json_parse_file(naui_path_join(patterns_dir, NAUI_PATH(UPH_IO_FILE_PATTERNS)));
	if (!json.root)
		return names;

	if (json.root->type == NAUI_JSON_ARRAY)
	{
		NAUI_JSON_FOREACH(json.root, key, value)
		{
			if (!value || value->type != NAUI_JSON_OBJECT)
				continue;

			const Naui_JsonValue* jfile = naui_json_object_get(value, "midi_file");
			if (!jfile || jfile->type != NAUI_JSON_STRING)
				continue;

			const Naui_Path saved_path = naui_path_from_cstr(jfile->string.data);
			naui_list_push(names, naui_view_to_string(naui_file_filename(&saved_path)));
		}
	}

	naui_json_free(&json);
	return names;
}

static Naui_Path uph_io_localize_sample_path(const Naui_Path saved_path, const Naui_Path samples_dir)
{
	if (!uph_io_is_in_samples_folder(saved_path))
		return saved_path;

	const Naui_StringView file_name = naui_file_filename(&saved_path);
	if (file_name.length == 0)
		return saved_path;

	const Naui_Path local_path = naui_path_join(samples_dir, naui_path_from_cstr(file_name.data));
	return naui_path_exists(local_path) && !naui_path_is_directory(local_path) ? local_path : saved_path;
}

static bool uph_io_load_samples(Uph_Project* project, const Naui_Path load_path)
{
	if(naui_path_exists(load_path) && !naui_path_is_directory(load_path))
		return true;

	const Naui_Path sample_file = naui_path_join(load_path, NAUI_PATH(UPH_IO_FILE_SAMPLES));
	Naui_Json json = naui_json_parse_file(sample_file);
	if(!json.root)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to parse %s", sample_file.data);
		return false;
	}

	const Naui_JsonValue* root = json.root;
	if(root->type != NAUI_JSON_ARRAY)
	{
		naui_log(NAUI_LOG_ERROR, "%s is in an improper JSON format.", naui_file_filename(&sample_file).data);
		naui_json_free(&json);
		return false;
	}

	size_t sample_counter = 0;
	naui_list_clear(project->samples);
	naui_list_clear(project->sample_data);
	NAUI_JSON_FOREACH(root, key, value)
	{
		if(!value || value->type != NAUI_JSON_OBJECT)
			continue;

		const Naui_JsonValue* jvalue_path = naui_json_object_get(value, "path");
		if(!jvalue_path || jvalue_path->type != NAUI_JSON_STRING)
		{
			naui_log(NAUI_LOG_WARNING, "Found malformed path in sample data, skipping...");
			continue;
		}

		Naui_Path sample_path = uph_io_localize_sample_path(naui_path_from_cstr(jvalue_path->string.data), load_path);
		if(!uph_resources_add_sample_from_file(sample_path))
		{
			naui_log(NAUI_LOG_ERROR, "Resource Engine failed to load sample: %s", sample_path.data);
			continue;
		}

		Uph_Sample* sample = &project->samples[sample_counter++];
		Naui_JsonValue* name = naui_json_object_get(value, "name");
		Naui_JsonValue* time_scale = naui_json_object_get(value, "time_scale");

		const char* file_name_cstr = naui_json_get_string(jvalue_path, NAUI_TR("samples.default.name"));
		sample->name = naui_string_from_cstr(naui_json_get_string(name, file_name_cstr));
		sample->time_scale = naui_json_get_number(time_scale, 0);
		sample->pitch = naui_json_get_int(naui_json_object_get(value, "pitch"), 0);
		const int mode = naui_json_get_int(naui_json_object_get(value, "mode"), UPH_SAMPLE_RESAMPLE);
		sample->mode = mode == UPH_SAMPLE_STRETCH ? UPH_SAMPLE_STRETCH : UPH_SAMPLE_RESAMPLE;
		sample->follow_tempo = naui_json_get_bool(naui_json_object_get(value, "follow_tempo"), false);
		const double tempo_bpm = naui_json_get_number(naui_json_object_get(value, "tempo_bpm"), project->bpm);
		sample->tempo_bpm = tempo_bpm > 0.0 ? (float)tempo_bpm : project->bpm;
		sample->normalized = naui_json_get_bool(naui_json_object_get(value, "normalized"), false);
		sample->reversed = naui_json_get_bool(naui_json_object_get(value, "reversed"), false);
		sample->gain = fmaxf(0.0f, (float)naui_json_get_number(naui_json_object_get(value, "gain"), 1.0));
		sample->loop_region.start = naui_json_get_number(naui_json_object_get(value, "loop_start"), 0.0);
		sample->loop_region.end = naui_json_get_number(naui_json_object_get(value, "loop_end"), 0.0);
	}

	naui_json_free(&json);
	return true;
}

static bool uph_io_load_automation(Uph_Project* project, const Naui_Path load_path)
{
	const Naui_Path automation_file = naui_path_join(load_path, NAUI_PATH(UPH_IO_FILE_AUTOMATION));
	if (!naui_path_exists(automation_file))
		return true;

	Naui_Json json = naui_json_parse_file(automation_file);
	if (!json.root || json.root->type != NAUI_JSON_ARRAY)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to read %s", automation_file.data);
		if (json.root)
			naui_json_free(&json);

		return false;
	}

	NAUI_JSON_FOREACH(json.root, key, value)
	{
		Uph_Automation automation = { 0 };
		const bool is_object = value && value->type == NAUI_JSON_OBJECT;
		automation.name = naui_string_from_cstr(naui_json_get_string(is_object ? naui_json_object_get(value, "name") : NULL, NAUI_TR("automation.default.name")));
		const double display = naui_json_get_number(is_object ? naui_json_object_get(value, "display") : NULL, 0.0);
		automation.display = (isfinite(display) && display >= 0.0 && display < (double)UPH_AUTOMATION_DISPLAY_COUNT) ? (Uph_AutomationDisplay)display : UPH_AUTOMATION_DISPLAY_NORMALIZED;
		const Naui_JsonValue* points = is_object ? naui_json_object_get(value, "points") : NULL;
		if (points && points->type == NAUI_JSON_ARRAY)
		{
			NAUI_JSON_FOREACH(points, point_key, point)
			{
				const double beat = naui_json_get_number(naui_json_object_get(point, "beat"), NAN);
				const double point_value = naui_json_get_number(naui_json_object_get(point, "value"), NAN);
				if (!isfinite(beat) || !isfinite(point_value))
					continue;

				const double curve = naui_json_get_number(naui_json_object_get(point, "curve"), 0.0);
				const double tension = naui_json_get_number(naui_json_object_get(point, "tension"), 0.0);
				naui_list_push(automation.points, ((Uph_AutomationPoint){
					.beat = beat,
					.value = (float)point_value,
					.tension = isfinite(tension) ? (float)NAUI_CLAMP(tension, -1.0, 1.0) : 0.0f,
					.curve = (isfinite(curve) && curve >= 0.0 && curve < (double)UPH_AUTOMATION_CURVE_COUNT) ? (Uph_AutomationCurve)curve : UPH_AUTOMATION_CURVE_SINGLE
				}));
			}
		}

		naui_list_push(project->automations, automation);
	}

	naui_json_free(&json);
	return true;
}

#pragma endregion

#pragma region Track Loading
static Naui_Path uph_io_resolve_plugin_path(const Naui_Path saved_path)
{
	if (saved_path.data[0] && naui_path_exists(saved_path) && !naui_path_is_directory(saved_path))
		return saved_path;

	const Naui_StringView wanted = naui_file_filename(&saved_path);
	Naui_Path found = { 0 };
	if (wanted.length == 0)
		return found;

	const Uph_PluginSettings* plugin_settings = &uph_state.settings.plugin;
	for (size_t i = 0; !found.data[0] && i < (size_t)naui_list_len(plugin_settings->plugin_paths); i++)
	{
		Naui_List(Naui_DirEntry) entries = naui_directory_filter_recursive(plugin_settings->plugin_paths[i], "*", NAUI_EXTENSIONS(".clap", ".vst3", UPH_VST2_EXTENSION));
		for (size_t j = 0; j < (size_t)naui_list_len(entries); j++)
		{
			if (strcmp(naui_file_filename(&entries[j].path).data, wanted.data) == 0)
			{
				found = entries[j].path;
				break;
			}
		}

		naui_directory_filter_free(entries);
	}

	return found;
}

static Uph_Plugin uph_io_load_plugin(const Naui_JsonValue* object, const Naui_Path load_dir, bool* complete)
{
	Uph_Plugin plugin = { 0 };
	if (!object || object->type != NAUI_JSON_OBJECT)
		return plugin;

	const Naui_Path saved_path = naui_path_from_cstr(naui_json_get_string(naui_json_object_get(object, "path"), ""));
	if (!saved_path.data[0])
		return plugin;

	const char* name = naui_json_get_string(naui_json_object_get(object, "name"), "");
	const char* format_name = naui_json_get_string(naui_json_object_get(object, "format"), "clap");
	Uph_PluginFormat format = UPH_PLUGIN_CLAP;
	for (Uph_PluginFormat f = 0; f < UPH_PLUGIN_FORMAT_COUNT; f++)
	{
		if (strcmp(format_name, uph__io_plugin_format_names[f]) == 0)
			format = f;
	}

	const Naui_Path path = uph_io_resolve_plugin_path(saved_path);
	if (path.data[0])
	{
		const char* state_name = naui_json_get_string(naui_json_object_get(object, "state"), NULL);
		const bool safe_state = state_name && uph_io_is_safe_file_name(state_name);
		const Naui_Path state_path = safe_state ? naui_path_join(load_dir, naui_path_from_cstr(state_name)) : (Naui_Path){ 0 };

		bool state_read = false;
		plugin = uph_plugin_load_with_state(path, state_path, &state_read);
		plugin.name = naui_string_from_cstr(name);

		if (state_name && !state_read)
		{
			naui_log(NAUI_LOG_WARNING, "Couldn't restore the settings of plugin '%s'", name);
			*complete = false;
		}

		if (uph_plugin_loading(&plugin))
			return plugin;
	}

	naui_log(NAUI_LOG_WARNING, "Plugin not found or failed to load: %s", saved_path.data);
	*complete = false;

	plugin = (Uph_Plugin){
		.file_path = saved_path,
		.name = naui_string_from_cstr(name),
		.format = format
	};
	return plugin;
}

static void uph_io_migrate_master_track(Naui_List(Uph_Track)* tracks, Uph_ActionTrackRef* soloed)
{
	bool has_master = false;
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(*tracks); i++)
	{
		if ((*tracks)[i].type != UPH_RESOURCE_MASTER)
			continue;

		if (i > 0)
		{
			const Uph_Track master = (*tracks)[i];
			naui_list_remove(*tracks, i);
			naui_list_insert(*tracks, master, 0);
			*soloed = uph_action_track_ref_after_move(*soloed, uph_action_track_ref_top(i), uph_action_track_ref_top(0));
		}
		has_master = true;
		break;
	}

	if (!has_master)
	{
		naui_list_insert(*tracks, uph_resources_make_master_track(), 0);
		*soloed = uph_action_track_ref_after_insert(*soloed, uph_action_track_ref_top(0));
	}

	for (int32_t i = (int32_t)naui_list_len(*tracks) - 1; i > 0; i--)
	{
		const Uph_Track lane = (*tracks)[i];
		if (lane.type != UPH_RESOURCE_AUTOMATION || lane.automation_target != UPH_AUTOMATION_TARGET_TEMPO)
			continue;

		naui_list_remove(*tracks, (uint32_t)i);
		*soloed = uph_action_track_ref_after_remove(*soloed, uph_action_track_ref_top((uint32_t)i));

		Uph_Track *master = &(*tracks)[0];
		if (uph_resources_track_has_automation_target(master, UPH_AUTOMATION_TARGET_TEMPO))
		{
			Naui_List(Uph_Track) duplicate = NULL;
			naui_list_push(duplicate, lane);
			uph_resources_clear_tracks_recursive(duplicate);
			continue;
		}

		naui_list_insert(master->subtracks, lane, 0);
	}
}

static bool uph_io_load_tracks(Uph_Project* project, const Naui_Path load_path)
{
	Naui_List(Uph_Track) tracks = NULL;
	bool complete = true;
	Uph_ActionTrackRef soloed = uph_action_track_ref_root();
	if (naui_path_exists(naui_path_join(load_path, NAUI_PATH(UPH_IO_FILE_TRACKS))))
	{
		if (!uph_io_load_track_list(&tracks, load_path, project, &complete, NULL, uph_action_track_ref_root(), &soloed))
		{
			uph_resources_clear_tracks_recursive(tracks);
			return false;
		}
	}
	else
		naui_log(NAUI_LOG_INFO, "No tracks saved in %s", load_path.data);

	uph_io_migrate_master_track(&tracks, &soloed);
	uph_resources_link_tracks(tracks);
	Naui_List(Uph_Track) previous = project->tracks;
	project->tracks = tracks;
	uph_resources_refresh_param_usage(project->tracks);
	project->soloed_track = NULL;
	Uph_Track* solo = uph_action_track_resolve_in(project->tracks, soloed);
	if (solo && solo->type != UPH_RESOURCE_AUTOMATION)
		project->soloed_track = solo;

	uph_resources_clear_tracks_recursive(previous);
	return complete;
}

static bool uph_io_load_track_list(Naui_List(Uph_Track)* tracks, const Naui_Path list_dir, const Uph_Project* project, bool* complete, Uph_Track* parent, Uph_ActionTrackRef list_ref, Uph_ActionTrackRef* soloed)
{
	const Naui_Path list_file = naui_path_join(list_dir, NAUI_PATH(UPH_IO_FILE_TRACKS));
	Naui_Json json = naui_json_parse_file(list_file);
	if (!json.root || json.root->type != NAUI_JSON_OBJECT)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to read %s", list_file.data);
		if (json.root)
			naui_json_free(&json);

		return false;
	}

	const Naui_JsonValue* order = naui_json_object_get(json.root, "tracks");
	if (!order || order->type != NAUI_JSON_ARRAY)
	{
		naui_log(NAUI_LOG_ERROR, "%s has no track list", list_file.data);
		naui_json_free(&json);
		return false;
	}

	NAUI_JSON_FOREACH(order, key, value)
	{
		const char* folder = naui_json_get_string(value, NULL);
		if (!folder || !folder[0] || strpbrk(folder, "/\\") || strcmp(folder, "..") == 0)
		{
			naui_log(NAUI_LOG_WARNING, "Skipping a track with a bad folder name in %s", list_file.data);
			*complete = false;
			continue;
		}

		Uph_Track track = { 0 };
		Uph_ActionTrackRef track_soloed = uph_action_track_ref_root();
		const Uph_ActionTrackRef track_ref = uph_action_track_ref_child(list_ref, (uint32_t)naui_list_len(*tracks));
		if (!uph_io_load_track(&track, naui_path_join(list_dir, naui_path_from_cstr(folder)), project, complete, parent, track_ref, &track_soloed))
		{
			naui_log(NAUI_LOG_WARNING, "Skipping track that can't be read: %s", folder);
			*complete = false;
			continue;
		}

		if (!uph_action_track_ref_valid(*soloed))
			*soloed = track_soloed;

		naui_list_push(*tracks, track);
	}

	naui_json_free(&json);
	return true;
}

static bool uph_io_load_track(Uph_Track* track, const Naui_Path load_dir, const Uph_Project* project, bool* complete, Uph_Track* parent, Uph_ActionTrackRef track_ref, Uph_ActionTrackRef* soloed)
{
	bool is_soloed = false;
	if (!uph_io_load_track_meta(track, load_dir, parent, complete, &is_soloed))
		return false;

	if (is_soloed)
		*soloed = track_ref;

	if (!uph_io_load_track_blocks(track, load_dir, project, complete))
		*complete = false;

	if (!uph_io_load_track_plugins(track, load_dir, complete))
		*complete = false;

	const Naui_Path subtracks_dir = naui_path_join(load_dir, NAUI_PATH(UPH_IO_FOLDER_SUBTRACKS));
	Uph_ActionTrackRef soloed_child = uph_action_track_ref_root();
	if (naui_path_exists(subtracks_dir) && !uph_io_load_track_list(&track->subtracks, subtracks_dir, project, complete, track, track_ref, &soloed_child))
		*complete = false;

	if (!uph_action_track_ref_valid(*soloed))
		*soloed = soloed_child;

	if (track->type == UPH_RESOURCE_NONE)
	{
		for (uint32_t i = 0; i < (uint32_t)naui_list_len(track->subtracks); i++)
		{
			if (track->subtracks[i].type != UPH_RESOURCE_AUTOMATION)
			{
				track->type = UPH_RESOURCE_GROUP;
				break;
			}
		}
	}

	return true;
}

static bool uph_io_load_track_meta(Uph_Track* track, const Naui_Path load_dir, Uph_Track* parent, bool* complete, bool* soloed)
{
	const Naui_Path meta_file = naui_path_join(load_dir, NAUI_PATH(UPH_IO_FILE_META));
	Naui_Json json = naui_json_parse_file(meta_file);
	if (!json.root || json.root->type != NAUI_JSON_OBJECT)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to read track metadata: %s", meta_file.data);
		if (json.root)
			naui_json_free(&json);

		return false;
	}

	const Naui_JsonValue* root = json.root;
	track->name = naui_string_from_cstr(naui_json_get_string(naui_json_object_get(root, "name"), NAUI_TR("song_timeline.track.title")));
	uph_io_read_int32(root, "color_index", &track->color_index);
	if (track->color_index < 0)	// Wait for colors to have a way to get size to loop index
		track->color_index = 0;

	track->type = uph_io_resource_type_from_name(naui_json_get_string(naui_json_object_get(root, "type"), "none"));

	float volume = 1.0f;
	float pan = 0.0f;
	uph_io_read_float(root, "volume", &volume);
	uph_io_read_float(root, "pan", &pan);
	track->volume = isfinite(volume) ? volume : 1.0f;
	track->pan = isfinite(pan) ? pan : 0.0f;

	bool muted = false;
	bool is_soloed = false;
	uph_io_read_bool(root, "muted", &muted);
	uph_io_read_bool(root, "soloed", &is_soloed);
	track->state = muted ? UPH_TRACK_MUTED : 0;
	if (soloed)
		*soloed = is_soloed;

	if (track->type == UPH_RESOURCE_AUTOMATION)
	{
		const Naui_JsonValue* automation = naui_json_object_get(root, "automation");
		if (automation)
			uph_io_load_track_automation(track, automation, parent, complete);
	}

	naui_json_free(&json);
	return true;
}

static bool uph_io_load_track_blocks(Uph_Track* track, const Naui_Path load_dir, const Uph_Project* project, bool* complete)
{
	const Naui_Path blocks_file = naui_path_join(load_dir, NAUI_PATH(UPH_IO_FILE_TRACK_BLOCK));
	if (!naui_path_exists(blocks_file))
		return true;

	Naui_Json json = naui_json_parse_file(blocks_file);
	if (!json.root || json.root->type != NAUI_JSON_ARRAY)
	{
		naui_log(NAUI_LOG_ERROR, "Failed to read %s", blocks_file.data);
		if (json.root)
			naui_json_free(&json);

		return false;
	}

	NAUI_JSON_FOREACH(json.root, key, value)
	{
		if (!value || value->type != NAUI_JSON_OBJECT)
		{
			*complete = false;
			continue;
		}

		const Uph_ResourceType type = uph_io_resource_type_from_name(naui_json_get_string(naui_json_object_get(value, "type"), "none"));
		const double index = naui_json_get_number(naui_json_object_get(value, "resource_index"), -1.0);
		const double start = naui_json_get_number(naui_json_object_get(value, "start_beat"), NAN);
		double offset = naui_json_get_number(naui_json_object_get(value, "start_offset_beats"), 0.0);
		const double length = naui_json_get_number(naui_json_object_get(value, "length_beats"), NAN);

		size_t resource_count = 0;
		if (type == UPH_RESOURCE_SAMPLE)
			resource_count = (size_t)naui_list_len(project->samples);
		else if (type == UPH_RESOURCE_PATTERN)
			resource_count = (size_t)naui_list_len(project->midi_patterns);
		else if (type == UPH_RESOURCE_AUTOMATION)
			resource_count = (size_t)naui_list_len(project->automations);

		if (type == UPH_RESOURCE_NONE || index < 0.0 || index >= (double)resource_count || !isfinite(start) || !isfinite(offset) || !isfinite(length) || length <= 0.0)
		{
			naui_log(NAUI_LOG_WARNING, "Dropping a block that can't be used from track '%s'", track->name.data);
			*complete = false;
			continue;
		}

		const Naui_JsonValue* offset_seconds = naui_json_object_get(value, "start_offset_seconds");
		if (offset_seconds)
			offset = naui_json_get_number(offset_seconds, 0.0);
		else if (uph_io_block_offset_in_seconds(type, (size_t)index, project))
			offset = offset * 60.0 / (double)project->bpm;

		naui_list_push(track->blocks, ((Uph_TimelineBlock){
			.start_beat = start,
			.start_offset = offset,
			.length_beats = length,
			.resource_index = (Uph_ResourceIndex)index,
			.type = type
		}));
	}

	naui_json_free(&json);
	return true;
}

static bool uph_io_load_track_plugins(Uph_Track* track, const Naui_Path load_dir, bool* complete)
{
	bool readable = true;
	const Naui_Path instrument_file = naui_path_join(load_dir, NAUI_PATH(UPH_IO_FILE_INSTRUMENT));
	if (naui_path_exists(instrument_file))
	{
		Naui_Json json = naui_json_parse_file(instrument_file);
		if (json.root)
		{
			track->instrument = uph_io_load_plugin(json.root, load_dir, complete);
			naui_json_free(&json);
		}
		else
		{
			naui_log(NAUI_LOG_ERROR, "Failed to read %s", instrument_file.data);
			readable = false;
		}
	}

	const Naui_Path effects_file = naui_path_join(load_dir, NAUI_PATH(UPH_IO_FILE_EFFECTS));
	if (naui_path_exists(effects_file))
	{
		Naui_Json json = naui_json_parse_file(effects_file);
		if (json.root && json.root->type == NAUI_JSON_ARRAY)
		{
			NAUI_JSON_FOREACH(json.root, key, value)
			{
				Uph_EffectPlugin effect = { .enabled = true };
				if (value && value->type == NAUI_JSON_OBJECT)
				{
					uph_io_read_bool(value, "enabled", &effect.enabled);
					effect.plugin = uph_io_load_plugin(value, load_dir, complete);
				}

				if (!effect.plugin.file_path.data[0])
				{
					naui_log(NAUI_LOG_WARNING, "Skipping an effect that has no plugin in %s", effects_file.data);
					*complete = false;
					continue;
				}

				naui_list_push(track->effects, effect);
			}
		}
		else
		{
			naui_log(NAUI_LOG_ERROR, "Failed to read %s", effects_file.data);
			readable = false;
		}

		if (json.root)
			naui_json_free(&json);
	}

	if (!readable)
		*complete = false;

	return readable;
}

static void uph_io_load_track_automation(Uph_Track* track, const Naui_JsonValue* object, Uph_Track* parent, bool* complete)
{
	track->automation_param = NULL;
	track->automation_pending_load = 0;
	track->automation_target = uph_io_automation_target_from_name(naui_json_get_string(naui_json_object_get(object, "target"), "param"));
	if (track->automation_target != UPH_AUTOMATION_TARGET_PLUGIN_PARAM)
		return;

	const Naui_JsonValue* id_value = naui_json_object_get(object, "param_id");
	if (!id_value)
		return;

	const double param_id = naui_json_get_number(id_value, 0.0);
	const int effect_index = naui_json_get_int(naui_json_object_get(object, "effect_index"), -1);
	if (parent && param_id >= 0.0)
	{
		const Uph_Plugin* owner = uph_resources_plugin_at(parent, effect_index < -1 ? -1 : effect_index);
		if (owner && uph_plugin_loading(owner))
		{
			track->automation_pending_load = uph_plugin_load_ticket(owner);
			track->automation_pending_param_id = (uint64_t)param_id;
			return;
		}

		track->automation_param = uph_resources_find_param(parent, effect_index < -1 ? -1 : effect_index, (uint64_t)param_id);
	}

	if (!track->automation_param)
	{
		naui_log(NAUI_LOG_WARNING, "Automation lane '%s' points at a parameter that isn't there", track->name.data);
		*complete = false;
	}
}

#pragma endregion

#pragma region Editor Loading
static bool uph_io_load_editor_settings(Uph_State* state, const Naui_Path load_path)
{
	Naui_Json json = naui_json_parse_file(load_path);
	if (!json.root || json.root->type != NAUI_JSON_OBJECT)
	{
		naui_log(NAUI_LOG_WARNING, "Settings file can't be read, keeping it as .bad and using defaults: %s", load_path.data);

		if (json.root)
			naui_json_free(&json);

		char bad_name[NAUI_PATH_MAX];
		snprintf(bad_name, sizeof(bad_name), "%s.bad", load_path.data);
		naui_file_rename(load_path, naui_path_from_cstr(bad_name));
		return false;
	}

	const Naui_JsonValue* root = json.root;
	if (naui_json_get_int(naui_json_object_get(root, "version"), 0) > UPH_IO_FORMAT_VERSION)
		naui_log(NAUI_LOG_WARNING, "Settings were saved by a newer version, unknown values are ignored");

	Uph_Settings* settings = &state->settings;
	const Naui_JsonValue* section = NULL;

	if ((section = naui_json_object_get(root, "general")))
		uph_io_load_editor_settings_general(&settings->general, section);

	if ((section = naui_json_object_get(root, "audio")))
		uph_io_load_editor_settings_audio(&settings->audio, section);

	if ((section = naui_json_object_get(root, "ui")))
		uph_io_load_editor_settings_ui(&settings->ui, section);

	if ((section = naui_json_object_get(root, "midi")))
		uph_io_load_editor_settings_midi(&settings->midi, section);

	if ((section = naui_json_object_get(root, "plugin")))
		uph_io_load_editor_settings_plugin(&settings->plugin, section);

	if ((section = naui_json_object_get(root, "browser")))
		uph_io_load_editor_settings_browser(&settings->browser, section);

	if ((section = naui_json_object_get(root, "keybinds")))
		uph_io_load_editor_settings_keybinds(section);

	naui_json_free(&json);
	return true;
}

static void uph_io_load_editor_settings_general(Uph_GeneralSettings* general, const Naui_JsonValue* object)
{
	uph_io_read_string(object, "theme", &general->theme);
	uph_io_read_string(object, "language_code", &general->language_code);
	uph_io_read_string(object, "region_code", &general->region_code);
	uph_io_read_string(object, "layout", &general->layout);
	const char* reopen_project = naui_json_get_string(naui_json_object_get(object, "reopen_project"), NULL);
	if (reopen_project)
		general->reopen_project = naui_path_from_cstr(reopen_project);
	uph_io_read_float(object, "ui_scale", &general->ui_scale);
	uph_io_read_int32(object, "autosave_timer", &general->autosave_idle_timer);
	uph_io_read_int32(object, "autosave_force_timer", &general->autosave_force_timer);
	uph_io_read_uint32(object, "undo_history_limit", &general->undo_history_limit);
	uph_io_read_bool(object, "confirm_on_exit", &general->confirm_on_exit);
	uph_io_read_bool(object, "confirm_on_delete", &general->confirm_on_delete);
	uph_io_read_bool(object, "copy_resources", &general->copy_resources);
	uph_io_read_bool(object, "animations", &general->animations);
	uph_io_read_bool(object, "flash_hints", &general->flash_hints);
}

static void uph_io_load_editor_settings_audio(Uph_AudioSettings* audio, const Naui_JsonValue* object)
{
	uph_io_read_string(object, "output_device", &audio->output_device.name);
	uph_io_read_string(object, "input_device", &audio->input_device.name);
	uph_io_read_string(object, "asio_device", &audio->asio_device);

	Naui_String driver = { 0 };
	uph_io_read_string(object, "driver", &driver);
	audio->driver = strcmp(driver.data, "asio") == 0 && uph_asio_supported() ? UPH_AUDIO_DRIVER_ASIO : UPH_AUDIO_DRIVER_SYSTEM;
	uph_io_read_uint32(object, "sample_rate", &audio->sample_rate);
	uph_io_read_uint32(object, "buffer_size", &audio->buffer_size);
	uph_io_read_uint32(object, "channels", &audio->channels);
	uph_io_read_uint32(object, "input_channels", &audio->input_channels);
	uph_io_read_uint32(object, "input_channel", &audio->input_channel);
	uph_io_read_float(object, "monitor_volume_db", &audio->monitor_volume_db);
	uph_io_read_bool(object, "exclusive_mode", &audio->exclusive_mode);
	uph_io_read_bool(object, "auto_restart_on_device_change", &audio->auto_restart_on_device_change);
	uph_io_read_bool(object, "underrun_protection", &audio->underrun_protection);
}

static void uph_io_load_editor_settings_ui(Uph_UISettings* ui, const Naui_JsonValue* object)
{
	uph_io_read_vec2(object, "scroll_sensitivity", &ui->scroll_sensitivity);
	uph_io_read_vec2(object, "zoom_sensitivity", &ui->zoom_sensitivity);
	uph_io_read_uint32(object, "default_snap", &ui->default_snap);
	uph_io_read_float(object, "playhead_lock_position", &ui->playhead_lock_position);
	uph_io_read_bool(object, "follow_playhead", &ui->follow_playhead);
	uph_io_read_bool(object, "show_tooltips", &ui->show_tooltips);
}

static void uph_io_load_editor_settings_midi(Uph_MIDISettings* midi, const Naui_JsonValue* object)
{
	uph_io_read_string(object, "input_device", &midi->input_device);
	uph_io_read_string(object, "output_device", &midi->output_device);
	uph_io_read_bool(object, "record_quantize", &midi->record_quantize);
	uph_io_read_bool(object, "sustain_extends_notes", &midi->sustain_extends_notes);
	uph_io_read_bool(object, "record_controller", &midi->record_controller);
	uph_io_read_bool(object, "record_voice", &midi->record_voice);
	uph_io_read_uint32(object, "record_quantize_grid", &midi->record_quantize_grid);
	uph_io_read_uint32(object, "count_in_bars", &midi->count_in_bars);
	uph_io_read_uint32(object, "grid_division", &midi->grid_division);
	uph_io_read_uint8(object, "default_velocity", &midi->default_velocity);
	uph_io_read_uint8(object, "default_channel", &midi->default_channel);
	uph_io_read_bool(object, "filter_by_channel", &midi->filter_by_channel);
	uph_io_read_bool(object, "midi_thru_enabled", &midi->midi_thru_enabled);
	uph_io_read_bool(object, "record_over_dub", &midi->record_over_dub);
	uph_io_read_float(object, "voice_gate_db", &midi->voice_gate_db);
	uph_io_read_int32(object, "voice_latency_ms", &midi->voice_latency_ms);
	uph_io_read_uint8(object, "voice_chord_type", &midi->voice_chord_type);
	uph_io_read_bool(object, "voice_scale_snap", &midi->voice_scale_snap);
	uph_io_read_bool(object, "voice_split_repeats", &midi->voice_split_repeats);
	uph_io_read_bool(object, "voice_chord_enabled", &midi->voice_chord_enabled);
	uph_io_read_bool(object, "voice_chord_top", &midi->voice_chord_top);
	uph_io_read_uint8(object, "voice_mode", &midi->voice_mode);
	uph_io_read_uint8(object, "voice_max_notes", &midi->voice_max_notes);
}

void uph_settings_add_default_plugin_paths(Uph_PluginSettings *plugin);

static void uph_io_load_editor_settings_plugin(Uph_PluginSettings* plugin, const Naui_JsonValue* object)
{
	uph_io_read_bool(object, "sandbox_plugins", &plugin->sandbox_plugins);
	const Naui_JsonValue* paths = naui_json_object_get(object, "plugin_paths");
	if (!paths || paths->type != NAUI_JSON_ARRAY)
		return;

	naui_list_clear(plugin->plugin_paths);
	NAUI_JSON_FOREACH(paths, key, value)
	{
		const char* text = naui_json_get_string(value, NULL);
		if (text && text[0])
			naui_list_push(plugin->plugin_paths, naui_path_from_cstr(text));
	}

	if (naui_list_len(plugin->plugin_paths) == 0)
		uph_settings_add_default_plugin_paths(plugin);
}

static void uph_io_load_editor_settings_browser(Uph_BrowserSettings* browser, const Naui_JsonValue* object)
{
	uph_io_read_float(object, "preview_volume", &browser->preview_volume);
	uph_io_read_bool(object, "auto_preview", &browser->auto_preview);
	const Naui_JsonValue* folders = naui_json_object_get(object, "folders");
	if (!folders || folders->type != NAUI_JSON_ARRAY)
		return;

	naui_list_clear(browser->folders);
	NAUI_JSON_FOREACH(folders, key, value)
	{
		const char* text = naui_json_get_string(value, NULL);
		if (text && text[0])
			naui_list_push(browser->folders, naui_path_from_cstr(text));
	}
}

static void uph_io_load_editor_settings_keybinds(const Naui_JsonValue* object)
{
	uint32_t count = 0;
	const Uph_KeybindInfo* infos = uph_keybind_infos(&count);
	for (uint32_t i = 0; i < count; i++)
	{
		const char* text = naui_json_get_string(naui_json_object_get(object, infos[i].id), NULL);
		if (!text)
			continue;

		Naui_Keybind chord;
		if (naui_keybind_from_string(text, &chord))
			*infos[i].chord = chord;
		else
			naui_log(NAUI_LOG_WARNING, "Unknown keybind \"%s\" for \"%s\", using the default", text, infos[i].id);
	}
}

#pragma endregion

#pragma region Misc Loads
static bool uph_io_load_scale(const Naui_Path path, Uph_Scale* scale)
{
	Naui_Json json = naui_json_parse_file(path);
	const Naui_JsonValue* root = json.root;
	const Naui_JsonValue* intervals = naui_json_object_get(root, "intervals");
	if (!root || !intervals || intervals->type != NAUI_JSON_ARRAY)
	{
		naui_json_free(&json);
		return false;
	}

	*scale = (Uph_Scale){ .mask = 1, .order = INT32_MAX };
	NAUI_JSON_FOREACH(intervals, key, value)
	{
		const int interval = naui_json_get_int(value, -1);
		if (interval >= 0)
			scale->mask |= (uint16_t)(1u << (interval % 12));
	}

	scale->id = naui_view_to_string(naui_file_stem(&path));
	scale->name = naui_string_from_cstr(scale->id.data);
	uph_io_read_string(root, "name", &scale->name);

	uph_io_read_int32(root, "order", &scale->order);
	naui_json_free(&json);
	return true;
}

static int uph_io_scale_compare(const void* a, const void* b)
{
	const Uph_Scale* left = a;
	const Uph_Scale* right = b;
	if (left->order != right->order)
		return left->order < right->order ? -1 : 1;

	return strcmp(left->name.data, right->name.data);
}

static bool uph_io_load_scales(Uph_State* state, const Naui_Path scales_dir)
{
	naui_list_clear(state->scales);

	Naui_List(Naui_DirEntry) entries = naui_directory_filter(scales_dir, NULL, NAUI_EXTENSIONS(".json"));
	for (size_t i = 0; i < (size_t)naui_list_len(entries); i++)
	{
		Uph_Scale scale;
		if (!entries[i].is_directory && uph_io_load_scale(entries[i].path, &scale))
			naui_list_push(state->scales, scale);
	}
	naui_directory_filter_free(entries);

	const bool loaded = naui_list_len(state->scales) > 0;
	if (!loaded)
		naui_list_push(state->scales, ((Uph_Scale){ .id = naui_string_from_cstr("scales.chromatic"), .name = naui_string_from_cstr("Chromatic"), .mask = UPH_SCALE_CHROMATIC_MASK }));

	qsort(state->scales, naui_list_len(state->scales), sizeof(Uph_Scale), uph_io_scale_compare);
	return loaded;
}

#pragma endregion