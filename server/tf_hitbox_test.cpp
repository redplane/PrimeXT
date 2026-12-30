/*
tf_hitbox_test.cpp - tf_test_hitbox console command (Tactical Force P15ct.9)
Compiled only when TF_DEV_TESTS is defined. Server-side stages of the hit box pose hook; every stage prints one line: TFHITBOXTEST stage=<s> ... ok|FAIL.
  setup                         the hook is installed, r_studiocache 0, sv_clienttrace 1, terror / sas / vip drop their CS shield box and zombie does not
  memo <player#>                the same state twice = one build, a changed state = a rebuild
  scope <target#>               (the target's hull box is shrunk for the test) a line through a drawn box outside the shrunk box misses without a shot scope and hits with it
  context <shooter#> <target#>  a synthetic rewind context picks the states the shooter's client had received (needs a listen server with that client connected)
  far <target#>                 inside a shot scope whose segment is far from the target he gets the far pose and a trace through him hits nothing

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
#include "matrix.h"
#include "tf_hitbox_pose.h"
#include "tf_hitbox_rules.h"
#include "weapons/tf_shield.h"
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace
{
CBasePlayer *Player( int n )
{
	if( n < 1 || n > gpGlobals->maxClients )
		return nullptr;
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( n );
	return p && p->IsPlayer() && p->IsAlive() ? p : nullptr;
}

void Say( const char *stage, bool ok, const char *fmt, ... )
{
	char why[256];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( why, sizeof( why ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFHITBOXTEST stage=%s %s %s\n", stage, why, ok ? "ok" : "FAIL" );
}

void Setup( void )
{
	bool ok = tf_hitbox_pose::Installed();
	const float cache = CVAR_GET_FLOAT( "r_studiocache" ), trace = CVAR_GET_FLOAT( "sv_clienttrace" );
	ok = ok && cache == 0.0f && trace == 1.0f;
	int skip[4] = { -1, -1, -1, -1 };
	static const char *keys[4] = { "terror", "sas", "vip", "zombie" };
	for( int k = 0; k < 4; k++ )
	{
		char path[96];
		snprintf( path, sizeof( path ), "models/player/%s/%s.mdl", keys[k], keys[k] );
		int len = 0;
		byte *data = LOAD_FILE( path, &len );
		if( !data )
			continue;
		const studiohdr_t *hdr = (const studiohdr_t *)data;
		if( hdr->ident == IDSTUDIOHEADER && hdr->numhitboxes > 0 )
		{
			const mstudiobbox_t *hb = (const mstudiobbox_t *)( data + hdr->hitboxindex );
			int groups[128];
			const int nb = hdr->numhitboxes < 128 ? hdr->numhitboxes : 128;
			for( int i = 0; i < nb; i++ ) groups[i] = hb[i].group;
			skip[k] = tf_hitbox_rules::SkipLastBox( groups, nb );
		}
		FREE_FILE( data );
	}
	ok = ok && skip[0] == 1 && skip[1] == 1 && skip[2] == 1 && skip[3] == 0;
	Say( "setup", ok, "hook=%d studiocache=%g clienttrace=%g skip-last terror=%d sas=%d vip=%d zombie=%d", tf_hitbox_pose::Installed() ? 1 : 0, cache, trace, skip[0], skip[1], skip[2], skip[3] );
}

void Memo( int n )
{
	CBasePlayer *p = Player( n );
	if( !p )
	{
		Say( "memo", false, "no such living player %d", n );
		return;
	}
	static matrix3x4 pose[MAXSTUDIOBONES];
	tf_hitbox_pose::ResetStats();
	// a state nobody has seen yet: one build, then copies
	p->pev->frame += 3.0f;
	const int a = tf_hitbox_pose::PoseNow( p, pose, MAXSTUDIOBONES );
	const int b = tf_hitbox_pose::PoseNow( p, pose, MAXSTUDIOBONES );
	const int builds1 = tf_hitbox_pose::GetStats().buildsNow, hits1 = tf_hitbox_pose::GetStats().memoHits;
	p->pev->frame += 5.0f;
	tf_hitbox_pose::PoseNow( p, pose, MAXSTUDIOBONES );
	const int builds2 = tf_hitbox_pose::GetStats().buildsNow;
	Say( "memo", a > 0 && a == b && builds1 == 1 && hits1 == 1 && builds2 == 2, "bones=%d same-state builds=%d hits=%d changed-state builds=%d", a, builds1, hits1, builds2 );
}

// a line through the middle of the drawn box farthest from the player's origin, from outside along the horizontal radial direction; true when it hit the player
bool ShotAtFarBox( CBasePlayer *t, CBasePlayer *shooter, bool scope, float &outside )
{
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( t->edict());
	static matrix3x4 pose[MAXSTUDIOBONES];
	if( !hdr || tf_hitbox_pose::PoseNow( t, pose, MAXSTUDIOBONES ) != hdr->numbones )
		return false;
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	float best = -1.0f;
	Vector target;
	for( int i = 0; i < hdr->numhitboxes; i++ )
	{
		if( hb[i].group == 8 )
			continue;
		float m[4][3], w[3];
		memcpy( m, &pose[hb[i].bone].mat[0][0], sizeof( m ));
		const float mid[3] = { 0.5f * ( hb[i].bbmin[0] + hb[i].bbmax[0] ), 0.5f * ( hb[i].bbmin[1] + hb[i].bbmax[1] ), 0.5f * ( hb[i].bbmin[2] + hb[i].bbmax[2] ) };
		tf_shield::TransformPoint( m, mid, w );
		const float d = sqrtf(( w[0] - t->pev->origin.x ) * ( w[0] - t->pev->origin.x ) + ( w[1] - t->pev->origin.y ) * ( w[1] - t->pev->origin.y ));
		if( d > best ) { best = d; target = Vector( w[0], w[1], w[2] ); }
	}
	outside = best;
	Vector dir0 = target - Vector( t->pev->origin.x, t->pev->origin.y, target.z );
	dir0.z = 0.0f;
	if( dir0.Length() < 0.01f )
		dir0 = Vector( 1, 0, 0 );
	dir0 = dir0.Normalize();
	// the radial direction first, then the others: the first approach with no world in the way (the player itself ignored by ignore_monsters)
	for( int k = 0; k < 12; k++ )
	{
		const float r = k * 30.0f * 3.14159265f / 180.0f;
		const Vector dir( dir0.x * cosf( r ) - dir0.y * sinf( r ), dir0.x * sinf( r ) + dir0.y * cosf( r ), 0.0f );
		const Vector from = target + dir * 120.0f, to = target - dir * 20.0f;
		TraceResult clear;
		UTIL_TraceLine( from, target, ignore_monsters, shooter->edict(), &clear );
		if( clear.flFraction < 1.0f )
			continue;
		TraceResult tr;
		if( scope )
		{
			tf_hitbox_pose::ShotScope hs( shooter, &from, &to, 1 );
			UTIL_TraceLine( from, to, dont_ignore_monsters, shooter->edict(), &tr );
		}
		else
			UTIL_TraceLine( from, to, dont_ignore_monsters, shooter->edict(), &tr );
		return tr.pHit == t->edict();
	}
	return false;
}

void Scope( int n )
{
	CBasePlayer *t = Player( n );
	CBasePlayer *shooter = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !shooter; i++ )
		if( i != n && Player( i ))
			shooter = Player( i );
	if( !t || !shooter )
	{
		Say( "scope", false, "needs target %d and one other living player", n );
		return;
	}
	const Vector mins = t->pev->mins, maxs = t->pev->maxs;
	SET_SIZE( t->edict(), Vector( -2, -2, -2 ), Vector( 2, 2, 2 ));	// the hull box is smaller than the drawn body: every drawn part is "outside the box"
	float far1 = 0.0f, far2 = 0.0f;
	const bool without = ShotAtFarBox( t, shooter, false, far1 );
	const bool with = ShotAtFarBox( t, shooter, true, far2 );
	SET_SIZE( t->edict(), mins, maxs );
	const bool restored = ShotAtFarBox( t, shooter, false, far2 );
	( void )restored;
	Say( "scope", !without && with, "reach=%.1f without-scope-hit=%d with-scope-hit=%d", far1, without ? 1 : 0, with ? 1 : 0 );
}

void Context( int shooterN, int targetN )
{
	CBasePlayer *s = Player( shooterN ), *t = Player( targetN );
	if( !s || !t )
	{
		Say( "context", false, "needs living players %d and %d", shooterN, targetN );
		return;
	}
	const double now = tf_hitbox_pose::TestRealNow();
	double game0 = 0.0, game1 = 0.0;
	int seq0 = 0, seq1 = 0;
	float f0 = 0.0f, f1 = 0.0f;
	const int n0 = tf_hitbox_pose::TestHistory( shooterN, targetN, now - 0.02, &game0, &seq0, &f0 );
	const int n1 = tf_hitbox_pose::TestHistory( shooterN, targetN, now - 0.30, &game1, &seq1, &f1 );
	static matrix3x4 pose[MAXSTUDIOBONES];
	tf_hitbox_pose::TestSetContext( shooterN, now - 0.10, now - 0.15 );
	const int bones = tf_hitbox_pose::PoseFor( t, pose, MAXSTUDIOBONES );
	tf_hitbox_pose::TestClearContext();
	Say( "context", n0 > 0 && n1 > 0 && game0 > game1 && bones > 0, "states=%d/%d newest-game-time %.3f (20 ms back) vs %.3f (300 ms back) seq %d/%d frame %.0f/%.0f bones=%d", n0, n1, game0, game1, seq0, seq1, f0, f1, bones );
}

void Far( int n )
{
	CBasePlayer *t = Player( n );
	CBasePlayer *shooter = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !shooter; i++ )
		if( i != n && Player( i ))
			shooter = Player( i );
	if( !t || !shooter )
	{
		Say( "far", false, "needs target %d and one other living player", n );
		return;
	}
	const Vector from = t->pev->origin + Vector( 3000, 0, 0 ), to = from + Vector( 0, 500, 0 );	// a segment far from the target
	static matrix3x4 pose[MAXSTUDIOBONES];
	tf_hitbox_pose::ResetStats();
	bool farPose = false;
	bool hit = true;
	{
		tf_hitbox_pose::ShotScope hs( shooter, &from, &to, 1 );
		const int nb = tf_hitbox_pose::PoseFor( t, pose, MAXSTUDIOBONES );
		farPose = nb > 0 && pose[0].mat[3][2] < -100000.0f;
		TraceResult tr;
		UTIL_TraceLine( t->pev->origin + Vector( 60, 0, 0 ), t->pev->origin + Vector( -60, 0, 0 ), dont_ignore_monsters, shooter->edict(), &tr );
		hit = tr.pHit == t->edict();
	}
	Say( "far", farPose && !hit, "far-pose=%d trace-through-him-hit=%d far-poses=%d", farPose ? 1 : 0, hit ? 1 : 0, tf_hitbox_pose::GetStats().farPoses );
}

// face <shooter#> <target#> [dist] [yaw] [facing]: (facing = the target's heading relative to the direction to the shooter: 0 faces him, 180 turns his back, 90 shows his side)
// puts the shooter `dist` u (default 500) in front of the target along `yaw` (default 0, then every 20 degrees until the spot, the line of sight and 160 u of running room both ways are clear),
// looking at his chest; the target faces the shooter's side along the same axis (a client: fixangle; a bot: tf_dev_bot_place), ready for a shuttle (tf_dev_bot_shuttle, +forward / +back on the host)
void Face( int shooterN, int targetN, float dist, float yaw0, float facing, float levelTol )
{
	CBasePlayer *s = Player( shooterN ), *t = Player( targetN );
	if( !s || !t || s == t )
	{
		Say( "face", false, "needs two living players %d and %d", shooterN, targetN );
		return;
	}
	const Vector T = t->pev->origin;
	const bool targetIsBot = FBitSet( t->pev->flags, FL_FAKECLIENT ) != 0;
	const float base = dist;
	for( int k = 0; k < 18 * 4; k++ )
	{
		const float dists[4] = { base, base * 0.8f, base * 0.6f, base * 0.45f };
		dist = dists[k / 18];
		const float yaw = yaw0 + ( k % 18 ) * 20.0f;
		const float r = yaw * 3.14159265f / 180.0f;
		const Vector fwd( cosf( r ), sinf( r ), 0.0f );
		TraceResult tr;
		// running room both ways
		UTIL_TraceHull( T, T + fwd * 140.0f, ignore_monsters, human_hull, t->edict(), &tr );
		if( tr.flFraction < 1.0f )
			continue;
		UTIL_TraceHull( T, T - fwd * 140.0f, ignore_monsters, human_hull, t->edict(), &tr );
		if( tr.flFraction < 1.0f )
			continue;
		const Vector want = T + fwd * dist;
		UTIL_TraceLine( want + Vector( 0, 0, 40 ), want - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
		if( tr.flFraction >= 1.0f || tr.fStartSolid )
			continue;
		const Vector spot( want.x, want.y, tr.vecEndPos.z + 37.0f );
		if( fabsf( spot.z - T.z ) > levelTol )
			continue;	// level ground: the shooter's eye is about at the target's chest (a shot from far below or above crosses other boxes first)
		UTIL_TraceHull( spot, spot, ignore_monsters, human_hull, s->edict(), &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			continue;
		const Vector eye = spot + s->pev->view_ofs, chest = T + Vector( 0, 0, 12 );
		UTIL_TraceLine( eye, chest, ignore_monsters, s->edict(), &tr );
		if( tr.flFraction < 1.0f )
			continue;
		UTIL_SetOrigin( s, spot );
		s->pev->velocity = g_vecZero;
		const Vector look = UTIL_VecToAngles( chest - eye );
		s->pev->angles = Vector( -look.x, look.y, 0 );
		s->pev->v_angle = Vector( look.x, look.y, 0 );
		s->pev->fixangle = 1;
		if( targetIsBot )
		{
			char cmd[128];
			snprintf( cmd, sizeof( cmd ), "tf_dev_bot_place %d %.1f %.1f %.1f %.1f\n", targetN, T.x, T.y, T.z, yaw + facing );
			SERVER_COMMAND( cmd );
		}
		else
		{
			t->pev->angles = Vector( 0, yaw + facing, 0 );
			t->pev->v_angle = Vector( 0, yaw + facing, 0 );
			t->pev->fixangle = 1;
		}
		Say( "face", true, "shooter=%d at (%.0f %.0f %.0f) target=%d yaw=%.0f dist=%.0f", shooterN, spot.x, spot.y, spot.z, targetN, yaw, dist );
		return;
	}
	Say( "face", false, "no clear spot found around the target" );
}

// run <file>: a script of console commands, one per line, run by the server clock: a line "wait <seconds>" pauses the script (real time, not frames), "#" starts a comment line
char *g_script = nullptr;
int g_scriptLen = 0, g_scriptPos = 0;
float g_scriptAt = 0.0f;

void Run( const char *file )
{
	if( g_script )
		FREE_FILE( g_script );
	g_script = nullptr;
	int len = 0;
	g_script = (char *)LOAD_FILE( (char *)file, &len );
	g_scriptLen = g_script ? len : 0;
	g_scriptPos = 0;
	g_scriptAt = 0.0f;
	Say( "run", g_script != nullptr, "file=%s bytes=%d", file, g_scriptLen );
}

void ScriptFrame( void )
{
	while( g_script && g_scriptPos < g_scriptLen && gpGlobals->time >= g_scriptAt )
	{
		char line[200];
		int n = 0;
		while( g_scriptPos < g_scriptLen && g_script[g_scriptPos] != '\n' && n < (int)sizeof( line ) - 2 )
		{
			if( g_script[g_scriptPos] != '\r' )
				line[n++] = g_script[g_scriptPos];
			g_scriptPos++;
		}
		g_scriptPos++;
		line[n] = 0;
		if( !line[0] || line[0] == '#' )
			continue;
		if( !strncmp( line, "wait ", 5 ))
		{
			g_scriptAt = gpGlobals->time + (float)atof( line + 5 );
			return;
		}
		strncat( line, "\n", sizeof( line ) - strlen( line ) - 1 );
		SERVER_COMMAND( line );
	}
	if( g_script && g_scriptPos >= g_scriptLen )
	{
		FREE_FILE( g_script );
		g_script = nullptr;
	}
}

// when <humans> <console command>: once that many human players are alive in the game (and 5 s later) the command runs once (the evidence scripts start when the second client has joined)
char g_whenCmd[160] = "";
int g_whenHumans = 0;
float g_whenAt = 0.0f;
bool g_whenArmed = false;

void When( int humans, const char *cmd )
{
	snprintf( g_whenCmd, sizeof( g_whenCmd ), "%s\n", cmd );
	g_whenHumans = humans;
	g_whenAt = 0.0f;
	g_whenArmed = true;
	Say( "when", true, "armed humans=%d command=%s", humans, cmd );
}

// bring <player#> <to#> [radius]: puts the first player beside the second, on a floor spot a human hull fits (a bot through tf_dev_bot_place), so a test starts in open ground
void Bring( int n, int to, float radius )
{
	CBasePlayer *p = Player( n ), *t = Player( to );
	if( !p || !t || p == t )
	{
		Say( "bring", false, "needs two living players %d and %d", n, to );
		return;
	}
	for( int k = 0; k < 36; k++ )
	{
		const float r = k * 10.0f * 3.14159265f / 180.0f;
		const Vector want = t->pev->origin + Vector( cosf( r ), sinf( r ), 0.0f ) * radius;
		TraceResult tr;
		UTIL_TraceLine( want + Vector( 0, 0, 40 ), want - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
		if( tr.flFraction >= 1.0f || tr.fStartSolid )
			continue;
		const Vector spot( want.x, want.y, tr.vecEndPos.z + 37.0f );
		if( fabsf( spot.z - t->pev->origin.z ) > 10.0f )
			continue;	// level with the player it is brought to
		UTIL_TraceHull( spot, spot, ignore_monsters, human_hull, p->edict(), &tr );
		if( tr.fStartSolid || tr.fAllSolid )
			continue;
		if( FBitSet( p->pev->flags, FL_FAKECLIENT ))
		{
			char cmd[128];
			snprintf( cmd, sizeof( cmd ), "tf_dev_bot_place %d %.1f %.1f %.1f %.1f\n", n, spot.x, spot.y, spot.z, p->pev->v_angle.y );
			SERVER_COMMAND( cmd );
		}
		else
		{
			UTIL_SetOrigin( p, spot );
			p->pev->velocity = g_vecZero;
		}
		Say( "bring", true, "player=%d at (%.0f %.0f %.0f) beside player %d", n, spot.x, spot.y, spot.z, to );
		return;
	}
	Say( "bring", false, "no free floor spot around player %d", to );
}

// cmd <client#> <command...>: a console command run by that client (the evidence shooter fires, aims and changes its cvars through it)
void ClientCmd( int n, const char *text )
{
	CBasePlayer *p = Player( n );
	if( !p || FBitSet( p->pev->flags, FL_FAKECLIENT ))
	{
		Say( "cmd", false, "no living human client %d", n );
		return;
	}
	CLIENT_COMMAND( p->edict(), (char *)"%s\n", text );
}

// god <player#> <0|1>: the player takes no damage and is no target of the bots (the evidence shooters and targets stay alive)
void God( int n, int on )
{
	CBasePlayer *p = Player( n );
	if( !p )
	{
		Say( "god", false, "no living player %d", n );
		return;
	}
	if( on ) p->pev->flags |= FL_GODMODE | FL_NOTARGET;
	else p->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
	Say( "god", true, "player=%d on=%d", n, on );
}

void Cmd_TestHitbox_f( void )
{
	const char *stage = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "";
	const int a = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : 1, b = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 2;
	if( !strcmp( stage, "setup" )) Setup();
	else if( !strcmp( stage, "memo" )) Memo( a );
	else if( !strcmp( stage, "scope" )) Scope( a );
	else if( !strcmp( stage, "context" )) Context( a, b );
	else if( !strcmp( stage, "far" )) Far( a );
	else if( !strcmp( stage, "god" )) God( a, b );
	else if( !strcmp( stage, "bring" )) Bring( a, b, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 150.0f );
	else if( !strcmp( stage, "cmd" ))
	{
		char text[160] = "";
		for( int i = 3; i < CMD_ARGC(); i++ )
		{
			strncat( text, CMD_ARGV( i ), sizeof( text ) - strlen( text ) - 2 );
			strncat( text, " ", sizeof( text ) - strlen( text ) - 1 );
		}
		ClientCmd( a, text );
	}
	else if( !strcmp( stage, "run" )) Run( CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "" );
	else if( !strcmp( stage, "when" ))
	{
		char cmd[160] = "";
		for( int i = 3; i < CMD_ARGC(); i++ )
		{
			strncat( cmd, CMD_ARGV( i ), sizeof( cmd ) - strlen( cmd ) - 2 );
			strncat( cmd, " ", sizeof( cmd ) - strlen( cmd ) - 1 );
		}
		When( a, cmd );
	}
	else if( !strcmp( stage, "face" )) Face( a, b, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 500.0f, CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f, CMD_ARGC() > 6 ? (float)atof( CMD_ARGV( 6 )) : 0.0f, CMD_ARGC() > 7 ? (float)atof( CMD_ARGV( 7 )) : 10.0f );
	else ALERT( at_console, "usage: tf_test_hitbox <setup|memo <p#>|scope <target#>|context <shooter#> <target#>|far <target#>>\n" );
}
}

void TF_Hitbox_TestFrame( void )
{
	ScriptFrame();
	if( !g_whenArmed )
		return;
	int humans = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = Player( i );
		if( p && !FBitSet( p->pev->flags, FL_FAKECLIENT ))
			humans++;
	}
	if( humans < g_whenHumans )
	{
		g_whenAt = 0.0f;
		return;
	}
	if( g_whenAt == 0.0f )
		g_whenAt = gpGlobals->time + 5.0f;
	else if( gpGlobals->time >= g_whenAt )
	{
		g_whenArmed = false;
		SERVER_COMMAND( g_whenCmd );
	}
}

void TF_Hitbox_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_hitbox", Cmd_TestHitbox_f );
}

#endif // TF_DEV_TESTS
