#define NAUI_PANEL_DEFAULT_WIDTH 1280
#define NAUI_PANEL_DEFAULT_HEIGHT 720

#define NAUI_PANEL_RESIZE_BORDER 6.0f

#define NAUI_MAIN_VIEWPORT_ID "_naui__main_viewport"

#define NAUI_ROOT_PANEL_ID "_naui__root_panel"
#define NAUI_CHILD_PANEL_ID "_naui__child_panel"
#define NAUI_PANEL_TAB_ID "_naui__panel_tab"
#define NAUI_PANEL_TITLEBAR_ID "_naui__panel_titlebar"

#define NAUI_CLOSE_BUTTON_ID "_naui__close_button"

#define NAUI_SPLIT_HANDLE_ID "_naui__split_handle"
#define NAUI_PANEL_BODY_ID "_naui__panel_body"

#define NAUI_DOCK_GUIDE_LEFT_ID "_naui__dock_guide_left"
#define NAUI_DOCK_GUIDE_RIGHT_ID "_naui__dock_guide_right"
#define NAUI_DOCK_GUIDE_TOP_ID "_naui__dock_guide_top"
#define NAUI_DOCK_GUIDE_BOTTOM_ID "_naui__dock_guide_bottom"
#define NAUI_DOCK_GUIDE_CENTER_ID "_naui__dock_guide_center"
#define NAUI_DOCK_GUIDE_VIEWPORT_ID "_naui__dock_guide_viewport"

typedef uint8_t Naui_SplitAxis;
enum
{
    NAUI_SPLIT_AXIS_VERTICAL = LEAF_DIRECTION_VERTICAL,
    NAUI_SPLIT_AXIS_HORIZONTAL = LEAF_DIRECTION_HORIZONTAL
};

typedef uint8_t Naui_PanelState;
enum
{
    NAUI_PANEL_STATE_OCCLUDED = 1 << 0,
    NAUI_PANEL_STATE_CLOSED = 1 << 1,
    NAUI_PANEL_STATE_CLOSE_HOVERED = 1 << 2,
    NAUI_PANEL_STATE_LAYOUT_CLAIMED = 1 << 3
};

typedef struct Naui_PanelNode Naui_PanelNode;
struct Naui_PanelNode
{
    const char     *title;
    Naui_PanelType  type;
    Naui_PanelNode *children[2];
    Naui_PanelNode *parent;
    Naui_PanelNode *root;
    Naui_List(Naui_PanelNode*) tabs;
    void           *user_data;
    Naui_Vec2       position, size, min_size;
    Leaf_BoundingBox body_bounds;
    Naui_PanelFlags flags;
    uint32_t        root_index;
    int32_t         active_tab;
    float           split_ratio;
    struct
    {
        float scale;
    }
    visual;
    Naui_SplitAxis  split_axis;
    Naui_PanelState state;
};

static inline void naui_panel_node_set_state(Naui_PanelNode *node, Naui_PanelState bit, bool enabled)
{
    if (enabled)
        node->state |= bit;
    else
        node->state &= ~bit;
}

typedef struct
{
    Naui_PanelNode *node;
}
Naui_PanelNodeWrapper;

#define NAUI_PANEL_COLORS(X) \
    X(dock_guide_hovered,      NAUI_DOCK_GUIDE_HOVERED_COLOR_TAG) \
    X(dock_guide,              NAUI_DOCK_GUIDE_COLOR_TAG) \
    X(dock_guide_outline,      NAUI_DOCK_GUIDE_OUTLINE_COLOR_TAG) \
    X(panel_close_hovered_bg,  NAUI_PANEL_CLOSE_HOVERED_BG_COLOR_TAG) \
    X(panel_titlebar_text,     NAUI_PANEL_TITLEBAR_TEXT_COLOR_TAG) \
    X(panel_tab_inactive_text, NAUI_PANEL_TAB_INACTIVE_TEXT_COLOR_TAG) \
    X(panel_tab_accent,        NAUI_PANEL_TAB_ACCENT_COLOR_TAG) \
    X(panel_titlebar_bg,       NAUI_PANEL_TITLEBAR_BG_COLOR_TAG) \
    X(panel_body_bg,           NAUI_PANEL_BODY_BG_COLOR_TAG) \
    X(panel_border,            NAUI_PANEL_BORDER_COLOR_TAG) \
    X(panel_shadow,            NAUI_PANEL_SHADOW_COLOR_TAG) \
    X(viewport_bg,             NAUI_VIEWPORT_BG_COLOR_TAG)

typedef struct
{
#define X(field, tag) Naui_Color field;
    NAUI_PANEL_COLORS(X)
#undef X
}
Naui_PanelColors;

typedef struct { char *key; Naui_PanelType value; } Naui_PanelTypeMapEntry;

typedef struct
{
    Naui_Map(Naui_PanelTypeMapEntry) panel_type_map;
    Naui_List(Naui_PanelNode*) root_nodes;

    Naui_PanelNode *main_viewport;

    Naui_PanelNode *dragging_node;
    Naui_PanelNode *resizing_node;
    Naui_PanelNode *split_resizing_node;

    Naui_PanelNode *current_panel; // The current rendered panel this frame
    Naui_PanelNode *focused_panel;

    Leaf_BoundingBox dock_guide_area;
    bool any_panel_hovered;
    bool occlude_all;

    Naui_Json pending_layout;
    bool has_pending_layout;
    Naui_PanelColors colors;
}
Naui_PanelManager;
static Naui_PanelManager naui__panel_manager_state = { 0 };

void naui_panel_refresh_colors(void)
{
    Naui_PanelColors *colors = &naui__panel_manager_state.colors;
#define X(field, tag) colors->field = naui_theme_color(tag);
    NAUI_PANEL_COLORS(X)
#undef X
}

static Naui_PanelNode *naui_alloc_panel_node(void) { return (Naui_PanelNode*)calloc(1, sizeof(Naui_PanelNode)); }
static void naui_free_panel_node(Naui_PanelNode *node) { free(node); }

static inline bool naui_internal_panel_child_hovered(Leaf_ID id)
{
    return !naui__panel_manager_state.occlude_all && leaf_hovered(id);
}

void naui_panel_register_type(const char *name, Naui_PanelType type)
{
    naui_strmap_put(naui__panel_manager_state.panel_type_map, name, type);
}

Naui_PanelID naui_panel_attach(const char *type_name)
{
    ptrdiff_t type_index = naui_strmap_get_index(naui__panel_manager_state.panel_type_map, type_name);
    if (type_index < 0)
    {
        fprintf(stderr, "[Naui]: Panel of type `%s` not found!", type_name);
        return 0;
    }

    Naui_PanelNode *node = naui_alloc_panel_node();
    node->type = naui__panel_manager_state.panel_type_map[type_index].value;
    node->position = (Naui_Vec2) { 32.0f, 32.0f };
    node->size = (Naui_Vec2) { NAUI_PANEL_DEFAULT_WIDTH, NAUI_PANEL_DEFAULT_HEIGHT };
    node->min_size = (Naui_Vec2) { 100.0f, 100.0f };
    node->root = node;
    node->root_index = (uint32_t)naui_list_len(naui__panel_manager_state.root_nodes);
    node->title = "\0";
    node->visual.scale = 1.0f;

    if (node->type.user_data_size)
        node->user_data = malloc(node->type.user_data_size);

    naui_list_push(naui__panel_manager_state.root_nodes, node);

    Naui_PanelNode *prev = naui__panel_manager_state.current_panel;
    naui__panel_manager_state.current_panel = node;
    if (node->type.on_attach)
        node->type.on_attach();
    naui__panel_manager_state.current_panel = prev;

    return (Naui_PanelID)node;
}

void naui_panel_set_title(Naui_PanelID panel_id, const char *title)
{
    ((Naui_PanelNode*)panel_id)->title = title;
}

void naui_panel_set_size(Naui_PanelID panel_id, Naui_Vec2 size)
{
    ((Naui_PanelNode*)panel_id)->size = size;
}

void naui_panel_set_min_size(Naui_PanelID panel_id, Naui_Vec2 size)
{
    ((Naui_PanelNode*)panel_id)->min_size = size;
}

void naui_panel_enable_flags(Naui_PanelID panel_id, Naui_PanelFlags flags)
{
    ((Naui_PanelNode*)panel_id)->flags |= flags;
}

void naui_panel_disable_flags(Naui_PanelID panel_id, Naui_PanelFlags flags)
{
    ((Naui_PanelNode*)panel_id)->flags &= ~flags;
}

static inline void naui_focus_panel_node(Naui_PanelNode *node)
{
    naui__panel_manager_state.focused_panel =
        node->tabs ? node->tabs[node->active_tab] : node;
}

static inline void naui_update_panel_focus(Naui_PanelNode *node)
{
    Naui_PanelNode *focused = naui__panel_manager_state.focused_panel;
    if (node->tabs && focused && focused->parent == node)
        naui__panel_manager_state.focused_panel = node->tabs[node->active_tab];

    if ((node->state & NAUI_PANEL_STATE_OCCLUDED) || !naui_any_mouse_pressed())
        return;
    naui_focus_panel_node(node);
}

static void naui_panel_bring_to_front_immediate(Naui_PanelNodeWrapper *wrapper)
{
    Naui_PanelNode *node = wrapper->node;
    Naui_PanelNode *root = node->root;

    if (root == naui__panel_manager_state.main_viewport)
        return;

    uint32_t last = (uint32_t)(naui_list_len(naui__panel_manager_state.root_nodes) - 1);
    if (root->root_index == last)
        return;

    for (uint32_t i = root->root_index; i < last; i++)
    {
        naui__panel_manager_state.root_nodes[i] = naui__panel_manager_state.root_nodes[i + 1];
        naui__panel_manager_state.root_nodes[i]->root_index = i;
    }

    naui__panel_manager_state.root_nodes[last] = root;
    root->root_index = last;
}

static void naui_panel_bring_to_front(Naui_PanelNode *node)
{
    Naui_PanelNodeWrapper node_wrapper = { node };
    naui_defer((Naui_DeferredEvent)naui_panel_bring_to_front_immediate, &node_wrapper, sizeof(Naui_PanelNodeWrapper));
}

