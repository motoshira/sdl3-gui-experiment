#ifndef GFX_CANVAS_H
#define GFX_CANVAS_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#define CV_CLIP_MAX 32

typedef struct {
    float r, g, b, a;
} Color;

static inline Color color_rgba(float r, float g, float b, float a) {
    return (Color){r, g, b, a};
}

static inline Color color_hex(uint32_t rgb, float a) {
    return (Color){
        (float)((rgb >> 16) & 0xFFu) / 255.0f,
        (float)((rgb >> 8) & 0xFFu) / 255.0f,
        (float)(rgb & 0xFFu) / 255.0f,
        a
    };
}

static inline Color color_alpha(Color c, float a) {
    c.a *= a;
    return c;
}

static inline Color color_mix(Color x, Color y, float t) {
    return (Color){
        x.r + (y.r - x.r) * t,
        x.g + (y.g - x.g) * t,
        x.b + (y.b - x.b) * t,
        x.a + (y.a - x.a) * t
    };
}

typedef struct {
    SDL_Renderer *r;
    float scale;
    SDL_Vertex *v;
    int nv;
    int cap;
    SDL_Rect clip_stack[CV_CLIP_MAX];
    int clip_depth;
    int draw_calls;
    int total_verts;
} Canvas;

bool cv_init(Canvas *cv, SDL_Renderer *r);
void cv_free(Canvas *cv);
void cv_begin(Canvas *cv, float dpi_scale);
void cv_flush(Canvas *cv);

void cv_clear(Canvas *cv, Color c);
void cv_clip_push(Canvas *cv, float x, float y, float w, float h);
void cv_clip_pop(Canvas *cv);

void cv_rect(Canvas *cv, float x, float y, float w, float h, Color c);
void cv_rect_stroke(Canvas *cv, float x, float y, float w, float h, float thickness, Color c);
void cv_rrect(Canvas *cv, float x, float y, float w, float h, float radius, Color c);
void cv_rrect_stroke(Canvas *cv, float x, float y, float w, float h, float radius, float thickness, Color c);
void cv_shadow_rrect(Canvas *cv, float x, float y, float w, float h, float radius, float elevation, Color tint);

void cv_disc(Canvas *cv, float cx, float cy, float r, Color c);
void cv_ring(Canvas *cv, float cx, float cy, float r, float thickness, Color c);
void cv_tri(Canvas *cv, float x0, float y0, float x1, float y1, float x2, float y2, Color c);
void cv_line(Canvas *cv, float x0, float y0, float x1, float y1, float thickness, Color c);
void cv_dashed_line(Canvas *cv, float x0, float y0, float x1, float y1, float thickness, float dash, float gap, Color c);
void cv_polyline(Canvas *cv, const SDL_FPoint *pts, int count, float thickness, Color c);
void cv_area(Canvas *cv, const SDL_FPoint *pts, int count, float baseline_y, Color top_c, Color bottom_c);

#endif
