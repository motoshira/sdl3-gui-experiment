#include "app/views.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHART_MAX_POINTS 18
#define CHART_SERIES_COUNT 3

typedef struct {
    const char *name;
    float values[CHART_MAX_POINTS];
} ChartSeries;

typedef struct {
    const char *title;
    const char *subtitle;
    const char *unit;
    int point_count;
    const char *x_labels[CHART_MAX_POINTS];
    ChartSeries series[CHART_SERIES_COUNT];
} ChartDatasetDef;

static const ChartDatasetDef DATASETS[CHART_DS_COUNT] = {
    [CHART_DS_TELEMETRY] = {
        .title = "Frame & Pipeline Telemetry",
        .subtitle = "Per-frame CPU render breakdown measured across 18 sampled intervals",
        .unit = "ms",
        .point_count = 18,
        .x_labels = {
            "00:00", "00:05", "00:10", "00:15", "00:20", "00:25",
            "00:30", "00:35", "00:40", "00:45", "00:50", "00:55",
            "01:00", "01:05", "01:10", "01:15", "01:20", "01:25"
        },
        .series = {
            {
                .name = "Total Frame",
                .values = {6.2f, 6.8f, 7.1f, 6.5f, 8.4f, 9.6f, 8.9f, 7.4f, 6.9f,
                           7.8f, 10.4f, 11.2f, 9.1f, 7.6f, 7.0f, 6.6f, 7.3f, 6.8f}
            },
            {
                .name = "Geometry Batch",
                .values = {2.4f, 2.7f, 2.9f, 2.5f, 3.6f, 4.3f, 3.8f, 3.1f, 2.8f,
                           3.3f, 4.7f, 5.1f, 4.0f, 3.2f, 2.9f, 2.6f, 3.0f, 2.7f}
            },
            {
                .name = "Text & Glyphs",
                .values = {1.5f, 1.8f, 1.9f, 1.7f, 2.3f, 2.7f, 2.5f, 2.0f, 1.9f,
                           2.1f, 3.1f, 3.4f, 2.6f, 2.1f, 1.9f, 1.7f, 2.0f, 1.8f}
            }
        }
    },
    [CHART_DS_TRAFFIC] = {
        .title = "API Throughput & Cache Volume",
        .subtitle = "Request rate per second across edge gateway, core API, and cache layer",
        .unit = "k/s",
        .point_count = 18,
        .x_labels = {
            "06:00", "07:00", "08:00", "09:00", "10:00", "11:00",
            "12:00", "13:00", "14:00", "15:00", "16:00", "17:00",
            "18:00", "19:00", "20:00", "21:00", "22:00", "23:00"
        },
        .series = {
            {
                .name = "Edge Gateway",
                .values = {18.2f, 24.5f, 36.8f, 52.4f, 64.1f, 71.8f, 78.5f, 74.2f, 69.6f,
                           73.4f, 81.2f, 88.6f, 94.3f, 86.0f, 72.4f, 58.1f, 41.7f, 29.3f}
            },
            {
                .name = "Cache Hits",
                .values = {13.4f, 18.0f, 27.6f, 39.8f, 49.2f, 55.4f, 61.0f, 57.9f, 53.8f,
                           56.7f, 63.1f, 69.0f, 73.8f, 66.5f, 55.2f, 44.0f, 31.4f, 21.8f}
            },
            {
                .name = "Core API",
                .values = {4.8f, 6.5f, 9.2f, 12.6f, 14.9f, 16.4f, 17.5f, 16.3f, 15.8f,
                           16.7f, 18.1f, 19.6f, 20.5f, 19.5f, 17.2f, 14.1f, 10.3f, 7.5f}
            }
        }
    },
    [CHART_DS_MEMORY] = {
        .title = "Runtime Memory Footprint",
        .subtitle = "Resident set size, glyph texture atlas, and vertex geometry buffers",
        .unit = "MB",
        .point_count = 18,
        .x_labels = {
            "T-17", "T-16", "T-15", "T-14", "T-13", "T-12",
            "T-11", "T-10", "T-09", "T-08", "T-07", "T-06",
            "T-05", "T-04", "T-03", "T-02", "T-01", "Now"
        },
        .series = {
            {
                .name = "Total RSS",
                .values = {42.0f, 44.5f, 46.2f, 48.0f, 51.4f, 53.8f, 55.0f, 54.6f, 56.2f,
                           58.9f, 61.5f, 62.1f, 60.4f, 61.8f, 63.2f, 64.0f, 63.5f, 64.2f}
            },
            {
                .name = "Glyph Atlas",
                .values = {12.4f, 13.8f, 15.1f, 16.0f, 18.2f, 19.4f, 20.1f, 20.1f, 20.8f,
                           22.0f, 23.4f, 23.8f, 23.8f, 24.1f, 24.6f, 24.9f, 24.9f, 25.2f}
            },
            {
                .name = "Vertex Buffers",
                .values = {6.2f, 6.4f, 6.8f, 7.1f, 7.5f, 8.2f, 8.0f, 7.6f, 8.1f,
                           8.6f, 9.2f, 9.4f, 8.8f, 9.0f, 9.3f, 9.5f, 9.1f, 9.4f}
            }
        }
    }
};

