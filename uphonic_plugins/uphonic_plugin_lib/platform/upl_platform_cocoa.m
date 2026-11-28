#import <Cocoa/Cocoa.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <mach/mach_time.h>
#include <dirent.h>

#define UPL_WINDOW_API CLAP_WINDOW_API_COCOA
#define UPL_USE_HOST_TIMER 0
#define UPL_WINDOW_LOGICAL_SIZE 1

#define UPL_COCOA_DEVICE_LCTRL	0x00000001
#define UPL_COCOA_DEVICE_LSHIFT	0x00000002
#define UPL_COCOA_DEVICE_RSHIFT	0x00000004
#define UPL_COCOA_DEVICE_LCMD	0x00000008
#define UPL_COCOA_DEVICE_RCMD	0x00000010
#define UPL_COCOA_DEVICE_LALT	0x00000020
#define UPL_COCOA_DEVICE_RALT	0x00000040
#define UPL_COCOA_DEVICE_RCTRL	0x00002000

typedef struct
{
	NSView *view;
	CFRunLoopTimerRef timer;
	NSTrackingArea *tracking_area;
	NSUInteger marked_length;
	bool ime_handled;
}
Upl_CocoaWindow;

typedef struct
{
	Class view_class;
	Ivar plugin_ivar;
}
Upl_CocoaState;

typedef struct
{
	Upl_Plugin *plugin;
	NSOpenPanel *panel;
}
Upl_CocoaFileDialog;

static Upl_CocoaState upl__cocoa_state;

