/*
tf_weather_maps.h - Tactical Force P15ck.2: the per-map weather data file (data/weather/maps.json), a pure parser and lookup (no engine calls; rapidjson)

Schema version 1:
  { "version": 1, "maps": [ { "match": ["de_dust*", "de_dust2_cz"], "ban": ["snow"], "urban": false, "note": "desert" } ] }
  match: exact base map names or prefixes ending in * (letter case ignored); ban: rain, snow, fog, storm (banning rain also bans storm); urban: true marks a map that may
  use the city night sky (P15ck.3). Several rows may match one map: the bans are united, urban is true when any matching row says so. Unknown keys and unknown ban words are ignored.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_weather_choice.h"
#include <stddef.h>
#include <string>
#include <vector>

namespace tf_weather_maps
{
constexpr int kVersion = 1;

struct Row
{
	std::vector<std::string> match;	// lower case; a trailing * is a prefix
	tf_weather_choice::Bans bans;
};
struct File { std::vector<Row> rows; };

// false: the reason in `error` (not valid JSON, not an object, version missing or not 1, "maps" missing or not an array, a row that is not an object or has no "match" array of strings)
bool Parse( const char *json, size_t len, File &out, std::string &error );
// The united bans of every row matching the map's base name ("de_dust2", never a path); an empty or null name matches nothing.
tf_weather_choice::Bans Lookup( const File &f, const char *mapBaseName );
}