static Color series_color(const UiTheme *th, int idx) {
    if (idx == 0) return th->accent;
    if (idx == 1) return th->success;
    return th->warning;
}

static float nice_ceiling(float max_val) {
    if (max_val <= 0.0f) return 10.0f;
    float exp10 = powf(10.0f, floorf(log10f(max_val)));
    float frac = max_val / exp10;
    float nice;
    if (frac <= 1.2f) nice = 1.2f;
    else if (frac <= 1.5f) nice = 1.5f;
    else if (frac <= 2.0f) nice = 2.0f;
    else if (frac <= 2.5f) nice = 2.5f;
    else if (frac <= 3.0f) nice = 3.0f;
    else if (frac <= 4.0f) nice = 4.0f;
    else if (frac <= 5.0f) nice = 5.0f;
    else if (frac <= 6.0f) nice = 6.0f;
    else if (frac <= 8.0f) nice = 8.0f;
    else nice = 10.0f;
    return nice * exp10;
}

typedef struct {
    float anchor_x;
    float anchor_y;
    ChartDataset dataset;
    uint32_t series_mask;
    int point_idx;
} ChartTooltipData;

static void draw_chart_tooltip_overlay(Ui *ui, void *user) {
    const ChartTooltipData *d = user;
    const ChartDatasetDef *ds = &DATASETS[d->dataset];
    const UiTheme *th = &ui->theme;

    char title[64];
    snprintf(title, sizeof title, "%s  (%s)", ds->x_labels[d->point_idx], ds->unit);

    char bufs[CHART_SERIES_COUNT][64];
    const char *lines[CHART_SERIES_COUNT];
    Color dots[CHART_SERIES_COUNT];
    int count = 0;

    for (int s = 0; s < CHART_SERIES_COUNT; s++) {
        if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
        snprintf(bufs[count], sizeof bufs[count], "%-14s %6.1f %s",
                 ds->series[s].name, ds->series[s].values[d->point_idx], ds->unit);
        lines[count] = bufs[count];
        dots[count] = series_color(th, s);
        count++;
    }

    ui_tooltip_draw(ui, d->anchor_x, d->anchor_y, title, lines, dots, count);
}

typedef struct {
    ChartKind kind;
    ChartDataset dataset;
    uint32_t series_mask;
    bool show_grid;
    bool show_points;
    int hover_idx;
} MainChartDrawData;

static SDL_FRect main_chart_plot_rect(SDL_FRect r) {
    float pad_l = 58.0f;
    float pad_r = 22.0f;
    float pad_t = 16.0f;
    float pad_b = 34.0f;
    return (SDL_FRect){
        r.x + pad_l,
        r.y + pad_t,
        SDL_max(40.0f, r.w - pad_l - pad_r),
        SDL_max(40.0f, r.h - pad_t - pad_b)
    };
}

