#pragma once

#include <istream>
#include <ostream>
#include <string>
#include <vector>

struct plop;

constexpr int kCitySaveFormatVersion = 1;

struct SaveLoadResult {
	bool ok = false;
	std::string message;
};

SaveLoadResult saveCityToStream(std::ostream &out);
SaveLoadResult loadCityFromStream(std::istream &in);

SaveLoadResult saveCityToFile(const std::string &path);
SaveLoadResult loadCityFromFile(const std::string &path);

std::vector<std::string> listCitySaves(const std::string &dir = "saves");
bool deleteCitySave(const std::string &path);

const char *plopSaveKey(const plop *p);
plop *findPlopPrototypeByKey(const std::string &key);
