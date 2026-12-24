#include "render/sprite.h"

namespace {

int clampIndex(float coord, int limit) {
	if (limit <= 0)
		return 0;
	int idx = static_cast<int>(coord * limit);
	if (idx < 0)
		return 0;
	if (idx >= limit)
		return limit - 1;
	return idx;
}

} // namespace

pixel_image::pixel_image()
	: stbi(false), textureData(nullptr), composedData(nullptr), bpp(0) {}

pixel_image::~pixel_image() {
	free_image_data();
	free_composed_data();
}

void pixel_image::free_image_data() {
	if (textureData != nullptr) {
		if (stbi)
			gfx::freeImageFile(textureData);
		else
			delete[] textureData;
		textureData = nullptr;
		stbi = false;
	}
}

void pixel_image::free_composed_data() {
	if (composedData != nullptr) {
		delete[] composedData;
		composedData = nullptr;
	}
}

cpix pixel_image::sampleComposed(float x, float y) {
	posi dim = getDim();
	if (!composedData || dim.x <= 0 || dim.y <= 0)
		return empty_cpix();

	int imX = clampIndex(x, dim.x);
	int imY = clampIndex(y, dim.y);

	return composedData[imY * dim.x + imX];
}

pixel pixel_image::sampleImage(float x, float y) {
	posi dim = getDim();
	if (!textureData || bpp < 3 || dim.x <= 0 || dim.y <= 0)
		return pixel(0, 0, 0, 0);

	int imX = clampIndex(x, dim.x);
	int imY = clampIndex(y, dim.y);

	int offset = imY * (dim.x * bpp) + (imX * bpp);

	pixel pix;
	pix.r = textureData[offset + 0];
	pix.g = textureData[offset + 1];
	pix.b = textureData[offset + 2];

	if (bpp == 4)
		pix.a = textureData[offset + 3];

	return pix;
}

void pixel_image::compose() {
	posi dim = getDim();
	int count = dim.x * dim.y;

	free_composed_data();

	if (!textureData || count <= 0 || bpp < 3)
		return;

	composedData = new cpix[count];

	for (int i = 0; i < count; i++) {
		int offset = i * bpp;
		pixel pix;
		pix.r = textureData[offset + 0];
		pix.g = textureData[offset + 1];
		pix.b = textureData[offset + 2];
		if (bpp == 4)
			pix.a = textureData[offset + 3];
		cpix *target = &composedData[i];
		gfx::ditherColor(pix.r, pix.g, pix.b, &target->ch, &target->co);
		target->a = pix.a;
	}
}

void pixel_image::load(const char *path) {
	int x = 0, y = 0, n = 0;

	free_image_data();

	textureData = gfx::loadImageFile(path, &x, &y, &n);
	if (!textureData)
		adv::error("Error loading image");

	stbi = true;
	dimensions.x = x;
	dimensions.y = y;
	bpp = n;

	compose();
}

void pixel_image::blank(posi dim) {
	free_image_data();

	if (dim.x <= 0 || dim.y <= 0) {
		dimensions = {0, 0};
		bpp = 4;
		free_composed_data();
		return;
	}

	textureData = new ubyte[dim.x * dim.y * 4];
	std::memset(textureData, 0, static_cast<size_t>(dim.x * dim.y * 4));
	stbi = false;

	dimensions = dim;
	bpp = 4;

	compose();
}

void pixel_image::overlay(sample_source *src) {
	if (!textureData || !src)
		return;

	posi dim = getDim();
	if (dim.x <= 0 || dim.y <= 0)
		return;

	for (int x = 0; x < dim.x; x++) {
		for (int y = 0; y < dim.y; y++) {
			float xf = static_cast<float>(x) / dim.x;
			float yf = static_cast<float>(y) / dim.y;

			pixel pix = src->sampleImage(xf, yf);
			if (pix.a == 0)
				continue;

			int offset = (y * dim.x + x) * bpp;

			textureData[offset + 0] = pix.r;
			textureData[offset + 1] = pix.g;
			textureData[offset + 2] = pix.b;
			if (bpp == 4)
				textureData[offset + 3] = pix.a;
		}
	}

	compose();
}

