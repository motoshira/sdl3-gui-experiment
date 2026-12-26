#ifndef APP_STATE_H
#define APP_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APP_MAX_ACTIONS 32
#define APP_ACTION_STR_CAP 4096
#define APP_CARD_COUNT 6
#define APP_TEXT_MAX 512
#define APP_NOTES_MAX 2048

typedef enum {
    TEXT_FIELD_TITLE = 0,
    TEXT_FIELD_MONO = 1,
    TEXT_FIELD_NOTES = 2,
    TEXT_FIELD_WB_SEARCH = 3,
    TEXT_FIELD_WB_NOTE = 4,
    TEXT_FIELD_COUNT = 5
} AppTextField;

typedef enum {
    ROUTE_OVERVIEW = 0,
    ROUTE_TYPOGRAPHY = 1,
    ROUTE_TABLE = 2,
    ROUTE_CHARTS = 3,
    ROUTE_WORKBENCH = 4,
    ROUTE_COUNT = 5
} AppRoute;

typedef enum {
    CARD_STATUS_ACTIVE = 0,
    CARD_STATUS_WARNING = 1,
    CARD_STATUS_READY = 2
} CardStatus;

typedef enum {
    FILTER_ALL = 0,
    FILTER_ACTIVE = 1,
    FILTER_WARNING = 2
} OverviewFilter;

typedef enum {
    TABLE_COL_ID = 0,
    TABLE_COL_NAME = 1,
    TABLE_COL_REGION = 2,
    TABLE_COL_STATUS = 3,
    TABLE_COL_LATENCY = 4,
    TABLE_COL_THROUGHPUT = 5,
    TABLE_COL_DELTA = 6,
    TABLE_COL_COUNT = 7
} TableSortCol;

typedef enum {
    TABLE_FILTER_ALL = 0,
    TABLE_FILTER_HEALTHY = 1,
    TABLE_FILTER_DEGRADED = 2,
    TABLE_FILTER_CRITICAL = 3,
    TABLE_FILTER_COUNT = 4
} TableStatusFilter;

typedef enum {
    CHART_KIND_AREA = 0,
    CHART_KIND_LINE = 1,
    CHART_KIND_BAR = 2,
    CHART_KIND_COUNT = 3
} ChartKind;

typedef enum {
    CHART_DS_TELEMETRY = 0,
    CHART_DS_TRAFFIC = 1,
    CHART_DS_MEMORY = 2,
    CHART_DS_COUNT = 3
} ChartDataset;

typedef struct {
    const char *id;
    const char *title;
    const char *summary;
    const char *tag;
    CardStatus status;
    int progress; /* 0..100 */
    bool pinned;
} ProjectCard;

typedef struct {
    AppRoute route;
    bool dark_theme;
    bool compact_sidebar;
    bool compact_density;
    bool show_shadows;
    bool auto_sync;
    OverviewFilter filter;
    ProjectCard cards[APP_CARD_COUNT];

    /* Typography & IME view state */
    char typo_title[APP_TEXT_MAX];
    char typo_mono[APP_TEXT_MAX];
    char typo_notes[APP_NOTES_MAX];
    bool typo_narrow_wrap;

    /* Data Table view state */
    TableSortCol table_sort_col;
    bool table_sort_asc;
    int table_selected_id;
    TableStatusFilter table_filter;

    /* Vector Charts view state */
    ChartKind chart_kind;
    ChartDataset chart_dataset;
    uint32_t chart_series_mask;
    bool chart_show_grid;
    bool chart_show_points;

    /* Workbench view state */
    char wb_search[APP_TEXT_MAX];
    char wb_note[APP_NOTES_MAX];
    TableSortCol wb_sort_col;
    bool wb_sort_asc;
    int wb_selected_id;
    TableStatusFilter wb_filter;
    int wb_time_range; /* 0=15m, 1=1h, 2=24h */
    bool show_shortcut_help;

    int action_count;
    char last_event[128];
} AppState;

typedef enum {
    ACT_NONE = 0,
    ACT_SET_ROUTE,
    ACT_TOGGLE_THEME,
    ACT_TOGGLE_SIDEBAR,
    ACT_TOGGLE_DENSITY,
    ACT_TOGGLE_SHADOWS,
    ACT_TOGGLE_AUTOSYNC,
    ACT_SET_FILTER,
    ACT_TOGGLE_CARD_PIN,
    ACT_ADVANCE_CARD_PROGRESS,
    ACT_RESET_OVERVIEW,
    ACT_SET_TEXT,
    ACT_TOGGLE_TYPO_WRAP,
    ACT_RESET_TYPOGRAPHY,
    ACT_TABLE_SORT,
    ACT_TABLE_SELECT,
    ACT_TABLE_SET_FILTER,
    ACT_TABLE_RESET,
    ACT_CHART_SET_KIND,
    ACT_CHART_SET_DATASET,
    ACT_CHART_TOGGLE_SERIES,
    ACT_CHART_TOGGLE_GRID,
    ACT_CHART_TOGGLE_POINTS,
    ACT_WB_SORT,
    ACT_WB_SELECT,
    ACT_WB_SET_FILTER,
    ACT_WB_SET_RANGE,
    ACT_WB_RESET,
    ACT_TOGGLE_SHORTCUT_HELP,
    ACT_CLOSE_SHORTCUT_HELP
} AppActionKind;

typedef struct {
    AppActionKind kind;
    int param;
    const char *text;
} AppAction;

typedef struct {
    AppAction items[APP_MAX_ACTIONS];
    int count;
    char str_pool[APP_ACTION_STR_CAP];
    size_t str_used;
} ActionQueue;

void action_queue_clear(ActionQueue *q);
void action_queue_push(ActionQueue *q, AppActionKind kind, int param);
void action_queue_push_text(ActionQueue *q, AppActionKind kind, int param, const char *text);

void app_state_init(AppState *st, bool dark_theme);
void app_state_dispatch(AppState *st, const AppAction *act);

const char *app_route_title(AppRoute r);
const char *app_route_short(AppRoute r);
const char *app_route_slug(AppRoute r);
bool app_route_from_slug(const char *slug, AppRoute *out);

#endif
