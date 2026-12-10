#define UPH_SAMPLE_EDITOR_RULER_HEIGHT			28
#define UPH_SAMPLE_EDITOR_LABEL_SPACING			100
#define UPH_SAMPLE_EDITOR_LANE_PADDING			4

#define UPH_SAMPLE_EDITOR_MAX_CHANNELS			2

#define UPH_SAMPLE_EDITOR_MIN_BINS_PER_PIXEL	4.0
#define UPH_SAMPLE_EDITOR_MIN_FRAMES_PER_PIXEL	(1.0 / 32.0)
#define UPH_SAMPLE_EDITOR_ZOOM_SPEED			0.15
#define UPH_SAMPLE_EDITOR_SHIFT_SCROLL_SPEED	0.1

#define UPH_SAMPLE_EDITOR_STEM_MIN_PIXELS		6
#define UPH_SAMPLE_EDITOR_DOT_SIZE				4

#define UPH_SAMPLE_EDITOR_GUTTER_WIDTH			48
#define UPH_SAMPLE_EDITOR_SIDEBAR_WIDTH			240
#define UPH_SAMPLE_EDITOR_SIDEBAR_MIN_WIDTH		180
#define UPH_SAMPLE_EDITOR_SIDEBAR_MAX_RATIO		0.6f
#define UPH_SAMPLE_EDITOR_SIDEBAR_STRIP_PADDING	6
#define UPH_SAMPLE_EDITOR_SIDEBAR_CONTROL_WIDTH	112
#define UPH_SAMPLE_EDITOR_STATUS_HEIGHT			26
#define UPH_SAMPLE_EDITOR_SECTION_PADDING		12
#define UPH_SAMPLE_EDITOR_PROPERTY_LABEL_WIDTH	84
#define UPH_SAMPLE_EDITOR_PROPERTY_VALUE_WIDTH	120
#define UPH_SAMPLE_EDITOR_BUTTON_ZOOM_FACTOR	1.5
#define UPH_SAMPLE_EDITOR_CARD_GAP				6
#define UPH_SAMPLE_EDITOR_CARD_ROUNDING			6

#define UPH_SAMPLE_EDITOR_GAIN_DB_MIN			-60.0f
#define UPH_SAMPLE_EDITOR_GAIN_DB_MAX			6.0f

#define UPH_SAMPLE_EDITOR_TIME_SCALE_MIN		0.0001
#define UPH_SAMPLE_EDITOR_TIME_SCALE_MAX		10000.0

typedef enum
{
	UPH_SAMPLE_EDITOR_TIME_UNIT_RATIO,
	UPH_SAMPLE_EDITOR_TIME_UNIT_BEATS,
	UPH_SAMPLE_EDITOR_TIME_UNIT_SECONDS,
	UPH_SAMPLE_EDITOR_TIME_UNIT_BPM,
	UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT
}
Uph_SampleEditorTimeUnit;

typedef struct
{
	const Uph_SampleData *data;
	const float *frames;
	uint64_t frame_count;
	uint32_t channels;
	uint32_t sample_rate;
	bool reversed;
	bool valid;
}
Uph_SampleEditorSource;

typedef struct
{
	Uph_SampleEditorSource source;

	double start_frame;
	double frames_per_pixel;
	float gain;
	float time_value;
	uint32_t time_unit;
	Naui_Vec2 pan_last_mouse;
	Leaf_BoundingBox wave_box;
	uint64_t hover_frame;
	double playback_length;
	double playhead_drag_beat;
	bool playhead_dragging;
	bool panel_hovered;
	Uph_LoopRegionDrag loop_drag;

	Uph_ActionSampleSettings edit_before;
	Uph_ResourceIndex edit_index;
	bool edit_active;

	Uph_ResourceIndex last_sample;
	bool has_last_sample;
	bool fit;
	bool panning;
	bool wave_hovered;
	bool sidebar_hidden;
	float sidebar_collapse;
	float sidebar_scroll;
	float sidebar_width;
	Uph_UISplitter sidebar_splitter;
}
Uph_SampleEditorState;

static Uph_SampleEditorState uph__sample_editor_state;

#pragma region Edit

static void uph__sample_editor_track_edit(Uph_SampleEditorState *editor, Uph_ResourceIndex index, const Uph_ActionSampleSettings *before, const Uph_Sample *sample)
{
	if (editor->edit_active)
		return;

	const Uph_ActionSampleSettings after = uph_action_sample_settings_capture(sample);
	if (uph_action_sample_settings_equal(before, &after))
		return;

	editor->edit_active = true;
	editor->edit_index = index;
	editor->edit_before = *before;
}

static void uph__sample_editor_commit_edit(Uph_SampleEditorState *editor)
{
	if (!editor->edit_active)
		return;

	editor->edit_active = false;
	if (editor->edit_index >= (Uph_ResourceIndex)naui_list_len(uph_state.project.samples))
		return;

	Uph_ActionSampleEdit data = {
		.resource_index = editor->edit_index,
		.old_settings = editor->edit_before,
		.new_settings = uph_action_sample_settings_capture(&uph_state.project.samples[editor->edit_index])
	};

	if (!uph_action_sample_settings_equal(&data.old_settings, &data.new_settings))
		naui_action_execute_stack(UPH_ACTION_SAMPLE_EDIT, data);
}

#pragma endregion

#pragma region View

static void uph__sample_editor_view_resolve(Uph_SampleEditorState *editor, double width)
{
	const Uph_SampleEditorSource *source = &editor->source;
	if (!source->valid || width < 1.0)
		return;

	const double total = (double)source->frame_count;
	double max_fpp = total / width;
	if (max_fpp < UPH_SAMPLE_EDITOR_MIN_FRAMES_PER_PIXEL)
		max_fpp = UPH_SAMPLE_EDITOR_MIN_FRAMES_PER_PIXEL;

	if (editor->fit || editor->frames_per_pixel <= 0.0)
	{
		editor->fit = true;
		editor->frames_per_pixel = max_fpp;
		editor->start_frame = 0.0;
		return;
	}

	editor->frames_per_pixel = NAUI_CLAMP(editor->frames_per_pixel, UPH_SAMPLE_EDITOR_MIN_FRAMES_PER_PIXEL, max_fpp);
	if (editor->frames_per_pixel >= max_fpp)
	{
		editor->fit = true;
		editor->start_frame = 0.0;
		return;
	}

	const double max_start = fmax(0.0, total - width * editor->frames_per_pixel);
	editor->start_frame = NAUI_CLAMP(editor->start_frame, 0.0, max_start);
}

static inline uint64_t uph__sample_editor_source_frame(const Uph_SampleEditorSource *source, uint64_t frame)
{
	return source->reversed ? source->frame_count - 1 - frame : frame;
}

static inline float uph__sample_editor_frame_to_x(const Uph_SampleEditorState *editor, Leaf_BoundingBox box, double frame)
{
	return box.x + (float)((frame - editor->start_frame) / editor->frames_per_pixel);
}

static void uph__sample_editor_update_input(Uph_SampleEditorState *editor, Leaf_BoundingBox box)
{
	if (!editor->source.valid || box.width < 1.0f)
		return;

	uph__sample_editor_view_resolve(editor, box.width);

	const bool hovered = editor->wave_hovered;
	const float wheel = (float)naui_mouse_scroll_delta();

	if (hovered && wheel != 0.0f)
	{
		if (naui_key_down(NAUI_KEY_LSHIFT))
		{
			const double visible = (double)box.width * editor->frames_per_pixel;
			editor->start_frame -= (double)wheel * visible * UPH_SAMPLE_EDITOR_SHIFT_SCROLL_SPEED;
		}
		else
		{
			const double mouse_px = (double)naui_mouse_x() - (double)box.x;
			const double anchor = editor->start_frame + mouse_px * editor->frames_per_pixel;
			const double new_fpp = editor->frames_per_pixel * pow(1.0 - UPH_SAMPLE_EDITOR_ZOOM_SPEED, (double)wheel);

			editor->fit = false;
			editor->frames_per_pixel = new_fpp;
			editor->start_frame = anchor - mouse_px * new_fpp;
		}
	}

	if (hovered && naui_mouse_double_clicked(NAUI_MOUSE_LEFT))
		editor->fit = true;

	if (hovered && naui_mouse_pressed(NAUI_MOUSE_MIDDLE))
	{
		editor->panning = true;
		editor->pan_last_mouse = (Naui_Vec2) { (float)naui_mouse_x(), (float)naui_mouse_y() };
	}

	if (editor->panning)
	{
		const Naui_Vec2 current = (Naui_Vec2) { (float)naui_mouse_x(), (float)naui_mouse_y() };
		editor->start_frame -= (double)(current.x - editor->pan_last_mouse.x) * editor->frames_per_pixel;
		editor->pan_last_mouse = current;

		if (naui_mouse_released(NAUI_MOUSE_MIDDLE) || !naui_mouse_down(NAUI_MOUSE_MIDDLE))
			editor->panning = false;
	}

	uph__sample_editor_view_resolve(editor, box.width);

	if (editor->wave_hovered)
	{
		const double frame = editor->start_frame + (double)((float)naui_mouse_x() - box.x) * editor->frames_per_pixel;
		editor->hover_frame = (uint64_t)NAUI_CLAMP(frame, 0.0, (double)(editor->source.frame_count - 1));
	}
}

