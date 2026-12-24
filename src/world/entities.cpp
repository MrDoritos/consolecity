#include "world/entities.h"

#include <algorithm>

#include "world/game.h"

instance_registry registry;
network_provider no_provider;

tileComplete piece::with(tilePartial *partial, plop *pi) const {
	tileComplete tc(parent, partial, size);
	tc.plop_instance = pi;
	return tc;
}

piece tileSelection::getPiece(tileBase *p, posi o) {
	piece newPiece;
	newPiece.parent = p;
	newPiece.size = o.with(p->getDefaultSize());
	return newPiece;
}

std::set<piece> tileSelection::getSelection(sizei size) {
	std::set<piece> selection;
	for (int x = 0; x < size.width; x++) {
		for (int y = 0; y < size.height; y++) {
			posi p(size.x + x, size.y + y);
			tileComplete tc = getComplete(p);
			if (tc.parent)
				selection.insert(getPiece(tc.parent, p));
			if (tc.plop_instance)
				selection.insert(getPiece(static_cast<tileBase *>(tc.plop_instance), tc.plop_instance->size.start()));
		}
	}
	return selection;
}

std::set<piece> tileSelection::fitSelection(sizei size, tileBase *p) {
	std::set<piece> selection;
	if (!p)
		return selection;
	sizei rule = p->getDefaultSize();
	if (rule.width <= 0) rule.width = 1;
	if (rule.height <= 0) rule.height = 1;
	for (int x = 0; x < size.width; x++) {
		for (int y = 0; y < size.height; y++) {
			posi pos = posi(x, y).add(size.start());
			if (x % rule.width == 0 && y % rule.height == 0) {
				selection.insert(getPiece(p, pos));
			}
		}
	}
	return selection;
}

tileBase *instance_registry::addInstance(tileBase *t) {
	if (!t)
		return nullptr;
	if (t->id != 0 && getInstance(t->id) != nullptr) {
		if (logFile)
			fprintf(logFile, "Instance already exists: %i\n", t->id);
		return t;
	}
	t->id = nextId();
	instances.push_back(t);
	instanceById[t->id] = t;
	return t;
}

void instance_registry::removeInstance(tileBase *t) {
	if (!t)
		return;
	auto it = instanceById.find(t->id);
	if (it != instanceById.end() && it->second == t) {
		instanceById.erase(it);
	}
	instances.erase(std::remove(instances.begin(), instances.end(), t), instances.end());
	placeable.erase(std::remove(placeable.begin(), placeable.end(), t), placeable.end());
}

tileBase *instance_registry::getInstance(int instanceId) const {
	auto it = instanceById.find(instanceId);
	if (it != instanceById.end())
		return it->second;
	return nullptr;
}

tileBase *instance_registry::addPlaceable(tileBase *t) {
	placeable.push_back(t);
	return t;
}

tileBase *instance_registry::getPlaceable(int index) const {
	if (index < 0 || index >= static_cast<int>(placeable.size()))
		return nullptr;
	return placeable[index];
}

void tileEventHandler::handle(tileEvent e, bool silent) {
	if ((~e.flags & SILENT) && !silent && logFile)
		fprintf(logFile, "Handling events: %i %i pos: %i %i\n", e.events, e.flags, e.size.x, e.size.y);
	if (e.events & PLACE)
		onPlaceEvent(e);
	if (e.events & DESTROY)
		onDestroyEvent(e);
	if (e.events & UPDATE)
		onUpdateEvent(e);
	if (e.events & RANDOM)
		onRandomEvent(e);
	if (e.events & NETWORK)
		onNetworkEvent(e);
	onEvent(e);
}

void network_value::onNetworkEvent(tileEvent e) {
	if ((~e.flags & SILENT) && logFile) {
		fprintf(logFile, "onNetworkEvent: %i %p %f %f %f %s\n",
		        e.flags, static_cast<void *>(this), supply, demand, stored,
		        consumer ? "consumer" : "producer");
	}
	if (e.flags & TICK) {
		if (consumer)
			stored = (stored - demand < 0) ? 0 : (stored - demand);
		else
			stored = supply;
	}
}

std::vector<network_value *> network_provider::getList() {
	std::vector<network_value *> values;
	network_value *array[8] = {
		water, power, pollution, crime, health, education, traffic, wealth
	};
	for (int i = 0; i < 8; i++) {
		if (array[i] != nullptr)
			values.push_back(array[i]);
	}
	return values;
}

void network_provider::free() {
	for (auto *value : getList()) {
		delete value;
	}
	delete this;
}

network_value *network_provider::getNetwork(tileEvent e) {
	if (e.flags & WATER)
		return water;
	if (e.flags & POWER)
		return power;
	if (e.flags & POLLUTION)
		return pollution;
	if (e.flags & CRIME)
		return crime;
	if (e.flags & HEALTH)
		return health;
	if (e.flags & EDUCATION)
		return education;
	if (e.flags & TRAFFIC)
		return traffic;
	if (e.flags & WEALTH)
		return wealth;
	return nullptr;
}

