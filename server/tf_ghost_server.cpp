/*
tf_ghost_server.cpp - Tactical Force P15cf.2: see tf_ghost_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules/gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_ghost_server.h"
#include "tf_ghost_rules.h"
#include "tf_damage_bits.h"
#include "tf_spectate.h"
#include "tf_teams.h"
#include "tf_handshake.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef TF_DEV_TESTS
cvar_t tf_dev_ghost_reveal = { "tf_dev_ghost_reveal", "0", FCVAR_SERVER };	// P15cf.7 test build: 1 send ghosts at 100 % to everyone, 2 at the enemy opacity also when still
#endif

#ifdef TF_DEV_TESTS
void TF_GhostBombRound_Frame( void );	// server/tf_ghost_test.cpp
#endif

namespace tf_ghost_server
{
namespace
{
bool g_matchOn = false;
bool g_sniperNoteShown[33];	// P15cu.4 (D4.4, Q15): the sniper-ban chat note was shown to this slot on this map
}

void OnDisconnect( int index )
{
	if( index > 0 && index < 33 )
		g_sniperNoteShown[index] = false;
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	g_matchOn = res.ghost;
	memset( g_sniperNoteShown, 0, sizeof( g_sniperNoteShown ));
	const char *map = STRING( gpGlobals->mapname );
	if( res.ghost )
		ALERT( at_console, "TFGHOST match=on mode=%s map=%s\n", tf_game_mode::Name( res.mode ), map );
	else if( res.ghostRefused )
		ALERT( at_console, "TFMODE ghost refused map=%s reason=prefix\nTFGHOST match=off mode=%s map=%s\n", map, tf_game_mode::Name( res.mode ), map );
	else
		ALERT( at_console, "TFGHOST match=off mode=%s map=%s\n", tf_game_mode::Name( res.mode ), map );
}

bool MatchOn( void )
{
	return g_matchOn;
}

bool IsGhostTeam( const CBasePlayer *pl )
{
	return g_matchOn && pl && pl->m_tfTeam == tf_teams::Team::Rebel;
}

bool IsGhost( const CBasePlayer *pl )
{
	if( !IsGhostTeam( pl ))
		return false;
	CBasePlayer *p = const_cast<CBasePlayer *>( pl );
	return p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER ) && !tf_spectate::IsSpectating( pl );
}

void SyncPhysKey( CBasePlayer *pl )
{
	if( !pl || !pl->edict())
		return;
	const char *want = IsGhost( pl ) ? "1" : "0";
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( pl->edict());
	const char *have = info ? g_engfuncs.pfnInfoKeyValue( info, tf_speed::kGhostPhysKey ) : "";
	if( have && !strcmp( have, want ))
		return;
	if( want[0] == '0' && ( !have || !have[0] ))	// never set: reads as "0" already
		return;
	g_engfuncs.pfnSetPhysicsKeyValue( pl->edict(), tf_speed::kGhostPhysKey, want );
	if( MatchOn())
		ALERT( at_console, "TFGHOST speedkey player=%d value=%s\n", pl->entindex(), want );
}

// ---- P15cf.7: visibility ----
namespace
{
constexpr int kMaxP = 33;
tf_ghost_rules::StillTrack g_still[kMaxP];
float g_lastStrike[kMaxP];
float g_lastViewLog[kMaxP][kMaxP];
int RevealMode( void )
{
#ifdef TF_DEV_TESTS
	return (int)tf_dev_ghost_reveal.value;
#else
	return 0;
#endif
}

CBasePlayer *AsPlayer( const edict_t *e )
{
	if( !e || e->free )
		return nullptr;
	CBaseEntity *b = CBaseEntity::Instance( const_cast<edict_t *>( e ));
	return b && b->IsPlayer() ? (CBasePlayer *)b : nullptr;
}

// horizontal speed relative to the ground entity (a lift or a train under his feet is not his movement)
float RelativeSpeed2D( const CBasePlayer *pl )
{
	Vector v = pl->pev->velocity;
	const edict_t *g = pl->pev->groundentity;
	if(( pl->pev->flags & FL_ONGROUND ) && g && !g->free && g != INDEXENT( 0 ))
		v = v - g->v.velocity;
	return sqrtf( v.x * v.x + v.y * v.y );
}

tf_ghost_rules::GhostLook LookOf( CBasePlayer *pl, int idx )
{
	tf_ghost_rules::GhostLook l;
	l.still = g_still[idx].still;
	l.ducking = ( pl->pev->flags & FL_DUCKING ) != 0;
	l.onGround = ( pl->pev->flags & FL_ONGROUND ) != 0;
	l.speed2d = RelativeSpeed2D( pl );
	l.sinceStrike = g_lastStrike[idx] >= 0.0f ? gpGlobals->time - g_lastStrike[idx] : 1000.0f;
	return l;
}

int ViewTeam( const edict_t *host )
{
	CBasePlayer *h = AsPlayer( host );
	return h ? (int)h->m_tfTeam : 0;
}
}

#ifdef TF_DEV_TESTS
namespace
{
// test build: tf_dev_ghost_drive <player#> <speed> [yaw] [duck] moves a (paused bot) ghost at a fixed horizontal speed for the evidence screenshots; speed 0 stops it
struct Drive { bool on; float speed, yaw; bool duck; };
Drive g_drive[kMaxP];

void ApplyDrive( CBasePlayer *pl, int i )
{
	if( !g_drive[i].on )
		return;
	const float r = g_drive[i].yaw * 3.14159265f / 180.0f;
	pl->pev->velocity.x = cosf( r ) * g_drive[i].speed;
	pl->pev->velocity.y = sinf( r ) * g_drive[i].speed;
	if( g_drive[i].duck ) pl->pev->flags |= FL_DUCKING;
}

}
void DevSetDrive( int player, float speed, float yawDeg )
{
	if( player <= 0 || player >= kMaxP )
		return;
	g_drive[player].on = speed > 0.0f;
	g_drive[player].speed = speed;
	g_drive[player].yaw = yawDeg;
	g_drive[player].duck = false;
}
namespace
{
void Cmd_Drive_f( void )
{
	const int i = atoi( CMD_ARGV( 1 ));
	if( CMD_ARGC() < 3 || i <= 0 || i >= kMaxP )
	{
		ALERT( at_console, "usage: tf_dev_ghost_drive <player#> <speed u/s, 0 = stop> [yaw] [duck 0|1]%s", "\n" );
		return;
	}
	g_drive[i].on = atof( CMD_ARGV( 2 )) > 0.0;
	g_drive[i].speed = (float)atof( CMD_ARGV( 2 ));
	g_drive[i].yaw = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 0.0f;
	g_drive[i].duck = CMD_ARGC() > 4 && atoi( CMD_ARGV( 4 )) != 0;
	ALERT( at_console, "tf_dev_ghost_drive player=%d speed=%.1f yaw=%.0f duck=%d%s", i, g_drive[i].speed, g_drive[i].yaw, g_drive[i].duck ? 1 : 0, "\n" );
}

// test build: tf_dev_ghost_light <x> <y> <z> [radius] spawns a white omni env_dynlight with shadows (PrimeXT dynamic light) for the "no shadow" screenshots; tf_dev_ghost_light off removes them
void Cmd_Light_f( void )
{
	if( CMD_ARGC() > 1 && !strcmp( CMD_ARGV( 1 ), "off" ))
	{
		edict_t *e = nullptr;
		while( !FNullEnt( e = FIND_ENTITY_BY_CLASSNAME( e, "env_dynlight" )))
			e->v.flags |= FL_KILLME;
		return;
	}
	if( CMD_ARGC() < 4 )
	{
		ALERT( at_console, "usage: tf_dev_ghost_light <x> <y> <z> [radius [fov pitch [yaw]]] | off%s", "\n" );
		return;
	}
	const float radius = CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 220.0f;
	// what env_dynlight (server/lights.cpp) does, on an info_target: the client builds the PrimeXT dynamic light from renderfx kRenderFxDynamicLight, rendercolor and renderamt (radius / 8)
	CBaseEntity *l = CBaseEntity::Create( "info_target", Vector( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 ))), g_vecZero, nullptr );
	if( !l )
		return;
	l->pev->classname = MAKE_STRING( "env_dynlight" );
	l->pev->solid = SOLID_NOT;
	l->pev->movetype = MOVETYPE_NONE;
	SET_MODEL( l->edict(), "sprites/null.spr" );
	l->pev->renderfx = kRenderFxDynamicLight;
	l->pev->rendercolor = Vector( 255, 255, 230 );
	l->pev->renderamt = radius / 8.0f;
	l->pev->framerate = 4.0f;	// the brightness (env_dynlight m_flBrightness)
	if( CMD_ARGC() > 6 )	// a spotlight: fov and pitch (90 = straight down)
	{
		l->pev->scale = (float)atof( CMD_ARGV( 5 ));
		l->pev->angles = Vector( (float)atof( CMD_ARGV( 6 )), CMD_ARGC() > 7 ? (float)atof( CMD_ARGV( 7 )) : 0.0f, 0 );
	}
	UTIL_SetSize( l->pev, Vector( -radius / 2, -radius / 2, -radius / 2 ), Vector( radius / 2, radius / 2, radius / 2 ));
	ALERT( at_console, "tf_dev_ghost_light radius=%.0f%s", radius, "\n" );
}

void Cmd_Armour_f( void )
{
	// tf_dev_ghost_armour <player#> <none|kevlar|helmet>: the armour kind of a player (100 armour; P15cg.7 evidence: Kevlar + Helmet victims)
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	const char *k = CMD_ARGV( 2 );
	if( pl && pl->IsPlayer())
		tf_loadout_server::ApplyArmour( pl, !strcmp( k, "helmet" ) ? tf_loadout_choice::ArmorKind::KevlarHelmet : !strcmp( k, "kevlar" ) ? tf_loadout_choice::ArmorKind::Kevlar : tf_loadout_choice::ArmorKind::None );
}

void Cmd_Strike_f( void )
{
	CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( atoi( CMD_ARGV( 1 )));
	if( pl && pl->IsPlayer())
		OnStrike( pl );
}
}
#endif

void Frame( void )
{
#ifdef TF_DEV_TESTS
	TF_GhostBombRound_Frame();	// P15cl.1: tf_test_ghost bombround
#endif
	static bool s_init = false;
	if( !s_init )
	{
		s_init = true;
		for( int i = 0; i < kMaxP; i++ ) g_lastStrike[i] = -1.0f;
	}
	// P15cf.11 (D11.4): a server that set sv_maxspeed below the ghost run (250) would hold the ghost down (PM_CheckParamters takes the lower of it and the client's speed): raise it, once a second, only in a match
	static float s_nextCapCheck = 0.0f;
	if( gpGlobals->time >= s_nextCapCheck )
	{
		s_nextCapCheck = gpGlobals->time + 1.0f;
		const float cur = CVAR_GET_FLOAT( "sv_maxspeed" );
		const float raise = tf_ghost_rules::MaxSpeedCvarRaise( MatchOn(), cur );
		if( raise > 0.0f )
		{
			CVAR_SET_FLOAT( "sv_maxspeed", raise );
			ALERT( at_console, "TFGHOST maxspeed raised from=%g to=%g\n", cur, raise );
		}
	}
	for( int i = 1; i <= gpGlobals->maxClients && i < kMaxP; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !IsGhost( pl ))
		{
			g_still[i] = tf_ghost_rules::StillTrack();
			continue;
		}
#ifdef TF_DEV_TESTS
		ApplyDrive( pl, i );
#endif
		const bool was = g_still[i].still;
		const float sp = RelativeSpeed2D( pl );
		const bool now = tf_ghost_rules::UpdateStill( g_still[i], sp, ( pl->pev->flags & FL_ONGROUND ) != 0, gpGlobals->time, g_lastStrike[i] );
		if( now != was )
			ALERT( at_console, "TFGHOST still player=%d %s speed=%.1f\n", i, now ? "on" : "off", sp );
	}
}

void OnStrike( CBasePlayer *pl )
{
	const int i = pl ? pl->entindex() : 0;
	if( i > 0 && i < kMaxP )
		g_lastStrike[i] = gpGlobals->time;
}

float KnifeMultiplierFor( const CBasePlayer *attacker, const CBaseEntity *target, float &rearOffDeg )
{
	rearOffDeg = -1.0f;
	if( !attacker || !target || !const_cast<CBaseEntity *>( target )->IsPlayer() || !MatchOn() || !IsGhost( attacker ))
		return 1.0f;
	const CBasePlayer *victim = static_cast<const CBasePlayer *>( target );
	if( victim->m_tfTeam != tf_teams::Team::SpecialForce )
		return 1.0f;
	rearOffDeg = tf_ghost_rules::RearOffDeg( victim->pev->angles.y, victim->pev->origin.x, victim->pev->origin.y, attacker->pev->origin.x, attacker->pev->origin.y );
	return tf_ghost_rules::KnifeMultiplier( true, true, (int)victim->m_tfTeam, true, tf_ghost_rules::FromBehind( rearOffDeg ));
}

#ifdef TF_DEV_TESTS
void DevSetState( CBasePlayer *pl, bool still, float lastStrike )
{
	const int i = pl ? pl->entindex() : 0;
	if( i <= 0 || i >= kMaxP )
		return;
	g_still[i].still = still;
	g_still[i].belowSince = still ? gpGlobals->time - 1.0f : -1.0f;
	g_lastStrike[i] = lastStrike;
}
#endif

bool IsGhostEdict( const edict_t *ent )
{
	CBasePlayer *p = AsPlayer( ent );
	return p && IsGhost( p );
}

bool IsStill( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return i > 0 && i < kMaxP && g_still[i].still;
}

bool StepsHeard( const CBasePlayer *pl )
{
	if( !pl )
		return false;
	const float sp = RelativeSpeed2D( pl );
	const bool ladder = pl->pev->movetype == MOVETYPE_FLY && sp + fabsf( pl->pev->velocity.z ) > 20.0f;
	return ((( pl->pev->flags & FL_ONGROUND ) != 0 ) || ladder ) && tf_speed::FootstepHeard( ladder, sp );
}

bool IsRunning( const CBasePlayer *pl )
{
	return pl && const_cast<CBasePlayer *>( pl )->IsAlive() && StepsHeard( pl );
}

bool NoShadow( const edict_t *ent )
{
	return IsGhostEdict( ent );
}

SendDecision Decide( const edict_t *host, const edict_t *ent, int &renderAmt )
{
	CBasePlayer *pl = AsPlayer( ent );
	if( host == ent || !pl || !IsGhost( pl ))
		return SendDecision::NotGhost;
	const int idx = pl->entindex();
	if( idx <= 0 || idx >= kMaxP )
		return SendDecision::NotGhost;
	const int hostIdx = host ? ENTINDEX( const_cast<edict_t *>( host )) : 0;
	const int reveal = RevealMode();
	if( reveal == 1 )
	{
		renderAmt = 255;
		return SendDecision::Faded;
	}
	if( reveal == 3 )
		return SendDecision::NotGhost;	// debugging: the ghost as any player (the caller still sets EF_NOSHADOW)
	const tf_ghost_rules::View view = tf_ghost_rules::ViewOf( ViewTeam( host ));
	tf_ghost_rules::GhostLook look = LookOf( pl, idx );
	if( reveal == 2 )
		look.still = false;
	int amt = 0;
	const bool watches = view == tf_ghost_rules::View::Teammate && hostIdx > 0 && tf_spectate::WatchedPlayer( AsPlayer( host )) == idx;
	const tf_ghost_rules::Send send = tf_ghost_rules::SendFor( view, look, watches, amt );
	const char *state = send == tf_ghost_rules::Send::CameraOnly ? "camera"
		: look.still ? "still" : ( look.sinceStrike < tf_ghost_rules::kStrikeShowSeconds ? "strike" : "faded" );
	if( hostIdx > 0 && hostIdx < kMaxP && ( gpGlobals->time >= g_lastViewLog[idx][hostIdx] + 1.0f || gpGlobals->time < g_lastViewLog[idx][hostIdx] ))
	{
		g_lastViewLog[idx][hostIdx] = gpGlobals->time;
		ALERT( at_console, "TFGHOST view ghost=%d client=%d view=%s state=%s amt=%d\n", idx, hostIdx, view == tf_ghost_rules::View::Enemy ? "enemy" : "teammate", state, amt < 0 ? 0 : amt );
	}
	if( send == tf_ghost_rules::Send::CameraOnly )
		return SendDecision::CameraOnly;
	if( send == tf_ghost_rules::Send::NotSent )
		return SendDecision::NotSent;
	renderAmt = amt;
	return SendDecision::Faded;
}

int ViewModelAmt( const CBasePlayer *pl )
{
	if( !pl || !IsGhost( pl ))
		return -1;
	const int idx = const_cast<CBasePlayer *>( pl )->entindex();
	if( idx <= 0 || idx >= kMaxP )
		return -1;
	const int reveal = RevealMode();
	if( reveal == 1 || reveal == 3 )
		return 255;
	tf_ghost_rules::GhostLook look = LookOf( const_cast<CBasePlayer *>( pl ), idx );
	if( reveal == 2 )
		look.still = false;
	return tf_ghost_rules::ViewModelAmt( look );
}

int KillcamAmt( const CBasePlayer *pl )
{
	if( !pl || !IsGhost( pl ))
		return 0;
	const int idx = const_cast<CBasePlayer *>( pl )->entindex();
	if( idx <= 0 || idx >= kMaxP )
		return 0;
	const int amt = tf_ghost_rules::RenderAmtFor( tf_ghost_rules::View::Enemy, LookOf( const_cast<CBasePlayer *>( pl ), idx ));
	return amt < 0 ? tf_ghost_rules::kRenderAmtStill : amt;
}

const char *GameDescription( void )
{
	return "Tactical Force - Ghost";
}

bool ImmuneToDamage( const CBasePlayer *pl, int bitsDamageType, float damage )
{
	if( !pl || !tf_ghost_rules::ConcussionImmune( IsGhost( pl ), (int)tf_damage_kind::FromBits( bitsDamageType, TF_DamageMasks())))
		return false;
	static float s_next[33];
	const int n = const_cast<CBasePlayer *>( pl )->entindex();
	if( n > 0 && n < 33 && ( gpGlobals->time >= s_next[n] || gpGlobals->time < s_next[n] - 5.0f ))
	{
		s_next[n] = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFGHOST immune player=%d kind=concussion dmg=%.1f\n", n, damage );
	}
	return true;
}

namespace
{
#ifdef TF_DEV_TESTS
int g_devGrant = 0;
#endif

void AppendClass( char *out, int size, const char *classname )
{
	if( out[0] )
		strncat( out, ",", size - strlen( out ) - 1 );
	strncat( out, classname, size - strlen( out ) - 1 );
}
}

#ifdef TF_DEV_TESTS
DevGrantScope::DevGrantScope() { g_devGrant++; }
DevGrantScope::~DevGrantScope() { if( g_devGrant > 0 ) g_devGrant--; }
bool DevGrantActive( void ) { return g_devGrant > 0; }
bool SniperNoteShown( int index ) { return index > 0 && index < 33 && g_sniperNoteShown[index]; }
#endif

bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l )
{
	if( !IsGhostTeam( pl ))
	{
		// P15cu.4 (D4.2, Q13): a Special Force player of a Ghost match spawns without a sniper or marksman rifle (the shield stays); nothing else changes
		if( !pl || !MatchOn())
			return false;
		const tf_loadout_choice::Choice *banned = l.slot[(int)tf_loadout_choice::Slot::Primary];
		if( tf_ghost_rules::FilterSpecialForceLoadout( l ) == 0 )
			return false;
		char kept[256] = "";
		for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
			if( l.slot[s] )
				AppendClass( kept, 256, l.slot[s]->classname );
		int note = 0;
		const int n = pl->entindex();
		if( !( pl->pev->flags & FL_FAKECLIENT ) && n > 0 && n < 33 && !g_sniperNoteShown[n] )	// D4.4: a human, once per map
		{
			g_sniperNoteShown[n] = true;
			ClientPrint( pl->pev, HUD_PRINTTALK, UTIL_VarArgs( "%s\n", tf_ghost_rules::kSniperBanNote ));
			note = 1;
		}
		ALERT( at_console, "TFGHOST equip player=%d team=sf kept=%s removed=%s note=%d\n", n, kept[0] ? kept : "none", banned ? banned->classname : "", note );
		return false;
	}
	char before[tf_loadout_choice::kSlotCount][32];
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
		snprintf( before[s], sizeof( before[s] ), "%s", l.slot[s] ? l.slot[s]->classname : "" );
	tf_ghost_rules::FilterLoadout( l );
	char kept[256] = "", removed[256] = "";
	for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
	{
		if( !before[s][0] )
			continue;
		AppendClass( l.slot[s] ? kept : removed, 256, before[s] );
	}
	const tf_loadout_choice::ArmorKind armour = tf_loadout_choice::ArmorOf( l );	// P15cu.3: a ghost keeps the Armor slot of his loadout
	ALERT( at_console, "TFGHOST equip player=%d kept=%s removed=%s armour=%s\n", pl->entindex(), kept[0] ? kept : "none", removed[0] ? removed : "none",
		armour == tf_loadout_choice::ArmorKind::KevlarHelmet ? "kevlar-helmet" : ( armour == tf_loadout_choice::ArmorKind::Kevlar ? "kevlar" : "none" ));
	return true;
}

bool WeaponBanned( const CBasePlayer *pl, int weaponId )
{
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
	// P15cu.4 (D4.3, Q13, Q14): a Special Force player never holds a sniper or marksman rifle in a Ghost match; checked before the DevGrantScope bypass too (no give path), the VIP included
	if( pl && we && MatchOn() && !IsGhostTeam( pl ) && !tf_ghost_rules::SpecialForceMayCarry( (int)we->weaponClass ))
		return true;
	// P15cu.3 (Q7): a ghost never holds a shield: checked before the test-build DevGrantScope bypass, so no give, tf_test_give, touch or armoury path hands him one
	if( pl && we && IsGhostTeam( pl ) && we->weaponClass == tf_weapon_registry::WeaponClass::Shield )
		return true;
#ifdef TF_DEV_TESTS
	if( g_devGrant > 0 )
		return false;
#endif
	if( !pl || !MatchOn())
		return false;
	if( !we )
		return false;
	if( !IsGhostTeam( pl ))
		return false;	// P15cu.4: the Special Force sniper ban is answered above, before the test-build bypass
	const tf_grenade::Def *gd = tf_grenade::DefFor( weaponId );
	return !tf_ghost_rules::GhostMayCarry( (int)we->weaponClass, gd && gd->blastKind == tf_grenade::BlastKind::Frag );
}

void LogPickupRefused( const CBasePlayer *pl, const char *classname )
{
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFGHOST pickup refused player=%d weapon=%s\n", pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0, classname ? classname : "" );
	}
}
}

#ifdef TF_DEV_TESTS
namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; ALERT( at_console, "TFGHOSTTEST ok %s\n", name ); }
	else { g_failed++; ALERT( at_console, "TFGHOSTTEST FAIL %s\n", name ); }
}

// tf_test_ghostmatch: MatchOn, the resolution and GetGameDescription must agree with the map and tf_mode
void Cmd_TestGhostMatch_f( void )
{
	g_passed = g_failed = 0;
	if( !g_pGameRules )
	{
		ALERT( at_console, "TFGHOSTTEST FAIL no game rules (run it in a map)\n" );
		return;
	}
	const bool mp = gpGlobals->deathmatch ? true : false;
	const char *map = STRING( gpGlobals->mapname );
	const char *setting = tf_mode::Setting();
	const tf_game_mode::Resolution res = tf_game_mode::Resolve( setting, map, mp );
	const bool wantOn = mp && tf_game_mode::IsGhostSetting( setting ) && tf_ghost_rules::MapAllowsGhost( map );
	ALERT( at_console, "TFGHOSTTEST state mp=%d setting=\"%s\" map=%s matchOn=%d resolveGhost=%d refused=%d mode=%s description=\"%s\"\n", mp ? 1 : 0, setting, map,
		tf_ghost_server::MatchOn() ? 1 : 0, res.ghost ? 1 : 0, res.ghostRefused ? 1 : 0, tf_game_mode::Name( res.mode ), g_pGameRules->GetGameDescription());
	Check( tf_ghost_server::MatchOn() == wantOn, "MatchOn follows multiplayer, tf_mode ghost and the map prefix" );
	Check( res.ghost == wantOn, "Resolve agrees with MatchOn" );
	Check( tf_mode::Active() && tf_mode::Active()->Kind() == res.mode, "the active mode is the resolved mission (Default's rules)" );
	Check( !strcmp( g_pGameRules->GetGameDescription(), wantOn ? "Tactical Force - Ghost" : tf_mode::Active()->GetGameDescription()), "GetGameDescription says Ghost only in a Ghost match" );
	Check( !strcmp( CVAR_GET_STRING( "sv_tf_ghost" ), wantOn ? "1" : "0" ), "sv_tf_ghost follows MatchOn" );
	ALERT( at_console, "tf_test_ghostmatch: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_GhostEquip_RegisterTest( void );	// server/tf_ghost_test.cpp

void TF_Ghost_RegisterTest( void )
{
	CVAR_REGISTER( &tf_dev_ghost_reveal );
	g_engfuncs.pfnAddServerCommand( "tf_dev_ghost_drive", tf_ghost_server::Cmd_Drive_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_ghost_strike", tf_ghost_server::Cmd_Strike_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_ghost_armour", tf_ghost_server::Cmd_Armour_f );
	g_engfuncs.pfnAddServerCommand( "tf_dev_ghost_light", tf_ghost_server::Cmd_Light_f );
	TF_GhostEquip_RegisterTest();	// P15cf.6: tf_test_ghost
	g_engfuncs.pfnAddServerCommand( "tf_test_ghostmatch", Cmd_TestGhostMatch_f );
}
#endif // TF_DEV_TESTS
