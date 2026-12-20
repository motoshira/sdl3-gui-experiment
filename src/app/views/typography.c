#include "app/views.h"
#include "util/utf8.h"

#include <stdio.h>
#include <string.h>

static void render_field_header(Ui *ui, const char *title, const char *role_tag, const char *value, bool focused) {
    const UiTheme *th = &ui->theme;
    size_t bytes = value ? strlen(value) : 0;
    size_t chars = utf8_count_chars(value ? value : "", bytes);
    char meta[64];
    snprintf(meta, sizeof meta, "%zu chars  /  %zu B", chars, bytes);

    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
    {
        ui_label(ui, FONT_UI_BOLD, 13.0f, th->text, false, title);
        ui_badge(ui, role_tag, th->surface_alt, th->text_muted, false, th->accent);
        if (focused) {
            ui_badge(ui, "FOCUSED", th->accent_soft, th->accent, true, th->accent);
        }
        ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
        ui_label(ui, FONT_MONO, 11.0f, th->text_muted, false, meta);
    }
    ui_box_end(ui);
}

static void render_font_row(Ui *ui, const char *role_name, FontRole role) {
    const UiTheme *th = &ui->theme;
    const char *primary = text_resolved_primary(ui->te, role);
    const char *fallback = text_resolved_fallback(ui->te, role);

    ui_col_begin(ui, ui_grow(1.0f), ui_fit(), 4.0f, UI_ALIGN_STRETCH);
    {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
        ui_badge(ui, role_name, th->accent_soft, th->accent, false, th->accent);
        char skip_buf[48];
        snprintf(skip_buf, sizeof skip_buf, "14dp -> skip %.1fdp", text_line_skip(ui->te, role, 14.0f));
        ui_label(ui, FONT_MONO, 11.0f, th->text_muted, false, skip_buf);
        ui_box_end(ui);

        char pbuf[320];
        snprintf(pbuf, sizeof pbuf, "Primary:  %s", (primary && primary[0]) ? primary : "(none)");
        ui_label(ui, FONT_MONO, 11.0f, th->text_secondary, true, pbuf);

        char fbuf[320];
        snprintf(fbuf, sizeof fbuf, "Fallback: %s", (fallback && fallback[0]) ? fallback : "(none)");
        ui_label(ui, FONT_MONO, 11.0f, th->text_muted, true, fbuf);
    }
    ui_box_end(ui);
}

static void render_scale_row(Ui *ui, const char *token, FontRole role, float size_dp, Color color, const char *sample) {
    const UiTheme *th = &ui->theme;
    const char *fam = (role == FONT_UI_BOLD) ? "UI_BOLD" : (role == FONT_MONO ? "MONO" : "UI");
    char spec_buf[64];
    snprintf(spec_buf, sizeof spec_buf, "%.1fdp  %s", size_dp, fam);

    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 16.0f, UI_ALIGN_CENTER);
    {
        ui_col_begin(ui, ui_px(176.0f), ui_fit(), 3.0f, UI_ALIGN_START);
        ui_label(ui, FONT_UI_BOLD, 12.0f, th->text_secondary, false, token);
        ui_label(ui, FONT_MONO, 10.5f, th->text_muted, false, spec_buf);
        ui_box_end(ui);

        ui_label(ui, role, size_dp, color, true, sample);
    }
    ui_box_end(ui);
}

