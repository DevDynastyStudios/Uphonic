#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "leaf/leaf.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UPL_MAX_CHANNELS 2
#define UPL_DEFAULT_FONT 0

#define UPL_DPI(x) ((x) * upl_scale())

typedef struct Upl_Plugin Upl_Plugin;
typedef struct Upl_Image Upl_Image;

typedef uint8_t Upl_ParamFlags;
enum
{
	UPL_PARAM_STEPPED = 1 << 0,
	UPL_PARAM_BYPASS = 1 << 1,
	UPL_PARAM_HIDDEN = 1 << 2,
	UPL_PARAM_LOGARITHMIC = 1 << 3
};

typedef struct
{
	const char *name;
	const char *unit;
	double min;
	double max;
	double default_value;
	Upl_ParamFlags flags;
}
Upl_ParamInfo;

typedef uint8_t Upl_NoteEventType;
enum
{
	UPL_NOTE_ON,
	UPL_NOTE_OFF,
	UPL_NOTE_CHOKE
};

typedef struct
{
	Upl_NoteEventType type;
	int16_t key;
	int16_t channel;
	int32_t note_id;
	double velocity;
}
Upl_NoteEvent;

typedef struct
{
	const float *const *inputs;
	float *const *outputs;
	uint32_t input_channels;
	uint32_t output_channels;
	uint32_t frame_count;
	double sample_rate;
	double tempo;
}
Upl_AudioBlock;

typedef uint8_t Upl_MouseButton;
enum
{
	UPL_MOUSE_LEFT,
	UPL_MOUSE_RIGHT,
	UPL_MOUSE_MIDDLE,
	UPL_MOUSE_BUTTON_COUNT
};

typedef uint8_t Upl_Key;
enum
{
	UPL_KEY_NONE = 0x00,

	UPL_KEY_BACKSPACE = 0x08,
	UPL_KEY_ENTER = 0x0D,
	UPL_KEY_TAB = 0x09,
	UPL_KEY_SHIFT = 0x10,
	UPL_KEY_CONTROL = 0x11,
	UPL_KEY_ALT = 0x12,

	UPL_KEY_PAUSE = 0x13,
	UPL_KEY_CAPITAL = 0x14,

	UPL_KEY_ESCAPE = 0x1B,

	UPL_KEY_CONVERT = 0x1C,
	UPL_KEY_NONCONVERT = 0x1D,
	UPL_KEY_ACCEPT = 0x1E,
	UPL_KEY_MODECHANGE = 0x1F,

	UPL_KEY_SPACE = 0x20,
	UPL_KEY_PAGE_UP = 0x21,
	UPL_KEY_PAGE_DOWN = 0x22,
	UPL_KEY_END = 0x23,
	UPL_KEY_HOME = 0x24,
	UPL_KEY_LEFT = 0x25,
	UPL_KEY_UP = 0x26,
	UPL_KEY_RIGHT = 0x27,
	UPL_KEY_DOWN = 0x28,
	UPL_KEY_SELECT = 0x29,
	UPL_KEY_PRINT = 0x2A,
	UPL_KEY_EXECUTE = 0x2B,
	UPL_KEY_PRINT_SCREEN = 0x2C,
	UPL_KEY_INSERT = 0x2D,
	UPL_KEY_DELETE = 0x2E,
	UPL_KEY_HELP = 0x2F,

	UPL_KEY_0 = 0x30,
	UPL_KEY_1 = 0x31,
	UPL_KEY_2 = 0x32,
	UPL_KEY_3 = 0x33,
	UPL_KEY_4 = 0x34,
	UPL_KEY_5 = 0x35,
	UPL_KEY_6 = 0x36,
	UPL_KEY_7 = 0x37,
	UPL_KEY_8 = 0x38,
	UPL_KEY_9 = 0x39,

