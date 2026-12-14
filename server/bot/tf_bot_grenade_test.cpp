/*
tf_bot_grenade_test.cpp - Tactical Force P15ba.10: the live checks of the bot grenades (test build only)
tf_test_botgrenade <bot#> <stage>, every result a line "TFBOTGRENTEST stage=<s> ... ok|FAIL":
  give                                  the bot holds the grenades its map and role allow (dust2: 2 + 2, as_: 0 + 2 (the VIP 1 + 1), fy_ / aim_: 0 + 0)
  strip <frag|flash>                    remove that grenade type from the bot (so the other one is the only choice)
  scan <target#> <mode> [first node]    like place, but from every waypoint node in turn: the first node with a spot wins
  (a player argument is a slot number, "foe" = the first living hostile bot, "mate" = the first living teammate)
  place <target#> <frag|flash|near>     the bot stands (sees, aims, throws; never walks), the target (paused, 9999 health) goes where the throw can be tested: frag = 380 to 450 u
                                         away behind cover with a safe, reachable frag landing; flash = a spot with a flash landing; near = 150 to 250 u behind cover
  known <target#>                       a team-mate report (KnowSource::Team) at the target's position (the hunt that starts the opportunity)
  mate <mate#> <target#>                a teammate beside the target (40 u)
  probe <target#> <nofrag|noflash|frag|flash>   the landing search from where the bot stands: the expected answer
  fragcheck <target#> / flashcheck <target#>    a throw happened, the target took damage (frag) / was flashed (flash), the thrower was neither hurt nor flashed
  pushmark / pushmove <target#>         the push after the throw: the thrower is walking toward the target (distance shrank in 0.5 s)
  abortnear <target#>                   the target steps 220 u in front of the bot during the pin pull (needs tf_dev_bot_throwhold 2)
  abortcheck                            nothing was thrown, the pin is back in (the count is unchanged)
  friend <target#>                      a teammate of the thrower goes beside the target: the frag landing that was valid is refused (team mode)
  reset                                 every bot a normal target again, unpaused, walking
  total                                 the throws of this bot (log only)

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
#include "tf_flash_trace.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "tf_vip_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_perception.h"
#include "nav/tf_nav_world.h"
#include <string.h>
#include <math.h>

using namespace tf_bot;

namespace
{
float g_targetHealth = 0.0f, g_botHealth = 0.0f;
int g_fragStart = 0, g_flashStart = 0, g_groupA = 0, g_groupB = 0;
float g_pushDist = 0.0f;
Vector g_targetPos = Vector( 0, 0, 0 );
int g_thrownBase[33] = {};

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[256];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTGRENTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
}

bool Floor( const Vector &spot, CBasePlayer *who, Vector &org )
{
	TraceResult tr;
	UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction >= 1.0f || tr.fStartSolid )
		return false;
	org = Vector( spot.x, spot.y, tr.vecEndPos.z - who->pev->mins.z + 1.0f );
	UTIL_TraceHull( org, org, ignore_monsters, human_hull, who->edict(), &tr );
	return !( tr.fStartSolid || tr.fAllSolid );
}

bool Blocked( const Vector &a, const Vector &b, edict_t *ignore )
{
	TraceResult tr;
	UTIL_TraceLine( a, b, ignore_monsters, ignore, &tr );
	return tr.flFraction < 1.0f;
}

// a spot for the target round the bot (cover between, so the target is out of view) where the throw of this mode can be tested
bool FindSpot( CTfBot *b, CBasePlayer *bot, CBasePlayer *target, const char *mode, Vector &spot, float &used )
{
	// "ahead" (P15ba.11): a target beyond the throw reach, so the frag can only land short of him (a choke or room ahead of him): the landing must not be on him
	const bool wantAhead = !strcmp( mode, "ahead" );
	const bool wantFrag = !strcmp( mode, "frag" ) || wantAhead, wantFlash = !strcmp( mode, "flash" );
	const float dists[6] = { 400.0f, 380.0f, 420.0f, 440.0f, 360.0f, 250.0f };
	const float aheadDists[5] = { 600.0f, 560.0f, 640.0f, 680.0f, 520.0f };
	const int nd = wantAhead ? 5 : wantFrag ? 5 : ( wantFlash ? 6 : 3 );
	for( int di = 0; di < nd; di++ )
	{
		const float dist = wantAhead ? aheadDists[di] : !strcmp( mode, "near" ) ? ( 150.0f + 50.0f * di ) : dists[di];
		for( int k = 0; k < 36; k++ )
		{
			const float r = k * 10.0f * 3.14159265f / 180.0f;
			const Vector want = bot->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist;
			Vector org;
			if( !Floor( want, target, org ))
				continue;
			if( !Blocked( bot->GetGunPosition(), org + Vector( 0, 0, 20 ), bot->edict()))
				continue;		// the target must be out of view (cover between)
			const char *why = "";
			Vector land;
			int nc = 0;
			bool landing = true;
			if( wantFrag )
				landing = b->FragLandingFor( bot, org, land, why );
			else if( wantFlash )
				landing = b->FlashLandingFor( bot, org, land, nc );
			if( !landing )
				continue;
			if( wantAhead && ( land - org ).Length() < 60.0f )
				continue;		// a landing on him is not the test
			spot = org;
			used = dist;
			return true;
		}
	}
	return false;
}

// a player argument: a slot number, "foe" (the first living player the rules call hostile to the bot) or "mate" (the first living teammate of the bot)
CBasePlayer *ResolveArg( CBasePlayer *bot, const char *spec )
{
	const bool foe = !strcmp( spec, "foe" ), mate = !strcmp( spec, "mate" );
	if( !foe && !mate )
		return (CBasePlayer *)UTIL_PlayerByIndex( atoi( spec ));
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !o || o == bot || !o->IsPlayer() || !o->IsAlive() || !( o->pev->flags & FL_FAKECLIENT ))
			continue;
		if( tf_bot_perception::IsHostile( bot, o ) == foe )
			return o;
	}
	return nullptr;
}

void Cmd_TestBotGrenade_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_botgrenade <bot#> give | strip <frag|flash> | place <target#> <frag|flash|near|ahead> | known <target#> | mate <mate#> <target#> | probe <target#> <expect> | fragcheck <target#> | flashcheck <target#> | pushmark | pushmove <target#> | abortnear <target#> | abortcheck | total\n" );
		return;
	}
	const int idx = atoi( CMD_ARGV( 1 ));
	CTfBot *b = tf_bot_manager::Find( idx );
	CBasePlayer *bot = (CBasePlayer *)UTIL_PlayerByIndex( idx );
	if( !b || !bot )
	{
		ALERT( at_console, "tf_test_botgrenade: no bot %d\n", idx );
		return;
	}
	const char *stage = CMD_ARGV( 2 );
	const float now = gpGlobals->time;
	if( !bot->IsAlive() && strcmp( stage, "total" ) && strcmp( stage, "reset" ))
	{
		Line( stage, false, "bot %d is dead (the run must keep its bots alive: god before the stages)", idx );
		return;
	}
	CBasePlayer *target = CMD_ARGC() > 3 ? ResolveArg( bot, CMD_ARGV( 3 )) : nullptr;
	const int nFrag = b->GrenadeCount( bot, GrenadeKind::Frag ), nFlash = b->GrenadeCount( bot, GrenadeKind::Flash );

	if( !strcmp( stage, "give" ))
	{
		const char *map = STRING( gpGlobals->mapname );
		const bool vip = g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( bot );
		const bool melee = !_strnicmp( map, "fy_", 3 ) || !_strnicmp( map, "aim_", 4 );
		const bool as = !_strnicmp( map, "as_", 3 );
		int ef = 2, el = 2;
		if( vip ) { ef = 1; el = 1; }
		else if( melee ) { ef = 0; el = 0; }
		else if( as ) { ef = 0; }
		// after a throw of this life the counts are the carried ones minus what was thrown: never above the expected
		const bool ok = b->ThrownTotal() > 0 ? ( nFrag <= ef && nFlash <= el && nFrag + nFlash > 0 ) : ( nFrag == ef && nFlash == el );
		Line( "give", ok, "map=%s vip=%d m61=%d flashbang=%d expect=%d+%d thrown=%d", map, vip ? 1 : 0, nFrag, nFlash, ef, el, b->ThrownTotal());
		return;
	}
	if( !strcmp( stage, "strip" ))
	{
		const bool frag = CMD_ARGC() > 3 && !strcmp( CMD_ARGV( 3 ), "frag" );
		const char *cls = frag ? "weapon_m61" : "weapon_flashbang";
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( cls );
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
					Line( "strip", e != nullptr, "removed=%s", cls );
					return;
				}
		Line( "strip", false, "no %s", cls );
		return;
	}
	if( !strcmp( stage, "place" ) || !strcmp( stage, "scan" ))
	{
		// place: from where the bot stands; scan: from every waypoint node in turn (the first node with a spot wins)
		const char *mode = CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "frag";
		if( !target )
		{
			Line( stage, false, "no target" );
			return;
		}
		if( !target->IsAlive())
		{
			Line( stage, false, "target %d is dead", target->entindex());
			return;
		}
		const bool scan = !strcmp( stage, "scan" );
		bool placed = false;
		float used = 0.0f;
		Vector spot;
		const int nodes = scan && tf_bot_nav::Available() ? tf_nav_world::Graph().Count() : 1;
		const int first = scan ? atoi( CMD_ARGC() > 5 ? CMD_ARGV( 5 ) : "0" ) : 0;
		int at = -1;
		for( int ni = 0; ni < nodes && !placed; ni++ )
		{
			if( scan )
			{
				at = ( first + ni ) % nodes;
				const Vector fl = tf_nav_world::ToVector( tf_nav_world::Graph().At( at ).floor );
				Vector org;
				if( !Floor( fl, bot, org ))
					continue;
				UTIL_SetOrigin( bot, org );
				bot->pev->velocity = g_vecZero;
			}
			placed = FindSpot( b, bot, target, mode, spot, used );
		}
		if( placed )
		{
			UTIL_SetOrigin( target, spot );
			g_targetPos = spot;
			target->pev->velocity = g_vecZero;
			if( target->pev->flags & FL_FAKECLIENT )
			{
				CTfBot *tb = tf_bot_manager::Find( target->entindex());
				if( tb )
					tb->SetPaused( true );
			}
			target->pev->health = target->pev->max_health = 9999.0f;
		}
		// only the thrower and his target see each other: every other bot is not a target for anybody
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !( o->pev->flags & FL_FAKECLIENT ))
				continue;
			if( o == bot || o == target )
			{
				o->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );		// the thrower and his target can be hurt (the evidence reads their health)
			}
			else
				o->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		g_thrownBase[idx] = b->ThrownTotal();
		b->SetPaused( false );
		b->SetStand( true );
		bot->pev->health = bot->pev->max_health;		// a clean start: full health, nothing known, no task
		b->ClearKnowledge();
		if( CTfBot *tb = tf_bot_manager::Find( target->entindex()))
			tb->ClearKnowledge();
		g_targetHealth = target->pev->health;
		g_botHealth = bot->pev->health;
		g_fragStart = nFrag;
		g_flashStart = nFlash;
		Line( stage, placed, "mode=%s node=%d bot=(%.0f %.0f %.0f) target=(%.0f %.0f %.0f) dist=%.0f placed=%d frag=%d flash=%d", mode, at, bot->pev->origin.x, bot->pev->origin.y, bot->pev->origin.z,
			placed ? spot.x : 0.0f, placed ? spot.y : 0.0f, placed ? spot.z : 0.0f, used, placed ? 1 : 0, nFrag, nFlash );
		return;
	}
	if( !strcmp( stage, "known" ))
	{
		if( !target )
			return;
		const Vec3 p = { target->pev->origin.x, target->pev->origin.y, target->pev->origin.z };
		b->Mem().Note( -1, KnowSource::Team, p, now );
		Line( "known", true, "team-mate report at (%.0f %.0f %.0f)", p.x, p.y, p.z );
		return;
	}
	if( !strcmp( stage, "mate" ))
	{
		CBasePlayer *tgt = CMD_ARGC() > 4 ? (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 4 ))) : nullptr;
		if( !target || !tgt )
			return;
		bool placed = false;
		for( int k = 0; k < 8 && !placed; k++ )
		{
			const float r = k * 45.0f * 3.14159265f / 180.0f;
			Vector org;
			if( Floor( tgt->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * 40.0f, target, org ))
			{
				UTIL_SetOrigin( target, org );
				target->pev->velocity = g_vecZero;
				placed = true;
			}
		}
		Line( "mate", placed, "teammate %d beside %d", target->entindex(), tgt->entindex());
		return;
	}
	if( !strcmp( stage, "probe" ))
	{
		const char *expect = CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "none";
		if( !target )
			return;
		const char *why = "";
		Vector land;
		int nc = 0;
		const bool frag = b->FragLandingFor( bot, target->pev->origin, land, why );
		const bool flash = b->FlashLandingFor( bot, target->pev->origin, land, nc );
		const bool ok = !strcmp( expect, "nofrag" ) ? !frag : !strcmp( expect, "noflash" ) ? !flash : !strcmp( expect, "frag" ) ? frag : !strcmp( expect, "flash" ) ? flash : true;
		Line( "probe", ok, "expect=%s frag-landing=%d (%s) flash-landing=%d candidates=%d dist=%.0f", expect, frag ? 1 : 0, why[0] ? why : "ok", flash ? 1 : 0, nc, ( bot->pev->origin - target->pev->origin ).Length());
		return;
	}
	if( !strcmp( stage, "fragcheck" ) || !strcmp( stage, "flashcheck" ))
	{
		const bool frag = !strcmp( stage, "fragcheck" );
		if( !target )
			return;
		const int thrown = b->ThrownTotal() - g_thrownBase[idx];
		bool ok = thrown >= 1 && bot->IsAlive() && target->IsAlive() && bot->pev->health >= g_botHealth;
		const float tdmg = g_targetHealth - target->pev->health;
		CTfBot *tb = tf_bot_manager::Find( target->entindex());
		const float timg = tb ? tb->FlashImg() : 0.0f;
		if( frag )
			ok = ok && tdmg > 0.0f && b->FlashImg() <= 0.0f;
		else
			ok = ok && ( tb ? timg > 0.3f : true )		/* P15ba.11: the landing may be up to 400 u from him (strength 1 - 400 / 590 = 0.32 at the farthest), was 0.5 at 300 u */ && b->FlashImg() <= 0.0f && bot->pev->health >= g_botHealth;
		Line( stage, ok, "thrown=%d target-damage=%.0f target-flash-img=%.2f thrower-damage=%.0f thrower-flash-img=%.2f", thrown, tdmg, timg, g_botHealth - bot->pev->health, b->FlashImg());
		return;
	}
	if( !strcmp( stage, "pushmark" ))
	{
		CBasePlayer *t = target;
		g_pushDist = t ? ( bot->pev->origin - t->pev->origin ).Length() : 0.0f;
		Line( "pushmark", b->PushUntil() > now, "push-until=%.1f dist=%.0f task=%s", b->PushUntil(), g_pushDist, b->TaskName());
		b->SetStand( false );
		return;
	}
	if( !strcmp( stage, "pushmove" ))
	{
		const float d = target ? ( bot->pev->origin - target->pev->origin ).Length() : 0.0f;
		Line( "pushmove", d < g_pushDist - 8.0f, "dist=%.0f was=%.0f task=%s", d, g_pushDist, b->TaskName());
		return;
	}
	if( !strcmp( stage, "abortnear" ))
	{
		if( !target )
			return;
		const float yaw = ( b->ThrowNow().active ? b->ThrowNow().yaw : b->ViewYaw()) * 3.14159265f / 180.0f;		// in front of the throw direction
		Vector org;
		const bool placed = Floor( bot->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0 ) * 220.0f, target, org );
		if( placed )
		{
			UTIL_SetOrigin( target, org );
			target->pev->velocity = g_vecZero;
		}
		Line( "abortnear", placed, "target at 220 u in front, phase=%d active=%d", b->ThrowNow().phase, b->ThrowNow().active ? 1 : 0 );
		return;
	}
	// ---- P15bb.1 (D4) ----
	// guntarget <target#>   like abortnear, but the target steps into plain view 600 u in front of the throw (a gun target at gun range): the pin must go back in (needs tf_dev_bot_throwhold 2)
	// guntargetcheck <target#>   nothing was thrown, the pin is back in, the count is unchanged (the shots at him are the TFBOT fire lines)
	if( !strcmp( stage, "guntarget" ))
	{
		if( !target )
			return;
		const float yaw = ( b->ThrowNow().active ? b->ThrowNow().yaw : b->ViewYaw()) * 3.14159265f / 180.0f;
		Vector org;
		bool placed = false;
		for( float d = 600.0f; d >= 400.0f && !placed; d -= 50.0f )
			if( Floor( bot->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0 ) * d, target, org ) && !Blocked( bot->GetGunPosition(), org + Vector( 0, 0, 20 ), bot->edict()))
				placed = true;
		if( placed )
		{
			UTIL_SetOrigin( target, org );
			target->pev->velocity = g_vecZero;
			target->pev->flags &= ~FL_NOTARGET;
			if( CTfBot *tb = tf_bot_manager::Find( target->entindex()))
				tb->SetPaused( true );
		}
		g_targetHealth = target->pev->health;
		Line( "guntarget", placed, "target in plain view %.0f u in front, phase=%d active=%d", placed ? ( org - bot->pev->origin ).Length() : 0.0f, b->ThrowNow().phase, b->ThrowNow().active ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "guntargetcheck" ))
	{
		const float lost = target ? g_targetHealth - target->pev->health : 0.0f;
		Line( "guntargetcheck", b->ThrownTotal() == g_thrownBase[idx] && !b->Throwing() && nFrag == g_fragStart && nFlash == g_flashStart, "thrown=%d active=%d m61=%d flashbang=%d (was %d+%d) target-lost=%.0f (the TFBOT fire lines show the shots)", b->ThrownTotal() - g_thrownBase[idx], b->Throwing() ? 1 : 0, nFrag, nFlash, g_fragStart, g_flashStart, lost );
		return;
	}
	// grace <target#>       the bot lost <target#> 0.2 s ago after a 4 s duel (he is behind cover: run `place <target#> frag` first): a Duel opportunity in the making
	// graceshow <target#>   the target steps into plain view 600 u in front of the bot (0.3 s later)
	// gracecheck            nothing was thrown and no throw is in hand (the duel never formed: he was seen again before the grace ran out)
	if( !strcmp( stage, "grace" ))
	{
		if( !target )
			return;
		b->TestForceDuel( target->entindex(), 0.2f, 4.0f );
		g_thrownBase[idx] = b->ThrownTotal();
		Line( "grace", true, "duel of 4.0 s on %d lost 0.2 s ago, grace=%.1f s", target->entindex(), kGrenadeLostGrace );
		return;
	}
	if( !strcmp( stage, "graceshow" ))
	{
		if( !target )
			return;
		const float yaw = b->ViewYaw() * 3.14159265f / 180.0f;
		Vector org;
		bool placed = false;
		for( float d = 600.0f; d >= 400.0f && !placed; d -= 50.0f )
			if( Floor( bot->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0 ) * d, target, org ) && !Blocked( bot->GetGunPosition(), org + Vector( 0, 0, 20 ), bot->edict()))
				placed = true;
		if( placed )
		{
			UTIL_SetOrigin( target, org );
			target->pev->velocity = g_vecZero;
		}
		Line( "graceshow", placed, "target back in plain view" );
		return;
	}
	if( !strcmp( stage, "gracecheck" ))
	{
		Line( "gracecheck", b->ThrownTotal() == g_thrownBase[idx] && !b->Throwing() && !b->Throwing(), "thrown=%d active=%d", b->ThrownTotal() - g_thrownBase[idx], b->Throwing() ? 1 : 0 );
		return;
	}
	// group <a#> <b#>      two enemies 100 u apart in plain view about 420 u ahead (run with tf_dev_bot_throwwill 1)
	// groupcheck           P15bb.1a: two plain enemies are shot, not grenaded: no throw, no Group pin pull, the bot's target is one of the two (the TFBOT fire lines show the shots)
	// groupshield <a#> <b#>  the same pair, each holding the ballistic shield facing the bot (the bot's gun cannot hurt either of them): no gun target, so a Group frag is still thrown
	// groupshieldcheck     a frag was thrown or is in the pin pull (why=group or the shield tactic), never aborted for a gun target
	if( !strcmp( stage, "group" ) || !strcmp( stage, "groupshield" ))
	{
		const bool shields = !strcmp( stage, "groupshield" );
		CBasePlayer *other = CMD_ARGC() > 4 ? ResolveArg( bot, CMD_ARGV( 4 )) : nullptr;
		if( !target || !other || target == other )
		{
			Line( "group", false, "needs two enemies" );
			return;
		}
		const float yaw = b->ViewYaw() * 3.14159265f / 180.0f;
		bool placed = false;
		Vector oa, ob;
		for( int k = 0; k < 36 && !placed; k++ )
		{
			const float r = yaw + ( k % 2 ? 1 : -1 ) * ( k / 2 ) * 0.17f;
			const float d0 = CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 420.0f;		// groupshield <a#> <b#> [dist]
			for( float d = d0; d >= d0 - 60.0f && !placed; d -= 30.0f )
			{
				const Vector c = bot->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * d;
				const Vector side( -sinf( r ), cosf( r ), 0 );
				if( Floor( c + side * 50.0f, target, oa ) && Floor( c - side * 50.0f, other, ob ) && !Blocked( bot->GetGunPosition(), oa + Vector( 0, 0, 20 ), bot->edict()) && !Blocked( bot->GetGunPosition(), ob + Vector( 0, 0, 20 ), bot->edict()))
					placed = true;
			}
		}
		if( placed )
		{
			CBasePlayer *pair[2] = { target, other };
			const Vector at[2] = { oa, ob };
			for( int i = 0; i < 2; i++ )
			{
				UTIL_SetOrigin( pair[i], at[i] );
				pair[i]->pev->velocity = g_vecZero;
				pair[i]->pev->health = pair[i]->pev->max_health = 9999.0f;
				pair[i]->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
				if( shields )
				{
					for( CBasePlayerItem *it = pair[i]->m_rgpPlayerItems[0]; it; )		// the shield takes the Primary slot: the rolled primary goes first
					{
						CBasePlayerItem *next = it->m_pNext;
						if( strcmp( STRING( it->pev->classname ), "weapon_ballisticshield" ))
						{
							const int ai = it->PrimaryAmmoIndex();
							pair[i]->RemoveWeapon( it->iWeaponID());
							pair[i]->RemovePlayerItem( it );
							it->Kill();
							if( ai >= 0 )
								pair[i]->m_rgAmmo[ai] = 0;
						}
						it = next;
					}
					if( CTfBot *tb = tf_bot_manager::Find( pair[i]->entindex()))
						tb->SetDuck( true );		// a crouching holder shows no leg under the shield box: nothing for the gun to hit
					tf_vip_server::GrantScope grant;		// the test hands a bot the shield the way the VIP kit does
					const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByCode( "ballistic-shield" );
					if( we )
					{
						pair[i]->TF_GiveWeapon( *we );
						pair[i]->SelectItem( we->classname, tf_weapon_switch::How::Instant );
					}
					const Vector toBot = bot->pev->origin - at[i];
					const float yawB = atan2f( toBot.y, toBot.x ) * 180.0f / 3.14159265f;
					if( CTfBot *tb = tf_bot_manager::Find( pair[i]->entindex()))
						tb->SetView( yawB );
					pair[i]->pev->angles = Vector( 0, yawB, 0 );
					pair[i]->pev->v_angle = pair[i]->pev->angles;
					pair[i]->pev->fixangle = 1;
				}
				if( CTfBot *tb = tf_bot_manager::Find( pair[i]->entindex()))
				{
					tb->SetPaused( true );
					tb->ClearKnowledge();
				}
			}
		}
		g_thrownBase[idx] = b->ThrownTotal();
		g_fragStart = nFrag;
		b->SetPaused( false );
		b->SetStand( true );
		g_groupA = target ? target->entindex() : 0;
		g_groupB = other ? other->entindex() : 0;
		Line( shields ? "groupshield" : "group", placed, "two enemies %.0f u apart in plain view%s", placed ? ( oa - ob ).Length() : 0.0f, shields ? ", each behind a ballistic shield facing the bot" : "" );
		return;
	}
	if( !strcmp( stage, "groupcheck" ))
	{
		const bool threw = b->ThrownTotal() > g_thrownBase[idx];
		const bool inHand = b->Throwing() && b->ThrowNow().why == Opportunity::Group;
		const int tgt = b->TestTargetEnt();
		Line( "groupcheck", !threw && !inHand && ( tgt == g_groupA || tgt == g_groupB ), "thrown=%d active=%d target=%d pair=%d,%d (shot, not grenaded)", b->ThrownTotal() - g_thrownBase[idx], b->Throwing() ? 1 : 0, tgt, g_groupA, g_groupB );
		return;
	}
	if( !strcmp( stage, "groupshieldcheck" ))
	{
		const bool threw = b->ThrownTotal() > g_thrownBase[idx];
		const bool inHand = b->Throwing();
		CBasePlayer *pa = (CBasePlayer *)UTIL_PlayerByIndex( g_groupA ), *pb = (CBasePlayer *)UTIL_PlayerByIndex( g_groupB );
		Line( "groupshieldcheck", threw || inHand, "thrown=%d active=%d why=%s holders-ducking=%d,%d", b->ThrownTotal() - g_thrownBase[idx], b->Throwing() ? 1 : 0, OpportunityName( b->ThrowNow().why ), ( pa && ( pa->pev->flags & FL_DUCKING )) ? 1 : 0, ( pb && ( pb->pev->flags & FL_DUCKING )) ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "abortcheck" ))
	{
		Line( "abortcheck", b->ThrownTotal() == g_thrownBase[idx] && !b->Throwing() && nFrag == g_fragStart && nFlash == g_flashStart, "thrown=%d active=%d m61=%d flashbang=%d (was %d+%d)", b->ThrownTotal() - g_thrownBase[idx], b->Throwing() ? 1 : 0, nFrag, nFlash, g_fragStart, g_flashStart );
		return;
	}
	if( !strcmp( stage, "routeknown" ))
	{
		const float ahead = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 450.0f;
		const bool ok = b->TestNoteEnemyAheadOnRoute( ahead );
		Line( "routeknown", ok, "ahead=%.0f task=%s role=%s", ahead, b->TaskName(), b->RoleLogName());
		return;
	}
	if( !strcmp( stage, "reset" ))
	{
		// every bot is a normal target again (the test placements hid them), unpaused, walking
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !( o->pev->flags & FL_FAKECLIENT ))
				continue;
			o->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
			if( CTfBot *ob = tf_bot_manager::Find( i ))
			{
				ob->SetPaused( false );
				ob->SetStand( false );
			}
		}
		Line( "reset", true, "every bot is a target again" );
		return;
	}
	if( !strcmp( stage, "quiet" ))
	{
		// nothing was thrown since the placement (the unsafe case: the frag landing was refused)
		Line( "quiet", b->ThrownTotal() == g_thrownBase[idx] && !b->Throwing(), "thrown=%d active=%d", b->ThrownTotal() - g_thrownBase[idx], b->Throwing() ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "twin" ))
	{
		// a second bot (the argument) beside this one, the same view, the same knowledge task: the spam case
		CBasePlayer *tw = target;
		CTfBot *tb = tw ? tf_bot_manager::Find( tw->entindex()) : nullptr;
		if( !tb )
			return;
		Vector org;
		Vector side = g_targetPos - bot->pev->origin;		// 40 u to the side of the throw (never in its way)
		side = Vector( -side.y, side.x, 0 );
		side = side.Length() > 1.0f ? side * ( 40.0f / side.Length()) : Vector( 0, 40, 0 );
		const bool placed = Floor( bot->pev->origin + side, tw, org );
		if( placed )
		{
			UTIL_SetOrigin( tw, org );
			tw->pev->velocity = g_vecZero;
			tb->SetView( b->ViewYaw());
			tb->SetPaused( false );
			tb->SetStand( true );
			tw->pev->health = tw->pev->max_health;
			tb->ClearKnowledge();
			g_thrownBase[tw->entindex()] = tb->ThrownTotal();
			// the same kit (the M61 only, so both want the same grenade) and the same report as the thrower
			for( int s = 0; s < MAX_ITEM_TYPES; s++ )
				for( CBasePlayerItem *it = tw->m_rgpPlayerItems[s]; it; it = it->m_pNext )
					if( !strcmp( STRING( it->pev->classname ), "weapon_flashbang" ))
					{
						const int ai = it->PrimaryAmmoIndex();
						tw->RemoveWeapon( it->iWeaponID());
						tw->RemovePlayerItem( it );
						it->Kill();
						if( ai >= 0 )
							tw->m_rgAmmo[ai] = 0;
						goto stripped;
					}
stripped:
			const Vec3 p = { g_targetPos.x, g_targetPos.y, g_targetPos.z };
			tb->Mem().Note( -1, KnowSource::Team, p, now );
		}
		Line( "twin", placed, "bot %d beside bot %d", tw->entindex(), idx );
		return;
	}
	if( !strcmp( stage, "spamcheck" ))
	{
		CBasePlayer *tw = target;
		CTfBot *tb = tw ? tf_bot_manager::Find( tw->entindex()) : nullptr;
		if( !tb )
			return;
		const int a = b->ThrownTotal() - g_thrownBase[idx], c = tb->ThrownTotal() - g_thrownBase[tw->entindex()];
		Line( "spamcheck", a + c == 1, "bot %d thrown=%d bot %d thrown=%d total=%d (one throw per spot per 4 s)", idx, a, tw->entindex(), c, a + c );
		return;
	}
	if( !strcmp( stage, "friend" ))
	{
		// a teammate of the thrower beside the target: the frag landing that was valid must be refused
		if( !target )
			return;
		const char *why = "";
		Vector land;
		const bool before = b->FragLandingFor( bot, target->pev->origin, land, why );
		CBasePlayer *mate = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && !mate; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( o && o != bot && o != target && o->IsPlayer() && o->IsAlive() && !tf_bot_perception::IsHostile( bot, o ))
				mate = o;
		}
		bool placed = false;
		for( int k = 0; k < 8 && mate && !placed; k++ )
		{
			const float r = k * 45.0f * 3.14159265f / 180.0f;
			Vector org;
			if( Floor( target->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * 40.0f, mate, org ))
			{
				UTIL_SetOrigin( mate, org );
				mate->pev->velocity = g_vecZero;
				placed = true;
			}
		}
		const char *why2 = "";
		const bool after = b->FragLandingFor( bot, target->pev->origin, land, why2 );
		Line( "friend", before && placed && !after, "mate=%d before=%d after=%d (%s)", mate ? mate->entindex() : 0, before ? 1 : 0, after ? 1 : 0, why2[0] ? why2 : "ok" );
		return;
	}
	if( !strcmp( stage, "total" ))
	{
		Line( "total", true, "thrown=%d m61=%d flashbang=%d task=%s", b->ThrownTotal(), nFrag, nFlash, b->TaskName());
		return;
	}
	ALERT( at_console, "tf_test_botgrenade: unknown stage %s\n", stage );
}
}

void TF_Bot_RegisterGrenadeTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botgrenade", Cmd_TestBotGrenade_f );
}
#endif // TF_DEV_TESTS
