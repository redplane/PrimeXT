/*
tf_player_pitch_test.cpp - Tactical Force P15cc.6: the live check of a player's aim pitch pose (test build only)
tf_test_pitch set <index> <pitch>   forces the view pitch of a player or a bot (degrees, positive = down) for 3 s and logs
                                    "TFPITCH idx=<i> view=<pitch> blend0=<value> want=<value> ok|FAIL" every 0.5 s (blend0 must be tf_player_anim::AimPitchBlend( pitch ))
tf_test_pitch hold <index> <pitch>  the same, until "stop" (up to 4 players at once; the same index again replaces its pitch)
tf_test_pitch place <index> <host> <dist> [lateral]   puts that player dist u in front of the host's view (lateral u to his right), turned to show his side, standing still
tf_test_pitch demo <host> <a> <b> <pitch>...   waits until players a and b exist, places them in front of the host (a on his left, b on his right), then for each pitch holds it,
                                    2 s later takes a screenshot (the host's) and goes on; ends with stop (the evidence screenshots)
tf_test_pitch show <index>          one log line of any entity (a zombie too): its blending[0], no assert
tf_test_pitch stop                  ends the forcing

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
#include "weapons/tf_player_anim.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include <stdlib.h>
#include <string.h>

namespace
{
constexpr int kSlots = 4;
struct Slot { int index; float pitch, until, nextLog, yaw; bool hasYaw; } g_slot[kSlots];

CBaseEntity *Ent( int idx )
{
	if( idx < 1 || idx >= gpGlobals->maxEntities )
		return nullptr;
	return CBaseEntity::Instance( INDEXENT( idx ));
}

CBasePlayer *PlayerAt( const char *arg )
{
	CBaseEntity *e = Ent( atoi( arg ));
	if( !e || !e->IsPlayer())
	{
		ALERT( at_console, "tf_test_pitch: %s is not a player\n", arg );
		return nullptr;
	}
	return (CBasePlayer *)e;
}

struct Demo { bool on; int host, a, b, n, step; float pitch[8]; float next; bool shot; } g_demo;

Slot *SlotFor( int idx )
{
	for( Slot &s : g_slot )
		if( s.index == idx )
			return &s;
	for( Slot &s : g_slot )
		if( !s.index )
			return &s;
	return nullptr;
}

void Cmd_TestPitch_f( void )
{
	const char *stage = CMD_ARGV( 1 );
	if( !strcmp( stage, "stop" ))
	{
		memset( g_slot, 0, sizeof( g_slot ));
		return;
	}
	if( !strcmp( stage, "demo" ))
	{
		g_demo = Demo();
		g_demo.on = true;
		g_demo.host = atoi( CMD_ARGV( 2 ));
		g_demo.a = atoi( CMD_ARGV( 3 ));
		g_demo.b = atoi( CMD_ARGV( 4 ));
		for( int i = 5; i < CMD_ARGC() && g_demo.n < 8; i++ )
			g_demo.pitch[g_demo.n++] = (float)atof( CMD_ARGV( i ));
		g_demo.step = -1;
		return;
	}
	if( !strcmp( stage, "show" ))
	{
		CBaseEntity *e = Ent( atoi( CMD_ARGV( 2 )));
		if( e )
			ALERT( at_console, "TFPITCH idx=%d class=%s blend0=%d blend1=%d\n", e->entindex(), STRING( e->pev->classname ), e->pev->blending[0], e->pev->blending[1] );
		return;
	}
	if( !strcmp( stage, "set" ) || !strcmp( stage, "hold" ))
	{
		CBasePlayer *pl = PlayerAt( CMD_ARGV( 2 ));
		Slot *s = pl ? SlotFor( pl->entindex()) : nullptr;
		if( !s )
			return;
		s->index = pl->entindex();
		s->pitch = (float)atof( CMD_ARGV( 3 ));
		s->until = !strcmp( stage, "hold" ) ? 1.0e9f : gpGlobals->time + 3.0f;
		s->nextLog = gpGlobals->time + 0.3f;	// the pose follows one frame later
		if( !s->hasYaw )
			s->yaw = pl->pev->v_angle.y;
		return;
	}
	if( !strcmp( stage, "place" ))
	{
		CBasePlayer *pl = PlayerAt( CMD_ARGV( 2 )), *host = PlayerAt( CMD_ARGV( 3 ));
		Slot *s = pl ? SlotFor( pl->entindex()) : nullptr;
		if( !pl || !host || !s )
			return;
		const float dist = (float)atof( CMD_ARGV( 4 )), lateral = (float)atof( CMD_ARGV( 5 ));
		Vector fwd, right, up;
		UTIL_MakeVectorsPrivate( Vector( 0, host->pev->v_angle.y, 0 ), fwd, right, up );
		Vector spot = host->pev->origin + fwd * dist + right * lateral;
		TraceResult tr;
		UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 160 ), ignore_monsters, host->edict(), &tr );
		if( tr.flFraction < 1.0f )
			spot = tr.vecEndPos + Vector( 0, 0, 38 );
		UTIL_SetOrigin( pl, spot );
		pl->pev->velocity = g_vecZero;
		s->index = pl->entindex();
		s->pitch = 0.0f;
		s->until = 1.0e9f;
		s->hasYaw = true;
		s->yaw = host->pev->v_angle.y + 90.0f;	// the host looks along his yaw: this player's side faces him
		CTfBot *bot = tf_bot_manager::Find( s->index );
		if( bot )
			bot->SetPaused( true );
		return;
	}
	ALERT( at_console, "usage: tf_test_pitch set|hold <index> <pitch> | place <index> <host> <dist> [lateral] | show <index> | stop\n" );
}
}

// called every frame from StartFrame (after the bots ran their commands)
static void DemoFrame( void )
{
	if( !g_demo.on )
		return;
	CBaseEntity *h = Ent( g_demo.host ), *a = Ent( g_demo.a ), *b = Ent( g_demo.b );
	if( !h || !a || !b || !h->IsPlayer() || !a->IsPlayer() || !b->IsPlayer() || !a->IsAlive() || !b->IsAlive())
		return;
	if( g_demo.step < 0 )
	{
		if( g_demo.next == 0.0f )
			g_demo.next = gpGlobals->time + 5.0f;	// let the joiner finish spawning
		if( gpGlobals->time < g_demo.next )
			return;
		char cmd[96];
		snprintf( cmd, sizeof( cmd ), "tf_test_pitch place %d %d 120 -45\n", g_demo.a, g_demo.host );
		SERVER_COMMAND( cmd );
		snprintf( cmd, sizeof( cmd ), "tf_test_pitch place %d %d 120 45\n", g_demo.b, g_demo.host );
		SERVER_COMMAND( cmd );
		for( CBaseEntity *e : { a, b } )	// a rifle in hand shows where the gun points
		{
			CBasePlayer *pl = (CBasePlayer *)e;
			pl->GiveNamedItem( "weapon_ak47" );
			pl->SelectItem( "weapon_ak47" );
		}
		g_demo.step = 0;
		g_demo.next = gpGlobals->time + 1.0f;
		g_demo.shot = true;
		return;
	}
	if( gpGlobals->time < g_demo.next )
		return;
	if( !g_demo.shot )
	{
		SERVER_COMMAND( "screenshot\n" );
		g_demo.shot = true;
		g_demo.next = gpGlobals->time + 0.7f;
		g_demo.step++;
		return;
	}
	if( g_demo.step >= g_demo.n )
	{
		g_demo.on = false;
		return;
	}
	for( int idx : { g_demo.a, g_demo.b } )
		if( Slot *s = SlotFor( idx ))
		{
			s->index = idx;
			s->pitch = g_demo.pitch[g_demo.step];
			s->until = 1.0e9f;
			s->nextLog = gpGlobals->time + 0.3f;	// the pose follows one frame later
		}
	ALERT( at_console, "TFPITCH demo step=%d pitch=%.0f\n", g_demo.step, g_demo.pitch[g_demo.step] );
	g_demo.shot = false;
	g_demo.next = gpGlobals->time + 2.0f;
}

void TF_PlayerPitch_Frame( void )
{
	DemoFrame();
	for( Slot &s : g_slot )
	{
		if( !s.index )
			continue;
		CBaseEntity *e = Ent( s.index );
		if( !e || !e->IsPlayer() || gpGlobals->time > s.until )
		{
			s = Slot();
			continue;
		}
		CBasePlayer *pl = (CBasePlayer *)e;
		CTfBot *bot = tf_bot_manager::Find( s.index );
		if( bot )
		{
			bot->SetPaused( true );
			bot->SetView( s.yaw );
			bot->SetViewPitch( s.pitch );
		}
		else
		{
			pl->pev->v_angle = Vector( s.pitch, s.yaw, 0 );
			pl->pev->angles = pl->pev->v_angle;	// fixangle sends the angles to the client as its view
			pl->pev->fixangle = 1;
		}
		if( gpGlobals->time >= s.nextLog )
		{
			s.nextLog = gpGlobals->time + 0.5f;
			const int want = tf_player_anim::AimPitchBlend( s.pitch );
			const int got = pl->pev->blending[0];
			ALERT( at_console, "TFPITCH idx=%d view=%.1f blend0=%d want=%d %s\n", s.index, s.pitch, got, want, got == want ? "ok" : "FAIL" );
		}
	}
}

void TF_PlayerPitch_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_pitch", Cmd_TestPitch_f );
}
#endif // TF_DEV_TESTS
