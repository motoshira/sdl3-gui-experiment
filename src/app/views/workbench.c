#include "app/views.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WB_ROW_COUNT 64
#define WB_CHART_POINTS 16

typedef enum {
    WB_HEALTHY = 0,
    WB_DEGRADED = 1,
    WB_CRITICAL = 2
} WbStatus;

typedef struct {
    int id;
    char name[96];
    const char *region;
    WbStatus status;
    float p95_ms;
    float slo_ms;
    int throughput;
    float delta_pct;
} WbRecord;

static WbRecord g_wb_records[WB_ROW_COUNT];
static bool g_wb_ready = false;

static void ensure_wb_records(void) {
    if (g_wb_ready) return;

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
    for (int i = 0; i < WB_ROW_COUNT; i++) {
        seed = seed * 1664525u + 1013904223u;
        uint32_t r1 = (seed >> 8) & 0xFFFFu;
        seed = seed * 1664525u + 1013904223u;
        uint32_t r2 = (seed >> 8) & 0xFFFFu;
        seed = seed * 1664525u + 1013904223u;
        uint32_t r3 = (seed >> 8) & 0xFFFFu;

        int svc_idx = i % n_svc;
        int tier = (i / n_svc) + 1;
        int reg_idx = (i * 3 + (int)(r1 % 5u)) % n_reg;

        WbStatus st = WB_HEALTHY;
        uint32_t sp = r1 % 100u;
        if (sp >= 86u) st = WB_CRITICAL;
        else if (sp >= 64u) st = WB_DEGRADED;

        float base_lat = (st == WB_CRITICAL) ? 148.0f : (st == WB_DEGRADED ? 52.0f : 11.0f);
        float spread = (st == WB_CRITICAL) ? 210.0f : (st == WB_DEGRADED ? 84.0f : 34.0f);
        float p95 = base_lat + ((float)(r2 % 1000u) / 1000.0f) * spread;
        float slo = (st == WB_CRITICAL) ? 120.0f : 80.0f;
        int tput = 380 + (int)(r3 % 16400u);
        float delta = ((float)((int)(r2 % 460u) - 200)) * 0.1f;

        WbRecord *rec = &g_wb_records[i];
        rec->id = 1001 + i;
        snprintf(rec->name, sizeof rec->name, "%s #%02d", SERVICES[svc_idx], tier);
        rec->region = REGIONS[reg_idx];
        rec->status = st;
        rec->p95_ms = p95;
        rec->slo_ms = slo;
        rec->throughput = tput;
        rec->delta_pct = delta;
    }
    g_wb_ready = true;
}

