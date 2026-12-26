#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "app/state.h"
#include "app/views.h"
#include "gfx/canvas.h"
#include "gfx/text.h"
#include "ui/theme.h"
#include "ui/ui.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *capture_path;
    const char *fonts_path;
    AppRoute route;
    int width;
    int height;
    float capture_scale;
    int audit_frames;
    bool dark;
    bool compact_sidebar;
    bool compact_density;
    bool help_overlay;
} CliArgs;

typedef struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    Canvas cv;
    TextEngine te;
    Ui ui;
    AppState state;
    ActionQueue pending_actions;
    AppFrameStats stats;

    SDL_Cursor *cursor_default;
    SDL_Cursor *cursor_pointer;
    SDL_Cursor *cursor_text;
    int active_cursor; /* 0=default, 1=pointer, 2=text */

    /* Per-frame normalized input */
    float mouse_x;
    float mouse_y;
    bool mouse_inside;
    bool mouse_down;
    bool mouse_pressed;
    bool mouse_released;
    int mouse_clicks;
    float wheel_y;

    UiKeyEvent keys[UI_MAX_KEYS];
    int key_count;
    char text_input[UI_TEXT_INPUT_CAP];
    bool ime_editing;
    char ime_text[UI_IME_PREEDIT_CAP];
    int ime_start;
    int ime_length;

    bool text_input_active;
    SDL_Rect last_ime_rect;
    int last_ime_cursor;

    Uint64 last_ns;
    int frames;
} App;

static void parse_cli(int argc, char **argv, CliArgs *out) {
    *out = (CliArgs){
        .capture_path = NULL,
        .fonts_path = "config/fonts.json",
        .route = ROUTE_OVERVIEW,
        .width = 1280,
        .height = 800,
        .capture_scale = 2.0f,
        .audit_frames = 0,
        .dark = true,
        .compact_sidebar = false,
        .compact_density = false,
        .help_overlay = false,
    };
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *val = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (strcmp(arg, "--capture") == 0 && val) {
            out->capture_path = val;
            i++;
        } else if (strcmp(arg, "--fonts") == 0 && val) {
            out->fonts_path = val;
            i++;
        } else if (strcmp(arg, "--route") == 0 && val) {
            AppRoute r;
            if (app_route_from_slug(val, &r)) out->route = r;
            i++;
        } else if (strcmp(arg, "--size") == 0 && val) {
            int w = 0, h = 0;
            if (sscanf(val, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 240) {
                out->width = w;
                out->height = h;
            }
            i++;
        } else if (strcmp(arg, "--scale") == 0 && val) {
            float sc = (float)atof(val);
            if (sc >= 1.0f && sc <= 4.0f) out->capture_scale = sc;
            i++;
        } else if (strcmp(arg, "--light") == 0) {
            out->dark = false;
        } else if (strcmp(arg, "--dark") == 0) {
            out->dark = true;
        } else if (strcmp(arg, "--compact-nav") == 0) {
            out->compact_sidebar = true;
        } else if (strcmp(arg, "--compact-density") == 0) {
            out->compact_density = true;
        } else if (strcmp(arg, "--help-overlay") == 0) {
            out->help_overlay = true;
        } else if (strcmp(arg, "--audit") == 0 && val) {
            int n = atoi(val);
            if (n >= 1 && n <= 1000) out->audit_frames = n;
            i++;
        }
    }
}

static void dispatch_pending(App *a) {
    for (int i = 0; i < a->pending_actions.count; i++) {
        app_state_dispatch(&a->state, &a->pending_actions.items[i]);
    }
    action_queue_clear(&a->pending_actions);
}

