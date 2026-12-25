#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "sim/economy.h"

enum class UtilityType : uint8_t {
	Power = 0,
	Water = 1,
	Gas = 2,
	Count = 3
};

enum class ServiceType : uint8_t {
	Pollution = 0,
	Crime = 1,
	Health = 2,
	Education = 3,
	LandValue = 4,
	Count = 5
};

/*
Value-typed utility resource port modeled after City.txt.
A single building can simultaneously produce one utility (e.g. Water)
and consume another (e.g. Power) with optional local storage buffering.
*/
struct ResourcePort {
	float productionMax = 0.0f;
	float production = 0.0f;
	float consumption = 0.0f;
	float consumptionMin = 0.0f;
	float storage = 0.0f;
	float storageMax = 0.0f;
	float available = 0.0f;
	bool sharesWithNetwork = true;

	static ResourcePort Producer(float maxProduction, float maxStorage = 0.0f) {
		ResourcePort p;
		p.productionMax = maxProduction;
		p.production = maxProduction;
		p.storageMax = maxStorage;
		p.storage = maxStorage;
		p.sharesWithNetwork = true;
		return p;
	}

	static ResourcePort Consumer(float demand, float minDemand = 0.0f, float maxStorage = 0.0f) {
		ResourcePort p;
		p.consumption = demand;
		p.consumptionMin = minDemand;
		p.storageMax = maxStorage;
		p.sharesWithNetwork = true;
		return p;
	}

	bool isProducer() const {
		return sharesWithNetwork && productionMax > 0.0f;
	}
	bool isConsumer() const {
		return consumption > 0.0f;
	}
	bool isActive() const {
		return isProducer() || isConsumer();
	}

	// Effective demand including headroom to refill local storage
	float totalDemand() const {
		if (!isConsumer())
			return 0.0f;
		float storageNeed = std::max(0.0f, storageMax - storage);
		return consumption + storageNeed;
	}

	// Maximum output this producer can supply (production scaled by efficiency + storage)
	float effectiveSupplyCap(float efficiencyScale = 1.0f) const {
		if (!isProducer())
			return 0.0f;
		return std::max(0.0f, productionMax * efficiencyScale) + storage;
	}

	// Satisfaction ratio in [0, 1] after balancing
	float satisfactionRatio() const {
		if (!isConsumer())
			return 1.0f;
		float totalUsable = available + storage;
		if (consumption <= 0.0f)
			return 1.0f;
		return std::clamp(totalUsable / consumption, 0.0f, 1.0f);
	}

	bool isSatisfied() const {
		if (!isConsumer())
			return true;
		float threshold = (consumptionMin > 0.0f) ? consumptionMin : (consumption * 0.99f);
		return (available + storage) >= threshold;
	}

	// Settle consumer consumption/storage at the end of a balance cycle
	void settleConsumer() {
		if (!isConsumer())
			return;
		float net = available - consumption;
		if (net >= 0.0f) {
			storage = std::min(storageMax, storage + net);
		} else {
			storage = std::max(0.0f, storage + net);
		}
	}

	// Settle producer output/storage given requested draw from the network
	void settleProducer(float requestedDraw, float efficiencyScale = 1.0f) {
		if (!isProducer())
			return;
		float maxOut = std::max(0.0f, productionMax * efficiencyScale);
		if (requestedDraw <= maxOut) {
			production = requestedDraw;
			float surplus = maxOut - requestedDraw;
			storage = std::min(storageMax, storage + surplus);
		} else {
			production = maxOut;
			float fromStorage = requestedDraw - maxOut;
			storage = std::max(0.0f, storage - fromStorage);
		}
	}
};

struct ServiceEmitter {
	ServiceType type = ServiceType::LandValue;
	float strength = 0.0f; // positive increases the field, negative reduces it
	float radius = 0.0f;
};

struct UtilityNode {
	std::array<ResourcePort, static_cast<size_t>(UtilityType::Count)> ports{};
	std::vector<ServiceEmitter> emitters;

	bool conductsPower = false;
	int powerTransmitRadius = 0; // Pylon-to-pylon wireless transmission radius (tiles)
	bool requiresPowerForWater = false;
	bool requiresRoad = false;
	bool providesFireCoverage = false;
	float fireCoverageRadius = 0.0f;

	BudgetDept department = BudgetDept::None;
	float funding = 1.0f;
	float efficiency = 1.0f;
	float monthlyCost = 0.0f;

	// Live status populated by Simulation passes
	bool powered = true;
	bool watered = true;
	bool roadConnected = true;
	float powerRatio = 1.0f;
	float waterRatio = 1.0f;

	ResourcePort &port(UtilityType type) {
		return ports[static_cast<size_t>(type)];
	}
	const ResourcePort &port(UtilityType type) const {
		return ports[static_cast<size_t>(type)];
	}

	bool needsPower() const { return port(UtilityType::Power).isConsumer(); }
	bool needsWater() const { return port(UtilityType::Water).isConsumer(); }
	bool producesPower() const { return port(UtilityType::Power).isProducer(); }
	bool producesWater() const { return port(UtilityType::Water).isProducer(); }

	bool hasWarning() const {
		return (needsPower() && !powered) ||
		       (needsWater() && !watered) ||
		       (requiresRoad && !roadConnected);
	}
};
