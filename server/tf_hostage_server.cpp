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
tf_round_rules::HostageKiller g_lastKiller = tf_round_rules::HostageKiller::None;
int g_lastKillerIndex = 0;
bool g_lastKilledLed = false;	// P15cq.4 (H60): the last hostage killed was led by a Special Force member at its death
int g_round = 0;
tf_hostage_rules::FightLog g_fight;	// P15cm.3
tf_hostage_memory::MapMemory g_memory;	// P15cm.4: for the whole map
tf_hostage_memory::PlayerKey g_lastKey;	// the key of the last player who killed a hostage this round (latched at the kill, so a killer who left is still known)
bool g_haveLastKey = false;
int g_penaltyLines = 0;
int g_handovers = 0;		// P15ct.7: the hand-overs of this round
float g_liveAt = -1.0f;		// P15ct.8 (H109): the time the round went Live (-1 = not yet)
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
float g_forcedMemRoll = -1.0f;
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

const char *TeamName( tf_round_rules::HostageKiller k )
{
	switch( k )
	{
	case tf_round_rules::HostageKiller::Rebel: return "rebel";
	case tf_round_rules::HostageKiller::SpecialForce: return "sf";
	default: return "none";
	}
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
	ALERT( at_console, "TFHOSTAGE memory clear killers=%d followingDeaths=%d penalised=%d\n", g_memory.nSfKillers, g_memory.followingDeaths, g_memory.nPenalised );
	tf_hostage_memory::Clear( g_memory );
	g_haveLastKey = false;
	g_recordCount = 0;
	g_listAt = -1.0f;
	g_zoneCount = g_funcZones = g_infoZones = g_fallbackZones = 0;
	g_rescued = 0;
	g_lastKiller = tf_round_rules::HostageKiller::None;
	g_lastKillerIndex = 0;
	g_lastKilledLed = false;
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
	g_lastKiller = tf_round_rules::HostageKiller::None;
	g_lastKillerIndex = 0;
	g_lastKilledLed = false;
	g_haveLastKey = false;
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
	ALERT( at_console, "TFHOSTAGE round=%d hostages=%d removed=%d created=%d handovers-last-round=%d zone-runs-last-round=%d alone=%d unsafe=%d hid=%d\n", g_round, g_recordCount, removed, created, g_handovers,
		g_runsStarted, g_runsRescued, g_runsUnsafe, g_runsHid );
	g_handovers = 0;
#ifdef TF_DEV_TESTS
	ALERT( at_console, "TFHOSTAGE zone-run-cost round=%d frame-max=%.0fus call-max=%.0fus avg-call=%.1fus calls=%d\n", g_round, g_costFrameMax, g_costCallMax, g_costCalls ? g_costTotal / g_costCalls : 0.0f, g_costCalls );
	g_costFrameMax = g_costCallMax = g_costTotal = 0.0f;
	g_costCalls = 0;
#endif
	g_runsStarted = g_runsRescued = g_runsUnsafe = g_runsHid = 0;
	g_liveAt = -1.0f;
	if( g_round <= 1 || g_relaxNoHostage == false )
		ReviewStranding();		// P15cm.7d (H51)
	SendCounts( nullptr );	// P15cm.5: the new round's counts (alive = the records, 0 rescued, 0 dead)
	return removed;
}

tf_round_rules::HostageCounts Counts( void )
{
	tf_round_rules::HostageCounts c = { g_recordCount, 0, g_rescued, 0, g_lastKiller, g_lastKilledLed };
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, tf_hostage_rules::kClassname )) != nullptr )
		if( LiveHostage( e ))
			c.alive++;
	c.dead = c.total - c.alive - c.rescued;	// a hostage lost any other way (removed, out of the world) counts as dead
	if( c.dead < 0 )
		c.dead = 0;
	return c;
}

