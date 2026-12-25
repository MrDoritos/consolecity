#include "ui/display.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "math/geometry.h"
#include "render/camera.h"
#include "render/sprite.h"
#include "sim/simulation.h"
#include "sim/zone_growth.h"
#include "world/entities.h"
#include "world/game.h"
#include "world/zoning.h"

static unsigned int warningAnimTicks = 0;

void displayTileMap() {
	if (!mainTarget)
		return;

	// Handle terminal resize when using buffer_target
	buffer_target *bt = nullptr;
	if (mainTarget->is_retained_mode()) {
		bt = static_cast<buffer_target *>(mainTarget);
		if (immediateTarget) {
			sizei screenSize = immediateTarget->getSize();
			if (bt->getSize() != screenSize) {
				bt->allocate(screenSize);
				graphicsUpdate = true;
			}
		}
		if (graphicsUpdate) {
			bt->clear();
			bt->stale = true;
		}
	}

	sizei screen = mainTarget->getSize();
	sizei map = game.getMapSize();
	constexpr int kMaxSpriteHeightUnits = 3;

	activeTarget = mainTarget;

	bool shouldRedrawMap = !mainTarget->is_retained_mode() || (bt && bt->shouldUpdate());
	if (shouldRedrawMap) {
		sizei visible = mainCamera.visibleTileBounds(map, kMaxSpriteHeightUnits);
		int tileH = static_cast<int>(std::lround(mainCamera.tileHeight()));
		int tileW = static_cast<int>(std::lround(mainCamera.tileWidth()));

		for (int x = visible.x + visible.width - 1; x >= visible.x; x--) {
			for (int y = visible.y; y < visible.y + visible.height; y++) {
				sizei renderArea = tileBase::getRenderArea({x, y, 1, 1});
				sizei cullBox = {
					renderArea.x,
					renderArea.y - kMaxSpriteHeightUnits * tileH,
					2 * tileW,
					(kMaxSpriteHeightUnits + 1) * tileH
				};

				if (!screen.overlaps(cullBox))
					continue;

				tileComplete tc = getComplete(x, y);
				tileEvent e(tc);
				tilePartial *partial = tc.partial;

				switch (overlayView) {
					case OverlayView::Water:
						dirt_tile.render(e);
						if (partial && partial->hasUnderground(UNDERGROUND_WATER_PIPE))
							water_pipe_tile.render(e);
						break;

					case OverlayView::Power:
						if (partial && partial->hasPower())
							powered_tile_sprite.draw(renderArea, mainTarget);
						else
							unpowered_tile_sprite.draw(renderArea, mainTarget);
						if (tc.plop_instance && tc.plop_instance->utility.conductsPower)
							tc.plop_instance->render(e);
						break;

					case OverlayView::Services: {
						float lv = simulation.services.get(ServiceType::LandValue, x, y);
						float pol = simulation.services.get(ServiceType::Pollution, x, y);
						float h = simulation.services.get(ServiceType::Health, x, y);
						float score = 0.5f * lv + 0.3f * (1.0f - pol) + 0.2f * h;
						if (score >= 0.58f)
							service_good_sprite.draw(renderArea, mainTarget);
						else if (score >= 0.42f)
							service_mid_sprite.draw(renderArea, mainTarget);
						else
							service_bad_sprite.draw(renderArea, mainTarget);

						if (tc.plop_instance && tc.plop_instance->typeId == 1)
							tc.plop_instance->render(e);
						break;
					}

					case OverlayView::Normal:
					case OverlayView::Count:
					default:
						if (tc.parent && !plopsOnly)
							tc.parent->render(e);
						if (tc.plop_instance)
							tc.plop_instance->render(e);
						break;
				}
			}
		}

		if (bt) {
			bt->stale = false;
			prune_unused_retained_targets();
		}
		graphicsUpdate = false;
	}

	if (bt && immediateTarget) {
		immediateTarget->draw(bt);
	}
}

