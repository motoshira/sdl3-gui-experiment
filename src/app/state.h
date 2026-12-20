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
    TEXT_FIELD_COUNT = 3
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
    ACT_RESET_TYPOGRAPHY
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