static double upl__time(void)
{
	static mach_timebase_info_data_t timebase;
	if (timebase.denom == 0)
		mach_timebase_info(&timebase);

	return (double)mach_absolute_time() * (double)timebase.numer / (double)timebase.denom * 1e-9;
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

static Upl_Plugin *upl__cocoa_plugin(id view)
{
	return *(Upl_Plugin **)((uint8_t *)(__bridge void *)view + ivar_getOffset(upl__cocoa_state.plugin_ivar));
}

static void upl__cocoa_set_plugin(id view, Upl_Plugin *plugin)
{
	*(Upl_Plugin **)((uint8_t *)(__bridge void *)view + ivar_getOffset(upl__cocoa_state.plugin_ivar)) = plugin;
}

static void upl__cocoa_mouse(id view, NSEvent *event)
{
	Upl_Plugin *plugin = upl__cocoa_plugin(view);
	if (!plugin)
		return;

	const NSPoint point = [(NSView *)view convertPoint:[event locationInWindow] fromView:nil];
	const float scale = plugin->gui.scale;
	upl__input_set_shift(plugin, ([event modifierFlags] & NSEventModifierFlagShift) != 0);
	upl__input_mouse_move(plugin, (int32_t)(point.x * scale), (int32_t)(point.y * scale));
}

static void upl__cocoa_button(id view, NSEvent *event, Upl_MouseButton button, bool down)
{
	upl__cocoa_mouse(view, event);
	Upl_Plugin *plugin = upl__cocoa_plugin(view);
	if (!plugin)
		return;

	if (down)
		[[(NSView *)view window] makeFirstResponder:(NSView *)view];

	upl__input_mouse_button(plugin, button, down);
}

static Upl_Key upl__cocoa_key(unsigned short code)
{
	static const Upl_Key keys[128] = {
		[0x00] = UPL_KEY_A, [0x01] = UPL_KEY_S, [0x02] = UPL_KEY_D, [0x03] = UPL_KEY_F,
		[0x04] = UPL_KEY_H, [0x05] = UPL_KEY_G, [0x06] = UPL_KEY_Z, [0x07] = UPL_KEY_X,
		[0x08] = UPL_KEY_C, [0x09] = UPL_KEY_V, [0x0B] = UPL_KEY_B, [0x0C] = UPL_KEY_Q,
		[0x0D] = UPL_KEY_W, [0x0E] = UPL_KEY_E, [0x0F] = UPL_KEY_R, [0x10] = UPL_KEY_Y,
		[0x11] = UPL_KEY_T, [0x12] = UPL_KEY_1, [0x13] = UPL_KEY_2, [0x14] = UPL_KEY_3,
		[0x15] = UPL_KEY_4, [0x16] = UPL_KEY_6, [0x17] = UPL_KEY_5, [0x18] = UPL_KEY_EQUAL,
		[0x19] = UPL_KEY_9, [0x1A] = UPL_KEY_7, [0x1B] = UPL_KEY_MINUS, [0x1C] = UPL_KEY_8,
		[0x1D] = UPL_KEY_0, [0x1E] = UPL_KEY_RBRACKET, [0x1F] = UPL_KEY_O, [0x20] = UPL_KEY_U,
		[0x21] = UPL_KEY_LBRACKET, [0x22] = UPL_KEY_I, [0x23] = UPL_KEY_P, [0x24] = UPL_KEY_ENTER,
		[0x25] = UPL_KEY_L, [0x26] = UPL_KEY_J, [0x27] = UPL_KEY_APOSTROPHE, [0x28] = UPL_KEY_K,
		[0x29] = UPL_KEY_SEMICOLON, [0x2A] = UPL_KEY_BACKSLASH, [0x2B] = UPL_KEY_COMMA, [0x2C] = UPL_KEY_SLASH,
		[0x2D] = UPL_KEY_N, [0x2E] = UPL_KEY_M, [0x2F] = UPL_KEY_PERIOD, [0x30] = UPL_KEY_TAB,
		[0x31] = UPL_KEY_SPACE, [0x32] = UPL_KEY_GRAVE, [0x33] = UPL_KEY_BACKSPACE, [0x35] = UPL_KEY_ESCAPE,
		[0x36] = UPL_KEY_RSUPER, [0x37] = UPL_KEY_LSUPER, [0x38] = UPL_KEY_LSHIFT, [0x39] = UPL_KEY_CAPITAL,
		[0x3A] = UPL_KEY_LALT, [0x3B] = UPL_KEY_LCONTROL, [0x3C] = UPL_KEY_RSHIFT, [0x3D] = UPL_KEY_RALT,
		[0x3E] = UPL_KEY_RCONTROL, [0x40] = UPL_KEY_F17, [0x41] = UPL_KEY_DECIMAL, [0x43] = UPL_KEY_MULTIPLY,
		[0x45] = UPL_KEY_ADD, [0x47] = UPL_KEY_NUMLOCK, [0x4B] = UPL_KEY_DIVIDE, [0x4C] = UPL_KEY_ENTER,
		[0x4E] = UPL_KEY_SUBTRACT, [0x4F] = UPL_KEY_F18, [0x50] = UPL_KEY_F19, [0x51] = UPL_KEY_NUMPAD_EQUAL,
		[0x52] = UPL_KEY_NUMPAD0, [0x53] = UPL_KEY_NUMPAD1, [0x54] = UPL_KEY_NUMPAD2, [0x55] = UPL_KEY_NUMPAD3,
		[0x56] = UPL_KEY_NUMPAD4, [0x57] = UPL_KEY_NUMPAD5, [0x58] = UPL_KEY_NUMPAD6, [0x59] = UPL_KEY_NUMPAD7,
		[0x5A] = UPL_KEY_F20, [0x5B] = UPL_KEY_NUMPAD8, [0x5C] = UPL_KEY_NUMPAD9, [0x60] = UPL_KEY_F5,
		[0x61] = UPL_KEY_F6, [0x62] = UPL_KEY_F7, [0x63] = UPL_KEY_F3, [0x64] = UPL_KEY_F8,
		[0x65] = UPL_KEY_F9, [0x67] = UPL_KEY_F11, [0x69] = UPL_KEY_F13, [0x6A] = UPL_KEY_F16,
		[0x6B] = UPL_KEY_F14, [0x6D] = UPL_KEY_F10, [0x6F] = UPL_KEY_F12, [0x71] = UPL_KEY_F15,
		[0x72] = UPL_KEY_INSERT, [0x73] = UPL_KEY_HOME, [0x74] = UPL_KEY_PAGE_UP, [0x75] = UPL_KEY_DELETE,
		[0x76] = UPL_KEY_F4, [0x77] = UPL_KEY_END, [0x78] = UPL_KEY_F2, [0x79] = UPL_KEY_PAGE_DOWN,
		[0x7A] = UPL_KEY_F1, [0x7B] = UPL_KEY_LEFT, [0x7C] = UPL_KEY_RIGHT, [0x7D] = UPL_KEY_DOWN,
		[0x7E] = UPL_KEY_UP
	};

	return code < 128 ? keys[code] : UPL_KEY_NONE;
}

static void upl__cocoa_emit_text(Upl_Plugin *plugin, NSString *text)
{
	const NSUInteger length = [text length];
	for (NSUInteger i = 0; i < length; i++)
	{
		uint32_t codepoint = [text characterAtIndex:i];
		if (codepoint >= 0xD800 && codepoint <= 0xDBFF && i + 1 < length)
		{
			const uint32_t low = [text characterAtIndex:i + 1];
			if (low >= 0xDC00 && low <= 0xDFFF)
			{
				codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
				i++;
			}
		}

		upl__input_text(plugin, codepoint);
	}
}

static void upl__cocoa_key_down(id self, SEL cmd, NSEvent *event)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin || !plugin->gui.window)
		return;

	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	const bool text_mode = plugin->gui.ime.mode == UPL_IME_MODE_TEXT;
	const bool was_composing = text_mode && window->marked_length > 0;
	if (!was_composing)
		upl__input_key(plugin, upl__cocoa_key([event keyCode]), true, [event isARepeat]);

	if ([event modifierFlags] & NSEventModifierFlagCommand)
		return;

	if (text_mode)
	{
		window->ime_handled = false;
		[(NSView *)self interpretKeyEvents:@[event]];
		if (window->ime_handled || was_composing)
			return;
	}

	upl__cocoa_emit_text(plugin, [event characters]);
}

