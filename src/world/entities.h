#pragma once

#include <cstdio>
#include <set>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "math/geometry.h"
#include "render/sprite.h"
#include "world/tile_data.h"

struct plop;
struct tile;
struct tileBase;
struct tileEvent;
struct tileComplete;
struct _dirt_tile;
struct _water_pipe_tile;
struct selector;
struct network_provider_plop;
struct traffic_plop;
struct plop_connecting;

extern FILE *logFile;
extern bool waterView;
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
	virtual void onNetworkEvent(tileEvent e) { (void)e; }
};

struct network_value {
	network_value() : supply(0), stored(0), demand(0), consumer(false) {}

	explicit network_value(net_t network_val) : network_value() {
		if (network_val > 0) {
			supply = stored = network_val;
			consumer = false;
		} else {
			demand = -network_val;
			stored = 0;
			consumer = true;
		}
	}

	network_value(net_t supply, net_t demand)
		: supply(supply), stored(0), demand(demand), consumer(demand > 0 && supply <= 0) {}

	virtual ~network_value() = default;

	// Demand for network
	virtual net_t getDemand() const {
		return consumer ? (demand - stored) : demand;
	}
	// Supply for network
	virtual net_t getSupply() const {
		return consumer ? 0 : stored;
	}
	virtual net_t getStored() const {
		return stored;
	}

	// Consumes up to getDemand() from amount, returns unconsumed leftover
	virtual net_t give(net_t amount) {
		if (amount <= 0)
			return 0;
		net_t need = getDemand();
		if (amount >= need) {
			stored += need;
			return amount - need;
		}
		stored += amount;
		return 0;
	}

	// Removes up to amount from supply, returns amount actually taken
	virtual net_t take(net_t amount) {
		if (amount <= 0)
			return 0;
		net_t have = getSupply();
		if (amount > have) {
			stored = 0;
			return have;
		}
		stored -= amount;
		return amount;
	}

	virtual bool isSupply() const { return !consumer; }
	virtual bool isDemand() const { return consumer; }
	virtual bool isSaturated() const { return getSupply() == getDemand(); }

	virtual void onNetworkEvent(tileEvent e);

private:
	net_t supply;
	net_t stored;
	net_t demand;
	bool consumer;
};

struct network_provider {
	float efficiency = 1.0f; // 0-1
	float funding = 1.0f;
	float monthlyCost = 0.0f;

	network_value *water = nullptr;
	network_value *power = nullptr;
	network_value *pollution = nullptr;
	network_value *crime = nullptr;
	network_value *health = nullptr;
	network_value *education = nullptr;
	network_value *traffic = nullptr;
	network_value *wealth = nullptr;

	virtual ~network_provider() = default;
	virtual std::vector<network_value *> getList();
	virtual void free();
	virtual network_value *getNetwork(tileEvent e);
	virtual void onNetworkEvent(tileEvent e);
};

extern network_provider no_provider;

struct tileBase : public tileEventHandler {
	int id = 0;
	int typeId = 0;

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

	virtual network_provider *getNetworkProvider(tileEvent e) {
		(void)e;
		return nullptr;
	}
	void onNetworkEvent(tileEvent e) override {
		network_provider *net = getNetworkProvider(e);
		if (net != nullptr)
			net->onNetworkEvent(e);
	}

	virtual plop *getPlop(tileEvent e);
	virtual plop *getPlop() { return nullptr; }
	virtual std::vector<tileComplete> getTiles(tileEvent e);
	virtual bool stale(tileEvent e);
};

struct tile : public tileBase {
	sprite tex;

	explicit tile(bool add = false) : tile(sprite(0, 0, 1, 1), add) {}
	tile(sprite tex, bool add = false);
	tile(int t0, int t1, int t2, int t3, bool skip = false)
		: tile(sprite(t0, t1, t2 - t0, t3 - t1), !skip) {}

