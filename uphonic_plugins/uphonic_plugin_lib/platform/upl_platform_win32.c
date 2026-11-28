#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <imm.h>

#define UPL_WINDOW_API CLAP_WINDOW_API_WIN32
#define UPL_USE_HOST_TIMER 0
#define UPL_WINDOW_LOGICAL_SIZE 0

#define UPL_WIN32_TIMER_ID 1
#define UPL_WIN32_DIALOG_TITLE_SIZE 256
#define UPL_WIN32_DIALOG_FILTER_SIZE 1024
#define UPL_WIN32_DIALOG_PATH_SIZE 4096
#define UPL_WIN32_IME_MAX_UTF16 512
#define UPL_WIN32_IS_TARGET(attribute) ((attribute) == ATTR_TARGET_CONVERTED || (attribute) == ATTR_TARGET_NOTCONVERTED)

typedef struct
{
	HWND hwnd;
	Upl_D2DSurface *surface;
	bool tracking_leave;
	wchar_t high_surrogate;
	HIMC himc;
}
Upl_Win32Window;

typedef struct
{
	wchar_t class_name[64];
	uint32_t class_refs;
	HMODULE module;
}
Upl_Win32State;

typedef struct
{
	wchar_t title[UPL_WIN32_DIALOG_TITLE_SIZE];
	wchar_t filter[UPL_WIN32_DIALOG_FILTER_SIZE];
	wchar_t path[UPL_WIN32_DIALOG_PATH_SIZE];
	bool running;
	bool abandoned;
}
Upl_Win32FileDialog;

static Upl_Win32State upl__win32_state;

static double upl__time(void)
{
	LARGE_INTEGER frequency, counter;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&counter);
	return (double)counter.QuadPart / (double)frequency.QuadPart;
}

static FILE *upl__file_open(const char *path)
{
	wchar_t wide[UPL_PATH_SIZE];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, UPL_PATH_SIZE))
		return NULL;

	FILE *file = NULL;
	if (_wfopen_s(&file, wide, L"rb") != 0)
		return NULL;

	return file;
}

static void upl__directory_each(const char *path, void (*callback)(void *user_data, const char *name), void *user_data)
{
	char pattern[UPL_PATH_SIZE];
	wchar_t wide[UPL_PATH_SIZE];
	if (snprintf(pattern, sizeof(pattern), "%s/*", path) >= (int)sizeof(pattern) || !MultiByteToWideChar(CP_UTF8, 0, pattern, -1, wide, UPL_PATH_SIZE))
		return;

	WIN32_FIND_DATAW data;
	HANDLE find = FindFirstFileW(wide, &data);
	if (find == INVALID_HANDLE_VALUE)
		return;

	do
	{
		char name[UPL_PATH_SIZE];
		if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, name, (int)sizeof(name), NULL, NULL))
			callback(user_data, name);
	}
	while (FindNextFileW(find, &data));

	FindClose(find);
}

static void upl__win32_render(Upl_Plugin *plugin)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	if (!window->surface || !upl__d2d_begin(window->surface))
		return;

	upl__gui_draw(plugin);
	upl__d2d_end(window->surface);
}

static void upl__win32_button(Upl_Plugin *plugin, HWND hwnd, LPARAM lparam, WPARAM wparam, Upl_MouseButton button, bool down)
{
	upl__input_set_shift(plugin, (wparam & MK_SHIFT) != 0);
	upl__input_mouse_move(plugin, GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
	upl__input_mouse_button(plugin, button, down);

	if (down)
	{
		SetFocus(hwnd);
		SetCapture(hwnd);
	}
	else if (!(wparam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)))
		ReleaseCapture();
}

static Upl_Key upl__win32_key(WPARAM wparam, LPARAM lparam)
{
	const bool extended = (lparam & (1 << 24)) != 0;
	switch (wparam)
	{
		case VK_SHIFT:
			return MapVirtualKeyW((UINT)(lparam >> 16) & 0xFF, MAPVK_VSC_TO_VK_EX) == VK_RSHIFT ? UPL_KEY_RSHIFT : UPL_KEY_LSHIFT;
		case VK_CONTROL:
			return extended ? UPL_KEY_RCONTROL : UPL_KEY_LCONTROL;
		case VK_MENU:
			return extended ? UPL_KEY_RALT : UPL_KEY_LALT;
		default:
			return wparam < UPL_KEY_COUNT ? (Upl_Key)wparam : UPL_KEY_NONE;
	}
}

