# ConsoleCity Architecture & Codebase Analysis

Snapshot of the `consolecity` codebase on branch `dev` through Phase 5 (Milestones 5.1–5.4: Zoning, Growth, Economy, Civics, Terminal UI & `.city` Persistence).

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
│   │   ├── sprite.h                  # pixel_image, atlas, sprite, procedural_sprite placeholders
│   │   └── sprite.cpp                # Image composition, placeholder generation, sprite instances
│   ├── sim/
│   │   ├── sim_clock.h/.cpp          # Real-time delta-time SimClock (pause, 1x/2x/4x, Y/M/D)
│   │   ├── utility.h                 # Value-typed ResourcePort, ServiceEmitter, UtilityNode
│   │   ├── building_profile.h        # Value-typed BuildingProfile + Phase 6 stochastic trait hooks
│   │   ├── economy.h/.cpp            # EconomyMode (Sandbox/Minimal/FullFinance), taxes, funding, bonds
│   │   ├── zone_growth.h/.cpp        # ZonedBuildingDef catalog, lot growth/consolidation/RCI loop
│   │   └── simulation.h/.cpp         # Simulation, CityStats, ServiceFieldGrid, network solvers
│   ├── world/
│   │   ├── tile_data.h               # EVENT/FLAG enums, OverlayView, ZoneType/Density, tilePartial
│   │   ├── entities.h                # piece, tileComplete, tileEvent, registry, tile/zone/plop hierarchy
│   │   ├── entities.cpp              # Entity behaviors, O(1) registry, prototypes, zone_tile & selector
│   │   ├── game.h                    # util loops, _game controller
│   │   ├── game.cpp                  # World init/place/destroy/events, starter city layout
│   │   ├── zoning.h                  # ZonePlacementPlan & road-facing solver interface
│   │   ├── zoning.cpp                # Auto-street generation (w/h >= 5) & road-facing logic
│   │   ├── save_load.h               # Versioned .city save/load & saves/ browser interface
│   │   └── save_load.cpp             # RLE tile & canonical plop/profile text serializer
│   └── ui/
│       ├── ui_state.h/.cpp           # Categorized toolbar, persistent HUD, menu mouse hitboxes & panels
│       ├── display.h                 # Rendering & HUD entry points
│       └── display.cpp               # Multi-overlay displayTileMap, displayWarnings, stats/info overlays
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
  └─► tileBase (id, typeId, name)
        ├─► tile (singleton: clone() returns this, free() is no-op)
        │     ├─► tileable (4-neighbor connecting sprite)
        │     │     └─► _water_pipe_tile (underground pipe overlay)
        │     ├─► _dirt_tile (water-view terrain renderer)
        │     └─► selector (blinking placement cursor & preview)
        └─► plop (instanced; embeds value-typed UtilityNode)
              ├─► plop_connecting (pool)
              └─► traffic_plop (road, street; connects across shared typeId)