static int32_t upl__cocoa_utf8_offset(NSString *string, NSUInteger utf16_index)
{
	const NSUInteger length = [string length];
	if (utf16_index > length)
		utf16_index = length;

	if (utf16_index > 0 && utf16_index < length)
		utf16_index = [string rangeOfComposedCharacterSequenceAtIndex:utf16_index].location;

	return (int32_t)[[string substringToIndex:utf16_index] lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
}

static void upl__cocoa_ime_set_composition(Upl_Plugin *plugin, NSAttributedString *text, NSRange selection)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	Upl_Ime *ime = &plugin->gui.ime;
	NSString *string = [text string];
	upl__ime_clear_composition(plugin);
	window->marked_length = [string length];
	if ([string length] == 0)
		return;

	const char *utf8 = [string UTF8String];
	int32_t length = (int32_t)strlen(utf8);
	if (length >= UPL_IME_MAX_TEXT)
	{
		length = UPL_IME_MAX_TEXT - 1;
		while (length > 0 && upl_utf8_is_continuation(utf8[length]))
			length--;
	}

	memcpy(ime->text, utf8, (size_t)length);
	ime->text[length] = '\0';
	ime->length = length;
	ime->composing = true;

	const int32_t cursor = upl__cocoa_utf8_offset(string, NSMaxRange(selection));
	ime->cursor = cursor < length ? cursor : length;

	[text enumerateAttribute:NSMarkedClauseSegmentAttributeName inRange:NSMakeRange(0, [string length]) options:0 usingBlock:^(id value, NSRange range, BOOL *stop)
	{
		(void)value;
		(void)stop;
		int32_t start = upl__cocoa_utf8_offset(string, range.location);
		int32_t end = upl__cocoa_utf8_offset(string, NSMaxRange(range));
		if (start > length)
			start = length;
		if (end > length)
			end = length;

		const bool target = selection.length > 0 && NSIntersectionRange(range, selection).length > 0;
		upl__ime_push_clause(plugin, start, end, target);
	}];
}

static BOOL upl__cocoa_has_marked_text(id self, SEL cmd)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	return plugin && plugin->gui.window && ((Upl_CocoaWindow *)plugin->gui.window)->marked_length > 0;
}