// P15cm.5: the TFHostage message (see tf_hostage_rules::EncodeCounts); the characteristic is never sent (H14)
void SendCounts( CBasePlayer *to )
{
	if( !gmsgTFHostage )
		return;
	const tf_round_rules::HostageCounts c = Counts();
	const tf_hostage_rules::HudCounts hc = { c.alive, c.rescued, c.dead };
	unsigned char buf[4];
	const int n = tf_hostage_rules::EncodeCounts( hc, buf );
	MESSAGE_BEGIN( to ? MSG_ONE : MSG_ALL, gmsgTFHostage, NULL, to ? to->edict() : NULL );
		for( int i = 0; i < n; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
#ifdef TF_DEV_TESTS
	if( !to )
	{
		g_sentAlive = c.alive;
		g_sentRescued = c.rescued;
		g_sentDead = c.dead;
	}
#endif
	ALERT( at_aiconsole, "TFHOSTAGE sent counts alive=%d rescued=%d dead=%d to=%d\n", c.alive, c.rescued, c.dead, to ? to->entindex() : 0 );
}

void SendKilled( int killerIndex )
{
	if( !gmsgTFHostage )
		return;
	unsigned char buf[4];
	const int n = tf_hostage_rules::EncodeKilled( killerIndex, buf );
	MESSAGE_BEGIN( MSG_ALL, gmsgTFHostage );
		for( int i = 0; i < n; i++ )
			WRITE_BYTE( buf[i] );
	MESSAGE_END();
#ifdef TF_DEV_TESTS
	g_sentKiller = killerIndex;
#endif
	ALERT( at_aiconsole, "TFHOSTAGE sent killed killer=%d\n", killerIndex );
}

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

bool ZoneSeenFrom( const Vector &eye, float range, int &zone, Vector &point, float &dist )
{
	float bestD = 1e30f;
	int best = -1;
	Vector bestPoint;
	for( int i = 0; i < g_zoneCount; i++ )
	{
		const tf_hostage_rules::Zone &z = g_zones[i];
		const float pt[3] = { eye.x, eye.y, eye.z };
		float sum = 0.0f;
		for( int a = 0; a < 3; a++ )
		{
			const float d = pt[a] < z.mins[a] ? z.mins[a] - pt[a] : ( pt[a] > z.maxs[a] ? pt[a] - z.maxs[a] : 0.0f );
			sum += d * d;
		}
		const float d = sqrtf( sum );
		if( d > range || d >= bestD )
			continue;
		Vector floorPt, centre;
		if( !ZonePoint( i, floorPt ) || !ZoneCentre( i, centre ))
			continue;
		bool clear = false;
		const Vector targets[2] = { RescuePoint( floorPt ), centre };	// at most two traces per zone
		for( int k = 0; k < 2 && !clear; k++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, targets[k], ignore_monsters, ignore_glass, nullptr, &tr );
			clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		bestD = d;
		best = i;
		bestPoint = floorPt;
	}
	if( best < 0 )
		return false;
	zone = best;
	point = bestPoint;
	dist = bestD;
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

void OnKilled( CBaseEntity *hostage, CBaseEntity *attacker )
{
	int team = 0, idx = 0;
	if( attacker && attacker->IsPlayer())
	{
		team = (int)( (CBasePlayer *)attacker )->m_tfTeam;
		idx = attacker->entindex();
	}
	g_lastKiller = tf_hostage_rules::KillerOf( team );	// the world, a left player or a non-player attacker: none
	g_lastKillerIndex = g_lastKiller == tf_round_rules::HostageKiller::None ? 0 : idx;
	// P15cm.4: the memory. A player attacker (the grenade's thrower and the C4's planter arrive as the attacker): his key; the world: none
	CBasePlayer *killer = attacker && attacker->IsPlayer() ? (CBasePlayer *)attacker : nullptr;
	const CNpcHostage *h = dynamic_cast<CNpcHostage *>( hostage );
	const bool wasFollowing = h && h->WasFollowing();
	const bool killerSf = killer && killer->m_tfTeam == tf_teams::Team::SpecialForce;
	tf_hostage_memory::PlayerKey key = {};
	if( killer )
		key = KeyOf( killer );
	g_haveLastKey = killer && g_lastKiller != tf_round_rules::HostageKiller::None;
	if( g_haveLastKey )
		g_lastKey = key;
	tf_hostage_memory::NoteHostageDeath( g_memory, killer ? &key : nullptr, killerSf, wasFollowing );
	// P15cq.4: the facts taken at the kill (CNpcHostage::Killed, before any state change) decide who is punished next round and how the last hostage's death decides the round
	tf_hostage_memory::DeathFacts facts = { team, killer != nullptr, killer ? killer->entindex() : 0, h ? h->ControlAtDeath() : tf_hostage_control::Control::Held, h ? h->LeaderAtDeath() : 0 };
	g_lastKilledLed = facts.control == tf_hostage_control::Control::LedBySf;
	if( facts.control == tf_hostage_control::Control::EscapingAlone )
		g_runsUnsafe++;		// P15ct.8: killed on its way to a zone
	int who[2];
	tf_hostage_memory::Reason why[2];
	const int nPun = tf_hostage_memory::PunishmentsFor( facts, who, why );
	for( int i = 0; i < nPun; i++ )
	{
		CBasePlayer *pp = (CBasePlayer *)UTIL_PlayerByIndex( who[i] );
		if( !pp || !pp->IsPlayer())
			continue;
		const tf_hostage_memory::PlayerKey pk = KeyOf( pp );
		tf_hostage_memory::Punish( g_memory, pk, why[i] );
		ALERT( at_console, "TFHOSTAGE penalty player=%d name=%s team=%d reason=%s control=%s listed=%d\n", who[i], pk.name, (int)pp->m_tfTeam, tf_hostage_memory::ReasonName( why[i] ),
			tf_hostage_control::ControlName( facts.control ), g_memory.nPenalised );
	}
	if( !nPun )
		ALERT( at_console, "TFHOSTAGE penalty none control=%s killer-team=%d\n", tf_hostage_control::ControlName( facts.control ), team );
	if( killer )
		killer->AddPoints( -1, TRUE );	// H28: a hostage kill costs 1 frag (the score message goes with it)
	ALERT( at_console, "TFHOSTAGE memory killer=%s sf=%d following=%d followingDeaths=%d killers=%d frag=%d\n", killer ? key.name : "world", killerSf ? 1 : 0, wasFollowing ? 1 : 0, g_memory.followingDeaths,
		g_memory.nSfKillers, killer ? -1 : 0 );
	const tf_round_rules::HostageCounts c = Counts();
	ALERT( at_console, "TFHOSTAGE killed ent=%d attacker=%d team=%s alive=%d rescued=%d dead=%d\n", hostage ? hostage->entindex() : 0, g_lastKillerIndex, TeamName( g_lastKiller ), c.alive, c.rescued, c.dead );
	SendCounts( nullptr );	// P15cm.5
	if( killer )
		SendKilled( killer->entindex());	// P15cm.5 (H28): the kill-feed row, to everybody
}

void OnRescued( CBaseEntity *hostage, CBasePlayer *leader )
{
	g_rescued++;
	tf_bot_team::OnHostageRescued( hostage ? hostage->entindex() : 0 );	// P15cm.6: the bots' experience of the hostage group it came from
	const tf_round_rules::HostageCounts c = Counts();
	ALERT( at_console, "TFHOSTAGE rescued ent=%d leader=%d alive=%d rescued=%d dead=%d\n", hostage ? hostage->entindex() : 0, leader ? leader->entindex() : 0, c.alive, c.rescued, c.dead );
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

tf_hostage_memory::PlayerKey KeyOf( CBasePlayer *pl )
{
	return tf_hostage_memory::MakeKey( pl ? STRING( pl->pev->netname ) : "", pl ? GETPLAYERAUTHID( pl->edict()) : "" );
}

const tf_hostage_memory::MapMemory &Memory( void ) { return g_memory; }
int FollowingDeaths( void ) { return g_memory.followingDeaths; }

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
		r.radarTeam = (int)tf_hostage_control::RadarTeamFor( ControlOf( ents[i] ));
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

namespace
{
float MemoryRoll( void )
{
#ifdef TF_DEV_TESTS
	if( g_forcedMemRoll >= 0.0f )
		return g_forcedMemRoll;
#endif
	return RANDOM_FLOAT( 0.0f, 0.99999f );
}
}

namespace
{
constexpr float kTellDelay = 1.0f;
struct Told { float at = 0.0f; hudtextparms_t parms; char text[160] = {}; } g_told[33];
}

// P15cq.11: the delayed centre text of a punished human (every frame of a Live round)
void TellTick( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		if( g_told[i].at <= 0.0f || gpGlobals->time < g_told[i].at )
			continue;
		g_told[i].at = 0.0f;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive())
			UTIL_HudMessage( p, g_told[i].parms, g_told[i].text );
	}
}

void ApplyPenalty( void )
{
	if( g_memory.nPenalised <= 0 )
		return;
	tf_hostage_memory::PlayerKey keys[tf_hostage_memory::kMaxPenalised];
	tf_hostage_memory::Reason why[tf_hostage_memory::kMaxPenalised];
	const int n = tf_hostage_memory::TakePenalised( g_memory, keys, why, tf_hostage_memory::kMaxPenalised );	// next round only
	for( int k = 0; k < n; k++ )
	{
		bool found = false;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !p || !p->IsPlayer() || p->m_tfTeam == tf_teams::Team::Unassigned || !tf_hostage_memory::SameKey( keys[k], KeyOf( p )))
				continue;
			found = true;
			char kept[256] = "";
			const bool bot = ( p->pev->flags & FL_FAKECLIENT ) != 0;
			const int removed = p->IsAlive() ? tf_loadout_server::ApplyHostagePenalty( p, kept, sizeof( kept )) : 0;
			g_penaltyLines++;
			ALERT( at_console, "TFLOADOUT hostage-penalty player=%d name=%s bot=%d team=%d reason=%s removed=%d kept=%s\n", i, STRING( p->pev->netname ), bot ? 1 : 0, (int)p->m_tfTeam,
				tf_hostage_memory::ReasonName( why[k] ), removed, p->IsAlive() ? kept : "dead" );
			if( !bot && p->IsAlive())
			{
				// D4.5: told at his spawn, to him only: a centre text (5 s) and a chat note
				const char *text = why[k] == tf_hostage_memory::Reason::LostWhileLeading ? "Punished: a hostage you led was killed. Secondary weapon only this round."
					: "Punished: you killed a hostage. Secondary weapon only this round.";
				hudtextparms_t tp = {};
				tp.x = -1.0f; tp.y = 0.30f; tp.effect = 0;
				tp.r1 = tp.r2 = 255; tp.g1 = tp.g2 = 120; tp.b1 = tp.b2 = 60; tp.a1 = tp.a2 = 255;
				tp.fadeinTime = 0.2f; tp.fadeoutTime = 0.5f; tp.holdTime = 5.0f; tp.fxTime = 0.0f; tp.channel = 1;
				// P15cq.11: the centre text sent in the very frame of the respawn never reached the screen (found by the acceptance screenshots: only the chat note showed): it goes out 1 s later (TellTick)
				g_told[i].at = gpGlobals->time + kTellDelay;
				g_told[i].parms = tp;
				snprintf( g_told[i].text, sizeof( g_told[i].text ), "%s", text );
				tf_chat_server::Note( tf_chat::Audience::One( i ), text );
				ALERT( at_console, "TFHOSTAGE penalty-told player=%d reason=%s\n", i, tf_hostage_memory::ReasonName( why[k] ));
			}
		}
		if( !found )
			ALERT( at_console, "TFLOADOUT hostage-penalty player=%s not in the game: nothing to do\n", keys[k].name );
	}
}

