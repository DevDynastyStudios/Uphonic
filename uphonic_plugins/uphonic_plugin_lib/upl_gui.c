#define UPL_KNOB_START_ANGLE	2.35619449f
#define UPL_KNOB_SWEEP			4.71238898f
#define UPL_KNOB_DRAG_RANGE		200.0f
#define UPL_FINE_SCALE			0.1f
#define UPL_WHEEL_STEP			0.05f

typedef struct
{
	Upl_Plugin *current;
	Upl_Theme theme;
}
Upl_GuiState;

static Upl_GuiState upl__gui_state = {
	.theme = {
		.background = { 24, 25, 29, 255 },
		.panel = { 34, 36, 41, 255 },
		.track = { 52, 55, 62, 255 },
		.accent = { 255, 145, 77, 255 },
		.accent_hover = { 255, 172, 120, 255 },
		.thumb = { 230, 232, 236, 255 },
		.text = { 230, 232, 236, 255 },
		.text_dim = { 140, 145, 155, 255 },
		.font_size = 14,
		.rounding = 6
	}
};

#pragma region Context

Upl_Plugin *upl_current(void)
{
	return upl__gui_state.current;
}

float upl_scale(void)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	return plugin ? plugin->gui.scale : 1.0f;
}

void upl_redraw(void)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (plugin)
		upl__gui_mark_dirty(plugin);
}

Upl_Theme *upl_theme(void)
{
	return &upl__gui_state.theme;
}

#pragma endregion

#pragma region Input

static void upl__gui_mark_dirty(Upl_Plugin *plugin)
{
	plugin->gui.dirty_frames = 2;
}

static void upl__input_mouse_move(Upl_Plugin *plugin, int32_t x, int32_t y)
{
	Upl_Input *input = &plugin->gui.input;
	input->x = x;
	input->y = y;
	input->inside = true;
	upl__gui_mark_dirty(plugin);
}

static void upl__input_mouse_button(Upl_Plugin *plugin, Upl_MouseButton button, bool down)
{
	Upl_Input *input = &plugin->gui.input;
	if (button >= UPL_MOUSE_BUTTON_COUNT || input->down[button] == down)
		return;

	input->down[button] = down;
	upl__gui_mark_dirty(plugin);

	if (!down)
	{
		input->released[button] = true;
		return;
	}

	input->pressed[button] = true;

	const double now = upl__time();
	const int32_t dx = input->x - input->last_click_x;
	const int32_t dy = input->y - input->last_click_y;
	const bool close = dx * dx + dy * dy <= UPL_DOUBLE_CLICK_DISTANCE * UPL_DOUBLE_CLICK_DISTANCE;

	if (close && now - input->last_click_time[button] <= UPL_DOUBLE_CLICK_TIME)
	{
		input->double_clicked[button] = true;
		input->last_click_time[button] = 0.0;
	}
	else
	{
		input->last_click_time[button] = now;
	}

	input->last_click_x = input->x;
	input->last_click_y = input->y;
}

static void upl__input_mouse_wheel(Upl_Plugin *plugin, float delta)
{
	plugin->gui.input.wheel += delta;
	upl__gui_mark_dirty(plugin);
}

static void upl__input_mouse_leave(Upl_Plugin *plugin)
{
	plugin->gui.input.inside = false;
	upl__gui_mark_dirty(plugin);
}

static void upl__input_set_shift(Upl_Plugin *plugin, bool down)
{
	plugin->gui.input.shift = down;
}

static void upl__input_key_state(Upl_Input *input, Upl_Key key, bool down, bool repeat)
{
	if (down)
	{
		input->key_pressed[key] |= !input->key_down[key];
		input->key_repeated[key] |= !input->key_down[key] || repeat;
	}
	else
	{
		input->key_released[key] |= input->key_down[key];
	}

	input->key_down[key] = down;
}

