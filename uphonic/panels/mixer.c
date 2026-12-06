#define UPH_MIXER_RULER_FONT_SIZE           11

NAUI_PANEL(uph_mixer)

typedef struct
{
	Uph_ActionTrackRef source;
	Naui_Vec2 press_position;
	bool pending;
	bool active;
	bool select_on_release;
}
Uph_MixerDrag;

typedef struct
{
	Naui_List(Uph_TrackPtr) tracks;
	Uph_Track *dest_group;
	uint32_t dest_index;
}
Uph_MixerPendingMove;

typedef struct
{
	Uph_ActionTrackRef source;
	uint32_t index;
	Naui_Vec2 press_position;
	bool pending;
	bool active;
}
Uph_MixerEffectDrag;

typedef struct
{
	Uph_Track *track;
	uint32_t index;
	Leaf_BoundingBox box;
	bool in_list;
	bool valid;
	bool blocked;
}
Uph_MixerEffectDropTarget;

typedef struct
{
	Uph_MixerDrag drag;
	Uph_MixerPendingMove pending_move;
	Uph_MixerEffectDrag effect_drag;

	Uph_Track *rename_track;
	Naui_String rename_old_name;

	Uph_Track *color_track;
	Uph_UIMenuID color_menu;

	uint32_t effect_context_index;
	const Uph_Track *revealed_strip;
	uint32_t reveal_settle_frames;
	const Uph_Track *deselect_on_release;

    bool strip_hovered;
    struct
    {
        float settled_x;
        float effect_panel;
    }
    visual;

    struct
    {
        float x, y;
    }
    scroll;

    struct
    {
        uint64_t active_id;
        float grab_offset;
    }
    fader;
}
Uph_MixerState;

typedef struct Uph_MixerEffectArrowData
{
	Naui_Color color;
	bool up;
	bool visible;
}
Uph_MixerEffectArrowData;

typedef struct Uph_MixerFaderData
{
	Uph_ActionTrackRef track;
	uint64_t id;
	Leaf_Color bg_color;
}
Uph_MixerFaderData;

typedef struct Uph_MixerDropTarget
{
	Uph_ActionTrackRef owner;
	uint32_t index;
	float line_x, line_y, line_height;
	bool valid;
}
Uph_MixerDropTarget;

static Uph_MixerState uph__mixer_state = { 0 };

#define UPH_MIXER_EFFECT_PANEL_WIDTH	200
#define UPH_MIXER_REVEAL_SETTLE_FRAMES	2
#define UPH_MIXER_EFFECT_INSET		4
#define UPH_MIXER_EFFECT_ROW_PAD	4
#define UPH_MIXER_EFFECT_ROW_GAP	4
#define UPH_MIXER_EFFECT_ROW_HEIGHT 34
#define UPH_MIXER_EFFECT_LIST_GAP	4
#define UPH_MIXER_METER_MIN_HEIGHT	60
#define UPH_MIXER_METER_SCROLL_HEIGHT 100
#define UPH_MIXER_EFFECT_LED_HIT	18
#define UPH_MIXER_EFFECT_LED_DOT	8
#define UPH_MIXER_STRIP_INSET		3
#define UPH_MIXER_CARD_ROUNDING		6

static const float uph_mixer_db_ticks[] = { 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f };
#define UPH_MIXER_DB_TICK_COUNT ((int)(sizeof(uph_mixer_db_ticks) / sizeof(uph_mixer_db_ticks[0])))

#define UPH_MIXER_DRAG_THRESHOLD 6

#define UPH_MIXER_FADER_TRACK_WIDTH	2
#define UPH_MIXER_FADER_CAP_WIDTH	14
#define UPH_MIXER_FADER_CAP_HEIGHT	22
#define UPH_MIXER_FADER_LINE_INSET	3

static void uph_mixer_render_color_menu(Uph_UIMenuID menu)
{
	Uph_MixerState *state = &uph__mixer_state;
	if (state->color_track)
		uph_resources_set_track_color(state->color_track, uph_ui_track_color_palette(state->color_track));
}

static void uph_mixer_open_color_menu(Uph_Track *track)
{
	Uph_MixerState *state = &uph__mixer_state;
	state->color_track = track;
	uph_ui_open_context_menu(state->color_menu);
}

static void uph_mixer_on_attach(void)
{

}

static void uph_mixer_on_detach(void)
{
	
}

static void uph_mixer_on_open(void)
{
	
}

static void uph_mixer_on_close(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	state->rename_track = NULL;
	state->color_track = NULL;
	
}

static float uph_mixer_approach(float current, float target, float speed, float epsilon)
{
    const float next = current + (target - current) * (naui_app_animations_enabled() ? 1.0f - expf(-speed * naui_delta_time()) : 1.0f);
    return fabsf(target - next) < epsilon ? target : next;
}

static void uph_mixer_effect_list_swap(Uph_EffectPlugin *effects, uint32_t a, uint32_t b)
{
	Uph_EffectPlugin temp = effects[a];
	effects[a] = effects[b];
	effects[b] = temp;

	const float step = NAUI_DPI(UPH_MIXER_EFFECT_ROW_HEIGHT) + NAUI_DPI(UPH_MIXER_EFFECT_LIST_GAP);
	effects[b].visual.y += ((float)a - (float)b) * step;
	effects[a].visual.y += ((float)b - (float)a) * step;
}

static Uph_Track *uph_mixer_selected_strip(void)
{
	if (uph_state.shared.selected_mixer_master)
		return uph_resources_master_track();

	return uph_state.shared.current_mixer_track;
}

static bool uph_mixer_strip_selected(const Uph_Track *strip)
{
	if (strip->type == UPH_RESOURCE_MASTER)
		return uph_state.shared.selected_mixer_master;

	return !uph_state.shared.selected_mixer_master && uph_resources_mixer_track_selected(strip);
}

static bool uph_mixer_strip_sole_selected(const Uph_Track *strip)
{
	if (!uph_mixer_strip_selected(strip))
		return false;

	return strip->type == UPH_RESOURCE_MASTER || naui_list_len(uph_state.shared.selected_mixer_tracks) == 1;
}

static void uph_mixer_strip_select(Uph_Track *strip, const bool allow_multi)
{
	const bool ctrl = naui_key_down(NAUI_KEY_LCONTROL) || naui_key_down(NAUI_KEY_RCONTROL);
	const bool shift = naui_key_down(NAUI_KEY_LSHIFT) || naui_key_down(NAUI_KEY_RSHIFT);

	if (allow_multi && !ctrl && !shift && uph_mixer_strip_sole_selected(strip))
	{
		uph__mixer_state.deselect_on_release = strip;
		return;
	}

	if (strip->type == UPH_RESOURCE_MASTER)
	{
		uph_resources_select_mixer_master();
		return;
	}

	if (allow_multi && ctrl)
		uph_resources_toggle_mixer_track(strip);
	else if (allow_multi && shift)
		uph_resources_select_mixer_track_range(strip);
	else
		uph_resources_select_mixer_track(strip);
}

static void uph_mixer_draw_effect_arrow(Leaf_BoundingBox bounding_box, Uph_MixerEffectArrowData *data)
{
	if (!data->visible)
		return;

	const int32_t width = NAUI_DPI(8);
	const int32_t height = NAUI_DPI(5);
	const float center_x = bounding_box.x + bounding_box.width * 0.5f;
	const float center_y = bounding_box.y + bounding_box.height * 0.5f;

	Naui_Vec2 points[3];
	if (data->up)
	{
		points[0] = (Naui_Vec2){ center_x,				   center_y - height * 0.5f };
		points[1] = (Naui_Vec2){ center_x + width * 0.5f,	center_y + height * 0.5f };
		points[2] = (Naui_Vec2){ center_x - width * 0.5f,	center_y + height * 0.5f };
	}
	else
	{
		points[0] = (Naui_Vec2){ center_x - width * 0.5f,	center_y - height * 0.5f };
		points[1] = (Naui_Vec2){ center_x + width * 0.5f,	center_y - height * 0.5f };
		points[2] = (Naui_Vec2){ center_x,				   center_y + height * 0.5f };
	}
	naui_fill_polygon(points, 3, data->color);
}

static bool uph_mixer_effect_move_button(const Leaf_ID id, const bool up, const bool available, const bool row_hovered)
{
	const bool interactive = available && row_hovered;
	const bool hovered = interactive && uph_ui_widget_hovered(id);

	if (hovered)
		naui_set_cursor(NAUI_CURSOR_HAND);

	Naui_Color bg_color = { 0 };
	if (hovered)
	{
		bg_color = naui_mouse_down(NAUI_MOUSE_LEFT) ?
			uph_state.colors.ui_frame_pressed_bg :
			uph_state.colors.ui_frame_hovered_bg;
	}

	Uph_MixerEffectArrowData arrow = {
		.color = hovered ? uph_state.colors.ui_text : uph_state.colors.ui_text_disabled,
		.up = up,
		.visible = interactive
	};

	leaf({
		.id = id,
		.custom_draw = (Leaf_CustomDrawFn)uph_mixer_draw_effect_arrow,
		.custom_draw_data = LEAF_DATA_SLICE(arrow),
		.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(16)), .height = LEAF_SIZE_FIXED(NAUI_DPI(20)) },
		.color = bg_color,
		.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_UI_FRAME_ROUNDING), LEAF_CORNER_ALL)
	});

	return hovered && naui_mouse_pressed(NAUI_MOUSE_LEFT);
}