static void render_frame(App *a, float logical_w, float logical_h, float scale, float dt) {
    dispatch_pending(a);

    UiInput in = {
        .mouse_x = a->mouse_x,
        .mouse_y = a->mouse_y,
        .mouse_inside = a->mouse_inside,
        .mouse_down = a->mouse_down,
        .mouse_pressed = a->mouse_pressed,
        .mouse_released = a->mouse_released,
        .mouse_clicks = a->mouse_clicks,
        .wheel_y = a->wheel_y,
        .dt = dt,
        .viewport_w = logical_w,
        .viewport_h = logical_h,
        .dpi_scale = scale,
        .key_count = a->key_count,
        .ime_editing = a->ime_editing,
        .ime_start = a->ime_start,
        .ime_length = a->ime_length,
    };
    if (a->key_count > 0) {
        memcpy(in.keys, a->keys, (size_t)a->key_count * sizeof(UiKeyEvent));
    }
    snprintf(in.text_input, sizeof in.text_input, "%s", a->text_input);
    snprintf(in.ime_text, sizeof in.ime_text, "%s", a->ime_text);

    a->stats.viewport_w = logical_w;
    a->stats.viewport_h = logical_h;
    a->stats.dpi_scale = scale;

    UiTheme theme = ui_theme_make(a->state.dark_theme, a->state.compact_density);
    ActionQueue view_actions;
    action_queue_clear(&view_actions);

    ui_begin(&a->ui, &in, &theme, a->state.show_shadows);
    app_view_render(&a->ui, &a->state, &a->stats, &view_actions);
    ui_end(&a->ui);

    a->stats.draw_calls = a->cv.draw_calls;
    a->stats.verts = a->cv.total_verts;

    for (int i = 0; i < view_actions.count; i++) {
        app_state_dispatch(&a->state, &view_actions.items[i]);
    }

    int want_cursor = a->ui.want_text_cursor ? 2 : (a->ui.want_pointer_cursor ? 1 : 0);
    if (want_cursor != a->active_cursor) {
        a->active_cursor = want_cursor;
        SDL_Cursor *c = (want_cursor == 2) ? a->cursor_text
                      : (want_cursor == 1) ? a->cursor_pointer
                                           : a->cursor_default;
        SDL_SetCursor(c);
    }

    /* Sync SDL text input & IME candidate window area */
    if (a->ui.want_text_input && !a->text_input_active) {
        SDL_StartTextInput(a->win);
        a->text_input_active = true;
        a->last_ime_rect = (SDL_Rect){0, 0, 0, 0};
        a->last_ime_cursor = -1;
    } else if (!a->ui.want_text_input && a->text_input_active) {
        SDL_StopTextInput(a->win);
        a->text_input_active = false;
        a->ime_editing = false;
        a->ime_text[0] = '\0';
        a->ime_start = 0;
        a->ime_length = 0;
    }

    if (a->text_input_active) {
        SDL_Rect r = {
            .x = (int)lroundf(a->ui.ime_rect.x),
            .y = (int)lroundf(a->ui.ime_rect.y),
            .w = (int)lroundf(SDL_max(1.0f, a->ui.ime_rect.w)),
            .h = (int)lroundf(SDL_max(1.0f, a->ui.ime_rect.h))
        };
        int cursor_x = (int)lroundf(a->ui.ime_cursor_x);
        if (r.x != a->last_ime_rect.x || r.y != a->last_ime_rect.y ||
            r.w != a->last_ime_rect.w || r.h != a->last_ime_rect.h ||
            cursor_x != a->last_ime_cursor) {
            SDL_SetTextInputArea(a->win, &r, cursor_x);
            a->last_ime_rect = r;
            a->last_ime_cursor = cursor_x;
        }
    }

    /* Reset single-frame edge triggers */
    a->mouse_pressed = false;
    a->mouse_released = false;
    a->mouse_clicks = 0;
    a->wheel_y = 0.0f;
    a->key_count = 0;
    a->text_input[0] = '\0';
}

static bool run_capture(App *a, const CliArgs *cli) {
    int pw = (int)lroundf((float)cli->width * cli->capture_scale);
    int ph = (int)lroundf((float)cli->height * cli->capture_scale);
    SDL_Texture *target = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, pw, ph);
    if (!target) {
        SDL_Log("capture texture failed: %s", SDL_GetError());
        return false;
    }

    SDL_SetRenderTarget(a->ren, target);
    /* Warm-up pass populates frame stats and layout caches, second pass captures steady state. */
    render_frame(a, (float)cli->width, (float)cli->height, cli->capture_scale, 0.0f);
    render_frame(a, (float)cli->width, (float)cli->height, cli->capture_scale, 0.0f);

    SDL_Surface *surf = SDL_RenderReadPixels(a->ren, NULL);
    bool ok = surf != NULL && SDL_SaveBMP(surf, cli->capture_path);
    if (ok) {
        SDL_Log("captured %s (%dx%d px, scale %.1f, route=%s, %d draw calls, %d verts)",
                cli->capture_path, pw, ph, cli->capture_scale,
                app_route_slug(a->state.route), a->stats.draw_calls, a->stats.verts);
    } else {
        SDL_Log("capture failed (%s): %s", cli->capture_path, SDL_GetError());
    }

    SDL_DestroySurface(surf);
    SDL_SetRenderTarget(a->ren, NULL);
    SDL_DestroyTexture(target);
    return ok;
}

