#include "gfx/text.h"
#include "util/json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, cap, "%s", src);
}

static bool load_path_list(const JsonValue *v, char out[FONT_MAX_CANDIDATES][FONT_PATH_MAX], int *out_count) {
    *out_count = 0;
    if (!v) return true;
    if (v->type == JSON_STRING) {
        copy_str(out[0], FONT_PATH_MAX, v->as.string.data);
        *out_count = 1;
        return true;
    }
    if (v->type == JSON_ARRAY) {
        for (size_t i = 0; i < v->as.array.len && *out_count < FONT_MAX_CANDIDATES; i++) {
            const char *s = json_as_string(v->as.array.items[i]);
            if (!s) return false;
            copy_str(out[(*out_count)++], FONT_PATH_MAX, s);
        }
        return true;
    }
    return false;
}

static bool load_family(const JsonValue *root, const char *key, FontFamilySpec *spec, char *err, size_t err_cap) {
    const JsonValue *obj = json_obj_get(root, key);
    if (!obj || obj->type != JSON_OBJECT) {
        snprintf(err, err_cap, "missing object '%s' in font config", key);
        return false;
    }
    const JsonValue *primary = json_obj_get(obj, "primary");
    if (!primary || !load_path_list(primary, spec->primary, &spec->primary_count) || spec->primary_count == 0) {
        snprintf(err, err_cap, "invalid or empty '%s.primary' in font config", key);
        return false;
    }
    const JsonValue *fallbacks = json_obj_get(obj, "fallbacks");
    if (fallbacks && !load_path_list(fallbacks, spec->fallbacks, &spec->fallback_count)) {
        snprintf(err, err_cap, "invalid '%s.fallbacks' in font config", key);
        return false;
    }
    return true;
}

bool font_config_load(FontConfig *cfg, const char *json_path, char *err, size_t err_cap) {
    memset(cfg, 0, sizeof *cfg);
    char parse_err[256] = {0};
    JsonValue *root = json_parse_file(json_path, parse_err, sizeof parse_err);
    if (!root) {
        snprintf(err, err_cap, "font config parse error (%s): %s", json_path, parse_err);
        return false;
    }
    if (root->type != JSON_OBJECT) {
        json_free(root);
        snprintf(err, err_cap, "font config root must be a JSON object");
        return false;
    }
    bool ok = load_family(root, "ui", &cfg->families[FONT_UI], err, err_cap) &&
              load_family(root, "mono", &cfg->families[FONT_MONO], err, err_cap);
    json_free(root);
    return ok;
}

static void clear_caches(TextEngine *te) {
    for (int i = 0; i < TEXT_OBJ_CACHE_MAX; i++) {
        if (te->cache[i].used) {
            if (te->cache[i].text) TTF_DestroyText(te->cache[i].text);
            free(te->cache[i].str);
            te->cache[i] = (TextCacheEntry){0};
        }
    }
    for (int i = 0; i < TEXT_FONT_CACHE_MAX; i++) {
        if (te->fonts[i].used) {
            if (te->fonts[i].primary) TTF_CloseFont(te->fonts[i].primary);
            for (int f = 0; f < te->fonts[i].fallback_count; f++) {
                if (te->fonts[i].fallbacks[f]) TTF_CloseFont(te->fonts[i].fallbacks[f]);
            }
            te->fonts[i] = (FontSlot){0};
        }
    }
}

static TTF_Font *get_font(TextEngine *te, FontRole role, int px_size) {
    if (role < 0 || role >= FONT_ROLE_COUNT) role = FONT_UI;
    px_size = SDL_clamp(px_size, 8, 192);

    for (int i = 0; i < TEXT_FONT_CACHE_MAX; i++) {
        if (te->fonts[i].used && te->fonts[i].role == role && te->fonts[i].px_size == px_size) {
            return te->fonts[i].primary;
        }
    }

    int slot_idx = -1;
    for (int i = 0; i < TEXT_FONT_CACHE_MAX; i++) {
        if (!te->fonts[i].used) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx < 0) {
        /* Evict slot 0 if cache fills up */
        slot_idx = 0;
        clear_caches(te);
    }

    const FontFamilySpec *spec = &te->config.families[role];
    TTF_Font *primary = NULL;
    const char *used_primary = NULL;
    for (int i = 0; i < spec->primary_count; i++) {
        primary = TTF_OpenFont(spec->primary[i], (float)px_size);
        if (primary) {
            used_primary = spec->primary[i];
            break;
        }
    }
    if (!primary) return NULL;

    FontSlot *slot = &te->fonts[slot_idx];
    slot->used = true;
    slot->role = role;
    slot->px_size = px_size;
    slot->primary = primary;
    slot->fallback_count = 0;

    if (te->resolved_primary[role][0] == '\0' && used_primary) {
        copy_str(te->resolved_primary[role], FONT_PATH_MAX, used_primary);
    }

    for (int i = 0; i < spec->fallback_count && slot->fallback_count < FONT_MAX_FALLBACKS; i++) {
        TTF_Font *fb = TTF_OpenFont(spec->fallbacks[i], (float)px_size);
        if (fb) {
            if (TTF_AddFallbackFont(primary, fb)) {
                slot->fallbacks[slot->fallback_count++] = fb;
                if (te->resolved_fallback[role][0] == '\0') {
                    copy_str(te->resolved_fallback[role], FONT_PATH_MAX, spec->fallbacks[i]);
                }
            } else {
                TTF_CloseFont(fb);
            }
        }
    }

    return primary;
}

