/*
tf_player_melee.cpp - Tactical Force P15as: the server swing of a melee weapon (see tf_player_melee.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "tf_killcam_server.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#include "gamerules.h"
#include "basemonster.h"
#include "tf_player_melee.h"
#include "tf_ghost_server.h"
#include "tf_ghost_rules.h"
#include "tf_shield_server.h"
#include "tf_zombie_server.h"
#include "tf_hitbox_pose.h"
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

// P15as.4: a bot's knife against a real (human) player does +40 %; the facts of the hit, never a flag set by the bot
bool BotBonusApplies( CBasePlayer *pl, CBaseEntity *target )
{
	return FBitSet( pl->pev->flags, FL_FAKECLIENT ) && target && target->IsPlayer() && !FBitSet( target->pev->flags, FL_FAKECLIENT );
}

#ifdef TF_DEV_TESTS
enum { kSoundNone = 0, kSoundShield, kSoundShieldFlesh, kSoundFlesh, kSoundWall };
int g_lastSound = kSoundNone;
#endif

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
	tf_hitbox_pose::ShotScope hitScope( pl, &src, &end, 1, 20.0f );	// P15ct.9: the drawn limbs the line or its hull can touch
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

int ApplyMeleeDamage( CBasePlayer *pl, const tf_melee::Def &d, const Hit &h, int damage, const char *fleshSound )
{
	CBaseEntity *target = h.target;
	TraceResult &tr = *h.tr;
	const Vector dir = gpGlobals->v_forward;
	int dealt = 0;
	damage = tf_melee::BotBonusDamage( damage, FBitSet( pl->pev->flags, FL_FAKECLIENT ) != 0, BotBonusApplies( pl, target ));
	const int bloodDamage = damage;	// the blood is the blood of the knife's own damage (before the back multiplier)
	const float hpStart = target->pev->health;
	const bool live = target->pev->takedamage != DAMAGE_NO && target->IsAlive();
	// P15cu.5 (Q10): a living ghost's knife does x 1.5 on a Special Force player from behind (the value stays a float from here: 35 -> 52.5, a full stab 80 -> 120)
	float rearOff = -1.0f;
	const float mult = ( h.kind == tf_melee::SlashResult::Flesh && live ) ? tf_ghost_server::KnifeMultiplierFor( pl, target, rearOff ) : 1.0f;
	const float baseDamage = (float)damage * mult;
	float dmg = baseDamage;
	// P15cu.5 (Q7b): the victim's shield (in hand or on the back) is tested here, before any sound: a knife hit it stops or reduces plays the shield hit at the contact point
	tf_shield_server::MeleeStop stop;
	stop.crossed = false;
	if( h.kind == tf_melee::SlashResult::Flesh && live && tf_shield_server::MeleeOnShield( target, pl, dmg, stop ))
		dmg = stop.after;
	const bool stoppedAll = stop.crossed && dmg < 1.0f;	// nothing left: no flesh sound, no blood, no pain
#ifdef TF_DEV_TESTS
	g_lastSound = h.kind == tf_melee::SlashResult::Flesh ? ( stop.crossed ? ( stoppedAll ? kSoundShield : kSoundShieldFlesh ) : kSoundFlesh ) : kSoundWall;
#endif

	if( h.kind == tf_melee::SlashResult::Flesh )
	{
		if( !stoppedAll )
			EMIT_SOUND_DYN( ENT( pl->pev ), CHAN_ITEM, fleshSound ? fleshSound : PickOne( d.hitSound, 4 ), 1.0f, ATTN_NORM, 0, 94 + RANDOM_LONG( 0, 15 ));
	}
	else
	{
		EMIT_SOUND_DYN( ENT( pl->pev ), CHAN_ITEM, d.wallSound, 1.0f, ATTN_NORM, 0, 98 + RANDOM_LONG( 0, 3 ));
		DecalGunshot( &tr, BULLET_PLAYER_CROWBAR, pl->GetGunPosition(), tr.vecEndPos );	// the shot decal of that material
	}

	// a dead body (a corpse), a weapon on the floor or a spectator takes nothing (they are not solid or cannot take damage); the world takes none
	if( live && !stoppedAll )
	{
		const float before = target->pev->health;
		if( h.kind == tf_melee::SlashResult::Flesh )
		{
			g_vecAttackDir = dir;
			SpawnBlood( tr.vecEndPos, target->BloodColor(), (float)bloodDamage );
			target->TraceBleed( (float)bloodDamage, dir, &tr, DMG_SLASH | DMG_NEVERGIB );
			if( target->IsMonster() || target->IsPlayer())
				static_cast<CBaseMonster *>( target )->m_LastHitGroup = HITGROUP_GENERIC;	// no head or limb: a slash does the same everywhere
		}
		// P15ci.3 (Z14): a zombie's hand on a living human infects him at once, armour and hit group ignored: the hit does no damage (the blood and the sound above played)
		if( h.kind == tf_melee::SlashResult::Flesh && tf_zombie_server::OnMeleeHit( pl, target, fleshSound != nullptr ) == tf_zombie_server::MeleeHit::Handled )
			return 0;
		{
			tf_shield_server::MeleeFiltered applied;	// the shield was applied above: TakeDamage's own shield hook leaves a knife alone
			target->TakeDamage( pl->pev, pl->pev, dmg, DMG_SLASH | DMG_NEVERGIB );
		}
		const float after = target->pev->health;
		dealt = (int)( before - after + 0.5f );
		if( dealt < 0 )
			dealt = 0;
	}
	// P15cu.5 (D5.6): one line per ghost knife hit on a Special Force player (both builds)
	if( rearOff >= 0.0f )
		ALERT( at_console, "TFGHOST knife attacker=%d victim=%d kind=%s angle=%.1f behind=%d mult=%.1f base=%.1f after-shield=%.1f hp=%.0f->%.0f\n", pl->entindex(), target->entindex(), fleshSound ? "stab" : "slash",
			rearOff, mult > 1.0f ? 1 : 0, mult, baseDamage, dmg, hpStart, target->pev->health );
	return dealt;
}

#ifdef TF_DEV_TESTS
const char *DevLastSound() { return g_lastSound == kSoundShield ? "shield" : g_lastSound == kSoundShieldFlesh ? "shield+flesh" : g_lastSound == kSoundFlesh ? "flesh" : g_lastSound == kSoundWall ? "wall" : "none"; }
namespace
{
Record g_records[kMaxRecords];
int g_recordTotal = 0;
StabRecord g_stabRecords[kMaxRecords];
int g_stabRecordTotal = 0;
float g_swingTimes[kMaxRecords];
int g_swingTotal = 0;
}
int StabSwingTotal() { return g_swingTotal; }
float StabSwingTime( int n ) { return ( n >= 0 && n < g_swingTotal && n >= g_swingTotal - kMaxRecords ) ? g_swingTimes[n % kMaxRecords] : 0.0f; }
int StabRecordTotal() { return g_stabRecordTotal; }
const StabRecord *StabRecordAt( int n ) { return ( n >= 0 && n < g_stabRecordTotal && n >= g_stabRecordTotal - kMaxRecords ) ? &g_stabRecords[n % kMaxRecords] : nullptr; }
void ResetStabRecords() { g_stabRecordTotal = 0; g_swingTotal = 0; }
int RecordTotal() { return g_recordTotal; }
const Record *RecordAt( int n ) { return ( n >= 0 && n < g_recordTotal && n >= g_recordTotal - kMaxRecords ) ? &g_records[n % kMaxRecords] : nullptr; }
void ResetRecords() { g_recordTotal = 0; }
#endif

tf_melee::SlashResult Slash( CBasePlayer *pl, const tf_melee::Def &dIn, const char *weaponCode )
{
	const tf_melee::Def d = tf_zombie_server::HandDef( pl, dIn );	// P15ci.2: a zombie's hand has its own swing, hit and wall sounds
	tf_ghost_server::OnStrike( pl );	// P15cf.7: a ghost that slashes is seen at 10 % for 1 s
	tf_zombie_server::OnStrike( pl );	// P15ci.8: a zombie's swing (hit or miss) holds his healing for 3 s
	if( pl->m_pActiveItem ) tf_killcam_server::OnShot( pl, pl->m_pActiveItem->iWeaponID());	// P15ca.14: the slash sound in a killcam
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
	const bool botBonus = touched && BotBonusApplies( pl, h.target );
	ALERT( at_aiconsole, "TFMELEE slash p=%d w=%s result=%s target=%d class=%s dist=%.1f hull=%d dmg=%d hp=%.0f->%.0f cycle=%.3f bot-bonus=%d bot=%d attack2=0\n", pl->entindex(), weaponCode,
		tf_melee::SlashResultName( result ), targetIdx, cls, touched ? h.dist : 0.0f, h.hull ? 1 : 0, dealt, hpBefore, hpAfter, tf_melee::SlashCycle( d, result ), botBonus ? 1 : 0, FBitSet( pl->pev->flags, FL_FAKECLIENT ) ? 1 : 0 );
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

namespace
{
void LogStab( CBasePlayer *pl, const char *weaponCode, tf_melee::SlashResult result, int targetIdx, float dist, float reach, float elapsed, float progress, int dealt, float hpBefore, float hpAfter )
{
	ALERT( at_aiconsole, "TFMELEE stab p=%d w=%s result=%s target=%d dist=%.1f reach=%.1f elapsed=%.3f progress=%.3f dmg=%d hp=%.0f->%.0f bot=%d\n", pl->entindex(), weaponCode,
		tf_melee::SlashResultName( result ), targetIdx, dist, reach, elapsed, progress, dealt, hpBefore, hpAfter, FBitSet( pl->pev->flags, FL_FAKECLIENT ) ? 1 : 0 );
#ifdef TF_DEV_TESTS
	StabRecord &rec = g_stabRecords[g_stabRecordTotal % kMaxRecords];
	rec.player = pl->entindex();
	rec.result = result;
	rec.target = targetIdx;
	rec.dealt = dealt;
	rec.dist = dist;
	rec.reach = reach;
	rec.elapsed = elapsed;
	rec.progress = progress;
	rec.time = gpGlobals->time;
	rec.hpBefore = hpBefore;
	rec.hpAfter = hpAfter;
	g_stabRecordTotal++;
#endif
}
}

void StabSwing( CBasePlayer *pl, const tf_melee::Def &dIn, const char *weaponCode )
{
	const tf_melee::Def d = tf_zombie_server::HandDef( pl, dIn );	// P15ci.2
	tf_ghost_server::OnStrike( pl );	// P15cf.7: a ghost that stabs is seen at 10 % for 1 s
	tf_zombie_server::OnStrike( pl );	// P15ci.8
	if( pl->m_pActiveItem ) tf_killcam_server::OnShot( pl, pl->m_pActiveItem->iWeaponID());	// P15ce.4: a stab kill has the same shot record as a slash kill
	EMIT_SOUND_DYN( ENT( pl->pev ), CHAN_WEAPON, PickOne( d.slashSound, 2 ), 1.0f, ATTN_NORM, 0, 94 + RANDOM_LONG( 0, 15 ));	// the whoosh, as a slash that misses
	ALERT( at_aiconsole, "TFMELEE stab swing p=%d w=%s bot=%d\n", pl->entindex(), weaponCode, FBitSet( pl->pev->flags, FL_FAKECLIENT ) ? 1 : 0 );
#ifdef TF_DEV_TESTS
	g_swingTimes[g_swingTotal % kMaxRecords] = gpGlobals->time;
	g_swingTotal++;
#endif
}

bool Stab( CBasePlayer *pl, const tf_melee::Def &dIn, float elapsed, float prevElapsed, float fps, const char *weaponCode )
{
	const tf_melee::Def d = tf_zombie_server::HandDef( pl, dIn );	// P15ci.2
	const float reach = tf_melee::StabReachAt( d, elapsed, fps );
	TraceResult tr;
	Hit h;
	if( !TraceMelee( pl, reach, tr, h ))
		return false;
	float dist = h.dist;
	// the blade reaches what the trace found only when its reach is there: a hull near-miss contact the refinement put past the current reach is not touched yet (a later probe, with the
	// blade further out, finds it); float noise of the trace is no reason to refuse
	if( dist > reach + 0.05f )
		return false;
	if( dist > d.stabReach )
		dist = d.stabReach;
	// the blade first reached `dist` at tBlade: a target that was already there gets the progress of that moment (the same damage whatever the frame rate); one that moved into
	// the blade since the last probe gets the progress of the last probe; never a moment that has not happened yet (a hull contact is refined past the blade)
	float tProgress = tf_melee::BladeTimeFor( d, dist, fps );
	if( tProgress < prevElapsed )
		tProgress = prevElapsed;
	if( tProgress > elapsed )
		tProgress = elapsed;
	const float progress = tf_melee::StabProgressAt( d, tProgress, fps );
	const int damage = tf_melee::StabDamage( d, dist, progress );
	const float hpBefore = h.target->pev->health;
	const int dealt = ApplyMeleeDamage( pl, d, h, damage, d.stabSound );
	LogStab( pl, weaponCode, h.kind, ENTINDEX( h.target->edict()), dist, reach, elapsed, progress, dealt, hpBefore, h.target->pev->health );
	return true;
}

void StabMiss( CBasePlayer *pl, const tf_melee::Def &d, const char *weaponCode, float elapsed )
{
	LogStab( pl, weaponCode, tf_melee::SlashResult::Miss, 0, 0.0f, d.stabReach, elapsed, 0.0f, 0, 0.0f, 0.0f );
}
}