static void upl__input_key(Upl_Plugin *plugin, Upl_Key key, bool down, bool repeat)
{
	static const Upl_Key generic[] = { UPL_KEY_SHIFT, UPL_KEY_CONTROL, UPL_KEY_ALT };

	Upl_Input *input = &plugin->gui.input;
	if (key == UPL_KEY_NONE)
		return;

	upl__input_key_state(input, key, down, repeat);
	upl__gui_mark_dirty(plugin);

	if (key < UPL_KEY_LSHIFT || key > UPL_KEY_RALT)
		return;

	const uint32_t pair = (uint32_t)(key - UPL_KEY_LSHIFT) / 2;
	const Upl_Key left = (Upl_Key)(UPL_KEY_LSHIFT + pair * 2);
	upl__input_key_state(input, generic[pair], input->key_down[left] || input->key_down[left + 1], repeat);
	input->shift = input->key_down[UPL_KEY_SHIFT];
}

static void upl__input_text(Upl_Plugin *plugin, uint32_t codepoint)
{
	Upl_Input *input = &plugin->gui.input;
	if (codepoint < 0x20 || codepoint == 0x7F || (codepoint >= 0xF700 && codepoint <= 0xF8FF))
		return;

	char bytes[4];
	const size_t count = upl_utf8_encode(codepoint, bytes);
	if (count == 0 || input->text_length + count >= UPL_TEXT_INPUT_SIZE)
		return;

	memcpy(input->text + input->text_length, bytes, count);
	input->text_length += (uint32_t)count;
	input->text[input->text_length] = '\0';
	upl__gui_mark_dirty(plugin);
}

static void upl__input_focus(Upl_Plugin *plugin, bool focused)
{
	Upl_Input *input = &plugin->gui.input;
	input->focused = focused;
	upl__gui_mark_dirty(plugin);
	if (focused)
		return;

	for (uint32_t key = 0; key < UPL_KEY_COUNT; key++)
		upl__input_key_state(input, (Upl_Key)key, false, false);

	input->shift = false;
}

static void upl__input_end_frame(Upl_Input *input)
{
	memset(input->pressed, 0, sizeof(input->pressed));
	memset(input->released, 0, sizeof(input->released));
	memset(input->double_clicked, 0, sizeof(input->double_clicked));
	memset(input->key_pressed, 0, sizeof(input->key_pressed));
	memset(input->key_repeated, 0, sizeof(input->key_repeated));
	memset(input->key_released, 0, sizeof(input->key_released));
	input->text[0] = '\0';
	input->text_length = 0;
	input->wheel = 0.0f;
}

static Upl_Input *upl__input_current(void)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	return plugin ? &plugin->gui.input : NULL;
}

int32_t upl_mouse_x(void)
{
	Upl_Input *input = upl__input_current();
	return input ? input->x : 0;
}

int32_t upl_mouse_y(void)
{
	Upl_Input *input = upl__input_current();
	return input ? input->y : 0;
}

bool upl_mouse_down(Upl_MouseButton button)
{
	Upl_Input *input = upl__input_current();
	return input && button < UPL_MOUSE_BUTTON_COUNT && input->down[button];
}

bool upl_mouse_pressed(Upl_MouseButton button)
{
	Upl_Input *input = upl__input_current();
	return input && button < UPL_MOUSE_BUTTON_COUNT && input->pressed[button];
}

bool upl_mouse_released(Upl_MouseButton button)
{
	Upl_Input *input = upl__input_current();
	return input && button < UPL_MOUSE_BUTTON_COUNT && input->released[button];
}

bool upl_mouse_double_clicked(Upl_MouseButton button)
{
	Upl_Input *input = upl__input_current();
	return input && button < UPL_MOUSE_BUTTON_COUNT && input->double_clicked[button];
}

float upl_mouse_wheel(void)
{
	Upl_Input *input = upl__input_current();
	return input ? input->wheel : 0.0f;
}

bool upl_shift_down(void)
{
	Upl_Input *input = upl__input_current();
	return input && input->shift;
}

bool upl_key_down(Upl_Key key)
{
	Upl_Input *input = upl__input_current();
	return input && input->key_down[key];
}

bool upl_key_pressed(Upl_Key key)
{
	Upl_Input *input = upl__input_current();
	return input && input->key_pressed[key];
}

