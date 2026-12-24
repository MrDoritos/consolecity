#include "render/camera.h"

#include <algorithm>
#include <cmath>

Camera mainCamera;

bool Camera::setViewport(sizei vp) {
	if (vp.width < 1) vp.width = 1;
	if (vp.height < 1) vp.height = 1;
	if (viewport == vp)
		return false;
	viewport = vp;
	return true;
}

posf Camera::worldToIso(posf world) const {
	float dx = world.x - target.x;
	float dy = world.y - target.y;
	return {
		0.5f * (dx + dy),
		0.5f * (dy - dx)
	};
}

posf Camera::isoToWorld(posf iso) const {
	return {
		target.x + (iso.x - iso.y),
		target.y + (iso.x + iso.y)
	};
}

posf Camera::worldToScreen(posf world) const {
	posf iso = worldToIso(world);
	return {
		viewport.x + viewport.width * 0.5f + iso.x * tileWidth(),
		viewport.y + viewport.height * 0.5f + iso.y * tileHeight()
	};
}

posf Camera::screenToWorld(posf screen) const {
	float tw = tileWidth();
	float th = tileHeight();
	if (tw <= 0.0f) tw = 1.0f;
	if (th <= 0.0f) th = 1.0f;
	posf iso = {
		(screen.x - (viewport.x + viewport.width * 0.5f)) / tw,
		(screen.y - (viewport.y + viewport.height * 0.5f)) / th
	};
	return isoToWorld(iso);
}

sizei Camera::getTileRenderArea(sizei footprint) const {
	posf top = worldToScreen(posf(
		static_cast<float>(footprint.x),
		static_cast<float>(footprint.y)));
	posf bottom = worldToScreen(posf(
		static_cast<float>(footprint.x - 1),
		static_cast<float>(footprint.y + footprint.height)));

	sizei renderbox;
	renderbox.x = static_cast<int>(std::floor(top.x));
	renderbox.y = static_cast<int>(std::floor(bottom.y));
	renderbox.width = std::max(1, static_cast<int>(std::lround(tileWidth())));
	renderbox.height = std::max(1, static_cast<int>(std::lround(tileHeight())));
	return renderbox;
}

bool Camera::setZoom(float newZoom) {
	float clamped = std::clamp(newZoom, minZoom, maxZoom);
	if (clamped == zoom)
		return false;
	zoom = clamped;
	return true;
}

bool Camera::zoomBy(float delta) {
	return setZoom(zoom + delta);
}

void Camera::panIso(float isoDx, float isoDy) {
	target.x += isoDx - isoDy;
	target.y += isoDx + isoDy;
}

void Camera::panScreenSteps(int dx, int dy) {
	float step = std::max(0.5f, 4.0f / zoom);
	panIso(static_cast<float>(dx) * step, static_cast<float>(dy) * step);
}

void Camera::centerOn(posf worldPos) {
	target = worldPos;
}

void Camera::centerOn(sizei area) {
	target = {
		static_cast<float>(area.x) + static_cast<float>(area.width - 1) * 0.5f,
		static_cast<float>(area.y) + static_cast<float>(area.height + 1) * 0.5f
	};
}

void Camera::clampToMap(sizei mapSize) {
	float minX = static_cast<float>(mapSize.x);
	float maxX = static_cast<float>(mapSize.x + mapSize.width);
	float minY = static_cast<float>(mapSize.y);
	float maxY = static_cast<float>(mapSize.y + mapSize.height);
	target.x = std::clamp(target.x, minX, maxX);
	target.y = std::clamp(target.y, minY, maxY);
}

sizei Camera::visibleTileBounds(sizei mapSize, int maxSpriteHeightUnits) const {
	if (mapSize.width <= 0 || mapSize.height <= 0)
		return {0, 0, 0, 0};

	float tw = tileWidth();
	float th = tileHeight();
	float left = static_cast<float>(viewport.x) - 2.0f * tw;
	float right = static_cast<float>(viewport.x + viewport.width) + tw;
	float top = static_cast<float>(viewport.y) - th;
	float bottom = static_cast<float>(viewport.y + viewport.height) + static_cast<float>(maxSpriteHeightUnits + 1) * th;

	posf corners[4] = {
		screenToWorld({left, top}),
		screenToWorld({right, top}),
		screenToWorld({left, bottom}),
		screenToWorld({right, bottom})
	};

	float fMinX = corners[0].x;
	float fMaxX = corners[0].x;
	float fMinY = corners[0].y;
	float fMaxY = corners[0].y;
	for (int i = 1; i < 4; i++) {
		fMinX = std::min(fMinX, corners[i].x);
		fMaxX = std::max(fMaxX, corners[i].x);
		fMinY = std::min(fMinY, corners[i].y);
		fMaxY = std::max(fMaxY, corners[i].y);
	}

	int minX = std::max(mapSize.x, static_cast<int>(std::floor(fMinX)));
	int maxX = std::min(mapSize.x + mapSize.width - 1, static_cast<int>(std::ceil(fMaxX)));
	int minY = std::max(mapSize.y, static_cast<int>(std::floor(fMinY)));
	int maxY = std::min(mapSize.y + mapSize.height - 1, static_cast<int>(std::ceil(fMaxY)));

	if (minX > maxX || minY > maxY)
		return {0, 0, 0, 0};

	return {minX, minY, maxX - minX + 1, maxY - minY + 1};
}
