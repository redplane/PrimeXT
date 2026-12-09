/*
tf_melee_test.cpp - tf_test_melee console command (Tactical Force P15as.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Server-side self-test of the knife and the melee base on the ACTIVE rules class, so the same stages run in
single-player (+map) and multiplayer (listen server, +maxplayers 4): give, carry, the slash (damage, reach, hull near-miss, wall, breakable, hold rhythm), the queued switch,
G, the death drop, the edge cases. Every stage prints one line: TFMELEETEST <single-player|multiplayer> <stage>: ok|FAIL <why>.
Usage: tf_test_melee <client#> <stage> [args]. Stages (run them from a cfg with waits between, the slash is real input):
  setup [gun|dev|devgun]       strip, give the knife (gun: and the AK-47; dev: the droppable dev melee weapon instead; devgun: the dev melee weapon and the AK-47), select the melee weapon
  target <npc|bot|breakable> <dist> [offset]   put a target in front of the eye, its near surface dist u away (offset u to the side), and face it; breakable = tf_crate_strong of tf_breaktest
  slash                        press attack for one command
  expect <miss|wall|flesh> <damage> [hull]   the last slash: its result, the damage it dealt (the target's health fell by that), hull 1 = the near-miss check made the hit
  hold <seconds>               hold attack; holdreport prints the slashes and the gaps (0.4 s after a hit, 0.35 s after a miss)
  switchstart / switchrequest / switchmid / switchreport   the queued switch: a slash, the gun requested during it, still in hand mid-slash, in hand after the animation
  drop                         G (DropPlayerItem) with the melee weapon in hand
  deathdrop                    kill the player: which boxes appear
  give                         give the knife twice (replaced, not stacked), then the dev melee weapon and the knife again
  edge <corpse|floor|air|ladder|water|duck|strip|kill>   the edge cases of the description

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
#include "nodes.h"
#include "player.h"
#include "gamerules.h"
#include "basemonster.h"
#include "tf_player_melee.h"
#include "npc/tf_npc_spawner.h"
#include "npc/npc_human.h"
#include "weapons/knife.h"
#include "weapons/tf_dev_melee.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_loadout.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

namespace
{
const char *Rules() { return g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player"; }

void Line( const char *stage, bool ok, const char *why )
{
	ALERT( at_console, "TFMELEETEST %s %s: %s %s\n", Rules(), stage, ok ? "ok  " : "FAIL", why );
}

CBasePlayer *ClientArg( int argIndex )
{
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( argIndex )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_test_melee: not a client: %s\n", CMD_ARGV( argIndex ));
		return nullptr;
	}
	return (CBasePlayer *)CBaseEntity::Instance( pent );
}

CBasePlayerWeapon *Carried( CBasePlayer *pl, const char *cls )
{
	for( int i = 0; i < MAX_ITEM_TYPES; i++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[i]; it; it = it->m_pNext )
			if( FClassnameIs( it->pev, cls ))
				return (CBasePlayerWeapon *)it->GetWeaponPtr();
	return nullptr;
}

bool ActiveIs( CBasePlayer *pl, const char *cls ) { return pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, cls ); }

int BoxCount()
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		n++;
	return n;
}

bool BoxHolds( const char *cls )
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
	{
		CWeaponBox *box = (CWeaponBox *)e;
		for( int i = 0; i < MAX_ITEM_TYPES; i++ )
			for( CBasePlayerItem *it = box->m_rgpPlayerItems[i]; it; it = it->m_pNext )
				if( FClassnameIs( it->pev, cls ))
					return true;
	}
	return false;
}

void RemoveBoxes()
{
	CBaseEntity *e = nullptr;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr )
		UTIL_Remove( e );
}

int MeleeItemsCarried( CBasePlayer *pl )
{
	int n = 0;
	for( int i = 0; i < MAX_ITEM_TYPES; i++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[i]; it; it = it->m_pNext )
			if( tf_melee::DefFor( it->iWeaponID()))
				n++;
	return n;
}

bool GiveCode( CBasePlayer *pl, const char *code )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	return e && pl->TF_GiveWeapon( *e );
}

EHANDLE g_target;				// the test target (an NPC, the other client, a breakable)
char g_targetKind[16] = "";
int g_holdStart = 0;				// RecordTotal() when the hold started
float g_switchStartTime = 0.0f;
int g_switchStartSlashes = 0;
float g_lastForceUntil = 0.0f;

void Press( CBasePlayer *pl, int mask, float seconds )
{
	pl->m_iTfDevForceButtons = mask;
	pl->m_flTfDevForceUntil = gpGlobals->time + seconds;
	g_lastForceUntil = pl->m_flTfDevForceUntil;
}

CBasePlayer *OtherClient( CBasePlayer *pl )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBaseEntity *e = UTIL_PlayerByIndex( i );
		if( e && e != pl && e->IsPlayer() && e->pev->flags & FL_CLIENT && e->IsAlive())
			return (CBasePlayer *)e;
	}
	return nullptr;
}

void StageSetup( CBasePlayer *pl, const char *arg )
{
	const bool dev = arg && ( !strcmp( arg, "dev" ) || !strcmp( arg, "devgun" ));
	const bool gun = arg && ( !strcmp( arg, "gun" ) || !strcmp( arg, "devgun" ));
	RemoveBoxes();
	pl->RemoveAllItems( FALSE );
	pl->pev->health = 100;
	pl->pev->armorvalue = 0;
	const char *melee = dev ? "dev-melee" : "knife";
	const char *cls = dev ? "weapon_devmelee" : "weapon_knife";
	bool ok = true;
	if( gun )
		ok = GiveCode( pl, "ak-47" ) && ok;
	ok = GiveCode( pl, melee ) && ok;
	pl->SelectItem( cls, tf_weapon_switch::How::Instant );
	const int id = dev ? WEAPON_TF_DEVMELEE : WEAPON_KNIFE;
	char why[200];
	sprintf_s( why, sizeof( why ), "carries %s=%d%s, melee items %d, hud slot %d (key %d), active %s", cls, pl->HasNamedPlayerItem( cls ) ? 1 : 0, gun ? " weapon_ak47=1" : "", MeleeItemsCarried( pl ),
		CBaseWeaponContext::ItemInfoArray[id].iSlot, CBaseWeaponContext::ItemInfoArray[id].iSlot + 1, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" );
	Line( "setup", ok && pl->HasNamedPlayerItem( cls ) && ( !gun || pl->HasNamedPlayerItem( "weapon_ak47" )) && MeleeItemsCarried( pl ) == 1 && CBaseWeaponContext::ItemInfoArray[id].iSlot == 2 && ActiveIs( pl, cls ), why );
}

void StageTarget( CBasePlayer *pl, const char *kind, float dist, float offset )
{
	if( g_target && g_target->pev && !strcmp( g_targetKind, "npc" ))
		UTIL_Remove( g_target );
	g_target = nullptr;
	strncpy( g_targetKind, kind, sizeof( g_targetKind ) - 1 );
	tf_player_melee::ResetRecords();

	float yaw = pl->pev->v_angle.y;
	if( !strcmp( kind, "npc" ) || !strcmp( kind, "bot" ))
	{
		// face a direction with room for the target (a wall stage may have left the player against a wall): the first of the current yaw, +90, +180, +270 with a clear line
		for( int k = 0; k < 4; k++ )
		{
			const float yawk = pl->pev->v_angle.y + 90.0f * k;
			UTIL_MakeVectors( Vector( 0, yawk, 0 ));
			TraceResult tr;
			UTIL_TraceLine( pl->EyePosition(), pl->EyePosition() + gpGlobals->v_forward * ( dist + 64.0f ), ignore_monsters, pl->edict(), &tr );
			if( tr.flFraction >= 1.0f )
			{
				yaw = yawk;
				break;
			}
		}
		pl->pev->v_angle.y = yaw;
	}
	UTIL_MakeVectors( Vector( 0, yaw, 0 ));
	const Vector fwd = gpGlobals->v_forward, right = gpGlobals->v_right;
	const Vector feet = Vector( pl->pev->origin.x, pl->pev->origin.y, pl->pev->absmin.z + 1.0f );
	char why[240];

	if( !strcmp( kind, "none" ))
	{
		Line( "target", true, "the previous target is removed (an NPC is gone at the next frame: wait before the next target)" );
	}
	else if( !strcmp( kind, "npc" ))
	{
		const Vector at = feet + fwd * ( dist + 16.0f ) + right * offset;
		CNpcHuman *npc = tf_npc_spawner::SpawnAt( "blackops", at, Vector( 0, yaw + 180.0f, 0 ), nullptr, -2, -1.0f, -1.0f, -2, 0 );
		if( !npc )
		{
			Line( "target", false, "the NPC was not spawned (tf_npc 0, or the model is missing)" );
			return;
		}
		UTIL_SetOrigin( npc, npc->GetAbsOrigin());
		g_target = npc;
		pl->pev->v_angle.x = 0.0f;	// level: the line passes the head, so a headshot multiplier would show
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		sprintf_s( why, sizeof( why ), "npc #%d at dist %.0f offset %.0f, health %.0f", ENTINDEX( npc->edict()), dist, offset, npc->pev->health );
		Line( "target", true, why );
	}
	else if( !strcmp( kind, "bot" ))
	{
		CBasePlayer *other = OtherClient( pl );
		if( !other )
		{
			Line( "target", false, "no other client (add a bot: tf_bot_add)" );
			return;
		}
		other->pev->health = 100;
		other->pev->armorvalue = 0;
		const Vector at = Vector( pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z ) + fwd * ( dist + 16.0f ) + right * offset;
		UTIL_SetOrigin( other, at );
		other->pev->velocity = g_vecZero;
		other->pev->angles = Vector( 0, yaw + 180.0f, 0 );
		other->pev->v_angle = other->pev->angles;
		other->pev->fixangle = 1;
		g_target = other;
		pl->pev->v_angle.x = 0.0f;
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		sprintf_s( why, sizeof( why ), "client #%d (%s) at dist %.0f offset %.0f, health %.0f", other->entindex(), STRING( other->pev->netname ), dist, offset, other->pev->health );
		Line( "target", true, why );
	}
	else if( !strcmp( kind, "breakable" ))
	{
		CBaseEntity *b = UTIL_FindEntityByTargetname( nullptr, "tf_crate_strong" );
		if( !b )
		{
			Line( "target", false, "no tf_crate_strong: run this stage on the map tf_breaktest" );
			return;
		}
		const Vector c = ( b->pev->absmin + b->pev->absmax ) * 0.5f;
		const Vector at( b->pev->absmax.x + dist + 16.0f, c.y + offset, b->pev->absmin.z + 37.0f );	// on the +x face, standing on the crate's floor
		UTIL_SetOrigin( pl, at );
		pl->pev->velocity = g_vecZero;
		const Vector eye = at + pl->pev->view_ofs;
		Vector ang = UTIL_VecToAngles( c - eye );
		ang.x = -ang.x;	// UTIL_VecToAngles returns the pitch with the opposite sign of the view angle
		pl->pev->v_angle = ang;
		pl->pev->angles = ang;
		pl->pev->fixangle = 1;
		g_target = b;
		sprintf_s( why, sizeof( why ), "breakable tf_crate_strong at dist %.0f, health %.0f", dist, b->pev->health );
		Line( "target", true, why );
	}
	else if( !strcmp( kind, "wall" ))
	{
		// the world: stand dist u from the nearest plain wall (a level line that ends on the world, not on a breakable or a door) in one of 8 directions, and face it
		const Vector from = pl->pev->origin;
		float bestLen = 1e9f, bestYaw = 0.0f;
		TraceResult best;
		bool found = false;
		for( int k = 0; k < 8; k++ )
		{
			const float yawk = k * 45.0f;
			UTIL_MakeVectors( Vector( 0, yawk, 0 ));
			TraceResult tr;
			UTIL_TraceLine( from, from + gpGlobals->v_forward * 600.0f, ignore_monsters, pl->edict(), &tr );
			if( tr.flFraction < 1.0f && tr.pHit == INDEXENT( 0 ) && tr.flFraction * 600.0f < bestLen && fabsf( tr.vecPlaneNormal.z ) < 0.1f )
			{
				bestLen = tr.flFraction * 600.0f;
				bestYaw = yawk;
				best = tr;
				found = true;
			}
		}
		if( !found )
		{
			Line( "target", false, "no plain wall within 600 u" );
			return;
		}
		UTIL_MakeVectors( Vector( 0, bestYaw, 0 ));
		const Vector at = best.vecEndPos - gpGlobals->v_forward * ( dist + 16.0f );
		UTIL_SetOrigin( pl, Vector( at.x, at.y, from.z ));
		pl->pev->velocity = g_vecZero;
		pl->pev->v_angle = Vector( 0, bestYaw, 0 );
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		sprintf_s( why, sizeof( why ), "the world %.0f u ahead (wall at %.0f %.0f, yaw %.0f)", dist, best.vecEndPos.x, best.vecEndPos.y, bestYaw );
		Line( "target", true, why );
	}
	else
		Line( "target", false, "usage: target <npc|bot|breakable|wall|none> <dist> [offset]" );
}

void StageExpect( const char *result, int damage, bool wantHull, bool checkHull )
{
	const int total = tf_player_melee::RecordTotal();
	const tf_player_melee::Record *r = tf_player_melee::RecordAt( total - 1 );
	char why[240];
	if( !r )
	{
		Line( "expect", false, "no slash was made" );
		return;
	}
	const bool resultOk = !strcmp( tf_melee::SlashResultName( r->result ), result );
	const bool dmgOk = r->dealt == damage && (int)( r->hpBefore - r->hpAfter + 0.5f ) == damage;
	const bool hullOk = !checkHull || r->hull == wantHull;
	sprintf_s( why, sizeof( why ), "slash #%d result=%s (want %s) damage=%d (want %d) hp %.0f->%.0f dist=%.1f hull=%d cycle=%.2f", total, tf_melee::SlashResultName( r->result ), result, r->dealt, damage, r->hpBefore, r->hpAfter, r->dist, r->hull ? 1 : 0, r->cycle );
	Line( "expect", resultOk && dmgOk && hullOk, why );
}

void StageHoldReport()
{
	const int total = tf_player_melee::RecordTotal();
	char why[400] = "";
	int n = 0;
	bool ok = true;
	double minGap = 99.0, maxGap = 0.0;
	char gaps[200] = "";
	for( int i = g_holdStart + 1; i < total; i++ )
	{
		const tf_player_melee::Record *a = tf_player_melee::RecordAt( i - 1 ), *b = tf_player_melee::RecordAt( i );
		if( !a || !b )
			continue;
		const double gap = b->time - a->time;
		if( gap < minGap ) minGap = gap;
		if( gap > maxGap ) maxGap = gap;
		// within two frames (the server frame is 1/60 s or longer) of the cycle the previous slash set
		ok = ok && gap >= a->cycle - 0.001 && gap <= a->cycle + 0.05;
		char one[24];
		sprintf_s( one, sizeof( one ), "%.3f/%.2f ", gap, a->cycle );
		if( strlen( gaps ) + strlen( one ) < sizeof( gaps ))
			strcat( gaps, one );
		n++;
	}
	sprintf_s( why, sizeof( why ), "%d slashes since the hold started, gaps/cycle: %s", total - g_holdStart, gaps );
	Line( "holdreport", ok && total - g_holdStart >= 2, why );
}

void StageSwitch( CBasePlayer *pl, const char *stage )
{
	char why[240];
	if( !strcmp( stage, "switchstart" ))
	{
		if( !Carried( pl, "weapon_ak47" ))
			GiveCode( pl, "ak-47" );
		pl->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
		tf_player_melee::ResetRecords();
		g_switchStartTime = gpGlobals->time;
		Press( pl, IN_ATTACK, 0.05f );
		Line( "switchstart", ActiveIs( pl, "weapon_knife" ), "the knife slashes (attack for one command)" );
		return;
	}
	CBasePlayerWeapon *kw = pl->m_pActiveItem ? (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr() : nullptr;
	CBaseWeaponContext *kc = kw ? kw->m_pWeaponContext.get() : nullptr;
	if( !strcmp( stage, "switchrequest" ))
	{
		pl->SelectItem( "weapon_ak47", tf_weapon_switch::How::Holster );	// the number key
		const bool queued = kc && kc->SwitchDeferred() && pl->m_pTfPendingItem && FClassnameIs( pl->m_pTfPendingItem->pev, "weapon_ak47" );
		g_switchStartSlashes = tf_player_melee::RecordTotal();
		Press( pl, IN_ATTACK, 3.0f );	// the attack stays held: a queued switch must start no new slash
		sprintf_s( why, sizeof( why ), "%.2f s into the slash: deferred=%d pending=%s busy=%.3f, attack held for 3 s", gpGlobals->time - g_switchStartTime, kc && kc->SwitchDeferred() ? 1 : 0,
			pl->m_pTfPendingItem ? STRING( pl->m_pTfPendingItem->pev->classname ) : "none", kc ? kc->BusyAnimLeft() : 0.0f );
		Line( "switchrequest", queued, why );
		return;
	}
	if( !strcmp( stage, "switchmid" ))
	{
		sprintf_s( why, sizeof( why ), "%.2f s into the slash: active=%s, deferred=%d, slashes since the request %d", gpGlobals->time - g_switchStartTime, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none",
			kc && kc->SwitchDeferred() ? 1 : 0, tf_player_melee::RecordTotal() - g_switchStartSlashes );
		Line( "switchmid", ActiveIs( pl, "weapon_knife" ) && tf_player_melee::RecordTotal() == g_switchStartSlashes, why );
		return;
	}
	if( !strcmp( stage, "switchreport" ))
	{
		sprintf_s( why, sizeof( why ), "%.2f s after the slash: active=%s, pending=%s, slashes since the request %d (held attack, none allowed)", gpGlobals->time - g_switchStartTime, pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "none",
			pl->m_pTfPendingItem ? "yes" : "none", tf_player_melee::RecordTotal() - g_switchStartSlashes );
		Line( "switchreport", ActiveIs( pl, "weapon_ak47" ) && !pl->m_pTfPendingItem && tf_player_melee::RecordTotal() == g_switchStartSlashes, why );
		return;
	}
}

void StageDrop( CBasePlayer *pl )
{
	const bool dev = ActiveIs( pl, "weapon_devmelee" );
	const char *cls = dev ? "weapon_devmelee" : "weapon_knife";
	const int boxesBefore = BoxCount();
	const bool gunBefore = Carried( pl, "weapon_ak47" ) != nullptr;
	pl->DropPlayerItem( nullptr );
	const int boxes = BoxCount() - boxesBefore;
	char why[240];
	if( dev )
	{
		sprintf_s( why, sizeof( why ), "G dropped the droppable melee weapon: new boxes %d, a box holds it %d, still carried %d, now holding %s", boxes, BoxHolds( cls ) ? 1 : 0, pl->HasNamedPlayerItem( cls ) ? 1 : 0,
			pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" );
		Line( "drop", boxes == 1 && BoxHolds( cls ) && !pl->HasNamedPlayerItem( cls ), why );
		return;
	}
	sprintf_s( why, sizeof( why ), "G with the knife in hand: new boxes %d, knife carried %d and in hand %d, gun carried %d (before %d)", boxes, pl->HasNamedPlayerItem( cls ) ? 1 : 0, ActiveIs( pl, cls ) ? 1 : 0,
		pl->HasNamedPlayerItem( "weapon_ak47" ) ? 1 : 0, gunBefore ? 1 : 0 );
	Line( "drop", boxes == 0 && !BoxHolds( cls ) && pl->HasNamedPlayerItem( cls ) && ActiveIs( pl, cls ) && pl->HasNamedPlayerItem( "weapon_ak47" ) == gunBefore, why );
}

bool g_deathDev = false, g_deathGun = false;

void StageDeathDrop( CBasePlayer *pl )
{
	g_deathDev = Carried( pl, "weapon_devmelee" ) != nullptr;
	g_deathGun = Carried( pl, "weapon_ak47" ) != nullptr;
	RemoveBoxes();
	pl->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 10000, DMG_GENERIC );	// the boxes appear a few frames later: run deathdropreport after a wait
	Line( "deathdrop", !pl->IsAlive(), "the player is killed carrying the melee weapon and the gun" );
}

void StageDeathDropReport()
{
	const bool dev = g_deathDev, gun = g_deathGun;
	const char *cls = dev ? "weapon_devmelee" : "weapon_knife";
	const bool mp = g_pGameRules->IsMultiplayer();
	const int boxes = BoxCount();
	const bool gunBox = BoxHolds( "weapon_ak47" ), meleeBox = BoxHolds( cls );
	char why[240];
	// multiplayer: the gun drops; the knife never; a droppable melee weapon drops too. Single-player: the dead player drops nothing (the stock rule, unchanged).
	const int wantBoxes = mp ? ( gun ? 1 : 0 ) + ( dev ? 1 : 0 ) : 0;
	const bool ok = boxes == wantBoxes && gunBox == ( mp && gun ) && meleeBox == ( mp && dev );
	sprintf_s( why, sizeof( why ), "died carrying %s%s: boxes %d (want %d), a box holds the gun %d, a box holds %s %d", cls, gun ? " + weapon_ak47" : "", boxes, wantBoxes, gunBox ? 1 : 0, cls, meleeBox ? 1 : 0 );
	Line( "deathdropreport", ok, why );
}

void StageGive( CBasePlayer *pl )
{
	RemoveBoxes();
	pl->RemoveAllItems( FALSE );
	GiveCode( pl, "knife" );
	CBasePlayerWeapon *first = Carried( pl, "weapon_knife" );
	GiveCode( pl, "knife" );
	char why[240];
	const int boxes = BoxCount();
	sprintf_s( why, sizeof( why ), "give knife twice: melee items %d, the second knife replaced the first (same object %d), boxes %d, hud slot %d", MeleeItemsCarried( pl ), Carried( pl, "weapon_knife" ) == first ? 1 : 0, boxes,
		CBaseWeaponContext::ItemInfoArray[WEAPON_KNIFE].iSlot + 1 );
	Line( "give", MeleeItemsCarried( pl ) == 1 && boxes == 0 && pl->HasNamedPlayerItem( "weapon_knife" ), why );
	GiveCode( pl, "dev-melee" );
	sprintf_s( why, sizeof( why ), "give dev-melee over the knife: melee items %d, knife carried %d (replaced, not thrown), boxes %d", MeleeItemsCarried( pl ), pl->HasNamedPlayerItem( "weapon_knife" ) ? 1 : 0, BoxCount() );
	Line( "give-dev", MeleeItemsCarried( pl ) == 1 && !pl->HasNamedPlayerItem( "weapon_knife" ) && pl->HasNamedPlayerItem( "weapon_devmelee" ) && BoxCount() == 0, why );
	GiveCode( pl, "knife" );
	sprintf_s( why, sizeof( why ), "give knife over the droppable dev melee: melee items %d, dev melee carried %d, a box holds it %d (a droppable weapon is thrown)", MeleeItemsCarried( pl ), pl->HasNamedPlayerItem( "weapon_devmelee" ) ? 1 : 0,
		BoxHolds( "weapon_devmelee" ) ? 1 : 0 );
	Line( "give-knife-back", MeleeItemsCarried( pl ) == 1 && pl->HasNamedPlayerItem( "weapon_knife" ) && !pl->HasNamedPlayerItem( "weapon_devmelee" ) && BoxHolds( "weapon_devmelee" ), why );
}

// direct swing helper: one slash through the real server code, the player's real state left alone except what the case sets
void DirectSlash( CBasePlayer *pl, const char *what, bool wantFlesh )
{
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	const float hp = g_target ? g_target->pev->health : 0.0f;
	const tf_melee::SlashResult r = tf_player_melee::Slash( pl, *d, "knife" );
	const float after = g_target ? g_target->pev->health : 0.0f;
	char why[200];
	sprintf_s( why, sizeof( why ), "%s: result=%s, target hp %.0f->%.0f", what, tf_melee::SlashResultName( r ), hp, after );
	Line( "edge", wantFlesh ? ( r == tf_melee::SlashResult::Flesh && hp - after == 35.0f ) : true, why );
}

void StageEdge( CBasePlayer *pl, const char *what )
{
	char why[240];
	if( !strcmp( what, "corpse" ) )
	{
		// a corpse takes nothing: kill the target NPC, then slash it again
		if( !g_target || !g_target->IsMonster())
		{
			Line( "edge", false, "corpse: target an npc first" );
			return;
		}
		g_target->TakeDamage( pl->pev, pl->pev, 10000, DMG_BULLET );
		const float hp = g_target->pev->health;
		const int before = tf_player_melee::RecordTotal();
		g_switchStartSlashes = before;
		Press( pl, IN_ATTACK, 0.05f );
		sprintf_s( why, sizeof( why ), "corpse: NPC killed (deadflag %d, health %.0f), slash it now (slashes before %d)", g_target->pev->deadflag, hp, before );
		Line( "edge", g_target->pev->deadflag != DEAD_NO, why );
	}
	else if( !strcmp( what, "floor" ) )
	{
		// a weapon lying on the floor in front of the player: no crash, no damage
		UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
		const Vector fwd = gpGlobals->v_forward;
		CBaseEntity *w = CBaseEntity::Create( (char *)"weapon_hkusp", pl->pev->origin + fwd * 40.0f - Vector( 0, 0, 30 ), g_vecZero, nullptr );
		const int before = tf_player_melee::RecordTotal();
		g_switchStartSlashes = before;
		Press( pl, IN_ATTACK, 0.05f );
		sprintf_s( why, sizeof( why ), "floor: a weapon_hkusp lies 40 u ahead (%s), slash it (slashes before %d)", w ? "created" : "NOT created", before );
		Line( "edge", w != nullptr, why );
	}
	else if( !strcmp( what, "air" ) || !strcmp( what, "ladder" ) || !strcmp( what, "water" ) || !strcmp( what, "duck" ) )
	{
		// the slash works as on the ground: the same hit, in the air, on a ladder (MOVETYPE_FLY), underwater (waterlevel 3) and crouched; the real code, called directly
		const int saveMove = pl->pev->movetype, saveWater = pl->pev->waterlevel, saveFlags = pl->pev->flags;
		if( !strcmp( what, "air" ) ) pl->pev->flags &= ~FL_ONGROUND;
		if( !strcmp( what, "ladder" ) ) pl->pev->movetype = MOVETYPE_FLY;
		if( !strcmp( what, "water" ) ) pl->pev->waterlevel = 3;
		if( !strcmp( what, "duck" ) ) pl->pev->flags |= FL_DUCKING;
		DirectSlash( pl, what, g_target != nullptr );
		pl->pev->movetype = saveMove;
		pl->pev->waterlevel = saveWater;
		pl->pev->flags = saveFlags;
	}
	else if( !strcmp( what, "slashreport" ) )
	{
		// after corpse / floor: a slash was made since g_switchStartSlashes and it dealt nothing (nothing that cannot take damage took any), nothing crashed
		const int total = tf_player_melee::RecordTotal();
		const tf_player_melee::Record *r = tf_player_melee::RecordAt( total - 1 );
		sprintf_s( why, sizeof( why ), "slashreport: %d slash(es) since the stage, last result=%s dealt=%d target=%d", total - g_switchStartSlashes, r ? tf_melee::SlashResultName( r->result ) : "-", r ? r->dealt : -1, r ? r->target : -1 );
		Line( "edge", r && total > g_switchStartSlashes && r->dealt == 0, why );
	}
	else if( !strcmp( what, "strip" ) )
	{
		// the knife is stripped in the middle of its slash: nothing hangs, no damage after it is gone
		const float hp = g_target ? g_target->pev->health : 0.0f;
		Press( pl, IN_ATTACK, 0.05f );
		g_switchStartSlashes = (int)hp;
		sprintf_s( why, sizeof( why ), "strip: slash pressed (target hp %.0f); the stage 'stripnow' removes the items a few frames later", hp );
		Line( "edge", true, why );
	}
	else if( !strcmp( what, "stripnow" ) )
	{
		pl->RemoveAllItems( FALSE );
		Press( pl, IN_ATTACK, 1.0f );	// the attack stays pressed with no weapon in hand
		Line( "edge", !pl->m_pActiveItem && !pl->HasNamedPlayerItem( "weapon_knife" ), "stripnow: items removed mid-slash, attack held with nothing in hand" );
	}
	else if( !strcmp( what, "stripreport" ) )
	{
		const float hp = g_target ? g_target->pev->health : 0.0f;
		sprintf_s( why, sizeof( why ), "stripreport: target hp %.0f (was %d before the strip), slashes %d, nothing in hand: %d", hp, g_switchStartSlashes, tf_player_melee::RecordTotal(), pl->m_pActiveItem ? 0 : 1 );
		Line( "edge", !pl->m_pActiveItem && tf_player_melee::RecordTotal() <= 1, why );
	}
	else if( !strcmp( what, "kill" ) )
	{
		// a target that dies from the hit: health 30 and a slash of 35
		if( !g_target )
		{
			Line( "edge", false, "kill: set a target first" );
			return;
		}
		g_target->pev->health = 30.0f;
		const int before = tf_player_melee::RecordTotal();
		Press( pl, IN_ATTACK, 0.05f );
		sprintf_s( why, sizeof( why ), "kill: target health set to 30, slash it (slashes before %d)", before );
		Line( "edge", true, why );
	}
	else if( !strcmp( what, "killreport" ) )
	{
		sprintf_s( why, sizeof( why ), "killreport: target health %.0f deadflag %d takedamage %d", g_target ? g_target->pev->health : -1.0f, g_target ? g_target->pev->deadflag : -1, g_target ? (int)g_target->pev->takedamage : -1 );
		Line( "edge", g_target && ( g_target->pev->deadflag != DEAD_NO || g_target->pev->health <= 0.0f ), why );
	}
	else
		Line( "edge", false, "usage: edge <corpse|floor|air|ladder|water|duck|strip|stripnow|stripreport|kill|killreport|slashreport>" );
}

void Cmd_TestMelee_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_melee <client#> <setup|target|slash|expect|hold|holdreport|switchstart|switchrequest|switchmid|switchreport|drop|deathdrop|deathdropreport|give|edge|place|look|move|stand|turn|select|equip|around|report> [args]\n" );
		return;
	}
	CBasePlayer *pl = ClientArg( 1 );
	if( !pl )
		return;
	const char *stage = CMD_ARGV( 2 );
	const char *a3 = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "";

	if( !strcmp( stage, "setup" ))
		StageSetup( pl, a3 );
	else if( !strcmp( stage, "target" ))
		StageTarget( pl, a3, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 40.0f, CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f );
	else if( !strcmp( stage, "slash" ))
	{
		Press( pl, IN_ATTACK, 0.05f );
		Line( "slash", true, "attack pressed for one command" );
	}
	else if( !strcmp( stage, "expect" ))
		StageExpect( a3, CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 0, CMD_ARGC() > 5 && atoi( CMD_ARGV( 5 )) != 0, CMD_ARGC() > 5 );
	else if( !strcmp( stage, "hold" ))
	{
		g_holdStart = tf_player_melee::RecordTotal();
		const float seconds = CMD_ARGC() > 3 ? (float)atof( a3 ) : 2.0f;
		Press( pl, IN_ATTACK, seconds );
		Line( "hold", true, "attack held" );
	}
	else if( !strcmp( stage, "holdreport" ))
		StageHoldReport();
	else if( !strncmp( stage, "switch", 6 ))
		StageSwitch( pl, stage );
	else if( !strcmp( stage, "drop" ))
		StageDrop( pl );
	else if( !strcmp( stage, "deathdrop" ))
		StageDeathDrop( pl );
	else if( !strcmp( stage, "deathdropreport" ))
		StageDeathDropReport();
	else if( !strcmp( stage, "give" ))
		StageGive( pl );
	else if( !strcmp( stage, "edge" ))
		StageEdge( pl, a3 );
	else if( !strcmp( stage, "look" ))
	{
		// look <pitch> <yaw>: the view angles (screenshots)
		float yaw = pl->pev->v_angle.y;
		if( CMD_ARGC() > 4 )
		{
			const char *y = CMD_ARGV( 4 );
			if( y[0] == '+' )
				yaw += (float)atof( y + 1 );			// +<delta>: relative to the current yaw, to the left
			else if( y[0] == '-' && y[1] == 'r' )
				yaw -= (float)atof( y + 2 );			// -r<delta>: relative, to the right
			else
				yaw = (float)atof( y );
		}
		pl->pev->v_angle = Vector( (float)atof( a3 ), yaw, 0.0f );
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		Line( "look", true, "view set" );
	}
	else if( !strcmp( stage, "around" ))
	{
		// around <client#> <angle> <dist>: put this client on a circle around the other client, dist u away, facing it. angle 0 = in front of the other client (in the direction it faces),
		// 90 = on its left, 180 = behind it, -90 = on its right (the third-person screenshots: a bot cannot be turned)
		CBasePlayer *other = ClientArg( 3 );
		if( !other )
			return;
		const float ang = (float)atof( CMD_ARGV( 4 )) + other->pev->v_angle.y;
		const float dist = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 100.0f;
		const float rad = ang * 3.14159265f / 180.0f;
		const Vector at = other->pev->origin + Vector( cosf( rad ) * dist, sinf( rad ) * dist, 0.0f );
		UTIL_SetOrigin( pl, at );
		pl->pev->velocity = g_vecZero;
		const Vector look = UTIL_VecToAngles( other->pev->origin - at );
		pl->pev->v_angle = Vector( 0, look.y, 0 );
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		Line( "around", true, "client placed around the other client" );
	}
	else if( !strcmp( stage, "equip" ))
	{
		// a map's game_player_equip with the weapon_knife key (the FGD "Give Knife [TF]"): the player (stripped) is given the knife through the map's own entity
		pl->RemoveAllItems( FALSE );
		CBaseEntity *eq = CreateEntityByName( "game_player_equip" );
		edict_t *ed = eq ? eq->edict() : nullptr;
		if( FNullEnt( ed ))
		{
			Line( "equip", false, "no game_player_equip entity" );
			return;
		}
		char cn[] = "game_player_equip", k1[] = "weapon_knife", one[] = "1";
		KeyValueData kv1 = { cn, k1, one, 0 };
		DispatchKeyValue( ed, &kv1 );
		DispatchSpawn( ed );
		eq->Use( pl, pl, USE_TOGGLE, 0.0f );
		UTIL_Remove( eq );
		pl->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
		char why[160];
		sprintf_s( why, sizeof( why ), "game_player_equip weapon_knife 1: carries the knife %d, melee items %d, active %s", pl->HasNamedPlayerItem( "weapon_knife" ) ? 1 : 0, MeleeItemsCarried( pl ), pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" );
		Line( "equip", pl->HasNamedPlayerItem( "weapon_knife" ) && MeleeItemsCarried( pl ) == 1, why );
	}
	else if( !strcmp( stage, "turn" ))
	{
		// turn <yaw delta>: rotate the client (a bot for the third-person screenshots)
		pl->pev->v_angle.y += (float)atof( a3 );
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		Line( "turn", true, "client turned" );
	}
	else if( !strcmp( stage, "select" ))
	{
		// select <classname>: a system selection (screenshots)
		pl->SelectItem( a3, tf_weapon_switch::How::Instant );
		Line( "select", pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, a3 ), a3 );
	}
	else if( !strcmp( stage, "stand" ))
	{
		// stand <forward>: put the player on the floor <forward> u ahead (the first floor below that point), level view (a clear floor for the screenshots)
		UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
		const float f = (float)atof( a3 );
		const Vector top = pl->pev->origin + gpGlobals->v_forward * f + Vector( 0, 0, 32 );
		TraceResult tr;
		UTIL_TraceLine( top, top - Vector( 0, 0, 1000 ), ignore_monsters, pl->edict(), &tr );
		char why[120];
		if( tr.flFraction >= 1.0f || tr.fStartSolid )
		{
			Line( "stand", false, "no floor below that point: the player stays where he is" );
			return;
		}
		UTIL_SetOrigin( pl, tr.vecEndPos + Vector( 0, 0, 37 ));
		pl->pev->velocity = g_vecZero;
		pl->pev->v_angle.x = 0.0f;
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		sprintf_s( why, sizeof( why ), "player stands on the floor at %.0f %.0f %.0f", tr.vecEndPos.x, tr.vecEndPos.y, tr.vecEndPos.z );
		Line( "stand", true, why );
	}
	else if( !strcmp( stage, "move" ))
	{
		// move <forward> <right> <up>: teleport the player relative to its yaw (screenshots)
		UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
		const Vector at = pl->pev->origin + gpGlobals->v_forward * (float)atof( a3 ) + gpGlobals->v_right * ( CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.0f ) + Vector( 0, 0, CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f );
		UTIL_SetOrigin( pl, at );
		pl->pev->velocity = g_vecZero;
		Line( "move", true, "player moved" );
	}
	else if( !strcmp( stage, "place" ))
	{
		// place <classname> [dist] [right]: a weapon lying on the floor in front of the player (the ground row screenshots)
		UTIL_MakeVectors( Vector( 0, pl->pev->v_angle.y, 0 ));
		const float d = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 60.0f;
		const float side = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f;
		CBaseEntity *w = CBaseEntity::Create( (char *)a3, pl->pev->origin + gpGlobals->v_forward * d + gpGlobals->v_right * side - Vector( 0, 0, 30 ), g_vecZero, nullptr );
		char why[160];
		sprintf_s( why, sizeof( why ), "%s %s on the floor %.0f u ahead", a3, w ? "placed" : "NOT placed", d );
		Line( "place", w != nullptr, why );
	}
	else if( !strcmp( stage, "report" ))
	{
		const int total = tf_player_melee::RecordTotal();
		const tf_player_melee::Record *r = tf_player_melee::RecordAt( total - 1 );
		char why[240];
		sprintf_s( why, sizeof( why ), "slashes %d, last: %s, target hp %.0f, boxes %d, active %s", total, r ? tf_melee::SlashResultName( r->result ) : "-", g_target ? g_target->pev->health : -1.0f, BoxCount(),
			pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing" );
		Line( "report", true, why );
	}
	else
		ALERT( at_console, "tf_test_melee: unknown stage %s\n", stage );
}
}

void TF_Melee_RegisterTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_melee", Cmd_TestMelee_f );
}

#endif // TF_DEV_TESTS