	UPL_KEY_A = 0x41,
	UPL_KEY_B = 0x42,
	UPL_KEY_C = 0x43,
	UPL_KEY_D = 0x44,
	UPL_KEY_E = 0x45,
	UPL_KEY_F = 0x46,
	UPL_KEY_G = 0x47,
	UPL_KEY_H = 0x48,
	UPL_KEY_I = 0x49,
	UPL_KEY_J = 0x4A,
	UPL_KEY_K = 0x4B,
	UPL_KEY_L = 0x4C,
	UPL_KEY_M = 0x4D,
	UPL_KEY_N = 0x4E,
	UPL_KEY_O = 0x4F,
	UPL_KEY_P = 0x50,
	UPL_KEY_Q = 0x51,
	UPL_KEY_R = 0x52,
	UPL_KEY_S = 0x53,
	UPL_KEY_T = 0x54,
	UPL_KEY_U = 0x55,
	UPL_KEY_V = 0x56,
	UPL_KEY_W = 0x57,
	UPL_KEY_X = 0x58,
	UPL_KEY_Y = 0x59,
	UPL_KEY_Z = 0x5A,

	UPL_KEY_LSUPER = 0x5B,
	UPL_KEY_RSUPER = 0x5C,
	UPL_KEY_APPS = 0x5D,

	UPL_KEY_SLEEP = 0x5F,

	UPL_KEY_NUMPAD0 = 0x60,
	UPL_KEY_NUMPAD1 = 0x61,
	UPL_KEY_NUMPAD2 = 0x62,
	UPL_KEY_NUMPAD3 = 0x63,
	UPL_KEY_NUMPAD4 = 0x64,
	UPL_KEY_NUMPAD5 = 0x65,
	UPL_KEY_NUMPAD6 = 0x66,
	UPL_KEY_NUMPAD7 = 0x67,
	UPL_KEY_NUMPAD8 = 0x68,
	UPL_KEY_NUMPAD9 = 0x69,
	UPL_KEY_MULTIPLY = 0x6A,
	UPL_KEY_ADD = 0x6B,
	UPL_KEY_SEPARATOR = 0x6C,
	UPL_KEY_SUBTRACT = 0x6D,
	UPL_KEY_DECIMAL = 0x6E,
	UPL_KEY_DIVIDE = 0x6F,

	UPL_KEY_F1 = 0x70,
	UPL_KEY_F2 = 0x71,
	UPL_KEY_F3 = 0x72,
	UPL_KEY_F4 = 0x73,
	UPL_KEY_F5 = 0x74,
	UPL_KEY_F6 = 0x75,
	UPL_KEY_F7 = 0x76,
	UPL_KEY_F8 = 0x77,
	UPL_KEY_F9 = 0x78,
	UPL_KEY_F10 = 0x79,
	UPL_KEY_F11 = 0x7A,
	UPL_KEY_F12 = 0x7B,
	UPL_KEY_F13 = 0x7C,
	UPL_KEY_F14 = 0x7D,
	UPL_KEY_F15 = 0x7E,
	UPL_KEY_F16 = 0x7F,
	UPL_KEY_F17 = 0x80,
	UPL_KEY_F18 = 0x81,
	UPL_KEY_F19 = 0x82,
	UPL_KEY_F20 = 0x83,
	UPL_KEY_F21 = 0x84,
	UPL_KEY_F22 = 0x85,
	UPL_KEY_F23 = 0x86,
	UPL_KEY_F24 = 0x87,

	UPL_KEY_NUMLOCK = 0x90,

	UPL_KEY_SCROLL = 0x91,

	UPL_KEY_NUMPAD_EQUAL = 0x92,

	UPL_KEY_LSHIFT = 0xA0,
	UPL_KEY_RSHIFT = 0xA1,
	UPL_KEY_LCONTROL = 0xA2,
	UPL_KEY_RCONTROL = 0xA3,
	UPL_KEY_LALT = 0xA4,
	UPL_KEY_RALT = 0xA5,

	UPL_KEY_SEMICOLON = 0x3B,

	UPL_KEY_APOSTROPHE = 0xDE,
	UPL_KEY_QUOTE = UPL_KEY_APOSTROPHE,
	UPL_KEY_EQUAL = 0xBB,
	UPL_KEY_COMMA = 0xBC,
	UPL_KEY_MINUS = 0xBD,
	UPL_KEY_PERIOD = 0xBE,
	UPL_KEY_SLASH = 0xBF,

	UPL_KEY_GRAVE = 0xC0,

	UPL_KEY_LBRACKET = 0xDB,
	UPL_KEY_PIPE = 0xDC,
	UPL_KEY_BACKSLASH = UPL_KEY_PIPE,
	UPL_KEY_RBRACKET = 0xDD,

	UPL_KEY_MAX = 0xFF
};