void naui_panel_open(Naui_PanelID panel_id)
{
    Naui_PanelNode *node = (Naui_PanelNode*)panel_id;
    if (!(node->state & NAUI_PANEL_STATE_CLOSED))
        return;

    node->state &= ~NAUI_PANEL_STATE_CLOSED;

    node->position.x = NAUI_MAX(0.0f, (naui_app_width() - node->size.x) * 0.5f);
    node->position.y = NAUI_MAX(0.0f, (naui_app_height() - node->size.y) * 0.5f);

    node->visual.scale = 0.0f;

    naui_panel_bring_to_front(node);

    if (node->type.on_open)
        node->type.on_open();
}

void naui_panel_close(Naui_PanelID panel_id)
{
    Naui_PanelNode *node = (Naui_PanelNode*)panel_id;
    if (node->state & NAUI_PANEL_STATE_CLOSED)
        return;

    node->state |= NAUI_PANEL_STATE_CLOSED;
    node->state &= ~NAUI_PANEL_STATE_CLOSE_HOVERED;
    if (node->parent || node == naui__panel_manager_state.main_viewport)
        node->visual.scale = 0.0f;
    if (naui__panel_manager_state.focused_panel == node)
        naui__panel_manager_state.focused_panel = NULL;
    naui_panel_undock(panel_id);

    if (node->type.on_close)
    {
        Naui_PanelNode *prev = naui__panel_manager_state.current_panel;
        naui__panel_manager_state.current_panel = node;
        node->type.on_close();
        naui__panel_manager_state.current_panel = prev;
    }
}

bool naui_panel_closed(Naui_PanelID panel_id)
{
    return (((Naui_PanelNode*)panel_id)->state & NAUI_PANEL_STATE_CLOSED);
}

Leaf_BoundingBox naui_panel_bounding_box(Naui_PanelID panel_id)
{
    return ((Naui_PanelNode*)panel_id)->body_bounds;
}

void naui_panel_occlude_all(void)
{
    naui__panel_manager_state.occlude_all = true;
}

void *naui_panel_data(Naui_PanelID panel_id)
{
    return ((Naui_PanelNode*)panel_id)->user_data;
}

Naui_Vec2 naui_panel_size(Naui_PanelID panel_id)
{
    return ((Naui_PanelNode*)panel_id)->size;
}

static inline void naui_reset_root_indexes(uint32_t from)
{
    for (uint32_t i = from; i < naui_list_len(naui__panel_manager_state.root_nodes); i++)
        naui__panel_manager_state.root_nodes[i]->root_index = i;
}

void naui_viewport_set(Naui_PanelID id)
{
    naui__panel_manager_state.main_viewport = (Naui_PanelNode*)id;
    uint32_t removed_index = naui__panel_manager_state.main_viewport->root_index;
    naui_list_remove(naui__panel_manager_state.root_nodes, removed_index);
    naui_reset_root_indexes(removed_index);
}

Naui_PanelID naui_viewport_get(void)
{
    return (Naui_PanelID)naui__panel_manager_state.main_viewport;
}

static void naui_set_root_recursive(Naui_PanelNode *node, Naui_PanelNode *new_root)
{
    if (!node)
        return;
    node->root = new_root;
    naui_set_root_recursive(node->children[0], new_root);
    naui_set_root_recursive(node->children[1], new_root);
}

static inline bool naui_can_dock_center(Naui_PanelNode *node)
{
    return !naui__panel_manager_state.dragging_node->children[0];
}

Naui_PanelID naui_panel_dock(Naui_PanelID target_id, Naui_PanelID guest_id, Naui_DockDirection direction, float split_ratio)
{
    Naui_PanelNode *target = (Naui_PanelNode*)target_id;
    Naui_PanelNode *guest  = (Naui_PanelNode*)guest_id;

    bool target_is_viewport = (target == naui__panel_manager_state.main_viewport);

    if (direction == NAUI_DOCK_DIRECTION_CENTER)
    {
        naui_list_remove(naui__panel_manager_state.root_nodes, guest->root_index);
        naui_reset_root_indexes(guest->root_index);

        Naui_PanelNode *group;

        if (target->parent && target->parent->tabs)
        {
            group = target->parent;
        }
        else if (!target->tabs)
        {
            group = naui_alloc_panel_node();
            group->position   = target->position;
            group->size       = target->size;
            group->min_size   = target->min_size;
            group->root       = target->root;
            group->root_index = target->root_index;
            group->parent     = target->parent;
            group->visual.scale = target->root->visual.scale;

            if (target->parent)
            {
                int slot = target->parent->children[0] == target ? 0 : 1;
                target->parent->children[slot] = group;
            }
            else if (target == naui__panel_manager_state.main_viewport)
            {
                naui__panel_manager_state.main_viewport = group;
                group->root = group;
            }
            else
            {
                naui__panel_manager_state.root_nodes[target->root_index] = group;
                group->root = group;
            }

            target->parent = group;
            target->state &= ~NAUI_PANEL_STATE_OCCLUDED;
            target->state &= ~NAUI_PANEL_STATE_CLOSE_HOVERED;
            naui_list_push(group->tabs, target);
        }
        else
        {
            group = target;
        }


        int32_t first_new = (int32_t)naui_list_len(group->tabs);
        int32_t guest_active = guest->tabs ? guest->active_tab : 0;

        if (guest->tabs)
        {
            for (int32_t i = 0; i < naui_list_len(guest->tabs); i++)
            {
                Naui_PanelNode *guest_tab = guest->tabs[i];
                guest_tab->parent = group;
                guest_tab->root = group->root;
                guest_tab->state &= ~NAUI_PANEL_STATE_OCCLUDED;
                guest_tab->state &= ~NAUI_PANEL_STATE_CLOSE_HOVERED;
                naui_list_push(group->tabs, guest_tab);
            }
            naui_list_free(guest->tabs);
            naui_free_panel_node(guest);
        }
        else
        {
            guest->parent = group;
            guest->root = group->root;
            guest->state &= ~NAUI_PANEL_STATE_OCCLUDED;
            guest->state &= ~NAUI_PANEL_STATE_CLOSE_HOVERED;
            naui_list_push(group->tabs, guest);
        }

        group->active_tab = first_new + guest_active;

        return (Naui_PanelID)group;
    }

    naui_list_remove(naui__panel_manager_state.root_nodes, guest->root_index);
    naui_reset_root_indexes(guest->root_index);

    Naui_PanelNode *dock_node = naui_alloc_panel_node();
    dock_node->visual.scale = target->root->visual.scale;

    if (target_is_viewport)
    {
        naui__panel_manager_state.main_viewport = dock_node;
        dock_node->root = dock_node;
    }
    else if (target->parent)
    {
        dock_node->parent = target->parent;
        target->parent->children[target->parent->children[0] == target ? 0 : 1] = dock_node;
        dock_node->root = target->root;
    }
    else
    {
        dock_node->root_index = target->root_index;
        naui__panel_manager_state.root_nodes[target->root_index] = dock_node;
        dock_node->root = dock_node;
    }

    target->parent = dock_node;

    if (direction == NAUI_DOCK_DIRECTION_RIGHT || direction == NAUI_DOCK_DIRECTION_BOTTOM)
    {
        dock_node->children[0] = target;
        dock_node->children[1] = guest;
    }
    else
    {
        dock_node->children[0] = guest;
        dock_node->children[1] = target;
    }

    dock_node->split_ratio = split_ratio;
    dock_node->split_axis =
        (direction == NAUI_DOCK_DIRECTION_LEFT || direction == NAUI_DOCK_DIRECTION_RIGHT) ?
        NAUI_SPLIT_AXIS_HORIZONTAL : NAUI_SPLIT_AXIS_VERTICAL;

    naui_set_root_recursive(target, dock_node->root);
    naui_set_root_recursive(guest, dock_node->root);

    guest->parent = dock_node;

    dock_node->size = target->size;
    dock_node->position = target->position;

    return (Naui_PanelID)dock_node;
}

static void naui_panel_undock_immediate(Naui_PanelNodeWrapper *wrapper)
{
    Naui_PanelNode *node = wrapper->node;

    if (node == naui__panel_manager_state.main_viewport)
    {
        naui__panel_manager_state.main_viewport = NULL;

        node->parent = NULL;
        node->root = node;
        node->root_index = (uint32_t)naui_list_len(naui__panel_manager_state.root_nodes);
        naui_list_push(naui__panel_manager_state.root_nodes, node);
        return;
    }

    Naui_PanelNode *dock_node = node->parent;

    if (!dock_node)
        return;

    if (dock_node->tabs)
    {
        Naui_PanelNode *group = dock_node;
        int32_t count = naui_list_len(group->tabs);
        int32_t found = -1;

        for (int32_t i = 0; i < count; i++)
        {
            if (group->tabs[i] == node)
            {
                found = i;
                break;
            }
        }

        if (found < 0)
            return;

        naui_list_remove(group->tabs, found);
        count--;

        if (group->active_tab >= count)
            group->active_tab = count - 1;
        else if (found < group->active_tab)
            group->active_tab--;

        if (count == 1)
        {
            Naui_PanelNode *remaining = group->tabs[0];

            naui_list_free(group->tabs);
            remaining->tabs = NULL;
            remaining->active_tab = 0;
            remaining->parent = group->parent;
            remaining->root = group->root;
            remaining->position = group->position;
            remaining->size = group->size;

            if (group->parent)
            {
                int slot = group->parent->children[0] == group ? 0 : 1;
                group->parent->children[slot] = remaining;
            }
            else if (group == naui__panel_manager_state.main_viewport)
            {
                naui__panel_manager_state.main_viewport = remaining;
                naui_set_root_recursive(remaining, remaining);
            }
            else
            {
                remaining->root_index = group->root_index;
                naui__panel_manager_state.root_nodes[group->root_index] = remaining;
                naui_set_root_recursive(remaining, remaining);
            }

            naui_free_panel_node(group);
        }

        node->parent = NULL;
        node->root = node;
        node->root_index = (uint32_t)naui_list_len(naui__panel_manager_state.root_nodes);
        naui_list_push(naui__panel_manager_state.root_nodes, node);
        return;
    }

    Naui_PanelNode *sibling = dock_node->children[dock_node->children[0] == node ? 1 : 0];
    sibling->position = node->root->position;
    sibling->size = node->root->size;

    if (dock_node->parent)
    {
        int slot = dock_node->parent->children[0] == dock_node ? 0 : 1;
        dock_node->parent->children[slot] = sibling;
        sibling->parent = dock_node->parent;
    }
    else if (dock_node == naui__panel_manager_state.main_viewport)
    {
        naui__panel_manager_state.main_viewport = sibling;
        sibling->parent = NULL;
        sibling->root = sibling;
        naui_set_root_recursive(sibling, sibling);
    }
    else
    {
        sibling->root_index = dock_node->root_index;
        naui__panel_manager_state.root_nodes[dock_node->root_index] = sibling;
        sibling->parent = NULL;
        naui_set_root_recursive(sibling, sibling);
    }

    naui_free_panel_node(dock_node);

    node->parent = NULL;
    node->root = node;
    node->root_index = (uint32_t)naui_list_len(naui__panel_manager_state.root_nodes);
    naui_list_push(naui__panel_manager_state.root_nodes, node);
}

