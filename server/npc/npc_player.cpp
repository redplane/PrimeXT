/*
npc_player.cpp - Tactical Force P14r: CBaseNpcPlayer (see npc_player.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_player.h"
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_aim.h"
#include "npc/tf_npc_weapon.h"
#include "monsterevent.h"
#include "weapons.h"
#include "animation.h"
#include "studio.h"
#include "bs_defs.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

using namespace tf_nav;

BEGIN_DATADESC( CBaseNpcPlayer )
	DEFINE_FIELD( m_iszTfModel, FIELD_STRING ),
	DEFINE_FIELD( m_iszTfModelUse, FIELD_STRING ),
	DEFINE_FIELD( m_iTfHandWeaponId, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfDucked, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfForceDuck, FIELD_INTEGER ),
	DEFINE_FIELD( m_bTfAutoDuck, FIELD_INTEGER ),
	DEFINE_FIELD( m_flTfNextPain, FIELD_TIME ),
	DEFINE_FIELD( m_flTfNextAlert, FIELD_TIME ),
END_DATADESC()

const tf_npc_player::PlayerNpcType &CBaseNpcPlayer::Row( void ) const
{
	const tf_npc_player::PlayerNpcType *t = tf_npc_player::FindByClassname( STRING( pev->classname ));
	return t ? *t : tf_npc_player::At( 0 );
}

tf_nav::AbilityMask CBaseNpcPlayer::DefaultAbilities( void ) const { return Row().abilities; }
int CBaseNpcPlayer::Faction( void ) const { return Row().faction; }
float CBaseNpcPlayer::WantedSpeed( bool run ) const { return run ? Row().runSpeed : Row().walkSpeed; }

void CBaseNpcPlayer::InfoGun( const char *&weapon, int &clip, int &reserve ) const
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfHandWeaponId );
	weapon = e ? e->code : "none";
	clip = -1;
	reserve = -1;
}

//=========================================================
// Keyvalues, precache, spawn
//=========================================================
void CBaseNpcPlayer::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "model" ))
	{
		m_iszTfModel = ALLOC_STRING( pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else if( FStrEq( pkvd->szKeyName, "ability" ))
	{
		m_bTfAbilityKv = 1;		// a map keyvalue overrides the row (the base parses it)
		BaseClass::KeyValue( pkvd );
	}
	else if( FStrEq( pkvd->szKeyName, "health" ))
	{
		const float v = (float)atof( pkvd->szValue );
		if( v > 0.0f )
			pev->max_health = v;
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

// the model keyvalue against the row model (once; saved): a missing override file is logged once and the default is used
void CBaseNpcPlayer::ChooseModel( void )
{
	if( !FStringNull( m_iszTfModelUse ))
		return;
	const char *def = Row().model;
	const char *use = def;
	if( !FStringNull( m_iszTfModel ) && *STRING( m_iszTfModel ) && strcmp( STRING( m_iszTfModel ), def ))
	{
		if( tf_npc_spawner::ModelPresent( STRING( m_iszTfModel )))
			use = STRING( m_iszTfModel );
		else
			ALERT( at_console, "TFNPC model missing idx=%d file=%s, using %s\n", entindex(), STRING( m_iszTfModel ), def );
	}
	if( use == def && !tf_npc_spawner::ModelPresent( def ))
	{
		ALERT( at_console, "TFNPC spawn skipped: %s is missing (run scripts\\import-dev-assets.bat)\n", def );
		return;		// m_iszTfModelUse stays null: Spawn removes the entity
	}
	m_iszTfModelUse = ALLOC_STRING( use );
}

void CBaseNpcPlayer::Precache( void )
{
	ChooseModel();
	if( FStringNull( m_iszTfModelUse ))
		return;
	PRECACHE_MODEL( (char *)STRING( m_iszTfModelUse ));
	PRECACHE_SOUND( "common/bodydrop1.wav" );
	PRECACHE_SOUND( "common/bodydrop2.wav" );
	PRECACHE_SOUND( "common/bodydrop3.wav" );
	PRECACHE_SOUND( "common/bodydrop4.wav" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m_iTfHandWeaponId );
	if( e )
		PRECACHE_MODEL( (char *)e->playerModel );
}

void CBaseNpcPlayer::Spawn( void )
{
	const tf_npc_player::PlayerNpcType &row = Row();
	// the engine side of the map keyvalues "model", "health", "max_health" and "team" (entvars fields) is applied before KeyValue is called, so these are read here
	if( !FStringNull( pev->model ) && FStringNull( m_iszTfModel ) && FStringNull( m_iszTfModelUse ))
		m_iszTfModel = pev->model;
	if( !( pev->max_health > 0.0f ) && pev->health > 0.0f )
		pev->max_health = pev->health;
	if( !TeamWasSet() && pev->team != 0 )
		SetTeam( pev->team );		// team 0 cannot be chosen by a map keyvalue (it is the entvars default); -1 and 1 and up can
	ChooseModel();
	if( FStringNull( m_iszTfModelUse ))
	{
		UTIL_Remove( this );
		return;
	}
	Precache();
	SET_MODEL( ENT( pev ), STRING( m_iszTfModelUse ));
	UTIL_SetSize( pev, VEC_HULL_MIN, VEC_HULL_MAX );		// the origin is the centre of the hull, like a player

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_STEP;
	m_bloodColor = BLOOD_COLOR_RED;
	if( !( pev->max_health > 0.0f ))
		pev->max_health = row.maxHealth;
	pev->health = pev->max_health;
	pev->view_ofs = VEC_VIEW;
	m_flFieldOfView = 0.5f;
	m_MonsterState = MONSTERSTATE_NONE;
	m_bTfDucked = 0;
	if( !TeamWasSet())
		m_iTfTeam = row.defaultTeam;
	if( !MissionWasSet())
		m_iTfMission = row.defaultMission;
	if( m_flTfDefendRadius < 0.0f )
		m_flTfDefendRadius = tf_npc_spawner::DefendRadius();
	if( m_flTfHuntAfter < 0.0f )
		m_flTfHuntAfter = tf_npc_spawner::HuntAfter();
	m_flTfLastContact = gpGlobals->time;
	if( !AnchorWasSet())
	{
		TraceResult tr;
		const Vector o = GetAbsOrigin();
		UTIL_TraceLine( o + Vector( 0, 0, 40 ), o - Vector( 0, 0, 300 ), ignore_monsters, edict(), &tr );
		SetAnchor( tr.fStartSolid ? o : tr.vecEndPos );
	}
	if( !m_bTfAbilityKv )
		m_ability = row.abilities;		// the CNpcBase default (walk | run) is no choice: the type row decides unless the map said so
	if( m_iTfHandWeaponId != 0 )
	{
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( m_iTfHandWeaponId );
		if( w )
			pev->weaponmodel = MAKE_STRING( w->playerModel );
	}
	SpawnExtras();

	MonsterInit();
	if( FBitSet( pev->flags, FL_KILLME ))
		return;
	{
		const tf_npc_weapon::CombatStyle &style = tf_npc_weapon::StyleFor( tf_npc::WeaponPose::Smg );	// the Black Ops sight and reaction (D10)
		m_flDistLook = style.sightRange;
		m_flDistTooFar = ( style.sightRange > style.engageRange ? style.sightRange : style.engageRange ) + 64.0f;
	}
	pev->view_ofs = VEC_VIEW;		// MonsterInit took the model's eye position
	pev->gaitsequence = 0;
	SetYawSpeed();

	char abil[64], mission[64];
	FormatAbilities( m_ability, abil, sizeof( abil ));
	tf_npc_mission::Format( m_iTfMission, MissionNames(), mission, sizeof( mission ));
	const int node = tf_nav_world::Loaded() ? tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() ) : -1;
	ALERT( at_console, "TFNPC spawn idx=%d type=%s model=%s ability=%s health=%g team=%d mission=%s node=%d weapon=%d wmodel=%d\n", entindex(), row.code, STRING( m_iszTfModelUse ), abil, pev->max_health,
		m_iTfTeam, mission, node, m_iTfHandWeaponId, pev->weaponmodel ? MODEL_INDEX( STRING( pev->weaponmodel )) : 0 );
}

bool CBaseNpcPlayer::GiveHandWeapon( const tf_weapon_registry::WeaponEntry *e )
{
	if( !e || !Row().holdsWeapon )
		return false;
	m_iTfHandWeaponId = e->weaponId;
	pev->weaponmodel = MAKE_STRING( e->playerModel );
	if( pev->modelindex )
		PRECACHE_MODEL( (char *)e->playerModel );		// after Spawn: a late precache
	return true;
}

//=========================================================
// Animation: the legs from the speed, the upper body a player sequence
//=========================================================
const char *CBaseNpcPlayer::Ext( void ) const
{
	return tf_npc_player::ExtensionFor( tf_weapon_registry::FindById( m_iTfHandWeaponId ));
}

int CBaseNpcPlayer::UpperSeq( tf_npc_player::UpperAction a, bool *missing )
{
	char name[64];
	if( missing ) *missing = false;
	if( !tf_npc_player::UpperSequence( a, m_bTfDucked != 0, Ext(), name, sizeof( name )))
		return -1;
	const int seq = LookupSequence( name );
	if( seq < 0 )
	{
		if( missing ) *missing = true;
		if( !m_bTfMissingLogged )
		{
			m_bTfMissingLogged = 1;
			ALERT( at_console, "TFPANIM missing seq=%s\n", name );
		}
	}
	return seq;
}

void CBaseNpcPlayer::PlayUpper( tf_npc_player::UpperAction a, float rate )
{
	if( pev->deadflag != DEAD_NO )
		return;
	const int seq = UpperSeq( a );
	if( seq < 0 )
		return;
	pev->sequence = seq;
	pev->frame = 0;
	ResetSequenceInfo();
	pev->animtime = gpGlobals->time;
	if( !( rate >= 0.1f && rate <= 10.0f )) rate = 1.0f;
	pev->framerate = rate;
	if( a == tf_npc_player::UpperAction::Aim )
	{
		m_bTfUpperPlaying = 0;
		return;
	}
	m_bTfUpperPlaying = 1;
	m_flTfUpperEnd = gpGlobals->time + ( m_flFrameRate > 0.0f ? 256.0f / m_flFrameRate : 0.5f ) / rate;
}

// the legs cycle, as the client does it for a real player: a moving gait advances by the distance moved over the length of its linear movement
// (its absolute length: the walk / run of zombie.mdl move along -X, so CalcGaitFrame's "linearmovement[0] > 0" fell back to fps * one server
// frame once per 0.1 s think: the legs ran about 7 times too slow and the body slid); a gait without movement advances by fps * the think dt
void CBaseNpcPlayer::AdvanceGaitFrame( float moved, float dt )
{
	studiohdr_t *hdr = (studiohdr_t *)GetModelPtr();
	if( !hdr || pev->gaitsequence <= 0 || pev->gaitsequence >= hdr->numseq )
		return;
	const mstudioseqdesc_t *seq = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex) + pev->gaitsequence;
	const float numframes = (float)GetBoneSetup()->LocalMaxFrame( pev->gaitsequence );
	const float lm = sqrtf( seq->linearmovement[0] * seq->linearmovement[0] + seq->linearmovement[1] * seq->linearmovement[1] + seq->linearmovement[2] * seq->linearmovement[2] );
	pev->fuser1 = tf_player_anim::NextGaitFrame( pev->fuser1, numframes, seq->fps, lm, moved, dt );
}

void CBaseNpcPlayer::AnimateStep( void )
{
	if( pev->deadflag != DEAD_NO || m_MonsterState == MONSTERSTATE_DEAD || m_IdealMonsterState == MONSTERSTATE_DEAD )
		return;
	const float now = gpGlobals->time;
	if(( pev->effects & EF_NOINTERP ) && now > m_flTfNoInterpAt + 0.05f )
		pev->effects &= ~EF_NOINTERP;

	const bool water = pev->waterlevel >= 2;
	const bool ground = FBitSet( pev->flags, FL_ONGROUND ) != 0;
	const bool airborne = !ground && !water;
	const Vector cur = GetAbsOrigin();
	float moved = 0.0f, animDt = 0.0f;
	if( m_bTfAnimInit )
	{
		moved = ( cur - m_vecTfAnimLast ).Length2D();
		animDt = now - m_flTfAnimLastTime;
		if( animDt < 0.0f || animDt > 0.5f )
			animDt = 0.0f;
	}
	m_vecTfAnimLast = cur;
	m_flTfAnimLastTime = now;
	m_bTfAnimInit = 1;

	if( water )
	{
		// the whole body swims, like a player in water
		const int seq = LookupSequence( m_flTfSpeed > 20.0f ? "swim" : "treadwater" );
		pev->gaitsequence = 0;
		m_bTfUpperPlaying = 0;
		if( seq >= 0 && pev->sequence != seq )
		{
			pev->sequence = seq;
			pev->frame = 0;
			ResetSequenceInfo();
		}
		return;
	}

	// the legs
	m_tfLastGait = tf_player_anim::PickGaitHysteresis( m_bTfDucked != 0, m_flTfSpeed, airborne ? 1 : 0, m_tfLastGait );
	int gaitSeq = LookupActivity( tf_player_anim::GaitActivity( m_tfLastGait ));
	if( gaitSeq < 0 ) gaitSeq = 0;
	pev->gaitsequence = gaitSeq;
	if( gaitSeq > 0 && GetModelPtr())
		AdvanceGaitFrame( moved, animDt );

	// the upper body: an attack or reload plays to its end, else the aim pose of the weapon class
	if( m_bTfUpperPlaying && now >= m_flTfUpperEnd )
		m_bTfUpperPlaying = 0;
	if( !m_bTfUpperPlaying )
	{
		const int aim = UpperSeq( tf_npc_player::UpperAction::Aim );
		if( aim >= 0 && pev->sequence != aim )
		{
			pev->sequence = aim;
			pev->frame = 0;
			ResetSequenceInfo();
			pev->framerate = 1.0f;
		}
	}

	// the aim pitch toward the enemy it sees (the first blend); the torso yaw column stays centred
	float pitch = 0.0f;
	CBaseEntity *pEnemy = m_hEnemy;
	if( tf_npc_spawner::ForcedPitch( pitch ))
	{
	}
	else if( pEnemy && pEnemy->IsAlive() && HasConditions( bits_COND_SEE_ENEMY ))
	{
		const Vector d = ( pEnemy->pev->absmin + pEnemy->pev->absmax ) * 0.5f - EyePosition();
		pitch = tf_npc_aim::PitchToward( d.z, sqrtf( d.x * d.x + d.y * d.y ), 45.0f );
	}
	pev->blending[0] = tf_player_anim::AimPitchBlend( pitch );	// P15cc.6: pitch is positive down, CS convention
	pev->blending[1] = tf_player_anim::TorsoYawBlend( 0.0f );

	if( tf_npc_spawner::DebugLevel() >= 2 && now >= m_flTfPanimLog )
	{
		m_flTfPanimLog = now + 0.5f;
		ALERT( at_console, "TFNPC panim idx=%d seq=%d gait=%d gaitframe=%.1f speed=%.0f blend0=%d ducked=%d air=%d\n", entindex(), pev->sequence, pev->gaitsequence, pev->fuser1, m_flTfSpeed, pev->blending[0], m_bTfDucked, airborne ? 1 : 0 );
	}
}

void CBaseNpcPlayer::MonsterThink( void )
{
	BaseClass::MonsterThink();
	AnimateStep();
}

void CBaseNpcPlayer::TypeThink( float dt )
{
	BaseClass::TypeThink( dt );
}

void CBaseNpcPlayer::SetActivity( Activity act )
{
	const bool dying = pev->deadflag != DEAD_NO || m_MonsterState == MONSTERSTATE_DEAD || m_IdealMonsterState == MONSTERSTATE_DEAD;
	if( dying )
	{
		pev->gaitsequence = 0;			// the death animation plays whole
		const bool dieAct = ( act >= ACT_DIESIMPLE && act <= ACT_DIEVIOLENT ) || ( act >= ACT_DIE_HEADSHOT && act <= ACT_DIE_BACKSHOT );
		const int crouchDie = ( m_bTfDucked && dieAct ) ? LookupSequence( "crouch_die" ) : -1;
		if( crouchDie >= 0 )
		{
			pev->sequence = crouchDie;
			pev->frame = 0;
			ResetSequenceInfo();
			SetYawSpeed();
			m_Activity = act;
			m_IdealActivity = act;
			return;
		}
		BaseClass::SetActivity( act );
		return;
	}
	m_Activity = act;			// the animation step picks the sequences (the legs and the upper body are the player's)
	m_IdealActivity = act;
	SetYawSpeed();				// CBaseMonster::SetActivity does it: without it the turn speed stays 0 and the NPC never turns
}

void CBaseNpcPlayer::Killed( entvars_t *pevAttacker, int iGib )
{
	pev->gaitsequence = 0;
	if( !HasMemory( bits_MEMORY_KILLED ))
	{
		pev->weaponmodel = 0;		// nothing is dropped (Q16)
		m_iTfHandWeaponId = 0;
		pev->effects &= ~EF_NOINTERP;
	}
	BaseClass::Killed( pevAttacker, iGib );
}

void CBaseNpcPlayer::HandleAnimEvent( MonsterEvent_t *pEvent )
{
	if( pEvent->event == 5001 || pEvent->event == 5011 || pEvent->event == 5021 || pEvent->event == 5031 || pEvent->event == 5004 )
		return;		// the muzzle flash and the shell eject are the client's
	BaseClass::HandleAnimEvent( pEvent );
}

//=========================================================
// Movement
//=========================================================
float CBaseNpcPlayer::MoveSpeed( void ) const
{
	const tf_npc_player::PlayerNpcType &r = Row();
	float s = WantedSpeed( m_movementActivity == ACT_RUN );
	if( pev->waterlevel >= 2 )
		s = fminf( s, tf_npc_player::SwimSpeed( r.runSpeed ));
	else if( m_bTfDucked )
		s = fminf( s, tf_npc_player::CrouchSpeed( r.runSpeed ));
	const float fr = pev->framerate > 0.1f ? pev->framerate : 1.0f;
	return s / fr;		// CBaseMonster::MoveExecute multiplies the ground speed by the playback rate
}

void CBaseNpcPlayer::Move( float flInterval )
{
	m_flGroundSpeed = MoveSpeed();
	// The monster route runs ahead of the follower (it advances 32 u before a waypoint, the follower at its own reach): with jump, drop and swim links that
	// would walk it at the far end of a gap. The route window always starts at the follower's current node, so the walk goes to the node the follower targets.
	if( m_iRouteIndex > 0 && m_navFollower.Active() && m_movementGoal == MOVEGOAL_LOCATION )
		FillRouteFromFollower( bits_MF_TO_LOCATION );
	const bool wasFailed = HasMemory( bits_MEMORY_MOVE_FAILED );
	const int linkFrom = m_navFollower.PrevNode(), linkTo = m_navFollower.CurrentNode();
	const bool following = m_navFollower.Active() && m_movementGoal == MOVEGOAL_LOCATION;
	UpdateAutoDuck();
	BaseClass::Move( flInterval );
	if( following && !wasFailed && HasMemory( bits_MEMORY_MOVE_FAILED ) && linkFrom >= 0 && linkTo >= 0 && !BodyInTheWay( m_Route[m_iRouteIndex].vecLocation ))
	{
		// the straight walk to the next waypoint is blocked (a wall corner the bot's steering would slide along): the link is learned, as a stuck report does (two failures block it for this
		// ability set), and avoided by this NPC for 30 s, so the next path goes another way instead of the same link again
		tf_nav_world::ReportStuck( m_ability, linkFrom, linkTo );
		m_navBlacklist.Add( linkFrom, linkTo, gpGlobals->time + 30.0f );
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC blocked idx=%d link %d -> %d (the walk failed), avoided\n", entindex(), linkFrom, linkTo );
	}
	if( tf_npc_spawner::DebugLevel() >= 2 && HasMemory( bits_MEMORY_MOVE_FAILED ) && gpGlobals->time >= m_flTfMoveFailLog )
	{
		// what stopped the walk: a monster-hull trace from the origin toward the route point
		m_flTfMoveFailLog = gpGlobals->time + 1.0f;
		const Vector to = m_Route[m_iRouteIndex].vecLocation;
		TraceResult tr;
		TRACE_MONSTER_HULL( edict(), GetAbsOrigin(), GetAbsOrigin() + ( to - GetAbsOrigin()).Normalize() * 32.0f, dont_ignore_monsters, edict(), &tr );
		{
			// the floor height along the walk, every 16 u, and where a hull trace first stops
			char scan[256];
			int n = 0;
			Vector dir2 = to - GetAbsOrigin();
			dir2.z = 0.0f;
			dir2 = dir2.Normalize();
			float stopAt = -1.0f;
			for( int k = 1; k <= 14 && n < 240; k++ )
			{
				const Vector p = GetAbsOrigin() + dir2 * ( 16.0f * k );
				TraceResult fl, hh;
				UTIL_TraceLine( p + Vector( 0, 0, 8 ), p - Vector( 0, 0, 64 ), ignore_monsters, edict(), &fl );
				n += snprintf( scan + n, sizeof( scan ) - n, "%.0f ", fl.vecEndPos.z - ( GetAbsOrigin().z + pev->mins.z ));
				if( stopAt < 0.0f )
				{
					TRACE_MONSTER_HULL( edict(), p, p, dont_ignore_monsters, edict(), &hh );
					if( hh.fStartSolid )
						stopAt = 16.0f * k;
				}
			}
			ALERT( at_console, "TFNPC movefail floor-rel-feet every 16u: %s stuck-hull-at=%.0f\n", scan, stopAt );
		}
		ALERT( at_console, "TFNPC movefail idx=%d origin=%.0f %.0f %.0f toward=%.0f %.0f %.0f frac=%.2f startsolid=%d blocker=%s plane=%.2f ducked=%d\n", entindex(), GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z,
			to.x, to.y, to.z, tr.flFraction, tr.fStartSolid ? 1 : 0, tr.pHit ? STRING( tr.pHit->v.classname ) : "none", tr.vecPlaneNormal.z, m_bTfDucked );
	}
}

bool CBaseNpcPlayer::SetDucked( bool duck )
{
	if( duck == ( m_bTfDucked != 0 ))
		return true;
	const bool ground = FBitSet( pev->flags, FL_ONGROUND ) != 0;
	Vector o = GetAbsOrigin();
	if( duck )
	{
		UTIL_SetSize( pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX );
		if( ground )
			o.z -= 18.0f;		// the feet stay where they are
		UTIL_SetOrigin( this, o );
		pev->view_ofs = VEC_DUCK_VIEW;
		m_bTfDucked = 1;
	}
	else
	{
		if( ground )
			o.z += 18.0f;
		TraceResult tr;
		UTIL_TraceHull( o, o, dont_ignore_monsters, human_hull, edict(), &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			return false;		// the standing hull does not fit here
		UTIL_SetSize( pev, VEC_HULL_MIN, VEC_HULL_MAX );
		UTIL_SetOrigin( this, o );
		pev->view_ofs = VEC_VIEW;
		m_bTfDucked = 0;
		m_bTfAutoDuck = 0;
	}
	pev->effects |= EF_NOINTERP;		// the origin stepped 18 u
	if( m_navFollower.Active() && m_movementGoal == MOVEGOAL_LOCATION )
		FillRouteFromFollower( bits_MF_TO_LOCATION );		// the route points are at origin height
	m_flTfNoInterpAt = gpGlobals->time;
	m_bTfUpperPlaying = 0;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC crouch idx=%d %s origin=%.0f %.0f %.0f\n", entindex(), duck ? "on" : "off", o.x, o.y, o.z );
	return true;
}

// The walk to the final goal (and any stretch off a crouch link) is made standing: a target in a nook only a crouched player fits in was never reached.
// Like a player, it ducks when the standing hull is blocked ahead and the crouched one is not, and stands again once there is room.
void CBaseNpcPlayer::UpdateAutoDuck( void )
{
	if( m_iRouteIndex < 0 || m_iRouteIndex >= ROUTE_SIZE || !m_Route[m_iRouteIndex].iType )
		return;
	UpdateAutoDuckToward( m_Route[m_iRouteIndex].vecLocation );
}

void CBaseNpcPlayer::UpdateAutoDuckToward( const Vector &target )
{
	if( !HasAbility( kAbilityCrouchMove ) || !FBitSet( pev->flags, FL_ONGROUND ) || pev->waterlevel >= 2 || m_bTfAir || m_bTfForceDuck || pev->deadflag != DEAD_NO )
		return;
	Vector dir = target - GetAbsOrigin();
	dir.z = 0.0f;
	const float d = dir.Length();
	if( d < 1.0f )
		return;
	dir = dir * ( 1.0f / d );
	const float look = fminf( d, 32.0f );
	const Vector feet = FeetPos();
	const Vector standAt = feet + Vector( 0, 0, -VEC_HULL_MIN.z ), duckAt = feet + Vector( 0, 0, -VEC_DUCK_HULL_MIN.z );
	TraceResult ts, td;
	UTIL_TraceHull( standAt, standAt + dir * look, ignore_monsters, human_hull, edict(), &ts );
	UTIL_TraceHull( duckAt, duckAt + dir * look, ignore_monsters, head_hull, edict(), &td );
	const bool standClear = !ts.fStartSolid && !ts.fAllSolid && ts.flFraction >= 1.0f;
	const bool duckClear = !td.fStartSolid && !td.fAllSolid && td.flFraction >= 1.0f;
	switch( tf_npc_player::AutoDuckStep( m_bTfDucked != 0, m_bTfAutoDuck != 0, standClear, duckClear ))
	{
	case tf_npc_player::DuckStep::Duck:
		if( SetDucked( true ))
			m_bTfAutoDuck = 1;
		break;
	case tf_npc_player::DuckStep::Stand:
		SetDucked( false );
		break;
	default:
		break;
	}
}

void CBaseNpcPlayer::AirSteer( const Vector &target )
{
	Vector to = target - FeetPos();
	to.z = 0.0f;
	const float d = to.Length();
	if( d < 1.0f )
		return;
	const Vector v = pev->velocity;
	const float run = Row().runSpeed;
	float want = fmaxf( sqrtf( v.x * v.x + v.y * v.y ), Row().walkSpeed );
	want = fminf( want, run );
	if( d < 24.0f )
		want = fminf( want, d * 6.0f );		// do not overshoot a close target
	pev->velocity = Vector( to.x / d * want, to.y / d * want, v.z );
	pev->ideal_yaw = UTIL_VecToYaw( to );
	ChangeYaw( pev->yaw_speed );
}

void CBaseNpcPlayer::Launch( const Steer &s )
{
	const Vector feet = FeetPos();
	const Vector target = tf_nav_world::ToVector( s.target );
	Vector flat = target - feet;
	const float dz = flat.z;
	flat.z = 0.0f;
	const float d = flat.Length();
	const Vector dir = d > 1.0f ? flat * ( 1.0f / d ) : Vector( cosf( pev->angles.y * (float)M_PI / 180.0f ), sinf( pev->angles.y * (float)M_PI / 180.0f ), 0.0f );
	const float run = Row().runSpeed;
	float gravity = CVAR_GET_FLOAT( "sv_gravity" );
	if( !( gravity > 100.0f )) gravity = 800.0f;
	Vector vel;
	if( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump )
	{
		const bool cj = s.style == MoveStyle::CrouchJump;		// P15cb.6: no duck for a flying NPC: a higher launch, a slower run-up, then AirSteer takes it over the edge
		float need = sqrtf( 2.0f * gravity * fmaxf( dz + ( cj ? 24.0f : 12.0f ), 20.0f ));
		need = need < 268.0f ? 268.0f : ( need > 420.0f ? 420.0f : need );
		const Vector jv = tf_nav_world::ToVector( s.jumpVelocity );
		const bool linkOk = jv.x == jv.x && jv.y == jv.y && jv.z == jv.z && jv.z >= need * 0.95f && jv.z <= 600.0f;
		const float vz = linkOk ? jv.z : need;
		const float disc = vz * vz - 2.0f * gravity * dz;
		const float t = ( vz + sqrtf( disc > 0.0f ? disc : 0.0f )) / gravity;
		float hs = t > 0.05f ? d / t : run;
		hs = hs < 60.0f ? 60.0f : ( hs > run ? run : hs );
		if( cj )
			hs = run * 0.6f;
		vel = Vector( dir.x * hs, dir.y * hs, vz );
	}
	else
	{
		float hs = d / 0.4f;
		hs = hs < Row().walkSpeed ? Row().walkSpeed : ( hs > run ? run : hs );
		vel = Vector( dir.x * hs, dir.y * hs, 0.0f );
	}
	pev->flags &= ~FL_ONGROUND;
	pev->groundentity = nullptr;
	pev->velocity = vel;
	m_bTfAir = 1;
	if( tf_npc_spawner::DebugLevel() >= 1 )
		ALERT( at_console, "TFNPC %s idx=%d from=%.0f %.0f %.0f to=%.0f %.0f %.0f vel=%.0f %.0f %.0f\n", ( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump ) ? "jump" : "drop", entindex(), feet.x, feet.y, feet.z,
			target.x, target.y, target.z, vel.x, vel.y, vel.z );
}

bool CBaseNpcPlayer::ExecuteStyle( const Steer &s, float interval )
{
	const bool ground = FBitSet( pev->flags, FL_ONGROUND ) != 0;
	const bool water = pev->waterlevel >= 2;
	const Vector target = tf_nav_world::ToVector( s.target );

	// the stance: ducked for a crouch link (the duck hull), standing again once the standing hull fits
	if( ground && !water )
	{
		const bool wantDuck = s.style == MoveStyle::Crouch || m_bTfForceDuck || m_bTfAutoDuck;
		if( wantDuck && !m_bTfDucked && HasAbility( kAbilityCrouchMove ))
			SetDucked( true );
		else if( !wantDuck && m_bTfDucked )
			SetDucked( false );
	}

	if( water )
	{
		// swim: the 3D velocity toward the target
		pev->flags |= FL_SWIM;
		Vector to = ( target + Vector( 0, 0, 36.0f )) - GetAbsOrigin();
		const float d = to.Length();
		if( d > 1.0f )
			pev->velocity = to * ( tf_npc_player::SwimSpeed( Row().runSpeed ) / d );
		pev->ideal_yaw = UTIL_VecToYaw( Vector( to.x, to.y, 0.0f ));
		ChangeYaw( pev->yaw_speed );
		if( tf_npc_spawner::DebugLevel() >= 2 )
			ALERT( at_console, "TFNPC swim idx=%d waterlevel=%d target=%.0f %.0f %.0f\n", entindex(), pev->waterlevel, target.x, target.y, target.z );
		return true;
	}
	if( pev->flags & FL_SWIM )
		pev->flags &= ~FL_SWIM;

	if( !ground )
	{
		// in flight (a jump, a drop, a fall): the physics flies it; it steers toward the target
		m_bTfAir = 1;
		AirSteer( target );
		return true;
	}
	if( m_bTfAir )
	{
		// landed: the route window is filled again from the follower
		m_bTfAir = 0;
		RouteNew();
		FillRouteFromFollower( bits_MF_TO_LOCATION );
		if( tf_npc_spawner::DebugLevel() >= 1 )
			ALERT( at_console, "TFNPC landed idx=%d feet=%.0f %.0f %.0f\n", entindex(), FeetPos().x, FeetPos().y, FeetPos().z );
	}
	// a player hops onto a step that is too high to walk (the waypoint file counts it as walkable): a node 18 to 46 u above the feet and close is jumped onto
	Steer launch = s;
	bool hop = false;
	if( s.style != MoveStyle::Jump && s.style != MoveStyle::CrouchJump && s.style != MoveStyle::Drop && !m_bTfDucked && HasAbility( kAbilityJump ))
	{
		Vector flat = target - FeetPos();
		const float dz = flat.z;
		flat.z = 0.0f;
		if( dz > 17.5f && dz <= 46.0f && flat.Length() <= 64.0f )
		{
			hop = true;
			launch.style = MoveStyle::Jump;
			launch.jumpVelocity = tf_nav::MakeVec3( 0.0f, 0.0f, 0.0f );
		}
	}
	if(( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump ) && !tf_nav_world::TakeoffReady( edict(), FeetPos(), target, s.style == MoveStyle::CrouchJump ))
	{
		WalkToward( target, interval );		// P15cb.6: not at the ledge yet: walk on, the launch comes at the ledge
		return true;
	}
	if( s.style == MoveStyle::Jump || s.style == MoveStyle::CrouchJump || s.style == MoveStyle::Drop || hop )
	{
		if( s.node == m_iTfLaunchNode && gpGlobals->time - m_flTfLastLaunch < 3.0f )
			m_iTfLaunches++;
		else
		{
			m_iTfLaunchNode = s.node;
			m_iTfLaunches = 1;
		}
		m_flTfLastLaunch = gpGlobals->time;
		if( m_iTfLaunches > 3 )
		{
			// it keeps landing short of this node: report the link as stuck (re-plan, learn)
			Steer st = s;
			st.blockedFrom = m_navFollower.PrevNode();
			st.blockedTo = s.node;
			m_iTfLaunches = 0;
			HandleStuck( st );
			return true;
		}
		Launch( launch );
		return true;
	}
	if( s.status == Steer::Status::Moving )
	{
		WalkToward( target, interval );		// like a bot: it slides along a wall and rounds a corner instead of stopping at it
		return true;
	}
	if( s.status == Steer::Status::Arrived )
	{
		FillRouteFromFollower( bits_MF_TO_LOCATION );		// the walk to the final goal (the route is the goal alone now)
	}
	return false;
}

// One think of walking toward a waypoint at the speed of the stance. The desired direction is tried first, then 25, 50 and 80 degrees to either side, so a corner or a wall
// in the way is slid along (the stock monster walk stops at it); the engine step code still refuses a ledge and climbs a step of up to 18 u.
void CBaseNpcPlayer::WalkToward( const Vector &target, float interval )
{
	Vector to = target - FeetPos();
	to.z = 0.0f;
	const float dist = to.Length();
	if( dist < 1.0f )
		return;
	const float yaw = UTIL_VecToYaw( to );
	pev->ideal_yaw = yaw;
	ChangeYaw( pev->yaw_speed );
	const float speed = MoveSpeed() * ( pev->framerate > 0.1f ? pev->framerate : 1.0f );
	float total = fminf( speed * ( interval > 0.0f ? interval : 0.1f ), dist );
	static const float offsets[] = { 0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f };
	while( total > 0.5f )
	{
		const float chunk = fminf( 16.0f, total );
		bool moved = false;
		for( float off : offsets )
			if( WALK_MOVE( edict(), UTIL_AngleMod( yaw + off ), chunk, WALKMOVE_NORMAL ))
			{
				moved = true;
				break;
			}
		if( !moved )
			break;
		total -= chunk;
	}
}
