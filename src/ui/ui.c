#include "ui/ui.h"
#include "util/utf8.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    UI_NODE_BOX = 0,
    UI_NODE_TEXT,
    UI_NODE_BUTTON,
    UI_NODE_TOGGLE,
    UI_NODE_BADGE,
    UI_NODE_DIVIDER,
    UI_NODE_SPACER,
    UI_NODE_PROGRESS,
    UI_NODE_TEXT_INPUT
} UiNodeKind;

struct UiNode {
    UiNodeKind kind;
    int parent;
    int first_child;
    int last_child;
    int next_sibling;

    UiDir dir;
    UiSize w;
    UiSize h;
    UiPad pad;
    float gap;
    UiAlign cross_align;

    /* Layout results */
    float pref_w;
    float pref_h;
    SDL_FRect rect;

    /* Common visual properties */
    Color bg;
    Color fg;
    Color border;
    Color accent;
    float border_w;
    float radius;
    float shadow_elevation;
    bool scroll_y;
    uint64_t state_id;

    /* Kind-specific payload */
    const char *text;
    const char *subtext;
    const char *shortcut;
    FontRole font_role;
    float font_size;
    bool wrap;
    bool selected;
    bool flag;
    float ratio;
    UiButtonKind btn_kind;
};

static uint64_t fnv1a_extend(uint64_t h, const char *s) {
    if (!s) return h;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint64_t)(*p);
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t ui_make_id(const Ui *ui, const char *local) {
    uint64_t base = (ui->id_depth > 0) ? ui->id_stack[ui->id_depth - 1] : 14695981039346656037ULL;
    base ^= 0xFFu;
    base *= 1099511628211ULL;
    return fnv1a_extend(base, local ? local : "");
}

static const char *ui_intern_str(Ui *ui, const char *s) {
    if (!s) return "";
    size_t len = strlen(s) + 1;
    if (ui->str_used + len > UI_STR_ARENA_CAP) return "";
    char *dst = ui->str_arena + ui->str_used;
    memcpy(dst, s, len);
    ui->str_used += len;
    return dst;
}

static UiWidgetState *find_state(Ui *ui, uint64_t id, bool create) {
    if (id == 0) id = 1;
    uint32_t mask = UI_MAX_STATES - 1;
    uint32_t idx = (uint32_t)(id & mask);
    int first_free = -1;
    int oldest = -1;
    uint64_t oldest_frame = UINT64_MAX;

    for (uint32_t step = 0; step < UI_MAX_STATES; step++) {
        uint32_t slot = (idx + step) & mask;
        UiWidgetState *st = &ui->states[slot];
        if (st->id == id) {
            st->last_frame = ui->frame;
            return st;
        }
        if (st->id == 0) {
            if (first_free < 0) first_free = (int)slot;
            break;
        }
        if (st->last_frame < oldest_frame) {
            oldest_frame = st->last_frame;
            oldest = (int)slot;
        }
    }
    if (!create) return NULL;
    int target = (first_free >= 0) ? first_free : oldest;
    if (target < 0) return NULL;
    UiWidgetState *st = &ui->states[target];
    *st = (UiWidgetState){.id = id, .last_frame = ui->frame};
    return st;
}

static bool point_in_rect(float x, float y, SDL_FRect r) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static bool hit_state(const Ui *ui, const UiWidgetState *st) {
    if (!st || !st->initialized || !ui->in.mouse_inside) return false;
    if (st->rect.w <= 0.0f || st->rect.h <= 0.0f) return false;
    if (!point_in_rect(ui->in.mouse_x, ui->in.mouse_y, st->rect)) return false;
    if (st->clip.w > 0.0f && st->clip.h > 0.0f && !point_in_rect(ui->in.mouse_x, ui->in.mouse_y, st->clip)) {
        return false;
    }
    return true;
}

static float smooth_step(float cur, float target, float dt, float speed) {
    if (dt <= 0.0f) return target;
    float k = 1.0f - expf(-dt * speed);
    return cur + (target - cur) * k;
}

static int alloc_node(Ui *ui, UiNodeKind kind) {
    if (ui->node_count >= UI_MAX_NODES) return -1;
    int idx = ui->node_count++;
    UiNode *n = &ui->nodes[idx];
    *n = (UiNode){
        .kind = kind,
        .parent = (ui->parent_depth > 0) ? ui->parent_stack[ui->parent_depth - 1] : -1,
        .first_child = -1,
        .last_child = -1,
        .next_sibling = -1,
        .w = ui_fit(),
        .h = ui_fit(),
        .cross_align = UI_ALIGN_STRETCH
    };

    if (n->parent >= 0) {
        UiNode *p = &ui->nodes[n->parent];
        if (p->first_child < 0) {
            p->first_child = idx;
            p->last_child = idx;
        } else {
            ui->nodes[p->last_child].next_sibling = idx;
            p->last_child = idx;
        }
    }
    return idx;
}

bool ui_init(Ui *ui, Canvas *cv, TextEngine *te) {
    memset(ui, 0, sizeof *ui);
    ui->cv = cv;
    ui->te = te;
    ui->nodes = malloc(sizeof(UiNode) * UI_MAX_NODES);
    return ui->nodes != NULL;
}

void ui_free(Ui *ui) {
    free(ui->nodes);
    ui->nodes = NULL;
}

void ui_begin(Ui *ui, const UiInput *in, const UiTheme *theme, bool shadows_enabled) {
    ui->in = *in;
    ui->theme = *theme;
    ui->shadows_enabled = shadows_enabled;
    ui->want_pointer_cursor = false;
    ui->want_text_cursor = false;
    ui->want_text_input = false;
    ui->focus_seen_this_frame = false;
    ui->frame++;
    ui->node_count = 0;
    ui->parent_depth = 0;
    ui->id_depth = 0;
    ui->str_used = 0;

    text_set_scale(ui->te, in->dpi_scale);
    text_begin_frame(ui->te);
    cv_begin(ui->cv, in->dpi_scale);
    cv_clear(ui->cv, theme->bg);

    /* Root container covers the entire viewport */
    int root = alloc_node(ui, UI_NODE_BOX);
    if (root >= 0) {
        UiNode *r = &ui->nodes[root];
        r->dir = UI_DIR_COL;
        r->w = ui_px(in->viewport_w);
        r->h = ui_px(in->viewport_h);
        r->cross_align = UI_ALIGN_STRETCH;
        ui->parent_stack[ui->parent_depth++] = root;
    }
}

void ui_push_id(Ui *ui, const char *scope) {
    if (ui->id_depth >= UI_MAX_STACK) return;
    ui->id_stack[ui->id_depth++] = ui_make_id(ui, scope);
}

void ui_pop_id(Ui *ui) {
    if (ui->id_depth > 0) ui->id_depth--;
}

void ui_box_begin(Ui *ui, const UiBoxSpec *spec) {
    int idx = alloc_node(ui, UI_NODE_BOX);
    if (idx < 0) return;
    UiNode *n = &ui->nodes[idx];
    n->dir = spec->dir;
    n->w = spec->w;
    n->h = spec->h;
    n->pad = spec->pad;
    n->gap = spec->gap;
    n->cross_align = spec->cross_align;
    n->bg = spec->bg;
    n->border = spec->border;
    n->border_w = spec->border_w;
    n->radius = spec->radius;
    n->shadow_elevation = spec->shadow_elevation;
    n->scroll_y = spec->scroll_y;
    if (spec->scroll_y && spec->id) {
        n->state_id = ui_make_id(ui, spec->id);
        UiWidgetState *st = find_state(ui, n->state_id, true);
        if (st && hit_state(ui, st) && fabsf(ui->in.wheel_y) > 0.001f) {
            st->scroll_target_y += ui->in.wheel_y * 42.0f;
        }
    }
    if (ui->parent_depth < UI_MAX_STACK) {
        ui->parent_stack[ui->parent_depth++] = idx;
    }
}

