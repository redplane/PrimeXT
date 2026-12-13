/*
tf_vip_rules.h - Tactical Force P15ba: the pure rules of VIP assassination (tasks 2 to 4 add to this namespace)
Compiled into the client, server and menu DLL. No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_round_rules.h"

namespace tf_vip_rules
{
// the base name of a map (after the last '/' or '\', without a trailing ".bsp") starts with "as_" in any letter case; nullptr and "" are false
bool IsVipMapName( const char *map );

// P15ba.2: the VIP of a round, picked at random among the Special Force players: an index 0..candidates-1 (seed % candidates), -1 when candidates <= 0
int PickVip( int candidates, unsigned seed );
enum class GoneWhy : unsigned char { None = 0, Killed, Disconnected, TeamChange };
// the poll of a Live round on plain facts (the server fills them): escaped (latched) -> Escaped; no VIP picked -> None; the slot's player gone (disconnected, or another user in the slot),
// not on Special Force any more, or not alive -> Dead (`why` says which, in that order); else Alive. `why` is None unless the state is Dead.
tf_round_rules::VipState StateOf( bool hasVip, bool escaped, bool connected, bool sameUser, bool onSpecialForce, bool alive, GoneWhy &why );
const char *GoneWhyName( GoneWhy w );	// "", "killed", "disconnected", "team-change"

// P15ba.3: the VIP's fixed kit and armour
constexpr int kVipArmour = 200;
constexpr int kNormalArmourCap = 100;	// == MAX_NORMAL_BATTERY (static_assert in the server)
int ArmourCap( bool isVip );		// 200 for the VIP, 100 for everyone else
struct KitItem { const char *classname; int grenadeCount; bool fullReserve; };	// grenadeCount 0 = not a grenade
int KitCount( void );			// 5
const KitItem &KitAt( int i );		// out of range: the first row
constexpr const char *kKitInHand = "weapon_deagle";
bool InKit( const char *classname );	// nullptr and "" are false
}
