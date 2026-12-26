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
#include "tf_bullets.h"
#include "tf_occlusion.h"
#include "nav/tf_nav_world.h"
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
	// P15cm.3
	EHANDLE sf2, host;
	char res[4][16] = {};
	int flags = 0, n = 0;
	float t0 = 0.0f, hp1 = 0.0f;
	Vector spot, sx;
} g_s;

CNpcHostage *HostageN( int n )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int count = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	return n >= 0 && n < count ? dynamic_cast<CNpcHostage *>( ents[n] ) : nullptr;
}

int tf_occlusion_last( int host, int ent ) { return TF_Occlusion_LastDecision( host, ent ); }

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
bool Place( CBasePlayer *pl, CNpcHostage *h, float dist, float startDeg, bool needCrosshair = false )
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
		if( needCrosshair && CNpcHostage::UnderCrosshair( pl ) != h )
			continue;	// glass, a window or a rail on the line: the next angle
		return true;
	}
	return false;
}

// Place, then check that the crosshair of the player really hits the hostage (glass, a window or a thin wall can sit on the line): another start angle when it does not
bool PlaceClear( CBasePlayer *pl, CNpcHostage *h, float dist, float startDeg )
{
	return Place( pl, h, dist, startDeg, true );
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
	tf_hostage_server::SetForcedRoll( -1.0f );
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

namespace
{
// tf_dev_hostage_cam <n|off> [dist 220] [yaw 40] [height 90]: the (human) host is a camera that keeps hostage n in view from dist u away, yaw degrees off the hostage's own heading, height u above its feet
// (screenshots of a following hostage; the camera stops short of a wall); the host should be in noclip
int g_leadRoute[1024], g_leadCount = 0, g_leadIdx = 0;	// the lead stage: the walkable route (the hostage's own ability) the leader walks node by node
struct Cam { bool on = false; int n = 0; float dist = 220.0f, yaw = 40.0f, height = 90.0f; } g_cam;

void UpdateCamera( void )
{
	if( !g_cam.on )
		return;
	CNpcHostage *h = HostageN( g_cam.n );
	CBasePlayer *host = nullptr;
	for( int i = 1; i <= gpGlobals->maxClients && i < 33 && !host; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && !( p->pev->flags & FL_FAKECLIENT ))
			host = p;
	}
	if( !h || !host )
		return;
	const float a = ( h->pev->angles.y + 180.0f + g_cam.yaw ) / kRad2Deg;	// behind the hostage, turned by yaw
	const Vector target = h->pev->origin + Vector( 0, 0, 48 );
	Vector want = h->pev->origin + Vector( cosf( a ) * g_cam.dist, sinf( a ) * g_cam.dist, g_cam.height );
	TraceResult tr;
	UTIL_TraceLine( target, want, ignore_monsters, h->edict(), &tr );
	if( tr.flFraction < 1.0f )
		want = target + ( want - target ) * ( tr.flFraction * 0.92f );
	const Vector to = target - want;
	const float yaw = atan2f( to.y, to.x ) * kRad2Deg, pitch = -atan2f( to.z, sqrtf( to.x * to.x + to.y * to.y )) * kRad2Deg;
	UTIL_SetOrigin( host, want );
	host->pev->velocity = g_vecZero;
	host->pev->angles = host->pev->v_angle = Vector( pitch, yaw, 0 );
	host->pev->fixangle = 1;
}
}

