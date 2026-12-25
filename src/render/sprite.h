#pragma once

#include <algorithm>
#include <cstring>

#include "render/target.h"

struct sample_source;
struct image;
struct pixel_image;
struct atlas;
struct atlas_fragment;
struct sprite;
struct sprite_overlay;
struct random_overlay;
struct simple_connecting_sprite;

/*
From 0-1 of a sample
*/
struct sample_source {
	virtual ~sample_source() = default;
	virtual pixel sampleImage(float x, float y) {
		(void)x;
		(void)y;
		return pixel(0, 0, 0);
	}
	virtual cpix sampleComposed(float x, float y) {
		(void)x;
		(void)y;
		return empty_cpix();
	}
};

/*
Add pixel dimensions to a sample
*/
struct image : sample_source, dimension {
	posi dimensions;
	int getWidth() override { return dimensions.x; }
	int getHeight() override { return dimensions.y; }
};

/*
Load image with pixel dimensions
*/
struct pixel_image : image {
	bool stbi = false;
	ubyte *textureData;
	cpix *composedData;
	int bpp;

	pixel_image();
	~pixel_image() override;

	pixel_image(const pixel_image &) = delete;
	pixel_image &operator=(const pixel_image &) = delete;

	void free_image_data();
	void free_composed_data();

	cpix sampleComposed(float x, float y) override;
	pixel sampleImage(float x, float y) override;

	void compose();
	void load(const char *path);
	void blank(posi dim);
	void overlay(sample_source *src);
};

/*
Factory for atlas_fragments
*/
struct atlas : pixel_image {
	int spriteSize;
	explicit atlas(int spriteSize) : spriteSize(spriteSize) {}
	atlas_fragment fragment(sizei sprite_units);
};

/*
Image with pixel dimensions and reference to atlas
*/
struct atlas_fragment : image {
	atlas *sourceAtlas = nullptr;
	sizei atlasPixelArea;
	sizei atlasSpriteArea;

	posf mapToAtlas(posf p) const {
		posf r;
		r.x = atlasPixelArea.x + p.x * atlasPixelArea.width;
		r.y = atlasPixelArea.y + p.y * atlasPixelArea.height;
		int aw = sourceAtlas ? sourceAtlas->getWidth() : 1;
		int ah = sourceAtlas ? sourceAtlas->getHeight() : 1;
		if (aw <= 0) aw = 1;
		if (ah <= 0) ah = 1;
		r.x /= aw;
		r.y /= ah;
		return r;
	}

	pixel sampleImage(float x, float y) override {
		if (!sourceAtlas)
			return pixel(0, 0, 0, 0);
		posf atl = mapToAtlas(posf(x, y));
		return sourceAtlas->sampleImage(atl.x, atl.y);
	}

	cpix sampleComposed(float x, float y) override {
		if (!sourceAtlas)
			return empty_cpix();
		posf atl = mapToAtlas(posf(x, y));
		return sourceAtlas->sampleComposed(atl.x, atl.y);
	}
};

atlas &getMainAtlas();
extern atlas &mainAtlas;
extern draw_target *mainTarget;
extern draw_target *immediateTarget;
extern draw_target *activeTarget;

struct sprite : atlas_fragment {
	sprite() = default;
	sprite(int x, int y);
	sprite(int x, int y, int w, int h);

	virtual void setAtlas(sizei area);

	/*
	Send start screen coordinates, screen width and height per sprite unit
	*/
	virtual void draw(sizei screen, sizei atlasXYWH, draw_target *target, bool hflip = false, bool vflip = false);

	void draw(sizei area, draw_target *target, bool hflip = false, bool vflip = false) {
		draw(area, atlasSpriteArea, target, hflip, vflip);
	}
};

struct sprite_overlay : sprite {
	explicit sprite_overlay(sprite *base) : sprite(*base) {}

	pixel_image canvas;

	cpix sampleComposed(float x, float y) override {
		return canvas.sampleComposed(x, y);
	}

	pixel sampleImage(float x, float y) override {
		return canvas.sampleImage(x, y);
	}

	void set(sprite *sp) {
		canvas.blank(getDim());
		add(sp);
	}

	void add(sprite *sp) {
		canvas.overlay(sp);
	}
};

struct procedural_sprite : sprite {
	procedural_sprite() : procedural_sprite(1, 1) {}
	procedural_sprite(int unitW, int unitH) {
		atlasSpriteArea = {0, 0, unitW, unitH};
		atlasPixelArea = {0, 0, unitW * 16, unitH * 16};
		dimensions = {unitW * 16, unitH * 16};
	}

	pixel_image canvas;

	cpix sampleComposed(float x, float y) override {
		return canvas.sampleComposed(x, y);
	}

