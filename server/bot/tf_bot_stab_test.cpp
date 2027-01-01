/*
tf_bot_stab_test.cpp - Tactical Force P15cz.8 (G20): the live checks of a bot slashing and stabbing (test build only)
Cvars: tf_dev_bot_stab (1 default, 0 = the old slash-only bot), tf_dev_bot_stab_force (1 = a bot stabs whenever a stab is allowed, whatever the judgement).
tf_test_botstab <stage> ..., every result a line "TFBOTSTABTEST <stage> <check> PASS|FAIL". The target is a slot number or "host" (slot 1).
  duel <bot#> <target#> <hp> <armour> <dist> [behind] [stand]  the knife is selected, the target is placed dist u (surface to surface) in front of the bot (behind: the bot behind him, facing his back),
                                                     with that health and armour; the decision and step records restart
  check <stab|slash> <why[|why]> [mult]                any decision for the target: decision and why (and the multiplier); a stab decision must then end in a stab
  kill [target#]                                      a stab left the target dead (a TFMELEE stab record with health after <= 0)
  predict [target#]                                   every flesh stab of the bot: the predicted health damage equals the health the target lost within 1
  nostab                                              no stab record at all (a slash-only decision, shield or infection)
  move <target#> <dist> [ifwindup]                    the target is moved dist u away from the bot (straight back), for the nofreeze check
  freeze                                              the wind-up was given up or finished (a give-up / release step) and the bot's distance to the target shrank since `move`
  info                                                the decisions and steps recorded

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
#include "client.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_melee.h"
#include "tf_player_melee.h"
#include "weapons/tf_melee_weapon.h"
#include "weapons/tf_melee.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

cvar_t tf_dev_bot_stab_cvar = { "tf_dev_bot_stab", "1", 0 };
cvar_t tf_dev_bot_stab_force_cvar = { "tf_dev_bot_stab_force", "0", 0 };
bool TF_BotStabAllowed( void ) { return tf_dev_bot_stab_cvar.value > 0.0f; }
bool TF_BotStabForce( void ) { return tf_dev_bot_stab_force_cvar.value > 0.0f; }

namespace
{
constexpr int kRing = 256;
TfStabEvent g_ev[kRing];
int g_evTotal = 0;
int g_bot = 0, g_target = 0, g_evStart = 0, g_stabStart = 0;
float g_moveDist0 = 0.0f, g_moveAt = 0.0f;
bool g_moved = false;

void Line( const char *stage, const char *check, bool ok, const char *fmt, ... )
{
	char buf[300];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTSTABTEST %s %s %s %s\n", stage, check, ok ? "PASS" : "FAIL", buf );
}

CBasePlayer *Slot( const char *spec )
{
	const int i = !strcmp( spec, "host" ) ? 1 : atoi( spec );
	return i > 0 && i <= gpGlobals->maxClients ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
}

const char *WhyOf( int w ) { return tf_bot_melee::StabWhyName( (tf_bot_melee::StabWhy)w ); }

void Cmd_TestBotStab_f( void )
{
	if( CMD_ARGC() < 2 )
	{
		ALERT( at_console, "usage: tf_test_botstab duel <bot#> <target#> <hp> <armour> <dist> [behind] | check <stab|slash> <why> [mult] | kill | predict | nostab | move <target#> <dist> | freeze | info\n" );
		return;
	}
	const char *stage = CMD_ARGV( 1 );
	if( !strcmp( stage, "duel" ) && CMD_ARGC() >= 7 )
	{
		CBasePlayer *bot = Slot( CMD_ARGV( 2 )), *tg = Slot( CMD_ARGV( 3 ));
		if( !bot || !tg || !tf_bot_manager::Find( bot->entindex()))
		{
			Line( "duel", "setup", false, "no bot %s or target %s", CMD_ARGV( 2 ), CMD_ARGV( 3 ));
			return;
		}
		const float hp = (float)atof( CMD_ARGV( 4 )), armour = (float)atof( CMD_ARGV( 5 )), dist = (float)atof( CMD_ARGV( 6 ));
		const bool behind = CMD_ARGC() > 7 && !strcmp( CMD_ARGV( 7 ), "behind" );
		const bool stand = CMD_ARGC() > 7 && ( !strcmp( CMD_ARGV( 7 ), "stand" ) || ( CMD_ARGC() > 8 && !strcmp( CMD_ARGV( 8 ), "stand" )));	// the bot never walks (it still sees, aims and swings)
		// the map's weapons are removed: a bot that picks up a gun switches away from the knife and the stage would measure nothing
		for( const char *cls : { "armoury_entity", "weaponbox", "weapon_ak47", "weapon_mp5navy" } )
			for( edict_t *e = FIND_ENTITY_BY_CLASSNAME( nullptr, cls ); !FNullEnt( e ); e = FIND_ENTITY_BY_CLASSNAME( e, cls ))
				UTIL_Remove( CBaseEntity::Instance( e ));
		if( !tg->IsAlive())
			respawn( tg, FALSE );		// a target a stage killed is alive again (the human host cannot press a key in a scripted run)
		if( !bot->IsAlive())
			respawn( bot, FALSE );
		tg->pev->flags &= ~FL_GODMODE;		// the scripted runs start with `god` so the host lives until the first stage
		g_evTotal = 0;
		g_moved = false;
		g_bot = bot->entindex();
		g_target = tg->entindex();
		g_stabStart = tf_player_melee::StabRecordTotal();
		tf_player_melee::ResetRecords();
		if( !bot->m_pActiveItem || !tf_melee::DefFor( bot->m_pActiveItem->iWeaponID()))
		{
			bot->RemoveAllItems( FALSE );		// the knife only: a bot with a gun in hand would switch back to it
			bot->GiveNamedItem( "weapon_knife" );
		}
		bot->SelectItem( "weapon_knife" );
		// a clear spot: try four directions from the bot
		float yaw = bot->pev->v_angle.y;
		for( int k = 0; k < 4; k++ )
		{
			UTIL_MakeVectors( Vector( 0, bot->pev->v_angle.y + 90.0f * k, 0 ));
			TraceResult tr;
			UTIL_TraceHull( bot->pev->origin, bot->pev->origin + gpGlobals->v_forward * ( dist + 64.0f ), ignore_monsters, human_hull, bot->edict(), &tr );
			if( tr.flFraction >= 1.0f )
			{
				yaw = bot->pev->v_angle.y + 90.0f * k;
				break;
			}
		}
		UTIL_MakeVectors( Vector( 0, yaw, 0 ));
		UTIL_SetOrigin( tg, bot->pev->origin + gpGlobals->v_forward * ( dist + 32.0f ));
		tg->pev->velocity = g_vecZero;
		tg->pev->angles = Vector( 0, behind ? yaw : yaw + 180.0f, 0 );	// behind: he looks the way the bot looks (his back to the bot)
		tg->pev->v_angle = tg->pev->angles;
		tg->pev->fixangle = 1;
		bot->pev->angles = Vector( 0, yaw, 0 );
		bot->pev->v_angle = bot->pev->angles;
		bot->pev->fixangle = 1;
		if( CTfBot *b = tf_bot_manager::Find( bot->entindex()))
			b->SetStand( stand );
		tg->pev->health = hp;
		tg->pev->armorvalue = armour;
		tg->m_iTfArmorKind = armour > 0.0f ? (int)tf_loadout_choice::ArmorKind::Kevlar : 0;
		Line( "duel", "setup", true, "bot #%d target #%d hp %.0f armour %.0f dist %.0f %s", g_bot, g_target, hp, armour, dist, behind ? "behind" : "front" );
		return;
	}
	if( !strcmp( stage, "check" ) && CMD_ARGC() >= 4 )
	{
		const bool wantStab = !strcmp( CMD_ARGV( 2 ), "stab" );
		const char *wantWhy = CMD_ARGV( 3 );
		const float wantMult = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.0f;
		const TfStabEvent *first = nullptr;
		for( int i = 0; i < g_evTotal && i < kRing; i++ )
		{
			const TfStabEvent &e = g_ev[i];
			if( e.kind != 0 || e.slot != g_bot || e.target != g_target )
				continue;
			if( !first )
				first = &e;
			if( e.stab == wantStab && strstr( wantWhy, WhyOf( e.why )) != nullptr && ( wantMult <= 0.0f || fabsf( e.mult - wantMult ) < 0.01f ))
			{
				Line( "check", wantWhy, true, "decision=%s why=%s pred=%.1f hp=%.0f armour=%.0f mult=%.2f shield=%d dist=%.0f", e.stab ? "stab" : "slash", WhyOf( e.why ), e.pred, e.hp, e.armour, e.mult, e.shield ? 1 : 0, e.dist );
				return;
			}
		}
		if( first )
		{
			Line( "check", wantWhy, false, "first decision was %s why=%s pred=%.1f hp=%.0f armour=%.0f mult=%.2f dist=%.0f", first->stab ? "stab" : "slash", WhyOf( first->why ), first->pred, first->hp, first->armour, first->mult, first->dist );
			return;
		}
		Line( "check", wantWhy, false, "no decision recorded for bot #%d on #%d", g_bot, g_target );
		return;
	}
	if( !strcmp( stage, "kill" ))
	{
		const int tg = CMD_ARGC() > 2 ? atoi( CMD_ARGV( 2 )) : g_target;
		for( int i = g_stabStart; i < tf_player_melee::StabRecordTotal(); i++ )
		{
			const tf_player_melee::StabRecord *s = tf_player_melee::StabRecordAt( i );
			if( s && s->player == g_bot && s->target == tg && s->result == tf_melee::SlashResult::Flesh && s->hpAfter <= 0.0f )
			{
				Line( "kill", "stab-kill", true, "stab dist %.1f dealt %d hp %.0f -> %.0f", s->dist, s->dealt, s->hpBefore, s->hpAfter );
				return;
			}
		}
		Line( "kill", "stab-kill", false, "no stab of #%d killed #%d", g_bot, tg );
		return;
	}
	if( !strcmp( stage, "predict" ))
	{
		// every flesh stab of the bot: the health the target lost equals the rule's prediction at the distance the blade met him (the knife row, the bot x 1.2 against a human, armour as the server)
		int n = 0;
		const tf_melee::Def *k = tf_melee::DefFor( 38 );
		CBasePlayer *tg = (CBasePlayer *)UTIL_PlayerByIndex( g_target );
		for( int i = g_stabStart; i < tf_player_melee::StabRecordTotal() && k; i++ )
		{
			const tf_player_melee::StabRecord *s = tf_player_melee::StabRecordAt( i );
			if( !s || s->player != g_bot || s->result != tf_melee::SlashResult::Flesh )
				continue;
			const float lost = s->hpBefore - s->hpAfter;
			const int raw = tf_bot_melee::PredictStabDamage( *k, tf_bot_melee::StrikeDistance( s->dist, *k ), k->stabFps );
			const int boosted = tf_melee::BotBonusDamage( raw, true, tg && !FBitSet( tg->pev->flags, FL_FAKECLIENT ));
			n++;
			Line( "predict", "stab", s->hpAfter <= 0.0f ? lost >= (float)boosted - 1.0f : fabsf( lost - (float)boosted ) <= 1.0f, "predicted %d at %.1f u, the target lost %.1f (hp %.0f -> %.0f)", boosted, s->dist, lost, s->hpBefore, s->hpAfter );
		}
		if( n == 0 )
			Line( "predict", "stab", false, "no flesh stab by #%d", g_bot );
		return;
	}
	if( !strcmp( stage, "nostab" ))
	{
		int n = 0;
		for( int i = g_stabStart; i < tf_player_melee::StabRecordTotal(); i++ )
		{
			const tf_player_melee::StabRecord *s = tf_player_melee::StabRecordAt( i );
			if( s && s->player == g_bot && s->result == tf_melee::SlashResult::Flesh )
				n++;
		}
		Line( "nostab", "no-stab", n == 0, "flesh stabs by #%d: %d (slashes recorded %d)", g_bot, n, tf_player_melee::RecordTotal());
		return;
	}
	if( !strcmp( stage, "move" ) && CMD_ARGC() >= 4 )
	{
		CBasePlayer *tg = Slot( CMD_ARGV( 2 )), *bot = (CBasePlayer *)UTIL_PlayerByIndex( g_bot );
		if( !tg || !bot )
			return;
		if( CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "ifwindup" ))		// repeated from the cfg: the move happens once, while the wind-up runs
		{
			CBasePlayerWeapon *w = bot->m_pActiveItem ? (CBasePlayerWeapon *)bot->m_pActiveItem->GetWeaponPtr() : nullptr;
			CBaseWeaponContext *c = w ? w->m_pWeaponContext.get() : nullptr;
			if( g_moved || !c || !tf_melee::DefFor( c->m_iId ) || static_cast<CPlayerBaseMelee *>( c )->MeleeState() != tf_melee::State::Windup )
				return;
		}
		g_moved = true;
		const Vector d = ( tg->pev->origin - bot->pev->origin ).Normalize();
		UTIL_SetOrigin( tg, bot->pev->origin + d * (float)atof( CMD_ARGV( 3 )));
		g_moveDist0 = ( tg->pev->origin - bot->pev->origin ).Length();
		g_moveAt = gpGlobals->time;
		Line( "move", "target-away", true, "target #%d now %.0f u from the bot", tg->entindex(), g_moveDist0 );
		return;
	}
	if( !strcmp( stage, "freeze" ))
	{
		CBasePlayer *tg = (CBasePlayer *)UTIL_PlayerByIndex( g_target ), *bot = (CBasePlayer *)UTIL_PlayerByIndex( g_bot );
		if( !tg || !bot )
			return;
		bool stepSeen = false;
		for( int i = 0; i < g_evTotal && i < kRing; i++ )
			if( g_ev[i].kind == 1 && g_ev[i].slot == g_bot && g_ev[i].time >= g_moveAt && ( g_ev[i].step == (int)tf_bot_melee::Step::GiveUp || g_ev[i].step == (int)tf_bot_melee::Step::Release || g_ev[i].step == (int)tf_bot_melee::Step::HoldTimeout ))
				stepSeen = true;
		const float now = ( tg->pev->origin - bot->pev->origin ).Length();
		Line( "freeze", "no-freeze", stepSeen && now < g_moveDist0 - 20.0f, "the wind-up ended (%d), the bot's distance %.0f -> %.0f after %.1f s", stepSeen ? 1 : 0, g_moveDist0, now, gpGlobals->time - g_moveAt );
		return;
	}
	if( !strcmp( stage, "info" ))
	{
		for( int i = 0; i < g_evTotal && i < kRing; i++ )
		{
			const TfStabEvent &e = g_ev[i];
			if( e.kind == 0 )
				ALERT( at_console, "TFBOTSTABTEST info t=%.2f bot=%d target=%d decision=%s why=%s pred=%.1f hp=%.0f armour=%.0f mult=%.2f dist=%.0f\n", e.time, e.slot, e.target, e.stab ? "stab" : "slash", WhyOf( e.why ), e.pred, e.hp, e.armour, e.mult, e.dist );
			else
				ALERT( at_console, "TFBOTSTABTEST info t=%.2f bot=%d target=%d step=%s reach=%.0f\n", e.time, e.slot, e.target, tf_bot_melee::StepName( (tf_bot_melee::Step)e.step ), e.dist );
		}
		return;
	}
	ALERT( at_console, "tf_test_botstab: unknown stage %s\n", stage );
}
}

int TF_BotStabEventTotal( void ) { return g_evTotal; }
const TfStabEvent *TF_BotStabEventAt( int n ) { return n >= 0 && n < g_evTotal && n < kRing ? &g_ev[n] : nullptr; }
void TF_BotStabEventReset( void ) { g_evTotal = 0; }
void TF_BotStabEventAdd( const TfStabEvent &e )
{
	if( g_evTotal < kRing )
		g_ev[g_evTotal++] = e;
}

void TF_Bot_RegisterStabTest( void )
{
	CVAR_REGISTER( &tf_dev_bot_stab_cvar );
	CVAR_REGISTER( &tf_dev_bot_stab_force_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_botstab", Cmd_TestBotStab_f );
}
#endif // TF_DEV_TESTS