namespace tf_hostage_test
{
void Think( void )
{
	UpdateCamera();
	if( !g_s.active || gpGlobals->time < g_s.at )
		return;
	const char *name = g_s.name;
	CNpcHostage *h = Live();
	CBasePlayer *sf = g_s.sf ? (CBasePlayer *)(CBaseEntity *)g_s.sf : nullptr, *rb = g_s.rebel ? (CBasePlayer *)(CBaseEntity *)g_s.rebel : nullptr;
	if( strcmp( name, "death-floor" ) && strcmp( name, "lead" ) && !h )
	{
		Finish( name, false, "the hostage died or is gone" );
		return;
	}
	if( !strcmp( name, "mem-backaway" ))
	{
		const CBasePlayer *from = sf;
		const float moved = ( h->pev->origin - g_s.spot ).Length2D();
		const float d0 = g_s.hp0, d1 = from ? ( h->pev->origin - from->pev->origin ).Length2D() : 0.0f;
		Finish( name, from && moved >= 60.0f && d1 > d0 + 40.0f, "the refused SF bot stood %.1f m away: the hostage moved %.1f m, now %.1f m from him (3 m wanted)", d0 / tf_hostage_rules::kInchesPerMeter,
			moved / tf_hostage_rules::kInchesPerMeter, d1 / tf_hostage_rules::kInchesPerMeter );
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
	// ---- P15cm.3 stages ----
	if( !strncmp( name, "call-", 5 ))
	{
		tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Neutral;
		tf_hostage_rules::TraitFromName( name + 5, t );
		const bool coward = t == tf_hostage_rules::Trait::Coward;
		if( !sf )
		{
			Finish( name, false, "the caller is gone" );
			return;
		}
		switch( g_s.step )
		{
		case 0:	// 10 m, a failing roll
			g_s.flags = CNpcHostage::UnderCrosshair( sf ) == h ? 1 : 0;
			if( !g_s.flags )
			{
				TraceResult tr;
				UTIL_MakeVectors( sf->pev->v_angle );
				UTIL_TraceLine( sf->EyePosition(), sf->EyePosition() + gpGlobals->v_forward * 600.0f, dont_ignore_monsters, sf->edict(), &tr );
				ALERT( at_console, "TFHOSTAGETEST %s %s: crosshair missed: hit=%s ent=%d frac=%.2f hostage=%d at dist %.0f u\n", SpMp(), name, !FNullEnt( tr.pHit ) ? STRING( tr.pHit->v.classname ) : "nothing", !FNullEnt( tr.pHit ) ? ENTINDEX( tr.pHit ) : 0, tr.flFraction,
					h->entindex(), ( h->pev->origin - sf->pev->origin ).Length());
			}
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf, true );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.flags |= h->Following() ? 2 : 0;
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.6f;
			return;
		case 1:	// 10 m, a winning roll
			h->DevResetCall();
			tf_hostage_server::SetForcedRoll( 0.0f );
			h->Call( sf, true );
			strncpy( g_s.res[1], h->DevLastCall(), 15 );
			g_s.flags |= h->Following() ? 4 : 0;
			g_s.step = 2;
			g_s.at = gpGlobals->time + 0.6f;
			return;
		case 2:	// 1.7 m (74.6 u from the eye to the body centre): a failing roll, which the 2 m rule ignores
			h->DevResetCall();
			if( !Place( sf, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 100.0f ))
			{
				Finish( name, false, "no spot at 1.7 m" );
				return;
			}
			tf_hostage_server::SetForcedRoll( 0.99f );
			g_s.step = 3;
			g_s.at = gpGlobals->time + 0.4f;
			return;
		default:
			h->Call( sf, true );
			strncpy( g_s.res[2], h->DevLastCall(), 15 );
			g_s.flags |= h->Following() ? 8 : 0;
			tf_hostage_server::SetForcedRoll( -1.0f );
			const bool ok = ( g_s.flags & 1 ) && !strcmp( g_s.res[2], "follow" ) && ( g_s.flags & 8 )
				&& ( coward ? ( !strcmp( g_s.res[0], "yield" ) && !strcmp( g_s.res[1], "yield" ) && !( g_s.flags & 6 ))
					    : ( !strcmp( g_s.res[0], "roll-failed" ) && !( g_s.flags & 2 ) && !strcmp( g_s.res[1], "follow" ) && ( g_s.flags & 4 )));
			Finish( name, ok, "crosshair=%d | 10 m roll 0.99: %s following=%d | 10 m roll 0.00: %s following=%d | 1.7 m roll 0.99: %s following=%d", g_s.flags & 1, g_s.res[0], ( g_s.flags >> 1 ) & 1, g_s.res[1], ( g_s.flags >> 2 ) & 1,
				g_s.res[2], ( g_s.flags >> 3 ) & 1 );
			return;
		}
	}
	if( !strcmp( name, "stop" ))
	{
		if( g_s.step == 0 )
		{
			h->Call( sf, true );	// the forced roll 0
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.8f;
			return;
		}
		if( g_s.step == 1 )
		{
			g_s.hp0 = h->pev->origin.x;
			h->Call( sf, true );	// the leader's second Use
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.step = 2;
			g_s.at = gpGlobals->time + 0.8f;
			return;
		}
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, g_s.which == 1 && !strcmp( g_s.res[0], "stop" ) && !h->Following() && h->GetState() != CNpcHostage::State::Following && h->CurrentMove() == tf_hostage_rules::FollowMove::Stand,
			"followed=%d, second Use: %s, then following=%d state=%s move=%s", g_s.which, g_s.res[0], h->Following() ? 1 : 0, CNpcHostage::StateName( h->GetState()), tf_hostage_rules::FollowMoveName( h->CurrentMove()));
		return;
	}
	if( !strcmp( name, "takeover" ))
	{
		CBasePlayer *sf2 = g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : nullptr;
		if( !sf2 )
		{
			Finish( name, false, "the second member is gone" );
			return;
		}
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() && h->Leader() == sf ? 1 : 0;
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.3f;
			return;
		}
		if( !PlaceClear( sf2, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 140.0f ))	// the hostage walks to its leader: the second member steps up to it and calls in the same frame
		{
			Finish( name, false, "no spot for the second member" );
			return;
		}
		tf_hostage_server::SetForcedRoll( 0.99f );
		h->Call( sf2, true );
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, g_s.which == 1 && !strcmp( h->DevLastCall(), "follow" ) && h->Leader() == sf2, "first leader=%d, second member (1.7 m): %s, leader now %d (the second member is %d)", g_s.which, h->DevLastCall(), h->Leader() ? h->Leader()->entindex() : 0, sf2->entindex());
		return;
	}
	if( !strcmp( name, "rebel-use" ))
	{
		if( g_s.step == 0 )
		{
			h->Call( rb, true );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.step = 1;
			g_s.at = gpGlobals->time + 0.4f;
			return;
		}
		Finish( name, !strcmp( g_s.res[0], "scared" ) && h->GetState() == CNpcHostage::State::Scared && !h->Following(), "a Rebel's Use: %s, state=%s following=%d", g_s.res[0], CNpcHostage::StateName( h->GetState()), h->Following() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "lock" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf, true );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.hp0 = h->DevLockLeft( sf->entindex());
			g_s.t0 = now;
			g_s.step = 1;
			g_s.at = now + 4.0f;
			return;
		}
		if( g_s.step == 1 )
		{
			tf_hostage_server::SetForcedRoll( 0.0f );
			h->Call( sf, true );
			strncpy( g_s.res[1], h->DevLastCall(), 15 );
			g_s.flags = h->Following() ? 1 : 0;
			g_s.step = 2;
			g_s.at = g_s.t0 + 5.1f;
			return;
		}
		h->Call( sf, true );
		strncpy( g_s.res[2], h->DevLastCall(), 15 );
		tf_hostage_server::SetForcedRoll( -1.0f );
		Finish( name, !strcmp( g_s.res[0], "roll-failed" ) && !strcmp( g_s.res[1], "locked" ) && !g_s.flags && !strcmp( g_s.res[2], "follow" ) && h->Following(),
			"t=0 roll 0.99: %s (lock %.1f s); t=4.0 roll 0.00: %s following=%d; t=5.1 roll 0.00: %s following=%d", g_s.res[0], g_s.hp0, g_s.res[1], g_s.flags, g_s.res[2], h->Following() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "gunfight-coward" ))
	{
		const float now = gpGlobals->time;
		const Vector fightEye = g_s.spot;
		if( g_s.step == 0 )
		{
			g_s.hp0 = h->pev->origin.x;	// where it stood
			g_s.sx = h->pev->origin;
			g_s.step = 1;
			g_s.n = 0;
		}
		if( g_s.step == 1 )
		{
			tf_hostage_server::NoteShot( fightEye );	// a gunfight 8 m away: a shot and its impact, five times 0.3 s apart
			tf_hostage_server::NoteImpact( h->pev->origin + Vector( 0, 0, 30 ) + ( fightEye - h->pev->origin ).Normalize() * -96.0f );
			if( ++g_s.n >= 5 )
			{
				g_s.step = 2;
				g_s.at = now + 1.0f;
			}
			else
				g_s.at = now + 0.3f;
			return;
		}
		if( g_s.step == 2 )
		{
			snprintf( g_s.note, sizeof( g_s.note ), "after 1 s: state=%s cowering=%d", CNpcHostage::StateName( h->GetState()), h->Cowering() ? 1 : 0 );
			g_s.which = h->Cowering() ? 1 : 0;
			g_s.step = 3;
			g_s.at = now + 7.0f;
			return;
		}
		if( g_s.step == 3 )
		{
			TraceResult tr;
			UTIL_TraceLine( h->DevFightPos() + Vector( 0, 0, 48 ), h->CoverGoal() + Vector( 0, 0, 36 ), ignore_monsters, ignore_glass, nullptr, &tr );	// the rule of the cover pick: the fight position + 48 u to the spot + 36 u
			g_s.flags = tr.flFraction < 1.0f ? 1 : 0;	// hidden from the fight
			g_s.hp1 = ( h->pev->origin - g_s.sx ).Length();
			snprintf( g_s.note + strlen( g_s.note ), sizeof( g_s.note ) - strlen( g_s.note ), "; at cover: state=%s hasCover=%d moved=%.0f u hidden=%d", CNpcHostage::StateName( h->GetState()), h->HasCoverGoal() ? 1 : 0, g_s.hp1, g_s.flags );
			g_s.which |= ( h->GetState() == CNpcHostage::State::Cowering && h->HasCoverGoal() && g_s.flags && g_s.hp1 < 15.0f * tf_hostage_rules::kInchesPerMeter + 40.0f && g_s.hp1 > 40.0f ) ? 2 : 0;
			if( !Place( sf, h, 1.7f * tf_hostage_rules::kInchesPerMeter, 100.0f ))
			{
				Finish( name, false, "%s; no spot for the call", g_s.note );
				return;
			}
			g_s.step = 4;
			g_s.at = now + 0.5f;
			return;
		}
		if( g_s.step == 4 )
		{
			tf_hostage_server::SetForcedRoll( 0.99f );
			h->Call( sf, true );
			tf_hostage_server::SetForcedRoll( -1.0f );
			strncpy( g_s.res[0], h->DevLastCall(), 15 );
			g_s.step = 5;
			g_s.at = now + 2.0f;
			return;
		}
		Finish( name, g_s.which == 3 && !strcmp( g_s.res[0], "follow" ) && h->Following() && !h->Cowering(), "%s; Use at 1.7 m: %s, then following=%d cowering=%d", g_s.note, g_s.res[0], h->Following() ? 1 : 0, h->Cowering() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "gunfight-neutral" ))
	{
		const float now = gpGlobals->time;
		CBasePlayer *sf2 = g_s.sf2 ? (CBasePlayer *)(CBaseEntity *)g_s.sf2 : nullptr;
		const Vector fightEye = g_s.spot;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );	// the forced roll 0 (and 1.7 m anyway)
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.n = 0;
			g_s.at = now + 0.6f;
			return;
		}
		if( g_s.step == 1 )
		{
			tf_hostage_server::NoteShot( fightEye );
			tf_hostage_server::NoteImpact( fightEye + Vector( 0, 0, -20 ));
			if( ++g_s.n >= 4 )
			{
				g_s.t0 = now;
				g_s.step = 2;
				g_s.at = now + 0.4f;
			}
			else
				g_s.at = now + 0.3f;
			return;
		}
		if( g_s.step == 2 )
		{
			g_s.flags = h->PausedByFight() && h->GetState() == CNpcHostage::State::Paused ? 1 : 0;
			snprintf( g_s.note, sizeof( g_s.note ), "following=%d, a gunfight 8 m away: state=%s paused=%d move=%s", g_s.which, CNpcHostage::StateName( h->GetState()), h->PausedByFight() ? 1 : 0, tf_hostage_rules::FollowMoveName( h->CurrentMove()));
			if( sf2 && Place( sf2, h, 10.0f * tf_hostage_rules::kInchesPerMeter, 200.0f ))
			{
				tf_hostage_server::NoteShot( fightEye );	// the fight goes on while the second member calls
				tf_hostage_server::SetForcedRoll( 0.0f );
				h->Call( sf2, true );
				tf_hostage_server::SetForcedRoll( -1.0f );
				strncpy( g_s.res[0], h->DevLastCall(), 15 );
				g_s.t0 = now;
			}
			else
				strncpy( g_s.res[0], "(no caller)", 15 );
			g_s.step = 3;
			g_s.at = now + 5.0f;
			return;
		}
		Finish( name, g_s.which == 1 && g_s.flags == 1 && !strcmp( g_s.res[0], "gunfight" ) && h->Following() && !h->PausedByFight() && h->GetState() == CNpcHostage::State::Following,
			"%s; a call during it: %s; 5 s later: state=%s paused=%d", g_s.note, g_s.res[0], CNpcHostage::StateName( h->GetState()), h->PausedByFight() ? 1 : 0 );
		return;
	}
	if( !strcmp( name, "leader-dead" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.at = now + 1.0f;
			return;
		}
		if( g_s.step == 1 )
		{
			sf->pev->flags &= ~FL_GODMODE;
			sf->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );
			g_s.sx = h->pev->origin;
			g_s.step = 2;
			g_s.at = now + 0.6f;
			return;
		}
		const float moved = ( h->pev->origin - g_s.sx ).Length();
		Finish( name, g_s.which == 1 && !sf->IsAlive() && !h->Following() && h->CurrentMove() == tf_hostage_rules::FollowMove::Stand && moved < 24.0f,
			"followed=%d, the leader died: following=%d move=%s state=%s moved=%.0f u in 0.6 s", g_s.which, h->Following() ? 1 : 0, tf_hostage_rules::FollowMoveName( h->CurrentMove()), CNpcHostage::StateName( h->GetState()), moved );
		return;
	}
	if( !strcmp( name, "lead" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.hp0 = sf->pev->frags;
			CTfBot *b = tf_bot_manager::Find( sf->entindex());
			Vector zc;
			int node = -1, from = -1;
			g_leadCount = g_leadIdx = 0;
			if( b && tf_hostage_server::ZoneCentre( 0, zc ) && tf_nav_world::Loaded())
			{
				// a human leads along a way the hostage can walk: the leader walks the route the hostage's own search finds (walk and run links, no kNodeNoHostage node), node by node
				node = tf_nav_world::NearestReachableNode( Vector( zc.x, zc.y, zc.z - 60.0f ), tf_nav::kAbilityFootOnly, nullptr );
				from = tf_nav_world::NearestReachableNode( h->FeetPos(), tf_nav::kAbilityFootOnly, h->edict());
				tf_nav::Path *p = new tf_nav::Path();
				tf_nav_world::ResetSearchBudget();
				if( tf_nav_world::FindPath( from, node, tf_nav::kAbilityFootOnly, nullptr, now, *p, h->DevLinkCost()) == tf_nav::SearchResult::Found )
				{
					for( int i = 0; i < p->count && i < 1024; i++ )
						g_leadRoute[g_leadCount++] = p->nodes[i];
				}
				delete p;
			}
			if( !g_s.which || !b || node < 0 || g_leadCount < 2 )
			{
				Finish( name, false, "followed=%d bot=%d zone-node=%d route-nodes=%d", g_s.which, b ? 1 : 0, node, g_leadCount );
				return;
			}
			g_leadIdx = 1;
			ALERT( at_console, "TFHOSTAGETEST %s lead: the leader walks %d waypoints from node %d to the zone node %d\n", SpMp(), g_leadCount, from, node );
			g_s.t0 = now;
			g_s.hp1 = now;
			g_s.step = 1;
			g_s.at = now + 0.5f;
			return;
		}
		CBaseEntity *e = g_s.hostage;
		const bool gone = !e || ( e->pev->flags & FL_KILLME ) || e->pev->deadflag != DEAD_NO;
		const bool rescued = gone && tf_hostage_server::Counts().rescued > 0;
		if( !rescued && now - g_s.t0 < 150.0f && !( gone && !rescued ))
		{
			g_s.at = now;	// the leader moves every frame
			CNpcHostage *lh = dynamic_cast<CNpcHostage *>( e );
			if( g_leadIdx < g_leadCount )
			{
				// the leader walks the route at a man's run (147.5 u/s), node by node, as a human would lead: no bot AI, the bot is paused
				const tf_nav::Graph &gr = tf_nav_world::Graph();
				const Vector nf = tf_nav_world::ToVector( gr.At( g_leadRoute[g_leadIdx] ).floor ) + Vector( 0, 0, 36.0f );
				Vector d = nf - sf->pev->origin;
				const float flat = sqrtf( d.x * d.x + d.y * d.y ), step = 147.5f * gpGlobals->frametime;
				if( flat <= step )
				{
					UTIL_SetOrigin( sf, nf );
					g_leadIdx++;
				}
				else
				{
					const Vector org = sf->pev->origin + Vector( d.x / flat * step, d.y / flat * step, d.z / flat * step );
					UTIL_SetOrigin( sf, org );
					sf->pev->velocity = Vector( d.x / flat * 147.5f, d.y / flat * 147.5f, 0.0f );
					const float yaw = atan2f( d.y, d.x ) * kRad2Deg;
					sf->pev->angles = sf->pev->v_angle = Vector( 0, yaw, 0 );
					sf->pev->fixangle = 1;
					if( CTfBot *lb = tf_bot_manager::Find( sf->entindex()))
						lb->SetView( yaw );
				}
				if( g_leadIdx >= g_leadCount )
					sf->pev->velocity = g_vecZero;
			}
			if( now - g_s.hp1 >= 5.0f )
			{
				g_s.hp1 = now;
				ALERT( at_console, "TFHOSTAGETEST %s lead: ... %.0f s: waypoint %d of %d, hostage at (%.0f %.0f %.0f) state=%s move=%s, leader at (%.0f %.0f %.0f), %.1f m apart, leader %.1f m from the zone\n", SpMp(), now - g_s.t0, g_leadIdx, g_leadCount, e->pev->origin.x, e->pev->origin.y,
					e->pev->origin.z, lh ? CNpcHostage::StateName( lh->GetState()) : "?", lh ? tf_hostage_rules::FollowMoveName( lh->CurrentMove()) : "?", sf->pev->origin.x, sf->pev->origin.y, sf->pev->origin.z,
					( e->pev->origin - sf->pev->origin ).Length() / tf_hostage_rules::kInchesPerMeter, tf_hostage_server::ZoneDistance( sf->pev->origin ) / tf_hostage_rules::kInchesPerMeter );
			}
			return;
		}
		const tf_round_rules::HostageCounts c = tf_hostage_server::Counts();
		Finish( name, rescued && sf->pev->frags >= g_s.hp0 + 1.0f, "rescued=%d after %.1f s, the leader's frags %.0f -> %.0f, rescued-count=%d alive=%d", rescued ? 1 : 0, now - g_s.t0, g_s.hp0, sf->pev->frags, c.rescued, c.alive );
		if( rescued )
		{
			// the other hostages of the map are sent to the zone by their own leader (the rescue of every hostage ends the round): the same frame-by-frame rule, shortened for the test
			Vector zc;
			CBaseEntity *rest[tf_hostage_server::kMaxRecords];
			const int n = tf_hostage_server::HostageEntities( rest, tf_hostage_server::kMaxRecords );
			if( n > 0 && tf_hostage_server::ZoneCentre( 0, zc ))
				ALERT( at_console, "TFHOSTAGETEST %s lead: the other %d hostage(s) are sent to the zone to end the round\n", SpMp(), n );
			for( int i = 0; i < n; i++ )
				if( CNpcHostage *o = dynamic_cast<CNpcHostage *>( rest[i] ))
				{
					o->SetLeader( sf );
					UTIL_SetOrigin( o, zc );
				}
		}
		return;
	}
	if( !strcmp( name, "cull" ))
	{
		const float now = gpGlobals->time;
		CBasePlayer *host = g_s.host ? (CBasePlayer *)(CBaseEntity *)g_s.host : nullptr;
		if( !host )
		{
			Finish( name, false, "no human host" );
			return;
		}
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.at = now + 0.3f;
			return;
		}
		const int hostIdx = host->entindex(), ent = h->entindex();
		if( g_s.step == 1 )
		{
			// the host stands where a wall hides the following hostage (6 to 24 m), looking toward it
			const Vector c = h->pev->origin + Vector( 0, 0, 30 );
			bool placed = false;
			for( int r = 0; r < 18 && !placed; r++ )
				for( int k = 0; k < 72 && !placed; k++ )
				{
					const float dist = ( 6.0f + r ) * tf_hostage_rules::kInchesPerMeter, a = k * 5.0f / kRad2Deg;
					Vector o;
					if( !FloorSpot( h->pev->origin + Vector( cosf( a ), sinf( a ), 0 ) * dist, host, o ))
						continue;
					// hidden: no line from the eye (and from 24 u to each side of it) to the hostage's feet, centre and head
					const Vector eye = o + host->pev->view_ofs;
					const Vector fwd = ( c - eye ).Normalize(), side( -fwd.y, fwd.x, 0.0f );
					bool hidden = true;
					for( int vs = -1; vs <= 1 && hidden; vs++ )
						for( int ts = 0; ts < 3 && hidden; ts++ )
						{
							TraceResult tr2;
							UTIL_TraceLine( eye + side * ( 24.0f * vs ), h->pev->origin + Vector( 0, 0, ts == 0 ? 4.0f : ( ts == 1 ? 30.0f : 58.0f )), ignore_monsters, ignore_glass, nullptr, &tr2 );
							hidden = tr2.flFraction < 1.0f;
						}
					if( !hidden )
						continue;
					UTIL_SetOrigin( host, o );
					host->pev->velocity = g_vecZero;
					const Vector to = c - ( o + host->pev->view_ofs );
					host->pev->angles = host->pev->v_angle = Vector( 0, atan2f( to.y, to.x ) * kRad2Deg, 0 );
					host->pev->fixangle = 1;
					g_s.sx = o;
					placed = true;
				}
			if( !placed )
			{
				Finish( name, false, "no spot hidden from the hostage" );
				return;
			}
			g_s.step = 2;
			g_s.at = now + 1.2f;
			return;
		}
		if( g_s.step == 2 )
		{
			g_s.flags = tf_occlusion_last( hostIdx, ent );
			snprintf( g_s.note, sizeof( g_s.note ), "behind a wall (host at (%.0f %.0f %.0f), %.1f m): following hostage decision=%s", g_s.sx.x, g_s.sx.y, g_s.sx.z, ( g_s.sx - h->pev->origin ).Length() / tf_hostage_rules::kInchesPerMeter,
				g_s.flags == 0 ? "culled" : ( g_s.flags == 1 ? "shadow-only" : ( g_s.flags == 2 ? "sent" : "never decided" )));
			// the same hostage in the open: the host looks at it from 6 m
			if( !Place( host, h, 6.0f * tf_hostage_rules::kInchesPerMeter, 20.0f ))
			{
				Finish( name, false, "%s; no open spot", g_s.note );
				return;
			}
			g_s.step = 3;
			g_s.at = now + 1.0f;
			return;
		}
		const int open = tf_occlusion_last( hostIdx, ent );
		// the hostage that follows nobody: class 0, never decided (always sent)
		int idle = -2;
		CBaseEntity *rest[tf_hostage_server::kMaxRecords];
		const int n = tf_hostage_server::HostageEntities( rest, tf_hostage_server::kMaxRecords );
		for( int i = 0; i < n; i++ )
			if( rest[i] != h && !( (CNpcHostage *)rest[i] )->Following() )
				idle = tf_occlusion_last( hostIdx, rest[i]->entindex());
		Finish( name, g_s.which == 1 && g_s.flags == 0 && open == 2, "%s; in the open (6 m): %s; a hostage that follows nobody: %s", g_s.note, open == 2 ? "sent" : ( open == 0 ? "culled" : "other" ),
			idle == -2 ? "(none)" : ( idle == -1 ? "class 0, never decided = always sent" : "decided (should not)" ));
		return;
	}
	if( !strcmp( name, "doorway" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			h->Call( sf, true );
			g_s.which = h->Following() ? 1 : 0;
			g_s.step = 1;
			g_s.t0 = now + 1.0f;
			g_s.at = now + 1.0f;
			return;
		}
		if( g_s.step == 1 )
		{
			// the leader walks into the hostage: 30 u in front of it, at 120 u/s toward it, every frame for 1.5 s
			Vector dir = sf->pev->origin - h->pev->origin;
			dir.z = 0.0f;
			if( dir.Length() < 1.0f )
				dir = Vector( 1, 0, 0 );
			dir = dir.Normalize();
			if( g_s.n == 0 )
			{
				g_s.sx = h->pev->origin;
				g_s.spot = dir;
			}
			g_s.n++;
			Vector at = h->pev->origin + g_s.spot * 30.0f;
			at.z = sf->pev->origin.z;
			UTIL_SetOrigin( sf, at );
			sf->pev->velocity = g_s.spot * -120.0f;
			if( now - g_s.t0 < 1.5f )
			{
				g_s.at = now;
				return;
			}
			g_s.step = 2;
		}
		const float moved = ( h->pev->origin - g_s.sx ).Length();
		const Vector side = h->pev->origin - g_s.sx;
		const float lateral = fabsf( side.x * -g_s.spot.y + side.y * g_s.spot.x );	// along the direction at right angles to the leader's line
		Finish( name, g_s.which == 1 && lateral >= 20.0f, "followed=%d, the leader walked into it: it moved %.0f u, %.0f u of it to the side (a 32 u step-aside)", g_s.which, moved, lateral );
		return;
	}
	if( !strcmp( name, "real-shot" ))
	{
		const float now = gpGlobals->time;
		if( g_s.step == 0 )
		{
			// three real bullets through the shared bullet loop (TF_FireBullets), 25 degrees to the side of the hostage so they land in the wall or the floor
			g_s.flags = tf_hostage_server::FightMarkCount();
			Vector ang = sf->pev->v_angle;
			ang.y += 25.0f;
			for( int i = 0; i < 3; i++ )
				TF_FireBullets( sf, 1, sf->EyePosition(), matrix3x3( ang ), 2048.0f, 0.0f, BULLET_PLAYER_9MM_GLOCK18, (uint32_t)RANDOM_LONG( 1, 0x7fffffff ), 0, nullptr );
			g_s.n = tf_hostage_server::FightMarkCount() - g_s.flags;
			g_s.step = 1;
			g_s.at = now + 1.0f;
			return;
		}
		Finish( name, g_s.n >= 6 && h->Cowering(), "3 real bullets 8 m away: %d marks logged (3 shots + their impacts), the coward: state=%s cowering=%d hasCover=%d", g_s.n, CNpcHostage::StateName( h->GetState()), h->Cowering() ? 1 : 0, h->HasCoverGoal() ? 1 : 0 );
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

namespace
{
EHANDLE g_memKiller;	// the player of the last mem-lastkill stage (mem-weapons-* checks him)

CBasePlayer *PlayerByKey( const tf_hostage_memory::PlayerKey &k )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && tf_hostage_memory::SameKey( k, tf_hostage_server::KeyOf( p )))
			return p;
	}
	return nullptr;
}