void displayWarnings() {
	if (overlayView != OverlayView::Normal)
		return;
	draw_target *target = immediateTarget ? immediateTarget : mainTarget;
	if (!target)
		return;

	warningAnimTicks++;
	// Gentle pulse: visible 70% of the cycle
	if ((warningAnimTicks % 40) >= 28)
		return;

	sizei map = game.getMapSize();
	sizei visible = mainCamera.visibleTileBounds(map, 3);
	std::unordered_set<int> drawnPlops;

	for (int x = visible.x + visible.width - 1; x >= visible.x; x--) {
		for (int y = visible.y; y < visible.y + visible.height; y++) {
			tileComplete tc = getComplete(x, y);
			plop *pl = tc.plop_instance;
			if (!pl || !pl->utility.hasWarning() || pl->building.underConstruction)
				continue;
			if (!drawnPlops.insert(pl->id).second)
				continue;

			bool waterRequired = !pl->building.isZonedBuilding() ||
			                     zoneRequiresWater(pl->building.zoneType, pl->building.density);

			std::vector<sprite *> icons;
			if (pl->utility.needsPower() && !pl->utility.powered)
				icons.push_back(&no_power_sprite);
			if (waterRequired && pl->utility.needsWater() && !pl->utility.watered)
				icons.push_back(&no_water_sprite);
			if (pl->utility.requiresRoad && !pl->utility.roadConnected)
				icons.push_back(&no_road_sprite);
			if (icons.empty())
				continue;

			size_t idx = (warningAnimTicks / 40) % icons.size();
			posi centerTile = pl->size.center();
			sizei iconArea = mainCamera.getTileRenderArea(centerTile.with(1, 1));
			int spriteHUnits = (pl->tex && pl->tex->atlasSpriteArea.height > 1)
				                   ? pl->tex->atlasSpriteArea.height
				                   : 1;
			iconArea.y -= (spriteHUnits - 1) * iconArea.height;
			icons[idx]->draw(iconArea, target);
		}
	}
}

void displayXY() {
	posf p = {getScreenOffsetX(0.2f, 0), getScreenOffsetY(0.5f, 0)};
	posf origin = mainCamera.worldToScreen(mainCamera.target);
	posf xAxis = mainCamera.worldToScreen(mainCamera.target.add(2.0f, 0.0f)).sub(origin);
	posf yAxis = mainCamera.worldToScreen(mainCamera.target.add(0.0f, 2.0f)).sub(origin);

	float xLen = std::sqrt(xAxis.x * xAxis.x + xAxis.y * xAxis.y);
	float yLen = std::sqrt(yAxis.x * yAxis.x + yAxis.y * yAxis.y);
	if (xLen > 0.001f) {
		xAxis.x = (xAxis.x / xLen) * 6.0f;
		xAxis.y = (xAxis.y / xLen) * 3.0f;
	}
	if (yLen > 0.001f) {
		yAxis.x = (yAxis.x / yLen) * 6.0f;
		yAxis.y = (yAxis.y / yLen) * 3.0f;
	}

	adv::line(static_cast<int>(p.x), static_cast<int>(p.y),
	          static_cast<int>(p.x + xAxis.x), static_cast<int>(p.y + xAxis.y), 'X', FRED | BBLACK);
	adv::line(static_cast<int>(p.x), static_cast<int>(p.y),
	          static_cast<int>(p.x + yAxis.x), static_cast<int>(p.y + yAxis.y), 'Y', FGREEN | BBLACK);
}

void centerDisplay() {
	mainCamera.centerOn(tileSelector.selected.size);
}

void displayEdges() {
	float w = static_cast<float>(tileMapWidth);
	float h = static_cast<float>(tileMapHeight);
	posf corners[5] = {
		{-0.5f, 0.5f},
		{w - 0.5f, 0.5f},
		{w - 0.5f, h + 0.5f},
		{-0.5f, h + 0.5f},
		{-0.5f, 0.5f},
	};
	for (int i = 0; i < 4; i++) {
		posf a = mainCamera.worldToScreen(corners[i]);
		posf b = mainCamera.worldToScreen(corners[i + 1]);
		adv::line(static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)),
		          static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)),
		          '#', FWHITE | BBLACK);
		adv::write(static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)),
		           'X', FRED | BBLACK);
	}
}

void displayStats() {
	const CityStats &st = simulation.stats;
	const char *text[6] = {
		"Environment",
		"Health",
		"Safety",
		"Traffic",
		"Education",
		"Land Value"
	};
	float values[6] = {
		st.environment,
		st.health,
		st.safety,
		st.traffic,
		st.education,
		st.landValue
	};
	int width = adv::width / 3 - 5;
	int height = 3;
	int widthOffset = adv::width / 3;
	for (int xi = 0; xi < 3; xi++) {
		for (int yi = 0; yi < 2; yi++) {
			int idx = yi * 3 + xi;
			float value = values[idx];
			if (value < 0.0f) value = 0.0f;
			if (value > 1.0f) value = 1.0f;

			pixel pix(static_cast<ubyte>((1.0f - value) * 255.0f),
			          static_cast<ubyte>(value * 255.0f), 0);
			wchar_t ch = L' ';
			color_t co = FWHITE | BBLACK;

			gfx::ditherColor(pix.r, pix.g, pix.b, &ch, &co);

			int characters = static_cast<int>(width * value);

			adv::write(xi * widthOffset, yi * height, text[idx]);
			for (int i = 0; i < width; i++) {
				if (i > characters) {
					ch = '#';
					co = FWHITE | BBLACK;
				}
				adv::write(xi * widthOffset + i, yi * height + 1, ch, co);
			}
		}
	}

	auto showBarChart = [&](int x, int y, int barHeight, float norm, cpix fillChar) {
		if (norm < 0.0f) norm = 0.0f;
		if (norm > 1.0f) norm = 1.0f;
		adv::write(x, y, '-');
		adv::write(x, y + barHeight + 1, '-');
		adv::line(x, y + 1, x, y + barHeight, L'|', FWHITE | BBLACK);
		int charFill = static_cast<int>(norm * (barHeight - 1));
		for (int i = 0; i < charFill; i++) {
			adv::write(x, y + barHeight - i, fillChar.ch, fillChar.co);
		}
	};

	showBarChart(adv::width - 3, 0, 8, st.residentialDemand, get_cpix(L'|', BGREEN | FBLACK));
	showBarChart(adv::width - 2, 0, 8, st.commercialDemand, get_cpix(L'|', BBLUE | FBLACK));
	showBarChart(adv::width - 1, 0, 8, st.industrialDemand, get_cpix(L'|', BYELLOW | FBLACK));
}

