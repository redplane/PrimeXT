/*
tf_vip_rules.cpp - Tactical Force P15ba: the pure rules of VIP assassination (see tf_vip_rules.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_vip_rules.h"
#include <string.h>

namespace tf_vip_rules
{
int PickVip( int candidates, unsigned seed )
{
	return candidates <= 0 ? -1 : (int)( seed % (unsigned)candidates );
}

tf_round_rules::VipState StateOf( bool hasVip, bool escaped, bool connected, bool sameUser, bool onSpecialForce, bool alive, GoneWhy &why )
{
	why = GoneWhy::None;
	if( escaped )
		return tf_round_rules::VipState::Escaped;
	if( !hasVip )
		return tf_round_rules::VipState::None;
	if( !connected || !sameUser )
		why = GoneWhy::Disconnected;
	else if( !onSpecialForce )
		why = GoneWhy::TeamChange;
	else if( !alive )
		why = GoneWhy::Killed;
	return why == GoneWhy::None ? tf_round_rules::VipState::Alive : tf_round_rules::VipState::Dead;
}

const char *GoneWhyName( GoneWhy w )
{
	switch( w )
	{
	case GoneWhy::Killed: return "killed";
	case GoneWhy::Disconnected: return "disconnected";
	case GoneWhy::TeamChange: return "team-change";
	default: return "";
	}
}

int ArmourCap( bool isVip )
{
	return isVip ? kVipArmour : kNormalArmourCap;
}

static const KitItem g_kit[] = {
	{ "weapon_ballisticshield", 0, false },
	{ "weapon_deagle", 0, true },
	{ "weapon_knife", 0, false },
	{ "weapon_m61", 1, false },
	{ "weapon_flashbang", 1, false },
};

int KitCount( void )
{
	return (int)( sizeof( g_kit ) / sizeof( g_kit[0] ));
}

const KitItem &KitAt( int i )
{
	return ( i >= 0 && i < KitCount()) ? g_kit[i] : g_kit[0];
}

bool InKit( const char *classname )
{
	if( !classname || !classname[0] )
		return false;
	for( int i = 0; i < KitCount(); i++ )
	{
		const char *a = g_kit[i].classname, *b = classname;
		while( *a && *a == *b )
		{
			a++;
			b++;
		}
		if( !*a && !*b )
			return true;
	}
	return false;
}

const char *RoundStartText( bool forTheVip )
{
	return forTheVip ? "You are the VIP. Reach the escape zone!" : "%s is the VIP";
}

const char *RoundEndText( tf_round_rules::Why w )
{
	if( w == tf_round_rules::Why::VipEscaped )
		return "The VIP has escaped";
	if( w == tf_round_rules::Why::VipAssassinated )
		return "The VIP has been assassinated";
	return nullptr;
}

bool ShowsVipMarker( int tfMode, int vipIndex, int playerIndex )
{
	return tfMode == 5 && vipIndex > 0 && vipIndex == playerIndex;	// 5 = tf_game_mode::Mode::VipAssassination
}

const char *const kBannedPrimaries[] = { "weapon_ballisticshield", "weapon_awp", "weapon_ar10", "weapon_dragunov", "weapon_scout" };
const int kBannedPrimaryCount = (int)( sizeof( kBannedPrimaries ) / sizeof( kBannedPrimaries[0] ));

bool BannedChoice( const tf_loadout_choice::Choice &c )
{
	if( c.slot == tf_loadout_choice::Slot::Explosive )
		return true;
	for( int i = 0; i < kBannedPrimaryCount; i++ )
		if( c.classname && !strcmp( c.classname, kBannedPrimaries[i] ))
			return true;
	return false;
}

int ClearBanned( tf_loadout_choice::Loadout &l, bool active )
{
	if( !active )
		return 0;
	int mask = 0;
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
		if( l.slot[s] && BannedChoice( *l.slot[s] ))
		{
			l.slot[s] = nullptr;
			mask |= 1 << s;
		}
	return mask;
}

const char *BanContextForMode( int tfMode )
{
	if( tfMode == 6 )
		return kBanZombie;	// 6 = tf_game_mode::Mode::Zombie (P15ci.1)
	return tfMode == 5 ? kBanVip : "";	// 5 = tf_game_mode::Mode::VipAssassination
}

const char *BanContextForCreate( bool defaultMode, const char *map )
{
	return defaultMode && IsVipMapName( map ) ? kBanVip : "";
}

bool BanContextIsVip( const char *context )
{
	return context && !strcmp( context, kBanVip );
}

bool BanContextIsZombie( const char *context )
{
	return context && !strcmp( context, kBanZombie );
}

const char *const kShieldClasses[] = { "weapon_ballisticshield" };
const int kShieldClassCount = (int)( sizeof( kShieldClasses ) / sizeof( kShieldClasses[0] ));

bool BannedChoiceIn( const char *context, const tf_loadout_choice::Choice &c )
{
	if( BanContextIsVip( context ))
		return BannedChoice( c );
	if( BanContextIsZombie( context ))
	{
		for( int i = 0; i < kShieldClassCount; i++ )
			if( c.classname && !strcmp( c.classname, kShieldClasses[i] ))
				return true;
	}
	return false;
}

bool IsVipMapName( const char *map )
{
	if( !map || !map[0] )
		return false;
	const char *base = map;
	for( const char *p = map; *p; p++ )
		if( *p == '/' || *p == '\\' )
			base = p + 1;
	const char *prefix = "as_";
	for( ; *prefix; base++, prefix++ )
	{
		char c = *base;
		if( c >= 'A' && c <= 'Z' )
			c = (char)( c - 'A' + 'a' );
		if( c != *prefix )
			return false;
	}
	return true;
}
}
