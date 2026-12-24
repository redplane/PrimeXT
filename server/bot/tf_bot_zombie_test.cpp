/*
tf_bot_zombie_test.cpp - Tactical Force P15ci.5: the live checks of the human bots of a Zombie match (test build only)
tf_test_botzombie human <stage> [args], every result a line "TFBOTZTEST stage=<s> ... ok|FAIL" and a summary "TFBOTZTEST summary pass=<n> fail=<n>":
  status               one line per living human bot: group, role, trait, grouped, arrived, weapon kind, fire mode, back steps
  groups               (countdown, after the groups are built) every living human bot has a group of at most 4 (or the build found none), the spots are at least 6 m apart
  arrived              (end of the countdown) the share of groups whose members are all at the spot (the plan: 80 %)
  freeze               every zombie bot stands still (the back-away scene: no zombie reaches the bot)
  roles                (after the countdown) every living human bot rolled (no human left counts as nothing to check); hunters and holders counted per trait
  place <bot> <zombie> <metres>   puts the zombie that far in front of the bot on the floor, frozen (the zombie bot never walks), clears the bot's back-away count
  huddle <bot> <mate1> <mate2>    puts two living humans 1.5 m beside the bot: it is grouped (fire mode, back away)
  beside <player> <ref> <metres>  puts the player that far (along +y) from the reference player (the grenade guard scene)
  backaway <bot> <zombie>         ok when the bot stepped back (count > 0) and is now farther from the zombie than at the placement
  mode <bot>           ok when the weapon's fire mode is the one ZombieModeWant asks for (a bot with a gun that fights; grouped counted live)
  drift <bot>          counts two infected rounds on the bot (the infection path), applies the round-start drift: a neutral bot is defensive, any other trait unchanged
  infect <bot>         the first living zombie infects the bot now (the real Infect path; needs a Live round)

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
	Line( "roles", rolled == bots, "bots=%d rolled=%d neutral(hunt/hold)=%d/%d aggressive=%d/%d defensive=%d/%d", bots, rolled, hunters[0], holders[0], hunters[1], holders[1], hunters[2], holders[2] );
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

void Cmd_TestBotZombie_f( void )
{
	if( CMD_ARGC() < 3 || strcmp( CMD_ARGV( 1 ), "human" ))
	{
		ALERT( at_console, "usage: tf_test_botzombie human status|groups|arrived|roles|place <bot> <zombie> <m>|huddle <bot> <mate> <mate>|beside <player> <ref> <m>|backaway <bot> <zombie>|mode <bot>|drift <bot>|infect <bot>\n" );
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

void TF_Bot_RegisterZombieTest( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_test_botzombie", Cmd_TestBotZombie_f );
}
#endif // TF_DEV_TESTS
