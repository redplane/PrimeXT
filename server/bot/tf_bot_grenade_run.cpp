/*
tf_bot_grenade_run.cpp - Tactical Force P15ba.10: bots carry and throw M61 grenades and flashbangs (CTfBot members)
The round give (the human loadout's give + TopUpReserve), the opportunity check (hunt, route, duel, group), the landing choice (a flash that blinds the enemy and not the
bot or its team, a frag that hurts only the enemy), the aim against the real flight (tf_grenade physics, traced), the ThrowGrenade task (the real pull-pin / release states)
and the push that follows. The pure rules are game_shared/bot/tf_bot_grenade.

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
#include "gamerules.h"
#include "gamerules/tf_mode.h"
#include "tf_vip_server.h"
#include "tf_ghost_server.h"
#include "tf_hostage_server.h"	// P15cm.6
#include "tf_ghost_rules.h"
#include "tf_loadout_server.h"
#include "tf_flash_trace.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/tf_flashbang.h"
#include "bot/tf_bot.h"
#include "bot/tf_bot_chat_server.h"
#include "bot/tf_bot_nav.h"
#include "bot/tf_bot_steer.h"
#include "bot/tf_bot_perception.h"
#include "bot/tf_bot_manager.h"
#include "nav/tf_nav_world.h"
#include "tf_zombie_server.h"
#include <math.h>

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_ghost_b_cvar;
static bool SneakBHostageOn( void ) { return tf_dev_ghost_b_cvar.value > 0.0f; }		// P15cu.6b: 0 = the flashbang of tf-base-460 (the evidence's baseline)
#else
static bool SneakBHostageOn( void ) { return true; }
#endif
#include <string.h>

using namespace tf_bot;

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_bot_throwwill_cvar;	// -1 roll, 0 never, 1 always (tf_bot_manager.cpp)
extern cvar_t tf_dev_bot_throwhold_cvar;	// seconds the pin stays out before the release (the abort test), 0 = none
#endif

namespace
{
constexpr float kRad2Deg = 180.0f / 3.14159265f;
constexpr float kThrowTimeout = 5.0f, kAimTolerance = 1.2f;
constexpr int kFlashMaxCand = 40;			// P15ba.11: flash landing candidates per search (was 20)
constexpr float kFlashReachBound = 560.0f;	// a candidate whose burst is farther than this from the bot's eye is not traced (the throw reaches 472 u; the real test is the traced flight)

int WeaponIdOf( GrenadeKind k ) { return k == GrenadeKind::Flash ? WEAPON_FLASHBANG : WEAPON_M61; }
const char *ClassOfKind( GrenadeKind k ) { return k == GrenadeKind::Flash ? "weapon_flashbang" : "weapon_m61"; }
const tf_grenade::Def &DefOfKind( GrenadeKind k ) { return *tf_grenade::DefFor( WeaponIdOf( k )); }
Vec3 V( const Vector &v ) { Vec3 r = { v.x, v.y, v.z }; return r; }

CBasePlayerItem *FindItem( CBasePlayer *pl, const char *classname )
{
	for( int s = 0; s < MAX_ITEM_TYPES; s++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			if( !strcmp( STRING( it->pev->classname ), classname ))
				return it;
	return nullptr;
}

CGrenadeWeaponContext *CtxOf( CBasePlayerItem *it )
{
	CBasePlayerWeapon *w = it ? (CBasePlayerWeapon *)it->GetWeaponPtr() : nullptr;
	CBaseWeaponContext *c = w ? w->m_pWeaponContext.get() : nullptr;
	return ( c && c->UsesGrenadeAnims()) ? static_cast<CGrenadeWeaponContext *>( c ) : nullptr;
}

float Yaw( const Vector &from, const Vector &to ) { return atan2f( to.y - from.y, to.x - from.x ) * kRad2Deg; }

// the living players on the bot's side (never the bot): the game rules' friend / foe gate
int Teammates( CBasePlayer *pl, CBasePlayer **out, int max )
{
	int n = 0;
	for( int i = 1; i <= gpGlobals->maxClients && n < max; i++ )
	{
		CBasePlayer *o = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !o || o == pl || !o->IsPlayer() || !o->IsAlive() || tf_bot_perception::IsHostile( pl, o ))
			continue;
		out[n++] = o;
	}
	return n;
}

// P15ba.11: a landing on a slope or a stair edge cannot pass the aim (the first landing must be on a flat floor), so it is not worth a traced search
bool FlatFloorAt( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 16 ), p - Vector( 0, 0, 32 ), ignore_monsters, nullptr, &tr );
	return tr.flFraction < 1.0f && tr.vecPlaneNormal.z >= kFlatFloorNormalZ;
}

Vector FloorOf( const Vector &p )
{
	TraceResult tr;
	UTIL_TraceLine( p + Vector( 0, 0, 8 ), p - Vector( 0, 0, 160 ), ignore_monsters, nullptr, &tr );
	return tr.flFraction < 1.0f ? tr.vecEndPos + Vector( 0, 0, 2 ) : p;
}
}

// ---- the round give (D1) ----
int CTfBot::GrenadeCount( CBasePlayer *pl, GrenadeKind k ) const
{
	const tf_grenade::Def &d = DefOfKind( k );
	const int idx = CBasePlayer::GetAmmoIndex( d.ammoName );
	return idx >= 0 ? pl->AmmoInventory( idx ) : 0;
}

void CTfBot::GiveRoundGrenades( CBasePlayer *pl, const char *why )
{
	if( !pl || !pl->IsAlive())
		return;
	const bool vip = g_pGameRules && g_pGameRules->Mode() && g_pGameRules->Mode()->IsVip( pl );
	const bool banned = tf_vip_server::Banned( pl, WEAPON_M61 );
	const bool bannedFlash = tf_vip_server::Banned( pl, WEAPON_FLASHBANG );	// P15cq.1: a Rebel of a hostage round carries the frag, no flashbang; Special Force the flashbang, no frag
	// P15cm.7b (H48), P15cq.1 (H54, H55): melee only when both grenades are banned (the Ghost rule); a hostage-round Rebel bot gets the frag only, a Special Force bot the flashbang only
	const bool meleeOnly = tf_loadout_server::CurrentMapRule() == tf_map_loadout::MapRule::MeleeOnly || ( banned && tf_vip_server::Banned( pl, WEAPON_FLASHBANG ));
	const int held[2] = { GrenadeCount( pl, GrenadeKind::Frag ), GrenadeCount( pl, GrenadeKind::Flash ) };
	const int maxCarry[2] = { GrenadeCarryFor( true, DefOfKind( GrenadeKind::Frag ).maxCarry ), GrenadeCarryFor( true, DefOfKind( GrenadeKind::Flash ).maxCarry ) };	// P15bv.4: a bot carries 2
	const bool ghostRebel = tf_ghost_server::IsGhostTeam( pl );	// P15cf.6 (D6.4): the knife and exactly 1 flashbang, no frag
	const GrenadeCounts want = BotGrenadeCounts( banned, meleeOnly, vip, held, maxCarry, ghostRebel, bannedFlash );
	const GrenadeKind kinds[2] = { GrenadeKind::Frag, GrenadeKind::Flash };
	const int target[2] = { want.frag, want.flash };
	for( int i = 0; i < 2; i++ )
	{
		if( target[i] <= held[i] )
			continue;
		const char *cls = ClassOfKind( kinds[i] );
		if( !FindItem( pl, cls ) && !tf_loadout_server::TF_GiveLoadoutItem( pl, cls ))
			continue;
		// P15bv.4: exactly the missing count (TopUpReserve would fill to the human cap of 5)
		const int have = GrenadeCount( pl, kinds[i] );
		if( have < target[i] )
			pl->GiveAmmo( target[i] - have, (char *)DefOfKind( kinds[i] ).ammoName, target[i] );
	}
	if( ghostRebel )
	{
		const int fi = CBasePlayer::GetAmmoIndex( DefOfKind( GrenadeKind::Flash ).ammoName );
		if( fi >= 0 && pl->m_rgAmmo[fi] > tf_ghost_rules::kGhostBotFlashbangs )
			pl->m_rgAmmo[fi] = tf_ghost_rules::kGhostBotFlashbangs;	// a bot that carried more keeps exactly 1
	}
	ALERT( at_console, "TFBOT grenades slot=%d m61=%d flashbang=%d why=%s banned=%d\n", m_index, GrenadeCount( pl, GrenadeKind::Frag ), GrenadeCount( pl, GrenadeKind::Flash ), why ? why : "", banned ? 1 : 0 );
	{
		const GrenStats &g = m_gs;
		ALERT( at_aiconsole, "TFBOT grenade-stats slot=%d evals=%d seen=%d known=%d hunt-task=%d mission-move=%d visible-out=%d formed=hunt:%d,route:%d,duel:%d,group:%d,shield:%d,entry:%d roll=%d/%d fail-wait=%d cooldown=%d frag=%d/%d flash=%d/%d planned=%d thrown=%d frag-no=water:%d,self:%d,team:%d,aim:%d,blastline:%d,roll:%d,short:%d flash-cand=slope:%d,unreach:%d,enemy-blind:%d,team:%d,bot-sees:%d,valid:%d flash-try=aim:%d,first-seen:%d,roll:%d solve-no=range:%d,no-impact:%d,not-flat:%d,entity:%d,error:%d flash-no=immune:%d ghost-forced=%d\n", m_index, g.evals, g.seen, g.knownAny, g.huntTask, g.missionMove, g.visibleOut,
			g.formed[1], g.formed[2], g.formed[3], g.formed[4], g.formed[5], g.formed[6], g.rollWon, g.rollLost, g.failWait, g.cooldown, g.fragOk, g.fragNo, g.flashOk, g.flashNo, g.planned, m_thrown,
			g.fr[0], g.fr[1], g.fr[2], g.fr[3], g.fr[4], g.fr[5], g.fr[6], g.fl[8], g.fl[0], g.fl[1], g.fl[2], g.fl[3], g.fl[4], g.fl[5], g.fl[6], g.fl[7], g.sa[0], g.sa[1], g.sa[2], g.sa[3], g.sa[4], g.immune, g.ghostForced );
		m_gs = GrenStats();
	}
}

// ---- what the bot knows (D2): the last non-Server position of every enemy ----
void CTfBot::NoteKnown( float now )
{
	for( int i = 0; i < m_mem.Count(); i++ )
	{
		const Entry &e = m_mem.At( i );
		if( e.src == KnowSource::Server || e.src == KnowSource::Bomb || e.src == KnowSource::Radar )
			continue;
		int slot = -1;
		for( int k = 0; k < m_nKnown && slot < 0; k++ )
			if( e.ent > 0 ? m_known[k].ent == e.ent : ( m_known[k].ent <= 0 && m_known[k].src == e.src ))
				slot = k;
		if( slot < 0 )
		{
			if( m_nKnown >= 8 )
			{
				slot = 0;
				for( int k = 1; k < m_nKnown; k++ )
					if( m_known[k].time < m_known[slot].time )
						slot = k;
			}
			else
				slot = m_nKnown++;
			m_known[slot].time = -100.0f;
		}
		if( e.time > m_known[slot].time )
		{
			m_known[slot].ent = e.ent;
			m_known[slot].src = e.src;
			m_known[slot].pos = Vector( e.pos.x, e.pos.y, e.pos.z );
			m_known[slot].time = e.time;
		}
	}
	int w = 0;
	for( int k = 0; k < m_nKnown; k++ )
		if( now - m_known[k].time <= kKnownFresh )
			m_known[w++] = m_known[k];
	m_nKnown = w;
}

// ---- the aim (D5): the view that makes the real throw land on `landing`, the flight traced ----
static bool ArcImpact( CBasePlayer *pl, int id, float eyeH, float viewPitch, float viewYaw, Vector &impact, bool &floorHit, int *reason = nullptr )
{
	const Vector eye = pl->GetGunPosition();
	Vec3 pts[61];
	const int n = GrenadeArcLong( id, eyeH, V( eye ), viewPitch, viewYaw, pts, 61 );
	Vector prev = eye;
	for( int i = 0; i < n; i++ )
	{
		const Vector cur( pts[i].x, pts[i].y, pts[i].z );
		TraceResult tr;
		// the first 0.3 s (the throw leaves the hand): a body in the way (a teammate, an enemy) stops the real grenade too; farther out only the world and brushes count
		UTIL_TraceLine( prev, cur, i < 6 ? dont_ignore_monsters : ignore_monsters, pl->edict(), &tr );
		if( tr.flFraction < 1.0f )
		{
			impact = tr.vecEndPos;
			floorHit = tr.vecPlaneNormal.z >= kFlatFloorNormalZ && ( FNullEnt( tr.pHit ) || tr.pHit == INDEXENT( 0 ));
			if( reason )
				*reason = floorHit ? 0 : ( tr.vecPlaneNormal.z < kFlatFloorNormalZ ? 2 : 3 );		// 2: not a flat floor, 3: a body or an entity
			return true;
		}
		prev = cur;
	}
	return false;
}

bool CTfBot::SolveAim( CBasePlayer *pl, GrenadeKind k, const Vector &landing, float &yaw, float &pitch, float &err, Vector *impactOut )
{
	const float now = gpGlobals->time;
	if( m_aim.valid && m_aim.kind == k && ( m_aim.land - landing ).Length() < 1.0f && now - m_aim.at < 1.0f )
	{
		yaw = m_aim.yaw;
		pitch = m_aim.pitch;
		err = m_aim.err;
		if( impactOut )
			*impactOut = m_aim.impact;
		return true;
	}
	const int id = WeaponIdOf( k );
	const Vector eye = pl->GetGunPosition();
	const float eyeH = eye.z - ( pl->pev->origin.z + pl->pev->mins.z );
	const Vec3 from = V( eye );
	const Vec3 aim = AimPointFor( from, V( landing ));
	const float dx = aim.x - eye.x, dy = aim.y - eye.y;
	const float horiz = sqrtf( dx * dx + dy * dy );
	const float y = atan2f( dy, dx ) * kRad2Deg;
	const float offs[3] = { 0.0f, -2.0f, 2.0f };
	float best = 1e9f, bestPitch = 0.0f;
	int why[4] = {};		// the arcs that failed: 0 range, 1 no impact, 2 not flat, 3 entity
	Vector bestImpact = eye;
	const Vector aimV( aim.x, aim.y, aim.z );
	// the low arc first; P15ba.11: when it does not reach (a wall or a crate in the way, the corner of a choke) the lob, the high arc, over it
	for( int lob = 0; lob < 2 && best > kLandTolerance; lob++ )
	{
		float p0 = 0.0f;
		if( !GrenadeViewPitch( id, eyeH, horiz, aim.z - eye.z, p0, lob != 0 ))
		{
			why[0]++;
			continue;
		}
		for( int a = 0; a < 3; a++ )
		{
			Vector impact = eye;
			bool floorHit = false;
			int reason = 1;
			if( !ArcImpact( pl, id, eyeH, p0 + offs[a], y, impact, floorHit, &reason ) || !floorHit )
			{
				why[reason]++;
				continue;
			}
			const float e = ( impact - aimV ).Length();
			if( e < best )
			{
				best = e;
				bestPitch = p0 + offs[a];
				bestImpact = impact;
			}
			if( best <= kLandTolerance * 0.5f )
				break;
		}
	}
	if( best > kLandTolerance )
	{
		m_gs.sa[best > 1e8f ? ( why[3] ? 3 : why[2] ? 2 : why[1] ? 1 : 0 ) : 4]++;		// the commonest cause (an arc that met the floor but too far from the aim: 4)
		return false;
	}
	yaw = y;
	pitch = bestPitch;
	err = best;
	m_aim.valid = true;
	m_aim.kind = k;
	m_aim.land = landing;
	m_aim.yaw = y;
	m_aim.pitch = bestPitch;
	m_aim.err = best;
	m_aim.impact = bestImpact;
	if( impactOut )
		*impactOut = bestImpact;
	m_aim.at = now;
	return true;
}

// P15cm.6 (H37), P15cq.9 (H63), P15cv.2 (H133): a frag lands where a hostage would stand in the blast (the grenade's blast radius plus the safety margin, measured from the planned landing point):
// a Special Force bot holds for every hostage; a Special Force-led hostage limits a Rebel's throw no more. nh = the hostages that count
bool CTfBot::HostageInFragBlast( CBasePlayer *pl, const Vector &landing, int &nh ) const
{
	const bool rebel = pl->m_tfTeam == tf_teams::Team::Rebel;
	tf_bot::HostageView hv[tf_hostage_server::kMaxRecords];
	const int all = tf_hostage_server::Snapshot( hv, tf_hostage_server::kMaxRecords, nullptr );
	float feet[tf_hostage_server::kMaxRecords][3];
	nh = 0;
	for( int i = 0; i < all; i++ )
	{
		if( !tf_bot::HoldsFireFor( rebel, tf_hostage_server::ControlOfIndex( hv[i].ent )))
			continue;
		for( int a = 0; a < 3; a++ )
			feet[nh][a] = hv[i].pos[a];
		nh++;
	}
	const float land[3] = { landing.x, landing.y, landing.z };
	return tf_bot::HostageNearBlast( land, feet, nh, DefOfKind( GrenadeKind::Frag ).blastRadius + kFragSafetyMargin );
}

// ---- the safety (D3, D4): nothing the throw does may hurt or blind the bot or a teammate ----
bool CTfBot::ThrowSafe( CBasePlayer *pl, GrenadeKind k, const Vector &landing, const char *&why ) const
{
	const tf_grenade::Def &d = DefOfKind( k );
	const Vector eye = pl->GetGunPosition();
	CBasePlayer *tm[32];
	const int n = Teammates( pl, tm, 32 );
	if( tf_zombie_server::MatchOn() && tf_zombie_server::IsHuman( pl ))
	{
		// P15ci.5 (D5.7a): in a Zombie match no throw when a human (a bot or a player) stands within the grenade's radius of the aim point (a frag hurts no human, a flashbang still blinds one)
		float hd[32];
		int nh = 0, inside = 0;
		for( int i = 0; i < n; i++ )
			if( tf_zombie_server::IsHuman( tm[i] ))
			{
				hd[nh] = ( tm[i]->pev->origin - landing ).Length();
				if( hd[nh] <= d.blastRadius )
					inside++;
				nh++;
			}
		if( !tf_bot::GrenadeHumanGuard( hd, nh, d.blastRadius ))
		{
			why = "human-in-radius";
			static float s_logAt = -100.0f;
			if( gpGlobals->time - s_logAt >= 1.0f )
			{
				s_logAt = gpGlobals->time;
				ALERT( at_console, "TFBOTZ grenade-guard bot=%d kind=%s humans=%d inside=%d radius=%.0f\n", m_index, k == GrenadeKind::Frag ? "frag" : "flash", nh, inside, d.blastRadius );
			}
			return false;
		}
	}
	if( k == GrenadeKind::Frag && tf_mode::Active() && tf_mode::Active()->KeepsHostages())
	{
		int nh = 0;
		if( HostageInFragBlast( pl, landing, nh ))
		{
			why = "hostage-in-radius";
			static float s_hostLogAt = -100.0f;
			if( gpGlobals->time - s_hostLogAt >= 1.0f )
			{
				s_hostLogAt = gpGlobals->time;
				ALERT( at_console, "TFBOTH holdfrag slot=%d radius=%.0f hostages=%d\n", m_index, DefOfKind( GrenadeKind::Frag ).blastRadius, nh );
			}
			return false;
		}
	}
	if( k == GrenadeKind::Frag )
	{
		float td[32];
		for( int i = 0; i < n; i++ )
			td[i] = ( tm[i]->pev->origin - landing ).Length();
		const bool ok = FragSafe(( eye - landing ).Length(), d.blastRadius, td, n );
		why = ok ? "" : ( ( eye - landing ).Length() < d.blastRadius + kFragSafetyMargin ? "self-blast" : "team-blast" );
		return ok;
	}
	if( tf_ghost_server::IsGhost( pl ))
		return true;		// P15cj.1 (D11): a living ghost and his teammates (ghosts) are immune to the flash: no self-flash and no team-flash test
	const Vector burst = landing + Vector( 0, 0, 16 );
	const float dist = ( eye - burst ).Length();
	if( dist <= d.blastRadius && !TF_FlashPath( eye, burst, pl->edict(), nullptr ).blocked )
	{
		why = "self-flash";
		return false;
	}
	for( int i = 0; i < n; i++ )
	{
		const Vector te = tm[i]->EyePosition();
		if(( te - burst ).Length() <= d.blastRadius && !TF_FlashPath( te, burst, tm[i]->edict(), nullptr ).blocked )
		{
			why = "team-flash";
			return false;
		}
	}
	why = "";
	return true;
}

// D4: the frag lands on the enemy's known position; safe for the bot's eye and every teammate, and reachable by the traced flight
bool CTfBot::FragLandingFor( CBasePlayer *pl, const Vector &enemyPos, Vector &landing, const char *&why )
{
	landing = FloorOf( enemyPos );
	if( FragLandingAt( pl, enemyPos, landing, why ))
		return true;
	// P15ba.11: not on him (out of reach, a slope, a teammate near him): at a choke or room ahead of him, a waypoint node within kFragCandRadius of his position, nearest to him first;
	// the same safety, aim and blast-line checks (the blast line to his position is the one FragLandingAt traces), at most kFragCandTries traced aims
	if( !tf_bot_nav::Available())
		return false;
	const char *firstWhy = why;
	const Vector eye = pl->GetGunPosition();
	const float safe = DefOfKind( GrenadeKind::Frag ).blastRadius + kFragSafetyMargin;
	int cn[24];
	const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( enemyPos ), tf_bot_nav::kMask, kFragCandRadius, cn, 24 );
	int tries = 0;
	for( int i = 0; i < n && tries < kFragCandTries; i++ )
	{
		const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( cn[i] ).floor ) + Vector( 0, 0, 2 );
		const float d = ( eye - at ).Length();
		if( d < safe || d > 540.0f )
			continue;		// the cheap bounds: inside the blast margin, or beyond what a throw reaches
		if( !FlatFloorAt( at ))
			continue;
		tries++;
		const char *w = "";
		if( FragLandingAt( pl, enemyPos, at, w ))
		{
			landing = at;
			why = "";
			return true;
		}
	}
	why = firstWhy;
	return false;
}

// the same checks for a landing the caller chose (P15ba.8: the shield holder's landing 40 u behind him, D7)
bool CTfBot::FragLandingAt( CBasePlayer *pl, const Vector &enemyPos, const Vector &landing, const char *&why )
{
	why = "";
	float yaw = 0.0f, pitch = 0.0f, err = 0.0f;
	if( UTIL_PointContents( landing ) == CONTENTS_WATER )
	{
		why = "water";
		return false;
	}
	if( !ThrowSafe( pl, GrenadeKind::Frag, landing, why ))
		return false;
	Vector impact;
	if( !SolveAim( pl, GrenadeKind::Frag, landing, yaw, pitch, err, &impact ))
		return false;
	// the blast must be able to reach him: a clear line from where the grenade first lands (it rolls on from there) to the enemy
	TraceResult tr;
	UTIL_TraceLine( impact + Vector( 0, 0, 16 ), enemyPos, ignore_monsters, nullptr, &tr );
	if( tr.flFraction < 1.0f )
	{
		why = "no-blast-line";
		return false;
	}
	// it must be able to roll from the first landing to the landing (a wall or a window between stops and bounces it back), and the first landing must not be near the thrower
	UTIL_TraceLine( impact + Vector( 0, 0, 8 ), landing + Vector( 0, 0, 8 ), ignore_monsters, nullptr, &tr );
	if( tr.flFraction < 1.0f )
	{
		why = "blocked-roll";
		return false;
	}
	if(( pl->GetGunPosition() - impact ).Length() < kImpactSafeFraction * DefOfKind( GrenadeKind::Frag ).blastRadius )
	{
		why = "short-impact";
		return false;
	}
	return true;
}

// D3: the flash lands where the enemy's eye sees it and neither the bot's eye nor a teammate's does: the candidates are the enemy's position and the waypoint nodes within
// 300 u of it, the nearest valid one wins (the traced flight is solved for the best ones only)
bool CTfBot::FlashLandingFor( CBasePlayer *pl, const Vector &enemyPos, Vector &landing, int &candidates )
{
	const tf_grenade::Def &flashDef = DefOfKind( GrenadeKind::Flash );
	const Vector eye = pl->GetGunPosition();
	const Vector enemyEye = enemyPos + Vector( 0, 0, 24 );
	const bool immune = tf_ghost_server::IsGhost( pl );		// P15cj.1 (D11): a living ghost and his teammates (ghosts too) are immune to the flash: only the enemy's eye and the reach count
	FlashCand cand[kFlashMaxCand];
	Vector spot[kFlashMaxCand];
	int nc = 0, nFar = 0;
	CBasePlayer *tm[32];
	const int nt = Teammates( pl, tm, 32 );
	Vector pts[kFlashMaxCand];
	int np = 0;
	pts[np++] = FloorOf( enemyPos );
	if( tf_bot_nav::Available())
	{
		// P15ba.11: up to 40 nodes (was 16): the nearest 16 to a far enemy are all beyond the throw reach
		int cn[kFlashMaxCand];
		const int n = tf_nav_world::Graph().NearestCandidates( tf_nav_world::FromVector( enemyPos ), tf_bot_nav::kMask, kFlashCandRadius, cn, kFlashMaxCand - 1 );
		for( int i = 0; i < n && np < kFlashMaxCand; i++ )
			pts[np++] = tf_nav_world::ToVector( tf_nav_world::Graph().At( cn[i] ).floor ) + Vector( 0, 0, 2 );
	}
	for( int i = 0; i < np && nc < kFlashMaxCand; i++ )
	{
		const Vector burst = pts[i] + Vector( 0, 0, 16 );
		if(( eye - burst ).Length() >= kFlashReachBound )
		{
			nFar++;		// the cheap bound first: no traces for a landing beyond what a throw reaches
			continue;
		}
		if( UTIL_PointContents( pts[i] ) == CONTENTS_WATER )
			continue;
		if( !FlatFloorAt( pts[i] ))
		{
			m_gs.fl[8]++;
			continue;
		}
		FlashCand c = {};
		c.botEyeDist = ( eye - burst ).Length();
		c.botEyeBlocked = TF_FlashPath( eye, burst, pl->edict(), nullptr ).blocked;
		c.enemyEyeClear = !TF_FlashPath( enemyEye, burst, nullptr, nullptr ).blocked;
		c.teammateClearWithin = false;
		for( int t = 0; t < nt && !c.teammateClearWithin; t++ )
			if(( tm[t]->EyePosition() - burst ).Length() <= flashDef.blastRadius && !TF_FlashPath( tm[t]->EyePosition(), burst, tm[t]->edict(), nullptr ).blocked )
				c.teammateClearWithin = true;
		c.reachable = true;		// within the cheap bound: the real test (the traced flight) is below, nearest first
		c.toEnemy = ( pts[i] - enemyPos ).Length();
		cand[nc] = c;
		spot[nc++] = pts[i];
	}
	candidates = nc + nFar;
	m_gs.fl[0] += nFar;
	for( int i = 0; i < nc; i++ )
	{
		const FlashCand &k = cand[i];
		if( !k.reachable )
			m_gs.fl[0]++;
		else if( !k.enemyEyeClear )
			m_gs.fl[1]++;
		else if( k.teammateClearWithin )
			m_gs.fl[2]++;
		else if( !( k.botEyeBlocked || k.botEyeDist > flashDef.blastRadius ))
			m_gs.fl[3]++;
		else
			m_gs.fl[4]++;		// valid before the flight
	}
	for( int tries = 0; tries < 16; tries++ )
	{
		const int pick = PickFlashLanding( cand, nc, flashDef.blastRadius, immune );
		if( pick < 0 )
			return false;
		float yaw = 0.0f, pitch = 0.0f, err = 0.0f;
		Vector impact;
		if( SolveAim( pl, GrenadeKind::Flash, spot[pick], yaw, pitch, err, &impact ) && !TF_FlashPath( enemyEye, impact + Vector( 0, 0, 16 ), nullptr, nullptr ).blocked )
		{
			// the burst can be anywhere between the first landing and the landing (a wall or a window stops the roll and bounces it back): the line between them must be clear, and
			// the first landing must be out of the bot's sight too (or beyond the flash's reach)
			TraceResult tr;
			UTIL_TraceLine( impact + Vector( 0, 0, 8 ), spot[pick] + Vector( 0, 0, 8 ), ignore_monsters, nullptr, &tr );
			const Vector ib = impact + Vector( 0, 0, 16 );
			const bool impactSafe = immune || ( eye - ib ).Length() > flashDef.blastRadius || TF_FlashPath( eye, ib, pl->edict(), nullptr ).blocked;
			if( tr.flFraction >= 1.0f && impactSafe )
			{
				landing = spot[pick];
				return true;
			}
			m_gs.fl[tr.flFraction >= 1.0f ? 6 : 7]++;		// 6: the first landing is seen by the bot, 7: the roll is blocked
		}
		else
			m_gs.fl[5]++;		// the flight does not meet the aim, or the enemy cannot see the first landing
		cand[pick].reachable = false;
	}
	return false;
}

namespace
{
struct Opp
{
	Opportunity kind = Opportunity::None;
	Vector pos = Vector( 0, 0, 0 );
	int ent = 0;
};
}

// ---- the 2 Hz check ----
// P15bb.1a: the bot's current target is a Seen gun target within gun range (not a shield holder it cannot hurt): it is shooting him, or about to (the reaction time before the first shot counts)
bool CTfBot::ShootingGunTarget( CBasePlayer *pl, float now ) const
{
	( void )now;
	if( m_targetEnt <= 0 )
		return false;
	for( int i = 0; i < m_pc.seenCount; i++ )
		if( m_pc.seen[i].ent == m_targetEnt )
			return m_pc.seen[i].dist <= kGunTargetRange && !ShieldBlocked( pl, m_pc.seen[i] );
	return false;
}

#ifdef TF_DEV_TESTS
void CTfBot::TestForceDuel( int ent, float lostAgo, float duelTime )
{
	const float now = gpGlobals->time;
	CBaseEntity *e = ( ent > 0 && ent <= gpGlobals->maxClients ) ? CBaseEntity::Instance( INDEXENT( ent )) : nullptr;
	if( e )
		m_lastSeenPos = e->pev->origin + ( e->pev->mins + e->pev->maxs ) * 0.5f;
	m_lastSeenEnt = ent;
	m_lastSeenAt = now - lostAgo;
	m_targetLostAt = now - lostAgo;
	m_targetSince = m_targetLostAt - duelTime;
	m_targetEnt = -1;
	m_oppKey = -1;
}
#endif

void CTfBot::GrenadeStep( CBasePlayer *pl, float now, bool haveSeen )
{
	if( now < m_nextGrenade )
		return;
	m_nextGrenade = now + 0.5f;
	MissionFacts f = { false, Phase::NoMission, 0, 0.0f, 0, 0.0f };
	if( tf_mode::Active())
		tf_mode::Active()->GetMissionFacts( f );
	GrenadeIn in = {};
	in.live = f.phase == Phase::NoMission || f.phase == Phase::Live;
	in.frozen = tf_mode::RoundFrozen();
	in.blind = SightNow( now ) == Sight::Blind;
	in.busyTask = m_throw.active || m_retreat.active || m_tasks.Has( TaskId::ThrowGrenade ) || m_tasks.Has( TaskId::Retreat ) || m_tasks.Has( TaskId::PlantBomb )
		|| m_tasks.Has( TaskId::DefuseBomb ) || m_tasks.Has( TaskId::EscapeFromBomb );
	if( !in.live || in.frozen || in.blind || in.busyTask )
		return;
	in.hasFrag = GrenadeCount( pl, GrenadeKind::Frag ) > 0 && FindItem( pl, "weapon_m61" ) != nullptr;
	in.hasFlash = GrenadeCount( pl, GrenadeKind::Flash ) > 0 && FindItem( pl, "weapon_flashbang" ) != nullptr;
	if( !in.hasFrag && !in.hasFlash )
		return;
	const Vector eye = pl->GetGunPosition();
	const Vector feet = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	m_gs.evals++;
	if( haveSeen )
		m_gs.seen++;
	if( m_nKnown > 0 )
		m_gs.knownAny++;

	// ---- the opportunity ----
	Opp o;
	bool zombieRunner = false;		// P15ci.5b: the zombie of the opportunity runs (a frag would burst behind him): flashbang only
	if( m_gr.on && m_gr.chargeWant && m_gr.flashAsk && now < m_gr.flashWaitUntil && m_gr.atkTarget > 0 )
	{
		// P15cf.10 (D10.7): a charge is about to start on a target that is aware or has a teammate near: a flash first (the same landing search, safety, chance and cooldown;
		// it comes before the Group check: a Rebel ghost bot carries no frag, and a group of two Special Force players is exactly the case)
		CBasePlayer *tp = (CBasePlayer *)UTIL_PlayerByIndex( m_gr.atkTarget );
		if( tp && tp->IsPlayer() && tp->IsAlive())
		{
			o.kind = Opportunity::GhostCharge;
			o.pos = tp->pev->origin;
			o.ent = m_gr.atkTarget;
		}
	}
	if( o.kind == Opportunity::None && tf_zombie_server::MatchOn() && tf_zombie_server::IsHuman( pl ))
	{
		// P15ci.5b (D5.7a): the nearest living zombie between the blast margin and kZombieThrowMaxU, seen or not (a human bot knows every zombie): the aim point is on him when he is
		// within the throw's reach, else on the line to him kZombieLandU out, the way he comes (the bot never pushes into zombies, so there is no push after it)
		// a zombie that stays about is led by his velocity (the frag bursts 4 s after the throw); a runner is aimed at where he is and gets the flashbang only
		int best = 0;
		float bestD = 1e9f;
		Vector bestAt = Vector( 0, 0, 0 );
		for( int i = 1; i <= gpGlobals->maxClients; i++ )
		{
			CBasePlayer *z = (CBasePlayer *)UTIL_PlayerByIndex( i );
			if( !z || z == pl || !z->IsPlayer() || !z->IsAlive() || !tf_zombie_server::IsZombie( z ))
				continue;
			const bool slow = ZombieFragWorks( z->pev->velocity.Length2D());
			Vector at = z->pev->origin;
			if( slow )
				at = at + Vector( z->pev->velocity.x, z->pev->velocity.y, 0.0f ) * kZombieLeadS;
			const float d = ( at - eye ).Length();
			if( ZombieAimDistU( d ) >= 0.0f && d < bestD )
			{
				bestD = d;
				best = i;
				bestAt = at;
				zombieRunner = !slow;
			}
		}
		if( best > 0 )
		{
			const float a = ZombieAimDistU( bestD );
			Vector dir = bestAt - eye;
			dir.z = 0.0f;
			const float h = dir.Length();
			o.kind = Opportunity::Zombie;
			o.ent = best;
			o.pos = a >= bestD - 1.0f || h < 1.0f ? bestAt : Vector( eye.x + dir.x / h * a, eye.y + dir.y / h * a, bestAt.z );
		}
	}
	if( o.kind == Opportunity::None && haveSeen && m_pc.seenCount >= 2 )
	{
		for( int i = 0; i < m_pc.seenCount && o.kind == Opportunity::None; i++ )
		{
			const Entry *a = m_mem.LastKnown( m_pc.seen[i].ent );
			if( !a )
				continue;
			Vector c( a->pos.x, a->pos.y, a->pos.z );
			int cnt = 1;
			for( int j = 0; j < m_pc.seenCount; j++ )
			{
				const Entry *b = j != i ? m_mem.LastKnown( m_pc.seen[j].ent ) : nullptr;
				if( b && ( Vector( b->pos.x, b->pos.y, b->pos.z ) - Vector( a->pos.x, a->pos.y, a->pos.z )).Length() <= kGroupRadius )
				{
					c = c + Vector( b->pos.x, b->pos.y, b->pos.z );
					cnt++;
				}
			}
			if( cnt >= 2 )
			{
				o.kind = Opportunity::Group;
				o.pos = c * ( 1.0f / (float)cnt );
				o.ent = m_pc.seen[i].ent;
			}
		}
	}
	if( o.kind == Opportunity::None && !haveSeen )
	{
		// the enemy is not in view now: a duel that does not end (c), a hunt (a), a route past him (b)
		// P15bb.1 D4: a one-tick loss of sight (a teammate's body or a corner crossing the sight lines) never starts a throw: the enemy must stay unseen kGrenadeLostGrace
		if( m_lastSeenEnt > 0 && now - m_targetLostAt <= 4.0f && m_targetLostAt - m_targetSince >= kDuelMinTime && now - m_lastSeenAt <= 4.0f && now - m_lastSeenAt >= kGrenadeLostGrace )
		{
			o.kind = Opportunity::Duel;
			o.pos = m_lastSeenPos;
			o.ent = m_lastSeenEnt;
		}
		const TaskId cur = m_tasks.Current().id;
		if( cur == TaskId::HuntEnemy )
			m_gs.huntTask++;
		if( o.kind == Opportunity::None && cur == TaskId::HuntEnemy && now - m_lastSeenAt >= kGrenadeLostGrace )
		{
			float best = kHuntMatchRadius;
			for( int k = 0; k < m_nKnown; k++ )
			{
				const float age = now - m_known[k].time;
				const float d = ( m_known[k].pos - m_huntPos ).Length();
				if( age <= ( m_known[k].src == KnowSource::Heard ? kHeardFresh : kKnownFresh ) && d < best )
				{
					best = d;
					o.kind = Opportunity::Hunt;
					o.pos = m_known[k].pos;
					o.ent = m_known[k].ent;
				}
			}
		}
		if( cur == TaskId::MoveToPosition && m_follower.Active())
			m_gs.missionMove++;
		if( o.kind == Opportunity::None && cur == TaskId::MoveToPosition && m_follower.Active() && m_nKnown > 0 && tf_bot_nav::Available())
		{
			int nodes[24];
			const int n = m_follower.RemainingWindow( nodes, 24 );
			Vector prev = feet;
			float cum = 0.0f;
			for( int i = 0; i < n && cum <= kRouteLookAhead && o.kind == Opportunity::None; i++ )
			{
				const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( nodes[i] ).floor );
				cum += ( at - prev ).Length();
				prev = at;
				for( int k = 0; k < m_nKnown; k++ )
					if( now - m_known[k].time <= ( m_known[k].src == KnowSource::Heard ? kHeardFresh : kKnownFresh ) && ( m_known[k].pos - at ).Length() < kRoutePassDist )
					{
						o.kind = Opportunity::Route;
						o.pos = m_known[k].pos;
						o.ent = m_known[k].ent;
						break;
					}
			}
		}
		if( o.kind == Opportunity::None && cur == TaskId::MoveToPosition && m_follower.Active() && tf_bot_nav::Available() && EntryRole( m_role ) && in.hasFlash
			&& GrenadeCount( pl, GrenadeKind::Flash ) >= kEntryMinFlash )
		{
			// P15ba.11: the entry flash: no known enemy, a believed one in the room / choke ahead: the first path node 150 to 500 u ahead that the bot's eye cannot see; one roll per kEntryRollGap
			if( now >= m_entryNextAt )
			{
				m_entryNextAt = now + EntryRollGapFor( m_difficulty );
				m_entryWon = RANDOM_FLOAT( 0.0f, 0.9999f ) < ThrowChance( m_difficulty ) * kEntryWill;
#ifdef TF_DEV_TESTS
				if( tf_dev_bot_throwwill_cvar.value >= 0.0f )
					m_entryWon = tf_dev_bot_throwwill_cvar.value > 0.0f;
#endif
			}
			if( m_entryWon )
			{
				int nodes[24];
				const int n = m_follower.RemainingWindow( nodes, 24 );
				Vector prev = feet;
				float cum = 0.0f;
				for( int i = 0; i < n && cum <= kEntryMaxAhead && o.kind == Opportunity::None; i++ )
				{
					const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( nodes[i] ).floor );
					cum += ( at - prev ).Length();
					prev = at;
					if( cum < kEntryMinAhead )
						continue;
					TraceResult tr;
					UTIL_TraceLine( eye, at + Vector( 0, 0, 16 ), ignore_monsters, pl->edict(), &tr );
					if( tr.flFraction < 1.0f )
					{
						o.kind = Opportunity::Entry;
						o.pos = at + Vector( 0, 0, 36 );		// a standing man's origin: his eye is where a real enemy's would be
						o.ent = 0;
					}
				}
			}
		}
		if( o.kind != Opportunity::None )
		{
			// the enemy must be out of view now (a seen one is shot, not grenaded): the line from the eye to him is blocked
			TraceResult tr;
			UTIL_TraceLine( eye, o.pos + Vector( 0, 0, 16 ), ignore_monsters, pl->edict(), &tr );
			if( tr.flFraction >= 1.0f )
			{
				o.kind = Opportunity::None;
				m_gs.visibleOut++;
			}
		}
	}
	if( o.kind == Opportunity::None )
	{
		if( now - m_oppAt > 3.0f )
			m_oppKey = -1;
		return;
	}
	if( !RoleMayThrowAt( o.pos ))
		return;		// P15cx.6 (H173, H175): a rescuer before he leads throws nothing; a guard only at an enemy within 20 m of the group
	// P15cj.1 (D9, D11): a living ghost's flashbang is for the approach (the forced GhostCharge throw), never spent on a hunt or a route; a flashbang at a target that is immune to it (a living ghost) is wasted
	const bool ghostThrower = tf_ghost_server::IsGhost( pl );
	const bool forced = ghostThrower && o.kind == Opportunity::GhostCharge;
	if( ghostThrower && !forced )
		in.hasFlash = false;
	if( in.hasFlash && o.ent > 0 && o.ent <= gpGlobals->maxClients )
	{
		CBasePlayer *tgtPl = (CBasePlayer *)UTIL_PlayerByIndex( o.ent );
		if( tgtPl && tgtPl->IsPlayer() && !FlashUseful( tf_ghost_server::IsGhost( tgtPl )))
		{
			in.hasFlash = false;
			m_gs.immune++;
		}
	}
	if( !in.hasFrag && !in.hasFlash )
		return;
	// P15bb.1 D4 (Q18): a gun target in plain view is shot, not grenaded: only a Group, or no gun target in view (the enemy is behind cover)
	if( !forced && !GrenadeOverGun( GunVsGrenadeIn{ o.kind, GunTargetInView( pl, now, 0 ), ShootingGunTarget( pl, now ) } ))
	{
		if( now >= m_gunSkipLogAt )
		{
			m_gunSkipLogAt = now + 1.0f;
			ALERT( at_console, "TFBOT throw-skip slot=%d why=gun-target\n", m_index );
		}
		return;
	}
	m_gs.formed[(int)o.kind]++;
	in.opp = o.kind;
	in.willPush = o.kind != Opportunity::Group && o.kind != Opportunity::Zombie;

	// ---- the once-per-opportunity roll ----
	const int key = (int)o.kind * 100000 + ( o.ent > 0 ? o.ent * 1000 : 0 ) + ( o.ent > 0 ? 0 : (int)( o.pos.x / 256.0f ) * 31 + (int)( o.pos.y / 256.0f ));
	if( key != m_oppKey || now - m_oppAt > 3.0f )
	{
		m_oppKey = key;
		float p = ( o.kind == Opportunity::Entry || forced ) ? 1.0f : ThrowChance( m_difficulty );		// an entry was rolled when it was found; P15cj.1: the ghost's flash before a charge has no roll
		bool won = RANDOM_FLOAT( 0.0f, 0.9999f ) < p;
#ifdef TF_DEV_TESTS
		if( tf_dev_bot_throwwill_cvar.value >= 0.0f )
			won = tf_dev_bot_throwwill_cvar.value > 0.0f;
#endif
		if( forced )
			won = true;		// P15cj.1: no roll for the ghost's flash, whatever the test cvar says
		m_oppWon = won;
		( won ? m_gs.rollWon : m_gs.rollLost )++;
		m_grenFailUntil = 0.0f;
		ALERT( at_aiconsole, "TFBOT throw-roll slot=%d why=%s target=%d will=%.2f won=%d\n", m_index, OpportunityName( o.kind ), o.ent, p, won ? 1 : 0 );
	}
	m_oppAt = now;
	in.willRoll = m_oppWon;
	if( !in.willRoll || ( !forced && now < m_grenFailUntil ))
	{
		if( in.willRoll )
			m_gs.failWait++;
		return;
	}

	// ---- the landings ----
	const bool spotTaken = tf_bot_manager::SpotTaken( pl, o.pos, now );		// D7: a teammate grenade is on its way to this spot
	in.fragCooldown = spotTaken || now - m_throwAt[0] < ThrowCooldownFor( m_difficulty );
	in.flashCooldown = !forced && ( spotTaken || now - m_throwAt[1] < ThrowCooldownFor( m_difficulty ));		// P15cj.1: no cooldown for the ghost's forced flash
	Vector fragLand = FloorOf( o.pos ), flashLand = fragLand;
	if( o.kind == Opportunity::Zombie && zombieRunner )
		in.hasFrag = false;
	if( in.hasFrag && !in.fragCooldown && o.kind != Opportunity::Entry )
	{
		const char *why = "";
		in.fragLanding = FragLandingFor( pl, o.pos, fragLand, why );
		( in.fragLanding ? m_gs.fragOk : m_gs.fragNo )++;
		if( !in.fragLanding )
		{
			static const char *const names[7] = { "water", "self-blast", "team-blast", "", "no-blast-line", "blocked-roll", "short-impact" };
			for( int i = 0; i < 7; i++ )
				if( !strcmp( why, names[i] ))
				{
					m_gs.fr[i]++;
					break;
				}
		}
		if( !in.fragLanding && now >= m_skipLogAt )
			ALERT( at_aiconsole, "TFBOT throw-frag slot=%d why=%s dist=%.0f note=%s\n", m_index, OpportunityName( o.kind ), ( eye - fragLand ).Length(), why[0] ? why : "no-aim" );
	}
	if( in.hasFlash && !in.flashCooldown && ( in.willPush || o.kind == Opportunity::Zombie ))
	{
		int nc = 0;
		in.flashLanding = FlashLandingFor( pl, o.pos, flashLand, nc );
		// P15cu.6b: a Rebel (a ghost) never hurts a hostage Special Force does not lead with a flashbang either (its concussion hurt a held hostage 3.3 m from the target: 11.7 of 100): no landing within 8 m of one
		if( in.flashLanding && SneakBHostageOn() && pl->m_tfTeam == tf_teams::Team::Rebel && tf_mode::Active() && tf_mode::Active()->KeepsHostages())
		{
			// the real damage rule (tf_flashbang::Damage over the walls the burst crosses) decides: a protected hostage that would lose health holds the throw
			CBaseEntity *hh[tf_hostage_server::kMaxRecords];
			const int nall = tf_hostage_server::HostageEntitiesFrame( hh, tf_hostage_server::kMaxRecords );
			const Vector src = flashLand + Vector( 0, 0, 1 );
			int nhit = 0;
			for( int i = 0; i < nall; i++ )
			{
				if( !tf_bot::HoldsFireFor( true, tf_hostage_server::ControlOf( hh[i] )))
					continue;
				const Vector body = hh[i]->BodyTarget( src );
				const float dist = ( body - src ).Length();
				if( dist > DefOfKind( GrenadeKind::Flash ).blastRadius )
					continue;
				const FlashPath path = TF_FlashPath( src, body, nullptr, hh[i]->edict());
				if( tf_flashbang::Damage( DefOfKind( GrenadeKind::Flash ), fmaxf( 0.0f, dist - 3.5f * kUnitsPerMeter ), path.wallU ) > 0.0f )		// the burst lies where the grenade stops rolling: up to 3.5 m from the landing
					nhit++;
			}
			if( nhit > 0 )
			{
				in.flashLanding = false;
				if( now >= m_skipLogAt )
					ALERT( at_console, "TFBOTH holdflash slot=%d hostages=%d\n", m_index, nhit );
			}
		}
		( in.flashLanding ? m_gs.flashOk : m_gs.flashNo )++;
		if( !in.flashLanding && now >= m_skipLogAt )
			ALERT( at_aiconsole, "TFBOT throw-flash slot=%d why=%s candidates=%d note=no-landing\n", m_index, OpportunityName( o.kind ), nc );
	}
	const GrenadeKind kind = DecideGrenade( in );
	if( in.fragCooldown && in.flashCooldown )
		m_gs.cooldown++;
	if( kind == GrenadeKind::None )
	{
		m_grenFailUntil = now + kRetryAfterFail;
		if( now >= m_skipLogAt )
		{
			m_skipLogAt = now + 1.0f;
			ALERT( at_console, "TFBOT throw-skip slot=%d why=%s target=%d frag-landing=%d flash-landing=%d dist=%.0f\n", m_index, OpportunityName( o.kind ), o.ent, in.fragLanding ? 1 : 0, in.flashLanding ? 1 : 0, ( eye - o.pos ).Length());
		}
		return;
	}
	if( PlanThrow( pl, kind, kind == GrenadeKind::Frag ? fragLand : flashLand, o.ent, o.kind ))
	{
		m_gs.planned++;
		if( forced )
			m_gs.ghostForced++;
	}
	m_throw.enemyPos = o.pos;
}

bool CTfBot::PlanThrow( CBasePlayer *pl, GrenadeKind k, const Vector &landing, int targetEnt, Opportunity why )
{
	if( m_throw.active || k == GrenadeKind::None || GrenadeCount( pl, k ) <= 0 || !FindItem( pl, ClassOfKind( k )))
		return false;
	float yaw = 0.0f, pitch = 0.0f, err = 0.0f;
	if( !SolveAim( pl, k, landing, yaw, pitch, err ))
		return false;
	const float now = gpGlobals->time;
	m_throw = ThrowState();
	m_throw.active = true;
	m_throw.kind = k;
	m_throw.why = why;
	m_throw.targetEnt = targetEnt;
	m_throw.land = landing;
	m_throw.enemyPos = landing;
	m_throw.yaw = yaw;
	m_throw.pitch = pitch;
	m_throw.err = err;
	m_throw.startAt = now;
	m_throw.phaseAt = now;
	m_throw.countStart = GrenadeCount( pl, k );
	m_throw.phase = ThrowState::Draw;
	m_tasks.Push( TaskStack::Make( TaskId::ThrowGrenade, (int)k, now + kThrowTimeout ));
	m_triggerDown = false;
	tf_bot_manager::MarkSpot( pl, landing, now, kTeamSpotTime + kPlanSpotHold );		// D7: reserved from the plan, so a teammate deciding in the same moment picks another spot
	const Vector eye = pl->GetGunPosition();
	ALERT( at_console, "TFBOT throw-plan slot=%d kind=%s why=%s target=%d land=(%.0f %.0f %.0f) dist=%.0f pitch=%.1f impact-err=%.0f\n", m_index, GrenadeKindName( k ), OpportunityName( why ), targetEnt,
		landing.x, landing.y, landing.z, ( eye - landing ).Length(), pitch, err );
	return true;
}

void CTfBot::AbortThrow( const char *why )
{
	if( !m_throw.active )
		return;
	CBasePlayer *pl = Player();
	if( m_throw.phase >= ThrowState::Wait )
	{
		// already thrown (the wait for the burst): a higher task takes over, nothing to take back
		ALERT( at_aiconsole, "TFBOT throw slot=%d kind=%s end why=%s\n", m_index, GrenadeKindName( m_throw.kind ), why ? why : "" );
		m_throw.active = false;
		m_tasks.Remove( TaskId::ThrowGrenade );
		m_nextWeapon = 0.0f;
		m_lastSwitch = -100.0f;
		return;
	}
	ALERT( at_console, "TFBOT throw slot=%d kind=%s result=aborted why=%s\n", m_index, GrenadeKindName( m_throw.kind ), why ? why : "" );
	m_throw.active = false;
	m_tasks.Remove( TaskId::ThrowGrenade );
	m_triggerDown = false;
	m_throwAt[m_throw.kind == GrenadeKind::Flash ? 1 : 0] = gpGlobals->time - ThrowCooldownFor( m_difficulty ) * 0.5f;		// an aborted throw cools down for half the time
	m_nextWeapon = 0.0f;
	m_lastSwitch = -100.0f;
	if( pl && pl->IsAlive())
	{
		// back to a gun: a pulled pin goes back in (holster_pulledpin), the grenade is kept
		CBasePlayerItem *gun = pl->m_rgpPlayerItems[0] && pl->m_rgpPlayerItems[0]->CanDeploy() ? pl->m_rgpPlayerItems[0] : pl->m_rgpPlayerItems[1];
		if( gun && gun != pl->m_pActiveItem )
			pl->SelectItem( STRING( gun->pev->classname ));
	}
}

// the push (D2): after the burst the bot walks on to the enemy's position; a seen enemy ends it (the brain removes the hunt and the fight takes over)
void CTfBot::StartPush( CBasePlayer *pl, float now )
{
	( void )pl;
	const bool flash = m_throw.kind == GrenadeKind::Flash;
	if( m_throw.why == Opportunity::Shield )
	{
		// P15ba.8: against a shield holder the fight goes on (the flash opens a flank window: the bot walks round to his side while he is blind), no hunt to a point
		if( flash )
		{
			m_flankUntil = now + fmaxf( 1.5f, 0.7f * DefOfKind( GrenadeKind::Flash ).effectTime );
			tf_bot_chat_server::PlanDetail pd; pd.why = "flash-flank"; tf_bot_chat_server::Plan( pl, tf_bot_chat::Event::PlanFlank, pd );		// P15co.6
		}
		ALERT( at_console, "TFBOT push slot=%d after=%s until=%.1f note=shield-flank\n", m_index, GrenadeKindName( m_throw.kind ), m_flankUntil );
		return;
	}
	const float window = flash ? fmaxf( kMinPushTime, 0.7f * DefOfKind( GrenadeKind::Flash ).effectTime ) : 6.0f;
	m_huntPos = m_throw.enemyPos;
	m_huntUntil = now + window;
	m_huntEnt = m_throw.targetEnt > 0 ? m_throw.targetEnt : -1;
	Task t = TaskStack::Make( TaskId::HuntEnemy );
	t.desire = kPushDesire;
	m_tasks.Push( t );
	m_pushUntil = now + window;
	m_follower.Clear();
	ALERT( at_console, "TFBOT push slot=%d after=%s until=%.1f\n", m_index, GrenadeKindName( m_throw.kind ), m_pushUntil );
}

// ---- the ThrowGrenade task (D6): select, draw, turn, pull the pin, re-check, release, wait for the burst ----
void CTfBot::ThrowStep( CBasePlayer *pl, float dt )
{
	const float now = gpGlobals->time;
	ThrowState &t = m_throw;
	if( !t.active )
	{
		m_tasks.Remove( TaskId::ThrowGrenade );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	const char *cls = ClassOfKind( t.kind );
	CBasePlayerItem *item = FindItem( pl, cls );
	CGrenadeWeaponContext *ctx = CtxOf( item );
	const int count = GrenadeCount( pl, t.kind );
	if( t.phase < ThrowState::Release && ( !item || !ctx || count <= 0 ))
	{
		AbortThrow( "no-grenade" );
		Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
		return;
	}
	if( t.phase < ThrowState::Release )
	{
		float holdT = 0.0f;
#ifdef TF_DEV_TESTS
		holdT = tf_dev_bot_throwhold_cvar.value;
#endif
		const char *why = nullptr;
		if( now - t.startAt > kThrowTimeout + holdT )
			why = "timeout";
		else if( now - m_hitAt < 0.5f && !( m_gr.flashAsk && tf_ghost_server::IsGhost( pl )))
			why = "hit";		// P15cj.1: a ghost's flash before the charge goes on under fire
		else if(( t.why != Opportunity::Group && t.why != Opportunity::Zombie && GunTargetInView( pl, now, 0 )) || ( t.why == Opportunity::Group && ShootingGunTarget( pl, now )))
			why = "gun-target";		// P15bb.1 D4: a gun target is in plain view: the pin goes back in and the bot shoots (a Group throw is the exception: it was decided for bunched enemies)
		else
			for( int i = 0; i < m_pc.seenCount && !why; i++ )
				if( m_pc.seen[i].ent != t.targetEnt && m_pc.seen[i].dist < kThrowAbortSeenDist && !( m_gr.flashAsk && tf_ghost_server::IsGhost( pl )))
					why = "enemy-near";
		if( why )
		{
			AbortThrow( why );
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
	}
	const float rate = RowFor( m_difficulty ).turnRate;
	unsigned short buttons = 0;
	float hold = 0.0f;		// test build: the pin stays out this long before the release (the abort test)
#ifdef TF_DEV_TESTS
	hold = tf_dev_bot_throwhold_cvar.value;
#endif
	switch( t.phase )
	{
	case ThrowState::Draw:
		if( pl->m_pActiveItem != item )
		{
			if( now >= t.selectAt )
			{
				t.selectAt = now + 0.5f;
				pl->SelectItem( cls );
			}
		}
		else if( ctx->GrenadeState() == tf_grenade::State::Idle )
		{
			t.phase = ThrowState::Aim;
			t.phaseAt = now;
		}
		break;
	case ThrowState::Aim:
	case ThrowState::Pull:
	{
		m_viewYaw = TurnToward( m_viewYaw, t.yaw, rate * 1.5f, dt );
		m_viewPitch = TurnToward( m_viewPitch, t.pitch, rate * 1.5f, dt );
		const bool onAim = fabsf( NormalizeAngle( m_viewYaw - t.yaw )) <= kAimTolerance && fabsf( m_viewPitch - t.pitch ) <= kAimTolerance;
		if( t.phase == ThrowState::Aim )
		{
			if( onAim )
			{
				t.phase = ThrowState::Pull;
				t.phaseAt = now;
			}
			break;
		}
		buttons = kBtnAttack;		// the pin comes out and stays out while the key is held
		m_triggerDown = true;
		if( ctx->GrenadeState() == tf_grenade::State::Armed && t.burstAt <= 0.0f )
			t.burstAt = now;		// the pin came out (reused as the mark until the release)
		if( ctx->GrenadeState() == tf_grenade::State::Armed && onAim && now - t.burstAt >= hold )
		{
			const char *why = "";
			if( !ThrowSafe( pl, t.kind, t.land, why ))
			{
				AbortThrow( why );
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return;
			}
			// and the flight from here, along the current view, must still meet the floor at the aim point (nothing stepped in front of the throw)
			Vector impact;
			bool floorHit = false;
			const Vector eye = pl->GetGunPosition();
			const float eyeH = eye.z - ( pl->pev->origin.z + pl->pev->mins.z );
			const Vec3 aimP = AimPointFor( V( eye ), V( t.land ));
			const Vector aimV( aimP.x, aimP.y, t.land.z );
			if( !ArcImpact( pl, WeaponIdOf( t.kind ), eyeH, m_viewPitch, m_viewYaw, impact, floorHit ) || !floorHit || ( impact - aimV ).Length() > kLandTolerance * 1.5f )
			{
				AbortThrow( "blocked" );
				Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
				return;
			}
			// where it first lands must be safe too (the roll after it is never exactly known)
			{
				const tf_grenade::Def &d = DefOfKind( t.kind );
				const Vector ib = impact + Vector( 0, 0, 16 );
				const bool flashOk = tf_ghost_server::IsGhost( pl ) || ( eye - ib ).Length() > d.blastRadius || TF_FlashPath( eye, ib, pl->edict(), nullptr ).blocked;		// P15cj.1: a ghost is immune
				const bool fragOk = ( eye - impact ).Length() >= kImpactSafeFraction * d.blastRadius;
				if( t.kind == GrenadeKind::Flash ? !flashOk : !fragOk )
				{
					AbortThrow( t.kind == GrenadeKind::Flash ? "self-flash" : "self-blast" );
					Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
					return;
				}
			}
			ALERT( at_aiconsole, "TFBOT throw-arc slot=%d eye=(%.0f %.0f %.0f) view=(%.1f %.1f) impact=(%.0f %.0f %.0f) aim=(%.0f %.0f %.0f)\n", m_index, eye.x, eye.y, eye.z, m_viewPitch, m_viewYaw, impact.x, impact.y, impact.z, aimV.x, aimV.y, aimV.z );
			t.phase = ThrowState::Release;
			t.phaseAt = now;
			buttons = 0;
			m_triggerDown = false;
		}
		else if( now - t.phaseAt > 2.5f + hold )
		{
			AbortThrow( "pin-timeout" );
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		break;
	}
	case ThrowState::Release:
		// the key is up: the grenade leaves the hand and the count drops
		m_viewYaw = TurnToward( m_viewYaw, t.yaw, rate, dt );
		m_viewPitch = TurnToward( m_viewPitch, t.pitch, rate, dt );
		if( count < t.countStart )
		{
			const tf_grenade::Def &d = DefOfKind( t.kind );
			const float fuse = d.fuseSeconds;
			t.phase = ThrowState::Wait;
			t.phaseAt = now;
			t.burstAt = now + fuse + 0.25f;
			m_throwAt[t.kind == GrenadeKind::Flash ? 1 : 0] = now;
			m_thrown++;
			tf_bot_manager::MarkSpot( pl, t.land, now );
			ALERT( at_console, "TFBOT throw slot=%d kind=%s result=thrown why=%s target=%d land=(%.0f %.0f %.0f) fuse=%.1f\n", m_index, GrenadeKindName( t.kind ), OpportunityName( t.why ), t.targetEnt, t.land.x, t.land.y, t.land.z, fuse );
		}
		else if( now - t.phaseAt > 1.5f )
		{
			AbortThrow( "release-timeout" );
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		break;
	default:		// Wait: the burst (a frag: hold the position facing the spot; a flash: the burst is out of sight), then the push
	{
		const Vector eye = pl->GetGunPosition();
		const Vector d = t.land - eye;
		const float h = sqrtf( d.x * d.x + d.y * d.y );
		m_viewYaw = TurnToward( m_viewYaw, Yaw( eye, t.land ), rate, dt );
		m_viewPitch = TurnToward( m_viewPitch, bound( -30.0f, atan2f( -d.z, h < 1.0f ? 1.0f : h ) * kRad2Deg, 30.0f ), rate, dt );
		if( now >= t.burstAt || t.why == Opportunity::Zombie )		// P15ci.5b: a zombie throw ends at the release: the bot is shooting and backing away again at once
		{
			if( t.why != Opportunity::Group && t.why != Opportunity::Zombie )
				StartPush( pl, now );		// a group is a frag on visible enemies: the fight goes on, no push
			t.active = false;
			m_tasks.Remove( TaskId::ThrowGrenade );
			m_nextWeapon = 0.0f;
			m_lastSwitch = -100.0f;
			Send( pl, 0.0f, 0.0f, 0.0f, 0, dt );
			return;
		}
		break;
	}
	}
	Send( pl, 0.0f, 0.0f, 0.0f, buttons, dt );
}

#ifdef TF_DEV_TESTS
bool CTfBot::TestNoteEnemyAheadOnRoute( float ahead )
{
	CBasePlayer *pl = Player();
	if( !pl || !m_follower.Active() || !tf_bot_nav::Available())
		return false;
	int nodes[12];
	const int n = m_follower.RemainingWindow( nodes, 12 );
	Vector prev = pl->pev->origin + Vector( 0, 0, pl->pev->mins.z );
	float cum = 0.0f;
	for( int i = 0; i < n; i++ )
	{
		const Vector at = tf_nav_world::ToVector( tf_nav_world::Graph().At( nodes[i] ).floor );
		cum += ( at - prev ).Length();
		prev = at;
		if( cum >= ahead )
		{
			const Vec3 p = { at.x, at.y, at.z + 36.0f };
			m_mem.Note( -1, KnowSource::Team, p, gpGlobals->time );
			ALERT( at_console, "TFBOT test route-enemy slot=%d at=(%.0f %.0f %.0f) ahead=%.0f role=%s task=%s\n", m_index, at.x, at.y, at.z, cum, tf_bot::RoleName( m_role ), TaskName());
			return true;
		}
	}
	return false;
}
#endif
