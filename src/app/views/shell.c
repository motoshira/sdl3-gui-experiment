#include "app/views.h"

#include <stdio.h>

typedef struct {
    ActionQueue *actions;
    float mouse_x;
    float mouse_y;
    bool mouse_inside;
    bool mouse_released;
} ShortcutHelpOverlayData;

static void draw_shortcut_help_overlay(Ui *ui, void *user) {
    const ShortcutHelpOverlayData *d = user;
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    float vw = ui->in.viewport_w;
    float vh = ui->in.viewport_h;

    /* Scrim backdrop */
    cv_rect(cv, 0.0f, 0.0f, vw, vh, color_rgba(0.0f, 0.0f, 0.0f, th->dark ? 0.56f : 0.34f));

    float cw = SDL_min(480.0f, vw - 48.0f);
    float ch = 344.0f;
    float cx = (vw - cw) * 0.5f;
    float cy = (vh - ch) * 0.5f;
    SDL_FRect card = {cx, cy, cw, ch};

    if (ui->shadows_enabled) {
        cv_shadow_rrect(cv, card.x, card.y, card.w, card.h, th->radius_md + 2.0f, 16.0f, th->shadow);
    }
    cv_rrect(cv, card.x, card.y, card.w, card.h, th->radius_md + 2.0f, th->surface);
    cv_rrect_stroke(cv, card.x, card.y, card.w, card.h, th->radius_md + 2.0f, 1.0f, th->border_strong);

    float px = card.x + 22.0f;
    float py = card.y + 18.0f;
    text_draw(te, cv, FONT_UI_BOLD, 16.0f, px, py, 0.0f, th->text, "Keyboard Shortcuts");
    text_draw(te, cv, FONT_UI, 12.0f, px, py + 22.0f, 0.0f, th->text_muted,
              "Global navigation, theme controls, and text editing keys");

    /* Close pill button in top-right */
    SDL_FRect close_r = {card.x + card.w - 78.0f, py, 56.0f, 26.0f};
    float mx = d->mouse_x;
    float my = d->mouse_y;
    bool close_hov = d->mouse_inside &&
                     mx >= close_r.x && mx <= close_r.x + close_r.w &&
                     my >= close_r.y && my <= close_r.y + close_r.h;
    if (close_hov) ui->want_pointer_cursor = true;
    cv_rrect(cv, close_r.x, close_r.y, close_r.w, close_r.h, th->radius_sm,
             close_hov ? th->surface_hover : th->surface_alt);
    cv_rrect_stroke(cv, close_r.x, close_r.y, close_r.w, close_r.h, th->radius_sm, 1.0f, th->border);
    float clw = 0.0f, clh = 0.0f;
    text_measure(te, FONT_MONO, 11.0f, "Close", 0.0f, &clw, &clh);
    text_draw(te, cv, FONT_MONO, 11.0f,
              close_r.x + (close_r.w - clw) * 0.5f, close_r.y + (close_r.h - clh) * 0.5f,
              0.0f, th->text, "Close");

    cv_rect(cv, card.x + 1.0f, py + 48.0f, card.w - 2.0f, 1.0f, th->border);

    static const struct {
        const char *key;
        const char *desc;
    } ITEMS[] = {
        {"1 - 5", "Switch workspace view (when not typing)"},
        {"Cmd/Ctrl + 1..5", "Switch workspace view from any input"},
        {"T / Cmd+T", "Toggle Dark / Light theme"},
        {"B / Cmd+B", "Expand or collapse navigation sidebar"},
        {"? / F1", "Toggle this keyboard shortcuts overlay"},
        {"Esc", "Dismiss overlay, unfocus text input, or quit"},
        {"Cmd/Ctrl + A/C/V/X", "Select all, copy, paste, cut in text inputs"}
    };

    float ry = py + 62.0f;
    float row_h = 34.0f;
    int n_items = (int)(sizeof(ITEMS) / sizeof(ITEMS[0]));
    for (int i = 0; i < n_items; i++) {
        if ((i & 1) == 1) {
            cv_rrect(cv, px - 6.0f, ry - 2.0f, card.w - 32.0f, row_h - 4.0f, th->radius_sm,
                     color_alpha(th->surface_alt, th->dark ? 0.35f : 0.55f));
        }
        float lh = text_line_height(te, FONT_UI, 12.5f);
        text_draw(te, cv, FONT_UI, 12.5f, px, ry + (row_h - 4.0f - lh) * 0.5f, 0.0f, th->text_secondary, ITEMS[i].desc);

        float kw = 0.0f, kh = 0.0f;
        text_measure(te, FONT_MONO, 11.0f, ITEMS[i].key, 0.0f, &kw, &kh);
        float bw = kw + 16.0f;
        float bh = 22.0f;
        float bx = card.x + card.w - 22.0f - bw;
        float by = ry + (row_h - 4.0f - bh) * 0.5f;
        cv_rrect(cv, bx, by, bw, bh, 5.0f, th->surface_alt);
        cv_rrect_stroke(cv, bx, by, bw, bh, 5.0f, 1.0f, th->border);
        text_draw(te, cv, FONT_MONO, 11.0f, bx + 8.0f, by + (bh - kh) * 0.5f, 0.0f, th->text, ITEMS[i].key);

        ry += row_h;
    }

    if (d->mouse_released && d->actions) {
        bool inside_card = mx >= card.x && mx <= card.x + card.w &&
                           my >= card.y && my <= card.y + card.h;
        if (close_hov || !inside_card) {
            action_queue_push(d->actions, ACT_CLOSE_SHORTCUT_HELP, 0);
        }
    }
}

