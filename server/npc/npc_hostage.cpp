/*
npc_hostage.cpp - Tactical Force P15cm.1 / P15cm.2 / P15cm.3: CNpcHostage, the hostage of a hostage rescue round (see npc_hostage.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/npc_hostage.h"
#include "npc/tf_npc_spawner.h"
#include "tf_hostage_server.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_map_filter.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_speed.h"
#include "tf_ghost_server.h"
#include "tf_player_grenade.h"
#include "weapons/tf_occlusion.h"
#include "tf_damage_bits.h"
#include "tf_damage_kind.h"
#include "tf_teams.h"
#include "player.h"
#include "weapons.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <vector>
#ifdef TF_DEV_TESTS
#include <chrono>
#endif

BEGIN_DATADESC( CNpcHostage )
	DEFINE_FIELD( m_hLeader, FIELD_EHANDLE ),
	DEFINE_FIELD( m_bRescued, FIELD_INTEGER ),
	DEFINE_FIELD( m_bDying, FIELD_INTEGER ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( hostage_entity, CNpcHostage );

#ifdef TF_DEV_TESTS
bool CNpcHostage::s_devIgnoreHost = false;
#endif

// P15cm.3: the two route schedules of a hostage that moves (follow the leader, run to cover): plan the route to m_vecMoveGoal, walk or run it, wait for the end
static Task_t tlHostageWalk[] = { { TASK_TF_BUILD_PATH, 0 }, { TASK_WALK_PATH, 0 }, { TASK_WAIT_FOR_MOVEMENT, 0 } };
static Task_t tlHostageRun[] = { { TASK_TF_BUILD_PATH, 0 }, { TASK_RUN_PATH, 0 }, { TASK_WAIT_FOR_MOVEMENT, 0 } };
static Schedule_t slHostageWalk[] = { { tlHostageWalk, ARRAYSIZE( tlHostageWalk ), 0, 0, "HostageWalk" } };
static Schedule_t slHostageRun[] = { { tlHostageRun, ARRAYSIZE( tlHostageRun ), 0, 0, "HostageRun" } };

namespace
{
const Vector kHostageMins( -10.0f, -10.0f, 0.0f ), kHostageMaxs( 10.0f, 10.0f, 62.0f );	// the Counter-Strike hostage hull, the origin at the feet
const Vector kHostageDuckMaxs( 10.0f, 10.0f, 36.0f );		// P15cm.3b: ducked for a crouch link: 36 u high (the engine picks the 36 u clipping hull below 54 u, as for a crouched player)
constexpr float kOffGraphReach = 300.0f;		// P15cm.7c: a walk whose end stands off the graph goes to the nearest waypoint within this
constexpr float kYieldTime = 3.0f, kRebelScare = 2.0f, kFlinchTime = 0.6f, kSenseGap = 0.1f;
constexpr float kReplanGap = 10.0f, kReplanMove = 5.0f * 39.37f, kCoverArrive = 24.0f, kCoverGiveUp = 12.0f, kCoverPickBudget = 2.0f, kPathFailMemory = 1.0f;	// P15cm.3b (H42): no route: it waits and plans again every second
constexpr int kCoverCandidates = 24, kCoverSearchesPerThink = 4, kCoverEvaluateMax = 8;
constexpr float kRad2Deg = 180.0f / 3.14159265f;

// which voice files exist on disk (a missing file is silence, never an error): checked before PRECACHE_SOUND, once per map load
constexpr int kMaxGroups = 16, kMaxFiles = 16;
bool g_voiceHave[kMaxGroups][kMaxFiles];
bool g_voiceChecked = false;
unsigned long long g_missingSeqLogged = 0;	// one bit per Seq role: the log line of a role the model lacks is printed once

int GroupIndex( const char *group )
{
	for( int i = 0; i < tf_hostage_rules::VoiceGroupTotal(); i++ )
		if( !strcmp( tf_hostage_rules::VoiceGroupAt( i ), group ))
			return i;
	return -1;
}

// the kind of thing a player holds (H11): from the weapon registry class of the active item
tf_hostage_rules::HeldKind HeldKindOf( CBasePlayer *pl )
{
	using tf_hostage_rules::HeldKind;
	CBasePlayerItem *it = pl->m_pActiveItem;
	if( !it )
		return HeldKind::None;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( it->iWeaponID());
	if( !e )
		return HeldKind::Other;
	switch( e->weaponClass )
	{
	case tf_weapon_registry::WeaponClass::Pistol:
	case tf_weapon_registry::WeaponClass::Shotgun:
	case tf_weapon_registry::WeaponClass::Rifle:
	case tf_weapon_registry::WeaponClass::MarksmanRifle:
	case tf_weapon_registry::WeaponClass::SniperRifle:
	case tf_weapon_registry::WeaponClass::SubmachineGun:
		return HeldKind::Gun;
	case tf_weapon_registry::WeaponClass::Melee: return HeldKind::Melee;
	case tf_weapon_registry::WeaponClass::Grenade: return HeldKind::Grenade;
	case tf_weapon_registry::WeaponClass::Shield: return HeldKind::Shield;
	default: return HeldKind::Other;	// the C4 and the tools
	}
}

float FlashEffectTime( void )
{
	float t = 0.0f;
	for( int i = 0; i < tf_grenade::Count(); i++ )
		if( tf_grenade::At( i ).blastKind == tf_grenade::BlastKind::Flash && tf_grenade::At( i ).effectTime > t )
			t = tf_grenade::At( i ).effectTime;
	return t;
}
}

const char *CNpcHostage::StateName( State s )
{
	switch( s )
	{
	case State::Idle: return "idle";
	case State::Yielding: return "yielding";
	case State::Scared: return "scared";
	case State::Blinded: return "blinded";
	case State::Following: return "following";
	case State::Cowering: return "cowering";
	case State::Paused: return "paused";
	default: return "";
	}
}

void CNpcHostage::SetState( State s )
{
	if( s == m_state )
		return;
	ALERT( at_aiconsole, "TFHOSTAGE state ent=%d %s->%s trait=%s\n", entindex(), StateName( m_state ), StateName( s ), tf_hostage_rules::TraitName( m_trait ));
	m_state = s;
}

// the engine loads the animation file of a sequence group from <model dir>/<model name>NN.mdl and stops the game when it is missing; P15cq.2 (D2.5): only a group that a sequence uses counts
bool CNpcHostage::SequenceGroupsPresent( const char *model )
{
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( ENT( pev ));
	if( !hdr || hdr->numseqgroups <= 1 )
		return true;
	char stem[96];
	strncpy( stem, model, sizeof( stem ) - 1 );
	stem[sizeof( stem ) - 1] = 0;
	char *dot = strrchr( stem, '.' );
	if( dot )
		*dot = 0;
	bool used[32] = {};
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	for( int i = 0; i < hdr->numseq; i++ )
		if( seq[i].seqgroup > 0 && seq[i].seqgroup < 32 )
			used[seq[i].seqgroup] = true;
	bool ok = true;
	for( int g = 1; g < hdr->numseqgroups && g < 32; g++ )
	{
		if( !used[g] )
			continue;
		char path[128];
		snprintf( path, sizeof( path ), "%s%i%i.mdl", stem, g / 10, g % 10 );
		if( !tf_npc_spawner::ModelPresent( path ))
		{
			ALERT( at_console, "TFHOSTAGE sequence group file %s is missing (scripts\\import-dev-assets.bat): the hostage is removed\n", path );
			ok = false;
		}
	}
	return ok;
}

void CNpcHostage::ResolveSequences( void )
{
	using tf_hostage_rules::Seq;
	for( int r = 0; r < (int)Seq::Count; r++ )
	{
		m_seqIdx[r] = -1;
		m_seqVarN[r] = 0;
		for( int a = 0; const char *name = tf_hostage_rules::SeqName( (Seq)r, a ); a++ )
		{
			const int idx = LookupSequence( name );
			if( idx < 0 || m_seqVarN[r] >= 8 )
				continue;
			m_seqVar[r][m_seqVarN[r]++] = idx;
			if( m_seqIdx[r] < 0 )
				m_seqIdx[r] = idx;
		}
		if( m_seqIdx[r] < 0 && !( g_missingSeqLogged & ( 1ull << r )))
		{
			g_missingSeqLogged |= 1ull << r;
			ALERT( at_console, "TFHOSTAGE seq-missing role=%s model=%s (the idle is used)\n", tf_hostage_rules::SeqRoleName( (Seq)r ), m_szModelInUse );
		}
	}
}

void CNpcHostage::PrecacheVoices( void )
{
	if( !g_voiceChecked || tf_map_filter::LoadingMapEntities())
	{
		memset( g_voiceHave, 0, sizeof( g_voiceHave ));
		int have = 0, total = 0;
		for( int g = 0; g < tf_hostage_rules::VoiceGroupTotal() && g < kMaxGroups; g++ )
		{
			const char *group = tf_hostage_rules::VoiceGroupAt( g );
			for( int i = 0; i < tf_hostage_rules::VoiceFileCount( group ) && i < kMaxFiles; i++ )
			{
				char path[160];
				snprintf( path, sizeof( path ), "sound/%s", tf_hostage_rules::VoiceFile( group, i ));
				g_voiceHave[g][i] = tf_npc_spawner::ModelPresent( path );
				total++;
				have += g_voiceHave[g][i] ? 1 : 0;
			}
		}
		g_voiceChecked = true;
		ALERT( at_console, "TFHOSTAGE voices installed=%d of %d%s\n", have, total, have == 0 ? " (scripts\\import-dev-assets.bat installs them; the hostages are silent)" : "" );
	}
	for( int g = 0; g < tf_hostage_rules::VoiceGroupTotal() && g < kMaxGroups; g++ )
	{
		const char *group = tf_hostage_rules::VoiceGroupAt( g );
		for( int i = 0; i < tf_hostage_rules::VoiceFileCount( group ) && i < kMaxFiles; i++ )
			if( g_voiceHave[g][i] )
				PRECACHE_SOUND( (char *)tf_hostage_rules::VoiceFile( group, i ));
	}
}

bool CNpcHostage::Say( tf_hostage_rules::Voice v, bool force )
{
	const float now = gpGlobals->time;
	if( !force && !tf_hostage_rules::VoiceAllowed( now, m_lastVoice, v == tf_hostage_rules::Voice::Death ))
		return false;
	const char *files[kMaxGroups * kMaxFiles];
	int n = 0;
	for( int a = 0; a < tf_hostage_rules::VoiceGroupCount( v ); a++ )
	{
		const char *group = tf_hostage_rules::VoiceGroup( v, a );
		const int g = group ? GroupIndex( group ) : -1;
		for( int i = 0; g >= 0 && g < kMaxGroups && i < tf_hostage_rules::VoiceFileCount( group ) && i < kMaxFiles; i++ )
			if( g_voiceHave[g][i] && n < kMaxGroups * kMaxFiles )
				files[n++] = tf_hostage_rules::VoiceFile( group, i );
	}
	m_lastVoice = now;	// the gap counts a line that has no file too: the hostage "speaks" and is silent
	if( n == 0 )
		return false;
	const char *file = files[RANDOM_LONG( 0, n - 1 )];
	EMIT_SOUND_DYN( edict(), CHAN_VOICE, file, 1.0f, ATTN_NORM, 0, PITCH_NORM );
	m_voiceCount++;
	strncpy( m_lastVoiceFile, file, sizeof( m_lastVoiceFile ) - 1 );
	ALERT( at_aiconsole, "TFHOSTAGE say ent=%d voice=%s file=%s\n", entindex(), tf_hostage_rules::VoiceGroup( v, 0 ), file );
	return true;
}

void CNpcHostage::KeyValue( KeyValueData *pkvd )
{
	if( FStrEq( pkvd->szKeyName, "trait" ))
	{
		strncpy( m_traitText, pkvd->szValue, sizeof( m_traitText ) - 1 );
		m_traitText[sizeof( m_traitText ) - 1] = 0;
		pkvd->fHandled = TRUE;
	}
	else
		BaseClass::KeyValue( pkvd );
}

void CNpcHostage::Precache( void )
{
	// the model of the hostage: the one of its characteristic and variant (tf_hostage_rules::ModelFor)
	// P15cq.2 (H66, H67): every model of every characteristic is precached (the trait and variant are drawn at every round start); the mapper's model key is ignored
	for( int i = 0; i < tf_hostage_rules::ModelPathCount(); i++ )
		if( tf_npc_spawner::ModelPresent( tf_hostage_rules::ModelPathAt( i )))
			PRECACHE_MODEL( (char *)tf_hostage_rules::ModelPathAt( i ));
	const char *model = tf_hostage_rules::ModelFor( m_trait, m_modelVariant );
	PRECACHE_SOUND( "common/npc_step1.wav" );
	PRECACHE_SOUND( "common/bodydrop1.wav" );
	PRECACHE_SOUND( "common/bodydrop2.wav" );
	PrecacheVoices();
	m_szModelInUse = model;
}

void CNpcHostage::Spawn( void )
{
	// what a round start needs to put this hostage back (the mapper's keys, taken before SET_MODEL rewrites pev->model)
	tf_hostage_server::Record rec = {};
	rec.origin = pev->origin;
	rec.angles = pev->angles;
	strncpy( rec.trait, m_traitText, sizeof( rec.trait ) - 1 );

	// H14: the characteristic stays hidden from players; a mapper's "trait" names it, anything else (random, none) is drawn at every round start
	bool randomTrait = false;
	if( !tf_hostage_rules::TraitFromKey( m_traitText, m_trait, randomTrait ))
	{
		ALERT( at_console, "TFHOSTAGE trait key '%s' is not coward, neutral, brave or random: drawn instead\n", m_traitText );
		randomTrait = true;
	}
	if( randomTrait )
		m_trait = tf_hostage_rules::DrawTrait( RANDOM_FLOAT( 0.0f, 0.99999f ));

	m_modelVariant = RANDOM_LONG( 0, tf_hostage_rules::ModelVariants( m_trait ) - 1 );	// P15cq.2 (D2.3): a variant of the characteristic's pool at every round start
	pev->model = 0;		// the mapper's model key is ignored
	pev->skin = 0;
	pev->body = 0;
	Precache();
	if( !tf_npc_spawner::ModelPresent( m_szModelInUse ))
	{
		ALERT( at_console, "TFHOSTAGE model %s is not installed (scripts\\import-dev-assets.bat): the hostage is removed\n", m_szModelInUse );
		pev->flags |= FL_KILLME;
		return;
	}
	pev->model = 0;
	SET_MODEL( ENT( pev ), m_szModelInUse );
	if( !SequenceGroupsPresent( m_szModelInUse ))
	{
		pev->flags |= FL_KILLME;
		return;
	}
	ResolveSequences();
	UTIL_SetSize( pev, kHostageMins, kHostageMaxs );
	for( int i = 0; i < 33; i++ )
		m_lastSeenSay[i] = -100.0f;
	m_lastVoice = -100.0f;

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_STEP;
	m_bloodColor = BLOOD_COLOR_RED;
	pev->max_health = tf_hostage_rules::kHealth;
	pev->health = pev->max_health;
	pev->view_ofs = Vector( 0, 0, 56 );
	m_flFieldOfView = 0.5f;
	m_MonsterState = MONSTERSTATE_NONE;
	m_iTfTeam = TF_NPC_NO_TEAM;
	m_iTfMission = 0;
	m_ability = DefaultAbilities();		// P15cm.3b (H42): walk, run, crouch, jump, drop (the base default left it at walk | run)
	m_flTfLastContact = gpGlobals->time;
	if( !AnchorWasSet())
		SetAnchor( GetAbsOrigin());
	pev->body = 0;			// P15cq.2 (H67): body part 0 the one model, the eyelids group 0 (blank: eyes open); skin 0
	pev->skin = 0;
	MonsterInit();
	m_holdSpot = GetAbsOrigin();	// P15cq.3 (D3.7): where the map (or the round start) put it
	m_control = tf_hostage_control::ControlState();
	m_hCtlLeader = nullptr;

	if( !( pev->flags & FL_KILLME ) && tf_map_filter::LoadingMapEntities())
	{
		tf_hostage_server::NoteMapHostage( rec );
	}
	if( !( pev->flags & FL_KILLME ))
		ALERT( at_aiconsole, "TFHOSTAGE spawn ent=%d origin=(%.0f %.0f %.0f) model=%s variant=%d trait=%s\n", entindex(), pev->origin.x, pev->origin.y, pev->origin.z, m_szModelInUse, m_modelVariant, tf_hostage_rules::TraitName( m_trait ));
}

Schedule_t *CNpcHostage::CombatSchedule( CBaseEntity *pEnemy )
{
	return GetScheduleOfType( SCHED_IDLE_STAND );
}

void CNpcHostage::RaiseControl( tf_hostage_control::Event e, int leader )
{
	using namespace tf_hostage_control;
	const ControlState before = m_control;
	Apply( m_control, e, leader, gpGlobals->time );
	if( before.now == m_control.now && before.leader == m_control.leader )
		return;
	CBaseEntity *l = m_hCtlLeader;
	const int team = ( l && l->IsPlayer()) ? (int)( (CBasePlayer *)l )->m_tfTeam : 0;
	ALERT( at_console, "TFHOSTAGE control ent=%d from=%s to=%s event=%s leader=%d team=%d\n", entindex(), ControlName( before.now ), ControlName( m_control.now ), EventName( e ), m_control.leader, team );
}

void CNpcHostage::SetLeader( CBaseEntity *leader )
{
	if( m_bFollowing )
		EndFollowStats( leader ? "re-set" : "cleared" );
	m_hLeader = leader;
	m_bFollowing = leader ? 1 : 0;
	m_bPaused = 0;
	m_bCowering = 0;
	m_coverPhase = 0;
	m_zrPhase = ZrPhase::Off;
	if( leader )
		ResetFollowState( leader, gpGlobals->time );	// P15ct.7: a test or a mode sets a leader without a call: the trail starts here
	// P15cq.3: the control state follows the leader's team (a test or a mode sets a leader without a call)
	m_hCtlLeader = leader;
	m_homeArmed = false;
	if( leader )
	{
		const bool rebel = leader->IsPlayer() && ( (CBasePlayer *)leader )->m_tfTeam == tf_teams::Team::Rebel;
		RaiseControl( rebel ? tf_hostage_control::Event::RebelFollow : tf_hostage_control::Event::SfFollow, leader->entindex());
	}
	else
		m_control = tf_hostage_control::ControlState();
}

// P15cq.2 (D2.9): the death sequence is found by name from the hit group (and the ducked hull): the shared corpse-settle code is untouched
Activity CNpcHostage::GetDeathActivity( void )
{
	m_deathRole = (int)tf_hostage_rules::DeathRoleFor( m_LastHitGroup, m_bDucked != 0 );
	ALERT( at_aiconsole, "TFHOSTAGE death ent=%d role=%s hitgroup=%d ducked=%d\n", entindex(), tf_hostage_rules::SeqRoleName( (tf_hostage_rules::Seq)m_deathRole ), m_LastHitGroup, m_bDucked ? 1 : 0 );
	return BaseClass::GetDeathActivity();
}

void CNpcHostage::SetActivity( Activity NewActivity )
{
	if( pev->deadflag == DEAD_DYING && m_deathRole >= 0 && m_seqVarN[m_deathRole] > 0 )
	{
		const int n = m_seqVarN[m_deathRole];
		pev->sequence = m_seqVar[m_deathRole][n > 1 ? RANDOM_LONG( 0, n - 1 ) : 0];
		pev->frame = 0;
		ResetSequenceInfo();
		SetYawSpeed();
		m_curRole = m_deathRole;
		m_Activity = NewActivity;
		m_IdealActivity = m_Activity;
		return;
	}
	BaseClass::SetActivity( NewActivity );
}

void CNpcHostage::Killed( entvars_t *pevAttacker, int iGib )
{
	const bool first = !HasMemory( bits_MEMORY_KILLED );
	if( first )
	{
		m_bWasFollowing = m_bFollowing;	// P15cm.4 (H33): the memory counts a death among the followers
		m_deathControl = m_control.now;	// P15cq.4 (D4.1): the facts of the death, before any state change
		m_deathLeader = m_control.leader;
	}
	m_bDying = 1;
	if( first && m_bFollowing )
		EndFollowStats( "killed" );
	if( first )
		Say( tf_hostage_rules::Voice::Death );	// H7: a death line is always allowed
	BaseClass::Killed( pevAttacker, iGib );
	if( !first || m_bRescued )
		return;
	RaiseControl( tf_hostage_control::Event::Killed );
	m_hLeader = nullptr;
	m_hCtlLeader = nullptr;
	m_bFollowing = m_bPaused = m_bCowering = 0;
	CBaseEntity *attacker = FNullEnt( pevAttacker ) ? nullptr : CBaseEntity::Instance( pevAttacker );
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->OnHostageKilled( this, attacker );
}

void CNpcHostage::Rescue( void )
{
	if( m_bRescued || pev->deadflag != DEAD_NO )
		return;
	m_bRescued = 1;
	const bool alone = m_control.now == tf_hostage_control::Control::EscapingAlone;	// P15cq.6: it ran to the zone by itself
	EndFollowStats( "rescued" );
	RaiseControl( tf_hostage_control::Event::Rescued );
	CBaseEntity *leader = m_hLeader;
	CBasePlayer *player = leader && leader->IsPlayer() ? (CBasePlayer *)leader : nullptr;
	m_hLeader = nullptr;
	m_bFollowing = m_bPaused = 0;
	if( player )
		player->AddPoints( 1, TRUE );	// H28: +1 frag for the leader (the score message goes with it)
	Say( tf_hostage_rules::Voice::Rescued, true );
	ALERT( at_console, "TFHOSTAGE rescue ent=%d leader=%d trait=%s frag=%d%s\n", entindex(), player ? player->entindex() : 0, tf_hostage_rules::TraitName( m_trait ), player ? 1 : 0, alone ? " why=zone-run" : "" );
	if( alone )
	{
		tf_hostage_server::NoteRun( tf_hostage_server::RunEvent::RescuedAlone );
		ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d rescued leader=0 why=zone-run\n", entindex(), tf_hostage_rules::TraitName( m_trait ), m_zrZone );
	}
	m_zrPhase = ZrPhase::Off;
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;
	pev->effects |= EF_NODRAW;
	UTIL_Remove( this );	// FL_KILLME at once: the round count no longer sees it as alive
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->OnHostageRescued( this, player );
}

void CNpcHostage::MonsterThink( void )
{
	BaseClass::MonsterThink();
	if( pev->deadflag != DEAD_NO || ( pev->flags & FL_KILLME ) || m_bRescued )
		return;
	KeepLeaderCrouch();		// P15cq.2 (H69): it ducks while its leader ducks
	ApplyPose( gpGlobals->time );	// after the base think: the idle schedule may have picked its own sequence
	TrailGait();			// P15ct.7: the walk or run animation follows the pace of a trail walk
	if( MovingNow())
		m_flMovingAt = gpGlobals->time;
	else if( m_bDucked && !m_bLeaderDuck && gpGlobals->time - m_flMovingAt > 0.5f )
		SetDucked( false );		// not moving any more: it stands up when the standing hull fits (in a vent it stays ducked)
	if(( !m_bFollowing && m_control.now != tf_hostage_control::Control::EscapingAlone ) || !tf_hostage_control::RescuableInZone( m_control.now ))
		return;	// H28, P15cq.3 (D3.10): only a hostage that follows a Special Force leader (or runs to a zone alone, P15cq.6) is rescued by a zone: a Rebel-led one never is
	if( gpGlobals->time < m_flTfNextRescueCheck )
		return;
	m_flTfNextRescueCheck = gpGlobals->time + 0.1f;
	if( tf_hostage_server::InRescueZone( GetAbsOrigin()) || tf_hostage_server::InRescueZone(( pev->absmin + pev->absmax ) * 0.5f ))
		Rescue();
}

int CNpcHostage::ObjectCaps( void )
{
	return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE;	// the Use call (P15cm.3)
}

int CNpcHostage::TF_OcclusionClass( void )
{
	return ( m_bFollowing && !( pev->flags & FL_KILLME )) ? (int)tf_occlusion::CullClass::Npc : 0;	// H24: a following (or paused) hostage is culled like a player; a hostage standing still is always sent
}

void CNpcHostage::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if( pActivator && pActivator->IsPlayer())
		Call( (CBasePlayer *)pActivator, false );	// the short Use search (H15): it counts as a line of sight when nothing is between
}

float CNpcHostage::WantedSpeed( bool run ) const
{
	if( m_bDucked )
		return tf_speed::kMinCrouchSpeed;		// P15cm.3b: a crouched man's speed (the leader's crouch speed: it keeps up)
	if( run && m_bFollowing && m_catchUp )
		return tf_speed::kBaseMaxSpeed * tf_hostage_follow::kCatchUpFactor;	// P15ct.7 (H101): behind its place it catches up at 1.15 x a man's run
	return run ? tf_speed::kBaseMaxSpeed : tf_speed::kMinMaxSpeed;	// a hostage moves at a man's run / walk (H23)
}

//=========================================================
// P15cm.2: what the hostage notices and does
//=========================================================
void CNpcHostage::TypeThink( float dt )
{
	if( pev->deadflag != DEAD_NO || ( pev->flags & FL_KILLME ) || m_bRescued )
		return;
	const float now = gpGlobals->time;
	if( now >= m_nextSense )
	{
		m_nextSense = now + kSenseGap;
		SenseTick( now );
	}
	ServiceLeader( now );
	ServiceHome( now );
	ServiceFight( now );
	State s = State::Idle;
	if( now < m_blindUntil )
		s = State::Blinded;
	else if( m_bCowering )
		s = State::Cowering;
	else if( m_bFollowing && m_bPaused )
		s = State::Paused;
	else if( m_bFollowing )
		s = State::Following;
	else if( m_aimScared || now < m_rebelScaredUntil )
		s = State::Scared;
	else if( now < m_yieldUntil )
		s = State::Yielding;
	SetState( s );
	ServiceMove( now );
	ServiceCues( now );
}

void CNpcHostage::SenseTick( float now )
{
	using namespace tf_hostage_rules;
	const Vector myEye = pev->origin + pev->view_ofs;
	const Vector myCentre = ( pev->absmin + pev->absmax ) * 0.5f;
	const float maxCheck = kSeeRange > kAimRange ? kSeeRange : kAimRange;
	bool scaredByAim = false;
	const char *lostHomeWhy = nullptr;	// P15cq.5 (D5.5): a Lost hostage checks every living Rebel
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		bool skip = !pl || !pl->IsPlayer() || !pl->IsAlive() || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ) || pl->m_tfTeam == tf_teams::Team::Unassigned;
#ifdef TF_DEV_TESTS
		skip = skip || ( s_devIgnoreHost && !( pl->pev->flags & FL_FAKECLIENT ));
#endif
		if( skip )
		{
			m_aim[i] = AimTimer();
			continue;
		}
		const Vector plEye = pl->pev->origin + pl->pev->view_ofs;
		const float dist = ( plEye - myEye ).Length();
		bool los = false;
		if( dist <= maxCheck )
		{
			TraceResult tr;
			UTIL_TraceLine( myEye, plEye, ignore_monsters, ignore_glass, edict(), &tr );
			los = tr.flFraction >= 1.0f || tr.pHit == pl->edict();
		}
		// H11: the angle between where he looks and the line from his eye to the hostage's body
		float offAxis = 180.0f;
		if( los )
		{
			UTIL_MakeVectors( pl->pev->v_angle );
			const Vector toMe = ( myCentre - plEye ).Normalize();
			float c = DotProduct( gpGlobals->v_forward, toMe );
			c = c > 1.0f ? 1.0f : ( c < -1.0f ? -1.0f : c );
			offAxis = acosf( c ) * kRad2Deg;
		}
		const bool aimed = AimCounts( HeldKindOf( pl ), true, dist, offAxis, los );
		const bool aimScared = StepAim( m_aim[i], aimed, now );
		if( aimScared )
			scaredByAim = true;
		if( los && !tf_ghost_server::IsGhost( pl ))
		{
			// P15ct.8 (H106, H107): what it sees for its zone run: a living Rebel (the H9 rule: line of sight, 25 m, never a ghost) and a Special Force member within 20 m
			if( pl->m_tfTeam == tf_teams::Team::Rebel && dist <= kSeeRange )
			{
				m_lastRebelSeen = now;
				if( dist <= tf_hostage_lost::kRunRebelSeen )
					m_lastRebelSeenNear = now;
			}
			else if( pl->m_tfTeam == tf_teams::Team::SpecialForce && dist <= tf_hostage_lost::kWaitForSf )
				m_lastSfNear = now;
		}
		if(( m_control.now == tf_hostage_control::Control::Lost || ( m_control.now == tf_hostage_control::Control::EscapingAlone && m_control.beforeRun == tf_hostage_control::Control::Lost )) && !lostHomeWhy && pl->m_tfTeam == tf_teams::Team::Rebel )
		{
			// P15cq.5 (H70 to H72): the Rebel's distance, whether it sees him (a ghost is never seen) and the H11 aim rule decide whether it goes home
			const tf_hostage_lost::RebelNear rn = { dist, SeesFor( dist, los, true, tf_ghost_server::IsGhost( pl ), now, -1000.0f ), aimScared, false };
			lostHomeWhy = tf_hostage_lost::GoHomeWhy( m_trait, rn );
		}

		if( m_bFollowing || m_bCowering || m_control.now == tf_hostage_control::Control::GoingHome )
			continue;	// it follows, hides or walks home: no wave for a member it sees
		const bool ghost = tf_ghost_server::IsGhost( pl );
		if( !SeesFor( dist, los, true, ghost, now, m_lastSeenSay[i] ))
			continue;
		if( !VoiceAllowed( now, m_lastVoice, false ))
			continue;	// try again at the next tick: the announcement waits for the voice gap
		if( pl->m_tfTeam == tf_teams::Team::SpecialForce )
		{
			m_lastSeenSay[i] = now;
			m_hYieldTo = pl;
			m_yieldUntil = now + kYieldTime;
			m_waveDone = false;
			Say( Voice::SeenBySf );
			ALERT( at_aiconsole, "TFHOSTAGE sees ent=%d player=%d team=sf dist=%.1fm\n", entindex(), i, dist / kInchesPerMeter );
		}
		else if( pl->m_tfTeam == tf_teams::Team::Rebel )
		{
			m_lastSeenSay[i] = now;
			m_rebelScaredUntil = now + kRebelScare;
			Say( Voice::SeenByRebel );
			ALERT( at_aiconsole, "TFHOSTAGE sees ent=%d player=%d team=rebel dist=%.1fm\n", entindex(), i, dist / kInchesPerMeter );
		}
	}
	if( scaredByAim != m_aimScared )
		ALERT( at_aiconsole, "TFHOSTAGE aim ent=%d scared=%d\n", entindex(), scaredByAim ? 1 : 0 );
	m_aimScared = scaredByAim;
	if( lostHomeWhy )
		SendHome( lostHomeWhy );
}

bool CNpcHostage::InRole( tf_hostage_rules::Seq role ) const
{
	for( int k = 0; k < m_seqVarN[(int)role]; k++ )
		if( m_seqVar[(int)role][k] == pev->sequence )
			return true;
	return false;
}

void CNpcHostage::PlayRole( tf_hostage_rules::Seq role, int variant )
{
	using tf_hostage_rules::Seq;
	int idx = -1;
	const int n = m_seqVarN[(int)role];
	if( n > 0 )
	{
		if( variant < 0 )
			variant = n > 1 ? RANDOM_LONG( 0, n - 1 ) : 0;
		idx = m_seqVar[(int)role][variant % n];
	}
	else
		idx = m_seqIdx[(int)Seq::Idle];	// a role the model lacks: the idle
	m_curRole = (int)role;
	if( idx < 0 )
		return;
	pev->sequence = idx;
	pev->frame = 0;
	ResetSequenceInfo();
}

void CNpcHostage::Gesture( tf_hostage_rules::Seq role )
{
	if( m_seqVarN[(int)role] <= 0 )
		return;
	m_gesture = (int)role;
	m_gestureUntil = gpGlobals->time + 3.0f;
	PlayRole( role );
}

// P15cq.2 (H69, D2.8): a following hostage ducks while its leader ducks, and stands again when he stands
void CNpcHostage::KeepLeaderCrouch( void )
{
	CBaseEntity *l = m_hLeader;
	const bool leaderDucked = m_bFollowing && l && l->IsPlayer() && FBitSet( l->pev->flags, FL_DUCKING );
	if( leaderDucked || ( m_bFollowing && m_trailDuck ))	// P15ct.7 (H99): also on a stretch of his trail where he ducked
	{
		if( !m_bDucked )
			SetDucked( true );
		m_bLeaderDuck = m_bDucked ? 1 : 0;
	}
	else if( m_bLeaderDuck )
	{
		if( !m_bDucked || SetDucked( false ))
			m_bLeaderDuck = 0;		// the standing hull must fit; if not it stays ducked and this tries again (P15ct.7: a follower is always moving, the idle rule would never stand it up)
	}
}

void CNpcHostage::ApplyPose( float now )
{
	using tf_hostage_rules::Seq;
#ifdef TF_DEV_TESTS
	if( m_devRole >= 0 && now < m_devUntil )
	{
		if( !InRole( (Seq)m_devRole ) || m_fSequenceFinished )
			PlayRole( (Seq)m_devRole );
		return;
	}
#endif
	Seq want = Seq::Idle;
	bool restarts = true;	// a sequence that does not loop starts again when it ends (the models flag the idles as play-once: a new variant is picked)
	const bool fleeing = m_coverPhase == 2 && !m_bCowering;
	const bool scaredNow = m_state == State::Scared || fleeing || LostRunning() || ( ZoneRunning() && m_trait == tf_hostage_rules::Trait::Coward ) || m_control.now == tf_hostage_control::Control::GoingHome;	// P15cq.5: a Lost coward runs scared; a hostage sent home walks afraid
	const bool fighting = m_bFollowing && now - m_lastFightSeen < tf_hostage_rules::kGunfightWindow;
	const bool backing = m_backUntil > now;
	// cower: into, loop, exit (the same N of 1..3)
	const bool inCower = m_curRole == (int)Seq::CowerInto || m_curRole == (int)Seq::CowerLoop;
	int variant = -1;
	if( m_state == State::Blinded )
		want = Seq::Blinded;
	else if( now < m_flinchUntil )
	{
		want = (Seq)m_flinchRole;
		restarts = false;
	}
	else if( m_bAir && !FBitSet( pev->flags, FL_ONGROUND ) && pev->waterlevel < 2 )
		want = ( m_bAirJump && pev->velocity.z > 0.0f ) ? Seq::Jump : Seq::Fall;	// P15cm.3b: a jump up, then the fall; a drop is the fall
	else if( m_gesture >= 0 && now < m_gestureUntil && !( m_curRole == m_gesture && m_fSequenceFinished && InRole( (Seq)m_gesture )))
	{
		want = (Seq)m_gesture;
		restarts = false;
	}
	else if( m_bDucked && MovingNow())
		want = scaredNow ? Seq::CrouchWalkScared : Seq::CrouchWalk;
	else if( MovingNow() && ( LostSneaking() || ZoneSneaking()))
		want = Seq::SneakWalk;		// P15cq.5: the brave and the neutral sneak to their cover
	else if( MovingNow())
	{
		if( backing )
			want = Seq::WalkBack;
		else if( gpGlobals->time - m_trailMovedAt < 0.25f ? m_trailRun != 0 : m_movementActivity == ACT_RUN )
			want = scaredNow ? Seq::RunScared : Seq::Run;
		else
			want = scaredNow ? Seq::WalkScared : Seq::Walk;
	}
	else if( m_state == State::Cowering )
	{
		// into -> loop (the loop keeps its N)
		if( !inCower )
		{
			m_cowerN = RANDOM_LONG( 0, 2 );
			want = Seq::CowerInto;
			restarts = false;
		}
		else if( m_curRole == (int)Seq::CowerInto && !m_fSequenceFinished )
		{
			want = Seq::CowerInto;
			restarts = false;
		}
		else
			want = Seq::CowerLoop;
		variant = m_cowerN;
	}
	else if( m_curRole == (int)Seq::CowerLoop || m_curRole == (int)Seq::CowerInto || ( m_curRole == (int)Seq::CowerExit && !m_fSequenceFinished ))
	{
		want = Seq::CowerExit;	// it came out of hiding: the exit plays once, then the pose of the state
		restarts = false;
		variant = m_cowerN;
	}
	else if( ZoneHolding())
		want = now - m_lastFightSeen < tf_hostage_rules::kGunfightWindow ? Seq::CrouchScared : ( m_bHasCover ? Seq::SneakIdle : Seq::CrouchIdle );	// P15cq.6: it waits in its cover for 3 s of quiet
	else if( LostHolding())
		want = now - m_lastFightSeen < tf_hostage_rules::kGunfightWindow ? Seq::CrouchScared : ( m_lostCoverFound ? Seq::SneakIdle : Seq::CrouchIdle );	// P15cq.5: it waits in its cover (crouched where it stands when it found none)
	else if( m_bDucked )
		want = ( m_state == State::Paused || scaredNow ) ? Seq::CrouchScared : Seq::CrouchIdle;
	else if( m_state == State::Paused )
		want = Seq::CrouchScared;
	else if( m_state == State::Scared )
		want = Seq::Scared;
	else if( m_state == State::Yielding && !m_waveDone )
	{
		want = Seq::Wave;
		restarts = false;
		if( m_curRole == (int)Seq::Wave && m_fSequenceFinished )
		{
			m_waveDone = true;	// once: then the idle until the yield ends
			want = Seq::Idle;
			restarts = true;
		}
	}
	else if( m_bFollowing )
		want = fighting ? Seq::ScaredFollow : Seq::IdleFollow;
	if( m_state == State::Cowering && want == Seq::CowerLoop )
		restarts = true;
	const bool inRole = m_seqVarN[(int)want] > 0 ? InRole( want ) : pev->sequence == m_seqIdx[(int)Seq::Idle];
	if( m_curRole != (int)want || !inRole || ( restarts && m_fSequenceFinished ))
		PlayRole( want, variant );

	// H8: while it yields it turns to the member it saw (it never moves)
	if( m_state == State::Yielding )
	{
		CBaseEntity *to = m_hYieldTo;
		if( to )
		{
			const Vector d = to->pev->origin - pev->origin;
			pev->ideal_yaw = UTIL_VecToYaw( d );
			ChangeYaw( (int)pev->yaw_speed );
		}
	}
}

int CNpcHostage::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	using tf_hostage_rules::Voice;
	if( pev->deadflag != DEAD_NO )
		return BaseClass::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );
	// H12: every kind of damage, from anyone, loses health from 100 (no armour; no team check). H13: the voice and the flashbang's blinded pose.
	const tf_damage_kind::Kind kind = tf_damage_kind::FromBits( bitsDamageType, TF_DamageMasks());
	const float before = pev->health;
	const int took = BaseClass::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );
	const int attackerIdx = FNullEnt( pevAttacker ) ? 0 : ENTINDEX( ENT( pevAttacker ));
	ALERT( at_aiconsole, "TFHOSTAGE damage ent=%d kind=%s attacker=%d dmg=%.1f hp=%.0f->%.0f\n", entindex(), tf_damage_kind::Name( kind ), attackerIdx, flDamage, before, pev->health );
	if( attackerIdx > 0 && attackerIdx < 33 && !FNullEnt( pevAttacker ) && FBitSet( pevAttacker->flags, FL_FAKECLIENT ))
		ALERT( at_console, "TFBOTH hostage-hurt ent=%d attacker=%d kind=%s dmg=%.1f hp=%.0f->%.0f inflictor=%s\n", entindex(), attackerIdx, tf_damage_kind::Name( kind ), flDamage, before, pev->health,
			FNullEnt( pevInflictor ) ? "none" : STRING( pevInflictor->classname ));	// P15cm.6: a bot hurt a hostage (the evidence counts them)
	if( pev->deadflag != DEAD_NO || m_bDying || pev->health <= 0.0f )
		return took;	// Killed ran: the death line
	if( kind == tf_damage_kind::Kind::Concussion )
	{
		const float t = FlashEffectTime();
		m_blindUntil = gpGlobals->time + t;
		Say( Voice::Flashed );
		ALERT( at_aiconsole, "TFHOSTAGE blinded ent=%d for=%.1fs\n", entindex(), t );
	}
	else
	{
		m_flinchUntil = gpGlobals->time + kFlinchTime;
		m_flinchRole = (int)tf_hostage_rules::FlinchRoleFor( m_LastHitGroup );	// P15cq.2 (D2.9): a limb has its own flinch
		Say( Voice::Pain );
	}
	return took;
}

//=========================================================
// P15cm.3: calling, the gunfight, following, the rescue
//=========================================================
const tf_nav::ILinkCost *CNpcHostage::PathLinkCost( void ) const
{
	return tf_hostage_server::HostageLinkCost();
}

bool CNpcHostage::MovingNow( void ) const
{
	if( gpGlobals->time - m_trailMovedAt < 0.25f )
		return true;		// P15ct.7: it walked its rescuer's trail this moment (no route is running)
	return m_curMove != tf_hostage_rules::FollowMove::Stand && m_curMove != tf_hostage_rules::FollowMove::Wait && m_movementGoal != MOVEGOAL_NONE
		&& ( m_movementActivity == ACT_WALK || m_movementActivity == ACT_RUN );
}

BOOL CNpcHostage::BuildRoute( const Vector &vecGoal, int iMoveFlag, CBaseEntity *pTarget )
{
	if( !tf_nav_world::Loaded())
		return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int to = tf_nav_world::NearestReachableNode( vecGoal, m_ability, edict());
	// P15cm.7c (H50): an end of the walk that stands off the graph (the leader on a stair or a ledge no waypoint is near, the hostage itself after a landing): the walk goes to the nearest waypoint
	// within kOffGraphReach instead (the stock route, a short straight walk); it plans on the graph again at the next re-plan. Before, there was no route at all and the hostage waited
	if( to < 0 || tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict()) < 0 )
	{
		int cand[8];
		const bool offStart = to >= 0;
		const Vector at = offStart ? FeetPos() : vecGoal;
		const int n = g.NearestCandidates( tf_nav_world::FromVector( at ), m_ability, kOffGraphReach, cand, 8 );
		for( int i = 0; i < n; i++ )
			if( !( g.At( cand[i] ).flags & tf_nav::kNodeNoHostage ))
			{
				ALERT( at_aiconsole, "TFHOSTAGE off-graph ent=%d end=%s node=%d\n", entindex(), offStart ? "hostage" : "goal", cand[i] );
				return BaseClass::BuildRoute( tf_nav_world::ToVector( g.At( cand[i] ).floor ), iMoveFlag, pTarget );
			}
	}
	if( to >= 0 && ( g.At( to ).flags & tf_nav::kNodeNoHostage ) && !tf_hostage_server::NoHostageRelaxed())
	{
		// the search never enters such a node (PathLinkCost): the goal becomes the nearest waypoint a hostage may use
		int cand[32];
		const int n = g.NearestCandidates( tf_nav_world::FromVector( vecGoal ), m_ability, 1200.0f, cand, 32 );
		for( int i = 0; i < n; i++ )
			if( !( g.At( cand[i] ).flags & tf_nav::kNodeNoHostage ))
				return BaseClass::BuildRoute( tf_nav_world::ToVector( g.At( cand[i] ).floor ), iMoveFlag, pTarget );
		return FALSE;
	}
	return BaseClass::BuildRoute( vecGoal, iMoveFlag, pTarget );
}

Schedule_t *CNpcHostage::GetScheduleOfType( int Type )
{
	if( Type == SCHED_FAIL && m_curMove != tf_hostage_rules::FollowMove::Stand && !m_bRouteBusy )		// P15cm.6b: a spent search budget is not "no route": it asks again at once
		m_lastPathFail = gpGlobals->time;	// no route to the goal: FollowStep waits (P15cm.3b: at any distance)
	return BaseClass::GetScheduleOfType( Type );
}

void CNpcHostage::MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval )
{
	UpdateGaitRate();
	BaseClass::MoveExecute( pTargetEnt, vecDir, flInterval );
}

void CNpcHostage::UpdateGaitRate( void )
{
	if( m_movementActivity == ACT_WALK || m_movementActivity == ACT_RUN )
	{
		// the speed of a man (tf_speed) whatever the walk and run sequences move by themselves: the playback rate follows the speed
		const float want = WantedSpeed( m_movementActivity == ACT_RUN );
		if( m_flGroundSpeed > 1.0f )
		{
			const float rate = want / m_flGroundSpeed;
			pev->framerate = rate < 0.2f ? 0.2f : ( rate > 4.0f ? 4.0f : rate );
		}
		else
		{
			m_flGroundSpeed = want;
			pev->framerate = 1.0f;
		}
	}
}

//=========================================================
// P15cm.3b: crouch, drop and jump links (the zombie NPC's execution, tf_npc_move), the hull, the body in the way
//=========================================================
bool CNpcHostage::DuckThunk( CNpcBase *npc, bool duck )
{
	return static_cast<CNpcHostage *>( npc )->SetDucked( duck );
}

void CNpcHostage::LaunchThunk( CNpcBase *npc, const tf_nav::Steer &s, bool hop )
{
	CNpcHostage *h = static_cast<CNpcHostage *>( npc );
	h->m_bAirJump = ( s.style == tf_nav::MoveStyle::Jump || s.style == tf_nav::MoveStyle::CrouchJump ) ? 1 : 0;
	if( hop )
		ALERT( at_console, "TFHOSTAGE hop ent=%d to=%d: a step above the walk, jumped onto\n", h->entindex(), s.node );
}

tf_npc_move::Agent CNpcHostage::MoveAgent( void )
{
	tf_npc_move::Agent a;
	a.npc = this;
	a.runSpeed = tf_speed::kBaseMaxSpeed;
	a.walkSpeed = tf_speed::kMinMaxSpeed;
	a.swimSpeed = 0.0f;		// H42: a hostage never swims
	a.stanceSpeed = WantedSpeed( m_movementActivity == ACT_RUN );
	a.ducked = &m_bDucked;
	a.setDucked = &CNpcHostage::DuckThunk;
	a.air = &m_bAir;
	a.launchNode = &m_iLaunchNode;
	a.launches = &m_iLaunches;
	a.lastLaunch = &m_flLastLaunch;
	a.onLaunch = &CNpcHostage::LaunchThunk;
	a.walkToLedge = true;		// P15cm.7c (H50)
	return a;
}

bool CNpcHostage::SetDucked( bool duck )
{
	if( duck == ( m_bDucked != 0 ))
		return true;
	if( duck )
	{
		UTIL_SetSize( pev, kHostageMins, kHostageDuckMaxs );
		pev->view_ofs = Vector( 0, 0, 28 );
		m_bDucked = 1;
	}
	else
	{
		UTIL_SetSize( pev, kHostageMins, kHostageMaxs );
		TraceResult tr;
		TRACE_MONSTER_HULL( edict(), pev->origin, pev->origin, dont_ignore_monsters, edict(), &tr );
		if( tr.fStartSolid || tr.fAllSolid )
		{
			UTIL_SetSize( pev, kHostageMins, kHostageDuckMaxs );		// the standing hull does not fit here
			return false;
		}
		pev->view_ofs = Vector( 0, 0, 56 );
		m_bDucked = 0;
	}
	ALERT( at_aiconsole, "TFHOSTAGE crouch ent=%d %s origin=(%.0f %.0f %.0f)\n", entindex(), duck ? "on" : "off", pev->origin.x, pev->origin.y, pev->origin.z );
	return true;
}

void CNpcHostage::Move( float flInterval )
{
	// the monster route runs ahead of the follower (it advances 32 u before a waypoint): with jump and drop links the walk goes to the node the follower targets
	if( m_iRouteIndex > 0 && m_navFollower.Active() && m_movementGoal == MOVEGOAL_LOCATION )
		FillRouteFromFollower( bits_MF_TO_LOCATION );
	BaseClass::Move( flInterval );
}

void CNpcHostage::NoteLink( const tf_nav::Steer &s )
{
	using tf_nav::MoveStyle;
	if( s.style != MoveStyle::Crouch && s.style != MoveStyle::Jump && s.style != MoveStyle::CrouchJump && s.style != MoveStyle::Drop )
	{
		m_iLinkLogNode = -1;
		return;
	}
	if( s.node == m_iLinkLogNode )
		return;
	m_iLinkLogNode = s.node;
	const char *name = s.style == MoveStyle::Crouch ? "crouch" : ( s.style == MoveStyle::Drop ? "drop" : ( s.style == MoveStyle::Jump ? "jump" : "crouchjump" ));
	ALERT( at_console, "TFHOSTAGE link ent=%d style=%s from=%d to=%d\n", entindex(), name, m_navFollower.PrevNode(), s.node );
}

bool CNpcHostage::ExecuteStyle( const tf_nav::Steer &s, float interval )
{
	NoteLink( s );
	UpdateGaitRate();
	tf_npc_move::Agent a = MoveAgent();
	return tf_npc_move::ExecuteStyle( a, s, interval );
}

// H43: HandleStuck found a monster or a player on the blocked link. Its own leader keeps the P15cm.3 side-step. Anyone else: it slides past (the 25 / 50 / 80 degree tries) when there is room;
// blocked for 1.5 s it plans again with that link avoided for 5 s when the new route is at most twice the old one; else it waits a second, then tries again. Nothing is learned map-wide.
void CNpcHostage::OnBodyInTheWay( CBaseEntity *body, const tf_nav::Steer &s )
{
	using namespace tf_hostage_rules;
	if( !body || !body->IsAlive() || s.blockedTo < 0 )
		return;
	const float now = gpGlobals->time;
	if( now - m_blockLast > 2.5f || s.blockedTo != m_iBlockTo )
		m_blockStart = now;
	m_blockLast = now;
	m_iBlockTo = s.blockedTo;
	const float blockedFor = now - m_blockStart;
	m_nBlocked++;
	CBaseEntity *leader = m_hLeader;
	const bool isLeader = leader && body == leader;
	CNpcHostage *fellow = dynamic_cast<CNpcHostage *>( body );
	const bool sameFile = fellow && fellow->m_bFollowing && m_bFollowing && (CBaseEntity *)fellow->m_hLeader == (CBaseEntity *)m_hLeader && StrictRescuer();	// P15ct.7 (H100): a follower of the same rescuer is in its file: no tie-break, no queue
	bool slid = false, found = false, avoided = false;
	float newLen = 0.0f, oldLen = 0.0f;
	if( !isLeader )
	{
		tf_npc_move::Agent a = MoveAgent();
		slid = tf_npc_move::WalkToward( a, tf_nav_world::ToVector( tf_nav_world::Graph().At( s.blockedTo ).floor ), 0.25f );
		if( !slid && blockedFor >= kBlockedReplan && s.blockedFrom >= 0 )
		{
			const int goal = m_navFollower.GoalNode();
			const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict() );
			if( from >= 0 && goal >= 0 )
			{
				tf_nav::Path *p1 = new tf_nav::Path(), *p2 = new tf_nav::Path();
				const bool oldOk = PlanPath( from, goal, *p1 ) == tf_nav::SearchResult::Found && p1->count > 0;
				m_navBlacklist.Add( s.blockedFrom, s.blockedTo, now + kBlockedAvoid );
				avoided = true;
				found = oldOk && PlanPath( from, goal, *p2 ) == tf_nav::SearchResult::Found && p2->count > 0;
				oldLen = p1->cost;
				newLen = p2->cost;
				delete p1;
				delete p2;
			}
		}
	}
	const BlockedAction act = OnBlocked( isLeader, slid, blockedFor, found, newLen, oldLen );
	if( avoided && act != BlockedAction::Reroute )
		m_navBlacklist.Remove( s.blockedFrom, s.blockedTo );	// nothing to avoid: it waits for the body to move
	if( !isLeader && !slid && !sameFile && blockedFor >= kYieldAfter && act != BlockedAction::Reroute && ResolveBlock( body, now, blockedFor ))
		return;
	if( act == BlockedAction::Wait )
		m_blockWaitUntil = now + 1.0f;
	ALERT( at_console, "TFHOSTAGE blocked ent=%d by=%d action=%s for=%.1fs link=%d->%d route=%.0f->%.0f\n", entindex(), body->entindex(), BlockedActionName( act ), blockedFor, s.blockedFrom, s.blockedTo, oldLen, newLen );
}

// P15cm.6b: a free straight step of `dist` along `dir` (flat): nothing in the hull's way, a floor within 36 u under its end
static bool FreeStep( CNpcHostage *h, const Vector &me, const Vector &dir, float dist, Vector &dest )
{
	dest = me + dir * dist;
	TraceResult tr;
	TRACE_MONSTER_HULL( h->edict(), me + Vector( 0, 0, 1 ), dest + Vector( 0, 0, 1 ), dont_ignore_monsters, h->edict(), &tr );
	if( tr.flFraction < 1.0f )
	{
		// a stair or a ramp: the same walk one step (18 u) higher
		TRACE_MONSTER_HULL( h->edict(), me + Vector( 0, 0, 19 ), dest + Vector( 0, 0, 19 ), dont_ignore_monsters, h->edict(), &tr );
		if( tr.flFraction < 1.0f )
			return false;
	}
	if( tr.fStartSolid || tr.fAllSolid )
		return false;
	TraceResult fl;
	UTIL_TraceLine( dest + Vector( 0, 0, 24 ), dest - Vector( 0, 0, 56 ), ignore_monsters, ignore_glass, h->edict(), &fl );
	return fl.flFraction < 1.0f && !fl.fStartSolid;
}

float CNpcHostage::LeaderDist( void )
{
	CBaseEntity *l = m_hLeader;
	if( !l || !m_bFollowing )
		return 0.0f;
	return ( Vector( l->pev->origin.x, l->pev->origin.y, l->pev->absmin.z ) - GetAbsOrigin()).Length();
}

// P15cm.6b: the tie-break. Never two bodies waiting for each other: this one steps aside, or the hostage that blocks it is asked to (tf_hostage_rules::YieldsTo). true = one of them is moving aside
bool CNpcHostage::ResolveBlock( CBaseEntity *body, float now, float blockedFor )
{
	CNpcHostage *other = dynamic_cast<CNpcHostage *>( body );
	const tf_hostage_rules::BodyFacts me = { true, m_bFollowing != 0, LeaderDist(), entindex() };
	const tf_hostage_rules::BodyFacts them = { other != nullptr, other && other->Following(), other ? other->LeaderDist() : 0.0f, body->entindex() };
	if( tf_hostage_rules::YieldsTo( me, them ) && StartBodyYield( body, now, other ? "hostage" : "body" ))
		return true;
	if( other && other->RequestYield( this ))
	{
		ALERT( at_console, "TFHOSTAGE yield-asked ent=%d by=%d for=%.1fs\n", other->entindex(), entindex(), blockedFor );
		m_blockWaitUntil = now + 1.0f;
		return true;
	}
	if( other )
	{
		// the one in the way is boxed in (a doorway filled by two standing hostages): ask the hostage beside it, so that one of them gets room
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityInSphere( e, body->pev->origin, 72.0f )) != nullptr )
		{
			CNpcHostage *nb = e != this && e != body ? dynamic_cast<CNpcHostage *>( e ) : nullptr;
			if( nb && nb->IsAlive() && !nb->Following() && nb->RequestYield( this ))
			{
				ALERT( at_console, "TFHOSTAGE yield-asked ent=%d by=%d for=%.1fs (beside %d)\n", nb->entindex(), entindex(), blockedFor, body->entindex());
				m_blockWaitUntil = now + 1.0f;
				return true;
			}
		}
	}
	return other && !tf_hostage_rules::YieldsTo( me, them ) ? StartBodyYield( body, now, "other-no-room" ) : false;		// the other one has no room to step aside (a closet, a corner): this one does
}

// P15cm.6b: step aside from `from`: away from it first, then to the sides, then back toward it; the hold is kYieldHold, the walk at most 2 s of it
bool CNpcHostage::StartBodyYield( CBaseEntity *from, float now, const char *why )
{
	if( m_bCowering || Blinded() || !from )
		return false;
	const Vector me = GetAbsOrigin();
	Vector away( me.x - from->pev->origin.x, me.y - from->pev->origin.y, 0.0f );
	const float len = away.Length();
	away = len > 1.0f ? away * ( 1.0f / len ) : Vector( 1, 0, 0 );
	static const float kTurn[7] = { 0.0f, 60.0f, -60.0f, 120.0f, -120.0f, 90.0f, -90.0f };
	for( int k = 0; k < 7; k++ )
	{
		const float a = kTurn[k] * ( M_PI / 180.0f );
		const Vector dir( away.x * cosf( a ) - away.y * sinf( a ), away.x * sinf( a ) + away.y * cosf( a ), 0.0f );
		Vector dest;
		if( !FreeStep( this, me, dir, tf_hostage_rules::kYieldDist, dest ))
			continue;
		m_bodyYieldGoal = dest;
		m_bodyYieldStart = now;
		m_bodyYieldUntil = now + tf_hostage_rules::kYieldHold;
		m_blockLast = -100.0f;		// the block count starts again after the yield
		m_nBlockYields++;
		ALERT( at_console, "TFHOSTAGE yield ent=%d for=%d why=%s to=(%.0f %.0f %.0f) following=%d\n", entindex(), from->entindex(), why, dest.x, dest.y, dest.z, m_bFollowing ? 1 : 0 );
		return true;
	}
	if( now >= m_nextYieldLog )
	{
		m_nextYieldLog = now + 5.0f;
		ALERT( at_console, "TFHOSTAGE yield ent=%d for=%d why=%s no-room\n", entindex(), from->entindex(), why );
	}
	return false;
}

bool CNpcHostage::RequestYield( CBaseEntity *from )
{
	const float now = gpGlobals->time;
	if( now < m_bodyYieldUntil )
		return true;		// it is stepping aside already
	return StartBodyYield( from, now, "asked" );
}

// P15cm.7d (H51): the crowd rule. A narrow link (a doorway, a ledge, a hop, a crouch passage: tf_hostage_rules::NarrowLink) takes one following hostage at a time: the first to reach its start holds the ticket
// (tf_hostage_server::Turns) until it is across; the others stand kQueueBack before the start, in the order they came, and go when the ticket is free. A ticket lapses when its holder stops asking, after
// kTurnHoldMax, and a hostage that has waited kTurnWaitMax goes anyway. true = this one waits (the caller does not move it).
bool CNpcHostage::WaitForTurn( float now )
{
	using namespace tf_hostage_rules;
	if( !tf_nav_world::Loaded())
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	int from = -1, to = -1;
	const bool haveLink = m_navFollower.Active() && m_navFollower.CurrentLink( from, to ) && from >= 0 && to >= 0;
	LinkTurns &turns = tf_hostage_server::Turns();
	if( m_turnState == TurnState::Granted )
	{
		if( haveLink && from == m_turnFrom && to == m_turnTo )
			m_turnOnLink = true;
		const bool across = m_turnOnLink && !( haveLink && from == m_turnFrom && to == m_turnTo );
		if( across || now - m_turnGrantedAt > 4.0f + kTurnHoldMax )
		{
			EndTurn();		// it is across (the follower is on the next link) or it never got onto the link: the ticket is free
		}
		else
		{
			turns.Request( m_turnFrom, m_turnTo, entindex(), now, 0.0f );		// it holds it: asking again keeps it
			return false;
		}
	}
	if( m_turnState == TurnState::None )
	{
		if( !haveLink || !tf_hostage_server::LinkNarrow( from, to ))
			return false;
		const Vector start = tf_nav_world::ToVector( g.At( from ).floor );
		if(( start - GetAbsOrigin()).Length2D() > kQueueBack + 40.0f )
			return false;		// it is well along the link already (a re-plan in the middle of it): no waiting
		m_turnFrom = from;
		m_turnTo = to;
		m_turnSince = now;
		m_turnGoalUntil = 0.0f;
		m_turnAnnounced = false;
		m_turnState = TurnState::Waiting;
	}
	else if( m_turnState == TurnState::Waiting && ( tf_nav_world::ToVector( g.At( m_turnFrom ).floor ) - GetAbsOrigin()).Length2D() > kQueueBack + 120.0f )
	{
		EndTurn();		// it was taken away from the link (a cover run, a yield, a new route): the wait is over
		return false;
	}
	// waiting for (or asking for) the turn at m_turnFrom -> m_turnTo
	const Turn t = turns.Request( m_turnFrom, m_turnTo, entindex(), now, now - m_turnSince );
	if( t == Turn::Go )
	{
		const float waited = now - m_turnSince;
		if( waited > 0.2f )
			ALERT( at_console, "TFHOSTAGE turn go ent=%d link=%d->%d waited=%.1fs\n", entindex(), m_turnFrom, m_turnTo, waited );
		m_turnState = TurnState::Granted;
		m_turnGrantedAt = now;
		m_turnOnLink = haveLink && from == m_turnFrom && to == m_turnTo;
		return false;
	}
	if( !m_turnAnnounced )
	{
		m_turnAnnounced = true;
		// the first think of the wait: where it stands back (kQueueBack before the start of the link, away from its far end), once
		m_nTurnWaits++;
		const Vector me = GetAbsOrigin();
		const Vector start = tf_nav_world::ToVector( g.At( m_turnFrom ).floor ), end = tf_nav_world::ToVector( g.At( m_turnTo ).floor );
		Vector away( start.x - end.x, start.y - end.y, 0.0f );
		const float len = away.Length();
		const float have = ( start - me ).Length2D();
		if( len > 1.0f && have < kQueueBack * 0.75f )
		{
			away = away * ( 1.0f / len );
			Vector dest;
			if( FreeStep( this, me, away, kQueueBack - have, dest ))
			{
				m_turnGoal = dest;
				m_turnGoalUntil = now + 2.5f;
			}
		}
		ALERT( at_console, "TFHOSTAGE turn wait ent=%d link=%d->%d holder=%d queued=%d back=%d\n", entindex(), m_turnFrom, m_turnTo, turns.Holder( m_turnFrom, m_turnTo, now ), turns.Queued( m_turnFrom, m_turnTo, now ), m_turnGoalUntil > now ? 1 : 0 );
	}
	Vector d = m_turnGoal - GetAbsOrigin();
	d.z = 0.0f;
	if( now < m_turnGoalUntil && d.Length() > 24.0f )
		MoveTo( FollowMove::Walk, m_turnGoal );
	else
		MoveTo( FollowMove::Stand, GetAbsOrigin());
	return true;
}

void CNpcHostage::EndTurn( void )
{
	if( m_turnState != TurnState::None )
		tf_hostage_server::Turns().Release( m_turnFrom, m_turnTo, entindex());
	m_turnState = TurnState::None;
	m_turnFrom = m_turnTo = -1;
	m_turnOnLink = false;
	m_turnGoalUntil = 0.0f;
}

bool CNpcHostage::ServiceBodyYield( float now )
{
	if( now >= m_bodyYieldUntil )
		return false;
	if( m_bCowering || Blinded())
	{
		m_bodyYieldUntil = 0.0f;
		return false;
	}
	Vector d = m_bodyYieldGoal - GetAbsOrigin();
	d.z = 0.0f;
	if( d.Length() > 24.0f && now < m_bodyYieldStart + 2.0f )
		MoveTo( tf_hostage_rules::FollowMove::Walk, m_bodyYieldGoal );
	else
		MoveTo( tf_hostage_rules::FollowMove::Stand, GetAbsOrigin());
	return true;
}

// P15cm.6b: no route to the leader: a hop of up to kHopDist straight toward him (then the same again next second while there is still none)
bool CNpcHostage::HopToward( const Vector &lf, float now )
{
	const Vector me = GetAbsOrigin();
	if( fabsf( lf.z - me.z ) > tf_hostage_rules::kHopRise )
		return false;		// he is on another floor: a straight walk would go off a ledge
	Vector to( lf.x - me.x, lf.y - me.y, 0.0f );
	const float len = to.Length();
	if( len < 1.0f )
		return false;
	to = to * ( 1.0f / len );
	const float room = len - 40.0f;		// stops short of the leader's body (two hulls and a margin): a hull trace into him would never be free
	const float hop = room < tf_hostage_rules::kHopDist ? room : tf_hostage_rules::kHopDist;
	if( hop < 12.0f )
		return false;
	static const float kTurn[5] = { 0.0f, 30.0f, -30.0f, 60.0f, -60.0f };
	for( int k = 0; k < 5; k++ )
	{
		const float a = kTurn[k] * ( M_PI / 180.0f );
		const Vector dir( to.x * cosf( a ) - to.y * sinf( a ), to.x * sinf( a ) + to.y * cosf( a ), 0.0f );
		Vector dest;
		if( !FreeStep( this, me, dir, hop, dest ))
			continue;
		m_sideGoal = dest;
		m_sideUntil = now + 1.5f;
		m_nHops++;
		ALERT( at_console, "TFHOSTAGE hop ent=%d leader=%d dist=%.1fm no-route-for=%.1fs to=(%.0f %.0f %.0f)\n", entindex(), m_hLeader ? m_hLeader->entindex() : 0, len / tf_hostage_rules::kInchesPerMeter, NoRouteFor( now ), dest.x, dest.y, dest.z );
		return true;
	}
	return false;
}

void CNpcHostage::FaceTowards( const Vector &p )
{
	const Vector d = p - pev->origin;
	if( d.x * d.x + d.y * d.y < 4.0f )
		return;
	pev->ideal_yaw = UTIL_VecToYaw( d );
	ChangeYaw( (int)pev->yaw_speed );
}

CNpcHostage *CNpcHostage::UnderCrosshair( CBasePlayer *pl )
{
	if( !pl )
		return nullptr;
	UTIL_MakeVectors( pl->pev->v_angle );
	const Vector eye = pl->EyePosition();
	TraceResult tr;
	UTIL_TraceLine( eye, eye + gpGlobals->v_forward * tf_hostage_rules::kCallRange, dont_ignore_monsters, pl->edict(), &tr );
	if( FNullEnt( tr.pHit ))
		return nullptr;
	CBaseEntity *e = CBaseEntity::Instance( tr.pHit );
	CNpcHostage *h = e ? dynamic_cast<CNpcHostage *>( e ) : nullptr;
	return ( h && h->pev->deadflag == DEAD_NO && !( h->pev->flags & FL_KILLME ) && !h->m_bRescued && !h->m_bDying ) ? h : nullptr;
}

bool CNpcHostage::FightNearNow( Vector &markPos, float window ) const
{
	const Vector at = ( pev->absmin + pev->absmax ) * 0.5f;
	return tf_hostage_server::FightNear( at, markPos, window ) >= 0;
}

void CNpcHostage::StartFollowing( CBasePlayer *leader, bool takeover )
{
	if( m_bFollowing )
		EndFollowStats( takeover ? "taken-over" : "re-called" );
	m_hLeader = leader;
	m_hCtlLeader = leader;
	m_homeArmed = false;
	m_bFollowing = 1;
	m_bPaused = 0;
	m_bCowering = 0;
	m_coverPhase = 0;
	m_bHasCover = 0;
	m_zrPhase = ZrPhase::Off;	// P15cq.6: a call or a Rebel's Use ends a zone run
	m_lastFollow = tf_hostage_rules::FollowMove::Stand;
	m_curMove = tf_hostage_rules::FollowMove::Stand;
	m_calmedAt = gpGlobals->time;
	m_handoverUntil = 0.0f;
	m_lostActive = false;		// a Lost plan that was running is over (a call, a take-over or a hand-over within the window)
	ResetFollowState( leader, gpGlobals->time );
	ClearSchedule();
	ALERT( at_console, "TFHOSTAGE follow ent=%d leader=%d trait=%s takeover=%d\n", entindex(), leader ? leader->entindex() : 0, tf_hostage_rules::TraitName( m_trait ), takeover ? 1 : 0 );
	if( leader )
		RaiseControl( leader->m_tfTeam == tf_teams::Team::Rebel ? tf_hostage_control::Event::RebelFollow : tf_hostage_control::Event::SfFollow, leader->entindex());
}

void CNpcHostage::StopFollowing( const char *why )
{
	if( !m_bFollowing )
		return;
	CBaseEntity *l = m_hLeader;
	ALERT( at_console, "TFHOSTAGE unfollow ent=%d leader=%d why=%s\n", entindex(), l ? l->entindex() : 0, why );
	EndFollowStats( why );
	m_trailDuck = 0;
	m_bFollowing = m_bPaused = 0;
	m_hLeader = nullptr;
	m_lastFollow = tf_hostage_rules::FollowMove::Stand;
	EndTurn();
	MoveTo( tf_hostage_rules::FollowMove::Stand, GetAbsOrigin());
}

void CNpcHostage::Call( CBasePlayer *pl, bool fromCrosshair )
{
	using namespace tf_hostage_rules;
	if( !pl || pev->deadflag != DEAD_NO || ( pev->flags & FL_KILLME ) || m_bRescued || m_bDying )
		return;
	const float now = gpGlobals->time;
	const int idx = pl->entindex();
	const Vector eye = pl->EyePosition();
	const Vector centre = ( pev->absmin + pev->absmax ) * 0.5f;
	CallFacts f;
	f.callerSf = pl->m_tfTeam == tf_teams::Team::SpecialForce;
	CBaseEntity *curLeader = m_hLeader;
	f.callerIsLeader = m_bFollowing && curLeader && curLeader == pl;
	f.controlLedBySf = m_control.now == tf_hostage_control::Control::LedBySf;	// P15cq.3 (H76): a Rebel cannot take a hostage a Special Force member leads
	{
		// P15ct.7 (H97): while it follows its living Special Force rescuer, another member's call is Taken (no take-over)
		CBasePlayer *cl = curLeader && curLeader->IsPlayer() ? (CBasePlayer *)curLeader : nullptr;
		f.followsOtherSf = StrictRescuer() && cl && cl != pl && cl->IsAlive() && cl->m_tfTeam == tf_teams::Team::SpecialForce;
	}
	f.dist = ( centre - eye ).Length();
	f.lineOfSight = fromCrosshair;
	if( !fromCrosshair )
	{
		TraceResult tr;
		UTIL_TraceLine( eye, centre, ignore_monsters, ignore_glass, pl->edict(), &tr );
		f.lineOfSight = tr.flFraction >= 1.0f || tr.pHit == edict();
	}
	f.trait = m_trait;
	f.obeyChance = ObeyChance( m_trait, tf_hostage_server::FollowingDeaths());	// P15cm.4 (H33): minus 10 points per hostage that died while following, this map
	f.refusesCaller = Refuses( pl );	// P15cm.4 (H32): it rolled at the round start to refuse this player
	f.lockedForCaller = idx > 0 && idx < 33 && now < m_lockUntil[idx];
	Vector fightPos;
	f.gunfightNear = FightNearNow( fightPos );
	f.cowering = m_bCowering != 0;
	f.roll = RANDOM_FLOAT( 0.0f, 0.99999f );
#ifdef TF_DEV_TESTS
	if( tf_hostage_server::ForcedRoll() >= 0.0f )
		f.roll = tf_hostage_server::ForcedRoll();
#endif
	const CallResult res = DecideCall( f );
	strncpy( m_lastCall, CallResultName( res ), sizeof( m_lastCall ) - 1 );
	ALERT( at_console, "TFHOSTAGE call ent=%d caller=%d team=%s trait=%s dist=%.1fm los=%d via=%s roll=%.2f chance=%.0f locked=%d fight=%d cowering=%d following=%d refuses=%d deaths=%d result=%s\n", entindex(), idx,
		f.callerSf ? "sf" : "rebel", TraitName( m_trait ), f.dist / kInchesPerMeter, f.lineOfSight ? 1 : 0, fromCrosshair ? "crosshair" : "use", f.roll, f.obeyChance, f.lockedForCaller ? 1 : 0,
		f.gunfightNear ? 1 : 0, f.cowering ? 1 : 0, m_bFollowing ? 1 : 0, f.refusesCaller ? 1 : 0, tf_hostage_server::FollowingDeaths(), CallResultName( res ));
	switch( res )
	{
	case CallResult::Follow:
		StartFollowing( pl, m_bFollowing && curLeader && curLeader != pl );
		Gesture( tf_hostage_rules::Seq::Yes );	// P15cq.2: it nods
		Say( Voice::Obeyed, true );
		break;
	case CallResult::RebelLead:	// P15cq.3 (H76): within 2 m, every trait, no roll
		StartFollowing( pl, m_bFollowing && curLeader && curLeader != pl );
		Gesture( tf_hostage_rules::Seq::Yes );
		Say( Voice::Obeyed, true );
		break;
	case CallResult::StopFollow:
		StopFollowing( "called-off" );
		// H18, H59, H77: a Special Force leader's stop leaves it his; a Rebel's stop sends it home alone
		RaiseControl( f.callerSf ? tf_hostage_control::Event::StoppedBySf : tf_hostage_control::Event::StoppedByRebel, idx );
		Say( Voice::Refused, true );
		break;
	case CallResult::ScaredOnly:
		m_rebelScaredUntil = now + kRebelScare;	// H19: only the scared pose
		break;
	case CallResult::RollFailed:
		if( idx > 0 && idx < 33 )
			m_lockUntil[idx] = now + kCallLock;	// H16
		/* fall through */
	case CallResult::Yield:
	case CallResult::Refused:
	case CallResult::GunfightRefused:
		m_hYieldTo = pl;
		m_yieldUntil = now + kYieldTime;
		// the P15cm.2 yield: it turns to him and waves (H8); a refusal, a failed roll and a gunfight refusal shake its head instead (P15cq.2)
		if( res == CallResult::Yield )
			m_waveDone = false;
		else
		{
			m_waveDone = true;
			Gesture( tf_hostage_rules::Seq::No );
		}
		Say( Voice::Refused, true );
		break;
	case CallResult::Locked:
		Gesture( tf_hostage_rules::Seq::No );	// P15cq.2: a locked caller sees it shake its head
		break;
	case CallResult::Taken:
		Gesture( tf_hostage_rules::Seq::No );	// P15ct.7 (H97): it follows its rescuer: a head shake, no voice, no lock
		break;
	default:	// OutOfReach: nothing
		break;
	}
}