atlas_fragment atlas::fragment(sizei sprite_units) {
	atlas_fragment frag;
	sizei pixel_units;
	frag.sourceAtlas = this;

	pixel_units.x = sprite_units.x * spriteSize;
	pixel_units.y = sprite_units.y * spriteSize;
	pixel_units.width = sprite_units.width * spriteSize;
	pixel_units.height = sprite_units.height * spriteSize;

	frag.dimensions = pixel_units.length();
	frag.atlasPixelArea = pixel_units;
	frag.atlasSpriteArea = sprite_units;

	return frag;
}

atlas &getMainAtlas() {
	static atlas instance(16);
	return instance;
}

atlas &mainAtlas = getMainAtlas();
draw_target *mainTarget = nullptr;
draw_target *immediateTarget = nullptr;
draw_target *activeTarget = nullptr;

sprite::sprite(int x, int y)
	: sprite(x, y, 1, 1) {}

sprite::sprite(int x, int y, int w, int h)
	: atlas_fragment(getMainAtlas().fragment(sizei(x, y, w, h))) {
	setAtlas(sizei(x, y, w, h));
}

void sprite::setAtlas(sizei area) {
	atlasSpriteArea = area;
	if (sourceAtlas) {
		int ss = sourceAtlas->spriteSize;
		atlasPixelArea = {area.x * ss, area.y * ss, area.width * ss, area.height * ss};
		dimensions = atlasPixelArea.length();
	}
}

void sprite::draw(sizei screen, sizei atlasXYWH, draw_target *target, bool hflip, bool vflip) {
	(void)atlasXYWH;
	if (!target)
		return;

	sizei atlasArea = atlasSpriteArea;

	posi scrdim = target->getDim();
	sizei scrLimit = {0, 0, scrdim.x, scrdim.y};

	posi origin = screen.start();

	sizei area = {
		origin.x,
		origin.y,
		screen.width * atlasArea.width,
		screen.height * atlasArea.height
	};

	if (area.width <= 0 || area.height <= 0)
		return;

	for (int x = 0; x < area.width; x++) {
		for (int y = 0; y < area.height; y++) {
			posi scr = area.start().add(x, -y);

			if (!scrLimit.contains(scr))
				continue;

			float xf = static_cast<float>(x) / area.width;
			float yf = static_cast<float>(y) / area.height;

			if (hflip)
				xf = 0.99999f - xf;
			if (!vflip)
				yf = 0.99999f - yf;

			cpix chco = sampleComposed(xf, yf);
			if (chco.a < 255)
				continue;

			target->draw(scr, chco);
		}
	}
}

void procedural_sprite::initDiamond(pixel fill, pixel border) {
	int w = dimensions.x;
	int h = dimensions.y;
	canvas.blank({w, h});
	if (!canvas.textureData || w <= 0 || h <= 0)
		return;

	float cx = (w - 1) * 0.5f;
	float cy = (h - 1) * 0.5f;
	float rx = w * 0.5f;
	float ry = h * 0.5f;

	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float d = std::fabs(x - cx) / rx + std::fabs(y - cy) / ry;
			if (d <= 1.0f) {
				pixel p = (d > 0.85f) ? border : fill;
				int off = (y * w + x) * 4;
				canvas.textureData[off + 0] = p.r;
				canvas.textureData[off + 1] = p.g;
				canvas.textureData[off + 2] = p.b;
				canvas.textureData[off + 3] = p.a;
			}
		}
	}
	canvas.compose();
}

