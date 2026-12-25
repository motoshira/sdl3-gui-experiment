#include "gfx/canvas.h"

#include <math.h>
#include <stdlib.h>

#define CV_INITIAL_CAP 65536
#define CV_PI 3.14159265358979323846f
#define CV_TAU 6.28318530717958647692f

bool cv_init(Canvas *cv, SDL_Renderer *r) {
    *cv = (Canvas){.r = r, .scale = 1.0f, .cap = CV_INITIAL_CAP};
    cv->v = malloc(sizeof(SDL_Vertex) * (size_t)cv->cap);
    return cv->v != NULL;
}

void cv_free(Canvas *cv) {
    free(cv->v);
    cv->v = NULL;
    cv->nv = 0;
    cv->cap = 0;
}

void cv_begin(Canvas *cv, float dpi_scale) {
    cv->scale = dpi_scale > 0.0f ? dpi_scale : 1.0f;
    cv->nv = 0;
    cv->clip_depth = 0;
    cv->draw_calls = 0;
    cv->total_verts = 0;
    SDL_SetRenderClipRect(cv->r, NULL);
}

void cv_flush(Canvas *cv) {
    if (cv->nv > 0) {
        SDL_RenderGeometry(cv->r, NULL, cv->v, cv->nv, NULL, 0);
        cv->draw_calls++;
        cv->total_verts += cv->nv;
        cv->nv = 0;
    }
}

static SDL_Vertex *reserve(Canvas *cv, int n) {
    if (cv->nv + n > cv->cap) cv_flush(cv);
    SDL_Vertex *out = cv->v + cv->nv;
    cv->nv += n;
    return out;
}

static inline void put_px(SDL_Vertex *v, float px, float py, Color c) {
    v->position = (SDL_FPoint){px, py};
    v->color = (SDL_FColor){c.r, c.g, c.b, c.a};
    v->tex_coord = (SDL_FPoint){0.0f, 0.0f};
}

static inline void tri_px(Canvas *cv, float x0, float y0, Color c0, float x1, float y1, Color c1, float x2, float y2, Color c2) {
    SDL_Vertex *v = reserve(cv, 3);
    put_px(&v[0], x0, y0, c0);
    put_px(&v[1], x1, y1, c1);
    put_px(&v[2], x2, y2, c2);
}

static inline void quad_px(Canvas *cv, float x0, float y0, Color c0, float x1, float y1, Color c1, float x2, float y2, Color c2, float x3, float y3, Color c3) {
    SDL_Vertex *v = reserve(cv, 6);
    put_px(&v[0], x0, y0, c0);
    put_px(&v[1], x1, y1, c1);
    put_px(&v[2], x2, y2, c2);
    put_px(&v[3], x0, y0, c0);
    put_px(&v[4], x2, y2, c2);
    put_px(&v[5], x3, y3, c3);
}

void cv_clear(Canvas *cv, Color c) {
    cv_flush(cv);
    SDL_SetRenderDrawColorFloat(cv->r, c.r, c.g, c.b, c.a);
    SDL_RenderClear(cv->r);
}

void cv_clip_push(Canvas *cv, float x, float y, float w, float h) {
    cv_flush(cv);
    float s = cv->scale;
    int x0 = (int)floorf(x * s);
    int y0 = (int)floorf(y * s);
    int x1 = (int)ceilf((x + w) * s);
    int y1 = (int)ceilf((y + h) * s);
    SDL_Rect r = {x0, y0, SDL_max(0, x1 - x0), SDL_max(0, y1 - y0)};

    if (cv->clip_depth > 0) {
        SDL_Rect inter = {0, 0, 0, 0};
        if (SDL_GetRectIntersection(&r, &cv->clip_stack[cv->clip_depth - 1], &inter)) {
            r = inter;
        } else {
            r = (SDL_Rect){0, 0, 0, 0};
        }
    }
    if (cv->clip_depth < CV_CLIP_MAX) {
        cv->clip_stack[cv->clip_depth++] = r;
    }
    SDL_SetRenderClipRect(cv->r, &r);
}

void cv_clip_pop(Canvas *cv) {
    cv_flush(cv);
    if (cv->clip_depth > 0) cv->clip_depth--;
    if (cv->clip_depth > 0) {
        SDL_SetRenderClipRect(cv->r, &cv->clip_stack[cv->clip_depth - 1]);
    } else {
        SDL_SetRenderClipRect(cv->r, NULL);
    }
}

void cv_rect(Canvas *cv, float x, float y, float w, float h, Color c) {
    if (w <= 0.0f || h <= 0.0f || c.a <= 0.0f) return;
    float s = cv->scale;
    float x0 = x * s, y0 = y * s, x1 = (x + w) * s, y1 = (y + h) * s;
    quad_px(cv, x0, y0, c, x1, y0, c, x1, y1, c, x0, y1, c);
}

