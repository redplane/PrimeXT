/*
tf_bullets.cpp - Tactical Force P14d: the shared bullet loop (see tf_bullets.h)
Moved from CServerWeaponLayerImpl::FireBullets (P13o item push, P12d pellet seeds, P11c range falloff); the only changes are the shooter
(any entity) and the optional damage filter.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_bullets.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_pellets.h"
#include "seeded_random_generator.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "decals.h"
#include "gamerules.h"
#include "game.h"
#include "tf_item_push_server.h"
#include "tf_shield_server.h"
#include "tf_hostage_server.h"

Vector TF_FireBullets( CBaseEntity *shooter, int bullets, const Vector &origin, const matrix3x3 &orientation, float distance, float spread,
	int bulletType, uint32_t seed, int damage, const IBulletDamageFilter *filter )
{
	static const CSeededRandomGenerator randomGenerator;
	float x = 0.0f, y = 0.0f;
	TraceResult tr;

	ClearMultiDamage();
	gMultiDamage.type = DMG_BULLET | DMG_NEVERGIB;

	tf_item_push_server::ShotScan itemScan;	// P13o: a shot pushes a weapon lying on the ground
	itemScan.Begin( shooter );
	tf_hostage_server::NoteShot( origin );	// P15cm.3 (H21): one gunshot per trigger pull, at the gun; a hostage near it hears a gunfight

	for (int i = 1; i <= bullets; i++)
	{
		// use the shooter's random seed, get circular gaussian spread
		x = randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 1), -0.5f, 0.5f) + randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 2), -0.5f, 0.5f);	// P12d: pellet seeds
		y = randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 3), -0.5f, 0.5f) + randomGenerator.GetFloat(tf_pellets::Seed(seed, i, 4), -0.5f, 0.5f);

		Vector vecDir = orientation.GetForward() +
						x * spread * orientation.GetRight() +
						y * spread * orientation.GetUp();
		Vector vecEnd = origin + vecDir * distance;

		SetBits(gpGlobals->trace_flags, FTRACE_MATERIAL_TRACE);
		UTIL_TraceLine(origin, vecEnd, dont_ignore_monsters, ENT(shooter->pev), &tr);
		ClearBits(gpGlobals->trace_flags, FTRACE_MATERIAL_TRACE);
		if ( tr.flFraction < 1.0f )
			tf_hostage_server::NoteImpact( tr.vecEndPos );	// P15cm.3 (H21): where the bullet landed

		// P15az.6: a shield on the path (held in front of its holder, or on his back) stops the bullet before whatever the engine found: the weapon's damage
		// after the range falloff at the shield, less the shield's damage reduction, is what its holder takes; the target behind is not hit
		tf_shield_server::BulletStop stop;
		if ( tf_shield_server::InterceptBullet( shooter, origin, tr.vecEndPos, stop ) )
		{
			const tf_ballistics::BulletDef *shieldDef = tf_ballistics::GetBulletDef( bulletType );
			const float shieldDist = ( stop.point - origin ).Length();
			int stopDamage = shieldDef ? tf_ballistics::DamageAtDistance( *shieldDef, shieldDist ) : damage;
			if ( !shieldDef && !stopDamage )
				stopDamage = gSkillData.plrDmg9MM;	// the legacy default of the bullet loop below
			const int left = tf_shield::ReduceDamage( stopDamage, stop.reduction );
			tf_shield_server::HitEffects( stop.holder, stop.point, vecDir );
			tf_shield_server::Log( stop.holder, stop.carry, tf_shield::Kind::Bullet, shooter, shieldDist, stopDamage, stop.reduction, left );
			if ( left > 0 && ( !filter || filter->ApplyDamage( shooter, stop.holder ) ) )
			{
				TraceResult shieldTr = tr;
				shieldTr.pHit = stop.holder->edict();
				shieldTr.vecEndPos = stop.point;
				shieldTr.flFraction = shieldDist / distance;
				shieldTr.iHitgroup = tf_ballistics::kHitShield;
				stop.holder->TraceAttack( shooter->pev, (float)left, vecDir, &shieldTr, DMG_BULLET | DMG_NEVERGIB );
			}
			itemScan.TestPellet( origin, stop.point, vecDir, bulletType, damage );
			UTIL_BubbleTrail( origin, stop.point, shieldDist / 64.0 );
			continue;
		}

		// do damage, paint decals
		if (tr.flFraction != 1.0)
		{
			CBaseEntity *pEntity = CBaseEntity::Instance(tr.pHit);
			const bool applyDamage = !filter || !pEntity || filter->ApplyDamage( shooter, pEntity );

			const tf_ballistics::BulletDef *bulletDef = tf_ballistics::GetBulletDef( bulletType );
			if ( bulletDef )
			{
				// P11c: CS range falloff. The hit group multipliers are applied in CBasePlayer::TraceAttack.
				const int hitDamage = tf_ballistics::DamageAtDistance( *bulletDef, tr.flFraction * distance );
				ALERT( at_aiconsole, "TFSHOT hit %s hitgroup=%d distance=%.0f damage=%d\n", STRING( pEntity->pev->classname ), tr.iHitgroup, tr.flFraction * distance, hitDamage );
				if ( applyDamage )
					pEntity->TraceAttack( shooter->pev, hitDamage, vecDir, &tr, DMG_BULLET | DMG_NEVERGIB );

				TEXTURETYPE_PlaySound( &tr, origin, vecEnd, bulletType );
				DecalGunshot( &tr, bulletType, origin, vecEnd );
			}
			else if ( damage )
			{
				if ( applyDamage )
					pEntity->TraceAttack(shooter->pev, damage, vecDir, &tr, DMG_BULLET | ((damage > 16) ? DMG_ALWAYSGIB : DMG_NEVERGIB) );

				TEXTURETYPE_PlaySound(&tr, origin, vecEnd, bulletType);
				DecalGunshot( &tr, bulletType, origin, vecEnd );
			}
			else
			{
				if ( applyDamage )
				{
					switch (bulletType)
					{
						default:
						case BULLET_PLAYER_9MM:
							pEntity->TraceAttack(shooter->pev, gSkillData.plrDmg9MM, vecDir, &tr, DMG_BULLET);
							break;

						case BULLET_PLAYER_MP5:
							pEntity->TraceAttack(shooter->pev, gSkillData.plrDmgMP5, vecDir, &tr, DMG_BULLET);
							break;

						case BULLET_PLAYER_BUCKSHOT:
							// make distance based!
							pEntity->TraceAttack(shooter->pev, gSkillData.plrDmgBuckshot, vecDir, &tr, DMG_BULLET);
							break;

						case BULLET_PLAYER_357:
							pEntity->TraceAttack(shooter->pev, gSkillData.plrDmg357, vecDir, &tr, DMG_BULLET);
							break;

						case BULLET_NONE: // FIX
							pEntity->TraceAttack(shooter->pev, 50, vecDir, &tr, DMG_CLUB);
							break;
					}
				}

				TEXTURETYPE_PlaySound(&tr, origin, vecEnd, bulletType);
				DecalGunshot(&tr, bulletType, origin, vecEnd);
			}
		}
		itemScan.TestPellet( origin, tr.vecEndPos, vecDir, bulletType, damage );

		// make bullet trails
		UTIL_BubbleTrail( origin, tr.vecEndPos, (distance * tr.flFraction) / 64.0 );
	}

	ApplyMultiDamage(shooter->pev, shooter->pev);
	itemScan.Apply();
	return Vector( x * spread, y * spread, 0.0 );
}
