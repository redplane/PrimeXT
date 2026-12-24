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
#include "tf_loadout_choice.h"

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

// P15ba.5: the HUD texts and the scoreboard marker
const char *RoundStartText( bool forTheVip );	// false: "%s is the VIP" (the name is the TextMsg parameter); true: "You are the VIP. Reach the escape zone!"
const char *RoundEndText( tf_round_rules::Why w );	// VipEscaped "The VIP has escaped", VipAssassinated "The VIP has been assassinated", every other reason nullptr
bool ShowsVipMarker( int tfMode, int vipIndex, int playerIndex );	// mode 5 (VipAssassination), a VIP picked (vipIndex > 0) and the row is his

// P15ba.4: the weapon ban of a VIP round (everyone but the VIP; shields, sniper rifles and explosive grenades). The registry view (BannedWeapon) is in tf_vip_ban.h
// (client and server only); this is the catalogue view the menu and the loadout server use. TestVipBanAgreement keeps the two equal.
extern const char *const kBannedPrimaries[];	// weapon_ballisticshield, weapon_awp, weapon_ar10, weapon_dragunov, weapon_scout
extern const int kBannedPrimaryCount;
bool BannedChoice( const tf_loadout_choice::Choice &c );	// Slot::Explosive, or a class name of kBannedPrimaries (the flashbang, melee and secondaries are never banned)
// clears every banned slot of the loadout when `active` and returns the cleared slots as a mask (bit = (int)Slot); 0 when inactive or nothing is banned
int ClearBanned( tf_loadout_choice::Loadout &l, bool active );
constexpr const char *kBanCvar = "tf_loadout_ban";	// the menu's map context (client + menu cvar, not archived)
constexpr const char *kBanVip = "vip";
constexpr const char *kBanZombie = "zombie";	// P15ci.1 (Z25): a Zombie match bans only the shield (no sniper or grenade ban)
const char *BanContextForMode( int tfMode );	// 5 (VipAssassination) -> "vip", 6 (Zombie) -> "zombie", anything else ""
const char *BanContextForCreate( bool defaultMode, const char *map );	// the Create server screen: the Default mode on an as_ map -> "vip", else ""
bool BanContextIsVip( const char *context );	// the cvar text is "vip" (nullptr is false)
bool BanContextIsZombie( const char *context );	// P15ci.1: the cvar text is "zombie" (nullptr is false)
extern const char *const kShieldClasses[];	// P15ci.1: the catalogue class names of the shields (a subset of kBannedPrimaries): weapon_ballisticshield
extern const int kShieldClassCount;
bool BannedChoiceIn( const char *context, const tf_loadout_choice::Choice &c );	// "vip": BannedChoice; "zombie": a shield Primary only; any other context: false
}
