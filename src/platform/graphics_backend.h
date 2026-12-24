#pragma once

#include <cstdint>

#include "advancedConsole.h"

namespace gfx {

void initColorMapper();
void ditherColor(uint8_t r, uint8_t g, uint8_t b, wchar_t *ch, color_t *co);
unsigned char *loadImageFile(const char *path, int *width, int *height, int *bpp);
void freeImageFile(unsigned char *data);

} // namespace gfx
