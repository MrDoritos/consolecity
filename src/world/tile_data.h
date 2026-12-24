#pragma once

#include <cstdint>

#define ZONING_NONE 0
#define ZONING_RESIDENTIAL 1
#define ZONING_COMMERCIAL 2
#define ZONING_INDUSTRIAL 3

#define NORTH 1
#define EAST 2
#define SOUTH 4
#define WEST 8

#define UNDERGROUND_WATER_PIPE 1
#define UNDERGROUND_SUBWAY 2

enum class ZoneType : uint8_t {
	None = 0,
	Residential = 1,
	Commercial = 2,
	Industrial = 3
};

enum class ZoneDensity : uint8_t {
	Low = 0,
	Medium = 1,
	High = 2
};

inline const char *zoneTypeName(ZoneType z) {
	switch (z) {
		case ZoneType::Residential:
			return "Residential";
		case ZoneType::Commercial:
			return "Commercial";
		case ZoneType::Industrial:
			return "Industrial";
		case ZoneType::None:
			break;
	}
	return "None";
}

inline const char *zoneDensityName(ZoneDensity d) {
	switch (d) {
		case ZoneDensity::Low:
			return "Low";
		case ZoneDensity::Medium:
			return "Med";
		case ZoneDensity::High:
			return "High";
	}
	return "Low";
}

inline wchar_t zoneDensityChar(ZoneDensity d) {
	switch (d) {
		case ZoneDensity::Low:
			return L'L';
		case ZoneDensity::Medium:
			return L'M';
		case ZoneDensity::High:
			return L'H';
	}
	return L'L';
}

enum EVENT {
	PLACE = 1,
	DESTROY = 2,
	UPDATE = 4,
	RANDOM = 8
};

enum FLAG {
	FORCE = 1,
	SILENT = 2
};

enum class OverlayView : uint8_t {
	Normal = 0,
	Water = 1,
	Power = 2,
	Services = 3,
	Count = 4
};

inline const char *overlayViewName(OverlayView view) {
	switch (view) {
		case OverlayView::Normal:
			return "NORMAL";
		case OverlayView::Water:
			return "WATER";
		case OverlayView::Power:
			return "POWER";
		case OverlayView::Services:
			return "SERVICES";
		case OverlayView::Count:
			break;
	}
	return "NORMAL";
}

/*
Per-tile state stored within the game engine tile map.

octet 0:
  bits 0-3 : connection mask
  bits 4-5 : underground flags (UNDERGROUND_WATER_PIPE, UNDERGROUND_SUBWAY)
octet 1:
  bit  0   : power
  bit  1   : water
  bits 2-3 : facing
  bit  4   : road access
octet 2:
  bits 0-1 : water pipe connection
octet 3:
  bits 0-1 : zone type (None/Residential/Commercial/Industrial)
  bits 2-3 : zone density (Low/Medium/High)
  bit  4   : has valid road-facing direction
  bit  6   : is plop
  bit  7   : constructed (zone)
octet 4:
  bit  0   : master
  bits 1-3 : construction animation (0-7)
  bits 4-7 : building id (0-15)
octet 5:
  bits 0-7 : inhabitants / jobs
plopId:
  separate 32-bit registry ID (does not overlap data.a[4..7])
*/
struct tilePartial {
	tilePartial() : id(0), plopId(0) {
		data.b = 0;
	}

	uint8_t id;
	uint32_t plopId;
	union {
		uint8_t a[8];
		uint64_t b;
		uint32_t c[2];
	} data;

	tilePartial transferProperties(tilePartial in) const {
		in.data.a[0] |= data.a[0] & 0b00110000;
		in.data.a[1] |= data.a[1] & 0b00000011;
		in.data.a[2] |= data.a[2] & 0b00000011;
		return in;
	}

	int getBuildingId() const {
		return static_cast<int>(data.a[4] & 0b11110000) >> 4;
	}
	void setBuildingId(int buildingId) {
		data.a[4] &= static_cast<uint8_t>(~0b11110000);
		data.a[4] |= static_cast<uint8_t>((buildingId & 0b1111) << 4);
	}

