#include "world/save_load.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_set>

#include "render/camera.h"
#include "sim/economy.h"
#include "sim/simulation.h"
#include "sim/zone_growth.h"
#include "world/entities.h"
#include "world/game.h"
#include "world/zoning.h"

namespace {

struct PlopKeyEntry {
	const char *key;
	plop *proto;
};

const PlopKeyEntry *getPlopKeyTable(size_t &count) {
	static const PlopKeyEntry table[] = {
		{"power_plant", &power_plant_plop},
		{"power_line", &power_line_plop},
		{"water_tower", &water_tower_plop},
		{"water_well", &water_well_plop},
		{"water_pump_large", &water_pump_large_plop},
		{"police_station", &police_station_plop},
		{"fire_station", &fire_station_plop},
		{"clinic", &clinic_plop},
		{"school", &school_plop},
		{"park", &park_plop},
		{"road", &road_plop},
		{"street", &street_plop},
		{"pool", &pool_plop},
		{"tall_building", &tall_building_plop},
		{"building1", &building1_plop},
		{"building2", &building2_plop},
		{"building3", &building3_plop},
		{"building4", &building4_plop},
	};
	count = sizeof(table) / sizeof(table[0]);
	return table;
}

std::string trim(const std::string &s) {
	size_t start = 0;
	while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
		start++;
	size_t end = s.size();
	while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
		end--;
	return s.substr(start, end - start);
}

char zoneTypeToChar(ZoneType zt) {
	switch (zt) {
		case ZoneType::Residential: return 'R';
		case ZoneType::Commercial: return 'C';
		case ZoneType::Industrial: return 'I';
		case ZoneType::None: break;
	}
	return 'N';
}

bool charToZoneType(char c, ZoneType &out) {
	switch (c) {
		case 'R': out = ZoneType::Residential; return true;
		case 'C': out = ZoneType::Commercial; return true;
		case 'I': out = ZoneType::Industrial; return true;
		default: return false;
	}
}

char terrainCharForTile(const tilePartial &tp) {
	if (tp.id == static_cast<uint8_t>(sand_tile.id))
		return 's';
	if (tp.id == static_cast<uint8_t>(water_tile.id))
		return 'w';
	return 'g';
}

std::string encodeTileToken(const tilePartial &tp) {
	std::string tok;
	tok.reserve(5);
	tok.push_back(terrainCharForTile(tp));
	if (tp.hasZone()) {
		tok.push_back(zoneTypeToChar(tp.getZoneType()));
		tok.push_back(static_cast<char>('0' + static_cast<int>(tp.getZoneDensity())));
	}
	if (tp.hasUnderground(UNDERGROUND_WATER_PIPE))
		tok.push_back('p');
	if (tp.hasUnderground(UNDERGROUND_SUBWAY))
		tok.push_back('u');
	return tok;
}

struct ParsedTile {
	char terrain = 'g';
	ZoneType zoneType = ZoneType::None;
	ZoneDensity zoneDensity = ZoneDensity::Low;
	bool hasPipe = false;
	bool hasSubway = false;
};

bool decodeTileToken(const std::string &tok, ParsedTile &out) {
	if (tok.empty())
		return false;
	out = ParsedTile{};
	size_t i = 0;
	char tc = tok[i++];
	if (tc != 'g' && tc != 's' && tc != 'w')
		return false;
	out.terrain = tc;

	while (i < tok.size()) {
		char c = tok[i++];
		if (c == 'R' || c == 'C' || c == 'I') {
			ZoneType zt = ZoneType::None;
			if (!charToZoneType(c, zt))
				return false;
			out.zoneType = zt;
			if (i < tok.size() && tok[i] >= '0' && tok[i] <= '2') {
				out.zoneDensity = static_cast<ZoneDensity>(tok[i] - '0');
				i++;
			}
		} else if (c == 'p') {
			out.hasPipe = true;
		} else if (c == 'u') {
			out.hasSubway = true;
		} else {
			// Ignore unknown future modifier suffixes gracefully
		}
	}
	return true;
}

struct ParsedPlopRecord {
	bool isZoned = false;
	std::string key;
	ZoneType zoneType = ZoneType::None;
	ZoneDensity zoneDensity = ZoneDensity::Low;
	uint8_t level = 1;
	int x = 0, y = 0, w = 1, h = 1;
	float powerStorage = 0.0f;
	float waterStorage = 0.0f;

