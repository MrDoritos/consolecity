#pragma once

#include <cmath>
#include <cstdint>

#include "platform/graphics_backend.h"

template<typename T>
struct _size;
template<typename T>
struct _pos;
template<typename character, typename color, typename alpha>
struct _cc;
template<typename _bit>
struct _pixel;

template<typename T>
struct _pos {
	_pos(const _pos<T> &p) = default;
	_pos &operator=(const _pos<T> &p) = default;
	_pos(T x, T y) : x(x), y(y) {}
	_pos() : x(0), y(0) {}

	bool operator==(const _pos<T> &p) const {
		return x == p.x && y == p.y;
	}
	bool operator!=(const _pos<T> &p) const {
		return !operator==(p);
	}
	_pos<T> operator+(const _pos<T> &p) const {
		return add(p);
	}
	_pos<T> operator-(const _pos<T> &p) const {
		return sub(p);
	}
	_pos<T> add(T dx, T dy) const {
		return {this->x + dx, this->y + dy};
	}
	_pos<T> sub(T dx, T dy) const {
		return {this->x - dx, this->y - dy};
	}
	_pos<T> add(const _pos<T> &p) const {
		return add(p.x, p.y);
	}
	_pos<T> sub(const _pos<T> &p) const {
		return sub(p.x, p.y);
	}
	template<typename VECOP>
	_pos<T> vecop(const _pos<T> &b, VECOP d) const {
		return {d(x, b.x), d(y, b.y)};
	}
	_pos<T> start() const {
		return {x, y};
	}
	_pos<T> north() const { return this->add(0, -1); }
	_pos<T> south() const { return this->add(0, 1); }
	_pos<T> east() const { return this->add(1, 0); }
	_pos<T> west() const { return this->add(-1, 0); }

	T dist(const _pos<T> &p) const {
		return static_cast<T>(std::sqrt(distsq(p)));
	}
	T distsq(const _pos<T> &p) const {
		return ((p.x - x) * (p.x - x)) + ((p.y - y) * (p.y - y));
	}

	/*
	Add length (width, height) to the position
	*/
	_size<T> with(T width, T height) const {
		return {_pos<T>(x, y), width, height};
	}
	_size<T> with(const _size<T> &s) const {
		return {_pos<T>(x, y), s.width, s.height};
	}
	_size<T> with(const _pos<T> &p) const {
		return {_pos<T>(x, y), p.x, p.y};
	}

	T x, y;
};

template<typename T>
struct _size : public _pos<T> {
	_size(T x, T y, T width, T height)
		: _pos<T>(x, y), width(width), height(height) {}

	_size(const _pos<T> &p, T width, T height)
		: _pos<T>(p), width(width), height(height) {}

	_size(const _pos<T> &p)
		: _pos<T>(p), width(1), height(1) {}

	_size(const _pos<T> &xy, const _pos<T> &wh)
		: _pos<T>(xy), width(wh.x), height(wh.y) {}

	_size(T x, T y)
		: _pos<T>(x, y), width(1), height(1) {}

	_size()
		: _pos<T>(0, 0), width(1), height(1) {}

	bool operator==(const _size<T> &s) const {
		return _pos<T>::operator==(s) && width == s.width && height == s.height;
	}
	bool operator!=(const _size<T> &s) const {
		return !operator==(s);
	}
	_size<T> operator+(const _size<T> &s) const {
		return this->add(s);
	}
	_size<T> operator-(const _size<T> &s) const {
		return this->sub(s);
	}
	_size<T> add(const _size<T> &s) const {
		return {this->x + s.x, this->y + s.y, width + s.width, height + s.height};
	}
	_size<T> sub(const _size<T> &s) const {
		return {this->x - s.x, this->y - s.y, width - s.width, height - s.height};
	}

	template<template<typename> typename POS2, typename T2>
	POS2<T2> cast() const {
		return {static_cast<T2>(this->x), static_cast<T2>(this->y), static_cast<T2>(width), static_cast<T2>(height)};
	}
	template<template<typename> typename POS2, typename T2>
	static _size<T> cast(POS2<T2> p) {
		return {static_cast<T>(p.x), static_cast<T>(p.y), static_cast<T>(p.width), static_cast<T>(p.height)};
	}

	bool contains(const _pos<T> &p) const {
		return p.x >= this->x && p.x < this->x + width &&
		       p.y >= this->y && p.y < this->y + height;
	}

	bool overlaps(const _size<T> &s) const {
		if (width <= 0 || height <= 0 || s.width <= 0 || s.height <= 0)
			return false;
		return this->x < s.x + s.width && this->x + width > s.x &&
		       this->y < s.y + s.height && this->y + height > s.y;
	}

	bool contains(const _size<T> &s) const {
		if (s.width <= 0 || s.height <= 0)
			return false;
		return s.x >= this->x && s.y >= this->y &&
		       s.x + s.width <= this->x + width &&
		       s.y + s.height <= this->y + height;
	}

	bool contains(T radius) const {
		return distsq() < radius * radius;
	}

	_pos<T> length() const {
		return {width, height};
	}
	_pos<T> center() const {
		return {this->x + width / 2, this->y + height / 2};
	}
	_pos<T> end() const {
		return this->start().add(length());
	}
	_pos<T> left() const {
		return this->start().add(width, 0);
	}
	_pos<T> right() const {
		return this->start().add(0, height);
	}
	T distsq() const {
		return this->start().distsq(length());
	}
	T area() const {
		return width * height;
	}
	T get(T relX, T relY) const {
		return (relY + this->y) * width + (relX + this->x);
	}
	T get(const _pos<T> &relXY) const {
		return get(relXY.x, relXY.y);
	}

	T width, height;
};

using posi = _pos<int>;
using sizei = _size<int>;
using posf = _pos<float>;
using sizef = _size<float>;
using ubyte = uint8_t;

template<typename character, typename color, typename alpha>
struct _cc {
	character ch;
	color co;
	alpha a;
};

using cpix = _cc<wchar_t, color_t, color_t>;

template<typename _bit>
struct _pixel {
	_pixel() : r(0), g(0), b(0), a(255) {}
	_pixel(_bit r, _bit g, _bit b) : _pixel(r, g, b, 255) {}
	_pixel(_bit r, _bit g, _bit b, _bit a) : r(r), g(g), b(b), a(a) {}

	_bit r, g, b, a;
};

using pixel = _pixel<ubyte>;

extern float xfact;
extern float yfact;
extern float scale;
extern float viewX;
extern float viewY;

inline cpix get_cpix(wchar_t ch, color_t co, color_t a = 255) {
	cpix r;
	r.ch = ch;
	r.co = co;
	r.a = a;
	return r;
}

inline cpix empty_cpix() {
	return get_cpix('X', FMAGENTA | BBLACK, 255);
}

inline cpix null_cpix() {
	return get_cpix(0, 0, 0);
}

float getOffsetX(float x, float y);
float getOffsetX(posf p);
float getOffsetY(float x, float y);
float getOffsetY(posf p);
posf getOffsetXY(posf p);

float getCharacterYoverX();
float getWidth();
float getHeight();

float getScreenOffset(float ratio, float length, int offset_length);
float getScreenOffsetX(float ratio, float width);
float getScreenOffsetY(float ratio, float height);