// H23, P15cq.3 (D3.9): the leader died, left the game or changed team: a Special Force leader's hostage is Lost (it stays where it is), a Rebel's goes home. A Special Force leader who only stopped it
// (second Use) is still its leader: his death or leaving counts the same
void CNpcHostage::ServiceLeader( float now )
{
	using tf_hostage_control::Control;
	using tf_hostage_control::Event;
	const Control c = m_control.now;
	if( c != Control::LedByRebel && c != Control::LedBySf )
		return;
	CBaseEntity *l = m_hCtlLeader;
	const char *why = nullptr;
	if( !l )
		why = "leader-left";
	else if( !l->IsAlive())
		why = "leader-dead";
	else if( l->IsPlayer() && ( (CBasePlayer *)l )->m_tfTeam != ( c == Control::LedBySf ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel ))
		why = "leader-team";
	if( !why )
		return;
	const Vector deathSpot = l ? l->pev->origin : GetAbsOrigin();	// P15cq.5 (D5.4): where the leader stood when he died (a leaver: where it stands)
	const bool wasStrict = c == Control::LedBySf && m_bFollowing && StrictRescuer();	// P15ct.7 (H104): only a hostage that followed him is handed over (one he had stopped stays and is Lost)
	const int oldLeader = m_control.leader;
	if( wasStrict )
	{
		// his followers are handed over in the order of his file, so they join the end of the new leader's file in their old order
		CNpcHostage *sib[32];
		const int n = tf_hostage_server::FollowersOf( oldLeader, sib, 32 );
		bool me = false;
		for( int i = 0; i < n; i++ )
		{
			sib[i]->TryHandover( now, why );
			me = me || sib[i] == this;
		}
		if( !me )
			TryHandover( now, why );
		if( m_bFollowing && m_control.leader != oldLeader )
			return;		// it follows somebody else now
	}
	StopFollowing( why );	// nothing to do when it was only stopped
	m_hCtlLeader = nullptr;
	RaiseControl( !strcmp( why, "leader-dead" ) ? Event::LeaderDied : Event::LeaderLeft );
	if( m_control.now == Control::Lost )
	{
		m_leaderDeathSpot = deathSpot;
		m_lostSpotSet = true;
		m_lostActive = false;	// ServiceLost starts the plan of its trait at the next move service
		if( wasStrict )
		{
			m_handoverUntil = now + tf_hostage_follow::kHandoverWindow;	// H104: a Special Force member who arrives within 2 s still gets it before its plan starts
			m_handoverFrom = oldLeader;
		}
	}
}

