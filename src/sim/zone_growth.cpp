#include "sim/zone_growth.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_set>
#include <vector>

#include "sim/simulation.h"
#include "world/entities.h"
#include "world/game.h"

namespace {

float randUnit() {
	return static_cast<float>(std::rand() % 10000) / 10000.0f;
}

uint8_t maxLevelForDensity(ZoneDensity zd) {
	switch (zd) {
		case ZoneDensity::Low:
			return 1;
		case ZoneDensity::Medium:
			return 2;
		case ZoneDensity::High:
			return 3;
	}
	return 1;
}

std::vector<plop *> collectZonedBuildings() {
	std::vector<plop *> out;
	if (!tileMap)
		return out;

	std::unordered_set<int> seen;
	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		if (!tileMap[i].isPlop())
			continue;
		int pid = tileMap[i].getPlopId();
		if (!seen.insert(pid).second)
			continue;
		tileBase *inst = registry.getInstance(pid);
		if (inst && inst->getPlop() && inst->getPlop()->building.isZonedBuilding()) {
			out.push_back(inst->getPlop());
		}
	}
	return out;
}

bool canConsolidatePatch(sizei area, ZoneType zt, ZoneDensity zd, uint8_t targetLevel) {
	if (!game.isInBounds(area))
		return false;

	bool anyUnfinishedOrHigher = false;
	bool allValid = true;
	game.tileAreaLoop(area, [&](posi p) {
		tileComplete tc = getComplete(p);
		tilePartial *tp = tc.partial;
		if (!tp || tp->getZoneType() != zt || tp->getZoneDensity() != zd) {
			allValid = false;
			return;
		}
		if (!tp->hasZoneFacing() || !tp->hasPower()) {
			allValid = false;
			return;
		}
		if (zoneRequiresWater(zt, zd) && !tp->hasWater()) {
			allValid = false;
			return;
		}
		if (tc.plop_instance != nullptr) {
			const BuildingProfile &bp = tc.plop_instance->building;
			// Only consolidate empty lots or smaller L1 buildings (never tear down an active multi-tile or >= targetLevel)
			if (!bp.isZonedBuilding() || bp.underConstruction || bp.level >= targetLevel ||
			    tc.plop_instance->size.area() > 1) {
				anyUnfinishedOrHigher = true;
			}
		}
	});

	return allValid && !anyUnfinishedOrHigher;
}

} // namespace

const ZonedBuildingDef &lookupZonedBuilding(ZoneType zt, uint8_t level, int footW, int footH) {
	// Residential catalog
	static const ZonedBuildingDef kResL1_1x1{"Res Cottage",    &res_low_1x1_sprite,  1, 1, 12,  40.0f,  30.0f, 0.00f, 0.0f, 0.05f};
	static const ZonedBuildingDef kResL2_1x1{"Res Apartment",  &res_med_1x1_sprite,  1, 1, 35,  90.0f,  70.0f, 0.02f, 2.0f, 0.06f};
	static const ZonedBuildingDef kResL2_2x1{"Res Mid-Rise",   &res_med_2x1_sprite,  2, 1, 80,  180.0f, 130.0f, 0.03f, 2.0f, 0.08f};
	static const ZonedBuildingDef kResL3_2x2{"Res High-Rise",  &res_high_2x2_sprite, 2, 2, 220, 420.0f, 300.0f, 0.05f, 3.0f, 0.10f};

	// Commercial catalog (reuses textures.png tall_building_sprite for 1x1 High Commercial!)
	static const ZonedBuildingDef kComL1_1x1{"Com Shop",       &com_low_1x1_sprite,   1, 1, 10,  45.0f,  40.0f, 0.02f, 2.0f, 0.06f};
	static const ZonedBuildingDef kComL2_1x1{"Com Offices",    &building4_sprite,     1, 1, 30,  100.0f, 90.0f, 0.03f, 2.0f, 0.08f};
	static const ZonedBuildingDef kComL2_2x1{"Com Plaza",      &com_med_2x1_sprite,   2, 1, 75,  210.0f, 175.0f, 0.04f, 3.0f, 0.10f};
	static const ZonedBuildingDef kComL3_1x1{"Com Tower",      &tall_building_sprite, 1, 1, 95,  260.0f, 220.0f, 0.05f, 3.0f, 0.12f};
	static const ZonedBuildingDef kComL3_2x2{"Com Skyscraper", &com_high_2x2_sprite,  2, 2, 240, 520.0f, 420.0f, 0.06f, 3.0f, 0.14f};

	// Industrial catalog
	static const ZonedBuildingDef kIndL1_1x1{"Ind Workshop",   &ind_low_1x1_sprite,  1, 1, 14,  55.0f,  55.0f, 0.14f, 4.0f, -0.06f};
	static const ZonedBuildingDef kIndL2_2x1{"Ind Warehouse",  &ind_med_2x1_sprite,  2, 1, 65,  190.0f, 180.0f, 0.24f, 5.0f, -0.10f};
	static const ZonedBuildingDef kIndL3_2x2{"Ind Complex",    &ind_high_2x2_sprite, 2, 2, 190, 460.0f, 400.0f, 0.38f, 7.0f, -0.18f};

	if (zt == ZoneType::Residential) {
		if (footW == 2 && footH == 2) return kResL3_2x2;
		if (footW == 2 && footH == 1) return kResL2_2x1;
		return (level >= 2) ? kResL2_1x1 : kResL1_1x1;
	}
	if (zt == ZoneType::Commercial) {
		if (footW == 2 && footH == 2) return kComL3_2x2;
		if (footW == 2 && footH == 1) return kComL2_2x1;
		if (level >= 3) return kComL3_1x1;
		return (level >= 2) ? kComL2_1x1 : kComL1_1x1;
	}
	// Industrial
	if (footW == 2 && footH == 2) return kIndL3_2x2;
	if (footW == 2 && footH == 1) return kIndL2_2x1;
	return kIndL1_1x1;
}

