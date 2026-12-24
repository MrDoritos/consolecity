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

sprite no_water_sprite(6, 0, 1, 1);
sprite no_road_sprite(6, 1, 1, 1);

sprite tall_building_sprite(5, 0, 1, 3);
sprite building1_sprite(2, 3, 1, 1);
sprite building2_sprite(0, 5, 2, 2);
sprite building3_sprite(3, 4, 2, 3);
sprite building4_sprite(4, 0, 1, 2);

simple_connecting_sprite road_con_tex_sprite(&road_sprite, &road_con_sprite);
simple_connecting_sprite street_con_tex_sprite(&street_sprite, &street_con_sprite);
simple_connecting_sprite pool_con_tex_sprite(&pool_sprite, &pool_con_sprite);
simple_connecting_sprite water_pipe_con_tex_sprite(&water_pipe_sprite, &water_pipe_con_sprite);
