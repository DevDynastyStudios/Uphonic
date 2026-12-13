#define UPH_TIMELINE_BLOCK_ROUNDING         3
#define UPH_SONG_TIMELINE_CLICK_THRESHOLD 3

typedef struct
{
	Uph_ResourceType type;
	Uph_ResourceIndex index;
}
Uph_DragResource;

static bool uph__song_timeline_block_hover_box(Leaf_BoundingBox bbox, const Uph_TimelineBlock *block, float title_height, Naui_Vec4 *out)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const float block_left = bbox.x + state->zoom.x * block->start_beat - state->scroll.x;
	const float block_right = block_left + state->zoom.x * block->length_beats;

	const float clamped_left = fmaxf(bbox.x, block_left);
	const float clamped_right = fminf(bbox.x + bbox.width, block_right);

	if (clamped_right <= clamped_left)
		return false;

	*out = (Naui_Vec4){
		clamped_left,
		bbox.y,
		clamped_right - clamped_left,
		block->type == UPH_RESOURCE_AUTOMATION ? title_height : bbox.height
	};
	return true;
}

static int32_t uph__song_timeline_hovered_selected_block(Leaf_BoundingBox bbox, Naui_List(Uph_TimelineBlock) blocks, float title_height)
{
	const Naui_Vec2 mouse = { (float)naui_mouse_x(), (float)naui_mouse_y() };
	for (uint32_t i = 0; i < (uint32_t)naui_list_len(blocks); i++)
	{
		Naui_Vec4 hover_box;
		if (blocks[i].selected && uph__song_timeline_block_hover_box(bbox, &blocks[i], title_height, &hover_box) && uph_song_timeline_vec4_contains_vec2(hover_box, mouse))
			return (int32_t)i;
	}
	return -1;
}

