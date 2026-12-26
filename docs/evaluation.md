# SDL3 (`SDL_Renderer` + `SDL3_ttf`) GUI Evaluation Report

This report summarizes the engineering, visual, and performance findings from implementing **M0 through M4** of `sdl3-gui-experiment` in pure C11 with zero external dependencies beyond `SDL3` and `SDL3_ttf`.

---

## 1. Benchmark & Resource Audit

All measurements were collected via the built-in headless benchmark (`./build/sdl3-gui --audit 60`) on macOS (`renderer=metal`, `SDL3_ttf` 3.2.2, `-O2 -g`). Each run executes 3 warm-up frames to populate font and text caches, followed by 60 steady-state offscreen frames. Each warm-up and measured frame calls `SDL_FlushRenderer()` before stopping the frame timer so SDL's command queue is flushed per frame; the reported timings measure **CPU submission time** (layout, vertex generation, and Metal command encoding), not GPU completion time.

| Route | Viewport & Scale | Avg CPU Submit (ms) | Min / Max (ms) | Draw Calls | Vertices | UI Nodes | Text Cache Hit | Cache / Font Slots | `str_arena` / `data_arena` |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `overview` | `1280x860 @2.0x` | 0.78 | 0.51 / 2.81 | 69 | 66,258 | 166 | 100.0% | 121/256 · 18/48 | 1,788 B / 0 B |
| `typography` | `1280x860 @2.0x` | 0.38 | 0.34 / 0.48 | 46 | 26,376 | 152 | 100.0% | 97/256 · 21/48 | 2,936 B / 0 B |
| `table` | `1280x860 @2.0x` | 0.46 | 0.33 / 0.81 | 57 | 23,040 | 56 | 100.0% | 127/256 · 17/48 | 562 B / 536 B |
| `charts` | `1280x860 @2.0x` | 0.50 | 0.38 / 0.63 | 47 | 51,711 | 85 | 100.0% | 74/256 · 16/48 | 702 B / 168 B |
| `workbench` | `1280x860 @2.0x` | 0.64 | 0.54 / 0.79 | 77 | 56,214 | 87 | 100.0% | 135/256 · 20/48 | 932 B / 468 B |
| `workbench` | `1600x1000 @2.0x` | 0.63 | 0.56 / 0.80 | 76 | 56,142 | 87 | 100.0% | 135/256 · 20/48 | 933 B / 468 B |
| `workbench` | `1280x860 @1.0x` | 0.48 | 0.45 / 0.71 | 77 | 39,078 | 87 | 100.0% | 135/256 · 14/48 | 932 B / 468 B |

### Key Quantitative Observations

1. **Sub-millisecond CPU submission times**: Steady-state CPU submission (including `SDL_FlushRenderer()`) takes **0.38–0.78 ms** across all five views—under 5% of a 16.67 ms (60 Hz) frame budget and under 10% of an 8.33 ms (120 Hz) budget.
2. **Zero per-frame heap allocations**: Per-frame `str_arena` and `data_arena` peak at **2,936 B** and **536 B**, staying well inside their initial chunks (32 KB / 16 KB) with zero dynamic allocations during frame rendering.
3. **100% steady-state text cache hit rate**: Every static label, numeric readout, and table cell resolves from the 256-slot `TTF_Text` LRU cache with zero evictions in steady state.
4. **Vertex count is dominated by tessellated shadows and rounded corners**: `overview` (66k verts) and `workbench` (56k verts) spend most of their vertex budget on multi-layer shadow approximations (`cv_shadow_rrect`) and DPI-scaled rounded-rectangle tessellation (notice `workbench` drops from 56,214 verts at `2.0x` to 39,078 verts at `1.0x`).
5. **Draw-call interleaving**: `Canvas` batches geometry aggressively, yet each `text_draw()` call must invoke `cv_flush()` before `TTF_DrawRendererText()`, splitting geometry batches into **46–77 draw calls per frame**.

---

## 2. What `SDL_Renderer` + `SDL3_ttf` Handles Well