#define UPL_STRING_MAX_SIZE 256
#define UPL_STRING_NOT_FOUND ((size_t)-1)

#define UPL_STRING_VIEW_FMT(view) (int)(view).length, (view).data
#define UPL_STRING_VIEW_PRINT "%.*s"

typedef struct
{
	char *data;
	size_t length;
}
Upl_StringView;

typedef struct
{
	char data[UPL_STRING_MAX_SIZE];
	size_t length;
}
Upl_String;

#define UPL_KEY_COUNT 256

#if defined(__APPLE__)
#	define UPL_KEY_SUPER_NAME "Cmd"
#	define UPL_KEY_ALT_NAME "Option"
#elif defined(_WIN32)
#	define UPL_KEY_SUPER_NAME "Win"
#	define UPL_KEY_ALT_NAME "Alt"
#else
#	define UPL_KEY_SUPER_NAME "Super"
#	define UPL_KEY_ALT_NAME "Alt"
#endif

typedef uint8_t Upl_ImeMode;
enum
{
	UPL_IME_MODE_OFF,
	UPL_IME_MODE_TEXT,
	UPL_IME_MODE_NUMBER,
	UPL_IME_MODE_PASSWORD
};

typedef struct
{
	int32_t start;
	int32_t end;
	bool target;
}
Upl_ImeClause;

typedef struct
{
	const char *text;
	int32_t length;
	int32_t cursor;
	const Upl_ImeClause *clauses;
	int32_t clause_count;
}
Upl_ImeComposition;

typedef uint8_t Upl_TextDirection;
enum
{
	UPL_TEXT_LTR,
	UPL_TEXT_RTL
};

typedef struct
{
	Upl_String filename;
	Upl_String language_code;
	Upl_String region_code;
	Upl_String display_name;
	Upl_TextDirection text_direction;
}
Upl_LanguageMeta;

typedef struct
{
	const char *key;
	const char *value;
	uint32_t hash;
	bool is_interpolated;
}
Upl_LanguageEntry;

typedef struct
{
	Upl_LanguageMeta meta;
	Upl_LanguageEntry *entries;
	uint32_t entry_count;
	uint32_t *slots;
	uint32_t slot_count;
	char *storage;
}
Upl_Language;

#define UPL_TR(key) upl_localization_get(upl_localization_get_current(upl_current()), key)
#define UPL_TR_INTRP(key, ...) upl_localization_format(upl_localization_get_current(upl_current()), key, (const char *[]){ __VA_ARGS__ }, (uint32_t)(sizeof((const char *[]){ __VA_ARGS__ }) / sizeof(const char *)))

typedef struct
{
	const char *id;
	const char *name;
	const char *vendor;
	const char *url;
	const char *version;
	const char *description;
	const char *const *features;

	const Upl_ParamInfo *params;
	uint32_t param_count;

	uint32_t input_channels;
	uint32_t output_channels;
	bool note_input;

	uint32_t gui_width;
	uint32_t gui_height;

	const char *data_folder;

	void *(*create)(Upl_Plugin *plugin);
	void (*destroy)(Upl_Plugin *plugin);
	void (*activate)(Upl_Plugin *plugin, double sample_rate, uint32_t max_frame_count);
	void (*deactivate)(Upl_Plugin *plugin);
	void (*process)(Upl_Plugin *plugin, const Upl_AudioBlock *block);
	void (*note)(Upl_Plugin *plugin, const Upl_NoteEvent *event);
	void (*ui)(Upl_Plugin *plugin);
	bool (*param_text)(uint32_t index, double value, char *buffer, uint32_t size);
}
Upl_Descriptor;

extern const Upl_Descriptor upl_descriptor;

typedef struct
{
	const char *title;
	const char *filter_name;
	const char *const *extensions;
}
Upl_FileDialog;

typedef void (*Upl_FileDialogCallback)(Upl_Plugin *plugin, const char *path, void *user_data);

typedef struct
{
	Leaf_Color background;
	Leaf_Color panel;
	Leaf_Color track;
	Leaf_Color accent;
	Leaf_Color accent_hover;
	Leaf_Color thumb;
	Leaf_Color text;
	Leaf_Color text_dim;
	int32_t font_size;
	int32_t rounding;
}
Upl_Theme;

void *upl_user_data(Upl_Plugin *plugin);