void network_provider::onNetworkEvent(tileEvent e) {
	for (network_value *value : getList()) {
		value->onNetworkEvent(e);
	}
}

sizei tileBase::getRenderArea(sizei size) {
	posf aspect = posf{getWidth(), getHeight()};
	float ystart = getOffsetY(static_cast<float>(size.x - 1), static_cast<float>(size.y + size.height));

	sizei renderbox;
	renderbox.x = static_cast<int>(getOffsetX(static_cast<float>(size.x), static_cast<float>(size.y)) * aspect.x);
	renderbox.y = static_cast<int>(ystart * aspect.y);
	renderbox.width = static_cast<int>(aspect.x);
	renderbox.height = static_cast<int>(aspect.y);

	return renderbox;
}

void tileBase::getConnections(tileEvent e, bool *con) {
	tileComplete neighbors[4];
	getNeighbors(e, neighbors);
	for (int i = 0; i < 4; i++) {
		con[i] = isSameType(neighbors[i]);
	}
}

void tileBase::getNeighbors(tileEvent e, tileComplete *neighbors) {
	neighbors[0] = getComplete(e.size.north()); // NORTH
	neighbors[1] = getComplete(e.size.east());  // EAST
	neighbors[2] = getComplete(e.size.south()); // SOUTH
	neighbors[3] = getComplete(e.size.west());  // WEST
}

plop *tileBase::getPlop(tileEvent e) {
	if (e.partial && e.partial->isPlop() && e.partial->getPlopId() == id)
		return static_cast<plop *>(registry.getInstance(e.partial->getPlopId()));
	return nullptr;
}

std::vector<tileComplete> tileBase::getTiles(tileEvent e) {
	return game.getTiles(e.size);
}

bool tileBase::stale(tileEvent e) {
	if (e.partial == nullptr)
		return true;

	// If this instance is a plop, validate against the plop ID on the tile
	plop *selfPlop = getPlop();
	if (selfPlop != nullptr) {
		if (!e.partial->isPlop())
			return true;
		if (e.partial->getPlopId() != id)
			return true;
		return e.plop_instance != selfPlop;
	}

	// Base tile validation
	if (e.parent != this)
		return true;
	if (e.partial->id != id)
		return true;

	return false;
}

tile::tile(sprite tex, bool add) : tex(tex) {
	registry.addInstance(this);
	if (add)
		registry.addPlaceable(this);
}

void tile::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	if (!target)
		return;

	unsigned int v = (static_cast<unsigned int>(e.size.x) << 2u | static_cast<unsigned int>(e.size.x));
	v = (static_cast<unsigned int>(e.size.x) ^ (static_cast<unsigned int>(e.size.y) << 1u)) ^
	    (((static_cast<unsigned int>(e.size.x + e.size.y)) ^ 0b11u) >> 0b11u) ^
	    (((static_cast<unsigned int>(e.size.x ^ e.size.y)) ^ 0b11000000u) >> 0b110u);
	bool hflip = false;
	bool vflip = false;
	switch (v % 4) {
		case 0:
			hflip = true;
			break;
		case 1:
			vflip = true;
			break;
		case 2:
			vflip = true;
			hflip = true;
			break;
		default:
			break;
	}

	sizei area = getRenderArea(e);
	int state = (hflip << 1) | vflip;

	if (target->is_retained_mode()) {
		sizei retained_pos = {{0, 0}, area.length()};
		posi weird_offset = {0, area.height - 1};
		sizei weird_size = weird_offset.with(retained_pos.length());
		buffer_target *acceptor = static_cast<buffer_target *>(target);
		retained_target *retained = make_or_get_retained_target(&tex, retained_pos, state);

		if (retained->shouldUpdate()) {
			retained->clear();
			tex.draw(weird_size, retained, hflip, vflip);
			retained->stale = false;
			acceptor->stale = true;
		}

		retained->render = true;

		if (acceptor->shouldUpdate()) {
			acceptor->draw(retained, area.start().sub(weird_offset));
		}
	} else {
		tex.draw(area, target, hflip, vflip);
	}
}

void tile::updateNeighbors(tileEvent e) {
	tileComplete neighbors[4];
	getNeighbors(e, neighbors);
	for (int i = 0; i < 4; i++) {
		if (neighbors[i].parent != nullptr)
			neighbors[i].parent->onUpdateEvent(neighbors[i]);
	}
}

void tileable::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	bool con[4];
	getConnections(e, &con[0]);
	tex_connecting.draw_connections(getRenderArea(e), target, &con[0]);
}