// H104: the nearest other living Special Force member within 10 m of the hostage with a line of sight from its eyes to his body takes it at once, with no roll and whatever its trait
bool CNpcHostage::TryHandover( float now, const char *why )
{
	using namespace tf_hostage_follow;
	if( pev->deadflag != DEAD_NO || ( pev->flags & FL_KILLME ) || m_bRescued || m_bDying )
		return false;
	const bool lateWindow = m_control.now == tf_hostage_control::Control::Lost && now < m_handoverUntil;
	const bool following = m_control.now == tf_hostage_control::Control::LedBySf && m_bFollowing;
	if( !following && !lateWindow )
		return false;
	const int oldLeader = lateWindow ? m_handoverFrom : m_control.leader;
	HandoverCand cand[33];
	CBasePlayer *who[33];
	int n = 0;
	const Vector eye = pev->origin + pev->view_ofs;
	for( int i = 1; i <= gpGlobals->maxClients && n < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->pev->flags & FL_KILLME )
			continue;
		HandoverCand &c = cand[n];
		who[n] = p;
		c.alive = p->IsAlive();
		c.specialForce = p->m_tfTeam == tf_teams::Team::SpecialForce;
		c.isOldLeader = i == oldLeader;
		c.refusedByHostage = Refuses( p );
		c.dist = ( Vector( p->pev->origin.x, p->pev->origin.y, p->pev->absmin.z ) - GetAbsOrigin()).Length();
		c.lineOfSight = false;
		if( c.alive && c.specialForce && !c.isOldLeader && c.dist <= kHandoverReach )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, ( p->pev->absmin + p->pev->absmax ) * 0.5f, ignore_monsters, ignore_glass, edict(), &tr );
			c.lineOfSight = tr.flFraction >= 1.0f || tr.pHit == p->edict();
		}
		n++;
	}
	const int pick = PickHandover( cand, n );
	if( pick < 0 )
		return false;
	CBasePlayer *to = who[pick];
	ALERT( at_console, "TFHOSTAGE handover ent=%d from=%d to=%d dist=%.1fm trait=%s why=%s late=%d\n", entindex(), oldLeader, to->entindex(), cand[pick].dist / kUnitsPerMeter, tf_hostage_rules::TraitName( m_trait ), why, lateWindow ? 1 : 0 );
	tf_hostage_server::NoteHandover();
	m_handoverUntil = 0.0f;
	StartFollowing( to, true );
	Gesture( tf_hostage_rules::Seq::Yes );
	Say( tf_hostage_rules::Voice::Obeyed, true );
	return true;
}

