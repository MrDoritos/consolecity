#include "world/game.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <unordered_set>

#include "render/camera.h"
#include "sim/simulation.h"
#include "world/zoning.h"

tilePartial *tileMap = nullptr;
int tileMapHeight = 100;
int tileMapWidth = 100;

FILE *logFile = stderr;

bool placementMode = false;
OverlayView overlayView = OverlayView::Normal;
bool infoMode = false;
bool statsMode = false;
bool plopsOnly = false;
bool graphicsUpdate = true;

_game game;

bool _game::isInRadius(int ox, int oy, int px, int py, float r) const {
	return isInRadius({ox, oy, px, py}, r);
}

bool _game::isInRadius(sizei size, float r) const {
	return size.distsq() < r * r;
}

bool _game::isInBounds(posi p) const {
	return isInBounds(p.with(1, 1));
}

bool _game::isInBounds(sizei p) const {
	return getMapSize().contains(p);
}

double _game::estimatePlacementCost(sizei area, tileBase *tool, bool pipeMode) const {
	if (pipeMode)
		return simulation.economy.config.pipeBuildCost;
	if (!tool)
		return 0.0;

	if (tool->getZoneType() != ZoneType::None) {
		ZonePlacementPlan plan = planZonePlacement(area, tool->getZoneType(), selectedZoneDensity);
		double zoneCost = static_cast<double>(plan.zoneTiles.size()) * static_cast<double>(tool->getBuildCost());
		double streetCost = 0.0;
		for (const posi &sp : plan.streetTiles) {
			if (isInBounds(sp) && !isMapRoadTile(sp)) {
				streetCost += static_cast<double>(street_plop.getBuildCost());
			}
		}
		return zoneCost + streetCost;
	}

	if (!tool->isResizable()) {
		return static_cast<double>(tool->getBuildCost());
	}

	std::set<piece> selection = tileSelection::fitSelection(area, tool);
	return static_cast<double>(selection.size()) * static_cast<double>(tool->getBuildCost());
}

double _game::estimateBulldozeCost(sizei area, bool pipeMode) const {
	(void)pipeMode;
	int tiles = std::max(1, area.area());
	return static_cast<double>(tiles) * simulation.economy.config.bulldozeCostPerTile;
}

std::vector<tileComplete> _game::getTiles(sizei size) {
	std::vector<tileComplete> tiles;

	if (size.width == 1 && size.height == 1) {
		tiles.push_back(getComplete(size.start()));
		return tiles;
	}

	tiles.reserve(static_cast<size_t>(std::max(0, size.area())));
	for (int x = size.x; x < size.x + size.width; x++) {
		for (int y = size.y; y < size.y + size.height; y++) {
			tiles.push_back(getComplete(x, y));
		}
	}

	return tiles;
}

std::vector<tilePartial *> _game::getPartials(sizei size) {
	std::vector<tilePartial *> tiles;

	if (size.width == 1 && size.height == 1) {
		tiles.push_back(getPartial(size.start()));
		return tiles;
	}

	tiles.reserve(static_cast<size_t>(std::max(0, size.area())));
	for (int x = size.x; x < size.x + size.width; x++) {
		for (int y = size.y; y < size.y + size.height; y++) {
			tiles.push_back(getPartial(x, y));
		}
	}

	return tiles;
}

void _game::fireEvent(sizei size, int events) {
	fireEvent(getEvent(size), events);
}

void _game::fireEvent(tileEvent e, int events) {
	fireEvent(e.with(events));
}

void _game::fireEvent(sizei size, int events, int flags) {
	fireEvent(getEvent(size).with(events, flags));
}

void _game::fireEvent(tileEvent e) {
	bool loghere = (~e.flags & SILENT);
	if (loghere && logFile) {
		fprintf(logFile, "Firing events: [%i %i] pos: [%i %i] -> [%i %i]\n",
		        e.events, e.flags, e.size.x, e.size.y,
		        e.size.x + e.size.width, e.size.y + e.size.height);
	}

	if (e.size.width == 1 && e.size.height == 1) {
		if (e.plop_instance && !e.plop_instance->stale(e)) {
			e.plop_instance->handle(e);
		}
		if (e.parent && !e.parent->stale(e)) {
			e.parent->handle(e);
		}
		return;
	}

	std::unordered_set<int> handledPlops;
	for (tileComplete tc : getTiles(e.size)) {
		if (tc.parent && !tc.parent->stale(tc))
			tc.parent->handle(e.clone(tc), true);

		if (tc.plop_instance && !tc.plop_instance->stale(tc)) {
			if (handledPlops.insert(tc.plop_instance->id).second) {
				tc.plop_instance->handle(e.clone(tc), false);
			}
		}
	}
}

