#define UPH_MIDI_TOOLBAR_MAX_VOICES 64

typedef struct
{
	Uph_Track *tracks[UPH_MIDI_TOOLBAR_MAX_VOICES];
	const char *names[UPH_MIDI_TOOLBAR_MAX_VOICES + 1];
	uint32_t count;
}
Uph_MidiToolbarVoices;

static void uph__midi_toolbar_collect_voices(Naui_List(Uph_Track) tracks, Uph_MidiToolbarVoices *voices)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(tracks) && voices->count < UPH_MIDI_TOOLBAR_MAX_VOICES; i++)
	{
		Uph_Track *track = &tracks[i];
		if (uph_midi_preview_is_voice_candidate(track))
		{
			voices->tracks[voices->count] = track;
			voices->names[voices->count + 1] = track->name.length ? track->name.data : track->instrument.name.data;
			voices->count++;
		}

		uph__midi_toolbar_collect_voices(track->subtracks, voices);
	}
}

static void uph__midi_toolbar_render_voice(void)
{
	Uph_MidiToolbarVoices voices = { .names = { NAUI_TR("midi.toolbox.voice.none") } };
	uph__midi_toolbar_collect_voices(uph_state.project.tracks, &voices);

	const Uph_Track *current = uph_midi_preview_voice();
	uint32_t selected = 0;
	for (uint32_t i = 0; i < voices.count; i++)
	{
		if (voices.tracks[i] == current)
			selected = i + 1;
	}

	leaf({
		.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
		.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER },
		.child_gap = NAUI_DPI(UPH_TOOLBOX_LABEL_GAP),
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		leaf_text(NAUI_TR("midi.toolbox.voice"), {
			.color = uph_state.colors.ui_text,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_FONT_SIZE))
		});

		leaf({
			.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(150)), .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER }
		})
		{
			const Leaf_ID id = leaf_id("uph_midi_editor_voice");
			leaf({ .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT } })
			{
				if (uph_ui_dropdown(voices.names, voices.count + 1, &selected, id))
					uph_midi_preview_set_voice(selected == 0 ? NULL : voices.tracks[selected - 1]);

				uph_ui_flash_overlay(id, LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_UI_FRAME_ROUNDING), LEAF_CORNER_ALL));
			}
		}
	}
}

static const char *uph__midi_toolbar_sing_readout(void)
{
	static char label[64];
	const Uph_VoiceReadout readout = uph_voice_input_readout();
	if (!uph_voice_input_enabled() || !readout.receiving)
	{
		snprintf(label, sizeof(label), "--");
	}
	else if (readout.poly)
	{
		if (readout.key_count == 0)
			snprintf(label, sizeof(label), "--");
		else
			uph_chord_name(readout.keys, readout.key_count, label, sizeof(label));
	}
	else if (readout.voiced)
	{
		const int32_t key = (int32_t)floorf(readout.midi + 0.5f);
		snprintf(label, sizeof(label), "%s%d", uph_note_pitch_class_name((uint8_t)(key % UPH_NOTES_PER_OCTAVE)), key / UPH_NOTES_PER_OCTAVE - 1);
	}
	else
	{
		snprintf(label, sizeof(label), "--");
	}
	return label;
}

static void uph__midi_toolbar_render_record(void)
{
	const bool recording = uph_midi_recorder_pattern_armed();
	const Uph_UIMenuID menu = uph_ui_record_options_menu(leaf_id("uph_midi_editor_record_menu"));

	if (uph_ui_toolbox_split_button(
		uph_state.icons.mic,
		NULL,
		0.0f,
		leaf_id("uph_midi_editor_record"),
		recording ? uph_state.colors.record_armed : uph_state.colors.midi_editor_tool_icon,
		recording,
		menu
	)) uph_midi_editor_toggle_recording();
}