bool zoneRequiresWater(ZoneType zt, ZoneDensity zd) {
	if (zt == ZoneType::Commercial)
		return true;
	return zd != ZoneDensity::Low;
}

float computeLotDesirability(posi p, ZoneType zt) {
	float lv = simulation.services.get(ServiceType::LandValue, p.x, p.y);
	float pol = simulation.services.get(ServiceType::Pollution, p.x, p.y);
	float health = simulation.services.get(ServiceType::Health, p.x, p.y);
	float crime = simulation.services.get(ServiceType::Crime, p.x, p.y);
	float edu = simulation.services.get(ServiceType::Education, p.x, p.y);

	switch (zt) {
		case ZoneType::Residential:
			return std::clamp(0.30f * lv + 0.30f * (1.0f - pol) + 0.20f * health + 0.10f * (1.0f - crime) + 0.10f * edu,
			                  0.05f, 1.0f);
		case ZoneType::Commercial:
			return std::clamp(0.45f * lv + 0.25f * (1.0f - crime) + 0.15f * (1.0f - pol) + 0.15f * edu,
			                  0.05f, 1.0f);
		case ZoneType::Industrial:
			return std::clamp(0.45f * (1.0f - lv * 0.5f) + 0.35f * (1.0f - crime) + 0.20f * (1.0f - pol * 0.2f),
			                  0.10f, 1.0f);
		case ZoneType::None:
			break;
	}
	return 0.5f;
}

bool isZoneTileEligibleForGrowth(posi p) {
	if (!game.isInBounds(p))
		return false;
	tilePartial *tp = getPartial(p);
	if (!tp || !tp->hasZone() || tp->isPlop())
		return false;
	if (!tp->hasZoneFacing() || !tp->hasPower())
		return false;
	if (zoneRequiresWater(tp->getZoneType(), tp->getZoneDensity()) && !tp->hasWater())
		return false;
	return true;
}

