NAUI_PANEL(uph_resource_list)

#define UPH_RESOURCE_LIST_ADD_SAMPLE_DIALOG_KEY "uph_add_sample"
#define UPH_RESOURCE_LIST_CARD_ROUNDING 6
#define UPH_RESOURCE_LIST_CARD_PADDING 8

typedef struct
{
    Uph_ResourceType type;
    Uph_ResourceIndex index;
    Naui_String old_name;
    bool active;
}
Uph_ResourceListRename;

typedef struct
{
    Uph_ResourceType type;
    Uph_ResourceIndex index;
}
Uph_ResourceListAnchor;

typedef struct
{
    Uph_ResourceListRename rename;
    Uph_ResourceListAnchor anchor;
    Uph_ParticleSystem particles;
    float scroll;
    bool item_hovered;
}
Uph_ResourceListState;

static Uph_ResourceListState uph__resource_list_state;

static const Uph_ResourceType uph__resource_list_types[] = { UPH_RESOURCE_PATTERN, UPH_RESOURCE_SAMPLE, UPH_RESOURCE_AUTOMATION };
#define UPH_RESOURCE_LIST_TYPE_COUNT ((uint32_t)(sizeof(uph__resource_list_types) / sizeof(uph__resource_list_types[0])))

static void uph_resource_list_on_attach(void)
{
    
}

static void uph_resource_list_on_detach(void)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    uph_particles_free(&state->particles);
}

static void uph_resource_list_on_open(void)
{
    
}

static void uph_resource_list_on_close(void)
{
    
}

static void uph_pattern_list_custom_draw(Leaf_BoundingBox box, void **user_data)
{
    Uph_MidiPattern* pattern = (Uph_MidiPattern*)*user_data;
    const uint32_t note_count = (uint32_t)naui_list_len(pattern->notes);

    if (note_count == 0)
        return;

    uint8_t lowest_key = UINT8_MAX;
    uint8_t highest_key = 0;
    double furthest_beat = 0.0;

    for (uint32_t i = 0; i < note_count; i++)
    {
        const Uph_MidiNote *note = &pattern->notes[i];
        if (note->key_number < lowest_key)
            lowest_key = note->key_number;
        if (note->key_number > highest_key)
            highest_key = note->key_number;

        const double note_end_beat = note->start_beat + note->length_beats;
        if (note_end_beat > furthest_beat)
            furthest_beat = note_end_beat;
    }

    const uint32_t key_range = (uint32_t)(highest_key - lowest_key) + 1;
    const float slot_height = box.height / (float)key_range;
    const float note_height = fmaxf(slot_height, 1.0f);
    const float x_scale = (furthest_beat > 0.0) ? (box.width / (float)furthest_beat) : 1.0f;

    const Leaf_Color fg_color = uph_state.colors.resource_list_item_fg;
    for (uint32_t i = 0; i < note_count; i++)
    {
        const Uph_MidiNote *note = &pattern->notes[i];
        const double note_start_beat = note->start_beat;

        if (note_start_beat + note->length_beats < 0.0)
            continue;

        const float x = box.x + (float)(note_start_beat * x_scale);
        const float width = (float)(note->length_beats * x_scale);

        const uint32_t key_offset_from_top = (uint32_t)(highest_key - note->key_number);
        const float y = box.y + (float)key_offset_from_top * slot_height;

        naui_fill_rect(
            (Naui_Vec2) { x, y },
            (Naui_Vec2) { fmaxf(width, 1.0f), note_height },
            fg_color,
            0,
            NAUI_CORNER_NONE
        );
    }
}

static void uph_sample_list_custom_draw(Leaf_BoundingBox box, void **user_data)
{
    Uph_Sample* sample = (Uph_Sample*)*user_data;
    Uph_SampleData *sample_data = &uph_state.project.sample_data[sample->data_index];

    if (!sample_data || sample_data->frame_count == 0)
        return;

    const float bpm = uph_state.project.bpm;
    if (bpm <= 0.0f || box.width <= 0.0f)
        return;

    const double time_scale = uph_sample_effective_time_scale(sample, (double)bpm);
    const uint32_t sample_rate = uph_state.settings.audio.sample_rate;

    const double total_seconds = (double)sample_data->frame_count / (double)sample_rate;
    const double total_beats = uph_seconds_to_beats(total_seconds, bpm);

    if (total_beats <= 0.0)
        return;

    const double zoom = (double)box.width / (total_beats * time_scale);
    const double start_offset = 0.0;

    const Leaf_Color fg_color = uph_state.colors.resource_list_item_fg;
    uph_ui_waveform_zoomable(
        (Naui_Vec2) { box.x, box.y },
        (Naui_Vec2) { box.width, box.height },
        fg_color,
        zoom,
        start_offset,
        box,
        sample,
        NULL
    );
}