void ui_box_end(Ui *ui) {
    if (ui->parent_depth > 1) ui->parent_depth--;
}

void ui_row_begin(Ui *ui, UiSize w, UiSize h, float gap, UiAlign cross_align) {
    UiBoxSpec spec = {
        .dir = UI_DIR_ROW,
        .w = w,
        .h = h,
        .gap = gap,
        .cross_align = cross_align
    };
    ui_box_begin(ui, &spec);
}

void ui_col_begin(Ui *ui, UiSize w, UiSize h, float gap, UiAlign cross_align) {
    UiBoxSpec spec = {
        .dir = UI_DIR_COL,
        .w = w,
        .h = h,
        .gap = gap,
        .cross_align = cross_align
    };
    ui_box_begin(ui, &spec);
}

void ui_card_begin(Ui *ui, UiSize w, UiSize h) {
    UiBoxSpec spec = {
        .dir = UI_DIR_COL,
        .w = w,
        .h = h,
        .pad = ui_pad_all(ui->theme.pad_card),
        .gap = ui->theme.gap_md,
        .cross_align = UI_ALIGN_STRETCH,
        .bg = ui->theme.surface,
        .border = ui->theme.border,
        .border_w = 1.0f,
        .radius = ui->theme.radius_md,
        .shadow_elevation = ui->shadows_enabled ? 6.0f : 0.0f
    };
    ui_box_begin(ui, &spec);
}

void ui_scroll_begin(Ui *ui, const char *id, UiSize w, UiSize h, UiPad pad, float gap) {
    UiBoxSpec spec = {
        .dir = UI_DIR_COL,
        .w = w,
        .h = h,
        .pad = pad,
        .gap = gap,
        .cross_align = UI_ALIGN_STRETCH,
        .scroll_y = true,
        .id = id
    };
    ui_box_begin(ui, &spec);
}

void ui_spacer(Ui *ui, UiSize w, UiSize h) {
    int idx = alloc_node(ui, UI_NODE_SPACER);
    if (idx < 0) return;
    ui->nodes[idx].w = w;
    ui->nodes[idx].h = h;
}

void ui_divider(Ui *ui, bool vertical) {
    int idx = alloc_node(ui, UI_NODE_DIVIDER);
    if (idx < 0) return;
    UiNode *n = &ui->nodes[idx];
    n->flag = vertical;
    n->w = vertical ? ui_px(1.0f) : ui_grow(1.0f);
    n->h = vertical ? ui_grow(1.0f) : ui_px(1.0f);
    n->bg = ui->theme.border;
}

void ui_label(Ui *ui, FontRole role, float size_dp, Color color, bool wrap, const char *text) {
    int idx = alloc_node(ui, UI_NODE_TEXT);
    if (idx < 0) return;
    UiNode *n = &ui->nodes[idx];
    n->font_role = role;
    n->font_size = size_dp;
    n->fg = color;
    n->wrap = wrap;
    n->text = ui_intern_str(ui, text);
    n->w = wrap ? ui_grow(1.0f) : ui_fit();
    n->h = ui_fit();
}

void ui_badge(Ui *ui, const char *text, Color bg, Color fg, bool with_dot, Color dot_color) {
    int idx = alloc_node(ui, UI_NODE_BADGE);
    if (idx < 0) return;
    UiNode *n = &ui->nodes[idx];
    n->text = ui_intern_str(ui, text);
    n->bg = bg;
    n->fg = fg;
    n->flag = with_dot;
    n->accent = dot_color;
    n->font_role = FONT_MONO;
    n->font_size = 11.0f;
    n->w = ui_fit();
    n->h = ui_px(22.0f);
}

void ui_progress(Ui *ui, float ratio, float height_dp, Color fill_color) {
    int idx = alloc_node(ui, UI_NODE_PROGRESS);
    if (idx < 0) return;
    UiNode *n = &ui->nodes[idx];
    n->ratio = SDL_clamp(ratio, 0.0f, 1.0f);
    n->w = ui_grow(1.0f);
    n->h = ui_px(height_dp > 0.0f ? height_dp : 6.0f);
    n->bg = ui->theme.surface_alt;
    n->accent = fill_color;
}

bool ui_button(Ui *ui, const char *id, const char *label, UiButtonKind kind, bool selected, const char *shortcut, UiSize w) {
    uint64_t sid = ui_make_id(ui, id);
    UiWidgetState *st = find_state(ui, sid, true);
    bool hovered = hit_state(ui, st);
    bool clicked = false;

    if (st) {
        if (hovered) ui->want_pointer_cursor = true;
        bool active = hovered && ui->in.mouse_down;
        if (hovered && ui->in.mouse_released) clicked = true;
        st->hover_t = smooth_step(st->hover_t, hovered ? 1.0f : 0.0f, ui->in.dt, 18.0f);
        st->active_t = smooth_step(st->active_t, active ? 1.0f : 0.0f, ui->in.dt, 24.0f);
    }

    int idx = alloc_node(ui, UI_NODE_BUTTON);
    if (idx < 0) return clicked;
    UiNode *n = &ui->nodes[idx];
    n->state_id = sid;
    n->text = ui_intern_str(ui, label);
    n->shortcut = shortcut ? ui_intern_str(ui, shortcut) : NULL;
    n->btn_kind = kind;
    n->selected = selected;
    n->w = w;
    n->h = ui_px(kind == UI_BTN_NAV ? (ui->theme.compact ? 32.0f : 36.0f) : (ui->theme.compact ? 30.0f : 34.0f));
    return clicked;
}

bool ui_toggle(Ui *ui, const char *id, const char *label, const char *description, bool value) {
    uint64_t sid = ui_make_id(ui, id);
    UiWidgetState *st = find_state(ui, sid, true);
    bool hovered = hit_state(ui, st);
    bool toggled = false;

    if (st) {
        if (hovered) ui->want_pointer_cursor = true;
        if (hovered && ui->in.mouse_released) toggled = true;
        st->hover_t = smooth_step(st->hover_t, hovered ? 1.0f : 0.0f, ui->in.dt, 18.0f);
        float target = value ? 1.0f : 0.0f;
        st->value_t = st->initialized ? smooth_step(st->value_t, target, ui->in.dt, 20.0f) : target;
    }

    int idx = alloc_node(ui, UI_NODE_TOGGLE);
    if (idx < 0) return toggled;
    UiNode *n = &ui->nodes[idx];
    n->state_id = sid;
    n->text = ui_intern_str(ui, label);
    n->subtext = description ? ui_intern_str(ui, description) : NULL;
    n->selected = value;
    n->w = ui_grow(1.0f);
    n->h = ui_fit();
    return toggled;
}

bool ui_has_focus(const Ui *ui) {
    return ui && ui->focused_id != 0;
}

bool ui_is_focused(const Ui *ui, const char *id) {
    if (!ui || ui->focused_id == 0) return false;
    return ui->focused_id == ui_make_id(ui, id);
}

static void text_buf_delete(char *buf, size_t *len, size_t start, size_t end) {
    if (start >= end || end > *len) return;
    memmove(buf + start, buf + end, *len - end + 1);
    *len -= (end - start);
}

