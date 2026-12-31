/*
tf_zombie_class.cpp - Tactical Force P15ci.2: the zombie class table (see tf_zombie_class.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_zombie_class.h"
#include "weapons/tf_speed.h"
#include <string.h>
#include <stdio.h>

namespace tf_zombie_class
{
namespace
{
#define ZC_SOUND( role ) "zombie/classic/" role ".wav"
const Def g_table[] =
{
	{
		ClassId::Classic, "Classic", "zombie-classic", "zombie", TF_WEAPON_MODEL( "zombie-classic", "v" ),
		2500, 1000, 8000,
		tf_speed::kZombieClassicRunSpeed, tf_speed::kMinMaxSpeed, tf_speed::kGhostCrouchFactor,	// Z22: the crouch is the ghost's (+10 %), silent
		{ 3.0f, 3.0f, 300, 50 },	// Z23; P15cr.1: up to half of the start health
		{ SkillKind::Sprint, tf_speed::kZombieClassicSkillSpeed, 10.0f, 20.0f, 0 },
		"1", "1s",
		{ ZC_SOUND( "hand_slash" ), ZC_SOUND( "hand_slash" ) },
		{ ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ) },
		ZC_SOUND( "hand_hitwall" ), ZC_SOUND( "hand_stab" ), ZC_SOUND( "hand_draw" ),
		{ "npc/zombie/zombie_pain1.wav", "npc/zombie/zombie_pain2.wav", "npc/zombie/zombie_pain3.wav", "npc/zombie/zombie_pain4.wav", "npc/zombie/zombie_pain5.wav" },
		{ "npc/zombie/zombie_die1.wav", "npc/zombie/zombie_die2.wav", "npc/zombie/zombie_die3.wav", "npc/zombie/zombie_die4.wav", "npc/zombie/zombie_die5.wav" },
		ZC_SOUND( "regain" ),
		ZC_SOUND( "skill" ),
		1.0f, 1.0f, true, true, 1.0f,
	},
	{
		// P15cs.1: the nemesis: the Classic zombie's look, speeds, hand sounds and sprint; 10000 HP, heals up to 75 %, his hand does double damage and never infects, a half shove and no stagger
		ClassId::Nemesis, "Nemesis", "zombie-classic", "zombie", TF_WEAPON_MODEL( "zombie-classic", "v" ),
		10000, 0, 10000,
		tf_speed::kZombieClassicRunSpeed, tf_speed::kMinMaxSpeed, tf_speed::kGhostCrouchFactor,
		{ 3.0f, 3.0f, 300, 75 },
		{ SkillKind::Sprint, tf_speed::kZombieClassicSkillSpeed, 10.0f, 20.0f, 0 },
		"2", "2s",
		{ ZC_SOUND( "hand_slash" ), ZC_SOUND( "hand_slash" ) },
		{ ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ) },
		ZC_SOUND( "hand_hitwall" ), ZC_SOUND( "hand_stab" ), ZC_SOUND( "hand_draw" ),
		{ "npc/zombie/zombie_pain1.wav", "npc/zombie/zombie_pain2.wav", "npc/zombie/zombie_pain3.wav", "npc/zombie/zombie_pain4.wav", "npc/zombie/zombie_pain5.wav" },
		{ "npc/zombie/zombie_die1.wav", "npc/zombie/zombie_die2.wav", "npc/zombie/zombie_die3.wav", "npc/zombie/zombie_die4.wav", "npc/zombie/zombie_die5.wav" },
		ZC_SOUND( "regain" ),
		ZC_SOUND( "skill" ),
		2.0f, 0.8f, false, false, 0.8f,
	},
};
}

const Def *Table( int &count )
{
	count = (int)( sizeof( g_table ) / sizeof( g_table[0] ));
	return g_table;
}

const Def *Find( ClassId id )
{
	const int i = (int)id;
	return ( i >= 0 && i < (int)( sizeof( g_table ) / sizeof( g_table[0] ))) ? &g_table[i] : nullptr;
}

const Def *FromPhysKey( const char *value, bool &inSkill )
{
	inSkill = false;
	if( !value || !value[0] )
		return nullptr;
	for( const Def &d : g_table )
	{
		if( !strcmp( value, d.physKey ))
			return &d;
		if( !strcmp( value, d.physKeySkill ))
		{
			inSkill = true;
			return &d;
		}
	}
	return nullptr;
}

const char *HandModelFor( const char *physKeyValue )
{
	bool skill;
	const Def *d = FromPhysKey( physKeyValue, skill );
	return d ? d->handModel : nullptr;
}

float GravityFactorFromPhysKey( const char *value )
{
	bool skill;
	const Def *d = FromPhysKey( value, skill );
	return ( d && skill ) ? d->skillGravity : 1.0f;
}

SkillResult SkillTry( SkillClock &c, float now, int health, const SkillRow &row )
{
	if( row.kind == SkillKind::None )
		return SkillResult::NoSkill;
	if( !( now == now ))	// NaN
		return SkillResult::NotReady;
	SkillTick( c, now, row );
	if( c.state != SkillState::Ready )
		return SkillResult::NotReady;
	if( row.healthCost > 0 && health <= row.healthCost )	// P15cr.1: the Classic sprint is free; the generic rule stays for a class with a cost
		return SkillResult::NoHealth;
	c.state = SkillState::Active;
	c.until = now + row.duration;
	return SkillResult::Started;
}

void SkillTick( SkillClock &c, float now, const SkillRow &row )
{
	if( c.state == SkillState::Active && now >= c.until )
	{
		c.state = SkillState::Cooldown;
		c.until += row.cooldown;
	}
	if( c.state == SkillState::Cooldown && now >= c.until )
	{
		c.state = SkillState::Ready;
		c.until = 0.0f;
	}
}

void SkillReset( SkillClock &c )
{
	c = SkillClock();
}

float SkillTimeLeft( const SkillClock &c, float now )
{
	if( c.state == SkillState::Ready )
		return 0.0f;
	const float left = c.until - now;
	return left > 0.0f ? left : 0.0f;
}

bool SkillActiveAt( const SkillClock &c, float now )
{
	return c.state == SkillState::Active && now < c.until;
}

int SkillText( int wireState, int tenthsLeft, char *buf, int bufSize )
{
	if( !buf || bufSize < 1 )
		return 0;
	if( tenthsLeft < 0 )
		tenthsLeft = 0;
	if( wireState == (int)SkillState::Active )
		snprintf( buf, bufSize, "SPRINT %d.%d", tenthsLeft / 10, tenthsLeft % 10 );
	else if( wireState == (int)SkillState::Cooldown )
		snprintf( buf, bufSize, "READY IN %d", ( tenthsLeft + 9 ) / 10 );
	else
		snprintf( buf, bufSize, "READY" );
	buf[bufSize - 1] = 0;
	return (int)strlen( buf );
}

const char *SkillCueText( int cue )
{
	return cue == 1 ? "SKILL NOT READY" : ( cue == 2 ? "NOT ENOUGH HEALTH" : nullptr );
}
}
