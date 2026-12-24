#pragma once

#include <functional>
#include <vector>

#include "math/geometry.h"
#include "world/tile_data.h"

struct ZonePlacementPlan {
	sizei bounds;
	ZoneType type = ZoneType::None;
	ZoneDensity density = ZoneDensity::Low;
	std::vector<posi> streetTiles;
	std::vector<posi> zoneTiles;

	bool hasAutoStreets() const { return !streetTiles.empty(); }
};

struct ZoneFacingResult {
	bool found = false;
	int facing = 0; // 0=NORTH, 1=EAST, 2=SOUTH, 3=WEST
};

// Plans zone tiles + SimCity-style auto-generated streets whenever width or height >= 5.
// Guarantees every zoned tile is within Manhattan distance <= 2 of a generated street.
ZonePlacementPlan planZonePlacement(sizei area, ZoneType type, ZoneDensity density);

// Computes road-facing direction for a zone tile given a road predicate.
ZoneFacingResult computeZoneFacing(posi p, const std::function<bool(posi)> &isRoadTile);

// Recomputes road-facing directions for all zoned tiles on the map.
void updateAllZoneFacings();

// Returns true if map tile p currently has a road or street plop.
bool isMapRoadTile(posi p);