static size_t text_buf_insert(char *buf, size_t *len, size_t cap, size_t pos, const char *ins, size_t ins_len, bool multiline) {
    if (!ins || ins_len == 0 || *len + 1 >= cap) return 0;
    if (pos > *len) pos = *len;

    char clean[2048];
    size_t c_len = 0;
    for (size_t i = 0; i < ins_len && c_len + 1 < sizeof clean; i++) {
        char ch = ins[i];
        if (ch == '\r') {
            if (i + 1 < ins_len && ins[i + 1] == '\n') i++;
            ch = multiline ? '\n' : ' ';
        } else if (ch == '\n' && !multiline) {
            ch = ' ';
        }
        clean[c_len++] = ch;
    }
    clean[c_len] = '\0';

    size_t avail = cap - 1 - *len;
    if (c_len > avail) {
        c_len = utf8_clamp_boundary(clean, c_len, avail);
    }
    if (c_len == 0) return 0;

    memmove(buf + pos + c_len, buf + pos, *len - pos + 1);
    memcpy(buf + pos, clean, c_len);
    *len += c_len;
    return c_len;
}

static void text_input_inner_metrics(const Ui *ui, const UiWidgetState *st, FontRole role, float font_size, bool multiline,
                                     float *out_tx, float *out_ty, float *out_wrap) {
    float pad_x = 12.0f;
    float pad_y = multiline ? 10.0f : 0.0f;
    float lh = text_line_height(ui->te, role, font_size);
    float inner_w = SDL_max(20.0f, st->rect.w - pad_x * 2.0f);
    *out_tx = st->rect.x + pad_x - (multiline ? 0.0f : st->scroll_x);
    *out_ty = multiline ? (st->rect.y + pad_y - st->scroll_y)
                        : (st->rect.y + (st->rect.h - lh) * 0.5f);
    *out_wrap = multiline ? inner_w : 0.0f;
}

