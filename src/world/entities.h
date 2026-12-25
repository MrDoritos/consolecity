#pragma once

#include <cstdio>
#include <set>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "math/geometry.h"
#include "render/sprite.h"
#include "sim/building_profile.h"
#include "sim/utility.h"
#include "world/tile_data.h"

struct plop;
struct tile;
struct tileBase;
struct tileEvent;
struct tileComplete;
struct _dirt_tile;
struct _water_pipe_tile;
struct selector;
struct traffic_plop;
struct plop_connecting;

extern FILE *logFile;
extern OverlayView overlayView;
extern bool graphicsUpdate;

tilePartial *getPartial(int x, int y);
tilePartial *getPartial(posi p);
tileComplete getComplete(int x, int y);
tileComplete getComplete(posi p);
tileEvent getEvent(sizei p);

/*
Correct base with correct size
*/
struct piece {
	piece() : parent(nullptr), size() {}
	piece(tileBase *parent, sizei size) : parent(parent), size(size) {}

	tileBase *parent;
	sizei size;

	bool operator==(const piece &b) const {
		return size == b.size && parent == b.parent;
	}
	bool operator<(const piece &b) const {
		return std::tie(size.x, size.y, size.width, size.height, parent) <
		       std::tie(b.size.x, b.size.y, b.size.width, b.size.height, b.parent);
	}

	tileComplete with(tilePartial *partial, plop *pi) const;
};

/*
Struct for the complete identity of a tile instance
*/
struct tileComplete : public piece {
	tileComplete() : piece(), partial(nullptr), plop_instance(nullptr) {}
	tileComplete(tileBase *parent, tilePartial *partial, sizei size)
		: piece(parent, size), partial(partial), plop_instance(nullptr) {}

	bool coordsEquals(const tileComplete &b) const {
		return this->size == b.size;
	}

	bool operator==(const tileComplete &b) const {
		return coordsEquals(b);
	}
	bool operator<(const tileComplete &b) const {
		return std::tie(size.x, size.y, size.width, size.height) <
		       std::tie(b.size.x, b.size.y, b.size.width, b.size.height);
	}

	tilePartial *partial;
	plop *plop_instance;
};

struct tileSelection {
	static piece getPiece(tileBase *p, posi o);
	static std::set<piece> getSelection(sizei size);
	static std::set<piece> fitSelection(sizei size, tileBase *p);
};

struct tileEvent : public tileComplete {
	tileEvent(tileComplete tc) : tileComplete(tc) {
		init();
	}
	tileEvent() : tileComplete() {
		init();
	}

	void init() {
		events = 0;
		flags = 0;
	}

	tileEvent with(int event, int flagBits) const {
		tileEvent copy = *this;
		copy.events |= event;
		copy.flags |= flagBits;
		return copy;
	}

	tileEvent with(int event) const {
		return with(event, 0);
	}

	tileEvent clone(tileEvent tc) const {
		return tc.with(events, flags);
	}

	int events;
	int flags;
};

/*
Global instance registry with O(1) lookup by ID
*/
struct instance_registry {
	instance_registry() : id(1) {}

	int nextId() {
		return id++;
	}

	tileBase *addInstance(tileBase *t);
	void removeInstance(tileBase *t);
	tileBase *getInstance(int instanceId) const;

	tileBase *addPlaceable(tileBase *t);
	tileBase *getPlaceable(int index) const;

	int getPlaceableCount() const {
		return static_cast<int>(placeable.size());
	}

	int id;
	std::vector<tileBase *> instances;
	std::vector<tileBase *> placeable;
	std::unordered_map<int, tileBase *> instanceById;
};

extern instance_registry registry;

struct tileEventHandler {
	virtual ~tileEventHandler() = default;
	virtual void handle(tileEvent e, bool silent = false);
	virtual void onEvent(tileEvent e) { (void)e; }
	virtual void onPlaceEvent(tileEvent e) { (void)e; }
	virtual void onDestroyEvent(tileEvent e) { (void)e; }
	virtual void onUpdateEvent(tileEvent e) { (void)e; }
	virtual void onRandomEvent(tileEvent e) { (void)e; }
};

struct tileBase : public tileEventHandler {
	int id = 0;
	int typeId = 0;
	const char *name = "Tile";
	bool resizable = false;
	int buildCost = 0;

	virtual void render(tileEvent e) = 0;