```
- **`instance_registry registry`**: Maintains `instances`, `placeable`, and an `std::unordered_map<int, tileBase *> instanceById` for $O(1)$ ID resolution.

### 2.5 Simulation, Utility Networks & Game Loop (`src/sim/`, `src/main.cpp`)
- **Value-Typed Utilities (`src/sim/utility.h`)**:
  - `ResourcePort`: `productionMax`, `production`, `consumption`, `consumptionMin`, `storage`, `storageMax`, `available`, `sharesWithNetwork`.
  - `UtilityNode`: Embedded directly in `plop` (no raw pointer heap ownership), holding per-utility `ResourcePort`s (`Power`, `Water`, `Gas`), conductivity/dependency flags (`conductsPower`, `requiresPowerForWater`, `requiresRoad`), `ServiceEmitter` radial sources, and live status flags (`powered`, `watered`, `roadConnected`).
- **Ordered Simulation Pipeline (`Simulation::runFullUpdate()`)**:
  1. `updateRoadConnectivity()`: Marks tiles within Manhattan distance 2 of roads/streets and evaluates building `roadConnected`.
  2. `updatePowerNetworks()`: SimCity-style hybrid grid — iterative BFS over contiguous power-conducting plops plus radius-5 pylon-to-pylon transmission hops (`powerTransmitRadius`, with overhead link lines rendered in `Power` overlay) using **even distribution** and storage buffering.
  3. `updateWaterNetworks()`: Iterative BFS over `UNDERGROUND_WATER_PIPE` components; pumps with `requiresPowerForWater` scale output by `powerRatio`; distributes **first-come-first-serve** sorted by distance from producers, updates `tilePartial::setWater()` coverage radius.
  4. `updateServiceFields()`: Evaluates radial `Pollution`, `Crime`, `Health`, `Education`, and `LandValue` into `ServiceFieldGrid` (scaling civic emitters for Police Station, Fire Station, Clinic, School, and Park by department funding and utility readiness, applying dry-tile fire hazard penalties mitigated by Fire Station coverage) and updates live `CityStats`.
  5. `EconomyState` (`src/sim/economy.h/.cpp`): Supports `EconomyMode::Sandbox` (default, free builds), `Minimal` (cash + build/demolish costs + taxes + upkeep), and `FullFinance` (+ per-R/C/I tax rates, department funding sliders `0..1.5`, municipal bonds/loans, and bankruptcy/bailout). Monthly ticks compute `MonthlyLedger`, apply tax-rate demand modifiers to R/C/I growth, and scale department effectiveness.
- **Overlays & Status Icons (`src/ui/display.cpp`)**:
  - `OverlayView` (`u` key) cycles `Normal` → `Water` → `Power` → `Services` using procedural placeholder sprites (`power_plant_sprite`, powered/unpowered and service-heat diamonds).
  - `displayWarnings()` renders pulsing `no_power_sprite` `(7, 0)`, `no_water_sprite` `(6, 0)`, and `no_road_sprite` `(6, 1)` icons above underserved buildings in `Normal` view.
- **Terminal UI, Categorized Toolbar, Menu Mouse & Panels (`src/ui/ui_state.h/.cpp`)**:
  - `UiState` manages 7 tool categories (`Zones`, `Roads`, `Power`, `Water`, `Civics`, `Terrain`, `Bulldoze`), persistent compact Top HUD (row 0) and 2-row Bottom Toolbar, transient status toasts, and 5 interactive panels (`Query`, `Budget`, `Help`, `GameMenu`, `SaveLoad`).
  - Interactive UI widgets register per-frame `UiHitbox` regions routed through a single `executeAction()` dispatcher shared with keyboard input (100% keyboard parity). Opt-in `ncurses` `mousemask` + `KEY_MOUSE` handling lives solely in `src/main.cpp` (zero edits to `external/console`), and clicks outside UI hitboxes are ignored so map placement stays strictly keyboard-driven.
- **Versioned `.city` Save / Load Persistence (`src/world/save_load.h/.cpp`)**:
  - Serializes `format_version=1`, `[meta]`, `[clock]`, `[camera]`, `[economy]` (mode, treasury, taxes, funding, loans), `[tiles]` (RLE-compressed terrain/zone/density/underground tokens), and `[plops]` (canonical string keys decoupled from runtime `registry` IDs, plus full `BuildingProfile` & Phase 6 stochastic fields).
  - Loads into an intermediate validated `ParsedCity` before mutating live world state (corrupt files never wipe the active city) and ignores unknown future sections/keys for forward compatibility. `F5`/`F9` quick-save/load and the Game Menu `Save / Load City` browser manage `saves/*.city`.
- **Frame Loop (`src/main.cpp`)**:
  - Monotonic `std::chrono::steady_clock` delta time drives `simulation.update(dtSeconds)` (`SimClock`: `Space` pause, `-`/`=` speed `1x`/`2x`/`4x`, `k` skip month). Placing/destroying triggers an immediate `simulation.runFullUpdate()` for instant visual feedback.

---

## 3. Remaining Technical Debt & Next Focus Areas

Phases 1–5 (including Milestones 5.1–5.4) are complete. Remaining work tracked in [docs/PLAN.md](docs/PLAN.md) and [docs/DESIGN.md](docs/DESIGN.md):

1. **Stochastic Society & Commodity Graph (Phase 6)**: Per-building stochastic citizen/firm distributions, corporate competition, and full `City.txt` commodity production & regional market.
2. **Future Art & Multi-Backend Polish**: Replace procedural placeholder sprites once dedicated `textures.png` art is ready; optional future `IRenderer`/OpenGL backend once gameplay loops mature.