static void draw_main_chart(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const MainChartDrawData *d = user;
    const ChartDatasetDef *ds = &DATASETS[d->dataset];
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    SDL_FRect plot = main_chart_plot_rect(rect);
    int n = ds->point_count;

    /* Compute Y max across active series */
    float max_v = 1.0f;
    int active_series = 0;
    for (int s = 0; s < CHART_SERIES_COUNT; s++) {
        if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
        active_series++;
        for (int i = 0; i < n; i++) {
            if (ds->series[s].values[i] > max_v) max_v = ds->series[s].values[i];
        }
    }
    float y_max = nice_ceiling(max_v * 1.12f);

    /* Subtle plot surface */
    cv_rrect(cv, plot.x, plot.y, plot.w, plot.h, 6.0f, color_alpha(th->surface_alt, th->dark ? 0.35f : 0.45f));

    /* Horizontal grid lines + Y axis ticks/labels */
    const int y_ticks = 5;
    for (int t = 0; t <= y_ticks; t++) {
        float frac = (float)t / (float)y_ticks;
        float y = plot.y + plot.h - frac * plot.h;
        float val = frac * y_max;

        if (d->show_grid && t > 0) {
            Color gc = color_alpha(th->border_strong, th->dark ? 0.45f : 0.65f);
            cv_line(cv, plot.x, y, plot.x + plot.w, y, 1.0f, gc);
        }

        char ybuf[24];
        if (y_max >= 20.0f) snprintf(ybuf, sizeof ybuf, "%.0f", val);
        else snprintf(ybuf, sizeof ybuf, "%.1f", val);
        float tw = 0.0f, th_px = 0.0f;
        text_measure(te, FONT_MONO, 10.5f, ybuf, 0.0f, &tw, &th_px);
        text_draw(te, cv, FONT_MONO, 10.5f, plot.x - 10.0f - tw, y - th_px * 0.5f, 0.0f, th->text_muted, ybuf);
    }

    /* Baseline X axis */
    cv_line(cv, plot.x, plot.y + plot.h, plot.x + plot.w, plot.y + plot.h, 1.0f, th->border_strong);

    /* X axis tick labels */
    int label_step = (plot.w < 540.0f) ? 3 : 2;
    for (int i = 0; i < n; i++) {
        float x;
        if (d->kind == CHART_KIND_BAR) {
            float slot_w = plot.w / (float)n;
            x = plot.x + slot_w * ((float)i + 0.5f);
        } else {
            x = plot.x + (plot.w * (float)i) / (float)(n - 1);
        }

        bool is_hov = (i == d->hover_idx);
        bool is_regular = (i % label_step == 0);
        if (is_regular || is_hov) {
            float tw = 0.0f;
            text_measure(te, FONT_MONO, 10.5f, ds->x_labels[i], 0.0f, &tw, NULL);
            float lx = SDL_clamp(x - tw * 0.5f, plot.x, plot.x + plot.w - tw);
            Color lc = is_hov ? th->accent : th->text_muted;
            text_draw(te, cv, FONT_MONO, 10.5f, lx, plot.y + plot.h + 10.0f, 0.0f, lc, ds->x_labels[i]);
        }
    }

    /* Data Series Rendering */
    if (d->kind == CHART_KIND_BAR) {
        float slot_w = plot.w / (float)n;
        float group_w = SDL_max(6.0f, slot_w * 0.72f);
        float bar_gap = 2.0f;
        int n_act = SDL_max(1, active_series);
        float bar_w = SDL_max(3.0f, (group_w - bar_gap * (float)(n_act - 1)) / (float)n_act);

        /* Hover column band */
        if (d->hover_idx >= 0 && d->hover_idx < n) {
            float gx = plot.x + slot_w * (float)d->hover_idx;
            cv_rrect(cv, gx + 2.0f, plot.y + 2.0f, slot_w - 4.0f, plot.h - 4.0f, 4.0f,
                     color_alpha(th->accent, th->dark ? 0.12f : 0.08f));
        }

        for (int i = 0; i < n; i++) {
            float start_x = plot.x + slot_w * (float)i + (slot_w - group_w) * 0.5f;
            int slot = 0;
            for (int s = 0; s < CHART_SERIES_COUNT; s++) {
                if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
                float v = ds->series[s].values[i];
                float bh = (v / y_max) * plot.h;
                float bx = start_x + (float)slot * (bar_w + bar_gap);
                float by = plot.y + plot.h - bh;
                Color col = series_color(th, s);
                if (d->hover_idx >= 0 && d->hover_idx != i) {
                    col = color_alpha(col, 0.68f);
                }
                if (bh > 1.0f) {
                    float rad = SDL_min(3.5f, SDL_min(bar_w * 0.45f, bh * 0.45f));
                    cv_rrect(cv, bx, by, bar_w, bh, rad, col);
                }
                slot++;
            }
        }
    } else {
        /* Line or Area + Line */
        SDL_FPoint pts[CHART_SERIES_COUNT][CHART_MAX_POINTS];
        for (int s = 0; s < CHART_SERIES_COUNT; s++) {
            if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
            for (int i = 0; i < n; i++) {
                float x = plot.x + (plot.w * (float)i) / (float)(n - 1);
                float y = plot.y + plot.h - (ds->series[s].values[i] / y_max) * plot.h;
                pts[s][i] = (SDL_FPoint){x, y};
            }
        }

        /* Draw area fills first (back to front) */
        if (d->kind == CHART_KIND_AREA) {
            for (int s = CHART_SERIES_COUNT - 1; s >= 0; s--) {
                if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
                Color c = series_color(th, s);
                float top_a = (s == 0) ? (th->dark ? 0.28f : 0.22f) : (th->dark ? 0.14f : 0.11f);
                cv_area(cv, pts[s], n, plot.y + plot.h, color_alpha(c, top_a), color_alpha(c, 0.01f));
            }
        }

        /* Vertical dashed crosshair behind hovered points */
        if (d->hover_idx >= 0 && d->hover_idx < n) {
            float hx = plot.x + (plot.w * (float)d->hover_idx) / (float)(n - 1);
            cv_dashed_line(cv, hx, plot.y, hx, plot.y + plot.h, 1.2f, 4.0f, 3.0f,
                           color_alpha(th->text_muted, 0.75f));
        }

        /* Anti-aliased polylines + optional point markers */
        for (int s = CHART_SERIES_COUNT - 1; s >= 0; s--) {
            if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
            Color c = series_color(th, s);
            float lw = (s == 0) ? 2.4f : 1.9f;
            cv_polyline(cv, pts[s], n, lw, c);

            if (d->show_points) {
                for (int i = 0; i < n; i++) {
                    if (i == d->hover_idx) continue;
                    cv_disc(cv, pts[s][i].x, pts[s][i].y, 3.2f, th->surface);
                    cv_ring(cv, pts[s][i].x, pts[s][i].y, 3.0f, 1.6f, c);
                }
            }
        }

        /* Emphasized hover markers */
        if (d->hover_idx >= 0 && d->hover_idx < n) {
            for (int s = CHART_SERIES_COUNT - 1; s >= 0; s--) {
                if ((d->series_mask & (1u << (unsigned)s)) == 0) continue;
                Color c = series_color(th, s);
                SDL_FPoint p = pts[s][d->hover_idx];
                cv_disc(cv, p.x, p.y, 9.5f, color_alpha(c, 0.22f));
                cv_disc(cv, p.x, p.y, 4.8f, th->surface);
                cv_ring(cv, p.x, p.y, 4.5f, 2.2f, c);
            }
        }
    }
}