void cv_rect_stroke(Canvas *cv, float x, float y, float w, float h, float thickness, Color c) {
    if (w <= 0.0f || h <= 0.0f || thickness <= 0.0f || c.a <= 0.0f) return;
    float t = SDL_min(thickness, SDL_min(w, h) * 0.5f);
    cv_rect(cv, x, y, w, t, c);
    cv_rect(cv, x, y + h - t, w, t, c);
    cv_rect(cv, x, y + t, t, h - 2.0f * t, c);
    cv_rect(cv, x + w - t, y + t, t, h - 2.0f * t, c);
}

/* Build closed convex rounded-rectangle contour in physical pixels. */
static int build_rrect_contour(SDL_FPoint *pts, int max_pts, float x, float y, float w, float h, float rad, int segs) {
    int n = 0;
    float r = SDL_clamp(rad, 0.0f, SDL_min(w, h) * 0.5f);
    if (r < 0.5f) {
        if (max_pts < 4) return 0;
        pts[0] = (SDL_FPoint){x, y};
        pts[1] = (SDL_FPoint){x + w, y};
        pts[2] = (SDL_FPoint){x + w, y + h};
        pts[3] = (SDL_FPoint){x, y + h};
        return 4;
    }

    const float cx[4] = {x + w - r, x + w - r, x + r, x + r};
    const float cy[4] = {y + r, y + h - r, y + h - r, y + r};
    const float a0[4] = {-CV_PI * 0.5f, 0.0f, CV_PI * 0.5f, CV_PI};

    for (int corner = 0; corner < 4; corner++) {
        for (int i = 0; i <= segs; i++) {
            if (n >= max_pts) return n;
            float a = a0[corner] + (CV_PI * 0.5f) * ((float)i / (float)segs);
            pts[n++] = (SDL_FPoint){cx[corner] + cosf(a) * r, cy[corner] + sinf(a) * r};
        }
    }
    return n;
}

static int corner_segments(float rad_px) {
    int s = (int)ceilf(rad_px * 0.45f);
    return SDL_clamp(s, 4, 24);
}

static void fill_convex_aa(Canvas *cv, const SDL_FPoint *pts, int n, Color c, float feather_px) {
    if (n < 3) return;
    float cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < n; i++) {
        cx += pts[i].x;
        cy += pts[i].y;
    }
    cx /= (float)n;
    cy /= (float)n;

    /* Solid interior fan */
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        tri_px(cv, cx, cy, c, pts[i].x, pts[i].y, c, pts[j].x, pts[j].y, c);
    }

    if (feather_px <= 0.0f) return;

    /* 1px anti-aliased fringe along outward normals */
    Color zero = color_alpha(c, 0.0f);
    SDL_FPoint normals[128];
    if (n > 128) return;

    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float dx = pts[j].x - pts[i].x;
        float dy = pts[j].y - pts[i].y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 1e-4f) {
            /* Clockwise contour in screen coords (y down) -> outward normal is (dy, -dx). */
            normals[i] = (SDL_FPoint){dy / len, -dx / len};
        } else {
            normals[i] = (SDL_FPoint){0.0f, 0.0f};
        }
    }

    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        int prev = (i + n - 1) % n;
        /* Average adjacent edge normals at vertices for smooth miter */
        float n0x = normals[prev].x + normals[i].x;
        float n0y = normals[prev].y + normals[i].y;
        float l0 = sqrtf(n0x * n0x + n0y * n0y);
        if (l0 > 1e-4f) { n0x /= l0; n0y /= l0; }

        float n1x = normals[i].x + normals[j].x;
        float n1y = normals[i].y + normals[j].y;
        float l1 = sqrtf(n1x * n1x + n1y * n1y);
        if (l1 > 1e-4f) { n1x /= l1; n1y /= l1; }

        quad_px(cv,
                pts[i].x, pts[i].y, c,
                pts[j].x, pts[j].y, c,
                pts[j].x + n1x * feather_px, pts[j].y + n1y * feather_px, zero,
                pts[i].x + n0x * feather_px, pts[i].y + n0y * feather_px, zero);
    }
}

void cv_rrect(Canvas *cv, float x, float y, float w, float h, float radius, Color c) {
    if (w <= 0.0f || h <= 0.0f || c.a <= 0.0f) return;
    float s = cv->scale;
    float px = x * s, py = y * s, pw = w * s, ph = h * s, pr = radius * s;
    if (pr < 0.5f) {
        cv_rect(cv, x, y, w, h, c);
        return;
    }
    SDL_FPoint pts[128];
    int segs = corner_segments(pr);
    int n = build_rrect_contour(pts, 128, px + 0.5f, py + 0.5f, SDL_max(0.0f, pw - 1.0f), SDL_max(0.0f, ph - 1.0f), SDL_max(0.0f, pr - 0.5f), segs);
    fill_convex_aa(cv, pts, n, c, 1.0f);
}

