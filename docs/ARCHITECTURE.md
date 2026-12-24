# ConsoleCity Architecture & Codebase Analysis

Snapshot of the `consolecity` codebase on branch `dev` after Phase 1 stabilization & Phase 2 modularization.

---

## 1. Project Layout

```text
consolecity/
├── src/
│   ├── main.cpp                      # wmain(), input handling, main loop, cleanupexit()
│   ├── platform/
│   │   ├── graphics_backend.h        # Wrapper interface for color mapping & image loading
│   │   └── graphics_backend.cpp      # Sole TU including stb_image.h & colorMapping*.h
│   ├── math/
│   │   ├── geometry.h                # _pos<T>, _size<T>, pixel/cpix, screen-offset helpers
│   │   └── geometry.cpp              # Viewport ratio offset helpers
│   ├── render/
│   │   ├── camera.h                  # Backend-agnostic isometric Camera (mainCamera)
│   │   ├── camera.cpp                # worldToScreen/screenToWorld, zoom-to-center, culling
│   │   ├── target.h                  # draw_target, adv_target, buffer_target, retained_target
│   │   ├── target.cpp                # Target blitting, allocation, retained target cache/pruning
│   │   ├── sprite.h                  # pixel_image, atlas, atlas_fragment, sprite & overlays
│   │   └── sprite.cpp                # Image composition, sprite drawing, global sprite instances
│   ├── world/
│   │   ├── tile_data.h               # EVENT/FLAG enums, tilePartial bitfields, network_summary
│   │   ├── entities.h                # piece, tileComplete, tileEvent, registry, tile/plop hierarchy
│   │   ├── entities.cpp              # Entity behaviors, O(1) registry, prototypes & selector
│   │   ├── game.h                    # util loops, _game controller, balanceNetworks() template
│   │   └── game.cpp                  # World init/place/destroy/events, iterative BFS walk_network()
│   └── ui/
│       ├── display.h                 # Rendering & HUD entry points
│       └── display.cpp               # displayTileMap, displayStats, displayInfo, displayDate, etc.
├── tests/
│   ├── unit_tests.cpp                # Headless unit tests (geometry, bitfields, lifecycle, networks)
│   └── mocks/                        # Mock headers for advancedConsole.h, colorMapping*.h, stb_image.h
├── docs/
│   ├── ARCHITECTURE.md               # This document
│   └── PLAN.md                       # Phased roadmap on dev
├── Makefile                          # Primary build/test entry point (all, debug, palette, test, clean)
├── CMakeLists.txt                    # CMake 3.16+ & CTest build definition
├── command.sh                        # Convenience wrapper calling make
├── .editorconfig                     # LF line endings, UTF-8, indentation conventions
├── AGENTS.md                         # AI agent guide
├── textures.png / textures.xcf       # 256×256 RGBA sprite atlas (16×16 cells of 16×16 px)
├── palette.csv                       # Character/color mapping table (used with -DTEST_MAPPING)
├── City.txt                          # Simulation & multi-network design specification (255 lines)
├── README.md                         # Repo overview & screenshots
├── Screenshot from *.png             # Historical screenshots (2022–2024)
├── external/
│   ├── console/                      # Git submodule (https://github.com/MrDoritos/console)
│   └── imgcat/                       # Git submodule (https://github.com/MrDoritos/imgcat)
├── .gitmodules                       # Submodule tracking for external/console & external/imgcat
├── .gitignore                        # Ignores build/, binaries, logs, profiling, .old/, .vscode/
└── .old/                             # [gitignored] Legacy prototypes (reference only)
```

### Git Submodules (`external/`)
`external/console` and `external/imgcat` are retained as upstream legacy display/input submodules (with `Makefile`/`CMakeLists.txt` fallback to `../console` and `../imgcat`):

