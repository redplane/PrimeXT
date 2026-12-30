/*
tf_shield_test.cpp - tf_test_shield console command and tf_dev_shield_draw (Tactical Force P15az.6)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Server-side test of the shield's protection on the ACTIVE rules class, so the same stages run in single-player (+map) and
multiplayer (listen server, +maxplayers 4): known shots at a shield holder, a melee hit and a blast. NPC bullets and zombie claws come from tf_dev_npc_spawn (the NPC code of P14). Every stage prints one line:
TFSHIELDTEST <single-player|multiplayer> <stage>: ok|FAIL <why>.
Usage: tf_test_shield <client#> <stage> [args]. Stages (the holder is a client; the shooter is a probe entity):
  empty                        (P15az.11) strip the holder of every weapon: nothing in hand, the empty-handed speed (tf_dev_speed_log 1 prints it)
  setup <hold|back>            strip the holder, give the ballistic shield and the HK USP, health 1000, armour 0, face yaw 0; hold = the shield in hand, back = the USP in hand (the shield on the back)
  status                       print the holder's shield: carry, reduction, the box centre and half sizes
  shot <usp|awp> <front|side|left|behind> <box|body> [dist] <stopped|full>
                               one bullet from dist u (500) away: box = from the shield side, aimed at the shield box centre; body = from the holder's front, his right side or behind, aimed at his chest;
                               the holder's health fall is checked against the weapon's falloff damage at the contact point and the reduction (stopped) or the unreduced hit (full)
  melee <front|side|behind> <box|body> <stopped|full>     a 35 point slash (the knife's damage) from 60 u out: box = on the shield side, in line with the shield box; body = from that side of the holder, at his chest
  knife <attacker#> <front|side|left|behind> <box|body> <stopped|full>     the real knife slash (tf_player_melee::Slash) of another client (a bot, tf_bot_add) from 22 u beyond the box (or at the body)
  knifeback <attacker#>        (P15cu.5) a full stab from straight behind into the shield on the back (setup back): the shield and the flesh sound, the rest of the damage reaches him
  blast <front|side|behind> <box|body> <stopped|full>     RadiusDamage( 120, radius 300 ) from 100 u out, like an M61 (box / body as above)
  blastdirect <group> <blast|bullet> <from> <box|body> <stopped|full>   (P15az.13) one hit of 120 (blast) or 30 (bullet) with the trace hit group 1 head, 2 chest, 3 stomach, 6 leg: a blast takes no hit group (x1), a bullet keeps it
  blastradius <elevation> [n]  (P15az.13) n real RadiusDamage blasts of 120 from 100 u at that elevation (90 = above, a head hit): none does more than 120, none records a hit group
  clear                        remove the weapon boxes the stages made
  backfit <x> <y> <z> [tilt]   (shield held, yaw 0) print the back row that stands the shield vertically straight with its centre at x y z from the holder
  tele <x> <y> <z> [yaw] [pitch]   put the holder there, facing yaw (pitch + = down)
  fov <degrees>                the holder's field of view (0 = default), for the close ground screenshots
  ground <dist>                strip the holder and lay the ballistic shield on the floor dist u in front of him (the ground screenshots)
  dropped                      the holder drops the shield: nothing is protected (a shield on the ground protects nobody)
  nobox <0|1>                  1 = ignore every box (the unprotected control), 0 = normal

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#include "gamerules.h"
#include "basemonster.h"
#include "tf_bullets.h"
#include "tf_shield_server.h"
#include "tf_player_melee.h"
#include "tf_ghost_server.h"
#include "tf_loadout_choice.h"
#include "weapons/tf_melee_weapon.h"
#include "weapons/knife.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_shield.h"
#include "studio.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_switch.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

cvar_t tf_dev_shield_draw = { "tf_dev_shield_draw", "0", 0 };	// 1 = beams along the edges of every shield box (yellow in hand, blue on the back)

void RadiusDamage( Vector vecSrc, entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, float flRadius, int iClassIgnore, int bitsDamageType );

namespace
{
const char *Rules() { return g_pGameRules->IsMultiplayer() ? "multiplayer" : "single-player"; }

void Line( const char *stage, bool ok, const char *why )
{
	ALERT( at_console, "TFSHIELDTEST %s %s: %s %s\n", Rules(), stage, ok ? "ok  " : "FAIL", why );
}

CBasePlayer *Holder( int argIndex )
{
	edict_t *pent = INDEXENT( atoi( CMD_ARGV( argIndex )));
	if( FNullEnt( pent ) || !( pent->v.flags & FL_CLIENT ))
	{
		ALERT( at_console, "tf_test_shield: not a client: %s\n", CMD_ARGV( argIndex ));
		return nullptr;
	}
	return (CBasePlayer *)CBaseEntity::Instance( pent );
}

bool GiveCode( CBasePlayer *pl, const char *code )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( code );
	return e && pl->TF_GiveWeapon( *e );
}

void FaceYaw0( CBasePlayer *pl )
{
	pl->pev->v_angle = Vector( 0, 0, 0 );
	pl->pev->angles = pl->pev->v_angle;
	pl->pev->fixangle = 1;
}

// P15az.11: nothing in hand, so the empty-handed speed can be measured next to the shield's
void StageEmpty( CBasePlayer *pl )
{
	pl->RemoveAllItems( FALSE );
	pl->pev->health = 1000;
	pl->pev->max_health = 1000;
	FaceYaw0( pl );
	char why[120];
	snprintf( why, sizeof( why ), "nothing in hand (active %s), maxspeed %g", pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing", pl->pev->maxspeed );
	Line( "empty", pl->m_pActiveItem == nullptr, why );
}

void StageSetup( CBasePlayer *pl, const char *how )
{
	const bool hold = how && !strcmp( how, "hold" );
	pl->RemoveAllItems( FALSE );
	pl->pev->health = 1000;
	pl->pev->max_health = 1000;
	pl->pev->armorvalue = 0;
	bool ok = GiveCode( pl, "ballistic-shield" );
	ok = GiveCode( pl, "hk-usp" ) && ok;
	pl->SelectItem( hold ? "weapon_ballisticshield" : "weapon_hkusp", tf_weapon_switch::How::Instant );
	FaceYaw0( pl );
	tf_shield_server::g_forceNoBox = false;
	const bool active = pl->m_pActiveItem && FClassnameIs( pl->m_pActiveItem->pev, hold ? "weapon_ballisticshield" : "weapon_hkusp" );
	char why[160];
	snprintf( why, sizeof( why ), "shield carried, active %s, back weapon id %d, health %.0f", pl->m_pActiveItem ? STRING( pl->m_pActiveItem->pev->classname ) : "nothing", pl->TF_BackWeaponId(), pl->pev->health );
	Line( "setup", ok && active, why );
}

// the box centre, or the holder's chest
bool Aim( CBasePlayer *pl, bool box, Vector &out, const char **carryName, int *reduction )
{
	tf_shield::Box b;
	int red = 0;
	tf_shield::Carry c = tf_shield::Carry::None;
	const bool has = tf_shield_server::BoxFor( pl, b, red, c );
	if( carryName ) *carryName = tf_shield::CarryName( c );
	if( reduction ) *reduction = red;
	if( box )
	{
		if( !has )
			return false;
		out = Vector( b.centre[0], b.centre[1], b.centre[2] );
		return true;
	}
	out = pl->pev->origin;
	return true;
}

Vector DirFor( CBasePlayer *pl, const char *from )
{
	UTIL_MakeVectors( Vector( 0, pl->pev->angles.y, 0 ));
	if( !strcmp( from, "front" )) return gpGlobals->v_forward;
	if( !strcmp( from, "behind" )) return gpGlobals->v_forward * -1.0f;
	if( !strcmp( from, "left" )) return gpGlobals->v_right * -1.0f;
	return gpGlobals->v_right;	// side: the holder's right
}

CBaseEntity *MakeProbe( const Vector &pos )
{
	CBaseEntity *p = CBaseEntity::Create( "info_target", pos, g_vecZero, nullptr );
	if( p )
	{
		p->pev->takedamage = DAMAGE_NO;
		p->pev->solid = SOLID_NOT;
		p->pev->movetype = MOVETYPE_NONE;
		p->pev->view_ofs = g_vecZero;
	}
	return p;
}

// box: the probe stands on the line from the holder's origin through the box centre, `dist` u beyond the centre (the shield side of the holder, whatever `from` says);
// body: the probe stands `dist` u from the holder's origin towards `from` (front, side = his right, behind) and aims at his origin
bool Source( CBasePlayer *pl, bool box, const char *from, float dist, Vector &srcOut, Vector &aimOut, const char **carryName, int *reduction )
{
	if( !Aim( pl, box, aimOut, carryName, reduction ))
		return false;
	if( box )
	{
		Vector d = aimOut - pl->pev->origin;
		if( d.Length() < 1.0f )
			d = DirFor( pl, from );
		srcOut = aimOut + d.Normalize() * dist;
	}
	else
		srcOut = aimOut + DirFor( pl, from ) * dist;
	return true;
}

void StageShot( CBasePlayer *pl, const char *weapon, const char *from, const char *target, float dist, const char *expect )
{
	const bool awp = !strcmp( weapon, "awp" );
	const int bulletType = awp ? BULLET_PLAYER_338MAG : BULLET_PLAYER_45ACP;
	const tf_ballistics::BulletDef *def = tf_ballistics::GetBulletDef( bulletType );
	const bool box = !strcmp( target, "box" );
	const bool wantStop = !strcmp( expect, "stopped" );
	const char *carry = "none";
	int reduction = 0;
	Vector src, aim;
	char why[300];
	if( !def || !Source( pl, box, from, dist, src, aim, &carry, &reduction ))
	{
		Line( "shot", false, "no bullet definition, or the holder has no shield box" );
		return;
	}
	CBaseEntity *probe = MakeProbe( src );
	if( !probe )
	{
		Line( "shot", false, "the probe was not created" );
		return;
	}
	const float h0 = pl->pev->health;
	const int count0 = tf_shield_server::g_lastHit.count;
	Vector dir = ( aim - src ).Normalize();
	Vector right = CrossProduct( Vector( 0, 0, 1 ), dir );
	if( right.Length() < 0.001f ) right = Vector( 0, 1, 0 );
	right = right.Normalize();
	const Vector up = CrossProduct( dir, right );
	const matrix3x3 orientation( dir.x, dir.y, dir.z, right.x, right.y, right.z, up.x, up.y, up.z );
	pl->m_LastHitGroup = 0;
	{	// the engine's own trace of the same bullet: what it meets first (the shot below must meet the same)
		TraceResult dt;
		UTIL_TraceLine( src, src + dir * ( dist * 2.0f + 200.0f ), dont_ignore_monsters, probe->edict(), &dt );
		ALERT( at_console, "TFSHIELDTEST trace: from (%.0f %.0f %.0f) frac=%.3f dist=%.0f startsolid=%d hit=%s hitgroup=%d holder at (%.0f %.0f %.0f) vel (%.0f %.0f %.0f)\n", src.x, src.y, src.z, dt.flFraction, dt.flFraction * ( dist * 2.0f + 200.0f ),
			dt.fStartSolid ? 1 : 0, FNullEnt( dt.pHit ) ? "none" : STRING( dt.pHit->v.classname ), dt.iHitgroup, pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, pl->pev->velocity.x, pl->pev->velocity.y, pl->pev->velocity.z );
	}
	{	// a shooter inside the world is no setup: the engine's trace starts in solid and passes through every entity (the bullet then crosses the shield box only because nothing else is hit)
		TraceResult st;
		UTIL_TraceLine( src, src + dir * ( dist * 2.0f + 200.0f ), dont_ignore_monsters, probe->edict(), &st );
		if( st.fStartSolid && FNullEnt( st.pHit ))
		{
			UTIL_Remove( probe );
			Line( "shot", false, "INVALID SETUP: the probe stands inside the world (start solid), the engine trace passes through the holder; move the holder to open floor (tele) or use a shorter distance" );
			return;
		}
	}
	TF_FireBullets( probe, 1, src, orientation, dist * 2.0f + 200.0f, 0.0f, bulletType, 12345, 0, nullptr );
	const int taken = (int)( h0 - pl->pev->health );
	const bool stopped = tf_shield_server::g_lastHit.count > count0;
	bool ok;
	if( stopped )
	{
		const tf_shield_server::LastHit &h = tf_shield_server::g_lastHit;
		const int falloff = tf_ballistics::DamageAtDistance( *def, h.dist );
		ok = wantStop && h.kind == tf_shield::Kind::Bullet && h.before == falloff && h.after == tf_shield::ReduceDamage( falloff, reduction ) && taken == h.after;
		snprintf( why, sizeof( why ), "%s %s from the %s at %.0f u: STOPPED by the %s shield at %.0f u, falloff damage %d, reduction %d -> expected %d, the holder lost %d", weapon, target, from, dist, carry, h.dist,
			falloff, reduction, tf_shield::ReduceDamage( falloff, reduction ), taken );
	}
	else
	{
		// not stopped: the body takes the weapon's falloff damage at the engine's hit distance (about `dist` to the holder) times the hit group
		const float mult = tf_ballistics::PlayerHitgroupMultiplier( pl->m_LastHitGroup );
		const int hi = (int)( tf_ballistics::DamageAtDistance( *def, dist - 40.0f ) * mult ), lo = (int)( tf_ballistics::DamageAtDistance( *def, dist + 40.0f ) * mult );
		ok = !wantStop && taken >= lo && taken <= hi;
		snprintf( why, sizeof( why ), "%s %s from the %s at %.0f u: NOT stopped (carry %s), hit group %d x%.2f, the holder lost %d (expected %d..%d, the full hit)", weapon, target, from, dist, carry, pl->m_LastHitGroup, mult, taken, lo, hi );
	}
	UTIL_Remove( probe );
	pl->pev->health = 1000;
	Line( "shot", ok, why );
}

void StageMelee( CBasePlayer *pl, const char *from, const char *target, const char *expect )
{
	const bool wantStop = !strcmp( expect, "stopped" );
	const char *carry = "none";
	int reduction = 0;
	Vector src, aim;
	const bool box = !strcmp( target, "box" );
	if( !Source( pl, box, from, 60.0f, src, aim, &carry, &reduction ))
	{
		Line( "melee", false, "the holder has no shield box" );
		return;
	}
	CBaseEntity *probe = MakeProbe( src );
	if( !probe )
	{
		Line( "melee", false, "the probe was not created" );
		return;
	}
	const float h0 = pl->pev->health;
	const int count0 = tf_shield_server::g_lastHit.count;
	pl->TakeDamage( probe->pev, probe->pev, 35.0f, DMG_SLASH | DMG_NEVERGIB );
	const int taken = (int)( h0 - pl->pev->health );
	const bool stopped = tf_shield_server::g_lastHit.count > count0;
	char why[240];
	const bool ok = stopped ? ( wantStop && tf_shield_server::g_lastHit.kind == tf_shield::Kind::Melee && tf_shield_server::g_lastHit.after == tf_shield::ReduceDamage( 35, reduction ) && taken == tf_shield_server::g_lastHit.after )
				: ( !wantStop && taken == 35 );
	snprintf( why, sizeof( why ), "a 35 point slash at the %s from the %s: %s (carry %s, reduction %d), the holder lost %d", target, from, stopped ? "STOPPED" : "not stopped", carry, reduction, taken );
	UTIL_Remove( probe );
	pl->pev->health = 1000;
	Line( "melee", ok, why );
}

// the real knife: client `attackerArg` (a bot in multiplayer) is put at the start of the line to the shield box (or to the holder's chest) and slashes once through tf_player_melee::Slash
void StageKnife( CBasePlayer *holder, CBasePlayer *attacker, const char *from, const char *target, const char *expect )
{
	const bool wantStop = !strcmp( expect, "stopped" );
	const bool box = !strcmp( target, "box" );
	const char *carry = "none";
	int reduction = 0;
	Vector src, aim;
	if( !attacker || attacker == holder || !Source( holder, box, from, 22.0f, src, aim, &carry, &reduction ))
	{
		Line( "knife", false, "needs a second client (a bot: tf_bot_add) and a holder with a shield box" );
		return;
	}
	const Vector eyeToChest = holder->pev->origin - src;
	const float horiz = sqrtf( eyeToChest.x * eyeToChest.x + eyeToChest.y * eyeToChest.y );
	attacker->pev->origin = src - attacker->pev->view_ofs;
	UTIL_SetOrigin( attacker, attacker->pev->origin );
	attacker->pev->velocity = g_vecZero;
	attacker->pev->v_angle = Vector( atan2f( -eyeToChest.z, horiz ) * 180.0f / 3.14159265f, UTIL_VecToYaw( eyeToChest ), 0 );
	attacker->pev->angles = attacker->pev->v_angle;
	attacker->pev->fixangle = 1;
	holder->pev->health = 1000;
	const int count0 = tf_shield_server::g_lastHit.count;
	const float h0 = holder->pev->health;
	const tf_melee::SlashResult r = tf_player_melee::Slash( attacker, *tf_melee::DefFor( WEAPON_KNIFE ), "knife" );
	const int taken = (int)( h0 - holder->pev->health + 0.5f );
	const bool stopped = tf_shield_server::g_lastHit.count > count0;
	const int bot = ( attacker->pev->flags & FL_FAKECLIENT ) ? 1 : 0;
	const char *snd = tf_player_melee::DevLastSound();	// P15cu.5: what the melee code played: shield (all stopped), shield+flesh (reduced), flesh (missed the box)
	char why[260];
	bool ok;
	if( stopped )
		ok = wantStop && tf_shield_server::g_lastHit.kind == tf_shield::Kind::Melee && taken == tf_shield_server::g_lastHit.after && !strcmp( snd, taken > 0 ? "shield+flesh" : "shield" );
	else
		ok = !wantStop && r == tf_melee::SlashResult::Flesh && taken == ( bot ? 49 : 35 ) && !strcmp( snd, "flesh" );
	snprintf( why, sizeof( why ), "the real knife slash (%s attacker #%d) at the %s from the %s: result %s, %s (carry %s, reduction %d, before %d after %d), the holder lost %d, sound %s", bot ? "bot" : "human", ENTINDEX( attacker->edict()),
		target, from, tf_melee::SlashResultName( r ), stopped ? "STOPPED" : "not stopped", carry, reduction, stopped ? tf_shield_server::g_lastHit.before : 0, stopped ? tf_shield_server::g_lastHit.after : 0, taken, snd );
	holder->pev->health = 1000;
	Line( "knife", ok, why );
}

// P15cu.5: a full stab (80) of client `attackerArg` from straight behind the holder, whose shield is on his back (stage `setup back`): the shield sound AND the flesh sound (the rest reaches him), the holder
// loses (stab x the ghost back multiplier - the shield's reduction) x the armour share; with a plain knife (80 - 80 = 0) the shield stops it all and only the shield sound plays
void StageKnifeBack( CBasePlayer *holder, CBasePlayer *attacker )
{
	const char *carry = "none";
	int reduction = 0;
	Vector src, aim;
	if( !attacker || attacker == holder || !Source( holder, true, "behind", 22.0f, src, aim, &carry, &reduction ) || strcmp( carry, "back" ))
	{
		Line( "knifeback", false, "needs a second client (a bot: tf_bot_add) and a holder with the shield on his back (setup back)" );
		return;
	}
	const Vector eyeToChest = holder->pev->origin - src;
	const float horiz = sqrtf( eyeToChest.x * eyeToChest.x + eyeToChest.y * eyeToChest.y );
	attacker->pev->origin = src - attacker->pev->view_ofs;
	UTIL_SetOrigin( attacker, attacker->pev->origin );
	attacker->pev->velocity = g_vecZero;
	attacker->pev->v_angle = Vector( atan2f( -eyeToChest.z, horiz ) * 180.0f / 3.14159265f, UTIL_VecToYaw( eyeToChest ), 0 );
	attacker->pev->angles = attacker->pev->v_angle;
	attacker->pev->fixangle = 1;
	holder->pev->health = 1000;
	holder->pev->armorvalue = 100;
	holder->m_iTfArmorKind = (int)tf_loadout_choice::ArmorKind::Kevlar;
	const tf_melee::Def *d = tf_melee::DefFor( WEAPON_KNIFE );
	TraceResult tr;
	tf_player_melee::Hit h;
	const bool touched = tf_player_melee::TraceMelee( attacker, d->stabReach, tr, h ) && h.target == holder;
	const int bot = ( attacker->pev->flags & FL_FAKECLIENT ) ? 1 : 0, holderBot = ( holder->pev->flags & FL_FAKECLIENT ) ? 1 : 0;
	const int raw = tf_melee::BotBonusDamage( tf_melee::StabDamage( *d, d->stabReach, 1.0f ), bot != 0, !holderBot );
	float rear = -1.0f;
	const float mult = tf_ghost_server::KnifeMultiplierFor( attacker, holder, rear );
	const float left = (float)raw * mult - (float)reduction;
	const int want = left > 0.0f ? (int)( left * 0.9f ) : 0;
	const float h0 = holder->pev->health;
	if( touched )
		tf_player_melee::ApplyMeleeDamage( attacker, *d, h, tf_melee::StabDamage( *d, d->stabReach, 1.0f ), d->stabSound );
	const int taken = (int)( h0 - holder->pev->health + 0.5f );
	const char *snd = tf_player_melee::DevLastSound();
	char why[260];
	const bool ok = touched && abs( taken - want ) <= 1 && !strcmp( snd, left > 0.0f ? "shield+flesh" : "shield" );
	snprintf( why, sizeof( why ), "a full stab (%s attacker #%d, x%.1f) at the shield on the back from behind: touched %d, the holder lost %d (expected %d), sound %s", bot ? "bot" : "human", ENTINDEX( attacker->edict()), mult, touched ? 1 : 0, taken, want, snd );
	holder->pev->health = 1000;
	Line( "knifeback", ok, why );
}

void StageBlast( CBasePlayer *pl, const char *from, const char *target, const char *expect )
{
	const bool wantStop = !strcmp( expect, "stopped" );
	const char *carry = "none";
	int reduction = 0;
	Vector src, aim;
	const bool box = !strcmp( target, "box" );
	if( !Source( pl, box, from, 100.0f, src, aim, &carry, &reduction ))
	{
		Line( "blast", false, "the holder has no shield box" );
		return;
	}
	CBaseEntity *probe = MakeProbe( src );
	if( !probe )
	{
		Line( "blast", false, "the probe was not created" );
		return;
	}
	const float h0 = pl->pev->health;
	const int count0 = tf_shield_server::g_lastHit.count;
	RadiusDamage( src, probe->pev, probe->pev, 120.0f, 300.0f, CLASS_NONE, DMG_BLAST );
	const int taken = (int)( h0 - pl->pev->health );
	const bool stopped = tf_shield_server::g_lastHit.count > count0;
	char why[240];
	bool ok;
	if( stopped )
		ok = wantStop && tf_shield_server::g_lastHit.kind == tf_shield::Kind::Blast && tf_shield_server::g_lastHit.after == tf_shield::ReduceDamage( tf_shield_server::g_lastHit.before, reduction ) && taken == tf_shield_server::g_lastHit.after;
	else
		ok = !wantStop && taken > 0;
	snprintf( why, sizeof( why ), "a 120 point blast 100 u from the %s at the %s: %s (carry %s, reduction %d, before %d after %d), the holder lost %d", from, target, stopped ? "STOPPED" : "not stopped", carry,
		reduction, stopped ? tf_shield_server::g_lastHit.before : 0, stopped ? tf_shield_server::g_lastHit.after : 0, taken );
	UTIL_Remove( probe );
	pl->pev->health = 1000;
	Line( "blast", ok, why );
}

// P15az.13: the hit group rule. direct: one hit with the given hit group the engine trace met (1 head, 2 chest, 3 stomach, 6 leg), as RadiusDamage hands it to TraceAttack (a blast)
// or a bullet does, from the shield side (box) or the body side: a blast takes no hit group (x1, minus the shield's reduction when the shield stops it), a bullet keeps it
void StageBlastDirect( CBasePlayer *pl, int group, const char *kind, const char *from, const char *target, const char *expect )
{
	const bool wantStop = !strcmp( expect, "stopped" );
	const bool blast = !strcmp( kind, "blast" );
	const bool box = !strcmp( target, "box" );
	const char *carry = "none";
	int reduction = 0;
	Vector src, aim;
	if( !Source( pl, box, from, 100.0f, src, aim, &carry, &reduction ))
	{
		Line( "blastdirect", false, "the holder has no shield box" );
		return;
	}
	CBaseEntity *probe = MakeProbe( src );
	if( !probe )
	{
		Line( "blastdirect", false, "the probe was not created" );
		return;
	}
	const float dmg = blast ? 120.0f : 30.0f;
	const float h0 = pl->pev->health;
	const int count0 = tf_shield_server::g_lastHit.count;
	TraceResult tr;
	memset( &tr, 0, sizeof( tr ));
	tr.flFraction = 0.5f;
	tr.iHitgroup = group;
	tr.pHit = pl->edict();
	tr.vecEndPos = pl->pev->origin;
	ClearMultiDamage();
	pl->TraceAttack( probe->pev, dmg, ( aim - src ).Normalize(), &tr, blast ? DMG_BLAST : DMG_BULLET );
	ApplyMultiDamage( probe->pev, probe->pev );
	const int taken = (int)( h0 - pl->pev->health );
	const bool stopped = tf_shield_server::g_lastHit.count > count0;
	const float mult = blast ? 1.0f : tf_ballistics::PlayerHitgroupMultiplier( group );
	const int full = (int)( dmg * mult );
	int expected = full;
	if( stopped )
		expected = tf_shield::ReduceDamage( full, reduction );
	bool ok = ( stopped == wantStop ) && taken >= expected - 1 && taken <= expected + 1 && ( !blast || pl->m_LastHitGroup == tf_ballistics::kHitGeneric );
	if( stopped )
		ok = ok && tf_shield_server::g_lastHit.before >= full - 1 && tf_shield_server::g_lastHit.before <= full + 1;
	char why[260];
	snprintf( why, sizeof( why ), "a %s of %.0f with trace hit group %d from the %s at the %s: %s (carry %s, reduction %d, before %d after %d), the holder lost %d (expected %d, x%.2f), m_LastHitGroup %d", kind, dmg, group, from, target,
		stopped ? "STOPPED" : "not stopped", carry, reduction, stopped ? tf_shield_server::g_lastHit.before : 0, stopped ? tf_shield_server::g_lastHit.after : 0, taken, expected, mult, pl->m_LastHitGroup );
	UTIL_Remove( probe );
	pl->pev->health = 1000;
	Line( "blastdirect", ok, why );
}

// the real RadiusDamage path: n blasts of 120 (radius 300) from 100 u away at the elevation (degrees, 90 = straight above, a head hit), the player's BodyTarget is random so the trace meets
// the head, chest or legs; no hit may be multiplied (a blast never does more than its 120) and none may record a head: counts the hit groups the traces met
void StageBlastRadius( CBasePlayer *pl, float elevDeg, int n )
{
	if( n < 1 ) n = 1;
	if( n > 200 ) n = 200;
	const float r = elevDeg * 3.14159265f / 180.0f;
	const Vector src = pl->pev->origin + Vector( 100.0f * cosf( r ), 0.0f, 100.0f * sinf( r ));
	CBaseEntity *probe = MakeProbe( src );
	if( !probe )
	{
		Line( "blastradius", false, "the probe was not created" );
		return;
	}
	int groups[12] = { 0 }, maxTaken = 0, minTaken = 100000, badGroup = 0, traced = 0;
	for( int i = 0; i < n; i++ )
	{
		pl->pev->health = 1000;
		pl->m_LastHitGroup = -1;
		TraceResult dt;
		UTIL_TraceLine( src, pl->BodyTarget( src ), dont_ignore_monsters, probe->edict(), &dt );
		RadiusDamage( src, probe->pev, probe->pev, 120.0f, 300.0f, CLASS_NONE, DMG_BLAST );
		const int taken = (int)( 1000.0f - pl->pev->health );
		if( dt.pHit == pl->edict() && dt.iHitgroup >= 0 && dt.iHitgroup < 12 ) { groups[dt.iHitgroup]++; traced++; }
		if( taken > maxTaken ) maxTaken = taken;
		if( taken < minTaken ) minTaken = taken;
		if( pl->m_LastHitGroup > tf_ballistics::kHitGeneric ) badGroup++;	// -1: no TraceAttack call (the blast did not see him)
	}
	pl->pev->health = 1000;
	char why[260];
	snprintf( why, sizeof( why ), "%d blasts of 120 from 100 u at elevation %.0f: the damage taken %d..%d (a blast is at most 120), m_LastHitGroup above generic %d times; sample traces met hit groups head %d chest %d stomach %d legs %d",
		n, elevDeg, minTaken, maxTaken, badGroup, groups[1], groups[2], groups[3], groups[6] + groups[7] );
	UTIL_Remove( probe );
	if( traced < n / 2 )
	{
		char bad[330];
		snprintf( bad, sizeof( bad ), "INVALID SETUP: only %d of %d traces from the blast met the holder (a wall or the ceiling is in the way; use another elevation). %s", traced, n, why );
		Line( "blastradius", false, bad );
		return;
	}
	Line( "blastradius", maxTaken <= 120 && minTaken > 0 && badGroup == 0, why );
}

void StageStatus( CBasePlayer *pl )
{
	tf_shield::Box b;
	int red = 0;
	tf_shield::Carry c;
	const bool has = tf_shield_server::BoxFor( pl, b, red, c );
	char why[240];
	if( has )
		snprintf( why, sizeof( why ), "carry %s, reduction %d, centre (%.1f %.1f %.1f) half (%.1f %.1f %.1f), holder at (%.1f %.1f %.1f) yaw %.0f", tf_shield::CarryName( c ), red, b.centre[0], b.centre[1], b.centre[2],
			b.half[0], b.half[1], b.half[2], pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, pl->pev->angles.y );
	else
		snprintf( why, sizeof( why ), "no box (carry %s)", tf_shield::CarryName( c ));
	Line( "status", has, why );
	if( has )
		ALERT( at_console, "TFSHIELDTEST shield-bone origin=(%.1f %.1f %.1f) fwd=(%.2f %.2f %.2f) up=(%.2f %.2f %.2f) relative to the holder\n", tf_shield_server::g_lastShieldBone[3][0] - pl->pev->origin.x,
			tf_shield_server::g_lastShieldBone[3][1] - pl->pev->origin.y, tf_shield_server::g_lastShieldBone[3][2] - pl->pev->origin.z, tf_shield_server::g_lastShieldBone[0][0], tf_shield_server::g_lastShieldBone[0][1],
			tf_shield_server::g_lastShieldBone[0][2], tf_shield_server::g_lastShieldBone[2][0], tf_shield_server::g_lastShieldBone[2][1], tf_shield_server::g_lastShieldBone[2][2] );
	// the pose the server poses the box on
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	if( hdr && hdr->ident == IDSTUDIOHEADER )
	{
		const mstudioseqdesc_t *sq = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
		const int s = pl->pev->sequence, g = pl->pev->gaitsequence;
		const mstudiobone_t *bn = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
		int hand = -1;
		for( int i = 0; i < hdr->numbones; i++ )
			if( !strcmp( bn[i].name, "Bip01 L Hand" )) hand = i;
		Vector o, a;
		if( hand >= 0 ) g_engfuncs.pfnGetBonePosition( pl->edict(), hand, o, a );
		ALERT( at_console, "TFSHIELDTEST pose seq=%d(%s) gait=%d(%s) frame=%.2f blend=%d,%d ctrl=%d,%d,%d,%d angles=(%.1f %.1f %.1f) lhand-origin=(%.1f %.1f %.1f) lhand-angles=(%.1f %.1f %.1f) bones=%d\n",
			s, ( s >= 0 && s < hdr->numseq ) ? sq[s].label : "?", g, ( g >= 0 && g < hdr->numseq ) ? sq[g].label : "?", pl->pev->frame, pl->pev->blending[0], pl->pev->blending[1],
			pl->pev->controller[0], pl->pev->controller[1], pl->pev->controller[2], pl->pev->controller[3], pl->pev->angles.x, pl->pev->angles.y, pl->pev->angles.z,
			o.x - pl->pev->origin.x, o.y - pl->pev->origin.y, o.z - pl->pev->origin.z, a.x, a.y, a.z, hdr->numbones );
	}
}

void StageDropped( CBasePlayer *pl )
{
	pl->DropPlayerItem( (char *)"weapon_ballisticshield" );
	tf_shield::Box b;
	int red;
	tf_shield::Carry c;
	const bool has = tf_shield_server::BoxFor( pl, b, red, c );
	Line( "dropped", !has && !pl->HasNamedPlayerItem( "weapon_ballisticshield" ), has ? "the dropped shield still protects" : "the dropped shield (on the ground, in a weapon box) protects nobody" );
}

void StageGround( CBasePlayer *pl, float dist )
{
	pl->RemoveAllItems( FALSE );
	pl->pev->health = 1000;
	UTIL_MakeVectors( Vector( 0, pl->pev->angles.y, 0 ));
	const Vector at( pl->pev->origin.x + gpGlobals->v_forward.x * dist, pl->pev->origin.y + gpGlobals->v_forward.y * dist, pl->pev->absmin.z + 6.0f );
	CBaseEntity *w = CBaseEntity::Create( "weapon_ballisticshield", at, Vector( 0, pl->pev->angles.y, 0 ), nullptr );
	Line( "ground", w != nullptr, w ? "the ballistic shield lies on the floor in front of the holder (no weapon in his hands)" : "the shield entity was not created" );
}

void StageWhere( CBasePlayer *pl )
{
	char why[300];
	snprintf( why, sizeof( why ), "holder origin (%.0f %.0f %.0f) v_angle (%.0f %.0f) ducking %d", pl->pev->origin.x, pl->pev->origin.y, pl->pev->origin.z, pl->pev->v_angle.x, pl->pev->v_angle.y, ( pl->pev->flags & FL_DUCKING ) ? 1 : 0 );
	CBaseEntity *e = nullptr;
	int n = 0;
	while(( e = UTIL_FindEntityByClassname( e, "weapon_ballisticshield" )) != nullptr )
	{
		char more[120];
		snprintf( more, sizeof( more ), "; shield %d at (%.0f %.0f %.0f) owner %d", n++, e->pev->origin.x, e->pev->origin.y, e->pev->origin.z, e->pev->owner ? 1 : 0 );
		strncat( why, more, sizeof( why ) - strlen( why ) - 1 );
	}
	Line( "where", true, why );
}

// backfit <centre x> <centre y> <centre z> [yaw]: the back row that stands the shield VERTICALLY STRAIGHT on the back. Run with the shield held (setup hold) and the holder facing yaw 0: the held pose gives
// which bone axis is the panel's long edge (up) and which is its normal; the back target is the same panel turned half a turn about the vertical, long edge exactly up, centre at the given point (relative to the holder).
void StageBackFit( CBasePlayer *pl, float cx, float cy, float cz, float tiltDeg )
{
	tf_shield::Box b;
	int red;
	tf_shield::Carry c;
	if( !tf_shield_server::BoxFor( pl, b, red, c ) || c != tf_shield::Carry::InHand || !tf_shield_server::g_lastAnchorOk )
	{
		Line( "backfit", false, "needs the shield in hand (setup hold) and an anchor" );
		return;
	}
	const float ( *H )[3] = tf_shield_server::g_lastShieldBone;
	// the held bone axes in world: find which one is the long edge (the most vertical)
	int up = 0;
	for( int i = 1; i < 3; i++ )
		if( fabsf( H[i][2] ) > fabsf( H[up][2] ))
			up = i;
	// target axes: the long axis exactly vertical (keeping its sign), the other two rotated half a turn about the vertical, levelled
	float R[3][3];
	for( int i = 0; i < 3; i++ )
	{
		R[i][0] = -H[i][0]; R[i][1] = -H[i][1]; R[i][2] = H[i][2];
		if( i == up )
		{
			R[i][0] = 0.0f; R[i][1] = 0.0f; R[i][2] = H[i][2] > 0 ? 1.0f : -1.0f;
		}
		else
			R[i][2] = 0.0f;
	}
	for( int i = 0; i < 3; i++ )	// normalise
	{
		const float l = sqrtf( R[i][0] * R[i][0] + R[i][1] * R[i][1] + R[i][2] * R[i][2] );
		for( int k = 0; k < 3; k++ ) R[i][k] /= l;
	}
	// the two horizontal axes must stay orthogonal: orthogonalise the second against the first
	const int a1 = ( up + 1 ) % 3, a2 = ( up + 2 ) % 3;
	const float d = R[a1][0] * R[a2][0] + R[a1][1] * R[a2][1];
	R[a2][0] -= d * R[a1][0]; R[a2][1] -= d * R[a1][1];
	const float l2 = sqrtf( R[a2][0] * R[a2][0] + R[a2][1] * R[a2][1] );
	R[a2][0] /= l2; R[a2][1] /= l2;
	// the panel leans: its top turned towards the front (+x of the holder) by tiltDeg about the horizontal lateral axis (the slope of the back)
	{
		const float th = tiltDeg * 3.14159265f / 180.0f, sn = sinf( th ), cs = cosf( th );
		for( int i = 0; i < 3; i++ )
		{
			const float x = R[i][0], z = R[i][2];
			R[i][0] = x * cs + z * sn;
			R[i][2] = -x * sn + z * cs;
		}
	}
	// bone origin so that the hitbox middle lands on the wanted centre
	const float *mid = tf_shield_server::g_lastLocalMid;
	const float C[3] = { pl->pev->origin.x + cx, pl->pev->origin.y + cy, pl->pev->origin.z + cz };
	float W[4][3];
	for( int i = 0; i < 3; i++ ) for( int k = 0; k < 3; k++ ) W[i][k] = R[i][k];
	for( int k = 0; k < 3; k++ )
		W[3][k] = C[k] - ( mid[0] * R[0][k] + mid[1] * R[1][k] + mid[2] * R[2][k] );
	// row = inverse( anchor ) x W x inverse( the shield in model space )
	float invA[4][3], invM[4][3], t1[4][3], row[4][3];
	tf_shield::InvertRigid( tf_shield_server::g_lastAnchor, invA );
	tf_shield::InvertRigid( tf_shield_server::g_lastInModel, invM );
	tf_shield::Concat( invA, W, t1 );
	tf_shield::Concat( t1, invM, row );
	// angles of the row (engine order): pitch = asin( -forward.z ), yaw = atan2( forward.y, forward.x ), roll = atan2( left.z, up.z )
	const float r2d = 180.0f / 3.14159265f;
	const float pitch = asinf( fmaxf( -1.0f, fminf( 1.0f, -row[0][2] ))) * r2d, yaw = atan2f( row[0][1], row[0][0] ) * r2d, roll = atan2f( row[1][2], row[2][2] ) * r2d;
	char why[300];
	snprintf( why, sizeof( why ), "the back row: origin [%.1f, %.1f, %.1f], angles [%.1f, %.1f, %.1f] (long axis = bone axis %d, centre (%.1f %.1f %.1f) from the holder, tilt %.1f)", row[3][0], row[3][1], row[3][2], pitch, yaw, roll, up, cx, cy, cz, tiltDeg );
	Line( "backfit", true, why );
}

void StageClear()
{
	CBaseEntity *e = nullptr;
	int n = 0;
	while(( e = UTIL_FindEntityByClassname( e, "weaponbox" )) != nullptr ) { UTIL_Remove( e ); n++; }
	Line( "clear", true, "the weapon boxes are removed (an NPC from tf_dev_npc_spawn goes with the map)" );
}

void Cmd_TestShield_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_test_shield <client#> <stage> [args] (see server/tf_shield_test.cpp)\n" );
		return;
	}
	CBasePlayer *pl = Holder( 1 );
	if( !pl )
		return;
	const char *stage = CMD_ARGV( 2 );
	const char *a3 = CMD_ARGC() > 3 ? CMD_ARGV( 3 ) : "";
	const char *a4 = CMD_ARGC() > 4 ? CMD_ARGV( 4 ) : "";
	const char *a5 = CMD_ARGC() > 5 ? CMD_ARGV( 5 ) : "";
	const char *a6 = CMD_ARGC() > 6 ? CMD_ARGV( 6 ) : "";
	if( !strcmp( stage, "setup" )) StageSetup( pl, a3 );
	else if( !strcmp( stage, "empty" )) StageEmpty( pl );
	else if( !strcmp( stage, "status" )) StageStatus( pl );
	else if( !strcmp( stage, "shot" ))
	{
		// shot <weapon> <from> <target> [dist] <expect>
		const bool hasDist = CMD_ARGC() > 7;
		StageShot( pl, a3, a4, a5, hasDist ? (float)atof( CMD_ARGV( 6 )) : 500.0f, hasDist ? CMD_ARGV( 7 ) : CMD_ARGV( 6 ));
	}
	else if( !strcmp( stage, "melee" )) StageMelee( pl, a3, a4, a5 );
	else if( !strcmp( stage, "blast" )) StageBlast( pl, a3, a4, a5 );
	else if( !strcmp( stage, "blastdirect" )) StageBlastDirect( pl, atoi( a3 ), a4, a5, a6, CMD_ARGC() > 7 ? CMD_ARGV( 7 ) : "full" );	// blastdirect <group> <blast|bullet> <from> <box|body> <stopped|full>
	else if( !strcmp( stage, "blastradius" )) StageBlastRadius( pl, (float)atof( a3 ), a4[0] ? atoi( a4 ) : 20 );	// blastradius <elevation> [n]
	else if( !strcmp( stage, "knife" ))	// knife <attacker#> <front|side|left|behind> <box|body> <stopped|full>
	{
		edict_t *ae = INDEXENT( atoi( a3 ));
		StageKnife( pl, ( !FNullEnt( ae ) && ( ae->v.flags & FL_CLIENT )) ? (CBasePlayer *)CBaseEntity::Instance( ae ) : nullptr, a4, a5, a6 );
	}
	else if( !strcmp( stage, "knifeback" ))	// knifeback <attacker#>
	{
		edict_t *ae = INDEXENT( atoi( a3 ));
		StageKnifeBack( pl, ( !FNullEnt( ae ) && ( ae->v.flags & FL_CLIENT )) ? (CBasePlayer *)CBaseEntity::Instance( ae ) : nullptr );
	}
	else if( !strcmp( stage, "clear" )) StageClear();
	else if( !strcmp( stage, "backfit" )) StageBackFit( pl, (float)atof( a3 ), (float)atof( a4 ), (float)atof( a5 ), a6[0] ? (float)atof( a6 ) : 0.0f );
	else if( !strcmp( stage, "where" )) StageWhere( pl );
	else if( !strcmp( stage, "fov" ))	// fov <degrees>: the holder's field of view (0 = default), for the close ground screenshots
	{
		pl->m_iFOV = atoi( a3 );
		pl->pev->fov = (float)pl->m_iFOV;
		Line( "fov", true, "the field of view is set" );
	}
	else if( !strcmp( stage, "ground" )) StageGround( pl, a3[0] ? (float)atof( a3 ) : 150.0f );
	else if( !strcmp( stage, "tele" ))	// tele <x> <y> <z> [yaw]: put the holder there, facing yaw
	{
		pl->SetAbsOrigin( Vector( (float)atof( a3 ), (float)atof( a4 ), (float)atof( a5 )));
		pl->SetAbsVelocity( g_vecZero );
		pl->pev->v_angle = Vector( CMD_ARGC() > 7 ? (float)atof( CMD_ARGV( 7 )) : 0.0f, (float)atof( a6 ), 0 );
		pl->pev->angles = pl->pev->v_angle;
		pl->pev->fixangle = 1;
		Line( "tele", true, "the holder is moved" );
	}
	else if( !strcmp( stage, "dropped" )) StageDropped( pl );
	else if( !strcmp( stage, "nobox" ))
	{
		tf_shield_server::g_forceNoBox = atoi( a3 ) != 0;
		Line( "nobox", true, tf_shield_server::g_forceNoBox ? "every box is ignored" : "boxes active" );
	}
	else
		ALERT( at_console, "tf_test_shield: unknown stage %s\n", stage );
}
}

void TF_Shield_RegisterTest( void )
{
	CVAR_REGISTER( &tf_dev_shield_draw );
	g_engfuncs.pfnAddServerCommand( "tf_test_shield", Cmd_TestShield_f );
}

#endif // TF_DEV_TESTS
