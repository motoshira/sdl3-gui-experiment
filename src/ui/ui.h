#ifndef UI_UI_H
#define UI_UI_H

#include "gfx/canvas.h"
#include "gfx/text.h"
#include "ui/theme.h"
#include "util/arena.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UI_MAX_NODES 1024
#define UI_MAX_STACK 64
#define UI_MAX_STATES 512
#define UI_STR_ARENA_CAP 32768 /* Initial chunk capacity for per-frame string arena */
#define UI_DATA_ARENA_CAP 16384 /* Initial chunk capacity for per-frame data arena */
#define UI_MAX_OVERLAYS 32
#define UI_MAX_KEYS 16
#define UI_TEXT_INPUT_CAP 256
#define UI_IME_PREEDIT_CAP 256

typedef enum {
    UI_DIR_COL = 0,
    UI_DIR_ROW = 1
} UiDir;

typedef enum {
    UI_SIZE_FIT = 0,
    UI_SIZE_FIXED = 1,
    UI_SIZE_GROW = 2
} UiSizeKind;

typedef struct {
    UiSizeKind kind;
    float value; /* px for FIXED, weight for GROW */
    float min_val;
} UiSize;

static inline UiSize ui_fit(void) { return (UiSize){UI_SIZE_FIT, 0.0f, 0.0f}; }
static inline UiSize ui_px(float px) { return (UiSize){UI_SIZE_FIXED, px, 0.0f}; }
static inline UiSize ui_grow(float weight) { return (UiSize){UI_SIZE_GROW, weight > 0.0f ? weight : 1.0f, 0.0f}; }
static inline UiSize ui_grow_min(float weight, float min_px) {
    return (UiSize){UI_SIZE_GROW, weight > 0.0f ? weight : 1.0f, min_px};
}

typedef enum {
    UI_ALIGN_START = 0,
    UI_ALIGN_CENTER = 1,
    UI_ALIGN_END = 2,
    UI_ALIGN_STRETCH = 3
} UiAlign;

typedef struct {
    float l, t, r, b;
} UiPad;

static inline UiPad ui_pad_all(float p) { return (UiPad){p, p, p, p}; }
static inline UiPad ui_pad_xy(float x, float y) { return (UiPad){x, y, x, y}; }
static inline UiPad ui_pad_ltrb(float l, float t, float r, float b) { return (UiPad){l, t, r, b}; }

typedef enum {
    UI_BTN_PRIMARY = 0,
    UI_BTN_SECONDARY = 1,
    UI_BTN_GHOST = 2,
    UI_BTN_NAV = 3
} UiButtonKind;

typedef struct {
    UiDir dir;
    UiSize w;
    UiSize h;
    UiPad pad;
    float gap;
    UiAlign cross_align;
    Color bg;
    Color border;
    float border_w;
    float radius;
    float shadow_elevation;
    bool scroll_y;
    const char *id; /* Required when scroll_y is true */
} UiBoxSpec;

typedef enum {
    UI_KEY_NONE = 0,
    UI_KEY_LEFT,
    UI_KEY_RIGHT,
    UI_KEY_UP,
    UI_KEY_DOWN,
    UI_KEY_HOME,
    UI_KEY_END,
    UI_KEY_BACKSPACE,
    UI_KEY_DELETE,
    UI_KEY_ENTER,
    UI_KEY_ESCAPE,
    UI_KEY_TAB,
    UI_KEY_A,
    UI_KEY_C,
    UI_KEY_V,
    UI_KEY_X
} UiKey;

typedef enum {
    UI_MOD_SHIFT = 1u << 0,
    UI_MOD_CTRL = 1u << 1,
    UI_MOD_ALT = 1u << 2,
    UI_MOD_GUI = 1u << 3,
    UI_MOD_PRIMARY = 1u << 4
} UiKeyMod;

typedef struct {
    UiKey key;
    uint32_t mods;
} UiKeyEvent;

typedef struct {
    float mouse_x;
    float mouse_y;
    bool mouse_inside;
    bool mouse_down;
    bool mouse_pressed;
    bool mouse_released;
    int mouse_clicks;
    float wheel_y; /* Positive scrolls down */
    float dt;
    float viewport_w;
    float viewport_h;
    float dpi_scale;

    UiKeyEvent keys[UI_MAX_KEYS];
    int key_count;
    char text_input[UI_TEXT_INPUT_CAP];
    bool ime_editing;
    char ime_text[UI_IME_PREEDIT_CAP];
    int ime_start;
    int ime_length;
} UiInput;

