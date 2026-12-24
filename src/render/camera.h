#pragma once

#include "math/geometry.h"

/*
Backend-agnostic isometric camera.

Keeps projection math, viewport dimensions, and cell/pixel aspect ratio cleanly
encapsulated so terminal character targets (cellAspect = 2.0) and future
pixel/GPU targets (cellAspect = 1.0) share the same world-space camera model.
*/
struct Camera {
	posf target = {5.0f, 5.0f};      // World-space focal point pinned to viewport center
	float zoom = 10.0f;              // Logical tile height in viewport units
	float minZoom = 1.0f;
	float maxZoom = 24.0f;
	float cellAspect = 2.0f;         // Width/height ratio of one viewport cell (2.0 for TTY, 1.0 for pixels)
	sizei viewport = {0, 0, 80, 40}; // Active viewport dimensions

	float tileWidth() const { return cellAspect * zoom; }
	float tileHeight() const { return zoom; }

	// Updates viewport dimensions; returns true if the viewport changed
	bool setViewport(sizei vp);

	// Exact invertible world <-> isometric <-> screen transforms
	posf worldToIso(posf world) const;
	posf isoToWorld(posf iso) const;
	posf worldToScreen(posf world) const;
	posf screenToWorld(posf screen) const;

	// Seam-free integer screen anchor & tile size for a 1x1 or multi-tile footprint
	sizei getTileRenderArea(sizei footprint) const;

	// Zoom around `target` (center of viewport stays fixed)
	bool setZoom(float newZoom);
	bool zoomBy(float delta);

	// Screen-aligned panning (isoDx: +right/-left, isoDy: +down/-up)
	void panIso(float isoDx, float isoDy);
	// Scale-aware discrete pan step for keyboard controls
	void panScreenSteps(int dx, int dy);

	void centerOn(posf worldPos);
	void centerOn(sizei area);
	void clampToMap(sizei mapSize);

	// Tight visible tile bounds clamped to mapSize, padded for tall sprites
	sizei visibleTileBounds(sizei mapSize, int maxSpriteHeightUnits = 3) const;
};

extern Camera mainCamera;
