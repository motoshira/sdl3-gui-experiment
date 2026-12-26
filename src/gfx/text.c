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

static bool parse_font_source(const JsonValue *v, FontSource *out) {
    memset(out, 0, sizeof *out);
    if (!v) return false;
    if (v->type == JSON_STRING) {
        copy_str(out->path, FONT_PATH_MAX, v->as.string.data);
        return out->path[0] != '\0';
    }
    if (v->type == JSON_OBJECT) {
        const char *path = json_as_string(json_obj_get(v, "path"));
        if (!path || path[0] == '\0') return false;
        copy_str(out->path, FONT_PATH_MAX, path);

        const JsonValue *face = json_obj_get(v, "face");
        if (face) {
            if (face->type != JSON_NUMBER) return false;
            out->face = (int)lround(face->as.number);
            if (out->face < 0) out->face = 0;
        }
        const JsonValue *bold = json_obj_get(v, "bold");
        if (bold) {
            if (bold->type != JSON_BOOL) return false;
            out->bold = bold->as.boolean;
        }
        return true;
    }
    return false;
}

static bool load_source_list(const JsonValue *v, FontSource out[FONT_MAX_CANDIDATES], int *out_count) {
    *out_count = 0;
    if (!v) return true;
    if (v->type == JSON_STRING || v->type == JSON_OBJECT) {
        if (!parse_font_source(v, &out[0])) return false;
        *out_count = 1;
        return true;
    }
    if (v->type == JSON_ARRAY) {
        for (size_t i = 0; i < v->as.array.len && *out_count < FONT_MAX_CANDIDATES; i++) {
            if (!parse_font_source(v->as.array.items[i], &out[*out_count])) return false;
            (*out_count)++;
        }
        return true;
    }
    return false;
}