static void uph__song_timeline_update_track_timeline_drag(Leaf_BoundingBox bbox, Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	Uph_DraggingBlockState *drag = &state->drag;
	Uph_AutomationEditState *automation_edit = &state->automation_edit;
	Naui_List(Uph_TimelineBlock) blocks = track->blocks;
	const float zoom_x = state->zoom.x;
	const float scroll_x = state->scroll.x;

	const int32_t title_padding = NAUI_DPI(2);
	const int32_t font_size = NAUI_DPI(13);
	const float title_height = font_size + title_padding * 2.0f;

	if (automation_edit->dragging_point_index >= 0 && automation_edit->track == track)
	{
		const uint32_t i = automation_edit->block_index;
		if (i >= (uint32_t)naui_list_len(blocks))
		{
			automation_edit->dragging_point_index = -1;
			automation_edit->creating = false;
			return;
		}

		const float block_left = bbox.x + zoom_x * blocks[i].start_beat - scroll_x;

		Naui_Vec2 automation_pos = { block_left, bbox.y + title_height };
		Naui_Vec2 automation_size = { zoom_x * blocks[i].length_beats, bbox.height - title_height };

		uph_song_timeline_update_automation_point_drag(
			automation_pos,
			automation_size,
			track,
			i,
			blocks[i].start_offset,
			blocks[i].resource_index
		);
		automation_edit->active = true;
		return;
	}

	state->block_menu.view_width = bbox.width;

	if (!state->tracks_hovered)
		return;

	const int32_t preferred_block = drag->active ? -1 : uph__song_timeline_hovered_selected_block(bbox, blocks, title_height);

	for (uint32_t i = 0; i < (uint32_t)naui_list_len(blocks); i++)
	{
		bool is_dragging_this_block =
			drag->active &&
			drag->track == track &&
			drag->block_index == i;

		if (is_dragging_this_block)
		{
			const int32_t threshold = NAUI_DPI(UPH_SONG_TIMELINE_CLICK_THRESHOLD);
			if (fabsf((float)naui_mouse_x() - drag->initial_mouse.x) > threshold || fabsf((float)naui_mouse_y() - drag->initial_mouse.y) > threshold)
				drag->moved = true;

			double mouse_beat = ((double)naui_mouse_x() - bbox.x + scroll_x) / zoom_x;

			if (drag->mode == UPH_BLOCK_INTERACTION_MOVE)
			{
				blocks[i].start_beat = fmax(0.0, uph_snap_beat_floor(mouse_beat + drag->initial_drag_beat_offset, state->snap_resolution, state->zoom.x));
				naui_set_cursor(NAUI_CURSOR_HAND);
			}
			else if (drag->mode == UPH_BLOCK_INTERACTION_RESIZE_LEFT)
			{
				const double division = uph_snap_division(state->snap_resolution, state->zoom.x);
				double new_start = uph_snap_beat_round(mouse_beat, state->snap_resolution, state->zoom.x);
				double end_beat = drag->initial_start_beat + drag->initial_length_beats;

				const Uph_TimelineBlock initial = {
					.type = blocks[i].type,
					.resource_index = blocks[i].resource_index,
					.start_beat = drag->initial_start_beat,
					.start_offset = drag->initial_start_offset
				};
				new_start = fmax(new_start, uph_block_earliest_start(&initial));
				new_start = fmin(new_start, end_beat - division);

				blocks[i].start_beat = new_start;
				blocks[i].length_beats = end_beat - new_start;
				blocks[i].start_offset = uph_block_trimmed_offset(&initial, new_start);
				
				uph_state.shared.song_timeline_current_block_length = blocks[i].length_beats;
				uph_state.shared.song_timeline_current_block_start_offset = blocks[i].start_offset;
				uph_state.shared.current_pattern_updated = false;

				naui_set_cursor(NAUI_CURSOR_RESIZE_EW);
			}
			else if (drag->mode == UPH_BLOCK_INTERACTION_RESIZE_RIGHT)
			{
				const double division = uph_snap_division(state->snap_resolution, state->zoom.x);
				double raw_length = mouse_beat - blocks[i].start_beat;
				double snapped_end = uph_snap_beat_round(blocks[i].start_beat + raw_length, state->snap_resolution, state->zoom.x);
				double new_length = snapped_end - blocks[i].start_beat;
				new_length = fmax(division, new_length);
				blocks[i].length_beats = new_length;

				uph_state.shared.song_timeline_current_block_length = blocks[i].length_beats;
				uph_state.shared.song_timeline_current_block_start_offset = blocks[i].start_offset;
				uph_state.shared.current_pattern_updated = false;

				naui_set_cursor(NAUI_CURSOR_RESIZE_EW);
			}

			if (drag->group)
				uph_song_timeline_apply_group_drag(&blocks[i]);

			return;
		}

		if (!drag->active)
		{
			if (preferred_block >= 0 && (int32_t)i != preferred_block)
				continue;

			const float block_left = bbox.x + zoom_x * blocks[i].start_beat - scroll_x;

			Naui_Vec4 hover_box;
			if (!uph__song_timeline_block_hover_box(bbox, &blocks[i], title_height, &hover_box))
				continue;

			const Naui_Vec2 mouse = { (float)naui_mouse_x(), (float)naui_mouse_y() };
			const bool in_hover_box = uph_song_timeline_vec4_contains_vec2(hover_box, mouse);
			const Uph_BlockInteractionMode hover_mode = uph_song_timeline_classify_hover(hover_box, mouse.x);
			const bool resize_hovered = in_hover_box && hover_mode != UPH_BLOCK_INTERACTION_MOVE;

			Naui_Vec4 menu_button;
			if (!resize_hovered && uph_song_timeline_block_menu_button_rect(block_left, zoom_x * (float)blocks[i].length_beats, bbox.x, bbox.x + bbox.width, &menu_button))
			{
				menu_button.y += bbox.y;
				if (uph_song_timeline_vec4_contains_vec2(menu_button, mouse))
				{
					state->block_menu.next_hover = (Uph_BlockMenuHover){ .track = track, .block_index = i, .button_hovered = true, .active = true };
					state->hovered_block.block_index = i;
					state->hovered_block.track = track;
					state->hovered_block.active = true;
					naui_set_cursor(NAUI_CURSOR_HAND);

					if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
						uph_song_timeline_request_block_menu(track, i);
					continue;
				}
			}

			if (in_hover_box)
			{
				if (!resize_hovered && !state->block_menu.next_hover.button_hovered)
					state->block_menu.next_hover = (Uph_BlockMenuHover){ .track = track, .block_index = i, .active = true };

				if (state->current_action_mode == UPH_ACTION_SELECT || state->current_action_mode == UPH_ACTION_DRAW)
				{
					if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
					{
						const double grab_beat = ((double)naui_mouse_x() - bbox.x + scroll_x) / zoom_x;
						uph_song_timeline_begin_block_drag(track, i, hover_mode, grab_beat);
					}

					naui_set_cursor(hover_mode == UPH_BLOCK_INTERACTION_MOVE ? NAUI_CURSOR_HAND : NAUI_CURSOR_RESIZE_EW);
				}
				state->hovered_block.block_index = i;
				state->hovered_block.track = track;
				state->hovered_block.active = true;
			}
			else if (blocks[i].type == UPH_RESOURCE_AUTOMATION)
			{
				hover_box.y += title_height;
				hover_box.w = bbox.height - title_height;

				if (uph_song_timeline_vec4_contains_vec2(hover_box, (Naui_Vec2) { (float)naui_mouse_x(), (float)naui_mouse_y() }))
				{
					Naui_Vec2 automation_pos = { block_left, bbox.y + title_height };
					Naui_Vec2 automation_size = { zoom_x * blocks[i].length_beats, bbox.height - title_height };

					uph_song_timeline_update_automation_point_drag(
						automation_pos,
						automation_size,
						track,
						i,
						blocks[i].start_offset,
						blocks[i].resource_index
					);
					automation_edit->active = true;
				}
			}
		}
	}
}

static bool uph__song_timeline_drop_compatible(const Uph_Track *track, Uph_ResourceType type)
{
	if (type == UPH_RESOURCE_AUTOMATION)
		return track->type == UPH_RESOURCE_AUTOMATION;

	return track->type == UPH_RESOURCE_NONE || track->type == type;
}

static void uph__song_timeline_emit_rejected_block(Leaf_BoundingBox bbox, double start_beat, double length_beats)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const Leaf_Color error = uph_state.colors.panel_close_hovered_bg;
	const float zoom = state->zoom.x;
	const Naui_Vec2 position = { bbox.x + (float)start_beat * zoom - state->scroll.x, bbox.y + 1.0f };
	const Naui_Vec2 size = { length_beats > 0.0 ? (float)length_beats * zoom : NAUI_DPI(8), bbox.height - 2.0f };
	const int32_t rounding = NAUI_DPI(UPH_TIMELINE_BLOCK_ROUNDING);

	uph_particle_emit(&state->particles, &(Uph_Particle){
		.position = { bbox.x, bbox.y },
		.size = { bbox.width, bbox.height },
		.color = leaf_rgba(error.r, error.g, error.b, 40),
		.duration = 0.6f / NAUI_UI_ANIM_SPEED,
		.shape = UPH_PARTICLE_RECT
	});
	uph_particle_emit(&state->particles, &(Uph_Particle){
		.position = position,
		.size = size,
		.color = leaf_rgba(error.r, error.g, error.b, 140),
		.duration = 0.6f / NAUI_UI_ANIM_SPEED,
		.rounding = rounding,
		.shape = UPH_PARTICLE_RECT
	});
	if (naui_app_animations_enabled())
		uph_particle_emit_shockwave(&state->particles, position, size, leaf_rgba(error.r, error.g, error.b, 255), rounding);
}

