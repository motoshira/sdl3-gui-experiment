# Architecture

This document defines the architecture of `sdl3-gui-experiment`. The design borrows its minimal build style, `SDL_MAIN_USE_CALLBACKS` lifecycle, vertex-batched `Canvas`, and headless `--capture` workflow from the `sdl2_showcase` reference, adapted for practical desktop-style GUI applications.

## Design Principles

1. **Pure C11, zero external libraries beyond SDL3**: Only `sdl3`, `sdl3-ttf`, and standard C11 libraries are linked. Small utilities (such as the font config JSON parser) are implemented directly in `src/util/`.
2. **Strict layer separation (MVP / Unidirectional Data Flow + Immediate-Mode View)**:
   - Application state (`Model`) and state transitions (`Update` / `Controller`) do not include SDL headers or touch rendering APIs.
   - Views are immediate-mode render functions that read immutable state, declare UI components, and emit user intents/actions.
   - All `SDL_Renderer`, `Canvas`, and `TTF_TextEngine` calls are confined to the graphics and UI runtime layers.
3. **Deterministic inspection via `--capture`**: Every view can be rendered offscreen to a BMP file from the command line so layout, typography, and visual regressions can be checked without manual interaction.
4. **Swappable rendering backend**: Graphics primitives and text rendering live behind `src/gfx/` so `SDL_Renderer` + `SDL3_ttf` can be evaluated thoroughly first, and compared with an `SDL_GPU` + custom shader backend later.

## Layer Structure

```text
+---------------------------------------------------------------+
|  Platform (src/main.c)                                        |
|  SDL_MAIN_USE_CALLBACKS, window/DPI, input normalization,     |
|  shortcuts, headless --capture                                |
+---------------------------------------------------------------+
|  App (src/app/)                                               |
|  Model (AppState)  <---  Update (app_dispatch)                |
|        |                        ^                             |
|        v (read-only)            | (ActionQueue)               |
|  Views (immediate-mode render functions)                      |
+---------------------------------------------------------------+
|  UI Runtime (src/ui/)                                         |
|  Immediate-mode widgets, 2-pass Flex-like layout,             |
|  ID-keyed transient state (hover/focus/scroll/anim), themes   |
+---------------------------------------------------------------+
|  Graphics (src/gfx/)                                          |
|  Canvas (SDL_RenderGeometry batching) + Text (TTF_TextEngine) |
+---------------------------------------------------------------+
|  Utilities (src/util/)                                        |
|  Minimal JSON parser, UTF-8 helpers, math/easing              |
+---------------------------------------------------------------+
```

### 1. Platform (`src/main.c`)

- Uses `SDL_MAIN_USE_CALLBACKS 1` (`SDL_AppInit`, `SDL_AppEvent`, `SDL_AppIterate`, `SDL_AppQuit`).
- Manages `SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY` and computes the logical-to-physical pixel scale (`render_output_size / window_size`).
- Routes keyboard, pointer, wheel, clipboard, and IME (`SDL_EVENT_TEXT_INPUT`, `SDL_EVENT_TEXT_EDITING`, `SDL_SetTextInputArea`) events into a normalized per-frame input struct.
- Supports `--capture <path>`, `--size <WxH>`, and `--fonts <path>` CLI flags.

### 2. Graphics (`src/gfx/`)

- **`Canvas` (`src/gfx/canvas.{h,c}`)**:
  - Wraps `SDL_Renderer` with a vertex batch buffer submitted via `SDL_RenderGeometry`.
  - Operates in logical DIP coordinates with an explicit pixel scale factor (`scale`) so crisp native HiDPI rendering is achieved without blurry upscaling.
  - Provides primitives needed by modern tool UIs: filled and stroked rounded rectangles, circles/arcs, polylines, clip stack, and simple layered shadow approximations.
  - Calls `cv_flush()` before handing off to non-geometry draw calls such as `TTF_DrawRendererText`.
- **`Text` (`src/gfx/text.{h,c}`)**:
  - Wraps `TTF_TextEngine` (`TTF_CreateRendererTextEngine`) and caches `TTF_Font` instances per `(family, size_px)` bucket.
  - Loads primary Latin faces and attaches Japanese fallback faces via `TTF_AddFallbackFont`.
  - Measures text extents, supports word/character wrapping, and exposes hit-testing (`TTF_GetTextSubStringForPoint`) for text editing in later milestones.

### 3. UI Runtime (`src/ui/`) *(M1+)*

- **Immediate-mode declaration with 2-pass layout**: Views declare containers (Row / Column, padding, gap, alignment, grow/shrink, scroll regions) and leaf widgets each frame. Pass 1 measures intrinsic sizes; Pass 2 resolves rectangles and draws.
- **Transient widget state**: Hover, press, focus, scroll offsets, caret blink, and micro-animations are stored in a fixed-capacity hash table keyed by stable widget IDs inside `Ui`, keeping `AppState` clean.
- **Overlays / Z-layers**: Deferred draw lists for popovers, tooltips, dropdowns, and modals.
- **Theme tokens**: Semantic color, spacing, radius, and typography tokens for Light and Dark themes.

### 4. App (`src/app/`) *(M1+)*

- **`AppState`**: Pure C structs holding active route, theme mode, editor/IME text buffers, table sort/selection state, chart dataset selection, and workbench records.
- **`app_dispatch`**: Applies typed `AppAction` events produced during a frame (or triggered by global keyboard shortcuts).
- **`Views`**: Each view exposes a single function (e.g., `view_overview_render(Ui *ui, const AppState *st, ActionQueue *out)`).

## Font Configuration Schema (`config/fonts.json`)

```json
{
  "ui": {
    "primary": [{ "path": "/System/Library/Fonts/HelveticaNeue.ttc", "face": 10 }],
    "fallbacks": ["/System/Library/Fonts/ヒラギノ角ゴシック W5.ttc"]
  },
  "ui_bold": {
    "primary": [{ "path": "/System/Library/Fonts/HelveticaNeue.ttc", "face": 1 }],
    "fallbacks": ["/System/Library/Fonts/ヒラギノ角ゴシック W6.ttc"]
  },
  "mono": {
    "primary": [{ "path": "/System/Library/Fonts/Menlo.ttc", "face": 0 }],
    "fallbacks": ["/System/Library/Fonts/ヒラギノ角ゴシック W5.ttc"]
  }
}
```

- `ui`: Medium-weight proportional sans-serif family for body text, navigation, and controls.
- `ui_bold`: Bold/semibold proportional family for titles, section headings, active nav items, and primary buttons (optional; synthesized via `TTF_STYLE_BOLD` if omitted).
- `mono`: Monospace family for numeric readouts, shortcut hints, and structured data.
- Each entry in `primary` or `fallbacks` may be either a plain path string or an object `{ "path": "...", "face": N, "bold": true/false }` for `.ttc` face selection. Candidate arrays are tried in order so OS differences stay isolated in JSON.

## Future Exploration: `SDL_GPU` & Custom Shaders (TODO)

Once `SDL_Renderer` + `SDL3_ttf` is thoroughly exercised across M0–M4, a follow-up phase will evaluate replacing or augmenting `src/gfx/` with `SDL_GPU` and custom shaders for:

- Analytic SDF rounded rectangles with crisp anti-aliased borders and gradients.
- Analytic soft drop shadows and inner shadows.
- Multi-pass Kawase/Gaussian backdrop blur for translucent panels and popovers.
