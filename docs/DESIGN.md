# ConsoleCity — Phase 5 & Phase 6 Design Blueprint

Unified architecture and gameplay specification produced during the design interview on branch `dev`.

---

## Core Design Principle: Adaptability & Future-Proofing

> **Every change in ConsoleCity must remain modular and adaptable to future changes down the line.**

Specifically:
- **Art & Rendering Agnosticism**: All gameplay catalogs (`BuildingCatalog`, `UtilityNode`, `ZoneType`) reference sprites through clean descriptors/pointers so procedural placeholders can be swapped 1-for-1 with new `textures.png` art or mapped to a future OpenGL/GPU renderer without rewriting simulation code.
- **Extensible Data Layouts**: Per-tile (`tilePartial`), per-building (`BuildingProfile`, `UtilityNode`), and city-wide (`CityStats`, `EconomyState`) structs use fixed-size, value-typed fields with clean defaults so new traits, commodities, or game rules can be appended cleanly without breaking existing subsystems.
- **Versioned Serialization**: Save files carry an explicit format version and key-value sections so future phases (e.g., Phase 6 traits, deposits, commodities) can load older `.city` saves with sensible defaults.
- **Configurable Rules & Modes**: Economy rules (`Sandbox` / `Minimal` / `FullFinance`), stochastic probability curves, and resource recipes are driven by clean config/catalog structs rather than hard-coded magic numbers, allowing tuning or mode switching from a future start/game menu.
- **Non-Invasive Submodules**: `external/console` and `external/imgcat` remain untouched read-only upstream submodules; optional capabilities like terminal mouse input are layered cleanly inside `consolecity` with 100% keyboard fallback.

---

## Phase 5 — Gameplay Loop, Economy, UI & Persistence

### Milestone 5.1 — Zone Growth, Consolidation & Stochastic Foundation
- **Lot Development & Consolidation**:
  - Zoned tiles start as 1×1 lots and progress through a visible **construction stage** (`constructionProgress`, mirrored to `tilePartial::animationProgress`) before completing.
  - At **Medium** and **High** density, contiguous compatible zoned tiles / starter buildings can consolidate into **2×1** and **2×2** multi-tile buildings.
  - Visuals combine existing `textures.png` building sprites with true-isometric R/C/I procedural placeholders (green-accented Residential, blue-accented Commercial, amber/rust Industrial, construction scaffolds, and weathered abandoned variants) — all swappable when new art arrives.