static double uph__sample_editor_fit_frames_per_pixel(const Uph_SampleEditorState *editor)
{
	const double width = editor->wave_box.width;
	if (width < 1.0)
		return 0.0;

	return fmax((double)editor->source.frame_count / width, UPH_SAMPLE_EDITOR_MIN_FRAMES_PER_PIXEL);
}

static void uph__sample_editor_set_zoom(Uph_SampleEditorState *editor, double frames_per_pixel)
{
	const double width = editor->wave_box.width;
	if (!editor->source.valid || width < 1.0)
		return;

	const double center = editor->start_frame + width * editor->frames_per_pixel * 0.5;
	editor->fit = false;
	editor->frames_per_pixel = frames_per_pixel;
	editor->start_frame = center - width * frames_per_pixel * 0.5;
	uph__sample_editor_view_resolve(editor, width);
}

static double uph__sample_editor_playhead_frame(const Uph_SampleEditorState *editor)
{
	if (editor->playback_length <= 0.0)
		return 0.0;

	const double t = NAUI_CLAMP(uph_sample_preview_position() / editor->playback_length, 0.0, 1.0);
	return t * (double)editor->source.frame_count;
}

static void uph__sample_editor_toggle_playback(void)
{
	if (uph_sample_preview_playing())
	{
		uph_sample_preview_pause();
		return;
	}

	uph_state.shared.song_timeline_playing = false;
	uph_midi_preview_pause();
	uph_sample_preview_play(uph_state.shared.selected_resource.index);
}

static void uph__sample_editor_update_playhead_drag(Uph_SampleEditorState *editor, Leaf_BoundingBox box)
{
	const float mouse_x = (float)naui_mouse_x();
	const float mouse_y = (float)naui_mouse_y();
	const bool over_ruler = mouse_x >= box.x && mouse_x < box.x + box.width && mouse_y >= box.y && mouse_y < box.y + box.height;

	if (!editor->playhead_dragging && over_ruler && editor->panel_hovered && naui_mouse_pressed(NAUI_MOUSE_LEFT))
	{
		editor->playhead_dragging = true;
		editor->playhead_drag_beat = -1.0;
	}

	if (!editor->playhead_dragging)
		return;

	const double total = (double)editor->source.frame_count;
	const double frame = NAUI_CLAMP(editor->start_frame + (double)(mouse_x - box.x) * editor->frames_per_pixel, 0.0, total);
	const double beat = total > 0.0 ? frame / total * editor->playback_length : 0.0;
	if (beat != editor->playhead_drag_beat)
	{
		editor->playhead_drag_beat = beat;
		uph_sample_preview_seek(beat);
	}

	naui_set_cursor(NAUI_CURSOR_HAND);
	if (!naui_mouse_down(NAUI_MOUSE_LEFT))
		editor->playhead_dragging = false;
}

#pragma endregion

#pragma region Formatting

static void uph__sample_editor_format_time(char *out, size_t size, double seconds, int32_t decimals)
{
	if (seconds < 0.0)
		seconds = 0.0;
	decimals = NAUI_CLAMP(decimals, 0, 6);

	int64_t scale = 1;
	for (int32_t i = 0; i < decimals; i++)
		scale *= 10;

	const int64_t units = (int64_t)llround(seconds * (double)scale);
	const int64_t whole = units / scale;
	const int64_t fraction = units % scale;
	const int64_t minutes = whole / 60;
	const int64_t secs = whole % 60;

	if (decimals > 0)
		snprintf(out, size, "%lld:%02lld.%0*lld", (long long)minutes, (long long)secs, (int)decimals, (long long)fraction);
	else
		snprintf(out, size, "%lld:%02lld", (long long)minutes, (long long)secs);
}

static double uph__sample_editor_major_step(double pixels_per_second)
{
	const double min_seconds = (double)NAUI_DPI(UPH_SAMPLE_EDITOR_LABEL_SPACING) / pixels_per_second;
	const double magnitude = pow(10.0, floor(log10(min_seconds)));

	static const double mantissas[] = { 1.0, 2.0, 5.0, 10.0 };
	for (uint32_t i = 0; i < 4; i++)
	{
		if (magnitude * mantissas[i] >= min_seconds)
			return magnitude * mantissas[i];
	}
	return magnitude * 10.0;
}

static int32_t uph__sample_editor_step_decimals(double step)
{
	if (step >= 1.0 - 1e-9)
		return 0;
	return (int32_t)ceil(-log10(step) - 1e-9);
}

static uint32_t uph__sample_editor_step_subdivisions(double step)
{
	const double magnitude = pow(10.0, floor(log10(step) + 1e-9));
	return lround(step / magnitude) == 2 ? 4 : 5;
}

static const char *uph__sample_editor_file_name(const char *path)
{
	const char *name = path;
	for (const char *c = path; *c; c++)
	{
		if (*c == '/' || *c == '\\')
			name = c + 1;
	}
	return name;
}

#pragma endregion

#pragma region Draw callbacks

static Uph_Sample *uph__sample_editor_current_sample(void)
{
	const Uph_ResourceIndex index = uph_state.shared.selected_resource.index;
	if (uph_state.shared.selected_resource.type != UPH_RESOURCE_SAMPLE || index >= (Uph_ResourceIndex)naui_list_len(uph_state.project.samples))
		return NULL;

	return &uph_state.project.samples[index];
}

static float uph__sample_editor_seconds_zoom(const Uph_SampleEditorState *editor)
{
	return (float)((double)editor->source.sample_rate / editor->frames_per_pixel);
}

static float uph__sample_editor_seconds_scroll(const Uph_SampleEditorState *editor)
{
	return (float)(editor->start_frame / editor->frames_per_pixel);
}

static double uph__sample_editor_minor_step(const Uph_SampleEditorState *editor)
{
	const double step = uph__sample_editor_major_step((double)editor->source.sample_rate / editor->frames_per_pixel);
	return step / (double)uph__sample_editor_step_subdivisions(step);
}

static void uph__sample_editor_ruler_draw(Leaf_BoundingBox box, void *user_data)
{
	Uph_SampleEditorState *state = &uph__sample_editor_state;
	const Uph_SampleEditorSource *source = &state->source;
	if (!source->valid)
		return;

	uph__sample_editor_view_resolve(state, box.width);

	Uph_Sample *sample = uph__sample_editor_current_sample();
	const float zoom = uph__sample_editor_seconds_zoom(state);
	const float scroll = uph__sample_editor_seconds_scroll(state);

	bool loop_busy = false;
	if (sample)
	{
		const Uph_ActionSampleSettings before = uph_action_sample_settings_capture(sample);
		loop_busy = uph_loop_region_update(
			&sample->loop_region, &state->loop_drag, box,
			zoom, scroll, uph__sample_editor_minor_step(state),
			!state->playhead_dragging && state->panel_hovered
		);
		if (state->loop_drag.created)
		{
			state->loop_drag.created = false;
			uph_sample_preview_set_loop(true);
		}
		uph__sample_editor_track_edit(state, uph_state.shared.selected_resource.index, &before, sample);
		uph_loop_region_render_ruler(&sample->loop_region, box, zoom, scroll, uph_sample_preview_looping(), uph_state.colors.sample_editor_selection_outline);
	}
	else
		state->loop_drag.mode = UPH_LOOP_DRAG_NONE;

	if (!loop_busy)
		uph__sample_editor_update_playhead_drag(state, box);

	const Leaf_Color sub_color = uph_state.colors.sample_editor_ruler_grid_subbeat;
	const Leaf_Color bar_color = uph_state.colors.sample_editor_ruler_grid_bar;
	const Leaf_Color number_color = uph_state.colors.sample_editor_ruler_grid_text;

	const double sample_rate = (double)source->sample_rate;
	const double fpp = state->frames_per_pixel;
	const double step = uph__sample_editor_major_step(sample_rate / fpp);
	const uint32_t subdivisions = uph__sample_editor_step_subdivisions(step);
	const double minor_step = step / (double)subdivisions;
	const int32_t decimals = uph__sample_editor_step_decimals(step);
	const bool draw_minor = (minor_step * sample_rate / fpp) >= 4.0;

	const double time_start = state->start_frame / sample_rate;
	const double time_end = time_start + (double)box.width * fpp / sample_rate;
	const int64_t first = (int64_t)floor(time_start / minor_step);
	const int64_t last = (int64_t)ceil(time_end / minor_step);

	naui_push_clip_rect(box.x, box.y, box.width, box.height);
	for (int64_t i = first; i <= last; i++)
	{
		const bool is_major = (i % (int64_t)subdivisions) == 0;
		if (!is_major && !draw_minor)
			continue;

		const double time = (double)i * minor_step;
		const float x = uph__sample_editor_frame_to_x(state, box, time * sample_rate);

		naui_draw_line(
			(Naui_Vec2) { x, box.y + box.height * (is_major ? 0.4f : 0.6f) },
			(Naui_Vec2) { x, box.y + box.height },
			is_major ? bar_color : sub_color,
			1.0f
		);

		if (is_major)
		{
			char label[32];
			uph__sample_editor_format_time(label, sizeof(label), time, decimals);
			naui_draw_text((Naui_Vec2) { x + 4.0f, box.y + box.height * 0.4f }, label, NAUI_DPI(13), number_color);
		}
	}

	const float playhead_x = uph__sample_editor_frame_to_x(state, box, uph__sample_editor_playhead_frame(state));
	const int32_t icon_size = NAUI_DPI(16);
	const Naui_Color playhead_color = uph_state.colors.sample_editor_playhead;
	naui_draw_line((Naui_Vec2) { playhead_x, box.y + box.height - icon_size * 0.5f }, (Naui_Vec2) { playhead_x, box.y + box.height }, playhead_color, NAUI_DPI(1));
	naui_draw_image(
		uph_state.icons.playhead,
		(Naui_Vec2) { playhead_x - icon_size * 0.5f, box.y + box.height - icon_size },
		(Naui_Vec2) { icon_size, icon_size },
		playhead_color,
		0.0f,
		NAUI_CORNER_NONE
	);
	naui_pop_clip_rect();
}

