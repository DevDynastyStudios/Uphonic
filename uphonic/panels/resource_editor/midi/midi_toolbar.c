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
			if (uph_ui_dropdown(voices.names, voices.count + 1, &selected, leaf_id("uph_midi_editor_voice")))
				uph_midi_preview_set_voice(selected == 0 ? NULL : voices.tracks[selected - 1]);
		}
	}
}

static void uph__midi_toolbar_label(const char *text, float width)
{
	leaf({
		.size = { .width = width > 0.0f ? LEAF_SIZE_FIXED(NAUI_DPI(width)) : LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER }
	})
	{
		leaf_text(text, {
			.color = uph_state.colors.ui_text,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_FONT_SIZE))
		});
	}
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

	leaf({
		.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
		.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER },
		.child_gap = NAUI_DPI(UPH_TOOLBOX_LABEL_GAP),
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		if (uph_ui_toolbox_toggle_button_ex(
			uph_state.icons.wave,
			leaf_id("uph_midi_editor_sing"),
			enabled ? uph_state.colors.midi_editor_play_icon : uph_state.colors.midi_editor_tool_icon,
			NAUI_CORNER_ALL,
			enabled
		)) uph_voice_input_set_enabled(!enabled);

		const char *mode_names[] = { NAUI_TR("voice.mode.single"), NAUI_TR("voice.mode.poly") };
		uint32_t mode_selected = poly ? 1 : 0;
		leaf({
			.size = { .width = LEAF_SIZE_FIXED(uph_ui_dropdown_fit_width(mode_names, 2)), .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER }
		})
		{
			if (uph_ui_dropdown(mode_names, 2, &mode_selected, leaf_id("uph_midi_editor_sing_mode")))
				midi->voice_mode = (uint8_t)(mode_selected ? UPH_VOICE_MODE_POLY : UPH_VOICE_MODE_SINGLE);
		}

		if (enabled)
		{
			static char label[64];
			const Uph_VoiceReadout readout = uph_voice_input_readout();
			if (!readout.receiving)
			{
				snprintf(label, sizeof(label), "%s", NAUI_TR("midi.toolbox.sing.no_input"));
			}
			else if (readout.poly)
			{
				int used = 0;
				label[0] = '\0';
				for (uint32_t i = 0; i < readout.key_count && used < (int)sizeof(label) - 6; i++)
				{
					const uint8_t key = readout.keys[i];
					used += snprintf(label + used, sizeof(label) - (size_t)used, "%s%s%d", i ? " " : "",
						uph_note_pitch_class_name((uint8_t)(key % UPH_NOTES_PER_OCTAVE)), key / UPH_NOTES_PER_OCTAVE - 1);
				}
				if (readout.key_count == 0) snprintf(label, sizeof(label), "--");
			}
			else if (readout.voiced)
			{
				const int32_t key = (int32_t)floorf(readout.midi + 0.5f);
				const int32_t cents = (int32_t)lroundf((readout.midi - (float)key) * 100.0f);
				snprintf(label, sizeof(label), "%s%d %+dc", uph_note_pitch_class_name((uint8_t)(key % UPH_NOTES_PER_OCTAVE)), key / UPH_NOTES_PER_OCTAVE - 1, cents);
			}
			else
			{
				snprintf(label, sizeof(label), "--");
			}
			uph__midi_toolbar_label(label, !readout.receiving ? 70.0f : (readout.poly ? 120.0f : 58.0f));
		}

		if (!poly)
		{
			uph__midi_toolbar_label(NAUI_TR("midi.toolbox.chords"), 0.0f);

			const char *chord_names[] = {
				NAUI_TR("voice.chord.off"),
				NAUI_TR("voice.chord.triad"),
				NAUI_TR("voice.chord.seventh"),
				NAUI_TR("voice.chord.sus2"),
				NAUI_TR("voice.chord.sus4"),
				NAUI_TR("voice.chord.power")
			};
			uint32_t chord_selected = midi->voice_chord_enabled ? (uint32_t)midi->voice_chord_type + 1 : 0;

			leaf({
				.size = { .width = LEAF_SIZE_FIXED(uph_ui_dropdown_fit_width(chord_names, (uint32_t)(sizeof(chord_names) / sizeof(chord_names[0])))), .height = LEAF_SIZE_FULL },
				.child_alignment = { .x = LEAF_ALIGN_Y_CENTER, .y = LEAF_ALIGN_Y_CENTER }
			})
			{
				if (uph_ui_dropdown(chord_names, (uint32_t)(sizeof(chord_names) / sizeof(chord_names[0])), &chord_selected, leaf_id("uph_midi_editor_chords")))
				{
					midi->voice_chord_enabled = chord_selected > 0;
					if (chord_selected > 0)
						midi->voice_chord_type = (uint8_t)(chord_selected - 1);
				}
			}
		}
	}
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

			const bool recording = uph_midi_recorder_pattern_armed();
			if (uph_ui_toolbox_toggle_button_ex(
				uph_state.icons.mic,
				leaf_id("uph_midi_editor_record"),
				recording ? uph_state.colors.record_armed : icon_color,
				NAUI_CORNER_NONE,
				recording
			)) uph_midi_editor_toggle_recording();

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