static bool uph_mixer_effect_power_toggle(bool *enabled, const Leaf_ID id)
{
	const bool hovered = uph_ui_widget_hovered(id);

	if (hovered)
		naui_set_cursor(NAUI_CURSOR_HAND);

	Naui_Color dot_color;
	if (*enabled)
		dot_color = uph_state.colors.ui_slider_fill;
	else
		dot_color = hovered ? uph_state.colors.ui_text : uph_state.colors.ui_text_disabled;

	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_LED_HIT)), .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_LED_HIT)) },
		.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER }
	})
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_LED_DOT)), .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_LED_DOT)) },
			.color = dot_color,
			.rounding = LEAF_ROUNDING_FULL(LEAF_CORNER_ALL)
		});
	}

	if (hovered && naui_mouse_pressed(NAUI_MOUSE_LEFT))
	{
		*enabled = !(*enabled);
		return true;
	}
	return false;
}

static bool uph_mixer_effect_add_button(const char *label, const Leaf_ID id)
{
	const bool hovered = uph_ui_widget_hovered(id);

	if (hovered)
		naui_set_cursor(NAUI_CURSOR_HAND);

	Naui_Color color = uph_state.colors.ui_well_bg;
	if (hovered)
	{
		color = naui_mouse_down(NAUI_MOUSE_LEFT) ?
			uph_state.colors.ui_frame_pressed_bg :
			uph_state.colors.ui_frame_hovered_bg;
	}

	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_ROW_HEIGHT)) },
		.color = color,
		.border = { .width = 1, .sides = LEAF_SIDE_ALL, .color = uph_state.colors.ui_frame_border },
		.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER },
		.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_UI_FRAME_ROUNDING), LEAF_CORNER_ALL)
	})
	{
		leaf_text(label, {
			.color = uph_state.colors.ui_text,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE))
		});
	}

	return hovered && naui_mouse_pressed(NAUI_MOUSE_LEFT);
}

static void uph__mixer_effect_drag_begin(const Uph_Track *strip, uint32_t index)
{
	uph__mixer_state.effect_drag = (Uph_MixerEffectDrag){
		.source = uph_action_track_ref(strip),
		.index = index,
		.press_position = { (float)naui_mouse_x(), (float)naui_mouse_y() },
		.pending = true
	};
}

static void uph_mixer_render_effect_row(Uph_Track *strip, Uph_EffectPlugin *effect, const uint32_t index, const uint32_t count, const bool dragged, Uph_UIMenuID context_menu, int32_t *move_from, int32_t *move_to)
{
	Uph_MixerState *state = &uph__mixer_state;
	const int32_t font_size = NAUI_DPI(UPH_UI_FONT_SIZE);
	const Leaf_ID id = leaf_id_indexed("uph_effect_list_item", index);

	const bool row_hovered =
		naui_panel_is_hovered(naui_panel_current()) &&
		!uph_ui_any_widget_hovered() &&
		leaf_hovered_clipped(id);

	if (naui_mouse_pressed(NAUI_MOUSE_RIGHT) && uph_ui_widget_hovered(id))
	{
		state->effect_context_index = index;
		uph_ui_open_context_menu(context_menu);
	}

	effect->visual.y = uph_mixer_approach(effect->visual.y, 0.0f, NAUI_UI_MOTION_SPEED, 0.5f);

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_ROW_HEIGHT)) },
		.child_offset = { .y = -effect->visual.y }
	})
	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_ROW_HEIGHT)) },
		.padding = LEAF_PADDING_AXES(NAUI_DPI(UPH_MIXER_EFFECT_ROW_PAD), 0),
		.color = row_hovered ? uph_color_mix(uph_state.colors.ui_well_bg, uph_state.colors.ui_frame_hovered_bg, 0.5f) : uph_state.colors.ui_well_bg,
		.border = { .width = 1, .sides = LEAF_SIDE_ALL, .color = uph_state.colors.ui_frame_border },
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
		.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_UI_FRAME_ROUNDING), LEAF_CORNER_ALL),
		.child_gap = NAUI_DPI(UPH_MIXER_EFFECT_ROW_GAP),
		.transparency = dragged ? 0.5f : 0.0f,
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		uph_mixer_effect_power_toggle(&effect->enabled, leaf_id_indexed("uph_effect_list_enable", index));

		leaf({
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
			.clip_children = true
		})
		{
			if (uph_plugin_loading(&effect->plugin))
			{
				Naui_Color spinner_color = uph_state.colors.ui_text;
				leaf({
					.custom_draw = uph_ui_spinner_custom_draw,
					.custom_draw_data = LEAF_DATA_SLICE(spinner_color),
					.size = { .width = LEAF_SIZE_FIXED(font_size * 2), .height = LEAF_SIZE_FIXED(font_size * 2) }
				});
			}
			else
			{
				leaf_text(effect->plugin.name.data, {
					.color = effect->enabled && effect->plugin.loaded ? uph_state.colors.ui_text : uph_state.colors.ui_text_disabled,
					.font_size = LEAF_SIZE_FIXED(font_size)
				});
			}
		}

		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FIT },
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			if (uph_mixer_effect_move_button(leaf_id_indexed("uph_effect_list_move_up", index), true, index > 0, row_hovered))
			{
				*move_from = (int32_t)index;
				*move_to = (int32_t)index - 1;
			}
			if (uph_mixer_effect_move_button(leaf_id_indexed("uph_effect_list_move_down", index), false, index + 1 < count, row_hovered))
			{
				*move_from = (int32_t)index;
				*move_to = (int32_t)index + 1;
			}
		}
	}

	if (!uph_plugin_loading(&effect->plugin) && uph_ui_widget_hovered(id))
	{
		naui_set_cursor(NAUI_CURSOR_HAND);
		if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
			uph__mixer_effect_drag_begin(strip, index);
	}
}

static float uph_mixer_effect_panel_reveal_eased(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	const bool shown = uph_mixer_selected_strip() != NULL;
	const float target = shown ? 1.0f : 0.0f;
	if (!naui_app_animations_enabled())
		state->visual.effect_panel = target;
	else if (state->visual.effect_panel < target)
		state->visual.effect_panel = NAUI_MIN(state->visual.effect_panel + naui_delta_time() * NAUI_UI_ANIM_SPEED, target);
	else
		state->visual.effect_panel = NAUI_MAX(state->visual.effect_panel - naui_delta_time() * NAUI_UI_ANIM_SPEED, target);

	return shown ?
		naui_ease_out_quint(state->visual.effect_panel) :
		1.0f - naui_ease_out_quint(1.0f - state->visual.effect_panel);
}