/* ==================== Secondary Mini Bar Chart ==================== */

#define SUB_BAR_COUNT 6

typedef struct {
    const char *label;
    float value;
} SubBarItem;

static const SubBarItem SUB_BARS[SUB_BAR_COUNT] = {
    {"Tokyo",     88.4f},
    {"Osaka",     64.2f},
    {"US-West",   79.6f},
    {"EU-Cent",   53.8f},
    {"SG-East",   46.1f},
    {"Sydney",    31.5f}
};

typedef struct {
    float anchor_x;
    float anchor_y;
    int bar_idx;
} SubBarTooltipData;

static void draw_sub_bar_tooltip(Ui *ui, void *user) {
    const SubBarTooltipData *d = user;
    const SubBarItem *item = &SUB_BARS[d->bar_idx];
    char line[64];
    snprintf(line, sizeof line, "Throughput: %.1f k req/s", item->value);
    const char *lines[1] = {line};
    Color dots[1] = {ui->theme.accent};
    ui_tooltip_draw(ui, d->anchor_x, d->anchor_y, item->label, lines, dots, 1);
}

typedef struct {
    int hovered_bar;
} SubBarDrawData;

static void draw_sub_bar_chart(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const SubBarDrawData *d = user;
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    float pad_l = 12.0f, pad_r = 12.0f, pad_t = 12.0f, pad_b = 26.0f;
    float pw = SDL_max(40.0f, rect.w - pad_l - pad_r);
    float ph = SDL_max(40.0f, rect.h - pad_t - pad_b);
    float px = rect.x + pad_l;
    float py = rect.y + pad_t;

    cv_line(cv, px, py + ph, px + pw, py + ph, 1.0f, th->border_strong);

    float slot = pw / (float)SUB_BAR_COUNT;
    float bw = SDL_max(12.0f, slot * 0.56f);
    float max_v = 100.0f;

    for (int i = 0; i < SUB_BAR_COUNT; i++) {
        float bh = (SUB_BARS[i].value / max_v) * ph;
        float bx = px + slot * (float)i + (slot - bw) * 0.5f;
        float by = py + ph - bh;
        bool hov = (i == d->hovered_bar);
        Color c = hov ? th->accent_hover : color_mix(th->accent, th->success, (float)i / (float)(SUB_BAR_COUNT - 1));
        if (d->hovered_bar >= 0 && !hov) c = color_alpha(c, 0.65f);

        cv_rrect(cv, bx, by, bw, bh, 4.0f, c);

        char vbuf[16];
        snprintf(vbuf, sizeof vbuf, "%.0f", SUB_BARS[i].value);
        float vw = 0.0f, vh = 0.0f;
        text_measure(te, FONT_MONO, 10.0f, vbuf, 0.0f, &vw, &vh);
        text_draw(te, cv, FONT_MONO, 10.0f, bx + (bw - vw) * 0.5f, by - vh - 3.0f, 0.0f,
                  hov ? th->text : th->text_muted, vbuf);

        float lw = 0.0f;
        text_measure(te, FONT_MONO, 10.0f, SUB_BARS[i].label, 0.0f, &lw, NULL);
        text_draw(te, cv, FONT_MONO, 10.0f, bx + (bw - lw) * 0.5f, py + ph + 7.0f, 0.0f,
                  hov ? th->accent : th->text_muted, SUB_BARS[i].label);
    }
}