void naui_panel_undock(Naui_PanelID id)
{
    Naui_PanelNodeWrapper node_wrapper = { (Naui_PanelNode*)id };
    naui_defer((Naui_DeferredEvent)naui_panel_undock_immediate, &node_wrapper, sizeof(Naui_PanelNodeWrapper));
}

static void naui_panel_detach_immediate(Naui_PanelNodeWrapper *wrapper)
{
    Naui_PanelNode *node = wrapper->node;
    naui_panel_undock_immediate(wrapper);

    Naui_PanelNode *prev = naui__panel_manager_state.current_panel;
    naui__panel_manager_state.current_panel = node;
    if (node->type.on_detach)
        node->type.on_detach();
    naui__panel_manager_state.current_panel = prev;

    if (node->user_data)
        free(node->user_data);

    naui_list_remove(naui__panel_manager_state.root_nodes, node->root_index);
    naui_reset_root_indexes(node->root_index);

    if (naui__panel_manager_state.focused_panel == node)
        naui__panel_manager_state.focused_panel = NULL;
    naui_free_panel_node(node);
}

void naui_panel_detach(Naui_PanelID panel_id)
{
    Naui_PanelNodeWrapper node_wrapper = { (Naui_PanelNode*)panel_id };
    naui_defer((Naui_DeferredEvent)naui_panel_detach_immediate, &node_wrapper, sizeof(Naui_PanelNodeWrapper));
}

static bool naui_range_occludes_point(float mx, float my, uint32_t from, Naui_PanelNode *skip)
{
    for (uint32_t i = from; i < naui_list_len(naui__panel_manager_state.root_nodes); i++)
    {
        Naui_PanelNode *other = naui__panel_manager_state.root_nodes[i];
        if (other->state & NAUI_PANEL_STATE_CLOSED)
            continue;
        if (skip && (other == skip || other == skip->root))
            continue;
        Leaf_BoundingBox b = leaf_get_bounding_box(leaf_id_indexed(NAUI_ROOT_PANEL_ID, (Naui_PanelID)other));
        if (mx >= b.x && mx <= b.x + b.width && my >= b.y && my <= b.y + b.height)
            return true;
    }
    return false;
}

static bool naui_point_occluded_by_higher_panel(Naui_PanelNode *node)
{
    Naui_PanelNode *root = node->root;
    uint32_t from = (root == naui__panel_manager_state.main_viewport) ? 0 : root->root_index + 1;
    return naui_range_occludes_point((float)naui_mouse_x(), (float)naui_mouse_y(), from, naui__panel_manager_state.dragging_node);
}

static bool naui_point_occluded_above(float mx, float my, Naui_PanelNode *root)
{
    uint32_t from = (root == naui__panel_manager_state.main_viewport) ? 0 : root->root_index + 1;
    return naui_range_occludes_point(mx, my, from, NULL);
}

bool naui_panel_is_hovered(Naui_PanelID panel_id)
{
    return !(((Naui_PanelNode*)panel_id)->state & NAUI_PANEL_STATE_OCCLUDED);
}

bool naui_panel_is_any_hovered(void)
{
    return naui__panel_manager_state.any_panel_hovered;
}

Naui_PanelID naui_panel_focused(void)
{
    return (Naui_PanelID)naui__panel_manager_state.focused_panel;
}

static Naui_PanelNode *naui_panel_horizontal_split(Naui_PanelID panel_id, bool *is_second)
{
    Naui_PanelNode *child = (Naui_PanelNode*)panel_id;
    for (Naui_PanelNode *node = child ? child->parent : NULL; node; child = node, node = node->parent)
    {
        if (!node->children[0] || node->split_axis == NAUI_SPLIT_AXIS_VERTICAL)
            continue;

        *is_second = node->children[1] == child;
        return node;
    }
    return NULL;
}

float naui_panel_fit_split_width(Naui_PanelID panel_id, float width, float total_width, float max_fraction)
{
    bool is_second = false;
    Naui_PanelNode *node = naui_panel_horizontal_split(panel_id, &is_second);
    if (!node || total_width <= 0.0f)
        return -1.0f;

    const float fraction = NAUI_CLAMP(width / total_width, 0.05f, max_fraction);
    node->split_ratio = is_second ? 1.0f - fraction : fraction;
    return node->split_ratio;
}

float naui_panel_split_ratio(Naui_PanelID panel_id)
{
    bool is_second = false;
    const Naui_PanelNode *node = naui_panel_horizontal_split(panel_id, &is_second);
    return node ? node->split_ratio : -1.0f;
}

bool naui_panel_layout_pending(void)
{
    return naui__panel_manager_state.has_pending_layout;
}

void naui_panel_focus(Naui_PanelID panel_id)
{
    Naui_PanelNode *node = (Naui_PanelNode*)panel_id;
    if (!node || (node->state & NAUI_PANEL_STATE_CLOSED))
        return;
    naui__panel_manager_state.focused_panel = node;
}

Naui_PanelID naui_panel_current(void)
{
    return (Naui_PanelID)naui__panel_manager_state.current_panel;
}

void *naui_panel_current_data(void)
{
    return naui__panel_manager_state.current_panel->user_data;
}

static Naui_PanelNode *naui_panel_find_of_type_recursive(Naui_PanelNode *node, const char *type_name)
{
    if (!node)
        return NULL;

    if (node->children[0])
    {
        Naui_PanelNode *found = naui_panel_find_of_type_recursive(node->children[0], type_name);
        if (found)
            return found;
        return naui_panel_find_of_type_recursive(node->children[1], type_name);
    }

    if (node->tabs)
    {
        for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
        {
            Naui_PanelNode *tab = node->tabs[i];
            if (tab->type.type_name && !strcmp(tab->type.type_name, type_name))
                return tab;
        }
        return NULL;
    }

    if (node->type.type_name && !strcmp(node->type.type_name, type_name))
        return node;

    return NULL;
}

Naui_PanelID naui_panel_find_of_type(const char *type_name)
{
    if (naui__panel_manager_state.main_viewport)
    {
        Naui_PanelNode *found = naui_panel_find_of_type_recursive(naui__panel_manager_state.main_viewport, type_name);
        if (found)
            return (Naui_PanelID)found;
    }

    for (int32_t i = 0; i < (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i++)
    {
        Naui_PanelNode *found = naui_panel_find_of_type_recursive(naui__panel_manager_state.root_nodes[i], type_name);
        if (found)
            return (Naui_PanelID)found;
    }

    return 0;
}

static inline bool naui_can_show_dock_guides(Naui_PanelNode *node)
{
    return
        !(node->flags & NAUI_PANEL_FLAG_NO_DOCK_FROM_OTHER) &&
        naui__panel_manager_state.dragging_node &&
        naui__panel_manager_state.dragging_node != node &&
        node->root != naui__panel_manager_state.dragging_node->root &&
        !(naui__panel_manager_state.dragging_node->flags & NAUI_PANEL_FLAG_NO_DOCK_TO_OTHER);
}

static inline void naui_render_dock_guide_slot(const char *label, Naui_PanelNode *node, Leaf_BoundingBox bb, Naui_DockDirection direciton, bool horizontal, bool occluded)
{
    Leaf_ID id = occluded ? (Leaf_ID){0}: leaf_id_indexed(label, (Naui_PanelID)node);
    bool hovered = occluded ? false : leaf_hovered(id);
    leaf({
        .id = id,
        .size = horizontal ?
            (Leaf_Size){LEAF_SIZE_GROW, LEAF_SIZE_DERIVED} :
            (Leaf_Size){LEAF_SIZE_DERIVED, LEAF_SIZE_GROW},
        .color = hovered ?
            naui__panel_manager_state.colors.dock_guide_hovered :
            naui__panel_manager_state.colors.dock_guide,
        .rounding = {
            .value = NAUI_DPI(8),
            .corners = LEAF_CORNER_ALL
        },
        .border = {
            .width = 1.0f,
            .sides = LEAF_SIDE_ALL,
            .color = naui__panel_manager_state.colors.dock_guide_outline
        },
        .aspect_ratio = 1.0f
    });

    if (!hovered)
        return;

    switch (direciton)
    {
        case NAUI_DOCK_DIRECTION_TOP:       bb.height *= 0.5f; break;
        case NAUI_DOCK_DIRECTION_BOTTOM:    bb.height *= 0.5f; bb.y += bb.height; break;
        case NAUI_DOCK_DIRECTION_LEFT:      bb.width  *= 0.5f; break;
        case NAUI_DOCK_DIRECTION_RIGHT:     bb.width  *= 0.5f; bb.x  += bb.width; break;
    }

    naui__panel_manager_state.dock_guide_area = bb;
}

static void naui_render_dock_guides(Naui_PanelNode *node)
{
    const bool occluded = naui_point_occluded_by_higher_panel(node);
    const Leaf_BoundingBox box = leaf_get_bounding_box(leaf_id_indexed(NAUI_CHILD_PANEL_ID, (Naui_PanelID)node));

    const float scale = 0.5f;

    const Leaf_Size size = box.width > box.height ?
        (Leaf_Size){LEAF_SIZE_DERIVED, LEAF_SIZE_PERCENT(scale)} :
        (Leaf_Size){LEAF_SIZE_PERCENT(scale), LEAF_SIZE_DERIVED};

    leaf({
        .positioning = LEAF_POSITIONING_FLOATING_TO_PARENT,
        .size = size,
        .child_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
        .floating = {
            .parent_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
            .self_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER}
        },
        .aspect_ratio = 1.0f,
        .child_gap = 8.0f
    })
    {
        naui_render_dock_guide_slot(NAUI_DOCK_GUIDE_TOP_ID, node, box, NAUI_DOCK_DIRECTION_TOP, false, occluded);
        if (naui_can_dock_center(naui__panel_manager_state.dragging_node))
            naui_render_dock_guide_slot(NAUI_DOCK_GUIDE_CENTER_ID, node, box, NAUI_DOCK_DIRECTION_CENTER, false, occluded);
        else leaf({.size = {LEAF_SIZE_DERIVED, LEAF_SIZE_GROW}, .aspect_ratio = 1.0f});
        naui_render_dock_guide_slot(NAUI_DOCK_GUIDE_BOTTOM_ID, node, box, NAUI_DOCK_DIRECTION_BOTTOM, false, occluded);
    }

    leaf({
        .positioning = LEAF_POSITIONING_FLOATING_TO_PARENT,
        .direction = LEAF_DIRECTION_HORIZONTAL,
        .size = size,
        .child_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
        .floating = {
            .parent_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
            .self_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER}
        },
        .aspect_ratio = 1.0f,
        .child_gap = 8.0f
    })
    {
        naui_render_dock_guide_slot(NAUI_DOCK_GUIDE_LEFT_ID, node, box, NAUI_DOCK_DIRECTION_LEFT, true, occluded);
        leaf({.size = {LEAF_SIZE_GROW, LEAF_SIZE_DERIVED}, .aspect_ratio = 1.0f});
        naui_render_dock_guide_slot(NAUI_DOCK_GUIDE_RIGHT_ID, node, box, NAUI_DOCK_DIRECTION_RIGHT, true, occluded);
    }
}

