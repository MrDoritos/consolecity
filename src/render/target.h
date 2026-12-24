#pragma once

#include <vector>

#include "math/geometry.h"

struct dimension;
struct draw_target;
struct adv_target;
struct buffer_target;
struct retained_target;
struct image;

struct dimension {
	virtual ~dimension() = default;
	virtual int getWidth() { return 0; }
	virtual int getHeight() { return 0; }
	virtual posi getDim() { return {getWidth(), getHeight()}; }
	virtual sizei getSize() { return {{}, getWidth(), getHeight()}; }
};

/*
Simple target for drawing
*/
struct draw_target : dimension {
	virtual void draw(posi p, pixel pix);
	virtual void draw(posi p, cpix pix) {
		(void)p;
		(void)pix;
	}
	virtual void draw(buffer_target *_in) {
		draw(_in, {});
	}
	virtual void draw(buffer_target *_in, posi XY);
	virtual bool is_retained_mode() { return false; }
};

struct adv_target : draw_target {
	int getWidth() override { return adv::width; }
	int getHeight() override { return adv::height; }
	void draw(posi p, cpix pix) override {
		adv::write(p.x, p.y, pix.ch, pix.co);
	}
};

struct buffer_target : draw_target {
	explicit buffer_target(sizei XYWH);
	~buffer_target() override;

	buffer_target(const buffer_target &) = delete;
	buffer_target &operator=(const buffer_target &) = delete;

	void clear();
	void free();
	void allocate(sizei XYWH);

	cpix *get(posi p) {
		return &buffer[size.get(p)];
	}

	sizei getSize() override { return size; }
	int getWidth() override { return size.width; }
	int getHeight() override { return size.height; }

	using draw_target::draw;
	void draw(posi p, cpix pix) override {
		if (!size.contains(p) || buffer == nullptr)
			return;
		*get(p) = pix;
	}

	bool shouldUpdate() const {
		return stale;
	}

	bool is_retained_mode() override { return true; }

	cpix *buffer;
	sizei size;
	bool stale;
};

struct retained_target : buffer_target {
	retained_target(sizei XYWH, image *img = nullptr, int state = 0)
		: buffer_target(XYWH),
		  reference_image(img),
		  state(state),
		  persistent(false),
		  render(false) {}

	image *reference_image;
	int state;
	bool persistent;
	bool render;

	bool shouldDelete() const {
		return !persistent && !render;
	}
};

extern std::vector<retained_target *> retained_targets;

retained_target *make_or_get_retained_target(image *img, sizei XYWH, int state = 0);
void clear_retained_targets();
void prune_unused_retained_targets();
