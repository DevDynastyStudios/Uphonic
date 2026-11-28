#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <errno.h>
#include <wchar.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>

#define UPL_WINDOW_API CLAP_WINDOW_API_X11
#define UPL_USE_HOST_TIMER 1
#define UPL_WINDOW_LOGICAL_SIZE 0

#define UPL_X11_DIALOG_PATH_SIZE 4096
#define UPL_X11_DIALOG_TEXT_SIZE 1024
#define UPL_X11_KEY_TEXT_SIZE 32
#define UPL_X11_IME_MAX_CHARS 256
#define UPL_X11_EVENT_MASK (ExposureMask | PointerMotionMask | ButtonPressMask | ButtonReleaseMask | EnterWindowMask | LeaveWindowMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask | FocusChangeMask)

extern char **environ;

typedef struct
{
	Display *display;
	Window window;
	Colormap colormap;
	Upl_GlSurface *surface;
	XIM im;
	XIC ic;
	XIMStyle im_style;
	XFontSet im_fontset;
	XICCallback preedit_callbacks[4];
	uint32_t preedit_chars[UPL_X11_IME_MAX_CHARS];
	XIMFeedback preedit_feedback[UPL_X11_IME_MAX_CHARS];
	int32_t preedit_length;
	int32_t preedit_caret;
	bool focused;
}
Upl_X11Window;

typedef struct
{
	pid_t pid;
	int fd;
	size_t length;
	bool overflow;
	char path[UPL_X11_DIALOG_PATH_SIZE];
}
Upl_X11FileDialog;

