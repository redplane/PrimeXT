/*
tf_radar.cpp - minimap radar data for Tactical Force (P9, P15by.1)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "basemonster.h"
#include "gamerules.h"
#include "game.h"
#include "user_messages.h"
#include "tf_radar.h"
#include "tf_bomb_vis.h"
#include "tf_bomb_rules.h"
#include "tf_radar_order.h"
#include "tf_radar_rules.h"
#include "tf_teams.h"
#include "tf_hostage_server.h"
#include "tf_hostage_control.h"
#include "tf_game_mode.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_flashbang.h"
#include "bot/tf_bot_blind.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot.h"
#include <algorithm>
#include <chrono>
#include <stdio.h>
#include <math.h>
#include <string.h>

#define TFRADAR_MAX_PLAYERS	32	// the engine limit of client slots

static_assert( tf_radar_rules::kInchesPerMeter == tf_grenade::kInchesPerMeter, "the radar hearing range uses the world scale" );
static_assert( tf_radar_rules::kMaxPlayers == TFRADAR_MAX_PLAYERS, "one client slot limit" );
static_assert( tf_radar_rules::kFlagHostage == TFRADAR_FLAG_HOSTAGE, "one hostage flag" );

CTFRadar g_TFRadar;

cvar_t tf_radar = { "tf_radar", "1", FCVAR_SERVER };
cvar_t tf_radar_hz = { "tf_radar_hz", "5", FCVAR_SERVER };
cvar_t tf_radar_fov = { "tf_radar_fov", "100", FCVAR_SERVER };
cvar_t tf_radar_shot_hear_range_m = { "tf_radar_shot_hear_range_m", "25", FCVAR_SERVER };	// P15by.1: an enemy within this many metres hears a shot (0 = none)
cvar_t tf_radar_reveal_hold = { "tf_radar_reveal_hold", "3", FCVAR_SERVER };			// P15by.1: seconds a heard shooter stays on the hearer's minimap (0 = no reveal)

#ifdef TF_DEV_TESTS
cvar_t tf_dev_radar_log = { "tf_dev_radar_log", "0", 0 };
static void Cmd_TestRadar_f( void );
static void Cmd_TestRadarShot_f( void );
static void Cmd_TestRadarAudit_f( void );
static void Cmd_TestBotShotNews_f( void );
#endif

void TFRadar_RegisterCvars( void )
{
	CVAR_REGISTER( &tf_radar );
	CVAR_REGISTER( &tf_radar_hz );
	CVAR_REGISTER( &tf_radar_fov );
	CVAR_REGISTER( &tf_radar_shot_hear_range_m );
	CVAR_REGISTER( &tf_radar_reveal_hold );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_dev_radar_log );
	g_engfuncs.pfnAddServerCommand( "tf_test_radar", Cmd_TestRadar_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_radar_shot", Cmd_TestRadarShot_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_radar_audit", Cmd_TestRadarAudit_f );
	g_engfuncs.pfnAddServerCommand( "tf_test_bot_shotnews", Cmd_TestBotShotNews_f );
#endif
}

static short ClampCoord( float v )
{
	if( v > 32767.0f ) return 32767;
	if( v < -32767.0f ) return -32767;
	return (short)v;
}

static void WriteEntry( int entindex, int flags, const Vector &pos )
{
	WRITE_SHORT( entindex );
	WRITE_BYTE( flags );
	WRITE_SHORT( ClampCoord( pos.x ));
	WRITE_SHORT( ClampCoord( pos.y ));
	WRITE_SHORT( ClampCoord( pos.z ));
}

// P15cq.7: the hostages of this radar think (filled once in Think, read by SendTo) and, per client, the hostage entities he was sent last time (the TFRADARHOSTAGE log)
static tf_hostage_server::RadarHostage g_radarHostages[tf_hostage_server::kMaxRecords];
static int g_numRadarHostages = 0;
static bool g_hostageRound = false;
static int g_hostageLeaks = 0, g_hostageProbeLeaks = 0;
static bool g_devHostageIgnoreRule = false;	// test build only: the guard probe (never set in the real game)
static std::vector<int> g_hostageShown[TFRADAR_MAX_PLAYERS + 1];

static int g_lastBombState[TFRADAR_MAX_PLAYERS + 1];	// per client: -1 no bomb exists, 0 it exists and the client got no entry, else the BombKind sent (log on change)
static const char *BombKindName( int k ) { return k == 1 ? "carried" : ( k == 2 ? "dropped" : ( k == 3 ? "planted" : "none" )); }

// P15cs.3: the humans last sent to each client as tracked (the TFRADARNEMESIS change line), the leaks the guard dropped (per client, target and path: logged once) and the budget of the last second
enum { kPathTeammate = 0, kPathSpotted, kPathHeard, kPathBomb, kPathTracked };
static const char *PathName( int p ) { return p == kPathTeammate ? "teammate" : ( p == kPathSpotted ? "spotted" : ( p == kPathHeard ? "heard" : ( p == kPathBomb ? "bomb" : "tracked" ))); }
static std::vector<int> g_trackedShown[TFRADAR_MAX_PLAYERS + 1];
static unsigned char g_leakLogged[TFRADAR_MAX_PLAYERS + 1][TFRADAR_MAX_PLAYERS + 1];
static int g_leakCount = 0, g_probeLeaks = 0;
static bool g_probing = false;
static int g_nemesisShots = 0;	// shots of a living nemesis the radar saw (the test build reads it)
static int g_budgetMsgs = 0, g_budgetEntries = 0, g_budgetBytes = 0, g_budgetTracked = 0, g_budgetMaxBytes = 0;
static double g_budgetMs = 0.0;

// the guard dropped an entry that would have told a client where a living nemesis is; the audit must never show this line outside a probe
static void LogLeak( int client, int target, int path, int flags )
{
	if( g_probing )
		g_probeLeaks++;
	else
		g_leakCount++;
	if( client < 1 || client > TFRADAR_MAX_PLAYERS || target < 0 || target > TFRADAR_MAX_PLAYERS )
		return;
	if( !g_probing )
	{
		if( g_leakLogged[client][target] & ( 1 << path ))
			return;
		g_leakLogged[client][target] |= ( 1 << path );
	}
	ALERT( at_aiconsole, "TFRADARNEMESIS %s client=%d target=%d path=%s flags=%d\n", g_probing ? "probe-leak" : "leak", client, target, PathName( path ), flags );
}

#ifdef TF_DEV_TESTS
// the last list each client was sent (the audit checks it) and, per (hearer, shooter), what the last heard shot looked like
struct SentEntry { int entindex; int flags; Vector origin; };
static std::vector<SentEntry> g_lastSent[TFRADAR_MAX_PLAYERS + 1];
static float g_lastSentAt[TFRADAR_MAX_PLAYERS + 1];
static std::vector<SentEntry> g_probeSent;
struct ShotTrace { bool valid; float dist, rangeU; bool alive, flashed; };
static ShotTrace g_shotTrace[TFRADAR_MAX_PLAYERS + 1][TFRADAR_MAX_PLAYERS + 1];
#endif

void CTFRadar::Reset( void )
{
	for( int &s : g_lastBombState )
		s = -2;
	m_flNext = 0.0f;
	m_iTraces = 0;
	m_flLogTime = 0.0f;
	m_book.Reset();
	g_numRadarHostages = 0;
	g_hostageRound = false;
	for( auto &v : g_hostageShown )
		v.clear();
	memset( m_state, 0, sizeof( m_state ));
	m_lastPolicy = -1;
	for( auto &v : g_trackedShown )
		v.clear();
	memset( g_leakLogged, 0, sizeof( g_leakLogged ));
	g_leakCount = g_probeLeaks = g_nemesisShots = 0;
	g_budgetMsgs = g_budgetEntries = g_budgetBytes = g_budgetTracked = g_budgetMaxBytes = 0;
	g_budgetMs = 0.0;
#ifdef TF_DEV_TESTS
	memset( g_shotTrace, 0, sizeof( g_shotTrace ));
	for( auto &v : g_lastSent )
		v.clear();
#endif
}

/*
==================
IsSpottedBy

the target's centre is inside the viewer's view cone and a clear line exists from the viewer's eye to
the target's eye, or to its centre if the first line is blocked
==================
*/
static bool SpottedBy( CBaseEntity *viewer, CBaseEntity *target, int &traces )
{
	// P15cf.7 (D7.9): a ghost is never spotted by a Special Force (or no-team) player: not on his minimap, not as the bomb carrier, not for the bots that read the radar
	if( target->IsPlayer() && tf_ghost_server::IsGhost( (CBasePlayer *)target ) && ( !viewer->IsPlayer() || ((CBasePlayer *)viewer)->m_tfTeam != tf_teams::Team::Rebel ))
		return false;
	Vector eye = viewer->EyePosition();
	Vector toTarget = target->Center() - eye;
	float dist = toTarget.Length();

	if( dist < 1.0f )
		return true;

	// view cone pre-check (cheap): no trace when the target is outside of it
	UTIL_MakeVectors( viewer->pev->v_angle );
	float cosHalf = cosf( bound( 30.0f, tf_radar_fov.value, 180.0f ) * 0.5f * (float)M_PI / 180.0f );
	if( DotProduct( gpGlobals->v_forward, toTarget * ( 1.0f / dist )) < cosHalf )
		return false;

	TraceResult tr;
	traces++;
	UTIL_TraceLine( eye, target->EyePosition(), ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
	if( tr.flFraction == 1.0f || tr.pHit == target->edict( ))
		return true;

	traces++;
	UTIL_TraceLine( eye, target->Center(), ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
	return tr.flFraction == 1.0f || tr.pHit == target->edict();
}

bool CTFRadar::IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target )
{
	return SpottedBy( viewer, target, m_iTraces );
}

// P15e: the same test for the bomb visibility rule (design 3.9), no state
bool TFRadar_IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target )
{
	int traces = 0;
	return SpottedBy( viewer, target, traces );
}