	void setAtlas(int a, int b, int c, int d) {
		tex.setAtlas({a, b, c - a, d - b});
	}

	void render(tileEvent e) override;

	void copyState(tilePartial *tp) override {
		tp->id = static_cast<uint8_t>(id);
	}

	network_provider *getNetworkProvider(tileEvent e) override {
		(void)e;
		return nullptr;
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
	explicit tileable(simple_connecting_sprite tex, bool add = false)
		: tile(add), tex_connecting(tex) {}

	simple_connecting_sprite tex_connecting;

	void render(tileEvent e) override;
	tileBase *clone() override { return this; }
};

struct plop : public tileBase {
	plop(sprite *tex, int plop_width = 1, int plop_height = 1, bool placeable = true);
	plop();
	~plop() override;

	sizei getRenderArea(tileEvent e) override;
	sizei getDefaultSize() override { return size; }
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
		return size;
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

	network_provider *getNetworkProvider(tileEvent e) override {
		(void)e;
		return net;
	}
	void onNetworkEvent(tileEvent e) override {
		if (net != nullptr)
			net->onNetworkEvent(e);
	}
	void onPlaceEvent(tileEvent e) override;

	int initial_id = 0;
	sizei size;
	sprite *tex = nullptr;
	network_provider *net = nullptr;
};

struct plop_connecting : public plop {
	explicit plop_connecting(simple_connecting_sprite *tex, bool placeable = true)
		: plop(tex, 1, 1, placeable) {}

	tileBase *clone() override {
		return plop::clone<plop_connecting>(this);
	}

	void render(tileEvent e) override;
};

struct traffic_plop : public plop {
	traffic_plop(simple_connecting_sprite *tex, int basic_type, int plop_width = 1, int plop_height = 1, bool placeable = true)
		: plop(tex, plop_width, plop_height, placeable) {
		typeId = basic_type;
	}

	bool isSameType(tileComplete tc) override;
	void render(tileEvent e) override;
	tileBase *clone() override {
		return plop::clone<traffic_plop>(this);
	}
	void free() override { delete this; }
};

struct network_provider_plop : public plop {
	network_provider_plop(sprite *tex, net_t water, net_t power, int plop_width = 1, int plop_height = 1, bool placeable = false);
	~network_provider_plop() override;

	void free() override;
	void onPlaceEvent(tileEvent e) override;
	network_provider *getNetworkProvider(tileEvent e) override {
		(void)e;
		return net;
	}
	void onNetworkEvent(tileEvent e) override {
		plop::onNetworkEvent(e);
	}
	tileBase *clone() override;

	net_t _water = 0;
	net_t _power = 0;
};

struct selector : public tile {
	selector();
	~selector() override;

	unsigned int ticks = 0;
	tilePartial state;
	tileComplete selected;
	int selectedId = 0;

	void reset();
	void set(int i);
	void setLength(sizei p);
	void setSize(tileEvent e) override { setArea(e.size); }
	void setArea(sizei p);
	void setPos(posi p);
	void next() { set(selectedId + 1); }
	void prev() { set(selectedId - 1); }

	void render(draw_target *target);
	void render() { render(immediateTarget ? immediateTarget : mainTarget); }
	void render(tileEvent e) override {
		(void)e;
		render();
	}
};

network_value *getNetwork(tileEvent e, int type);

struct _dirt_tile : public tile {
	void render(tileEvent e) override;
};

struct _water_pipe_tile : public tileable {
	_water_pipe_tile() : tileable(simple_connecting_sprite(&water_pipe_sprite, &water_pipe_con_sprite)) {}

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

extern network_provider_plop water_tower_plop;
extern network_provider_plop water_well_plop;
extern network_provider_plop water_pump_large_plop;

extern traffic_plop road_plop;
extern traffic_plop street_plop;
extern plop_connecting pool_plop;

extern network_provider_plop tall_building_plop;
extern network_provider_plop building1_plop;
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