	bool underConstruction = false;
	float constructionProgress = 0.0f;
	bool abandoned = false;
	int outageMonths = 0;
	int occupants = 0;
	float offGridTolerance = 0.15f;
	std::array<float, 3> wealthDist = {0.50f, 0.35f, 0.15f};
	std::array<float, 3> spendingDist = {0.20f, 0.60f, 0.20f};
	std::array<float, 4> firmMix = {0.35f, 0.35f, 0.15f, 0.15f};
	float cashReserves = 100.0f;
};

struct ParsedCity {
	int formatVersion = 0;
	int width = 0;
	int height = 0;

	bool hasClock = false;
	int year = 1, month = 1, day = 1, totalMonths = 1;
	bool paused = false;
	int speed = 0;

	bool hasCamera = false;
	float camTargetX = 0.0f, camTargetY = 0.0f, camZoom = 10.0f;

	bool hasEconomy = false;
	int econMode = 0;
	double treasury = 25000.0;
	float taxRes = 0.07f, taxCom = 0.07f, taxInd = 0.07f;
	std::array<float, EconomyState::kDeptCount> funding{};
	bool bankrupt = false;
	int bailouts = 0;
	std::vector<BondLoan> loans;

	std::vector<std::vector<ParsedTile>> rows;
	std::vector<ParsedPlopRecord> plops;

	ParsedCity() {
		funding.fill(1.0f);
	}
};

std::vector<std::string> splitBy(const std::string &s, char delim) {
	std::vector<std::string> parts;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, delim)) {
		parts.push_back(item);
	}
	return parts;
}

} // namespace

const char *plopSaveKey(const plop *p) {
	if (!p)
		return nullptr;
	size_t count = 0;
	const PlopKeyEntry *table = getPlopKeyTable(count);
	for (size_t i = 0; i < count; i++) {
		plop *proto = table[i].proto;
		if (p->initial_id == proto->id || p->id == proto->id)
			return table[i].key;
	}
	return nullptr;
}

plop *findPlopPrototypeByKey(const std::string &key) {
	size_t count = 0;
	const PlopKeyEntry *table = getPlopKeyTable(count);
	for (size_t i = 0; i < count; i++) {
		if (key == table[i].key)
			return table[i].proto;
	}
	return nullptr;
}