void procedural_sprite::initPowerPlantPlaceholder() {
	int w = dimensions.x;
	int h = dimensions.y;
	canvas.blank({w, h});
	if (!canvas.textureData || w <= 0 || h <= 0)
		return;

	auto putPx = [&](int x, int y, pixel p) {
		if (x < 0 || x >= w || y < 0 || y >= h)
			return;
		int off = (y * w + x) * 4;
		canvas.textureData[off + 0] = p.r;
		canvas.textureData[off + 1] = p.g;
		canvas.textureData[off + 2] = p.b;
		canvas.textureData[off + 3] = p.a;
	};

	// True 2x3 isometric canvas (32x48):
	// Ground 2x2 diamond occupies the bottom 2x2 square (y in [h-w, h-1])
	// so front-left and front-right edges align pixel-for-pixel with neighboring tiles.
	float cx = (w - 1) * 0.5f;
	float baseCy = (h - 1) - (w - 1) * 0.5f; // 31.5 for 32x48
	float rx = (w - 1) * 0.5f;               // 15.5
	float ry = (w - 1) * 0.5f;               // 15.5

	// 1. Concrete foundation pad strictly inside the 2x2 ground diamond
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float d = std::fabs(x - cx) / rx + std::fabs(y - baseCy) / ry;
			if (d <= 1.0f) {
				pixel pad = (d > 0.88f) ? pixel(58, 60, 68, 255) : pixel(88, 90, 100, 255);
				putPx(x, y, pad);
			}
		}
	}

	// 2. Extruded isometric generator hall (inset slightly from pad edges)
	float bRx = rx * 0.80f;
	float bRy = ry * 0.80f;
	int wallH = std::max(6, w * 3 / 8); // 12 px tall walls on 32x48

	for (int x = 0; x < w; x++) {
		float dx = std::fabs(x - cx);
		if (dx > bRx)
			continue;
		float yFront = baseCy + bRy * (1.0f - dx / bRx);
		int yBot = static_cast<int>(std::floor(yFront));
		int yTop = yBot - wallH;
		bool leftFace = (x <= cx);

		for (int y = yTop; y <= yBot; y++) {
			bool windowBand = (y == yTop + 4 || y == yTop + 5) && ((x % 4) != 0);
			pixel wall;
			if (leftFace) {
				wall = windowBand ? pixel(220, 200, 90, 255) : pixel(150, 155, 170, 255);
			} else {
				wall = windowBand ? pixel(175, 145, 50, 255) : pixel(90, 95, 115, 255);
			}
			putPx(x, y, wall);
		}
	}

	// 3. Isometric roof diamond shifted upward by wallH, with amber/yellow hazard border
	float roofCy = baseCy - static_cast<float>(wallH);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float d = std::fabs(x - cx) / bRx + std::fabs(y - roofCy) / bRy;
			if (d <= 1.0f) {
				pixel roof = (d > 0.72f) ? pixel(245, 200, 30, 255) : pixel(115, 118, 130, 255);
				putPx(x, y, roof);
			}
		}
	}

	// 4. Twin industrial smokestacks rising cleanly from the upper roof area
	int stackW = std::max(3, w / 8);
	int stackBaseY = static_cast<int>(std::floor(roofCy)) - 1;
	int stackTopY = std::max(1, stackBaseY - (h / 3));
	int stackXs[2] = {w * 30 / 100, w * 58 / 100};
	for (int sx : stackXs) {
		for (int y = stackTopY; y <= stackBaseY; y++) {
			for (int dx = 0; dx < stackW; dx++) {
				pixel stack;
				if (y == stackTopY) {
					stack = pixel(45, 45, 52, 255);
				} else if (y >= stackTopY + 2 && y <= stackTopY + 4) {
					stack = pixel(225, 55, 40, 255);
				} else {
					stack = (dx < stackW / 2) ? pixel(205, 205, 215, 255) : pixel(145, 145, 160, 255);
				}
				putPx(sx + dx, y, stack);
			}
		}
	}

	canvas.compose();
}

void procedural_sprite::initMaskedFromAtlas(sprite &maskSrc, pixel color) {
	int w = dimensions.x;
	int h = dimensions.y;
	canvas.blank({w, h});
	if (!canvas.textureData || w <= 0 || h <= 0)
		return;

	bool anyPixel = false;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float xf = (x + 0.5f) / w;
			float yf = (y + 0.5f) / h;
			pixel src = maskSrc.sampleImage(xf, yf);
			if (src.a > 0) {
				anyPixel = true;
				int off = (y * w + x) * 4;
				canvas.textureData[off + 0] = color.r;
				canvas.textureData[off + 1] = color.g;
				canvas.textureData[off + 2] = color.b;
				canvas.textureData[off + 3] = src.a;
			}
		}
	}

	// Headless fallback if atlas was blank (no PNG loaded)
	if (!anyPixel) {
		for (int y = h / 2; y < h; y++) {
			int x = y - h / 2;
			if (x >= 0 && x < w) {
				int off = (y * w + x) * 4;
				canvas.textureData[off + 0] = color.r;
				canvas.textureData[off + 1] = color.g;
				canvas.textureData[off + 2] = color.b;
				canvas.textureData[off + 3] = 255;
			}
		}
	}

	canvas.compose();
}

