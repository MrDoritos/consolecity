#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "math/geometry.h"
#include "platform/graphics_backend.h"
#include "render/camera.h"
#include "render/sprite.h"
#include "render/target.h"
#include "sim/sim_clock.h"
#include "sim/simulation.h"
#include "sim/zone_growth.h"
#include "ui/display.h"
#include "ui/ui_state.h"
#include "world/entities.h"
#include "world/game.h"
#include "world/save_load.h"
#include "world/zoning.h"

static int testsPassed = 0;

#define RUN_TEST(fn)                                      \
	do {                                                  \
		fn();                                             \
		testsPassed++;                                    \
		printf("  [PASS] %s\n", #fn);                     \
	} while (0)

static void test_geometry_bounds_and_ops() {
	posi a(3, 4);
	posi b(1, 2);
	assert((a + b) == posi(4, 6));
	assert((a - b) == posi(2, 2));

	sizei map(0, 0, 100, 100);
	assert(map.contains(sizei(0, 0, 1, 1)));
	assert(map.contains(sizei(99, 99, 1, 1)));
	assert(map.contains(sizei(98, 98, 2, 2)));
	assert(!map.contains(sizei(99, 99, 2, 2)));
	assert(!map.contains(sizei(-1, 0, 1, 1)));
	assert(!map.contains(sizei(100, 0, 1, 1)));
	assert(!map.contains(sizei(0, 0, 0, 1)));

	sizei big(0, 0, 20, 20);
	sizei small(5, 5, 2, 2);
	assert(big.overlaps(small));
	assert(small.overlaps(big));

	sizei horiz(0, 5, 20, 2);
	sizei vert(5, 0, 2, 20);
	assert(horiz.overlaps(vert));
	assert(vert.overlaps(horiz));

	sizei disjoint(25, 25, 4, 4);
	assert(!big.overlaps(disjoint));

	cpix c = get_cpix(L'A', FWHITE | BBLACK);
	assert(c.a == 255);
	cpix n = null_cpix();
	assert(n.ch == 0 && n.a == 0);
}

static void test_piece_strict_weak_ordering() {
	std::vector<piece> items;
	for (int x = 0; x < 4; x++) {
		for (int y = 0; y < 4; y++) {
			items.emplace_back(&grass_tile, sizei(x, y, 1, 1));
			items.emplace_back(&sand_tile, sizei(x, y, 1, 1));
		}
	}

	for (size_t i = 0; i < items.size(); i++) {
		assert(!(items[i] < items[i]));
		for (size_t j = 0; j < items.size(); j++) {
			if (items[i] < items[j]) {
				assert(!(items[j] < items[i]));
			}
		}
	}

	std::set<piece> s(items.begin(), items.end());
	assert(s.size() == items.size());

	tileComplete tc1(&grass_tile, nullptr, sizei(0, 2, 1, 1));
	tileComplete tc2(&grass_tile, nullptr, sizei(1, 1, 1, 1));
	assert(tc1 < tc2);
	assert(!(tc2 < tc1));
}

static void test_tile_partial_bitfields() {
	tilePartial tp;
	assert(!tp.isPlop());
	assert(tp.getPlopId() == 0);

	tp.setBuildingId(11);
	tp.setAnimationProgress(4.0f / 7.0f);
	tp.setPlopId(123456);

	assert(tp.isPlop());
	assert(tp.getPlopId() == 123456);
	assert(tp.getBuildingId() == 11);
	assert(std::fabs(tp.getAnimationProgress() - (4.0f / 7.0f)) < 0.01f);

	tp.setPlopId(0);
	assert(!tp.isPlop());
	assert(tp.getPlopId() == 0);
	assert(tp.getBuildingId() == 11);

	assert(!tp.hasUnderground(UNDERGROUND_WATER_PIPE));
	tp.setUnderground(UNDERGROUND_WATER_PIPE);
	assert(tp.hasUnderground(UNDERGROUND_WATER_PIPE));
	tp.setUnderground(UNDERGROUND_SUBWAY);
	assert(tp.hasUnderground(UNDERGROUND_WATER_PIPE));
	assert(tp.hasUnderground(UNDERGROUND_SUBWAY));

	tp.clearUnderground(UNDERGROUND_WATER_PIPE);
	assert(!tp.hasUnderground(UNDERGROUND_WATER_PIPE));
	assert(tp.hasUnderground(UNDERGROUND_SUBWAY));

	tp.setUnderground(0);
	assert(!tp.hasUnderground(UNDERGROUND_SUBWAY));
}

static void test_pixel_image_and_sprites() {
	pixel_image img;
	img.load("dummy.png");
	assert(img.stbi == true);
	assert(img.getWidth() == 32 && img.getHeight() == 32);

	pixel pNeg = img.sampleImage(-1.0f, -1.0f);
	pixel pOver = img.sampleImage(2.0f, 2.0f);
	assert(pNeg.r == 255 && pOver.r == 255);

	img.blank({8, 8});
	assert(img.stbi == false);
	assert(img.sampleImage(0.5f, 0.5f).a == 0);

	pixel_image dst;
	dst.blank({4, 4});
	for (int i = 0; i < 4 * 4; i++) {
		dst.textureData[i * 4 + 0] = 200;
		dst.textureData[i * 4 + 3] = 255;
	}
	pixel_image transparentSrc;
	transparentSrc.blank({4, 4});
	dst.overlay(&transparentSrc);
	assert(dst.sampleImage(0.5f, 0.5f).r == 200);
	assert(dst.sampleImage(0.5f, 0.5f).a == 255);

	mainAtlas.blank({256, 256});
	initPlaceholderSprites();
	assert(power_plant_sprite.getDim() == posi(32, 48));
	assert(power_plant_sprite.sampleImage(0.5f, 0.7f).a == 255);
	// Corners outside the bottom 2x2 isometric diamond must remain transparent (no overlap on front tiles)
	assert(power_plant_sprite.sampleImage(0.99f, 0.99f).a == 0);
	assert(power_plant_sprite.sampleImage(0.01f, 0.99f).a == 0);
	assert(powered_tile_sprite.sampleImage(0.5f, 0.5f).a == 255);

	sprite sp(0, 0, 1, 1);
	assert(sp.atlasPixelArea == sizei(0, 0, 16, 16));
	sp.setAtlas({2, 3, 2, 3});
	assert(sp.atlasPixelArea == sizei(32, 48, 32, 48));
	assert(sp.getDim() == posi(32, 48));

	clear_retained_targets();
	retained_target *rt = make_or_get_retained_target(&sp, {0, 0, 8, 4}, 0);
	assert(rt->persistent == false);
	assert(rt->render == false);
	assert(rt->shouldDelete() == true);
	rt->render = true;
	assert(rt->shouldDelete() == false);
	prune_unused_retained_targets();
	assert(retained_targets.size() == 1);
	assert(rt->render == false);
	prune_unused_retained_targets();
	assert(retained_targets.empty());
}

static void test_place_destroy_and_stale() {
	logFile = nullptr;
	game.init({0, 0, 20, 20});

	size_t baselineInstances = registry.instances.size();

	game.place({10, 10, 2, 2}, &building3_plop);
	assert(registry.instances.size() == baselineInstances + 1);

	tileComplete origin = getComplete(10, 10);
	assert(origin.plop_instance != nullptr);
	assert(origin.partial->isPlop());
	int plopId = origin.plop_instance->id;
	assert(plopId != building3_plop.id);
	assert(registry.getInstance(plopId) == origin.plop_instance);

	for (int x = 10; x < 12; x++) {
		for (int y = 10; y < 12; y++) {
			tileComplete tc = getComplete(x, y);
			assert(tc.plop_instance == origin.plop_instance);
			assert(tc.partial->getPlopId() == plopId);
			assert(!tc.plop_instance->stale(tc));
			assert(!tc.parent->stale(tc));
		}
	}

	game.destroy({11, 11, 1, 1});
	assert(registry.getInstance(plopId) == nullptr);
	assert(registry.instances.size() == baselineInstances);
	for (int x = 10; x < 12; x++) {
		for (int y = 10; y < 12; y++) {
			tileComplete tc = getComplete(x, y);
			assert(!tc.partial->isPlop());
			assert(tc.partial->getPlopId() == 0);
			assert(tc.plop_instance == nullptr);
		}
	}

	game.place({12, 12, 2, 2}, &building3_plop);
	game.destroy({12, 12, 2, 2});
	assert(registry.instances.size() == baselineInstances);

	game.place({19, 19, 1, 1}, &water_well_plop);
	tileComplete edge = getComplete(19, 19);
	assert(edge.plop_instance != nullptr);
	assert(edge.partial->hasUnderground(UNDERGROUND_WATER_PIPE));

	game.shutdown();
}

static void test_bulk_resize_policy() {
	logFile = nullptr;
	game.init({0, 0, 20, 20});
	overlayView = OverlayView::Normal;

	// Verify resizable vs fixed-size tool policy
	assert(grass_tile.isResizable());
	assert(sand_tile.isResizable());
	assert(water_tile.isResizable());
	assert(pool_plop.isResizable());

	assert(!power_plant_plop.isResizable());
	assert(!power_line_plop.isResizable());
	assert(!water_tower_plop.isResizable());
	assert(!water_well_plop.isResizable());
	assert(!water_pump_large_plop.isResizable());
	assert(!road_plop.isResizable());
	assert(!street_plop.isResizable());
	assert(!tall_building_plop.isResizable());
	assert(!building3_plop.isResizable());

	auto findPlaceableIndex = [](tileBase *proto) -> int {
		for (int i = 0; i < registry.getPlaceableCount(); i++) {
			if (registry.getPlaceable(i) == proto)
				return i;
		}
		return -1;
	};

	// Power plant (2x2 fixed) cannot be stretched to 6x5 and never mutates defaultSize
	int ppIdx = findPlaceableIndex(&power_plant_plop);
	assert(ppIdx >= 0);
	tileSelector.set(ppIdx);
	assert(!tileSelector.canResize());
	assert(tileSelector.selected.size.width == 2 && tileSelector.selected.size.height == 2);
	tileSelector.setArea({5, 5, 6, 5});
	assert(tileSelector.selected.size == sizei(5, 5, 2, 2));
	assert(tileSelector.selected.parent->getDefaultSize() == sizei(0, 0, 2, 2));
	assert(tileSelection::fitSelection({5, 5, 6, 5}, tileSelector.selected.parent).size() == 1);

	// Pool (1x1 resizable) allows bulk resizing and places cleanly across the area
	int poolIdx = findPlaceableIndex(&pool_plop);
	assert(poolIdx >= 0);
	tileSelector.set(poolIdx);
	assert(tileSelector.canResize());
	tileSelector.setArea({10, 10, 3, 2});
	assert(tileSelector.selected.size == sizei(10, 10, 3, 2));
	assert(tileSelection::fitSelection(tileSelector.selected.size, tileSelector.selected.parent).size() == 6);

	// Water overlay locks selector to 1x1 non-resizable pipes
	overlayView = OverlayView::Water;
	tileSelector.syncSizeToTool();
	assert(!tileSelector.canResize());
	assert(tileSelector.selected.size == sizei(10, 10, 1, 1));
	tileSelector.setArea({10, 10, 4, 4});
	assert(tileSelector.selected.size == sizei(10, 10, 1, 1));

	// Returning to Normal restores active tool's default size cleanly
	overlayView = OverlayView::Normal;
	tileSelector.set(ppIdx);
	tileSelector.syncSizeToTool();
	assert(tileSelector.selected.size.width == 2 && tileSelector.selected.size.height == 2);

	game.shutdown();
}

static void test_zoning_placement_facing_and_auto_roads() {
	logFile = nullptr;
	mainAtlas.blank({256, 256});
	initPlaceholderSprites();

	// Verify distinct R/C/I zone sprite palettes initialized cleanly
	pixel resFill = zoneSprites[0][0].bg.sampleImage(0.5f, 0.5f);
	pixel comFill = zoneSprites[1][0].bg.sampleImage(0.5f, 0.5f);
	pixel indFill = zoneSprites[2][0].bg.sampleImage(0.5f, 0.5f);
	assert(resFill.g > resFill.b && resFill.g > resFill.r);
	assert(comFill.b > comFill.r);
	assert(indFill.r > indFill.b && indFill.g > indFill.b);

	// Verify tilePartial zone bits do not collide with plopId
	tilePartial ztp;
	ztp.setZoneType(ZoneType::Commercial);
	ztp.setZoneDensity(ZoneDensity::High);
	ztp.setZoneFacing(true);
	ztp.setFacing(2);
	ztp.setPlopId(42);
	assert(ztp.getZoneType() == ZoneType::Commercial);
	assert(ztp.getZoneDensity() == ZoneDensity::High);
	assert(ztp.hasZoneFacing());
	assert(ztp.getFacing() == 2);
	assert(ztp.isPlop() && ztp.getPlopId() == 42);
	ztp.clearZone();
	assert(!ztp.hasZone() && !ztp.hasZoneFacing());
	assert(ztp.isPlop() && ztp.getPlopId() == 42);

	game.init({0, 0, 24, 24});
	std::srand(12345);
	game.destroy({0, 0, 24, 24});

	// Density cycling: Low -> Medium -> High -> Low
	selectedZoneDensity = ZoneDensity::Low;
	cycleZoneDensity();
	assert(selectedZoneDensity == ZoneDensity::Medium);
	cycleZoneDensity();
	assert(selectedZoneDensity == ZoneDensity::High);
	cycleZoneDensity();
	assert(selectedZoneDensity == ZoneDensity::Low);

	// Small 3x3 Commercial zone without nearby road: no auto-streets, no facing yet
	assert(com_zone_tile.isResizable());
	game.place({4, 4, 3, 3}, &com_zone_tile);
	assert(getPartial(5, 5)->getZoneType() == ZoneType::Commercial);
	assert(getPartial(5, 5)->getZoneDensity() == ZoneDensity::Low);
	assert(!getPartial(5, 5)->hasZoneFacing());

	// Place a road directly north (y=3) -> row y=4 (dist 1) & row y=5 (dist 2) face NORTH (0)
	for (int x = 4; x < 7; x++) {
		game.place({x, 3, 1, 1}, &road_plop);
	}
	assert(getPartial(5, 4)->hasZoneFacing() && getPartial(5, 4)->getFacing() == 0);
	assert(getPartial(5, 5)->hasZoneFacing() && getPartial(5, 5)->getFacing() == 0);

	// Expanded 7x6 Residential Medium zone auto-generates streets and faces every zone tile to a street <= 2 away
	game.destroy({0, 0, 24, 24});
	selectedZoneDensity = ZoneDensity::Medium;
	ZonePlacementPlan plan = planZonePlacement({10, 10, 7, 6}, ZoneType::Residential, selectedZoneDensity);
	assert(plan.hasAutoStreets());
	assert(!plan.zoneTiles.empty());

	game.place({10, 10, 7, 6}, &res_zone_tile);
	simulation.runFullUpdate();

	for (const posi &sp : plan.streetTiles) {
		assert(isMapRoadTile(sp));
	}
	for (const posi &zp : plan.zoneTiles) {
		tilePartial *tp = getPartial(zp);
		assert(tp->getZoneType() == ZoneType::Residential);
		assert(tp->getZoneDensity() == ZoneDensity::Medium);
		assert(tp->hasZoneFacing());
		assert(tp->hasRoad()); // Guaranteed within road access radius (<= 2)
	}

	// Verify destroying a zoned tile clears zoning
	posi sampleZ = plan.zoneTiles.front();
	game.destroy(sampleZ.with(1, 1));
	assert(!getPartial(sampleZ)->hasZone());

	// Verify live zone + auto-street selector preview, 4-way WASD expansion, and area preservation across zone types
	immediateTarget = new adv_target();
	mainTarget = new buffer_target(immediateTarget->getSize());
	activeTarget = mainTarget;
	overlayView = OverlayView::Normal;
	placementMode = true;
	int resIdx = -1, comIdx = -1, indIdx = -1, ppIdx = -1;
	for (int i = 0; i < registry.getPlaceableCount(); i++) {
		if (registry.getPlaceable(i) == &res_zone_tile) resIdx = i;
		if (registry.getPlaceable(i) == &com_zone_tile) comIdx = i;
		if (registry.getPlaceable(i) == &ind_zone_tile) indIdx = i;
		if (registry.getPlaceable(i) == &power_plant_plop) ppIdx = i;
	}
	assert(resIdx >= 0 && comIdx >= 0 && indIdx >= 0 && ppIdx >= 0);

	// Start at (10, 10) with Residential and expand NORTH (W) and WEST (A)
	tileSelector.set(resIdx);
	tileSelector.setPos({10, 10});
	assert(tileSelector.selected.size == sizei(10, 10, 1, 1));
	assert(tileSelector.resizeBy(0, -1));
	assert(tileSelector.resizeBy(0, -1));
	assert(tileSelector.resizeBy(-1, 0));
	assert(tileSelector.selected.size == sizei(9, 8, 2, 3));

	// Pull back across anchor southward (S) and eastward (D) to expand SE
	assert(tileSelector.resizeBy(0, 1));
	assert(tileSelector.resizeBy(0, 1));
	assert(tileSelector.resizeBy(0, 1)); // crosses anchor to y=11
	assert(tileSelector.resizeBy(1, 0));
	assert(tileSelector.resizeBy(1, 0)); // crosses anchor to x=11
	assert(tileSelector.selected.size == sizei(10, 10, 2, 2));

	// Expand to 6x5 and switch Residential -> Commercial -> Industrial: resized area must be preserved!
	tileSelector.setArea({2, 2, 6, 5});
	tileSelector.set(comIdx);
	assert(tileSelector.selected.size == sizei(2, 2, 6, 5));
	tileSelector.set(indIdx);
	assert(tileSelector.selected.size == sizei(2, 2, 6, 5));
	display();

	// Switching from a zone to a non-zone (Power Plant 2x2) resets cleanly to 2x2
	tileSelector.set(ppIdx);
	assert(tileSelector.selected.size == sizei(2, 2, 2, 2));
	assert(!tileSelector.resizeBy(1, 0));

	selectedZoneDensity = ZoneDensity::Low;
	game.shutdown();
	clear_retained_targets();
	delete mainTarget;
	delete immediateTarget;
	mainTarget = nullptr;
	immediateTarget = nullptr;
	activeTarget = nullptr;
}

static void test_zone_growth_consolidation_and_abandonment() {
	logFile = nullptr;
	std::srand(12345);
	mainAtlas.blank({256, 256});
	initPlaceholderSprites();

	// Verify procedural R/C/I + construction + abandoned sprite dimensions & transparent front corners
	assert(res_low_1x1_sprite.getDim() == posi(16, 32));
	assert(res_med_2x1_sprite.getDim() == posi(32, 32));
	assert(res_high_2x2_sprite.getDim() == posi(32, 48));
	assert(construction_2x2_sprite.getDim() == posi(32, 48));
	assert(abandoned_2x2_sprite.getDim() == posi(32, 48));
	assert(res_high_2x2_sprite.sampleImage(0.99f, 0.99f).a == 0);
	assert(com_high_2x2_sprite.sampleImage(0.01f, 0.99f).a == 0);

	game.init({0, 0, 24, 24});
	std::srand(12345);
	game.destroy({0, 0, 24, 24});
	for (int y = 0; y < 24; y++) {
		for (int x = 0; x < 24; x++) {
			getPartial(x, y)->setUnderground(0);
		}
	}

	// Power plant at (2, 2, 2x2) + pylon at (4, 3) + road along y=4
	game.place({2, 2, 2, 2}, &power_plant_plop);
	game.place({4, 3, 1, 1}, &power_line_plop);
	for (int x = 4; x <= 9; x++) {
		game.place({x, 4, 1, 1}, &road_plop);
	}

	// Low Residential at (5, 5, 2x1) & Low Commercial at (7, 5, 2x1) — NO water pipes yet
	selectedZoneDensity = ZoneDensity::Low;
	game.place({5, 5, 2, 1}, &res_zone_tile);
	game.place({7, 5, 2, 1}, &com_zone_tile);
	game.place({7, 3, 1, 1}, &power_line_plop); // powers (7,5)-(8,5) too
	simulation.runFullUpdate();

	// Powered grid must reach adjacent empty zoned lots!
	assert(getPartial(5, 5)->hasPower());
	assert(getPartial(7, 5)->hasPower());

	// Low Res is eligible without water; Commercial requires water
	assert(isZoneTileEligibleForGrowth({5, 5}));
	assert(!isZoneTileEligibleForGrowth({7, 5}));

	// Spawn a 1x1 Low Res building, verify construction -> completion -> stochastic profile & population
	plop *cottage = spawnZonedBuilding({5, 5, 1, 1}, ZoneType::Residential, ZoneDensity::Low, 1);
	assert(cottage != nullptr);
	assert(cottage->building.underConstruction);
	assert(getPartial(5, 5)->getZoneType() == ZoneType::Residential); // underlying zone preserved!
	float wSum = cottage->building.wealthDist[0] + cottage->building.wealthDist[1] + cottage->building.wealthDist[2];
	float sSum = cottage->building.spendingDist[0] + cottage->building.spendingDist[1] + cottage->building.spendingDist[2];
	assert(std::fabs(wSum - 1.0f) < 0.001f);
	assert(std::fabs(sSum - 1.0f) < 0.001f);
	assert(cottage->building.offGridTolerance > 0.0f && cottage->building.offGridTolerance < 1.0f);

	int completed = 0;
	for (int step = 0; step < 4; step++) {
		completed += advanceConstruction(0.35f);
	}
	assert(completed == 1);
	assert(!cottage->building.underConstruction);
	simulation.runFullUpdate();
	assert(simulation.stats.population > 0);
	assert(simulation.stats.residentialCapacity >= cottage->building.capacity);

	// High-density consolidation test: watered + powered + roaded 4x4 High Residential block
	game.destroy({0, 0, 24, 24});
	for (int y = 0; y < 24; y++) {
		for (int x = 0; x < 24; x++) {
			getPartial(x, y)->setUnderground(0);
		}
	}
	game.place({2, 2, 2, 2}, &power_plant_plop);
	game.place({4, 2, 1, 1}, &power_line_plop);
	game.place({5, 2, 1, 1}, &water_tower_plop);
	for (int y = 3; y <= 9; y++) {
		water_pipe_tile.onPlaceEvent(getComplete(5, y));
	}
	game.place({5, 5, 1, 1}, &power_line_plop);
	for (int x = 6; x <= 10; x++) {
		game.place({x, 5, 1, 1}, &road_plop);
	}
	// Connect pylon across the 1-tile road to verify 1-tile street power bridging
	game.place({6, 4, 1, 1}, &power_line_plop);
	selectedZoneDensity = ZoneDensity::High;
	game.place({6, 6, 4, 2}, &res_zone_tile);
	simulation.runFullUpdate();

	bool sawMultiTile = false;
	for (int m = 0; m < 16; m++) {
		stepZoneGrowth(true);
		advanceConstruction(1.0f);
		simulation.runFullUpdate();
		for (int x = 6; x < 10; x++) {
			for (int y = 6; y < 8; y++) {
				plop *pl = getComplete(x, y).plop_instance;
				if (pl && pl->building.isZonedBuilding() && pl->size.area() > 1) {
					sawMultiTile = true;
				}
			}
		}
		if (sawMultiTile)
			break;
	}
	assert(sawMultiTile);
	assert(simulation.stats.population > 0);

	// Cut power plant -> prolonged outage causes probabilistic abandonment, then restoring power allows recovery
	game.destroy({2, 2, 2, 2});
	simulation.runFullUpdate();
	for (int m = 0; m < 10; m++) {
		stepZoneGrowth(true);
		simulation.runFullUpdate();
	}
	assert(simulation.stats.abandonedBuildings > 0);

	// Restore power plant -> abandoned buildings probabilistically recover
	game.place({2, 2, 2, 2}, &power_plant_plop);
	simulation.runFullUpdate();
	int initialAbandoned = simulation.stats.abandonedBuildings;
	for (int m = 0; m < 10; m++) {
		stepZoneGrowth(true);
		simulation.runFullUpdate();
	}
	assert(simulation.stats.abandonedBuildings < initialAbandoned);

	selectedZoneDensity = ZoneDensity::Low;
	game.shutdown();
}

static void test_economy_modes_and_finance() {
	logFile = nullptr;
	game.init({0, 0, 20, 20});

	// Default mode must be Sandbox (non-finance) until Game Menu exists
	assert(simulation.economy.mode == EconomyMode::Sandbox);
	assert(!simulation.economy.isFinanceEnabled());
	double startCash = simulation.economy.treasury;
	assert(simulation.economy.spend(999999.0));
	assert(simulation.economy.treasury == startCash);
	assert(std::fabs(simulation.economy.taxDemandModifier(ZoneType::Residential) - 1.0f) < 0.001f);

	// Minimal mode enforces treasury spending & flat tax + upkeep
	simulation.economy.setMode(EconomyMode::Minimal);
	assert(simulation.economy.isFinanceEnabled());
	assert(simulation.economy.spend(1500.0));
	assert(std::fabs(simulation.economy.treasury - (startCash - 1500.0)) < 0.01);
	assert(!simulation.economy.spend(startCash + 100.0));

	// Verify placement cost estimates (fixed plop, bulk park, pipes, zone+auto-streets)
	assert(std::fabs(game.estimatePlacementCost({5, 5, 2, 2}, &power_plant_plop, false) - 1500.0) < 0.01);
	assert(std::fabs(game.estimatePlacementCost({5, 5, 2, 2}, &park_plop, false) - 320.0) < 0.01);
	assert(std::fabs(game.estimatePlacementCost({5, 5, 1, 1}, &grass_tile, true) - 5.0) < 0.01);
	selectedZoneDensity = ZoneDensity::Low;
	assert(game.estimatePlacementCost({5, 5, 5, 5}, &res_zone_tile, false) > 0.0);

	// FullFinance: adjustable tax rates shift RCI demand modifier
	simulation.economy.setMode(EconomyMode::FullFinance);
	simulation.economy.setTaxRate(ZoneType::Residential, 0.02f);
	float lowTaxMod = simulation.economy.taxDemandModifier(ZoneType::Residential);
	simulation.economy.setTaxRate(ZoneType::Residential, 0.16f);
	float highTaxMod = simulation.economy.taxDemandModifier(ZoneType::Residential);
	assert(lowTaxMod > 1.0f && highTaxMod < 1.0f && lowTaxMod > highTaxMod);

	// Bonds/loans & monthly debt service
	double preLoan = simulation.economy.treasury;
	assert(simulation.economy.issueBond(10000.0, 20, 0.01f));
	assert(std::fabs(simulation.economy.treasury - (preLoan + 10000.0)) < 0.01);
	assert(std::fabs(simulation.economy.totalDebt() - 10000.0) < 0.01);
	simulation.economy.stepMonthly();
	assert(simulation.economy.lastLedger.loanPayments > 0.0);
	assert(simulation.economy.totalDebt() < 10000.0);

	// Bankruptcy & bailout recovery
	simulation.economy.treasury = -6000.0;
	simulation.economy.stepMonthly();
	assert(simulation.economy.bankrupt);
	assert(simulation.economy.triggerBailout());
	assert(!simulation.economy.bankrupt);
	assert(simulation.economy.totalDebt() == 0.0);
	assert(simulation.economy.treasury >= simulation.economy.config.bailoutGrant);
	assert(simulation.economy.bailoutsUsed == 1);

	// Restore Sandbox default cleanly
	simulation.economy.reset(EconomyMode::Sandbox);
	game.shutdown();
}

static void test_civic_buildings_and_service_impact() {
	logFile = nullptr;
	mainAtlas.blank({256, 256});
	initPlaceholderSprites();

	assert(police_station_sprite.getDim() == posi(32, 32));
	assert(fire_station_sprite.getDim() == posi(32, 32));
	assert(clinic_sprite.getDim() == posi(16, 32));
	assert(school_sprite.getDim() == posi(32, 48));
	assert(park_sprite.getDim() == posi(16, 32));
	assert(school_sprite.sampleImage(0.99f, 0.99f).a == 0);
	assert(park_plop.isResizable());
	assert(!police_station_plop.isResizable());

	game.init({0, 0, 24, 24});
	game.destroy({0, 0, 24, 24});

	// Baseline service readings at (12, 12)
	simulation.runFullUpdate();
	float baseCrime = simulation.services.get(ServiceType::Crime, 12, 12);
	float baseHealth = simulation.services.get(ServiceType::Health, 12, 12);
	float baseEdu = simulation.services.get(ServiceType::Education, 12, 12);
	float baseLv = simulation.services.get(ServiceType::LandValue, 12, 12);

	// Build power + road + all 5 core civics near (12, 12)
	game.place({2, 10, 2, 2}, &power_plant_plop);
	game.place({4, 11, 1, 1}, &power_line_plop);
	game.place({8, 11, 1, 1}, &power_line_plop);
	for (int x = 8; x <= 16; x++) {
		game.place({x, 12, 1, 1}, &road_plop);
	}
	game.place({9, 11, 2, 1}, &police_station_plop);
	game.place({11, 11, 1, 1}, &clinic_plop);
	game.place({12, 10, 2, 2}, &school_plop);
	game.place({14, 11, 2, 1}, &fire_station_plop);
	game.place({12, 13, 1, 1}, &park_plop);

	simulation.economy.setMode(EconomyMode::FullFinance);
	simulation.runFullUpdate();

	assert(simulation.services.get(ServiceType::Crime, 12, 12) < baseCrime);
	assert(simulation.services.get(ServiceType::Health, 12, 12) > baseHealth);
	assert(simulation.services.get(ServiceType::Education, 12, 12) > baseEdu);
	assert(simulation.services.get(ServiceType::LandValue, 12, 12) > baseLv);

	// Cutting Health department funding to 0% removes Clinic's health boost
	float fundedHealth = simulation.services.get(ServiceType::Health, 11, 11);
	simulation.economy.setDepartmentFunding(BudgetDept::Health, 0.0f);
	simulation.runFullUpdate();
	assert(simulation.services.get(ServiceType::Health, 11, 11) < fundedHealth);

	// Monthly upkeep counts civic & utility expenses accurately
	simulation.economy.setDepartmentFunding(BudgetDept::Health, 1.0f);
	simulation.runFullUpdate();
	simulation.economy.stepMonthly();
	assert(simulation.economy.lastLedger.upkeepCivics > 0.0);
	assert(simulation.economy.lastLedger.upkeepPower > 0.0);

	simulation.economy.reset(EconomyMode::Sandbox);
	game.shutdown();
}

static void test_sim_clock_and_speeds() {
	SimClock clk;
	assert(clk.year == 1 && clk.month == 1 && clk.day == 1);
	assert(std::strcmp(clk.speedLabel(), "1x") == 0);

	// 4 steps of 0.25s at 1x -> 1 day
	ClockTickResult t1 = clk.advance(0.25f);
	assert(t1.daysAdvanced == 0);
	clk.advance(0.25f);
	clk.advance(0.25f);
	ClockTickResult t4 = clk.advance(0.25f);
	assert(t4.daysAdvanced == 1 && clk.day == 2);

	// Pause stops time completely
	clk.togglePause();
	assert(std::strcmp(clk.speedLabel(), "PAUSED") == 0);
	ClockTickResult tp = clk.advance(0.25f);
	assert(tp.daysAdvanced == 0 && clk.day == 2);

	// Speed up unpauses and steps 1x -> 2x -> 4x
	clk.speedUp();
	assert(!clk.paused && std::strcmp(clk.speedLabel(), "1x") == 0);
	clk.speedUp();
	assert(std::strcmp(clk.speedLabel(), "2x") == 0);
	clk.speedUp();
	assert(std::strcmp(clk.speedLabel(), "4x") == 0);

	// At 4x, one 0.25s frame advances 1 full day
	ClockTickResult tf = clk.advance(0.25f);
	assert(tf.daysAdvanced == 1 && clk.day == 3);

	// Skip month and year rollover
	for (int m = 0; m < 12; m++) {
		ClockTickResult sm = clk.skipMonth();
		assert(sm.monthChanged());
	}
	assert(clk.year == 2 && clk.month == 1 && clk.day == 1);
}

static void test_power_water_dependency_and_fcfs() {
	logFile = nullptr;
	game.init({0, 0, 24, 24});
	std::srand(12345);
	game.destroy({0, 0, 24, 24});
	for (int y = 0; y < 24; y++) {
		for (int x = 0; x < 24; x++) {
			getPartial(x, y)->setUnderground(0);
		}
	}

	// Power plant at (2, 2, 2x2) -> power line at (4, 2) -> water tower at (5, 2)
	game.place({2, 2, 2, 2}, &power_plant_plop);
	game.place({4, 2, 1, 1}, &power_line_plop);
	game.place({5, 2, 1, 1}, &water_tower_plop);

	// Pipe from water tower (5, 2) down to (5, 6), and power line from (5, 3) to (5, 5)
	for (int y = 3; y <= 6; y++) {
		water_pipe_tile.onPlaceEvent(getComplete(5, y));
	}
	game.place({5, 3, 1, 1}, &power_line_plop);
	game.place({5, 4, 1, 1}, &power_line_plop);

	// Adjacent buildings conduct power to each other (SimCity hybrid!)
	game.place({5, 5, 1, 1}, &building1_plop);
	game.place({6, 5, 1, 1}, &tall_building_plop);
	game.place({5, 6, 1, 1}, &road_plop);
	game.place({6, 6, 1, 1}, &road_plop);

	simulation.runFullUpdate();

	plop *wt = getComplete(5, 2).plop_instance;
	plop *b1 = getComplete(5, 5).plop_instance;
	plop *tb = getComplete(6, 5).plop_instance;
	assert(wt && b1 && tb);
	assert(wt->utility.powered);
	assert(b1->utility.powered && b1->utility.watered && b1->utility.roadConnected);
	assert(tb->utility.powered && tb->utility.watered && tb->utility.roadConnected);
	assert(!b1->utility.hasWarning());
	assert(!tb->utility.hasWarning());
	assert(getPartial(5, 5)->hasPower());
	assert(getPartial(5, 5)->hasWater());

	// Cutting the power line at (4, 2) isolates power plant -> water tower loses power -> stops pumping water!
	game.destroy({4, 2, 1, 1});
	simulation.runFullUpdate();

	assert(!wt->utility.powered);
	assert(!b1->utility.powered);
	assert(!tb->utility.powered);
	assert(b1->utility.hasWarning());
	// Drain water tower's local storage over subsequent monthly updates -> eventually dry
	for (int i = 0; i < 4; i++) {
		simulation.runFullUpdate();
	}
	assert(!b1->utility.watered);
	assert(!tb->utility.watered);

	// Test FCFS water shortage using an off-grid rural water well (500 supply, 250 storage -> 750 initial, 500 steady)
	game.destroy({0, 0, 24, 24});
	for (int y = 0; y < 24; y++) {
		for (int x = 0; x < 24; x++) {
			getPartial(x, y)->setUnderground(0);
		}
	}
	game.place({10, 10, 1, 1}, &water_well_plop);
	for (int x = 11; x <= 14; x++) {
		water_pipe_tile.onPlaceEvent(getComplete(x, 10));
	}
	// Near consumer: building4 demands 200 water; Far consumer: tall_building demands 800 water
	game.place({11, 11, 1, 1}, &building4_plop);
	game.place({14, 11, 1, 1}, &tall_building_plop);

	// Run 2 cycles so well storage is spent and steady-state 500 water is contested
	simulation.runFullUpdate();
	simulation.runFullUpdate();

	plop *nearB = getComplete(11, 11).plop_instance;
	plop *farB = getComplete(14, 11).plop_instance;
	assert(nearB && farB);
	assert(nearB->utility.watered); // Closest consumer gets water first (FCFS)
	assert(!farB->utility.watered); // Farther consumer (needs 800, only ~300 left) is starved

	game.shutdown();
}

static void test_pylon_radius_transmission() {
	logFile = nullptr;
	game.init({0, 0, 24, 24});
	std::srand(12345);
	game.destroy({0, 0, 24, 24});

	// Power plant at (2, 2, 2x2) + adjacent Pylon A at (4, 2)
	game.place({2, 2, 2, 2}, &power_plant_plop);
	game.place({4, 2, 1, 1}, &power_line_plop);

	// Pylon B at (8, 2): distance 4 <= 5 across empty grass -> should receive power
	game.place({8, 2, 1, 1}, &power_line_plop);
	game.place({9, 2, 1, 1}, &building4_plop);

	// Pylon C at (15, 2): distance 7 > 5 from Pylon B -> out of range
	game.place({15, 2, 1, 1}, &power_line_plop);
	game.place({16, 2, 1, 1}, &building4_plop);

	simulation.runFullUpdate();

	plop *nearBuilding = getComplete(9, 2).plop_instance;
	plop *farBuilding = getComplete(16, 2).plop_instance;
	assert(nearBuilding && farBuilding);
	assert(nearBuilding->utility.powered);
	assert(!farBuilding->utility.powered);
	assert(simulation.powerLinks.size() == 1);
	assert(simulation.powerLinks[0].powered);

	// Add relay Pylon D at (12, 2) (dist 4 from B, dist 3 from C) -> chains power to farBuilding
	game.place({12, 2, 1, 1}, &power_line_plop);
	simulation.runFullUpdate();

	assert(farBuilding->utility.powered);
	assert(simulation.powerLinks.size() == 3);

	game.shutdown();
}

static void test_road_connectivity_and_service_fields() {
	logFile = nullptr;
	game.init({0, 0, 20, 20});
	game.destroy({0, 0, 20, 20});

	// Isolated building has no road access
	game.place({10, 10, 1, 1}, &building4_plop);
	simulation.runFullUpdate();
	plop *b = getComplete(10, 10).plop_instance;
	assert(b && !b->utility.roadConnected);
	assert(b->utility.hasWarning());

	// Place road within 2 tiles -> building gains road connectivity
	game.place({10, 12, 1, 1}, &road_plop);
	simulation.runFullUpdate();
	assert(b->utility.roadConnected);

	// Service fields: power plant raises local pollution & lowers land value; pool raises land value
	float basePol = simulation.services.get(ServiceType::Pollution, 4, 4);
	float baseLv = simulation.services.get(ServiceType::LandValue, 15, 15);
	game.place({3, 3, 2, 2}, &power_plant_plop);
	game.place({15, 15, 1, 1}, &pool_plop);
	simulation.runFullUpdate();

	assert(simulation.services.get(ServiceType::Pollution, 4, 4) > basePol);
	assert(simulation.services.get(ServiceType::LandValue, 15, 15) > baseLv);

	game.shutdown();
}

static void test_camera_projection_and_culling() {
	Camera cam;
	cam.setViewport({0, 0, 120, 40});
	cam.cellAspect = 2.0f;
	cam.setZoom(8.0f);
	cam.centerOn(posf{25.0f, 30.0f});

	for (float z : {1.0f, 4.0f, 10.0f, 24.0f}) {
		cam.setZoom(z);
		posf center = cam.worldToScreen(cam.target);
		assert(std::fabs(center.x - 60.0f) < 0.001f);
		assert(std::fabs(center.y - 20.0f) < 0.001f);
	}

	for (float aspect : {2.0f, 1.0f}) {
		cam.cellAspect = aspect;
		cam.setZoom(6.0f);
		posf sample{17.25f, 42.75f};
		posf scr = cam.worldToScreen(sample);
		posf back = cam.screenToWorld(scr);
		assert(std::fabs(back.x - sample.x) < 0.001f);
		assert(std::fabs(back.y - sample.y) < 0.001f);
	}

	cam.cellAspect = 2.0f;
	cam.setZoom(100.0f);
	assert(cam.zoom == cam.maxZoom);
	assert(!cam.zoomBy(1.0f));
	cam.setZoom(-5.0f);
	assert(cam.zoom == cam.minZoom);
	assert(!cam.zoomBy(-1.0f));

	cam.setZoom(8.0f);
	cam.centerOn(posf{50.0f, 50.0f});
	posf before = cam.worldToScreen(posf{50.0f, 50.0f});
	cam.panScreenSteps(1, 0);
	posf afterRight = cam.worldToScreen(posf{50.0f, 50.0f});
	assert(afterRight.x < before.x);
	assert(std::fabs(afterRight.y - before.y) < 0.001f);

	cam.centerOn(posf{-50.0f, 200.0f});
	cam.clampToMap({0, 0, 100, 100});
	assert(cam.target.x == 0.0f && cam.target.y == 100.0f);

	cam.setZoom(10.0f);
	cam.centerOn(sizei{50, 50, 1, 1});
	sizei visible = cam.visibleTileBounds({0, 0, 100, 100}, 3);
	assert(visible.contains(posi{50, 50}));
	assert(visible.area() < 100 * 100);
	assert(visible.area() > 0);
}

static void test_display_overlays_and_warnings_smoke() {
	logFile = nullptr;
	gfx::initColorMapper();
	mainAtlas.blank({256, 256});
	initPlaceholderSprites();

	immediateTarget = new adv_target();
	mainTarget = new buffer_target(immediateTarget->getSize());
	activeTarget = mainTarget;

	game.init({0, 0, 20, 20});
	uiState.init();
	// Place one unserviced building to exercise warning icon rendering
	game.place({15, 15, 1, 1}, &tall_building_plop);
	simulation.runFullUpdate();

	placementMode = true;
	statsMode = true;
	infoMode = true;

	for (uint8_t v = 0; v < static_cast<uint8_t>(OverlayView::Count); v++) {
		overlayView = static_cast<OverlayView>(v);
		graphicsUpdate = true;
		display();
	}

	adv::width = 100;
	adv::height = 50;
	display();
	assert(mainTarget->getSize() == sizei(0, 0, 100, 50));

	// Exercise rendering every interactive panel cleanly
	uiState.openPanel(UiPanel::Query);
	display();
	uiState.openPanel(UiPanel::Budget);
	display();
	uiState.openPanel(UiPanel::Help);
	display();
	uiState.openPanel(UiPanel::GameMenu);
	display();
	uiState.closePanel();

	game.shutdown();
	clear_retained_targets();
	delete mainTarget;
	delete immediateTarget;
	mainTarget = nullptr;
	immediateTarget = nullptr;
	activeTarget = nullptr;
}

static void test_ui_toolbar_categories_and_tools() {
	logFile = nullptr;
	game.init({0, 0, 24, 24});
	overlayView = OverlayView::Normal;
	placementMode = false;
	uiState.init();

	// All 7 categories have at least 1 tool
	for (size_t i = 0; i < kToolCategoryCount; i++) {
		assert(uiState.toolCount(static_cast<ToolCategory>(i)) >= 1);
	}

	// Selecting Zones enters placement mode on Residential; pressing again cycles to Commercial -> Industrial
	uiState.selectCategory(ToolCategory::Zones, true);
	assert(placementMode);
	assert(uiState.activeCategory == ToolCategory::Zones);
	assert(tileSelector.selected.parent != nullptr);
	assert(tileSelector.selected.parent->getZoneType() == ZoneType::Residential);

	uiState.selectCategory(ToolCategory::Zones, true);
	assert(tileSelector.selected.parent->getZoneType() == ZoneType::Commercial);
	uiState.cycleToolInCategory(1);
	assert(tileSelector.selected.parent->getZoneType() == ZoneType::Industrial);

	// Selecting Water -> Pipe auto-switches to Water overlay and sets WaterPipe selector mode
	uiState.selectCategory(ToolCategory::Water, false);
	assert(uiState.activeCategory == ToolCategory::Water);
	assert(tileSelector.toolMode == SelectorToolMode::WaterPipe);
	assert(tileSelector.isEffectivePipeMode());
	assert(!tileSelector.canResize());
	assert(overlayView == OverlayView::Water);

	// Switching to Water Well inside Water category allows placing a water utility directly
	uiState.selectTool(ToolCategory::Water, 1);
	assert(tileSelector.toolMode == SelectorToolMode::Placeable);
	assert(!tileSelector.isEffectivePipeMode());

	// Leaving Water category restores previous Normal overlay cleanly
	uiState.selectCategory(ToolCategory::Civics, false);
	assert(overlayView == OverlayView::Normal);
	assert(tileSelector.toolMode == SelectorToolMode::Placeable);
	assert(std::strcmp(tileSelector.selected.parent->name, "Police Station") == 0);

	// Bulldoze category enables resizable bulldoze tool mode
	uiState.selectCategory(ToolCategory::Bulldoze, false);
	assert(tileSelector.toolMode == SelectorToolMode::Bulldoze);
	assert(tileSelector.canResize());
	assert(tileSelector.resizeBy(2, 1));
	assert(tileSelector.selected.size.width == 3 && tileSelector.selected.size.height == 2);

	// Query panel switches selector to 1x1 Query mode and restores previous mode on close
	uiState.openPanel(UiPanel::Query);
	assert(uiState.activePanel == UiPanel::Query);
	assert(tileSelector.toolMode == SelectorToolMode::Query);
	assert(!tileSelector.canResize());
	assert(uiState.handlePanelKey('d')); // moves inspection cursor east
	uiState.closePanel();
	assert(uiState.activePanel == UiPanel::None);
	assert(tileSelector.toolMode == SelectorToolMode::Bulldoze);
	assert(placementMode);

	game.shutdown();
}

static void test_ui_mouse_hitboxes_and_panels() {
	logFile = nullptr;
	adv::width = 110;
	adv::height = 36;
	game.init({0, 0, 24, 24});
	overlayView = OverlayView::Normal;
	placementMode = false;
	uiState.init();

	auto renderHudAndPanels = [&]() {
		uiState.beginFrame();
		uiState.renderTopHud();
		uiState.renderBottomToolbar();
		uiState.renderActivePanel();
	};

	auto findHitbox = [&](UiAction act, int p1 = -999, int p2 = -999) -> const UiHitbox * {
		for (auto it = uiState.hitboxes.rbegin(); it != uiState.hitboxes.rend(); ++it) {
			if (it->action != act) continue;
			if (p1 != -999 && it->param1 != p1) continue;
			if (p2 != -999 && it->param2 != p2) continue;
			return &(*it);
		}
		return nullptr;
	};

	renderHudAndPanels();

	// Clicking middle of the map (not on HUD or toolbar) must return false (strictly keyboard map)
	assert(!uiState.handleMouseClick(55, 18));

	// Clicking a bottom category tab (Power) activates placement mode + Power category
	const UiHitbox *pwrTab = findHitbox(UiAction::SelectCategory, static_cast<int>(ToolCategory::Power));
	assert(pwrTab != nullptr);
	assert(uiState.handleMouseClick(pwrTab->x + 1, pwrTab->y));
	assert(placementMode);
	assert(uiState.activeCategory == ToolCategory::Power);

	// Re-render toolbar and click sub-tool "Pylon" (index 1 in Power)
	renderHudAndPanels();
	const UiHitbox *pylonBtn = findHitbox(UiAction::SelectTool, static_cast<int>(ToolCategory::Power), 1);
	assert(pylonBtn != nullptr);
	assert(uiState.handleMouseClick(pylonBtn->x + 1, pylonBtn->y));
	assert(std::strcmp(tileSelector.selected.parent->name, "Power Line") == 0);

	// Click Top HUD [Budget] button to open Budget panel
	const UiHitbox *budgetBtn = findHitbox(UiAction::TogglePanel, static_cast<int>(UiPanel::Budget));
	assert(budgetBtn != nullptr);
	assert(uiState.handleMouseClick(budgetBtn->x + 1, budgetBtn->y));
	assert(uiState.activePanel == UiPanel::Budget);

	// Switch economy mode to FullFinance via Budget panel keyboard parity & click tax/funding/bond buttons
	simulation.economy.setMode(EconomyMode::FullFinance);
	renderHudAndPanels();

	float resTaxBefore = simulation.economy.effectiveTaxRate(ZoneType::Residential);
	const UiHitbox *taxPlus = findHitbox(UiAction::AdjustTax, static_cast<int>(ZoneType::Residential), 1);
	assert(taxPlus != nullptr);
	assert(uiState.handleMouseClick(taxPlus->x, taxPlus->y));
	assert(simulation.economy.effectiveTaxRate(ZoneType::Residential) > resTaxBefore);

	float pwrFundBefore = simulation.economy.getDepartmentFunding(BudgetDept::Power);
	const UiHitbox *fundMinus = findHitbox(UiAction::AdjustFunding, static_cast<int>(BudgetDept::Power), -1);
	assert(fundMinus != nullptr);
	assert(uiState.handleMouseClick(fundMinus->x, fundMinus->y));
	assert(simulation.economy.getDepartmentFunding(BudgetDept::Power) < pwrFundBefore);

	double debtBefore = simulation.economy.totalDebt();
	const UiHitbox *bondBtn = findHitbox(UiAction::IssueBond);
	assert(bondBtn != nullptr);
	assert(uiState.handleMouseClick(bondBtn->x + 1, bondBtn->y));
	assert(simulation.economy.totalDebt() > debtBefore);

	const UiHitbox *repayBtn = findHitbox(UiAction::RepayBond);
	assert(repayBtn != nullptr);
	assert(uiState.handleMouseClick(repayBtn->x + 1, repayBtn->y));
	assert(simulation.economy.totalDebt() == 0.0);

	// Close Budget via [X] button
	const UiHitbox *closeBtn = findHitbox(UiAction::ClosePanel);
	assert(closeBtn != nullptr);
	assert(uiState.handleMouseClick(closeBtn->x, closeBtn->y));
	assert(uiState.activePanel == UiPanel::None);

	// Game Menu auto-pauses running clock and restores it on Resume
	simulation.clock.paused = false;
	uiState.openPanel(UiPanel::GameMenu);
	assert(simulation.clock.paused);
	assert(uiState.handlePanelKey(VK_ESCAPE));
	assert(uiState.activePanel == UiPanel::None);
	assert(!simulation.clock.paused);

	// Keyboard parity in Game Menu: navigate to Economy Mode row and cycle mode
	EconomyMode beforeMode = simulation.economy.mode;
	uiState.openPanel(UiPanel::GameMenu);
	assert(uiState.handlePanelKey(VK_DOWN)); // move to Economy Mode row
	assert(uiState.handlePanelKey('\n'));    // cycle mode
	assert(simulation.economy.mode != beforeMode);
	uiState.closePanel();

	// Help panel opens & closes cleanly
	uiState.togglePanel(UiPanel::Help);
	assert(uiState.activePanel == UiPanel::Help);
	assert(uiState.handlePanelKey('h'));
	assert(uiState.activePanel == UiPanel::None);

	game.shutdown();
}

static void test_save_load_roundtrip_and_compat() {
	logFile = nullptr;
	adv::width = 100;
	adv::height = 36;
	game.initEmpty({0, 0, 24, 24});
	uiState.init();

	// Diverse terrain
	game.place({0, 0, 3, 2}, &sand_tile);
	game.place({0, 2, 2, 2}, &water_tile);

	// Utilities, roads, streets, and all 5 civic buildings
	game.place({4, 4, 2, 2}, &power_plant_plop);
	game.place({6, 4, 1, 1}, &power_line_plop);
	game.place({7, 4, 1, 1}, &water_pump_large_plop);
	game.place({4, 7, 1, 1}, &police_station_plop);
	game.place({6, 7, 1, 1}, &fire_station_plop);
	game.place({8, 7, 1, 1}, &clinic_plop);
	game.place({10, 7, 2, 2}, &school_plop);
	game.place({12, 7, 2, 1}, &park_plop);
	game.place({4, 6, 8, 1}, &road_plop); // fixed-size, places 1x1 at (4,6)
	for (int rx = 4; rx <= 14; rx++) {
		game.place({rx, 6, 1, 1}, &street_plop);
	}

	// Underground water pipes
	for (int px = 4; px <= 12; px++) {
		getPartial(px, 5)->setUnderground(UNDERGROUND_WATER_PIPE);
	}

	// Zones at Low / Med / High density
	selectedZoneDensity = ZoneDensity::Low;
	game.place({14, 10, 2, 2}, &res_zone_tile);
	selectedZoneDensity = ZoneDensity::Medium;
	game.place({16, 10, 2, 2}, &com_zone_tile);
	selectedZoneDensity = ZoneDensity::High;
	game.place({18, 10, 2, 2}, &ind_zone_tile);

	// Zoned buildings: 1 active, 1 under construction, 1 abandoned with custom stochastic fields
	plop *activeB = spawnZonedBuilding({14, 10, 1, 1}, ZoneType::Residential, ZoneDensity::Low, 1);
	assert(activeB != nullptr);
	activeB->building.underConstruction = false;
	activeB->building.constructionProgress = 1.0f;
	activeB->building.occupants = std::min(7, activeB->building.capacity);
	activeB->building.offGridTolerance = 0.62f;
	activeB->building.wealthDist = {0.20f, 0.50f, 0.30f};
	activeB->building.spendingDist = {0.10f, 0.70f, 0.20f};

	plop *constB = spawnZonedBuilding({16, 10, 2, 1}, ZoneType::Commercial, ZoneDensity::Medium, 2);
	assert(constB != nullptr);
	constB->building.underConstruction = true;
	constB->building.constructionProgress = 0.45f;
	constB->building.cashReserves = 345.5f;

	plop *abandB = spawnZonedBuilding({18, 10, 2, 2}, ZoneType::Industrial, ZoneDensity::High, 3);
	assert(abandB != nullptr);
	abandB->building.underConstruction = false;
	abandB->building.constructionProgress = 1.0f;
	abandB->building.abandoned = true;
	abandB->building.outageMonths = 5;
	abandB->building.occupants = 0;
	abandB->utility.port(UtilityType::Power).consumption = 0.0f;
	abandB->utility.port(UtilityType::Water).consumption = 0.0f;

	// Non-default clock, camera, and economy state
	simulation.clock.year = 4;
	simulation.clock.month = 7;
	simulation.clock.day = 19;
	simulation.clock.totalMonths = 43;
	simulation.clock.paused = true;
	simulation.clock.speed = SimSpeed::Fast;

	mainCamera.setZoom(14.0f);
	mainCamera.centerOn(posf{12.5f, 9.25f});

	simulation.economy.setMode(EconomyMode::FullFinance);
	simulation.economy.treasury = 18420.5;
	simulation.economy.setTaxRate(ZoneType::Residential, 0.09f);
	simulation.economy.setTaxRate(ZoneType::Commercial, 0.06f);
	simulation.economy.setTaxRate(ZoneType::Industrial, 0.11f);
	simulation.economy.setDepartmentFunding(BudgetDept::Power, 1.2f);
	simulation.economy.setDepartmentFunding(BudgetDept::Fire, 0.8f);
	assert(simulation.economy.issueBond(5000.0, 20, 0.015f));

	std::ostringstream oss;
	SaveLoadResult saveRes = saveCityToStream(oss);
	assert(saveRes.ok);
	std::string savedText = oss.str();

	// Verify human-readable format markers
	assert(savedText.find("format_version=1") != std::string::npos);
	assert(savedText.find("[meta]") != std::string::npos);
	assert(savedText.find("[clock]") != std::string::npos);
	assert(savedText.find("[economy]") != std::string::npos);
	assert(savedText.find("[tiles]") != std::string::npos);
	assert(savedText.find("[plops]") != std::string::npos);

	// Reset to a completely different world and reload from stream
	game.init({0, 0, 12, 12});
	assert(tileMapWidth == 12 && tileMapHeight == 12);

	std::istringstream iss(savedText);
	SaveLoadResult loadRes = loadCityFromStream(iss);
	assert(loadRes.ok);

	// Verify map dimensions, terrain, pipes, and zones
	assert(tileMapWidth == 24 && tileMapHeight == 24);
	assert(getPartial(1, 1)->id == static_cast<uint8_t>(sand_tile.id));
	assert(getPartial(1, 2)->id == static_cast<uint8_t>(water_tile.id));
	assert(getPartial(8, 5)->hasUnderground(UNDERGROUND_WATER_PIPE));
	assert(getPartial(14, 11)->getZoneType() == ZoneType::Residential);
	assert(getPartial(14, 11)->getZoneDensity() == ZoneDensity::Low);
	assert(getPartial(16, 11)->getZoneType() == ZoneType::Commercial);
	assert(getPartial(16, 11)->getZoneDensity() == ZoneDensity::Medium);
	assert(getPartial(18, 11)->getZoneType() == ZoneType::Industrial);
	assert(getPartial(18, 11)->getZoneDensity() == ZoneDensity::High);

	// Verify non-zoned plops
	assert(getComplete(4, 4).plop_instance != nullptr);
	assert(std::strcmp(getComplete(4, 4).plop_instance->name, "Power Plant") == 0);
	assert(getComplete(7, 4).plop_instance != nullptr);
	assert(std::strcmp(getComplete(7, 4).plop_instance->name, "Large Water Pump") == 0);
	assert(getComplete(4, 7).plop_instance != nullptr);
	assert(std::strcmp(getComplete(4, 7).plop_instance->name, "Police Station") == 0);
	assert(getComplete(10, 7).plop_instance != nullptr);
	assert(std::strcmp(getComplete(10, 7).plop_instance->name, "School") == 0);
	assert(getComplete(12, 7).plop_instance != nullptr && getComplete(12, 7).plop_instance->size == sizei(12, 7, 1, 1));
	assert(std::strcmp(getComplete(12, 7).plop_instance->name, "Park") == 0);
	assert(getComplete(13, 7).plop_instance != nullptr && getComplete(13, 7).plop_instance->size == sizei(13, 7, 1, 1));
	assert(std::strcmp(getComplete(13, 7).plop_instance->name, "Park") == 0);

	// Verify zoned buildings (active / constructing / abandoned + stochastic fields)
	plop *rtActive = getComplete(14, 10).plop_instance;
	assert(rtActive != nullptr && rtActive->building.isZonedBuilding());
	assert(!rtActive->building.underConstruction && !rtActive->building.abandoned);
	assert(rtActive->building.occupants == 7);
	assert(std::fabs(rtActive->building.offGridTolerance - 0.62f) < 0.001f);
	assert(std::fabs(rtActive->building.wealthDist[1] - 0.50f) < 0.001f);

	plop *rtConst = getComplete(16, 10).plop_instance;
	assert(rtConst != nullptr && rtConst->size == sizei(16, 10, 2, 1));
	assert(rtConst->building.underConstruction);
	assert(std::fabs(rtConst->building.constructionProgress - 0.45f) < 0.001f);
	assert(std::fabs(rtConst->building.cashReserves - 345.5f) < 0.1f);

	plop *rtAband = getComplete(18, 10).plop_instance;
	assert(rtAband != nullptr && rtAband->size == sizei(18, 10, 2, 2));
	assert(rtAband->building.abandoned && rtAband->building.outageMonths == 5);
	assert(rtAband->building.occupants == 0);
	assert(rtAband->utility.port(UtilityType::Power).consumption == 0.0f);

	// Verify clock, camera, and economy
	assert(simulation.clock.year == 4 && simulation.clock.month == 7 && simulation.clock.day == 19);
	assert(simulation.clock.totalMonths == 43 && simulation.clock.paused);
	assert(simulation.clock.speed == SimSpeed::Fast);
	assert(std::fabs(mainCamera.zoom - 14.0f) < 0.001f);
	assert(std::fabs(mainCamera.target.x - 12.5f) < 0.01f);
	assert(std::fabs(mainCamera.target.y - 9.25f) < 0.01f);
	assert(simulation.economy.mode == EconomyMode::FullFinance);
	assert(std::fabs(simulation.economy.treasury - 23420.5) < 0.1);
	assert(std::fabs(simulation.economy.effectiveTaxRate(ZoneType::Residential) - 0.09f) < 0.001f);
	assert(std::fabs(simulation.economy.effectiveTaxRate(ZoneType::Commercial) - 0.06f) < 0.001f);
	assert(std::fabs(simulation.economy.effectiveTaxRate(ZoneType::Industrial) - 0.11f) < 0.001f);
	assert(std::fabs(simulation.economy.getDepartmentFunding(BudgetDept::Power) - 1.2f) < 0.001f);
	assert(std::fabs(simulation.economy.getDepartmentFunding(BudgetDept::Fire) - 0.8f) < 0.001f);
	assert(simulation.economy.loans.size() == 1);
	assert(std::fabs(simulation.economy.totalDebt() - 5000.0) < 0.1);

	// Forward-compatibility: unknown future sections & keys load cleanly
	std::string futureText = savedText + "\n[future_phase6]\ncommodity_steel=120\nfuture_key=42\n";
	std::istringstream fiss(futureText);
	assert(loadCityFromStream(fiss).ok);
	assert(tileMapWidth == 24 && tileMapHeight == 24);

	// Error safety: corrupted stream fails cleanly WITHOUT wiping current live city
	std::istringstream bad("format_version=1\n[meta]\nwidth=99\nheight=99\n[tiles]\ng*99\n");
	SaveLoadResult badRes = loadCityFromStream(bad);
	assert(!badRes.ok);
	assert(tileMapWidth == 24 && tileMapHeight == 24);
	assert(getComplete(4, 4).plop_instance != nullptr);

	// File save/list/delete round-trip in isolated /tmp directory
	std::string tmpDir = "/tmp/consolecity_test_saves";
	std::error_code ec;
	std::filesystem::remove_all(tmpDir, ec);
	std::string tmpFile = tmpDir + "/alpha.city";
	assert(saveCityToFile(tmpFile).ok);
	std::vector<std::string> listed = listCitySaves(tmpDir);
	assert(listed.size() == 1 && listed[0] == "alpha.city");
	assert(loadCityFromFile(tmpFile).ok);
	assert(deleteCitySave(tmpFile));
	assert(listCitySaves(tmpDir).empty());
	std::filesystem::remove_all(tmpDir, ec);

	// Smoke test SaveLoad panel rendering & keyboard navigation
	uiState.openPanel(UiPanel::SaveLoad);
	assert(uiState.activePanel == UiPanel::SaveLoad);
	uiState.beginFrame();
	uiState.renderActivePanel();
	assert(uiState.handlePanelKey(VK_DOWN));
	uiState.closePanel();
	assert(uiState.activePanel == UiPanel::None);

	game.shutdown();
}

int main() {
	printf("Running ConsoleCity headless unit tests...\n");
	RUN_TEST(test_geometry_bounds_and_ops);
	RUN_TEST(test_piece_strict_weak_ordering);
	RUN_TEST(test_tile_partial_bitfields);
	RUN_TEST(test_pixel_image_and_sprites);
	RUN_TEST(test_place_destroy_and_stale);
	RUN_TEST(test_bulk_resize_policy);
	RUN_TEST(test_zoning_placement_facing_and_auto_roads);
	RUN_TEST(test_zone_growth_consolidation_and_abandonment);
	RUN_TEST(test_economy_modes_and_finance);
	RUN_TEST(test_civic_buildings_and_service_impact);
	RUN_TEST(test_ui_toolbar_categories_and_tools);
	RUN_TEST(test_ui_mouse_hitboxes_and_panels);
	RUN_TEST(test_save_load_roundtrip_and_compat);
	RUN_TEST(test_sim_clock_and_speeds);
	RUN_TEST(test_power_water_dependency_and_fcfs);
	RUN_TEST(test_pylon_radius_transmission);
	RUN_TEST(test_road_connectivity_and_service_fields);
	RUN_TEST(test_camera_projection_and_culling);
	RUN_TEST(test_display_overlays_and_warnings_smoke);
	printf("All %d unit tests passed!\n", testsPassed);
	return 0;
}