bool CNpcHostage::StrictRescuer( void ) const
{
	return tf_hostage_server::StrictFollowOn() && tf_hostage_follow::StrictRescue( m_bFollowing != 0, m_control.now == tf_hostage_control::Control::LedBySf );
}

int CNpcHostage::FileOrderNow( void )
{
	if( !m_bFollowing )
		return 0;
	CNpcHostage *sib[32];
	const int n = tf_hostage_server::FollowersOf( m_control.leader, sib, 32 );
	int rank = 0;
	for( int i = 0; i < n; i++ )
		if( sib[i] != this && sib[i]->m_followKey < m_followKey )
			rank++;
	return rank;
}

// H77: a Rebel-led hostage that has been taken out of its 3 m circle and is back in it is Held again (it stays there)
void CNpcHostage::ServiceHome( float now )
{
	using tf_hostage_control::Control;
	if( m_control.now != Control::LedByRebel || !m_bFollowing )
		return;
	Vector d = GetAbsOrigin() - m_holdSpot;
	const float dz = fabsf( d.z );
	d.z = 0.0f;
	const float flat = d.Length();
	if( flat > tf_hostage_control::kHomeRadius )
		m_homeArmed = true;
	else if( m_homeArmed && dz <= 72.0f )
	{
		StopFollowing( "home" );
		m_hCtlLeader = nullptr;
		m_homeArmed = false;
		RaiseControl( tf_hostage_control::Event::ArrivedHome );
	}
}

// D3.6: a going-home hostage walks to its hold spot on the hostage routes and is Held on arrival; with no route it waits and plans again every second (MoveTo)
void CNpcHostage::ServiceGoHome( float now )
{
	using tf_hostage_rules::FollowMove;
	Vector d = GetAbsOrigin() - m_holdSpot;
	const float dz = fabsf( d.z );
	d.z = 0.0f;
	if( d.Length() <= tf_hostage_control::kHomeRadius && dz <= 72.0f )
	{
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		RaiseControl( tf_hostage_control::Event::ArrivedHome );
		return;
	}
	if( now >= m_nextHomeLog )
	{
		m_nextHomeLog = now + 5.0f;
		ALERT( at_aiconsole, "TFHOSTAGE home-track ent=%d at=(%.0f %.0f %.0f) spot=(%.0f %.0f %.0f) dist=%.1fm move=%s moving=%d wait=%d nav=%d complete=%d\n", entindex(), pev->origin.x, pev->origin.y, pev->origin.z, m_holdSpot.x, m_holdSpot.y, m_holdSpot.z,
			( GetAbsOrigin() - m_holdSpot ).Length() / 39.37f, tf_hostage_rules::FollowMoveName( m_curMove ), MovingNow() ? 1 : 0, now < m_blockWaitUntil ? 1 : 0, m_navFollower.Active() ? 1 : 0, MovementIsComplete() ? 1 : 0 );
	}
	if( now < m_blockWaitUntil )
	{
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		return;
	}
	MoveTo( FollowMove::Walk, m_holdSpot );
}

// ---- P15cq.5: Lost (the Special Force leader died or left): H70 to H72, H76 ----

// the plan of its trait starts: a coward picks its first random run; a brave or neutral searches cover within 15 m of where the leader died, out of sight of that spot
void CNpcHostage::BeginLost( void )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::TraitName;
	m_lostActive = true;
	m_lostPlan = LostPlanFor( m_trait );
	m_lostRuns = 0;
	m_lostGoalSet = false;
	m_lostCoverFound = false;
	m_lostPickStart = m_lostRunStart = m_coverStart = gpGlobals->time;
	m_bHasCover = 0;
	m_coverPhase = 0;
	m_candCount = m_candCursor = m_candEvaluated = 0;
	if( !m_lostSpotSet )
		m_leaderDeathSpot = GetAbsOrigin();
	m_lostSpotSet = false;
	m_calmedAt = gpGlobals->time;
	MoveTo( tf_hostage_rules::FollowMove::Stand, GetAbsOrigin());
	if( m_lostPlan == LostPlan::CoverNearDeath )
	{
		BuildCoverCandidates( m_leaderDeathSpot - Vector( 0, 0, 36 ), m_leaderDeathSpot, kLostCoverRadius );
		m_coverPhase = m_candCount > 0 ? 1 : 3;	// no candidate: it crouches where it stands
		if( m_candCount == 0 )
			ALERT( at_console, "TFHOSTAGE lost ent=%d trait=%s cover=none (no hidden waypoint within 15 m of the death spot (%.0f %.0f %.0f))\n", entindex(), TraitName( m_trait ), m_leaderDeathSpot.x, m_leaderDeathSpot.y, m_leaderDeathSpot.z );
	}
	ALERT( at_console, "TFHOSTAGE lost ent=%d trait=%s plan=%s death=(%.0f %.0f %.0f) candidates=%d\n", entindex(), TraitName( m_trait ), LostPlanName( m_lostPlan ), m_leaderDeathSpot.x, m_leaderDeathSpot.y, m_leaderDeathSpot.z, m_candCount );
}

// P15cq.5: 1 = a hostage route leads from the waypoint back to its hold spot, 0 = none, -1 = the search budget of this frame is used (ask again at the next think)
int CNpcHostage::CanReturnFrom( int node, float now )
{
	const int home = tf_nav_world::NearestReachableNode( m_holdSpot + Vector( 0, 0, pev->mins.z ), m_ability, edict());
	if( home < 0 || home == node )
		return 1;
	tf_nav::Path *back = new tf_nav::Path();
	const tf_nav::SearchResult r = tf_nav_world::FindPath( node, home, m_ability, &m_navBlacklist, now, *back, PathLinkCost(), tf_nav_danger::kNoDanger );
	const bool found = r == tf_nav::SearchResult::Found && back->count > 0;
	delete back;
	return r == tf_nav::SearchResult::Busy ? -1 : ( found ? 1 : 0 );
}

// a coward: a random reachable node 8 to 20 m of path from where it stands; at most kCowardTriesPerThink candidates per think. True = the goal is set
bool CNpcHostage::PickRunGoal( float now )
{
	using namespace tf_hostage_lost;
	if( !tf_nav_world::Loaded())
		return false;
	const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict());
	if( from < 0 )
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const Vector feet = FeetPos();
	std::vector<int> pool;
	for( int i = 0; i < g.Count(); i++ )
	{
		if( i == from || !g.NodeAllowed( i, m_ability ) || ( g.At( i ).flags & tf_nav::kNodeNoHostage ))
			continue;
		if(( tf_nav_world::ToVector( g.At( i ).floor ) - feet ).Length() <= kCowardRunMax )	// the path is never shorter than the straight line
			pool.push_back( i );
	}
	for( int tries = 0; tries < kCowardTriesPerThink && !pool.empty(); tries++ )
	{
		const int at = RANDOM_LONG( 0, (int)pool.size() - 1 );
		const int node = pool[at];
		tf_nav::Path *path = new tf_nav::Path();
		const tf_nav::SearchResult r = tf_nav_world::FindPath( from, node, m_ability, &m_navBlacklist, now, *path, PathLinkCost(), tf_nav_danger::kNoDanger );
		const bool busy = r == tf_nav::SearchResult::Busy;
		bool ok = r == tf_nav::SearchResult::Found && path->count > 0 && RunLengthOk( path->cost );
		delete path;
		if( busy )
			return false;	// the search budget of this frame is used: the next think goes on
		if( ok )
		{
			const int back = CanReturnFrom( node, now );	// a goal it could not come home from (a one-way drop) is no goal
			if( back < 0 )
				return false;
			ok = back > 0;
		}
		pool[at] = pool.back();	// this node is judged
		pool.pop_back();
		if( ok )
		{
			m_lostGoal = tf_nav_world::ToVector( g.At( node ).floor );
			m_lostGoalSet = true;
			m_lostRunStart = now;
			ALERT( at_console, "TFHOSTAGE lost ent=%d trait=coward run=%d goal=(%.0f %.0f %.0f)\n", entindex(), m_lostRuns + 1, m_lostGoal.x, m_lostGoal.y, m_lostGoal.z );
			return true;
		}
	}
	return false;
}

void CNpcHostage::ServiceLost( float now )
{
	using namespace tf_hostage_lost;
	using tf_hostage_rules::FollowMove;
	using tf_hostage_rules::TraitName;
	using tf_hostage_rules::kInchesPerMeter;
	if( !m_lostActive )
		BeginLost();
	if( m_lostPlan == LostPlan::RandomRuns )
	{
		if( !m_lostGoalSet )
		{
			if( m_lostRuns >= kCowardRuns || now - m_lostPickStart > kPickBudget || !tf_nav_world::Loaded())
			{
				// three runs are done (or no goal in 3 s): it cowers where it stands
				m_bCowering = 1;
				m_coverPhase = 3;
				m_bHasCover = 0;
				MoveTo( FollowMove::Stand, GetAbsOrigin());
				ALERT( at_console, "TFHOSTAGE lost ent=%d trait=coward cower runs=%d at=(%.0f %.0f %.0f)\n", entindex(), m_lostRuns, pev->origin.x, pev->origin.y, pev->origin.z );
				return;
			}
			if( !PickRunGoal( now ))
			{
				MoveTo( FollowMove::Stand, GetAbsOrigin());
				return;
			}
		}
		Vector d = m_lostGoal - GetAbsOrigin();
		d.z = 0.0f;
		const bool arrived = d.Length() < kCoverArrive || ( m_curMove != FollowMove::Stand && now - m_moveSince > 1.5f && MovementIsComplete() && d.Length() < 120.0f ) || now - m_lostRunStart > kCoverGiveUp;
		if( arrived )
		{
			m_lostRuns++;
			m_lostGoalSet = false;
			m_lostPickStart = now;
			MoveTo( FollowMove::Stand, GetAbsOrigin());
		}
		else
			MoveTo( FollowMove::Run, m_lostGoal );
		return;
	}
	// brave and neutral: cover near the death spot
	if( m_coverPhase == 1 )
	{
		StepCoverPick( now );
		if( m_coverPhase != 1 )
		{
			m_lostCoverFound = m_bHasCover != 0;
			if( m_lostCoverFound )
				ALERT( at_console, "TFHOSTAGE lost ent=%d trait=%s cover=(%.0f %.0f %.0f) from-death=%.1fm\n", entindex(), TraitName( m_trait ), m_coverGoal.x, m_coverGoal.y, m_coverGoal.z, ( m_coverGoal - m_leaderDeathSpot ).Length() / kInchesPerMeter );
			else
				ALERT( at_console, "TFHOSTAGE lost ent=%d trait=%s cover=none: it crouches where it stands\n", entindex(), TraitName( m_trait ));
		}
		return;
	}
	if( m_coverPhase == 2 )
	{
		Vector d = m_coverGoal - GetAbsOrigin();
		d.z = 0.0f;
		const bool arrived = d.Length() < kCoverArrive || ( m_curMove != FollowMove::Stand && now - m_moveSince > 1.5f && MovementIsComplete() && d.Length() < 120.0f ) || now - m_coverStart > kCoverGiveUp;
		if( arrived )
		{
			m_coverPhase = 3;
			MoveTo( FollowMove::Stand, GetAbsOrigin());
			ALERT( at_console, "TFHOSTAGE lost ent=%d trait=%s holds at=(%.0f %.0f %.0f)\n", entindex(), TraitName( m_trait ), pev->origin.x, pev->origin.y, pev->origin.z );
		}
		else
			MoveTo( FollowMove::Walk, m_coverGoal );	// a sneak: the walk speed
		return;
	}
	MoveTo( FollowMove::Stand, GetAbsOrigin());	// phase 3: it holds
}

// P15cq.5 (D5.5): a Rebel sees, nears or aims at it: the hiding and the plan end and it walks home afraid
void CNpcHostage::SendHome( const char *why )
{
	ALERT( at_console, "TFHOSTAGE lost ent=%d trait=%s home why=%s\n", entindex(), tf_hostage_rules::TraitName( m_trait ), why );
	m_lostActive = false;
	m_bCowering = 0;
	m_coverPhase = 0;
	m_bHasCover = 0;
	m_calmedAt = gpGlobals->time;
	MoveTo( tf_hostage_rules::FollowMove::Stand, GetAbsOrigin());
	RaiseControl( tf_hostage_control::Event::SentHome );
}

// ---- P15cq.6: a hostage that follows nobody runs to a rescue zone it sees (H73) and takes cover or scatters in a gunfight near the run (H74) ----

namespace
{
constexpr float kZoneCheckGap = 1.0f, kZoneNoRouteEnd = 3.0f, kZoneStuckEnd = 25.0f, kScatterWait = 1.0f, kHoldGiveUp = 45.0f;
constexpr int kScatterWant = 4;

// the nearest living Rebel within 25 m of the fight mark stands for the shooter (the shooter is not stored); none: the mark itself
Vector ShooterNear( const Vector &mark, bool &isRebel )
{
	Vector best = mark;
	float bestD = 25.0f * tf_hostage_rules::kInchesPerMeter;
	isRebel = false;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::Rebel )
			continue;
		const float d = ( pl->pev->origin - mark ).Length();
		if( d <= bestD )
		{
			bestD = d;
			best = pl->pev->origin;
			isRebel = true;
		}
	}
	return best;
}

// the candidate a scared coward runs to: toward = the one whose direction (from its feet) is closest to the shooter's; else a random one
int ChooseScatter( const Vector &feet, const Vector *cands, int n, const Vector &shooter, bool toward, int rnd )
{
	if( n <= 0 )
		return -1;
	if( !toward )
		return rnd % n;
	Vector s = shooter - feet;
	s.z = 0.0f;
	if( s.Length() < 1.0f )
		return rnd % n;
	s = s.Normalize();
	int best = 0;
	float bestDot = -2.0f;
	for( int i = 0; i < n; i++ )
	{
		Vector d = cands[i] - feet;
		d.z = 0.0f;
		const float len = d.Length();
		const float dot = len < 1.0f ? -1.0f : DotProduct( d * ( 1.0f / len ), s );
		if( dot > bestDot )
		{
			bestDot = dot;
			best = i;
		}
	}
	return best;
}
}

// P15ct.8 (H105): the shortest hostage route from `feet` to the goal node of a zone whose box is within maxStraight (a straight line); out.len is the length of the route as points (u), out.pts the points
bool CNpcHostage::PlanZoneRoute( const Vector &feet, float now, float maxStraight, ZonePlan &out )
{
	out.zone = out.node = -1;
	out.n = 0;
	out.ok = out.anyNear = out.busy = false;
	out.inside = true;
	out.len = -1.0f;
	const int from = tf_nav_world::NearestReachableNode( feet, m_ability, edict());
	if( from < 0 || !tf_nav_world::Loaded())
		return false;
	tf_hostage_rules::Zone zones[16];
	const int nz = tf_hostage_server::Zones( zones, 16 );
	tf_nav::Path *best = new tf_nav::Path(), *tmp = new tf_nav::Path();
	float bestCost = 1e30f;
	for( int z = 0; z < nz && !out.busy; z++ )
	{
		const float pt[3] = { feet.x, feet.y, feet.z };
		float sum = 0.0f;
		for( int a = 0; a < 3; a++ )
		{
			const float d = pt[a] < zones[z].mins[a] ? zones[z].mins[a] - pt[a] : ( pt[a] > zones[z].maxs[a] ? pt[a] - zones[z].maxs[a] : 0.0f );
			sum += d * d;
		}
		if( sqrtf( sum ) > maxStraight )
			continue;	// the route is never shorter than the straight line
		out.anyNear = true;
		int node = -1;
		bool inside = true;
		if( !tf_hostage_server::ZoneGoalNode( z, from, now, node, inside, m_zrBad, m_zrBadN ))
			continue;
		const tf_nav::SearchResult r = tf_nav_world::FindPath( from, node, m_ability, &m_navBlacklist, now, *tmp, PathLinkCost(), tf_nav_danger::kNoDanger );
		if( r == tf_nav::SearchResult::Busy )
		{
			out.busy = true;
			break;
		}
		if( r == tf_nav::SearchResult::Found && tmp->count > 0 && tmp->cost < bestCost )
		{
			bestCost = tmp->cost;
			out.node = node;
			out.zone = z;
			out.inside = inside;
			tf_nav::Path *sw = best;
			best = tmp;
			tmp = sw;
		}
	}
	if( !out.busy && out.node >= 0 )
	{
		BuildRoute( *best, feet, out );
		out.goal = tf_nav_world::ToVector( tf_nav_world::Graph().At( out.node ).floor );
		tf_hostage_server::ZonePoint( out.zone, out.point );
		out.ok = true;
	}
	delete best;
	delete tmp;
	return out.ok;
}

// P15ct.8 (H105 to H109): eligible = Held or Lost (a cowering one too), following nobody, not blinded. Every 1 s the cheap facts are looked at (the round is 10 s Live, no Special Force member seen within 20 m, a quiet window with no
// fight within 15 m, no Rebel seen or within 8 m); only then a route search (at most one per hostage every 2 s, two per frame in all): the shortest hostage route to a zone goal within its reach, then the route and the zone must be free of Rebels
bool CNpcHostage::TryStartZoneRun( float now )
{
	using namespace tf_hostage_lost;
	using tf_hostage_control::Control;
	const Control c = m_control.now;
	if( !tf_hostage_server::ZoneRunOn() || ( c != Control::Held && c != Control::Lost ) || m_bFollowing || Blinded() || now < m_zrNextCheck || tf_hostage_server::ZoneCount() <= 0 || !tf_nav_world::Loaded())
		return false;
	if( m_bCowering && m_coverPhase != 3 )
		return false;	// still on its way to its hiding place
	m_zrNextCheck = now + kZoneCheckGap;
	const Vector centre = ( pev->absmin + pev->absmax ) * 0.5f;
	const Vector feet = FeetPos();
	const float live = tf_hostage_server::LiveFor();
	const bool sfNear = now - m_lastSfNear < 0.5f;
	SafetyIn s;
	s.sinceFight = tf_hostage_server::SinceFight( centre, kQuietRadius );
	s.sinceRebelSeen = now - m_lastRebelSeen;
	Vector rebelPos;
	s.nearestRebel = NearestRebelDist( rebelPos );
	s.routeWatched = s.zoneHeld = false;
	if( live < kRoundStartHold )
	{
		ZoneHold( "round-start", -1.0f, now );
		return false;
	}
	if( sfNear )
	{
		ZoneHold( "sf-near", -1.0f, now );
		return false;
	}
	if( const char *why = UnsafeWhy( m_trait, s ))
	{
		ZoneHold( why, -1.0f, now );
		return false;
	}
	const float reach = RunReach( m_trait );
	if( m_zrPlan.ok && ( now >= m_zrNextSearch || ( feet - m_zrPlanFeet ).Length() > 80.0f ))
		m_zrPlan.ok = false;		// the route is kept for 2 s while it stays where it is
	if( !m_zrPlan.ok )
	{
		if( now < m_zrNextSearch )
			return false;
		if( !tf_hostage_server::TakeRunSearch())
		{
			m_zrNextCheck = now;	// the two searches of this frame are used: the next think
			return false;
		}
		m_zrNextSearch = now + 2.0f;
		m_zrPlanFeet = feet;
		PlanZoneRoute( feet, now, reach, m_zrPlan );
		if( m_zrPlan.busy )
		{
			m_zrNextSearch = now;	// the search budget of this frame is used: ask again at the next think
			m_zrNextCheck = now;
			return false;
		}
		if( !m_zrPlan.anyNear )
		{
			ZoneHold( "far", -1.0f, now );
			return false;
		}
		if( !m_zrPlan.ok )
		{
			ZoneHold( "no-route", -1.0f, now );
			return false;
		}
		if( m_zrPlan.len > reach )
		{
			ZoneHold( "far", m_zrPlan.len, now );
			m_zrPlan.ok = false;
			return false;
		}
	}
	const float len = m_zrPlan.len;
	s.sinceFight = fminf( s.sinceFight, tf_hostage_server::SinceFight( m_zrPlan.goal, kQuietRadius ));
	s.routeWatched = RebelsWatch( m_zrPlan.pts, m_zrPlan.n, kRouteRebelRadius, 8 );
	s.zoneHeld = !s.routeWatched && RebelsWatch( &m_zrPlan.goal, 1, kZoneRebelRadius, 4 );
	if( const char *why = UnsafeWhy( m_trait, s ))
	{
		ZoneHold( why, len, now );
		return false;
	}
	const RunIn in = { m_trait, c, false, Blinded(), sfNear, live, len, true };
	if( !MayRun( in ))
	{
		ZoneHold( "far", len, now );
		return false;
	}
	RaiseControl( tf_hostage_control::Event::ZoneRunStart );
	if( m_control.now != Control::EscapingAlone )
		return false;
	m_zrPhase = ZrPhase::Run;
	m_zrZone = m_zrPlan.zone;
	m_zrPoint = m_zrPlan.point;
	m_zrGoal = m_zrPlan.goal;
	m_zrInside = m_zrPlan.inside;
	m_zrNoRoute = -1.0f;
	m_zrStart = m_zrBestAt = now;
	m_zrBestDist = 1e9f;
	m_zrWatchAt = -1000.0f;
	m_zrWatched = false;
	m_zrRouteAt = 0;
	m_zrWalkAt = 0.0f;
	m_zrWalkIn = false;
	m_lostActive = false;	// a Lost plan starts again when the run ends
	m_bCowering = 0;	// P15ct.8: a coward in hiding comes out
	m_coverPhase = 0;
	m_bHasCover = 0;
	m_calmedAt = now;
	tf_hostage_server::NoteRun( tf_hostage_server::RunEvent::Started );
	int seenZone = -1;
	Vector seenPoint;
	float seenDist = 0.0f;
	const bool sees = tf_hostage_server::ZoneSeenFrom( pev->origin + pev->view_ofs, 1e9f, seenZone, seenPoint, seenDist );
	const float safeFor = fminf( 999.0f, fminf( s.sinceFight, s.sinceRebelSeen ));
	ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d len=%.0f start (from %s) goal=(%.0f %.0f %.0f) inside=%d safe-for=%.1f sees-zone=%d\n", entindex(), tf_hostage_rules::TraitName( m_trait ), m_zrZone, len / tf_hostage_rules::kInchesPerMeter,
		tf_hostage_control::ControlName( m_control.beforeRun ), m_zrGoal.x, m_zrGoal.y, m_zrGoal.z, m_zrInside ? 1 : 0, safeFor, sees ? 1 : 0 );
	return true;
}