static void uph_mixer_render_effect_list(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	Uph_Track *strip = uph_mixer_selected_strip();
	Uph_UIMenuID context_menu = uph_ui_context_menu(leaf_id("uph_mixer_effect_list_menu"));

	const Naui_Vec2 padding = UPH_UI_FRAME_PADDING;
	const Naui_Color text_color = uph_state.colors.ui_text;
	const Naui_Color text_disabled_color = uph_state.colors.ui_text_disabled;
	const Naui_Color border_color = uph_state.colors.ui_frame_border;
	const int32_t font_size = NAUI_DPI(UPH_UI_FONT_SIZE);
	const int32_t rounding = NAUI_DPI(UPH_MIXER_CARD_ROUNDING);

	if (!strip)
	{
		leaf({
			.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
			.border = { .width = 1, .sides = LEAF_SIDE_ALL, .color = uph_state.colors.mixer_track_border },
			.color = uph_state.colors.mixer_effect_list_bg,
			.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER },
			.rounding = LEAF_ROUNDING_FIXED(rounding, LEAF_CORNER_ALL),
			.clip_children = true
		})
		{
			leaf_text("No track selected", { .color = text_disabled_color, .font_size = LEAF_SIZE_FIXED(font_size) });
		}
		return;
	}

	const uint32_t effect_count = (uint32_t)naui_list_len(strip->effects);

	if (state->effect_context_index >= effect_count)
		state->effect_context_index = effect_count > 0 ? effect_count - 1 : 0;

	int32_t move_from = -1;
	int32_t move_to = -1;

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.border = { .width = 1, .sides = LEAF_SIDE_ALL, .color = uph_state.colors.mixer_track_border },
		.color = uph_state.colors.mixer_effect_list_bg,
		.rounding = LEAF_ROUNDING_FIXED(rounding, LEAF_CORNER_ALL),
		.clip_children = true
	})
	{
		{
			const float dot_x = UPH_MIXER_EFFECT_INSET + UPH_MIXER_EFFECT_ROW_PAD + (UPH_MIXER_EFFECT_LED_HIT - UPH_MIXER_EFFECT_LED_DOT) * 0.5f;
			const float name_x = UPH_MIXER_EFFECT_INSET + UPH_MIXER_EFFECT_ROW_PAD + UPH_MIXER_EFFECT_LED_HIT + UPH_MIXER_EFFECT_ROW_GAP;

			leaf({
				.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
				.padding = {
					.left = (int32_t)NAUI_DPI(dot_x),
					.right = (int32_t)NAUI_DPI(padding.x),
					.top = (int32_t)(NAUI_DPI(padding.y) * 1.5f),
					.bottom = (int32_t)(NAUI_DPI(padding.y) * 1.5f)
				},
				.border = {
					.width = 1,
					.sides = LEAF_SIDE_BOTTOM,
					.color = border_color
				},
				.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
				.child_gap = NAUI_DPI(name_x - dot_x - UPH_MIXER_EFFECT_LED_DOT),
				.direction = LEAF_DIRECTION_HORIZONTAL
			})
			{
				leaf({
					.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_LED_DOT)), .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_LED_DOT)) },
					.color = uph_resources_track_color(strip->color_index),
					.rounding = LEAF_ROUNDING_FULL(LEAF_CORNER_ALL)
				});

				if (strip->type == UPH_RESOURCE_MASTER)
					leaf_text(NAUI_TR("master.track.title"), { .color = text_color, .font_size = LEAF_SIZE_FIXED(font_size) });
				else
				{
					#define _UPH_MIDI_SELECTED "mixer.selected"
					char* selected_text = NAUI_TR_INTRP(_UPH_MIDI_SELECTED, strip->name.data);	// Optimize this in future
					leaf_text(selected_text == NULL ? _UPH_MIDI_SELECTED : selected_text, { .color = text_color, .font_size = LEAF_SIZE_FIXED(font_size) });
					free(selected_text);
				}
			}
		}

		if (effect_count == 0)
		{
			leaf({
				.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW },
				.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER }
			})
			{
				leaf_text(NAUI_TR("mixer.no_effects"), { .color = text_disabled_color, .font_size = LEAF_SIZE_FIXED(font_size) });
			}
		}
		else
		{
			static float scroll = 0.0f;
			Uph_UIScrollContainer scroll_container = uph_ui_begin_scroll_container(
				UPH_UI_SCROLL_DIRECTION_VERTICAL,
				&scroll,
				leaf_id("uph_effect_list_scrollbar")
			);
			leaf({
				.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
				.padding = LEAF_PADDING_ALL(NAUI_DPI(UPH_MIXER_EFFECT_INSET)),
				.child_gap = NAUI_DPI(UPH_MIXER_EFFECT_LIST_GAP)
			})
			{
				const Uph_MixerEffectDrag *drag = &state->effect_drag;
				const bool dragging_here = drag->active && uph_action_track_resolve(drag->source) == strip;
				for (uint32_t i = 0; i < effect_count; i++)
					uph_mixer_render_effect_row(strip, &strip->effects[i], i, effect_count, dragging_here && drag->index == i, context_menu, &move_from, &move_to);
			}
			uph_ui_end_scroll_container(&scroll_container);
		}

		leaf({
			.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
			.padding = LEAF_PADDING_ALL(NAUI_DPI(UPH_MIXER_EFFECT_INSET)),
			.border = {
				.width = 1,
				.sides = LEAF_SIDE_TOP,
				.color = border_color
			}
		})
		{
			if (uph_mixer_effect_add_button(NAUI_TR("mixer.add_effect"), leaf_id("uph_effect_list_add_effect")))
			{
				uph_state.shared.plugin_list_target = UPH_PLUGIN_LIST_TRACK_EFFECT;
				uph_state.shared.current_plugin_list_track = strip;
				naui_panel_open(uph_state.panels.plugin_list);
			}
		}
	}

	if (move_from >= 0 && move_to >= 0)
		uph_mixer_effect_list_swap(strip->effects, (uint32_t)move_from, (uint32_t)move_to);

	if (effect_count > 0)
	{
		Uph_EffectPlugin *effect = &strip->effects[state->effect_context_index];
		Uph_Plugin *plugin = &effect->plugin;

		const bool visible = uph_plugin_window_visible(plugin);
		if (uph_ui_menu_item(context_menu, visible ? NAUI_TR("effect_list.hide") : NAUI_TR("effect_list.show"), leaf_id("uph_effect_list_open")))
		{
			if (visible) uph_plugin_hide_window(plugin);
			else uph_plugin_show_window(plugin);
		}

		if (uph_ui_menu_item(context_menu, NAUI_TR("effect_list.remove"), leaf_id("uph_effect_list_remove")))
		{
			uph_action_track_unload_plugin(strip, plugin);
			naui_list_remove(strip->effects, state->effect_context_index);
		}
	}
}

static void uph_mixer_render_effect_panel(void)
{
	const float reveal = uph_mixer_effect_panel_reveal_eased();
	if (reveal <= 0.0f)
		return;

	const Naui_Vec2 padding = UPH_UI_FRAME_PADDING;
	const float full_width = NAUI_DPI(UPH_MIXER_EFFECT_PANEL_WIDTH) + NAUI_DPI(padding.x) * 2.0f;

	leaf({
		.size = { .width = LEAF_SIZE_FIXED((int32_t)(full_width * reveal)), .height = LEAF_SIZE_FULL },
		.clip_children = true
	})
	{
		leaf({
			.id = leaf_id("uph_mixer_effect_panel"),
			.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_EFFECT_PANEL_WIDTH)), .height = LEAF_SIZE_FULL },
			.padding = LEAF_PADDING_AXES(NAUI_DPI(padding.x), NAUI_DPI(padding.y)),
			.transparency = 1.0f - reveal
		})
		{
			uph_mixer_render_effect_list();
		}
	}
}

static bool uph__mixer_effect_has_lanes(const Uph_Track *track, const Uph_Plugin *plugin)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(track->subtracks); i++)
	{
		if (uph_resources_lane_targets_plugin(&track->subtracks[i], plugin))
			return true;
	}

	return false;
}

static Uph_Track *uph__mixer_hovered_strip_in(Naui_List(Uph_Track) tracks)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(tracks); i++)
	{
		Uph_Track *track = &tracks[i];
		if (track->type == UPH_RESOURCE_AUTOMATION)
			continue;

		if (leaf_hovered_clipped(leaf_id_indexed("uph_mixer_track", (uint64_t)track)))
			return track;

		Uph_Track *found = uph__mixer_hovered_strip_in(track->subtracks);
		if (found)
			return found;
	}

	return NULL;
}

static Uph_MixerEffectDropTarget uph__mixer_find_effect_drop(Uph_Track *source)
{
	const Uph_MixerEffectDrag *drag = &uph__mixer_state.effect_drag;
	Uph_MixerEffectDropTarget target = { 0 };
	if (!naui_panel_is_hovered(uph_state.panels.mixer))
		return target;

	const uint32_t count = (uint32_t)naui_list_len(source->effects);
	if (leaf_hovered(leaf_id("uph_mixer_effect_panel")))
	{
		const float mouse_y = (float)naui_mouse_y();
		const float gap = NAUI_DPI(UPH_MIXER_EFFECT_LIST_GAP);
		target.track = source;
		target.in_list = true;
		target.index = count;
		for (uint32_t i = 0; i < count; i++)
		{
			const Leaf_BoundingBox row = leaf_get_bounding_box(leaf_id_indexed("uph_effect_list_item", i));
			target.box = (Leaf_BoundingBox){ .x = row.x, .y = row.y - gap * 0.5f, .width = row.width };
			if (mouse_y < row.y + row.height * 0.5f)
			{
				target.index = i;
				break;
			}

			target.box.y = row.y + row.height + gap * 0.5f;
		}

		target.valid = count > 0 && target.index != drag->index && target.index != drag->index + 1;
		return target;
	}

	Uph_Track *strip = NULL;
	Uph_Track *master = uph_resources_master_track();
	if (master && leaf_hovered_clipped(leaf_id_indexed("uph_mixer_track", (uint64_t)master)))
		strip = master;
	else
		strip = uph__mixer_hovered_strip_in(uph_state.project.tracks);

	if (!strip || strip == source)
		return target;

	const float inset = NAUI_DPI(UPH_MIXER_STRIP_INSET);
	const Leaf_BoundingBox box = leaf_get_bounding_box(leaf_id_indexed("uph_mixer_track", (uint64_t)strip));
	target.track = strip;
	target.index = (uint32_t)naui_list_len(strip->effects);
	target.box = (Leaf_BoundingBox){ .x = box.x + inset, .y = box.y + inset, .width = box.width - inset * 2.0f, .height = box.height - inset * 2.0f };
	target.blocked = uph__mixer_effect_has_lanes(source, &source->effects[drag->index].plugin);
	target.valid = !target.blocked;
	return target;
}

static void uph__mixer_effect_move(Uph_Track *source, uint32_t from, Uph_Track *dest, uint32_t to)
{
	const float step = NAUI_DPI(UPH_MIXER_EFFECT_ROW_HEIGHT) + NAUI_DPI(UPH_MIXER_EFFECT_LIST_GAP);
	Uph_EffectPlugin moved = source->effects[from];

	uph_audio_engine_lock();
	naui_list_remove(source->effects, from);
	if (dest == source)
		naui_list_insert(source->effects, moved, to > from ? to - 1 : to);
	else
		naui_list_push(dest->effects, moved);
	uph_audio_engine_unlock();

	if (dest != source)
	{
		dest->effects[naui_list_len(dest->effects) - 1].visual.y = 0.0f;
		for (uint32_t i = from; i < (uint32_t)naui_list_len(source->effects); i++)
			source->effects[i].visual.y += step;
		return;
	}

	const uint32_t placed = to > from ? to - 1 : to;
	const uint32_t first = NAUI_MIN(from, placed);
	const uint32_t last = NAUI_MAX(from, placed);
	for (uint32_t i = first; i <= last; i++)
	{
		const uint32_t previous = i == placed ? from : placed > from ? i + 1 : i - 1;
		source->effects[i].visual.y += ((float)previous - (float)i) * step;
	}
}