void procedural_sprite::initZoneBgFromAtlas(sprite &maskSrc, pixel fill, pixel accent, int densityLevel) {
	int w = dimensions.x;
	int h = dimensions.y;
	canvas.blank({w, h});
	if (!canvas.textureData || w <= 0 || h <= 0)
		return;

	float cx = (w - 1) * 0.5f;
	float cy = (h - 1) * 0.5f;
	float rx = w * 0.5f;
	float ry = h * 0.5f;

	bool anyMaskPixel = false;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float xf = (x + 0.5f) / w;
			float yf = (y + 0.5f) / h;
			if (maskSrc.sampleImage(xf, yf).a > 0) {
				anyMaskPixel = true;
				break;
			}
		}
		if (anyMaskPixel)
			break;
	}

	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float xf = (x + 0.5f) / w;
			float yf = (y + 0.5f) / h;
			float d = std::fabs(x - cx) / rx + std::fabs(y - cy) / ry;

			uint8_t alpha = anyMaskPixel ? maskSrc.sampleImage(xf, yf).a : (d <= 1.0f ? 255 : 0);
			if (alpha == 0)
				continue;

			pixel out = fill;
			if (densityLevel == 1) {
				// Medium density: subtle diagonal hatch pattern
				if (((x + y) % 4) == 0)
					out = accent;
			} else if (densityLevel >= 2) {
				// High density: bold inner parallel frame + crisp cross-hatch
				if ((d > 0.68f && d < 0.86f) || (((x + y) % 4 == 0) && ((x - y + 16) % 4 == 0)))
					out = accent;
			}

			int off = (y * w + x) * 4;
			canvas.textureData[off + 0] = out.r;
			canvas.textureData[off + 1] = out.g;
			canvas.textureData[off + 2] = out.b;
			canvas.textureData[off + 3] = alpha;
		}
	}

	canvas.compose();
}

void initZoneSprites() {
	struct ZonePalette {
		pixel fill;
		pixel accent;
		pixel edge;
		pixel arrow;
		color_t labelColor;
	};

	// [Residential=0, Commercial=1, Industrial=2][Low=0, Medium=1, High=2]
	const ZonePalette palettes[3][3] = {
		// Residential (Green)
		{
			{pixel(135, 220, 145), pixel(165, 240, 170), pixel(45, 165, 65),  pixel(235, 255, 235), static_cast<color_t>(FBLACK | BGREEN)},
			{pixel(55, 185, 75),   pixel(105, 225, 120), pixel(22, 120, 38),  pixel(240, 255, 210), static_cast<color_t>(FWHITE | BGREEN)},
			{pixel(20, 130, 42),   pixel(65, 185, 85),   pixel(10, 75, 22),   pixel(255, 255, 180), static_cast<color_t>(FYELLOW | BGREEN)},
		},
		// Commercial (Blue - derived from textures.png (82,99,229) & (156,164,229))
		{
			{pixel(156, 164, 229), pixel(185, 195, 245), pixel(82, 99, 229),  pixel(235, 245, 255), static_cast<color_t>(FBLACK | BCYAN)},
			{pixel(82, 115, 229),  pixel(130, 160, 248), pixel(40, 62, 195),  pixel(235, 245, 255), static_cast<color_t>(FWHITE | BBLUE)},
			{pixel(32, 55, 175),   pixel(75, 110, 230),  pixel(16, 28, 125),  pixel(220, 245, 255), static_cast<color_t>(FYELLOW | BBLUE)},
		},
		// Industrial (Yellow / Amber)
		{
			{pixel(235, 220, 120), pixel(250, 240, 160), pixel(185, 150, 30), pixel(255, 255, 225), static_cast<color_t>(FBLACK | BYELLOW)},
			{pixel(220, 180, 42),  pixel(248, 215, 95),  pixel(160, 115, 15), pixel(255, 250, 200), static_cast<color_t>(FBLACK | BYELLOW)},
			{pixel(175, 118, 18),  pixel(225, 168, 45),  pixel(115, 70, 10),  pixel(255, 240, 170), static_cast<color_t>(FWHITE | BYELLOW)},
		},
	};

	for (int z = 0; z < 3; z++) {
		for (int d = 0; d < 3; d++) {
			const ZonePalette &pal = palettes[z][d];
			zoneSprites[z][d].bg.initZoneBgFromAtlas(zone_bg_mask_sprite, pal.fill, pal.accent, d);
			zoneSprites[z][d].edge.initMaskedFromAtlas(zone_edge_mask_sprite, pal.edge);
			zoneSprites[z][d].arrow.initMaskedFromAtlas(zone_dir_mask_sprite, pal.arrow);
			zoneSprites[z][d].labelColor = pal.labelColor;
		}
	}
}

