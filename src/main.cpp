#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "math/geometry.h"
#include "platform/graphics_backend.h"
#ifndef CONSOLECITY_HEADLESS_TEST
#include <ncurses.h>
#endif
#include "render/camera.h"
#include "render/sprite.h"
#include "render/target.h"
#include "sim/simulation.h"
#include "sim/zone_growth.h"
#include "ui/display.h"
#include "world/entities.h"
#include "world/game.h"

static void cleanupexit() {
	if (logFile)
		fprintf(logFile, "Closing console\n");

	game.shutdown();
	clear_retained_targets();

	delete mainTarget;
	mainTarget = nullptr;
	delete immediateTarget;
	immediateTarget = nullptr;
	activeTarget = nullptr;

	adv::_advancedConsoleDestruct();

	if (logFile) {
		fprintf(logFile, "Exit\n");
		if (logFile != stderr && logFile != stdout) {
			fclose(logFile);
		}
		logFile = nullptr;
	}
	exit(0);
}

static void moveSelectorClamped(posi nextPos) {
	sizei map = game.getMapSize();
	sizei sel = tileSelector.selected.size;
	int maxX = std::max(0, map.width - sel.width);
	int maxY = std::max(0, map.height - sel.height);
	nextPos.x = std::clamp(nextPos.x, 0, maxX);
	nextPos.y = std::clamp(nextPos.y, 0, maxY);
	tileSelector.setPos(nextPos);
}

