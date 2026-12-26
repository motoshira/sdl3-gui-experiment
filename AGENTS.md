# AGENTS.md

Guidelines and conventions for AI agents and contributors working in `sdl3-gui-experiment`.

## Single Source of Truth

- [docs/architecture.md](docs/architecture.md) — Layer boundaries, MVP unidirectional data flow, graphics/text abstraction, and font config schema.
- [docs/roadmap.md](docs/roadmap.md) — Milestones (M0–M4), target views, and backlog.

## Language Policy

- **English everywhere**: All source code, comments, identifiers, UI chrome (labels, headings, descriptions, placeholders, button text, status messages), commit messages, and repository documentation MUST be written in English.
- **Allowed exceptions**:
  - Explicit multilingual / Japanese font-fallback verification specimens (e.g., Type Scale samples, wrapping specimens, and IME input sample text in the Typography & IME view) may contain mixed Latin and Japanese text to validate `TTF_AddFallbackFont` and Japanese IME composition.
  - Native OS font filenames in `config/fonts.json`.

## Architecture & Build Rules

1. **Pure C11, zero external libraries beyond SDL3**: Link only `sdl3`, `sdl3-ttf`, and standard C11 libraries.
2. **Strict warning discipline**: Code must build cleanly with `make` (`-std=c11 -Wall -Wextra -Wpedantic`, zero warnings) and pass `make test` and `make lint`.
3. **MVP layer separation**: `src/app/state.{h,c}` must not include SDL headers or touch rendering APIs. Views read `const AppState *` and emit typed actions into `ActionQueue`.
4. **Visual verification**: Verify layout and theme changes using `--capture` in both Dark and Light modes.
