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
    bool dark;
    bool compact_sidebar;
    bool compact_density;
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
    bool using_pointer;

    /* Per-frame normalized input */
    float mouse_x;
    float mouse_y;
    bool mouse_inside;
    bool mouse_down;
    bool mouse_pressed;
    bool mouse_released;
    float wheel_y;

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
        .dark = true,
        .compact_sidebar = false,
        .compact_density = false,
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
        .wheel_y = a->wheel_y,
        .dt = dt,
        .viewport_w = logical_w,
        .viewport_h = logical_h,
        .dpi_scale = scale,
    };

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

    if (a->ui.want_pointer_cursor != a->using_pointer) {
        a->using_pointer = a->ui.want_pointer_cursor;
        SDL_SetCursor(a->using_pointer ? a->cursor_pointer : a->cursor_default);
    }

    /* Reset single-frame edge triggers */
    a->mouse_pressed = false;
    a->mouse_released = false;
    a->wheel_y = 0.0f;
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

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
    SDL_SetAppMetadata("SDL3 GUI Experiment", "0.2.0", "dev.local.sdl3-gui-experiment");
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

    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (cli.capture_path) flags |= SDL_WINDOW_HIDDEN;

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

    float init_scale = cli.capture_path ? cli.capture_scale : SDL_GetWindowDisplayScale(a->win);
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

    if (cli.capture_path) {
        return run_capture(a, &cli) ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    a->last_ns = SDL_GetTicksNS();
    return SDL_APP_CONTINUE;
}

static bool handle_shortcut(App *a, SDL_Keycode k, SDL_Keymod mod) {
    bool primary_mod = (mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
    bool no_mod = (mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT)) == 0;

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
    return false;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *e) {
    App *a = appstate;
    switch (e->type) {
    case SDL_EVENT_QUIT:
        return SDL_APP_SUCCESS;

    case SDL_EVENT_KEY_DOWN: {
        SDL_Keycode k = e->key.key;
        if (k == SDLK_ESCAPE) return SDL_APP_SUCCESS;
        if (!e->key.repeat) {
            handle_shortcut(a, k, e->key.mod);
        }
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
        SDL_free(a);
    }
    TTF_Quit();
}
