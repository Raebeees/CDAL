// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <stddef.h>
#include <stdint.h>

/* get_service("BSX.Lua/1"): borrowed, process-lifetime, read-only status.
 * status copies UTF-8, NUL-terminates when capacity > 0, and returns required
 * bytes including NUL. NULL/0 is a size query. Callable from any thread. */
typedef struct bsx_lua_service_v1 {
    uint32_t struct_size;
    uint32_t api_version;
    size_t (*status)(char* out, size_t capacity);
} bsx_lua_service_v1;

/* get_service("BSX.Lua.Console/1"). No link to BSX.Lua.dll is needed.
 * Borrowed process-lifetime table. Reacquire through get_service before use.
 * All calls copy their inputs/results and are safe from any thread. submit
 * only queues work: Lua executes on the host's bound FRAME thread.
 * Up to 8 pending chunks, 4096 bytes each, text only (no embedded NUL).
 * submit returns 1 accepted, 0 invalid/full. Output is a bounded 32 KiB tail;
 * Text ":reload <folder>" queues the named script and all dependents. It
 * cancels old work, skips on_unload, and rechecks static approval on FRAME.
 * It works with HotReload=0; approval INI edits still require process restart.
 * status/output have the same NUL/required-size contract as status above.
 * Changes permission comes ONLY from [Console] Changes=1 in BSX.Lua.dll.ini.
 * This does not enable the native tier. Native folder/hash approvals never
 * apply to interactive console text; there is no console-native switch.
 * This table is frozen; future layouts use a new service name. */
typedef struct bsx_lua_console_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*scripts)(void* context, char* out, size_t capacity);
    int (*submit)(void* context, const char* text, size_t length);
    size_t (*output)(void* context, char* out, size_t capacity);
} bsx_lua_console_service_v1;

#define BSX_LUA_UI_SERVICE "BSX.Lua.UI/1"
#define BSX_LUA_UI_MAX_PANELS 16
#define BSX_LUA_UI_MAX_WIDGETS 32
enum bsx_lua_ui_widget_kind {
    BSX_LUA_UI_TEXT = 0,
    BSX_LUA_UI_SEPARATOR = 1,
    BSX_LUA_UI_BUTTON = 2,
    BSX_LUA_UI_CHECKBOX = 3,
    BSX_LUA_UI_SLIDER = 4,
    BSX_LUA_UI_SAME_LINE = 5,
    BSX_LUA_UI_PROGRESS = 6,
    BSX_LUA_UI_COMBO = 7,
    BSX_LUA_UI_INPUT_TEXT = 8,
    BSX_LUA_UI_SECTION = 9,
    BSX_LUA_UI_END_SECTION = 10,
    BSX_LUA_UI_HUD_CONFIG = 11,
    BSX_LUA_UI_HOTKEY = 12,
    BSX_LUA_UI_COLOR_PICKER = 13,
    BSX_LUA_UI_TAB_BAR = 14,
    BSX_LUA_UI_TAB_ITEM = 15,
    BSX_LUA_UI_END_TAB_ITEM = 16,
    BSX_LUA_UI_END_TAB_BAR = 17,
    BSX_LUA_UI_TOOLTIP = 18,
    BSX_LUA_UI_TREE_NODE = 19,
    BSX_LUA_UI_END_TREE_NODE = 20,
    BSX_LUA_UI_DRAG_FLOAT = 21,
    BSX_LUA_UI_MULTILINE = 22,
    BSX_LUA_UI_BEGIN_TABLE = 23,
    BSX_LUA_UI_TABLE_ROW = 24,
    BSX_LUA_UI_TABLE_CELL = 25,
    BSX_LUA_UI_END_TABLE = 26,
    BSX_LUA_UI_COLORED_TEXT = 27,
    BSX_LUA_UI_BEGIN_CHILD = 28,
    BSX_LUA_UI_END_CHILD = 29,
    BSX_LUA_UI_LISTBOX = 30,
    BSX_LUA_UI_SET_WIDTH = 31,
    BSX_LUA_UI_PUSH_STYLE_COLOR = 32,
    BSX_LUA_UI_POP_STYLE_COLOR = 33
};
/* Optional flags carried in BSX_LUA_UI_HUD_CONFIG.int_value (UI/2+).
 * UI/3+ HUD config widgets also carry optional initial window dimensions in
 * color[0] (width) and color[1] (height), where 0 keeps AlwaysAutoResize. */
