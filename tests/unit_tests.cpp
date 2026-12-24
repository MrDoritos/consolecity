#include <cassert>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

#include "math/geometry.h"
#include "platform/graphics_backend.h"
#include "render/camera.h"
#include "render/sprite.h"
#include "render/target.h"
#include "ui/display.h"
#include "world/entities.h"
#include "world/game.h"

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
	// Edge tiles must be in-bounds (fixes half-open end() bug)
	assert(map.contains(sizei(0, 0, 1, 1)));
	assert(map.contains(sizei(99, 99, 1, 1)));
	assert(map.contains(sizei(98, 98, 2, 2)));
	assert(!map.contains(sizei(99, 99, 2, 2)));
	assert(!map.contains(sizei(-1, 0, 1, 1)));
	assert(!map.contains(sizei(100, 0, 1, 1)));
	assert(!map.contains(sizei(0, 0, 0, 1)));

	// Full AABB overlap tests (including crossing and containment)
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

	// Verify irreflexivity and asymmetry across all pairs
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

	// Verify tileComplete strict weak ordering too
	tileComplete tc1(&grass_tile, nullptr, sizei(0, 2, 1, 1));
	tileComplete tc2(&grass_tile, nullptr, sizei(1, 1, 1, 1));
	assert(tc1 < tc2);
	assert(!(tc2 < tc1));
}

static void test_tile_partial_bitfields() {
	tilePartial tp;
	assert(!tp.isPlop());
	assert(tp.getPlopId() == 0);

	// Plop ID must NOT clobber buildingId or animationProgress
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

	// Underground flags toggle and clear cleanly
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

	// Out-of-range sampling must clamp safely (no UB/OOB)
	pixel pNeg = img.sampleImage(-1.0f, -1.0f);
	pixel pOver = img.sampleImage(2.0f, 2.0f);
	assert(pNeg.r == 255 && pOver.r == 255);

	// Blank switches ownership away from stbi cleanly
	img.blank({8, 8});
	assert(img.stbi == false);
	assert(img.sampleImage(0.5f, 0.5f).a == 0);

	// Transparent pixels in overlay must not overwrite opaque destination pixels
	pixel_image dst;
	dst.blank({4, 4});
	// Fill dst with opaque red
	for (int i = 0; i < 4 * 4; i++) {
		dst.textureData[i * 4 + 0] = 200;
		dst.textureData[i * 4 + 3] = 255;
	}
	pixel_image transparentSrc;
	transparentSrc.blank({4, 4}); // all alpha == 0
	dst.overlay(&transparentSrc);
	assert(dst.sampleImage(0.5f, 0.5f).r == 200);
	assert(dst.sampleImage(0.5f, 0.5f).a == 255);

	// sprite::setAtlas updates atlasPixelArea and dimensions
	mainAtlas.blank({256, 256});
	sprite sp(0, 0, 1, 1);
	assert(sp.atlasPixelArea == sizei(0, 0, 16, 16));
	sp.setAtlas({2, 3, 2, 3});
	assert(sp.atlasPixelArea == sizei(32, 48, 32, 48));
	assert(sp.getDim() == posi(32, 48));

	// retained_target flags initialize properly and prune cleanly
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

	// Place a 2x2 building at (10, 10)
	game.place({10, 10, 2, 2}, &building3_plop);
	assert(registry.instances.size() == baselineInstances + 1);

	tileComplete origin = getComplete(10, 10);
	assert(origin.plop_instance != nullptr);
	assert(origin.partial->isPlop());
	int plopId = origin.plop_instance->id;
	assert(plopId != building3_plop.id); // Must be cloned instance, NOT prototype
	assert(registry.getInstance(plopId) == origin.plop_instance);

	// All 4 tiles share the exact same plop instance and stale() is false
	for (int x = 10; x < 12; x++) {
		for (int y = 10; y < 12; y++) {
			tileComplete tc = getComplete(x, y);
			assert(tc.plop_instance == origin.plop_instance);
			assert(tc.partial->getPlopId() == plopId);
			assert(!tc.plop_instance->stale(tc));
			assert(!tc.parent->stale(tc));
		}
	}

	// Destroying a single tile of the 2x2 building must clear ALL 4 tiles and free the instance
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

	// Verify destroying a multi-tile area covering an entire 2x2 building doesn't double-free
	game.place({12, 12, 2, 2}, &building3_plop);
	game.destroy({12, 12, 2, 2});
	assert(registry.instances.size() == baselineInstances);

	// Edge placement at (19, 19) works now that contains() is fixed
	game.place({19, 19, 1, 1}, &water_well_plop);
	tileComplete edge = getComplete(19, 19);
	assert(edge.plop_instance != nullptr);
	assert(edge.partial->hasUnderground(UNDERGROUND_WATER_PIPE));

	game.shutdown();
}