static bool str_contains_icase(const char *haystack, const char *needle) {
    if (!needle || needle[0] == '\0') return true;
    if (!haystack) return false;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0') {
            unsigned char a = (unsigned char)p[i];
            unsigned char b = (unsigned char)needle[i];
            if (a < 128u && b < 128u) {
                if (tolower(a) != tolower(b)) break;
            } else if (a != b) {
                break;
            }
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static bool wb_record_matches(const WbRecord *r, TableStatusFilter filt, const char *query) {
    if (filt == TABLE_FILTER_HEALTHY && r->status != WB_HEALTHY) return false;
    if (filt == TABLE_FILTER_DEGRADED && r->status != WB_DEGRADED) return false;
    if (filt == TABLE_FILTER_CRITICAL && r->status != WB_CRITICAL) return false;
    if (!query || query[0] == '\0') return true;

    char id_buf[16];
    snprintf(id_buf, sizeof id_buf, "#%d", r->id);
    return str_contains_icase(r->name, query) ||
           str_contains_icase(r->region, query) ||
           str_contains_icase(id_buf, query);
}

static TableSortCol g_wb_sort_col = TABLE_COL_LATENCY;
static bool g_wb_sort_asc = false;

static int cmp_wb_records(const void *a, const void *b) {
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    const WbRecord *ra = &g_wb_records[ia];
    const WbRecord *rb = &g_wb_records[ib];
    int cmp = 0;

    switch (g_wb_sort_col) {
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
    default:
        break;
    }

    if (cmp == 0) cmp = (ra->id < rb->id) ? -1 : (ra->id > rb->id ? 1 : 0);
    return g_wb_sort_asc ? cmp : -cmp;
}

static void format_commas(int val, char *buf, size_t cap) {
    if (val >= 1000000) {
        snprintf(buf, cap, "%d,%03d,%03d", val / 1000000, (val / 1000) % 1000, val % 1000);
    } else if (val >= 1000) {
        snprintf(buf, cap, "%d,%03d", val / 1000, val % 1000);
    } else {
        snprintf(buf, cap, "%d", val);
    }
}

static const char *wb_status_label(WbStatus st) {
    switch (st) {
    case WB_HEALTHY:  return "Healthy";
    case WB_DEGRADED: return "Degraded";
    case WB_CRITICAL: return "Critical";
    default:          return "Unknown";
    }
}

/* ---- Compact Workbench Table (5 columns: ID, Service, Status, P95, Req/s) ---- */

#define WB_COL_COUNT 5

typedef struct {
    float x[WB_COL_COUNT];
    float w[WB_COL_COUNT];
} WbColLayout;

static const TableSortCol WB_COL_MAP[WB_COL_COUNT] = {
    TABLE_COL_ID, TABLE_COL_NAME, TABLE_COL_STATUS, TABLE_COL_LATENCY, TABLE_COL_THROUGHPUT
};

static WbColLayout compute_wb_cols(float tx, float tw) {
    WbColLayout c = {0};
    float usable = SDL_max(160.0f, tw - 10.0f);
    float w_id = 62.0f;
    float w_st = 96.0f;
    float w_lat = 82.0f;
    float w_tp = 78.0f;
    float fixed = w_id + w_st + w_lat + w_tp;
    float min_name = 120.0f;
    float widths[WB_COL_COUNT];

    if (usable >= fixed + min_name) {
        widths[0] = w_id;
        widths[1] = usable - fixed;
        widths[2] = w_st;
        widths[3] = w_lat;
        widths[4] = w_tp;
    } else {
        float scale = usable / (fixed + min_name);
        widths[0] = w_id * scale;
        widths[2] = w_st * scale;
        widths[3] = w_lat * scale;
        widths[4] = w_tp * scale;
        widths[1] = SDL_max(40.0f, usable - (widths[0] + widths[2] + widths[3] + widths[4]));
    }

    float cx = tx;
    for (int i = 0; i < WB_COL_COUNT; i++) {
        c.x[i] = cx;
        c.w[i] = widths[i];
        cx += widths[i];
    }
    return c;
}

typedef struct {
    int indices[WB_ROW_COUNT];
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
} WbTableDrawData;

static void draw_wb_table(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const WbTableDrawData *d = user;
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    if (ui->shadows_enabled) {
        cv_shadow_rrect(cv, rect.x, rect.y, rect.w, rect.h, th->radius_md, 5.0f, th->shadow);
    }
    cv_rrect(cv, rect.x, rect.y, rect.w, rect.h, th->radius_md, th->surface);

    WbColLayout col = compute_wb_cols(rect.x, rect.w);
    float hdr_h = d->header_h;
    float body_y = rect.y + hdr_h;
    float body_h = SDL_max(0.0f, rect.h - hdr_h);

    cv_clip_push(cv, rect.x + 1.0f, rect.y + 1.0f, SDL_max(0.0f, rect.w - 2.0f), SDL_max(0.0f, rect.h - 2.0f));

    /* Sticky header */
    cv_rect(cv, rect.x, rect.y, rect.w, hdr_h, th->surface_alt);
    cv_rect(cv, rect.x, body_y - 1.0f, rect.w, 1.0f, th->border_strong);

    static const char *const HEADERS[WB_COL_COUNT] = {"ID", "Service", "Status", "P95", "Req/s"};
    static const bool RALIGN[WB_COL_COUNT] = {false, false, false, true, true};

    for (int c = 0; c < WB_COL_COUNT; c++) {
        bool is_sort = (d->sort_col == WB_COL_MAP[c]);
        bool is_hov = (d->hovered_header == c);
        if (is_hov) {
            cv_rect(cv, col.x[c], rect.y, col.w[c], hdr_h - 1.0f, th->surface_hover);
        }

        FontRole role = is_sort ? FONT_UI_BOLD : FONT_MONO;
        float fsz = is_sort ? 11.0f : 10.5f;
        Color fg = is_sort ? th->accent : (is_hov ? th->text : th->text_muted);

        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, role, fsz, HEADERS[c], 0.0f, &tw, &th_px);
        float ty = rect.y + (hdr_h - th_px) * 0.5f;
        float pad_x = 10.0f;
        float ind_space = is_sort ? 11.0f : 0.0f;

        float tx = RALIGN[c] ? (col.x[c] + col.w[c] - pad_x - tw - ind_space) : (col.x[c] + pad_x);
        float ind_x = RALIGN[c] ? (col.x[c] + col.w[c] - pad_x - 3.5f) : (tx + tw + 7.0f);
        text_draw(te, cv, role, fsz, tx, ty, 0.0f, fg, HEADERS[c]);

        if (is_sort) {
            float cy = rect.y + hdr_h * 0.5f;
            if (d->sort_asc) {
                cv_tri(cv, ind_x - 3.0f, cy + 2.0f, ind_x + 3.0f, cy + 2.0f, ind_x, cy - 2.5f, th->accent);
            } else {
                cv_tri(cv, ind_x - 3.0f, cy - 2.0f, ind_x + 3.0f, cy - 2.0f, ind_x, cy + 2.5f, th->accent);
            }
        }
    }

    /* Scrollable rows */
    cv_clip_push(cv, rect.x, body_y, rect.w, body_h);

    if (d->row_count == 0) {
        const char *empty = "No services match the current search or status filter.";
        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, FONT_UI, 12.5f, empty, 0.0f, &tw, &th_px);
        text_draw(te, cv, FONT_UI, 12.5f,
                  rect.x + (rect.w - tw) * 0.5f, body_y + (body_h - th_px) * 0.5f,
                  0.0f, th->text_muted, empty);
    } else {
        int first = (int)floorf(d->scroll_y / d->row_h);
        int visible = (int)ceilf(body_h / d->row_h) + 2;
        if (first < 0) first = 0;
        int last = SDL_min(d->row_count, first + visible);
        float pad_x = 10.0f;
        float lh_m = text_line_height(te, FONT_MONO, 11.5f);

        for (int row = first; row < last; row++) {
            const WbRecord *r = &g_wb_records[d->indices[row]];
            float ry = body_y + (float)row * d->row_h - d->scroll_y;
            bool selected = (r->id == d->selected_id);
            bool hovered = (row == d->hovered_row);

            if (selected) {
                cv_rect(cv, rect.x, ry, rect.w, d->row_h, th->accent_soft);
                cv_rect(cv, rect.x, ry, 3.0f, d->row_h, th->accent);
            } else if (hovered) {
                cv_rect(cv, rect.x, ry, rect.w, d->row_h, th->surface_hover);
            } else if ((row & 1) == 1) {
                cv_rect(cv, rect.x, ry, rect.w, d->row_h, color_alpha(th->surface_alt, th->dark ? 0.32f : 0.45f));
            }
            cv_rect(cv, rect.x, ry + d->row_h - 1.0f, rect.w, 1.0f, color_alpha(th->border, 0.5f));

            /* ID */
            char id_buf[16];
            snprintf(id_buf, sizeof id_buf, "#%d", r->id);
            text_draw(te, cv, FONT_MONO, 11.5f, col.x[0] + pad_x, ry + (d->row_h - lh_m) * 0.5f, 0.0f,
                      selected ? th->accent : th->text_muted, id_buf);

            /* Service name + region subtitle */
            cv_clip_push(cv, col.x[1] + pad_x, ry, SDL_max(0.0f, col.w[1] - pad_x * 2.0f), d->row_h);
            FontRole nrole = selected ? FONT_UI_BOLD : FONT_UI;
            float lh_u = text_line_height(te, nrole, 12.0f);
            text_draw(te, cv, nrole, 12.0f, col.x[1] + pad_x, ry + (d->row_h - lh_u) * 0.5f, 0.0f,
                      th->text, r->name);
            cv_clip_pop(cv);

            /* Status pill */
            Color s_bg = (r->status == WB_HEALTHY) ? th->success_soft
                       : (r->status == WB_DEGRADED ? th->warning_soft : th->danger_soft);
            Color s_fg = (r->status == WB_HEALTHY) ? th->success
                       : (r->status == WB_DEGRADED ? th->warning : th->danger);
            const char *sl = wb_status_label(r->status);
            float stw = 0.0f, sth = 0.0f;
            text_measure(te, FONT_MONO, 10.0f, sl, 0.0f, &stw, &sth);
            float bw = stw + 20.0f;
            float bh = 19.0f;
            float bx = col.x[2] + pad_x;
            float by = ry + (d->row_h - bh) * 0.5f;
            cv_rrect(cv, bx, by, bw, bh, bh * 0.5f, s_bg);
            cv_disc(cv, bx + 8.5f, by + bh * 0.5f, 2.8f, s_fg);
            text_draw(te, cv, FONT_MONO, 10.0f, bx + 15.0f, by + (bh - sth) * 0.5f, 0.0f, s_fg, sl);

            /* P95 Latency */
            char lat_buf[24];
            snprintf(lat_buf, sizeof lat_buf, "%.1f ms", r->p95_ms);
            float lw = 0.0f;
            text_measure(te, FONT_MONO, 11.5f, lat_buf, 0.0f, &lw, NULL);
            Color lat_c = (r->p95_ms >= 150.0f) ? th->danger
                        : (r->p95_ms >= 60.0f ? th->warning : th->text);
            text_draw(te, cv, FONT_MONO, 11.5f,
                      col.x[3] + col.w[3] - pad_x - lw, ry + (d->row_h - lh_m) * 0.5f,
                      0.0f, lat_c, lat_buf);

            /* Throughput */
            char tp_buf[24];
            format_commas(r->throughput, tp_buf, sizeof tp_buf);
            float tpw = 0.0f;
            text_measure(te, FONT_MONO, 11.5f, tp_buf, 0.0f, &tpw, NULL);
            text_draw(te, cv, FONT_MONO, 11.5f,
                      col.x[4] + col.w[4] - pad_x - tpw, ry + (d->row_h - lh_m) * 0.5f,
                      0.0f, th->text_secondary, tp_buf);
        }
    }

    /* Scrollbar */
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

    cv_clip_pop(cv);
    cv_clip_pop(cv);
    cv_rrect_stroke(cv, rect.x, rect.y, rect.w, rect.h, th->radius_md, 1.0f, th->border);
}

