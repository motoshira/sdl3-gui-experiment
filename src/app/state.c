#include "app/state.h"

#include <stdio.h>
#include <string.h>

static const ProjectCard DEFAULT_CARDS[APP_CARD_COUNT] = {
    {
        .id = "card_layout",
        .title = "Flex Layout Engine / レイアウト基盤",
        .summary = "4-pass width/height resolution with wrapping text, equal-width rows, and nested scroll regions.",
        .tag = "M1",
        .status = CARD_STATUS_ACTIVE,
        .progress = 85,
        .pinned = true
    },
    {
        .id = "card_fonts",
        .title = "JSON Font Fallback / 欧文・日本語フォント",
        .summary = "Loads primary Latin and fallback Japanese faces via TTF_AddFallbackFont without OS-hardcoded paths.",
        .tag = "M0",
        .status = CARD_STATUS_READY,
        .progress = 100,
        .pinned = true
    },
    {
        .id = "card_ime",
        .title = "Japanese IME Composition / 日本語入力検証",
        .summary = "Preedit underline rendering, caret hit-testing via TTF_GetTextSubStringForPoint, and candidate rect sync.",
        .tag = "M2",
        .status = CARD_STATUS_WARNING,
        .progress = 20,
        .pinned = false
    },
    {
        .id = "card_table",
        .title = "Virtual Data Table / テーブルコンポーネント",
        .summary = "Sticky column header, right-aligned numeric columns, click-to-sort, and smooth wheel scrolling.",
        .tag = "M3",
        .status = CARD_STATUS_ACTIVE,
        .progress = 35,
        .pinned = false
    },
    {
        .id = "card_charts",
        .title = "Vector Chart Canvas / ベクターチャート",
        .summary = "Anti-aliased polylines, area fills, grid ticks, and hover tooltips rendered via SDL_RenderGeometry.",
        .tag = "M3",
        .status = CARD_STATUS_ACTIVE,
        .progress = 45,
        .pinned = false
    },
    {
        .id = "card_gpu",
        .title = "SDL_GPU Shader Backend / カスタムシェーダ",
        .summary = "Future exploration: analytic SDF rounded rectangles, soft drop shadows, and backdrop blur.",
        .tag = "TODO",
        .status = CARD_STATUS_WARNING,
        .progress = 5,
        .pinned = false
    }
};

void action_queue_clear(ActionQueue *q) {
    q->count = 0;
}

void action_queue_push(ActionQueue *q, AppActionKind kind, int param) {
    if (q->count < APP_MAX_ACTIONS) {
        q->items[q->count++] = (AppAction){.kind = kind, .param = param};
    }
}

static void set_log(AppState *st, const char *msg) {
    snprintf(st->last_event, sizeof st->last_event, "%s", msg);
}

void app_state_init(AppState *st, bool dark_theme) {
    memset(st, 0, sizeof *st);
    st->route = ROUTE_OVERVIEW;
    st->dark_theme = dark_theme;
    st->compact_sidebar = false;
    st->compact_density = false;
    st->show_shadows = true;
    st->auto_sync = true;
    st->filter = FILTER_ALL;
    memcpy(st->cards, DEFAULT_CARDS, sizeof st->cards);
    set_log(st, "Ready — Use 1-5 to switch views, T for theme, B for sidebar");
}

void app_state_dispatch(AppState *st, const AppAction *act) {
    if (!st || !act) return;
    st->action_count++;

    switch (act->kind) {
    case ACT_SET_ROUTE:
        if (act->param >= 0 && act->param < ROUTE_COUNT) {
            st->route = (AppRoute)act->param;
            char buf[128];
            snprintf(buf, sizeof buf, "Switched route -> %s", app_route_title(st->route));
            set_log(st, buf);
        }
        break;

    case ACT_TOGGLE_THEME:
        st->dark_theme = !st->dark_theme;
        set_log(st, st->dark_theme ? "Theme switched to Dark" : "Theme switched to Light");
        break;

    case ACT_TOGGLE_SIDEBAR:
        st->compact_sidebar = !st->compact_sidebar;
        set_log(st, st->compact_sidebar ? "Sidebar collapsed (Compact)" : "Sidebar expanded");
        break;

    case ACT_TOGGLE_DENSITY:
        st->compact_density = !st->compact_density;
        set_log(st, st->compact_density ? "Density: Compact" : "Density: Comfortable");
        break;

    case ACT_TOGGLE_SHADOWS:
        st->show_shadows = !st->show_shadows;
        set_log(st, st->show_shadows ? "Card shadows enabled" : "Card shadows disabled");
        break;

    case ACT_TOGGLE_AUTOSYNC:
        st->auto_sync = !st->auto_sync;
        set_log(st, st->auto_sync ? "Auto-sync enabled" : "Auto-sync paused");
        break;

    case ACT_SET_FILTER:
        if (act->param >= FILTER_ALL && act->param <= FILTER_WARNING) {
            st->filter = (OverviewFilter)act->param;
            static const char *const FNAMES[3] = {"All", "Active", "Needs Attention"};
            char buf[128];
            snprintf(buf, sizeof buf, "Filter -> %s", FNAMES[st->filter]);
            set_log(st, buf);
        }
        break;

    case ACT_TOGGLE_CARD_PIN:
        if (act->param >= 0 && act->param < APP_CARD_COUNT) {
            ProjectCard *c = &st->cards[act->param];
            c->pinned = !c->pinned;
            char buf[128];
            snprintf(buf, sizeof buf, "%s: %s", c->pinned ? "Pinned" : "Unpinned", c->tag);
            set_log(st, buf);
        }
        break;

    case ACT_ADVANCE_CARD_PROGRESS:
        if (act->param >= 0 && act->param < APP_CARD_COUNT) {
            ProjectCard *c = &st->cards[act->param];
            c->progress += 15;
            if (c->progress > 100) c->progress = 100;
            if (c->progress == 100) c->status = CARD_STATUS_READY;
            else if (c->progress >= 30) c->status = CARD_STATUS_ACTIVE;
            char buf[128];
            snprintf(buf, sizeof buf, "Updated %s progress -> %d%%", c->tag, c->progress);
            set_log(st, buf);
        }
        break;

    case ACT_RESET_OVERVIEW:
        st->filter = FILTER_ALL;
        memcpy(st->cards, DEFAULT_CARDS, sizeof st->cards);
        set_log(st, "Reset overview cards to default state");
        break;

    case ACT_NONE:
    default:
        break;
    }
}

const char *app_route_title(AppRoute r) {
    static const char *const TITLES[ROUTE_COUNT] = {
        "Overview & Cards",
        "Typography & IME",
        "Data Table",
        "Vector Charts",
        "Workbench"
    };
    return (r >= 0 && r < ROUTE_COUNT) ? TITLES[r] : "";
}

const char *app_route_short(AppRoute r) {
    static const char *const SHORTS[ROUTE_COUNT] = {"OV", "TY", "TB", "CH", "WB"};
    return (r >= 0 && r < ROUTE_COUNT) ? SHORTS[r] : "";
}

const char *app_route_slug(AppRoute r) {
    static const char *const SLUGS[ROUTE_COUNT] = {
        "overview", "typography", "table", "charts", "workbench"
    };
    return (r >= 0 && r < ROUTE_COUNT) ? SLUGS[r] : "overview";
}

bool app_route_from_slug(const char *slug, AppRoute *out) {
    if (!slug || !out) return false;
    for (int i = 0; i < ROUTE_COUNT; i++) {
        if (strcmp(slug, app_route_slug((AppRoute)i)) == 0) {
            *out = (AppRoute)i;
            return true;
        }
    }
    return false;
}