static bool uph__song_timeline_draw_resource_ready(void)
{
	const Uph_ResourceType type = uph_state.shared.selected_resource.type;
	if (type == UPH_RESOURCE_NONE)
		return false;

	if (type == UPH_RESOURCE_SAMPLE && !uph_state.project.samples)
		return false;

	if (type == UPH_RESOURCE_PATTERN && !uph_state.project.midi_patterns)
		return false;

	return true;
}

void uph_song_timeline_cancel_erase(void)
{
	Uph_BlockEraseState *erase = &uph__song_timeline_state.erase;
	naui_list_free(erase->erased);
	erase->erased = NULL;
	erase->active = false;
}

void uph_song_timeline_update_erase(void)
{
	Uph_BlockEraseState *erase = &uph__song_timeline_state.erase;
	if (!erase->active)
		return;

	if (naui_mouse_down(NAUI_MOUSE_RIGHT))
	{
		erase->last_mouse = erase->mouse;
		erase->mouse = (Naui_Vec2){ (float)naui_mouse_x(), (float)naui_mouse_y() };
		return;
	}

	if (naui_list_len(erase->erased) > 0 && naui_action_get_revision() == erase->revision)
		uph_block_commit_erased(erase->erased);

	uph_song_timeline_cancel_erase();
}

static void uph__song_timeline_begin_erase(Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	Uph_BlockEraseState *erase = &state->erase;
	erase->active = true;
	erase->revision = naui_action_get_revision();
	erase->mouse = (Naui_Vec2){ (float)naui_mouse_x(), (float)naui_mouse_y() };
	erase->last_mouse = erase->mouse;

	if (state->hovered_block.active && state->hovered_block.track == track)
		uph_block_take_live(track, uph_action_track_ref(track), state->hovered_block.block_index, &erase->erased);
	else
		uph_block_select_all(false);
}

static void uph__song_timeline_clear_block_hover(void)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	state->hovered_block.active = false;
	state->block_menu.next_hover = (Uph_BlockMenuHover){ 0 };
}

static void uph__song_timeline_erase_along(Leaf_BoundingBox bbox, Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	Uph_BlockEraseState *erase = &state->erase;
	if (erase->mouse.x == erase->last_mouse.x && erase->mouse.y == erase->last_mouse.y)
		return;

	const Leaf_BoundingBox view = state->panel_bounding_box;
	const float title_height = NAUI_DPI(13) + NAUI_DPI(2) * 2.0f;
	const Uph_ActionTrackRef ref = uph_action_track_ref(track);

	for (uint32_t i = (uint32_t)naui_list_len(track->blocks); i > 0; i--)
	{
		Naui_Vec4 box;
		if (!uph__song_timeline_block_hover_box(bbox, &track->blocks[i - 1], title_height, &box))
			continue;

		const float top = fmaxf(box.y, view.y);
		const float bottom = fminf(box.y + box.w, view.y + view.height);
		if (top >= bottom)
			continue;

		if (uph_song_timeline_segment_hits_box(erase->last_mouse, erase->mouse, box.x, top, box.x + box.z, bottom))
			uph_block_take_live(track, ref, i - 1, &erase->erased);
	}
}