static void uph__sample_editor_draw_grid(const Uph_SampleEditorState *editor, Leaf_BoundingBox box)
{
	const Uph_SampleEditorSource *source = &editor->source;
	const Leaf_Color major_color = uph_state.colors.sample_editor_grid_bar;
	const Leaf_Color minor_color = uph_state.colors.sample_editor_grid_subbeat;

	const double sample_rate = (double)source->sample_rate;
	const double fpp = editor->frames_per_pixel;
	const double step = uph__sample_editor_major_step(sample_rate / fpp);
	const uint32_t subdivisions = uph__sample_editor_step_subdivisions(step);
	const double minor_step = step / (double)subdivisions;
	const bool draw_minor = (minor_step * sample_rate / fpp) >= 6.0;

	const double time_start = editor->start_frame / sample_rate;
	const double time_end = time_start + (double)box.width * fpp / sample_rate;
	const int64_t first = (int64_t)floor(time_start / minor_step);
	const int64_t last = (int64_t)ceil(time_end / minor_step);

	for (int64_t i = first; i <= last; i++)
	{
		const bool is_major = (i % (int64_t)subdivisions) == 0;
		if (!is_major && !draw_minor)
			continue;

		const float x = uph__sample_editor_frame_to_x(editor, box, (double)i * minor_step * sample_rate);
		naui_draw_line((Naui_Vec2) { x, box.y }, (Naui_Vec2) { x, box.y + box.height }, is_major ? major_color : minor_color, 1.0f);
	}
}

static void uph__sample_editor_draw_channel(const Uph_SampleEditorState *editor, uint32_t channel, Leaf_BoundingBox lane, Leaf_Color color)
{
	const Uph_SampleEditorSource *source = &editor->source;
	const Naui_List(Uph_ChannelPeak) peaks = source->data->channel_peaks;
	const uint64_t bin_count = (uint64_t)naui_list_len(peaks) / source->channels;

	const double fpp = editor->frames_per_pixel;
	const double start = editor->start_frame;
	const uint64_t total = source->frame_count;
	const uint32_t channels = source->channels;

	const int32_t padding = NAUI_DPI(UPH_SAMPLE_EDITOR_LANE_PADDING);
	const float mid_y = lane.y + lane.height * 0.5f;
	const float half = fmaxf(1.0f, (lane.height - padding * 2.0f) * 0.5f);

	if (fpp <= 1.0)
	{
		const float pixels_per_frame = (float)(1.0 / fpp);
		const bool draw_stems = pixels_per_frame >= NAUI_DPI(UPH_SAMPLE_EDITOR_STEM_MIN_PIXELS);

		Leaf_Color stem_color = color;
		stem_color.a = (uint8_t)(color.a / 3);

		int64_t first = (int64_t)floor(start) - 1;
		int64_t last = (int64_t)ceil(start + (double)lane.width * fpp) + 1;
		if (first < 0) first = 0;
		if (last > (int64_t)total - 1) last = (int64_t)total - 1;

		Naui_Vec2 previous = { 0.0f, 0.0f };
		for (int64_t i = first; i <= last; i++)
		{
			const float amplitude = source->frames[uph__sample_editor_source_frame(source, (uint64_t)i) * channels + channel] * editor->gain;
			const float v = NAUI_CLAMP(amplitude, -1.0f, 1.0f);
			const Naui_Vec2 point = { uph__sample_editor_frame_to_x(editor, lane, (double)i), mid_y - v * half };

			if (draw_stems)
				naui_draw_line((Naui_Vec2) { point.x, mid_y }, point, stem_color, 1.0f);

			if (i > first)
				naui_draw_line(previous, point, color, 1.0f);

			if (draw_stems)
			{
				const int32_t dot = NAUI_DPI(UPH_SAMPLE_EDITOR_DOT_SIZE);
				naui_fill_rect((Naui_Vec2) { point.x - dot * 0.5f, point.y - dot * 0.5f }, (Naui_Vec2) { dot, dot }, color, 0.0f, NAUI_CORNER_NONE);
			}

			previous = point;
		}

		return;
	}

	const bool use_bins = fpp >= (double)UPH_WAVEFORM_BIN_FRAMES * UPH_SAMPLE_EDITOR_MIN_BINS_PER_PIXEL && bin_count > 0;

	const int32_t width = (int32_t)ceilf(lane.width);
	float previous_min = 0.0f;
	float previous_max = 0.0f;
	bool has_previous = false;

	for (int32_t x = 0; x < width; x++)
	{
		const double frame_start = start + (double)x * fpp;
		if (frame_start >= (double)total)
			break;

		double frame_end = frame_start + fpp;
		if (frame_end > (double)total)
			frame_end = (double)total;

		const double src_start = source->reversed ? (double)total - frame_end : frame_start;
		const double src_end = source->reversed ? (double)total - frame_start : frame_end;

		float min_v = FLT_MAX;
		float max_v = -FLT_MAX;

		if (use_bins)
		{
			uint64_t bin_start = (uint64_t)(src_start / UPH_WAVEFORM_BIN_FRAMES);
			uint64_t bin_end = (uint64_t)ceil(src_end / UPH_WAVEFORM_BIN_FRAMES);
			if (bin_end <= bin_start) bin_end = bin_start + 1;
			if (bin_end > bin_count) bin_end = bin_count;

			for (uint64_t b = bin_start; b < bin_end; b++)
			{
				const Uph_ChannelPeak *peak = &peaks[b * channels + channel];
				if (peak->min < min_v) min_v = peak->min;
				if (peak->max > max_v) max_v = peak->max;
			}
		}
		else
		{
			uint64_t i_start = (uint64_t)src_start;
			uint64_t i_end = (uint64_t)ceil(src_end);
			if (i_end <= i_start) i_end = i_start + 1;
			if (i_end > total) i_end = total;

			for (uint64_t i = i_start; i < i_end; i++)
			{
				const float v = source->frames[i * channels + channel];
				if (v < min_v) min_v = v;
				if (v > max_v) max_v = v;
			}
		}

		if (max_v < min_v)
			continue;

		min_v = NAUI_CLAMP(min_v * editor->gain, -1.0f, 1.0f);
		max_v = NAUI_CLAMP(max_v * editor->gain, -1.0f, 1.0f);

		const float raw_min = min_v;
		const float raw_max = max_v;

		if (has_previous)
		{
			if (min_v > previous_max) min_v = previous_max;
			if (max_v < previous_min) max_v = previous_min;
		}
		previous_min = raw_min;
		previous_max = raw_max;
		has_previous = true;

		float top = mid_y - max_v * half;
		float bottom = mid_y - min_v * half;
		if (bottom - top < 1.0f)
		{
			const float center = (top + bottom) * 0.5f;
			top = center - 0.5f;
			bottom = center + 0.5f;
		}

		const float px = lane.x + (float)x + 0.5f;
		naui_draw_line((Naui_Vec2) { px, top }, (Naui_Vec2) { px, bottom }, color, 1.0f);
	}
}