static void uph__mixer_update_effect_drag(void)
{
	Uph_MixerEffectDrag *drag = &uph__mixer_state.effect_drag;
	if (!drag->pending && !drag->active)
		return;

	Uph_Track *source = uph_action_track_resolve(drag->source);
	if (!source || drag->index >= (uint32_t)naui_list_len(source->effects) || naui_key_pressed(NAUI_KEY_ESCAPE)
		|| uph_plugin_loading(&source->effects[drag->index].plugin))
	{
		*drag = (Uph_MixerEffectDrag){ 0 };
		return;
	}

	Uph_EffectPlugin *effect = &source->effects[drag->index];
	const Naui_Vec2 mouse = { (float)naui_mouse_x(), (float)naui_mouse_y() };
	const bool mouse_down = naui_mouse_down(NAUI_MOUSE_LEFT);

	if (drag->pending)
	{
		if (!mouse_down)
		{
			if (effect->plugin.loaded && uph_plugin_window_visible(&effect->plugin))
				uph_plugin_hide_window(&effect->plugin);
			else if (effect->plugin.loaded)
				uph_plugin_show_window(&effect->plugin);

			*drag = (Uph_MixerEffectDrag){ 0 };
			return;
		}

		const float dx = mouse.x - drag->press_position.x;
		const float dy = mouse.y - drag->press_position.y;
		const int32_t threshold = NAUI_DPI(UPH_MIXER_DRAG_THRESHOLD);
		if (dx * dx + dy * dy < threshold * threshold)
			return;

		drag->pending = false;
		drag->active = true;
	}

	const Uph_MixerEffectDropTarget target = uph__mixer_find_effect_drop(source);
	if (!mouse_down)
	{
		if (target.valid)
			uph__mixer_effect_move(source, drag->index, target.track, target.index);

		*drag = (Uph_MixerEffectDrag){ 0 };
		return;
	}

	naui_set_cursor(target.blocked ? NAUI_CURSOR_NOT_ALLOWED : NAUI_CURSOR_HAND);

	if (target.valid && target.in_list)
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIXED(target.box.width), .height = LEAF_SIZE_FIXED(NAUI_DPI(3)) },
			.color = uph_state.colors.ui_slider_fill,
			.floating = { .offset = { .x = target.box.x, .y = target.box.y - NAUI_DPI(1.5f) } },
			.rounding = LEAF_ROUNDING_FULL(LEAF_CORNER_ALL),
			.positioning = LEAF_POSITIONING_FLOATING_TO_ROOT
		});
	}
	else if (target.valid)
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIXED(target.box.width), .height = LEAF_SIZE_FIXED(target.box.height) },
			.border = { .width = NAUI_DPI(2), .sides = LEAF_SIDE_ALL, .color = uph_state.colors.ui_slider_fill },
			.floating = { .offset = { .x = target.box.x, .y = target.box.y } },
			.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_MIXER_CARD_ROUNDING), LEAF_CORNER_ALL),
			.positioning = LEAF_POSITIONING_FLOATING_TO_ROOT
		});
	}

	leaf({
		.padding = LEAF_PADDING_AXES(NAUI_DPI(8), NAUI_DPI(4)),
		.color = uph_state.colors.ui_dropdown_bg,
		.floating = { .offset = { .x = mouse.x + NAUI_DPI(12), .y = mouse.y + NAUI_DPI(12) } },
		.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_UI_FRAME_ROUNDING), LEAF_CORNER_ALL),
		.positioning = LEAF_POSITIONING_FLOATING_TO_ROOT
	})
	{
		leaf_text(effect->plugin.name.data, {
			.color = uph_state.colors.ui_text,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE))
		});
	}
}

static void uph_mixer_draw_db_ruler(Leaf_BoundingBox bounding_box, void *unused)
{
	static const float db_ticks[] = { 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f };

	const int32_t font_size = NAUI_DPI(UPH_MIXER_RULER_FONT_SIZE);
	const Naui_Color label_color = uph_state.colors.mixer_ruler;
	const int32_t tick_length = NAUI_DPI(4);
	const int32_t label_gap = NAUI_DPI(3);

	for (int i = 0; i < UPH_MIXER_DB_TICK_COUNT; i++)
	{
		float y = bounding_box.y + (1.0f - uph_level_meter_fraction(uph_mixer_db_ticks[i])) * bounding_box.height;

		char label[8];
		snprintf(label, sizeof(label), "%.0f", uph_mixer_db_ticks[i]);

		Naui_Vec2 text_size = naui_measure_text(label, (uint32_t)strlen(label), font_size);
		float label_y = NAUI_CLAMP(y - text_size.y * 0.5f, bounding_box.y, bounding_box.y + bounding_box.height - text_size.y);

		naui_draw_text(
			(Naui_Vec2){bounding_box.x + tick_length - label_gap - text_size.x + bounding_box.width, label_y},
			label, font_size, label_color
		);
	}
}

static float uph__mixer_fader_y(Leaf_BoundingBox box, float volume)
{
	return box.y + (1.0f - uph_level_meter_fraction(uph_linear_to_db(volume))) * box.height;
}

static void uph__mixer_set_fader_volume(Uph_Track *strip, float volume)
{
	uph_action_track_value_begin(uph_action_track_ref(strip), UPH_ACTION_TRACK_VALUE_VOLUME, strip->volume);
	strip->volume = volume;
}

static void uph_mixer_draw_fader(Leaf_BoundingBox box, Uph_MixerFaderData *data)
{
	Uph_MixerState *state = &uph__mixer_state;
	Uph_Track *strip = uph_action_track_resolve(data->track);
	if (!strip)
		return;

	float shown_volume = strip->volume;
	const bool automated = uph_track_playing_automation_value(strip, UPH_AUTOMATION_TARGET_TRACK_VOLUME, &shown_volume);

	const float cap_width = NAUI_MIN((float)box.width, NAUI_DPI(UPH_MIXER_FADER_CAP_WIDTH));
	const float cap_height = NAUI_DPI(UPH_MIXER_FADER_CAP_HEIGHT);
	const float center_x = box.x + box.width * 0.5f;
	const float mouse_y = naui_mouse_y();
	float y = uph__mixer_fader_y(box, shown_volume);

	const bool hovered = naui_panel_is_hovered(uph_state.panels.mixer) &&
		fabsf(naui_mouse_x() - center_x) <= box.width * 0.5f &&
		fabsf(mouse_y - y) <= cap_height * 0.5f;
	if (hovered)
		state->deselect_on_release = NULL;

	if (automated && state->fader.active_id == data->id)
		state->fader.active_id = 0;

	if (hovered && !automated && naui_mouse_double_clicked(NAUI_MOUSE_LEFT))
	{
		state->fader.active_id = 0;
		if (strip->volume != 1.0f)
			uph__mixer_set_fader_volume(strip, 1.0f);
		y = uph__mixer_fader_y(box, strip->volume);
	}
	else if (hovered && !automated && naui_mouse_pressed(NAUI_MOUSE_LEFT))
	{
		state->fader.active_id = data->id;
		state->fader.grab_offset = mouse_y - y;
	}

	const bool dragging = state->fader.active_id == data->id;
	if (dragging && !naui_mouse_down(NAUI_MOUSE_LEFT))
		state->fader.active_id = 0;
	else if (dragging)
	{
		const float t = 1.0f - NAUI_CLAMP((mouse_y - state->fader.grab_offset - box.y) / box.height, 0.0f, 1.0f);
		uph__mixer_set_fader_volume(strip, uph_db_to_linear(UPH_MIXER_DB_MIN + t * (UPH_MIXER_DB_MAX - UPH_MIXER_DB_MIN)));
		y = box.y + (1.0f - t) * box.height;
	}

	if (hovered || dragging)
		naui_set_cursor(NAUI_CURSOR_RESIZE_NS);

	const float track_width = NAUI_DPI(UPH_MIXER_FADER_TRACK_WIDTH);
	naui_fill_rect((Naui_Vec2){ center_x - track_width * 0.5f, box.y }, (Naui_Vec2){ track_width, box.height }, uph_state.colors.ui_well_bg, track_width * 0.5f, NAUI_CORNER_ALL);

	const Naui_Vec2 cap_position = { roundf(center_x - cap_width * 0.5f), roundf(y - cap_height * 0.5f) };
	const Naui_Vec2 cap_size = { roundf(cap_width), cap_height };
	const float rounding = NAUI_DPI(UPH_UI_FRAME_ROUNDING) * 0.5f;
	naui_fill_rect(cap_position, cap_size, data->bg_color, rounding, NAUI_CORNER_ALL);
	naui_fill_rect(cap_position, cap_size, dragging ? uph_state.colors.ui_tinted_frame_pressed_bg : hovered ? uph_state.colors.ui_tinted_frame_hovered_bg : uph_state.colors.ui_tinted_frame_bg, rounding, NAUI_CORNER_ALL);
	naui_draw_rect(cap_position, cap_size, uph_state.colors.ui_tinted_frame_border, NAUI_DPI(1), rounding, NAUI_CORNER_ALL, NAUI_SIDE_ALL);

	const float line_inset = NAUI_DPI(UPH_MIXER_FADER_LINE_INSET);
	naui_fill_rect((Naui_Vec2){ cap_position.x + line_inset, roundf(y) }, (Naui_Vec2){ cap_size.x - line_inset * 2.0f, NAUI_DPI(1) }, uph_state.colors.ui_text, 0.0f, NAUI_CORNER_NONE);
}

static void uph_mixer_drag_begin(Uph_ActionTrackRef source, bool select_on_release)
{
	Uph_MixerState *state = &uph__mixer_state;
	state->drag = (Uph_MixerDrag){
		.source = source,
		.press_position = { (float)naui_mouse_x(), (float)naui_mouse_y() },
		.pending = true,
		.select_on_release = select_on_release
	};
}