static void uph_song_timeline_update_track_action_input(Leaf_BoundingBox bbox, Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	if (!state->tracks_hovered)
		return;

	if (state->erase.active)
	{
		uph__song_timeline_erase_along(bbox, track);
		uph__song_timeline_clear_block_hover();
		return;
	}

	if (state->automation_edit.active)
		return;

	const Uph_BlockMenuHover *menu_hover = &state->block_menu.next_hover;
	if (menu_hover->button_hovered && menu_hover->track == track)
		return;

	const bool mouse_over_track = uph_song_timeline_vec4_contains_vec2(
		(Naui_Vec4){ bbox.x, bbox.y, bbox.width, bbox.height },
		(Naui_Vec2){ (float)naui_mouse_x(), (float)naui_mouse_y() }
	);

	if (naui_mouse_pressed(NAUI_MOUSE_RIGHT) && mouse_over_track && !state->drag.active && !state->marquee.active)
	{
		uph__song_timeline_begin_erase(track);
		uph__song_timeline_clear_block_hover();
		return;
	}

	const Uph_ActionMode tool = uph_song_timeline_tool();
	if (tool != UPH_ACTION_SELECT && naui_mouse_pressed(NAUI_MOUSE_LEFT) && mouse_over_track && !state->hovered_block.active && !state->drag.active)
		uph_block_select_all(false);

	if (tool == UPH_ACTION_SELECT)
	{
		if (naui_mouse_pressed(NAUI_MOUSE_LEFT) && mouse_over_track && !state->hovered_block.active && !state->drag.active)
		{
			Uph_MarqueeState *marquee = &state->marquee;
			marquee->active = true;
			marquee->start_beat = ((double)naui_mouse_x() - bbox.x + state->scroll.x) / state->zoom.x;
			marquee->start_content_y = (float)naui_mouse_y() - state->panel_bounding_box.y + state->scroll.y;
			uph_block_select_all(false);
		}
	}
	else if (tool == UPH_ACTION_DRAW)
	{
		if (!uph__song_timeline_draw_resource_ready())
			return;

		if (!naui_mouse_pressed(NAUI_MOUSE_LEFT) || state->hovered_block.active || !mouse_over_track)
			return;

		const float beat = (naui_mouse_x() - bbox.x + state->scroll.x) / state->zoom.x;
		if (!uph__song_timeline_drop_compatible(track, uph_state.shared.selected_resource.type))
		{
			uph__song_timeline_emit_rejected_block(bbox, uph_snap_beat_floor(fmax(beat, 0.0), state->snap_resolution, state->zoom.x), uph_state.shared.song_timeline_current_block_length);
			return;
		}

		uph_block_select_all(false);
		naui_list_free(state->drag.group_blocks);

		state->drag.group_blocks = NULL;
		state->drag.active = true;
		state->drag.creating = true;
		state->drag.group = false;
		state->drag.additive = false;
		state->drag.select_tool = false;
		state->drag.group_row_offset = 0;
		state->drag.block_index = naui_list_len(track->blocks);
		state->drag.track = track;
		state->drag.mode = UPH_BLOCK_INTERACTION_MOVE;
		state->drag.initial_drag_beat_offset = 0.0;
		Uph_TimelineBlock created = uph_song_timeline_block_create(uph_snap_beat_floor(beat, state->snap_resolution, state->zoom.x), uph_state.shared.selected_resource.index, uph_state.shared.selected_resource.type);
		created.selected = true;
		naui_list_push(track->blocks, created);
		uph_midi_editor_set_ghost_anchor(track, state->drag.block_index);

		if (track->type == UPH_RESOURCE_NONE)
			track->type = uph_state.shared.selected_resource.type;
	}
	else if (tool == UPH_ACTION_CUT)
	{
		if (naui_mouse_pressed(NAUI_MOUSE_LEFT) && state->hovered_block.active && state->hovered_block.track == track)
		{
			const uint32_t block_index = state->hovered_block.block_index;
			const double mouse_beat = ((double)naui_mouse_x() - bbox.x + state->scroll.x) / state->zoom.x;
			const double cut_beat = uph_snap_beat_round(mouse_beat, state->snap_resolution, state->zoom.x);
			uph_block_cut(uph_action_track_ref(track), block_index, cut_beat, uph_snap_division(state->snap_resolution, state->zoom.x));
		}
	}
}

static void uph__song_timeline_update_marquee(Leaf_BoundingBox bbox, Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const Uph_MarqueeState *marquee = &state->marquee;
	if (!marquee->active)
		return;

	const float zoom_x = state->zoom.x;
	const float scroll_x = state->scroll.x;

	const float corner_x = bbox.x + (float)(marquee->start_beat * zoom_x) - scroll_x;
	const float corner_y = state->panel_bounding_box.y - state->scroll.y + marquee->start_content_y;

	const float left = fminf(corner_x, (float)naui_mouse_x());
	const float right = fmaxf(corner_x, (float)naui_mouse_x());
	const float top = fminf(corner_y, (float)naui_mouse_y());
	const float bottom = fmaxf(corner_y, (float)naui_mouse_y());
	const bool row_touched = bbox.y < bottom && bbox.y + bbox.height > top;

	for (uint32_t i = 0; i < (uint32_t)naui_list_len(track->blocks); i++)
	{
		Uph_TimelineBlock *block = &track->blocks[i];
		const float block_left = bbox.x + (float)(block->start_beat * zoom_x) - scroll_x;
		const float block_right = block_left + (float)(block->length_beats * zoom_x);
		block->selected = row_touched && block_left < right && block_right > left;
	}
}

static bool uph__song_timeline_resource_valid(const Uph_DragResource *resource)
{
	if (resource->type == UPH_RESOURCE_PATTERN)
		return resource->index < (uint32_t)naui_list_len(uph_state.project.midi_patterns);

	if (resource->type == UPH_RESOURCE_SAMPLE)
		return resource->index < (uint32_t)naui_list_len(uph_state.project.samples);

	if (resource->type == UPH_RESOURCE_AUTOMATION)
		return resource->index < (uint32_t)naui_list_len(uph_state.project.automations);

	return false;
}

static double uph__song_timeline_resource_length(const Uph_DragResource *resource, double start_beat)
{
	if (resource->type == UPH_RESOURCE_PATTERN)
		return uph_calculate_pattern_length(&uph_state.project.midi_patterns[resource->index]);

	if (resource->type == UPH_RESOURCE_AUTOMATION)
		return uph_calculate_automation_length(&uph_state.project.automations[resource->index]);

	const Uph_Sample *sample = &uph_state.project.samples[resource->index];
	if (sample->data_index >= (uint32_t)naui_list_len(uph_state.project.sample_data))
		return 0.0;

	const Uph_SampleData *data = &uph_state.project.sample_data[sample->data_index];
	return uph_sample_block_length_beats(sample, data, start_beat);
}

static double uph__song_timeline_drop_beat(Leaf_BoundingBox bbox)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const double beat = ((double)naui_mouse_x() - bbox.x + state->scroll.x) / state->zoom.x;
	return uph_snap_beat_floor(fmax(beat, 0.0), state->snap_resolution, state->zoom.x);
}

typedef struct
{
	Uph_ActionTrackRef track;
	double start_beat;
	bool new_track;
}
Uph_SongTimelineSampleDrop;

static Uph_TimelineBlock uph__song_timeline_dropped_block_at(double start_beat, Uph_ResourceType type, Uph_ResourceIndex index)
{
	uph_state.shared.selected_resource = (Uph_SelectedResourceState){ .type = type, .index = index };
	uph_action_refresh_block_defaults();
	uph_block_select_all(false);

	Uph_TimelineBlock block = uph_song_timeline_block_create(start_beat, index, type);
	block.selected = true;
	if (type == UPH_RESOURCE_SAMPLE)
	{
		const Uph_DragResource resource = { .type = type, .index = index };
		block.length_beats = uph__song_timeline_resource_length(&resource, start_beat);
		uph_state.shared.song_timeline_current_block_length = block.length_beats;
	}
	return block;
}

