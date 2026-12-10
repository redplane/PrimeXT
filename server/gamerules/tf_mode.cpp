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
#include "tf_team_mode.h"
#include "tf_tdm_mode.h"
#include "tf_ffa_mode.h"
#include "tf_match_mode.h"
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
#include "tf_locked_server.h"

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
cvar_t tf_rounds_target_cvar = { "tf_rounds_target", "9", FCVAR_SERVER };	// P15ax.3: the bomb-defuse match is a best of N rounds: 5, 7, 9, 11 or 13 (anything else: 9); latched when the match starts. mp_maxrounds is retired
cvar_t mp_round_restart_delay_cvar = { "mp_round_restart_delay", "5", FCVAR_SERVER };	// seconds, clamped 1..15

static bool g_roundFrozen = false;

cvar_t mp_friendlyfire_cvar = { "mp_friendlyfire", "0", FCVAR_SERVER };	// P15c Q-C3: 0 = teammates do not hurt each other (the CS default)

static bool g_sasInstalled = false;
static bool g_sasMissingLogged = false;

using tf_teams::Team;

// P15c: bomb defuse has two teams, Rebel and Special Force (D1 to D8 of the design). P15s: the team machinery and the round tools moved to CTeamModeBase
// (tf_team_mode.h), shared with the team deathmatch; this class keeps what is bomb specific: the C4, the bomb events, the rounds and the CS win table.
class CBombDefuseMode : public CTeamModeBase
{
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

	CBombDefuseMode()
	{
		tf_bomb::ResetMap();	// the radius, the planted bomb and the visibility answers start fresh with every map
		g_roundFrozen = false;
	}

	~CBombDefuseMode() override
	{
		g_roundFrozen = false;
	}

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

	void Think() override
	{
		tf_bomb_vis::Update();	// P15e: who may know the bomb (every 0.1 s)
		CTeamModeBase::Think();
	}

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		if( !pl )
			return;
		tf_bomb::PlantAbort( pl, "disconnected" );
		if( pl->entindex() > 0 && pl->entindex() < 33 )
			m_inRound[pl->entindex()] = false;
		CTeamModeBase::ClientDisconnected( pl );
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
				ALERT( at_aiconsole, "TFC4 pickup refused: player=%d team=%s (only a Rebel carries the C4)\n", pl ? pl->entindex() : 0, pl ? tf_team_mode::LogName( pl->m_tfTeam ) : "none" );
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

	bool SkipSpawnLoadout( CBasePlayer *pl ) override { return pl && pl == m_keepFor && FBitSet( pl->pev->flags, FL_FAKECLIENT ); }	// P15aq.1 (NQ-5): bots only; a human survivor is stripped and re-equipped at every round start

protected:
	bool TeamDamageExempt( void ) const override { return tf_bomb::BlastInProgress(); }	// the bomb blast (CS: it hurts everyone) is not team damage
	void SendModeState( CBasePlayer *pl ) override
	{
		if( m_bombState != tf_bomb::StateNone )
			tf_bomb::SendState( pl, m_bombState );	// P15e: a late joiner learns the bomb state (no position)
	}

	void EndRoundDev( void ) override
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

private:
	bool m_bombExploded = false;
	bool m_bombDefused = false;
	bool m_matchOver = false;
	int m_target = 0;	// P15ax.3: latched at the first round
	bool m_inRound[33] = {};	// takes part in the round (alive, or died in it); a late joiner who waits is not
	CBasePlayer *m_keepFor = nullptr;	// the survivor being respawned: no loadout top-up
	int m_bombState = 0;	// P15e: tf_bomb::BombState, for the late joiner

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
			if( const tf_round_rules::MatchEnd me = tf_round_rules::CheckMatch( m_score[(int)Team::Rebel], m_score[(int)Team::SpecialForce], m_round, m_target ); me.over )
			{
				m_matchOver = true;
				SendMission( nullptr, tf_mission_result::Result::None );	// P15h
				ALERT( at_console, "TFROUND match end rounds=%d score=%d-%d target=%d winner=%s why=%s\n", m_round, m_score[(int)Team::Rebel], m_score[(int)Team::SpecialForce], m_target,
					tf_round_rules::WinnerName( me.winner ), tf_round_rules::MatchWhyName( me.why ));
				tf_locked_server::RequestMatchEnd( "bomb-defuse" );	// the intermission, then a random map of the same kind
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
			m_score[(int)Team::Rebel]++;
		else if( d.winner == Winner::SpecialForce )
			m_score[(int)Team::SpecialForce]++;
		if( d.winner == Winner::Draw )
			UTIL_ClientPrintAll( HUD_PRINTCENTER, "Round draw" );
		if( m_bombState == tf_bomb::StatePlanted )
		{
			m_bombState = tf_bomb::StateNone;		// the icon of P15g goes away with the round
			tf_bomb::SendState( nullptr, m_bombState );
		}
		ALERT( at_console, "TFROUND end winner=%s why=%s round=%d score=%d-%d t=%.1f\n", tf_round_rules::WinnerName( d.winner ), whyName, m_round,
			m_score[(int)Team::Rebel], m_score[(int)Team::SpecialForce], gpGlobals->time - m_liveStart );
		SendRound( nullptr );
#ifdef TF_DEV_TESTS
		m_endStart = gpGlobals->time;
#endif
		SendMissionResults( m_round, d.winner );
	}