void RoundStartRolls( void )
{
	CBaseEntity *ents[kMaxRecords];
	const int n = HostageEntities( ents, kMaxRecords );
	int refusals = 0;
	for( int i = 0; i < n; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h )
			continue;
		h->ClearRefused();
		for( int k = 0; k < g_memory.nSfKillers; k++ )
		{
			const float roll = MemoryRoll();
			if( !tf_hostage_memory::RollRefuses( roll ))
				continue;
			h->AddRefused( g_memory.sfKillers[k] );
			refusals++;
			ALERT( at_console, "TFHOSTAGE refuse ent=%d killer=%s roll=%.2f trait=%s\n", ents[i]->entindex(), g_memory.sfKillers[k].name, roll, tf_hostage_rules::TraitName( h->TraitOf()));
		}
	}
	ALERT( at_console, "TFHOSTAGE round-rolls round=%d hostages=%d killers=%d refusals=%d followingDeaths=%d obey(neutral)=%.0f obey(brave)=%.0f\n", g_round, n, g_memory.nSfKillers, refusals, g_memory.followingDeaths,
		tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Neutral, g_memory.followingDeaths ), tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Brave, g_memory.followingDeaths ));
}

void OnRoundBegun( void )
{
	ApplyPenalty();
	RoundStartRolls();
}