static Uph_TimelineBlock uph__song_timeline_dropped_block(Leaf_BoundingBox bbox, Uph_ResourceType type, Uph_ResourceIndex index)
{
	return uph__song_timeline_dropped_block_at(uph__song_timeline_drop_beat(bbox), type, index);
}

static void uph__song_timeline_place_block_at(double start_beat, Uph_Track *track, Uph_ResourceType type, Uph_ResourceIndex index)
{
	Uph_ActionBlockCreate data = {
		.track = uph_action_track_ref(track),
		.block_index = (uint32_t)naui_list_len(track->blocks),
		.block = uph__song_timeline_dropped_block_at(start_beat, type, index)
	};
	naui_action_execute_stack(UPH_ACTION_BLOCK_CREATE, data);
}

static void uph__song_timeline_place_dropped_block(Leaf_BoundingBox bbox, Uph_Track *track, Uph_ResourceType type, Uph_ResourceIndex index)
{
	uph__song_timeline_place_block_at(uph__song_timeline_drop_beat(bbox), track, type, index);
}

static void uph__song_timeline_place_in_new_track_at(double start_beat, Uph_ResourceType type, Uph_ResourceIndex index)
{
	const Uph_TimelineBlock block = uph__song_timeline_dropped_block_at(start_beat, type, index);
	const Uph_ActionTrackRef track_ref = uph_action_track_ref_top((uint32_t)naui_list_len(uph_state.project.tracks));

	naui_action_group_start(UPH_ACTION_BLOCKS_NEW_TRACK_GROUP);
	naui_action_execute_stack(UPH_ACTION_TRACK_CREATE, (Uph_ActionTrackCreate){0});
	if (uph_action_track_resolve(track_ref))
	{
		Uph_ActionBlockCreate data = { .track = track_ref, .block_index = 0, .block = block };
		naui_action_execute_stack(UPH_ACTION_BLOCK_CREATE, data);
	}
	naui_action_group_end();
}

static void uph__song_timeline_sample_loaded(bool loaded, Uph_ResourceIndex index, void *userdata)
{
	Uph_SongTimelineSampleDrop *drop = userdata;
	if (loaded && drop->new_track)
		uph__song_timeline_place_in_new_track_at(drop->start_beat, UPH_RESOURCE_SAMPLE, index);
	else if (loaded)
	{
		Uph_Track *track = uph_action_track_resolve(drop->track);
		if (track && uph__song_timeline_drop_compatible(track, UPH_RESOURCE_SAMPLE))
			uph__song_timeline_place_block_at(drop->start_beat, track, UPH_RESOURCE_SAMPLE, index);
	}

	free(drop);
}

static void uph__song_timeline_queue_sample_drop(const Naui_Path path, Uph_ActionTrackRef track, double start_beat, bool new_track)
{
	Uph_SongTimelineSampleDrop *drop = malloc(sizeof(Uph_SongTimelineSampleDrop));
	if (!drop)
		return;

	*drop = (Uph_SongTimelineSampleDrop){ .track = track, .start_beat = start_beat, .new_track = new_track };
	uph_sample_browser_add_to_project(path, uph__song_timeline_sample_loaded, drop);
}

static void uph__song_timeline_request_automation_drop(Uph_Track *parent, Uph_TimelineBlock block)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	state->pending_automation = (Uph_PendingAutomationDrop){
		.parent = uph_action_track_ref(parent),
		.block = block,
		.active = true
	};
	uph_state.shared.current_automation_list_track = parent;
	naui_panel_open(uph_state.panels.automation_list);
}

static bool uph__song_timeline_track_accepts_automation_lane(const Uph_Track *track)
{
	return track && track->type != UPH_RESOURCE_AUTOMATION && track->type != UPH_RESOURCE_GROUP;
}

static bool uph__song_timeline_drag_fits_new_tracks(const Uph_DraggingBlockState *drag)
{
	if (!drag->active || drag->mode != UPH_BLOCK_INTERACTION_MOVE || !drag->track || drag->block_index >= (uint32_t)naui_list_len(drag->track->blocks))
		return false;

	if (!drag->group)
		return drag->track->blocks[drag->block_index].type != UPH_RESOURCE_AUTOMATION;

	for (uint32_t k = 0; k < (uint32_t)naui_list_len(drag->group_blocks); k++)
	{
		if (drag->group_blocks[k].block.type == UPH_RESOURCE_AUTOMATION)
			return false;
	}

	return true;
}

static void uph__song_timeline_render_block_ghost(Leaf_BoundingBox bbox, double start_beat, double length_beats, Leaf_Color accent)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const float zoom = state->zoom.x;
	const float x = bbox.x + (float)start_beat * zoom - state->scroll.x;
	const float width = length_beats > 0.0 ? (float)length_beats * zoom : NAUI_DPI(2);

	naui_fill_rect((Naui_Vec2){ bbox.x, bbox.y }, (Naui_Vec2){ bbox.width, bbox.height }, leaf_rgba(accent.r, accent.g, accent.b, 24), 0, NAUI_CORNER_NONE);
	naui_fill_rect((Naui_Vec2){ x, bbox.y + 1.0f }, (Naui_Vec2){ width, bbox.height - 2.0f }, leaf_rgba(accent.r, accent.g, accent.b, 110), NAUI_DPI(UPH_UI_FRAME_ROUNDING), NAUI_CORNER_ALL);
}