SaveLoadResult saveCityToStream(std::ostream &out) {
	if (!tileMap || tileMapWidth <= 0 || tileMapHeight <= 0)
		return {false, "No active city map to save"};

	out << std::setprecision(9);
	out << "# ConsoleCity Save File\n";
	out << "format_version=" << kCitySaveFormatVersion << "\n\n";

	out << "[meta]\n";
	out << "width=" << tileMapWidth << "\n";
	out << "height=" << tileMapHeight << "\n\n";

	const SimClock &clk = simulation.clock;
	out << "[clock]\n";
	out << "year=" << clk.year << "\n";
	out << "month=" << clk.month << "\n";
	out << "day=" << clk.day << "\n";
	out << "total_months=" << clk.totalMonths << "\n";
	out << "paused=" << (clk.paused ? 1 : 0) << "\n";
	out << "speed=" << static_cast<int>(clk.speed) << "\n\n";

	out << "[camera]\n";
	out << "target_x=" << mainCamera.target.x << "\n";
	out << "target_y=" << mainCamera.target.y << "\n";
	out << "zoom=" << mainCamera.zoom << "\n\n";

	const EconomyState &econ = simulation.economy;
	out << "[economy]\n";
	out << "mode=" << static_cast<int>(econ.mode) << "\n";
	out << "treasury=" << econ.treasury << "\n";
	out << "tax_res=" << econ.taxRateRes << "\n";
	out << "tax_com=" << econ.taxRateCom << "\n";
	out << "tax_ind=" << econ.taxRateInd << "\n";
	out << "funding=";
	for (size_t i = 0; i < EconomyState::kDeptCount; i++) {
		if (i > 0) out << ",";
		out << econ.deptFunding[i];
	}
	out << "\n";
	out << "bankrupt=" << (econ.bankrupt ? 1 : 0) << "\n";
	out << "bailouts=" << econ.bailoutsUsed << "\n";
	for (const BondLoan &loan : econ.loans) {
		out << "loan=" << loan.principal << "," << loan.remaining << ","
		    << loan.monthlyInterestRate << "," << loan.monthsRemaining << "\n";
	}
	out << "\n";

	out << "[tiles]\n";
	for (int y = 0; y < tileMapHeight; y++) {
		int runCount = 0;
		std::string runToken;
		bool firstOnRow = true;

		auto flushRun = [&]() {
			if (runCount <= 0)
				return;
			if (!firstOnRow)
				out << ' ';
			out << runToken;
			if (runCount > 1)
				out << '*' << runCount;
			firstOnRow = false;
			runCount = 0;
		};

		for (int x = 0; x < tileMapWidth; x++) {
			std::string tok = encodeTileToken(tileMap[y * tileMapWidth + x]);
			if (runCount == 0) {
				runToken = std::move(tok);
				runCount = 1;
			} else if (tok == runToken) {
				runCount++;
			} else {
				flushRun();
				runToken = std::move(tok);
				runCount = 1;
			}
		}
		flushRun();
		out << "\n";
	}
	out << "\n";

	// Collect deduplicated plops sorted deterministically by (y, x)
	std::unordered_set<int> seenIds;
	std::vector<const plop *> plops;
	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		if (!tileMap[i].isPlop())
			continue;
		int pid = tileMap[i].getPlopId();
		if (!seenIds.insert(pid).second)
			continue;
		tileBase *tb = registry.getInstance(pid);
		if (tb && !tb->isSingleton()) {
			const plop *pl = tb->getPlop();
			if (pl)
				plops.push_back(pl);
		}
	}

	std::sort(plops.begin(), plops.end(), [](const plop *a, const plop *b) {
		if (a->size.y != b->size.y)
			return a->size.y < b->size.y;
		if (a->size.x != b->size.x)
			return a->size.x < b->size.x;
		return a->id < b->id;
	});

	out << "[plops]\n";
	for (const plop *pl : plops) {
		const BuildingProfile &bp = pl->building;
		if (bp.isZonedBuilding()) {
			out << "zoned "
			    << zoneTypeToChar(bp.zoneType) << ' '
			    << static_cast<int>(bp.density) << ' '
			    << static_cast<int>(bp.level) << ' '
			    << pl->size.x << ' ' << pl->size.y << ' '
			    << pl->size.width << ' ' << pl->size.height << ' '
			    << (bp.underConstruction ? 1 : 0) << ' '
			    << bp.constructionProgress << ' '
			    << (bp.abandoned ? 1 : 0) << ' '
			    << bp.outageMonths << ' '
			    << bp.occupants << ' '
			    << bp.offGridTolerance << ' '
			    << bp.wealthDist[0] << ' ' << bp.wealthDist[1] << ' ' << bp.wealthDist[2] << ' '
			    << bp.spendingDist[0] << ' ' << bp.spendingDist[1] << ' ' << bp.spendingDist[2] << ' '
			    << bp.firmMix[0] << ' ' << bp.firmMix[1] << ' ' << bp.firmMix[2] << ' ' << bp.firmMix[3] << ' '
			    << bp.cashReserves << "\n";
		} else {
			const char *key = plopSaveKey(pl);
			if (!key)
				continue;
			float pwrStorage = pl->utility.ports[static_cast<size_t>(UtilityType::Power)].storage;
			float wtrStorage = pl->utility.ports[static_cast<size_t>(UtilityType::Water)].storage;
			out << "plop " << key << ' '
			    << pl->size.x << ' ' << pl->size.y << ' '
			    << pl->size.width << ' ' << pl->size.height << ' '
			    << pwrStorage << ' ' << wtrStorage << "\n";
		}
	}

	if (!out.good())
		return {false, "Stream write error while saving city"};
	return {true, "City saved"};
}