static void uph__midi_toolbar_render_sing(const Uph_MidiEditorState *editor)
{
	Uph_MIDISettings *midi = &uph_state.settings.midi;
	const bool enabled = uph_voice_input_enabled();
	const bool poly = midi->voice_mode == UPH_VOICE_MODE_POLY;

	if (editor->scale_index < (uint32_t)naui_list_len(uph_state.scales))
		uph_voice_input_set_scale(uph_state.scales[editor->scale_index].mask, editor->scale_root);
	if (enabled)
		uph_voice_input_apply_settings();

	const Uph_UIMenuID menu = uph_ui_context_menu(leaf_id("uph_midi_editor_sing_menu"));
	if (uph_ui_menu_check_item(menu, NAUI_TR("voice.mode.single"), leaf_id("uph_midi_editor_sing_single"), !poly))
		midi->voice_mode = UPH_VOICE_MODE_SINGLE;
	if (uph_ui_menu_check_item(menu, NAUI_TR("voice.mode.poly"), leaf_id("uph_midi_editor_sing_poly"), poly))
		midi->voice_mode = UPH_VOICE_MODE_POLY;

	if (!poly)
	{
		const char *chord_names[] = {
			NAUI_TR("voice.chord.off"),
			NAUI_TR("voice.chord.triad"),
			NAUI_TR("voice.chord.seventh"),
			NAUI_TR("voice.chord.sus2"),
			NAUI_TR("voice.chord.sus4"),
			NAUI_TR("voice.chord.power")
		};
		const uint32_t chord_selected = midi->voice_chord_enabled ? (uint32_t)midi->voice_chord_type + 1 : 0;

		const Uph_UIMenuID chords = uph_ui_submenu(menu, NAUI_TR("voice.chords"), leaf_id("uph_midi_editor_sing_chords"));
		for (uint32_t i = 0; i < (uint32_t)(sizeof(chord_names) / sizeof(chord_names[0])); i++)
		{
			if (!uph_ui_menu_check_item(chords, chord_names[i], leaf_id_indexed("uph_midi_editor_sing_chord", i), chord_selected == i))
				continue;

			midi->voice_chord_enabled = i > 0;
			if (i > 0)
				midi->voice_chord_type = (uint8_t)(i - 1);
		}
	}

	const float label_width = 64.0f;
	if (uph_ui_toolbox_split_button(
		uph_state.icons.wave,
		uph__midi_toolbar_sing_readout(),
		label_width,
		leaf_id("uph_midi_editor_sing"),
		enabled ? uph_state.colors.midi_editor_play_icon : uph_state.colors.midi_editor_tool_icon,
		enabled,
		menu
	)) uph_voice_input_set_enabled(!enabled);
}

void uph_midi_toolbar_render(Uph_MidiEditorState *editor)
{
	Uph_ActionMode *action_mode = &editor->current_action_mode;
	Uph_SnapResolution *snap_resolution = &editor->snap_resolution;

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_HEIGHT)) },
		.padding = { .top = 1, .bottom = 1 },
		.color = uph_state.colors.midi_editor_toolbox_border
	})
	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_AXES(NAUI_DPI(UPH_TOOLBOX_PADDING_X), 0.0f),
		.color = uph_state.colors.midi_editor_toolbox_bg,
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
		.child_gap = NAUI_DPI(UPH_TOOLBOX_GROUP_GAP),
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		const Naui_Color icon_color = uph_state.colors.midi_editor_tool_icon;

		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER },
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			const bool playing = uph_midi_preview_playing();

			if (uph_ui_toolbox_button_ex(
				playing ? uph_state.icons.pause : uph_state.icons.play,
				leaf_id("uph_midi_editor_play"),
				playing ? uph_state.colors.midi_editor_pause_icon : uph_state.colors.midi_editor_play_icon,
				NAUI_CORNER_TL | NAUI_CORNER_BL
			)) uph_midi_editor_toggle_playback();

			if (uph_ui_toolbox_button_ex(
				uph_state.icons.stop,
				leaf_id("uph_midi_editor_stop"),
				uph_state.colors.midi_editor_stop_icon,
				NAUI_CORNER_NONE
			)) uph_midi_preview_stop();

			if (uph_ui_toolbox_button_ex(
				uph_state.icons.reset,
				leaf_id("uph_midi_editor_reset"),
				icon_color,
				NAUI_CORNER_NONE
			)) uph_midi_preview_seek(0.0);

			if (uph_ui_toolbox_toggle_button_ex(
				uph_state.icons.loop,
				leaf_id("uph_midi_editor_loop"),
				icon_color,
				NAUI_CORNER_TR | NAUI_CORNER_BR,
				uph_midi_preview_looping()
			)) uph_midi_preview_set_loop(!uph_midi_preview_looping());
		}
		uph__midi_toolbar_render_record();
		uph__midi_toolbar_render_sing(editor);
		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			if (uph_ui_toolbox_toggle_button_ex(
				uph_state.icons.select,
				leaf_id("uph_midi_editor_select"),
				icon_color,
				NAUI_CORNER_TL | NAUI_CORNER_BL,
				*action_mode == UPH_ACTION_SELECT
			)) *action_mode = UPH_ACTION_SELECT;

			if (uph_ui_toolbox_toggle_button_ex(
				uph_state.icons.draw,
				leaf_id("uph_midi_editor_draw"),
				icon_color,
				NAUI_CORNER_NONE,
				*action_mode == UPH_ACTION_DRAW
			)) *action_mode = UPH_ACTION_DRAW;

			if (uph_ui_toolbox_toggle_button_ex(
				uph_state.icons.cut,
				leaf_id("uph_midi_editor_cut"),
				icon_color,
				NAUI_CORNER_TR | NAUI_CORNER_BR,
				*action_mode == UPH_ACTION_CUT
			)) *action_mode = UPH_ACTION_CUT;
		}
		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER },
			.child_gap = NAUI_DPI(UPH_TOOLBOX_LABEL_GAP),
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			leaf_text(NAUI_TR("grid.snap"), {
				.color = uph_state.colors.ui_text,
				.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_FONT_SIZE))
			});
			leaf({
				.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(64)), .height = LEAF_SIZE_FULL },
				.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER }
			}) uph_ui_snap_dropdown(snap_resolution, leaf_id("uph_midi_editor_snap"));
		}
		uph__midi_toolbar_render_voice();
	}
}