/* ==================== Mini Sparkline ==================== */

typedef struct {
    ChartDataset dataset;
    int series_idx;
} SparklineDrawData;

static void draw_sparkline(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const SparklineDrawData *d = user;
    const ChartDatasetDef *ds = &DATASETS[d->dataset];
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;

    int n = ds->point_count;
    float min_v = ds->series[d->series_idx].values[0];
    float max_v = min_v;
    for (int i = 1; i < n; i++) {
        float v = ds->series[d->series_idx].values[i];
        if (v < min_v) min_v = v;
        if (v > max_v) max_v = v;
    }
    float span = SDL_max(0.01f, max_v - min_v);
    SDL_FPoint pts[CHART_MAX_POINTS];
    for (int i = 0; i < n; i++) {
        float x = rect.x + 2.0f + (rect.w - 4.0f) * ((float)i / (float)(n - 1));
        float norm = (ds->series[d->series_idx].values[i] - min_v) / span;
        float y = rect.y + rect.h - 3.0f - norm * (rect.h - 6.0f);
        pts[i] = (SDL_FPoint){x, y};
    }

    Color c = series_color(th, d->series_idx);
    cv_area(cv, pts, n, rect.y + rect.h, color_alpha(c, 0.22f), color_alpha(c, 0.0f));
    cv_polyline(cv, pts, n, 1.6f, c);
}