CBasePlayer *HumanHost( void )
{
	for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && !( p->pev->flags & FL_FAKECLIENT ) && p->m_tfTeam != tf_teams::Team::Unassigned )
			return p;
	}
	return nullptr;
}

// the HUD slot counts and the class names a player carries
void ItemsOf( CBasePlayer *p, char *out, int size, int slotCount[4] )
{
	out[0] = 0;
	slotCount[0] = slotCount[1] = slotCount[2] = slotCount[3] = 0;
	for( int t = 0; t < MAX_ITEM_TYPES; t++ )
		for( CBasePlayerItem *it = p->m_rgpPlayerItems[t]; it; it = it->m_pNext )
		{
			const int s = CBaseWeaponContext::ItemInfoArray[it->iWeaponID()].iSlot;
			if( s >= 0 && s < 4 )
				slotCount[s]++;
			if( out[0] )
				strncat( out, ",", size - strlen( out ) - 1 );
			strncat( out, STRING( it->pev->classname ), size - strlen( out ) - 1 );
		}
}

int LivingHostages( void )
{
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	return tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
}

// P15cm.4: the memory stages (one TFHOSTAGETEST line each; the rounds between them are the script's: tf_test_hostage mem-end starts the next one)
bool RunMemory( const char *what )
{
	using namespace tf_hostage_memory;
	const float m = tf_hostage_rules::kInchesPerMeter;
	const MapMemory &mem = tf_hostage_server::Memory();
	if( !strcmp( what, "mem-status" ) || !strcmp( what, "mem-status-empty" ))
	{
		const bool empty = mem.nSfKillers == 0 && mem.followingDeaths == 0 && !mem.penaltyPending;
		Line( what, !strcmp( what, "mem-status" ) || empty, "killers=%d followingDeaths=%d penaltyPending=%d obey(neutral)=%.0f obey(brave)=%.0f", mem.nSfKillers, mem.followingDeaths, mem.penaltyPending ? 1 : 0,
			tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Neutral, mem.followingDeaths ), tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Brave, mem.followingDeaths ));
		tf_hostage_server::PrintMemory();
		return true;
	}
	Prepare();
	if( !strcmp( what, "mem-sfkill" ) || !strcmp( what, "mem-rebelkill" ))
	{
		const bool reb = !strcmp( what, "mem-rebelkill" );
		CBasePlayer *k = BotOfTeam( reb ? tf_teams::Team::Rebel : tf_teams::Team::SpecialForce );
		CNpcHostage *h = HostageN( 0 );
		if( !k || !h || LivingHostages() < 2 )
		{
			Line( what, false, "needs a %s bot, and two living hostages (the round must go on)", reb ? "Rebel" : "Special Force" );
			return true;
		}
		const int n0 = mem.nSfKillers, d0 = mem.followingDeaths;
		const float f0 = k->pev->frags;
		const bool already = IsSfKiller( mem, tf_hostage_server::KeyOf( k ));
		h->TakeDamage( k->pev, k->pev, 1000.0f, DMG_BULLET );
		const int want = reb ? n0 : ( already ? n0 : n0 + 1 );
		Line( what, mem.nSfKillers == want && fabsf( k->pev->frags - ( f0 - 1.0f )) < 0.01f && mem.followingDeaths == d0, "killer=%s team=%s remembered-before=%d killers %d->%d frags %.0f->%.0f followingDeaths %d->%d",
			STRING( k->pev->netname ), reb ? "rebel" : "sf", already ? 1 : 0, n0, mem.nSfKillers, f0, k->pev->frags, d0, mem.followingDeaths );
		return true;
	}
	if( !strcmp( what, "mem-followkill" ))
	{
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
		const int alive = LivingHostages();
		const int kills = alive >= 3 ? 2 : ( alive >= 2 ? 1 : 0 );
		if( !sf || kills == 0 )
		{
			Line( what, false, "needs a Special Force bot and at least two living hostages" );
			return true;
		}
		const int d0 = mem.followingDeaths, n0 = mem.nSfKillers;
		for( int i = 0; i < kills; i++ )
		{
			CNpcHostage *h = HostageN( 0 );
			h->SetLeader( sf );	// it follows him ...
			h->TakeDamage( VARS( INDEXENT( 0 )), VARS( INDEXENT( 0 )), 1000.0f, DMG_BULLET );	// ... and the world kills it
		}
		Line( what, mem.followingDeaths == d0 + kills && mem.nSfKillers == n0, "%d following hostages killed by the world: followingDeaths %d->%d, killers %d->%d, next round obey(neutral)=%.0f obey(brave)=%.0f", kills, d0,
			mem.followingDeaths, n0, mem.nSfKillers, tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Neutral, mem.followingDeaths ), tf_hostage_memory::ObeyChance( tf_hostage_rules::Trait::Brave, mem.followingDeaths ));
		return true;
	}
	if( !strcmp( what, "mem-call" ))
	{
		// every living hostage is called by the first remembered killer at 1.7 m (inside the 2 m rule: every trait follows) with a roll that always passes: Refused exactly when it refuses him
		CBasePlayer *caller = mem.nSfKillers > 0 ? PlayerByKey( mem.sfKillers[0] ) : nullptr;
		if( !caller || !caller->IsAlive() || caller->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( what, false, "needs a remembered killer who is a living Special Force player" );
			return true;
		}
		tf_hostage_server::SetForcedRoll( 0.0f );
		int checked = 0, refused = 0, wrong = 0;
		char list[300] = "";
		for( int i = 0; i < 8; i++ )
		{
			CNpcHostage *h = HostageN( i );
			if( !h )
				break;
			h->DevForgetAnnounced();
			h->DevResetCall();
			if( !Place( caller, h, 1.7f * m, 20.0f ))
				continue;
			const bool refuses = h->Refuses( caller );
			h->Call( caller, false );
			const bool isRefused = !strcmp( h->DevLastCall(), "refused" );
			checked++;
			refused += isRefused ? 1 : 0;
			wrong += ( isRefused != refuses || ( !refuses && strcmp( h->DevLastCall(), "follow" ))) ? 1 : 0;
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%sent%d:%s", i ? " " : "", h->entindex(), h->DevLastCall());
			h->DevResetCall();
		}
		tf_hostage_server::SetForcedRoll( -1.0f );
		Line( what, checked > 0 && wrong == 0, "caller=%s at 1.7 m, roll 0.00: %d of %d hostages refused him [%s]", STRING( caller->pev->netname ), refused, checked, list );
		return true;
	}
	if( !strcmp( what, "mem-obey" ))
	{
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce );
		CNpcHostage *h = HostageN( 0 );
		if( !sf || !h )
		{
			Line( what, false, "needs a Special Force bot and a living hostage" );
			return true;
		}
		static const tf_hostage_rules::Trait kTraits[3] = { tf_hostage_rules::Trait::Neutral, tf_hostage_rules::Trait::Brave, tf_hostage_rules::Trait::Coward };
		bool ok = true;
		char list[400] = "";
		for( int t = 0; t < 3; t++ )
		{
			h->ClearRefused();
			h->DevSetTrait( kTraits[t] );
			const float chance = tf_hostage_memory::ObeyChance( kTraits[t], mem.followingDeaths );
			char res[2][16] = {};
			for( int k = 0; k < 2; k++ )
			{
				h->DevResetCall();
				h->DevForgetAnnounced();
				if( !PlaceClear( sf, h, 10.0f * m, 20.0f ))
				{
					ok = false;
					continue;
				}
				// k 0: a roll just under the chance (it obeys when the chance is above 0), k 1: just above it
				const float roll = k == 0 ? ( chance - 0.5f ) / 100.0f : ( chance + 0.5f ) / 100.0f;
				tf_hostage_server::SetForcedRoll( roll < 0.0f ? 0.0f : ( roll > 0.99999f ? 0.99999f : roll ));
				h->Call( sf, false );
				strncpy( res[k], h->DevLastCall(), sizeof( res[k] ) - 1 );
				h->DevResetCall();
			}
			const bool expectUnder = chance > 0.0f;	// a coward (0 %) yields at 10 m whatever the roll
			ok = ok && ( expectUnder ? !strcmp( res[0], "follow" ) : !strcmp( res[0], "yield" )) && ( expectUnder ? !strcmp( res[1], "roll-failed" ) : !strcmp( res[1], "yield" ));
			snprintf( list + strlen( list ), sizeof( list ) - strlen( list ), "%s%s chance=%.0f (roll just under: %s, just over: %s)", t ? "; " : "", tf_hostage_rules::TraitName( kTraits[t] ), chance, res[0], res[1] );
		}
		tf_hostage_server::SetForcedRoll( -1.0f );
		Line( what, ok, "followingDeaths=%d: %s", mem.followingDeaths, list );
		return true;
	}
	if( !strcmp( what, "mem-backaway" ))
	{
		CBasePlayer *caller = mem.nSfKillers > 0 ? PlayerByKey( mem.sfKillers[0] ) : nullptr;
		if( !caller || !caller->IsAlive() || caller->m_tfTeam != tf_teams::Team::SpecialForce )
		{
			Line( what, false, "needs a remembered killer who is a living Special Force player" );
			return true;
		}
		CNpcHostage *h = nullptr;
		for( int i = 0; i < 8 && !h; i++ )
		{
			CNpcHostage *c = HostageN( i );
			if( c && c->Refuses( caller ))
				h = c;
		}
		if( !h )
		{
			Line( what, false, "no living hostage refuses %s this round (tf_dev_hostage_memroll 0 before the round start makes them all refuse)", STRING( caller->pev->netname ));
			return true;
		}
		h->DevForgetAnnounced();
		Hold( caller, "knife" );
		if( !Place( caller, h, 3.0f * m, 20.0f ))
		{
			Line( what, false, "no clear spot 3 m from the hostage" );
			return true;
		}
		Begin( what, 3.0f );
		g_s.hostage = h;
		g_s.sf = caller;
		g_s.spot = h->pev->origin;
		g_s.hp0 = ( h->pev->origin - caller->pev->origin ).Length2D();
		return true;
	}
	const bool lastHost = !strcmp( what, "mem-lastkill-host" ), lastSfBot = !strcmp( what, "mem-lastkill-sfbot" ), lastRebBot = !strcmp( what, "mem-lastkill-rebelbot" );
	if( lastHost || lastSfBot || lastRebBot )
	{
		CBasePlayer *k = lastHost ? HumanHost() : BotOfTeam( lastSfBot ? tf_teams::Team::SpecialForce : tf_teams::Team::Rebel );
		if( !k || LivingHostages() <= 0 )
		{
			Line( what, false, "needs the killer (%s) and a living hostage", what + 13 );
			return true;
		}
		g_memKiller = k;
		const float f0 = k->pev->frags;
		const int kills = LivingHostages();
		for( int i = 0; i < kills; i++ )
			if( CNpcHostage *h = HostageN( 0 ))
				h->TakeDamage( k->pev, k->pev, 1000.0f, DMG_BULLET );
		Line( what, mem.penaltyPending && tf_hostage_memory::SameKey( mem.penalised, tf_hostage_server::KeyOf( k )), "killer=%s (%s, team %d) killed the last %d hostages: frags %.0f->%.0f (-1 each), the round ends in this frame (TFHOSTAGE end why=last-hostage-killed)", STRING( k->pev->netname ),
			( k->pev->flags & FL_FAKECLIENT ) ? "bot" : "human", (int)k->m_tfTeam, kills, f0, k->pev->frags );
		return true;
	}
	if( !strncmp( what, "mem-weapons-", 12 ))
	{
		// mem-weapons-<penalty|full>: the player of the last mem-lastkill stage carries only the secondary and the melee weapon (penalty) or his full kit (full)
		const bool penalty = !strcmp( what + 12, "penalty" );
		CBasePlayer *k = g_memKiller ? (CBasePlayer *)(CBaseEntity *)g_memKiller : nullptr;
		if( !k || !k->IsAlive())
		{
			Line( what, false, "the killer of the last mem-lastkill stage is gone or dead" );
			return true;
		}
		char items[300];
		int slot[4];
		ItemsOf( k, items, sizeof( items ), slot );
		const bool onlySecMelee = slot[0] == 0 && slot[3] == 0 && slot[1] >= 1 && slot[2] >= 1;
		Line( what, penalty ? onlySecMelee : slot[0] >= 1, "player=%s (%s) items=[%s] primary=%d secondary=%d melee=%d grenades=%d", STRING( k->pev->netname ), ( k->pev->flags & FL_FAKECLIENT ) ? "bot" : "human", items, slot[0], slot[1], slot[2], slot[3] );
		return true;
	}
	Line( what, false, "unknown memory stage" );
	return true;
}
}

