# AGENTS.md — ConsoleCity (`TTY CITY`)

Guidance for AI coding agents working on this repository.

## Project Overview

**ConsoleCity** (`TTY CITY`) is an isometric, SimCity-inspired terminal city builder written in C++17 for Linux. It renders a 100×100 tile world using 16×16 pixel sprites sampled from a PNG atlas (`textures.png`), dithered into colored terminal characters via `ncursesw`.

- **Active development branch:** `dev`
- **Primary language:** C++17 (`g++` on Linux)
- **Design notes:** See [City.txt](City.txt) for the author's simulation vision (utility networks, resources, zoning, and distribution models).
- **Deep-dive docs:**
  - [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Project layout, subsystem breakdown, data layouts, and remaining technical debt.
  - [docs/PLAN.md](docs/PLAN.md) — Phased roadmap for ongoing rendering, simulation, and gameplay work on `dev`.
  - [docs/DESIGN.md](docs/DESIGN.md) — Unified Phase 5 & Phase 6 design blueprint (emphasizing modular adaptability to future changes).

---

## Repository Layout

### Tracked Source & Build Files
| Path | Role |
| --- | --- |
| `src/platform/graphics_backend.h/.cpp` | Sole translation unit including `stb_image.h` (`STB_IMAGE_IMPLEMENTATION`) and `colorMappingDitherFast.h` / `colorMappingPalette.h`. |
| `src/math/geometry.h/.cpp` | 2D geometry templates (`_pos<T>`, `_size<T>`), `pixel`/`cpix`, and screen-offset helpers. |
| `src/render/camera.h/.cpp` | Backend-agnostic isometric `Camera` (`mainCamera`): `worldToScreen`/`screenToWorld`, zoom-to-center, scale-aware panning, map clamping, and frustum culling. |
| `src/render/target.h/.cpp` | Draw targets (`draw_target`, `adv_target`, `buffer_target`, `retained_target`) and retained target cache/pruning. |
| `src/render/sprite.h/.cpp` | `pixel_image`, `atlas` (`getMainAtlas()`), `sprite`, `procedural_sprite` placeholders (`initPlaceholderSprites()`), `simple_connecting_sprite`, and sprite instances. |
| `src/sim/sim_clock.h/.cpp` | Real-time delta-time `SimClock` (`1x`/`2x`/`4x`/paused, `year`/`month`/`day`, `skipMonth()`). |
| `src/sim/utility.h` | Value-typed `ResourcePort`, `ServiceEmitter`, and `UtilityNode` (replaces legacy raw-pointer network classes). |
| `src/sim/building_profile.h` | Value-typed `BuildingProfile` (zone tier, construction, abandonment, capacity/occupants, and Phase 6 stochastic trait hooks). |
| `src/sim/economy.h/.cpp` | `EconomyMode` (`Sandbox`, `Minimal`, `FullFinance`), `BudgetDept`, `BondLoan`, `MonthlyLedger`, and `EconomyState` (treasury, R/C/I taxes, department funding, bonds, bankruptcy/bailout). |
| `src/sim/zone_growth.h/.cpp` | Swappable `ZonedBuildingDef` catalog, probabilistic lot spawning, Med/High `2×1`/`2×2` consolidation, construction progression, abandonment/recovery, and R/C/I demand feedback. |
| `src/sim/simulation.h/.cpp` | `Simulation` (`simulation`), `CityStats`, `ServiceFieldGrid`, and dependency-ordered passes (`Road` → `Power` → `Water` → `Services` → `RCI`). |
| `src/world/tile_data.h` | `EVENT`/`FLAG` enums, `OverlayView` (`Normal`/`Water`/`Power`/`Services`), and `tilePartial` cell state. |
| `src/world/entities.h/.cpp` | `piece`, `tileComplete`, `tileEvent`, `instance_registry` ($O(1)$ ID map), `tileBase`/`tile`/`plop` hierarchy (with embedded `UtilityNode`), `selector`, and prototypes. |
| `src/world/game.h/.cpp` | `util` loops, `_game` (`init`, `place`, `destroy`, `fireEvent`, `shutdown`), and tile accessors. |
| `src/world/zoning.h/.cpp` | Zone placement planner (`planZonePlacement()` auto-streets on `w/h >= 5`) and road-facing solver (`computeZoneFacing()`, `updateAllZoneFacings()`). |
| `src/world/save_load.h/.cpp` | Versioned human-readable `.city` save/load serializer (RLE tiles, canonical plop keys, zoned building/stochastic profiles, clock, camera, economy) and `saves/` directory helpers. |
| `src/ui/ui_state.h/.cpp` | Categorized toolbar (`Zones`/`Roads`/`Power`/`Water`/`Civics`/`Terrain`/`Bulldoze`), persistent top/bottom HUD, hitbox-based menu/toolbar mouse clicks, and interactive panels (`Query`, `Budget`, `Help`, `GameMenu`). |
| `src/ui/display.h/.cpp` | `displayTileMap()`, `displayWarnings()`, `displayStats()`, `displayInfo()`, `displayEdges()`, and `display()` (delegating HUD/toolbar/panels to `uiState`). |
| `src/main.cpp` | `cleanupexit()` and `wmain()` entry point, input handling, and simulation loop. |
| `tests/unit_tests.cpp` | Headless unit test suite (runs under ASan/UBSan with no TTY or external deps). |
| `tests/mocks/` | Minimal mock headers (`advancedConsole.h`, `colorMapping*.h`, `stb_image.h`) used exclusively by headless tests. |
| `Makefile` | Primary build & test system (`all`, `debug`, `palette`, `test`, `clean`, `help`). |
| `CMakeLists.txt` | CMake 3.16+ build & CTest configuration with configurable `CONSOLE_DIR`/`IMGCAT_DIR`. |
| `command.sh` | Convenience wrapper delegating to `make`. |
| `.editorconfig` | Standard LF line endings, UTF-8, and indentation rules. |
| `textures.png` / `textures.xcf` | 256×256 RGBA sprite atlas (16×16 cells of 16×16 px) and GIMP source. |
| `palette.csv` | Character/color palette definition used when compiling with `-DTEST_MAPPING`. |
| `City.txt` | Author's simulation & multi-network design specification. |
| `README.md` | Brief project description and screenshot links. |
| `Screenshot from *.png` | Historical terminal screenshots. |

### Local / Ignored Directories & Artifacts (Do Not Commit)
- `.old/` — Archived earlier prototypes (`consolecity.cpp`, `consolecity2.cpp`, `network_example.cpp`, old binaries/callgrind dumps). Reference only.
- `.vscode/` — Local editor config/tasks.
- `build/`, `saves/`, `consolecity`, `consolecity_debug`, `consolecity_palette`, `*.o`, `log.txt`, `*.log`, `callgrind.out.*`, `perf.data` — Build, runtime save, log, and profiling outputs.

---

## External Dependencies & Build Rules

### Git Submodules (`external/`)
`consolecity` references two legacy display/input repositories as git submodules:
- **`external/console/`** (`https://github.com/MrDoritos/console`): `advancedConsole.h`, `advancedConsole.cpp`, `console.linux.cpp`
  - Provides terminal graphics/input (`adv::*`, `console::*`, `color_t`, `F*`/`B*` color constants, `HASKEY`, `VK_*`, `adv::isNewSize()`, and `wmain()` entry point).
- **`external/imgcat/`** (`https://github.com/MrDoritos/imgcat`): `colorMappingDitherFast.h` (default), `colorMappingPalette.h` (with `-DTEST_MAPPING`), `third_party/stb_image.h`
  - Provides `colormapper_init_table()`, `getDitherColored(r, g, b, &ch, &co)`, and `stbi_load`/`stbi_image_free`.

**IMPORTANT RULE:** Treat `external/console` and `external/imgcat` as read-only upstream submodules (do not edit files inside `external/`). Both `Makefile` and `CMakeLists.txt` auto-detect `external/` first and fall back to sibling `../console` and `../imgcat`, or accept `CONSOLE_DIR=...` / `IMGCAT_DIR=...` overrides.

### Building & Testing
```bash
# Initialize submodules on a fresh clone
git submodule update --init

# Default release build
make

# Alternate palette.csv color mapper build (-DTEST_MAPPING)
make palette

# Debug build with ASan/UBSan
make debug

# Headless unit tests (runs under ASan/UBSan with no TTY required)
make test

# CMake + CTest equivalent
cmake -S . -B build/cmake
cmake --build build/cmake
ctest --test-dir build/cmake --output-on-failure
```

### Runtime Requirements
- Must be run with the repository root as the working directory so `textures.png` (and `palette.csv` under `TEST_MAPPING`) resolve properly.
- Appends diagnostic logs to `log.txt` in the working directory.
- Requires an interactive terminal supporting `ncursesw` (UTF-8 / wide chars).

---

## Architecture Quick Reference

1. **Entry Point & Loop (`src/main.cpp`)**: `wmain()` initializes `gfx::initColorMapper()`, loads `textures.png` into `mainAtlas`, generates procedural placeholder sprites (`initPlaceholderSprites()`), allocates `immediateTarget` (`adv_target`) and `mainTarget` (`buffer_target`), calls `game.init({0,0,100,100})`, and runs the input → `display()` → `adv::draw()` → random ticks → delta-time `simulation.update(dtSeconds)` loop.
2. **Coordinate System & Camera (`src/render/camera.h`)**:
   - World space is a 100×100 tile grid (`tileMap[y * tileMapWidth + x]`).
   - `mainCamera` stores a world-space focal `target`, clamped `zoom` (`[1, 24]`), `cellAspect` (`2.0f` for terminal cells; `1.0f` for future pixel/OpenGL targets), and `viewport`.
   - `worldToScreen` / `screenToWorld` are exact inverses; zooming keeps `target` pinned to viewport center; `visibleTileBounds()` culls off-screen tiles while padding for tall sprites.
   - `displayTileMap()` iterates visible tiles back-to-front: `x` from `maxX` down to `minX`, `y` from `minY` to `maxY`.
3. **World Data Model (`src/world/`)**:
   - **`tilePartial`**: Per-tile base ID (`uint8_t id`), separate `uint32_t plopId`, and 8-byte `data` union for connections, underground flags, utility bits, building/animation/population fields.
   - **`tileBase` hierarchy**:
     - Singleton tiles (`tile`, `tileable`, `_dirt_tile`, `_water_pipe_tile`, `selector`): `isSingleton() == true`, `clone()` returns `this`.
     - Instanced buildings (`plop`, `plop_connecting`, `traffic_plop`, `network_provider_plop`): `isSingleton() == false`, `clone()` heap-allocates and registers a new instance in `registry`.
   - **`instance_registry registry`**: Tracks instances with an $O(1)$ `instanceById` lookup map and a `placeable` prototype list.
4. **Simulation (`src/sim/`)**:
   - `SimClock` advances `year`/`month`/`day` from real frame `dtSeconds` (`Space` pause, `-`/`=` speed `1x`/`2x`/`4x`, `k` skip month).
   - `Simulation::runFullUpdate()` runs dependency-ordered passes: **Road connectivity** (within 2 tiles) → **Power** (SimCity-style hybrid grid over adjacent plops & power lines, even distribution) → **Water** (underground pipe BFS, power-dependent pumps, FCFS by distance, service radius) → **Services** (funding-scaled civic emitters for Police, Fire, Clinic, School, Park, dry-tile fire hazard mitigation, radial pollution/crime/health/education/land value aggregated into `CityStats`) → **R/C/I Growth & Economy** (`EconomyState` monthly tax revenue, upkeep, bond interest, and tax-rate demand modifiers).
5. **Controls**:
   - Panning & Camera: Arrow keys (or `w`/`a`/`s`/`d` outside Build/Query), `,` (zoom in), `.` (zoom out), `/` (reset zoom to 4), `c` (recenter on selector).
   - Categorized Build Toolbar: `1`–`7` select category (`Zones`, `Roads`, `Power`, `Water`, `Civics`, `Terrain`, `Bulldoze` — press again to cycle tools), `[`/`]` or `Tab` cycle tool in category, `t` cycle zone density (`Low`/`Med`/`High`), `i` toggle build mode, `w`/`a`/`s`/`d` move selector, `W`/`A`/`S`/`D` resize bulk-resizable tools (`Zones`, `Terrain`, `Park`, `Bulldoze`), `z`/`Enter` place (or clear in Bulldoze), `x` quick bulldoze.
   - Panels & Menus: `?` Query tile/building inspector (`w`/`a`/`s`/`d` moves inspection cursor), `b` Budget & Finance panel (taxes, dept funding, bonds, bailout), `h` Help panel, `m`/`Esc` Game Menu (auto-pauses; mode switch, `saves/*.city` browser, new city, quit).
   - Persistence: `F5` Quick Save (`saves/quicksave.city`), `F9` Quick Load, or open `Save / Load City (.city)` from the Game Menu (`saves/` directory browser).
   - Mouse (Menus & Toolbars Only): Left-click works on Top HUD buttons, Bottom Toolbar categories/tools, and inside Panels; map placement stays strictly keyboard-driven (opt-in `ncurses` `mousemask`, zero changes to `external/console`).
   - Simulation & Views: `Space` (pause/resume), `-` / `=` (`+`) speed (`1x`/`2x`/`4x`), `k` skip month, `u` cycle overlays (`Normal` → `Water` → `Power` → `Services`), `j` stats/RCI bars, `o` debug info overlay, `l` plops only, `q` quit.

---

## Key Architectural Invariants for Agents

1. **External Header Isolation**: Keep `stb_image.h`, `colorMappingDitherFast.h`, and `colorMappingPalette.h` included ONLY inside `src/platform/graphics_backend.cpp` to prevent multiple-definition linker errors across translation units.
2. **Static Initialization Safety**: Use `getMainAtlas()` (Meyers' singleton) and avoid copying global `sprite` objects across translation units during static initialization.
3. **Overlay Layering**: Render cached world tiles into `mainTarget` (`buffer_target`) and dynamic overlays (`tileSelector`, HUD, FPS) onto `immediateTarget` (`adv_target`) so overlays never bake into the retained buffer.
4. **Keep `make test` Green**: Any change to `src/` must compile cleanly with `-Wall -Wextra` and pass `make test` under ASan/UBSan.

---

## Agent Workflow Guidelines

- **Follow the roadmap**: Check [docs/PLAN.md](docs/PLAN.md) and prefer small, focused changes aligned with the current phase.
- **Preserve submodule boundaries**: Never modify files inside `external/console` or `external/imgcat`. Update `tests/mocks/` only if new external symbols are consumed.
- **Keep git clean**: Never commit `build/`, compiled binaries (`consolecity*`, `*.o`), `log.txt`, `*.log`, `callgrind.out.*`, or `perf.data`.
- **Update documentation**: When changing architecture, file layout, build commands, controls, or completing plan milestones, update `AGENTS.md`, `docs/ARCHITECTURE.md`, and `docs/PLAN.md` in the same change.