bool upl_key_pressed_repeat(Upl_Key key)
{
	Upl_Input *input = upl__input_current();
	return input && input->key_repeated[key];
}

bool upl_key_released(Upl_Key key)
{
	Upl_Input *input = upl__input_current();
	return input && input->key_released[key];
}

const char *upl_text_input(void)
{
	Upl_Input *input = upl__input_current();
	return input ? input->text : "";
}

bool upl_keyboard_focused(void)
{
	Upl_Input *input = upl__input_current();
	return input && input->focused;
}

static void upl__ime_clear_composition(Upl_Plugin *plugin)
{
	Upl_Ime *ime = &plugin->gui.ime;
	ime->composing = false;
	ime->text[0] = '\0';
	ime->length = 0;
	ime->cursor = 0;
	ime->clause_count = 0;
	upl__gui_mark_dirty(plugin);
}

static void upl__ime_push_clause(Upl_Plugin *plugin, int32_t start, int32_t end, bool target)
{
	Upl_Ime *ime = &plugin->gui.ime;
	if (end <= start)
		return;

	if (ime->clause_count == UPL_IME_MAX_CLAUSES)
	{
		Upl_ImeClause *last = &ime->clauses[UPL_IME_MAX_CLAUSES - 1];
		last->end = end;
		last->target = last->target || target;
		return;
	}

	ime->clauses[ime->clause_count++] = (Upl_ImeClause) { .start = start, .end = end, .target = target };
}

void upl_ime_set_mode(Upl_ImeMode mode)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin || plugin->gui.ime.mode == mode)
		return;

	plugin->gui.ime.mode = mode;
	if (mode != UPL_IME_MODE_TEXT)
		upl__ime_clear_composition(plugin);

	if (plugin->gui.window)
		upl__ime_platform_set_mode(plugin, mode);
}

Upl_ImeMode upl_ime_get_mode(void)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	return plugin ? plugin->gui.ime.mode : UPL_IME_MODE_OFF;
}

void upl_ime_set_area(int32_t x, int32_t y, int32_t width, int32_t height, int32_t caret_x)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin)
		return;

	Upl_Ime *ime = &plugin->gui.ime;
	if (ime->area_x == x && ime->area_y == y && ime->area_width == width && ime->area_height == height && ime->caret_x == caret_x)
		return;

	ime->area_x = x;
	ime->area_y = y;
	ime->area_width = width;
	ime->area_height = height;
	ime->caret_x = caret_x;
	if (plugin->gui.window)
		upl__ime_platform_apply_area(plugin);
}

bool upl_ime_get_composition(Upl_ImeComposition *out)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin)
		return false;

	Upl_Ime *ime = &plugin->gui.ime;
	if (ime->mode != UPL_IME_MODE_TEXT || ime->length <= 0)
		return false;

	if (ime->clause_count == 0)
		upl__ime_push_clause(plugin, 0, ime->length, false);

	if (out)
	{
		*out = (Upl_ImeComposition) {
			.text = ime->text,
			.length = ime->length,
			.cursor = ime->cursor,
			.clauses = ime->clauses,
			.clause_count = ime->clause_count
		};
	}

	return true;
}

void upl_ime_cancel(void)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin)
		return;

	if (plugin->gui.window)
		upl__ime_platform_cancel(plugin);

	upl__ime_clear_composition(plugin);
}