// P15e: the same cone and line for a point (an item lying on the floor: its origin is on the floor surface, so the line goes to the point 4 u above it)
bool TFRadar_IsPointSpottedBy( CBaseEntity *viewer, const Vector &point, CBaseEntity *target )
{
	const Vector eye = viewer->EyePosition();
	const Vector toPoint = point - eye;
	const float dist = toPoint.Length();
	if( dist < 1.0f )
		return true;
	UTIL_MakeVectors( viewer->pev->v_angle );
	const float cosHalf = cosf( bound( 30.0f, tf_radar_fov.value, 180.0f ) * 0.5f * (float)M_PI / 180.0f );
	if( DotProduct( gpGlobals->v_forward, toPoint * ( 1.0f / dist )) < cosHalf )
		return false;
	TraceResult tr;
	UTIL_TraceLine( eye, point, ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
	return tr.flFraction == 1.0f || ( target && tr.pHit == target->edict());
}

// ---- P15by.1: members, policy, flashed ----

// every connected player, humans and bots (not HLTV / proxies): the teammates, hearers and shooters of the radar
static int GatherMembers( CBasePlayer **out )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < TFRADAR_MAX_PLAYERS; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !FBitSet( p->pev->flags, FL_PROXY ))
			out[n++] = p;
	}
	return n;
}

static tf_radar_rules::Policy CurrentPolicy( void )
{
	ITfGameMode *mode = tf_mode::Active();
	return tf_radar_rules::PolicyFor( g_pGameRules->IsMultiplayer(), mode && mode->HasTeams(), g_pGameRules->IsCoOp());
}

bool tf_radar_server::IsFlashed( CBasePlayer *pl, float now )
{
	if( !pl )
		return false;
	if( FBitSet( pl->pev->flags, FL_FAKECLIENT ))
		return tf_bot_manager::IsFlashedBot( pl->entindex(), now );	// the bot's controller: Blind or ears ringing
	const bool blind = pl->m_flTfFlashImg > 0.0f && tf_bot::SightAt( tf_bot::BlindLevel( now - pl->m_flTfFlashAt, pl->m_flTfFlashImg, pl->m_flTfFlashT )) == tf_bot::Sight::Blind;
	return tf_radar_rules::FlashBlocksHearing( blind, tf_bot::DeafAt( now, pl->m_flFlashMuffleEnd ));
}

static tf_radar_rules::Member MakeMember( CBasePlayer *p, float now )
{
	tf_radar_rules::Member m;
	m.index = p->entindex();
	m.team = (int)p->m_tfTeam;
	m.alive = p->IsAlive();
	m.flashed = m.alive && tf_radar_server::IsFlashed( p, now );
	m.pos[0] = p->pev->origin.x;
	m.pos[1] = p->pev->origin.y;
	m.pos[2] = p->pev->origin.z;
	return m;
}

void CTFRadar::LogPolicy( bool teammates, bool enemies, bool monsters, bool everyone )
{
	const int bits = ( teammates ? 1 : 0 ) | ( enemies ? 2 : 0 ) | ( monsters ? 4 : 0 ) | ( everyone ? 8 : 0 );
	if( bits == m_lastPolicy )
		return;
	m_lastPolicy = bits;
	ITfGameMode *mode = tf_mode::Active();
	ALERT( at_aiconsole, "TFRADARPOLICY mode=%s teammates=%d enemies=%d monsters=%d everyone=%d\n", mode ? tf_game_mode::Name( mode->Kind()) : "none", teammates ? 1 : 0, enemies ? 1 : 0, monsters ? 1 : 0, everyone ? 1 : 0 );
}

// the records of a player go (spawn, disconnect): log each heard pair that ends
void CTFRadar::ForgetLogged( int player, const char *why )
{
	if( player < 1 || player > TFRADAR_MAX_PLAYERS )
		return;
	for( int i = 1; i <= TFRADAR_MAX_PLAYERS; i++ )
	{
		if( m_state[player][i] )
			ALERT( at_aiconsole, "TFRADARREVEAL hearer=%d target=%d state=hidden why=%s\n", player, i, why );
		if( m_state[i][player] )
			ALERT( at_aiconsole, "TFRADARREVEAL hearer=%d target=%d state=hidden why=%s\n", i, player, why );
		m_state[player][i] = 0;
		m_state[i][player] = 0;
	}
	m_book.Forget( player );
}

void CTFRadar::OnSpawn( CBasePlayer *pl )
{
	if( pl )
		ForgetLogged( pl->entindex(), "spawn" );
}

void CTFRadar::OnDisconnect( edict_t *e )
{
	if( !FNullEnt( e ))
		ForgetLogged( ENTINDEX( e ), "disconnect" );
}

