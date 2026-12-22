/*
tf_player_pitch_test.cpp - Tactical Force P15cc.6: the live check of a player's aim pitch pose (test build only)
tf_test_pitch set <index> <pitch>   forces the view pitch of a player or a bot (degrees, positive = down) for 3 s and logs
                                    "TFPITCH idx=<i> view=<pitch> blend0=<value> want=<value> ok|FAIL" every 0.5 s (blend0 must be tf_player_anim::AimPitchBlend( pitch ))
tf_test_pitch hold <index> <pitch>  the same, until "stop" (up to 4 players at once; the same index again replaces its pitch)
tf_test_pitch place <index> <host> <dist> [lateral]   puts that player dist u in front of the host's view (lateral u to his right), turned to show his side, standing still
tf_test_pitch demo <host> <a> <b> <pitch>...   waits until players a and b exist, places them in front of the host (a on his left, b on his right), then for each pitch holds it,
                                    2 s later takes a screenshot (the host's) and goes on; ends with stop (the evidence screenshots)
tf_test_pitch ladder <index> <dx> <dy> <yaw>   puts that player inside the first func_ladder of the map (he climbs it: the ladder pose)
tf_test_pitch npcplace <npc> <host> <dist> [lateral]   puts an NPC dist u in front of the host's view, side-on, standing still (its yaw held)
tf_test_pitch npcset <npc> <pitch>  forces the NPC's aim pitch (tf_npc_force_pitch) and logs TFPITCH npc ... blend0 want ok|FAIL every 0.5 s (a zombie must give AimPitchBlend( pitch ))
tf_test_pitch killscene <host> <pitch>   the kill cam scene: an enemy bot (the killer) 300 u in front of the host facing him, another bot (the puppet) 150 u in front, 70 u to the right,
                                    side-on, held at <pitch>; the host takes no damage until killnow
tf_test_pitch killnow <host>        the killer of killscene kills the host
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
#include "monsters.h"
#include "player.h"
#include "weapons/tf_player_anim.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "tf_teams.h"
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

// an entity index, or a class name (the first entity of that class)
CBaseEntity *EntArg( const char *arg )
{
	if( arg[0] >= '0' && arg[0] <= '9' )
		return Ent( atoi( arg ));
	edict_t *e = FIND_ENTITY_BY_CLASSNAME( nullptr, arg );
	return FNullEnt( e ) ? nullptr : CBaseEntity::Instance( e );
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

struct NpcHold { int index; float pitch, yaw, nextLog; bool hasYaw; } g_npc;

int g_killer = 0, g_puppet = 0;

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
	if( !strcmp( stage, "killscene" ) || !strcmp( stage, "killnow" ))
	{
		CBasePlayer *host = PlayerAt( CMD_ARGV( 2 ));
		if( !host )
			return;
		if( !strcmp( stage, "killnow" ))
		{
			CBasePlayer *k = g_killer ? (CBasePlayer *)Ent( g_killer ) : nullptr;
			if( !k )
				return;
			host->pev->takedamage = DAMAGE_AIM;
			host->pev->flags &= ~FL_GODMODE;
			host->m_LastHitGroup = HITGROUP_CHEST;
			host->m_iTfDamageHitgroup = HITGROUP_CHEST;
			host->TakeDamage( k->pev, k->pev, 1000.0f, DMG_BULLET );
			ALERT( at_console, "TFPITCH killnow killer=%d\n", g_killer );
			return;
		}
		g_killer = g_puppet = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *b = (CBasePlayer *)Ent( i );
			if( !b || b == host || !b->IsPlayer() || !( b->pev->flags & FL_FAKECLIENT ) || !b->IsAlive())
				continue;
			if( !g_killer && !tf_teams::SameTeam( b->m_tfTeam, host->m_tfTeam ))
				g_killer = i;
			else if( !g_puppet )
				g_puppet = i;
		}
		if( !g_killer || !g_puppet )
		{
			ALERT( at_console, "tf_test_pitch killscene: needs an enemy bot and one more bot\n" );
			return;
		}
		const float pitch = (float)atof( CMD_ARGV( 3 ));
		Vector fwd, right, up;
		UTIL_MakeVectorsPrivate( Vector( 0, host->pev->v_angle.y, 0 ), fwd, right, up );
		const struct { int idx; float dist, lateral, yaw, pitch; } rows[2] = { { g_killer, 300.0f, 0.0f, host->pev->v_angle.y + 180.0f, 0.0f }, { g_puppet, 150.0f, 70.0f, host->pev->v_angle.y + 90.0f, pitch } };
		for( const auto &r : rows )
		{
			CBasePlayer *b = (CBasePlayer *)Ent( r.idx );
			Vector spot = host->pev->origin + fwd * r.dist + right * r.lateral;
			TraceResult tr;
			UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 160 ), ignore_monsters, host->edict(), &tr );
			if( tr.flFraction < 1.0f )
				spot = tr.vecEndPos + Vector( 0, 0, 38 );
			UTIL_SetOrigin( b, spot );
			b->pev->velocity = g_vecZero;
			b->RemoveAllItems( FALSE );	// a rifle in hand: a shield would hide the view of the replay
			b->GiveNamedItem( "weapon_ak47" );
			b->SelectItem( "weapon_ak47" );
			Slot *sl = SlotFor( r.idx );
			if( !sl )
				continue;
			sl->index = r.idx;
			sl->pitch = r.pitch;
			sl->until = 1.0e9f;
			sl->hasYaw = true;
			sl->yaw = r.yaw;
		}
		host->pev->takedamage = DAMAGE_NO;
		ALERT( at_console, "TFPITCH killscene killer=%d puppet=%d pitch=%.0f\n", g_killer, g_puppet, pitch );
		return;
	}
	if( !strcmp( stage, "ladder" ))
	{
		CBasePlayer *pl = PlayerAt( CMD_ARGV( 2 ));
		edict_t *lad = pl ? FIND_ENTITY_BY_CLASSNAME( nullptr, "func_ladder" ) : nullptr;
		if( !lad || FNullEnt( lad ))
		{
			ALERT( at_console, "tf_test_pitch: no player or no func_ladder\n" );
			return;
		}
		const Vector c = ( lad->v.absmin + lad->v.absmax ) * 0.5f;
		const float dx = (float)atof( CMD_ARGV( 3 )), dy = (float)atof( CMD_ARGV( 4 )), yaw = (float)atof( CMD_ARGV( 5 ));
		UTIL_SetOrigin( pl, Vector( c.x + dx, c.y + dy, lad->v.absmin.z + 40.0f ));
		if( Slot *sl = SlotFor( pl->entindex()))
		{
			sl->index = pl->entindex();
			sl->pitch = 0.0f;
			sl->until = 1.0e9f;
			sl->hasYaw = true;
			sl->yaw = yaw;
		}
		pl->pev->velocity = g_vecZero;
		ALERT( at_console, "TFPITCH ladder idx=%d at=(%.0f %.0f %.0f) size=(%.0f %.0f %.0f)\n", pl->entindex(), c.x, c.y, c.z, lad->v.size.x, lad->v.size.y, lad->v.size.z );
		return;
	}
	if( !strcmp( stage, "npcplace" ))
	{
		CBaseEntity *n = EntArg( CMD_ARGV( 2 ));
		CBasePlayer *host = PlayerAt( CMD_ARGV( 3 ));
		if( !n || !host )
			return;
		const float dist = (float)atof( CMD_ARGV( 4 )), lateral = (float)atof( CMD_ARGV( 5 ));
		Vector fwd, right, up;
		UTIL_MakeVectorsPrivate( Vector( 0, host->pev->v_angle.y, 0 ), fwd, right, up );
		Vector spot = host->pev->origin + fwd * dist + right * lateral;
		TraceResult tr;
		UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 160 ), ignore_monsters, host->edict(), &tr );
		if( tr.flFraction < 1.0f )
			spot = tr.vecEndPos + Vector( 0, 0, 38 );
		UTIL_SetOrigin( n, spot );
		n->pev->velocity = g_vecZero;
		g_npc.index = n->entindex();
		g_npc.yaw = host->pev->v_angle.y + 90.0f;
		g_npc.hasYaw = true;
		return;
	}
	if( !strcmp( stage, "npcset" ))
	{
		CBaseEntity *ne = EntArg( CMD_ARGV( 2 ));
		g_npc.index = ne ? ne->entindex() : 0;
		g_npc.pitch = (float)atof( CMD_ARGV( 3 ));
		g_npc.nextLog = gpGlobals->time + 0.4f;
		CVAR_SET_STRING( "tf_npc_force_pitch", CMD_ARGV( 3 ));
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
	if( g_npc.index )
	{
		CBaseEntity *n = Ent( g_npc.index );
		if( !n )
			g_npc.index = 0;
		else
		{
			if( g_npc.hasYaw )
			{
				n->pev->angles.y = g_npc.yaw;
				n->pev->ideal_yaw = g_npc.yaw;
				n->pev->velocity = g_vecZero;
			}
			if( g_npc.nextLog && gpGlobals->time >= g_npc.nextLog )
			{
				g_npc.nextLog = gpGlobals->time + 0.5f;
				const int want = tf_player_anim::AimPitchBlend( g_npc.pitch ), got = n->pev->blending[0];
				ALERT( at_console, "TFPITCH npc idx=%d class=%s view=%.1f blend0=%d want=%d %s\n", g_npc.index, STRING( n->pev->classname ), g_npc.pitch, got, want, strstr( STRING( n->pev->classname ), "zombie" ) ? ( got == want ? "ok" : "FAIL" ) : "info" );
			}
		}
	}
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
			ALERT( at_console, "TFPITCH idx=%d view=%.1f blend0=%d want=%d mt=%d %s\n", s.index, s.pitch, got, want, pl->pev->movetype, got == want ? "ok" : "FAIL" );
		}
	}
}

// the spectator test (tf_test_spectate pitch) holds the watched player at a pitch: a direct call (a SERVER_COMMAND would wait behind the evidence cfg's waits)
void TF_PlayerPitch_Hold( int index, float pitch )
{
	CBaseEntity *e = Ent( index );
	if( !e || !e->IsPlayer())
		return;
	Slot *s = SlotFor( index );
	if( !s )
		return;
	s->index = index;
	s->pitch = pitch;
	s->until = 1.0e9f;
	s->nextLog = gpGlobals->time + 0.3f;
	if( !s->hasYaw )
		s->yaw = e->pev->v_angle.y;
}

void TF_PlayerPitch_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_pitch", Cmd_TestPitch_f );
}
#endif // TF_DEV_TESTS
