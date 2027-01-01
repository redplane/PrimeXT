/*
tf_hostage_server.cpp - Tactical Force P15cm.1: the hostages of a hostage rescue round (see tf_hostage_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "npc/npc_hostage.h"
#include "tf_hostage_server.h"
#include "tf_hostage_rules.h"
#include "tf_loadout_server.h"
#include "tf_teams.h"
#include "user_messages.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "bot/tf_bot_team.h"
#include "tf_chat_server.h"
#include <math.h>
#include <string.h>
#include <vector>
#include <stdio.h>

extern int ED_SpawnEdict( edict_t *ent );
extern void DispatchKeyValue( edict_t *pentKeyvalue, KeyValueData *pkvd );

static_assert( tf_hostage_rules::kAbilityHostage == ( tf_nav::kAbilityWalk | tf_nav::kAbilityRun | tf_nav::kAbilityCrouchMove | tf_nav::kAbilityJump | tf_nav::kAbilityDrop ), "kAbilityHostage mirrors tf_nav::Ability" );
static_assert( tf_hostage_rules::kLinkFlagJump == tf_nav::kLinkJump && tf_hostage_rules::kLinkFlagDouble == tf_nav::kLinkDouble && tf_hostage_rules::kLinkFlagCrouchJump == tf_nav::kLinkCrouchJump
	&& tf_hostage_rules::kLinkDerivedDropBit == tf_nav::kLinkDerivedDrop, "the link bits of tf_hostage_rules mirror tf_nav" );

#ifdef TF_DEV_TESTS
void TF_DevShotOnRescue( CBasePlayer *leader );		// P15cm.7c evidence (tf_bot_flank_test.cpp)
#endif

namespace tf_hostage_server
{
namespace
{
bool g_relaxNoHostage = false;			// P15cm.7d: the mapper's kNodeNoHostage is not a wall on this map (see ReviewStranding); cleared with every new map
int g_compCount = -1;
bool g_strandLogged = false;

// H23, H42: no link into a waypoint node flagged kNodeNoHostage (the mesh has no such flag; P15cm.7d: unless the flags strand a hostage, see ReviewStranding); the links a breakable blocks stay closed as for every NPC;
// only the links a person takes (HostageMayTake: no crouch-jump, no boost jump, a jump up to 46 u up and 96 u across, a drop up to 210 u); P15cm.7d: and not a link the hostages themselves have reported stuck (learned, 45 s)
class HostageLinkCostImpl : public tf_nav::ILinkCost
{
public:
	bool Allowed( int from, int slot ) const override
	{
		const tf_nav::Graph &g = tf_nav_world::Graph();
		if( g.Valid( from ) && slot >= 0 && slot < g.At( from ).linkCount )
		{
			const tf_nav::Node &a = g.At( from );
			const tf_nav::Link &l = a.links[slot];
			if( g.Valid( l.to ))
			{
				const tf_nav::Node &b = g.At( l.to );
				if(( b.flags & tf_nav::kNodeNoHostage ) && !g_relaxNoHostage )
					return false;
				const float dx = b.floor.x - a.floor.x, dy = b.floor.y - a.floor.y;
				const tf_hostage_rules::LinkFacts f = { l.flags, l.derived, b.floor.z - a.floor.z, sqrtf( dx * dx + dy * dy ) };
				if( !tf_hostage_rules::HostageMayTake( f ))
					return false;
				// P15cm.7d (H51): a link the hostages reported stuck (learned, 45 s) is closed here too, so the components and the goal marking see it and a room whose way out is closed counts as stranded;
				// a plain walk link (no jump, no drop) that two bots found impassable (cs_italy 363 -> 21: both bots and hostages failed it, again and again) is closed for the hostages as well: a wall is a wall
				if( tf_nav_world::LinkBlocked( tf_hostage_rules::kAbilityHostage, from, slot ))
					return false;
				const bool plain = !( l.flags & ( tf_nav::kLinkJump | tf_nav::kLinkDouble | tf_nav::kLinkCrouchJump )) && !( l.derived & tf_nav::kLinkDerivedDrop );
				if( plain && tf_nav_world::LinkBlockedForAny( from, slot ))
					return false;
			}
		}
		tf_nav::Blocker b;
		return !tf_nav_world::Blockers().Get( from, slot, b );
	}
	float ExtraCost( int, int ) const override { return 0.0f; }
};
HostageLinkCostImpl g_linkCost;

constexpr int kMaxZones = 64;
Record g_records[kMaxRecords];
int g_recordCount = 0;
tf_hostage_rules::Zone g_zones[kMaxZones];
int g_zoneCount = 0, g_funcZones = 0, g_infoZones = 0, g_fallbackZones = 0;
int g_rescued = 0;
int g_target = 0;		// P15cx.10 (H184): the rescue target (1) of the round start
int g_killTarget = 0;		// P15cx.10 (H184): every hostage of the round start
tf_round_rules::HostageFirst g_first = tf_round_rules::HostageFirst::None;	// the first target reached this round (latched)
bool g_lateLogged = false;
// P15cv.3 (H129): what each human client was last sent (by slot, keyed by the edict serial so a new player in a slot is a new audience)
struct SentState { int serial; bool valid; int alive, rescued, dead, target; };
SentState g_sent[33];
float g_countsNext = 0.0f;
int g_sentTotal = 0, g_sentToRebel = 0;
int g_round = 0;
tf_hostage_rules::FightLog g_fight;	// P15cm.3
int g_handovers = 0;		// P15ct.7: the hand-overs of this round
float g_liveAt = -1.0f;		// P15ct.8 (H109): the time the round went Live (-1 = not yet)
int g_runsAhead = 0;	// P15cx.1: the runs of this round that started from Led by Special Force
struct HoldCount { char why[16]; int n; };
HoldCount g_holds[12];
int g_holdKinds = 0;
int g_runsStarted = 0, g_runsRescued = 0, g_runsUnsafe = 0, g_runsHid = 0;	// P15ct.8: the zone runs of this round
float g_searchTime = -1.0f;	// P15ct.8 (AC9): the zone-run route searches of this server frame
int g_searchUsed = 0;
#ifdef TF_DEV_TESTS
float g_costTime = -1.0f, g_costFrame = 0.0f, g_costFrameMax = 0.0f, g_costTotal = 0.0f, g_costCallMax = 0.0f;	// P15ct.8 (AC9): the time the zone-run code takes (microseconds), per frame and per call
int g_costCalls = 0;
#endif
int g_listIdx[kMaxRecords], g_listSerial[kMaxRecords];	// P15cm.6: HostageEntitiesFrame: edict numbers and serials, never entity pointers (a hostage rescued or killed later in the frame is freed at once by the engine)
float g_listAt = -1.0f;
int g_listN = 0;
#ifdef TF_DEV_TESTS
float g_forcedRoll = -1.0f;
int g_sentAlive = -1, g_sentRescued = 0, g_sentDead = 0, g_sentKiller = 0;	// P15cm.5
#endif

bool LiveHostage( CBaseEntity *e )
{
	if( !e || !e->edict() || e->edict()->free || ( e->pev->flags & FL_KILLME ) || e->pev->deadflag != DEAD_NO || e->pev->health <= 0 )
		return false;
	const CNpcHostage *h = dynamic_cast<CNpcHostage *>( e );
	return !h || ( !h->Dying() && !h->Rescued());	// a hostage that is dying counts as dead in the frame it is killed
}

const char *TeamName( int team )
{
	return team == 1 ? "rebel" : ( team == 2 ? "sf" : ( team == 0 ? "none" : "other" ));
}

const char *FirstName( tf_round_rules::HostageFirst f )
{
	return f == tf_round_rules::HostageFirst::Killed ? "killed" : ( f == tf_round_rules::HostageFirst::Rescued ? "rescued" : "none" );
}

// the human clients that learn the hostage situation (H129, H132): a real client (not a bot) whose team KnowsHostages
bool IsHumanClient( CBasePlayer *p )
{
	return p && p->IsPlayer() && !FBitSet( p->pev->flags, FL_FAKECLIENT );
}

void Kv( edict_t *ent, const char *cls, const char *key, const char *value )
{
	KeyValueData kvd;
	kvd.szClassName = (char *)cls;
	kvd.szKeyName = (char *)key;
	kvd.szValue = (char *)value;
	kvd.fHandled = false;
	DispatchKeyValue( ent, &kvd );
}
}

void Clear( void )
{
	g_recordCount = 0;
	g_listAt = -1.0f;
	g_zoneCount = g_funcZones = g_infoZones = g_fallbackZones = 0;
	g_rescued = 0;
	g_target = 0;
	g_killTarget = 0;
	g_first = tf_round_rules::HostageFirst::None;
	g_lateLogged = false;
	g_round = 0;
	g_fight = tf_hostage_rules::FightLog();
	Turns().Clear();
	g_relaxNoHostage = false;		// P15cm.7d: a new map respects the mapper's flags again
	g_strandLogged = false;
	g_compCount++;
}

void BeginMap( void )
{
	tf_hostage_rules::Zone found[kMaxZones];
	int n = 0;
	g_funcZones = g_infoZones = g_fallbackZones = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "func_hostage_rescue" )) != nullptr && n < kMaxZones )
	{
		const float mn[3] = { e->pev->absmin.x, e->pev->absmin.y, e->pev->absmin.z }, mx[3] = { e->pev->absmax.x, e->pev->absmax.y, e->pev->absmax.z };
		found[n++] = tf_hostage_rules::BrushZone( mn, mx );
		g_funcZones++;
	}
	e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "info_hostage_rescue" )) != nullptr && n < kMaxZones )
	{
		const float o[3] = { e->pev->origin.x, e->pev->origin.y, e->pev->origin.z };
		found[n++] = tf_hostage_rules::PointZone( o );
		g_infoZones++;
	}
	float spawns[kMaxZones][3];
	int nSpawns = 0;
	e = nullptr;
	// H29 (P15ct.3): the fallback zone stays 4 m round info_player_start (the map's CT spawn, now the Rebels' side), never round the swapped Special Force spawn (info_player_deathmatch, beside the hostages)
	while(( e = UTIL_FindEntityByClassname( e, tf_teams::SpawnClass( tf_teams::Team::SpecialForce ))) != nullptr && nSpawns < kMaxZones )
	{
		spawns[nSpawns][0] = e->pev->origin.x;
		spawns[nSpawns][1] = e->pev->origin.y;
		spawns[nSpawns][2] = e->pev->origin.z;
		nSpawns++;
	}
	g_zoneCount = tf_hostage_rules::BuildZones( found, n, spawns, nSpawns, g_zones, kMaxZones );
	g_fallbackZones = n > 0 ? 0 : g_zoneCount;
	ALERT( at_console, "TFHOSTAGE zones func=%d info=%d fallback=%d map=%s\n", g_funcZones, g_infoZones, g_fallbackZones, STRING( gpGlobals->mapname ));
	if( g_zoneCount == 0 )
		ALERT( at_console, "TFHOSTAGE map has no rescue zone and no Special Force spawn: no hostage can be rescued\n" );
	ALERT( at_console, "TFHOSTAGE map hostages=%d\n", g_recordCount );
}

void NoteMapHostage( const Record &r )
{
	if( g_recordCount >= kMaxRecords )
	{
		ALERT( at_console, "TFHOSTAGE record table full (%d): a hostage of the map is not restored at the round start\n", kMaxRecords );
		return;
	}
	g_records[g_recordCount++] = r;
}

int RecordCount( void ) { return g_recordCount; }
int Zones( tf_hostage_rules::Zone *out, int cap )
{
	int n = 0;
	for( ; n < g_zoneCount && n < cap; n++ )
		out[n] = g_zones[n];
	return n;
}

int RecordOrigins( float ( *out )[3], int cap )
{
	int n = 0;
	for( ; n < g_recordCount && n < cap; n++ )
	{
		out[n][0] = g_records[n].origin.x;
		out[n][1] = g_records[n].origin.y;
		out[n][2] = g_records[n].origin.z;
	}
	return n;
}
int RescuedCount( void ) { return g_rescued; }
#ifdef TF_DEV_TESTS
namespace { int g_botRescues = 0; }
int BotRescues( void ) { return g_botRescues; }
#endif

int ResetRound( void )
{
	// every hostage of the last round goes at once (living, dead or the corpse of one), then every record is created again as at the map load
	CBaseEntity *e = nullptr;
	int removed = 0;
	while(( e = UTIL_FindEntityByClassname( e, tf_hostage_rules::kClassname )) != nullptr )
	{
		if( e->pev->flags & FL_KILLME )
			continue;
		e->pev->solid = SOLID_NOT;
		e->pev->effects |= EF_NODRAW;
		UTIL_Remove( e );
		removed++;
	}
	g_rescued = 0;
	g_listAt = -1.0f;
	g_first = tf_round_rules::HostageFirst::None;	// P15cv.3: a new round, a new race
	g_lateLogged = false;
	g_fight = tf_hostage_rules::FightLog();	// the shots of the last round do not frighten the new one
	Turns().Clear();
	g_round++;
	int created = 0;
	for( int i = 0; i < g_recordCount; i++ )
	{
		const Record &r = g_records[i];
		CBaseEntity *h = CreateEntityByName( tf_hostage_rules::kClassname );
		if( !h )
			continue;
		char buf[96];
		snprintf( buf, sizeof( buf ), "%g %g %g", r.origin.x, r.origin.y, r.origin.z );
		Kv( h->edict(), tf_hostage_rules::kClassname, "origin", buf );
		snprintf( buf, sizeof( buf ), "%g %g %g", r.angles.x, r.angles.y, r.angles.z );
		Kv( h->edict(), tf_hostage_rules::kClassname, "angles", buf );
		// P15cq.2 (H67): the mapper's model, skin and body keys are not replayed: a hostage always shows the model of its characteristic
		if( r.trait[0] )
			Kv( h->edict(), tf_hostage_rules::kClassname, "trait", r.trait );
		if( ED_SpawnEdict( h->edict()) && !( h->pev->flags & FL_KILLME ))
			created++;
	}
	char holdText[256] = "";
	for( int i = 0; i < g_holdKinds; i++ )
	{
		char one[40];
		snprintf( one, sizeof( one ), "%s%s:%d", i ? "," : "", g_holds[i].why, g_holds[i].n );
		strncat( holdText, one, sizeof( holdText ) - strlen( holdText ) - 1 );
	}
	if( !g_holdKinds )
		strcpy( holdText, "none" );
	ALERT( at_console, "TFHOSTAGE round=%d hostages=%d removed=%d created=%d handovers-last-round=%d zone-runs-last-round=%d alone=%d unsafe=%d hid=%d ahead=%d holds=%s\n", g_round, g_recordCount, removed, created, g_handovers,
		g_runsStarted, g_runsRescued, g_runsUnsafe, g_runsHid, g_runsAhead, holdText );
	g_handovers = 0;
#ifdef TF_DEV_TESTS
	ALERT( at_console, "TFHOSTAGE zone-run-cost round=%d frame-max=%.0fus call-max=%.0fus avg-call=%.1fus calls=%d\n", g_round, g_costFrameMax, g_costCallMax, g_costCalls ? g_costTotal / g_costCalls : 0.0f, g_costCalls );
	g_costFrameMax = g_costCallMax = g_costTotal = 0.0f;
	g_costCalls = 0;
#endif
	g_runsStarted = g_runsRescued = g_runsUnsafe = g_runsHid = g_runsAhead = 0;
	g_holdKinds = 0;
	g_target = tf_round_rules::HostageRescueTarget( created );	// P15cx.10 (H184): one rescue wins, every hostage dead loses
	g_killTarget = tf_round_rules::HostageKillTarget( created );
	ALERT( at_console, "TFHOSTAGE target round=%d hostages=%d target=%d rescue=%d kill=%d\n", g_round, created, g_target, g_target, g_killTarget );
	for( SentState &s : g_sent )
		s.valid = false;	// every client is sent the new round's counts
	g_liveAt = -1.0f;
	if( g_round <= 1 || g_relaxNoHostage == false )
		ReviewStranding();		// P15cm.7d (H51)
	SendCounts( nullptr );	// P15cm.5: the new round's counts (alive = the records, 0 rescued, 0 dead)
	return removed;
}

tf_round_rules::HostageCounts Counts( void )
{
	tf_round_rules::HostageCounts c = { g_recordCount, 0, g_rescued, 0, g_target > 0 ? g_target : tf_round_rules::HostageRescueTarget( g_recordCount ), g_first, g_killTarget > 0 ? g_killTarget : tf_round_rules::HostageKillTarget( g_recordCount ) };
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, tf_hostage_rules::kClassname )) != nullptr )
		if( LiveHostage( e ))
			c.alive++;
	c.dead = c.total - c.alive - c.rescued;	// a hostage lost any other way (removed, out of the world) counts as dead
	if( c.dead < 0 )
		c.dead = 0;
	return c;
}

// P15cm.5, P15cv.3 (H129): the TFHostage counts message (see tf_hostage_rules::EncodeCounts); the characteristic is never sent (H14). One message per human client that KnowsHostages and whose
// values or audience changed; a Rebel (a ghost too) is never sent one, and a client that stopped knowing (switched to Rebel) is forgotten, so the counts are sent again when he comes back
static void SendCountsTo( CBasePlayer *p, const tf_round_rules::HostageCounts &c, bool force )
{
	const int idx = p->entindex();
	if( idx < 1 || idx > 32 )
		return;
	SentState &s = g_sent[idx];
	const int team = (int)p->m_tfTeam;
	if( !tf_hostage_rules::KnowsHostages( team ))
	{
		s.valid = false;
		return;
	}
	const int serial = p->edict()->serialnumber;
	if( s.serial != serial )
	{
		s.serial = serial;
		s.valid = false;
	}
	if( s.valid && !force && s.alive == c.alive && s.rescued == c.rescued && s.dead == c.dead && s.target == c.target )
		return;
	const tf_hostage_rules::HudCounts hc = { c.alive, c.rescued, c.dead, c.target };
	unsigned char buf[tf_hostage_rules::kMsgMaxSize];
	const int n = tf_hostage_rules::EncodeCounts( hc, buf );
	MESSAGE_BEGIN( MSG_ONE, gmsgTFHostage, NULL, p->edict() );
		for( int i = 0; i < n; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
	s.valid = true;
	s.alive = c.alive;
	s.rescued = c.rescued;
	s.dead = c.dead;
	s.target = c.target;
	g_sentTotal++;
	if( team == 1 )
		g_sentToRebel++;	// never happens: KnowsHostages( 1 ) is false (AC4 counter)
	ALERT( at_console, "TFHOSTAGE sent counts alive=%d rescued=%d dead=%d target=%d to=%d team=%s\n", c.alive, c.rescued, c.dead, c.target, idx, TeamName( team ));
}

void SendCounts( CBasePlayer *to )
{
	if( !gmsgTFHostage )
		return;
	const tf_round_rules::HostageCounts c = Counts();
#ifdef TF_DEV_TESTS
	g_sentAlive = c.alive;
	g_sentRescued = c.rescued;
	g_sentDead = c.dead;
#endif
	g_countsNext = gpGlobals->time + 0.25f;
	if( to )
	{
		if( IsHumanClient( to ))
		{
			if( to->entindex() >= 1 && to->entindex() <= 32 )
				g_sent[to->entindex()].valid = false;	// a late joiner (or a forced send): the counts go to him whatever was sent before
			SendCountsTo( to, c, true );
		}
		return;
	}
	for( int i = 1; i <= gpGlobals->maxClients && i <= 32; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( IsHumanClient( p ))
			SendCountsTo( p, c, false );
	}
}

void CountsFrame( void )
{
	if( !gmsgTFHostage || gpGlobals->time < g_countsNext )
		return;
	SendCounts( nullptr );	// at most 4 Hz: only a client whose audience or values changed is sent anything
}

void SendKilled( int killerIndex )
{
	if( !gmsgTFHostage )
		return;
	unsigned char buf[tf_hostage_rules::kMsgMaxSize];
	const int n = tf_hostage_rules::EncodeKilled( killerIndex, buf );
	for( int i = 1; i <= gpGlobals->maxClients && i <= 32; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !IsHumanClient( p ))
			continue;
		const int team = (int)p->m_tfTeam;
		if( !tf_hostage_rules::KnowsHostages( team ))
			continue;	// H132: a Rebel is not sent the kill-feed row of a hostage death
		MESSAGE_BEGIN( MSG_ONE, gmsgTFHostage, NULL, p->edict() );
			for( int k = 0; k < n; k++ )
				WRITE_BYTE( buf[k] );
		MESSAGE_END();
		ALERT( at_console, "TFHOSTAGE sent killed killer=%d to=%d team=%s\n", killerIndex, i, TeamName( team ));
	}
#ifdef TF_DEV_TESTS
	g_sentKiller = killerIndex;
#endif
}

int TargetOf( void ) { return g_target > 0 ? g_target : tf_round_rules::HostageRescueTarget( g_recordCount ); }
int KillTargetOf( void ) { return g_killTarget > 0 ? g_killTarget : tf_round_rules::HostageKillTarget( g_recordCount ); }
int FirstReached( void ) { return (int)g_first; }

const tf_nav::ILinkCost *HostageLinkCost( void ) { return &g_linkCost; }

int HostageComponent( int node, float now )
{
	static std::vector<int> comp;
	static float at = -100.0f;
	static int count = -1, gen = -1;
	if( !tf_nav_world::Loaded())
		return -1;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( count != g.Count() || now - at > 5.0f || now < at || gen != g_compCount )
	{
		g.Components( tf_hostage_rules::kAbilityHostage, &g_linkCost, comp );
		count = g.Count();
		gen = g_compCount;
		at = now;
	}
	return node >= 0 && node < (int)comp.size() ? comp[node] : -1;
}

#ifdef TF_DEV_TESTS
cvar_t tf_dev_hostage_walkblock = { "tf_dev_hostage_walkblock", "0", FCVAR_SERVER };	// P15ct.8: 1 = the last stretch of a zone run (the walk-in) never moves (a test of the other-goal fallback)
cvar_t tf_dev_hostage_zonerun = { "tf_dev_hostage_zonerun", "1", FCVAR_SERVER };	// P15ct.8: 0 = no hostage starts a zone run (a test aid: the stages that pin other hostage behaviour set it, the zone-run stages set it back)
cvar_t tf_dev_hostage_strict = { "tf_dev_hostage_strict", "1", FCVAR_SERVER };	// P15ct.7: 0 = the follow of before the strict follow (evidence only; the real game has no such setting)
#endif

bool ZoneRunOn( void )
{
#ifdef TF_DEV_TESTS
	return tf_dev_hostage_zonerun.value != 0.0f;
#else
	return true;
#endif
}

#ifdef TF_DEV_TESTS
cvar_t tf_dev_rescue_76 = { "tf_dev_rescue_76", "0", FCVAR_SERVER };	// P15cx.7: 1 = task 76 as merged (the "before" of the before / after evidence)
#endif
cvar_t tf_dev_rescue_83 = { "tf_dev_rescue_83", "0", FCVAR_SERVER };	// P15cx.8: 1 = task 83 as merged
cvar_t tf_dev_rescue_86 = { "tf_dev_rescue_86", "0", FCVAR_SERVER };	// P15cx.11: 1 = task 86 as merged
bool Rescue86( void )
{
	return tf_dev_rescue_86.value != 0.0f;
}

bool Rescue83( void )
{
	return tf_dev_rescue_83.value != 0.0f;
}

bool Rescue76( void )
{
#ifdef TF_DEV_TESTS
	return tf_dev_rescue_76.value != 0.0f;
#else
	return false;
#endif
}

bool StrictFollowOn( void )
{
#ifdef TF_DEV_TESTS
	return tf_dev_hostage_strict.value != 0.0f;
#else
	return true;
#endif
}

void NoteHandover( void ) { g_handovers++; }
void OnRoundLive( void ) { g_liveAt = gpGlobals->time; }
float LiveFor( void ) { return g_liveAt < 0.0f ? 0.0f : gpGlobals->time - g_liveAt; }
bool TakeRunSearch( void )
{
	if( gpGlobals->time != g_searchTime )
	{
		g_searchTime = gpGlobals->time;
		g_searchUsed = 0;
	}
	if( g_searchUsed >= 2 )
		return false;
	g_searchUsed++;
	return true;
}
void NoteRun( RunEvent e )
{
	switch( e )
	{
	case RunEvent::Started: g_runsStarted++; break;
	case RunEvent::RescuedAlone: g_runsRescued++; break;
	case RunEvent::EndedUnsafe: g_runsUnsafe++; break;
	case RunEvent::Hid: g_runsHid++; break;
	}
}
void NoteRunAhead( void ) { g_runsAhead++; }
void NoteHold( const char *why )
{
	for( int i = 0; i < g_holdKinds; i++ )
		if( !strcmp( g_holds[i].why, why ))
		{
			g_holds[i].n++;
			return;
		}
	if( g_holdKinds >= 12 )
		return;
	snprintf( g_holds[g_holdKinds].why, sizeof( g_holds[0].why ), "%s", why );
	g_holds[g_holdKinds++].n = 1;
}
#ifdef TF_DEV_TESTS
void NoteRunCost( float us )
{
	if( gpGlobals->time != g_costTime )
	{
		g_costTime = gpGlobals->time;
		g_costFrame = 0.0f;
	}
	g_costFrame += us;
	g_costTotal += us;
	g_costCalls++;
	if( g_costFrame > g_costFrameMax )
		g_costFrameMax = g_costFrame;
	if( us > g_costCallMax )
		g_costCallMax = us;
}
#endif
void RunCounts( int &started, int &rescued, int &unsafe, int &hid ) { started = g_runsStarted; rescued = g_runsRescued; unsafe = g_runsUnsafe; hid = g_runsHid; }
float SinceFight( const Vector &at, float radius )
{
	float best = 1e9f;
	for( int i = 0; i < g_fight.count; i++ )
	{
		const tf_hostage_rules::FightMark &m = g_fight.marks[i];
		const float age = gpGlobals->time - m.time;
		if( age < 0.0f || age >= best )
			continue;
		const float dx = m.pos[0] - at.x, dy = m.pos[1] - at.y, dz = m.pos[2] - at.z;
		if( sqrtf( dx * dx + dy * dy + dz * dz ) <= radius )
			best = age;
	}
	return best;
}
int Handovers( void ) { return g_handovers; }

void SetGuideOf( int leaderIndex, int guideSlot, const char *why )
{
	CNpcHostage *sib[32];
	const int n = FollowersOf( leaderIndex, sib, 32 );
	CBasePlayer *guide = guideSlot > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( guideSlot ) : nullptr;
	for( int i = 0; i < n; i++ )
		sib[i]->SetGuide( guide && guide->IsPlayer() && guide->IsAlive() ? guide : nullptr, why );
}

int FollowersOf( int leaderIndex, CNpcHostage **out, int cap )
{
	CBaseEntity *ents[kMaxRecords];
	const int n = HostageEntitiesFrame( ents, kMaxRecords );
	int count = 0;
	for( int i = 0; i < n && count < cap; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h || h->Dying() || h->Rescued() || ents[i]->pev->deadflag != DEAD_NO || !h->Following() || h->ControlRecord().leader != leaderIndex )
			continue;
		int at = count++;
		while( at > 0 && out[at - 1]->FollowKey() > h->FollowKey())
		{
			out[at] = out[at - 1];
			at--;
		}
		out[at] = h;
	}
	return count;
}

int HostageEntitiesFrame( CBaseEntity **out, int max )
{
	if( g_listAt != gpGlobals->time )
	{
		g_listAt = gpGlobals->time;
		static float reviewAt = -100.0f;
		if( !g_relaxNoHostage && ( gpGlobals->time - reviewAt > 3.0f || gpGlobals->time < reviewAt ))
		{
			reviewAt = gpGlobals->time;
			ReviewStranding();		// P15cm.7d (H51): a closed link can strand a hostage room in the middle of a round
		}
		CBaseEntity *ents[kMaxRecords];
		g_listN = HostageEntities( ents, kMaxRecords );
		for( int i = 0; i < g_listN; i++ )
		{
			g_listIdx[i] = ents[i]->entindex();
			g_listSerial[i] = ents[i]->edict()->serialnumber;
		}
	}
	int n = 0;
	for( int i = 0; i < g_listN && n < max; i++ )
	{
		// resolved again at every call: an entity freed since the list was built (a rescue, a kill, the round reset) is skipped
		edict_t *e = INDEXENT( g_listIdx[i] );
		if( FNullEnt( e ) || e->free || e->serialnumber != g_listSerial[i] || !e->pvPrivateData )
			continue;
		CBaseEntity *b = CBaseEntity::Instance( e );
		if( !b || ( b->pev->flags & FL_KILLME ))
			continue;
		out[n++] = b;
	}
	return n;
}

int Snapshot( tf_bot::HostageView *out, int cap, CBasePlayer *me )
{
	CBaseEntity *ents[kMaxRecords];
	const int n = HostageEntitiesFrame( ents, kMaxRecords );
	int count = 0;
	for( int i = 0; i < n && count < cap; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h || h->Dying() || h->Rescued() || ents[i]->pev->deadflag != DEAD_NO )
			continue;	// the list is from the start of the frame: one killed or rescued since is no longer a hostage to a bot
		tf_bot::HostageView v = {};
		v.ent = ents[i]->entindex();
		v.pos[0] = ents[i]->pev->origin.x;
		v.pos[1] = ents[i]->pev->origin.y;
		v.pos[2] = ents[i]->pev->origin.z + ents[i]->pev->mins.z;
		v.height = ents[i]->pev->maxs.z - ents[i]->pev->mins.z;
		v.alive = true;
		v.rescued = false;
		v.following = h->Following();
		CBaseEntity *l = h->Leader();
		v.leader = v.following && l ? l->entindex() : 0;
		v.cowering = h->Cowering();
		v.lockedForMe = me && h->LockedFor( me->entindex());
		v.pathToMe = -1.0f;
		out[count++] = v;
	}
	return count;
}

float ZoneHalfWidth( int i )
{
	if( i < 0 || i >= g_zoneCount )
		return 0.0f;
	const tf_hostage_rules::Zone &z = g_zones[i];
	const float w = z.maxs[0] - z.mins[0], d = z.maxs[1] - z.mins[1];
	return 0.5f * ( w < d ? w : d );
}

bool ZonePoint( int i, Vector &out )
{
	if( !ZoneCentre( i, out ))
		return false;
	// the floor under the middle of the box (a brush zone is a tall box)
	TraceResult tr;
	UTIL_TraceLine( out, out - Vector( 0, 0, 512.0f ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction < 1.0f && !tr.fAllSolid )
		out = tr.vecEndPos;
	return true;
}

float ZoneDepth( const Vector &p, int *zone )
{
	const float pt[3] = { p.x, p.y, p.z };
	float best = -1.0f;
	int bi = -1;
	for( int i = 0; i < g_zoneCount; i++ )
	{
		const float d = tf_hostage_rules::InsideDepth( g_zones[i], pt );
		if( d > best )
		{
			best = d;
			bi = i;
		}
	}
	if( zone )
		*zone = bi;
	return best;
}

float ZoneStopDepth( int zone )
{
	return tf_hostage_rules::ZoneStopDepthFor( ZoneHalfWidth( zone ));
}

bool NoHostageRelaxed( void ) { return g_relaxNoHostage; }

// P15cm.7d (H51): can every hostage of the map reach a rescue spot (any stage: deep, just inside, an approach node) in the graph a hostage walks? The mapper's kNodeNoHostage flags are respected as before
// (H23); but when they strand a hostage (cs_italy: the flag sits on the door of the upstairs hostage room, so its only way out was a one-way spur ending in a drop that cannot be walked) they stop being a
// wall for this map: the flag is then only an advice and the stairs are used. Evaluated at every round reset while the flags are still respected; once relaxed it stays so for the map. Returns the stranded count.
int ReviewStranding( void )
{
	if( !tf_nav_world::Loaded() || g_zoneCount <= 0 || g_recordCount <= 0 )
		return 0;
	static unsigned char goal[tf_nav::kMaxNodes];
	static int zoneOf[tf_nav::kMaxNodes];
	int stranded = 0;
	for( int pass = 0; pass < 2; pass++ )
	{
		stranded = 0;
		int first = -1;
		for( int i = 0; i < g_recordCount; i++ )
		{
			const int node = tf_nav_world::NearestReachableNode( g_records[i].origin, tf_hostage_rules::kAbilityHostage, nullptr );
			bool ok = false;
			for( int st = 0; st < kStageInsideAny && !ok && node >= 0; st++ )
				ok = MarkZoneGoals( goal, zoneOf, tf_nav::kMaxNodes, node, st, gpGlobals->time ) > 0;
			if( !ok )
			{
				stranded++;
				if( first < 0 )
					first = i;
			}
		}
		if( stranded == 0 || g_relaxNoHostage || pass == 1 )
		{
			if( stranded > 0 || pass == 1 || !g_strandLogged )
				ALERT( at_console, "TFHOSTAGE stranding map=%s hostages=%d stranded=%d no-hostage-flags=%s\n", STRING( gpGlobals->mapname ), g_recordCount, stranded, g_relaxNoHostage ? "relaxed" : "respected" );
			g_strandLogged = true;
			break;
		}
		g_relaxNoHostage = true;		// the flags strand a hostage: they are advice on this map (a second pass says whether that helped)
		g_compCount++;
		ALERT( at_console, "TFHOSTAGE stranded hostage record=%d (%d of %d): the kNodeNoHostage flags are only advice on this map\n", first, stranded, g_recordCount );
	}
	return stranded;
}

Vector RescuePoint( const Vector &feet )
{
	return Vector( feet.x, feet.y, feet.z + 36.0f );
}

int MarkZoneGoals( unsigned char *goal, int *zoneOf, int cap, int fromNode, int stage, float now )
{
	int marked = 0;
	if( !tf_nav_world::Loaded())
		return 0;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const int n = g.Count() < cap ? g.Count() : cap;
	const int fromComp = fromNode >= 0 ? HostageComponent( fromNode, now ) : -1;
	// P15cm.7d (H51): the zones' middles on the floor, once per call (the approach stage)
	Vector middle[kMaxZones];
	bool haveMiddle[kMaxZones] = {};
	if( stage == kStageApproach )
		for( int z = 0; z < g_zoneCount && z < kMaxZones; z++ )
			haveMiddle[z] = ZonePoint( z, middle[z] );
	for( int i = 0; i < n; i++ )
	{
		goal[i] = 0;
		zoneOf[i] = -1;
		const tf_nav::Node &nd = g.At( i );
		if( !g.NodeAllowed( i, tf_hostage_rules::kAbilityHostage ) || (( nd.flags & tf_nav::kNodeNoHostage ) && !g_relaxNoHostage ))
			continue;
		if( fromComp >= 0 && HostageComponent( i, now ) != fromComp )
			continue;
		const float pt[3] = { nd.floor.x, nd.floor.y, nd.floor.z };
		for( int z = 0; z < g_zoneCount; z++ )
		{
			if( stage == kStageApproach )
			{
				if( z >= kMaxZones || !haveMiddle[z] )
					continue;
				const float dx = middle[z].x - nd.floor.x, dy = middle[z].y - nd.floor.y;
				const float flat = sqrtf( dx * dx + dy * dy );
				const float dz = middle[z].z - nd.floor.z;
				if( !tf_hostage_rules::ApproachNodeOk( flat, dz, true ))
					continue;		// too far or too high or low: no probe needed
				const tf_nav::Vec3 to = tf_nav::MakeVec3( middle[z].x, middle[z].y, middle[z].z + 1.0f );
				if( !tf_nav_world::HullProbe( nullptr ).Direct( nd.floor, to ))
					continue;		// a wall in the way: this node does not reach the zone straight
				goal[i] = 1;
				zoneOf[i] = z;
				marked++;
				break;
			}
			const float d = tf_hostage_rules::InsideDepth( g_zones[z], pt );
			if( d >= 0.0f && ( stage != kStageDeep || d >= ZoneStopDepth( z )))
			{
				goal[i] = 1;
				zoneOf[i] = z;
				marked++;
				break;
			}
		}
	}
	return marked;
}

namespace
{
tf_hostage_rules::LinkTurns g_turns;
std::vector<short> g_width;		// per (node, link slot): the measured clear width across the link, -2 = not measured yet
int g_widthGen = -1, g_widthCount = -1;

// the clear width across a link: at six points along it, two world-only traces to the sides (64 u each at most); the least width is the narrowest place of the link (a door frame)
float MeasureWidth( const tf_nav::Vec3 &a, const tf_nav::Vec3 &b )
{
	const float dx = b.x - a.x, dy = b.y - a.y;
	const float len = sqrtf( dx * dx + dy * dy );
	if( len < 8.0f )
		return -1.0f;
	const float px = -dy / len, py = dx / len;
	float least = 1e9f;
	int sampled = 0;
	for( int k = 0; k <= 5; k++ )
	{
		const float t = (float)k / 5.0f;
		const Vector p( a.x + dx * t, a.y + dy * t, a.z + ( b.z - a.z ) * t + 36.0f );
		TraceResult tr;
		UTIL_TraceLine( p, p + Vector( px, py, 0.0f ) * 64.0f, ignore_monsters, nullptr, &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			continue;
		const float left = 64.0f * tr.flFraction;
		UTIL_TraceLine( p, p - Vector( px, py, 0.0f ) * 64.0f, ignore_monsters, nullptr, &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			continue;
		const float w = left + 64.0f * tr.flFraction;
		sampled++;
		if( w < least )
			least = w;
	}
	return sampled > 0 ? least : -1.0f;
}
}

bool LinkNarrow( int from, int to )
{
	if( !tf_nav_world::Loaded())
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	if( !g.Valid( from ) || !g.Valid( to ))
		return false;
	if( g_widthGen != tf_nav_world::Generation() || g_widthCount != g.Count())
	{
		g_width.assign( (size_t)g.Count() * tf_nav::kMaxLinks, (short)-2 );
		g_widthGen = tf_nav_world::Generation();
		g_widthCount = g.Count();
	}
	const tf_nav::Node &a = g.At( from ), &b = g.At( to );
	for( int s = 0; s < a.linkCount; s++ )
	{
		if( a.links[s].to != to )
			continue;
		short &w = g_width[(size_t)from * tf_nav::kMaxLinks + s];
		if( w == -2 )
		{
			const float m = MeasureWidth( a.floor, b.floor );
			w = m < 0.0f ? (short)-1 : (short)m;
		}
		const tf_hostage_rules::NarrowFacts f = { a.links[s].flags, a.links[s].derived, ( ( a.flags | b.flags ) & tf_nav::kNodeCrouch ) != 0, b.floor.z - a.floor.z, (float)w };
		return tf_hostage_rules::NarrowLink( f );
	}
	return false;
}

tf_hostage_rules::LinkTurns &Turns( void ) { return g_turns; }

bool HostageNear( const Vector &p, float radius )
{
	CBaseEntity *ents[kMaxRecords];
	const int n = HostageEntitiesFrame( ents, kMaxRecords );
	for( int i = 0; i < n; i++ )
		if(( ents[i]->pev->origin - p ).Length() <= radius )
			return true;
	return false;
}

int ZonesSeenFrom( const Vector &eye, float range, SeenZone *out, int cap )
{
	int n = 0;
	for( int i = 0; i < g_zoneCount && n < cap; i++ )
	{
		const tf_hostage_rules::Zone &z = g_zones[i];
		const float pt[3] = { eye.x, eye.y, eye.z };
		float sum = 0.0f, nearest[3];
		for( int a = 0; a < 3; a++ )
		{
			nearest[a] = pt[a] < z.mins[a] ? z.mins[a] : ( pt[a] > z.maxs[a] ? z.maxs[a] : pt[a] );
			const float d = pt[a] - nearest[a];
			sum += d * d;
		}
		const float d = sqrtf( sum );
		if( d > range )
			continue;
		Vector floorPt, centre;
		if( !ZonePoint( i, floorPt ) || !ZoneCentre( i, centre ))
			continue;
		// P15cx.1 (H144): a clear line to any of at most 7 sampled points: the nearest box point and the corners pulled 8 u inside, the rescue point and the middle
		Vector targets[7];
		int nt = 0;
		targets[nt++] = RescuePoint( floorPt );
		float in[3];
		for( int a = 0; a < 3; a++ )
		{
			const float lo = z.mins[a] + 8.0f, hi = z.maxs[a] - 8.0f;
			in[a] = lo > hi ? ( z.mins[a] + z.maxs[a] ) * 0.5f : ( nearest[a] < lo ? lo : ( nearest[a] > hi ? hi : nearest[a] ));
		}
		targets[nt++] = Vector( in[0], in[1], in[2] );
		targets[nt++] = centre;
		const float cx[4] = { z.mins[0] + 8.0f, z.maxs[0] - 8.0f, z.mins[0] + 8.0f, z.maxs[0] - 8.0f };
		const float cy[4] = { z.mins[1] + 8.0f, z.mins[1] + 8.0f, z.maxs[1] - 8.0f, z.maxs[1] - 8.0f };
		const float cz = z.maxs[2] - 8.0f > z.mins[2] ? z.maxs[2] - 8.0f : ( z.mins[2] + z.maxs[2] ) * 0.5f;
		for( int k = 0; k < 4; k++ )
			if( cx[k] <= z.maxs[0] && cy[k] <= z.maxs[1] && ( k == 0 || cx[k] != cx[0] || cy[k] != cy[0] ))
				targets[nt++] = Vector( cx[k], cy[k], cz );
		bool clear = false;
		for( int k = 0; k < nt && k < 7 && !clear; k++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, targets[k], ignore_monsters, ignore_glass, nullptr, &tr );
			clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		SeenZone sz;
		sz.zone = i;
		sz.straightU = d;
		sz.point = floorPt;
		int at = n++;
		while( at > 0 && out[at - 1].straightU > sz.straightU )	// kept sorted by distance
		{
			out[at] = out[at - 1];
			at--;
		}
		out[at] = sz;
	}
	return n;
}

bool ZoneSeenFrom( const Vector &eye, float range, int &zone, Vector &point, float &dist )
{
	SeenZone seen[kMaxZones];
	const int n = ZonesSeenFrom( eye, range, seen, kMaxZones );
	if( n <= 0 )
		return false;
	zone = seen[0].zone;
	point = seen[0].point;
	dist = seen[0].straightU;
	return true;
}

bool ZoneGoalNode( int zone, int fromNode, float now, int &node, bool &inside, const int *skip, int nSkip )
{
	static unsigned char goal[tf_nav::kMaxNodes];
	static int zoneOf[tf_nav::kMaxNodes];
	if( zone < 0 || zone >= g_zoneCount || fromNode < 0 || !tf_nav_world::Loaded())
		return false;
	const tf_nav::Graph &g = tf_nav_world::Graph();
	const Vector from = tf_nav_world::ToVector( g.At( fromNode ).floor );
	for( int pass = 0; pass < 2; pass++ )
	{
		const int stage = pass == 0 ? kStageInside : kStageApproach;
		if( MarkZoneGoals( goal, zoneOf, tf_nav::kMaxNodes, fromNode, stage, now ) <= 0 )
			continue;
		float bestD = 1e30f;
		int best = -1;
		for( int i = 0; i < g.Count() && i < tf_nav::kMaxNodes; i++ )
		{
			if( !goal[i] || zoneOf[i] != zone )
				continue;
			bool skipped = false;
			for( int k = 0; k < nSkip && skip; k++ )
				skipped = skipped || skip[k] == i;
			if( skipped )
				continue;
			const float d = ( tf_nav_world::ToVector( g.At( i ).floor ) - from ).Length();
			if( d < bestD )
			{
				bestD = d;
				best = i;
			}
		}
		if( best >= 0 )
		{
			node = best;
			inside = pass == 0;
			return true;
		}
	}
	return false;
}

int NearestZone( const Vector &from, Vector &point )
{
	int best = -1;
	float bestD = 1e30f;
	for( int i = 0; i < g_zoneCount; i++ )
	{
		const tf_hostage_rules::Zone &z = g_zones[i];
		const float pt[3] = { from.x, from.y, from.z };
		float sum = 0.0f;
		for( int a = 0; a < 3; a++ )
		{
			const float d = pt[a] < z.mins[a] ? z.mins[a] - pt[a] : ( pt[a] > z.maxs[a] ? pt[a] - z.maxs[a] : 0.0f );
			sum += d * d;
		}
		if( sum < bestD )
		{
			bestD = sum;
			best = i;
		}
	}
	if( best >= 0 )
		ZonePoint( best, point );
	return best;
}

int HostageEntities( CBaseEntity **out, int max )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, tf_hostage_rules::kClassname )) != nullptr && n < max )
		if( LiveHostage( e ))
			out[n++] = e;
	return n;
}

// P15cv.3 (C2): the target event is latched here, in the hostage's own think, so two events of one frame keep their order; the later one is logged
static void LatchTarget( tf_round_rules::HostageFirst kind, int count )
{
	const int target = kind == tf_round_rules::HostageFirst::Killed ? KillTargetOf() : TargetOf();
	if( target <= 0 || count < target )
		return;
	if( g_first == tf_round_rules::HostageFirst::None )
	{
		g_first = kind;
		ALERT( at_console, "TFHOSTAGE target-reached kind=%s count=%d target=%d\n", FirstName( kind ), count, target );
	}
	else if( g_first != kind && !g_lateLogged )
	{
		g_lateLogged = true;
		ALERT( at_console, "TFHOSTAGE target-late kind=%s first=%s\n", FirstName( kind ), FirstName( g_first ));
	}
}

void OnKilled( CBaseEntity *hostage, CBaseEntity *attacker )
{
	// P15cv.3 (C2, H123, H124): every hostage death counts toward the Rebels' target (a player, a grenade, a fall, the world); the frag goes by the killer's team; no punishment, no memory (P15cv.2)
	CBasePlayer *killer = attacker && attacker->IsPlayer() ? (CBasePlayer *)attacker : nullptr;
	const int team = killer ? (int)killer->m_tfTeam : -1;
	const CNpcHostage *h = dynamic_cast<CNpcHostage *>( hostage );
	const tf_hostage_control::Control controlAtDeath = h ? h->ControlAtDeath() : tf_hostage_control::Control::Held;
	if( controlAtDeath == tf_hostage_control::Control::EscapingAlone )
		g_runsUnsafe++;		// P15ct.8: killed on its way to a zone
	ALERT( at_console, "TFHOSTAGE death killer=%s team=%d control=%s\n", killer ? STRING( killer->pev->netname ) : "world", team, tf_hostage_control::ControlName( controlAtDeath ));
	const int frag = killer ? tf_hostage_rules::HostageFragFor( team ) : 0;
	if( killer && frag != 0 )
		killer->AddPoints( frag, TRUE );	// H123: a Rebel +1, a Special Force player -1 (the score message goes with it); the world 0; no kill medal
	const tf_round_rules::HostageCounts c = Counts();
	ALERT( at_console, "TFHOSTAGE killed ent=%d by=%d team=%s frag=%+d dead=%d/%d alive=%d rescued=%d t=%.1f\n", hostage ? hostage->entindex() : 0, killer ? killer->entindex() : 0, killer ? TeamName( team ) : "world", frag,
		c.dead, c.target, c.alive, c.rescued, gpGlobals->time );
	LatchTarget( tf_round_rules::HostageFirst::Killed, c.dead );
	SendCounts( nullptr );	// P15cm.5
	if( killer )
		SendKilled( killer->entindex());	// P15cm.5 (H28, H132): the kill-feed row, to Special Force and team-less spectators only
}

void OnRescued( CBaseEntity *hostage, CBasePlayer *leader )
{
	g_rescued++;
	tf_bot_team::OnHostageRescued( hostage ? hostage->entindex() : 0 );	// P15cm.6: the bots' experience of the hostage group it came from
	const tf_round_rules::HostageCounts c = Counts();
	ALERT( at_console, "TFHOSTAGE rescued ent=%d leader=%d alive=%d rescued=%d/%d dead=%d t=%.1f\n", hostage ? hostage->entindex() : 0, leader ? leader->entindex() : 0, c.alive, c.rescued, c.target, c.dead, gpGlobals->time );
	LatchTarget( tf_round_rules::HostageFirst::Rescued, c.rescued );
#ifdef TF_DEV_TESTS
	if( leader && FBitSet( leader->pev->flags, FL_FAKECLIENT ))
		g_botRescues++;
#endif
	if( leader && FBitSet( leader->pev->flags, FL_FAKECLIENT ))
		ALERT( at_console, "TFBOTH rescued slot=%d ent=%d alive=%d rescued=%d dead=%d\n", leader->entindex(), hostage ? hostage->entindex() : 0, c.alive, c.rescued, c.dead );	// P15cm.6: a bot led it in
#ifdef TF_DEV_TESTS
	if( leader && FBitSet( leader->pev->flags, FL_FAKECLIENT ))
		TF_DevShotOnRescue( (CBasePlayer *)leader );		// P15cm.7c evidence: tf_dev_shot_on_rescue
#endif
	SendCounts( nullptr );	// P15cm.5
}

bool InRescueZone( const Vector &p )
{
	const float pt[3] = { p.x, p.y, p.z };
	return tf_hostage_rules::InsideAny( g_zones, g_zoneCount, pt );
}

namespace
{
bool Keeps( void ) { return g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->KeepsHostages(); }
void Note( const Vector &p, tf_hostage_rules::FightEvent kind )
{
	if( !Keeps())
		return;
	const float pos[3] = { p.x, p.y, p.z };
	tf_hostage_rules::AddFight( g_fight, pos, gpGlobals->time, kind );
}
}

void NoteShot( const Vector &gunPos ) { Note( gunPos, tf_hostage_rules::FightEvent::Shot ); }
void NoteImpact( const Vector &hitPos ) { Note( hitPos, tf_hostage_rules::FightEvent::Impact ); }
void NoteExplosion( const Vector &pos ) { Note( pos, tf_hostage_rules::FightEvent::Explosion ); }

int FightNear( const Vector &at, Vector &markPos, float window, float radius )
{
	const float a[3] = { at.x, at.y, at.z };
	const int i = tf_hostage_rules::GunfightNear( g_fight, a, gpGlobals->time, radius < 0.0f ? tf_hostage_rules::kGunfightRadius : radius, window < 0.0f ? tf_hostage_rules::kGunfightWindow : window );
	if( i >= 0 )
		markPos = Vector( g_fight.marks[i].pos[0], g_fight.marks[i].pos[1], g_fight.marks[i].pos[2] );
	return i;
}

float ZoneDistance( const Vector &p )
{
	float best = 1e9f;
	for( int i = 0; i < g_zoneCount; i++ )
	{
		const tf_hostage_rules::Zone &z = g_zones[i];
		const float pt[3] = { p.x, p.y, p.z };
		float sum = 0.0f;
		for( int a = 0; a < 3; a++ )
		{
			const float d = pt[a] < z.mins[a] ? z.mins[a] - pt[a] : ( pt[a] > z.maxs[a] ? pt[a] - z.maxs[a] : 0.0f );
			sum += d * d;
		}
		const float dist = sqrtf( sum );
		if( dist < best )
			best = dist;
	}
	return best;
}

bool CallFromCrosshair( CBasePlayer *pl )
{
	if( !pl || !pl->IsAlive())
		return false;
	CNpcHostage *h = CNpcHostage::UnderCrosshair( pl );
	if( !h )
		return false;
	h->Call( pl, true );
	return true;
}

tf_hostage_control::Control ControlOf( CBaseEntity *hostage )
{
	CNpcHostage *h = hostage ? dynamic_cast<CNpcHostage *>( hostage ) : nullptr;
	return h ? h->ControlNow() : tf_hostage_control::Control::Dead;
}

tf_hostage_control::Control ControlOfIndex( int entIndex )
{
	if( entIndex <= 0 || entIndex > gpGlobals->maxEntities )
		return tf_hostage_control::Control::Dead;
	edict_t *e = INDEXENT( entIndex );
	if( FNullEnt( e ) || e->free )
		return tf_hostage_control::Control::Dead;
	return ControlOf( CBaseEntity::Instance( e ));
}

int ControlLeaderOf( int entIndex )
{
	if( entIndex <= 0 || entIndex > gpGlobals->maxEntities )
		return 0;
	edict_t *e = INDEXENT( entIndex );
	if( FNullEnt( e ) || e->free )
		return 0;
	CNpcHostage *h = dynamic_cast<CNpcHostage *>( CBaseEntity::Instance( e ));
	return h ? h->ControlRecord().leader : 0;
}

int RadarList( RadarHostage *out, int cap )
{
	CBaseEntity *ents[kMaxRecords];
	const int n = HostageEntitiesFrame( ents, kMaxRecords );
	int k = 0;
	for( int i = 0; i < n && k < cap; i++ )
	{
		RadarHostage r;
		r.ent = ents[i]->entindex();
		r.origin = ents[i]->pev->origin;
		out[k++] = r;
	}
	return k;
}

bool HoldSpot( CBaseEntity *hostage, Vector &out )
{
	CNpcHostage *h = hostage ? dynamic_cast<CNpcHostage *>( hostage ) : nullptr;
	if( !h )
		return false;
	out = h->HoldSpot();
	return true;
}

void OnRoundBegun( void )
{
	// P15cv.2 (C2, H126): no penalty, no refusal rolls
}

#ifdef TF_DEV_TESTS
void SetForcedRoll( float roll ) { g_forcedRoll = roll; }
bool DevLastSent( int &alive, int &rescued, int &dead, int &killer )
{
	alive = g_sentAlive;
	rescued = g_sentRescued;
	dead = g_sentDead;
	killer = g_sentKiller;
	return g_sentAlive >= 0;
}
int DevSentCount( void ) { return g_sentTotal; }
int DevSentToRebel( void ) { return g_sentToRebel; }
float ForcedRoll( void ) { return g_forcedRoll; }
int FightMarkCount( void ) { return g_fight.count; }
#endif

int ZoneCount( void ) { return g_zoneCount; }

bool ZoneCentre( int i, Vector &out )
{
	if( i < 0 || i >= g_zoneCount )
		return false;
	const tf_hostage_rules::Zone &z = g_zones[i];
	out = Vector( ( z.mins[0] + z.maxs[0] ) * 0.5f, ( z.mins[1] + z.maxs[1] ) * 0.5f, ( z.mins[2] + z.maxs[2] ) * 0.5f );
	return true;
}
}
