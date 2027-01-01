/*
tf_variant_pool.h - Tactical Force P15db.5 (V17, V18, R3, R4): the pool of random variants of one map load (pure, no engine calls)
At every multiplayer map load the server builds one variant per gun that takes an attachment (today one ACOG variant for each of the six guns, named by the game
from its attachments, "ACOG"). A bot that is given such a gun and a Gun game roll draw from it: Default or one of the gun's pool variants, each with equal chance.
The pool lives only for that map (nothing is written to disk).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "weapons/tf_weapon_attach.h"
#include <string>
#include <vector>

namespace tf_variant_pool
{
constexpr int kVariantsPerGun = 1;	// R3

struct Variant
{
	std::string classname;			// "weapon_m4a1"
	tf_weapon_attach::Mounted attach;	// the items of this variant
	std::string name;			// tf_weapon_attach::NameFor( attach ): "ACOG"
};
struct Pool { std::vector<Variant> variants; };

using RollFn = float (*)( void *user );	// a number in [0, 1)

// one variant per class of `rows` that takes an item (each slot of the variant: a random item of the class's rows in that slot)
Pool Build( const tf_weapon_attach::Support *rows, int count, RollFn roll, void *user );
Pool BuildFromTable( RollFn roll, void *user );	// Build over the attachment table's own rows
int CountFor( const Pool &p, const char *classname );
int Draw( const Pool &p, const char *classname, float roll );	// -1 = Default; else the index in p.variants: roll * ( n + 1 ) picks (n = CountFor); n == 0 -> -1 with no roll used
std::string ListText( const Pool &p );	// "weapon_mp5navy:ACOG,weapon_mp7:ACOG,..." (the log line)
}
