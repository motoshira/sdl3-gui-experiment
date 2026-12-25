#include "app/views.h"

#include <stdio.h>

static void render_placeholder_view(Ui *ui, AppRoute route, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    static const char *const MILESTONES[ROUTE_COUNT] = {"M1", "M2", "M3", "M3", "M4"};
    static const char *const DESCRIPTIONS[ROUTE_COUNT] = {
        "",
        "Planned for M2: Latin + Japanese fallback typography hierarchy, UTF-8 wrapping, text input with caret/selection, clipboard, and Japanese IME composition.",
        "Planned for M3: Sticky header data table, right-aligned numeric columns, click-to-sort, row selection, and smooth wheel scrolling with mixed Latin/Japanese records.",
        "Planned for M3: Vector-style line, bar, and area charts on Canvas with grid ticks, legends, interactive hover crosshair, and floating tooltips.",
        "Planned for M4: Integrated tool workbench combining global navigation, summary cards, filterable data table, live vector chart, and IME-enabled search."
    };

    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
        ui_label(ui, FONT_UI_BOLD, 18.0f, th->text, false, app_route_title(route));
        ui_badge(ui, MILESTONES[route], th->accent_soft, th->accent, true, th->accent);
        ui_box_end(ui);

        ui_label(ui, FONT_UI, 13.5f, th->text_secondary, true, DESCRIPTIONS[route]);

        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
        if (ui_button(ui, "back_overview", "Back to Overview", UI_BTN_PRIMARY, false, "1", ui_fit())) {
            action_queue_push(actions, ACT_SET_ROUTE, ROUTE_OVERVIEW);
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);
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
            ui_label(ui, FONT_MONO, 10.5f, th->text_muted, false, "M3 Table & Charts");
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
                    render_placeholder_view(ui, st->route, actions);
                }
            }
            ui_box_end(ui);

            render_statusbar(ui, st, stats);
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);
}
