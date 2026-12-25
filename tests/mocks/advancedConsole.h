#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>

using color_t = uint16_t;

constexpr color_t FBLACK = 0x00;
constexpr color_t FRED = 0x01;
constexpr color_t FGREEN = 0x02;
constexpr color_t FYELLOW = 0x03;
constexpr color_t FBLUE = 0x04;
constexpr color_t FMAGENTA = 0x05;
constexpr color_t FCYAN = 0x06;
constexpr color_t FWHITE = 0x07;

constexpr color_t BBLACK = 0x00;
constexpr color_t BRED = 0x10;
constexpr color_t BGREEN = 0x20;
constexpr color_t BYELLOW = 0x30;
constexpr color_t BBLUE = 0x40;
constexpr color_t BMAGENTA = 0x50;
constexpr color_t BCYAN = 0x60;
constexpr color_t BWHITE = 0x70;

constexpr int VK_ESCAPE = 27;
constexpr int VK_LEFT = 260;
constexpr int VK_RIGHT = 261;
constexpr int VK_UP = 259;
constexpr int VK_DOWN = 258;
inline constexpr int KEY_F(int n) { return 264 + n; }

inline bool HASKEY(int key, int expected) {
	return key == expected;
}

namespace adv {

inline int width = 80;
inline int height = 40;
inline int writeCount = 0;

inline void write(int x, int y, wchar_t ch, color_t co) {
	(void)x;
	(void)y;
	(void)ch;
	(void)co;
	writeCount++;
}

inline void write(int x, int y, char ch) {
	(void)x;
	(void)y;
	(void)ch;
	writeCount++;
}

inline void write(int x, int y, const char *str) {
	(void)x;
	(void)y;
	(void)str;
	writeCount++;
}

inline void line(int x1, int y1, int x2, int y2, wchar_t ch, color_t co) {
	(void)x1;
	(void)y1;
	(void)x2;
	(void)y2;
	(void)ch;
	(void)co;
	writeCount++;
}

inline void clear() {}
inline void draw() {}
inline void waitForReadyFrame() {}
inline bool isNewSize() { return false; }
inline void setThreadState(bool) {}
inline void setThreadSafety(bool) {}
inline void _advancedConsoleDestruct() {}

inline void error(const char *msg) {
	fprintf(stderr, "Mock adv::error: %s\n", msg);
	std::abort();
}

} // namespace adv

namespace console {

inline int readKeyAsync() {
	return 0;
}

} // namespace console
