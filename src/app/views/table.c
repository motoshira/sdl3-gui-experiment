#include "app/views.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TABLE_ROW_COUNT 120

typedef enum {
    REC_HEALTHY = 0,
    REC_DEGRADED = 1,
    REC_CRITICAL = 2
} RecordStatus;

typedef struct {
    int id;
    char name[96];
    const char *region;
    RecordStatus status;
    float p95_ms;
    int throughput;
    float delta_pct;
} TableRecord;

static TableRecord g_records[TABLE_ROW_COUNT];
static bool g_records_ready = false;

static void ensure_records(void) {
    if (g_records_ready) return;

    static const char *const SERVICES[] = {
        "Auth Gateway / 認証ゲートウェイ",
        "Billing Worker / 課金バッチ処理",
        "Search Indexer / 全文検索エンジン",
        "Media Transcoder / 動画変換ノード",
        "Session Store / セッション管理",
        "Edge Router / エッジ配信プロキシ",
        "Telemetry Ingest / 計測収集パイプライン",
        "Notification Hub / 通知配信サービス",
        "Schema Registry / スキーマ管理",
        "Vector Cache / ベクトル検索キャッシュ",
        "Audit Logger / 監査ログ記録",
        "Payment Relay / 決済リレー"
    };
    static const char *const REGIONS[] = {
        "Tokyo / 東京",
        "Osaka / 大阪",
        "US-West",
        "EU-Central",
        "Singapore"
    };

    const int n_svc = (int)(sizeof(SERVICES) / sizeof(SERVICES[0]));
    const int n_reg = (int)(sizeof(REGIONS) / sizeof(REGIONS[0]));

    uint32_t seed = 0x5EED1234u;
    for (int i = 0; i < TABLE_ROW_COUNT; i++) {
        seed = seed * 1664525u + 1013904223u;
        uint32_t r1 = (seed >> 8) & 0xFFFFu;
        seed = seed * 1664525u + 1013904223u;
        uint32_t r2 = (seed >> 8) & 0xFFFFu;
        seed = seed * 1664525u + 1013904223u;
        uint32_t r3 = (seed >> 8) & 0xFFFFu;

        int svc_idx = i % n_svc;
        int tier = (i / n_svc) + 1;
        int reg_idx = (i * 3 + (int)(r1 % 5u)) % n_reg;

        RecordStatus st = REC_HEALTHY;
        uint32_t sp = r1 % 100u;
        if (sp >= 88u) st = REC_CRITICAL;
        else if (sp >= 68u) st = REC_DEGRADED;

        float base_lat = (st == REC_CRITICAL) ? 140.0f : (st == REC_DEGRADED ? 48.0f : 9.0f);
        float spread = (st == REC_CRITICAL) ? 260.0f : (st == REC_DEGRADED ? 95.0f : 38.0f);
        float p95 = base_lat + ((float)(r2 % 1000u) / 1000.0f) * spread;
        int tput = 240 + (int)(r3 % 18200u);
        float delta = ((float)((int)(r2 % 480u) - 210)) * 0.1f;

        TableRecord *rec = &g_records[i];
        rec->id = 1001 + i;
        snprintf(rec->name, sizeof rec->name, "%s #%02d", SERVICES[svc_idx], tier);
        rec->region = REGIONS[reg_idx];
        rec->status = st;
        rec->p95_ms = p95;
        rec->throughput = tput;
        rec->delta_pct = delta;
    }
    g_records_ready = true;
}

static TableSortCol g_sort_col = TABLE_COL_ID;
static bool g_sort_asc = true;

static int cmp_records(const void *a, const void *b) {
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    const TableRecord *ra = &g_records[ia];
    const TableRecord *rb = &g_records[ib];
    int cmp = 0;

    switch (g_sort_col) {
    case TABLE_COL_ID:
        cmp = (ra->id < rb->id) ? -1 : (ra->id > rb->id ? 1 : 0);
        break;
    case TABLE_COL_NAME:
        cmp = strcmp(ra->name, rb->name);
        break;
    case TABLE_COL_REGION:
        cmp = strcmp(ra->region, rb->region);
        break;
    case TABLE_COL_STATUS:
        cmp = ((int)ra->status < (int)rb->status) ? -1 : ((int)ra->status > (int)rb->status ? 1 : 0);
        break;
    case TABLE_COL_LATENCY:
        cmp = (ra->p95_ms < rb->p95_ms) ? -1 : (ra->p95_ms > rb->p95_ms ? 1 : 0);
        break;
    case TABLE_COL_THROUGHPUT:
        cmp = (ra->throughput < rb->throughput) ? -1 : (ra->throughput > rb->throughput ? 1 : 0);
        break;
    case TABLE_COL_DELTA:
        cmp = (ra->delta_pct < rb->delta_pct) ? -1 : (ra->delta_pct > rb->delta_pct ? 1 : 0);
        break;
    default:
        break;
    }

    if (cmp == 0) cmp = (ra->id < rb->id) ? -1 : (ra->id > rb->id ? 1 : 0);
    return g_sort_asc ? cmp : -cmp;
}