static void uph_mixer_begin_rename(Uph_Track *track)
{
	Uph_MixerState *state = &uph__mixer_state;
	state->rename_track = track;
	state->rename_old_name = track->name;
}

static void uph_mixer_finish_rename(Uph_Track *track)
{
	Uph_MixerState *state = &uph__mixer_state;
	if (!track->name.length)
		track->name = state->rename_old_name;

	if (!naui_strings_equal(track->name, state->rename_old_name, true))
	{
		Uph_ActionTrackRename data = {
			.track = uph_action_track_ref(track),
			.old_name = state->rename_old_name,
			.new_name = track->name
		};
		naui_action_execute_stack(UPH_ACTION_TRACK_RENAME, data);
	}

	state->rename_track = NULL;
}

static void uph_mixer_render_name(Uph_Track *track, const Leaf_ID name_id, const float font_size)
{
	Uph_MixerState *state = &uph__mixer_state;
	if (state->rename_track == track)
	{
		leaf({
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			if (uph_ui_textfield(&track->name, name_id, UPH_UI_TEXTFIELD_FLAG_ALWAYS_ACTIVE, state->rename_old_name.data))
				uph_mixer_finish_rename(track);
		}
		return;
	}

	if (naui_panel_is_hovered(naui_panel_current()) && leaf_hovered_clipped(name_id) && naui_mouse_double_clicked(NAUI_MOUSE_LEFT))
		uph_mixer_begin_rename(track);

	leaf({ .id = name_id })
	{
		leaf_text(track->name.data, { .color = uph_state.colors.ui_text, .font_size = LEAF_SIZE_FIXED(font_size) });
	}
}

static bool uph_mixer_renaming_hovered(const Uph_Track *track, const Leaf_ID name_id)
{
	return track && uph__mixer_state.rename_track == track && leaf_hovered_clipped(name_id);
}

static bool uph_mixer_press_keeps_selection(const Uph_Track *strip, const Leaf_ID handle_id)
{
	if (strip->type == UPH_RESOURCE_MASTER || !uph_mixer_strip_selected(strip))
		return false;

	if (naui_list_len(uph_state.shared.selected_mixer_tracks) < 2)
		return false;

	const bool ctrl = naui_key_down(NAUI_KEY_CONTROL);
	const bool shift = naui_key_down(NAUI_KEY_SHIFT);
	if (ctrl || shift)
		return false;

	return leaf_hovered(handle_id);
}

static float uph_mixer_strip_width(void)
{
    const Naui_Vec2 padding = UPH_UI_FRAME_PADDING;
    return (float)(int32_t)NAUI_DPI(100 + padding.x * 2 + UPH_MIXER_STRIP_INSET * 2);
}

static void uph_mixer_render_strip_body(Uph_Track *strip, Uph_UIMenuID context_menu)
{
	Uph_MixerState *state = &uph__mixer_state;
	const uint64_t track_id = (uint64_t)strip;
	const Naui_Color accent_color = uph_resources_track_color(strip->color_index);
	Naui_Vec2 padding = UPH_UI_FRAME_PADDING;

    const bool is_master = strip->type == UPH_RESOURCE_MASTER;

	Leaf_ID id = leaf_id_indexed("uph_mixer_track", track_id);
	const Leaf_ID handle_id = leaf_id_indexed("uph_mixer_drag_handle", track_id);
	const Leaf_ID name_id = leaf_id_indexed("uph_mixer_name", track_id);
	const bool editing_name = uph_mixer_renaming_hovered(strip, name_id);
	bool selection_kept_for_drag = false;
	if (leaf_hovered_clipped(id))
		state->strip_hovered = true;
	if (!editing_name && naui_mouse_pressed(NAUI_MOUSE_LEFT) && naui_panel_is_hovered(naui_panel_current()) && leaf_hovered_clipped(id))
	{
		selection_kept_for_drag = uph_mixer_press_keeps_selection(strip, handle_id);
		if (!selection_kept_for_drag)
			uph_mixer_strip_select(strip, true);
		if (leaf_hovered_clipped(name_id))
			state->deselect_on_release = NULL;
	}

	const bool selected = uph_mixer_strip_selected(strip);
	const Uph_Track *tint_track = strip->type == UPH_RESOURCE_GROUP ? strip : strip->parent;

	Leaf_Color bg_color;
	if (tint_track)
		bg_color = uph_color_mix(uph_state.colors.mixer_track_bg, uph_resources_track_color(tint_track->color_index), selected ? 0.22f : 0.09f);
	else
		bg_color = selected ? uph_state.colors.mixer_track_selected_bg : uph_state.colors.mixer_track_bg;

	const int32_t inset = NAUI_DPI(UPH_MIXER_STRIP_INSET);
	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FIXED((int32_t)uph_mixer_strip_width() - inset * 2), .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_ALL(inset)
	})
	{
		leaf({
			.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
			.padding = LEAF_PADDING_AXES(NAUI_DPI(padding.x), NAUI_DPI(padding.y * 2)),
			.border = {
				.width = 1,
				.sides = LEAF_SIDE_ALL,
				.color = uph_state.colors.mixer_track_border
			},
			.color = bg_color,
			.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_TOP },
			.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_MIXER_CARD_ROUNDING), LEAF_CORNER_ALL),
			.child_gap = NAUI_DPI(8),
			.clip_children = true
		})
		{
			const Naui_Color text_color = uph_state.colors.ui_text;
			const int32_t font_size = NAUI_DPI(UPH_UI_FONT_SIZE);
			if (!is_master)
			{
				const Leaf_ID color_strip_id = leaf_id_indexed("uph_mixer_color_strip", track_id);
				const bool color_strip_hovered = naui_panel_is_hovered(naui_panel_current()) && leaf_hovered_clipped(color_strip_id);
				if (color_strip_hovered)
				{
					state->deselect_on_release = NULL;
					naui_set_cursor(NAUI_CURSOR_HAND);
					if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
						uph_mixer_open_color_menu(strip);
				}
				else if (!editing_name && naui_panel_is_hovered(naui_panel_current()) && leaf_hovered_clipped(handle_id))
				{
					naui_set_cursor(NAUI_CURSOR_HAND);
					if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
						uph_mixer_drag_begin(uph_action_track_ref(strip), selection_kept_for_drag);
				}

				leaf({
					.id = handle_id,
					.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
					.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_TOP },
					.child_gap = NAUI_DPI(8)
				})
				{
					leaf({
						.id = color_strip_id,
						.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(10)) },
						.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER }
					})
					{
						leaf({
							.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(color_strip_hovered ? 8 : 6)) },
							.color = accent_color,
							.rounding = LEAF_ROUNDING_FULL(LEAF_CORNER_ALL)
						});
					}
					if (strip->type != UPH_RESOURCE_GROUP)
						uph_mixer_render_name(strip, name_id, font_size);
				}
			}
			else
			{
				leaf_text(NAUI_TR("master.track.title"), { .color = text_color, .font_size = LEAF_SIZE_FIXED(font_size) });
			}

			const float old_pan = strip->pan;
			float shown_pan = old_pan;
			const bool pan_automated = uph_track_playing_automation_value(strip, UPH_AUTOMATION_TARGET_TRACK_PAN, &shown_pan);
			bool pan_changed = false;
			leaf({ .size = { .width = LEAF_SIZE_PERCENT(0.5f), .height = LEAF_SIZE_DERIVED }, .aspect_ratio = 1.0f })
			pan_changed |= uph_ui_knob_float(&shown_pan, leaf_id_indexed("uph_mixer_pan_knob", track_id), -1.0f, 1.0f, 0.0f, accent_color, UPH_UI_KNOB_START_TYPE_CENTER);

			leaf({ .size = { .width = LEAF_SIZE_PERCENT(0.5f), .height = LEAF_SIZE_FIT } })
			{
				pan_changed |= uph_ui_drag_float(&shown_pan, leaf_id_indexed("uph_mixer_pan", track_id), 0.01f, -1.0f, 1.0f, "%.2f", UPH_UI_DRAG_FLAG_CLAMPED | UPH_UI_DRAG_FLAG_TINTED);
				if (pan_changed && !pan_automated)
				{
					uph_action_track_value_begin(uph_action_track_ref(strip), UPH_ACTION_TRACK_VALUE_PAN, old_pan);
					strip->pan = shown_pan;
				}

				if (!naui_mouse_down(NAUI_MOUSE_LEFT))
					uph_action_track_value_commit();
			}

            const int32_t button_size = NAUI_DPI(UPH_UI_FONT_SIZE);
            leaf({
                .child_gap = NAUI_DPI(4),
                .direction = LEAF_DIRECTION_HORIZONTAL
            })
            {
                if (uph_ui_image_toggle_button(uph_state.icons.mute, leaf_id_indexed("uph_mixer_mute_toggle", track_id), (Naui_Vec2) { button_size, button_size }, text_color, strip->state & UPH_TRACK_MUTED))
                    uph_resources_toggle_track_state(strip, UPH_TRACK_MUTED, UPH_ACTION_TRACK_MUTE);

				if (!is_master && uph_ui_image_toggle_button(uph_state.icons.solo, leaf_id_indexed("uph_mixer_solo_toggle", track_id), (Naui_Vec2) { button_size, button_size }, text_color, uph_state.project.soloed_track == strip))
				{
					Uph_ActionTrackSolo data = { .track = uph_action_track_ref(strip) };
					naui_action_execute_stack(UPH_ACTION_TRACK_SOLO, data);
				}
			}

			leaf({
				.id = leaf_id_indexed("uph_mixer_meter", track_id),
				.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW_MIN(NAUI_DPI(UPH_MIXER_METER_MIN_HEIGHT)) },
				.child_gap = NAUI_DPI(8),
				.direction = LEAF_DIRECTION_HORIZONTAL
			})
			{
				leaf({
					.custom_draw = (Leaf_CustomDrawFn)uph_mixer_draw_db_ruler,
					.size = { .width = LEAF_SIZE_PERCENT(0.2f), .height = LEAF_SIZE_FULL }
				});
				Uph_ActionTrackRef track_ref = uph_action_track_ref(strip);
				Uph_LevelMeterData meter_data = {
					.track = track_ref,
					.low_color = uph_state.colors.mixer_meter_low,
					.medium_color = uph_state.colors.mixer_meter_medium,
					.high_color = uph_state.colors.mixer_meter_high
				};
				leaf({
					.custom_draw = (Leaf_CustomDrawFn)uph_level_meter_draw,
					.custom_draw_data = LEAF_DATA_SLICE(meter_data),
					.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL },
					.color = uph_state.colors.ui_well_bg
				});
				Uph_MixerFaderData fader_data = {
					.track = track_ref,
					.id = track_id,
					.bg_color = bg_color
				};
				leaf({
					.custom_draw = (Leaf_CustomDrawFn)uph_mixer_draw_fader,
					.custom_draw_data = LEAF_DATA_SLICE(fader_data),
					.size = { .width = LEAF_SIZE_PERCENT(0.2f), .height = LEAF_SIZE_FULL }
				});
			}

			float shown_volume = strip->volume;
			const bool volume_automated = uph_track_playing_automation_value(strip, UPH_AUTOMATION_TARGET_TRACK_VOLUME, &shown_volume);
			float volume_db = uph_linear_to_db(shown_volume);

			leaf({ .size = { .width = LEAF_SIZE_PERCENT(0.5f), .height = LEAF_SIZE_FIT } })
			{
				if (uph_ui_drag_float(&volume_db, leaf_id_indexed("uph_mixer_volume", track_id), 0.01f, UPH_MIXER_DB_MIN, UPH_MIXER_DB_MAX, "%.2f", UPH_UI_DRAG_FLAG_CLAMPED | UPH_UI_DRAG_FLAG_TINTED) && !volume_automated)
				{
					uph_action_track_value_begin(uph_action_track_ref(strip), UPH_ACTION_TRACK_VALUE_VOLUME, strip->volume);
					strip->volume = uph_db_to_linear(volume_db);
				}

				if (!naui_mouse_down(NAUI_MOUSE_LEFT))
					uph_action_track_value_commit();
			}

            if (!is_master && strip->type != UPH_RESOURCE_GROUP)
            {
                leaf({
                    .child_gap = NAUI_DPI(4),
                    .direction = LEAF_DIRECTION_HORIZONTAL
                })
                {
                    if (uph_ui_image_toggle_button(
                        uph_state.icons.headphones,
                        leaf_id_indexed("uph_mixer_monitor_toggle", track_id),
                        (Naui_Vec2) { button_size, button_size },
                        text_color,
                        strip->state & UPH_TRACK_MONITORED
                    ))
                    {
                        strip->state ^= UPH_TRACK_MONITORED;

						if (strip->type == UPH_RESOURCE_PATTERN
							&& !(strip->state & UPH_TRACK_MONITORED)
							&& strip->instrument.loaded)
							uph_plugin_queue_stop_all(&strip->instrument, 0);
					}
				}
			}
		}
	}

	if (!editing_name && !uph_ui_any_widget_hovered() && naui_mouse_pressed(NAUI_MOUSE_RIGHT) && naui_panel_is_hovered(naui_panel_current()) && leaf_hovered_clipped(id))
	{
		if (!uph_mixer_strip_selected(strip))
			uph_mixer_strip_select(strip, false);
		uph_ui_open_context_menu(context_menu);
	}

}

