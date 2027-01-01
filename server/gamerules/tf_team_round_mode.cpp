/*
tf_team_round_mode.cpp - Tactical Force P15az.7: the round machinery of the team-round modes (see tf_team_round_mode.h)
Moved unchanged from CBombDefuseMode (tf_mode.cpp, P15f to P15ax.3), with the bomb parts behind the hooks.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "tf_killcam_server.h"
#include "tf_killcam.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "tf_team_round_mode.h"
#include "tf_teams.h"
#include "gamerules.h"
#include "weapons.h"
#include <math.h>
#include <string.h>
#include "tf_round_rules.h"
#include "tf_mission_result.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_team.h"
#include "tf_locked_server.h"
#include "tf_ghost_server.h"
#include "bot/tf_bot_ghost_server.h"

extern cvar_t mp_roundtime_cvar, mp_freezetime_cvar, tf_rounds_target_cvar, mp_round_restart_delay_cvar;	// tf_mode.cpp (P15f round settings)
extern void respawn( CBaseEntity *pClient, BOOL fCopyCorpse );

static bool g_roundFrozen = false;

CTeamRoundModeBase::CTeamRoundModeBase()
{
	g_roundFrozen = false;
}

CTeamRoundModeBase::~CTeamRoundModeBase()
{
	g_roundFrozen = false;
}

bool CTeamRoundModeBase::Frozen( void )
{
	return g_roundFrozen;
}

bool CTeamRoundModeBase::FPlayerCanRespawn( CBasePlayer *pl, bool defaultAnswer )
{
	return m_phase == Phase::Idle ? defaultAnswer : false;
}

bool CTeamRoundModeBase::WeaponBanned( const CBasePlayer *pl, int weaponId ) const
{
	return tf_ghost_server::WeaponBanned( pl, weaponId );	// P15cf.6 (D6.3): false outside a Ghost match and for the Special Force
}

bool CTeamRoundModeBase::SkipSpawnLoadout( CBasePlayer *pl )
{
	return pl && pl == m_keepFor && FBitSet( pl->pev->flags, FL_FAKECLIENT );
}

void CTeamRoundModeBase::ClientDisconnected( CBasePlayer *pl )
{
	if( !pl )
		return;
	if( pl->entindex() > 0 && pl->entindex() < 33 )
		m_inRound[pl->entindex()] = false;
	CTeamModeBase::ClientDisconnected( pl );
}

void CTeamRoundModeBase::EndRoundDev( void )
{
	// P15ax.3 test aid: tf_dev_round_restart [rebel|sf|draw] ends the round with that winner (default draw)
	Winner w = Winner::Draw;
	if( CMD_ARGC() > 1 && FStrEq( CMD_ARGV( 1 ), "rebel" ))
		w = Winner::Rebel;
	else if( CMD_ARGC() > 1 && FStrEq( CMD_ARGV( 1 ), "sf" ))
		w = Winner::SpecialForce;
	tf_round_rules::Decision d = { w, tf_round_rules::Why::None };
	EndRound( d, "dev" );
}

tf_round_rules::Counts CTeamRoundModeBase::CountRound( void )
{
	tf_round_rules::Counts c = {};
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !m_inRound[i] )
			continue;
		const bool alive = p->IsAlive() ? true : false;
		if( p->m_tfTeam == Team::Rebel )
		{
			c.rebels++;
			( alive ? c.rebelsAlive : c.rebelsDead )++;
		}
		else if( p->m_tfTeam == Team::SpecialForce )
		{
			c.sf++;
			( alive ? c.sfAlive : c.sfDead )++;
		}
	}
	return c;
}

void CTeamRoundModeBase::RoundThink( void )
{
	const float now = gpGlobals->time;
	const int onTeams = PlayersOnTeams();
	switch( m_phase )
	{
	case Phase::Idle:
		if( onTeams > 0 )
			StartRound();
		break;
	case Phase::Freeze:
		if( onTeams == 0 )
			GoIdle();
		else if( now >= m_phaseEnd )
			GoLive();
		break;
	case Phase::Live:
	{
		if( onTeams == 0 )
		{
			GoIdle();
			break;
		}
		NoteSpectators();
		HandleJoiners();
		if( m_phase == Phase::Live )
			OnRoundTick();
		const tf_round_rules::Decision d = DecideRound( CountRound(), now >= m_liveEnd );
		if( d.winner != Winner::None )
			EndRound( d, tf_round_rules::WhyName( d.why ));
		break;
	}
	case Phase::Ended:
		if( now < m_phaseEnd || m_matchOver )
			break;
		if( const tf_round_rules::MatchEnd me = tf_round_rules::CheckMatch( m_score[(int)Team::Rebel], m_score[(int)Team::SpecialForce], m_round, m_target ); me.over )
		{
			m_matchOver = true;
			SendMission( nullptr, tf_mission_result::Result::None );	// P15h
			ALERT( at_console, "TFROUND match end rounds=%d score=%d-%d target=%d winner=%s why=%s\n", m_round, m_score[(int)Team::Rebel], m_score[(int)Team::SpecialForce], m_target,
				tf_round_rules::WinnerName( me.winner ), tf_round_rules::MatchWhyName( me.why ));
			tf_locked_server::RequestMatchEnd( MatchKind() );	// the intermission, then a random map of the same kind
		}
		else if( onTeams > 0 )
			StartRound();
		else
			GoIdle();
		break;
	}
}

bool CTeamRoundModeBase::JoinsLateRound( float secondsIntoLive ) const
{
	return tf_round_rules::CanLateSpawn( secondsIntoLive );
}

void CTeamRoundModeBase::CheckRoundNow( void )
{
	if( m_phase != Phase::Live )
		return;
	const tf_round_rules::Decision d = DecideRound( CountRound(), gpGlobals->time >= m_liveEnd );
	if( d.winner != Winner::None )
		EndRound( d, tf_round_rules::WhyName( d.why ));
}

void CTeamRoundModeBase::GoIdle( void )
{
	m_phase = Phase::Idle;
	g_roundFrozen = false;
	ALERT( at_console, "TFROUND idle (no player on a team)\n" );
	SendMission( nullptr, tf_mission_result::Result::None );	// P15h: the image goes
	SendRound( nullptr );
}

// freeze 0 goes straight to Live; the clock starts here
void CTeamRoundModeBase::GoLive( void )
{
	m_phase = Phase::Live;
	g_roundFrozen = false;
	m_liveStart = gpGlobals->time;
	for( int i = 0; i < 33; i++ )
		m_spectated[i] = false;	// P15cv.4: a spectator before the round goes Live is not held back; one after it is
	m_liveEnd = m_liveStart + tf_round_rules::RoundMinutes( mp_roundtime_cvar.value, tf_game_mode::DefaultRoundMinutes( Kind())) * 60.0f;
	ALERT( at_console, "TFROUND live round=%d clock=%.0f t=%.1f\n", m_round, m_liveEnd - m_liveStart, gpGlobals->time );
	SendMission( nullptr, tf_mission_result::Result::None );	// P15h: the plugin's Round_Start: the image of the last round goes
	SendRound( nullptr );
	OnRoundLive();
}

// P15cv.4 (Q14, H134): a human who is team-less at any time after the round went Live is remembered; if he is put on a team later he waits for the next round (hostage rescue only)
void CTeamRoundModeBase::NoteSpectators( void )
{
	if( !SpectatorWaitsForNextRound())
		return;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || FBitSet( p->pev->flags, FL_FAKECLIENT ) || p->m_tfTeam != Team::Unassigned || m_spectated[i] )
			continue;
		m_spectated[i] = true;
		ALERT( at_console, "TFROUND spectator player=%d into=%.1f (he will not join this round)\n", i, gpGlobals->time - m_liveStart );
	}
}

// a player put on a team since the last frame: in the first 20 s of a Live round he is in, later he waits for the next round
void CTeamRoundModeBase::HandleJoiners( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		if( !m_joined[i] )
			continue;
		m_joined[i] = false;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == Team::Unassigned )
			continue;
		const float into = gpGlobals->time - m_liveStart;
		const bool spectated = SpectatorWaitsForNextRound() && m_spectated[i];
		if( tf_round_rules::MaySpawnLate( spectated, JoinsLateRound( into )))
		{
			m_inRound[i] = true;
			ALERT( at_console, "TFROUND late-join player=%d into=%.1f spawn=1\n", i, into );
			continue;
		}
		// P15ce.1: the second human of a round played by one human (with or without bots) restarts it instead of waiting for the clock; the restart takes every other joiner in
		const tf_round_rules::JoinFacts facts = { !FBitSet( p->pev->flags, FL_FAKECLIENT ), into, m_phase == Phase::Live, HumansInRound( i ) };
		if( !spectated && tf_round_rules::RestartForJoiner( facts ))
		{
			VoidRound( i );
			return;
		}
		m_inRound[i] = false;
		ALERT( at_console, "TFROUND late-join player=%d into=%.1f spawn=0 (%s)\n", i, into, spectated ? "was a spectator in this round: waits for the next round" : "waits for the next round" );
		if( p->IsAlive())
		{
			const float frags = p->pev->frags;
			const int deaths = p->m_iDeaths;
			p->pev->health = 0;
			p->Killed( p->pev, GIB_NEVER );
			p->pev->frags = frags;		// waiting is not a suicide
			p->m_iDeaths = deaths;
		}
	}
}

// P15ce.1: humans taking part in the round (a bot never counts), the player exceptIndex left out
int CTeamRoundModeBase::HumansInRound( int exceptIndex ) const
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		if( i == exceptIndex || !m_inRound[i] )
			continue;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->m_tfTeam != Team::Unassigned && !FBitSet( p->pev->flags, FL_FAKECLIENT ))
			n++;
	}
	return n;
}

// P15ce.1: the round is called off, not decided: no winner, no score, no mission image, no kill cam, no bot-team experience; the round number is given back so the next
// StartRound reuses it (the match target counts only played rounds). The Ended branch of RoundThink starts the new round when the delay is over, which respawns everybody on a team.
void CTeamRoundModeBase::VoidRound( int joiner )
{
	const float into = gpGlobals->time - m_liveStart;
	ALERT( at_console, "TFROUND void why=joiner player=%d humans=%d into=%.1f round=%d\n", joiner, HumansInRound( joiner ) + 1, into, m_round );
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		m_joined[i] = false;	// the restart takes every waiting joiner in
	m_phase = Phase::Ended;
	g_roundFrozen = false;
	m_winner = Winner::None;
	if( m_round > 0 )
		m_round--;
	m_phaseEnd = gpGlobals->time + tf_round_rules::kVoidRestartDelay;
	UTIL_ClientPrintAll( HUD_PRINTCENTER, "Game commencing" );
	SendRound( nullptr );
}

// P15bb.4: where a player died, for the experience of the bot team split (humans count: the team lost them there)
void CTeamRoundModeBase::PlayerKilled( CBasePlayer *victim, entvars_t *killer, entvars_t *inflictor )
{
	if( victim )
		tf_bot_team::OnPlayerKilled( (int)victim->m_tfTeam, victim->pev->origin );
	if( victim )
		tf_bot_team::NoteDeath( victim );
	// P15cl.3: a Special Force player killed by a ghost is a sign of a ghost near for the bots around (probe gap and probe points)
	if( victim && tf_ghost_server::MatchOn() && victim->m_tfTeam == tf_teams::Team::SpecialForce )
	{
		CBaseEntity *k = killer ? CBaseEntity::Instance( killer ) : nullptr;
		if( k && k->IsPlayer() && tf_ghost_server::IsGhost( (CBasePlayer *)k ))
			tf_ghost_bot::OnSfKilledByGhost( victim->pev->origin, gpGlobals->time );
	}
}

// R2: one place for the end of a round. A win or a loss shows the P15h mission-result image; a draw shows "Round draw" (the human's text, no image).
void CTeamRoundModeBase::EndRound( const tf_round_rules::Decision &d, const char *whyName )
{
	m_phase = Phase::Ended;
	g_roundFrozen = false;
	m_winner = d.winner;
	m_phaseEnd = gpGlobals->time + tf_round_rules::ClampRestartDelay( mp_round_restart_delay_cvar.value );
	tf_killcam_server::OnRoundEnd( (int)d.why, gpGlobals->time );	// P15ca.14: the kill that ends the round is replayed to every human
	if( tf_killcam_server::FinalHoldUntil() > 0.0f )
	{
		m_phaseEnd = tf_killcam::RestartAt( m_phaseEnd, tf_killcam_server::FinalHoldUntil());
		ALERT( at_console, "TFROUND restart-wait final=%.1f\n", m_phaseEnd - gpGlobals->time );
	}
	if( d.winner == Winner::Rebel )
		m_score[(int)Team::Rebel]++;
	else if( d.winner == Winner::SpecialForce )
		m_score[(int)Team::SpecialForce]++;
	if( d.winner == Winner::Draw )
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "Round draw" );
	OnRoundEnded( d );
	tf_bot_team::OnRoundEnd( d );		// P15bb.4: the experience of the bot team split
	ALERT( at_console, "TFROUND end winner=%s why=%s round=%d score=%d-%d t=%.1f\n", tf_round_rules::WinnerName( d.winner ), whyName, m_round,
		m_score[(int)Team::Rebel], m_score[(int)Team::SpecialForce], gpGlobals->time - m_liveStart );
	SendRound( nullptr );
#ifdef TF_DEV_TESTS
	m_endStart = gpGlobals->time;
#endif
	SendMissionResults( m_round, d.winner );
}

// a BOT survivor keeps his weapons, magazines and reserve ammo (Q-F3); the rest of the spawn is the ordinary one.
// P15aq.1 (NQ-5): a human survivor is the plain respawn: tf_loadout_server::PlayerSpawn strips him and gives his loadout
void CTeamRoundModeBase::RespawnSurvivor( CBasePlayer *p )
{
	if( !FBitSet( p->pev->flags, FL_FAKECLIENT ) || !KeepsCarried( p ))
	{
		respawn( p, FALSE );
		return;
	}
	int ammo[MAX_AMMO_SLOTS];
	memcpy( ammo, p->m_rgAmmo, sizeof( ammo ));
	CBasePlayerItem *active = p->m_pActiveItem;
	m_keepFor = p;
	respawn( p, FALSE );
	m_keepFor = nullptr;
	memcpy( p->m_rgAmmo, ammo, sizeof( ammo ));
	if( active && p->m_pActiveItem == active )
	{
		active->Deploy();
		active->UpdateItemInfo();
	}
}

// P15ax.3: best of N: the target of this match (5, 7, 9, 11 or 13; anything else uses 9 and is logged)
void CTeamRoundModeBase::LatchTarget( void )
{
	bool valid = false;
	m_target = tf_round_rules::RoundTarget( tf_rounds_target_cvar.string, valid );
	if( valid )
		ALERT( at_console, "TFROUND target=%d\n", m_target );
	else
		ALERT( at_console, "TFROUND target invalid=\"%s\" used=%d\n", tf_rounds_target_cvar.string ? tf_rounds_target_cvar.string : "", m_target );
}

// the 8th byte of TFRound carries N (N rides in the byte; no HUD text since P15ce.2)
int CTeamRoundModeBase::KillLimitByte( void ) const
{
	if( m_target > 0 )
		return m_target;
	bool valid = false;
	return tf_round_rules::RoundTarget( tf_rounds_target_cvar.string, valid );
}

float CTeamRoundModeBase::FreezeSeconds( void ) const
{
	return tf_round_rules::ClampFreeze( mp_freezetime_cvar.value );
}

// R3: the restart: clean up, bring every player on a team back, count the round
void CTeamRoundModeBase::StartRound( void )
{
	if( m_round == 0 )
		LatchTarget();	// P15ax.3: the round target is read once, when the match starts
	m_round++;
	m_winner = Winner::None;
	OnRoundReset();
	m_matchOver = false;
	g_roundFrozen = false;

	int boxes, armouries, bodies;
	const int bombs = OnRoundCleanup();
	CleanUpMapCommon( boxes, armouries, bodies );
	ALERT( at_console, "TFROUND restart removed bombs=%d boxes=%d armouries=%d bodies=%d\n", bombs, boxes, armouries, bodies );

	OnRoundPrepare();	// P15ba.2: the VIP is picked before any respawn, so the ordinary spawn gives him the model and the start

	tf_bot_manager::RoundStartBegin();		// P15o-D: the respawns below leave the bots' primary to OnRoundStart
	tf_loadout_server::SetSpawnReason( "round", m_round );	// P15aq.1: every human is re-equipped (strip, then his loadout) before the C4 is handed out
	CBasePlayer *rebels[32];
	int nRebels = 0;
	int nPlayers = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		m_joined[i] = false;
		m_inRound[i] = false;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || p->m_tfTeam == Team::Unassigned )
			continue;
		OnRoundPlayer( p );
		if( p->IsAlive())
			RespawnSurvivor( p );
		else
			RespawnDead( p );
		m_inRound[i] = true;
		nPlayers++;
		if( p->m_tfTeam == Team::Rebel && nRebels < 32 )
			rebels[nRebels++] = p;
	}

	tf_loadout_server::SetSpawnReason( "spawn", 0 );
	OnRoundSpawned( rebels, nRebels );

	tf_bot_manager::OnRoundStart();		// P15o-D: after the respawns and the C4 give: a new primary for every living bot
	OnRoundBegun();
	int nAlive = 0;	// P15cg.5: the players living after every respawn: a spawn kills nobody, so alive == players
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && m_inRound[i] && p->IsAlive())
			nAlive++;
	}
	ALERT( at_console, "TFROUND start round=%d players=%d rebels=%d alive=%d t=%.1f\n", m_round, nPlayers, nRebels, nAlive, gpGlobals->time );

	const float freeze = FreezeSeconds();
	if( freeze > 0.0f )
	{
		m_phase = Phase::Freeze;
#ifdef TF_DEV_TESTS
		m_freezeStart = gpGlobals->time;
#endif
		m_phaseEnd = gpGlobals->time + freeze;
		g_roundFrozen = true;
		SendRound( nullptr );
	}
	else
		GoLive();
}