static double upl__time(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static FILE *upl__file_open(const char *path)
{
	return fopen(path, "rb");
}

static void upl__directory_each(const char *path, void (*callback)(void *user_data, const char *name), void *user_data)
{
	DIR *directory = opendir(path);
	if (!directory)
		return;

	for (struct dirent *entry = readdir(directory); entry; entry = readdir(directory))
	{
		if (entry->d_name[0] != '.')
			callback(user_data, entry->d_name);
	}

	closedir(directory);
}

static void upl__x11_ime_sync_preedit(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	Upl_Ime *ime = &plugin->gui.ime;
	upl__ime_clear_composition(plugin);
	ime->composing = true;

	int32_t out = 0;
	int32_t cursor = -1;
	int32_t clause_start = 0;
	XIMFeedback clause_feedback = 0;
	for (int32_t i = 0; i < window->preedit_length; i++)
	{
		if (i == window->preedit_caret)
			cursor = out;

		char bytes[4];
		const int32_t count = (int32_t)upl_utf8_encode_or_replace(window->preedit_chars[i], bytes);
		if (out + count >= UPL_IME_MAX_TEXT)
			break;

		const XIMFeedback feedback = window->preedit_feedback[i];
		if (i > 0 && feedback != clause_feedback)
		{
			upl__ime_push_clause(plugin, clause_start, out, (clause_feedback & (XIMReverse | XIMHighlight)) != 0);
			clause_start = out;
		}

		clause_feedback = feedback;
		memcpy(ime->text + out, bytes, (size_t)count);
		out += count;
	}

	upl__ime_push_clause(plugin, clause_start, out, (clause_feedback & (XIMReverse | XIMHighlight)) != 0);
	ime->text[out] = '\0';
	ime->length = out;
	ime->cursor = cursor < 0 ? out : cursor;
}

static void upl__x11_ime_reset_preedit(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	window->preedit_length = 0;
	window->preedit_caret = 0;
	upl__ime_clear_composition(plugin);
}

static int upl__x11_preedit_start(XIC ic, XPointer client_data, XPointer call_data)
{
	(void)ic;
	(void)call_data;
	Upl_Plugin *plugin = (Upl_Plugin *)client_data;
	upl__x11_ime_reset_preedit(plugin);
	plugin->gui.ime.composing = true;
	return UPL_X11_IME_MAX_CHARS;
}

static int upl__x11_preedit_done(XIC ic, XPointer client_data, XPointer call_data)
{
	(void)ic;
	(void)call_data;
	upl__x11_ime_reset_preedit((Upl_Plugin *)client_data);
	return 0;
}

static int upl__x11_preedit_draw(XIC ic, XPointer client_data, XPointer call_data)
{
	(void)ic;
	Upl_Plugin *plugin = (Upl_Plugin *)client_data;
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	const XIMPreeditDrawCallbackStruct *draw = (const XIMPreeditDrawCallbackStruct *)call_data;
	const XIMText *text = draw->text;

	const int32_t length = window->preedit_length;
	const int32_t first = draw->chg_first < 0 ? 0 : draw->chg_first > length ? length : draw->chg_first;
	const int32_t removed = draw->chg_length < 0 ? 0 : draw->chg_length > length - first ? length - first : draw->chg_length;

	if (text && !text->string.multi_byte)
	{
		for (int32_t i = 0; i < removed && i < (int32_t)text->length; i++)
			window->preedit_feedback[first + i] = text->feedback ? text->feedback[i] : 0;
	}
	else
	{
		uint32_t inserted[UPL_X11_IME_MAX_CHARS];
		int32_t inserted_count = 0;

		if (text && text->encoding_is_wchar)
		{
			for (; inserted_count < (int32_t)text->length && inserted_count < UPL_X11_IME_MAX_CHARS; inserted_count++)
				inserted[inserted_count] = (uint32_t)text->string.wide_char[inserted_count];
		}
		else if (text)
		{
			wchar_t wide[UPL_X11_IME_MAX_CHARS];
			const size_t converted = mbstowcs(wide, text->string.multi_byte, UPL_X11_IME_MAX_CHARS);
			if (converted != (size_t)-1)
			{
				for (; inserted_count < (int32_t)converted; inserted_count++)
					inserted[inserted_count] = (uint32_t)wide[inserted_count];
			}
		}

		const int32_t tail = length - first - removed;
		if (first + inserted_count + tail > UPL_X11_IME_MAX_CHARS)
			inserted_count = UPL_X11_IME_MAX_CHARS - first - tail;

		memmove(window->preedit_chars + first + inserted_count, window->preedit_chars + first + removed, (size_t)tail * sizeof(uint32_t));
		memmove(window->preedit_feedback + first + inserted_count, window->preedit_feedback + first + removed, (size_t)tail * sizeof(XIMFeedback));

		for (int32_t i = 0; i < inserted_count; i++)
		{
			window->preedit_chars[first + i] = inserted[i];
			window->preedit_feedback[first + i] = (text->feedback && i < (int32_t)text->length) ? text->feedback[i] : 0;
		}

		window->preedit_length = first + inserted_count + tail;
	}

	const int32_t caret = draw->caret;
	window->preedit_caret = caret < 0 ? 0 : caret > window->preedit_length ? window->preedit_length : caret;
	upl__x11_ime_sync_preedit(plugin);
	return 0;
}

static int upl__x11_preedit_caret(XIC ic, XPointer client_data, XPointer call_data)
{
	(void)ic;
	Upl_Plugin *plugin = (Upl_Plugin *)client_data;
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	XIMPreeditCaretCallbackStruct *caret = (XIMPreeditCaretCallbackStruct *)call_data;

	int32_t position = window->preedit_caret;
	switch (caret->direction)
	{
		case XIMForwardChar: position++; break;
		case XIMBackwardChar: position--; break;
		case XIMAbsolutePosition: position = caret->position; break;
		case XIMLineStart: position = 0; break;
		case XIMLineEnd: position = window->preedit_length; break;
		default: break;
	}

	if (position < 0)
		position = 0;
	if (position > window->preedit_length)
		position = window->preedit_length;

	window->preedit_caret = position;
	caret->position = position;
	upl__x11_ime_sync_preedit(plugin);
	return 0;
}

static void upl__x11_ime_destroyed(XIM im, XPointer client_data, XPointer call_data)
{
	(void)im;
	(void)call_data;
	Upl_Plugin *plugin = (Upl_Plugin *)client_data;
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (!window)
		return;

	window->im = NULL;
	window->ic = NULL;
	upl__x11_ime_reset_preedit(plugin);
}

static XFontSet upl__x11_ime_fontset(Upl_X11Window *window)
{
	if (!window->im_fontset)
	{
		char **missing = NULL;
		int missing_count = 0;
		char *fallback = NULL;
		window->im_fontset = XCreateFontSet(window->display, "-*-*-*-*-*-*-*-*-*-*-*-*-*-*", &missing, &missing_count, &fallback);
		if (missing)
			XFreeStringList(missing);
	}

	return window->im_fontset;
}

static XIC upl__x11_ime_create_ic(Upl_Plugin *plugin, XIMStyle style)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	XVaNestedList preedit_attributes = NULL;
	XPoint spot = { 0, 0 };

	if (style & XIMPreeditCallbacks)
	{
		const XICProc procs[4] = { upl__x11_preedit_start, upl__x11_preedit_done, upl__x11_preedit_draw, upl__x11_preedit_caret };
		for (int32_t i = 0; i < 4; i++)
			window->preedit_callbacks[i] = (XICCallback) { .client_data = (XPointer)plugin, .callback = procs[i] };

		preedit_attributes = XVaCreateNestedList(0,
			XNPreeditStartCallback, &window->preedit_callbacks[0],
			XNPreeditDoneCallback, &window->preedit_callbacks[1],
			XNPreeditDrawCallback, &window->preedit_callbacks[2],
			XNPreeditCaretCallback, &window->preedit_callbacks[3],
			NULL);
	}
	else if (style & XIMPreeditPosition)
	{
		XFontSet fontset = upl__x11_ime_fontset(window);
		if (!fontset)
			return NULL;

		preedit_attributes = XVaCreateNestedList(0, XNSpotLocation, &spot, XNFontSet, fontset, NULL);
	}

	if (!preedit_attributes)
		return XCreateIC(window->im, XNInputStyle, style, XNClientWindow, window->window, XNFocusWindow, window->window, NULL);

	XIC ic = XCreateIC(window->im, XNInputStyle, style, XNClientWindow, window->window, XNFocusWindow, window->window, XNPreeditAttributes, preedit_attributes, NULL);
	XFree(preedit_attributes);
	return ic;
}