static void naui_render_close_button(Naui_PanelNode *node, Naui_PanelNode *occlusion_node, float size)
{
    Leaf_ID id = leaf_id_indexed(NAUI_CLOSE_BUTTON_ID, (Naui_PanelID)node);

    bool hovered = (node->state & NAUI_PANEL_STATE_OCCLUDED) ? false : leaf_hovered(id);
    naui_panel_node_set_state(node, NAUI_PANEL_STATE_CLOSE_HOVERED, hovered);

    if (hovered && naui_mouse_clicked(NAUI_MOUSE_LEFT) && naui_panel_is_hovered((Naui_PanelID)occlusion_node))
    {
        naui_panel_close((Naui_PanelID)node);
        naui__panel_manager_state.dragging_node = NULL;
    }

    leaf({
        .id = id,
        .size = {LEAF_SIZE_FIXED(size), LEAF_SIZE_FIXED(size)},
        .padding = LEAF_PADDING_AXES(3.0f, 3.0f),
        .child_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
        .color = hovered ?
            naui__panel_manager_state.colors.panel_close_hovered_bg :
            LEAF_COLOR_TRANSPARENT,
        .rounding = LEAF_ROUNDING_FIXED(NAUI_DPI(8), LEAF_CORNER_ALL)
    })
    {
        Naui_Image *icon = naui_asset_image(NAUI_CLOSE_ICON_TAG);
        leaf({
            .size = {LEAF_SIZE_DERIVED, LEAF_SIZE_PERCENT(0.8f)},
            .color = naui__panel_manager_state.colors.panel_titlebar_text,
            .image = icon,
            .aspect_ratio = 1.0f
        });
    }
}

static inline void naui_render_basic_panel_titlebar(Naui_PanelNode *node)
{
    const int32_t font_size = NAUI_DPI(NAUI_PANEL_FONT_SIZE);
    const Leaf_Color text_color = naui__panel_manager_state.colors.panel_titlebar_text;
    const Naui_Vec2 padding = naui_vec2_scale(NAUI_PANEL_TITLEBAR_PADDING, naui_app_dpi_scale());

    leaf({
        .size = {LEAF_SIZE_FULL, LEAF_SIZE_FIXED(font_size)},
        .child_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
        .padding = LEAF_PADDING_AXES(padding.x, padding.y)
    })
    {
        leaf({
            .positioning = LEAF_POSITIONING_FLOATING_TO_PARENT,
            .child_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
            .floating = {
                .parent_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
                .self_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER}
            }
        })
        leaf_text(node->title, {
            .font_size = font_size,
            .color = text_color,
            .alignment = LEAF_TEXT_ALIGN_CENTER
        });

        leaf({
            .positioning = LEAF_POSITIONING_FLOATING_TO_PARENT,
            .floating = {
                .parent_alignment = {LEAF_ALIGN_X_RIGHT, LEAF_ALIGN_Y_CENTER},
                .self_alignment = {LEAF_ALIGN_X_RIGHT, LEAF_ALIGN_Y_CENTER}
            },
            .padding = LEAF_PADDING_AXES(padding.x * 0.5f, padding.y)
        })

        if (!(node->flags & NAUI_PANEL_FLAG_NO_CLOSE))
            naui_render_close_button(node, node, font_size);
    }
}

static inline void naui_render_docked_panel_tab(Naui_PanelNode *node, Naui_PanelNode *group, bool is_active, Leaf_ID id)
{
    const int32_t font_size = NAUI_DPI(NAUI_PANEL_FONT_SIZE);
    const Naui_Vec2 padding = naui_vec2_scale(NAUI_PANEL_TITLEBAR_PADDING, naui_app_dpi_scale());

    const bool hovered = !(group->state & NAUI_PANEL_STATE_OCCLUDED) && leaf_hovered(id);
    const Leaf_Color text_color = is_active || hovered
        ? naui__panel_manager_state.colors.panel_titlebar_text
        : naui__panel_manager_state.colors.panel_tab_inactive_text;

    leaf({
        .id = id,
        .direction = LEAF_DIRECTION_HORIZONTAL,
        .size = {LEAF_SIZE_FIT, LEAF_SIZE_FIXED(font_size)},
        .padding = (Leaf_Padding){ 0.0f, padding.x, padding.y, padding.y },
        .child_alignment = {LEAF_ALIGN_X_LEFT, LEAF_ALIGN_Y_CENTER},
        .child_gap = NAUI_DPI(2)
    })
    {
        if (is_active)
        {
            leaf({
                .positioning = LEAF_POSITIONING_FLOATING_TO_PARENT,
                .size = {LEAF_SIZE_PERCENT(1.0f), LEAF_SIZE_FIXED(NAUI_DPI(2))},
                .color = naui__panel_manager_state.colors.panel_tab_accent,
                .floating = {
                    .parent_alignment = {LEAF_ALIGN_X_LEFT, LEAF_ALIGN_Y_BOTTOM},
                    .self_alignment = {LEAF_ALIGN_X_LEFT, LEAF_ALIGN_Y_BOTTOM}
                }
            });
        }

        leaf({ .size = {LEAF_SIZE_FIXED(padding.x - NAUI_DPI(2)), LEAF_SIZE_FIXED(0.0f)} });
        leaf_text(node->title, { .font_size = font_size, .color = text_color });
        if (!(node->flags & NAUI_PANEL_FLAG_NO_CLOSE) && !(group->state & NAUI_PANEL_STATE_OCCLUDED) && leaf_hovered(id))
            naui_render_close_button(node, group, font_size);
        else
        {
            leaf({
                .size = {LEAF_SIZE_FIXED(font_size), LEAF_SIZE_FIXED(font_size)},
                .padding = LEAF_PADDING_AXES(3.0f, 3.0f)
            });
            node->state &= ~NAUI_PANEL_STATE_CLOSE_HOVERED;
        }
    }
}

static inline void naui_render_docked_panel_titlebar(Naui_PanelNode *node)
{
    leaf({
        .size = {LEAF_SIZE_FULL, LEAF_SIZE_FIT},
        .child_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
    })
    {
        leaf({
            .direction = LEAF_DIRECTION_HORIZONTAL,
            .size = {LEAF_SIZE_FULL, LEAF_SIZE_FIT},
            .child_alignment = {LEAF_ALIGN_X_LEFT, LEAF_ALIGN_Y_CENTER}
        })
        {
            if (node->tabs)
            {
                for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
                {
                    Naui_PanelNode *tab = node->tabs[i];
                    naui_render_docked_panel_tab(tab, node, i == node->active_tab, leaf_id_indexed(NAUI_PANEL_TAB_ID, (uintptr_t)tab));
                }
            }
            else naui_render_docked_panel_tab(node, node, true, leaf_id_indexed(NAUI_PANEL_TAB_ID, (uintptr_t)node));
        }
    }
}

static inline float naui_floating_panel_rounding(const Naui_PanelNode *node)
{
    if (node->root == naui__panel_manager_state.main_viewport)
        return 0.0f;

    return NAUI_DPI(NAUI_PANEL_ROUNDING);
}

static inline void naui_render_panel_titlebar(Naui_PanelNode *node)
{
    const Leaf_Color bg_color = naui__panel_manager_state.colors.panel_titlebar_bg;

    leaf({
        .id = leaf_id_indexed(NAUI_PANEL_TITLEBAR_ID, (Naui_PanelID)node),
        .size = {LEAF_SIZE_FULL, LEAF_SIZE_FIT},
        .color = bg_color,
        .rounding = { naui_floating_panel_rounding(node), LEAF_CORNER_TL | LEAF_CORNER_TR }
    })
    {
        if (node->parent || node->root == naui__panel_manager_state.main_viewport || node->tabs)
            naui_render_docked_panel_titlebar(node);
        else naui_render_basic_panel_titlebar(node);
    }
}