plop *spawnZonedBuilding(sizei footprint, ZoneType zt, ZoneDensity zd, uint8_t level) {
	if (!game.isInBounds(footprint) || zt == ZoneType::None)
		return nullptr;

	const ZonedBuildingDef &def = lookupZonedBuilding(zt, level, footprint.width, footprint.height);

	// Clear any existing smaller building plops while preserving underlying zone tiles
	game.clearPlopsOnly(footprint);

	UtilityNode node;
	node.conductsPower = true;
	node.requiresRoad = true;
	node.port(UtilityType::Power) = ResourcePort::Consumer(def.powerDemand, def.powerDemand * 0.5f, def.powerDemand * 0.1f);
	if (zoneRequiresWater(zt, zd) || def.waterDemand > 0.0f) {
		float wDem = zoneRequiresWater(zt, zd) ? def.waterDemand : (def.waterDemand * 0.4f);
		node.port(UtilityType::Water) = ResourcePort::Consumer(wDem, wDem * 0.5f, wDem * 0.1f);
	}
	if (def.pollution > 0.0f && def.pollutionRadius > 0.0f) {
		node.emitters.push_back({ServiceType::Pollution, def.pollution, def.pollutionRadius});
	}
	if (std::fabs(def.landValueBoost) > 1e-4f) {
		node.emitters.push_back({ServiceType::LandValue, def.landValueBoost, 3.0f});
	}

	plop *b = new plop(def.spritePtr, def.width, def.height, false, def.name, std::move(node), false);
	b->size = footprint;

	b->building.zoneType = zt;
	b->building.density = zd;
	b->building.level = level;
	b->building.underConstruction = true;
	b->building.constructionProgress = 0.0f;
	b->building.abandoned = false;
	b->building.outageMonths = 0;
	b->building.capacity = def.capacity;
	b->building.occupants = 0;
	b->building.nominalPowerDemand = b->utility.port(UtilityType::Power).consumption;
	b->building.nominalWaterDemand = b->utility.port(UtilityType::Water).consumption;

	uint32_t seed = static_cast<uint32_t>(footprint.x * 73856093u ^ footprint.y * 19349663u ^
	                                      (b->id * 83492791u) ^ (simulation.clock.totalMonths * 2654435761u));
	b->building.seedStochasticProfile(zt, zd, seed);

	for (tilePartial *tp : game.getPartials(footprint)) {
		if (!tp)
			continue;
		b->copyState(tp);
		tp->setZoneConstructed(true);
		tp->setAnimationProgress(0.0f);
	}

	graphicsUpdate = true;
	return b;
}

int advanceConstruction(float progressDelta) {
	int completed = 0;
	for (plop *b : collectZonedBuildings()) {
		if (!b->building.underConstruction)
			continue;

		b->building.constructionProgress = std::min(1.0f, b->building.constructionProgress + progressDelta);
		for (tilePartial *tp : game.getPartials(b->size)) {
			if (tp)
				tp->setAnimationProgress(b->building.constructionProgress);
		}

		if (b->building.constructionProgress >= 1.0f) {
			b->building.underConstruction = false;
			b->building.occupants = std::max(1, static_cast<int>(b->building.capacity * 0.8f));
			completed++;
		}
		graphicsUpdate = true;
	}
	return completed;
}

void updateRciStatsAndDemand(bool advanceOccupants) {
	CityStats &st = simulation.stats;
	st.population = 0;
	st.residentialCapacity = 0;
	st.commercialJobs = 0;
	st.commercialPopulation = 0;
	st.industrialJobs = 0;
	st.industrialPopulation = 0;
	st.constructingBuildings = 0;
	st.abandonedBuildings = 0;

	for (plop *b : collectZonedBuildings()) {
		const BuildingProfile &bp = b->building;
		if (bp.underConstruction) {
			st.constructingBuildings++;
			continue;
		}
		if (bp.abandoned) {
			st.abandonedBuildings++;
			continue;
		}

		if (advanceOccupants) {
			// Gently fill active buildings toward capacity based on desirability & utility satisfaction
			int targetOcc = bp.capacity;
			if (!b->utility.watered && !zoneRequiresWater(bp.zoneType, bp.density)) {
				targetOcc = std::max(1, static_cast<int>(bp.capacity * 0.75f));
			}
			if (b->building.occupants < targetOcc) {
				int step = std::max(1, (targetOcc - b->building.occupants + 2) / 3);
				b->building.occupants = std::min(targetOcc, b->building.occupants + step);
			} else if (b->building.occupants > targetOcc) {
				b->building.occupants = targetOcc;
			}
		}

		switch (bp.zoneType) {
			case ZoneType::Residential:
				st.residentialCapacity += bp.capacity;
				st.population += bp.occupants;
				break;
			case ZoneType::Commercial:
				st.commercialJobs += bp.capacity;
				st.commercialPopulation += bp.occupants;
				break;
			case ZoneType::Industrial:
				st.industrialJobs += bp.capacity;
				st.industrialPopulation += bp.occupants;
				break;
			case ZoneType::None:
				break;
		}
	}

	// R <-> C <-> I feedback demand curves clamped to [0, 1]
	// Starter cities have strong baseline R + I demand so development ignites naturally.
	float totalJobs = static_cast<float>(st.commercialJobs + st.industrialJobs);
	float pop = static_cast<float>(st.population);

	float jobPressure = (totalJobs + 40.0f) / (pop * 0.65f + 45.0f);
	float envFactor = 0.5f + 0.5f * (0.4f * st.environment + 0.3f * st.health + 0.3f * st.safety);
	float resTaxMod = simulation.economy.taxDemandModifier(ZoneType::Residential);
	st.residentialDemand = std::clamp((0.45f * jobPressure * envFactor + 0.15f) * resTaxMod, 0.05f, 1.0f);

	// Commercial thrives as population grows and people spend
	float desiredComJobs = pop * 0.35f + 15.0f;
	float comRatio = desiredComJobs / (static_cast<float>(st.commercialJobs) + 20.0f);
	float comTaxMod = simulation.economy.taxDemandModifier(ZoneType::Commercial);
	st.commercialDemand = std::clamp((0.40f * comRatio * (0.6f + 0.4f * st.landValue) + 0.10f) * comTaxMod, 0.05f, 1.0f);

	// Industrial supplies early jobs and scales with population
	float desiredIndJobs = pop * 0.32f + 25.0f;
	float indRatio = desiredIndJobs / (static_cast<float>(st.industrialJobs) + 25.0f);
	float indTaxMod = simulation.economy.taxDemandModifier(ZoneType::Industrial);
	st.industrialDemand = std::clamp((0.45f * indRatio + 0.15f) * indTaxMod, 0.05f, 1.0f);
}

