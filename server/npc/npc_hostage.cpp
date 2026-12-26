/*
npc_hostage.cpp - Tactical Force P15cm.1 / P15cm.2: CNpcHostage, the hostage of a hostage rescue round (see npc_hostage.h)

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
#include "tf_damage_bits.h"
#include "tf_damage_kind.h"
#include "tf_teams.h"
#include "player.h"
#include "weapons.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

BEGIN_DATADESC( CNpcHostage )
	DEFINE_FIELD( m_hLeader, FIELD_EHANDLE ),
	DEFINE_FIELD( m_bRescued, FIELD_INTEGER ),
	DEFINE_FIELD( m_bDying, FIELD_INTEGER ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( hostage_entity, CNpcHostage );

#ifdef TF_DEV_TESTS
bool CNpcHostage::s_devIgnoreHost = false;
#endif

namespace
{
const Vector kHostageMins( -10.0f, -10.0f, 0.0f ), kHostageMaxs( 10.0f, 10.0f, 62.0f );	// the Counter-Strike hostage hull, the origin at the feet
constexpr float kYieldTime = 3.0f, kRebelScare = 2.0f, kFlinchTime = 0.6f, kSenseGap = 0.1f;
constexpr float kRad2Deg = 180.0f / 3.14159265f;

// which voice files exist on disk (a missing file is silence, never an error): checked before PRECACHE_SOUND, once per map load
constexpr int kMaxGroups = 16, kMaxFiles = 16;
bool g_voiceHave[kMaxGroups][kMaxFiles];
bool g_voiceChecked = false;
unsigned g_missingSeqLogged = 0;	// one bit per Seq role: the log line of a role the model lacks is printed once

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

// the engine loads the animation file of a sequence group from <model dir>/<model name>NN.mdl and stops the game when it is missing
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
	bool ok = true;
	for( int g = 1; g < hdr->numseqgroups; g++ )
	{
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
		for( int a = 0; const char *name = tf_hostage_rules::SeqName( (Seq)r, a ); a++ )
			if(( m_seqIdx[r] = LookupSequence( name )) >= 0 )
				break;
		if( m_seqIdx[r] < 0 && !( g_missingSeqLogged & ( 1u << r )))
		{
			g_missingSeqLogged |= 1u << r;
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

bool CNpcHostage::Say( tf_hostage_rules::Voice v )
{
	const float now = gpGlobals->time;
	if( !tf_hostage_rules::VoiceAllowed( now, m_lastVoice, v == tf_hostage_rules::Voice::Death ))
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
	// the model of the hostage: the mapper's "model" key when the file exists, else the one of its characteristic (tf_hostage_rules::ModelFor)
	const char *want = pev->model ? STRING( pev->model ) : "";
	const char *model = ( want[0] && tf_npc_spawner::ModelPresent( want )) ? want : tf_hostage_rules::ModelFor( m_trait );
	PRECACHE_MODEL( (char *)model );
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
	rec.skin = pev->skin;
	rec.body = pev->body;
	if( pev->model )
	{
		strncpy( rec.model, STRING( pev->model ), sizeof( rec.model ) - 1 );
		if( rec.model[0] == '*' )
			rec.model[0] = 0;	// a brush model is never a hostage model
	}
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

	if( rec.model[0] && !tf_npc_spawner::ModelPresent( rec.model ))
		rec.model[0] = 0;
	pev->model = rec.model[0] ? MAKE_STRING( rec.model ) : 0;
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
	if( m_ability == 0 )
		m_ability = DefaultAbilities();
	m_flTfLastContact = gpGlobals->time;
	if( !AnchorWasSet())
		SetAnchor( GetAbsOrigin());
	if( pev->body < 0 )	// a monster_scientist replaced by a hostage keeps its body key: -1 is a random one of the four scientists
		pev->body = !strcmp( m_szModelInUse, tf_hostage_rules::kScientistModel ) ? RANDOM_LONG( 1, 4 ) : 0;
	SetBodygroup( 0, pev->body );	// the mapper's body (hostage.mdl: the sub-model) and skin stay as set
	MonsterInit();

	if( !( pev->flags & FL_KILLME ) && tf_map_filter::LoadingMapEntities())
	{
		tf_hostage_server::NoteMapHostage( rec );
	}
	if( !( pev->flags & FL_KILLME ))
		ALERT( at_aiconsole, "TFHOSTAGE spawn ent=%d origin=(%.0f %.0f %.0f) model=%s trait=%s\n", entindex(), pev->origin.x, pev->origin.y, pev->origin.z, m_szModelInUse, tf_hostage_rules::TraitName( m_trait ));
}

Schedule_t *CNpcHostage::GetSchedule( void )
{
	if( pev->deadflag != DEAD_NO || m_MonsterState == MONSTERSTATE_DEAD || m_MonsterState == MONSTERSTATE_SCRIPT )
		return BaseClass::GetSchedule();
	return GetScheduleOfType( SCHED_IDLE_STAND );
}

Schedule_t *CNpcHostage::CombatSchedule( CBaseEntity *pEnemy )
{
	return GetScheduleOfType( SCHED_IDLE_STAND );
}

void CNpcHostage::SetLeader( CBaseEntity *leader )
{
	m_hLeader = leader;
}

void CNpcHostage::Killed( entvars_t *pevAttacker, int iGib )
{
	const bool first = !HasMemory( bits_MEMORY_KILLED );
	m_bDying = 1;
	if( first )
		Say( tf_hostage_rules::Voice::Death );	// H7: a death line is always allowed
	BaseClass::Killed( pevAttacker, iGib );
	if( !first || m_bRescued )
		return;
	m_hLeader = nullptr;
	CBaseEntity *attacker = FNullEnt( pevAttacker ) ? nullptr : CBaseEntity::Instance( pevAttacker );
	if( g_pGameRules && g_pGameRules->Mode())
		g_pGameRules->Mode()->OnHostageKilled( this, attacker );
}

void CNpcHostage::Rescue( void )
{
	if( m_bRescued || pev->deadflag != DEAD_NO )
		return;
	m_bRescued = 1;
	CBaseEntity *leader = m_hLeader;
	CBasePlayer *player = leader && leader->IsPlayer() ? (CBasePlayer *)leader : nullptr;
	m_hLeader = nullptr;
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
	ApplyPose( gpGlobals->time );	// after the base think: the idle schedule may have picked its own sequence
	CBaseEntity *leader = m_hLeader;
	if( !leader )
		return;
	if( !leader->IsAlive())
	{
		m_hLeader = nullptr;
		return;
	}
#ifdef TF_DEV_TESTS
	if( m_bDevFollow )
	{
		// the shell's straight-line follow (test build only): 16 u steps at the player's run speed toward the leader, stopping 64 u from him
		Vector to = leader->GetAbsOrigin() - GetAbsOrigin();
		to.z = 0.0f;
		const float d = to.Length();
		if( d > 64.0f )
		{
			MakeIdealYaw( leader->GetAbsOrigin());
			ChangeYaw( pev->yaw_speed );
			UTIL_MoveToOrigin( ENT( pev ), Vector( leader->GetAbsOrigin().x, leader->GetAbsOrigin().y, GetAbsOrigin().z ), 14.0f, MOVE_NORMAL );
		}
	}
#endif
	if( gpGlobals->time < m_flTfNextRescueCheck )
		return;
	m_flTfNextRescueCheck = gpGlobals->time + 0.1f;
	if( tf_hostage_server::InRescueZone( GetAbsOrigin()) || tf_hostage_server::InRescueZone(( pev->absmin + pev->absmax ) * 0.5f ))
		Rescue();
}

int CNpcHostage::ObjectCaps( void )
{
	return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE;	// P15cm.3 gives it a Use: calling it, following, staying
}

float CNpcHostage::WantedSpeed( bool run ) const
{
	return run ? tf_speed::kBaseMaxSpeed : tf_speed::kMinMaxSpeed;	// a hostage moves at a man's run / walk (P15cm.3 uses it; it never moves on its own)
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
	State s = State::Idle;
	if( now < m_blindUntil )
		s = State::Blinded;
	else if( m_aimScared || now < m_rebelScaredUntil )
		s = State::Scared;
	else if( now < m_yieldUntil )
		s = State::Yielding;
	SetState( s );
}

void CNpcHostage::SenseTick( float now )
{
	using namespace tf_hostage_rules;
	const Vector myEye = pev->origin + pev->view_ofs;
	const Vector myCentre = ( pev->absmin + pev->absmax ) * 0.5f;
	const float maxCheck = kSeeRange > kAimRange ? kSeeRange : kAimRange;
	bool scaredByAim = false;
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
		if( StepAim( m_aim[i], aimed, now ))
			scaredByAim = true;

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
}

void CNpcHostage::PlayRole( tf_hostage_rules::Seq role )
{
	int idx = m_seqIdx[(int)role];
	if( idx < 0 )
		idx = m_seqIdx[(int)tf_hostage_rules::Seq::Idle];	// a role the model lacks: the next named alternative was tried at spawn, now the idle
	m_curRole = (int)role;
	if( idx < 0 )
		return;
	pev->sequence = idx;
	pev->frame = 0;
	ResetSequenceInfo();
}

void CNpcHostage::ApplyPose( float now )
{
	using tf_hostage_rules::Seq;
	Seq want = Seq::Idle;
	bool restarts = true;	// a sequence that does not loop starts again when it ends (the fear, the blinded rubbing of the eyes)
	if( m_state == State::Blinded )
		want = Seq::Blinded;
	else if( now < m_flinchUntil )
	{
		want = Seq::Flinch;
		restarts = false;
	}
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
	const int idx = m_seqIdx[(int)want] >= 0 ? m_seqIdx[(int)want] : m_seqIdx[(int)Seq::Idle];
	if( m_curRole != (int)want || pev->sequence != idx || ( restarts && m_fSequenceFinished ))
		PlayRole( want );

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
		Say( Voice::Pain );
	}
	return took;
}