static Leaf_BoundingBox uph__sample_editor_lane_box(Leaf_BoundingBox box, uint32_t channel, uint32_t channels)
{
	const float lane_height = box.height / (float)channels;
	const int32_t lane_top = (int32_t)roundf((float)box.y + lane_height * (float)channel);
	const int32_t lane_bottom = (int32_t)roundf((float)box.y + lane_height * (float)(channel + 1));
	return (Leaf_BoundingBox) { box.x, lane_top, box.width, lane_bottom - lane_top };
}

static void uph__sample_editor_gutter_draw(Leaf_BoundingBox box, void *user_data)
{
	const Uph_SampleEditorState *state = &uph__sample_editor_state;
	const Uph_SampleEditorSource *source = &state->source;
	if (!source->valid)
		return;

	static const float marks[] = { 0.0f, -6.0f, -12.0f };
	const uint32_t channels = source->channels;
	const int32_t font_size = NAUI_DPI(10);
	const int32_t tick = NAUI_DPI(4);
	const int32_t padding = NAUI_DPI(UPH_SAMPLE_EDITOR_LANE_PADDING);
	const Leaf_Color text_color = uph_state.colors.ui_text_disabled;
	const Leaf_Color tick_color = uph_state.colors.sample_editor_ruler_grid_beat;

	naui_fill_rect((Naui_Vec2) { box.x, box.y }, (Naui_Vec2) { box.width, box.height }, uph_state.colors.sample_editor_toolbox_bg, 0.0f, NAUI_CORNER_NONE);
	naui_push_clip_rect(box.x, box.y, box.width, box.height);

	for (uint32_t c = 0; c < channels; c++)
	{
		const Leaf_BoundingBox lane = uph__sample_editor_lane_box(box, c, channels);
		const float mid_y = lane.y + lane.height * 0.5f;
		const float half = fmaxf(1.0f, (lane.height - padding * 2.0f) * 0.5f);
		const bool compact = half < NAUI_DPI(36);

		const char *channel_label = channels == 1 ? "M" : (c == 0 ? "L" : "R");
		const Naui_Vec2 channel_size = naui_measure_text(channel_label, 1, NAUI_DPI(12));
		naui_draw_text((Naui_Vec2) { box.x + NAUI_DPI(6), mid_y - channel_size.y * 0.5f }, channel_label, NAUI_DPI(12), uph_state.colors.ui_text);

		for (int32_t side = -1; side <= 1; side += 2)
		{
			for (uint32_t m = 0; m < (uint32_t)(sizeof(marks) / sizeof(marks[0])); m++)
			{
				if (compact && m > 0)
					break;

				const float y = mid_y - (float)side * uph_db_to_linear(marks[m]) * half;
				char label[16];
				snprintf(label, sizeof(label), "%d", (int)marks[m]);
				const Naui_Vec2 size = naui_measure_text(label, (uint32_t)strlen(label), font_size);

				naui_draw_line((Naui_Vec2) { box.x + box.width - tick, y }, (Naui_Vec2) { box.x + box.width, y }, tick_color, 1.0f);
				naui_draw_text((Naui_Vec2) { box.x + box.width - tick - NAUI_DPI(3) - size.x, NAUI_CLAMP(y - size.y * 0.5f, (float)lane.y, (float)(lane.y + lane.height) - size.y) }, label, font_size, text_color);
			}
		}

		const char *inf_label = "-inf";
		const Naui_Vec2 inf_size = naui_measure_text(inf_label, (uint32_t)strlen(inf_label), font_size);
		naui_draw_line((Naui_Vec2) { box.x + box.width - tick, mid_y }, (Naui_Vec2) { box.x + box.width, mid_y }, tick_color, 1.0f);
		if (!compact)
			naui_draw_text((Naui_Vec2) { box.x + box.width - tick - NAUI_DPI(3) - inf_size.x, mid_y - inf_size.y * 0.5f }, inf_label, font_size, text_color);

		if (c > 0)
			naui_draw_line((Naui_Vec2) { box.x, (float)lane.y }, (Naui_Vec2) { box.x + box.width, (float)lane.y }, uph_state.colors.sample_editor_grid_beat, 1.0f);
	}

	naui_pop_clip_rect();
}

static void uph__sample_editor_wave_draw(Leaf_BoundingBox box, void *user_data)
{
	Uph_SampleEditorState *state = &uph__sample_editor_state;
	const Uph_SampleEditorSource *source = &state->source;
	if (!source->valid)
		return;

	uph__sample_editor_view_resolve(state, box.width);

	const uint32_t channels = source->channels;
	const float lane_height = box.height / (float)channels;
	Leaf_Color accent_color = uph_state.colors.sample_editor_accent;
	accent_color.a = 255;
	const Leaf_Color guide_color = uph_state.colors.sample_editor_grid_subbeat;
	const Leaf_Color zero_color = uph_state.colors.sample_editor_grid_beat;

	naui_push_clip_rect(box.x, box.y, box.width, box.height);

	for (uint32_t c = 0; c < channels; c++)
	{
		naui_fill_rect(
			(Naui_Vec2) { box.x, box.y + lane_height * (float)c },
			(Naui_Vec2) { box.width, lane_height },
			(c % 2) == 0 ? uph_state.colors.sample_editor_row_bg1 : uph_state.colors.sample_editor_row_bg2,
			0.0f,
			NAUI_CORNER_NONE
		);
	}

	uph__sample_editor_draw_grid(state, box);

	const int32_t padding = NAUI_DPI(UPH_SAMPLE_EDITOR_LANE_PADDING);
	const float guide_amplitude = uph_db_to_linear(-6.0f);
	for (uint32_t c = 0; c < channels; c++)
	{
		const Leaf_BoundingBox lane = uph__sample_editor_lane_box(box, c, channels);
		const float mid_y = lane.y + lane.height * 0.5f;
		const float half = fmaxf(1.0f, (lane.height - padding * 2.0f) * 0.5f);

		naui_draw_line((Naui_Vec2) { lane.x, mid_y - half * guide_amplitude }, (Naui_Vec2) { lane.x + lane.width, mid_y - half * guide_amplitude }, guide_color, 1.0f);
		naui_draw_line((Naui_Vec2) { lane.x, mid_y + half * guide_amplitude }, (Naui_Vec2) { lane.x + lane.width, mid_y + half * guide_amplitude }, guide_color, 1.0f);
		naui_draw_line((Naui_Vec2) { lane.x, mid_y }, (Naui_Vec2) { lane.x + lane.width, mid_y }, zero_color, 1.0f);

		uph__sample_editor_draw_channel(state, c, lane, accent_color);

		if (c > 0)
			naui_draw_line((Naui_Vec2) { lane.x, lane.y }, (Naui_Vec2) { lane.x + lane.width, lane.y }, zero_color, 1.0f);
	}

	const float end_x = uph__sample_editor_frame_to_x(state, box, (double)source->frame_count);
	if (end_x < box.x + box.width)
	{
		const float shade_x = fmaxf(end_x, box.x);
		naui_fill_rect((Naui_Vec2) { shade_x, box.y }, (Naui_Vec2) { box.x + box.width - shade_x, box.height }, leaf_rgba(0, 0, 0, 90), 0.0f, NAUI_CORNER_NONE);
		naui_draw_line((Naui_Vec2) { end_x, box.y }, (Naui_Vec2) { end_x, box.y + box.height }, accent_color, 1.0f);
	}

	const Uph_Sample *loop_sample = uph__sample_editor_current_sample();
	if (loop_sample)
		uph_loop_region_render_bounds(&loop_sample->loop_region, (float)box.x, (float)box.y, (float)(box.y + box.height), uph__sample_editor_seconds_zoom(state), uph__sample_editor_seconds_scroll(state), uph_sample_preview_looping(), uph_state.colors.sample_editor_selection_outline);

	const float playhead_x = uph__sample_editor_frame_to_x(state, box, uph__sample_editor_playhead_frame(state));
	naui_draw_line((Naui_Vec2) { playhead_x, box.y }, (Naui_Vec2) { playhead_x, box.y + box.height }, uph_state.colors.sample_editor_playhead, NAUI_DPI(1));

	if (state->wave_hovered && !state->panning)
	{
		const float x = uph__sample_editor_frame_to_x(state, box, (double)state->hover_frame);
		Leaf_Color cursor_color = uph_state.colors.ui_text;
		cursor_color.a = (uint8_t)(cursor_color.a / 3);
		naui_draw_line((Naui_Vec2) { x, box.y }, (Naui_Vec2) { x, box.y + box.height }, cursor_color, 1.0f);
	}

	naui_pop_clip_rect();
}

