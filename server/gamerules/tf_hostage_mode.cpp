/*
tf_hostage_mode.cpp - Tactical Force P15cm.1: the hostage rescue game mode (see tf_hostage_mode.h)
Team rounds on cs_ maps decided by tf_round_rules::DecideHostage: every living hostage rescued -> Special Force; every hostage dead -> the last killer's team loses; every Rebel or every
Special Force dead; the clock out with a living hostage not rescued -> Rebels. The hostages are put back from the map's records at every round start (tf_hostage_server).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "enginecallback.h"
#include "tf_hostage_mode.h"
#include "tf_team_round_mode.h"
#include "tf_map_reset.h"
#include "tf_round_rules.h"
#include "tf_hostage_rules.h"
#include "tf_hostage_ban.h"
#include "tf_hostage_server.h"
#include "tf_ghost_server.h"
#include "tf_hostage_spawn_server.h"
#include "tf_hostage_spawn.h"
#include "npc/npc_hostage.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

class CHostageMode : public CTeamRoundModeBase
{
public:
	CHostageMode() { tf_hostage_server::Clear(); tf_hostage_spawn_server::Clear(); }	// created in InstallGameRules (worldspawn), before the map's entities: the records of this map start empty
	tf_game_mode::Mode Kind() const override { return tf_game_mode::Mode::HostageRescue; }
	const char *GetGameDescription() const override { return "Tactical Force - Hostage Rescue"; }
	bool KeepsHostages() const override { return true; }
	bool SpectatorWaitsForNextRound( void ) const override { return true; }	// P15cv.4 (Q14, H134): a team-less spectator of a Live round cannot join it

	// P15cv.1 (H121, H122; replaces P15ct.3's always-reversed spawns): on a map with hostages Special Force start at their own spawns unless those are too far from the hostages (then at the map's Rebel spawns, beside them),
	// the Rebels at random points in a band round the rescue zones
	bool Swapped() const { return tf_hostage_server::RecordCount() > 0; }	// a map with hostages
	const char *SpawnClassFor( tf_teams::Team t ) const override
	{
		return tf_hostage_spawn::SpawnClassFor( Kind(), Swapped(), tf_hostage_spawn_server::Count() > 0, tf_hostage_spawn_server::SfSwapped(), t );
	}
	int SpotStart( Team team, int count, int cursor ) override
	{
		return team == Team::Rebel && Swapped() && count > 0 ? RANDOM_LONG( 0, count - 1 ) : cursor;	// a random free point at every Rebel spawn: the Rebels start in different places each round
	}
	bool GetPlayerSpawnSpot( CBasePlayer *pl, CBaseEntity *&spot ) override
	{
		tf_hostage_spawn_server::EnsureBuilt();
		const bool ok = CTeamRoundModeBase::GetPlayerSpawnSpot( pl, spot );
		if( ok && spot )
		{
			// P15cv.1: where a Rebel starts measured against the band of the step the points were built at (a Special Force start is judged by its class)
			tf_hostage_spawn::Metrics mt = {};
			const bool measured = pl->m_tfTeam == Team::Rebel && tf_hostage_spawn_server::Measure( spot->GetAbsOrigin(), mt );
			ALERT( at_aiconsole, "TFHOSTAGE spawn player=%d team=%s source=%s dist-zone=%.1f swap=%d%s\n", pl->entindex(), pl->m_tfTeam == Team::Rebel ? "rebel" : "sf", tf_hostage_spawn_server::SpotSourceName( spot ),
				tf_hostage_spawn_server::ZoneDistanceM( spot->GetAbsOrigin()), tf_hostage_spawn_server::SfSwapped() ? 1 : 0, "" );
			if( measured )
				ALERT( at_aiconsole, "TFHOSTAGE spawn-band player=%d zone-route=%.1f sf-route=%.1f sf-flat=%.1f hostage=%.1f sight=%d step-fit=%d band-step=%d\n", pl->entindex(), mt.zoneRouteM, mt.sfRouteM, mt.sfFlatM, mt.hostageM,
					mt.sfSight ? 1 : 0, tf_hostage_spawn::StepOf( mt ), tf_hostage_spawn_server::BandStep());
		}
		return ok;
	}

	// P15cm.7b (H48), P15cq.1 (H54-H56): the loadout of a Rebel holds only secondaries, shotguns, sub machine guns, the knife and the shield, no grenade (P15cv.2 H131); Special Force carries everything, the frag too (H133)
	bool WeaponBanned( const CBasePlayer *pl, int weaponId ) const override
	{
		if( CTeamRoundModeBase::WeaponBanned( pl, weaponId ))	// a Ghost match's own rule
			return true;
		return HostageVerdictBans( pl, weaponId, tf_hostage_ban::Use::Loadout );
	}
	// P15cq.1 (H56): a Rebel picks up any weapon but the frag (the Ghost rule still applies); Special Force picks up anything (P15cv.2 H131, H133)
	bool PickupBanned( const CBasePlayer *pl, int weaponId ) const override
	{
		if( CTeamRoundModeBase::WeaponBanned( pl, weaponId ))
			return true;
		return HostageVerdictBans( pl, weaponId, tf_hostage_ban::Use::Pickup );
	}
	static bool HostageVerdictBans( const CBasePlayer *pl, int weaponId, tf_hostage_ban::Use use )
	{
		if( !pl )
			return false;
		// P15cu.6 (human 2026-12-30: "in cs_ maps I didn't see a Ghost use a flashbang"): a ghost's kit is the Ghost rule's (knife, flashbangs, armour), so the hostage round's Rebel list
		// (no flashbang) must not take his flashbang away; the Ghost rule itself (above) still bans everything else
		if( tf_ghost_server::IsGhostTeam( pl ))
			return false;
		const tf_hostage_ban::Team team = pl->m_tfTeam == tf_teams::Team::Rebel ? tf_hostage_ban::Team::Rebel : ( pl->m_tfTeam == tf_teams::Team::SpecialForce ? tf_hostage_ban::Team::SpecialForce : tf_hostage_ban::Team::Other );
		const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
		return we && tf_hostage_ban::Banned( team, we->weaponClass, tf_hostage_ban::IsExplosiveGrenade( weaponId ), use );
	}

	// no bomb mission (the bots' mission code needs bomb sites), but the real phase, round and clock: the bots respect the freeze and the restart (the hostage tasks are P15cm.6)
	void GetMissionFacts( tf_bot::MissionFacts &out ) const override
	{
		out.hasMission = false;
		out.round = m_round;
		out.phase = m_phase == Phase::Freeze ? tf_bot::Phase::Freeze : ( m_phase == Phase::Live ? tf_bot::Phase::Live : ( m_phase == Phase::Ended ? tf_bot::Phase::Ended : tf_bot::Phase::Idle ));
		out.roundLeft = m_phase == Phase::Live ? ( m_liveEnd > gpGlobals->time ? m_liveEnd - gpGlobals->time : 0.0f ) : 0.0f;
		out.bombState = 0;
		out.bombLeft = 0.0f;
		out.hostageRound = true;	// P15cm.6: the bots play the hostage rescue (tf_bot_hostage_run.cpp)
		CBaseEntity *alive[tf_hostage_server::kMaxRecords];
		out.hostagesAlive = tf_hostage_server::HostageEntitiesFrame( alive, tf_hostage_server::kMaxRecords );
		out.hostagesRescued = tf_hostage_server::RescuedCount();
	}

	void OnLevelStart() override
	{
		tf_map_reset::Seal();	// P15j: the entities the round restart puts back
		tf_hostage_server::BeginMap();
	}

	void Think() override
	{
		CTeamRoundModeBase::Think();
		tf_hostage_server::CountsFrame();	// P15cv.3 (H129): the counters go to Special Force and team-less spectators only; a client that switched team is brought up to date
#ifdef TF_DEV_TESTS
		TestThink();
#endif
	}

	void OnHostageKilled( CBaseEntity *hostage, CBaseEntity *attacker ) override
	{
		tf_hostage_server::OnKilled( hostage, attacker );
		CheckRoundNow();	// the last hostage ends the round in its own frame
	}

	void OnHostageRescued( CBaseEntity *hostage, CBasePlayer *leader ) override
	{
		tf_hostage_server::OnRescued( hostage, leader );
		CheckRoundNow();
	}

protected:
	tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) override
	{
		return tf_round_rules::DecideHostage( c, tf_hostage_server::Counts(), clockExpired, true );
	}
	const char *MatchKind( void ) const override { return "hostage-rescue"; }

	// P15cm.5, P15cv.3 (H129): the centre text of the three hostage reasons, shown to everyone as the round ends (any other reason: nothing here, the mission-result images and "Round draw" of the base stay)
	void EndText( const tf_round_rules::Decision &d )
	{
		const char *text = tf_hostage_rules::RoundEndText( d.why );
		if( !text )
			return;
		UTIL_ClientPrintAll( HUD_PRINTCENTER, text );
		ALERT( at_console, "TFHOSTAGE end-text why=%s\n", tf_round_rules::WhyName( d.why ));
	}

	// every hostage back at its map position, alive, at full health, not following (a dead one's corpse goes with the rest)
	int OnRoundCleanup( void ) override
	{
		return tf_hostage_server::ResetRound();
	}

	void OnRoundTick( void ) override
	{
	}

	void OnRoundLive( void ) override
	{
		tf_hostage_server::OnRoundLive();	// P15ct.8 (H109): no zone run in the first 10 s of the Live phase
	}

	void OnRoundBegun( void ) override
	{
		tf_hostage_server::OnRoundBegun();	// P15cm.4: after the respawns AND the bots' kit (tf_bot_manager::OnRoundStart gives it): the last-hostage penalty, then the refusal rolls
	}

	// P15cm.5: a late joiner learns the hostage counts at once (the round itself comes from SendRound)
	void SendModeState( CBasePlayer *pl ) override
	{
		tf_hostage_server::SendCounts( pl );
	}

	void OnRoundEnded( const tf_round_rules::Decision &d ) override
	{
		EndText( d );
		const tf_round_rules::HostageCounts h = tf_hostage_server::Counts();
		ALERT( at_console, "TFHOSTAGE end why=%s winner=%s hostages=%d alive=%d rescued=%d dead=%d target=%d first=%d\n", tf_round_rules::WhyName( d.why ), tf_round_rules::WinnerName( d.winner ),
			h.total, h.alive, h.rescued, h.dead, h.target, (int)h.first);
#ifdef TF_DEV_TESTS
		m_endWinner = d.winner;
		m_endWhy = d.why;
		m_endRound = m_round;
#endif
	}

#ifdef TF_DEV_TESTS
public:
	int m_endRound = -1;	// the round number the last round end belongs to
	Winner m_endWinner = Winner::None;
	tf_round_rules::Why m_endWhy = tf_round_rules::Why::None;
	// the scripted stages of tf_test_hostage (one TFHOSTAGETEST line each)
	struct Pending { const char *stage; float at, deadline; Winner winner; tf_round_rules::Why why; int kind; int round; int total; } m_pend = {};
	char m_stageName[32] = {};	// the stage name outlives the console command that gave it
	int m_fragSlot = 0, m_fragExpect = 0;	// P15cv.3 (AC3): the killer's slot and the frag change a stage expects (0 = nothing checked)
	float m_fragBefore = 0.0f;
	void RunStage( const char *what );
	void TestThink( void );
	// P15cv.4 (Q14, H134): the stage `spectator`: the human host becomes a team-less spectator in a Live round, is put on a team at once, must not spawn (at 5 s into the round the old 20 s window would have
	// let him in), and spawns in the next round
	struct SpecStage { int step; float at; int slot; int round; float into; } m_spec = {};
	void SpectatorStep( void );
	void Report( const char *stage, bool ok, const char *fmt = "", ... );
	void ClockOut( void ) { DevSetClock( 1.0f ); }
	void SetStage( const char *what ) { strncpy( m_stageName, what, sizeof( m_stageName ) - 1 ); }
#endif
};

#ifdef TF_DEV_TESTS
namespace tf_hostage_test { void Think( void ); bool Run( const char *what ); void RegisterCommands( void ); }
void TF_BotHostageTestFrame( void );	// P15cm.6: server/bot/tf_bot_hostage_test.cpp
static const char *SpMp( void ) { return gpGlobals->maxClients > 1 ? "multiplayer" : "single-player"; }

void CHostageMode::Report( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[200];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFHOSTAGETEST %s %s: %s %s\n", SpMp(), stage, ok ? "ok" : "FAIL", buf );
}

static CBasePlayer *PlayerOfTeam( tf_teams::Team t, bool alive )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->m_tfTeam == t && ( !alive || p->IsAlive()))
			return p;
	}
	return nullptr;
}

// kind 0: the round must have ended with winner / why; kind 1: the next round started with every hostage alive at its record
void CHostageMode::TestThink( void )
{
	tf_hostage_test::Think();
	TF_BotHostageTestFrame();
	if( m_spec.step > 0 && gpGlobals->time >= m_spec.at )
		SpectatorStep();
	if( !m_pend.stage || gpGlobals->time < m_pend.at )
		return;
	if( m_pend.kind == 0 )
	{
		const bool ended = m_endRound == m_pend.round;	// the round may be over and the next one begun by the time the check runs
		if( !ended && gpGlobals->time < m_pend.deadline )
			return;
		const tf_round_rules::HostageCounts h = tf_hostage_server::Counts();
		float fragNow = 0.0f;
		if( m_fragSlot > 0 )
		{
			CBasePlayer *fp = (CBasePlayer *)UTIL_PlayerByIndex( m_fragSlot );
			fragNow = fp ? fp->pev->frags : m_fragBefore;
		}
		const int fragDelta = m_fragSlot > 0 ? (int)( fragNow - m_fragBefore ) : 0;
		Report( m_pend.stage, ended && m_endWinner == m_pend.winner && m_endWhy == m_pend.why && ( m_fragSlot <= 0 || fragDelta == m_fragExpect ), "winner=%s why=%s hostages=%d alive=%d rescued=%d dead=%d target=%d frag-delta=%d expect=%d slot=%d",
			tf_round_rules::WinnerName( ended ? m_endWinner : Winner::None ), tf_round_rules::WhyName( ended ? m_endWhy : tf_round_rules::Why::None ), h.total, h.alive, h.rescued, h.dead, h.target, fragDelta, m_fragExpect, m_fragSlot );
		m_fragSlot = 0;
	}
	else if( m_pend.kind == 2 )
	{
		// P15cm.5 hud-rescue / hud: m_pend.round = the dead count and m_pend.total = the rescued count expected
		const tf_round_rules::HostageCounts c = tf_hostage_server::Counts();
		if( c.rescued < m_pend.total && gpGlobals->time < m_pend.deadline )
			return;
		int sa = 0, sr = 0, sd = 0, sk = 0;
		const bool sent = tf_hostage_server::DevLastSent( sa, sr, sd, sk );
		Report( m_pend.stage, sent && c.rescued == m_pend.total && c.dead == m_pend.round && sa == c.alive && sr == c.rescued && sd == c.dead, "alive=%d rescued=%d dead=%d; last sent alive=%d rescued=%d dead=%d killer=%d", c.alive, c.rescued, c.dead, sa, sr, sd, sk );
	}
	else
	{
		const bool next = m_round > m_pend.round && m_phase != Phase::Ended;
		if( !next && gpGlobals->time < m_pend.deadline )
			return;
		const tf_round_rules::HostageCounts h = tf_hostage_server::Counts();
		CBaseEntity *ents[tf_hostage_server::kMaxRecords];
		const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
		bool full = n == h.total;
		for( int i = 0; i < n; i++ )
			full = full && ents[i]->pev->health >= tf_hostage_rules::kHealth - 0.5f && ents[i]->pev->deadflag == DEAD_NO;
		CNpcHostage *first = n > 0 ? dynamic_cast<CNpcHostage *>( ents[0] ) : nullptr;
		Report( m_pend.stage, next && full && h.total == m_pend.total && h.rescued == 0 && h.dead == 0 && ( !first || !first->Leader()), "round=%d->%d hostages=%d alive=%d rescued=%d dead=%d at-full-health=%d",
			m_pend.round, m_round, h.total, h.alive, h.rescued, h.dead, full ? 1 : 0 );
	}
	m_pend.stage = nullptr;
}

void CHostageMode::SpectatorStep( void )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( m_spec.slot );
	if( !p || !p->IsPlayer() )
	{
		Report( "spectator", false, "the host is gone" );
		m_spec.step = 0;
		return;
	}
	if( m_spec.step == 1 )		// the host has been team-less for a moment: the mode must have noted him
	{
		const bool noted = m_spectated[m_spec.slot];
		const bool asked = RequestTeam( p, 1, "dev-spectator" );	// jointeam: accepted
		Report( "spectator-noted", noted && asked && m_phase == Phase::Live, "host %d team-less in a Live round (%.1f s in): noted=%d jointeam accepted=%d", m_spec.slot, gpGlobals->time - m_liveStart, noted ? 1 : 0, asked ? 1 : 0 );
		m_spec.step = 2;
		m_spec.at = gpGlobals->time + 0.5f;
	}
	else if( m_spec.step == 2 )	// he is on a team now, within the first 20 s: he must still be out of the round, and dead (not spawned)
	{
		const bool waits = !m_inRound[m_spec.slot] && !p->IsAlive() && p->m_tfTeam == Team::Rebel;
		Report( "spectator-waits", waits && m_phase == Phase::Live && m_round == m_spec.round, "host %d on team %d, %.1f s into the round (inside the 20 s window): inRound=%d alive=%d", m_spec.slot, (int)p->m_tfTeam,
			gpGlobals->time - m_liveStart, m_inRound[m_spec.slot] ? 1 : 0, p->IsAlive() ? 1 : 0 );
		DevEndRound();	// the next round takes him in
		m_spec.step = 3;
		m_spec.at = gpGlobals->time + 0.5f;
		m_spec.into = gpGlobals->time;
	}
	else	// step 3: wait for the next round (any round after the first)
	{
		const bool next = m_round > m_spec.round && m_phase != Phase::Ended;
		if( !next && gpGlobals->time - m_spec.into < 40.0f )
		{
			m_spec.at = gpGlobals->time + 0.5f;
			return;
		}
		Report( "spectator-next", next && m_inRound[m_spec.slot] && p->IsAlive() && !m_spectated[m_spec.slot], "round %d -> %d: host inRound=%d alive=%d spectated-flag=%d", m_spec.round, m_round, m_inRound[m_spec.slot] ? 1 : 0, p->IsAlive() ? 1 : 0,
			m_spectated[m_spec.slot] ? 1 : 0 );
		m_spec.step = 0;
	}
}

void CHostageMode::RunStage( const char *what )
{
	const tf_round_rules::HostageCounts h = tf_hostage_server::Counts();
	if( !strcmp( what, "zone-put" ))
	{
		// P15cv.4 (screenshots): zone-put [n] puts the first human next to the centre of rescue zone n (default 0), for a minimap shot of the zone shape
		const int zi = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 0;
		Vector c;
		CBasePlayer *host = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !host; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && !FBitSet( p->pev->flags, FL_FAKECLIENT ))
				host = p;
		}
		const bool ok = host && tf_hostage_server::ZoneCentre( zi, c );
		if( ok )
		{
			UTIL_SetOrigin( host, c + Vector( 0, 0, 24 ));
			host->pev->velocity = g_vecZero;
		}
		Report( "zone-put", ok, "zone %d of %d: host %d at (%.0f %.0f %.0f)", zi, tf_hostage_server::ZoneCount(), host ? host->entindex() : 0, ok ? c.x : 0.0f, ok ? c.y : 0.0f, ok ? c.z : 0.0f );
		return;
	}
	if( !strcmp( what, "spectator" ))
	{
		CBasePlayer *host = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !host; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && !FBitSet( p->pev->flags, FL_FAKECLIENT ) && p->m_tfTeam != Team::Unassigned )
				host = p;
		}
		const float into = gpGlobals->time - m_liveStart;
		if( !host || m_phase != Phase::Live || into >= tf_round_rules::kLateSpawnWindow - 5.0f )
		{
			Report( "spectator", false, "needs a human on a team in a Live round less than 15 s old (host=%d phase=%d into=%.1f): run tf_dev_round_restart, then the stage", host ? host->entindex() : 0, (int)m_phase, into );
			return;
		}
		m_spec.slot = host->entindex();
		m_spec.round = m_round;
		if( host->IsAlive())
		{
			const float frags = host->pev->frags;
			const int deaths = host->m_iDeaths;
			host->pev->health = 0;
			host->Killed( host->pev, GIB_NEVER );
			host->pev->frags = frags;
			host->m_iDeaths = deaths;
		}
		host->m_tfTeam = Team::Unassigned;	// he switches to spectator mid-round
		m_spec.step = 1;
		m_spec.at = gpGlobals->time + 2.5f;	// long enough for a screenshot of the team-less spectator's minimap
		return;
	}
	if( !strcmp( what, "status" ))
	{
		ALERT( at_console, "TFHOSTAGETEST %s status: ok mode=hostage-rescue round=%d phase=%d zones=%d hostages=%d alive=%d rescued=%d dead=%d\n", SpMp(), m_round, (int)m_phase, tf_hostage_server::ZoneCount(),
			h.total, h.alive, h.rescued, h.dead );
		return;
	}
	if( !strcmp( what, "zones" ))
	{
		Vector c, farPt;
		const bool have = tf_hostage_server::ZoneCount() > 0 && tf_hostage_server::ZoneCentre( 0, c );
		farPt = have ? c + Vector( 9000.0f, 9000.0f, 9000.0f ) : Vector( 0, 0, 0 );
		Report( "zones", have && tf_hostage_server::InRescueZone( c ) && !tf_hostage_server::InRescueZone( farPt ), "zones=%d centre-inside=%d farPt-inside=%d", tf_hostage_server::ZoneCount(),
			have ? tf_hostage_server::InRescueZone( c ) : 0, have ? tf_hostage_server::InRescueZone( farPt ) : 0 );
		return;
	}
	if( !strncmp( what, "spawns", 6 ) || !strcmp( what, "spawngen" ))	// P15ct.3: the spawn checks read the positions at the start of a round (any phase)
	{
		tf_hostage_test::Run( what );
		return;
	}
	if( m_phase != Phase::Live || h.total <= 0 || h.alive <= 0 )
	{
		Report( what, false, "needs a Live round with a living hostage (phase=%d hostages=%d alive=%d)", (int)m_phase, h.total, h.alive );
		return;
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	if( !strcmp( what, "killone" ))
	{
		// the world kills the first living hostage (the round goes on while others live): its corpse must settle on the floor
		const int before = h.alive;
		if( n > 0 )
			ents[0]->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		const tf_round_rules::HostageCounts after = tf_hostage_server::Counts();
		Report( "killone", n > 0 && after.alive == before - 1 && after.dead == h.dead + 1, "ent=%d alive %d->%d dead %d->%d origin=(%.0f %.0f %.0f)", n > 0 ? ents[0]->entindex() : 0, before, after.alive, h.dead, after.dead,
			n > 0 ? ents[0]->pev->origin.x : 0.0f, n > 0 ? ents[0]->pev->origin.y : 0.0f, n > 0 ? ents[0]->pev->origin.z : 0.0f );
		return;
	}
	if( !strcmp( what, "reset" ))
	{
		// one hostage dies, the round is called off; the next round must have every hostage alive again, at full health
		if( n > 0 )
			ents[0]->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		if( m_phase == Phase::Live )
			DevEndRound();
		SetStage( what );
		m_pend = { m_stageName, gpGlobals->time + 0.2f, gpGlobals->time + 30.0f, Winner::None, tf_round_rules::Why::None, 1, m_round, h.total };
		return;
	}
	if( !strcmp( what, "mem-end" ))
	{
		// P15cm.4: the round is called off with every hostage as it is (the memory stages ran in it); the next round must start with every hostage back
		if( m_phase == Phase::Live )
			DevEndRound();
		SetStage( what );
		m_pend = { m_stageName, gpGlobals->time + 0.2f, gpGlobals->time + 30.0f, Winner::None, tf_round_rules::Why::None, 1, m_round, h.total };
		return;
	}
	if( !strcmp( what, "rescue" ) || !strcmp( what, "rescuehalf" ) || !strcmp( what, "sametick" ))
	{
		// rescue: every living hostage into the zone; rescuehalf: just enough for the target (Special Force win, hostages-rescued); sametick (P15cv.3, AC1): the Rebels' target and the Special Force
		// target reached in one frame: target - 1 hostages are killed by the world first, then one more is killed and the rescuers move into the zone in the same frame: the kill is recorded first (Rebel / hostages-killed)
		const bool half = strcmp( what, "rescue" ) != 0, same = !strcmp( what, "sametick" );
		Vector c;
		CBasePlayer *leader = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !leader; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce )
				leader = p;
		}
		if( !leader || !tf_hostage_server::ZoneCentre( 0, c ))
		{
			Report( "rescue", false, "needs a living Special Force player and a rescue zone" );
			return;
		}
		int move = n, victims = 0;
		if( half && !same )
			move = h.target - h.rescued > 0 ? h.target - h.rescued : 1;
		if( same )
		{
			victims = h.target - h.dead;	// kills still needed (the last one is the same-frame kill)
			move = h.target - h.rescued;
			if( victims < 1 || move < 1 || victims + move > n )
			{
				Report( what, false, "needs %d victims and %d rescuers among %d living hostages (target %d)", victims, move, n, h.target );
				return;
			}
			for( int i = 0; i < victims - 1; i++ )
				ents[n - 1 - i]->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		}
		m_fragSlot = 0;
		for( int i = 0; i < n && i < move; i++ )
		{
			CNpcHostage *host = dynamic_cast<CNpcHostage *>( ents[i] );
			if( !host )
				continue;
			host->SetLeader( leader );
			UTIL_SetOrigin( host, c );
		}
		if( same )
			ents[n - victims]->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );	// recorded first, the rescues arrive in the hostages' own think
		SetStage( what );
		m_pend = { m_stageName, gpGlobals->time + 0.3f, gpGlobals->time + 3.0f, same ? Winner::Rebel : Winner::SpecialForce, same ? tf_round_rules::Why::HostagesKilled : tf_round_rules::Why::HostagesRescued, 0, m_round, h.total };
		return;
	}
	if( !strcmp( what, "hud-kill" ) || !strcmp( what, "hud-rescue" ) || !strcmp( what, "hud" ))
	{
		// P15cm.5: one hostage killed by a player (the kill-feed row) and / or one rescued (a Special Force member leads it into the zone); the round goes on, so two living hostages are needed.
		// Every send of the TFHostage message is logged at developer 2; the check compares the counts with what was last sent
		const bool doKill = strcmp( what, "hud-rescue" ) != 0, doRescue = strcmp( what, "hud-kill" ) != 0;
		if( h.alive < 2 + ( doKill && doRescue ? 1 : 0 ))
		{
			Report( what, false, "needs %d living hostages, the round must go on (alive=%d)", 2 + ( doKill && doRescue ? 1 : 0 ), h.alive );
			return;
		}
		int expectDead = h.dead, expectRescued = h.rescued;
		if( doKill )
		{
			CBasePlayer *k = PlayerOfTeam( tf_teams::Team::Rebel, true );
			if( !k )
				k = PlayerOfTeam( tf_teams::Team::SpecialForce, true );
			if( !k )
			{
				Report( what, false, "needs a living player to kill with" );
				return;
			}
			ents[0]->TakeDamage( k->pev, k->pev, 1000.0f, DMG_BULLET );
			expectDead++;
		}
		if( doRescue )
		{
			CBasePlayer *leader = PlayerOfTeam( tf_teams::Team::SpecialForce, true );
			Vector c;
			const int m = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
			CNpcHostage *host = m > 0 ? dynamic_cast<CNpcHostage *>( ents[0] ) : nullptr;
			if( !leader || !host || !tf_hostage_server::ZoneCentre( 0, c ))
			{
				Report( what, false, "needs a living Special Force player and a rescue zone" );
				return;
			}
			host->SetLeader( leader );
			UTIL_SetOrigin( host, c );
			expectRescued++;
			SetStage( what );
			m_pend = { m_stageName, gpGlobals->time + 0.4f, gpGlobals->time + 4.0f, Winner::None, tf_round_rules::Why::None, 2, expectDead, expectRescued };
			return;
		}
		const tf_round_rules::HostageCounts after = tf_hostage_server::Counts();
		int sa = 0, sr = 0, sd = 0, sk = 0;
		const bool sent = tf_hostage_server::DevLastSent( sa, sr, sd, sk );
		Report( what, sent && after.dead == expectDead && sa == after.alive && sr == after.rescued && sd == after.dead && sk > 0, "alive %d->%d dead %d->%d; sent alive=%d rescued=%d dead=%d killer=%d", h.alive, after.alive, h.dead, after.dead, sa, sr, sd, sk );
		return;
	}
	if( !strcmp( what, "killhalf-rebel" ) || !strcmp( what, "killhalf-sf" ) || !strcmp( what, "killhalf-world" ))
	{
		// P15cv.3 (AC2, AC3): hostages are killed one by one by the chosen cause until the Rebels' target: the round ends Rebel / hostages-killed; the killer's frags change by +1 (Rebel), -1 (Special Force) or 0 (world) per hostage
		const bool reb = !strcmp( what, "killhalf-rebel" ), sf = !strcmp( what, "killhalf-sf" );
		CBasePlayer *killer = reb ? PlayerOfTeam( tf_teams::Team::Rebel, true ) : ( sf ? PlayerOfTeam( tf_teams::Team::SpecialForce, true ) : nullptr );
		if(( reb || sf ) && !killer )
		{
			Report( what, false, "needs a living %s player", reb ? "Rebel" : "Special Force" );
			return;
		}
		const int need = h.target - h.dead;
		if( need < 1 || need > n )
		{
			Report( what, false, "needs %d living hostages to kill (target %d dead %d alive %d)", need, h.target, h.dead, n );
			return;
		}
		entvars_t *atk = killer ? killer->pev : VARS( INDEXENT( 0 ));
		m_fragSlot = killer ? killer->entindex() : 0;
		m_fragBefore = killer ? killer->pev->frags : 0.0f;
		m_fragExpect = tf_hostage_rules::HostageFragFor( killer ? (int)killer->m_tfTeam : -1 ) * need;
		for( int i = 0; i < need; i++ )
			ents[i]->TakeDamage( atk, atk, 1000.0f, DMG_BULLET );
		SetStage( what );
		m_pend = { m_stageName, gpGlobals->time + 0.2f, gpGlobals->time + 3.0f, Winner::Rebel, tf_round_rules::Why::HostagesKilled, 0, m_round, h.total };
		return;
	}
	if( !strcmp( what, "timeout" ))
	{
		ClockOut();
		SetStage( what );
		m_pend = { m_stageName, gpGlobals->time + 2.5f, gpGlobals->time + 6.0f, Winner::Rebel, tf_round_rules::Why::HostagesNotRescued, 0, m_round, h.total };
		return;
	}
	if( tf_hostage_test::Run( what ))
	{
		if( !strcmp( what, "lead" ))
		{
			// the leader brings the first hostage to the zone, the others are sent after it: the round must end with a Special Force win (every living hostage rescued)
			SetStage( "lead-round" );
			m_pend = { m_stageName, gpGlobals->time + 1.0f, gpGlobals->time + 200.0f, Winner::SpecialForce, tf_round_rules::Why::HostagesRescued, 0, m_round, h.total };
		}
		return;
	}
	ALERT( at_console, "tf_test_hostage: unknown stage %s (status zones killone reset rescue rescuehalf sametick hud hud-kill hud-rescue killhalf-rebel killhalf-sf killhalf-world timeout mem-end mem-status mem-status-empty mem-sfkill mem-rebelkill mem-followkill mem-call mem-obey mem-backaway mem-crowd mem-lastkill-host mem-lastkill-sfbot mem-lastkill-rebelbot mem-weapons-penalty mem-weapons-full react aim damage frag flash voice death-floor call-coward call-neutral call-brave stop takeover rebel-use lock gunfight-coward gunfight-neutral leader-dead doorway real-shot lead cull weapons weapons-check botpickup botpickup-enemy)\n", what );
}
#endif

static CHostageMode *g_hostageMode = nullptr;

#ifdef TF_DEV_TESTS
static void Cmd_TestHostage_f( void )
{
	const char *what = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "status";
	if( !tf_hostage_mode::RunTestStage( what ))
		ALERT( at_console, "TFHOSTAGETEST %s %s: FAIL not a hostage rescue round (mode=%s)\n", gpGlobals->maxClients > 1 ? "multiplayer" : "single-player", what,
			g_pGameRules && g_pGameRules->Mode() ? tf_game_mode::Name( g_pGameRules->Mode()->Kind()) : "none" );
}

#endif

namespace tf_hostage_mode
{
ITfGameMode *Create( void )
{
	g_hostageMode = new CHostageMode;
	return g_hostageMode;
}

void RegisterCvars( void )
{
#ifdef TF_DEV_TESTS
	g_engfuncs.pfnAddServerCommand( "tf_test_hostage", Cmd_TestHostage_f );
	tf_hostage_test::RegisterCommands();
	tf_hostage_spawn_server::RegisterCommands();
#endif
}

bool RunTestStage( const char *what )
{
#ifdef TF_DEV_TESTS
	if( !g_pGameRules || !g_pGameRules->Mode() || g_pGameRules->Mode() != g_hostageMode || !g_hostageMode )
		return false;
	g_hostageMode->RunStage( what );
	return true;
#else
	(void)what;
	return false;
#endif
}
}