plop::plop(sprite *tex, int plop_width, int plop_height, bool placeable)
	: size(0, 0, plop_width, plop_height), tex(tex), net(nullptr) {
	registry.addInstance(this);
	if (placeable)
		registry.addPlaceable(this);
	initial_id = id;
}

plop::plop()
	: initial_id(0), size(0, 0, 1, 1), tex(nullptr), net(nullptr) {}

plop::~plop() {
	registry.removeInstance(this);
}

sizei plop::getRenderArea(tileEvent e) {
	if (e.plop_instance)
		return tileBase::getRenderArea(e.plop_instance->size);
	return tileBase::getRenderArea(e.size);
}

void plop::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	if (tex == nullptr || e.plop_instance == nullptr || target == nullptr)
		return;

	posi rendererPos = e.size.start();
	sizei plopPos = e.plop_instance->size;
	posi renderingPos = plopPos.start();
	renderingPos.y = plopPos.end().y - 1;

	if (!(rendererPos == renderingPos))
		return;

	tex->draw(tileBase::getRenderArea(plopPos), target);
}

tilePartial plop::getDefaultState() {
	tilePartial tp = tileBase::getDefaultState();
	tp.setPlopId(id);
	return tp;
}

bool plop::isSameType(tileComplete tc) {
	return tc.plop_instance && tc.plop_instance->initial_id == initial_id;
}

bool plop::isPlaceable(tileEvent e) {
	for (auto tileObj : getTiles(e)) {
		if (tileObj.partial && tileObj.partial->isPlop())
			return false;
	}
	return true;
}

void plop::onPlaceEvent(tileEvent e) {
	if ((~e.flags & SILENT) && logFile)
		fprintf(logFile, "plop::onPlaceEvent %p %p %i %i %i\n",
		        static_cast<void *>(this), static_cast<void *>(net), size.x, size.y, id);
}

void plop_connecting::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	if (!e.plop_instance)
		return;
	bool con[4];
	e.plop_instance->getConnections(e, &con[0]);
	static_cast<simple_connecting_sprite *>(tex)->draw_connections(getRenderArea(e), target, &con[0]);
}

bool traffic_plop::isSameType(tileComplete tc) {
	return tc.plop_instance && tc.plop_instance->typeId == typeId;
}

void traffic_plop::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	if (!e.plop_instance)
		return;
	bool con[4];
	e.plop_instance->getConnections(e, &con[0]);
	static_cast<simple_connecting_sprite *>(tex)->draw_connections(getRenderArea(e), target, &con[0]);
}

network_provider_plop::network_provider_plop(sprite *tex, net_t water, net_t power, int plop_width, int plop_height, bool placeable)
	: plop(tex, plop_width, plop_height, placeable), _water(water), _power(power) {
	this->net = new network_provider();
	this->net->water = new network_value(_water);
	this->net->power = new network_value(_power);
}

network_provider_plop::~network_provider_plop() {
	if (net != nullptr) {
		net->free();
		net = nullptr;
	}
}

void network_provider_plop::free() {
	delete this;
}

void network_provider_plop::onPlaceEvent(tileEvent e) {
	if ((~e.flags & SILENT) && logFile)
		fprintf(logFile, "network_provider_plop::onPlaceEvent %p %p %p %i %i %i\n",
		        static_cast<void *>(this), static_cast<void *>(net),
		        static_cast<void *>(net ? net->water : nullptr), size.x, size.y, id);

	if (e.partial && net && net->water && net->water->isSupply())
		e.partial->setUnderground(UNDERGROUND_WATER_PIPE);
}

tileBase *network_provider_plop::clone() {
	auto *p = static_cast<network_provider_plop *>(plop::clone<network_provider_plop>(this));
	p->net = new network_provider();
	p->net->water = new network_value(_water);
	p->net->power = new network_value(_power);
	return p;
}

selector::selector() : selected(nullptr, &state, sizei(0, 0, 1, 1)), selectedId(0) {
	if (registry.getPlaceableCount() > 0)
		set(selectedId);
}

selector::~selector() {
	if (selected.parent != nullptr) {
		selected.parent->free();
		selected.parent = nullptr;
		selected.plop_instance = nullptr;
	}
}

void selector::reset() {
	ticks = 0;
	state = tilePartial();
	selected.size = sizei(0, 0, 1, 1);
	if (registry.getPlaceableCount() > 0)
		set(0);
}

void selector::set(int i) {
	int count = registry.getPlaceableCount();
	if (count <= 0)
		return;

	selectedId = i;
	if (selectedId > count - 1)
		selectedId = 0;
	if (selectedId < 0)
		selectedId = count - 1;

	if (selected.parent != nullptr) {
		selected.parent->free();
		selected.parent = nullptr;
		selected.plop_instance = nullptr;
	}

	tileBase *proto = registry.getPlaceable(selectedId);
	if (!proto)
		return;

	selected.parent = proto->clone();
	selected.plop_instance = selected.parent->getPlop();
	setLength(selected.parent->getSize(selected));
}