	// R3: the map back to a fresh round (Q-F5): the planted bomb goes (the shared clean-up does the rest)
	void CleanUpMap( int &bombs, int &boxes, int &armouries, int &bodies )
	{
		bombs = 0;
		CBaseEntity *e = nullptr;
		while(( e = UTIL_FindEntityByClassname( e, "tf_planted_c4" )) != nullptr )
		{
			UTIL_Remove( e );
			bombs++;
		}
		tf_bomb::SetPlanted( nullptr );
		CleanUpMapCommon( boxes, armouries, bodies );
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

	// a BOT survivor keeps his weapons, magazines and reserve ammo (Q-F3); the rest of the spawn is the ordinary one.
	// P15aq.1 (NQ-5): a human survivor is the plain respawn: tf_loadout_server::PlayerSpawn strips him and gives his loadout
	void RespawnSurvivor( CBasePlayer *p )
	{
		if( !FBitSet( p->pev->flags, FL_FAKECLIENT ))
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
	void LatchTarget( void )
	{
		bool valid = false;
		m_target = tf_round_rules::RoundTarget( tf_rounds_target_cvar.string, valid );
		if( valid )
			ALERT( at_console, "TFROUND target=%d\n", m_target );
		else
			ALERT( at_console, "TFROUND target invalid=\"%s\" used=%d\n", tf_rounds_target_cvar.string ? tf_rounds_target_cvar.string : "", m_target );
	}

	// the 8th byte of TFRound in bomb defuse carries N (the HUD shows "Best of N")
	int KillLimitByte( void ) const override
	{
		if( m_target > 0 )
			return m_target;
		bool valid = false;
		return tf_round_rules::RoundTarget( tf_rounds_target_cvar.string, valid );
	}

	// R3: the restart: clean up, bring every player on a team back, draw the C4, count the round
	void StartRound( void )
	{
		if( m_round == 0 )
			LatchTarget();	// P15ax.3: the round target is read once, when the match starts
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

		tf_loadout_server::SetSpawnReason( "spawn", 0 );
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
};

namespace tf_mode
{
ITfGameMode *Create( tf_game_mode::Mode m )
{
	if( m == tf_game_mode::Mode::BombDefuse )
		return new CBombDefuseMode;
	if( m == tf_game_mode::Mode::TeamDeathmatch )
		return tf_tdm_mode::Create();	// P15s
	if( m == tf_game_mode::Mode::FreeForAll )
		return tf_ffa_mode::Create();	// P15y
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

// tf_dev_boxes: logs how many weaponboxes lie in the map now (P15s2 evidence: a dropped weapon expires after 15 s in team deathmatch, 300 s elsewhere)
static void Cmd_Boxes_f( void )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		n++;
	ALERT( at_console, "TFDROP boxes=%d t=%.1f\n", n, gpGlobals->time );
}

static void Cmd_RoundRestart_f( void )
{
	if( CMatchModeBase *m = CMatchModeBase::Active())
		m->DevEndRound();
	else
		ALERT( at_console, "tf_dev_round_restart: the game mode has no rounds or matches\n" );
}

static void Cmd_RoundWhen_f( void )
{
	CMatchModeBase *m = CMatchModeBase::Active();
	if( !m || CMD_ARGC() < 6 )
	{
		ALERT( at_console, "usage: tf_dev_round_when <round> <freeze|live|ended> <seconds> <host|p2|server> <command> (round and match modes only)\n" );
		return;
	}
	const char *ph = CMD_ARGV( 2 );
	m->DevAddStep( atoi( CMD_ARGV( 1 )), FStrEq( ph, "ended" ) ? tf_round_rules::Phase::Ended : ( FStrEq( ph, "freeze" ) ? tf_round_rules::Phase::Freeze : tf_round_rules::Phase::Live ), (float)atof( CMD_ARGV( 3 )), FStrEq( CMD_ARGV( 4 ), "p2" ) ? 2 : ( FStrEq( CMD_ARGV( 4 ), "host" ) ? 1 : 0 ), CMD_ARGV( 5 ));
}

static void Cmd_RoundTime_f( void )
{
	if( CMatchModeBase *m = CMatchModeBase::Active())
		m->DevSetClock( (float)atof( CMD_ARGV( 1 )));
	else
		ALERT( at_console, "tf_dev_round_time: the game mode has no rounds or matches\n" );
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
	CVAR_REGISTER( &tf_rounds_target_cvar );	// P15ax.3
	CVAR_REGISTER( &mp_round_restart_delay_cvar );
	tf_tdm_mode::RegisterCvars();	// P15s
	tf_ffa_mode::RegisterCvars();	// P15y
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_dev_round_restart", Cmd_RoundRestart_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_breakables", Cmd_Breakables_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_boxes", Cmd_Boxes_f );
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