static inline void naui_render_panel_body(Naui_PanelNode *node)
{
    Naui_PanelNode *tab = node->tabs ? node->tabs[node->active_tab] : node;
    const Leaf_BoundingBox body = leaf_get_bounding_box(leaf_id_indexed(NAUI_PANEL_BODY_ID, (Naui_PanelID)tab));
    const Leaf_BoundingBox container = leaf_get_bounding_box(leaf_id_indexed(NAUI_CHILD_PANEL_ID, (Naui_PanelID)node));
    const float x0 = fmaxf(body.x, container.x);
    const float y0 = fmaxf(body.y, container.y);
    const float x1 = fminf(body.x + body.width, container.x + container.width);
    const float y1 = fminf(body.y + body.height, container.y + container.height);
    tab->body_bounds = (Leaf_BoundingBox){ x0, y0, fmaxf(x1 - x0, 0.0f), fmaxf(y1 - y0, 0.0f) };

    leaf({
        .id = leaf_id_indexed(NAUI_PANEL_BODY_ID, (Naui_PanelID)tab),
        .size = {LEAF_SIZE_FULL, LEAF_SIZE_GROW},
        .color = naui__panel_manager_state.colors.panel_body_bg,
        .rounding = { naui_floating_panel_rounding(node), LEAF_CORNER_BL | LEAF_CORNER_BR },
        .clip_children = true
    })
    {
        naui__panel_manager_state.current_panel = tab;
        if (tab->type.on_update)
            tab->type.on_update();
        if (naui_can_show_dock_guides(node))
            naui_render_dock_guides(node);
    }
}

static void naui_render_next_panel_child(Naui_PanelNode *node)
{
    if (node->children[0])
    {
        Leaf_Color border_color = naui__panel_manager_state.colors.panel_border;
        float border_width = NAUI_PANEL_BORDER_WIDTH;

        leaf({
            .direction = (Leaf_LayoutDirection)node->split_axis,
            .size = {LEAF_SIZE_FULL, LEAF_SIZE_FULL}
        })
        {
            leaf({
                .size = node->split_axis == NAUI_SPLIT_AXIS_VERTICAL ?
                (Leaf_Size){LEAF_SIZE_FULL, LEAF_SIZE_PERCENT(node->split_ratio)} :
                (Leaf_Size){LEAF_SIZE_PERCENT(node->split_ratio), LEAF_SIZE_FULL}
            })
            naui_render_next_panel_child(node->children[0]);

            leaf({
                .id = leaf_id_indexed(NAUI_SPLIT_HANDLE_ID, (Naui_PanelID)node),
                .size = node->split_axis == NAUI_SPLIT_AXIS_VERTICAL ?
                (Leaf_Size){LEAF_SIZE_FULL, LEAF_SIZE_GROW} :
                (Leaf_Size){LEAF_SIZE_GROW, LEAF_SIZE_FULL},
                .border = {
                    .width = border_width,
                    .sides = node->split_axis == NAUI_SPLIT_AXIS_VERTICAL ? LEAF_SIDE_TOP : LEAF_SIDE_LEFT,
                    .color = border_color
                }
            })
            naui_render_next_panel_child(node->children[1]);
        }
        return;
    }

    leaf({
        .id = leaf_id_indexed(NAUI_CHILD_PANEL_ID, (Naui_PanelID)node),
        .size = {LEAF_SIZE_FULL, LEAF_SIZE_FULL}
    })
    {
        if (!(node->flags & NAUI_PANEL_FLAG_NO_TITLE) || node->parent)
            naui_render_panel_titlebar(node);
        naui_render_panel_body(node);
    }
}

static void naui_render_panel(Naui_PanelNode *node)
{
    const float scale = (node->state & NAUI_PANEL_STATE_CLOSED) ?
        1.0f - naui_ease_out_quint(1.0f - node->visual.scale) :
        naui_ease_out_quint(node->visual.scale);
    const int32_t size_px = NAUI_DPI(12 - 12 * scale);

    const Naui_Vec2 scaled_size = {
        node->size.x - size_px,
        node->size.y - size_px
    };

    const Naui_Vec2 scaled_pos = {
        node->position.x + (node->size.x - scaled_size.x) * 0.5f,
        node->position.y + (node->size.y - scaled_size.y) * 0.5f
    };

    leaf({
        .transparency = 1.0f - scale,
        .id = leaf_id_indexed(NAUI_ROOT_PANEL_ID, (Naui_PanelID)node),
        .positioning = LEAF_POSITIONING_FLOATING_TO_ROOT,
        .size = {LEAF_SIZE_FIXED(scaled_size.x), LEAF_SIZE_FIXED(scaled_size.y)},
        .floating.offset = {scaled_pos.x, scaled_pos.y},
        .border = {
            .width = NAUI_PANEL_BORDER_WIDTH,
            .sides = LEAF_SIDE_ALL,
            .color = naui__panel_manager_state.colors.panel_border
        },
        .shadow = {
            .blur_radius = 32.0f,
            .color = naui__panel_manager_state.colors.panel_shadow
        },
        .rounding = {
            NAUI_DPI(NAUI_PANEL_ROUNDING),
            LEAF_CORNER_ALL
        },
        .color = naui__panel_manager_state.colors.panel_border,
        .clip_children = true
    })
    {
        naui_render_next_panel_child(node);
    }
}

static void naui_render_main_viewport(void)
{
    Naui_PanelNode *node = naui__panel_manager_state.main_viewport;
    Leaf_ID id = leaf_id(NAUI_MAIN_VIEWPORT_ID);
    leaf({
        .id = id,
        .size = {LEAF_SIZE_GROW, LEAF_SIZE_GROW},
        .padding = { .top = node ? (int32_t)NAUI_PANEL_BORDER_WIDTH : 0 },
        .color = node ?
            naui__panel_manager_state.colors.panel_border :
            naui__panel_manager_state.colors.viewport_bg
    })
    {
        if (node)
            naui_render_next_panel_child(node);
        else
        {
            if (naui__panel_manager_state.dragging_node && !(naui__panel_manager_state.dragging_node->flags & NAUI_PANEL_FLAG_NO_DOCK_TO_OTHER))
            leaf({
                .positioning = LEAF_POSITIONING_FLOATING_TO_PARENT,
                .size = {LEAF_SIZE_DERIVED, LEAF_SIZE_FIXED(128.0f)},
                .floating = {
                    .parent_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER},
                    .self_alignment = {LEAF_ALIGN_X_CENTER, LEAF_ALIGN_Y_CENTER}
                },
                .aspect_ratio = 1.0f
            })
            {
                naui_render_dock_guide_slot(NAUI_DOCK_GUIDE_VIEWPORT_ID, NULL,
                    leaf_get_bounding_box(id), NAUI_DOCK_DIRECTION_CENTER, false,
                    naui_range_occludes_point((float)naui_mouse_x(), (float)naui_mouse_y(), 0, naui__panel_manager_state.dragging_node));
            }
        }
    }
}

static void naui_render_dock_guide_area(void)
{
    if (naui__panel_manager_state.dock_guide_area.width <= 0 || naui__panel_manager_state.dock_guide_area.height <= 0)
        return;
    leaf({
        .positioning = LEAF_POSITIONING_FLOATING_TO_ROOT,
        .size = {LEAF_SIZE_FIXED(naui__panel_manager_state.dock_guide_area.width), LEAF_SIZE_FIXED(naui__panel_manager_state.dock_guide_area.height)},
        .floating.offset = {naui__panel_manager_state.dock_guide_area.x, naui__panel_manager_state.dock_guide_area.y},
        .color = naui__panel_manager_state.colors.dock_guide_hovered
    });
}

static bool naui_subtree_has_close_hovered(Naui_PanelNode *node)
{
    if (!node) return false;
    if (!node->children[0])
        return node->state & NAUI_PANEL_STATE_CLOSE_HOVERED;
    return naui_subtree_has_close_hovered(node->children[0]) ||
           naui_subtree_has_close_hovered(node->children[1]);
}

static Naui_PanelNode *naui_find_hovered_tab(Naui_PanelNode *node, Naui_PanelNode *active_tab, Leaf_ID *out_id)
{
    if (node->flags & NAUI_PANEL_FLAG_NO_UNDOCK)
        return NULL;

    if (node->tabs)
    {
        for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
        {
            Leaf_ID id = leaf_id_indexed(NAUI_PANEL_TAB_ID, (uintptr_t)node->tabs[i]);
            if (naui_internal_panel_child_hovered(id))
            {
                if (out_id) *out_id = id;
                return node->tabs[i];
            }
        }
        return NULL;
    }

    Leaf_ID id = leaf_id_indexed(NAUI_PANEL_TAB_ID, (uintptr_t)active_tab);
    if (naui_internal_panel_child_hovered(id))
    {
        if (out_id) *out_id = id;
        return active_tab;
    }
    return NULL;
}


static inline bool naui_try_begin_panel_move(Naui_PanelNode *node, Naui_Vec2 *drag_offset)
{
    Naui_PanelNode *root = node->root;

    if (naui__panel_manager_state.dragging_node || node == naui__panel_manager_state.main_viewport)
    {
        if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_ROOT_PANEL_ID, (Naui_PanelID)root)))
            naui_panel_bring_to_front(root);
        return false;
    }

    if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_PANEL_TITLEBAR_ID, (Naui_PanelID)node)))
    {
        naui__panel_manager_state.dragging_node = root;
        drag_offset->x = naui_mouse_x() - root->position.x;
        drag_offset->y = naui_mouse_y() - root->position.y;
        naui_panel_bring_to_front(root);
        return true;
    }

    if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_ROOT_PANEL_ID, (Naui_PanelID)root)))
        naui_panel_bring_to_front(root);

    return false;
}