#define BSX_LUA_UI_HUD_FLAG_SOLO             (1 << 0)
#define BSX_LUA_UI_HUD_FLAG_HIDE_WHEN_CLOSED (1 << 1)
typedef struct bsx_lua_ui_widget_v1 {
    uint64_t widget_id;
    uint32_t kind;
    uint8_t bool_value;
    uint8_t reserved[3];
    float float_value, min_value, max_value;
    char label[128];
    uint32_t pad;
} bsx_lua_ui_widget_v1;
typedef struct bsx_lua_ui_panel_v1 {
    uint64_t panel_id;
    char owner[64];
    char title[128];
    uint32_t widget_count;
    uint32_t reserved;
    bsx_lua_ui_widget_v1 widgets[BSX_LUA_UI_MAX_WIDGETS];
} bsx_lua_ui_panel_v1;
/* get_service("BSX.Lua.UI/1"). Thread-safe bounded retained script UI.
 * snapshot copies up to capacity active panels and returns active panel count.
 * submit_action validates bounds/values and queues an action for FRAME. */
typedef struct bsx_lua_ui_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_ui_panel_v1* out, size_t capacity);
    int (*submit_action)(void* context, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, uint8_t bool_value, float float_value);
} bsx_lua_ui_service_v1;

#define BSX_LUA_UI_SERVICE_V2 "BSX.Lua.UI/2"
#define BSX_LUA_UI_MAX_TEXT 128
#define BSX_LUA_UI_MAX_ITEMS 256

typedef struct bsx_lua_ui_widget_v2 {
    uint64_t widget_id;
    uint32_t kind;
    uint8_t bool_value;
    float float_value, min_value, max_value;
    int32_t int_value;
    char label[BSX_LUA_UI_MAX_TEXT];
    char text_value[BSX_LUA_UI_MAX_TEXT];
    char items_nul[BSX_LUA_UI_MAX_ITEMS];
} bsx_lua_ui_widget_v2;

typedef struct bsx_lua_ui_panel_v2 {
    uint64_t panel_id;
    char owner[64];
    char title[128];
    uint32_t widget_count;
    bsx_lua_ui_widget_v2 widgets[BSX_LUA_UI_MAX_WIDGETS];
} bsx_lua_ui_panel_v2;

typedef struct bsx_lua_ui_service_v2 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_ui_panel_v2* out, size_t capacity);
    int (*submit_action)(void* context, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, uint8_t bool_value, float float_value,
                         int32_t int_value, const char* text_utf8);
} bsx_lua_ui_service_v2;

#define BSX_LUA_UI_SERVICE_V3 "BSX.Lua.UI/3"
#define BSX_LUA_UI_V3_MAX_PANELS 24
#define BSX_LUA_UI_V3_MAX_WIDGETS 64

typedef struct bsx_lua_ui_widget_v3 {
    uint64_t widget_id;
    uint32_t kind;
    uint8_t bool_value;
    uint8_t reserved[3];
    float float_value, min_value, max_value;
    int32_t int_value;
    float color[4];
    char label[BSX_LUA_UI_MAX_TEXT];
    char text_value[BSX_LUA_UI_MAX_TEXT];
    char items_nul[BSX_LUA_UI_MAX_ITEMS];
} bsx_lua_ui_widget_v3;

typedef struct bsx_lua_ui_panel_v3 {
    uint64_t panel_id;
    char owner[64];
    char title[128];
    uint32_t widget_count;
    uint32_t reserved;
    bsx_lua_ui_widget_v3 widgets[BSX_LUA_UI_V3_MAX_WIDGETS];
} bsx_lua_ui_panel_v3;

typedef struct bsx_lua_ui_service_v3 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_ui_panel_v3* out, size_t capacity);
    int (*submit_action)(void* context, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, uint8_t bool_value, float float_value,
                         int32_t int_value, const char* text_utf8,
                         const float* color_rgba4);
} bsx_lua_ui_service_v3;

/* get_service("BSX.Lua.UI/4"). Raises panel cap to 32 and per-panel widget cap to 96
 * and adds tooltip/tree/drag_float/multiline/table/colored_text/child widgets. */
#define BSX_LUA_UI_SERVICE_V4 "BSX.Lua.UI/4"
#define BSX_LUA_UI_V4_VERSION 4u
#define BSX_LUA_UI_V4_MAX_PANELS 32
#define BSX_LUA_UI_V4_MAX_WIDGETS 96

