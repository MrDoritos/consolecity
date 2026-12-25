#include "sim/simulation.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <unordered_set>

#include "sim/zone_growth.h"
#include "world/entities.h"
#include "world/game.h"
#include "world/zoning.h"

Simulation simulation;

namespace {

int tileIndex(int x, int y) {
	return y * tileMapWidth + x;
}

bool isRoadPlop(const plop *p) {
	return p != nullptr && p->typeId == 1;
}

std::vector<plop *> collectUniqueMapPlops() {
	std::vector<plop *> result;
	if (!tileMap)
		return result;

	std::unordered_set<int> seen;
	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		if (!tileMap[i].isPlop())
			continue;
		int pid = tileMap[i].getPlopId();
		if (!seen.insert(pid).second)
			continue;
		tileBase *inst = registry.getInstance(pid);
		if (inst != nullptr && inst->getPlop() != nullptr) {
			result.push_back(inst->getPlop());
		}
	}
	return result;
}

bool isPowerConductingTile(int x, int y) {
	if (!game.isInBounds(posi{x, y}))
		return false;
	tileComplete tc = getComplete(x, y);
	return tc.plop_instance != nullptr && tc.plop_instance->utility.conductsPower;
}

int powerTransmitRadiusAt(int x, int y) {
	if (!game.isInBounds(posi{x, y}))
		return 0;
	tileComplete tc = getComplete(x, y);
	return tc.plop_instance ? tc.plop_instance->utility.powerTransmitRadius : 0;
}

bool isPipeTile(int x, int y) {
	if (!game.isInBounds(posi{x, y}))
		return false;
	tilePartial *tp = getPartial(x, y);
	return tp != nullptr && tp->hasUnderground(UNDERGROUND_WATER_PIPE);
}

} // namespace

void ServiceFieldGrid::resize(int w, int h) {
	width = std::max(0, w);
	height = std::max(0, h);
	size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
	for (auto &field : fields) {
		field.assign(count, 0.0f);
	}
	clearBaselines();
}

void ServiceFieldGrid::clearBaselines() {
	size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
	if (count == 0)
		return;
	std::fill(fields[static_cast<size_t>(ServiceType::Pollution)].begin(),
	          fields[static_cast<size_t>(ServiceType::Pollution)].end(), 0.05f);
	std::fill(fields[static_cast<size_t>(ServiceType::Crime)].begin(),
	          fields[static_cast<size_t>(ServiceType::Crime)].end(), 0.10f);
	std::fill(fields[static_cast<size_t>(ServiceType::Health)].begin(),
	          fields[static_cast<size_t>(ServiceType::Health)].end(), 0.65f);
	std::fill(fields[static_cast<size_t>(ServiceType::Education)].begin(),
	          fields[static_cast<size_t>(ServiceType::Education)].end(), 0.50f);
	std::fill(fields[static_cast<size_t>(ServiceType::LandValue)].begin(),
	          fields[static_cast<size_t>(ServiceType::LandValue)].end(), 0.50f);
}

float ServiceFieldGrid::get(ServiceType type, int x, int y) const {
	if (x < 0 || x >= width || y < 0 || y >= height)
		return 0.0f;
	return fields[static_cast<size_t>(type)][static_cast<size_t>(y * width + x)];
}

void ServiceFieldGrid::add(ServiceType type, int x, int y, float delta) {
	if (x < 0 || x >= width || y < 0 || y >= height)
		return;
	float &cell = fields[static_cast<size_t>(type)][static_cast<size_t>(y * width + x)];
	cell = std::clamp(cell + delta, 0.0f, 1.0f);
}