static NSRange upl__cocoa_marked_range(id self, SEL cmd)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	const NSUInteger length = plugin && plugin->gui.window ? ((Upl_CocoaWindow *)plugin->gui.window)->marked_length : 0;
	return length > 0 ? NSMakeRange(0, length) : NSMakeRange(NSNotFound, 0);
}

static NSRange upl__cocoa_selected_range(id self, SEL cmd)
{
	(void)self;
	(void)cmd;
	return NSMakeRange(NSNotFound, 0);
}

static void upl__cocoa_set_marked_text(id self, SEL cmd, id string, NSRange selected_range, NSRange replacement_range)
{
	(void)cmd;
	(void)replacement_range;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin || !plugin->gui.window)
		return;

	NSAttributedString *text = [string isKindOfClass:[NSAttributedString class]] ? [string retain] : [[NSAttributedString alloc] initWithString:string];
	upl__cocoa_ime_set_composition(plugin, text, selected_range);
	[text release];
	((Upl_CocoaWindow *)plugin->gui.window)->ime_handled = true;
}

static void upl__cocoa_unmark_text(id self, SEL cmd)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin || !plugin->gui.window)
		return;

	((Upl_CocoaWindow *)plugin->gui.window)->marked_length = 0;
	upl__ime_clear_composition(plugin);
}

static NSArray *upl__cocoa_valid_attributes(id self, SEL cmd)
{
	(void)self;
	(void)cmd;
	return @[];
}

static NSAttributedString *upl__cocoa_attributed_substring(id self, SEL cmd, NSRange range, NSRangePointer actual_range)
{
	(void)self;
	(void)cmd;
	(void)range;
	(void)actual_range;
	return nil;
}

static void upl__cocoa_insert_text(id self, SEL cmd, id string, NSRange replacement_range)
{
	(void)cmd;
	(void)replacement_range;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin || !plugin->gui.window)
		return;

	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	window->marked_length = 0;
	upl__ime_clear_composition(plugin);
	upl__cocoa_emit_text(plugin, [string isKindOfClass:[NSAttributedString class]] ? [string string] : string);
	window->ime_handled = true;
}

static NSUInteger upl__cocoa_character_index(id self, SEL cmd, NSPoint point)
{
	(void)self;
	(void)cmd;
	(void)point;
	return 0;
}

static NSRect upl__cocoa_first_rect(id self, SEL cmd, NSRange range, NSRangePointer actual_range)
{
	(void)cmd;
	(void)range;
	(void)actual_range;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin)
		return NSZeroRect;

	const Upl_Ime *ime = &plugin->gui.ime;
	const float scale = plugin->gui.scale > 0.0f ? plugin->gui.scale : 1.0f;
	const NSRect area = NSMakeRect((ime->area_x + ime->caret_x) / scale, ime->area_y / scale, 1.0, ime->area_height / scale);
	NSView *view = (NSView *)self;
	return [[view window] convertRectToScreen:[view convertRect:area toView:nil]];
}

static void upl__cocoa_do_command(id self, SEL cmd, SEL selector)
{
	(void)self;
	(void)cmd;
	(void)selector;
}

static void upl__ime_platform_apply_area(Upl_Plugin *plugin)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	[[window->view inputContext] invalidateCharacterCoordinates];
}

static void upl__ime_platform_cancel(Upl_Plugin *plugin)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	if (window->marked_length > 0)
		[[window->view inputContext] discardMarkedText];

	window->marked_length = 0;
}

static void upl__ime_platform_set_mode(Upl_Plugin *plugin, Upl_ImeMode mode)
{
	if (mode == UPL_IME_MODE_TEXT)
		upl__ime_platform_apply_area(plugin);
	else
		upl__ime_platform_cancel(plugin);
}

static void upl__cocoa_add_text_input_method(Class view_class, SEL selector, IMP implementation)
{
	Protocol *protocol = @protocol(NSTextInputClient);
	struct objc_method_description description = protocol_getMethodDescription(protocol, selector, YES, YES);
	if (!description.types)
		description = protocol_getMethodDescription(protocol, selector, NO, YES);

	if (description.types)
		class_addMethod(view_class, selector, implementation, description.types);
}