void TFRadar_OnPlayerSpawn( CBasePlayer *pl ) { g_TFRadar.OnSpawn( pl ); }
void TFRadar_OnPlayerDisconnect( edict_t *e ) { g_TFRadar.OnDisconnect( e ); }
void TFRadar_OnPlayerShot( CBasePlayer *shooter, bool suppressed ) { g_TFRadar.OnShot( shooter, suppressed ); }

/*
==================
OnShot

a player fired a gun. Every living, unflashed enemy within the hearing range (3D, walls do not matter) hears it: the shooter shows on HIS minimap
(a record per hearer, not shared with his team). A bot that hears it learns the shooter and the firing position, and so do its living,
unflashed bot teammates (design 10, D15, D20).
==================
*/
void CTFRadar::OnShot( CBasePlayer *shooter, bool suppressed )
{
	if( !g_pGameRules || !shooter || !shooter->IsPlayer())
		return;
	const tf_radar_rules::Policy pol = CurrentPolicy();
	if( !pol.heardEnemies )
		return;

	CBasePlayer *pl[TFRADAR_MAX_PLAYERS];
	const int n = GatherMembers( pl );
	const float now = gpGlobals->time;
	tf_radar_rules::Member members[TFRADAR_MAX_PLAYERS];
	tf_radar_rules::HearResult results[TFRADAR_MAX_PLAYERS];
	bool isBot[TFRADAR_MAX_PLAYERS], told[TFRADAR_MAX_PLAYERS];
	for( int i = 0; i < n; i++ )
	{
		members[i] = MakeMember( pl[i], now );
		isBot[i] = FBitSet( pl[i]->pev->flags, FL_FAKECLIENT ) != 0;
	}

	// P15cs.3 (human 2026-12-29: "human cannot know nemesis's"): a living nemesis's shot is heard by no human, whatever gun he holds; only another living nemesis hears it
	const bool shooterNemesis = shooter->IsAlive() && tf_zombie_server::IsNemesis( shooter );
	if( shooterNemesis )
	{
		for( int i = 0; i < n; i++ )
			if( !tf_radar_rules::MayHoldNemesisPosition( true, pl[i]->IsAlive() && tf_zombie_server::IsNemesis( pl[i] )))
				members[i].alive = false;	// a dead hearer hears nothing (HearResult::Dead): no record for him, no news for a bot
		g_nemesisShots++;
		ALERT( at_aiconsole, "TFRADARNEMESIS shot shooter=%d heard-by-humans=0\n", shooter->entindex());
	}

	const int shooterIdx = shooter->entindex();
	const int shooterTeam = (int)shooter->m_tfTeam;
	const float pos[3] = { shooter->pev->origin.x, shooter->pev->origin.y, shooter->pev->origin.z };
	const float rangeU = tf_radar_rules::HearRangeUnits( bound( tf_radar_shot_hear_range_m.value, 0.0f, 200.0f ));

	m_book.NoteShot( shooterIdx, shooterTeam, pos, now, members, n, rangeU, suppressed, results, pol.everyoneEnemy );

	for( int i = 0; i < n; i++ )
	{
		const float dx = members[i].pos[0] - pos[0], dy = members[i].pos[1] - pos[1], dz = members[i].pos[2] - pos[2];
		const float dist = sqrtf( dx * dx + dy * dy + dz * dz );
#ifdef TF_DEV_TESTS
		if( results[i] == tf_radar_rules::HearResult::Heard && members[i].index <= TFRADAR_MAX_PLAYERS && shooterIdx <= TFRADAR_MAX_PLAYERS )
		{
			ShotTrace &t = g_shotTrace[members[i].index][shooterIdx];
			t.valid = true;
			t.dist = dist;
			t.rangeU = rangeU;
			t.alive = members[i].alive;
			t.flashed = members[i].flashed;
		}
		if( tf_dev_radar_log.value != 0.0f && results[i] != tf_radar_rules::HearResult::Self )
			ALERT( at_console, "TFRADARHEAR shooter=%d hearer=%d dist=%.2fm result=%s\n", shooterIdx, members[i].index, dist / tf_radar_rules::kInchesPerMeter, tf_radar_rules::HearResultName( results[i] ));
#endif
		if( isBot[i] && tf_radar_rules::BotGetsShotNews( pol, results[i] ))
			tf_bot_manager::OnShotHeard( members[i].index, shooterIdx, shooter->pev->origin, now, dist, 0 );
	}

	// the bot team: every living, unflashed bot teammate of a hearing bot is told the same (a human hearer tells nobody)
	tf_radar_rules::ShareShotNews( members, n, results, isBot, told );
	for( int i = 0; i < n; i++ )
	{
		if( !told[i] || results[i] == tf_radar_rules::HearResult::Heard )
			continue;
		int via = 0;
		for( int j = 0; j < n && !via; j++ )
			if( isBot[j] && results[j] == tf_radar_rules::HearResult::Heard && tf_radar_rules::RelationOf( members[i].team, members[j].team ) == tf_radar_rules::Relation::Teammate )
				via = members[j].index;
		const float dx = members[i].pos[0] - pos[0], dy = members[i].pos[1] - pos[1], dz = members[i].pos[2] - pos[2];
		tf_bot_manager::OnShotHeard( members[i].index, shooterIdx, shooter->pev->origin, now, sqrtf( dx * dx + dy * dy + dz * dz ), via ? via : 1 );
	}
}