static bool upl__x11_ime_create_best_ic(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	XIMStyles *styles = NULL;
	if (XGetIMValues(window->im, XNQueryInputStyle, &styles, NULL) || !styles)
		return false;

	const XIMStyle preedit_mask = XIMPreeditArea | XIMPreeditCallbacks | XIMPreeditPosition | XIMPreeditNothing | XIMPreeditNone;
	const XIMStyle preferred[] = { XIMPreeditCallbacks, XIMPreeditPosition, XIMPreeditNothing, XIMPreeditNone };

	for (size_t p = 0; p < sizeof(preferred) / sizeof(preferred[0]) && !window->ic; p++)
	{
		for (uint16_t i = 0; i < styles->count_styles && !window->ic; i++)
		{
			const XIMStyle style = styles->supported_styles[i];
			const XIMStyle status = style & ~preedit_mask;
			if ((style & preedit_mask) != preferred[p] || (status != XIMStatusNothing && status != XIMStatusNone))
				continue;

			window->ic = upl__x11_ime_create_ic(plugin, style);
			if (window->ic)
				window->im_style = style;
		}
	}

	XFree(styles);
	return window->ic != NULL;
}

static void upl__ime_platform_apply_area(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (!window->ic || !(window->im_style & (XIMPreeditPosition | XIMPreeditCallbacks)))
		return;

	const Upl_Ime *ime = &plugin->gui.ime;
	XPoint spot = { .x = (short)(ime->area_x + ime->caret_x), .y = (short)(ime->area_y + ime->area_height) };
	XVaNestedList attributes = XVaCreateNestedList(0, XNSpotLocation, &spot, NULL);
	XSetICValues(window->ic, XNPreeditAttributes, attributes, NULL);
	XFree(attributes);
}

static void upl__ime_platform_cancel(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (!window->ic || ((window->im_style & XIMPreeditCallbacks) && window->preedit_length == 0))
		return;

	char *discarded = XmbResetIC(window->ic);
	if (discarded)
		XFree(discarded);

	window->preedit_length = 0;
	window->preedit_caret = 0;
}

static void upl__ime_platform_set_mode(Upl_Plugin *plugin, Upl_ImeMode mode)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (!window->ic)
		return;

	if (mode == UPL_IME_MODE_TEXT)
	{
		if (window->focused)
			XSetICFocus(window->ic);

		upl__ime_platform_apply_area(plugin);
		return;
	}

	upl__ime_platform_cancel(plugin);
	XUnsetICFocus(window->ic);
}

