/*
tf_player_grenade.cpp - Tactical Force P15ac: the thrown player grenade (see tf_player_grenade.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_player_grenade.h"
#include "player.h"
#include "tf_server_switch.h"
#include "gamerules.h"
#include "soundent.h"
#include "user_messages.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade_weapon.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/m61.h"
#include "weapons/flashbang.h"
#include "weapons/tf_flashbang.h"
#include "tf_flash_trace.h"
#include "bot/tf_bot_manager.h"
#include "weapons/tf_speed.h"
#include "server_weapon_layer_impl.h"
#include "tf_killcam_server.h"
#include "tf_damage_bits.h"	// P15cd.2
#include "tf_zombie_server.h"	// P15ci.5b: the zombie-hit log of a frag
#include "tf_ghost_server.h"	// P15cj.1: a living ghost is never flashed
#include "tf_hostage_server.h"	// P15cm.3: the gunfight log
#include "bot/tf_bot_ghost_server.h"	// P15cl.4: OnFlashBurst

namespace
{
tf_grenade::V3 ToV3( const Vector &v ) { return { v.x, v.y, v.z }; }
Vector ToVec( const tf_grenade::V3 &v ) { return Vector( v.x, v.y, v.z ); }

CBaseWeaponContext *ContextOf( CBasePlayerItem *item )
{
	CBasePlayerWeapon *w = item ? dynamic_cast<CBasePlayerWeapon *>( item->GetWeaponPtr() ) : nullptr;
	return w ? w->m_pWeaponContext.get() : nullptr;
}
}

BEGIN_DATADESC( CPlayerGrenade )
	DEFINE_FIELD( m_iWeaponId, FIELD_INTEGER ),
	DEFINE_FIELD( m_vecReleaseOrigin, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_flNextBounceSound, FIELD_TIME ),
	DEFINE_FIELD( m_iBounces, FIELD_INTEGER ),
	DEFINE_FIELD( m_flFuse, FIELD_FLOAT ),
	DEFINE_FUNCTION( GrenadeTouch ),
	DEFINE_FUNCTION( GrenadeThink ),
END_DATADESC()

void CPlayerGrenade::Spawn( void )
{
	const tf_grenade::Def *def = tf_grenade::DefFor( m_iWeaponId );
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindById( m_iWeaponId );

	pev->movetype = MOVETYPE_BOUNCE;
	pev->classname = MAKE_STRING( "grenade" );	// the kill feed shows the grenade icon
	pev->solid = SOLID_BBOX;
	const char *model = entry ? entry->playerModel : M61_P_MODEL;
	PRECACHE_MODEL( (char *)model );
	SET_MODEL( ENT( pev ), model );
	UTIL_SetSize( pev, Vector( 0, 0, 0 ), Vector( 0, 0, 0 ));

	pev->dmg = def ? def->maxDamage : 100.0f;
	pev->gravity = tf_grenade::GravityScale( CVAR_GET_FLOAT( "sv_gravity" ));	// real gravity (9.81 m/s^2 = 386 u/s^2)
	pev->friction = 1.0f - tf_grenade::kFloorRestitution;
	pev->iuser2 = tf_ground_weapon::MakeTag( m_iWeaponId );	// the client draws the p_ model through the weapon's ground row
	if( const studiohdr_t *hdr = TF_ServerStudioHeader( model ))
	{
		const int armed = tf_shoot_anim::FindSequenceByLabel( hdr, "idle_armed" );
		pev->sequence = armed >= 0 ? armed : 0;
	}
	pev->frame = 0;
	pev->framerate = 0;
	m_fRegisteredSound = FALSE;
}

CPlayerGrenade *CPlayerGrenade::Throw( CBasePlayer *owner, const tf_grenade::Def &def, const Vector &origin, const Vector &velocity, float fuseLeft, const char *why )
{
	CPlayerGrenade *g = GetClassPtr( (CPlayerGrenade *)NULL );
	g->m_iWeaponId = def.weaponId;
	g->Spawn();
	UTIL_SetOrigin( g, origin );
	g->SetAbsVelocity( velocity );
	g->SetLocalAngles( UTIL_VecToAngles( velocity ));
	g->pev->owner = owner ? owner->edict() : NULL;
	g->m_vecReleaseOrigin = origin;
	tf_killcam_server::OnGrenadeThrown( g, def.weaponId );	// P15cc.1: the kill cam records its path

	float fuse = fuseLeft;
	const float override = CVAR_GET_FLOAT( "tf_dev_grenade_fuse" );	// test build: 0 = the type's fuse
	if( override > 0.0f )
		fuse = override;
	g->m_flFuse = fuse;
	g->pev->dmgtime = gpGlobals->time + fuse;

	// the spin follows the speed against the fastest throw of the type (a full forward run, from the floor)
	const float topSpeed = tf_grenade::LandingSpeedFor( def.runThrowRange, 0.0f, tf_grenade::kRealGravity );
	float power = topSpeed > 0.0f ? velocity.Length() / topSpeed : 0.0f;
	if( power > 1.0f )
		power = 1.0f;
	g->SetLocalAvelocity( Vector( tf_grenade::kSpinDegPerSec * power, RANDOM_FLOAT( -tf_grenade::kWobbleDeg, tf_grenade::kWobbleDeg ), 0 ));
	g->SetTouch( &CPlayerGrenade::GrenadeTouch );
	g->SetThink( &CPlayerGrenade::GrenadeThink );
	g->SetNextThink( 0.05f );

	ALERT( at_aiconsole, "TFGREN throw w=%d why=%s pos=(%.1f %.1f %.1f) vel=(%.1f %.1f %.1f) speed=%.1f fuse=%.2f ent=%d p=%d\n", def.weaponId, why,
		origin.x, origin.y, origin.z, velocity.x, velocity.y, velocity.z, velocity.Length(), fuse, g->entindex(), owner ? owner->entindex() : 0 );
	return g;
}

void CPlayerGrenade::GrenadeTouch( CBaseEntity *pOther )
{
	if( pOther->edict() == pev->owner )
		return;

	TraceResult tr = UTIL_GetGlobalTrace();
	const Vector vin = GetAbsVelocity();
	const Vector n = tr.vecPlaneNormal;
	if( n.Length() < 0.5f )
		return;
	const tf_grenade::V3 vn = ToV3( n );
	const bool floor = n.z > tf_grenade::kFloorNormalZ;

	// the engine clip that follows reflects the normal part times e (friction = 1 - e); the tangential part is scaled here
	SetAbsVelocity( ToVec( tf_grenade::PreClipVelocity( ToV3( vin ), vn )));
	pev->friction = tf_grenade::BounceFriction( vn );
	m_iBounces++;

	const tf_grenade::V3 vout = tf_grenade::BounceVelocity( ToV3( vin ), vn );
	const float speedIn = vin.Length(), speedOut = ToVec( vout ).Length();
	ALERT( at_aiconsole, "TFGREN bounce ent=%d n=%d speed=%.1f->%.1f normal=(%.2f %.2f %.2f) %s dist=%.1f m at=(%.0f %.0f %.0f)\n", entindex(), m_iBounces, speedIn, speedOut, n.x, n.y, n.z, floor ? "floor" : "wall", Vector( GetAbsOrigin().x - m_vecReleaseOrigin.x, GetAbsOrigin().y - m_vecReleaseOrigin.y, 0 ).Length() / tf_grenade::kInchesPerMeter, GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );

	Vector av = GetLocalAvelocity();
	av = av * tf_grenade::kSpinKeepOnBounce;
	if( floor )
		av.x = tf_grenade::RollAvelocity( Vector( vout.x, vout.y, 0 ).Length());
	SetLocalAvelocity( av );

	if( speedIn > tf_grenade::kBounceSoundMinSpeed && gpGlobals->time >= m_flNextBounceSound )
	{
		m_flNextBounceSound = gpGlobals->time + tf_grenade::kBounceSoundGap;
		BounceSound();
	}
}

void CPlayerGrenade::BounceSound( void )
{
	const tf_grenade::Def *def = tf_grenade::DefFor( m_iWeaponId );
	tf_killcam_server::OnGrenadeEvent( this, tf_killcam::GrenadeEventKind::Bounce );	// P15cc.1
	EMIT_SOUND( edict(), CHAN_VOICE, def ? def->bounceSound : M61_BOUNCE_SOUND, 0.5, ATTN_NORM );
}

void CPlayerGrenade::GrenadeThink( void )
{
	if( !IsInWorld())
	{
		UTIL_Remove( this );
		return;
	}
	SetNextThink( 0.05f );

	if( pev->dmgtime - 1 < gpGlobals->time )
		CSoundEnt::InsertSound( bits_SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * ( pev->dmgtime - gpGlobals->time ), 400, 0.1 );

	if( pev->waterlevel != 0 )
		SetAbsVelocity( GetAbsVelocity() * 0.5f );

	if( !m_fRestLogged && ( pev->flags & FL_ONGROUND ) && GetAbsVelocity().Length() < 5.0f )
	{
		m_fRestLogged = true;
		const Vector d = GetAbsOrigin() - m_vecReleaseOrigin;
		ALERT( at_aiconsole, "TFGREN rest ent=%d dist=%.2f m (horizontal) bounces=%d\n", entindex(), Vector( d.x, d.y, 0 ).Length() / tf_grenade::kInchesPerMeter, m_iBounces );
	}

	if( pev->dmgtime <= gpGlobals->time )
		Detonate();
}

#ifdef TF_DEV_TESTS
static int g_shakeLog[33];
int TF_LastShakeWire( int playerIndex ) { return playerIndex >= 1 && playerIndex <= 32 ? g_shakeLog[playerIndex] : 0; }
void TF_ClearShakeLog( void ) { memset( g_shakeLog, 0, sizeof( g_shakeLog )); }
#endif

// Screen shake of a blast: each client gets its own message with the amplitude scaled by ITS distance (linear, 0 at the type's shakeRadius). Walls do not block it.
// A dead player (death cam) and a spectator (PFLAG_OBSERVER) get none; a player in the air does. The same in single-player and multiplayer (shared code).
void TF_GrenadeShake( const Vector &center, const tf_grenade::Def &def )
{
	if( !( def.shakeRadius > 0.0f ))
		return;
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ))
			continue;
		const float amp = tf_grenade::ShakeAmplitudeAt(( pl->GetAbsOrigin() - center ).Length(), def );
		const unsigned short wireAmp = tf_grenade::ShakeFixed( amp, 4096.0f );
		if( wireAmp == 0 )
			continue;
#ifdef TF_DEV_TESTS
		g_shakeLog[i] = wireAmp;
#endif
		MESSAGE_BEGIN( MSG_ONE, gmsgShake, NULL, pl->edict() );
			WRITE_SHORT( wireAmp );
			WRITE_SHORT( tf_grenade::ShakeFixed( def.shakeDuration, 4096.0f ));
			WRITE_SHORT( tf_grenade::ShakeFixed( def.shakeFrequency, 256.0f ));
		MESSAGE_END();
	}
}

// ---- the blast kinds (P15ag, D3): the common part of an explosion is CPlayerGrenade::Explode, what the blast does is a handler per tf_grenade::BlastKind ----

// Frag (the M61): the fireball, the radius damage (linear falloff, walls block, no gib: the NPC corpse rule), the scorch and the screen shake
static void TF_FragBlast( CPlayerGrenade &g, const tf_grenade::Def &def, const Vector &center, entvars_t *owner, TraceResult *pTrace, int bitsDamageType )
{
	tf_hostage_server::NoteExplosion( center );	// P15cm.3 (H21): a gunfight for the hostages near it
	const int contents = UTIL_PointContents( center );
	MESSAGE_BEGIN( MSG_PAS, SVC_TEMPENTITY, center );
		WRITE_BYTE( TE_EXPLOSION );
		WRITE_COORD( center.x );
		WRITE_COORD( center.y );
		WRITE_COORD( center.z );
		WRITE_SHORT( contents != CONTENTS_WATER ? g_sModelIndexFireball : g_sModelIndexWExplosion );
		WRITE_BYTE( 80 );
		WRITE_BYTE( 15 );
		WRITE_BYTE( TE_EXPLFLAG_NOSOUND );	// the type's own explosion sound is played by Explode
	MESSAGE_END();

	// P15ci.5b: the living zombies in the blast and their health before it (the log line below shows what the frag took from each)
	int zIdx[32];
	float zHp[32];
	int nz = 0;
	for( int i = 1; i <= gpGlobals->maxClients && nz < 32; i++ )
	{
		CBasePlayer *z = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( z && z->IsPlayer() && z->IsAlive() && tf_zombie_server::IsZombie( z ) && ( z->pev->origin - center ).Length() <= def.blastRadius )
		{
			zIdx[nz] = i;
			zHp[nz++] = z->pev->health;
		}
	}
	::RadiusDamage( center, g.pev, owner, def.maxDamage, def.blastRadius, CLASS_NONE, bitsDamageType | DMG_NEVERGIB );
	for( int k = 0; k < nz; k++ )
	{
		CBasePlayer *z = (CBasePlayer *)UTIL_PlayerByIndex( zIdx[k] );
		if( z )
			ALERT( at_console, "TFGREN zombie-hit zombie=%d owner=%d dist=%.0f hp=%.0f->%.0f damage=%.0f\n", zIdx[k], owner ? ENTINDEX( ENT( owner )) : 0, ( z->pev->origin - center ).Length(), zHp[k], z->pev->health, zHp[k] - z->pev->health );
	}

	CBaseEntity *pEntity = CBaseEntity::Instance( pTrace->pHit );
	if( pEntity && GET_MODEL_PTR( pEntity->edict()))
		UTIL_StudioDecalTrace( pTrace, "scorch" );
	else
		UTIL_TraceCustomDecal( pTrace, "scorch", RANDOM_FLOAT( 0.0f, 360.0f ));

	TF_GrenadeShake( center, def );
}

#ifdef TF_DEV_TESTS
static int g_flashSent[33][2] = {};
void TF_RecordFlashSent( int playerIndex, int afterimageByte, int tinnitusByte )
{
	if( playerIndex >= 1 && playerIndex <= 32 )
	{
		g_flashSent[playerIndex][0] = afterimageByte;
		g_flashSent[playerIndex][1] = tinnitusByte;
	}
}
bool TF_LastFlashSent( int playerIndex, int *afterimageByte, int *tinnitusByte )
{
	if( playerIndex < 1 || playerIndex > 32 || g_flashSent[playerIndex][0] < 0 )
		return false;
	*afterimageByte = g_flashSent[playerIndex][0];
	*tinnitusByte = g_flashSent[playerIndex][1];
	return true;
}
void TF_ClearFlashLog( void )
{
	for( int i = 0; i < 33; i++ )
		g_flashSent[i][0] = g_flashSent[i][1] = -1;
}
#endif

// Flash (the flashbang): a white light and a few sparks, up to maxDamage to every player and NPC in range (the wall curve of the path to the body), and for every
// live player in range the white flash / afterimage / tinnitus by the strength rules (tf_flashbang), decided here by the server. Single-player and multiplayer alike:
// nothing in the game rules classes is involved. NPCs take the damage only; a bot (P15ba.9) gets the same strength a human in its place gets, handed to its controller.
static void TF_FlashBlast( CPlayerGrenade &g, const tf_grenade::Def &def, const Vector &center, entvars_t *owner, TraceResult *, int bitsDamageType )
{
	tf_hostage_server::NoteExplosion( center );	// P15cm.3 (H21)
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, center );
		WRITE_BYTE( TE_DLIGHT );
		WRITE_COORD( center.x );
		WRITE_COORD( center.y );
		WRITE_COORD( center.z );
		WRITE_BYTE( (int)( def.blastRadius / 10.0f ));	// radius in tens of units: the whole effect radius lit
		WRITE_BYTE( 255 );
		WRITE_BYTE( 255 );
		WRITE_BYTE( 255 );
		WRITE_BYTE( 3 );	// life, tenths of a second
		WRITE_BYTE( 8 );	// decay
	MESSAGE_END();
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, center );
		WRITE_BYTE( TE_SPARKS );
		WRITE_COORD( center.x );
		WRITE_COORD( center.y );
		WRITE_COORD( center.z );
	MESSAGE_END();

	const Vector src = center + Vector( 0, 0, 1 );	// as ::RadiusDamage: in case the grenade is lying on the ground
	entvars_t *attacker = owner ? owner : g.pev;	// as ::RadiusDamage: an ownerless grenade is its own attacker
	const float R = def.blastRadius;

	if( tf_ghost_server::MatchOn())
		tf_ghost_bot::OnFlashBurst( center, owner ? ENTINDEX( ENT( owner )) : 0, R, def.effectTime );		// P15cl.4: the ghost bots guess who it blinded

	// damage: every player and NPC in range
	for( CBaseEntity *e = NULL; ( e = UTIL_FindEntityInSphere( e, src, R )) != NULL; )
	{
		if( e->pev->takedamage == DAMAGE_NO || !( e->pev->flags & ( FL_CLIENT | FL_MONSTER )))
			continue;
		const Vector body = e->BodyTarget( src );
		const float dist = ( body - src ).Length();
		const FlashPath path = TF_FlashPath( src, body, g.edict(), e->edict());
		const float dmg = tf_flashbang::Damage( def, dist, path.wallU );
		const char *kind = e->IsPlayer() ? ( ( e->pev->flags & FL_FAKECLIENT ) ? "bot" : "player" ) : "npc";
		ALERT( at_aiconsole, "TFFLASH hit ent=%d kind=%s d=%.2f wall=%.2f glass=%.2f capped=%d dmg=%.2f (body)\n", e->entindex(), kind, dist / tf_grenade::kInchesPerMeter,
			path.wallU / tf_grenade::kInchesPerMeter, path.glassU / tf_grenade::kInchesPerMeter, path.capped ? 1 : 0, dmg );
		if( dmg > 0.0f )
			e->TakeDamage( g.pev, attacker, dmg, bitsDamageType | DMG_NEVERGIB );	// friendly fire through the game rules, as the M61
	}

	// the eyes: every live player in range (a spectator and a dead player get nothing; a bot has no client: its controller is told instead of a message)
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || !pl->IsAlive() || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ))
			continue;
#ifdef TF_DEV_TESTS
		if( pl->entindex() == 1 && CVAR_GET_FLOAT( "tf_dev_flash_spare_host" ) != 0.0f )
			continue;		// the evidence camera (the host) is not flashed, so screenshots show the bots
#endif
		const Vector eye = pl->pev->origin + pl->pev->view_ofs;
		const float dist = ( eye - src ).Length();
		if( !( dist < R ))
			continue;
		if( tf_ghost_server::IsGhost( pl ))		// P15cj.1 (human 2026-12-24): a living ghost is never blinded or deafened (no white flash, no tinnitus, not "flashed" on the minimap, a ghost bot keeps its sight)
		{
			ALERT( at_aiconsole, "TFFLASH immune ent=%d why=ghost d=%.2f\n", pl->entindex(), dist / tf_grenade::kInchesPerMeter );
			continue;
		}
		const FlashPath path = TF_FlashPath( src, eye, g.edict(), pl->edict());
		UTIL_MakeVectors( pl->pev->v_angle );
		const Vector fwd = gpGlobals->v_forward, toBlast = src - eye;
		tf_flashbang::StrengthIn in;
		in.distance = dist;
		in.wallU = path.wallU;
		in.eyeBlocked = path.blocked;
		in.viewForward = { fwd.x, fwd.y, fwd.z };
		in.eyeToBlast = { toBlast.x, toBlast.y, toBlast.z };
		const tf_flashbang::Strength st = tf_flashbang::StrengthFor( def, in );
		const bool isBot = ( pl->pev->flags & FL_FAKECLIENT ) != 0;
		ALERT( at_aiconsole, "TFFLASH hit ent=%d kind=%s d=%.2f wall=%.2f glass=%.2f capped=%d range=%.3f img=%.3f tin=%.3f facing=%s (eye)\n", pl->entindex(), isBot ? "bot" : "player", dist / tf_grenade::kInchesPerMeter,
			path.wallU / tf_grenade::kInchesPerMeter, path.glassU / tf_grenade::kInchesPerMeter, path.capped ? 1 : 0, st.range, st.afterimage, st.tinnitus, st.facing < 1.0f ? "away" : "toward" );
		if( st.afterimage >= tf_flashbang::kMinStrength || st.tinnitus >= tf_flashbang::kMinStrength )
		{
			if( isBot )
			{
				tf_bot_manager::OnPlayerFlashed( pl, st.afterimage >= tf_flashbang::kMinStrength ? st.afterimage : 0.0f, st.tinnitus >= tf_flashbang::kMinStrength ? st.tinnitus : 0.0f, def.effectTime, center );
				continue;
			}
			pl->TF_ApplyFlash( st.afterimage >= tf_flashbang::kMinStrength ? st.afterimage : 0.0f, st.tinnitus >= tf_flashbang::kMinStrength ? st.tinnitus : 0.0f, def.effectTime, center );
		}
	}
}

typedef void ( *TF_BlastFn )( CPlayerGrenade &, const tf_grenade::Def &, const Vector &, entvars_t *, TraceResult *, int );
static const TF_BlastFn kBlastFns[] = { TF_FragBlast, TF_FlashBlast };	// indexed by tf_grenade::BlastKind
static_assert( sizeof( kBlastFns ) / sizeof( kBlastFns[0] ) == (size_t)tf_grenade::BlastKind::Count, "P15ag: one blast handler per BlastKind" );

void CPlayerGrenade::Explode( TraceResult *pTrace, int bitsDamageType )
{
	const tf_grenade::Def *def = tf_grenade::DefFor( m_iWeaponId );
	const float radius = def ? def->blastRadius : 100.0f;
	const float damage = def ? def->maxDamage : 100.0f;

	pev->model = iStringNull;
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;

	if( pTrace->flFraction != 1.0 )
		SetAbsOrigin( pTrace->vecEndPos + pTrace->vecPlaneNormal * 8.0f );	// out of the wall a little, so the blast is not inside it

	Vector absOrigin = GetAbsOrigin();

	CSoundEnt::InsertSound( bits_SOUND_COMBAT, absOrigin, NORMAL_EXPLOSION_VOLUME, 3.0 );
	entvars_t *pevOwner = pev->owner ? VARS( pev->owner ) : NULL;
	pev->owner = NULL;	// can't trace-attack the owner if it is set

	int hits = 0;
	for( CBaseEntity *e = NULL; ( e = UTIL_FindEntityInSphere( e, absOrigin, radius )) != NULL; )
		if( e->pev->takedamage != DAMAGE_NO )
			hits++;

	ALERT( at_aiconsole, "TFGREN explode ent=%d w=%d fuse=%.2f radius=%.1f dmg=%.1f hits=%d owner=%d kind=%s at=(%.0f %.0f %.0f)\n", entindex(), m_iWeaponId, m_flFuse, radius, damage, hits, pevOwner ? ENTINDEX( ENT( pevOwner )) : 0,
		def ? tf_grenade::BlastKindName( def->blastKind ) : "frag", absOrigin.x, absOrigin.y, absOrigin.z );

	tf_killcam_server::OnGrenadeEvent( this, tf_killcam::GrenadeEventKind::Explode );	// P15cc.1: before the blast handler: a kill by it finds the event
	if( def )
		kBlastFns[(int)def->blastKind]( *this, *def, absOrigin, pevOwner, pTrace, TF_DamageBitsFor( tf_grenade::DamageKindFor( def->blastKind )));	// P15cd.2: the kind of the blast decides the damage bits (frag DMG_BLAST, flash DMG_CONCUSSION)
	else
		::RadiusDamage( absOrigin, pev, pevOwner, damage, radius, CLASS_NONE, bitsDamageType | DMG_NEVERGIB );

	EMIT_SOUND( ENT( pev ), CHAN_WEAPON, def ? def->explodeSound : M61_EXPLODE_SOUND, def ? def->explodeVolume : M61_EXPLODE_VOLUME, def ? def->explodeAttn : M61_EXPLODE_ATTN );
	pev->effects |= EF_NODRAW;
	SetThink( &CGrenade::Smoke );
	SetAbsVelocity( g_vecZero );
	SetLocalAvelocity( g_vecZero );
	pev->nextthink = gpGlobals->time + 0.3;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------

void TF_ThrowPlayerGrenade( CBasePlayer *pl, const tf_grenade::Def &def, float fuseLeft, const char *why )
{
	const Vector va = pl->pev->v_angle;
	const Vector ang( tf_grenade::LaunchPitch( va.x ), va.y, 0 );
	UTIL_MakeVectors( ang );
	const Vector dir = gpGlobals->v_forward;

	const Vector eye = pl->GetGunPosition();
	Vector start = eye + dir * tf_grenade::kSpawnForward;
	TraceResult tr;
	UTIL_TraceLine( eye, start, ignore_monsters, pl->edict(), &tr );
	if( tr.flFraction < 1.0f )
		start = tr.vecEndPos - dir * 2.0f;	// never through a wall

	// P15af: at most def.throwRange on the floor the thrower stands on (def.runThrowRange at a full forward run), measured from the release point;
	// the run speed is the player's top run speed with this grenade in hand, in real units from tf_speed
	const Vector pv = pl->GetAbsVelocity();
	const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::FindById( def.weaponId );
	tf_grenade::ThrowIn in;
	in.dir = { dir.x, dir.y, dir.z };
	in.power = def.throwPower;
	in.playerVel = { pv.x, pv.y, pv.z };
	in.runSpeed = tf_speed::SpeedFromPenalty( tf_speed::PenaltyFromWeight( entry ? entry->weightKg : M61_WEIGHT_KG ));
	in.releaseHeight = start.z - ( pl->GetAbsOrigin().z + pl->pev->mins.z );
	const tf_grenade::ThrowOut out = tf_grenade::ThrowVelocity( def, in );
	CPlayerGrenade::Throw( pl, def, start, ToVec( out.velocity ), fuseLeft, why );
	ALERT( at_aiconsole, "TFGREN throw-aim p=%d pitch=%.1f launch-pitch=%.1f run=%.3f range=%.2f cap=%.1f h=%.1f\n", pl->entindex(), va.x, ang.x, out.runFraction,
		out.range / tf_grenade::kInchesPerMeter, out.speedCap, in.releaseHeight );
}

void TF_ReleaseDeadPlayerGrenade( CBasePlayer *pl, const tf_grenade::Def &def, float fuseLeft )
{
	const Vector eye = pl->GetGunPosition();
	Vector start = eye - Vector( 0, 0, 16 );
	TraceResult tr;
	UTIL_TraceLine( eye, start, ignore_monsters, pl->edict(), &tr );
	if( tr.flFraction < 1.0f )
		start = tr.vecEndPos;
	ALERT( at_aiconsole, "TFGREN deathdrop p=%d w=%d\n", pl->entindex(), def.weaponId );
	CPlayerGrenade::Throw( pl, def, start, pl->GetAbsVelocity(), fuseLeft, "death" );
}

bool TF_ReleaseLiveGrenade( CBasePlayer *pl, const char *why )
{
	CBaseWeaponContext *ctx = ContextOf( pl->m_pActiveItem );
	CGrenadeWeaponContext *g = ctx && ctx->UsesGrenadeAnims() ? static_cast<CGrenadeWeaponContext *>( ctx ) : nullptr;
	return g ? g->ReleaseForDeath() : false;
}

void TF_RetireGrenadeWeapon( CBasePlayer *pl, CBasePlayerWeapon *weapon, bool selectPending )
{
	CTfServerSwitchScope tfServerSwitch( pl, "grenade-retire" );	// P15ca.2: the next weapon's draw is sent to the owner
	CBasePlayerItem *target = selectPending ? pl->m_pTfPendingItem : NULL;
	const int id = weapon->iWeaponID();
	pl->m_pTfPendingItem = NULL;
	pl->m_flNextAttack = 0.0f;
	if( CBaseWeaponContext *ctx = weapon->m_pWeaponContext.get() )
		ctx->SetSwitchDeferred( false );

	if( target && target != weapon )
	{
		pl->ResetAutoaim();
		weapon->Holster();
		pl->m_pLastItem = NULL;
		pl->m_pActiveItem = target;
		target->Deploy();
		target->UpdateItemInfo();
	}
	else
	{
		g_pGameRules->GetNextBestWeapon( pl, weapon );
	}
	pl->RemoveWeapon( id );
	pl->RemovePlayerItem( weapon );
	weapon->Kill();
	if ( !pl->m_pActiveItem )
	{
		// no weapon left: tell the HUD (ammo counter and crosshair hide), as the drop does
		MESSAGE_BEGIN( MSG_ONE, gmsgCurWeapon, NULL, pl->pev );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
		MESSAGE_END();
	}
}

int TF_LiveGrenadeCount( void )
{
	int n = 0;
	for( CBaseEntity *e = NULL; ( e = UTIL_FindEntityByClassname( e, "grenade" )) != NULL; )
		if( dynamic_cast<CPlayerGrenade *>( e ))
			n++;
	return n;
}