/* ---- Reactive Live Telemetry Chart for Selected Service ---- */

typedef struct {
    float p95[WB_CHART_POINTS];
    float p50[WB_CHART_POINTS];
    float slo_ms;
    float y_max;
    int time_range;
    int hovered_idx;
    float hover_x;
    float hover_y;
    int service_id;
} WbChartData;

typedef struct {
    float anchor_x;
    float anchor_y;
    int service_id;
    int idx;
    int time_range;
    float p95;
    float p50;
    float slo;
} WbChartTipData;

static const char *wb_time_label(int time_range, int idx) {
    static const char *const L15M[WB_CHART_POINTS] = {
        "-15m", "-14m", "-13m", "-12m", "-11m", "-10m", "-9m", "-8m",
        "-7m", "-6m", "-5m", "-4m", "-3m", "-2m", "-1m", "Now"
    };
    static const char *const L1H[WB_CHART_POINTS] = {
        "-60m", "-56m", "-52m", "-48m", "-44m", "-40m", "-36m", "-32m",
        "-28m", "-24m", "-20m", "-16m", "-12m", "-8m", "-4m", "Now"
    };
    static const char *const L24H[WB_CHART_POINTS] = {
        "00:00", "01:30", "03:00", "04:30", "06:00", "07:30", "09:00", "10:30",
        "12:00", "13:30", "15:00", "16:30", "18:00", "19:30", "21:00", "Now"
    };
    if (idx < 0 || idx >= WB_CHART_POINTS) return "";
    if (time_range == 0) return L15M[idx];
    if (time_range == 2) return L24H[idx];
    return L1H[idx];
}