static void upl__cocoa_key_up(id self, SEL cmd, NSEvent *event)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (plugin)
		upl__input_key(plugin, upl__cocoa_key([event keyCode]), false, false);
}

static void upl__cocoa_flags_changed(id self, SEL cmd, NSEvent *event)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin)
		return;

	const NSUInteger flags = [event modifierFlags];
	upl__input_key(plugin, UPL_KEY_LSHIFT, (flags & UPL_COCOA_DEVICE_LSHIFT) != 0, false);
	upl__input_key(plugin, UPL_KEY_RSHIFT, (flags & UPL_COCOA_DEVICE_RSHIFT) != 0, false);
	upl__input_key(plugin, UPL_KEY_LCONTROL, (flags & UPL_COCOA_DEVICE_LCTRL) != 0, false);
	upl__input_key(plugin, UPL_KEY_RCONTROL, (flags & UPL_COCOA_DEVICE_RCTRL) != 0, false);
	upl__input_key(plugin, UPL_KEY_LALT, (flags & UPL_COCOA_DEVICE_LALT) != 0, false);
	upl__input_key(plugin, UPL_KEY_RALT, (flags & UPL_COCOA_DEVICE_RALT) != 0, false);
	upl__input_key(plugin, UPL_KEY_LSUPER, (flags & UPL_COCOA_DEVICE_LCMD) != 0, false);
	upl__input_key(plugin, UPL_KEY_RSUPER, (flags & UPL_COCOA_DEVICE_RCMD) != 0, false);
}

static BOOL upl__cocoa_become_first_responder(id self, SEL cmd)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (plugin)
		upl__input_focus(plugin, true);

	return YES;
}

static BOOL upl__cocoa_resign_first_responder(id self, SEL cmd)
{
	(void)cmd;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (plugin)
		upl__input_focus(plugin, false);

	return YES;
}

static BOOL upl__cocoa_yes(id self, SEL cmd)
{
	(void)self;
	(void)cmd;
	return YES;
}

static BOOL upl__cocoa_accepts_first_mouse(id self, SEL cmd, NSEvent *event)
{
	(void)self;
	(void)cmd;
	(void)event;
	return YES;
}

static void upl__cocoa_draw_rect(id self, SEL cmd, NSRect rect)
{
	(void)cmd;
	(void)rect;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin || !plugin->gui.created)
		return;

	const Upl_Gui *gui = &plugin->gui;
	upl__cg_begin([[NSGraphicsContext currentContext] CGContext], gui->scale, gui->width, gui->height);
	upl__gui_draw(plugin);
	upl__cg_end();
}

static void upl__cocoa_mouse_moved(id self, SEL cmd, NSEvent *event)
{
	(void)cmd;
	upl__cocoa_mouse(self, event);
}

static void upl__cocoa_mouse_exited(id self, SEL cmd, NSEvent *event)
{
	(void)cmd;
	(void)event;
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (plugin)
		upl__input_mouse_leave(plugin);
}

static void upl__cocoa_left_down(id self, SEL cmd, NSEvent *event) { (void)cmd; upl__cocoa_button(self, event, UPL_MOUSE_LEFT, true); }
static void upl__cocoa_left_up(id self, SEL cmd, NSEvent *event) { (void)cmd; upl__cocoa_button(self, event, UPL_MOUSE_LEFT, false); }
static void upl__cocoa_right_down(id self, SEL cmd, NSEvent *event) { (void)cmd; upl__cocoa_button(self, event, UPL_MOUSE_RIGHT, true); }
static void upl__cocoa_right_up(id self, SEL cmd, NSEvent *event) { (void)cmd; upl__cocoa_button(self, event, UPL_MOUSE_RIGHT, false); }
static void upl__cocoa_other_down(id self, SEL cmd, NSEvent *event) { (void)cmd; upl__cocoa_button(self, event, UPL_MOUSE_MIDDLE, true); }
static void upl__cocoa_other_up(id self, SEL cmd, NSEvent *event) { (void)cmd; upl__cocoa_button(self, event, UPL_MOUSE_MIDDLE, false); }