static void format_int_commas(int val, char *buf, size_t cap) {
    if (val >= 1000) {
        snprintf(buf, cap, "%d,%03d", val / 1000, val % 1000);
    } else {
        snprintf(buf, cap, "%d", val);
    }
}

static const char *status_label(RecordStatus st) {
    switch (st) {
    case REC_HEALTHY:  return "Healthy";
    case REC_DEGRADED: return "Degraded";
    case REC_CRITICAL: return "Critical";
    default:           return "Unknown";
    }
}

typedef struct {
    float x[TABLE_COL_COUNT];
    float w[TABLE_COL_COUNT];
} ColLayout;

static ColLayout compute_col_layout(float table_x, float table_w) {
    ColLayout c = {0};
    float scrollbar_w = 10.0f;
    float usable = SDL_max(460.0f, table_w - scrollbar_w);

    float w_id = 74.0f;
    float w_reg = 122.0f;
    float w_st = 110.0f;
    float w_lat = 98.0f;
    float w_tput = 100.0f;
    float w_delta = 86.0f;
    float fixed = w_id + w_reg + w_st + w_lat + w_tput + w_delta;
    float w_name = SDL_max(160.0f, usable - fixed);

    float widths[TABLE_COL_COUNT] = {w_id, w_name, w_reg, w_st, w_lat, w_tput, w_delta};
    float cx = table_x;
    for (int i = 0; i < TABLE_COL_COUNT; i++) {
        c.x[i] = cx;
        c.w[i] = widths[i];
        cx += widths[i];
    }
    return c;
}

typedef struct {
    float anchor_x;
    float anchor_y;
    int rec_index;
} StatusTooltipData;

static void draw_status_tooltip(Ui *ui, void *user) {
    const StatusTooltipData *d = user;
    const TableRecord *r = &g_records[d->rec_index];
    const UiTheme *th = &ui->theme;

    char l0[96], l1[96], l2[96];
    snprintf(l0, sizeof l0, "ID #%d  |  %s", r->id, r->region);
    snprintf(l1, sizeof l1, "P95 Latency: %.1f ms", r->p95_ms);
    char tbuf[32];
    format_int_commas(r->throughput, tbuf, sizeof tbuf);
    snprintf(l2, sizeof l2, "Throughput: %s req/s (%+.1f%%)", tbuf, r->delta_pct);

    const char *lines[3] = {l0, l1, l2};
    Color dot_c = (r->status == REC_HEALTHY) ? th->success
                : (r->status == REC_DEGRADED ? th->warning : th->danger);
    Color dots[3] = {dot_c, color_rgba(0, 0, 0, 0), color_rgba(0, 0, 0, 0)};

    ui_tooltip_draw(ui, d->anchor_x, d->anchor_y, r->name, lines, dots, 3);
}

typedef struct {
    int indices[TABLE_ROW_COUNT];
    int row_count;
    TableSortCol sort_col;
    bool sort_asc;
    int selected_id;
    int hovered_header;
    int hovered_row;
    float header_h;
    float row_h;
    float scroll_y;
    float content_h;
} TableDrawData;