static void build_wb_series(const WbRecord *r, int time_range, WbChartData *out) {
    memset(out, 0, sizeof *out);
    out->service_id = r->id;
    out->slo_ms = r->slo_ms;
    out->time_range = time_range;
    out->hovered_idx = -1;

    float base = r->p95_ms;
    float amp = (time_range == 0) ? 0.14f : (time_range == 2 ? 0.34f : 0.22f);
    float phase = (float)(r->id % 19) * 0.45f + (float)time_range * 1.1f;

    float max_v = r->slo_ms * 1.15f;
    for (int i = 0; i < WB_CHART_POINTS; i++) {
        float t = (float)i / (float)(WB_CHART_POINTS - 1);
        float wave = sinf(t * 6.28318f + phase) * 0.6f + cosf(t * 11.5f + phase * 1.7f) * 0.4f;
        float spike = (i == (r->id % 11) + 3) ? (0.28f * (float)(1 + (int)r->status)) : 0.0f;
        float v95 = base * (1.0f + wave * amp + spike);
        if (v95 < 4.0f) v95 = 4.0f;
        float v50 = v95 * (0.42f + 0.05f * sinf(t * 5.0f + phase));
        out->p95[i] = v95;
        out->p50[i] = v50;
        if (v95 > max_v) max_v = v95;
    }

    float step = (max_v > 200.0f) ? 50.0f : (max_v > 80.0f ? 25.0f : 10.0f);
    out->y_max = ceilf((max_v * 1.12f) / step) * step;
}

