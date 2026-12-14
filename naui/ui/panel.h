#ifndef NAUI_PANEL_BORDER_COLOR_TAG
    #define NAUI_PANEL_BORDER_COLOR_TAG "naui_panel_border_color"
#endif

#ifndef NAUI_PANEL_BORDER_WIDTH
    #define NAUI_PANEL_BORDER_WIDTH 1.0f
#endif

#ifndef NAUI_PANEL_TITLEBAR_BG_COLOR_TAG
    #define NAUI_PANEL_TITLEBAR_BG_COLOR_TAG "naui_panel_title_bg_color"
#endif

#ifndef NAUI_PANEL_TITLEBAR_TEXT_COLOR_TAG
    #define NAUI_PANEL_TITLEBAR_TEXT_COLOR_TAG "naui_panel_title_text_color"
#endif

#ifndef NAUI_PANEL_TITLEBAR_PADDING
    #define NAUI_PANEL_TITLEBAR_PADDING ((Naui_Vec2){ 14.0f, 10.0f })
#endif

#ifndef NAUI_PANEL_BODY_BG_COLOR_TAG
    #define NAUI_PANEL_BODY_BG_COLOR_TAG "naui_panel_body_bg_color"
#endif

#ifndef NAUI_PANEL_ROUNDING
    #define NAUI_PANEL_ROUNDING 6
#endif

#ifndef NAUI_PANEL_TAB_INACTIVE_TEXT_COLOR_TAG
    #define NAUI_PANEL_TAB_INACTIVE_TEXT_COLOR_TAG "naui_panel_tab_inactive_text_color"
#endif

#ifndef NAUI_PANEL_TAB_ACCENT_COLOR_TAG
    #define NAUI_PANEL_TAB_ACCENT_COLOR_TAG "naui_panel_tab_accent_color"
#endif

#ifndef NAUI_PANEL_SHADOW_COLOR_TAG
    #define NAUI_PANEL_SHADOW_COLOR_TAG "naui_panel_shadow_color"
#endif

#ifndef NAUI_PANEL_INNER_SHADOW_COLOR_TAG
    #define NAUI_PANEL_INNER_SHADOW_COLOR_TAG "naui_panel_inner_shadow_color"
#endif

#ifndef NAUI_PANEL_FONT_SIZE
    #define NAUI_PANEL_FONT_SIZE 14
#endif

#ifndef NAUI_PANEL_BUTTON_HOVERED_BG_COLOR_TAG
    #define NAUI_PANEL_BUTTON_HOVERED_BG_COLOR_TAG "naui_panel_button_hovered_bg_color"
#endif

#ifndef NAUI_PANEL_CLOSE_HOVERED_BG_COLOR_TAG
    #define NAUI_PANEL_CLOSE_HOVERED_BG_COLOR_TAG "naui_panel_close_hovered_bg_color"
#endif

#ifndef NAUI_VIEWPORT_BG_COLOR_TAG
    #define NAUI_VIEWPORT_BG_COLOR_TAG "naui_viewport_bg_color"
#endif

#ifndef NAUI_DOCK_GUIDE_COLOR_TAG
    #define NAUI_DOCK_GUIDE_COLOR_TAG "naui_dock_guide_color"
#endif

#ifndef NAUI_DOCK_GUIDE_HOVERED_COLOR_TAG
    #define NAUI_DOCK_GUIDE_HOVERED_COLOR_TAG "naui_dock_guide_hovered_color"
#endif

#ifndef NAUI_DOCK_GUIDE_OUTLINE_COLOR_TAG
    #define NAUI_DOCK_GUIDE_OUTLINE_COLOR_TAG "naui_dock_guide_outline_color"
#endif

#ifndef NAUI_MINIMIZE_ICON_TAG
    #define NAUI_MINIMIZE_ICON_TAG "naui_icon_minimize"
#endif

#ifndef NAUI_MAXIMIZE_ICON_TAG
    #define NAUI_MAXIMIZE_ICON_TAG "naui_icon_maximize"
#endif

#ifndef NAUI_CLOSE_ICON_TAG
    #define NAUI_CLOSE_ICON_TAG "naui_icon_close"
#endif

typedef uint64_t Naui_PanelID;
typedef void(*Naui_PanelEvent)(void);

typedef uint8_t Naui_DockDirection;
enum
{
    NAUI_DOCK_DIRECTION_LEFT,
    NAUI_DOCK_DIRECTION_RIGHT,
    NAUI_DOCK_DIRECTION_TOP,
    NAUI_DOCK_DIRECTION_BOTTOM,
    NAUI_DOCK_DIRECTION_CENTER
};

typedef struct
{
    Naui_PanelEvent on_attach;
    Naui_PanelEvent on_detach;
    Naui_PanelEvent on_open;
    Naui_PanelEvent on_close;
    Naui_PanelEvent on_update;
    size_t user_data_size;
    const char *type_name;
}
Naui_PanelType;

