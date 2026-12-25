#include "ui/ui_state.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "advancedConsole.h"
#ifndef CONSOLECITY_HEADLESS_TEST
#include <ncurses.h>
#endif
#include "render/camera.h"
#include "sim/simulation.h"
#include "sim/zone_growth.h"
#include "world/game.h"
#include "world/save_load.h"

UiState uiState;

const char *toolCategoryName(ToolCategory cat) {
	switch (cat) {
		case ToolCategory::Zones: return "Zones";
		case ToolCategory::Roads: return "Roads";
		case ToolCategory::Power: return "Power";
		case ToolCategory::Water: return "Water";
		case ToolCategory::Civics: return "Civics";
		case ToolCategory::Terrain: return "Terrain";
		case ToolCategory::Bulldoze: return "Bulldoze";
		case ToolCategory::Count: break;
	}
	return "Tools";
}

namespace {

constexpr color_t kHudBg = FWHITE | BBLACK;
constexpr color_t kHudAccent = FCYAN | BBLACK;
constexpr color_t kHudActive = FBLACK | BCYAN;
constexpr color_t kHudWarn = FYELLOW | BBLACK;
constexpr color_t kHudDanger = FRED | BBLACK;
constexpr color_t kHudGood = FGREEN | BBLACK;
constexpr color_t kPanelBg = FWHITE | BBLACK;
constexpr color_t kPanelBorder = FCYAN | BBLACK;
constexpr color_t kPanelTitle = FYELLOW | BBLACK;
constexpr color_t kPanelSelected = FBLACK | BWHITE;
constexpr color_t kPanelDim = FWHITE | BBLACK;

void drawText(int x, int y, const char *str, color_t co, int maxX = -1) {
	if (!str || y < 0 || y >= adv::height)
		return;
	int limit = (maxX > 0) ? std::min(maxX, adv::width) : adv::width;
	for (int i = 0; str[i] != '\0'; i++) {
		int cx = x + i;
		if (cx >= limit)
			break;
		if (cx >= 0)
			adv::write(cx, y, static_cast<wchar_t>(static_cast<unsigned char>(str[i])), co);
	}
}

void fillRect(int x, int y, int w, int h, wchar_t ch, color_t co) {
	int xEnd = std::min(adv::width, x + w);
	int yEnd = std::min(adv::height, y + h);
	for (int ry = std::max(0, y); ry < yEnd; ry++) {
		for (int rx = std::max(0, x); rx < xEnd; rx++) {
			adv::write(rx, ry, ch, co);
		}
	}
}

void drawPanelBox(int x, int y, int w, int h, const char *title) {
	if (w < 4 || h < 3)
		return;
	fillRect(x, y, w, h, L' ', kPanelBg);

	int x1 = x + w - 1;
	int y1 = y + h - 1;
	for (int rx = x + 1; rx < x1; rx++) {
		if (rx >= 0 && rx < adv::width) {
			if (y >= 0 && y < adv::height) adv::write(rx, y, L'═', kPanelBorder);
			if (y1 >= 0 && y1 < adv::height) adv::write(rx, y1, L'═', kPanelBorder);
		}
	}
	for (int ry = y + 1; ry < y1; ry++) {
		if (ry >= 0 && ry < adv::height) {
			if (x >= 0 && x < adv::width) adv::write(x, ry, L'║', kPanelBorder);
			if (x1 >= 0 && x1 < adv::width) adv::write(x1, ry, L'║', kPanelBorder);
		}
	}
	if (x >= 0 && x < adv::width && y >= 0 && y < adv::height) adv::write(x, y, L'╔', kPanelBorder);
	if (x1 >= 0 && x1 < adv::width && y >= 0 && y < adv::height) adv::write(x1, y, L'╗', kPanelBorder);
	if (x >= 0 && x < adv::width && y1 >= 0 && y1 < adv::height) adv::write(x, y1, L'╚', kPanelBorder);
	if (x1 >= 0 && x1 < adv::width && y1 >= 0 && y1 < adv::height) adv::write(x1, y1, L'╝', kPanelBorder);

	if (title && title[0] != '\0') {
		char tbuf[64];
		snprintf(tbuf, sizeof(tbuf), " %s ", title);
		drawText(x + 2, y, tbuf, kPanelTitle, x1 - 3);
	}
}

void drawHLine(int x, int y, int w, color_t co) {
	if (y < 0 || y >= adv::height)
		return;
	int xEnd = std::min(adv::width, x + w);
	for (int rx = std::max(0, x); rx < xEnd; rx++) {
		adv::write(rx, y, L'─', co);
	}
}

int drawButton(std::vector<UiHitbox> &hitboxes, int x, int y, const char *label,
               color_t co, UiAction action, int p1 = 0, int p2 = 0, int maxX = -1) {
	int len = static_cast<int>(std::strlen(label));
	int limit = (maxX > 0) ? std::min(maxX, adv::width) : adv::width;
	int visibleW = std::min(len, limit - x);
	if (visibleW <= 0)
		return 0;
	drawText(x, y, label, co, limit);
	hitboxes.push_back(UiHitbox{x, y, visibleW, 1, action, p1, p2});
	return visibleW;
}

const char *facingName(int facing) {
	switch (facing & 3) {
		case 0: return "North";
		case 1: return "East";
		case 2: return "South";
		case 3: return "West";
	}
	return "-";
}

void moveSelector1x1Clamped(posi nextPos) {
	sizei map = game.getMapSize();
	int maxX = std::max(0, map.width - 1);
	int maxY = std::max(0, map.height - 1);
	nextPos.x = std::clamp(nextPos.x, 0, maxX);
	nextPos.y = std::clamp(nextPos.y, 0, maxY);
	tileSelector.setPos(nextPos);
}

// Budget panel interactive row indices
constexpr int kBudgetRowMode = 0;
constexpr int kBudgetRowTaxR = 1;
constexpr int kBudgetRowTaxC = 2;
constexpr int kBudgetRowTaxI = 3;
constexpr int kBudgetRowDeptStart = 4; // 4..11 = 8 active departments (Power..Roads)
constexpr int kActiveBudgetDeptCount = 8;
constexpr int kBudgetRowIssueBond = 12;
constexpr int kBudgetRowRepayBond = 13;
constexpr int kBudgetRowBailout = 14;
constexpr int kBudgetRowCount = 15;

// Game menu interactive row indices
constexpr int kMenuRowResume = 0;
constexpr int kMenuRowEconMode = 1;
constexpr int kMenuRowBudget = 2;
constexpr int kMenuRowHelp = 3;
constexpr int kMenuRowNewCity = 4;
constexpr int kMenuRowSaveLoad = 5;
constexpr int kMenuRowQuit = 6;
constexpr int kMenuRowCount = 7;

} // namespace