bool ui_text_input(Ui *ui, const char *id, const UiTextInputSpec *spec, const char *value, char *out_buf, size_t out_cap) {
    uint64_t sid = ui_make_id(ui, id);
    UiWidgetState *st = find_state(ui, sid, true);
    bool hovered = hit_state(ui, st);
    bool changed = false;

    FontRole role = spec ? spec->font_role : FONT_UI;
    float font_size = (spec && spec->font_size > 0.0f) ? spec->font_size : 13.5f;
    bool multiline = spec ? spec->multiline : false;

    char buf[2048];
    const char *src = value ? value : "";
    snprintf(buf, sizeof buf, "%s", src);
    size_t len = strlen(buf);

    size_t max_cap = sizeof buf;
    if (out_cap > 0 && out_cap < max_cap) max_cap = out_cap;
    if (spec && spec->max_bytes > 0 && spec->max_bytes < max_cap) max_cap = spec->max_bytes;

    if (st) {
        if (!st->initialized) {
            st->caret = (int)len;
            st->sel_anchor = (int)len;
            st->preferred_x = -1.0f;
        }
        st->caret = (int)utf8_clamp_boundary(buf, len, (size_t)SDL_max(0, st->caret));
        st->sel_anchor = (int)utf8_clamp_boundary(buf, len, (size_t)SDL_max(0, st->sel_anchor));

        if (hovered) ui->want_text_cursor = true;
        st->hover_t = smooth_step(st->hover_t, hovered ? 1.0f : 0.0f, ui->in.dt, 18.0f);

        if (ui->in.mouse_pressed) {
            if (hovered) {
                ui->focused_id = sid;
                st->blink_t = 0.0f;
                st->preferred_x = -1.0f;
                float tx = 0.0f, ty = 0.0f, wrap_w = 0.0f;
                text_input_inner_metrics(ui, st, role, font_size, multiline, &tx, &ty, &wrap_w);
                int hit = text_hit_test(ui->te, role, font_size, buf, wrap_w, ui->in.mouse_x - tx, ui->in.mouse_y - ty);
                hit = (int)utf8_clamp_boundary(buf, len, (size_t)hit);

                if (ui->in.mouse_clicks >= 3) {
                    st->sel_anchor = 0;
                    st->caret = (int)len;
                    st->dragging = false;
                } else if (ui->in.mouse_clicks == 2) {
                    st->sel_anchor = (int)utf8_prev_word(buf, (size_t)hit);
                    st->caret = (int)utf8_next_word(buf, len, (size_t)hit);
                    st->dragging = false;
                } else {
                    st->caret = hit;
                    if (!(SDL_GetModState() & SDL_KMOD_SHIFT)) {
                        st->sel_anchor = hit;
                    }
                    st->dragging = true;
                }
            } else if (ui->focused_id == sid) {
                ui->focused_id = 0;
                st->dragging = false;
            }
        }

        if (st->dragging && ui->in.mouse_down && ui->focused_id == sid) {
            float tx = 0.0f, ty = 0.0f, wrap_w = 0.0f;
            text_input_inner_metrics(ui, st, role, font_size, multiline, &tx, &ty, &wrap_w);
            int hit = text_hit_test(ui->te, role, font_size, buf, wrap_w, ui->in.mouse_x - tx, ui->in.mouse_y - ty);
            st->caret = (int)utf8_clamp_boundary(buf, len, (size_t)hit);
            st->blink_t = 0.0f;
        } else if (!ui->in.mouse_down) {
            st->dragging = false;
        }

        if (multiline && hovered && fabsf(ui->in.wheel_y) > 0.001f) {
            st->scroll_y += ui->in.wheel_y * 32.0f;
            if (st->scroll_y < 0.0f) st->scroll_y = 0.0f;
        }
    }

    bool focused = (ui->focused_id == sid);
    if (focused && st) {
        ui->focus_seen_this_frame = true;
        st->blink_t += ui->in.dt;

        for (int i = 0; i < ui->in.key_count; i++) {
            UiKeyEvent ev = ui->in.keys[i];
            bool shift = (ev.mods & UI_MOD_SHIFT) != 0;
            bool primary = (ev.mods & UI_MOD_PRIMARY) != 0;
            bool word_mod = (ev.mods & (UI_MOD_ALT | UI_MOD_CTRL)) != 0;
            bool gui_mod = (ev.mods & UI_MOD_GUI) != 0;

            size_t s0 = (size_t)SDL_min(st->caret, st->sel_anchor);
            size_t s1 = (size_t)SDL_max(st->caret, st->sel_anchor);
            bool has_sel = (s0 != s1);

            switch (ev.key) {
            case UI_KEY_ESCAPE:
                ui->focused_id = 0;
                focused = false;
                break;

            case UI_KEY_LEFT:
                if (has_sel && !shift && !gui_mod && !word_mod) {
                    st->caret = (int)s0;
                } else if (gui_mod) {
                    st->caret = (int)utf8_line_start(buf, (size_t)st->caret);
                } else if (word_mod) {
                    st->caret = (int)utf8_prev_word(buf, (size_t)st->caret);
                } else {
                    st->caret = (int)utf8_prev_char(buf, (size_t)st->caret);
                }
                if (!shift) st->sel_anchor = st->caret;
                st->preferred_x = -1.0f;
                st->blink_t = 0.0f;
                break;

            case UI_KEY_RIGHT:
                if (has_sel && !shift && !gui_mod && !word_mod) {
                    st->caret = (int)s1;
                } else if (gui_mod) {
                    st->caret = (int)utf8_line_end(buf, len, (size_t)st->caret);
                } else if (word_mod) {
                    st->caret = (int)utf8_next_word(buf, len, (size_t)st->caret);
                } else {
                    st->caret = (int)utf8_next_char(buf, len, (size_t)st->caret);
                }
                if (!shift) st->sel_anchor = st->caret;
                st->preferred_x = -1.0f;
                st->blink_t = 0.0f;
                break;

            case UI_KEY_UP:
            case UI_KEY_DOWN:
                if (multiline) {
                    float inner_w = SDL_max(20.0f, st->rect.w - 24.0f);
                    SDL_FRect cr = text_caret_rect(ui->te, role, font_size, buf, inner_w, st->caret);
                    if (st->preferred_x < 0.0f) st->preferred_x = cr.x;
                    float skip = text_line_skip(ui->te, role, font_size);
                    float target_y = (ev.key == UI_KEY_UP) ? (cr.y - skip * 0.5f) : (cr.y + cr.h + skip * 0.5f);
                    if (ev.key == UI_KEY_UP && cr.y <= 1.0f) {
                        st->caret = 0;
                    } else {
                        int hit = text_hit_test(ui->te, role, font_size, buf, inner_w, st->preferred_x, target_y);
                        st->caret = (int)utf8_clamp_boundary(buf, len, (size_t)hit);
                    }
                    if (!shift) st->sel_anchor = st->caret;
                    st->blink_t = 0.0f;
                } else {
                    st->caret = (ev.key == UI_KEY_UP) ? 0 : (int)len;
                    if (!shift) st->sel_anchor = st->caret;
                    st->blink_t = 0.0f;
                }
                break;

            case UI_KEY_HOME:
                st->caret = primary ? 0 : (int)utf8_line_start(buf, (size_t)st->caret);
                if (!shift) st->sel_anchor = st->caret;
                st->preferred_x = -1.0f;
                st->blink_t = 0.0f;
                break;

            case UI_KEY_END:
                st->caret = primary ? (int)len : (int)utf8_line_end(buf, len, (size_t)st->caret);
                if (!shift) st->sel_anchor = st->caret;
                st->preferred_x = -1.0f;
                st->blink_t = 0.0f;
                break;

            case UI_KEY_BACKSPACE:
                if (has_sel) {
                    text_buf_delete(buf, &len, s0, s1);
                    st->caret = st->sel_anchor = (int)s0;
                    changed = true;
                } else if (st->caret > 0) {
                    size_t del_from = gui_mod ? utf8_line_start(buf, (size_t)st->caret)
                                    : word_mod ? utf8_prev_word(buf, (size_t)st->caret)
                                               : utf8_prev_char(buf, (size_t)st->caret);
                    text_buf_delete(buf, &len, del_from, (size_t)st->caret);
                    st->caret = st->sel_anchor = (int)del_from;
                    changed = true;
                }
                st->preferred_x = -1.0f;
                st->blink_t = 0.0f;
                break;

            case UI_KEY_DELETE:
                if (has_sel) {
                    text_buf_delete(buf, &len, s0, s1);
                    st->caret = st->sel_anchor = (int)s0;
                    changed = true;
                } else if ((size_t)st->caret < len) {
                    size_t del_to = word_mod ? utf8_next_word(buf, len, (size_t)st->caret)
                                             : utf8_next_char(buf, len, (size_t)st->caret);
                    text_buf_delete(buf, &len, (size_t)st->caret, del_to);
                    st->sel_anchor = st->caret;
                    changed = true;
                }
                st->preferred_x = -1.0f;
                st->blink_t = 0.0f;
                break;

            case UI_KEY_ENTER:
                if (multiline) {
                    if (has_sel) {
                        text_buf_delete(buf, &len, s0, s1);
                        st->caret = st->sel_anchor = (int)s0;
                    }
                    size_t added = text_buf_insert(buf, &len, max_cap, (size_t)st->caret, "\n", 1, true);
                    st->caret += (int)added;
                    st->sel_anchor = st->caret;
                    st->preferred_x = -1.0f;
                    st->blink_t = 0.0f;
                    changed = true;
                }
                break;

            case UI_KEY_A:
                if (primary) {
                    st->sel_anchor = 0;
                    st->caret = (int)len;
                    st->blink_t = 0.0f;
                }
                break;

            case UI_KEY_C:
            case UI_KEY_X:
                if (primary && has_sel) {
                    size_t slen = s1 - s0;
                    char *clip = malloc(slen + 1);
                    if (clip) {
                        memcpy(clip, buf + s0, slen);
                        clip[slen] = '\0';
                        SDL_SetClipboardText(clip);
                        free(clip);
                    }
                    if (ev.key == UI_KEY_X) {
                        text_buf_delete(buf, &len, s0, s1);
                        st->caret = st->sel_anchor = (int)s0;
                        st->preferred_x = -1.0f;
                        st->blink_t = 0.0f;
                        changed = true;
                    }
                }
                break;

            case UI_KEY_V:
                if (primary) {
                    char *clip = SDL_GetClipboardText();
                    if (clip && clip[0] != '\0') {
                        if (has_sel) {
                            text_buf_delete(buf, &len, s0, s1);
                            st->caret = st->sel_anchor = (int)s0;
                        }
                        size_t added = text_buf_insert(buf, &len, max_cap, (size_t)st->caret, clip, strlen(clip), multiline);
                        st->caret += (int)added;
                        st->sel_anchor = st->caret;
                        st->preferred_x = -1.0f;
                        st->blink_t = 0.0f;
                        changed = true;
                    }
                    SDL_free(clip);
                }
                break;

            default:
                break;
            }
            if (!focused) break;
        }

        if (focused && ui->in.text_input[0] != '\0') {
            size_t s0 = (size_t)SDL_min(st->caret, st->sel_anchor);
            size_t s1 = (size_t)SDL_max(st->caret, st->sel_anchor);
            if (s0 != s1) {
                text_buf_delete(buf, &len, s0, s1);
                st->caret = st->sel_anchor = (int)s0;
            }
            size_t added = text_buf_insert(buf, &len, max_cap, (size_t)st->caret,
                                           ui->in.text_input, strlen(ui->in.text_input), multiline);
            st->caret += (int)added;
            st->sel_anchor = st->caret;
            st->preferred_x = -1.0f;
            st->blink_t = 0.0f;
            changed = true;
        }
    }

    if (changed && out_buf && out_cap > 0) {
        snprintf(out_buf, out_cap, "%s", buf);
    }

    int idx = alloc_node(ui, UI_NODE_TEXT_INPUT);
    if (idx < 0) return changed;
    UiNode *n = &ui->nodes[idx];
    n->state_id = sid;
    n->text = ui_intern_str(ui, buf);
    n->subtext = (spec && spec->placeholder) ? ui_intern_str(ui, spec->placeholder) : NULL;
    n->font_role = role;
    n->font_size = font_size;
    n->flag = multiline;
    n->selected = focused;
    n->w = (spec && spec->w.kind != UI_SIZE_FIT) ? spec->w : ui_grow(1.0f);
    if (spec && spec->h.kind != UI_SIZE_FIT) {
        n->h = spec->h;
    } else {
        n->h = ui_px(multiline ? 116.0f : (ui->theme.compact ? 34.0f : 38.0f));
    }
    return changed;
}

/* ==================== 4-Pass Flex-like Layout ==================== */

