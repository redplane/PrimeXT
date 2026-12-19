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
#include "tf_teams.h"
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
int g_tracesThisFrame = 0;

struct Found { int slot; std::vector<Sample> samples; std::vector<Shot> shots; };

// one killcam: a personal one (index = victim) or the final one (index 0)
struct Build
{
	bool used = false, final = false, match = false, built = false;
	int killer = 0, victim = 0, weaponId = 0, killerTeam = 0;
	float killTime = 0.0f, from = 0.0f, to = 0.0f;
	std::vector<std::vector<unsigned char>> chunks;
	std::vector<Sample> killerTrack;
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
	bool began = false, ready = false, playing = false, skipped = false;
	float playStart = 0.0f, endAt = 0.0f, readyBy = 0.0f;
};
Viewer g_view[kMaxSlots];

// the last player kill of the level (the round end asks for it)
struct LastKill { bool valid = false; float time = 0; int killer = 0, victim = 0; bool killerIsPlayer = false, killerIsVictim = false, killerIsNpc = false, bomb = false; float history = 0; int weaponId = 0; };
LastKill g_last;
float g_finalHold = 0.0f, g_finalEnd = 0.0f;
bool g_finalActive = false;

#ifdef TF_DEV_TESTS
struct Counters { int start = 0, build = 0, play = 0, stopEnd = 0, stopSkip = 0, finalStart = 0, finalPlay = 0, finalNone = 0, skipNone = 0; };
Counters g_cnt;
struct Burst { bool active = false; int killer = 0, victim = 0; float until = 0, nextShot = 0; } g_burst;
// P15ca.18.3: a bot fires real shots at the spot where the human was killed, while his killcam plays (evidence: none of it may reach him)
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
	s.weaponModel = (short)ModelIndexCached( r.weaponKey, r.weaponIndex, p->pev->weaponmodel );
	s.viewModel = (short)ModelIndexCached( r.viewKey, r.viewIndex, p->pev->viewmodel );
	s.weaponAnim = (unsigned char)r.anim; s.weaponAnimStart = r.animStart;
	s.alive = p->IsAlive() != 0;
	s.ducking = ( p->pev->flags & FL_DUCKING ) != 0;
	s.team = (unsigned char)(int)p->m_tfTeam;
#ifdef TF_DEV_TESTS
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
	for( const Found &f : b.found )
	{
		int pos = 0;
		while( pos < (int)f.samples.size())
		{
			std::vector<unsigned char> c( kChunkBytes );
			int written = 0;
			int bytes = EncodeTrackChunk( f.slot, &f.samples[pos], (int)f.samples.size() - pos, b.from, &c[0], kChunkBytes, written );
			if( bytes <= 0 || written <= 0 ) break;
			c.resize( bytes );
			b.chunks.push_back( c );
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
			b.chunks.push_back( c );
			pos += written;
		}
	}
	b.chunks.push_back( std::vector<unsigned char>( 1, (unsigned char)MsgType::End ));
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
	ALERT( at_console, "TFKILLCAM build players=%d sent=%s hidden=%s samples=%d shots=%d bytes=%d chunks=%d traces=%d frames=%d\n", (int)b.found.size(), List( b.sentSlots ).c_str(),
		List( b.hiddenSlots ).c_str(), samples, shots, b.bytes, (int)b.chunks.size(), b.traces, g_frame - b.startFrame );
	if( b.final )
		TFKC_COUNT( finalStart );
	if( b.final )
		ALERT( at_console, "TFKILLCAM final start killer=%d victim=%d why=%s viewers=%d bytes=%d\n", b.killer, b.victim, b.match ? "match" : "round", viewers, b.bytes );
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
	ALERT( at_console, "TFKILLCAM %sstop %s=%d why=%s\n", final ? "final " : "", final ? "viewer" : "victim", i, why );
	if( p && notify && Connected( p ) && !( p->pev->flags & FL_FAKECLIENT )) SendStop( p, WhyCode( why ));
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

float WeaponOf( CBasePlayer *killer, entvars_s *inflictor, int &id )
{
	id = 0;
	if( killer && killer->m_pActiveItem ) id = killer->m_pActiveItem->iWeaponID();
	(void)inflictor;
	return 0.0f;
}