void CTFRadar::SendTo( CBasePlayer *client, const std::vector<CBaseEntity *> &teammates, const std::vector<CBaseEntity *> &spotted, const std::vector<int> &heardIdx, const std::vector<float> &heardPos, const BombNow &bomb, const std::vector<CBaseEntity *> &tracked )
{
	// the bomb entry first, then nearest first, at most TFRADAR_MAX_ENTRIES (tf_radar_order)
	struct Entry { int entindex; int flags; Vector origin; };
	std::vector<Entry> entries;
	std::vector<tf_radar_order::Item> order;
	const int self = ENTINDEX( client->edict( ));

	const int team = (int)client->m_tfTeam;
	const bool alive = client->IsAlive();
	const tf_bomb_rules::BombKind rk = bomb.exists ? (tf_bomb_rules::BombKind)bomb.kind : tf_bomb_rules::BombKind::None;
	const bool knows = bomb.exists && tf_bomb_vis::AllowsClient( client, (tf_bomb_vis::Kind)( bomb.kind - 1 ));
	int bombSent = bomb.exists ? 0 : -1;
	bool carrierShown = false;

	// P15cs.3 (human 2026-12-29: "Only nemesis knows human position on map, human cannot know nemesis's"): the one place every player entry of every list is added.
	// An entry that holds the position of a living nemesis is added only for a living nemesis; for anybody else it is dropped and logged as a leak.
	const bool receiverNemesis = alive && tf_zombie_server::IsNemesis( client );
	auto add = [&]( int entindex, int flags, const Vector &origin, bool bombEntry, int path )
	{
		if( entindex >= 1 && entindex <= gpGlobals->maxClients && !( flags & TFRADAR_FLAG_HOSTAGE ))
		{
			CBasePlayer *t = (CBasePlayer *)UTIL_PlayerByIndex( entindex );
			if( t && t->IsAlive() && !tf_radar_rules::MayHoldNemesisPosition( tf_zombie_server::IsNemesis( t ), receiverNemesis ))
			{
				LogLeak( self, entindex, path, flags );
				return;
			}
		}
		Entry e = { entindex, flags, origin };
		entries.push_back( e );
		tf_radar_order::Item it = { ( origin - client->pev->origin ).Length(), bombEntry, (int)entries.size() - 1 };
		order.push_back( it );
	};

	for( size_t i = 0; i < teammates.size(); i++ )
	{
		int flags = TFRADAR_FLAG_TEAMMATE;
		if( bomb.carrier && teammates[i] == bomb.carrier )
			flags |= tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, false, false );
		add( ENTINDEX( teammates[i]->edict( )), flags, teammates[i]->pev->origin, ( flags & TFRADAR_FLAG_BOMB ) != 0, kPathTeammate );
	}

	for( size_t i = 0; i < spotted.size(); i++ )
	{
		int flags = TFRADAR_FLAG_SPOTTED;
		if( !spotted[i]->IsPlayer())
			flags |= TFRADAR_FLAG_MONSTER;
		else if( bomb.carrier && spotted[i] == bomb.carrier )
		{
			// P15i (Q-BOMBCARRIER, kept): a spotted enemy player is on the minimap only as the bomb carrier a Special Force player sees
			const int bf = tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, false, true );
			if( !( bf & TFRADAR_FLAG_BOMB ))
				continue;
			flags |= bf;
			carrierShown = true;
		}
		else
			continue;
		add( ENTINDEX( spotted[i]->edict( )), flags, spotted[i]->pev->origin, ( flags & TFRADAR_FLAG_BOMB ) != 0, kPathSpotted );
	}

	// P15cs.3: a living nemesis's minimap shows every living human live (SPOTTED, never LASTKNOWN, never TEAMMATE), at his real position. The list comes only from Think for a living
	// nemesis; a list handed to anybody else is a leak and is dropped whole. A human in this list is not sent a second time as a heard shooter.
	std::vector<int> trackedNow;
	if( !tracked.empty() && !receiverNemesis )
	{
		for( size_t i = 0; i < tracked.size(); i++ )
			LogLeak( self, ENTINDEX( tracked[i]->edict( )), kPathTracked, TFRADAR_FLAG_SPOTTED );
	}
	else
	{
		for( size_t i = 0; i < tracked.size(); i++ )
		{
			const size_t before = entries.size();
			add( ENTINDEX( tracked[i]->edict( )), TFRADAR_FLAG_SPOTTED, tracked[i]->pev->origin, false, kPathTracked );
			if( entries.size() > before )
				trackedNow.push_back( ENTINDEX( tracked[i]->edict( )));
		}
	}

	// P15by.1: the enemies this player heard firing, frozen at the firing position (a carrier already shown above is not shown twice)
	for( size_t i = 0; i < heardIdx.size(); i++ )
	{
		if( carrierShown && bomb.carrier && heardIdx[i] == ENTINDEX( bomb.carrier->edict( )))
			continue;
		if( std::find( trackedNow.begin(), trackedNow.end(), heardIdx[i] ) != trackedNow.end())
			continue;	// P15cs.3: already shown live
		add( heardIdx[i], TFRADAR_FLAG_SPOTTED | TFRADAR_FLAG_LASTKNOWN, Vector( heardPos[i * 3], heardPos[i * 3 + 1], heardPos[i * 3 + 2] ), false, kPathHeard );
	}

	if( bomb.exists )
	{
		if( bomb.kind == (int)tf_bomb_rules::BombKind::Carried )
		{
			if( bomb.carrier == client )	// the carrier is not in his own list: one entry of his own
			{
				const int f = tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, true, false );
				if( f )
					add( ENTINDEX( client->edict( )), f, client->pev->origin, true, kPathBomb );
			}
		}
		else if( bomb.ent )
		{
			const int f = tf_bomb_rules::RadarBombFlags( team, alive, knows, rk, false, false );
			if( f )
				add( ENTINDEX( bomb.ent->edict( )), f, bomb.ent->pev->origin, true, kPathBomb );
		}
		for( size_t i = 0; i < entries.size(); i++ )
			if( entries[i].flags & TFRADAR_FLAG_BOMB )
				bombSent = bomb.kind;
	}

	tf_radar_order::Order( order, TFRADAR_MAX_ENTRIES );

	// P15cv.4 (H128, replaces P15cq.7's H75): every living hostage, whatever its state, for every Special Force player (alive, dead or spectating) and every team-less spectator, after the
	// players and the bomb (the first to go at the entry limit). A human-named exception to the anti-wallhack rule, like the nemesis radar: positions only, through walls; a Rebel's
	// message never holds a hostage position (the guard below drops and logs it as a leak: this line must never appear).
	{
		std::vector<int> now;
		const bool shownToClient = tf_radar_rules::HostageShownTo( team, g_hostageRound );
		for( int i = 0; i < g_numRadarHostages; i++ )
		{
			const tf_hostage_server::RadarHostage &h = g_radarHostages[i];
			const bool ignoreRule = g_devHostageIgnoreRule;	// the guard probe: the rule is skipped so that the guard has something to drop
			if( !( shownToClient || ignoreRule ) || (int)order.size() >= TFRADAR_MAX_ENTRIES )
				continue;
			Entry e = { h.ent, TFRADAR_FLAG_HOSTAGE, h.origin };
			entries.push_back( e );
			tf_radar_order::Item it = { ( h.origin - client->pev->origin ).Length(), false, (int)entries.size() - 1 };
			order.push_back( it );
			now.push_back( h.ent );
		}
		// the leak guard (the nemesis pattern): the one place hostage entries are finally kept; a client that fails the rule loses them and the drop is logged once per (client, hostage)
		if( !shownToClient )
		{
			std::vector<tf_radar_order::Item> kept;
			for( size_t i = 0; i < order.size(); i++ )
			{
				const Entry &e = entries[order[i].id];
				if( !tf_radar_rules::IsHostageEntry( e.flags ))
				{
					kept.push_back( order[i] );
					continue;
				}
				if( g_probing || g_devHostageIgnoreRule )
					g_hostageProbeLeaks++;
				else
				{
					g_hostageLeaks++;
					ALERT( at_aiconsole, "TFRADARHOSTAGE leak client=%d team=%d ent=%d\n", self, team, e.entindex );
				}
			}
			order = kept;
			now.clear();
		}
		if( self >= 1 && self <= TFRADAR_MAX_PLAYERS )
		{
			std::vector<int> &prev = g_hostageShown[self];
			for( size_t i = 0; i < now.size(); i++ )
				if( std::find( prev.begin(), prev.end(), now[i] ) == prev.end())
					ALERT( at_aiconsole, "TFRADARHOSTAGE client=%d team=%d ent=%d shown=1\n", self, team, now[i] );
			for( size_t i = 0; i < prev.size(); i++ )
				if( std::find( now.begin(), now.end(), prev[i] ) == now.end())
					ALERT( at_aiconsole, "TFRADARHOSTAGE client=%d team=%d ent=%d shown=0\n", self, team, prev[i] );
			prev = now;
		}
	}

	// P15cs.3: the audit line, whenever the set of humans sent to this client as tracked changes (the pick, a death, a disconnect, the round end)
	if( self >= 1 && self <= TFRADAR_MAX_PLAYERS && !g_probing )
	{
		std::vector<int> ids = trackedNow;
		std::sort( ids.begin(), ids.end());
		if( ids != g_trackedShown[self] )
		{
			char list[TFRADAR_MAX_PLAYERS * 4 + 4] = "";
			for( size_t i = 0; i < ids.size(); i++ )
				snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%d", i ? "," : "", ids[i] );
			ALERT( at_aiconsole, "TFRADARNEMESIS client=%d tracked=%d ids=%s\n", self, (int)ids.size(), list );
			g_trackedShown[self] = ids;
		}
	}

	if( self >= 1 && self <= TFRADAR_MAX_PLAYERS && g_lastBombState[self] != bombSent )
	{
		g_lastBombState[self] = bombSent;
		ALERT( at_aiconsole, "TFRADARBOMB client=%d team=%d alive=%d bomb=%s entry=%s\n", self, team, alive ? 1 : 0, bomb.exists ? BombKindName( bomb.kind ) : "none", bombSent > 0 ? "sent" : "none" );
	}