double upl_param(Upl_Plugin *plugin, uint32_t index);
double upl_param_normalized(Upl_Plugin *plugin, uint32_t index);
void upl_param_set(Upl_Plugin *plugin, uint32_t index, double value);
void upl_param_set_normalized(Upl_Plugin *plugin, uint32_t index, double normalized);
void upl_param_begin_gesture(Upl_Plugin *plugin, uint32_t index);
void upl_param_end_gesture(Upl_Plugin *plugin, uint32_t index);
void upl_param_text(Upl_Plugin *plugin, uint32_t index, double value, char *buffer, uint32_t size);

Upl_Plugin *upl_current(void);
float upl_scale(void);
void upl_redraw(void);
Upl_Theme *upl_theme(void);

int32_t upl_mouse_x(void);
int32_t upl_mouse_y(void);
bool upl_mouse_down(Upl_MouseButton button);
bool upl_mouse_pressed(Upl_MouseButton button);
bool upl_mouse_released(Upl_MouseButton button);
bool upl_mouse_double_clicked(Upl_MouseButton button);
float upl_mouse_wheel(void);
bool upl_shift_down(void);

bool upl_key_down(Upl_Key key);
bool upl_key_pressed(Upl_Key key);
bool upl_key_pressed_repeat(Upl_Key key);
bool upl_key_released(Upl_Key key);
const char *upl_key_name(Upl_Key key);
const char *upl_text_input(void);
bool upl_keyboard_focused(void);

void upl_ime_set_mode(Upl_ImeMode mode);
Upl_ImeMode upl_ime_get_mode(void);
void upl_ime_set_area(int32_t x, int32_t y, int32_t width, int32_t height, int32_t caret_x);
bool upl_ime_get_composition(Upl_ImeComposition *out);
void upl_ime_cancel(void);

bool upl_open_file_dialog(Upl_Plugin *plugin, const Upl_FileDialog *dialog, Upl_FileDialogCallback callback, void *user_data);

uint32_t upl_font_load(const void *ttf_data, size_t size);

Upl_Image *upl_image_create(const uint8_t *rgba, int32_t width, int32_t height);
void upl_image_destroy(Upl_Image *image);

void upl_fill_rect(float x, float y, float width, float height, Leaf_Color color, float rounding);
void upl_stroke_rect(float x, float y, float width, float height, Leaf_Color color, float line_width, float rounding);
void upl_draw_line(float x0, float y0, float x1, float y1, Leaf_Color color, float width);
void upl_fill_circle(float cx, float cy, float radius, Leaf_Color color);
void upl_stroke_arc(float cx, float cy, float radius, float start_angle, float end_angle, Leaf_Color color, float width);
void upl_draw_text(float x, float y, const char *text, int32_t font_size, uint32_t font_id, Leaf_Color color);
void upl_draw_image(Upl_Image *image, float x, float y, float width, float height, Leaf_Color tint, float rounding);
Leaf_Dimensions upl_measure_text(const char *text, uint32_t length, int32_t font_size, uint32_t font_id);

bool upl_knob(uint32_t param, int32_t size);
bool upl_slider(uint32_t param, int32_t width, int32_t height);
bool upl_toggle(uint32_t param, int32_t width, int32_t height);
void upl_param_label(uint32_t param, Leaf_Color color, int32_t font_size);

size_t upl_utf8_clip_length(const char *s, size_t len, size_t max);
size_t upl_utf8_next(const char *s, size_t len, uint32_t *out_codepoint);
bool upl_utf8_is_valid(const char *s, size_t len);
size_t upl_utf8_decode(const char *s, size_t len, uint32_t *out_codepoint);
size_t upl_utf8_encode(uint32_t codepoint, char out[4]);
size_t upl_utf8_encode_or_replace(uint32_t codepoint, char out[4]);
static inline bool upl_utf8_is_continuation(char c) { return ((unsigned char)c & 0xC0) == 0x80; }

Upl_String upl_string_from_cstr(const char *cstr);
Upl_StringView upl_string_to_view(const Upl_String *str);
Upl_String upl_view_to_string(Upl_StringView view);
Upl_StringView upl_sub_string(const Upl_String *str, size_t start, size_t len);
Upl_StringView upl_sub_string_view(Upl_StringView view, size_t start, size_t len);