void selector::setLength(sizei p) {
	selected.size.width = p.width;
	selected.size.height = p.height;
	setArea(selected.size);
}

void selector::setArea(sizei p) {
	if (p.width < 1) p.width = 1;
	if (p.height < 1) p.height = 1;
	selected.size = p;
	if (selected.parent) {
		selected.parent->setSize(selected);
		selected.parent->copyState(selected.partial);
	}
	graphicsUpdate = true;
}

void selector::setPos(posi p) {
	setArea(sizei{p, selected.size.width, selected.size.height});
}

void selector::render(draw_target *target) {
	if (!target || !selected.parent)
		return;

	draw_target *prevTarget = activeTarget;
	activeTarget = target;

	sizei area = getRenderArea(selected);

	if (ticks++ % 20 > 9) {
		selector_sprite.draw(area, target);
		game.tileAreaLoop(selected.size, [&](posi p) {
			selector_sprite.draw(getRenderArea(getEvent(p.with(1, 1))), target);
		});
	}

	if (waterView) {
		game.tileAreaLoop(selected.size, [&](posi p) {
			water_pipe_sprite.draw(getRenderArea(getEvent(p.with(1, 1))), target);
		});
	} else {
		std::set<piece> selection = tileSelection::fitSelection(selected.size, selected.parent);
		for (const piece &p : selection) {
			if (selected.plop_instance) {
				sizei savedSize = selected.plop_instance->size;
				selected.plop_instance->size = p.size;
				posi renderTile = p.size.start();
				renderTile.y = p.size.end().y - 1;
				piece renderPiece(p.parent, renderTile.with(1, 1));
				p.parent->render(renderPiece.with(selected.partial, selected.plop_instance));
				selected.plop_instance->size = savedSize;
			} else {
				p.parent->render(p.with(selected.partial, nullptr));
			}
		}
	}

	activeTarget = prevTarget;
}

network_value *getNetwork(tileEvent e, int type) {
	network_provider *a = nullptr;
	network_value *b = nullptr;

	if (e.parent != nullptr) {
		a = e.parent->getNetworkProvider(e);
		if (a != nullptr) {
			b = a->getNetwork(e.with(0, type));
			if (b != nullptr)
				return b;
		}
	}

	if (e.plop_instance != nullptr) {
		a = e.plop_instance->getNetworkProvider(e);
		if (a != nullptr) {
			b = a->getNetwork(e.with(0, type));
			if ((~e.flags & SILENT) && logFile)
				fprintf(logFile, "getNetwork %i %i %p %p %p\n",
				        e.size.x, e.size.y,
				        static_cast<void *>(e.parent),
				        static_cast<void *>(e.plop_instance),
				        static_cast<void *>(b));
			if (b != nullptr)
				return b;
		}
	}

	return nullptr;
}

void _dirt_tile::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	sizei area = getRenderArea(e);
	if (e.plop_instance) {
		network_value *water = getNetwork(e.with(0, SILENT), WATER);
		if (water && water->isSupply())
			wet_plop_sprite.draw(area, target);
		else
			dry_plop_sprite.draw(area, target);
	} else {
		if (e.partial && e.partial->hasWater())
			wet_dirt_sprite.draw(area, target);
		else
			dry_dirt_sprite.draw(area, target);
	}
}

network_provider_plop water_tower_plop(&water_tower_sprite, 1200.0f, -100.0f, 1, 1, true);
network_provider_plop water_well_plop(&water_well_sprite, 500.0f, -50.0f, 1, 1, true);
network_provider_plop water_pump_large_plop(&large_water_pump_sprite, 24000.0f, -400.0f, 2, 1, true);

traffic_plop road_plop(&road_con_tex_sprite, 1);
traffic_plop street_plop(&street_con_tex_sprite, 1);
plop_connecting pool_plop(&pool_con_tex_sprite);

network_provider_plop tall_building_plop(&tall_building_sprite, -800.0f, -400.0f, 1, 1, true);
network_provider_plop building1_plop(&building1_sprite, -400.0f, 200.0f, 1, 1, true);
plop building2_plop(&building2_sprite, 2, 1);
plop building3_plop(&building3_sprite, 2, 2);
plop building4_plop(&building4_sprite, 1, 1);

tilePartial partially_garbage;

_water_pipe_tile water_pipe_tile;
tile default_tile;
tile grass_tile(sprite(1, 1, 1, 1), true);
tile sand_tile(sprite(4, 2, 1, 1), true);
tile water_tile(sprite(1, 3, 1, 1), true);
_dirt_tile dirt_tile;
selector tileSelector;
