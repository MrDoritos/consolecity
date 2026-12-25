#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "sim/economy.h"
#include "world/entities.h"
#include "world/tile_data.h"

enum class ToolCategory : uint8_t {
	Zones = 0,
	Roads,
	Power,
	Water,
	Civics,
	Terrain,
	Bulldoze,
	Count
};

constexpr size_t kToolCategoryCount = static_cast<size_t>(ToolCategory::Count);

const char *toolCategoryName(ToolCategory cat);

enum class ToolKind : uint8_t {
	Placeable = 0,
	WaterPipe,
	Bulldoze
};

struct ToolEntry {
	const char *label = "";
	const char *fullName = "";
	ToolCategory category = ToolCategory::Zones;
	ToolKind kind = ToolKind::Placeable;
	tileBase *prototype = nullptr;
};

enum class UiPanel : uint8_t {
	None = 0,
	Query,
	Budget,
	Help,
	GameMenu,
	SaveLoad
};

enum class UiAction : uint8_t {
	None = 0,
	SelectCategory,
	SelectTool,
	CycleDensity,
	CycleOverlay,
	TogglePause,
	SpeedDown,
	SpeedUp,
	SkipMonth,
	OpenPanel,
	ClosePanel,
	TogglePanel,
	CycleEconomyMode,
	AdjustTax,      // param1: ZoneType (1=R,2=C,3=I), param2: delta (-1 or +1)
	AdjustFunding,  // param1: BudgetDept index, param2: delta (-1 or +1)
	IssueBond,
	RepayBond,
	Bailout,
	NewCity,
	QuickSave,
	QuickLoad,
	SaveSlot,       // param1: index into saveEntries
	LoadSlot,       // param1: index into saveEntries
	DeleteSlot,     // param1: index into saveEntries
	SaveNewSlot,
	QuitGame
};

struct UiHitbox {
	int x = 0;
	int y = 0;
	int w = 0;
	int h = 0;
	UiAction action = UiAction::None;
	int param1 = 0;
	int param2 = 0;

	bool contains(int mx, int my) const {
		return mx >= x && mx < x + w && my >= y && my < y + h;
	}
};

struct UiState {
	ToolCategory activeCategory = ToolCategory::Zones;
	int selectedToolInCategory[kToolCategoryCount] = {0, 0, 0, 0, 0, 0, 0};
	std::vector<ToolEntry> categoryTools[kToolCategoryCount];

	UiPanel activePanel = UiPanel::None;
	int budgetCursor = 0;
	int menuCursor = 0;
	int saveCursor = 0;
	std::vector<std::string> saveEntries;
	bool quitRequested = false;

	// Transient status toast for save/load feedback
	std::string statusToast;
	float statusToastTimer = 0.0f;

	// Saved state when temporarily switching to WaterPipe or Query/GameMenu
	bool autoSwitchedWaterOverlay = false;
	OverlayView savedOverlayBeforePipe = OverlayView::Normal;
	bool savedPausedBeforeMenu = false;
	bool menuChangedPause = false;
	SelectorToolMode savedToolModeBeforeQuery = SelectorToolMode::Placeable;
	bool savedPlacementBeforeQuery = false;

	// Live frame metrics shown in Top HUD
	float lastFps = 0.0f;
	float lastFrameMs = 0.0f;

	// Registered clickable hitboxes for the current frame (top/bottom HUD + active panel)
	std::vector<UiHitbox> hitboxes;

	void init();
	void beginFrame();

	const ToolEntry *currentTool() const;
	int toolCount(ToolCategory cat) const;
	const ToolEntry *getTool(ToolCategory cat, int idx) const;

	void selectCategory(ToolCategory cat, bool cycleIfAlreadyActive = false);
	void selectTool(ToolCategory cat, int idx);
	void cycleToolInCategory(int delta);
	void syncSelectorToCurrentTool();

	void openPanel(UiPanel panel);
	void closePanel();
	void togglePanel(UiPanel panel);
	void refreshSaveEntries();
	void setToast(const std::string &msg, float seconds = 3.0f);
	void tickToast(float dtSeconds);

	// Handles keyboard input when a modal/side panel is open; returns true if consumed
	bool handlePanelKey(int key);

	// Unified dispatcher for keyboard and mouse UI actions
	bool executeAction(UiAction action, int param1 = 0, int param2 = 0);

	// Mouse click handler strictly for menus/toolbars (returns false on map clicks)
	bool handleMouseClick(int mx, int my);

	void renderTopHud();
	void renderBottomToolbar();
	void renderActivePanel();

private:
	void restoreOverlayIfAutoSwitched();
	void renderQueryPanel();
	void renderBudgetPanel();
	void renderHelpPanel();
	void renderGameMenuPanel();
	void renderSaveLoadPanel();
};

extern UiState uiState;
