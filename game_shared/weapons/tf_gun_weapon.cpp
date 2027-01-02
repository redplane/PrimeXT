/*
tf_gun_weapon.cpp - Tactical Force P15au.1 / P15az.4: CBasePlayerGun (see tf_gun_weapon.h)
The gun-only state and rules moved here from CBaseWeaponContext (the code is unchanged); the magazine and reserve-ammo properties are new.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "weapons/tf_gun_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_assets.h"
#include "weapons/tf_weapon_anim.h"
#include "tf_survivor_rules.h"
#include "weapons/tf_scoped_weapon.h"
#include "weapons/tf_pellets.h"
#include "weapons/tf_scope.h"
#include <cmath>
#include <utility>

#ifdef CLIENT_DLL
#include "const.h"
#include "hud.h"
#include "utils.h"
#include "event_api.h"
#include "event_args.h"
#else
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "soundent.h"
#include "decals.h"
#include "gamerules.h"
#include "user_messages.h"
#endif

static void TriggerLog( CBaseWeaponContext *ctx, const char *line )
{
#ifdef CLIENT_DLL
	if( ctx->m_pLayer->ShouldRunFuncs() )
		gEngfuncs.Con_DPrintf( "%s side=client\n", line );
#else
	ALERT( at_aiconsole, "%s side=server\n", line );
#endif
}

CBasePlayerGun::CBasePlayerGun( std::unique_ptr<IWeaponLayer> &&layer, bool canChamberRound, bool ejectsShells, tf_trigger::ModeDef triggerModes ) :
	CBaseWeaponContext( std::move( layer ), triggerModes ),
	m_fEjectsShells( ejectsShells ),
	m_fCanChamberRound( canChamberRound )
{
	m_shotLog.pending = false;
}

//=========================================================
// P15az.4: the magazine ("gun clip") and reserve ("gun backpack ammo") properties
//=========================================================
int CBasePlayerGun::MagazineSize() const
{
	if( m_iId < 0 || m_iId >= MAX_WEAPONS )
		return 0;
	const int magazine = iMaxClip();
	return magazine > 0 ? magazine : 0;
}

int CBasePlayerGun::FullLoad() const
{
	const int magazine = MagazineSize();
	return ( m_fCanChamberRound && magazine > 0 ) ? magazine + 1 : magazine;
}

void CBasePlayerGun::SetClip( int rounds )
{
	// never above the full load; a clip that is already above it (a self-test that fakes a huge magazine) is only ever lowered, as the old m_iClip-- was
	const int full = FullLoad() > m_iClip ? FullLoad() : m_iClip;
	m_iClip = rounds < 0 ? 0 : ( rounds > full ? full : rounds );
}

int CBasePlayerGun::ReserveAmmo() const
{
	if( m_iPrimaryAmmoType < 0 )
		return 0;
	return m_pLayer->GetPlayerAmmo( m_iPrimaryAmmoType );
}

int CBasePlayerGun::MaxReserveAmmo() const
{
	if( m_iId < 0 || m_iId >= MAX_WEAPONS )
		return 0;
	return iMaxAmmo1();
}

const char *CBasePlayerGun::AmmoTypeName() const
{
	if( m_iId < 0 || m_iId >= MAX_WEAPONS )
		return nullptr;
	return pszAmmo1();
}

void CBasePlayerGun::SetReserveAmmo( int rounds )
{
	if( m_iPrimaryAmmoType < 0 )
		return;
	const int current = ReserveAmmo();
	const int limit = MaxReserveAmmo();	// 0 or -1 = no known carry limit (no clamp); a reserve already above it is only ever lowered
	rounds = tf_survivor_rules::KeptReserve( current, rounds, tf_survivor_rules::UnlimitedReserve( m_pLayer->GetOwnerPhysValue( tf_survivor_rules::kUnlimitedPhysKey )));	// P15cr.4: a survivor's reserve never goes down (server and prediction agree)
	if( rounds < 0 )
		rounds = 0;
	else if( limit > 0 && rounds > limit && rounds > current )
		rounds = limit > current ? limit : current;
	m_pLayer->SetPlayerAmmo( m_iPrimaryAmmoType, rounds );
}

int CBasePlayerGun::RoundsToReload() const
{
	return tf_reload::RoundsToLoad( MagazineSize(), m_fCanChamberRound, m_iClip, ReserveAmmo() );
}

void CBasePlayerGun::CompleteReload()
{
	// P11f: the same arithmetic as when the reload started (the clip does not change in between), with the chamber rule
	const int j = RoundsToReload();
	// Add them to the clip
	SetClip( Clip() + j );
	SetReserveAmmo( ReserveAmmo() - j );
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFRELOAD done clip=%d reserve=%d\n", Clip(), ReserveAmmo());	// P15cr.4: the real values (a survivor's reserve does not go down)
#endif
}

void CBasePlayerGun::StepBurst()
{
	// P12o step 1b: the running burst. One round per command at most (the gap is measured from the previous round's frame).
	switch( tf_trigger::NextBurstStep( m_iBurstLeft, tf_reload_gate::Due( m_flBurstNext ), m_iClip ))
	{
	case tf_trigger::BurstStep::Fire:
	{
		const float late = -m_flBurstNext;
		FireBurstRound();
		--m_iBurstLeft;
		m_flBurstNext = m_iBurstLeft > 0 ? m_pLayer->GetWeaponTimeBase( UsePredicting() ) + TriggerModeDef().burst.laterGap : -0.001f;
		char line[96];
		sprintf_s( line, sizeof( line ), "TFBURST round w=%s left=%d late=%.3f", WeaponLogName(), m_iBurstLeft, late );
		TriggerLog( this, line );
		if( m_iBurstLeft == 0 )
		{
			sprintf_s( line, sizeof( line ), "TFBURST done w=%s", WeaponLogName() );
			TriggerLog( this, line );
		}
		break;
	}
	case tf_trigger::BurstStep::EndEmpty:
		EndBurst( "empty" );	// no dry click (CS weapons.cpp FireRemaining)
		break;
	case tf_trigger::BurstStep::Wait:
		break;
	}
}

void CBasePlayerGun::QueueReloadAfterShot()
{
	// R held in the very frame of the shot: queued (the animation has just started). A dry click starts no animation, so nothing is queued there.
	if( ReloadAnimOver() )
		return;
	const tf_reload_gate::Out out = tf_reload_gate::Decide( { true, m_fReloadQueued != 0, false, m_fInReload != 0 } );
	m_fReloadQueued = out.queued ? 1 : 0;
	if( out.newlyQueued )
	{
		char detail[48];
		sprintf_s( detail, sizeof( detail ), "left=%.3f", m_flShootAnimEnd );
		ReloadQLog( "queued", detail );
	}
}

void CBasePlayerGun::OnDeployed()
{
	EndBurst( "deploy" );			// P12o
	CancelQueuedReload( "deploy" );		// P12i A8/A9: a redeployed weapon carries no queue and no block
	m_flShootAnimEnd = -0.001f;
	RefreshAccuracy( "deploy" );
}

void CBasePlayerGun::OnHolstered()
{
	EndBurst( "holster" );		// P12o: the remaining rounds are never fired (switch, drop, give, death)
	CancelQueuedReload( "holster" );	// P12i A8: any weapon change, drop, death or give cancels a queued reload (switching away and back too)
	m_flShootAnimEnd = -0.001f;		// P12i A9: the shoot animation is gone, no block carries over
	RefreshAccuracy( "holster", false );
}

// ---- P15db.5: the mounted scope (the ACOG) ----
const tf_scope::ScopeDef *CBasePlayerGun::MountedScope() const
{
	if( ScopeItem() == tf_weapon_attach::ItemId::None || tf_scope::GetScope( m_iId ))
		return nullptr;
	return tf_scope::ScopeFor( m_iId, ScopeItem());
}

bool CBasePlayerGun::CanZoomNow() const
{
	return tf_scope::GetScope( m_iId ) != nullptr || MountedScope() != nullptr;
}

bool CBasePlayerGun::IsMountZoomed() const
{
	return MountedScope() && tf_scope_zoom::IsZoomed( *this );
}

bool CBasePlayerGun::MountedScopeSecondary()
{
	const tf_scope::ScopeDef *row = MountedScope();
	if( !row )
		return false;	// AC2: a plain gun's right button does nothing
	tf_scope_zoom::Toggle( *this, *row, m_usMountZoom, (int)ScopeItem());
	return true;
}

void CBasePlayerGun::DropMountZoom( const char *why )
{
	if( MountedScope())
		tf_scope_zoom::Drop( *this, why );
}

void CBasePlayerGun::PrecacheMountZoom()
{
	m_usMountZoom = m_pLayer->PrecacheEvent( TF_WEAPON_EVENT( "scopezoom" ));
}

float CBasePlayerGun::AttachmentWeightKg() const
{
	return tf_weapon_attach::WeightKg( m_attach );
}

void CBasePlayerGun::OnHolsterStart()
{
	DropMountZoom( "holster start" );
	CBaseWeaponContext::OnHolsterStart();
}

void CBasePlayerGun::Holster()
{
	DropMountZoom( "holster" );
	CBaseWeaponContext::Holster();
}

int CBasePlayerGun::DefaultReload( int iClipSize, int iAnim, float fDelay, int body )
{
	// P11f: a reload starts only if it adds at least 1 round and there is reserve (the chamber adds 1 to a non-empty magazine)
	const int reserve = ReserveAmmo();
	if (!tf_reload::CanReload( iClipSize, m_fCanChamberRound, m_iClip, reserve ))
		return FALSE;
#ifndef CLIENT_DLL
	ALERT( at_aiconsole, "TFRELOAD start clip=%d reserve=%d target=%d load=%d\n", m_iClip, reserve,
		tf_reload::ReloadTarget( iClipSize, m_fCanChamberRound, m_iClip ), tf_reload::RoundsToLoad( iClipSize, m_fCanChamberRound, m_iClip, reserve ));
#endif

	bool idleAtEnd = false;
	if( iAnim == tf_weapon_anim::kFromSet )
	{
		// P15p: reload, or reload_empty when the magazine is empty; the reload takes the animation's length (fDelay is the fallback)
		const tf_weapon_anim::Role role = tf_weapon_anim::ReloadRole( m_iClip <= 0 );
		int seq = -1;
		bool fromModel = false;
		const float len = NamedAnimLength( role, &seq, &fromModel );
		if( fromModel )
			fDelay = len;
		iAnim = seq >= 0 ? seq : 0;
		idleAtEnd = true;
		char line[160];
		sprintf_s( line, sizeof( line ), "TFWANIM reload w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::RoleLabel( role ), seq, fDelay, fromModel ? "model" : "fallback" );
		NamedLog( line );
	}

	DropMountZoom( "reload" );	// P15db.5: the AUG A3's ScopedReload point, once the reload is certain to start

	m_pLayer->SetPlayerNextAttackTime(m_pLayer->GetWeaponTimeBase(UsePredicting()) + fDelay);

	//!!UNDONE -- reload sound goes here !!!
	SendWeaponAnim( iAnim, body );

	StartReloadPose( fDelay );	// P13g: every class plays its reload pose, timed to the reload

	m_fInReload = TRUE;
	RefreshAccuracy( "reload" );

	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase(UsePredicting()) + ( idleAtEnd ? fDelay : 3 );
	return TRUE;
}

void CBasePlayerGun::ReloadQLog( const char *what, const char *detail )
{
	char line[256];
#ifdef CLIENT_DLL
	if( !m_pLayer->ShouldRunFuncs() )
		return;
	sprintf_s( line, sizeof( line ), "TFRELOADQ %s w=%s %s t=%.3f side=client\n", what, WeaponLogName(), detail, m_pLayer->GetTime() );
	gEngfuncs.Con_DPrintf( "%s", line );
#else
	CBasePlayerWeapon *ent = m_pLayer->GetWeaponEntity();
	sprintf_s( line, sizeof( line ), "TFRELOADQ %s w=%s %s t=%.3f side=server p=%d\n", what, WeaponLogName(), detail, m_pLayer->GetTime(),
		( ent && ent->m_pPlayer ) ? ent->m_pPlayer->entindex() : 0 );
	ALERT( at_aiconsole, "%s", line );
#endif
}

//=========================================================
// Tactical Force P12o: Burst and the switch_fire_mode command
//=========================================================
void CBasePlayerGun::StartBurst()
{
	const tf_trigger::BurstDef &b = m_triggerDef.burst;
	if( !tf_trigger::IsValidBurst( b ))
		return;
	m_iBurstLeft = b.rounds - 1;
	m_flBurstNext = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + b.firstGap;
	m_flNextPrimaryAttack = GetNextPrimaryAttackDelay( b.cycle );
	char line[96];
	sprintf_s( line, sizeof( line ), "TFBURST start w=%s left=%d", WeaponLogName(), m_iBurstLeft );
	TriggerLog( this, line );
}

void CBasePlayerGun::EndBurst( const char *reason )
{
	const bool wasRunning = m_iBurstLeft > 0;
	m_iBurstLeft = 0;
	m_flBurstNext = -0.001f;
	if( wasRunning )
	{
		char line[96];
		sprintf_s( line, sizeof( line ), "TFBURST end w=%s reason=%s", WeaponLogName(), reason );
		TriggerLog( this, line );
	}
}

bool CBasePlayerGun::ShootAnimOver()
{
	return tf_reload_gate::Due( m_flShootAnimEnd );
}

float CBasePlayerGun::ShootAnimLength( int iAnim, bool *fromModel )
{
	const float len = m_pLayer->GetViewModelSequenceLength( iAnim );
	if( fromModel )
		*fromModel = len >= 0.0f;
	return len >= 0.0f ? len : FallbackShootAnimLength( iAnim );
}

void CBasePlayerGun::SendShootAnim( int iAnim, int body )
{
	SendWeaponAnim( iAnim, body );

	bool fromModel = false;
	const float len = ShootAnimLength( iAnim, &fromModel );
	FinishShootAnim( iAnim, len, fromModel );
}

void CBasePlayerGun::FinishShootAnim( int iAnim, float len, bool fromModel )
{
	m_flShootAnimEnd = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len;

	char line[160];
#ifdef CLIENT_DLL
	if( m_pLayer->ShouldRunFuncs() )
	{
		sprintf_s( line, sizeof( line ), "TFANIM shoot w=%s seq=%d len=%.4f src=%s t=%.3f side=client\n", WeaponLogName(), iAnim, len, fromModel ? "model" : "fallback", m_pLayer->GetTime() );
		gEngfuncs.Con_DPrintf( "%s", line );
	}
#else
	sprintf_s( line, sizeof( line ), "TFANIM shoot w=%s seq=%d len=%.4f src=%s t=%.3f side=server p=%d\n", WeaponLogName(), iAnim, len, fromModel ? "model" : "fallback", m_pLayer->GetTime(),
		m_pLayer->GetWeaponEntity()->m_pPlayer->entindex() );
	ALERT( at_aiconsole, "%s", line );
#endif
	if( m_fReloadQueued )	// A8: a shot does not cancel the queue, it moves it to the end of its own animation
	{
		char detail[48];
		sprintf_s( detail, sizeof( detail ), "left=%.3f", m_flShootAnimEnd );
		ReloadQLog( "moved", detail );
	}
}

int CBasePlayerGun::LastShotAnim() const
{
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( m_iId );
	return row ? row->lastShotAnim : -1;
}

void CBasePlayerGun::CancelQueuedReload( const char *reason )
{
	if( !m_fReloadQueued )
		return;
	m_fReloadQueued = 0;
	char detail[48];
	sprintf_s( detail, sizeof( detail ), "reason=%s", reason );
	ReloadQLog( "cancel", detail );
}

//=========================================================
// Tactical Force P10a: accuracy model glue (the model itself is tf_accuracy.cpp, shared and pure)
//=========================================================
void CBasePlayerGun::SetRateOfFireRange( int minRpm, int maxRpm )
{
	const tf_rate_of_fire::Range r = tf_rate_of_fire::MakeRange( minRpm, maxRpm );
	m_iMinRateOfFire = r.minRpm;
	m_iMaxRateOfFire = r.maxRpm;
}

bool CBasePlayerGun::PickRateOfFire( int roll, const char *why, bool forced )
{
	const tf_rate_of_fire::Range r = RateOfFireRange();
	if( !tf_rate_of_fire::NeedsPick( r, m_iRateOfFire ))
		return false;
	m_iRateOfFire = tf_rate_of_fire::Pick( r, roll );
#ifndef CLIENT_DLL
	CBasePlayerWeapon *ent = m_pLayer->GetWeaponEntity();
	ALERT( at_aiconsole, "TFROF pick w=%s rpm=%d interval=%.4f range=%d-%d src=%s why=%s ent=%d p=%d side=server\n", WeaponLogName(), m_iRateOfFire,
		tf_rate_of_fire::IntervalFor( m_iRateOfFire ), r.minRpm, r.maxRpm, forced ? "forced" : "random", why ? why : "?",
		ent ? ent->entindex() : 0, ( ent && ent->m_pPlayer ) ? ent->m_pPlayer->entindex() : 0 );
#endif
	return true;
}

void CBasePlayerGun::ApplyRateOfFireState( int raw )
{
	const int v = tf_rate_of_fire::FromState( RateOfFireRange(), raw );
#ifdef CLIENT_DLL
	if( v != m_iRateOfFire && m_pLayer->ShouldRunFuncs())
		gEngfuncs.Con_DPrintf( "TFROF net w=%s rpm=%d->%d side=client\n", WeaponLogName(), m_iRateOfFire, v );
#endif
	m_iRateOfFire = v;
}

tf_accuracy::Movement CBasePlayerGun::GetAccuracyMovement() const
{
	tf_accuracy::Movement mv;
	const int flags = m_pLayer->GetPlayerFlags();
	const Vector vel = m_pLayer->GetPlayerVelocity();
	mv.onGround = ( flags & FL_ONGROUND ) != 0;
	mv.ducking = ( flags & FL_DUCKING ) != 0;
	mv.speed2D = sqrtf( vel.x * vel.x + vel.y * vel.y );
	return mv;
}

static bool SpreadLogEnabled( void )
{
#ifdef CLIENT_DLL
	return gEngfuncs.pfnGetCvarFloat( "tf_spread_debug" ) != 0.0f;
#else
	return CVAR_GET_FLOAT( "tf_spread_log" ) != 0.0f;
#endif
}

static void SpreadLogPrint( const char *line )
{
#ifdef CLIENT_DLL
	gEngfuncs.Con_Printf( "%s", line );
#else
	ALERT( at_console, "%s", line );
#endif
}

bool CBasePlayerGun::SpreadLogOn()
{
	return SpreadLogEnabled();
}

void CBasePlayerGun::SpreadLogLine( const char *line )
{
	SpreadLogPrint( line );
}

void CBasePlayerGun::SetAccuracy( float maxAccuracy, float minAccuracy, float drop, float restoreTime, float burstDrop )
{
	m_weaponAccuracy = tf_accuracy::MakeWeaponAccuracy( maxAccuracy, minAccuracy, drop, restoreTime, burstDrop );
	m_fHasAccuracy = true;
}

bool CBasePlayerGun::ZoomedForAccuracy() const
{
	return tf_scope::ScopeFor( m_iId, ScopeItem()) != nullptr && tf_scope_zoom::IsZoomed( *this );
}

tf_accuracy::Optic CBasePlayerGun::ActiveOptic() const
{
	return tf_scope::OpticFor( m_iId, ScopeItem());
}

float CBasePlayerGun::ConsumeShotSpread()
{
	if( !m_fHasAccuracy )
		return 0.0f;

	const tf_accuracy::Movement mv = GetAccuracyMovement();
	const tf_accuracy::Optic optic = ActiveOptic();
	const bool zoomed = ZoomedForAccuracy();
	const bool burst = GetTriggerMode() == tf_trigger::kBurst;
	m_shotLog.before = m_accuracy;
	m_shotLog.mv = mv;
	m_shotLog.zoomed = zoomed;
	m_shotLog.burst = burst;
	m_shotLog.optic = optic;
	m_shotLog.shotPercent = tf_accuracy::ShotAccuracy( m_weaponAccuracy, optic, zoomed, m_accuracy, mv );
	m_shotLog.currentPercent = tf_accuracy::Current( m_weaponAccuracy, optic, zoomed, m_accuracy, mv );
	m_shotLog.capPercent = tf_accuracy::Cap( m_weaponAccuracy, optic, zoomed );
	m_shotLog.penalty = tf_accuracy::MovementPenalty( mv );
	m_shotLog.pending = m_pLayer->ShouldRunFuncs() && SpreadLogEnabled();

	const float spread = tf_accuracy::ConsumeAccuracyShot( m_weaponAccuracy, optic, zoomed, burst, m_accuracy, mv );	// the shot, then the drop (once per shot; a burst round counts too)
	if( m_pLayer->ShouldRunFuncs() )
	{
		m_flLastShotSpread = spread;
		m_uShotCounter++;
	}
#ifndef CLIENT_DLL
	SendAccuracyMessage( spread );
#endif
	return spread;
}

float CBasePlayerGun::BurstRoundSpread()
{
	// P15dg.2: a later round of a burst is a shot like the first: it fires with the accuracy the previous round left (the drop per round: the row's burst drop)
	// R8: recoil is not accuracy: the Counter-Strike kick counts a burst as one shot (its first round), so the shots-fired counter and the time since the shot are left alone
	const int shots = m_accuracy.shots;
	const float age = m_accuracy.age;
	const float spread = ConsumeShotSpread();
	m_accuracy.shots = shots;
	m_accuracy.age = age;
	if( m_shotLog.pending )
		NoteShotResult( Vector( 0, 0, 0 ));	// the bullet's direction is not known here: dx / dy 0
	return spread;
}

void CBasePlayerGun::AdvanceAccuracy( float dt )
{
	if( !m_fHasAccuracy )
		return;
	tf_accuracy::AdvanceAccuracy( m_weaponAccuracy, ActiveOptic(), ZoomedForAccuracy(), m_accuracy, dt, GetAccuracyMovement(),
		tf_accuracy::ReadySeconds( m_flNextPrimaryAttack, dt, BurstRunning()));
}

float CBasePlayerGun::CurrentAccuracyPercent() const
{
	if( !m_fHasAccuracy )
		return 100.0f;
	return tf_accuracy::Current( m_weaponAccuracy, ActiveOptic(), ZoomedForAccuracy(), m_accuracy, GetAccuracyMovement());
}

float CBasePlayerGun::AccuracyRecoveredPercent() const
{
	if( !m_fHasAccuracy )
		return 100.0f;
	return tf_accuracy::RecoveredPercent( m_weaponAccuracy, ActiveOptic(), ZoomedForAccuracy(), m_accuracy, GetAccuracyMovement());
}

matrix3x3 CBasePlayerGun::AimWithError( const matrix3x3 &aim, float spread, uint32_t seed )
{
	if( spread <= 0.0f )
		return aim;
	// the single-bullet distribution (two uniform draws summed, per axis), seeded from the shot's shared seed so the client and the server agree
	const float x = m_pLayer->GetRandomFloat( tf_pellets::AimSeed( seed, 1 ), -0.5f, 0.5f ) + m_pLayer->GetRandomFloat( tf_pellets::AimSeed( seed, 2 ), -0.5f, 0.5f );
	const float y = m_pLayer->GetRandomFloat( tf_pellets::AimSeed( seed, 3 ), -0.5f, 0.5f ) + m_pLayer->GetRandomFloat( tf_pellets::AimSeed( seed, 4 ), -0.5f, 0.5f );
	Vector forward = aim.GetForward() + aim.GetRight() * ( x * spread ) + aim.GetUp() * ( y * spread );
	forward = forward.Normalize();
	Vector right = CrossProduct( forward, aim.GetUp());	// no roll: the turned pattern keeps the view's up
	if( right.Length() < 0.001f )
		right = aim.GetRight();
	right = right.Normalize();
	const Vector up = CrossProduct( right, forward );
	return matrix3x3( forward.x, forward.y, forward.z, right.x, right.y, right.z, up.x, up.y, up.z );
}

void CBasePlayerGun::NoteShotResult( const Vector &dir )
{
	if( !m_shotLog.pending )
		return;
	m_shotLog.pending = false;

	char line[420];
#ifdef CLIENT_DLL
	const int player = 0;
	const char *side = "client";
#else
	const int player = m_pLayer->GetWeaponEntity()->m_pPlayer->entindex();
	const char *side = "server";
#endif
	const char *optic = "none";
	if( m_shotLog.optic.maxBonus > 0.0f )
		optic = tf_weapon_attach::ItemName( ScopeItem());
	const tf_accuracy::AccuracyState &b = m_shotLog.before;
	sprintf_s( line, sizeof( line ), "TFSPREAD %s p=%d w=%s acc=%.2f cur=%.2f cap=%.2f pen=%.0f move=%s zoom=%d optic=%s burst=%d def=%.2f->%.2f idle=%.2f spread=%.4f dx=%.5f dy=%.5f speed=%.1f shots=%d age=%.2f\n",
		side, player, WeaponLogName(), m_shotLog.shotPercent, m_shotLog.currentPercent, m_shotLog.capPercent, m_shotLog.penalty, tf_accuracy::MoveClassName( tf_accuracy::ClassOf( m_shotLog.mv )),
		m_shotLog.zoomed ? 1 : 0, optic, m_shotLog.burst ? 1 : 0, b.deficit, m_accuracy.deficit, b.crouchIdle, m_flLastShotSpread, dir.x, dir.y, m_shotLog.mv.speed2D, b.shots, b.age );
	if( const tf_accuracy::ShotgunPattern *pattern = tf_accuracy::PatternFor( m_iId ))
	{
		// a shotgun: the pellet cone is fixed, the accuracy is an aim error (the spread of the shot) that turns the whole pattern
		const size_t n = strlen( line );
		if( n > 0 && line[n - 1] == '\n' )
			line[n - 1] = '\0';
		sprintf_s( line + strlen( line ), sizeof( line ) - strlen( line ), " cone=%.4f aim=%.4f\n", pattern->cone, m_flLastShotSpread );
	}
	SpreadLogPrint( line );
}

void CBasePlayerGun::RefreshAccuracy( const char *reason, bool notify )
{
	// R6: the deficit survives a deploy, a holster and a reload (a switch never refreshes a gun); only the local shot readout and the client's copy are refreshed
	m_flLastShotSpread = 0.0f;
	if( m_fHasAccuracy && m_pLayer->ShouldRunFuncs() && SpreadLogEnabled() )
	{
		char line[200];
#ifdef CLIENT_DLL
		sprintf_s( line, sizeof( line ), "TFSPREAD client p=0 w=%s event=%s def=%.2f\n", WeaponLogName(), reason, m_accuracy.deficit );
#else
		sprintf_s( line, sizeof( line ), "TFSPREAD server p=%d w=%s event=%s def=%.2f\n", m_pLayer->GetWeaponEntity()->m_pPlayer->entindex(), WeaponLogName(), reason, m_accuracy.deficit );
#endif
		SpreadLogPrint( line );
	}
#ifndef CLIENT_DLL
	if( notify )
		SendAccuracyMessage( 0.0f );
#endif
}

void CBasePlayerGun::SendAccuracyMessage( float lastSpread )
{
	if( !m_fHasAccuracy )
	{
		const tf_accuracy::AccuracyState none = { 0.0f, 0.0f, 0, 0.0f };
		SendAccuracyMessageRaw( none, 0.0f, 0, 0 );	// not a bullet weapon: still tell a non-predicting client which weapon is active
		return;
	}
	SendAccuracyMessageRaw( m_accuracy, lastSpread, (int)ScopeItem(), ZoomedForAccuracy() ? 1 : 0 );
}

int CBasePlayerGun::SendNamedShootAnim( bool lastRound )
{
	const tf_weapon_anim::Role role = tf_weapon_anim::ShootRole( lastRound );
	int seq = -1;
	bool fromModel = false;
	const float len = NamedAnimLength( role, &seq, &fromModel );
	SendWeaponAnim( seq >= 0 ? seq : 0 );
	FinishShootAnim( seq, len, fromModel );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + len;	// the idle ( idle_empty after the last round ) follows the shot animation at once

	char line[160];
	sprintf_s( line, sizeof( line ), "TFWANIM shoot w=%s role=%s seq=%d len=%.4f src=%s", WeaponLogName(), tf_weapon_anim::RoleLabel( role ), seq, len, fromModel ? "model" : "fallback" );
	NamedLog( line );
	return seq;
}

void CBasePlayerGun::NamedWeaponIdle()
{
	if( m_fInReload || m_flTimeWeaponIdle > m_pLayer->GetWeaponTimeBase( UsePredicting() ))
		return;

	const bool empty = IsAnimEmpty();
	const tf_weapon_anim::IdleAction action = tf_weapon_anim::IdleFor( empty, NamedAnims() );
	if( action.kind == tf_weapon_anim::IdleKind::Hold )
		return;	// no idle_empty in the model: the last-shot frame stays (P14i)

	const int seq = NamedAnim( action.role );
	m_flTimeWeaponIdle = m_pLayer->GetWeaponTimeBase( UsePredicting() ) + 60.0f;
	if( seq < 0 )
		return;
	SendWeaponAnim( seq );
	char line[160];
	sprintf_s( line, sizeof( line ), "TFWANIM idle w=%s role=%s seq=%d len=0.0000 src=model", WeaponLogName(), tf_weapon_anim::RoleLabel( action.role ), seq );
	NamedLog( line );
}