static void upl__win32_char(Upl_Plugin *plugin, Upl_Win32Window *window, wchar_t unit)
{
	if (unit >= 0xD800 && unit <= 0xDBFF)
	{
		window->high_surrogate = unit;
		return;
	}

	uint32_t codepoint = unit;
	if (unit >= 0xDC00 && unit <= 0xDFFF)
	{
		if (!window->high_surrogate)
			return;

		codepoint = 0x10000 + (((uint32_t)window->high_surrogate - 0xD800) << 10) + ((uint32_t)unit - 0xDC00);
	}

	window->high_surrogate = 0;
	upl__input_text(plugin, codepoint);
}

static void upl__win32_ime_commit(Upl_Plugin *plugin, const WCHAR *text, int32_t length)
{
	for (int32_t i = 0; i < length; i++)
	{
		uint32_t codepoint = text[i];
		if (IS_HIGH_SURROGATE(text[i]) && i + 1 < length && IS_LOW_SURROGATE(text[i + 1]))
		{
			codepoint = 0x10000u + (((uint32_t)text[i] - 0xD800u) << 10) + ((uint32_t)text[i + 1] - 0xDC00u);
			i++;
		}
		else if (text[i] >= 0xD800 && text[i] <= 0xDFFF)
		{
			continue;
		}

		upl__input_text(plugin, codepoint);
	}
}

static int32_t upl__win32_utf16_to_utf8(const WCHAR *src, int32_t src_length, char *dst, int32_t dst_capacity, int32_t *offsets)
{
	int32_t out = 0;
	int32_t i = 0;
	for (; i < src_length; i++)
	{
		uint32_t codepoint = src[i];
		int32_t units = 1;
		if (IS_HIGH_SURROGATE(src[i]) && i + 1 < src_length && IS_LOW_SURROGATE(src[i + 1]))
		{
			codepoint = 0x10000u + (((uint32_t)src[i] - 0xD800u) << 10) + ((uint32_t)src[i + 1] - 0xDC00u);
			units = 2;
		}

		char bytes[4];
		const int32_t count = (int32_t)upl_utf8_encode_or_replace(codepoint, bytes);
		if (out + count >= dst_capacity)
			break;

		offsets[i] = out;
		if (units == 2)
			offsets[i + 1] = out;

		memcpy(dst + out, bytes, (size_t)count);
		out += count;
		i += units - 1;
	}

	for (int32_t k = i; k <= src_length; k++)
		offsets[k] = out;

	dst[out] = '\0';
	return out;
}

static void upl__win32_ime_clauses(Upl_Plugin *plugin, HIMC himc, int32_t length, const int32_t *offsets)
{
	BYTE attributes[UPL_WIN32_IME_MAX_UTF16];
	LONG attribute_bytes = ImmGetCompositionStringW(himc, GCS_COMPATTR, attributes, sizeof(attributes));
	if (attribute_bytes < 0)
		attribute_bytes = 0;

	DWORD clause_offsets[UPL_IME_MAX_CLAUSES + 1];
	int32_t clause_offset_count = 0;
	const LONG clause_bytes = ImmGetCompositionStringW(himc, GCS_COMPCLAUSE, NULL, 0);
	if (clause_bytes > 0 && clause_bytes <= (LONG)sizeof(clause_offsets))
	{
		const LONG read = ImmGetCompositionStringW(himc, GCS_COMPCLAUSE, clause_offsets, sizeof(clause_offsets));
		clause_offset_count = read > 0 ? (int32_t)(read / (LONG)sizeof(DWORD)) : 0;
	}

	plugin->gui.ime.clause_count = 0;
	if (clause_offset_count >= 2)
	{
		for (int32_t i = 0; i + 1 < clause_offset_count; i++)
		{
			const int32_t start = (int32_t)(clause_offsets[i] < (DWORD)length ? clause_offsets[i] : (DWORD)length);
			const int32_t end = (int32_t)(clause_offsets[i + 1] < (DWORD)length ? clause_offsets[i + 1] : (DWORD)length);
			const BYTE attribute = start < attribute_bytes ? attributes[start] : ATTR_INPUT;
			upl__ime_push_clause(plugin, offsets[start], offsets[end], UPL_WIN32_IS_TARGET(attribute));
		}

		return;
	}

	int32_t start = 0;
	while (start < length)
	{
		const BYTE attribute = start < attribute_bytes ? attributes[start] : ATTR_INPUT;
		int32_t end = start + 1;
		while (end < length && (end < attribute_bytes ? attributes[end] : ATTR_INPUT) == attribute)
			end++;

		upl__ime_push_clause(plugin, offsets[start], offsets[end], UPL_WIN32_IS_TARGET(attribute));
		start = end;
	}
}

