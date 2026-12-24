#pragma once

#include <cstdint>

#include "advancedConsole.h"

inline void colormapper_init_table() {}

inline void getDitherColored(uint8_t r, uint8_t g, uint8_t b, wchar_t *ch, color_t *co) {
	if (ch) *ch = L'#';
	if (co) *co = static_cast<color_t>((r > 127 ? FRED : 0) | (g > 127 ? FGREEN : 0) | (b > 127 ? FBLUE : 0));
}
