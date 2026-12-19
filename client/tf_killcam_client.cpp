/*
tf_killcam_client.cpp - Tactical Force P15ca.14: the killcam (client side), see tf_killcam_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "ref_params.h"
#include "r_studioint.h"
#include "com_model.h"
#include "studio.h"
#include "event_api.h"
#include "pmtrace.h"
#include "pm_defs.h"
#include "entity_types.h"
#include "r_efx.h"
#include "tf_killcam.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_occlusion.h"
#include "tf_killcam_client.h"
#include <string.h>
#include <math.h>
#include <vector>

extern float *GetClientColor( int clientIndex );
extern int r_currentMessageNum;
void HUD_MuzzleFlash( const cl_entity_t *e, const Vector &pos, const Vector &fwd, int type, int weaponId );
extern engine_studio_api_t IEngineStudio;

namespace tf_killcam_client
{
using namespace tf_killcam;

namespace
{
constexpr int kSlots = 33;
struct Track { std::vector<Sample> samples; std::vector<Shot> shots; int shotNext = 0; };
Track g_tr[kSlots];
Header g_hdr = {};
bool g_have = false, g_complete = false, g_playing = false, g_final = false;
double g_clockStart = 0.0;
float g_remaining = 0.0f;
bool g_puppetAdd = false;
#ifdef TF_DEV_TESTS
float g_dbgZ[kSlots];
#endif
bool g_loggedPuppet = false;
// P15ca.18.3: what a replay held back from the live game, and what it played itself (one TFKILLCAM line at its end)
struct Held { int passedEvents = 0, passedTentDraws = 0, passedTentSounds = 0; int events = 0, tentDraws = 0, tentSounds = 0, replaySounds = 0, replayFlashes = 0, replayTentDraws = 0; };
Held g_held;
int g_bytes = 0;
#ifdef TF_DEV_TESTS
float g_savedNotify = 3.0f;
bool g_notifyHeld = false;
#endif

float PlayTime( void ) { return (float)( gEngfuncs.GetClientTime() - g_clockStart ); }

void Clear( void )
{
	if( g_playing )
		gEngfuncs.Con_DPrintf( "TFKILLCAM client held back from the live game: events=%d temp-entity-draws=%d temp-entity-sounds=%d | replay itself: shot-sounds=%d muzzle-flashes=%d replay-temp-entity-draws=%d | live let through (tf_dev_killcam_present): events=%d temp-entity-draws=%d temp-entity-sounds=%d\n",
			g_held.events, g_held.tentDraws, g_held.tentSounds, g_held.replaySounds, g_held.replayFlashes, g_held.replayTentDraws, g_held.passedEvents, g_held.passedTentDraws, g_held.passedTentSounds );
	g_held = Held();
#ifdef TF_DEV_TESTS
	if( g_notifyHeld ) { gEngfuncs.Cvar_SetValue( "con_notifytime", g_savedNotify ); g_notifyHeld = false; }
#endif
	for( Track &t : g_tr ) { t.samples.clear(); t.shots.clear(); t.shotNext = 0; }
	g_hdr = Header();
	g_have = g_complete = g_playing = g_final = false;
	g_remaining = 0.0f;
	g_loggedPuppet = false;
	g_bytes = 0;
}

int Message( const char *pszName, int iSize, void *pbuf )
{
	const unsigned char *b = (const unsigned char *)pbuf;
	if( iSize < 1 ) return 1;
	switch( (MsgType)b[0] )
	{
	case MsgType::Begin:
		Clear();
		if( DecodeHeader( b, iSize, g_hdr ))
		{
			g_have = true;
			g_final = ( g_hdr.flags & 1 ) != 0;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client begin killer=%d tracks=%d bytes=%d\n", g_hdr.killer, g_hdr.tracks, iSize );
		}
		break;
	case MsgType::Track:
	{
		int slot = 0;
		if( g_have && DecodeTrackChunk( b, iSize, 0.0f, slot, g_tr[0].samples ) )
		{
			// the decoder appended to track 0; move them to their slot
			if( slot > 0 && slot < kSlots )
			{
				g_tr[slot].samples.insert( g_tr[slot].samples.end(), g_tr[0].samples.begin(), g_tr[0].samples.end());
				g_tr[0].samples.clear();
			}
			else g_tr[0].samples.clear();
			g_bytes += iSize;
		}
		break;
	}
	case MsgType::Shots:
	{
		int slot = 0;
		if( g_have && DecodeShots( b, iSize, 0.0f, slot, g_tr[0].shots ))
		{
			if( slot > 0 && slot < kSlots )
			{
				g_tr[slot].shots.insert( g_tr[slot].shots.end(), g_tr[0].shots.begin(), g_tr[0].shots.end());
				g_tr[0].shots.clear();
			}
			else g_tr[0].shots.clear();
		}
		break;
	}
	case MsgType::End:
		if( g_have )
		{
			g_complete = true;
			gEngfuncs.pfnClientCmd( "tf_killcam_ready" );
		}
		break;
	case MsgType::Play:
		if( g_complete && iSize >= 4 )
		{
			g_remaining = ( b[1] | ( b[2] << 8 )) / 1000.0f;
			g_final = ( b[3] & 1 ) != 0;
			g_clockStart = gEngfuncs.GetClientTime();
			g_playing = true;
#ifdef TF_DEV_TESTS
			g_savedNotify = gEngfuncs.pfnGetCvarFloat( "con_notifytime" );	// test build: the on-screen console lines are off during the replay
			gEngfuncs.Cvar_SetValue( "con_notifytime", 0.0f );
			g_notifyHeld = true;
#endif
			for( Track &t : g_tr ) t.shotNext = 0;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client play remaining=%.2f final=%d\n", g_remaining, g_final ? 1 : 0 );
		}
		break;
	case MsgType::Stop:
		gEngfuncs.Con_DPrintf( "TFKILLCAM client stop why=%d\n", iSize >= 2 ? b[1] : -1 );
		Clear();
		break;
	default:
		break;
	}
	return 1;
}

// P15ca.18.3: test build: tf_dev_killcam_present 1 lets the live game through (the old behaviour), to compare in one run
bool LiveShown( void )
{
#ifdef TF_DEV_TESTS
	static cvar_t *p = nullptr;
	if( !p ) p = gEngfuncs.pfnGetCvarPointer( "tf_dev_killcam_present" );
	return p && p->value != 0.0f;
#else
	return false;
#endif
}

bool Done( void ) { return !g_playing || PlayTime() >= g_remaining; }

const studiohdr_t *HeaderOf( model_t *m ) { return m ? (const studiohdr_t *)IEngineStudio.Mod_Extradata( m ) : nullptr; }

// the 0..255 frame of a view model sequence `elapsed` seconds after it started
float FrameFor( model_t *m, int seq, float elapsed )
{
	const studiohdr_t *h = HeaderOf( m );
	if( !h || seq < 0 || seq >= h->numseq ) return 0.0f;
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)h + h->seqindex ) + seq;
	if( sd->numframes <= 1 ) return 0.0f;
	float f = elapsed * sd->fps;
	const float last = (float)( sd->numframes - 1 );
	if( sd->flags & STUDIO_LOOPING ) f = fmodf( f, last ); else if( f > last ) f = last;
	if( f < 0.0f ) f = 0.0f;
	return f / last * 255.0f;
}

// the numframes of the gait sequence in the model (0 = unknown), so SampleAt can interpolate the leg cycle through its wrap
float GaitFrames( model_t *m, int seq )
{
	const studiohdr_t *h = HeaderOf( m );
	if( !h || seq < 0 || seq >= h->numseq ) return 0.0f;
	return (float)( (const mstudioseqdesc_t *)( (const byte *)h + h->seqindex ) + seq )->numframes;
}

bool KillerSample( float t, Sample &s )
{
	if( g_hdr.killer <= 0 || g_hdr.killer >= kSlots ) return false;
	const std::vector<Sample> &tr = g_tr[g_hdr.killer].samples;
	if( SampleAt( tr, t, s )) return true;
	if( tr.empty()) return false;
	s = t < tr.front().time ? tr.front() : tr.back();
	return true;
}

void ShotEffects( int slot, float t, bool isKiller, const Sample &s )
{
	Track &tr = g_tr[slot];
	while( tr.shotNext < (int)tr.shots.size() && tr.shots[tr.shotNext].time <= t )
	{
		const Shot sh = tr.shots[tr.shotNext++];
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( sh.weaponId );
		if( !w ) continue;
		Vector org( s.origin[0], s.origin[1], s.origin[2] + s.viewHeight );
		if( w->weaponClass != tf_weapon_registry::WeaponClass::Melee )
		{
			char path[128];
			snprintf( path, sizeof( path ), "weapons/%s/%s.wav", w->code, w->code );
			gEngfuncs.pEventAPI->EV_PlaySound( slot, org, CHAN_WEAPON, path, 1.0f, ATTN_NORM, 0, PITCH_NORM );
			g_held.replaySounds++;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client replay sound slot=%d %s\n", slot, path );
		}
		if( w->weaponClass == tf_weapon_registry::WeaponClass::Melee || w->weaponClass == tf_weapon_registry::WeaponClass::Grenade )
			continue;
		Vector ang( s.pitch, s.yaw, 0 ), fwd, right, up;
		AngleVectors( ang, fwd, right, up );
		const int type = tf_occlusion::MuzzleFlashType( sh.weaponId );
		g_held.replayFlashes++;
		if( isKiller )
			HUD_MuzzleFlash( gEngfuncs.GetViewModel(), org + fwd * 24.0f, fwd, type, sh.weaponId );
		else
		{
			cl_entity_t *e = gEngfuncs.GetEntityByIndex( slot );
			if( e ) HUD_MuzzleFlash( e, org + fwd * 28.0f, fwd, type, sh.weaponId );
		}
	}
}
}

#ifdef TF_DEV_TESTS
static cvar_t *g_pSideCam = nullptr, *g_pSmooth = nullptr, *g_pTarget = nullptr, *g_pNoGait = nullptr;
#endif

void Init( void )
{
#ifdef TF_DEV_TESTS
	g_pSmooth = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_smooth", "0", 0 );	// P15ca.18.1: 1 = the old behaviour (stair smoothing of the puppets), to compare before and after
	g_pNoGait = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_nogait", "0", 0 );	// P15ca.18.2: 1 = leave the puppets' gait frame alone (the behaviour before the fix), 2 = from 2.5 s into the replay on, to compare in one replay
	g_pTarget = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_target", "0", 0 );	// P15ca.18.1: the slot the side camera follows (0 = the victim)
	g_pSideCam = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_side", "0", 0 );	// P15ca.18.1: > 0 views the victim from his side at this distance (a negative value from the other side), 0 = the killer's eyes
#endif
	gEngfuncs.pfnHookUserMsg( "TFKillcam", Message );
}

void Reset( void ) { Clear(); }

bool Active( void ) { return g_playing && !Done(); }
bool HidesHud( void ) { return Active(); }

void CalcRefdef( struct ref_params_s *pparams )
{
	Sample s;
	const float t = PlayTime();
	if( !KillerSample( t, s ))
		return;
	pparams->vieworg = Vector( s.origin[0], s.origin[1], s.origin[2] + s.viewHeight );
	pparams->viewangles = Vector( s.pitch, s.yaw, 0.0f );
#ifdef TF_DEV_TESTS
	const int camSlot = ( g_pTarget && g_pTarget->value > 0.0f ) ? (int)g_pTarget->value : g_hdr.victim;
	if( g_pSideCam && g_pSideCam->value != 0.0f && camSlot > 0 && camSlot < kSlots && !g_tr[camSlot].samples.empty())
	{
		Sample v;
		const std::vector<Sample> &vt = g_tr[camSlot].samples;
		if( !SampleAt( vt, t, v )) v = t < vt.front().time ? vt.front() : vt.back();
		Vector ang( 0, v.yaw, 0 ), fwd, right, up;
		AngleVectors( ang, fwd, right, up );
		const float d = g_pSideCam->value;
		const Vector at( v.origin[0], v.origin[1], v.origin[2] - 30.0f );
		pparams->vieworg = at + right * d + Vector( 0, 0, g_pSideCam->value > 0 ? 6.0f : 6.0f );
		pparams->viewangles = Vector( 0.0f, v.yaw + ( d > 0 ? 90.0f : -90.0f ), 0.0f );
	}
#endif
	pparams->punchangle = Vector( 0, 0, 0 );
	pparams->simorg = pparams->vieworg;
	AngleVectors( pparams->viewangles, pparams->forward, pparams->right, pparams->up );

	cl_entity_t *view = GET_VIEWMODEL();
	if( !view ) return;
	view->origin = pparams->vieworg;
	view->angles = pparams->viewangles;
	model_t *vm = s.viewModel ? IEngineStudio.GetModelByIndex( s.viewModel ) : nullptr;
	view->model = vm;
	view->curstate.modelindex = s.viewModel;
	gHUD.m_iViewModelIndex = s.viewModel;	// the renderer sets the model from this every frame
	view->curstate.sequence = s.weaponAnim;
	view->curstate.framerate = 0.0f;
	view->curstate.frame = vm ? FrameFor( vm, s.weaponAnim, t - s.weaponAnimStart ) : 0.0f;
	view->curstate.body = 0;
}

void CreateEntities( void )
{
	if( !Active()) return;
	const float t = PlayTime();
	Sample ks;
	const bool haveKiller = KillerSample( t, ks );
	if( haveKiller ) ShotEffects( g_hdr.killer, t, true, ks );
	const double now = gEngfuncs.GetClientTime();
	for( int slot = 1; slot < kSlots; slot++ )
	{
		if( !Puppeted( slot, g_hdr.killer, (int)g_tr[slot].samples.size())) continue;	// P15ca.18: the victim is puppeted too, even when he is the local player
		Sample s;
		cl_entity_t *pe = gEngfuncs.GetEntityByIndex( slot );
		const std::vector<Sample> &trk = g_tr[slot].samples;
		size_t gi = 0;
		while( gi + 1 < trk.size() && trk[gi + 1].time <= t ) gi++;
		const float gaitFrames = pe ? GaitFrames( pe->model, trk[gi].gaitSequence ) : 0.0f;
		if( !SampleAt( trk, t, s, gaitFrames ))
		{
			// P15ca.18: the victim's body stays (his last recorded frame) until the replay ends
			if( slot != g_hdr.victim || t <= g_tr[slot].samples.back().time ) continue;
			s = g_tr[slot].samples.back();
		}
		cl_entity_t *e = gEngfuncs.GetEntityByIndex( slot );
		if( !e || !e->model ) continue;
		ShotEffects( slot, t, false, s );
#ifdef TF_DEV_TESTS
		g_dbgZ[slot] = s.origin[2];
		if( slot == g_hdr.victim )
		{
			pmtrace_t tr;
			Vector a( s.origin[0], s.origin[1], s.origin[2] ), b( s.origin[0], s.origin[1], s.origin[2] - 200.0f );
			gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
			gEngfuncs.pEventAPI->EV_PushPMStates();
			gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
			gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
			gEngfuncs.pEventAPI->EV_PlayerTrace( a, b, PM_WORLD_ONLY, -1, &tr );
			gEngfuncs.pEventAPI->EV_PopPMStates();
			gEngfuncs.Con_DPrintf( "TFKCGROUND t=%.2f sampleZ=%.1f floorZ=%.1f above=%.1f hull=%d seq=%d alive=%d ducking=%d live onground=%d movetype=%d\n", t, s.origin[2], tr.endpos[2], s.origin[2] - tr.endpos[2], s.ducking ? 1 : 0, s.sequence, s.alive ? 1 : 0, s.ducking ? 1 : 0, e->curstate.onground, e->curstate.movetype );
		}
#endif
		e->player = 1;
		e->index = slot;
		e->curstate.number = slot;
		e->origin = Vector( s.origin[0], s.origin[1], s.origin[2] );
		e->curstate.origin = e->origin;
		e->angles = Vector( s.pitch / -3.0f, s.yaw, 0.0f );
		e->curstate.angles = e->angles;
		e->curstate.sequence = s.sequence;
		e->curstate.gaitsequence = s.gaitSequence;
		e->curstate.frame = s.frame;
		e->curstate.framerate = s.framerate;
#ifdef TF_DEV_TESTS
		if( !( g_pNoGait && ( g_pNoGait->value == 1.0f || ( g_pNoGait->value == 2.0f && t >= 2.5f ))))
#endif
		e->curstate.fuser1 = s.gaitFrame;
		e->curstate.animtime = (float)( now - ( t - s.time ));
		e->curstate.weaponmodel = s.weaponModel;
		e->curstate.usehull = s.ducking ? 1 : 0;
		e->curstate.effects &= ~EF_NODRAW;
		e->curstate.renderfx = 0;
		e->curstate.rendermode = kRenderNormal;
		e->curstate.renderamt = 255;
		e->curstate.spectator = 0;
		e->curstate.messagenum = r_currentMessageNum;
		e->latched.prevorigin = e->origin;
		e->latched.prevangles = e->angles;
		if( !g_loggedPuppet )
		{
			g_loggedPuppet = true;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client puppet slot=%d technique=own\n", slot );
		}
		g_puppetAdd = true;
		gEngfuncs.CL_CreateVisibleEntity( ET_PLAYER, e );
		g_puppetAdd = false;
	}
}

#ifdef TF_DEV_TESTS
bool DebugSmooth( void ) { return g_pSmooth && g_pSmooth->value != 0.0f; }
float DebugSampleZ( int slot ) { return slot > 0 && slot < kSlots ? g_dbgZ[slot] : 0.0f; }
#endif

bool SuppressEntity( int type, const struct cl_entity_s *ent )
{
	if( g_puppetAdd || !Active()) return false;
	if( type == ET_TEMPENTITY && LiveShown()) { if( !ClientDrawsTempEntity( true, ent ? (unsigned short)ent->curstate.iuser4 : 0 )) g_held.passedTentDraws++; return false; }
	if( type == ET_TEMPENTITY )	// P15ca.18.3: the live temp entities (gibs, sprites, shells, sparks) are hidden, the replay's own muzzle flashes are not
	{
		const bool hide = !ClientDrawsTempEntity( true, ent ? (unsigned short)ent->curstate.iuser4 : 0 );
		if( hide ) g_held.tentDraws++; else g_held.replayTentDraws++;
		return hide;
	}
	return type == ET_PLAYER || ( ent && ent->player );
}

void MarkReplayTempEntity( struct tempent_s *pTemp )
{
	if( pTemp && Active()) pTemp->entity.curstate.iuser4 = kReplayMark;
}

bool MuteLive( void ) { return Active() && !LiveShown(); }

bool MuteTempSound( void )
{
	if( !Active()) return false;
	if( LiveShown()) { g_held.passedTentSounds++; return false; }
	g_held.tentSounds++;
	return true;
}

bool DropLiveEvent( void )
{
	if( Active() && LiveShown()) { g_held.passedEvents++; return false; }
	if( ClientRunsLiveEvent( Active())) return false;
	g_held.events++;
	gEngfuncs.Con_DPrintf( "TFKILLCAM client dropped a live event\n" );
	return true;
}

namespace
{
// P15ca.18: a filled triangle, one FillRGBA row per scan line (the victim marker: the pointer under the tag, the edge arrow)
void FillTriangle( float x0, float y0, float x1, float y1, float x2, float y2, int r, int g, int b, int a )
{
	const float xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
	int top = (int)floorf( Q_min( ys[0], Q_min( ys[1], ys[2] )) ), bot = (int)ceilf( Q_max( ys[0], Q_max( ys[1], ys[2] )) );
	for( int y = top; y <= bot; y++ )
	{
		const float fy = y + 0.5f;
		float lo = 1.0e9f, hi = -1.0e9f;
		for( int e = 0; e < 3; e++ )
		{
			const int n = ( e + 1 ) % 3;
			const float ya = ys[e], yb = ys[n];
			if(( fy < ya && fy < yb ) || ( fy > ya && fy > yb ) || ya == yb ) continue;
			const float x = xs[e] + ( xs[n] - xs[e] ) * ( fy - ya ) / ( yb - ya );
			lo = Q_min( lo, x ); hi = Q_max( hi, x );
		}
		if( hi >= lo ) FillRGBA( (int)floorf( lo ), y, Q_max( 1, (int)ceilf( hi - lo )), 1, r, g, b, a );
	}
}

void DrawMarker( float t )
{
	const int v = g_hdr.victim;
	if( v <= 0 || v >= kSlots || g_tr[v].samples.empty()) return;
	// over the body until the replay ends: the last recorded sample holds after the track's end
	Sample s;
	const std::vector<Sample> &tr = g_tr[v].samples;
	if( !SampleAt( tr, t, s )) s = t < tr.front().time ? tr.front() : tr.back();

	char name[64] = "";
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	if( lp && lp->index == v ) snprintf( name, sizeof( name ), "YOU" );
	else
	{
		gHUD.m_Scoreboard.GetAllPlayersInfo();
		const char *n = g_PlayerInfoList[v].name;
		snprintf( name, sizeof( name ), "%s", n && n[0] ? n : "PLAYER" );
	}
	const int textW = ConsoleStringLen( name ), boxH = 20, triH = 11;
	const MarkerLayout lay = MarkerLayoutFor( ScreenWidth, ScreenHeight, textW + 16, boxH + 3 + triH );
	Vector head( s.origin[0], s.origin[1], s.origin[2] + MarkerHeadHeight( s.alive, s.ducking )), scr;
	const bool behind = WorldToScreen( head, scr ) != 0;
	const Marker m = PlaceMarker( lay, scr[0], scr[1], behind );

	// a dark box with a yellow rim behind the text (readable on any wall), the yellow triangle under it (or the edge arrow)
	const int boxX = (int)m.x - lay.labelW / 2, boxY = (int)m.y - lay.labelH / 2;
	FillRGBA( boxX, boxY, lay.labelW, boxH, 0, 0, 0, 170 );
	FillRGBA( boxX, boxY, lay.labelW, 1, 255, 220, 0, 255 );
	FillRGBA( boxX, boxY + boxH - 1, lay.labelW, 1, 255, 220, 0, 255 );
	FillRGBA( boxX, boxY, 1, boxH, 255, 220, 0, 255 );
	FillRGBA( boxX + lay.labelW - 1, boxY, 1, boxH, 255, 220, 0, 255 );
	const int tx = (int)m.x - textW / 2, ty = boxY + 3;
	const float triX = m.x, triY = (float)( boxY + boxH + 3 );
	for( int pass = 0; pass < 2; pass++ )
	{
		const int o = pass == 0 ? 1 : 0;		// pass 0: the dark shadow, pass 1: the bright yellow
		const int r = pass == 0 ? 0 : 255, g = pass == 0 ? 0 : 220, b = 0;
		gEngfuncs.pfnDrawSetTextColor( r / 255.0f, g / 255.0f, b / 255.0f );
		DrawConsoleString( tx + o, ty + o, name );
		if( pass == 1 ) DrawConsoleString( tx + 1, ty, name );	// a second pass one pixel right: heavier letters
		if( !m.arrow )
			FillTriangle( triX - 9 + o, triY + o, triX + 9 + o, triY + o, triX + o, triY + triH + o, r, g, b, 255 );
		else
		{
			const float dx = m.arrowDirX, dy = m.arrowDirY, nx = -dy, ny = dx, L = kMarkerArrowSize;
			const float ax = m.arrowX + o, ay = m.arrowY + o;
			FillTriangle( ax + dx * L, ay + dy * L, ax - dx * L * 0.6f + nx * L * 0.8f, ay - dy * L * 0.6f + ny * L * 0.8f, ax - dx * L * 0.6f - nx * L * 0.8f, ay - dy * L * 0.6f - ny * L * 0.8f, r, g, b, 255 );
		}
	}
}
}

void DrawBanner( void )
{
	if( !Active()) return;
	const float t = PlayTime();
	const char *head = g_final ? ( ( g_hdr.flags & 2 ) ? "MATCH-WINNING KILL" : "ROUND-WINNING KILL" ) : "KILLCAM";
	const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( g_hdr.weaponId );
	char killer[64] = "", victim[64] = "";
	gHUD.m_Scoreboard.GetAllPlayersInfo();
	if( g_hdr.killer > 0 && g_hdr.killer < kSlots ) { const char *n = g_PlayerInfoList[g_hdr.killer].name; if( n ) snprintf( killer, sizeof( killer ), "%s", n ); }
	if( g_hdr.victim > 0 && g_hdr.victim < kSlots ) { const char *n = g_PlayerInfoList[g_hdr.victim].name; if( n ) snprintf( victim, sizeof( victim ), "%s", n ); }
	const float *c = GetClientColor( g_hdr.killer );
	const int cx = ScreenWidth / 2, top = ScreenHeight / 12;
	char line[200];

	gEngfuncs.pfnDrawSetTextColor( 1.0f, 1.0f, 1.0f );
	int len = ConsoleStringLen( head );
	DrawConsoleString( cx - len / 2, top, head );

	if( g_final && victim[0] ) snprintf( line, sizeof( line ), "%s  [%s]  %s", killer, w ? w->hudName : "", victim );
	else snprintf( line, sizeof( line ), "%s  [%s]", killer, w ? w->hudName : "" );
	len = ConsoleStringLen( line );
	gEngfuncs.pfnDrawSetTextColor( c[0], c[1], c[2] );
	DrawConsoleString( cx - len / 2, top + 20, line );

	const char *skip = "SPACE: skip";
	gEngfuncs.pfnDrawSetTextColor( 0.8f, 0.8f, 0.8f );
	len = ConsoleStringLen( skip );
	DrawConsoleString( cx - len / 2, ScreenHeight - ScreenHeight / 8 - 24, skip );

	// the progress bar
	const int bw = ScreenWidth / 3, bh = 6, bx = cx - bw / 2, by = ScreenHeight - ScreenHeight / 8;
	float f = g_remaining > 0.0f ? t / g_remaining : 1.0f;
	if( f > 1.0f ) f = 1.0f;
	FillRGBA( bx, by, bw, bh, 255, 255, 255, 60 );
	FillRGBA( bx, by, (int)( bw * f ), bh, 255, 255, 255, 220 );

	DrawMarker( t );	// P15ca.18: which body was the victim
}
}