void stepZoneGrowth(bool monthlyTick) {
	if (!tileMap)
		return;

	advanceConstruction(0.35f);

	// 1. Probabilistic abandonment & recovery on monthly ticks
	if (monthlyTick) {
		for (plop *b : collectZonedBuildings()) {
			BuildingProfile &bp = b->building;
			if (bp.underConstruction)
				continue;

			bool needsWater = zoneRequiresWater(bp.zoneType, bp.density);
			bool hasGridPower = false;
			bool hasGridWater = false;
			for (tilePartial *tp : game.getPartials(b->size)) {
				if (tp && tp->hasPower()) hasGridPower = true;
				if (tp && tp->hasWater()) hasGridWater = true;
			}
			bool utilitiesOk = bp.abandoned
				                   ? (hasGridPower && b->utility.roadConnected && (!needsWater || hasGridWater))
				                   : (b->utility.powered && b->utility.roadConnected && (!needsWater || b->utility.watered));

			if (!utilitiesOk) {
				bp.outageMonths++;
				if (!bp.abandoned) {
					// Probabilistic abandonment curve softened by offGridTolerance (no rigid cliff!)
					float pAbandon = std::clamp((static_cast<float>(bp.outageMonths) - 0.5f) * 0.35f *
					                            (1.0f - 0.65f * bp.offGridTolerance),
					                            0.05f, 0.90f);
					if (randUnit() < pAbandon) {
						bp.abandoned = true;
						bp.occupants = 0;
						b->utility.port(UtilityType::Power).consumption = 0.0f;
						b->utility.port(UtilityType::Water).consumption = 0.0f;
						graphicsUpdate = true;
					}
				}
			} else {
				bp.outageMonths = 0;
				if (bp.abandoned) {
					// Probabilistic recovery when utilities return
					float demand = (bp.zoneType == ZoneType::Residential)
						               ? simulation.stats.residentialDemand
						               : ((bp.zoneType == ZoneType::Commercial)
							                  ? simulation.stats.commercialDemand
							                  : simulation.stats.industrialDemand);
					float pRecover = std::clamp(0.45f + 0.45f * demand, 0.25f, 0.95f);
					if (randUnit() < pRecover) {
						bp.abandoned = false;
						bp.occupants = std::max(1, bp.capacity / 2);
						b->utility.port(UtilityType::Power).consumption = bp.nominalPowerDemand;
						b->utility.port(UtilityType::Water).consumption = bp.nominalWaterDemand;
						graphicsUpdate = true;
					}
				}
			}
		}
	}

	updateRciStatsAndDemand();

	if (!monthlyTick)
		return;

	// 2. Collect candidate zoned lots (empty eligible lots + upgradeable L1/L2 lot IDs)
	std::vector<posi> emptyCandidates;
	std::vector<int> upgradeCandidateIds;

	for (int y = 0; y < tileMapHeight; y++) {
		for (int x = 0; x < tileMapWidth; x++) {
			posi p{x, y};
			if (isZoneTileEligibleForGrowth(p)) {
				emptyCandidates.push_back(p);
			}
		}
	}

	for (plop *b : collectZonedBuildings()) {
		const BuildingProfile &bp = b->building;
		if (bp.underConstruction || bp.abandoned)
			continue;
		if (bp.level < maxLevelForDensity(bp.density)) {
			bool needsWater = zoneRequiresWater(bp.zoneType, bp.density);
			if (b->utility.powered && b->utility.roadConnected && (!needsWater || b->utility.watered)) {
				upgradeCandidateIds.push_back(b->id);
			}
		}
	}

	auto demandFor = [&](ZoneType zt) -> float {
		switch (zt) {
			case ZoneType::Residential: return simulation.stats.residentialDemand;
			case ZoneType::Commercial: return simulation.stats.commercialDemand;
			case ZoneType::Industrial: return simulation.stats.industrialDemand;
			case ZoneType::None: break;
		}
		return 0.0f;
	};

	// Cap growth actions per month so development unfolds organically
	constexpr int kMaxSpawnsPerMonth = 10;
	int spawned = 0;

	// Shuffle candidates cheaply using rand() swaps
	for (size_t i = emptyCandidates.size(); i > 1; i--) {
		size_t j = static_cast<size_t>(std::rand()) % i;
		std::swap(emptyCandidates[i - 1], emptyCandidates[j]);
	}

	for (const posi &p : emptyCandidates) {
		if (spawned >= kMaxSpawnsPerMonth)
			break;
		// Re-check eligibility in case a previous consolidation covered this tile
		if (!isZoneTileEligibleForGrowth(p))
			continue;

		tilePartial *tp = getPartial(p);
		ZoneType zt = tp->getZoneType();
		ZoneDensity zd = tp->getZoneDensity();
		float demand = demandFor(zt);
		float des = computeLotDesirability(p, zt);
		float waterBonus = tp->hasWater() ? 1.25f : 0.85f;
		float prob = std::clamp(demand * (0.35f + 0.65f * des) * waterBonus, 0.05f, 0.90f);

		if (randUnit() >= prob)
			continue;

		// Try multi-tile consolidation on Med/High density when demand & desirability are solid
		bool placed = false;
		if (zd == ZoneDensity::High && demand > 0.40f && des > 0.40f &&
		    canConsolidatePatch({p.x, p.y, 2, 2}, zt, zd, 3) && randUnit() < 0.45f) {
			spawnZonedBuilding({p.x, p.y, 2, 2}, zt, zd, 3);
			placed = true;
		} else if (zd != ZoneDensity::Low && demand > 0.35f &&
		           canConsolidatePatch({p.x, p.y, 2, 1}, zt, zd, 2) && randUnit() < 0.40f) {
			spawnZonedBuilding({p.x, p.y, 2, 1}, zt, zd, 2);
			placed = true;
		}

		if (!placed) {
			spawnZonedBuilding({p.x, p.y, 1, 1}, zt, zd, 1);
		}
		spawned++;
	}

	// 3. Probabilistic upgrades & consolidations on existing healthy buildings
	constexpr int kMaxUpgradesPerMonth = 4;
	int upgraded = 0;
	for (int bid : upgradeCandidateIds) {
		if (upgraded >= kMaxUpgradesPerMonth)
			break;
		// Safe ID lookup: an earlier consolidation may have replaced and freed this plop
		tileBase *inst = registry.getInstance(bid);
		plop *b = inst ? inst->getPlop() : nullptr;
		if (!b || !b->building.isZonedBuilding() || b->building.underConstruction || b->building.abandoned)
			continue;

		ZoneType zt = b->building.zoneType;
		ZoneDensity zd = b->building.density;
		uint8_t nextLevel = static_cast<uint8_t>(b->building.level + 1);
		posi p = b->size.start();
		float demand = demandFor(zt);
		float des = computeLotDesirability(p, zt);
		float prob = std::clamp(demand * des * 0.40f, 0.02f, 0.60f);
		if (randUnit() >= prob)
			continue;

		if (nextLevel >= 3 && canConsolidatePatch({p.x, p.y, 2, 2}, zt, zd, 3)) {
			spawnZonedBuilding({p.x, p.y, 2, 2}, zt, zd, 3);
			upgraded++;
		} else if (nextLevel == 2 && canConsolidatePatch({p.x, p.y, 2, 1}, zt, zd, 2)) {
			spawnZonedBuilding({p.x, p.y, 2, 1}, zt, zd, 2);
			upgraded++;
		} else if (b->size.width == 1 && b->size.height == 1) {
			spawnZonedBuilding({p.x, p.y, 1, 1}, zt, zd, nextLevel);
			upgraded++;
		}
	}

	updateRciStatsAndDemand();
}