#ifdef TF_DEV_TESTS
	if( g_probing )
	{
		g_probeSent.clear();
		for( size_t i = 0; i < order.size(); i++ )
		{
			const Entry &e = entries[order[i].id];
			SentEntry s = { e.entindex, e.flags, e.origin };
			g_probeSent.push_back( s );
		}
		return;	// the probe's message is never written
	}
	if( self >= 1 && self <= TFRADAR_MAX_PLAYERS )
	{
		g_lastSent[self].clear();
		for( size_t i = 0; i < order.size(); i++ )
		{
			const Entry &e = entries[order[i].id];
			SentEntry s = { e.entindex, e.flags, e.origin };
			g_lastSent[self].push_back( s );
		}
		g_lastSentAt[self] = gpGlobals->time;
	}
#endif

	{	// P15cs.3: the budget of this radar (logged once a second while a nemesis is tracking)
		const int bytes = 1 + 9 * (int)order.size();
		g_budgetMsgs++;
		g_budgetEntries += (int)order.size();
		g_budgetBytes += bytes;
		g_budgetTracked += (int)trackedNow.size();
		if( bytes > g_budgetMaxBytes )
			g_budgetMaxBytes = bytes;
	}

	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFRadar, NULL, client->pev );
		WRITE_BYTE( (int)order.size( ));
		for( size_t i = 0; i < order.size(); i++ )
		{
			const Entry &e = entries[order[i].id];
			WriteEntry( e.entindex, e.flags, e.origin );
		}
	MESSAGE_END();
}

void CTFRadar::Think( void )
{
	if( !g_pGameRules || tf_radar.value == 0.0f || gpGlobals->time < m_flNext )
		return;

	m_flNext = gpGlobals->time + 1.0f / bound( 1.0f, tf_radar_hz.value, 20.0f );

	// members: every player (humans and bots); receivers: the human clients, the only ones that get a message
	CBasePlayer *members[TFRADAR_MAX_PLAYERS];
	const int numMembers = GatherMembers( members );
	CBasePlayer *receivers[TFRADAR_MAX_PLAYERS];
	int numReceivers = 0;
	for( int i = 0; i < numMembers; i++ )
		if( !FBitSet( members[i]->pev->flags, FL_FAKECLIENT ))
			receivers[numReceivers++] = members[i];

	if( numReceivers == 0 )
		return;

	const std::chrono::steady_clock::time_point thinkStart = std::chrono::steady_clock::now();
	const float now = gpGlobals->time;
	const tf_radar_rules::Policy pol = CurrentPolicy();
	LogPolicy( pol.teammates, pol.heardEnemies, pol.monsters, pol.everyoneEnemy );
	const float hold = bound( tf_radar_reveal_hold.value, 0.0f, 10.0f );

	std::vector<CBaseEntity *> monsters;
	if( pol.monsters )
	{
		for( int i = gpGlobals->maxClients + 1; i < gpGlobals->maxEntities; i++ )
		{
			edict_t *e = INDEXENT( i );
			if( FNullEnt( e ) || e->free )
				continue;
			CBaseEntity *ent = CBaseEntity::Instance( e );
			if( ent && ent->MyMonsterPointer() && ent->IsAlive() && !FBitSet( ent->pev->effects, EF_NODRAW ))
				monsters.push_back( ent );
		}
	}

	// P15cq.7 (H75): the hostages and the controlling team of each, once per think; only a hostage round has any
	g_hostageRound = g_pGameRules->Mode() && g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::HostageRescue;
	g_numRadarHostages = g_hostageRound ? tf_hostage_server::RadarList( g_radarHostages, tf_hostage_server::kMaxRecords ) : 0;

	// results are shared by the clients of one side
	BombNow bomb;
	{
		CBaseEntity *bombEnt = nullptr;
		tf_bomb_vis::Kind bombKind;
		CBasePlayer *bombCarrier = nullptr;
		if( tf_bomb_vis::Current( bombEnt, bombKind, bombCarrier ))
		{
			bomb.exists = true;
			bomb.kind = (int)bombKind + 1;	// tf_bomb_vis::Kind 0 / 1 / 2 -> BombKind 1 / 2 / 3
			bomb.ent = bombEnt;
			bomb.carrier = bombCarrier;
		}
	}

	// the sides of the sight tests (hostile NPCs, the bomb carrier): the team in a team game play, otherwise every receiver is a side of his own
	std::vector<CBaseEntity *> sideSpotted[TFRADAR_MAX_PLAYERS + 3];
	bool sideDone[TFRADAR_MAX_PLAYERS + 3] = { false };
	auto sideOf = [&]( int c ) { const int t = (int)receivers[c]->m_tfTeam; return ( pol.teammates && ( t == 1 || t == 2 )) ? t : 3 + c; };
	const bool carrierCandidate = pol.teammates && bomb.carrier && bomb.carrier->IsAlive();

	for( int c = 0; c < numReceivers; c++ )
	{
		CBasePlayer *client = receivers[c];
		const int ci = client->entindex();
		const int team = (int)client->m_tfTeam;
		const bool alive = client->IsAlive();
		const bool teamed = tf_radar_rules::RelationOf( team, team ) == tf_radar_rules::Relation::Teammate;	// 1 or 2
		const int side = sideOf( c );

		std::vector<CBaseEntity *> teammates, none;
		std::vector<int> heardIdx;
		std::vector<float> heardPos;

		if( alive )
		{
			if( !sideDone[side] )
			{
				sideDone[side] = true;
				std::vector<CBaseEntity *> candidates;
				for( size_t i = 0; i < monsters.size(); i++ )
				{
					if( monsters[i]->MyMonsterPointer()->IRelationship( client ) > R_NO )
						candidates.push_back( monsters[i] );
				}
				if( carrierCandidate && tf_radar_rules::RelationOf( team, (int)bomb.carrier->m_tfTeam ) == tf_radar_rules::Relation::Enemy )
					candidates.push_back( bomb.carrier );

				for( size_t k = 0; k < candidates.size(); k++ )
				{
					for( int v = 0; v < numReceivers; v++ )
					{
						if( sideOf( v ) != side || !receivers[v]->IsAlive( ))
							continue;
						if( IsSpottedBy( receivers[v], candidates[k] ))
						{
							sideSpotted[side].push_back( candidates[k] );
							break; // the first viewer that sees it is enough
						}
					}
				}
			}

			if( pol.teammates && teamed )
			{
				for( int i = 0; i < numMembers; i++ )
				{
					if( members[i] != client && members[i]->IsAlive() && tf_radar_rules::RelationOf( team, (int)members[i]->m_tfTeam ) == tf_radar_rules::Relation::Teammate )
						teammates.push_back( members[i] );
				}
			}
		}

		// P15by.1: the enemies this receiver heard firing within the hold (a living receiver of a team game play only)
		bool wantHeard[TFRADAR_MAX_PLAYERS + 1] = { false };
		if( pol.heardEnemies && alive && ( teamed || pol.everyoneEnemy ) && ci <= TFRADAR_MAX_PLAYERS )
		{
			for( int i = 0; i < numMembers; i++ )
			{
				const int ei = members[i]->entindex();
				if( ei > TFRADAR_MAX_PLAYERS || !members[i]->IsAlive() || tf_radar_rules::RelationIn( pol, ci, team, ei, (int)members[i]->m_tfTeam ) != tf_radar_rules::Relation::Enemy )
					continue;
				float p[3];
				if( m_book.Classify( ci, ei, now, hold, p ) == tf_radar_rules::EnemyState::Heard )
				{
					wantHeard[ei] = true;
					heardIdx.push_back( ei );
					heardPos.push_back( p[0] );
					heardPos.push_back( p[1] );
					heardPos.push_back( p[2] );
				}
			}
		}

		// the log: every change of a (receiver, target) pair
		if( ci <= TFRADAR_MAX_PLAYERS )
		{
			for( int ti = 1; ti <= TFRADAR_MAX_PLAYERS; ti++ )
			{
				const unsigned char want = wantHeard[ti] ? 1 : 0;
				if( want == m_state[ci][ti] )
					continue;
				m_state[ci][ti] = want;
				CBasePlayer *t = (CBasePlayer *)UTIL_PlayerByIndex( ti );
				const char *why = want ? "shot" : ( ( !alive || !t || !t->IsAlive()) ? "death" : "expired" );
				ALERT( at_aiconsole, "TFRADARREVEAL hearer=%d target=%d state=%s why=%s\n", ci, ti, want ? "heard" : "hidden", why );
			}
		}

		// P15cs.3: a living nemesis tracks every living human of the Zombie match (the one audience of this list: tf_radar_rules::TracksLivingHumans)
		std::vector<CBaseEntity *> tracked;
		if( alive && tf_zombie_server::IsNemesis( client ))
		{
			for( int i = 0; i < numMembers; i++ )
				if( tf_radar_rules::TracksLivingHumans( tf_zombie_server::MatchOn(), true, members[i]->IsAlive() && tf_zombie_server::IsHuman( members[i] ), members[i] == client ))
					tracked.push_back( members[i] );
		}

		SendTo( client, teammates, alive ? sideSpotted[side] : none, heardIdx, heardPos, bomb, tracked );
	}
	g_budgetMs += std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - thinkStart ).count();

	// developer 2: trace budget of the radar (E6)
	if( gpGlobals->time - m_flLogTime >= 1.0f )
	{
		if( g_budgetTracked > 0 )
			ALERT( at_aiconsole, "TFRADARBUDGET receivers=%d messages=%d entries=%d bytes=%d max-message-bytes=%d tracked=%d think-ms=%.3f players=%d\n", numReceivers, g_budgetMsgs, g_budgetEntries, g_budgetBytes, g_budgetMaxBytes, g_budgetTracked, g_budgetMs, numMembers );
		g_budgetMsgs = g_budgetEntries = g_budgetBytes = g_budgetTracked = g_budgetMaxBytes = 0;
		g_budgetMs = 0.0;
		if( m_iTraces > 0 )
			ALERT( at_aiconsole, "TFRadar: %i traces in the last %.1f s\n", m_iTraces, gpGlobals->time - m_flLogTime );
		m_flLogTime = gpGlobals->time;
		m_iTraces = 0;
	}
}

