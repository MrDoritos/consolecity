#pragma once

#include <cstdint>

#include "math/geometry.h"
#include "render/sprite.h"
#include "world/tile_data.h"

struct plop;

/*
Swappable catalog entry for a developed zoned building.
Replace `spritePtr` with new textures.png sprites whenever art is added.
*/
struct ZonedBuildingDef {
	const char *name;
	sprite *spritePtr;
	int width;
	int height;
	int capacity;
	float waterDemand;
	float powerDemand;
	float pollution;
	float pollutionRadius;
	float landValueBoost;
};

// Returns catalog definition for a (ZoneType, level 1..3, footprint) building.
const ZonedBuildingDef &lookupZonedBuilding(ZoneType zt, uint8_t level, int footW, int footH);

// Utility rule: Low Res/Ind develop on Road+Power (water optional); Med/High and all Com require Water.
bool zoneRequiresWater(ZoneType zt, ZoneDensity zd);

// Computes normalized [0, 1] desirability at tile p for zone type zt.
float computeLotDesirability(posi p, ZoneType zt);

// Checks if an empty zoned tile has required road, power, and (if needed) water.
bool isZoneTileEligibleForGrowth(posi p);

// Spawns a zoned building over `footprint` (clearing any prior building plops on those tiles
// while preserving the underlying zone) in the `underConstruction` state.
plop *spawnZonedBuilding(sizei footprint, ZoneType zt, ZoneDensity zd, uint8_t level);

// Advances construction progress on all under-construction buildings.
// Returns number of buildings that completed construction.
int advanceConstruction(float progressDelta = 0.35f);

// Tallies live population, capacity, jobs, and updates R/C/I demand bars.
// Set `advanceOccupants = false` when refreshing stats on load without stepping population.
void updateRciStatsAndDemand(bool advanceOccupants = true);

// Runs probabilistic zone growth, Med/High 2x1/2x2 consolidation, upgrades,
// abandonment (modulated by offGridTolerance), and recovery.
void stepZoneGrowth(bool monthlyTick);
