/*
tf_hitbox_drawn.cpp - Tactical Force P15ct.9: see tf_hitbox_drawn.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "matrix.h"
#include "event_api.h"
#include "pm_defs.h"
#include "pm_shared.h"
#include "tf_hitbox_drawn.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace
{
cvar_t *g_cvShotLog = nullptr, *g_cvDrawnCheck = nullptr, *g_cvAim = nullptr;

struct Drawn
{
	bool valid = false;
	float time = 0.0f;
	float stair = 0.0f;
	int n = 0;
	int group[48];
	float c[48][3];
};
Drawn g_drawn[33], g_prevDrawn[33];

struct AimBox { bool valid = false; float time = 0.0f; float centre[8][3]; bool has[9] = {}; } g_aim[33];

struct Pending
{
	bool active = false;
	unsigned int seed = 0;
	float time = 0.0f;
	bool printed[33] = {};
} g_pending;
}

namespace tf_hitbox_drawn
{
void Register( void )
{
	g_cvShotLog = gEngfuncs.pfnRegisterVariable( "tf_dev_hitbox_shotlog", "0", FCVAR_CLIENTDLL );
	g_cvDrawnCheck = gEngfuncs.pfnRegisterVariable( "tf_dev_hitbox_drawncheck", "0", FCVAR_CLIENTDLL );
	g_cvAim = gEngfuncs.pfnRegisterVariable( "tf_dev_hitbox_aim", "0", FCVAR_CLIENTDLL );
}

bool ShotLogOn( void ) { return g_cvShotLog && g_cvShotLog->value > 0.0f; }
bool DrawnCheckOn( void ) { return g_cvDrawnCheck && g_cvDrawnCheck->value > 0.0f; }

// the boxes as drawn at the command's time: the frame before the command and the frame after it bracket it, the centres are interpolated between them (a frame is 16 to 20 ms: a running player moves 3 u in one)
static void Print( int ent )
{
	const Drawn &d = g_drawn[ent], &p = g_prevDrawn[ent];
	float f = 1.0f;
	const bool bracket = p.valid && p.n == d.n && p.time <= g_pending.time && d.time > p.time;
	if( bracket )
		f = ( g_pending.time - p.time ) / ( d.time - p.time );
	char boxes[1100];
	int len = 0;
	boxes[0] = 0;
	for( int i = 0; i < d.n && len < (int)sizeof( boxes ) - 40; i++ )
	{
		float x[3];
		for( int k = 0; k < 3; k++ )
			x[k] = bracket ? p.c[i][k] + ( d.c[i][k] - p.c[i][k] ) * f : d.c[i][k];
		len += snprintf( boxes + len, sizeof( boxes ) - len, "%d,%.1f,%.1f,%.1f ", d.group[i], x[0], x[1], x[2] );
	}
	gEngfuncs.Con_DPrintf( "TFHITBOX drawn seed=%u player=%d stair=%.2f t=%.4f cmd=%.4f boxes=%s\n", g_pending.seed, ent, d.stair, d.time, g_pending.time, boxes );
}

void Note( int ent, const studiohdr_t *hdr, const matrix3x4 *bones, float stair )
{
	if( g_cvAim && g_cvAim->value > 0.0f && ent >= 1 && ent <= 32 && hdr && hdr->numhitboxes > 0 && hdr->hitboxindex > 0 )
	{
		const int want = (int)g_cvAim->value;
		const mstudiobbox_t *ab = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
		AimBox &a = g_aim[ent];
		a.valid = false;
		// an arm (groups 4, 5) is aimed at its most distal box (the hand): the upper arm box lies inside the chest boxes; the other groups at their first box
		int pick = -1;
		float far2 = -1.0f;
		for( int i = 0; i < hdr->numhitboxes; i++ )
			if( ab[i].group == want )
			{
				if( want != 4 && want != 5 )
				{
					pick = i;
					break;
				}
				const Vector mid( 0.5f * ( ab[i].bbmin[0] + ab[i].bbmax[0] ), 0.5f * ( ab[i].bbmin[1] + ab[i].bbmax[1] ), 0.5f * ( ab[i].bbmin[2] + ab[i].bbmax[2] ));
				const Vector w = bones[ab[i].bone].VectorTransform( mid );
				const float dx = w.x - bones[0].GetOrigin().x, dy = w.y - bones[0].GetOrigin().y;
				if( dx * dx + dy * dy > far2 ) { far2 = dx * dx + dy * dy; pick = i; }
			}
		for( int i = 0; i < hdr->numhitboxes && pick >= 0; i++ )
			if( i == pick )
			{
				// the box centre; the head (group 1) is aimed at its upper part: seen from behind and level, the shoulders (chest boxes) cover the lower half of the head box
				Vector c( 0, 0, 0 ), top = c;
				float topZ = -1e9f;
				for( int k = 0; k < 8; k++ )
				{
					const Vector corner( ( k & 1 ) ? ab[i].bbmax[0] : ab[i].bbmin[0], ( k & 2 ) ? ab[i].bbmax[1] : ab[i].bbmin[1], ( k & 4 ) ? ab[i].bbmax[2] : ab[i].bbmin[2] );
					const Vector wc = bones[ab[i].bone].VectorTransform( corner );
					c = c + wc * 0.125f;
					if( wc.z > topZ ) { topZ = wc.z; top = wc; }
				}
				const Vector w = want == 1 ? c + ( top - c ) * 0.7f : c;
				a.centre[0][0] = w.x; a.centre[0][1] = w.y; a.centre[0][2] = w.z;
				a.valid = true;
				a.time = gEngfuncs.GetClientTime();
				break;
			}
	}
	if( !ShotLogOn() || ent < 1 || ent > 32 || !hdr || hdr->numhitboxes <= 0 || hdr->hitboxindex <= 0 )
		return;
	const float now = gEngfuncs.GetClientTime();
	Drawn &d = g_drawn[ent];
	if( d.valid && now > d.time )
		g_prevDrawn[ent] = d;
	d.valid = true;
	d.time = now;
	d.stair = stair;
	d.n = hdr->numhitboxes < 48 ? hdr->numhitboxes : 48;
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	for( int i = 0; i < d.n; i++ )
	{
		const Vector mid( 0.5f * ( hb[i].bbmin[0] + hb[i].bbmax[0] ), 0.5f * ( hb[i].bbmin[1] + hb[i].bbmax[1] ), 0.5f * ( hb[i].bbmin[2] + hb[i].bbmax[2] ));
		const Vector w = bones[hb[i].bone].VectorTransform( mid );
		d.group[i] = hb[i].group;
		d.c[i][0] = w.x; d.c[i][1] = w.y; d.c[i][2] = w.z;
	}
	if( g_pending.active && !g_pending.printed[ent] && d.time >= g_pending.time - 0.0005f )
	{
		g_pending.printed[ent] = true;
		Print( ent );
	}
}

void Command( unsigned int seed, bool attack )
{
	if( !ShotLogOn())
		return;
	if(( seed & 7 ) != 0 && !attack )
		return;
	g_pending.active = true;
	g_pending.seed = seed;
	g_pending.time = gEngfuncs.GetClientTime();
	memset( g_pending.printed, 0, sizeof( g_pending.printed ));
}

void Aim( float viewangles[3] )
{
	if( !g_cvAim || g_cvAim->value <= 0.0f )
		return;
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	if( !me )
		return;
	// the eye the server fires from: the predicted origin plus the view offset of the player move (the entity origin lags the prediction and sits on a different base)
	Vector eye( me->origin.x, me->origin.y, me->origin.z + 17.0f );
	if( PM_GetPlayerMove( ))
		eye = Vector( PM_GetPlayerMove()->origin[0] + PM_GetPlayerMove()->view_ofs[0], PM_GetPlayerMove()->origin[1] + PM_GetPlayerMove()->view_ofs[1], PM_GetPlayerMove()->origin[2] + PM_GetPlayerMove()->view_ofs[2] );
	const float now = gEngfuncs.GetClientTime();
	float bestD = 1e9f;
	Vector best;
	for( int i = 1; i <= 32; i++ )
		if( g_aim[i].valid && now - g_aim[i].time < 0.1f )
		{
			const Vector c( g_aim[i].centre[0][0], g_aim[i].centre[0][1], g_aim[i].centre[0][2] );
			const float d = ( c - eye ).Length();
			if( d < bestD ) { bestD = d; best = c; }
		}
	if( bestD > 1e8f )
		return;
	const Vector dir = best - eye;
	const float hyp = sqrtf( dir.x * dir.x + dir.y * dir.y );
	viewangles[YAW] = atan2f( dir.y, dir.x ) * ( 180.0f / 3.14159265f );
	viewangles[PITCH] = -atan2f( dir.z, hyp ) * ( 180.0f / 3.14159265f );
	static float s_next = 0.0f;
	if( now >= s_next )
	{
		s_next = now + 1.0f;
		gEngfuncs.Con_DPrintf( "TFHITBOX aim eye=(%.0f %.0f %.0f) target=(%.0f %.0f %.0f) dist=%.0f view=(%.1f %.1f)\n", eye.x, eye.y, eye.z, best.x, best.y, best.z, bestD, viewangles[PITCH], viewangles[YAW] );
	}
}

void ReportCheck( int ent, const char *model, float maxDiff )
{
	static float s_next[33];
	const float now = gEngfuncs.GetClientTime();
	if( ent < 1 || ent > 32 || now < s_next[ent] )
		return;
	s_next[ent] = now + 1.0f;
	gEngfuncs.Con_DPrintf( "TFHITBOX drawncheck ent=%d model=%s max=%.4f\n", ent, model, maxDiff );
}
}

#endif // TF_DEV_TESTS