static inline void naui_handle_panel_click(Naui_PanelNode *node, Naui_PanelNode *active_tab, Naui_Vec2 *drag_offset, Naui_PanelNode **pending_undock_node)
{
    Naui_PanelNode *root = node->root;

    if (node->state & NAUI_PANEL_STATE_OCCLUDED)
        return;
    if (!naui_mouse_pressed(NAUI_MOUSE_LEFT))
        return;
    if (naui__panel_manager_state.dragging_node && naui__panel_manager_state.dragging_node->root != root)
        return;
    if (naui_subtree_has_close_hovered(root))
        return;

    Naui_PanelNode *hovered_tab = naui_find_hovered_tab(node, active_tab, NULL);
    if (hovered_tab)
    {
        *pending_undock_node = hovered_tab;
        return;
    }

    if (!naui__panel_manager_state.dragging_node && node != naui__panel_manager_state.main_viewport)
        naui_try_begin_panel_move(node, drag_offset);
}

static inline void naui_apply_pending_undock(Naui_PanelNode *node, Naui_PanelNode *active_tab, Naui_Vec2 *drag_offset, Naui_PanelNode **pending_undock_node)
{
    if (*pending_undock_node != active_tab)
        return;

    if (naui_mouse_released(NAUI_MOUSE_LEFT))
    {
        *pending_undock_node = NULL;
        return;
    }

    if (!naui_mouse_dragging(NAUI_MOUSE_LEFT))
        return;

    naui_panel_undock((Naui_PanelID)active_tab);

    Leaf_BoundingBox box = leaf_get_bounding_box(leaf_id_indexed(NAUI_CHILD_PANEL_ID, (Naui_PanelID)node));
    box.width  = fmaxf(box.width,  active_tab->min_size.x);
    box.height = fmaxf(box.height, active_tab->min_size.y);

    active_tab->position = (Naui_Vec2){ box.x, box.y };
    active_tab->size = (node == naui__panel_manager_state.main_viewport)
        ? (Naui_Vec2){ box.width * 0.5f, box.height * 0.5f }
        : (Naui_Vec2){ box.width, box.height };

    naui__panel_manager_state.dragging_node = active_tab;
    drag_offset->x = naui_mouse_x() - active_tab->position.x;
    drag_offset->y = naui_mouse_y() - active_tab->position.y;
    naui_panel_bring_to_front(active_tab);

    *pending_undock_node = NULL;
}

static inline void naui_apply_panel_move(Naui_PanelNode *root, Naui_Vec2 drag_offset)
{
    if (root == naui__panel_manager_state.main_viewport || root->flags & NAUI_PANEL_FLAG_NO_MOVE)
        return;
    if (naui__panel_manager_state.dragging_node != root)
        return;

    root->position.x = naui_mouse_x() - drag_offset.x;
    root->position.y = naui_mouse_y() - drag_offset.y;
}

static void naui_update_panel_dragging(Naui_PanelNode *node)
{
    static Naui_Vec2 drag_offset;
    static Naui_PanelNode *pending_undock_node;

    if (naui__panel_manager_state.resizing_node || naui__panel_manager_state.split_resizing_node)
        return;

    Naui_PanelNode *root = node->root;
    Naui_PanelNode *active_tab = node->tabs ? node->tabs[node->active_tab] : node;

    naui_handle_panel_click(node, active_tab, &drag_offset, &pending_undock_node);
    naui_apply_pending_undock(node, active_tab, &drag_offset, &pending_undock_node);
    naui_apply_panel_move(root, drag_offset);
}

static inline Naui_Cursor naui_resize_cursor(int8_t ex, int8_t ey)
{
    if (ex && ey) return (ex == ey) ? NAUI_CURSOR_RESIZE_NWSE : NAUI_CURSOR_RESIZE_NESW;
    return ex ? NAUI_CURSOR_RESIZE_EW : NAUI_CURSOR_RESIZE_NS;
}

static void naui_update_panel_resizing(Naui_PanelNode *node)
{
    static int8_t drag_x, drag_y;
    static Naui_Vec2 drag_mouse, drag_pos, drag_size;

    if (node->flags & NAUI_PANEL_FLAG_NO_RESIZE || naui__panel_manager_state.split_resizing_node)
        return;

    Naui_PanelNode *root = node->root;
    if (root == naui__panel_manager_state.main_viewport)
        return;

    if (naui__panel_manager_state.resizing_node)
    {
        if (naui__panel_manager_state.resizing_node != root)
            return;

        float dx = naui_mouse_x() - drag_mouse.x;
        float dy = naui_mouse_y() - drag_mouse.y;

        if (drag_x < 0) dx = fminf(dx, drag_size.x - node->min_size.x);
        if (drag_y < 0) dy = fminf(dy, drag_size.y - node->min_size.y);

        if (drag_x < 0) { root->position.x = drag_pos.x + dx; root->size.x = drag_size.x - dx; }
        else if (drag_x > 0) root->size.x = fmaxf(drag_size.x + dx, node->min_size.x);

        if (drag_y < 0) { root->position.y = drag_pos.y + dy; root->size.y = drag_size.y - dy; }
        else if (drag_y > 0) root->size.y = fmaxf(drag_size.y + dy, node->min_size.y);

        if (naui_mouse_released(NAUI_MOUSE_LEFT))
            naui__panel_manager_state.resizing_node = NULL;

        naui_set_cursor(naui_resize_cursor(drag_x, drag_y));
        return;
    }

    if (naui__panel_manager_state.dragging_node)
        return;

    Leaf_BoundingBox b = leaf_get_bounding_box(leaf_id_indexed(NAUI_ROOT_PANEL_ID, (Naui_PanelID)root));
    float mx = (float)naui_mouse_x(), my = (float)naui_mouse_y();

    int8_t ex = (mx < b.x + NAUI_PANEL_RESIZE_BORDER) ? -1 : (mx > b.x + b.width - NAUI_PANEL_RESIZE_BORDER) ? 1 : 0;
    int8_t ey = (my < b.y + NAUI_PANEL_RESIZE_BORDER) ? -1 : (my > b.y + b.height - NAUI_PANEL_RESIZE_BORDER) ? 1 : 0;

    bool inside = mx > b.x - NAUI_PANEL_RESIZE_BORDER && mx < b.x + b.width + NAUI_PANEL_RESIZE_BORDER
               && my > b.y - NAUI_PANEL_RESIZE_BORDER && my < b.y + b.height + NAUI_PANEL_RESIZE_BORDER;

    if (!inside || (!ex && !ey))
        return;

    if (naui_point_occluded_above(mx, my, root))
        return;

    if (naui_mouse_pressed(NAUI_MOUSE_LEFT))
    {
        naui__panel_manager_state.resizing_node = root;
        drag_x = ex; drag_y = ey;
        drag_mouse = (Naui_Vec2){ mx, my };
        drag_pos = root->position;
        drag_size = root->size;
        naui_panel_bring_to_front(root);
        naui_set_cursor(naui_resize_cursor(ex, ey));
        return;
    }

    naui_set_cursor(naui_resize_cursor(ex, ey));
}

static void naui_update_split_resizing(Naui_PanelNode *node)
{
    static Naui_Vec2 drag_start_mouse;
    static float drag_start_ratio;
    static float drag_total_size;

    if (naui__panel_manager_state.occlude_all)
        return;

    if (naui__panel_manager_state.split_resizing_node)
    {
        if (naui__panel_manager_state.split_resizing_node != node)
            return;

        float delta = node->split_axis == NAUI_SPLIT_AXIS_HORIZONTAL
            ? naui_mouse_x() - drag_start_mouse.x
            : naui_mouse_y() - drag_start_mouse.y;

        node->split_ratio = fmaxf(0.05f, fminf(0.95f,
            drag_start_ratio + delta / drag_total_size));

        naui_set_cursor(node->split_axis == NAUI_SPLIT_AXIS_HORIZONTAL
            ? NAUI_CURSOR_RESIZE_EW : NAUI_CURSOR_RESIZE_NS);

        if (naui_mouse_released(NAUI_MOUSE_LEFT))
            naui__panel_manager_state.split_resizing_node = NULL;
        return;
    }

    if (naui__panel_manager_state.dragging_node || naui__panel_manager_state.resizing_node)
        return;

    Leaf_BoundingBox b = leaf_get_bounding_box(
        leaf_id_indexed(NAUI_SPLIT_HANDLE_ID, (Naui_PanelID)node));
    float mx = (float)naui_mouse_x(), my = (float)naui_mouse_y();

    bool near_divider = node->split_axis == NAUI_SPLIT_AXIS_HORIZONTAL
        ? (fabsf(mx - b.x) < NAUI_PANEL_RESIZE_BORDER && my >= b.y && my <= b.y + b.height)
        : (fabsf(my - b.y) < NAUI_PANEL_RESIZE_BORDER && mx >= b.x && mx <= b.x + b.width);

    if (!near_divider)
        return;

    if (naui_point_occluded_above(mx, my, node->root))
        return;

    naui_set_cursor(node->split_axis == NAUI_SPLIT_AXIS_HORIZONTAL
        ? NAUI_CURSOR_RESIZE_EW : NAUI_CURSOR_RESIZE_NS);

    if (!naui_mouse_pressed(NAUI_MOUSE_LEFT))
        return;

    naui__panel_manager_state.split_resizing_node = node;
    drag_start_mouse = (Naui_Vec2){ mx, my };
    drag_start_ratio = node->split_ratio;
    drag_total_size  = node->split_axis == NAUI_SPLIT_AXIS_HORIZONTAL
        ? b.width  / fmaxf(1.0f - drag_start_ratio, 0.001f)
        : b.height / fmaxf(1.0f - drag_start_ratio, 0.001f);
}