#ifdef TF_DEV_TESTS
/*
=================
tf_test_radar <client#> <teammate_far|enemy|enemy_lastknown|oversize|truncated|bomb_carried|bomb_carried_enemy|bomb_dropped|bomb_planted|clear>

Debug-only. Sends hand-made TFRadar messages to one client to prove the client side parser
(P9): a far teammate (pinned to the rim), a spotted enemy, 100 entries (more than the 64 cap), a
message that declares more entries than it carries, and an empty one.
=================
*/
static void Cmd_TestRadar_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_radar <client#> <teammate_far|enemy|enemy_lastknown|oversize|truncated|bomb_carried|bomb_carried_enemy|bomb_dropped|bomb_planted|clear>\n" );
		return;
	}

	edict_t *pent = INDEXENT( atoi( CMD_ARGV( 1 )));
	const char *what = CMD_ARGV( 2 );

	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_test_radar: client %s not found\n", CMD_ARGV( 1 ));
		return;
	}

	Vector org = pent->v.origin;

	MESSAGE_BEGIN( MSG_ONE_UNRELIABLE, gmsgTFRadar, NULL, &pent->v );
	if( !strcmp( what, "teammate_far" ))
	{
		WRITE_BYTE( 1 );
		WriteEntry( 20, TFRADAR_FLAG_TEAMMATE, org + Vector( 4000, 0, 0 ));
	}
	else if( !strcmp( what, "enemy" ))
	{
		WRITE_BYTE( 1 );
		WriteEntry( 21, TFRADAR_FLAG_SPOTTED, org + Vector( 0, 400, 0 ));
	}
	else if( !strcmp( what, "enemy_lastknown" ))	// P15by.1: a heard enemy, frozen 350 u ahead of the client
	{
		UTIL_MakeVectors( pent->v.v_angle );
		WRITE_BYTE( 1 );
		WriteEntry( 27, TFRADAR_FLAG_SPOTTED | TFRADAR_FLAG_LASTKNOWN, org + gpGlobals->v_forward * 350.0f );
	}
	else if( !strcmp( what, "oversize" ))
	{
		WRITE_BYTE( 100 );
		for( int i = 0; i < 100; i++ )
			WriteEntry( 30 + i, ( i & 1 ) ? TFRADAR_FLAG_TEAMMATE : TFRADAR_FLAG_SPOTTED, org + Vector( (float)( i * 20 ), 0, 0 ));
	}
	else if( !strcmp( what, "truncated" ))
	{
		WRITE_BYTE( 10 );	// declares 10, carries 2 and a half
		WriteEntry( 40, TFRADAR_FLAG_TEAMMATE, org + Vector( 300, 0, 0 ));
		WriteEntry( 41, TFRADAR_FLAG_SPOTTED, org + Vector( 0, 300, 0 ));
		WRITE_SHORT( 42 );
		WRITE_BYTE( 1 );
	}
	else if( !strcmp( what, "bomb_carried" ))	// P15i: a teammate carrying the bomb (blue dot with the bomb mark), and the client itself carrying it
	{
		WRITE_BYTE( 2 );
		WriteEntry( 22, TFRADAR_FLAG_TEAMMATE | TFRADAR_FLAG_BOMB | ( 1 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 300, 150, 0 ));
		WriteEntry( ENTINDEX( pent ), TFRADAR_FLAG_TEAMMATE | TFRADAR_FLAG_BOMB | ( 1 << TFRADAR_BOMB_KIND_SHIFT ), org );
	}
	else if( !strcmp( what, "bomb_carried_enemy" ))	// a spotted carrier (the Special Force view): a red diamond with the bomb mark
	{
		WRITE_BYTE( 1 );
		WriteEntry( 23, TFRADAR_FLAG_SPOTTED | TFRADAR_FLAG_BOMB | ( 1 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 0, 350, 0 ));
	}
	else if( !strcmp( what, "bomb_dropped" ))
	{
		WRITE_BYTE( 1 );
		WriteEntry( 24, TFRADAR_FLAG_BOMB | ( 2 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 500, 0, 0 ));
	}
	else if( !strcmp( what, "bomb_planted" ))	// one near, one beyond the radar range (pinned to the rim)
	{
		WRITE_BYTE( 2 );
		WriteEntry( 25, TFRADAR_FLAG_BOMB | ( 3 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( -400, 200, 0 ));
		WriteEntry( 26, TFRADAR_FLAG_BOMB | ( 3 << TFRADAR_BOMB_KIND_SHIFT ), org + Vector( 0, 4000, 0 ));
	}
	else
	{
		WRITE_BYTE( 0 );	// clear (also the answer to an unknown case name)
	}
	MESSAGE_END();

	ALERT( at_console, "tf_test_radar: %s sent to client %s\n", what, CMD_ARGV( 1 ));
}

