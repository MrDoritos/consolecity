#include "math/geometry.h"

float xfact = 0.7071067812f;
float yfact = 0.7071067812f;

float scale = 4.0f;
float viewX = 0.0f;
float viewY = 0.0f;

float getOffsetX(float x, float y) {
	return std::roundf(((((y * yfact) + (x * xfact)) * xfact) + viewX) * 1000.0f) / 1000.0f;
}

float getOffsetX(posf p) {
	return getOffsetX(p.x, p.y);
}

float getOffsetY(float x, float y) {
	return std::roundf(((((y * yfact) - (x * xfact)) * yfact) + viewY) * 1000.0f) / 1000.0f;
}

float getOffsetY(posf p) {
	return getOffsetY(p.x, p.y);
}

posf getOffsetXY(posf p) {
	return posf(getOffsetX(p), getOffsetY(p));
}

float getCharacterYoverX() {
	return 2.0f;
}

float getWidth() {
	return getCharacterYoverX() * scale;
}

float getHeight() {
	return 1.0f * scale;
}

float getScreenOffset(float ratio, float length, int offset_length) {
	int center = static_cast<int>(offset_length * ratio);
	return center - (length / 2.0f);
}

float getScreenOffsetX(float ratio, float width) {
	return getScreenOffset(ratio, width, adv::width);
}

float getScreenOffsetY(float ratio, float height) {
	return getScreenOffset(ratio, height, adv::height);
}
