#include "app/views.h"

#include <stdio.h>

static bool card_matches_filter(const ProjectCard *c, OverviewFilter f) {
    if (f == FILTER_ALL) return true;
    if (f == FILTER_ACTIVE) return c->status == CARD_STATUS_ACTIVE;
    if (f == FILTER_WARNING) return c->status == CARD_STATUS_WARNING;
    return true;
}

static void render_kpi_card(Ui *ui, const char *label, const char *value, const char *sub, Color dot_c) {
    const UiTheme *th = &ui->theme;
    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
        ui_badge(ui, label, th->surface_alt, th->text_muted, true, dot_c);
        ui_box_end(ui);

        ui_label(ui, FONT_MONO, 24.0f, th->text, false, value);
        ui_label(ui, FONT_UI, 12.0f, th->text_muted, true, sub);
    }
    ui_box_end(ui);
}

static void render_project_card(Ui *ui, const ProjectCard *c, int index, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    char scope[32];
    snprintf(scope, sizeof scope, "proj_%d", index);
    ui_push_id(ui, scope);

    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        /* Top row: title + badges */
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
        {
            ui_label(ui, FONT_UI_BOLD, 14.5f, th->text, true, c->title);
            if (c->pinned) {
                ui_badge(ui, "PIN", th->accent_soft, th->accent, false, th->accent);
            }
            ui_badge(ui, c->tag, th->surface_alt, th->text_secondary, false, th->accent);

            if (c->status == CARD_STATUS_READY) {
                ui_badge(ui, "Ready", th->success_soft, th->success, true, th->success);
            } else if (c->status == CARD_STATUS_WARNING) {
                ui_badge(ui, "Attention", th->warning_soft, th->warning, true, th->warning);
            } else {
                ui_badge(ui, "Active", th->accent_soft, th->accent, true, th->accent);
            }
        }
        ui_box_end(ui);

        /* Description */
        ui_label(ui, FONT_UI, 13.0f, th->text_secondary, true, c->summary);

        /* Progress row */
        Color bar_c = (c->status == CARD_STATUS_READY) ? th->success
                    : (c->status == CARD_STATUS_WARNING) ? th->warning
                    : th->accent;
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 12.0f, UI_ALIGN_CENTER);
        {
            ui_progress(ui, (float)c->progress / 100.0f, 6.0f, bar_c);
            char pct[16];
            snprintf(pct, sizeof pct, "%3d%%", c->progress);
            ui_label(ui, FONT_MONO, 12.0f, th->text_muted, false, pct);
        }
        ui_box_end(ui);

        /* Card actions */
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
        {
            if (ui_button(ui, "pin", c->pinned ? "Pinned" : "Pin", UI_BTN_SECONDARY, c->pinned, NULL, ui_fit())) {
                action_queue_push(actions, ACT_TOGGLE_CARD_PIN, index);
            }
            if (c->progress < 100) {
                if (ui_button(ui, "advance", "+15% Progress", UI_BTN_GHOST, false, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_ADVANCE_CARD_PROGRESS, index);
                }
            }
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    ui_pop_id(ui);
}

static void render_shortcut_row(Ui *ui, const char *key, const char *desc) {
    const UiTheme *th = &ui->theme;
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
    ui_label(ui, FONT_UI, 12.5f, th->text_secondary, true, desc);
    ui_badge(ui, key, th->surface_alt, th->text, false, th->accent);
    ui_box_end(ui);
}