const char *upl_key_name(Upl_Key key)
{
	switch (key)
	{
		case UPL_KEY_BACKSPACE: return "Backspace";
		case UPL_KEY_TAB: return "Tab";
		case UPL_KEY_ENTER: return "Enter";
		case UPL_KEY_SHIFT: return "Shift";
		case UPL_KEY_CONTROL: return "Ctrl";
		case UPL_KEY_ALT: return UPL_KEY_ALT_NAME;
		case UPL_KEY_PAUSE: return "Pause";
		case UPL_KEY_CAPITAL: return "CapsLock";
		case UPL_KEY_ESCAPE: return "Escape";
		case UPL_KEY_SPACE: return "Space";
		case UPL_KEY_PAGE_UP: return "PageUp";
		case UPL_KEY_PAGE_DOWN: return "PageDown";
		case UPL_KEY_END: return "End";
		case UPL_KEY_HOME: return "Home";
		case UPL_KEY_LEFT: return "Left";
		case UPL_KEY_UP: return "Up";
		case UPL_KEY_RIGHT: return "Right";
		case UPL_KEY_DOWN: return "Down";
		case UPL_KEY_PRINT_SCREEN: return "PrintScreen";
		case UPL_KEY_INSERT: return "Insert";
		case UPL_KEY_DELETE: return "Delete";

		case UPL_KEY_0: return "0"; case UPL_KEY_1: return "1"; case UPL_KEY_2: return "2";
		case UPL_KEY_3: return "3"; case UPL_KEY_4: return "4"; case UPL_KEY_5: return "5";
		case UPL_KEY_6: return "6"; case UPL_KEY_7: return "7"; case UPL_KEY_8: return "8";
		case UPL_KEY_9: return "9";

		case UPL_KEY_A: return "A"; case UPL_KEY_B: return "B"; case UPL_KEY_C: return "C";
		case UPL_KEY_D: return "D"; case UPL_KEY_E: return "E"; case UPL_KEY_F: return "F";
		case UPL_KEY_G: return "G"; case UPL_KEY_H: return "H"; case UPL_KEY_I: return "I";
		case UPL_KEY_J: return "J"; case UPL_KEY_K: return "K"; case UPL_KEY_L: return "L";
		case UPL_KEY_M: return "M"; case UPL_KEY_N: return "N"; case UPL_KEY_O: return "O";
		case UPL_KEY_P: return "P"; case UPL_KEY_Q: return "Q"; case UPL_KEY_R: return "R";
		case UPL_KEY_S: return "S"; case UPL_KEY_T: return "T"; case UPL_KEY_U: return "U";
		case UPL_KEY_V: return "V"; case UPL_KEY_W: return "W"; case UPL_KEY_X: return "X";
		case UPL_KEY_Y: return "Y"; case UPL_KEY_Z: return "Z";

		case UPL_KEY_LSUPER: return "L" UPL_KEY_SUPER_NAME;
		case UPL_KEY_RSUPER: return "R" UPL_KEY_SUPER_NAME;
		case UPL_KEY_APPS: return "Menu";

		case UPL_KEY_NUMPAD0: return "Num0"; case UPL_KEY_NUMPAD1: return "Num1";
		case UPL_KEY_NUMPAD2: return "Num2"; case UPL_KEY_NUMPAD3: return "Num3";
		case UPL_KEY_NUMPAD4: return "Num4"; case UPL_KEY_NUMPAD5: return "Num5";
		case UPL_KEY_NUMPAD6: return "Num6"; case UPL_KEY_NUMPAD7: return "Num7";
		case UPL_KEY_NUMPAD8: return "Num8"; case UPL_KEY_NUMPAD9: return "Num9";
		case UPL_KEY_MULTIPLY: return "Num*";
		case UPL_KEY_ADD: return "Num+";
		case UPL_KEY_SUBTRACT: return "Num-";
		case UPL_KEY_DECIMAL: return "Num.";
		case UPL_KEY_DIVIDE: return "Num/";
		case UPL_KEY_NUMPAD_EQUAL: return "Num=";

		case UPL_KEY_F1: return "F1"; case UPL_KEY_F2: return "F2"; case UPL_KEY_F3: return "F3";
		case UPL_KEY_F4: return "F4"; case UPL_KEY_F5: return "F5"; case UPL_KEY_F6: return "F6";
		case UPL_KEY_F7: return "F7"; case UPL_KEY_F8: return "F8"; case UPL_KEY_F9: return "F9";
		case UPL_KEY_F10: return "F10"; case UPL_KEY_F11: return "F11"; case UPL_KEY_F12: return "F12";
		case UPL_KEY_F13: return "F13"; case UPL_KEY_F14: return "F14"; case UPL_KEY_F15: return "F15";
		case UPL_KEY_F16: return "F16"; case UPL_KEY_F17: return "F17"; case UPL_KEY_F18: return "F18";
		case UPL_KEY_F19: return "F19"; case UPL_KEY_F20: return "F20"; case UPL_KEY_F21: return "F21";
		case UPL_KEY_F22: return "F22"; case UPL_KEY_F23: return "F23"; case UPL_KEY_F24: return "F24";

		case UPL_KEY_NUMLOCK: return "NumLock";
		case UPL_KEY_SCROLL: return "ScrollLock";

		case UPL_KEY_LSHIFT: return "LShift";
		case UPL_KEY_RSHIFT: return "RShift";
		case UPL_KEY_LCONTROL: return "LCtrl";
		case UPL_KEY_RCONTROL: return "RCtrl";
		case UPL_KEY_LALT: return "L" UPL_KEY_ALT_NAME;
		case UPL_KEY_RALT: return "R" UPL_KEY_ALT_NAME;

		case UPL_KEY_SEMICOLON: return ";";
		case UPL_KEY_APOSTROPHE: return "'";
		case UPL_KEY_EQUAL: return "=";
		case UPL_KEY_COMMA: return ",";
		case UPL_KEY_MINUS: return "-";
		case UPL_KEY_PERIOD: return ".";
		case UPL_KEY_SLASH: return "/";
		case UPL_KEY_GRAVE: return "`";
		case UPL_KEY_LBRACKET: return "[";
		case UPL_KEY_BACKSLASH: return "\\";
		case UPL_KEY_RBRACKET: return "]";

		default: return NULL;
	}
}