static void draw_wb_chart_tooltip(Ui *ui, void *user) {
    const WbChartTipData *d = user;
    const UiTheme *th = &ui->theme;

    char title[48], l0[64], l1[64], l2[64];
    snprintf(title, sizeof title, "Service #%d  (%s)", d->service_id, wb_time_label(d->time_range, d->idx));
    snprintf(l0, sizeof l0, "P95 Latency: %.1f ms", d->p95);
    snprintf(l1, sizeof l1, "P50 Median:  %.1f ms", d->p50);
    snprintf(l2, sizeof l2, "SLO Target:  %.0f ms", d->slo);

    const char *lines[3] = {l0, l1, l2};
    Color dots[3] = {th->accent, th->success, th->warning};
    ui_tooltip_draw(ui, d->anchor_x, d->anchor_y, title, lines, dots, 3);
}

static void draw_wb_chart(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const WbChartData *d = user;
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    float pad_l = 46.0f;
    float pad_r = 14.0f;
    float pad_t = 12.0f;
    float pad_b = 26.0f;
    float px = rect.x + pad_l;
    float py = rect.y + pad_t;
    float pw = SDL_max(40.0f, rect.w - pad_l - pad_r);
    float ph = SDL_max(40.0f, rect.h - pad_t - pad_b);

    /* Horizontal grid lines + Y axis ticks */
    int ticks = 4;
    for (int i = 0; i <= ticks; i++) {
        float frac = (float)i / (float)ticks;
        float gy = py + ph - frac * ph;
        float val = d->y_max * frac;
        cv_rect(cv, px, gy, pw, 1.0f, color_alpha(th->border, i == 0 ? 0.9f : 0.45f));

        char ybuf[20];
        snprintf(ybuf, sizeof ybuf, "%.0f", val);
        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, FONT_MONO, 10.0f, ybuf, 0.0f, &tw, &th_px);
        text_draw(te, cv, FONT_MONO, 10.0f, px - tw - 8.0f, gy - th_px * 0.5f, 0.0f, th->text_muted, ybuf);
    }

    /* SLO threshold dashed line */
    if (d->slo_ms > 0.0f && d->slo_ms <= d->y_max) {
        float slo_y = py + ph - (d->slo_ms / d->y_max) * ph;
        cv_dashed_line(cv, px, slo_y, px + pw, slo_y, 1.2f, 5.0f, 4.0f, color_alpha(th->warning, 0.85f));
        char sbuf[24];
        snprintf(sbuf, sizeof sbuf, "SLO %.0fms", d->slo_ms);
        float sw = 0.0f, sh = 0.0f;
        text_measure(te, FONT_MONO, 9.5f, sbuf, 0.0f, &sw, &sh);
        text_draw(te, cv, FONT_MONO, 9.5f, px + pw - sw - 2.0f, slo_y - sh - 2.0f, 0.0f, th->warning, sbuf);
    }

    /* Compute polylines */
    SDL_FPoint pts95[WB_CHART_POINTS];
    SDL_FPoint pts50[WB_CHART_POINTS];
    for (int i = 0; i < WB_CHART_POINTS; i++) {
        float tx = px + ((float)i / (float)(WB_CHART_POINTS - 1)) * pw;
        pts95[i] = (SDL_FPoint){tx, py + ph - (d->p95[i] / d->y_max) * ph};
        pts50[i] = (SDL_FPoint){tx, py + ph - (d->p50[i] / d->y_max) * ph};
    }

    /* Area fill + strokes */
    cv_area(cv, pts95, WB_CHART_POINTS, py + ph,
            color_alpha(th->accent, th->dark ? 0.28f : 0.20f),
            color_alpha(th->accent, 0.02f));
    cv_polyline(cv, pts50, WB_CHART_POINTS, 1.8f, th->success);
    cv_polyline(cv, pts95, WB_CHART_POINTS, 2.2f, th->accent);

    /* Point markers */
    for (int i = 0; i < WB_CHART_POINTS; i++) {
        float r95 = (i == d->hovered_idx) ? 4.5f : 2.6f;
        cv_disc(cv, pts95[i].x, pts95[i].y, r95, th->accent);
        if (i == d->hovered_idx) {
            cv_ring(cv, pts95[i].x, pts95[i].y, 6.5f, 1.5f, th->surface);
            cv_disc(cv, pts50[i].x, pts50[i].y, 4.0f, th->success);
        }
    }

    /* Hover crosshair */
    if (d->hovered_idx >= 0 && d->hovered_idx < WB_CHART_POINTS) {
        float cx = pts95[d->hovered_idx].x;
        cv_dashed_line(cv, cx, py, cx, py + ph, 1.0f, 3.0f, 3.0f, color_alpha(th->text_muted, 0.7f));
    }

    /* X axis labels */
    for (int i = 0; i < WB_CHART_POINTS; i += 5) {
        const char *xl = wb_time_label(d->time_range, i);
        float tw = 0.0f;
        text_measure(te, FONT_MONO, 10.0f, xl, 0.0f, &tw, NULL);
        float lx = pts95[i].x - tw * 0.5f;
        if (lx < px) lx = px;
        if (lx + tw > px + pw) lx = px + pw - tw;
        text_draw(te, cv, FONT_MONO, 10.0f, lx, py + ph + 8.0f, 0.0f, th->text_muted, xl);
    }
}

