#include "math/geometry.h"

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