static void upl__x11_ime_open(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (XSupportsLocale())
		XSetLocaleModifiers("");

	window->im = XOpenIM(window->display, NULL, NULL, NULL);
	if (!window->im)
		return;

	XIMCallback destroy = { .client_data = (XPointer)plugin, .callback = upl__x11_ime_destroyed };
	XSetIMValues(window->im, XNDestroyCallback, &destroy, NULL);

	if (!upl__x11_ime_create_best_ic(plugin))
	{
		XCloseIM(window->im);
		window->im = NULL;
		return;
	}

	long filter_events = 0;
	XGetICValues(window->ic, XNFilterEvents, &filter_events, NULL);
	XSelectInput(window->display, window->window, UPL_X11_EVENT_MASK | filter_events);
	XUnsetICFocus(window->ic);
}

static void upl__x11_ime_close(Upl_X11Window *window)
{
	if (window->ic)
		XDestroyIC(window->ic);
	if (window->im)
		XCloseIM(window->im);
	if (window->im_fontset)
		XFreeFontSet(window->display, window->im_fontset);

	window->ic = NULL;
	window->im = NULL;
	window->im_fontset = NULL;
}

static bool upl__window_create(Upl_Plugin *plugin, const clap_window_t *parent)
{
	if (strcmp(parent->api, CLAP_WINDOW_API_X11) != 0)
		return false;

	Display *display = XOpenDisplay(NULL);
	if (!display)
		return false;

	const int screen = DefaultScreen(display);
	GLXFBConfig config;
	XVisualInfo *visual = NULL;
	if (!upl__gl_choose_config(display, screen, &config, &visual))
	{
		XCloseDisplay(display);
		return false;
	}

	const Colormap colormap = XCreateColormap(display, RootWindow(display, screen), visual->visual, AllocNone);
	XSetWindowAttributes attributes = {
		.background_pixel = 0,
		.border_pixel = 0,
		.colormap = colormap,
		.event_mask = UPL_X11_EVENT_MASK
	};

	const Window handle = XCreateWindow(
		display,
		(Window)parent->x11,
		0, 0,
		(unsigned int)plugin->gui.width, (unsigned int)plugin->gui.height,
		0,
		visual->depth,
		InputOutput,
		visual->visual,
		CWBackPixel | CWBorderPixel | CWColormap | CWEventMask,
		&attributes
	);
	XFree(visual);

	Upl_GlSurface *surface = handle ? upl__gl_surface_create(display, screen, handle, config) : NULL;
	if (!surface)
	{
		if (handle)
			XDestroyWindow(display, handle);
		XFreeColormap(display, colormap);
		XCloseDisplay(display);
		return false;
	}

	Upl_X11Window *window = (Upl_X11Window *)calloc(1, sizeof(Upl_X11Window));
	window->display = display;
	window->window = handle;
	window->colormap = colormap;
	window->surface = surface;
	plugin->gui.window = window;

	XkbSetDetectableAutoRepeat(display, True, NULL);
	upl__x11_ime_open(plugin);

	if (plugin->gui.visible)
		XMapWindow(display, handle);

	XFlush(display);
	return true;
}

static void upl__window_destroy(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (!window)
		return;

	upl__x11_ime_close(window);

	upl__gl_surface_destroy(window->surface);
	XDestroyWindow(window->display, window->window);
	XFreeColormap(window->display, window->colormap);
	XCloseDisplay(window->display);
	free(window);
	plugin->gui.window = NULL;
}

static void upl__window_resize(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	XResizeWindow(window->display, window->window, (unsigned int)plugin->gui.width, (unsigned int)plugin->gui.height);
	XFlush(window->display);
}

static void upl__window_set_visible(Upl_Plugin *plugin, bool visible)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (visible)
		XMapRaised(window->display, window->window);
	else
		XUnmapWindow(window->display, window->window);

	XFlush(window->display);
}

static void upl__window_redraw(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	if (!upl__gl_begin(window->surface, plugin->gui.width, plugin->gui.height))
		return;

	upl__gui_draw(plugin);
	upl__gl_end(window->surface);
}

static Upl_MouseButton upl__x11_button(unsigned int button)
{
	switch (button)
	{
		case Button1: return UPL_MOUSE_LEFT;
		case Button2: return UPL_MOUSE_MIDDLE;
		case Button3: return UPL_MOUSE_RIGHT;
		default: return UPL_MOUSE_BUTTON_COUNT;
	}
}