typedef struct {
    uint64_t id;
    SDL_FRect rect;
    SDL_FRect clip;
    float hover_t;
    float active_t;
    float value_t;
    float scroll_x;
    float scroll_y;
    float scroll_target_y;
    float content_h;
    int caret;
    int sel_anchor;
    float blink_t;
    float preferred_x;
    bool dragging;
    uint64_t last_frame;
    bool initialized;
} UiWidgetState;

typedef struct {
    FontRole font_role;
    float font_size;
    const char *placeholder;
    UiSize w;
    UiSize h;
    bool multiline;
    size_t max_bytes;
} UiTextInputSpec;

typedef struct UiNode UiNode;
typedef struct Ui Ui;

typedef void (*UiCustomDrawFn)(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user);
typedef void (*UiOverlayFn)(Ui *ui, void *user);

typedef struct {
    UiOverlayFn fn;
    void *user;
} UiOverlayItem;

struct Ui {
    Canvas *cv;
    TextEngine *te;
    UiTheme theme;
    UiInput in;
    bool shadows_enabled;
    bool want_pointer_cursor;
    bool want_text_cursor;
    bool want_text_input;
    bool wheel_consumed;
    uint64_t focused_id;
    bool focus_seen_this_frame;
    uint64_t open_dropdown_id;
    SDL_FRect active_overlay_rect;
    bool active_overlay_valid;
    SDL_FRect ime_rect;
    float ime_cursor_x;
    uint64_t frame;

    UiNode *nodes;
    int node_count;
    int parent_stack[UI_MAX_STACK];
    int parent_depth;

    uint64_t id_stack[UI_MAX_STACK];
    int id_depth;

    UiWidgetState states[UI_MAX_STATES];

    Arena str_arena;
    Arena data_arena;

    UiOverlayItem overlays[UI_MAX_OVERLAYS];
    int overlay_count;
};

bool ui_init(Ui *ui, Canvas *cv, TextEngine *te);
void ui_free(Ui *ui);

void ui_begin(Ui *ui, const UiInput *in, const UiTheme *theme, bool shadows_enabled);
void ui_end(Ui *ui);

void ui_push_id(Ui *ui, const char *scope);
void ui_pop_id(Ui *ui);

/* Containers */
void ui_box_begin(Ui *ui, const UiBoxSpec *spec);
void ui_box_end(Ui *ui);

void ui_row_begin(Ui *ui, UiSize w, UiSize h, float gap, UiAlign cross_align);
void ui_col_begin(Ui *ui, UiSize w, UiSize h, float gap, UiAlign cross_align);
void ui_card_begin(Ui *ui, UiSize w, UiSize h);
void ui_scroll_begin(Ui *ui, const char *id, UiSize w, UiSize h, UiPad pad, float gap);

/* Leaf widgets */
void ui_spacer(Ui *ui, UiSize w, UiSize h);
void ui_divider(Ui *ui, bool vertical);
void ui_label(Ui *ui, FontRole role, float size_dp, Color color, bool wrap, const char *text);
void ui_badge(Ui *ui, const char *text, Color bg, Color fg, bool with_dot, Color dot_color);
void ui_progress(Ui *ui, float ratio, float height_dp, Color fill_color);

/* Interactive widgets (return true when triggered) */
bool ui_button(Ui *ui, const char *id, const char *label, UiButtonKind kind, bool selected, const char *shortcut, UiSize w);
bool ui_toggle(Ui *ui, const char *id, const char *label, const char *description, bool value);
bool ui_text_input(Ui *ui, const char *id, const UiTextInputSpec *spec, const char *value, char *out_buf, size_t out_cap);
bool ui_dropdown(Ui *ui, const char *id, const char *const *items, int count, int *in_out_selected, UiSize w);

/* Custom drawing & deferred overlay (Z-layer) helpers */
UiWidgetState *ui_get_state(Ui *ui, const char *id);
UiWidgetState *ui_custom(Ui *ui, const char *id, UiSize w, UiSize h, UiCustomDrawFn fn, const void *data, size_t data_size);
bool ui_state_hovered(const Ui *ui, const UiWidgetState *st);
void ui_consume_wheel(Ui *ui);

void ui_overlay_push(Ui *ui, UiOverlayFn fn, const void *data, size_t data_size);
void ui_tooltip_draw(Ui *ui, float anchor_x, float anchor_y, const char *title,
                     const char *const *lines, const Color *dots, int line_count);

bool ui_has_focus(const Ui *ui);
bool ui_is_focused(const Ui *ui, const char *id);

#endif
