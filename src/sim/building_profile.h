#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "world/tile_data.h"

/*
Forward-compatible per-building profile embedded by value in `plop`.

Stores Milestone 5.1 zone development state (zone type, density, level,
construction progress, abandonment, capacity/occupants) alongside Phase 6
O(1) stochastic distribution fields (citizen wealth/spending/off-grid axes
and corporate firm archetype mix + reserves) so future phases plug in cleanly
without rewriting the entity layout or save schema.
*/
struct BuildingProfile {
	ZoneType zoneType = ZoneType::None;
	ZoneDensity density = ZoneDensity::Low;
	uint8_t level = 0; // 0 = non-zoned plop, 1..3 = developed building tier

	bool underConstruction = false;
	float constructionProgress = 0.0f; // 0..1

	bool abandoned = false;
	int outageMonths = 0;

	int capacity = 0;  // Max residents (R) or jobs (C/I)
	int occupants = 0; // Active residents or employed workers

	// Saved nominal demands so abandoned buildings can pause draw and restore cleanly
	float nominalWaterDemand = 0.0f;
	float nominalPowerDemand = 0.0f;

	// Phase 6 stochastic citizen distribution hooks (sum to 1.0)
	// wealthDist:   [0]=Low,   [1]=Mid,      [2]=High
	// spendingDist: [0]=Hoard, [1]=Balanced, [2]=Overspend
	std::array<float, 3> wealthDist = {0.50f, 0.35f, 0.15f};
	std::array<float, 3> spendingDist = {0.20f, 0.60f, 0.20f};
	float offGridTolerance = 0.15f; // 0..1 resilience to utility outages

	// Phase 6 corporate distribution hooks (sum to 1.0)
	// firmMix: [0]=LocalStartup, [1]=Franchise, [2]=Speculator, [3]=Resilient
	std::array<float, 4> firmMix = {0.35f, 0.35f, 0.15f, 0.15f};
	float cashReserves = 100.0f;

	bool isZonedBuilding() const {
		return zoneType != ZoneType::None && level > 0;
	}

	bool isActive() const {
		return isZonedBuilding() && !underConstruction && !abandoned;
	}

	void seedStochasticProfile(ZoneType zt, ZoneDensity zd, uint32_t seed) {
		auto nextUnit = [&]() -> float {
			seed = seed * 1664525u + 1013904223u;
			return static_cast<float>((seed >> 8) & 0xFFFFu) / 65535.0f;
		};

		float dBias = static_cast<float>(static_cast<uint8_t>(zd)) * 0.15f;

		// Wealth distribution with stochastic noise (allows low-wealth in high-density and vice versa)
		float wHigh = std::clamp(0.10f + dBias + (nextUnit() - 0.5f) * 0.25f, 0.02f, 0.85f);
		float wMid = std::clamp(0.35f + (nextUnit() - 0.5f) * 0.25f, 0.05f, 0.85f);
		float wLow = std::max(0.05f, 1.0f - wHigh - wMid);
		float wSum = wLow + wMid + wHigh;
		wealthDist = {wLow / wSum, wMid / wSum, wHigh / wSum};

		// Decoupled spending style (hoard vs balanced vs overspend)
		float sHoard = std::clamp(0.18f + (nextUnit() - 0.5f) * 0.30f, 0.02f, 0.80f);
		float sOver = std::clamp(0.22f + (nextUnit() - 0.5f) * 0.30f, 0.02f, 0.80f);
		float sBal = std::max(0.05f, 1.0f - sHoard - sOver);
		float sSum = sHoard + sBal + sOver;
		spendingDist = {sHoard / sSum, sBal / sSum, sOver / sSum};

		// Off-grid / outage tolerance (higher in Low density, stochastic outliers everywhere)
		float baseTol = (zd == ZoneDensity::Low) ? 0.30f : ((zd == ZoneDensity::Medium) ? 0.15f : 0.08f);
		offGridTolerance = std::clamp(baseTol + (nextUnit() - 0.35f) * 0.40f, 0.02f, 0.85f);

		// Corporate mix for C/I
		if (zt == ZoneType::Commercial || zt == ZoneType::Industrial) {
			float fStart = std::clamp(0.30f + (nextUnit() - 0.5f) * 0.30f, 0.05f, 0.80f);
			float fFran = std::clamp(0.35f + (nextUnit() - 0.5f) * 0.30f, 0.05f, 0.80f);
			float fSpec = std::clamp(0.15f + (nextUnit() - 0.5f) * 0.20f, 0.02f, 0.60f);
			float fRes = std::max(0.05f, 1.0f - fStart - fFran - fSpec);
			float fSum = fStart + fFran + fSpec + fRes;
			firmMix = {fStart / fSum, fFran / fSum, fSpec / fSum, fRes / fSum};
			cashReserves = 80.0f + dBias * 400.0f + nextUnit() * 120.0f;
		}
	}
};