void ServiceFieldGrid::addRadial(ServiceType type, posi center, float radius, float strength) {
	if (radius <= 0.0f || std::fabs(strength) < 1e-5f)
		return;
	int r = static_cast<int>(std::ceil(radius));
	int minX = std::max(0, center.x - r);
	int maxX = std::min(width - 1, center.x + r);
	int minY = std::max(0, center.y - r);
	int maxY = std::min(height - 1, center.y + r);

	for (int y = minY; y <= maxY; y++) {
		for (int x = minX; x <= maxX; x++) {
			float dx = static_cast<float>(x - center.x);
			float dy = static_cast<float>(y - center.y);
			float dist = std::sqrt(dx * dx + dy * dy);
			if (dist >= radius)
				continue;
			float weight = 1.0f - (dist / radius);
			add(type, x, y, strength * weight);
		}
	}
}

void Simulation::reset(sizei mapSize) {
	EconomyMode keepMode = economy.mode;
	clock.reset();
	stats.reset();
	services.resize(mapSize.width, mapSize.height);
	economy.reset(keepMode);
	powerLinks.clear();
}

ClockTickResult Simulation::update(float dtSeconds) {
	ClockTickResult tick = clock.advance(dtSeconds);

	if (tick.monthChanged()) {
		stepZoneGrowth(true);
		runFullUpdate();
		economy.stepMonthly();
		graphicsUpdate = true;
	} else if (tick.dayChanged()) {
		if (advanceConstruction(0.35f) > 0) {
			runFullUpdate();
			graphicsUpdate = true;
		} else if (clock.day == 1 || clock.day == 15) {
			runFullUpdate();
			graphicsUpdate = true;
		}
	}

	return tick;
}

void Simulation::runFullUpdate(bool advanceOccupants) {
	if (!tileMap)
		return;

	economy.applyDepartmentFunding();
	updateRoadConnectivity();
	updatePowerNetworks();
	updateWaterNetworks();
	updateServiceFields();
	updateRciStatsAndDemand(advanceOccupants);
}

void Simulation::updateRoadConnectivity() {
	stats.roadTiles = 0;
	stats.buildingsTotal = 0;
	stats.buildingsWithRoad = 0;

	int total = tileMapWidth * tileMapHeight;
	for (int i = 0; i < total; i++) {
		tileMap[i].setRoad(false);
	}

	// Mark road tiles and tiles within 2 tiles of any road as road-accessible
	std::vector<posi> roadCells;
	for (int y = 0; y < tileMapHeight; y++) {
		for (int x = 0; x < tileMapWidth; x++) {
			tileComplete tc = getComplete(x, y);
			if (isRoadPlop(tc.plop_instance)) {
				stats.roadTiles++;
				roadCells.push_back({x, y});
			}
		}
	}

	constexpr int kRoadAccessRadius = 2;
	for (const posi &rc : roadCells) {
		for (int dx = -kRoadAccessRadius; dx <= kRoadAccessRadius; dx++) {
			for (int dy = -kRoadAccessRadius; dy <= kRoadAccessRadius; dy++) {
				if (std::abs(dx) + std::abs(dy) > kRoadAccessRadius)
					continue;
				posi p{rc.x + dx, rc.y + dy};
				if (game.isInBounds(p)) {
					getPartial(p)->setRoad(true);
				}
			}
		}
	}

	for (plop *p : collectUniqueMapPlops()) {
		if (!p->utility.requiresRoad) {
			p->utility.roadConnected = true;
			continue;
		}
		stats.buildingsTotal++;
		bool connected = false;
		game.tileAreaLoop(p->size, [&](posi tilePos) {
			tilePartial *tp = getPartial(tilePos);
			if (tp != nullptr && tp->hasRoad())
				connected = true;
		});
		p->utility.roadConnected = connected;
		if (connected)
			stats.buildingsWithRoad++;
	}

	updateAllZoneFacings();
}