static void test_water_pipes_and_network_balancing() {
	logFile = nullptr;
	game.init({0, 0, 20, 20});

	// Clear default buildings so we have a clean test grid
	game.destroy({0, 0, 20, 20});

	// Place one water tower (supply=1200) at (2, 2) and connect pipes to (7, 2)
	game.place({2, 2, 1, 1}, &water_tower_plop);
	for (int x = 3; x <= 7; x++) {
		water_pipe_tile.onPlaceEvent(getComplete(x, 2));
		assert(getPartial(x, 2)->hasUnderground(UNDERGROUND_WATER_PIPE));
	}

	// Place two water-consuming buildings near pipe end (tall_building demands 800, building1 demands 400)
	game.place({8, 2, 1, 1}, &tall_building_plop);
	game.place({8, 3, 1, 1}, &building1_plop);

	network_summary sm = balanceNetworks(WATER, isWaterNetwork);
	assert(sm.networks == 1);
	assert(std::fabs(sm.supply - 1200.0f) < 0.01f);
	assert(std::fabs(sm.demand - 1200.0f) < 0.01f);
	assert(std::fabs(sm.used - 1200.0f) < 0.01f);
	assert(getPartial(7, 2)->hasWater());
	assert(getPartial(8, 2)->hasWater());

	// Destroy pipe at (4, 2) — consumers at x=8 are now >5 tiles from (3, 2) and should disconnect
	water_pipe_tile.onDestroyEvent(getComplete(4, 2));
	assert(!getPartial(4, 2)->hasUnderground(UNDERGROUND_WATER_PIPE));

	network_summary sm2 = balanceNetworks(WATER, isWaterNetwork);
	assert(sm2.networks == 1);
	assert(std::fabs(sm2.supply - 1200.0f) < 0.01f);
	assert(std::fabs(sm2.demand - 0.0f) < 0.01f);
	assert(!getPartial(9, 2)->hasWater());

	game.shutdown();
}

static void test_camera_projection_and_culling() {
	Camera cam;
	cam.setViewport({0, 0, 120, 40});
	cam.cellAspect = 2.0f;
	cam.setZoom(8.0f);
	cam.centerOn(posf{25.0f, 30.0f});

	// Target must map directly to viewport center at every zoom level
	for (float z : {1.0f, 4.0f, 10.0f, 24.0f}) {
		cam.setZoom(z);
		posf center = cam.worldToScreen(cam.target);
		assert(std::fabs(center.x - 60.0f) < 0.001f);
		assert(std::fabs(center.y - 20.0f) < 0.001f);
	}

	// Exact round-trip world <-> screen for both TTY (2.0) and pixel/GPU (1.0) aspects
	for (float aspect : {2.0f, 1.0f}) {
		cam.cellAspect = aspect;
		cam.setZoom(6.0f);
		posf sample{17.25f, 42.75f};
		posf scr = cam.worldToScreen(sample);
		posf back = cam.screenToWorld(scr);
		assert(std::fabs(back.x - sample.x) < 0.001f);
		assert(std::fabs(back.y - sample.y) < 0.001f);
	}

	// Zoom clamping
	cam.cellAspect = 2.0f;
	cam.setZoom(100.0f);
	assert(cam.zoom == cam.maxZoom);
	assert(!cam.zoomBy(1.0f));
	cam.setZoom(-5.0f);
	assert(cam.zoom == cam.minZoom);
	assert(!cam.zoomBy(-1.0f));

	// Screen-space panning moves projected target in the expected screen direction
	cam.setZoom(8.0f);
	cam.centerOn(posf{50.0f, 50.0f});
	posf before = cam.worldToScreen(posf{50.0f, 50.0f});
	cam.panScreenSteps(1, 0); // pan right -> world (50,50) moves left on screen
	posf afterRight = cam.worldToScreen(posf{50.0f, 50.0f});
	assert(afterRight.x < before.x);
	assert(std::fabs(afterRight.y - before.y) < 0.001f);

	// Map clamping
	cam.centerOn(posf{-50.0f, 200.0f});
	cam.clampToMap({0, 0, 100, 100});
	assert(cam.target.x == 0.0f && cam.target.y == 100.0f);

	// Visible tile bounds cull tightly when zoomed in, while keeping center tile in bounds
	cam.setZoom(10.0f);
	cam.centerOn(sizei{50, 50, 1, 1});
	sizei visible = cam.visibleTileBounds({0, 0, 100, 100}, 3);
	assert(visible.contains(posi{50, 50}));
	assert(visible.area() < 100 * 100);
	assert(visible.area() > 0);
}

static void test_display_and_targets_smoke() {
	logFile = nullptr;
	gfx::initColorMapper();
	mainAtlas.blank({256, 256});

	immediateTarget = new adv_target();
	mainTarget = new buffer_target(immediateTarget->getSize());
	activeTarget = mainTarget;

	game.init({0, 0, 20, 20});
	placementMode = true;
	statsMode = true;
	infoMode = true;

	display();
	// Simulate terminal resize
	adv::width = 100;
	adv::height = 50;
	display();
	assert(mainTarget->getSize() == sizei(0, 0, 100, 50));

	game.shutdown();
	clear_retained_targets();
	delete mainTarget;
	delete immediateTarget;
	mainTarget = nullptr;
	immediateTarget = nullptr;
	activeTarget = nullptr;
}

int main() {
	printf("Running ConsoleCity headless unit tests...\n");
	RUN_TEST(test_geometry_bounds_and_ops);
	RUN_TEST(test_piece_strict_weak_ordering);
	RUN_TEST(test_tile_partial_bitfields);
	RUN_TEST(test_pixel_image_and_sprites);
	RUN_TEST(test_place_destroy_and_stale);
	RUN_TEST(test_water_pipes_and_network_balancing);
	RUN_TEST(test_camera_projection_and_culling);
	RUN_TEST(test_display_and_targets_smoke);
	printf("All %d unit tests passed!\n", testsPassed);
	return 0;
}
