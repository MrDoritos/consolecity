# Development Plan (`dev` Branch)

A phased roadmap for stabilizing, refactoring, and expanding **ConsoleCity** (`TTY CITY`) on the `dev` branch. See [docs/DESIGN.md](DESIGN.md) for the full Phase 5 & Phase 6 architecture blueprint.

### Guiding Principles
1. **Adaptable to future changes**: Every system, data layout, save format, sprite mapping, and simulation rule is designed to remain modular and adaptable to future upgrades (new art, alternative renderers like OpenGL, stochastic society/commodity rules, new game modes) without locking the architecture in.
2. **Retain `console` & `imgcat` as git submodules**: Track `external/console` and `external/imgcat` as read-only upstream submodules (with fallback to `../console` / `../imgcat`). Keep terminal display/input translation simple while keeping camera/world abstractions clean.
3. **Separate simulation from terminal UI**: Decouple world state and simulation math from `adv::*` / `ncursesw` so logic stays headlessly unit-testable under ASan/UBSan.

---

## Phase 1 — Critical Bug Fixes & Stabilization (Complete)

- [x] Fixed `piece`/`tileComplete` comparator UB, `pixel_image` `stbi` allocator mismatch & coordinate clamping, `game.place()`/`destroy()` ownership & multi-tile cleanup, `tileBase::stale()`, `_size::contains`/`overlaps`, `tilePartial` fixed-width types & `plopId` separation, underground pipe clearing, and input/HUD bugs.

## Phase 2 — Build System, Modularization & Headless Testing (Complete)

- [x] Added `Makefile`, `CMakeLists.txt` (CTest), `.editorconfig`, `src/` modular layout, `graphics_backend.cpp` external header isolation, $O(1)$ `instance_registry`, and headless `tests/unit_tests.cpp` + `tests/mocks/`.

## Phase 3 — Rendering Pipeline & Camera Polish (Complete for Terminal Target)

- [x] Layered world buffer (`mainTarget`) vs dynamic overlays (`immediateTarget`), retained target lifecycle/pruning, terminal resize handling (`adv::isNewSize()`), `external/console` & `external/imgcat` submodules, and backend-agnostic `Camera` (`worldToScreen`/`screenToWorld`, zoom-to-center, scale-aware pan, map clamping, tall-sprite frustum culling).

## Phase 4 — Core Simulation & Utility Networks (`City.txt`) (Complete)

- [x] Replaced legacy raw-pointer network classes with `src/sim/` (`SimClock`, `ResourcePort`/`UtilityNode`, `CityStats`, `ServiceFieldGrid`, `Simulation`).
- [x] Implemented dependency-ordered `Road → Power (hybrid + radius-5 pylon links) → Water (power-dependent FCFS) → Services` pipeline, pulsing `no_power`/`no_water`/`no_road` icons, multi-mode `OverlayView` (`u`), and `2×3` isometric power plant placeholder.

---

## Phase 5 — Gameplay Loop, Economy, UI & Persistence (Complete)

Detailed specification in [docs/DESIGN.md](DESIGN.md).

### Milestone 5.1 — Zone Growth, Consolidation & Stochastic Foundation (Complete)
- [x] R/C/I zone tools (`Residential`, `Commercial`, `Industrial`) with `Low`/`Med`/`High` density (`3` key), color-masked sprites from `textures.png` `(2,2)`/`(3,2)`/`(3,3)` + patterns & `L`/`M`/`H` labels, automatic road facing, SimCity-style auto-streets (`w/h >= 5`), 4-way anchored `W`/`A`/`S`/`D` expand, and zone-switch size preservation.
- [x] Value-typed `BuildingProfile` (forward-compatible with Phase 6 stochastic distributions) and swappable `ZonedBuildingDef` catalog with true-isometric R/C/I + construction + abandoned placeholder sprites.
- [x] Extended powered-grid reach to nearby empty zoned tiles and 1-tile street crossings so newly zoned neighborhoods ignite and conduct organically.
- [x] Probabilistic lot spawning, construction stage progression (`animationProgress`), Med/High consolidation into `2×1` and `2×2` buildings, utility-gated growth (Low Res/Ind: Road+Power; Med/High & all Com: Road+Power+Water), and probabilistic abandonment/recovery softened by `offGridTolerance`.
- [x] Live R/C/I population, jobs, capacity, and demand feedback loop driving `CityStats`, top-right `Pop:` HUD, and RCI bars (`j` overlay).

### Milestone 5.2 — Economy Modes & Core Civic Services (Complete)
- [x] `EconomyMode` (`Sandbox` default until Game Menu exists, `Minimal`, `FullFinance`: treasury, build/demolish costs, R/C/I tax rates + demand feedback, department funding sliders, municipal bonds/loans, interest, bankruptcy/bailout).
- [x] 5 core civic buildings (Police Station, Fire Station, Clinic, School, Park) with true-isometric procedural placeholders, radial `ServiceFieldGrid` emitters, fire-coverage mitigation, and monthly upkeep.

### Milestone 5.3 — Categorized Terminal UI, Menu Mouse Support & Panels (Complete)
- [x] Categorized toolbar (`Zones`, `Roads`, `Power`, `Water`, `Civics`, `Terrain`, `Bulldoze`) + persistent compact top/bottom HUD.
- [x] Opt-in `ncurses` mouse click support strictly for menus/toolbars (zero changes to `external/console`, 100% keyboard parity; map placement stays keyboard-driven).
- [x] Interactive panels: Query (`?`) inspector, Budget (`b`), Help (`h`), and Game Menu (`m`/`Esc`).

### Milestone 5.4 — Save / Load Persistence (Complete)
- [x] Versioned human-readable `.city` text format (key-value header + compact/RLE tile rows + plops/profiles/clock/economy/camera) with quick-save/load hotkeys (`F5`/`F9`) and `saves/` menu browser.

---

## Phase 6 — Stochastic Citizen/Corporation Society & Full `City.txt` Commodity Economy

Detailed specification in [docs/DESIGN.md](DESIGN.md).

- [ ] Per-building $O(1)$ statistical distributions seeded from citizen archetypes (`Homesteader`, `WorkingFamily`, `Overextended`, `WealthHoarder`, `Affluent`) with decoupled Wealth / Spending / Off-Grid axes and monthly shock drift.
- [ ] Full corporate competition (`FirmProfile`: `Local Startup`, `Franchise`, `Speculator`, `Resilient`), cash reserves, bankruptcies, footprint consolidation, and district tax-yield/lobbying dynamics.
- [ ] Full [City.txt](City.txt) commodity graph (`Coal`, `Oil`, `Iron`, `Sand`, `Wood` deposits → `Steel`, `Plastic`, `Glass`, `Silicon`, `Paper/Furniture`, `Manufacturing`, `Electronics`, `High-Tech`, `Cars`), fuel-consuming power plants, met-needs resource efficiency feedback, and regional import/export market.
- [ ] Observability: Query (`?`) archetype/reserves/deposit card, Economy/Commodity/Society ledger overlay, and 1-line City Events ticker.

---

## Deferred / Far-Future Work
- [ ] Keyboard drag-and-drop line placement for linear infrastructure (roads, power lines, water pipes).
- [ ] Optional `IRenderer` / `IInput` abstraction and OpenGL / graphical display target.