static void uph_automation_list_custom_draw(Leaf_BoundingBox box, void **user_data)
{
    const Uph_Automation *automation = (const Uph_Automation*)*user_data;
    if (naui_list_len(automation->points) == 0 || box.width <= 0.0f || box.height <= 0.0f)
        return;

    const double length = uph_calculate_automation_length(automation);
    if (length <= 0.0)
        return;

    const Leaf_Color fg_color = uph_state.colors.resource_list_item_fg;
    const Leaf_Color fill_color = { fg_color.r, fg_color.g, fg_color.b, (uint8_t)(fg_color.a * 0.3f) };

    naui_push_clip_rect(box.x, box.y, box.width, box.height);
    uph_ui_automation_curve(
        automation,
        box.x,
        (float)((double)box.width / length),
        box.y,
        box.height,
        fg_color,
        fill_color,
        1.0f
    );
    naui_pop_clip_rect();
}

static Naui_String *uph_resource_list_name(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (type == UPH_RESOURCE_PATTERN && index < (uint32_t)naui_list_len(uph_state.project.midi_patterns))
        return &uph_state.project.midi_patterns[index].name;

    if (type == UPH_RESOURCE_SAMPLE && index < (uint32_t)naui_list_len(uph_state.project.samples))
        return &uph_state.project.samples[index].name;

    if (type == UPH_RESOURCE_AUTOMATION && index < (uint32_t)naui_list_len(uph_state.project.automations))
        return &uph_state.project.automations[index].name;

    return NULL;
}

static Leaf_ID uph_resource_list_item_id(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (type == UPH_RESOURCE_PATTERN)
        return leaf_id_indexed("uph_pattern_list_item", index);

    if (type == UPH_RESOURCE_SAMPLE)
        return leaf_id_indexed("uph_sample_list_item", index);

    return leaf_id_indexed("uph_automation_list_item", index);
}

void uph_resource_list_emit_item_shockwave(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (!naui_app_animations_enabled() || naui_panel_closed(uph_state.panels.resource_list))
        return;

    const Leaf_BoundingBox box = leaf_get_bounding_box(uph_resource_list_item_id(type, index));
    if (box.width <= 0.0f || box.height <= 0.0f)
        return;

    Uph_ResourceListState *state = &uph__resource_list_state;
    uph_particle_emit_shockwave(
        &state->particles,
        (Naui_Vec2){ box.x, box.y },
        (Naui_Vec2){ box.width, box.height },
        uph_color_mix(uph_state.colors.resource_list_item_fg, leaf_rgba(255, 255, 255, 255), 0.35f),
        NAUI_DPI(UPH_UI_FRAME_ROUNDING)
    );
}

static uint32_t uph_resource_list_count(Uph_ResourceType type)
{
    if (type == UPH_RESOURCE_PATTERN)
        return (uint32_t)naui_list_len(uph_state.project.midi_patterns);

    if (type == UPH_RESOURCE_SAMPLE)
        return (uint32_t)naui_list_len(uph_state.project.samples);

    if (type == UPH_RESOURCE_AUTOMATION)
        return (uint32_t)naui_list_len(uph_state.project.automations);

    return 0;
}

static bool *uph_resource_list_selected_flag(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (index >= uph_resource_list_count(type))
        return NULL;

    if (type == UPH_RESOURCE_PATTERN)
        return &uph_state.project.midi_patterns[index].selected;

    if (type == UPH_RESOURCE_SAMPLE)
        return &uph_state.project.samples[index].selected;

    if (type == UPH_RESOURCE_AUTOMATION)
        return &uph_state.project.automations[index].selected;

    return NULL;
}

static bool uph_resource_list_is_selected(Uph_ResourceType type, Uph_ResourceIndex index)
{
    const bool *flag = uph_resource_list_selected_flag(type, index);
    return flag && *flag;
}

static void uph_resource_list_clear_selection(void)
{
    for (uint32_t t = 0; t < UPH_RESOURCE_LIST_TYPE_COUNT; t++)
    {
        const Uph_ResourceType type = uph__resource_list_types[t];
        for (uint32_t i = 0; i < uph_resource_list_count(type); i++)
            *uph_resource_list_selected_flag(type, i) = false;
    }
}

static void uph_resource_list_sync_selection(void)
{
    bool *flag = uph_resource_list_selected_flag(uph_state.shared.selected_resource.type, uph_state.shared.selected_resource.index);
    if (flag && *flag)
        return;

    uph_resource_list_clear_selection();
    if (flag)
        *flag = true;
}

