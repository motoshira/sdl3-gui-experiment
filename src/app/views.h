#ifndef APP_VIEWS_H
#define APP_VIEWS_H

#include "app/state.h"
#include "ui/ui.h"

typedef struct {
    int draw_calls;
    int verts;
    float viewport_w;
    float viewport_h;
    float dpi_scale;
} AppFrameStats;

void app_view_render(Ui *ui, const AppState *st, const AppFrameStats *stats, ActionQueue *actions);
void view_overview_render(Ui *ui, const AppState *st, ActionQueue *actions);
void view_typography_render(Ui *ui, const AppState *st, ActionQueue *actions);
void view_table_render(Ui *ui, const AppState *st, ActionQueue *actions);
void view_charts_render(Ui *ui, const AppState *st, ActionQueue *actions);
void view_workbench_render(Ui *ui, const AppState *st, ActionQueue *actions);

#endif