static void upl__win32_ime_composition(Upl_Plugin *plugin, HWND hwnd, LPARAM flags)
{
	HIMC himc = ImmGetContext(hwnd);
	if (!himc)
		return;

	if (flags & GCS_RESULTSTR)
	{
		WCHAR result[UPL_WIN32_IME_MAX_UTF16];
		LONG bytes = ImmGetCompositionStringW(himc, GCS_RESULTSTR, result, sizeof(result));
		if (bytes > (LONG)sizeof(result))
			bytes = (LONG)sizeof(result);
		if (bytes > 0)
			upl__win32_ime_commit(plugin, result, bytes / (LONG)sizeof(WCHAR));
	}

	if (!(flags & GCS_COMPSTR))
	{
		upl__ime_clear_composition(plugin);
		ImmReleaseContext(hwnd, himc);
		return;
	}

	Upl_Ime *ime = &plugin->gui.ime;
	WCHAR composition[UPL_WIN32_IME_MAX_UTF16];
	LONG bytes = ImmGetCompositionStringW(himc, GCS_COMPSTR, composition, sizeof(composition));
	if (bytes > (LONG)sizeof(composition))
		bytes = (LONG)sizeof(composition);

	const int32_t length = bytes > 0 ? (int32_t)(bytes / (LONG)sizeof(WCHAR)) : 0;
	upl__ime_clear_composition(plugin);
	ime->composing = true;
	if (length > 0)
	{
		int32_t offsets[UPL_WIN32_IME_MAX_UTF16 + 1];
		ime->length = upl__win32_utf16_to_utf8(composition, length, ime->text, UPL_IME_MAX_TEXT, offsets);

		LONG cursor = ImmGetCompositionStringW(himc, GCS_CURSORPOS, NULL, 0);
		if (cursor < 0 || cursor > length)
			cursor = length;

		ime->cursor = offsets[cursor];
		upl__win32_ime_clauses(plugin, himc, length, offsets);
	}

	ImmReleaseContext(hwnd, himc);
}

static LRESULT upl__win32_ime_query_char_position(Upl_Plugin *plugin, HWND hwnd, IMECHARPOSITION *position)
{
	const Upl_Ime *ime = &plugin->gui.ime;
	if (ime->mode != UPL_IME_MODE_TEXT || !position || position->dwSize < sizeof(IMECHARPOSITION))
		return 0;

	POINT caret = { ime->area_x + ime->caret_x, ime->area_y };
	POINT origin = { ime->area_x, ime->area_y };
	ClientToScreen(hwnd, &caret);
	ClientToScreen(hwnd, &origin);

	position->pt = caret;
	position->cLineHeight = (UINT)(ime->area_height > 0 ? ime->area_height : 1);
	position->rcDocument = (RECT) { origin.x, origin.y, origin.x + ime->area_width, origin.y + ime->area_height };
	return 1;
}

static void upl__ime_platform_apply_area(Upl_Plugin *plugin)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	HIMC himc = ImmGetContext(window->hwnd);
	if (!himc)
		return;

	const Upl_Ime *ime = &plugin->gui.ime;
	const int32_t width = ime->area_width > 0 ? ime->area_width : 1;
	const int32_t caret_x = ime->area_x + ime->caret_x;

	COMPOSITIONFORM composition = { .dwStyle = CFS_POINT, .ptCurrentPos = { caret_x, ime->area_y } };
	ImmSetCompositionWindow(himc, &composition);

	CANDIDATEFORM candidate = {
		.dwIndex = 0,
		.dwStyle = CFS_EXCLUDE,
		.ptCurrentPos = { caret_x, ime->area_y + ime->area_height },
		.rcArea = { ime->area_x, ime->area_y, ime->area_x + width, ime->area_y + ime->area_height }
	};
	ImmSetCandidateWindow(himc, &candidate);
	ImmReleaseContext(window->hwnd, himc);
}