void Simulation::updatePowerNetworks() {
	stats.power = NetworkStats{};
	stats.buildingsWithPower = 0;
	powerLinks.clear();

	int total = tileMapWidth * tileMapHeight;
	for (int i = 0; i < total; i++) {
		tileMap[i].setPower(false);
	}

	std::vector<plop *> allPlops = collectUniqueMapPlops();
	std::vector<posi> pylonTiles;
	for (plop *p : allPlops) {
		ResourcePort &pw = p->utility.port(UtilityType::Power);
		pw.available = 0.0f;
		if (pw.isConsumer()) {
			p->utility.powered = false;
			p->utility.powerRatio = 0.0f;
		} else {
			p->utility.powered = true;
			p->utility.powerRatio = 1.0f;
		}
		if (p->utility.powerTransmitRadius > 0) {
			pylonTiles.push_back(p->size.start());
		}
	}

	// Precompute pylon-to-pylon transmission adjacency within transmit radius
	std::unordered_map<int, std::vector<posi>> pylonAdj;
	for (size_t i = 0; i < pylonTiles.size(); i++) {
		int r1 = powerTransmitRadiusAt(pylonTiles[i].x, pylonTiles[i].y);
		for (size_t j = i + 1; j < pylonTiles.size(); j++) {
			int r2 = powerTransmitRadiusAt(pylonTiles[j].x, pylonTiles[j].y);
			int maxR = std::max(r1, r2);
			int distSq = pylonTiles[i].distsq(pylonTiles[j]);
			if (distSq > 0 && distSq <= maxR * maxR) {
				pylonAdj[tileIndex(pylonTiles[i].x, pylonTiles[i].y)].push_back(pylonTiles[j]);
				pylonAdj[tileIndex(pylonTiles[j].x, pylonTiles[j].y)].push_back(pylonTiles[i]);
				powerLinks.push_back({pylonTiles[i], pylonTiles[j], false});
			}
		}
	}

	// SimCity-style hybrid power grid:
	// Power flows across contiguous power-conducting tiles AND jumps between pylons within transmit radius.
	std::vector<uint8_t> visited(static_cast<size_t>(total), 0);

	for (int y = 0; y < tileMapHeight; y++) {
		for (int x = 0; x < tileMapWidth; x++) {
			int idx = tileIndex(x, y);
			if (visited[idx] || !isPowerConductingTile(x, y))
				continue;

			// Iterative BFS across adjacent conducting tiles + pylon transmission hops
			std::vector<posi> componentTiles;
			std::queue<posi> q;
			visited[idx] = 1;
			q.push({x, y});

			std::vector<plop *> producers;
			std::vector<plop *> consumers;
			std::unordered_set<int> seenPlops;

			while (!q.empty()) {
				posi cur = q.front();
				q.pop();
				componentTiles.push_back(cur);

				tileComplete tc = getComplete(cur);
				if (tc.plop_instance != nullptr && seenPlops.insert(tc.plop_instance->id).second) {
					plop *pl = tc.plop_instance;
					const ResourcePort &pw = pl->utility.port(UtilityType::Power);
					if (pw.isProducer())
						producers.push_back(pl);
					if (pw.isConsumer())
						consumers.push_back(pl);
				}

				posi neighbors[4] = {cur.north(), cur.east(), cur.south(), cur.west()};
				for (const posi &nb : neighbors) {
					if (!game.isInBounds(nb))
						continue;
					int nIdx = tileIndex(nb.x, nb.y);
					if (!visited[nIdx] && isPowerConductingTile(nb.x, nb.y)) {
						visited[nIdx] = 1;
						q.push(nb);
					} else if (isRoadPlop(getComplete(nb).plop_instance)) {
						// Power jumps cleanly across a 1-tile road/street between developed lots
						posi across = nb.add(nb.sub(cur));
						if (game.isInBounds(across)) {
							int aIdx = tileIndex(across.x, across.y);
							if (!visited[aIdx] && isPowerConductingTile(across.x, across.y)) {
								visited[aIdx] = 1;
								q.push(across);
							}
						}
					}
				}

				auto it = pylonAdj.find(tileIndex(cur.x, cur.y));
				if (it != pylonAdj.end()) {
					for (const posi &targetPylon : it->second) {
						int tIdx = tileIndex(targetPylon.x, targetPylon.y);
						if (!visited[tIdx]) {
							visited[tIdx] = 1;
							q.push(targetPylon);
						}
					}
				}
			}

			if (producers.empty())
				continue;

			stats.power.networks++;

			// Even distribution (City.txt Power scheme)
			float netMaxSupply = 0.0f;
			for (plop *prod : producers) {
				float eff = std::clamp(prod->utility.funding * prod->utility.efficiency, 0.0f, 1.0f);
				netMaxSupply += prod->utility.port(UtilityType::Power).effectiveSupplyCap(eff);
			}

			float netDemand = 0.0f;
			for (plop *cons : consumers) {
				netDemand += cons->utility.port(UtilityType::Power).totalDemand();
			}

			stats.power.maxSupply += netMaxSupply;
			stats.power.demand += netDemand;
			stats.power.connectedConsumers += static_cast<int>(consumers.size());

			float ratio = (netDemand > 0.0f) ? std::clamp(netMaxSupply / netDemand, 0.0f, 1.0f) : 1.0f;
			float totalDelivered = std::min(netMaxSupply, netDemand);
			stats.power.supply += netMaxSupply;
			stats.power.used += totalDelivered;

			// Distribute production load proportionally across producers
			for (plop *prod : producers) {
				float eff = std::clamp(prod->utility.funding * prod->utility.efficiency, 0.0f, 1.0f);
				ResourcePort &pw = prod->utility.port(UtilityType::Power);
				float cap = pw.effectiveSupplyCap(eff);
				float share = (netMaxSupply > 0.0f) ? (totalDelivered * (cap / netMaxSupply)) : 0.0f;
				pw.settleProducer(share, eff);
			}

			// Evenly distribute available power to consumers
			for (plop *cons : consumers) {
				ResourcePort &pw = cons->utility.port(UtilityType::Power);
				pw.available = pw.totalDemand() * ratio;
				cons->utility.powerRatio = pw.satisfactionRatio();
				cons->utility.powered = pw.isSatisfied();
				pw.settleConsumer();
				if (cons->utility.powered) {
					stats.power.satisfiedConsumers++;
				}
			}

			// Mark powered grid tiles when grid has supply, plus nearby empty zoned tiles so zones can ignite
			if (netMaxSupply > 0.0f) {
				constexpr int kZonePowerReach = 2;
				for (const posi &tilePos : componentTiles) {
					tileComplete tc = getComplete(tilePos);
					bool tilePowered = true;
					if (tc.plop_instance && tc.plop_instance->utility.needsPower()) {
						tilePowered = tc.plop_instance->utility.powered;
					}
					if (tilePowered) {
						getPartial(tilePos)->setPower(true);
						for (int dx = -kZonePowerReach; dx <= kZonePowerReach; dx++) {
							for (int dy = -kZonePowerReach; dy <= kZonePowerReach; dy++) {
								posi zp{tilePos.x + dx, tilePos.y + dy};
								if (!game.isInBounds(zp))
									continue;
								tilePartial *ztp = getPartial(zp);
								if (ztp && ztp->hasZone() && !ztp->isPlop()) {
									ztp->setPower(true);
								}
							}
						}
					}
				}
			}
		}
	}

	// Mark active status on pylon transmission links for Power overlay rendering
	for (PowerLink &link : powerLinks) {
		tilePartial *pa = getPartial(link.a);
		tilePartial *pb = getPartial(link.b);
		link.powered = (pa && pa->hasPower()) && (pb && pb->hasPower());
	}

	for (plop *p : allPlops) {
		if (p->utility.requiresRoad && p->utility.powered)
			stats.buildingsWithPower++;
	}
}