| Submodule Path | Consumed Symbols |
| --- | --- |
| `external/console/advancedConsole.h` | `adv::width`, `adv::height`, `adv::write(...)`, `adv::line(...)`, `adv::clear()`, `adv::draw()`, `adv::waitForReadyFrame()`, `adv::isNewSize()`, `adv::error(...)`, `adv::setThreadState(...)`, `adv::setThreadSafety(...)`, `adv::_advancedConsoleDestruct()`, `console::readKeyAsync()`, `color_t`, `HASKEY`, `VK_ESCAPE`, `VK_LEFT`/`RIGHT`/`UP`/`DOWN`, `F*`/`B*` color masks, `wmain()` entry hook |
| `external/console/advancedConsole.cpp` | Compiled via `Makefile` / `CMakeLists.txt` |
| `external/console/console.linux.cpp` | Compiled via `Makefile` / `CMakeLists.txt`; links `-lncursesw -lpthread` |
| `external/imgcat/colorMappingDitherFast.h` | Default color mapper (included only in `src/platform/graphics_backend.cpp`): `colormapper_init_table()`, `getDitherColored(r, g, b, &ch, &co)` |
| `external/imgcat/colorMappingPalette.h` | Alternate mapper under `-DTEST_MAPPING` (loads `palette.csv`) |
| `external/imgcat/third_party/stb_image.h` | `stbi_load(...)`, `stbi_image_free(...)` (enabled via `#define STB_IMAGE_IMPLEMENTATION` in `src/platform/graphics_backend.cpp`) |

---

## 2. Subsystem Breakdown

### 2.1 Geometry & Camera (`src/math/geometry.h/.cpp`, `src/render/camera.h/.cpp`)
- **`_pos<T>`** (`posi`, `posf`): 2D vector with `operator+`/`-`, `add`/`sub`, `vecop`, cardinal helpers (`north`/`south`/`east`/`west`), `dist`/`distsq`, and `.with(...)` promotions to `_size<T>`.
- **`_size<T>`** (`sizei`, `sizef`): Subclass of `_pos<T>` adding `width`/`height`, half-open containment (`contains(_pos)`, `contains(_size)`), full AABB `overlaps(_size)`, `center`, `end`, `area`, and flat-index `get(relX, relY)`.
- **Character/Pixel Types**:
  - `pixel` (`_pixel<uint8_t>`): `{r, g, b, a}` RGBA pixel.
  - `cpix` (`_cc<wchar_t, color_t, color_t>`): Composed terminal cell `{ch, co, a}`.
- **`Camera` (`mainCamera`)**:
  - Stores world focal `target`, clamped `zoom` (`[1, 24]`), `cellAspect` (`2.0f` for terminal cells; `1.0f` for future pixel/OpenGL targets), and active `viewport`.
  - Exact invertible `worldToScreen` ↔ `screenToWorld` projection, zoom-to-center stability, scale-aware `panScreenSteps()`, map bounds clamping, `std::floor` seam-free tile rects, and tall-sprite-aware `visibleTileBounds()` frustum culling.

### 2.2 Rendering & Sprite Pipeline (`src/render/`)

```text
textures.png
   └─► getMainAtlas() / mainAtlas (atlas : pixel_image : image : sample_source, dimension)
         ├─ textureData (RGBA bytes via gfx::loadImageFile / stbi_load)
         └─ composedData (pre-dithered cpix[] via gfx::ditherColor)
               └─► atlas_fragment ─► sprite ─┬─► sprite_overlay ─► random_overlay
                                             └─► simple_connecting_sprite (base + 4 flipped overlays)
                                                       │
                                                       ▼
draw_target (dimension)
   ├─► adv_target (immediateTarget → adv::write; dynamic overlays & HUD)
   └─► buffer_target (mainTarget → cpix[] offscreen world buffer; resizes on terminal resize)
         └─► retained_target (per-sprite cached cpix[], pruned via prune_unused_retained_targets())
```

- **`mainAtlas(16)`** slices the 256×256 `textures.png` into 16×16-pixel units.
- **Layered Display**: `displayTileMap()` renders static world terrain/plops into `mainTarget` (`buffer_target`) when `graphicsUpdate` is dirty, prunes unused `retained_target` entries, and blits `mainTarget` onto `immediateTarget`. Dynamic overlays (`tileSelector`, stats, date, debug info) render onto `immediateTarget` so they never ghost into the retained world buffer.

### 2.3 World State & Tile Data Layout (`src/world/tile_data.h`)
- **Map Storage**: Global heap array `tilePartial *tileMap` sized `tileMapWidth * tileMapHeight` (100×100 = 10,000 tiles).
- **`tilePartial`**:
  - `uint8_t id`: Base terrain tile ID in `registry` (e.g. `grass_tile`).
  - `uint32_t plopId`: Separate 32-bit registry ID (no longer overlaps `data.a[4..7]`).
  - `union { uint8_t a[8]; uint64_t b; uint32_t c[2]; } data`:
    - `data.a[0]`: bits 0–3 connections; bits 4–5 underground flags (`UNDERGROUND_WATER_PIPE = 1`, `UNDERGROUND_SUBWAY = 2`).
    - `data.a[1]`: bit 0 power; bit 1 water; bits 2–3 facing; bit 4 road.
    - `data.a[2]`: water pipe connection bits.
    - `data.a[3]`: bit 6 `isPlop`; bit 7 `constructed` (zone).
    - `data.a[4]`: bit 0 master; bits 1–3 construction animation (0–7); bits 4–7 building ID (0–15).
    - `data.a[5]`: inhabitants / jobs.