	static sizei getRenderArea(sizei size);
	virtual sizei getRenderArea(tileEvent e) {
		return getRenderArea(e.size.with(1, 1));
	}
	virtual sizei getSize(tileEvent e) {
		return e.size;
	}
	virtual sizei getDefaultSize() {
		return sizei(0, 0, 1, 1);
	}
	virtual bool isResizable() const {
		return resizable;
	}
	virtual int getBuildCost() const {
		return buildCost;
	}
	virtual ZoneType getZoneType() const {
		return ZoneType::None;
	}
	virtual void setSize(tileEvent e) { (void)e; }
	virtual tilePartial getDefaultState() {
		tilePartial partial;
		partial.id = static_cast<uint8_t>(id);
		return partial;
	}

	virtual tileBase *clone() = 0;
	virtual bool isSingleton() = 0;
	virtual void free() = 0;

	virtual bool isSameType(tileComplete tc) {
		return tc.parent == this;
	}
	bool isSameType(posi p) {
		return isSameType(getComplete(p));
	}

	virtual void getConnections(tileEvent e, bool *con);
	virtual void getNeighbors(tileEvent e, tileComplete *neighbors);
	virtual void copyState(tilePartial *tile) = 0;

	virtual plop *getPlop(tileEvent e);
	virtual plop *getPlop() { return nullptr; }
	virtual std::vector<tileComplete> getTiles(tileEvent e);
	virtual bool stale(tileEvent e);
};

struct tile : public tileBase {
	sprite tex;

	explicit tile(bool add = false, const char *tileName = "Tile")
		: tile(sprite(0, 0, 1, 1), add, tileName) {}
	tile(sprite tex, bool add = false, const char *tileName = "Tile");
	tile(int t0, int t1, int t2, int t3, bool skip = false, const char *tileName = "Tile")
		: tile(sprite(t0, t1, t2 - t0, t3 - t1), !skip, tileName) {}

	void setAtlas(int a, int b, int c, int d) {
		tex.setAtlas({a, b, c - a, d - b});
	}

	void render(tileEvent e) override;

	void copyState(tilePartial *tp) override {
		tp->id = static_cast<uint8_t>(id);
	}

	plop *getPlop(tileEvent e) override {
		(void)e;
		return nullptr;
	}
	plop *getPlop() override { return nullptr; }
	tileBase *clone() override { return this; }
	void free() override {}
	bool isSingleton() override { return true; }

	void updateNeighbors(tileEvent e);
};

struct tileable : public tile {
	explicit tileable(simple_connecting_sprite tex, bool add = false, const char *tileName = "Tileable")
		: tile(add, tileName), tex_connecting(tex) {}

	simple_connecting_sprite tex_connecting;

	void render(tileEvent e) override;
	tileBase *clone() override { return this; }
};

struct plop : public tileBase {
	plop(sprite *tex, int plop_width = 1, int plop_height = 1, bool placeable = true,
	     const char *plopName = "Building", UtilityNode node = {}, bool allowResize = false, int cost = 0);
	plop();
	~plop() override;

	sizei getRenderArea(tileEvent e) override;
	sizei getDefaultSize() override { return defaultSize; }
	void render(tileEvent e) override;
	tilePartial getDefaultState() override;

	void copyState(tilePartial *tp) override {
		tp->setPlopId(id);
	}

	bool operator==(int i) const { return id == i; }

	plop *getPlop(tileEvent e) override {
		(void)e;
		return this;
	}
	plop *getPlop() override { return this; }
	sizei getSize(tileEvent e) override {
		(void)e;
		return defaultSize;
	}
	bool isSingleton() override { return false; }

	tileBase *clone() override {
		return clone<plop>(this);
	}

	template<typename T>
	tileBase *clone(T *ref) {
		T *c = new T(*ref);
		c->id = 0;
		return registry.addInstance(c);
	}

	bool isSameType(tileComplete tc) override;
	void free() override { delete this; }
	void setSize(tileEvent e) override { size = e.size; }
	virtual bool isPlaceable(tileEvent e);
	void onPlaceEvent(tileEvent e) override;

	int initial_id = 0;
	sizei defaultSize;
	sizei size;
	sprite *tex = nullptr;
	UtilityNode utility;
	BuildingProfile building;
};

struct plop_connecting : public plop {
	explicit plop_connecting(simple_connecting_sprite *tex, bool placeable = true,
	                         const char *plopName = "Connecting", UtilityNode node = {}, bool allowResize = false, int cost = 0)
		: plop(tex, 1, 1, placeable, plopName, std::move(node), allowResize, cost) {}

