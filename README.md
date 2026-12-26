# sdl3-gui-experiment

An experimental project in pure C11 exploring how far a modern, practical tool-style GUI can be built using **SDL3** and **SDL3_ttf** without external UI or layout frameworks.

## Goals

- Validate practical tool-oriented GUI patterns in C11: global navigation, cards, typography with Latin + Japanese fallback, Japanese IME text input, keyboard shortcuts, data tables, and vector-style charts.
- Maintain a clean architectural boundary: application state and update logic are independent of SDL, while rendering stays encapsulated behind a view layer driven by an immediate-mode render loop.
- Evaluate the visual quality, text fidelity, and ergonomics achievable with `SDL_Renderer` + `SDL3_ttf` first, while keeping the graphics boundary ready for a future `SDL_GPU` / custom shader backend.

## Requirements

- C11 compiler (tested with Apple Clang on macOS arm64)
- `pkg-config`
- `sdl3` (`>= 3.2`)
- `sdl3-ttf` (`>= 3.2`)

No third-party C libraries are required.

## Build & Run

```sh
make
make test
make lint
make run
```

To use a custom font configuration:

```sh
./build/sdl3-gui --fonts config/fonts.json
```

## Headless Frame Capture

Render a frame offscreen and save it as a BMP image (useful for automated visual inspection):

```sh
./build/sdl3-gui --capture captures/m1_dark.bmp
./build/sdl3-gui --capture captures/m1_light.bmp --light --route overview
./build/sdl3-gui --capture captures/m1_compact.bmp --dark --compact-nav --compact-density --size 1280x800
```

## Keyboard Shortcuts

- `Cmd/Ctrl + 1..5` (or `1..5`): Switch workspace view
- `Cmd/Ctrl + T` (or `T`): Toggle Light / Dark theme
- `Cmd/Ctrl + B` (or `B`): Toggle compact navigation sidebar
- `?` / `F1`: Toggle keyboard shortcuts overlay
- `Esc`: Dismiss overlay, unfocus text input, or quit

## Font Configuration

Fonts are configured via JSON (default: `config/fonts.json`) so Latin and Japanese fonts can be swapped per OS without recompiling. Each role (`ui`, `mono`) takes a `primary` path and an optional list of `fallbacks` loaded via `TTF_AddFallbackFont`.

## Documentation

- [docs/architecture.md](docs/architecture.md) — Layered architecture, MVP / unidirectional data flow with immediate-mode views, graphics & text boundaries, and font configuration schema.
- [docs/roadmap.md](docs/roadmap.md) — Milestones (M0–M4), target views, and future `SDL_GPU` / shader evaluation items.
- [docs/evaluation.md](docs/evaluation.md) — M4 performance audit, visual/UX evaluation of `SDL_Renderer` + `SDL3_ttf`, and next steps for `SDL_GPU`.
