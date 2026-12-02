/*
tf_radar_order.h - Tactical Force P15i: the order and the cut of the radar entries (pure, no engine calls)
The entry that carries the bomb comes first and is never cut by the entry limit; the others follow nearest first.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include <vector>

namespace tf_radar_order
{
struct Item { float dist; bool bomb; int id; };

// sorts `items` in place (bomb entries first, then nearest first, ties keep their order) and keeps at most maxEntries (a negative limit keeps none); returns the number kept
int Order( std::vector<Item> &items, int maxEntries );
}
