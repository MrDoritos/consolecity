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
#include "ui/ui_state.h"
#include "world/entities.h"
#include "world/game.h"

static void cleanupexit() {
	if (logFile)
		fprintf(logFile, "Closing console\n");

#ifndef CONSOLECITY_HEADLESS_TEST
	mousemask(0, nullptr);
#endif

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

#ifndef CONSOLECITY_HEADLESS_TEST
	// Opt-in mouse click support strictly for menus/toolbars (no changes to external/console)
	mousemask(BUTTON1_PRESSED | BUTTON1_CLICKED, nullptr);
	mouseinterval(0);
#endif

	immediateTarget = new adv_target();
	mainTarget = new buffer_target(immediateTarget->getSize());
	activeTarget = mainTarget;
	mainCamera.setViewport(immediateTarget->getSize());

	fprintf(logFile, "[%li] Set advanced console up\n", static_cast<long>(time(nullptr)));

	game.init({0, 0, tileMapWidth, tileMapHeight});
	uiState.init();

	fprintf(logFile, "[%li] Game initialized\n", static_cast<long>(time(nullptr)));

	int key = 0;

	auto tp1 = std::chrono::steady_clock::now();
	auto tp2 = tp1;

	fprintf(logFile, "[%li] Game loop\n", static_cast<long>(time(nullptr)));

	auto executeBulldoze = [&](bool pipeMode) {
		double cost = game.estimateBulldozeCost(tileSelector.selected.size, pipeMode);
		if (simulation.economy.spend(cost)) {
			if (pipeMode) {
				game.tileAreaLoop(tileSelector.selected.size, [&](posi p) {
					if (game.isInBounds(p))
						water_pipe_tile.onDestroyEvent(getComplete(p));
				});
			} else {
				game.destroy(tileSelector.selected.size);
			}
			simulation.runFullUpdate();
		}
	};

	while (true) {
		if (adv::isNewSize()) {
			graphicsUpdate = true;
		}

		key = console::readKeyAsync();

		adv::clear();

		bool consumedInput = false;

#ifndef CONSOLECITY_HEADLESS_TEST
		if (key == KEY_MOUSE) {
			MEVENT mev;
			if (getmouse(&mev) == OK) {
				if (mev.bstate & (BUTTON1_PRESSED | BUTTON1_CLICKED)) {
					if (uiState.handleMouseClick(mev.x, mev.y)) {
						graphicsUpdate = true;
					}
				}
			}
			consumedInput = true;
		}
#endif

		if (!consumedInput && uiState.activePanel != UiPanel::None) {
			if (uiState.handlePanelKey(key)) {
				consumedInput = true;
				graphicsUpdate = true;
			}
		}

		if (!consumedInput && key == KEY_F(5)) {
			uiState.executeAction(UiAction::QuickSave);
			consumedInput = true;
			graphicsUpdate = true;
		} else if (!consumedInput && key == KEY_F(9)) {
			uiState.executeAction(UiAction::QuickLoad);
			consumedInput = true;
			graphicsUpdate = true;
		}

		bool modalBlocksWorld = (uiState.activePanel == UiPanel::Budget ||
		                         uiState.activePanel == UiPanel::Help ||
		                         uiState.activePanel == UiPanel::GameMenu);

		if (!consumedInput && !modalBlocksWorld) {
			if (HASKEY(key, 'q')) {
				cleanupexit();
			}

			if (HASKEY(key, VK_ESCAPE) || HASKEY(key, 'm')) {
				uiState.openPanel(UiPanel::GameMenu);
				consumedInput = true;
			}
		}

		if (!consumedInput && !modalBlocksWorld) {
			// Category quick-select keys 1-7
			if (key >= '1' && key <= '7') {
				ToolCategory cat = static_cast<ToolCategory>(key - '1');
				uiState.selectCategory(cat, true);
				consumedInput = true;
			}
		}

		if (!consumedInput && !modalBlocksWorld && placementMode) {
			sizei area = tileSelector.selected.size;
			bool handledPlacementKey = true;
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
				case 'z':
				case '\n':
				case '\r': {
					if (tileSelector.toolMode == SelectorToolMode::Bulldoze) {
						executeBulldoze(overlayView == OverlayView::Water);
					} else {
						bool pipeMode = tileSelector.isEffectivePipeMode();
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
					}
					break;
				}
				case 'x': {
					bool pipeMode = tileSelector.isEffectivePipeMode() || (overlayView == OverlayView::Water);
					executeBulldoze(pipeMode);
					break;
				}
				case '[':
					uiState.cycleToolInCategory(-1);
					break;
				case ']':
				case '\t':
					uiState.cycleToolInCategory(1);
					break;
				case 't':
					uiState.executeAction(UiAction::CycleDensity);
					break;
				default:
					handledPlacementKey = false;
					break;
			}
			if (handledPlacementKey) {
				consumedInput = true;
				graphicsUpdate = true;
			}
		}

		if (!consumedInput && !modalBlocksWorld) {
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
					if (!placementMode && uiState.activePanel != UiPanel::Query) {
						mainCamera.panScreenSteps(0, -1);
						mainCamera.clampToMap(game.getMapSize());
					} else {
						handledGlobalKey = false;
					}
					break;
				case 'a':
					if (!placementMode && uiState.activePanel != UiPanel::Query) {
						mainCamera.panScreenSteps(-1, 0);
						mainCamera.clampToMap(game.getMapSize());
					} else {
						handledGlobalKey = false;
					}
					break;
				case 's':
					if (!placementMode && uiState.activePanel != UiPanel::Query) {
						mainCamera.panScreenSteps(0, 1);
						mainCamera.clampToMap(game.getMapSize());
					} else {
						handledGlobalKey = false;
					}
					break;
				case 'd':
					if (!placementMode && uiState.activePanel != UiPanel::Query) {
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
				case 'u':
					uiState.executeAction(UiAction::CycleOverlay);
					break;
				case 'i':
					if (uiState.activePanel == UiPanel::Query)
						uiState.closePanel();
					placementMode = !placementMode;
					if (placementMode)
						uiState.syncSelectorToCurrentTool();
					break;
				case 't':
					uiState.executeAction(UiAction::CycleDensity);
					break;
				case '[':
					uiState.cycleToolInCategory(-1);
					break;
				case ']':
				case '\t':
					uiState.cycleToolInCategory(1);
					break;
				case '?':
					uiState.togglePanel(UiPanel::Query);
					break;
				case 'b':
					uiState.togglePanel(UiPanel::Budget);
					break;
				case 'h':
					uiState.togglePanel(UiPanel::Help);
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
					uiState.executeAction(UiAction::TogglePause);
					break;
				case '-':
					uiState.executeAction(UiAction::SpeedDown);
					break;
				case '=':
				case '+':
					uiState.executeAction(UiAction::SpeedUp);
					break;
				case 'k':
					uiState.executeAction(UiAction::SkipMonth);
					break;
				default:
					handledGlobalKey = false;
					break;
			}
			if (handledGlobalKey)
				graphicsUpdate = true;
		}

		if (uiState.quitRequested) {
			cleanupexit();
		}

		display();

		tp2 = std::chrono::steady_clock::now();
		float dtSeconds = std::chrono::duration<float>(tp2 - tp1).count();
		float elapsedTimeMs = dtSeconds * 1000.0f;
		tp1 = tp2;

		uiState.lastFrameMs = elapsedTimeMs;
		uiState.lastFps = (elapsedTimeMs > 0.0f) ? (1000.0f / elapsedTimeMs) : 0.0f;
		uiState.tickToast(dtSeconds);

		adv::waitForReadyFrame();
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