void CNpcHostage::ZoneHold( const char *why, float len, float now )
{
	m_zrHoldWhy = why;
	if( now - m_zrHoldLog < 10.0f )
		return;
	m_zrHoldLog = now;
	const bool watch = !strcmp( why, "route" ) || !strcmp( why, "zone" );
	ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s hold why=%s len=%.0f", entindex(), tf_hostage_rules::TraitName( m_trait ), why, len < 0.0f ? -1.0f : len / tf_hostage_rules::kInchesPerMeter );
	if( watch )
		ALERT( at_console, " by=%d at=%.0fm", m_zrWatcher, m_zrWatcherDist / tf_hostage_rules::kInchesPerMeter );
	ALERT( at_console, "\n" );
}

// the nearest living Rebel (ghosts too), origin to origin; 1e9 with none
float CNpcHostage::NearestRebelDist( Vector &pos ) const
{
	float best = 1e9f;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ) || pl->m_tfTeam != tf_teams::Team::Rebel )
			continue;
#ifdef TF_DEV_TESTS
		if( s_devIgnoreHost && !( pl->pev->flags & FL_FAKECLIENT ))
			continue;
#endif
		const float d = ( pl->pev->origin - pev->origin ).Length();
		if( d < best )
		{
			best = d;
			pos = pl->pev->origin;
		}
	}
	return best;
}

// a living Rebel (ghosts too) within radius of one of the points with a line of sight from his eye to it (the point + 36 u). At most 4 traces per Rebel and maxTraces in all; more to make: true (the safe side)
bool CNpcHostage::RebelsWatch( const Vector *pts, int n, float radius, int maxTraces ) const
{
	int traces = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ) || pl->m_tfTeam != tf_teams::Team::Rebel )
			continue;
#ifdef TF_DEV_TESTS
		if( s_devIgnoreHost && !( pl->pev->flags & FL_FAKECLIENT ))
			continue;
#endif
		int idx[kRouteSamples];
		int nn = 0;
		for( int k = 0; k < n && nn < kRouteSamples; k++ )
			if(( pl->pev->origin - pts[k] ).Length() <= radius )
				idx[nn++] = k;
		if( !nn )
			continue;
		const int stride = ( nn + 3 ) / 4;
		const Vector eye = pl->pev->origin + pl->pev->view_ofs;
		for( int k = 0; k < nn; k += stride )
		{
			if( ++traces > maxTraces )
				return true;
			TraceResult tr;
			UTIL_TraceLine( eye, pts[idx[k]] + Vector( 0, 0, 36 ), ignore_monsters, ignore_glass, nullptr, &tr );
			if( tr.flFraction >= 1.0f )
			{
				m_zrWatcher = i;
				m_zrWatcherDist = ( pl->pev->origin - pts[idx[k]] ).Length();
				return true;
			}
		}
	}
	return false;
}

// the hostage route as floor points every 2 m from its feet to the goal (at most kRouteSamples); out.len = the length of the polyline
void CNpcHostage::BuildRoute( const tf_nav::Path &p, const Vector &feet, ZonePlan &out )
{
	const tf_nav::Graph &g = tf_nav_world::Graph();
	out.n = 0;
	out.len = 0.0f;
	Vector prev = feet;
	out.pts[out.n++] = prev;
	float carry = 0.0f;
	for( int i = 0; i < p.count; i++ )
	{
		const Vector to = tf_nav_world::ToVector( g.At( p.nodes[i] ).floor );
		const Vector d = to - prev;
		const float seg = d.Length();
		if( seg < 1.0f )
			continue;
		float at = tf_hostage_lost::kRouteSampleStep - carry;
		while( at <= seg && out.n < kRouteSamples - 1 )
		{
			out.pts[out.n++] = prev + d * ( at / seg );
			at += tf_hostage_lost::kRouteSampleStep;
		}
		carry = seg - ( at - tf_hostage_lost::kRouteSampleStep );
		out.len += seg;
		prev = to;
	}
	if( out.n < kRouteSamples )
		out.pts[out.n++] = prev;
}

// H107 (c), (d) for the rest of the route and the zone goal; cached for 0.5 s
bool CNpcHostage::RouteHeld( float now )
{
	if( now - m_zrWatchAt < 0.5f )
		return m_zrWatched;
	m_zrWatchAt = now;
	const Vector feet = FeetPos();
	while( m_zrRouteAt + 1 < m_zrPlan.n && ( m_zrPlan.pts[m_zrRouteAt + 1] - feet ).Length() <= ( m_zrPlan.pts[m_zrRouteAt] - feet ).Length())
		m_zrRouteAt++;
	bool held = m_zrPlan.n > m_zrRouteAt && RebelsWatch( m_zrPlan.pts + m_zrRouteAt, m_zrPlan.n - m_zrRouteAt, tf_hostage_lost::kRouteRebelRadius, 8 );
	if( !held )
	{
		const Vector goal = m_zrGoal;
		held = RebelsWatch( &goal, 1, tf_hostage_lost::kZoneRebelRadius, 4 );
	}
	m_zrWatched = held;
	return held;
}

// P15ct.8: a straight walk of one think toward a point (the walk the strict follow uses on its direct stretches), at the walk speed; the route is dropped. The approach nodes of ApproachNodeOk have a clear straight walk to the zone's middle
void CNpcHostage::DriveDirect( float now, const Vector &tgt )
{
	using tf_hostage_rules::FollowMove;
	MoveTo( FollowMove::Stand, GetAbsOrigin());
	Vector d = tgt - GetAbsOrigin();
	d.z = 0.0f;
	const float dist = d.Length();
	if( dist < 6.0f )
		return;
#ifdef TF_DEV_TESTS
	if( tf_hostage_server::tf_dev_hostage_walkblock.value != 0.0f )
		return;		// a test of the fallback: this walk never gets anywhere
#endif
	tf_npc_move::Agent a = MoveAgent();
	const float speed = WantedSpeed( false );
	a.stanceSpeed = speed;
	const float dt = ( m_zrDriveAt > 0.0f && now - m_zrDriveAt < 0.5f ) ? now - m_zrDriveAt : 0.1f;
	m_zrDriveAt = now;
	const float stepLen = fminf( speed * dt, dist );
	const Vector before = GetAbsOrigin();
	const bool moved = tf_npc_move::WalkToward( a, tgt, stepLen / speed );
	m_trailRun = 0;
	if(( GetAbsOrigin() - before ).Length2D() > 0.5f )
		m_trailMovedAt = now;	// the walk gait
	if( now - m_zrDriveLog >= 1.0f )
	{
		m_zrDriveLog = now;
		ALERT( at_aiconsole, "TFHOSTAGE zone-run ent=%d walk-in dist=%.1fm moved=%d step=%.1f at=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f) air=%d ground=%d\n", entindex(), dist / tf_hostage_rules::kInchesPerMeter, moved ? 1 : 0, ( GetAbsOrigin() - before ).Length2D(),
			pev->origin.x, pev->origin.y, pev->origin.z, tgt.x, tgt.y, tgt.z, m_bAir ? 1 : 0, FBitSet( pev->flags, FL_ONGROUND ) ? 1 : 0 );
	}
}

void CNpcHostage::EndZoneRun( const char *why, float retryIn )
{
	ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d end why=%s\n", entindex(), tf_hostage_rules::TraitName( m_trait ), m_zrZone, why );
	m_zrPhase = ZrPhase::Off;
	tf_hostage_server::NoteRun( tf_hostage_server::RunEvent::EndedUnsafe );	// a run that does not end in the rescue
	m_zrPlan.ok = false;
	m_zrNextCheck = gpGlobals->time + retryIn;
	m_coverPhase = 0;
	m_bHasCover = 0;
	m_lostActive = false;
	m_lostSpotSet = false;
	MoveTo( tf_hostage_rules::FollowMove::Stand, GetAbsOrigin());
	RaiseControl( tf_hostage_control::Event::ZoneRunEnd );
}

// a coward: reachable nodes with a path of 5 to 10 m from where it stands; at most kCowardTriesPerThink candidates per think. True = it has enough to pick from
bool CNpcHostage::GatherScatter( float now )
{
	using namespace tf_hostage_lost;
	if( !tf_nav_world::Loaded())
		return false;
	const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict());
	if( from < 0 )
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const Vector feet = FeetPos();
	std::vector<int> pool;
	for( int i = 0; i < g.Count(); i++ )
	{
		if( i == from || !g.NodeAllowed( i, m_ability ) || ( g.At( i ).flags & tf_nav::kNodeNoHostage ))
			continue;
		bool taken = false;
		for( int k = 0; k < m_zrCandN; k++ )
			taken = taken || m_zrCand[k] == i;
		if( !taken && ( tf_nav_world::ToVector( g.At( i ).floor ) - feet ).Length() <= kScatterMax )
			pool.push_back( i );
	}
	for( int tries = 0; tries < kCowardTriesPerThink && !pool.empty() && m_zrCandN < 6; tries++ )
	{
		const int at = RANDOM_LONG( 0, (int)pool.size() - 1 );
		const int node = pool[at];
		tf_nav::Path *path = new tf_nav::Path();
		const tf_nav::SearchResult r = tf_nav_world::FindPath( from, node, m_ability, &m_navBlacklist, now, *path, PathLinkCost(), tf_nav_danger::kNoDanger );
		const bool ok = r == tf_nav::SearchResult::Found && path->count > 0 && path->cost >= kScatterMin && path->cost <= kScatterMax;
		delete path;
		if( r == tf_nav::SearchResult::Busy )
			break;
		pool[at] = pool.back();
		pool.pop_back();
		if( ok )
			m_zrCand[m_zrCandN++] = node;
	}
	return m_zrCandN >= kScatterWant;
}

#ifdef TF_DEV_TESTS
void CNpcHostage::DevScatterStats( int picks, int &leaned, int &nearest, int &cands )
{
	leaned = nearest = 0;
	cands = m_zrLastN;
	bool rebel = false;
	const Vector shooter = ShooterNear( m_zrFight, rebel );
	const int best = ChooseScatter( FeetPos(), m_zrLast, m_zrLastN, shooter, true, 0 );
	for( int i = 0; i < picks; i++ )
	{
		const bool toward = tf_hostage_lost::CowardPicksTowardShooter( RANDOM_FLOAT( 0.0f, 1.0f ));
		const int idx = ChooseScatter( FeetPos(), m_zrLast, m_zrLastN, shooter, toward, RANDOM_LONG( 0, 1000 ));
		if( toward )
			leaned++;
		if( toward && idx == best )
			nearest++;
	}
}
#endif

// the zone run, every think while the hostage follows nobody. True = this think's movement is the zone run's
#ifdef TF_DEV_TESTS
namespace
{
struct ZrTimer
{
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	~ZrTimer() { tf_hostage_server::NoteRunCost( std::chrono::duration<float, std::micro>( std::chrono::steady_clock::now() - t0 ).count()); }
};
}
#endif

bool CNpcHostage::ServiceZoneRun( float now )
{
#ifdef TF_DEV_TESTS
	ZrTimer zrTimer;	// P15ct.8 (AC9): the cost of the zone-run code per call
#endif
	using namespace tf_hostage_lost;
	using tf_hostage_control::Control;
	using tf_hostage_rules::FollowMove;
	using tf_hostage_rules::TraitName;
	if( m_zrPhase != ZrPhase::Off && m_control.now != Control::EscapingAlone )
	{
		// D6.4: a call, a Rebel's Use or a Rebel that sends it home ended the run (the control state already moved on)
		ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d end why=control-%s\n", entindex(), TraitName( m_trait ), m_zrZone, tf_hostage_control::ControlName( m_control.now ));
		m_zrPhase = ZrPhase::Off;
		tf_hostage_server::NoteRun( tf_hostage_server::RunEvent::EndedUnsafe );
	}
	if( m_zrPhase == ZrPhase::Off && !TryStartZoneRun( now ))
		return false;
	const Vector centre = ( pev->absmin + pev->absmax ) * 0.5f;
	// P15ct.8 (H108): on the way a fight within 15 m of it or of the zone (3 s), a Rebel it sees within 15 m, or a Rebel watching the rest of the route or the zone sends it to cover (brave, neutral) or scattering (coward);
	// in cover it runs on when it is safe again (the trait's quiet window, no Rebel seen or within 8 m, the route and the zone free)
	const bool running = m_zrPhase == ZrPhase::Run;
	const float win = running ? tf_hostage_rules::kGunfightWindow : QuietWindow( m_trait );
	const Vector zonePt = tf_hostage_server::RescuePoint( m_zrPoint );
	Vector markSelf, markZone;
	const bool nearSelf = tf_hostage_server::FightNear( centre, markSelf, win, kQuietRadius ) >= 0;
	const bool nearZone = tf_hostage_server::FightNear( zonePt, markZone, win, kQuietRadius ) >= 0;
	bool fightGoesOn = nearSelf;
	if( !fightGoesOn && !running )
	{
		Vector kept;
		fightGoesOn = tf_hostage_server::FightNear( m_zrFight, kept, win, kQuietRadius ) >= 0;
	}
	const bool rebelSeenNear = now - m_lastRebelSeenNear < 0.6f;
	const bool held = RouteHeld( now );
	ZoneRunReaction react;
	if( running )
		react = RunReaction( m_trait, nearSelf, nearZone, rebelSeenNear, held );
	else
	{
		Vector rp;
		SafetyIn s;
		s.sinceFight = fminf( tf_hostage_server::SinceFight( centre, kQuietRadius ), fminf( tf_hostage_server::SinceFight( zonePt, kQuietRadius ), tf_hostage_server::SinceFight( m_zrFight, kQuietRadius )));
		s.sinceRebelSeen = now - m_lastRebelSeen;
		s.nearestRebel = NearestRebelDist( rp );
		s.routeWatched = held;
		s.zoneHeld = false;
		react = Safe( m_trait, s ) ? ZoneRunReaction::Continue : ( m_trait == tf_hostage_rules::Trait::Coward ? ZoneRunReaction::CowardScatter : ZoneRunReaction::TakeCover );
	}
	Vector mark = nearSelf ? markSelf : markZone;
	const char *nearWhat = nearSelf ? "self" : ( nearZone ? "zone" : ( rebelSeenNear ? "rebel" : "route" ));
	if( running && !nearSelf && !nearZone && react != ZoneRunReaction::Continue )
	{
		Vector rp = zonePt;
		NearestRebelDist( rp );
		mark = rp;	// the Rebel it saw (or the one nearest to it) stands for the threat
	}
	if( react == ZoneRunReaction::Continue )
	{
		if( m_zrPhase != ZrPhase::Run )
		{
			ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d resume (safe: quiet for %.1f s, no Rebel seen for %.1f s)\n", entindex(), TraitName( m_trait ), m_zrZone, fminf( 99.0f, tf_hostage_server::SinceFight( centre, kQuietRadius )), fminf( 99.0f, now - m_lastRebelSeen ));
			m_zrPhase = ZrPhase::Run;
			m_coverPhase = 0;
			m_bHasCover = 0;
			m_zrNoRoute = -1.0f;
			m_zrBestDist = 1e9f;
			m_zrBestAt = now;
		}
	}
	else if( m_zrPhase == ZrPhase::Run )
	{
		m_zrFight = m_fightPos = m_fleeFrom = mark;
		m_zrHoldStart = now;
		m_zrWalkIn = false;
		tf_hostage_server::NoteRun( tf_hostage_server::RunEvent::Hid );
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		if( react == ZoneRunReaction::TakeCover )
		{
			m_coverStart = now;
			m_candCount = m_candCursor = m_candEvaluated = 0;
			m_bHasCover = 0;
			BuildCoverCandidates( mark, FeetPos(), tf_hostage_rules::kCoverMaxDist );
			m_coverPhase = m_candCount > 0 ? 1 : 3;
			m_zrPhase = m_candCount > 0 ? ZrPhase::CoverPick : ZrPhase::CoverHold;
			ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d cover fight=(%.0f %.0f %.0f) near=%s candidates=%d\n", entindex(), TraitName( m_trait ), m_zrZone, mark.x, mark.y, mark.z, nearWhat, m_candCount );
		}
		else
		{
			m_zrPhase = ZrPhase::Scatter;
			m_zrScatterSet = false;
			m_zrCandN = 0;
			m_zrScatterStart = now;
			Say( tf_hostage_rules::Voice::Flee );
			ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d scatter fight=(%.0f %.0f %.0f) near=%s\n", entindex(), TraitName( m_trait ), m_zrZone, mark.x, mark.y, mark.z, nearWhat );
		}
	}
	else
	{
		if( nearSelf || nearZone )
			m_zrFight = mark;
		if( now - m_zrHoldStart > kHoldGiveUp )
		{
			EndZoneRun( "unsafe-too-long", 15.0f );	// 45 s without a quiet moment: it stays where it hides (Held or Lost again) and may start again when it is safe
			return false;
		}
	}

	switch( m_zrPhase )
	{
	case ZrPhase::CoverPick:
		StepCoverPick( now );
		if( m_coverPhase != 1 )
		{
			m_zrPhase = m_bHasCover ? ZrPhase::CoverGo : ZrPhase::CoverHold;
			if( m_bHasCover )
				ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d cover-goal=(%.0f %.0f %.0f)\n", entindex(), TraitName( m_trait ), m_zrZone, m_coverGoal.x, m_coverGoal.y, m_coverGoal.z );
		}
		return true;
	case ZrPhase::CoverGo:
	{
		Vector d = m_coverGoal - GetAbsOrigin();
		d.z = 0.0f;
		const bool arrived = d.Length() < kCoverArrive || ( m_curMove != FollowMove::Stand && now - m_moveSince > 1.5f && MovementIsComplete() && d.Length() < 120.0f ) || now - m_coverStart > kCoverGiveUp;
		if( arrived )
		{
			m_zrPhase = ZrPhase::CoverHold;
			MoveTo( FollowMove::Stand, GetAbsOrigin());
			ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d holds in cover at=(%.0f %.0f %.0f)\n", entindex(), TraitName( m_trait ), m_zrZone, pev->origin.x, pev->origin.y, pev->origin.z );
		}
		else
			MoveTo( FollowMove::Walk, m_coverGoal );	// a sneak
		return true;
	}
	case ZrPhase::CoverHold:
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		return true;
	case ZrPhase::Scatter:
	{
		if( !m_zrScatterSet )
		{
			const bool enough = m_zrCandN >= kScatterWant || GatherScatter( now );
			const float waited = now - m_zrScatterStart;
			if( !( enough || ( m_zrCandN >= 1 && waited >= kScatterWait )))
			{
				MoveTo( FollowMove::Stand, GetAbsOrigin());
				if( waited >= kPickBudget )
				{
					m_zrScatterStart = now;	// no spot in 3 s: it stands afraid and looks again
					ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d scatter none (no reachable spot 5 to 10 m away)\n", entindex(), TraitName( m_trait ), m_zrZone );
				}
				return true;
			}
			bool rebel = false;
			const Vector shooter = ShooterNear( mark, rebel );
			const bool toward = CowardPicksTowardShooter( RANDOM_FLOAT( 0.0f, 1.0f ));
			Vector spots[6];
			for( int i = 0; i < m_zrCandN; i++ )
			{
				spots[i] = tf_nav_world::ToVector( tf_nav_world::Graph().At( m_zrCand[i] ).floor );
				m_zrLast[i] = spots[i];
			}
			m_zrLastN = m_zrCandN;
			const int pick = ChooseScatter( FeetPos(), spots, m_zrCandN, shooter, toward, RANDOM_LONG( 0, 1000 ));
			m_zrScatterGoal = spots[pick];
			m_zrShooter = shooter;
			m_zrToward = toward;
			m_zrScatterSet = true;
			m_zrScatterRunStart = now;
			ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d scatter goal=(%.0f %.0f %.0f) toward=%d shooter=%s candidates=%d\n", entindex(), TraitName( m_trait ), m_zrZone, m_zrScatterGoal.x, m_zrScatterGoal.y, m_zrScatterGoal.z, toward ? 1 : 0,
				rebel ? "rebel" : "mark", m_zrCandN );
		}
		Vector d = m_zrScatterGoal - GetAbsOrigin();
		d.z = 0.0f;
		const bool arrived = d.Length() < kCoverArrive || ( m_curMove != FollowMove::Stand && now - m_moveSince > 1.5f && MovementIsComplete() && d.Length() < 120.0f ) || now - m_zrScatterRunStart > kCoverGiveUp;
		if( arrived )
		{
			m_zrScatterSet = false;
			m_zrCandN = 0;
			m_zrScatterStart = now;
			MoveTo( FollowMove::Stand, GetAbsOrigin());
			if( !fightGoesOn )
				m_zrPhase = ZrPhase::CoverHold;	// P15ct.8 (H108): the fight is over: it waits for its quiet window where it stands
		}
		else
			MoveTo( FollowMove::Run, m_zrScatterGoal );
		return true;
	}
	default:
		break;
	}
	// ZrPhase::Run: to the rescue spot on the hostage routes; MonsterThink rescues it the moment it is inside a zone
	if( tf_hostage_server::InRescueZone( GetAbsOrigin()))
		return true;
	const bool hasPath = now - m_lastPathFail > kPathFailMemory;
	if( hasPath )
		m_zrNoRoute = -1.0f;
	else if( m_zrNoRoute < 0.0f )
		m_zrNoRoute = now;
	if( m_zrNoRoute >= 0.0f && now - m_zrNoRoute >= kZoneNoRouteEnd )
	{
		EndZoneRun( "no-route", 10.0f );
		return false;
	}
	Vector d = m_zrGoal - GetAbsOrigin();
	d.z = 0.0f;
	const float flat = d.Length();
	if( flat < m_zrBestDist - 40.0f )
	{
		m_zrBestDist = flat;
		m_zrBestAt = now;
	}
	else if( now - m_zrBestAt > kZoneStuckEnd )
	{
		EndZoneRun( "stuck", 10.0f );
		return false;
	}
	if( now - m_zrDriveLog >= 2.0f && flat >= kCoverArrive )
	{
		m_zrDriveLog = now;
		ALERT( at_aiconsole, "TFHOSTAGE zone-run ent=%d progress flat=%.0f best=%.0f at=(%.0f %.0f %.0f) goal=(%.0f %.0f %.0f) move=%d complete=%d\n", entindex(), flat, m_zrBestDist, pev->origin.x, pev->origin.y, pev->origin.z, m_zrGoal.x, m_zrGoal.y, m_zrGoal.z, (int)m_curMove, MovementIsComplete() ? 1 : 0 );
	}
	if( flat < kCoverArrive )
		m_zrWalkIn = true;	// latched: the direct walk takes it from the waypoint on (a walk of 14 u away from the waypoint must not put it back on the route to it)
	if( !m_zrWalkIn )
		m_zrWalkAt = 0.0f;
	else if( !tf_hostage_server::InRescueZone( GetAbsOrigin()))
	{
		// P15ct.8: at the goal waypoint but not in the zone: the walk-in must get closer to the zone's middle (30 u in 4 s), else this goal is given up for another one of the zone
		const float toZone = ( m_zrPoint - GetAbsOrigin()).Length2D();
		if( m_zrWalkAt <= 0.0f || toZone < m_zrWalkBest - 30.0f )
		{
			m_zrWalkAt = now;
			m_zrWalkBest = toZone;
		}
		else if( now - m_zrWalkAt > 4.0f )
		{
			if( m_zrBadN < 6 )
				m_zrBad[m_zrBadN++] = m_zrPlan.node;
			ZonePlan np;
			const bool again = m_zrBadN < 6 && PlanZoneRoute( FeetPos(), now, 1e9f, np ) && np.len <= tf_hostage_lost::RunReach( m_trait ) * 1.5f;
			ALERT( at_console, "TFHOSTAGE zone-run ent=%d trait=%s zone=%d walk-in blocked at=(%.0f %.0f %.0f) goal=(%.0f %.0f %.0f) %s\n", entindex(), TraitName( m_trait ), m_zrZone, pev->origin.x, pev->origin.y, pev->origin.z, m_zrGoal.x, m_zrGoal.y, m_zrGoal.z,
				again ? "another goal" : "no other goal" );
			if( !again )
			{
				EndZoneRun( "walk-in-blocked", 15.0f );
				return false;
			}
			m_zrPlan = np;
			m_zrZone = np.zone;
			m_zrPoint = np.point;
			m_zrGoal = np.goal;
			m_zrInside = np.inside;
			m_zrNoRoute = -1.0f;
			m_zrBestDist = 1e9f;
			m_zrBestAt = now;
			m_zrRouteAt = 0;
			m_zrWalkAt = 0.0f;
			m_zrWalkIn = false;
			m_zrWatchAt = -1000.0f;
			MoveTo( FollowMove::Run, m_zrGoal );
			return true;
		}
	}
	if( m_zrWalkIn )
	{
		// at the waypoint but not yet inside (an approach node: the zone has no waypoint inside): on to the middle of the zone by a direct walk, as the strict follow does (a route to a point off the graph only led back to the
		// waypoint it stood at, the P15cq.11 open point on cs_italy); P15ct.8: a lone hostage needs this walk, it is the end of every run there
		DriveDirect( now, m_zrPoint );
	}
	else
		MoveTo( FollowMove::Run, m_zrGoal );
	return true;
}