typedef struct {
    const char *label;
    Color dot_color;
    bool active;
    float hover_t;
} LegendChipData;

static void draw_legend_chip(Ui *ui, SDL_FRect rect, SDL_FRect clip, void *user) {
    (void)clip;
    const LegendChipData *d = user;
    const UiTheme *th = &ui->theme;
    Canvas *cv = ui->cv;
    TextEngine *te = ui->te;

    Color bg = d->active ? color_alpha(d->dot_color, th->dark ? 0.16f : 0.11f) : th->surface_alt;
    bg = color_mix(bg, th->surface_hover, d->hover_t * 0.65f);
    Color bd = d->active ? color_alpha(d->dot_color, 0.55f) : th->border;
    Color fg = d->active ? th->text : th->text_muted;

    cv_rrect(cv, rect.x, rect.y, rect.w, rect.h, th->radius_sm, bg);
    cv_rrect_stroke(cv, rect.x, rect.y, rect.w, rect.h, th->radius_sm, 1.0f, bd);

    Color dc = d->active ? d->dot_color : color_alpha(d->dot_color, 0.35f);
    cv_disc(cv, rect.x + 12.0f, rect.y + rect.h * 0.5f, 4.0f, dc);

    FontRole role = d->active ? FONT_UI_BOLD : FONT_UI;
    float th_px = 0.0f;
    text_measure(te, role, 12.0f, d->label, 0.0f, NULL, &th_px);
    text_draw(te, cv, role, 12.0f, rect.x + 22.0f, rect.y + (rect.h - th_px) * 0.5f, 0.0f, fg, d->label);
}

static bool legend_chip(Ui *ui, const char *id, const char *label, Color dot_color, bool active) {
    UiWidgetState *st = ui_get_state(ui, id);
    bool hov = ui_state_hovered(ui, st);
    bool clicked = false;
    if (st) {
        if (hov) ui->want_pointer_cursor = true;
        if (hov && ui->in.mouse_released) clicked = true;
        float k = (ui->in.dt > 0.0f) ? (1.0f - expf(-ui->in.dt * 18.0f)) : 1.0f;
        st->hover_t += ((hov ? 1.0f : 0.0f) - st->hover_t) * k;
    }

    float tw = 0.0f;
    text_measure(ui->te, active ? FONT_UI_BOLD : FONT_UI, 12.0f, label, 0.0f, &tw, NULL);
    float chip_w = tw + 34.0f;
    float chip_h = ui->theme.compact ? 26.0f : 30.0f;

    LegendChipData d = {
        .label = label,
        .dot_color = dot_color,
        .active = active,
        .hover_t = st ? st->hover_t : 0.0f
    };
    ui_custom(ui, id, ui_px(chip_w), ui_px(chip_h), draw_legend_chip, &d, sizeof d);
    return clicked;
}