	float getAnimationProgress() const {
		return static_cast<float>((data.a[4] & 0b00001110) >> 1) / 7.0f;
	}
	void setAnimationProgress(float norm) {
		if (norm < 0.0f) norm = 0.0f;
		if (norm > 1.0f) norm = 1.0f;
		data.a[4] &= static_cast<uint8_t>(~0b00001110);
		data.a[4] |= static_cast<uint8_t>((static_cast<int>(norm * 7.0f + 0.5f) & 0b111) << 1);
	}

	void setFacing(int direction) {
		data.a[1] &= static_cast<uint8_t>(~0b00001100);
		data.a[1] |= static_cast<uint8_t>((direction & 0b11) << 2);
	}
	int getFacing() const {
		return (data.a[1] & 0b00001100) >> 2;
	}

	bool setBoolean(bool state, int bit, int index = 3) {
		uint8_t mask = static_cast<uint8_t>(1u << bit);
		data.a[index] &= static_cast<uint8_t>(~mask);
		if (state)
			data.a[index] |= mask;
		return state;
	}
	bool hasBoolean(int bit, int index = 3) const {
		return (data.a[index] & (1u << bit)) != 0;
	}

	bool isPlop() const {
		return hasBoolean(6, 3);
	}
	int getPlopId() const {
		return isPlop() ? static_cast<int>(plopId) : 0;
	}
	void setPlopId(int newId) {
		if (newId < 1) {
			setBoolean(false, 6, 3);
			plopId = 0;
			return;
		}
		setBoolean(true, 6, 3);
		plopId = static_cast<uint32_t>(newId);
	}

	void setConnection(int direction, int index = 0) {
		data.a[index] |= static_cast<uint8_t>(direction);
	}
	bool hasConnection(int direction, int index = 0) const {
		return (data.a[index] & direction) != 0;
	}

	void setUnderground(int type) {
		if (type == 0) {
			data.a[0] &= static_cast<uint8_t>(~0b00110000);
			return;
		}
		data.a[0] |= static_cast<uint8_t>((type & 0b11) << 4);
	}
	void clearUnderground(int type) {
		data.a[0] &= static_cast<uint8_t>(~((type & 0b11) << 4));
	}
	bool hasUnderground(int type) const {
		return (((data.a[0] >> 4) & type) != 0);
	}

	bool hasPower() const {
		return (data.a[1] & 1) != 0;
	}
	void setPower(bool state) {
		setBoolean(state, 0, 1);
	}

	bool hasWater() const {
		return (data.a[1] & 2) != 0;
	}
	void setWater(bool state) {
		setBoolean(state, 1, 1);
	}

	bool hasRoad() const {
		return hasBoolean(4, 1);
	}
	void setRoad(bool state) {
		setBoolean(state, 4, 1);
	}

	ZoneType getZoneType() const {
		return static_cast<ZoneType>(data.a[3] & 0b00000011);
	}
	void setZoneType(ZoneType z) {
		data.a[3] &= static_cast<uint8_t>(~0b00000011);
		data.a[3] |= static_cast<uint8_t>(static_cast<uint8_t>(z) & 0b11);
	}
	bool hasZone() const {
		return getZoneType() != ZoneType::None;
	}

	ZoneDensity getZoneDensity() const {
		uint8_t raw = static_cast<uint8_t>((data.a[3] & 0b00001100) >> 2);
		if (raw > static_cast<uint8_t>(ZoneDensity::High))
			raw = static_cast<uint8_t>(ZoneDensity::High);
		return static_cast<ZoneDensity>(raw);
	}
	void setZoneDensity(ZoneDensity d) {
		data.a[3] &= static_cast<uint8_t>(~0b00001100);
		data.a[3] |= static_cast<uint8_t>((static_cast<uint8_t>(d) & 0b11) << 2);
	}

	bool hasZoneFacing() const {
		return hasBoolean(4, 3);
	}
	void setZoneFacing(bool state) {
		setBoolean(state, 4, 3);
	}

	bool isZoneConstructed() const {
		return hasBoolean(7, 3);
	}
	void setZoneConstructed(bool state) {
		setBoolean(state, 7, 3);
	}

	void clearZone() {
		setZoneType(ZoneType::None);
		setZoneDensity(ZoneDensity::Low);
		setZoneFacing(false);
		setZoneConstructed(false);
	}
};