void initPlaceholderSprites() {
	power_plant_sprite.initPowerPlantPlaceholder();
	powered_tile_sprite.initDiamond(pixel(230, 190, 35, 255), pixel(255, 235, 110, 255));
	unpowered_tile_sprite.initDiamond(pixel(55, 55, 65, 255), pixel(95, 95, 110, 255));
	service_good_sprite.initDiamond(pixel(55, 185, 75, 255), pixel(110, 230, 120, 255));
	service_mid_sprite.initDiamond(pixel(205, 175, 45, 255), pixel(240, 210, 95, 255));
	service_bad_sprite.initDiamond(pixel(195, 55, 55, 255), pixel(235, 105, 95, 255));
	initZoneSprites();
}

void simple_connecting_sprite::draw_connections(sizei area, draw_target *target,
                                                bool tl, bool tr, bool bl, bool br) {
	base->draw(area, base->atlasSpriteArea, target);
	bool con[] = {tl, tr, bl, br};
	bool args[] = {
		false, true,
		true, true,
		true, false,
		false, false,
	};

	for (int i = 0; i < 4; i++) {
		if (con[i])
			over->draw(area, over->atlasSpriteArea, target, args[i * 2], args[i * 2 + 1]);
	}
}

sprite selector_sprite(1, 2, 1, 1);

sprite road_sprite(0, 0, 1, 1);
sprite road_con_sprite(1, 0, 1, 1);
sprite street_sprite(6, 5, 1, 1);
sprite street_con_sprite(7, 5, 1, 1);

sprite pool_sprite(4, 3, 1, 1);
sprite pool_con_sprite(5, 3, 1, 1);
sprite dry_pool_sprite(6, 3, 1, 1);
sprite dry_pool_con_sprite(7, 3, 1, 1);

sprite sand_sprite(4, 2, 1, 1);
sprite grass_sprite(1, 1, 1, 1);
sprite_overlay grass_sprite_random(&grass_sprite);
sprite dry_dirt_sprite(2, 1, 1, 1);
sprite wet_dirt_sprite(3, 0, 1, 1);
sprite dry_plop_sprite(1, 4, 1, 1);
sprite wet_plop_sprite(1, 3, 1, 1);

sprite water_tower_sprite(0, 1, 1, 2);
sprite water_well_sprite(0, 4, 1, 1);
sprite large_water_pump_sprite(0, 7, 2, 2);
sprite water_pipe_sprite(3, 1, 1, 1);
sprite water_pipe_con_sprite(0, 3, 1, 1);

sprite zone_edge_mask_sprite(2, 2, 1, 1);
sprite zone_dir_mask_sprite(3, 2, 1, 1);
sprite zone_bg_mask_sprite(3, 3, 1, 1);
ZoneSpriteSet zoneSprites[3][3];

sprite no_water_sprite(6, 0, 1, 1);
sprite no_power_sprite(7, 0, 1, 1);
sprite no_road_sprite(6, 1, 1, 1);

sprite power_line_sprite(5, 4, 1, 2);
procedural_sprite power_plant_sprite(2, 3);
procedural_sprite powered_tile_sprite(1, 1);
procedural_sprite unpowered_tile_sprite(1, 1);
procedural_sprite service_good_sprite(1, 1);
procedural_sprite service_mid_sprite(1, 1);
procedural_sprite service_bad_sprite(1, 1);

sprite tall_building_sprite(5, 0, 1, 3);
sprite building1_sprite(2, 3, 1, 1);
sprite building2_sprite(0, 5, 2, 2);
sprite building3_sprite(3, 4, 2, 3);
sprite building4_sprite(4, 0, 1, 2);

simple_connecting_sprite road_con_tex_sprite(&road_sprite, &road_con_sprite);
simple_connecting_sprite street_con_tex_sprite(&street_sprite, &street_con_sprite);
simple_connecting_sprite pool_con_tex_sprite(&pool_sprite, &pool_con_sprite);
simple_connecting_sprite water_pipe_con_tex_sprite(&water_pipe_sprite, &water_pipe_con_sprite);