static double uph__song_timeline_draw_ghost_length(void)
{
	const Uph_SelectedResourceState *selected = &uph_state.shared.selected_resource;
	const bool pattern_stale = uph_state.shared.current_pattern_updated && selected->type == UPH_RESOURCE_PATTERN;
	if (pattern_stale && selected->index < (uint32_t)naui_list_len(uph_state.project.midi_patterns))
		return uph_calculate_pattern_length(&uph_state.project.midi_patterns[selected->index]);

	return uph_state.shared.song_timeline_current_block_length;
}

static void uph__song_timeline_render_draw_ghost(Leaf_BoundingBox bbox, const Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	if (uph_song_timeline_tool() != UPH_ACTION_DRAW || !state->tracks_hovered)
		return;

	if (state->automation_edit.active || state->hovered_block.active || state->drag.active || state->marquee.active || state->playhead_drag.active)
		return;

	const Uph_BlockMenuHover *menu_hover = &state->block_menu.next_hover;
	if (menu_hover->button_hovered && menu_hover->track == track)
		return;

	if (!uph__song_timeline_draw_resource_ready() || uph_drag_hover(UPH_DRAG_TYPE_RESOURCE) || uph_drag_hover(UPH_DRAG_TYPE_SAMPLE_FILE))
		return;

	Leaf_Color fill = uph_state.colors.song_timeline_draw_ghost;
	Leaf_Color outline = uph_state.colors.song_timeline_draw_ghost_border;
	if (!uph__song_timeline_drop_compatible(track, uph_state.shared.selected_resource.type))
	{
		const Leaf_Color reject = uph_state.colors.panel_close_hovered_bg;
		fill = leaf_rgba(reject.r, reject.g, reject.b, fill.a);
		outline = leaf_rgba(reject.r, reject.g, reject.b, outline.a);
	}

	const float zoom = state->zoom.x;
	const double length_beats = uph__song_timeline_draw_ghost_length();
	const float x = bbox.x + (float)uph__song_timeline_drop_beat(bbox) * zoom - state->scroll.x;
	const float width = length_beats > 0.0 ? (float)length_beats * zoom : NAUI_DPI(2);
	const Naui_Vec2 position = { x, bbox.y + 1.0f };
	const Naui_Vec2 size = { width, bbox.height - 2.0f };
	const float rounding = NAUI_DPI(UPH_UI_FRAME_ROUNDING);

	naui_fill_rect(position, size, fill, rounding, NAUI_CORNER_ALL);
	naui_draw_rect(position, size, outline, NAUI_DPI(1), rounding, NAUI_CORNER_ALL, NAUI_SIDE_ALL);
}

static void uph__song_timeline_render_drop_preview(Leaf_BoundingBox bbox, double length_beats)
{
	uph__song_timeline_render_block_ghost(bbox, uph__song_timeline_drop_beat(bbox), length_beats, uph_state.colors.panel_tab_accent);
}

static void uph__song_timeline_render_rejected_drop_preview(Leaf_BoundingBox bbox, double length_beats)
{
	uph__song_timeline_render_block_ghost(bbox, uph__song_timeline_drop_beat(bbox), length_beats, uph_state.colors.panel_close_hovered_bg);
}

static bool uph__song_timeline_drop_accepted(const Uph_Track *track, Uph_ResourceType type)
{
	if (type == UPH_RESOURCE_AUTOMATION && uph__song_timeline_track_accepts_automation_lane(track))
		return true;

	return uph__song_timeline_drop_compatible(track, type);
}

static void uph__song_timeline_update_drop_target(Leaf_BoundingBox bbox, Uph_Track *track)
{
	if (!naui_panel_is_hovered(uph_state.panels.song_timeline))
		return;

	if (uph__song_timeline_drop_compatible(track, UPH_RESOURCE_SAMPLE))
	{
		if (uph_drag_hover(UPH_DRAG_TYPE_SAMPLE_FILE))
			uph__song_timeline_render_drop_preview(bbox, 0.0);

		const Naui_Path *file = uph_drag_drop(UPH_DRAG_TYPE_SAMPLE_FILE);
		if (file)
			uph__song_timeline_queue_sample_drop(*file, uph_action_track_ref(track), uph__song_timeline_drop_beat(bbox), false);
	}

	const Uph_DragResource *hovering = uph_drag_hover(UPH_DRAG_TYPE_RESOURCE);
	if (hovering && uph__song_timeline_resource_valid(hovering))
	{
		if (uph__song_timeline_drop_accepted(track, hovering->type))
			uph__song_timeline_render_drop_preview(bbox, uph__song_timeline_resource_length(hovering, uph__song_timeline_drop_beat(bbox)));
		else
			uph__song_timeline_render_rejected_drop_preview(bbox, uph__song_timeline_resource_length(hovering, uph__song_timeline_drop_beat(bbox)));
	}

	const Uph_DragResource *dropped = uph_drag_drop(UPH_DRAG_TYPE_RESOURCE);
	if (!dropped || !uph__song_timeline_resource_valid(dropped))
		return;

	if (uph__song_timeline_drop_compatible(track, dropped->type))
		uph__song_timeline_place_dropped_block(bbox, track, dropped->type, dropped->index);
	else if (dropped->type == UPH_RESOURCE_AUTOMATION && uph__song_timeline_track_accepts_automation_lane(track))
		uph__song_timeline_request_automation_drop(track, uph__song_timeline_dropped_block(bbox, dropped->type, dropped->index));
	else
		uph__song_timeline_emit_rejected_block(bbox, uph__song_timeline_drop_beat(bbox), uph__song_timeline_resource_length(dropped, uph__song_timeline_drop_beat(bbox)));
}