#pragma endregion

#pragma region Frame

static Leaf_Dimensions upl__leaf_measure_text(const char *text, uint32_t length, int32_t font_size, const Leaf_TextConfig *config)
{
	return upl_measure_text(text, length, font_size, config->font_id);
}

static void upl__gui_update_size(Upl_Plugin *plugin)
{
	Upl_Gui *gui = &plugin->gui;
	gui->width = (int32_t)ceilf((float)upl_descriptor.gui_width * gui->scale);
	gui->height = (int32_t)ceilf((float)upl_descriptor.gui_height * gui->scale);
	upl__gui_mark_dirty(plugin);
}

static void upl__gui_create(Upl_Plugin *plugin)
{
	Upl_Gui *gui = &plugin->gui;
	Leaf_Context *previous = leaf_ctx;
	leaf_init();
	leaf_set_measure_text(upl__leaf_measure_text);
	gui->leaf = leaf_ctx;
	leaf_ctx = previous;

	if (gui->scale <= 0.0f)
		gui->scale = 1.0f;

	gui->drag.param = -1;
	gui->input = (Upl_Input) { 0 };
	gui->ime = (Upl_Ime) { 0 };
	gui->created = true;
	upl__gui_update_size(plugin);
}

static void upl__gui_destroy(Upl_Plugin *plugin)
{
	Upl_Gui *gui = &plugin->gui;
	if (plugin->file_dialog.pending)
		upl__file_dialog_cancel(plugin);

	if (gui->window)
		upl__window_destroy(plugin);

	if (gui->leaf)
	{
		Leaf_Context *previous = leaf_ctx;
		leaf_ctx = gui->leaf;
		leaf_shutdown();
		leaf_ctx = previous == gui->leaf ? NULL : previous;
	}

	*gui = (Upl_Gui) { .scale = gui->scale };
}

static void upl__gui_draw(Upl_Plugin *plugin)
{
	Upl_GuiState *state = &upl__gui_state;
	Upl_Gui *gui = &plugin->gui;
	const bool tracking = gui->input.inside || gui->input.down[UPL_MOUSE_LEFT] || gui->input.down[UPL_MOUSE_RIGHT] || gui->input.down[UPL_MOUSE_MIDDLE];

	Leaf_Context *previous = leaf_ctx;
	leaf_ctx = gui->leaf;
	state->current = plugin;

	leaf_begin_frame(gui->width, gui->height);
	leaf_set_pointer_pos(tracking ? gui->input.x : INT32_MIN / 2, tracking ? gui->input.y : INT32_MIN / 2);
	if (upl_descriptor.ui)
		upl_descriptor.ui(plugin);
	const Leaf_RenderCmdList commands = leaf_end_frame();

	upl__renderer_begin(gui->width, gui->height, state->theme.background);
	upl__render_commands(&commands);

	state->current = NULL;
	leaf_ctx = previous;
	upl__input_end_frame(&gui->input);
}