	tileBase *clone() override {
		return plop::clone<plop_connecting>(this);
	}

	void render(tileEvent e) override;
};

struct traffic_plop : public plop {
	traffic_plop(simple_connecting_sprite *tex, int basic_type, int plop_width = 1, int plop_height = 1,
	             bool placeable = true, const char *plopName = "Road", UtilityNode node = {}, int cost = 0)
		: plop(tex, plop_width, plop_height, placeable, plopName, std::move(node), false, cost) {
		typeId = basic_type;
	}

	bool isSameType(tileComplete tc) override;
	void render(tileEvent e) override;
	tileBase *clone() override {
		return plop::clone<traffic_plop>(this);
	}
	void free() override { delete this; }
};

enum class SelectorToolMode : uint8_t {
	Placeable = 0,
	WaterPipe,
	Bulldoze,
	Query
};

struct selector : public tile {
	selector();
	~selector() override;

	unsigned int ticks = 0;
	tilePartial state;
	tileComplete selected;
	int selectedId = 0;
	SelectorToolMode toolMode = SelectorToolMode::Placeable;
	posi anchorPos{0, 0};
	posi dragOffset{0, 0};

	void reset();
	void set(int i);
	bool selectPrototype(tileBase *proto);
	void setToolMode(SelectorToolMode mode);
	bool isEffectivePipeMode() const;
	bool canResize() const;
	sizei activeToolDefaultSize() const;
	void syncSizeToTool();
	void setLength(sizei p);
	void setSize(tileEvent e) override { setArea(e.size); }
	void setArea(sizei p);
	void setPos(posi p);
	bool resizeBy(int dx, int dy);
	void next() { set(selectedId + 1); }
	void prev() { set(selectedId - 1); }

	void render(draw_target *target);
	void render() { render(immediateTarget ? immediateTarget : mainTarget); }
	void render(tileEvent e) override {
		(void)e;
		render();
	}

private:
	void applyArea(sizei p, bool resetAnchor);
};

struct _dirt_tile : public tile {
	void render(tileEvent e) override;
};

struct _water_pipe_tile : public tileable {
	_water_pipe_tile()
		: tileable(simple_connecting_sprite(&water_pipe_sprite, &water_pipe_con_sprite), false, "Water Pipe") {}

	bool isSameType(tileComplete tc) override {
		return tc.partial != nullptr && tc.partial->hasUnderground(UNDERGROUND_WATER_PIPE);
	}

	void onPlaceEvent(tileEvent e) override {
		if (e.partial)
			e.partial->setUnderground(UNDERGROUND_WATER_PIPE);
	}

	void onDestroyEvent(tileEvent e) override {
		if (e.partial)
			e.partial->clearUnderground(UNDERGROUND_WATER_PIPE);
	}
};

struct zone_tile : public tile {
	ZoneType zoneType;

	zone_tile(ZoneType type, const char *zoneName);

	ZoneType getZoneType() const override { return zoneType; }
	int getBuildCost() const override;
	void copyState(tilePartial *tp) override;
	void render(tileEvent e) override;

	static void renderZoneCell(sizei area, draw_target *target,
	                           ZoneType zt, ZoneDensity zd,
	                           const bool drawEdge[4],
	                           bool hasFacing, int facing,
	                           bool drawLabel);
};

extern ZoneDensity selectedZoneDensity;
void cycleZoneDensity();

extern zone_tile res_zone_tile;
extern zone_tile com_zone_tile;
extern zone_tile ind_zone_tile;

extern plop power_plant_plop;
extern plop power_line_plop;
extern plop water_tower_plop;
extern plop water_well_plop;
extern plop water_pump_large_plop;

extern plop police_station_plop;
extern plop fire_station_plop;
extern plop clinic_plop;
extern plop school_plop;
extern plop park_plop;

extern traffic_plop road_plop;
extern traffic_plop street_plop;
extern plop_connecting pool_plop;

extern plop tall_building_plop;
extern plop building1_plop;
extern plop building2_plop;
extern plop building3_plop;
extern plop building4_plop;

extern tilePartial partially_garbage;

extern _water_pipe_tile water_pipe_tile;
extern tile default_tile;
extern tile grass_tile;
extern tile sand_tile;
extern tile water_tile;
extern _dirt_tile dirt_tile;
extern selector tileSelector;
