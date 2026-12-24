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

---

## Repository Layout

### Tracked Source & Build Files
| Path | Role |
| --- | --- |
| `src/platform/graphics_backend.h/.cpp` | Sole translation unit including `stb_image.h` (`STB_IMAGE_IMPLEMENTATION`) and `colorMappingDitherFast.h` / `colorMappingPalette.h`. |
| `src/math/geometry.h/.cpp` | 2D geometry templates (`_pos<T>`, `_size<T>`), `pixel`/`cpix`, isometric projection math, and camera state (`scale`, `viewX`, `viewY`). |
| `src/render/target.h/.cpp` | Draw targets (`draw_target`, `adv_target`, `buffer_target`, `retained_target`) and retained target cache/pruning. |
| `src/render/sprite.h/.cpp` | `pixel_image`, `atlas` (`getMainAtlas()`), `atlas_fragment`, `sprite`, `sprite_overlay`, `simple_connecting_sprite`, and global sprite instances. |
| `src/world/tile_data.h` | `EVENT`/`FLAG` enums, `tilePartial` cell state (with separate `plopId`), and `network_summary`. |
| `src/world/entities.h/.cpp` | `piece`, `tileComplete`, `tileEvent`, `instance_registry` ($O(1)$ ID map), `network_value`/`network_provider`, `tileBase`/`tile`/`plop` hierarchy, `selector`, and prototypes. |
| `src/world/game.h/.cpp` | `util` loops, `_game` (`init`, `place`, `destroy`, `fireEvent`, `shutdown`), tile accessors, iterative BFS `walk_network()`, and `balanceNetworks()`. |
| `src/ui/display.h/.cpp` | `displayTileMap()`, `displayStats()`, `displayInfo()`, `displayDate()`, `displayEdges()`, `centerDisplay()`, and `display()`. |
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
- `build/`, `consolecity`, `consolecity_debug`, `consolecity_palette`, `*.o`, `log.txt`, `*.log`, `callgrind.out.*`, `perf.data` — Build, runtime log, and profiling outputs.

---

## External Dependencies & Build Rules

### External Sibling Dependencies (Do NOT Vendor)
`consolecity` depends on two sibling repositories outside this workspace:
- **`../console/`** (`CONSOLE_DIR`): `advancedConsole.h`, `advancedConsole.cpp`, `console.linux.cpp`
  - Provides terminal graphics/input (`adv::*`, `console::*`, `color_t`, `F*`/`B*` color constants, `HASKEY`, `VK_*`, and `wmain()` entry point).
- **`../imgcat/`** (`IMGCAT_DIR`): `colorMappingDitherFast.h` (default), `colorMappingPalette.h` (with `-DTEST_MAPPING`), `stb_image.h`
  - Provides `colormapper_init_table()`, `getDitherColored(r, g, b, &ch, &co)`, and `stbi_load`/`stbi_image_free`.

**IMPORTANT RULE:** Do **not** copy or vendor `../console` or `../imgcat` into this repository. Keep them referenced externally via `CONSOLE_DIR` / `IMGCAT_DIR` (defaulting to `../console` and `../imgcat`).

### Building & Testing
```bash
# Default release build (requires ../console and ../imgcat, or override CONSOLE_DIR=... IMGCAT_DIR=...)
make

# Alternate palette.csv color mapper build (-DTEST_MAPPING)
make palette

# Debug build with ASan/UBSan
make debug

# Headless unit tests (works inside sandboxes/CI without ../console, ../imgcat, or a TTY)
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

1. **Entry Point & Loop (`src/main.cpp`)**: `wmain()` initializes `gfx::initColorMapper()`, loads `textures.png` into `mainAtlas`, allocates `immediateTarget` (`adv_target`) and `mainTarget` (`buffer_target`), calls `game.init({0,0,100,100})`, and runs the input → `display()` → `adv::draw()` → random ticks → `microday`/`day`/`month` simulation loop.
2. **Coordinate System (`src/math/geometry.h`)**:
   - World space is a 100×100 tile grid (`tileMap[y * tileMapWidth + x]`).
   - Isometric projection uses 45° rotation (`xfact = yfact = 0.7071067812f`), scaled by `scale` with a `2:1` character aspect ratio (`getWidth() = 2 * scale`, `getHeight() = scale`).
   - `displayTileMap()` iterates back-to-front: `x` from `width - 1` down to `0`, `y` from `0` to `height - 1`.
3. **World Data Model (`src/world/`)**:
   - **`tilePartial`**: Per-tile base ID (`uint8_t id`), separate `uint32_t plopId`, and 8-byte `data` union for connections, underground flags, utility bits, building/animation/population fields.
   - **`tileBase` hierarchy**:
     - Singleton tiles (`tile`, `tileable`, `_dirt_tile`, `_water_pipe_tile`, `selector`): `isSingleton() == true`, `clone()` returns `this`.
     - Instanced buildings (`plop`, `plop_connecting`, `traffic_plop`, `network_provider_plop`): `isSingleton() == false`, `clone()` heap-allocates and registers a new instance in `registry`.
   - **`instance_registry registry`**: Tracks instances with an $O(1)$ `instanceById` lookup map and a `placeable` prototype list.
4. **Controls**:
   - Panning: Arrow keys or `w`/`a`/`s`/`d` (when not in placement mode).
   - Zoom: `,` (zoom in), `.` (zoom out), `/` (reset scale to 4).
   - Modes: `i` (placement mode), `u` (water pipe view), `o` (debug info overlay), `j` (stats/RCI bars), `l` (plops only), `k` (advance month), `0` (re-init map), `q`/`ESC` (quit).
   - Placement mode (`i`): `w`/`a`/`s`/`d` move selector, `W`/`A`/`S`/`D` resize selection, `1`/`2` cycle placeables, `z` place, `x` destroy.

---

## Key Architectural Invariants for Agents

1. **External Header Isolation**: Keep `stb_image.h`, `colorMappingDitherFast.h`, and `colorMappingPalette.h` included ONLY inside `src/platform/graphics_backend.cpp` to prevent multiple-definition linker errors across translation units.
2. **Static Initialization Safety**: Use `getMainAtlas()` (Meyers' singleton) and avoid copying global `sprite` objects across translation units during static initialization.
3. **Overlay Layering**: Render cached world tiles into `mainTarget` (`buffer_target`) and dynamic overlays (`tileSelector`, HUD, FPS) onto `immediateTarget` (`adv_target`) so overlays never bake into the retained buffer.
4. **Keep `make test` Green**: Any change to `src/` must compile cleanly with `-Wall -Wextra` and pass `make test` under ASan/UBSan.

---

## Agent Workflow Guidelines

- **Follow the roadmap**: Check [docs/PLAN.md](docs/PLAN.md) and prefer small, focused changes aligned with the current phase.
- **Preserve external API boundaries**: Never modify files outside the workspace (`../console`, `../imgcat`). Update `tests/mocks/` only if new external symbols are consumed.
- **Keep git clean**: Never commit `build/`, compiled binaries (`consolecity*`, `*.o`), `log.txt`, `*.log`, `callgrind.out.*`, or `perf.data`.
- **Update documentation**: When changing architecture, file layout, build commands, controls, or completing plan milestones, update `AGENTS.md`, `docs/ARCHITECTURE.md`, and `docs/PLAN.md` in the same change.