static void upl__gui_tick(Upl_Plugin *plugin)
{
	Upl_Gui *gui = &plugin->gui;
	if (!gui->created || !gui->window)
		return;

	upl__window_poll(plugin);
	upl__file_dialog_poll(plugin);
	if (!gui->window)
		return;

	if (atomic_exchange(&plugin->ui_dirty, false))
		upl__gui_mark_dirty(plugin);

	if (gui->dirty_frames == 0)
		return;

	gui->dirty_frames--;
	upl__window_redraw(plugin);
}

#pragma endregion

#pragma region File Dialog

static void upl__file_dialog_finish(Upl_Plugin *plugin, const char *path)
{
	Upl_FileDialogState *state = &plugin->file_dialog;
	if (!state->pending)
		return;

	const Upl_FileDialogCallback callback = state->callback;
	void *user_data = state->user_data;
	*state = (Upl_FileDialogState) { 0 };

	callback(plugin, path && path[0] ? path : NULL, user_data);
	upl__gui_mark_dirty(plugin);
}

bool upl_open_file_dialog(Upl_Plugin *plugin, const Upl_FileDialog *dialog, Upl_FileDialogCallback callback, void *user_data)
{
	static const Upl_FileDialog empty = { 0 };

	if (!plugin || !callback || plugin->file_dialog.pending || !plugin->gui.window)
		return false;

	plugin->file_dialog = (Upl_FileDialogState) {
		.callback = callback,
		.user_data = user_data,
		.pending = true
	};

	if (upl__file_dialog_begin(plugin, dialog ? dialog : &empty))
		return true;

	plugin->file_dialog = (Upl_FileDialogState) { 0 };
	return false;
}

#pragma endregion

#pragma region Widgets

typedef struct
{
	float value;
	bool highlighted;
}
Upl_WidgetDrawData;

static bool upl__param_drag(Upl_Plugin *plugin, uint32_t param, Leaf_ID id, float range)
{
	Upl_Gui *gui = &plugin->gui;
	Upl_Input *input = &gui->input;
	bool changed = false;

	if (gui->drag.param < 0 && leaf_hovered(id))
	{
		if (input->double_clicked[UPL_MOUSE_LEFT])
		{
			upl_param_begin_gesture(plugin, param);
			upl_param_set(plugin, param, upl_descriptor.params[param].default_value);
			upl_param_end_gesture(plugin, param);
			return true;
		}

		if (input->pressed[UPL_MOUSE_LEFT])
		{
			gui->drag = (Upl_WidgetDrag) { (int32_t)param, (float)input->y, upl_param_normalized(plugin, param) };
			upl_param_begin_gesture(plugin, param);
		}
		else if (input->wheel != 0.0f)
		{
			const float step = input->shift ? UPL_WHEEL_STEP * UPL_FINE_SCALE : UPL_WHEEL_STEP;
			upl_param_begin_gesture(plugin, param);
			upl_param_set_normalized(plugin, param, upl_param_normalized(plugin, param) + input->wheel * step);
			upl_param_end_gesture(plugin, param);
			changed = true;
		}
	}

	if (gui->drag.param != (int32_t)param)
		return changed;

	const float delta = gui->drag.start_y - (float)input->y;
	gui->drag.start_y = (float)input->y;
	gui->drag.start_value += (double)(delta / (range * gui->scale)) * (input->shift ? UPL_FINE_SCALE : 1.0f);
	gui->drag.start_value = fmin(fmax(gui->drag.start_value, 0.0), 1.0);
	upl_param_set_normalized(plugin, param, gui->drag.start_value);

	if (!input->down[UPL_MOUSE_LEFT])
	{
		upl_param_end_gesture(plugin, param);
		gui->drag.param = -1;
	}

	return true;
}

