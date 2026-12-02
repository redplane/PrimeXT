/*
tf_radar_order.cpp - Tactical Force P15i: the order and the cut of the radar entries (see tf_radar_order.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_radar_order.h"
#include <algorithm>

namespace tf_radar_order
{
int Order( std::vector<Item> &items, int maxEntries )
{
	std::stable_sort( items.begin(), items.end(), []( const Item &a, const Item &b )
	{
		if( a.bomb != b.bomb )
			return a.bomb;
		return a.dist < b.dist;
	} );
	if( maxEntries < 0 )
		maxEntries = 0;
	if( (int)items.size() > maxEntries )
		items.resize( maxEntries );
	return (int)items.size();
}
}