// H21, H22: the gunfight window
void CNpcHostage::ServiceFight( float now )
{
	using namespace tf_hostage_rules;
	Vector markPos;
	const float win = fminf( kGunfightWindow, now - m_calmedAt );	// a coward called out of his hiding place ignores the marks made before the call
	const bool fightNear = FightNearNow( markPos, win );
	if( fightNear )
	{
		m_lastFightSeen = now;
		m_fightPos = markPos;
	}
	if( !fightNear )
	{
		if( m_bPaused )
		{
			m_bPaused = 0;	// 3 s without a shot, an impact or a blast within 10 m: it follows again
			ALERT( at_console, "TFHOSTAGE resume ent=%d (no shot, impact or blast within 10 m for 3 s)\n", entindex());
		}
		return;
	}
	if( StrictRescuer())
	{
		m_bPaused = 0;		// P15ct.7 (H98): no pause and no flight while it follows its Special Force rescuer (the scared follow pose shows the fight)
		return;
	}
	switch( ReactToFight( m_trait, m_bFollowing != 0 ))
	{
	case FightReaction::FleeToCover:
		if( !m_bCowering && !Blinded() && !LostRunning() && !ZoneRunning())	// D5.7: a Lost coward in its random runs keeps its plan; P15cq.6: a zone run answers a fight itself (ServiceZoneRun)
			StartFlee( markPos );
		break;
	case FightReaction::Pause:
		if( !m_bPaused && m_bFollowing )
		{
			m_bPaused = 1;
			MoveTo( FollowMove::Stand, GetAbsOrigin());
			ALERT( at_console, "TFHOSTAGE pause ent=%d fight=(%.0f %.0f %.0f)\n", entindex(), markPos.x, markPos.y, markPos.z );
		}
		break;
	default:
		break;
	}
}

void CNpcHostage::BuildCoverCandidates( const Vector &fightPos, const Vector &centre, float radius )
{
	using namespace tf_hostage_rules;
	m_candCount = 0;
	if( !tf_nav_world::Loaded())
		return;
	{
		// the candidates: waypoints within kCoverMaxDist in a straight line, hostage-allowed, out of sight of the fight, nearest first
		const tf_nav::Graph &g = tf_nav_world::Graph();
		const Vector feet = FeetPos();
		int nodes[kCoverCandidates];
		float dists[kCoverCandidates];
		int n = 0;
		const Vector eyeFight = fightPos + Vector( 0, 0, 48 );
		for( int i = 0; i < g.Count(); i++ )
		{
			if( !g.NodeAllowed( i, m_ability ) || ( g.At( i ).flags & tf_nav::kNodeNoHostage ))
				continue;
			const Vector fl = tf_nav_world::ToVector( g.At( i ).floor );
			const float d = ( fl - feet ).Length();
			if(( fl - centre ).Length() > radius )
				continue;
			TraceResult tr;
			UTIL_TraceLine( eyeFight, fl + Vector( 0, 0, 36 ), ignore_monsters, ignore_glass, nullptr, &tr );
			if( tr.flFraction >= 1.0f )
				continue;	// the fight can see the spot
			int at = n < kCoverCandidates ? n : kCoverCandidates - 1;
			if( n >= kCoverCandidates && d >= dists[kCoverCandidates - 1] )
				continue;
			if( n < kCoverCandidates )
				n++;
			while( at > 0 && dists[at - 1] > d )
			{
				dists[at] = dists[at - 1];
				nodes[at] = nodes[at - 1];
				at--;
			}
			dists[at] = d;
			nodes[at] = i;
		}
		m_candCount = n;
		for( int i = 0; i < n; i++ )
		{
			m_candNode[i] = nodes[i];
			m_cand[i] = { 0.0f, false, true };
		}
	}
}

void CNpcHostage::StartFlee( const Vector &fightPos )
{
	using namespace tf_hostage_rules;
	if( m_bFollowing )
		StopFollowing( "gunfight" );
	if( m_control.now == tf_hostage_control::Control::LedByRebel )
		RaiseControl( tf_hostage_control::Event::StoppedByRebel );	// it fled from its Rebel: it goes home when it comes out
	m_bCowering = 1;
	m_bHasCover = 0;
	m_fightPos = m_fleeFrom = fightPos;
	m_coverStart = gpGlobals->time;
	m_candCount = m_candCursor = m_candEvaluated = 0;
	MoveTo( FollowMove::Stand, GetAbsOrigin());
	Say( Voice::Flee );
	m_coverPhase = 3;	// cowering where it stands unless a spot is found
	BuildCoverCandidates( fightPos, FeetPos(), kCoverMaxDist );
	if( m_candCount > 0 )
		m_coverPhase = 1;
	ALERT( at_console, "TFHOSTAGE flee ent=%d trait=%s fight=(%.0f %.0f %.0f) candidates=%d\n", entindex(), TraitName( m_trait ), fightPos.x, fightPos.y, fightPos.z, m_candCount );
}

// the path length of each hidden candidate (the NPC's own route search, hostage links), a few searches per think; then PickCover
void CNpcHostage::StepCoverPick( float now )
{
	using namespace tf_hostage_rules;
	const int from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict());
	int searches = 0;
	while( m_candCursor < m_candCount && m_candEvaluated < kCoverEvaluateMax && searches < kCoverSearchesPerThink && from >= 0 )
	{
		tf_nav::Path *path = new tf_nav::Path();
		const tf_nav::SearchResult r = tf_nav_world::FindPath( from, m_candNode[m_candCursor], m_ability, &m_navBlacklist, now, *path, PathLinkCost(), tf_nav_danger::kNoDanger );
		bool busy = r == tf_nav::SearchResult::Busy;
		bool reachable = r == tf_nav::SearchResult::Found && path->count > 0;
		if( !busy && reachable && m_control.now == tf_hostage_control::Control::Lost )
		{
			// P15cq.5: a Lost hostage's cover must have a way back to its hold spot (a drop it takes cannot be climbed again)
			const int back = CanReturnFrom( m_candNode[m_candCursor], now );
			busy = back < 0;
			reachable = back > 0;
		}
		if( !busy )
		{
			m_cand[m_candCursor].reachable = reachable;
			m_cand[m_candCursor].pathLen = path->cost;
			m_candCursor++;
			m_candEvaluated++;
		}
		delete path;
		if( busy )
			break;	// the search budget of this frame is used: the next think goes on
		searches++;
	}
	const bool done = from < 0 || m_candCursor >= m_candCount || m_candEvaluated >= kCoverEvaluateMax;
	if( !done && now - m_coverStart < kCoverPickBudget )
		return;
	const int pick = done || m_candCursor > 0 ? PickCover( m_cand, m_candCursor ) : -1;
	if( pick < 0 )
	{
		m_coverPhase = 3;
		ALERT( at_console, "TFHOSTAGE cover ent=%d none (evaluated %d of %d): it %s where it stands\n", entindex(), m_candCursor, m_candCount, m_control.now == tf_hostage_control::Control::Lost ? "crouches" : "cowers" );
		return;
	}
	m_coverGoal = tf_nav_world::ToVector( tf_nav_world::Graph().At( m_candNode[pick] ).floor );
	m_bHasCover = 1;
	m_coverPhase = 2;
	m_coverStart = now;
	ALERT( at_console, "TFHOSTAGE cover ent=%d node=%d goal=(%.0f %.0f %.0f) path=%.0f candidates=%d evaluated=%d\n", entindex(), m_candNode[pick], m_coverGoal.x, m_coverGoal.y, m_coverGoal.z,
		m_cand[pick].pathLen, m_candCount, m_candCursor );
}

void CNpcHostage::MoveTo( tf_hostage_rules::FollowMove mv, const Vector &goal, bool follow )
{
	using tf_hostage_rules::FollowMove;
	const float now = gpGlobals->time;
	const float replanMove = follow ? 39.37f : kReplanMove;		// P15ct.7 (H99): a following goal is planned again when it moved 1 m (not 5 m)
	const float replanGap = follow ? 0.5f : kReplanGap;
	if( mv == FollowMove::Stand || mv == FollowMove::Wait )
	{
		if( m_curMove != FollowMove::Stand )
		{
			m_curMove = FollowMove::Stand;
			RouteClear();
			m_navFollower.Clear();
			ClearSchedule();
		}
		return;
	}
	// P15cm.3b: walking to running (or back) on the same route only changes the speed: planning again from the nearest waypoint every time it crossed 5 m made a hostage that hovered there walk back and forth
	if( m_curMove != mv && ( m_curMove == FollowMove::Walk || m_curMove == FollowMove::Run ) && ( mv == FollowMove::Walk || mv == FollowMove::Run ) && m_movementGoal != MOVEGOAL_NONE
		&& ( goal - m_moveGoal ).Length() <= replanMove && now < m_nextReplan )
	{
		m_curMove = mv;
		m_movementActivity = mv == FollowMove::Run ? ACT_RUN : ACT_WALK;
		return;
	}
	if( follow && m_curMove != FollowMove::Stand )
	{
		// a jump, a drop, a crouch passage or a narrow doorway of the route it walks runs to its end (planning again every half metre of the rescuer's march restarted it): at most 3 s
		int lf = -1, lt = -1;
		const bool special = m_bAir || ( m_navFollower.Active() && m_navFollower.CurrentLink( lf, lt ) && lf >= 0 && lt >= 0 && tf_hostage_server::LinkNarrow( lf, lt ));
		if( !special )
			m_linkHoldUntil = 0.0f;
		else if( m_linkHoldUntil <= 0.0f )
			m_linkHoldUntil = now + 3.0f;
		if( special && now < m_linkHoldUntil && m_curMove == mv )
			return;
	}
	const bool endedShort = follow && now >= m_nextReplan && MovementIsComplete() && ( goal - GetAbsOrigin()).Length2D() > 40.0f;	// P15ct.7: the walk ended short of the goal
	const bool changed = m_curMove != mv || ( goal - m_moveGoal ).Length() > replanMove || ( follow ? endedShort : now >= m_nextReplan );
	if( !changed )
		return;
	if( m_curMove == FollowMove::Stand )
		m_moveSince = now;
	m_curMove = mv;
	m_moveGoal = goal;
	m_vecMoveGoal = goal;
	m_nextReplan = now + replanGap;
	ClearSchedule();	// GetSchedule gives the walk or run schedule: BuildRoute to the goal, then the walk
}

Schedule_t *CNpcHostage::GetSchedule( void )
{
	if( pev->deadflag != DEAD_NO || m_MonsterState == MONSTERSTATE_DEAD || m_MonsterState == MONSTERSTATE_SCRIPT )
		return BaseClass::GetSchedule();
	if( m_curMove == tf_hostage_rules::FollowMove::Walk )
		return &slHostageWalk[0];
	if( m_curMove == tf_hostage_rules::FollowMove::Run )
		return &slHostageRun[0];
	return GetScheduleOfType( SCHED_IDLE_STAND );
}

// the doorway: the leader walks into it from within 1 m: it steps 32 u aside, to the free side, at most once a second. true = a side walk is running (m_sideGoal until m_sideUntil)
bool CNpcHostage::DoorwayStep( float now, CBaseEntity *l, const Vector &lf, const Vector &me )
{
	using namespace tf_hostage_rules;
	// the doorway: the leader walks into it from within 1 m: it steps 32 u aside, to the free side, at most once a second
	Vector flat( me.x - lf.x, me.y - lf.y, 0.0f );
	const float flatLen = flat.Length();
	if( flatLen > 1.0f && now >= m_sideUntil )
	{
		flat = flat * ( 1.0f / flatLen );
		const Vector lv = l->pev->velocity;
		const float toward = lv.x * flat.x + lv.y * flat.y;
		if( BlocksLeader( flatLen, toward ) && now >= m_nextSideStep )
		{
			const Vector side( -flat.y, flat.x, 0.0f );
			char why[2][64] = { "", "" };		// what blocked each side (named in the log line when neither is free)
			for( int k = 0; k < 2; k++ )
			{
				const Vector dest = me + side * ( k == 0 ? kSideStep : -kSideStep );
				TraceResult tr;
				TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 1 ), dest + Vector( 0, 0, 1 ), dont_ignore_monsters, edict(), &tr );
				snprintf( why[k], sizeof( why[k] ), "frac=%.2f%s%s %s", tr.flFraction, tr.fStartSolid ? " startsolid" : "", tr.fAllSolid ? " allsolid" : "", tr.pHit ? STRING( tr.pHit->v.classname ) : "world" );
				if( tr.flFraction >= 1.0f && !tr.fStartSolid && !tr.fAllSolid )
				{
					m_sideGoal = dest;
					m_sideUntil = now + 1.0f;
					m_nextSideStep = now + kSideStepGap;
					ALERT( at_console, "TFHOSTAGE sidestep ent=%d leader=%d to=(%.0f %.0f %.0f)\n", entindex(), l->entindex(), dest.x, dest.y, dest.z );
					break;
				}
			}
			if( now >= m_nextSideStep && now >= m_sideUntil )		// P15cq.2a: neither side is free (another body or a wall within 32 u): said once a second, not silent
			{
				m_nextSideStep = now + kSideStepGap;
				ALERT( at_console, "TFHOSTAGE sidestep-blocked ent=%d leader=%d dist=%.0f toward=%.0f: no free side within %.0f u (left %s, right %s)\n", entindex(), l->entindex(), flatLen, toward, kSideStep, why[0], why[1] );
			}
		}
	}
	return now < m_sideUntil;
}

void CNpcHostage::ServiceMove( float now )
{
	using namespace tf_hostage_rules;
	if( m_bFollowing && m_hLeader )
	{
		// P15ct.7: his trail is recorded at every think of a follower, whatever else it does (blinded, cowering, stepping aside)
		CBaseEntity *tl = m_hLeader;
		NoteTrail( now, tl, Vector( tl->pev->origin.x, tl->pev->origin.y, tl->pev->absmin.z ));
	}
	if( Blinded())
	{
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		return;
	}
	if( m_bCowering && !m_bFollowing && m_coverPhase == 3 )
	{
#ifdef TF_DEV_TESTS
		ZrTimer zrTimer;
#endif
		TryStartZoneRun( now );
	}		// P15ct.8 (H106): a coward in hiding comes out and runs when it is safe (the start clears m_bCowering)
	if( m_bCowering )
	{
		if( m_coverPhase == 1 )
		{
			StepCoverPick( now );
			return;
		}
		if( m_coverPhase == 2 )
		{
			Vector d = m_coverGoal - GetAbsOrigin();
			d.z = 0.0f;
			const bool arrived = d.Length() < kCoverArrive || ( m_curMove != FollowMove::Stand && now - m_moveSince > 1.5f && MovementIsComplete() && d.Length() < 120.0f ) || now - m_coverStart > kCoverGiveUp;
			if( arrived )
			{
				m_coverPhase = 3;
				MoveTo( FollowMove::Stand, GetAbsOrigin());
				ALERT( at_console, "TFHOSTAGE cowering ent=%d at=(%.0f %.0f %.0f) after=%.1fs\n", entindex(), pev->origin.x, pev->origin.y, pev->origin.z, now - m_coverStart );
			}
			else
				MoveTo( FollowMove::Run, m_coverGoal );
			return;
		}
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		return;
	}
	if( ServiceBodyYield( now ))
		return;
	if( !m_bFollowing && ServiceBackAway( now ))
		return;
	if( !m_bFollowing && ServiceZoneRun( now ))
		return;	// P15cq.6
	if( !m_bFollowing && m_control.now == tf_hostage_control::Control::GoingHome )
	{
		ServiceGoHome( now );
		return;
	}
	if( !m_bFollowing && m_control.now == tf_hostage_control::Control::Lost )
	{
		if( now < m_handoverUntil && TryHandover( now, "window" ))
			return;		// P15ct.7 (H104): a Special Force member who arrives within 2 s of the death still gets it: the Lost plan is cancelled
		ServiceLost( now );	// P15cq.5: the plan of its trait
		return;
	}
	if( !m_bFollowing || m_bPaused )
	{
		MoveTo( FollowMove::Stand, GetAbsOrigin());
		return;
	}
	const bool moveStrict = tf_hostage_server::StrictFollowOn();	// P15ct.7 (H103): every led hostage moves by the trail rules
	if( !moveStrict && now < m_blockWaitUntil )
	{
		MoveTo( FollowMove::Stand, GetAbsOrigin());		// H43: a body that is not its leader blocks it and there is no better way: it waits a second, then tries again
		return;
	}
	CBaseEntity *l = m_hLeader;
	if( !l )
		return;
	const Vector lf( l->pev->origin.x, l->pev->origin.y, l->pev->absmin.z );
	const Vector me = GetAbsOrigin();
	if( moveStrict )
	{
		if( DoorwayStep( now, l, lf, me ) || now < m_sideUntil )
		{
			MoveTo( FollowMove::Walk, m_sideGoal );
			return;
		}
		ServiceStrict( now, l, lf, me );
		return;
	}
	const float dist = ( lf - me ).Length();
	const bool hasPath = now - m_lastPathFail > kPathFailMemory;
	if( hasPath || dist <= kFollowNear )
		m_noRouteSince = -1.0f;
	else if( m_noRouteSince < 0.0f )
		m_noRouteSince = now;
	FollowMove mv = FollowStep( dist, hasPath, m_lastFollow );
	if( mv == FollowMove::Wait && NoRouteHop( NoRouteFor( now ), dist ) && now >= m_nextHop && now >= m_sideUntil )
	{
		// P15cm.6b: no route for 2.5 s: no permanent wait, it walks toward the leader in a straight hop it can take
		m_nextHop = now + kHopGap;
		if( !HopToward( lf, now ))
		{
			// no free straight hop: a body in the way (a hostage that stands in the doorway) gets the same tie-break as a body on its route
			CBaseEntity *b = BodyInTheWay( lf );
			if( b && b != (CBaseEntity *)l && NoRouteFor( now ) >= kYieldAfter )
				ResolveBlock( b, now, NoRouteFor( now ));
		}
	}

	DoorwayStep( now, l, lf, me );
	if( now < m_sideUntil )
	{
		MoveTo( FollowMove::Walk, m_sideGoal );
		return;
	}
	if( tf_npc_spawner::DebugLevel() >= 2 && now >= m_nextTrack )
	{
		m_nextTrack = now + 1.0f;
		ALERT( at_console, "TFHOSTAGE track ent=%d at=(%.0f %.0f %.0f) leader=(%.0f %.0f %.0f) dist=%.1fm move=%s sched=%s routeIdx=%d complete=%d nav=%d goal=(%.0f %.0f %.0f) speed=%.0f\n", entindex(), me.x, me.y, me.z, lf.x, lf.y, lf.z,
			dist / kInchesPerMeter, FollowMoveName( m_curMove ), m_pSchedule ? m_pSchedule->pName : "none", m_iRouteIndex, MovementIsComplete() ? 1 : 0, m_navFollower.Active() ? 1 : 0, m_moveGoal.x, m_moveGoal.y, m_moveGoal.z, m_flTfSpeed );
		CBaseEntity *nb = nullptr;
		while(( nb = UTIL_FindEntityInSphere( nb, me, 80.0f )) != nullptr )
			if( nb != this && ( nb->pev->flags & ( FL_MONSTER | FL_CLIENT )))
				ALERT( at_console, "TFHOSTAGE track ent=%d next to %s ent=%d dead=%d at=(%.0f %.0f %.0f) solid=%d\n", entindex(), STRING( nb->pev->classname ), nb->entindex(), nb->pev->deadflag, nb->pev->origin.x, nb->pev->origin.y, nb->pev->origin.z, (int)nb->pev->solid );
	}
	if( mv != m_lastFollow )
		ALERT( at_aiconsole, "TFHOSTAGE follow-step ent=%d dist=%.1fm move=%s->%s path=%d\n", entindex(), dist / kInchesPerMeter, FollowMoveName( m_lastFollow ), FollowMoveName( mv ), hasPath ? 1 : 0 );
	m_lastFollow = mv;
	if( mv == FollowMove::Stand || mv == FollowMove::Wait )
	{
		EndTurn();		// P15cm.7d: it is not going anywhere: no ticket
		MoveTo( FollowMove::Stand, me );
		if( mv == FollowMove::Wait )
			m_nWait++;
		if( mv == FollowMove::Wait && now - m_noPathLogged > 10.0f )
		{
			m_noPathLogged = now;
			// P15cm.6b: why there is no route (the nodes next to both ends and what the search says)
			int from = -1, to = -1, ff = 0, tf = 0, res = -1;
			if( tf_nav_world::Loaded())
			{
				from = tf_nav_world::NearestReachableNode( FeetPos(), m_ability, edict());
				to = tf_nav_world::NearestReachableNode( lf, m_ability, edict());
				ff = from >= 0 ? (int)tf_nav_world::Graph().At( from ).flags : 0;
				tf = to >= 0 ? (int)tf_nav_world::Graph().At( to ).flags : 0;
				if( from >= 0 && to >= 0 )
				{
					tf_nav::Path *pp = new tf_nav::Path();
					res = (int)PlanPath( from, to, *pp );
					delete pp;
				}
			}
			ALERT( at_console, "TFHOSTAGE wait ent=%d leader=%d why=no-route dist=%.1fm dz=%.0f from=%d(0x%x) to=%d(0x%x) search=%d busy=%d comp=%d/%d at=(%.0f %.0f %.0f) leader-at=(%.0f %.0f %.0f)\n", entindex(), l->entindex(), dist / kInchesPerMeter, lf.z - me.z, from, ff, to, tf, res, m_bRouteBusy ? 1 : 0,
				tf_hostage_server::HostageComponent( from, now ), tf_hostage_server::HostageComponent( to, now ), me.x, me.y, me.z, lf.x, lf.y, lf.z );
		}
		if( dist <= kFollowFar && dist > 24.0f )
			FaceTowards( lf );
		return;
	}
	if( WaitForTurn( now ))
		return;		// P15cm.7d (H51): its turn at a narrow link has not come
	MoveTo( mv, lf );
}

bool CNpcHostage::Refuses( const CBasePlayer *pl ) const
{
	if( !pl || m_nRefused <= 0 )
		return false;
	const tf_hostage_memory::PlayerKey k = tf_hostage_server::KeyOf( const_cast<CBasePlayer *>( pl ));
	for( int i = 0; i < m_nRefused; i++ )
		if( tf_hostage_memory::SameKey( m_refused[i], k ))
			return true;
	return false;
}