/*
=================
tf_test_radar_shot <shooter#>

Debug-only. Runs the real shot rule (TFRadar_OnPlayerShot) for that player at his position, with no bullet: hearers get their records, hearing bots get their news.
=================
*/
static void Cmd_TestRadarShot_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_radar_shot <shooter#>\n" );
		return;
	}
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	if( !p || !p->IsPlayer())
	{
		ALERT( at_console, "tf_test_radar_shot: player %s not found\n", CMD_ARGV( 1 ));
		return;
	}
	TFRadar_OnPlayerShot( p, false );
	ALERT( at_console, "tf_test_radar_shot: shot of player %s at (%.0f %.0f %.0f)\n", CMD_ARGV( 1 ), p->pev->origin.x, p->pev->origin.y, p->pev->origin.z );
}

int TFRadar_DevLastSent( int client, TFRadarDevEntry *out, int cap, float *sentAt )
{
	if( sentAt )
		*sentAt = 0.0f;
	if( client < 1 || client > TFRADAR_MAX_PLAYERS )
		return 0;
	if( sentAt )
		*sentAt = g_lastSentAt[client];
	int n = 0;
	for( size_t i = 0; i < g_lastSent[client].size() && n < cap; i++, n++ )
	{
		const SentEntry &s = g_lastSent[client][i];
		out[n].ent = s.entindex;
		out[n].flags = s.flags;
		out[n].org[0] = s.origin.x;
		out[n].org[1] = s.origin.y;
		out[n].org[2] = s.origin.z;
	}
	return n;
}

int TFRadar_DevLeakCount( void ) { return g_leakCount; }
int TFRadar_DevHostageLeaks( void ) { return g_hostageLeaks; }
int TFRadar_DevHostageProbeLeaks( void ) { return g_hostageProbeLeaks; }
void TFRadar_DevHostageIgnoreRule( bool on ) { g_devHostageIgnoreRule = on; }
int TFRadar_DevNemesisShots( void ) { return g_nemesisShots; }
int TFRadar_DevProbeLeaks( void ) { return g_probeLeaks; }

int CTFRadar::DevProbe( CBasePlayer *client, CBasePlayer *nemesis )
{
	if( !client || !nemesis )
		return -1;
	std::vector<CBaseEntity *> one, none;
	one.push_back( nemesis );
	std::vector<int> heardIdx;
	std::vector<float> heardPos;
	heardIdx.push_back( nemesis->entindex());
	heardPos.push_back( nemesis->pev->origin.x );
	heardPos.push_back( nemesis->pev->origin.y );
	heardPos.push_back( nemesis->pev->origin.z );
	BombNow noBomb;
	g_probing = true;
	g_probeSent.clear();
	SendTo( client, one, one, heardIdx, heardPos, noBomb, one );
	g_probing = false;
	int held = 0;
	for( size_t i = 0; i < g_probeSent.size(); i++ )
		if( g_probeSent[i].entindex == nemesis->entindex())
			held++;
	return held;
}

int TFRadar_DevLastHostages( int client, int *ents, int cap, float *sentAt )
{
	if( sentAt )
		*sentAt = 0.0f;
	if( client < 1 || client > TFRADAR_MAX_PLAYERS )
		return 0;
	if( sentAt )
		*sentAt = g_lastSentAt[client];
	int n = 0;
	for( size_t i = 0; i < g_lastSent[client].size() && n < cap; i++ )
		if( tf_radar_rules::IsHostageEntry( g_lastSent[client][i].flags ))
			ents[n++] = g_lastSent[client][i].entindex;
	return n;
}