- **Minimal pure-C11 ergonomics**: Building a complete multi-view desktop tool (global navigation, cards, IME text editors, virtualized data tables, vector charts, and modal overlays) required zero third-party UI or graphics libraries beyond `SDL3` and `SDL3_ttf`.
- **Native HiDPI crispness**: Operating `Canvas` in logical DIP coordinates with an explicit `dpi_scale` multiplier and sizing `TTF_Font` instances in physical pixels produces crisp, non-blurry rendering on Retina (`2.0x`) displays.
- **First-class multilingual typography & Japanese IME**:
  - `TTF_AddFallbackFont` cleanly composes Latin primary fonts with Japanese fallback fonts (configured purely via `config/fonts.json` with `.ttc` face indices).
  - `TTF_GetTextSubStringForPoint` and `TTF_GetTextSubStringsForRange` provide accurate mouse hit-testing, caret positioning, and selection rectangles for mixed Latin/Japanese wrapped text.
  - `SDL_StartTextInput` + `SDL_SetTextInputArea` + `SDL_EVENT_TEXT_EDITING` allow native macOS Japanese IME candidate windows to track the caret reliably, with inline preedit underlines and clause highlights.
- **Deterministic visual testing**: Offscreen `SDL_TEXTUREACCESS_TARGET` + `SDL_RenderReadPixels` + `SDL_SaveBMP` enables headless `--capture` verification in Dark and Light themes without requiring manual interaction.
- **Clean MVP + immediate-mode separation**: Keeping `AppState` and `app_state_dispatch` free of SDL headers makes application logic predictable, testable, and decoupled from the rendering backend.

---

## 3. Friction Points & Concrete Limitations

1. **Draw-call fragmentation between geometry and text**:
   Because `TTF_DrawRendererText` cannot share the `Canvas` vertex stream, every interleaved text draw triggers `cv_flush()`. On dense UIs (tables, badges, charts with tick labels), this causes 50–80+ renderer flushes per frame.
2. **Tessellation overhead for rounded UI & soft shadows**:
   `SDL_Renderer` lacks programmable fragment shaders, so rounded rectangles, rings, and drop shadows must be approximated with dense triangle fans and stacked translucent shells. Wide, soft elevation shadows either look banded or burn tens of thousands of vertices.
3. **No backdrop blur or analytic effects**:
   Translucent surfaces, floating tooltips, and modal overlays (such as the Keyboard Shortcuts dialog) cannot perform multi-pass Kawase/Gaussian backdrop blur, analytic inner shadows, or smooth gradient borders under `SDL_Renderer`.
4. **Clip stack precision**:
   `SDL_SetRenderClipRect` operates on integer physical pixels and supports only axis-aligned rectangles—nested rounded-corner clipping (e.g., table rows clipped cleanly inside a rounded card border) requires overdrawing the card stroke after popping the clip rect.
5. **Fixed-capacity linear-scan text cache**:
   At 127–135 occupied slots out of 256 on `table` and `workbench`, steady-state hit rates are 100%, but rapid scrolling across hundreds of unique strings or live-typing search queries can trigger cache churn and linear-scan overhead. Replacing the linear scan with an open-addressed hash table (or bumping capacity to 512) is a straightforward CPU-side improvement.

---

## 4. Concrete Next Steps for `SDL_GPU` & Custom Shaders (#5)

The `src/gfx/` boundary (`Canvas` and `TextEngine`) is already isolated from `src/ui/` and `src/app/`. Moving to an `SDL_GPU` evaluation backend can proceed incrementally without rewriting any view code:

1. **Abstract the `src/gfx/` backend interface**: Split `Canvas` and `TextEngine` behind a backend vtable or compile-time switch so `SDL_Renderer` and `SDL_GPU` can run side by side on the exact same views and `--audit` harness.
2. **Analytic SDF UI quad shader**: Replace tessellated `cv_rrect`, `cv_rrect_stroke`, `cv_disc`, and `cv_shadow_rrect` with instanced 4-vertex quads evaluated in a fragment shader (exact per-pixel anti-aliasing, rounded clipping, gradients, and analytic Gaussian drop shadows at ~1/20th the vertex count).
3. **`TTF_CreateGPUTextEngine` integration**: Consume `TTF_GPUAtlasDrawSequence` directly in the `SDL_GPU` render pass to eliminate `cv_flush()` fragmentation between UI geometry and glyph quads.
4. **Multi-pass backdrop blur**: Add a downsampled Kawase blur pass for translucent headers, dropdown menus, tooltips, and modal overlays.
5. **Shader build pipeline**: Evaluate `SDL_shadercross` vs. precompiled MSL/SPIR-V/DXIL blobs to preserve the project's minimal build ergonomics.