static void upl__knob_draw(Leaf_BoundingBox box, void *user_data)
{
	const Upl_WidgetDrawData *data = (const Upl_WidgetDrawData *)user_data;
	const Upl_Theme *theme = &upl__gui_state.theme;
	const float scale = upl_scale();
	const float line_width = 4.0f * scale;
	const float cx = (float)box.x + (float)box.width * 0.5f;
	const float cy = (float)box.y + (float)box.height * 0.5f;
	const float radius = fminf((float)box.width, (float)box.height) * 0.5f - line_width;
	const float value_angle = UPL_KNOB_START_ANGLE + UPL_KNOB_SWEEP * data->value;
	const Leaf_Color accent = data->highlighted ? theme->accent_hover : theme->accent;

	upl_stroke_arc(cx, cy, radius, UPL_KNOB_START_ANGLE, UPL_KNOB_START_ANGLE + UPL_KNOB_SWEEP, theme->track, line_width);
	upl_stroke_arc(cx, cy, radius, UPL_KNOB_START_ANGLE, value_angle, accent, line_width);
	upl_fill_circle(cx, cy, radius - line_width * 1.5f, theme->panel);

	const float inner = radius - line_width * 2.5f;
	upl_draw_line(cx + cosf(value_angle) * inner * 0.35f, cy + sinf(value_angle) * inner * 0.35f, cx + cosf(value_angle) * inner, cy + sinf(value_angle) * inner, theme->thumb, 2.5f * scale);
}

static void upl__slider_draw(Leaf_BoundingBox box, void *user_data)
{
	const Upl_WidgetDrawData *data = (const Upl_WidgetDrawData *)user_data;
	const Upl_Theme *theme = &upl__gui_state.theme;
	const float track_height = fminf((float)box.height, 6.0f * upl_scale());
	const float thumb_radius = (float)box.height * 0.5f;
	const float usable = fmaxf((float)box.width - thumb_radius * 2.0f, 0.0f);
	const float thumb_x = (float)box.x + thumb_radius + usable * data->value;
	const float cy = (float)box.y + (float)box.height * 0.5f;
	const float track_x = (float)box.x + thumb_radius;

	upl_fill_rect(track_x, cy - track_height * 0.5f, usable, track_height, theme->track, track_height * 0.5f);
	upl_fill_rect(track_x, cy - track_height * 0.5f, thumb_x - track_x, track_height, data->highlighted ? theme->accent_hover : theme->accent, track_height * 0.5f);
	upl_fill_circle(thumb_x, cy, thumb_radius * 0.8f, theme->thumb);
}

static void upl__toggle_draw(Leaf_BoundingBox box, void *user_data)
{
	const Upl_WidgetDrawData *data = (const Upl_WidgetDrawData *)user_data;
	const Upl_Theme *theme = &upl__gui_state.theme;
	const float height = (float)box.height;
	const float radius = height * 0.5f;
	const float inset = 3.0f * upl_scale();
	const bool on = data->value >= 0.5f;
	const Leaf_Color background = on ? (data->highlighted ? theme->accent_hover : theme->accent) : theme->track;
	const float thumb_x = on ? (float)(box.x + box.width) - radius : (float)box.x + radius;

	upl_fill_rect((float)box.x, (float)box.y, (float)box.width, height, background, radius);
	upl_fill_circle(thumb_x, (float)box.y + radius, radius - inset, theme->thumb);
}

bool upl_knob(uint32_t param, int32_t size)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin || param >= upl_descriptor.param_count)
		return false;

	const Leaf_ID id = leaf_id_indexed("upl_knob", param);
	const bool changed = upl__param_drag(plugin, param, id, UPL_KNOB_DRAG_RANGE);
	Upl_WidgetDrawData data = {
		.value = (float)upl_param_normalized(plugin, param),
		.highlighted = plugin->gui.drag.param == (int32_t)param || (plugin->gui.drag.param < 0 && leaf_hovered(id))
	};

	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FIXED(size), .height = LEAF_SIZE_FIXED(size) },
		.custom_draw = upl__knob_draw,
		.custom_draw_data = LEAF_DATA_SLICE(data)
	}) {}

	return changed;
}