// H32: a refused Special Force player within 5 m: it backs away 3 m along the navigation, not to cover, at most once per 2 s, never while it follows someone
// P15cm.9: the walk settles: every walk goes to a spot that keeps 2 m from the other hostages (and from where one of them is walking), an episode makes at most kBackAwayMaxTries walks and then the hostage
// stays where it is; the episode ends when no refused player has been within 5 m for kBackAwayResetS. One log line when it starts, one when it settles.
bool CNpcHostage::ServiceBackAway( float now )
{
	using namespace tf_hostage_memory;
	if( m_nRefused <= 0 )
		return false;
	const Vector me = GetAbsOrigin();
	if( now < m_backUntil )
	{
		Vector d = m_backGoal - me;
		d.z = 0.0f;
		if( d.Length() > 24.0f )
		{
			MoveTo( tf_hostage_rules::FollowMove::Walk, m_backGoal );
			return true;
		}
		m_backUntil = 0.0f;	// it got there
		MoveTo( tf_hostage_rules::FollowMove::Stand, me );
		return false;
	}
	if( now < m_nextBack || m_bCowering || Blinded())
		return false;
	CBasePlayer *from = nullptr;
	float best = kRefuseBackAway;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam != tf_teams::Team::SpecialForce || !Refuses( pl ))
			continue;
		const float dist = ( pl->pev->origin - pev->origin ).Length();
		if( dist <= best )
		{
			best = dist;
			from = pl;
		}
	}
	if( !from )
	{
		if( m_backTries > 0 && now - m_backLastNear >= kBackAwayResetS )
		{
			m_backTries = 0;		// a new episode
			m_backSettled = false;
		}
		return false;
	}
	m_backLastNear = now;
	if( m_backSettled || BackAwayGivesUp( m_backTries ))
	{
		if( !m_backSettled )
		{
			m_backSettled = true;
			ALERT( at_console, "TFHOSTAGE backaway-settled ent=%d from=%d tries=%d: it stays where it is\n", entindex(), from->entindex(), m_backTries );
		}
		return false;
	}
	m_nextBack = now + kBackAwayGap;
	Vector away = me - from->pev->origin;
	away.z = 0.0f;
	const float len = away.Length();
	away = len > 1.0f ? away * ( 1.0f / len ) : Vector( 1, 0, 0 );
	// the other hostages: where they stand and where one of them is walking to
	float others[2 * 16][2];
	int nOthers = 0;
	CBaseEntity *hs[16];
	const int nh = tf_hostage_server::HostageEntities( hs, 16 );
	for( int i = 0; i < nh && nOthers < 2 * 16 - 1; i++ )
	{
		if( hs[i] == this || fabsf( hs[i]->pev->origin.z - pev->origin.z ) > 64.0f )
			continue;		// itself, and the hostages of another floor (a room above or below is not in the way)
		others[nOthers][0] = hs[i]->pev->origin.x;
		others[nOthers][1] = hs[i]->pev->origin.y;
		nOthers++;
		CNpcHostage *o = dynamic_cast<CNpcHostage *>( hs[i] );
		if( o && o->BackingAway() && nOthers < 2 * 16 )
		{
			others[nOthers][0] = o->m_backGoal.x;
			others[nOthers][1] = o->m_backGoal.y;
			nOthers++;
		}
	}
	// seven directions at 3 m and at 1.5 m (a small room has no 3 m of free floor), tried in the order of the distance they put between the hostage and the refused player (straight away at 3 m first)
	static const float kTurn[kBackAwayDirs] = { 0.0f, 45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f };
	constexpr int kN = kBackAwayDirs * 2;
	BackSpot cand[kN];
	Vector dest[kN];
	float away2[kN];
	int order[kN];
	for( int k = 0; k < kN; k++ )
	{
		const float a = kTurn[k % kBackAwayDirs] * ( M_PI / 180.0f );
		const Vector dir( away.x * cosf( a ) - away.y * sinf( a ), away.x * sinf( a ) + away.y * cosf( a ), 0.0f );
		dest[k] = me + dir * ( k < kBackAwayDirs ? kBackAwayDist : kBackAwayDist * 0.5f );
		TraceResult tr;
		TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 1 ), dest[k] + Vector( 0, 0, 1 ), dont_ignore_monsters, edict(), &tr );
		away2[k] = ( Vector( dest[k].x, dest[k].y, 0 ) - Vector( from->pev->origin.x, from->pev->origin.y, 0 )).Length();
		// a spot that does not put 1 m more between it and the player than it stands now is no way to back away
		cand[k].clear = tr.flFraction >= 1.0f && !tr.fStartSolid && !tr.fAllSolid && away2[k] >= ( me - from->pev->origin ).Length2D() + 39.0f;
		order[k] = k;
	}
	for( int x = 1; x < kN; x++ )		// insertion sort by that distance, the longest first (ties keep the order above)
	{
		const int v = order[x];
		int y = x - 1;
		while( y >= 0 && away2[order[y]] < away2[v] )
		{
			order[y + 1] = order[y];
			y--;
		}
		order[y + 1] = v;
	}
	BackSpot sorted[kN];
	for( int k = 0; k < kN; k++ )
	{
		sorted[k].x = dest[order[k]].x;
		sorted[k].y = dest[order[k]].y;
		sorted[k].clear = cand[order[k]].clear;
	}
	const int sp = PickBackSpot( sorted, kN, others, nOthers );
	const int pick = sp >= 0 ? order[sp] : -1;
	if( pick < 0 )
	{
		m_backTries++;		// a walled-in hostage counts its tries too: it does not look again every 2 s for ever
		return false;
	}
	m_backGoal = dest[pick];
	m_backUntil = now + 3.0f;
	if( m_backTries == 0 )
	{
		Say( tf_hostage_rules::Voice::Flee );
		ALERT( at_console, "TFHOSTAGE backaway ent=%d from=%d dist=%.1fm to=(%.0f %.0f %.0f) dir=%d%s others=%d\n", entindex(), from->entindex(), best / tf_hostage_rules::kInchesPerMeter, m_backGoal.x, m_backGoal.y, m_backGoal.z, pick % kBackAwayDirs, pick >= kBackAwayDirs ? " short" : "", nOthers );
	}
	m_backTries++;
	MoveTo( tf_hostage_rules::FollowMove::Walk, m_backGoal );
	return true;
}

// the voice cues: near a rescue zone (once), an armed grenade near (once per grenade seen)
void CNpcHostage::ServiceCues( float now )
{
	using namespace tf_hostage_rules;
	if( !m_bFollowing )
		return;
	if( !m_nearZoneSaid && tf_hostage_server::ZoneDistance( GetAbsOrigin()) <= kNearZoneDist )
	{
		m_nearZoneSaid = true;
		Say( Voice::NearZone );
		ALERT( at_console, "TFHOSTAGE near-zone ent=%d\n", entindex());
	}
	if( now >= m_nextGrenadeCheck )
	{
		m_nextGrenadeCheck = now + 0.5f;
		bool grenadeNear = false;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityInSphere( e, GetAbsOrigin(), kGrenadeNearDist )) != nullptr )
			if( FStrEq( STRING( e->pev->classname ), "grenade" ) && dynamic_cast<CPlayerGrenade *>( e ))
			{
				grenadeNear = true;
				break;
			}
		if( grenadeNear && !m_grenadeSaid )
		{
			Say( Voice::Grenade );
			ALERT( at_console, "TFHOSTAGE grenade-near ent=%d\n", entindex());
		}
		m_grenadeSaid = grenadeNear;
	}
}

//=========================================================
// P15ct.7 (H96 to H104): the strict follow
//=========================================================
namespace
{
double g_followSeq = 0.0;		// the file key of the next follow: a hostage's place in the file of its rescuer (a smaller key stands nearer to him)

Vector PV( const tf_hostage_follow::TrailPoint &p ) { return Vector( p.pos[0], p.pos[1], p.pos[2] ); }

unsigned char TrailFlagsOf( CBaseEntity *l )
{
	unsigned char f = 0;
	if( FBitSet( l->pev->flags, FL_DUCKING ))
		f |= tf_hostage_follow::kTrailDucked;
	if( l->pev->waterlevel >= 2 )
		f |= tf_hostage_follow::kTrailWater;
	if( l->pev->movetype == MOVETYPE_FLY )
		f |= tf_hostage_follow::kTrailLadder;
	else if( !FBitSet( l->pev->flags, FL_ONGROUND ) && l->pev->waterlevel < 2 )
		f |= tf_hostage_follow::kTrailAir;
	return f;
}
}

void CNpcHostage::ResetFollowState( CBaseEntity *leader, float now )
{
	m_followKey = ++g_followSeq;
	m_followStart = now;
	m_trail.Clear();
	m_trailIdx = 0;
	m_followMode = tf_hostage_follow::Mode::Stand;
	m_followLag = m_leaderSpeed = m_followSpeed = 0.0f;
	m_lastFollowThink = now;
	m_followDt = 0.1f;
	m_progressAt = now;
	m_progressPos = GetAbsOrigin();
	m_progressD = 0.0f;
	m_graphAheadUntil = m_directVetoUntil = 0.0f;
	m_recoverLogged = 0;
	m_stuckRound = 0;
	m_rejoinIdx = -1;
	m_rejoinBanUntil = m_forceTrailUntil = 0.0f;
	m_trailDuck = 0;
	m_followSettled = 0;
	m_trailMovedAt = -100.0f;
	m_catchUp = 0;
	if( leader )
	{
		const Vector lf( leader->pev->origin.x, leader->pev->origin.y, leader->pev->absmin.z );
		m_trail.Sample( &lf.x, now, TrailFlagsOf( leader ));
		m_leaderPrev = lf;
	}
	BeginFollowStats( now );
}

void CNpcHostage::BeginFollowStats( float now )
{
	CBaseEntity *l = m_hLeader;
	m_fsOn = 1;
	m_fsLag.Clear();
	m_fsStart = now;
	m_fsStandBehind = m_fsStandRun = m_fsStandRunMax = 0.0f;
	for( float &t : m_fsMode )
		t = 0.0f;
	for( int &r : m_fsRecover )
		r = 0;
	m_fsStalls = 0;
	m_fsRejoin = 0;
	m_fsLeader = l ? l->entindex() : 0;
}

void CNpcHostage::EndFollowStats( const char *why )
{
	if( !m_fsOn )
		return;
	m_fsOn = 0;
	using tf_hostage_follow::Mode;
	using tf_hostage_follow::Recover;
	ALERT( at_console, "TFHOSTAGE follow-stats ent=%d leader=%d secs=%.1f lag-avg=%.2f lag-p95=%.2f lag-max=%.2f stand-behind=%.1f modes=direct:%.1f,trail:%.1f,graph:%.1f stalls=%d recover=slide:%d,graph-ahead:%d,hop:%d,rejoin:%d why=%s strict=%d samples=%d\n",
		entindex(), m_fsLeader, gpGlobals->time - m_fsStart, m_fsLag.Avg(), m_fsLag.P95(), m_fsLag.Max(), m_fsStandBehind, m_fsMode[(int)Mode::Direct], m_fsMode[(int)Mode::Trail], m_fsMode[(int)Mode::Graph], m_fsStalls,
		m_fsRecover[(int)Recover::Slide], m_fsRecover[(int)Recover::GraphAhead], m_fsRecover[(int)Recover::Hop], m_fsRejoin, why ? why : "", tf_hostage_server::StrictFollowOn() ? 1 : 0, m_fsLag.Count());
}

// every think while it follows: the rescuer's position into the trail (H99), his speed, and the lag statistics (the excess along the trail beyond its place, from the nearest trail point to it)
void CNpcHostage::NoteTrail( float now, CBaseEntity *l, const Vector &lf )
{
	using namespace tf_hostage_follow;
	float dt = now - m_lastFollowThink;
	if( dt <= 0.0f || dt > 0.3f )
		dt = 0.1f;
	m_followDt = dt;
	m_lastFollowThink = now;
	const int droppedBefore = m_trail.Dropped();
	const int r = m_trail.Sample( &lf.x, now, TrailFlagsOf( l ));
	if( r == 2 )
		m_trailIdx = 0;		// a teleport or a respawn: the trail starts again here
	else
	{
		m_trailIdx -= m_trail.Dropped() - droppedBefore;
		if( m_trailIdx < 0 )
			m_trailIdx = 0;
	}
	Vector d = lf - m_leaderPrev;
	d.z = 0.0f;
	m_leaderPrev = lf;
	const float step = d.Length();
	const float inst = step > kTrailCut ? 0.0f : step / dt;
	const float a = dt / 0.15f > 1.0f ? 1.0f : dt / 0.15f;
	m_leaderSpeed += ( inst - m_leaderSpeed ) * a;
	if( m_leaderSpeed > kMovingSpeed )
		m_leaderMovedAt = now;
	if( !tf_hostage_server::StrictFollowOn())
		m_followMode = Mode::Graph;
	// the statistics
	const Vector me = GetAbsOrigin();
	const float slot = SlotDistance( FileOrderNow());
	const int cnt = m_trail.Count();
	float exc = ( lf - me ).Length() - slot;
	if( cnt > 0 )
	{
		const float headGap = ( PV( m_trail.At( cnt - 1 )) - lf ).Length();
		const float reach = 8.0f * kUnitsPerMeter;
		// P15ct.10: the trail point it heads for, not the nearest point of the whole ring: a rescuer who walks the same stretch twice (a trail that crosses itself) made the nearest point an old pass, and the "lag" the length of the loop (up to 260 m: the p95 ceiling of 16 m of task 44's natural rounds, and a leader that waited for a follower that was at its place)
		int k = m_trailIdx;
		if( k < 0 )
			k = 0;
		if( k >= cnt )
			k = cnt - 1;
		if(( PV( m_trail.At( k )) - me ).Length() <= reach )
			exc = ( PV( m_trail.At( k )) - me ).Length() + m_trail.LengthFromPoint( k ) + headGap - slot;
	}
	m_followLag = exc;
	if( !m_fsOn )
		return;
	const bool moving = MovingNow();
	m_fsMode[(int)m_followMode] += dt;
	if( !m_followSettled && exc <= 1.5f * kUnitsPerMeter )
		m_followSettled = 1;
	if( m_followSettled && m_leaderSpeed > kMovingSpeed )
		m_fsLag.Add( exc / kUnitsPerMeter );
	if( m_followSettled && !Blinded() && exc > kUnitsPerMeter && !moving && now - m_leaderMovedAt < 3.0f )
	{
		m_fsStandBehind += dt;
		m_fsStandRun += dt;
		if( m_fsStandRun > m_fsStandRunMax )
			m_fsStandRunMax = m_fsStandRun;
	}
	else
		m_fsStandRun = 0.0f;
}

// a straight walk to `to` the hull takes: every 24 u a floor within 30 u below and no wall in the hull's way (a step of up to 18 u is walked up)
static int g_scWhy = 0;
static char g_scHit[96] = "";
static void NoteHit( const TraceResult &tr, const Vector &from, const Vector &to )
{
	snprintf( g_scHit, sizeof( g_scHit ), "%s from=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f) f=%.2f solid=%d/%d", tr.pHit ? STRING( tr.pHit->v.classname ) : "-", from.x, from.y, from.z, to.x, to.y, to.z, tr.flFraction, tr.fStartSolid ? 1 : 0, tr.fAllSolid ? 1 : 0 );
}
bool CNpcHostage::StraightClear( const Vector &to, bool allowLeap )
{
	g_scWhy = 0;
	const Vector me = GetAbsOrigin();
	Vector d( to.x - me.x, to.y - me.y, 0.0f );
	const float len = d.Length();
	if( len < 12.0f )
		return true;
	d = d * ( 1.0f / len );
	Vector cur = me;
	const int n = (int)ceilf( len / 24.0f );
	const bool drop = allowLeap && to.z < me.z - 18.0f && to.z > me.z - tf_hostage_rules::kMaxDrop - 12.0f && len <= 168.0f;	// a landing below: the last stretch is a step off an edge
	const bool hop = allowLeap && to.z > me.z + 18.0f && to.z <= me.z + tf_hostage_rules::kMaxJumpRise + 2.0f && len <= tf_hostage_rules::kMaxJumpGap;	// a landing on a step the walk cannot climb: the last stretch is a hop
	for( int i = 1; i <= n; i++ )
	{
		const float at = fminf( 24.0f * i, len );
		const Vector p( me.x + d.x * at, me.y + d.y * at, cur.z );
		TraceResult fl;
		UTIL_TraceLine( p + Vector( 0, 0, 20 ), p - Vector( 0, 0, 30 ), ignore_monsters, ignore_glass, edict(), &fl );
		const bool noFloor = fl.fStartSolid || fl.flFraction >= 1.0f;
		if( noFloor && !drop && !hop )
			{ g_scWhy = 1; return false; }
		if(( drop || hop ) && ( i == n || noFloor ))
		{
			// the edge (no floor under this step, or the end of the walk): the landing needs a floor within 12 u of the point and room for the hull; the walk to the edge, the hull at its own height, is free
			TraceResult land, tr;
			UTIL_TraceLine( Vector( to.x, to.y, to.z + 24.0f ), Vector( to.x, to.y, to.z - 12.0f ), ignore_monsters, ignore_glass, edict(), &land );
			if( land.fStartSolid || land.flFraction >= 1.0f )
				{ g_scWhy = 2; return false; }
			TRACE_MONSTER_HULL( edict(), cur + Vector( 0, 0, 2 ), Vector( p.x, p.y, cur.z + 2.0f ), ignore_monsters, edict(), &tr );
			if( tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f )
				{ g_scWhy = 3; return false; }
			TRACE_MONSTER_HULL( edict(), Vector( to.x, to.y, to.z + 2.0f ), Vector( to.x, to.y, to.z + 2.0f ), ignore_monsters, edict(), &tr );
			return !( tr.fStartSolid || tr.fAllSolid );
		}
		const Vector nxt( p.x, p.y, fl.vecEndPos.z + 1.0f );
		if( nxt.z > cur.z + 18.0f )
			{ g_scWhy = 4; return false; }		// a rise of more than a step: the engine's walk cannot climb it
		TraceResult tr;
		const bool stepDown = nxt.z < cur.z - 2.0f;
		if( stepDown )
		{
			// a step down: the hull moves along at its own height, then falls onto the lower floor (a slanting trace would clip the lip)
			TRACE_MONSTER_HULL( edict(), cur + Vector( 0, 0, 2 ), Vector( p.x, p.y, cur.z + 2.0f ), ignore_monsters, edict(), &tr );
			if( tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f )
				{ g_scWhy = 5; return false; }
			TRACE_MONSTER_HULL( edict(), Vector( p.x, p.y, cur.z + 2.0f ), nxt + Vector( 0, 0, 2 ), ignore_monsters, edict(), &tr );
		}
		else
		{
			const float raise = nxt.z - cur.z > 2.0f ? 18.0f : 2.0f;
			TRACE_MONSTER_HULL( edict(), cur + Vector( 0, 0, raise ), nxt + Vector( 0, 0, raise ), ignore_monsters, edict(), &tr );
		}
		// the fall of a step down comes to rest on the slope wherever the hull's corner meets it (a stair, a ramp: the floor under the hull's middle is lower than under its uphill corner); a wall brushing the hull's side within 2.4 u is a corner the walk slides past
		if( tr.fStartSolid || tr.fAllSolid || ( !stepDown && tr.flFraction < 0.9f ))
			{ g_scWhy = 6; NoteHit( tr, cur, nxt ); return false; }
		cur = stepDown && tr.flFraction < 1.0f ? Vector( nxt.x, nxt.y, tr.vecEndPos.z - 1.0f ) : nxt;
	}
	return true;
}

// the trail goes down a ledge (the rescuer walked off it) or up a step the walk cannot climb: a hostage steps off or hops as a person does, toward the landing point, with the horizontal speed that reaches it (never above
// a hard run); the airborne steering then takes it to the landing (DriveTrail)
bool CNpcHostage::TrailLeap( const Vector &to )
{
	const Vector me = GetAbsOrigin();
	const float dz = to.z - me.z;		// > 0 up, < 0 down
	Vector d( to.x - me.x, to.y - me.y, 0.0f );
	const float flat = d.Length();
	const bool down = dz <= -18.0f && dz >= -tf_hostage_rules::kMaxDrop && flat <= 168.0f;
	const bool up = dz >= 18.0f && dz <= tf_hostage_rules::kMaxJumpRise + 2.0f && flat <= tf_hostage_rules::kMaxJumpGap;
	if(( !down && !up ) || !FBitSet( pev->flags, FL_ONGROUND ))
		return false;
	// only at the edge itself: a step off with floor still under the next step (a rail, a crate in the way) goes nowhere, and a hop needs a step of 18 to 46 u right ahead
	const Vector fdir = flat > 1.0f ? d * ( 1.0f / flat ) : Vector( 1, 0, 0 );
	if( down )
	{
		TraceResult fl;
		const Vector ahead = me + fdir * 20.0f;
		UTIL_TraceLine( ahead + Vector( 0, 0, 8 ), ahead - Vector( 0, 0, 48 ), ignore_monsters, ignore_glass, edict(), &fl );
		if( !fl.fStartSolid && fl.flFraction < 1.0f )
			return false;	// there is floor within 48 u below the next step: it is not at the edge
	}
	else
	{
		TraceResult low, high;
		TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 2 ), me + fdir * 24.0f + Vector( 0, 0, 2 ), ignore_monsters, edict(), &low );
		TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, dz + 4.0f ), me + fdir * 24.0f + Vector( 0, 0, dz + 4.0f ), ignore_monsters, edict(), &high );
		if( low.flFraction >= 1.0f || high.flFraction < 1.0f )
			return false;	// nothing to hop onto right ahead, or the step is higher than a hop
	}
	float gravity = CVAR_GET_FLOAT( "sv_gravity" );
	if( !( gravity > 100.0f ))
		gravity = 800.0f;
	float vz = 0.0f, t;
	if( up )
	{
		vz = sqrtf( 2.0f * gravity * ( dz + 10.0f ));
		const float disc = vz * vz - 2.0f * gravity * dz;
		t = ( vz + sqrtf( disc > 0.0f ? disc : 0.0f )) / gravity;
	}
	else
		t = sqrtf( 2.0f * -dz / gravity );
	float hs = flat > 1.0f ? flat / ( t > 0.1f ? t : 0.1f ) : 0.0f;
	const float maxHs = tf_speed::kBaseMaxSpeed * tf_hostage_follow::kCatchUpFactor;
	hs = hs > maxHs ? maxHs : ( hs < tf_speed::kMinMaxSpeed ? tf_speed::kMinMaxSpeed : hs );
	const Vector dir = flat > 1.0f ? d * ( 1.0f / flat ) : Vector( 0, 0, 0 );
	pev->flags &= ~FL_ONGROUND;
	pev->groundentity = nullptr;
	pev->velocity = Vector( dir.x * hs, dir.y * hs, vz );
	m_bAir = 1;
	m_bAirJump = up ? 1 : 0;
	ALERT( at_console, "TFHOSTAGE trail-leap ent=%d %s from=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f) rise=%.0f hs=%.0f\n", entindex(), up ? "up" : "down", me.x, me.y, me.z, to.x, to.y, to.z, dz, hs );
	return true;
}

// P15ct.10 (debug level 1): what stands around a hostage whose ladder has reached its last rung: for 8 directions (0 = toward the rescuer) how far the hull walks (48 u at most) at the feet, 18 u up (a step) and
// 40 u up (a hop), and what blocks it at the feet; its own state
void CNpcHostage::ProbeStuck( const Vector &lf )
{
	const Vector me = GetAbsOrigin();
	Vector to = lf - me;
	to.z = 0.0f;
	const float base = to.Length() > 1.0f ? atan2f( to.y, to.x ) : 0.0f;
	char dirs[400] = "";
	for( int k = 0; k < 8; k++ )
	{
		const float a = base + k * ( M_PI / 4.0f );
		const Vector d( cosf( a ) * 48.0f, sinf( a ) * 48.0f, 0.0f );
		TraceResult t0, t18, t40;
		TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 2 ), me + Vector( 0, 0, 2 ) + d, dont_ignore_monsters, edict(), &t0 );
		TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 18 ), me + Vector( 0, 0, 18 ) + d, ignore_monsters, edict(), &t18 );
		TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 40 ), me + Vector( 0, 0, 40 ) + d, ignore_monsters, edict(), &t40 );
		snprintf( dirs + strlen( dirs ), sizeof( dirs ) - strlen( dirs ), " %d:%.0f/%.0f/%.0f%s%s", k * 45, t0.flFraction * 48.0f, t18.flFraction * 48.0f, t40.flFraction * 48.0f, t0.flFraction < 1.0f && t0.pHit ? ":" : "", t0.flFraction < 1.0f && t0.pHit ? STRING( t0.pHit->v.classname ) : "" );
	}
	TraceResult self;
	TRACE_MONSTER_HULL( edict(), me, me, dont_ignore_monsters, edict(), &self );
	ALERT( at_console, "TFHOSTAGE stuckprobe ent=%d at=(%.0f %.0f %.0f) ground=%d duck=%d air=%d vel=(%.0f %.0f %.0f) startsolid=%d dirs[deg:foot/18up/40up]=%s\n", entindex(), me.x, me.y, me.z, FBitSet( pev->flags, FL_ONGROUND ) ? 1 : 0, m_bDucked ? 1 : 0, m_bAir ? 1 : 0, pev->velocity.x, pev->velocity.y, pev->velocity.z, self.fStartSolid ? 1 : 0, dirs );
}

