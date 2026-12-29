/*
tf_bot_zombie_test.cpp - Tactical Force P15ci.5: the live checks of the human bots of a Zombie match (test build only)
tf_test_botzombie human <stage> [args], every result a line "TFBOTZTEST stage=<s> ... ok|FAIL" and a summary "TFBOTZTEST summary pass=<n> fail=<n>":
  status               one line per living human bot: group, role, trait, grouped, arrived, weapon kind, fire mode, back steps
  groups               (countdown, after the groups are built) every living human bot has a group of at most 4 (or the build found none), the spots are at least 6 m apart
  arrived              (end of the countdown) the share of groups whose members are all at the spot (the plan: 80 %)
  freeze               every zombie bot stands still (the back-away scene: no zombie reaches the bot)
  roles                (right after the countdown's end, P15ci.5c) every living human bot is a holder (no roll, no hunter yet); counted per trait
  highground           the map's high-ground spots (P15ci.5c): the best ranks listed; on cs_italy_cz the best is on the west balcony deck (ways in 0.5) and the moulding, barrel and railing are no spots
  onhigh               the bots of a "high" group are within 2.5 m of their assigned place (the group's, not where a late stop left them; read it after the countdown and the late walk)
  goto <bot> <node>    the bot holds that node from now on (a scene: walks there, arrives, holds; its role becomes holder)
  trait <bot> <aggressive|neutral|defensive>   sets the bot's trait for the scene (the drift base too)
  quiet <group>        prints the group's quiet time (seconds since its last zombie contact)
  hunter <bot> <0|1>   ok when the bot is (1) / is not (0) a hunter
  place <bot> <zombie> <metres>   puts the zombie that far in front of the bot on the floor, frozen (the zombie bot never walks), clears the bot's back-away count
  huddle <bot> <mate1> <mate2>    puts two living humans 1.5 m beside the bot: it is grouped (fire mode, back away)
  beside <player> <ref> <metres>  puts the player that far (along +y) from the reference player (the grenade guard scene)
  backaway <bot> <zombie>         ok when the bot stepped back (count > 0) and is now farther from the zombie than at the placement
  mode <bot>           ok when the weapon's fire mode is the one ZombieModeWant asks for (a bot with a gun that fights; grouped counted live)
  drift <bot>          counts two infected rounds on the bot (the infection path), applies the round-start drift: a neutral bot is defensive, any other trait unchanged
  infect <bot>         the first living zombie infects the bot now (the real Infect path; needs a Live round)

tf_test_botzombie zombie <stage> [args] (P15ci.6, the zombie bots):
  status               one line per living zombie bot: state, target, health, nearest human, sprints, flees, last stands
  phase [surprise|swarm]   the team phase and the counts; with an argument ok when it is that phase (and the rule agrees with the counts)
  force <-1|0|1>       the phase by hand (-1 the rules, 0 surprise, 1 swarm) for the live scenes
  hurt <bot> <percent> sets the zombie's health to that share of its start health
  state <bot> <name>   ok when the bot is in that state (roam stalk rush flee heal laststand)
  swarmrush            (P15cp.2) ok when the swarm has a target group and every zombie bot not fleeing, healing or in the last stand is in rush, each within 1.0 s of the pick
  pausecheck [<secs>|reset]   (P15cp.2) ok when no zombie bot with a reachable human moved under 60 u/s for more than <secs> (default 1.0), out of reach of every human; reset clears the counters
  backshot <bot> <human>       (P15cp.2) the human shoots the zombie bot (a bullet, 30 damage); backshotcheck <bot> <human>: ok when the bot did not turn or seek cover (no hit reaction), a human is recorded as its last hitter and it rushes or targets him
  healed <bot> <from>  ok when the bot's health is above <from> HP (the heal worked), and it stood still while healing
  surround <bot>       puts every living human 2.5 m around the zombie (frozen): every way out passes within 5 m of one
  frag <bot> <thrower> <metres>   a live frag of the thrower's, 3 s fuse, that far from the bot
  fragcheck <bot>      ok when the bot is outside the last frag's blast radius (or the frag is gone and the bot stepped out)
  hide <bot>           puts the zombie bot on the waypoint node farthest from every living human that none of them sees (a quiet place for a scene)
  freeze <bot>|unfreeze <bot>   a zombie bot stands still (it sees and fights, never walks) / walks again
  freezehumans         every human bot stands where it is (it sees, aims and fires, it never walks): a still scene
  stalkrun <bot>       (P15cp.2) ok when the bot stalked and its fastest step stayed a run (above 200 u/s; the old stalk walked at 68.75)
  highvalue <bot> <human>   (P15cp.5) ok when the bot took that human as a high-value target (target, held, rush)
  nohighvalue <bot>    ok when the bot holds no high-value target
  nokit <human>        removes his Primary-slot items (the "only a secondary weapon" human)
  lonescene <zombie> <human> <m> [blocked]   puts the human m metres from the zombie, in view (or behind a wall)
  lonegroup <zombie> <h1> <h2> <h3> <m>      puts three humans huddled m metres from the zombie, in view
  skill <bot>          ok when the bot's sprint ran or is running (sprints > 0)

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
#include "tf_zombie_server.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_zombie.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_nav.h"
#include "nav/tf_nav_world.h"
#include "tf_player_grenade.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_trigger_mode.h"
#include <string.h>
#include <math.h>
#include <stdarg.h>

namespace
{
int g_pass = 0, g_fail = 0;
float g_placeDist[33];

void Line( const char *stage, bool ok, const char *fmt, ... )
{
	char buf[400];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFBOTZTEST stage=%s %s %s\n", stage, buf, ok ? "ok" : "FAIL" );
	if( ok )
		g_pass++;
	else
		g_fail++;
	ALERT( at_console, "TFBOTZTEST summary pass=%d fail=%d\n", g_pass, g_fail );
}

CBasePlayer *PlayerAt( int i )
{
	CBaseEntity *e = UTIL_PlayerByIndex( i );
	return ( e && e->IsPlayer()) ? (CBasePlayer *)e : nullptr;
}

const char *KindOfActive( CBasePlayer *pl, tf_bot::WeaponKind &kind, int &mask, int &mode )
{
	kind = tf_bot::WeaponKind::Other;
	mask = mode = 0;
	CBasePlayerItem *it = pl->m_pActiveItem;
	const tf_weapon_registry::WeaponEntry *we = it ? tf_weapon_registry::FindById( it->iWeaponID()) : nullptr;
	if( !we )
		return "none";
	kind = tf_bot::KindOf( (int)we->weaponClass );
	CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
	const CBasePlayerGun *g = ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->AsGun() : nullptr;
	if( g )
	{
		mask = g->TriggerModeDef().supported;
		mode = (int)g->GetTriggerMode();
	}
	return tf_bot::KindName( kind );
}

void Status( void )
{
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
		if( !b || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
			continue;
		tf_bot::WeaponKind kind;
		int mask, mode;
		const char *kn = KindOfActive( p, kind, mask, mode );
		ALERT( at_console, "TFBOTZTEST status bot=%d group=%d role=%s trait=%s base=%s grouped=%d arrived=%d holddist=%.1fm weapon=%s mask=%d mode=%d back=%d infected=%d pos=%.0f,%.0f,%.0f ducking=%d\n", i, b->ZombieGroup(), tf_bot::HumanRoleName( b->ZombieRole()),
			tf_bot::ZombieTraitName( b->Personality()), tf_bot::ZombieTraitName( b->BasePersonality()), b->ZombieGrouped() ? 1 : 0, b->ZombieArrived() ? 1 : 0, b->ZombieHoldDistM( p ), kn, mask, mode, b->ZombieBackSteps(), b->ZombieInfectedRounds(), p->pev->origin.x, p->pev->origin.y, p->pev->origin.z, ( p->pev->flags & FL_DUCKING ) ? 1 : 0 );
	}
}

void Groups( void )
{
	namespace zs = tf_bot_zombie_server;
	int bots = 0, grouped = 0, over = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( !p || !p->IsAlive() || !tf_bot_manager::Find( i ) || !tf_zombie_server::IsHuman( p ))
			continue;
		bots++;
		if( zs::GroupOf( i ) >= 0 )
			grouped++;
	}
	float minSep = 1e9f;
	int spots = 0;
	for( int g = 0; g < zs::GroupCount(); g++ )
	{
		const zs::Group *G = zs::GroupById( g );
		if( G->n > 4 )
			over++;
		if( G->node < 0 )
			continue;
		spots++;
		for( int h = g + 1; h < zs::GroupCount(); h++ )
		{
			const zs::Group *H = zs::GroupById( h );
			if( H->node >= 0 )
				minSep = fminf( minSep, ( G->spot - H->spot ).Length() / tf_bot::kUnitsPerMeter );
		}
	}
	Line( "groups", bots > 0 && grouped == bots && over == 0 && ( spots < 2 || minSep >= tf_bot::kSpotSeparationM ), "bots=%d grouped=%d groups=%d spots=%d over4=%d min-spot-separation=%.1fm serial=%d", bots, grouped, zs::GroupCount(), spots, over, spots < 2 ? 0.0f : minSep, zs::RoundSerial());
}

void Arrived( void )
{
	namespace zs = tf_bot_zombie_server;
	int withSpot = 0, all = 0;
	for( int g = 0; g < zs::GroupCount(); g++ )
	{
		const zs::Group *G = zs::GroupById( g );
		if( G->node < 0 )
			continue;
		withSpot++;
		bool every = true;
		for( int m = 0; m < G->n; m++ )
		{
			CBasePlayer *p = PlayerAt( G->members[m] );
			CTfBot *b = p ? tf_bot_manager::Find( G->members[m] ) : nullptr;
			if( p && p->IsAlive() && tf_zombie_server::IsHuman( p ) && b && !b->ZombieArrived())
				every = false;
		}
		if( every )
			all++;
	}
	Line( "arrived", withSpot > 0 && all * 5 >= withSpot * 4, "groups-with-spot=%d all-arrived=%d share=%.0f%%", withSpot, all, withSpot ? 100.0f * (float)all / (float)withSpot : 0.0f );
}

void HighGround( void )
{
	namespace zs = tf_bot_zombie_server;
	const zs::HighSpot *h = nullptr;
	const int n = zs::HighSpots( h );
	const tf_nav::Graph &g = tf_nav_world::Graph();
	for( int i = 0; i < n && i < 12; i++ )
	{
		const Vector f = tf_nav_world::ToVector( g.At( h[i].node ).floor );
		ALERT( at_console, "TFBOTZTEST highspot rank=%d node=%d drop=%.0f ways=%.1f score=%.1f pos=%.0f,%.0f,%.0f\n", i, h[i].node, h[i].dropU, h[i].waysIn, h[i].score, f.x, f.y, f.z );
	}
	bool ok = n > 0;
	char why[160] = "";
	if( !strcmp( STRING( gpGlobals->mapname ), "cs_italy_cz" ) && n > 0 )
	{
		const Vector f = tf_nav_world::ToVector( g.At( h[0].node ).floor );
		const bool deck = f.x >= -1130.0f && f.x <= -600.0f && f.y >= 600.0f && f.y <= 850.0f && fabsf( f.z - 160.0f ) <= 24.0f;
		bool bad = false;
		for( int i = 0; i < n; i++ )
			if( h[i].node == 482 || h[i].node == 483 )
				bad = true;
		ok = deck && fabsf( h[0].waysIn - 0.5f ) < 0.01f && !bad;
		snprintf( why, sizeof( why ), " best-on-deck=%d ways=%.1f moulding-or-barrel-listed=%d", deck ? 1 : 0, h[0].waysIn, bad ? 1 : 0 );
	}
	Line( "highground", ok, "map=%s spots=%d%s", STRING( gpGlobals->mapname ), n, why );
}

void OnHigh( void )
{
	namespace zs = tf_bot_zombie_server;
	int high = 0, at = 0, onDeck = 0, held = 0;
	for( int g = 0; g < zs::GroupCount(); g++ )
	{
		const zs::Group *G = zs::GroupById( g );
		if( G->node < 0 || strcmp( G->source, "high" ))
			continue;
		for( int m = 0; m < G->n; m++ )
		{
			CBasePlayer *p = PlayerAt( G->members[m] );
			CTfBot *b = p ? tf_bot_manager::Find( G->members[m] ) : nullptr;
			if( !p || !p->IsAlive() || !b || !tf_zombie_server::IsHuman( p ))
				continue;
			high++;
			const Vector feet = p->pev->origin + Vector( 0, 0, p->pev->mins.z );
			if(( tf_bot_zombie_server::MemberPos( G->members[m] ) - feet ).Length2D() <= 2.5f * tf_bot::kUnitsPerMeter && fabsf( tf_bot_zombie_server::MemberPos( G->members[m] ).z - feet.z ) <= 40.0f )
				at++;
			if( b->ZombieHoldDistM( p ) > 0.0f && b->ZombieHoldDistM( p ) <= 2.5f && b->ZombieArrived())
				held++;
			if( p->pev->origin.x >= -1130.0f && p->pev->origin.x <= -600.0f && p->pev->origin.y >= 600.0f && p->pev->origin.y <= 850.0f && p->pev->origin.z > 150.0f )
				onDeck++;
		}
	}
	Line( "onhigh", high > 0 && at == high, "bots-in-high-groups=%d at-their-assigned-place-2.5m=%d on-the-balcony-box=%d holding=%d", high, at, onDeck, held );
}

void GotoNode( int bi, int node )
{
	CBasePlayer *p = PlayerAt( bi );
	CTfBot *b = p ? tf_bot_manager::Find( bi ) : nullptr;
	const bool ok = b && tf_nav_world::Graph().Valid( node );
	if( ok )
		b->TestZombieGoto( node );
	Line( "goto", ok, "bot=%d node=%d", bi, node );
}

void SetTrait( int bi, const char *name )
{
	CBasePlayer *p = PlayerAt( bi );
	CTfBot *b = p ? tf_bot_manager::Find( bi ) : nullptr;
	const tf_bot::Personality t = !strcmp( name, "aggressive" ) ? tf_bot::Personality::Rusher : !strcmp( name, "defensive" ) ? tf_bot::Personality::Careful : tf_bot::Personality::Normal;
	if( b )
		b->TestZombieSetTrait( t );
	Line( "trait", b != nullptr, "bot=%d trait=%s", bi, name );
}

void QuietOf( int group )
{
	Line( "quiet", group >= 0 && group < tf_bot_zombie_server::GroupCount(), "group=%d quiet=%.1fs", group, tf_bot_zombie_server::GroupQuietS( group, gpGlobals->time ));
}

void HunterIs( int bi, int want )
{
	CBasePlayer *p = PlayerAt( bi );
	CTfBot *b = p ? tf_bot_manager::Find( bi ) : nullptr;
	const bool is = b && b->ZombieRole() == tf_bot::HumanRole::Hunter;
	Line( "hunter", b && is == ( want != 0 ), "bot=%d role=%s expected-hunter=%d quiet=%.1fs", bi, b ? tf_bot::HumanRoleName( b->ZombieRole()) : "?", want, b ? b->ZombieQuietS( gpGlobals->time ) : -1.0f );
}

void Roles( void )
{
	int bots = 0, rolled = 0, hunters[3] = { 0, 0, 0 }, holders[3] = { 0, 0, 0 };
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
		if( !b || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
			continue;
		bots++;
		const int t = (int)b->Personality();
		if( b->ZombieRole() == tf_bot::HumanRole::Hunter ) { rolled++; hunters[t]++; }
		else if( b->ZombieRole() == tf_bot::HumanRole::Holder ) { rolled++; holders[t]++; }
	}
	Line( "roles", rolled == bots && hunters[0] + hunters[1] + hunters[2] == 0, "bots=%d with-role=%d neutral(hunt/hold)=%d/%d aggressive=%d/%d defensive=%d/%d", bots, rolled, hunters[0], holders[0], hunters[1], holders[1], hunters[2], holders[2] );
}

void Place( int bi, int zi, float metres )
{
	CBasePlayer *b = PlayerAt( bi ), *z = PlayerAt( zi );
	CTfBot *zb = z ? tf_bot_manager::Find( zi ) : nullptr;
	CTfBot *bb = b ? tf_bot_manager::Find( bi ) : nullptr;
	if( !b || !z || !bb || !b->IsAlive() || !z->IsAlive() || bi == zi )
	{
		Line( "place", false, "no living bot %d and zombie %d", bi, zi );
		return;
	}
	// in front of the bot when the way is clear, else the first of 8 directions (45 degrees apart) with a clear line and floor; first with 1.5 m of room behind the bot to step back,
	// then without, then at 70 % of the distance (a bot in a corner)
	Vector at = b->pev->origin;
	bool found = false;
	for( int pass = 0; pass < 3 && !found; pass++ )
	for( int k = 0; k < 8 && !found; k++ )
	{
		const float yaw = ( b->pev->v_angle.y + 45.0f * (float)k ) / ( 180.0f / 3.14159265f );
		const float dist = metres * tf_bot::kUnitsPerMeter * ( pass == 2 ? 0.7f : 1.0f );
		Vector c = b->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * dist;
		TraceResult line, fl;
		UTIL_TraceLine( b->EyePosition(), c + Vector( 0, 0, 28.0f ), ignore_monsters, b->edict(), &line );
		if( line.flFraction < 1.0f )
			continue;
		UTIL_TraceLine( c + Vector( 0, 0, 32 ), c - Vector( 0, 0, 96 ), ignore_monsters, nullptr, &fl );
		if( fl.flFraction >= 1.0f )
			continue;
		if( pass == 0 )
		{
			const Vector behind = b->pev->origin - Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * 60.0f;
			TraceResult bk, bf;
			UTIL_TraceHull( b->pev->origin, behind, dont_ignore_monsters, human_hull, b->edict(), &bk );
			UTIL_TraceLine( bk.vecEndPos, bk.vecEndPos - Vector( 0, 0, 60.0f ), ignore_monsters, b->edict(), &bf );
			if( bk.flFraction < 1.0f || bf.flFraction >= 1.0f )
				continue;
		}
		at = fl.vecEndPos + Vector( 0, 0, 36.0f );
		found = true;
	}
	if( !found )
	{
		Line( "place", false, "no clear place for zombie=%d near bot=%d", zi, bi );
		return;
	}
	UTIL_SetOrigin( z, at );
	z->pev->velocity = g_vecZero;
	if( zb )
		zb->SetStand( true );
	bb->TestZombieReset();
	bb->SetStand( true );		// the bot waits where it is until the fight starts (it sees, aims, fires and steps back; it never walks off)
	g_placeDist[bi] = ( z->pev->origin - b->pev->origin ).Length();
	Line( "place", found, "zombie=%d bot=%d at %.1fm zombie-is-zombie=%d bot-human=%d", zi, bi, g_placeDist[bi] / tf_bot::kUnitsPerMeter, tf_zombie_server::IsZombie( z ) ? 1 : 0, tf_zombie_server::IsHuman( b ) ? 1 : 0 );
}

void Huddle( int bi, int m1, int m2 )
{
	CBasePlayer *b = PlayerAt( bi );
	CBasePlayer *m[2] = { PlayerAt( m1 ), PlayerAt( m2 ) };
	if( !b || !m[0] || !m[1] || !b->IsAlive() || !m[0]->IsAlive() || !m[1]->IsAlive())
	{
		Line( "huddle", false, "no living bot %d, %d and %d", bi, m1, m2 );
		return;
	}
	const float yaw = ( b->pev->v_angle.y + 90.0f ) / ( 180.0f / 3.14159265f );
	for( int k = 0; k < 2; k++ )
	{
		const Vector at = b->pev->origin + Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * ( ( k ? -1.0f : 1.0f ) * 1.5f * tf_bot::kUnitsPerMeter );
		UTIL_SetOrigin( m[k], at );
		m[k]->pev->velocity = g_vecZero;
		if( CTfBot *mb = tf_bot_manager::Find( k ? m2 : m1 ))
			mb->SetStand( true );		// the mate stays where it is (it sees and aims, never walks)
	}
	if( CTfBot *bb = tf_bot_manager::Find( bi ))
		bb->SetStand( true );		// the bot stays among its mates and fights from there
	Line( "huddle", true, "bot=%d mates=%d,%d 1.5 m beside it", bi, m1, m2 );
}

void Beside( int ei, int ri, float metres )
{
	CBasePlayer *e = PlayerAt( ei ), *r = PlayerAt( ri );
	if( !e || !r || !e->IsAlive() || !r->IsAlive())
	{
		Line( "beside", false, "no living %d or %d", ei, ri );
		return;
	}
	UTIL_SetOrigin( e, r->pev->origin + Vector( 0.0f, metres * tf_bot::kUnitsPerMeter, 0.0f ));
	e->pev->velocity = g_vecZero;
	Line( "beside", true, "player=%d put %.1f m from player=%d", ei, metres, ri );
}

void FreezeZombies( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
		if( b && p->IsAlive() && tf_zombie_server::IsZombie( p ))
		{
			b->SetStand( true );
			n++;
		}
	}
	Line( "freeze", true, "zombie bots frozen=%d (they stand, they never walk)", n );
}

void BackAwayCheck( int bi, int zi )
{
	CBasePlayer *b = PlayerAt( bi ), *z = PlayerAt( zi );
	CTfBot *bb = b ? tf_bot_manager::Find( bi ) : nullptr;
	if( !bb || !z )
	{
		Line( "backaway", false, "no bot %d or zombie %d", bi, zi );
		return;
	}
	const float d = ( z->pev->origin - b->pev->origin ).Length();
	Line( "backaway", bb->ZombieBackSteps() > 0 && d > g_placeDist[bi] + 20.0f, "steps=%d placed=%.1fm now=%.1fm", bb->ZombieBackSteps(), g_placeDist[bi] / tf_bot::kUnitsPerMeter, d / tf_bot::kUnitsPerMeter );
}

void ModeCheck( int bi )
{
	CBasePlayer *b = PlayerAt( bi );
	CTfBot *bb = b ? tf_bot_manager::Find( bi ) : nullptr;
	if( !bb || !b->IsAlive())
	{
		Line( "mode", false, "no living bot %d", bi );
		return;
	}
	tf_bot::WeaponKind kind;
	int mask, mode;
	const char *kn = KindOfActive( b, kind, mask, mode );
	const tf_bot::ModeWant want = tf_bot::ZombieModeWant( kind, bb->ZombieGrouped(), mask, 0.3f );
	Line( "mode", want.mode == 0 || want.mode == mode, "weapon=%s grouped=%d mask=%d want=%d short=%d current=%d%s", kn, bb->ZombieGrouped() ? 1 : 0, mask, want.mode, want.shortBurst, mode, want.mode == 0 ? " (this kind keeps today's rules)" : "" );
}

void Drift( int bi )
{
	CBasePlayer *b = PlayerAt( bi );
	CTfBot *bb = b ? tf_bot_manager::Find( bi ) : nullptr;
	if( !bb )
	{
		Line( "drift", false, "no bot %d", bi );
		return;
	}
	const tf_bot::Personality base = bb->BasePersonality();
	const int before = bb->ZombieInfectedRounds();
	bb->ZombieNoteInfected( 90001 );
	bb->ZombieNoteInfected( 90001 );		// the same round again: counted once
	const int once = bb->ZombieInfectedRounds();
	bb->TestZombieApplyDrift( 90001 );
	const bool afterOne = bb->Personality() == tf_bot::DriftedTrait( base, once );
	bb->ZombieNoteInfected( 90002 );
	bb->TestZombieApplyDrift( 90002 );
	const tf_bot::Personality want = tf_bot::DriftedTrait( base, before + 2 );
	Line( "drift", once == before + 1 && afterOne && bb->ZombieInfectedRounds() == before + 2 && bb->Personality() == want && ( base != tf_bot::Personality::Normal || before + 2 < 2 || bb->Personality() == tf_bot::Personality::Careful ),
		"base=%s rounds=%d->%d now=%s", tf_bot::ZombieTraitName( base ), before, bb->ZombieInfectedRounds(), tf_bot::ZombieTraitName( bb->Personality()));
}

void InfectNow( int bi )
{
	CBasePlayer *b = PlayerAt( bi );
	CBasePlayer *z = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && !z; i++ )
	{
		CBasePlayer *o = PlayerAt( i );
		if( o && o != b && o->IsAlive() && tf_zombie_server::IsZombie( o ))
			z = o;
	}
	if( !b || !z )
	{
		Line( "infect", false, "no bot %d or no living zombie", bi );
		return;
	}
	const bool r = tf_zombie_server::Infect( z, b, false );
	Line( "infect", r, "attacker=%d victim=%d", z->entindex(), bi );
}

// ================= P15ci.6: the zombie bots =================
int g_fragEnt = 0, g_fragBot = 0, g_fragDodgeBase = 0, g_blindBot = 0;
float g_fragRadius = 0.0f, g_healFromHp = 0.0f;
Vector g_fragPos = Vector( 0, 0, 0 );

CTfBot *ZombieBotOf( int bi, CBasePlayer *&p )
{
	p = PlayerAt( bi );
	CTfBot *b = p ? tf_bot_manager::Find( bi ) : nullptr;
	return ( b && p->IsAlive() && tf_zombie_server::IsZombie( p )) ? b : nullptr;
}

void ZStatus( void )
{
	namespace zs = tf_bot_zombie_server;
	ALERT( at_console, "TFBOTZTEST zstatus phase=%s zombies=%d living=%d swarm-active=%d target-humans=%d\n", tf_bot::ZombiePhaseName( zs::TeamPhase()), zs::ZombiesAlive(), zs::LivingPlayers(), zs::SwarmNow().active ? 1 : 0,
		zs::SwarmNow().nTarget );
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		CTfBot *b = ZombieBotOf( i, p );
		if( !b )
			continue;
		const CTfBot::ZombieAi &a = b->ZombieNow();
		CBasePlayer *tp = a.target > 0 ? PlayerAt( a.target ) : nullptr;
		ALERT( at_console, "TFBOTZTEST zbot=%d why=%s state=%s since=%.1f target=%d target-dist=%.1fm health=%d/%d nearest-human=%.1fm seen=%d sprints=%d flees=%d heals=%d resumes=%d laststands=%d rushes=%d dodges=%d speed=%.0f comp=%d tpos=%.0f,%.0f,%.0f pos=%.0f,%.0f,%.0f\n", i, a.why2, tf_bot::ZombieStateName( a.state ),
			gpGlobals->time - a.since, a.target, a.targetU / tf_bot::kUnitsPerMeter, (int)p->pev->health, (int)p->pev->max_health, a.nearestU / tf_bot::kUnitsPerMeter, a.seenAny ? 1 : 0, a.sprints, a.flees, a.heals, a.resumes, a.lastStands, a.rushes, a.dodges,
			p->pev->velocity.Length2D(), a.comp, tp ? tp->pev->origin.x : 0.0f, tp ? tp->pev->origin.y : 0.0f, tp ? tp->pev->origin.z : 0.0f, p->pev->origin.x, p->pev->origin.y, p->pev->origin.z );
	}
}

void ZPhase( const char *want )
{
	namespace zs = tf_bot_zombie_server;
	const tf_bot::ZombiePhase now = zs::TeamPhase();
	const bool rule = tf_bot::ZombiePhaseFor( zs::ZombiesAlive(), zs::LivingPlayers(), now ) == now;
	const bool ok = rule && ( !want || !strcmp( want, tf_bot::ZombiePhaseName( now )));
	Line( "phase", ok, "phase=%s zombies=%d living=%d share=%.0f%% the-rule-agrees=%d%s%s", tf_bot::ZombiePhaseName( now ), zs::ZombiesAlive(), zs::LivingPlayers(), zs::LivingPlayers() ? 100.0f * (float)zs::ZombiesAlive() / (float)zs::LivingPlayers() : 0.0f, rule ? 1 : 0, want ? " expected=" : "", want ? want : "" );
}

void ZHurt( int bi, int pct )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "hurt", false, "no living zombie bot %d", bi );
		return;
	}
	p->pev->health = floorf( p->pev->max_health * (float)pct / 100.0f );
	g_healFromHp = p->pev->health;
	tf_zombie_server::DevResetHeal( p );
	Line( "hurt", true, "bot=%d health=%d/%d (%d%%)", bi, (int)p->pev->health, (int)p->pev->max_health, pct );
}

void ZState( int bi, const char *name )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "state", false, "no living zombie bot %d", bi );
		return;
	}
	const char *now = tf_bot::ZombieStateName( b->ZombieNow().state );
	bool ok = !strcmp( now, name );
	for( const char *q = name; !ok && q && *q; )		// "stalk|rush": any of the names
	{
		const char *e = strchr( q, '|' );
		const size_t n = e ? (size_t)( e - q ) : strlen( q );
		ok = strlen( now ) == n && !strncmp( now, q, n );
		q = e ? e + 1 : nullptr;
	}
	Line( "state", ok, "bot=%d state=%s expected=%s health=%d/%d", bi, now, name, (int)p->pev->health, (int)p->pev->max_health );
}

void ZSwarmRush( void )
{
	namespace zs = tf_bot_zombie_server;
	const zs::Swarm &sw = zs::SwarmNow();
	int n = 0, notRush = 0, zombies = 0, late = 0;
	float worst = -1e9f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		CTfBot *b = ZombieBotOf( i, p );
		if( !b )
			continue;
		const tf_bot::ZombieState st = b->ZombieNow().state;
		if( st == tf_bot::ZombieState::Flee || st == tf_bot::ZombieState::Heal || st == tf_bot::ZombieState::LastStand )
			continue;		// the ones that heal or make a last stand are not part of the rush
		if( b->ZombieNow().onAt > sw.pickedAt )
		{
			late++;		// infected after the pick: it rushes from its first plan, not counted against the 1.0 s
			continue;
		}
		zombies++;
		if( st != tf_bot::ZombieState::Rush )
		{
			notRush++;
			continue;
		}
		n++;
		worst = fmaxf( worst, b->ZombieNow().since - sw.pickedAt );		// when it started rushing after the pick (negative: it was rushing before)
	}
	Line( "swarmrush", sw.active && zombies >= 2 && notRush == 0 && worst <= 1.0f, "swarm-active=%d zombies=%d rushing=%d not-rushing=%d infected-after-the-pick=%d slowest-start-after-the-pick=%.2fs (limit 1.0)", sw.active ? 1 : 0, zombies, n, notRush, late, n ? worst : 0.0f );
}

void ZPauseCheck( const char *arg )
{
	if( arg && !strcmp( arg, "reset" ))
	{
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *p;
			if( CTfBot *b = ZombieBotOf( i, p ))
				b->TestZombiePauseReset();
		}
		Line( "pausecheck", true, "pause counters reset" );
		return;
	}
	const float limit = arg && atof( arg ) > 0.0 ? (float)atof( arg ) : 1.0f;
	int bots = 0, over = 0;
	float worst = 0.0f, sum = 0.0f;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p;
		CTfBot *b = ZombieBotOf( i, p );
		if( !b )
			continue;
		bots++;
		worst = fmaxf( worst, b->ZombieNow().pauseMax );
		sum += b->ZombieNow().pauseSum;
		if( b->ZombieNow().pauseMax > limit )
			over++;
	}
	Line( "pausecheck", bots > 0 && over == 0, "zombie-bots=%d longest-pause=%.1fs (limit %.1f) bots-over-the-limit=%d pause-seconds-over-1s=%.1f", bots, worst, limit, over, sum );
}

void ZBackShot( int bi, int hi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	CBasePlayer *h = PlayerAt( hi );
	if( !b || !h || !h->IsAlive() || !tf_zombie_server::IsHuman( h ))
	{
		Line( "backshot", false, "no living zombie bot %d or human %d", bi, hi );
		return;
	}
	const float before = p->pev->health;
	p->TakeDamage( h->pev, h->pev, 30.0f, DMG_BULLET );
	Line( "backshot", p->pev->health < before, "human %d shot zombie bot %d for %.0f (health %d -> %d)", hi, bi, before - p->pev->health, (int)before, (int)p->pev->health );
}

void ZBackShotCheck( int bi, int hi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "backshotcheck", false, "no living zombie bot %d", bi );
		return;
	}
	const CTfBot::HitReact &r = b->ReactNow();
	const CTfBot::ZombieAi &a = b->ZombieNow();
	const bool idle = r.phase == tf_bot::ReactPhase::Idle && !r.newHit;
	const bool noTask = !b->HasTask( tf_bot::TaskId::AnswerHit ) && !b->HasTask( tf_bot::TaskId::SeekCover );
	Line( "backshotcheck", idle && noTask && a.hitBy > 0 && ( a.target == a.hitBy || a.state == tf_bot::ZombieState::Rush ), "bot=%d reaction-idle=%d no-answer-or-cover-task=%d hit-by=%d target=%d state=%s why=%s", bi, idle ? 1 : 0, noTask ? 1 : 0, a.hitBy, a.target, tf_bot::ZombieStateName( a.state ), a.why2 );
}

void ZHealed( int bi, int from )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "healed", false, "no living zombie bot %d", bi );
		return;
	}
	Line( "healed", p->pev->health > (float)from && tf_zombie_server::DevHealCount( p ) > 0, "bot=%d health=%d/%d from=%d heals=%d state=%s", bi, (int)p->pev->health, (int)p->pev->max_health, from, tf_zombie_server::DevHealCount( p ), tf_bot::ZombieStateName( b->ZombieNow().state ));
}

void ZSurround( int bi )
{
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	if( !b )
	{
		Line( "surround", false, "no living zombie bot %d", bi );
		return;
	}
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *h = PlayerAt( i );
		if( h && h->IsAlive() && tf_zombie_server::IsHuman( h ))
			n++;
	}
	int k = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *h = PlayerAt( i );
		if( !h || !h->IsAlive() || !tf_zombie_server::IsHuman( h ))
			continue;
		const float a = ( 360.0f * (float)k / (float)( n ? n : 1 )) / ( 180.0f / 3.14159265f );
		Vector at = z->pev->origin + Vector( cosf( a ), sinf( a ), 0.0f ) * ( 2.5f * tf_bot::kUnitsPerMeter );
		TraceResult tr;
		UTIL_TraceHull( z->pev->origin, at, ignore_monsters, human_hull, z->edict(), &tr );
		at = tr.vecEndPos;
		UTIL_SetOrigin( h, at );
		h->pev->velocity = g_vecZero;
		if( CTfBot *hb = tf_bot_manager::Find( i ))
			hb->SetStand( true );
		k++;
	}
	Line( "surround", n > 0, "zombie=%d humans-around=%d at 2.5 m (frozen, they see and aim and never walk)", bi, n );
}

void ZFrag( int bi, int ti, float metres )
{
	for( int i = 1; i <= gpGlobals->maxClients && ( bi == 0 || ti == 0 ); i++ )		// 0 = the first living zombie bot not in a fight / the first living human
	{
		CBasePlayer *p = PlayerAt( i );
		CTfBot *pb = p ? tf_bot_manager::Find( i ) : nullptr;
		if( bi == 0 && pb && p->IsAlive() && tf_zombie_server::IsZombie( p ) && pb->ZombieNow().targetU > 6.0f * tf_bot::kUnitsPerMeter && pb->ZombieNow().state != tf_bot::ZombieState::LastStand )
			bi = i;		// a zombie in a fight would be exempt (within 2 m of its target)
		else if( ti == 0 && p && p->IsAlive() && tf_zombie_server::IsHuman( p ))
			ti = i;
	}
	for( int i = 1; i <= gpGlobals->maxClients && ti == 0; i++ )		// no human left: any living player owns the grenade (the step-out does not care)
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p->IsAlive() && i != bi )
			ti = i;
	}
	g_fragBot = bi;
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	CBasePlayer *th = PlayerAt( ti );
	const tf_grenade::Def *def = tf_grenade::DefFor( WEAPON_M61 );
	if( !b || !th || !def )
	{
		Line( "frag", false, "needs a living zombie bot %d, a thrower %d and the M61 row", bi, ti );
		return;
	}
	const Vector at = z->pev->origin + Vector( cosf( z->pev->v_angle.y / 57.2958f ), sinf( z->pev->v_angle.y / 57.2958f ), 0.0f ) * ( metres * tf_bot::kUnitsPerMeter ) + Vector( 0, 0, 8.0f );
	CPlayerGrenade *g = CPlayerGrenade::Throw( th, *def, at, g_vecZero, 4.0f, "test" );
	g_fragEnt = g ? g->entindex() : 0;
	g_fragPos = at;
	g_fragRadius = def->blastRadius;
	g_fragDodgeBase = b->ZombieNow().dodges;
	Line( "frag", g != nullptr, "grenade=%d thrower=%d %.1f m from bot %d, radius %.1f m, fuse 4 s", g_fragEnt, ti, metres, bi, def->blastRadius / tf_bot::kUnitsPerMeter );
}

void ZFragCheck( int bi )
{
	if( bi == 0 )
		bi = g_fragBot;
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	if( !b )
	{
		Line( "fragcheck", false, "no living zombie bot %d", bi );
		return;
	}
	CBaseEntity *e = g_fragEnt > 0 ? CBaseEntity::Instance( INDEXENT( g_fragEnt )) : nullptr;
	const Vector at = ( e && !strcmp( STRING( e->pev->classname ), "grenade" )) ? e->pev->origin : g_fragPos;
	const float d = ( z->pev->origin - at ).Length();
	Line( "fragcheck", d > g_fragRadius && b->ZombieNow().dodges > 0, "bot=%d dist=%.1fm radius=%.1fm dodges=%d health=%d/%d", bi, d / tf_bot::kUnitsPerMeter, g_fragRadius / tf_bot::kUnitsPerMeter, b->ZombieNow().dodges, (int)z->pev->health, (int)z->pev->max_health );
}

// P15cp.1: a full-health bot inside the radius did not step out: dodgeAct 1 (stay-not-lethal), no new dodge, still alive and inside the radius
void ZFragStay( int bi )
{
	if( bi == 0 )
		bi = g_fragBot;
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	if( !b )
	{
		Line( "fragstay", false, "no living zombie bot %d", bi );
		return;
	}
	CBaseEntity *e = g_fragEnt > 0 ? CBaseEntity::Instance( INDEXENT( g_fragEnt )) : nullptr;
	const Vector at = ( e && !strcmp( STRING( e->pev->classname ), "grenade" )) ? e->pev->origin : g_fragPos;
	const float d = ( z->pev->origin - at ).Length();
	Line( "fragstay", d <= g_fragRadius && b->ZombieNow().dodgeAct == 1 && b->ZombieNow().dodges == g_fragDodgeBase, "bot=%d dist=%.1fm radius=%.1fm action=%d dodges=%d (base %d) health=%d/%d", bi, d / tf_bot::kUnitsPerMeter, g_fragRadius / tf_bot::kUnitsPerMeter,
		b->ZombieNow().dodgeAct, b->ZombieNow().dodges, g_fragDodgeBase, (int)z->pev->health, (int)z->pev->max_health );
}

// P15cp.1: after the burst a bot that had a lethal frag (it logged a step-out: dodges > 0) is still alive (it stepped out only as far as the damage stopped being lethal)
void ZFragSurvive( int bi )
{
	if( bi == 0 )
		bi = g_fragBot;
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	if( !b )
	{
		Line( "fragsurvive", false, "no living zombie bot %d (it died in the blast)", bi );
		return;
	}
	CBaseEntity *e = g_fragEnt > 0 ? CBaseEntity::Instance( INDEXENT( g_fragEnt )) : nullptr;
	const bool burst = !e || strcmp( STRING( e->pev->classname ), "grenade" ) != 0;
	Line( "fragsurvive", burst && b->ZombieNow().dodges > g_fragDodgeBase, "bot=%d burst=%d dodges=%d (base %d) health=%d/%d", bi, burst ? 1 : 0, b->ZombieNow().dodges, g_fragDodgeBase, (int)z->pev->health, (int)z->pev->max_health );
}

// P15cp.1: a real flashbang bursts 2 m in front of the zombie bot (TF_FlashBlast runs); blindstay <bot> (about a second later) checks that it did not retreat
void ZBlind( int bi )
{
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	const tf_grenade::Def *fd = tf_grenade::DefFor( WEAPON_FLASHBANG );
	if( !b || !fd )
	{
		Line( "blind", false, "no living zombie bot %d or no flashbang row", bi );
		return;
	}
	const float yaw = z->pev->v_angle.y / 57.2958f;
	const Vector at = z->EyePosition() + Vector( cosf( yaw ), sinf( yaw ), 0.0f ) * ( 2.0f * tf_bot::kUnitsPerMeter );
	g_blindBot = bi;
	CPlayerGrenade *gr = CPlayerGrenade::Throw( NULL, *fd, at, g_vecZero, 1.5f, "test" );
	if( gr )
	{
		gr->pev->movetype = MOVETYPE_NONE;
		gr->Detonate();
	}
	Line( "blind", gr != nullptr, "bot=%d flashbang burst 2 m ahead, state=%s", bi, tf_bot::ZombieStateName( b->ZombieNow().state ));
}

void ZBlindStay( int bi )
{
	if( bi == 0 )
		bi = g_blindBot;
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	if( !b )
	{
		Line( "blindstay", false, "no living zombie bot %d", bi );
		return;
	}
	const bool retreat = b->Retreating();
	Line( "blindstay", !retreat, "bot=%d retreating=%d state=%s health=%d/%d", bi, retreat ? 1 : 0, tf_bot::ZombieStateName( b->ZombieNow().state ), (int)z->pev->health, (int)z->pev->max_health );
}

void ZFreezeHumans( void )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		CTfBot *b = p ? tf_bot_manager::Find( i ) : nullptr;
		if( b && p->IsAlive() && tf_zombie_server::IsHuman( p ))
		{
			b->SetStand( true );
			n++;
		}
	}
	Line( "freezehumans", true, "human bots frozen=%d (they see, aim and fire, they never walk)", n );
}

void ZHide( int bi )
{
	CBasePlayer *z;
	CTfBot *b = ZombieBotOf( bi, z );
	if( !b || !tf_bot_nav::Available())
	{
		Line( "hide", false, "no living zombie bot %d or no graph", bi );
		return;
	}
	const tf_nav::Graph &gr = tf_nav_world::Graph();
	const int own = tf_bot_nav::Component( tf_nav_world::NearestReachableNode( z->pev->origin + Vector( 0, 0, z->pev->mins.z ), tf_bot_nav::kMask, z->edict()));
	int best = -1;
	float bestD = 0.0f;
	for( int i = 0; i < gr.Count(); i++ )
	{
		if( !gr.NodeAllowed( i, tf_bot_nav::kMask ) || ( own >= 0 && tf_bot_nav::Component( i ) != own ))
			continue;
		const Vector f = tf_nav_world::ToVector( gr.At( i ).floor );
		float dmin = 1e9f;
		bool seen = false;
		for( int h = 1; h <= gpGlobals->maxClients && !seen; h++ )
		{
			CBasePlayer *p = PlayerAt( h );
			if( !p || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
				continue;
			dmin = fminf( dmin, ( p->pev->origin - f ).Length());
			TraceResult tr;
			UTIL_TraceLine( p->EyePosition(), f + Vector( 0, 0, 36.0f ), ignore_monsters, p->edict(), &tr );
			seen = tr.flFraction >= 1.0f;
		}
		if( !seen && dmin > bestD )
		{
			bestD = dmin;
			best = i;
		}
	}
	if( best < 0 )
	{
		Line( "hide", false, "no node out of every human's sight for zombie bot %d", bi );
		return;
	}
	UTIL_SetOrigin( z, tf_nav_world::ToVector( gr.At( best ).floor ) + Vector( 0, 0, 36.0f ));
	z->pev->velocity = g_vecZero;
	Line( "hide", true, "zombie bot %d on node %d, %.1f m from the nearest human, out of every human's sight", bi, best, bestD / tf_bot::kUnitsPerMeter );
}

void ZFreeze( int bi, bool on )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( on ? "freeze" : "unfreeze", false, "no living zombie bot %d", bi );
		return;
	}
	b->SetStand( on );
	Line( on ? "freeze" : "unfreeze", true, "zombie bot %d %s", bi, on ? "stands still" : "walks again" );
}

void ZStalkRun( int bi )
{
	CBasePlayer *p = nullptr;
	CTfBot *b = nullptr;
	for( int i = ( bi ? bi : 1 ); i <= ( bi ? bi : gpGlobals->maxClients ) && !b; i++ )
	{
		CBasePlayer *q;
		CTfBot *qb = ZombieBotOf( i, q );
		if( qb && qb->ZombieNow().stalkFrames > 0 )
		{
			b = qb;
			p = q;
			bi = i;
		}
	}
	if( !b )
	{
		Line( "stalkrun", false, "no zombie bot has stalked yet (%d)", bi );
		return;
	}
	const float least = 200.0f;		// a run (250 u/s for the Classic zombie), never the old silent walk (68.75 u/s) or the crouch (54)
	Line( "stalkrun", b->ZombieNow().stalkMaxSpeed > least, "bot=%d stalk-frames=%d fastest-step=%.1f u/s (must be above %.0f; the old walk was %.2f) last-state=%s why=%s", bi, b->ZombieNow().stalkFrames, b->ZombieNow().stalkMaxSpeed, least, tf_speed::kMinMaxSpeed, tf_bot::ZombieStateName( b->ZombieNow().state ), b->ZombieNow().why2 );
	( void )p;
}

void ZSkill( int bi )
{
	if( bi == 0 )		// any zombie bot that has sprinted
	{
		int n = 0, sum = 0;
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *q;
			CTfBot *qb = ZombieBotOf( i, q );
			if( qb && qb->ZombieNow().sprints > 0 )
			{
				n++;
				sum += qb->ZombieNow().sprints;
			}
		}
		Line( "skill", n > 0, "zombie bots that sprinted=%d sprints=%d", n, sum );
		return;
	}
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "skill", false, "no living zombie bot %d", bi );
		return;
	}
	Line( "skill", b->ZombieNow().sprints > 0, "bot=%d sprints=%d active=%d health=%d/%d", bi, b->ZombieNow().sprints, tf_zombie_server::SkillActive( p ) ? 1 : 0, (int)p->pev->health, (int)p->pev->max_health );
}

// P15cp.5 scenes: put a human at a spot m metres from a zombie bot (floor found, hull clear), where the line between their chests is clear (blocked = false) or blocked by a wall (blocked = true).
// The zombie is turned towards the spot. `slot` shifts the search start so two humans land on different yaws; `near` (>0) puts him within near metres of the previous spot instead (a group).
bool FindScenePlace( CBasePlayer *z, float metres, bool blocked, int slot, Vector &out )
{
	const float d = metres * tf_bot::kUnitsPerMeter;
	for( int k = 0; k < 180; k++ )
	{
		const float yaw = ( ( k * 2 + slot * 7 ) % 360 ) * 3.14159265f / 180.0f;
		Vector at = z->pev->origin + Vector( cosf( yaw ) * d, sinf( yaw ) * d, 0.0f );
		TraceResult tr;
		UTIL_TraceLine( at + Vector( 0, 0, 48 ), at - Vector( 0, 0, 200 ), ignore_monsters, z->edict(), &tr );
		if( tr.fStartSolid || tr.flFraction >= 1.0f || fabsf( tr.vecEndPos.z - z->pev->origin.z ) > 100.0f )
			continue;
		at = tr.vecEndPos + Vector( 0, 0, 36 );
		TraceResult hull;
		UTIL_TraceHull( at, at, ignore_monsters, human_hull, z->edict(), &hull );
		if( hull.fStartSolid )
			continue;
		TraceResult sight;
		UTIL_TraceLine( z->pev->origin, at, ignore_monsters, z->edict(), &sight );
		const bool clear = sight.flFraction >= 1.0f;
		if( clear == !blocked )
		{
			out = at;
			return true;
		}
	}
	return false;
}

void TurnToward( CBasePlayer *z, const Vector &at )
{
	const Vector d = at - z->pev->origin;
	const float yaw = atan2f( d.y, d.x ) * 180.0f / 3.14159265f;
	z->pev->v_angle = Vector( 0, yaw, 0 );
	z->pev->angles = Vector( 0, yaw, 0 );
	z->pev->fixangle = 1;
}

// lonescene <zombie> <human> <m> [blocked]: the human alone m metres from the zombie, in view (or behind a wall)
void ZLoneScene( int zi, int hi, float metres, bool blocked )
{
	CBasePlayer *z = PlayerAt( zi ), *h = PlayerAt( hi );
	Vector at;
	bool found = z && h && z->IsAlive() && h->IsAlive() && FindScenePlace( z, metres, blocked, 0, at );
	for( int i = 1; z && h && !found && i <= gpGlobals->maxClients; i++ )		// no room here: the zombie moves to another player's spot (the spawns are spread over the map)
	{
		CBasePlayer *o = PlayerAt( i );
		if( !o || o == z || o == h || !o->IsAlive())
			continue;
		const Vector keep = z->pev->origin;
		UTIL_SetOrigin( z, o->pev->origin );
		found = FindScenePlace( z, metres, blocked, 0, at );
		if( !found )
			UTIL_SetOrigin( z, keep );
	}
	if( !found )
	{
		Line( "lonescene", false, "no place %.0f m from zombie %d for human %d (blocked=%d)", metres, zi, hi, blocked ? 1 : 0 );
		return;
	}
	UTIL_SetOrigin( h, at );
	h->pev->velocity = g_vecZero;
	if( !blocked )
		TurnToward( z, at );
	Line( "lonescene", true, "human=%d put %.0f m from zombie=%d (blocked=%d)", hi, metres, zi, blocked ? 1 : 0 );
}

// lonegroup <zombie> <h1> <h2> <h3> <m>: three humans huddled (1 to 2 m apart) m metres from the zombie, in view
void ZLoneGroup( int zi, int h1, int h2, int h3, float metres )
{
	CBasePlayer *z = PlayerAt( zi );
	Vector at;
	CBasePlayer *hp[3] = { PlayerAt( h1 ), PlayerAt( h2 ), PlayerAt( h3 ) };
	if( !z || !z->IsAlive() || !hp[0] || !hp[1] || !hp[2] || !FindScenePlace( z, metres, false, 9, at ))
	{
		Line( "lonegroup", false, "no place %.0f m from zombie %d", metres, zi );
		return;
	}
	const Vector side = Vector( -( at.y - z->pev->origin.y ), at.x - z->pev->origin.x, 0 ).Normalize() * ( 1.5f * tf_bot::kUnitsPerMeter );
	const Vector spot[3] = { at, at + side, at - side };
	for( int i = 0; i < 3; i++ )
	{
		UTIL_SetOrigin( hp[i], spot[i] );
		hp[i]->pev->velocity = g_vecZero;
	}
	Line( "lonegroup", true, "humans %d,%d,%d huddled %.0f m from zombie=%d", h1, h2, h3, metres, zi );
}

// parkothers <zombie> <keep>...: every living human not in the list is put out of sight (a wall between) of the zombie and made to stand, so a scene has only its own humans
void ZParkOthers( int zi )
{
	CBasePlayer *z = PlayerAt( zi );
	int parked = 0, left = 0, froze = 0;
	for( int i = 1; z && i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = PlayerAt( i );
		if( p && p != z && p->IsAlive() && tf_zombie_server::IsZombie( p ))
			if( CTfBot *zb = tf_bot_manager::Find( i ))
			{
				zb->SetStand( true );		// every other zombie stands still: the scene is the zombie's alone
				froze++;
			}
		if( !p || p == z || !p->IsAlive() || !tf_zombie_server::IsHuman( p ))
			continue;
		bool keep = false;
		for( int k = 4; k < CMD_ARGC(); k++ )
			keep = keep || atoi( CMD_ARGV( k )) == i;
		if( keep )
			continue;
		Vector at;
		bool ok = false;
		const float tries[4] = { 70.0f, 100.0f, 50.0f, 130.0f };
		for( int t = 0; t < 4 && !ok; t++ )
			ok = FindScenePlace( z, tries[t], true, 3 + i, at );
		if( ok )
		{
			UTIL_SetOrigin( p, at );
			p->pev->velocity = g_vecZero;
			if( CTfBot *b = tf_bot_manager::Find( i ))
				b->SetStand( true );
			parked++;
		}
		else
			left++;
	}
	Line( "parkothers", z != nullptr, "parked=%d not-parked=%d other-zombies-frozen=%d", parked, left, froze );
}

// lookat <zombie> <human>: the zombie turns towards the human (the scene checks repeat it, the bot turns away by itself)
void ZLookAt( int zi, int hi )
{
	CBasePlayer *z = PlayerAt( zi ), *h = PlayerAt( hi );
	if( z && h && z->IsAlive() && h->IsAlive())
		TurnToward( z, h->pev->origin );
	Line( "lookat", z && h, "zombie=%d looks at human=%d", zi, hi );
}

// P15cp.5: the bot's target is the human with a high-value reason (the why of its last state change starts with "highvalue")
void ZHighValue( int bi, int hi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "highvalue", false, "no living zombie bot %d", bi );
		return;
	}
	const auto &a = b->ZombieNow();
	const bool ok = a.target == hi && a.hvEnt == hi && a.state == tf_bot::ZombieState::Rush;
	Line( "highvalue", ok, "bot=%d target=%d expected=%d held=%d state=%s why=%s kit=%s", bi, a.target, hi, a.hvEnt, tf_bot::ZombieStateName( a.state ), a.why2, tf_bot::VisibleKitName( a.hvKit ));
}

// the bot has no high-value target (the sight-only scene)
void ZNoHighValue( int bi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b )
	{
		Line( "nohighvalue", false, "no living zombie bot %d", bi );
		return;
	}
	Line( "nohighvalue", b->ZombieNow().hvEnt == 0, "bot=%d held=%d", bi, b->ZombieNow().hvEnt );
}

// removes every Primary-slot item of a human (the "only a secondary weapon" human)
void ZNoKit( int hi )
{
	CBasePlayer *h = PlayerAt( hi );
	if( !h || !h->IsAlive())
	{
		Line( "nokit", false, "no living player %d", hi );
		return;
	}
	CBasePlayerItem *it[8];
	const int n = h->TF_CountItemsInSlot( 0, it, 8 );
	int gone = 0;
	for( int i = 0; i < n && i < 8; i++ )
		if( h->RemovePlayerItem( it[i] ))
			gone++;
	if( h->m_pActiveItem && CBaseWeaponContext::ItemInfoArray[h->m_pActiveItem->iWeaponID()].iSlot == 0 )
		h->m_pActiveItem = nullptr;
	h->SelectLastItem();
	Line( "nokit", gone == n, "player=%d primaries removed=%d of %d back-id=%d", hi, gone, n, h->TF_BackWeaponId());
}

// P15cs.4 stages (a nemesis bot). nemesis-target <bot>: it targets a living, reachable human, none reachable is nearer than it by more than the 1.5 s re-pick lag allows
void ZNemTarget( int bi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	if( !b || !tf_zombie_server::IsNemesis( p ))
	{
		Line( "nemesis-target", false, "no living nemesis bot %d", bi );
		return;
	}
	const CTfBot::ZombieAi &a = b->ZombieNow();
	CBasePlayer *t = a.target > 0 ? PlayerAt( a.target ) : nullptr;
	float nearestReach = 1e9f, nearestAny = 1e9f;
	int unreachableNearer = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *h = PlayerAt( i );
		if( !h || h == p || !h->IsAlive() || !tf_zombie_server::IsHuman( h ))
			continue;
		const float d = ( h->pev->origin - p->pev->origin ).Length();
		nearestAny = fminf( nearestAny, d );
		if( tf_bot_zombie_server::HumanApproachable( i, a.comp ))
			nearestReach = fminf( nearestReach, d );
		else if( d < a.targetU )
			unreachableNearer++;
	}
	const bool ok = t && t->IsAlive() && tf_zombie_server::IsHuman( t ) && tf_bot_zombie_server::HumanApproachable( a.target, a.comp ) && a.targetU <= nearestReach + 2.0f * 3.0f * 39.37f;
	Line( "nemesis-target", ok, "bot=%d target=%d target-dist=%.1fm nearest-reachable=%.1fm nearest-any=%.1fm unreachable-nearer-skipped=%d state=%s why=%s", bi, a.target, a.targetU / tf_bot::kUnitsPerMeter, nearestReach / tf_bot::kUnitsPerMeter, nearestAny / tf_bot::kUnitsPerMeter, unreachableNearer, tf_bot::ZombieStateName( a.state ), a.why2 );
}

// nemesis-sprint <bot>: the sprints so far are at least one per full skill cycle lived (duration + cooldown), and at least one
void ZNemSprint( int bi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	const tf_zombie_class::Def *cls = b ? tf_zombie_server::ClassOf( p ) : nullptr;
	if( !b || !cls || !tf_zombie_server::IsNemesis( p ))
	{
		Line( "nemesis-sprint", false, "no living nemesis bot %d", bi );
		return;
	}
	const float cycle = cls->skill.duration + cls->skill.cooldown;
	const float lived = gpGlobals->time - b->ZombieNow().onAt;
	const int want = (int)( lived / cycle );
	const int sprints = b->ZombieNow().sprints;
	Line( "nemesis-sprint", sprints >= 1 && sprints + 1 >= want, "bot=%d sprints=%d lived=%.0fs cycle=%.0fs cycles-lived=%d", bi, sprints, lived, cycle, want );
}

// nemesis-heal <bot>: (after tf_test_botzombie zombie hurt <bot> 25 and no human near) it fled, healed and resumed at the class cap (7500 of 10000)
void ZNemHeal( int bi )
{
	CBasePlayer *p;
	CTfBot *b = ZombieBotOf( bi, p );
	const tf_zombie_class::Def *cls = b ? tf_zombie_server::ClassOf( p ) : nullptr;
	if( !b || !cls || !tf_zombie_server::IsNemesis( p ))
	{
		Line( "nemesis-heal", false, "no living nemesis bot %d", bi );
		return;
	}
	const int cap = tf_zombie_rules::HealCap( (int)p->pev->max_health, cls->heal.capPercent > 0 ? cls->heal.capPercent : tf_zombie_rules::kHealCapPercent );
	const CTfBot::ZombieAi &a = b->ZombieNow();
	Line( "nemesis-heal", a.heals >= 1 && a.resumes >= 1 && (int)p->pev->health <= cap + 1, "bot=%d health=%d/%d cap=%d flees=%d heals=%d resumes=%d state=%s", bi, (int)p->pev->health, (int)p->pev->max_health, cap, a.flees, a.heals, a.resumes, tf_bot::ZombieStateName( a.state ));
}

void ZombieStages( void )
{
	const char *s = CMD_ARGV( 2 );
	const int a = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0, b = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 0;
	if( !strcmp( s, "status" )) ZStatus();
	else if( !strcmp( s, "phase" )) ZPhase( CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : nullptr );
	else if( !strcmp( s, "force" ) && CMD_ARGC() >= 4 ) { tf_bot_zombie_server::TestSetPhase( a ); Line( "force", true, "phase forced=%d (-1 the rules)", a ); }
	else if( !strcmp( s, "hurt" ) && CMD_ARGC() >= 5 ) ZHurt( a, b );
	else if( !strcmp( s, "state" ) && CMD_ARGC() >= 5 ) ZState( a, CMD_ARGV( 4 ));
	else if( !strcmp( s, "swarmrush" )) ZSwarmRush();
	else if( !strcmp( s, "pausecheck" )) ZPauseCheck( CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : nullptr );
	else if( !strcmp( s, "backshot" ) && CMD_ARGC() >= 5 ) ZBackShot( a, b );
	else if( !strcmp( s, "backshotcheck" ) && CMD_ARGC() >= 5 ) ZBackShotCheck( a, b );
	else if( !strcmp( s, "healed" ) && CMD_ARGC() >= 5 ) ZHealed( a, b );
	else if( !strcmp( s, "surround" ) && CMD_ARGC() >= 4 ) ZSurround( a );
	else if( !strcmp( s, "frag" ) && CMD_ARGC() >= 6 ) ZFrag( a, b, (float)atof( CMD_ARGV( 5 )));
	else if( !strcmp( s, "fragcheck" ) && CMD_ARGC() >= 4 ) ZFragCheck( a );
	else if( !strcmp( s, "fragstay" ) && CMD_ARGC() >= 4 ) ZFragStay( a );
	else if( !strcmp( s, "fragsurvive" ) && CMD_ARGC() >= 4 ) ZFragSurvive( a );
	else if( !strcmp( s, "blind" ) && CMD_ARGC() >= 4 ) ZBlind( a );
	else if( !strcmp( s, "blindstay" ) && CMD_ARGC() >= 4 ) ZBlindStay( a );
	else if( !strcmp( s, "skill" ) && CMD_ARGC() >= 4 ) ZSkill( a );
	else if( !strcmp( s, "nemesis-target" ) && CMD_ARGC() >= 4 ) ZNemTarget( a );
	else if( !strcmp( s, "nemesis-sprint" ) && CMD_ARGC() >= 4 ) ZNemSprint( a );
	else if( !strcmp( s, "nemesis-heal" ) && CMD_ARGC() >= 4 ) ZNemHeal( a );
	else if( !strcmp( s, "freezehumans" )) ZFreezeHumans();
	else if( !strcmp( s, "hide" ) && CMD_ARGC() >= 4 ) ZHide( a );
	else if( !strcmp( s, "freeze" ) && CMD_ARGC() >= 4 ) ZFreeze( a, true );
	else if( !strcmp( s, "unfreeze" ) && CMD_ARGC() >= 4 ) ZFreeze( a, false );
	else if( !strcmp( s, "lonescene" ) && CMD_ARGC() >= 6 ) ZLoneScene( a, b, (float)atof( CMD_ARGV( 5 )), CMD_ARGC() >= 7 );
	else if( !strcmp( s, "lonegroup" ) && CMD_ARGC() >= 8 ) ZLoneGroup( a, b, atoi( CMD_ARGV( 5 )), atoi( CMD_ARGV( 6 )), (float)atof( CMD_ARGV( 7 )));
	else if( !strcmp( s, "parkothers" ) && CMD_ARGC() >= 4 ) ZParkOthers( a );
	else if( !strcmp( s, "lookat" ) && CMD_ARGC() >= 5 ) ZLookAt( a, b );
	else if( !strcmp( s, "highvalue" ) && CMD_ARGC() >= 5 ) ZHighValue( a, b );
	else if( !strcmp( s, "nohighvalue" ) && CMD_ARGC() >= 4 ) ZNoHighValue( a );
	else if( !strcmp( s, "nokit" ) && CMD_ARGC() >= 4 ) ZNoKit( a );
	else if( !strcmp( s, "stalkrun" ) && CMD_ARGC() >= 4 ) ZStalkRun( a );
	else ALERT( at_console, "tf_test_botzombie zombie: unknown stage %s\n", s );
}

void Cmd_TestBotZombie_f( void )
{
	if( CMD_ARGC() >= 3 && !strcmp( CMD_ARGV( 1 ), "zombie" ))
	{
		if( !tf_zombie_server::MatchOn())
			Line( "match", false, "no Zombie match (tf_mode zombie on a de_ / cs_ / as_ map, multiplayer)" );
		else
			ZombieStages();
		return;
	}
	if( CMD_ARGC() < 3 || strcmp( CMD_ARGV( 1 ), "human" ))
	{
		ALERT( at_console, "usage: tf_test_botzombie zombie status|phase|force|hurt|state|swarmrush|stalkrun|pausecheck|backshot|backshotcheck|healed|surround|highvalue|nohighvalue|nokit|lonescene|lonegroup|parkothers|lookat|frag|fragcheck|fragstay|fragsurvive|blind|blindstay|skill|nemesis-target|nemesis-sprint|nemesis-heal (P15ci.6, P15cp.1); tf_test_botzombie human status|groups|arrived|roles|highground|onhigh|trait <bot> <name>|quiet <group>|hunter <bot> <0|1>|place <bot> <zombie> <m>|huddle <bot> <mate> <mate>|beside <player> <ref> <m>|backaway <bot> <zombie>|mode <bot>|drift <bot>|infect <bot>\n" );
		return;
	}
	if( !tf_zombie_server::MatchOn())
	{
		Line( "match", false, "no Zombie match (tf_mode zombie on a de_ / cs_ / as_ map, multiplayer)" );
		return;
	}
	const char *s = CMD_ARGV( 2 );
	const int a = CMD_ARGC() > 3 ? atoi( CMD_ARGV( 3 )) : 0, b = CMD_ARGC() > 4 ? atoi( CMD_ARGV( 4 )) : 0;
	if( !strcmp( s, "status" )) Status();
	else if( !strcmp( s, "groups" )) Groups();
	else if( !strcmp( s, "arrived" )) Arrived();
	else if( !strcmp( s, "roles" )) Roles();
	else if( !strcmp( s, "highground" )) HighGround();
	else if( !strcmp( s, "onhigh" )) OnHigh();
	else if( !strcmp( s, "goto" ) && CMD_ARGC() >= 5 ) GotoNode( a, b );
	else if( !strcmp( s, "trait" ) && CMD_ARGC() >= 5 ) SetTrait( a, CMD_ARGV( 4 ));
	else if( !strcmp( s, "quiet" ) && CMD_ARGC() >= 4 ) QuietOf( a );
	else if( !strcmp( s, "hunter" ) && CMD_ARGC() >= 5 ) HunterIs( a, b );
	else if( !strcmp( s, "freeze" )) FreezeZombies();
	else if( !strcmp( s, "place" ) && CMD_ARGC() >= 6 ) Place( a, b, (float)atof( CMD_ARGV( 5 )));
	else if( !strcmp( s, "backaway" ) && CMD_ARGC() >= 5 ) BackAwayCheck( a, b );
	else if( !strcmp( s, "huddle" ) && CMD_ARGC() >= 6 ) Huddle( a, b, atoi( CMD_ARGV( 5 )));
	else if( !strcmp( s, "beside" ) && CMD_ARGC() >= 6 ) Beside( a, b, (float)atof( CMD_ARGV( 5 )));
	else if( !strcmp( s, "mode" ) && CMD_ARGC() >= 4 ) ModeCheck( a );
	else if( !strcmp( s, "drift" ) && CMD_ARGC() >= 4 ) Drift( a );
	else if( !strcmp( s, "infect" ) && CMD_ARGC() >= 4 ) InfectNow( a );
	else ALERT( at_console, "tf_test_botzombie: unknown stage %s\n", s );
}
}

static cvar_t tf_dev_zombie_highvalue = { "tf_dev_zombie_highvalue", "1", 0, 1.0f };		// P15cp.5 (test build): 0 = the zombie bots track and log the lone-human pick but never act on it (the "before" of the evidence runs)
bool TF_BotZombieHighValueOn( void )
{
	return tf_dev_zombie_highvalue.value != 0.0f;
}

void TF_Bot_RegisterZombieTest( void )
{
	CVAR_REGISTER( &tf_dev_zombie_highvalue );
	g_engfuncs.pfnAddServerCommand( "tf_test_botzombie", Cmd_TestBotZombie_f );
}
#endif // TF_DEV_TESTS