static Upl_Key upl__x11_key(KeySym keysym)
{
	if (keysym >= XK_a && keysym <= XK_z)
		return (Upl_Key)(UPL_KEY_A + (keysym - XK_a));
	if (keysym >= XK_A && keysym <= XK_Z)
		return (Upl_Key)(UPL_KEY_A + (keysym - XK_A));
	if (keysym >= XK_0 && keysym <= XK_9)
		return (Upl_Key)(UPL_KEY_0 + (keysym - XK_0));
	if (keysym >= XK_KP_0 && keysym <= XK_KP_9)
		return (Upl_Key)(UPL_KEY_NUMPAD0 + (keysym - XK_KP_0));
	if (keysym >= XK_F1 && keysym <= XK_F24)
		return (Upl_Key)(UPL_KEY_F1 + (keysym - XK_F1));

	switch (keysym)
	{
		case XK_BackSpace: return UPL_KEY_BACKSPACE;
		case XK_Tab: case XK_ISO_Left_Tab: return UPL_KEY_TAB;
		case XK_Return: case XK_KP_Enter: return UPL_KEY_ENTER;
		case XK_Pause: return UPL_KEY_PAUSE;
		case XK_Caps_Lock: return UPL_KEY_CAPITAL;
		case XK_Escape: return UPL_KEY_ESCAPE;
		case XK_space: return UPL_KEY_SPACE;
		case XK_Prior: return UPL_KEY_PAGE_UP;
		case XK_Next: return UPL_KEY_PAGE_DOWN;
		case XK_End: return UPL_KEY_END;
		case XK_Home: return UPL_KEY_HOME;
		case XK_Left: return UPL_KEY_LEFT;
		case XK_Up: return UPL_KEY_UP;
		case XK_Right: return UPL_KEY_RIGHT;
		case XK_Down: return UPL_KEY_DOWN;
		case XK_Print: return UPL_KEY_PRINT_SCREEN;
		case XK_Insert: return UPL_KEY_INSERT;
		case XK_Delete: return UPL_KEY_DELETE;
		case XK_Help: return UPL_KEY_HELP;
		case XK_Super_L: return UPL_KEY_LSUPER;
		case XK_Super_R: return UPL_KEY_RSUPER;
		case XK_Menu: return UPL_KEY_APPS;
		case XK_KP_Insert: return UPL_KEY_NUMPAD0;
		case XK_KP_End: return UPL_KEY_NUMPAD1;
		case XK_KP_Down: return UPL_KEY_NUMPAD2;
		case XK_KP_Next: return UPL_KEY_NUMPAD3;
		case XK_KP_Left: return UPL_KEY_NUMPAD4;
		case XK_KP_Begin: return UPL_KEY_NUMPAD5;
		case XK_KP_Right: return UPL_KEY_NUMPAD6;
		case XK_KP_Home: return UPL_KEY_NUMPAD7;
		case XK_KP_Up: return UPL_KEY_NUMPAD8;
		case XK_KP_Prior: return UPL_KEY_NUMPAD9;
		case XK_KP_Multiply: return UPL_KEY_MULTIPLY;
		case XK_KP_Add: return UPL_KEY_ADD;
		case XK_KP_Separator: return UPL_KEY_SEPARATOR;
		case XK_KP_Subtract: return UPL_KEY_SUBTRACT;
		case XK_KP_Decimal: case XK_KP_Delete: return UPL_KEY_DECIMAL;
		case XK_KP_Divide: return UPL_KEY_DIVIDE;
		case XK_KP_Equal: return UPL_KEY_NUMPAD_EQUAL;
		case XK_Num_Lock: return UPL_KEY_NUMLOCK;
		case XK_Scroll_Lock: return UPL_KEY_SCROLL;
		case XK_Shift_L: return UPL_KEY_LSHIFT;
		case XK_Shift_R: return UPL_KEY_RSHIFT;
		case XK_Control_L: return UPL_KEY_LCONTROL;
		case XK_Control_R: return UPL_KEY_RCONTROL;
		case XK_Alt_L: case XK_Meta_L: return UPL_KEY_LALT;
		case XK_Alt_R: case XK_Meta_R: case XK_ISO_Level3_Shift: return UPL_KEY_RALT;
		case XK_semicolon: return UPL_KEY_SEMICOLON;
		case XK_apostrophe: return UPL_KEY_APOSTROPHE;
		case XK_equal: return UPL_KEY_EQUAL;
		case XK_comma: return UPL_KEY_COMMA;
		case XK_minus: return UPL_KEY_MINUS;
		case XK_period: return UPL_KEY_PERIOD;
		case XK_slash: return UPL_KEY_SLASH;
		case XK_grave: return UPL_KEY_GRAVE;
		case XK_bracketleft: return UPL_KEY_LBRACKET;
		case XK_backslash: return UPL_KEY_BACKSLASH;
		case XK_bracketright: return UPL_KEY_RBRACKET;
		default: return UPL_KEY_NONE;
	}
}