void cv_rrect_stroke(Canvas *cv, float x, float y, float w, float h, float radius, float thickness, Color c) {
    if (w <= 0.0f || h <= 0.0f || thickness <= 0.0f || c.a <= 0.0f) return;
    float s = cv->scale;
    float px = x * s, py = y * s, pw = w * s, ph = h * s;
    float pr = SDL_clamp(radius * s, 0.0f, SDL_min(pw, ph) * 0.5f);
    float pt = SDL_clamp(thickness * s, 0.5f, SDL_min(pw, ph) * 0.5f);

    if (pr < 0.5f) {
        cv_rect_stroke(cv, x, y, w, h, thickness, c);
        return;
    }

    int segs = corner_segments(pr);
    SDL_FPoint outer[128], inner[128];
    int n = build_rrect_contour(outer, 128, px, py, pw, ph, pr, segs);
    float ir = SDL_max(0.0f, pr - pt);
    int ni = build_rrect_contour(inner, 128, px + pt, py + pt, SDL_max(0.0f, pw - 2.0f * pt), SDL_max(0.0f, ph - 2.0f * pt), ir, segs);

    /* If inner collapsed to sharp corners while outer has curved corners, build inner with matching vertex count. */
    if (ni != n) {
        float ix = px + pt, iy = py + pt;
        float iw = SDL_max(0.0f, pw - 2.0f * pt), ih = SDL_max(0.0f, ph - 2.0f * pt);
        const float cx[4] = {ix + iw - ir, ix + iw - ir, ix + ir, ix + ir};
        const float cy[4] = {iy + ir, iy + ih - ir, iy + ih - ir, iy + ir};
        const float a0[4] = {-CV_PI * 0.5f, 0.0f, CV_PI * 0.5f, CV_PI};
        int idx = 0;
        for (int corner = 0; corner < 4; corner++) {
            for (int i = 0; i <= segs && idx < 128; i++) {
                float a = a0[corner] + (CV_PI * 0.5f) * ((float)i / (float)segs);
                inner[idx++] = (SDL_FPoint){cx[corner] + cosf(a) * ir, cy[corner] + sinf(a) * ir};
            }
        }
        ni = idx;
    }
    if (n != ni || n < 3) return;

    Color zero = color_alpha(c, 0.0f);
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        quad_px(cv,
                outer[i].x, outer[i].y, c,
                outer[j].x, outer[j].y, c,
                inner[j].x, inner[j].y, c,
                inner[i].x, inner[i].y, c);

        /* Subtle 0.75px outer AA feather */
        float dx = outer[j].x - outer[i].x;
        float dy = outer[j].y - outer[i].y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 1e-4f) {
            float nx = dy / len * 0.75f;
            float ny = -dx / len * 0.75f;
            quad_px(cv,
                    outer[i].x, outer[i].y, c,
                    outer[j].x, outer[j].y, c,
                    outer[j].x + nx, outer[j].y + ny, zero,
                    outer[i].x + nx, outer[i].y + ny, zero);
        }
    }
}

void cv_shadow_rrect(Canvas *cv, float x, float y, float w, float h, float radius, float elevation, Color tint) {
    if (elevation <= 0.0f || tint.a <= 0.0f) return;
    const int layers = 5;
    for (int i = layers; i >= 1; i--) {
        float f = (float)i / (float)layers;
        float spread = elevation * f * 1.15f;
        float y_off = elevation * f * 0.55f;
        float alpha = tint.a * (1.0f - f * 0.72f) / (float)layers * 1.45f;
        cv_rrect(cv, x - spread, y - spread * 0.5f + y_off, w + spread * 2.0f, h + spread * 1.5f, radius + spread, color_alpha(tint, alpha));
    }
}

void cv_disc(Canvas *cv, float cx, float cy, float r, Color c) {
    if (r <= 0.0f || c.a <= 0.0f) return;
    float s = cv->scale;
    float px = cx * s, py = cy * s, pr = r * s;
    int n = SDL_clamp((int)ceilf(pr * 0.9f), 16, 72);
    float inner_r = SDL_max(0.0f, pr - 0.5f);
    float outer_r = pr + 0.5f;
    Color zero = color_alpha(c, 0.0f);

    float pc = 1.0f, ps = 0.0f;
    for (int i = 1; i <= n; i++) {
        float a = CV_TAU * (float)i / (float)n;
        float nc = cosf(a), ns = sinf(a);
        tri_px(cv, px, py, c, px + pc * inner_r, py + ps * inner_r, c, px + nc * inner_r, py + ns * inner_r, c);
        quad_px(cv,
                px + pc * inner_r, py + ps * inner_r, c,
                px + nc * inner_r, py + ns * inner_r, c,
                px + nc * outer_r, py + ns * outer_r, zero,
                px + pc * outer_r, py + ps * outer_r, zero);
        pc = nc;
        ps = ns;
    }
}