static void draw_table_widget(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const TableDrawData *d = user;
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    if (ui->shadows_enabled) {
        cv_shadow_rrect(cv, rect.x, rect.y, rect.w, rect.h, th->radius_md, 6.0f, th->shadow);
    }
    cv_rrect(cv, rect.x, rect.y, rect.w, rect.h, th->radius_md, th->surface);

    ColLayout col = compute_col_layout(rect.x, rect.w);
    float hdr_h = d->header_h;
    float body_y = rect.y + hdr_h;
    float body_h = SDL_max(0.0f, rect.h - hdr_h);

    /* Clip everything inside the table frame */
    cv_clip_push(cv, rect.x + 1.0f, rect.y + 1.0f, SDL_max(0.0f, rect.w - 2.0f), SDL_max(0.0f, rect.h - 2.0f));

    /* Sticky Header Background */
    cv_rect(cv, rect.x, rect.y, rect.w, hdr_h, th->surface_alt);
    cv_rect(cv, rect.x, body_y - 1.0f, rect.w, 1.0f, th->border_strong);

    static const char *const HEADERS[TABLE_COL_COUNT] = {
        "ID", "Service / Component", "Region", "Status", "P95 (ms)", "Req/s", "Delta"
    };
    static const bool RIGHT_ALIGN[TABLE_COL_COUNT] = {
        false, false, false, false, true, true, true
    };

    for (int c = 0; c < TABLE_COL_COUNT; c++) {
        bool is_sort = (d->sort_col == (TableSortCol)c);
        bool is_hov = (d->hovered_header == c);
        if (is_hov) {
            cv_rect(cv, col.x[c], rect.y, col.w[c], hdr_h - 1.0f, th->surface_hover);
        }

        FontRole role = is_sort ? FONT_UI_BOLD : FONT_MONO;
        float fsz = is_sort ? 11.5f : 11.0f;
        Color fg = is_sort ? th->accent : (is_hov ? th->text : th->text_muted);

        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, role, fsz, HEADERS[c], 0.0f, &tw, &th_px);
        float ty = rect.y + (hdr_h - th_px) * 0.5f;
        float pad_x = 12.0f;
        float ind_space = is_sort ? 12.0f : 0.0f;

        float tx;
        float ind_x;
        if (RIGHT_ALIGN[c]) {
            tx = col.x[c] + col.w[c] - pad_x - tw - ind_space;
            ind_x = col.x[c] + col.w[c] - pad_x - 4.0f;
        } else {
            tx = col.x[c] + pad_x;
            ind_x = tx + tw + 8.0f;
        }
        text_draw(te, cv, role, fsz, tx, ty, 0.0f, fg, HEADERS[c]);

        if (is_sort) {
            float cy = rect.y + hdr_h * 0.5f;
            if (d->sort_asc) {
                cv_tri(cv, ind_x - 3.5f, cy + 2.0f, ind_x + 3.5f, cy + 2.0f, ind_x, cy - 3.0f, th->accent);
            } else {
                cv_tri(cv, ind_x - 3.5f, cy - 2.0f, ind_x + 3.5f, cy - 2.0f, ind_x, cy + 3.0f, th->accent);
            }
        }
    }

    /* Virtualized Scrollable Body */
    cv_clip_push(cv, rect.x, body_y, rect.w, body_h);

    if (d->row_count == 0) {
        const char *empty = "No matching records for the current status filter.";
        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, FONT_UI, 13.0f, empty, 0.0f, &tw, &th_px);
        text_draw(te, cv, FONT_UI, 13.0f,
                  rect.x + (rect.w - tw) * 0.5f, body_y + (body_h - th_px) * 0.5f,
                  0.0f, th->text_muted, empty);
    } else {
        int first = (int)floorf(d->scroll_y / d->row_h);
        int visible = (int)ceilf(body_h / d->row_h) + 2;
        if (first < 0) first = 0;
        int last = SDL_min(d->row_count, first + visible);

        float pad_x = 12.0f;
        for (int row = first; row < last; row++) {
            const TableRecord *r = &g_records[d->indices[row]];
            float ry = body_y + (float)row * d->row_h - d->scroll_y;
            bool selected = (r->id == d->selected_id);
            bool hovered = (row == d->hovered_row);

            if (selected) {
                cv_rect(cv, rect.x, ry, rect.w, d->row_h, th->accent_soft);
                cv_rect(cv, rect.x, ry, 3.0f, d->row_h, th->accent);
            } else if (hovered) {
                cv_rect(cv, rect.x, ry, rect.w, d->row_h, th->surface_hover);
            } else if ((row & 1) == 1) {
                cv_rect(cv, rect.x, ry, rect.w, d->row_h, color_alpha(th->surface_alt, th->dark ? 0.35f : 0.45f));
            }
            cv_rect(cv, rect.x, ry + d->row_h - 1.0f, rect.w, 1.0f, color_alpha(th->border, 0.55f));

            /* Col 0: ID (Mono, left) */
            char id_buf[16];
            snprintf(id_buf, sizeof id_buf, "#%d", r->id);
            float lh_m = text_line_height(te, FONT_MONO, 12.0f);
            text_draw(te, cv, FONT_MONO, 12.0f, col.x[0] + pad_x, ry + (d->row_h - lh_m) * 0.5f, 0.0f,
                      selected ? th->accent : th->text_muted, id_buf);

            /* Col 1: Service / Component (UI, left, clipped to column) */
            cv_clip_push(cv, col.x[1] + pad_x, ry, SDL_max(0.0f, col.w[1] - pad_x * 2.0f), d->row_h);
            FontRole name_role = selected ? FONT_UI_BOLD : FONT_UI;
            float lh_u = text_line_height(te, name_role, 12.5f);
            text_draw(te, cv, name_role, 12.5f, col.x[1] + pad_x, ry + (d->row_h - lh_u) * 0.5f, 0.0f,
                      th->text, r->name);
            cv_clip_pop(cv);

            /* Col 2: Region (UI, left, clipped) */
            cv_clip_push(cv, col.x[2] + pad_x, ry, SDL_max(0.0f, col.w[2] - pad_x * 2.0f), d->row_h);
            float lh_r = text_line_height(te, FONT_UI, 12.0f);
            text_draw(te, cv, FONT_UI, 12.0f, col.x[2] + pad_x, ry + (d->row_h - lh_r) * 0.5f, 0.0f,
                      th->text_secondary, r->region);
            cv_clip_pop(cv);

            /* Col 3: Status Badge */
            Color s_bg = (r->status == REC_HEALTHY) ? th->success_soft
                       : (r->status == REC_DEGRADED ? th->warning_soft : th->danger_soft);
            Color s_fg = (r->status == REC_HEALTHY) ? th->success
                       : (r->status == REC_DEGRADED ? th->warning : th->danger);
            const char *sl = status_label(r->status);
            float stw = 0.0f, sth = 0.0f;
            text_measure(te, FONT_MONO, 10.5f, sl, 0.0f, &stw, &sth);
            float bw = stw + 24.0f;
            float bh = 20.0f;
            float bx = col.x[3] + pad_x;
            float by = ry + (d->row_h - bh) * 0.5f;
            cv_rrect(cv, bx, by, bw, bh, bh * 0.5f, s_bg);
            cv_disc(cv, bx + 10.0f, by + bh * 0.5f, 3.0f, s_fg);
            text_draw(te, cv, FONT_MONO, 10.5f, bx + 17.0f, by + (bh - sth) * 0.5f, 0.0f, s_fg, sl);

            /* Col 4: P95 Latency (Mono, right-aligned) */
            char lat_buf[24];
            snprintf(lat_buf, sizeof lat_buf, "%.1f ms", r->p95_ms);
            float lw = 0.0f;
            text_measure(te, FONT_MONO, 12.0f, lat_buf, 0.0f, &lw, NULL);
            Color lat_c = (r->p95_ms >= 150.0f) ? th->danger
                        : (r->p95_ms >= 60.0f ? th->warning : th->text);
            text_draw(te, cv, FONT_MONO, 12.0f,
                      col.x[4] + col.w[4] - pad_x - lw, ry + (d->row_h - lh_m) * 0.5f,
                      0.0f, lat_c, lat_buf);

            /* Col 5: Throughput (Mono, right-aligned) */
            char tp_buf[24];
            format_int_commas(r->throughput, tp_buf, sizeof tp_buf);
            float tpw = 0.0f;
            text_measure(te, FONT_MONO, 12.0f, tp_buf, 0.0f, &tpw, NULL);
            text_draw(te, cv, FONT_MONO, 12.0f,
                      col.x[5] + col.w[5] - pad_x - tpw, ry + (d->row_h - lh_m) * 0.5f,
                      0.0f, th->text_secondary, tp_buf);

            /* Col 6: Delta (Mono, right-aligned) */
            char del_buf[24];
            snprintf(del_buf, sizeof del_buf, "%+.1f%%", r->delta_pct);
            float dw = 0.0f;
            text_measure(te, FONT_MONO, 12.0f, del_buf, 0.0f, &dw, NULL);
            Color del_c = (r->delta_pct > 0.5f) ? th->success
                        : (r->delta_pct < -0.5f ? th->danger : th->text_muted);
            text_draw(te, cv, FONT_MONO, 12.0f,
                      col.x[6] + col.w[6] - pad_x - dw, ry + (d->row_h - lh_m) * 0.5f,
                      0.0f, del_c, del_buf);
        }
    }

    /* Vertical Scrollbar inside table body */
    if (d->content_h > body_h + 1.0f) {
        float track_x = rect.x + rect.w - 7.0f;
        float track_y = body_y + 4.0f;
        float track_h = SDL_max(20.0f, body_h - 8.0f);
        float ratio = body_h / d->content_h;
        float thumb_h = SDL_max(28.0f, track_h * ratio);
        float max_scroll = d->content_h - body_h;
        float scroll_t = (max_scroll > 0.0f) ? (d->scroll_y / max_scroll) : 0.0f;
        float thumb_y = track_y + (track_h - thumb_h) * scroll_t;
        cv_rrect(cv, track_x, track_y, 4.0f, track_h, 2.0f, th->scrollbar_track);
        cv_rrect(cv, track_x, thumb_y, 4.0f, thumb_h, 2.0f, th->scrollbar_thumb);
    }

    cv_clip_pop(cv); /* body clip */
    cv_clip_pop(cv); /* table frame clip */

    /* Crisp border over clipped edges */
    cv_rrect_stroke(cv, rect.x, rect.y, rect.w, rect.h, th->radius_md, 1.0f, th->border);
}