static void uph_resource_list_set_primary(Uph_ResourceType type, Uph_ResourceIndex index)
{
    uph_state.shared.selected_resource.type = type;
    uph_state.shared.selected_resource.index = index;
    uph_action_refresh_block_defaults();
}

static void uph_resource_list_select_single(Uph_ResourceType type, Uph_ResourceIndex index)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    uph_resource_list_clear_selection();
    *uph_resource_list_selected_flag(type, index) = true;
    uph_resource_list_set_primary(type, index);
    state->anchor.type = type;
    state->anchor.index = index;
}

static bool uph_resource_list_find_other_selected(Uph_ResourceType skip_type, Uph_ResourceIndex skip_index, Uph_ResourceType *out_type, Uph_ResourceIndex *out_index)
{
    for (uint32_t t = 0; t < UPH_RESOURCE_LIST_TYPE_COUNT; t++)
    {
        const Uph_ResourceType type = uph__resource_list_types[t];
        for (uint32_t i = 0; i < uph_resource_list_count(type); i++)
        {
            if ((type == skip_type && i == skip_index) || !uph_resource_list_is_selected(type, i))
                continue;

            *out_type = type;
            *out_index = i;
            return true;
        }
    }
    return false;
}

static void uph_resource_list_toggle(Uph_ResourceType type, Uph_ResourceIndex index)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    bool *flag = uph_resource_list_selected_flag(type, index);
    state->anchor.type = type;
    state->anchor.index = index;

    if (!*flag)
    {
        *flag = true;
        uph_resource_list_set_primary(type, index);
        return;
    }

    const bool is_primary = uph_state.shared.selected_resource.type == type && uph_state.shared.selected_resource.index == index;
    if (!is_primary)
    {
        *flag = false;
        return;
    }

    Uph_ResourceType other_type;
    Uph_ResourceIndex other_index;
    if (uph_resource_list_find_other_selected(type, index, &other_type, &other_index))
    {
        *flag = false;
        uph_resource_list_set_primary(other_type, other_index);
    }
}

static void uph_resource_list_select_range(Uph_ResourceType type, Uph_ResourceIndex index)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    if (state->anchor.type != type || state->anchor.index >= uph_resource_list_count(type))
    {
        uph_resource_list_select_single(type, index);
        return;
    }

    const Uph_ResourceIndex anchor = state->anchor.index;
    const Uph_ResourceIndex low = anchor < index ? anchor : index;
    const Uph_ResourceIndex high = anchor < index ? index : anchor;

    uph_resource_list_clear_selection();
    for (Uph_ResourceIndex i = low; i <= high; i++)
        *uph_resource_list_selected_flag(type, i) = true;

    uph_resource_list_set_primary(type, index);
}

static void uph_resource_list_click_select(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (uph_ui_ctrl_down())
        uph_resource_list_toggle(type, index);
    else if (uph_ui_shift_down())
        uph_resource_list_select_range(type, index);
    else
    {
        uph_resource_list_select_single(type, index);
        naui_panel_focus(uph_state.panels.resource_editor);
    }
}

static void uph_resource_list_finish_rename(void)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    state->rename.active = false;

    Naui_String *name = uph_resource_list_name(state->rename.type, state->rename.index);
    if (!name || naui_strings_equal(*name, state->rename.old_name, true))
        return;

    Uph_ActionResourceRename data = {
        .resource_index = state->rename.index,
        .old_name = state->rename.old_name,
        .new_name = *name
    };

    const char *action = NULL;
    if (state->rename.type == UPH_RESOURCE_PATTERN)
        action = UPH_ACTION_PATTERN_RENAME;

    else if (state->rename.type == UPH_RESOURCE_SAMPLE)
        action = UPH_ACTION_SAMPLE_RENAME;

    else if (state->rename.type == UPH_RESOURCE_AUTOMATION)
        action = UPH_ACTION_AUTOMATION_RENAME;

    if (action)
        naui_action_execute_stack(action, data);
}

static void uph_resource_list_update_rename(void)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    const Uph_ResourceType type = uph_state.shared.selected_resource.type;
    const Uph_ResourceIndex index = uph_state.shared.selected_resource.index;
    const bool renaming = uph_state.shared.selected_resource.renaming;

    if (state->rename.active && (!renaming || state->rename.type != type || state->rename.index != index))
        uph_resource_list_finish_rename();

    if (renaming && !state->rename.active)
    {
        Naui_String *name = uph_resource_list_name(type, index);
        if (!name)
        {
            uph_state.shared.selected_resource.renaming = false;
            return;
        }

        state->rename.type = type;
        state->rename.index = index;
        state->rename.old_name = *name;
        state->rename.active = true;
    }
}

