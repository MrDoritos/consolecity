#include "world/zoning.h"

#include <algorithm>
#include <unordered_set>

#include "world/entities.h"
#include "world/game.h"

namespace {

std::vector<int> computeStreetIndices(int length) {
	std::vector<int> indices;
	if (length < 5)
		return indices;

	int last = -1;
	for (int i = 2; i < length; i += 5) {
		indices.push_back(i);
		last = i;
	}
	// If more than 2 tiles remain past the last street, add a closing street at the far edge
	if (last >= 0 && (length - 1 - last) > 2) {
		indices.push_back(length - 1);
	}
	return indices;
}

std::vector<int> computeCrossStreetIndices(int length) {
	std::vector<int> indices;
	if (length < 5)
		return indices;

	int last = 0;
	for (int i = 0; i < length; i += 6) {
		indices.push_back(i);
		last = i;
	}
	if ((length - 1 - last) >= 4) {
		indices.push_back(length - 1);
	}
	return indices;
}

} // namespace

ZonePlacementPlan planZonePlacement(sizei area, ZoneType type, ZoneDensity density) {
	ZonePlacementPlan plan;
	plan.bounds = area;
	plan.type = type;
	plan.density = density;

	if (area.width <= 0 || area.height <= 0 || type == ZoneType::None)
		return plan;

	std::unordered_set<int> vStreets;
	std::unordered_set<int> hStreets;

	if (area.width >= 5 && area.height >= 5) {
		for (int sx : computeStreetIndices(area.width))
			vStreets.insert(sx);
		for (int sy : computeCrossStreetIndices(area.height))
			hStreets.insert(sy);
	} else if (area.width >= 5) {
		for (int sx : computeStreetIndices(area.width))
			vStreets.insert(sx);
	} else if (area.height >= 5) {
		for (int sy : computeStreetIndices(area.height))
			hStreets.insert(sy);
	}

	for (int lx = 0; lx < area.width; lx++) {
		for (int ly = 0; ly < area.height; ly++) {
			posi worldPos{area.x + lx, area.y + ly};
			if (vStreets.count(lx) > 0 || hStreets.count(ly) > 0) {
				plan.streetTiles.push_back(worldPos);
			} else {
				plan.zoneTiles.push_back(worldPos);
			}
		}
	}

	return plan;
}

ZoneFacingResult computeZoneFacing(posi p, const std::function<bool(posi)> &isRoadTile) {
	// Direction indices match tilePartial::getFacing(): 0=NORTH, 1=EAST, 2=SOUTH, 3=WEST
	const posi dirs[4] = {
		{0, -1}, // NORTH
		{1, 0},  // EAST
		{0, 1},  // SOUTH
		{-1, 0}  // WEST
	};

	// Priority 1: directly adjacent road (distance 1)
	for (int d = 0; d < 4; d++) {
		if (isRoadTile(p.add(dirs[d]))) {
			return {true, d};
		}
	}

	// Priority 2: 2-tile-deep lot facing straight out toward road (distance 2)
	for (int d = 0; d < 4; d++) {
		posi twoAway = p.add(dirs[d].x * 2, dirs[d].y * 2);
		if (isRoadTile(twoAway)) {
			return {true, d};
		}
	}

	// Priority 3: diagonal corner road (Manhattan distance 2)
	const struct {
		posi offset;
		int facing;
	} diags[4] = {
		{{1, -1}, 0},  // NE -> face NORTH
		{{1, 1}, 1},   // SE -> face EAST
		{{-1, 1}, 2},  // SW -> face SOUTH
		{{-1, -1}, 3}, // NW -> face WEST
	};
	for (const auto &dg : diags) {
		if (isRoadTile(p.add(dg.offset))) {
			return {true, dg.facing};
		}
	}

	return {false, 0};
}

bool isMapRoadTile(posi p) {
	if (!game.isInBounds(p))
		return false;
	tileComplete tc = getComplete(p);
	return tc.plop_instance != nullptr && tc.plop_instance->typeId == 1;
}

void updateAllZoneFacings() {
	if (!tileMap)
		return;

	for (int y = 0; y < tileMapHeight; y++) {
		for (int x = 0; x < tileMapWidth; x++) {
			tilePartial *tp = getPartial(x, y);
			if (!tp || !tp->hasZone())
				continue;
			ZoneFacingResult res = computeZoneFacing({x, y}, isMapRoadTile);
			tp->setZoneFacing(res.found);
			if (res.found) {
				tp->setFacing(res.facing);
			}
		}
	}
}
