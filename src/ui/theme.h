#ifndef UI_THEME_H
#define UI_THEME_H

#include "gfx/canvas.h"

#include <stdbool.h>

typedef struct {
    bool dark;
    bool compact;

    Color bg;
    Color sidebar_bg;
    Color header_bg;
    Color surface;
    Color surface_hover;
    Color surface_alt;
    Color border;
    Color border_strong;
    Color shadow;

    Color text;
    Color text_secondary;
    Color text_muted;

    Color accent;
    Color accent_hover;
    Color accent_soft;
    Color accent_fg;

    Color success;
    Color success_soft;
    Color warning;
    Color warning_soft;
    Color danger;
    Color danger_soft;

    Color scrollbar_track;
    Color scrollbar_thumb;

    float radius_sm;
    float radius_md;
    float pad_card;
    float gap_sm;
    float gap_md;
    float gap_lg;
} UiTheme;

UiTheme ui_theme_make(bool dark, bool compact);

#endif