void UiState::init() {
	for (size_t i = 0; i < kToolCategoryCount; i++) {
		categoryTools[i].clear();
		selectedToolInCategory[i] = 0;
	}

	// 1: Zones
	categoryTools[static_cast<size_t>(ToolCategory::Zones)] = {
		{"Res", "Residential Zone", ToolCategory::Zones, ToolKind::Placeable, &res_zone_tile},
		{"Com", "Commercial Zone", ToolCategory::Zones, ToolKind::Placeable, &com_zone_tile},
		{"Ind", "Industrial Zone", ToolCategory::Zones, ToolKind::Placeable, &ind_zone_tile},
	};

	// 2: Roads
	categoryTools[static_cast<size_t>(ToolCategory::Roads)] = {
		{"Street", "Street", ToolCategory::Roads, ToolKind::Placeable, &street_plop},
		{"Road", "Road", ToolCategory::Roads, ToolKind::Placeable, &road_plop},
	};

	// 3: Power
	categoryTools[static_cast<size_t>(ToolCategory::Power)] = {
		{"Plant", "Power Plant", ToolCategory::Power, ToolKind::Placeable, &power_plant_plop},
		{"Pylon", "Power Line", ToolCategory::Power, ToolKind::Placeable, &power_line_plop},
	};

	// 4: Water
	categoryTools[static_cast<size_t>(ToolCategory::Water)] = {
		{"Pipe", "Water Pipe", ToolCategory::Water, ToolKind::WaterPipe, nullptr},
		{"Well", "Water Well", ToolCategory::Water, ToolKind::Placeable, &water_well_plop},
		{"Tower", "Water Tower", ToolCategory::Water, ToolKind::Placeable, &water_tower_plop},
		{"Pump", "Large Water Pump", ToolCategory::Water, ToolKind::Placeable, &water_pump_large_plop},
	};

	// 5: Civics
	categoryTools[static_cast<size_t>(ToolCategory::Civics)] = {
		{"Police", "Police Station", ToolCategory::Civics, ToolKind::Placeable, &police_station_plop},
		{"Fire", "Fire Station", ToolCategory::Civics, ToolKind::Placeable, &fire_station_plop},
		{"Clinic", "Clinic", ToolCategory::Civics, ToolKind::Placeable, &clinic_plop},
		{"School", "School", ToolCategory::Civics, ToolKind::Placeable, &school_plop},
		{"Park", "Park", ToolCategory::Civics, ToolKind::Placeable, &park_plop},
	};

	// 6: Terrain
	categoryTools[static_cast<size_t>(ToolCategory::Terrain)] = {
		{"Grass", "Grass", ToolCategory::Terrain, ToolKind::Placeable, &grass_tile},
		{"Sand", "Sand", ToolCategory::Terrain, ToolKind::Placeable, &sand_tile},
		{"Water", "Water", ToolCategory::Terrain, ToolKind::Placeable, &water_tile},
		{"Pool", "Pool", ToolCategory::Terrain, ToolKind::Placeable, &pool_plop},
	};

	// 7: Bulldoze
	categoryTools[static_cast<size_t>(ToolCategory::Bulldoze)] = {
		{"Bulldoze", "Bulldoze", ToolCategory::Bulldoze, ToolKind::Bulldoze, nullptr},
	};

	activeCategory = ToolCategory::Zones;
	activePanel = UiPanel::None;
	budgetCursor = 0;
	menuCursor = 0;
	quitRequested = false;
	autoSwitchedWaterOverlay = false;
	savedOverlayBeforePipe = OverlayView::Normal;
	menuChangedPause = false;
	hitboxes.clear();

	syncSelectorToCurrentTool();
}

void UiState::beginFrame() {
	hitboxes.clear();
}

const ToolEntry *UiState::currentTool() const {
	size_t ci = static_cast<size_t>(activeCategory);
	if (ci >= kToolCategoryCount || categoryTools[ci].empty())
		return nullptr;
	int idx = std::clamp(selectedToolInCategory[ci], 0, static_cast<int>(categoryTools[ci].size()) - 1);
	return &categoryTools[ci][static_cast<size_t>(idx)];
}

int UiState::toolCount(ToolCategory cat) const {
	size_t ci = static_cast<size_t>(cat);
	if (ci >= kToolCategoryCount)
		return 0;
	return static_cast<int>(categoryTools[ci].size());
}

const ToolEntry *UiState::getTool(ToolCategory cat, int idx) const {
	size_t ci = static_cast<size_t>(cat);
	if (ci >= kToolCategoryCount || idx < 0 || idx >= static_cast<int>(categoryTools[ci].size()))
		return nullptr;
	return &categoryTools[ci][static_cast<size_t>(idx)];
}

void UiState::restoreOverlayIfAutoSwitched() {
	if (autoSwitchedWaterOverlay) {
		overlayView = savedOverlayBeforePipe;
		autoSwitchedWaterOverlay = false;
	}
}

void UiState::syncSelectorToCurrentTool() {
	const ToolEntry *tool = currentTool();
	if (!tool)
		return;

	if (tool->kind == ToolKind::WaterPipe) {
		if (overlayView != OverlayView::Water) {
			savedOverlayBeforePipe = overlayView;
			overlayView = OverlayView::Water;
			autoSwitchedWaterOverlay = true;
		}
		tileSelector.setToolMode(SelectorToolMode::WaterPipe);
	} else if (tool->kind == ToolKind::Bulldoze) {
		restoreOverlayIfAutoSwitched();
		tileSelector.setToolMode(SelectorToolMode::Bulldoze);
	} else {
		// Staying in Water category keeps Water overlay if user wants to see pipes while dropping pumps
		if (tool->category != ToolCategory::Water)
			restoreOverlayIfAutoSwitched();
		tileSelector.selectPrototype(tool->prototype);
	}
	graphicsUpdate = true;
}

void UiState::selectCategory(ToolCategory cat, bool cycleIfAlreadyActive) {
	size_t ci = static_cast<size_t>(cat);
	if (ci >= kToolCategoryCount)
		return;

	if (activePanel != UiPanel::None)
		closePanel();

	if (cycleIfAlreadyActive && placementMode && activeCategory == cat && !categoryTools[ci].empty()) {
		selectedToolInCategory[ci] =
			(selectedToolInCategory[ci] + 1) % static_cast<int>(categoryTools[ci].size());
	}

	activeCategory = cat;
	placementMode = true;
	syncSelectorToCurrentTool();
}

void UiState::selectTool(ToolCategory cat, int idx) {
	size_t ci = static_cast<size_t>(cat);
	if (ci >= kToolCategoryCount || categoryTools[ci].empty())
		return;

	if (activePanel != UiPanel::None)
		closePanel();

	int count = static_cast<int>(categoryTools[ci].size());
	selectedToolInCategory[ci] = ((idx % count) + count) % count;
	activeCategory = cat;
	placementMode = true;
	syncSelectorToCurrentTool();
}

void UiState::cycleToolInCategory(int delta) {
	size_t ci = static_cast<size_t>(activeCategory);
	if (ci >= kToolCategoryCount || categoryTools[ci].empty())
		return;
	int count = static_cast<int>(categoryTools[ci].size());
	selectedToolInCategory[ci] = ((selectedToolInCategory[ci] + delta) % count + count) % count;
	placementMode = true;
	syncSelectorToCurrentTool();
}

void UiState::openPanel(UiPanel panel) {
	if (panel == UiPanel::None) {
		closePanel();
		return;
	}
	if (activePanel == panel)
		return;

	if (activePanel != UiPanel::None)
		closePanel();

	activePanel = panel;

	if (panel == UiPanel::Query) {
		savedToolModeBeforeQuery = tileSelector.toolMode;
		savedPlacementBeforeQuery = placementMode;
		placementMode = false;
		tileSelector.setToolMode(SelectorToolMode::Query);
	} else if (panel == UiPanel::GameMenu) {
		savedPausedBeforeMenu = simulation.clock.paused;
		if (!simulation.clock.paused) {
			simulation.clock.paused = true;
			menuChangedPause = true;
		} else {
			menuChangedPause = false;
		}
		menuCursor = 0;
	} else if (panel == UiPanel::Budget) {
		budgetCursor = std::clamp(budgetCursor, 0, kBudgetRowCount - 1);
	} else if (panel == UiPanel::SaveLoad) {
		refreshSaveEntries();
		saveCursor = std::clamp(saveCursor, 0, std::max(0, static_cast<int>(saveEntries.size()) - 1));
	}

	graphicsUpdate = true;
}