void Simulation::updateWaterNetworks() {
	stats.water = NetworkStats{};
	stats.buildingsWithWater = 0;

	int total = tileMapWidth * tileMapHeight;
	for (int i = 0; i < total; i++) {
		tileMap[i].setWater(false);
	}

	std::vector<plop *> allPlops = collectUniqueMapPlops();
	for (plop *p : allPlops) {
		ResourcePort &wt = p->utility.port(UtilityType::Water);
		wt.available = 0.0f;
		if (wt.isConsumer()) {
			p->utility.watered = false;
			p->utility.waterRatio = 0.0f;
		} else {
			p->utility.watered = true;
			p->utility.waterRatio = 1.0f;
		}
	}

	constexpr int kWaterServiceRadius = 5;
	std::vector<uint8_t> visited(static_cast<size_t>(total), 0);

	// Walk connected underground water pipe components
	for (int y = 0; y < tileMapHeight; y++) {
		for (int x = 0; x < tileMapWidth; x++) {
			int idx = tileIndex(x, y);
			if (visited[idx] || !isPipeTile(x, y))
				continue;

			std::vector<posi> pipeTiles;
			std::queue<posi> q;
			visited[idx] = 1;
			q.push({x, y});

			std::vector<plop *> producers;
			std::unordered_set<int> seenProducers;

			while (!q.empty()) {
				posi cur = q.front();
				q.pop();
				pipeTiles.push_back(cur);

				tileComplete tc = getComplete(cur);
				if (tc.plop_instance != nullptr && tc.plop_instance->utility.producesWater()) {
					if (seenProducers.insert(tc.plop_instance->id).second) {
						producers.push_back(tc.plop_instance);
					}
				}

				posi neighbors[4] = {cur.north(), cur.east(), cur.south(), cur.west()};
				for (const posi &nb : neighbors) {
					if (!game.isInBounds(nb))
						continue;
					int nIdx = tileIndex(nb.x, nb.y);
					if (visited[nIdx] || !isPipeTile(nb.x, nb.y))
						continue;
					visited[nIdx] = 1;
					q.push(nb);
				}
			}

			if (producers.empty())
				continue;

			// Calculate effective water supply factoring in Power dependency (City.txt)
			float netMaxSupply = 0.0f;
			std::vector<float> prodEffs;
			prodEffs.reserve(producers.size());

			for (plop *prod : producers) {
				float baseEff = std::clamp(prod->utility.funding * prod->utility.efficiency, 0.0f, 1.0f);
				float powerScale = prod->utility.requiresPowerForWater ? prod->utility.powerRatio : 1.0f;
				float eff = baseEff * powerScale;
				prodEffs.push_back(eff);
				netMaxSupply += prod->utility.port(UtilityType::Water).effectiveSupplyCap(eff);
			}

			if (netMaxSupply <= 0.0f)
				continue;

			stats.water.networks++;

			// Collect consumers within service radius of pipe network + min distance to any producer (FCFS order)
			struct ConsumerEntry {
				plop *entity;
				float minDistSq;
			};
			std::unordered_map<int, ConsumerEntry> consumerMap;

			for (const posi &pipePos : pipeTiles) {
				game.tileRadiusLoop(pipePos, kWaterServiceRadius, [&](posi p) {
					tileComplete tc = getComplete(p);
					if (tc.plop_instance == nullptr || !tc.plop_instance->utility.needsWater())
						return;

					float bestDistSq = 1e9f;
					posi cCenter = tc.plop_instance->size.center();
					for (plop *prod : producers) {
						float dSq = static_cast<float>(cCenter.distsq(prod->size.center()));
						if (dSq < bestDistSq)
							bestDistSq = dSq;
					}

					auto it = consumerMap.find(tc.plop_instance->id);
					if (it == consumerMap.end()) {
						consumerMap[tc.plop_instance->id] = {tc.plop_instance, bestDistSq};
					} else if (bestDistSq < it->second.minDistSq) {
						it->second.minDistSq = bestDistSq;
					}
				});
			}

			std::vector<ConsumerEntry> consumers;
			consumers.reserve(consumerMap.size());
			float netDemand = 0.0f;
			for (auto &kv : consumerMap) {
				consumers.push_back(kv.second);
				netDemand += kv.second.entity->utility.port(UtilityType::Water).totalDemand();
			}

			// First-come-first-serve sorted by distance from water producers (City.txt)
			std::sort(consumers.begin(), consumers.end(), [](const ConsumerEntry &a, const ConsumerEntry &b) {
				if (a.minDistSq != b.minDistSq)
					return a.minDistSq < b.minDistSq;
				return a.entity->id < b.entity->id;
			});

			stats.water.maxSupply += netMaxSupply;
			stats.water.supply += netMaxSupply;
			stats.water.demand += netDemand;
			stats.water.connectedConsumers += static_cast<int>(consumers.size());

			float remainingSupply = netMaxSupply;
			for (const ConsumerEntry &ce : consumers) {
				plop *cons = ce.entity;
				ResourcePort &wt = cons->utility.port(UtilityType::Water);
				float want = wt.totalDemand();
				float grant = std::min(remainingSupply, want);
				remainingSupply -= grant;

				wt.available = grant;
				cons->utility.waterRatio = wt.satisfactionRatio();
				cons->utility.watered = wt.isSatisfied();
				wt.settleConsumer();
				if (cons->utility.watered) {
					stats.water.satisfiedConsumers++;
				}
			}

			float totalUsed = netMaxSupply - remainingSupply;
			stats.water.used += totalUsed;

			// Settle producers proportionally to their capacity
			for (size_t i = 0; i < producers.size(); i++) {
				plop *prod = producers[i];
				float eff = prodEffs[i];
				ResourcePort &wt = prod->utility.port(UtilityType::Water);
				float cap = wt.effectiveSupplyCap(eff);
				float share = (netMaxSupply > 0.0f) ? (totalUsed * (cap / netMaxSupply)) : 0.0f;
				wt.settleProducer(share, eff);
			}

			// Mark watered terrain radius around active pipe tiles
			float ratio = (netDemand > 0.0f) ? std::clamp(netMaxSupply / netDemand, 0.0f, 1.0f) : 1.0f;
			float radius = std::clamp(ratio * static_cast<float>(kWaterServiceRadius), 0.0f, static_cast<float>(kWaterServiceRadius));

			for (const posi &pipePos : pipeTiles) {
				getPartial(pipePos)->setWater(true);
				if (radius > 0.0f) {
					game.tileRadiusLoop(pipePos, radius, [&](posi p) {
						tilePartial *tp = getPartial(p);
						if (tp != nullptr)
							tp->setWater(true);
					});
				}
			}
		}
	}

	for (plop *p : allPlops) {
		if (p->utility.requiresRoad && p->utility.watered)
			stats.buildingsWithWater++;
	}
}