static void upl__x11_key_text(Upl_Plugin *plugin, Upl_X11Window *window, XKeyEvent *event)
{
	char text[UPL_X11_KEY_TEXT_SIZE];
	KeySym keysym = NoSymbol;
	int length = 0;

	if (window->ic)
	{
		Status status = 0;
		length = Xutf8LookupString(window->ic, event, text, (int)sizeof(text) - 1, &keysym, &status);
		if (status != XLookupChars && status != XLookupBoth)
			length = 0;
	}
	else
	{
		XLookupString(event, NULL, 0, &keysym, NULL);
		const uint32_t codepoint = (keysym >= 0x20 && keysym <= 0xFF) ? (uint32_t)keysym : ((keysym & 0xFF000000) == 0x01000000 ? (uint32_t)(keysym & 0x00FFFFFF) : 0);
		length = codepoint ? (int)upl_utf8_encode(codepoint, text) : 0;
	}

	for (size_t i = 0; i < (size_t)length;)
	{
		uint32_t codepoint;
		i += upl_utf8_decode(text + i, (size_t)length - i, &codepoint);
		upl__input_text(plugin, codepoint);
	}
}

static void upl__window_poll(Upl_Plugin *plugin)
{
	Upl_X11Window *window = (Upl_X11Window *)plugin->gui.window;
	bool expose = false;

	while (XPending(window->display))
	{
		XEvent event;
		XNextEvent(window->display, &event);
		if (XFilterEvent(&event, None))
			continue;

		switch (event.type)
		{
			case KeyPress:
			case KeyRelease:
			{
				const bool down = event.type == KeyPress;
				const Upl_Key key = upl__x11_key(XLookupKeysym(&event.xkey, 0));
				upl__input_key(plugin, key, down, down && plugin->gui.input.key_down[key]);
				if (down)
					upl__x11_key_text(plugin, window, &event.xkey);
				break;
			}
			case FocusIn:
				window->focused = true;
				if (window->ic && plugin->gui.ime.mode == UPL_IME_MODE_TEXT)
				{
					XSetICFocus(window->ic);
					upl__ime_platform_apply_area(plugin);
				}
				upl__input_focus(plugin, true);
				break;
			case FocusOut:
				window->focused = false;
				if (window->ic)
					XUnsetICFocus(window->ic);
				upl__input_focus(plugin, false);
				break;
			case Expose:
				expose = true;
				break;
			case MotionNotify:
				upl__input_set_shift(plugin, (event.xmotion.state & ShiftMask) != 0);
				upl__input_mouse_move(plugin, event.xmotion.x, event.xmotion.y);
				break;
			case EnterNotify:
				upl__input_mouse_move(plugin, event.xcrossing.x, event.xcrossing.y);
				break;
			case LeaveNotify:
				upl__input_mouse_leave(plugin);
				break;
			case ButtonPress:
			case ButtonRelease:
			{
				const bool down = event.type == ButtonPress;
				upl__input_set_shift(plugin, (event.xbutton.state & ShiftMask) != 0);
				upl__input_mouse_move(plugin, event.xbutton.x, event.xbutton.y);

				if (event.xbutton.button == Button4 || event.xbutton.button == Button5)
				{
					if (down)
						upl__input_mouse_wheel(plugin, event.xbutton.button == Button4 ? 1.0f : -1.0f);
					break;
				}

				if (down)
					XSetInputFocus(window->display, window->window, RevertToParent, event.xbutton.time);

				upl__input_mouse_button(plugin, upl__x11_button(event.xbutton.button), down);
				break;
			}
		}
	}

	if (expose)
		upl__gui_mark_dirty(plugin);
}

static void upl__x11_dialog_patterns(const Upl_FileDialog *dialog, char *out, size_t size)
{
	size_t length = 0;
	out[0] = '\0';

	for (const char *const *extension = dialog->extensions; extension && *extension && length < size; extension++)
		length += (size_t)snprintf(out + length, size - length, "%s*.%s", length ? " " : "", *extension);
}

