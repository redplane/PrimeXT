/*
tf_name_tags_client.cpp - Tactical Force P15ca.20: the client side of the overhead teammate names (see the header and TACTICAL_FORCE.md "Overhead teammate names (P15ca.20)")

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "pmtrace.h"
#include "pm_defs.h"
#include "tf_name_tags.h"
#include "tf_tdm_rules.h"
#include "tf_name_tags_client.h"
#include "tf_nemesis_rules.h"
#include "tf_zombie_hud.h"
#include "tf_killcam_client.h"
#include "tf_flash_effect.h"
#include "tf_spectate_client.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

using namespace tf_name_tags;

namespace
{
struct Subject { bool present; int health, armour; };
Subject g_sub[kMaxSubjects + 1];
int g_count = 0;
PosTrack g_pos[kMaxSubjects + 1];	// P15cg.2: the position stream of a hidden ghost teammate
int g_posCount = 0;

int MeasureName( const char *s ) { return ConsoleStringLen( s ); }

struct Drawn
{
	int index;
	float distance;
	Layout lay;
	char name[96];
	int r, g, b, health, armour;
};

// one point trace from the camera to the head: the world and brush entities (doors) block, glass and players do not
bool HeadClear( const Vector &eye, const Vector &head )
{
	pmtrace_t tr;
	memset( &tr, 0, sizeof( tr ));
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( const_cast<float *>( &eye.x ), const_cast<float *>( &head.x ), PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &tr );
	gEngfuncs.pEventAPI->EV_PopPMStates();
	return tr.fraction >= 1.0f && !tr.startsolid && !tr.allsolid;
}

void DrawBar( int x, int y, int w, int h, int percent, const tf_tdm_rules::Rgb &c )
{
	// pfnFillRGBABlend: alpha blended (the plain FillRGBA adds, so a dark part would vanish and a colour would wash out on a bright wall)
	gEngfuncs.pfnFillRGBABlend( x - 1, y - 1, w + 2, h + 2, 0, 0, 0, 200 );	// the dark outline
	gEngfuncs.pfnFillRGBABlend( x, y, w, h, 28, 28, 28, 230 );	// the dark empty part
	const int f = FilledPx( percent, w );
	if( f > 0 ) gEngfuncs.pfnFillRGBABlend( x, y, f, h, c.r, c.g, c.b, 255 );
}
}

namespace tf_name_tags_client
{
int MsgTFTags( const char *pszName, int iSize, void *pbuf )
{
	Reset();
	List l;
	if( Decode( (const unsigned char *)pbuf, iSize, l ))
	{
		for( int i = 0; i < l.n; i++ )
		{
			Subject &s = g_sub[l.e[i].index];
			s.present = true; s.health = l.e[i].health; s.armour = l.e[i].armour;
		}
		g_count = l.n;
	}
	gEngfuncs.Con_DPrintf( "TFTAGS client n=%d\n", g_count );
	return 1;
}

int MsgTFTagPos( const char *pszName, int iSize, void *pbuf )
{
	PosList l;
	const bool ok = DecodePos( (const unsigned char *)pbuf, iSize, l );	// a bad message counts as an empty one: no hidden position
	const float now = (float)gEngfuncs.GetClientTime();
	bool listed[kMaxSubjects + 1] = {};
	for( int i = 0; i < l.n; i++ )
	{
		PushPos( g_pos[l.p[i].index], l.p[i], now );
		listed[l.p[i].index] = true;
	}
	for( int i = 1; i <= kMaxSubjects; i++ )
		if( !listed[i] ) g_pos[i] = PosTrack();	// an index not in the message is dropped at once
	if( !ok ) l.n = 0;
	if( l.n != g_posCount )
		gEngfuncs.Con_DPrintf( "TFTAGS pos n=%d\n", l.n );
	g_posCount = l.n;
	return 1;
}

bool HiddenPos( int index, float now, float out[3], bool &ducking )
{
	if( index < 1 || index > kMaxSubjects ) return false;
	return PosAt( g_pos[index], now, out, ducking );
}

void Reset( void )
{
	memset( g_sub, 0, sizeof( g_sub ));
	g_count = 0;
	for( PosTrack &t : g_pos ) t = PosTrack();
	g_posCount = 0;
}

bool HasSubject( int index, int &health, int &armour )
{
	if( index < 1 || index > kMaxSubjects || !g_sub[index].present ) return false;
	health = g_sub[index].health; armour = g_sub[index].armour;
	return true;
}

int Count( void ) { return g_count; }

void Draw( float flTime )
{
	if( !g_count ) return;
	const bool hudDraw = gHUD.m_pCvarDraw && gHUD.m_pCvarDraw->value != 0.0f, hideAll = ( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL ) != 0, intermission = gHUD.m_iIntermission != 0;
	const bool killcam = tf_killcam_client::HidesHud(), scope = HUD_SniperScopeActive();
	const float flash = TF_FlashEffect_Query( flTime ).white;
	const int maxClients = gEngfuncs.GetMaxClients();
	const bool allowed = HudAllows( hudDraw, hideAll, intermission, killcam, scope, flash, gHUD.m_tfMode, maxClients );
	{
		// the log line: why nothing is drawn (printed when it changes)
		static const char *s_why = "";
		const char *why = allowed ? "" : !hudDraw ? "hud_draw" : hideAll ? "hide-all" : intermission ? "intermission" : killcam ? "killcam" : scope ? "scope" : flash > 0.0f ? "flash" : maxClients <= 1 ? "single-player" : "no-teams";
		if( strcmp( why, s_why ))
		{
			gEngfuncs.Con_DPrintf( "TFTAGS hud %s\n", why[0] ? why : "on" );
			s_why = why;
		}
	}
	if( !allowed ) return;

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	if( !lp ) return;
	const int localIndex = lp->index;
	const Vector eye = GetVieworg();
	gHUD.m_Scoreboard.GetAllPlayersInfo();

	Drawn list[kMaxSubjects];
	int n = 0;
	int skipped[(int)Skip::Blocked + 1] = {};
	for( int i = 1; i <= kMaxSubjects && n < kMaxSubjects; i++ )
	{
		if( !g_sub[i].present ) continue;
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		tf_tdm_rules::Rgb col = { 0, 0, 0 };
		float trackPos[3] = { 0.0f, 0.0f, 0.0f };
		bool trackDuck = false, usingTrack = false;
		Candidate c;
		memset( &c, 0, sizeof( c ));
		c.index = i; c.localIndex = localIndex;
		c.watchedIndex = tf_spectate_client::WatchesInEye( i ) ? i : 0;
		c.traceClear = true;
		if( !ent || ent == lp ) { c.inPacket = ent != nullptr; }
		else
		{
			c.inPacket = ent->curstate.messagenum == lp->curstate.messagenum;
			c.noDraw = ( ent->curstate.effects & EF_NODRAW ) != 0;
			c.shadowOnly = ent->curstate.renderfx == 73;
			c.spectator = ent->curstate.spectator != 0;
			c.cameraOnly = c.inPacket && ent->curstate.renderfx == 74;	// P15cg.2 (D2.4): the hidden ghost this spectator's camera follows
			if( !c.inPacket && HiddenPos( i, flTime, trackPos, trackDuck ))
			{
				// P15cg.2 (D2.4): a hidden ghost teammate is not in the packet: his tag stands at the position the Rebel-only stream gives (delayed 0.1 s, smoothed)
				usingTrack = true;
				c.inPacket = true;
				c.noDraw = c.shadowOnly = c.spectator = false;
			}
		}
		c.hasTeamColour = tf_tdm_rules::HudColourForTeamName( g_PlayerExtraInfo[i].teamname, col );
		Drawn d;
		memset( &d, 0, sizeof( d ));
		if( ent )
		{
			const bool duck = usingTrack ? trackDuck : ent->curstate.usehull == 1;
			const Vector org = usingTrack ? Vector( trackPos[0], trackPos[1], trackPos[2] ) : Vector( ent->origin.x, ent->origin.y, ent->origin.z );
			const Vector head( org.x, org.y, org.z + HeadHeight( duck ));
			const Vector anchor( org.x, org.y, org.z + AnchorHeight( duck ));
			char tagged[96];	// P15cs.1: a fellow nemesis's tag reads "Nemesis <name>" (a teammate's tag is shown to a teammate only)
			tf_nemesis_rules::TagName( g_PlayerInfoList[i].name, tf_zombie_hud::TeammatesAreNemeses(), tagged, sizeof( tagged ));
			CleanName( tagged, d.name, sizeof( d.name ), kMaxNamePx, MeasureName );
			Vector scr;
			c.behindCamera = WorldToScreen( anchor, scr ) != 0;
			int w = 0, h = 0;
			GetConsoleStringSize( d.name, &w, &h );
			if( !c.behindCamera )
			{
				d.lay = Place( scr[0], scr[1], w, h, ScreenWidth, ScreenHeight );
				c.labelOnScreen = d.lay.onScreen;
			}
			c.distance = ( head - eye ).Length();
			if( !d.name[0] ) c.noDraw = true;	// an empty name shows nothing
			Skip why = Classify( c );
			if( why == Skip::None )
			{
				c.traceClear = HeadClear( eye, head );
				why = Classify( c );
			}
			if( why != Skip::None ) { skipped[(int)why]++; continue; }
			d.index = i; d.distance = c.distance; d.r = col.r; d.g = col.g; d.b = col.b;
			d.health = g_sub[i].health; d.armour = g_sub[i].armour;
			list[n++] = d;
		}
	}
	// the farthest first: the nearest tag ends up on top
	for( int a = 1; a < n; a++ )
	{
		Drawn t = list[a];
		int b = a;
		while( b > 0 && list[b - 1].distance < t.distance ) { list[b] = list[b - 1]; b--; }
		list[b] = t;
	}
	// the log line: what is drawn and why the others are not (printed when it changes, at most every 0.25 s)
	{
		static char s_last[160] = "";
		static float s_next = 0.0f;
		char now[160];
		int len = snprintf( now, sizeof( now ), "drawn=%d", n );
		for( int s = 1; s <= (int)Skip::Blocked; s++ )
			if( skipped[s] && len < (int)sizeof( now ) - 24 ) len += snprintf( now + len, sizeof( now ) - len, " %s=%d", SkipName( (Skip)s ), skipped[s] );
		if( strcmp( now, s_last ) && flTime >= s_next )
		{
			gEngfuncs.Con_DPrintf( "TFTAGS draw %s\n", now );
			snprintf( s_last, sizeof( s_last ), "%s", now );
			s_next = flTime + 0.25f;
		}
	}
	for( int k = 0; k < n; k++ )
	{
		const Drawn &d = list[k];
		const tf_tdm_rules::Rgb c = { (unsigned char)d.r, (unsigned char)d.g, (unsigned char)d.b };
		const int barX = d.lay.barX;
		DrawBar( barX, d.lay.healthY, kBarWidthPx, kHealthBarPx, d.health, c );
		DrawBar( barX, d.lay.armourY, kBarWidthPx, kArmourBarPx, d.armour, c );
		gEngfuncs.pfnDrawSetTextColor( 0.0f, 0.0f, 0.0f );
		DrawConsoleString( d.lay.nameX + 1, d.lay.nameY + 1, d.name );
		gEngfuncs.pfnDrawSetTextColor( d.r / 255.0f, d.g / 255.0f, d.b / 255.0f );
		DrawConsoleString( d.lay.nameX, d.lay.nameY, d.name );
	}
}
}