#pragma endregion

#pragma region Layout

static void uph__sample_editor_render_message(const char *message)
{
	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW },
		.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_CENTER }
	})
	{
		leaf_text(message, {
			.color = uph_state.colors.ui_text_disabled,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE))
		});
	}
}

static void uph__sample_editor_render_label(const char *label)
{
	leaf_text(label, {
		.color = uph_state.colors.ui_text,
		.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_FONT_SIZE))
	});
}

#define uph__sample_editor_sidebar_row(label) \
	leaf({ \
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FRAME_HEIGHT)) }, \
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER }, \
		.child_gap = NAUI_DPI(8), \
		.direction = LEAF_DIRECTION_HORIZONTAL \
	}) \
	for (bool _row_once = (uph__sample_editor_sidebar_label(label), true); _row_once; _row_once = false) \
	leaf({ \
		.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_SIDEBAR_CONTROL_WIDTH)), .height = LEAF_SIZE_FULL }, \
		.child_alignment = { .x = LEAF_ALIGN_X_RIGHT, .y = LEAF_ALIGN_Y_CENTER } \
	})

static void uph__sample_editor_sidebar_label(const char *label)
{
	leaf({ .size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT } })
	{
		uph__sample_editor_render_label(label);
	}
}

static double uph__sample_editor_time_from_scale(uint32_t unit, double scale, double seconds, double bpm)
{
	switch (unit)
	{
		case UPH_SAMPLE_EDITOR_TIME_UNIT_BEATS: return seconds * scale * bpm / 60.0;
		case UPH_SAMPLE_EDITOR_TIME_UNIT_SECONDS: return seconds * scale;
		case UPH_SAMPLE_EDITOR_TIME_UNIT_BPM: return bpm * scale;
		default: return scale;
	}
}

static double uph__sample_editor_time_to_scale(uint32_t unit, double value, double seconds, double bpm)
{
	switch (unit)
	{
		case UPH_SAMPLE_EDITOR_TIME_UNIT_BEATS: return value * 60.0 / (bpm * seconds);
		case UPH_SAMPLE_EDITOR_TIME_UNIT_SECONDS: return value / seconds;
		case UPH_SAMPLE_EDITOR_TIME_UNIT_BPM: return value / bpm;
		default: return value;
	}
}

static void uph__sample_editor_render_time_scale(Uph_SampleEditorState *editor, Uph_Sample *sample, const Uph_SampleEditorSource *source)
{
	static const char *units[UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT] = {
		"Ratio",
		"Beats",
		"Seconds",
		"BPM"
	};
	static const char *formats[UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT] = {
		"%.4f",
		"%.3f",
		"%.3f",
		"%.2f"
	};
	static const float speeds[UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT] = {
		0.01f,
		0.05f,
		0.01f,
		0.1f
	};

	const double seconds = source->valid ? (double)source->frame_count / (double)source->sample_rate : 0.0;
	const double bpm = uph_state.project.bpm > 0.0f ? (double)uph_state.project.bpm : 120.0;

	if (seconds <= 0.0)
		editor->time_unit = UPH_SAMPLE_EDITOR_TIME_UNIT_RATIO;

	const uint32_t unit = editor->time_unit < UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT ? editor->time_unit : UPH_SAMPLE_EDITOR_TIME_UNIT_RATIO;
	const double scale = uph_sample_effective_time_scale(sample, bpm);

	double min_value = uph__sample_editor_time_from_scale(unit, UPH_SAMPLE_EDITOR_TIME_SCALE_MIN, seconds, bpm);
	double max_value = uph__sample_editor_time_from_scale(unit, UPH_SAMPLE_EDITOR_TIME_SCALE_MAX, seconds, bpm);
	if (min_value > max_value)
	{
		const double swap = min_value;
		min_value = max_value;
		max_value = swap;
	}

	static const char *ids[UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT] = {
		"uph_sample_editor_time_scale",
		"uph_sample_editor_time_beats",
		"uph_sample_editor_time_seconds",
		"uph_sample_editor_time_bpm"
	};

	editor->time_value = (float)uph__sample_editor_time_from_scale(unit, scale, seconds, bpm);
	uph__sample_editor_sidebar_row("Time")
	{
		if (uph_ui_drag_float(&editor->time_value, leaf_id(ids[unit]), speeds[unit], (float)min_value, (float)max_value, formats[unit], UPH_UI_DRAG_FLAG_CLAMPED)
			&& editor->time_value > 0.0f)
		{
			const double new_scale = uph__sample_editor_time_to_scale(unit, (double)editor->time_value, seconds, bpm);
			sample->tempo_bpm = (float)bpm;
			sample->time_scale = (float)NAUI_CLAMP(new_scale, UPH_SAMPLE_EDITOR_TIME_SCALE_MIN, UPH_SAMPLE_EDITOR_TIME_SCALE_MAX);
		}
	}

	uint32_t selected = unit;
	uph__sample_editor_sidebar_row("Time unit")
	{
		if (uph_ui_dropdown(units, seconds > 0.0 ? UPH_SAMPLE_EDITOR_TIME_UNIT_COUNT : 1, &selected, leaf_id("uph_sample_editor_time_unit")))
			editor->time_unit = selected;
	}
}

static void uph__sample_editor_set_tempo_follow(Uph_Sample *sample, Uph_SampleMode mode, bool follow_tempo)
{
	const double bpm = uph_state.project.bpm > 0.0f ? (double)uph_state.project.bpm : 120.0;
	const double scale = uph_sample_effective_time_scale(sample, bpm);
	const Uph_Sample before = *sample;

	sample->mode = mode;
	sample->follow_tempo = follow_tempo;
	sample->tempo_bpm = (float)bpm;
	sample->time_scale = (float)NAUI_CLAMP(scale, UPH_SAMPLE_EDITOR_TIME_SCALE_MIN, UPH_SAMPLE_EDITOR_TIME_SCALE_MAX);
	uph_sample_convert_block_offsets((Uph_ResourceIndex)(sample - uph_state.project.samples), &before);
}

static void uph__sample_editor_render_toolbar(Uph_SampleEditorState *editor)
{
	const Uph_SampleEditorSource *source = &editor->source;

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_HEIGHT)) },
		.padding = { .top = 1, .bottom = 1 },
		.color = uph_state.colors.sample_editor_toolbox_border
	})
	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FULL },
		.padding = LEAF_PADDING_AXES(NAUI_DPI(UPH_TOOLBOX_PADDING_X), 0.0f),
		.color = uph_state.colors.sample_editor_toolbox_bg,
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		const Naui_Color bg_color = uph_state.colors.ui_frame_bg;
		const Naui_Color icon_color = uph_state.colors.sample_editor_tool_icon;
		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			const bool playing = uph_sample_preview_playing();

			if (uph_ui_toolbox_button_ex(
				playing ? uph_state.icons.pause : uph_state.icons.play,
				leaf_id("uph_sample_editor_play"),
				playing ? uph_state.colors.sample_editor_pause_icon : uph_state.colors.sample_editor_play_icon,
				NAUI_CORNER_TL | NAUI_CORNER_BL
			)) uph__sample_editor_toggle_playback();

			if (uph_ui_toolbox_button_ex(
				uph_state.icons.stop,
				leaf_id("uph_sample_editor_stop"),
				uph_state.colors.sample_editor_stop_icon,
				NAUI_CORNER_NONE
			)) uph_sample_preview_stop();

			if (uph_ui_toolbox_button_ex(
				uph_state.icons.reset,
				leaf_id("uph_sample_editor_reset"),
				icon_color,
				NAUI_CORNER_NONE
			)) uph_sample_preview_seek(0.0);

			if (uph_ui_toolbox_toggle_button_ex(
				uph_state.icons.loop,
				leaf_id("uph_sample_editor_loop"),
				icon_color,
				NAUI_CORNER_TR | NAUI_CORNER_BR,
				uph_sample_preview_looping()
			)) uph_sample_preview_set_loop(!uph_sample_preview_looping());
		}

		leaf({ .size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_GROUP_GAP)), .height = LEAF_SIZE_FULL } });

		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			if (uph_ui_toolbox_button_ex(
				uph_state.icons.zoom_out,
				leaf_id("uph_sample_editor_zoom_out"),
				icon_color,
				NAUI_CORNER_TL | NAUI_CORNER_BL
			)) uph__sample_editor_set_zoom(editor, editor->frames_per_pixel * UPH_SAMPLE_EDITOR_BUTTON_ZOOM_FACTOR);

			if (uph_ui_toolbox_button_ex(
				uph_state.icons.zoom_in,
				leaf_id("uph_sample_editor_zoom_in"),
				icon_color,
				NAUI_CORNER_TR | NAUI_CORNER_BR
			)) uph__sample_editor_set_zoom(editor, editor->frames_per_pixel / UPH_SAMPLE_EDITOR_BUTTON_ZOOM_FACTOR);
		}

		leaf({ .size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(8)), .height = LEAF_SIZE_FULL } });

		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
			.child_gap = NAUI_DPI(UPH_TOOLBOX_BUTTON_GAP),
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			if (uph_ui_text_button_ex("Fit", leaf_id("uph_sample_editor_zoom_fit"), bg_color, NAUI_CORNER_ALL))
				editor->fit = true;

			if (uph_ui_text_button_ex("1:1", leaf_id("uph_sample_editor_zoom_one"), bg_color, NAUI_CORNER_ALL))
				uph__sample_editor_set_zoom(editor, 1.0);
		}

		leaf({ .size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL } });

		if (source->valid)
		{
			const double sample_rate = (double)source->sample_rate;
			char total[32];
			uph__sample_editor_format_time(total, sizeof(total), (double)source->frame_count / sample_rate, 3);

			char current[32];
			uph__sample_editor_format_time(current, sizeof(current), uph__sample_editor_playhead_frame(editor) / sample_rate, 3);

			char length[40];
			snprintf(length, sizeof(length), "/ %s", total);

			leaf({
				.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
				.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
				.child_gap = NAUI_DPI(8),
				.direction = LEAF_DIRECTION_HORIZONTAL
			})
			{
				leaf_text(current, {
					.color = uph_state.colors.ui_text,
					.font_size = LEAF_SIZE_FIXED(NAUI_DPI(20))
				});
				leaf_text(length, {
					.color = uph_state.colors.ui_text_disabled,
					.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_TOOLBOX_FONT_SIZE))
				});
			}
		}
	}
}

