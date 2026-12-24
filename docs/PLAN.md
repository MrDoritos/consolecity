# Development Plan (`dev` Branch)

A phased roadmap for stabilizing, refactoring, and expanding **ConsoleCity** (`TTY CITY`) on the `dev` branch.

### Guiding Principles
1. **Keep external dependencies external**: Do not vendor `../console` or `../imgcat` into this repository. Keep default relative paths working while allowing path overrides via build configuration.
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

## Phase 3 — Rendering Pipeline & Retained Mode Polish (Partially Complete)

Completed during Phase 1/2 stabilization:
- [x] Separated world buffer (`mainTarget`) from dynamic overlays (`tileSelector` renders to `immediateTarget`).
- [x] Initialized `retained_target` flags (`persistent`, `render`) and added `prune_unused_retained_targets()` eviction.
- [x] Added automatic terminal resize detection and `mainTarget->allocate(screenSize)` reallocation in `displayTileMap()`.
- [x] Fixed `sprite::setAtlas()` pixel-area/dimension recalculation and `pixel_image::overlay()` alpha handling.

Remaining in Phase 3:
- [ ] **Evaluate & unify retained caching across entity types**: Extend or benchmark cached tile rendering across `tileable`, `plop`, and `_dirt_tile` vs direct draw into `mainTarget`.
- [ ] **Clean up `sprite::draw()` signature**: Remove unused `atlasXYWH` parameter across callers.
- [ ] **Camera & viewport polish**: Simplify `centerDisplay()` math so multi-tile selections frame accurately at every zoom `scale`; document `palette.csv` customization.

---

## Phase 4 — Core Simulation & Utility Networks (`City.txt`)

Completed during Phase 1 stabilization:
- [x] Fixed `network_value::give()` leftover semantics and `balanceNetworks()` provider take ratio math.
- [x] Rewrote `walk_network()` as iterative BFS with `std::unordered_set` visited tracking.
- [x] Restored tile water coverage flags (`tilePartial::setWater`) and removed dead `case -1:` code.

Remaining in Phase 4:
- [ ] **Real-time simulation clock**:
  - Replace frame-counted `microday++ > 30` with a delta-time accumulator (`elapsedTimef`), adding pause (`space`) and simulation speed controls (`1x`, `2x`, `3x`).
- [ ] **Expand utility network engine (per [City.txt](City.txt))**:
  - Support distinct network distribution modes:
    - **Power** (even distribution across grid; producers match demand up to `production_max`, using `storage` on overflow/deficit).
    - **Water** (first-come-first-serve via pipe network; depends on power supply).
    - **Road / Traffic** (road-distance connectivity check for buildings & services).
    - **Radius Fields** (pollution, crime, health, education, land value).
  - Run networks in dependency order (`Power` → `Water` → `Gas` → `Population/Jobs` → `Traffic`).
  - Expand `network_value` fields (`production`, `production_max`, `consumption`, `consumption_min/max`, `storage`, `storage_max`, `available`).
  - Display status icons (`no_water_sprite`, `no_road_sprite`) above underserved buildings.

---

## Phase 5 — Gameplay Loop, Persistence & UX

- [ ] **Zoning & Growth**:
  - Implement Residential, Commercial, and Industrial zones (`ZONING_*`) with Low/Medium/High density tiers.
  - Re-enable R/C/I capacity/job aggregation and demand drivers influenced by utilities, traffic, land value, crime, health, and education.
  - Implement random-tick construction & building level progression using `textures.png` building sprites.
- [ ] **City Economy & Budget**:
  - Add city treasury, build/demolish costs, tax revenue, and monthly upkeep (`network_provider::monthlyCost` and `funding` efficiency scaling).
- [ ] **Save / Load Cities**:
  - Versioned map serialization format saving map dimensions, terrain tiles, underground infrastructure, plop instances, calendar date, and treasury.
- [ ] **Terminal UI Enhancements**:
  - Bottom status bar showing active tool name, footprint size, cost, treasury, population, date, and simulation speed.
  - Toggleable help overlay (`h` / `?`) listing all keybindings.
  - Tool categories (Terrain, Roads, Water, Power, Zones, Civics, Bulldoze) instead of a flat linear `1`/`2` cycle.