/*
=================
tf_test_radar_audit

Debug-only. For every human receiver, checks the last list it was sent against the rules (no entry for a dead or unassigned player, none for players in a team-less game play,
every teammate entry a living same-team member and every such member there, every enemy entry a shooter this receiver heard within the hold and the range while alive and
unflashed, nothing else: the anti-wallhack check). PASS / FAIL per check.
=================
*/
static void Cmd_TestRadarAudit_f( void )
{
	if( !g_pGameRules )
		return;
	const tf_radar_rules::Policy pol = CurrentPolicy();
	const float hold = bound( tf_radar_reveal_hold.value, 0.0f, 10.0f );
	CBasePlayer *members[TFRADAR_MAX_PLAYERS];
	const int numMembers = GatherMembers( members );
	int fails = 0, checks = 0;
	auto check = [&]( bool ok, int rc, const char *what )
	{
		checks++;
		if( !ok )
			fails++;
		ALERT( at_console, "tf_test_radar_audit: %s client=%d %s\n", ok ? "PASS" : "FAIL", rc, what );
	};

	for( int r = 0; r < numMembers; r++ )
	{
		CBasePlayer *rc = members[r];
		const int ri = rc->entindex();
		if( FBitSet( rc->pev->flags, FL_FAKECLIENT ) || ri > TFRADAR_MAX_PLAYERS )
			continue;
		const std::vector<SentEntry> &sent = g_lastSent[ri];
		if( g_lastSentAt[ri] <= 0.0f )
		{
			ALERT( at_console, "tf_test_radar_audit: skip client=%d (nothing sent yet)\n", ri );
			continue;
		}
		const float at = g_lastSentAt[ri];
		const int team = (int)rc->m_tfTeam;
		const bool teamed = tf_radar_rules::RelationOf( team, team ) == tf_radar_rules::Relation::Teammate;
		int teammateEntries = 0, playerEntries = 0;
		bool okTeammates = true, okEnemies = true, okAlive = true, okHostages = true, okNoNemesis = true, okTracked = true;
		int hostageEntries = 0, trackedEntries = 0;
		for( size_t i = 0; i < sent.size(); i++ )
		{
			const SentEntry &e = sent[i];
			if( tf_radar_rules::IsHostageEntry( e.flags ))
			{
				// P15cv.4 (H128): a hostage entry is a living hostage, in the radar of a Special Force player or a team-less spectator only (alive or not)
				hostageEntries++;
				CBaseEntity *he = e.entindex > gpGlobals->maxClients ? CBaseEntity::Instance( INDEXENT( e.entindex )) : nullptr;
				bool known = false;
				for( int k = 0; k < g_numRadarHostages; k++ )
					if( g_radarHostages[k].ent == e.entindex && tf_radar_rules::HostageShownTo( team, g_hostageRound ))
						known = true;
				if( !he || !he->IsAlive() || !g_hostageRound || e.flags != TFRADAR_FLAG_HOSTAGE || !known )
					okHostages = false;
				continue;
			}
			if( e.entindex < 1 || e.entindex > gpGlobals->maxClients || ( e.flags & TFRADAR_FLAG_BOMB ))
				continue;
			playerEntries++;
			CBasePlayer *t = (CBasePlayer *)UTIL_PlayerByIndex( e.entindex );
			if( t && t->IsAlive() && tf_zombie_server::IsNemesis( t ) && !( rc->IsAlive() && tf_zombie_server::IsNemesis( rc )))
				okNoNemesis = false;	// P15cs.3: a living nemesis is in nobody's message but a living nemesis's
			if( e.flags & TFRADAR_FLAG_TEAMMATE )
			{
				teammateEntries++;
				if( !t || !t->IsAlive() || tf_radar_rules::RelationOf( team, (int)t->m_tfTeam ) != tf_radar_rules::Relation::Teammate )
					okTeammates = false;
			}
			else if( e.flags == TFRADAR_FLAG_SPOTTED )
			{
				// P15cs.3: a live tracked entry: only a living nemesis gets it, only for a living human, at his real position
				trackedEntries++;
				if( !t || !t->IsAlive() || !rc->IsAlive() || !tf_zombie_server::IsNemesis( rc ) || !tf_zombie_server::IsHuman( t ) || ( t->pev->origin - e.origin ).Length() > 20.0f )
					okTracked = false;
			}
			else
			{
				float p[3];
				const ShotTrace &tr = g_shotTrace[ri][e.entindex];
				// the list was sent at `at`; a shot heard after that (the audit runs between sends) leaves the record newer than the list: either time counts
				const bool heardThen = g_TFRadar.Book().Classify( ri, e.entindex, at, hold, p ) == tf_radar_rules::EnemyState::Heard || g_TFRadar.Book().Classify( ri, e.entindex, gpGlobals->time, hold, p ) == tf_radar_rules::EnemyState::Heard;
				const bool heard = ( e.flags & TFRADAR_FLAG_LASTKNOWN ) && heardThen
					&& fabsf( p[0] - e.origin.x ) < 1.0f && fabsf( p[1] - e.origin.y ) < 1.0f && fabsf( p[2] - e.origin.z ) < 1.0f;
				if( !heard || !t || tf_radar_rules::RelationIn( pol, ri, team, e.entindex, (int)t->m_tfTeam ) != tf_radar_rules::Relation::Enemy
					|| !tr.valid || !( tr.dist <= tr.rangeU ) || !tr.alive || tr.flashed )
					okEnemies = false;
			}
		}
		check( pol.heardEnemies || pol.teammates || playerEntries == 0, ri, "no player entry in a mode without teams" );
		check( teamed || pol.everyoneEnemy || playerEntries == 0, ri, "no player entry for an unassigned receiver (unless the policy is everyone-enemy)" );
		if( g_lastSentAt[ri] > 0.0f && !rc->IsAlive())
			okAlive = playerEntries == 0;
		check( okAlive, ri, "no player entry for a dead receiver" );
		check( okTeammates, ri, "every teammate entry is a living same-team member" );
		check( okHostages, ri, UTIL_VarArgs( "every hostage entry (%d) is a living hostage of the team that controls it, for a living member of that team", hostageEntries ));
		check( okNoNemesis, ri, "no living nemesis in the message of anybody but a living nemesis (P15cs.3)" );
		check( okTracked, ri, UTIL_VarArgs( "every live tracked entry (%d) is a living human of a living nemesis's message (P15cs.3)", trackedEntries ));
		check( okEnemies, ri, "every enemy entry is a shooter heard within the hold, range, alive and unflashed" );
		if( rc->IsAlive() && tf_zombie_server::IsNemesis( rc ) && sent.size() < TFRADAR_MAX_ENTRIES )
		{
			int living = 0;
			for( int i = 0; i < numMembers; i++ )
				if( members[i] != rc && members[i]->IsAlive() && tf_zombie_server::IsHuman( members[i] ))
					living++;
			check( living == trackedEntries, ri, UTIL_VarArgs( "a living nemesis's list holds every living human (%d of %d)", trackedEntries, living ));
		}
		else
			check( trackedEntries == 0, ri, "no live tracked entry for anybody but a living nemesis" );
		if( pol.teammates && teamed && rc->IsAlive() && sent.size() < TFRADAR_MAX_ENTRIES )
		{
			int living = 0;
			for( int i = 0; i < numMembers; i++ )
				if( members[i] != rc && members[i]->IsAlive() && tf_radar_rules::RelationOf( team, (int)members[i]->m_tfTeam ) == tf_radar_rules::Relation::Teammate )
					living++;
			check( living == teammateEntries, ri, UTIL_VarArgs( "every living teammate has an entry (%d of %d)", teammateEntries, living ));
		}
	}
	ALERT( at_console, "tf_test_radar_audit: %s (%d checks, %d failed)\n", fails ? "FAIL" : "PASS", checks, fails );
}

/*
=================
tf_test_bot_shotnews <bot#> <shooter#>

Debug-only. After tf_test_radar_shot <shooter#>: the bot has a Radar entry for the shooter at the firing position when the rule says it heard, none otherwise
(an entry it did not hear itself is only reported: it may have been told by a bot teammate).
=================
*/
static void Cmd_TestBotShotNews_f( void )
{
	if( CMD_ARGC() < 3 || !g_pGameRules )
	{
		ALERT( at_console, "usage: tf_test_bot_shotnews <bot#> <shooter#>\n" );
		return;
	}
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	CBasePlayer *shooter = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	CTfBot *ctl = bot ? tf_bot_manager::Find( bot->entindex()) : nullptr;
	if( !bot || !shooter || !ctl )
	{
		ALERT( at_console, "tf_test_bot_shotnews: FAIL bot or shooter not found\n" );
		return;
	}
	const float now = gpGlobals->time;
	const tf_radar_rules::Member m = MakeMember( bot, now );
	const float pos[3] = { shooter->pev->origin.x, shooter->pev->origin.y, shooter->pev->origin.z };
	const tf_radar_rules::HearResult r = tf_radar_rules::Hears( m, shooter->entindex(), (int)shooter->m_tfTeam, pos, tf_radar_rules::HearRangeUnits( bound( tf_radar_shot_hear_range_m.value, 0.0f, 200.0f )), false, CurrentPolicy().everyoneEnemy );
	const bool heard = tf_radar_rules::BotGetsShotNews( CurrentPolicy(), r );
	const tf_bot::Entry *e = ctl->Mem().LastKnown( shooter->entindex());
	const bool has = e && e->src == tf_bot::KnowSource::Radar && now - e->time <= tf_bot::kRadarShotFresh + 0.25f;
	const float d = ( bot->pev->origin - shooter->pev->origin ).Length() / tf_radar_rules::kInchesPerMeter;
	bool ok;
	if( heard )
		ok = has && e && fabsf( e->pos.x - pos[0] ) < 1.0f && fabsf( e->pos.y - pos[1] ) < 1.0f && fabsf( e->pos.z - pos[2] ) < 1.0f;
	else
		ok = true;	// not heard by itself: an entry (told by a bot teammate) is reported, not failed
	ALERT( at_console, "tf_test_bot_shotnews: %s bot=%d shooter=%d dist=%.1fm result=%s entry=%s action=%s\n", ok ? "PASS" : "FAIL", bot->entindex(), shooter->entindex(), d,
		tf_radar_rules::HearResultName( r ), has ? ( heard ? "radar" : "radar-told" ) : "none", ctl->ShotNewsAction());
}
#endif // TF_DEV_TESTS
