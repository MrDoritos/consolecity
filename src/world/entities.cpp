#include "world/entities.h"

#include <algorithm>
#include <utility>

#include "render/camera.h"
#include "world/game.h"

instance_registry registry;

namespace {

UtilityNode makePowerPlantNode() {
	UtilityNode node;
	node.port(UtilityType::Power) = ResourcePort::Producer(3000.0f, 500.0f);
	node.conductsPower = true;
	node.monthlyCost = 150.0f;
	node.emitters.push_back({ServiceType::Pollution, 0.45f, 7.0f});
	node.emitters.push_back({ServiceType::LandValue, -0.25f, 6.0f});
	return node;
}

UtilityNode makePowerLineNode() {
	UtilityNode node;
	node.conductsPower = true;
	node.powerTransmitRadius = 5;
	node.monthlyCost = 1.0f;
	return node;
}

UtilityNode makeWaterTowerNode() {
	UtilityNode node;
	node.port(UtilityType::Water) = ResourcePort::Producer(1200.0f, 1200.0f);
	node.port(UtilityType::Power) = ResourcePort::Consumer(100.0f, 50.0f, 20.0f);
	node.conductsPower = true;
	node.requiresPowerForWater = true;
	node.monthlyCost = 20.0f;
	return node;
}

UtilityNode makeWaterWellNode() {
	UtilityNode node;
	node.port(UtilityType::Water) = ResourcePort::Producer(500.0f, 250.0f);
	node.conductsPower = true;
	node.requiresPowerForWater = false; // Rural off-grid fallback
	node.monthlyCost = 5.0f;
	node.emitters.push_back({ServiceType::LandValue, 0.08f, 3.0f});
	return node;
}

UtilityNode makeLargeWaterPumpNode() {
	UtilityNode node;
	node.port(UtilityType::Water) = ResourcePort::Producer(24000.0f, 4000.0f);
	node.port(UtilityType::Power) = ResourcePort::Consumer(400.0f, 200.0f, 50.0f);
	node.conductsPower = true;
	node.requiresPowerForWater = true;
	node.monthlyCost = 90.0f;
	node.emitters.push_back({ServiceType::Pollution, 0.10f, 3.0f});
	return node;
}

UtilityNode makeRoadNode() {
	UtilityNode node;
	node.emitters.push_back({ServiceType::Pollution, 0.03f, 2.0f});
	return node;
}

UtilityNode makePoolNode() {
	UtilityNode node;
	node.emitters.push_back({ServiceType::LandValue, 0.20f, 4.0f});
	node.emitters.push_back({ServiceType::Health, 0.10f, 4.0f});
	return node;
}

UtilityNode makeBuildingNode(float waterDemand, float powerDemand, float landValBoost = 0.05f) {
	UtilityNode node;
	node.port(UtilityType::Water) = ResourcePort::Consumer(waterDemand, waterDemand * 0.5f, waterDemand * 0.1f);
	node.port(UtilityType::Power) = ResourcePort::Consumer(powerDemand, powerDemand * 0.5f, powerDemand * 0.1f);
	node.conductsPower = true;
	node.requiresRoad = true;
	node.emitters.push_back({ServiceType::LandValue, landValBoost, 3.0f});
	return node;
}

} // namespace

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

	if (!p->isResizable()) {
		selection.insert(getPiece(p, size.start()));
		return selection;
	}

	for (int x = 0; x + rule.width <= size.width; x += rule.width) {
		for (int y = 0; y + rule.height <= size.height; y += rule.height) {
			posi pos = posi(x, y).add(size.start());
			selection.insert(getPiece(p, pos));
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
	onEvent(e);
}

sizei tileBase::getRenderArea(sizei size) {
	return mainCamera.getTileRenderArea(size);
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

	plop *selfPlop = getPlop();
	if (selfPlop != nullptr) {
		if (!e.partial->isPlop())
			return true;
		if (e.partial->getPlopId() != id)
			return true;
		return e.plop_instance != selfPlop;
	}

	if (e.parent != this)
		return true;
	if (e.partial->id != id)
		return true;

	return false;
}

tile::tile(sprite tex, bool add, const char *tileName) : tex(tex) {
	name = tileName;
	resizable = add; // Terrain tiles (grass, sand, water) allow bulk area placement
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

plop::plop(sprite *tex, int plop_width, int plop_height, bool placeable,
           const char *plopName, UtilityNode node, bool allowResize)
	: defaultSize(0, 0, plop_width, plop_height),
	  size(0, 0, plop_width, plop_height),
	  tex(tex),
	  utility(std::move(node)) {
	name = plopName;
	resizable = allowResize;
	registry.addInstance(this);
	if (placeable)
		registry.addPlaceable(this);
	initial_id = id;
}

plop::plop()
	: initial_id(0), defaultSize(0, 0, 1, 1), size(0, 0, 1, 1), tex(nullptr), utility() {}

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
		fprintf(logFile, "plop::onPlaceEvent %s %p %i %i %i\n",
		        name, static_cast<void *>(this), size.x, size.y, id);

	if (utility.producesWater()) {
		for (tilePartial *tp : game.getPartials(size)) {
			if (tp != nullptr)
				tp->setUnderground(UNDERGROUND_WATER_PIPE);
		}
	}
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

selector::selector() : selected(nullptr, &state, sizei(0, 0, 1, 1)), selectedId(0) {
	name = "Selector";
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

bool selector::canResize() const {
	// Underground pipes are placed individually; only terrain, pools, and future zones allow bulk resize
	if (overlayView == OverlayView::Water)
		return false;
	return selected.parent != nullptr && selected.parent->isResizable();
}

sizei selector::activeToolDefaultSize() const {
	if (overlayView == OverlayView::Water)
		return sizei(0, 0, 1, 1);
	if (selected.parent != nullptr)
		return selected.parent->getDefaultSize();
	return sizei(0, 0, 1, 1);
}

void selector::syncSizeToTool() {
	sizei def = activeToolDefaultSize();
	setArea(sizei{selected.size.start(), def.width, def.height});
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
	setLength(activeToolDefaultSize());
}

void selector::setLength(sizei p) {
	selected.size.width = p.width;
	selected.size.height = p.height;
	setArea(selected.size);
}

void selector::setArea(sizei p) {
	sizei def = activeToolDefaultSize();
	if (!canResize()) {
		p.width = def.width;
		p.height = def.height;
	} else {
		if (p.width < def.width) p.width = def.width;
		if (p.height < def.height) p.height = def.height;
	}

	sizei map = game.getMapSize();
	if (map.width > 0 && map.height > 0) {
		int maxW = std::max(1, map.width);
		int maxH = std::max(1, map.height);
		p.width = std::clamp(p.width, 1, maxW);
		p.height = std::clamp(p.height, 1, maxH);
		p.x = std::clamp(p.x, 0, std::max(0, map.width - p.width));
		p.y = std::clamp(p.y, 0, std::max(0, map.height - p.height));
	}

	selected.size = p;
	if (selected.parent) {
		if (selected.plop_instance) {
			// Keep preview plop anchored to its immutable defaultSize (never stretch a fixed plop!)
			selected.plop_instance->size = selected.size.start().with(selected.plop_instance->defaultSize);
		}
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

	if (ticks++ % 20 > 9) {
		game.tileAreaLoop(selected.size, [&](posi p) {
			selector_sprite.draw(getRenderArea(getEvent(p.with(1, 1))), target);
		});
	}

	if (overlayView == OverlayView::Water) {
		posi p = selected.size.start();
		if (game.isInBounds(p)) {
			water_pipe_sprite.draw(getRenderArea(getEvent(p.with(1, 1))), target);
		}
	} else {
		std::set<piece> selection = tileSelection::fitSelection(selected.size, selected.parent);
		// Render pieces back-to-front (x descending, y ascending) so bulk previews layer cleanly
		std::vector<piece> ordered(selection.begin(), selection.end());
		std::sort(ordered.begin(), ordered.end(), [](const piece &a, const piece &b) {
			if (a.size.x != b.size.x)
				return a.size.x > b.size.x;
			return a.size.y < b.size.y;
		});

		for (const piece &p : ordered) {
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

void _dirt_tile::render(tileEvent e) {
	draw_target *target = activeTarget ? activeTarget : mainTarget;
	sizei area = getRenderArea(e);
	if (e.plop_instance) {
		if (e.plop_instance->utility.producesWater())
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

plop power_plant_plop(&power_plant_sprite, 2, 2, true, "Power Plant", makePowerPlantNode());
plop power_line_plop(&power_line_sprite, 1, 1, true, "Power Line", makePowerLineNode());
plop water_tower_plop(&water_tower_sprite, 1, 1, true, "Water Tower", makeWaterTowerNode());
plop water_well_plop(&water_well_sprite, 1, 1, true, "Water Well", makeWaterWellNode());
plop water_pump_large_plop(&large_water_pump_sprite, 2, 1, true, "Large Water Pump", makeLargeWaterPumpNode());

traffic_plop road_plop(&road_con_tex_sprite, 1, 1, 1, true, "Road", makeRoadNode());
traffic_plop street_plop(&street_con_tex_sprite, 1, 1, 1, true, "Street", makeRoadNode());
plop_connecting pool_plop(&pool_con_tex_sprite, true, "Pool", makePoolNode(), true);

plop tall_building_plop(&tall_building_sprite, 1, 1, true, "Tall Building", makeBuildingNode(800.0f, 400.0f, 0.08f));
plop building1_plop(&building1_sprite, 1, 1, true, "Small Building", makeBuildingNode(400.0f, 200.0f, 0.05f));
plop building2_plop(&building2_sprite, 2, 1, true, "Wide Building", makeBuildingNode(300.0f, 150.0f, 0.05f));
plop building3_plop(&building3_sprite, 2, 2, true, "Large Building", makeBuildingNode(600.0f, 350.0f, 0.08f));
plop building4_plop(&building4_sprite, 1, 1, true, "Mid Building", makeBuildingNode(200.0f, 100.0f, 0.05f));

tilePartial partially_garbage;

_water_pipe_tile water_pipe_tile;
tile default_tile(false, "Default");
tile grass_tile(sprite(1, 1, 1, 1), true, "Grass");
tile sand_tile(sprite(4, 2, 1, 1), true, "Sand");
tile water_tile(sprite(1, 3, 1, 1), true, "Water");
_dirt_tile dirt_tile;
selector tileSelector;