bool Run( const char *what )
{
	if( !strncmp( what, "mem-", 4 ) && strcmp( what, "mem-end" ))
		return RunMemory( what );
	const bool react = !strcmp( what, "react" ), aim = !strcmp( what, "aim" ), damage = !strcmp( what, "damage" ), frag = !strcmp( what, "frag" ), flash = !strcmp( what, "flash" ), voice = !strcmp( what, "voice" );
	const bool p3 = !strncmp( what, "call-", 5 ) || !strcmp( what, "stop" ) || !strcmp( what, "takeover" ) || !strcmp( what, "rebel-use" ) || !strcmp( what, "lock" ) || !strcmp( what, "gunfight-coward" )
		|| !strcmp( what, "gunfight-neutral" ) || !strcmp( what, "leader-dead" ) || !strcmp( what, "lead" ) || !strcmp( what, "cull" ) || !strcmp( what, "doorway" ) || !strcmp( what, "real-shot" );
	if( !react && !aim && !damage && !frag && !flash && !voice && !p3 && strncmp( what, "death-floor", 11 ))
		return false;
	// ---- P15cm.3 stages ----
	const bool call = !strncmp( what, "call-", 5 ), stop = !strcmp( what, "stop" ), takeover = !strcmp( what, "takeover" ), rebelUse = !strcmp( what, "rebel-use" ), lock = !strcmp( what, "lock" );
	const bool fightC = !strcmp( what, "gunfight-coward" ), fightN = !strcmp( what, "gunfight-neutral" ), leaderDead = !strcmp( what, "leader-dead" ), lead = !strcmp( what, "lead" ), cull = !strcmp( what, "cull" ), doorway = !strcmp( what, "doorway" ), realShot = !strcmp( what, "real-shot" );
	if( call || stop || takeover || rebelUse || lock || fightC || fightN || leaderDead || lead || cull || doorway || realShot )
	{
		tf_hostage_rules::Trait t = tf_hostage_rules::Trait::Brave;
		if( call && !tf_hostage_rules::TraitFromName( what + 5, t ))
		{
			Line( what, false, "usage: call-<coward|neutral|brave>" );
			return true;
		}
		if( fightC || realShot )
			t = tf_hostage_rules::Trait::Coward;
		else if( fightN )
			t = tf_hostage_rules::Trait::Neutral;
		CNpcHostage *h = HostageN( 0 );
		if( !h )
		{
			Line( what, false, "needs a living hostage" );
			return true;
		}
		Prepare();
		CBasePlayer *sf = BotOfTeam( tf_teams::Team::SpecialForce ), *rb = BotOfTeam( tf_teams::Team::Rebel ), *sf2 = nullptr, *host = nullptr;
		for( int i = 1; i <= gpGlobals->maxClients && i < 33; i++ )
		{
			CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( p && p->IsPlayer() && p->IsAlive() && !( p->pev->flags & FL_FAKECLIENT ) && !host )
				host = p;
			if( p && p->IsPlayer() && p->IsAlive() && p->m_tfTeam == tf_teams::Team::SpecialForce && ( p->pev->flags & FL_FAKECLIENT ) && p != sf && !sf2 )
				sf2 = p;
		}
		if(( !sf && !rebelUse ) || ( rebelUse && !rb ) || ( takeover && !sf2 ) || ( cull && !host ))
		{
			Line( what, false, "needs a living %s%s%s", rebelUse ? "Rebel bot" : "Special Force bot", takeover ? " and a second one" : "", cull ? " and a human host" : "" );
			return true;
		}
		h->DevForgetAnnounced();
		h->pev->health = h->pev->max_health;
		h->DevSetTrait( t );
		h->DevResetCall();
		// the other hostages stay out of it (they do not follow, they hear nothing of the stage)
		Begin( what, 0.5f );
		g_s.hostage = h;
		g_s.sf = rebelUse ? rb : sf;
		g_s.rebel = rb;
		g_s.sf2 = sf2;
		g_s.host = host;
		tf_hostage_server::SetForcedRoll( 0.0f );
		if( sf )
			Hold( sf, "knife" );
		const float m = tf_hostage_rules::kInchesPerMeter;
		bool placed = true;
		if( call || stop || lock )
			placed = PlaceClear( sf, h, 10.0f * m, 20.0f );
		else if( takeover )
			placed = PlaceClear( sf, h, 10.0f * m, 20.0f ) && ( Hold( sf2, "knife" ), true );
		else if( rebelUse )
			placed = Place( rb, h, 3.0f * m, 20.0f );
		else if( leaderDead || lead || cull || doorway )
			placed = Place( sf, h, 1.7f * m, 20.0f );
		else if( realShot )
			placed = Place( sf, h, 8.0f * m, 200.0f );
		else if( fightC || fightN )
		{
			// the fight is 8 m away on a clear line; the neutral's leader stands at 1.7 m
			CBasePlayer *shooter = fightC ? sf : sf2;
			if( !shooter )
				shooter = sf;
			placed = Place( shooter, h, 8.0f * m, 200.0f );
			g_s.spot = shooter->pev->origin + shooter->pev->view_ofs;
			if( fightN && placed )
				placed = Place( sf, h, 1.7f * m, 20.0f );
			if( fightC && placed )
				g_s.spot = sf->pev->origin + sf->pev->view_ofs;
		}
		if( !placed )
		{
			tf_hostage_server::SetForcedRoll( -1.0f );
			Finish( what, false, "no clear spot" );
			return true;
		}
		if( fightN )
			g_s.spot = ( sf2 ? sf2 : sf )->pev->origin + ( sf2 ? sf2 : sf )->pev->view_ofs;
		return true;
	}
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

// tf_dev_hostage_route: for every living hostage, the route from its node to the node of the first rescue zone: with the hostage's own ability (walk, run) and with a player's, the links by style
static void Cmd_Route_f( void )
{
	Vector zc;
	if( !tf_nav_world::Loaded() || !tf_hostage_server::ZoneCentre( 0, zc ))
	{
		ALERT( at_console, "TFHOSTAGE route: no navigation or no zone\n" );
		return;
	}
	CBaseEntity *ents[tf_hostage_server::kMaxRecords];
	const int n = tf_hostage_server::HostageEntities( ents, tf_hostage_server::kMaxRecords );
	const tf_nav::AbilityMask masks[2] = { tf_nav::kAbilityFootOnly, tf_nav::kAbilityPlayerLike };
	int noHostage = 0;
	for( int i = 0; i < tf_nav_world::Graph().Count(); i++ )
		noHostage += ( tf_nav_world::Graph().At( i ).flags & tf_nav::kNodeNoHostage ) ? 1 : 0;
	ALERT( at_console, "TFHOSTAGE route: %d nodes, %d flagged kNodeNoHostage (the hostage search never uses them)\n", tf_nav_world::Graph().Count(), noHostage );
	for( int i = 0; i < n; i++ )
	{
		CNpcHostage *h = dynamic_cast<CNpcHostage *>( ents[i] );
		if( !h )
			continue;
		for( int k = 0; k < 2; k++ )
		{
			tf_nav_world::ResetSearchBudget();
			const int from = tf_nav_world::NearestReachableNode( h->FeetPos(), masks[k], h->edict());
			const int to = tf_nav_world::NearestReachableNode( Vector( zc.x, zc.y, zc.z - 60.0f ), masks[k], nullptr );
			tf_nav::Path *p = new tf_nav::Path();
			const tf_nav::SearchResult r = tf_nav_world::FindPath( from, to, masks[k], nullptr, gpGlobals->time, *p, k == 0 ? h->DevLinkCost() : nullptr );
			int style[8] = {};
			for( int j = 0; r == tf_nav::SearchResult::Found && j + 1 < p->count; j++ )
			{
				const tf_nav::Node &a = tf_nav_world::Graph().At( p->nodes[j] );
				for( int s = 0; s < a.linkCount; s++ )
					if( a.links[s].to == p->nodes[j + 1] )
					{
						style[(int)tf_nav::StyleFor( tf_nav_world::Graph(), p->nodes[j], s, masks[k] )]++;
						break;
					}
			}
			ALERT( at_console, "TFHOSTAGE route ent=%d trait=%s %s from=%d to=%d result=%s nodes=%d cost=%.0f walk=%d run=%d crouch=%d jump=%d ladder=%d swim=%d drop=%d crouchjump=%d\n", h->entindex(), tf_hostage_rules::TraitName( h->TraitOf()),
				k == 0 ? "hostage(walk|run)" : "player", from, to, tf_nav::SearchResultName( r ), p->count, p->cost, style[0], style[1], style[2], style[3], style[4], style[5], style[6], style[7] );
			delete p;
		}
	}
}

static void Cmd_Cam_f( void )
{
	if( CMD_ARGC() < 2 || !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		g_cam.on = false;
		ALERT( at_console, "TFHOSTAGE cam off\n" );
		return;
	}
	g_cam.on = true;
	g_cam.n = atoi( CMD_ARGV( 1 ));
	g_cam.dist = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 220.0f;
	g_cam.yaw = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 40.0f;
	g_cam.height = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 90.0f;
	ALERT( at_console, "TFHOSTAGE cam on: hostage %d dist=%.0f yaw=%.0f height=%.0f\n", g_cam.n, g_cam.dist, g_cam.yaw, g_cam.height );
}

static void Cmd_Gunfight_f( void )
{
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_dev_hostage_gunfight <x> <y> <z>: a gunshot and its impact at that point (the hostages within 10 m hear a gunfight for 3 s)\n" );
		return;
	}
	const Vector p( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )));
	tf_hostage_server::NoteShot( p );
	tf_hostage_server::NoteImpact( p );
	ALERT( at_console, "TFHOSTAGE gunfight injected at (%.0f %.0f %.0f) marks=%d\n", p.x, p.y, p.z, tf_hostage_server::FightMarkCount());
}