void view_charts_render(Ui *ui, const AppState *st, ActionQueue *actions) {
    const UiTheme *th = &ui->theme;
    const ChartDatasetDef *ds = &DATASETS[st->chart_dataset];
    ui_push_id(ui, "charts_view");

    /* Top Control Bar */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
    {
        if (ui_button(ui, "mode_area", "Area + Line", UI_BTN_SECONDARY,
                      st->chart_kind == CHART_KIND_AREA, NULL, ui_fit())) {
            action_queue_push(actions, ACT_CHART_SET_KIND, CHART_KIND_AREA);
        }
        if (ui_button(ui, "mode_line", "Multi-Line", UI_BTN_SECONDARY,
                      st->chart_kind == CHART_KIND_LINE, NULL, ui_fit())) {
            action_queue_push(actions, ACT_CHART_SET_KIND, CHART_KIND_LINE);
        }
        if (ui_button(ui, "mode_bar", "Bar Chart", UI_BTN_SECONDARY,
                      st->chart_kind == CHART_KIND_BAR, NULL, ui_fit())) {
            action_queue_push(actions, ACT_CHART_SET_KIND, CHART_KIND_BAR);
        }

        ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

        static const char *const DS_NAMES[CHART_DS_COUNT] = {
            "Dataset: Render Telemetry",
            "Dataset: API Traffic",
            "Dataset: Memory Profile"
        };
        int cur_ds = (int)st->chart_dataset;
        if (ui_dropdown(ui, "chart_dataset_dd", DS_NAMES, CHART_DS_COUNT, &cur_ds, ui_px(214.0f))) {
            action_queue_push(actions, ACT_CHART_SET_DATASET, cur_ds);
        }

        if (ui_button(ui, "opt_grid", st->chart_show_grid ? "Grid: On" : "Grid: Off",
                      UI_BTN_GHOST, st->chart_show_grid, NULL, ui_fit())) {
            action_queue_push(actions, ACT_CHART_TOGGLE_GRID, 0);
        }
        if (st->chart_kind != CHART_KIND_BAR) {
            if (ui_button(ui, "opt_pts", st->chart_show_points ? "Points: On" : "Points: Off",
                          UI_BTN_GHOST, st->chart_show_points, NULL, ui_fit())) {
                action_queue_push(actions, ACT_CHART_TOGGLE_POINTS, 0);
            }
        }
    }
    ui_box_end(ui);

    /* Main Vector Chart Card */
    ui_card_begin(ui, ui_grow(1.0f), ui_fit());
    {
        /* Card header + interactive series legend */
        ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 10.0f, UI_ALIGN_CENTER);
        {
            ui_col_begin(ui, ui_fit(), ui_fit(), 2.0f, UI_ALIGN_START);
            ui_label(ui, FONT_UI_BOLD, 15.5f, th->text, false, ds->title);
            ui_label(ui, FONT_UI, 12.0f, th->text_muted, false, ds->subtitle);
            ui_box_end(ui);

            ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));

            for (int s = 0; s < CHART_SERIES_COUNT; s++) {
                bool on = (st->chart_series_mask & (1u << (unsigned)s)) != 0;
                char lid[24];
                snprintf(lid, sizeof lid, "legend_%d", s);
                if (legend_chip(ui, lid, ds->series[s].name, series_color(th, s), on)) {
                    action_queue_push(actions, ACT_CHART_TOGGLE_SERIES, s);
                }
            }
        }
        ui_box_end(ui);

        /* Hit-test previous frame chart geometry for hover crosshair + overlay tooltip */
        MainChartDrawData mcd = {
            .kind = st->chart_kind,
            .dataset = st->chart_dataset,
            .series_mask = st->chart_series_mask,
            .show_grid = st->chart_show_grid,
            .show_points = st->chart_show_points,
            .hover_idx = -1
        };

        UiWidgetState *cst = ui_get_state(ui, "main_vector_chart");
        if (cst && cst->initialized && ui_state_hovered(ui, cst)) {
            SDL_FRect plot = main_chart_plot_rect(cst->rect);
            float mx = ui->in.mouse_x;
            float my = ui->in.mouse_y;
            if (mx >= plot.x - 8.0f && mx <= plot.x + plot.w + 8.0f &&
                my >= plot.y && my <= plot.y + plot.h) {
                int n = ds->point_count;
                int idx;
                if (st->chart_kind == CHART_KIND_BAR) {
                    float slot_w = plot.w / (float)n;
                    idx = (int)floorf((mx - plot.x) / slot_w);
                } else {
                    float t = (mx - plot.x) / plot.w;
                    idx = (int)lroundf(t * (float)(n - 1));
                }
                idx = SDL_clamp(idx, 0, n - 1);
                mcd.hover_idx = idx;

                ChartTooltipData tip = {
                    .anchor_x = mx,
                    .anchor_y = my,
                    .dataset = st->chart_dataset,
                    .series_mask = st->chart_series_mask,
                    .point_idx = idx
                };
                ui_overlay_push(ui, draw_chart_tooltip_overlay, &tip, sizeof tip);
            }
        }

        float chart_h = th->compact ? 260.0f : 300.0f;
        ui_custom(ui, "main_vector_chart", ui_grow(1.0f), ui_px(chart_h), draw_main_chart, &mcd, sizeof mcd);
    }
    ui_box_end(ui);

    /* Secondary 2-column Row: Regional Bar Breakdown + Series Stats with Sparklines */
    ui_row_begin(ui, ui_grow(1.0f), ui_fit(), th->gap_lg, UI_ALIGN_STRETCH);
    {
        /* Left: Compact Bar Chart */
        ui_card_begin(ui, ui_grow(1.0f), ui_fit());
        {
            ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
            ui_label(ui, FONT_UI_BOLD, 14.0f, th->text, false, "Regional Throughput Breakdown");
            ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
            ui_badge(ui, "k req/s", th->surface_alt, th->text_muted, false, th->accent);
            ui_box_end(ui);

            SubBarDrawData sbd = {.hovered_bar = -1};
            UiWidgetState *bst = ui_get_state(ui, "sub_bar_chart");
            if (bst && bst->initialized && ui_state_hovered(ui, bst)) {
                float px = bst->rect.x + 12.0f;
                float pw = SDL_max(40.0f, bst->rect.w - 24.0f);
                float mx = ui->in.mouse_x;
                if (mx >= px && mx <= px + pw) {
                    int idx = (int)floorf(((mx - px) / pw) * (float)SUB_BAR_COUNT);
                    if (idx >= 0 && idx < SUB_BAR_COUNT) {
                        sbd.hovered_bar = idx;
                        SubBarTooltipData tip = {
                            .anchor_x = mx,
                            .anchor_y = ui->in.mouse_y,
                            .bar_idx = idx
                        };
                        ui_overlay_push(ui, draw_sub_bar_tooltip, &tip, sizeof tip);
                    }
                }
            }
            ui_custom(ui, "sub_bar_chart", ui_grow(1.0f), ui_px(156.0f), draw_sub_bar_chart, &sbd, sizeof sbd);
        }
        ui_box_end(ui);

        /* Right: Series Summary & Sparklines */
        ui_card_begin(ui, ui_grow(1.0f), ui_fit());
        {
            ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 8.0f, UI_ALIGN_CENTER);
            ui_label(ui, FONT_UI_BOLD, 14.0f, th->text, false, "Series Summary & Trend");
            ui_spacer(ui, ui_grow(1.0f), ui_px(1.0f));
            ui_badge(ui, ds->unit, th->accent_soft, th->accent, false, th->accent);
            ui_box_end(ui);

            for (int s = 0; s < CHART_SERIES_COUNT; s++) {
                float min_v = ds->series[s].values[0];
                float max_v = min_v;
                float sum_v = 0.0f;
                for (int i = 0; i < ds->point_count; i++) {
                    float v = ds->series[s].values[i];
                    if (v < min_v) min_v = v;
                    if (v > max_v) max_v = v;
                    sum_v += v;
                }
                float avg_v = sum_v / (float)ds->point_count;
                bool active = (st->chart_series_mask & (1u << (unsigned)s)) != 0;

                if (s > 0) ui_divider(ui, false);

                ui_row_begin(ui, ui_grow(1.0f), ui_fit(), 12.0f, UI_ALIGN_CENTER);
                {
                    ui_col_begin(ui, ui_grow(1.0f), ui_fit(), 2.0f, UI_ALIGN_START);
                    ui_label(ui, FONT_UI_BOLD, 12.5f, active ? th->text : th->text_muted, false, ds->series[s].name);
                    char stat_buf[80];
                    snprintf(stat_buf, sizeof stat_buf, "Min %.1f  |  Avg %.1f  |  Peak %.1f %s",
                             min_v, avg_v, max_v, ds->unit);
                    ui_label(ui, FONT_MONO, 11.0f, th->text_secondary, false, stat_buf);
                    ui_box_end(ui);

                    SparklineDrawData sp = {.dataset = st->chart_dataset, .series_idx = s};
                    char sp_id[24];
                    snprintf(sp_id, sizeof sp_id, "spark_%d", s);
                    ui_custom(ui, sp_id, ui_px(110.0f), ui_px(32.0f), draw_sparkline, &sp, sizeof sp);
                }
                ui_box_end(ui);
            }
        }
        ui_box_end(ui);
    }
    ui_box_end(ui);

    ui_pop_id(ui);
}