typedef struct bsx_lua_ui_widget_v3 bsx_lua_ui_widget_v4;

typedef struct bsx_lua_ui_panel_v4 {
    uint64_t panel_id;
    char owner[64];
    char title[128];
    uint32_t widget_count;
    uint32_t reserved;
    bsx_lua_ui_widget_v4 widgets[BSX_LUA_UI_V4_MAX_WIDGETS];
} bsx_lua_ui_panel_v4;

typedef struct bsx_lua_ui_service_v4 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_ui_panel_v4* out, size_t capacity);
    int (*submit_action)(void* context, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, uint8_t bool_value, float float_value,
                         int32_t int_value, const char* text_utf8,
                         const float* color_rgba4);
} bsx_lua_ui_service_v4;

/* get_service("BSX.Lua.UI/5"). Extends UI/4 with up to 128 widgets per panel,
 * panel themes, per-widget width and style color overrides, live input_text,
 * and heap-backed searchable/categorized listboxes (BSX_LUA_UI_LISTBOX).
 * copy_list_items writes NUL-separated UTF-8 entries (double-NUL terminated)
 * matching each listbox item ("label" or "category\x1Flabel") and supports
 * out_utf8=NULL / out_capacity=0 as a byte-size query via *out_bytes. */
#define BSX_LUA_UI_SERVICE_V5 "BSX.Lua.UI/5"
#define BSX_LUA_UI_V5_VERSION 5u
#define BSX_LUA_UI_V5_MAX_PANELS 64
#define BSX_LUA_UI_V5_MAX_WIDGETS 128
#define BSX_LUA_UI_V5_MAX_LIST_ITEMS 2048u
#define BSX_LUA_UI_V5_MAX_LIST_BYTES (128u * 1024u)

enum bsx_lua_ui_color_target {
    BSX_LUA_UI_COLOR_TEXT = 0,
    BSX_LUA_UI_COLOR_BUTTON = 1,
    BSX_LUA_UI_COLOR_CHILD_BG = 2,
    BSX_LUA_UI_COLOR_FRAME_BG = 3,
    BSX_LUA_UI_COLOR_HEADER = 4,
    BSX_LUA_UI_COLOR_TEXT_DISABLED = 5,
    BSX_LUA_UI_COLOR_BUTTON_HOVERED = 6,
    BSX_LUA_UI_COLOR_BUTTON_ACTIVE = 7,
    BSX_LUA_UI_COLOR_HEADER_HOVERED = 8,
    BSX_LUA_UI_COLOR_HEADER_ACTIVE = 9,
    BSX_LUA_UI_COLOR_BORDER = 10
};

#define BSX_LUA_UI_THEME_ACCENT   (1u << 0)
#define BSX_LUA_UI_THEME_CHILD_BG (1u << 1)
#define BSX_LUA_UI_THEME_FRAME_BG (1u << 2)
#define BSX_LUA_UI_THEME_TEXT     (1u << 3)
#define BSX_LUA_UI_THEME_BORDER   (1u << 4)
#define BSX_LUA_UI_THEME_HEADER   (1u << 5)

typedef struct bsx_lua_ui_widget_v5 {
    uint64_t widget_id;
    uint32_t kind;
    uint8_t bool_value;
    uint8_t reserved[3];
    float float_value, min_value, max_value;
    int32_t int_value;
    float color[4];
    char label[BSX_LUA_UI_MAX_TEXT];
    char text_value[BSX_LUA_UI_MAX_TEXT];
    char items_nul[BSX_LUA_UI_MAX_ITEMS];
    uint32_t list_version;
    uint32_t list_count;
} bsx_lua_ui_widget_v5;

typedef struct bsx_lua_ui_panel_v5 {
    uint64_t panel_id;
    char owner[64];
    char title[128];
    uint32_t widget_count;
    uint32_t theme_mask;
    float theme_accent[4];
    float theme_child_bg[4];
    float theme_frame_bg[4];
    float theme_text[4];
    float theme_border[4];
    float theme_header[4];
    bsx_lua_ui_widget_v5 widgets[BSX_LUA_UI_V5_MAX_WIDGETS];
} bsx_lua_ui_panel_v5;