static void render_wb_kpi(Ui *ui, const char *badge, const char *value, const char *sub, Color dot_c) {
    const UiTheme *th = &ui->theme;
    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 6.0f, UI_ALIGN_CENTER);
        ui_badge(ui, badge, th->surface_alt, th->text_muted, true, dot_c);
        ui_box_end(ui);
        ui_label(ui, FONT_MONO, 21.0f, th->text, false, value);
        ui_label(ui, FONT_UI, 11.5f, th->text_muted, false, sub);
    }
    ui_box_end(ui);
}

void view_workbench_render(Ui *ui, const AppState *st, ActionQueue *actions) {
    ensure_wb_records();
    const UiTheme *th = &ui->theme;
    ui_push_id(ui, "workbench");

    /* Filter and sort matching records */
    WbTableDrawData td = {0};
    int healthy_n = 0;
    float p95_sum = 0.0f;
    int tput_sum = 0;
    for (int i = 0; i < WB_ROW_COUNT; i++) {
        if (wb_record_matches(&g_wb_records[i], st->wb_filter, st->wb_search)) {
            td.indices[td.row_count++] = i;
            if (g_wb_records[i].status == WB_HEALTHY) healthy_n++;
            p95_sum += g_wb_records[i].p95_ms;
            tput_sum += g_wb_records[i].throughput;
        }
    }

    g_wb_sort_col = st->wb_sort_col;
    g_wb_sort_asc = st->wb_sort_asc;
    if (td.row_count > 1) {
        qsort(td.indices, (size_t)td.row_count, sizeof(int), cmp_wb_records);
    }

    /* Resolve currently selected record within filtered matches only */
    const WbRecord *sel = NULL;
    for (int i = 0; i < td.row_count; i++) {
        const WbRecord *r = &g_wb_records[td.indices[i]];
        if (r->id == st->wb_selected_id) {
            sel = r;
            break;
        }
    }
    if (!sel && td.row_count > 0) {
        sel = &g_wb_records[td.indices[0]];
    }

    /* Row 1: KPI Summary Cards */
    char v_match[32], v_health[32], v_lat[32], v_tp[32], sub_h[48];
    snprintf(v_match, sizeof v_match, "%d / %d", td.row_count, WB_ROW_COUNT);
    int h_pct = (td.row_count > 0) ? (healthy_n * 100 / td.row_count) : 0;
    snprintf(v_health, sizeof v_health, "%d%%", h_pct);
    snprintf(sub_h, sizeof sub_h, "%d healthy in filter", healthy_n);
    float mean_lat = (td.row_count > 0) ? (p95_sum / (float)td.row_count) : 0.0f;
    snprintf(v_lat, sizeof v_lat, "%.1f ms", mean_lat);
    format_commas(tput_sum, v_tp, sizeof v_tp);

    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
    {
        render_wb_kpi(ui, "MATCHING", v_match, "Active filtered services", th->accent);
        render_wb_kpi(ui, "HEALTHY", v_health, sub_h, th->success);
        render_wb_kpi(ui, "MEAN P95", v_lat, "Across visible rows",
                      mean_lat >= 90.0f ? th->danger : (mean_lat >= 45.0f ? th->warning : th->accent));
        render_wb_kpi(ui, "REQ / SEC", v_tp, "Aggregate throughput", th->accent);
    }
    ui_box_end(ui);

    /* Row 2: IME Search + Filter + Time Range Toolbar */
    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
        {
            UiTextInputSpec search_spec = {
                .font_role = FONT_UI,
                .font_size = 13.0f,
                .placeholder = "Search service, region, or #ID (e.g. Tokyo, 認証)...",
                .w = ui_grow(1.0f),
                .h = ui_fit(),
                .multiline = false,
                .max_bytes = APP_TEXT_MAX - 1
            };
            char next_search[APP_TEXT_MAX];
            if (ui_text_input(ui, "wb_search", &search_spec, st->wb_search, next_search, sizeof next_search)) {
                action_queue_push_text(actions, ACT_SET_TEXT, TEXT_FIELD_WB_SEARCH, next_search);
            }

            static const char *const STATUS_ITEMS[TABLE_FILTER_COUNT] = {
                "Status: All", "Status: Healthy", "Status: Degraded", "Status: Critical"
            };
            int filt = (int)st->wb_filter;
            if (ui_dropdown(ui, "wb_status_dd", STATUS_ITEMS, TABLE_FILTER_COUNT, &filt, ui_px(148.0f))) {
                action_queue_push(actions, ACT_WB_SET_FILTER, filt);
            }

            static const char *const RANGES[3] = {"15m", "1h", "24h"};
            for (int r = 0; r < 3; r++) {
                char rid[16];
                snprintf(rid, sizeof rid, "wb_rng_%d", r);
                if (ui_button(ui, rid, RANGES[r], UI_BTN_SECONDARY, st->wb_time_range == r, NULL, ui_fit())) {
                    action_queue_push(actions, ACT_WB_SET_RANGE, r);
                }
            }

            if (ui_button(ui, "wb_help", "Shortcuts", UI_BTN_GHOST, st->show_shortcut_help, "?", ui_fit())) {
                action_queue_push(actions, ACT_TOGGLE_SHORTCUT_HELP, 0);
            }
            if (ui_button(ui, "wb_reset", "Reset", UI_BTN_GHOST, false, NULL, ui_fit())) {
                action_queue_push(actions, ACT_WB_RESET, 0);
            }
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    /* Row 3: Split Workspace (stacks vertically below breakpoint to prevent table clipping) */
    float nav_w = st->compact_sidebar ? 68.0f : 232.0f;
    float content_w = ui->in.viewport_w - nav_w - th->gap_lg * 2.0f;
    bool stacked = content_w < 860.0f;

    if (stacked) {
        ui_col_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_lg, UI_ALIGN_STRETCH);
    } else {
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_lg, UI_ALIGN_START);
    }
    {
        /* Left Pane: Filterable & Sortable Table */
        ui_col_begin(ui, stacked ? ui_grow(1.0f) : ui_grow(1.25f), ui_fit(), th->gap_sm, UI_ALIGN_STRETCH);
        {
            float table_h = stacked ? (th->compact ? 320.0f : 360.0f)
                                    : (th->compact ? 450.0f : 492.0f);
            float header_h = th->compact ? 30.0f : 34.0f;
            float row_h = th->compact ? 30.0f : 35.0f;
            float content_h = (float)td.row_count * row_h;

            td.sort_col = st->wb_sort_col;
            td.sort_asc = st->wb_sort_asc;
            td.selected_id = sel ? sel->id : -1;
            td.hovered_header = -1;
            td.hovered_row = -1;
            td.header_h = header_h;
            td.row_h = row_h;
            td.content_h = content_h;

            UiWidgetState *tbl_st = ui_get_state(ui, "wb_table");
            if (tbl_st && tbl_st->initialized) {
                SDL_FRect r = tbl_st->rect;
                float body_y = r.y + header_h;
                float body_h = SDL_max(1.0f, r.h - header_h);
                float max_scroll = SDL_max(0.0f, content_h - body_h);

                bool hovered = ui_state_hovered(ui, tbl_st);
                if (hovered && fabsf(ui->in.wheel_y) > 0.001f) {
                    tbl_st->scroll_target_y += ui->in.wheel_y * 42.0f;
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
                    WbColLayout col = compute_wb_cols(r.x, r.w);
                    float mx = ui->in.mouse_x;
                    float my = ui->in.mouse_y;

                    if (my < body_y) {
                        for (int c = 0; c < WB_COL_COUNT; c++) {
                            if (mx >= col.x[c] && mx < col.x[c] + col.w[c]) {
                                td.hovered_header = c;
                                ui->want_pointer_cursor = true;
                                if (ui->in.mouse_released) {
                                    action_queue_push(actions, ACT_WB_SORT, (int)WB_COL_MAP[c]);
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
                                action_queue_push(actions, ACT_WB_SELECT, g_wb_records[td.indices[row]].id);
                            }
                        }
                    }
                }
            }

            ui_custom(ui, "wb_table", ui_grow(1.0f), ui_px(table_h), draw_wb_table, &td, sizeof td);
        }
        ui_box_end(ui);

        /* Right Pane: Live Chart + Inspector & IME Note */
        ui_col_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_md, UI_ALIGN_STRETCH);
        {
            /* Live Reactive Chart Card */
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                if (sel) {
                    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
                    {
                        char ctitle[48];
                        snprintf(ctitle, sizeof ctitle, "Live Latency  #%d", sel->id);
                        ui_label(ui, FONT_UI_BOLD, 14.0f, th->text, false, ctitle);
                        ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
                        ui_badge(ui, "P95", th->accent_soft, th->accent, true, th->accent);
                        ui_badge(ui, "P50", th->success_soft, th->success, true, th->success);
                    }
                    ui_box_end(ui);

                    ui_label(ui, FONT_UI, 12.0f, th->text_secondary, false, sel->name);

                    WbChartData cd;
                    build_wb_series(sel, st->wb_time_range, &cd);

                    UiWidgetState *ch_st = ui_get_state(ui, "wb_live_chart");
                    if (ch_st && ch_st->initialized && ui_state_hovered(ui, ch_st)) {
                        SDL_FRect r = ch_st->rect;
                        float px = r.x + 46.0f;
                        float pw = SDL_max(40.0f, r.w - 60.0f);
                        float mx = ui->in.mouse_x;
                        float my = ui->in.mouse_y;
                        if (mx >= px && mx <= px + pw && my >= r.y + 8.0f && my <= r.y + r.h - 20.0f) {
                            float t = (mx - px) / pw;
                            int idx = (int)lroundf(t * (float)(WB_CHART_POINTS - 1));
                            idx = SDL_clamp(idx, 0, WB_CHART_POINTS - 1);
                            cd.hovered_idx = idx;
                            cd.hover_x = mx;
                            cd.hover_y = my;

                            WbChartTipData tip = {
                                .anchor_x = mx,
                                .anchor_y = my,
                                .service_id = sel->id,
                                .idx = idx,
                                .time_range = st->wb_time_range,
                                .p95 = cd.p95[idx],
                                .p50 = cd.p50[idx],
                                .slo = cd.slo_ms
                            };
                            ui_overlay_push(ui, draw_wb_chart_tooltip, &tip, sizeof tip);
                        }
                    }

                    ui_custom(ui, "wb_live_chart", ui_grow(1.0f), ui_px(th->compact ? 185.0f : 206.0f),
                              draw_wb_chart, &cd, sizeof cd);
                } else {
                    ui_label(ui, FONT_UI_BOLD, 14.0f, th->text, false, "Live Latency");
                    ui_label(ui, FONT_UI, 12.5f, th->text_muted, true,
                             "No matching service selected. Adjust the search query or status filter to inspect telemetry.");
                }
            }
            ui_box_end(ui);

            /* Inspector & IME Operator Note Card */
            ui_card_begin(ui, ui_grow(1.0f), ui_fit());
            {
                ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
                {
                    ui_label(ui, FONT_UI_BOLD, 13.5f, th->text, false, "Inspector & Operator Note");
                    ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
                    if (sel) {
                        Color s_bg = (sel->status == WB_HEALTHY) ? th->success_soft
                                   : (sel->status == WB_DEGRADED ? th->warning_soft : th->danger_soft);
                        Color s_fg = (sel->status == WB_HEALTHY) ? th->success
                                   : (sel->status == WB_DEGRADED ? th->warning : th->danger);
                        ui_badge(ui, wb_status_label(sel->status), s_bg, s_fg, true, s_fg);
                    } else {
                        ui_badge(ui, "No Match", th->surface_alt, th->text_muted, false, th->text_muted);
                    }
                }
                ui_box_end(ui);

                if (sel) {
                    char meta[128], tp_buf[24];
                    format_commas(sel->throughput, tp_buf, sizeof tp_buf);
                    snprintf(meta, sizeof meta, "%s  |  P95 %.1f ms  |  %s req/s (%+.1f%%)",
                             sel->region, sel->p95_ms, tp_buf, sel->delta_pct);
                    ui_label(ui, FONT_MONO, 11.0f, th->text_muted, true, meta);
                } else {
                    ui_label(ui, FONT_MONO, 11.0f, th->text_muted, true,
                             "No service telemetry available for the active filter.");
                }

                UiTextInputSpec note_spec = {
                    .font_role = FONT_UI,
                    .font_size = 12.5f,
                    .placeholder = "Add incident notes (supports Japanese IME)...",
                    .w = ui_grow(1.0f),
                    .h = ui_px(th->compact ? 94.0f : 110.0f),
                    .multiline = true,
                    .max_bytes = APP_NOTES_MAX - 1
                };
                char next_note[APP_NOTES_MAX];
                if (ui_text_input(ui, "wb_note", &note_spec, st->wb_note, next_note, sizeof next_note)) {
                    action_queue_push_text(actions, ACT_SET_TEXT, TEXT_FIELD_WB_NOTE, next_note);
                }
            }
            ui_box_end(ui);
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    ui_pop_id(ui);
}
