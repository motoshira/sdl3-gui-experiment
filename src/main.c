#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "gfx/canvas.h"
#include "gfx/text.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *capture_path;
    const char *fonts_path;
    int width;
    int height;
    float capture_scale;
    bool dark;
} CliArgs;

typedef struct {
    Color bg;
    Color sidebar_bg;
    Color surface;
    Color surface_alt;
    Color border;
    Color shadow;
    Color text;
    Color text_muted;
    Color accent;
    Color accent_soft;
    Color success;
    Color warning;
} Theme;

typedef struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    Canvas cv;
    TextEngine te;
    bool dark;
    int active_nav;
    int frames;
    int last_draw_calls;
    int last_verts;
} App;

static Theme make_theme(bool dark) {
    if (dark) {
        return (Theme){
            .bg = color_hex(0x0F1117, 1.0f),
            .sidebar_bg = color_hex(0x141720, 1.0f),
            .surface = color_hex(0x1A1E29, 1.0f),
            .surface_alt = color_hex(0x222736, 1.0f),
            .border = color_hex(0x2C3347, 1.0f),
            .shadow = color_hex(0x000000, 0.35f),
            .text = color_hex(0xE8ECF4, 1.0f),
            .text_muted = color_hex(0x8D97AD, 1.0f),
            .accent = color_hex(0x4F8CFF, 1.0f),
            .accent_soft = color_hex(0x4F8CFF, 0.16f),
            .success = color_hex(0x2EC27E, 1.0f),
            .warning = color_hex(0xF5A623, 1.0f),
        };
    }
    return (Theme){
        .bg = color_hex(0xF5F7FA, 1.0f),
        .sidebar_bg = color_hex(0xECEFF5, 1.0f),
        .surface = color_hex(0xFFFFFF, 1.0f),
        .surface_alt = color_hex(0xF0F3F8, 1.0f),
        .border = color_hex(0xD8DFE9, 1.0f),
        .shadow = color_hex(0x0F172A, 0.10f),
        .text = color_hex(0x141924, 1.0f),
        .text_muted = color_hex(0x5E6A80, 1.0f),
        .accent = color_hex(0x2563EB, 1.0f),
        .accent_soft = color_hex(0x2563EB, 0.12f),
        .success = color_hex(0x16A34A, 1.0f),
        .warning = color_hex(0xD97706, 1.0f),
    };
}

static void parse_cli(int argc, char **argv, CliArgs *out) {
    *out = (CliArgs){
        .capture_path = NULL,
        .fonts_path = "config/fonts.json",
        .width = 1280,
        .height = 800,
        .capture_scale = 2.0f,
        .dark = true,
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
        }
    }
}

static void draw_badge(Canvas *cv, TextEngine *te, float x, float y, const char *label, Color bg, Color fg) {
    float tw = 0.0f, th = 0.0f;
    text_measure(te, FONT_MONO, 11.0f, label, 0.0f, &tw, &th);
    float pw = tw + 16.0f;
    float ph = 22.0f;
    cv_rrect(cv, x, y, pw, ph, 11.0f, bg);
    text_draw(te, cv, FONT_MONO, 11.0f, x + 8.0f, y + (ph - th) * 0.5f, 0.0f, fg, label);
}

static void draw_card_shell(Canvas *cv, const Theme *th, float x, float y, float w, float h) {
    cv_shadow_rrect(cv, x, y, w, h, 10.0f, 7.0f, th->shadow);
    cv_rrect(cv, x, y, w, h, 10.0f, th->surface);
    cv_rrect_stroke(cv, x, y, w, h, 10.0f, 1.0f, th->border);
}

