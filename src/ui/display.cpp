#include "ui/display.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "math/geometry.h"
#include "render/camera.h"
#include "render/sprite.h"
#include "world/entities.h"
#include "world/game.h"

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
				// Account for tall buildings (up to 3 units tall, 2 units wide) extending upward from anchor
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

				if (waterView) {
					dirt_tile.render(e);
					if (partial && partial->hasUnderground(UNDERGROUND_WATER_PIPE))
						water_pipe_tile.render(e);
				} else {
					if (tc.parent && !plopsOnly)
						tc.parent->render(e);
					if (tc.plop_instance)
						tc.plop_instance->render(e);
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

void displayXY() {
	posf p = {getScreenOffsetX(0.2f, 0), getScreenOffsetY(0.5f, 0)};
	posf origin = mainCamera.worldToScreen(mainCamera.target);
	posf xAxis = mainCamera.worldToScreen(mainCamera.target.add(2.0f, 0.0f)).sub(origin);
	posf yAxis = mainCamera.worldToScreen(mainCamera.target.add(0.0f, 2.0f)).sub(origin);

	// Normalize axis length for HUD display regardless of zoom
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
	const char *text[6] = {
		"Environment",
		"Health",
		"Safety",
		"Traffic",
		"Education",
		"Land Value"
	};
	float values[6] = {
		environment,
		health,
		safety,
		traffic,
		education,
		landvalue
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

	// RCI bars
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

	showBarChart(adv::width - 3, 0, 8, residentialDemand, get_cpix(L'|', BGREEN | FBLACK));
	showBarChart(adv::width - 2, 0, 8, commercialDemand, get_cpix(L'|', BBLUE | FBLACK));
	showBarChart(adv::width - 1, 0, 8, industrialDemand, get_cpix(L'|', BYELLOW | FBLACK));
}

void displayDate() {
	char buf[30];
	snprintf(buf, sizeof(buf), "%i/%i", month, day);
	adv::write(adv::width - 4 - static_cast<int>(strlen(buf)), 0, buf);
}

void displayInfo() {
	displayXY();
	int y = 0;
	auto printVar = [&](const char *varname, float value) {
		char buf[100];
		snprintf(buf, sizeof(buf), "%s: %.2f", varname, value);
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
	printVar("selectorTileId", static_cast<float>(tileSelector.selectedId));
	printSize("selectorXYWH", tileSelector.selected.size);
	printVar("waterSupply", waterSupply);
	printVar("waterDemand", waterDemand);
	printVar("waterNetworks", static_cast<float>(waterNetworks));
	printVar("retained_objects", static_cast<float>(retained_targets.size()));
	if (mainTarget) printSize("mainTarget", mainTarget->getSize());
	if (immediateTarget) printSize("immediateTarget", immediateTarget->getSize());
	printVar("instanceCount", static_cast<float>(registry.instances.size()));
	printVar("placeableCount", static_cast<float>(registry.placeable.size()));
	printVar("placementMode", placementMode ? 1.0f : 0.0f);
	printVar("waterView", waterView ? 1.0f : 0.0f);
	printVar("infoMode", infoMode ? 1.0f : 0.0f);
	printVar("environment", environment);
	printVar("health", health);
	printVar("safety", safety);
	printVar("traffic", traffic);
	printVar("education", education);
	printVar("landvalue", landvalue);
	printVar("comPop", static_cast<float>(commercialPopulation));
	printVar("comJob", static_cast<float>(commercialJobs));
	printVar("comDem", commercialDemand);
	printVar("indPop", static_cast<float>(industrialPopulation));
	printVar("indJob", static_cast<float>(industrialJobs));
	printVar("indDem", industrialDemand);
	printVar("resCap", static_cast<float>(residentialCapacity));
	printVar("resDem", residentialDemand);
	printVar("pop", static_cast<float>(population));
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

	if (placementMode)
		tileSelector.render(immediateTarget ? immediateTarget : mainTarget);

	if (statsMode)
		displayStats();

	displayDate();

	if (infoMode)
		displayInfo();
}