	pixel sampleImage(float x, float y) override {
		return canvas.sampleImage(x, y);
	}

	void initDiamond(pixel fill, pixel border);
	void initPowerPlantPlaceholder();
	void initIsoBuilding(int footW, int footH, int wallPx,
	                     pixel padColor, pixel wallLeft, pixel wallRight,
	                     pixel roofColor, pixel roofTrim, pixel windowColor,
	                     bool scaffold = false, bool stacks = false);
	void initMaskedFromAtlas(sprite &maskSrc, pixel color);
	void initZoneBgFromAtlas(sprite &maskSrc, pixel fill, pixel accent, int densityLevel);
};

struct ZoneSpriteSet {
	procedural_sprite bg;
	procedural_sprite edge;
	procedural_sprite arrow;
	color_t labelColor = FWHITE | BBLACK;
};

void initPlaceholderSprites();
void initZoneSprites();

struct random_overlay : sprite_overlay {
	random_overlay(sprite *base, sprite *overlay) : sprite_overlay(base) {
		(void)overlay;
		set(base);
	}
};

struct simple_connecting_sprite : sprite {
	simple_connecting_sprite(sprite *base, sprite *over)
		: sprite(), base(base), over(over) {}

	// default sprite is tr
	void draw_connections(sizei area, draw_target *target,
	                      bool tl, bool tr, bool bl, bool br);

	void draw_connections(sizei area, draw_target *target, bool *con) {
		draw_connections(area, target, con[0], con[1], con[2], con[3]);
	}

	sprite *base;
	sprite *over;
};

extern sprite selector_sprite;

extern sprite road_sprite;
extern sprite road_con_sprite;
extern sprite street_sprite;
extern sprite street_con_sprite;

extern sprite pool_sprite;
extern sprite pool_con_sprite;
extern sprite dry_pool_sprite;
extern sprite dry_pool_con_sprite;

extern sprite sand_sprite;
extern sprite grass_sprite;
extern sprite_overlay grass_sprite_random;
extern sprite dry_dirt_sprite;
extern sprite wet_dirt_sprite;
extern sprite dry_plop_sprite;
extern sprite wet_plop_sprite;

extern sprite water_tower_sprite;
extern sprite water_well_sprite;
extern sprite large_water_pump_sprite;
extern sprite water_pipe_sprite;
extern sprite water_pipe_con_sprite;

extern sprite zone_edge_mask_sprite;
extern sprite zone_dir_mask_sprite;
extern sprite zone_bg_mask_sprite;
extern ZoneSpriteSet zoneSprites[3][3]; // [Residential/Commercial/Industrial][Low/Medium/High]

extern sprite no_water_sprite;
extern sprite no_power_sprite;
extern sprite no_road_sprite;

extern sprite power_line_sprite;
extern procedural_sprite power_plant_sprite;
extern procedural_sprite powered_tile_sprite;
extern procedural_sprite unpowered_tile_sprite;
extern procedural_sprite service_good_sprite;
extern procedural_sprite service_mid_sprite;
extern procedural_sprite service_bad_sprite;

// Zoned building procedural placeholders (swappable 1-for-1 with future textures.png art)
extern procedural_sprite construction_1x1_sprite;
extern procedural_sprite construction_2x1_sprite;
extern procedural_sprite construction_2x2_sprite;
extern procedural_sprite abandoned_1x1_sprite;
extern procedural_sprite abandoned_2x1_sprite;
extern procedural_sprite abandoned_2x2_sprite;
extern procedural_sprite res_low_1x1_sprite;
extern procedural_sprite res_med_1x1_sprite;
extern procedural_sprite res_med_2x1_sprite;
extern procedural_sprite res_high_2x2_sprite;
extern procedural_sprite com_low_1x1_sprite;
extern procedural_sprite com_med_2x1_sprite;
extern procedural_sprite com_high_2x2_sprite;
extern procedural_sprite ind_low_1x1_sprite;
extern procedural_sprite ind_med_2x1_sprite;
extern procedural_sprite ind_high_2x2_sprite;

// Core civic service building placeholders (swappable 1-for-1 with future textures.png art)
extern procedural_sprite police_station_sprite;
extern procedural_sprite fire_station_sprite;
extern procedural_sprite clinic_sprite;
extern procedural_sprite school_sprite;
extern procedural_sprite park_sprite;

extern sprite tall_building_sprite;
extern sprite building1_sprite;
extern sprite building2_sprite;
extern sprite building3_sprite;
extern sprite building4_sprite;

extern simple_connecting_sprite road_con_tex_sprite;
extern simple_connecting_sprite street_con_tex_sprite;
extern simple_connecting_sprite pool_con_tex_sprite;
extern simple_connecting_sprite water_pipe_con_tex_sprite;