static void uph__sample_editor_render_heading(const char *title)
{
	leaf_text(title, {
		.color = uph_state.colors.ui_text,
		.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE + 2)),
		.wrap_mode = LEAF_TEXT_WRAP_MODE_WORD
	});
}

static void uph__sample_editor_render_separator(void)
{
	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(1) },
		.color = uph_state.colors.sample_editor_toolbox_separator
	});
}

static void uph__sample_editor_render_property(const char *label, const char *value)
{
	leaf({
		.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FIT },
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		leaf({ .size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_PROPERTY_LABEL_WIDTH)), .height = LEAF_SIZE_FIT } })
		{
			leaf_text(label, {
				.color = uph_state.colors.ui_text_disabled,
				.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE - 1))
			});
		}
		leaf({ .size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_PROPERTY_VALUE_WIDTH)), .height = LEAF_SIZE_FIT }, .clip_children = true })
		{
			leaf_text(value, {
				.color = uph_state.colors.ui_text,
				.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE - 1))
			});
		}
	}
}

static void uph__sample_editor_format_db(char *out, size_t size, double amplitude)
{
	if (amplitude <= 1e-9)
		snprintf(out, size, "-inf");
	else
		snprintf(out, size, "%.1f", 20.0 * log10(amplitude));
}

static void uph__sample_editor_render_properties(const Uph_SampleEditorState *editor, const Uph_SampleData *data)
{
	const Uph_SampleEditorSource *source = &editor->source;

	char sample_rate[32], channels[16], length[32], frames[32], peak[24], rms[24], original_rate[32], file[256];
	snprintf(sample_rate, sizeof(sample_rate), "%u Hz", source->sample_rate);
	snprintf(channels, sizeof(channels), "%s", source->channels == 1 ? "Mono" : "Stereo");
	uph__sample_editor_format_time(length, sizeof(length), (double)source->frame_count / (double)source->sample_rate, 3);
	snprintf(frames, sizeof(frames), "%llu", (unsigned long long)source->frame_count);

	const uint64_t sample_count = source->frame_count * source->channels;
	uph__sample_editor_format_db(peak, sizeof(peak), (double)data->peak * editor->gain);
	uph__sample_editor_format_db(rms, sizeof(rms), sample_count ? sqrt(data->sum_squares / (double)sample_count) * editor->gain : 0.0);

	if (data->original_sample_rate)
		snprintf(original_rate, sizeof(original_rate), "%u Hz", data->original_sample_rate);
	else
		snprintf(original_rate, sizeof(original_rate), "-");

	const char *file_name = uph__sample_editor_file_name(data->file_path.data);
	snprintf(file, sizeof(file), "%s", file_name[0] ? file_name : "Recorded");

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(1) },
		.color = uph_state.colors.sample_editor_ruler_border
	});

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
		.padding = LEAF_PADDING_AXES(NAUI_DPI(UPH_SAMPLE_EDITOR_SECTION_PADDING), NAUI_DPI(10)),
		.color = uph_state.colors.sample_editor_toolbox_bg,
		.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_ROUNDING - 1), LEAF_CORNER_BL | LEAF_CORNER_BR),
		.child_gap = NAUI_DPI(6),
		.direction = LEAF_DIRECTION_VERTICAL,
		.clip_children = true
	})
	{
		uph__sample_editor_render_heading("Properties");

		leaf({ .size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FIT }, .child_gap = NAUI_DPI(12), .direction = LEAF_DIRECTION_HORIZONTAL })
		{
			uph__sample_editor_render_property("Sample Rate", sample_rate);
			uph__sample_editor_render_property("Channels", channels);
			uph__sample_editor_render_property("Length", length);
			uph__sample_editor_render_property("Frames", frames);
		}
		leaf({ .size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FIT }, .child_gap = NAUI_DPI(12), .direction = LEAF_DIRECTION_HORIZONTAL })
		{
			uph__sample_editor_render_property("Peak", peak);
			uph__sample_editor_render_property("RMS", rms);
			uph__sample_editor_render_property("Source Rate", original_rate);
			uph__sample_editor_render_property("File", file);
		}
	}
}

static void uph__sample_editor_render_sidebar_toggle(Uph_SampleEditorState *editor)
{
	const int32_t icon_size = NAUI_DPI(UPH_UI_FONT_SIZE);
	if (uph_ui_image_button_ex(
		editor->sidebar_hidden ? uph_state.icons.arrow_right : uph_state.icons.arrow_down,
		leaf_id("uph_sample_editor_sidebar_toggle"),
		(Naui_Vec2){icon_size, icon_size},
		uph_state.colors.ui_text,
		LEAF_COLOR_TRANSPARENT,
		NAUI_CORNER_ALL
	)) editor->sidebar_hidden = !editor->sidebar_hidden;
}

static float uph__sample_editor_sidebar_toggle_width(void)
{
	return NAUI_MAX(leaf_get_bounding_box(leaf_id("uph_sample_editor_sidebar_toggle")).width, NAUI_DPI(UPH_UI_FRAME_HEIGHT));
}

static void uph__sample_editor_render_sidebar_content(Uph_SampleEditorState *editor, Uph_Sample *sample, const Uph_SampleEditorSource *source)
{
	const int32_t section_padding = NAUI_DPI(UPH_SAMPLE_EDITOR_SECTION_PADDING);
	const int32_t card_rounding = NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_ROUNDING);
	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
		.padding = LEAF_PADDING_AXES(section_padding - 1, section_padding - card_rounding),
		.child_gap = NAUI_DPI(8),
		.direction = LEAF_DIRECTION_VERTICAL
	})
	{
		leaf({
			.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIT },
			.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
			.child_gap = NAUI_DPI(8),
			.direction = LEAF_DIRECTION_HORIZONTAL
		})
		{
			leaf({ .size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FIT } })
			{
				uph__sample_editor_render_heading(sample->name.data);
			}
			leaf({ .size = { .width = LEAF_SIZE_FIXED((int32_t)uph__sample_editor_sidebar_toggle_width()), .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FRAME_HEIGHT)) } });
		}
		uph__sample_editor_render_separator();

		leaf_text("Playback", {
			.color = uph_state.colors.ui_text_disabled,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE - 1))
		});

		uph__sample_editor_sidebar_row("Pitch")
		{
			uph_ui_drag_int(&sample->pitch, leaf_id("uph_sample_editor_pitch"), 1, -1200, 1200, "%i", UPH_UI_DRAG_FLAG_CLAMPED);
		}

		uph__sample_editor_render_time_scale(editor, sample, source);

		static const char *sample_modes[] = {
			"Resample",
			"Stretch"
		};

		uint32_t mode = (uint32_t)sample->mode;
		uph__sample_editor_sidebar_row("Mode")
		{
			if (uph_ui_dropdown(sample_modes, 2, &mode, leaf_id("uph_sample_editor_mode")))
				uph__sample_editor_set_tempo_follow(sample, (Uph_SampleMode)mode, sample->follow_tempo);
		}

		uph__sample_editor_sidebar_row("Follow tempo")
		{
			bool follow_tempo = sample->follow_tempo;
			if (uph_ui_checkbox(&follow_tempo, leaf_id("uph_sample_editor_follow_tempo")))
				uph__sample_editor_set_tempo_follow(sample, sample->mode, follow_tempo);
		}

		uph__sample_editor_sidebar_row("Reverse")
		{
			uph_ui_checkbox(&sample->reversed, leaf_id("uph_sample_editor_reversed"));
		}

		uph__sample_editor_render_separator();

		leaf_text("Level", {
			.color = uph_state.colors.ui_text_disabled,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE - 1))
		});

		uph__sample_editor_sidebar_row("Gain")
		{
			float gain_db = NAUI_CLAMP(uph_linear_to_db(sample->gain), UPH_SAMPLE_EDITOR_GAIN_DB_MIN, UPH_SAMPLE_EDITOR_GAIN_DB_MAX);
			if (uph_ui_drag_float(&gain_db, leaf_id("uph_sample_editor_gain"), 0.1f, UPH_SAMPLE_EDITOR_GAIN_DB_MIN, UPH_SAMPLE_EDITOR_GAIN_DB_MAX, "%.2f", UPH_UI_DRAG_FLAG_CLAMPED))
				sample->gain = uph_db_to_linear(gain_db);
		}

		uph__sample_editor_sidebar_row("Normalize")
		{
			uph_ui_checkbox(&sample->normalized, leaf_id("uph_sample_editor_normalized"));
		}
	}
}