void StartBuild( Build &b, int killer, int victim, int weaponId, float killTime, float spawn, bool final, bool match )
{
	BuildReset( b );
	b.used = true; b.final = final; b.match = match;
	b.killer = killer; b.victim = victim; b.weaponId = weaponId;
	CBasePlayer *k = PlayerAt( killer );
	b.killerTeam = k ? (int)k->m_tfTeam : 0;
	const tf_killcam::Window w = MakeWindow( killTime, spawn );
	b.killTime = killTime; b.from = w.from; b.to = w.to;
	b.startFrame = g_frame;
}

void StartFinalFor( int killer, int victim, int weaponId, float killTime, bool match )
{
	StopPersonal( "final" );
	// a previous final one is replaced
	for( int i = 1; i < kMaxSlots; i++ ) if( g_view[i].build == 0 ) StopViewer( i, "round", false );
	Build &b = g_build[0];
	StartBuild( b, killer, victim, weaponId, killTime, g_ring[killer].spawnTime, true, match );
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
	for( int i = 0; i < kMaxSlots; i++ ) { g_ring[i].Clear( 0.0f ); g_view[i] = Viewer(); }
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

	KillFacts f = {};
	f.enabled = Enabled(); f.multiplayer = Mp(); f.victimIsBot = ( victim->pev->flags & FL_FAKECLIENT ) != 0;
	f.killerIsPlayer = killer != nullptr; f.killerIsVictim = killer == victim; f.killerIsNpc = npc; f.inflictorIsBomb = bomb; f.killerHistory = history;
	const SkipWhy why = Eligible( f );

	if( why == SkipWhy::None )
	{
		// a still running personal killcam of this victim ends (he died again)
		if( g_view[vi].build >= 0 ) StopViewer( vi, "respawn", false );
		Build &b = g_build[vi];
		StartBuild( b, ki, vi, weaponId, now, g_ring[ki].spawnTime, false, false );
		StartViewer( vi, vi );
		TFKC_COUNT( start );
		ALERT( at_console, "TFKILLCAM start victim=%d killer=%d bot=%d weapon=%d window=%.1f\n", vi, ki, ( killer->pev->flags & FL_FAKECLIENT ) ? 1 : 0, weaponId, b.length());
	}
	else if( f.enabled )
		ALERT( at_console, "TFKILLCAM skip-none why=%s\n", SkipName( why ));

	// TDM / FFA: the kill that reaches the limit is the final one
	if( f.enabled && f.multiplayer && killer && killer != victim && !npc && !bomb && history >= kMinWindow && !g_finalActive && g_pGameRules->Mode()->IsMatchWinningKill( killer ))
	{
		bool anyHuman = false;
		for( int i = 1; i <= gpGlobals->maxClients; i++ ) if( IsHuman( PlayerAt( i ))) anyHuman = true;
		if( anyHuman ) StartFinalFor( ki, vi, weaponId, now, true );
	}
}

bool Holds( const CBasePlayer *pl )
{
	const int i = Idx( pl );
	return i > 0 && i < kMaxSlots && g_view[i].build >= 0;
}

bool InKillcam( const edict_s *host )
{
	const int i = ENTINDEX( const_cast<edict_t *>( host ));
	return i > 0 && i < kMaxSlots && g_view[i].build >= 0 && g_build[g_view[i].build].used;
}

bool Watching( const edict_s *host )
{
	const int i = ENTINDEX( const_cast<edict_t *>( host ));
	if( i < 1 || i >= kMaxSlots ) return false;
	const Viewer &v = g_view[i];
	return v.build >= 0 && v.playing && !v.skipped && g_build[v.build].used;
}

int WatcherEdicts( edict_s **out, int cap )
{
	int n = 0;
	for( int i = 1; i < kMaxSlots && i <= gpGlobals->maxClients && n < cap; i++ )
	{
		const Viewer &v = g_view[i];
		if( v.build < 0 || !v.playing || v.skipped || !g_build[v.build].used ) continue;
		edict_t *e = INDEXENT( i );
		if( e && !e->free ) out[n++] = e;
	}
	return n;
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
	StartFinalFor( g_last.killer, g_last.victim, g_last.weaponId, g_last.time, false );
}