typedef struct bsx_lua_ui_service_v5 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_ui_panel_v5* out, size_t capacity);
    int (*submit_action)(void* context, uint64_t panel_id, uint64_t widget_id,
                         uint32_t kind, uint8_t bool_value, float float_value,
                         int32_t int_value, const char* text_utf8,
                         const float* color_rgba4);
    int (*copy_list_items)(void* context, uint64_t panel_id, uint64_t widget_id,
                           uint32_t* out_version, char* out_utf8,
                           size_t out_capacity, size_t* out_bytes);
} bsx_lua_ui_service_v5;

/* get_service("BSX.Lua.Settings/1"). Thread-safe inspection and editing of
 * a loaded script's optional top-level settings.ini (not part of static hash).
 * list_entries returns up to capacity entries (total count may exceed cap;
 * clamp by BSX_LUA_SETTINGS_MAX_ENTRIES). Entries that cannot be edited
 * losslessly in the fixed fields are omitted. set_entry updates or appends key=value
 * under [section] atomically while preserving comments and other keys. */
#define BSX_LUA_SETTINGS_SERVICE "BSX.Lua.Settings/1"
#define BSX_LUA_SETTINGS_VERSION 1u
#define BSX_LUA_SETTINGS_MAX_ENTRIES 64u

typedef struct bsx_lua_setting_entry_v1 {
    char section[64];
    char key[64];
    char value[192];
} bsx_lua_setting_entry_v1;

typedef struct bsx_lua_settings_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    uint32_t (*list_entries)(void* context, const char* folder,
                             bsx_lua_setting_entry_v1* out, uint32_t capacity);
    int32_t (*set_entry)(void* context, const char* folder,
                         const char* section, const char* key, const char* value);
} bsx_lua_settings_service_v1;

/* get_service("BSX.Lua.Toast/1"). Thread-safe bounded corner toast notifications.
 * snapshot prunes expired entries, copies up to capacity active toasts (with
 * remaining_ms > 0), and returns the total active toast count. */
#define BSX_LUA_TOAST_SERVICE "BSX.Lua.Toast/1"
#define BSX_LUA_TOAST_VERSION 1u
#define BSX_LUA_TOAST_MAX_ACTIVE 8u
#define BSX_LUA_TOAST_MAX_TEXT 160u
enum bsx_lua_toast_level {
    BSX_LUA_TOAST_INFO = 0,
    BSX_LUA_TOAST_OK = 1,
    BSX_LUA_TOAST_WARN = 2
};
typedef struct bsx_lua_toast_v1 {
    uint64_t toast_id;
    uint32_t level;
    uint32_t remaining_ms;
    uint32_t duration_ms;
    char owner[64];
    char text[BSX_LUA_TOAST_MAX_TEXT];
} bsx_lua_toast_v1;
typedef struct bsx_lua_toast_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_toast_v1* out, size_t capacity);
} bsx_lua_toast_service_v1;

/* get_service("BSX.Lua.Draw/1"). Retained per-frame overlay 2D draw primitives
 * emitted by Lua scripts via bsx.draw.* and rendered via foreground ImDrawList. */
#define BSX_LUA_DRAW_SERVICE "BSX.Lua.Draw/1"
#define BSX_LUA_DRAW_VERSION 1u
#define BSX_LUA_DRAW_MAX_PRIMITIVES 256u
#define BSX_LUA_DRAW_MAX_TEXT 128u
enum bsx_lua_draw_kind {
    BSX_LUA_DRAW_LINE = 1,
    BSX_LUA_DRAW_RECT = 2,
    BSX_LUA_DRAW_CIRCLE = 3,
    BSX_LUA_DRAW_TEXT = 4,
    BSX_LUA_DRAW_TRIANGLE = 5,
    BSX_LUA_DRAW_IMAGE = 6
};
typedef struct bsx_lua_draw_primitive_v1 {
    uint32_t kind;
    uint32_t color;
    uint8_t filled;
    uint8_t reserved[3];
    float x1, y1, x2, y2;
    float radius, thickness;
    char owner[64];
    char text[BSX_LUA_DRAW_MAX_TEXT];
} bsx_lua_draw_primitive_v1;
typedef struct bsx_lua_draw_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_draw_primitive_v1* out, size_t capacity);
    void (*set_viewport)(void* context, float width, float height);
} bsx_lua_draw_service_v1;

/* get_service("BSX.Lua.Draw/2"). Raises primitive cap to 512 and adds font_scale. */
#define BSX_LUA_DRAW_SERVICE_V2 "BSX.Lua.Draw/2"
#define BSX_LUA_DRAW_V2_VERSION 2u
#define BSX_LUA_DRAW_V2_MAX_PRIMITIVES 512u