int wmain() {
	logFile = fopen("log.txt", "a");
	if (!logFile) {
		fprintf(stderr, "Failed to open log file\n");
		return 1;
	}

	fprintf(logFile, "[%li] Opened log\n", static_cast<long>(time(nullptr)));

	gfx::initColorMapper();

	fprintf(logFile, "[%li] Initialized color table\n", static_cast<long>(time(nullptr)));

	mainAtlas.load("textures.png");
	initPlaceholderSprites();

	grass_sprite_random.set(&grass_sprite);
	grass_sprite_random.add(&water_pipe_sprite);

	fprintf(logFile, "[%li] Loaded texture and placeholder sprites\n", static_cast<long>(time(nullptr)));

	adv::setThreadState(false);
	adv::setThreadSafety(false);

	immediateTarget = new adv_target();
	mainTarget = new buffer_target(immediateTarget->getSize());
	activeTarget = mainTarget;
	mainCamera.setViewport(immediateTarget->getSize());

	fprintf(logFile, "[%li] Set advanced console up\n", static_cast<long>(time(nullptr)));

	game.init({0, 0, tileMapWidth, tileMapHeight});

	fprintf(logFile, "[%li] Game initialized\n", static_cast<long>(time(nullptr)));

	int key = 0;

	auto tp1 = std::chrono::steady_clock::now();
	auto tp2 = tp1;

	fprintf(logFile, "[%li] Game loop\n", static_cast<long>(time(nullptr)));

	while (true) {
		if (adv::isNewSize()) {
			graphicsUpdate = true;
		}

		key = console::readKeyAsync();

		if (HASKEY(key, VK_ESCAPE) || HASKEY(key, 'q')) {
			cleanupexit();
		}

		adv::clear();

		bool handledPlacementKey = false;
		if (placementMode) {
			sizei area = tileSelector.selected.size;
			handledPlacementKey = true;
			switch (key) {
				case 'w':
					moveSelectorClamped(area.north());
					break;
				case 's':
					moveSelectorClamped(area.south());
					break;
				case 'd':
					moveSelectorClamped(area.east());
					break;
				case 'a':
					moveSelectorClamped(area.west());
					break;
				case 'W':
					handledPlacementKey = tileSelector.resizeBy(0, -1);
					break;
				case 'S':
					handledPlacementKey = tileSelector.resizeBy(0, 1);
					break;
				case 'D':
					handledPlacementKey = tileSelector.resizeBy(1, 0);
					break;
				case 'A':
					handledPlacementKey = tileSelector.resizeBy(-1, 0);
					break;
				case 'z': {
					bool pipeMode = (overlayView == OverlayView::Water);
					double cost = game.estimatePlacementCost(tileSelector.selected.size, tileSelector.selected.parent, pipeMode);
					if (simulation.economy.spend(cost)) {
						if (pipeMode) {
							posi p = tileSelector.selected.size.start();
							if (game.isInBounds(p))
								water_pipe_tile.onPlaceEvent(getComplete(p));
						} else {
							game.place(tileSelector.selected.size, tileSelector.selected.parent);
						}
						simulation.runFullUpdate();
					}
					break;
				}
				case 'x': {
					bool pipeMode = (overlayView == OverlayView::Water);
					double cost = game.estimateBulldozeCost(tileSelector.selected.size, pipeMode);
					if (simulation.economy.spend(cost)) {
						if (pipeMode) {
							posi p = tileSelector.selected.size.start();
							if (game.isInBounds(p))
								water_pipe_tile.onDestroyEvent(getComplete(p));
						} else {
							game.destroy(tileSelector.selected.size);
						}
						simulation.runFullUpdate();
					}
					break;
				}
				case '2':
					tileSelector.next();
					break;
				case '1':
					tileSelector.prev();
					break;
				case '3':
					if (overlayView != OverlayView::Water &&
					    tileSelector.selected.parent &&
					    tileSelector.selected.parent->getZoneType() != ZoneType::None) {
						cycleZoneDensity();
					} else {
						handledPlacementKey = false;
					}
					break;
				default:
					handledPlacementKey = false;
					break;
			}
			if (handledPlacementKey)
				graphicsUpdate = true;
		}

		bool handledGlobalKey = true;
		switch (key) {
			case VK_RIGHT:
				mainCamera.panScreenSteps(1, 0);
				mainCamera.clampToMap(game.getMapSize());
				break;
			case VK_UP:
				mainCamera.panScreenSteps(0, -1);
				mainCamera.clampToMap(game.getMapSize());
				break;
			case VK_LEFT:
				mainCamera.panScreenSteps(-1, 0);
				mainCamera.clampToMap(game.getMapSize());
				break;
			case VK_DOWN:
				mainCamera.panScreenSteps(0, 1);
				mainCamera.clampToMap(game.getMapSize());
				break;
			case 'w':
				if (!placementMode) {
					mainCamera.panScreenSteps(0, -1);
					mainCamera.clampToMap(game.getMapSize());
				} else {
					handledGlobalKey = false;
				}
				break;
			case 'a':
				if (!placementMode) {
					mainCamera.panScreenSteps(-1, 0);
					mainCamera.clampToMap(game.getMapSize());
				} else {
					handledGlobalKey = false;
				}
				break;
			case 's':
				if (!placementMode) {
					mainCamera.panScreenSteps(0, 1);
					mainCamera.clampToMap(game.getMapSize());
				} else {
					handledGlobalKey = false;
				}
				break;
			case 'd':
				if (!placementMode) {
					mainCamera.panScreenSteps(1, 0);
					mainCamera.clampToMap(game.getMapSize());
				} else {
					handledGlobalKey = false;
				}
				break;
			case ',':
				handledGlobalKey = mainCamera.zoomBy(1.0f);
				break;
			case '.':
				handledGlobalKey = mainCamera.zoomBy(-1.0f);
				break;
			case '/':
				handledGlobalKey = mainCamera.setZoom(4.0f);
				break;
			case 'c':
				mainCamera.centerOn(tileSelector.selected.size);
				break;
			case '0':
				game.init({0, 0, tileMapWidth, tileMapHeight});
				break;
			case 'u': {
				uint8_t nextView = (static_cast<uint8_t>(overlayView) + 1) %
				                   static_cast<uint8_t>(OverlayView::Count);
				overlayView = static_cast<OverlayView>(nextView);
				tileSelector.syncSizeToTool();
				break;
			}
			case 'i':
				placementMode = !placementMode;
				break;
			case 'o':
				infoMode = !infoMode;
				break;
			case 'j':
				statsMode = !statsMode;
				break;
			case 'l':
				plopsOnly = !plopsOnly;
				break;
			case ' ':
				simulation.clock.togglePause();
				break;
			case '-':
				simulation.clock.speedDown();
				break;
			case '=':
			case '+':
				simulation.clock.speedUp();
				break;
			case 'k':
				simulation.clock.skipMonth();
				stepZoneGrowth(true);
				simulation.runFullUpdate();
				simulation.economy.stepMonthly();
				break;
			case 'm':
				simulation.economy.cycleMode();
				simulation.runFullUpdate();
				break;
			default:
				handledGlobalKey = false;
				break;
		}
		if (handledGlobalKey)
			graphicsUpdate = true;

		display();

		tp2 = std::chrono::steady_clock::now();
		float dtSeconds = std::chrono::duration<float>(tp2 - tp1).count();
		float elapsedTimeMs = dtSeconds * 1000.0f;
		tp1 = tp2;

		adv::waitForReadyFrame();

		{
			char buf[50];
			float fps = (elapsedTimeMs > 0.0f) ? (1000.0f / elapsedTimeMs) : 0.0f;
			int len = snprintf(buf, sizeof(buf), "%.1f fps - %.1f ms ft", fps, elapsedTimeMs);
			adv::write(static_cast<int>(getScreenOffsetX(0.5f, static_cast<float>(len))), 0, buf);
		}

		adv::draw();

		// Random tile ticks when simulation is running
		if (!simulation.clock.paused) {
			int ticksToIssue = static_cast<int>(tileMapWidth * tileMapHeight * 0.01f);
			for (int i = 0; i < ticksToIssue; i++) {
				int x = rand() % tileMapWidth;
				int y = rand() % tileMapHeight;
				tileComplete tc = getComplete(x, y);
				if (tc.parent)
					tc.parent->onRandomEvent(tc);

				if (tc.partial && tc.partial->hasUnderground(UNDERGROUND_WATER_PIPE))
					water_pipe_tile.onUpdateEvent(tc);
			}
		}

		// Real-time delta-time simulation clock & scheduled network updates
		ClockTickResult tick = simulation.update(dtSeconds);
		if (tick.monthChanged() && logFile) {
			fprintf(logFile, "Year %i Month %i (Power %.0f/%.0f, Water %.0f/%.0f)\n",
			        simulation.clock.year, simulation.clock.month,
			        simulation.stats.power.used, simulation.stats.power.maxSupply,
			        simulation.stats.water.used, simulation.stats.water.maxSupply);
		}
	}

	cleanupexit();
	return 0;
}