void Simulation::updateServiceFields() {
	if (services.width != tileMapWidth || services.height != tileMapHeight) {
		services.resize(tileMapWidth, tileMapHeight);
	}
	services.clearBaselines();

	std::vector<plop *> allPlops = collectUniqueMapPlops();
	int servicedCount = 0;

	// Collect active fire station coverage zones
	std::vector<std::pair<posi, float>> fireZones;
	for (plop *p : allPlops) {
		if (p->utility.providesFireCoverage && p->utility.powered && p->utility.roadConnected) {
			float scale = std::clamp(p->utility.funding * p->utility.efficiency, 0.0f, 1.5f);
			if (scale > 0.05f) {
				fireZones.push_back({p->size.center(), p->utility.fireCoverageRadius * std::min(1.25f, scale)});
			}
		}
	}

	auto isFireCovered = [&](posi c) -> bool {
		for (const auto &fz : fireZones) {
			float dx = static_cast<float>(c.x - fz.first.x);
			float dy = static_cast<float>(c.y - fz.first.y);
			if (dx * dx + dy * dy <= fz.second * fz.second)
				return true;
		}
		return false;
	};

	for (plop *p : allPlops) {
		posi center = p->size.center();

		// Active civic buildings (Police/Fire/Clinic/School) scale with funding and require power + road
		bool isCivicDept = (p->utility.department == BudgetDept::Police ||
		                    p->utility.department == BudgetDept::Fire ||
		                    p->utility.department == BudgetDept::Health ||
		                    p->utility.department == BudgetDept::Education);
		bool isParksDept = (p->utility.department == BudgetDept::Parks);

		float emitterScale = 1.0f;
		if (isCivicDept) {
			if (!p->utility.powered || !p->utility.roadConnected) {
				emitterScale = 0.0f;
			} else {
				emitterScale = std::clamp(p->utility.funding * p->utility.efficiency, 0.0f, 1.5f);
			}
		} else if (isParksDept) {
			emitterScale = std::clamp(p->utility.funding * p->utility.efficiency, 0.2f, 1.5f);
		}

		if (emitterScale > 0.0f) {
			for (const ServiceEmitter &em : p->utility.emitters) {
				services.addRadial(em.type, center, em.radius, em.strength * emitterScale);
			}
		}

		// Utility shortages depress local land value, health, and (dry-tile fire risk per City.txt) safety
		if (p->utility.requiresRoad) {
			servicedCount++;
			if (!p->utility.powered) {
				services.addRadial(ServiceType::LandValue, center, 3.0f, -0.15f);
			}
			if (!p->utility.watered) {
				services.addRadial(ServiceType::Health, center, 3.0f, -0.20f);
				services.addRadial(ServiceType::LandValue, center, 3.0f, -0.15f);
				if (!isFireCovered(center)) {
					services.addRadial(ServiceType::Crime, center, 3.0f, 0.12f); // Elevated dry-tile hazard
				}
			}
			if (!p->utility.roadConnected) {
				services.addRadial(ServiceType::LandValue, center, 2.0f, -0.10f);
			}
		}
	}

	// Sample city-wide averages over developed tiles (or whole map if empty)
	double sumPol = 0.0, sumCrime = 0.0, sumHealth = 0.0, sumEdu = 0.0, sumValue = 0.0;
	int sampleCount = 0;

	if (!allPlops.empty()) {
		for (plop *p : allPlops) {
			posi c = p->size.center();
			if (!game.isInBounds(c))
				continue;
			sumPol += services.get(ServiceType::Pollution, c.x, c.y);
			sumCrime += services.get(ServiceType::Crime, c.x, c.y);
			sumHealth += services.get(ServiceType::Health, c.x, c.y);
			sumEdu += services.get(ServiceType::Education, c.x, c.y);
			sumValue += services.get(ServiceType::LandValue, c.x, c.y);
			sampleCount++;
		}
	}

	if (sampleCount == 0 && tileMapWidth > 0 && tileMapHeight > 0) {
		sumPol = services.get(ServiceType::Pollution, 0, 0);
		sumCrime = services.get(ServiceType::Crime, 0, 0);
		sumHealth = services.get(ServiceType::Health, 0, 0);
		sumEdu = services.get(ServiceType::Education, 0, 0);
		sumValue = services.get(ServiceType::LandValue, 0, 0);
		sampleCount = 1;
	}

	if (sampleCount > 0) {
		float inv = 1.0f / static_cast<float>(sampleCount);
		stats.environment = std::clamp(1.0f - static_cast<float>(sumPol) * inv, 0.0f, 1.0f);
		stats.safety = std::clamp(1.0f - static_cast<float>(sumCrime) * inv, 0.0f, 1.0f);
		stats.health = std::clamp(static_cast<float>(sumHealth) * inv, 0.0f, 1.0f);
		stats.education = std::clamp(static_cast<float>(sumEdu) * inv, 0.0f, 1.0f);
		stats.landValue = std::clamp(static_cast<float>(sumValue) * inv, 0.0f, 1.0f);
	}

	// Traffic index reflects road access ratio of buildings
	if (servicedCount > 0) {
		stats.traffic = static_cast<float>(stats.buildingsWithRoad) / static_cast<float>(servicedCount);
	} else {
		stats.traffic = 1.0f;
	}
}