// P15ct.10: the last rung of the stuck ladder. The route walk goes nowhere (off the graph beside a ledge, a shelf above the way the rescuer took, a pocket) and the hop has no rescuer to hop to: it walks back to the
// rescuer's trail. The pick is the trail point farthest along (the highest index, up to its place) that a straight walk reaches, a step off a ledge or a hop onto a step included (StraightClear with the leap), within 6 m
// (12 m from the third round); the points before the one it was heading for are looked at too (it may have skipped the stretch it is on). A point it rejoined at and was stuck at again is not the pick for kRejoinBan.
// Then it walks the trail (leaps included) for kForceTrailFor whatever the mode rules say.
bool CNpcHostage::TryRejoin( float now, int placeIdx, const Vector &me, const char *why )
{
	using namespace tf_hostage_follow;
	const int cnt = m_trail.Count();
	if( cnt < 2 || m_bAir || m_turnState == TurnState::Waiting )
		return false;
	if( placeIdx >= cnt )
		placeIdx = cnt - 1;
	const float reach = RejoinReach( m_stuckRound );
	int lo = m_trailIdx - kRejoinBack;
	if( lo < 0 )
		lo = 0;
	int tests = 0;
	for( int k = placeIdx; k >= lo && tests < kRejoinMaxTests; k-- )
	{
		const TrailPoint &tp = m_trail.At( k );
		const Vector kp = PV( tp );
		if( !RejoinEligible(( kp - me ).Length(), ( kp - me ).Length2D(), kp.z - me.z, ( tp.flags & kTrailAir ) != 0, RejoinBanned( k, m_rejoinIdx, now, m_rejoinBanUntil ), reach, tf_hostage_rules::kMaxDrop, tf_hostage_rules::kMaxJumpRise + 2.0f ))
			continue;
		tests++;
		if( !StraightClear( kp, true ))
			continue;
		ALERT( at_console, "TFHOSTAGE rejoin ent=%d why=%s round=%d idx=%d->%d of %d flat=%.0f dz=%+.0f at=(%.0f %.0f %.0f) to=(%.0f %.0f %.0f) tests=%d\n", entindex(), why, m_stuckRound, m_trailIdx, k, cnt, ( kp - me ).Length2D(), kp.z - me.z, me.x, me.y, me.z, kp.x, kp.y, kp.z, tests );
		m_trailIdx = k;
		m_rejoinIdx = k;
		m_rejoinBanUntil = now + kRejoinBan;
		m_forceTrailUntil = now + kForceTrailFor;
		m_directVetoUntil = now + 4.0f;
		m_graphAheadUntil = 0.0f;
		m_fsRejoin++;
		return true;
	}
	ALERT( at_console, "TFHOSTAGE rejoin ent=%d why=%s round=%d none tests=%d at=(%.0f %.0f %.0f) idx=%d of %d\n", entindex(), why, m_stuckRound, tests, me.x, me.y, me.z, m_trailIdx, cnt );
	return false;
}

// walks toward its place at `speed` along the trail (or straight to the place point): the budget of this think (speed x dt) is spent point by point, so the spacing of the points never caps the pace
void CNpcHostage::DriveTrail( float now, float dt, float speed, int placeIdx, bool direct )
{
	if( speed < 1.0f )
		return;
	tf_npc_move::Agent a = MoveAgent();
	a.stanceSpeed = speed;
	m_followSpeed = speed;
	const Vector start = GetAbsOrigin();
	if( m_bAir )
	{
		if( FBitSet( pev->flags, FL_ONGROUND ))
			m_bAir = 0;		// it landed
		else
		{
			tf_npc_move::AirSteer( a, PV( m_trail.At( direct ? placeIdx : m_trailIdx )));		// a step off a ledge: it steers to the landing in the air
			m_trailMovedAt = now;
			m_trailRun = 1;
			return;
		}
	}
	float budget = speed * dt;
	for( int guard = 0; guard < 8 && budget > 1.0f; guard++ )
	{
		const Vector tgt = PV( m_trail.At( direct ? placeIdx : m_trailIdx ));
		Vector d = tgt - GetAbsOrigin();
		d.z = 0.0f;
		const float dist = d.Length();
		if( dist < 6.0f )
		{
			if( !direct && m_trailIdx < placeIdx )
			{
				m_trailIdx++;
				continue;
			}
			break;
		}
		const float stepLen = fminf( budget, dist );
		const Vector before = GetAbsOrigin();
		const bool moved = tf_npc_move::WalkToward( a, tgt, stepLen / speed );
		const float got = ( GetAbsOrigin() - before ).Length2D();
		budget -= got > 0.5f ? got : stepLen;
		if( !moved || got < stepLen * 0.5f )
		{
			if( fabsf( tgt.z - before.z ) >= 18.0f && TrailLeap( tgt ))
				m_trailMovedAt = now;	// the walk stopped at an edge or a step and the trail goes down or up: it steps off or hops
			break;
		}
	}
	m_trailRun = tf_hostage_follow::RunGait( speed ) ? 1 : 0;
	if(( GetAbsOrigin() - start ).Length2D() > 1.0f )
		m_trailMovedAt = now;
}

void CNpcHostage::TrailGait( void )
{
	if( !m_bFollowing || gpGlobals->time - m_trailMovedAt >= 0.25f || m_followSpeed < 1.0f )
		return;
	if( m_flGroundSpeed > 1.0f )
	{
		const float rate = m_followSpeed / m_flGroundSpeed;
		pev->framerate = rate < 0.2f ? 0.2f : ( rate > 4.0f ? 4.0f : rate );
	}
	else
		pev->framerate = 1.0f;
}

void CNpcHostage::ServiceStrict( float now, CBaseEntity *l, const Vector &lf, const Vector &me )
{
	using namespace tf_hostage_follow;
	const float dt = m_followDt;
	const int cnt = m_trail.Count();
	// while he moves it keeps 0.3 m closer than the place it stands at (the catch-up runs behind a pace only 15 % above his: this is the margin that keeps the file at its place at a start and a corner)
	const float slot = SlotDistance( FileOrderNow()) - ( m_leaderSpeed > kMovingSpeed ? kSlotTolerance : 0.0f );
	if( cnt < 1 )
	{
		m_followMode = Mode::Graph;
		GraphMoveStrict( now, l, lf, me, lf, tf_speed::kBaseMaxSpeed );
		return;
	}
	if( m_trailIdx >= cnt )
		m_trailIdx = cnt - 1;
	if( m_trailIdx < 0 )
		m_trailIdx = 0;
	const float headGap = ( PV( m_trail.At( cnt - 1 )) - lf ).Length();
	int placeIdx = m_trail.PointBehindHead( fmaxf( 0.0f, slot - headGap ));
	if( placeIdx < 0 )
		placeIdx = cnt - 1;
	// the slack of the place point: it is the oldest point within the slot, so its trail distance to him is at most the slot (0 to 16 u less)
	// (a trail shorter than its place, a follow that has just begun or a leader moved far: the oldest point is its place, and it is as far from it as it is from the slot)
	float baseSlack = m_trail.LengthFromPoint( placeIdx ) + headGap - slot;
	if( baseSlack < -kTrailSpacing )
		baseSlack = -kTrailSpacing;
	// a trail that loops back on itself (he turned, he is boxed in): its place is never inside his own body, the nearest point behind him that is 48 u or more from him
	while( placeIdx > 0 && ( PV( m_trail.At( placeIdx )) - lf ).Length2D() < 48.0f )
		placeIdx--;
	const Vector place = PV( m_trail.At( placeIdx ));
	const bool leaderMoving = m_leaderSpeed > kMovingSpeed;
	// it has passed the points it came to
	while( m_trailIdx < placeIdx && ( PV( m_trail.At( m_trailIdx )) - me ).Length2D() < 24.0f && fabsf( m_trail.At( m_trailIdx ).pos[2] - me.z ) < 40.0f )
		m_trailIdx++;
	// a jump or a ledge: the points in the air are not walked to, the landing is (a drop it steps off, a step it hops onto: TrailLeap)
	while( !m_bAir && m_trailIdx < placeIdx && ( m_trail.At( m_trailIdx ).flags & kTrailAir ))
		m_trailIdx++;
	if( m_trailIdx > placeIdx )
		m_trailIdx = placeIdx;
	// P15ct.10: the forced trail walk of a rejoin ends where it was meant to: at the point it rejoined at (it has passed it), not at whatever the air skipping jumps to (a fall of more than 210 u is not a trail walk)
	if( now < m_forceTrailUntil && m_rejoinIdx >= 0 && m_trailIdx > m_rejoinIdx )
		m_forceTrailUntil = 0.0f;
	// the excess against its place (the trail point `slot` behind him): standing at it is the same whatever trail point it was heading for
	const float excessPlace = ( place - me ).Length() + baseSlack;
	float excess = excessPlace;
	ModeIn in;
	in.leaderMoving = leaderMoving;
	in.directClear = in.onTrail = false;
	in.nextSegmentWalkable = true;
	in.trailCut = cnt < 2;
	bool direct = false;
	if( excessPlace <= kSlotTolerance && !leaderMoving )
		m_trailIdx = placeIdx;		// it stands at its place: the trail it walks on starts here
	else
	{
		const Vector dp = place - me;
		if( now >= m_directVetoUntil && dp.Length2D() <= kDirectReach && fabsf( dp.z ) <= kDirectRise + 0.75f * dp.Length2D() && StraightClear( place ))
		{
			in.directClear = direct = true;
			m_trailIdx = placeIdx;		// the straight walk skips the points between: the trail it walks on starts at its place
		}
		else
		{
			// it may cut straight to a later point of the trail within 3 m (at most 4 tries a think, nearest the place first)
			int tries = 0;
			for( int k = placeIdx; k > m_trailIdx && tries < 4; k-- )
			{
				const Vector kp = PV( m_trail.At( k ));
				if(( kp - me ).Length2D() > kShortcutReach || kp.z - me.z > tf_hostage_rules::kMaxJumpRise + 2.0f || me.z - kp.z > tf_hostage_rules::kMaxDrop )
					continue;		// within 3 m, at most a hop up or a drop down (TrailLeap)
				tries++;
				if( StraightClear( kp, true ))
				{
					m_trailIdx = k;
					break;
				}
			}
			const Vector tp = PV( m_trail.At( m_trailIdx ));
			in.onTrail = ( tp - me ).Length2D() <= kShortcutReach && tp.z - me.z <= tf_hostage_rules::kMaxJumpRise + 2.0f && me.z - tp.z <= tf_hostage_rules::kMaxDrop && ( ( tp - me ).Length2D() < 24.0f || StraightClear( tp, true ));
			in.nextSegmentWalkable = !m_trail.SegmentFlagged( m_trailIdx, placeIdx < m_trailIdx + 12 ? placeIdx : m_trailIdx + 12, kTrailLadder | kTrailWater );
			excess = ( tp - me ).Length() + m_trail.LengthFromPoint( m_trailIdx ) - m_trail.LengthFromPoint( placeIdx ) + baseSlack;
		}
	}
	in.excess = excess;
	Mode mode = DecideMode( in );
	if( mode != Mode::Stand && now < m_graphAheadUntil )
		mode = Mode::Graph;		// the recovery ladder: the graph to a point 3 m further on
	if( mode != Mode::Stand && now < m_forceTrailUntil && cnt >= 2 && !m_trail.SegmentFlagged( m_trailIdx, placeIdx, kTrailLadder | kTrailWater ))
	{
		mode = Mode::Trail;		// P15ct.10: it has just rejoined the trail at a point the straight walk reaches: it walks the trail, leaps included, whatever the mode rules say
		direct = false;
	}
	m_followMode = mode;
	// the stuck ladder (H102)
	// the ladder runs while he moves (it must keep up) or while it is more than 1 m short of its place (the followers crowding his standing place never leave it for the graph)
	// (the graph found no route to it: a link a hostage may not take lies between, it waits there and the no-route rules of the route walk apply: the recovery ladder never hops it across)
	const bool noRoute = mode == Mode::Graph && now - m_lastPathFail <= kPathFailMemory;
	// (P15ct.10: a hostage within the tolerance of its place is where it should be, however he shuffles: no ladder for a stall that is none)
	const bool shouldMove = mode != Mode::Stand && (( leaderMoving && excess > kSlotTolerance ) || excess > kUnitsPerMeter ) && !Blinded() && !noRoute;
	// progress: it moved 16 u, and (while he stands) it came 16 u nearer to its place along the trail: a hostage that wiggles in front of a body is not making progress
	const float trailLeft = ( PV( m_trail.At( m_trailIdx )) - me ).Length() + m_trail.LengthFromPoint( m_trailIdx );
	// behind its place while he moves it must get somewhere (2.5 x the stall progress in a second: a hostage that wiggles in a pocket, a ramp, a rail, never counts)
	const float needMoved = leaderMoving && excess > kSlotTolerance ? 2.5f * kStallProgress : kStallProgress;
	const bool movedEnough = ( me - m_progressPos ).Length() >= needMoved && ( leaderMoving || trailLeft <= m_progressD - 8.0f || m_progressD <= 0.0f );
	if( !shouldMove || movedEnough )
	{
		m_progressAt = now;
		m_progressPos = me;
		m_progressD = trailLeft;
		m_recoverLogged = 0;
		if( movedEnough )
			m_stuckRound = 0;		// P15ct.10: it got somewhere: the next stall starts the ladder again
	}
	const Recover rec = shouldMove ? RecoverStep( now - m_progressAt ) : Recover::None;
	if( (int)rec > m_recoverLogged )
	{
		m_recoverLogged = (int)rec;
		if( rec == Recover::Slide )
		{
			m_fsStalls++;
			if( mode == Mode::Direct && m_stuckRound == 0 )
				m_directVetoUntil = now + 4.0f;		// the straight walk looked clear and was not: the trail or the graph until it is past
		}
		m_fsRecover[(int)rec]++;
		// what stands in front of it (toward the leader): the class of the thing, how far, how high its top is above the feet
		char ahead[120] = "free";
		{
			Vector toL = lf - me;
			toL.z = 0.0f;
			if( toL.Length() > 1.0f )
			{
				toL = toL.Normalize();
				TraceResult tr;
				TRACE_MONSTER_HULL( edict(), me + Vector( 0, 0, 2 ), me + Vector( 0, 0, 2 ) + toL * 40.0f, ignore_monsters, edict(), &tr );
				if( tr.flFraction < 1.0f )
				{
					TraceResult top;
					const Vector hp = tr.vecEndPos + toL * 20.0f;
					UTIL_TraceLine( hp + Vector( 0, 0, 120 ), hp - Vector( 0, 0, 40 ), ignore_monsters, ignore_glass, edict(), &top );
					snprintf( ahead, sizeof( ahead ), "%s at %.0f u, top %+.0f u", tr.pHit ? STRING( tr.pHit->v.classname ) : "-", tr.flFraction * 40.0f, top.flFraction < 1.0f ? top.vecEndPos.z - ( me.z - 36.0f ) : 99.0f );
				}
			}
		}
		ALERT( at_console, "TFHOSTAGE stuck ent=%d leader=%d mode=%s step=%s for=%.1fs excess=%.1fm at=(%.0f %.0f %.0f) ahead=[%s]\n", entindex(), l->entindex(), ModeName( mode ), RecoverName( rec ), now - m_progressAt, excess / kUnitsPerMeter, me.x, me.y, me.z, ahead );
		if( rec == Recover::GraphAhead )
		{
			// P15ct.10: stuck in the graph mode for 2 s: the route walk goes nowhere (off the graph beside a ledge, a shelf above the way the rescuer took): back to the trail first, the graph 3 m on only when no trail point can be walked to
			// (only in the first round of a stall: the graph to a point 3 m on steers a route walk back to the trail point it heads for, so the later rounds, which the old ladder never had, leave a route walk that is
			// getting past a crate or a door alone and only try the rejoin: cs_office `lead`)
			if( mode == Mode::Graph && TryRejoin( now, placeIdx, me, "graph" ))
			{
				mode = m_followMode = Mode::Trail;
				direct = false;
			}
			else if( m_stuckRound == 0 )
			{
				m_graphAheadUntil = now + 2.5f;
				m_directVetoUntil = now + 4.0f;
				mode = m_followMode = Mode::Graph;
			}
		}
		else if( rec == Recover::Hop )
		{
			// the last rung: the hop toward the rescuer (he is near and on its floor), else back to the trail; whatever happens the ladder starts again at once with the next round (it never stops on its last rung)
			m_nextHop = 0.0f;
			if( tf_npc_spawner::DebugLevel() >= 1 )
				ProbeStuck( lf );
			const bool acted = ( m_stuckRound == 0 && HopToward( lf, now )) || TryRejoin( now, placeIdx, me, "hop" );
			m_stuckRound++;
			m_progressAt = now;
			m_progressPos = me;
			m_recoverLogged = 0;
			if( acted )
				return;
		}
	}
	if( tf_npc_spawner::DebugLevel() >= 2 && now >= m_nextTrack )
	{
		m_nextTrack = now + 1.0f;
		ALERT( at_console, "TFHOSTAGE trail ent=%d mode=%s excess=%.1fm speed=%.0f leader-speed=%.0f order=%d idx=%d/%d place=%d me=(%.0f %.0f %.0f) idxpt=(%.0f %.0f %.0f) placept=(%.0f %.0f %.0f) leader=(%.0f %.0f %.0f) clearplace=%d why=%d hit=[%s] ontrail=%d walkable=%d cut=%d veto=%d ahead=%d\n", entindex(), ModeName( mode ), excess / kUnitsPerMeter, m_followSpeed, m_leaderSpeed, FileOrderNow(), m_trailIdx, cnt, placeIdx,
			me.x, me.y, me.z, m_trail.At( m_trailIdx ).pos[0], m_trail.At( m_trailIdx ).pos[1], m_trail.At( m_trailIdx ).pos[2], place.x, place.y, place.z, lf.x, lf.y, lf.z, in.directClear ? 1 : 0, g_scWhy, g_scHit, in.onTrail ? 1 : 0, in.nextSegmentWalkable ? 1 : 0, in.trailCut ? 1 : 0, now < m_directVetoUntil ? 1 : 0, now < m_graphAheadUntil ? 1 : 0 );
	}
	if( mode == Mode::Stand )
	{
		m_followSpeed = 0.0f;
		m_trailDuck = 0;
		if( m_curMove != tf_hostage_rules::FollowMove::Stand )
			MoveTo( tf_hostage_rules::FollowMove::Stand, me );
		EndTurn();
		if(( lf - me ).Length2D() > 24.0f && ( lf - me ).Length() <= tf_hostage_rules::kFollowFar )
			FaceTowards( lf );
		return;
	}
	const float speed = FollowSpeed( m_leaderSpeed, excess, m_bDucked != 0 );
	if( mode != Mode::Graph )
		m_graphSince = -1.0f;
	if( mode == Mode::Graph )
	{
		if( m_graphSince < 0.0f )
			m_graphSince = now;
		// the first 0.6 s of the graph fallback it keeps walking its trail (a route search and its first steps are a pause the rescuer's pace does not wait for); a stretch it cannot walk (a ladder, water) goes to the graph at once
		if( now - m_graphSince < 0.6f && cnt >= 2 && !m_bAir && !m_trail.SegmentFlagged( m_trailIdx, placeIdx, kTrailLadder | kTrailWater ) && now >= m_graphAheadUntil )
		{
			if( m_curMove != tf_hostage_rules::FollowMove::Stand )
				MoveTo( tf_hostage_rules::FollowMove::Stand, me );
			EndTurn();
			m_trailDuck = m_trail.SegmentFlagged( m_trailIdx, placeIdx, kTrailDucked ) ? 1 : 0;
			DriveTrail( now, dt, speed, placeIdx, false );
			return;
		}
		// the rejoin point: its place, or the first point after a stretch it cannot walk (a ladder, water); 3 m further on while the recovery ladder runs
		Vector goal = place;
		int gi = placeIdx;
		if( now < m_graphAheadUntil )
		{
			gi = m_trailIdx;
			const float base = m_trail.LengthFromPoint( m_trailIdx );
			while( gi + 1 < cnt && base - m_trail.LengthFromPoint( gi ) < kGraphAhead )
				gi++;
			goal = PV( m_trail.At( gi ));
		}
		else if( m_trail.SegmentFlagged( m_trailIdx, placeIdx, kTrailLadder | kTrailWater ))
		{
			int e = m_trailIdx;
			while( e < cnt && !( m_trail.At( e ).flags & ( kTrailLadder | kTrailWater )))
				e++;
			while( e < cnt && ( m_trail.At( e ).flags & ( kTrailLadder | kTrailWater | kTrailAir )))
				e++;
			goal = e < cnt ? PV( m_trail.At( e )) : lf;
		}
		m_trailDuck = 0;
		GraphMoveStrict( now, l, lf, me, goal, speed );
		return;
	}
	// Direct or Trail: it walks itself, no route
	if( m_curMove != tf_hostage_rules::FollowMove::Stand )
		MoveTo( tf_hostage_rules::FollowMove::Stand, me );
	EndTurn();
	m_noRouteSince = -1.0f;
	int duckTo = direct ? placeIdx : ( m_trailIdx + 3 < placeIdx ? m_trailIdx + 3 : placeIdx );
	m_trailDuck = m_trail.SegmentFlagged( m_trailIdx, duckTo, kTrailDucked ) ? 1 : 0;
	if( rec == Recover::Slide && !direct && m_trailIdx + 3 < cnt && m_stuckRound == 0 )
		m_trailIdx = m_trailIdx + 3 <= placeIdx ? m_trailIdx + 3 : m_trailIdx;	// the slide: aim a little further on, from another angle
	DriveTrail( now, dt, speed, placeIdx, direct );
}

// the graph fallback: today's route walk to a goal on or ahead of the trail (the rejoin point), with the narrow-link queue, the body blocks and the no-route hop
void CNpcHostage::GraphMoveStrict( float now, CBaseEntity *l, const Vector &lf, const Vector &me, const Vector &goal, float speed )
{
	using namespace tf_hostage_rules;
	if( now < m_blockWaitUntil )
	{
		MoveTo( FollowMove::Stand, me );		// H43: a body that is not in its file blocks it and there is no better way: it waits a second, then tries again
		return;
	}
	const Vector toGoal = goal - me;
	const float flat = toGoal.Length2D();
	const float dist = ( lf - me ).Length();
	const bool hasPath = now - m_lastPathFail > kPathFailMemory;
	if( hasPath || flat <= 24.0f )
		m_noRouteSince = -1.0f;
	else if( m_noRouteSince < 0.0f )
		m_noRouteSince = now;
	m_catchUp = speed > tf_speed::kBaseMaxSpeed ? 1 : 0;
	m_followSpeed = speed;
	FollowMove mv = ( flat <= 24.0f && fabsf( toGoal.z ) <= 40.0f ) ? FollowMove::Stand : ( !hasPath ? FollowMove::Wait : ( tf_hostage_follow::RunGait( speed ) ? FollowMove::Run : FollowMove::Walk ));
	if( mv == FollowMove::Wait && NoRouteHop( NoRouteFor( now ), dist ) && now >= m_nextHop && now >= m_sideUntil )
	{
		m_nextHop = now + kHopGap;
		if( !HopToward( lf, now ))
		{
			CBaseEntity *b = BodyInTheWay( lf );
			if( b && b != l && NoRouteFor( now ) >= kYieldAfter )
				ResolveBlock( b, now, NoRouteFor( now ));
		}
	}
	if( mv != m_lastFollow )
		ALERT( at_aiconsole, "TFHOSTAGE follow-step ent=%d dist=%.1fm move=%s->%s path=%d goal=(%.0f %.0f %.0f)\n", entindex(), dist / kInchesPerMeter, FollowMoveName( m_lastFollow ), FollowMoveName( mv ), hasPath ? 1 : 0, goal.x, goal.y, goal.z );
	m_lastFollow = mv;
	if( mv == FollowMove::Stand || mv == FollowMove::Wait )
	{
		EndTurn();
		MoveTo( FollowMove::Stand, me );
		if( mv == FollowMove::Wait )
		{
			m_nWait++;
			if( now - m_noPathLogged > 10.0f )
			{
				m_noPathLogged = now;
				ALERT( at_console, "TFHOSTAGE wait ent=%d leader=%d why=no-route dist=%.1fm goal=(%.0f %.0f %.0f) at=(%.0f %.0f %.0f)\n", entindex(), l->entindex(), dist / kInchesPerMeter, goal.x, goal.y, goal.z, me.x, me.y, me.z );
			}
		}
		if( dist <= kFollowFar && dist > 24.0f )
			FaceTowards( lf );
		return;
	}
	if( WaitForTurn( now ))
		return;		// P15cm.7d (H51): its turn at a narrow link has not come
	MoveTo( mv, goal, true );
}