uint32_t upl_string_pop(Upl_String *dest);
void upl_string_copy(Upl_String *dest, const Upl_String src);
void upl_string_copy_view(Upl_String *dest, const Upl_StringView src);
void upl_string_append(Upl_String *dest, Upl_String str);
void upl_string_append_char(Upl_String *dest, char ch);
void upl_string_append_char_at(Upl_String *dest, char ch, size_t index);
void upl_string_append_cstr(Upl_String *dest, const char *cstr);
void upl_string_append_view(Upl_String *dest, Upl_StringView view);
void upl_string_remove(Upl_String *dest, size_t index, size_t size);

bool upl_string_view_contains(Upl_StringView haystack, Upl_StringView needle, bool case_sensitive);
bool upl_string_contains(Upl_String haystack, Upl_String needle, bool case_sensitive);
bool upl_strings_equal(Upl_String str1, Upl_String str2, bool case_sensitive);
bool upl_string_views_equal(Upl_StringView view1, Upl_StringView view2, bool case_sensitive);
bool upl_string_view_equals_cstr(Upl_StringView view, const char *cstr, bool case_sensitive);
bool upl_string_equals_cstr(Upl_String str, const char *cstr, bool case_sensitive);

Upl_StringView upl_string_view_trim(Upl_StringView view);
Upl_StringView upl_string_view_trim_left(Upl_StringView view);
Upl_StringView upl_string_view_trim_right(Upl_StringView view);
Upl_String upl_string_trim(Upl_String str);

Upl_String upl_string_to_lower(Upl_String str);
Upl_String upl_string_to_upper(Upl_String str);
void upl_string_to_lower_inplace(Upl_String *str);
void upl_string_to_upper_inplace(Upl_String *str);

size_t upl_string_split(const Upl_String *str, char delim, Upl_StringView *out_parts, size_t max_parts);
size_t upl_string_view_split(Upl_StringView view, char delim, Upl_StringView *out_parts, size_t max_parts);
Upl_String upl_string_replace(Upl_String str, Upl_String find, Upl_String replace, bool case_sensitive);

size_t upl_string_view_find(Upl_StringView haystack, Upl_StringView needle, bool case_sensitive);
size_t upl_string_find(Upl_String haystack, Upl_String needle, bool case_sensitive);
bool upl_string_view_starts_with(Upl_StringView view, Upl_StringView prefix, bool case_sensitive);
bool upl_string_view_ends_with(Upl_StringView view, Upl_StringView suffix, bool case_sensitive);
bool upl_string_starts_with(Upl_String str, Upl_String prefix, bool case_sensitive);
bool upl_string_ends_with(Upl_String str, Upl_String suffix, bool case_sensitive);

bool upl_string_is_empty(Upl_String str);
bool upl_string_view_is_empty(Upl_StringView view);
Upl_String upl_string_format(const char *fmt, ...);

bool upl_string_is_char_boundary(const Upl_String *str, size_t index);
size_t upl_string_prev_char(const Upl_String *str, size_t index);
size_t upl_string_next_char(const Upl_String *str, size_t index);
size_t upl_string_insert_codepoint(Upl_String *dest, size_t index, uint32_t codepoint);
bool upl_string_append_codepoint(Upl_String *dest, uint32_t codepoint);

const char *upl_data_path(Upl_Plugin *plugin);

bool upl_localization_set_current(Upl_Plugin *plugin, const char *language_code);
void upl_localization_set_current_lang(Upl_Plugin *plugin, Upl_Language *language);
Upl_Language *upl_localization_get_current(Upl_Plugin *plugin);
void upl_localization_reload_meta_cache(Upl_Plugin *plugin);
const Upl_LanguageMeta *upl_localization_get_languages(Upl_Plugin *plugin, uint32_t *out_count);
void upl_localization_split_locale(const char *code, Upl_String *out_lang, Upl_String *out_region);
bool upl_localization_load(Upl_Plugin *plugin, const char *language_code, Upl_Language *out_language);
bool upl_localization_load_file(const char *path, Upl_Language *out_language);
const char *upl_localization_get(const Upl_Language *language, const char *key);
Upl_String upl_localization_format(const Upl_Language *language, const char *key, const char *const *args, uint32_t arg_count);
void upl_localization_free(Upl_Language *language);

#ifdef __cplusplus
}
#endif