bool uph_resource_list_box(Naui_String *name, Leaf_CustomDrawFn content_draw, Leaf_DataSlice content_draw_data, Leaf_ID id, float visual_scale, bool hovered, bool selected, bool renaming, const char *placeholder_name)
{
    const float final_scale = 0.94f + naui_ease_out_quint(visual_scale) * 0.06f;
    const int32_t title_padding = NAUI_DPI(2);
    const int32_t rounding = (int32_t)NAUI_DPI(UPH_UI_FRAME_ROUNDING);
    const Leaf_Color bg_color = uph_state.colors.resource_list_item_bg;
    const Leaf_Color fg_color = uph_state.colors.resource_list_item_fg;
    const Leaf_Color selected_color = uph_state.colors.resource_list_item_selected_border;
    const Leaf_Color border_color = selected ? selected_color :
        hovered ? leaf_rgba(selected_color.r, selected_color.g, selected_color.b, (uint8_t)(selected_color.a * 0.35f)) :
        LEAF_COLOR_TRANSPARENT;

    leaf({
        .id = id,
        .size = {
            .width = LEAF_SIZE_FIXED(NAUI_DPI(172)),
            .height = LEAF_SIZE_DERIVED
        },
        .child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER },
        .transparency = 1.0f - naui_ease_out_quint(visual_scale),
        .aspect_ratio = 2.2f
    })
    leaf({
        .size = { .width = LEAF_SIZE_PERCENT(final_scale), .height = LEAF_SIZE_PERCENT(final_scale) },
        .border = (Leaf_Border){
            .width = NAUI_DPI(2),
            .sides = LEAF_SIDE_ALL,
            .color = border_color
        },
        .color = bg_color,
        .rounding = LEAF_ROUNDING_FIXED(rounding, LEAF_CORNER_ALL),
        .clip_children = true
    }) {
        leaf({
            .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
            .padding = LEAF_PADDING_AXES(NAUI_DPI(6), NAUI_DPI(3)),
            .color = leaf_rgba(fg_color.r, fg_color.g, fg_color.b, (uint8_t)(fg_color.a * (200.0f / 255.0f))),
            .rounding = LEAF_ROUNDING_FIXED(rounding, LEAF_CORNER_TL | LEAF_CORNER_TR)
        }) {
            if (renaming)
            {
                if (uph_ui_textfield(name, id, UPH_UI_TEXTFIELD_FLAG_ALWAYS_ACTIVE | UPH_UI_TEXTFIELD_FLAG_INLINE, placeholder_name))
                {
                    if (name->length == 0)
                        *name = naui_string_from_cstr(placeholder_name);

                    Uph_ActionTrackRename data = {
                        .new_name = naui_string_from_cstr(placeholder_name)
                    };

                    naui_action_execute(UPH_ACTION_TRACK_RENAME, &data);
                    uph_state.shared.selected_resource.renaming = false;
                }
            }
            else
            {
                leaf_text(name->data, {
                    .color = uph_state.colors.resource_list_item_text,
                    .font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE))
                });
            }
        }
        leaf({
            .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW },
            .padding = LEAF_PADDING_ALL((int32_t)title_padding),
            .color = leaf_rgba(fg_color.r, fg_color.g, fg_color.b, (uint8_t)(fg_color.a * (60.0f / 255.0f))),
            .rounding = LEAF_ROUNDING_FIXED(rounding, LEAF_CORNER_BL | LEAF_CORNER_BR)
        }) {
            leaf({
                .custom_draw = content_draw,
                .custom_draw_data = content_draw_data,
                .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW }
            });
        }
    }
    return hovered && naui_mouse_pressed(NAUI_MOUSE_LEFT);
}

static void uph_resource_list_render_pending_sample(Uph_PendingSample *pending, uint32_t index)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    const Leaf_ID id = leaf_id_indexed("uph_sample_list_pending_item", index);
    pending->lifetime = naui_app_animations_enabled() ? NAUI_CLAMP01(pending->lifetime + naui_delta_time() * NAUI_UI_ANIM_SPEED) : 1.0f;

    if (uph_ui_widget_hovered(id))
        state->item_hovered = true;

    Naui_Color spinner_color = uph_state.colors.resource_list_item_fg;
    uph_resource_list_box(
        &pending->name,
        uph_ui_spinner_custom_draw,
        LEAF_DATA_SLICE(spinner_color),
        id,
        pending->lifetime,
        false,
        false,
        false,
        NAUI_TR("sample.default.name")
    );
}