static void uph_mixer_render_strip(Uph_Track *strip, Uph_UIMenuID context_menu, float parent_offset)
{
	Uph_MixerState *state = &uph__mixer_state;
	if (strip->type == UPH_RESOURCE_AUTOMATION || strip->type == UPH_RESOURCE_MASTER)
		return;

    Uph_Track *track = strip;
    const float target_x = state->visual.settled_x;
    if (track->visual.mixer_lifetime <= 0.0f)
        track->visual.mixer_x = target_x;

    track->visual.mixer_lifetime = naui_app_animations_enabled() ? NAUI_CLAMP01(track->visual.mixer_lifetime + naui_delta_time() * NAUI_UI_ANIM_SPEED * 1.4f) : 1.0f;
    track->visual.mixer_x = uph_mixer_approach(track->visual.mixer_x, target_x, NAUI_UI_MOTION_SPEED, 0.5f);

    const float appear = naui_ease_out_cubic(track->visual.mixer_lifetime);
    const float offset = track->visual.mixer_x - target_x;
    const float local_offset = offset - parent_offset;

    if (track->type != UPH_RESOURCE_GROUP)
    {
        const float width = floorf(uph_mixer_strip_width() * appear + 0.5f);
        leaf({
            .size = { .width = LEAF_SIZE_FIXED(width), .height = LEAF_SIZE_FULL },
            .child_offset = { .x = -local_offset, .y = (1.0f - appear) * NAUI_DPI(-12) },
            .transparency = 1.0f - appear,
            .clip_children = appear < 1.0f
        })
        {
            uph_mixer_render_strip_body(strip, context_menu);
        }
        state->visual.settled_x += uph_mixer_strip_width();
        return;
    }

	const Naui_Color accent_color = uph_resources_track_color(strip->color_index);
	const Naui_Vec2 padding = UPH_UI_FRAME_PADDING;
	const int32_t font_size = NAUI_DPI(UPH_UI_FONT_SIZE);

	const Leaf_ID header_id = leaf_id_indexed("uph_mixer_group_header", (uint64_t)strip);
	const Leaf_ID collapse_id = leaf_id_indexed("uph_mixer_group_collapse", (uint64_t)strip);
	const Leaf_ID name_id = leaf_id_indexed("uph_mixer_group_name", (uint64_t)strip);
	const Leaf_ID group_id = leaf_id_indexed("uph_mixer_group", (uint64_t)strip);
	if (leaf_hovered_clipped(group_id))
		state->strip_hovered = true;
	if (naui_panel_is_hovered(naui_panel_current()) && leaf_hovered_clipped(header_id) && !leaf_hovered_clipped(collapse_id) && !uph_mixer_renaming_hovered(strip, name_id))
	{
		naui_set_cursor(NAUI_CURSOR_HAND);
		if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
		{
			const bool selection_kept_for_drag = uph_mixer_press_keeps_selection(strip, header_id);
			if (!selection_kept_for_drag)
				uph_mixer_strip_select(strip, true);
			if (leaf_hovered_clipped(name_id))
				state->deselect_on_release = NULL;
			uph_mixer_drag_begin(uph_action_track_ref(strip), selection_kept_for_drag);
		}
		else if (naui_mouse_pressed(NAUI_MOUSE_RIGHT) && !uph_ui_any_widget_hovered())
		{
			if (!uph_mixer_strip_selected(strip))
				uph_mixer_strip_select(strip, false);
			uph_ui_open_context_menu(context_menu);
		}
	}

    const int32_t inset = NAUI_DPI(UPH_MIXER_STRIP_INSET);
    const int32_t group_gap = inset + 1;
    state->visual.settled_x += (float)group_gap;
    leaf({
        .id = group_id,
        .size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
        .padding = LEAF_PADDING_ALL(inset),
        .child_offset = { .x = -local_offset, .y = (1.0f - appear) * NAUI_DPI(-12) },
        .transparency = 1.0f - appear
    })
    leaf({
        .size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
        .padding = LEAF_PADDING_ALL(1),
        .border = {
            .width = 1,
            .sides = LEAF_SIDE_ALL,
            .color = uph_color_mix(uph_state.colors.mixer_track_border, accent_color, 0.35f)
        },
        .color = uph_color_mix(uph_state.colors.panel_body_bg, accent_color, 0.06f),
        .rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_MIXER_CARD_ROUNDING), LEAF_CORNER_ALL),
        .direction = LEAF_DIRECTION_VERTICAL,
        .clip_children = true
    })
    {
        leaf({
            .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
            .padding = { .left = inset, .right = inset, .top = inset }
        })
        leaf({
            .id = header_id,
            .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
            .padding = LEAF_PADDING_AXES(NAUI_DPI(padding.x), NAUI_DPI(padding.y)),
            .color = uph_color_mix(uph_state.colors.mixer_track_bg, accent_color, 0.45f),
            .child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
            .rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_MIXER_CARD_ROUNDING - 2), LEAF_CORNER_ALL),
            .child_gap = NAUI_DPI(4),
            .direction = LEAF_DIRECTION_HORIZONTAL
        })
        {
            const int32_t collapse_slot = (int32_t)(NAUI_DPI(padding.x * 2) + font_size);
            leaf({ .size = { .width = LEAF_SIZE_FIXED(collapse_slot), .height = LEAF_SIZE_FIT } });
            if (state->rename_track == strip)
                uph_mixer_render_name(strip, name_id, font_size);
            else
            {
                const Leaf_ID title_id = leaf_id_indexed("uph_mixer_group_title", (uint64_t)strip);
                const float title_width = naui_measure_text(strip->name.data, (uint32_t)strip->name.length, font_size).x;
                const bool title_overflows = title_width > leaf_get_bounding_box(title_id).width;
                leaf({
                    .id = title_id,
                    .size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT },
                    .child_alignment = { .x = title_overflows ? LEAF_ALIGN_X_LEFT : LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER },
                    .clip_children = true
                })
                {
                    uph_mixer_render_name(strip, name_id, font_size);
                }
            }
            leaf({
                .size = { .width = LEAF_SIZE_FIXED(collapse_slot), .height = LEAF_SIZE_FIT },
                .child_alignment = { .x = LEAF_ALIGN_X_RIGHT, .y = LEAF_ALIGN_Y_CENTER }
            })
            {
                if (uph_ui_image_button_ex(strip->state & UPH_TRACK_MIXER_COLLAPSED ? uph_state.icons.arrow_right : uph_state.icons.arrow_down, collapse_id, (Naui_Vec2) { font_size, font_size }, uph_state.colors.ui_text, LEAF_COLOR_TRANSPARENT, NAUI_CORNER_ALL))
                    strip->state ^= UPH_TRACK_MIXER_COLLAPSED;
            }
        }
        leaf({
            .size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_GROW },
            .direction = LEAF_DIRECTION_HORIZONTAL
        })
        {
            uph_mixer_render_strip_body(strip, context_menu);
            state->visual.settled_x += uph_mixer_strip_width();
            for (uint32_t i = 0; !(strip->state & UPH_TRACK_MIXER_COLLAPSED) && i < naui_list_len(strip->subtracks); i++)
            {
                Uph_Track *subtrack = &strip->subtracks[i];
                uph_mixer_render_strip(subtrack, context_menu, offset);
            }
        }
    }
    state->visual.settled_x += (float)group_gap;
}