static void upl__ime_platform_cancel(Upl_Plugin *plugin)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	HIMC himc = ImmGetContext(window->hwnd);
	if (!himc)
		return;

	ImmNotifyIME(himc, NI_COMPOSITIONSTR, CPS_CANCEL, 0);
	ImmReleaseContext(window->hwnd, himc);
}

static void upl__ime_platform_set_mode(Upl_Plugin *plugin, Upl_ImeMode mode)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	if (mode == UPL_IME_MODE_TEXT)
	{
		ImmAssociateContext(window->hwnd, window->himc);
		upl__ime_platform_apply_area(plugin);
		return;
	}

	upl__ime_platform_cancel(plugin);
	ImmAssociateContext(window->hwnd, NULL);
}

static LRESULT CALLBACK upl__win32_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
	if (message == WM_NCCREATE)
	{
		const CREATESTRUCTW *create = (const CREATESTRUCTW *)lparam;
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)create->lpCreateParams);
	}

	Upl_Plugin *plugin = (Upl_Plugin *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
	if (!plugin || !plugin->gui.window)
		return DefWindowProcW(hwnd, message, wparam, lparam);

	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	switch (message)
	{
		case WM_TIMER:
			if (wparam == UPL_WIN32_TIMER_ID)
				upl__gui_tick(plugin);
			return 0;
		case WM_PAINT:
		{
			PAINTSTRUCT paint;
			BeginPaint(hwnd, &paint);
			upl__win32_render(plugin);
			EndPaint(hwnd, &paint);
			return 0;
		}
		case WM_ERASEBKGND:
			return 1;
		case WM_MOUSEMOVE:
			if (!window->tracking_leave)
			{
				TRACKMOUSEEVENT track = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
				TrackMouseEvent(&track);
				window->tracking_leave = true;
			}
			upl__input_set_shift(plugin, (wparam & MK_SHIFT) != 0);
			upl__input_mouse_move(plugin, GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
			return 0;
		case WM_MOUSELEAVE:
			window->tracking_leave = false;
			upl__input_mouse_leave(plugin);
			return 0;
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
			upl__win32_button(plugin, hwnd, lparam, wparam, UPL_MOUSE_LEFT, true);
			return 0;
		case WM_LBUTTONUP:
			upl__win32_button(plugin, hwnd, lparam, wparam, UPL_MOUSE_LEFT, false);
			return 0;
		case WM_RBUTTONDOWN:
		case WM_RBUTTONDBLCLK:
			upl__win32_button(plugin, hwnd, lparam, wparam, UPL_MOUSE_RIGHT, true);
			return 0;
		case WM_RBUTTONUP:
			upl__win32_button(plugin, hwnd, lparam, wparam, UPL_MOUSE_RIGHT, false);
			return 0;
		case WM_MBUTTONDOWN:
		case WM_MBUTTONDBLCLK:
			upl__win32_button(plugin, hwnd, lparam, wparam, UPL_MOUSE_MIDDLE, true);
			return 0;
		case WM_MBUTTONUP:
			upl__win32_button(plugin, hwnd, lparam, wparam, UPL_MOUSE_MIDDLE, false);
			return 0;
		case WM_MOUSEWHEEL:
			upl__input_set_shift(plugin, (GET_KEYSTATE_WPARAM(wparam) & MK_SHIFT) != 0);
			upl__input_mouse_wheel(plugin, (float)GET_WHEEL_DELTA_WPARAM(wparam) / (float)WHEEL_DELTA);
			return 0;
		case WM_GETDLGCODE:
			return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
			if (wparam == VK_PROCESSKEY && plugin->gui.ime.mode != UPL_IME_MODE_TEXT)
			{
				const UINT real_key = ImmGetVirtualKey(hwnd);
				if (real_key != 0 && real_key != VK_PROCESSKEY)
					wparam = real_key;
			}

			upl__input_key(plugin, upl__win32_key(wparam, lparam), true, (lparam & (1 << 30)) != 0);
			if (message == WM_SYSKEYDOWN)
				break;
			return 0;
		case WM_KEYUP:
		case WM_SYSKEYUP:
			upl__input_key(plugin, upl__win32_key(wparam, lparam), false, false);
			if (message == WM_SYSKEYUP)
				break;
			return 0;
		case WM_CHAR:
			upl__win32_char(plugin, window, (wchar_t)wparam);
			return 0;
		case WM_IME_SETCONTEXT:
			lparam &= ~(LPARAM)ISC_SHOWUICOMPOSITIONWINDOW;
			return DefWindowProcW(hwnd, message, wparam, lparam);
		case WM_IME_STARTCOMPOSITION:
			plugin->gui.ime.composing = true;
			upl__ime_platform_apply_area(plugin);
			return 0;
		case WM_IME_COMPOSITION:
			upl__win32_ime_composition(plugin, hwnd, lparam);
			return 0;
		case WM_IME_ENDCOMPOSITION:
			upl__ime_clear_composition(plugin);
			return 0;
		case WM_IME_CHAR:
			return 0;
		case WM_IME_REQUEST:
			if (wparam == IMR_QUERYCHARPOSITION)
				return upl__win32_ime_query_char_position(plugin, hwnd, (IMECHARPOSITION *)lparam);
			break;
		case WM_SETFOCUS:
			upl__input_focus(plugin, true);
			return 0;
		case WM_KILLFOCUS:
			window->high_surrogate = 0;
			upl__input_focus(plugin, false);
			return 0;
		case WM_CAPTURECHANGED:
			for (Upl_MouseButton button = 0; button < UPL_MOUSE_BUTTON_COUNT; button++)
				upl__input_mouse_button(plugin, button, false);
			return 0;
	}

	return DefWindowProcW(hwnd, message, wparam, lparam);
}

static bool upl__win32_register_class(void)
{
	Upl_Win32State *state = &upl__win32_state;
	if (state->class_refs++ > 0)
		return true;

	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void *)&upl__win32_proc, &state->module);
	swprintf(state->class_name, sizeof(state->class_name) / sizeof(state->class_name[0]), L"UplWindow_%p", (void *)state);

	WNDCLASSEXW window_class = { 0 };
	window_class.cbSize = sizeof(WNDCLASSEXW);
	window_class.style = CS_DBLCLKS;
	window_class.lpfnWndProc = upl__win32_proc;
	window_class.hInstance = state->module;
	window_class.hCursor = LoadCursor(NULL, IDC_ARROW);
	window_class.lpszClassName = state->class_name;

	if (!RegisterClassExW(&window_class))
	{
		state->class_refs = 0;
		return false;
	}

	return true;
}