typedef uint32_t Naui_PanelFlags;
enum
{
    NAUI_PANEL_FLAG_NONE = 0,
    NAUI_PANEL_FLAG_NO_CLOSE = 1 << 0,
    NAUI_PANEL_FLAG_NO_DOCK_TO_OTHER = 1 << 1,
    NAUI_PANEL_FLAG_NO_DOCK_FROM_OTHER = 1 << 2,
    NAUI_PANEL_FLAG_NO_DOCK = NAUI_PANEL_FLAG_NO_DOCK_TO_OTHER | NAUI_PANEL_FLAG_NO_DOCK_FROM_OTHER,
    NAUI_PANEL_FLAG_NO_UNDOCK = 1 << 3,
    NAUI_PANEL_FLAG_NO_MOVE = 1 << 4,
    NAUI_PANEL_FLAG_NO_RESIZE = 1 << 5,
    NAUI_PANEL_FLAG_NO_TITLE = 1 << 6,
    NAUI_PANEL_FLAG_ALWAYS_TO_FRONT = 1 << 7, // still not implemented
    NAUI_PANEL_FLAG_SERIALIZABLE = 1 << 8
};

#define NAUI_ATTACH_PANEL(type_name) naui_panel_attach(#type_name)
#define NAUI_FIND_PANEL_OF_TYPE(type_name) naui_panel_find_of_type(#type_name)

NAUI_API Naui_PanelID       naui_panel_attach               (const char *type_name);
NAUI_API void               naui_panel_detach               (Naui_PanelID panel_id);
NAUI_API void               naui_panel_register_type        (const char *name, Naui_PanelType type);

NAUI_API void               naui_panel_open                 (Naui_PanelID panel_id);
NAUI_API void               naui_panel_close                (Naui_PanelID panel_id);
NAUI_API bool               naui_panel_closed               (Naui_PanelID panel_id);
NAUI_API Leaf_BoundingBox   naui_panel_bounding_box         (Naui_PanelID panel_id);

NAUI_API void               naui_panel_set_title            (Naui_PanelID panel_id, const char *title);
NAUI_API void               naui_panel_set_size             (Naui_PanelID panel_id, Naui_Vec2 size);
NAUI_API void               naui_panel_set_min_size         (Naui_PanelID panel_id, Naui_Vec2 size);
NAUI_API void               naui_panel_enable_flags         (Naui_PanelID panel_id, Naui_PanelFlags flags);
NAUI_API void               naui_panel_disable_flags        (Naui_PanelID panel_id, Naui_PanelFlags flags);

NAUI_API void               naui_panel_occlude_all          (void);

NAUI_API void              *naui_panel_data                 (Naui_PanelID panel_id);
NAUI_API Naui_Vec2          naui_panel_size                 (Naui_PanelID panel_id);

NAUI_API Naui_PanelID       naui_panel_dock                 (Naui_PanelID target_id, Naui_PanelID guest_id, Naui_DockDirection direction, float split_ratio);
NAUI_API void               naui_panel_undock               (Naui_PanelID id);

NAUI_API void               naui_viewport_set               (Naui_PanelID id);
NAUI_API Naui_PanelID       naui_viewport_get               (void);

NAUI_API bool               naui_panel_is_hovered           (Naui_PanelID id);
NAUI_API bool               naui_panel_is_any_hovered       (void);

NAUI_API Naui_PanelID       naui_panel_find_of_type         (const char *type_name);

NAUI_API void               naui_render_panels_and_viewport (void);
NAUI_API Naui_PanelID       naui_panel_focused              (void);
NAUI_API void               naui_panel_focus                (Naui_PanelID panel_id);
NAUI_API float              naui_panel_fit_split_width      (Naui_PanelID panel_id, float width, float total_width, float max_fraction);
NAUI_API float              naui_panel_split_ratio          (Naui_PanelID panel_id);
NAUI_API bool               naui_panel_layout_pending       (void);
NAUI_API Naui_PanelID       naui_panel_current              (void);
NAUI_API void              *naui_panel_current_data         (void);

NAUI_API bool               naui_panel_layout_save          (const char *file_path);
NAUI_API bool               naui_panel_layout_load          (const char *file_path);
NAUI_API bool               naui_panel_layout_load_from_memory(const char *json, size_t length);

#ifdef _MSC_VER
  #pragma section(".CRT$XCU", read)
  #define NAUI_CONSTRUCTOR_NAMED(fn) \
      static void fn(void); \
      __declspec(allocate(".CRT$XCU")) void(*fn##_)(void) = fn; \
      static void fn(void)
#else
  #define NAUI_CONSTRUCTOR_NAMED(fn) \
      __attribute__((constructor)) static void fn(void)
#endif

#define __NAUI_DEFINE_PANEL_TYPE(name, data_size) \
    static void name##_on_attach(void); \
    static void name##_on_detach(void); \
    static void name##_on_open(void); \
    static void name##_on_close(void); \
    static void name##_on_update(void); \
    static Naui_PanelType _##name##_events = { \
        (Naui_PanelEvent)name##_on_attach, \
        (Naui_PanelEvent)name##_on_detach, \
        (Naui_PanelEvent)name##_on_open, \
        (Naui_PanelEvent)name##_on_close, \
        (Naui_PanelEvent)name##_on_update, \
        data_size, \
        #name \
    }; \
    NAUI_CONSTRUCTOR_NAMED(_register_##name) { \
        naui_panel_register_type(#name, _##name##_events); \
    }

#define NAUI_PANEL_WITH_DATA(name, data_type) __NAUI_DEFINE_PANEL_TYPE(name, sizeof(data_type))
#define NAUI_PANEL(name) __NAUI_DEFINE_PANEL_TYPE(name, 0)