static void render_sidebar(Ui *ui, const AppState *st, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    bool compact = st->compact_sidebar;
    float nav_w = compact ? 68.0f : 232.0f;

    UiBoxSpec sb = {
        .dir = UI_DIR_COL,
        .w = ui_px(nav_w),
        .h = ui_grow(1.0f),
        .pad = ui_pad_ltrb(compact ? 10.0f : 12.0f, 16.0f, compact ? 10.0f : 12.0f, 14.0f),
        .gap = 6.0f,
        .cross_align = UI_ALIGN_STRETCH,
        .bg = th->sidebar_bg
    };
    ui_box_begin(ui, &sb);
    ui_push_id(ui, "sidebar");

    /* Brand header */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
    {
        if (compact) ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
        UiBoxSpec logo = {
            .dir = UI_DIR_COL,
            .w = ui_px(30.0f),
            .h = ui_px(30.0f),
            .pad = ui_pad_ltrb(7.0f, 7.0f, 0.0f, 0.0f),
            .cross_align = UI_ALIGN_START,
            .bg = th->accent,
            .radius = 7.0f
        };
        ui_box_begin(ui, &logo);
        ui_label(ui, FONT_MONO, 12.5f, th->accent_fg, false, "S3");
        ui_box_end(ui);

        if (!compact) {
            ui_col_begin(ui, ui_grow(1.0f), ui_fit(), 1.0f, UI_ALIGN_START);
            ui_label(ui, FONT_UI_BOLD, 14.5f, th->text, false, "SDL3 GUI Lab");
            ui_label(ui, FONT_MONO, 10.5f, th->text_muted, false, "M4 Workbench");
            ui_box_end(ui);
        } else {
            ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
        }
    }
    ui_box_end(ui);

    ui_spacer(ui, ui_px(1.0f), ui_px(10.0f));

    if (!compact) {
        UiBoxSpec sec = {.dir = UI_DIR_ROW, .w = ui_grow(1.0f), .h = ui_fit(), .pad = ui_pad_ltrb(8.0f, 0.0f, 0.0f, 4.0f)};
        ui_box_begin(ui, &sec);
        ui_label(ui, FONT_MONO, 10.5f, th->text_muted, false, "WORKSPACE");
        ui_box_end(ui);
    }

    static const char *const KEYS[ROUTE_COUNT] = {"1", "2", "3", "4", "5"};
    for (int i = 0; i < ROUTE_COUNT; i++) {
        AppRoute r = (AppRoute)i;
        bool active = (st->route == r);
        const char *label = compact ? app_route_short(r) : app_route_title(r);
        const char *sc = compact ? NULL : KEYS[i];
        char bid[24];
        snprintf(bid, sizeof bid, "nav_%d", i);
        if (ui_button(ui, bid, label, UI_BTN_NAV, active, sc, ui_grow(1.0f))) {
            action_queue_push(actions, ACT_SET_ROUTE, i);
        }
    }

    ui_spacer(ui, ui_px(1.0f), ui_grow(1.0f));
    ui_divider(ui, false);
    ui_spacer(ui, ui_px(1.0f), ui_px(4.0f));

    if (ui_button(ui, "sb_theme", compact ? (st->dark_theme ? "DK" : "LT") : (st->dark_theme ? "Light Theme" : "Dark Theme"),
                  UI_BTN_GHOST, false, compact ? NULL : "T", ui_grow(1.0f))) {
        action_queue_push(actions, ACT_TOGGLE_THEME, 0);
    }
    if (ui_button(ui, "sb_collapse", compact ? ">>" : "Collapse",
                  UI_BTN_GHOST, false, compact ? NULL : "B", ui_grow(1.0f))) {
        action_queue_push(actions, ACT_TOGGLE_SIDEBAR, 0);
    }

    ui_pop_id(ui);
    ui_box_end(ui);
}