typedef struct bsx_lua_draw_primitive_v2 {
    uint32_t kind;
    uint32_t color;
    uint8_t filled;
    uint8_t reserved[3];
    float x1, y1, x2, y2;
    float radius, thickness, font_scale;
    uint32_t pad;
    char owner[64];
    char text[BSX_LUA_DRAW_MAX_TEXT];
} bsx_lua_draw_primitive_v2;

typedef struct bsx_lua_draw_service_v2 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_draw_primitive_v2* out, size_t capacity);
    void (*set_viewport)(void* context, float width, float height);
} bsx_lua_draw_service_v2;

/* get_service("BSX.Lua.Draw/3"). Raises primitive cap to 1024 and adds
 * triangle vertices (x3, y3) plus image texture_id (paired with BSX.Lua.Textures/1). */
#define BSX_LUA_DRAW_SERVICE_V3 "BSX.Lua.Draw/3"
#define BSX_LUA_DRAW_V3_VERSION 3u
#define BSX_LUA_DRAW_V3_MAX_PRIMITIVES 1024u

typedef struct bsx_lua_draw_primitive_v3 {
    uint32_t kind;
    uint32_t color;
    uint8_t filled;
    uint8_t reserved[3];
    float x1, y1, x2, y2, x3, y3;
    float radius, thickness, font_scale;
    uint32_t pad;
    uint64_t texture_id;
    char owner[64];
    char text[BSX_LUA_DRAW_MAX_TEXT];
} bsx_lua_draw_primitive_v3;

typedef struct bsx_lua_draw_service_v3 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_draw_primitive_v3* out, size_t capacity);
    void (*set_viewport)(void* context, float width, float height);
} bsx_lua_draw_service_v3;

/* get_service("BSX.Lua.Textures/1"). Copies decoded RGBA8 pixels for texture_id
 * registered via bsx.draw.image(...) into out_rgba8 (width * height * 4 bytes). */
#define BSX_LUA_TEXTURES_SERVICE "BSX.Lua.Textures/1"
#define BSX_LUA_TEXTURES_VERSION 1u
#define BSX_LUA_TEXTURE_MAX_DIM 512u

typedef struct bsx_lua_textures_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    int (*copy_texture)(void* context, uint64_t texture_id,
                        uint32_t* out_width, uint32_t* out_height,
                        uint8_t* out_rgba8, size_t out_capacity,
                        size_t* out_bytes);
} bsx_lua_textures_service_v1;

/* get_service("BSX.Lua.Approval/1"). Lists scripts waiting for [Changes]
 * SHA-256 approval and lets BSX Overlay approve + reload Changes scripts
 * with one click (Native scripts remain manual INI approval only). */
#define BSX_LUA_APPROVAL_SERVICE "BSX.Lua.Approval/1"
#define BSX_LUA_APPROVAL_VERSION 1u
#define BSX_LUA_APPROVAL_MAX_SCRIPTS 64u
typedef struct bsx_lua_pending_approval_v1 {
    char folder[64];
    char name[128];
    char sha256[65];
    uint8_t changes;
    uint8_t native;
    uint8_t reserved[2];
} bsx_lua_pending_approval_v1;
typedef struct bsx_lua_approval_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*list_pending)(void* context, bsx_lua_pending_approval_v1* out, size_t capacity);
    int32_t (*approve_and_reload)(void* context, const char* folder,
                                  char* error_utf8, size_t error_capacity);
} bsx_lua_approval_service_v1;

/* get_service("BSX.Lua.Approval/2"). Extends Approval/1 with required capability
 * detection and atomic consent updates (ServerCommands, SnapshotProvider, CoSave)
 * without manual INI edits. Native scripts remain manual INI approval only. */
