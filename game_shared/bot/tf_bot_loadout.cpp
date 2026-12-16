/*
tf_bot_loadout.cpp - Tactical Force P15o phase D: bot classes and the random primary (see tf_bot_loadout.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bot_loadout.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "weapons/awp.h"
#include "weapons/scout.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a1.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/hk_usp.h"
#include "weapons/ump45.h"
#include "weapons/galil.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"

namespace tf_bot
{
namespace
{
// Q-B16 (human 2026-12-03): every primary is in exactly one class
struct Row { int id; BotClass cls; };
const Row kTable[] =
{
	{ WEAPON_M3, BotClass::Shotgunner }, { WEAPON_XM1014, BotClass::Shotgunner },
	{ WEAPON_AK47, BotClass::Rifleman }, { WEAPON_FAMASG2, BotClass::Rifleman }, { WEAPON_AUGA1, BotClass::Rifleman }, { WEAPON_SG552, BotClass::Rifleman }, { WEAPON_M4A1, BotClass::Rifleman }, { WEAPON_GALIL, BotClass::Rifleman },
	{ WEAPON_AWP, BotClass::Sniper }, { WEAPON_DRAGUNOV, BotClass::Sniper }, { WEAPON_AR10, BotClass::Sniper }, { WEAPON_SCOUT, BotClass::Sniper },
	{ WEAPON_MP7, BotClass::SubMachineGunner }, { WEAPON_MP5NAVY, BotClass::SubMachineGunner }, { WEAPON_P90, BotClass::SubMachineGunner }, { WEAPON_MAC10, BotClass::SubMachineGunner }, { WEAPON_UMP45, BotClass::SubMachineGunner },
};
constexpr int kTableN = (int)( sizeof( kTable ) / sizeof( kTable[0] ));

bool EqNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
	{
		char x = *a, y = *b;
		if( x >= 'A' && x <= 'Z' ) x = (char)( x - 'A' + 'a' );
		if( y >= 'A' && y <= 'Z' ) y = (char)( y - 'A' + 'a' );
		if( x != y ) return false;
	}
	return *a == *b;
}

float Clamp01( float r ) { return r != r ? 0.0f : ( r < 0.0f ? 0.0f : ( r > 1.0f ? 1.0f : r )); }

int PickIndex( int n, float roll )
{
	int i = (int)( Clamp01( roll ) * (float)n );
	return i >= n ? n - 1 : i;
}
}

const char *ClassName( BotClass c )
{
	switch( c )
	{
	case BotClass::Shotgunner: return "shotgunner";
	case BotClass::Rifleman: return "rifleman";
	case BotClass::Sniper: return "sniper";
	case BotClass::SubMachineGunner: return "smg";
	default: return "?";
	}
}

bool ParseBotClass( const char *s, BotClass &out )
{
	if( !s ) return false;
	for( int i = 0; i < kClassCount; i++ )
		if( EqNoCase( s, ClassName( (BotClass)i )))
		{
			out = (BotClass)i;
			return true;
		}
	if( EqNoCase( s, "submachinegunner" ))
	{
		out = BotClass::SubMachineGunner;
		return true;
	}
	return false;
}

BotClass ClassForPrimary( int weaponId, bool &found )
{
	for( int i = 0; i < kTableN; i++ )
		if( kTable[i].id == weaponId )
		{
			found = true;
			return kTable[i].cls;
		}
	found = false;
	return BotClass::Rifleman;
}

void CategoryOf( BotClass c, const PrimaryPool &pool, PrimaryPool &out )
{
	out.count = 0;
	for( int i = 0; i < pool.count && i < kPoolMax; i++ )
	{
		bool f;
		if( ClassForPrimary( pool.ids[i], f ) == c && f && out.count < kPoolMax )
			out.ids[out.count++] = pool.ids[i];
	}
}

float DrawPreference( float minPct, float maxPct, float roll )
{
	if( minPct != minPct ) minPct = kPrefDefaultMin;
	if( maxPct != maxPct ) maxPct = kPrefDefaultMax;
	minPct = minPct < 0.0f ? 0.0f : ( minPct > 100.0f ? 100.0f : minPct );
	maxPct = maxPct < 0.0f ? 0.0f : ( maxPct > 100.0f ? 100.0f : maxPct );
	if( minPct > maxPct )
	{
		const float t = minPct;
		minPct = maxPct;
		maxPct = t;
	}
	return minPct + ( maxPct - minPct ) * Clamp01( roll );
}

int RollSecondary( float roll )
{
	if( roll != roll )
		return WEAPON_HKUSP;		// NaN: the default pistol
	return Clamp01( roll ) < kTmpSecondaryChance ? WEAPON_TMP : WEAPON_HKUSP;
}

tf_loadout_choice::ArmorKind RollBotArmor( Difficulty d, float chanceRoll, float kindRoll )
{
	const bool always = d == Difficulty::Hard || d == Difficulty::Expert;
	const bool lucky = ( d == Difficulty::Easy || d == Difficulty::Normal ) && chanceRoll == chanceRoll && Clamp01( chanceRoll ) < kBotEasyArmorChance;
	if( !always && !lucky )
		return tf_loadout_choice::ArmorKind::None;
	if( kindRoll != kindRoll )
		return tf_loadout_choice::ArmorKind::Kevlar;
	return Clamp01( kindRoll ) < kBotHelmetChance ? tf_loadout_choice::ArmorKind::Kevlar : tf_loadout_choice::ArmorKind::KevlarHelmet;
}

int RollPrimary( BotClass c, float pPct, const PrimaryPool &pool, float rollPref, float rollPick, bool &preferred )
{
	preferred = false;
	if( pool.count <= 0 )
		return -1;
	PrimaryPool cat;
	CategoryOf( c, pool, cat );
	PrimaryPool rest;
	rest.count = 0;
	for( int i = 0; i < pool.count && i < kPoolMax; i++ )
	{
		bool inCat = false;
		for( int k = 0; k < cat.count; k++ )
			if( cat.ids[k] == pool.ids[i] )
				inCat = true;
		if( !inCat )
			rest.ids[rest.count++] = pool.ids[i];
	}
	const bool wantCat = Clamp01( rollPref ) * 100.0f < pPct;
	if( wantCat && cat.count > 0 )
	{
		preferred = true;
		return cat.ids[PickIndex( cat.count, rollPick )];
	}
	if( wantCat )		// the category is empty: any primary
		return pool.ids[PickIndex( pool.count, rollPick )];
	if( rest.count > 0 )
		return rest.ids[PickIndex( rest.count, rollPick )];
	preferred = cat.count > 0;		// nothing outside the category: the category
	return cat.count > 0 ? cat.ids[PickIndex( cat.count, rollPick )] : pool.ids[PickIndex( pool.count, rollPick )];
}

BotClass AssignBalanced( const int countsByClass[4], const float weights[4], float roll )
{
	// the candidates: weight > 0; when every weight is 0 all four take part
	bool use[4];
	int nUse = 0;
	for( int i = 0; i < 4; i++ )
	{
		use[i] = weights && weights[i] > 0.0f;
		nUse += use[i] ? 1 : 0;
	}
	if( nUse == 0 )
		for( int i = 0; i < 4; i++ ) use[i] = true;
	int minCount = 1 << 30;
	for( int i = 0; i < 4; i++ )
		if( use[i] && countsByClass[i] < minCount )
			minCount = countsByClass[i];
	int tied[4], n = 0;
	float bestW = -1.0f;
	for( int i = 0; i < 4; i++ )
		if( use[i] && countsByClass[i] == minCount )
		{
			const float w = ( weights && nUse > 0 ) ? weights[i] : 1.0f;
			if( w > bestW + 0.0001f )
			{
				bestW = w;
				n = 0;
			}
			if( w >= bestW - 0.0001f )
				tied[n++] = i;
		}
	return (BotClass)tied[PickIndex( n, roll )];
}

bool ParseClassWeights( const char *s, float out[4] )
{
	for( int i = 0; i < 4; i++ ) out[i] = 1.0f;
	if( !s ) return false;
	float w[4];
	const char *p = s;
	for( int i = 0; i < 4; i++ )
	{
		while( *p == ' ' || *p == '\t' ) p++;
		if( !*p ) return false;
		char *end = nullptr;
		w[i] = strtof( p, &end );
		if( end == p || w[i] != w[i] || w[i] < 0.0f ) return false;
		p = end;
	}
	for( int i = 0; i < 4; i++ ) out[i] = w[i];
	return true;
}
}
