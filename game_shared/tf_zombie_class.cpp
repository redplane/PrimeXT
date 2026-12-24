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
		{ 3.0f, 3.0f, 300 },	// Z23
		{ SkillKind::Sprint, tf_speed::kZombieClassicSkillSpeed, 10.0f, 20.0f, 500 },
		"1", "1s",
		{ ZC_SOUND( "hand_slash" ), ZC_SOUND( "hand_slash" ) },
		{ ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ), ZC_SOUND( "hand_hitbody" ) },
		ZC_SOUND( "hand_hitwall" ), ZC_SOUND( "hand_stab" ), ZC_SOUND( "hand_draw" ),
		{ "npc/zombie/zombie_pain1.wav", "npc/zombie/zombie_pain2.wav", "npc/zombie/zombie_pain3.wav", "npc/zombie/zombie_pain4.wav", "npc/zombie/zombie_pain5.wav" },
		{ "npc/zombie/zombie_die1.wav", "npc/zombie/zombie_die2.wav", "npc/zombie/zombie_die3.wav", "npc/zombie/zombie_die4.wav", "npc/zombie/zombie_die5.wav" },
		ZC_SOUND( "regain" ),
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
}