void displayDate() {
	const SimClock &clk = simulation.clock;
	const CityStats &st = simulation.stats;
	const EconomyState &econ = simulation.economy;
	char buf[140];
	char econBuf[48];
	if (econ.isFinanceEnabled()) {
		long long cash = static_cast<long long>(std::llround(econ.treasury));
		long long net = static_cast<long long>(std::llround(econ.lastLedger.netCashflow()));
		if (econ.bankrupt) {
			snprintf(econBuf, sizeof(econBuf), "[BANKRUPT $%lld]", cash);
		} else {
			snprintf(econBuf, sizeof(econBuf), "$%lld (%+lld)", cash, net);
		}
	} else {
		snprintf(econBuf, sizeof(econBuf), "[%s]", economyModeName(econ.mode));
	}

	if (overlayView != OverlayView::Normal) {
		snprintf(buf, sizeof(buf), "[%s] %s Pop:%i Y%i M%i/D%i [%s]",
		         overlayViewName(overlayView), econBuf, st.population,
		         clk.year, clk.month, clk.day, clk.speedLabel());
	} else {
		snprintf(buf, sizeof(buf), "%s Pop:%i Y%i M%i/D%i [%s]",
		         econBuf, st.population, clk.year, clk.month, clk.day, clk.speedLabel());
	}
	int x = std::max(0, adv::width - 4 - static_cast<int>(strlen(buf)));
	adv::write(x, 0, buf);

	if (placementMode && adv::height > 1) {
		bool pipeMode = (overlayView == OverlayView::Water);
		const char *toolName = pipeMode
			                       ? "Water Pipe"
			                       : (tileSelector.selected.parent ? tileSelector.selected.parent->name : "None");
		sizei s = tileSelector.selected.size;
		char costBuf[32] = "";
		if (econ.isFinanceEnabled()) {
			double cost = game.estimatePlacementCost(s, tileSelector.selected.parent, pipeMode);
			snprintf(costBuf, sizeof(costBuf), " $%.0f%s", cost, econ.canAfford(cost) ? "" : "!");
		}

		char toolBuf[192];
		bool isZoneTool = (!pipeMode &&
		                   tileSelector.selected.parent != nullptr &&
		                   tileSelector.selected.parent->getZoneType() != ZoneType::None);
		if (isZoneTool) {
			bool autoRoads = (s.width >= 5 || s.height >= 5);
			snprintf(toolBuf, sizeof(toolBuf),
			         "Place: %s [%s] (%ix%i%s)%s [1/2:tool 3:density WASD:resize z:place x:clear]",
			         toolName, zoneDensityName(selectedZoneDensity), s.width, s.height,
			         autoRoads ? " +roads" : "", costBuf);
		} else if (tileSelector.canResize()) {
			snprintf(toolBuf, sizeof(toolBuf), "Place: %s (%ix%i)%s [1/2:tool WASD:resize z:place x:clear]",
			         toolName, s.width, s.height, costBuf);
		} else {
			snprintf(toolBuf, sizeof(toolBuf), "Place: %s (%ix%i)%s [1/2:tool z:place x:clear]",
			         toolName, s.width, s.height, costBuf);
		}
		adv::write(0, adv::height - 1, toolBuf);
	}
}