static void render_header(Ui *ui, const AppState *st, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    UiBoxSpec hdr = {
        .dir = UI_DIR_ROW,
        .w = ui_grow(1.0f),
        .h = ui_px(56.0f),
        .pad = ui_pad_xy(24.0f, 0.0f),
        .gap = 12.0f,
        .cross_align = UI_ALIGN_CENTER,
        .bg = th->header_bg
    };
    ui_box_begin(ui, &hdr);
    ui_push_id(ui, "header");

    ui_label(ui, FONT_UI_BOLD, 16.0f, th->text, false, app_route_title(st->route));
    ui_badge(ui, st->compact_density ? "Compact" : "Comfortable", th->surface_alt, th->text_muted, false, th->accent);
    ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

    if (ui_button(ui, "hdr_density", st->compact_density ? "Density: Compact" : "Density: Normal",
                  UI_BTN_SECONDARY, st->compact_density, NULL, ui_fit())) {
        action_queue_push(actions, ACT_TOGGLE_DENSITY, 0);
    }
    if (ui_button(ui, "hdr_theme", st->dark_theme ? "Dark" : "Light",
                  UI_BTN_SECONDARY, false, "T", ui_fit())) {
        action_queue_push(actions, ACT_TOGGLE_THEME, 0);
    }
    if (ui_button(ui, "hdr_help", "?",
                  UI_BTN_GHOST, st->show_shortcut_help, NULL, ui_fit())) {
        action_queue_push(actions, ACT_TOGGLE_SHORTCUT_HELP, 0);
    }

    ui_pop_id(ui);
    ui_box_end(ui);
    ui_divider(ui, false);
}

static void render_statusbar(Ui *ui, const AppState *st, const AppFrameStats *stats) {
    const UiTheme *th = &ui->theme;
    ui_divider(ui, false);
    UiBoxSpec bar = {
        .dir = UI_DIR_ROW,
        .w = ui_grow(1.0f),
        .h = ui_px(30.0f),
        .pad = ui_pad_xy(20.0f, 0.0f),
        .gap = 12.0f,
        .cross_align = UI_ALIGN_CENTER,
        .bg = th->sidebar_bg
    };
    ui_box_begin(ui, &bar);
    ui_label(ui, FONT_UI, 11.5f, th->text_muted, false, st->last_event);
    ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

    char buf[96];
    snprintf(buf, sizeof buf, "%.0fx%.0f @%.1fx  |  %d draws  %d verts",
             stats->viewport_w, stats->viewport_h, stats->dpi_scale,
             stats->draw_calls, stats->verts);
    ui_label(ui, FONT_MONO, 11.0f, th->text_muted, false, buf);
    ui_box_end(ui);
}

void app_view_render(Ui *ui, const AppState *st, const AppFrameStats *stats, ActionQueue *actions) {
    ShortcutHelpOverlayData help_ov = {
        .actions = actions,
        .mouse_x = ui->in.mouse_x,
        .mouse_y = ui->in.mouse_y,
        .mouse_inside = ui->in.mouse_inside,
        .mouse_released = ui->in.mouse_released
    };
    if (st->show_shortcut_help) {
        /* Block underlying widgets, scroll containers, and focused text fields while modal is open. */
        ui->in.mouse_inside = false;
        ui->in.mouse_down = false;
        ui->in.mouse_pressed = false;
        ui->in.mouse_released = false;
        ui->in.mouse_clicks = 0;
        ui->in.wheel_y = 0.0f;
        ui->in.key_count = 0;
        ui->in.text_input[0] = '\0';
        ui->in.ime_editing = false;
        ui->in.ime_text[0] = '\0';
    }

    ui_row_begin(ui, ui_grow(1.0f), ui_grow(1.0f), 0.0f, UI_ALIGN_STRETCH);
    {
        render_sidebar(ui, st, actions);
        ui_divider(ui, true);

        ui_col_begin(ui, ui_grow(1.0f), ui_grow(1.0f), 0.0f, UI_ALIGN_STRETCH);
        {
            render_header(ui, st, actions);

            ui_scroll_begin(ui, "main_scroll", ui_grow(1.0f), ui_grow(1.0f),
                            ui_pad_all(ui->theme.gap_lg), ui->theme.gap_lg);
            {
                if (st->route == ROUTE_OVERVIEW) {
                    view_overview_render(ui, st, actions);
                } else if (st->route == ROUTE_TYPOGRAPHY) {
                    view_typography_render(ui, st, actions);
                } else if (st->route == ROUTE_TABLE) {
                    view_table_render(ui, st, actions);
                } else if (st->route == ROUTE_CHARTS) {
                    view_charts_render(ui, st, actions);
                } else {
                    view_workbench_render(ui, st, actions);
                }
            }
            ui_box_end(ui);

            render_statusbar(ui, st, stats);
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    if (st->show_shortcut_help) {
        ui_overlay_push(ui, draw_shortcut_help_overlay, &help_ov, sizeof help_ov);
    }
}