static void upl__win32_unregister_class(void)
{
	Upl_Win32State *state = &upl__win32_state;
	if (state->class_refs == 0 || --state->class_refs > 0)
		return;

	UnregisterClassW(state->class_name, state->module);
}

static bool upl__window_create(Upl_Plugin *plugin, const clap_window_t *parent)
{
	Upl_Win32State *state = &upl__win32_state;
	if (strcmp(parent->api, CLAP_WINDOW_API_WIN32) != 0 || !upl__win32_register_class())
		return false;

	Upl_Win32Window *window = (Upl_Win32Window *)calloc(1, sizeof(Upl_Win32Window));
	plugin->gui.window = window;

	window->hwnd = CreateWindowExW(
		0,
		state->class_name,
		L"",
		WS_CHILD | WS_CLIPSIBLINGS | (plugin->gui.visible ? WS_VISIBLE : 0),
		0, 0,
		plugin->gui.width, plugin->gui.height,
		(HWND)parent->win32,
		NULL,
		state->module,
		plugin
	);

	window->surface = window->hwnd ? upl__d2d_surface_create(window->hwnd, (uint32_t)plugin->gui.width, (uint32_t)plugin->gui.height) : NULL;
	if (!window->surface)
	{
		if (window->hwnd)
		{
			SetWindowLongPtrW(window->hwnd, GWLP_USERDATA, 0);
			DestroyWindow(window->hwnd);
		}

		free(window);
		plugin->gui.window = NULL;
		upl__win32_unregister_class();
		return false;
	}

	window->himc = ImmCreateContext();
	upl__ime_platform_set_mode(plugin, plugin->gui.ime.mode);
	SetTimer(window->hwnd, UPL_WIN32_TIMER_ID, UPL_FRAME_INTERVAL_MS, NULL);
	return true;
}

static void upl__window_destroy(Upl_Plugin *plugin)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	if (!window)
		return;

	KillTimer(window->hwnd, UPL_WIN32_TIMER_ID);
	ImmAssociateContext(window->hwnd, NULL);
	if (window->himc)
		ImmDestroyContext(window->himc);

	upl__d2d_surface_destroy(window->surface);
	SetWindowLongPtrW(window->hwnd, GWLP_USERDATA, 0);
	DestroyWindow(window->hwnd);
	free(window);
	plugin->gui.window = NULL;
	upl__win32_unregister_class();
}

