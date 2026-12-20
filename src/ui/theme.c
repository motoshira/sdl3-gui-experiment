#include "ui/theme.h"

UiTheme ui_theme_make(bool dark, bool compact) {
    UiTheme th;
    th.dark = dark;
    th.compact = compact;

    if (dark) {
        th.bg = color_hex(0x0E1016, 1.0f);
        th.sidebar_bg = color_hex(0x13161F, 1.0f);
        th.header_bg = color_hex(0x161A24, 1.0f);
        th.surface = color_hex(0x191E2A, 1.0f);
        th.surface_hover = color_hex(0x202636, 1.0f);
        th.surface_alt = color_hex(0x222838, 1.0f);
        th.border = color_hex(0x2A3144, 1.0f);
        th.border_strong = color_hex(0x3B4560, 1.0f);
        th.shadow = color_hex(0x000000, 0.34f);

        th.text = color_hex(0xE9EDF5, 1.0f);
        th.text_secondary = color_hex(0xB8C1D4, 1.0f);
        th.text_muted = color_hex(0x7E889F, 1.0f);

        th.accent = color_hex(0x4F8CFF, 1.0f);
        th.accent_hover = color_hex(0x699FFF, 1.0f);
        th.accent_soft = color_hex(0x4F8CFF, 0.16f);
        th.accent_fg = color_hex(0xFFFFFF, 1.0f);

        th.success = color_hex(0x2EC27E, 1.0f);
        th.success_soft = color_hex(0x2EC27E, 0.16f);
        th.warning = color_hex(0xF5A623, 1.0f);
        th.warning_soft = color_hex(0xF5A623, 0.16f);
        th.danger = color_hex(0xF05D5E, 1.0f);
        th.danger_soft = color_hex(0xF05D5E, 0.16f);

        th.scrollbar_track = color_hex(0xFFFFFF, 0.04f);
        th.scrollbar_thumb = color_hex(0xFFFFFF, 0.18f);
    } else {
        th.bg = color_hex(0xF4F6FA, 1.0f);
        th.sidebar_bg = color_hex(0xEBEEF5, 1.0f);
        th.header_bg = color_hex(0xFFFFFF, 1.0f);
        th.surface = color_hex(0xFFFFFF, 1.0f);
        th.surface_hover = color_hex(0xF2F5FB, 1.0f);
        th.surface_alt = color_hex(0xEFF2F8, 1.0f);
        th.border = color_hex(0xD8DFE9, 1.0f);
        th.border_strong = color_hex(0xB9C4D6, 1.0f);
        th.shadow = color_hex(0x0F172A, 0.10f);

        th.text = color_hex(0x131823, 1.0f);
        th.text_secondary = color_hex(0x3D475C, 1.0f);
        th.text_muted = color_hex(0x647189, 1.0f);

        th.accent = color_hex(0x2563EB, 1.0f);
        th.accent_hover = color_hex(0x1D4ED8, 1.0f);
        th.accent_soft = color_hex(0x2563EB, 0.12f);
        th.accent_fg = color_hex(0xFFFFFF, 1.0f);

        th.success = color_hex(0x15803D, 1.0f);
        th.success_soft = color_hex(0x16A34A, 0.13f);
        th.warning = color_hex(0xB45309, 1.0f);
        th.warning_soft = color_hex(0xD97706, 0.14f);
        th.danger = color_hex(0xDC2626, 1.0f);
        th.danger_soft = color_hex(0xDC2626, 0.12f);

        th.scrollbar_track = color_hex(0x0F172A, 0.04f);
        th.scrollbar_thumb = color_hex(0x0F172A, 0.20f);
    }

    th.radius_sm = 6.0f;
    th.radius_md = 10.0f;
    th.pad_card = compact ? 14.0f : 20.0f;
    th.gap_sm = compact ? 6.0f : 8.0f;
    th.gap_md = compact ? 12.0f : 16.0f;
    th.gap_lg = compact ? 16.0f : 22.0f;
    return th;
}
