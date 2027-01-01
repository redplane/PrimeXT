/*
tf_bot_ghost_rebel_test.cpp - Tactical Force P15cf.10: the live checks of the Rebel bots that play as ghosts (test build only)
tf_test_ghostrebel <rebel bot#> <sf#> <stage> [args] in a Ghost match (tf_mode ghost, a de_ / as_ / cs_ map with a .pwf); every result a line "TFGHOSTREBELTEST stage=<s> ... ok|FAIL" and a summary line.
The Rebel bot is the one under test (it plays freely, health 1000, god mode off); the Special Force player (a bot, paused, only a knife, standing at its yaw) is the dummy.
  setup <m> <front|back|side>   the dummy stands m metres from the Rebel bot on a clear line and looks at it (front), away from it (back) or across (side); the other bots wait 90 m away; the
                                tracker (the Rebel's top speed, whether it ever stood still, the dummy's health) restarts. The first seconds of a round are the freeze time: wait for them first.
  pair <sf2#>                   a second Special Force bot stands 3.8 m beside the dummy looking the same way (the charge then plans a flash first)
  goal <m>                      the Rebel bot is sent to a roam goal about m metres away (it keeps walking, so its speed can be read)
  hurt <health>                 the dummy hits the Rebel bot through the real TakeDamage (the hit note) and its health is set to <health>
  evict                         the dummy is moved 90 m away (no more sight, no more noise)
  look <front|back|side>        the dummy turns to face the Rebel bot, away from it or across
  check walk | run              the Rebel's top speed since setup is <= 75 u/s (the walk 68.75: silent below the run threshold 75) / >= 150 u/s (run)
  check charge | nocharge       a safe attack began (ghost-attack) and the dummy was struck / no attack began and the dummy is untouched
  check flash                   a flashbang was thrown for the charge (ghost-flash)
  trait <rusher|normal|careful> (P15cj.1) the Rebel bot's personality (aggressive / neutral / defensive)
  flash <0|1>                   (P15cj.1) gives the Rebel bot its one flashbang / takes it away
  check flashfirst | noblind    (P15cj.1) the flashbang was thrown before the charge began / the Rebel bot was never blind
  burst <m>                     (P15cl.4) a real flashbang bursts (CPlayerGrenade::Detonate, so TF_FlashBlast runs) m metres from where the Rebel bot LAST KNEW the dummy's eye, toward the Rebel bot
  check flashguess yes|no       (P15cl.4) the Rebel bot made a guess of the dummy being blind (ghost-flashguess, left > 0) / made none since setup
  check flashcharge             (P15cl.4) a charge with why=flash-guess began and the top speed was >= 200 u/s
  check noreal                  (P15cl.4) a guess was made although the dummy was NOT really blinded (it stood beyond the burst radius: evict it, then burst at the remembered place)
  group <rebel2#> seen|unseen|flash|away   (P15cl.5) a second Rebel bot stands 2.5 m beside the first (one ghost group): seen = it looks the same way and knows the dummy, unseen = it has never seen him, flash = both hold a flashbang
  check groupformed             (P15cl.5) both Rebel bots are in the same group (TFGHOST group)
  check groupguess              (P15cl.5) the second bot guesses the dummy blind (shared from the first) although it never saw him
  check groupcharge             (P15cl.5) the second bot charged with why=group-flash within 0.6 s of the burst
  check onegroupflash           (P15cl.5) of the two bots only one threw a flashbang and the other skipped (group-flash-busy)
  check still                   the Rebel bot stood still at some moment since setup (IsStill)
  check flee                    a flee began (the spot, its path above 15 m)
  check spot                    the Rebel bot reached the spot (still), the spot is not visible from the dummy's eye and its path was above 15 m
  check fleerun                 (P15cf.11) while fleeing (flee state 1) the top speed was >= 200 u/s (the ghost run is 250) and the walk cap was never on
  check resume                  the flee ended 10 s after the last sighting (+-1.5 s)
  check lowflee2                (P15cl.6) a wounded Rebel bot (hurt) with ONE teammate (group of 2) and 2 known Special Force dummies (pair): both bots fled, the mate by the group order (ghost-flee why=group-order), within 0.6 s of each other
  check lowpush                 (P15cl.6) a wounded Rebel bot with one teammate and ONE known dummy: it pushed (ghost-attack why=low-health-push, no flee), the mate got the order and charged too
  check revenge | revenge2      (P15cl.6) after the flee and the 10 s quiet the wounded bot (revenge2: the mate too) took a revenge goal (ghost-resume goal=revenge) within 2 m of a dummy (the remembered position)
  check rush                    the C4 carrier runs (the risky plant: tf_dev_round_time 30 first; every Rebel bot is asked, the arguments are not used)
  cam [back] [up] [side] | cam off  the host (slot 1, noclip) follows the Rebel bot from behind, looking between it and the dummy (screenshots)
  shield <none|hand|back>       (P15cu.6) the dummy takes the ballistic shield (hand: in hand; back: knife in hand, the shield on the back)
  check side <none|hand|back>   (P15cu.6) the first knife swing of the Rebel bot came from the side the rules give the dummy's carry (none: behind; hand: never the front 45 degrees; back: never behind)
  check wait | nowait           (P15cu.6) the bot waited (ghost-wait with 2 or more watchers) and never started an attack / it started with the second watcher gone
                                (P15cu.9) for nowait the evidence cfg sends `look back` to the target after the two `away` commands: a target who keeps staring at the bot freezes it in his view, and outside the 3 m freeze guard it may stand for good (started=1 charges=0)
  check sneak                   (P15cu.6) the bot's speed in the last 10 m, outside the last 96 u, never above 75 u/s
  check flank                   (P15cu.6) a flashbang was thrown at the held dummy and the follow-up swing came 60 degrees or more off his facing
  check freeze                  (P15cu.6) no stand within 3 m of the facing dummy for more than 2.3 s without a swing or a flee
  ambush <m>                    (P15cu.6) the Rebel bot must be holding its ambush spot (tf_dev_ghost_nomission 1, arrived): the dummy is placed m metres from it on a clear line, looking away (a passer)
  ambushmove <m>                (P15cu.6b) like ambush, but the passer starts m metres away and WALKS (147.5 u/s, looking along his way) on a line that passes the ambusher at 4 m: the ambusher must run to where he will be (intercept)
  check ambushhit               (P15cu.6) the Rebel bot struck the passer from its spot (ghost-ambush-hit) and hurt him
  hostage <last|held|escort>    (P15cu.6b) cs_ map in a Ghost match: the dummy (frozen) leads the first hostage 9 m from the Rebel bot on a clear line (last: every other hostage is killed first; held: nobody leads it;
                                escort: another hostage lives, so the leader is the target and the hostage is not hit)
  check hostage hit | safe      (P15cu.6b) the led (last) hostage was hunted and killed by the Rebel bot's knife / a held hostage lost no health / nohunt: the hostage was never hunted and the leader was struck
  status                        prints the state
Summary: "TFGHOSTREBELTEST summary pass=<n> fail=<n>" after every check.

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
#include "gamerules/tf_match_mode.h"
#include "tf_ghost_server.h"
#include "tf_teams.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_ghost_server.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include "weapons/tf_grenade.h"
#include "weapons/flashbang.h"
#include "tf_player_grenade.h"
#include "tf_radar.h"
#include "tf_shield_server.h"
#include "tf_vip_server.h"
#include "tf_hostage_server.h"
#include "weapons/tf_speed.h"
#include "npc/npc_hostage.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

using namespace tf_bot;

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
int g_pass = 0, g_fail = 0;
struct Track { bool on = false; int rebel = 0, sf = 0; float maxSpeed = 0.0f, maxWalkSpeed = 0.0f, walkSecs = 0.0f, capOnSince = -1.0f, setupAt = 0.0f, sfHealth = 1000000.0f; bool stillSeen = false; int chargesBase = 0, fleesBase = 0, resumesBase = 0; float fleeSense = 0.0f;
	bool spotCaptured = false, spotVisible = true; float spotFlat = 0.0f, spotAt = 0.0f, spotSpeed = 0.0f; int spotNode = -1;
	int flashBase = 0; float flashAt = -1.0f, chargeAt = -1.0f; bool blindSeen = false;		// P15cj.1
	float atkTop = 0.0f, fleeTop = 0.0f; int fleeFrames = 0, fleeCapFrames = 0; int guessBase = 0, fcBase = 0; Vector burstAt = Vector( 0, 0, 0 ); bool burstDone = false; };		// P15cf.11: the top speed while g.flee == 1 and the frames of it with the walk cap on
Track g_t;
struct Cam { bool on = false; int host = 1, rebel = 0, sf = 0; float back = 130.0f, up = 50.0f, side = 40.0f; };
Cam g_cam;
// P15cl.5: the second Rebel bot of the group stages
struct Group2 { int reb2 = 0, chargeBase = 0, flashBase2 = 0, skipBase = 0; float burstAt = -100.0f, chargeAt = -100.0f; bool unseen = false, knewAtBurst = false; };
Group2 g_g2;
// P15cu.6: the samples of the sneak stages (reset by setup)
struct Sneak2 { int blockedBase = 0, startedBase = 0, chargeBase = 0, flankBase = 0; float sneakMax = 0.0f, offAtCharge = -999.0f, freezeSince = -1.0f, freezeLongest = 0.0f, flankOff = -1.0f; bool charged = false; int sideAtCharge = 0, carryAtCharge = 0, flankSeen = 0; };
Sneak2 g_s2;
struct HostTest { int ent = 0, huntBase = 0, ledAtSwingsBad = 0, huntsMax = 0, hitsMax = 0; float hp0 = 100.0f, setupAt = 0.0f, minHp = 100.0f; };
HostTest g_hostTest;
struct Mover { bool on = false; int sf = 0; Vector dir = Vector( 0, 0, 0 ); float until = 0.0f, placedAt = 0.0f; };
Mover g_mover;
// P15cl.6: the counters of both bots at the moment the group is placed (the low-health checks count from there), and the second dummy of the pair stage
struct Low2 { int sf2 = 0, lowFlee1 = 0, lowPush1 = 0, grpFlee2 = 0, grpPush2 = 0, flee2 = 0, charge1 = 0, charge2 = 0, rev1 = 0, rev2 = 0; };
Low2 g_low;

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFGHOSTREBELTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
	ALERT( at_console, "TFGHOSTREBELTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}

bool FloorSpot( const Vector &spot, CBasePlayer *who, Vector &org )
{
	TraceResult tr;
	UTIL_TraceLine( spot + Vector( 0, 0, 40 ), spot - Vector( 0, 0, 120 ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction >= 1.0f || tr.fStartSolid )
		return false;
	org = Vector( spot.x, spot.y, tr.vecEndPos.z + 36.0f + 1.0f );
	UTIL_TraceHull( org, org, ignore_monsters, human_hull, who->edict(), &tr );
	return !( tr.fStartSolid || tr.fAllSolid );
}

// a floor spot dist u from the Rebel with a clear line from its eye to the dummy's body
bool FindSpot( CBasePlayer *reb, CBasePlayer *sf, float dist, Vector &org, float &yaw )
{
	const Vector eye = reb->pev->origin + reb->pev->view_ofs;
	for( int k = 0; k < 72; k++ )
	{
		const float r = k * 5.0f / kRad2Deg;
		Vector o;
		if( !FloorSpot( reb->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, sf, o ))
			continue;
		bool clear = true;
		const float zs[3] = { 28.0f, 0.0f, -30.0f };
		for( int z = 0; z < 3 && clear; z++ )
		{
			TraceResult tr;
			UTIL_TraceLine( eye, o + Vector( 0, 0, zs[z] ), ignore_monsters, reb->edict(), &tr );
			clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		org = o;
		yaw = r * kRad2Deg;
		return true;
	}
	return false;
}

void Face( CBasePlayer *sf, CTfBot *sb, float yaw )
{
	sb->SetView( yaw );
	sf->pev->angles = Vector( 0, yaw, 0 );
	sf->pev->v_angle = sf->pev->angles;
	sf->pev->fixangle = 1;
}

float YawFromTo( const Vector &a, const Vector &b )
{
	return atan2f( b.y - a.y, b.x - a.x ) * kRad2Deg;
}

void Cmd_TestGhostRebel_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_test_ghostrebel <rebel bot#> <sf#> setup <m> <front|back|side> | goal <m> | hurt <health> | evict | look <front|back|side> | check <what> | status\n" );
		return;
	}
	CBasePlayer *reb = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	CBasePlayer *sf = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 2 )));
	CTfBot *rb = reb ? tf_bot_manager::Find( reb->entindex()) : nullptr;
	CTfBot *sb = sf ? tf_bot_manager::Find( sf->entindex()) : nullptr;
	const char *stage = CMD_ARGV( 3 );
	if( CMD_ARGC() >= 5 && !strcmp( stage, "check" ) && !strcmp( CMD_ARGV( 4 ), "rush" ))
	{
			// the carrier is whichever Rebel bot holds the C4: every Rebel bot is asked
			bool ok = false;
			char who[120] = "";
			for( int i = 1; i <= gpGlobals->maxClients; i++ )
			{
				CTfBot *ob = tf_bot_manager::Find( i );
				CBasePlayer *op = ob ? (CBasePlayer *)UTIL_PlayerByIndex( i ) : nullptr;
				if( !ob || !op || !op->IsAlive() || op->m_tfTeam != tf_teams::Team::Rebel )
					continue;
				const bool carrier = ob->MissionRole() == Role::Carry || ob->MissionRole() == Role::Rush;
				if( carrier && ob->RebelNow().rush && ob->MoveCapNow() == 0.0f )
					ok = true;
				snprintf( who + strlen( who ), sizeof( who ) - strlen( who ), " bot%d(role=%s rush=%d cap=%.1f)", i, ob->RoleLogName(), ob->RebelNow().rush ? 1 : 0, ob->MoveCapNow());
			}
			Line( "rush", ok, "carrier runs:%s", who );
			return;
	}
	if( !rb || !sb || !reb->IsAlive() || !sf->IsAlive() || reb == sf )
	{
		Line( "args", false, "no living Rebel bot %s or Special Force bot %s", CMD_ARGV( 1 ), CMD_ARGV( 2 ));
		return;
	}
	const float now = gpGlobals->time;
	const CTfBot::GhostRebel &g = rb->RebelNow();
	const float distM = ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter;
	if( !strcmp( stage, "setup" ) && CMD_ARGC() >= 6 )
	{
		const float dist = (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter;
		const char *where = CMD_ARGV( 5 );
		if( reb->m_tfTeam != tf_teams::Team::Rebel || sf->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( "setup", false, "teams rebel=%d sf=%d (the first must be a Rebel, the second a Special Force player)", (int)reb->m_tfTeam, (int)sf->m_tfTeam );
			return;
		}
		// P15cu.9: a stage is a few minutes of frame waits in an evidence cfg, and the first round of a map starts (2:30) before the cfg's mp_roundtime applies: the round clock ran out in the
		// middle of the slow sneaking approach of `check nowait` (TFROUND end why=target-saved), the restart wiped the dummies and the check read a fresh bot (started=0 charges=0).
		// Every stage now starts with 5 minutes on the clock.
		if( CMatchModeBase *rm = CMatchModeBase::Active())
			rm->DevSetClock( 300.0f );		// at once: SERVER_COMMAND would queue behind the rest of the evidence cfg and its frame waits
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( true );
			o->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		rb->ClearKnowledge();
		rb->TestRebelReset();
		rb->SetPaused( false );
		rb->SetStand( false );
		sb->ClearKnowledge();
		sf->RemoveAllItems( FALSE );		// no shield or gun: the dummy only stands (a shield would start the Rebel bot's shield tactics) and its health shows the knife
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		{
			sf->TF_GiveWeapon( *kn );
			sf->SelectItem( kn->classname, tf_weapon_switch::How::Instant );
		}
		sb->SetPaused( true );
		sb->SetStand( true );
		reb->pev->health = 1000.0f;
		reb->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		sf->pev->health = 1000000.0f;		// P15cj.1: far above the repeated strikes, so the dummy survives and the next stage can use it
		sf->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );		// the knife must hurt it: its health shows the strike
		Vector org;
		float yaw = 0.0f;
		if( !FindSpot( reb, sf, dist, org, yaw ))
		{
			Line( "setup", false, "no clear line of %.0f u from the Rebel bot's spot", dist );
			return;
		}
		UTIL_SetOrigin( sf, org );
		sf->pev->velocity = g_vecZero;
		rb->SetView( yaw );		// the Rebel bot looks at the dummy (a bot sees only what is in its view)
		reb->pev->angles = Vector( 0, yaw, 0 );
		reb->pev->v_angle = reb->pev->angles;
		reb->pev->fixangle = 1;
		reb->pev->velocity = g_vecZero;
		const float toReb = yaw + 180.0f;
		float face = toReb;
		if( !strcmp( where, "back" ))
			face = yaw;
		else if( !strcmp( where, "side" ))
			face = yaw + 90.0f;
		Face( sf, sb, face );
		// everybody else (the host included) goes 90 m away
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			Vector farSpot;
			for( int k = 0; k < 72; k++ )
				if( FloorSpot( reb->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( 90.0f * kUnitsPerMeter ), o, farSpot ))
				{
					UTIL_SetOrigin( o, farSpot );
					break;
				}
			o->pev->velocity = g_vecZero;
		}
		g_s2 = Sneak2();
		g_s2.blockedBase = g.approachesBlocked;
		g_s2.startedBase = g.approachesStarted;
		g_s2.chargeBase = g.chargesTotal;
		g_s2.flankBase = g.flankThrows;
		g_t = Track();
		g_t.on = true;
		g_t.rebel = reb->entindex();
		g_t.sf = sf->entindex();
		g_t.setupAt = now;
		g_t.chargesBase = g.chargesTotal;
		g_t.flashBase = g.flashesTotal;
		g_t.fleesBase = g.fleesTotal;
		g_t.guessBase = g.guessesTotal;
		g_t.fcBase = g.flashChargesTotal;
		g_t.resumesBase = g.resumesTotal;
		Line( "setup", true, "rebel=%d sf=%d dist=%.2fm where=%s sf-yaw=%.0f", reb->entindex(), sf->entindex(), ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter, where, face );
		return;
	}
	if( !strcmp( stage, "pair" ) && CMD_ARGC() >= 5 )
	{
		// a second Special Force dummy stands 150 u to the side of the first one, looking the same way (a charge on the first has another Special Force player within 20 m of him: a flash first, D10.7)
		CBasePlayer *sf2 = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 4 )));
		CTfBot *sb2 = sf2 ? tf_bot_manager::Find( sf2->entindex()) : nullptr;
		if( !sb2 || !sf2->IsAlive() || sf2 == sf || sf2 == reb || sf2->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( "pair", false, "no living Special Force bot %s", CMD_ARGV( 4 ));
			return;
		}
		UTIL_MakeVectors( sf->pev->v_angle );
		Vector org;
		bool placed = false;
		const bool toward = CMD_ARGC() >= 6 && !strcmp( CMD_ARGV( 5 ), "toward" );		// P15cu.6: it looks at the Rebel bot (it watches the way in)
		const int nthPair = g_low.sf2 != 0 && g_low.sf2 != sf2->entindex() ? 1 : 0;		// a second dummy of the group takes the other side
		const float offs[12] = { nthPair ? -150.0f : 150.0f, nthPair ? 150.0f : -150.0f, 110.0f, -110.0f, 200.0f, -200.0f, 70.0f, -70.0f, 250.0f, -250.0f, 300.0f, -300.0f };
		for( int k = 0; k < 12 && !placed; k++ )
		{
			// a spot beside him that the Rebel bot can also see (a clear line from its eye)
			TraceResult tr;
			if( !FloorSpot( sf->pev->origin + gpGlobals->v_right * offs[k] - Vector( 0, 0, 36 ), sf2, org ))
				continue;
			UTIL_TraceLine( reb->pev->origin + reb->pev->view_ofs, org + Vector( 0, 0, 28 ), ignore_monsters, reb->edict(), &tr );
			placed = tr.flFraction >= 1.0f;
		}
		for( int k = 0; k < 12 && !placed && toward; k++ )		// P15cu.6: no clear line to the Rebel bot's eye: any floor beside him (the dummy looks at the Rebel bot)
			placed = FloorSpot( sf->pev->origin + gpGlobals->v_right * offs[k] - Vector( 0, 0, 36 ), sf2, org );
		if( !placed )
		{
			Line( "pair", false, "no floor beside the dummy" );
			return;
		}
		sf2->RemoveAllItems( FALSE );
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		{
			sf2->TF_GiveWeapon( *kn );
			sf2->SelectItem( kn->classname, tf_weapon_switch::How::Instant );
		}
		UTIL_SetOrigin( sf2, org );
		sf2->pev->velocity = g_vecZero;
		sf2->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
		sb2->ClearKnowledge();
		sb2->SetPaused( true );
		sb2->SetStand( true );
		Face( sf2, sb2, toward ? YawFromTo( org, reb->pev->origin ) : sf->pev->v_angle.y );
		g_low.sf2 = sf2->entindex();
		Line( "pair", true, "second dummy %d is %.1f m from the first", sf2->entindex(), ( sf2->pev->origin - sf->pev->origin ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "trait" ) && CMD_ARGC() >= 5 )
	{
		const char *t = CMD_ARGV( 4 );
		const bool ok = !_stricmp( t, "rusher" ) || !_stricmp( t, "normal" ) || !_stricmp( t, "careful" );
		if( ok )
			rb->TestSetPersonality( !_stricmp( t, "rusher" ) ? Personality::Rusher : ( !_stricmp( t, "careful" ) ? Personality::Careful : Personality::Normal ));
		Line( "trait", ok && rb->Personality() == ( !_stricmp( t, "rusher" ) ? Personality::Rusher : ( !_stricmp( t, "careful" ) ? Personality::Careful : Personality::Normal )), "trait=%s", TraitName( rb->Personality()));
		return;
	}
	if( !strcmp( stage, "group" ) && CMD_ARGC() >= 6 )
	{
		CBasePlayer *r2 = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 4 )));
		CTfBot *rb2 = r2 ? tf_bot_manager::Find( r2->entindex()) : nullptr;
		if( !rb2 || !r2->IsAlive() || r2 == reb || r2 == sf || r2->m_tfTeam != tf_teams::Team::Rebel )
		{
			Line( "group", false, "no living second Rebel bot %s", CMD_ARGV( 4 ));
			return;
		}
		const char *how = CMD_ARGV( 5 );
		if( !strcmp( how, "away" ))
		{
			// the second bot goes 90 m away: the first one is a lone ghost again (the host stays out of the 8 m too: use evict of the camera)
			Vector farSpot;
			bool moved = false;
			const float radii[4] = { 90.0f, 60.0f, 40.0f, 25.0f };
			for( int ri = 0; ri < 4 && !moved; ri++ )
				for( int k = 0; k < 72 && !moved; k++ )
					if( FloorSpot( reb->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( radii[ri] * kUnitsPerMeter ), r2, farSpot ))
					{
						UTIL_SetOrigin( r2, farSpot );
						moved = true;
					}
			r2->pev->velocity = g_vecZero;
			g_g2 = Group2();
			g_g2.reb2 = r2->entindex();
			Line( "group", moved, "rebel2=%d away %.1fm", r2->entindex(), ( r2->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter );
			return;
		}
		UTIL_MakeVectors( reb->pev->v_angle );
		Vector org;
		bool placed = false;
		const float offs[8] = { 100.0f, -100.0f, 80.0f, -80.0f, 60.0f, -60.0f, 130.0f, -130.0f };
		for( int k = 0; k < 8 && !placed; k++ )
			placed = FloorSpot( reb->pev->origin + gpGlobals->v_right * offs[k] - Vector( 0, 0, 36 ), r2, org );
		if( !placed )
		{
			Line( "group", false, "no floor beside the Rebel bot" );
			return;
		}
		rb2->TestRebelReset();
		rb2->SetPaused( false );
		rb2->SetStand( false );
		r2->pev->health = 1000.0f;
		r2->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		UTIL_SetOrigin( r2, org );
		r2->pev->velocity = g_vecZero;
		rb2->ClearKnowledge();
		const bool unseen = !strcmp( how, "unseen" );
		const float yaw = unseen ? reb->pev->v_angle.y + 180.0f : reb->pev->v_angle.y;
		rb2->SetView( yaw );
		r2->pev->angles = Vector( 0, yaw, 0 );
		r2->pev->v_angle = r2->pev->angles;
		r2->pev->fixangle = 1;
		if( !strcmp( how, "flash" ))
		{
			rb->GiveRoundGrenades( reb, "test" );
			rb2->GiveRoundGrenades( r2, "test" );
		}
		g_g2 = Group2();
		g_g2.reb2 = r2->entindex();
		g_g2.unseen = unseen;
		g_g2.chargeBase = rb2->RebelNow().groupCharges;
		g_g2.flashBase2 = rb2->RebelNow().flashesTotal;
		g_g2.skipBase = g.groupFlashSkips + rb2->RebelNow().groupFlashSkips;
		tf_ghost_bot::RefreshGroups();
		g_t.flashBase = g.flashesTotal;
		{
			const int sf2keep = g_low.sf2;
			g_low = Low2();
			g_low.sf2 = sf2keep;
			g_low.lowFlee1 = g.lowFlees;
			g_low.lowPush1 = g.lowPushes;
			g_low.grpFlee2 = rb2->RebelNow().groupFlees;
			g_low.grpPush2 = rb2->RebelNow().groupPushes;
			g_low.flee2 = rb2->RebelNow().fleesTotal;
			g_low.charge1 = g.chargesTotal;
			g_low.charge2 = rb2->RebelNow().chargesTotal;
			g_low.rev1 = g.revengeGoals;
			g_low.rev2 = rb2->RebelNow().revengeGoals;
		}
		Line( "group", true, "rebel2=%d how=%s dist-to-rebel=%.1fm", r2->entindex(), how, ( r2->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "flash" ) && CMD_ARGC() >= 5 )
	{
		const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
		const int fi = fd ? CBasePlayer::GetAmmoIndex( fd->ammoName ) : -1;
		if( atoi( CMD_ARGV( 4 )) != 0 )
			rb->GiveRoundGrenades( reb, "test" );
		else if( fi >= 0 )
			reb->m_rgAmmo[fi] = 0;
		Line( "flash-give", fi >= 0 && ( reb->m_rgAmmo[fi] > 0 ) == ( atoi( CMD_ARGV( 4 )) != 0 ), "flashbangs=%d", fi >= 0 ? reb->m_rgAmmo[fi] : -1 );
		return;
	}
	if( !strcmp( stage, "burst" ) && CMD_ARGC() >= 5 )
	{
		const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
		if( !fd )
		{
			Line( "burst", false, "no flashbang row" );
			return;
		}
		const tf_bot::Entry *e = rb->Mem().LastKnown( sf->entindex());
		const Vector known = e ? Vector( e->pos.x, e->pos.y, e->pos.z ) : sf->pev->origin;
		Vector toReb = reb->pev->origin - known;
		toReb.z = 0.0f;
		toReb = toReb.Length() > 1.0f ? toReb.Normalize() : Vector( 1, 0, 0 );
		const Vector centre = known + Vector( 0, 0, 17.0f ) + toReb * ( (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter );
		g_t.burstAt = centre;
		g_g2.burstAt = now;
		if( CTfBot *b2 = g_g2.reb2 > 0 ? tf_bot_manager::Find( g_g2.reb2 ) : nullptr )
			g_g2.knewAtBurst = b2->Mem().LastKnown( sf->entindex()) != nullptr;		// what the second bot knew when the flash went off
		g_t.burstDone = true;
		CPlayerGrenade *gr = CPlayerGrenade::Throw( NULL, *fd, centre, g_vecZero, 1.5f, "test" );
		gr->pev->movetype = MOVETYPE_NONE;
		gr->Detonate();
		Line( "burst", true, "at=(%.0f %.0f %.0f) known=%d sf-real-dist=%.1fm", centre.x, centre.y, centre.z, e ? 1 : 0, ( sf->pev->origin - centre ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "goal" ) && CMD_ARGC() >= 5 )
	{
		const float want = (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter;
		const tf_nav::Graph &gr = tf_nav_world::Graph();
		int best = -1;
		float bd = 1e9f;
		for( int i = 0; i < gr.Count(); i++ )
		{
			if( !gr.NodeAllowed( i, tf_bot_nav::kMask ))
				continue;
			const float d = ( tf_nav_world::ToVector( gr.At( i ).floor ) - reb->pev->origin ).Length();
			if( fabsf( d - want ) < bd )
			{
				bd = fabsf( d - want );
				best = i;
			}
		}
		Line( "goal", best >= 0 && rb->OrderGoto( best ), "node=%d", best );
		return;
	}
	if( !strcmp( stage, "hurt" ) && CMD_ARGC() >= 5 )
	{
		const float hp = (float)atof( CMD_ARGV( 4 ));
		reb->pev->flags &= ~FL_GODMODE;
		reb->TakeDamage( sf->pev, sf->pev, 1.0f, DMG_BULLET | DMG_NEVERGIB );
		reb->pev->health = hp;
		Line( "hurt", reb->pev->health == hp, "health=%.0f", reb->pev->health );
		return;
	}
	if( !strcmp( stage, "evict" ))
	{
		Vector org;
		bool ok = false;
		const float tries[4] = { 90.0f, 70.0f, 50.0f, 35.0f };
		for( int d = 0; d < 4 && !ok; d++ )
			for( int k = 0; k < 72 && !ok; k++ )
				ok = FloorSpot( reb->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( tries[d] * kUnitsPerMeter ), sf, org );
		if( ok )
			UTIL_SetOrigin( sf, org );
		Line( "evict", ok, "dummy now %.1fm away", ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter );
		return;
	}
	if( !strcmp( stage, "look" ) && CMD_ARGC() >= 5 )
	{
		const float toReb = YawFromTo( sf->pev->origin, reb->pev->origin );
		const char *where = CMD_ARGV( 4 );
		Face( sf, sb, !strcmp( where, "front" ) ? toReb : ( !strcmp( where, "back" ) ? toReb + 180.0f : toReb + 90.0f ));
		Line( "look", true, "dummy faces %s", where );
		return;
	}
	if( !strcmp( stage, "cam" ))
	{
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		if( CMD_ARGC() >= 5 && !strcmp( CMD_ARGV( 4 ), "off" ))
		{
			g_cam.on = false;
			Line( "cam", true, "off" );
			return;
		}
		if( !host || host == reb || host == sf )
		{
			Line( "cam", false, "no host" );
			return;
		}
		g_cam.on = true;
		g_cam.rebel = reb->entindex();
		g_cam.sf = sf->entindex();
		if( CMD_ARGC() >= 5 )
			g_cam.back = (float)atof( CMD_ARGV( 4 ));
		if( CMD_ARGC() >= 6 )
			g_cam.up = (float)atof( CMD_ARGV( 5 ));
		if( CMD_ARGC() >= 7 )
			g_cam.side = (float)atof( CMD_ARGV( 6 ));
		host->pev->movetype = MOVETYPE_NOCLIP;
		host->pev->solid = SOLID_NOT;
		host->pev->flags |= FL_GODMODE | FL_NOTARGET;
		Line( "cam", true, "host follows the Rebel bot %d (the dummy %d)", g_cam.rebel, g_cam.sf );
		return;
	}
	if( !strcmp( stage, "ambush" ) && CMD_ARGC() >= 5 )
	{
		if( !g.spotArrived || g.spotKind != 1 )
		{
			Line( "ambush", false, "the Rebel bot holds no ambush spot (kind=%d arrived=%d)", g.spotKind, g.spotArrived ? 1 : 0 );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( true );
			o->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		sb->ClearKnowledge();
		sf->RemoveAllItems( FALSE );
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		{
			sf->TF_GiveWeapon( *kn );
			sf->SelectItem( kn->classname, tf_weapon_switch::How::Instant );
		}
		sb->SetPaused( true );
		sb->SetStand( true );
		sf->pev->health = 1000000.0f;
		sf->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
		Vector org;
		float yaw = 0.0f;
		// the passer: a clear spot m metres from the ambusher; the ambusher turns to him (the passer walked into its view)
		if( !FindSpot( reb, sf, (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter, org, yaw ))
		{
			Line( "ambush", false, "no clear line of %s m from the ambush spot", CMD_ARGV( 4 ));
			return;
		}
		rb->SetView( yaw );
		UTIL_SetOrigin( sf, org );
		sf->pev->velocity = g_vecZero;
		Face( sf, sb, yaw );		// looking away from the Rebel bot: a passer who has not seen it
		g_s2 = Sneak2();
		g_s2.chargeBase = g.chargesTotal;
		g_s2.blockedBase = g.ambushHits;
		g_t = Track();
		g_t.on = true;
		g_t.rebel = reb->entindex();
		g_t.sf = sf->entindex();
		g_t.setupAt = now;
		g_t.sfHealth = sf->pev->health;
		Line( "ambush", true, "passer %d placed %.1f m from the ambusher at spot %d", sf->entindex(), ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter, g.spotNode );
		return;
	}
	if( !strcmp( stage, "ambushmove" ) && CMD_ARGC() >= 5 )
	{
		// asked again and again by the config (the ambusher leaves a spot after 45 s with no passer): it acts at the first ask while a spot is held, and ignores the asks after
		if( g_mover.placedAt > 0.0f && now - g_mover.placedAt < 120.0f )
			return;
		if( !g.spotArrived || g.spotKind != 1 )
		{
			ALERT( at_console, "TFGHOSTREBELTEST ambushmove waiting: no ambush spot held yet (kind=%d arrived=%d)\n", g.spotKind, g.spotArrived ? 1 : 0 );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( true );
			o->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		sb->ClearKnowledge();
		sf->RemoveAllItems( FALSE );
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		{
			sf->TF_GiveWeapon( *kn );
			sf->SelectItem( kn->classname, tf_weapon_switch::How::Instant );
		}
		sb->SetPaused( true );
		sb->SetStand( true );
		sf->pev->health = 1000000.0f;
		sf->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
		const float R = (float)atof( CMD_ARGV( 4 )) * kUnitsPerMeter;
		const Vector me = reb->pev->origin;
		const Vector eye = reb->pev->origin + reb->pev->view_ofs;
		bool placed = false;
		for( int k = 0; k < 144 && !placed; k++ )
		{
			const float th = ( k % 72 ) * 5.0f / kRad2Deg, side = k < 72 ? 1.0f : -1.0f;
			Vector s0;
			if( !FloorSpot( me + Vector( cosf( th ), sinf( th ), 0 ) * R, sf, s0 ))
				continue;
			const Vector pass = me + Vector( cosf( th + side * 1.5708f ), sinf( th + side * 1.5708f ), 0 ) * ( 4.0f * kUnitsPerMeter );
			Vector dir = pass - s0;
			dir.z = 0.0f;
			if( dir.Length() < 100.0f )
				continue;
			dir = dir * ( 1.0f / dir.Length());
			bool clear = true;
			const float zs[3] = { 28.0f, 0.0f, -30.0f };
			for( int z = 0; z < 3 && clear; z++ )
			{
				TraceResult tr;
				UTIL_TraceLine( eye, s0 + Vector( 0, 0, zs[z] ), ignore_monsters, reb->edict(), &tr );
				clear = tr.flFraction >= 1.0f;
			}
			for( int q = 1; q <= 8 && clear; q++ )
			{
				TraceResult tr;
				UTIL_TraceLine( s0 + Vector( 0, 0, 20 ), s0 + dir * ( (float)q * 60.0f ) + Vector( 0, 0, 20 ), ignore_monsters, sf->edict(), &tr );
				clear = tr.flFraction >= 1.0f;
			}
			if( !clear )
				continue;
			const float yawS = YawFromTo( me, s0 );
			rb->SetView( yawS );
			UTIL_SetOrigin( sf, s0 );
			const float cross = dir.x * ( me.y - s0.y ) - dir.y * ( me.x - s0.x );		// the ambusher is on his left (> 0) or right
			Face( sf, sb, atan2f( dir.y, dir.x ) * kRad2Deg + ( cross > 0.0f ? -80.0f : 80.0f ));		// he walks along his line looking 80 degrees away from the ambusher (the wall on his other side): it is outside his 50 degree view
			g_mover.on = true;
			g_mover.sf = sf->entindex();
			g_mover.dir = dir;
			g_mover.until = now + 6.0f;
			g_mover.placedAt = now;
			placed = true;
		}
		if( !placed )
		{
			Line( "ambushmove", false, "no clear walk line passing the ambusher at 4 m from %s m", CMD_ARGV( 4 ));
			return;
		}
		g_s2 = Sneak2();
		g_s2.chargeBase = g.chargesTotal;
		g_s2.blockedBase = g.ambushHits;
		g_t = Track();
		g_t.on = true;
		g_t.rebel = reb->entindex();
		g_t.sf = sf->entindex();
		g_t.setupAt = now;
		g_t.sfHealth = sf->pev->health;
		Line( "ambushmove", true, "passer %d starts %.1f m from the ambusher at spot %d and walks past it at 4 m", sf->entindex(), ( sf->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter, g.spotNode );
		return;
	}
	if( !strcmp( stage, "away" ) && CMD_ARGC() >= 5 )
	{
		// P15cu.6: a dummy of the group goes 90 m away (the group is gone)
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 4 )));
		bool moved = false;
		Vector farSpot;
		const float radii[4] = { 90.0f, 60.0f, 40.0f, 25.0f };
		for( int ri = 0; o && ri < 4 && !moved; ri++ )
			for( int k = 0; k < 72 && !moved; k++ )
				if( FloorSpot( reb->pev->origin + Vector( cosf( k * 5.0f / kRad2Deg ), sinf( k * 5.0f / kRad2Deg ), 0 ) * ( radii[ri] * kUnitsPerMeter ), o, farSpot ))
				{
					UTIL_SetOrigin( o, farSpot );
					moved = true;
				}
		if( o )
			o->pev->velocity = g_vecZero;
		Line( "away", moved, "player %s is far away (%.0f m)", CMD_ARGV( 4 ), o ? ( o->pev->origin - reb->pev->origin ).Length() / kUnitsPerMeter : 0.0f );
		return;
	}
	if( !strcmp( stage, "shield" ) && CMD_ARGC() >= 5 )
	{
		const char *how = CMD_ARGV( 4 );
		const tf_weapon_registry::WeaponEntry *sh = tf_weapon_registry::FindByCode( "ballistic-shield" ), *kn = tf_weapon_registry::FindByCode( "knife" );
		if( !strcmp( how, "none" ) || !sh || !kn )
		{
			Line( "shield", !strcmp( how, "none" ), "dummy carry=none" );
			return;
		}
		tf_vip_server::GrantScope grant;		// the test hands a Special Force bot the shield the way the VIP kit does
		sf->TF_GiveWeapon( *sh );
		sf->SelectItem( !strcmp( how, "hand" ) ? sh->classname : kn->classname, tf_weapon_switch::How::Instant );
		tf_shield::Box bx;
		int red = 0;
		tf_shield::Carry cr = tf_shield::Carry::None;
		const bool box = tf_shield_server::BoxFor( sf, bx, red, cr );
		Line( "shield", box, "dummy carry=%s box=%d tf-carry=%s has=%d", how, box ? 1 : 0, tf_shield::CarryName( cr ), sf->HasNamedPlayerItem( "weapon_ballisticshield" ) ? 1 : 0 );
		return;
	}
	if( !strcmp( stage, "hostage" ) && CMD_ARGC() >= 5 )
	{
		const char *how = CMD_ARGV( 4 );
		CBaseEntity *ents[tf_hostage_server::kMaxRecords];
		const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
		CNpcHostage *h = n > 0 ? dynamic_cast<CNpcHostage *>( ents[0] ) : nullptr;
		if( !h || reb->m_tfTeam != tf_teams::Team::Rebel || sf->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( "hostage", false, "needs a Rebel bot, a Special Force bot and a hostage (hostages=%d)", n );
			return;
		}
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !o || !o->IsPlayer() || !o->IsAlive() || o == reb || o == sf )
				continue;
			if( CTfBot *ob = tf_bot_manager::Find( i ))
				ob->SetPaused( true );
			o->pev->flags |= FL_NOTARGET | FL_GODMODE;
		}
		rb->ClearKnowledge();
		rb->TestRebelReset();
		rb->SetPaused( false );
		rb->SetStand( !strcmp( how, "far" ));		// P15cx.4: far = the ghost stands still, so the hostage stays out of its reach
		sb->ClearKnowledge();
		sb->SetPaused( true );
		sb->SetStand( true );
		sf->RemoveAllItems( FALSE );
		if( const tf_weapon_registry::WeaponEntry *kn = tf_weapon_registry::FindByCode( "knife" ))
		{
			sf->TF_GiveWeapon( *kn );
			sf->SelectItem( kn->classname, tf_weapon_switch::How::Instant );
		}
		reb->pev->health = 1000.0f;
		reb->pev->flags &= ~( FL_GODMODE | FL_NOTARGET );
		sf->pev->health = 1000000.0f;
		sf->pev->flags &= ~( FL_NOTARGET | FL_GODMODE );
		Vector org;
		float yaw = 0.0f;
		if( !FindSpot( reb, sf, 12.0f * kUnitsPerMeter, org, yaw ))
		{
			Line( "hostage", false, "no clear line of 12 m from the Rebel bot's spot" );
			return;
		}
		const Vector dir( cosf( yaw / kRad2Deg ), sinf( yaw / kRad2Deg ), 0.0f );
		if( !strcmp( how, "last" ))
			for( int i = 1; i < n; i++ )
				ents[i]->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
		const bool farHost = !strcmp( how, "far" ), sfNear = !strcmp( how, "sfnear" );		// P15cx.4: far = the hostage 12.5 m away (not near); sfnear = the Special Force dummy 2 m from the ghost (H157: it still goes for the hostage first)
		UTIL_SetOrigin( sf, sfNear ? reb->pev->origin + Vector( -dir.y, dir.x, 0.0f ) * ( 2.0f * kUnitsPerMeter ) : org );		// sfnear: 2 m to the side, not in the line of the swing
		sf->pev->velocity = g_vecZero;
		sf->pev->flags |= FL_FROZEN;
		sb->SetView( yaw );		// the dummy leads away from the Rebel bot: his back is to it
		sf->pev->angles = Vector( 0, yaw, 0 );
		sf->pev->v_angle = sf->pev->angles;
		sf->pev->fixangle = 1;
		UTIL_SetOrigin( h, ( farHost ? org + dir * ( 0.5f * kUnitsPerMeter ) : org - dir * ( 3.0f * kUnitsPerMeter )) + Vector( 0, 0, 2.0f ));
		h->pev->velocity = g_vecZero;
		h->pev->health = 100.0f;
		h->DevResetCall();
		if( strcmp( how, "held" ))
			h->SetLeader( sf );
		rb->SetView( yaw );
		reb->pev->angles = Vector( 0, yaw, 0 );
		reb->pev->v_angle = reb->pev->angles;
		reb->pev->fixangle = 1;
		reb->pev->velocity = g_vecZero;
		g_t = Track();
		g_t.on = true;
		g_t.rebel = reb->entindex();
		g_t.sf = sf->entindex();
		g_t.setupAt = now;
		g_hostTest.ent = h->entindex();
		g_hostTest.hp0 = h->pev->health;
		g_hostTest.setupAt = now;
		g_hostTest.huntBase = g.hostHunts;
		g_hostTest.ledAtSwingsBad = 0;
		g_hostTest.huntsMax = g_hostTest.hitsMax = 0;
		g_hostTest.minHp = h->pev->health;
		Line( "hostage", true, "%s: rebel=%d sf=%d hostage=%d control=%s dummy-yaw=%.0f hostages=%d", how, reb->entindex(), sf->entindex(), h->entindex(), tf_hostage_control::ControlName( h->ControlNow()), yaw, n );
		return;
	}
	if( !strcmp( stage, "status" ))
	{
		ALERT( at_console, "TFGHOSTREBELTEST status dist=%.2fm speed=%.1f max=%.1f cap=%.1f mode=%d why=%s flee=%d node=%d path=%.1fm charges=%d flees=%d resumes=%d still=%d known=%d nearest=%.1f inview=%d safe-atk=%d target=%d health=%.0f sf-health=%.0f task=%s\n",
			distM, sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y ), g_t.maxSpeed, rb->MoveCapNow(), g.mode, g.why, g.flee, g.fleeNode, g.fleePathU / kUnitsPerMeter,
			g.chargesTotal, g.fleesTotal, g.resumesTotal, tf_ghost_server::IsStill( reb ) ? 1 : 0, g.knownCount, g.nearestU > 1e8f ? -1.0f : g.nearestU / kUnitsPerMeter, g.inView ? 1 : 0, g.atkSafe ? 1 : 0, g.atkTarget, reb->pev->health, sf->pev->health, rb->TaskName());
		return;
	}
	if( !strcmp( stage, "check" ) && CMD_ARGC() >= 5 )
	{
		const char *what = CMD_ARGV( 4 );
		if( !strcmp( what, "side" ) && CMD_ARGC() >= 6 )
		{
			const char *carry = CMD_ARGV( 5 );
			const AttackSide s = (AttackSide)g_s2.sideAtCharge;
			const float off = g_s2.offAtCharge;
			bool ok = g_s2.charged;
			if( !strcmp( carry, "hand" ))
				ok = ok && fabsf( off ) >= 45.0f;
			else if( !strcmp( carry, "back" ))
				ok = ok && fabsf( off ) < 135.0f;
			else
				ok = ok && InSideArc( s, off );
			Line( "side", ok, "carry=%s first swing at %.0f degrees off his facing (side=%s, charged=%d) dummy-health=%.0f", carry, off, AttackSideName( s ), g_s2.charged ? 1 : 0, sf->pev->health );
			return;
		}
		if( !strcmp( what, "hostage" ) && CMD_ARGC() >= 6 )
		{
			CBaseEntity *he = g_hostTest.ent > 0 ? CBaseEntity::Instance( INDEXENT( g_hostTest.ent )) : nullptr;
			const float hp = he && he->IsAlive() ? he->pev->health : 0.0f;
			const float low = hp < g_hostTest.minHp ? hp : g_hostTest.minHp;
			const bool wantHit = !strcmp( CMD_ARGV( 5 ), "hit" );
			const bool hit = low < g_hostTest.hp0;
			const bool noHunt = !strcmp( CMD_ARGV( 5 ), "nohunt" );		// P15cx.4: with H157 a near hostage is hit even while the leader is the other target; nohunt now means a hostage out of reach (far)		// escort: the leader is the target, the hostage is never hunted (a swing at the leader may still touch a led hostage in the way)
			Line( "hostage-check", noHunt ? ( g_hostTest.huntsMax == 0 && sf->pev->health < g_t.sfHealth ) : ( wantHit ? ( hit && g_hostTest.huntsMax > 0 && g_hostTest.hitsMax > 0 ) : !hit ), "%s: hostage-health %.0f->%.0f hunts=%d knife-swings=%d control=%s", CMD_ARGV( 5 ), g_hostTest.hp0, low, g_hostTest.huntsMax, g_hostTest.hitsMax, he ? tf_hostage_control::ControlName( tf_hostage_server::ControlOf( he )) : "gone" );
			return;
		}
		if( !strcmp( what, "ambushhit" ))
		{
			Line( "ambushhit", g.ambushHits > g_s2.blockedBase && sf->pev->health < g_t.sfHealth, "ambush hits=%d dummy-health=%.0f->%.0f", g.ambushHits - g_s2.blockedBase, g_t.sfHealth, sf->pev->health );
			return;
		}
		if( !strcmp( what, "wait" ))
		{
			Line( "wait", g.approachesBlocked > g_s2.blockedBase && g.chargesTotal == g_s2.chargeBase, "blocked=%d started=%d charges=%d watchers=%d", g.approachesBlocked - g_s2.blockedBase, g.approachesStarted - g_s2.startedBase, g.chargesTotal - g_s2.chargeBase, g.watchersWay );
			return;
		}
		if( !strcmp( what, "nowait" ))
		{
			Line( "nowait", g.chargesTotal > g_s2.chargeBase, "started=%d charges=%d watchers=%d", g.approachesStarted - g_s2.startedBase, g.chargesTotal - g_s2.chargeBase, g.watchersWay );
			return;
		}
		if( !strcmp( what, "sneak" ))
		{
			Line( "sneak", g_s2.sneakMax > 5.0f && g_s2.sneakMax <= 75.0f, "top speed in the last 10 m outside the last 96 u = %.1f u/s (walk 68.75)", g_s2.sneakMax );
			return;
		}
		if( !strcmp( what, "flank" ))
		{
			Line( "flank", g.flankThrows > g_s2.flankBase && g_s2.flankOff >= 60.0f, "throws=%d entry-angle=%.0f", g.flankThrows - g_s2.flankBase, g_s2.flankOff );
			return;
		}
		if( !strcmp( what, "freeze" ))
		{
			Line( "freeze", g_s2.freezeLongest <= 2.3f, "longest stand within 3 m of the facing dummy without swing or flee = %.1f s, freezes=%d", g_s2.freezeLongest, g.freezes );
			return;
		}
		if( !strcmp( what, "walk" ))
		{
			Line( "walk", g_t.walkSecs > 1.0f && g_t.maxWalkSpeed > 20.0f && g_t.maxWalkSpeed <= 75.0f, "top-speed-while-walk-cap-on=%.1f u/s over %.1f s (walk 68.75, silent up to 75, and moving) nearest-sf=%.1fm", g_t.maxWalkSpeed, g_t.walkSecs, g.nearestU > 1e8f ? -1.0f : g.nearestU / kUnitsPerMeter );
			return;
		}
		if( !strcmp( what, "run" ))
		{
			Line( "run", g_t.maxSpeed >= 150.0f, "top-speed=%.1f u/s (>= 150) nearest-sf=%.1fm", g_t.maxSpeed, g.nearestU > 1e8f ? -1.0f : g.nearestU / kUnitsPerMeter );
			return;
		}
		{
			CBasePlayer *r2 = (CBasePlayer *)UTIL_PlayerByIndex( g_g2.reb2 );
			CTfBot *rb2 = r2 ? tf_bot_manager::Find( g_g2.reb2 ) : nullptr;
			if( !strcmp( what, "groupformed" ))
			{
				const int a = tf_ghost_bot::GroupOf( reb->entindex()), b2 = tf_ghost_bot::GroupOf( g_g2.reb2 );
				Line( "groupformed", rb2 && a >= 0 && a == b2 && tf_ghost_bot::GroupSize( a ) >= 2, "group=%d/%d size=%d", a, b2, a >= 0 ? tf_ghost_bot::GroupSize( a ) : 0 );
				return;
			}
			if( !strcmp( what, "groupguess" ))
			{
				const bool neverSaw = !g_g2.unseen || rb2->RebelNow().groupShared > 0;		// unseen: the guess came from the group
				const bool has = rb2 && rb2->RebelNow().blindGuessUntil[sf->entindex()] > 0.0f;
				Line( "groupguess", rb2 && has && neverSaw, "second bot guess=%d shared-from-the-group=%d (unseen setup=%d)", has ? 1 : 0, neverSaw ? 1 : 0, g_g2.unseen ? 1 : 0 );
				return;
			}
			if( !strcmp( what, "groupcharge" ))
			{
				const float dt = g_g2.chargeAt - g_g2.burstAt;
				Line( "groupcharge", rb2 && g_g2.chargeAt > 0.0f && rb2->RebelNow().groupCharges > g_g2.chargeBase && dt <= 0.6f, "second bot group charges=%d burst-to-charge=%.2f s", rb2 ? rb2->RebelNow().groupCharges - g_g2.chargeBase : -1, g_g2.chargeAt > 0.0f ? dt : -1.0f );
				return;
			}
			if( !strcmp( what, "onegroupflash" ))
			{
				const int thrown = ( g.flashesTotal - g_t.flashBase ) + ( rb2 ? rb2->RebelNow().flashesTotal - g_g2.flashBase2 : 0 );
				const int skips = g.groupFlashSkips + ( rb2 ? rb2->RebelNow().groupFlashSkips : 0 ) - g_g2.skipBase;
				Line( "onegroupflash", rb2 && thrown == 1 && skips >= 1, "thrown=%d skipped=%d", thrown, skips );
				return;
			}
		}
		if( !strcmp( what, "flashguess" ) && CMD_ARGC() >= 6 )
		{
			const bool want = atoi( CMD_ARGV( 5 )) != 0 || !strcmp( CMD_ARGV( 5 ), "yes" );
			const bool made = g.guessesTotal > g_t.guessBase && g.blindGuessUntil[sf->entindex()] > 0.0f;
			Line( "flashguess", made == want, "guesses=%d want=%s", g.guessesTotal - g_t.guessBase, want ? "yes" : "no" );
			return;
		}
		if( !strcmp( what, "flashcharge" ))
		{
			Line( "flashcharge", g.flashChargesTotal > g_t.fcBase && fmaxf( g_t.maxSpeed, g_t.atkTop ) >= 200.0f, "flash-guess charges=%d top-speed=%.1f", g.flashChargesTotal - g_t.fcBase, fmaxf( g_t.maxSpeed, g_t.atkTop ));
			return;
		}
		if( !strcmp( what, "noreal" ))
		{
			const float realD = ( sf->pev->origin - g_t.burstAt ).Length();
			Line( "noreal", g_t.burstDone && g.guessesTotal > g_t.guessBase && !tf_radar_server::IsFlashed( sf, now ) && realD > 15.0f * kUnitsPerMeter, "guess made, the dummy really stood %.1fm from the burst and is not flashed", realD / kUnitsPerMeter );
			return;
		}
		if( !strcmp( what, "charge" ))
		{
			Line( "charge", g.chargesTotal > g_t.chargesBase && sf->pev->health < g_t.sfHealth && fmaxf( g_t.maxSpeed, g_t.atkTop ) >= 150.0f, "attacks=%d dummy-health=%.0f->%.0f top-speed=%.1f", g.chargesTotal - g_t.chargesBase, g_t.sfHealth, sf->pev->health, fmaxf( g_t.maxSpeed, g_t.atkTop ));
			return;
		}
		if( !strcmp( what, "nocharge" ))
		{
			Line( "nocharge", g.chargesTotal == g_t.chargesBase && sf->pev->health >= g_t.sfHealth, "attacks=%d dummy-health=%.0f dist=%.2fm top-speed=%.1f", g.chargesTotal - g_t.chargesBase, sf->pev->health, distM, g_t.maxSpeed );
			return;
		}
		if( !strcmp( what, "flash" ))
		{
			Line( "flash", g.flashesTotal > g_t.flashBase, "flashes=%d charges=%d", g.flashesTotal - g_t.flashBase, g.chargesTotal - g_t.chargesBase );
			return;
		}
		if( !strcmp( what, "flashfirst" ))
		{
			Line( "flashfirst", g_t.flashAt >= 0.0f && ( g_t.chargeAt < 0.0f || g_t.flashAt <= g_t.chargeAt ), "flash-at=%.2f charge-at=%.2f (relative to setup)", g_t.flashAt < 0.0f ? -1.0f : g_t.flashAt - g_t.setupAt, g_t.chargeAt < 0.0f ? -1.0f : g_t.chargeAt - g_t.setupAt );
			return;
		}
		if( !strcmp( what, "noblind" ))
		{
			Line( "noblind", g.flashesTotal > g_t.flashBase && !g_t.blindSeen, "flashes=%d the Rebel bot was blind at some moment=%d", g.flashesTotal - g_t.flashBase, g_t.blindSeen ? 1 : 0 );
			return;
		}
		if( !strcmp( what, "still" ))
		{
			Line( "still", g_t.stillSeen, "stood-still=%d isghost=%d", g_t.stillSeen ? 1 : 0, tf_ghost_server::IsGhost( reb ) ? 1 : 0 );
			return;
		}
		if( !strcmp( what, "flee" ))
		{
			Line( "flee", g.fleesTotal > g_t.fleesBase && g.fleeNode >= 0 && g.fleePathU > 15.0f * kUnitsPerMeter, "flees=%d node=%d path=%.1fm health=%.0f", g.fleesTotal - g_t.fleesBase, g.fleeNode, g.fleePathU / kUnitsPerMeter, reb->pev->health );
			return;
		}
		if( !strcmp( what, "spot" ))
		{
			// captured by the per-frame tracker the moment the bot reached the spot (it waits there only until the quiet is over, the time it takes to get there varies with walking or running)
			Line( "spot", g_t.spotCaptured && !g_t.spotVisible && g_t.spotFlat < 56.0f && g_t.spotSpeed < 5.0f && g.fleePathU > 15.0f * kUnitsPerMeter, "reached=%d node=%d at-spot=%.0fu speed-1s-later=%.1f visible-from-dummy=%d path=%.1fm", g_t.spotCaptured ? 1 : 0, g_t.spotNode, g_t.spotFlat, g_t.spotSpeed, g_t.spotVisible ? 1 : 0, g.fleePathU / kUnitsPerMeter );
			return;
		}
		if( !strcmp( what, "fleerun" ))
		{
			Line( "fleerun", g_t.fleeFrames > 0 && g_t.fleeTop >= 200.0f && g_t.fleeCapFrames == 0, "flee-frames=%d top-speed-while-fleeing=%.1f u/s (>= 200) walk-capped-frames=%d (0)", g_t.fleeFrames, g_t.fleeTop, g_t.fleeCapFrames );
			return;
		}
		if( !strcmp( what, "resume" ))
		{
			Line( "resume", g.resumesTotal > g_t.resumesBase && g.flee == 0 && fabsf( g.lastQuiet - 10.0f ) < 1.5f, "resumes=%d quiet=%.1fs flee-state=%d", g.resumesTotal - g_t.resumesBase, g.lastQuiet, g.flee );
			return;
		}
		if( !strcmp( what, "lowflee2" ) || !strcmp( what, "lowpush" ) || !strcmp( what, "revenge" ) || !strcmp( what, "revenge2" ))
		{
			CTfBot *rb2 = tf_bot_manager::Find( g_g2.reb2 );
			if( !rb2 )
			{
				Line( what, false, "no second Rebel bot (run the group stage first)" );
				return;
			}
			const CTfBot::GhostRebel &h = rb2->RebelNow();
			if( !strcmp( what, "lowflee2" ))
			{
				const bool ok = g.lowFlees > g_low.lowFlee1 && g.fleesTotal > g_t.fleesBase && h.groupFlees > g_low.grpFlee2 && h.fleesTotal > g_low.flee2 && fabsf( h.lastFleeAt - g.lastFleeAt ) <= 0.6f;
				Line( "lowflee2", ok, "wounded: low-flees=%d flees=%d | mate: group-flees=%d flees=%d | flee-start-gap=%.2f s (<= 0.6)", g.lowFlees - g_low.lowFlee1, g.fleesTotal - g_t.fleesBase, h.groupFlees - g_low.grpFlee2, h.fleesTotal - g_low.flee2, fabsf( h.lastFleeAt - g.lastFleeAt ));
				return;
			}
			if( !strcmp( what, "lowpush" ))
			{
				const bool ok = g.lowPushes > g_low.lowPush1 && g.fleesTotal == g_t.fleesBase && h.groupPushes > g_low.grpPush2 && h.fleesTotal == g_low.flee2 && g.chargesTotal > g_low.charge1 && h.chargesTotal > g_low.charge2;
				Line( "lowpush", ok, "wounded: pushes=%d flees=%d charges=%d | mate: group-pushes=%d flees=%d charges=%d", g.lowPushes - g_low.lowPush1, g.fleesTotal - g_t.fleesBase, g.chargesTotal - g_low.charge1, h.groupPushes - g_low.grpPush2, h.fleesTotal - g_low.flee2, h.chargesTotal - g_low.charge2 );
				return;
			}
			CBasePlayer *s2 = g_low.sf2 > 0 ? (CBasePlayer *)UTIL_PlayerByIndex( g_low.sf2 ) : nullptr;
			const float d1a = ( g.revengeGoal - sf->pev->origin ).Length(), d1b = s2 ? ( g.revengeGoal - s2->pev->origin ).Length() : 1e9f;
			const float d2a = ( h.revengeGoal - sf->pev->origin ).Length(), d2b = s2 ? ( h.revengeGoal - s2->pev->origin ).Length() : 1e9f;
			const float m1 = fminf( d1a, d1b ) / kUnitsPerMeter, m2 = fminf( d2a, d2b ) / kUnitsPerMeter;
			const bool both = !strcmp( what, "revenge2" );		// revenge: the wounded bot only; revenge2: the mate too (a mate that still senses a Special Force player at its spot has not resumed yet)
			Line( what, g.revengeGoals > g_low.rev1 && m1 <= 2.0f && ( !both || ( h.revengeGoals > g_low.rev2 && m2 <= 2.0f )), "goals wounded=%d mate=%d | goal-to-nearest-dummy wounded=%.2f m mate=%.2f m (<= 2)", g.revengeGoals - g_low.rev1, h.revengeGoals - g_low.rev2, m1, m2 );
			return;
		}
	}
	ALERT( at_console, "tf_test_ghostrebel: unknown stage %s\n", stage );
}
}

// every frame (tf_bot_manager::Frame): the Rebel bot's top speed, whether it ever stood still, the dummy's health at setup
void TF_GhostRebel_TestFrame( void )
{
	if( g_cam.on )
	{
		CBasePlayer *host = (CBasePlayer *)UTIL_PlayerByIndex( g_cam.host );
		CBasePlayer *r = (CBasePlayer *)UTIL_PlayerByIndex( g_cam.rebel ), *f = (CBasePlayer *)UTIL_PlayerByIndex( g_cam.sf );
		if( host && r && f && r->IsAlive() && f->IsAlive())
		{
			Vector d = f->pev->origin - r->pev->origin;
			d.z = 0.0f;
			d = d.Length() > 1.0f ? d * ( 1.0f / d.Length()) : Vector( 1, 0, 0 );
			const Vector right( d.y, -d.x, 0.0f );
			const Vector at = r->pev->origin - d * g_cam.back + right * g_cam.side + Vector( 0, 0, g_cam.up );
			UTIL_SetOrigin( host, at );
			host->pev->velocity = g_vecZero;
			Vector ang;
			VEC_TO_ANGLES(( r->pev->origin + f->pev->origin ) * 0.5f - at, ang );
			host->pev->angles = Vector( -ang.x, ang.y, 0 );
			host->pev->v_angle = host->pev->angles;
			host->pev->fixangle = 1;
		}
	}
	if( g_g2.reb2 > 0 && g_g2.chargeAt < 0.0f )
		if( CTfBot *rb2 = tf_bot_manager::Find( g_g2.reb2 ))
			if( rb2->RebelNow().groupCharges > g_g2.chargeBase )
				g_g2.chargeAt = gpGlobals->time;
	if( g_mover.on )
	{
		CBasePlayer *mv = (CBasePlayer *)UTIL_PlayerByIndex( g_mover.sf );
		if( !mv || !mv->IsAlive() || gpGlobals->time >= g_mover.until )
			g_mover.on = false;
		else
		{
			const float spd = tf_speed::kBaseMaxSpeed;
			UTIL_SetOrigin( mv, mv->pev->origin + g_mover.dir * ( spd * gpGlobals->frametime ));
			mv->pev->velocity = g_mover.dir * spd;
		}
	}
	if( g_hostTest.ent > 0 && g_t.rebel > 0 )
		if( CTfBot *hb = tf_bot_manager::Find( g_t.rebel ))
		{
			const int hunts = hb->RebelNow().hostHunts, hits = hb->RebelNow().hostHits;
			g_hostTest.huntsMax = hunts > g_hostTest.huntsMax ? hunts : g_hostTest.huntsMax;
			g_hostTest.hitsMax = hits > g_hostTest.hitsMax ? hits : g_hostTest.hitsMax;
			if( CBaseEntity *he = CBaseEntity::Instance( INDEXENT( g_hostTest.ent )))
				if( he->IsAlive() && he->pev->health < g_hostTest.minHp )
					g_hostTest.minHp = he->pev->health;
		}
	if( g_t.on )
	{
		// P15cu.6: the samples of the sneak stages
		CBasePlayer *r = (CBasePlayer *)UTIL_PlayerByIndex( g_t.rebel ), *f = (CBasePlayer *)UTIL_PlayerByIndex( g_t.sf );
		CTfBot *rbs = r ? tf_bot_manager::Find( g_t.rebel ) : nullptr;
		if( rbs && f && r->IsAlive() && f->IsAlive())
		{
			const CTfBot::GhostRebel &gs = rbs->RebelNow();
			const float d = ( f->pev->origin - r->pev->origin ).Length();
			const float spd = sqrtf( r->pev->velocity.x * r->pev->velocity.x + r->pev->velocity.y * r->pev->velocity.y );
			if( gs.sneakApproach && d <= kSneakM * kUnitsPerMeter && d > kFinalDashU && !gs.atkSafe && gs.pace != SneakPace::Run && gs.atkTarget == g_t.sf && gs.step != GhostApproachStep::Flash && gpGlobals->time - g_t.setupAt > 1.0f )
				g_s2.sneakMax = fmaxf( g_s2.sneakMax, spd );
			if( gs.chargesTotal > g_s2.chargeBase && !g_s2.charged )
			{
				g_s2.charged = true;
				g_s2.offAtCharge = gs.offBot;
				g_s2.sideAtCharge = (int)gs.side;
			}
			if( gs.flankThrows > g_s2.flankBase )
			{
				g_s2.flankSeen = 1;
				if( gs.chargesTotal > g_s2.chargeBase )
					g_s2.flankOff = fmaxf( g_s2.flankOff, fabsf( gs.offBot ));
			}
			// the freeze guard: within 3 m of the facing dummy, not attacking, not fleeing
			const bool facing = d <= kFreezeM * kUnitsPerMeter && gs.inView && gs.flee == 0;
			if( facing && f->pev->health >= g_t.sfHealth && !gs.atkSafe )
			{
				if( g_s2.freezeSince < 0.0f )
					g_s2.freezeSince = gpGlobals->time;
				g_s2.freezeLongest = fmaxf( g_s2.freezeLongest, gpGlobals->time - g_s2.freezeSince );
			}
			else
				g_s2.freezeSince = -1.0f;
		}
	}
	if( !g_t.on )
		return;
	CBasePlayer *reb = (CBasePlayer *)UTIL_PlayerByIndex( g_t.rebel );
	if( !reb || !reb->IsAlive())
	{
		g_t.on = false;
		return;
	}
	if( CTfBot *rb = tf_bot_manager::Find( g_t.rebel ))
	{
		const CTfBot::GhostRebel &g = rb->RebelNow();
		{
			// P15cj.1: the flash before the charge; never blind (P15cu.3: the shield approach checks are gone)
			if( g.flashesTotal > g_t.flashBase && g_t.flashAt < 0.0f )
				g_t.flashAt = gpGlobals->time;
			if( g.chargesTotal > g_t.chargesBase && g_t.chargeAt < 0.0f )
				g_t.chargeAt = gpGlobals->time;
			if( rb->SightNow( gpGlobals->time ) != Sight::Clear )
				g_t.blindSeen = true;
		}
		if( g.atkSafe )
		{
			// P15cf.11: at 250 u/s a charge from 8 m is over within the first two seconds (the window of maxSpeed): its own top speed
			const float asp = sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y );
			if( asp > g_t.atkTop )
				g_t.atkTop = asp;
		}
		if( g.flee == 1 )
		{
			// P15cf.11 (D30): a fleeing bot is never walk-capped; its top speed on the way to the spot
			const float fsp = sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y );
			g_t.fleeFrames++;
			if( rb->MoveCapNow() > 0.0f )
				g_t.fleeCapFrames++;
			if( fsp > g_t.fleeTop )
				g_t.fleeTop = fsp;
		}
		if( g.flee == 2 && !g_t.spotCaptured && g.fleeNode >= 0 )
		{
			// the moment the bot waits at the spot: is the spot out of the dummy's sight, how near is the bot to it
			CBasePlayer *sf = (CBasePlayer *)UTIL_PlayerByIndex( g_t.sf );
			const Vector floor = tf_nav_world::ToVector( tf_nav_world::Graph().At( g.fleeNode ).floor );
			if( sf )
			{
				TraceResult tr;
				UTIL_TraceLine( sf->EyePosition(), floor + Vector( 0, 0, 36 ), ignore_monsters, nullptr, &tr );
				g_t.spotVisible = tr.flFraction >= 1.0f;
			}
			const Vector feet = reb->pev->origin + Vector( 0, 0, reb->pev->mins.z );
			g_t.spotFlat = sqrtf(( floor.x - feet.x ) * ( floor.x - feet.x ) + ( floor.y - feet.y ) * ( floor.y - feet.y ));
			g_t.spotNode = g.fleeNode;
			g_t.spotAt = gpGlobals->time;
			g_t.spotSpeed = 999.0f;
			g_t.spotCaptured = true;
		}
		if( g_t.spotCaptured && g_t.spotSpeed > 998.0f && gpGlobals->time - g_t.spotAt >= 1.0f )
			g_t.spotSpeed = sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y );
	}
	const float sp = sqrtf( reb->pev->velocity.x * reb->pev->velocity.x + reb->pev->velocity.y * reb->pev->velocity.y );
	if( gpGlobals->time - g_t.setupAt > 1.0f )
	{
		CTfBot *wb = tf_bot_manager::Find( g_t.rebel );
		if( !wb || wb->MoveCapNow() <= 0.0f )
			g_t.capOnSince = -1.0f;
		else
		{
			// the speed while the walk cap is on (a Special Force player known within 20 m or in a known view): the Rebel bot may run only when it is safe;
			// the first 0.7 s after the cap comes on are the braking from the run (friction)
			if( g_t.capOnSince < 0.0f )
				g_t.capOnSince = gpGlobals->time;
			if( gpGlobals->time - g_t.capOnSince > 0.7f )
			{
				g_t.walkSecs += gpGlobals->frametime;
				if( sp > g_t.maxWalkSpeed )
					g_t.maxWalkSpeed = sp;
			}
		}
	}
	if( sp > g_t.maxSpeed && gpGlobals->time - g_t.setupAt > 2.0f )		// the first two seconds are the teleport and the first look round (it runs until it has seen the dummy)
		g_t.maxSpeed = sp;
	if( gpGlobals->time - g_t.setupAt > 0.5f && tf_ghost_server::IsStill( reb ))
		g_t.stillSeen = true;
}

// tf_dev_ghost_sneak 0: the target and approach code of before P15cu.6 (the baseline of the evidence)
cvar_t tf_dev_ghost_sneak_cvar = { "tf_dev_ghost_sneak", "1", 0 };
// tf_dev_ghost_b 0: the hostage hunt, the back arc of a blind or busy target, the ambusher's intercept and the ambush routes to the bomb sites of before P15cu.6b (the baseline of the evidence)
cvar_t tf_dev_ghost_b_cvar = { "tf_dev_ghost_b", "1", 0 };
// tf_dev_ghost_nomission 1: the ghost bots treat the map as one with no mission (ambush spots and the lone-target rule), whatever the map has
cvar_t tf_dev_ghost_nomission_cvar = { "tf_dev_ghost_nomission", "0", 0 };

void TF_Bot_RegisterGhostRebelTest( void )
{
	CVAR_REGISTER( &tf_dev_ghost_sneak_cvar );
	CVAR_REGISTER( &tf_dev_ghost_nomission_cvar );
	CVAR_REGISTER( &tf_dev_ghost_b_cvar );
	g_engfuncs.pfnAddServerCommand( "tf_test_ghostrebel", Cmd_TestGhostRebel_f );
}
#endif // TF_DEV_TESTS