void UiState::refreshSaveEntries() {
	saveEntries = {"quicksave.city", "slot1.city", "slot2.city", "slot3.city"};
	std::vector<std::string> found = listCitySaves("saves");
	for (const std::string &name : found) {
		if (std::find(saveEntries.begin(), saveEntries.end(), name) == saveEntries.end()) {
			saveEntries.push_back(name);
		}
	}
	saveCursor = std::clamp(saveCursor, 0, std::max(0, static_cast<int>(saveEntries.size()) - 1));
}

void UiState::setToast(const std::string &msg, float seconds) {
	statusToast = msg;
	statusToastTimer = seconds;
}

void UiState::tickToast(float dtSeconds) {
	if (statusToastTimer > 0.0f) {
		statusToastTimer -= dtSeconds;
		if (statusToastTimer <= 0.0f) {
			statusToastTimer = 0.0f;
			statusToast.clear();
		}
	}
}

void UiState::closePanel() {
	if (activePanel == UiPanel::None)
		return;

	UiPanel prev = activePanel;
	activePanel = UiPanel::None;

	if (prev == UiPanel::Query) {
		placementMode = savedPlacementBeforeQuery;
		tileSelector.setToolMode(savedToolModeBeforeQuery);
	} else if (prev == UiPanel::GameMenu) {
		if (menuChangedPause) {
			simulation.clock.paused = savedPausedBeforeMenu;
			menuChangedPause = false;
		}
	}

	graphicsUpdate = true;
}

void UiState::togglePanel(UiPanel panel) {
	if (activePanel == panel)
		closePanel();
	else
		openPanel(panel);
}

