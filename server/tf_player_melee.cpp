/*
tf_player_melee.cpp - Tactical Force P15as: the server swing of a melee weapon (see tf_player_melee.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#include "gamerules.h"
#include "basemonster.h"
#include "tf_player_melee.h"
#include <stdio.h>

namespace tf_player_melee
{
namespace
{
// ported from the Half-Life SDK crowbar (weapons.cpp FindHullIntersection, same SDK licence as the rest of PrimeXT): the hull touched something, find the point of its surface
// that the player is aiming near by tracing lines to the corners of the hull around the far point
void FindHullIntersection( const Vector &vecSrc, TraceResult &tr, const Vector &mins, const Vector &maxs, edict_t *pEntity )
{
	const Vector *minmaxs[2] = { &mins, &maxs };
	TraceResult tmpTrace;
	float distance = 1e6f;

	Vector vecHullEnd = vecSrc + (( tr.vecEndPos - vecSrc ) * 2.0f );
	UTIL_TraceLine( vecSrc, vecHullEnd, dont_ignore_monsters, pEntity, &tmpTrace );
	if( tmpTrace.flFraction < 1.0f )
	{
		tr = tmpTrace;
		return;
	}

	for( int i = 0; i < 2; i++ )
		for( int j = 0; j < 2; j++ )
			for( int k = 0; k < 2; k++ )
			{
				const Vector vecEnd( vecHullEnd.x + (*minmaxs[i]).x, vecHullEnd.y + (*minmaxs[j]).y, vecHullEnd.z + (*minmaxs[k]).z );
				UTIL_TraceLine( vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tmpTrace );
				if( tmpTrace.flFraction < 1.0f )
				{
					const float thisDistance = ( tmpTrace.vecEndPos - vecSrc ).Length();
					if( thisDistance < distance )
					{
						tr = tmpTrace;
						distance = thisDistance;
					}
				}
			}
}

constexpr float kHullSlop = 16.0f;	// u: how far past the reach the refined contact of a hull hit may lie (the hull's half width)

const char *PickOne( const char *const *list, int n )
{
	return list[RANDOM_LONG( 0, n - 1 )];
}
}

bool TraceMelee( CBasePlayer *pl, float reach, TraceResult &tr, Hit &out )
{
	out.target = nullptr;
	out.tr = &tr;
	out.dist = 0.0f;
	out.hull = false;
	out.kind = tf_melee::SlashResult::Miss;

	UTIL_MakeVectors( pl->pev->v_angle + pl->pev->punchangle );
	const Vector src = pl->GetGunPosition();
	const Vector end = src + gpGlobals->v_forward * reach;
	UTIL_TraceLine( src, end, dont_ignore_monsters, pl->edict(), &tr );
	if( tr.flFraction >= 1.0f )
	{
		// nothing on the line: a near-miss still connects (the hull check of the Counter-Strike knife)
		UTIL_TraceHull( src, end, dont_ignore_monsters, head_hull, pl->edict(), &tr );
		if( tr.flFraction < 1.0f )
		{
			out.hull = true;
			CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );
			if( !pHit || pHit->IsBSPModel())
			{
				const TraceResult hullTr = tr;
				FindHullIntersection( src, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, pl->edict());	// the point on the actual surface (the hull may have hit space)
				if(( tr.vecEndPos - src ).Length() > reach + kHullSlop )
					tr = hullTr;	// the refinement looked past the reach (the lines run to twice the hull distance): keep the hull contact
			}
		}
	}
	if( tr.flFraction >= 1.0f || !UTIL_IsValidEntity( tr.pHit ))
		return false;

	out.target = CBaseEntity::Instance( tr.pHit );
	if( !out.target )
		return false;
	out.dist = ( tr.vecEndPos - src ).Length();
	// anything that bleeds (a player, an NPC) is flesh; everything else the swing touches (the world, a breakable, a door) is a wall
	out.kind = out.target->BloodColor() != DONT_BLEED ? tf_melee::SlashResult::Flesh : tf_melee::SlashResult::Wall;
	return true;
}

int ApplyMeleeDamage( CBasePlayer *pl, const tf_melee::Def &d, const Hit &h, int damage )
{
	CBaseEntity *target = h.target;
	TraceResult &tr = *h.tr;
	const Vector dir = gpGlobals->v_forward;
	int dealt = 0;

	if( h.kind == tf_melee::SlashResult::Flesh )
	{
		EMIT_SOUND_DYN( ENT( pl->pev ), CHAN_ITEM, PickOne( d.hitSound, 4 ), 1.0f, ATTN_NORM, 0, 94 + RANDOM_LONG( 0, 15 ));
	}
	else
	{
		EMIT_SOUND_DYN( ENT( pl->pev ), CHAN_ITEM, d.wallSound, 1.0f, ATTN_NORM, 0, 98 + RANDOM_LONG( 0, 3 ));
		DecalGunshot( &tr, BULLET_PLAYER_CROWBAR, pl->GetGunPosition(), tr.vecEndPos );	// the shot decal of that material
	}

	// a dead body (a corpse), a weapon on the floor or a spectator takes nothing (they are not solid or cannot take damage); the world takes none
	if( target->pev->takedamage != DAMAGE_NO && target->IsAlive())
	{
		const float before = target->pev->health;
		if( h.kind == tf_melee::SlashResult::Flesh )
		{
			g_vecAttackDir = dir;
			SpawnBlood( tr.vecEndPos, target->BloodColor(), (float)damage );
			target->TraceBleed( (float)damage, dir, &tr, DMG_SLASH | DMG_NEVERGIB );
			if( target->IsMonster() || target->IsPlayer())
				static_cast<CBaseMonster *>( target )->m_LastHitGroup = HITGROUP_GENERIC;	// no head or limb: a slash does the same everywhere
		}
		target->TakeDamage( pl->pev, pl->pev, (float)damage, DMG_SLASH | DMG_NEVERGIB );
		const float after = target->pev->health;
		dealt = (int)( before - after + 0.5f );
		if( dealt < 0 )
			dealt = 0;
	}
	return dealt;
}

#ifdef TF_DEV_TESTS
namespace
{
Record g_records[kMaxRecords];
int g_recordTotal = 0;
}
int RecordTotal() { return g_recordTotal; }
const Record *RecordAt( int n ) { return ( n >= 0 && n < g_recordTotal && n >= g_recordTotal - kMaxRecords ) ? &g_records[n % kMaxRecords] : nullptr; }
void ResetRecords() { g_recordTotal = 0; }
#endif

tf_melee::SlashResult Slash( CBasePlayer *pl, const tf_melee::Def &d, const char *weaponCode )
{
	TraceResult tr;
	Hit h;
	const bool touched = TraceMelee( pl, d.slashReach, tr, h );
	const int damage = tf_melee::SlashDamage( d );
	int dealt = 0;
	float hpBefore = 0.0f, hpAfter = 0.0f;
	const char *cls = "-";
	int targetIdx = 0;

	if( touched )
	{
		cls = STRING( h.target->pev->classname );
		targetIdx = ENTINDEX( h.target->edict());
		hpBefore = h.target->pev->health;
		dealt = ApplyMeleeDamage( pl, d, h, damage );
		hpAfter = h.target->pev->health;
	}
	else
	{
		EMIT_SOUND_DYN( ENT( pl->pev ), CHAN_WEAPON, PickOne( d.slashSound, 2 ), 1.0f, ATTN_NORM, 0, 94 + RANDOM_LONG( 0, 15 ));	// the whoosh
	}

	const tf_melee::SlashResult result = touched ? h.kind : tf_melee::SlashResult::Miss;
	ALERT( at_aiconsole, "TFMELEE slash p=%d w=%s result=%s target=%d class=%s dist=%.1f hull=%d dmg=%d hp=%.0f->%.0f cycle=%.3f\n", pl->entindex(), weaponCode,
		tf_melee::SlashResultName( result ), targetIdx, cls, touched ? h.dist : 0.0f, h.hull ? 1 : 0, dealt, hpBefore, hpAfter, tf_melee::SlashCycle( d, result ));
#ifdef TF_DEV_TESTS
	Record &rec = g_records[g_recordTotal % kMaxRecords];
	rec.player = pl->entindex();
	rec.result = result;
	rec.target = targetIdx;
	rec.dealt = dealt;
	rec.dist = touched ? h.dist : 0.0f;
	rec.hull = h.hull;
	rec.cycle = tf_melee::SlashCycle( d, result );
	rec.time = gpGlobals->time;
	rec.hpBefore = hpBefore;
	rec.hpAfter = hpAfter;
	g_recordTotal++;
#endif
	return result;
}
}