static void measure_w(Ui *ui, int idx) {
    UiNode *n = &ui->nodes[idx];
    for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
        measure_w(ui, c);
    }

    if (n->w.kind == UI_SIZE_FIXED) {
        n->pref_w = n->w.value;
        return;
    }

    float content = 0.0f;
    switch (n->kind) {
    case UI_NODE_BOX: {
        int count = 0;
        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            float cw = ui->nodes[c].pref_w;
            if (n->dir == UI_DIR_ROW) content += cw;
            else if (cw > content) content = cw;
            count++;
        }
        if (n->dir == UI_DIR_ROW && count > 1) content += n->gap * (float)(count - 1);
        content += n->pad.l + n->pad.r;
        break;
    }
    case UI_NODE_TEXT: {
        float tw = 0.0f;
        text_measure(ui->te, n->font_role, n->font_size, n->text, 0.0f, &tw, NULL);
        content = n->wrap ? 0.0f : tw;
        break;
    }
    case UI_NODE_BUTTON: {
        FontRole btn_font = (n->btn_kind == UI_BTN_PRIMARY || n->selected) ? FONT_UI_BOLD : FONT_UI;
        float tw = 0.0f;
        if (n->text && n->text[0] != '\0') {
            text_measure(ui->te, btn_font, 13.0f, n->text, 0.0f, &tw, NULL);
        }
        float extra = (n->btn_kind == UI_BTN_NAV) ? 28.0f : 26.0f;
        if (n->shortcut && n->shortcut[0] != '\0') {
            float sw = 0.0f;
            text_measure(ui->te, FONT_MONO, 10.5f, n->shortcut, 0.0f, &sw, NULL);
            extra += sw + 22.0f;
        }
        content = tw + extra;
        break;
    }
    case UI_NODE_BADGE: {
        float tw = 0.0f;
        text_measure(ui->te, n->font_role, n->font_size, n->text, 0.0f, &tw, NULL);
        content = tw + (n->flag ? 26.0f : 16.0f);
        break;
    }
    case UI_NODE_TOGGLE:
        content = 160.0f;
        break;
    case UI_NODE_TEXT_INPUT:
        content = 200.0f;
        break;
    default:
        content = 0.0f;
        break;
    }

    n->pref_w = SDL_max(content, n->w.min_val);
}

static void layout_x(Ui *ui, int idx, float x, float w) {
    UiNode *n = &ui->nodes[idx];
    n->rect.x = x;
    n->rect.w = SDL_max(0.0f, w);

    if (n->kind != UI_NODE_BOX) return;

    float scrollbar_reserve = n->scroll_y ? 8.0f : 0.0f;
    float inner_x = n->rect.x + n->pad.l;
    float inner_w = SDL_max(0.0f, n->rect.w - n->pad.l - n->pad.r - scrollbar_reserve);

    if (n->dir == UI_DIR_ROW) {
        int count = 0;
        float fixed_sum = 0.0f;
        float grow_sum = 0.0f;
        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            UiNode *cn = &ui->nodes[c];
            count++;
            if (cn->w.kind == UI_SIZE_GROW) grow_sum += cn->w.value;
            else fixed_sum += cn->pref_w;
        }
        float total_gap = (count > 1) ? n->gap * (float)(count - 1) : 0.0f;
        float avail = SDL_max(0.0f, inner_w - fixed_sum - total_gap);

        float cx = inner_x;
        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            UiNode *cn = &ui->nodes[c];
            float cw = (cn->w.kind == UI_SIZE_GROW && grow_sum > 0.0f)
                           ? SDL_max(cn->w.min_val, avail * (cn->w.value / grow_sum))
                           : cn->pref_w;
            layout_x(ui, c, cx, cw);
            cx += cw + n->gap;
        }
    } else {
        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            UiNode *cn = &ui->nodes[c];
            float cw;
            if (cn->w.kind == UI_SIZE_FIXED) cw = cn->w.value;
            else if (cn->w.kind == UI_SIZE_GROW || n->cross_align == UI_ALIGN_STRETCH) cw = inner_w;
            else cw = SDL_min(cn->pref_w, inner_w);

            float cx = inner_x;
            if (n->cross_align == UI_ALIGN_CENTER) cx = inner_x + (inner_w - cw) * 0.5f;
            else if (n->cross_align == UI_ALIGN_END) cx = inner_x + (inner_w - cw);
            layout_x(ui, c, cx, cw);
        }
    }
}

static void measure_h(Ui *ui, int idx) {
    UiNode *n = &ui->nodes[idx];
    for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
        measure_h(ui, c);
    }

    float content = 0.0f;
    switch (n->kind) {
    case UI_NODE_BOX: {
        int count = 0;
        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            float ch = ui->nodes[c].pref_h;
            if (n->dir == UI_DIR_COL) content += ch;
            else if (ch > content) content = ch;
            count++;
        }
        if (n->dir == UI_DIR_COL && count > 1) content += n->gap * (float)(count - 1);
        content += n->pad.t + n->pad.b;
        break;
    }
    case UI_NODE_TEXT: {
        float wrap_w = n->wrap ? SDL_max(20.0f, n->rect.w) : 0.0f;
        float th = 0.0f;
        text_measure(ui->te, n->font_role, n->font_size, n->text, wrap_w, NULL, &th);
        content = SDL_max(th, text_line_height(ui->te, n->font_role, n->font_size));
        break;
    }
    case UI_NODE_TOGGLE: {
        float text_w = SDL_max(60.0f, n->rect.w - 58.0f);
        float lh = 0.0f, dh = 0.0f;
        text_measure(ui->te, FONT_UI_BOLD, 13.5f, n->text, text_w, NULL, &lh);
        if (n->subtext && n->subtext[0] != '\0') {
            text_measure(ui->te, FONT_UI, 11.5f, n->subtext, text_w, NULL, &dh);
            content = SDL_max(36.0f, lh + dh + 14.0f);
        } else {
            content = SDL_max(32.0f, lh + 10.0f);
        }
        break;
    }
    default:
        content = (n->h.kind == UI_SIZE_FIXED) ? n->h.value : 0.0f;
        break;
    }

    if (n->h.kind == UI_SIZE_FIXED) {
        n->pref_h = n->h.value;
    } else {
        n->pref_h = SDL_max(content, n->h.min_val);
    }

    if (n->kind == UI_NODE_BOX && n->scroll_y && n->state_id != 0) {
        UiWidgetState *st = find_state(ui, n->state_id, true);
        if (st) st->content_h = content;
    }
}

static void layout_y(Ui *ui, int idx, float y, float h) {
    UiNode *n = &ui->nodes[idx];
    n->rect.y = y;
    n->rect.h = SDL_max(0.0f, h);

    if (n->kind != UI_NODE_BOX) return;

    float inner_y = n->rect.y + n->pad.t;
    float inner_h = SDL_max(0.0f, n->rect.h - n->pad.t - n->pad.b);

    float scroll_off = 0.0f;
    if (n->scroll_y && n->state_id != 0) {
        UiWidgetState *st = find_state(ui, n->state_id, true);
        if (st) {
            float max_scroll = SDL_max(0.0f, st->content_h - n->rect.h);
            st->scroll_target_y = SDL_clamp(st->scroll_target_y, 0.0f, max_scroll);
            st->scroll_y = smooth_step(st->scroll_y, st->scroll_target_y, ui->in.dt, 18.0f);
            st->scroll_y = SDL_clamp(st->scroll_y, 0.0f, max_scroll);
            scroll_off = st->scroll_y;
        }
    }

    if (n->dir == UI_DIR_COL) {
        if (n->scroll_y) {
            float cy = inner_y - scroll_off;
            for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
                UiNode *cn = &ui->nodes[c];
                layout_y(ui, c, cy, cn->pref_h);
                cy += cn->pref_h + n->gap;
            }
        } else {
            int count = 0;
            float fixed_sum = 0.0f;
            float grow_sum = 0.0f;
            for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
                UiNode *cn = &ui->nodes[c];
                count++;
                if (cn->h.kind == UI_SIZE_GROW) grow_sum += cn->h.value;
                else fixed_sum += cn->pref_h;
            }
            float total_gap = (count > 1) ? n->gap * (float)(count - 1) : 0.0f;
            float avail = SDL_max(0.0f, inner_h - fixed_sum - total_gap);

            float cy = inner_y;
            for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
                UiNode *cn = &ui->nodes[c];
                float ch = (cn->h.kind == UI_SIZE_GROW && grow_sum > 0.0f)
                               ? SDL_max(cn->h.min_val, avail * (cn->h.value / grow_sum))
                               : cn->pref_h;
                layout_y(ui, c, cy, ch);
                cy += ch + n->gap;
            }
        }
    } else {
        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            UiNode *cn = &ui->nodes[c];
            float ch;
            if (cn->h.kind == UI_SIZE_FIXED) ch = cn->h.value;
            else if (cn->h.kind == UI_SIZE_GROW || n->cross_align == UI_ALIGN_STRETCH) ch = inner_h;
            else ch = SDL_min(cn->pref_h, inner_h);

            float cy = inner_y;
            if (n->cross_align == UI_ALIGN_CENTER) cy = inner_y + (inner_h - ch) * 0.5f;
            else if (n->cross_align == UI_ALIGN_END) cy = inner_y + (inner_h - ch);
            layout_y(ui, c, cy, ch);
        }
    }
}

