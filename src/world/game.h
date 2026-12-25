#pragma once

#include <vector>

#include "world/entities.h"

extern tilePartial *tileMap;
extern int tileMapHeight;
extern int tileMapWidth;

extern bool placementMode;
extern bool infoMode;
extern bool statsMode;
extern bool plopsOnly;

struct util {
	template<template<typename> typename POS, typename T1, typename FUNCTION>
	static void areaLoop(POS<T1> size, FUNCTION func) {
		for (int x = size.x; x < size.x + size.width; x++) {
			for (int y = size.y; y < size.y + size.height; y++) {
				POS<T1> target(x, y);
				func(target);
			}
		}
	}

	template<template<typename> typename POS, typename T1, typename T2, typename FUNCTION>
	static void radiusLoop(POS<T1> p, T2 radius, FUNCTION func) {
		int r = static_cast<int>(radius);
		for (T1 x = p.x - r; x <= p.x + r; x++) {
			for (T1 y = p.y - r; y <= p.y + r; y++) {
				POS<T1> target(x, y);
				if (p.distsq(target) < radius * radius)
					func(target);
			}
		}
	}
};

struct _game {
	sizei mapSize;

	sizei getMapSize() const { return mapSize; }

	void init(sizei size);
	void initEmpty(sizei size);
	void clearMapPlops();
	void shutdown();

	std::vector<tileComplete> getTiles(sizei size);
	std::vector<tilePartial *> getPartials(sizei size);

	void destroy(sizei size);
	void destroy(tileEvent e);
	void clearPlopsOnly(sizei size);
	void place(sizei size, tileBase *base);
	void place(tileEvent e);

	void fireEvent(tileEvent e);
	void fireEvent(tileEvent e, int events);
	void fireEvent(sizei size, int events);
	void fireEvent(sizei size, int events, int flags);

	bool isInRadius(int ox, int oy, int px, int py, float r) const;
	bool isInRadius(sizei size, float r) const;
	bool isInBounds(posi p) const;
	bool isInBounds(sizei p) const;

	double estimatePlacementCost(sizei area, tileBase *tool, bool pipeMode) const;
	double estimateBulldozeCost(sizei area, bool pipeMode) const;

	template<typename FUNCTION, typename Tradius>
	void tileRadiusLoop(posi p, Tradius radius, FUNCTION func) {
		util::radiusLoop(p, radius, [&](posi target) {
			if (isInBounds(target))
				func(target);
		});
	}

	template<typename FUNCTION, typename Tradius>
	void tileRadiusLoop(int x, int y, Tradius radius, FUNCTION func) {
		tileRadiusLoop(posi(x, y), radius, func);
	}

	template<typename FUNCTION>
	void tileAreaLoop(sizei size, FUNCTION func) {
		util::areaLoop(size, [&](posi p) {
			if (isInBounds(p))
				func(p);
		});
	}
};

extern _game game;
