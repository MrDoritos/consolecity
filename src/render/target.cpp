#include "render/target.h"

#include <algorithm>

std::vector<retained_target *> retained_targets;

void draw_target::draw(posi p, pixel pix) {
	cpix c;
	gfx::ditherColor(pix.r, pix.g, pix.b, &c.ch, &c.co);
	c.a = pix.a;
	draw(p, c);
}

void draw_target::draw(buffer_target *_in, posi XY) {
	if (_in == nullptr || _in->buffer == nullptr)
		return;
	sizei os = this->getSize();
	sizei is = _in->getSize();
	for (int x = 0; x < is.width; x++) {
		for (int y = 0; y < is.height; y++) {
			posi ob = XY.add(x, y);
			posi ib = posi(x, y);
			if (os.contains(ob)) {
				cpix pix = *_in->get(ib);
				if (pix.ch != 0)
					draw(ob, pix);
			}
		}
	}
}

buffer_target::buffer_target(sizei XYWH)
	: buffer(nullptr), size(0, 0, 0, 0), stale(true) {
	allocate(XYWH);
}

buffer_target::~buffer_target() {
	free();
}

void buffer_target::clear() {
	if (buffer == nullptr)
		return;
	int count = size.area();
	for (int i = 0; i < count; i++) {
		buffer[i] = null_cpix();
	}
}

void buffer_target::free() {
	if (buffer != nullptr) {
		delete[] buffer;
		buffer = nullptr;
	}
}

void buffer_target::allocate(sizei XYWH) {
	if (XYWH.width < 0) XYWH.width = 0;
	if (XYWH.height < 0) XYWH.height = 0;

	if (size == XYWH && buffer != nullptr)
		return;

	free();
	size = XYWH;
	int count = size.area();
	if (count > 0) {
		buffer = new cpix[count];
		clear();
	}
	stale = true;
}

retained_target *make_or_get_retained_target(image *img, sizei XYWH, int state) {
	for (retained_target *rt : retained_targets) {
		if (rt->reference_image == img &&
		    rt->state == state &&
		    rt->size == XYWH) {
			return rt;
		}
	}

	retained_target *rt = new retained_target(XYWH, img, state);
	retained_targets.push_back(rt);
	return rt;
}

void clear_retained_targets() {
	for (retained_target *rt : retained_targets) {
		delete rt;
	}
	retained_targets.clear();
}

void prune_unused_retained_targets() {
	auto it = retained_targets.begin();
	while (it != retained_targets.end()) {
		retained_target *rt = *it;
		if (rt->shouldDelete()) {
			delete rt;
			it = retained_targets.erase(it);
		} else {
			rt->render = false;
			++it;
		}
	}
}