void cv_ring(Canvas *cv, float cx, float cy, float r, float thickness, Color c) {
    if (r <= 0.0f || thickness <= 0.0f || c.a <= 0.0f) return;
    float s = cv->scale;
    float px = cx * s, py = cy * s;
    float ro = (r + thickness * 0.5f) * s;
    float ri = SDL_max(0.0f, (r - thickness * 0.5f) * s);
    int n = SDL_clamp((int)ceilf(ro * 0.9f), 16, 72);

    float pc = 1.0f, ps = 0.0f;
    for (int i = 1; i <= n; i++) {
        float a = CV_TAU * (float)i / (float)n;
        float nc = cosf(a), ns = sinf(a);
        quad_px(cv,
                px + pc * ri, py + ps * ri, c,
                px + pc * ro, py + ps * ro, c,
                px + nc * ro, py + ns * ro, c,
                px + nc * ri, py + ns * ri, c);
        pc = nc;
        ps = ns;
    }
}

void cv_tri(Canvas *cv, float x0, float y0, float x1, float y1, float x2, float y2, Color c) {
    if (c.a <= 0.0f) return;
    float s = cv->scale;
    tri_px(cv, x0 * s, y0 * s, c, x1 * s, y1 * s, c, x2 * s, y2 * s, c);
}

void cv_line(Canvas *cv, float x0, float y0, float x1, float y1, float thickness, Color c) {
    if (thickness <= 0.0f || c.a <= 0.0f) return;
    float s = cv->scale;
    float ax = x0 * s, ay = y0 * s, bx = x1 * s, by = y1 * s;
    float dx = bx - ax, dy = by - ay;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f) return;

    float half = thickness * s * 0.5f;
    float feather = 0.85f;
    float core = SDL_max(0.0f, half - feather * 0.5f);
    float outer = core + feather;

    float nx = -dy / len;
    float ny = dx / len;
    Color zero = color_alpha(c, 0.0f);

    if (core > 0.0f) {
        quad_px(cv,
                ax + nx * core, ay + ny * core, c,
                bx + nx * core, by + ny * core, c,
                bx - nx * core, by - ny * core, c,
                ax - nx * core, ay - ny * core, c);
    }
    quad_px(cv,
            ax + nx * core, ay + ny * core, c,
            bx + nx * core, by + ny * core, c,
            bx + nx * outer, by + ny * outer, zero,
            ax + nx * outer, ay + ny * outer, zero);
    quad_px(cv,
            ax - nx * core, ay - ny * core, c,
            bx - nx * core, by - ny * core, c,
            bx - nx * outer, by - ny * outer, zero,
            ax - nx * outer, ay - ny * outer, zero);
}

void cv_dashed_line(Canvas *cv, float x0, float y0, float x1, float y1, float thickness, float dash, float gap, Color c) {
    if (thickness <= 0.0f || dash <= 0.0f || c.a <= 0.0f) return;
    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-3f) return;
    float ux = dx / len;
    float uy = dy / len;
    float step = dash + SDL_max(0.0f, gap);
    for (float d = 0.0f; d < len; d += step) {
        float d1 = SDL_min(len, d + dash);
        cv_line(cv, x0 + ux * d, y0 + uy * d, x0 + ux * d1, y0 + uy * d1, thickness, c);
    }
}

void cv_polyline(Canvas *cv, const SDL_FPoint *pts, int count, float thickness, Color c) {
    if (!pts || count < 2 || thickness <= 0.0f || c.a <= 0.0f) return;
    for (int i = 0; i < count - 1; i++) {
        cv_line(cv, pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, thickness, c);
        if (i > 0) {
            cv_disc(cv, pts[i].x, pts[i].y, thickness * 0.5f, c);
        }
    }
}

void cv_area(Canvas *cv, const SDL_FPoint *pts, int count, float baseline_y, Color top_c, Color bottom_c) {
    if (!pts || count < 2) return;
    float s = cv->scale;
    float by = baseline_y * s;
    for (int i = 0; i < count - 1; i++) {
        float x0 = pts[i].x * s, y0 = pts[i].y * s;
        float x1 = pts[i + 1].x * s, y1 = pts[i + 1].y * s;
        quad_px(cv,
                x0, y0, top_c,
                x1, y1, top_c,
                x1, by, bottom_c,
                x0, by, bottom_c);
    }
}