#define BSX_LUA_APPROVAL_SERVICE_V2 "BSX.Lua.Approval/2"
#define BSX_LUA_APPROVAL_V2_VERSION 2u
#define BSX_LUA_CAP_SERVER_COMMANDS   (1u << 0)
#define BSX_LUA_CAP_SNAPSHOT_PROVIDER (1u << 1)
#define BSX_LUA_CAP_COSAVE            (1u << 2)
#define BSX_LUA_CAP_UNCHECKED_BUILD   (1u << 3)
typedef struct bsx_lua_pending_approval_v2 {
    char folder[64];
    char name[128];
    char sha256[65];
    uint8_t changes;
    uint8_t native;
    uint8_t approved_hash;
    uint8_t reserved;
    uint32_t missing_caps_mask;
    char summary[160];
} bsx_lua_pending_approval_v2;
typedef struct bsx_lua_approval_service_v2 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*list_pending)(void* context, bsx_lua_pending_approval_v2* out, size_t capacity);
    int32_t (*approve_and_enable_caps)(void* context, const char* folder,
                                       uint32_t enable_caps_mask,
                                       uint8_t* out_restart_required,
                                       char* error_utf8, size_t error_capacity);
} bsx_lua_approval_service_v2;

/* get_service("BSX.Overlay.State/1") and get_service("BSX.ExternalMenu.State/1").
 * BSX.Overlay.State/1 is provided by BSX.Overlay. BSX.ExternalMenu.State/1 is
 * provided by an external mod-menu bridge plugin in BSX/plugins via the
 * built-in "BSX.ExternalMenu.Host/1" service in bsx/include/bsx/external_menu.h
 * (or raw bsx_interface.register_service as a fallback; BSX.asi's bsx_get_service
 * is read-only lookup). BSX.Lua queries BSX.ExternalMenu.State/1 dynamically so
 * game.input.set_capture auto-releases and bsx.ui.mouse().external_menu_open
 * reports when an external menu is open. */
#define BSX_OVERLAY_STATE_SERVICE_V1 "BSX.Overlay.State/1"
#ifndef BSX_EXTERNAL_MENU_STATE_SERVICE_V1
#define BSX_EXTERNAL_MENU_STATE_SERVICE_V1 "BSX.ExternalMenu.State/1"
#endif
#ifndef BSX_OVERLAY_STATE_VERSION
#define BSX_OVERLAY_STATE_VERSION 1u
#endif
#ifndef BSX_OVERLAY_STATE_SERVICE_V1_DEFINED
#define BSX_OVERLAY_STATE_SERVICE_V1_DEFINED
typedef struct bsx_overlay_state_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    uint8_t (*is_open)(void* context);
} bsx_overlay_state_service_v1;
#endif

#define BSX_OVERLAY_STATE_SERVICE_V2 "BSX.Overlay.State/2"
#define BSX_OVERLAY_STATE_V2_VERSION 2u
typedef struct bsx_overlay_state_service_v2 {
    uint32_t struct_size, api_version;
    void* context;
    uint8_t (*is_open)(void* context);
    uint8_t (*is_ui_hovered)(void* context);
    void (*mouse_state)(void* context, float* out_x, float* out_y, uint8_t* out_buttons);
} bsx_overlay_state_service_v2;

/* get_service("BSX.Lua.Conflicts/1"). Inspects shared game hook channels and
 * sets or clears persistent per-(channel, script_id) priority/mute overrides
 * stored in BSX/lua_overrides.ini. */
#define BSX_LUA_CONFLICTS_SERVICE_V1 "BSX.Lua.Conflicts/1"
#define BSX_LUA_CONFLICTS_V1_VERSION 1u
typedef struct bsx_lua_conflicts_service_v1 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot_json)(void* context, char* out_utf8, size_t capacity);
    int32_t (*set_hook_override)(void* context, const char* channel, const char* script_id,
                                 uint8_t has_priority, int32_t priority,
                                 uint8_t has_muted, uint8_t muted,
                                 char* error_utf8, size_t error_capacity);
    int32_t (*clear_overrides)(void* context, char* error_utf8, size_t error_capacity);
} bsx_lua_conflicts_service_v1;

/* get_service("BSX.Lua.Draw/4"). Raises primitive cap to 4096 and adds
 * font_id and native text_style (shadow/outline/heavy) on draw text primitives. */