void _game::destroy(tileEvent e) {
	fireEvent(e.with(DESTROY));

	for (tileComplete tc : getTiles(e.size)) {
		if (tc.parent != nullptr)
			tc.parent->free();

		if (tc.partial != nullptr && tc.partial->isPlop()) {
			int pid = tc.partial->getPlopId();
			plop *livePlop = static_cast<plop *>(registry.getInstance(pid));
			if (livePlop != nullptr) {
				sizei plopArea = livePlop->size;
				for (tilePartial *ptp : getPartials(plopArea)) {
					if (ptp != nullptr && ptp->getPlopId() == pid) {
						ptp->setPlopId(0);
					}
				}
				livePlop->free();
			} else {
				tc.partial->setPlopId(0);
			}
		}

		if (tc.partial != nullptr) {
			tc.partial->clearZone();
			grass_tile.copyState(tc.partial);
		} else if (isInBounds(tc.size.start())) {
			*getPartial(tc.size.start()) = grass_tile.getDefaultState();
		}
	}
	graphicsUpdate = true;
}

void _game::destroy(sizei size) {
	destroy(getEvent(size));
}

void _game::clearPlopsOnly(sizei size) {
	for (tileComplete tc : getTiles(size)) {
		if (tc.partial != nullptr && tc.partial->isPlop()) {
			int pid = tc.partial->getPlopId();
			plop *livePlop = static_cast<plop *>(registry.getInstance(pid));
			if (livePlop != nullptr) {
				sizei plopArea = livePlop->size;
				for (tilePartial *ptp : getPartials(plopArea)) {
					if (ptp != nullptr && ptp->getPlopId() == pid) {
						ptp->setPlopId(0);
						ptp->setZoneConstructed(false);
					}
				}
				livePlop->free();
			} else {
				tc.partial->setPlopId(0);
				tc.partial->setZoneConstructed(false);
			}
		}
	}
	graphicsUpdate = true;
}

void _game::place(sizei size, tileBase *base) {
	tileEvent e = getEvent(size);
	e.parent = base;
	place(e);
}

void _game::place(tileEvent e) {
	if (e.parent == nullptr)
		return;

	// Zone placement: apply SimCity-style auto-streets for expanded selections (>= 5)
	if (e.parent->getZoneType() != ZoneType::None) {
		ZoneType zt = e.parent->getZoneType();
		ZonePlacementPlan plan = planZonePlacement(e.size, zt, selectedZoneDensity);

		for (const posi &sp : plan.streetTiles) {
			if (!isInBounds(sp))
				continue;
			if (!isMapRoadTile(sp)) {
				place(sp.with(1, 1), &street_plop);
			}
		}

		for (const posi &zp : plan.zoneTiles) {
			if (!isInBounds(zp))
				continue;
			destroy(zp.with(1, 1));
			tilePartial *tp = getPartial(zp);
			if (tp != nullptr) {
				e.parent->copyState(tp);
			}
		}

		updateAllZoneFacings();
		tileEvent placeEvent = getEvent(e.size);
		placeEvent.flags = e.flags;
		fireEvent(placeEvent.with(PLACE));
		graphicsUpdate = true;
		return;
	}

	if (!e.parent->isResizable()) {
		e.size = e.size.start().with(e.parent->getDefaultSize());
	}

	destroy(e);

	e.plop_instance = nullptr;

	std::set<piece> selection = tileSelection::fitSelection(e.size, e.parent);

	for (const piece &p : selection) {
		if (!isInBounds(p.size))
			continue;
		tileBase *c = p.parent->clone();
		c->setSize(p.with(getPartial(p.size.start()), c->getPlop()));
		for (tilePartial *tp : getPartials(p.size)) {
			if (tp != nullptr) {
				c->copyState(tp);
			}
		}
	}

	updateAllZoneFacings();
	tileEvent placeEvent = getEvent(e.size);
	placeEvent.flags = e.flags;
	fireEvent(placeEvent.with(PLACE));
	graphicsUpdate = true;
}