bool UiState::executeAction(UiAction action, int param1, int param2) {
	switch (action) {
		case UiAction::None:
			return true;

		case UiAction::SelectCategory:
			if (param1 >= 0 && param1 < static_cast<int>(kToolCategoryCount)) {
				selectCategory(static_cast<ToolCategory>(param1), param2 != 0);
				return true;
			}
			return false;

		case UiAction::SelectTool:
			if (param1 >= 0 && param1 < static_cast<int>(kToolCategoryCount)) {
				selectTool(static_cast<ToolCategory>(param1), param2);
				return true;
			}
			return false;

		case UiAction::CycleDensity:
			cycleZoneDensity();
			graphicsUpdate = true;
			return true;

		case UiAction::CycleOverlay: {
			autoSwitchedWaterOverlay = false;
			uint8_t nextView = (static_cast<uint8_t>(overlayView) + 1) %
			                   static_cast<uint8_t>(OverlayView::Count);
			overlayView = static_cast<OverlayView>(nextView);
			tileSelector.syncSizeToTool();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::TogglePause:
			simulation.clock.togglePause();
			graphicsUpdate = true;
			return true;

		case UiAction::SpeedDown:
			simulation.clock.speedDown();
			graphicsUpdate = true;
			return true;

		case UiAction::SpeedUp:
			simulation.clock.speedUp();
			graphicsUpdate = true;
			return true;

		case UiAction::SkipMonth:
			simulation.clock.skipMonth();
			stepZoneGrowth(true);
			simulation.runFullUpdate();
			simulation.economy.stepMonthly();
			graphicsUpdate = true;
			return true;

		case UiAction::OpenPanel:
			openPanel(static_cast<UiPanel>(param1));
			return true;

		case UiAction::ClosePanel:
			closePanel();
			return true;

		case UiAction::TogglePanel:
			togglePanel(static_cast<UiPanel>(param1));
			return true;

		case UiAction::CycleEconomyMode:
			simulation.economy.cycleMode();
			simulation.runFullUpdate();
			graphicsUpdate = true;
			return true;

		case UiAction::AdjustTax: {
			if (simulation.economy.mode != EconomyMode::FullFinance)
				return true;
			ZoneType zt = static_cast<ZoneType>(param1);
			float cur = simulation.economy.effectiveTaxRate(zt);
			simulation.economy.setTaxRate(zt, cur + 0.01f * static_cast<float>(param2));
			simulation.runFullUpdate();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::AdjustFunding: {
			if (simulation.economy.mode != EconomyMode::FullFinance)
				return true;
			if (param1 < 1 || param1 >= static_cast<int>(BudgetDept::Count))
				return false;
			BudgetDept dept = static_cast<BudgetDept>(param1);
			float cur = simulation.economy.getDepartmentFunding(dept);
			simulation.economy.setDepartmentFunding(dept, cur + 0.10f * static_cast<float>(param2));
			simulation.runFullUpdate();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::IssueBond:
			simulation.economy.issueBond(5000.0);
			graphicsUpdate = true;
			return true;

		case UiAction::RepayBond:
			simulation.economy.repayBond(5000.0);
			graphicsUpdate = true;
			return true;

		case UiAction::Bailout:
			simulation.economy.triggerBailout();
			graphicsUpdate = true;
			return true;

		case UiAction::NewCity: {
			EconomyMode keepMode = simulation.economy.mode;
			closePanel();
			game.init({0, 0, tileMapWidth, tileMapHeight});
			simulation.economy.setMode(keepMode);
			simulation.runFullUpdate();
			syncSelectorToCurrentTool();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::QuickSave: {
			SaveLoadResult res = saveCityToFile("saves/quicksave.city");
			setToast(res.ok ? "Quick-saved saves/quicksave.city" : res.message);
			if (activePanel == UiPanel::SaveLoad)
				refreshSaveEntries();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::QuickLoad: {
			SaveLoadResult res = loadCityFromFile("saves/quicksave.city");
			if (res.ok) {
				if (activePanel != UiPanel::None)
					closePanel();
				syncSelectorToCurrentTool();
				setToast("Loaded saves/quicksave.city");
			} else {
				setToast(res.message);
			}
			graphicsUpdate = true;
			return true;
		}

		case UiAction::SaveSlot: {
			if (param1 < 0 || param1 >= static_cast<int>(saveEntries.size()))
				return false;
			std::string path = "saves/" + saveEntries[static_cast<size_t>(param1)];
			SaveLoadResult res = saveCityToFile(path);
			setToast(res.ok ? ("Saved " + path) : res.message);
			refreshSaveEntries();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::LoadSlot: {
			if (param1 < 0 || param1 >= static_cast<int>(saveEntries.size()))
				return false;
			std::string path = "saves/" + saveEntries[static_cast<size_t>(param1)];
			SaveLoadResult res = loadCityFromFile(path);
			if (res.ok) {
				closePanel();
				syncSelectorToCurrentTool();
				setToast("Loaded " + path);
			} else {
				setToast(res.message);
			}
			graphicsUpdate = true;
			return true;
		}

		case UiAction::DeleteSlot: {
			if (param1 < 0 || param1 >= static_cast<int>(saveEntries.size()))
				return false;
			std::string path = "saves/" + saveEntries[static_cast<size_t>(param1)];
			if (deleteCitySave(path)) {
				setToast("Deleted " + path);
			} else {
				setToast("Nothing to delete: " + saveEntries[static_cast<size_t>(param1)]);
			}
			refreshSaveEntries();
			graphicsUpdate = true;
			return true;
		}

		case UiAction::SaveNewSlot: {
			int idx = 1;
			std::string name;
			std::error_code ec;
			while (idx < 1000) {
				name = "city_" + std::to_string(idx) + ".city";
				if (!std::filesystem::exists("saves/" + name, ec))
					break;
				idx++;
			}
			std::string path = "saves/" + name;
			SaveLoadResult res = saveCityToFile(path);
			setToast(res.ok ? ("Saved " + path) : res.message);
			refreshSaveEntries();
			auto it = std::find(saveEntries.begin(), saveEntries.end(), name);
			if (it != saveEntries.end())
				saveCursor = static_cast<int>(it - saveEntries.begin());
			graphicsUpdate = true;
			return true;
		}

		case UiAction::QuitGame:
			quitRequested = true;
			return true;
	}
	return false;
}

bool UiState::handlePanelKey(int key) {
	if (activePanel == UiPanel::None || key == 0)
		return false;

	if (key == VK_ESCAPE) {
		closePanel();
		return true;
	}

	switch (activePanel) {
		case UiPanel::Query: {
			if (key == '?') {
				closePanel();
				return true;
			}
			if (key == 'm') {
				openPanel(UiPanel::GameMenu);
				return true;
			}
			if (key == 'b') {
				openPanel(UiPanel::Budget);
				return true;
			}
			if (key == 'h') {
				openPanel(UiPanel::Help);
				return true;
			}
			posi cur = tileSelector.selected.size.start();
			switch (key) {
				case 'w':
					moveSelector1x1Clamped(cur.north());
					mainCamera.centerOn(tileSelector.selected.size);
					graphicsUpdate = true;
					return true;
				case 's':
					moveSelector1x1Clamped(cur.south());
					mainCamera.centerOn(tileSelector.selected.size);
					graphicsUpdate = true;
					return true;
				case 'd':
					moveSelector1x1Clamped(cur.east());
					mainCamera.centerOn(tileSelector.selected.size);
					graphicsUpdate = true;
					return true;
				case 'a':
					moveSelector1x1Clamped(cur.west());
					mainCamera.centerOn(tileSelector.selected.size);
					graphicsUpdate = true;
					return true;
				default:
					return false; // allow camera arrows, zoom, overlays while querying
			}
		}

		case UiPanel::Help:
			if (key == 'h' || key == ' ' || key == '\n' || key == '\r') {
				closePanel();
				return true;
			}
			if (key == 'm') {
				openPanel(UiPanel::GameMenu);
				return true;
			}
			return true;

		case UiPanel::Budget: {
			if (key == 'b') {
				closePanel();
				return true;
			}
			if (key == 'm') {
				openPanel(UiPanel::GameMenu);
				return true;
			}
			if (key == VK_UP || key == 'w') {
				budgetCursor = (budgetCursor + kBudgetRowCount - 1) % kBudgetRowCount;
				return true;
			}
			if (key == VK_DOWN || key == 's') {
				budgetCursor = (budgetCursor + 1) % kBudgetRowCount;
				return true;
			}

			int delta = 0;
			if (key == VK_LEFT || key == 'a' || key == '-')
				delta = -1;
			else if (key == VK_RIGHT || key == 'd' || key == '=' || key == '+')
				delta = 1;

			if (delta != 0) {
				if (budgetCursor == kBudgetRowMode) {
					executeAction(UiAction::CycleEconomyMode);
				} else if (budgetCursor >= kBudgetRowTaxR && budgetCursor <= kBudgetRowTaxI) {
					int zt = (budgetCursor - kBudgetRowTaxR) + 1;
					executeAction(UiAction::AdjustTax, zt, delta);
				} else if (budgetCursor >= kBudgetRowDeptStart &&
				           budgetCursor < kBudgetRowDeptStart + kActiveBudgetDeptCount) {
					// BudgetDept::Power == 1 .. BudgetDept::Roads == 8
					int dept = (budgetCursor - kBudgetRowDeptStart) + 1;
					executeAction(UiAction::AdjustFunding, dept, delta);
				}
				return true;
			}

			if (key == '\n' || key == '\r' || key == ' ') {
				if (budgetCursor == kBudgetRowMode)
					executeAction(UiAction::CycleEconomyMode);
				else if (budgetCursor == kBudgetRowIssueBond)
					executeAction(UiAction::IssueBond);
				else if (budgetCursor == kBudgetRowRepayBond)
					executeAction(UiAction::RepayBond);
				else if (budgetCursor == kBudgetRowBailout)
					executeAction(UiAction::Bailout);
				return true;
			}
			return true;
		}

		case UiPanel::GameMenu: {
			if (key == 'm') {
				closePanel();
				return true;
			}
			if (key == VK_UP || key == 'w') {
				menuCursor = (menuCursor + kMenuRowCount - 1) % kMenuRowCount;
				return true;
			}
			if (key == VK_DOWN || key == 's') {
				menuCursor = (menuCursor + 1) % kMenuRowCount;
				return true;
			}
			if ((key == VK_LEFT || key == VK_RIGHT || key == 'a' || key == 'd') &&
			    menuCursor == kMenuRowEconMode) {
				executeAction(UiAction::CycleEconomyMode);
				return true;
			}
			if (key == '\n' || key == '\r' || key == ' ') {
				switch (menuCursor) {
					case kMenuRowResume: executeAction(UiAction::ClosePanel); break;
					case kMenuRowEconMode: executeAction(UiAction::CycleEconomyMode); break;
					case kMenuRowBudget: executeAction(UiAction::OpenPanel, static_cast<int>(UiPanel::Budget)); break;
					case kMenuRowHelp: executeAction(UiAction::OpenPanel, static_cast<int>(UiPanel::Help)); break;
					case kMenuRowNewCity: executeAction(UiAction::NewCity); break;
					case kMenuRowSaveLoad: executeAction(UiAction::OpenPanel, static_cast<int>(UiPanel::SaveLoad)); break;
					case kMenuRowQuit: executeAction(UiAction::QuitGame); break;
				}
				return true;
			}
			return true;
		}

		case UiPanel::SaveLoad: {
			if (key == 'm') {
				openPanel(UiPanel::GameMenu);
				return true;
			}
			if (saveEntries.empty())
				refreshSaveEntries();
			int count = static_cast<int>(saveEntries.size());
			if (key == VK_UP || key == 'w') {
				if (count > 0)
					saveCursor = (saveCursor + count - 1) % count;
				return true;
			}
			if (key == VK_DOWN || key == 's') {
				if (count > 0)
					saveCursor = (saveCursor + 1) % count;
				return true;
			}
			if (key == 'S' || key == 'W') {
				return true;
			}
			if (key == 'n') {
				executeAction(UiAction::SaveNewSlot);
				return true;
			}
			if (key == 'd' && count > 0) {
				executeAction(UiAction::DeleteSlot, saveCursor);
				return true;
			}
			if (key == 'l' && count > 0) {
				executeAction(UiAction::LoadSlot, saveCursor);
				return true;
			}
			if (key == '\n' || key == '\r' || key == ' ') {
				if (count > 0) {
					std::string path = "saves/" + saveEntries[static_cast<size_t>(saveCursor)];
					std::error_code ec;
					if (std::filesystem::exists(path, ec))
						executeAction(UiAction::LoadSlot, saveCursor);
					else
						executeAction(UiAction::SaveSlot, saveCursor);
				}
				return true;
			}
			if (key == 'e' || key == 'z') {
				if (count > 0)
					executeAction(UiAction::SaveSlot, saveCursor);
				return true;
			}
			return true;
		}

		case UiPanel::None:
			break;
	}
	return false;
}

bool UiState::handleMouseClick(int mx, int my) {
	// Reverse order: modal panels are registered last and take priority over HUD/toolbar.
	// Map tiles have no hitboxes so clicks on the map return false (keyboard-only map interaction).
	for (auto it = hitboxes.rbegin(); it != hitboxes.rend(); ++it) {
		if (it->contains(mx, my)) {
			return executeAction(it->action, it->param1, it->param2);
		}
	}
	return false;
}

void UiState::renderTopHud() {
	if (adv::height < 1 || adv::width < 20)
		return;

	fillRect(0, 0, adv::width, 1, L' ', kHudBg);

	// Right-aligned status summary: [Economy] Pop:N Y1 M1/D1 [||][-][1x][+] [60fps]
	const SimClock &clk = simulation.clock;
	const CityStats &st = simulation.stats;
	const EconomyState &econ = simulation.economy;

	char econBuf[48];
	color_t econCol = kHudAccent;
	if (econ.isFinanceEnabled()) {
		long long cash = static_cast<long long>(std::llround(econ.treasury));
		long long net = static_cast<long long>(std::llround(econ.lastLedger.netCashflow()));
		if (econ.bankrupt) {
			snprintf(econBuf, sizeof(econBuf), "BANKRUPT $%lld", cash);
			econCol = kHudDanger;
		} else {
			snprintf(econBuf, sizeof(econBuf), "$%lld(%+lld)", cash, net);
			econCol = (net >= 0) ? kHudGood : kHudWarn;
		}
	} else {
		snprintf(econBuf, sizeof(econBuf), "[%s]", economyModeName(econ.mode));
		econCol = kHudAccent;
	}

	char popDateBuf[64];
	snprintf(popDateBuf, sizeof(popDateBuf), " Pop:%i Y%i M%i/D%i ",
	         st.population, clk.year, clk.month, clk.day);

	char speedBuf[16];
	snprintf(speedBuf, sizeof(speedBuf), "[%s]", clk.speedLabel());

	char fpsBuf[20] = "";
	if (adv::width >= 108 && lastFps > 0.0f) {
		snprintf(fpsBuf, sizeof(fpsBuf), " %.0ffps", lastFps);
	}

	int rightWidth = static_cast<int>(std::strlen(econBuf)) +
	                 static_cast<int>(std::strlen(popDateBuf)) +
	                 3 + static_cast<int>(std::strlen(speedBuf)) + 3 +
	                 static_cast<int>(std::strlen(fpsBuf));

	int rightStart = std::max(0, adv::width - rightWidth);

	// Left-aligned clickable menu & view buttons (clipped cleanly before rightStart)
	int x = 0;
	int leftLimit = std::max(0, rightStart - 1);

	auto addTopBtn = [&](const char *lbl, color_t col, UiAction act, int p1 = 0) {
		if (x >= leftLimit)
			return;
		int w = drawButton(hitboxes, x, 0, lbl, col, act, p1, 0, leftLimit);
		x += w + 1;
	};

	addTopBtn("[Menu]", activePanel == UiPanel::GameMenu ? kHudActive : kHudBg,
	          UiAction::TogglePanel, static_cast<int>(UiPanel::GameMenu));
	addTopBtn("[Budget]", activePanel == UiPanel::Budget ? kHudActive : kHudBg,
	          UiAction::TogglePanel, static_cast<int>(UiPanel::Budget));
	addTopBtn("[Query]", activePanel == UiPanel::Query ? kHudActive : kHudBg,
	          UiAction::TogglePanel, static_cast<int>(UiPanel::Query));
	addTopBtn("[Help]", activePanel == UiPanel::Help ? kHudActive : kHudBg,
	          UiAction::TogglePanel, static_cast<int>(UiPanel::Help));

	char viewBtn[32];
	snprintf(viewBtn, sizeof(viewBtn), "[View:%s]", overlayViewName(overlayView));
	color_t viewCol = (overlayView == OverlayView::Normal) ? kHudBg : kHudWarn;
	addTopBtn(viewBtn, viewCol, UiAction::CycleOverlay, 0);

	// Render right status block + clickable speed buttons
	int rx = rightStart;
	drawText(rx, 0, econBuf, econCol);
	rx += static_cast<int>(std::strlen(econBuf));

	drawText(rx, 0, popDateBuf, kHudBg);
	rx += static_cast<int>(std::strlen(popDateBuf));

	rx += drawButton(hitboxes, rx, 0, "[-]", kHudBg, UiAction::SpeedDown);
	rx += drawButton(hitboxes, rx, 0, speedBuf, clk.paused ? kHudWarn : kHudGood, UiAction::TogglePause);
	rx += drawButton(hitboxes, rx, 0, "[+]", kHudBg, UiAction::SpeedUp);

	if (fpsBuf[0] != '\0') {
		drawText(rx, 0, fpsBuf, kHudBg);
	}
}

void UiState::renderBottomToolbar() {
	if (adv::height < 4 || adv::width < 20)
		return;

	int catRow = adv::height - 2;
	int toolRow = adv::height - 1;

	fillRect(0, catRow, adv::width, 2, L' ', kHudBg);

	// Row height-2: Category tabs [1:Zones] [2:Roads] ... [7:Bulldoze]
	int x = 0;
	for (size_t i = 0; i < kToolCategoryCount; i++) {
		ToolCategory cat = static_cast<ToolCategory>(i);
		char tab[24];
		snprintf(tab, sizeof(tab), "[%i:%s]", static_cast<int>(i + 1), toolCategoryName(cat));
		bool active = placementMode && (activeCategory == cat);
		color_t col = active ? kHudActive : kHudBg;
		int w = drawButton(hitboxes, x, catRow, tab, col,
		                   UiAction::SelectCategory, static_cast<int>(i), 0);
		x += w + 1;
		if (x >= adv::width)
			break;
	}

	// Row height-1: Sub-tools for active category + density/size/cost info
	if (activePanel == UiPanel::Query) {
		drawText(0, toolRow, "Query Mode: Move cursor with WASD to inspect tiles | Click panel or press ?/Esc to close",
		         kHudAccent);
		return;
	}

	if (!placementMode) {
		drawText(0, toolRow, "1-7 or click category to build | i:Build  u:Overlay  ?:Query  b:Budget  h:Help  m/Esc:Menu",
		         kHudBg);
		return;
	}

	size_t ci = static_cast<size_t>(activeCategory);
	int tx = 0;
	const EconomyState &econ = simulation.economy;
	int activeIdx = selectedToolInCategory[ci];

	for (size_t i = 0; i < categoryTools[ci].size(); i++) {
		const ToolEntry &te = categoryTools[ci][i];
		char item[40];
		int unitCost = 0;
		if (econ.isFinanceEnabled()) {
			if (te.kind == ToolKind::WaterPipe)
				unitCost = static_cast<int>(std::lround(econ.config.pipeBuildCost));
			else if (te.kind == ToolKind::Bulldoze)
				unitCost = static_cast<int>(std::lround(econ.config.bulldozeCostPerTile));
			else if (te.prototype)
				unitCost = te.prototype->getBuildCost();
		}

		if (econ.isFinanceEnabled() && unitCost > 0)
			snprintf(item, sizeof(item), "[%s $%i]", te.label, unitCost);
		else
			snprintf(item, sizeof(item), "[%s]", te.label);

		bool sel = (static_cast<int>(i) == activeIdx);
		color_t col = sel ? kHudActive : kHudBg;
		int w = drawButton(hitboxes, tx, toolRow, item, col,
		                   UiAction::SelectTool, static_cast<int>(ci), static_cast<int>(i));
		tx += w + 1;
		if (tx >= adv::width)
			break;
	}

	// Zone density clickable pill when in Zones category
	if (activeCategory == ToolCategory::Zones && tx + 10 < adv::width) {
		char densBuf[24];
		snprintf(densBuf, sizeof(densBuf), "[t:%s]", zoneDensityName(selectedZoneDensity));
		int w = drawButton(hitboxes, tx, toolRow, densBuf, kHudWarn, UiAction::CycleDensity);
		tx += w + 1;
	}

	// Right-side placement size / cost / key hint
	sizei s = tileSelector.selected.size;
	bool pipeMode = tileSelector.isEffectivePipeMode();
	bool bulldozeMode = (tileSelector.toolMode == SelectorToolMode::Bulldoze);
	char infoBuf[96];
	char costBuf[32] = "";
	if (econ.isFinanceEnabled()) {
		double est = bulldozeMode
			             ? game.estimateBulldozeCost(s, overlayView == OverlayView::Water)
			             : game.estimatePlacementCost(s, tileSelector.selected.parent, pipeMode);
		snprintf(costBuf, sizeof(costBuf), " $%.0f%s", est, econ.canAfford(est) ? "" : "!");
	}

	bool isZone = (activeCategory == ToolCategory::Zones && !pipeMode && !bulldozeMode);
	bool autoRoads = isZone && (s.width >= 5 || s.height >= 5);
	if (bulldozeMode) {
		snprintf(infoBuf, sizeof(infoBuf), "(%ix%i)%s WASD:size z:clear", s.width, s.height, costBuf);
	} else if (tileSelector.canResize()) {
		snprintf(infoBuf, sizeof(infoBuf), "(%ix%i%s)%s WASD:size z:place",
		         s.width, s.height, autoRoads ? "+rd" : "", costBuf);
	} else {
		snprintf(infoBuf, sizeof(infoBuf), "(%ix%i)%s [/]:tool z:place", s.width, s.height, costBuf);
	}

	int infoLen = static_cast<int>(std::strlen(infoBuf));
	int infoX = std::max(tx + 1, adv::width - infoLen);
	if (infoX < adv::width) {
		color_t ic = (econ.isFinanceEnabled() && std::strchr(costBuf, '!') != nullptr) ? kHudDanger : kHudAccent;
		drawText(infoX, toolRow, infoBuf, ic);
	}
}

void UiState::renderActivePanel() {
	switch (activePanel) {
		case UiPanel::Query: renderQueryPanel(); break;
		case UiPanel::Budget: renderBudgetPanel(); break;
		case UiPanel::Help: renderHelpPanel(); break;
		case UiPanel::GameMenu: renderGameMenuPanel(); break;
		case UiPanel::SaveLoad: renderSaveLoadPanel(); break;
		case UiPanel::None: break;
	}

	if (!statusToast.empty() && adv::height >= 4) {
		int len = static_cast<int>(statusToast.size()) + 2;
		int tx = std::max(0, adv::width - len - 1);
		char tbuf[128];
		snprintf(tbuf, sizeof(tbuf), " %s ", statusToast.c_str());
		drawText(tx, 1, tbuf, kHudActive, adv::width);
	}
}

void UiState::renderQueryPanel() {
	if (adv::width < 28 || adv::height < 12)
		return;

	int w = std::min(40, adv::width - 2);
	int h = std::min(22, adv::height - 3);
	int x = adv::width - w;
	int y = 1;

	// Catch-all hitbox so clicks inside panel don't bleed through
	hitboxes.push_back(UiHitbox{x, y, w, h, UiAction::None, 0, 0});
	drawPanelBox(x, y, w, h, "Tile Query");
	drawButton(hitboxes, x + w - 4, y, "[X]", kHudDanger, UiAction::ClosePanel);

	posi p = tileSelector.selected.size.start();
	int row = y + 1;
	int maxRow = y + h - 2;
	int maxX = x + w - 1;
	char line[96];

	auto put = [&](const char *str, color_t co = kPanelBg) {
		if (row <= maxRow)
			drawText(x + 2, row++, str, co, maxX);
	};

	if (!game.isInBounds(p)) {
		put("Out of map bounds", kHudWarn);
		return;
	}

	tileComplete tc = getComplete(p);
	tilePartial *tp = tc.partial;
	plop *pl = tc.plop_instance;

	snprintf(line, sizeof(line), "Tile: (%i, %i)  Base: %s",
	         p.x, p.y, tc.parent ? tc.parent->name : "None");
	put(line, kPanelTitle);

	if (tp && tp->hasZone()) {
		snprintf(line, sizeof(line), "Zone: %s [%s] Face:%s",
		         zoneTypeName(tp->getZoneType()),
		         zoneDensityName(tp->getZoneDensity()),
		         tp->hasZoneFacing() ? facingName(tp->getFacing()) : "None");
		put(line, kHudAccent);
	}

	if (tp) {
		snprintf(line, sizeof(line), "Pwr:%s  Wtr:%s  Pipe:%s  Rd:%s",
		         tp->hasPower() ? "Y" : "N",
		         tp->hasWater() ? "Y" : "N",
		         tp->hasUnderground(UNDERGROUND_WATER_PIPE) ? "Y" : "N",
		         tp->hasRoad() ? "Y" : "N");
		put(line, kPanelBg);
	}

	if (row <= maxRow) {
		drawHLine(x + 1, row++, w - 2, kPanelBorder);
	}

	if (pl) {
		snprintf(line, sizeof(line), "Bldg: %s (%ix%i)", pl->name, pl->size.width, pl->size.height);
		put(line, kPanelTitle);

		const BuildingProfile &bp = pl->building;
		if (bp.underConstruction) {
			snprintf(line, sizeof(line), "State: Constructing (%i%%)",
			         static_cast<int>(bp.constructionProgress * 100.0f));
			put(line, kHudWarn);
		} else if (bp.abandoned) {
			put("State: Abandoned", kHudDanger);
		} else {
			put("State: Active", kHudGood);
		}

		if (bp.isZonedBuilding()) {
			snprintf(line, sizeof(line), "Tier: %s %s Lvl %i",
			         zoneTypeName(bp.zoneType), zoneDensityName(bp.density), bp.level);
			put(line);
			snprintf(line, sizeof(line), "Occ: %i / %i  OffGrid: %i%%",
			         bp.occupants, bp.capacity, static_cast<int>(bp.offGridTolerance * 100.0f));
			put(line);
		}

		const ResourcePort &pw = pl->utility.ports[static_cast<size_t>(UtilityType::Power)];
		const ResourcePort &wt = pl->utility.ports[static_cast<size_t>(UtilityType::Water)];
		snprintf(line, sizeof(line), "Power: +%.0f / -%.0f (%s)",
		         pw.productionMax, pw.consumption, pl->utility.powered ? "OK" : "OFF");
		put(line, pl->utility.powered ? kHudGood : kHudWarn);

		snprintf(line, sizeof(line), "Water: +%.0f / -%.0f (%s)",
		         wt.productionMax, wt.consumption, pl->utility.watered ? "OK" : "DRY");
		put(line, pl->utility.watered ? kHudGood : kHudWarn);

		if (pl->utility.monthlyCost > 0.0f) {
			snprintf(line, sizeof(line), "Dept: %s  Upkeep: $%.0f/mo",
			         budgetDeptName(pl->utility.department), pl->utility.monthlyCost);
			put(line);
		}
	} else {
		put("No building on this tile", kPanelDim);
	}

	if (row <= maxRow) {
		drawHLine(x + 1, row++, w - 2, kPanelBorder);
	}

	auto pct = [&](ServiceType st) {
		return static_cast<int>(std::lround(simulation.services.get(st, p.x, p.y) * 100.0f));
	};
	snprintf(line, sizeof(line), "LandVal:%3i%%  Health:%3i%%", pct(ServiceType::LandValue), pct(ServiceType::Health));
	put(line);
	snprintf(line, sizeof(line), "Safety: %3i%%  Educ:  %3i%%",
	         100 - pct(ServiceType::Crime), pct(ServiceType::Education));
	put(line);
	snprintf(line, sizeof(line), "Pollut: %3i%%  Crime: %3i%%",
	         pct(ServiceType::Pollution), pct(ServiceType::Crime));
	put(line);

	if (y + h - 2 >= row) {
		drawText(x + 2, y + h - 2, "WASD:move cursor  ?/Esc:close", kHudAccent, maxX);
	}
}

void UiState::renderBudgetPanel() {
	if (adv::width < 48 || adv::height < 16)
		return;

	int w = std::min(66, adv::width - 2);
	int h = std::min(19, adv::height - 3);
	int x = (adv::width - w) / 2;
	int y = std::max(1, (adv::height - 2 - h) / 2);
	int maxX = x + w - 1;

	hitboxes.push_back(UiHitbox{x, y, w, h, UiAction::None, 0, 0});
	drawPanelBox(x, y, w, h, "Budget & Municipal Finance");
	drawButton(hitboxes, x + w - 4, y, "[X]", kHudDanger, UiAction::ClosePanel);

	const EconomyState &econ = simulation.economy;
	const MonthlyLedger &led = econ.lastLedger;
	bool full = (econ.mode == EconomyMode::FullFinance);

	char buf[96];

	// Row 1: Economy Mode + Cash + Net
	{
		int r = y + 1;
		bool sel = (budgetCursor == kBudgetRowMode);
		snprintf(buf, sizeof(buf), "%cMode: <%s>", sel ? '>' : ' ', economyModeName(econ.mode));
		drawButton(hitboxes, x + 2, r, buf, sel ? kPanelSelected : kHudAccent, UiAction::CycleEconomyMode, 0, 0, maxX);

		long long cash = static_cast<long long>(std::llround(econ.treasury));
		long long net = static_cast<long long>(std::llround(led.netCashflow()));
		snprintf(buf, sizeof(buf), "Cash:$%lld  Net:%+lld/mo", cash, net);
		drawText(x + 27, r, buf, econ.bankrupt ? kHudDanger : (net >= 0 ? kHudGood : kHudWarn), maxX);
	}

	// Row 2: Debt & status
	{
		int r = y + 2;
		snprintf(buf, sizeof(buf), " Debt: $%.0f (%i bonds)   Status: %s",
		         econ.totalDebt(), static_cast<int>(econ.loans.size()),
		         econ.bankrupt ? "BANKRUPT" : (econ.isFinanceEnabled() ? "Solvent" : "Sandbox (Free)"));
		drawText(x + 2, r, buf, econ.bankrupt ? kHudDanger : kPanelBg, maxX);
	}

	drawHLine(x + 1, y + 3, w - 2, kPanelBorder);

	// Row 4..7: Left = Tax Rates, Right = Monthly Ledger
	int midX = x + 33;
	drawText(x + 2, y + 4, full ? "TAX RATES (FullFinance)" : "TAX RATES (Read-Only)", kPanelTitle, midX - 1);
	drawText(midX, y + 4, "| MONTHLY CASHFLOW", kPanelTitle, maxX);

	const ZoneType taxZones[3] = {ZoneType::Residential, ZoneType::Commercial, ZoneType::Industrial};
	const char *taxNames[3] = {"Res", "Com", "Ind"};
	for (int i = 0; i < 3; i++) {
		int r = y + 5 + i;
		int rowIdx = kBudgetRowTaxR + i;
		bool sel = (budgetCursor == rowIdx);
		float rate = econ.effectiveTaxRate(taxZones[i]);
		float mod = econ.taxDemandModifier(taxZones[i]);
		int modPct = static_cast<int>(std::lround((mod - 1.0f) * 100.0f));
		snprintf(buf, sizeof(buf), "%c%s:%2i%%", sel ? '>' : ' ', taxNames[i], static_cast<int>(std::lround(rate * 100.0f)));
		drawText(x + 2, r, buf, sel ? kPanelSelected : kPanelBg, midX - 1);
		if (full) {
			drawButton(hitboxes, x + 11, r, "[-]", kHudWarn, UiAction::AdjustTax, static_cast<int>(taxZones[i]), -1, midX - 1);
			drawButton(hitboxes, x + 15, r, "[+]", kHudGood, UiAction::AdjustTax, static_cast<int>(taxZones[i]), 1, midX - 1);
		}
		snprintf(buf, sizeof(buf), "(%+i%%)", modPct);
		drawText(x + 19, r, buf, modPct >= 0 ? kHudGood : kHudWarn, midX - 1);
	}

	double totalUpkeep = led.upkeepPower + led.upkeepWater + led.upkeepCivics + led.upkeepRoads;
	snprintf(buf, sizeof(buf), "| Tax Income: +$%6.0f", led.totalIncome());
	drawText(midX, y + 5, buf, kHudGood, maxX);
	snprintf(buf, sizeof(buf), "| Upkeep:     -$%6.0f", totalUpkeep);
	drawText(midX, y + 6, buf, kHudWarn, maxX);
	snprintf(buf, sizeof(buf), "| Bond Debt:  -$%6.0f", led.loanPayments);
	drawText(midX, y + 7, buf, (led.loanPayments > 0.0) ? kHudWarn : kPanelBg, maxX);

	drawHLine(x + 1, y + 8, w - 2, kPanelBorder);

	// Row 9..13: Department Funding (2 columns of 4: Power..Roads)
	drawText(x + 2, y + 9, full ? "DEPARTMENT FUNDING (0-150%)" : "DEPARTMENT FUNDING (100% Fixed)", kPanelTitle, maxX);

	for (int dIdx = 0; dIdx < kActiveBudgetDeptCount; dIdx++) {
		BudgetDept dept = static_cast<BudgetDept>(dIdx + 1);
		int col = (dIdx < 4) ? 0 : 1;
		int r = y + 10 + (dIdx % 4);
		int cx = (col == 0) ? (x + 2) : midX;
		int rowLimit = (col == 0) ? (midX - 1) : maxX;
		int rowIdx = kBudgetRowDeptStart + dIdx;
		bool sel = (budgetCursor == rowIdx);

		int pct = static_cast<int>(std::lround(econ.getDepartmentFunding(dept) * 100.0f));

		snprintf(buf, sizeof(buf), "%c%-7s %3i%%", sel ? '>' : ' ', budgetDeptName(dept), pct);
		drawText(cx, r, buf, sel ? kPanelSelected : kPanelBg, rowLimit);
		if (full) {
			drawButton(hitboxes, cx + 14, r, "[-]", kHudWarn, UiAction::AdjustFunding, static_cast<int>(dept), -1, rowLimit);
			drawButton(hitboxes, cx + 18, r, "[+]", kHudGood, UiAction::AdjustFunding, static_cast<int>(dept), 1, rowLimit);
		}
	}

	if (y + 14 < y + h - 1)
		drawHLine(x + 1, y + 14, w - 2, kPanelBorder);

	// Row 15: Bond & Bailout actions
	if (y + 15 < y + h - 1) {
		int r = y + 15;
		int bx = x + 2;
		color_t cIssue = (budgetCursor == kBudgetRowIssueBond) ? kPanelSelected : (full ? kHudAccent : kPanelDim);
		bx += drawButton(hitboxes, bx, r, "[Issue $5k Bond]", cIssue, UiAction::IssueBond, 0, 0, maxX) + 2;

		color_t cRepay = (budgetCursor == kBudgetRowRepayBond) ? kPanelSelected : (full && !econ.loans.empty() ? kHudGood : kPanelDim);
		bx += drawButton(hitboxes, bx, r, "[Repay $5k]", cRepay, UiAction::RepayBond, 0, 0, maxX) + 2;

		color_t cBail = (budgetCursor == kBudgetRowBailout) ? kPanelSelected : (econ.bankrupt ? kHudDanger : kPanelDim);
		drawButton(hitboxes, bx, r, "[Emergency Bailout]", cBail, UiAction::Bailout, 0, 0, maxX);
	}

	// Row 16: Controls footer
	if (y + 16 < y + h - 1) {
		drawText(x + 2, y + 16, "Up/Dn:select  Lt/Rt:adjust  Enter:run  Click:-/+  b/Esc:close", kHudAccent, maxX);
	}
}

void UiState::renderHelpPanel() {
	if (adv::width < 44 || adv::height < 14)
		return;

	int w = std::min(66, adv::width - 2);
	int h = std::min(19, adv::height - 3);
	int x = (adv::width - w) / 2;
	int y = std::max(1, (adv::height - 2 - h) / 2);
	int maxX = x + w - 1;

	hitboxes.push_back(UiHitbox{x, y, w, h, UiAction::None, 0, 0});
	drawPanelBox(x, y, w, h, "Help & Controls");
	drawButton(hitboxes, x + w - 4, y, "[X]", kHudDanger, UiAction::ClosePanel);

	int r = y + 1;
	int maxRow = y + h - 2;
	auto put = [&](const char *str, color_t co = kPanelBg) {
		if (r <= maxRow)
			drawText(x + 2, r++, str, co, maxX);
	};

	put("CAMERA & NAVIGATION", kPanelTitle);
	put("  Arrows / WASD   Pan camera (WASD moves cursor in Build/Query)");
	put("  , / . / /       Zoom in / out / reset (4x)   c: Center cursor");
	put("BUILDING & ZONING", kPanelTitle);
	put("  1-7             Select tool category (press again to cycle)");
	put("  [ / ] or Tab    Previous / next tool in active category");
	put("  t               Cycle Zone Density (Low / Med / High)");
	put("  Shift+WASD      Resize area (Zones, Terrain, Park, Bulldoze)");
	put("  z / Enter       Place active tool (or clear in Bulldoze)");
	put("  x / i           Quick bulldoze / toggle Build mode");
	put("SIMULATION, OVERLAYS & PANELS", kPanelTitle);
	put("  Space / - / =   Pause / slower / faster (1x, 2x, 4x)  k:+1mo");
	put("  u               Cycle overlays: Normal->Water->Power->Services");
	put("  ? / b / h / m   Query / Budget / Help / Game Menu (or Esc)");
	put("  F5 / F9         Quick Save / Quick Load (saves/quicksave.city)");
	put("  j / o / l / q   Stats bars / Debug info / Plops only / Quit");
	put("Mouse clicks work on Top HUD, Toolbar & Panels (map is keyboard).", kHudAccent);
}

void UiState::renderGameMenuPanel() {
	if (adv::width < 34 || adv::height < 12)
		return;

	int w = std::min(46, adv::width - 2);
	int h = std::min(13, adv::height - 3);
	int x = (adv::width - w) / 2;
	int y = std::max(1, (adv::height - 2 - h) / 2);
	int maxX = x + w - 1;

	hitboxes.push_back(UiHitbox{x, y, w, h, UiAction::None, 0, 0});
	drawPanelBox(x, y, w, h, "TTY CITY - Game Menu");
	drawButton(hitboxes, x + w - 4, y, "[X]", kHudDanger, UiAction::ClosePanel);

	char modeLabel[44];
	snprintf(modeLabel, sizeof(modeLabel), "Economy Mode: <%s>", economyModeName(simulation.economy.mode));

	struct MenuItem {
		const char *label;
		UiAction action;
		int p1;
		color_t color;
	};
	MenuItem items[kMenuRowCount] = {
		{"Resume Game", UiAction::ClosePanel, 0, kHudGood},
		{modeLabel, UiAction::CycleEconomyMode, 0, kHudAccent},
		{"Budget & Finances (b)", UiAction::OpenPanel, static_cast<int>(UiPanel::Budget), kPanelBg},
		{"Help & Controls (h)", UiAction::OpenPanel, static_cast<int>(UiPanel::Help), kPanelBg},
		{"New City (Reset Map)", UiAction::NewCity, 0, kHudWarn},
		{"Save / Load City (.city)", UiAction::OpenPanel, static_cast<int>(UiPanel::SaveLoad), kHudAccent},
		{"Quit to Terminal", UiAction::QuitGame, 0, kHudDanger},
	};

	for (int i = 0; i < kMenuRowCount; i++) {
		int r = y + 2 + i;
		if (r >= y + h - 2)
			break;
		bool sel = (menuCursor == i);
		char line[64];
		snprintf(line, sizeof(line), "%c %-38s", sel ? '>' : ' ', items[i].label);
		drawButton(hitboxes, x + 2, r, line, sel ? kPanelSelected : items[i].color,
		           items[i].action, items[i].p1, 0, maxX);
	}

	if (y + h - 2 >= y + 2) {
		drawText(x + 2, y + h - 2, "Up/Dn:choose  Enter/Click:select  Esc:back", kHudAccent, maxX);
	}
}

void UiState::renderSaveLoadPanel() {
	if (adv::width < 46 || adv::height < 12)
		return;

	if (saveEntries.empty())
		refreshSaveEntries();

	int w = std::min(62, adv::width - 2);
	int visibleSlots = std::clamp(static_cast<int>(saveEntries.size()), 4, std::max(4, adv::height - 10));
	int h = std::min(visibleSlots + 6, adv::height - 3);
	int x = (adv::width - w) / 2;
	int y = std::max(1, (adv::height - 2 - h) / 2);
	int maxX = x + w - 1;

	hitboxes.push_back(UiHitbox{x, y, w, h, UiAction::None, 0, 0});
	drawPanelBox(x, y, w, h, "Save / Load City (saves/*.city)");
	drawButton(hitboxes, x + w - 4, y, "[X]", kHudDanger, UiAction::ClosePanel);

	// Top action row
	int bx = x + 2;
	bx += drawButton(hitboxes, bx, y + 1, "[+ New Save]", kHudGood, UiAction::SaveNewSlot, 0, 0, maxX) + 2;
	bx += drawButton(hitboxes, bx, y + 1, "[Back to Menu]", kHudAccent,
	                 UiAction::OpenPanel, static_cast<int>(UiPanel::GameMenu), 0, maxX);

	drawHLine(x + 1, y + 2, w - 2, kPanelBorder);

	int maxRows = h - 5;
	int scrollStart = 0;
	if (saveCursor >= maxRows)
		scrollStart = saveCursor - maxRows + 1;

	for (int i = 0; i < maxRows && (scrollStart + i) < static_cast<int>(saveEntries.size()); i++) {
		int idx = scrollStart + i;
		int r = y + 3 + i;
		const std::string &name = saveEntries[static_cast<size_t>(idx)];
		std::string fullPath = "saves/" + name;
		std::error_code ec;
		bool exists = std::filesystem::exists(fullPath, ec);
		bool sel = (idx == saveCursor);

		char line[64];
		snprintf(line, sizeof(line), "%c %-24s %s", sel ? '>' : ' ', name.c_str(), exists ? "saved" : "empty");
		drawText(x + 2, r, line, sel ? kPanelSelected : (exists ? kPanelBg : kPanelDim), maxX - 20);

		int btnX = x + w - 20;
		btnX += drawButton(hitboxes, btnX, r, "[Save]", kHudGood, UiAction::SaveSlot, idx, 0, maxX) + 1;
		btnX += drawButton(hitboxes, btnX, r, "[Load]", exists ? kHudAccent : kPanelDim,
		                   exists ? UiAction::LoadSlot : UiAction::None, idx, 0, maxX) + 1;
		drawButton(hitboxes, btnX, r, "[Del]", exists ? kHudDanger : kPanelDim,
		           exists ? UiAction::DeleteSlot : UiAction::None, idx, 0, maxX);
	}

	if (y + h - 2 >= y + 3) {
		drawText(x + 2, y + h - 2, "Up/Dn:slot  Enter:load/save  z:save  l:load  d:del  n:new", kHudAccent, maxX);
	}
}
