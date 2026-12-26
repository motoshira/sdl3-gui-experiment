#include "app/state.h"

#include <stdio.h>
#include <string.h>

static const ProjectCard DEFAULT_CARDS[APP_CARD_COUNT] = {
    {
        .id = "card_layout",
        .title = "Flex Layout Engine",
        .summary = "4-pass width/height resolution with wrapping text, equal-width rows, and nested scroll regions.",
        .tag = "M1",
        .status = CARD_STATUS_ACTIVE,
        .progress = 85,
        .pinned = true
    },
    {
        .id = "card_fonts",
        .title = "JSON Font Fallback",
        .summary = "Loads primary Latin and fallback Japanese faces via TTF_AddFallbackFont without OS-hardcoded paths.",
        .tag = "M0",
        .status = CARD_STATUS_READY,
        .progress = 100,
        .pinned = true
    },
    {
        .id = "card_ime",
        .title = "Japanese IME Composition",
        .summary = "Preedit underline rendering, caret hit-testing via TTF_GetTextSubStringForPoint, and candidate rect sync.",
        .tag = "M2",
        .status = CARD_STATUS_READY,
        .progress = 100,
        .pinned = false
    },
    {
        .id = "card_table",
        .title = "Virtual Data Table",
        .summary = "Sticky column header, right-aligned numeric columns, click-to-sort, and smooth wheel scrolling.",
        .tag = "M3",
        .status = CARD_STATUS_READY,
        .progress = 100,
        .pinned = false
    },
    {
        .id = "card_charts",
        .title = "Vector Chart Canvas",
        .summary = "Anti-aliased polylines, area fills, grid ticks, and hover tooltips rendered via SDL_RenderGeometry.",
        .tag = "M3",
        .status = CARD_STATUS_READY,
        .progress = 100,
        .pinned = false
    },
    {
        .id = "card_gpu",
        .title = "SDL_GPU Shader Backend",
        .summary = "Future exploration: analytic SDF rounded rectangles, soft drop shadows, and backdrop blur.",
        .tag = "TODO",
        .status = CARD_STATUS_WARNING,
        .progress = 5,
        .pinned = false
    }
};

static const char *const DEFAULT_TYPO_TITLE = "SDL3_ttf 日本語IME入力と欧文フォールバック検証";
static const char *const DEFAULT_TYPO_MONO = "git commit -m \"feat(ime): 日本語変換とカーソル追従\"";
static const char *const DEFAULT_TYPO_NOTES =
    "日本語とEnglishが混在する複数行テキストの編集テストです。\n"
    "Click anywhere to move the caret, drag or Shift+Arrow to select, and press Cmd/Ctrl+C/V for clipboard.\n"
    "変換中の未確定文字列（preedit）は下線とアクティブ文節ハイライトで表示されます。";

static const char *const DEFAULT_WB_NOTE =
    "Investigating P95 spike on Tokyo edge nodes.\n"
    "東京リージョンのレイテンシ監視メモ: 選択中サービスの推移とSLO閾値を確認中。";

void action_queue_clear(ActionQueue *q) {
    q->count = 0;
    q->str_used = 0;
}

void action_queue_push(ActionQueue *q, AppActionKind kind, int param) {
    if (q->count < APP_MAX_ACTIONS) {
        q->items[q->count++] = (AppAction){.kind = kind, .param = param, .text = NULL};
    }
}

void action_queue_push_text(ActionQueue *q, AppActionKind kind, int param, const char *text) {
    if (q->count >= APP_MAX_ACTIONS) return;
    const char *stored = "";
    if (text && text[0] != '\0') {
        size_t len = strlen(text) + 1;
        if (q->str_used + len <= APP_ACTION_STR_CAP) {
            char *dst = q->str_pool + q->str_used;
            memcpy(dst, text, len);
            q->str_used += len;
            stored = dst;
        }
    }
    q->items[q->count++] = (AppAction){.kind = kind, .param = param, .text = stored};
}

static void set_log(AppState *st, const char *msg) {
    snprintf(st->last_event, sizeof st->last_event, "%s", msg);
}

static void reset_typo_defaults(AppState *st) {
    snprintf(st->typo_title, sizeof st->typo_title, "%s", DEFAULT_TYPO_TITLE);
    snprintf(st->typo_mono, sizeof st->typo_mono, "%s", DEFAULT_TYPO_MONO);
    snprintf(st->typo_notes, sizeof st->typo_notes, "%s", DEFAULT_TYPO_NOTES);
    st->typo_narrow_wrap = false;
}