- **Composite Handles (`src/world/entities.h`)**:
  - `piece`: `{ tileBase *parent; sizei size; }` with lexicographical strict-weak-ordering `operator<`.
  - `tileComplete : piece`: adds `tilePartial *partial` and `plop *plop_instance` resolved via `getComplete(x, y)`.
  - `tileEvent : tileComplete`: adds `events` bitmask (`PLACE`, `DESTROY`, `UPDATE`, `RANDOM`, `NETWORK`) and `flags` bitmask (`FORCE`, `TICK`, `WATER`, `POWER`, `POLLUTION`, `CRIME`, `HEALTH`, `EDUCATION`, `TRAFFIC`, `WEALTH`, `SILENT`).

### 2.4 Entity Hierarchy & Registry (`src/world/entities.h/.cpp`)
```text
tileEventHandler
  └─► tileBase
        ├─► tile (singleton: clone() returns this, free() is no-op)
        │     ├─► tileable (4-neighbor connecting sprite)
        │     │     └─► _water_pipe_tile (underground pipe overlay)
        │     ├─► _dirt_tile (water-view terrain renderer)
        │     └─► selector (blinking placement cursor & preview)
        └─► plop (instanced: clone() allocates & registers new object)
              ├─► plop_connecting (pool)
              ├─► traffic_plop (road, street; connects across shared typeId)
              └─► network_provider_plop (owns network_provider with water & power values)
```
- **`instance_registry registry`**: Maintains `instances`, `placeable`, and an `std::unordered_map<int, tileBase *> instanceById` for $O(1)$ ID resolution.

### 2.5 Simulation, Networks & Game Loop (`src/world/game.h/.cpp`, `src/main.cpp`)
- **Frame Loop (`wmain()`)**:
  1. `console::readKeyAsync()` handles quit, placement controls, camera/view toggles with unified `graphicsUpdate` dirty tracking.
  2. `display()` renders map edges, world buffer, selector preview on `immediateTarget`, optional stats/RCI HUD, date, and optional debug info.
  3. `adv::waitForReadyFrame()`, draws FPS/frametime banner, calls `adv::draw()`.
  4. **Random ticks**: Fires `onRandomEvent` on 1% of map tiles (`100` random tiles per frame) and `water_pipe_tile.onUpdateEvent` if a pipe is present.
  5. **Calendar clock**: Increments `microday` each frame; every 31 frames advances `day`; every 31 days advances `month`.
  6. **Monthly schedule** (`microday == 0`):
     - `day == 1`: Reserved for road connection pass.
     - `day == 2`: R/C/I capacity & demand placeholder.
     - `day == 3`: Calls `balanceNetworks(WATER, isWaterNetwork)` — ticks providers, clears/updates tile `hasWater()` flags, walks pipe components with iterative BFS, balances supply/demand, and marks `graphicsUpdate = true`.

---

## 3. Remaining Technical Debt & Next Focus Areas

Phase 1 (critical bug fixes & UB removal) and Phase 2 (build system, `src/` modularization, $O(1)$ registry, headless unit tests) are complete. Remaining work tracked in [docs/PLAN.md](docs/PLAN.md):

1. **Retained Mode Optimization (Phase 3)**: `plop`, `tileable`, and `_dirt_tile` still draw directly per frame when the world buffer redraws rather than sharing sprite-level caching; `centerDisplay()` math can be simplified further; `sprite::draw()` still retains an unused `atlasXYWH` parameter for backwards signature compatibility.
2. **Real-Time Clock & Multi-Network Simulation (Phase 4)**: `microday` is still frame-counted rather than delta-time accumulated; only `WATER` is wired into `balanceNetworks()` (`POWER`, `ROAD`/`TRAFFIC`, and radius services from [City.txt](City.txt) remain to be implemented); warning icons (`no_water_sprite`, `no_road_sprite`) are not yet rendered above underserved plops.
3. **Gameplay & UI (Phase 5)**: R/C/I zoning, growth/construction stages, treasury/budget, save/load serialization, and status bar / tool category UI remain to be implemented.