static void Cmd_Roll_f( void )
{
	if( CMD_ARGC() < 2 || !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		tf_hostage_server::SetForcedRoll( -1.0f );
		ALERT( at_console, "TFHOSTAGE roll: random again\n" );
		return;
	}
	const float r = (float)atof( CMD_ARGV( 1 ));
	tf_hostage_server::SetForcedRoll( r < 0.0f ? 0.0f : ( r > 0.99999f ? 0.99999f : r ));
	ALERT( at_console, "TFHOSTAGE roll: every call rolls %.2f until tf_dev_hostage_roll off\n", tf_hostage_server::ForcedRoll());
}

static void Cmd_MemRoll_f( void )
{
	if( CMD_ARGC() < 2 || !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		tf_hostage_server::SetForcedMemoryRoll( -1.0f );
		ALERT( at_console, "TFHOSTAGE memroll: random again\n" );
		return;
	}
	const float r = (float)atof( CMD_ARGV( 1 ));
	tf_hostage_server::SetForcedMemoryRoll( r < 0.0f ? 0.0f : ( r > 0.99999f ? 0.99999f : r ));
	ALERT( at_console, "TFHOSTAGE memroll: every round-start refusal roll and the penalty roll is %.2f until tf_dev_hostage_memroll off\n", r );
}

static void Cmd_Memory_f( void ) { tf_hostage_server::PrintMemory(); }
static void Cmd_MemoryClear_f( void ) { tf_hostage_server::ClearMemory(); ALERT( at_console, "TFHOSTAGE memory cleared by tf_dev_hostage_memory_clear\n" ); }

void RegisterCommands( void )
{
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_memroll", Cmd_MemRoll_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_memory", Cmd_Memory_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_memory_clear", Cmd_MemoryClear_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_route", Cmd_Route_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_cam", Cmd_Cam_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_gunfight", Cmd_Gunfight_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_roll", Cmd_Roll_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_info", Cmd_Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_trait", Cmd_Trait_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_hostage_camera", Cmd_Camera_f );
}
}
#endif
