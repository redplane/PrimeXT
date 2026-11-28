/*
tf_removed_item.h - Tactical Force P11l: the server's single entry point of the Half-Life classname filter

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_map_filter.h"

// The row that must be refused for this classname, or nullptr. Honours tf_hl_allow (the restorable groups that may spawn
// again). Used by DispatchSpawn, UTIL_PrecacheOther and CMonsterMaker.
const tf_map_filter::RemovedClass *TF_FilterBlocks( const char *classname );
