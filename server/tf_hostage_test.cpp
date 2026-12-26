/*
tf_hostage_test.cpp - Tactical Force P15cm.2: the live checks of the hostage NPC (test build only)
tf_test_hostage <stage> (the stages of P15cm.1 are in gamerules/tf_hostage_mode.cpp); the stages here run in a hostage rescue round (a Live round, the bots paused and in god mode):
  react        a Special Force bot (knife) stands 5 m from a hostage: it yields (Yielding); then a Rebel bot (knife) stands 5 m on another side: it is Scared (H8, H10)
  aim          a Special Force bot with a pistol points at the hostage from 8 m: Scared after 0.3 s (H11); the same bot with the knife: not Scared 1 s later
  damage       bullet, explosion, concussion, melee and other damage of 10 each, 1.5 s apart, from a Rebel and a Special Force attacker (mp_friendlyfire 0): the health drops each time (H12)
  frag         a real M61 bursts 0.6 of its radius from a hostage: it loses health and lives (H12)
  flash        a real flashbang bursts 4 m from a hostage: Blinded for the effect time, then not (H13)
  death-floor <stand|air|stairs|ledge>   one living hostage is put on the floor / in the air 60 u up / on a stair spot / at a ledge edge and killed: its body rests on the floor (NPC rule)
  voice        the voice gap: a hostage is hurt twice within 3 s: one pain line; a death line is always played
tf_dev_hostage_info prints one TFHOSTAGE info line per hostage; tf_dev_hostage_trait <entity index|all> <coward|neutral|brave> forces the characteristic.
One TFHOSTAGETEST line per stage: "TFHOSTAGETEST <multiplayer|single-player> <stage>: ok|FAIL <details>".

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
#include "tf_hostage_server.h"
#include "tf_hostage_rules.h"
#include "tf_teams.h"
#include "tf_damage_kind.h"
#include "npc/npc_hostage.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_manager.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_grenade.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "tf_player_grenade.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
const char *SpMp( void ) { return gpGlobals->maxClients > 1 ? "multiplayer" : "single-player"; }

void Line( const char *stage, bool ok, const char *fmt = "", ... )
{
	char buf[300];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	ALERT( at_console, "TFHOSTAGETEST %s %s: %s %s\n", SpMp(), stage, ok ? "ok" : "FAIL", buf );
}

struct Script
{
	bool active = false;
	char name[24] = {};
	int step = 0, which = 0;
	float at = 0.0f;
	EHANDLE hostage, sf, rebel;
	float hp0 = 0.0f;
	int voices0 = 0;
	char note[160] = {};
} g_s;

CNpcHostage *HostageN( int n )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int count = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	return n >= 0 && n < count ? dynamic_cast<CNpcHostage *>( ents[n] ) : nullptr;
}

CBasePlayer *BotOfTeam( tf_teams::Team t )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == t && ( p->pev->flags & FL_FAKECLIENT ))
			return p;
	}
	return nullptr;
}

// every other bot waits (paused), every player lives (god mode): the stage owns the scene
void Prepare( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !p || !p->IsPlayer() || !p->IsAlive())
			continue;
		if( CTfBot *b = tf_bot_manager::Find( i ))
		{
			b->SetPaused( true );
			b->SetStand( true );
		}
		p->pev->flags |= FL_GODMODE | FL_NOTARGET;
	}
	CVAR_SET_FLOAT( "mp_friendlyfire", 0.0f );
}

void Hold( CBasePlayer *pl, const char *code )
{
	pl->RemoveAllItems( FALSE );
	if( const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code ))
	{
		pl->TF_GiveWeapon( *e );
		pl->SelectItem( e->classname, tf_weapon_switch::How::Instant );
	}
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

// the player stands dist u from the hostage on a clear line (eye to the hostage's head and chest), starting at the angle startDeg, and looks at it
bool Place( CBasePlayer *pl, CNpcHostage *h, float dist, float startDeg )
{
	const Vector hEye = h->pev->origin + h->pev->view_ofs;
	for( int k = 0; k < 72; k++ )
	{
		const float r = ( startDeg + k * 5.0f ) / kRad2Deg;
		Vector o;
		if( !FloorSpot( h->pev->origin + Vector( cosf( r ), sinf( r ), 0 ) * dist, pl, o ))
			continue;
		bool clear = true;
		const float zs[2] = { 28.0f, 0.0f };
		for( int z = 0; z < 2 && clear; z++ )
		{
			TraceResult tr;
			UTIL_TraceLine( hEye, o + Vector( 0, 0, zs[z] ), ignore_monsters, h->edict(), &tr );
			clear = tr.flFraction >= 1.0f;
		}
		if( !clear )
			continue;
		UTIL_SetOrigin( pl, o );
		pl->pev->velocity = g_vecZero;
		const Vector eye = o + pl->pev->view_ofs;
		const Vector to = ( h->pev->origin + Vector( 0, 0, 30 )) - eye;
		const float yaw = atan2f( to.y, to.x ) * kRad2Deg;
		const float horiz = sqrtf( to.x * to.x + to.y * to.y );
		const float pitch = -atan2f( to.z, horiz ) * kRad2Deg;
		if( CTfBot *b = tf_bot_manager::Find( pl->entindex()))
		{
			b->SetView( yaw );
			b->SetViewPitch( pitch );
		}
		pl->pev->angles = Vector( pitch, yaw, 0 );
		pl->pev->v_angle = pl->pev->angles;
		pl->pev->fixangle = 1;
		return true;
	}
	return false;
}

float FloorZ( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 80 ), p - Vector( 0, 0, 400 ), ignore_monsters, nullptr, &tr );
	return tr.flFraction >= 1.0f ? -99999.0f : tr.vecEndPos.z;
}

// a floor spot within 12 m of the hostage that is a stair (the floor rises and falls in small steps around it) or a ledge edge (a drop of 40 u or more within 24 u)
bool FindSurface( CNpcHostage *h, bool ledge, Vector &out )
{
	const Vector c = h->pev->origin;
	float bestScore = 0.0f;
	bool found = false;
	for( float dx = -480.0f; dx <= 480.0f; dx += 16.0f )
		for( float dy = -480.0f; dy <= 480.0f; dy += 16.0f )
		{
			const Vector p = c + Vector( dx, dy, 0 );
			const float z = FloorZ( p + Vector( 0, 0, 40 ));
			if( z < -90000.0f )
				continue;
			TraceResult tr;
			UTIL_TraceHull( Vector( p.x, p.y, z + 37 ), Vector( p.x, p.y, z + 37 ), ignore_monsters, human_hull, nullptr, &tr );
			if( tr.fStartSolid || tr.fAllSolid || fabsf( z - c.z ) > 220.0f )
				continue;
			float lowest = z, highest = z;
			int steps = 0;
			const float off[4][2] = { { 24, 0 }, { -24, 0 }, { 0, 24 }, { 0, -24 } };
			for( int k = 0; k < 4; k++ )
			{
				const float nz = FloorZ( Vector( p.x + off[k][0], p.y + off[k][1], z + 40 ));
				if( nz > -90000.0f && fabsf( nz - z ) >= 4.0f )
					steps++;
				if( nz < lowest ) lowest = nz;
				if( nz > highest ) highest = nz;
			}
			float score = 0.0f;
			if( ledge )
			{
				// the spot itself is the high side, 8 u inside the edge; the drop beside it is 40 u or more
				if( z - lowest >= 40.0f && z - lowest < 200.0f && highest - z < 4.0f )
					score = z - lowest;
			}
			else if( steps >= 2 && highest - lowest >= 8.0f && highest - lowest <= 40.0f )
				score = steps * 10.0f - ( highest - lowest ) * 0.1f;
			if( score > bestScore )
			{
				bestScore = score;
				out = Vector( p.x, p.y, z + 1.0f );
				found = true;
			}
		}
	return found;
}

void Finish( const char *stage, bool ok, const char *fmt = "", ... )
{
	char buf[300];
	va_list ap;
	va_start( ap, fmt );
	vsnprintf( buf, sizeof( buf ), fmt, ap );
	va_end( ap );
	Line( stage, ok, "%s", buf );
	g_s.active = false;
}

void Begin( const char *name, float after )
{
	g_s = Script();
	g_s.active = true;
	strncpy( g_s.name, name, sizeof( g_s.name ) - 1 );
	g_s.at = gpGlobals->time + after;
}

CNpcHostage *Live( void )
{
	CNpcHostage *h = g_s.hostage ? dynamic_cast<CNpcHostage *>( (CBaseEntity *)g_s.hostage ) : nullptr;
	return h && h->pev->deadflag == DEAD_NO ? h : nullptr;
}
}

namespace tf_hostage_test
{
void Think( void )
{
	if( !g_s.active || gpGlobals->time < g_s.at )
		return;
	const char *name = g_s.name;
	CNpcHostage *h = Live();
	CBasePlayer *sf = g_s.sf ? (CBasePlayer *)(CBaseEntity *)g_s.sf : nullptr, *rb = g_s.rebel ? (CBasePlayer *)(CBaseEntity *)g_s.rebel : nullptr;
	if( strcmp( name, "death-floor" ) && !h )
	{
		Finish( name, false, "the hostage died or is gone" );
		return;
	}
	if( !strcmp( name, "react" ))
	{
		if( g_s.step == 0 )
		{
			const bool yielding = h->GetState() == CNpcHostage::State::Yielding;
			const int said = h->DevVoiceCount();
			snprintf( g_s.note, sizeof( g_s.note ), "sf: state=%s voice=%s", CNpcHostage::StateName( h->GetState()), said > 0 ? h->DevLastVoice() : "(silent)" );
			g_s.which = yielding ? 1 : 0;
			g_s.voices0 = said;
			if( !rb || !Place( rb, h, 5.0f * tf_hostage_rules::kInchesPerMeter, 200.0f ))
			{
				Finish( name, false, "%s; no spot for the Rebel bot", g_s.note );
				return;
			}
			g_s.step = 1;
			g_s.at = gpGlobals->time + 3.5f;
			return;
		}
		const bool scared = h->GetState() == CNpcHostage::State::Scared;
		Finish( name, g_s.which == 1 && scared, "%s; rebel: state=%s voice=%s", g_s.note, CNpcHostage::StateName( h->GetState()), h->DevVoiceCount() > g_s.voices0 ? h->DevLastVoice() : "(silent)" );
		return;
	}
	if( !strcmp( name, "aim" ))
	{
		if( g_s.step == 0 )
		{
			g_s.which = h->GetState() == CNpcHostage::State::Scared ? 1 : 0;
			snprintf( g_s.note, sizeof( g_s.note ), "pistol: state=%s", CNpcHostage::StateName( h->GetState()));
			Hold( sf, "knife" );
			g_s.step = 1;
			g_s.at = gpGlobals->time + 1.5f;
			return;
		}
		const bool calm = h->GetState() != CNpcHostage::State::Scared;
		Finish( name, g_s.which == 1 && calm, "%s; knife: state=%s", g_s.note, CNpcHostage::StateName( h->GetState()));
		return;
	}
	if( !strcmp( name, "damage" ))
	{
		static const struct { const char *kind; int bits; } kRows[] = { { "bullet", DMG_BULLET }, { "explosion", DMG_BLAST }, { "concussion", DMG_SONIC }, { "melee", DMG_SLASH }, { "other", DMG_FALL } };
		if( g_s.step > 0 )
		{
			const int k = g_s.step - 1;
			const float drop = g_s.hp0 - h->pev->health;
			Line( "damage-step", fabsf( drop - 10.0f ) < 0.01f, "kind=%s attacker=%s hp=%.0f->%.0f state=%s", kRows[k].kind, ( k % 2 ) ? "special-force" : "rebel", g_s.hp0, h->pev->health, CNpcHostage::StateName( h->GetState()));
			if( fabsf( drop - 10.0f ) >= 0.01f )
				g_s.which++;
		}
		if( g_s.step >= 5 )
		{
			Finish( name, g_s.which == 0 && h->pev->health > 0.0f, "five kinds, hp 100->%.0f, failures=%d", h->pev->health, g_s.which );
			return;
		}
		CBasePlayer *who = ( g_s.step % 2 ) ? sf : rb;
		g_s.hp0 = h->pev->health;
		h->TakeDamage( who ? who->pev : VARS( INDEXENT( 0 )), who ? who->pev : VARS( INDEXENT( 0 )), 10.0f, kRows[g_s.step].bits );
		g_s.step++;
		g_s.at = gpGlobals->time + 1.5f;
		return;
	}
	if( !strcmp( name, "frag" ))
	{
		const float hp = h->pev->health;
		Finish( name, hp < g_s.hp0 && hp > 0.0f && h->pev->deadflag == DEAD_NO, "hp %.0f->%.0f state=%s", g_s.hp0, hp, CNpcHostage::StateName( h->GetState()));
		return;
	}
	if( !strcmp( name, "flash" ))
	{
		if( g_s.step == 0 )
		{
			g_s.which = h->GetState() == CNpcHostage::State::Blinded ? 1 : 0;
			snprintf( g_s.note, sizeof( g_s.note ), "blinded=%d left=%.1fs hp %.0f->%.0f voice=%s", g_s.which, h->DevBlindLeft(), g_s.hp0, h->pev->health, h->DevVoiceCount() > g_s.voices0 ? h->DevLastVoice() : "(silent)" );
			g_s.step = 1;
			g_s.at = gpGlobals->time + h->DevBlindLeft() + 1.0f;
			return;
		}
		Finish( name, g_s.which == 1 && h->GetState() != CNpcHostage::State::Blinded, "%s; after the effect time: state=%s", g_s.note, CNpcHostage::StateName( h->GetState()));
		return;
	}
	if( !strcmp( name, "voice" ))
	{
		const bool oneLine = h->DevVoiceCount() - g_s.voices0 <= 1;
		Finish( name, oneLine, "two hits 0.1 s apart: voice lines=%d (at most 1 within the 3 s gap)", h->DevVoiceCount() - g_s.voices0 );
		return;
	}
	if( !strcmp( name, "death-floor" ))
	{
		CBaseEntity *e = g_s.hostage;
		CNpcHostage *dead = e ? dynamic_cast<CNpcHostage *>( e ) : nullptr;
		if( !dead )
		{
			Finish( name, false, "the corpse is gone" );
			return;
		}
		const float rest = dead->DevRestClearance();
		const float floorZ = FloorZ( dead->pev->origin + Vector( 0, 0, 8 ));
		Finish( name, dead->pev->deadflag != DEAD_NO && rest > -2.5f && rest < 2.5f, "case=%s deadflag=%d rest-clearance=%.2f origin-z-above-floor=%.1f (TFNPC corpse lines above)", g_s.note, dead->pev->deadflag, rest, dead->pev->origin.z - floorZ );
		return;
	}
}

bool Run( const char *what )
{
	const bool react = !strcmp( what, "react" ), aim = !strcmp( what, "aim" ), damage = !strcmp( what, "damage" ), frag = !strcmp( what, "frag" ), flash = !strcmp( what, "flash" ), voice = !strcmp( what, "voice" );
	if( !react && !aim && !damage && !frag && !flash && !voice && strncmp( what, "death-floor", 11 ))
		return false;
	CNpcHostage *h = HostageN( 0 );
	if( !h )
	{
		Line( what, false, "needs a living hostage" );
		return true;
	}
	Prepare();
	CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel );
	h->DevForgetAnnounced();
	h->pev->health = h->pev->max_health;
	if( react || aim )
	{
		if( !sf || ( react && !rb ))
		{
			Line( what, false, "needs a living Special Force bot%s", react ? " and a Rebel bot" : "" );
			return true;
		}
		Begin( what, 0.8f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		Hold( sf, react ? "knife" : "hk-usp" );
		if( rb )
			Hold( rb, "knife" );
		if( !Place( sf, h, ( react ? 5.0f : 8.0f ) * tf_hostage_rules::kInchesPerMeter, 20.0f ))
		{
			Finish( what, false, "no clear spot for the Special Force bot" );
			return true;
		}
		return true;
	}
	if( damage || voice )
	{
		Begin( what, 0.3f );
		g_s.hostage = h;
		g_s.sf = sf;
		g_s.rebel = rb;
		g_s.voices0 = h->DevVoiceCount();
		if( voice )
		{
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 5.0f, DMG_BULLET );
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 5.0f, DMG_BULLET );
			g_s.at = gpGlobals->time + 0.2f;
		}
		return true;
	}
	if( frag )
	{
		const tf_grenade::Def *d = tf_grenade::DefFor( WEAPON_M61 );
		if( !d )
		{
			Line( what, false, "no M61 row" );
			return true;
		}
		const Vector hc = h->pev->origin + Vector( 0, 0, 30 );
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			const Vector centre = hc + Vector( cosf( r ), sinf( r ), 0 ) * ( 0.6f * d->blastRadius );
			TraceResult tr;
			UTIL_TraceLine( centre, hc, ignore_monsters, h->edict(), &tr );
			if( tr.flFraction < 1.0f || UTIL_PointContents( centre ) == CONTENTS_SOLID )
				continue;
			Begin( what, 0.6f );
			g_s.hostage = h;
			g_s.hp0 = h->pev->health;
			CPlayerGrenade *gr = CPlayerGrenade::Throw( NULL, *d, centre, g_vecZero, 1.5f, "test" );
			gr->pev->movetype = MOVETYPE_NONE;
			gr->Detonate();
			return true;
		}
		Line( what, false, "no clear spot for the blast" );
		return true;
	}
	if( flash )
	{
		const tf_grenade::Def *d = tf_grenade::DefFor( WEAPON_FLASHBANG );
		if( !d )
		{
			Line( what, false, "no flashbang row" );
			return true;
		}
		const Vector hc = h->pev->origin + Vector( 0, 0, 30 );
		for( int k = 0; k < 72; k++ )
		{
			const float r = k * 5.0f / kRad2Deg;
			const Vector centre = hc + Vector( cosf( r ), sinf( r ), 0 ) * ( 4.0f * tf_hostage_rules::kInchesPerMeter );
			TraceResult tr;
			UTIL_TraceLine( centre, hc, ignore_monsters, h->edict(), &tr );
			if( tr.flFraction < 1.0f || UTIL_PointContents( centre ) == CONTENTS_SOLID )
				continue;
			Begin( what, 0.4f );
			g_s.hostage = h;
			g_s.hp0 = h->pev->health;
			g_s.voices0 = h->DevVoiceCount();
			CPlayerGrenade *gr = CPlayerGrenade::Throw( NULL, *d, centre, g_vecZero, 1.5f, "test" );
			gr->pev->movetype = MOVETYPE_NONE;
			gr->Detonate();
			return true;
		}
		Line( what, false, "no clear spot for the flash" );
		return true;
	}
	// death-floor <case>
	const char *which = CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "stand";
	Vector spot = h->pev->origin;
	if( !strcmp( which, "air" ))
		spot.z += 60.0f;
	else if( !strcmp( which, "stairs" ) || !strcmp( which, "ledge" ))
	{
		if( !FindSurface( h, !strcmp( which, "ledge" ), spot ))
		{
			Line( what, false, "case=%s: no such spot within 12 m of the hostage", which );
			return true;
		}
	}
	else if( strcmp( which, "stand" ))
	{
		Line( what, false, "unknown case %s (stand air stairs ledge)", which );
		return true;
	}
	if( strcmp( which, "stand" ))
	{
		UTIL_SetOrigin( h, spot );
		h->pev->velocity = g_vecZero;
		h->pev->flags &= ~FL_ONGROUND;
	}
	ALERT( at_console, "TFHOSTAGETEST %s death-floor: case=%s killed at (%.0f %.0f %.0f) ent=%d\n", SpMp(), which, spot.x, spot.y, spot.z, h->entindex());
	Begin( "death-floor", 5.0f );
	g_s.hostage = h;
	strncpy( g_s.note, which, sizeof( g_s.note ) - 1 );
	h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
	return true;
}

static void Cmd_Info_f( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	for( int i = 0; i < n; i++ )
		if( CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] ))
			ALERT( at_console, "TFHOSTAGE info ent=%d trait=%s state=%s hp=%.0f origin=(%.0f %.0f %.0f) voices=%d seq=%d\n", h->entindex(), tf_hostage_rules::TraitName( h->TraitOf()), CNpcHostage::StateName( h->GetState()),
				h->pev->health, h->pev->origin.x, h->pev->origin.y, h->pev->origin.z, h->DevVoiceCount(), h->pev->sequence );
	if( n == 0 )
		ALERT( at_console, "TFHOSTAGE info: no living hostage\n" );
}

static void Cmd_Camera_f( void )
{
	const bool on = CMD_ARGC() < 2 || atoi( CMD_ARGV( 1 )) != 0;
	CNpcHostage::DevIgnoreHost( on );
	ALERT( at_console, "TFHOSTAGE camera: the hostages %s the host\n", on ? "ignore" : "notice" );
}

static void Cmd_Trait_f( void )
{
	tf_hostage_rules::Trait t;
	if( CMD_ARGC() < 3 || !tf_hostage_rules::TraitFromName( CMD_ARGV( 2 ), t ))
	{
		ALERT( at_console, "usage: tf_dev_hostage_trait <entity index|all> <coward|neutral|brave>\n" );
		return;
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	const bool all = !strcmp( CMD_ARGV( 1 ), "all" );
	const int idx = atoi( CMD_ARGV( 1 ));
	int set = 0;
	for( int i = 0; i < n; i++ )
		if( CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] ))
			if( all || h->entindex() == idx )
			{
				h->DevSetTrait( t );
				set++;
			}
	ALERT( at_console, "TFHOSTAGE trait forced to %s on %d hostage(s)\n", tf_hostage_rules::TraitName( t ), set );
}

void RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_info", Cmd_Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_trait", Cmd_Trait_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_camera", Cmd_Camera_f );
}
}
#endif
