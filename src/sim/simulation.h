#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "math/geometry.h"
#include "sim/economy.h"
#include "sim/sim_clock.h"
#include "sim/utility.h"

struct NetworkStats {
	float supply = 0.0f;
	float maxSupply = 0.0f;
	float demand = 0.0f;
	float used = 0.0f;
	int networks = 0;
	int connectedConsumers = 0;
	int satisfiedConsumers = 0;
};

struct CityStats {
	NetworkStats power;
	NetworkStats water;

	int roadTiles = 0;
	int buildingsTotal = 0;
	int buildingsWithRoad = 0;
	int buildingsWithPower = 0;
	int buildingsWithWater = 0;
	int constructingBuildings = 0;
	int abandonedBuildings = 0;

	int commercialJobs = 0;
	int commercialPopulation = 0;
	float commercialDemand = 0.5f;
	int industrialJobs = 0;
	int industrialPopulation = 0;
	float industrialDemand = 0.5f;
	int residentialCapacity = 0;
	int population = 0;
	float residentialDemand = 0.5f;

	// Normalized [0, 1] city-wide indices derived from ServiceFieldGrid
	float environment = 0.5f;
	float health = 0.5f;
	float safety = 0.5f;
	float traffic = 0.5f;
	float education = 0.5f;
	float landValue = 0.5f;

	void reset() {
		*this = CityStats{};
	}
};

struct ServiceFieldGrid {
	static constexpr size_t kFieldCount = static_cast<size_t>(ServiceType::Count);

	int width = 0;
	int height = 0;
	std::array<std::vector<float>, kFieldCount> fields;

	void resize(int w, int h);
	void clearBaselines();

	float get(ServiceType type, int x, int y) const;
	void add(ServiceType type, int x, int y, float delta);
	void addRadial(ServiceType type, posi center, float radius, float strength);
};

struct PowerLink {
	posi a;
	posi b;
	bool powered = false;
};

struct Simulation {
	SimClock clock;
	CityStats stats;
	ServiceFieldGrid services;
	EconomyState economy;
	std::vector<PowerLink> powerLinks;

	void reset(sizei mapSize);

	// Advance real-time clock and execute scheduled simulation passes
	ClockTickResult update(float dtSeconds);

	// Full dependency-ordered pass: Road -> Power -> Water -> Services -> RCI
	void runFullUpdate(bool advanceOccupants = true);

	void updateRoadConnectivity();
	void updatePowerNetworks();
	void updateWaterNetworks();
	void updateServiceFields();
};

extern Simulation simulation;
