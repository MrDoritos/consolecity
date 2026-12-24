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

	grass_sprite_random.set(&grass_sprite);
	grass_sprite_random.add(&water_pipe_sprite);

	fprintf(logFile, "[%li] Loaded texture\n", static_cast<long>(time(nullptr)));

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

	auto tp1 = std::chrono::system_clock::now();
	auto tp2 = std::chrono::system_clock::now();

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
					if (area.height > 1)
						tileSelector.setArea(area.add(sizei(0, 0, 0, -1)));
					break;
				case 'S':
					if (area.y + area.height < tileMapHeight)
						tileSelector.setArea(area.add(sizei(0, 0, 0, 1)));
					break;
				case 'D':
					if (area.x + area.width < tileMapWidth)
						tileSelector.setArea(area.add(sizei(0, 0, 1, 0)));
					break;
				case 'A':
					if (area.width > 1)
						tileSelector.setArea(area.add(sizei(0, 0, -1, 0)));
					break;
				case 'z':
					if (waterView) {
						game.tileAreaLoop(tileSelector.selected.size, [&](posi p) {
							water_pipe_tile.onPlaceEvent(getComplete(p));
						});
					} else {
						game.place(tileSelector.selected.size, tileSelector.selected.parent);
					}
					break;
				case 'x':
					if (waterView) {
						game.tileAreaLoop(tileSelector.selected.size, [&](posi p) {
							water_pipe_tile.onDestroyEvent(getComplete(p));
						});
					} else {
						game.destroy(tileSelector.selected.size);
					}
					break;
				case '2':
					tileSelector.next();
					break;
				case '1':
					tileSelector.prev();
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
			case 'u':
				waterView = !waterView;
				break;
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
			case 'k':
				month++;
				day = 1;
				break;
			default:
				handledGlobalKey = false;
				break;
		}
		if (handledGlobalKey)
			graphicsUpdate = true;

		display();

		tp2 = std::chrono::system_clock::now();
		std::chrono::duration<float> elapsedTime = tp2 - tp1;
		float elapsedTimef = std::chrono::duration_cast<std::chrono::microseconds>(elapsedTime).count() / 1000.0f;
		tp1 = tp2;

		adv::waitForReadyFrame();

		{
			char buf[50];
			float fps = (elapsedTimef > 0.0f) ? ((1.0f / elapsedTimef) * 1000.0f) : 0.0f;
			int len = snprintf(buf, sizeof(buf), "%.1f fps - %.1f ms ft", fps, elapsedTimef);
			adv::write(static_cast<int>(getScreenOffsetX(0.5f, static_cast<float>(len))), 0, buf);
		}

		adv::draw();

		// Issue random ticks (1% of map tiles per frame)
		{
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

		// Game calendar
		if (microday++ > 30) {
			microday = 0;
			day++;
			if (day > 31) {
				month++;
				day = 1;
				fprintf(logFile, "Month %i\n", month);
			}
		}

		if (microday == 0) {
			switch (day) {
				case 1:
					// Reserved for road connection pass
					break;
				case 2:
					commercialJobs = 0;
					industrialJobs = 0;
					residentialCapacity = 0;
					commercialPopulation = 0;
					industrialPopulation = 0;
					population = 0;

					commercialDemand = static_cast<float>(commercialPopulation + 1) / static_cast<float>(commercialJobs + 1);
					industrialDemand = static_cast<float>(industrialPopulation + 1) / static_cast<float>(industrialJobs + 1);
					residentialDemand = static_cast<float>(population + 1) / static_cast<float>(residentialCapacity + 1);
					break;
				case 3: {
					network_summary sm = balanceNetworks(WATER, isWaterNetwork);
					waterSupply = sm.supply;
					waterDemand = sm.demand;
					waterNetworks = sm.networks;
					graphicsUpdate = true;
					break;
				}
				default:
					break;
			}
		}
	}

	cleanupexit();
	return 0;
}
