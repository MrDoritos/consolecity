# Development Plan (`dev` Branch)

A phased roadmap for stabilizing, refactoring, and expanding **ConsoleCity** (`TTY CITY`) on the `dev` branch.

### Guiding Principles
1. **Retain `console` & `imgcat` as git submodules**: Track `external/console` and `external/imgcat` as read-only upstream submodules (with fallback to `../console` / `../imgcat`). Keep the terminal display/input translation simple for now while keeping camera/world abstractions clean enough for future alternative targets (e.g., OpenGL).
2. **Stabilize before scaling**: Fix UB, memory corruption, and broken core invariants before adding simulation features.
3. **Separate simulation from terminal UI**: Decouple world state and network math from `adv::*` / `ncursesw` so simulation logic can be unit-tested headlessly.

---

## Phase 1 — Critical Bug Fixes & Stabilization (Complete)

- [x] **Fix comparator UB**: Replaced `piece::operator<` and `tileComplete::operator<` with strict weak ordering (`std::tie`).
- [x] **Fix `pixel_image` memory management**:
  - Set `stbi = true` in `pixel_image::load()` and `stbi = false` in `blank()`.
  - Reset `textureData = nullptr` in `free_image_data()`.
  - Clamped sampling coordinates in `sampleImage()` / `sampleComposed()`.
  - Initialized `r.a = 255` in `get_cpix()` and `0` in `null_cpix()`.
- [x] **Fix `game.place()` and `game.destroy()` ownership bugs**:
  - `game.place()` writes `c->copyState(tp)` and callers pass prototypes instead of pre-cloning.
  - `game.destroy()` clears every tile across `livePlop->size` and guards against double-free.
  - Fixed `tileBase::stale()` (removed null-`this` UB and plop fallthrough bug).
- [x] **Fix geometry & bitfield bugs**:
  - Fixed `_size::contains(_size)` for half-open bounds, `_size::overlaps(_size)` full AABB test, and `_pos::operator+`/`-`.
  - Fixed `tilePartial::getAnimationProgress()` precedence and added `clearUnderground()` / fixed `setUnderground(0)`.
  - Switched `tilePartial` to fixed-width integer types and separated `plopId` from `data.a[4..7]`.
- [x] **Fix input, HUD, and initialization bugs**:
  - Unified `graphicsUpdate` dirty flagging across placement & global key switches in `wmain()`.
  - Clamped `'W'` shrink logic so selector height stays $\ge 1$.
  - Applied `'z'`/`'x'` water pipe placement/destruction across the entire `tileSelector.selected.size` area.
  - Fixed `displayInfo()` printing `health` (was `environment`) and replaced UB pointer indexing in `displayStats()`.
  - Replaced placement-new `selector` leak with `tileSelector.reset()`, removed duplicate grass-fill pass in `game.init()`, and cleaned up resources + `fclose(logFile)` in `cleanupexit()`.

---

## Phase 2 — Build System, Modularization & Headless Testing (Complete)

- [x] **Added `Makefile` & `CMakeLists.txt` (and updated `command.sh`)**:
  - Configurable `CONSOLE_DIR ?= ../console` and `IMGCAT_DIR ?= ../imgcat`.
  - Targets: `all`, `debug` (ASan/UBSan), `palette` (`-DTEST_MAPPING`), `test` (headless ASan/UBSan unit tests), `clean`, `help`, plus CTest integration in `CMakeLists.txt`.
- [x] **Resolved ODR violations & split monolithic files into `src/`**:
  - Isolated `stb_image.h` and `colorMapping*.h` into `src/platform/graphics_backend.cpp`.
  - Split engine into `src/math/`, `src/render/`, `src/world/`, `src/ui/`, and `src/main.cpp`.
  - Eliminated Static Initialization Order Fiasco via `getMainAtlas()`.
- [x] **Upgraded `instance_registry` lookup from $O(N)$ to $O(1)$**:
  - Added `instanceById` hash map synchronized in `addInstance()` / `removeInstance()`.
- [x] **Added headless unit tests (`tests/unit_tests.cpp` + `tests/mocks/`)**:
  - 7 unit test suites covering geometry, strict weak ordering, `tilePartial` bitfields, image/sprite/retained targets, entity placement/destruction/`stale()`, water pipe/network balancing, and display/resize smoke tests.
- [x] **Normalized line endings**: All `src/` files use LF with `.editorconfig` enforced.

---

## Phase 3 — Rendering Pipeline & Camera Polish (Complete for Terminal Target)

