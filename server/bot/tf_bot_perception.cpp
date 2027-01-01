/*
tf_bot_perception.cpp - Tactical Force P15o phase B: bot perception (see tf_bot_perception.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "monsters.h"
#include "soundent.h"
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_vip_server.h"
#include "tf_shield_server.h"
#include "tf_radar.h"
#include "tf_bomb_drop.h"
#include "tf_bomb_vis.h"
#include "tf_ghost_server.h"
#include "tf_gungame_server.h"	// P15cz.4
#include "tf_hostage_server.h"	// P15cm.6
#include "tf_weather_server.h"	// P15ck.6
#include "tf_weather_fog.h"
#include "weapons/tf_weapon_registry.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_combat.h"
#include "bot/tf_bot_trace_budget.h"
#include "bot/tf_bot_pickup.h"
#include "bot/tf_bot_ghost_probe.h"
#include "bot/tf_bot_manager.h"
#include "bot/tf_bot_aim.h"
#include "bot/tf_bot_ghost.h"
#include "bot/tf_bot_shieldcarry.h"
#include "entities/armoury_entity.h"
#include <string.h>
#include <math.h>
#ifdef TF_DEV_TESTS
#include <chrono>
#endif

namespace
{
cvar_t tf_bot_fov = { "tf_bot_fov", "100", FCVAR_SERVER };
cvar_t tf_bot_trace_budget = { "tf_bot_trace_budget", "2000", FCVAR_SERVER };
cvar_t tf_bot_pickup_weapons = { "tf_bot_pickup_weapons", "0", FCVAR_SERVER };

constexpr int kMaxSeenItems = 16;		// P15cq.1: weapons in view a hostage-round Rebel bot weighs
constexpr int kRouteSearches = 4;		// P15cq.1 (D1.8): path searches per perception tick

tf_bot::TraceBudget g_budget;		// P15ct.1 (R3): one budget for every bot, shared per living bot

bool TakeTrace( int bot, bool priority )		// one perception trace out of the shared per-second budget
{
	return g_budget.Take( bot, priority );
}

bool IsHostileMonster( CBasePlayer *pl, CBaseEntity *e )
{
	if( !( e->pev->flags & FL_MONSTER ) || e->pev->deadflag != DEAD_NO || e->pev->health <= 0 )
		return false;
	const int rel = pl->IRelationship( e );
	return rel == R_DL || rel == R_HT || rel == R_NM;
}

bool IsHostilePlayer( CBasePlayer *pl, CBaseEntity *e )
{
	if( !e->IsPlayer() || e == pl || e->pev->deadflag != DEAD_NO || e->pev->health <= 0 )
		return false;
	if( g_pGameRules && g_pGameRules->PlayerRelationship( pl, e ) == GR_TEAMMATE )
		return false;
	return true;
}
}

bool tf_bot_perception::IsHostile( CBasePlayer *bot, CBaseEntity *e )
{
	return bot && e && IsHostilePlayer( bot, e );
}

float tf_bot_perception::Fov( void )
{
	const float f = tf_bot_fov.value;
	return f < 60.0f ? 60.0f : ( f > 140.0f ? 140.0f : f );
}

int tf_bot_perception::FindWeaponsInReach( CBasePlayer *pl, int slot, const char *skipClass, float radius, WeaponSpot *out, int max )
{
	int n = 0;
	float dist[8];
	if( max > 8 ) max = 8;
	CBaseEntity *it = nullptr;
	while(( it = UTIL_FindEntityInSphere( it, pl->pev->origin, radius )) != nullptr )
	{
		if( it->pev->flags & FL_KILLME )
			continue;
		const char *cn = STRING( it->pev->classname );
		const char *wc = nullptr;
		if( !strcmp( cn, "weaponbox" ))
		{
			if( it->pev->owner == pl->edict() || !( it->pev->flags & FL_ONGROUND ))
				continue;		// the box the bot dropped itself, or one still in the air
			CWeaponBox *box = (CWeaponBox *)it;
			if( box->TF_IsBomb())
				continue;
			for( int s = 0; s < MAX_ITEM_TYPES && !wc; s++ )
			{
				CBasePlayerItem *bi = box->m_rgpPlayerItems[s];
				if( !bi || bi->TF_IsBomb() || bi->iWeaponID() <= 0 || bi->iWeaponID() >= MAX_WEAPONS || CBaseWeaponContext::ItemInfoArray[bi->iWeaponID()].iSlot != slot )
					continue;
				const tf_weapon_registry::WeaponEntry *bwe = tf_weapon_registry::FindById( bi->iWeaponID());
				if( bwe && !tf_weapon_registry::BotMayCarry( bwe->weaponClass ))
					continue;		// P15az.5 (D12): a bot never walks to a shield
				if( tf_vip_server::PickupBanned( pl, bi->iWeaponID()))
					continue;		// P15ba.4: nor to a weapon the VIP round bans
				CBasePlayerWeapon *gun = (CBasePlayerWeapon *)bi->GetWeaponPtr();
				if( gun && gun->m_pWeaponContext && gun->iMaxClip() > 0 && tf_bot::MagazineLow( gun->m_pWeaponContext->m_iClip, gun->iMaxClip()))
					continue;		// a dropped weapon with an empty or nearly empty magazine does not help
				wc = STRING( bi->pev->classname );
			}
		}
		else if( !strcmp( cn, "armoury_entity" ))
		{
			CArmoury *a = (CArmoury *)it;
			const char *c = a->HasItem() ? a->WeaponClassname() : nullptr;
			const tf_weapon_registry::WeaponEntry *we = c ? tf_weapon_registry::FindByClassname( c ) : nullptr;
			if( we && we->weaponClass != tf_weapon_registry::WeaponClass::Equipment && tf_weapon_registry::BotMayCarry( we->weaponClass ) && CBaseWeaponContext::ItemInfoArray[we->weaponId].iSlot == slot && !tf_vip_server::PickupBanned( pl, we->weaponId ))
				wc = c;
		}
		if( !wc || ( skipClass && !strcmp( wc, skipClass )))
			continue;
		const float d = ( it->pev->origin - pl->pev->origin ).Length();
		int at = n;
		while( at > 0 && dist[at - 1] > d )
			at--;
		if( at >= max )
			continue;
		const int last = n < max ? n : max - 1;
		for( int k = last; k > at; k-- )
		{
			out[k] = out[k - 1];
			dist[k] = dist[k - 1];
		}
		out[at].ent = it->entindex();
		out[at].pos = it->pev->origin;
		strncpy( out[at].classname, wc, sizeof( out[at].classname ) - 1 );
		out[at].classname[sizeof( out[at].classname ) - 1] = 0;
		dist[at] = d;
		if( n < max ) n++;
	}
	return n;
}

bool tf_bot_perception::ShotPasses( CBasePlayer *shooter, const Vector &from, const Vector &to, int targetEnt )
{
	Vector start = from;
	edict_t *ignore = shooter->edict();
	for( int pass = 0; pass < 4; pass++ )
	{
		TraceResult tr;
		UTIL_TraceLine( start, to, dont_ignore_monsters, dont_ignore_glass, ignore, &tr );
		if( tr.flFraction >= 1.0f )
			return true;
		CBaseEntity *hit = tr.pHit ? CBaseEntity::Instance( tr.pHit ) : nullptr;
		if( !hit )
			return false;
		if( hit->entindex() == targetEnt )
			return true;
		if( strcmp( STRING( hit->pev->classname ), "func_breakable" ) || hit->pev->health <= 0 )
			return false;		// a solid wall, a door, the world, anything else: the shot does not pass (no wall penetration)
		start = tr.vecEndPos + ( to - from ).Normalize() * 2.0f;
		ignore = hit->edict();
	}
	return false;
}

bool tf_bot_perception::HostageRebelPickup( CBasePlayer *pl )
{
	return pl && pl->m_tfTeam == tf_teams::Team::Rebel && g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->Kind() == tf_game_mode::Mode::HostageRescue && !tf_ghost_server::IsGhostTeam( pl );
}

bool tf_bot_perception::PickupEnabled( void )
{
	return tf_bot_pickup_weapons.value != 0.0f && !tf_gungame_server::MatchOn();	// P15cz.4 (D4.2): no pick-up walks in a Gun game match (a dry bot fights with the knife)
}

int tf_bot_perception::TracesUsedThisSecond( void )
{
	return g_budget.Used();
}

void tf_bot_perception::RegisterCvars( void )
{
	CVAR_REGISTER( &tf_bot_fov );
	CVAR_REGISTER( &tf_bot_trace_budget );
	CVAR_REGISTER( &tf_bot_pickup_weapons );
}

bool tf_bot_perception::Sees( CBasePlayer *viewer, CBaseEntity *target )
{
	return SeeCheck( viewer, target, false ) == SightResult::Seen;
}

#ifdef TF_DEV_TESTS
namespace
{
double g_perfFrameMs = 0.0, g_perfSumMs = 0.0, g_perfMaxMs = 0.0;
int g_perfFrames = 0;
float g_perfStart = -100.0f;
}
#endif

void tf_bot_perception::UpdateTimed( CTfBot &bot, float now )
{
#ifdef TF_DEV_TESTS
	if( TF_BotPerceptionTime())
	{
		const auto t0 = std::chrono::steady_clock::now();
		Update( bot, now );
		g_perfFrameMs += std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - t0 ).count();
		return;
	}
#endif
	Update( bot, now );
}

void tf_bot_perception::StartFrame( void )
{
#ifdef TF_DEV_TESTS
	// P15ct.1: the cost of the bots' perception in the frame that just ended, one TFBOTPERF line every 5 s (tf_dev_bot_perception_time 1)
	if( TF_BotPerceptionTime())
	{
		g_perfFrames++;
		g_perfSumMs += g_perfFrameMs;
		if( g_perfFrameMs > g_perfMaxMs )
			g_perfMaxMs = g_perfFrameMs;
		g_perfFrameMs = 0.0;
		if( gpGlobals->time - g_perfStart >= 5.0f )
		{
			if( g_perfStart >= 0.0f && g_perfFrames > 0 )
				ALERT( at_console, "TFBOTPERF perception bots=%d frames=%d avg-ms=%.4f max-ms=%.4f\n", tf_bot_manager::Count(), g_perfFrames, g_perfSumMs / g_perfFrames, g_perfMaxMs );
			g_perfStart = gpGlobals->time;
			g_perfFrames = 0;
			g_perfSumMs = g_perfMaxMs = 0.0;
		}
	}
#endif
	// P15ct.1 (R3): the window rolls here; the living bots share the budget
	g_budget.SetBudget( TF_BotFireOld() ? 600 : (int)tf_bot_trace_budget.value );
	g_budget.SetFirstCome( TF_BotFireOld());
	int living = 0;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( p && p->IsPlayer() && p->IsAlive() && ( p->pev->flags & FL_FAKECLIENT ))
			living++;
	}
	g_budget.BeginFrame( gpGlobals->time, living );
	int used, denied, bots;
	if( g_budget.WindowClosed( gpGlobals->time, used, denied, bots ))
		ALERT( at_console, "TFBOT trace-budget used=%d denied=%d bots=%d\n", used, denied, bots );
}

tf_bot_perception::SightResult tf_bot_perception::SeeCheck( CBasePlayer *viewer, CBaseEntity *target, bool priority )
{
	if( !viewer || !target )
		return SightResult::NotSeen;
	const Vector eye = viewer->EyePosition();
	const Vector centre = target->pev->origin + ( target->pev->mins + target->pev->maxs ) * 0.5f;
	Vector to = centre - eye;
	const float dist = to.Length();
	if( dist < 1.0f )
		return SightResult::Seen;
	// P15ck.6 (D6.5): weather fog caps what a bot sees at the distance where the fog is 90 % opaque (hearing, the radar and the server's position notes are unchanged; no fog, no cap: night alone changes nothing)
	const int fogByte = tf_weather_server::WeatherFogByte();
	if( tf_weather_fog::BotSightBlocked( fogByte, dist ))
	{
#ifdef TF_DEV_TESTS
		static float s_loggedAt[33][1025];
		const int bi = viewer->entindex(), ti = target->entindex();
		if( bi > 0 && bi < 33 && ti >= 0 && ti < 1025 && gpGlobals->time - s_loggedAt[bi][ti] >= 1.0f )
		{
			s_loggedAt[bi][ti] = gpGlobals->time;
			ALERT( at_console, "TFBOTFOG bot=%d target=%d dist=%.0f cap=%.0f seen=0\n", bi, ti, dist, tf_weather_fog::BotSightDistance( fogByte ));
		}
#endif
		return SightResult::NotSeen;
	}
	UTIL_MakeVectors( viewer->pev->v_angle );
	const float cosHalf = cosf( Fov() * 0.5f * 3.14159265f / 180.0f );
	if( DotProduct( gpGlobals->v_forward, to * ( 1.0f / dist )) < cosHalf )
		return SightResult::NotSeen;
	// head, chest, feet (SyPB CheckVisibility body parts)
	const Vector pts[3] = { Vector( centre.x, centre.y, target->pev->origin.z + target->pev->maxs.z - 4.0f ), centre, Vector( centre.x, centre.y, target->pev->origin.z + target->pev->mins.z + 6.0f ) };
	for( int i = 0; i < 3; i++ )
	{
		if( !TakeTrace( viewer->entindex(), priority ))
			return SightResult::Unknown;		// P15ct.1: a refused trace is not a failed sight
		TraceResult tr;
		UTIL_TraceLine( eye, pts[i], dont_ignore_monsters, dont_ignore_glass, viewer->edict(), &tr );
		if( tr.flFraction >= 1.0f || tr.pHit == target->edict())
			return SightResult::Seen;
	}
	return SightResult::NotSeen;
}

bool tf_bot_perception::ComputeShieldView( CBasePlayer *bot, CBasePlayer *holder, CTfBotShieldView &out, float now, bool ignoreBox, bool takeBudget )
{
	out = CTfBotShieldView();
	if( !bot || !holder || !holder->IsPlayer())
		return false;
	tf_shield::Box box;
	int reduction = 0;
	tf_shield::Carry carry = tf_shield::Carry::None;
	const bool hasBox = tf_shield_server::BoxFor( holder, box, reduction, carry );
	if( !hasBox && !ignoreBox )
		return false;
	tf_shield_server::BodySample bs[24];
	const int n = tf_shield_server::BodySamples( holder, bs, 24 );
	if( n <= 0 )
		return false;
	const Vector eye = bot->EyePosition();
	const float e[3] = { eye.x, eye.y, eye.z };
	out.ent = holder->entindex();
	out.carry = (tf_bot::ShieldCarry)(int)carry;
	out.reduction = reduction;
	out.at = now;
	out.facingYaw = holder->pev->angles.y;
	if( hasBox )
	{
		out.boxCentre = Vector( box.centre[0], box.centre[1], box.centre[2] );
		// the melee line (the attacker's eye to the holder's origin, tf_shield_server::FilterDamage) misses the box
		const float o[3] = { holder->pev->origin.x, holder->pev->origin.y, holder->pev->origin.z };
		float f = 0.0f;
		out.meleeOpen = !tf_shield::SegmentHitsBox( box, e, o, f );
	}
	else
		out.meleeOpen = true;
	for( int i = 0; i < n; i++ )
	{
		tf_bot::BodyPart part;
		if( !tf_bot::PartOfHitgroup( bs[i].hitgroup, part ) || ( out.exposedMask & ( 1u << (int)part )))
			continue;
		const float p[3] = { bs[i].point.x, bs[i].point.y, bs[i].point.z };
		float f = 0.0f;
		if( !ignoreBox && hasBox && tf_shield::SegmentHitsBox( box, e, p, f ))
			continue;		// the box is on the way: a bullet to this part stops at the shield (pure math before the world trace)
		if( takeBudget && !TakeTrace( bot->entindex(), false ))
			break;
		TraceResult tr;
		// the line goes 16 u past the sample (a posed centre a few units off the engine's hitbox still meets it); the part is the one the trace really meets
		const Vector dir = ( bs[i].point - eye ).Normalize();
		UTIL_TraceLine( eye, bs[i].point + dir * 16.0f, dont_ignore_monsters, dont_ignore_glass, bot->edict(), &tr );
		if( tr.pHit != holder->edict())
			continue;		// a wall or another player in the way
		tf_bot::BodyPart hit;
		if( !tf_bot::PartOfHitgroup( tr.iHitgroup, hit ) || ( out.exposedMask & ( 1u << (int)hit )))
			continue;
		const float h[3] = { tr.vecEndPos.x, tr.vecEndPos.y, tr.vecEndPos.z };
		if( !ignoreBox && hasBox && tf_shield::SegmentHitsBox( box, e, h, f ))
			continue;
		out.exposedMask |= 1u << (int)hit;
		out.partPoint[(int)hit] = hit == part ? bs[i].point : tr.vecEndPos;
	}
	return true;
}

// P15cm.6 (H37): a hostage whose body is in the line from the shooter's eye to the target (tf_bot::HostageInLineOfFire): the shot is held, whichever team the shooter is on
namespace
{
int g_holdEnt = 0, g_holdShooter = 0;
float g_holdAt = -100.0f;
}

#ifdef TF_DEV_TESTS
namespace { int g_holdCount = 0, g_rebelPass = 0; }
int tf_bot_perception::HostageHolds( void ) { return g_holdCount; }
int tf_bot_perception::HostageRebelPasses( void ) { return g_rebelPass; }
#endif

int tf_bot_perception::HostageHoldFor( CBasePlayer *shooter, float now )
{
	return shooter && g_holdShooter == shooter->entindex() && now - g_holdAt < 0.25f ? g_holdEnt : 0;
}

// P15ct.4 (R5): the aim cone of a shooter at a distance (a bot: its difficulty and weapon, two seconds on the target; another shooter: about 1.15 degrees, the old 2 % of the distance)
float tf_bot_perception::AimConeFor( CBasePlayer *shooter, float dist, float timeOnTarget, bool targetCrouched )
{
	CTfBot *b = shooter ? tf_bot_manager::Find( shooter->entindex()) : nullptr;
	if( !b )
		return 1.15f;
	const int wid = shooter->m_pActiveItem ? shooter->m_pActiveItem->iWeaponID() : 0;
	const float acc = tf_bot::BotAimAccuracy( b->Difficulty(), wid, timeOnTarget );
	const float cone = tf_bot::BotAimConeDeg( acc, targetCrouched );
	// P15cv.6: a Special Force bot in a Ghost match shoots at a ghost (the only enemy): its real shot cone is the wider ghost cone (CTfBot::AimShot), so the hold-fire margin uses it too
	if( tf_ghost_server::MatchOn() && shooter->m_tfTeam == tf_teams::Team::SpecialForce )
		return tf_bot::GhostSfHoldConeDeg( cone, acc, dist, targetCrouched );
	return cone;
}

namespace
{
// the hostages this shooter must not hit (H63): a Special Force shooter every hostage, a Rebel the ones Special Force does not lead
int ProtectedHostages( CBasePlayer *shooter, float ( *feet )[3], float *height, int *entOf, int cap, int &living, bool everyHostage = false )
{
	living = 0;
	if( !shooter || !g_pGameRules || !g_pGameRules->Mode() || !g_pGameRules->Mode()->KeepsHostages())
		return 0;
	tf_bot::HostageView hv[tf_hostage_server::kMaxRecords];
	const int nh = tf_hostage_server::Snapshot( hv, tf_hostage_server::kMaxRecords, nullptr );
	living = nh;
	const bool rebel = shooter->m_tfTeam == tf_teams::Team::Rebel;		// P15cv.5 (H127): a Rebel (a ghost's knife too) holds fire for no hostage
	( void )everyHostage;		// P15cu.6b: the knife spares every hostage (a Special Force-led one too: a ghost hits it only under the hunter rule)
	int nk = 0;
	for( int i = 0; i < nh && nk < cap; i++ )
	{
		if( !tf_bot::HoldsFireFor( rebel, tf_hostage_server::ControlOfIndex( hv[i].ent )))
			continue;
		for( int a = 0; a < 3; a++ )
			feet[nk][a] = hv[i].pos[a];
		height[nk] = hv[i].height;
		entOf[nk++] = hv[i].ent;
	}
	return nk;
}
}

// P15cu.6b: the knife reaches only a short way: a hostage (every one: a ghost hits a Special Force-led hostage only under the hunter rule, GhostHostageMove) whose body is within reachU of the eye along the swing holds it
bool tf_bot_perception::HostageInMeleeLine( CBasePlayer *bot, const Vector &aimDir, float reachU )
{
	float feet[tf_hostage_server::kMaxRecords][3], height[tf_hostage_server::kMaxRecords];
	int entOf[tf_hostage_server::kMaxRecords], nh = 0;
	const int nk = ProtectedHostages( bot, feet, height, entOf, tf_hostage_server::kMaxRecords, nh, true );
	if( nk == 0 )
		return false;
	const Vector eye = bot->EyePosition();
	const Vector end = eye + aimDir * reachU;
	const float m[3] = { eye.x, eye.y, eye.z }, t[3] = { end.x, end.y, end.z };
	return tf_bot::HostageInLineOfFire( m, t, feet, height, nk, nullptr, 8.0f );
}

bool tf_bot_perception::HostageInLine( CBasePlayer *shooter, const Vector &aimDir, float dist, float timeOnTarget )
{
	float feet[tf_hostage_server::kMaxRecords][3], height[tf_hostage_server::kMaxRecords];
	int entOf[tf_hostage_server::kMaxRecords], nh = 0;
	const int nk = ProtectedHostages( shooter, feet, height, entOf, tf_hostage_server::kMaxRecords, nh );
	if( nk == 0 )
		return false;
	const bool rebel = shooter->m_tfTeam == tf_teams::Team::Rebel;
	const Vector eye = shooter->EyePosition();
	const float reach = dist + tf_bot::kHostageBeyondTarget;	// a shot that misses the target flies on: a hostage standing just behind him is in the line too
	const Vector end = eye + aimDir * reach;
	const float m[3] = { eye.x, eye.y, eye.z }, t[3] = { end.x, end.y, end.z };
	const float margin = tf_bot::HostageAimMargin( reach, AimConeFor( shooter, dist, timeOnTarget, false ));
	int which = -1;
	if( !tf_bot::HostageInLineOfFire( m, t, feet, height, nk, &which, margin ))
	{
#ifdef TF_DEV_TESTS
		if( rebel && nk < nh )
		{
			// P15cq.9 (H63): a Special Force-led hostage stands in the line and does not stop a Rebel's fire: count it when it really is in the line
			tf_bot::HostageView hv[tf_hostage_server::kMaxRecords];
			const int n3 = tf_hostage_server::Snapshot( hv, tf_hostage_server::kMaxRecords, nullptr );
			float f2[tf_hostage_server::kMaxRecords][3], h2[tf_hostage_server::kMaxRecords];
			int n2 = 0;
			for( int i = 0; i < n3; i++ )
				if( !tf_bot::HoldsFireFor( true, tf_hostage_server::ControlOfIndex( hv[i].ent )))
				{
					for( int a = 0; a < 3; a++ )
						f2[n2][a] = hv[i].pos[a];
					h2[n2++] = hv[i].height;
				}
			if( n2 > 0 && tf_bot::HostageInLineOfFire( m, t, f2, h2, n2, nullptr, margin ))
				g_rebelPass++;
		}
#else
		( void )rebel;
		( void )nh;
#endif
		return false;
	}
	g_holdEnt = entOf[which];
#ifdef TF_DEV_TESTS
	g_holdCount++;
#endif
	g_holdShooter = shooter->entindex();
	g_holdAt = gpGlobals->time;
	return true;
}

// P15ct.4 (R5): the first of the aim points (the bot's preferred order) whose shot clears every protected hostage with the bot's real cone; -2 = no hostage rule applies (not a hostage round, or no protected hostage:
// the caller keeps its point and the usual friend check), -1 = every point is blocked (the shot is held, the blocking hostage is latched for HostageHoldFor), else the index of the clear point
int tf_bot_perception::HostageClearAimPoint( CBasePlayer *shooter, const Vector *points, int n, float coneDeg )
{
	float feet[tf_hostage_server::kMaxRecords][3], height[tf_hostage_server::kMaxRecords];
	int entOf[tf_hostage_server::kMaxRecords], nh = 0;
	const int nk = ProtectedHostages( shooter, feet, height, entOf, tf_hostage_server::kMaxRecords, nh );
	if( nk == 0 || n <= 0 )
		return -2;
	const Vector eye = shooter->EyePosition();
	const float m[3] = { eye.x, eye.y, eye.z };
	float pts[8][3];
	const int np = n < 8 ? n : 8;
	for( int i = 0; i < np; i++ )
	{
		pts[i][0] = points[i].x;
		pts[i][1] = points[i].y;
		pts[i][2] = points[i].z;
	}
	int blocking = -1;
	const int pick = tf_bot::PickClearAimPoint( m, pts, np, coneDeg, feet, height, nk, &blocking );
	if( pick >= 0 )
		return pick;
	g_holdEnt = blocking >= 0 ? entOf[blocking] : entOf[0];
#ifdef TF_DEV_TESTS
	g_holdCount++;
#endif
	g_holdShooter = shooter->entindex();
	g_holdAt = gpGlobals->time;
	return -1;
}

bool tf_bot_perception::TeammateInLine( CBasePlayer *shooter, const Vector &aimDir, float dist )
{
	if( !shooter || !g_pGameRules )
		return false;
	const Vector eye = shooter->EyePosition();
	Vector side = CrossProduct( aimDir, Vector( 0, 0, 1 ));
	if( side.Length() < 0.01f )
		side = Vector( 1, 0, 0 );
	side = side.Normalize();
	const float off[3] = { 0.0f, tf_bot::kFriendCapsule, -tf_bot::kFriendCapsule };
	for( int i = 0; i < 3; i++ )
	{
		TraceResult tr;
		const Vector from = eye + side * off[i];
		UTIL_TraceLine( from, from + aimDir * dist, dont_ignore_monsters, dont_ignore_glass, shooter->edict(), &tr );
		if( tr.pHit && tr.flFraction < 1.0f )
		{
			CBaseEntity *e = CBaseEntity::Instance( tr.pHit );
			if( e && e->IsPlayer() && e != shooter && g_pGameRules->PlayerRelationship( shooter, e ) == GR_TEAMMATE )
				return true;
		}
	}
	return false;
}

bool tf_bot_perception::FriendInLine( CBasePlayer *shooter, const Vector &aimDir, float dist, float timeOnTarget )
{
	if( !shooter || !g_pGameRules )
		return false;
	if( HostageInLine( shooter, aimDir, dist, timeOnTarget ))
		return true;
	return TeammateInLine( shooter, aimDir, dist );
}

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_hunt_blind_cvar;		// tf_bot_hostage_test.cpp
#endif
void tf_bot_perception::Update( CTfBot &bot, float now )
{
	CBaseEntity *self = CBaseEntity::Instance( bot.Edict());
	if( !self || !self->IsPlayer())
		return;
	CBasePlayer *pl = (CBasePlayer *)self;
	if( !pl->IsAlive())
		return;
	tf_bot::Memory &mem = bot.Mem();
	CTfBot::Percept &pc = bot.Pc();
#ifdef TF_DEV_TESTS
	if( tf_dev_hunt_blind_cvar.value > 0.0f && bot.MissionRole() == tf_bot::Role::HuntRescue )
		return;		// P15ct.4b (tf_dev_hunt_blind 1): a hunter sees no enemy, so the hunt-ambush stage measures only its walk
#endif
	pc.seenCount = 0;
	pc.unknownEnt = 0;
	pc.item.valid = false;
	pc.item.hostagePick = false;
	pc.preAim = false;
	const tf_bot::DifficultyRow &row = tf_bot::RowFor( bot.Difficulty());
	const Vector eye = pl->EyePosition();

	// ---- Seen: candidates in a sphere, admitted only through the cone and trace gate ----
	// P15ba.9: a bot under a flashbang's white screen sees nothing new (it keeps what it remembered); the afterimage only slows its reaction (the brain)
	const bool blind = bot.SightNow( now ) == tf_bot::Sight::Blind;
	// P15cf.9 (D9.1 / D9.2): in a Ghost match a Special Force bot knows a ghost only by the notice rule (still never, 3 m, 10 m in sight, a hit): no Server note and no pre-aim for him
	const bool sfGhostBot = tf_ghost_server::MatchOn() && pl->m_tfTeam == tf_teams::Team::SpecialForce;
	const int targetIdx = bot.TargetEntNow();
	auto consider = [&]( CBaseEntity *e, bool priority )
	{
		const tf_bot::Entry *kept = nullptr;
		if( e == pl || ( e->pev->flags & FL_NOTARGET ))
			return;
		if( !IsHostilePlayer( pl, e ) && !IsHostileMonster( pl, e ))
			return;
		if( sfGhostBot && e->IsPlayer() && tf_ghost_server::IsGhost( (CBasePlayer *)e ))
		{
			// D9.3: hit by him within 1.5 s, else (moving) within 3 m, else in sight within 10 m; a still ghost is never noticed
			CBasePlayer *gh = (CBasePlayer *)e;
			const float gd = ( gh->pev->origin - pl->pev->origin ).Length();
			const bool inView = Sees( pl, e );
			const tf_bot::NoticeWhy why = tf_bot::NoticesGhost( tf_ghost_server::IsStill( gh ), gd, inView, bot.SinceHitByGhost( e->entindex(), now ));
			if( why == tf_bot::NoticeWhy::None )
				return;
			bot.NoteGhostNoticed( e->entindex(), now, why, gd );
			// P15cl.3 (D1, human 2026-12-25): only a running ghost in sight (or one that just hit the bot) is focused; a walking ghost, or one that brushes past, is a guess: a cue, never a Seen target
			if( tf_bot::FocusFor( why, tf_ghost_server::IsRunning( gh )) != tf_bot::GhostFocus::Focus )
			{
				bot.OnGhostGlimpse( e->entindex(), gh->pev->origin, gd, now );
				return;
			}
			bot.NoteGhostFocus( e->entindex(), now );
		}
		else
		{
			const SightResult sr = SeeCheck( pl, e, priority );
			if( sr == SightResult::NotSeen )
				return;
			if( sr == SightResult::Unknown )
			{
				if( priority )
					pc.unknownEnt = e->entindex();
				if( TF_BotFireOld())
					return;		// the before of the evidence: a refused trace was a failed sight
				// P15ct.1 (R3): the budget refused a trace: keep what the bot last knew of this enemy for one more think (never forget him and restart his reaction delay)
				if( !mem.KeepSeen( e->entindex(), now ))
					return;
				kept = mem.LastKnown( e->entindex());
			}
		}
		const Vector chest = kept ? Vector( kept->pos.x, kept->pos.y, kept->pos.z ) : e->pev->origin + ( e->pev->mins + e->pev->maxs ) * 0.5f;
		const float dist = ( chest - eye ).Length();
		bool facingMe = false;
		if( true )
		{
			UTIL_MakeVectors( e->pev->v_angle.Length() > 0.0f ? e->pev->v_angle : e->pev->angles );
			const Vector toMe = ( eye - chest ).Normalize();
			facingMe = DotProduct( gpGlobals->v_forward, toMe ) > 0.7f;
		}
		const bool shooting = e->IsPlayer() && ( e->pev->button & IN_ATTACK ) != 0;
		tf_bot::Vec3 p = { chest.x, chest.y, chest.z };
		if( !kept )
			mem.Note( e->entindex(), tf_bot::KnowSource::Seen, p, now, false );
		// P15s D12: a respawned (protected) enemy is known but not picked as the fight target while his 3 s of protection run
		if( e->IsPlayer() && tf_mode::Active() && tf_mode::Active()->IsSpawnProtected( (CBasePlayer *)e ))
		{
			static float s_loggedAt[33][33];
			const int bi = bot.Index(), ei = e->entindex();
			if( bi > 0 && bi < 33 && ei > 0 && ei < 33 && now - s_loggedAt[bi][ei] > 5.0f )
			{
				s_loggedAt[bi][ei] = now;
				ALERT( at_aiconsole, "TFBOT skip-target slot=%d enemy=%d why=protected\n", bi, ei );
			}
			return;
		}
		CTfBot::SeenInfo &s = pc.seen[pc.seenCount++];
		s.ent = e->entindex();
		s.dist = dist;
		s.facingMe = facingMe;
		s.shooting = shooting;
		s.carriesC4 = false;
		// P15bb.1 D1 / D7: what he carries, and whether the front of his shield-in-hand faces the bot within kShieldFrontalDeg (the fallback when no ShieldView is computed for him)
		s.shieldCarry = 0;
		s.frontal = false;
		s.primaryInHand = s.primaryOnBack = false;
		if( e->IsPlayer())
		{
			// P15cp.5 D5.3: the visible kit: a Primary-slot weapon in hand, or one drawn on his back
			{
				CBasePlayer *sp = (CBasePlayer *)e;
				const int aid = sp->m_pActiveItem ? sp->m_pActiveItem->iWeaponID() : -1;
				s.primaryInHand = aid >= 0 && aid < MAX_WEAPONS && CBaseWeaponContext::ItemInfoArray[aid].iSlot == 0;
				s.primaryOnBack = sp->TF_BackWeaponId() != 0;
			}
			tf_shield::Box fbx;
			int fred;
			tf_shield::Carry fcr;
			if( tf_shield_server::BoxFor( (CBasePlayer *)e, fbx, fred, fcr ))
			{
				s.shieldCarry = fcr == tf_shield::Carry::InHand ? 1 : ( fcr == tf_shield::Carry::OnBack ? 2 : 0 );
				UTIL_MakeVectors( Vector( 0, e->pev->v_angle.y, 0 ));
				const Vector flat = Vector( eye.x - e->pev->origin.x, eye.y - e->pev->origin.y, 0 );
				if( flat.Length() > 1.0f )
					s.frontal = DotProduct( gpGlobals->v_forward, flat.Normalize()) >= cosf( tf_bot::kShieldFrontalDeg * 3.14159265f / 180.0f );
			}
		}
		};
	// P15ct.1 (R3): the bot's current target gets its trace first, with priority (the budget never starves the fight); then the others
	CBaseEntity *tgtEnt = nullptr;
	if( !blind && targetIdx > 0 && targetIdx <= gpGlobals->maxEntities )
	{
		edict_t *te = INDEXENT( targetIdx );
		CBaseEntity *c = ( te && !FNullEnt( te )) ? CBaseEntity::Instance( te ) : nullptr;
		if( c && c != pl && ( c->pev->origin - eye ).Length() <= 2500.0f && ( IsHostilePlayer( pl, c ) || IsHostileMonster( pl, c )))
			tgtEnt = c;
	}
	if( tgtEnt && pc.seenCount < 8 )
		consider( tgtEnt, true );
	CBaseEntity *e = nullptr;
	while( !blind && ( e = UTIL_FindEntityInSphere( e, eye, 2500.0f )) != nullptr && pc.seenCount < 8 )
	{
		if( e == tgtEnt )
			continue;
		consider( e, false );
	}

	// ---- P15ba.8 (D3): the open body parts of the (at most two nearest) Seen enemies that carry a shield, recomputed at 5 Hz per holder ----
	{
		CTfBot::ShieldView old[2];
		const int oldCount = pc.shieldCount;
		for( int k = 0; k < oldCount && k < 2; k++ )
			old[k] = pc.shield[k];
		pc.shieldCount = 0;
		bool used[8] = {};
		for( int pass = 0; pass < 2; pass++ )
		{
			int best = -1;
			for( int i = 0; i < pc.seenCount; i++ )
				if( !used[i] && pc.seen[i].shieldCarry != 0 && ( best < 0 || pc.seen[i].dist < pc.seen[best].dist ))
				{
					// P15bb.1 D7: the two nearest Seen players that carry a shield (a holder is not skipped because two nearer players have none)
					CBaseEntity *he = INDEXENT( pc.seen[i].ent ) ? CBaseEntity::Instance( INDEXENT( pc.seen[i].ent )) : nullptr;
					if( he && he->IsPlayer())
						best = i;
				}
			if( best < 0 )
				break;
			used[best] = true;
			CBasePlayer *holder = (CBasePlayer *)CBaseEntity::Instance( INDEXENT( pc.seen[best].ent ));
			tf_shield::Box bx;
			int red;
			tf_shield::Carry cr;
			if( !tf_shield_server::BoxFor( holder, bx, red, cr ))
				continue;
			int reuse = -1;
			for( int k = 0; k < oldCount && k < 2; k++ )
				if( old[k].ent == pc.seen[best].ent && now - old[k].at < 0.2f )
					reuse = k;
			if( reuse >= 0 )
				pc.shield[pc.shieldCount++] = old[reuse];
			else if( ComputeShieldView( pl, holder, pc.shield[pc.shieldCount], now, false, true ))
				pc.shieldCount++;
		}
	}

	// ---- Server (Q-B12, lenient bots): every living enemy player's position, refreshed each tick; never allows aim or fire (only Seen does, Q-B13) ----
	// P15y: only the nearest tf_bot::kServerKnowMax hostile players are noted (a crowded server must not push the bot's own sightings out of its 16 entries)
	ITfGameMode *mode = tf_mode::Active();
	const int dropsBefore = mem.Drops();
	CBasePlayer *cand[32];
	float candDist[32];
	int nCand = 0;
	for( int i = 1; i <= gpGlobals->maxClients && nCand < 32; i++ )
	{
		CBasePlayer *enemy = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !enemy || enemy == pl || !enemy->IsPlayer() || !enemy->IsAlive() || !IsHostilePlayer( pl, enemy ) || ( enemy->pev->flags & FL_NOTARGET ))
			continue;
		if( sfGhostBot && tf_ghost_server::IsGhost( enemy ))
			continue;		// P15cf.9 (D9.2): no cheating knowledge of an invisible enemy
		cand[nCand] = enemy;
		candDist[nCand++] = ( enemy->pev->origin - pl->pev->origin ).Length();
	}
	int order[tf_bot::kServerKnowMax];
	const int nNear = tf_bot::NearestK( candDist, nCand, tf_bot::kServerKnowMax, order );
	for( int k = 0; k < nNear; k++ )
	{
		CBasePlayer *enemy = cand[order[k]];
		tf_bot::Vec3 p = { enemy->pev->origin.x, enemy->pev->origin.y, enemy->pev->origin.z };
		mem.Note( enemy->entindex(), tf_bot::KnowSource::Server, p, now, false );
		const float d = ( enemy->pev->origin - pl->pev->origin ).Length();
		if( d < 1500.0f && ( !pc.preAim || d < ( pc.preAimPos - pl->pev->origin ).Length()))
		{
			pc.preAim = true;		// pre-aim (6.6): the view leads toward the nearest known enemy while the bot walks; firing still waits for a sighting
			pc.preAimPos = enemy->pev->origin + Vector( 0, 0, 20 );
		}
	}
	// P15by.1 (D18 a): a shot heard within 25 m (a fresh Radar entry) replaces the pre-aim target: the view leads toward the firing position, whatever the distance
	if( const tf_bot::Entry *shot = tf_bot::FreshShotNews( mem, now, -1.0e9f ))
	{
		pc.preAim = true;
		pc.preAimPos = Vector( shot->pos.x, shot->pos.y, shot->pos.z + 20.0f );
	}
	if( mem.Drops() != dropsBefore )
	{
		static float s_nextFullLog[33];
		const int bi = bot.Index();
		if( bi > 0 && bi < 33 && now >= s_nextFullLog[bi] )
		{
			s_nextFullLog[bi] = now + 5.0f;
			int keptSeen = 0;
			for( int k = 0; k < mem.Count(); k++ )
				if( mem.At( k ).src == tf_bot::KnowSource::Seen && now - mem.At( k ).time <= tf_bot::kSeenStale )
					keptSeen++;
			const tf_bot::KnowSource d = mem.LastDropped();
			ALERT( at_aiconsole, "TFBOT memory full slot=%d dropped=%s kept-seen=%d\n", bi, d == tf_bot::KnowSource::Server ? "server" : ( d == tf_bot::KnowSource::Heard ? "heard" : ( d == tf_bot::KnowSource::Seen ? "seen" : ( d == tf_bot::KnowSource::LastSeen ? "lastseen" : ( d == tf_bot::KnowSource::Hit ? "hit" : "other" )))), keptSeen );
		}
	}

	// ---- Heard: combat and player sounds that reach the bot (the hearing scale of the difficulty), the position with an error of +-10 % of the distance ----
	for( int i = bot.DeafNow( now ) ? SOUNDLIST_EMPTY : CSoundEnt::ActiveList(); i != SOUNDLIST_EMPTY; )		// P15ba.9: the ears ring: nothing is heard
	{
		CSound *snd = CSoundEnt::SoundPointerForIndex( i );
		if( !snd )
			break;
		if(( snd->m_iType & ( bits_SOUND_COMBAT | bits_SOUND_PLAYER )) && snd->m_iVolume > 0 )
		{
			const float d = ( snd->m_vecOrigin - pl->pev->origin ).Length();
			// a footstep is only heard close by (400 u); gunfire and explosions as far as their volume reaches
			const float reach = ( snd->m_iType & bits_SOUND_COMBAT ) ? snd->m_iVolume * row.hearing : fminf( 400.0f, snd->m_iVolume * row.hearing );
			if( d > 64.0f && d <= reach )
			{
				const float err = d * 0.1f;
				tf_bot::Vec3 p = { snd->m_vecOrigin.x + RANDOM_FLOAT( -err, err ), snd->m_vecOrigin.y + RANDOM_FLOAT( -err, err ), snd->m_vecOrigin.z };
				mem.Note( -1, tf_bot::KnowSource::Heard, p, now, false );
			}
		}
		i = snd->m_iNext;
	}

	// ---- the bomb (phase C): only what the visibility rule allows this bot (a Special Force bot: while a living SF player sees it or defuses it) ----
	if( mode && mode->KeepsBombSites())
	{
		CBaseEntity *be = nullptr;
		tf_bomb_vis::Kind kind = tf_bomb_vis::Kind::Carried;
		CBasePlayer *carrier = nullptr;
		if( tf_bomb_vis::Current( be, kind, carrier ))
		{
			// Q-B12: every bot knows the bomb (carried, dropped or planted) and where it is; human clients keep the P15i gates
			const Vector bp = ( kind == tf_bomb_vis::Kind::Carried && carrier ) ? carrier->pev->origin : ( be ? be->pev->origin : pl->pev->origin );
			const tf_bot::BombKind bk = kind == tf_bomb_vis::Kind::Carried ? tf_bot::BombKind::Carried : ( kind == tf_bomb_vis::Kind::Dropped ? tf_bot::BombKind::Dropped : tf_bot::BombKind::Planted );
			tf_bot::Vec3 p = { bp.x, bp.y, bp.z };
			// P15cf.1 (D1.6): a Special Force bot learns where a DROPPED C4 lies only once a Special Force player (bot or human) has seen it; until then it knows only that it is on the floor
			const bool sfBlind = kind == tf_bomb_vis::Kind::Dropped && pl->m_tfTeam == tf_teams::Team::SpecialForce && !tf_bomb_drop::SpecialForceKnows();
			mem.NoteBomb( bk, &p, !sfBlind, now );
			const int src = ( carrier == pl ) ? 2 : 4;		// carrier / server
			if( src != bot.BombSource() )
			{
				bot.SetBombSource( src );
				ALERT( at_aiconsole, "TFBOT bombknow slot=%d kind=%s source=%s\n", bot.Index(), tf_bomb_vis::KindName( kind ), src == 2 ? "carrier" : "server" );
			}
		}
		else
			mem.NoteBomb( tf_bot::BombKind::None, nullptr, false, now );
	}

	// ---- items: a weapon lying in view within 600 u (a human sees it), never while an enemy is known ----
	// P15cq.1 (D1.8, H56): a Rebel bot of a hostage round goes for a stronger weapon it sees and can reach, whatever tf_bot_pickup_weapons says
	const bool hostageRebel = HostageRebelPickup( pl );
	tf_bot::ItemSeen seen[kMaxSeenItems];
	CBaseEntity *seenEnt[kMaxSeenItems];
	int seenWid[kMaxSeenItems];
	int seenN = 0;
	if(( PickupEnabled() || hostageRebel ) && !bot.IsVipBot())		// P15ba.6: the bot VIP never looks for a weapon on the ground
	{
		float best = 1e9f;
		CBaseEntity *it = nullptr;
		while(( it = UTIL_FindEntityInSphere( it, pl->pev->origin, 600.0f )) != nullptr )
		{
			const char *cn = STRING( it->pev->classname );
			int wclass = -1, wid = 0;
			if( !strcmp( cn, "weaponbox" ))
			{
				CWeaponBox *box = (CWeaponBox *)it;
				for( int s = 0; s < MAX_ITEM_TYPES && wclass < 0; s++ )
					if( box->m_rgpPlayerItems[s] )
					{
						const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( box->m_rgpPlayerItems[s]->iWeaponID());
						if( we && !tf_vip_server::PickupBanned( pl, we->weaponId ))	// P15ba.4: a banned weapon is no pickup target
							wclass = (int)we->weaponClass, wid = we->weaponId;
					}
			}
			else if( !strncmp( cn, "weapon_", 7 ) && it->pev->owner == nullptr && !( it->pev->effects & EF_NODRAW ))
			{
				const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindByClassname( cn );
				if( we && !tf_vip_server::PickupBanned( pl, we->weaponId ))
					wclass = (int)we->weaponClass, wid = we->weaponId;
			}
			if( wclass < 0 || wclass > 5 )
				continue;
			const float d = ( it->pev->origin - pl->pev->origin ).Length();
			if( hostageRebel )
			{
				// every visible candidate, the route of the nearest ones is measured below
				if( seenN >= kMaxSeenItems || !TFRadar_IsPointSpottedBy( pl, it->pev->origin + Vector( 0, 0, 4 ), it ))
					continue;
				seen[seenN].ent = it->entindex();
				seen[seenN].weaponClass = wclass;
				seenWid[seenN] = wid;
				seen[seenN].routeLen = d;		// the straight distance for now; replaced by the measured route
				seenEnt[seenN++] = it;
				continue;
			}
			if( d >= best || !TFRadar_IsPointSpottedBy( pl, it->pev->origin + Vector( 0, 0, 4 ), it ))
				continue;
			best = d;
			pc.item.valid = true;
			pc.item.ent = it->entindex();
			pc.item.pos = it->pev->origin;
			pc.item.weaponClass = wclass;
		}
		if( hostageRebel && seenN > 0 )
		{
			// at most kRouteSearches path searches per tick: the nearest candidates first (all lie within 600 u straight)
			for( int i = 0; i < seenN; i++ )
				for( int j = i + 1; j < seenN; j++ )
					if( seen[j].routeLen < seen[i].routeLen )
					{
						const tf_bot::ItemSeen t = seen[i]; seen[i] = seen[j]; seen[j] = t;
						CBaseEntity *te = seenEnt[i]; seenEnt[i] = seenEnt[j]; seenEnt[j] = te;
						const int tw = seenWid[i]; seenWid[i] = seenWid[j]; seenWid[j] = tw;
					}
			for( int i = 0; i < seenN; i++ )
			{
				if( i >= kRouteSearches )
				{
					seen[i].routeLen = -1.0f;		// not measured this tick
					continue;
				}
				const float cost = bot.RouteCostTo( pl, seenEnt[i]->pev->origin );
				seen[i].routeLen = cost >= 99999.0f ? -1.0f : cost;
			}
			// the primary is the weapon of HUD slot 0 (the server item lists are not indexed by HUD slot)
			const tf_weapon_registry::WeaponEntry *pwe = nullptr;
			for( int t = 0; t < MAX_ITEM_TYPES && !pwe; t++ )
				for( CBasePlayerItem *pi = pl->m_rgpPlayerItems[t]; pi && !pwe; pi = pi->m_pNext )
					if( !pi->TF_IsBomb() && pi->iWeaponID() > 0 && pi->iWeaponID() < MAX_WEAPONS && CBaseWeaponContext::ItemInfoArray[pi->iWeaponID()].iSlot == 0 )
						pwe = tf_weapon_registry::FindById( pi->iWeaponID());
			const int pick = tf_bot::PickBestItem( seen, seenN, pwe ? (int)pwe->weaponClass : -1, bot.Difficulty(), bot.Personality(), tf_bot::kHostageRebelPickupRoute );
			if( pick >= 0 )
			{
				pc.item.valid = true;
				pc.item.hostagePick = true;
				pc.item.route = seen[pick].routeLen;
				pc.item.weaponId = seenWid[pick];
				pc.item.ent = seen[pick].ent;
				pc.item.pos = seenEnt[pick]->pev->origin;
				pc.item.weaponClass = seen[pick].weaponClass;
			}
		}
	}

	// ---- P15bb.6 (D7): a ballistic shield lying in view within 600 u, for a bot with a free Primary slot whose team is under its count (not gated by tf_bot_pickup_weapons: that is about guns) ----
	if( !pc.item.valid && !bot.IsVipBot() && tf_bot_manager::ShieldPickupOk( pl, pc.seenCount > 0 ))
	{
		float best = 1e9f;
		CBaseEntity *it = nullptr;
		while(( it = UTIL_FindEntityInSphere( it, pl->pev->origin, tf_bot::kShieldPickupRange )) != nullptr )
		{
			const char *cn = STRING( it->pev->classname );
			bool isShield = false;
			if( !strcmp( cn, "weaponbox" ))
			{
				CWeaponBox *box = (CWeaponBox *)it;
				for( int s = 0; s < MAX_ITEM_TYPES && !isShield; s++ )
					if( box->m_rgpPlayerItems[s] && !strcmp( STRING( box->m_rgpPlayerItems[s]->pev->classname ), "weapon_ballisticshield" ))
						isShield = true;
			}
			else if( !strcmp( cn, "weapon_ballisticshield" ))
				isShield = it->pev->owner == nullptr && !( it->pev->effects & EF_NODRAW );
			else if( !strcmp( cn, "armoury_entity" ))
			{
				CArmoury *a = (CArmoury *)it;
				const char *c = a->HasItem() ? a->WeaponClassname() : nullptr;
				isShield = c && !strcmp( c, "weapon_ballisticshield" );
			}
			if( !isShield )
				continue;
			const float d = ( it->pev->origin - pl->pev->origin ).Length();
			if( d >= best )
				continue;
			TraceResult tr;		// a clear line from the eye to the item (a bot turns to look at what lies near it: no view cone for the shield)
			UTIL_TraceLine( eye, it->pev->origin + Vector( 0, 0, 4 ), ignore_monsters, dont_ignore_glass, pl->edict(), &tr );
			if( tr.flFraction < 1.0f && tr.pHit != it->edict())
				continue;
			best = d;
			pc.item.valid = true;
			pc.item.ent = it->entindex();
			pc.item.pos = it->pev->origin;
			pc.item.weaponClass = tf_bot::kClassShield;
		}
	}
}