SaveLoadResult loadCityFromStream(std::istream &in) {
	ParsedCity parsed;
	std::string section;
	std::string rawLine;

	auto parseDouble = [](const std::string &v, double &out) -> bool {
		try {
			size_t idx = 0;
			out = std::stod(v, &idx);
			return idx > 0;
		} catch (...) {
			return false;
		}
	};
	auto parseInt = [](const std::string &v, int &out) -> bool {
		try {
			size_t idx = 0;
			out = std::stoi(v, &idx);
			return idx > 0;
		} catch (...) {
			return false;
		}
	};

	while (std::getline(in, rawLine)) {
		std::string line = trim(rawLine);
		if (line.empty() || line[0] == '#')
			continue;

		if (line.front() == '[' && line.back() == ']') {
			section = line.substr(1, line.size() - 2);
			continue;
		}

		if (section == "tiles") {
			std::vector<ParsedTile> row;
			std::istringstream rss(line);
			std::string item;
			while (rss >> item) {
				std::string tok = item;
				int repeat = 1;
				size_t star = item.find('*');
				if (star != std::string::npos) {
					tok = item.substr(0, star);
					if (!parseInt(item.substr(star + 1), repeat) || repeat <= 0 || repeat > 4096)
						return {false, "Invalid RLE count in [tiles]"};
				}
				ParsedTile pt;
				if (!decodeTileToken(tok, pt))
					return {false, "Invalid tile token in [tiles]: " + tok};
				for (int r = 0; r < repeat; r++)
					row.push_back(pt);
			}
			parsed.rows.push_back(std::move(row));
			continue;
		}

		if (section == "plops") {
			std::istringstream pss(line);
			std::string kind;
			pss >> kind;
			if (kind == "plop") {
				ParsedPlopRecord rec;
				rec.isZoned = false;
				if (!(pss >> rec.key >> rec.x >> rec.y >> rec.w >> rec.h))
					return {false, "Malformed plop record in [plops]"};
				if (!(pss >> rec.powerStorage >> rec.waterStorage)) {
					rec.powerStorage = 0.0f;
					rec.waterStorage = 0.0f;
				}
				if (rec.w < 1 || rec.h < 1)
					return {false, "Invalid plop size in [plops]"};
				parsed.plops.push_back(std::move(rec));
			} else if (kind == "zoned") {
				ParsedPlopRecord rec;
				rec.isZoned = true;
				char zc = 'R';
				int zdInt = 0, lvlInt = 1, ucInt = 0, abInt = 0;
				if (!(pss >> zc >> zdInt >> lvlInt >> rec.x >> rec.y >> rec.w >> rec.h
				          >> ucInt >> rec.constructionProgress >> abInt >> rec.outageMonths
				          >> rec.occupants >> rec.offGridTolerance
				          >> rec.wealthDist[0] >> rec.wealthDist[1] >> rec.wealthDist[2]
				          >> rec.spendingDist[0] >> rec.spendingDist[1] >> rec.spendingDist[2]
				          >> rec.firmMix[0] >> rec.firmMix[1] >> rec.firmMix[2] >> rec.firmMix[3]
				          >> rec.cashReserves)) {
					return {false, "Malformed zoned building record in [plops]"};
				}
				if (!charToZoneType(zc, rec.zoneType))
					return {false, "Invalid zone type in [plops]"};
				zdInt = std::clamp(zdInt, 0, static_cast<int>(ZoneDensity::High));
				lvlInt = std::clamp(lvlInt, 1, 3);
				rec.zoneDensity = static_cast<ZoneDensity>(zdInt);
				rec.level = static_cast<uint8_t>(lvlInt);
				rec.underConstruction = (ucInt != 0);
				rec.constructionProgress = std::clamp(rec.constructionProgress, 0.0f, 1.0f);
				rec.abandoned = (abInt != 0);
				rec.offGridTolerance = std::clamp(rec.offGridTolerance, 0.0f, 1.0f);
				if (rec.w < 1 || rec.h < 1)
					return {false, "Invalid zoned building size in [plops]"};
				parsed.plops.push_back(std::move(rec));
			}
			// Unknown plop kinds are ignored for forward compatibility
			continue;
		}

		// Key=value parsing for header & metadata sections
		size_t eq = line.find('=');
		if (eq == std::string::npos)
			continue;
		std::string key = trim(line.substr(0, eq));
		std::string val = trim(line.substr(eq + 1));

		if (section.empty()) {
			if (key == "format_version")
				parseInt(val, parsed.formatVersion);
		} else if (section == "meta") {
			if (key == "width") parseInt(val, parsed.width);
			else if (key == "height") parseInt(val, parsed.height);
		} else if (section == "clock") {
			parsed.hasClock = true;
			int iv = 0;
			if (key == "year" && parseInt(val, iv)) parsed.year = std::max(1, iv);
			else if (key == "month" && parseInt(val, iv)) parsed.month = std::clamp(iv, 1, SimClock::kMonthsPerYear);
			else if (key == "day" && parseInt(val, iv)) parsed.day = std::clamp(iv, 1, SimClock::kDaysPerMonth);
			else if (key == "total_months" && parseInt(val, iv)) parsed.totalMonths = std::max(1, iv);
			else if (key == "paused" && parseInt(val, iv)) parsed.paused = (iv != 0);
			else if (key == "speed" && parseInt(val, iv)) parsed.speed = std::clamp(iv, 0, 2);
		} else if (section == "camera") {
			parsed.hasCamera = true;
			double dv = 0.0;
			if (key == "target_x" && parseDouble(val, dv)) parsed.camTargetX = static_cast<float>(dv);
			else if (key == "target_y" && parseDouble(val, dv)) parsed.camTargetY = static_cast<float>(dv);
			else if (key == "zoom" && parseDouble(val, dv)) parsed.camZoom = static_cast<float>(dv);
		} else if (section == "economy") {
			parsed.hasEconomy = true;
			int iv = 0;
			double dv = 0.0;
			if (key == "mode" && parseInt(val, iv)) parsed.econMode = std::clamp(iv, 0, static_cast<int>(EconomyMode::Count) - 1);
			else if (key == "treasury" && parseDouble(val, dv)) parsed.treasury = dv;
			else if (key == "tax_res" && parseDouble(val, dv)) parsed.taxRes = static_cast<float>(dv);
			else if (key == "tax_com" && parseDouble(val, dv)) parsed.taxCom = static_cast<float>(dv);
			else if (key == "tax_ind" && parseDouble(val, dv)) parsed.taxInd = static_cast<float>(dv);
			else if (key == "bankrupt" && parseInt(val, iv)) parsed.bankrupt = (iv != 0);
			else if (key == "bailouts" && parseInt(val, iv)) parsed.bailouts = std::max(0, iv);
			else if (key == "funding") {
				auto parts = splitBy(val, ',');
				for (size_t i = 0; i < parts.size() && i < EconomyState::kDeptCount; i++) {
					if (parseDouble(parts[i], dv))
						parsed.funding[i] = static_cast<float>(dv);
				}
			} else if (key == "loan") {
				auto parts = splitBy(val, ',');
				if (parts.size() >= 4) {
					BondLoan loan;
					double p = 0.0, rem = 0.0, rate = 0.0;
					int months = 0;
					if (parseDouble(parts[0], p) && parseDouble(parts[1], rem) &&
					    parseDouble(parts[2], rate) && parseInt(parts[3], months) && months > 0) {
						loan.principal = p;
						loan.remaining = rem;
						loan.monthlyInterestRate = static_cast<float>(rate);
						loan.monthsRemaining = months;
						parsed.loans.push_back(loan);
					}
				}
			}
		}
		// Unknown sections and keys are intentionally ignored for forward compatibility
	}

	if (parsed.formatVersion < 1)
		return {false, "Missing or invalid format_version"};
	if (parsed.width < 4 || parsed.width > 512 || parsed.height < 4 || parsed.height > 512)
		return {false, "Invalid map dimensions in save file"};
	if (static_cast<int>(parsed.rows.size()) != parsed.height)
		return {false, "Tile row count does not match map height"};
	for (int y = 0; y < parsed.height; y++) {
		if (static_cast<int>(parsed.rows[y].size()) != parsed.width)
			return {false, "Tile column count mismatch at row " + std::to_string(y)};
	}

	// Commit parsed state to live game world
	game.initEmpty({0, 0, parsed.width, parsed.height});

	for (int y = 0; y < parsed.height; y++) {
		for (int x = 0; x < parsed.width; x++) {
			const ParsedTile &pt = parsed.rows[y][x];
			tilePartial *tp = getPartial(x, y);
			if (!tp)
				continue;

			if (pt.terrain == 's')
				sand_tile.copyState(tp);
			else if (pt.terrain == 'w')
				water_tile.copyState(tp);
			else
				grass_tile.copyState(tp);

			if (pt.zoneType == ZoneType::Residential)
				res_zone_tile.copyState(tp);
			else if (pt.zoneType == ZoneType::Commercial)
				com_zone_tile.copyState(tp);
			else if (pt.zoneType == ZoneType::Industrial)
				ind_zone_tile.copyState(tp);

			if (pt.zoneType != ZoneType::None) {
				tp->setZoneType(pt.zoneType);
				tp->setZoneDensity(pt.zoneDensity);
			}
			if (pt.hasPipe)
				tp->setUnderground(UNDERGROUND_WATER_PIPE);
			if (pt.hasSubway)
				tp->setUnderground(UNDERGROUND_SUBWAY);
		}
	}

	for (const ParsedPlopRecord &rec : parsed.plops) {
		sizei footprint{rec.x, rec.y, rec.w, rec.h};
		if (!game.isInBounds(footprint))
			continue;

		if (rec.isZoned) {
			plop *b = spawnZonedBuilding(footprint, rec.zoneType, rec.zoneDensity, rec.level);
			if (!b)
				continue;
			b->building.underConstruction = rec.underConstruction;
			b->building.constructionProgress = rec.constructionProgress;
			b->building.abandoned = rec.abandoned;
			b->building.outageMonths = rec.outageMonths;
			b->building.occupants = std::clamp(rec.occupants, 0, b->building.capacity);
			b->building.offGridTolerance = rec.offGridTolerance;
			b->building.wealthDist = rec.wealthDist;
			b->building.spendingDist = rec.spendingDist;
			b->building.firmMix = rec.firmMix;
			b->building.cashReserves = rec.cashReserves;

			for (tilePartial *tp : game.getPartials(footprint)) {
				if (tp)
					tp->setAnimationProgress(rec.constructionProgress);
			}
			if (b->building.abandoned) {
				b->utility.port(UtilityType::Power).consumption = 0.0f;
				b->utility.port(UtilityType::Water).consumption = 0.0f;
			}
		} else {
			plop *proto = findPlopPrototypeByKey(rec.key);
			if (!proto)
				continue;
			tileBase *cloned = proto->clone();
			plop *inst = cloned->getPlop();
			if (!inst) {
				cloned->free();
				continue;
			}
			inst->size = footprint;
			for (tilePartial *tp : game.getPartials(footprint)) {
				if (tp)
					inst->copyState(tp);
			}
			ResourcePort &pw = inst->utility.ports[static_cast<size_t>(UtilityType::Power)];
			ResourcePort &wt = inst->utility.ports[static_cast<size_t>(UtilityType::Water)];
			pw.storage = std::clamp(rec.powerStorage, 0.0f, pw.storageMax);
			wt.storage = std::clamp(rec.waterStorage, 0.0f, wt.storageMax);
		}
	}

	if (parsed.hasClock) {
		simulation.clock.year = parsed.year;
		simulation.clock.month = parsed.month;
		simulation.clock.day = parsed.day;
		simulation.clock.totalMonths = parsed.totalMonths;
		simulation.clock.paused = parsed.paused;
		simulation.clock.speed = static_cast<SimSpeed>(parsed.speed);
		simulation.clock.dayAccumulator = 0.0f;
	}

	if (parsed.hasEconomy) {
		EconomyState &econ = simulation.economy;
		econ.mode = static_cast<EconomyMode>(parsed.econMode);
		econ.treasury = parsed.treasury;
		econ.setTaxRate(ZoneType::Residential, parsed.taxRes);
		econ.setTaxRate(ZoneType::Commercial, parsed.taxCom);
		econ.setTaxRate(ZoneType::Industrial, parsed.taxInd);
		for (size_t i = 0; i < EconomyState::kDeptCount; i++) {
			econ.deptFunding[i] = std::clamp(parsed.funding[i], econ.config.minFunding, econ.config.maxFunding);
		}
		econ.loans = parsed.loans;
		econ.bankrupt = parsed.bankrupt;
		econ.bailoutsUsed = parsed.bailouts;
		econ.lastLedger = MonthlyLedger{};
	}

	if (parsed.hasCamera) {
		mainCamera.setZoom(parsed.camZoom);
		mainCamera.centerOn(posf{parsed.camTargetX, parsed.camTargetY});
		mainCamera.clampToMap(game.getMapSize());
	}

	updateAllZoneFacings();
	simulation.economy.applyDepartmentFunding();
	simulation.runFullUpdate(false);
	graphicsUpdate = true;

	return {true, "City loaded"};
}