static void uph__sample_editor_render_sidebar_panel(Uph_SampleEditorState *editor, Uph_Sample *sample, const Uph_SampleEditorSource *source)
{
	const int32_t section_padding = NAUI_DPI(UPH_SAMPLE_EDITOR_SECTION_PADDING);
	const int32_t card_rounding = NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_ROUNDING);
	leaf({
		.size = { .width = LEAF_SIZE_FIXED(NAUI_DPI(editor->sidebar_width) + section_padding * 2 - 2), .height = LEAF_SIZE_FULL },
		.padding = { .left = 1, .right = 1, .top = card_rounding, .bottom = card_rounding },
		.clip_children = true
	})
	{
		Uph_UIScrollContainer container = uph_ui_begin_scroll_container(UPH_UI_SCROLL_DIRECTION_VERTICAL, &editor->sidebar_scroll, leaf_id("uph_sample_editor_sidebar_scrollbar"));
		uph__sample_editor_render_sidebar_content(editor, sample, source);
		uph_ui_end_scroll_container(&container);
	}
}

static float uph__sample_editor_sidebar_collapse_eased(Uph_SampleEditorState *editor)
{
	const float target = editor->sidebar_hidden ? 1.0f : 0.0f;
	if (!naui_app_animations_enabled())
		editor->sidebar_collapse = target;
	else if (editor->sidebar_collapse < target)
		editor->sidebar_collapse = NAUI_MIN(editor->sidebar_collapse + naui_delta_time() * NAUI_UI_ANIM_SPEED, target);
	else
		editor->sidebar_collapse = NAUI_MAX(editor->sidebar_collapse - naui_delta_time() * NAUI_UI_ANIM_SPEED, target);

	return editor->sidebar_hidden ?
		naui_ease_out_quint(editor->sidebar_collapse) :
		1.0f - naui_ease_out_quint(1.0f - editor->sidebar_collapse);
}

static void uph__sample_editor_render_sidebar(Uph_SampleEditorState *editor, Uph_Sample *sample, const Uph_SampleEditorSource *source)
{
	const float collapse = uph__sample_editor_sidebar_collapse_eased(editor);
	const Leaf_Border border = {
		.width = 1,
		.sides = LEAF_SIDE_ALL,
		.color = uph_state.colors.sample_editor_toolbox_border
	};
	const Leaf_Rounding rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_ROUNDING), LEAF_CORNER_ALL);

	if (collapse >= 1.0f)
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.padding = LEAF_PADDING_AXES(NAUI_DPI(UPH_SAMPLE_EDITOR_SIDEBAR_STRIP_PADDING), NAUI_DPI(UPH_SAMPLE_EDITOR_SECTION_PADDING)),
			.border = border,
			.color = uph_state.colors.sample_editor_toolbox_bg,
			.rounding = rounding,
			.child_alignment = { .x = LEAF_ALIGN_X_CENTER, .y = LEAF_ALIGN_Y_TOP },
			.direction = LEAF_DIRECTION_VERTICAL
		})
		{
			uph__sample_editor_render_sidebar_toggle(editor);
		}
		return;
	}

	const float section_padding = NAUI_DPI(UPH_SAMPLE_EDITOR_SECTION_PADDING);
	const float strip_padding = NAUI_DPI(UPH_SAMPLE_EDITOR_SIDEBAR_STRIP_PADDING);
	const float full_width = NAUI_DPI(editor->sidebar_width) + section_padding * 2.0f;
	const float strip_width = strip_padding * 2.0f + uph__sample_editor_sidebar_toggle_width();
	const float width = full_width + (strip_width - full_width) * collapse;
	const float toggle_margin = section_padding + (strip_padding - section_padding) * collapse;
	const bool splitter_active = editor->sidebar_splitter.hovered || editor->sidebar_splitter.resizing;

	leaf({
		.id = leaf_id("uph_sample_editor_sidebar"),
		.size = { .width = LEAF_SIZE_FIXED((int32_t)width), .height = LEAF_SIZE_FULL },
		.border = {
			.width = 1,
			.sides = LEAF_SIDE_ALL,
			.color = splitter_active ? uph_state.colors.ui_frame_hovered_bg : uph_state.colors.sample_editor_toolbox_border
		},
		.color = uph_state.colors.sample_editor_toolbox_bg,
		.rounding = rounding,
		.clip_children = true
	})
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FULL },
			.transparency = collapse
		})
		{
			uph__sample_editor_render_sidebar_panel(editor, sample, source);
		}

		leaf({
			.size = { .width = LEAF_SIZE_FIT, .height = LEAF_SIZE_FIT },
			.floating = {
				.parent_alignment = { .x = LEAF_ALIGN_X_RIGHT, .y = LEAF_ALIGN_Y_TOP },
				.self_alignment = { .x = LEAF_ALIGN_X_RIGHT, .y = LEAF_ALIGN_Y_TOP },
				.offset = { .x = -toggle_margin, .y = section_padding }
			},
			.positioning = LEAF_POSITIONING_FLOATING_TO_PARENT
		})
		{
			uph__sample_editor_render_sidebar_toggle(editor);
		}
	}
}

static void uph__sample_editor_render_status_item(const char *text, bool separator)
{
	const Leaf_Color dim_color = uph_state.colors.ui_text_disabled;
	if (separator)
	{
		leaf({
			.size = { .width = LEAF_SIZE_FIXED(1), .height = LEAF_SIZE_FIXED(NAUI_DPI(12)) },
			.color = uph_state.colors.sample_editor_toolbox_separator
		});
	}

	leaf_text(text, {
		.color = dim_color,
		.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE - 2))
	});
}

static void uph__sample_editor_render_status_bar(const Uph_SampleEditorState *editor, const Uph_SampleData *data)
{
	const Uph_SampleEditorSource *source = &editor->source;
	const char *file_name = uph__sample_editor_file_name(data->file_path.data);

	char readout[128] = { 0 };
	if (editor->wave_hovered)
	{
		const uint64_t frame = editor->hover_frame;
		char time[32];
		uph__sample_editor_format_time(time, sizeof(time), (double)frame / (double)source->sample_rate, 3);
		int32_t length = snprintf(readout, sizeof(readout), "%s   Frame %llu", time, (unsigned long long)frame);
		const uint64_t src_frame = uph__sample_editor_source_frame(source, frame);
		if (source->channels == 1)
			snprintf(readout + length, sizeof(readout) - (size_t)length, "   %+.4f", source->frames[src_frame]);
		else
			snprintf(readout + length, sizeof(readout) - (size_t)length, "   L %+.4f   R %+.4f", source->frames[src_frame * 2], source->frames[src_frame * 2 + 1]);
	}

	char sample_rate[32], zoom[32];
	snprintf(sample_rate, sizeof(sample_rate), "%u Hz", source->sample_rate);
	const double fit_fpp = uph__sample_editor_fit_frames_per_pixel(editor);
	snprintf(zoom, sizeof(zoom), "Zoom: %.0f%%", editor->frames_per_pixel > 0.0 && fit_fpp > 0.0 ? fit_fpp / editor->frames_per_pixel * 100.0 : 100.0);

	leaf({
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_STATUS_HEIGHT)) },
		.padding = LEAF_PADDING_AXES(NAUI_DPI(UPH_SAMPLE_EDITOR_SECTION_PADDING), 0.0f),
		.border = {
			.width = 1,
			.sides = LEAF_SIDE_TOP,
			.color = uph_state.colors.sample_editor_toolbox_border
		},
		.color = uph_state.colors.sample_editor_toolbox_bg,
		.child_alignment = { .x = LEAF_ALIGN_X_LEFT, .y = LEAF_ALIGN_Y_CENTER },
		.child_gap = NAUI_DPI(10),
		.direction = LEAF_DIRECTION_HORIZONTAL,
		.clip_children = true
	})
	{
		leaf_text(file_name[0] ? file_name : "Recorded", {
			.color = uph_state.colors.ui_text,
			.font_size = LEAF_SIZE_FIXED(NAUI_DPI(UPH_UI_FONT_SIZE - 2))
		});

		leaf({ .size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL } });

		if (readout[0])
			uph__sample_editor_render_status_item(readout, false);

		uph__sample_editor_render_status_item(sample_rate, readout[0] != 0);
		uph__sample_editor_render_status_item(source->channels == 1 ? "Mono" : "Stereo", true);
		uph__sample_editor_render_status_item(zoom, true);
	}
}

