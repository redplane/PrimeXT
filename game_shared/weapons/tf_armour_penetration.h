/*
tf_armour_penetration.h - Tactical Force P15ct.2 (human 2026-12-29, H92: "I want the penetration like counter strike"): the armour ratio of every gun
Pure table compiled into both DLLs. The CS 1.6 ratio of the same gun, or for a TF-only gun the ratio of its nearest CS twin by kind and calibre
(human: "Take the nearest"). Health takes tf_armour::kRatio (0.5) x ratio of a bullet's damage on an armoured hit group (never more than the whole damage).
New gun -> add its row in tf_armour_penetration.cpp (TestArmourPenetrationTable fails without it).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_armour_penetration
{
enum class Source : unsigned char { CsWeapon = 0, CsTwin };	// the CS value of the same gun, or the value of its nearest CS twin

struct Row
{
	int weaponId;
	float ratio;
	const char *csWeapon;	// the CS weapon the ratio comes from ("ak47", "g3sg1", ...)
	Source source;
};

const Row *Find( int weaponId );	// nullptr: no row (not a gun: grenade, melee, shield, C4, tool, dev weapon)
int Count( void );
const Row &At( int i );
float RatioFor( int weaponId );		// the row's ratio, 1.0 without a row
}