static bool uph_mixer_strip_box(const Uph_Track *track, Leaf_BoundingBox *out)
{
	*out = leaf_get_bounding_box(leaf_id_indexed("uph_mixer_track", (uint64_t)track));
	return out->width > 0.0f;
}

static bool uph_mixer_group_box(const Uph_Track *group, Leaf_BoundingBox *out)
{
	*out = leaf_get_bounding_box(leaf_id_indexed("uph_mixer_group", (uint64_t)group));
	return out->width > 0.0f;
}

static bool uph_mixer_track_dragged(const Uph_Track *track, Naui_List(Uph_TrackPtr) dragged)
{
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(dragged); i++)
	{
		if (dragged[i] == track)
			return true;
	}
	return false;
}

static bool uph_mixer_drop_on_strip(Uph_MixerDropTarget *target, float mouse_x, Leaf_BoundingBox box, Uph_ActionTrackRef owner, uint32_t index)
{
	if (mouse_x >= box.x + box.width)
		return false;

	const bool after = mouse_x >= box.x + box.width * 0.5f;
	*target = (Uph_MixerDropTarget){
		.owner = owner,
		.index = after ? index + 1 : index,
		.line_x = after ? box.x + box.width : box.x,
		.line_y = box.y,
		.line_height = box.height,
		.valid = true
	};
	return true;
}

static bool uph_mixer_find_drop_in_list(Uph_MixerDropTarget *target, float mouse_x, Naui_List(Uph_Track) tracks, Uph_ActionTrackRef owner, Naui_List(Uph_TrackPtr) dragged, Leaf_BoundingBox *last_box)
{
	const uint32_t count = (uint32_t)naui_list_len(tracks);
	for (uint32_t i = 0; i < count; i++)
	{
		Uph_Track *track = &tracks[i];

		Leaf_BoundingBox box;
		if (track->type == UPH_RESOURCE_MASTER || !uph_mixer_strip_box(track, &box))
			continue;

		*last_box = box;

		if (track->type != UPH_RESOURCE_GROUP)
		{
			if (uph_mixer_drop_on_strip(target, mouse_x, box, owner, i))
				return true;
			continue;
		}

		if ((track->state & UPH_TRACK_MIXER_COLLAPSED) || uph_mixer_track_dragged(track, dragged))
		{
			Leaf_BoundingBox group_box;
			if (uph_mixer_group_box(track, &group_box))
			{
				box.x = group_box.x;
				box.width = group_box.width;
			}

			*last_box = box;
			if (uph_mixer_drop_on_strip(target, mouse_x, box, owner, i))
				return true;
			continue;
		}

		const Uph_ActionTrackRef group_ref = uph_action_track_ref_child(owner, i);
		if (uph_mixer_drop_on_strip(target, mouse_x, box, owner, i))
		{
			if (target->index > i)
			{
				target->owner = group_ref;
				target->index = 0;
			}
			return true;
		}

		if (uph_mixer_find_drop_in_list(target, mouse_x, track->subtracks, group_ref, dragged, last_box))
			return true;
	}

	return false;
}

static Uph_MixerDropTarget uph_mixer_find_drop_target(float mouse_x, Naui_List(Uph_TrackPtr) dragged)
{
	Uph_MixerDropTarget target = { 0 };
	Leaf_BoundingBox last_box = { 0 };

	if (uph_mixer_find_drop_in_list(&target, mouse_x, uph_state.project.tracks, uph_action_track_ref_root(), dragged, &last_box))
		return target;

	if (last_box.width > 0.0f)
	{
		target = (Uph_MixerDropTarget){
			.owner = uph_action_track_ref_root(),
			.index = (uint32_t)naui_list_len(uph_state.project.tracks),
			.line_x = last_box.x + last_box.width,
			.line_y = last_box.y,
			.line_height = last_box.height,
			.valid = true
		};
	}
	return target;
}

static Naui_List(Uph_TrackPtr) uph_mixer_drag_tracks(Uph_Track *source)
{
	Naui_List(Uph_TrackPtr) tracks = NULL;

	if (uph_resources_mixer_track_selected(source))
	{
		for (uint32_t i = 0; i < naui_list_len(uph_state.shared.selected_mixer_tracks); i++)
			naui_list_push(tracks, uph_state.shared.selected_mixer_tracks[i]);
	}
	else
	{
		naui_list_push(tracks, source);
	}

	return tracks;
}

static void uph_mixer_update_deselect(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	if (uph_ui_any_widget_hovered())
		state->deselect_on_release = NULL;
	if (!state->deselect_on_release || !naui_mouse_released(NAUI_MOUSE_LEFT))
		return;

	if (!state->drag.active && uph_mixer_selected_strip() == state->deselect_on_release)
		uph_resources_clear_mixer_selection();
	state->deselect_on_release = NULL;
}

static void uph_mixer_update_drag(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	uph_mixer_update_deselect();
	if (!state->drag.pending && !state->drag.active)
		return;

	Uph_Track *source = uph_action_track_resolve(state->drag.source);
	if (!source || naui_key_pressed(NAUI_KEY_ESCAPE))
	{
		state->drag = (Uph_MixerDrag){ 0 };
		return;
	}

	const Naui_Vec2 mouse = { (float)naui_mouse_x(), (float)naui_mouse_y() };
	const bool mouse_down = naui_mouse_down(NAUI_MOUSE_LEFT);

	if (state->drag.pending)
	{
		if (!mouse_down)
		{
			if (state->drag.select_on_release)
				uph_resources_select_mixer_track(source);

			state->drag = (Uph_MixerDrag){ 0 };
			return;
		}

		const float dx = mouse.x - state->drag.press_position.x;
		const float dy = mouse.y - state->drag.press_position.y;
		const int32_t threshold = NAUI_DPI(UPH_MIXER_DRAG_THRESHOLD);
		if (dx * dx + dy * dy < threshold * threshold)
			return;

		state->drag.pending = false;
		state->drag.active = true;
	}

	Naui_List(Uph_TrackPtr) dragged = uph_mixer_drag_tracks(source);

	const Uph_MixerDropTarget target = naui_panel_is_hovered(uph_state.panels.mixer) ?
		uph_mixer_find_drop_target(mouse.x, dragged) : (Uph_MixerDropTarget){ 0 };

	if (!mouse_down)
	{
		if (target.valid)
		{
			naui_list_free(state->pending_move.tracks);
			state->pending_move = (Uph_MixerPendingMove){
				.tracks = dragged,
				.dest_group = target.owner.depth == 0 ? NULL : uph_action_track_resolve(target.owner),
				.dest_index = target.index
			};
		}
		else naui_list_free(dragged);
		state->drag = (Uph_MixerDrag){ 0 };
		return;
	}

	const uint32_t carried = uph_resources_count_movable_tracks(dragged);
	naui_list_free(dragged);

	char label[256];
	if (carried > 1)
		snprintf(label, sizeof(label), "%s +%u", source->name.data, carried - 1);
	else
		snprintf(label, sizeof(label), "%s", source->name.data);

	naui_set_cursor(NAUI_CURSOR_HAND);

	if (target.valid)
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(3)), .height = LEAF_SIZE_FIXED(target.line_height) },
			.color = uph_state.colors.ui_slider_fill,
			.floating = { .offset = { .x = target.line_x - NAUI_DPI(1.5f), .y = target.line_y } },
			.positioning = LEAF_POSITIONING_FLOATING_TO_ROOT
		});
	}

	leaf({
		.padding = LEAF_PADDING_AXES(NAUI_DPI(8), NAUI_DPI(4)),
		.color = uph_state.colors.ui_dropdown_bg,
		.floating = { .offset = { .x = mouse.x + NAUI_DPI(12), .y = mouse.y + NAUI_DPI(12) } },
		.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_UI_FRAME_ROUNDING), LEAF_CORNER_ALL),
		.positioning = LEAF_POSITIONING_FLOATING_TO_ROOT
	})
	{
		leaf_text(label, {
			.color = uph_state.colors.ui_text,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE))
		});
	}
}