static void naui_update_panel_dock_guides(Naui_PanelNode *node)
{
    if (!naui_mouse_released(NAUI_MOUSE_LEFT))
        return;
    if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_DOCK_GUIDE_LEFT_ID, (Naui_PanelID)node)))
        naui_panel_dock((Naui_PanelID)node, (Naui_PanelID)naui__panel_manager_state.dragging_node, NAUI_DOCK_DIRECTION_LEFT, 0.5f);
    else if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_DOCK_GUIDE_RIGHT_ID, (Naui_PanelID)node)))
        naui_panel_dock((Naui_PanelID)node, (Naui_PanelID)naui__panel_manager_state.dragging_node, NAUI_DOCK_DIRECTION_RIGHT, 0.5f);
    else if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_DOCK_GUIDE_TOP_ID, (Naui_PanelID)node)))
        naui_panel_dock((Naui_PanelID)node, (Naui_PanelID)naui__panel_manager_state.dragging_node, NAUI_DOCK_DIRECTION_TOP, 0.5f);
    else if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_DOCK_GUIDE_BOTTOM_ID, (Naui_PanelID)node)))
        naui_panel_dock((Naui_PanelID)node, (Naui_PanelID)naui__panel_manager_state.dragging_node, NAUI_DOCK_DIRECTION_BOTTOM, 0.5f);
    else if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_DOCK_GUIDE_CENTER_ID, (Naui_PanelID)node)))
        naui_panel_dock((Naui_PanelID)node, (Naui_PanelID)naui__panel_manager_state.dragging_node, NAUI_DOCK_DIRECTION_CENTER, 0.0f);
}

static void naui_update_splits_only(Naui_PanelNode *node)
{
    if (!node->children[0]) return;
    naui_update_split_resizing(node);
    naui_update_splits_only(node->children[0]);
    naui_update_splits_only(node->children[1]);
}

static inline void naui_set_group_occluded(Naui_PanelNode *node, bool occluded)
{
    naui_panel_node_set_state(node, NAUI_PANEL_STATE_OCCLUDED, occluded);
    if (node->tabs)
        for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
            naui_panel_node_set_state(node->tabs[i], NAUI_PANEL_STATE_OCCLUDED, occluded);
}

static void naui_render_closing_panel(Naui_PanelNode *node)
{
    naui_set_group_occluded(node, true);
    leaf_set_pointer_pos(-100000, -100000);
    naui_render_panel(node);
    leaf_set_pointer_pos(naui_mouse_x(), naui_mouse_y());
    node->visual.scale = NAUI_CLAMP01(node->visual.scale - naui_delta_time() * NAUI_UI_ANIM_SPEED);
}

static inline void naui_calculate_and_cache_panel_occlusion(Naui_PanelNode *node)
{
    if (naui__panel_manager_state.occlude_all ||
        naui__panel_manager_state.resizing_node ||
        naui__panel_manager_state.split_resizing_node)
    {
        naui_set_group_occluded(node, true);
        return;
    }

    Leaf_BoundingBox box = leaf_get_bounding_box(leaf_id_indexed(NAUI_CHILD_PANEL_ID, (Naui_PanelID)node));
    float mx = (float)naui_mouse_x(), my = (float)naui_mouse_y();
    bool in_bounds = mx >= box.x && mx <= box.x + box.width && my >= box.y && my <= box.y + box.height;
    bool occluded = !in_bounds || naui_point_occluded_above(mx, my, node->root);
    naui_set_group_occluded(node, occluded);
    if (!occluded)
        naui__panel_manager_state.any_panel_hovered = true;
}

static void naui_update_panel_tabs(Naui_PanelNode *node)
{
    if (!node->tabs)
        return;
    for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
    {
        if (naui_mouse_pressed(NAUI_MOUSE_LEFT) && !(node->state & NAUI_PANEL_STATE_OCCLUDED) && !(node->tabs[i]->state & NAUI_PANEL_STATE_CLOSE_HOVERED) &&
            naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_PANEL_TAB_ID, (uintptr_t)node->tabs[i])))
        {
            node->active_tab = i;
            break;
        }
    }
}

static void naui_update_panel(Naui_PanelNode *node)
{
    if (node->children[0])
    {
        naui_update_panel(node->children[0]);
        naui_update_panel(node->children[1]);
        return;
    }

    naui_calculate_and_cache_panel_occlusion(node);

    naui_update_panel_tabs(node);
    naui_update_panel_focus(node);
    naui_update_panel_resizing(node);
    naui_update_panel_dragging(node);

    node->position.x = fminf(node->position.x, naui_app_width() - 24.0f);
    node->position.y = fminf(node->position.y, naui_app_height() - 24.0f);

    if (naui_can_show_dock_guides(node))
        naui_update_panel_dock_guides(node);
}

static void naui_update_main_viewport(void)
{
    Naui_PanelNode *node = naui__panel_manager_state.main_viewport;
    if (node)
    {
        naui_update_panel(node);
        return;
    }

    if (!naui_mouse_released(NAUI_MOUSE_LEFT) || !naui__panel_manager_state.dragging_node)
        return;
    if (naui_internal_panel_child_hovered(leaf_id_indexed(NAUI_DOCK_GUIDE_VIEWPORT_ID, 0)))
        naui_viewport_set((Naui_PanelID)naui__panel_manager_state.dragging_node);
}

