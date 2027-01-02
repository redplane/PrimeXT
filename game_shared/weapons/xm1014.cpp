/*
xm1014.cpp - Tactical Force P14l: the XM1014 weapon context (CS 1.6 XM1014 semi-automatic shotgun)
Every value is cited as [RGD] = ReGameDLL_CS 1f16a7f25c14225931f8df1abc51f68d18ded839 file:line.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "xm1014.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_semiauto.h"
#include <utility>

#ifdef CLIENT_DLL
#include "hud.h"
#include "utils.h"
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#endif

CXM1014WeaponContext::CXM1014WeaponContext( std::unique_ptr<IWeaponLayer> &&layer ) :
	CBasePlayerGun( std::move( layer ), XM1014_CHAMBER, XM1014_EJECTS_SHELLS, XM1014_TRIGGER_MODES ),
	m_fReloadInterrupt( 0 ),
	m_fReloadFromEmpty( 0 )
{
	m_iDefaultAmmo = XM1014_DEFAULT_GIVE;	// P12m: the new-weapon grant is this full magazine plus XM1014_DEFAULT_CARRY reserve
	m_iId = WEAPON_XM1014;
	SetAccuracy( XM1014_MAX_ACCURACY, XM1014_MIN_ACCURACY, XM1014_ACCURACY_DROP, XM1014_ACCURACY_RESTORE_TIME );	// P15dg.2: the human's table row (tf_accuracy::AccuracyFor)
	m_usFireXM1014 = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "xm1014" ));
}

int CXM1014WeaponContext::GetItemInfo( ItemInfo *p ) const
{
	const tf_ammo::AmmoType *ammo = tf_ammo::ByName( XM1014_AMMO );

	p->pszName = CLASSNAME_STR( XM1014_CLASSNAME );
	p->pszAmmo1 = XM1014_AMMO;
	p->iMaxAmmo1 = ammo ? ammo->maxCarry : -1;	// the carry limit belongs to the ammo type, not the weapon
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = XM1014_MAX_CLIP;
	p->iSlot = 0;		// Primary slot, key 1. [RGD] iSlot 0; position 9: 0 dev primary, 1 AWP, 2 M3, 3 FAMAS, 4 AUG, 5 AR-10, 6 MP7, 7 P90, 8 Dragunov
	p->iPosition = 9;
	p->iFlags = ITEM_FLAG_SELECTONEMPTY;
	p->iId = m_iId;
	p->iWeight = XM1014_WEIGHT;
	return 1;
}

const char *CXM1014WeaponContext::EmptySound() const
{
	return TF_WEAPON_SOUND( XM1014_CODE, "dryfire" );	// the CS rifle/shotgun dry-fire click, [RGD] weapons.cpp:1638-1655
}

bool CXM1014WeaponContext::Deploy()
{
	// P15ak: draw_initial / draw / draw_empty by name; the draw animation's length gates the first shot and the first reload
	if( !DefaultDeploy( XM1014_V_MODEL, XM1014_P_MODEL, tf_weapon_anim::kFromSet, XM1014_HOLD_EXT ))
		return false;

	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	m_fReloadFromEmpty = 0;
	m_flNextPrimaryAttack = m_pLayer->GetPlayerNextAttackTime();
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	return true;
}

void CXM1014WeaponContext::Holster()
{
	// weapon switch, drop, death or give: the reload stops; shells already inserted stay in the clip
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		ReloadLog( m_fInSpecialReload, tf_shotgun_reload::kIdle, m_fReloadInterrupt != 0 );
	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	m_fReloadFromEmpty = 0;
	CBaseWeaponContext::Holster();
}

void CXM1014WeaponContext::EndReload( const char *reason )
{
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
	{
		ReloadLog( m_fInSpecialReload, tf_shotgun_reload::kIdle, m_fReloadInterrupt != 0 );
		EndReloadPose( reason );
	}
	m_fInSpecialReload = tf_shotgun_reload::kIdle;
	m_fReloadInterrupt = 0;
	m_fReloadFromEmpty = 0;
}

void CXM1014WeaponContext::OnHolsterStart()
{
	// P15ak (the M3's P15ai D7): a switch-away mid-reload ends the reload; the shells already inserted stay; the holster role follows the current count
	EndReload( "holster" );
}

tf_shotgun_reload::Timing CXM1014WeaponContext::ReloadTiming()
{
	using tf_weapon_anim::ShotgunRole;
	const bool e = m_fReloadFromEmpty != 0;
	tf_shotgun_reload::Timing t;
	t.start = ShotgunAnimLength( tf_weapon_anim::StartReloadRole( e ));
	t.insert = ShotgunAnimLength( ShotgunRole::Insert );
	t.after = ShotgunAnimLength( tf_weapon_anim::EndReloadRole( e ));
	t.idleAfter = 0.0f;	// the idle / idle_empty pose follows the end animation at once
	return t;
}

void CXM1014WeaponContext::ReloadLog( int from, int to, bool interrupted ) const
{
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs())
		gEngfuncs.Con_DPrintf( "TFRELOAD xm1014 %s->%s clip=%d reserve=%d interrupt=%d fromEmpty=%d side=client\n", tf_shotgun_reload::PhaseName( from ),
			tf_shotgun_reload::PhaseName( to ), Clip(), ReserveAmmo(), interrupted ? 1 : 0, m_fReloadFromEmpty );
#else
	ALERT( at_aiconsole, "TFRELOAD xm1014 %s->%s clip=%d reserve=%d interrupt=%d fromEmpty=%d side=server p=%d\n", tf_shotgun_reload::PhaseName( from ),
		tf_shotgun_reload::PhaseName( to ), Clip(), ReserveAmmo(), interrupted ? 1 : 0, m_fReloadFromEmpty,
		m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
}

void CXM1014WeaponContext::ApplyReload( const tf_shotgun_reload::Out &out, int fromPhase, bool interrupted )
{
	using namespace tf_shotgun_reload;
	const float now = m_pLayer->GetWeaponTimeBase( UsePredicting());

	if( out.addShell )
	{
		SetClip( Clip() + 1 );
		SetReserveAmmo( ReserveAmmo() - 1 );
	}

	if( out.anim != Anim::None )
	{
		// P15ak: the stage animation by name; the end animation follows the latched flag, whatever ended the reload
		const bool e = m_fReloadFromEmpty != 0;
		const tf_weapon_anim::ShotgunRole role = out.anim == Anim::Start ? tf_weapon_anim::StartReloadRole( e )
			: out.anim == Anim::Insert ? tf_weapon_anim::ShotgunRole::Insert : tf_weapon_anim::EndReloadRole( e );
		int seq = -1;
		bool fromModel = false;
		const float len = ShotgunAnimLength( role, &seq, &fromModel );
		SendWeaponAnim( seq >= 0 ? seq : 0 );
		if( out.anim == Anim::After )
			RetimeReloadPose( out.delay );	// P13g: the gesture ends with the pump, whatever stopped the inserts
		char line[200];
		sprintf_s( line, sizeof( line ), "TFWANIM reload w=%s role=%s seq=%d len=%.4f src=%s fromEmpty=%d", WeaponLogName(), tf_weapon_anim::ShotgunRoleLabel( role ), seq, len, fromModel ? "model" : "fallback", m_fReloadFromEmpty );
		NamedLog( line );
	}

	if( out.anim != Anim::None )
	{
		m_flTimeWeaponIdle = now + out.delay;
		if( out.setsAttackTime )
		{
			m_flNextPrimaryAttack = now + out.delay;
			m_flNextSecondaryAttack = now + out.delay;
		}
	}
	else if( fromPhase == kAfter && out.phase == kIdle )
		m_flTimeWeaponIdle = now + out.delay;	// the end animation is over: the idle pose follows; a press fires at once

	if( out.holdLatch )
		m_fTriggerLatched = 1;	// the base clears it on the first frame Fire is up, so a fresh press is needed

	m_fReloadInterrupt = out.interrupt ? 1 : 0;
	m_fInSpecialReload = out.phase;
	if( out.phase != fromPhase || out.addShell )
		ReloadLog( fromPhase, out.phase, interrupted );
	if( out.phase == kIdle )
		m_fReloadFromEmpty = 0;	// the reload is over: the latch is cleared (after the log, which prints it)
}

void CXM1014WeaponContext::ItemPostFrameBegin()
{
	using namespace tf_shotgun_reload;
	if( m_fInSpecialReload == kIdle )
		return;

	In in;
	in.phase = m_fInSpecialReload;
	in.interrupt = m_fReloadInterrupt != 0;
	in.fireHeld = m_pLayer->CheckPlayerButtonFlag( IN_ATTACK );
	in.phaseDone = CanAttack( m_flTimeWeaponIdle );
	in.clip = Clip();
	in.maxClip = XM1014_MAX_CLIP;
	in.reserve = ReserveAmmo();
	ApplyReload( Step( in, ReloadTiming(), xm1014::kReloadRules ), in.phase, in.interrupt || in.fireHeld );
}

void CXM1014WeaponContext::Reload()
{
	using namespace tf_shotgun_reload;
	// (P13g: the third-person reload pose, ref_/crouch_reload_shotgun, is started below and timed to the whole reload) a reload starts only from Idle, with room in the magazine, a reserve, and not during the pump cycle ([RGD] weapons.cpp:1582)
	if( m_fInSpecialReload != kIdle )
		return;
	if( !CanStart( Clip(), XM1014_MAX_CLIP, ReserveAmmo()))
		return;
	// the deploy delay and the pump: the secondary timer. A dry click sets only the primary one, so R right after a dry click reloads at once (P12i A9);
	// the shot's pump is inside the shoot animation that the base class gate already waits for (P12i)
	if( !CanAttack( m_flNextSecondaryAttack ))
		return;

	RefreshAccuracy( "reload" );
	m_fReloadInterrupt = 0;
	m_fReloadFromEmpty = Clip() == 0 ? 1 : 0;	// P15ak: latched before the start animation
	const Timing t = ReloadTiming();
	StartReloadPose( PlannedDuration( Clip(), XM1014_MAX_CLIP, ReserveAmmo(), t ));	// P13g
	ApplyReload( Begin( t ), kIdle, false );
}

float CXM1014WeaponContext::FallbackAnimLength( tf_weapon_anim::Role r ) const
{
	using tf_weapon_anim::Role;
	switch( r )
	{
	case Role::Draw: case Role::DrawEmpty: return XM1014_DRAW_ANIM_TIME;
	case Role::DrawInitial: return XM1014_DRAW_INITIAL_ANIM_TIME;
	case Role::Shoot: case Role::ShootEmpty: return XM1014_SHOOT_ANIM_TIME;
	case Role::Holster: case Role::HolsterEmpty: return XM1014_HOLSTER_ANIM_TIME;
	default: return 0.0f;	// idle: no length; reload roles: the shotgun set has none
	}
}

float CXM1014WeaponContext::FallbackShotgunAnimLength( tf_weapon_anim::ShotgunRole r ) const
{
	using tf_weapon_anim::ShotgunRole;
	switch( r )
	{
	case ShotgunRole::StartReload: return XM1014_START_RELOAD_ANIM_TIME;
	case ShotgunRole::StartReloadEmpty: return XM1014_START_RELOAD_EMPTY_ANIM_TIME;
	case ShotgunRole::Insert: return XM1014_INSERT_ANIM_TIME;
	case ShotgunRole::EndReload: return XM1014_END_RELOAD_ANIM_TIME;
	case ShotgunRole::EndReloadEmpty: return XM1014_END_RELOAD_EMPTY_ANIM_TIME;
	default: return 0.0f;
	}
}

void CXM1014WeaponContext::WeaponIdle()
{
	ResetEmptySound();

	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		return;	// the reload drives the animations and the idle time
	NamedWeaponIdle();	// P15ak: idle, or idle_empty while the tube is empty
}

void CXM1014WeaponContext::PrimaryAttack()
{
	if( m_fInSpecialReload != tf_shotgun_reload::kIdle )
		return;	// defensive: a phase holds m_flNextPrimaryAttack, so this is not reached

	if( Clip() <= 0 )
	{
		// one dry click per press. [RGD] wpn_xm1014.cpp: PlayEmptySound(), next attack +0.2 s
		if( m_fFireOnEmpty )
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( XM1014_DRY_DELAY );
		}
		m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );
#ifndef CLIENT_DLL
		ALERT( at_aiconsole, "TFSHOT dry click xm1014 (clip 0) latch=%d p=%d\n", m_fTriggerLatched, m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif
		return;
	}

	// P12i: Semi, one shot per click: the base class latches the trigger after every attack, so a held Fire does not repeat (CS repeats it)
	const float flAimError = ConsumeShotSpread();	// P15dg.2 (R7): the accuracy is an aim error of the whole pattern; the pellet cone is the weapon's fixed one
	SetClip( Clip() - 1 );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFSHOT fire xm1014 clip=%d p=%d\n", Clip(), m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
#endif

	const uint32_t seed = m_pLayer->GetRandomSeed() & 0x7FFF;
	const int anim = SendNamedShootAnim( Clip() == 0 );	// P15ak: shoot, or shoot_empty on the last shell; also moves the reload block to its end

#ifndef CLIENT_DLL
	CBasePlayer *player = m_pLayer->GetWeaponEntity()->m_pPlayer;
	player->SetAnimation( PLAYER_ATTACK1 );
	player->pev->effects = (int)( player->pev->effects ) | EF_MUZZLEFLASH;
	player->m_iWeaponVolume = LOUD_GUN_VOLUME;	// [RGD] wpn_xm1014.cpp:111-116
	player->m_iWeaponFlash = BRIGHT_GUN_FLASH;
#endif

	Vector vecSrc = m_pLayer->GetGunPosition();
	matrix3x3 aimMatrix = AimWithError( m_pLayer->GetCameraOrientation(), flAimError, seed );	// no autoaim (CS has none); the turned matrix also drives the fire event, so decals and tracers follow the same pattern

	Vector vecDir = m_pLayer->FireBullets( XM1014_PELLETS, vecSrc, aimMatrix, XM1014_DISTANCE, tf_accuracy::PatternFor( m_iId )->cone, BULLET_PLAYER_12GAUGE_XM1014, seed );
	NoteShotResult( vecDir );

	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( XM1014_CYCLE_TIME );
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
	// P15ak: the idle ( idle / idle_empty ) is due when the shot animation ends (SendNamedShootAnim)

	WeaponEventParams params;
	params.flags = WeaponEventFlags::NotHost;
	params.eventindex = m_usFireXM1014;
	params.delay = 0.0f;
	params.origin = vecSrc;
	params.angles = aimMatrix.GetAngles();
	params.fparam1 = vecDir.x;
	params.fparam2 = vecDir.y;
	params.iparam1 = anim;
	params.iparam2 = 0;
	params.bparam1 = 0;
	PlaybackFireEvent( params );	// P11h: also writes the shell flag into bparam2

	// [RGD] wpn_xm1014.cpp:178-181: punch x -= rand(4..6) on the ground, rand(8..11) in the air (seed + 1)
	const bool onGround = ( m_pLayer->GetPlayerFlags() & FL_ONGROUND ) != 0;
	const int kick = m_pLayer->GetRandomInt( seed + 1, onGround ? XM1014_PUNCH_MIN : XM1014_PUNCH_AIR_MIN, onGround ? XM1014_PUNCH_MAX : XM1014_PUNCH_AIR_MAX );
	m_pLayer->AddPlayerPunchangle( (float)-kick, 0.0f, 0.0f );
}