static bool load_family(const JsonValue *root, const char *key, bool required, FontFamilySpec *spec, char *err, size_t err_cap) {
    const JsonValue *obj = json_obj_get(root, key);
    if (!obj) {
        if (!required) return true;
        snprintf(err, err_cap, "missing object '%s' in font config", key);
        return false;
    }
    if (obj->type != JSON_OBJECT) {
        snprintf(err, err_cap, "expected object '%s' in font config", key);
        return false;
    }
    const JsonValue *primary = json_obj_get(obj, "primary");
    if (!primary || !load_source_list(primary, spec->primary, &spec->primary_count) || spec->primary_count == 0) {
        snprintf(err, err_cap, "invalid or empty '%s.primary' in font config", key);
        return false;
    }
    const JsonValue *fallbacks = json_obj_get(obj, "fallbacks");
    if (fallbacks && !load_source_list(fallbacks, spec->fallbacks, &spec->fallback_count)) {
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
    bool ok = load_family(root, "ui", true, &cfg->families[FONT_UI], err, err_cap) &&
              load_family(root, "ui_bold", false, &cfg->families[FONT_UI_BOLD], err, err_cap) &&
              load_family(root, "mono", true, &cfg->families[FONT_MONO], err, err_cap);
    json_free(root);

    /* If ui_bold is omitted, synthesize it from ui with TTF_STYLE_BOLD. */
    if (ok && cfg->families[FONT_UI_BOLD].primary_count == 0) {
        cfg->families[FONT_UI_BOLD] = cfg->families[FONT_UI];
        for (int i = 0; i < cfg->families[FONT_UI_BOLD].primary_count; i++) {
            cfg->families[FONT_UI_BOLD].primary[i].bold = true;
        }
        for (int i = 0; i < cfg->families[FONT_UI_BOLD].fallback_count; i++) {
            cfg->families[FONT_UI_BOLD].fallbacks[i].bold = true;
        }
    }
    return ok;
}

static TTF_Font *open_font_source(const FontSource *src, int px_size) {
    SDL_PropertiesID props = SDL_CreateProperties();
    if (!props) return NULL;
    SDL_SetStringProperty(props, TTF_PROP_FONT_CREATE_FILENAME_STRING, src->path);
    SDL_SetFloatProperty(props, TTF_PROP_FONT_CREATE_SIZE_FLOAT, (float)px_size);
    if (src->face > 0) {
        SDL_SetNumberProperty(props, TTF_PROP_FONT_CREATE_FACE_NUMBER, src->face);
    }
    TTF_Font *font = TTF_OpenFontWithProperties(props);
    SDL_DestroyProperties(props);
    if (font && src->bold) {
        TTF_SetFontStyle(font, TTF_STYLE_BOLD);
    }
    return font;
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
        slot_idx = 0;
        clear_caches(te);
    }

    const FontFamilySpec *spec = &te->config.families[role];
    TTF_Font *primary = NULL;
    const FontSource *used_primary = NULL;
    for (int i = 0; i < spec->primary_count; i++) {
        primary = open_font_source(&spec->primary[i], px_size);
        if (primary) {
            used_primary = &spec->primary[i];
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
        if (used_primary->face > 0) {
            snprintf(te->resolved_primary[role], FONT_PATH_MAX, "%s#%d", used_primary->path, used_primary->face);
        } else {
            copy_str(te->resolved_primary[role], FONT_PATH_MAX, used_primary->path);
        }
    }

    for (int i = 0; i < spec->fallback_count && slot->fallback_count < FONT_MAX_FALLBACKS; i++) {
        TTF_Font *fb = open_font_source(&spec->fallbacks[i], px_size);
        if (fb) {
            if (TTF_AddFallbackFont(primary, fb)) {
                slot->fallbacks[slot->fallback_count++] = fb;
                if (te->resolved_fallback[role][0] == '\0') {
                    copy_str(te->resolved_fallback[role], FONT_PATH_MAX, spec->fallbacks[i].path);
                }
            } else {
                TTF_CloseFont(fb);
            }
        }
    }

    /* Tune line spacing for comfortable mixed Latin + Japanese wrapping. */
    int target_skip = (int)lroundf((float)px_size * 1.42f);
    if (target_skip > TTF_GetFontLineSkip(primary)) {
        TTF_SetFontLineSkip(primary, target_skip);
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

    if (!get_font(te, FONT_UI, (int)lroundf(14.0f * te->scale))) {
        snprintf(err, err_cap, "failed to open any UI primary font: %s", SDL_GetError());
        text_destroy(te);
        return false;
    }
    if (!get_font(te, FONT_UI_BOLD, (int)lroundf(14.0f * te->scale))) {
        snprintf(err, err_cap, "failed to open any UI bold font: %s", SDL_GetError());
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
    te->frame_cache_hits = 0;
    te->frame_cache_misses = 0;
    te->frame_cache_evictions = 0;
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
            te->frame_cache_hits++;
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

    te->frame_cache_misses++;

    int idx = free_idx >= 0 ? free_idx : oldest_idx;
    TextCacheEntry *dst = &te->cache[idx];
    if (dst->used) {
        te->frame_cache_evictions++;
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

float text_line_skip(TextEngine *te, FontRole role, float size_dp) {
    int px_size = (int)lroundf(size_dp * te->scale);
    TTF_Font *font = get_font(te, role, px_size);
    if (!font) return size_dp * 1.42f;
    return (float)TTF_GetFontLineSkip(font) / te->scale;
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

int text_hit_test(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, float x_dp, float y_dp) {
    if (!utf8 || utf8[0] == '\0') return 0;
    int len = (int)strlen(utf8);
    TTF_Text *t = get_cached_text(te, role, size_dp, utf8, wrap_dp);
    if (!t) return 0;

    int px = (int)lroundf(x_dp * te->scale);
    int py = (int)lroundf(y_dp * te->scale);
    TTF_SubString sub;
    memset(&sub, 0, sizeof sub);
    if (!TTF_GetTextSubStringForPoint(t, px, py, &sub)) {
        return (x_dp > 0.0f) ? len : 0;
    }

    if (sub.flags & TTF_SUBSTRING_TEXT_END) {
        return len;
    }
    if (sub.length > 0) {
        /* Place caret after cluster if click is in right half of glyph rect (except newline). */
        bool is_nl = (sub.offset >= 0 && sub.offset < len && utf8[sub.offset] == '\n');
        if (!is_nl && px >= sub.rect.x + sub.rect.w / 2) {
            int next_off = sub.offset + sub.length;
            return next_off <= len ? next_off : len;
        }
    }
    if (sub.offset < 0) return 0;
    if (sub.offset > len) return len;
    return sub.offset;
}

SDL_FRect text_caret_rect(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, int byte_offset) {
    float lh = text_line_height(te, role, size_dp);
    if (!utf8 || utf8[0] == '\0') {
        return (SDL_FRect){0.0f, 0.0f, 1.5f, lh};
    }
    int len = (int)strlen(utf8);
    if (byte_offset < 0) byte_offset = 0;
    if (byte_offset > len) byte_offset = len;

    TTF_Text *t = get_cached_text(te, role, size_dp, utf8, wrap_dp);
    if (!t) {
        return (SDL_FRect){0.0f, 0.0f, 1.5f, lh};
    }

    TTF_SubString sub;
    memset(&sub, 0, sizeof sub);
    if (!TTF_GetTextSubString(t, byte_offset, &sub)) {
        return (SDL_FRect){0.0f, 0.0f, 1.5f, lh};
    }

    float inv = 1.0f / te->scale;
    float cx = (float)sub.rect.x * inv;
    float cy = (float)sub.rect.y * inv;
    float ch = (sub.rect.h > 0) ? ((float)sub.rect.h * inv) : lh;

    /* If caret is immediately after a trailing newline at end of text, advance to next line start. */
    if (byte_offset == len && len > 0 && utf8[len - 1] == '\n') {
        TTF_SubString prev;
        memset(&prev, 0, sizeof prev);
        if (TTF_GetTextSubString(t, len - 1, &prev) && sub.rect.y <= prev.rect.y) {
            cx = 0.0f;
            cy = (float)prev.rect.y * inv + text_line_skip(te, role, size_dp);
        }
    }

    return (SDL_FRect){cx, cy, 1.5f, ch};
}

int text_selection_rects(TextEngine *te, FontRole role, float size_dp, const char *utf8, float wrap_dp, int start_byte, int end_byte, SDL_FRect *out_rects, int max_rects) {
    if (!utf8 || !out_rects || max_rects <= 0) return 0;
    int len = (int)strlen(utf8);
    if (start_byte < 0) start_byte = 0;
    if (end_byte > len) end_byte = len;
    if (start_byte >= end_byte) return 0;

    TTF_Text *t = get_cached_text(te, role, size_dp, utf8, wrap_dp);
    if (!t) return 0;

    int sub_count = 0;
    TTF_SubString **subs = TTF_GetTextSubStringsForRange(t, start_byte, end_byte - start_byte, &sub_count);
    if (!subs || sub_count <= 0) {
        SDL_free(subs);
        return 0;
    }

    float inv = 1.0f / te->scale;
    int out_n = 0;
    int cur_line = -1;

    for (int i = 0; i < sub_count; i++) {
        const TTF_SubString *s = subs[i];
        if (!s) continue;
        float rx = (float)s->rect.x * inv;
        float ry = (float)s->rect.y * inv;
        float rw = (float)s->rect.w * inv;
        float rh = (float)s->rect.h * inv;
        if (rw < 4.0f && s->length > 0 && s->offset >= 0 && s->offset < len && utf8[s->offset] == '\n') {
            rw = 6.0f;
        }
        if (rh <= 0.0f) rh = text_line_height(te, role, size_dp);

        if (out_n > 0 && s->line_index == cur_line) {
            SDL_FRect *prev = &out_rects[out_n - 1];
            float x0 = SDL_min(prev->x, rx);
            float y0 = SDL_min(prev->y, ry);
            float x1 = SDL_max(prev->x + prev->w, rx + rw);
            float y1 = SDL_max(prev->y + prev->h, ry + rh);
            prev->x = x0;
            prev->y = y0;
            prev->w = x1 - x0;
            prev->h = y1 - y0;
        } else if (out_n < max_rects) {
            out_rects[out_n++] = (SDL_FRect){rx, ry, rw, rh};
            cur_line = s->line_index;
        }
    }

    SDL_free(subs);
    return out_n;
}

const char *text_resolved_primary(const TextEngine *te, FontRole role) {
    if (role < 0 || role >= FONT_ROLE_COUNT) return "";
    return te->resolved_primary[role];
}

const char *text_resolved_fallback(const TextEngine *te, FontRole role) {
    if (role < 0 || role >= FONT_ROLE_COUNT) return "";
    return te->resolved_fallback[role];
}

int text_cache_used(const TextEngine *te) {
    int n = 0;
    for (int i = 0; i < TEXT_OBJ_CACHE_MAX; i++) {
        if (te->cache[i].used) n++;
    }
    return n;
}

int text_font_slots_used(const TextEngine *te) {
    int n = 0;
    for (int i = 0; i < TEXT_FONT_CACHE_MAX; i++) {
        if (te->fonts[i].used) n++;
    }
    return n;
}
