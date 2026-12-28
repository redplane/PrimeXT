/*
npc_base.cpp - Tactical Force P14c: CNpcBase (see npc_base.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_base.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_team.h"
#include "tf_corpse_support.h"
#include "npc/tf_npc_corpse.h"
#include "weapons/tf_ballistics.h"
#include "weapons.h"
#include "player.h"
#include "decals.h"
#include "studio.h"
#include <stdlib.h>
#include "tf_gore.h"

BEGIN_DATADESC( CNpcBase )
	// P14q: the shared fields moved from CNpcHuman (the same names; an old save keeps them in the CNpcHuman block, see Restore)
	DEFINE_FIELD( m_ability, FIELD_INTEGER ),
	DEFINE_FIELD( m_flNextFlinch, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLastSeen, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLastThink, FIELD_TIME ),
	DEFINE_FIELD( m_flTfLookNext, FIELD_TIME ),
	DEFINE_FIELD( m_flTfSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_bTfInvestigate, FIELD_INTEGER ),
	DEFINE_FIELD( m_vecTfInvestigate, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_vecTfLastOrigin, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_hTfHuntTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( m_flTfHuntUntil, FIELD_TIME ),
	DEFINE_FIELD( m_flTfHuntNone, FIELD_TIME ),
	DEFINE_FIELD( m_flTfHuntReplanAt, FIELD_TIME ),
	DEFINE_FIELD( m_iTfTeam, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfTeamSet, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfMission, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfMissionSet, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfDefendRadius, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfHuntAfter, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfLastContact, FIELD_TIME ),
	DEFINE_FIELD( m_vecTfAnchor, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_bTfAnchorSet, FIELD_INTEGER ),
	DEFINE_FIELD( m_iTfCorpse, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfSettled, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfFallSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfFeetDepth, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTfLastDeadThink, FIELD_TIME ),
	DEFINE_FIELD( m_flTfCorpseFailsafeAt, FIELD_TIME ),
	DEFINE_FIELD( m_flTfCorpseStart, FIELD_TIME ),
	DEFINE_FIELD( m_flTfCorpseRemoveAt, FIELD_TIME ),
	DEFINE_FUNCTION( CorpseThink ),
END_DATADESC()

void CNpcBase::SetMaxHealth( float value )
{
	if( !( value > 0.0f ))
		return;
	pev->max_health = value;
	if( pev->health > value )
		pev->health = value;
}

void CNpcBase::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "team" ))
	{
		SetTeam( atoi( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "max_health" ))
	{
		const float v = (float)atof( pkvd->szValue );
		if( v > 0.0f )
			pev->max_health = v;
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "mission" ))
	{
		tf_npc_mission::MissionMask m = 0;
		bool unknown = false;
		if( tf_npc_mission::Parse( pkvd->szValue, m, MissionNames(), &unknown ))
			SetMission( m );
		else
			ALERT( at_console, "TFNPC mission keyvalue '%s' has no valid name or number, using the default\n", pkvd->szValue );
		if( unknown )
			ALERT( at_console, "TFNPC mission unknown name in '%s' ignored\n", pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "defend_radius" ))
	{
		SetDefendRadius( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "hunt_after" ))
	{
		SetHuntAfter( (float)atof( pkvd->szValue ));
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "ability" ))
	{
		const unsigned long v = strtoul( pkvd->szValue, nullptr, 0 );
		if( v == 0 || v > 0x7Ful )
			ALERT( at_console, "TFNPC keyvalue ability=%s invalid, using the type default\n", pkvd->szValue );
		else
			m_ability = (tf_nav::AbilityMask)v;
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

int CNpcBase::TeamOf( CBaseEntity *pEntity )
{
	const CNpcBase *npc = pEntity ? dynamic_cast<CNpcBase *>( pEntity ) : nullptr;
	return npc ? npc->Team() : tf_npc_team::kNoTeam;	// players (and anything else) have no NPC team
}

int CNpcBase::IRelationship( CBaseEntity *pTarget )
{
	if( !pTarget )
		return R_NO;
	const bool isPlayer = pTarget->IsPlayer();
	const bool isNpc = !isPlayer && dynamic_cast<CNpcBase *>( pTarget ) != nullptr;
	if( !isPlayer && !isNpc )
		return BaseClass::IRelationship( pTarget );		// a Half-Life monster: the class table

	const bool alive = pTarget->pev->deadflag == DEAD_NO && pTarget->pev->health > 0 && !FBitSet( pTarget->pev->flags, FL_SPECTATOR );
	const CNpcBase *other = isNpc ? dynamic_cast<CNpcBase *>( pTarget ) : nullptr;
	const tf_npc_team::Party self = { m_iTfTeam, Faction() }, them = { TeamOf( pTarget ), other ? other->Faction() : tf_npc_team::kFactionNone };
	switch( tf_npc_team::Relationship( self, them, isNpc, alive ))
	{
	case tf_npc_team::Relation::Ally: return R_AL;
	case tf_npc_team::Relation::Enemy: return R_HT;
	default: return R_NO;
	}
}

BOOL CNpcBase::TF_MonsterAllowed( void )
{
	return tf_npc_spawner::Enabled() ? TRUE : FALSE;
}

// P14q: a save made before this task keeps the ability mask in the CNpcHuman block, which this class does not read: the type default stands in
int CNpcBase::Restore( CRestore &restore )
{
	const int ok = BaseClass::Restore( restore );
	if( ok && m_ability == 0 )
		m_ability = DefaultAbilities();
	return ok;
}

//=========================================================
// Damage: the player hit-group multipliers (P14c Q9)
//=========================================================
void CNpcBase::TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType )
{
	if( !pev->takedamage )
		return;
	// P15az.13: a blast is never a head, stomach or leg hit (generic, x1), as for the player
	const int hitgroup = tf_ballistics::EffectiveHitgroup( ptr->iHitgroup, ( bitsDamageType & DMG_BLAST ) != 0 );
	m_LastHitGroup = hitgroup;
	flDamage *= tf_ballistics::PlayerHitgroupMultiplier( hitgroup );
	SpawnBlood( ptr->vecEndPos, BloodColor(), flDamage );
	TraceBleed( flDamage, vecDir, ptr, bitsDamageType );
	AddMultiDamage( pevAttacker, this, flDamage, bitsDamageType );
}

int CNpcBase::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	const int took = BaseClass::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );
	if( took )
		NoteContact();		// P14f: damage taken
	if( took && pev->deadflag == DEAD_NO && m_hEnemy == nullptr && !FNullEnt( pevAttacker ) && ( pevAttacker->flags & ( FL_CLIENT | FL_MONSTER )))
	{
		CBaseEntity *pAttacker = CBaseEntity::Instance( pevAttacker );
		if( pAttacker && IRelationship( pAttacker ) == R_HT )
		{
			m_vecTfInvestigate = m_vecEnemyLKP;		// hurt by someone it has not seen: look in the direction of the hit
			m_bTfInvestigate = 1;
		}
	}
	return took;
}

//=========================================================
// P14h: corpse removal
//=========================================================
void CNpcBase::Killed( entvars_t *pevAttacker, int iGib )
{
	if( !HasMemory( bits_MEMORY_KILLED ))
		m_navFollower.Clear();		// P14q: every type stops following its path when it dies (CNpcHuman did it after dropping the weapon)
	const bool first = !HasMemory( bits_MEMORY_KILLED );
	if( first )
		m_flTfFeetDepth = -pev->mins.z;		// P14r: the living hull (0 for a feet origin, 36 / 18 for a player-model NPC)
	// P15bp.1: no gibs ever (tf_gore::kGibs false): the NPC always dies normally and keeps the corpse set-up below. CBaseMonster::Killed logs the refusal once.
	const bool gibbed = tf_gore::kGibs && first && ShouldGibMonster( iGib );
	BaseClass::Killed( pevAttacker, iGib );
	if( first && !gibbed && !FBitSet( pev->flags, FL_KILLME ))
	{
		// P14r fix (2026-12-02, human: "right after the NPC dies, don't make it block the way"): the body keeps its footprint but is 1 u high from the moment
		// it dies (the Half-Life corpse box, set only when the death animation ended), so the living walk over it at once. The bottom stays where it was:
		// the fall while dying, SettleCorpse and the client grounding (curstate.mins) are unchanged.
		UTIL_SetSize( pev, Vector( pev->mins.x, pev->mins.y, pev->mins.z ), Vector( pev->maxs.x, pev->maxs.y, pev->mins.z + 1.0f ));
		UTIL_SetOrigin( this, GetAbsOrigin());
	}
	if( first )
		FreeNavAroundBody( "died" );
	// a gibbed NPC is removed by the Half-Life code; a second Killed call keeps the first one's times
	if( first && !gibbed && m_iTfCorpse == 0 && !FBitSet( pev->flags, FL_KILLME ))
	{
		m_iTfCorpse = 1;
		m_flTfCorpseFailsafeAt = gpGlobals->time + tf_npc::kCorpseFailsafe;
	}
}

// P14r fix (2026-12-02, human report "when an NPC is dead, free the waypoint"): NPCs that bumped into this one (alive or dying) may have learned the links around
// it as blocked; with the body gone (or lying flat) the spot is free again, so the failures on every link from or to a node within 128 u are forgotten
// map-wide (every ability set) and in every NPC's own 30 s blacklist. Run when it dies and once more when the body lies flat (DEAD_DEAD).
void CNpcBase::FreeNavAroundBody( const char *why )
{
	if( !tf_nav_world::Loaded())
		return;
	int nodes[64];
	int nodeCount = 0;
	const int cleared = tf_nav_world::ForgetNear( FeetPos(), 128.0f, nodes, 64, nodeCount );
	int own = 0;
	for( int i = 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free || !( ed->v.flags & FL_MONSTER ))
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		CNpcBase *npc = e ? dynamic_cast<CNpcBase *>( e ) : nullptr;
		if( npc )
			own += npc->ForgetNavNodes( nodes, nodeCount );
	}
	if( tf_npc_spawner::DebugLevel() >= 1 || cleared > 0 )
		ALERT( at_console, "TFNAV freed idx=%d (%s) nodes=%d learned=%d blacklist=%d\n", entindex(), why, nodeCount, cleared, own );
}

void CNpcBase::MonsterThink( void )
{
	BaseClass::MonsterThink();
	if( pev->deadflag == DEAD_DEAD && !m_bTfNavFreed )
	{
		m_bTfNavFreed = 1;
		FreeNavAroundBody( "lies flat" );
	}
	if( pev->deadflag == DEAD_DYING && !m_bTfSettled )
	{
		const float now = gpGlobals->time;
		const float dt = ( m_flTfLastDeadThink > 0.0f && now > m_flTfLastDeadThink ) ? ( now - m_flTfLastDeadThink ) : 0.1f;
		m_flTfLastDeadThink = now;
		SettleCorpse( false, dt );		// P14o: a body hanging on an edge falls while it dies
	}
	// the animation did not end in time: start the count anyway (the think still runs)
	if( m_iTfCorpse == 1 && tf_npc::CorpseFailsafeDue( gpGlobals->time, m_flTfCorpseFailsafeAt, false ))
		ArmCorpseTimer( gpGlobals->time );
}

void CNpcBase::ArmCorpseTimer( float animEndTime )
{
	m_iTfCorpse = 2;
	m_flTfCorpseStart = animEndTime;
	const float at = tf_npc::CorpseRemoveAt( animEndTime, tf_npc_spawner::CorpseTime() );	// the setting is read once, here
	if( at < 0.0f )
	{
		m_flTfCorpseRemoveAt = 0.0f;	// kept
		return;
	}
	m_flTfCorpseRemoveAt = at;
	SetThink( &CNpcBase::CorpseThink );
	pev->nextthink = at;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC corpse armed idx=%d at=%.2f in=%.1f\n", entindex(), at, at - gpGlobals->time );
}

void CNpcBase::CorpseThink( void )
{
	ALERT( at_console, "TFNPC corpse removed idx=%d after=%.1f\n", entindex(), gpGlobals->time - m_flTfCorpseStart );
	UTIL_Remove( this );
}

//=========================================================
// P14o: a dead human NPC lies on the floor under it (every NPC type: this is the shared base)
//=========================================================
void CNpcBase::SettleCorpse( bool instant, float dt )
{
	const bool enabled = tf_npc_spawner::CorpseGroundEnabled();
	if( !enabled && !instant )
		return;
	// the floor straight below the centre of the body (world only; start above the origin so a sunk body is found too)
	TraceResult tr;
	const Vector org = GetAbsOrigin();
	float startUp = 24.0f;
	UTIL_TraceLine( org + Vector( 0, 0, startUp ), org - Vector( 0, 0, tf_npc::kCorpseMaxDrop ), ignore_monsters, edict(), &tr );
	if( tr.fStartSolid || tr.flFraction >= 1.0f )
	{
		startUp = 72.0f;
		UTIL_TraceLine( org + Vector( 0, 0, startUp ), org - Vector( 0, 0, tf_npc::kCorpseMaxDrop ), ignore_monsters, edict(), &tr );
	}
	if( tr.fAllSolid || tr.fStartSolid || tr.flFraction >= 1.0f )
	{
		if( instant )
			m_bTfSettled = 1;
		return;
	}
	const float floorZ = tr.vecEndPos.z + m_flTfFeetDepth;	// the origin height that puts the lowest point of the living box on the floor (P14r: not the dead box)
	const bool wasOnGround = FBitSet( pev->flags, FL_ONGROUND ) != 0;
	const float gap = org.z - floorZ;
	if( instant )
	{
		m_bTfSettled = 1;
		if( enabled && !tf_npc::CorpseGrounded( gap ))
		{
			UTIL_SetOrigin( this, Vector( org.x, org.y, floorZ ));
			pev->velocity = g_vecZero;
		}
		if( enabled )
			pev->flags |= FL_ONGROUND;
		tf_npc_spawner::NoteCorpse( GetAbsOrigin() - Vector( 0, 0, m_flTfFeetDepth ));		// P14r: the floor point under the body (the origin itself for a feet origin)
		float restBefore = 0.0f, restAfter = 0.0f, rdz = 0.0f;
		// the rest move: the lowest bone onto what is under it (the P14o move, repeated up to 4 passes for a centred-origin body); run after the ground and again after a relocation
		auto restMove = [&]( bool first )
		{
			const float before = BodyRestClearance();
			if( first )
				restBefore = before;
			if( before >= 9000.0f )
				return;
			float move = tf_npc::CorpseRestMove( before );
			if( move != 0.0f )
			{
				UTIL_SetOrigin( this, GetAbsOrigin() - Vector( 0, 0, move ));
				pev->velocity = g_vecZero;
			}
			rdz += move;
			restAfter = BodyRestClearance();
			// P14r: raising the body can bring another bone over a higher step (a stair, a ramp): the move is repeated (at most 4 passes) until no bone is below the surface under it
			for( int pass = 0; pass < 4 && restAfter < -0.5f && ( m_flTfFeetDepth > 0.0f || !first ); pass++ )		// only a centred-origin body (the Black Ops keeps the single P14o move), and every body after a relocation
			{
				const float rdz2 = tf_npc::CorpseRestMove( restAfter );
				if( rdz2 == 0.0f )
					break;
				UTIL_SetOrigin( this, GetAbsOrigin() - Vector( 0, 0, rdz2 ));
				pev->velocity = g_vecZero;
				rdz += rdz2;
				restAfter = BodyRestClearance();
			}
		};
		if( enabled )
			restMove( true );
		// P15o phase B: a corpse on a support too thin for it (a narrow ledge) goes to the floor below. P15cq.2a: so does one whose box is supported but whose lying bones all hang over a drop
		// (the rest move is capped, it left such a body in the air): it is moved off along the way its bones lie.
		bool relocated = enabled && tf_corpse_support::Relocate( this );
		if( enabled && !relocated && restAfter > 2.0f && restAfter < 9000.0f )
		{
			Vector mean = g_vecZero;
			const int bones = BoneScanCount();
			for( int bone = 0; bone < bones; bone++ )
			{
				Vector bo, ba;
				GetBonePosition( bone, bo, ba );
				mean = mean + bo;
			}
			Vector dir = mean * ( 1.0f / bones ) - GetAbsOrigin();
			dir.z = 0.0f;
			if( dir.Length() > 8.0f )
			{
				dir = dir.Normalize();
				relocated = tf_corpse_support::Relocate( this, &dir );
			}
		}
		if( relocated )
		{
			// the body now stands on another floor; put it on THAT floor (origin at floor + the feet depth) and let it rest there as well. Before, nothing re-grounded it and a body
			// relocated off a ledge hung 14 u or more above the lower floor (the hull used to find the floor is not the body's box).
			const Vector at = GetAbsOrigin();
			TraceResult t2;
			UTIL_TraceLine( at + Vector( 0, 0, 24.0f ), at - Vector( 0, 0, tf_npc::kCorpseMaxDrop ), ignore_monsters, edict(), &t2 );
			if( !t2.fAllSolid && !t2.fStartSolid && t2.flFraction < 1.0f )
			{
				const float groundZ = t2.vecEndPos.z + m_flTfFeetDepth;
				if( !tf_npc::CorpseGrounded( at.z - groundZ ))
				{
					UTIL_SetOrigin( this, Vector( at.x, at.y, groundZ ));
					pev->velocity = g_vecZero;
				}
				restMove( false );
			}
		}
		// still in the air (the 48 u cap of one rest move, no floor to move off to): the body falls to what is under its bones, whatever the distance, never left hanging
		if( enabled && restAfter > 0.5f && restAfter < 9000.0f )
		{
			UTIL_SetOrigin( this, GetAbsOrigin() - Vector( 0, 0, restAfter < tf_npc::kCorpseMaxDrop ? restAfter : tf_npc::kCorpseMaxDrop ));
			pev->velocity = g_vecZero;
			rdz += restAfter;
			restAfter = BodyRestClearance();
		}
		float lowBone = 9999.0f;		// the lowest of all bone origins (a lying body: about the thickness of the body above the floor)
		const int boneCount = BoneScanCount();
		for( int bone = 0; bone < boneCount; bone++ )
		{
			Vector bo, ba;
			GetBonePosition( bone, bo, ba );
			if( bo.z - tr.vecEndPos.z < lowBone ) lowBone = bo.z - tr.vecEndPos.z;
		}
		float lowFoot = 9999.0f;		// the lowest foot bone above the floor after the settle (the drawn sole height)
		for( int bone : { 4, 5, 8, 9 } )
		{
			Vector bo, ba;
			GetBonePosition( bone, bo, ba );
			if( bo.z - tr.vecEndPos.z < lowFoot )
				lowFoot = bo.z - tr.vecEndPos.z;
		}
		float restClear = 9999.0f;		// P14o: the lowest body point above the floor UNDER ITS OWN position (every bone, radius kCorpseBoneRadius)
		for( int bone = 0; bone < boneCount; bone++ )
		{
			Vector bo, ba;
			GetBonePosition( bone, bo, ba );
			TraceResult tb;
			UTIL_TraceLine( bo + Vector( 0, 0, 24 ), bo - Vector( 0, 0, 200 ), ignore_monsters, edict(), &tb );
			if( tb.fStartSolid || tb.flFraction >= 1.0f ) continue;
			const float c = bo.z - 3.5f - tb.vecEndPos.z;
			if( c < restClear ) restClear = c;
		}
		ALERT( at_console, "TFNPC corpse rest idx=%d clearance=%.1f\n", entindex(), restClear );
		ALERT( at_console, "TFNPC corpse settled idx=%d gap=%.1f after=%.1f lowfoot=%.1f lowbone=%.1f floorz=%.1f moved=%d seq=%d onground_before=%d restbefore=%.1f restmove=%.1f restafter=%.1f\n", entindex(), gap, GetAbsOrigin().z - floorZ, lowFoot, lowBone,
			tr.vecEndPos.z, ( enabled && !tf_npc::CorpseGrounded( gap )) ? 1 : 0, pev->sequence, wasOnGround ? 1 : 0, restBefore, rdz, restAfter );
		return;
	}
	// while dying: only a body that rests on the box (FL_ONGROUND) hangs; one in the air is already falling by the engine's gravity
	if( !FBitSet( pev->flags, FL_ONGROUND ))
		return;
	const float step = tf_npc::CorpseFallStep( gap, m_flTfFallSpeed, dt );
	if( step != 0.0f )
		UTIL_SetOrigin( this, Vector( org.x, org.y, org.z - step ));
}

// P14o: the lowest point of the lying body above the floor UNDER ITS OWN position: every bone origin minus tf_npc::kCorpseBoneRadius against a
// world trace straight down at that bone. 0 = the body touches a step / ramp / floor; < 0 = part of it is inside the floor (a higher step);
// > 0 = it hangs. 10000 when no bone could be traced.
float CNpcBase::BodyRestClearance( void )
{
	float rest = 10000.0f;
	const int boneCount = BoneScanCount();
	for( int bone = 0; bone < boneCount; bone++ )
	{
		Vector bo, ba;
		GetBonePosition( bone, bo, ba );
		TraceResult tb;
		UTIL_TraceLine( bo + Vector( 0, 0, 24 ), bo - Vector( 0, 0, 200 ), ignore_monsters, edict(), &tb );
		if( tb.fStartSolid || tb.flFraction >= 1.0f ) continue;
		const float c = bo.z - tf_npc::kCorpseBoneRadius - tb.vecEndPos.z;
		if( c < -tf_npc::kCorpseIgnoreSink ) continue;	// deep inside a wall or an overhang above, not a floor under the body
		if( c < rest ) rest = c;
	}
	return rest;
}

// P14r: the bone scans cover the bones of the model, at most kCorpseBoneScan (27, massn.mdl); a smaller model (zombie.mdl: 24) must not read bones that are not there
int CNpcBase::BoneScanCount( void )
{
	constexpr int kCorpseBoneScan = 27;
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( ENT( pev ));
	const int n = hdr ? hdr->numbones : kCorpseBoneScan;
	return n < kCorpseBoneScan ? ( n < 1 ? 1 : n ) : kCorpseBoneScan;
}

Activity CNpcBase::GetDeathActivity( void )
{
	const int forced = tf_npc_spawner::ForcedDeathActivity();
	return forced > 0 ? (Activity)forced : BaseClass::GetDeathActivity();
}