bool upl_slider(uint32_t param, int32_t width, int32_t height)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin || param >= upl_descriptor.param_count)
		return false;

	Upl_Gui *gui = &plugin->gui;
	Upl_Input *input = &gui->input;
	const Leaf_ID id = leaf_id_indexed("upl_slider", param);
	const Leaf_BoundingBox box = leaf_get_bounding_box(id);
	const float thumb_radius = (float)box.height * 0.5f;
	const float usable = fmaxf((float)box.width - thumb_radius * 2.0f, 1.0f);
	bool changed = false;

	if (gui->drag.param < 0 && leaf_hovered(id))
	{
		if (input->double_clicked[UPL_MOUSE_LEFT])
		{
			upl_param_begin_gesture(plugin, param);
			upl_param_set(plugin, param, upl_descriptor.params[param].default_value);
			upl_param_end_gesture(plugin, param);
			changed = true;
		}
		else if (input->pressed[UPL_MOUSE_LEFT])
		{
			gui->drag = (Upl_WidgetDrag) { (int32_t)param, 0.0f, 0.0 };
			upl_param_begin_gesture(plugin, param);
		}
		else if (input->wheel != 0.0f)
		{
			const float step = input->shift ? UPL_WHEEL_STEP * UPL_FINE_SCALE : UPL_WHEEL_STEP;
			upl_param_begin_gesture(plugin, param);
			upl_param_set_normalized(plugin, param, upl_param_normalized(plugin, param) + input->wheel * step);
			upl_param_end_gesture(plugin, param);
			changed = true;
		}
	}

	if (gui->drag.param == (int32_t)param)
	{
		upl_param_set_normalized(plugin, param, ((float)input->x - (float)box.x - thumb_radius) / usable);
		changed = true;

		if (!input->down[UPL_MOUSE_LEFT])
		{
			upl_param_end_gesture(plugin, param);
			gui->drag.param = -1;
		}
	}

	Upl_WidgetDrawData data = {
		.value = (float)upl_param_normalized(plugin, param),
		.highlighted = gui->drag.param == (int32_t)param || (gui->drag.param < 0 && leaf_hovered(id))
	};

	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FIXED(width), .height = LEAF_SIZE_FIXED(height) },
		.custom_draw = upl__slider_draw,
		.custom_draw_data = LEAF_DATA_SLICE(data)
	}) {}

	return changed;
}

bool upl_toggle(uint32_t param, int32_t width, int32_t height)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin || param >= upl_descriptor.param_count)
		return false;

	const Leaf_ID id = leaf_id_indexed("upl_toggle", param);
	const bool hovered = plugin->gui.drag.param < 0 && leaf_hovered(id);
	bool changed = false;

	if (hovered && plugin->gui.input.pressed[UPL_MOUSE_LEFT])
	{
		const bool on = upl_param_normalized(plugin, param) >= 0.5;
		upl_param_begin_gesture(plugin, param);
		upl_param_set_normalized(plugin, param, on ? 0.0 : 1.0);
		upl_param_end_gesture(plugin, param);
		changed = true;
	}

	Upl_WidgetDrawData data = {
		.value = (float)upl_param_normalized(plugin, param),
		.highlighted = hovered
	};

	leaf({
		.id = id,
		.size = { .width = LEAF_SIZE_FIXED(width), .height = LEAF_SIZE_FIXED(height) },
		.custom_draw = upl__toggle_draw,
		.custom_draw_data = LEAF_DATA_SLICE(data)
	}) {}

	return changed;
}

void upl_param_label(uint32_t param, Leaf_Color color, int32_t font_size)
{
	Upl_Plugin *plugin = upl__gui_state.current;
	if (!plugin || param >= upl_descriptor.param_count)
		return;

	char text[64];
	upl_param_text(plugin, param, upl_param(plugin, param), text, sizeof(text));
	leaf_text(text, { .color = color, .font_size = LEAF_SIZE_FIXED(font_size) });
}

#pragma endregion
