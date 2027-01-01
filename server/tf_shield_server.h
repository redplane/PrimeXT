/*
tf_shield_server.h - Tactical Force P15az.6: the server side of the shield's protection
Every player carrying a shield has one protected box: the box of the p_ model's `shield` bone hitbox, posed where the client draws the p_ model (held: on the bone the shield hangs on,
"Bip01 L Hand"; on the back: the Bomb anchor times the data/weapons/<class>.json back row). A bullet whose path crosses a box stops there (TF_FireBullets), melee and blast damage test the line
from the source to the victim (CBasePlayer::TakeDamage). The rule is tf_shield::ReduceDamage with CBasePlayerShield::DamageReduction() of the carried shield. See TACTICAL_FORCE.md.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_shield.h"

class CBasePlayer;
class CBaseEntity;

namespace tf_shield_server
{
void Reset( void );	// every map start (W_Precache): forget the model data of the last map

// The world box of `pl`'s shield and its reduction; false when he has no shield, is dead / observing, or the shield has no box.
bool BoxFor( CBasePlayer *pl, tf_shield::Box &out, int &reduction, tf_shield::Carry &carry );

struct BulletStop { CBasePlayer *holder; float fraction; Vector point; tf_shield::Carry carry; int reduction; };
// The nearest shield crossed by start -> end among the alive players except `shooter`; false when none.
bool InterceptBullet( CBaseEntity *shooter, const Vector &start, const Vector &end, BulletStop &out );

// P15ba.8: the centres of the model hitboxes of `pl` posed where the client draws him (tf_hitbox_pose::PoseNow), hit group 8 (the CS shield) skipped; the bots aim at these.
// Returns the count written (at most `max`), 0 when the model cannot be posed.
struct BodySample { int hitgroup; Vector point; };
int BodySamples( CBasePlayer *pl, BodySample *out, int max );

// The TakeDamage hook (melee and blast): the damage after the victim's own shield; unchanged when the line source -> victim centre misses it.
float FilterDamage( CBasePlayer *victim, entvars_t *inflictor, entvars_t *attacker, float damage, int bitsDamageType );

// P15cu.5 (Q7b): a player's knife (tf_player_melee) tests the victim's shield itself, before any sound, so a knife hit that the shield stops or reduces plays the shield hit at the contact point.
// crossed = the segment attacker eye -> victim origin crosses his shield box (in hand or on the back); then the spark, the shield's hit sound and the "TFSHIELD hit ... kind=melee" line
// have been played and `after` = the damage left (never below 0). False (crossed false, after = before = damage) for a victim that is not a player, a hit the rules refuse (friendly fire off),
// no shield box or a segment that misses it.
struct MeleeStop { bool crossed; Vector point; tf_shield::Carry carry; int reduction; float before, after; };
bool MeleeOnShield( CBaseEntity *victim, CBasePlayer *attacker, float damage, MeleeStop &out );
// P15cz.8 (D8.8): MeleeOnShield without the effects and the log (a read-only query: a bot judging a stab)
bool MeleeShieldQuery( CBaseEntity *victim, CBasePlayer *attacker, float damage, MeleeStop &out );
// while one is open, FilterDamage leaves slash and club damage alone (the melee code has applied the shield already: never twice)
struct MeleeFiltered { MeleeFiltered(); ~MeleeFiltered(); };

// the spark and the metal ricochet of a hit the shield stopped (everyone sees and hears it) and the TFSHIELD log line (both builds)
void HitEffects( CBasePlayer *holder, const Vector &point, const Vector &dir );
void Log( CBasePlayer *holder, tf_shield::Carry carry, tf_shield::Kind kind, CBaseEntity *attacker, float dist, int before, int reduction, int after );

#ifdef TF_DEV_TESTS
// the last stopped hit (the tf_test_shield command reads it)
struct LastHit { int count; tf_shield::Kind kind; tf_shield::Carry carry; int before, reduction, after; float dist; };
extern LastHit g_lastHit;
extern int g_blastHits;	// P15ba.8: how many blasts a shield cut (the bot test reads it: a bullet hit after the blast overwrites g_lastHit)
extern float g_lastInModel[4][3], g_lastAnchor[4][3], g_lastLocalMid[3];	// the shield in model space, the back anchor (with the correction), the hitbox middle in the bone frame
extern bool g_lastAnchorOk;
extern float g_lastShieldBone[4][3];	// the world matrix of the last posed shield bone (matrix3x4 layout)
extern bool g_forceNoBox;		// test: the boxes are ignored (the unprotected control shot)
void StartFrame( void );		// tf_dev_shield_draw 1: the box edges of every shield, every 0.1 s
// P15ct.2: the world bone matrices (matrix3x4 layout) of `pl` posed where the client draws him (tf_hitbox_pose::PoseNow); returns the bone count, 0 when the model cannot be posed (tf_dev_hitboxes)
int DrawnPose( CBasePlayer *pl, float ( *out )[4][3], int max );
#endif
}
