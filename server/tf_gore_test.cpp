/*
tf_gore_test.cpp - tf_test_gore (Tactical Force P15bp.1)
Compiled only when TF_DEV_TESTS is defined. Usage: tf_test_gore            (needs a living player 1; works in single-player and multiplayer)
                                                   tf_test_gore check      (about 3 s after the first step: the NPC corpses lie on the floor)
Checks that no blood is drawn (every blood helper refuses, whatever the violence_* cvars), that gib-level damage kills a human NPC, a zombie and
(multiplayer) a bot normally (a corpse, no gib entity), that the direct gib spawns and a gibshooter make nothing, and that a gore model is
refused by CGib::Spawn. Prints TFGORETEST PASS|FAIL <what> and a summary line.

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
#include "weapons.h"
#include "player.h"
#include "gamerules.h"
#include "basemonster.h"
#include "npc/tf_npc_spawner.h"
#include "npc/npc_human.h"
#include "entities/gibshooter.h"
#include "entities/env_explosion.h"
#include "tf_gore.h"
#include <math.h>
#include <string.h>

extern void DecalGunshot( TraceResult *pTrace, int iBulletType, const vec3_t &origin, const vec3_t &vecEnd );

namespace
{
int g_passed, g_failed;
EHANDLE g_npc, g_zombie;

void Check( bool ok, const char *what )
{
	( ok ? g_passed : g_failed )++;
	ALERT( at_console, "TFGORETEST %s %s\n", ok ? "PASS" : "FAIL", what );
}

void Summary( void )
{
	ALERT( at_console, "TFGORETEST summary passed=%d failed=%d refused: sprite=%d stream=%d decal=%d studiodecal=%d body=%d gibdeath=%d gibspawn=%d gibshooter=%d\n", g_passed, g_failed,
		tf_gore::Refused( tf_gore::Kind::BloodSprite ), tf_gore::Refused( tf_gore::Kind::BloodStream ), tf_gore::Refused( tf_gore::Kind::BloodDecal ),
		tf_gore::Refused( tf_gore::Kind::BloodStudioDecal ), tf_gore::Refused( tf_gore::Kind::BodyDecal ), tf_gore::Refused( tf_gore::Kind::GibDeath ),
		tf_gore::Refused( tf_gore::Kind::GibSpawn ), tf_gore::Refused( tf_gore::Kind::GibShooter ));
}

int CountGibs( void )
{
	int n = 0;
	CBaseEntity *e = NULL;
	while(( e = UTIL_FindEntityByClassname( e, "gib" )) != NULL )
		if( !( e->pev->flags & FL_KILLME ))
			n++;
	return n;
}

// the floor under an entity's bottom
float FloorUnder( CBaseEntity *e )
{
	TraceResult tr;
	const Vector from( e->pev->origin.x, e->pev->origin.y, e->pev->absmin.z + 8.0f );
	UTIL_TraceLine( from, from - Vector( 0, 0, 300.0f ), ignore_monsters, e->edict(), &tr );
	return tr.vecEndPos.z;
}

bool CorpseOk( CBaseEntity *e, const char *name )
{
	char buf[160];
	if( !e )
	{
		Check( false, name );
		return false;
	}
	// right after the kill the NPC is still DEAD_NO (its death animation runs, DEAD_DEAD comes later): health <= 0 is the death
	CBaseMonster *mon = e->MyMonsterPointer();
	const bool dead = mon && ( mon->m_IdealMonsterState == MONSTERSTATE_DEAD || mon->pev->deadflag != DEAD_NO );
	const bool ok = dead && !( e->pev->flags & FL_KILLME ) && !( e->pev->effects & EF_NODRAW ) && e->pev->modelindex != 0;
	sprintf_s( buf, sizeof( buf ), "%s: dead (state %d, health %.0f), still there, visible, model set (effects 0x%x)", name, mon ? (int)mon->m_IdealMonsterState : -1, e->pev->health, e->pev->effects );
	Check( ok, buf );
	return ok;
}

CBasePlayer *FindBot( CBasePlayer *pl )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( !e || e == pl ) continue;
		ALERT( at_console, "TFGORETEST client %d: player=%d flags=0x%x alive=%d health=%.0f\n", i, e->IsPlayer() ? 1 : 0, e->pev->flags, e->IsAlive() ? 1 : 0, e->pev->health );
		if( e->IsPlayer() && e->IsAlive())
			return (CBasePlayer *)e;
	}
	return nullptr;
}

EHANDLE g_bot;
float g_stageYaw;

// stage: turn player 1 toward a wall 230-360 u away over level floor, so a shot NPC stands in front of a wall (the stock blood decals would hit it)
void Stage( CBasePlayer *pl )
{
	const Vector feet( pl->pev->origin.x, pl->pev->origin.y, pl->pev->absmin.z + 1.0f );
	for( int k = 0; k < 24; k++ )
	{
		const float yaw = pl->pev->v_angle.y + 15.0f * k;
		UTIL_MakeVectors( Vector( 0, yaw, 0 ));
		const Vector fwd = gpGlobals->v_forward;
		TraceResult tr;
		UTIL_TraceLine( pl->EyePosition(), pl->EyePosition() + fwd * 420.0f, ignore_monsters, pl->edict(), &tr );
		const float d = ( tr.vecEndPos - pl->EyePosition()).Length();
		if( tr.flFraction >= 1.0f || d < 230.0f || d > 360.0f || fabsf( tr.vecPlaneNormal.z ) > 0.2f ) continue;
		bool flat = true;
		for( int f = 1; f <= 4 && flat; f++ )
		{
			TraceResult ft;
			const Vector p = feet + fwd * ( 50.0f * f ) + Vector( 0, 0, 30.0f );
			UTIL_TraceLine( p, p - Vector( 0, 0, 60.0f ), ignore_monsters, pl->edict(), &ft );
			flat = ft.flFraction < 1.0f && fabsf( ft.vecEndPos.z - feet.z ) < 5.0f && ft.vecPlaneNormal.z > 0.95f;
		}
		if( !flat ) continue;
		g_stageYaw = yaw;
		pl->pev->v_angle = Vector( 0, yaw, 0 );
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		ALERT( at_console, "TFGORETEST stage yaw=%.0f wall=%.0f u\n", yaw, d );
		return;
	}
	ALERT( at_console, "TFGORETEST stage: no wall 230-360 u away over level floor near here\n" );
}

// spawn: an idle Black Ops NPC (and a zombie beside it) 130 u in front of player 1, facing him
void SpawnTargets( CBasePlayer *pl )
{
	UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
	const Vector fwd = gpGlobals->v_forward, right = gpGlobals->v_right;
	const Vector feet( pl->pev->origin.x, pl->pev->origin.y, pl->pev->absmin.z + 1.0f );
	CNpcHuman *npc = tf_npc_spawner::SpawnAt( "blackops", feet + fwd * 130.0f - right * 35.0f, Vector( 0, pl->pev->v_angle.y + 180.0f, 0 ), nullptr, -2, -1.0f, -1.0f, -2, 32 );
	if( npc ) UTIL_SetOrigin( npc, npc->GetAbsOrigin());
	g_npc = npc;
	ALERT( at_console, "TFGORETEST spawn npc=%d\n", npc ? ENTINDEX( npc->edict()) : 0 );
}

// bot: a living bot stands frozen 130 u in front of player 1, facing him
void PlaceBot( CBasePlayer *pl )
{
	CBasePlayer *bot = FindBot( pl );
	if( !bot )
	{
		ALERT( at_console, "TFGORETEST bot: no living other client\n" );
		return;
	}
	UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
	const Vector at = pl->pev->origin + gpGlobals->v_forward * 130.0f + gpGlobals->v_right * 35.0f;
	bot->pev->health = 100;
	bot->pev->armorvalue = 0;
	UTIL_SetOrigin( bot, at );
	bot->pev->velocity = g_vecZero;
	bot->pev->angles = bot->pev->v_angle = Vector( 0, pl->pev->v_angle.y + 180.0f, 0 );
	bot->pev->fixangle = 1;
	bot->pev->flags |= FL_FROZEN;
	g_bot = bot;
	ALERT( at_console, "TFGORETEST bot player=%d placed at %.0f %.0f %.0f\n", ENTINDEX( bot->edict()), at.x, at.y, at.z );
}

// cam <npc|zombie|bot> <yaw> <dist> [up]: player 1 (noclip) goes dist u behind the target along yaw, eye level with its origin (+ up), looking along yaw
void Cam( CBasePlayer *pl )
{
	if( CMD_ARGC() < 5 ) return;
	const char *w = CMD_ARGV( 2 );
	CBaseEntity *t = !strcmp( w, "npc" ) ? (CBaseEntity *)g_npc : !strcmp( w, "zombie" ) ? (CBaseEntity *)g_zombie : (CBaseEntity *)g_bot;
	if( !t )
	{
		ALERT( at_console, "TFGORETEST cam: no %s\n", w );
		return;
	}
	const char *ys = CMD_ARGV( 3 );
	const float yaw = ys[0] == 'L' ? g_stageYaw + 90.0f : ys[0] == 'R' ? g_stageYaw - 90.0f : ys[0] == 'F' ? g_stageYaw : (float)atof( ys );
	const float dist = (float)atof( CMD_ARGV( 4 )), up = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f;
	const float r = yaw * 3.14159265f / 180.0f;
	const Vector fwd( cosf( r ), sinf( r ), 0.0f );
	const Vector pos = t->pev->origin - fwd * dist + Vector( 0, 0, 10.0f - 28.0f + up );
	UTIL_SetOrigin( pl, pos );
	pl->pev->velocity = g_vecZero;
	pl->pev->angles = pl->pev->v_angle = Vector( 0.0f, yaw, 0.0f );
	pl->pev->fixangle = 1;
	ALERT( at_console, "TFGORETEST cam %s target=%.0f %.0f %.0f cam=%.0f %.0f %.0f\n", w, t->pev->origin.x, t->pev->origin.y, t->pev->origin.z, pos.x, pos.y, pos.z );
}

// aim <npc|zombie|bot>: player 1 looks at the target's chest
void Aim( CBasePlayer *pl )
{
	const char *w = CMD_ARGV( 2 );
	CBaseEntity *t = !strcmp( w, "npc" ) ? (CBaseEntity *)g_npc : !strcmp( w, "zombie" ) ? (CBaseEntity *)g_zombie : (CBaseEntity *)g_bot;
	if( !t ) return;
	const Vector d = ( t->Center() - pl->EyePosition());
	const Vector ang = UTIL_VecToAngles( d );
	pl->pev->v_angle = Vector( -ang.x, ang.y, 0 );
	pl->pev->angles = pl->pev->v_angle;
	pl->pev->fixangle = 1;
}

// blast <npc|zombie|bot>: an explosion (as an HE grenade makes: env_explosion with its radius damage) on the target
void Blast( CBasePlayer *pl )
{
	const char *w = CMD_ARGV( 2 );
	CBaseEntity *t = !strcmp( w, "npc" ) ? (CBaseEntity *)g_npc : !strcmp( w, "zombie" ) ? (CBaseEntity *)g_zombie : (CBaseEntity *)g_bot;
	if( !t ) return;
	ExplosionCreate( t->Center() + Vector( 0, 0, 8.0f ), Vector( 0, 0, 0 ), pl->edict(), 160, TRUE );
}

void Cmd_TestGore_f( void )
{
	if( CMD_ARGC() > 1 && ( !strcmp( CMD_ARGV( 1 ), "stage" ) || !strcmp( CMD_ARGV( 1 ), "spawn" ) || !strcmp( CMD_ARGV( 1 ), "bot" ) || !strcmp( CMD_ARGV( 1 ), "cam" ) || !strcmp( CMD_ARGV( 1 ), "aim" ) || !strcmp( CMD_ARGV( 1 ), "blast" ) || !strcmp( CMD_ARGV( 1 ), "gib" ) ))
	{
		CBaseEntity *pe = UTIL_PlayerByIndex( 1 );
		if( !pe || !pe->IsPlayer())
			return;
		CBasePlayer *p1 = (CBasePlayer *)pe;
		const char *a = CMD_ARGV( 1 );
		if( !strcmp( a, "stage" )) Stage( p1 );
		else if( !strcmp( a, "spawn" )) SpawnTargets( p1 );
		else if( !strcmp( a, "bot" )) PlaceBot( p1 );
		else if( !strcmp( a, "cam" )) Cam( p1 );
		else if( !strcmp( a, "aim" )) Aim( p1 );
		else if( !strcmp( a, "blast" )) Blast( p1 );
		else
		{
			// gib: gib-level damage on the staged targets (NPC and bot), the scene of the evidence run
			for( int k = 0; k < 2; k++ )
			{
				CBaseEntity *t = k ? (CBaseEntity *)g_bot : (CBaseEntity *)g_npc;
				if( t && t->pev->health > 0 )
					t->TakeDamage( p1->pev, p1->pev, 500.0f, DMG_BLAST | DMG_ALWAYSGIB );
			}
		}
		return;
	}
	if( CMD_ARGC() > 1 && !strcmp( CMD_ARGV( 1 ), "check" ))
	{
		g_passed = g_failed = 0;
		CBaseEntity *n = g_npc, *z = g_zombie;
		if( !n && !z )
		{
			ALERT( at_console, "tf_test_gore check: run tf_test_gore first\n" );
			return;
		}
		for( int k = 0; k < 2; k++ )
		{
			CBaseEntity *e = k ? z : n;
			const char *nm = k ? "zombie" : "human NPC";
			char buf[160];
			if( !CorpseOk( e, nm )) continue;
			const float gap = e->pev->absmin.z - FloorUnder( e );
			sprintf_s( buf, sizeof( buf ), "%s corpse bottom is on the floor (gap %.1f u)", nm, gap );
			Check( fabsf( gap ) <= 5.0f, buf );	// absmin is the engine's box (1 u larger than the hull) and the corpse box rests a little in the floor
		}
		Check( CountGibs() == 0, "no gib entity in the world after the deaths" );
		Summary();
		// the test's bodies are removed, so an evidence scene staged afterwards at the same spot starts clean
		if( n ) UTIL_Remove( n );
		if( z ) UTIL_Remove( z );
		g_npc = g_zombie = NULL;
		return;
	}
	g_passed = g_failed = 0;
	g_npc = g_zombie = NULL;
	CBaseEntity *plE = UTIL_PlayerByIndex( 1 );
	if( !plE || !plE->IsPlayer() || !plE->IsAlive())
	{
		ALERT( at_console, "tf_test_gore: needs a living player 1\n" );
		return;
	}
	CBasePlayer *pl = (CBasePlayer *)plE;
	const bool mp = g_pGameRules && g_pGameRules->IsMultiplayer();
	ALERT( at_console, "tf_test_gore: %s\n", mp ? "multiplayer" : "single-player" );
	tf_gore::ResetCounters();
	const int gibs0 = CountGibs();

	// ---- the rule, with every violence cvar forced on
	const float hb = CVAR_GET_FLOAT( "violence_hblood" ), ab = CVAR_GET_FLOAT( "violence_ablood" ), hg = CVAR_GET_FLOAT( "violence_hgibs" ), ag = CVAR_GET_FLOAT( "violence_agibs" );
	CVAR_SET_FLOAT( "violence_hblood", 1 ); CVAR_SET_FLOAT( "violence_ablood", 1 ); CVAR_SET_FLOAT( "violence_hgibs", 1 ); CVAR_SET_FLOAT( "violence_agibs", 1 );
	Check( !UTIL_ShouldShowBlood( BLOOD_COLOR_RED ) && !UTIL_ShouldShowBlood( BLOOD_COLOR_YELLOW ) && !UTIL_ShouldShowBlood( DONT_BLEED ), "UTIL_ShouldShowBlood is false for red, yellow and DONT_BLEED with every violence cvar at 1" );

	UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
	const Vector fwd = gpGlobals->v_forward, right = gpGlobals->v_right;
	const Vector feet( pl->pev->origin.x, pl->pev->origin.y, pl->pev->absmin.z + 1.0f );

	// ---- NPCs in front of the player (idle: they do not fight back)
	CNpcHuman *npc = tf_npc_spawner::SpawnAt( "blackops", feet + fwd * 120.0f + right * 40.0f, Vector( 0, pl->pev->v_angle.y + 180.0f, 0 ), nullptr, -2, -1.0f, -1.0f, -2, 32 );
	CNpcBase *zom = tf_npc_spawner::SpawnPlayerNpcAt( "zombie", feet + fwd * 120.0f - right * 40.0f + Vector( 0, 0, 0 ), Vector( 0, pl->pev->v_angle.y + 180.0f, 0 ), nullptr, -2, 32 );
	Check( npc != nullptr, "a Black Ops NPC was spawned" );
	Check( zom != nullptr, "a zombie NPC was spawned" );
	if( npc ) UTIL_SetOrigin( npc, npc->GetAbsOrigin());
	if( zom ) UTIL_SetOrigin( zom, zom->GetAbsOrigin());
	g_npc = npc;
	g_zombie = zom;
	Check( ( !npc || !( npc->pev->effects & EF_BRIGHTFIELD )) && ( !zom || !( zom->pev->effects & EF_BRIGHTFIELD )), "the NPCs are not stuck in a wall (no EF_BRIGHTFIELD)" );

	// ---- blood: a real bullet hit, a decal on the body, the helpers
	if( npc )
	{
		TraceResult tr;
		const Vector from = pl->EyePosition(), to = npc->Center();
		UTIL_TraceLine( from, to + ( to - from ) * 0.1f, dont_ignore_monsters, pl->edict(), &tr );
		Check( tr.pHit == npc->edict(), "the test shot line reaches the NPC" );
		if( tr.pHit == npc->edict())
		{
			ClearMultiDamage();
			npc->TraceAttack( pl->pev, 5.0f, ( to - from ).Normalize(), &tr, DMG_BULLET );
			ApplyMultiDamage( pl->pev, pl->pev );
			DecalGunshot( &tr, BULLET_PLAYER_9MM, from, to );
			npc->TraceBleed( 5.0f, ( to - from ).Normalize(), &tr, DMG_SLASH );
		}
		Check( tf_gore::Refused( tf_gore::Kind::BloodSprite ) > 0, "a bullet hit on an NPC asked for blood drips and none were sent" );
		Check( tf_gore::Refused( tf_gore::Kind::BodyDecal ) > 0, "a bullet decal on the NPC body was refused (no wound mark)" );
		npc->pev->health = npc->pev->max_health > 0 ? npc->pev->max_health : 100.0f;	// the test shot is not the kill
	}
	{
		TraceResult floorTr;
		UTIL_TraceLine( pl->pev->origin, pl->pev->origin - Vector( 0, 0, 64.0f ), ignore_monsters, pl->edict(), &floorTr );
		const int d0 = tf_gore::Refused( tf_gore::Kind::BloodDecal ), s0 = tf_gore::Refused( tf_gore::Kind::BloodStudioDecal );
		UTIL_BloodDecalTrace( &floorTr, BLOOD_COLOR_RED );
		UTIL_BloodStudioDecalTrace( &floorTr, BLOOD_COLOR_YELLOW );
		UTIL_BloodStream( pl->pev->origin, Vector( 0, 0, 1 ), BLOOD_COLOR_RED, 100 );
		UTIL_BloodDrips( pl->pev->origin, Vector( 0, 0, 1 ), BLOOD_COLOR_RED, 100 );
		Check( tf_gore::Refused( tf_gore::Kind::BloodDecal ) == d0 + 1 && tf_gore::Refused( tf_gore::Kind::BloodStudioDecal ) == s0 + 1, "the blood decal helpers refuse (world decal and body decal)" );
		Check( tf_gore::Refused( tf_gore::Kind::BloodStream ) > 0, "the blood stream helper refuses" );
	}

	// ---- gib deaths of NPCs
	for( int k = 0; k < 2; k++ )
	{
		CBaseMonster *m = k ? (CBaseMonster *)zom : (CBaseMonster *)npc;
		const char *nm = k ? "zombie" : "human NPC";
		if( !m ) continue;
		const int gd0 = tf_gore::Refused( tf_gore::Kind::GibDeath );
		m->TakeDamage( pl->pev, pl->pev, 500.0f, DMG_BULLET | DMG_ALWAYSGIB );
		char buf[160];
		sprintf_s( buf, sizeof( buf ), "%s: gib-level damage refused as a gib (Refused GibDeath %d -> %d)", nm, gd0, tf_gore::Refused( tf_gore::Kind::GibDeath ));
		Check( tf_gore::Refused( tf_gore::Kind::GibDeath ) > gd0, buf );
		CorpseOk( m, nm );
		m->TakeDamage( pl->pev, pl->pev, 500.0f, DMG_BLAST );	// a blast on the corpse
		sprintf_s( buf, sizeof( buf ), "%s: a blast on the corpse leaves a corpse", nm );
		Check( m->m_IdealMonsterState == MONSTERSTATE_DEAD && !( m->pev->flags & FL_KILLME ) && !( m->pev->effects & EF_NODRAW ), buf );
	}
	Check( CountGibs() == gibs0, "no gib entity after the NPC deaths" );

	// ---- a player death (a bot in multiplayer)
	if( mp )
	{
		CBasePlayer *bot = FindBot( pl );
		if( !bot )
			ALERT( at_console, "TFGORETEST SKIP no other client (add a bot: tf_bot_add)\n" );
		else
		{
			const int gd0 = tf_gore::Refused( tf_gore::Kind::GibDeath );
			bot->pev->health = 100;
			bot->pev->armorvalue = 0;
			bot->TakeDamage( pl->pev, pl->pev, 500.0f, DMG_BULLET | DMG_ALWAYSGIB );
			Check( bot->pev->deadflag != DEAD_NO, "the bot died" );
			Check( !( bot->pev->effects & EF_NODRAW ), "the bot's body is not hidden (no gib death)" );
			Check( tf_gore::Refused( tf_gore::Kind::GibDeath ) > gd0, "the bot's gib-level death was refused as a gib" );
		}
	}

	// ---- direct spawns and the shooter
	{
		const int gs0 = tf_gore::Refused( tf_gore::Kind::GibSpawn ), gsh0 = tf_gore::Refused( tf_gore::Kind::GibShooter );
		CGib::SpawnRandomGibs( pl->pev, 4, 1 );
		CGib::SpawnHeadGib( pl->pev );
		CGib::SpawnStickyGibs( pl->pev, pl->pev->origin, 2 );
		Check( CountGibs() == gibs0 && tf_gore::Refused( tf_gore::Kind::GibSpawn ) >= gs0 + 3, "SpawnRandomGibs, SpawnHeadGib and SpawnStickyGibs make nothing" );
		CGib *g = GetClassPtr( (CGib *)NULL );
		g->Spawn( "models/hgibs.mdl" );
		Check(( g->pev->flags & FL_KILLME ) != 0 && g->pev->modelindex == 0, "CGib::Spawn refuses a gore model (marked for removal, no model set)" );
		CBaseEntity *shooter = CBaseEntity::Create( "gibshooter", pl->pev->origin, Vector( 0, 0, 0 ), NULL );
		if( shooter )
		{
			Check( ((CGibShooter *)shooter)->CreateGib() == NULL && tf_gore::Refused( tf_gore::Kind::GibShooter ) > gsh0, "a gibshooter makes no gib" );
			UTIL_Remove( shooter );
		}
		else Check( false, "a gibshooter could be created" );
		Check( CountGibs() == gibs0, "no gib entity after the spawns" );
	}

	CVAR_SET_FLOAT( "violence_hblood", hb ); CVAR_SET_FLOAT( "violence_ablood", ab ); CVAR_SET_FLOAT( "violence_hgibs", hg ); CVAR_SET_FLOAT( "violence_agibs", ag );
	ALERT( at_console, "tf_test_gore: run 'tf_test_gore check' in 3 s\n" );
	Summary();
}
}

void TF_Gore_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_gore", Cmd_TestGore_f );
}

#else
void TF_Gore_RegisterTest( void ) {}
#endif