#pragma endregion

void uph_sample_editor_init(void)
{
	Uph_SampleEditorState *state = &uph__sample_editor_state;
	memset(state, 0, sizeof(*state));
	state->sidebar_width = UPH_SAMPLE_EDITOR_SIDEBAR_WIDTH;
	state->fit = true;
}

void uph_sample_editor_reset_interaction(void)
{
	Uph_SampleEditorState *state = &uph__sample_editor_state;
	uph__sample_editor_commit_edit(state);
	state->panning = false;
	state->wave_hovered = false;
	state->has_last_sample = false;
	state->playhead_dragging = false;
	state->sidebar_splitter.resizing = false;
	state->loop_drag.mode = UPH_LOOP_DRAG_NONE;
	uph_sample_preview_pause();
}

void uph_sample_editor_update(void)
{
	Uph_SampleEditorState *state = &uph__sample_editor_state;
	Uph_Project *project = &uph_state.project;
	const Uph_ResourceIndex index = uph_state.shared.selected_resource.index;

	if (state->edit_active && (state->edit_index != index || (!naui_mouse_down(NAUI_MOUSE_LEFT) && !uph_ui_any_textfield_active())))
		uph__sample_editor_commit_edit(state);

	if (index >= (Uph_ResourceIndex)naui_list_len(project->samples))
	{
		uph_sample_editor_reset_interaction();
		uph__sample_editor_render_message("No sample is selected.");
		return;
	}

	Uph_Sample *sample = &project->samples[index];
	const Uph_SampleData *data = NULL;
	if (sample->data_index < (Uph_ResourceIndex)naui_list_len(project->sample_data))
		data = &project->sample_data[sample->data_index];

	if (!data)
	{
		uph_sample_editor_reset_interaction();
		uph__sample_editor_render_message("This sample has no audio data.");
		return;
	}

	if (!state->has_last_sample || state->last_sample != index)
	{
		state->last_sample = index;
		state->has_last_sample = true;
		state->fit = true;
		state->panning = false;
		state->playhead_dragging = false;
		state->loop_drag.mode = UPH_LOOP_DRAG_NONE;
		uph_sample_preview_stop();
	}

	Uph_SampleEditorSource *source = &state->source;
	source->data = data;
	source->frames = data->frames;
	source->frame_count = data->frame_count;
	source->channels = data->channel_type == UPH_SAMPLE_STEREO ? 2 : 1;
	source->sample_rate = uph_state.settings.audio.sample_rate;
	source->reversed = sample->reversed;
	source->valid = source->frames && source->frame_count > 0 && source->sample_rate > 0;
	state->gain = uph_sample_gain(sample, data);
	state->playback_length = uph_sample_preview_length(sample, data);

	if (naui_panel_focused() == uph_state.panels.resource_editor && naui_keybind_pressed(uph_state.settings.keybinds.play_pause) && !uph_ui_any_menu_open() && !uph_ui_any_textfield_active())
		uph__sample_editor_toggle_playback();


	const Leaf_ID wave_id = leaf_id("uph_sample_editor_wave");
	const Leaf_ID area_id = leaf_id("uph_sample_editor_area");
	const int32_t card_gap = NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_GAP);
	state->wave_box = leaf_get_bounding_box(wave_id);
	state->panel_hovered = naui_panel_is_hovered(naui_panel_current());
	state->wave_hovered = source->valid && leaf_hovered(wave_id) && state->panel_hovered;

	const float max_sidebar_width = leaf_get_bounding_box(area_id).width * UPH_SAMPLE_EDITOR_SIDEBAR_MAX_RATIO / naui_app_dpi_scale() - UPH_SAMPLE_EDITOR_SECTION_PADDING * 2.0f;
	const bool splitter_enabled = !state->sidebar_hidden && state->sidebar_collapse <= 0.0f && !state->panning && !state->playhead_dragging && state->loop_drag.mode == UPH_LOOP_DRAG_NONE;
	if (uph_ui_splitter_update(&state->sidebar_splitter, leaf_get_bounding_box(leaf_id("uph_sample_editor_sidebar")), (float)card_gap, &state->sidebar_width, UPH_SAMPLE_EDITOR_SIDEBAR_MIN_WIDTH, max_sidebar_width, splitter_enabled))
		state->wave_hovered = false;

	uph__sample_editor_update_input(state, state->wave_box);

	uph__sample_editor_render_toolbar(state);

	leaf({
		.id = area_id,
		.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW },
		.padding = LEAF_PADDING_ALL(card_gap),
		.color = uph_state.colors.panel_body_bg,
		.child_gap = card_gap,
		.direction = LEAF_DIRECTION_HORIZONTAL
	})
	{
		const Uph_ActionSampleSettings before = uph_action_sample_settings_capture(sample);
		uph__sample_editor_render_sidebar(state, sample, source);
		uph__sample_editor_track_edit(state, index, &before, sample);

		leaf({
			.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL },
			.padding = LEAF_PADDING_ALL(1),
			.border = {
				.width = 1,
				.sides = LEAF_SIDE_ALL,
				.color = uph_state.colors.sample_editor_toolbox_border
			},
			.color = uph_state.colors.sample_editor_toolbox_bg,
			.rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_ROUNDING), LEAF_CORNER_ALL),
			.direction = LEAF_DIRECTION_VERTICAL,
			.clip_children = true
		})
		{
			if (!source->valid)
				uph__sample_editor_render_message("Nothing to display yet.");
			else
			{
				const int32_t ruler_height = (int32_t)NAUI_DPI(UPH_SAMPLE_EDITOR_RULER_HEIGHT);
				const int32_t gutter_width = (int32_t)NAUI_DPI(UPH_SAMPLE_EDITOR_GUTTER_WIDTH);
				const int32_t inner_rounding = NAUI_DPI(UPH_SAMPLE_EDITOR_CARD_ROUNDING - 1);
				const Leaf_Color separator_color = uph_state.colors.sample_editor_ruler_border;
				leaf({
					.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(ruler_height) },
					.direction = LEAF_DIRECTION_HORIZONTAL
				})
				{
					leaf({
						.size = { .width = LEAF_SIZE_FIXED(gutter_width), .height = LEAF_SIZE_FULL },
						.color = uph_state.colors.sample_editor_toolbox_bg,
						.rounding = LEAF_ROUNDING_FIXED(inner_rounding, LEAF_CORNER_TL)
					});
					leaf({
						.size = { .width = LEAF_SIZE_FIXED(1), .height = LEAF_SIZE_FULL },
						.color = separator_color
					});
					leaf({
						.custom_draw = uph__sample_editor_ruler_draw,
						.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL },
						.color = uph_state.colors.sample_editor_ruler_bg,
						.rounding = LEAF_ROUNDING_FIXED(inner_rounding, LEAF_CORNER_TR)
					});
				}

				leaf({
					.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_FIXED(1) },
					.color = separator_color
				});

				leaf({
					.size = { .width = LEAF_SIZE_FULL, .height = LEAF_SIZE_GROW },
					.direction = LEAF_DIRECTION_HORIZONTAL
				})
				{
					leaf({
						.custom_draw = uph__sample_editor_gutter_draw,
						.size = { .width = LEAF_SIZE_FIXED(gutter_width), .height = LEAF_SIZE_FULL }
					});
					leaf({
						.size = { .width = LEAF_SIZE_FIXED(1), .height = LEAF_SIZE_FULL },
						.color = separator_color
					});
					leaf({
						.id = wave_id,
						.custom_draw = uph__sample_editor_wave_draw,
						.size = { .width = LEAF_SIZE_GROW, .height = LEAF_SIZE_FULL }
					});
				}

				uph__sample_editor_render_properties(state, data);
			}
		}
	}

	uph__sample_editor_render_status_bar(state, data);
}