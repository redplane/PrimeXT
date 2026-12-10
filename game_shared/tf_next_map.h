/*
tf_next_map.h - Tactical Force P15ax.3: which map comes next when a match ends
Compiled into the client and the server DLL. Pure functions (the engine's map list and map check are passed in), so the client self-test runs every branch.

The kind of a map is its prefix: the base name (after the last / or \, without .bsp, lower-cased) up to and including the first '_', when that '_' is not the
first character: de_dust2 -> "de_", DE_Nuke -> "de_", fy_pool_day -> "fy_". A name with no '_', or starting with '_', has no prefix: kind "".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include <string>
#include <vector>

namespace tf_next_map
{
std::string BaseName( const char *map );	// after the last '/' or '\', without ".bsp", lower-cased; nullptr -> ""
std::string Kind( const char *map );	// see above; nullptr -> ""

struct Pick
{
	std::string next;	// the chosen map (the current map when sameMap)
	int candidates;	// same-kind maps other than the current one that the map check accepted
	int skipped;	// same-kind maps the map check refused
	bool sameMap;	// nothing else of the kind: restart the current map
};

typedef bool ( *ValidFn )( const char *map, void *user );

// installed: the map names; valid: the engine's map check (nullptr = every map is valid); seed: the random draw (seed % candidates)
Pick Choose( const std::vector<std::string> &installed, const char *current, ValidFn valid, void *user, unsigned seed );
}