void displayInfo() {
	displayXY();
	const CityStats &st = simulation.stats;
	const SimClock &clk = simulation.clock;
	int y = 0;
	auto printVar = [&](const char *varname, float value) {
		char buf[100];
		snprintf(buf, sizeof(buf), "%s: %.2f", varname, value);
		adv::write(0, y++, buf);
	};
	auto printStr = [&](const char *varname, const char *value) {
		char buf[100];
		snprintf(buf, sizeof(buf), "%s: %s", varname, value);
		adv::write(0, y++, buf);
	};
	auto printSize = [&](const char *varname, sizei value) {
		char buf[100];
		snprintf(buf, sizeof(buf), "%s: %i %i %i %i", varname, value.x, value.y, value.width, value.height);
		adv::write(0, y++, buf);
	};
	printVar("camTargetX", mainCamera.target.x);
	printVar("camTargetY", mainCamera.target.y);
	printVar("camZoom", mainCamera.zoom);
	printSize("camViewport", mainCamera.viewport);
	printSize("visibleTiles", mainCamera.visibleTileBounds(game.getMapSize(), 3));
	printStr("overlayView", overlayViewName(overlayView));
	printStr("simSpeed", clk.speedLabel());
	printStr("econMode", economyModeName(simulation.economy.mode));
	printVar("treasury", static_cast<float>(simulation.economy.treasury));
	printVar("netCashflow", static_cast<float>(simulation.economy.lastLedger.netCashflow()));
	printVar("taxIncome", static_cast<float>(simulation.economy.lastLedger.totalIncome()));
	printVar("upkeepTotal", static_cast<float>(simulation.economy.lastLedger.totalExpenses()));
	printVar("debt", static_cast<float>(simulation.economy.totalDebt()));
	printStr("selectedTool", tileSelector.selected.parent ? tileSelector.selected.parent->name : "None");
	printSize("selectorXYWH", tileSelector.selected.size);
	printVar("powerSupply", st.power.supply);
	printVar("powerDemand", st.power.demand);
	printVar("powerUsed", st.power.used);
	printVar("powerNetworks", static_cast<float>(st.power.networks));
	printVar("waterSupply", st.water.supply);
	printVar("waterDemand", st.water.demand);
	printVar("waterUsed", st.water.used);
	printVar("waterNetworks", static_cast<float>(st.water.networks));
	printVar("buildingsTotal", static_cast<float>(st.buildingsTotal));
	printVar("buildingsPower", static_cast<float>(st.buildingsWithPower));
	printVar("buildingsWater", static_cast<float>(st.buildingsWithWater));
	printVar("buildingsRoad", static_cast<float>(st.buildingsWithRoad));
	printVar("constructing", static_cast<float>(st.constructingBuildings));
	printVar("abandoned", static_cast<float>(st.abandonedBuildings));
	printVar("pop", static_cast<float>(st.population));
	printVar("resCap", static_cast<float>(st.residentialCapacity));
	printVar("comJobs", static_cast<float>(st.commercialJobs));
	printVar("indJobs", static_cast<float>(st.industrialJobs));
	printVar("RCI_R", st.residentialDemand);
	printVar("RCI_C", st.commercialDemand);
	printVar("RCI_I", st.industrialDemand);
	printVar("retained_objects", static_cast<float>(retained_targets.size()));
	printVar("instanceCount", static_cast<float>(registry.instances.size()));
	printVar("environment", st.environment);
	printVar("health", st.health);
	printVar("safety", st.safety);
	printVar("traffic", st.traffic);
	printVar("education", st.education);
	printVar("landValue", st.landValue);
}

void display() {
	if (immediateTarget) {
		if (mainCamera.setViewport(immediateTarget->getSize()))
			graphicsUpdate = true;
	}

	if (placementMode) {
		posf oldTarget = mainCamera.target;
		centerDisplay();
		if (mainCamera.target != oldTarget)
			graphicsUpdate = true;
	}

	displayEdges();

	displayTileMap();

	displayWarnings();

	if (overlayView == OverlayView::Power) {
		// Draw overhead transmission lines between linked pylons
		for (const PowerLink &link : simulation.powerLinks) {
			sizei areaA = mainCamera.getTileRenderArea(link.a.with(1, 1));
			sizei areaB = mainCamera.getTileRenderArea(link.b.with(1, 1));
			int ax = areaA.x + areaA.width / 2;
			int ay = areaA.y - areaA.height * 3 / 2;
			int bx = areaB.x + areaB.width / 2;
			int by = areaB.y - areaB.height * 3 / 2;
			color_t col = link.powered ? (FYELLOW | BBLACK) : (FWHITE | BBLACK);
			wchar_t ch = link.powered ? L'*' : L'.';
			adv::line(ax, ay, bx, by, ch, col);
		}
	}

	if (placementMode)
		tileSelector.render(immediateTarget ? immediateTarget : mainTarget);

	if (statsMode)
		displayStats();

	displayDate();

	if (infoMode)
		displayInfo();
}
