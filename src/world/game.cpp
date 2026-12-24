#include "world/game.h"

#include <cstdlib>
#include <ctime>

#include "render/camera.h"

tilePartial *tileMap = nullptr;
int tileMapHeight = 100;
int tileMapWidth = 100;

FILE *logFile = stderr;

float waterSupply = 0.0f;
float waterDemand = 0.0f;
int waterNetworks = 0;

int commercialJobs = 0;
int commercialPopulation = 0;
float commercialDemand = 0.5f;
int industrialJobs = 0;
int industrialPopulation = 0;
float industrialDemand = 0.5f;
int residentialCapacity = 0;
int population = 0;
float residentialDemand = 0.5f;
float environment = 0.5f;
float health = 0.5f;
float safety = 0.5f;
float traffic = 0.5f;
float education = 0.5f;
float landvalue = 0.5f;

int microday = 0;
int day = 1;
int month = 1;

bool placementMode = false;
bool waterView = false;
bool infoMode = false;
bool statsMode = false;
bool queryMode = false;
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

	// Single tile fast-path
	if (e.size.width == 1 && e.size.height == 1) {
		if (e.plop_instance && !e.plop_instance->stale(e)) {
			e.plop_instance->handle(e);
		}
		if (e.parent && !e.parent->stale(e)) {
			e.parent->handle(e);
		}
		return;
	}

	// Area dispatch: fire once per unique plop instance and once per tile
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

		if (tc.partial != nullptr)
			grass_tile.copyState(tc.partial);
		else if (isInBounds(tc.size.start()))
			*getPartial(tc.size.start()) = grass_tile.getDefaultState();
	}
	graphicsUpdate = true;
}

void _game::destroy(sizei size) {
	destroy(getEvent(size));
}

void _game::place(sizei size, tileBase *base) {
	tileEvent e = getEvent(size);
	e.parent = base;
	place(e);
}

void _game::place(tileEvent e) {
	if (e.parent == nullptr)
		return;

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

void _game::init(sizei mapsize) {
	srand(static_cast<unsigned int>(time(nullptr)));

	tileSelector.reset();
	tileSelector.setPos({3, 3});

	mainCamera.setZoom(10.0f);
	mainCamera.centerOn(tileSelector.selected.size);
	waterView = false;
	placementMode = false;
	infoMode = false;
	statsMode = false;
	plopsOnly = false;
	graphicsUpdate = true;

	waterSupply = 0.0f;
	waterDemand = 0.0f;
	waterNetworks = 0;

	commercialJobs = 0;
	commercialPopulation = 0;
	industrialJobs = 0;
	industrialPopulation = 0;
	residentialCapacity = 0;
	population = 0;

	residentialDemand = 0.5f;
	commercialDemand = 0.5f;
	industrialDemand = 0.5f;

	microday = 0;
	day = 1;
	month = 1;

	environment = 0.5f;
	health = 0.5f;
	safety = 0.5f;
	traffic = 0.5f;
	education = 0.5f;
	landvalue = 0.5f;

	clearMapPlops();
	if (tileMap != nullptr) {
		delete[] tileMap;
		tileMap = nullptr;
	}

	mapSize = mapsize;
	tileMapWidth = mapSize.width;
	tileMapHeight = mapSize.height;
	tileMap = new tilePartial[tileMapWidth * tileMapHeight];

	// Initialize base grass terrain in one pass
	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		grass_tile.copyState(&tileMap[i]);
	}

	if (logFile)
		fprintf(logFile, "grass_tile %p\n", static_cast<void *>(&grass_tile));

	if (isInBounds(sizei{2, 2, 1, 1})) game.place({2, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{3, 2, 1, 1})) game.place({3, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{4, 2, 1, 1})) game.place({4, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{5, 2, 1, 1})) game.place({5, 2, 1, 1}, &water_tower_plop);
	if (isInBounds(sizei{2, 4, 2, 2})) game.place({2, 4, 2, 2}, &building3_plop);
	if (isInBounds(sizei{4, 4, 2, 1})) game.place({4, 4, 2, 1}, &building2_plop);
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

bool isWaterNetwork(tileComplete tc) {
	return tc.partial != nullptr && tc.partial->hasUnderground(UNDERGROUND_WATER_PIPE);
}

std::vector<tileComplete> walk_network(tileComplete start, bool (*meetsCriteria)(tileComplete), std::vector<tileComplete> &network) {
	if (start.partial == nullptr || !game.isInBounds(start.size.start()))
		return network;

	std::unordered_set<int> visited;
	std::queue<tileComplete> frontier;

	auto keyFor = [](const tileComplete &tc) {
		return tc.size.y * tileMapWidth + tc.size.x;
	};

	for (const tileComplete &existing : network) {
		visited.insert(keyFor(existing));
	}

	int startKey = keyFor(start);
	if (visited.insert(startKey).second) {
		frontier.push(start);
	}

	while (!frontier.empty()) {
		tileComplete current = frontier.front();
		frontier.pop();
		network.push_back(current);

		posi p = current.size.start();
		posi neighbors[4] = {p.north(), p.east(), p.south(), p.west()};

		for (int i = 0; i < 4; i++) {
			if (!game.isInBounds(neighbors[i]))
				continue;
			int nKey = neighbors[i].y * tileMapWidth + neighbors[i].x;
			if (visited.count(nKey) > 0)
				continue;
			tileComplete next = getComplete(neighbors[i]);
			if (meetsCriteria(next)) {
				visited.insert(nKey);
				frontier.push(next);
			}
		}
	}

	return network;
}
