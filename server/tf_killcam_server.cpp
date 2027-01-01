/*
tf_killcam_server.cpp - Tactical Force P15ca.14: the killcam (server side), see tf_killcam_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "monsters.h"
#include "user_messages.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_killcam_server.h"
#include "tf_killcam_gate.h"
#include "tf_occlusion.h"
#include "tf_killcam.h"
#include "tf_attach_server.h"
#include "tf_teams.h"
#include "tf_spectate.h"
#include "weapons/awp.h"
#include "tf_player_grenade.h"
#include "weapons/m61.h"
#include "tf_ghost_server.h"
#include "tf_ghost_rules.h"
#include "weapons/flashbang.h"
#include "tf_hostage_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "npc/npc_hostage.h"
#include "tf_hostage_hp.h"
#include "tf_name_tags.h"
#ifdef TF_DEV_TESTS
namespace tf_respawn_protect { extern bool g_devNoBlock; }
#endif
#include <string.h>
#include <stdio.h>
#include <vector>
#include <string>
#include <algorithm>

namespace tf_killcam_server
{
using namespace tf_killcam;

namespace
{
cvar_t tf_killcam_cvar = { "tf_killcam", "1", FCVAR_SERVER };

constexpr int kRing = (int)( kHistorySeconds * kRecordHz ) + 2;
constexpr int kMaxSlots = 33;

struct Ring
{
	Sample s[kRing];
	int head = 0, count = 0;	// head = next write
	float spawnTime = 0.0f;
	Shot shots[kMaxShotsPerSlot];
	int shotHead = 0, shotCount = 0;
	float animStart = 0.0f;
	int anim = 0;
	int viewKey = -1, viewIndex = 0, weaponKey = -1, weaponIndex = 0;
	void Clear( float now ) { head = count = shotHead = shotCount = 0; spawnTime = now; }
	const Sample &At( int i ) const { return s[( head - count + i + kRing * 2 ) % kRing]; }	// 0 = oldest
};
Ring g_ring[kMaxSlots];
float g_nextRecord = 0.0f;

// P15ca.18.4: the map's brush entities (doors, lifts, trains, rotating things, pushables, breakables), recorded where they change; the replay poses them from the recording
struct BrushRec
{
	int key = 0, index = 0, serial = 0, modelIndex = 0;
	BrushClass cls = BrushClass::None;
	bool alive = false, existedBefore = false;
	std::vector<BrushSample> s;
	std::vector<BrushSound> snd;
};
std::vector<BrushRec> g_brush;
std::vector<int> g_brushOf;		// edict index -> position in g_brush (-1 none)
int g_nextBrushKey = 1;
float g_brushStart = 0.0f, g_nextBrushPrune = 0.0f;
// P15cc.1: every thrown player grenade: its path (a BrushSample each frame), its bounces and its blast; the build picks the ones the replay shows
struct GrenadeRec
{
	int key = 0, index = 0, serial = 0, weaponId = 0, modelIndex = 0, sequence = 0;
	bool alive = false;
	std::vector<BrushSample> s;
	std::vector<GrenadeEvent> ev;
};
std::vector<GrenadeRec> g_gren;
int g_nextGrenKey = 1;
// P15cq.8: every hostage (hostage_entity): its pose at 15 Hz; the build sends the samples the killer saw
struct NpcRec
{
	int key = 0, index = 0, serial = 0, modelIndex = 0;
	bool alive = false;
	std::vector<NpcSample> s;
};
std::vector<NpcRec> g_npc;
int g_nextNpcKey = 1;
float g_nextNpcRecord = 0.0f;
// P15ca.18.4: the live game stays held back from a watcher after his replay ended on the server until his client says it ended too (kGraceMax at most)
struct Grace { bool on = false; float until = 0.0f; };
Grace g_grace[33];
int g_tracesThisFrame = 0;

struct Found { int slot; std::vector<Sample> samples; std::vector<Shot> shots; };

// one killcam: a personal one (index = victim) or the final one (index 0)
struct Build
{
	bool used = false, final = false, match = false, built = false;
	int killer = 0, victim = 0, weaponId = 0, killerTeam = 0;
	float killTime = 0.0f, from = 0.0f, to = 0.0f;
	std::vector<std::vector<unsigned char>> chunks;		// the stream as a Special Force (or no-team) watcher gets it (P15cf.7: a still ghost is cut out)
	std::vector<std::vector<unsigned char>> chunksTeam;	// P15cf.7: the same stream as a Rebel watcher gets it (every ghost at 40 %)
	std::vector<std::vector<unsigned char>> chunksAll;	// P15cu.2: the stream of a watcher with no team (ghosts as Special Force sees them, every led hostage with its bar)
	size_t npcBegin = 0, npcEnd = 0;	// P15cu.2: chunks[npcBegin .. npcEnd) are the hostage chunks (the Special Force view)
	int hpHostages[3] = { 0, 0, 0 }, hpSamples[3] = { 0, 0, 0 }, hpWithBar[3] = { 0, 0, 0 };	// P15cu.2: per NpcView: hostages sent, their samples, samples carrying a bar
	size_t tracksEnd = 1;				// chunks[1 .. tracksEnd) are the track and shot chunks
	std::vector<std::vector<unsigned char>> late;	// P15ca.18.4: brush entities that changed after the build (their window state), sent to the viewers as they come
	std::vector<int> brushSent;			// the keys of the brush records in chunks or late
	int brushSamples = 0, brushSounds = 0;
	std::vector<Sample> killerTrack;
	// P15cc.1: the grenades of the replay
	int killingGrenade = 0, gi = 0, gstep = 1;
	bool gStarted = false;
	std::vector<int> gkeys, grenSent, grenHidden;
	std::vector<float> gvis;
	struct GFound { int key, weaponId, modelIndex, sequence; bool killing; std::vector<BrushSample> samples; std::vector<GrenadeEvent> events; };
	std::vector<GFound> gfound;
	// P15cq.8: the hostages of the replay
	int ni = 0, nstep = 1;
	bool nStarted = false;
	std::vector<int> nkeys, npcSent, npcHidden;
	std::vector<float> nvis;
	struct NFound { int key, modelIndex; std::vector<NpcSample> samples; };
	std::vector<NFound> nfound;
	// building
	std::vector<Found> found;
	std::vector<int> sentSlots, hiddenSlots;
	int slot = 1;
	int step = 0;
	std::vector<float> vis;
	int traces = 0, startFrame = 0, bytes = 0, samples = 0, shotCount = 0;
	float length( void ) const { return to - from; }
};
Build g_build[kMaxSlots + 1];	// [0] the final killcam, [1..32] by victim
int g_frame = 0;

struct Viewer
{
	int build = -1;		// index into g_build
	int next = 0;		// next chunk to send
	int nextLate = 0;	// next late brush chunk to send
	tf_killcam::NpcView view = tf_killcam::NpcView::SpecialForce;	// P15cf.7 / P15cu.2: the stream's watcher view: Rebels = Build::chunksTeam, Everyone = Build::chunksAll, else Build::chunks
	bool began = false, ready = false, playing = false, skipped = false;
	float playStart = 0.0f, endAt = 0.0f, readyBy = 0.0f;
};
Viewer g_view[kMaxSlots];

// the last player kill of the level (the round end asks for it)
struct LastKill { int grenadeKey = 0; bool valid = false; float time = 0; int killer = 0, victim = 0; bool killerIsPlayer = false, killerIsVictim = false, killerIsNpc = false, bomb = false; float history = 0; int weaponId = 0; };
LastKill g_last;
float g_finalHold = 0.0f, g_finalEnd = 0.0f;
bool g_finalActive = false;

#ifdef TF_DEV_TESTS
struct Counters { int start = 0, build = 0, play = 0, stopEnd = 0, stopSkip = 0, finalStart = 0, finalPlay = 0, finalNone = 0, skipNone = 0; };
Counters g_cnt;
struct Burst { bool active = false; int killer = 0, victim = 0; float until = 0, nextShot = 0; } g_burst;
// P15ca.18.3: a bot fires real shots at the spot where the human was killed, while his killcam plays (evidence: none of it may reach him)
// P15ca.18.4: the staged scene: the killer bot and the human are held at their places and the bot looks at the target (the bots' own AI would turn him away)
// P15ce.3: the `finalspec` stage: the killer bot K holds a clear shot at the watched bot V (the scene hold) and kills him, after every other living player, at killAt
struct FinalSpec { bool pending = false; int killer = 0, victim = 0, human = 0; float killAt = 0; } g_fspec;
struct Scene { bool valid = false; int bot = 0, human = 0, hidden = 0; Vector botPos, humanPos, hiddenPos; float yaw = 0, until = 0; } g_scene;
// P15cc.2: the `hold` stage: what the victim was sent of the killer bot (and of a bot behind a wall) from the kill to the replay start
struct HoldTest { bool active = false; int victim = 0, bot = 0, hidden = 0; int botSent = 0, botCulled = 0, hiddenSent = 0, hiddenShadow = 0, frames = 0; float hiddenFirst = -1.0f, hiddenLast = -1.0f, killAt = 0.0f; int hiddenSentAlive = 0; bool earlyHide = false, lateOpen = false, played = false, expectHidden = false, shots = false; float nextShot = 0.0f; int shotCount = 0; } g_hold;
// P15cc.5: the `sound` stage: the human, the killer bot (400 u away) and a far bot (about 1000 u from the killer) each fire scripted shots (OnShot, as a real shot calls it) before the bot kills the human
struct SoundTest { bool active = false; int human = 0, bot = 0, farIdx = 0; float until = 0, nextShot = 0, humanBot = 0, farBot = 0, killAt = 0; int shots[3] = { 0, 0, 0 }; } g_sound;
// P15cc.4: the `scoped` stages: the killer bot holds the AWP and zooms to 40 on a schedule (plain: from 1 s; toggle: in 1 to 2 s, out 2 to 3 s, in from 3 s), then kills the human;
// the recording tally (seen: 1 = zoomed samples, 2 = then unzoomed, 3 = then zoomed again) is what `check` asserts
struct ScopedTest { bool active = false, requested = false, toggle = false, killed = false, wholeTeam = false; int bot = 0, human = 0, zoomSamples = 0, seen = 0; float start = 0.0f; } g_scoped;
// P15cc.1: the `grenade` stage: the enemy bot, 300 u from the host, throws a grenade that lands at his feet (and, with `extra`, two more: one in the killer's view, one behind him);
// `away`: the killer turns his back for part of the flight; `long`: the fuse is 5.5 s, so the grenade was thrown before the replay window; `final`: the round-winning kill.
// The last build's grenade tally is what `check` asserts.
struct GrenTest { bool active = false, requested = false, flash = false, away = false, extra = false, wholeTeam = false, lng = false, thrown = false, armed = false, flipped = false, back = false; int bot = 0, human = 0; float throwAt = 0, fuse = 0; } g_gt;
struct NpcTest { bool requested = false, die = false, hide = false, follow = false, led = false, ledRebel = false, hurt = false, stop = false; int hiddenIdx = 0, dieIdx = 0, otherIdx = 0, leaderTeam = 0, bot = 0; } g_npcTest;	// P15cq.8: the `hostages` stage
struct NpcTally { bool valid = false, final = false; int sent = 0, hidden = 0, samples = 0, visible = 0, hpBars[3] = { 0, 0, 0 }; } g_ntally;	// P15cq.8: the last build's hostage tally (the `killcam` stage of tf_test_hostage reads it)
struct GrenTally { bool valid = false; int build = 0, weaponId = 0, killing = 0, killingSent = 0, sent = 0, hidden = 0, explodes = 0, bounces = 0, firstSampleAtFrom = 0; } g_gtally;
void Kill( CBasePlayer *killer, CBasePlayer *victim );
struct Delayed { float at; std::string cmd; };
std::vector<Delayed> g_delayed;
void RunDelayed( const std::string &cmd );
struct LiveFire { bool active = false, always = false; int bot = 0, human = 0; Vector at; float yaw = 0, until = 0, nextShot = 0; int shots = 0, shotsWatched = 0; } g_live;
#define TFKC_COUNT( f ) ( g_cnt.f++ )
#else
#define TFKC_COUNT( f ) ((void)0)
#endif

bool Mp( void ) { return g_pGameRules && g_pGameRules->IsMultiplayer(); }
bool IsHuman( const CBasePlayer *p ) { return p && ( p->pev->flags & FL_CLIENT ) && !( p->pev->flags & FL_FAKECLIENT ); }
CBasePlayer *PlayerAt( int i )
{
	if( i < 1 || i >= kMaxSlots || i > gpGlobals->maxClients ) return nullptr;
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}
bool Connected( CBasePlayer *p ) { return p && ( p->pev->flags & ( FL_CLIENT | FL_FAKECLIENT )) != 0; }
int Idx( const CBasePlayer *p ) { return p ? ENTINDEX( const_cast<CBasePlayer *>( p )->edict()) : 0; }
bool Enabled( void ) { return tf_killcam_cvar.value != 0.0f; }

void SendBytes( CBasePlayer *to, const unsigned char *b, int n )
{
	MESSAGE_BEGIN( MSG_ONE, gmsgTFKillcam, NULL, to->edict());
		for( int i = 0; i < n; i++ )
			WRITE_BYTE( b[i] );
	MESSAGE_END();
}

void SendPlay( CBasePlayer *to, float remaining, bool final )
{
	const int ms = (int)( remaining * 1000.0f );
	unsigned char b[4] = { (unsigned char)MsgType::Play, (unsigned char)( ms & 255 ), (unsigned char)(( ms >> 8 ) & 255 ), (unsigned char)( final ? 1 : 0 ) };
	SendBytes( to, b, 4 );
}

void SendStop( CBasePlayer *to, int why )
{
	unsigned char b[2] = { (unsigned char)MsgType::Stop, (unsigned char)why };
	SendBytes( to, b, 2 );
}

int WhyCode( const char *why )
{
	if( !strcmp( why, "end" )) return 0;
	if( !strcmp( why, "skip" )) return 1;
	if( !strcmp( why, "respawn" )) return 2;
	if( !strcmp( why, "round" )) return 3;
	if( !strcmp( why, "off" )) return 4;
	return 5;
}

int ModelIndexCached( int &key, int &value, string_t s )
{
	if( key != (int)s )
	{
		key = (int)s;
		value = s ? MODEL_INDEX( STRING( s )) : 0;
	}
	return value;
}

void Record( CBasePlayer *p, int i, float now )
{
	Ring &r = g_ring[i];
	Sample &s = r.s[r.head];
	memset( &s, 0, sizeof( s ));
	s.time = now;
	s.origin[0] = p->pev->origin.x; s.origin[1] = p->pev->origin.y; s.origin[2] = p->pev->origin.z;
	s.pitch = p->pev->v_angle.x; s.yaw = p->pev->v_angle.y;
	s.viewHeight = p->pev->view_ofs.z;
	s.sequence = (short)p->pev->sequence; s.gaitSequence = (short)p->pev->gaitsequence;
	s.frame = p->pev->frame; s.framerate = p->pev->framerate;
	s.gaitFrame = p->pev->fuser1;
	s.bodyYaw = p->pev->angles.y;		// P15ca.18.5: the body pose the live game sends (AddToFullPack): hips along the movement, torso twisted back to the aim
	for( int k = 0; k < 2; k++ ) s.blending[k] = p->pev->blending[k];
	for( int k = 0; k < 4; k++ ) s.controller[k] = p->pev->controller[k];
	s.animTime = now;
	s.weaponModel = (short)ModelIndexCached( r.weaponKey, r.weaponIndex, p->pev->weaponmodel );
	s.viewModel = (short)ModelIndexCached( r.viewKey, r.viewIndex, p->pev->viewmodel );
	s.weaponAnim = (unsigned char)r.anim; s.weaponAnimStart = r.animStart;
	s.alive = p->IsAlive() != 0;
	s.ducking = ( p->pev->flags & FL_DUCKING ) != 0;
	s.team = (unsigned char)(int)p->m_tfTeam;
	s.renderAmt = (unsigned char)tf_ghost_server::KillcamAmt( p );	// P15cf.7: 0 not a ghost, 255 a still ghost, else his 5 - 10 % amount
	{	// P15cc.4: the zoom the live game shows (pev->fov, 0 = none), the weapon in hand and the ground flag (the scope blur rule)
		const float fv = p->pev->fov;
		s.fov = (unsigned char)( fv <= 0.0f ? 0 : ( fv >= 255.0f ? 255 : (int)( fv + 0.5f )));
		s.weaponId = (unsigned char)( p->m_pActiveItem ? p->m_pActiveItem->iWeaponID() : 0 );
		s.attach = (unsigned char)( p->m_pActiveItem ? tf_attach_server::ScopeOf( p->m_pActiveItem ) : tf_weapon_attach::ItemId::None );	// P15db.4
		s.onGround = ( p->pev->flags & FL_ONGROUND ) != 0;
	}
#ifdef TF_DEV_TESTS
	if( g_scoped.active && i == g_scoped.bot )
	{
		if( s.fov == 40 && s.weaponId == WEAPON_AWP )
		{
			if( g_scoped.seen == 0 || g_scoped.seen == 2 ) g_scoped.seen++;
			g_scoped.zoomSamples++;
		}
		else if( s.fov == 0 && g_scoped.seen == 1 ) g_scoped.seen++;
		if( g_scoped.seen >= 3 ) g_scoped.seen = 3;
	}
	if( !s.alive )
	{
		TraceResult tr;
		UTIL_TraceHull( p->pev->origin, p->pev->origin - Vector( 0, 0, 120 ), ignore_monsters, human_hull, p->edict(), &tr );
		ALERT( at_console, "TFKCREC alive=%d slot=%d t=%.2f z=%.1f hullfloor=%.1f gap=%.1f minsz=%.1f flags=0x%x movetype=%d seq=%d velz=%.0f\n", s.alive ? 1 : 0, i, now, p->pev->origin.z, tr.vecEndPos.z, p->pev->origin.z - tr.vecEndPos.z, p->pev->mins.z, p->pev->flags, p->pev->movetype, p->pev->sequence, p->pev->velocity.z );
	}
#endif
	r.head = ( r.head + 1 ) % kRing;
	if( r.count < kRing ) r.count++;
}

// the samples of slot `i` inside [from, to]
void SamplesIn( int i, float from, float to, std::vector<Sample> &out )
{
	const Ring &r = g_ring[i];
	for( int k = 0; k < r.count; k++ )
	{
		const Sample &s = r.At( k );
		if( s.time >= from && s.time <= to ) out.push_back( s );
	}
}

void ShotsOf( int i, float from, float to, std::vector<Shot> &out )
{
	const Ring &r = g_ring[i];
	for( int k = 0; k < r.shotCount; k++ )
	{
		const Shot &s = r.shots[( r.shotHead - r.shotCount + k + kMaxShotsPerSlot * 2 ) % kMaxShotsPerSlot];
		if( s.time >= from && s.time <= to ) out.push_back( s );
	}
}

void BuildReset( Build &b ) { b = Build(); }

// ---- P15ca.18.4: brush entity history ----
BrushSample MakeBrushSample( const edict_t *e, float now )
{
	BrushSample s = {};
	s.time = now;
	s.origin[0] = e->v.origin.x; s.origin[1] = e->v.origin.y; s.origin[2] = e->v.origin.z;
	s.angles[0] = e->v.angles.x; s.angles[1] = e->v.angles.y; s.angles[2] = e->v.angles.z;
	s.flags = (unsigned char)( kBrushExists | ( ( e->v.effects & EF_NODRAW ) ? 0 : kBrushVisible ) | ( e->v.solid != SOLID_NOT ? kBrushSolid : 0 ));
	s.renderMode = (unsigned char)e->v.rendermode;
	s.renderAmt = (unsigned char)( e->v.renderamt < 0.0f ? 0 : ( e->v.renderamt > 255.0f ? 255 : (int)e->v.renderamt ));
	return s;
}

const BrushRec *FindBrush( int key )
{
	for( const BrushRec &r : g_brush ) if( r.key == key ) return &r;
	return nullptr;
}

// the chunks of one record for the window [from, to]: its states, then the sounds it made
void AppendBrush( std::vector<std::vector<unsigned char>> &out, const BrushRec &r, float from, float to, int &samples, int &sounds )
{
	std::vector<BrushSample> w;
	BrushWindow( r.s, r.existedBefore, from, to, w );
	int pos = 0;
	while( pos < (int)w.size())
	{
		std::vector<unsigned char> c( kChunkBytes );
		int written = 0;
		const int n = EncodeBrushChunk( r.key, r.index, r.modelIndex, r.cls, &w[pos], (int)w.size() - pos, from, &c[0], kChunkBytes, written );
		if( n <= 0 || written <= 0 ) break;
		c.resize( n );
		out.push_back( c );
		pos += written;
	}
	samples += (int)w.size();
	for( const BrushSound &s : r.snd )
	{
		if( s.time < from || s.time > to ) continue;
		std::vector<unsigned char> c( 80 );
		const int n = EncodeBrushSound( r.key, s, from, &c[0], (int)c.size());
		if( n <= 0 ) continue;
		c.resize( n );
		out.push_back( c );
		sounds++;
	}
}

// a record changed: a build that is already encoded and has a viewer needs its window state if it did not carry this entity (the live change must not show in the replay)
void OnBrushChanged( const BrushRec &r )
{
	for( int bi = 0; bi <= kMaxSlots; bi++ )
	{
		Build &b = g_build[bi];
		if( !b.used || !b.built ) continue;
		if( std::find( b.brushSent.begin(), b.brushSent.end(), r.key ) != b.brushSent.end()) continue;
		bool any = false;
		for( int i = 1; i < kMaxSlots; i++ ) if( g_view[i].build == bi ) any = true;
		if( !any || (int)b.brushSent.size() >= kMaxBrushRecords ) continue;
		AppendBrush( b.late, r, b.from, b.to, b.brushSamples, b.brushSounds );
		b.brushSent.push_back( r.key );
		ALERT( at_console, "TFKCBRUSH late build=%d key=%d ent=%d class=%d samples=%d\n", bi, r.key, r.index, (int)r.cls, (int)r.s.size());
	}
}

void RecordBrushes( float now )
{
	const int maxEnt = gpGlobals->maxEntities;
	if( (int)g_brushOf.size() < maxEnt ) g_brushOf.resize( maxEnt, -1 );
	for( int i = gpGlobals->maxClients + 1; i < maxEnt; i++ )
	{
		edict_t *e = INDEXENT( i );
		BrushClass cls = BrushClass::None;
		if( e && !e->free && e->pvPrivateData && e->v.modelindex && e->v.model && STRING( e->v.model )[0] == '*' )
			cls = BrushClassOf( STRING( e->v.classname ));
		const bool tracked = cls != BrushClass::None;
		int pos = g_brushOf[i];
		if( pos >= 0 && g_brush[pos].alive && ( !tracked || g_brush[pos].serial != e->serialnumber ))
		{
			// gone (a breakable removed, the slot reused): its last state, not existing
			BrushRec &r = g_brush[pos];
			BrushSample g = r.s.back();
			g.time = now; g.flags = 0;
			r.s.push_back( g );
			r.alive = false;
			OnBrushChanged( r );
			pos = -1;
		}
		if( !tracked ) continue;
		if( pos >= 0 && g_brush[pos].alive )
		{
			BrushRec &r = g_brush[pos];
			const BrushSample cur = MakeBrushSample( e, now );
			if( BrushRecordDue( r.s.back(), cur, kBrushMinGap ))
			{
				r.s.push_back( cur );
				OnBrushChanged( r );
			}
			continue;
		}
		BrushRec n;
		n.key = g_nextBrushKey++; n.index = i; n.serial = e->serialnumber; n.modelIndex = e->v.modelindex; n.cls = cls;
		n.alive = true; n.existedBefore = now < g_brushStart + 1.0f;
		n.s.push_back( MakeBrushSample( e, now ));
		g_brush.push_back( n );
		g_brushOf[i] = (int)g_brush.size() - 1;
		if( !n.existedBefore ) OnBrushChanged( g_brush.back());
	}
	if( now >= g_nextBrushPrune )
	{
		g_nextBrushPrune = now + 2.0f;
		const float cutoff = now - kBrushHistory;
		for( BrushRec &r : g_brush )
		{
			BrushPrune( r.s, cutoff );
			while( !r.snd.empty() && r.snd.front().time < cutoff ) r.snd.erase( r.snd.begin());
		}
		// records that are gone for longer than the history are dropped
		bool dropped = false;
		for( size_t k = 0; k < g_brush.size(); )
			if( !g_brush[k].alive && g_brush[k].s.back().time < cutoff ) { g_brush.erase( g_brush.begin() + k ); dropped = true; }
			else k++;
		if( dropped )
		{
			std::fill( g_brushOf.begin(), g_brushOf.end(), -1 );
			for( size_t k = 0; k < g_brush.size(); k++ ) if( g_brush[k].alive ) g_brushOf[g_brush[k].index] = (int)k;
		}
	}
}

// ---- P15cc.1: grenade history ----
GrenadeRec *FindGrenadeByEdict( const edict_t *e )
{
	if( !e ) return nullptr;
	const int idx = ENTINDEX( const_cast<edict_t *>( e ));
	for( GrenadeRec &r : g_gren ) if( r.alive && r.index == idx && r.serial == e->serialnumber ) return &r;
	return nullptr;
}
GrenadeRec *FindGrenade( int key )
{
	for( GrenadeRec &r : g_gren ) if( r.key == key ) return &r;
	return nullptr;
}
void RecordGrenades( float now )
{
	for( GrenadeRec &r : g_gren )
	{
		if( !r.alive ) continue;
		edict_t *e = INDEXENT( r.index );
		if( !e || e->free || e->serialnumber != r.serial )
		{
			BrushSample g = r.s.back();
			g.time = now; g.flags = 0;
			r.s.push_back( g );
			r.alive = false;
			continue;
		}
		const BrushSample cur = MakeBrushSample( e, now );
		BrushSample c = cur;
		c.flags = (unsigned char)( ( cur.flags & kBrushVisible ) | kBrushExists );
		r.s.push_back( c );
	}
	const float cutoff = now - kBrushHistory;
	for( size_t k = 0; k < g_gren.size(); )
	{
		GrenadeRec &r = g_gren[k];
		BrushPrune( r.s, cutoff );
		while( !r.ev.empty() && r.ev.front().time < cutoff ) r.ev.erase( r.ev.begin());
		if( !r.alive && r.s.back().time < cutoff ) g_gren.erase( g_gren.begin() + k ); else k++;
	}
}

// ---- P15cq.8: hostage history ----
NpcRec *FindNpc( int key )
{
	for( NpcRec &r : g_npc ) if( r.key == key ) return &r;
	return nullptr;
}
void RecordNpcs( float now )
{
	if( now < g_nextNpcRecord ) return;
	g_nextNpcRecord = now + 1.0f / kNpcRecordHz;
	for( NpcRec &r : g_npc )	// one that is gone (rescued and removed, or the round restarted): a sample with no flags ends its track
	{
		if( !r.alive ) continue;
		edict_t *e = INDEXENT( r.index );
		if( !e || e->free || e->serialnumber != r.serial )
		{
			NpcSample g = r.s.back();
			g.time = now; g.flags = 0;
			r.s.push_back( g );
			r.alive = false;
		}
	}
	for( CBaseEntity *h = nullptr; ( h = UTIL_FindEntityByClassname( h, "hostage_entity" )) != nullptr; )
	{
		edict_t *e = h->edict();
		if( !e || e->free || !h->pev->modelindex ) continue;
		const int idx = ENTINDEX( e );
		NpcRec *r = nullptr;
		for( NpcRec &x : g_npc ) if( x.alive && x.index == idx && x.serial == e->serialnumber ) { r = &x; break; }
		if( !r )
		{
			NpcRec n;
			n.key = g_nextNpcKey++; n.index = idx; n.serial = e->serialnumber; n.alive = true;
			g_npc.push_back( n );
			r = &g_npc.back();
		}
		r->modelIndex = h->pev->modelindex;
		NpcSample s = {};
		s.time = now;
		s.origin[0] = h->pev->origin.x; s.origin[1] = h->pev->origin.y; s.origin[2] = h->pev->origin.z;
		s.yaw = h->pev->angles.y;
		s.sequence = (short)h->pev->sequence;
		s.frame = h->pev->frame;
		s.framerate = h->pev->framerate;
		s.flags = (unsigned char)( kNpcExists | ( h->IsAlive() ? kNpcAlive : 0 ) | ( FBitSet( h->pev->flags, FL_DUCKING ) ? kNpcDucked : 0 ));
		if( CNpcHostage *hn = dynamic_cast<CNpcHostage *>( h ))	// P15cu.2 (D2.1): the led team and the health %, the server's record only (the wire gets the bar per watcher view)
			if( h->IsAlive() && !hn->Dying())
			{
				s.ledTeam = (unsigned char)tf_hostage_hp::LedTeamOf( (int)hn->ControlNow(), hn->Following());
				s.health = (unsigned char)tf_name_tags::HealthPercent( h->pev->health, h->pev->max_health );
			}
		r->s.push_back( s );
	}
	const float cutoff = now - kBrushHistory;
	for( size_t k = 0; k < g_npc.size(); )
	{
		NpcRec &r = g_npc[k];
		while( r.s.size() > 1 && r.s[1].time < cutoff ) r.s.erase( r.s.begin());
		if( !r.alive && r.s.back().time < cutoff ) g_npc.erase( g_npc.begin() + k ); else k++;
	}
	if( (int)g_npc.size() > 64 ) g_npc.erase( g_npc.begin());
}

void BeginGrace( int i )
{
	CBasePlayer *p = PlayerAt( i );
	if( !p || !Connected( p ) || ( p->pev->flags & FL_FAKECLIENT )) return;
	g_grace[i].on = true;
	g_grace[i].until = gpGlobals->time + kGraceMax;
}

// P15cf.7 (D7.8): the track and shot chunks for a watcher of this view. The killer's track (the camera) is never cut. Enemy view: the samples of a still ghost (renderAmt 255) are left out and
// a moving ghost keeps its 5 - 10 %; P15cg.2 (human 2026-12-24): the Rebel (Teammate) stream is the same as the Enemy one.
void EncodeTracks( const Build &b, tf_ghost_rules::View view, std::vector<std::vector<unsigned char>> &out )
{
	for( const Found &f : b.found )
	{
		std::vector<Sample> samples;
		samples.reserve( f.samples.size());
		for( const Sample &x : f.samples )
		{
			Sample y = x;
			if( f.slot != b.killer && x.renderAmt != 0 )
			{
				if( x.renderAmt == tf_ghost_rules::kRenderAmtStill ) continue;
			}
			// P15cg.3 (D3.6): the killer keeps his own recorded view model amount (0 opaque, 255 not drawn, 13 - 26 faded); he is never cut
			samples.push_back( y );
		}
		if( f.slot != b.killer && samples.size() != f.samples.size())
			ALERT( at_console, "TFGHOST killcam view=%s slot=%d kept=%d cut=%d\n", view == tf_ghost_rules::View::Enemy ? "enemy" : "teammate", f.slot, (int)samples.size(), (int)( f.samples.size() - samples.size()));
		int pos = 0;
		while( pos < (int)samples.size())
		{
			std::vector<unsigned char> c( kChunkBytes );
			int written = 0;
			int bytes = EncodeTrackChunk( f.slot, &samples[pos], (int)samples.size() - pos, b.from, &c[0], kChunkBytes, written );
			if( bytes <= 0 || written <= 0 ) break;
			c.resize( bytes );
			out.push_back( c );
			pos += written;
		}
		pos = 0;
		while( pos < (int)f.shots.size())
		{
			std::vector<unsigned char> c( kChunkBytes );
			int written = 0;
			int bytes = EncodeShots( f.slot, &f.shots[pos], (int)f.shots.size() - pos, b.from, &c[0], kChunkBytes, written );
			if( bytes <= 0 || written <= 0 ) break;
			c.resize( bytes );
			out.push_back( c );
			pos += written;
		}
	}
}

// P15cu.2 (D2.2): the hostage chunks of a build for one watcher view: every sent sample carries the bar byte this view may see (0 = none; a sample that is not visible has none)
void EncodeNpcs( Build &b, tf_killcam::NpcView view, std::vector<std::vector<unsigned char>> &out )
{
	const int vi = (int)view;
	b.hpHostages[vi] = b.hpSamples[vi] = b.hpWithBar[vi] = 0;
	for( const Build::NFound &n : b.nfound )
	{
		std::vector<NpcSample> w = n.samples;
		for( NpcSample &x : w )
		{
			x.bar = ( x.flags & kNpcVisible ) && ( x.flags & kNpcAlive ) ? NpcBarFor( view, x.ledTeam, x.health ) : 0;
			b.hpSamples[vi]++;
			if( x.bar ) b.hpWithBar[vi]++;
		}
		b.hpHostages[vi]++;
		int pos = 0;
		while( pos < (int)w.size())
		{
			std::vector<unsigned char> c( kChunkBytes );
			int written = 0;
			const int len = EncodeNpcChunk( n.key, n.modelIndex, &w[pos], (int)w.size() - pos, b.from, &c[0], kChunkBytes, written );
			if( len <= 0 || written <= 0 ) break;
			c.resize( len );
			out.push_back( c );
			pos += written;
		}
	}
}

void Encode( Build &b )
{
	b.chunks.clear();
	const int tracks = (int)b.found.size() + 0;
	int shotsTotal = 0;
	for( const Found &f : b.found ) if( !f.shots.empty()) shotsTotal++;
	Header h = {};
	h.killer = (unsigned char)b.killer; h.victim = (unsigned char)b.victim; h.weaponId = (unsigned char)b.weaponId; h.killerTeam = (unsigned char)b.killerTeam;
	h.flags = (unsigned char)( ( b.final ? 1 : 0 ) | ( b.match ? 2 : 0 ));
	h.windowLength = b.length(); h.killOffset = b.killTime - b.from;
	h.tracks = (unsigned short)tracks; h.shots = (unsigned short)shotsTotal;
	std::vector<unsigned char> buf( kChunkBytes );
	int n = EncodeHeader( h, &buf[0], (int)buf.size());
	buf.resize( n );
	b.chunks.push_back( buf );
	EncodeTracks( b, tf_ghost_rules::View::Enemy, b.chunks );
	b.tracksEnd = b.chunks.size();
	// P15ca.18.4: the brush entities that changed since the window start (or are gone): the replay poses them from the recording
	b.brushSent.clear(); b.late.clear(); b.brushSamples = b.brushSounds = 0;
	for( const BrushRec &r : g_brush )
	{
		if( (int)b.brushSent.size() >= kMaxBrushRecords ) break;
		if( !BrushNeedsSending( r.s, b.from )) continue;
		AppendBrush( b.chunks, r, b.from, b.to, b.brushSamples, b.brushSounds );
		b.brushSent.push_back( r.key );
	}
	// the ones that did not change get their (single) state too, nearest to the killer first, up to the cap: the server sees a change one frame after the engine moved the entity, so
	// a changed entity of the replay that the client does not know yet would show its live state for that frame
	if( (int)b.brushSent.size() < kMaxBrushRecords && !b.killerTrack.empty())
	{
		const Sample &ks = b.killerTrack.back();
		const Vector at( ks.origin[0], ks.origin[1], ks.origin[2] );
		std::vector<std::pair<float, const BrushRec *>> rest;
		for( const BrushRec &r : g_brush )
		{
			if( !r.alive || std::find( b.brushSent.begin(), b.brushSent.end(), r.key ) != b.brushSent.end()) continue;
			edict_t *e = INDEXENT( r.index );
			const Vector c = ( e && !e->free ) ? ( e->v.absmin + e->v.absmax ) * 0.5f : at;
			rest.push_back( std::make_pair(( c - at ).Length(), &r ));
		}
		std::sort( rest.begin(), rest.end(), []( const std::pair<float, const BrushRec *> &a, const std::pair<float, const BrushRec *> &b2 ) { return a.first < b2.first; });
		for( const auto &pr : rest )
		{
			if( (int)b.brushSent.size() >= kMaxBrushRecords ) break;
			AppendBrush( b.chunks, *pr.second, b.from, b.to, b.brushSamples, b.brushSounds );
			b.brushSent.push_back( pr.second->key );
		}
	}
	// P15cc.1: the grenades (the killing one and the ones the killer could see)
	for( const Build::GFound &g : b.gfound )
	{
		int pos = 0;
		while( pos < (int)g.samples.size())
		{
			std::vector<unsigned char> c( kChunkBytes );
			int written = 0;
			const int n = EncodeGrenadeChunk( g.key, g.weaponId, g.modelIndex, g.sequence, g.killing ? kGrenadeKilling : 0, &g.samples[pos], (int)g.samples.size() - pos, b.from, &c[0], kChunkBytes, written );
			if( n <= 0 || written <= 0 ) break;
			c.resize( n );
			b.chunks.push_back( c );
			pos += written;
		}
		pos = 0;
		while( pos < (int)g.events.size())
		{
			std::vector<unsigned char> c( kChunkBytes );
			int written = 0;
			const int n = EncodeGrenadeEvents( g.key, &g.events[pos], (int)g.events.size() - pos, b.from, &c[0], kChunkBytes, written );
			if( n <= 0 || written <= 0 ) break;
			c.resize( n );
			b.chunks.push_back( c );
			pos += written;
		}
	}
	// P15cq.8: the hostages the killer could see (P15cu.2: the Special Force view of the bars; the other two views are made below)
	b.npcBegin = b.chunks.size();
	EncodeNpcs( b, NpcView::SpecialForce, b.chunks );
	b.npcEnd = b.chunks.size();
	b.chunks.push_back( std::vector<unsigned char>( 1, (unsigned char)MsgType::End ));
	// P15cf.7 (D7.8): the Rebel watcher's stream: the same header, the tracks with every ghost at 40 %, and the rest as it is
	b.chunksTeam.clear();
	b.chunksTeam.push_back( b.chunks[0] );
	EncodeTracks( b, tf_ghost_rules::View::Teammate, b.chunksTeam );
	for( size_t i = b.tracksEnd; i < b.chunks.size(); i++ )
	{
		if( i == b.npcBegin ) EncodeNpcs( b, NpcView::Rebels, b.chunksTeam );	// P15cu.2: the hostage chunks of the Rebel view in place of the Special Force ones
		if( i >= b.npcBegin && i < b.npcEnd ) continue;
		b.chunksTeam.push_back( b.chunks[i] );
	}
	// P15cu.2: the stream of a watcher with no team: the Special Force ghost view and the Everyone hostage view
	b.chunksAll.clear();
	for( size_t i = 0; i < b.chunks.size(); i++ )
	{
		if( i == b.npcBegin ) EncodeNpcs( b, NpcView::Everyone, b.chunksAll );
		if( i >= b.npcBegin && i < b.npcEnd ) continue;
		b.chunksAll.push_back( b.chunks[i] );
	}
	b.bytes = 0;
	for( const auto &c : b.chunks ) b.bytes += (int)c.size();
	b.built = true;
}

std::string List( const std::vector<int> &v )
{
	std::string s;
	for( size_t i = 0; i < v.size(); i++ ) { char t[16]; snprintf( t, sizeof( t ), "%s%d", i ? "," : "", v[i] ); s += t; }
	return s.empty() ? "-" : s;
}

void FinishBuild( Build &b, int bi )
{
	Encode( b );
	int viewers = 0;
	for( int i = 1; i < kMaxSlots; i++ ) if( g_view[i].build == bi ) viewers++;
	int samples = 0, shots = 0;
	for( const Found &f : b.found ) { samples += (int)f.samples.size(); shots += (int)f.shots.size(); }
	b.samples = samples; b.shotCount = shots;
	for( const Found &f : b.found )
		ALERT( at_console, "TFKILLCAM track slot=%d samples=%d shots=%d\n", f.slot, (int)f.samples.size(), (int)f.shots.size());
	TFKC_COUNT( build );
	ALERT( at_console, "TFKCBRUSH build records=%d samples=%d sounds=%d of %d tracked\n", (int)b.brushSent.size(), b.brushSamples, b.brushSounds, (int)g_brush.size());
	ALERT( at_console, "TFKILLCAM build players=%d sent=%s hidden=%s samples=%d shots=%d bytes=%d chunks=%d traces=%d frames=%d\n", (int)b.found.size(), List( b.sentSlots ).c_str(),
		List( b.hiddenSlots ).c_str(), samples, shots, b.bytes, (int)b.chunks.size(), b.traces, g_frame - b.startFrame );
#ifdef TF_DEV_TESTS
	if( b.killingGrenade || g_gt.requested )
	{
		g_gtally = GrenTally(); g_gtally.valid = true; g_gtally.build = bi; g_gtally.weaponId = b.weaponId; g_gtally.killing = b.killingGrenade;
		g_gtally.sent = (int)b.grenSent.size(); g_gtally.hidden = (int)b.grenHidden.size();
		for( const Build::GFound &g : b.gfound )
			if( g.killing )
			{
				g_gtally.killingSent = 1;
				for( const GrenadeEvent &e : g.events ) { if( e.kind == GrenadeEventKind::Explode ) g_gtally.explodes++; else g_gtally.bounces++; }
				g_gtally.firstSampleAtFrom = !g.samples.empty() && g.samples.front().time <= b.from + 0.001f && ( g.samples.front().flags & kBrushVisible ) ? 1 : 0;
			}
	}
#endif
	{
		int gs = 0, ge = 0;
		for( const Build::GFound &g : b.gfound ) { gs += (int)g.samples.size(); ge += (int)g.events.size(); }
		ALERT( at_console, "TFKILLCAM grenades sent=%s hidden=%s killingGrenade=%d samples=%d events=%d\n", List( b.grenSent ).c_str(), List( b.grenHidden ).c_str(), b.killingGrenade, gs, ge );
	}
	{
		int ns = 0, nv = 0;
		for( const Build::NFound &n : b.nfound ) for( const NpcSample &x : n.samples ) { ns++; if( x.flags & kNpcVisible ) nv++; }
		ALERT( at_console, "TFKILLCAM npcs sent=%d hidden=%d samples=%d visible=%d\n", (int)b.npcSent.size(), (int)b.npcHidden.size(), ns, nv );
		for( int vi = 0; vi < 3; vi++ )	// P15cu.2: the hostage health samples sent per watcher view
			if( b.hpHostages[vi] )
				ALERT( at_console, "TFKILLCAM npc-hp build=%d view=%s hostages=%d samples=%d with-bar=%d\n", bi, tf_killcam::NpcViewName( (tf_killcam::NpcView)vi ), b.hpHostages[vi], b.hpSamples[vi], b.hpWithBar[vi] );
#ifdef TF_DEV_TESTS
		if( g_npcTest.requested && b.killer == g_npcTest.bot && !g_ntally.valid )	// the first build of the staged killer: later rounds' kill cams do not overwrite the tally
			{ g_ntally.valid = true; g_ntally.sent = (int)b.npcSent.size(); g_ntally.hidden = (int)b.npcHidden.size(); g_ntally.samples = ns; g_ntally.visible = nv; g_ntally.final = b.final; for( int vi = 0; vi < 3; vi++ ) g_ntally.hpBars[vi] = b.hpWithBar[vi]; }
#endif
	}
	if( b.final )
		TFKC_COUNT( finalStart );
	if( b.final )
		ALERT( at_console, "TFKILLCAM final start killer=%d victim=%d why=%s viewers=%d bytes=%d\n", b.killer, b.victim, b.match ? "match" : "round", viewers, b.bytes );
}

// P15cc.1: the grenade step of a build: the killing grenade whole, any other only while the killer could see it; false = out of trace budget, continue next frame
bool AdvanceGrenades( Build &b, CBasePlayer *killer )
{
	if( !b.gStarted )
	{
		b.gStarted = true; b.gi = 0; b.gstep = 1; b.gvis.clear();
		for( const GrenadeRec &r : g_gren )
		{
			if( r.s.empty() || (int)b.gkeys.size() >= kMaxGrenadeRecords ) continue;
			if( r.key == b.killingGrenade ) { b.gkeys.insert( b.gkeys.begin(), r.key ); continue; }
			if( r.s.front().time > b.to || ( !r.alive && r.s.back().time < b.from )) continue;
			b.gkeys.push_back( r.key );
		}
	}
	while( b.gi < (int)b.gkeys.size())
	{
		const GrenadeRec *r = FindGrenade( b.gkeys[b.gi] );
		if( !r ) { b.gi++; b.gstep = 1; b.gvis.clear(); continue; }
		const bool killing = r->key == b.killingGrenade;
		std::vector<BrushSample> w;
		BrushWindow( r->s, false, b.from, b.to, w );
		std::vector<Interval> iv;
		if( !killing )
		{
			const int steps = (int)( b.length() * kVisHz ) + 1;
			while( b.gstep <= steps )
			{
				const float t = b.from + ( b.gstep - 1 ) / kVisHz;
				BrushSample gs;
				Sample ks;
				bool seen = false;
				if( BrushAt( w, t, gs ) && ( gs.flags & kBrushVisible ) && SampleAt( b.killerTrack, t, ks ))
				{
					const float eye[3] = { ks.origin[0], ks.origin[1], ks.origin[2] + ks.viewHeight };
					if( InViewCone( ks.yaw, eye, gs.origin, kViewConeDeg ))
					{
						if( g_tracesThisFrame >= kMaxTracesPerFrame ) return false;
						const Vector o( gs.origin[0], gs.origin[1], gs.origin[2] );
						int used = 0;
						seen = TF_Occlusion_ClearLine( Vector( eye[0], eye[1], eye[2] ), o - Vector( 4, 4, 4 ), o + Vector( 4, 4, 4 ), o, killer ? killer->edict() : nullptr, &used );
						g_tracesThisFrame += used; b.traces += used;
					}
				}
				if( seen ) b.gvis.push_back( t );
				b.gstep++;
			}
			iv = MergeIntervals( b.gvis, kLinger, b.from, b.to );
		}
		Build::GFound f = { r->key, r->weaponId, r->modelIndex, r->sequence, killing, std::vector<BrushSample>(), std::vector<GrenadeEvent>() };
		GrenadeGate( w, killing, iv, f.samples );
		bool any = false;
		for( const BrushSample &x : f.samples ) if( x.flags & kBrushVisible ) any = true;
		for( const GrenadeEvent &e : r->ev ) if( e.time >= b.from && e.time <= b.to && GrenadeSampleSent( killing, iv, e.time )) f.events.push_back( e );
		if( killing || any ) { b.gfound.push_back( f ); b.grenSent.push_back( r->key ); }
		else b.grenHidden.push_back( r->key );
		b.gi++; b.gstep = 1; b.gvis.clear();
	}
	return true;
}

// P15cq.8: the hostage step of a build: a hostage only while the killer's eye could see it (the player rule: a trace at kVisHz, the view cone, kLinger); false = out of trace budget
bool AdvanceNpcs( Build &b, CBasePlayer *killer )
{
	if( !b.nStarted )
	{
		b.nStarted = true; b.ni = 0; b.nstep = 1; b.nvis.clear();
		for( const NpcRec &r : g_npc )
		{
			if( r.s.empty() || (int)b.nkeys.size() >= kMaxNpcRecords ) continue;
			if( r.s.front().time > b.to || ( !r.alive && r.s.back().time < b.from )) continue;
			b.nkeys.push_back( r.key );
		}
	}
	while( b.ni < (int)b.nkeys.size())
	{
		const NpcRec *r = FindNpc( b.nkeys[b.ni] );
		if( !r ) { b.ni++; b.nstep = 1; b.nvis.clear(); continue; }
		std::vector<NpcSample> w;
		for( const NpcSample &x : r->s ) if( x.time >= b.from && x.time <= b.to ) w.push_back( x );
		const int steps = (int)( b.length() * kVisHz ) + 1;
		while( b.nstep <= steps )
		{
			const float t = b.from + ( b.nstep - 1 ) / kVisHz;
			NpcSample ns;
			Sample ks;
			bool seen = false;
			if( NpcSampleAt( w, t, ns ) && ( ns.flags & kNpcExists ) && SampleAt( b.killerTrack, t, ks ))
			{
				const float eye[3] = { ks.origin[0], ks.origin[1], ks.origin[2] + ks.viewHeight };
				if( InViewCone( ks.yaw, eye, ns.origin, kViewConeDeg ))
				{
					if( g_tracesThisFrame >= kMaxTracesPerFrame ) return false;	// the rest next frame
					const Vector o( ns.origin[0], ns.origin[1], ns.origin[2] );
					int used = 0;
					seen = TF_Occlusion_ClearLine( Vector( eye[0], eye[1], eye[2] ), o - Vector( 16, 16, 36 ), o + Vector( 16, 16, 36 ), o, killer ? killer->edict() : nullptr, &used );
					g_tracesThisFrame += used; b.traces += used;
				}
			}
			if( seen ) b.nvis.push_back( t );
			b.nstep++;
		}
		const std::vector<Interval> iv = MergeIntervals( b.nvis, kLinger, b.from, b.to );
		Build::NFound f = { r->key, r->modelIndex, std::vector<NpcSample>() };
		NpcGate( w, iv, f.samples );
		bool any = false;
		for( const NpcSample &x : f.samples ) if( x.flags & kNpcVisible ) any = true;
		if( any ) { b.nfound.push_back( f ); b.npcSent.push_back( r->key ); }
		else b.npcHidden.push_back( r->key );
		b.ni++; b.nstep = 1; b.nvis.clear();
	}
	return true;
}

// advance a build within the trace budget; true when finished
bool Advance( Build &b, int bi )
{
	if( b.built ) return true;
	CBasePlayer *killer = PlayerAt( b.killer );
	if( b.step == 0 )
	{
		SamplesIn( b.killer, b.from, b.to, b.killerTrack );
		Found k = { b.killer, b.killerTrack, std::vector<Shot>() };
		ShotsOf( b.killer, b.from, b.to, k.shots );
		b.found.push_back( k );
		b.sentSlots.push_back( b.killer );
		Found v = { b.victim, std::vector<Sample>(), std::vector<Shot>() };
		SamplesIn( b.victim, b.from, b.to, v.samples );
		ShotsOf( b.victim, b.from, b.to, v.shots );
		b.found.push_back( v );
		b.sentSlots.push_back( b.victim );
		b.step = 1;
		b.slot = 1;
	}
	while( b.slot < kMaxSlots )
	{
		const int s = b.slot;
		if( s == b.killer || s == b.victim || s > gpGlobals->maxClients || g_ring[s].count == 0 )
		{
			b.slot++;
			b.vis.clear();
			b.step = 1;
			continue;
		}
		std::vector<Sample> tr;
		SamplesIn( s, b.from, b.to, tr );
		if( tr.empty() || b.killerTrack.empty())
		{
			b.slot++;
			b.vis.clear();
			b.step = 1;
			continue;
		}
		const int steps = (int)( b.length() * kVisHz ) + 1;
		while( b.step <= steps )
		{
			const float t = b.from + ( b.step - 1 ) / kVisHz;
			Sample ks, ts;
			bool seen = false;
			if( SampleAt( b.killerTrack, t, ks ) && SampleAt( tr, t, ts ))
			{
				const float eye[3] = { ks.origin[0], ks.origin[1], ks.origin[2] + ks.viewHeight };
				if( InViewCone( ks.yaw, eye, ts.origin, kViewConeDeg ))
				{
					if( g_tracesThisFrame >= kMaxTracesPerFrame )
						return false;	// the rest next frame
					const float hh = ts.ducking ? 18.0f : 36.0f;
					const Vector mn( ts.origin[0] - 16, ts.origin[1] - 16, ts.origin[2] - hh ), mx( ts.origin[0] + 16, ts.origin[1] + 16, ts.origin[2] + hh );
					const Vector head( ts.origin[0], ts.origin[1], ts.origin[2] + ts.viewHeight );
					int used = 0;
					seen = TF_Occlusion_ClearLine( Vector( eye[0], eye[1], eye[2] ), mn, mx, head, killer ? killer->edict() : nullptr, &used );
					g_tracesThisFrame += used; b.traces += used;
				}
			}
			if( seen ) b.vis.push_back( t );
			b.step++;
		}
		std::vector<Interval> iv = MergeIntervals( b.vis, kLinger, b.from, b.to );
		Found f = { s, std::vector<Sample>(), std::vector<Shot>() };
		for( const Sample &x : tr ) if( InIntervals( iv, x.time )) f.samples.push_back( x );
		if( !f.samples.empty())
		{
			std::vector<Shot> all;
			ShotsOf( s, b.from, b.to, all );
			for( const Shot &x : all ) if( InIntervals( iv, x.time )) f.shots.push_back( x );
			b.found.push_back( f );
			b.sentSlots.push_back( s );
		}
		else
			b.hiddenSlots.push_back( s );
		b.slot++;
		b.vis.clear();
		b.step = 1;
	}
	if( !AdvanceGrenades( b, killer )) return false;
	if( !AdvanceNpcs( b, killer )) return false;
	FinishBuild( b, bi );
	return true;
}

void StopViewer( int i, const char *why, bool notify )
{
	Viewer &v = g_view[i];
	if( v.build < 0 ) return;
	CBasePlayer *p = PlayerAt( i );
	const bool final = v.build == 0;
	if( !strcmp( why, "end" )) TFKC_COUNT( stopEnd );
	if( !strcmp( why, "skip" )) TFKC_COUNT( stopSkip );
	ALERT( at_console, "TFKILLCAM %sstop %s=%d why=%s t=%.2f\n", final ? "final " : "", final ? "viewer" : "victim", i, why, gpGlobals->time );
	if( p && notify && Connected( p ) && !( p->pev->flags & FL_FAKECLIENT ))
	{
		SendStop( p, WhyCode( why ));
		if( v.playing && !v.skipped ) BeginGrace( i );	// P15ca.18.4: the live game stays held back until his client says the replay ended
	}
	const int bi = v.build;
	v = Viewer();
	if( bi > 0 ) BuildReset( g_build[bi] );
}

void DropFinalIfUnused( void )
{
	for( int i = 1; i < kMaxSlots; i++ ) if( g_view[i].build == 0 ) return;
	BuildReset( g_build[0] );
}

void StartViewer( int i, int bi )
{
	Viewer &v = g_view[i];
	v = Viewer();
	v.build = bi;
}

// stop every personal killcam (a final one replaces them)
void StopPersonal( const char *why )
{
	for( int i = 1; i < kMaxSlots; i++ )
		if( g_view[i].build > 0 ) StopViewer( i, why, true );
}

// P15cc.1 (Q1.1): a grenade kill names the grenade, not the weapon in the killer's hand
float WeaponOf( CBasePlayer *killer, entvars_s *inflictor, int &id )
{
	id = 0;
	if( killer && killer->m_pActiveItem ) id = killer->m_pActiveItem->iWeaponID();
	CBaseEntity *inf = inflictor ? CBaseEntity::Instance( inflictor ) : nullptr;
	CPlayerGrenade *g = inf ? dynamic_cast<CPlayerGrenade *>( inf ) : nullptr;
	id = BannerWeapon( g ? g->m_iWeaponId : 0, id );
	return 0.0f;
}

void StartBuild( Build &b, int killer, int victim, int weaponId, float killTime, float spawn, bool final, bool match, int killingGrenade = 0 )
{
	BuildReset( b );
	b.killingGrenade = killingGrenade;
	b.used = true; b.final = final; b.match = match;
	b.killer = killer; b.victim = victim; b.weaponId = weaponId;
	CBasePlayer *k = PlayerAt( killer );
	b.killerTeam = k ? (int)k->m_tfTeam : 0;
	const tf_killcam::Window w = MakeWindow( killTime, spawn );
	b.killTime = killTime; b.from = w.from; b.to = w.to;
	b.startFrame = g_frame;
}

void StartFinalFor( int killer, int victim, int weaponId, float killTime, bool match, int killingGrenade = 0 )
{
	StopPersonal( "final" );
	// a previous final one is replaced
	for( int i = 1; i < kMaxSlots; i++ ) if( g_view[i].build == 0 ) StopViewer( i, "round", false );
	Build &b = g_build[0];
	StartBuild( b, killer, victim, weaponId, killTime, g_ring[killer].spawnTime, true, match, killingGrenade );
	g_finalEnd = FinalEnd( killTime, b.length());
	g_finalHold = tf_killcam::FinalHoldUntil( g_finalEnd );
	g_finalActive = true;
	int viewers = 0;
	for( int i = 1; i <= gpGlobals->maxClients && i < kMaxSlots; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( IsHuman( p ) && Connected( p )) { StartViewer( i, 0 ); viewers++; }
	}
	if( viewers == 0 )
	{
		BuildReset( b );
		g_finalActive = false; g_finalHold = 0.0f; g_finalEnd = 0.0f;
	}
}
}	// namespace

void RegisterCvars( void ) { CVAR_REGISTER( &tf_killcam_cvar ); }

void Reset( void )
{
	for( int i = 0; i < kMaxSlots; i++ ) { g_ring[i].Clear( 0.0f ); g_view[i] = Viewer(); g_grace[i] = Grace(); }
	tf_killcam_gate::Reset();
#ifdef TF_DEV_TESTS
	g_scene.valid = false; g_scene.hidden = 0; g_hold = HoldTest(); g_delayed.clear();
#endif
	g_gren.clear(); g_nextGrenKey = 1;
	g_npc.clear(); g_nextNpcKey = 1; g_nextNpcRecord = 0.0f;
	g_brush.clear(); g_brushOf.clear(); g_nextBrushKey = 1; g_brushStart = gpGlobals->time; g_nextBrushPrune = 0.0f;
	for( Build &b : g_build ) BuildReset( b );
	g_last = LastKill();
	g_finalHold = g_finalEnd = 0.0f; g_finalActive = false;
	g_nextRecord = 0.0f;
}

void OnSpawn( CBasePlayer *pl )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	g_ring[i].Clear( gpGlobals->time );
	if( g_view[i].build > 0 ) StopViewer( i, "respawn", true );
	else if( g_view[i].build == 0 && !g_finalActive ) StopViewer( i, "round", true );
}

void OnDisconnect( CBasePlayer *pl )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	if( g_view[i].build >= 0 ) StopViewer( i, "disconnect", false );
	g_ring[i].Clear( gpGlobals->time );
	DropFinalIfUnused();
}

void OnShot( CBasePlayer *pl, int weaponId )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	Ring &r = g_ring[i];
	Shot s = { gpGlobals->time, (unsigned char)weaponId };
	r.shots[r.shotHead] = s;
	r.shotHead = ( r.shotHead + 1 ) % kMaxShotsPerSlot;
	if( r.shotCount < kMaxShotsPerSlot ) r.shotCount++;
}

void OnWeaponAnim( CBasePlayer *pl, int anim )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	g_ring[i].anim = anim;
	g_ring[i].animStart = gpGlobals->time;
}

void OnKilled( CBasePlayer *victim, entvars_s *pevAttacker, entvars_s *pevInflictor )
{
	if( !victim ) return;
	const float now = gpGlobals->time;
	CBaseEntity *k = pevAttacker ? CBaseEntity::Instance( pevAttacker ) : nullptr;
	CBaseEntity *inf = pevInflictor ? CBaseEntity::Instance( pevInflictor ) : nullptr;
	CBasePlayer *killer = ( k && k->IsPlayer()) ? (CBasePlayer *)k : nullptr;
	const int vi = Idx( victim ), ki = Idx( killer );
	const bool bomb = inf && inf->TF_BombKind() == 2;
	const bool npc = k && !k->IsPlayer() && ( k->pev->flags & FL_MONSTER );
	const float history = ( killer && ki > 0 && ki < kMaxSlots && g_ring[ki].count > 0 ) ? ( now - g_ring[ki].At( 0 ).time ) : 0.0f;
	int weaponId = 0;
	WeaponOf( killer, pevInflictor, weaponId );

	g_last.valid = true; g_last.time = now; g_last.killer = ki; g_last.victim = vi;
	g_last.killerIsPlayer = killer != nullptr; g_last.killerIsVictim = killer == victim; g_last.killerIsNpc = npc; g_last.bomb = bomb;
	g_last.history = history; g_last.weaponId = weaponId;
	int killingGrenade = 0;
	if( CPlayerGrenade *pg = inf ? dynamic_cast<CPlayerGrenade *>( inf ) : nullptr )
		if( GrenadeRec *gr = FindGrenadeByEdict( pg->edict())) killingGrenade = gr->key;
	g_last.grenadeKey = killingGrenade;

	KillFacts f = {};
	f.enabled = Enabled(); f.multiplayer = Mp(); f.victimIsBot = ( victim->pev->flags & FL_FAKECLIENT ) != 0;
	f.killerIsPlayer = killer != nullptr; f.killerIsVictim = killer == victim; f.killerIsNpc = npc; f.inflictorIsBomb = bomb; f.killerHistory = history;
	const SkipWhy why = Eligible( f );

	if( why == SkipWhy::None )
	{
		// a still running personal killcam of this victim ends (he died again)
		if( g_view[vi].build >= 0 ) StopViewer( vi, "respawn", false );
		Build &b = g_build[vi];
		StartBuild( b, ki, vi, weaponId, now, g_ring[ki].spawnTime, false, false, killingGrenade );
		StartViewer( vi, vi );
		TFKC_COUNT( start );
		ALERT( at_console, "TFKILLCAM start victim=%d killer=%d bot=%d weapon=%d window=%.1f t=%.2f\n", vi, ki, ( killer->pev->flags & FL_FAKECLIENT ) ? 1 : 0, weaponId, b.length(), now );
	}
	else if( f.enabled )
		ALERT( at_console, "TFKILLCAM skip-none why=%s\n", SkipName( why ));

	// TDM / FFA: the kill that reaches the limit is the final one
	if( f.enabled && f.multiplayer && killer && killer != victim && !npc && !bomb && history >= kMinWindow && !g_finalActive && g_pGameRules->Mode()->IsMatchWinningKill( killer ))
	{
		bool anyHuman = false;
		for( int i = 1; i <= gpGlobals->maxClients; i++ ) if( IsHuman( PlayerAt( i ))) anyHuman = true;
		if( anyHuman ) StartFinalFor( ki, vi, weaponId, now, true, killingGrenade );
	}
}

void OnGrenadeThrown( CBaseEntity *grenade, int weaponId )
{
	if( !grenade || !Mp() || !Enabled()) return;
	edict_t *e = grenade->edict();
	if( !e ) return;
	GrenadeRec r;
	r.key = g_nextGrenKey++; r.index = ENTINDEX( e ); r.serial = e->serialnumber; r.weaponId = weaponId; r.modelIndex = e->v.modelindex; r.sequence = e->v.sequence;
	r.alive = true;
	BrushSample s = MakeBrushSample( e, gpGlobals->time );
	s.flags = kBrushExists | kBrushVisible;
	r.s.push_back( s );
	if( (int)g_gren.size() >= kMaxGrenadeRecords ) g_gren.erase( g_gren.begin());
	g_gren.push_back( r );
}

void OnGrenadeEvent( CBaseEntity *grenade, GrenadeEventKind kind )
{
	if( !grenade || !Mp() || !Enabled()) return;
	GrenadeRec *r = FindGrenadeByEdict( grenade->edict());
	if( !r ) return;
	GrenadeEvent e = {};
	e.time = gpGlobals->time; e.kind = kind;
	e.origin[0] = grenade->pev->origin.x; e.origin[1] = grenade->pev->origin.y; e.origin[2] = grenade->pev->origin.z;
	r->ev.push_back( e );
	if( (int)r->ev.size() > kMaxGrenadeEvents ) r->ev.erase( r->ev.begin());
	if( kind == GrenadeEventKind::Explode )
	{
		BrushSample s = MakeBrushSample( grenade->edict(), gpGlobals->time );	// the blast centre; the grenade is gone from here on
		s.flags = kBrushExists;
		r->s.push_back( s );
	}
	ALERT( at_console, "TFKCGREN event key=%d kind=%d t=%.2f at=(%.0f %.0f %.0f)\n", r->key, (int)kind, e.time, e.origin[0], e.origin[1], e.origin[2] );
}

bool Holds( const CBasePlayer *pl )
{
	const int i = Idx( pl );
	return i > 0 && i < kMaxSlots && g_view[i].build >= 0;
}

static bool GateOnFor( int i )
{
	const Viewer &v = g_view[i];
	const bool live = v.build >= 0 && g_build[v.build].used;
	return GateOn( live && v.playing, v.skipped, g_grace[i].on, g_grace[i].until, gpGlobals->time );
}

// P15cc.2: the live entities are held back from a client from the start of his replay, not from his death (the death hold and the stream show the live game)
bool InKillcam( const edict_s *host )
{
	const int i = ENTINDEX( const_cast<edict_t *>( host ));
	if( i <= 0 || i >= kMaxSlots ) return false;
	const Viewer &v = g_view[i];
	return HidesLiveEntities( v.build >= 0 && g_build[v.build].used, v.build == 0, v.playing, v.skipped, g_grace[i].on, g_grace[i].until, gpGlobals->time );
}

// P15cc.2: what AddToFullPack decided for a player, while the client waits for his replay (the hold log; the test build's `hold` stage)
static unsigned g_noteSent[kMaxSlots], g_noteShadow[kMaxSlots], g_noteCulled[kMaxSlots];
static float g_nextHoldLog[kMaxSlots];
void NotePlayer( const edict_s *host, const edict_s *ent, PlayerNote what )
{
	const int hi = ENTINDEX( const_cast<edict_t *>( host )), ei = ENTINDEX( const_cast<edict_t *>( ent ));
	if( hi < 1 || hi >= kMaxSlots || ei < 1 || ei > 31 || ei == hi ) return;
	const Viewer &v = g_view[hi];
#ifdef TF_DEV_TESTS
	if( g_hold.active && hi == g_hold.victim && ei == g_hold.hidden && what == PlayerNote::Sent )
	{
		if( v.build < 0 ) g_hold.hiddenSentAlive++;
		else { if( g_hold.hiddenFirst < 0.0f ) g_hold.hiddenFirst = gpGlobals->time; g_hold.hiddenLast = gpGlobals->time; }
	}
#endif
	if( v.build < 0 || v.playing ) return;
	unsigned *mask = what == PlayerNote::Sent ? g_noteSent : what == PlayerNote::ShadowOnly ? g_noteShadow : g_noteCulled;
	mask[hi] |= 1u << ei;
#ifdef TF_DEV_TESTS
	if( g_hold.active && hi == g_hold.victim )
	{
		if( ei == g_hold.bot ) { if( what == PlayerNote::Sent ) g_hold.botSent++; else g_hold.botCulled++; }
		if( ei == g_hold.hidden ) { if( what == PlayerNote::Sent ) g_hold.hiddenSent++; else if( what == PlayerNote::ShadowOnly ) g_hold.hiddenShadow++; }
	}
#endif
}
static std::string PlayerList( unsigned mask )
{
	std::string s;
	for( int i = 1; i < 32; i++ ) if( mask & ( 1u << i )) { if( !s.empty()) s += ","; s += std::to_string( i ); }
	return s.empty() ? "-" : s;
}

bool Watching( const edict_s *host )
{
	const int i = ENTINDEX( const_cast<edict_t *>( host ));
	return i >= 1 && i < kMaxSlots && GateOnFor( i );
}

int WatcherEdicts( edict_s **out, int cap )
{
	int n = 0;
	for( int i = 1; i < kMaxSlots && i <= gpGlobals->maxClients && n < cap; i++ )
	{
		if( !GateOnFor( i )) continue;
		edict_t *e = INDEXENT( i );
		if( e && !e->free ) out[n++] = e;
	}
	return n;
}

void ClientOver( CBasePlayer *pl )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	ALERT( at_console, "TFKILLCAM client over viewer=%d grace=%d grace-left=%.2f\n", i, g_grace[i].on ? 1 : 0, g_grace[i].until - gpGlobals->time );
	if( !g_grace[i].on ) return;
	g_grace[i].on = false;
}

void OnBrushSound( const edict_s *ent, int chan, const char *sample, float vol, float attn, int flags )
{
	if( !ent || !sample || ( flags & kSndStop )) return;
	const int i = ENTINDEX( const_cast<edict_t *>( ent ));
	if( i <= gpGlobals->maxClients || i >= (int)g_brushOf.size() || g_brushOf[i] < 0 ) return;
	BrushRec &r = g_brush[g_brushOf[i]];
	if( !r.alive || !BrushSoundReplayable( sample )) return;
	BrushSound s;
	s.time = gpGlobals->time; s.channel = (unsigned char)chan;
	s.volume = (unsigned char)( vol < 0.0f ? 0 : ( vol > 1.0f ? 255 : (int)( vol * 255.0f )));
	s.attenuation = (unsigned char)( attn < 0.0f ? 0 : ( attn > 3.9f ? 249 : (int)( attn * 64.0f )));
	s.name = sample;
	r.snd.push_back( s );
	if( (int)r.snd.size() > kMaxBrushSounds ) r.snd.erase( r.snd.begin());
}

bool CameraOrigin( const edict_s *host, Vector &out )
{
	const int i = ENTINDEX( const_cast<edict_t *>( host ));
	if( i < 1 || i >= kMaxSlots || g_view[i].build < 0 ) return false;
	const Viewer &v = g_view[i];
	const Build &b = g_build[v.build];
	if( !b.used || b.killerTrack.empty()) return false;
	if( !v.playing || v.skipped ) return false;
	Sample s;
	if( !SampleAt( b.killerTrack, b.from + ( gpGlobals->time - v.playStart ), s ))
		s = b.killerTrack.front();
	out = Vector( s.origin[0], s.origin[1], s.origin[2] + s.viewHeight );
	return true;
}

void OnButtons( CBasePlayer *pl )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	Viewer &v = g_view[i];
	if( v.build < 0 || !v.playing || v.skipped ) return;
	if( !( pl->m_afButtonPressed & IN_JUMP )) return;
	if( v.build == 0 )
	{
		v.skipped = true;
		BeginGrace( i );	// P15ca.18.4
		ALERT( at_console, "TFKILLCAM final stop viewer=%d why=skip\n", i );
		SendStop( pl, 1 );
	}
	else
		StopViewer( i, "skip", true );
}

void ClientReady( CBasePlayer *pl )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	if( g_view[i].build >= 0 ) g_view[i].ready = true;
}

void Stop( CBasePlayer *pl, const char *why )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots ) return;
	StopViewer( i, why, true );
	DropFinalIfUnused();
}

float EndTime( const CBasePlayer *pl )
{
	const int i = Idx( pl );
	if( i < 1 || i >= kMaxSlots || g_view[i].build < 0 ) return 0.0f;
	if( g_view[i].build == 0 ) return g_finalEnd;
	return g_view[i].playing ? g_view[i].endAt : g_build[g_view[i].build].killTime + kDeathHold + g_build[g_view[i].build].length();
}

bool IsFinalViewer( const CBasePlayer *pl )
{
	const int i = Idx( pl );
	return i > 0 && i < kMaxSlots && g_view[i].build == 0;
}

float FinalHoldUntil( void ) { return g_finalHold; }

bool FreezesPlayers( void ) { return g_finalActive && gpGlobals->time < g_finalEnd; }

void OnRoundEnd( int roundEndWhy, float now )
{
	g_finalHold = 0.0f;
	g_finalEnd = 0.0f;
	g_finalActive = false;
	if( !Enabled() || !Mp())
		return;
	bool anyHuman = false;
	for( int i = 1; i <= gpGlobals->maxClients; i++ ) if( IsHuman( PlayerAt( i ))) anyHuman = true;
	FinalFacts f = {};
	f.enabled = true; f.multiplayer = true; f.anyHuman = anyHuman;
	f.roundEndWhy = roundEndWhy;
	f.killerIsPlayer = g_last.valid && g_last.killerIsPlayer; f.killerIsVictim = g_last.killerIsVictim; f.killerIsNpc = g_last.killerIsNpc; f.inflictorIsBomb = g_last.bomb;
	f.victimWasLastOrVip = g_last.valid;
	f.lastKillAge = g_last.valid ? now - g_last.time : 999.0f;
	f.killerHistory = g_last.history;
	const FinalKind kind = FinalEligible( f );
	if( kind != FinalKind::Round )
	{
		const char *why = !g_last.valid ? "no-kill" : g_last.killerIsVictim ? "suicide" : g_last.killerIsNpc ? "npc" : g_last.bomb ? "bomb" : !g_last.killerIsPlayer ? "world" : "other";
		TFKC_COUNT( finalNone );
		ALERT( at_console, "TFKILLCAM final-none why=%s\n", ( roundEndWhy == 0 || FinalEligible( f ) == FinalKind::None ) ? why : "other" );
		return;
	}
	StartFinalFor( g_last.killer, g_last.victim, g_last.weaponId, g_last.time, false, g_last.grenadeKey );
}

void Frame( void )
{
	g_frame++;
	g_tracesThisFrame = 0;
	const float now = gpGlobals->time;
#ifdef TF_DEV_TESTS
	if( g_scene.valid )
	{
		CBasePlayer *sb = PlayerAt( g_scene.bot ), *sh = PlayerAt( g_scene.human );
		if( now > g_scene.until || !sb || !sb->IsAlive()) g_scene.valid = false;
		else
		{
			UTIL_SetOrigin( sb, g_scene.botPos );
			sb->pev->velocity = Vector( 0, 0, 0 );
			sb->pev->angles = sb->pev->v_angle = Vector( 0, g_scene.yaw, 0 );
			sb->pev->fixangle = 1;
			if( sh && sh->IsAlive())
			{
				UTIL_SetOrigin( sh, g_scene.humanPos );
				sh->pev->velocity = Vector( 0, 0, 0 );
				sh->pev->angles = sh->pev->v_angle = Vector( 0, g_scene.yaw + 180.0f, 0 );
				sh->pev->fixangle = 1;
			}
		}
	}
	if( g_fspec.pending )
	{
		CBasePlayer *fk = PlayerAt( g_fspec.killer ), *fv = PlayerAt( g_fspec.victim );
		if( !fk || !fv || !fk->IsAlive() || !fv->IsAlive()) g_fspec.pending = false;
		else if( now >= g_fspec.killAt )
		{
			g_fspec.pending = false;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = PlayerAt( i );
				if( p && p != fv && p != fk && p->IsAlive()) Kill( fk, p );
			}
			ALERT( at_console, "TFKCSPEC kill human=%d victim=%d killer=%d t=%.2f\n", g_fspec.human, g_fspec.victim, g_fspec.killer, now );
			Kill( fk, fv );
		}
	}
#endif
	for( int i = 1; i < kMaxSlots && i <= gpGlobals->maxClients; i++ )	// P15cc.2: the hold log, 4 times a second per waiting victim
	{
		const Viewer &v = g_view[i];
		if( v.build < 0 || v.playing || !Enabled()) { g_nextHoldLog[i] = 0.0f; g_noteSent[i] = g_noteShadow[i] = g_noteCulled[i] = 0; continue; }
		if( now < g_nextHoldLog[i] ) continue;
		g_nextHoldLog[i] = now + 0.25f;
		ALERT( at_console, "TFKILLCAM hold-live victim=%d t=%.2f sent=%s shadow=%s culled=%s\n", i, now, PlayerList( g_noteSent[i] ).c_str(), PlayerList( g_noteShadow[i] ).c_str(), PlayerList( g_noteCulled[i] ).c_str());
		g_noteSent[i] = g_noteShadow[i] = g_noteCulled[i] = 0;
	}
#ifdef TF_DEV_TESTS
	if( g_hold.active )
	{
		const edict_t *he = INDEXENT( g_hold.victim );
		const Viewer &v = g_view[g_hold.victim];
		if( he && v.build >= 0 )
		{
			g_hold.frames++;
			const bool hides = InKillcam( he );
			if( !v.playing && hides ) g_hold.earlyHide = true;
			if( g_hold.shots && now >= g_hold.nextShot && ( !v.playing || now < v.playStart + 0.5f ) && g_hold.shotCount < 40 )	// evidence: the host's own screenshot every 0.25 s of server time, from the kill to just after the play start
			{
				g_hold.nextShot = now + 0.25f; g_hold.shotCount++;
				CLIENT_COMMAND( const_cast<edict_t *>( he ), "screenshot\n" );
				ALERT( at_console, "TFKILLCAMTEST hold shot=%d t=%.2f playing=%d\n", g_hold.shotCount, now, v.playing ? 1 : 0 );
			}
			if( v.playing ) { g_hold.played = true; if( !v.skipped && !hides ) g_hold.lateOpen = true; }
		}
	}
	if( g_scene.valid && g_scene.hidden )
	{
		CBasePlayer *hb = PlayerAt( g_scene.hidden );
		if( hb && hb->IsAlive()) { UTIL_SetOrigin( hb, g_scene.hiddenPos ); hb->pev->velocity = Vector( 0, 0, 0 ); hb->pev->takedamage = DAMAGE_NO; }
	}
#endif
	if( now >= g_nextRecord )
	{
		g_nextRecord = now + 1.0f / kRecordHz;
		for( int i = 1; i <= gpGlobals->maxClients && i < kMaxSlots; i++ )
		{
			CBasePlayer *p = PlayerAt( i );
			if( p && Connected( p ) && p->pev->modelindex ) Record( p, i, now );
		}
		if( Mp()) { RecordBrushes( now ); RecordGrenades( now ); RecordNpcs( now ); }	// P15ca.18.4: the killcam exists only in multiplayer
	}

#ifdef TF_DEV_TESTS
	if( g_sound.active )
	{
		CBasePlayer *hp = PlayerAt( g_sound.human ), *bp = PlayerAt( g_sound.bot ), *fp = PlayerAt( g_sound.farIdx );
		if( now >= g_sound.until || !hp || !bp || !fp ) g_sound.active = false;
		else if( now >= g_sound.nextShot )
		{
			g_sound.nextShot = now + 0.2f;
			CBasePlayer *who[3] = { hp, bp, fp };
			for( int k = 0; k < 3; k++ )
			{
				OnShot( who[k], who[k]->m_pActiveItem ? who[k]->m_pActiveItem->iWeaponID() : 0 );
				g_sound.shots[k]++;
			}
		}
	}
	if( g_gt.active )
		{
			CBasePlayer *kb = PlayerAt( g_gt.bot ), *hb = PlayerAt( g_gt.human );
			if( !kb || !hb || !kb->IsAlive() || !hb->IsAlive()) g_gt.active = false;
			else
			{
				if( !g_gt.thrown && now >= g_gt.throwAt )
				{
					g_gt.thrown = true;
					const tf_grenade::Def *def = tf_grenade::DefFor( g_gt.flash ? WEAPON_FLASHBANG : WEAPON_M61 );
					UTIL_MakeVectors( Vector( 0, g_scene.yaw, 0 ));
					const Vector fwd = gpGlobals->v_forward, right = gpGlobals->v_right;
					const Vector start = kb->pev->origin + Vector( 0, 0, 17 ) + fwd * 16.0f;
					const float T = 0.9f;
					const Vector target = hb->pev->origin - Vector( 0, 0, 30 );
					const Vector vel = ( target - start ) * ( 1.0f / T ) + Vector( 0, 0, 0.5f * tf_grenade::kRealGravity * T );
					if( def ) CPlayerGrenade::Throw( kb, *def, start, vel, g_gt.fuse, "tf_test_killcam grenade" );
					if( g_gt.extra && def )
					{
						const tf_grenade::Def *d2 = tf_grenade::DefFor( g_gt.flash ? WEAPON_M61 : WEAPON_FLASHBANG );
						if( d2 ) CPlayerGrenade::Throw( kb, *d2, start + right * 40.0f + fwd * 20.0f, fwd * 150.0f + Vector( 0, 0, 120 ), g_gt.fuse + 0.2f, "tf_test_killcam grenade (visible)" );
						if( d2 ) CPlayerGrenade::Throw( kb, *d2, kb->pev->origin - fwd * 150.0f + Vector( 0, 0, 20 ), -fwd * 80.0f + Vector( 0, 0, 100 ), g_gt.fuse + 0.2f, "tf_test_killcam grenade (behind)" );
					}
					if( g_gt.wholeTeam )
						for( int i = 1; i <= gpGlobals->maxClients; i++ )
						{
							CBasePlayer *p = PlayerAt( i );
							if( p && p != hb && p != kb && p->IsAlive() && !tf_teams::SameTeam( p->m_tfTeam, kb->m_tfTeam )) Kill( kb, p );
						}
					ALERT( at_console, "TFKCGRENTEST thrown weapon=%d fuse=%.2f extra=%d away=%d t=%.2f\n", def ? def->weaponId : 0, g_gt.fuse, g_gt.extra ? 1 : 0, g_gt.away ? 1 : 0, now );
				}
				if( g_gt.thrown && g_gt.away )
				{
					const float el = now - g_gt.throwAt;
					const bool back = el >= 0.25f && el < 0.95f;	// the killer looks away while the grenade flies and bounces, then back
					if( back != g_gt.back ) { g_gt.back = back; g_scene.yaw += 180.0f; }
				}
				if( g_gt.thrown && !g_gt.armed && now >= g_gt.throwAt + g_gt.fuse - 0.05f )
				{
					g_gt.armed = true;
					hb->pev->takedamage = DAMAGE_AIM; hb->pev->flags &= ~FL_GODMODE; hb->pev->health = 1.0f;
				}
				if( g_gt.armed && now >= g_gt.throwAt + g_gt.fuse + 1.0f ) g_gt.active = false;
			}
		}
	if( g_scoped.active )
	{
		CBasePlayer *kb = PlayerAt( g_scoped.bot ), *hb = PlayerAt( g_scoped.human );
		if( !kb || !hb || !kb->IsAlive() || !hb->IsAlive()) g_scoped.active = false;
		else
		{
			const float el = now - g_scoped.start;
			if( !kb->m_pActiveItem || kb->m_pActiveItem->iWeaponID() != WEAPON_AWP ) kb->SelectItem( "weapon_awp", tf_weapon_switch::How::Instant );
			const bool zoom = g_scoped.toggle ? ( ( el >= 1.0f && el < 2.0f ) || el >= 3.0f ) : el >= 1.0f;
			const float fov = zoom ? 40.0f : 0.0f;
			{ static float lastLog = 0.0f; if( now - lastLog > 0.5f ) { lastLog = now; ALERT( at_console, "TFKCSCOPED bot weapon=%d fov=%.0f want=%.0f t=%.2f\n", kb->m_pActiveItem ? kb->m_pActiveItem->iWeaponID() : -1, kb->pev->fov, fov, el ); } }
			if( kb->m_pActiveItem && kb->m_pActiveItem->iWeaponID() == WEAPON_AWP ) { kb->pev->fov = fov; kb->m_iFOV = (int)fov; }
			if( el >= ( g_scoped.toggle ? 4.0f : 2.5f ))
			{
				g_scoped.active = false;
				hb->pev->takedamage = DAMAGE_AIM;
				hb->pev->flags &= ~FL_GODMODE;
				hb->m_LastHitGroup = 2; hb->m_iTfDamageHitgroup = 2;
				if( g_scoped.wholeTeam )	// `scoped final`: every other living enemy of the bot first, the human last, so the round ends on his kill (the final killcam)
					for( int i = 1; i <= gpGlobals->maxClients; i++ )
					{
						CBasePlayer *p = PlayerAt( i );
						if( p && p != hb && p != kb && p->IsAlive() && !tf_teams::SameTeam( p->m_tfTeam, kb->m_tfTeam )) Kill( kb, p );
					}
				hb->TakeDamage( kb->pev, kb->pev, 1000.0f, DMG_BULLET );
				g_scoped.killed = true;
			}
		}
	}
	if( g_burst.active )
	{
		CBasePlayer *kb = PlayerAt( g_burst.killer ), *vb = PlayerAt( g_burst.victim );
		if( !kb || !vb || !kb->IsAlive() || !vb->IsAlive()) g_burst.active = false;
		else if( now >= g_burst.until )
		{
			g_burst.active = false;
			vb->pev->takedamage = DAMAGE_AIM;	// P15ca.18: `near` made him immune until this staged kill
			vb->pev->flags &= ~FL_GODMODE;
			vb->m_LastHitGroup = 2; vb->m_iTfDamageHitgroup = 2;
			vb->TakeDamage( kb->pev, kb->pev, 1000.0f, DMG_BULLET );
		}
		else if( now >= g_burst.nextShot )
		{
			g_burst.nextShot = now + 0.18f;
			OnShot( kb, kb->m_pActiveItem ? kb->m_pActiveItem->iWeaponID() : 0 );
		}
	}
#endif

#ifdef TF_DEV_TESTS
	if( g_live.active )
	{
		CBasePlayer *b = PlayerAt( g_live.bot ), *h = PlayerAt( g_live.human );
		edict_t *he = h ? h->edict() : nullptr;
		const bool watching = he && Watching( he );
		if( !b || !b->IsAlive() || now >= g_live.until ) { ALERT( at_console, "TFKCLIVE end shots=%d shotsWhileWatching=%d\n", g_live.shots, g_live.shotsWatched ); g_live.active = false; }
		else if( now >= g_live.nextShot && ( watching || g_live.always ))
		{
			g_live.nextShot = now + 0.15f;
			UTIL_SetOrigin( b, g_live.at );
			b->pev->angles = b->pev->v_angle = Vector( 0, g_live.yaw, 0 );
			b->pev->fixangle = 1;
			CBasePlayerWeapon *w = b->m_pActiveItem ? dynamic_cast<CBasePlayerWeapon *>( b->m_pActiveItem ) : nullptr;
			CBaseWeaponContext *mc = w ? w->m_pWeaponContext.get() : nullptr;
			if( mc )
			{
				if( mc->m_iClip < 5 ) mc->m_iClip = 30;
				mc->m_flNextPrimaryAttack = 0.0f;
				mc->PrimaryAttack();
				g_live.shots++;
				if( watching ) g_live.shotsWatched++;
				// the live world also makes server sounds and temp entities at that spot: a step sound, sparks to the PVS, an explosion to everybody
				EMIT_SOUND( b->edict(), CHAN_BODY, "player/pl_step1.wav", 1.0f, ATTN_NORM );
				MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, g_live.at );
					WRITE_BYTE( TE_SPARKS ); WRITE_COORD( g_live.at.x ); WRITE_COORD( g_live.at.y ); WRITE_COORD( g_live.at.z );
				MESSAGE_END();
				if( g_live.shots % 5 == 1 )
				{
					MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
						WRITE_BYTE( TE_EXPLOSION ); WRITE_COORD( g_live.at.x ); WRITE_COORD( g_live.at.y ); WRITE_COORD( g_live.at.z + 20.0f );
						WRITE_SHORT( g_sModelIndexFireball ); WRITE_BYTE( 20 ); WRITE_BYTE( 15 ); WRITE_BYTE( TE_EXPLFLAG_NONE );
					MESSAGE_END();
				}
				ALERT( at_console, "TFKCLIVE shot %d watching=%d bot=%d at=(%.0f %.0f %.0f) t=%.2f\n", g_live.shots, watching ? 1 : 0, g_live.bot, g_live.at.x, g_live.at.y, g_live.at.z, now );
			}
		}
	}
#endif

#ifdef TF_DEV_TESTS
	for( size_t k = 0; k < g_delayed.size(); )
		if( now >= g_delayed[k].at )
		{
			const std::string c = g_delayed[k].cmd;
			g_delayed.erase( g_delayed.begin() + k );
			ALERT( at_console, "TFKILLCAMTEST later runs t=%.2f: %s\n", now, c.c_str());
			RunDelayed( c );
		}
		else k++;
#endif

	// builds start at kill time + kAfter (the after part is recorded by then)
	for( int bi = 0; bi <= kMaxSlots; bi++ )
	{
		Build &b = g_build[bi];
		if( !b.used || b.built ) continue;
		if( now < b.killTime + kAfter ) continue;
		Advance( b, bi );
	}

	for( int i = 1; i < kMaxSlots; i++ )
	{
		Viewer &v = g_view[i];
		if( v.build < 0 ) continue;
		CBasePlayer *p = PlayerAt( i );
		if( !p || !Connected( p ))
		{
			StopViewer( i, "disconnect", false );
			continue;
		}
		Build &b = g_build[v.build];
		if( !b.used ) { v = Viewer(); continue; }
		const bool final = v.build == 0;
		if( p->pev->flags & FL_FAKECLIENT ) { StopViewer( i, "end", false ); continue; }
		if( !b.built ) continue;
		// P15cf.7 (D7.8): the stream is the watcher's team view, fixed when its first chunk goes out
		if( v.next == 0 )
		{
			v.view = tf_killcam::WatcherView( (int)p->m_tfTeam );	// P15cu.2: the Rebel view is also the Teammate ghost view; a watcher with no team gets the Everyone hostage view
			ALERT( at_console, "TFKILLCAM npc-view viewer=%d view=%s\n", i, tf_killcam::NpcViewName( v.view ));
		}
		const std::vector<std::vector<unsigned char>> &chunks = v.view == tf_killcam::NpcView::Rebels ? b.chunksTeam : v.view == tf_killcam::NpcView::Everyone ? b.chunksAll : b.chunks;
		for( int c = 0; c < kMaxChunksPerFrame && v.next < (int)chunks.size(); c++ )
		{
			SendBytes( p, &chunks[v.next][0], (int)chunks[v.next].size());
			v.next++;
		}
		const bool streamDone = v.next >= (int)chunks.size();
		for( int c = 0; streamDone && c < kMaxChunksPerFrame && v.nextLate < (int)b.late.size(); c++ )	// P15ca.18.4: brush entities that changed after the build
		{
			SendBytes( p, &b.late[v.nextLate][0], (int)b.late[v.nextLate].size());
			v.nextLate++;
		}
		if( streamDone && v.readyBy == 0.0f ) v.readyBy = now + 0.5f;
		const float playAt = b.killTime + ( final ? kFinalDelay : kDeathHold );
		if( !v.playing && streamDone && now >= playAt && ( v.ready || now >= v.readyBy ))
		{
			v.playing = true;
			v.playStart = now;
			v.endAt = final ? g_finalEnd : now + b.length();
			const float remaining = std::min( b.length(), v.endAt - now );
			if( remaining <= 0.05f ) { StopViewer( i, "end", true ); continue; }
			SendPlay( p, remaining, final );
			ClientPrint( p->pev, HUD_PRINTCENTER, " " );	// a clean replay: any centre text goes
			if( final ) TFKC_COUNT( finalPlay ); else TFKC_COUNT( play );
			ALERT( at_console, final ? "TFKILLCAM final play viewer=%d t=%.2f\n" : "TFKILLCAM play victim=%d t=%.2f\n", i, now );
		}
		if( v.playing && now >= v.endAt )
		{
			if( final ) { if( !v.skipped ) { ALERT( at_console, "TFKILLCAM final stop viewer=%d why=end\n", i ); SendStop( p, 0 ); BeginGrace( i ); } v.skipped = true; }
			else StopViewer( i, "end", true );
		}
	}

	for( int i = 1; i < kMaxSlots; i++ )
		if( g_grace[i].on && now >= g_grace[i].until )
		{
			g_grace[i].on = false;
			ALERT( at_console, "TFKILLCAM grace timeout viewer=%d (the client never said its replay ended)\n", i );
		}
	tf_killcam_gate::Frame();	// P15ca.18.3: voice and the summary line

	if( g_finalActive && now >= g_finalEnd )
	{
		bool any = false;
		for( int i = 1; i < kMaxSlots; i++ ) if( g_view[i].build == 0 ) { g_view[i] = Viewer(); any = true; }
		(void)any;
		BuildReset( g_build[0] );
		g_finalActive = false;
		ALERT( at_console, "TFKILLCAM final end hold=%.1f\n", g_finalHold - now );
	}
}

#ifdef TF_DEV_TESTS
namespace
{
CBasePlayer *FirstHuman( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ ) { CBasePlayer *p = PlayerAt( i ); if( IsHuman( p ) && p->IsAlive()) return p; }
	return nullptr;
}
CBasePlayer *EnemyBot( CBasePlayer *of )
{
	CBasePlayer *any = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || p == of || !( p->pev->flags & FL_FAKECLIENT ) || !p->IsAlive()) continue;
		if( !of || !tf_teams::SameTeam( p->m_tfTeam, of->m_tfTeam )) return p;
		if( !any ) any = p;
	}
	return any;
}
// the arguments of tf_test_killcam: the console's, or the tokens of a delayed stage (`later`): the engine's command buffer would run it only after the rest of an evidence run's cfg file
std::vector<std::string> g_argv;
bool g_argvOverride = false;
int ArgC( void ) { return g_argvOverride ? (int)g_argv.size() : CMD_ARGC(); }
const char *ArgV( int i ) { return g_argvOverride ? ( i < (int)g_argv.size() ? g_argv[i].c_str() : "" ) : CMD_ARGV( i ); }
void Cmd_Test_f( void );
void RunDelayed( const std::string &cmd )
{
	g_argv.clear();
	g_argv.push_back( "tf_test_killcam" );
	size_t p = 0;
	while( p < cmd.size())
	{
		const size_t e = cmd.find( ' ', p );
		g_argv.push_back( cmd.substr( p, e == std::string::npos ? std::string::npos : e - p ));
		if( e == std::string::npos ) break;
		p = e + 1;
	}
	g_argvOverride = true;
	Cmd_Test_f();
	g_argvOverride = false;
}
// a brush entity by edict index, by targetname, or by class name (the first tracked one alive)
edict_t *ResolveBrush( const char *arg )
{
	if( !arg || !arg[0] ) return nullptr;
	if( arg[0] >= '0' && arg[0] <= '9' ) return INDEXENT( atoi( arg ));
	edict_t *e = FIND_ENTITY_BY_TARGETNAME( nullptr, arg );
	if( e && !FNullEnt( e )) return e;
	for( const BrushRec &r : g_brush )
	{
		edict_t *x = INDEXENT( r.index );
		if( r.alive && x && !x->free && !strcmp( STRING( x->v.classname ), arg )) return x;
	}
	return nullptr;
}
void Kill( CBasePlayer *killer, CBasePlayer *victim )
{
	victim->pev->takedamage = DAMAGE_AIM;
	victim->pev->flags &= ~FL_GODMODE;	// an evidence run keeps the host alive with `god` until the staged kill
	victim->m_LastHitGroup = HITGROUP_CHEST;
	victim->m_iTfDamageHitgroup = HITGROUP_CHEST;
	victim->TakeDamage( killer->pev, killer->pev, 1000.0f, DMG_BULLET );
}
void Cmd_Test_f( void )
{
	const char *stage = ArgC() > 1 ? ArgV( 1 ) : "";
	bool ok = true;
	const char *what = "";
	if( !strcmp( stage, "kill" ))
	{
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = g_scene.valid ? PlayerAt( g_scene.bot ) : EnemyBot( h );
		if( b && !b->IsAlive()) b = EnemyBot( h );
		if( !h || !b ) { ok = false; what = "needs an alive human and an alive bot"; }
		else
		{
			g_cnt = Counters();
			if( ArgC() > 2 && !strcmp( ArgV( 2 ), "burst" ))
			{
				g_burst.active = true; g_burst.killer = Idx( b ); g_burst.victim = Idx( h ); g_burst.until = gpGlobals->time + 2.5f; g_burst.nextShot = 0.0f;
			}
			else
				Kill( b, h );
		}
	}
	else if( !strcmp( stage, "grenade" ))
	{
		// tf_test_killcam grenade [flash] [away] [extra] [long] [final]: the enemy bot throws a grenade at the host's feet from 300 u and kills him with it (see GrenTest)
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		bool placed = false;
		if( !h || !b ) { ok = false; what = "needs an alive human and an alive bot"; }
		else
		{
			for( int k = 0; k < 16 && !placed; k++ )
			{
				const float yaw = k * 22.5f;
				const Vector d( cosf( yaw * 3.14159265f / 180.0f ), sinf( yaw * 3.14159265f / 180.0f ), 0 );
				const Vector hp = h->pev->origin, bp = hp + d * 300.0f;
				TraceResult tr;
				UTIL_TraceHull( bp, bp, ignore_monsters, human_hull, nullptr, &tr );
				if( tr.fStartSolid || tr.fAllSolid ) continue;
				UTIL_TraceLine( hp + Vector( 0, 0, 17 ), bp + Vector( 0, 0, 17 ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction < 0.99f ) continue;
				UTIL_TraceLine( hp + Vector( 0, 0, 17 ), hp + Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );	// room for the arc
				if( tr.flFraction < 0.99f ) continue;
				g_cnt = Counters();
				g_gt = GrenTest(); g_gtally = GrenTally();
				g_gt.active = g_gt.requested = true; g_gt.bot = Idx( b ); g_gt.human = Idx( h );
				for( int a = 2; a < ArgC(); a++ )
				{
					if( !strcmp( ArgV( a ), "flash" )) g_gt.flash = true;
					if( !strcmp( ArgV( a ), "away" )) g_gt.away = true;
					if( !strcmp( ArgV( a ), "extra" )) g_gt.extra = true;
					if( !strcmp( ArgV( a ), "long" )) g_gt.lng = true;
					if( !strcmp( ArgV( a ), "final" )) g_gt.wholeTeam = true;
				}
				g_gt.fuse = g_gt.lng ? 5.5f : 1.4f;
				g_gt.throwAt = gpGlobals->time + 1.5f;
				UTIL_SetOrigin( b, bp );
				b->pev->velocity = h->pev->velocity = Vector( 0, 0, 0 );
				b->pev->angles = b->pev->v_angle = Vector( 0, yaw + 180.0f, 0 ); b->pev->fixangle = 1;
				h->pev->angles = h->pev->v_angle = Vector( 0, yaw, 0 ); h->pev->fixangle = 1;
				b->pev->flags |= FL_GODMODE; h->pev->flags |= FL_GODMODE;
				b->pev->takedamage = DAMAGE_NO; h->pev->takedamage = DAMAGE_NO;
				b->RemoveAllItems( FALSE );	// only the knife: the grenade must be what kills the host, not the bot's rifle in the 0.1 s before the blast
				b->GiveNamedItem( "weapon_knife" );
				g_scene.valid = true; g_scene.bot = Idx( b ); g_scene.human = Idx( h ); g_scene.botPos = bp; g_scene.humanPos = hp; g_scene.yaw = yaw + 180.0f; g_scene.until = gpGlobals->time + 20.0f;
				g_scene.hidden = 0;
				ALERT( at_console, "TFKCGRENTEST staged bot=%d human=%d yaw=%.1f flash=%d away=%d extra=%d long=%d final=%d t=%.2f\n", g_gt.bot, g_gt.human, yaw, g_gt.flash ? 1 : 0, g_gt.away ? 1 : 0, g_gt.extra ? 1 : 0, g_gt.lng ? 1 : 0, g_gt.wholeTeam ? 1 : 0, gpGlobals->time );
				placed = true;
			}
			if( !placed ) { ok = false; what = "no clear place 300 u from the human"; }
		}
	}
	else if( !strcmp( stage, "hostages" ))
	{
		// P15cq.8: tf_test_killcam hostages [follow] [die] [hide]: the enemy bot stands 340 u from the human and sees him; two hostages stand about 4 m from him, between the two and to the sides (in the bot's view)
		// and, with `follow`, are called by him (the first walks to him and may be rescued; the second stays); `die`: the second one is shot dead 2.5 s later; `hide`: the third (when the map has one) stands where the bot cannot see it. `kill` (or `final`, the round-ending kill) then ends the human;
		// `check` asserts the hostage tally of the build (sent the visible ones, hid the hidden one)
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		CBaseEntity *hs[tf_hostage_server::kMaxRecords];
		const int hostages = tf_hostage_server::HostageEntities( hs, tf_hostage_server::kMaxRecords );
		bool placed = false;
		if( !h || !b ) { ok = false; what = "needs an alive human and an alive bot"; }
		else if( hostages < 2 ) { ok = false; what = "needs two living hostages (a hostage rescue round on a cs_ map)"; }
		else
		{
			bool hide = false, follow = false, die = false, led = false, ledRebel = false, hurt = false, stop = false;
			int fails[4] = { 0, 0, 0, 0 };
			for( int a = 2; a < ArgC(); a++ ) { if( !strcmp( ArgV( a ), "hide" )) hide = true; if( !strcmp( ArgV( a ), "follow" )) follow = true; if( !strcmp( ArgV( a ), "die" )) die = true; if( !strcmp( ArgV( a ), "led" )) led = true; if( !strcmp( ArgV( a ), "ledrebel" )) ledRebel = true; if( !strcmp( ArgV( a ), "hurt" )) hurt = true; if( !strcmp( ArgV( a ), "stop" )) stop = true; }
			// the human's own spot first, then the spot of each hostage (a hostage stands in an open room; the human is moved there)
			for( int k = 0; k < 16 * ( 1 + hostages ) && !placed; k++ )
			{
				const float yaw = ( k % 16 ) * 22.5f, rad = yaw * 3.14159265f / 180.0f;
				const Vector d( cosf( rad ), sinf( rad ), 0 ), right( sinf( rad ), -cosf( rad ), 0 );
				const int anchor = k / 16;
				const Vector hp = anchor == 0 ? h->pev->origin : hs[anchor - 1]->pev->origin, bp = hp + d * 340.0f;
				const Vector hostagePos[2] = { hp + d * 130.0f + right * 60.0f, hp + d * 120.0f - right * 60.0f };
				TraceResult tr;
				UTIL_TraceHull( bp, bp, ignore_monsters, human_hull, nullptr, &tr );
				if( tr.fStartSolid || tr.fAllSolid ) { fails[0]++; continue; }
				bool clear = true;
				for( int q = 0; q < 2 && clear; q++ )
				{
					UTIL_TraceHull( hostagePos[q], hostagePos[q], ignore_monsters, human_hull, nullptr, &tr );
					if( tr.fStartSolid || tr.fAllSolid ) { clear = false; fails[1]++; }
					UTIL_TraceLine( bp + Vector( 0, 0, 17 ), hostagePos[q] + Vector( 0, 0, 10 ), ignore_monsters, nullptr, &tr );
					if( tr.flFraction < 0.99f ) { clear = false; fails[2]++; }
				}
				UTIL_TraceLine( hp + Vector( 0, 0, 17 ), bp + Vector( 0, 0, 17 ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction < 0.99f ) fails[3]++;
				if( !clear || tr.flFraction < 0.99f ) continue;
				g_cnt = Counters();
				g_gt = GrenTest(); g_gtally = GrenTally(); g_ntally = NpcTally(); g_npcTest = NpcTest();
				g_npcTest.requested = true; g_npcTest.bot = Idx( b ); g_npcTest.hide = hide; g_npcTest.follow = follow; g_npcTest.die = die; g_npcTest.led = led; g_npcTest.ledRebel = ledRebel; g_npcTest.hurt = hurt; g_npcTest.stop = stop;
				b->pev->velocity = h->pev->velocity = Vector( 0, 0, 0 );
				UTIL_SetOrigin( b, bp );
				b->pev->angles = b->pev->v_angle = Vector( 0, yaw + 180.0f, 0 ); b->pev->fixangle = 1;
				h->pev->angles = h->pev->v_angle = Vector( 0, yaw, 0 ); h->pev->fixangle = 1;
				b->pev->flags |= FL_GODMODE; h->pev->flags |= FL_GODMODE;
				b->pev->takedamage = DAMAGE_NO; h->pev->takedamage = DAMAGE_NO;
				g_scene.valid = true; g_scene.bot = Idx( b ); g_scene.human = Idx( h ); g_scene.botPos = bp; g_scene.humanPos = hp; g_scene.yaw = yaw + 180.0f; g_scene.until = gpGlobals->time + 30.0f; g_scene.hidden = 0;
				for( int i = 1; i <= gpGlobals->maxClients; i++ )	// every bot waits: the stage owns the scene (no Rebel bot leads or shoots the hostages)
					if( CTfBot *tb = tf_bot_manager::Find( i )) { tb->SetPaused( true ); tb->SetStand( true ); }
				for( int q = 0; q < 2; q++ )
				{
					CNpcHostage *hn = dynamic_cast<CNpcHostage *>( hs[q] );
					if( !hn ) continue;
					if( q == 1 ) g_npcTest.dieIdx = hn->entindex(); else g_npcTest.otherIdx = hn->entindex();
					hn->pev->flags |= FL_GODMODE; hn->pev->takedamage = DAMAGE_NO;	// the Rebel bots do not shoot it before the staged death
					UTIL_SetOrigin( hn, hostagePos[q] );
					hn->pev->velocity = Vector( 0, 0, 0 );
					hn->pev->angles = Vector( 0, yaw + 180.0f, 0 );
					if(( follow || led || ledRebel ) && q == 0 ) hn->DevSetTrait( tf_hostage_rules::Trait::Brave );	// P15cu.9: the hostage stands 3.6 m from its caller: a coward (one round in three) yields beyond 2 m and is never led, so the bar stages are flaky without it
					if( follow && q == 0 ) { tf_hostage_server::SetForcedRoll( 0.0f ); hn->Call( h, false ); tf_hostage_server::SetForcedRoll( -1.0f ); }
					// P15cu.2: `led` = the human leads the first hostage, `ledrebel` = a Rebel (the human when he is one, else the bot) leads it; `hurt`: it takes 25 damage from the bot at 1.5 s and 3 s (the bar changes)
					if(( led || ledRebel ) && q == 0 )
					{
						CBasePlayer *leader = ledRebel ? ( (int)h->m_tfTeam == 1 ? h : b ) : h;
						if( ledRebel && (int)leader->m_tfTeam == 1 )	// a Rebel's Use works only within 2 m (H19 / P15cq.3): the hostage stands 50 u in front of its leader, toward the other one
						{
							UTIL_SetOrigin( hn, leader->pev->origin + ( leader == h ? d : d * -1.0f ) * 50.0f );
							hn->pev->velocity = Vector( 0, 0, 0 );
						}
						tf_hostage_server::SetForcedRoll( 0.0f ); hn->Call( leader, false ); tf_hostage_server::SetForcedRoll( -1.0f );
						g_npcTest.leaderTeam = (int)leader->m_tfTeam;
					}
				}
				if( hide && hostages > 2 )
				{
					// the third hostage: a spot within 6 m of the human that the bot's eye cannot see (a wall between)
					CBaseEntity *third = hs[2];
					for( int r = 0; r < 24; r++ )
					{
						const float ra = r * 15.0f * 3.14159265f / 180.0f;
						const Vector spot = hp + Vector( cosf( ra ), sinf( ra ), 0 ) * 200.0f;
						TraceResult t2;
						UTIL_TraceHull( spot, spot, ignore_monsters, human_hull, nullptr, &t2 );
						if( t2.fStartSolid || t2.fAllSolid ) continue;
						UTIL_TraceLine( bp + Vector( 0, 0, 17 ), spot + Vector( 0, 0, 10 ), ignore_monsters, nullptr, &t2 );
						if( t2.flFraction > 0.9f ) continue;
						UTIL_TraceLine( bp + Vector( 0, 0, 17 ), spot - Vector( 0, 0, 20 ), ignore_monsters, nullptr, &t2 );
						if( t2.flFraction > 0.9f ) continue;
						UTIL_SetOrigin( third, spot );
						third->pev->velocity = Vector( 0, 0, 0 );
						g_npcTest.hiddenIdx = third->entindex();
						break;
					}
				}
				if( stop ) { Delayed dd; dd.at = gpGlobals->time + 2.5f; dd.cmd = "hostagestop"; g_delayed.push_back( dd ); }	// P15cu.2 (AC3): the leader's second Use stops it: the bar shows only in the led stretch
				if( hurt ) for( int q = 0; q < 2; q++ ) { Delayed dd; dd.at = gpGlobals->time + 1.5f * ( q + 1 ); dd.cmd = "hostagehurt"; g_delayed.push_back( dd ); }
				if( die ) { Delayed dd; dd.at = gpGlobals->time + 2.5f; dd.cmd = "hostagedie"; g_delayed.push_back( dd ); }
				ALERT( at_console, "TFKCNPCTEST staged bot=%d human=%d yaw=%.1f hostages=%d follow=%d die=%d hide=%d hiddenEnt=%d t=%.2f\n", Idx( b ), Idx( h ), yaw, hostages, follow ? 1 : 0, die ? 1 : 0, hide ? 1 : 0, g_npcTest.hiddenIdx, gpGlobals->time );
				placed = true;
			}
			if( !placed ) { ok = false; what = "no clear place 340 u from the human with room for the hostages beside him"; ALERT( at_console, "TFKCNPCTEST no place: botSolid=%d hostageSolid=%d hostageLine=%d humanLine=%d\n", fails[0], fails[1], fails[2], fails[3] ); }
		}
	}
	else if( !strcmp( stage, "hostagehurt" ))
	{
		// P15cu.2: the led hostage of the `hostages ... hurt` stage takes 25 damage (its bar shrinks); the bot is the attacker
		CBasePlayer *b = PlayerAt( g_scene.bot );
		CBaseEntity *victim = g_npcTest.otherIdx ? CBaseEntity::Instance( INDEXENT( g_npcTest.otherIdx )) : nullptr;
		if( !victim || !victim->IsAlive() || !b ) { ok = false; what = "no hostage to hurt"; }
		else
		{
			victim->pev->flags &= ~FL_GODMODE; victim->pev->takedamage = DAMAGE_AIM;
			victim->TakeDamage( b->pev, b->pev, 25.0f, DMG_BULLET );
			victim->pev->flags |= FL_GODMODE; victim->pev->takedamage = DAMAGE_NO;
			ALERT( at_console, "TFKCNPCTEST hostage hurt ent=%d health=%.0f t=%.2f\n", victim->entindex(), victim->pev->health, gpGlobals->time );
		}
	}
	else if( !strcmp( stage, "hostagestop" ))
	{
		// P15cu.2: the leader of the first staged hostage presses Use again (the hostage stops following)
		CBasePlayer *h = PlayerAt( g_scene.human );
		CNpcHostage *hn = g_npcTest.otherIdx ? dynamic_cast<CNpcHostage *>( CBaseEntity::Instance( INDEXENT( g_npcTest.otherIdx ))) : nullptr;
		if( !h || !hn ) { ok = false; what = "no hostage to stop"; }
		else
		{
			CBasePlayer *leader = g_npcTest.ledRebel && (int)h->m_tfTeam != 1 ? PlayerAt( g_scene.bot ) : h;
			tf_hostage_server::SetForcedRoll( 0.0f ); hn->Call( leader, false ); tf_hostage_server::SetForcedRoll( -1.0f );
			ALERT( at_console, "TFKCNPCTEST hostage stop ent=%d following=%d t=%.2f\n", hn->entindex(), hn->Following() ? 1 : 0, gpGlobals->time );
		}
	}
	else if( !strcmp( stage, "hostagedie" ))
	{
		CBasePlayer *b = PlayerAt( g_scene.bot );
		CBaseEntity *victim = g_npcTest.dieIdx ? CBaseEntity::Instance( INDEXENT( g_npcTest.dieIdx )) : nullptr;
		if( ( !victim || !victim->IsAlive()) && g_npcTest.otherIdx ) victim = CBaseEntity::Instance( INDEXENT( g_npcTest.otherIdx ));	// the second one was rescued or is gone: the first
		if( !victim || !victim->IsAlive() || !b ) { ok = false; what = "no second hostage to kill"; }
		else
		{
			victim->pev->flags &= ~FL_GODMODE; victim->pev->takedamage = DAMAGE_AIM;
			victim->TakeDamage( b->pev, b->pev, 1000.0f, DMG_BULLET );
			ALERT( at_console, "TFKCNPCTEST hostage killed ent=%d t=%.2f\n", victim->entindex(), gpGlobals->time );
		}
	}
	else if( !strcmp( stage, "scoped" ))
	{
		// tf_test_killcam scoped [toggle] [final]: the enemy bot gets the AWP, zooms (see ScopedTest) and kills the first human
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		if( !h || !b ) { ok = false; what = "needs an alive human and an alive bot"; }
		else
		{
			g_cnt = Counters();
			g_scoped = ScopedTest();
			g_scoped.active = g_scoped.requested = true; for( int a = 2; a < ArgC(); a++ ) { if( !strcmp( ArgV( a ), "toggle" )) g_scoped.toggle = true; if( !strcmp( ArgV( a ), "final" )) g_scoped.wholeTeam = true; }
			g_scoped.bot = Idx( b ); g_scoped.human = Idx( h ); g_scoped.start = gpGlobals->time;
			b->pev->flags |= FL_GODMODE; h->pev->flags |= FL_GODMODE;	// the other bots must not kill either of them before the staged kill
			b->RemoveAllItems( FALSE );	// a bot carries a primary already, a second one is refused
			b->GiveNamedItem( "weapon_knife" );
			b->GiveNamedItem( "weapon_awp" );
			b->SelectItem( "weapon_awp", tf_weapon_switch::How::Instant );
			ALERT( at_console, "TFKCSCOPED start bot=%d human=%d toggle=%d\n", g_scoped.bot, g_scoped.human, g_scoped.toggle ? 1 : 0 );
		}
	}
	else if( !strcmp( stage, "live" ))
	{
		// tf_test_killcam live [always]: the killer bot stands where the human lies and fires, from now on while his killcam plays (always: also before and after)
		CBasePlayer *h = nullptr, *b = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients; i++ ) { CBasePlayer *p = PlayerAt( i ); if( IsHuman( p ) && Connected( p )) { h = p; break; } }
		b = EnemyBot( nullptr );
		if( !h || !b ) { ok = false; what = "needs a human and an alive bot"; }
		else
		{
			g_live = LiveFire();
			g_live.active = true; g_live.always = ArgC() > 2 && !strcmp( ArgV( 2 ), "always" );
			g_live.bot = Idx( b ); g_live.human = Idx( h );
			g_live.at = h->pev->origin + Vector( 0, 0, 8 );
			g_live.yaw = h->pev->v_angle.y;
			g_live.until = gpGlobals->time + 14.0f;
			CBaseEntity *ghost = CBaseEntity::Create( "info_target", g_live.at + Vector( 0, 0, 20 ), Vector( 0, 0, 0 ), b->edict());	// a live entity with an owner, in the killer's view of the spot
			if( ghost )
			{
				SET_MODEL( ghost->edict(), STRING( b->pev->model ));
				ghost->pev->movetype = MOVETYPE_TOSS; ghost->pev->solid = SOLID_NOT; ghost->pev->owner = b->edict(); ghost->pev->sequence = 0;
			}
			ALERT( at_console, "TFKCLIVE start bot=%d human=%d at=(%.0f %.0f %.0f) always=%d\n", g_live.bot, g_live.human, g_live.at.x, g_live.at.y, g_live.at.z, g_live.always ? 1 : 0 );
		}
	}
	else if( !strcmp( stage, "brushlist" ))
	{
		// tf_test_killcam brushlist: the tracked brush entities, nearest to the human first (his own origin; 0 when there is none)
		CBasePlayer *h = FirstHuman();
		const Vector me = h ? h->pev->origin : Vector( 0, 0, 0 );
		int shown = 0;
		for( const BrushRec &r : g_brush )
		{
			edict_t *e = INDEXENT( r.index );
			const Vector c = ( e && !e->free ) ? ( e->v.absmin + e->v.absmax ) * 0.5f : Vector( 0, 0, 0 );
			ALERT( at_console, "TFKCBRUSH list key=%d ent=%d class=%s(%d) alive=%d samples=%d sounds=%d center=(%.0f %.0f %.0f) dist=%.0f\n", r.key, r.index, e ? STRING( e->v.classname ) : "?", (int)r.cls, r.alive ? 1 : 0, (int)r.s.size(), (int)r.snd.size(), c.x, c.y, c.z, ( c - me ).Length());
			if( ++shown >= 60 ) break;
		}
		ALERT( at_console, "TFKCBRUSH list total=%d\n", (int)g_brush.size());
	}
	else if( !strcmp( stage, "scene" ) && ArgC() > 2 )
	{
		// tf_test_killcam scene <ent>: the enemy bot stands 300 to 520 u in front of that brush entity looking at it, the human 170 u in front of the bot (the killer sees him with the entity behind him)
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		edict_t *be = ResolveBrush( ArgV( 2 ));
		if( !h || !b || !be || be->free ) { ok = false; what = "needs an alive human, an alive bot and a brush entity"; }
		else
		{
			const Vector c = ( be->v.absmin + be->v.absmax ) * 0.5f;
			bool placed = false;
			const float dists[3] = { 520.0f, 400.0f, 300.0f };
			for( int di = 0; di < 3 && !placed; di++ )
				for( int k = 0; k < 8 && !placed; k++ )
				{
					const float yaw = k * 45.0f;
					const Vector d( cosf( yaw * 3.14159265f / 180.0f ), sinf( yaw * 3.14159265f / 180.0f ), 0 );
					Vector pos[2];
					bool good = true;
					const float along[2] = { dists[di], dists[di] - 170.0f };	// the bot, the human
					for( int w = 0; w < 2 && good; w++ )
					{
						Vector p = c - d * along[w];
						TraceResult tr;
						UTIL_TraceLine( Vector( p.x, p.y, c.z + 48.0f ), Vector( p.x, p.y, c.z - 500.0f ), ignore_monsters, nullptr, &tr );
						if( tr.flFraction >= 1.0f || tr.fStartSolid ) { good = false; break; }
						p.z = tr.vecEndPos.z + 37.0f;
						UTIL_TraceHull( p, p, ignore_monsters, human_hull, nullptr, &tr );
						if( tr.fStartSolid || tr.fAllSolid ) { good = false; break; }
						pos[w] = p;
					}
					if( !good ) continue;
					TraceResult tr;
					const Vector eye = pos[0] + Vector( 0, 0, 17 );
					UTIL_TraceLine( eye, pos[1], ignore_monsters, nullptr, &tr );
					if( tr.flFraction < 0.99f ) continue;
					UTIL_TraceLine( eye, c, ignore_monsters, nullptr, &tr );
					if( tr.flFraction < 0.99f && tr.pHit != be ) continue;
					g_cnt = Counters();
					UTIL_SetOrigin( b, pos[0] );
					UTIL_SetOrigin( h, pos[1] );
					b->pev->velocity = h->pev->velocity = Vector( 0, 0, 0 );
					b->pev->angles = b->pev->v_angle = Vector( 0, yaw, 0 );
					b->pev->fixangle = 1;
					h->pev->angles = h->pev->v_angle = Vector( 0, yaw + 180.0f, 0 );
					h->pev->fixangle = 1;
					h->pev->takedamage = DAMAGE_NO;
					b->pev->takedamage = DAMAGE_NO;	// the killer lives until the staged kill (the other bots shoot at him)
					b->pev->flags |= FL_GODMODE; h->pev->flags |= FL_GODMODE;	// the other bots must not kill either of them before the staged kill
			b->RemoveAllItems( FALSE );	// a plain rifle: a shield would hide the view of the replay
					b->GiveNamedItem( "weapon_ak47" );
					b->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
					g_scene.valid = true; g_scene.bot = Idx( b ); g_scene.human = Idx( h ); g_scene.botPos = pos[0]; g_scene.humanPos = pos[1]; g_scene.yaw = yaw; g_scene.until = gpGlobals->time + 16.0f;
					placed = true;
					ALERT( at_console, "TFKCBRUSH scene t=%.2f ent=%d class=%s yaw=%.0f bot=(%.0f %.0f %.0f) human=(%.0f %.0f %.0f) target=(%.0f %.0f %.0f)\n", gpGlobals->time, ENTINDEX( be ), STRING( be->v.classname ), yaw, pos[0].x, pos[0].y, pos[0].z, pos[1].x, pos[1].y, pos[1].z, c.x, c.y, c.z );
				}
			if( !placed ) { ok = false; what = "no clear place in front of that entity"; }
		}
	}
	else if(( !strcmp( stage, "brushuse" ) || !strcmp( stage, "brushbreak" )) && ArgC() > 2 )
	{
		// tf_test_killcam brushuse <ent>: toggle a door or lift now; brushbreak <ent>: break a breakable now (both are live changes of the present)
		CBasePlayer *h = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !h; i++ ) { CBasePlayer *p = PlayerAt( i ); if( IsHuman( p ) && Connected( p )) h = p; }
		edict_t *be = ResolveBrush( ArgV( 2 ));
		CBaseEntity *pe = ( be && !be->free ) ? CBaseEntity::Instance( be ) : nullptr;
		if( !h || !pe ) { ok = false; what = "needs a human and a brush entity"; }
		else
		{
			ALERT( at_console, "TFKCBRUSH %s ent=%d class=%s t=%.2f origin=(%.0f %.0f %.0f)\n", stage, ENTINDEX( be ), STRING( be->v.classname ), gpGlobals->time, be->v.origin.x, be->v.origin.y, be->v.origin.z );
			pe->Use( h, h, USE_TOGGLE, 1.0f );
		}
	}
	else if( !strcmp( stage, "immune" ))
	{
		// the first human takes no damage until the staged kill (the bots of an evidence run would shoot him first)
		CBasePlayer *h = FirstHuman();
		if( !h ) { ok = false; what = "needs an alive human"; }
		else h->pev->takedamage = DAMAGE_NO;
	}
	else if( !strcmp( stage, "later" ) && ArgC() > 3 )
	{
		// tf_test_killcam later <seconds> <stage and arguments>: the stage runs that many server seconds from now (evidence runs: a live change at a known moment of the replay)
		std::string rest;
		for( int a = 3; a < ArgC(); a++ ) { if( a > 3 ) rest += " "; rest += ArgV( a ); }
		Delayed d; d.at = gpGlobals->time + (float)atof( ArgV( 2 )); d.cmd = rest;
		g_delayed.push_back( d );
		ALERT( at_console, "TFKILLCAMTEST later queued for t=%.2f (now %.2f): %s\n", d.at, gpGlobals->time, rest.c_str());
	}
	else if( !strcmp( stage, "skip" ))
	{
		// the first human presses jump now (the skip key of a replay)
		CBasePlayer *h = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !h; i++ ) { CBasePlayer *p = PlayerAt( i ); if( IsHuman( p ) && Connected( p )) h = p; }
		if( !h ) { ok = false; what = "needs a human"; }
		else { h->m_afButtonPressed |= IN_JUMP; ALERT( at_console, "TFKILLCAM test skip t=%.2f\n", gpGlobals->time ); OnButtons( h ); h->m_afButtonPressed &= ~IN_JUMP; }
	}
	else if( !strcmp( stage, "static" ) && ArgC() > 2 )
	{
		// tf_test_killcam static <sample> [ambient]: a static-channel sound (the live game starting a loop or an ambient) at the bot, now
		CBasePlayer *b = EnemyBot( nullptr );
		if( !b ) { ok = false; what = "needs an alive bot"; }
		else if( ArgC() > 3 && !strcmp( ArgV( 3 ), "ambient" ))
			EMIT_AMBIENT_SOUND( b->edict(), b->pev->origin, ArgV( 2 ), 1.0f, ATTN_NORM, 0, PITCH_NORM );
		else
			EMIT_SOUND( b->edict(), CHAN_STATIC, ArgV( 2 ), 1.0f, ATTN_NORM );
	}
	else if( !strcmp( stage, "voice" ))
	{
		// every human's listening state: who he hears (the engine's own voice routing reads it), and whether the gate holds him
		for( int r = 1; r <= gpGlobals->maxClients; r++ )
		{
			CBasePlayer *p = PlayerAt( r );
			if( !IsHuman( p )) continue;
			int hears = 0, total = 0;
			for( int t = 1; t <= gpGlobals->maxClients; t++ )
			{
				if( t == r || !PlayerAt( t )) continue;
				total++;
				if( g_engfuncs.pfnVoice_GetClientListening( r, t )) hears++;
			}
			ALERT( at_console, "TFKCVOICE listener=%d watching=%d hears=%d of %d others\n", r, Watching( p->edict()) ? 1 : 0, hears, total );
		}
	}
	else if( !strcmp( stage, "near" ))
	{
		// the host is put 250 u in front of an enemy bot, facing it: the bot's own gunfire then kills him (a real shot path)
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		if( !h || !b ) { ok = false; what = "needs an alive human and an alive bot"; }
		else
		{
			g_cnt = Counters();
			UTIL_MakeVectors( b->pev->v_angle );
			const Vector at = b->pev->origin + Vector( gpGlobals->v_forward.x, gpGlobals->v_forward.y, 0 ).Normalize() * 250.0f;
			UTIL_SetOrigin( h, at );
			const Vector d = ( b->pev->origin - at );
			h->pev->angles = h->pev->v_angle = Vector( 0, UTIL_VecToYaw( d ), 0 );
			h->pev->fixangle = 1;
			h->pev->takedamage = DAMAGE_NO;	// he lives until the staged kill
		}
	}
	else if( !strcmp( stage, "finalhost" ))
	{
		// the human kills every living enemy: the final killcam shows the human's own view with the enemy in front of him
		CBasePlayer *h = FirstHuman();
		if( !h ) { ok = false; what = "needs an alive human"; }
		else
		{
			g_cnt = Counters();
			h->pev->takedamage = DAMAGE_AIM;
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = PlayerAt( i );
				if( p && p != h && p->IsAlive() && !tf_teams::SameTeam( p->m_tfTeam, h->m_tfTeam )) Kill( h, p );
			}
		}
	}
	else if( !strcmp( stage, "suicide" ) || !strcmp( stage, "fall" ))
	{
		// no killcam for a suicide (the player is his own killer) or a fall (the world kills): a skip-none line, no start
		CBasePlayer *h = FirstHuman();
		if( !h ) { ok = false; what = "needs an alive human"; }
		else
		{
			g_cnt = Counters();
			if( !strcmp( stage, "suicide" )) h->TakeDamage( h->pev, h->pev, 1000.0f, DMG_GENERIC );
			else h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_FALL );
			if( g_cnt.start != 0 ) { ok = false; what = "a killcam started"; }
		}
	}
	else if( !strcmp( stage, "matchwin" ))
	{
		// one bot kills another (respawned each time) until the kill limit is reached: the match-winning kill (set mp_tdm_killlimit 50 / mp_ffa_fraglimit 10 first)
		CBasePlayer *b = EnemyBot( nullptr );
		CBasePlayer *v = b ? EnemyBot( b ) : nullptr;
		if( !b || !v ) { ok = false; what = "needs two enemy bots"; }
		else
		{
			g_cnt = Counters();
			tf_respawn_protect::g_devNoBlock = true;
			int n = 0;
			for( ; n < 200 && !g_finalActive; n++ )
			{
				v->pev->health = 100; v->pev->deadflag = DEAD_NO; v->pev->takedamage = DAMAGE_AIM; v->Spawn();
				Kill( b, v );
			}
			tf_respawn_protect::g_devNoBlock = false;
			ALERT( at_console, "TFKILLCAMTEST matchwin kills=%d\n", n );
		}
	}
	else if( !strcmp( stage, "finalspec" ))
	{
		// P15ce.3: the dead host spectates a living bot V of his team in first person (the P15ca.15 default view); every other living player dies, then the enemy bot K
		// kills V: the round-winning kill. The final kill cam must draw V (the client logs TFKILLCAM client puppet slot=<V> drawn=<frames> victim=1 at the end)
		CBasePlayer *h = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !h; i++ )
		{
			CBasePlayer *p = PlayerAt( i );
			if( IsHuman( p ) && !p->IsAlive() && tf_spectate::IsSpectating( p )) h = p;
		}
		CBasePlayer *v = h ? PlayerAt( h->pev->iuser2 ) : nullptr;
		CBasePlayer *k = v ? EnemyBot( v ) : nullptr;
		if( !h ) { ok = false; what = "needs a dead human who spectates"; }
		else if( h->pev->iuser1 != 4 ) { ok = false; what = "the human does not watch in first person (OBS_IN_EYE)"; }
		else if( !v || !v->IsAlive() || !( v->pev->flags & FL_FAKECLIENT )) { ok = false; what = "the watched player is not a living bot"; }
		else if( !k || tf_teams::SameTeam( k->m_tfTeam, v->m_tfTeam )) { ok = false; what = "needs a living enemy bot"; }
		else
		{
			// K keeps his place and looks at V, who is put 250 u in front of him (a clear line), both held for 2.5 s, then the kill (so the replay shows V in K's view)
			bool placed = false;
			for( int a = 0; a < 8 && !placed; a++ )
			{
				const float yaw = a * 45.0f;
				const Vector d( cosf( yaw * 3.14159265f / 180.0f ), sinf( yaw * 3.14159265f / 180.0f ), 0 );
				Vector p = k->pev->origin + d * 250.0f;
				TraceResult tr;
				UTIL_TraceLine( Vector( p.x, p.y, k->pev->origin.z + 40.0f ), Vector( p.x, p.y, k->pev->origin.z - 200.0f ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction >= 1.0f || tr.fStartSolid ) continue;
				p.z = tr.vecEndPos.z + 37.0f;
				UTIL_TraceHull( p, p, ignore_monsters, human_hull, nullptr, &tr );
				if( tr.fStartSolid || tr.fAllSolid ) continue;
				const Vector eye = k->pev->origin + Vector( 0, 0, 17 );
				UTIL_TraceLine( eye, p, ignore_monsters, nullptr, &tr );
				if( tr.flFraction < 0.99f ) continue;
				g_cnt = Counters();
				v->pev->flags |= FL_GODMODE; k->pev->flags |= FL_GODMODE;	// the other bots must not kill either of them before the staged kill
				k->RemoveAllItems( FALSE );	// a plain rifle: a shield would hide the view of the replay
				k->GiveNamedItem( "weapon_knife" );
				k->GiveNamedItem( "weapon_ak47" );
				k->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
				g_scene.valid = true; g_scene.bot = Idx( k ); g_scene.human = Idx( v ); g_scene.botPos = k->pev->origin; g_scene.humanPos = p; g_scene.yaw = yaw; g_scene.until = gpGlobals->time + 12.0f; g_scene.hidden = 0;
				g_fspec.pending = true; g_fspec.killer = Idx( k ); g_fspec.victim = Idx( v ); g_fspec.human = Idx( h ); g_fspec.killAt = gpGlobals->time + 2.5f;
				ALERT( at_console, "TFKCSPEC staged human=%d victim=%d killer=%d yaw=%.0f kill at t=%.2f\n", Idx( h ), Idx( v ), Idx( k ), yaw, g_fspec.killAt );
				placed = true;
			}
			if( !placed ) { ok = false; what = "no clear place in front of the killer"; }
		}
	}
	else if( !strcmp( stage, "final" ))
	{
		// P15cu.9: after a `hostages` stage the killer is the staged bot and the last victim the staged human (the final kill cam then replays the staged scene with its hostages and their HP bars)
		CBasePlayer *b = g_scene.valid ? PlayerAt( g_scene.bot ) : nullptr;
		if( !b || !b->IsAlive()) b = EnemyBot( nullptr );
		CBasePlayer *last = g_scene.valid ? PlayerAt( g_scene.human ) : nullptr;
		if( !b ) { ok = false; what = "needs an alive bot"; }
		else
		{
			g_cnt = Counters();
			for( int pass = 0; pass < 2; pass++ )
				for( int i = 1; i <= gpGlobals->maxClients; i++ )
				{
					CBasePlayer *p = PlayerAt( i );
					if( !p || p == b || !p->IsAlive() || tf_teams::SameTeam( p->m_tfTeam, b->m_tfTeam )) continue;
					if(( p == last ) != ( pass == 1 )) continue;
					Kill( b, p );
				}
		}
	}
	else if( !strcmp( stage, "hold" ))
	{
		// tf_test_killcam hold [hidden] [shots] [human]: P15cc.2 (human: the killer is the second human client) (shots: the host takes a screenshot every 0.25 s from the kill to the play start). The enemy bot stands 250 u in front of the human, looking at him, both held in place; 1.5 s later (P13q settles a teleported player's visibility) the bot kills him.
		// With `hidden` a second bot is held behind a wall (no line from the human's eye). `checkhold` then reads what the victim was sent until his replay played.
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = nullptr;
		CBasePlayer *hb = nullptr;
		bool wantHidden = false, wantShots = false, wantHuman = false;
		for( int a = 2; a < ArgC(); a++ ) { if( !strcmp( ArgV( a ), "hidden" )) wantHidden = true; if( !strcmp( ArgV( a ), "shots" )) wantShots = true; if( !strcmp( ArgV( a ), "human" )) wantHuman = true; }
		if( wantHuman )	// the killer is the second human client
		{
			for( int i = 1; i <= gpGlobals->maxClients && !b; i++ ) { CBasePlayer *p = PlayerAt( i ); if( IsHuman( p ) && Connected( p ) && p != h && p->IsAlive()) b = p; }
		}
		else b = EnemyBot( h );
		if( wantHidden )
			for( int i = 1; i <= gpGlobals->maxClients; i++ ) { CBasePlayer *p = PlayerAt( i ); if( p && p != b && p != h && ( p->pev->flags & FL_FAKECLIENT ) && p->IsAlive()) { hb = p; break; } }
		if( !h || !b || ( wantHidden && !hb )) { ok = false; what = "needs an alive human, an alive bot (and a second bot for hidden)"; }
		else
		{
			bool placed = false;
			for( int k = 0; k < 16 && !placed; k++ )
			{
				const float yaw = k * 22.5f;
				const Vector d( cosf( yaw * 3.14159265f / 180.0f ), sinf( yaw * 3.14159265f / 180.0f ), 0 );
				Vector hp = h->pev->origin, bp = hp + d * 250.0f;
				TraceResult tr;
				UTIL_TraceHull( bp, bp, ignore_monsters, human_hull, nullptr, &tr );
				if( tr.fStartSolid || tr.fAllSolid ) continue;
				UTIL_TraceLine( hp + Vector( 0, 0, 17 ), bp + Vector( 0, 0, 17 ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction < 0.99f ) continue;
				Vector hidPos = bp;
				bool hid = !wantHidden;
				for( int hk = 0; hk < 16 && !hid; hk++ )
					for( int hd = 0; hd < 3 && !hid; hd++ )
					{
						const float hyaw = hk * 22.5f, dist = 120.0f + hd * 140.0f;
						const Vector p = hp + Vector( cosf( hyaw * 3.14159265f / 180.0f ), sinf( hyaw * 3.14159265f / 180.0f ), 0 ) * dist;
						TraceResult t2;
						UTIL_TraceHull( p, p, ignore_monsters, human_hull, nullptr, &t2 );
						if( t2.fStartSolid || t2.fAllSolid ) continue;
						bool blocked = true;	// no line from his eye to any of 5 heights x 5 sideways offsets of the box (P13q samples the box and the movement lead)
						const float dz[5] = { 40.0f, 24.0f, 6.0f, -14.0f, -34.0f };
						const Vector side( -sinf( hyaw * 3.14159265f / 180.0f ), cosf( hyaw * 3.14159265f / 180.0f ), 0 );
						const Vector toP = ( p - hp ).Normalize();
						const Vector eyeSide( -toP.y, toP.x, 0 );	// P13q also looks from points around the eye (its lerp and margin)
						for( int ex = -1; ex <= 1 && blocked; ex++ )
							for( int ez = 0; ez < 3 && blocked; ez++ )
								for( int z = 0; z < 5 && blocked; z++ )
									for( int sx = -2; sx <= 2 && blocked; sx++ )
									{
										const Vector eye = hp + Vector( 0, 0, 17.0f + 12.0f * ( ez - 1 )) + eyeSide * ( 24.0f * ex );
										UTIL_TraceLine( eye, p + Vector( 0, 0, dz[z] ) + side * ( 14.0f * sx ), ignore_monsters, nullptr, &t2 );
										if( t2.flFraction >= 0.97f ) blocked = false;
									}
						if( blocked ) { hidPos = p; hid = true; }
					}
				if( !hid ) continue;
				g_cnt = Counters();
				g_hold = HoldTest();
				g_hold.active = true; g_hold.victim = Idx( h ); g_hold.bot = Idx( b ); g_hold.hidden = hb ? Idx( hb ) : 0; g_hold.expectHidden = wantHidden; g_hold.shots = wantShots;
				UTIL_SetOrigin( b, bp );
				b->pev->velocity = h->pev->velocity = Vector( 0, 0, 0 );
				b->pev->angles = b->pev->v_angle = Vector( 0, yaw + 180.0f, 0 ); b->pev->fixangle = 1;
				h->pev->angles = h->pev->v_angle = Vector( 0, yaw, 0 ); h->pev->fixangle = 1;
				h->pev->takedamage = DAMAGE_NO;
				b->pev->takedamage = DAMAGE_NO;
				if( !wantHuman )
				{
					b->pev->flags |= FL_GODMODE; h->pev->flags |= FL_GODMODE;	// the other bots must not kill either of them before the staged kill
			b->RemoveAllItems( FALSE );
					b->GiveNamedItem( "weapon_ak47" );
					b->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
				}
				g_scene.valid = true; g_scene.bot = Idx( b ); g_scene.human = Idx( h ); g_scene.botPos = bp; g_scene.humanPos = hp; g_scene.yaw = yaw + 180.0f; g_scene.until = gpGlobals->time + 16.0f;
				g_scene.hidden = hb ? Idx( hb ) : 0; g_scene.hiddenPos = hidPos;
				if( hb ) UTIL_SetOrigin( hb, hidPos );
				Delayed dk; dk.at = gpGlobals->time + 1.5f; dk.cmd = "kill"; g_delayed.push_back( dk );
				ALERT( at_console, "TFKILLCAMTEST hold staged victim=%d bot=%d hidden=%d t=%.2f\n", g_hold.victim, g_hold.bot, g_hold.hidden, gpGlobals->time );
				placed = true;
			}
			if( !placed ) { ok = false; what = "no clear place around the human"; }
		}
	}
	else if( !strcmp( stage, "sound" ))
	{
		// tf_test_killcam sound: P15cc.5. The enemy bot stands 400 u in front of the human, looking at him; a second enemy bot stands about 1000 u from the bot, to his side
		// and in his view of the human. All three are held, each fires a scripted shot every 0.2 s for 2.5 s, then the bot kills the human. `checksound` prints the true distances.
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		CBasePlayer *fb = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients; i++ ) { CBasePlayer *p = PlayerAt( i ); if( p && p != b && p != h && ( p->pev->flags & FL_FAKECLIENT ) && p->IsAlive()) { fb = p; break; } }
		if( !h || !b || !fb ) { ok = false; what = "needs an alive human and two alive bots"; }
		else
		{
			bool placed = false;
			for( int k = 0; k < 16 && !placed; k++ )
			{
				const float yaw = k * 22.5f, rad = yaw * 3.14159265f / 180.0f;
				const Vector d( cosf( rad ), sinf( rad ), 0 );
				const Vector hp = h->pev->origin, bp = hp + d * 400.0f;
				TraceResult tr;
				UTIL_TraceHull( bp, bp, ignore_monsters, human_hull, nullptr, &tr );
				if( tr.fStartSolid || tr.fAllSolid ) continue;
				UTIL_TraceLine( hp + Vector( 0, 0, 17 ), bp + Vector( 0, 0, 17 ), ignore_monsters, nullptr, &tr );
				if( tr.flFraction < 0.99f ) continue;
				const float farDists[4] = { 1000.0f, 850.0f, 700.0f, 600.0f };
				for( int fk = 0; fk < 48 && !placed; fk++ )
				{
					// a direction within 80 degrees of the way from the bot to the human, the farther the better
					const float fyaw = yaw + 180.0f + ( fk % 2 ? 1 : -1 ) * ( 20.0f + 10.0f * ( ( fk / 2 ) % 6 )), frad = fyaw * 3.14159265f / 180.0f;
					const Vector fp = bp + Vector( cosf( frad ), sinf( frad ), 0 ) * farDists[fk / 12];
					UTIL_TraceHull( fp, fp, ignore_monsters, human_hull, nullptr, &tr );
					if( tr.fStartSolid || tr.fAllSolid ) continue;
					UTIL_TraceLine( bp + Vector( 0, 0, 17 ), fp + Vector( 0, 0, 17 ), ignore_monsters, nullptr, &tr );
					if( tr.flFraction < 0.99f ) continue;
					UTIL_TraceLine( hp + Vector( 0, 0, 17 ), fp + Vector( 0, 0, 17 ), ignore_monsters, nullptr, &tr );
					if( tr.flFraction < 0.99f ) continue;
					g_cnt = Counters();
					UTIL_SetOrigin( b, bp );
					UTIL_SetOrigin( fb, fp );
					b->pev->velocity = h->pev->velocity = fb->pev->velocity = Vector( 0, 0, 0 );
					b->pev->angles = b->pev->v_angle = Vector( 0, yaw + 180.0f, 0 ); b->pev->fixangle = 1;
					h->pev->angles = h->pev->v_angle = Vector( 0, yaw, 0 ); h->pev->fixangle = 1;
					fb->pev->angles = fb->pev->v_angle = Vector( 0, UTIL_VecToYaw( hp - fp ), 0 ); fb->pev->fixangle = 1;
					h->pev->takedamage = b->pev->takedamage = fb->pev->takedamage = DAMAGE_NO;
					CBasePlayer *armed[3] = { h, b, fb };
					for( int a = 0; a < 3; a++ )
					{
						armed[a]->RemoveAllItems( FALSE );
						armed[a]->GiveNamedItem( "weapon_ak47" );
						armed[a]->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
					}
					g_scene.valid = true; g_scene.bot = Idx( b ); g_scene.human = Idx( h ); g_scene.botPos = bp; g_scene.humanPos = hp; g_scene.yaw = yaw + 180.0f; g_scene.until = gpGlobals->time + 16.0f;
					g_scene.hidden = Idx( fb ); g_scene.hiddenPos = fp;
					g_sound = SoundTest();
					g_sound.active = true; g_sound.human = Idx( h ); g_sound.bot = Idx( b ); g_sound.farIdx = Idx( fb );
					g_sound.nextShot = gpGlobals->time + 1.5f; g_sound.until = gpGlobals->time + 4.0f;
					g_sound.humanBot = ( bp - hp ).Length(); g_sound.farBot = ( fp - bp ).Length();
					Delayed dk; dk.at = gpGlobals->time + 4.2f; dk.cmd = "kill"; g_delayed.push_back( dk );
					ALERT( at_console, "TFKCSOUND staged t=%.2f human=(%.0f %.0f %.0f) bot=(%.0f %.0f %.0f) far=(%.0f %.0f %.0f) humanToBot=%.0f farToBot=%.0f shots from t=%.2f to %.2f\n", gpGlobals->time, hp.x, hp.y, hp.z, bp.x, bp.y, bp.z, fp.x, fp.y, fp.z, g_sound.humanBot, g_sound.farBot, g_sound.nextShot, g_sound.until );
					placed = true;
				}
			}
			if( !placed ) { ok = false; what = "no clear place for the human, the bot and the far bot"; }
		}
	}
	else if( !strcmp( stage, "checksound" ))
	{
		if( g_cnt.start < 1 ) { ok = false; what = "no killcam started"; }
		else if( g_sound.shots[0] < 3 || g_sound.shots[1] < 3 || g_sound.shots[2] < 3 ) { ok = false; what = "too few scripted shots"; }
		ALERT( at_console, "TFKCSOUND counts human=%d bot=%d far=%d humanToBot=%.0f farToBot=%.0f\n", g_sound.shots[0], g_sound.shots[1], g_sound.shots[2], g_sound.humanBot, g_sound.farBot );
	}
	else if( !strcmp( stage, "checkhold" ))
	{
		if( !g_hold.active ) { ok = false; what = "no hold staged"; }
		else if( g_cnt.start < 1 ) { ok = false; what = "no killcam started"; }
		else if( !g_hold.played ) { ok = false; what = "the replay never played"; }
		else if( g_hold.botSent < 1 ) { ok = false; what = "the killer was never sent during the hold"; }
		else if( g_hold.botCulled > 0 ) { ok = false; what = "the killer was culled during the hold"; }
		else if( g_hold.earlyHide ) { ok = false; what = "InKillcam was true before the play"; }
		else if( g_hold.lateOpen ) { ok = false; what = "InKillcam was false while playing"; }
		else if( g_hold.expectHidden && g_hold.hiddenSent > 0 ) { ok = false; what = "the bot behind the wall was sent"; }
		ALERT( at_console, "TFKILLCAMTEST hold counts botSent=%d botCulled=%d hiddenSent=%d hiddenShadow=%d hiddenSentAlive=%d hiddenFirst=%.2f hiddenLast=%.2f frames=%d\n", g_hold.botSent, g_hold.botCulled, g_hold.hiddenSent, g_hold.hiddenShadow, g_hold.hiddenSentAlive, g_hold.hiddenFirst, g_hold.hiddenLast, g_hold.frames );
	}
	else if( !strcmp( stage, "check" ))
	{
		if( g_cnt.start < 1 ) { ok = false; what = "no killcam started"; }
		else if( g_cnt.build < 1 ) { ok = false; what = "no killcam built"; }
		else if( g_cnt.play < 1 && !( g_npcTest.requested && g_cnt.finalPlay >= 1 )) { ok = false; what = "no killcam played"; }
		else if( g_cnt.stopEnd + g_cnt.stopSkip < 1 && !( g_npcTest.requested && g_cnt.finalPlay >= 1 )) { ok = false; what = "no killcam stopped"; }
		else if( g_gt.requested && !g_gtally.valid ) { ok = false; what = "the grenade build is missing"; }
		else if( g_gt.requested && g_gtally.weaponId != ( g_gt.flash ? WEAPON_FLASHBANG : WEAPON_M61 )) { ok = false; what = "the banner weapon is not the grenade"; }
		else if( g_gt.requested && ( !g_gtally.killing || !g_gtally.killingSent )) { ok = false; what = "the killing grenade was not sent"; }
		else if( g_gt.requested && g_gtally.explodes != 1 ) { ok = false; what = "the killing grenade has not exactly one Explode event"; }
		else if( g_gt.requested && g_gt.lng && !g_gtally.firstSampleAtFrom ) { ok = false; what = "a grenade thrown before the window is not sent from the window start"; }
		else if( g_gt.requested && g_gt.extra && ( g_gtally.sent < 2 || g_gtally.hidden < 1 )) { ok = false; what = "the visible extra grenade is not sent or the one behind the killer is not hidden"; }
		else if( g_npcTest.requested && !g_ntally.valid ) { ok = false; what = "the hostage build is missing"; }
		else if( g_npcTest.requested && g_ntally.sent < 2 ) { ok = false; what = "fewer than two hostages were sent"; }
		else if( g_npcTest.requested && g_ntally.visible < 10 ) { ok = false; what = "too few visible hostage samples"; }
		else if( g_npcTest.requested && g_npcTest.hide && g_npcTest.hiddenIdx && g_ntally.hidden < 1 ) { ok = false; what = "the hostage behind the wall was not hidden"; }
		else if( g_npcTest.requested && g_npcTest.leaderTeam && ( ( g_ntally.hpBars[0] > 0 ) != ( g_npcTest.leaderTeam == 2 ) || ( g_ntally.hpBars[1] > 0 ) != ( g_npcTest.leaderTeam == 1 ) || g_ntally.hpBars[2] < 1 )) { ok = false; what = "the bar samples of a watcher view do not match the team that led the hostage"; }
		else if( g_npcTest.requested && g_npcTest.stop && g_npcTest.leaderTeam == 2 && ( g_ntally.hpBars[0] < 1 || g_ntally.hpBars[0] >= 45 )) { ok = false; what = "the led stretch of the stopped hostage is not shorter than the whole track"; }
		else if( g_scoped.requested && g_scoped.seen < ( g_scoped.toggle ? 3 : 1 )) { ok = false; what = "the killer track lacks the scoped samples (fov 40, AWP)"; }
		if( g_gt.requested ) ALERT( at_console, "TFKCGRENTEST check weapon=%d killing=%d killingSent=%d sent=%d hidden=%d explodes=%d bounces=%d fromStart=%d\n", g_gtally.weaponId, g_gtally.killing, g_gtally.killingSent, g_gtally.sent, g_gtally.hidden, g_gtally.explodes, g_gtally.bounces, g_gtally.firstSampleAtFrom );
		if( g_npcTest.requested ) ALERT( at_console, "TFKCNPCTEST check sent=%d hidden=%d samples=%d visible=%d final=%d leaderTeam=%d bars sf=%d rebels=%d everyone=%d\n", g_ntally.sent, g_ntally.hidden, g_ntally.samples, g_ntally.visible, g_ntally.final ? 1 : 0, g_npcTest.leaderTeam, g_ntally.hpBars[0], g_ntally.hpBars[1], g_ntally.hpBars[2] );
		if( g_scoped.requested ) ALERT( at_console, "TFKCSCOPED check zoomSamples=%d order=%d killed=%d\n", g_scoped.zoomSamples, g_scoped.seen, g_scoped.killed ? 1 : 0 );
	}
	else if( !strcmp( stage, "checkfinal" ))
	{
		if( g_cnt.finalStart < 1 ) { ok = false; what = "no final killcam started"; }
		else if( g_cnt.finalPlay < 1 ) { ok = false; what = "no final killcam played"; }
	}
	else if( !strcmp( stage, "checknone" ))
	{
		if( g_cnt.start != 0 || g_cnt.finalStart != 0 ) { ok = false; what = "a killcam started"; }
	}
	else if( !strcmp( stage, "reset" )) g_cnt = Counters();
	else { ok = false; what = "usage: tf_test_killcam <kill|grenade|hostages|scoped|final|finalspec|check|checkfinal|checknone|reset>"; }
	ALERT( at_console, "TFKILLCAMTEST %s: %s%s start=%d build=%d play=%d end=%d skip=%d finalStart=%d finalPlay=%d finalNone=%d skipNone=%d\n", stage, ok ? "ok" : "FAIL ", what,
		g_cnt.start, g_cnt.build, g_cnt.play, g_cnt.stopEnd, g_cnt.stopSkip, g_cnt.finalStart, g_cnt.finalPlay, g_cnt.finalNone, g_cnt.skipNone );
}
void Cmd_Dump_f( void )
{
	for( int bi = 0; bi <= kMaxSlots; bi++ )
	{
		const Build &b = g_build[bi];
		if( !b.used ) continue;
		ALERT( at_console, "TFKILLCAM dump build=%d final=%d killer=%d victim=%d window=%.2f..%.2f built=%d sent=%s hidden=%s bytes=%d\n", bi, b.final ? 1 : 0, b.killer, b.victim, b.from, b.to, b.built ? 1 : 0, List( b.sentSlots ).c_str(), List( b.hiddenSlots ).c_str(), b.bytes );
	}
}
}
void RegisterDevCommands( void )
{
	tf_killcam_gate::RegisterDev();	// P15ca.18.3: tf_dev_killcam_present
	g_engfuncs.pfnAddServerCommand( "tf_test_killcam", Cmd_Test_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_killcam_dump", Cmd_Dump_f );
}
#endif
}