static void upl__cocoa_scroll(id self, SEL cmd, NSEvent *event)
{
	(void)cmd;
	upl__cocoa_mouse(self, event);
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	if (!plugin)
		return;

	const float delta = (float)[event scrollingDeltaY];
	upl__input_mouse_wheel(plugin, [event hasPreciseScrollingDeltas] ? delta * 0.1f : delta);
}

static void upl__cocoa_update_tracking_areas(id self, SEL cmd)
{
	Upl_Plugin *plugin = upl__cocoa_plugin(self);
	struct objc_super super_info = { self, [NSView class] };
	((void (*)(struct objc_super *, SEL))objc_msgSendSuper)(&super_info, cmd);

	if (!plugin || !plugin->gui.window)
		return;

	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	NSView *view = (NSView *)self;
	if (window->tracking_area)
	{
		[view removeTrackingArea:window->tracking_area];
		[window->tracking_area release];
	}

	window->tracking_area = [[NSTrackingArea alloc] initWithRect:[view bounds] options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect owner:view userInfo:nil];
	[view addTrackingArea:window->tracking_area];
}

static bool upl__cocoa_register_class(void)
{
	Upl_CocoaState *state = &upl__cocoa_state;
	if (state->view_class)
		return true;

	char name[64];
	snprintf(name, sizeof(name), "UplView_%p", (void *)state);
	Class view_class = objc_allocateClassPair([NSView class], name, 0);
	if (!view_class)
		return false;

	class_addIvar(view_class, "upl_plugin", sizeof(void *), (uint8_t)__builtin_ctz(sizeof(void *)), "^v");
	class_addMethod(view_class, @selector(isFlipped), (IMP)upl__cocoa_yes, "c@:");
	class_addMethod(view_class, @selector(isOpaque), (IMP)upl__cocoa_yes, "c@:");
	class_addMethod(view_class, @selector(acceptsFirstMouse:), (IMP)upl__cocoa_accepts_first_mouse, "c@:@");
	class_addMethod(view_class, @selector(acceptsFirstResponder), (IMP)upl__cocoa_yes, "c@:");
	class_addMethod(view_class, @selector(becomeFirstResponder), (IMP)upl__cocoa_become_first_responder, "c@:");
	class_addMethod(view_class, @selector(resignFirstResponder), (IMP)upl__cocoa_resign_first_responder, "c@:");
	class_addMethod(view_class, @selector(keyDown:), (IMP)upl__cocoa_key_down, "v@:@");
	class_addMethod(view_class, @selector(keyUp:), (IMP)upl__cocoa_key_up, "v@:@");
	class_addMethod(view_class, @selector(flagsChanged:), (IMP)upl__cocoa_flags_changed, "v@:@");
	class_addProtocol(view_class, @protocol(NSTextInputClient));
	upl__cocoa_add_text_input_method(view_class, @selector(hasMarkedText), (IMP)upl__cocoa_has_marked_text);
	upl__cocoa_add_text_input_method(view_class, @selector(markedRange), (IMP)upl__cocoa_marked_range);
	upl__cocoa_add_text_input_method(view_class, @selector(selectedRange), (IMP)upl__cocoa_selected_range);
	upl__cocoa_add_text_input_method(view_class, @selector(setMarkedText:selectedRange:replacementRange:), (IMP)upl__cocoa_set_marked_text);
	upl__cocoa_add_text_input_method(view_class, @selector(unmarkText), (IMP)upl__cocoa_unmark_text);
	upl__cocoa_add_text_input_method(view_class, @selector(validAttributesForMarkedText), (IMP)upl__cocoa_valid_attributes);
	upl__cocoa_add_text_input_method(view_class, @selector(attributedSubstringForProposedRange:actualRange:), (IMP)upl__cocoa_attributed_substring);
	upl__cocoa_add_text_input_method(view_class, @selector(insertText:replacementRange:), (IMP)upl__cocoa_insert_text);
	upl__cocoa_add_text_input_method(view_class, @selector(characterIndexForPoint:), (IMP)upl__cocoa_character_index);
	upl__cocoa_add_text_input_method(view_class, @selector(firstRectForCharacterRange:actualRange:), (IMP)upl__cocoa_first_rect);
	upl__cocoa_add_text_input_method(view_class, @selector(doCommandBySelector:), (IMP)upl__cocoa_do_command);
	class_addMethod(view_class, @selector(drawRect:), (IMP)upl__cocoa_draw_rect, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
	class_addMethod(view_class, @selector(mouseMoved:), (IMP)upl__cocoa_mouse_moved, "v@:@");
	class_addMethod(view_class, @selector(mouseDragged:), (IMP)upl__cocoa_mouse_moved, "v@:@");
	class_addMethod(view_class, @selector(rightMouseDragged:), (IMP)upl__cocoa_mouse_moved, "v@:@");
	class_addMethod(view_class, @selector(otherMouseDragged:), (IMP)upl__cocoa_mouse_moved, "v@:@");
	class_addMethod(view_class, @selector(mouseEntered:), (IMP)upl__cocoa_mouse_moved, "v@:@");
	class_addMethod(view_class, @selector(mouseExited:), (IMP)upl__cocoa_mouse_exited, "v@:@");
	class_addMethod(view_class, @selector(mouseDown:), (IMP)upl__cocoa_left_down, "v@:@");
	class_addMethod(view_class, @selector(mouseUp:), (IMP)upl__cocoa_left_up, "v@:@");
	class_addMethod(view_class, @selector(rightMouseDown:), (IMP)upl__cocoa_right_down, "v@:@");
	class_addMethod(view_class, @selector(rightMouseUp:), (IMP)upl__cocoa_right_up, "v@:@");
	class_addMethod(view_class, @selector(otherMouseDown:), (IMP)upl__cocoa_other_down, "v@:@");
	class_addMethod(view_class, @selector(otherMouseUp:), (IMP)upl__cocoa_other_up, "v@:@");
	class_addMethod(view_class, @selector(scrollWheel:), (IMP)upl__cocoa_scroll, "v@:@");
	class_addMethod(view_class, @selector(updateTrackingAreas), (IMP)upl__cocoa_update_tracking_areas, "v@:");
	objc_registerClassPair(view_class);

	state->view_class = view_class;
	state->plugin_ivar = class_getInstanceVariable(view_class, "upl_plugin");
	return true;
}

static void upl__cocoa_timer(CFRunLoopTimerRef timer, void *info)
{
	(void)timer;
	upl__gui_tick((Upl_Plugin *)info);
}

static void upl__cocoa_apply_scale(Upl_Plugin *plugin)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	NSWindow *host_window = [window->view window];
	const float scale = host_window ? (float)[host_window backingScaleFactor] : 1.0f;
	if (scale == plugin->gui.scale && plugin->gui.width > 0)
		return;

	plugin->gui.scale = scale;
	upl__gui_update_size(plugin);
}

