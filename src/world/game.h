#pragma once

#include <algorithm>
#include <queue>
#include <unordered_set>
#include <vector>

#include "world/entities.h"

extern tilePartial *tileMap;
extern int tileMapHeight;
extern int tileMapWidth;

extern float waterSupply;
extern float waterDemand;
extern int waterNetworks;

extern int commercialJobs;
extern int commercialPopulation;
extern float commercialDemand;
extern int industrialJobs;
extern int industrialPopulation;
extern float industrialDemand;
extern int residentialCapacity;
extern int population;
extern float residentialDemand;
extern float environment;
extern float health;
extern float safety;
extern float traffic;
extern float education;
extern float landvalue;

extern int microday;
extern int day;
extern int month;

extern bool placementMode;
extern bool infoMode;
extern bool statsMode;
extern bool queryMode;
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
	void clearMapPlops();
	void shutdown();

	std::vector<tileComplete> getTiles(sizei size);
	std::vector<tilePartial *> getPartials(sizei size);

	void destroy(sizei size);
	void destroy(tileEvent e);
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

bool isWaterNetwork(tileComplete tc);
std::vector<tileComplete> walk_network(tileComplete start, bool (*meetsCriteria)(tileComplete), std::vector<tileComplete> &network);

template<typename FUNCTION>
network_summary balanceNetworks(FLAG type, FUNCTION func) {
	std::vector<tileComplete> sparse;
	sizei map = game.getMapSize();
	network_summary sm;

	// Tick network values before balancing
	game.fireEvent(map, NETWORK, type | TICK | SILENT);

	if (type == WATER && tileMap != nullptr) {
		int total = tileMapWidth * tileMapHeight;
		for (int i = 0; i < total; i++) {
			tileMap[i].setWater(false);
		}
	}

	// Find all supply tiles
	game.tileAreaLoop(map, [&](posi p) {
		tileEvent e = getComplete(p);
		network_value *v = getNetwork(e.with(0, SILENT), type);
		if (v == nullptr)
			return;
		if (v->isSupply()) {
			if (std::find(sparse.begin(), sparse.end(), e) != sparse.end())
				return;
			sparse.push_back(e);
			if (logFile)
				fprintf(logFile, "Network piece: %i %i %f %f\n", p.x, p.y, v->getSupply(), v->getDemand());
		}
	});

	std::vector<std::vector<tileComplete>> networks;
	std::unordered_set<int> visitedNetworkTiles;

	// Walk connected networks using iterative BFS
	for (const tileComplete &tc : sparse) {
		int key = tc.size.y * tileMapWidth + tc.size.x;
		if (visitedNetworkTiles.count(key) > 0)
			continue;

		std::vector<tileComplete> network;
		walk_network(tc, func, network);
		for (const tileComplete &member : network) {
			visitedNetworkTiles.insert(member.size.y * tileMapWidth + member.size.x);
		}
		networks.push_back(std::move(network));
		sm.networks++;
	}

	// Balance each connected network
	for (auto &network : networks) {
		std::vector<tileComplete> consumers;
		std::vector<tileComplete> providers;
		std::unordered_set<int> seenConsumers;
		std::unordered_set<int> seenProviders;
		net_t input = 0;
		net_t output = 0;

		for (tileEvent e : network) {
			game.tileRadiusLoop(e.size.start(), 5, [&](posi p) {
				tileEvent e2 = getComplete(p);
				network_value *consum = getNetwork(e2.with(0, SILENT), type);
				if (consum && consum->isDemand()) {
					int cKey = e2.plop_instance ? e2.plop_instance->id : -(p.y * tileMapWidth + p.x + 1);
					if (seenConsumers.insert(cKey).second) {
						output += consum->getDemand();
						consumers.push_back(e2);
					}
				}
			});

			network_value *net = getNetwork(e.with(0, SILENT), type);
			if (net && net->isSupply()) {
				int pKey = e.plop_instance ? e.plop_instance->id : -(e.size.y * tileMapWidth + e.size.x + 1);
				if (seenProviders.insert(pKey).second) {
					input += net->getSupply();
					providers.push_back(e);
				}
			}
		}

		if (providers.empty())
			continue;

		if (logFile)
			fprintf(logFile, "This network: %zu %zu %f %f\n", providers.size(), consumers.size(), input, output);

		sm.demand += output;
		sm.supply += input;

		float maxRadius = 5.0f;
		net_t ratio = (output > 0.0f) ? (input / output) : 1.0f;
		float radius = ratio * maxRadius;
		if (radius < 0.0f)
			radius = 0.0f;
		if (radius > maxRadius)
			radius = maxRadius;

		if (type == WATER && input > 0.0f) {
			for (const tileComplete &tileObj : network) {
				if (tileObj.partial)
					tileObj.partial->setWater(true);
				game.tileRadiusLoop(tileObj.size.start(), radius, [&](posi p) {
					tilePartial *tp = getPartial(p);
					if (tp != nullptr)
						tp->setWater(true);
				});
			}
		}

		if (output < 0.1f || input <= 0.0f)
			continue;

		net_t totalNetworkInput = input;

		for (tileEvent e : providers) {
			network_value *net = getNetwork(e.with(0, SILENT), type);
			if (net && net->isSupply()) {
				net_t toTake = (ratio >= 1.0f) ? (net->getSupply() / ratio) : net->getSupply();
				net->take(toTake);
			}
		}

		for (tileEvent e : consumers) {
			network_value *net = getNetwork(e.with(0, SILENT), type);
			if (net && net->isDemand()) {
				input = net->give(input);
			}
		}

		sm.used += (totalNetworkInput - input);
	}

	if (logFile)
		fprintf(logFile, "Balanced\n");

	return sm;
}
