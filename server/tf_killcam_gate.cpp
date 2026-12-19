/*
tf_killcam_gate.cpp - Tactical Force P15ca.18.3: a killcam shows only the past, see tf_killcam_gate.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_killcam_gate.h"
#include "tf_killcam_server.h"
#include "tf_killcam.h"
#include "pm_defs.h"
#include "pm_shared.h"
#include <string.h>
#include <vector>
#include <string>

namespace tf_killcam_gate
{
namespace
{
constexpr int kMaxWatchers = 32;

// the engine's own functions (the game's g_engfuncs entries are replaced by the wrappers below)
void ( *pEmitSound )( edict_t *, int, const char *, float, float, int, int );
void ( *pEmitAmbient )( edict_t *, const float *, const char *, float, float, int, int );
void ( *pMessageBegin )( int, int, const float *, edict_t * );
void ( *pMessageEnd )( void );
void ( *pWriteByte )( int );
void ( *pWriteChar )( int );
void ( *pWriteShort )( int );
void ( *pWriteLong )( int );
void ( *pWriteAngle )( float );
void ( *pWriteCoord )( float );
void ( *pWriteString )( const char * );
void ( *pWriteEntity )( int );

struct Parked { edict_t *ent; Vector origin; };
Parked g_parked[kMaxWatchers];
int g_numParked = 0;

// the far-away point the watcher's entity is moved to for the length of one engine call: outside the map, so in the solid leaf (cluster -1), which no sound, temp entity or event
// message reaches (SV_CheckClientVisiblity). The entity is never relinked: only v.origin is read by the filter.
const Vector kFar( -2.0e6f, -2.0e6f, -2.0e6f );

// one message being built for a split
enum class Mode { Pass, Park, Split };
Mode g_mode = Mode::Pass;
int g_dest = 0, g_type = 0;
struct Op { int kind; int i; float f; std::string s; };
std::vector<Op> g_ops;

int g_cntSound = 0, g_cntTe = 0, g_cntPvs = 0, g_cntEnt = 0;
float g_nextSummary = 0.0f;
bool g_muted[kMaxWatchers + 1];

void Park( const edict_t *except )
{
	g_numParked = 0;
	edict_t *w[kMaxWatchers];
	const int n = tf_killcam_server::WatcherEdicts( w, kMaxWatchers );
	for( int k = 0; k < n; k++ )
	{
		if( w[k] == except ) continue;	// the sound of his own entity stays where it is
		g_parked[g_numParked].ent = w[k];
		g_parked[g_numParked].origin = w[k]->v.origin;
		g_numParked++;
		w[k]->v.origin = kFar;
	}
}

void Unpark( void )
{
	for( int k = 0; k < g_numParked; k++ ) g_parked[k].ent->v.origin = g_parked[k].origin;
	g_numParked = 0;
}

#ifdef TF_DEV_TESTS
cvar_t g_cvPresent = { "tf_dev_killcam_present", "0", 0 };	// test build: 1 = the live game is let through to the watcher (the behaviour before P15ca.18.3), to compare in one run
bool Off( void ) { return g_cvPresent.value != 0.0f; }
#else
bool Off( void ) { return false; }
#endif

bool AnyWatcher( void )
{
	if( Off()) return false;
	edict_t *w[1];
	return tf_killcam_server::WatcherEdicts( w, 1 ) > 0;
}

void EmitSoundGate( edict_t *entity, int channel, const char *sample, float volume, float attenuation, int fFlags, int pitch )
{
	if( !AnyWatcher())
	{
		pEmitSound( entity, channel, sample, volume, attenuation, fFlags, pitch );
		return;
	}
	Park( entity );
	g_cntSound++;
	ALERT( at_aiconsole, "TFKCGATE sound parked=%d ent=%d chan=%d %s\n", g_numParked, entity ? ENTINDEX( entity ) : 0, channel, sample ? sample : "" );
	pEmitSound( entity, channel, sample, volume, attenuation, fFlags, pitch );
	Unpark();
}

void EmitAmbientGate( edict_t *entity, const float *pos, const char *samp, float vol, float attenuation, int fFlags, int pitch )
{
	if( !AnyWatcher())
	{
		pEmitAmbient( entity, pos, samp, vol, attenuation, fFlags, pitch );
		return;
	}
	Park( entity );
	g_cntSound++;
	ALERT( at_aiconsole, "TFKCGATE ambient parked=%d %s\n", g_numParked, samp ? samp : "" );
	pEmitAmbient( entity, pos, samp, vol, attenuation, fFlags, pitch );
	Unpark();
}

bool IsBroadcast( int dest ) { return dest == MSG_BROADCAST || dest == MSG_ALL; }
bool IsAreaDest( int dest ) { return dest == MSG_PVS || dest == MSG_PAS || dest == MSG_PVS_R || dest == MSG_PAS_R; }

void MessageBeginGate( int msg_dest, int msg_type, const float *pOrigin, edict_t *ed )
{
	g_mode = Mode::Pass;
	if( AnyWatcher())
	{
		if( tf_killcam::TempEntityNeedsSplit( IsBroadcast( msg_dest ), msg_type, true ))
		{
			g_mode = Mode::Split;	// the message is recorded and sent to every client that does not watch
			g_dest = msg_dest; g_type = msg_type;
			g_ops.clear();
			return;
		}
		if( IsAreaDest( msg_dest )) g_mode = Mode::Park;	// the engine multicasts at MessageEnd, by the position of each client
	}
	pMessageBegin( msg_dest, msg_type, pOrigin, ed );
}

void Record( int kind, int i, float f, const char *s = nullptr )
{
	Op o; o.kind = kind; o.i = i; o.f = f; if( s ) o.s = s;
	g_ops.push_back( o );
}

void MessageEndGate( void )
{
	if( g_mode == Mode::Park )
	{
		Park( nullptr );
		g_cntPvs++;
		pMessageEnd();
		Unpark();
	}
	else if( g_mode == Mode::Split )
	{
		int sent = 0;
		for( int c = 1; c <= gpGlobals->maxClients; c++ )
		{
			edict_t *e = INDEXENT( c );
			if( !e || e->free || !( e->v.flags & ( FL_CLIENT | FL_FAKECLIENT )) || ( e->v.flags & FL_FAKECLIENT )) continue;
			if( tf_killcam_server::Watching( e )) continue;
			pMessageBegin( g_dest == MSG_ALL ? MSG_ONE : MSG_ONE_UNRELIABLE, g_type, nullptr, e );
			for( const Op &o : g_ops )
			{
				switch( o.kind )
				{
				case 0: pWriteByte( o.i ); break;
				case 1: pWriteChar( o.i ); break;
				case 2: pWriteShort( o.i ); break;
				case 3: pWriteLong( o.i ); break;
				case 4: pWriteAngle( o.f ); break;
				case 5: pWriteCoord( o.f ); break;
				case 6: pWriteString( o.s.c_str()); break;
				default: pWriteEntity( o.i ); break;
				}
			}
			pMessageEnd();
			sent++;
		}
		g_cntTe++;
		ALERT( at_aiconsole, "TFKCGATE split te ops=%d sentTo=%d\n", (int)g_ops.size(), sent );
		g_ops.clear();
	}
	else pMessageEnd();
	g_mode = Mode::Pass;
}

// the movement code's own sounds (footsteps, wading) go to the engine through pmove->PM_PlaySound (SV_StartSound of the mover): same hold
void ( *pPmPlaySound )( int, const char *, float, float, int, int ) = nullptr;
playermove_t *g_pm = nullptr;
void PmPlaySoundGate( int channel, const char *sample, float volume, float attenuation, int fFlags, int pitch )
{
	if( !AnyWatcher())
	{
		pPmPlaySound( channel, sample, volume, attenuation, fFlags, pitch );
		return;
	}
	Park( INDEXENT( g_pm->player_index + 1 ));
	g_cntSound++;
	ALERT( at_aiconsole, "TFKCGATE movement sound parked=%d player=%d %s\n", g_numParked, g_pm->player_index + 1, sample ? sample : "" );
	pPmPlaySound( channel, sample, volume, attenuation, fFlags, pitch );
	Unpark();
}

void WriteByteGate( int v ) { if( g_mode == Mode::Split ) Record( 0, v, 0 ); else pWriteByte( v ); }
void WriteCharGate( int v ) { if( g_mode == Mode::Split ) Record( 1, v, 0 ); else pWriteChar( v ); }
void WriteShortGate( int v ) { if( g_mode == Mode::Split ) Record( 2, v, 0 ); else pWriteShort( v ); }
void WriteLongGate( int v ) { if( g_mode == Mode::Split ) Record( 3, v, 0 ); else pWriteLong( v ); }
void WriteAngleGate( float v ) { if( g_mode == Mode::Split ) Record( 4, 0, v ); else pWriteAngle( v ); }
void WriteCoordGate( float v ) { if( g_mode == Mode::Split ) Record( 5, 0, v ); else pWriteCoord( v ); }
void WriteStringGate( const char *v ) { if( g_mode == Mode::Split ) Record( 6, 0, 0, v ? v : "" ); else pWriteString( v ); }
void WriteEntityGate( int v ) { if( g_mode == Mode::Split ) Record( 7, v, 0 ); else pWriteEntity( v ); }
}

void Install( void )
{
	pEmitSound = g_engfuncs.pfnEmitSound;	g_engfuncs.pfnEmitSound = EmitSoundGate;
	pEmitAmbient = g_engfuncs.pfnEmitAmbientSound;	g_engfuncs.pfnEmitAmbientSound = EmitAmbientGate;
	pMessageBegin = g_engfuncs.pfnMessageBegin;	g_engfuncs.pfnMessageBegin = MessageBeginGate;
	pMessageEnd = g_engfuncs.pfnMessageEnd;		g_engfuncs.pfnMessageEnd = MessageEndGate;
	pWriteByte = g_engfuncs.pfnWriteByte;		g_engfuncs.pfnWriteByte = WriteByteGate;
	pWriteChar = g_engfuncs.pfnWriteChar;		g_engfuncs.pfnWriteChar = WriteCharGate;
	pWriteShort = g_engfuncs.pfnWriteShort;		g_engfuncs.pfnWriteShort = WriteShortGate;
	pWriteLong = g_engfuncs.pfnWriteLong;		g_engfuncs.pfnWriteLong = WriteLongGate;
	pWriteAngle = g_engfuncs.pfnWriteAngle;		g_engfuncs.pfnWriteAngle = WriteAngleGate;
	pWriteCoord = g_engfuncs.pfnWriteCoord;		g_engfuncs.pfnWriteCoord = WriteCoordGate;
	pWriteString = g_engfuncs.pfnWriteString;	g_engfuncs.pfnWriteString = WriteStringGate;
	pWriteEntity = g_engfuncs.pfnWriteEntity;	g_engfuncs.pfnWriteEntity = WriteEntityGate;
}

#ifdef TF_DEV_TESTS
void RegisterDev( void ) { CVAR_REGISTER( &g_cvPresent ); }
#endif

void PmMove( struct playermove_s *ppmove, int server )
{
	if( server && ppmove->PM_PlaySound != PmPlaySoundGate )
	{
		pPmPlaySound = ppmove->PM_PlaySound;
		g_pm = ppmove;
		ppmove->PM_PlaySound = PmPlaySoundGate;
	}
	PM_Move( ppmove, server );
}

bool DropsEntity( const edict_s *ent, const edict_s *host )
{
	if( Off()) return false;
	if( !tf_killcam_server::InKillcam( host )) return false;
	CBaseEntity *pEntity = CBaseEntity::Instance( const_cast<edict_t *>( ent ));
	tf_killcam::LiveEntityFacts f = {};
	f.isHost = ent == host;
	f.isPlayerOrNpc = ( ent->v.flags & ( FL_CLIENT | FL_FAKECLIENT | FL_MONSTER )) != 0 || ( pEntity && pEntity->IsPlayer());
	f.isBrushModel = STRING( ent->v.model )[0] == '*';
	f.hasOwner = ent->v.owner && ENTINDEX( ent->v.owner ) > 0;
	const int mt = ent->v.movetype;
	f.movesFreely = mt == MOVETYPE_TOSS || mt == MOVETYPE_BOUNCE || mt == MOVETYPE_FLY || mt == MOVETYPE_BOUNCEMISSILE || mt == MOVETYPE_FLYMISSILE || mt == MOVETYPE_STEP || mt == MOVETYPE_WALK;
	if( tf_killcam::LiveEntityReachesWatcher( f )) return false;
	g_cntEnt++;
	return true;
}

void Frame( void )
{
	// voice chat: a watcher hears nobody for the length of the replay
	edict_t *w[kMaxWatchers];
	const int n = Off() ? 0 : tf_killcam_server::WatcherEdicts( w, kMaxWatchers );
	bool now[kMaxWatchers + 1] = {};
	for( int k = 0; k < n; k++ )
	{
		const int r = ENTINDEX( w[k] );
		if( r < 1 || r > kMaxWatchers ) continue;
		now[r] = true;
		for( int t = 1; t <= gpGlobals->maxClients; t++ )
			if( t != r ) g_engfuncs.pfnVoice_SetClientListening( r, t, false );
	}
	for( int r = 1; r <= kMaxWatchers; r++ )
	{
		if( g_muted[r] && !now[r] )
			for( int t = 1; t <= gpGlobals->maxClients; t++ )
				if( t != r ) g_engfuncs.pfnVoice_SetClientListening( r, t, true );
		g_muted[r] = now[r];
	}

	if( n > 0 && gpGlobals->time >= g_nextSummary )
	{
		g_nextSummary = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFKCGATE watchers=%d held-back last second: sounds=%d broadcast-te-splits=%d area-messages=%d entities-dropped=%d\n", n, g_cntSound, g_cntTe, g_cntPvs, g_cntEnt );
		g_cntSound = g_cntTe = g_cntPvs = g_cntEnt = 0;
	}
}
}