void view_overview_render(Ui *ui, const AppState *st, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    ui_push_id(ui, "overview");

    /* Compute KPI stats from immutable AppState */
    int active_n = 0, pinned_n = 0, prog_sum = 0;
    for (int i = 0; i < APP_CARD_COUNT; i++) {
        if (st->cards[i].status == CARD_STATUS_ACTIVE) active_n++;
        if (st->cards[i].pinned) pinned_n++;
        prog_sum += st->cards[i].progress;
    }
    int avg_prog = prog_sum / APP_CARD_COUNT;

    char v_active[32], v_avg[32], v_pinned[32], v_actions[32];
    snprintf(v_active, sizeof v_active, "%d / %d", active_n, APP_CARD_COUNT);
    snprintf(v_avg, sizeof v_avg, "%d%%", avg_prog);
    snprintf(v_pinned, sizeof v_pinned, "%d", pinned_n);
    snprintf(v_actions, sizeof v_actions, "%d", st->action_count);

    /* KPI Row */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
    {
        render_kpi_card(ui, "ACTIVE", v_active, "Components in progress", th->accent);
        render_kpi_card(ui, "PROGRESS", v_avg, "Overall milestone completion", th->success);
        render_kpi_card(ui, "PINNED", v_pinned, "Pinned focus tracks", th->warning);
        render_kpi_card(ui, "ACTIONS", v_actions, "Dispatched state intents", th->accent);
    }
    ui_box_end(ui);

    /* Main 2-column section */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_lg, UI_ALIGN_START);
    {
        /* Left column (64%): Filter bar + Project cards */
        ui_col_begin(ui, ui_grow(1.8f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
        {
            ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
            {
                ui_label(ui, FONT_UI_BOLD, 15.5f, th->text, false, "Component Tracks");
                ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

                if (ui_button(ui, "flt_all", "All", UI_BTN_SECONDARY, st->filter == FILTER_ALL, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_SET_FILTER, FILTER_ALL);
                }
                if (ui_button(ui, "flt_active", "Active", UI_BTN_SECONDARY, st->filter == FILTER_ACTIVE, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_SET_FILTER, FILTER_ACTIVE);
                }
                if (ui_button(ui, "flt_warn", "Attention", UI_BTN_SECONDARY, st->filter == FILTER_WARNING, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_SET_FILTER, FILTER_WARNING);
                }
                if (ui_button(ui, "btn_reset", "Reset", UI_BTN_GHOST, false, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_RESET_OVERVIEW, 0);
                }
            }
            ui_box_end(ui);

            int shown = 0;
            for (int i = 0; i < APP_CARD_COUNT; i++) {
                if (card_matches_filter(&st->cards[i], st->filter)) {
                    render_project_card(ui, &st->cards[i], i, actions);
                    shown++;
                }
            }
            if (shown == 0) {
                ui_card_begin(ui, ui_grow(1.0f), ui_fit());
                ui_label(ui, FONT_UI, 13.5f, th->text_muted, true, "No cards match the current filter.");
                ui_box_end(ui);
            }
        }
        ui_box_end(ui);

        /* Right column (36%): Controls + Shortcuts */
        ui_col_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
        {
            /* Display Settings Card */
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                ui_col_begin(ui, ui_grow(1.0f), ui_fit(), 3.0f, UI_ALIGN_STRETCH);
                ui_label(ui, FONT_UI_BOLD, 15.0f, th->text, false, "Display Controls");
                ui_label(ui, FONT_UI, 12.0f, th->text_muted, true,
                         "Immediate-mode toggles dispatching typed actions to AppState.");
                ui_box_end(ui);

                ui_divider(ui, false);

                if (ui_toggle(ui, "tg_dark", "Dark Theme", "Switch between Dark and Light themes", st->dark_theme)) {
                    action_queue_push(actions, ACT_TOGGLE_THEME, 0);
                }
                if (ui_toggle(ui, "tg_density", "Compact Density", "Reduce card padding and spacing", st->compact_density)) {
                    action_queue_push(actions, ACT_TOGGLE_DENSITY, 0);
                }
                if (ui_toggle(ui, "tg_shadows", "Card Shadows", "Toggle layered card drop shadows", st->show_shadows)) {
                    action_queue_push(actions, ACT_TOGGLE_SHADOWS, 0);
                }
                if (ui_toggle(ui, "tg_sync", "Auto Sync", "Simulated background sync toggle", st->auto_sync)) {
                    action_queue_push(actions, ACT_TOGGLE_AUTOSYNC, 0);
                }
            }
            ui_box_end(ui);

            /* Keyboard Shortcuts Card */
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                ui_label(ui, FONT_UI_BOLD, 15.0f, th->text, false, "Shortcuts");
                ui_divider(ui, false);
                render_shortcut_row(ui, "Cmd+1..5 / 1..5", "Switch view");
                render_shortcut_row(ui, "Cmd+T / T", "Toggle theme");
                render_shortcut_row(ui, "Cmd+B / B", "Toggle navigation sidebar");
                render_shortcut_row(ui, "Wheel", "Scroll content vertically");
                render_shortcut_row(ui, "Esc", "Quit application");
            }
            ui_box_end(ui);
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    ui_pop_id(ui);
}
