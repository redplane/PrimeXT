/*
tf_ffa_mode.cpp - Tactical Force P15y: the free-for-all game mode (see tf_ffa_mode.h)
Every player is everybody's enemy and scores for himself: a kill of another player while the match is live is +1 frag; the first player at the frag limit wins, else the
highest frags when the clock runs out (a tie goes to whoever reached the score first, nobody scored is a draw). The winner is shown with the mission images, then the map
and the scores reset and a new match starts. A dead player respawns after 7 s and is protected (white glow) for 3 s. The pure rules are game_shared/tf_ffa_rules.h; the
respawn and protection bookkeeping is shared with the team deathmatch (tf_respawn_protect.h).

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
#include "tf_ffa_mode.h"
#include "tf_match_mode.h"
#include "tf_respawn_protect.h"
#include "gamerules.h"
#include "weapons.h"
#include "tf_map_reset.h"
#include "tf_ffa_rules.h"
#include "tf_spawn_file_server.h"
#include "tf_tdm_rules.h"
#include "tf_teams.h"
#include "tf_locked_server.h"
#include "bot/tf_bot_perception.h"
#include "tf_gungame_server.h"
#include "tf_vip_server.h"
#include "tf_gungame_rules.h"
#include "tf_kill_mark_server.h"
#include <math.h>
#include <string.h>

cvar_t mp_ffa_timelimit_cvar = { "mp_ffa_timelimit", "10", FCVAR_SERVER };	// minutes, clamped 10..30 (P15y 3.14)
cvar_t mp_ffa_fraglimit_cvar = { "mp_ffa_fraglimit", "30", FCVAR_SERVER };	// frags, clamped 10..100
#ifdef TF_DEV_TESTS
cvar_t tf_dev_ffa_protect_seconds_cvar = { "tf_dev_ffa_protect_seconds", "0", 0 };	// 0 = 3 s; a longer time for the glow screenshots
#endif

extern DLL_GLOBAL BOOL g_fGameOver;
extern cvar_t mp_friendlyfire_cvar;	// P15c Q-C3 (tf_mode.cpp)

namespace rules = tf_ffa_rules;
namespace tdm = tf_tdm_rules;

namespace
{
// the white glow shell of every protected player (TFM GamePlay_FreeForAll), no team field in the log lines
bool FfaGlow( CBasePlayer *pl, unsigned char rgb[3] )
{
	rgb[0] = rules::kGlowWhite.r;
	rgb[1] = rules::kGlowWhite.g;
	rgb[2] = rules::kGlowWhite.b;
	return true;
}

const tf_respawn_protect::Style g_ffaStyle = { "TFFFA", FfaGlow, nullptr };

bool IsBotPlayer( const CBaseEntity *e ) { return e && ( e->pev->flags & FL_FAKECLIENT ) != 0; }
}

class CFreeForAllMode : public CMatchModeBase
{
public:
	CFreeForAllMode() : m_track( g_ffaStyle ), m_protectUntil( m_track.protectUntil ), m_protectStart( m_track.protectStart ) {}

	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::FreeForAll; }
	const char *GetGameDescription() const override { return "Tactical Force - Free for All"; }

	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// the entities the match restart puts back
		ClearAll();
	}

	// there are no teams: nothing carries one into this mode; the model is picked once per slot, at its first spawn of the map (D11)
	void AssignTeam( CBasePlayer *pl ) override
	{
		if( !pl )
			return;
		pl->m_tfTeam = tf_teams::Team::Unassigned;
		pl->m_szTeamName[0] = 0;
		pl->pev->team = 0;
		const int i = Slot( pl );
		if( i < 0 || m_model[i] != 0 )
			return;
		int terror = 0, sas = 0;
		for( int k = 1; k <= gpGlobals->maxClients && k < 33; k++ )
			if( k != i && m_model[k] != 0 )
				( m_model[k] == 2 ? sas : terror )++;
		const bool installed = tf_mode::SpecialForceModelInstalled();
		m_model[i] = rules::PickModel( terror, sas, installed ) == rules::Model::Sas ? 2 : 1;
		ALERT( at_aiconsole, "TFFFA model player=%d model=%s terror=%d sas=%d\n", i, m_model[i] == 2 ? "sas" : "terror", terror, sas );
	}

	const char *PlayerModelKey( CBasePlayer *pl ) const override
	{
		return ( Slot( pl ) >= 0 && m_model[Slot( pl )] == 2 && tf_mode::SpecialForceModelInstalled()) ? tf_teams::ModelKey( tf_teams::Team::SpecialForce ) : nullptr;
	}

	const char *PlayerModelPath( CBasePlayer *pl ) const override
	{
		return ( Slot( pl ) >= 0 && m_model[Slot( pl )] == 2 && tf_mode::SpecialForceModelInstalled()) ? tf_teams::ModelPath( tf_teams::Team::SpecialForce ) : nullptr;
	}

	bool ClientCommand( CBasePlayer *pl, const char *cmd ) override
	{
		if( !pl || !cmd || Q_stricmp( cmd, "jointeam" ))
			return false;
		ClientPrint( pl->pev, HUD_PRINTCONSOLE, "jointeam: no teams in free-for-all\n" );
		return true;
	}

	// D10: a spawn point of either class, away from the nearest living enemy; the classic code when the map has none
	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override
	{
		if( CBaseEntity *fp = tf_spawn_file_server::Pick( pl, false ))	// P15bk.1: a point of the map's CSDM spawn file
		{
			spot = fp;
			return true;
		}
		return PickSpot( pl, false, spot );
	}

	// a respawned player starts the protection and the glow while the match is live
	void PlayerSpawn( CBasePlayer *pl ) override
	{
		const int i = Slot( pl );
		if( i < 0 )
			return;
		m_spawned[i] = true;
		m_track.OnSpawn( pl, m_phase == Phase::Live, ProtectSeconds());
	}

	void PlayerKilled( CBasePlayer *victim, entvars_t *killer, entvars_t *inflictor ) override
	{
		if( Slot( victim ) < 0 )
			return;
		m_track.OnDeath( victim );
		tf_gungame_server::OnDeath( victim );
		m_ggCounts = true;
		CBaseEntity *k = killer ? CBaseEntity::Instance( killer ) : nullptr;
		const bool other = k && k->IsPlayer() && k != victim;
		if( m_phase != Phase::Live )
		{
			ALERT( at_console, "TFFFA nokill killer=%d victim=%d why=not-live\n", k ? k->entindex() : 0, victim->entindex());
			return;
		}
		if( !other )
		{
			ALERT( at_console, "TFFFA nokill killer=%d victim=%d why=%s\n", k ? k->entindex() : 0, victim->entindex(), k == victim ? "self" : "world" );
			return;
		}
		if( tf_gungame_server::MatchOn())
		{
			// P15cz.1: Gun game judges the kill with the killer's frags; only a knife kill of a player at limit - 1 counts (R1); FragDelta reads the verdict
			tf_gungame_rules::KillIn in = {};
			in.live = true;
			in.killerIsOtherPlayer = true;
			in.scorerAssigned = true;
			in.scoreBefore = (int)k->pev->frags;
			in.limit = m_fragLimit;
			in.knifeKill = tf_kill_mark_server::KnifeKillOf( (CBasePlayer *)k, inflictor );
			const tf_gungame_rules::KillVerdict gg = tf_gungame_rules::Judge( in );
			ALERT( at_console, "TFGUNGAME kill killer=%d victim=%d score=%d limit=%d knife=%d counted=%d why=%s\n", k->entindex(), victim->entindex(), in.scoreBefore, m_fragLimit,
				in.knifeKill ? 1 : 0, gg.counts ? 1 : 0, tf_gungame_rules::KillWhyName( gg.why ));
			m_ggCounts = gg.counts;
			if( !gg.counts )
			{
				ALERT( at_console, "TFFFA nokill killer=%d victim=%d why=%s\n", k->entindex(), victim->entindex(), tf_gungame_rules::KillWhyName( gg.why ));
				return;
			}
			tf_gungame_server::OnKill( (CBasePlayer *)k, gg );
		}
		const int ks = Slot( k );
		if( ks >= 0 )
			m_reach[ks] = ++m_seq;	// the order in which the scores were reached (the frags themselves are changed by the rules class through FragDelta)
		ALERT( at_console, "TFFFA kill match=%d killer=%d victim=%d frags=%d reach=%u bot-killer=%d bot-victim=%d\n", m_round, k->entindex(), victim->entindex(), (int)k->pev->frags + 1,
			ks >= 0 ? m_reach[ks] : 0u, IsBotPlayer( k ) ? 1 : 0, IsBotPlayer( victim ) ? 1 : 0 );
	}

	int FragDelta( CBasePlayer *victim, CBaseEntity *killer, int defaultDelta ) const override
	{
		const bool other = killer && killer->IsPlayer() && killer != victim;
		if( tf_gungame_server::MatchOn() && other && !m_ggCounts )
			return 0;	// P15cz.1: a kill the Gun game did not count (a gun kill at limit - 1) adds no frag
		return rules::FragDelta( m_phase == Phase::Live, other );
	}

	// P15cz.1: the Gun game standing of a player is his own frags
	bool GunGameStanding( const CBasePlayer *pl, int &score, int &limit ) const override
	{
		if( !pl )
			return false;
		score = (int)pl->pev->frags;
		limit = m_fragLimit;
		return true;
	}

	// P15cz.2 (D2.3): in a Gun game match every bot search ignores guns on the floor, in boxes and armouries (the real refusal is tf_gungame_server::RefusesPickup)
	bool PickupBanned( const CBasePlayer *pl, int weaponId ) const override { return tf_gungame_server::BansFloorGuns() || WeaponBanned( pl, weaponId ); }

	bool AllowsLoadoutChange( const CBasePlayer *pl ) const override { return !tf_gungame_server::MatchOn(); }	// P15cz.1: the B apply would give the loadout

	bool FPlayerCanRespawn( CBasePlayer *pl, bool defaultAnswer ) override { return false; }	// the mode respawns after 7 s, no button does

	bool FPlayerCanTakeDamage( CBasePlayer *pl, CBaseEntity *attacker, bool defaultAnswer ) override
	{
		if( !defaultAnswer )
			return false;
		return !m_track.BlockDamage( pl, attacker, m_phase == Phase::Ended );	// no teams: no friendly-fire rule
	}

	float WeaponStayTime( float defaultSeconds ) const override { return tdm::kWeaponStaySeconds; }
	float CorpseStayTime() const override { return tdm::kCorpseStaySeconds; }	// P15bm.1

	// P15ca.6: the kill that reaches the frag limit (the rules class adds the frag before the kill mark asks)
	bool IsMatchWinningKill( CBasePlayer *killer ) const override
	{
		return killer && m_phase == Phase::Live && (int)killer->pev->frags >= m_fragLimit;
	}

	bool IsSpawnProtected( const CBasePlayer *pl ) const override { return m_track.IsProtected( pl ); }

	void ClientDisconnected( CBasePlayer *pl ) override
	{
		const int i = Slot( pl );
		if( i < 0 )
			return;
		m_track.OnDisconnect( pl );
		m_reach[i] = 0;
		m_model[i] = 0;
		m_spawned[i] = false;
	}

protected:
	void RoundBytes( int &b5, int &b6, int &b7 ) const override
	{
		b5 = m_topScore;
		b6 = m_topSlot;
		b7 = m_fragLimit;
	}

	void EndRoundDev( void ) override
	{
		EndMatch( rules::Decision{ Winner::Draw, 0, rules::Why::TimeDraw }, "dev" );
	}

	void RoundThink( void ) override
	{
		const float now = gpGlobals->time;
		switch( m_phase )
		{
		case Phase::Idle:
		case Phase::Freeze:
			if( AnySpawned())
				StartMatch();
			break;
		case Phase::Live:
		{
			if( !AnySpawned())
			{
				GoIdle();
				break;
			}
			m_track.Update( now, ProtectSeconds(), nullptr, RespawnOne, this );
			rules::PlayerScore s[32];
			const int n = Gather( s );
			NoteLeader( s, n );
			const rules::Decision d = rules::Decide( s, n, m_fragLimit, now >= m_liveEnd );
			if( d.winner != Winner::None )
				EndMatch( d, rules::WhyName( d.why ));
			break;
		}
		case Phase::Ended:
			if( now < m_phaseEnd || m_handedOver )
				break;
			if( AnySpawned())
			{
				// P15ax.3: the match ended: the stock intermission, then a random map of the same kind (no restart on the same map)
				m_handedOver = true;
				ALERT( at_console, "TFFFA match handover t=%.1f\n", now );
				tf_locked_server::RequestMatchEnd( "free-for-all" );
			}
			else
				GoIdle();
			break;
		}
	}

private:
	tf_respawn_protect::Tracker m_track;
	float (&m_protectUntil)[33];	// the tracker's arrays (0 = not protected); the self-test reads and ages them
	float (&m_protectStart)[33];
	bool m_handedOver = false;	// P15ax.3: the end of the match was handed to the map change
	unsigned m_reach[33] = {};	// the kill sequence number of each player's last scored kill, 0 = none
	unsigned m_seq = 0;
	mutable bool m_ggCounts = true;	// P15cz.1: the Gun game verdict of the kill being scored (PlayerKilled sets it, FragDelta of the same kill reads it)
	unsigned char m_model[33] = {};	// 0 not picked, 1 terror, 2 sas
	bool m_spawned[33] = {};	// has spawned since he connected / the map started
	int m_fragLimit = rules::kDefaultFragLimit;
	float m_timeLimitMin = rules::kDefaultTimeLimitMin;
	int m_topScore = 0, m_topSlot = 0;	// what TFRound carries: the leader (the winner on the end screen)
	int m_winnerSlot = 0;
#ifdef TF_DEV_TESTS
public:
	int m_lastSuccess = 0, m_lastFailed = 0;	// the mission images of the last match end (the self-test reads them)
private:
#endif

	static int Slot( const CBaseEntity *e )
	{
		const int i = e ? const_cast<CBaseEntity *>( e )->entindex() : 0;
		return ( i > 0 && i < 33 ) ? i : -1;
	}

	float ProtectSeconds( void ) const
	{
#ifdef TF_DEV_TESTS
		if( tf_dev_ffa_protect_seconds_cvar.value > 0.0f )
			return tf_dev_ffa_protect_seconds_cvar.value;
#endif
		return tdm::kProtectSeconds;
	}

	static void RespawnOne( CBasePlayer *p, void *self ) { static_cast<CFreeForAllMode *>( self )->RespawnDead( p ); }

	void ClearAll( void )
	{
		m_track.Clear();
		memset( m_reach, 0, sizeof( m_reach ));
		memset( m_model, 0, sizeof( m_model ));
		memset( m_spawned, 0, sizeof( m_spawned ));
		m_seq = 0;
		m_topScore = m_topSlot = m_winnerSlot = 0;
	}

	bool AnySpawned( void ) const
	{
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && m_spawned[i] )
				return true;
		}
		return false;
	}

	// every connected player's score; returns the count
	int Gather( rules::PlayerScore *s ) const
	{
		int n = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer())
				continue;
			s[n++] = rules::PlayerScore{ i, (int)p->pev->frags, m_reach[i] };
		}
		return n;
	}

	// the leader (and his frags) changed: TFRound carries them to the HUDs
	bool NoteLeader( const rules::PlayerScore *s, int n )
	{
		const int slot = rules::Leader( s, n );
		int frags = 0;
		for( int i = 0; i < n; i++ )
			if( s[i].slot == slot )
				frags = s[i].frags;
		if( slot == m_topSlot && ( slot == 0 || frags == m_topScore ))
			return false;
		m_topSlot = slot;
		m_topScore = slot ? frags : 0;
		ALERT( at_console, "TFFFA leader slot=%d frags=%d\n", m_topSlot, m_topScore );
		SendRound( nullptr );
		return true;
	}

	void SendScoreInfo( CBasePlayer *p )
	{
		MESSAGE_BEGIN( MSG_ALL, gmsgScoreInfo );
			WRITE_BYTE( p->entindex());
			WRITE_SHORT( (int)p->pev->frags );
			WRITE_SHORT( p->m_iDeaths );
			WRITE_SHORT( 0 );
			WRITE_SHORT( 0 );	// no team
		MESSAGE_END();
	}

	void GoIdle( void )
	{
		m_phase = Phase::Idle;
		ALERT( at_console, "TFFFA idle (no player in the game)\n" );
		SendMission( nullptr, tf_mission_result::Result::None );
		SendRound( nullptr );
	}

	// the setting as a number; a value that is not a number (text) is not read as 0 but replaced by the default (AC16)
	static bool IsNumber( const char *s )
	{
		if( !s || !*s )
			return false;
		char *end = nullptr;
		strtod( s, &end );
		while( end && ( *end == ' ' || *end == '\t' ))
			end++;
		return end && !*end;
	}

	static float Latch( cvar_t &cv, float used, float defaultValue, bool number )
	{
		if( !number )
		{
			ALERT( at_console, "TFFFA setting %s=%s used=%g (not a number, the default)\n", cv.name, cv.string ? cv.string : "", defaultValue );
			return defaultValue;
		}
		if( cv.value != used )
			ALERT( at_console, "TFFFA setting %s=%g used=%g\n", cv.name, cv.value, used );
		return used;
	}

	// a new match: settings latched, the map cleaned, frags and deaths zero, every player respawns (protected: the phase is Live first)
	void StartMatch( void )
	{
		m_handedOver = false;
		m_timeLimitMin = Latch( mp_ffa_timelimit_cvar, rules::ClampTimeLimit( mp_ffa_timelimit_cvar.value ), rules::kDefaultTimeLimitMin, IsNumber( mp_ffa_timelimit_cvar.string ));
		m_fragLimit = (int)Latch( mp_ffa_fraglimit_cvar, (float)rules::ClampFragLimit( mp_ffa_fraglimit_cvar.value ), (float)rules::kDefaultFragLimit, IsNumber( mp_ffa_fraglimit_cvar.string ));
		m_round++;
		m_winner = Winner::None;
		m_winnerSlot = 0;
		m_topScore = m_topSlot = 0;
		m_seq = 0;
		tf_gungame_server::OnMatchStart();	// P15cz.1
		memset( m_reach, 0, sizeof( m_reach ));
		const float now = gpGlobals->time;
		m_phase = Phase::Live;
		m_liveStart = now;
		m_liveEnd = now + m_timeLimitMin * 60.0f;
#ifdef TF_DEV_TESTS
		m_lastSuccess = m_lastFailed = 0;
#endif

		int boxes, armouries, bodies;
		CleanUpMapCommon( boxes, armouries, bodies );
		ALERT( at_console, "TFFFA restart removed boxes=%d armouries=%d bodies=%d\n", boxes, armouries, bodies );

		int players = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer())
				continue;
			p->pev->frags = 0;		// the per-player frags and deaths restart with the match
			p->m_iDeaths = 0;
			SendScoreInfo( p );
			if( !m_spawned[i] )
				continue;
			m_track.EndForRestart( p );
			players++;
			RespawnDead( p );
		}
		ALERT( at_console, "TFFFA start match=%d players=%d timelimit=%g fraglimit=%d t=%.1f\n", m_round, players, m_timeLimitMin, m_fragLimit, now );
		SendMission( nullptr, tf_mission_result::Result::None );	// the image of the last match goes
		SendRound( nullptr );
	}

	void EndMatch( const rules::Decision &d, const char *whyName )
	{
		m_phase = Phase::Ended;
		m_winner = d.winner;
		m_phaseEnd = gpGlobals->time + tdm::kEndSeconds;
#ifdef TF_DEV_TESTS
		m_endStart = gpGlobals->time;
#endif
		m_winnerSlot = d.winner == Winner::Player ? d.slot : 0;
		rules::PlayerScore s[32];
		const int n = Gather( s );
		if( d.winner == Winner::Player )
		{
			m_topSlot = d.slot;
			m_topScore = 0;
			for( int i = 0; i < n; i++ )
				if( s[i].slot == d.slot )
					m_topScore = s[i].frags;
		}
		else
		{
			const int slot = rules::Leader( s, n );
			m_topSlot = slot;
			m_topScore = 0;
			for( int i = 0; i < n; i++ )
				if( s[i].slot == slot )
					m_topScore = s[i].frags;
		}
		if( d.winner == Winner::Draw )
			UTIL_ClientPrintAll( HUD_PRINTCENTER, "Round draw" );
		if( d.winner == Winner::Player )
			ALERT( at_console, "TFFFA end match=%d winner=%d why=%s top=%d t=%.1f\n", m_round, d.slot, whyName, m_topScore, gpGlobals->time - m_liveStart );
		else
			ALERT( at_console, "TFFFA end match=%d winner=draw why=%s top=%d t=%.1f\n", m_round, whyName, m_topScore, gpGlobals->time - m_liveStart );
		SendRound( nullptr );
		SendMissionResults( d );
	}

	// the P15h image per human: the winner sees success, every other human failed (bots nothing); a draw shows no image
	void SendMissionResults( const rules::Decision &d )
	{
		if( d.winner != Winner::Player )
			return;
		int success = 0, failed = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || IsBotPlayer( p ))
				continue;
			const tf_mission_result::Result r = tf_mission_result::ResultForFfa( i == d.slot, false );
			SendMission( p, r );
			( r == tf_mission_result::Result::Success ? success : failed )++;
		}
#ifdef TF_DEV_TESTS
		m_lastSuccess = success;
		m_lastFailed = failed;
#endif
		ALERT( at_console, "TFMISSION round=%d winner=%s success=%d failed=%d\n", m_round, tf_round_rules::WinnerName( d.winner ), success, failed );
	}

	// D10: gather the spawn points of both classes with their distance to the nearest living other player; `ignoreEnemies` (the self-test) takes every distance as unbounded
	bool PickSpot( CBasePlayer *pl, bool ignoreEnemies, CBaseEntity *&spot, bool *telefragOut = nullptr, const char **classOut = nullptr )
	{
		static const char *kClasses[2] = { "info_player_deathmatch", "info_player_start" };
		CBaseEntity *spots[128];
		rules::SpawnCand cand[128];
		int n = 0;
		for( int c = 0; c < 2; c++ )
		{
			CBaseEntity *e = nullptr;
			while( n < 128 && ( e = UTIL_FindEntityByClassname( e, kClasses[c] )) != nullptr )
			{
				if( e->GetAbsOrigin() == g_vecZero )
					continue;
				spots[n] = e;
				float nearest = rules::kNoEnemy;
				if( !ignoreEnemies )
					for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
					{
						CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
						if( !p || !p->IsPlayer() || p == pl || !p->IsAlive())
							continue;
						const float dist = ( p->GetAbsOrigin() - e->GetAbsOrigin()).Length();
						if( dist < nearest )
							nearest = dist;
					}
				cand[n].nearestEnemy = nearest;
				cand[n].free = pl ? IsSpawnPointValid( pl, e ) != FALSE : true;
				n++;
			}
		}
		if( n == 0 )
			return false;
		int free = 0;
		for( int i = 0; i < n; i++ )
			if( cand[i].free )
				free++;
		bool telefrag = false;
		const int pick = rules::PickSpawn( cand, n, RANDOM_FLOAT( 0.0f, 0.9999f ), telefrag );
		if( pick < 0 )
			return false;
		spot = spots[pick];
		if( telefrag && pl )	// P15cg.5: every spot taken: the least crowded one (the farthest from the nearest living player); nobody is ever damaged by a spawn
			ALERT( at_console, "TFFFA spawn crowded player=%d class=%s nearest=%.0f spots=%d (least crowded spot, nobody damaged)\n", pl->entindex(), STRING( spot->pev->classname ), cand[pick].nearestEnemy, n );
		if( telefragOut )
			*telefragOut = telefrag;
		if( classOut )
			*classOut = STRING( spot->pev->classname );
		if( pl )
			ALERT( at_aiconsole, "TFFFA spawn player=%d class=%s nearest=%.0f free=%d telefrag=%d\n", pl->entindex(), STRING( spot->pev->classname ), cand[pick].nearestEnemy, free, telefrag ? 1 : 0 );
		return true;
	}

#ifdef TF_DEV_TESTS
public:
	// tf_dev_ffa_score <slot> <frags>: sets the frags and a new reach sequence number (the kill order), tells the clients
	void DevSetScore( int slot, int frags )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( slot );
		if( !p || !p->IsPlayer())
		{
			ALERT( at_console, "usage: tf_dev_ffa_score <player index> <frags>\n" );
			return;
		}
		p->pev->frags = frags;
		m_reach[slot] = ++m_seq;
		SendScoreInfo( p );
		rules::PlayerScore s[32];
		const int n = Gather( s );
		NoteLeader( s, n );
		ALERT( at_console, "TFFFA dev score player=%d frags=%d reach=%u\n", slot, frags, m_reach[slot] );
	}

	// kills `victim` with `killer` credited (null = the world), through the real Killed -> PlayerKilled path (the damage rules are bypassed)
	static void DevKill( CBasePlayer *victim, CBasePlayer *killer )
	{
		if( !victim || !victim->IsAlive())
			return;
		victim->pev->health = 0;
		victim->Killed( killer ? killer->pev : VARS( INDEXENT( 0 )), GIB_NEVER );
	}

	// tf_test_ffa (see TACTICAL_FORCE.md): needs free-for-all, a live match, living player 1 and two living bots
	void SelfTest( void )
	{
		int passed = 0, failed = 0;
		auto check = [&]( bool ok, const char *name ) { ( ok ? passed : failed )++; ALERT( at_console, "%s tf_test_ffa %s\n", ok ? "PASS" : "FAIL", name ); };
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( !host || !host->IsPlayer() || !host->IsAlive() || m_phase != Phase::Live )
		{
			ALERT( at_console, "tf_test_ffa: needs a living player 1 in a live match\n" );
			return;
		}
		CBasePlayer *botA = nullptr, *botB = nullptr;
		for( int i = 2; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || !p->IsAlive())
				continue;
			if( !botA ) botA = p;
			else if( !botB ) botB = p;
		}
		if( !botA || !botB )
		{
			ALERT( at_console, "tf_test_ffa: needs two living bots\n" );
			return;
		}

		bool noTeam = !HasTeams();
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && ( p->m_tfTeam != tf_teams::Team::Unassigned || p->m_szTeamName[0] || p->pev->team != 0 ))
				noTeam = false;
		}
		check( noTeam, "HasTeams is false and every player is Unassigned (no team name, pev->team 0)" );
		check( g_pGameRules->PlayerRelationship( botA, botB ) == GR_NOTTEAMMATE && g_pGameRules->PlayerRelationship( botA, host ) == GR_NOTTEAMMATE
			&& g_pGameRules->PlayerRelationship( host, botA ) == GR_NOTTEAMMATE, "PlayerRelationship is GR_NOTTEAMMATE for bot-bot, bot-host and host-bot" );
		check( tf_bot_perception::IsHostile( botA, botB ) && tf_bot_perception::IsHostile( botA, host ) && tf_bot_perception::IsHostile( botB, botA ), "a bot sees every other living player as hostile" );
		check( !tf_bot_perception::IsHostile( botA, botA ), "a bot is never hostile to himself" );

		// the protection of the spawns that just happened must not hide the damage rule
		EndProtect( host, "dev" );
		EndProtect( botA, "dev" );
		EndProtect( botB, "dev" );
		check( mp_friendlyfire_cvar.value == 0.0f && g_pGameRules->FPlayerCanTakeDamage( botB, botA ) && g_pGameRules->FPlayerCanTakeDamage( botA, botB ) && g_pGameRules->FPlayerCanTakeDamage( host, botA )
			&& g_pGameRules->FPlayerCanTakeDamage( botA, host ), "a player damages every other player with mp_friendlyfire 0 (no teams)" );
		check( !FPlayerCanRespawn( host, true ), "FPlayerCanRespawn is always false" );
		check( WeaponStayTime( 120.0f ) == 15.0f && WeaponStayTime( 0.0f ) == 15.0f, "a dropped weapon stays 15 s in free-for-all (the setting is ignored)" );

		check( CorpseStayTime() == 5.0f && CorpseStayTime() < tdm::kRespawnDelay, "P15bm.1 a dead body is hidden 5 s after the death, before the 7 s respawn" );
		RespawnDead( host );
		check( IsSpawnProtected( host ), "a respawned player is protected" );
		check( host->pev->renderfx == kRenderFxGlowShell && host->pev->renderamt == tdm::kGlowAmount && host->pev->rendermode == kRenderNormal
			&& (int)host->pev->rendercolor.x == 255 && (int)host->pev->rendercolor.y == 255 && (int)host->pev->rendercolor.z == 255, "the glow shell is white, amount 16" );
		check( !FPlayerCanTakeDamage( host, botA, true ), "an enemy cannot hurt the protected player" );
		check( FPlayerCanTakeDamage( botB, host, true ), "the protected player hurts an unprotected enemy (his damage counts)" );
		m_protectStart[1] = gpGlobals->time - 10.0f;
		m_track.Update( gpGlobals->time, ProtectSeconds(), nullptr, RespawnOne, this );
		check( !IsSpawnProtected( host ) && host->pev->renderfx == kRenderFxNone && host->pev->renderamt == 0, "the protection ends and the glow is cleared" );
		check( FPlayerCanTakeDamage( host, botA, true ), "after the protection an enemy hurts him" );

		// scoring through the real Killed path
		const float mine = host->pev->frags;
		const unsigned reachBefore = m_reach[1];
		DevKill( botA, host );
		check( host->pev->frags == mine + 1 && m_reach[1] > reachBefore, "a kill of another player adds 1 frag and a later reach" );
		const float botFrags = botB->pev->frags;
		DevKill( botB, botB );
		check( botB->pev->frags == botFrags, "a suicide changes no frags (never subtracts)" );
		const float hostFrags = host->pev->frags;
		DevKill( host, nullptr );
		check( host->pev->frags == hostFrags, "a world death changes no frags" );
		RespawnDead( host );
		EndProtect( host, "dev" );
		const Phase live = m_phase;
		m_phase = Phase::Ended;
		const float botAFrags = botA->pev->frags;
		DevKill( host, botA );
		check( botA->pev->frags == botAFrags, "a kill in the end screen changes no frags" );
		RespawnDead( host );
		EndProtect( host, "dev" );
		check( !FPlayerCanTakeDamage( host, botB, true ), "the end screen blocks player damage" );
		m_phase = live;

		// spawn picks use both classes (the enemies ignored so that every free spot is reachable)
		int death = 0, start = 0;
		for( int k = 0; k < 16; k++ )
		{
			CBaseEntity *spot = nullptr;
			const char *cls = nullptr;
			if( PickSpot( host, true, spot, nullptr, &cls ) && cls )
				( !strcmp( cls, "info_player_start" ) ? start : death )++;
		}
		bool mapBoth = false;
		{
			CBaseEntity *a = UTIL_FindEntityByClassname( nullptr, "info_player_deathmatch" ), *b = UTIL_FindEntityByClassname( nullptr, "info_player_start" );
			mapBoth = a && b;
		}
		check( !mapBoth || ( death > 0 && start > 0 ), "16 spawn picks use spawn points of both classes (map has both)" );
		{
			CBaseEntity *spot = nullptr;
			check( PickSpot( host, false, spot ) && spot != nullptr, "a spawn pick away from the enemies finds a spot" );
		}

		// jointeam
		const tf_teams::Team before = host->m_tfTeam;
		check( ClientCommand( host, "jointeam" ) && host->m_tfTeam == before && host->m_tfTeam == tf_teams::Team::Unassigned, "jointeam is answered (no teams) and changes nothing" );
		check( !ClientCommand( host, "nosuchcommand" ), "another command is not handled" );

		// decisions through the real think
		const int roundBefore = m_round;
		int humans = 0;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && !IsBotPlayer( p ))
				humans++;
		}
		rules::PlayerScore sc[32];
		const int limit = m_fragLimit;
		tf_locked_server::ClearCapturedMatchEnds();
		tf_locked_server::CaptureMatchEnd( true );	// P15ax.3: the match end hands over to the map change; the self-test records the request and stays on its map
		DevSetScore( 1, limit );
		RoundThink();
		check( m_phase == Phase::Ended && m_winner == Winner::Player && m_winnerSlot == 1 && m_topSlot == 1 && m_topScore == limit, "a player at the frag limit ends the match at once and wins" );
		check( m_lastSuccess == 1 && m_lastFailed == humans - 1, "the winner sees mission_success, every other human mission_failed" );
		m_phaseEnd = gpGlobals->time - 0.1f;
		RoundThink();
		check( m_phase == Phase::Ended && tf_locked_server::CapturedMatchEnds() == 1, "after the end pause the match hands over to the map change (one request, no restart on the same map)" );
		RoundThink();
		check( tf_locked_server::CapturedMatchEnds() == 1, "the hand-over is asked for once" );
		StartMatch();	// P15ax.3: the self-test starts the next match itself to continue its later cases
		check( m_phase == Phase::Live && m_round == roundBefore + 1 && host->pev->frags == 0 && host->m_iDeaths == 0 && botA->pev->frags == 0 && botB->pev->frags == 0 && m_topSlot == 0, "the next match (started by the self-test) zeroes frags and deaths" );
		check( IsSpawnProtected( host ) && host->IsAlive(), "in the next match every player is respawned and protected" );
		// time out: a tie goes to the player who reached the score first
		DevSetScore( botA->entindex(), 5 );
		DevSetScore( botB->entindex(), 5 );
		m_liveEnd = gpGlobals->time;
		RoundThink();
		check( m_phase == Phase::Ended && m_winner == Winner::Player && m_winnerSlot == botA->entindex(), "clock out, a tie: the player who reached the score first wins" );
		check( m_lastSuccess == 0 && m_lastFailed == humans, "a bot won: every human sees mission_failed" );
		m_phaseEnd = gpGlobals->time - 0.1f;
		RoundThink();
		check( m_phase == Phase::Ended && tf_locked_server::CapturedMatchEnds() == 2, "the tie-break win hands over to the map change too" );
		StartMatch();	// the self-test continues in a new match
		// time out, nobody scored: a draw
		m_liveEnd = gpGlobals->time;
		RoundThink();
		check( m_phase == Phase::Ended && m_winner == Winner::Draw && m_winnerSlot == 0, "clock out, nobody scored: a draw (no image)" );
		check( m_lastSuccess == 0 && m_lastFailed == 0, "a draw sends no mission image" );
		m_phaseEnd = gpGlobals->time - 0.1f;
		RoundThink();
		check( m_phase == Phase::Ended && tf_locked_server::CapturedMatchEnds() == 3, "the draw hands over to the map change" );
		StartMatch();	// the self-test continues in a new match
		tf_locked_server::CaptureMatchEnd( false );
		check( m_phase == Phase::Live, "the self-test's own next match is live" );

		// a disconnect clears the slot (the leader leaves)
		DevSetScore( botB->entindex(), 7 );
		check( m_topSlot == botB->entindex() && m_topScore == 7, "the leader is the top scorer (TFRound top slot and score)" );
		const int slot = botB->entindex();
		m_track.OnSpawn( botB, true, ProtectSeconds());
		check( IsSpawnProtected( botB ), "a protected bot is protected" );
		ClientDisconnected( botB );
		check( !IsSpawnProtected( botB ) && m_reach[slot] == 0 && m_model[slot] == 0 && !m_spawned[slot] && botB->pev->renderfx == kRenderFxNone, "a disconnect clears the protection, the glow, the reach and the model pick" );
		m_spawned[slot] = true;	// the bot stays in this game: the test only simulated the disconnect
		botB->pev->frags = 0;
		SendScoreInfo( botB );
		{
			const int n = Gather( sc );
			NoteLeader( sc, n );
		}
		check( m_topSlot != slot, "the leader's disconnect hands the top slot on" );
		ALERT( at_console, "tf_test_ffa: %d passed, %d failed\n", passed, failed );
	}

private:
	// ends the protection of a player who has one (the tracker logs every end)
	void EndProtect( CBasePlayer *pl, const char *why ) { if( Slot( pl ) >= 0 && m_protectUntil[Slot( pl )] > 0.0f ) m_track.EndProtect( pl, why ); }
#endif
};

#ifdef TF_DEV_TESTS
static CFreeForAllMode *DevMode( const char *cmd )
{
	ITfGameMode *m = tf_mode::Active();
	if( !m || m->Kind() != tf_game_mode::Mode::FreeForAll )
	{
		ALERT( at_console, "%s: the game mode is not free-for-all\n", cmd );
		return nullptr;
	}
	return static_cast<CFreeForAllMode *>( m );
}

static void Cmd_DevScore_f( void )
{
	if( CFreeForAllMode *m = DevMode( "tf_dev_ffa_score" ))
		m->DevSetScore( atoi( CMD_ARGV( 1 )), atoi( CMD_ARGV( 2 )));
}

static void Cmd_DevKill_f( void )
{
	if( !DevMode( "tf_dev_ffa_kill" ))
		return;
	CBasePlayer *v = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	const int ki = atoi( CMD_ARGV( 2 ));
	CBasePlayer *k = ki > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( ki ) : nullptr;	// 0 = the world
	if( !v || !v->IsPlayer() || !v->IsAlive() || ( ki > 0 && ( !k || !k->IsPlayer())))
	{
		ALERT( at_console, "usage: tf_dev_ffa_kill <living victim index> <killer index, 0 = the world>\n" );
		return;
	}
	CFreeForAllMode::DevKill( v, k );
}

static void Cmd_TestFfa_f( void )
{
	if( CFreeForAllMode *m = DevMode( "tf_test_ffa" ))
		m->SelfTest();
}
#endif

namespace tf_ffa_mode
{
ITfGameMode *Create( void )
{
	return new CFreeForAllMode;
}

void RegisterCvars( void )
{
	CVAR_REGISTER( &mp_ffa_timelimit_cvar );
	CVAR_REGISTER( &mp_ffa_fraglimit_cvar );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_ffa_protect_seconds_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_dev_ffa_score", Cmd_DevScore_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_ffa_kill", Cmd_DevKill_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_ffa", Cmd_TestFfa_f );
#endif
}
}