static void draw_demo_frame(App *a, float logical_w, float logical_h, float scale) {
    Theme th = make_theme(a->dark);
    text_set_scale(&a->te, scale);
    text_begin_frame(&a->te);

    cv_begin(&a->cv, scale);
    cv_clear(&a->cv, th.bg);

    /* Global navigation sidebar preview */
    const float nav_w = 224.0f;
    cv_rect(&a->cv, 0.0f, 0.0f, nav_w, logical_h, th.sidebar_bg);
    cv_rect(&a->cv, nav_w - 1.0f, 0.0f, 1.0f, logical_h, th.border);

    cv_rrect(&a->cv, 20.0f, 20.0f, 28.0f, 28.0f, 7.0f, th.accent);
    text_draw(&a->te, &a->cv, FONT_MONO, 13.0f, 27.0f, 26.0f, 0.0f, color_hex(0xFFFFFF, 1.0f), "S3");
    text_draw(&a->te, &a->cv, FONT_UI, 15.0f, 58.0f, 21.0f, 0.0f, th.text, "SDL3 GUI Lab");
    text_draw(&a->te, &a->cv, FONT_MONO, 11.0f, 58.0f, 39.0f, 0.0f, th.text_muted, "M0 Scaffold");

    static const char *const NAV_ITEMS[5] = {
        "Overview & Cards",
        "Typography & IME",
        "Data Table",
        "Vector Charts",
        "Workbench"
    };
    static const char *const NAV_KEYS[5] = {"1", "2", "3", "4", "5"};

    float ny = 84.0f;
    text_draw(&a->te, &a->cv, FONT_MONO, 10.5f, 20.0f, ny, 0.0f, th.text_muted, "WORKSPACE");
    ny += 22.0f;
    for (int i = 0; i < 5; i++) {
        bool active = (i == a->active_nav);
        float rx = 12.0f, rw = nav_w - 24.0f, rh = 36.0f;
        if (active) {
            cv_rrect(&a->cv, rx, ny, rw, rh, 7.0f, th.accent_soft);
            cv_rrect(&a->cv, rx, ny + 7.0f, 3.0f, rh - 14.0f, 1.5f, th.accent);
        }
        Color label_c = active ? th.accent : th.text_muted;
        text_draw(&a->te, &a->cv, FONT_UI, 13.5f, rx + 14.0f, ny + 9.0f, 0.0f, label_c, NAV_ITEMS[i]);

        /* Shortcut hint pill */
        cv_rrect(&a->cv, rx + rw - 28.0f, ny + 8.0f, 20.0f, 20.0f, 4.0f, th.surface_alt);
        cv_rrect_stroke(&a->cv, rx + rw - 28.0f, ny + 8.0f, 20.0f, 20.0f, 4.0f, 1.0f, th.border);
        text_draw(&a->te, &a->cv, FONT_MONO, 10.5f, rx + rw - 21.5f, ny + 11.0f, 0.0f, th.text_muted, NAV_KEYS[i]);
        ny += rh + 4.0f;
    }

    /* Sidebar footer shortcut legend */
    cv_rect(&a->cv, 16.0f, logical_h - 68.0f, nav_w - 32.0f, 1.0f, th.border);
    text_draw(&a->te, &a->cv, FONT_MONO, 11.0f, 20.0f, logical_h - 52.0f, 0.0f, th.text_muted, "[T] Toggle Theme");
    text_draw(&a->te, &a->cv, FONT_MONO, 11.0f, 20.0f, logical_h - 32.0f, 0.0f, th.text_muted, "[1-5] Select  [Esc] Quit");

    /* Top header bar */
    const float header_h = 56.0f;
    float main_x = nav_w;
    float main_w = logical_w - nav_w;
    cv_rect(&a->cv, main_x, 0.0f, main_w, header_h, th.surface);
    cv_rect(&a->cv, main_x, header_h - 1.0f, main_w, 1.0f, th.border);

    text_draw(&a->te, &a->cv, FONT_UI, 16.0f, main_x + 28.0f, 18.0f, 0.0f, th.text, NAV_ITEMS[a->active_nav]);
    draw_badge(&a->cv, &a->te, main_x + 190.0f, 17.0f, "SDL3 + SDL3_ttf", th.accent_soft, th.accent);

    char metrics[96];
    snprintf(metrics, sizeof metrics, "%.0fx%.0f @%.1fx  |  %s",
             logical_w, logical_h, scale, a->dark ? "Dark" : "Light");
    float mw = 0.0f;
    text_measure(&a->te, FONT_MONO, 12.0f, metrics, 0.0f, &mw, NULL);
    text_draw(&a->te, &a->cv, FONT_MONO, 12.0f, logical_w - mw - 24.0f, 20.0f, 0.0f, th.text_muted, metrics);

    /* Main content area */
    const float pad = 28.0f;
    const float gap = 20.0f;
    float content_x = main_x + pad;
    float content_y = header_h + pad;
    float content_w = SDL_max(320.0f, main_w - pad * 2.0f);

    /* KPI Row (3 compact cards) */
    float kpi_h = 96.0f;
    float kpi_w = (content_w - gap * 2.0f) / 3.0f;
    static const char *const KPI_TITLES[3] = {
        "Render Backend / 描画基盤",
        "Font Fallback / 日本語対応",
        "Vector AA / ベクター品質"
    };
    static const char *const KPI_VALUES[3] = {
        "SDL_Renderer",
        "TTF_TextEngine",
        "Geometry + Feather"
    };
    const Color kpi_dots[3] = {th.accent, th.success, th.warning};

    for (int i = 0; i < 3; i++) {
        float kx = content_x + (kpi_w + gap) * (float)i;
        draw_card_shell(&a->cv, &th, kx, content_y, kpi_w, kpi_h);
        cv_disc(&a->cv, kx + 22.0f, content_y + 24.0f, 4.5f, kpi_dots[i]);
        text_draw(&a->te, &a->cv, FONT_UI, 12.5f, kx + 34.0f, content_y + 16.0f, kpi_w - 48.0f, th.text_muted, KPI_TITLES[i]);
        text_draw(&a->te, &a->cv, FONT_MONO, 18.0f, kx + 18.0f, content_y + 48.0f, kpi_w - 36.0f, th.text, KPI_VALUES[i]);
    }

    /* Two main verification cards */
    float row2_y = content_y + kpi_h + gap;
    float row2_h = SDL_max(300.0f, logical_h - row2_y - pad);
    float left_w = (content_w - gap) * 0.52f;
    float right_w = content_w - gap - left_w;

    /* Left Card: Typography & JSON Font Fallback Verification */
    draw_card_shell(&a->cv, &th, content_x, row2_y, left_w, row2_h);
    cv_clip_push(&a->cv, content_x + 1.0f, row2_y + 1.0f, left_w - 2.0f, row2_h - 2.0f);

    float tx = content_x + 22.0f;
    float ty = row2_y + 20.0f;
    float tw_max = left_w - 44.0f;
    text_draw(&a->te, &a->cv, FONT_UI, 15.0f, tx, ty, tw_max, th.text, "Typography & Latin/Japanese Fallback");
    ty += 24.0f;
    text_draw(&a->te, &a->cv, FONT_UI, 12.5f, tx, ty, tw_max, th.text_muted,
              "Loaded via JSON config and composed with TTF_AddFallbackFont.");
    ty += 28.0f;

    cv_rect(&a->cv, tx, ty, tw_max, 1.0f, th.border);
    ty += 16.0f;

    text_draw(&a->te, &a->cv, FONT_UI, 22.0f, tx, ty, tw_max, th.text,
              "Modern Tool GUI — モダンなツール UI 検証");
    ty += 38.0f;

    const char *para =
        "Mixed Latin and Japanese text wrapping test: SDL3_ttf 3.2 renders crisp HiDPI glyphs "
        "using HarfBuzz shaping and fallback fonts. 欧文と日本語が混在する実用的な説明文でも、"
        "折り返しと字間が自然に揃うことを確認します。";
    float para_h = 0.0f;
    text_measure(&a->te, FONT_UI, 13.5f, para, tw_max, NULL, &para_h);
    text_draw(&a->te, &a->cv, FONT_UI, 13.5f, tx, ty, tw_max, th.text, para);
    ty += para_h + 18.0f;

    /* Monospace readout block */
    float code_h = 84.0f;
    cv_rrect(&a->cv, tx, ty, tw_max, code_h, 6.0f, th.surface_alt);
    cv_rrect_stroke(&a->cv, tx, ty, tw_max, code_h, 6.0f, 1.0f, th.border);

    text_draw(&a->te, &a->cv, FONT_MONO, 12.0f, tx + 12.0f, ty + 12.0f, tw_max - 24.0f, th.accent,
              "0123456789  Cmd+K  Ctrl+Shift+P  [日本語等幅混在]");

    char ui_info[320];
    snprintf(ui_info, sizeof ui_info, "UI  : %s", text_resolved_primary(&a->te, FONT_UI));
    text_draw(&a->te, &a->cv, FONT_MONO, 11.0f, tx + 12.0f, ty + 36.0f, tw_max - 24.0f, th.text_muted, ui_info);

    char fb_info[320];
    snprintf(fb_info, sizeof fb_info, "JP  : %s", text_resolved_fallback(&a->te, FONT_UI));
    text_draw(&a->te, &a->cv, FONT_MONO, 11.0f, tx + 12.0f, ty + 56.0f, tw_max - 24.0f, th.text_muted, fb_info);

    cv_clip_pop(&a->cv);

    /* Right Card: Vector Chart Preview */
    float rx = content_x + left_w + gap;
    draw_card_shell(&a->cv, &th, rx, row2_y, right_w, row2_h);
    cv_clip_push(&a->cv, rx + 1.0f, row2_y + 1.0f, right_w - 2.0f, row2_h - 2.0f);

    float cx = rx + 22.0f;
    float cy = row2_y + 20.0f;
    text_draw(&a->te, &a->cv, FONT_UI, 15.0f, cx, cy, right_w - 44.0f, th.text, "Vector Chart Preview / ベクター描画");
    text_draw(&a->te, &a->cv, FONT_UI, 12.5f, cx, cy + 24.0f, right_w - 44.0f, th.text_muted,
              "Anti-aliased polyline, gradient area fill, and grid ticks on Canvas.");

    float plot_x = cx + 36.0f;
    float plot_y = cy + 68.0f;
    float plot_w = SDL_max(120.0f, right_w - 84.0f);
    float plot_h = SDL_max(120.0f, row2_h - 140.0f);

    /* Horizontal grid lines + Y-axis labels */
    for (int g = 0; g <= 4; g++) {
        float fy = plot_y + plot_h * ((float)g / 4.0f);
        cv_rect(&a->cv, plot_x, fy, plot_w, 1.0f, color_alpha(th.border, 0.7f));
        char tick[16];
        snprintf(tick, sizeof tick, "%3d", 100 - g * 25);
        text_draw(&a->te, &a->cv, FONT_MONO, 10.5f, cx, fy - 7.0f, 0.0f, th.text_muted, tick);
    }

    static const float SERIES_A[10] = {28, 42, 37, 58, 64, 53, 76, 82, 74, 91};
    static const float SERIES_B[10] = {18, 25, 31, 29, 44, 41, 49, 55, 62, 58};
    SDL_FPoint pts_a[10], pts_b[10];
    for (int i = 0; i < 10; i++) {
        float px = plot_x + plot_w * ((float)i / 9.0f);
        pts_a[i] = (SDL_FPoint){px, plot_y + plot_h * (1.0f - SERIES_A[i] / 100.0f)};
        pts_b[i] = (SDL_FPoint){px, plot_y + plot_h * (1.0f - SERIES_B[i] / 100.0f)};
    }

    cv_area(&a->cv, pts_a, 10, plot_y + plot_h, color_alpha(th.accent, 0.24f), color_alpha(th.accent, 0.01f));
    cv_polyline(&a->cv, pts_b, 10, 2.0f, th.success);
    cv_polyline(&a->cv, pts_a, 10, 2.5f, th.accent);

    for (int i = 0; i < 10; i++) {
        cv_disc(&a->cv, pts_a[i].x, pts_a[i].y, 4.5f, th.surface);
        cv_ring(&a->cv, pts_a[i].x, pts_a[i].y, 4.0f, 2.0f, th.accent);
        if (i % 3 == 0 || i == 9) {
            char xl[16];
            snprintf(xl, sizeof xl, "T+%d", i);
            text_draw(&a->te, &a->cv, FONT_MONO, 10.5f, pts_a[i].x - 10.0f, plot_y + plot_h + 10.0f, 0.0f, th.text_muted, xl);
        }
    }

    /* Legend */
    float ly = plot_y + plot_h + 34.0f;
    cv_disc(&a->cv, plot_x + 5.0f, ly + 7.0f, 4.0f, th.accent);
    text_draw(&a->te, &a->cv, FONT_UI, 12.0f, plot_x + 16.0f, ly, 0.0f, th.text_muted, "Throughput (FPS)");
    cv_disc(&a->cv, plot_x + 150.0f, ly + 7.0f, 4.0f, th.success);
    text_draw(&a->te, &a->cv, FONT_UI, 12.0f, plot_x + 161.0f, ly, 0.0f, th.text_muted, "Baseline");

    cv_clip_pop(&a->cv);
    cv_flush(&a->cv);

    a->last_draw_calls = a->cv.draw_calls;
    a->last_verts = a->cv.total_verts;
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
    draw_demo_frame(a, (float)cli->width, (float)cli->height, cli->capture_scale);

    SDL_Surface *surf = SDL_RenderReadPixels(a->ren, NULL);
    bool ok = surf != NULL && SDL_SaveBMP(surf, cli->capture_path);
    if (ok) {
        SDL_Log("captured %s (%dx%d px, scale %.1f, %d draw calls, %d verts)",
                cli->capture_path, pw, ph, cli->capture_scale, a->last_draw_calls, a->last_verts);
    } else {
        SDL_Log("capture failed (%s): %s", cli->capture_path, SDL_GetError());
    }

    SDL_DestroySurface(surf);
    SDL_SetRenderTarget(a->ren, NULL);
    SDL_DestroyTexture(target);
    return ok;
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
    SDL_SetAppMetadata("SDL3 GUI Experiment", "0.1.0", "dev.local.sdl3-gui-experiment");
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
    a->dark = cli.dark;
    *appstate = a;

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

    if (cli.capture_path) {
        return run_capture(a, &cli) ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *e) {
    App *a = appstate;
    switch (e->type) {
    case SDL_EVENT_QUIT:
        return SDL_APP_SUCCESS;
    case SDL_EVENT_KEY_DOWN: {
        SDL_Keycode k = e->key.key;
        if (k == SDLK_ESCAPE) return SDL_APP_SUCCESS;
        if (k == SDLK_T) a->dark = !a->dark;
        else if (k >= SDLK_1 && k <= SDLK_5) a->active_nav = (int)(k - SDLK_1);
        break;
    }
    default:
        break;
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
    App *a = appstate;
    if (a->frames++ == 2) SDL_RaiseWindow(a->win);

    int ww = 1, wh = 1, ow = 1, oh = 1;
    SDL_GetWindowSize(a->win, &ww, &wh);
    SDL_GetRenderOutputSize(a->ren, &ow, &oh);
    float scale = (ww > 0) ? ((float)ow / (float)ww) : 1.0f;

    draw_demo_frame(a, (float)ww, (float)wh, scale);
    SDL_RenderPresent(a->ren);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    (void)result;
    App *a = appstate;
    if (a) {
        text_destroy(&a->te);
        cv_free(&a->cv);
        SDL_free(a);
    }
    TTF_Quit();
}