static void uph_mixer_apply_pending_move(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	Uph_MixerPendingMove *move = &state->pending_move;
	if (!move->tracks)
		return;

	Naui_List(Uph_TrackPtr) moved = NULL;
	if (uph_resources_move_tracks(move->tracks, move->dest_group, move->dest_index, &moved))
	{
		naui_list_clear(uph_state.shared.selected_mixer_tracks);
		uph_state.shared.selected_mixer_master = false;
		for (uint32_t i = 0; i < naui_list_len(moved); i++)
			naui_list_push(uph_state.shared.selected_mixer_tracks, moved[i]);
		if (!uph_resources_mixer_track_selected(uph_state.shared.current_mixer_track))
			uph_state.shared.current_mixer_track = moved[naui_list_len(moved) - 1];
	}
	naui_list_free(moved);
	naui_list_free(move->tracks);
	*move = (Uph_MixerPendingMove){ 0 };
}

static float uph_mixer_min_meter_height(const Uph_Track *track, float current)
{
	if (track->type == UPH_RESOURCE_AUTOMATION || track->type == UPH_RESOURCE_MASTER)
		return current;

	const Leaf_BoundingBox box = leaf_get_bounding_box(leaf_id_indexed("uph_mixer_meter", (uint64_t)track));
	if (box.width > 0.0f && box.height > 0.0f)
		current = NAUI_MIN(current, box.height);

	if (track->type == UPH_RESOURCE_GROUP && !(track->state & UPH_TRACK_MIXER_COLLAPSED))
	{
		for (uint32_t i = 0; i < naui_list_len(track->subtracks); i++)
			current = uph_mixer_min_meter_height(&track->subtracks[i], current);
	}
	return current;
}

static void uph_mixer_reveal_selected_strip(Leaf_ID scroll_id)
{
	Uph_MixerState *state = &uph__mixer_state;
	const Uph_Track *strip = uph_mixer_selected_strip();
	if (strip != state->revealed_strip)
	{
		state->revealed_strip = strip;
		state->reveal_settle_frames = UPH_MIXER_REVEAL_SETTLE_FRAMES;
	}

	if (!strip || strip->type == UPH_RESOURCE_MASTER || state->reveal_settle_frames == 0)
		return;

	if (state->visual.effect_panel >= 1.0f)
		state->reveal_settle_frames--;

	const Leaf_BoundingBox strip_box = leaf_get_bounding_box(leaf_id_indexed("uph_mixer_track", (uint64_t)strip));
	const Leaf_BoundingBox viewport_box = leaf_get_bounding_box((Leaf_ID){ .value = scroll_id.value + 2 });
	if (strip_box.width <= 0.0f || viewport_box.width <= 0.0f)
		return;

	const float overflow_right = (strip_box.x + strip_box.width) - (viewport_box.x + viewport_box.width);
	if (overflow_right > 0.0f)
		state->scroll.x += overflow_right;
	else if (strip_box.x < viewport_box.x)
		state->scroll.x -= viewport_box.x - strip_box.x;
}

static void uph_mixer_on_update(void)
{
	Uph_MixerState *state = &uph__mixer_state;
	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_ALL(NAUI_DPI(UPH_MIXER_STRIP_INSET)),
		.color = uph_state.colors.panel_body_bg,
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		state->strip_hovered = false;

        const Leaf_BoundingBox last_content = leaf_get_bounding_box((Leaf_ID){ .value = leaf_id("uph_mixer_scrollbar").value + 1 });
        float min_meter = FLT_MAX;
        for (uint32_t i = 0; i < naui_list_len(uph_state.project.tracks); i++)
            min_meter = uph_mixer_min_meter_height(&uph_state.project.tracks[i], min_meter);

        float required_height = 0.0f;
        if (min_meter < FLT_MAX && last_content.height > 0.0f)
            required_height = floorf(last_content.height - min_meter + NAUI_DPI(UPH_MIXER_METER_SCROLL_HEIGHT) + 0.5f);

        Uph_UIMenuID context_menu = uph_ui_context_menu(leaf_id("uph_mixer_strip_menu"));
        state->color_menu = uph_ui_context_menu_custom(leaf_id("uph_mixer_color_menu"), uph_mixer_render_color_menu);

        Uph_Track *master = uph_resources_master_track();
        if (master)
        {
            uph_mixer_render_strip_body(master, context_menu);
            leaf({ .size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_MIXER_STRIP_INSET)), .height = LEAF_SIZE_FULL } });
        }

        uph_mixer_reveal_selected_strip(leaf_id("uph_mixer_scrollbar"));
        Uph_UIScrollArea scroll_area = uph_ui_begin_scroll_area(
            &state->scroll.x,
            &state->scroll.y,
            required_height,
            leaf_id("uph_mixer_scrollbar")
        );

        leaf({
            .size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
            .direction = LEAF_DIRECTION_HORIZONTAL
        })
        {
            state->visual.settled_x = 0.0f;
            for (uint32_t i = 0; i < naui_list_len(uph_state.project.tracks); i++)
                uph_mixer_render_strip(&uph_state.project.tracks[i], context_menu, 0.0f);
        }
        uph_mixer_update_drag();
        uph_ui_end_scroll_area(&scroll_area);

		if (naui_any_mouse_pressed() && !state->strip_hovered && !uph_ui_any_menu_open())
		{
			const bool empty_space_clicked = naui_mouse_pressed(NAUI_MOUSE_LEFT)
				&& naui_panel_is_hovered(naui_panel_current())
				&& !leaf_hovered(leaf_id("uph_mixer_effect_panel"))
				&& !leaf_hovered(scroll_area.handle_x_id)
				&& !leaf_hovered(scroll_area.handle_y_id);

			if (empty_space_clicked)
				uph_resources_clear_mixer_selection();
			else
				uph_resources_collapse_mixer_selection();
		}

		if (naui_panel_focused() == naui_panel_current() && !uph_ui_any_textfield_active() && !uph_ui_any_menu_open()
			&& naui_keybind_pressed(uph_state.settings.keybinds.deselect))
			uph_resources_clear_mixer_selection();

		if (uph_state.shared.selected_mixer_master)
		{
			if (uph_ui_menu_item(context_menu, NAUI_TR("automation.menu.automate"), leaf_id("uph_mixer_automate_master")))
				uph_song_timeline_open_automation_list(master);

			if (uph_song_timeline_can_automate_last_touched(master) &&
				uph_ui_menu_item(context_menu, NAUI_TR("automation.menu.automate_last"), leaf_id("uph_mixer_automate_last_master")))
				uph_song_timeline_automate_last_touched(master);
		}

		if (!uph_state.shared.selected_mixer_master && uph_state.shared.current_mixer_track)
		{
			Uph_Track *current = uph_state.shared.current_mixer_track;

			if (uph_resources_count_groupable_tracks(uph_state.shared.selected_mixer_tracks) >= 1 &&
				uph_ui_menu_item(context_menu, NAUI_TR("song_timeline.menu.group"), leaf_id("uph_mixer_group_tracks")))
			{
				state->rename_track = NULL;
				Uph_Track *group = uph_resources_group_tracks(uph_state.shared.selected_mixer_tracks, NAUI_TR("song_timeline.menu.group.title"), current->color_index);
				if (group)
					uph_resources_select_mixer_track(group);
			}
			else if (current->type == UPH_RESOURCE_GROUP &&
				uph_ui_menu_item(context_menu, NAUI_TR("song_timeline.menu.ungroup"), leaf_id("uph_mixer_ungroup_tracks")))
			{
				state->rename_track = NULL;
				Naui_List(Uph_TrackPtr) children = NULL;
				if (uph_resources_ungroup_track(current, &children))
				{
					uph_resources_clear_mixer_selection();
					for (uint32_t i = 0; i < naui_list_len(children); i++)
						uph_resources_toggle_mixer_track(children[i]);
				}
				naui_list_free(children);
			}
			else
			{
				if (uph_ui_menu_item(context_menu, NAUI_TR("song_timeline.menu.rename"), leaf_id("uph_mixer_rename_track")))
					uph_mixer_begin_rename(current);

				if (uph_ui_menu_item(context_menu, NAUI_TR("song_timeline.track.color"), leaf_id("uph_mixer_color_track")))
					uph_mixer_open_color_menu(current);

				if (uph_ui_menu_item(context_menu, NAUI_TR("automation.menu.automate"), leaf_id("uph_mixer_automate_track")))
					uph_song_timeline_open_automation_list(current);

				if (uph_song_timeline_can_automate_last_touched(current) &&
					uph_ui_menu_item(context_menu, NAUI_TR("automation.menu.automate_last"), leaf_id("uph_mixer_automate_last_track")))
					uph_song_timeline_automate_last_touched(current);

				if (uph_ui_menu_item(context_menu, NAUI_TR("song_timeline.menu.remove"), leaf_id("uph_mixer_remove_track")))
				{
					state->rename_track = NULL;
					uph_resources_delete_tracks(uph_state.shared.selected_mixer_tracks);
				}
			}
		}

		uph_mixer_render_effect_panel();
		uph__mixer_update_effect_drag();
	}
}