/* ==================== Draw Pass ==================== */

static SDL_FRect intersect_frect(SDL_FRect a, SDL_FRect b) {
    float x0 = SDL_max(a.x, b.x);
    float y0 = SDL_max(a.y, b.y);
    float x1 = SDL_min(a.x + a.w, b.x + b.w);
    float y1 = SDL_min(a.y + a.h, b.y + b.h);
    return (SDL_FRect){x0, y0, SDL_max(0.0f, x1 - x0), SDL_max(0.0f, y1 - y0)};
}

static void draw_node(Ui *ui, int idx, SDL_FRect clip) {
    UiNode *n = &ui->nodes[idx];
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    if (n->state_id != 0) {
        UiWidgetState *st = find_state(ui, n->state_id, true);
        if (st) {
            st->rect = n->rect;
            st->clip = clip;
            st->initialized = true;
        }
    }

    switch (n->kind) {
    case UI_NODE_BOX: {
        if (n->shadow_elevation > 0.0f && n->bg.a > 0.0f) {
            cv_shadow_rrect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, n->radius, n->shadow_elevation, th->shadow);
        }
        if (n->bg.a > 0.0f) {
            if (n->radius > 0.0f) cv_rrect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, n->radius, n->bg);
            else cv_rect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, n->bg);
        }
        if (n->border_w > 0.0f && n->border.a > 0.0f) {
            if (n->radius > 0.0f) cv_rrect_stroke(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, n->radius, n->border_w, n->border);
            else cv_rect_stroke(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, n->border_w, n->border);
        }

        SDL_FRect child_clip = clip;
        bool clipped = n->scroll_y;
        if (clipped) {
            child_clip = intersect_frect(clip, n->rect);
            cv_clip_push(cv, child_clip.x, child_clip.y, child_clip.w, child_clip.h);
        }

        for (int c = n->first_child; c >= 0; c = ui->nodes[c].next_sibling) {
            draw_node(ui, c, child_clip);
        }

        if (clipped) {
            /* Subtle vertical scrollbar when content overflows */
            UiWidgetState *st = find_state(ui, n->state_id, false);
            if (st && st->content_h > n->rect.h + 1.0f) {
                float track_x = n->rect.x + n->rect.w - 6.0f;
                float track_y = n->rect.y + 6.0f;
                float track_h = SDL_max(20.0f, n->rect.h - 12.0f);
                float ratio = n->rect.h / st->content_h;
                float thumb_h = SDL_max(28.0f, track_h * ratio);
                float max_scroll = st->content_h - n->rect.h;
                float scroll_t = (max_scroll > 0.0f) ? (st->scroll_y / max_scroll) : 0.0f;
                float thumb_y = track_y + (track_h - thumb_h) * scroll_t;
                cv_rrect(cv, track_x, track_y, 4.0f, track_h, 2.0f, th->scrollbar_track);
                cv_rrect(cv, track_x, thumb_y, 4.0f, thumb_h, 2.0f, th->scrollbar_thumb);
            }
            cv_clip_pop(cv);
        }
        break;
    }

    case UI_NODE_TEXT: {
        float wrap_w = n->wrap ? SDL_max(20.0f, n->rect.w) : 0.0f;
        text_draw(te, cv, n->font_role, n->font_size, n->rect.x, n->rect.y, wrap_w, n->fg, n->text);
        break;
    }

    case UI_NODE_DIVIDER:
        cv_rect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, n->bg);
        break;

    case UI_NODE_BADGE: {
        float rad = n->rect.h * 0.5f;
        cv_rrect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, rad, n->bg);
        float tx = n->rect.x + 8.0f;
        if (n->flag) {
            cv_disc(cv, n->rect.x + 11.0f, n->rect.y + n->rect.h * 0.5f, 3.2f, n->accent);
            tx = n->rect.x + 19.0f;
        }
        float th_px = 0.0f;
        text_measure(te, n->font_role, n->font_size, n->text, 0.0f, NULL, &th_px);
        text_draw(te, cv, n->font_role, n->font_size, tx, n->rect.y + (n->rect.h - th_px) * 0.5f, 0.0f, n->fg, n->text);
        break;
    }

    case UI_NODE_PROGRESS: {
        float rad = n->rect.h * 0.5f;
        cv_rrect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, rad, n->bg);
        float fw = n->rect.w * n->ratio;
        if (fw > 1.0f) {
            cv_rrect(cv, n->rect.x, n->rect.y, SDL_max(fw, n->rect.h), n->rect.h, rad, n->accent);
        }
        break;
    }

    case UI_NODE_BUTTON: {
        UiWidgetState *st = find_state(ui, n->state_id, false);
        float hov = st ? st->hover_t : 0.0f;
        float act = st ? st->active_t : 0.0f;
        float rad = th->radius_sm;

        Color bg = color_rgba(0, 0, 0, 0);
        Color bd = color_rgba(0, 0, 0, 0);
        Color fg = th->text;

        if (n->btn_kind == UI_BTN_PRIMARY) {
            bg = color_mix(th->accent, th->accent_hover, hov);
            bg = color_mix(bg, color_hex(0x000000, 1.0f), act * 0.14f);
            fg = th->accent_fg;
        } else if (n->btn_kind == UI_BTN_SECONDARY) {
            Color base = n->selected ? th->accent_soft : th->surface_alt;
            bg = color_mix(base, th->surface_hover, hov * 0.85f);
            bg = color_mix(bg, th->border, act * 0.25f);
            bd = n->selected ? th->accent : color_mix(th->border, th->border_strong, hov);
            fg = n->selected ? th->accent : th->text;
        } else if (n->btn_kind == UI_BTN_GHOST) {
            bg = color_mix(color_alpha(th->surface_hover, 0.0f), th->surface_hover, hov);
            if (n->selected) bg = th->accent_soft;
            fg = n->selected ? th->accent : color_mix(th->text_secondary, th->text, hov);
        } else { /* UI_BTN_NAV */
            if (n->selected) {
                bg = th->accent_soft;
                fg = th->accent;
            } else {
                bg = color_mix(color_alpha(th->surface_hover, 0.0f), th->surface_hover, hov);
                fg = color_mix(th->text_muted, th->text, hov);
            }
        }

        if (bg.a > 0.005f) cv_rrect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, rad, bg);
        if (bd.a > 0.005f) cv_rrect_stroke(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, rad, 1.0f, bd);

        if (n->btn_kind == UI_BTN_NAV && n->selected) {
            cv_rrect(cv, n->rect.x, n->rect.y + 7.0f, 3.0f, n->rect.h - 14.0f, 1.5f, th->accent);
        }

        FontRole btn_font = (n->btn_kind == UI_BTN_PRIMARY || n->selected) ? FONT_UI_BOLD : FONT_UI;
        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, btn_font, 13.0f, n->text, 0.0f, &tw, &th_px);
        float ty = n->rect.y + (n->rect.h - th_px) * 0.5f;

        if (n->btn_kind == UI_BTN_NAV) {
            float tx = n->rect.x + 14.0f;
            if (!n->shortcut && tw < n->rect.w - 8.0f && n->rect.w < 64.0f) {
                tx = n->rect.x + (n->rect.w - tw) * 0.5f;
            }
            text_draw(te, cv, btn_font, 13.0f, tx, ty, 0.0f, fg, n->text);
            if (n->shortcut && n->shortcut[0] != '\0') {
                float sw = 0.0f, sh = 0.0f;
                text_measure(te, FONT_MONO, 10.5f, n->shortcut, 0.0f, &sw, &sh);
                float kw = SDL_max(20.0f, sw + 10.0f);
                float kh = 20.0f;
                float kx = n->rect.x + n->rect.w - kw - 8.0f;
                float ky = n->rect.y + (n->rect.h - kh) * 0.5f;
                cv_rrect(cv, kx, ky, kw, kh, 4.0f, th->surface_alt);
                cv_rrect_stroke(cv, kx, ky, kw, kh, 4.0f, 1.0f, th->border);
                text_draw(te, cv, FONT_MONO, 10.5f, kx + (kw - sw) * 0.5f, ky + (kh - sh) * 0.5f, 0.0f, th->text_muted, n->shortcut);
            }
        } else {
            float total_w = tw;
            float sw = 0.0f, sh = 0.0f;
            if (n->shortcut && n->shortcut[0] != '\0') {
                text_measure(te, FONT_MONO, 10.5f, n->shortcut, 0.0f, &sw, &sh);
                total_w += sw + 16.0f;
            }
            float tx = n->rect.x + (n->rect.w - total_w) * 0.5f;
            text_draw(te, cv, btn_font, 13.0f, tx, ty, 0.0f, fg, n->text);
            if (n->shortcut && n->shortcut[0] != '\0') {
                float kw = SDL_max(18.0f, sw + 8.0f);
                float kh = 18.0f;
                float kx = tx + tw + 8.0f;
                float ky = n->rect.y + (n->rect.h - kh) * 0.5f;
                cv_rrect(cv, kx, ky, kw, kh, 4.0f, color_alpha(th->text, 0.08f));
                text_draw(te, cv, FONT_MONO, 10.5f, kx + (kw - sw) * 0.5f, ky + (kh - sh) * 0.5f, 0.0f, th->text_muted, n->shortcut);
            }
        }
        break;
    }

    case UI_NODE_TOGGLE: {
        UiWidgetState *st = find_state(ui, n->state_id, false);
        float hov = st ? st->hover_t : 0.0f;
        float val = st ? st->value_t : (n->selected ? 1.0f : 0.0f);

        if (hov > 0.01f) {
            cv_rrect(cv, n->rect.x - 6.0f, n->rect.y - 2.0f, n->rect.w + 12.0f, n->rect.h + 4.0f, th->radius_sm,
                     color_alpha(th->surface_hover, hov));
        }

        float text_w = SDL_max(60.0f, n->rect.w - 56.0f);
        float lh = 0.0f;
        text_measure(te, FONT_UI_BOLD, 13.5f, n->text, text_w, NULL, &lh);
        float ty = n->rect.y + 4.0f;
        text_draw(te, cv, FONT_UI_BOLD, 13.5f, n->rect.x, ty, text_w, th->text, n->text);
        if (n->subtext && n->subtext[0] != '\0') {
            text_draw(te, cv, FONT_UI, 11.5f, n->rect.x, ty + lh + 2.0f, text_w, th->text_muted, n->subtext);
        }

        /* Toggle track & knob on right */
        float track_w = 40.0f, track_h = 22.0f;
        float tx = n->rect.x + n->rect.w - track_w;
        float cy = n->rect.y + (n->rect.h - track_h) * 0.5f;
        Color track_off = color_mix(th->border_strong, th->surface_alt, 0.35f);
        Color track_c = color_mix(track_off, th->accent, val);
        cv_rrect(cv, tx, cy, track_w, track_h, track_h * 0.5f, track_c);

        float knob_r = 8.0f;
        float kx = tx + 11.0f + (track_w - 22.0f) * val;
        float ky = cy + track_h * 0.5f;
        cv_disc(cv, kx, ky, knob_r, color_hex(0xFFFFFF, 1.0f));
        break;
    }

    case UI_NODE_TEXT_INPUT: {
        UiWidgetState *st = find_state(ui, n->state_id, false);
        float hov = st ? st->hover_t : 0.0f;
        bool focused = n->selected;
        bool multiline = n->flag;
        float rad = th->radius_sm;

        /* Subtle outer focus ring */
        if (focused) {
            cv_rrect_stroke(cv, n->rect.x - 2.0f, n->rect.y - 2.0f, n->rect.w + 4.0f, n->rect.h + 4.0f,
                            rad + 2.0f, 2.5f, color_alpha(th->accent, 0.22f));
        }

        Color bg = color_mix(th->bg, th->surface_alt, th->dark ? 0.45f : 0.30f);
        Color bd = focused ? th->accent : color_mix(th->border, th->border_strong, hov);
        cv_rrect(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, rad, bg);
        cv_rrect_stroke(cv, n->rect.x, n->rect.y, n->rect.w, n->rect.h, rad, focused ? 1.5f : 1.0f, bd);

        float pad_x = 12.0f;
        float pad_y = multiline ? 10.0f : 0.0f;
        float inner_x = n->rect.x + pad_x;
        float inner_y = n->rect.y + pad_y;
        float inner_w = SDL_max(20.0f, n->rect.w - pad_x * 2.0f);
        float inner_h = SDL_max(16.0f, n->rect.h - pad_y * 2.0f);
        float lh = text_line_height(te, n->font_role, n->font_size);

        const char *base_text = n->text ? n->text : "";
        size_t base_len = strlen(base_text);
        int caret = st ? (int)utf8_clamp_boundary(base_text, base_len, (size_t)SDL_max(0, st->caret)) : 0;
        int anchor = st ? (int)utf8_clamp_boundary(base_text, base_len, (size_t)SDL_max(0, st->sel_anchor)) : 0;
        int sel_start = SDL_min(caret, anchor);
        int sel_end = SDL_max(caret, anchor);

        /* Compose display string with inline IME preedit if actively composing */
        bool has_preedit = focused && ui->in.ime_editing && ui->in.ime_text[0] != '\0';
        char composed[2560];
        const char *display = base_text;
        int disp_caret = caret;
        int preedit_start = 0, preedit_end = 0;
        int clause_start = 0, clause_end = 0;

        if (has_preedit) {
            size_t ime_len = strlen(ui->in.ime_text);
            size_t prefix = (size_t)sel_start;
            size_t suffix_off = (size_t)sel_end;
            size_t suffix = (suffix_off <= base_len) ? (base_len - suffix_off) : 0;
            if (prefix + ime_len + suffix < sizeof composed) {
                memcpy(composed, base_text, prefix);
                memcpy(composed + prefix, ui->in.ime_text, ime_len);
                memcpy(composed + prefix + ime_len, base_text + suffix_off, suffix + 1);
                display = composed;

                preedit_start = (int)prefix;
                preedit_end = (int)(prefix + ime_len);

                if (ui->in.ime_start >= 0) {
                    size_t cs = utf8_char_to_byte(ui->in.ime_text, ime_len, ui->in.ime_start);
                    size_t ce = cs;
                    if (ui->in.ime_length > 0) {
                        ce = utf8_char_to_byte(ui->in.ime_text, ime_len, ui->in.ime_start + ui->in.ime_length);
                    }
                    clause_start = preedit_start + (int)cs;
                    clause_end = preedit_start + (int)ce;
                    disp_caret = clause_end;
                } else {
                    disp_caret = preedit_end;
                }
            }
        }

        float wrap_w = multiline ? inner_w : 0.0f;
        SDL_FRect cr = text_caret_rect(te, n->font_role, n->font_size, display, wrap_w, disp_caret);

        /* Keep caret visible inside scroll window */
        if (st && focused) {
            if (!multiline) {
                if (cr.x - st->scroll_x > inner_w - 6.0f) {
                    st->scroll_x = cr.x - inner_w + 10.0f;
                } else if (cr.x - st->scroll_x < 4.0f) {
                    st->scroll_x = SDL_max(0.0f, cr.x - 10.0f);
                }
                float total_w = 0.0f;
                text_measure(te, n->font_role, n->font_size, display, 0.0f, &total_w, NULL);
                float max_sx = SDL_max(0.0f, total_w - inner_w + 10.0f);
                st->scroll_x = SDL_clamp(st->scroll_x, 0.0f, max_sx);
            } else {
                float total_h = 0.0f;
                text_measure(te, n->font_role, n->font_size, display, inner_w, NULL, &total_h);
                if (cr.y - st->scroll_y < 0.0f) {
                    st->scroll_y = cr.y;
                } else if (cr.y + cr.h - st->scroll_y > inner_h) {
                    st->scroll_y = cr.y + cr.h - inner_h;
                }
                float max_sy = SDL_max(0.0f, total_h - inner_h + 6.0f);
                st->scroll_y = SDL_clamp(st->scroll_y, 0.0f, max_sy);
            }
        }

        float sx = st ? (multiline ? 0.0f : st->scroll_x) : 0.0f;
        float sy = st ? (multiline ? st->scroll_y : 0.0f) : 0.0f;
        float tx = inner_x - sx;
        float ty = multiline ? (inner_y - sy) : (n->rect.y + (n->rect.h - lh) * 0.5f);

        SDL_FRect text_clip = intersect_frect(clip, (SDL_FRect){
            n->rect.x + 4.0f, n->rect.y + 3.0f,
            SDL_max(0.0f, n->rect.w - 8.0f), SDL_max(0.0f, n->rect.h - 6.0f)
        });
        cv_clip_push(cv, text_clip.x, text_clip.y, text_clip.w, text_clip.h);

        /* Selection highlight */
        if (focused && !has_preedit && sel_start < sel_end) {
            SDL_FRect srects[32];
            int rn = text_selection_rects(te, n->font_role, n->font_size, display, wrap_w, sel_start, sel_end, srects, 32);
            Color sel_bg = color_alpha(th->accent, th->dark ? 0.34f : 0.22f);
            for (int i = 0; i < rn; i++) {
                cv_rrect(cv, tx + srects[i].x, ty + srects[i].y, SDL_max(2.0f, srects[i].w), srects[i].h, 2.0f, sel_bg);
            }
        }

        /* Active IME clause background */
        if (has_preedit && clause_start < clause_end) {
            SDL_FRect crects[16];
            int cn = text_selection_rects(te, n->font_role, n->font_size, display, wrap_w, clause_start, clause_end, crects, 16);
            Color clause_bg = color_alpha(th->accent, th->dark ? 0.26f : 0.16f);
            for (int i = 0; i < cn; i++) {
                cv_rrect(cv, tx + crects[i].x, ty + crects[i].y, SDL_max(2.0f, crects[i].w), crects[i].h, 2.0f, clause_bg);
            }
        }

        /* Text or placeholder */
        if (display[0] != '\0') {
            text_draw(te, cv, n->font_role, n->font_size, tx, ty, wrap_w, th->text, display);
        } else if (n->subtext && n->subtext[0] != '\0') {
            text_draw(te, cv, n->font_role, n->font_size, tx, ty, wrap_w, th->text_muted, n->subtext);
        }

        /* IME preedit underlines */
        if (has_preedit && preedit_start < preedit_end) {
            SDL_FRect prects[16];
            int pn = text_selection_rects(te, n->font_role, n->font_size, display, wrap_w, preedit_start, preedit_end, prects, 16);
            for (int i = 0; i < pn; i++) {
                float uy = ty + prects[i].y + prects[i].h - 1.5f;
                cv_rect(cv, tx + prects[i].x, uy, prects[i].w, 1.2f, th->text_secondary);
            }
            if (clause_start < clause_end) {
                SDL_FRect crects[16];
                int cn = text_selection_rects(te, n->font_role, n->font_size, display, wrap_w, clause_start, clause_end, crects, 16);
                for (int i = 0; i < cn; i++) {
                    float uy = ty + crects[i].y + crects[i].h - 2.0f;
                    cv_rect(cv, tx + crects[i].x, uy, crects[i].w, 2.2f, th->accent);
                }
            }
        }

        /* Caret */
        if (focused) {
            bool show_caret = has_preedit || (st && (st->dragging || fmodf(st->blink_t, 1.0f) < 0.55f));
            if (show_caret) {
                float cx = floorf(tx + cr.x + 0.5f);
                float cy = ty + cr.y + 1.0f;
                float ch = SDL_max(12.0f, cr.h - 2.0f);
                cv_rect(cv, cx, cy, 1.8f, ch, th->accent);
            }

            ui->want_text_input = true;
            float ime_x = inner_x + SDL_clamp(cr.x - sx, 0.0f, inner_w);
            float ime_y = SDL_clamp(ty + cr.y, n->rect.y, n->rect.y + n->rect.h - cr.h);
            float ime_w = 1.0f;
            float ime_h = SDL_max(cr.h, lh);

            if (has_preedit && preedit_start < preedit_end) {
                int anchor_s = (clause_start < clause_end) ? clause_start : preedit_start;
                int anchor_e = (clause_start < clause_end) ? clause_end : preedit_end;
                SDL_FRect arects[4];
                int an = text_selection_rects(te, n->font_role, n->font_size, display, wrap_w, anchor_s, anchor_e, arects, 4);
                if (an > 0) {
                    ime_x = SDL_clamp(tx + arects[0].x, inner_x, inner_x + inner_w);
                    ime_y = SDL_clamp(ty + arects[0].y, n->rect.y, n->rect.y + n->rect.h - arects[0].h);
                    ime_w = SDL_clamp(arects[0].w, 1.0f, SDL_max(1.0f, (inner_x + inner_w) - ime_x));
                    ime_h = SDL_max(arects[0].h, lh);
                }
            }

            ui->ime_rect = (SDL_FRect){ime_x, ime_y, ime_w, ime_h};
            ui->ime_cursor_x = 0.0f;
        }

        cv_clip_pop(cv);
        break;
    }

    case UI_NODE_SPACER:
        break;
    }
}

void ui_end(Ui *ui) {
    if (ui->node_count <= 0) return;

    measure_w(ui, 0);
    layout_x(ui, 0, 0.0f, ui->in.viewport_w);
    measure_h(ui, 0);
    layout_y(ui, 0, 0.0f, ui->in.viewport_h);

    SDL_FRect root_clip = {0.0f, 0.0f, ui->in.viewport_w, ui->in.viewport_h};
    draw_node(ui, 0, root_clip);
    cv_flush(ui->cv);

    if (ui->focused_id != 0 && !ui->focus_seen_this_frame) {
        ui->focused_id = 0;
        ui->want_text_input = false;
    }
}