SaveLoadResult saveCityToFile(const std::string &path) {
	if (path.empty())
		return {false, "Empty save path"};

	try {
		std::filesystem::path p(path);
		if (!p.parent_path().empty()) {
			std::filesystem::create_directories(p.parent_path());
		}
	} catch (const std::exception &ex) {
		return {false, std::string("Cannot create save directory: ") + ex.what()};
	}

	std::ofstream out(path, std::ios::out | std::ios::trunc);
	if (!out.is_open())
		return {false, "Cannot open file for writing: " + path};

	SaveLoadResult res = saveCityToStream(out);
	out.close();
	if (res.ok)
		res.message = "Saved " + path;
	return res;
}

SaveLoadResult loadCityFromFile(const std::string &path) {
	if (path.empty())
		return {false, "Empty load path"};

	std::ifstream in(path, std::ios::in);
	if (!in.is_open())
		return {false, "Save file not found: " + path};

	SaveLoadResult res = loadCityFromStream(in);
	if (res.ok)
		res.message = "Loaded " + path;
	return res;
}

std::vector<std::string> listCitySaves(const std::string &dir) {
	std::vector<std::string> files;
	std::error_code ec;
	if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec))
		return files;

	for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
		if (ec)
			break;
		if (!entry.is_regular_file(ec))
			continue;
		const std::filesystem::path &p = entry.path();
		if (p.extension() == ".city") {
			files.push_back(p.filename().string());
		}
	}

	std::sort(files.begin(), files.end());
	return files;
}

bool deleteCitySave(const std::string &path) {
	std::error_code ec;
	return std::filesystem::remove(path, ec) && !ec;
}