#define BSX_LUA_DRAW_SERVICE_V4 "BSX.Lua.Draw/4"
#define BSX_LUA_DRAW_V4_VERSION 4u
#define BSX_LUA_DRAW_V4_MAX_PRIMITIVES 4096u
#define BSX_LUA_FONT_DEFAULT 0u
#define BSX_LUA_FONT_SANS 1u
#define BSX_LUA_FONT_BOLD 2u
#define BSX_LUA_FONT_IMPACT 3u
#define BSX_LUA_FONT_SERIF 4u
#define BSX_LUA_FONT_MONO 5u
#define BSX_LUA_FONT_CONDENSED 6u
#define BSX_LUA_FONT_BLACK 7u
#define BSX_LUA_FONT_FANTASY 8u
#define BSX_LUA_FONT_CINEMATIC 9u
#define BSX_LUA_FONT_GOTHIC 10u
#define BSX_LUA_FONT_TACTICAL 11u
#define BSX_LUA_FONT_DISPLAY 12u
#define BSX_LUA_FONT_MEDIEVAL 13u
#define BSX_LUA_FONT_WIDE 14u
#define BSX_LUA_FONT_CLEAN 15u
#define BSX_LUA_FONT_CUSTOM 16u
#define BSX_LUA_FONT_COUNT 17u
#define BSX_LUA_TEXT_STYLE_NONE 0u
#define BSX_LUA_TEXT_STYLE_SHADOW 1u
#define BSX_LUA_TEXT_STYLE_OUTLINE 2u
#define BSX_LUA_TEXT_STYLE_HEAVY_OUTLINE 3u

typedef struct bsx_lua_draw_primitive_v4 {
    uint32_t kind;
    uint32_t color;
    uint8_t filled;
    uint8_t font_id;
    uint8_t text_style;
    uint8_t reserved;
    float x1, y1, x2, y2, x3, y3;
    float radius, thickness, font_scale;
    uint32_t pad;
    uint64_t texture_id;
    char owner[64];
    char text[BSX_LUA_DRAW_MAX_TEXT];
} bsx_lua_draw_primitive_v4;

typedef struct bsx_lua_draw_service_v4 {
    uint32_t struct_size, api_version;
    void* context;
    size_t (*snapshot)(void* context, bsx_lua_draw_primitive_v4* out, size_t capacity);
    void (*set_viewport)(void* context, float width, float height);
} bsx_lua_draw_service_v4;

/* get_service("BSX.Lua.Bus/1"). Thread-safe bidirectional JSON bridge between
 * native C/C++ plugins or .asi mods (via bsx_get_service or bsx->get_service)
 * and Lua bsx.bus. Callable from any thread.
 * - topic_utf8: 1..64 ASCII chars from [A-Za-z0-9._:-].
 * - topic_filter_utf8: exact topic or "<prefix>.*" (prefix non-empty, <= 64 total).
 * - emit_json: json_utf8 == NULL && json_len == 0 emits nil/null; non-NULL must
 *   be valid UTF-8 JSON (<= 65536 bytes). Delivers to Lua subscribers on FRAME
 *   and fans out to matching native subscriptions.
 * - poll: copies the oldest queued message if both buffers fit (including NUL).
 *   When either buffer is too small or NULL, writes required JSON bytes (incl.
 *   NUL) to *out_json_bytes and returns BSX_LUA_BUS_TOO_SMALL without popping. */
#define BSX_LUA_BUS_SERVICE_V1 "BSX.Lua.Bus/1"
#define BSX_LUA_BUS_V1_VERSION 1u
#define BSX_LUA_BUS_MAX_TOPIC 64u
#define BSX_LUA_BUS_MAX_JSON_BYTES 65536u
#define BSX_LUA_BUS_MAX_SUBSCRIPTIONS 64u
#define BSX_LUA_BUS_MAX_PENDING_PER_SUB 64u

enum bsx_lua_bus_status {
    BSX_LUA_BUS_OK = 0,
    BSX_LUA_BUS_EMPTY = 1,
    BSX_LUA_BUS_TOO_SMALL = 2,
    BSX_LUA_BUS_INVALID = 3,
    BSX_LUA_BUS_FULL = 4,
    BSX_LUA_BUS_NOT_FOUND = 5,
    BSX_LUA_BUS_UNAVAILABLE = 6
};

typedef struct bsx_lua_bus_service_v1 {
    uint32_t struct_size;
    uint32_t api_version;
    void* context;
    int32_t (*emit_json)(void* context, const char* topic_utf8,
                         const char* json_utf8, size_t json_len);
    int32_t (*subscribe)(void* context, const char* topic_filter_utf8,
                         uint64_t* out_subscription_id);
    int32_t (*unsubscribe)(void* context, uint64_t subscription_id);
    int32_t (*poll)(void* context, uint64_t subscription_id,
                    char* out_topic_utf8, size_t topic_capacity,
                    char* out_json_utf8, size_t json_capacity,
                    size_t* out_json_bytes, uint64_t* out_dropped);
} bsx_lua_bus_service_v1;