static bool upl__window_create(Upl_Plugin *plugin, const clap_window_t *parent)
{
	if (strcmp(parent->api, CLAP_WINDOW_API_COCOA) != 0 || !upl__cocoa_register_class())
		return false;

	NSView *parent_view = (NSView *)parent->cocoa;
	const NSRect frame = NSMakeRect(0.0, 0.0, (CGFloat)upl_descriptor.gui_width, (CGFloat)upl_descriptor.gui_height);
	NSView *view = [[upl__cocoa_state.view_class alloc] initWithFrame:frame];
	if (!view)
		return false;

	Upl_CocoaWindow *window = (Upl_CocoaWindow *)calloc(1, sizeof(Upl_CocoaWindow));
	window->view = view;
	plugin->gui.window = window;
	upl__cocoa_set_plugin(view, plugin);

	[parent_view addSubview:view];
	[view setHidden:!plugin->gui.visible];
	[view updateTrackingAreas];
	upl__cocoa_apply_scale(plugin);

	CFRunLoopTimerContext context = { 0, plugin, NULL, NULL, NULL };
	const CFTimeInterval interval = (CFTimeInterval)UPL_FRAME_INTERVAL_MS / 1000.0;
	window->timer = CFRunLoopTimerCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + interval, interval, 0, 0, upl__cocoa_timer, &context);
	CFRunLoopAddTimer(CFRunLoopGetMain(), window->timer, kCFRunLoopCommonModes);
	return true;
}