static void reset_wb_defaults(AppState *st) {
    st->wb_search[0] = '\0';
    snprintf(st->wb_note, sizeof st->wb_note, "%s", DEFAULT_WB_NOTE);
    st->wb_sort_col = TABLE_COL_LATENCY;
    st->wb_sort_asc = false;
    st->wb_selected_id = 1046;
    st->wb_filter = TABLE_FILTER_ALL;
    st->wb_time_range = 1; /* 1h */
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
    reset_typo_defaults(st);
    st->table_sort_col = TABLE_COL_ID;
    st->table_sort_asc = true;
    st->table_selected_id = 1001;
    st->table_filter = TABLE_FILTER_ALL;
    st->chart_kind = CHART_KIND_AREA;
    st->chart_dataset = CHART_DS_TELEMETRY;
    st->chart_series_mask = 0x7u;
    st->chart_show_grid = true;
    st->chart_show_points = true;
    reset_wb_defaults(st);
    st->show_shortcut_help = false;
    set_log(st, "Ready — Use 1-5 to switch views, T for theme, B for sidebar, ? for shortcuts");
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

    case ACT_SET_TEXT: {
        const char *val = act->text ? act->text : "";
        if (act->param == TEXT_FIELD_TITLE) {
            snprintf(st->typo_title, sizeof st->typo_title, "%s", val);
            set_log(st, "Updated UI single-line text field");
        } else if (act->param == TEXT_FIELD_MONO) {
            snprintf(st->typo_mono, sizeof st->typo_mono, "%s", val);
            set_log(st, "Updated Mono single-line text field");
        } else if (act->param == TEXT_FIELD_NOTES) {
            snprintf(st->typo_notes, sizeof st->typo_notes, "%s", val);
            set_log(st, "Updated multi-line IME notes field");
        } else if (act->param == TEXT_FIELD_WB_SEARCH) {
            snprintf(st->wb_search, sizeof st->wb_search, "%s", val);
            if (st->wb_search[0] != '\0') {
                char buf[128];
                snprintf(buf, sizeof buf, "Workbench filter: \"%s\"", st->wb_search);
                set_log(st, buf);
            } else {
                set_log(st, "Cleared workbench search filter");
            }
        } else if (act->param == TEXT_FIELD_WB_NOTE) {
            snprintf(st->wb_note, sizeof st->wb_note, "%s", val);
            set_log(st, "Updated workbench incident note");
        }
        break;
    }

    case ACT_TOGGLE_TYPO_WRAP:
        st->typo_narrow_wrap = !st->typo_narrow_wrap;
        set_log(st, st->typo_narrow_wrap ? "Wrap width: Narrow (320dp)" : "Wrap width: Fluid");
        break;

    case ACT_RESET_TYPOGRAPHY:
        reset_typo_defaults(st);
        set_log(st, "Reset typography & IME sample fields");
        break;

    case ACT_TABLE_SORT:
        if (act->param >= 0 && act->param < TABLE_COL_COUNT) {
            TableSortCol col = (TableSortCol)act->param;
            if (st->table_sort_col == col) {
                st->table_sort_asc = !st->table_sort_asc;
            } else {
                st->table_sort_col = col;
                st->table_sort_asc = (col == TABLE_COL_ID || col == TABLE_COL_NAME || col == TABLE_COL_REGION);
            }
            static const char *const CNAMES[TABLE_COL_COUNT] = {
                "ID", "Service", "Region", "Status", "P95 Latency", "Throughput", "Delta"
            };
            char buf[128];
            snprintf(buf, sizeof buf, "Sorted table by %s (%s)",
                     CNAMES[col], st->table_sort_asc ? "ASC" : "DESC");
            set_log(st, buf);
        }
        break;

    case ACT_TABLE_SELECT:
        st->table_selected_id = act->param;
        {
            char buf[128];
            snprintf(buf, sizeof buf, "Selected record #%d", act->param);
            set_log(st, buf);
        }
        break;

    case ACT_TABLE_SET_FILTER:
        if (act->param >= 0 && act->param < TABLE_FILTER_COUNT) {
            st->table_filter = (TableStatusFilter)act->param;
            static const char *const FNAMES[TABLE_FILTER_COUNT] = {
                "All Status", "Healthy", "Degraded", "Critical"
            };
            char buf[128];
            snprintf(buf, sizeof buf, "Table filter -> %s", FNAMES[st->table_filter]);
            set_log(st, buf);
        }
        break;

    case ACT_TABLE_RESET:
        st->table_sort_col = TABLE_COL_ID;
        st->table_sort_asc = true;
        st->table_selected_id = 1001;
        st->table_filter = TABLE_FILTER_ALL;
        set_log(st, "Reset data table sort and filter");
        break;

    case ACT_CHART_SET_KIND:
        if (act->param >= 0 && act->param < CHART_KIND_COUNT) {
            st->chart_kind = (ChartKind)act->param;
            static const char *const KNAMES[CHART_KIND_COUNT] = {
                "Area + Line", "Multi-Series Line", "Grouped Bar"
            };
            char buf[128];
            snprintf(buf, sizeof buf, "Chart mode -> %s", KNAMES[st->chart_kind]);
            set_log(st, buf);
        }
        break;

    case ACT_CHART_SET_DATASET:
        if (act->param >= 0 && act->param < CHART_DS_COUNT) {
            st->chart_dataset = (ChartDataset)act->param;
            static const char *const DNAMES[CHART_DS_COUNT] = {
                "Render Telemetry", "API Traffic", "Memory Profile"
            };
            char buf[128];
            snprintf(buf, sizeof buf, "Chart dataset -> %s", DNAMES[st->chart_dataset]);
            set_log(st, buf);
        }
        break;

    case ACT_CHART_TOGGLE_SERIES:
        if (act->param >= 0 && act->param < 3) {
            uint32_t bit = 1u << (unsigned)act->param;
            uint32_t next = st->chart_series_mask ^ bit;
            if (next != 0) { /* Keep at least one series visible */
                st->chart_series_mask = next;
                char buf[128];
                snprintf(buf, sizeof buf, "Toggled chart series #%d", act->param + 1);
                set_log(st, buf);
            }
        }
        break;

    case ACT_CHART_TOGGLE_GRID:
        st->chart_show_grid = !st->chart_show_grid;
        set_log(st, st->chart_show_grid ? "Chart grid enabled" : "Chart grid hidden");
        break;

    case ACT_CHART_TOGGLE_POINTS:
        st->chart_show_points = !st->chart_show_points;
        set_log(st, st->chart_show_points ? "Chart point markers enabled" : "Chart point markers hidden");
        break;

    case ACT_WB_SORT:
        if (act->param >= 0 && act->param < TABLE_COL_COUNT) {
            TableSortCol col = (TableSortCol)act->param;
            if (st->wb_sort_col == col) {
                st->wb_sort_asc = !st->wb_sort_asc;
            } else {
                st->wb_sort_col = col;
                st->wb_sort_asc = (col == TABLE_COL_ID || col == TABLE_COL_NAME || col == TABLE_COL_REGION);
            }
            static const char *const CNAMES[TABLE_COL_COUNT] = {
                "ID", "Service", "Region", "Status", "P95 Latency", "Throughput", "Delta"
            };
            char buf[128];
            snprintf(buf, sizeof buf, "Workbench sorted by %s (%s)",
                     CNAMES[col], st->wb_sort_asc ? "ASC" : "DESC");
            set_log(st, buf);
        }
        break;

    case ACT_WB_SELECT:
        st->wb_selected_id = act->param;
        {
            char buf[128];
            snprintf(buf, sizeof buf, "Workbench inspecting service #%d", act->param);
            set_log(st, buf);
        }
        break;

    case ACT_WB_SET_FILTER:
        if (act->param >= 0 && act->param < TABLE_FILTER_COUNT) {
            st->wb_filter = (TableStatusFilter)act->param;
            static const char *const FNAMES[TABLE_FILTER_COUNT] = {
                "All Status", "Healthy", "Degraded", "Critical"
            };
            char buf[128];
            snprintf(buf, sizeof buf, "Workbench status -> %s", FNAMES[st->wb_filter]);
            set_log(st, buf);
        }
        break;

    case ACT_WB_SET_RANGE:
        if (act->param >= 0 && act->param <= 2) {
            st->wb_time_range = act->param;
            static const char *const RNAMES[3] = {"15m", "1h", "24h"};
            char buf[128];
            snprintf(buf, sizeof buf, "Workbench telemetry window -> %s", RNAMES[st->wb_time_range]);
            set_log(st, buf);
        }
        break;

    case ACT_WB_RESET:
        reset_wb_defaults(st);
        set_log(st, "Reset workbench filters, selection, and notes");
        break;

    case ACT_TOGGLE_SHORTCUT_HELP:
        st->show_shortcut_help = !st->show_shortcut_help;
        set_log(st, st->show_shortcut_help ? "Opened keyboard shortcuts overlay" : "Closed keyboard shortcuts overlay");
        break;

    case ACT_CLOSE_SHORTCUT_HELP:
        if (st->show_shortcut_help) {
            st->show_shortcut_help = false;
            set_log(st, "Closed keyboard shortcuts overlay");
        }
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