- **Utility Gating & Probabilistic Decay**:
  - **Low density** Residential & Industrial require **Road + Power** (piped Water is optional and boosts growth odds/capacity).
  - **Medium / High density** (all types) and **all Commercial** zones require **Road + Power + Water**.
  - Powered grids extend power availability to nearby empty zoned tiles so neighborhoods can ignite and then conduct power organically across developing buildings.
  - Prolonged utility outages increase **probabilistic abandonment odds** (modulated by each building's `offGridTolerance` rather than a hard binary cliff). Abandoned buildings depopulate and stop drawing utilities, and can probabilistically recover once utilities return.
- **Forward-Compatible Occupant/Firm Profiles (`BuildingProfile`)**:
  - Embedded by value in `plop` ($O(1)$ fixed size, no heap fragmentation): tracks zone type, density, level, construction/abandonment state, capacity, active occupants, plus Phase 6 stochastic distribution fields (`wealthDist`, `spendingDist`, `offGridTolerance`, `firmMix`, `cashReserves`).
- **R/C/I Feedback Loop**:
  - Aggregates real `population`, `residentialCapacity`, `commercialJobs`, `industrialJobs`, and occupancy across developed buildings to drive dynamic `residentialDemand`, `commercialDemand`, and `industrialDemand` bars (`j` overlay).

### Milestone 5.2 — Economy Modes & Core Civic Services
- **`EconomyMode` Enum** (engine-supported mode switching via Game Menu; **`Sandbox` is the default** until the start/game menu exists):
  1. `Sandbox` (Non-Finance): Free building/demolition, no bankruptcy, ideal for creative building & testing.
  2. `Minimal`: Treasury, build/bulldoze costs, flat tax rate, and automatic monthly utility/civic upkeep.
  3. `FullFinance`: Full municipal finance — treasury, build/bulldoze costs, adjustable R/C/I tax rates, per-department funding sliders (Power, Water, Civics), municipal bonds/loans with interest payments, and bankruptcy/bailout events.
- **5 Core Civic Buildings** (1 starter tier each, procedural placeholders, radial `ServiceFieldGrid` emitters, monthly upkeep):
  - **Police Station** (reduces `Crime` / boosts `Safety`)
  - **Fire Station** (boosts `Safety`, mitigates dry-tile fire risk)
  - **Clinic** (boosts `Health`)
  - **School** (boosts `Education`)
  - **Park** (boosts `LandValue` & `Environment`)

### Milestone 5.3 — Categorized Terminal UI, Menu Mouse Support & Panels
- **Categorized Tool Bar**: `Zones`, `Roads`, `Power`, `Water`, `Civics`, `Terrain`, `Bulldoze` (replacing flat `1`/`2` cycling across 20+ items), paired with a persistent compact top/bottom HUD showing treasury/economy mode, population, date/speed, and active tool.
- **Mouse for Menus & Toolbars Only**: Opt-in `ncurses` `mousemask` + `KEY_MOUSE` / `getmouse` inside `src/main.cpp` (zero edits to `external/console`), with 100% keyboard navigation parity. Map cursor and placement remain strictly keyboard-driven (linear drag-to-draw for roads/pipes/pylons deferred).
- **Interactive Panels**:
  - **Query (`?`)**: Inspects any tile/building (zone, density, level, occupants/capacity, utilities, local service values, and later stochastic archetypes & resource deposits).
  - **Budget (`b`)**: Tax rates, department funding sliders, loans/bonds, monthly cashflow breakdown.
  - **Help (`h`)**: Controls & overlay legend.
  - **Game Menu (`m` / `Esc`)**: New City, Save/Load, switch `EconomyMode`, Resume/Quit.

### Milestone 5.4 — Save / Load Persistence
- **Versioned Human-Readable `.city` Text Format**: Key-value metadata header (`version`, `mapSize`, `clock`, `camera`, `economy`), compact/RLE tile rows, and plop/profile records — zero external dependencies, easy to diff/debug, and forward-compatible as new fields are added.
- **UX**: Quick-save/load hotkeys plus a `saves/` directory browser in the Game Menu.

---

## Phase 6 — Stochastic Society & Full `City.txt` Commodity Economy

### 6.1 Per-Building Statistical Distributions
- Each developed building stores compact $O(1)$ trait histograms/weights (no per-citizen heap explosion; scales cleanly across a full 100×100 city and serializes directly to `.city`).

### 6.2 Citizen Archetypes + Continuous Monthly Drift
- Seeded stochastically on construction from recognizable archetypes:
  - `Homesteader` (high off-grid/outage tolerance, low utility draw, modest spending)
  - `WorkingFamily` (balanced income & spending, utility-sensitive)
  - `Overextended` (low/mid wealth living beyond means — boosts commercial demand, higher debt/crime/foreclosure risk)
  - `WealthHoarder` (high wealth, low spending/productivity, may tolerate squalor/under-maintenance & suppress tax yield)
  - `Affluent` (high wealth, high service expectations, strong land-value & startup boost)
- Decoupled axes (**Wealth**, **Spending [Hoard/Balanced/Overspend]**, **Off-Grid / Outage Tolerance**) drift continuously each month in response to city shocks (blackouts drive off-grid adaptation; tax hikes/crime increase hoarding; strong health/education/stability grow balanced productivity).

### 6.3 Full Corporate Competition (`FirmProfile`)
- Commercial & Industrial buildings hold statistical firm mixes (`Local Startup`, `Franchise/Chain`, `Speculator/Hoarder`, `Resilient/Off-Grid`) plus **cash reserves**:
  - Educated, healthy, stable populations spawn **Local Startups** (high productivity & innovation, higher volatility).
  - High consumer spending attracts **Franchises** (reliable baseline jobs, profit outflow, downward pressure on local land value per [City.txt](../City.txt)).
  - **Speculators/Hoarders** amplify boom/bust cycles.
  - Firms can go **bankrupt** when reserves exhaust, **consolidate** into larger footprints when thriving, or **lobby/depress tax yield** when Franchise or WealthHoarder shares dominate a district.

### 6.4 Full `City.txt` Commodity Graph & Regional Trade
- **Map Deposits**: Procedural generation of `Coal`, `Oil`, `Iron`, `Sand`, and `Wood` deposits (with a Resource overlay view).
- **Supply Chains**:
  - Power plants consume actual fuel (`Coal` / `Oil` / `Gas`).
  - Refining & Manufacturing: `Coal + Iron → Steel`; `Oil → Plastic`; `Sand → Glass / Silicon → Electronics → High-Tech`; `Wood → Paper / Furniture`; `Steel + Plastic → Manufacturing → Cars`.
- **Needs → Resource Feedback Loop**: Meeting population needs (`Health`, `Education`, `Safety`, `Utilities`) raises extraction/refining yield, reduces costs, and unlocks skilled high-tech production.
- **External Regional Market**: Automatically imports resource deficits at market price and exports surpluses for revenue — modulated by road/freight connectivity and met population needs — preventing soft-locks while rewarding local production.

### 6.5 Observability & Player Feedback
1. **Query (`?`) Inspection Card**: Shows dominant citizen/firm archetypes, reserves, off-grid %, and local resource deposit on any tile.
2. **Economy / Commodity / Society Ledger Overlay**: Summarizes commodity production/consumption/trade and city-wide social indicators (hoarding %, off-grid %, startup vs. franchise share, effective tax yield).
3. **1-Line City Events Ticker**: Surfaces notable emergent shocks (startups, bankruptcies, fuel shortages, off-grid shifts, lobbying) concisely on the HUD.
