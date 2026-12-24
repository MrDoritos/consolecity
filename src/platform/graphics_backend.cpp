#include "platform/graphics_backend.h"

#ifdef TEST_MAPPING
#include "colorMappingPalette.h"
#else
#include "colorMappingDitherFast.h"
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace gfx {

void initColorMapper() {
	colormapper_init_table();
}

void ditherColor(uint8_t r, uint8_t g, uint8_t b, wchar_t *ch, color_t *co) {
	getDitherColored(r, g, b, ch, co);
}

unsigned char *loadImageFile(const char *path, int *width, int *height, int *bpp) {
	return stbi_load(path, width, height, bpp, 0);
}

void freeImageFile(unsigned char *data) {
	if (data != nullptr) {
		stbi_image_free(data);
	}
}

} // namespace gfx