void Frame( void )
{
	g_frame++;
	g_tracesThisFrame = 0;
	const float now = gpGlobals->time;
	if( now >= g_nextRecord )
	{
		g_nextRecord = now + 1.0f / kRecordHz;
		for( int i = 1; i <= gpGlobals->maxClients && i < kMaxSlots; i++ )
		{
			CBasePlayer *p = PlayerAt( i );
			if( p && Connected( p ) && p->pev->modelindex ) Record( p, i, now );
		}
	}

#ifdef TF_DEV_TESTS
	if( g_burst.active )
	{
		CBasePlayer *kb = PlayerAt( g_burst.killer ), *vb = PlayerAt( g_burst.victim );
		if( !kb || !vb || !kb->IsAlive() || !vb->IsAlive()) g_burst.active = false;
		else if( now >= g_burst.until )
		{
			g_burst.active = false;
			vb->pev->takedamage = DAMAGE_AIM;	// P15ca.18: `near` made him immune until this staged kill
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
		for( int c = 0; c < kMaxChunksPerFrame && v.next < (int)b.chunks.size(); c++ )
		{
			SendBytes( p, &b.chunks[v.next][0], (int)b.chunks[v.next].size());
			v.next++;
		}
		const bool streamDone = v.next >= (int)b.chunks.size();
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
			ALERT( at_console, final ? "TFKILLCAM final play viewer=%d\n" : "TFKILLCAM play victim=%d\n", i );
		}
		if( v.playing && now >= v.endAt )
		{
			if( final ) { if( !v.skipped ) { ALERT( at_console, "TFKILLCAM final stop viewer=%d why=end\n", i ); SendStop( p, 0 ); } v.skipped = true; }
			else StopViewer( i, "end", true );
		}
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
void Kill( CBasePlayer *killer, CBasePlayer *victim )
{
	victim->pev->takedamage = DAMAGE_AIM;
	victim->m_LastHitGroup = HITGROUP_CHEST;
	victim->m_iTfDamageHitgroup = HITGROUP_CHEST;
	victim->TakeDamage( killer->pev, killer->pev, 1000.0f, DMG_BULLET );
}
void Cmd_Test_f( void )
{
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	bool ok = true;
	const char *what = "";
	if( !strcmp( stage, "kill" ))
	{
		CBasePlayer *h = FirstHuman();
		CBasePlayer *b = EnemyBot( h );
		if( !h || !b ) { ok = false; what = "needs an alive human and an alive bot"; }
		else
		{
			g_cnt = Counters();
			if( CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "burst" ))
			{
				g_burst.active = true; g_burst.killer = Idx( b ); g_burst.victim = Idx( h ); g_burst.until = gpGlobals->time + 2.5f; g_burst.nextShot = 0.0f;
			}
			else
				Kill( b, h );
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
			g_live.active = true; g_live.always = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "always" );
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
	else if( !strcmp( stage, "final" ))
	{
		CBasePlayer *b = EnemyBot( nullptr );
		if( !b ) { ok = false; what = "needs an alive bot"; }
		else
		{
			g_cnt = Counters();
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CBasePlayer *p = PlayerAt( i );
				if( p && p != b && p->IsAlive() && !tf_teams::SameTeam( p->m_tfTeam, b->m_tfTeam )) Kill( b, p );
			}
		}
	}
	else if( !strcmp( stage, "check" ))
	{
		if( g_cnt.start < 1 ) { ok = false; what = "no killcam started"; }
		else if( g_cnt.build < 1 ) { ok = false; what = "no killcam built"; }
		else if( g_cnt.play < 1 ) { ok = false; what = "no killcam played"; }
		else if( g_cnt.stopEnd + g_cnt.stopSkip < 1 ) { ok = false; what = "no killcam stopped"; }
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
	else { ok = false; what = "usage: tf_test_killcam <kill|final|check|checkfinal|checknone|reset>"; }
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
