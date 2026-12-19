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
#include "entity_types.h"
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
bool g_loggedPuppet = false;
int g_bytes = 0;
#ifdef TF_DEV_TESTS
float g_savedNotify = 3.0f;
bool g_notifyHeld = false;
#endif

float PlayTime( void ) { return (float)( gEngfuncs.GetClientTime() - g_clockStart ); }

void Clear( void )
{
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
		}
		if( w->weaponClass == tf_weapon_registry::WeaponClass::Melee || w->weaponClass == tf_weapon_registry::WeaponClass::Grenade )
			continue;
		Vector ang( s.pitch, s.yaw, 0 ), fwd, right, up;
		AngleVectors( ang, fwd, right, up );
		const int type = tf_occlusion::MuzzleFlashType( sh.weaponId );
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

void Init( void )
{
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
		if( slot == g_hdr.killer || g_tr[slot].samples.empty()) continue;
		Sample s;
		if( !SampleAt( g_tr[slot].samples, t, s )) continue;
		cl_entity_t *e = gEngfuncs.GetEntityByIndex( slot );
		if( !e || !e->model ) continue;
		ShotEffects( slot, t, false, s );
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

bool SuppressEntity( int type, const struct cl_entity_s *ent )
{
	if( g_puppetAdd || !Active()) return false;
	return type == ET_PLAYER || ( ent && ent->player );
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
}
}
