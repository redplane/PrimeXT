/*
tf_bot_shield_test.cpp - Tactical Force P15ba.8: the live checks of the bot shield tactics (test build only)
tf_test_botshield <bot#> <stage> [args], every result a line "TFBOTSHIELDTEST stage=<s> ... ok|FAIL". <bot#> is the bot that acts (the attacker, or the VIP for advance); a player
argument is a slot number, "host" (slot 1), "vip" (the VIP of the round) or "foe" (the first living hostile bot).
  scan <holder> <dist> <mode> <frag|flash> [crouch] [node]   like setup, from every waypoint node in turn (the bot's spot): the first node where the grenade landing of that kind is valid
  setup <holder> <dist> <front|side|back> [crouch]   the holder (a bot: paused, 9999 health; or the host) goes dist u from the bot on a clear line with the shield in hand, facing the bot
                                                      (front), 90 degrees off (side) or away (back); the bot stands (sees, aims, fires, never walks)
  stand <0|1>                                        the bot walks again (0) / stands (1)
  kit <rifle|awp|frag|flash>                         the bot's weapons: the AK-47 (rifle), the AWP, or the rifle with one M61 / one flashbang and no other grenade
  view <holder>                                      the bot's open parts of the holder, and the control with the boxes ignored
  tactic <name>                                      the bot's tactic against the holder is this now
  shoot / shootcheck <holder>                        the bot fires at the holder for a while: it fired and the holder lost health
  frag / fragcheck <holder>                          the M61 was thrown behind him: full damage from the blast, the shield did not stop it, the thrower is unhurt
  flash / flashcheck <holder>                        the flashbang was thrown: the holder is flashed (a bot) or the thrower is clean, then the bot flanks
  awp / awpcheck <holder>                            the AWP shot hurt the holder through the shield
  retreat / retreatcheck                             the fallback started with the view on the holder (never more than 90 degrees off him)
  reengage / reengagecheck <holder>                  the holder turns away: the fallback ends and the bot fires
  closein / closecheck <holder>                      a grenade out of reach and his shield in hand: the bot walks to him facing him (or throws once in reach)
  press / presscheck <holder>                        against the VIP: press, never a retreat, the bot fires and works round to his side or back
  advance <threat#> / advcheck                       the VIP bot walks with the shield up and the view on the threat
  reset                                              every bot a normal target again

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
#include "weapons.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_shield_server.h"
#include "tf_vip_server.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include "bot/tf_bot_perception.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;

int g_holderIdx = 0;

struct Watch
{
	float holderHealth = 0.0f, botHealth = 0.0f, since = 0.0f, offStart = 0.0f;
	int clip = 0, thrown = 0, hitCount = 0, rounds = 0, blastHits = 0;
	bool crouch = false;
	char mode[8] = "front";
	int retreatStarts = 0;
	float setupAt = 0.0f;
	bool reengaged = false;
	char lastEnd[8] = "";
} g;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[320];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTSHIELDTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

CBasePlayer *Resolve( CBasePlayer *bot, const char *spec )
{
	if( !strcmp( spec, "host" ))
		return (CBasePlayer *)UTIL_PlayerByIndex( 1 );
	if( !strcmp( spec, "vip" ))
		return ( g_pGameRules && g_pGameRules->Mode()) ? (CBasePlayer *)UTIL_PlayerByIndex( g_pGameRules->Mode()->VipIndex()) : nullptr;
	if( !strcmp( spec, "foe" ) || !strcmp( spec, "foe2" ))
	{
		int skip = !strcmp( spec, "foe2" ) ? 1 : 0;		// P15bb.1: foe2 = the second living hostile bot
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( o && o != bot && o->IsPlayer() && o->IsAlive() && ( o->pev->flags & FL_FAKECLIENT ) && tf_bot_perception::IsHostile( bot, o ))
			{
				if( skip-- > 0 )
					continue;
				return o;
			}
		}
		return nullptr;
	}
	if( !strcmp( spec, "friend" ))		// P15bb.1: the first living bot of the bot's own team
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( o && o != bot && o->IsPlayer() && o->IsAlive() && ( o->pev->flags & FL_FAKECLIENT ) && !tf_bot_perception::IsHostile( bot, o ))
				return o;
		}
		return nullptr;
	}
	return (CBasePlayer *)UTIL_PlayerByIndex( atoi( spec ));
}

bool FloorSpot( const Vector &spot, CBasePlayer *who, Vector &org )
{
	( void )who;
	TraceResult tr;
	UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction >= 1.0f || tr.fStartSolid )
		return false;
	org = Vector( spot.x, spot.y, tr.vecEndPos.z + 36.0f + 1.0f );		// the standing hull (a crouching holder has shorter mins)
	UTIL_TraceHull( org, org, ignore_monsters, human_hull, who->edict(), &tr );
	return !( tr.fStartSolid || tr.fAllSolid );
}

float HolderYaw( const Vector &holderToBot, const char *mode )
{
	const float toBot = atan2f( holderToBot.y, holderToBot.x ) * kRad2Deg;
	if( !strcmp( mode, "side" ))
		return toBot + 90.0f;
	if( !strcmp( mode, "back" ))
		return toBot + 180.0f;
	return toBot;
}

Vector FloorUnder( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 24 ), p - Vector( 0, 0, 160 ), ignore_monsters, nullptr, &tr );
	return tr.flFraction < 1.0f ? tr.vecEndPos + Vector( 0, 0, 2 ) : p;
}

// a spot for the holder dist u (and nearer, in steps of 30) from the bot: a floor, room for the hull, a clear line from the bot's eye to his chest and, when `need` is frag / flash, the
// grenade landing the tactic would use is valid from the bot's place (the P15ba.10 rules: FragLandingAt for the D7 landing behind him, FlashLandingFor)
bool FindHolderSpot( CTfBot *b, CBasePlayer *bot, CBasePlayer *holder, float dist, const char *mode, const char *need, Vector &spot )
{
	for( int di = 0; di < ( need[0] ? 6 : 12 ); di++ )		// a grenade test keeps the holder 250 u or more away (nearer, a leg shows below the box and rule 1 wins)
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			const Vector want = bot->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * ( dist - 30.0f * di );
			Vector org;
			if( !FloorSpot( want, holder, org ))
				continue;
			TraceResult tr;
			UTIL_TraceLine( bot->pev->origin + bot->pev->view_ofs, org + Vector( 0, 0, 24 ), ignore_monsters, bot->edict(), &tr );
			if( tr.flFraction < 1.0f )
				continue;
			if( need[0] )
			{
				bool ok = false;
				if( !strcmp( need, "frag" ))
				{
					const float yr = HolderYaw( bot->pev->origin - org, mode ) / kRad2Deg;
					const Vector boxC = org + Vector( cosf( yr ), sinf( yr ), 0 ) * 20.0f;		// the shield box 20 u in front of him
					const Vec3 l3 = GrenadeLandingPoint( Vec3{ org.x, org.y, org.z - 36.0f }, Vec3{ org.x, org.y, org.z }, Vec3{ boxC.x, boxC.y, boxC.z } );
					const Vector landing = FloorUnder( Vector( l3.x, l3.y, l3.z + 8.0f ));
					const char *why = "";
					ok = b->FragLandingAt( bot, org, landing, why );
				}
				else
				{
					Vector land;
					int nc = 0;
					ok = b->FlashLandingFor( bot, org, land, nc );
				}
				if( !ok )
					continue;
			}
			spot = org;
			return true;
		}
	return false;
}

void FaceTo( CBasePlayer *pl, float yaw )
{
	CTfBot *tb = tf_bot_manager::Find( pl->entindex());
	if( tb )
		tb->SetView( yaw );
	pl->pev->angles = Vector( 0, yaw, 0 );
	pl->pev->v_angle = pl->pev->angles;
	pl->pev->fixangle = 1;
}

void RemoveClass( CBasePlayer *bot, const char *cls )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = bot->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( !strcmp( STRING( it->pev->classname ), cls ))
			{
				const int ai = it->PrimaryAmmoIndex();
				bot->RemoveWeapon( it->iWeaponID());
				bot->RemovePlayerItem( it );
				it->Kill();
				if( ai >= 0 )
					bot->m_rgAmmo[ai] = 0;
				return;
			}
}

bool GiveSelect( CBasePlayer *pl, const char *code )
{
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( code );
	if( !we )
		return false;
	pl->TF_GiveWeapon( *we );
	pl->SelectItem( we->classname, tf_weapon_switch::How::Instant );
	return true;
}

int Clip( CBasePlayer *pl )
{
	CBasePlayerWeapon *w = pl->m_pActiveItem ? (CBasePlayerWeapon *)pl->m_pActiveItem->GetWeaponPtr() : nullptr;
	return ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->m_iClip : -1;
}

float OffFacing( CBasePlayer *bot, CBasePlayer *holder )
{
	Vector d = bot->pev->origin - holder->pev->origin;
	const float toBot = atan2f( d.y, d.x ) * kRad2Deg;
	return fabsf( NormalizeAngle( toBot - holder->pev->angles.y ));
}

const char *PartsOf( unsigned mask, char *buf, int size )
{
	buf[0] = 0;
	for( int p = 0; p < (int)BodyPart::Count; p++ )
		if( mask & ( 1u << p ))
		{
			if( buf[0] )
				strncat( buf, ",", size - strlen( buf ) - 1 );
			strncat( buf, PartName( (BodyPart)p ), size - strlen( buf ) - 1 );
		}
	return buf[0] ? buf : "none";
}

void Cmd_TestBotShield_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_botshield <bot#> setup <holder> <dist> <front|side|back> [crouch] | stand <0|1> | kit <rifle|awp|frag|flash> | view <holder> | tactic <name> | shoot / shootcheck <holder> | frag / fragcheck <holder> | flash / flashcheck <holder> | awp / awpcheck <holder> | retreat / retreatcheck | reengage / reengagecheck <holder> | press / presscheck <holder> | advance <threat#> / advcheck | reset\n" );
		return;
	}
	// the bot: a slot number, or "foe" = the first living bot hostile to the holder of the last setup (the VIP of a VIP round before any setup): the teams of the bots differ from run to run
	int idx = atoi( CMD_ARGV( 1 ));
	if( !strcmp( CMD_ARGV( 1 ), "foe" ))
	{
		CBasePlayer *h = g_holderIdx > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_holderIdx ) : ( g_pGameRules && g_pGameRules->Mode() ? (CBasePlayer *)UTIL_PlayerByIndex( g_pGameRules->Mode()->VipIndex()) : nullptr );
		idx = 0;
		for( int i = 1; i <= gpGlobals->maxClients && h; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( o && o != h && o->IsPlayer() && o->IsAlive() && ( o->pev->flags & FL_FAKECLIENT ) && tf_bot_perception::IsHostile( o, h ))
			{
				idx = i;
				break;
			}
		}
	}
	CTfBot *b = tf_bot_manager::Find( idx );
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( idx );
	if( !b || !bot )
	{
		ALERT( at_console, "tf_test_botshield: no bot %d\n", idx );
		return;
	}
	const char *stage = CMD_ARGV( 2 );
	const float now = gpGlobals->time;
	CBasePlayer *holder = CMD_ARGC() > 3 ? Resolve( bot, CMD_ARGV( 3 )) : nullptr;
	CTfBot *hb = holder ? tf_bot_manager::Find( holder->entindex()) : nullptr;

	if( !strcmp( stage, "setup" ) || !strcmp( stage, "scan" ))
	{
		// setup <holder> <dist> <mode> [crouch|frag|flash]; scan <holder> <dist> <mode> <frag|flash> [first node]: setup from every waypoint node in turn as the bot's own spot (the first node with a spot wins)
		const bool scan = !strcmp( stage, "scan" );
		const float dist = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 500.0f;
		const char *mode = CMD_ARGC() > 5 ? CMD_ARGV( 5 ) : "front";
		const char *opt = CMD_ARGC() > 6 ? CMD_ARGV( 6 ) : "";
		const bool crouch = CMD_ARGC() > 7 ? !strcmp( CMD_ARGV( 7 ), "crouch" ) : !strcmp( opt, "crouch" );		// setup <h> <d> <mode> crouch | scan <h> <d> <mode> <frag|flash> [crouch] [node]
		const char *need = ( !strcmp( opt, "frag" ) || !strcmp( opt, "flash" )) ? opt : "";
		if( !holder || holder == bot )
		{
			Line( stage, false, "no holder" );
			return;
		}
		// a clean start: nothing of an earlier stage runs on; the host is no target (god, notarget) unless he is the holder (then only no target: his health is the evidence)
		if( b->Retreating())
			b->EndRetreat( "test" );
		if( b->Throwing())
			b->AbortThrow( "test" );
		if( INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )))
		{
			if( holder->entindex() == 1 )
				INDEXENT( 1 )->v.flags &= ~FL_NOTARGET;		// the host is the holder: the bot must see him
			else
				INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;
		}
		Vector spot;
		bool placed = false;
		int node = -1;
		if( scan && tf_bot_nav::Available())
		{
			const int first = CMD_ARGC() > 8 ? atoi( CMD_ARGV( 8 )) : 0;
			for( int n = first; n < tf_nav_world::Graph().Count() && !placed; n++ )
			{
				Vector org;
				if( !FloorSpot( tf_nav_world::ToVector( tf_nav_world::Graph().At( n ).floor ), bot, org ))
					continue;
				UTIL_SetOrigin( bot, org );
				bot->pev->velocity = g_vecZero;
				if( FindHolderSpot( b, bot, holder, dist, mode, need, spot ))
				{
					placed = true;
					node = n;
				}
			}
		}
		else
			placed = FindHolderSpot( b, bot, holder, dist, mode, need, spot );
		if( placed )
		{
			UTIL_SetOrigin( holder, spot );
			holder->pev->velocity = g_vecZero;
		}
		const Vector d = bot->pev->origin - holder->pev->origin;
		const float yaw = HolderYaw( d, mode );
		strncpy( g.mode, mode, sizeof( g.mode ) - 1 );
		g.crouch = crouch;
		if( hb )
		{
			hb->SetPaused( true );
			hb->SetDuck( crouch );
		}
		holder->pev->health = holder->pev->max_health = 9999.0f;		// the target of the shots stays alive (the host too: no god, the damage is the evidence)
		FaceTo( holder, yaw );
		// the shield takes the Primary slot: a rolled primary goes first
		for( CBasePlayerItem *it = holder->m_rgpPlayerItems[0]; it; )
		{
			CBasePlayerItem *next = it->m_pNext;
			if( strcmp( STRING( it->pev->classname ), "weapon_ballisticshield" ))
				RemoveClass( holder, STRING( it->pev->classname ));
			it = next;
		}
		tf_vip_server::GrantScope grant;		// the test hands a bot the shield the way the VIP kit does (a bot never gets one otherwise, D12)
		const bool gaveShield = GiveSelect( holder, "ballistic-shield" ) && holder->m_pActiveItem && !strcmp( STRING( holder->m_pActiveItem->pev->classname ), "weapon_ballisticshield" );
		b->SetPaused( false );
		b->SetStand( true );
		FaceTo( bot, atan2f( -d.y, -d.x ) * kRad2Deg );
		bot->pev->flags |= FL_GODMODE;
		g.holderHealth = holder->pev->health;
		g.setupAt = now;
		g.reengaged = false;
		g_holderIdx = holder->entindex();
		Line( stage, placed && gaveShield, "holder=%d dist=%.0f mode=%s crouch=%d need=%s node=%d yaw=%.0f shield-in-hand=%d", holder->entindex(), d.Length(), mode, crouch ? 1 : 0, need[0] ? need : "-", node, yaw, gaveShield ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "cam" ))
	{
		// the host (noclip) beside the pair, looking at their middle: the first spot (nearest to the line's perpendicular, then nearer) with a clear line to both chests
		edict_t *host = INDEXENT( 1 );
		if( !holder || FNullEnt( host ))
		{
			Line( "cam", false, "no holder or host" );
			return;
		}
		host->v.flags |= FL_NOTARGET | FL_GODMODE;		// a dead and respawned host is a target again: no
		const Vector mid = ( bot->pev->origin + holder->pev->origin ) * 0.5f + Vector( 0, 0, 20 );
		const Vector along = ( holder->pev->origin - bot->pev->origin ).Normalize();
		const float base = atan2f( along.y, along.x ) * kRad2Deg + 90.0f;
		const float radii[5] = { 200.0f, 150.0f, 110.0f, 80.0f, 55.0f };
		const float offs[12] = { 0, 180, 30, -30, 150, -150, 60, -60, 120, -120, 90, -90 };
		bool placed = false;
		Vector pos;
		for( int ri = 0; ri < 5 && !placed; ri++ )
			for( int oi = 0; oi < 12 && !placed; oi++ )
			{
				const float a = ( base + offs[oi] ) / kRad2Deg;
				pos = mid + Vector( cosf( a ), sinf( a ), 0 ) * radii[ri] + Vector( 0, 0, 25 );
				if( POINT_CONTENTS( pos ) == CONTENTS_SOLID )
					continue;
				TraceResult t1, t2, t3;
				UTIL_TraceLine( pos, bot->pev->origin + Vector( 0, 0, 20 ), ignore_monsters, host, &t1 );
				UTIL_TraceLine( pos, holder->pev->origin + Vector( 0, 0, 20 ), ignore_monsters, host, &t2 );
				UTIL_TraceLine( mid, pos, ignore_monsters, host, &t3 );
				placed = t1.flFraction >= 1.0f && t2.flFraction >= 1.0f && t3.flFraction >= 1.0f;
			}
		if( placed )
		{
			UTIL_SetOrigin( CBaseEntity::Instance( host ), pos );
			host->v.velocity = g_vecZero;
			const Vector d = mid - pos;
			const float cy = atan2f( d.y, d.x ) * kRad2Deg, cp = -atan2f( d.z, sqrtf( d.x * d.x + d.y * d.y )) * kRad2Deg;
			host->v.v_angle = Vector( cp, cy, 0.0f );
			host->v.angles = Vector( -cp / 3.0f, cy, 0.0f );
			host->v.punchangle = g_vecZero;
			host->v.fixangle = 1;
		}
		Line( "cam", placed, "pos=(%.0f %.0f %.0f)", pos.x, pos.y, pos.z );
		return;
	}
	if( !strcmp( stage, "stand" ))
	{
		b->SetStand( CMD_ARGC() > 3 && atoi( CMD_ARGV( 3 )) != 0 );
		Line( "stand", true, "stand=%d", ( CMD_ARGC() > 3 && atoi( CMD_ARGV( 3 )) != 0 ) ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "kit" ))
	{
		const char *what = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "rifle";
		RemoveClass( bot, "weapon_m61" );
		RemoveClass( bot, "weapon_flashbang" );
		bool ok = GiveSelect( bot, !strcmp( what, "awp" ) ? "awp" : "ak-47" );
		if( !strcmp( what, "frag" ) || !strcmp( what, "flash" ))
		{
			const bool frag = !strcmp( what, "frag" );
			const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( frag ? "m-61" : "flashbang" );
			ok = we && bot->TF_GiveWeapon( *we );
			if( ok )
				bot->SelectItem( "weapon_ak47", tf_weapon_switch::How::Instant );
		}
		Line( "kit", ok, "kit=%s m61=%d flashbang=%d active=%s", what, b->GrenadeCount( bot, GrenadeKind::Frag ), b->GrenadeCount( bot, GrenadeKind::Flash ), bot->m_pActiveItem ? STRING( bot->m_pActiveItem->pev->classname ) : "none" );
		return;
	}
	if( !strcmp( stage, "rifle" ))		// P15bb.1: the AK-47 in hand, the grenades kept (the scene must leave the bot the grenade choice)
	{
		const bool ok = GiveSelect( bot, "ak-47" );
		Line( "rifle", ok, "m61=%d flashbang=%d active=%s", b->GrenadeCount( bot, GrenadeKind::Frag ), b->GrenadeCount( bot, GrenadeKind::Flash ), bot->m_pActiveItem ? STRING( bot->m_pActiveItem->pev->classname ) : "none" );
		return;
	}
	if( !strcmp( stage, "view" ))
	{
		if( !holder )
		{
			Line( "view", false, "no holder" );
			return;
		}
		CTfBot::ShieldView v, control;
		const bool has = tf_bot_perception::ComputeShieldView( bot, holder, v, now, false, false );
		tf_bot_perception::ComputeShieldView( bot, holder, control, now, true, false );
		char a[96], c[96];
		const bool subset = ( v.exposedMask & ~control.exposedMask ) == 0;
		const unsigned chest = 1u << (int)BodyPart::Chest;
		bool ok = has && subset;
		if( !strcmp( g.mode, "front" ) && v.carry == ShieldCarry::InHand )
			ok = ok && !( v.exposedMask & chest );		// the chest is covered from the front
		else if( v.carry == ShieldCarry::InHand )
		{
			unsigned hidden = control.exposedMask & ~v.exposedMask;
			int n = 0;
			for( ; hidden; hidden &= hidden - 1 )
				n++;
			ok = ok && n <= 1;		// from the side and from behind the shield covers at most the arm that holds it: every other visible part is open
		}
		Line( "view", ok, "holder=%d carry=%d mode=%s crouch=%d exposed=[%s] control=[%s] melee-open=%d box=(%.0f %.0f %.0f)", holder->entindex(), (int)v.carry, g.mode, g.crouch ? 1 : 0, PartsOf( v.exposedMask, a, sizeof( a )),
			PartsOf( control.exposedMask, c, sizeof( c )), v.meleeOpen ? 1 : 0, v.boxCentre.x, v.boxCentre.y, v.boxCentre.z );
		return;
	}
	if( !strcmp( stage, "tactic" ))
	{
		const char *want = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "";
		const CTfBot::ShieldNow &n = b->ShieldTacticNow();
		const char *have = TacticName( n.tactic );
		Line( "tactic", !strcmp( have, want ) && now - n.at < 0.5f, "expected=%s tactic=%s part=%s age=%.2f target=%d", want, have, n.part >= 0 ? PartName( (BodyPart)n.part ) : "-", now - n.at, n.target );
		return;
	}
	if( !strcmp( stage, "reengage" ) && holder )
	{
		// the holder turns away once the bot is retreating (call it again and again: it waits, then acts once)
		if( g.reengaged )
		{
			Line( "reengage", true, "already turned away" );
			return;
		}
		if( !b->Retreating())
		{
			Line( "reengage", true, "waiting: the bot is not retreating yet" );
			return;
		}
		g.reengaged = true;
		g.holderHealth = holder->pev->health;
		g.clip = Clip( bot );
		g.since = now;
		FaceTo( holder, holder->pev->angles.y + 180.0f );
		Line( "reengage", true, "the holder turned away at retreat age %.1f s", now - b->RetreatNow().startAt );
		return;
	}
	if( !strcmp( stage, "shoot" ) || !strcmp( stage, "frag" ) || !strcmp( stage, "flash" ) || !strcmp( stage, "awp" ) || !strcmp( stage, "retreat" ) || !strcmp( stage, "press" ) || !strcmp( stage, "closein" ))
	{
		if( !holder && strcmp( stage, "retreat" ))
		{
			Line( stage, false, "no holder" );
			return;
		}
		g.holderHealth = holder ? holder->pev->health : 0.0f;
		g.botHealth = bot->pev->health;
		g.clip = Clip( bot );
		g.thrown = b->ThrownTotal();
		g.hitCount = tf_shield_server::g_lastHit.count;
		g.blastHits = tf_shield_server::g_blastHits;
		g.since = now;
		g.offStart = holder ? ( !strcmp( stage, "closein" ) ? ( holder->pev->origin - bot->pev->origin ).Length() : OffFacing( bot, holder )) : 0.0f;		// closein: the start distance
		g.retreatStarts = b->RetreatNow().active ? 1 : 0;
		bot->pev->flags |= FL_GODMODE;
		if( !strcmp( stage, "awp" ) )
			GiveSelect( bot, "awp" );
		Line( stage, true, "started holder-health=%.0f clip=%d thrown=%d off-facing=%.0f", g.holderHealth, g.clip, g.thrown, g.offStart );
		return;
	}
	if( !strcmp( stage, "shootcheck" ))
	{
		const int fired = g.clip - Clip( bot );
		const float lost = holder ? g.holderHealth - holder->pev->health : 0.0f;
		const CTfBot::ShieldNow &n = b->ShieldTacticNow();
		Line( "shootcheck", holder && lost > 0.0f && fired > 0, "fired=%d holder-lost=%.0f tactic=%s part=%s over=%.1f s", fired, lost, TacticName( n.tactic ), n.part >= 0 ? PartName( (BodyPart)n.part ) : "-", now - g.since );
		return;
	}
	if( !strcmp( stage, "fragcheck" ))
	{
		const float lost = holder ? g.holderHealth - holder->pev->health : 0.0f;
		const bool blastStopped = tf_shield_server::g_blastHits > g.blastHits;
		const bool thrown = b->ThrownTotal() > g.thrown;
		Line( "fragcheck", thrown && lost >= 50.0f && bot->pev->health >= g.botHealth, "thrown=%d holder-lost=%.0f (80 or more: the blast was not cut by the shield) shield-blast-hit=%d thrower-health=%.0f", thrown ? 1 : 0, lost, blastStopped ? 1 : 0, bot->pev->health );
		return;
	}
	if( !strcmp( stage, "flashcheck" ))
	{
		const bool thrown = b->ThrownTotal() > g.thrown;
		const bool holderBot = hb != nullptr;
		const float img = hb ? hb->FlashImg() : -1.0f;
		const bool flashedOk = holderBot ? img > 0.5f : true;		// a human holder: TFFLASH send img in the log
		Line( "flashcheck", thrown && flashedOk && b->FlashImg() <= 0.0f, "thrown=%d holder-bot=%d holder-img=%.2f thrower-img=%.2f flank-until=%.1f task=%s", thrown ? 1 : 0, holderBot ? 1 : 0, img, b->FlashImg(), b->FlankUntil(), b->TaskName());
		return;
	}
	if( !strcmp( stage, "awpcheck" ))
	{
		const float lost = holder ? g.holderHealth - holder->pev->health : 0.0f;
		const bool stopped = tf_shield_server::g_lastHit.count > g.hitCount;
		const int fired = g.clip - Clip( bot );
		Line( "awpcheck", lost > 0.0f && stopped && tf_shield_server::g_lastHit.before >= 97 && tf_shield_server::g_lastHit.after >= 17, "holder-lost=%.0f shield-hit=%d before=%d reduction=%d after=%d dist=%.0f tactic=%s", lost, stopped ? 1 : 0, tf_shield_server::g_lastHit.before,
			tf_shield_server::g_lastHit.reduction, tf_shield_server::g_lastHit.after, tf_shield_server::g_lastHit.dist, TacticName( b->ShieldTacticNow().tactic ));
		( void )fired;
		return;
	}
	if( !strcmp( stage, "retreatcheck" ))
	{
		const CTfBot::RetreatState &r = b->RetreatNow();
		const bool shield = !strcmp( r.why, "shield" ) && r.startAt >= g.setupAt - 0.01f;
		Line( "retreatcheck", shield && r.maxBack <= 90.0f, "retreat-why=%s active=%d max-back=%.0f node=%d cover=%d end=%s view-yaw=%.0f", r.why, r.active ? 1 : 0, r.maxBack, r.node, r.cover ? 1 : 0, b->LastRetreatEnd(), b->ViewYaw());
		return;
	}
	if( !strcmp( stage, "reengagecheck" ))
	{
		const bool ended = !b->RetreatNow().active;
		const int fired = g.clip - Clip( bot );
		Line( "reengagecheck", g.reengaged && ended && fired > 0, "retreat-ended=%d end=%s fired=%d tactic=%s", ended ? 1 : 0, b->LastRetreatEnd(), fired, TacticName( b->ShieldTacticNow().tactic ));
		return;
	}
	if( !strcmp( stage, "closecheck" ))
	{
		const float dist = holder ? ( holder->pev->origin - bot->pev->origin ).Length() : 0.0f;
		const bool thrown = b->ThrownTotal() > g.thrown;
		Line( "closecheck", holder && ( g.offStart - dist > 40.0f || thrown ) && !b->Retreating(), "dist=%.0f->%.0f thrown=%d tactic=%s retreat=%d", g.offStart, dist, thrown ? 1 : 0, TacticName( b->ShieldTacticNow().tactic ), b->Retreating() ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "presscheck" ))
	{
		const CTfBot::RetreatState &r = b->RetreatNow();
		const bool noRetreat = !r.active && !( !strcmp( r.why, "shield" ) && r.startAt >= g.setupAt - 0.01f );
		const int fired = g.clip - Clip( bot );
		const float off = holder ? OffFacing( bot, holder ) : 0.0f;
		const float dist = holder ? ( holder->pev->origin - bot->pev->origin ).Length() : 0.0f;
		const bool worked = off > g.offStart + 5.0f || dist <= 150.0f;
		Line( "presscheck", holder && noRetreat && fired > 0 && worked, "tactic=%s retreat=%d fired=%d off-facing=%.0f->%.0f dist=%.0f flank-node=%d", TacticName( b->ShieldTacticNow().tactic ), noRetreat ? 0 : 1, fired, g.offStart, off, dist, -1 );
		return;
	}
	if( !strcmp( stage, "advance" ))
	{
		CTfBot::AdvanceWatch &a = b->Advance();
		a = CTfBot::AdvanceWatch();
		a.threat = holder ? holder->entindex() : 0;		// the argument is the threat (a slot number or "foe")
		a.startAt = now;
		Line( "advance", a.threat > 0, "threat=%d vip=%d task=%s", a.threat, b->IsVipBot() ? 1 : 0, b->TaskName());
		return;
	}
	if( !strcmp( stage, "advcheck" ))
	{
		CTfBot::AdvanceWatch &a = b->Advance();
		const float up = a.samples > 0 ? (float)a.up / a.samples : 0.0f, faced = a.afterFirst > 0 ? (float)a.faced / a.afterFirst : 0.0f;
		Line( "advcheck", a.samples >= 20 && up >= 0.8f && faced >= 0.8f, "samples=%d shield-up=%.0f%% view-on-threat=%.0f%% (after the first second: %d samples) task=%s", a.samples, up * 100.0f, faced * 100.0f, a.afterFirst, b->TaskName());
		a.threat = 0;
		return;
	}
	// ---- P15bb.1 ----
	// prefer <other#> [line [deg]]   the second player (paused, 9999 health, no shield) goes ~600 u from the bot on a clear line, off the holder's bearing by >= 35 degrees (line: on it, `deg` off it, default 5: a
	//                                teammate holder stands between), facing the bot (600 u down to 400 u: a hard bot hits at that range); the bot (standing) is watched from now. The holder is the one of the last setup.
	// prefercheck <other#> [demote]  ok when the bot's target is <other#>, it fired and he lost health, no grenade was thrown or is in hand, and (demote) a demotion happened
	if( !strcmp( stage, "prefer" ))
	{
		CBasePlayer *other = holder;
		CBasePlayer *hold = g_holderIdx > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_holderIdx ) : nullptr;
		if( !other || !hold || other == hold || other == bot )
		{
			Line( stage, false, "no other player or no holder (run setup first)" );
			return;
		}
		const bool line = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "line" );
		const float lineDeg = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 5.0f;
		const Vector hd = hold->pev->origin - bot->pev->origin;
		const float holdBearing = atan2f( hd.y, hd.x ) * kRad2Deg;
		bool placed = false;
		const float offs[10] = { 35.0f, -35.0f, 40.0f, -40.0f, 30.0f, -30.0f, 45.0f, -45.0f, 25.0f, -25.0f };		// off the holder's bearing, inside the bot's 100 degree view
		for( int k = 0; k < 40 && !placed; k++ )
		{
			const float deg = line ? holdBearing + ( k % 2 ? 1 : -1 ) * ( lineDeg + 0.5f * ( k / 2 )) : holdBearing + offs[k % 10] + ( k / 10 ) * 0.0f;
			const float r = deg / kRad2Deg;
			for( float dist = line ? 700.0f : 600.0f; dist >= ( line ? 450.0f : 400.0f ) && !placed; dist -= 25.0f )
			{
				Vector org;
				if( !FloorSpot( bot->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, other, org ))
					continue;
				TraceResult tr;
				UTIL_TraceLine( bot->pev->origin + bot->pev->view_ofs, org + Vector( 0, 0, 24 ), ignore_monsters, bot->edict(), &tr );
				if( tr.flFraction < 1.0f )
					continue;
				UTIL_SetOrigin( other, org );
				placed = true;
			}
		}
		CTfBot *ob = tf_bot_manager::Find( other->entindex());
		if( ob )
			ob->SetPaused( true );
		other->pev->velocity = g_vecZero;
		other->pev->health = other->pev->max_health = 9999.0f;
		other->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
		const Vector od = bot->pev->origin - other->pev->origin;
		FaceTo( other, atan2f( od.y, od.x ) * kRad2Deg );
		if( INDEXENT( 1 ) && !FNullEnt( INDEXENT( 1 )) && other->entindex() != 1 && hold->entindex() != 1 )
			INDEXENT( 1 )->v.flags |= FL_NOTARGET | FL_GODMODE;
		g.holderHealth = other->pev->health;
		g.botHealth = hold->pev->health;
		g.clip = Clip( bot );
		g.thrown = b->ThrownTotal();
		g.since = now;
		g.retreatStarts = b->TestDemotes();
		g.hitCount = b->TestSidesteps();
		Line( stage, placed, "other=%d dist=%.0f holder=%d holder-dist=%.0f line=%d", other->entindex(), od.Length(), hold->entindex(), hd.Length(), line ? 1 : 0 );
		return;
	}
	// scene <friend#>   the human's scene (Bug B1): after `setup <host> 900 front` the friendly bot stands 55 u beside the shield holder facing the bot; both bots stand, see, aim and fire, nobody is god
	// scenecheck <friend#>   both bots fired and each lost health, neither threw a grenade nor holds one
	if( !strcmp( stage, "scene" ))
	{
		CBasePlayer *hold = g_holderIdx > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_holderIdx ) : nullptr;
		CBasePlayer *mate = holder;
		CTfBot *mb = mate ? tf_bot_manager::Find( mate->entindex()) : nullptr;
		if( !hold || !mate || !mb || mate == hold || mate == bot )
		{
			Line( stage, false, "needs the holder of a setup and a friendly bot" );
			return;
		}
		const Vector hd = hold->pev->origin - bot->pev->origin;
		const float r = atan2f( hd.y, hd.x );
		Vector org;
		bool placed = false;
		const float minOff = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 55.0f;		// scene <friend#> [min offset]: 55 = bunched with the host (within the 150 u group radius), 200 = apart
		for( int k = 0; k < 24 && !placed; k++ )
		{
			const float sgn = k % 2 ? -1.0f : 1.0f;
			const float off = minOff + 20.0f * ( k / 2 % 4 );
			const Vector want = hold->pev->origin + Vector( -sinf( r ), cosf( r ), 0 ) * ( sgn * off ) + Vector( cosf( r ), sinf( r ), 0 ) * ( k >= 8 ? ( k >= 16 ? -80.0f : 50.0f ) : 0.0f );
			if( FloorSpot( want, mate, org ) && fabsf( org.z - hold->pev->origin.z ) < 24.0f )
			{
				TraceResult tr;
				UTIL_TraceLine( bot->pev->origin + bot->pev->view_ofs, org + Vector( 0, 0, 24 ), ignore_monsters, bot->edict(), &tr );
				placed = tr.flFraction >= 1.0f;
			}
		}
		if( placed )
		{
			UTIL_SetOrigin( mate, org );
			mate->pev->velocity = g_vecZero;
		}
		FaceTo( mate, atan2f( -hd.y, -hd.x ) * kRad2Deg );
		mb->SetPaused( false );
		mb->SetStand( true );
		mb->ClearKnowledge();
		b->ClearKnowledge();
		b->SetPaused( false );
		b->SetStand( true );
		bot->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		mate->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		bot->pev->health = bot->pev->max_health = 9999.0f;
		mate->pev->health = mate->pev->max_health = 9999.0f;
		hold->pev->health = hold->pev->max_health = 9999.0f;
		g.holderHealth = mate->pev->health;
		g.botHealth = bot->pev->health;
		g.clip = Clip( bot );
		g.rounds = Clip( mate );
		g.thrown = b->ThrownTotal() + mb->ThrownTotal();
		g.since = now;
		Line( stage, placed, "enemy bot=%d host=%d friend=%d friend-beside-host=%.0f u enemy-to-host=%.0f u", bot->entindex(), hold->entindex(), mate->entindex(), ( mate->pev->origin - hold->pev->origin ).Length(), hd.Length());
		return;
	}
	if( !strcmp( stage, "scenecheck" ))
	{
		CBasePlayer *mate = holder;
		CTfBot *mb = mate ? tf_bot_manager::Find( mate->entindex()) : nullptr;
		if( !mate || !mb )
		{
			Line( stage, false, "no friendly bot" );
			return;
		}
		const int firedE = g.clip - Clip( bot ), firedF = g.rounds - Clip( mate );
		const float lostF = g.holderHealth - mate->pev->health, lostE = g.botHealth - bot->pev->health;
		const bool noThrow = b->ThrownTotal() + mb->ThrownTotal() == g.thrown && !b->Throwing() && !mb->Throwing();
		Line( stage, lostF > 0.0f && lostE > 0.0f && noThrow, "(clip change: reloads count) enemy-fired=%d friend-fired=%d friend-lost=%.0f enemy-lost=%.0f thrown=%d throwing=%d/%d enemy-target=%d friend-target=%d enemy-tactic=%s over=%.1f s",
			firedE, firedF, lostF, lostE, b->ThrownTotal() + mb->ThrownTotal() - g.thrown, b->Throwing() ? 1 : 0, mb->Throwing() ? 1 : 0, b->TestTargetEnt(), mb->TestTargetEnt(), TacticName( b->ShieldTacticNow().tactic ), now - g.since );
		return;
	}
	if( !strcmp( stage, "prefercheck" ))
	{
		if( !holder )
		{
			Line( stage, false, "no other player" );
			return;
		}
		const bool wantDemote = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "demote" );
		const bool wantStep = CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "sidestep" );
		const int fired = g.clip - Clip( bot );
		const float lost = g.holderHealth - holder->pev->health;
		const int demotes = b->TestDemotes() - g.retreatStarts, steps = b->TestSidesteps() - g.hitCount;
		const CBasePlayer *hold = g_holderIdx > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_holderIdx ) : nullptr;
		const bool targetOk = b->TestTargetEnt() == holder->entindex();
		const bool noThrow = b->ThrownTotal() == g.thrown && !b->Throwing();
		const bool ok = targetOk && ( lost > 0.0f || wantStep ) && fired != 0 && noThrow && ( !wantDemote || demotes > 0 ) && ( !wantStep || steps > 0 );		// a sidestep run: the hits are not required (700 u), the step and the shots are
		Line( stage, ok, "target=%d expect=%d fired=%d other-lost=%.0f thrown=%d throwing=%d demotes=%d sidesteps=%d holder-lost=%.0f over=%.1f s", b->TestTargetEnt(), holder->entindex(), fired, lost,
			b->ThrownTotal() - g.thrown, b->Throwing() ? 1 : 0, demotes, steps, hold ? g.botHealth - hold->pev->health : 0.0f, now - g.since );
		return;
	}
	if( !strcmp( stage, "reset" ))
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CTfBot *o = tf_bot_manager::Find( i );
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !p )
				continue;
			o->SetPaused( false );
			o->SetStand( false );
			o->SetDuck( false );
			p->pev->flags &= ~FL_GODMODE;
		}
		Line( "reset", true, "bots normal again" );
		return;
	}
	ALERT( at_console, "tf_test_botshield: unknown stage %s\n", stage );
}
}

void TF_Bot_RegisterShieldTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botshield", Cmd_TestBotShield_f );
}
#endif // TF_DEV_TESTS