static bool run_audit(App *a, const CliArgs *cli) {
    int pw = (int)lroundf((float)cli->width * cli->capture_scale);
    int ph = (int)lroundf((float)cli->height * cli->capture_scale);
    SDL_Texture *target = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, pw, ph);
    if (!target) {
        SDL_Log("audit texture failed: %s", SDL_GetError());
        return false;
    }

    SDL_SetRenderTarget(a->ren, target);
    /* Warm-up frames populate font and text caches */
    for (int i = 0; i < 3; i++) {
        render_frame(a, (float)cli->width, (float)cli->height, cli->capture_scale, 0.016f);
        SDL_FlushRenderer(a->ren);
    }

    double sum_ms = 0.0, min_ms = 1e9, max_ms = 0.0;
    int total_hits = 0, total_misses = 0, total_evictions = 0;
    for (int i = 0; i < cli->audit_frames; i++) {
        Uint64 t0 = SDL_GetTicksNS();
        render_frame(a, (float)cli->width, (float)cli->height, cli->capture_scale, 0.016f);
        SDL_FlushRenderer(a->ren);
        Uint64 t1 = SDL_GetTicksNS();
        double ms = (double)(t1 - t0) / 1e6;
        sum_ms += ms;
        if (ms < min_ms) min_ms = ms;
        if (ms > max_ms) max_ms = ms;
        total_hits += a->te.frame_cache_hits;
        total_misses += a->te.frame_cache_misses;
        total_evictions += a->te.frame_cache_evictions;
    }

    double avg_ms = sum_ms / (double)cli->audit_frames;
    int total_lookups = total_hits + total_misses;
    double hit_rate = (total_lookups > 0) ? (100.0 * (double)total_hits / (double)total_lookups) : 100.0;
    printf("audit renderer=%s route=%-10s size=%dx%d@%.1fx frames=%d avg=%.2fms min=%.2fms max=%.2fms "
           "draws=%d verts=%d nodes=%d text_hit=%.1f%% (slots=%d/%d fonts=%d/%d evict=%d) "
           "str_arena=%zu/%zuB data_arena=%zu/%zuB\n",
           SDL_GetRendererName(a->ren), app_route_slug(a->state.route),
           cli->width, cli->height, cli->capture_scale,
           cli->audit_frames, avg_ms, min_ms, max_ms,
           a->stats.draw_calls, a->stats.verts, a->ui.node_count,
           hit_rate, text_cache_used(&a->te), TEXT_OBJ_CACHE_MAX,
           text_font_slots_used(&a->te), TEXT_FONT_CACHE_MAX, total_evictions,
           arena_bytes_used(&a->ui.str_arena), arena_bytes_allocated(&a->ui.str_arena),
           arena_bytes_used(&a->ui.data_arena), arena_bytes_allocated(&a->ui.data_arena));

    SDL_SetRenderTarget(a->ren, NULL);
    SDL_DestroyTexture(target);
    return true;
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
    SDL_SetAppMetadata("SDL3 GUI Experiment", "0.4.0", "dev.local.sdl3-gui-experiment");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    if (!TTF_Init()) {
        SDL_Log("TTF_Init failed: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    CliArgs cli;
    parse_cli(argc, argv, &cli);

    FontConfig fcfg;
    char err[256] = {0};
    if (!font_config_load(&fcfg, cli.fonts_path, err, sizeof err)) {
        SDL_Log("%s", err);
        return SDL_APP_FAILURE;
    }

    App *a = SDL_calloc(1, sizeof *a);
    if (!a) return SDL_APP_FAILURE;
    *appstate = a;

    app_state_init(&a->state, cli.dark);
    a->state.route = cli.route;
    a->state.compact_sidebar = cli.compact_sidebar;
    a->state.compact_density = cli.compact_density;
    a->state.show_shortcut_help = cli.help_overlay;

    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (cli.capture_path || cli.audit_frames > 0) flags |= SDL_WINDOW_HIDDEN;

    if (!SDL_CreateWindowAndRenderer("SDL3 GUI Experiment", cli.width, cli.height, flags, &a->win, &a->ren)) {
        SDL_Log("SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    SDL_SetRenderVSync(a->ren, 1);
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);

    if (!cv_init(&a->cv, a->ren)) {
        SDL_Log("cv_init failed");
        return SDL_APP_FAILURE;
    }

    float init_scale = (cli.capture_path || cli.audit_frames > 0) ? cli.capture_scale : SDL_GetWindowDisplayScale(a->win);
    if (init_scale <= 0.0f) init_scale = 1.0f;
    if (!text_init(&a->te, a->ren, &fcfg, init_scale, err, sizeof err)) {
        SDL_Log("%s", err);
        return SDL_APP_FAILURE;
    }

    if (!ui_init(&a->ui, &a->cv, &a->te)) {
        SDL_Log("ui_init failed");
        return SDL_APP_FAILURE;
    }

    a->cursor_default = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    a->cursor_pointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    a->cursor_text = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);

    if (cli.audit_frames > 0) {
        return run_audit(a, &cli) ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }
    if (cli.capture_path) {
        return run_capture(a, &cli) ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    a->last_ns = SDL_GetTicksNS();
    return SDL_APP_CONTINUE;
}

static UiKey translate_key(SDL_Keycode k) {
    switch (k) {
    case SDLK_LEFT:      return UI_KEY_LEFT;
    case SDLK_RIGHT:     return UI_KEY_RIGHT;
    case SDLK_UP:        return UI_KEY_UP;
    case SDLK_DOWN:      return UI_KEY_DOWN;
    case SDLK_HOME:      return UI_KEY_HOME;
    case SDLK_END:       return UI_KEY_END;
    case SDLK_BACKSPACE: return UI_KEY_BACKSPACE;
    case SDLK_DELETE:    return UI_KEY_DELETE;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:  return UI_KEY_ENTER;
    case SDLK_ESCAPE:    return UI_KEY_ESCAPE;
    case SDLK_TAB:       return UI_KEY_TAB;
    case SDLK_A:         return UI_KEY_A;
    case SDLK_C:         return UI_KEY_C;
    case SDLK_V:         return UI_KEY_V;
    case SDLK_X:         return UI_KEY_X;
    default:             return UI_KEY_NONE;
    }
}

static uint32_t translate_mods(SDL_Keymod mod) {
    uint32_t m = 0;
    if (mod & SDL_KMOD_SHIFT) m |= UI_MOD_SHIFT;
    if (mod & SDL_KMOD_CTRL)  m |= UI_MOD_CTRL;
    if (mod & SDL_KMOD_ALT)   m |= UI_MOD_ALT;
    if (mod & SDL_KMOD_GUI)   m |= UI_MOD_GUI;
    if (mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) m |= UI_MOD_PRIMARY;
    return m;
}

static bool handle_shortcut(App *a, SDL_Keycode k, SDL_Keymod mod, bool allow_unmodified) {
    bool primary_mod = (mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
    bool no_mod = allow_unmodified && ((mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT)) == 0);

    if (primary_mod || no_mod) {
        if (k >= SDLK_1 && k < SDLK_1 + ROUTE_COUNT) {
            action_queue_push(&a->pending_actions, ACT_SET_ROUTE, (int)(k - SDLK_1));
            return true;
        }
        if (k == SDLK_T) {
            action_queue_push(&a->pending_actions, ACT_TOGGLE_THEME, 0);
            return true;
        }
        if (k == SDLK_B) {
            action_queue_push(&a->pending_actions, ACT_TOGGLE_SIDEBAR, 0);
            return true;
        }
    }
    if (k == SDLK_F1 ||
        (allow_unmodified && (k == SDLK_QUESTION || (k == SDLK_SLASH && (mod & SDL_KMOD_SHIFT) != 0)))) {
        action_queue_push(&a->pending_actions, ACT_TOGGLE_SHORTCUT_HELP, 0);
        return true;
    }
    return false;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *e) {
    App *a = appstate;
    switch (e->type) {
    case SDL_EVENT_QUIT:
        return SDL_APP_SUCCESS;

    case SDL_EVENT_KEY_DOWN: {
        SDL_Keycode k = e->key.key;
        SDL_Keymod mod = e->key.mod;
        bool has_focus = ui_has_focus(&a->ui);

        if (k == SDLK_ESCAPE && a->state.show_shortcut_help) {
            if (!e->key.repeat) {
                action_queue_push(&a->pending_actions, ACT_CLOSE_SHORTCUT_HELP, 0);
            }
            break;
        }

        if (!has_focus) {
            if (k == SDLK_ESCAPE) {
                return SDL_APP_SUCCESS;
            }
            if (!e->key.repeat) {
                handle_shortcut(a, k, mod, true);
            }
            break;
        }

        /* When text input is focused, keep Cmd/Ctrl shortcuts active, disable unmodified 1..5/T/B. */
        if (!e->key.repeat && !a->ime_editing && handle_shortcut(a, k, mod, false)) {
            break;
        }

        /* While IME is actively composing, let the OS IME consume navigation/editing keys. */
        if (!a->ime_editing) {
            UiKey uk = translate_key(k);
            if (uk != UI_KEY_NONE && a->key_count < UI_MAX_KEYS) {
                a->keys[a->key_count++] = (UiKeyEvent){
                    .key = uk,
                    .mods = translate_mods(mod)
                };
            }
        }
        break;
    }

    case SDL_EVENT_TEXT_INPUT: {
        if (e->text.text && e->text.text[0] != '\0') {
            size_t cur = strlen(a->text_input);
            size_t add = strlen(e->text.text);
            if (cur + add < sizeof a->text_input) {
                memcpy(a->text_input + cur, e->text.text, add + 1);
            }
        }
        a->ime_editing = false;
        a->ime_text[0] = '\0';
        a->ime_start = 0;
        a->ime_length = 0;
        break;
    }

    case SDL_EVENT_TEXT_EDITING: {
        const char *t = e->edit.text ? e->edit.text : "";
        snprintf(a->ime_text, sizeof a->ime_text, "%s", t);
        a->ime_editing = (a->ime_text[0] != '\0');
        a->ime_start = e->edit.start;
        a->ime_length = e->edit.length;
        break;
    }

    case SDL_EVENT_MOUSE_MOTION:
        a->mouse_x = e->motion.x;
        a->mouse_y = e->motion.y;
        a->mouse_inside = true;
        break;

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (e->button.button == SDL_BUTTON_LEFT) {
            a->mouse_x = e->button.x;
            a->mouse_y = e->button.y;
            a->mouse_inside = true;
            a->mouse_down = true;
            a->mouse_pressed = true;
            a->mouse_clicks = (int)e->button.clicks;
        }
        break;

    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.button == SDL_BUTTON_LEFT) {
            a->mouse_x = e->button.x;
            a->mouse_y = e->button.y;
            a->mouse_down = false;
            a->mouse_released = true;
        }
        break;

    case SDL_EVENT_MOUSE_WHEEL:
        a->wheel_y -= e->wheel.y;
        break;

    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        a->mouse_inside = false;
        a->mouse_down = false;
        break;

    default:
        break;
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
    App *a = appstate;
    Uint64 now = SDL_GetTicksNS();
    float dt = SDL_min((float)(now - a->last_ns) / 1e9f, 0.1f);
    a->last_ns = now;
    if (a->frames++ == 2) SDL_RaiseWindow(a->win);

    int ww = 1, wh = 1, ow = 1, oh = 1;
    SDL_GetWindowSize(a->win, &ww, &wh);
    SDL_GetRenderOutputSize(a->ren, &ow, &oh);
    float scale = (ww > 0) ? ((float)ow / (float)ww) : 1.0f;

    render_frame(a, (float)ww, (float)wh, scale, dt);
    SDL_RenderPresent(a->ren);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    (void)result;
    App *a = appstate;
    if (a) {
        ui_free(&a->ui);
        text_destroy(&a->te);
        cv_free(&a->cv);
        SDL_DestroyCursor(a->cursor_default);
        SDL_DestroyCursor(a->cursor_pointer);
        SDL_DestroyCursor(a->cursor_text);
        SDL_free(a);
    }
    TTF_Quit();
}
