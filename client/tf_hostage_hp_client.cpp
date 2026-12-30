/*
tf_hostage_hp_client.cpp - Tactical Force P15cu.1: the client side of the hostage health bar (see the header and TACTICAL_FORCE.md "Hostage HP bar (P15cu.1)")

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
#include "tf_overhead_draw.h"
#include "tf_hostage_hp.h"
#include "tf_hostage_hp_client.h"
#include "tf_killcam_client.h"
#include "tf_flash_effect.h"
#include <string.h>
#include <stdio.h>

using namespace tf_hostage_hp;

namespace
{
struct Stored { bool present; int health; };
Stored g_hp[2048];
List g_list;	// the last message, in its order
int g_count = 0;

struct Drawn { int ent; float distance; BarBox box; int health; };

void Fill( const List &l )
{
	memset( g_hp, 0, sizeof( g_hp ));
	g_count = 0;
	for( int i = 0; i < l.n; i++ )
	{
		if( l.e[i].ent >= 2048 ) continue;
		g_hp[l.e[i].ent].present = true;
		g_hp[l.e[i].ent].health = l.e[i].health;
		g_count++;
	}
	g_list = l;
}
}

namespace tf_hostage_hp_client
{
int MsgTFHostHP( const char *pszName, int iSize, void *pbuf )
{
	List l;
	if( !Decode( (const unsigned char *)pbuf, iSize, l ))
		l.n = 0;	// a bad message counts as an empty one: the store is never left stale
	Fill( l );
	char buf[200];
	int at = 0;
	buf[0] = 0;
	for( int i = 0; i < l.n && at < (int)sizeof( buf ) - 16; i++ )
		at += snprintf( buf + at, sizeof( buf ) - at, "%s%d:%d", i ? "," : "", (int)l.e[i].ent, (int)l.e[i].health );
	gEngfuncs.Con_DPrintf( "TFHOSTHP client n=%d list=%s\n", g_count, buf[0] ? buf : "-" );
	return 1;
}

void Reset( void )
{
	memset( g_hp, 0, sizeof( g_hp ));
	g_count = 0;
	g_list.n = 0;
}

bool Has( int ent, int &health )
{
	if( ent < 1 || ent >= 2048 || !g_hp[ent].present ) return false;
	health = g_hp[ent].health;
	return true;
}

int Count( void ) { return g_count; }

bool DrawBarAt( float anchorX, float anchorY, int healthPct )
{
	const BarBox b = PlaceBar( anchorX, anchorY, ScreenWidth, ScreenHeight );
	if( !b.onScreen ) return false;
	tf_overhead_draw::DrawBar( b.x, b.y, b.w, b.h, healthPct, kBarRgb[0], kBarRgb[1], kBarRgb[2] );
	return true;
}

void Draw( float flTime )
{
	if( !g_count ) return;
	const bool hudDraw = gHUD.m_pCvarDraw && gHUD.m_pCvarDraw->value != 0.0f, hideAll = ( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL ) != 0, intermission = gHUD.m_iIntermission != 0;
	const bool killcam = tf_killcam_client::HidesHud(), scope = HUD_SniperScopeActive();
	const float flash = TF_FlashEffect_Query( flTime ).white;
	const int maxClients = gEngfuncs.GetMaxClients();
	if( !tf_name_tags::HudAllows( hudDraw, hideAll, intermission, killcam, scope, flash, gHUD.m_tfMode, maxClients )) return;

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	if( !lp ) return;
	const Vector eye = GetVieworg();

	Drawn list[kMaxHostages];
	int n = 0;
	int skipped[(int)tf_name_tags::Skip::Blocked + 1] = {};
	for( int k = 0; k < g_list.n && n < kMaxHostages; k++ )
	{
		const int i = g_list.e[k].ent;
		if( i < 1 || i >= 2048 || !g_hp[i].present ) continue;
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		tf_name_tags::Candidate c;
		memset( &c, 0, sizeof( c ));
		c.index = i; c.localIndex = lp->index; c.watchedIndex = 0;
		c.traceClear = true;
		c.hasTeamColour = true;
		if( ent )
		{
			c.inPacket = ent->curstate.messagenum == lp->curstate.messagenum;
			c.noDraw = ( ent->curstate.effects & EF_NODRAW ) != 0;
		}
		if( !ent )
		{
			skipped[(int)tf_name_tags::Skip::NotInPacket]++;
			continue;
		}
		const bool duck = ent->curstate.usehull == 1;
		const float top = ent->curstate.maxs[2];
		const Vector org( ent->origin.x, ent->origin.y, ent->origin.z );
		const Vector head( org.x, org.y, org.z + HeadHeight( top, duck ));
		const Vector anchor( org.x, org.y, org.z + AnchorHeight( top, duck ));
		Vector scr;
		c.behindCamera = WorldToScreen( anchor, scr ) != 0;
		Drawn d;
		memset( &d, 0, sizeof( d ));
		if( !c.behindCamera )
		{
			d.box = PlaceBar( scr[0], scr[1], ScreenWidth, ScreenHeight );
			c.labelOnScreen = d.box.onScreen;
		}
		c.distance = ( head - eye ).Length();
		tf_name_tags::Skip why = tf_name_tags::Classify( c );
		if( why == tf_name_tags::Skip::None )
		{
			c.traceClear = tf_overhead_draw::HeadClear( eye, head );
			why = tf_name_tags::Classify( c );
		}
		if( why != tf_name_tags::Skip::None ) { skipped[(int)why]++; continue; }
		d.ent = i; d.distance = c.distance; d.health = g_hp[i].health;
		list[n++] = d;
	}
	// the farthest first: the nearest bar ends up on top
	for( int a = 1; a < n; a++ )
	{
		Drawn t = list[a];
		int b = a;
		while( b > 0 && list[b - 1].distance < t.distance ) { list[b] = list[b - 1]; b--; }
		list[b] = t;
	}
	{
		static char s_last[160] = "";
		static float s_next = 0.0f;
		char now[160];
		int len = snprintf( now, sizeof( now ), "drawn=%d", n );
		for( int s = 1; s <= (int)tf_name_tags::Skip::Blocked; s++ )
			if( skipped[s] && len < (int)sizeof( now ) - 24 ) len += snprintf( now + len, sizeof( now ) - len, " %s=%d", tf_name_tags::SkipName( (tf_name_tags::Skip)s ), skipped[s] );
		if( strcmp( now, s_last ) && flTime >= s_next )
		{
			gEngfuncs.Con_DPrintf( "TFHOSTHP draw %s\n", now );
			snprintf( s_last, sizeof( s_last ), "%s", now );
			s_next = flTime + 0.25f;
		}
	}
	for( int k = 0; k < n; k++ )
		tf_overhead_draw::DrawBar( list[k].box.x, list[k].box.y, list[k].box.w, list[k].box.h, list[k].health, kBarRgb[0], kBarRgb[1], kBarRgb[2] );
}
}
