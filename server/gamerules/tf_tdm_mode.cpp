/*
tf_tdm_mode.cpp - Tactical Force P15s: the team deathmatch game mode (see tf_tdm_mode.h)
Two teams score enemy kills toward a kill limit inside a match clock; the winner is shown with the mission images, then the map and the scores reset and a new
match starts. A dead player respawns after 7 s and is protected (and glows in the team colour) for 3 s. The rules are pure code in game_shared/tf_tdm_rules.h.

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
#include "tf_tdm_mode.h"
#include "tf_team_mode.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_map_reset.h"
#include "tf_tdm_rules.h"
#include <math.h>
#include <string.h>

cvar_t mp_tdm_timelimit_cvar = { "mp_tdm_timelimit", "10", FCVAR_SERVER };	// minutes, clamped 10..30 (P15s D2)
cvar_t mp_tdm_killlimit_cvar = { "mp_tdm_killlimit", "100", FCVAR_SERVER };	// team kills, clamped 50..150
#ifdef TF_DEV_TESTS
cvar_t tf_dev_tdm_protect_seconds_cvar = { "tf_dev_tdm_protect_seconds", "0", 0 };	// 0 = 3 s; a longer time for the glow screenshots
#endif

using tf_teams::Team;
namespace rules = tf_tdm_rules;

class CTeamDeathmatchMode : public CTeamModeBase
{
public:
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::TeamDeathmatch; }
	const char *GetGameDescription() const override { return "Tactical Force - Team Deathmatch"; }

	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// the entities the match restart puts back
		ClearPlayers();
	}

	// a respawned player on a team starts the protection and the glow while the match is live
	void PlayerSpawn( CBasePlayer *pl ) override
	{
		const int i = Slot( pl );
		if( i < 0 )
			return;
		m_deadAt[i] = 0.0f;
		m_countdown[i] = -1;
		if( m_phase == Phase::Live && pl->m_tfTeam != Team::Unassigned )
			StartProtect( pl );
		else
			ClearGlow( pl );
	}

	void PlayerKilled( CBasePlayer *victim, entvars_t *killer ) override
	{
		const int i = Slot( victim );
		if( i < 0 )
			return;
		if( m_protectUntil[i] > 0.0f )
			EndProtect( victim, "death" );
		m_deadAt[i] = gpGlobals->time;
		m_countdown[i] = -1;
		if( m_phase != Phase::Live )
		{
			ALERT( at_console, "TFTDM nokill killer=%d victim=%d why=not-live\n", killer ? ENTINDEX( ENT( killer )) : 0, victim->entindex());
			return;
		}
		CBaseEntity *k = killer ? CBaseEntity::Instance( killer ) : nullptr;
		const bool selfOrWorld = !k || k == victim || !k->IsPlayer();
		const Team kt = tf_team_mode::TeamOf( k );
		const Team scorer = rules::ScoreFor( kt, victim->m_tfTeam, selfOrWorld );
		if( scorer == Team::Unassigned )
		{
			const char *why = k == victim ? "self" : ( !k || !k->IsPlayer() ? "world" : ( kt == victim->m_tfTeam && kt != Team::Unassigned ? "teammate" : "unassigned" ));
			ALERT( at_console, "TFTDM nokill killer=%d victim=%d why=%s\n", k ? k->entindex() : 0, victim->entindex(), why );
			return;
		}
		const bool first = m_ms.firstKill == Team::Unassigned;
		rules::AddKill( m_ms, scorer );
		SyncScore();
		ALERT( at_console, "TFTDM kill match=%d killer=%d victim=%d team=%s score=%d-%d first=%d\n", m_round, k->entindex(), victim->entindex(), tf_team_mode::LogName( scorer ),
			m_ms.rebel, m_ms.sf, first ? 1 : 0 );
		SendRound( nullptr );
	}

	bool FPlayerCanRespawn( CBasePlayer *pl, bool defaultAnswer ) override { return false; }	// the mode respawns after 7 s, no button does

	bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) override
	{
		if( !CTeamModeBase::FPlayerCanTakeDamage( pl, attacker, defaultAnswer ))
			return false;
		const bool byPlayer = attacker && attacker->IsPlayer();
		const rules::Block b = rules::DamageBlock( byPlayer, IsSpawnProtected( pl ), m_phase == Phase::Ended );
		if( b == rules::Block::None )
			return true;
		const int a = attacker->entindex();
		if( a > 0 && a < 33 && gpGlobals->time >= m_nextBlockLog[a] )
		{
			m_nextBlockLog[a] = gpGlobals->time + 1.0f;
			ALERT( at_console, "TFTDM damage blocked attacker=%d victim=%d why=%s\n", a, pl ? pl->entindex() : 0, rules::BlockName( b ));
		}
		return false;
	}

	float WeaponStayTime( float defaultSeconds ) const override { return rules::kWeaponStaySeconds; }	// P15s2

	bool IsSpawnProtected( const CBasePlayer *pl ) const override
	{
		const int i = Slot( pl );
		return i >= 0 && m_protectUntil[i] > gpGlobals->time;
	}

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		const int i = Slot( pl );
		if( i >= 0 )
		{
			if( m_protectUntil[i] > 0.0f )
				EndProtect( pl, "disconnect" );
			m_deadAt[i] = 0.0f;
			m_countdown[i] = -1;
		}
		CTeamModeBase::ClientDisconnected( pl );
	}

protected:
	int KillLimitByte( void ) const override { return m_killLimit; }

	void EndRoundDev( void ) override
	{
		EndMatch( rules::Decision{ Winner::Draw, rules::Why::TimeDraw }, "dev" );
	}

	void RoundThink( void ) override
	{
		const float now = gpGlobals->time;
		const int onTeams = PlayersOnTeams();
		switch( m_phase )
		{
		case Phase::Idle:
		case Phase::Freeze:
			if( onTeams > 0 )
				StartMatch();
			break;
		case Phase::Live:
		{
			if( onTeams == 0 )
			{
				GoIdle();
				break;
			}
			UpdatePlayers( now );
			const rules::Decision d = rules::Decide( m_ms, m_killLimit, now >= m_liveEnd );
			if( d.winner != Winner::None )
				EndMatch( d, rules::WhyName( d.why ));
			break;
		}
		case Phase::Ended:
			if( now < m_phaseEnd )
				break;
			if( onTeams > 0 )
				StartMatch();
			else
				GoIdle();
			break;
		}
	}

private:
	rules::MatchScore m_ms = { 0, 0, Team::Unassigned };
	int m_killLimit = rules::kDefaultKillLimit;
	float m_timeLimitMin = rules::kDefaultTimeLimitMin;
	float m_protectUntil[33] = {};	// 0 = not protected
	float m_protectStart[33] = {};
	float m_deadAt[33] = {};	// 0 = alive
	int m_countdown[33] = {};	// the last "Respawning in N" shown, -1 none
	float m_nextBlockLog[33] = {};

	static int Slot( const CBasePlayer *pl )
	{
		const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
		return ( i > 0 && i < 33 ) ? i : -1;
	}

	void ClearPlayers( void )
	{
		for( int i = 0; i < 33; i++ )
		{
			m_protectUntil[i] = m_protectStart[i] = m_deadAt[i] = m_nextBlockLog[i] = 0.0f;
			m_countdown[i] = -1;
		}
	}

	void SyncScore( void )
	{
		m_score[(int)Team::Rebel] = m_ms.rebel;
		m_score[(int)Team::SpecialForce] = m_ms.sf;
	}

	static void ClearGlow( CBasePlayer *pl )
	{
		pl->pev->renderfx = kRenderFxNone;
		pl->pev->rendermode = kRenderNormal;
		pl->pev->renderamt = 0;
		pl->pev->rendercolor = Vector( 0, 0, 0 );
	}

	float ProtectSeconds( void ) const
	{
#ifdef TF_DEV_TESTS
		if( tf_dev_tdm_protect_seconds_cvar.value > 0.0f )
			return tf_dev_tdm_protect_seconds_cvar.value;
#endif
		return rules::kProtectSeconds;
	}

	void StartProtect( CBasePlayer *pl )
	{
		const int i = Slot( pl );
		rules::Rgb c = { 255, 255, 255 };
		rules::GlowColour( pl->m_tfTeam, c );
		m_protectStart[i] = gpGlobals->time;
		m_protectUntil[i] = gpGlobals->time + ProtectSeconds();
		pl->pev->renderfx = kRenderFxGlowShell;
		pl->pev->rendermode = kRenderNormal;
		pl->pev->renderamt = rules::kGlowAmount;
		pl->pev->rendercolor = Vector( c.r, c.g, c.b );
		ALERT( at_console, "TFTDM protect start player=%d team=%s colour=%d %d %d seconds=%.1f\n", i, tf_team_mode::LogName( pl->m_tfTeam ), c.r, c.g, c.b, ProtectSeconds());
	}

	void EndProtect( CBasePlayer *pl, const char *why )
	{
		const int i = Slot( pl );
		const float after = gpGlobals->time - m_protectStart[i];
		m_protectUntil[i] = 0.0f;
		ClearGlow( pl );
		ALERT( at_console, "TFTDM protect end player=%d after=%.1f why=%s\n", i, after, why );
	}

	// each Live frame: end the protection that ran out, respawn the dead whose 7 s are over, tell the dead humans how long they wait
	void UpdatePlayers( float now )
	{
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || p->m_tfTeam == Team::Unassigned )
				continue;
			if( m_protectUntil[i] > 0.0f && !rules::Protected( now - m_protectStart[i], ProtectSeconds()))
				EndProtect( p, "time" );
			if( p->IsAlive())
				continue;
			if( m_deadAt[i] <= 0.0f )
				m_deadAt[i] = now;	// died before the match began to count (a late joiner who is dead): wait 7 s from now
			const float dead = now - m_deadAt[i];
			if( rules::RespawnDue( dead ))
			{
				const bool bot = ( p->pev->flags & FL_FAKECLIENT ) != 0;
				const int body = p->pev->modelindex == 0 ? 1 : 0;	// the finished death animation was copied to the body queue (PlayerDeathThink)
				ALERT( at_console, "TFTDM respawn player=%d team=%s after=%.1f bot=%d body=%d\n", i, tf_team_mode::LogName( p->m_tfTeam ), dead, bot ? 1 : 0, body );
				RespawnDead( p );
				if( !bot )
					ClientPrint( p->pev, HUD_PRINTCENTER, " " );	// the "Respawning in N" text goes
				continue;
			}
			if(!( p->pev->flags & FL_FAKECLIENT ))
			{
				const int n = rules::RespawnCountdown( dead );
				if( n > 0 && n != m_countdown[i] )
				{
					m_countdown[i] = n;
					ClientPrint( p->pev, HUD_PRINTCENTER, UTIL_VarArgs( "Respawning in %d", n ));
				}
			}
		}
	}

	void GoIdle( void )
	{
		m_phase = Phase::Idle;
		ALERT( at_console, "TFTDM idle (no player on a team)\n" );
		SendMission( nullptr, tf_mission_result::Result::None );
		SendRound( nullptr );
	}

	static float Latch( cvar_t &cv, float used )
	{
		if( cv.value != used )
			ALERT( at_console, "TFTDM setting %s=%g used=%g\n", cv.name, cv.value, used );
		return used;
	}

	// D7: a new match: settings latched, the map cleaned, scores and frags zero, every player on a team respawns (protected: the phase is Live first)
	void StartMatch( void )
	{
		m_timeLimitMin = Latch( mp_tdm_timelimit_cvar, rules::ClampTimeLimit( mp_tdm_timelimit_cvar.value ));
		m_killLimit = (int)Latch( mp_tdm_killlimit_cvar, (float)rules::ClampKillLimit( mp_tdm_killlimit_cvar.value ));
		m_round++;
		m_winner = Winner::None;
		m_ms = rules::MatchScore{ 0, 0, Team::Unassigned };
		SyncScore();
		const float now = gpGlobals->time;
		m_phase = Phase::Live;
		m_liveStart = now;
		m_liveEnd = now + m_timeLimitMin * 60.0f;

		int boxes, armouries, bodies;
		CleanUpMapCommon( boxes, armouries, bodies );
		ALERT( at_console, "TFTDM restart removed boxes=%d armouries=%d bodies=%d\n", boxes, armouries, bodies );

		int players = 0, rebels = 0, sf = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			m_joined[i] = false;
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer())
				continue;
			p->pev->frags = 0;		// P15s D7: the per-player frags and deaths restart with the match
			p->m_iDeaths = 0;
			MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
				WRITE_BYTE( i );
				WRITE_SHORT( 0 );
				WRITE_SHORT( 0 );
				WRITE_SHORT( 0 );
				WRITE_SHORT( GetTeamIndex( p->m_szTeamName ) + 1 );
			MESSAGE_END();
			if( p->m_tfTeam == Team::Unassigned )
				continue;
			if( m_protectUntil[i] > 0.0f )
				EndProtect( p, "restart" );
			players++;
			( p->m_tfTeam == Team::Rebel ? rebels : sf )++;
			RespawnDead( p );
		}
		ALERT( at_console, "TFTDM start match=%d players=%d rebels=%d sf=%d timelimit=%g killlimit=%d t=%.1f\n", m_round, players, rebels, sf, m_timeLimitMin, m_killLimit, now );
		SendMission( nullptr, tf_mission_result::Result::None );	// the image of the last match goes
		SendRound( nullptr );
	}

	void EndMatch( const rules::Decision &d, const char *whyName )
	{
		m_phase = Phase::Ended;
		m_winner = d.winner;
		m_phaseEnd = gpGlobals->time + rules::kEndSeconds;
#ifdef TF_DEV_TESTS
		m_endStart = gpGlobals->time;
#endif
		if( d.winner == Winner::Draw )
			UTIL_ClientPrintAll( HUD_PRINTCENTER, "Round draw" );
		ALERT( at_console, "TFTDM end match=%d winner=%s why=%s score=%d-%d first=%s t=%.1f\n", m_round, tf_round_rules::WinnerName( d.winner ), whyName, m_ms.rebel, m_ms.sf,
			m_ms.firstKill == Team::Unassigned ? "none" : tf_team_mode::LogName( m_ms.firstKill ), gpGlobals->time - m_liveStart );
		SendRound( nullptr );
		SendMissionResults( m_round, d.winner );
	}

#ifdef TF_DEV_TESTS
public:
	void DevSetScore( int rebel, int sf ) { m_ms.rebel = rebel; m_ms.sf = sf; SyncScore(); SendRound( nullptr ); ALERT( at_console, "TFTDM dev score %d-%d\n", rebel, sf ); }

	// tf_test_tdm (see TACTICAL_FORCE.md): needs TDM, living player 1, a bot on each team
	void SelfTest( void )
	{
		int passed = 0, failed = 0;
		auto check = [&]( bool ok, const char *name ) { ( ok ? passed : failed )++; ALERT( at_console, "%s tf_test_tdm %s\n", ok ? "PASS" : "FAIL", name ); };
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || pl->m_tfTeam == Team::Unassigned || m_phase != Phase::Live )
		{
			ALERT( at_console, "tf_test_tdm: needs a living player 1 on a team in a live match\n" );
			return;
		}
		CBasePlayer *enemy = nullptr, *mate = nullptr;
		for( int i = 2; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || !p->IsAlive() || p->m_tfTeam == Team::Unassigned )
				continue;
			if( p->m_tfTeam == pl->m_tfTeam ) { if( !mate ) mate = p; }
			else if( !enemy ) enemy = p;
		}
		if( !enemy || !mate )
		{
			ALERT( at_console, "tf_test_tdm: needs a living bot on each team\n" );
			return;
		}
		const int me = pl->entindex();
		check( !FPlayerCanRespawn( pl, true ), "FPlayerCanRespawn is always false" );
		check( WeaponStayTime( 120.0f ) == 15.0f && WeaponStayTime( 0.0f ) == 15.0f, "a dropped weapon stays 15 s in team deathmatch (the setting is ignored)" );
		RespawnDead( pl );
		check( IsSpawnProtected( pl ), "a respawned player is protected" );
		rules::Rgb c = { 0, 0, 0 };
		rules::GlowColour( pl->m_tfTeam, c );
		check( pl->pev->renderfx == kRenderFxGlowShell && pl->pev->renderamt == rules::kGlowAmount && pl->pev->rendermode == kRenderNormal
			&& (int)pl->pev->rendercolor.x == c.r && (int)pl->pev->rendercolor.y == c.g && (int)pl->pev->rendercolor.z == c.b, "the glow shell has the team colour" );
		if( m_protectUntil[enemy->entindex()] > 0.0f )
			EndProtect( enemy, "dev" );
		check( !FPlayerCanTakeDamage( pl, enemy, true ), "an enemy cannot hurt the protected player" );
		check( FPlayerCanTakeDamage( enemy, pl, true ), "the protected player hurts an unprotected enemy (his damage counts)" );
		check( !FPlayerCanTakeDamage( pl, mate, true ), "a teammate is still refused (mp_friendlyfire 0)" );
		m_protectStart[me] = gpGlobals->time - 10.0f;
		UpdatePlayers( gpGlobals->time );
		check( !IsSpawnProtected( pl ) && pl->pev->renderfx == kRenderFxNone && pl->pev->renderamt == 0, "the protection ends and the glow is cleared" );
		check( FPlayerCanTakeDamage( pl, enemy, true ), "after the protection an enemy hurts him" );
		const int before = m_ms.rebel + m_ms.sf;
		const int mine = pl->m_tfTeam == Team::Rebel ? m_ms.rebel : m_ms.sf;
		DevKill( enemy, pl );
		check(( pl->m_tfTeam == Team::Rebel ? m_ms.rebel : m_ms.sf ) == mine + 1 && m_ms.rebel + m_ms.sf == before + 1, "an enemy kill adds 1 to the killer's team" );
		DevKill( mate, mate );
		check( m_ms.rebel + m_ms.sf == before + 1, "a suicide adds 0" );
		ALERT( at_console, "tf_test_tdm: %d passed, %d failed\n", passed, failed );
	}

	// kills `victim` with `killer` credited, through the real Killed -> PlayerKilled path (the damage rules are bypassed); frags are kept
	static void DevKill( CBasePlayer *victim, CBasePlayer *killer )
	{
		if( !victim || !victim->IsAlive())
			return;
		victim->pev->health = 0;
		victim->Killed( killer ? killer->pev : victim->pev, GIB_NEVER );
	}
#endif
};

#ifdef TF_DEV_TESTS
static CTeamDeathmatchMode *DevMode( const char *cmd )
{
	ITfGameMode *m = tf_mode::Active();
	if( !m || m->Kind() != tf_game_mode::Mode::TeamDeathmatch )
	{
		ALERT( at_console, "%s: the game mode is not team deathmatch\n", cmd );
		return nullptr;
	}
	return static_cast<CTeamDeathmatchMode *>( m );
}

static void Cmd_DevScore_f( void )
{
	if( CTeamDeathmatchMode *m = DevMode( "tf_dev_tdm_score" ))
		m->DevSetScore( atoi( CMD_ARGV( 1 )), atoi( CMD_ARGV( 2 )));
}

static void Cmd_DevKill_f( void )
{
	if( !DevMode( "tf_dev_tdm_kill" ))
		return;
	CBasePlayer *v = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	CBasePlayer *k = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	if( !v || !v->IsPlayer() || !v->IsAlive() || !k || !k->IsPlayer())
	{
		ALERT( at_console, "usage: tf_dev_tdm_kill <living victim index> <killer index>\n" );
		return;
	}
	CTeamDeathmatchMode::DevKill( v, k );
}

static void Cmd_TestTdm_f( void )
{
	if( CTeamDeathmatchMode *m = DevMode( "tf_test_tdm" ))
		m->SelfTest();
}
#endif

namespace tf_tdm_mode
{
ITfGameMode *Create( void )
{
	return new CTeamDeathmatchMode;
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &mp_tdm_timelimit_cvar );
	CVAR_REGISTER( &mp_tdm_killlimit_cvar );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_tdm_protect_seconds_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_dev_tdm_score", Cmd_DevScore_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_tdm_kill", Cmd_DevKill_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_tdm", Cmd_TestTdm_f );
#endif
}
}