static void uph_resource_list_render_pending_conversion(Uph_SampleToMidiPending *pending, uint32_t index)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    const Leaf_ID id = leaf_id_indexed("uph_pattern_list_pending_item", index);
    pending->lifetime = naui_app_animations_enabled() ? NAUI_CLAMP01(pending->lifetime + naui_delta_time() * NAUI_UI_ANIM_SPEED) : 1.0f;

    if (uph_ui_widget_hovered(id))
        state->item_hovered = true;

    Naui_Color spinner_color = uph_state.colors.resource_list_item_fg;
    uph_resource_list_box(
        &pending->name,
        uph_ui_spinner_custom_draw,
        LEAF_DATA_SLICE(spinner_color),
        id,
        pending->lifetime,
        false,
        false,
        false,
        NAUI_TR("pattern.default.name")
    );
}

static void uph_resource_list_convert_selected_samples(bool layers)
{
    for (uint32_t i = 0; i < uph_resource_list_count(UPH_RESOURCE_SAMPLE); i++)
    {
        const bool *flag = uph_resource_list_selected_flag(UPH_RESOURCE_SAMPLE, i);
        if (flag && *flag)
            uph_sample_to_midi_start(i, layers);
    }
}

static void uph_resource_list_render_drag(const void *payload)
{
    const Uph_DragResource *resource = payload;
    Naui_String *name = uph_resource_list_name(resource->type, resource->index);
    if (!name)
        return;

    Naui_Image *icon = resource->type == UPH_RESOURCE_PATTERN ? uph_state.icons.piano :
        resource->type == UPH_RESOURCE_SAMPLE ? uph_state.icons.wave : uph_state.icons.automation;
    uph_drag_label(icon, name->data, uph_state.colors.panel_tab_accent);
}

static void uph_resource_list_render_resource(uint32_t index, Uph_ResourceType type, Uph_UIMenuID context_menu, Leaf_ID id)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    bool is_primary = uph_state.shared.selected_resource.index == index && uph_state.shared.selected_resource.type == type;
    bool is_selected = uph_resource_list_is_selected(type, index);
    bool is_renaming = is_primary && uph_state.shared.selected_resource.renaming;
    bool hovered = !is_renaming && uph_ui_widget_hovered(id);

    if (hovered)
    {
        state->item_hovered = true;
        naui_set_cursor(NAUI_CURSOR_HAND);
        if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
        {
            const Uph_DragResource resource = { .type = type, .index = index };
            uph_drag_begin(UPH_DRAG_TYPE_RESOURCE, &resource, sizeof(resource), uph_resource_list_render_drag);
        }

        if (naui_mouse_pressed(NAUI_MOUSE_RIGHT))
        {
            uph_state.shared.selected_resource.renaming = false;
            if (is_selected)
                uph_resource_list_set_primary(type, index);
            else
                uph_resource_list_select_single(type, index);
            uph_ui_open_context_menu(context_menu);
        }
        else if (naui_mouse_double_clicked(NAUI_MOUSE_LEFT) && !uph_ui_ctrl_down() && !uph_ui_shift_down())
        {
            uph_resource_list_select_single(type, index);
            uph_state.shared.selected_resource.renaming = true;
        }
    }

    if (type == UPH_RESOURCE_PATTERN)
    {
        Uph_MidiPattern *pattern = &uph_state.project.midi_patterns[index];
        pattern->visual.lifetime = naui_app_animations_enabled() ? NAUI_CLAMP01(pattern->visual.lifetime + naui_delta_time() * NAUI_UI_ANIM_SPEED) : 1.0f;

        if (uph_resource_list_box(
            &pattern->name,
            (Leaf_CustomDrawFn)uph_pattern_list_custom_draw,
            LEAF_DATA_SLICE(pattern),
            id,
            pattern->visual.lifetime,
            hovered,
            is_selected,
            is_renaming,
            NAUI_TR("pattern.default.name")
        ))
            uph_resource_list_click_select(type, index);
    }
    else if (type == UPH_RESOURCE_SAMPLE)
    {
        Uph_Sample *sample = &uph_state.project.samples[index];
        sample->visual.lifetime = naui_app_animations_enabled() ? NAUI_CLAMP01(sample->visual.lifetime + naui_delta_time() * NAUI_UI_ANIM_SPEED) : 1.0f;

        if (uph_resource_list_box(
            &sample->name,
            (Leaf_CustomDrawFn)uph_sample_list_custom_draw,
            LEAF_DATA_SLICE(sample),
            id,
            sample->visual.lifetime,
            hovered,
            is_selected,
            is_renaming,
            NAUI_TR("sample.default.name")
        ))
            uph_resource_list_click_select(type, index);
    }
    else if (type == UPH_RESOURCE_AUTOMATION)
    {
        Uph_Automation *automation = &uph_state.project.automations[index];
        automation->visual.lifetime = naui_app_animations_enabled() ? NAUI_CLAMP01(automation->visual.lifetime + naui_delta_time() * NAUI_UI_ANIM_SPEED) : 1.0f;

        if (uph_resource_list_box(
            &automation->name,
            (Leaf_CustomDrawFn)uph_automation_list_custom_draw,
            LEAF_DATA_SLICE(automation),
            id,
            automation->visual.lifetime,
            hovered,
            is_selected,
            is_renaming,
            NAUI_TR("automation.default.name")
        ))
            uph_resource_list_click_select(type, index);
    }
}