void view_table_render(Ui *ui, const AppState *st, ActionQueue *actions) {
    ensure_records();
    const UiTheme *th = &ui->theme;
    ui_push_id(ui, "table_view");

    /* Build filtered + sorted view index list */
    TableDrawData td = {0};
    int healthy_cnt = 0, degraded_cnt = 0, critical_cnt = 0;
    for (int i = 0; i < TABLE_ROW_COUNT; i++) {
        if (g_records[i].status == REC_HEALTHY) healthy_cnt++;
        else if (g_records[i].status == REC_DEGRADED) degraded_cnt++;
        else critical_cnt++;

        bool keep = (st->table_filter == TABLE_FILTER_ALL) ||
                    (st->table_filter == TABLE_FILTER_HEALTHY && g_records[i].status == REC_HEALTHY) ||
                    (st->table_filter == TABLE_FILTER_DEGRADED && g_records[i].status == REC_DEGRADED) ||
                    (st->table_filter == TABLE_FILTER_CRITICAL && g_records[i].status == REC_CRITICAL);
        if (keep) {
            td.indices[td.row_count++] = i;
        }
    }

    g_sort_col = st->table_sort_col;
    g_sort_asc = st->table_sort_asc;
    if (td.row_count > 1) {
        qsort(td.indices, (size_t)td.row_count, sizeof(int), cmp_records);
    }

    /* Top Toolbar Row */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
    {
        ui_col_begin(ui, ui_fit(), ui_fit(), 2.0f, UI_ALIGN_START);
        ui_label(ui, FONT_UI_BOLD, 16.0f, th->text, false, "Service Telemetry Directory");
        char sub[128];
        snprintf(sub, sizeof sub, "Showing %d of %d mixed Latin/Japanese rows — click column headers to sort",
                 td.row_count, TABLE_ROW_COUNT);
        ui_label(ui, FONT_UI, 12.0f, th->text_muted, false, sub);
        ui_box_end(ui);

        ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

        char b_h[24], b_d[24], b_c[24];
        snprintf(b_h, sizeof b_h, "%d OK", healthy_cnt);
        snprintf(b_d, sizeof b_d, "%d Warn", degraded_cnt);
        snprintf(b_c, sizeof b_c, "%d Crit", critical_cnt);
        ui_badge(ui, b_h, th->success_soft, th->success, true, th->success);
        ui_badge(ui, b_d, th->warning_soft, th->warning, true, th->warning);
        ui_badge(ui, b_c, th->danger_soft, th->danger, true, th->danger);

        static const char *const FILTER_ITEMS[TABLE_FILTER_COUNT] = {
            "Status: All", "Status: Healthy", "Status: Degraded", "Status: Critical"
        };
        int filt = (int)st->table_filter;
        if (ui_dropdown(ui, "tbl_status_filter", FILTER_ITEMS, TABLE_FILTER_COUNT, &filt, ui_px(156.0f))) {
            action_queue_push(actions, ACT_TABLE_SET_FILTER, filt);
        }

        if (ui_button(ui, "tbl_reset", "Reset", UI_BTN_SECONDARY, false, NULL, ui_fit())) {
            action_queue_push(actions, ACT_TABLE_RESET, 0);
        }
    }
    ui_box_end(ui);

    /* Virtualized Data Table Widget */
    float table_h = th->compact ? 450.0f : 510.0f;
    float header_h = th->compact ? 32.0f : 36.0f;
    float row_h = th->compact ? 32.0f : 38.0f;
    float content_h = (float)td.row_count * row_h;

    td.sort_col = st->table_sort_col;
    td.sort_asc = st->table_sort_asc;
    td.selected_id = st->table_selected_id;
    td.hovered_header = -1;
    td.hovered_row = -1;
    td.header_h = header_h;
    td.row_h = row_h;
    td.content_h = content_h;

    /* Query previous frame geometry & scroll state for immediate interaction */
    UiWidgetState *tbl_st = ui_get_state(ui, "data_table_main");
    if (tbl_st && tbl_st->initialized) {
        SDL_FRect r = tbl_st->rect;
        float body_y = r.y + header_h;
        float body_h = SDL_max(1.0f, r.h - header_h);
        float max_scroll = SDL_max(0.0f, content_h - body_h);

        bool hovered = ui_state_hovered(ui, tbl_st);
        if (hovered && fabsf(ui->in.wheel_y) > 0.001f) {
            tbl_st->scroll_target_y += ui->in.wheel_y * 44.0f;
            ui_consume_wheel(ui);
        }

        tbl_st->scroll_target_y = SDL_clamp(tbl_st->scroll_target_y, 0.0f, max_scroll);
        if (ui->in.dt > 0.0f) {
            float k = 1.0f - expf(-ui->in.dt * 20.0f);
            tbl_st->scroll_y += (tbl_st->scroll_target_y - tbl_st->scroll_y) * k;
        } else {
            tbl_st->scroll_y = tbl_st->scroll_target_y;
        }
        tbl_st->scroll_y = SDL_clamp(tbl_st->scroll_y, 0.0f, max_scroll);
        td.scroll_y = tbl_st->scroll_y;

        if (hovered) {
            ColLayout col = compute_col_layout(r.x, r.w);
            float mx = ui->in.mouse_x;
            float my = ui->in.mouse_y;

            if (my < body_y) {
                for (int c = 0; c < TABLE_COL_COUNT; c++) {
                    if (mx >= col.x[c] && mx < col.x[c] + col.w[c]) {
                        td.hovered_header = c;
                        ui->want_pointer_cursor = true;
                        if (ui->in.mouse_released) {
                            action_queue_push(actions, ACT_TABLE_SORT, c);
                        }
                        break;
                    }
                }
            } else if (mx < r.x + r.w - 10.0f && td.row_count > 0) {
                int row = (int)floorf((my - body_y + td.scroll_y) / row_h);
                if (row >= 0 && row < td.row_count) {
                    td.hovered_row = row;
                    ui->want_pointer_cursor = true;
                    if (ui->in.mouse_released) {
                        action_queue_push(actions, ACT_TABLE_SELECT, g_records[td.indices[row]].id);
                    }
                    /* Show deferred overlay tooltip when hovering the Status column */
                    if (mx >= col.x[3] && mx < col.x[3] + col.w[3]) {
                        StatusTooltipData tip = {
                            .anchor_x = mx,
                            .anchor_y = my,
                            .rec_index = td.indices[row]
                        };
                        ui_overlay_push(ui, draw_status_tooltip, &tip, sizeof tip);
                    }
                }
            }
        }
    }

    ui_custom(ui, "data_table_main", ui_grow(1.0f), ui_px(table_h), draw_table_widget, &td, sizeof td);

    /* Selected Record Inspector Strip */
    const TableRecord *sel = NULL;
    for (int i = 0; i < TABLE_ROW_COUNT; i++) {
        if (g_records[i].id == st->table_selected_id) {
            sel = &g_records[i];
            break;
        }
    }
    if (sel) {
        ui_card_begin(ui, ui_grow(1.0f), ui_fit());
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 16.0f, UI_ALIGN_CENTER);
        {
            char id_str[24];
            snprintf(id_str, sizeof id_str, "SELECTED #%d", sel->id);
            ui_badge(ui, id_str, th->accent_soft, th->accent, false, th->accent);

            ui_label(ui, FONT_UI_BOLD, 13.5f, th->text, false, sel->name);
            ui_label(ui, FONT_UI, 12.5f, th->text_secondary, false, sel->region);

            ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

            char metrics[96], tbuf[24];
            format_int_commas(sel->throughput, tbuf, sizeof tbuf);
            snprintf(metrics, sizeof metrics, "P95 %.1f ms  |  %s req/s  |  %+.1f%%",
                     sel->p95_ms, tbuf, sel->delta_pct);
            ui_label(ui, FONT_MONO, 12.0f, th->text_secondary, false, metrics);
        }
        ui_box_end(ui);
        ui_box_end(ui);
    }

    ui_pop_id(ui);
}