- [x] Separated world buffer (`mainTarget`) from dynamic overlays (`tileSelector`, edges, HUD render onto `immediateTarget`).
- [x] Initialized `retained_target` flags (`persistent`, `render`) and added `prune_unused_retained_targets()` eviction.
- [x] Added automatic terminal resize detection (`adv::isNewSize()` + `mainCamera.setViewport()` + `mainTarget->allocate()`).
- [x] Fixed `sprite::setAtlas()` pixel-area/dimension recalculation and `pixel_image::overlay()` alpha handling.
- [x] Added `external/console` and `external/imgcat` git submodules with auto-detection in `Makefile` and `CMakeLists.txt`.
- [x] Introduced backend-agnostic `Camera` (`src/render/camera.h/.cpp`):
  - Exact invertible `worldToScreen` ↔ `screenToWorld` projection supporting configurable `cellAspect` (`2.0` TTY / `1.0` future OpenGL).
  - Zoom-to-center (`target` stays pinned to viewport center across zoom changes) with clamped zoom `[1, 24]`.
  - Scale-aware panning, map bounds clamping, `c` recenter hotkey, and selector map clamping.
  - `std::floor` tile rect snapping (no 0-crossing seams), tall-sprite-aware frustum culling (`visibleTileBounds()`), and fixed `displayEdges()` border layering.

Deferred for far-future multi-backend work (e.g., OpenGL target):
- [ ] Optional `IRenderer` / `IInput` abstraction layer once simulation and gameplay loops are mature.
- [ ] Evaluate unified retained caching across `tileable`/`plop` and remove legacy `atlasXYWH` parameter from `sprite::draw()`.

---

## Phase 4 — Core Simulation & Utility Networks (`City.txt`) (Complete)

- [x] **Cleaned up legacy simulation code**: Replaced raw-pointer `network_provider`/`network_value`/`network_provider_plop`, template `balanceNetworks()`, and scattered globals with `src/sim/` (`SimClock`, `ResourcePort`, `UtilityNode`, `CityStats`, `ServiceFieldGrid`, `Simulation`).
- [x] **Real-time simulation clock (`src/sim/sim_clock.h/.cpp`)**:
  - Replaced frame-counted `microday` with monotonic delta-time accumulator (`SimClock`), adding pause (`Space`), speed stepping (`-`/`=` for `1x`/`2x`/`4x`), and `k` (skip month), displayed beside `Y/M/D`.
- [x] **Multi-network utility engine (`src/sim/simulation.h/.cpp`)**:
  - **Road connectivity**: Marks road access within 2 tiles of roads/streets and tracks building `roadConnected`.
  - **Power** (SimCity-style hybrid grid): Conducts across adjacent plops and transmits wirelessly across `power_line_plop` pylons within radius 5 (using `textures.png` `(5,4)` + overhead links in Power view) from `power_plant_plop` (true 2×3 isometric placeholder) with **even distribution** and storage buffering.
  - **Water** (FCFS via underground pipes): Iterative BFS over `UNDERGROUND_WATER_PIPE`; pumps with `requiresPowerForWater` scale output by `powerRatio` (stopping when unpowered); serves consumers **first-come-first-serve** by distance and updates `setWater()` radius.
  - **Radial service fields (`ServiceFieldGrid`)**: Per-tile `Pollution`, `Crime`, `Health`, `Education`, and `LandValue` with radial falloff aggregated into live `CityStats` (`j` overlay).
- [x] **Warning icons & multi-mode overlays**:
  - Floating pulsing `no_power_sprite` `(7,0)`, `no_water_sprite` `(6,0)`, and `no_road_sprite` `(6,1)` icons above underserved buildings in Normal view.
  - `u` cycles `Normal` → `Water` → `Power` → `Services` with procedural placeholder tiles, plus active tool name/size banner in placement mode.
- [x] **Headless unit test coverage**: Added tests for `SimClock`, Power→Water dependency, FCFS water shortage, road access, radial service fields, and all 4 overlay views (10/10 passing under ASan/UBSan).

---

## Phase 5 — Gameplay Loop, Persistence & UX

- [ ] **Zoning & Growth**:
  - [x] Residential (green), Commercial (blue), and Industrial (yellow/amber) zone tools with Low/Medium/High density (`3` key), color-masked from `textures.png` `(2,2)` edge, `(3,2)` facing arrow, and `(3,3)` diamond fill + density patterns and centered `L`/`M`/`H` labels.
  - [x] Automatic road-facing orientation (`updateAllZoneFacings()`) and SimCity-style auto-generated streets on expanded zone selections (`w >= 5 || h >= 5`) with live selector preview.
  - [ ] Re-enable R/C/I capacity/job aggregation and demand drivers influenced by utilities, traffic, land value, crime, health, and education.
  - [ ] Implement random-tick construction & building level progression using `textures.png` building sprites.
- [ ] **City Economy & Budget**:
  - Add city treasury, build/demolish costs, tax revenue, and monthly upkeep (`network_provider::monthlyCost` and `funding` efficiency scaling).
- [ ] **Save / Load Cities**:
  - Versioned map serialization format saving map dimensions, terrain tiles, underground infrastructure, plop instances, calendar date, and treasury.
- [ ] **Terminal UI Enhancements**:
  - Bottom status bar showing active tool name, footprint size, cost, treasury, population, date, and simulation speed.
  - Toggleable help overlay (`h` / `?`) listing all keybindings.
  - Tool categories (Terrain, Roads, Water, Power, Zones, Civics, Bulldoze) instead of a flat linear `1`/`2` cycle.
  - Keyboard drag-and-drop line placement for linear infrastructure (roads, power lines, water pipes).