static void upl__window_destroy(Upl_Plugin *plugin)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	if (!window)
		return;

	CFRunLoopTimerInvalidate(window->timer);
	CFRelease(window->timer);

	if (window->tracking_area)
	{
		[window->view removeTrackingArea:window->tracking_area];
		[window->tracking_area release];
	}

	if (window->marked_length > 0)
		[[window->view inputContext] discardMarkedText];

	upl__cocoa_set_plugin(window->view, NULL);
	[window->view removeFromSuperview];
	[window->view release];
	free(window);
	plugin->gui.window = NULL;
}

static void upl__window_resize(Upl_Plugin *plugin)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	[window->view setFrameSize:NSMakeSize((CGFloat)upl_descriptor.gui_width, (CGFloat)upl_descriptor.gui_height)];
}

static void upl__window_set_visible(Upl_Plugin *plugin, bool visible)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	[window->view setHidden:!visible];
}

static void upl__window_redraw(Upl_Plugin *plugin)
{
	Upl_CocoaWindow *window = (Upl_CocoaWindow *)plugin->gui.window;
	[window->view setNeedsDisplay:YES];
}

static void upl__window_poll(Upl_Plugin *plugin)
{
	upl__cocoa_apply_scale(plugin);
}

static void upl__cocoa_file_dialog_done(Upl_CocoaFileDialog *state, NSModalResponse response)
{
	Upl_Plugin *plugin = state->plugin;
	NSURL *url = response == NSModalResponseOK ? [[state->panel URLs] firstObject] : nil;
	const char *path = url ? [url fileSystemRepresentation] : NULL;

	if (plugin)
	{
		plugin->file_dialog.platform = NULL;
		upl__file_dialog_finish(plugin, path);
	}

	[state->panel release];
	free(state);
}

static bool upl__file_dialog_begin(Upl_Plugin *plugin, const Upl_FileDialog *dialog)
{
	Upl_CocoaFileDialog *state = (Upl_CocoaFileDialog *)calloc(1, sizeof(Upl_CocoaFileDialog));
	if (!state)
		return false;

	NSOpenPanel *panel = [[NSOpenPanel openPanel] retain];
	[panel setCanChooseFiles:YES];
	[panel setCanChooseDirectories:NO];
	[panel setAllowsMultipleSelection:NO];

	if (dialog->title)
	{
		NSString *title = [NSString stringWithUTF8String:dialog->title];
		[panel setTitle:title];
		[panel setMessage:title];
	}

	if (dialog->extensions && dialog->extensions[0])
	{
		NSMutableArray *types = [NSMutableArray array];
		for (const char *const *extension = dialog->extensions; *extension; extension++)
			[types addObject:[NSString stringWithUTF8String:*extension]];

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		[panel setAllowedFileTypes:types];
#pragma clang diagnostic pop
	}

	state->plugin = plugin;
	state->panel = panel;
	plugin->file_dialog.platform = state;

	[panel beginWithCompletionHandler:^(NSModalResponse response) {
		upl__cocoa_file_dialog_done(state, response);
	}];

	return true;
}

static void upl__file_dialog_poll(Upl_Plugin *plugin)
{
	(void)plugin;
}

static void upl__file_dialog_cancel(Upl_Plugin *plugin)
{
	Upl_CocoaFileDialog *state = (Upl_CocoaFileDialog *)plugin->file_dialog.platform;
	plugin->file_dialog.platform = NULL;
	upl__file_dialog_finish(plugin, NULL);

	if (!state)
		return;

	state->plugin = NULL;
	[state->panel cancel:nil];
}