#ifdef TF_DEV_TESTS
void SetForcedMemoryRoll( float roll ) { g_forcedMemRoll = roll; }
int PenaltyLines( void ) { return g_penaltyLines; }
void DevPunish( CBasePlayer *pl, tf_hostage_memory::Reason r )
{
	if( pl )
		tf_hostage_memory::Punish( g_memory, KeyOf( pl ), r );
}
void PrintMemory( void )
{
	ALERT( at_console, "TFHOSTAGE memory killers=%d followingDeaths=%d penalised=%d\n", g_memory.nSfKillers, g_memory.followingDeaths, g_memory.nPenalised );
	for( int i = 0; i < g_memory.nPenalised; i++ )
		ALERT( at_console, "TFHOSTAGE memory penalised[%d]=%s reason=%s\n", i, g_memory.penalised[i].name, tf_hostage_memory::ReasonName( g_memory.why[i] ));
	for( int i = 0; i < g_memory.nSfKillers; i++ )
		ALERT( at_console, "TFHOSTAGE memory killer[%d]=%s id=%s\n", i, g_memory.sfKillers[i].name, g_memory.sfKillers[i].id[0] ? g_memory.sfKillers[i].id : "(none)" );
}
void ClearMemory( void ) { tf_hostage_memory::Clear( g_memory ); g_haveLastKey = false; }
void SetForcedRoll( float roll ) { g_forcedRoll = roll; }
bool DevLastSent( int &alive, int &rescued, int &dead, int &killer )
{
	alive = g_sentAlive;
	rescued = g_sentRescued;
	dead = g_sentDead;
	killer = g_sentKiller;
	return g_sentAlive >= 0;
}
float ForcedRoll( void ) { return g_forcedRoll; }
int FightMarkCount( void ) { return g_fight.count; }
#endif

int LastKillerIndex( void ) { return g_lastKillerIndex; }
const char *LastKillerName( void ) { return g_haveLastKey && g_lastKey.name[0] ? g_lastKey.name : "someone"; }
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
