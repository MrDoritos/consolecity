#pragma once

#include <cstdlib>
#include <cstring>

inline int mock_stbi_allocs = 0;
inline int mock_stbi_frees = 0;

inline unsigned char *stbi_load(const char *path, int *x, int *y, int *n, int req_comp) {
	(void)path;
	(void)req_comp;
	int w = 32;
	int h = 32;
	int bpp = 4;
	unsigned char *buf = static_cast<unsigned char *>(std::malloc(static_cast<size_t>(w * h * bpp)));
	if (buf) {
		std::memset(buf, 255, static_cast<size_t>(w * h * bpp));
		mock_stbi_allocs++;
	}
	if (x) *x = w;
	if (y) *y = h;
	if (n) *n = bpp;
	return buf;
}

inline void stbi_image_free(void *retval_from_stbi_load) {
	if (retval_from_stbi_load) {
		mock_stbi_frees++;
		std::free(retval_from_stbi_load);
	}
}
