/*
tf_hitbox_debug.cpp - Tactical Force P15ct.2 (R7): tf_dev_hitboxes <player#> [seconds] and tf_dev_hitboxes_probe <player#>
Test build only (the file is empty without TF_DEV_TESTS). Shows whether the hit boxes the engine traces bullets against line up with the model the client draws:
  red    = the hit boxes the engine traces now (pfnGetBonePosition goes through the tf_hitbox_pose hook: the active context's pose)
  green  = the same boxes on the current drawn pose (tf_hitbox_pose::PoseNow: upper sequence + gait layer + 9-way blend + controllers, what the client draws)
  yellow = the stock engine's pose (what the engine traced before P15ct.9; the hook passes through for the call)
Prints TFHITBOX snap ... and TFHITBOX probe / probe-sum lines (the probe fires a real trace at the centre of every drawn box and reads the hit group the engine reports).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "studio.h"
#include "tf_shield_server.h"
#include "tf_hitbox_pose.h"
#include "usercmd.h"
#include "matrix.h"
#include "weapons/tf_shield.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

void TF_Hitbox_TestFrame( void );	// server/tf_hitbox_test.cpp
namespace
{
cvar_t g_cvShotLog = { "tf_dev_hitbox_shotlog", "0", 0 };	// 1 = TFHITBOX served lines (the end-to-end gap measurement, hitbox_gap.py)
const int kMaxBoxes = 64;
bool Ducked( CBasePlayer *pl ) { return FBitSet( pl->pev->flags, FL_DUCKING ) || pl->pev->view_ofs.z < 16.0f; }
struct Snap
{
	bool active = false;
	float until = 0.0f;
	int n = 0;
	float red[kMaxBoxes][8][3], green[kMaxBoxes][8][3], yellow[kMaxBoxes][8][3];
	int cursor = 0, yellowCursor = 0;
} g_snap;

void Corners( const float m[4][3], const float mn[3], const float mx[3], float out[8][3] )
{
	for( int i = 0; i < 8; i++ )
	{
		const float p[3] = { ( i & 1 ) ? mx[0] : mn[0], ( i & 2 ) ? mx[1] : mn[1], ( i & 4 ) ? mx[2] : mn[2] };
		tf_shield::TransformPoint( m, p, out[i] );
	}
}

CBasePlayer *PlayerArg( void )
{
	if( CMD_ARGC() < 2 )
		return nullptr;
	const int n = atoi( CMD_ARGV( 1 ));
	if( n < 1 || n > gpGlobals->maxClients )
		return nullptr;
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( n );
	return p && p->IsPlayer() ? p : nullptr;
}

// the hook's pose of every bone (pfnGetBonePosition goes through tf_hitbox_pose: the active context's pose)
void HookPose( CBasePlayer *pl, int bones, float ( *out )[4][3] )
{
	for( int i = 0; i < bones; i++ )
	{
		Vector o, a;
		g_engfuncs.pfnGetBonePosition( pl->edict(), i, o, a );
		const float org[3] = { o.x, o.y, o.z }, ang[3] = { a.x, a.y, a.z };
		tf_shield::FromOriginAngles( org, ang, out[i] );
	}
}

// the stock engine's pose with the inputs its hull code gives a player (the Half-Life pitch blend, controllers 0x7F, no second blend), the hook passing through
void EnginePose( CBasePlayer *pl, const studiohdr_t *hdr, float ( *out )[4][3] )
{
	entvars_t *pv = pl->pev;
	const Vector savedAngles = pv->angles;
	byte savedCtrl[4], savedBlend[2];
	memcpy( savedCtrl, pv->controller, 4 );
	memcpy( savedBlend, pv->blending, 2 );
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex ) + ( pv->sequence >= 0 && pv->sequence < hdr->numseq ? pv->sequence : 0 );
	float pitch = pv->angles[0];
	int blend = (int)( pitch * 3 );
	if( blend < sd->blendstart[0] ) { pitch -= sd->blendstart[0] / 3.0f; blend = 0; }
	else if( blend > sd->blendend[0] ) { pitch -= sd->blendend[0] / 3.0f; blend = 255; }
	else
	{
		blend = sd->blendend[0] - sd->blendstart[0] < 0.1f ? 127 : (int)( 255.0f * ( blend - sd->blendstart[0] ) / ( sd->blendend[0] - sd->blendstart[0] ));
		pitch = 0.0f;
	}
	pv->angles[0] = pitch;
	pv->controller[0] = pv->controller[1] = pv->controller[2] = pv->controller[3] = 0x7F;
	pv->blending[0] = (byte)blend;
	pv->blending[1] = 0;
	tf_hitbox_pose::ForceEngine( true );
	HookPose( pl, hdr->numbones, out );
	tf_hitbox_pose::ForceEngine( false );
	pv->angles = savedAngles;
	memcpy( pv->controller, savedCtrl, 4 );
	memcpy( pv->blending, savedBlend, 2 );
}

void Mid( const float c[8][3], float out[3] )
{
	out[0] = out[1] = out[2] = 0.0f;
	for( int i = 0; i < 8; i++ )
		for( int k = 0; k < 3; k++ )
			out[k] += c[i][k] * 0.125f;
}

bool Prepare( CBasePlayer *pl, const studiohdr_t *&hdr, float ( *eng )[4][3], float ( *drawn )[4][3], float ( *hook )[4][3] = nullptr )
{
	hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	if( !hdr || hdr->ident != IDSTUDIOHEADER || hdr->numhitboxes <= 0 || hdr->numbones > MAXSTUDIOBONES )
		return false;
	EnginePose( pl, hdr, eng );
	if( hook )
		HookPose( pl, hdr->numbones, hook );
	return tf_shield_server::DrawnPose( pl, drawn, MAXSTUDIOBONES ) == hdr->numbones;
}

void SnapCore( CBasePlayer *pl, bool store, bool verbose )
{
	const int pn = ENTINDEX( pl->edict());
	static float eng[MAXSTUDIOBONES][4][3], drawn[MAXSTUDIOBONES][4][3], hook[MAXSTUDIOBONES][4][3];
	const studiohdr_t *hdr;
	if( !Prepare( pl, hdr, eng, drawn, hook ))
	{
		ALERT( at_console, "TFHITBOX snap player=%d the model cannot be posed\n", pn);
		return;
	}
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	const mstudiobone_t *bn = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	int nb = 0;
	if( store )
		g_snap.n = 0;
	int worst = -1, pelvis = 0;
	float worstGap = -1.0f, coreGap = 0.0f, hookGap = 0.0f;	// coreGap: the worst of the head, chest and stomach boxes (hit groups 1 to 3)
	for( int i = 0; i < hdr->numbones; i++ )
		if( strstr( bn[i].name, "Pelvis" ) || strstr( bn[i].name, "pelvis" ))
		{
			pelvis = i;
			break;
		}
	for( int i = 0; i < hdr->numhitboxes && nb < kMaxBoxes; i++ )
	{
		if( hb[i].bone < 0 || hb[i].bone >= hdr->numbones )
			continue;
		const int k = nb++;
		static float tmpRed[kMaxBoxes][8][3], tmpGreen[kMaxBoxes][8][3], tmpYellow[kMaxBoxes][8][3];
		float ( *rd )[8][3] = store ? g_snap.red : tmpRed;
		float ( *gr )[8][3] = store ? g_snap.green : tmpGreen;
		float ( *ye )[8][3] = store ? g_snap.yellow : tmpYellow;
		Corners( hook[hb[i].bone], hb[i].bbmin, hb[i].bbmax, rd[k] );
		Corners( eng[hb[i].bone], hb[i].bbmin, hb[i].bbmax, ye[k] );
		Corners( drawn[hb[i].bone], hb[i].bbmin, hb[i].bbmax, gr[k] );
		float a[3], b[3];
		Mid( ye[k], a );	// the printed gap is the OLD engine pose against the drawn one (task 40's number); hook-gap is the pose traced now against the drawn one
		Mid( gr[k], b );
		float hk[3];
		Mid( rd[k], hk );
		const float hgap = sqrtf(( hk[0] - b[0] ) * ( hk[0] - b[0] ) + ( hk[1] - b[1] ) * ( hk[1] - b[1] ) + ( hk[2] - b[2] ) * ( hk[2] - b[2] ));
		if( hgap > hookGap ) hookGap = hgap;
		const float gap = sqrtf(( a[0] - b[0] ) * ( a[0] - b[0] ) + ( a[1] - b[1] ) * ( a[1] - b[1] ) + ( a[2] - b[2] ) * ( a[2] - b[2] ));
		if( verbose )
		ALERT( at_console, "TFHITBOX box player=%d box=%d group=%d bone=%s gap=%.1f\n", pn, i, hb[i].group, bn[hb[i].bone].name, gap );
		if( gap > worstGap ) { worstGap = gap; worst = i; }
		if( hb[i].group >= 1 && hb[i].group <= 3 && gap > coreGap ) coreGap = gap;
	}
	const float dx = eng[pelvis][3][0] - drawn[pelvis][3][0], dy = eng[pelvis][3][1] - drawn[pelvis][3][1], dz = eng[pelvis][3][2] - drawn[pelvis][3][2];
	const float speed = sqrtf( pl->pev->velocity.x * pl->pev->velocity.x + pl->pev->velocity.y * pl->pev->velocity.y );
	ALERT( at_console, "TFHITBOX snap player=%d bot=%d seq=%d gait=%d frame=%.0f speed=%.0f ducking=%d pelvis-gap=%.1f worst-box=%d worst-gap=%.1f core-gap=%.1f hook-gap=%.2f boxes=%d viewz=%.1f flags=%d button=%d\n",
		pn, FBitSet( pl->pev->flags, FL_FAKECLIENT ) ? 1 : 0, pl->pev->sequence, pl->pev->gaitsequence, pl->pev->frame, speed,
		Ducked( pl ) ? 1 : 0, sqrtf( dx * dx + dy * dy + dz * dz ), worst, worstGap, coreGap, hookGap, nb, pl->pev->view_ofs.z, pl->pev->flags, pl->pev->button );
	if( !store )
		return;
	g_snap.n = nb;
	const float secs = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 10.0f;
	g_snap.active = true;
	g_snap.until = gpGlobals->time + ( secs > 0.0f ? secs : 10.0f );
	g_snap.cursor = 0;
}

// a real trace from `shooter`'s eye at the centre of every drawn box of `pl`; prints the lines (verbose) and the TFHITBOX probe-sum
void RunProbe( CBasePlayer *pl, CBasePlayer *host, bool verbose )
{
	const int tn = ENTINDEX( pl->edict());
	static float eng[MAXSTUDIOBONES][4][3], drawn[MAXSTUDIOBONES][4][3];
	const studiohdr_t *hdr;
	if( !Prepare( pl, hdr, eng, drawn ))
	{
		ALERT( at_console, "TFHITBOX probe player=%d the model cannot be posed\n", tn );
		return;
	}
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	int boxes = 0, match = 0, other = 0, miss = 0;
	int badGroups[16] = {};
	const Vector eye = host->pev->origin + host->pev->view_ofs;
	{
		// no line of sight from the shooter to the player's chest: nothing to measure (a wall would count as a miss)
		TraceResult los;
		UTIL_TraceLine( eye, pl->pev->origin + Vector( 0, 0, Ducked( pl ) ? 8.0f : 18.0f ), dont_ignore_monsters, host->edict(), &los );
		if( los.pHit != pl->edict())
		{
			if( verbose )
				ALERT( at_console, "TFHITBOX probe-sum player=%d shooter=%d los=0\n", tn, ENTINDEX( host->edict()));
			return;
		}
	}
	for( int i = 0; i < hdr->numhitboxes; i++ )
	{
		if( hb[i].bone < 0 || hb[i].bone >= hdr->numbones )
			continue;
		float c[8][3], mid[3];
		Corners( drawn[hb[i].bone], hb[i].bbmin, hb[i].bbmax, c );
		Mid( c, mid );
		TraceResult tr;
		UTIL_TraceLine( eye, Vector( mid[0], mid[1], mid[2] ), dont_ignore_monsters, host->edict(), &tr );
		boxes++;
		const bool hit = tr.pHit == pl->edict();
		const int got = hit ? tr.iHitgroup : -1;
		if( !hit ) { miss++; if( hb[i].group >= 0 && hb[i].group < 16 ) badGroups[hb[i].group]++; }
		else if( got == hb[i].group ) match++;
		else { other++; if( hb[i].group >= 0 && hb[i].group < 16 ) badGroups[hb[i].group]++; }
		if( verbose )
		{
			if( !hit ) ALERT( at_console, "TFHITBOX probe player=%d box=%d want=%d got=miss\n", tn, i, hb[i].group );
			else ALERT( at_console, "TFHITBOX probe player=%d box=%d want=%d got=%d\n", tn, i, hb[i].group, got );
		}
	}
	const float speed = sqrtf( pl->pev->velocity.x * pl->pev->velocity.x + pl->pev->velocity.y * pl->pev->velocity.y );
	char groups[96] = "";
	for( int g = 0; g < 9; g++ )
		if( badGroups[g] )
			snprintf( groups + strlen( groups ), sizeof( groups ) - strlen( groups ), " g%d=%d", g, badGroups[g] );
	ALERT( at_console, "TFHITBOX probe-sum player=%d shooter=%d bot=%d seq=%d gait=%d speed=%.0f ducking=%d boxes=%d match=%d other-group=%d miss=%d badgroups=%s\n", tn, ENTINDEX( host->edict()),
		FBitSet( pl->pev->flags, FL_FAKECLIENT ) ? 1 : 0, pl->pev->sequence, pl->pev->gaitsequence, speed, Ducked( pl ) ? 1 : 0, boxes, match, other, miss, groups );
}

void Snapshot_f( void )
{
	CBasePlayer *pl = PlayerArg();
	if( !pl )
	{
		ALERT( at_console, "usage: tf_dev_hitboxes <player#> [seconds]\n" );
		return;
	}
	SnapCore( pl, true, true );
}

void Probe_f( void )
{
	CBasePlayer *pl = PlayerArg();
	CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : ( pl && ENTINDEX( pl->edict()) == 1 ? 2 : 1 ));
	if( !pl || !host || !host->IsPlayer() || host == pl )
	{
		ALERT( at_console, "usage: tf_dev_hitboxes_probe <target#> [shooter#]  (the shooter defaults to player 1, or 2 when the target is player 1)\n" );
		return;
	}
	RunProbe( pl, host, true );
}

// tf_dev_hitboxes_auto <interval s> (0 = off): every interval the probe-sum of every living player, shot at by the first other living player
float g_autoEvery = 0.0f, g_autoNext = 0.0f;
void Auto_f( void )
{
	g_autoEvery = CMD_ARGC() > 1 ? (float)atof( CMD_ARGV( 1 )) : 0.0f;
	g_autoNext = gpGlobals->time;
}

void AutoFrame( void )
{
	if( g_autoEvery <= 0.0f || gpGlobals->time < g_autoNext )
		return;
	g_autoNext = gpGlobals->time + g_autoEvery;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *t = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !t || !t->IsPlayer() || !t->IsAlive())
			continue;
		for( int j = 1; j <= gpGlobals->maxClients; j++ )
		{
			CBasePlayer *s = (CBasePlayer *)UTIL_PlayerByIndex( j );
			if( s && s != t && s->IsPlayer() && s->IsAlive())
			{
				SnapCore( t, false, false );
				RunProbe( t, s, false );
				break;
			}
		}
	}
}

// tf_dev_hitboxes_cam <player#> <front|side|back> [dist]: the host (player 1, use noclip) beside the player, looking at his chest (the evidence screenshots)
void Cam_f( void )
{
	CBasePlayer *pl = PlayerArg();
	CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( !pl || !host || host == pl || CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_dev_hitboxes_cam <player#> <front|side|back> [dist]\n" );
		return;
	}
	const float dist = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 110.0f;
	const float yaw = pl->pev->angles.y * 3.14159265f / 180.0f;
	const Vector fwd( cosf( yaw ), sinf( yaw ), 0.0f ), right( sinf( yaw ), -cosf( yaw ), 0.0f );
	const char *w = CMD_ARGV( 2 );
	Vector dir = !strcmp( w, "front" ) ? fwd : ( !strcmp( w, "back" ) ? fwd * -1.0f : right );
	const Vector chest = pl->pev->origin + Vector( 0, 0, Ducked( pl ) ? 10.0f : 20.0f );
	const Vector pos = chest + dir * dist - host->pev->view_ofs;
	UTIL_SetOrigin( host, pos );
	host->pev->velocity = g_vecZero;
	const Vector look = UTIL_VecToAngles( chest - ( pos + host->pev->view_ofs ));
	host->pev->angles = Vector( -look.x, look.y, 0 );
	host->pev->v_angle = Vector( look.x, look.y, 0 );
	host->pev->fixangle = 1;
}

// tf_dev_hitboxes_when <player#> <stand|run|crouch|crouchwalk> <front|side|back>: the first frame the player is in that pose it takes the snapshot (boxes printed),
// puts the host camera beside him (unless the player is the host) and slows the game (sys_timescale 0.02) for the screenshots; tf_dev_hitboxes_when 0 cancels
int g_whenPlayer = 0;
char g_whenPose[16] = "", g_whenView[8] = "";
void When_f( void )
{
	g_whenPlayer = CMD_ARGC() > 1 ? atoi( CMD_ARGV( 1 )) : 0;
	strncpy( g_whenPose, CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "stand", sizeof( g_whenPose ) - 1 );
	strncpy( g_whenView, CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "side", sizeof( g_whenView ) - 1 );
}

bool PoseIs( CBasePlayer *pl, const char *pose )
{
	const float speed = sqrtf( pl->pev->velocity.x * pl->pev->velocity.x + pl->pev->velocity.y * pl->pev->velocity.y );
	const bool duck = Ducked( pl );
	if( !strcmp( pose, "run" )) return !duck && speed >= 100.0f && FBitSet( pl->pev->flags, FL_ONGROUND );
	if( !strcmp( pose, "crouch" )) return duck && speed < 5.0f;
	if( !strcmp( pose, "crouchwalk" )) return duck && speed >= 20.0f;
	return !duck && speed < 5.0f;
}

void WhenFrame( void )
{
	if( g_whenPlayer < 1 || g_whenPlayer > gpGlobals->maxClients )
		return;
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( g_whenPlayer );
	if( !pl || !pl->IsPlayer() || !pl->IsAlive() || !PoseIs( pl, g_whenPose ))
		return;
	SnapCore( pl, true, true );
	g_snap.until = gpGlobals->time + 600.0f;	// slowed down: lasts
	if( g_whenPlayer != 1 )
	{
		char cmd[64];
		snprintf( cmd, sizeof( cmd ), "tf_dev_hitboxes_cam %d %s 110\n", g_whenPlayer, g_whenView );
		SERVER_COMMAND( cmd );
	}
	SERVER_COMMAND( "sys_timescale 0.02\n" );
	ALERT( at_console, "TFHITBOX trigger player=%d pose=%s view=%s\n", g_whenPlayer, g_whenPose, g_whenView );
	g_whenPlayer = 0;
}

void Line( const float a[3], const float b[3], int r, int g, int bl )
{
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_LINE );
		WRITE_COORD( a[0] ); WRITE_COORD( a[1] ); WRITE_COORD( a[2] );
		WRITE_COORD( b[0] ); WRITE_COORD( b[1] ); WRITE_COORD( b[2] );
		WRITE_SHORT( 30 );	// 3 s
		WRITE_BYTE( r ); WRITE_BYTE( g ); WRITE_BYTE( bl );
	MESSAGE_END();
}
}

namespace tf_hitbox_debug
{
// tf_dev_hitbox_shotlog 1: for every command with (random_seed & 7) == 0 or the fire button down, one line per other living player with the world centre of every hit box of the pose this command traces
// (the active context: rewound to what this shooter's client drew, or the current one), the client's `drawn` lines of the same seed are the other half (scripts\hitbox_gap.py)
void ShotLog( CBasePlayer *shooter, const usercmd_t *cmd, unsigned int seed )
{
	if( g_cvShotLog.value <= 0.0f || !shooter || !cmd )
		return;
	if(( seed & 7 ) != 0 && !( cmd->buttons & IN_ATTACK ))
		return;
	int ctxShooter = 0;
	double c = 0.0, root = 0.0;
	const bool rewind = tf_hitbox_pose::ContextRewinds( ctxShooter, c, root );
	const int sn = ENTINDEX( shooter->edict());
	int ping = 0, loss = 0;
	g_engfuncs.pfnGetPlayerStats( shooter->edict(), &ping, &loss );
	double age = 0.0, snapGame = 0.0;
	const double cg = tf_hitbox_pose::ContextClientGame( &age, &snapGame );
	static matrix3x4 pose[MAXSTUDIOBONES];
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *t = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !t || t == shooter || !t->IsPlayer() || !t->IsAlive())
			continue;
		const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( t->edict());
		if( !hdr || hdr->ident != IDSTUDIOHEADER || hdr->numhitboxes <= 0 )
			continue;
		static float engPose[MAXSTUDIOBONES][4][3];
		const bool engineMode = tf_hitbox_pose::EngineMode();	// tf_dev_hitbox_pose engine: the stock engine's boxes (the "before" table)
		if( engineMode )
			EnginePose( t, hdr, engPose );
		else if( tf_hitbox_pose::PoseFor( t, pose, MAXSTUDIOBONES ) != hdr->numbones )
			continue;
		const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
		char boxes[1100];
		int len = 0;
		boxes[0] = 0;
		for( int b = 0; b < hdr->numhitboxes && len < (int)sizeof( boxes ) - 40; b++ )
		{
			float m[4][3], w[3];
			if( engineMode ) memcpy( m, engPose[hb[b].bone], sizeof( m )); else memcpy( m, &pose[hb[b].bone].mat[0][0], sizeof( m ));
			const float mid[3] = { 0.5f * ( hb[b].bbmin[0] + hb[b].bbmax[0] ), 0.5f * ( hb[b].bbmin[1] + hb[b].bbmax[1] ), 0.5f * ( hb[b].bbmin[2] + hb[b].bbmax[2] ) };
			tf_shield::TransformPoint( m, mid, w );
			len += snprintf( boxes + len, sizeof( boxes ) - len, "%d,%.1f,%.1f,%.1f ", hb[b].group, w[0], w[1], w[2] );
		}
		const float speed = sqrtf( t->pev->velocity.x * t->pev->velocity.x + t->pev->velocity.y * t->pev->velocity.y );
		ALERT( at_console, "TFHITBOX served seed=%u shooter=%d player=%d ctx=%s lat=%d cg=%.4f age=%.4f bot=%d speed=%.0f duck=%d boxes=%s\n", seed, sn, i, rewind ? "rewind" : "now", ping, cg, age,
			FBitSet( t->pev->flags, FL_FAKECLIENT ) ? 1 : 0, speed, Ducked( t ) ? 1 : 0, boxes );
	}
}

void Register( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_hitboxes", Snapshot_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hitboxes_probe", Probe_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hitboxes_auto", Auto_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hitboxes_cam", Cam_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hitboxes_when", When_f );
	CVAR_REGISTER( &g_cvShotLog );
	tf_hitbox_pose::Register();
}

// at most 40 lines a frame; the snapshot is redrawn in a loop until it expires
void Frame( void )
{
	TF_Hitbox_TestFrame();
	AutoFrame();
	WhenFrame();
	if( !g_snap.active )
		return;
	if( gpGlobals->time > g_snap.until )
	{
		g_snap.active = false;
		return;
	}
	static const int edges[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	const int total = g_snap.n * 12 * 2;
	for( int sent = 0; sent < 40 && total > 0; sent++ )
	{
		const int idx = g_snap.cursor++ % total;
		const bool green = idx >= total / 2;
		const int j = green ? idx - total / 2 : idx;
		const int box = j / 12, e = j % 12;
		const float ( *c )[3] = green ? g_snap.green[box] : g_snap.red[box];
		if( green ) Line( c[edges[e][0]], c[edges[e][1]], 0, 255, 0 );
		else Line( c[edges[e][0]], c[edges[e][1]], 255, 0, 0 );
	}
	// the old engine pose (yellow), a few edges a frame
	for( int sent = 0; sent < 20 && g_snap.n > 0; sent++ )
	{
		const int idx = g_snap.yellowCursor++ % ( g_snap.n * 12 );
		const int box = idx / 12, e = idx % 12;
		Line( g_snap.yellow[box][edges[e][0]], g_snap.yellow[box][edges[e][1]], 255, 255, 0 );
	}
}
}

#endif // TF_DEV_TESTS