void naui_render_panels_and_viewport(void)
{
    naui__panel_manager_state.any_panel_hovered = false;

    for (int32_t i = (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i-- > 0;)
        naui_update_splits_only(naui__panel_manager_state.root_nodes[i]);
    if (naui__panel_manager_state.main_viewport)
        naui_update_splits_only(naui__panel_manager_state.main_viewport);

    for (int32_t i = (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i-- > 0;)
    {
        if (!(naui__panel_manager_state.root_nodes[i]->state & NAUI_PANEL_STATE_CLOSED))
        {
            naui_update_panel(naui__panel_manager_state.root_nodes[i]);
        }
    }

    naui_update_main_viewport();

    naui__panel_manager_state.dock_guide_area = (Leaf_BoundingBox){0};
    if (naui_mouse_released(NAUI_MOUSE_LEFT))
    {
        naui__panel_manager_state.dragging_node = NULL;
        naui__panel_manager_state.resizing_node = NULL;
        naui__panel_manager_state.split_resizing_node = NULL;
    }

    naui_render_main_viewport();
    for (int32_t i = 0; i < (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i++)
    {
        Naui_PanelNode *node = naui__panel_manager_state.root_nodes[i];
        if (node->state & NAUI_PANEL_STATE_CLOSED)
        {
            if (node->visual.scale > 0.0f && naui_app_animations_enabled())
                naui_render_closing_panel(node);
            continue;
        }

        naui_render_panel(node);
        node->visual.scale = naui_app_animations_enabled() ?
            NAUI_CLAMP01(node->visual.scale + naui_delta_time() * NAUI_UI_ANIM_SPEED) : 1.0f;
    }


    naui_render_dock_guide_area();
    naui__panel_manager_state.current_panel = NULL;
    naui__panel_manager_state.occlude_all = false;
}

#pragma region Serialization

#define NAUI_PANEL_LAYOUT_VERSION 1


static inline bool naui_panel_leaf_serializable(const Naui_PanelNode *node)
{
    return (node->flags & NAUI_PANEL_FLAG_SERIALIZABLE) && node->type.type_name;
}

static bool naui_panel_subtree_serializable(const Naui_PanelNode *node)
{
    if (!node)
        return false;

    if (node->children[0])
        return naui_panel_subtree_serializable(node->children[0]) ||
               naui_panel_subtree_serializable(node->children[1]);

    if (node->tabs)
    {
        for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
            if (naui_panel_leaf_serializable(node->tabs[i]))
                return true;
        return false;
    }

    return naui_panel_leaf_serializable(node);
}

static void naui_serialize_panel_leaf(Naui_Json *json, Naui_JsonValue *out, const Naui_PanelNode *node)
{
    naui_json_set_string(json, out, "kind", "panel");
    naui_json_set_string(json, out, "type", node->type.type_name);
}

static bool naui_serialize_panel_node(Naui_Json *json, Naui_JsonValue *out, const Naui_PanelNode *node)
{
    if (!naui_panel_subtree_serializable(node))
        return false;

    if (node->children[0])
    {
        const bool first = naui_panel_subtree_serializable(node->children[0]);
        const bool second = naui_panel_subtree_serializable(node->children[1]);

        if (!first || !second)
            return naui_serialize_panel_node(json, out, node->children[first ? 0 : 1]);

        naui_json_set_string(json, out, "kind", "split");
        naui_json_set_string(json, out, "axis",
            node->split_axis == NAUI_SPLIT_AXIS_VERTICAL ? "vertical" : "horizontal");
        naui_json_set_number(json, out, "ratio", node->split_ratio);
        naui_serialize_panel_node(json, naui_json_set_object(json, out, "child0"), node->children[0]);
        naui_serialize_panel_node(json, naui_json_set_object(json, out, "child1"), node->children[1]);
        return true;
    }

    if (!node->tabs)
    {
        naui_serialize_panel_leaf(json, out, node);
        return true;
    }

    int32_t count = 0;
    int32_t active_tab = 0;
    const Naui_PanelNode *single = NULL;
    for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
    {
        if (!naui_panel_leaf_serializable(node->tabs[i]))
            continue;
        if (i == node->active_tab)
            active_tab = count;
        single = node->tabs[i];
        count++;
    }

    if (count == 1)
    {
        naui_serialize_panel_leaf(json, out, single);
        return true;
    }

    naui_json_set_string(json, out, "kind", "tabs");
    naui_json_set_int(json, out, "active_tab", active_tab);
    Naui_JsonValue *tabs = naui_json_set_array(json, out, "tabs");
    for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
        if (naui_panel_leaf_serializable(node->tabs[i]))
            naui_json_push_string(json, tabs, node->tabs[i]->type.type_name);
    return true;
}

static void naui_serialize_layout(Naui_Json *json, Naui_JsonValue *root)
{
    naui_json_set_int(json, root, "version", NAUI_PANEL_LAYOUT_VERSION);

    if (naui_panel_subtree_serializable(naui__panel_manager_state.main_viewport))
        naui_serialize_panel_node(json, naui_json_set_object(json, root, "viewport"), naui__panel_manager_state.main_viewport);

    Naui_JsonValue *floating = naui_json_set_array(json, root, "floating");
    for (int32_t i = 0; i < (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i++)
    {
        const Naui_PanelNode *node = naui__panel_manager_state.root_nodes[i];
        if ((node->state & NAUI_PANEL_STATE_CLOSED) || !naui_panel_subtree_serializable(node))
            continue;

        Naui_JsonValue *entry = naui_json_push_object(json, floating);
        naui_serialize_panel_node(json, naui_json_set_object(json, entry, "node"), node);

        Naui_JsonValue *position = naui_json_set_array(json, entry, "position");
        naui_json_push_number(json, position, node->position.x);
        naui_json_push_number(json, position, node->position.y);

        Naui_JsonValue *size = naui_json_set_array(json, entry, "size");
        naui_json_push_number(json, size, node->size.x);
        naui_json_push_number(json, size, node->size.y);
    }
}

bool naui_panel_layout_save(const char *file_path)
{
    Naui_Json json = naui_json_result_create();
    Naui_JsonValue *root = naui_json_object(&json);
    naui_serialize_layout(&json, root);
    const bool ok = naui_json_write_file(root, NAUI_PATH(file_path), true);
    naui_json_free(&json);
    return ok;
}

static Naui_PanelNode *naui_claim_panel_of_type(const char *type_name)
{
    Naui_PanelNode *node = (Naui_PanelNode*)naui_panel_find_of_type(type_name);
    if (!node || (node->state & NAUI_PANEL_STATE_LAYOUT_CLAIMED) || !naui_panel_leaf_serializable(node))
        return NULL;

    if (node->parent || node == naui__panel_manager_state.main_viewport)
    {
        Naui_PanelNodeWrapper wrapper = { node };
        naui_panel_undock_immediate(&wrapper);
    }

    node->state |= NAUI_PANEL_STATE_LAYOUT_CLAIMED;
    return node;
}

static Naui_PanelNode *naui_deserialize_panel_node(const Naui_JsonValue *value)
{
    if (!value || value->type != NAUI_JSON_OBJECT)
        return NULL;

    const char *kind = naui_json_get_string(naui_json_object_get(value, "kind"), "");

    if (!strcmp(kind, "panel"))
        return naui_claim_panel_of_type(naui_json_get_string(naui_json_object_get(value, "type"), ""));

    if (!strcmp(kind, "split"))
    {
        Naui_PanelNode *first = naui_deserialize_panel_node(naui_json_object_get(value, "child0"));
        Naui_PanelNode *second = naui_deserialize_panel_node(naui_json_object_get(value, "child1"));
        if (!first || !second)
            return first ? first : second;

        const bool horizontal = !strcmp(naui_json_get_string(naui_json_object_get(value, "axis"), ""), "horizontal");
        const float ratio = NAUI_CLAMP((float)naui_json_get_number(naui_json_object_get(value, "ratio"), 0.5), 0.05f, 0.95f);

        return (Naui_PanelNode*)naui_panel_dock((Naui_PanelID)first, (Naui_PanelID)second,
            horizontal ? NAUI_DOCK_DIRECTION_RIGHT : NAUI_DOCK_DIRECTION_BOTTOM, ratio);
    }

    if (!strcmp(kind, "tabs"))
    {
        const Naui_JsonValue *tabs = naui_json_object_get(value, "tabs");
        const size_t tab_count = (tabs && tabs->type == NAUI_JSON_ARRAY) ? tabs->array.count : 0;
        const int32_t active_tab = naui_json_get_int(naui_json_object_get(value, "active_tab"), 0);

        Naui_PanelNode *first = NULL;
        Naui_PanelNode *group = NULL;
        int32_t claimed = 0;
        int32_t active_index = 0;

        for (size_t i = 0; i < tab_count; i++)
        {
            Naui_PanelNode *tab = naui_claim_panel_of_type(naui_json_get_string(naui_json_array_get(tabs, i), ""));
            if (!tab)
                continue;

            if ((int32_t)i == active_tab)
                active_index = claimed;

            if (!first)
                first = tab;
            else
                group = (Naui_PanelNode*)naui_panel_dock((Naui_PanelID)(group ? group : first), (Naui_PanelID)tab, NAUI_DOCK_DIRECTION_CENTER, 0.0f);

            claimed++;
        }

        if (!group)
            return first;

        group->active_tab = active_index;
        return group;
    }

    return NULL;
}

static void naui_collect_panel_leaves(Naui_PanelNode *node, Naui_PanelNode ***leaves)
{
    if (!node)
        return;

    if (node->children[0])
    {
        naui_collect_panel_leaves(node->children[0], leaves);
        naui_collect_panel_leaves(node->children[1], leaves);
        return;
    }

    if (node->tabs)
    {
        for (int32_t i = 0; i < naui_list_len(node->tabs); i++)
            naui_list_push(*leaves, node->tabs[i]);
        return;
    }

    naui_list_push(*leaves, node);
}

static void naui_flatten_all_panels(void)
{
    Naui_List(Naui_PanelNode*) leaves = NULL;

    naui_collect_panel_leaves(naui__panel_manager_state.main_viewport, &leaves);
    for (int32_t i = 0; i < (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i++)
    {
        Naui_PanelNode *node = naui__panel_manager_state.root_nodes[i];
        if (node->children[0] || node->tabs)
            naui_collect_panel_leaves(node, &leaves);
    }

    for (int32_t i = 0; i < (int32_t)naui_list_len(leaves); i++)
    {
        Naui_PanelNodeWrapper wrapper = { leaves[i] };
        naui_panel_undock_immediate(&wrapper);
    }

    naui_list_free(leaves);
}

static void naui_panel_set_open_state(Naui_PanelNode *node, bool open)
{
    if (!(node->state & NAUI_PANEL_STATE_CLOSED) == open)
        return;

    naui_panel_node_set_state(node, NAUI_PANEL_STATE_CLOSED, !open);
    node->state &= ~NAUI_PANEL_STATE_CLOSE_HOVERED;
    if (!open)
        node->visual.scale = 0.0f;

    if (!open && naui__panel_manager_state.focused_panel == node)
        naui__panel_manager_state.focused_panel = NULL;

    Naui_PanelEvent event = open ? node->type.on_open : node->type.on_close;
    if (!event)
        return;

    Naui_PanelNode *prev = naui__panel_manager_state.current_panel;
    naui__panel_manager_state.current_panel = node;
    event();
    naui__panel_manager_state.current_panel = prev;
}

static Naui_Vec2 naui_json_get_vec2(const Naui_JsonValue *value, Naui_Vec2 default_value)
{
    if (!value || value->type != NAUI_JSON_ARRAY || value->array.count < 2)
        return default_value;

    return (Naui_Vec2){
        (float)naui_json_get_number(naui_json_array_get(value, 0), default_value.x),
        (float)naui_json_get_number(naui_json_array_get(value, 1), default_value.y)
    };
}

static void naui_apply_layout(const Naui_JsonValue *root)
{
    naui__panel_manager_state.dragging_node = NULL;
    naui__panel_manager_state.resizing_node = NULL;
    naui__panel_manager_state.split_resizing_node = NULL;
    naui__panel_manager_state.dock_guide_area = (Leaf_BoundingBox){0};

    naui_flatten_all_panels();

    Naui_List(Naui_PanelNode*) candidates = NULL;
    for (int32_t i = 0; i < (int32_t)naui_list_len(naui__panel_manager_state.root_nodes); i++)
    {
        Naui_PanelNode *node = naui__panel_manager_state.root_nodes[i];
        if (naui_panel_leaf_serializable(node))
            naui_list_push(candidates, node);
    }

    Naui_PanelNode *viewport = naui_deserialize_panel_node(naui_json_object_get(root, "viewport"));
    if (viewport)
        naui_viewport_set((Naui_PanelID)viewport);

    const Naui_JsonValue *floating = naui_json_object_get(root, "floating");
    const size_t floating_count = (floating && floating->type == NAUI_JSON_ARRAY) ? floating->array.count : 0;
    for (size_t i = 0; i < floating_count; i++)
    {
        const Naui_JsonValue *entry = naui_json_array_get(floating, i);
        Naui_PanelNode *node = naui_deserialize_panel_node(naui_json_object_get(entry, "node"));
        if (!node)
            continue;

        node->size = naui_json_get_vec2(naui_json_object_get(entry, "size"), node->size);
        node->size.x = NAUI_MAX(node->size.x, node->min_size.x);
        node->size.y = NAUI_MAX(node->size.y, node->min_size.y);
        node->position = naui_json_get_vec2(naui_json_object_get(entry, "position"), node->position);
        node->position.x = NAUI_MAX(0.0f, node->position.x);
        node->position.y = NAUI_MAX(0.0f, node->position.y);
    }

    for (int32_t i = 0; i < (int32_t)naui_list_len(candidates); i++)
    {
        Naui_PanelNode *node = candidates[i];
        naui_panel_set_open_state(node, node->state & NAUI_PANEL_STATE_LAYOUT_CLAIMED);
        node->state &= ~NAUI_PANEL_STATE_LAYOUT_CLAIMED;
    }

    naui_list_free(candidates);
}

static void naui_apply_pending_layout(void *data)
{
    (void)data;
    if (!naui__panel_manager_state.has_pending_layout)
        return;

    naui_apply_layout(naui__panel_manager_state.pending_layout.root);
    naui_json_free(&naui__panel_manager_state.pending_layout);
    naui__panel_manager_state.has_pending_layout = false;
}

static bool naui_queue_layout(Naui_Json json)
{
    if (!json.root || json.error || json.root->type != NAUI_JSON_OBJECT)
    {
        naui_json_free(&json);
        return false;
    }

    if (naui__panel_manager_state.has_pending_layout)
        naui_json_free(&naui__panel_manager_state.pending_layout);
    else
        naui_defer(naui_apply_pending_layout, NULL, 0);

    naui__panel_manager_state.pending_layout = json;
    naui__panel_manager_state.has_pending_layout = true;
    return true;
}

bool naui_panel_layout_load(const char *file_path)
{
    return naui_queue_layout(naui_json_parse_file(NAUI_PATH(file_path)));
}

bool naui_panel_layout_load_from_memory(const char *json, size_t length)
{
    return naui_queue_layout(naui_json_parse(json, length));
}

#pragma endregion Serialization