static void upl__window_resize(Upl_Plugin *plugin)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	SetWindowPos(window->hwnd, NULL, 0, 0, plugin->gui.width, plugin->gui.height, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
	upl__d2d_surface_resize(window->surface, (uint32_t)plugin->gui.width, (uint32_t)plugin->gui.height);
}

static void upl__window_set_visible(Upl_Plugin *plugin, bool visible)
{
	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	ShowWindow(window->hwnd, visible ? SW_SHOWNA : SW_HIDE);
}

static void upl__window_redraw(Upl_Plugin *plugin)
{
	upl__win32_render(plugin);
}

static void upl__window_poll(Upl_Plugin *plugin)
{
	(void)plugin;
}

static void upl__win32_widen(const char *text, wchar_t *out, int size)
{
	if (MultiByteToWideChar(CP_UTF8, 0, text, -1, out, size) == 0)
		out[0] = L'\0';
}

static void upl__win32_dialog_filter(const Upl_FileDialog *dialog, wchar_t *out, int size)
{
	char filter[UPL_WIN32_DIALOG_FILTER_SIZE];
	size_t length = 0;

	if (dialog->extensions && dialog->extensions[0])
	{
		length += (size_t)snprintf(filter, sizeof(filter), "%s\n", dialog->filter_name ? dialog->filter_name : "Supported files");
		for (const char *const *extension = dialog->extensions; *extension && length < sizeof(filter); extension++)
			length += (size_t)snprintf(filter + length, sizeof(filter) - length, "%s*.%s", extension == dialog->extensions ? "" : ";", *extension);

		if (length < sizeof(filter))
			length += (size_t)snprintf(filter + length, sizeof(filter) - length, "\n");
	}

	if (length < sizeof(filter))
		snprintf(filter + length, sizeof(filter) - length, "All files\n*.*\n");

	upl__win32_widen(filter, out, size - 1);
	for (wchar_t *cursor = out; *cursor; cursor++)
	{
		if (*cursor == L'\n')
			*cursor = L'\0';
	}
}

static bool upl__file_dialog_begin(Upl_Plugin *plugin, const Upl_FileDialog *dialog)
{
	Upl_Win32FileDialog *state = (Upl_Win32FileDialog *)calloc(1, sizeof(Upl_Win32FileDialog));
	if (!state)
		return false;

	upl__win32_widen(dialog->title ? dialog->title : "Open File", state->title, UPL_WIN32_DIALOG_TITLE_SIZE);
	upl__win32_dialog_filter(dialog, state->filter, UPL_WIN32_DIALOG_FILTER_SIZE);
	plugin->file_dialog.platform = state;
	return true;
}

static void upl__file_dialog_poll(Upl_Plugin *plugin)
{
	Upl_Win32FileDialog *state = (Upl_Win32FileDialog *)plugin->file_dialog.platform;
	if (!state || state->running)
		return;

	Upl_Win32Window *window = (Upl_Win32Window *)plugin->gui.window;
	OPENFILENAMEW open = {
		.lStructSize = sizeof(open),
		.hwndOwner = window ? GetAncestor(window->hwnd, GA_ROOT) : NULL,
		.lpstrFilter = state->filter,
		.lpstrFile = state->path,
		.nMaxFile = UPL_WIN32_DIALOG_PATH_SIZE,
		.lpstrTitle = state->title,
		.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR
	};

	state->running = true;
	const bool accepted = GetOpenFileNameW(&open) != 0;
	state->running = false;

	if (state->abandoned)
	{
		free(state);
		return;
	}

	char path[UPL_WIN32_DIALOG_PATH_SIZE * 3];
	if (!accepted || WideCharToMultiByte(CP_UTF8, 0, state->path, -1, path, (int)sizeof(path), NULL, NULL) == 0)
		path[0] = '\0';

	free(state);
	plugin->file_dialog.platform = NULL;
	upl__file_dialog_finish(plugin, path);
}

static void upl__file_dialog_cancel(Upl_Plugin *plugin)
{
	Upl_Win32FileDialog *state = (Upl_Win32FileDialog *)plugin->file_dialog.platform;
	if (state && state->running)
		state->abandoned = true;
	else
		free(state);

	plugin->file_dialog.platform = NULL;
	upl__file_dialog_finish(plugin, NULL);
}
