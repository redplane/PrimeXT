/*
tf_bot_pickup.h - Tactical Force P15cq.1 (D1.7, H56): which of the weapons in view a Rebel bot of a hostage round goes for (pure, engine-free)
The best item is the one with the highest pick-up rank (tf_bot::PickUpRank) that beats the carried class; a tie goes to the shorter route; an item with no
route (routeLen < 0) or a route beyond maxRoute is never chosen.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_combat.h"

namespace tf_bot
{
constexpr float kHostageRebelPickupRoute = 15.0f * 39.37f;	// P15cq.1: the longest route (u) a Rebel bot walks for a weapon: 15 m

struct ItemSeen
{
	int ent;			// entity index
	int weaponClass;	// tf_weapon_registry WeaponClass number
	float routeLen;		// path length in u; < 0 = no route
};

// returns the index of the chosen item, -1 = none
int PickBestItem( const ItemSeen *items, int n, int carriedClass, Difficulty d, Personality p, float maxRoute );
}