static Leaf_BoundingBox uph__song_timeline_bottom_drop_bbox(void)
{
	const Uph_SongTimelineState *state = &uph__song_timeline_state;
	const Leaf_BoundingBox section = state->panel_bounding_box;
	const float timeline_x = section.x + NAUI_DPI(uph_song_timeline_header_column_width());
	return (Leaf_BoundingBox){
		.x = timeline_x,
		.y = state->bottom_drop_y,
		.width = fmaxf(section.x + section.width - timeline_x, 0.0f),
		.height = NAUI_DPI(state->zoom.y)
	};
}

static void uph__song_timeline_place_in_new_track(Leaf_BoundingBox bbox, Uph_ResourceType type, Uph_ResourceIndex index)
{
	uph__song_timeline_place_in_new_track_at(uph__song_timeline_drop_beat(bbox), type, index);
}

void uph_song_timeline_update_bottom_drop(void)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	if (!state->bottom_hovered)
		return;

	const Leaf_BoundingBox bbox = uph__song_timeline_bottom_drop_bbox();

	const Naui_Path *file = uph_drag_drop(UPH_DRAG_TYPE_SAMPLE_FILE);
	if (file)
		uph__song_timeline_queue_sample_drop(*file, uph_action_track_ref_root(), uph__song_timeline_drop_beat(bbox), true);

	const Uph_DragResource *dropped = uph_drag_drop(UPH_DRAG_TYPE_RESOURCE);
	if (dropped && dropped->type != UPH_RESOURCE_AUTOMATION && uph__song_timeline_resource_valid(dropped))
		uph__song_timeline_place_in_new_track(bbox, dropped->type, dropped->index);
}

void uph_song_timeline_render_bottom_drop_overlay(Leaf_BoundingBox bbox, void *data)
{
	(void)bbox;
	(void)data;

	const Uph_SongTimelineState *state = &uph__song_timeline_state;
	if (!state->bottom_hovered)
		return;

	const Leaf_BoundingBox section = state->panel_bounding_box;
	const Leaf_BoundingBox row = uph__song_timeline_bottom_drop_bbox();
	naui_push_clip_rect(section.x, section.y, section.width, section.height);

	const Uph_DragResource *hovering = uph_drag_hover(UPH_DRAG_TYPE_RESOURCE);
	if (uph_drag_hover(UPH_DRAG_TYPE_SAMPLE_FILE))
		uph__song_timeline_render_drop_preview(row, 0.0);
	else if (hovering && hovering->type != UPH_RESOURCE_AUTOMATION && uph__song_timeline_resource_valid(hovering))
		uph__song_timeline_render_drop_preview(row, uph__song_timeline_resource_length(hovering, uph__song_timeline_drop_beat(row)));
	else if (uph__song_timeline_drag_fits_new_tracks(&state->drag))
	{
		const Uph_TimelineBlock *block = &state->drag.track->blocks[state->drag.block_index];
		uph__song_timeline_render_block_ghost(row, block->start_beat, block->length_beats, uph_state.colors.panel_tab_accent);
	}

	naui_pop_clip_rect();
}

void uph_song_timeline_cancel_automation_drop(void)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	state->pending_automation.active = false;
}

void uph_song_timeline_open_automation_list(Uph_Track *track)
{
	uph_song_timeline_cancel_automation_drop();
	uph_state.shared.current_automation_list_track = track;
	naui_panel_open(uph_state.panels.automation_list);
}

void uph_song_timeline_create_automation_lane(Uph_ActionTrackAutomationCreate lane)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const Uph_PendingAutomationDrop pending = state->pending_automation;
	state->pending_automation.active = false;

	Uph_Track *parent = uph_action_track_resolve(lane.parent);
	const Uph_DragResource resource = { .type = UPH_RESOURCE_AUTOMATION, .index = pending.block.resource_index };
	const bool with_block = pending.active && parent && uph_action_track_resolve(pending.parent) == parent && uph__song_timeline_resource_valid(&resource);
	const uint32_t lane_count = parent ? (uint32_t)naui_list_len(parent->subtracks) : 0;

	if (with_block)
		naui_action_group_start(UPH_ACTION_AUTOMATION_DROP_GROUP);

	naui_action_execute_stack(UPH_ACTION_TRACK_AUTOMATION_CREATE, lane);

	parent = uph_action_track_resolve(lane.parent);
	if (with_block && parent && (uint32_t)naui_list_len(parent->subtracks) > lane_count)
	{
		const Uph_ActionTrackRef lane_ref = uph_action_track_ref_child(lane.parent, (uint32_t)naui_list_len(parent->subtracks) - 1);
		Uph_ActionBlockCreate data = { .track = lane_ref, .block_index = 0, .block = pending.block };
		naui_action_execute_stack(UPH_ACTION_BLOCK_CREATE, data);
	}

	if (with_block)
		naui_action_group_end();
}

bool uph_song_timeline_can_automate_last_touched(Uph_Track *track)
{
	int32_t effect_index;
	return track && uph_resources_last_touched_param(track, &effect_index);
}

void uph_song_timeline_automate_last_touched(Uph_Track *track)
{
	int32_t effect_index;
	Uph_PluginParam *param = uph_resources_last_touched_param(track, &effect_index);
	if (!param)
		return;

	Uph_ActionTrackAutomationCreate lane = {
		.parent = uph_action_track_ref(track),
		.name = param->name,
		.effect_index = effect_index,
		.param_id = param->id
	};
	uph_song_timeline_create_automation_lane(lane);
}