static void uph_resource_list_sample_picked(const Naui_DialogResult *result, void *user_data, bool is_cancelled)
{
    (void)user_data;
    if (is_cancelled || result->count == 0)
        return;

    for (uint32_t i = 0; i < result->count; i++)
    {
        if (!uph_project_add_file(&uph_state.project, result->paths[i]))
            naui_log(NAUI_LOG_WARNING, "Couldn't add sample (%s)", result->paths[i].data);
    }
}

static void uph_resource_list_open_sample_dialog(void)
{
    if (!naui_dialog_open_file(UPH_RESOURCE_LIST_ADD_SAMPLE_DIALOG_KEY, uph_audio_engine_extensions, uph_resource_list_sample_picked, NULL))
        return;

    naui_dialog_title_set(UPH_RESOURCE_LIST_ADD_SAMPLE_DIALOG_KEY, NAUI_TR("resource_list.sample.add"));
}

float uph_resource_list_width_for_columns(uint32_t columns)
{
    const float items = (float)(columns * NAUI_DPI(172) + (columns - 1) * NAUI_DPI(6));
    const float card = (float)(2 * NAUI_DPI(UPH_RESOURCE_LIST_CARD_PADDING) + 4);
    const float list = (float)(2 * NAUI_DPI(10) + NAUI_DPI(16));
    return items + card + list + NAUI_DPI(4);
}

void uph_resource_list_plus_box(Uph_ResourceType type, Leaf_ID id)
{
    leaf({
        .id = id,
        .size = {
            .width = LEAF_SIZE_FIXED(NAUI_DPI(170)),
            .height = LEAF_SIZE_DERIVED
        },
        .padding = LEAF_PADDING_ALL(NAUI_DPI(2)),
        .border = {
            .width = NAUI_DPI(1),
            .sides = LEAF_SIDE_ALL,
            .color = uph_state.colors.ui_frame_border
        },
        .color = uph_state.colors.resource_list_header,
        .child_alignment = {
            .x = LEAF_ALIGN_X_CENTER,
            .y = LEAF_ALIGN_Y_CENTER
        },
        .rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(4), LEAF_CORNER_ALL),
        .aspect_ratio = 2.2f
    }) {
        leaf({
            .image = uph_state.icons.plus,
            .size = {
                .width = LEAF_SIZE_PERCENT(0.1f),
                .height = LEAF_SIZE_DERIVED
            },
            .color = uph_state.colors.ui_text_disabled,
            .aspect_ratio = 1.0f
        });
    }

	bool hovered = uph_ui_widget_hovered(id);
	if (hovered)
    {
        naui_set_cursor(NAUI_CURSOR_HAND);
        if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
        {
            if (type == UPH_RESOURCE_SAMPLE)
            {
                uph_resource_list_open_sample_dialog();
                return;
            }

            uph_state.shared.selected_resource.type = type;
            uph_state.shared.selected_resource.renaming = false;
            uph_state.shared.song_timeline_current_block_start_offset = 0;
            uph_state.shared.song_timeline_current_block_length = uph_time_signature_bar_length();

            if (type == UPH_RESOURCE_PATTERN)
            {
                uph_state.shared.selected_resource.index = naui_list_len(uph_state.project.midi_patterns);
				naui_action_execute_stack(UPH_ACTION_PATTERN_CREATE, (Uph_ActionResourceCreate){0});
            }
            else if (type == UPH_RESOURCE_AUTOMATION)
            {
                uph_state.shared.selected_resource.index = naui_list_len(uph_state.project.automations);
				naui_action_execute_stack(UPH_ACTION_AUTOMATION_CREATE, (Uph_ActionResourceCreate){0});
            }
        }
    }
}

static void uph_resource_list_remove(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (type == UPH_RESOURCE_PATTERN)
    {
        Uph_ActionPatternDelete data = { .resource_index = index };
        naui_action_execute_stack(UPH_ACTION_PATTERN_DELETE, data);
    }
    else if (type == UPH_RESOURCE_SAMPLE)
    {
        Uph_ActionSampleDelete data = { .resource_index = index };
        naui_action_execute_stack(UPH_ACTION_SAMPLE_DELETE, data);
    }
    else if (type == UPH_RESOURCE_AUTOMATION)
    {
        Uph_ActionAutomationDelete data = { .resource_index = index };
        naui_action_execute_stack(UPH_ACTION_AUTOMATION_DELETE, data);
    }
}