void _game::clearMapPlops() {
	if (tileMap == nullptr)
		return;

	std::unordered_set<int> freedIds;
	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		if (tileMap[i].isPlop()) {
			int pid = tileMap[i].getPlopId();
			tileMap[i].setPlopId(0);
			if (freedIds.insert(pid).second) {
				tileBase *inst = registry.getInstance(pid);
				if (inst != nullptr && !inst->isSingleton()) {
					inst->free();
				}
			}
		}
	}
}

void _game::shutdown() {
	clearMapPlops();
	if (tileMap != nullptr) {
		delete[] tileMap;
		tileMap = nullptr;
	}
}

void _game::initEmpty(sizei mapsize) {
	srand(static_cast<unsigned int>(time(nullptr)));

	tileSelector.reset();
	tileSelector.setPos({4, 4});

	mainCamera.setZoom(10.0f);
	mainCamera.centerOn(tileSelector.selected.size);
	overlayView = OverlayView::Normal;
	placementMode = false;
	infoMode = false;
	statsMode = false;
	plopsOnly = false;
	graphicsUpdate = true;

	clearMapPlops();
	if (tileMap != nullptr) {
		delete[] tileMap;
		tileMap = nullptr;
	}

	mapSize = mapsize;
	tileMapWidth = mapSize.width;
	tileMapHeight = mapSize.height;
	tileMap = new tilePartial[tileMapWidth * tileMapHeight];

	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		grass_tile.copyState(&tileMap[i]);
	}

	simulation.reset(mapSize);
}

void _game::init(sizei mapsize) {
	initEmpty(mapsize);

	// Starter layout showcasing power plant -> spaced power pylons -> water towers -> buildings + road
	if (isInBounds(sizei{9, 2, 2, 2})) game.place({9, 2, 2, 2}, &power_plant_plop);
	if (isInBounds(sizei{8, 2, 1, 1})) game.place({8, 2, 1, 1}, &power_line_plop);
	if (isInBounds(sizei{5, 2, 1, 1})) game.place({5, 2, 1, 1}, &power_line_plop);
	if (isInBounds(sizei{4, 2, 1, 1})) game.place({4, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{3, 2, 1, 1})) game.place({3, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{2, 2, 1, 1})) game.place({2, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{4, 3, 1, 1})) game.place({4, 3, 1, 1}, &power_line_plop);
	if (isInBounds(sizei{2, 4, 2, 2})) game.place({2, 4, 2, 2}, &building3_plop);
	if (isInBounds(sizei{4, 4, 2, 1})) game.place({4, 4, 2, 1}, &building2_plop);
	for (int rx = 2; rx <= 6; rx++) {
		if (isInBounds(sizei{rx, 6, 1, 1}))
			game.place({rx, 6, 1, 1}, &road_plop);
	}

	simulation.runFullUpdate();
}

tilePartial *getPartial(int x, int y) {
	if (tileMap == nullptr || x >= tileMapWidth || x < 0 || y >= tileMapHeight || y < 0) {
		if (logFile)
			fprintf(logFile, "Out of bounds: %i %i\n", x, y);
		partially_garbage = tilePartial();
		return &partially_garbage;
	}
	return &tileMap[y * tileMapWidth + x];
}

tilePartial *getPartial(posi p) {
	return getPartial(p.x, p.y);
}

tileComplete getComplete(int x, int y) {
	tileComplete tc(nullptr, nullptr, {x, y, 1, 1});
	tc.partial = getPartial(x, y);
	tc.parent = registry.getInstance(tc.partial->id);
	tc.plop_instance = nullptr;
	if (tc.partial->isPlop())
		tc.plop_instance = static_cast<plop *>(registry.getInstance(tc.partial->getPlopId()));
	return tc;
}

tileComplete getComplete(posi p) {
	return getComplete(p.x, p.y);
}

tileEvent getEvent(sizei p) {
	tileEvent e = getComplete(p.start());
	e.size = p;
	return e;
}