static void uph__song_timeline_render_track_timeline_overlay(Leaf_BoundingBox bbox, Uph_ActionTrackRef *track_ref)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	Uph_Track *track = uph_action_track_resolve(*track_ref);
	if (!track)
		return;

	const bool mouse_over_track = uph_song_timeline_vec4_contains_vec2(
		(Naui_Vec4){ bbox.x, bbox.y, bbox.width, bbox.height },
		(Naui_Vec2){ (float)naui_mouse_x(), (float)naui_mouse_y() }
	);

	if (mouse_over_track)
	{
		state->current_hovered_track = track;
		state->frame_hovered_track = track;
	}

	naui_push_clip_rect(bbox.x, bbox.y, bbox.width, bbox.height);
	uph_song_timeline_render_ruler(bbox, state->zoom.x, state->scroll.x);
	naui_fill_rect(
		(Naui_Vec2){ bbox.x, bbox.y + bbox.height - 1.0f },
		(Naui_Vec2){ bbox.width, 1.0f },
		uph_state.colors.song_timeline_row_border,
		0.0f,
		NAUI_CORNER_NONE
	);

	if (mouse_over_track)
	{
		uph__song_timeline_update_drop_target(bbox, track);
		track = uph_action_track_resolve(*track_ref);
		if (!track)
		{
			naui_pop_clip_rect();
			return;
		}
	}

	uph__song_timeline_update_track_timeline_drag(bbox, track);
	uph_song_timeline_update_track_action_input(bbox, track);

	track = uph_action_track_resolve(*track_ref);
	if (!track)
	{
		naui_pop_clip_rect();
		return;
	}

	uph__song_timeline_update_marquee(bbox, track);

	if (mouse_over_track)
		uph__song_timeline_render_draw_ghost(bbox, track);

	naui_pop_clip_rect();
}

static void uph__song_timeline_render_dimmed_grid(Leaf_BoundingBox bbox, void *data)
{
	(void)data;
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	naui_push_clip_rect(bbox.x, bbox.y, bbox.width, bbox.height);
	uph_song_timeline_render_ruler(bbox, state->zoom.x, state->scroll.x);
	naui_pop_clip_rect();
}

static bool uph__song_timeline_row_expanded(const Uph_Track *track)
{
	return naui_list_len(track->subtracks) > 0 && !(uph_track_is_folder(track) && (track->state & UPH_TRACK_TIMELINE_COLLAPSED));
}

static Naui_List(Uph_Track) uph__song_timeline_row_siblings(const Uph_Track *track)
{
	return track->parent ? track->parent->subtracks : uph_state.project.tracks;
}

static const Uph_Track *uph__song_timeline_previous_row(const Uph_Track *track)
{
	if (track->index == 0)
		return track->parent;

	const Uph_Track *row = &uph__song_timeline_row_siblings(track)[track->index - 1];
	while (uph__song_timeline_row_expanded(row))
		row = &row->subtracks[naui_list_len(row->subtracks) - 1];
	return row;
}

static const Uph_Track *uph__song_timeline_next_row(const Uph_Track *track)
{
	if (uph__song_timeline_row_expanded(track))
		return &track->subtracks[0];

	for (const Uph_Track *row = track; row; row = row->parent)
	{
		Naui_List(Uph_Track) siblings = uph__song_timeline_row_siblings(row);
		if (row->index + 1 < (uint32_t)naui_list_len(siblings))
			return &siblings[row->index + 1];
	}
	return NULL;
}

static bool uph__song_timeline_row_has_timeline(const Uph_Track *track)
{
	return track && !uph_track_is_folder(track);
}

void uph_song_timeline_render_track_timeline(Uph_Track *track)
{
	Uph_SongTimelineState *state = &uph__song_timeline_state;
	const uint32_t row_counter = state->visual.row_counter;
	const Leaf_Color bg_color = row_counter & 1 ? uph_state.colors.song_timeline_row_bg1 : uph_state.colors.song_timeline_row_bg2;
	const Leaf_Color border_color = uph_state.colors.song_timeline_border;

	const int32_t row_height = NAUI_DPI(state->zoom.y);
	const float row_y = state->panel_bounding_box.y - state->scroll.y + state->visual.row_y;

	Uph_ActionTrackRef track_ref = uph_action_track_ref(track);
	const bool row_visible = row_y + row_height >= state->panel_bounding_box.y && row_y <= state->panel_bounding_box.y + state->panel_bounding_box.height;

	leaf({
		.custom_draw = row_visible ? (Leaf_CustomDrawFn)uph__song_timeline_render_track_timeline_overlay : NULL,
		.custom_draw_data = row_visible ? LEAF_DATA_SLICE(track_ref) : (Leaf_DataSlice){ 0 },
		.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL },
		.border = {
			.width = 1,
			.sides = LEAF_SIDE_LEFT | LEAF_SIDE_RIGHT |
				(uph__song_timeline_row_has_timeline(uph__song_timeline_previous_row(track)) ? 0 : LEAF_SIDE_TOP) |
				(uph__song_timeline_row_has_timeline(uph__song_timeline_next_row(track)) ? 0 : LEAF_SIDE_BOTTOM),
			.color = border_color
		},
		.color = bg_color,
		.clip_children = true
	})
	{
		if (row_visible)
		{
			uph_song_timeline_render_track_timeline_blocks(track);

			if (!uph_track_is_audible(&uph_state.project, track))
			{
				leaf({
					.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
					.custom_draw = (Leaf_CustomDrawFn)uph__song_timeline_render_dimmed_grid,
					.color = leaf_rgba(bg_color.r, bg_color.g, bg_color.b, 190),
					.positioning = LEAF_POSITIONING_FLOATING_TO_PARENT
				});
			}
		}
	}
}