static void uph_resource_list_duplicate(Uph_ResourceType type, Uph_ResourceIndex index)
{
    if (type == UPH_RESOURCE_PATTERN)
    {
        Uph_ActionPatternDuplicate data = { .source_index = index };
        naui_action_execute_stack(UPH_ACTION_PATTERN_DUPLICATE, data);
    }
    else if (type == UPH_RESOURCE_SAMPLE)
    {
        Uph_ActionSampleDuplicate data = { .source_index = index };
        naui_action_execute_stack(UPH_ACTION_SAMPLE_DUPLICATE, data);
    }
    else if (type == UPH_RESOURCE_AUTOMATION)
    {
        Uph_ActionAutomationDuplicate data = { .source_index = index };
        naui_action_execute_stack(UPH_ACTION_AUTOMATION_DUPLICATE, data);
    }
}

static void uph_resource_list_remove_selected(void)
{
    naui_action_group_start(UPH_ACTION_RESOURCES_DELETE_GROUP);
    for (uint32_t t = 0; t < UPH_RESOURCE_LIST_TYPE_COUNT; t++)
    {
        const Uph_ResourceType type = uph__resource_list_types[t];
        for (uint32_t i = uph_resource_list_count(type); i > 0; i--)
        {
            if (uph_resource_list_is_selected(type, i - 1))
                uph_resource_list_remove(type, i - 1);
        }
    }
    naui_action_group_end();
}

static void uph_resource_list_duplicate_selected(void)
{
    naui_action_group_start(UPH_ACTION_RESOURCES_DUPLICATE_GROUP);
    for (uint32_t t = 0; t < UPH_RESOURCE_LIST_TYPE_COUNT; t++)
    {
        const Uph_ResourceType type = uph__resource_list_types[t];
        const uint32_t count = uph_resource_list_count(type);
        for (uint32_t i = 0; i < count; i++)
        {
            bool *flag = uph_resource_list_selected_flag(type, i);
            if (!*flag)
                continue;

            *flag = false;
            uph_resource_list_duplicate(type, i);

            bool *copy_flag = uph_resource_list_selected_flag(type, uph_resource_list_count(type) - 1);
            if (copy_flag)
                *copy_flag = true;
        }
    }
    naui_action_group_end();
}

static void uph_resource_list_section_header(const Naui_Image *icon, const char *title)
{
    const Naui_Vec2 padding = UPH_UI_FRAME_PADDING;
    const Naui_Color text_color = uph_state.colors.resource_list_section_text;
    const int32_t icon_size = NAUI_DPI(16);
    leaf({
        .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
        .padding = LEAF_PADDING_AXES(NAUI_DPI(padding.x), NAUI_DPI(padding.y)),
        .color = uph_state.colors.resource_list_section_bg,
        .child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
        .rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_RESOURCE_LIST_CARD_ROUNDING - 1), LEAF_CORNER_TL | LEAF_CORNER_TR),
        .child_gap = NAUI_DPI(4),
        .direction = LEAF_DIRECTION_HORIZONTAL
    })
    {
        leaf({
            .image = (void*)icon,
            .size = { .width = LEAF_SIZE_FIXED(icon_size), .height = LEAF_SIZE_FIXED(icon_size) },
            .color = text_color
        });
        leaf_text(title, { .color = text_color, .font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE)) });
    }
    leaf({
        .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(1) },
        .color = uph_state.colors.resource_list_card_border
    });
}

#define uph_resource_list_section(icon, title)     leaf({         .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },         .padding = LEAF_PADDING_ALL(1),         .border = {             .width = 1,             .sides = LEAF_SIDE_ALL,             .color = uph_state.colors.resource_list_card_border         },         .color = uph_state.colors.resource_list_card_bg,         .rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_RESOURCE_LIST_CARD_ROUNDING), LEAF_CORNER_ALL),         .direction = LEAF_DIRECTION_VERTICAL     })     for (bool _section_once = (uph_resource_list_section_header(icon, title), true); _section_once; _section_once = false)     leaf({         .size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },         .padding = LEAF_PADDING_ALL(NAUI_DPI(UPH_RESOURCE_LIST_CARD_PADDING)),         .child_gap = NAUI_DPI(6),         .child_cross_gap = NAUI_DPI(6),         .direction = LEAF_DIRECTION_HORIZONTAL,         .wrap_children = true     })