static bool upl__x11_spawn(char *const argv[], int output, pid_t *pid)
{
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, output, STDOUT_FILENO);
	posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);

	const int result = posix_spawnp(pid, argv[0], &actions, NULL, argv, environ);
	posix_spawn_file_actions_destroy(&actions);
	return result == 0;
}

static bool upl__x11_spawn_dialog(const Upl_FileDialog *dialog, int output, pid_t *pid)
{
	const char *title = dialog->title ? dialog->title : "Open File";
	const char *filter_name = dialog->filter_name ? dialog->filter_name : "Supported files";
	const bool filtered = dialog->extensions && dialog->extensions[0];

	char patterns[UPL_X11_DIALOG_TEXT_SIZE];
	char zenity_title[UPL_X11_DIALOG_TEXT_SIZE];
	char zenity_filter[UPL_X11_DIALOG_TEXT_SIZE];
	char kdialog_filter[UPL_X11_DIALOG_TEXT_SIZE];

	upl__x11_dialog_patterns(dialog, patterns, sizeof(patterns));
	snprintf(zenity_title, sizeof(zenity_title), "--title=%s", title);
	snprintf(zenity_filter, sizeof(zenity_filter), "--file-filter=%s | %s", filter_name, patterns);
	snprintf(kdialog_filter, sizeof(kdialog_filter), "%s|%s", patterns, filter_name);

	char *const zenity[] = {
		"zenity", "--file-selection", zenity_title,
		filtered ? zenity_filter : NULL,
		"--file-filter=All files | *",
		NULL
	};

	char *const kdialog[] = {
		"kdialog", "--title", (char *)title, "--getopenfilename", ".",
		filtered ? kdialog_filter : NULL,
		NULL
	};

	return upl__x11_spawn(zenity, output, pid) || upl__x11_spawn(kdialog, output, pid);
}

static bool upl__file_dialog_begin(Upl_Plugin *plugin, const Upl_FileDialog *dialog)
{
	int fds[2];
	if (pipe(fds) != 0)
		return false;

	fcntl(fds[0], F_SETFD, FD_CLOEXEC);
	fcntl(fds[1], F_SETFD, FD_CLOEXEC);

	Upl_X11FileDialog *state = (Upl_X11FileDialog *)calloc(1, sizeof(Upl_X11FileDialog));
	if (!state || !upl__x11_spawn_dialog(dialog, fds[1], &state->pid))
	{
		free(state);
		close(fds[0]);
		close(fds[1]);
		return false;
	}

	close(fds[1]);
	fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
	state->fd = fds[0];
	plugin->file_dialog.platform = state;
	return true;
}

static void upl__file_dialog_poll(Upl_Plugin *plugin)
{
	Upl_X11FileDialog *state = (Upl_X11FileDialog *)plugin->file_dialog.platform;
	if (!state)
		return;

	for (;;)
	{
		char discard[256];
		const size_t room = sizeof(state->path) - 1 - state->length;
		char *target = room > 0 ? state->path + state->length : discard;
		const ssize_t count = read(state->fd, target, room > 0 ? room : sizeof(discard));

		if (count > 0)
		{
			if (room > 0)
				state->length += (size_t)count;
			else
				state->overflow = true;

			continue;
		}

		if (count < 0 && errno == EINTR)
			continue;

		if (count < 0 && errno == EAGAIN)
			return;

		break;
	}

	int status = 0;
	const bool reaped = waitpid(state->pid, &status, 0) == state->pid;
	const bool accepted = !state->overflow && (!reaped || (WIFEXITED(status) && WEXITSTATUS(status) == 0));

	char path[UPL_X11_DIALOG_PATH_SIZE];
	size_t length = state->length;
	while (length > 0 && (state->path[length - 1] == '\n' || state->path[length - 1] == '\r'))
		length--;

	memcpy(path, state->path, length);
	path[length] = '\0';

	close(state->fd);
	free(state);
	plugin->file_dialog.platform = NULL;
	upl__file_dialog_finish(plugin, accepted ? path : NULL);
}

static void upl__file_dialog_cancel(Upl_Plugin *plugin)
{
	Upl_X11FileDialog *state = (Upl_X11FileDialog *)plugin->file_dialog.platform;
	if (state)
	{
		kill(state->pid, SIGTERM);
		waitpid(state->pid, NULL, 0);
		close(state->fd);
		free(state);
		plugin->file_dialog.platform = NULL;
	}

	upl__file_dialog_finish(plugin, NULL);
}
