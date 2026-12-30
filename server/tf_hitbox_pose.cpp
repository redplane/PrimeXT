/*
tf_hitbox_pose.cpp - Tactical Force P15ct.9: see tf_hitbox_pose.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "studio.h"
#include "matrix.h"
#include "mathlib.h"
#include "bs_defs.h"
#include "r_studioint.h"
#include "entity_state.h"
#include "usercmd.h"
#include "tf_drawn_pose.h"
#include "tf_drawn_view.h"
#include "tf_hitbox_lag.h"
#include "tf_hitbox_rules.h"
#include "tf_hitbox_pose.h"
#include <chrono>
#include <string.h>
#include <stdio.h>
#include <math.h>

extern server_studio_api_t IEngineStudio;	// server/animation.cpp

namespace tf_hitbox_pose
{
namespace
{
using tf_drawn_view::Received;
typedef decltype( sv_blending_interface_t::SV_StudioSetupBones ) SetupBonesFn;

constexpr int kRing = 128;
constexpr int kMaxStates = 24;		// states of one target a reconstruction reads (at 60 packets a second about 0.4 s)
constexpr int kMemoWays = 4;
constexpr int kMaxModels = 8;
constexpr double kMaxStale = 0.5;	// a target not sent to the shooter for this long is posed at the current state

double RealNow( void ) { return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- the engine hook
SetupBonesFn g_engineFn = nullptr;
float ( *g_transform )[3][4] = nullptr;
float ( *g_bones )[MAXSTUDIOBONES][3][4] = nullptr;
bool g_installed = false;

// ---- the histories (D4)
struct Hist
{
	Received r[kRing];
	unsigned frame[kRing];
	int head = 0, count = 0;
	const Received &At( int back ) const { return r[( head - 1 - back + kRing * 2 ) % kRing]; }
	unsigned FrameAt( int back ) const { return frame[( head - 1 - back + kRing * 2 ) % kRing]; }
};
struct ViewSnap { double real, game; unsigned mask; unsigned frame; };
struct View
{
	ViewSnap s[kRing];
	int head = 0, count = 0;
	ViewSnap &At( int back ) { return s[( head - 1 - back + kRing * 2 ) % kRing]; }
};
Hist g_hist[33];
View g_view[33];
unsigned g_frame = 0;
double g_frameGame = 0.0;

// ---- per model data
struct ModelData
{
	const studiohdr_t *hdr = nullptr;
	bool tried = false, ok = false;
	int skipLast = 0;
	tf_drawn_view::SeqInfo *seqs = nullptr;
	tf_drawn_view::ModelInfo info;
	tf_drawn_pose::Reach reach = { 0, 0, 0 };
	bool loggedUnsupported = false;
};
ModelData g_models[kMaxModels];
int g_modelCount = 0;
CStudioBoneSetup *g_bs = nullptr;		// one bone setup (its arrays are large)

CStudioBoneSetup &Bs( void )
{
	if( !g_bs )
		g_bs = new CStudioBoneSetup();
	return *g_bs;
}

void FreeModels( void )
{
	for( int i = 0; i < g_modelCount; i++ )
		delete[] g_models[i].seqs;
	for( int i = 0; i < kMaxModels; i++ )
		g_models[i] = ModelData();
	g_modelCount = 0;
}

void BuildModel( ModelData &m )
{
	m.tried = true;
	const studiohdr_t *hdr = m.hdr;
	if( !hdr || hdr->ident != IDSTUDIOHEADER || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES || hdr->numseq <= 0 || hdr->numhitboxes <= 0 || hdr->hitboxindex <= 0 )
		return;
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	int groups[128];
	const int nb = hdr->numhitboxes < 128 ? hdr->numhitboxes : 128;
	for( int i = 0; i < nb; i++ )
		groups[i] = hb[i].group;
	m.skipLast = tf_hitbox_rules::SkipLastBox( groups, nb );
	if( !tf_drawn_pose::Supported( hdr, 0, 0 ))
	{
		if( !m.loggedUnsupported )
		{
			m.loggedUnsupported = true;
			ALERT( at_console, "TFHITBOX pose-unsupported model=%s\n", hdr->name );
		}
		return;
	}
	CStudioBoneSetup &bs = Bs();
	static float defaults[MAXSTUDIOPOSEPARAM];
	bs.SetStudioPointers( (studiohdr_t *)hdr, defaults );
	bs.CalcDefaultPoseParameters( defaults );
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	m.seqs = new tf_drawn_view::SeqInfo[hdr->numseq];
	for( int s = 0; s < hdr->numseq; s++ )
	{
		tf_drawn_view::SeqInfo &si = m.seqs[s];
		memset( &si, 0, sizeof( si ));
		if( sd[s].seqgroup != 0 )
			continue;
		si.maxFrame = bs.LocalMaxFrame( s );
		si.fps = bs.LocalFPS( s );
		si.looping = FBitSet( sd[s].flags, STUDIO_LOOPING ) != 0;
		si.snap = FBitSet( sd[s].flags, STUDIO_SNAP ) != 0;
		si.fadeIn = sd[s].fadeintime;
		si.fadeOut = sd[s].fadeouttime;
	}
	m.info.seqs = m.seqs;
	m.info.numSeq = hdr->numseq;
	m.info.hasPoseParams = bs.CountPoseParameters() > 0;
	m.info.numCtrls = 0;
	const mstudiobonecontroller_t *bc = (const mstudiobonecontroller_t *)( (const byte *)hdr + hdr->bonecontrollerindex );
	for( int j = 0; j < hdr->numbonecontrollers && m.info.numCtrls < tf_drawn_view::kMaxCtrl; j++ )
	{
		if( bc[j].index == STUDIO_MOUTH || bc[j].index >= MAXSTUDIOCONTROLLERS )
			continue;
		tf_drawn_view::CtrlInfo &c = m.info.ctrls[m.info.numCtrls++];
		c.index = bc[j].index;
		c.j = j;
		c.rloop = FBitSet( bc[j].type, STUDIO_RLOOP ) != 0;
	}
	m.reach = tf_drawn_pose::ComputeReach( hdr, bs );
	m.ok = true;
}

ModelData *ModelFor( const studiohdr_t *hdr )
{
	if( !hdr )
		return nullptr;
	for( int i = 0; i < g_modelCount; i++ )
		if( g_models[i].hdr == hdr )
			return &g_models[i];
	if( g_modelCount >= kMaxModels )
		return nullptr;
	ModelData &m = g_models[g_modelCount++];
	m = ModelData();
	m.hdr = hdr;
	BuildModel( m );
	return &m;
}

// ---- who is a player the hook poses
CBasePlayer *LivingPlayer( const edict_t *e )
{
	if( !e || !( e->v.flags & ( FL_CLIENT | FL_FAKECLIENT )))
		return nullptr;
	const int idx = ENTINDEX( (edict_t *)e );
	if( idx < 1 || idx > gpGlobals->maxClients )
		return nullptr;
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( idx );
	if( !pl || !pl->IsPlayer() || pl->pev != &e->v )
		return nullptr;
	if( e->v.deadflag != DEAD_NO || ( e->v.flags & FL_SPECTATOR ) || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ))
		return nullptr;
	return pl;
}

// ---- the contexts (D3)
struct Ctx
{
	bool rewind = false;
	int id = 0;
	int shooter = 0;
	double clientReal = 0.0, rootReal = 0.0;
	float lerp = 0.0f, push = 0.0f;
};
Ctx g_ctx;
int g_ctxCounter = 0;

struct Scope
{
	bool active = false;
	bool cand[33] = {};
	bool expand[33] = {};
	float reachH[33] = {}, reachZMin[33] = {}, reachZMax[33] = {};
} g_scope;

#ifdef TF_DEV_TESTS
cvar_t g_cvPose = { "tf_dev_hitbox_pose", "drawn", 0 };
cvar_t g_cvCost = { "tf_dev_hitbox_cost", "0", 0 };
cvar_t g_cvNoSpread = { "tf_dev_hitbox_nospread", "0", 0 };	// 1 = every bullet flies exactly along the crosshair	// > 0: a TFHITBOX cost line every 5 s
Stats g_stats = {};
bool g_forceEngine = false;
double g_frameHookUs = 0.0;
float g_frameRing[2048];
int g_frameRingCount = 0, g_frameRingHead = 0;
double g_nextCost = 0.0, g_costStart = 0.0;
int g_costFrames = 0;
#endif

bool EngineModeNow( void )
{
#ifdef TF_DEV_TESTS
	if( g_forceEngine )
		return true;
	return g_cvPose.string && g_cvPose.string[0] == 'e';
#else
	return false;
#endif
}

void CurrentState( CBasePlayer *pl, const Vector &origin, Received &r )
{
	memset( &r, 0, sizeof( r ));
	r.time = g_frameGame;
	r.animtime = pl->pev->animtime;
	r.frame = pl->pev->frame;
	r.framerate = pl->pev->framerate;
	r.sequence = pl->pev->sequence;
	r.gaitSequence = pl->pev->gaitsequence;
	r.gaitFrame = pl->pev->fuser1;
	r.blending[0] = pl->pev->blending[0];
	r.blending[1] = pl->pev->blending[1];
	for( int i = 0; i < 4; i++ ) r.controller[i] = pl->pev->controller[i];
	for( int i = 0; i < 12; i++ ) r.poseParams[i] = pl->m_flPoseParameter[i];
	for( int k = 0; k < 3; k++ ) { r.origin[k] = origin[k]; r.angles[k] = pl->pev->angles[k]; }
	r.noInterp = FBitSet( pl->pev->effects, EF_NOINTERP ) != 0;
	r.ducked = FBitSet( pl->pev->flags, FL_DUCKING ) != 0;
}

// ---- the memo (D6): a 4-entry LRU per player keyed by (context id, a hash of the state used)
struct MemoEntry { unsigned long long key = 0; int n = 0; unsigned age = 0; bool valid = false; matrix3x4 bones[MAXSTUDIOBONES]; };
MemoEntry g_memo[33][kMemoWays];
unsigned g_memoClock = 0;

unsigned long long Fnv( const void *data, size_t n, unsigned long long h = 1469598103934665603ull )
{
	const unsigned char *p = (const unsigned char *)data;
	for( size_t i = 0; i < n; i++ ) { h ^= p[i]; h *= 1099511628211ull; }
	return h;
}

unsigned long long KeyFor( CBasePlayer *pl, const Vector &origin, bool rewind )
{
	const int slot = ENTINDEX( pl->edict());
	if( rewind )
	{
		const int ids[3] = { g_ctx.id, g_ctx.shooter, slot };
		unsigned long long h = Fnv( ids, sizeof( ids ));
		const float o[3] = { origin.x, origin.y, origin.z };
		return Fnv( o, sizeof( o ), h );
	}
	Received r;
	CurrentState( pl, origin, r );
	r.time = 0.0;
	return Fnv( &r, sizeof( r ), 7 );
}

// the history states one shooter's client had received of one target by its time C (oldest first); returns the count (0 = none recent enough)
int Received_( int shooter, int target, double &clientGame, double &rootGame, Received *out )
{
	View &v = g_view[shooter];
	Hist &h = g_hist[target];
	if( v.count == 0 || h.count == 0 )
		return 0;
	// the newest snapshot the client had by C fixes where its clock stood
	int base = -1;
	for( int b = 0; b < v.count; b++ )
		if( v.At( b ).real <= g_ctx.clientReal ) { base = b; break; }
	if( base < 0 )
		return 0;
	const ViewSnap &bs = v.At( base );
	clientGame = bs.game + ( g_ctx.clientReal - bs.real );
	rootGame = clientGame - g_ctx.lerp + g_ctx.push;
	int n = 0;
	double newestReal = -1.0;
	Received tmp[kMaxStates];
	int hb = 0;
	for( int b = base; b < v.count && n < kMaxStates; b++ )
	{
		const ViewSnap &s = v.At( b );
		if( !( s.mask & ( 1u << target )))
			continue;
		while( hb < h.count && h.FrameAt( hb ) > s.frame ) hb++;
		if( hb >= h.count || h.FrameAt( hb ) != s.frame )
			continue;
		tmp[n++] = h.At( hb );
		if( newestReal < 0.0 ) newestReal = s.real;
	}
	if( n == 0 || newestReal < g_ctx.clientReal - kMaxStale )
		return 0;
	for( int i = 0; i < n; i++ )
		out[i] = tmp[n - 1 - i];
	return n;
}

bool BuildInputs( CBasePlayer *pl, const Vector &origin, ModelData &m, bool rewind, tf_drawn_pose::Inputs &in )
{
	if( rewind )
	{
		Received st[kMaxStates];
		double cg = 0.0, rg = 0.0;
		const int n = Received_( g_ctx.shooter, ENTINDEX( pl->edict()), cg, rg, st );
		if( n > 0 && tf_drawn_view::Reconstruct( st, n, cg, rg, m.info, in ))
			return true;	// the origin is the client's own interpolation of the states it received (not the engine's rewound one: it ignores the commands' place in their packet)
	}
	Received cur;
	CurrentState( pl, origin, cur );
	return tf_drawn_view::FromCurrent( cur, m.info, in );
}

void FarPose( const studiohdr_t *hdr, matrix3x4 *world )
{
	for( int i = 0; i < hdr->numbones; i++ )
		world[i] = matrix3x4( Vector( 0.0f, 0.0f, -1000000.0f ), Vector( 0, 0, 0 ), 1.0f );
}

// the hit-test pose of a player in a context; the number of bones, 0 when the model is unsupported
int PoseIn( CBasePlayer *pl, const Vector &origin, bool useCtx, matrix3x4 *world, int max )
{
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	ModelData *m = ModelFor( hdr );
	if( !m || !m->ok || max < hdr->numbones )
		return 0;
	const int slot = ENTINDEX( pl->edict());
	const bool rewind = useCtx && g_ctx.rewind && g_ctx.shooter != slot;
#ifdef TF_DEV_TESTS
	const double t0 = RealNow();
#endif
	if( useCtx && g_scope.active && slot >= 1 && slot <= 32 && !g_scope.cand[slot] )
	{
		FarPose( hdr, world );
#ifdef TF_DEV_TESTS
		g_stats.farPoses++;
#endif
		return hdr->numbones;
	}
	const unsigned long long key = KeyFor( pl, origin, rewind );
	MemoEntry *ways = slot >= 1 && slot <= 32 ? g_memo[slot] : nullptr;
	if( ways )
		for( int w = 0; w < kMemoWays; w++ )
			if( ways[w].valid && ways[w].key == key && ways[w].n == hdr->numbones )
			{
				ways[w].age = ++g_memoClock;
				memcpy( world, ways[w].bones, sizeof( matrix3x4 ) * hdr->numbones );
#ifdef TF_DEV_TESTS
				g_stats.memoHits++;
#endif
				return hdr->numbones;
			}
	tf_drawn_pose::Inputs in;
	if( !BuildInputs( pl, origin, *m, rewind, in ) || !tf_drawn_pose::Build( hdr, Bs(), in, world, max ))
		return 0;
	if( ways )
	{
		int victim = 0;
		for( int w = 0; w < kMemoWays; w++ )
		{
			if( !ways[w].valid ) { victim = w; break; }
			if( ways[w].age < ways[victim].age ) victim = w;
		}
		ways[victim].valid = true;
		ways[victim].key = key;
		ways[victim].n = hdr->numbones;
		ways[victim].age = ++g_memoClock;
		memcpy( ways[victim].bones, world, sizeof( matrix3x4 ) * hdr->numbones );
	}
#ifdef TF_DEV_TESTS
	if( rewind ) g_stats.buildsRewind++; else g_stats.buildsNow++;
	const double us = ( RealNow() - t0 ) * 1e6;
	g_stats.usTotal += us;
	if( us > g_stats.usMax ) g_stats.usMax = us;
#endif
	return hdr->numbones;
}

// ---- the blending function the engine calls
void WriteEngine( const studiohdr_t *hdr, const matrix3x4 *world, const Vector &origin, const float angles[3] )
{
	for( int i = 0; i < hdr->numbones; i++ )
		for( int r = 0; r < 3; r++ )
			for( int c = 0; c < 4; c++ )
				( *g_bones )[i][r][c] = world[i].mat[c][r];
	const matrix3x4 root( origin, Vector( 0.0f, angles[1], angles[2] ), 1.0f );
	for( int r = 0; r < 3; r++ )
		for( int c = 0; c < 4; c++ )
			( *g_transform )[r][c] = root.mat[c][r];
}

// the pass-through memo (D6): the engine's own cache is off, NPCs, hostages and weapons keep the engine pose and get a memo
struct PassEntry { unsigned long long key = 0; bool valid = false; int n = 0; unsigned age = 0; float bones[MAXSTUDIOBONES][3][4]; float transform[3][4]; };
PassEntry g_pass[16];
unsigned g_passClock = 0;

void PassThrough( struct model_s *mod, float frame, int sequence, const vec3_t angles, const vec3_t origin, const byte *pcontroller, const byte *pblending, int iBone, const edict_t *pEdict )
{
	const studiohdr_t *hdr = (const studiohdr_t *)IEngineStudio.Mod_Extradata( mod );
	const bool memoable = iBone == -1 && hdr && hdr->numbones > 0 && hdr->numbones <= MAXSTUDIOBONES && g_installed && !EngineModeNow();
	unsigned long long key = 0;
	if( memoable )
	{
		key = Fnv( &mod, sizeof( mod ));
		key = Fnv( &frame, sizeof( frame ), key );
		key = Fnv( &sequence, sizeof( sequence ), key );
		key = Fnv( angles, sizeof( float ) * 3, key );
		key = Fnv( origin, sizeof( float ) * 3, key );
		if( pcontroller ) key = Fnv( pcontroller, 4, key );
		if( pblending ) key = Fnv( pblending, 2, key );
		for( int i = 0; i < 16; i++ )
			if( g_pass[i].valid && g_pass[i].key == key && g_pass[i].n == hdr->numbones )
			{
				g_pass[i].age = ++g_passClock;
				memcpy( *g_bones, g_pass[i].bones, sizeof( float ) * 12 * hdr->numbones );
				memcpy( *g_transform, g_pass[i].transform, sizeof( g_pass[i].transform ));
				return;
			}
	}
	g_engineFn( mod, frame, sequence, angles, origin, pcontroller, pblending, iBone, pEdict );
	if( memoable )
	{
		int victim = 0;
		for( int i = 0; i < 16; i++ )
		{
			if( !g_pass[i].valid ) { victim = i; break; }
			if( g_pass[i].age < g_pass[victim].age ) victim = i;
		}
		g_pass[victim].valid = true;
		g_pass[victim].key = key;
		g_pass[victim].n = hdr->numbones;
		g_pass[victim].age = ++g_passClock;
		memcpy( g_pass[victim].bones, *g_bones, sizeof( float ) * 12 * hdr->numbones );
		memcpy( g_pass[victim].transform, *g_transform, sizeof( g_pass[victim].transform ));
	}
}

void HookBody( struct model_s *mod, float frame, int sequence, const vec3_t angles, const vec3_t origin, const byte *pcontroller, const byte *pblending, int iBone, const edict_t *pEdict )
{
	CBasePlayer *pl = EngineModeNow() ? nullptr : LivingPlayer( pEdict );
	if( pl )
	{
		const studiohdr_t *hdr = (const studiohdr_t *)IEngineStudio.Mod_Extradata( mod );
		if( hdr && hdr == (const studiohdr_t *)GET_MODEL_PTR( pl->edict()))
		{
			static matrix3x4 world[MAXSTUDIOBONES];
			const Vector org( origin[0], origin[1], origin[2] );
			if( PoseIn( pl, org, true, world, MAXSTUDIOBONES ) == hdr->numbones )
			{
				WriteEngine( hdr, world, org, pl->pev->angles );
				return;
			}
		}
	}
	PassThrough( mod, frame, sequence, angles, origin, pcontroller, pblending, iBone, pEdict );
}

void Hook( struct model_s *mod, float frame, int sequence, const vec3_t angles, const vec3_t origin, const byte *pcontroller, const byte *pblending, int iBone, const edict_t *pEdict )
{
#ifdef TF_DEV_TESTS
	const double t0 = RealNow();
	HookBody( mod, frame, sequence, angles, origin, pcontroller, pblending, iBone, pEdict );
	g_frameHookUs += ( RealNow() - t0 ) * 1e6;
#else
	HookBody( mod, frame, sequence, angles, origin, pcontroller, pblending, iBone, pEdict );
#endif
}

sv_blending_interface_t g_iface = { SV_BLENDING_INTERFACE_VERSION, Hook };

struct BatchState { double lastCmd = 0.0, start = 0.0, gap = 0.016, cum = 0.0; int ping[48] = {}; int pings = 0, pingHead = 0; float rtt = 0.0f; float frameMs = 16.0f; };
BatchState g_batch[33];

// the lag compensation inputs of one command
bool ShouldRewind( CBasePlayer *shooter, const usercmd_t *cmd, tf_hitbox_lag::Out &out )
{
	edict_t *e = shooter->edict();
	tf_hitbox_lag::In in;
	memset( &in, 0, sizeof( in ));
	in.maxClients = gpGlobals->maxClients;
	in.gameAllows = true;
	in.svUnlag = CVAR_GET_FLOAT( "sv_unlag" );
	in.fakeClient = FBitSet( e->v.flags, FL_FAKECLIENT ) != 0;
	in.spawned = true;
	char *info = g_engfuncs.pfnGetInfoKeyBuffer( e );
	in.clientLc = info && atoi( g_engfuncs.pfnInfoKeyValue( info, "cl_lc" )) != 0;
	int ping = 0, loss = 0;
	g_engfuncs.pfnGetPlayerStats( e, &ping, &loss );
	in.latency = ping * 0.001f;
	in.lerpMsec = cmd ? (float)cmd->lerp_msec : 0.0f;
	int rate = info ? atoi( g_engfuncs.pfnInfoKeyValue( info, "cl_updaterate" )) : 0;
	if( rate <= 0 ) rate = 20;
	double interval = 1.0 / rate;
	const float maxRate = CVAR_GET_FLOAT( "sv_maxupdaterate" ), minRate = CVAR_GET_FLOAT( "sv_minupdaterate" );
	if( maxRate != 0.0f && interval < 1.0f / maxRate ) interval = 1.0f / maxRate;
	if( minRate != 0.0f && interval > 1.0f / minRate ) interval = 1.0f / minRate;
	in.updateInterval = (float)interval;
	in.maxUnlag = CVAR_GET_FLOAT( "sv_maxunlag" );
	in.unlagPush = CVAR_GET_FLOAT( "sv_unlagpush" );
	in.now = RealNow();
	// the commands of one packet arrive together and run back to back: the first is older than the last by the rest of the packet (the engine's rewind ignores it and drifts by half a packet)
	{
		const int slot = ENTINDEX( e );
		if( slot >= 1 && slot <= 32 )
		{
			BatchState &b = g_batch[slot];
			if( in.now - b.lastCmd > 0.0015 )
			{
				if( b.start > 0.0 && in.now - b.start < 0.2 )
					b.gap = in.now - b.start;
				b.start = in.now;
				b.cum = 0.0;
				// the engine's latency is the ack delay of the newest acknowledged frame less one update interval, read once per packet: noisy, and clipped at 0 below an update interval. The round
				// trip is what the quickest acks of the last two seconds show (the ack of a frame is held back by the client until its next packet): the minimum of the recent samples, plus the
				// interval the engine took off; a minimum of 0 means the round trip is shorter than an update interval (loopback, a LAN): taken as 0
				b.ping[b.pingHead] = ping;
				b.pingHead = ( b.pingHead + 1 ) % 48;
				if( b.pings < 48 ) b.pings++;
				int mn = b.ping[0];
				for( int i = 1; i < b.pings; i++ )
					if( b.ping[i] < mn ) mn = b.ping[i];
				b.rtt = mn > 0 ? mn * 0.001f + in.updateInterval : 0.0f;
			}
			// a packet reaches the client's game code at its next frame, and the command made then is what the player aims with: one client frame of delay at least, whatever the wire
			in.latency = b.rtt > b.frameMs * 0.001f ? b.rtt : b.frameMs * 0.001f;
			if( cmd && cmd->msec > 0 && cmd->msec < 100 )
				b.frameMs += ( cmd->msec - b.frameMs ) * 0.05f;	// the client's frame time (a command per client frame)
			b.cum += ( cmd ? cmd->msec : 0 ) * 0.001;
			b.lastCmd = in.now;
			const double rest = ( b.gap < 0.1 ? b.gap : 0.1 ) - b.cum;
			in.batchAge = rest > 0.0 ? (float)rest : 0.0f;
		}
	}
	out = tf_hitbox_lag::Times( in );
	g_ctx.lerp = in.lerpMsec * 0.001f;
	if( g_ctx.lerp > 0.1f ) g_ctx.lerp = 0.1f;
	if( g_ctx.lerp < in.updateInterval ) g_ctx.lerp = in.updateInterval;
	g_ctx.push = in.unlagPush;
	return out.rewind;
}

// the model key of a precached player model path
const char *const kPlayerKeys[] = { "terror", "sas", "vip", "zombie" };
}

void Install( struct sv_blending_interface_s **pinterface, float ( *transform )[3][4], float ( *bones )[128][3][4] )
{
	if( !pinterface || !*pinterface || !( *pinterface )->SV_StudioSetupBones )
		return;
	g_engineFn = ( *pinterface )->SV_StudioSetupBones;
	g_transform = transform;
	g_bones = (float ( * )[MAXSTUDIOBONES][3][4])bones;
	*pinterface = &g_iface;
	g_installed = true;
}

void MapStart( void )
{
	FreeModels();
	for( int i = 0; i < 33; i++ )
	{
		g_hist[i].head = g_hist[i].count = 0;
		g_view[i].head = g_view[i].count = 0;
		for( int w = 0; w < kMemoWays; w++ ) g_memo[i][w].valid = false;
	}
	for( int i = 0; i < 16; i++ ) g_pass[i].valid = false;
	g_ctx = Ctx();
	g_scope = Scope();
	g_frame = 0;
	if( g_installed && !EngineModeNow())
		CVAR_SET_FLOAT( "r_studiocache", 0.0f );
	ALERT( at_console, "TFHITBOX setup hook=%s studiocache=%g clienttrace=%g%s\n", g_installed ? "on" : "off", CVAR_GET_FLOAT( "r_studiocache" ), CVAR_GET_FLOAT( "sv_clienttrace" ),
		CVAR_GET_FLOAT( "sv_clienttrace" ) == 0.0f ? " WARNING: sv_clienttrace 0 traces players by their box only" : "" );
	// one line per player model: its boxes and the CS shield box rule (the header is read from the file: no entity needed)
	for( const char *key : kPlayerKeys )
	{
		char path[96];
		snprintf( path, sizeof( path ), "models/player/%s/%s.mdl", key, key );
		int len = 0;
		byte *data = LOAD_FILE( path, &len );
		if( !data )
			continue;
		const studiohdr_t *hdr = (const studiohdr_t *)data;
		if( len > (int)sizeof( studiohdr_t ) && hdr->ident == IDSTUDIOHEADER && hdr->numhitboxes > 0 && hdr->hitboxindex > 0 && hdr->hitboxindex + hdr->numhitboxes * (int)sizeof( mstudiobbox_t ) <= len )
		{
			const mstudiobbox_t *hb = (const mstudiobbox_t *)( data + hdr->hitboxindex );
			int groups[128];
			const int nb = hdr->numhitboxes < 128 ? hdr->numhitboxes : 128;
			for( int i = 0; i < nb; i++ ) groups[i] = hb[i].group;
			ALERT( at_console, "TFHITBOX model=%s boxes=%d last-group=%d skip-last=%d%s\n", key, hdr->numhitboxes, groups[nb - 1], tf_hitbox_rules::SkipLastBox( groups, nb ),
				tf_hitbox_rules::ShieldBoxNotLast( groups, nb ) ? " shield-box-not-last" : "" );
		}
		FREE_FILE( data );
	}
}

void Frame( void )
{
	// sv_clienttrace scales every player hit box (the stock Half-Life server.cfg sets 3.5: boxes 1.75 u fatter on every side, and 0 traces a box only): the boxes are traced as drawn, at 1
	static unsigned lastCheck = 0;
	if( g_installed && !EngineModeNow() && ( g_frame - lastCheck >= 60 || g_frame < lastCheck ))
	{
		lastCheck = g_frame;
		const float ct = CVAR_GET_FLOAT( "sv_clienttrace" );
		if( ct != 1.0f )
		{
			ALERT( at_console, "TFHITBOX clienttrace reset from=%g to=1\n", ct );
			CVAR_SET_FLOAT( "sv_clienttrace", 1.0f );
		}
	}
#ifdef TF_DEV_TESTS
	if( g_frame > 0 )
	{
		g_frameRing[g_frameRingHead] = (float)g_frameHookUs;
		g_frameRingHead = ( g_frameRingHead + 1 ) % 2048;
		if( g_frameRingCount < 2048 ) g_frameRingCount++;
		g_costFrames++;
	}
	g_frameHookUs = 0.0;
	if( g_cvCost.value > 0.0f && RealNow() >= g_nextCost )
	{
		if( g_nextCost > 0.0 && g_frameRingCount > 0 )
		{
			static float sorted[2048];
			double sum = 0.0;
			for( int i = 0; i < g_frameRingCount; i++ ) { sorted[i] = g_frameRing[i]; sum += g_frameRing[i]; }
			for( int i = 1; i < g_frameRingCount; i++ )	// insertion sort of at most 2048 values every 5 s
			{
				const float v = sorted[i];
				int j = i - 1;
				while( j >= 0 && sorted[j] > v ) { sorted[j + 1] = sorted[j]; j--; }
				sorted[j + 1] = v;
			}
			const int builds = g_stats.buildsNow + g_stats.buildsRewind;
			ALERT( at_console, "TFHITBOX cost frames=%d builds-now=%d builds-rewind=%d memo-hits=%d far=%d scoped=%d build-us-avg=%.1f build-us-max=%.1f hook-ms-avg=%.3f hook-ms-p99=%.3f hook-ms-max=%.3f frame-ms-avg=%.3f mode=%s\n",
				g_costFrames, g_stats.buildsNow, g_stats.buildsRewind, g_stats.memoHits, g_stats.farPoses, g_stats.scoped, builds ? g_stats.usTotal / builds : 0.0, g_stats.usMax,
				sum / g_frameRingCount / 1000.0, sorted[(int)( ( g_frameRingCount - 1 ) * 0.99 )] / 1000.0, sorted[g_frameRingCount - 1] / 1000.0, g_costFrames ? ( RealNow() - g_costStart ) * 1000.0 / g_costFrames : 0.0, EngineModeNow() ? "engine" : "drawn" );
			g_stats = Stats();
			g_costStart = RealNow();
			g_costFrames = 0;
			g_frameRingCount = g_frameRingHead = 0;
		}
		if( g_nextCost == 0.0 ) g_costStart = RealNow();
		g_nextCost = RealNow() + 5.0;
	}
#endif
	g_frame++;
	g_frameGame = gpGlobals->time;
}

void ClientConnected( int slot )
{
	if( slot < 1 || slot > 32 )
		return;
	g_hist[slot].head = g_hist[slot].count = 0;
	g_view[slot].head = g_view[slot].count = 0;
	for( int w = 0; w < kMemoWays; w++ ) g_memo[slot][w].valid = false;
}

void NoteSent( int viewerSlot, int targetSlot, const entity_state_t &state )
{
	if( viewerSlot < 1 || viewerSlot > 32 || targetSlot < 1 || targetSlot > 32 )
		return;
	View &v = g_view[viewerSlot];
	if( v.count == 0 || v.At( 0 ).frame != g_frame )
	{
		ViewSnap &s = v.s[v.head];
		s.real = RealNow();
		s.game = g_frameGame;
		s.mask = 0;
		s.frame = g_frame;
		v.head = ( v.head + 1 ) % kRing;
		if( v.count < kRing ) v.count++;
	}
	v.At( 0 ).mask |= 1u << targetSlot;
	Hist &h = g_hist[targetSlot];
	if( h.count > 0 && h.FrameAt( 0 ) == g_frame )
		return;	// every viewer of this frame gets the same state
	Received &r = h.r[h.head];
	memset( &r, 0, sizeof( r ));
	r.time = g_frameGame;
	r.animtime = state.animtime;
	r.frame = state.frame;
	r.framerate = state.framerate;
	r.sequence = state.sequence;
	r.gaitSequence = state.gaitsequence;
	r.gaitFrame = state.fuser1;
	r.blending[0] = state.blending[0];
	r.blending[1] = state.blending[1];
	for( int i = 0; i < 4; i++ ) r.controller[i] = state.controller[i];
	r.poseParams[0] = state.vuser1.x; r.poseParams[1] = state.vuser1.y; r.poseParams[2] = state.vuser1.z;
	r.poseParams[3] = state.vuser2.x; r.poseParams[4] = state.vuser2.y; r.poseParams[5] = state.vuser2.z;
	r.poseParams[6] = state.vuser3.x; r.poseParams[7] = state.vuser3.y; r.poseParams[8] = state.vuser3.z;
	r.poseParams[9] = state.vuser4.x; r.poseParams[10] = state.vuser4.y; r.poseParams[11] = state.vuser4.z;
	for( int k = 0; k < 3; k++ ) { r.origin[k] = state.origin[k]; r.angles[k] = state.angles[k]; }
	r.noInterp = FBitSet( state.effects, EF_NOINTERP ) != 0;
	r.ducked = state.usehull != 0;
	h.frame[h.head] = g_frame;
	h.head = ( h.head + 1 ) % kRing;
	if( h.count < kRing ) h.count++;
}

void BeginCommand( CBasePlayer *shooter, const usercmd_t *cmd )
{
	g_ctx.rewind = false;
	if( !shooter || !shooter->IsPlayer())
		return;
	tf_hitbox_lag::Out t;
	if( ShouldRewind( shooter, cmd, t ))
	{
		g_ctx.rewind = true;
		g_ctx.id = ++g_ctxCounter;
		g_ctx.shooter = ENTINDEX( shooter->edict());
		g_ctx.clientReal = t.clientTime;
		g_ctx.rootReal = t.rootTime;
	}
}

void EndCommand( CBasePlayer *shooter )
{
	( void )shooter;
	g_ctx.rewind = false;
}

int PoseFor( CBasePlayer *pl, matrix3x4 *world, int max )
{
	if( !pl || !pl->pev || !world )
		return 0;
	return PoseIn( pl, pl->pev->origin, true, world, max );
}

int PoseNow( CBasePlayer *pl, matrix3x4 *world, int max )
{
	if( !pl || !pl->pev || !world )
		return 0;
	return PoseIn( pl, pl->pev->origin, false, world, max );
}

unsigned long long Key( CBasePlayer *pl )
{
	if( !pl || !pl->pev )
		return 0;
	const int slot = ENTINDEX( pl->edict());
	return KeyFor( pl, pl->pev->origin, g_ctx.rewind && g_ctx.shooter != slot );
}

int SkipLastBoxFor( CBasePlayer *pl )
{
	if( !pl || !pl->pev )
		return 0;
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	ModelData *m = ModelFor( hdr );
	return m ? m->skipLast : 0;
}

bool Expanded( const CBasePlayer *pl, float absMin[3], float absMax[3] )
{
	if( !g_scope.active || !pl || !pl->pev )
		return false;
	const int slot = ENTINDEX( ( (CBasePlayer *)pl )->edict());
	if( slot < 1 || slot > 32 || !g_scope.expand[slot] )
		return false;
	const Vector o = pl->pev->origin;
	absMin[0] = o.x - g_scope.reachH[slot] - 1.0f; absMin[1] = o.y - g_scope.reachH[slot] - 1.0f; absMin[2] = o.z + g_scope.reachZMin[slot] - 1.0f;
	absMax[0] = o.x + g_scope.reachH[slot] + 1.0f; absMax[1] = o.y + g_scope.reachH[slot] + 1.0f; absMax[2] = o.z + g_scope.reachZMax[slot] + 1.0f;
	return true;
}

ShotScope::ShotScope( CBaseEntity *shooter, const Vector *starts, const Vector *ends, int count, float margin )
{
	if( !g_installed || EngineModeNow() || g_scope.active || count <= 0 )
		return;
	g_scope = Scope();
	g_scope.active = true;
	const int self = shooter && shooter->pev ? ENTINDEX( shooter->edict()) : 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		if( i == self )
			continue;
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !LivingPlayer( p->edict()))
			continue;
		const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( p->edict());
		ModelData *m = ModelFor( hdr );
		if( !m || !m->ok )
		{
			g_scope.cand[i] = true;
			continue;
		}
		bool hit = false;
		const float org[3] = { p->pev->origin.x, p->pev->origin.y, p->pev->origin.z };
		for( int s = 0; s < count && !hit; s++ )
		{
			const float a[3] = { starts[s].x, starts[s].y, starts[s].z }, b[3] = { ends[s].x, ends[s].y, ends[s].z };
			hit = tf_hitbox_rules::SegmentMeetsCylinder( a, b, org, m->reach.horizontal + margin, m->reach.zMin - margin, m->reach.zMax + margin );
		}
		if( !hit )
			continue;
		g_scope.cand[i] = true;
		g_scope.reachH[i] = m->reach.horizontal;
		g_scope.reachZMin[i] = m->reach.zMin;
		g_scope.reachZMax[i] = m->reach.zMax;
		const float hullH = 16.0f + 2.0f;
		if( m->reach.horizontal > hullH || org[2] + m->reach.zMin < p->pev->absmin.z - 1.0f || org[2] + m->reach.zMax > p->pev->absmax.z + 1.0f )
		{
			g_scope.expand[i] = true;
			g_engfuncs.pfnSetOrigin( p->edict(), p->pev->origin );	// relink with the widened box (no trigger touch)
#ifdef TF_DEV_TESTS
			g_stats.scoped++;
#endif
		}
	}
}

ShotScope::~ShotScope()
{
	if( !g_scope.active )
		return;
	Scope done = g_scope;
	g_scope = Scope();
	for( int i = 1; i <= 32; i++ )
		if( done.expand[i] )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->pev )
				g_engfuncs.pfnSetOrigin( p->edict(), p->pev->origin );
		}
}

#ifdef TF_DEV_TESTS
void ForceEngine( bool on ) { g_forceEngine = on; }
void Register( void )
{
	CVAR_REGISTER( &g_cvPose );
	CVAR_REGISTER( &g_cvCost );
	CVAR_REGISTER( &g_cvNoSpread );
}
bool EngineMode( void ) { return EngineModeNow(); }
const Stats &GetStats( void ) { return g_stats; }
void ResetStats( void ) { g_stats = Stats(); }
bool ContextRewinds( int &shooter, double &clientReal, double &rootReal ) { shooter = g_ctx.shooter; clientReal = g_ctx.clientReal; rootReal = g_ctx.rootReal; return g_ctx.rewind; }
int ContextId( void ) { return g_ctx.id; }
bool Installed( void ) { return g_installed; }
// the shooter client's clock (game time axis) the active rewind context rebuilds for: the engine's clock at the newest snapshot it had + the time since (-1 when none)
double ContextClientGame( double *ageOut, double *snapGame )
{
	if( !g_ctx.rewind )
		return -1.0;
	View &v = g_view[g_ctx.shooter];
	for( int b = 0; b < v.count; b++ )
		if( v.At( b ).real <= g_ctx.clientReal )
		{
			if( ageOut ) *ageOut = RealNow() - g_ctx.clientReal;
			if( snapGame ) *snapGame = v.At( b ).game;
			return v.At( b ).game + ( g_ctx.clientReal - v.At( b ).real );
		}
	return -1.0;
}
double TestRealNow( void ) { return RealNow(); }
void TestSetContext( int shooter, double clientReal, double rootReal )
{
	g_ctx.rewind = true;
	g_ctx.id = ++g_ctxCounter;
	g_ctx.shooter = shooter;
	g_ctx.clientReal = clientReal;
	g_ctx.rootReal = rootReal;
	g_ctx.lerp = 0.05f;
	g_ctx.push = 0.0f;
}
void TestClearContext( void ) { g_ctx.rewind = false; }
// what the shooter's client had received of the target by clientReal: the count, the newest state's server time, sequence and frame (0 states: the target was not sent in the window)
int TestHistory( int shooter, int target, double clientReal, double *newestGame, int *sequence, float *frame )
{
	const Ctx saved = g_ctx;
	g_ctx.clientReal = clientReal;
	g_ctx.rootReal = clientReal;
	g_ctx.lerp = 0.0f;
	g_ctx.push = 0.0f;
	Received st[kMaxStates];
	double cg = 0.0, rg = 0.0;
	const int n = Received_( shooter, target, cg, rg, st );
	g_ctx = saved;
	if( n > 0 )
	{
		if( newestGame ) *newestGame = st[n - 1].time;
		if( sequence ) *sequence = st[n - 1].sequence;
		if( frame ) *frame = st[n - 1].frame;
	}
	return n;
}
#endif
}