bool text_init(TextEngine *te, SDL_Renderer *ren, const FontConfig *cfg, float dpi_scale, char *err, size_t err_cap) {
    memset(te, 0, sizeof *te);
    te->ren = ren;
    te->config = *cfg;
    te->scale = dpi_scale > 0.0f ? dpi_scale : 1.0f;
    te->engine = TTF_CreateRendererTextEngine(ren);
    if (!te->engine) {
        snprintf(err, err_cap, "TTF_CreateRendererTextEngine failed: %s", SDL_GetError());
        return false;
    }

    /* Validate that both UI and Mono primary fonts can be opened */
    if (!get_font(te, FONT_UI, (int)lroundf(14.0f * te->scale))) {
        snprintf(err, err_cap, "failed to open any UI primary font: %s", SDL_GetError());
        text_destroy(te);
        return false;
    }
    if (!get_font(te, FONT_MONO, (int)lroundf(13.0f * te->scale))) {
        snprintf(err, err_cap, "failed to open any Mono primary font: %s", SDL_GetError());
        text_destroy(te);
        return false;
    }
    return true;
}

void text_destroy(TextEngine *te) {
    clear_caches(te);
    if (te->engine) {
        TTF_DestroyRendererTextEngine(te->engine);
        te->engine = NULL;
    }
}

void text_set_scale(TextEngine *te, float dpi_scale) {
    float s = dpi_scale > 0.0f ? dpi_scale : 1.0f;
    if (fabsf(s - te->scale) > 0.01f) {
        clear_caches(te);
        te->scale = s;
    }
}

void text_begin_frame(TextEngine *te) {
    te->frame++;
}

static uint64_t hash_key(FontRole role, int px_size, int wrap_px, const char *s) {
    uint64_t h = 14695981039346656037ULL;
    h ^= (uint64_t)role; h *= 1099511628211ULL;
    h ^= (uint64_t)px_size; h *= 1099511628211ULL;
    h ^= (uint64_t)wrap_px; h *= 1099511628211ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint64_t)(*p);
        h *= 1099511628211ULL;
    }
    return h;
}

static TTF_Text *get_cached_text(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp) {
    if (!utf8) utf8 = "";
    int px_size = (int)lroundf(size_dp * te->scale);
    int wrap_px = wrap_dp > 0.0f ? (int)lroundf(wrap_dp * te->scale) : 0;
    uint64_t h = hash_key(role, px_size, wrap_px, utf8);

    int free_idx = -1;
    int oldest_idx = 0;
    uint64_t oldest_frame = UINT64_MAX;

    for (int i = 0; i < TEXT_OBJ_CACHE_MAX; i++) {
        TextCacheEntry *e = &te->cache[i];
        if (!e->used) {
            if (free_idx < 0) free_idx = i;
            continue;
        }
        if (e->hash == h && e->role == role && e->px_size == px_size && e->wrap_px == wrap_px &&
            strcmp(e->str, utf8) == 0) {
            e->last_frame = te->frame;
            return e->text;
        }
        if (e->last_frame < oldest_frame) {
            oldest_frame = e->last_frame;
            oldest_idx = i;
        }
    }

    TTF_Font *font = get_font(te, role, px_size);
    if (!font) return NULL;

    TTF_Text *t = TTF_CreateText(te->engine, font, utf8, 0);
    if (!t) return NULL;
    if (wrap_px > 0) {
        TTF_SetTextWrapWidth(t, wrap_px);
    }

    int idx = free_idx >= 0 ? free_idx : oldest_idx;
    TextCacheEntry *dst = &te->cache[idx];
    if (dst->used) {
        if (dst->text) TTF_DestroyText(dst->text);
        free(dst->str);
    }

    size_t len = strlen(utf8);
    char *copy = malloc(len + 1);
    if (!copy) {
        TTF_DestroyText(t);
        *dst = (TextCacheEntry){0};
        return NULL;
    }
    memcpy(copy, utf8, len + 1);

    *dst = (TextCacheEntry){
        .used = true,
        .hash = h,
        .role = role,
        .px_size = px_size,
        .wrap_px = wrap_px,
        .str = copy,
        .text = t,
        .last_frame = te->frame
    };
    return t;
}

float text_line_height(TextEngine *te, FontRole role, float size_dp) {
    int px_size = (int)lroundf(size_dp * te->scale);
    TTF_Font *font = get_font(te, role, px_size);
    if (!font) return size_dp * 1.3f;
    return (float)TTF_GetFontHeight(font) / te->scale;
}

void text_measure(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, float *out_w, float *out_h) {
    TTF_Text *t = get_cached_text(te, role, size_dp, utf8, wrap_dp);
    int w = 0, h = 0;
    if (t) TTF_GetTextSize(t, &w, &h);
    if (out_w) *out_w = (float)w / te->scale;
    if (out_h) *out_h = (float)h / te->scale;
}

void text_draw(TextEngine *te, Canvas *cv, FontRole role, float size_dp, float x_dp, float y_dp, float wrap_dp, Color color, const char *utf8) {
    if (!utf8 || utf8[0] == '\0' || color.a <= 0.0f) return;
    TTF_Text *t = get_cached_text(te, role, size_dp, utf8, wrap_dp);
    if (!t) return;
    cv_flush(cv);
    TTF_SetTextColorFloat(t, color.r, color.g, color.b, color.a);
    float px = floorf(x_dp * te->scale + 0.5f);
    float py = floorf(y_dp * te->scale + 0.5f);
    TTF_DrawRendererText(t, px, py);
}

const char *text_resolved_primary(const TextEngine *te, FontRole role) {
    if (role < 0 || role >= FONT_ROLE_COUNT) return "";
    return te->resolved_primary[role];
}

const char *text_resolved_fallback(const TextEngine *te, FontRole role) {
    if (role < 0 || role >= FONT_ROLE_COUNT) return "";
    return te->resolved_fallback[role];
}