static void uph_resource_list_on_update(void)
{
    Uph_ResourceListState *state = &uph__resource_list_state;
    uph_resource_list_update_rename();
    uph_resource_list_sync_selection();

    if (naui_panel_is_hovered(naui_panel_current()))
    {
        const Naui_Path *dropped_file = uph_drag_drop(UPH_DRAG_TYPE_SAMPLE_FILE);
        if (dropped_file)
            uph_sample_browser_add_to_project(*dropped_file, NULL, NULL);
    }

    const bool menu_was_open = uph_ui_any_menu_open();
    state->item_hovered = false;

    if (naui_panel_focused() == uph_state.panels.resource_list && naui_keybind_pressed(uph_state.settings.keybinds.delete_selected) &&
        !uph_state.shared.selected_resource.renaming && uph_state.shared.selected_resource.type != UPH_RESOURCE_NONE)
        uph_resource_list_remove_selected();

    Uph_UIMenuID context_menu = uph_ui_context_menu(leaf_id("uph_resource_list_context_menu"));
      Uph_UIScrollContainer scroll_container = uph_ui_begin_scroll_container(
        UPH_UI_SCROLL_DIRECTION_VERTICAL,
        &state->scroll,
        leaf_id("uph_resource_list_scrollbar")
    );
    leaf({
        .size = {
            .width = LEAF_SIZE_FULL,
            .height = LEAF_SIZE_FIT
        },
        .padding = LEAF_PADDING_ALL(NAUI_DPI(10)),
        .child_gap = NAUI_DPI(10)
    }) {

        uph_resource_list_section(uph_state.icons.piano, NAUI_TR("resource_list.patterns.title"))
        {
            for (uint32_t i = 0; i < (uint32_t)naui_list_len(uph_state.project.midi_patterns); i++)
                uph_resource_list_render_resource(i, UPH_RESOURCE_PATTERN, context_menu, uph_resource_list_item_id(UPH_RESOURCE_PATTERN, i));
            for (uint32_t i = 0; i < uph_sample_to_midi_pending_count(); i++)
                uph_resource_list_render_pending_conversion(uph_sample_to_midi_pending(i), i);
            uph_resource_list_plus_box(UPH_RESOURCE_PATTERN, leaf_id("uph_pattern_list_plus"));
        }

        uph_resource_list_section(uph_state.icons.wave, NAUI_TR("resource_list.samples.title"))
        {
            for (uint32_t i = 0; i < (uint32_t)naui_list_len(uph_state.project.samples); i++)
                uph_resource_list_render_resource(i, UPH_RESOURCE_SAMPLE, context_menu, uph_resource_list_item_id(UPH_RESOURCE_SAMPLE, i));
            Naui_List(Uph_PendingSample *) pending_samples = uph_project_pending_samples();
            for (uint32_t i = 0; i < (uint32_t)naui_list_len(pending_samples); i++)
                uph_resource_list_render_pending_sample(pending_samples[i], i);
            uph_resource_list_plus_box(UPH_RESOURCE_SAMPLE, leaf_id("uph_sample_list_plus"));
        }

        uph_resource_list_section(uph_state.icons.automation, NAUI_TR("resource_list.automations.title"))
        {
            for (uint32_t i = 0; i < (uint32_t)naui_list_len(uph_state.project.automations); i++)
                uph_resource_list_render_resource(i, UPH_RESOURCE_AUTOMATION, context_menu, uph_resource_list_item_id(UPH_RESOURCE_AUTOMATION, i));
            uph_resource_list_plus_box(UPH_RESOURCE_AUTOMATION, leaf_id("uph_automation_list_plus"));
        }
    }

    uph_ui_end_scroll_container(&scroll_container);

    if (uph_ui_menu_item(context_menu, NAUI_TR("resource_list.rename"), leaf_id("uph_pattern_rename")))
        uph_state.shared.selected_resource.renaming = true;

    if (uph_ui_menu_item(context_menu, NAUI_TR("resource_list.remove"), leaf_id("uph_pattern_remove")))
        uph_resource_list_remove_selected();

    if (uph_ui_menu_item(context_menu, NAUI_TR("resource_list.duplicate"), leaf_id("uph_pattern_duplicate")))
        uph_resource_list_duplicate_selected();

    if (uph_state.shared.selected_resource.type == UPH_RESOURCE_SAMPLE)
    {
        if (uph_ui_menu_item(context_menu, NAUI_TR("resource_list.convert_midi"), leaf_id("uph_sample_convert_midi")))
            uph_resource_list_convert_selected_samples(false);

        if (uph_ui_menu_item(context_menu, NAUI_TR("resource_list.convert_midi_layers"), leaf_id("uph_sample_convert_midi_layers")))
            uph_resource_list_convert_selected_samples(true);
    }

    if (!menu_was_open && !state->item_hovered && naui_any_mouse_pressed())
    {
        uph_resource_list_clear_selection();
        uph_resource_list_sync_selection();
    }

    uph_particles_render(&state->particles);
}