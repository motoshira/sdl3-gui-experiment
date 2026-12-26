#ifndef GFX_TEXT_H
#define GFX_TEXT_H

#include "gfx/canvas.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FONT_MAX_CANDIDATES 8
#define FONT_MAX_FALLBACKS 4
#define FONT_PATH_MAX 256
#define TEXT_FONT_CACHE_MAX 48
#define TEXT_OBJ_CACHE_MAX 256

typedef enum {
    FONT_UI = 0,
    FONT_UI_BOLD = 1,
    FONT_MONO = 2,
    FONT_ROLE_COUNT = 3
} FontRole;

typedef struct {
    char path[FONT_PATH_MAX];
    int face;
    bool bold;
} FontSource;

typedef struct {
    FontSource primary[FONT_MAX_CANDIDATES];
    int primary_count;
    FontSource fallbacks[FONT_MAX_CANDIDATES];
    int fallback_count;
} FontFamilySpec;

typedef struct {
    FontFamilySpec families[FONT_ROLE_COUNT];
} FontConfig;

typedef struct {
    bool used;
    FontRole role;
    int px_size;
    TTF_Font *primary;
    TTF_Font *fallbacks[FONT_MAX_FALLBACKS];
    int fallback_count;
} FontSlot;

typedef struct {
    bool used;
    uint64_t hash;
    FontRole role;
    int px_size;
    int wrap_px;
    char *str;
    TTF_Text *text;
    uint64_t last_frame;
} TextCacheEntry;

typedef struct {
    SDL_Renderer *ren;
    TTF_TextEngine *engine;
    FontConfig config;
    float scale;
    uint64_t frame;
    FontSlot fonts[TEXT_FONT_CACHE_MAX];
    TextCacheEntry cache[TEXT_OBJ_CACHE_MAX];
    char resolved_primary[FONT_ROLE_COUNT][FONT_PATH_MAX];
    char resolved_fallback[FONT_ROLE_COUNT][FONT_PATH_MAX];
    int frame_cache_hits;
    int frame_cache_misses;
    int frame_cache_evictions;
} TextEngine;

bool font_config_load(FontConfig *cfg, const char *json_path, char *err, size_t err_cap);

bool text_init(TextEngine *te, SDL_Renderer *ren, const FontConfig *cfg, float dpi_scale, char *err, size_t err_cap);
void text_destroy(TextEngine *te);
void text_set_scale(TextEngine *te, float dpi_scale);
void text_begin_frame(TextEngine *te);

float text_line_height(TextEngine *te, FontRole role, float size_dp);
float text_line_skip(TextEngine *te, FontRole role, float size_dp);
void text_measure(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, float *out_w, float *out_h);
void text_draw(TextEngine *te, Canvas *cv, FontRole role, float size_dp, float x_dp, float y_dp, float wrap_dp, Color color, const char *utf8);

int text_hit_test(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, float x_dp, float y_dp);
SDL_FRect text_caret_rect(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, int byte_offset);
int text_selection_rects(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, int start_byte, int end_byte, SDL_FRect *out_rects, int max_rects);

const char *text_resolved_primary(const TextEngine *te, FontRole role);
const char *text_resolved_fallback(const TextEngine *te, FontRole role);
int text_cache_used(const TextEngine *te);
int text_font_slots_used(const TextEngine *te);

#endif
