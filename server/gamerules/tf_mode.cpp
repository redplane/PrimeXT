/*
tf_mode.cpp - Tactical Force P15b: game mode strategies (see tf_mode.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "user_messages.h"
#include "tf_mode.h"
#include "tf_teams.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "entities/tf_planted_c4.h"
#include "tf_map_reset.h"
#include "entities/armoury_entity.h"
#include <math.h>
#include <string.h>
#include "tf_round_rules.h"
#include "tf_mission_result.h"
#include "bot/tf_bot_manager.h"

extern DLL_GLOBAL BOOL g_fGameOver;
extern void respawn( CBaseEntity *pClient, BOOL fCopyCorpse );

cvar_t tf_mode_cvar = { "tf_mode", "", FCVAR_SERVER };	// "" = by map prefix; classic | de (see TACTICAL_FORCE.md "Game modes (P15b)")

void ITfGameMode::InitHUD( CBasePlayer *pl )
{
	// the client reads this to filter the radar bomb sites (and, from P15c, the scoreboard)
	MESSAGE_BEGIN( MSG_ONE, gmsgTFMode, NULL, pl->edict() );
		WRITE_BYTE( (int)Kind() );
	MESSAGE_END();
}

class CClassicMode : public ITfGameMode
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::Classic; }
	const char *GetGameDescription() const override { return "Tactical Force"; }
	// P15c: there are no teams here; the command says so instead of "Unknown command" (single-player always, and multiplayer classic maps)
	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override
	{
		if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
			return false;
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: only in team modes\n" );
		return true;
	}
};

// P15f round settings (design 4; the CS names, the TFM values)
cvar_t mp_roundtime_cvar = { "mp_roundtime", "2.5", FCVAR_SERVER };		// minutes, clamped 1..9
cvar_t mp_freezetime_cvar = { "mp_freezetime", "0", FCVAR_SERVER };		// seconds, clamped 0..60
cvar_t mp_maxrounds_cvar = { "mp_maxrounds", "9", FCVAR_SERVER };		// 0 = no limit
cvar_t mp_round_restart_delay_cvar = { "mp_round_restart_delay", "5", FCVAR_SERVER };	// seconds, clamped 1..15

static bool g_roundFrozen = false;
class CBombDefuseMode;
static CBombDefuseMode *g_activeMode = nullptr;

cvar_t mp_friendlyfire_cvar = { "mp_friendlyfire", "0", FCVAR_SERVER };	// P15c Q-C3: 0 = teammates do not hurt each other (the CS default)

static bool g_sasInstalled = false;
static bool g_sasMissingLogged = false;

using tf_teams::Team;

static Team TeamOfEntity( CBaseEntity *e )
{
	if( e && e->IsPlayer() )
		return ((CBasePlayer *)e)->m_tfTeam;
	return Team::Unassigned;
}

static const char *TeamLogName( Team t )
{
	return t == Team::Rebel ? "rebel" : ( t == Team::SpecialForce ? "sf" : "none" );
}

// P15c: bomb defuse has two teams, Rebel and Special Force (D1 to D8 of the design). The mode keeps no player list: it counts the players by scanning the clients.
// P15d to P15f fill the remaining hooks.
class CBombDefuseMode : public ITfGameMode
{
	using Phase = tf_round_rules::Phase;
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::BombDefuse; }
	const char *GetGameDescription() const override { return "Tactical Force - Bomb Defuse"; }
	bool KeepsBombSites() const override { return true; }

	// P15o phase C: the public mission facts (the round clock and the bomb clock every HUD shows; never a bomb position)
	void GetMissionFacts( tf_bot::MissionFacts &out ) const override
	{
		out.hasMission = true;
		out.round = m_round;
		out.phase = m_phase == Phase::Freeze ? tf_bot::Phase::Freeze : ( m_phase == Phase::Live ? tf_bot::Phase::Live : ( m_phase == Phase::Ended ? tf_bot::Phase::Ended : tf_bot::Phase::Idle ));
		out.roundLeft = m_phase == Phase::Live ? ( m_liveEnd > gpGlobals->time ? m_liveEnd - gpGlobals->time : 0.0f ) : 0.0f;
		out.bombState = m_bombState;
		CPlantedC4 *b = tf_bomb::Planted();
		out.bombLeft = ( m_bombState == tf_bomb::StatePlanted && b ) ? b->SecondsLeft() : 0.0f;
	}
	bool HasTeams() const override { return true; }

	CBombDefuseMode()
	{
		tf_bomb::ResetMap();	// the radius, the planted bomb and the visibility answers start fresh with every map
		g_roundFrozen = false;
		g_activeMode = this;
	}

	~CBombDefuseMode() override
	{
		if( g_activeMode == this )
			g_activeMode = nullptr;
		g_roundFrozen = false;
	}

	static CBombDefuseMode *Active( void ) { return g_activeMode; }

	// P15e (design 3.1 S5): the bomb sites of the map
	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// P15j: the entities the round restart puts back
		int brush = 0, point = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "func_bomb_target" )) != nullptr )
			brush++;
		while(( e = UTIL_FindEntityByClassname( e, "info_bomb_target" )) != nullptr )
			point++;
		if( brush + point == 0 )
			ALERT( at_console, "TFBOMB map has no bomb target\n" );
		else
			ALERT( at_console, "TFBOMB sites=%d kind=%s radius=%d timer=%d\n", brush > 0 ? brush : point, brush > 0 ? "brush" : "point", tf_bomb::BombRadius(), tf_bomb::C4Timer());
	}

	// P15e (design 3.5) sends the state; P15f (R1) turns the three events into round ends: Think evaluates tf_round_rules::Decide every frame, so the
	// explosion (the flag is set after the blast killed people, in the same frame) always beats an extermination. After the round ended the events change nothing.
	void OnBombPlanted( CBasePlayer *planter, CBaseEntity *site ) override
	{
		if( m_phase == Phase::Ended )
		{
			ALERT( at_console, "TFMODE bomb planted after the round end\n" );
			return;
		}
		m_bombState = tf_bomb::StatePlanted;
		tf_bomb::SendState( nullptr, m_bombState );
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "The bomb has been planted!" );
		ALERT( at_console, "TFMODE bomb planted planter=%d\n", planter ? planter->entindex() : 0 );
	}

	void OnBombDefused( CBasePlayer *defuser ) override
	{
		if( m_phase == Phase::Ended )
		{
			ALERT( at_console, "TFMODE bomb defused after the round end\n" );
			return;
		}
		m_bombState = tf_bomb::StateDefused;
		m_bombDefused = true;
		tf_bomb::SendState( nullptr, m_bombState );
		// P15j (human): no round-end text; the mission-result image says who won
		ALERT( at_console, "TFMODE bomb defused defuser=%d\n", defuser ? defuser->entindex() : 0 );
	}

	void OnBombExploded() override
	{
		if( m_phase == Phase::Ended )
		{
			ALERT( at_console, "TFMODE bomb exploded after the round end\n" );
			return;
		}
		m_bombState = tf_bomb::StateExploded;
		m_bombExploded = true;
		tf_bomb::SendState( nullptr, m_bombState );
		ALERT( at_console, "TFMODE bomb exploded\n" );
	}

	int GetTeamIndex( const char *teamName ) override
	{
		const Team t = tf_teams::FromDisplayName( teamName );
		return t == Team::Unassigned ? -1 : (int)t - 1;
	}

	const char *PlayerModelKey( CBasePlayer *pl ) const override
	{
		return ( pl && pl->m_tfTeam == Team::SpecialForce && g_sasInstalled ) ? tf_teams::ModelKey( Team::SpecialForce ) : nullptr;
	}

	const char *PlayerModelPath( CBasePlayer *pl ) const override
	{
		return ( pl && pl->m_tfTeam == Team::SpecialForce && g_sasInstalled ) ? tf_teams::ModelPath( Team::SpecialForce ) : nullptr;
	}

	void AssignTeam( CBasePlayer *pl ) override
	{
		if( !pl || pl->m_tfTeam != Team::Unassigned )
			return;
		int counts[3] = { 0, 0, 0 };
		CountTeams( pl, counts );
		ApplyTeam( pl, tf_teams::AutoAssign( counts[1], counts[2] ), "auto", false );
		if( pl->entindex() > 0 && pl->entindex() < 33 )
			m_joined[pl->entindex()] = true;	// P15f: a late joiner is looked at in the next Think
	}

	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override
	{
		if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
			return false;
		Team want = Team::Unassigned;
		bool autoPick = false;
		if( !tf_teams::FromJoinArg( CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : nullptr, want, autoPick ))
		{
			ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: use 0 (auto), 1 (Rebel) or 2 (Special Force)\n" );
			return true;
		}
		return RequestTeam( pl, autoPick ? 0 : (int)want, "command" );
	}

	// P15o: the body of jointeam, shared with the bots (arg 0 auto, 1 Rebel, 2 Special Force; the Team enum values). A "bot" request is silent.
	bool RequestTeam( CBasePlayer *pl, int arg, const char *why ) override
	{
		if( !pl )
			return false;
		const bool quiet = why && !strcmp( why, "bot" );
		Team want = arg == 1 ? Team::Rebel : ( arg == 2 ? Team::SpecialForce : Team::Unassigned );
		if( arg == 0 || want == Team::Unassigned )
		{
			int counts[3] = { 0, 0, 0 };
			CountTeams( pl, counts );
			want = tf_teams::AutoAssign( counts[1], counts[2] );
		}
		if( want == pl->m_tfTeam )
		{
			if( !quiet )
				ClientPrint( pl->pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "jointeam: already on %s\n", tf_teams::DisplayName( want )));
			return true;
		}
		const bool first = pl->m_tfTeam == Team::Unassigned;
		const bool alive = pl->IsAlive();
		const float frags = pl->pev->frags;
		const int deaths = pl->m_iDeaths;
		if( alive )
		{
			pl->pev->health = 0;
			pl->Killed( pl->pev, GIB_NEVER );
			pl->pev->frags = frags;		// a team change is not a suicide: no frag or death change
			pl->m_iDeaths = deaths;
		}
		ApplyTeam( pl, want, why ? why : "command", alive );
		if( first && !alive && pl->entindex() > 0 && pl->entindex() < 33 )
			m_joined[pl->entindex()] = true;	// like AssignTeam: a late joiner is looked at in the next Think
		return true;
	}

	void InitHUD( CBasePlayer *pl ) override
	{
		ITfGameMode::InitHUD( pl );
		SendAllTeamInfo( pl );
		SendTeamInfo( pl, nullptr );
		if( m_bombState != tf_bomb::StateNone )
			tf_bomb::SendState( pl, m_bombState );	// P15e: a late joiner learns the bomb state (no position)
		SendRound( pl );	// P15f: the phase, the clock and the team wins
	}

	void Think() override
	{
		tf_bomb_vis::Update();	// P15e: who may know the bomb (every 0.1 s)
#ifdef TF_DEV_TESTS
		DevPump();	// also in the intermission after the match end
#endif
		if( !g_fGameOver )
			RoundThink();	// P15f
		if( gpGlobals->time < m_nextTeamInfo )
			return;
		m_nextTeamInfo = gpGlobals->time + 3.0f;	// a client that did not know a name yet when TeamInfo arrived gets it again
		SendAllTeamInfo( nullptr );
	}

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		if( !pl )
			return;
		tf_bomb::PlantAbort( pl, "disconnected" );
		if( pl->entindex() > 0 && pl->entindex() < 33 )
			m_inRound[pl->entindex()] = m_joined[pl->entindex()] = false;
		pl->m_tfTeam = Team::Unassigned;
		pl->m_szTeamName[0] = 0;
		pl->pev->team = 0;
	}

	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override
	{
		if( !pl || pl->m_tfTeam == Team::Unassigned )
			return false;
		const Team team = pl->m_tfTeam;
		const Team other = team == Team::Rebel ? Team::SpecialForce : Team::Rebel;
		spot = PickSpot( pl, team, tf_teams::SpawnClass( team ));
		if( !spot )
		{
			spot = PickSpot( pl, team, tf_teams::SpawnClass( other ));
			if( spot && !m_fallbackLogged[(int)team] )
			{
				m_fallbackLogged[(int)team] = true;
				ALERT( at_console, "TFTEAM spawn fallback team=%s class=%s\n", TeamLogName( team ), tf_teams::SpawnClass( other ));
			}
		}
		if( spot )
			ALERT( at_aiconsole, "TFTEAM spawn player=%d team=%s class=%s origin=(%.0f %.0f %.0f)\n", pl->entindex(), TeamLogName( team ), STRING( spot->pev->classname ),
				spot->GetAbsOrigin().x, spot->GetAbsOrigin().y, spot->GetAbsOrigin().z );
		return spot != nullptr;
	}

	int PlayerRelationship( CBaseEntity *pl, CBaseEntity *target, int defaultAnswer ) override
	{
		if( !pl || !target || !pl->IsPlayer() || !target->IsPlayer() )
			return defaultAnswer;
		return tf_teams::SameTeam( TeamOfEntity( pl ), TeamOfEntity( target )) ? GR_TEAMMATE : GR_NOTTEAMMATE;
	}

	bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) override
	{
		if( !defaultAnswer || !attacker || !attacker->IsPlayer() || tf_bomb::BlastInProgress())
			return defaultAnswer;	// world, falls, trigger_hurt, NPCs and the bomb blast (CS: it hurts everyone) are not team damage
		const bool can = tf_teams::CanDamage( TeamOfEntity( attacker ), pl ? pl->m_tfTeam : Team::Unassigned, mp_friendlyfire_cvar.value != 0.0f, attacker == pl );
		if( !can )
			ALERT( at_aiconsole, "TFTEAM damage blocked attacker=%d victim=%d (teammates, mp_friendlyfire 0)\n", attacker->entindex(), pl ? pl->entindex() : 0 );
		return can;
	}

	// P15d (design D3): only a Rebel carries the C4; a Special Force touch on a dropped C4 does nothing (no message, CS)
	bool CanHavePlayerItem( CBasePlayer *pl, CBasePlayerItem *item, bool defaultAnswer ) override
	{
		if( !defaultAnswer || !item || !item->TF_IsBomb() )
			return defaultAnswer;
		const bool can = pl && tf_teams::CanCarryC4( pl->m_tfTeam );
		if( !can )
		{
			static float s_nextLog = 0.0f;	// a refused C4 is touched every frame: log once a second
			if( gpGlobals->time >= s_nextLog )
			{
				s_nextLog = gpGlobals->time + 1.0f;
				ALERT( at_aiconsole, "TFC4 pickup refused: player=%d team=%s (only a Rebel carries the C4)\n", pl ? pl->entindex() : 0, pl ? TeamLogName( pl->m_tfTeam ) : "none" );
			}
		}
		return can;
	}

	// ---- P15f: the rounds (design 3.1, 3.2) ----
	// A player who died waits for the next round; one who joins in the first 20 s of a round spawns at once (a later joiner is put to wait at once).
	bool FPlayerCanRespawn( CBasePlayer *pl, bool defaultAnswer ) override
	{
		return m_phase == Phase::Idle ? defaultAnswer : false;
	}

	bool SkipSpawnLoadout( CBasePlayer *pl ) override { return pl && pl == m_keepFor; }

#ifdef TF_DEV_TESTS
	// tf_dev_round_restart: end the round as a draw now (dev); tf_dev_round_time <s>: the round clock shows <s> seconds left (dev)
	void DevEndRound( void )
	{
		if( m_phase != Phase::Live && m_phase != Phase::Freeze )
			return;
		tf_round_rules::Decision d = { Winner::Draw, tf_round_rules::Why::None };
		EndRound( d, "dev" );
	}
	void DevSetClock( float seconds )
	{
		if( m_phase != Phase::Live )
			return;
		m_liveEnd = gpGlobals->time + ( seconds < 0.0f ? 0.0f : seconds );
		SendRound( nullptr );
	}
#endif

private:
	using Winner = tf_round_rules::Winner;

	Phase m_phase = Phase::Idle;
	float m_phaseEnd = 0.0f;	// the end of the freeze, or of the round-end delay
	float m_liveStart = 0.0f;
	float m_liveEnd = 0.0f;		// the round clock runs out
	int m_round = 0;		// the round that is running, or ran last
	int m_wins[3] = { 0, 0, 0 };	// by tf_teams::Team
	Winner m_winner = Winner::None;
	bool m_bombExploded = false;
	bool m_bombDefused = false;
	bool m_matchOver = false;
	bool m_inRound[33] = {};	// takes part in the round (alive, or died in it); a late joiner who waits is not
	bool m_joined[33] = {};		// was put on a team since the last check
	CBasePlayer *m_keepFor = nullptr;	// the survivor being respawned: no loadout top-up

#ifdef TF_DEV_TESTS
	// tf_dev_round_when <round> <freeze|live|ended> <seconds> <host|server> "<command>": a scripted run's steps, done in the order given, each <seconds> into the freeze / the
	// live part / the end of the given round (the round counts from 1; a step whose phase has gone by is dropped). "host" sends the command to player 1's client, "server" runs it.
	struct DevStep { int round; Phase phase; float delay; int target; char cmd[96]; };	// target: 0 server, 1 player 1 (host), 2 player 2 (P15h)
	DevStep m_steps[64] = {};
	int m_nSteps = 0, m_stepHead = 0;
	float m_endStart = 0.0f, m_freezeStart = 0.0f;

	void DevPump( void )
	{
		while( m_stepHead < m_nSteps )
		{
			const DevStep &s = m_steps[m_stepHead];
			if( m_round > s.round || ( m_round == s.round && (int)m_phase > (int)s.phase ))
			{
				ALERT( at_console, "TFROUND dev step missed round=%d cmd=%s\n", s.round, s.cmd );
				m_stepHead++;
				continue;
			}
			if( m_round != s.round || m_phase != s.phase )
				break;
			if( gpGlobals->time < ( s.phase == Phase::Ended ? m_endStart : ( s.phase == Phase::Freeze ? m_freezeStart : m_liveStart )) + s.delay )
				break;
			m_stepHead++;
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( s.target == 2 ? 2 : 1 );
			ALERT( at_console, "TFROUND dev step round=%d %s +%.1f %s: %s t=%.1f\n", s.round, s.phase == Phase::Ended ? "ended" : ( s.phase == Phase::Freeze ? "freeze" : "live" ), s.delay, s.target == 2 ? "p2" : ( s.target ? "host" : "server" ), s.cmd, gpGlobals->time );
			if( s.target )
			{
				if( p && p->IsPlayer())
					g_engfuncs.pfnClientCommand( p->edict(), UTIL_VarArgs( "%s\n", s.cmd ));
			}
			else
				SERVER_COMMAND( UTIL_VarArgs( "%s\n", s.cmd ));
		}
	}

public:
	bool DevAddStep( int round, Phase phase, float delay, int target, const char *cmd )
	{
		if( m_nSteps >= 64 || !cmd )
			return false;
		DevStep &s = m_steps[m_nSteps++];
		s.round = round;
		s.phase = phase;
		s.delay = delay;
		s.target = target;
		strncpy( s.cmd, cmd, sizeof( s.cmd ) - 1 );
		s.cmd[sizeof( s.cmd ) - 1] = 0;
		return true;
	}

private:
#endif

	int PlayersOnTeams( void )
	{
		int n = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->m_tfTeam != Team::Unassigned )
				n++;
		}
		return n;
	}

	tf_round_rules::Counts CountRound( void )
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

	void RoundThink( void )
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
			HandleJoiners();
			tf_round_rules::BombState b = { m_bombState == tf_bomb::StatePlanted, m_bombExploded, m_bombDefused };
			const tf_round_rules::Decision d = tf_round_rules::Decide( CountRound(), b, now >= m_liveEnd, true );
			if( d.winner != Winner::None )
				EndRound( d, tf_round_rules::WhyName( d.why ));
			break;
		}
		case Phase::Ended:
			if( now < m_phaseEnd || m_matchOver )
				break;
			if( tf_round_rules::MatchOver( m_round, tf_round_rules::ClampMaxRounds( mp_maxrounds_cvar.value )))
			{
				m_matchOver = true;
				SendMission( nullptr, tf_mission_result::Result::None );	// P15h
				ALERT( at_console, "TFROUND match end rounds=%d score=%d-%d\n", m_round, m_wins[(int)Team::Rebel], m_wins[(int)Team::SpecialForce] );
				if( g_pGameRules )
					g_pGameRules->EndMultiplayerGame();
			}
			else if( onTeams > 0 )
				StartRound();
			else
				GoIdle();
			break;
		}
	}

	void GoIdle( void )
	{
		m_phase = Phase::Idle;
		g_roundFrozen = false;
		ALERT( at_console, "TFROUND idle (no player on a team)\n" );
		SendMission( nullptr, tf_mission_result::Result::None );	// P15h: the image goes
		SendRound( nullptr );
	}

	// freeze 0 goes straight to Live; the clock starts here
	void GoLive( void )
	{
		m_phase = Phase::Live;
		g_roundFrozen = false;
		m_liveStart = gpGlobals->time;
		m_liveEnd = m_liveStart + tf_round_rules::ClampRoundTime( mp_roundtime_cvar.value ) * 60.0f;
		ALERT( at_console, "TFROUND live round=%d clock=%.0f t=%.1f\n", m_round, m_liveEnd - m_liveStart, gpGlobals->time );
		SendMission( nullptr, tf_mission_result::Result::None );	// P15h: the plugin's Round_Start: the image of the last round goes
		SendRound( nullptr );
	}

	// a player put on a team since the last frame: in the first 20 s of a Live round he is in, later he waits for the next round
	void HandleJoiners( void )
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
			if( tf_round_rules::CanLateSpawn( into ))
			{
				m_inRound[i] = true;
				ALERT( at_console, "TFROUND late-join player=%d into=%.1f spawn=1\n", i, into );
				continue;
			}
			m_inRound[i] = false;
			ALERT( at_console, "TFROUND late-join player=%d into=%.1f spawn=0 (waits for the next round)\n", i, into );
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

	// R2: one place for the end of a round. A win or a loss shows the P15h mission-result image (OnRoundEnded); a draw shows "Round draw" (the human's text, no image).
	void EndRound( const tf_round_rules::Decision &d, const char *whyName )
	{
		m_phase = Phase::Ended;
		g_roundFrozen = false;
		m_winner = d.winner;
		m_phaseEnd = gpGlobals->time + tf_round_rules::ClampRestartDelay( mp_round_restart_delay_cvar.value );
		if( d.winner == Winner::Rebel )
			m_wins[(int)Team::Rebel]++;
		else if( d.winner == Winner::SpecialForce )
			m_wins[(int)Team::SpecialForce]++;
		if( d.winner == Winner::Draw )
			UTIL_ClientPrintAll( HUD_PRINTCENTER, "Round draw" );
		if( m_bombState == tf_bomb::StatePlanted )
		{
			m_bombState = tf_bomb::StateNone;		// the icon of P15g goes away with the round
			tf_bomb::SendState( nullptr, m_bombState );
		}
		ALERT( at_console, "TFROUND end winner=%s why=%s round=%d score=%d-%d t=%.1f\n", tf_round_rules::WinnerName( d.winner ), whyName, m_round,
			m_wins[(int)Team::Rebel], m_wins[(int)Team::SpecialForce], gpGlobals->time - m_liveStart );
		SendRound( nullptr );
#ifdef TF_DEV_TESTS
		m_endStart = gpGlobals->time;
#endif
		OnRoundEnded( d );
	}

	// P15h M1: the mission-result image, decided per player as the human's TFM_MissionMessage plugin did: the winning team sees success, the losing team failed (dead
	// players included: the team decides, not the life), a player on no team nothing, bots nothing. A draw shows no image (the plugin's ROUND_DRAW file does not exist).
	void SendMission( CBasePlayer *to, tf_mission_result::Result r )
	{
		MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFMission, NULL, to ? to->edict() : NULL );
			WRITE_BYTE( (int)r );
		MESSAGE_END();
	}

	void OnRoundEnded( const tf_round_rules::Decision &d )
	{
		if( d.winner != Winner::Rebel && d.winner != Winner::SpecialForce )
			return;
		int success = 0, failed = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || ( p->pev->flags & FL_FAKECLIENT ))
				continue;
			const tf_mission_result::Result r = tf_mission_result::ResultFor( (int)p->m_tfTeam, (int)d.winner );
			if( r == tf_mission_result::Result::None )
				continue;
			SendMission( p, r );
			( r == tf_mission_result::Result::Success ? success : failed )++;
		}
		ALERT( at_console, "TFMISSION round=%d winner=%s success=%d failed=%d\n", m_round, tf_round_rules::WinnerName( d.winner ), success, failed );
	}

	void SendRound( CBasePlayer *to )
	{
		const float now = gpGlobals->time;
		float left = 0.0f;
		if( m_phase == Phase::Freeze || m_phase == Phase::Ended )
			left = m_phaseEnd - now;
		else if( m_phase == Phase::Live )
			left = m_liveEnd - now;
		left = left < 0.0f ? 0.0f : ( left > 32000.0f ? 32000.0f : left );
		MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFRound, NULL, to ? to->edict() : NULL );
			WRITE_BYTE( (int)m_phase );
			WRITE_SHORT( (int)ceilf( left - 0.01f ));	// 150.00002 must not read as 151
			WRITE_BYTE( m_round > 255 ? 255 : m_round );
			WRITE_BYTE( (int)m_winner );
			WRITE_BYTE( m_wins[(int)Team::Rebel] > 255 ? 255 : m_wins[(int)Team::Rebel] );
			WRITE_BYTE( m_wins[(int)Team::SpecialForce] > 255 ? 255 : m_wins[(int)Team::SpecialForce] );
		MESSAGE_END();
	}

	// R3: the map back to a fresh round (Q-F5): the planted bomb, the dropped weapons and the C4 on the floor go, the armouries come back, the corpses are hidden
	void CleanUpMap( int &bombs, int &boxes, int &armouries, int &bodies )
	{
		bombs = boxes = armouries = bodies = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "tf_planted_c4" )) != nullptr )
		{
			UTIL_Remove( e );
			bombs++;
		}
		tf_bomb::SetPlanted( nullptr );
		e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		{
			static_cast<CWeaponBox *>( e )->Kill();
			boxes++;
		}
		e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "weapon_c4" )) != nullptr )
		{
			if( e->pev->movetype == MOVETYPE_FOLLOW || ( e->pev->flags & FL_KILLME ))
				continue;	// carried (stripped from the carrier later), or already going
			UTIL_Remove( e );
			boxes++;
		}
		e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "armoury_entity" )) != nullptr )
			if( static_cast<CArmoury *>( e )->ResetForRound())
				armouries++;
		e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "bodyque" )) != nullptr )
		{
			e->pev->effects |= EF_NODRAW;	// the corpses of the last round
			bodies++;
		}
		tf_bomb_vis::Reset();

		// P15j: Counter-Strike CleanUpMap: breakables, doors, trains and buttons back at their start, gibs and grenades gone, decals and temporary entities cleared on the clients
		const tf_map_reset::Result mr = tf_map_reset::RestoreAll();
		int breakableTotal = 0;
		const int breakableLive = tf_map_reset::CountLive( breakableTotal, "func_breakable" );
		MESSAGE_BEGIN( MSG_ALL, gmsgTFMapReset );
		MESSAGE_END();
		ALERT( at_console, "TFMAPRESET records=%d restored=%d skipped=%d debris=%d breakables=%d/%d\n", mr.records, mr.restored, mr.skipped, mr.debris, breakableLive, breakableTotal );
	}

	// the C4 is taken from whoever still carries it (the next carrier is drawn again)
	static void StripC4( CBasePlayer *p )
	{
		for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		{
			for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
			{
				if( !it->TF_IsBomb())
					continue;
				if( g_pGameRules && p->m_pActiveItem == it )
					g_pGameRules->GetNextBestWeapon( p, it );
				p->RemovePlayerItem( it );
				it->Kill();
				return;
			}
		}
	}

	// a survivor keeps his weapons, magazines and reserve ammo (Q-F3); the rest of the spawn is the ordinary one
	void RespawnSurvivor( CBasePlayer *p )
	{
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

	// the dead get the USP loadout of every spawn (Q-F3)
	void RespawnDead( CBasePlayer *p )
	{
		p->RemoveAllItems( FALSE );	// a body that was not packed yet keeps nothing
		respawn( p, FALSE );
		p->pev->nextthink = -1;
	}

	// R3: the restart: clean up, bring every player on a team back, draw the C4, count the round
	void StartRound( void )
	{
		m_round++;
		m_winner = Winner::None;
		m_bombExploded = m_bombDefused = false;
		m_bombState = tf_bomb::StateNone;
		m_matchOver = false;
		g_roundFrozen = false;

		int bombs, boxes, armouries, bodies;
		CleanUpMap( bombs, boxes, armouries, bodies );
		ALERT( at_console, "TFROUND restart removed bombs=%d boxes=%d armouries=%d bodies=%d\n", bombs, boxes, armouries, bodies );

		tf_bot_manager::RoundStartBegin();		// P15o-D: the respawns below leave the bots' primary to OnRoundStart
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
			StripC4( p );
			tf_bomb::PlantAbort( p, "round restart" );
			tf_bomb::SendBar( p, 0 );
			if( p->IsAlive())
				RespawnSurvivor( p );
			else
				RespawnDead( p );
			m_inRound[i] = true;
			nPlayers++;
			if( p->m_tfTeam == Team::Rebel && nRebels < 32 )
				rebels[nRebels++] = p;
		}

		const int pick = tf_round_rules::PickC4Carrier( nRebels, (unsigned)RANDOM_LONG( 0, 0x7fffff ));
		if( pick >= 0 )
		{
			rebels[pick]->GiveNamedItem( "weapon_c4" );
			ALERT( at_console, "TFROUND give-c4 player=%d\n", rebels[pick]->entindex());
		}
		else
			ALERT( at_console, "TFROUND give-c4 player=none (no Rebel)\n" );

		tf_bot_manager::OnRoundStart();		// P15o-D: after the respawns and the C4 give: a new primary for every living bot
		tf_bomb::SendState( nullptr, tf_bomb::StateNone );
		ALERT( at_console, "TFROUND start round=%d players=%d rebels=%d t=%.1f\n", m_round, nPlayers, nRebels, gpGlobals->time );

		const float freeze = tf_round_rules::ClampFreeze( mp_freezetime_cvar.value );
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

private:
	float m_nextTeamInfo = 0.0f;
	int m_bombState = 0;	// P15e: tf_bomb::BombState, for the late joiner
	bool m_fallbackLogged[3] = { false, false, false };
	int m_cursor[3] = { 0, 0, 0 };

	// the players on each team, `except` not counted (it is being assigned)
	void CountTeams( CBasePlayer *except, int counts[3] )
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || p == except || !p->IsPlayer() )
				continue;
			const int t = (int)p->m_tfTeam;
			if( t >= 1 && t <= 2 )
				counts[t]++;
		}
	}

	// a free spot of the class, round-robin; null when the map has none. When every spot is occupied the next one is taken and the occupant killed (the classic telefrag rule)
	CBaseEntity *PickSpot( CBasePlayer *pl, Team team, const char *cls )
	{
		if( !cls )
			return nullptr;
		CBaseEntity *spots[64];
		int n = 0;
		CBaseEntity *e = nullptr;
		while( n < 64 && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
		{
			if( e->GetAbsOrigin() == g_vecZero )
				continue;
			spots[n++] = e;
		}
		if( n == 0 )
			return nullptr;
		const int start = m_cursor[(int)team] % n;
		for( int k = 0; k < n; k++ )
		{
			CBaseEntity *s = spots[( start + k ) % n];
			if( IsSpawnPointValid( pl, s ))
			{
				m_cursor[(int)team] = ( start + k + 1 ) % n;
				return s;
			}
		}
		CBaseEntity *s = spots[start];
		m_cursor[(int)team] = ( start + 1 ) % n;
		CBaseEntity *ent = nullptr;
		while(( ent = UTIL_FindEntityInSphere( ent, s->GetAbsOrigin(), 128 )) != nullptr )
			if( ent->IsPlayer() && ent != pl )
				ent->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 300, DMG_GENERIC );
		return s;
	}

	void ApplyTeam( CBasePlayer *pl, Team team, const char *reason, bool killed )
	{
		const Team from = pl->m_tfTeam;
		pl->m_tfTeam = team;
		strncpy( pl->m_szTeamName, tf_teams::DisplayName( team ), TEAM_NAME_LENGTH - 1 );
		pl->m_szTeamName[TEAM_NAME_LENGTH - 1] = 0;
		pl->pev->team = (int)team;
		if( from == Team::Unassigned )
			ALERT( at_console, "TFTEAM join player=%d team=%s reason=%s\n", pl->entindex(), TeamLogName( team ), reason );
		else
			ALERT( at_console, "TFTEAM change player=%d from=%s to=%s reason=%s killed=%d\n", pl->entindex(), TeamLogName( from ), TeamLogName( team ), reason, killed ? 1 : 0 );
		SendTeamInfo( pl, nullptr );
		MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
			WRITE_BYTE( pl->entindex() );
			WRITE_SHORT( (int)pl->pev->frags );
			WRITE_SHORT( pl->m_iDeaths );
			WRITE_SHORT( 0 );
			WRITE_SHORT( GetTeamIndex( pl->m_szTeamName ) + 1 );
		MESSAGE_END();
	}

	// TeamInfo( index, name ) of one player: to `to` only, or to everybody when `to` is null
	static void SendTeamInfo( CBasePlayer *p, CBasePlayer *to )
	{
		if( !p )
			return;
		MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTeamInfo, NULL, to ? to->edict() : NULL );
			WRITE_BYTE( p->entindex() );
			WRITE_STRING( p->m_szTeamName );
		MESSAGE_END();
	}

	// every assigned player's TeamInfo, to `to` (a new client), or to everybody when `to` is null
	static void SendAllTeamInfo( CBasePlayer *to )
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->m_tfTeam != Team::Unassigned )
				SendTeamInfo( p, to );
		}
	}
};

namespace tf_mode
{
ITfGameMode *Create( tf_game_mode::Mode m )
{
	if( m == tf_game_mode::Mode::BombDefuse )
		return new CBombDefuseMode;
	return new CClassicMode;
}

ITfGameMode *Active( void )
{
	return g_pGameRules ? g_pGameRules->Mode() : nullptr;
}

bool RoundFrozen( void )
{
	return g_roundFrozen;
}

#ifdef TF_DEV_TESTS
// tf_dev_breakables: logs the intact func_breakable count (P15j evidence: before, after the explosion, after the restart)
static void Cmd_Breakables_f( void )
{
	int total = 0;
	const int live = tf_map_reset::CountLive( total, "func_breakable" );
	ALERT( at_console, "TFMAPRESET count func_breakable=%d/%d t=%.1f\n", live, total, gpGlobals->time );
}

static void Cmd_RoundRestart_f( void )
{
	if( CBombDefuseMode *m = CBombDefuseMode::Active())
		m->DevEndRound();
	else
		ALERT( at_console, "tf_dev_round_restart: the game mode is not bomb defuse\n" );
}

static void Cmd_RoundWhen_f( void )
{
	CBombDefuseMode *m = CBombDefuseMode::Active();
	if( !m || CMD_ARGC() < 6 )
	{
		ALERT( at_console, "usage: tf_dev_round_when <round> <freeze|live|ended> <seconds> <host|p2|server> <command> (bomb defuse only)\n" );
		return;
	}
	const char *ph = CMD_ARGV( 2 );
	m->DevAddStep( atoi( CMD_ARGV( 1 )), FStrEq( ph, "ended" ) ? tf_round_rules::Phase::Ended : ( FStrEq( ph, "freeze" ) ? tf_round_rules::Phase::Freeze : tf_round_rules::Phase::Live ), (float)atof( CMD_ARGV( 3 )), FStrEq( CMD_ARGV( 4 ), "p2" ) ? 2 : ( FStrEq( CMD_ARGV( 4 ), "host" ) ? 1 : 0 ), CMD_ARGV( 5 ));
}

static void Cmd_RoundTime_f( void )
{
	if( CBombDefuseMode *m = CBombDefuseMode::Active())
		m->DevSetClock( (float)atof( CMD_ARGV( 1 )));
	else
		ALERT( at_console, "tf_dev_round_time: the game mode is not bomb defuse\n" );
}

// tf_test_round: the armoury reset of a round restart (needs player 1 in the game): a taken armoury comes back, a slid one goes home, a removed one stays removed
static void Cmd_TestRound_f( void )
{
	int passed = 0, failed = 0;
	auto check = [&]( bool ok, const char *name ) { ( ok ? passed : failed )++; ALERT( at_console, "%s tf_test_round %s\n", ok ? "PASS" : "FAIL", name ); };
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( !pl || !pl->IsPlayer() || !pl->IsAlive())
	{
		ALERT( at_console, "tf_test_round: needs a living player 1\n" );
		return;
	}
	auto make = [&]( const char *item ) -> CArmoury *
	{
		CBaseEntity *e = CreateEntityByName( "armoury_entity" );
		if( !e )
			return nullptr;
		e->SetAbsOrigin( pl->GetAbsOrigin() + Vector( 0, 0, 8 ));
		KeyValueData kv;
		char key[] = "item";
		kv.szClassName = (char *)"armoury_entity";
		kv.szKeyName = key;
		kv.szValue = (char *)item;
		kv.fHandled = FALSE;
		e->KeyValue( &kv );
		DispatchSpawn( e->edict());
		return static_cast<CArmoury *>( e );
	};
	CArmoury *a = make( "10" );	// the AWP
	check( a != nullptr, "an armoury is created" );
	if( a )
	{
		const Vector home = a->GetAbsOrigin();
		check( !a->ResetForRound(), "an untouched armoury needs no reset" );
		a->ArmouryTouch( pl );
		check(( a->pev->effects & EF_NODRAW ) != 0 && a->pev->solid == SOLID_NOT, "taking the armoury hides it" );
		check( a->ResetForRound(), "the reset reports a taken armoury" );
		check(( a->pev->effects & EF_NODRAW ) == 0 && a->pev->solid == SOLID_TRIGGER, "the reset shows it again and makes it touchable" );
		check(( a->GetAbsOrigin() - home ).Length() < 1.0f, "the reset leaves it at its place" );
		UTIL_SetOrigin( a, home + Vector( 60, 0, 0 ));
		check( !a->ResetForRound() && ( a->GetAbsOrigin() - home ).Length() < 1.0f, "a slid armoury goes home (not counted as taken)" );
		UTIL_Remove( a );
	}
	CArmoury *u = make( "9999" );	// an item the map filter removes
	check( u == nullptr || ( u->pev->flags & FL_KILLME ) != 0 || !u->ResetForRound(), "an unknown item stays removed" );
	ALERT( at_console, "tf_test_round: %d passed, %d failed\n", passed, failed );
}

// tf_dev_kill <player index>: kills that player now (a scripted run needs a death at a known time); no frag or death is changed
static void Cmd_DevKill_f( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	if( !p || !p->IsPlayer() || !p->IsAlive())
	{
		ALERT( at_console, "tf_dev_kill: no living player with that index\n" );
		return;
	}
	const float frags = p->pev->frags;
	const int deaths = p->m_iDeaths;
	p->pev->health = 0;
	p->Killed( p->pev, GIB_NEVER );
	p->pev->frags = frags;
	p->m_iDeaths = deaths;
	ALERT( at_console, "TFROUND dev kill player=%d\n", p->entindex());
}
#endif

void RegisterCvars( void )
{
	CVAR_REGISTER( &mp_roundtime_cvar );
	CVAR_REGISTER( &mp_freezetime_cvar );
	CVAR_REGISTER( &mp_maxrounds_cvar );
	CVAR_REGISTER( &mp_round_restart_delay_cvar );
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_restart", Cmd_RoundRestart_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_breakables", Cmd_Breakables_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_time", Cmd_RoundTime_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_kill", Cmd_DevKill_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_round", Cmd_TestRound_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_when", Cmd_RoundWhen_f );
#endif
	CVAR_REGISTER( &tf_mode_cvar );
	CVAR_REGISTER( &mp_friendlyfire_cvar );
}

bool SpecialForceModelInstalled( void )
{
	return g_sasInstalled;
}

void NoteSpecialForceModel( bool installed )
{
	g_sasInstalled = installed;
	if( !installed && !g_sasMissingLogged )
	{
		g_sasMissingLogged = true;
		ALERT( at_console, "TFPLAYERMODEL missing path=%s fallback=terror\n", tf_teams::ModelPath( Team::SpecialForce ));
	}
}

const char *Setting( void )
{
	return tf_mode_cvar.string ? tf_mode_cvar.string : "";
}
}