void view_typography_render(Ui *ui, const AppState *st, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    ui_push_id(ui, "typography");

    /* Top 2-column section: Interactive IME inputs (left) + Resolved fonts & wrap specimen (right) */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_lg, UI_ALIGN_START);
    {
        /* Left column: Interactive IME & UTF-8 Text Input */
        ui_col_begin(ui, ui_grow(1.55f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
        {
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
                {
                    ui_label(ui, FONT_UI_BOLD, 15.5f, th->text, false, "Interactive UTF-8 & Japanese IME Input");
                    ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

                    if (ui->in.ime_editing) {
                        ui_badge(ui, "IME Composing", th->warning_soft, th->warning, true, th->warning);
                    } else if (ui_has_focus(ui)) {
                        ui_badge(ui, "Text Input Active", th->success_soft, th->success, true, th->success);
                    } else {
                        ui_badge(ui, "Idle", th->surface_alt, th->text_muted, true, th->text_muted);
                    }

                    if (ui_button(ui, "btn_reset_typo", "Reset", UI_BTN_GHOST, false, NULL, ui_fit())) {
                        action_queue_push(actions, ACT_RESET_TYPOGRAPHY, 0);
                    }
                }
                ui_box_end(ui);

                ui_label(ui, FONT_UI, 12.5f, th->text_muted, true,
                         "Click to focus and test Japanese IME preedit, candidate window tracking (SDL_SetTextInputArea), click-to-caret, drag/Shift selection, and Cmd/Ctrl+C/X/V. Unmodified 1..5 / T / B shortcuts are suspended while focused.");

                ui_divider(ui, false);

                /* Field 1: Single-line UI proportional */
                render_field_header(ui, "Single-line Title", "FONT_UI 14dp", st->typo_title, ui_is_focused(ui, "inp_title"));
                {
                    UiTextInputSpec spec = {
                        .font_role = FONT_UI,
                        .font_size = 14.0f,
                        .placeholder = "Type Latin or Japanese text...",
                        .w = ui_grow(1.0f),
                        .h = ui_px(38.0f),
                        .multiline = false,
                        .max_bytes = APP_TEXT_MAX
                    };
                    char edited[APP_TEXT_MAX];
                    if (ui_text_input(ui, "inp_title", &spec, st->typo_title, edited, sizeof edited)) {
                        action_queue_push_text(actions, ACT_SET_TEXT, TEXT_FIELD_TITLE, edited);
                    }
                }

                /* Field 2: Single-line Monospace */
                render_field_header(ui, "Monospace Command", "FONT_MONO 13dp", st->typo_mono, ui_is_focused(ui, "inp_mono"));
                {
                    UiTextInputSpec spec = {
                        .font_role = FONT_MONO,
                        .font_size = 13.0f,
                        .placeholder = "Enter command or identifier...",
                        .w = ui_grow(1.0f),
                        .h = ui_px(38.0f),
                        .multiline = false,
                        .max_bytes = APP_TEXT_MAX
                    };
                    char edited[APP_TEXT_MAX];
                    if (ui_text_input(ui, "inp_mono", &spec, st->typo_mono, edited, sizeof edited)) {
                        action_queue_push_text(actions, ACT_SET_TEXT, TEXT_FIELD_MONO, edited);
                    }
                }

                /* Field 3: Multi-line wrapped notes */
                render_field_header(ui, "Multi-line Notes", "FONT_UI 13.5dp · Wrap", st->typo_notes, ui_is_focused(ui, "inp_notes"));
                {
                    UiTextInputSpec spec = {
                        .font_role = FONT_UI,
                        .font_size = 13.5f,
                        .placeholder = "Type multi-line text or press Enter for a new line...",
                        .w = ui_grow(1.0f),
                        .h = ui_px(124.0f),
                        .multiline = true,
                        .max_bytes = APP_NOTES_MAX
                    };
                    char edited[APP_NOTES_MAX];
                    if (ui_text_input(ui, "inp_notes", &spec, st->typo_notes, edited, sizeof edited)) {
                        action_queue_push_text(actions, ACT_SET_TEXT, TEXT_FIELD_NOTES, edited);
                    }
                }

                /* Live IME telemetry strip */
                UiBoxSpec strip = {
                    .dir = UI_DIR_ROW,
                    .w = ui_grow(1.0f),
                    .h = ui_fit(),
                    .pad = ui_pad_xy(12.0f, 8.0f),
                    .gap = 12.0f,
                    .cross_align = UI_ALIGN_CENTER,
                    .bg = th->surface_alt,
                    .border = th->border,
                    .border_w = 1.0f,
                    .radius = th->radius_sm
                };
                ui_box_begin(ui, &strip);
                {
                    char ime_info[256];
                    if (ui->in.ime_editing) {
                        snprintf(ime_info, sizeof ime_info, "Preedit: \"%s\" (start=%d, len=%d)",
                                 ui->in.ime_text, ui->in.ime_start, ui->in.ime_length);
                    } else {
                        snprintf(ime_info, sizeof ime_info, "Edit keys: Opt/Ctrl+Arrow (word) · Cmd+Arrow/Home/End · Cmd/Ctrl+A/C/X/V · Esc (blur)");
                    }
                    ui_label(ui, FONT_MONO, 11.0f, ui->in.ime_editing ? th->warning : th->text_muted, true, ime_info);
                }
                ui_box_end(ui);
            }
            ui_box_end(ui);
        }
        ui_box_end(ui);

        /* Right column: Resolved Fonts + Wrapping Specimen */
        ui_col_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
        {
            /* Resolved Fonts Card */
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
                ui_label(ui, FONT_UI_BOLD, 15.0f, th->text, false, "Resolved Fonts");
                ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
                ui_badge(ui, "config/fonts.json", th->surface_alt, th->text_muted, false, th->accent);
                ui_box_end(ui);

                ui_divider(ui, false);
                render_font_row(ui, "FONT_UI", FONT_UI);
                ui_divider(ui, false);
                render_font_row(ui, "FONT_UI_BOLD", FONT_UI_BOLD);
                ui_divider(ui, false);
                render_font_row(ui, "FONT_MONO", FONT_MONO);
            }
            ui_box_end(ui);

            /* Wrapping & Line Skip Specimen Card */
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
                ui_label(ui, FONT_UI_BOLD, 15.0f, th->text, false, "Wrapping & Line Skip");
                ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
                if (ui_button(ui, "btn_wrap_w", st->typo_narrow_wrap ? "Width: 280dp" : "Width: Fluid",
                              UI_BTN_SECONDARY, st->typo_narrow_wrap, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_TOGGLE_TYPO_WRAP, 0);
                }
                ui_box_end(ui);

                ui_divider(ui, false);

                UiBoxSpec wrap_box = {
                    .dir = UI_DIR_COL,
                    .w = st->typo_narrow_wrap ? ui_px(280.0f) : ui_grow(1.0f),
                    .h = ui_fit(),
                    .pad = ui_pad_all(12.0f),
                    .gap = 10.0f,
                    .cross_align = UI_ALIGN_STRETCH,
                    .bg = th->surface_alt,
                    .border = th->border,
                    .border_w = 1.0f,
                    .radius = th->radius_sm
                };
                ui_box_begin(ui, &wrap_box);
                {
                    ui_label(ui, FONT_UI, 13.0f, th->text_secondary, true,
                             "TTF_SetFontLineSkip を 1.42x に調整することで、Helvetica Neue とヒラギノ角ゴシックが混在する日本語・欧文の長文でも行間が詰まらず読みやすく折り返されます。");
                    ui_divider(ui, false);
                    ui_label(ui, FONT_MONO, 12.0f, th->text_muted, true,
                             "const char *msg = \"日本語フォールバックと等幅フォント(Menlo)の混在ラップ確認 0123456789\";");
                }
                ui_box_end(ui);
            }
            ui_box_end(ui);
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    /* Bottom full-width card: Type Scale Hierarchy */
    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
        ui_label(ui, FONT_UI_BOLD, 15.5f, th->text, false, "Type Scale Hierarchy");
        ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
        ui_badge(ui, "TTF_AddFallbackFont", th->accent_soft, th->accent, true, th->accent);
        ui_box_end(ui);

        ui_divider(ui, false);

        render_scale_row(ui, "Display", FONT_UI_BOLD, 24.0f, th->text,
                         "Design System / デザインシステム基盤");
        ui_divider(ui, false);
        render_scale_row(ui, "Title", FONT_UI_BOLD, 18.0f, th->text,
                         "Workspace Overview — 日本語と欧文の見出しバランス");
        ui_divider(ui, false);
        render_scale_row(ui, "Heading", FONT_UI_BOLD, 15.0f, th->text,
                         "Section Heading / セクション見出しとラベル強調");
        ui_divider(ui, false);
        render_scale_row(ui, "Body", FONT_UI, 13.5f, th->text_secondary,
                         "Practical desktop GUI built in pure C11 with SDL3_ttf. 句読点・括弧「」・数字 1,234.56 の視認性を検証します。");
        ui_divider(ui, false);
        render_scale_row(ui, "Caption", FONT_UI, 11.5f, th->text_muted,
                         "Muted caption text / 補足説明・ステータスバー・タイムスタンプ (2026-12-20 23:30 JST)");
        ui_divider(ui, false);
        render_scale_row(ui, "Mono Code", FONT_MONO, 13.0f, th->text,
                         "TTF_GetTextSubStringForPoint(t, px, py, &sub);  // 日本語コメント 0x4F8CFF");
        ui_divider(ui, false);
        render_scale_row(ui, "Mono Metric", FONT_MONO, 18.0f, th->accent,
                         "1280x800 @2.0x  |  16.67ms  |  99.98%");
    }
    ui_box_end(ui);

    ui_pop_id(ui);
}
