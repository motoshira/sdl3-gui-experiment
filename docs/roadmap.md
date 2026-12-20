# Roadmap

This project is developed in incremental milestones so each GUI capability can be verified visually (via `--capture`) and interactively before building the next layer.

## Target Views

The application provides a tool-style global navigation shell switching between five views:

1. **Overview & Cards** — Global navigation, card components, status badges, KPI summaries, Light / Dark theme toggle.
2. **Typography & IME** — Latin + Japanese fallback rendering (proportional & monospace), UTF-8 wrapping, text input with caret/selection/clipboard, and Japanese IME preedit + candidate positioning (`SDL_SetTextInputArea`).
3. **Data Table** — Sticky header, column alignment, click-to-sort, row hover/selection, vertical scrolling with mixed Latin/Japanese data.
4. **Vector Charts** — Vector-style line, bar, and area charts rendered on `Canvas` with grid lines, axis labels, hover crosshair, and tooltip.
5. **Workbench** — Integrated practical tool screen combining global navigation, cards, table, chart, input, and keyboard shortcuts.

## Milestones

### M0 — Architecture, Docs & Minimal Scaffold
- [x] English documentation (`README.md`, `docs/architecture.md`, `docs/roadmap.md`).
- [x] Pure C11 `Makefile` + `compile_flags.txt` (`-std=c11 -Wall -Wextra -Wpedantic`).
- [x] Minimal zero-dependency JSON parser (`src/util/json.{h,c}`) and `config/fonts.json`.
- [x] Graphics foundation: `Canvas` (`src/gfx/canvas.{h,c}`) and `Text` (`src/gfx/text.{h,c}`) using `TTF_TextEngine` + `TTF_AddFallbackFont`.
- [x] `src/main.c` with `SDL_MAIN_USE_CALLBACKS`, HiDPI scaling, and `--capture` BMP export.
- **Exit criteria**: Builds cleanly with zero warnings; renders crisp geometric shapes plus mixed Latin and Japanese text (UI + Mono) at native HiDPI; `--capture` produces a verified BMP image.

### M1 — UI Runtime, Global Navigation & Overview Cards
- [x] Immediate-mode `Ui` runtime with 4-pass Flex-like layout (Row/Column, padding, gap, grow, scroll) and ID-keyed transient state.
- [x] Semantic Light / Dark theme tokens (plus Comfortable / Compact density) and MVP `AppState` / `app_state_dispatch` / `Views` split.
- [x] Global navigation sidebar (expand/collapse) + header bar + status bar + keyboard shortcuts (`Cmd/Ctrl+1..5`, `T`, `B`).
- [x] **Overview & Cards** view with KPI summaries, filterable project cards, progress bars, interactive buttons, and toggles.
- **Exit criteria**: Responsive window resizing, smooth theme switch, keyboard navigation, and verified captures for Dark, Light, and Compact modes.

### M2 — Typography & Japanese IME Input
- [ ] Full UTF-8 text editing widget (caret movement, mouse click-to-position via `TTF_GetTextSubStringForPoint`, drag/Shift selection, clipboard copy/paste).
- [ ] Japanese IME support (`SDL_StartTextInput`, `SDL_SetTextInputArea`, `SDL_EVENT_TEXT_EDITING` preedit rendering with underline/clause highlight).
- [ ] **Typography & IME** view showcasing font scale hierarchy, proportional/mono Latin + Japanese samples, wrapping, and interactive input fields.
- **Exit criteria**: Smooth Japanese IME composition at the caret position without clipping or cursor drift; accurate selection and copy/paste.

### M3 — Data Table & Vector Charts
- [ ] **Data Table** view: sticky header, right-aligned numeric columns, sortable headers, row hover/selection, mouse-wheel scrolling.
- [ ] **Vector Charts** view: crisp anti-aliased line/area/bar charts on `Canvas`, axis ticks/labels, legend, interactive hover crosshair and floating tooltip.
- [ ] Overlay/Z-layer support for tooltips and dropdowns.
- **Exit criteria**: Smooth interaction on 100+ table rows and responsive vector charts with accurate hit-testing.

### M4 — Workbench Integration & Evaluation Report
- [ ] **Workbench** view integrating global navigation, summary cards, filterable table, live vector chart, IME-enabled search/note input, and shortcut help overlay.
- [ ] Performance and quality audit (frame time, draw calls, DPI crispness, text layout fidelity).
- [ ] Written findings document (`docs/evaluation.md`) summarizing what `SDL_Renderer` + `SDL3_ttf` handles well, where friction appears, and concrete next steps for `SDL_GPU` / custom shaders.

## Backlog / Future TODO
- `SDL_GPU` backend experiment (SDF rounded rectangles, soft drop shadows, backdrop blur).
- Multi-line text editor and command palette.
- Cross-platform font presets (Linux / Windows) and CI build verification.
