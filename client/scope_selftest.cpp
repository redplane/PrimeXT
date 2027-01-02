/*
scope_selftest.cpp - tf_scope_selftest console command (Tactical Force P11o)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure scope data (tf_scope), the blur and layout maths (scope_math) and the delayed shell queue.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "scope_math.h"
#include "tf_delayed_shells.h"
#include "weapons/tf_scope.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/awp.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/dragunov.h"
#include "weapons/scout.h"
#include "weapons/m4a1.h"
#include "weapons/tf_weapon_attach.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_scoped_weapon.h"
#include "weapons/tf_empty_weapon.h"
#include "client_weapon_layer_impl.h"
#include "weapon_predicting_context.h"
#include <memory>
#include <limits>
#include <math.h>
#include <string.h>

static int g_passed, g_failed;

static void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

static bool Near( float a, float b, float eps = 0.0001f ) { return fabsf( a - b ) <= eps; }

static void TestScope( void )
{
	using namespace tf_scope;
	const float nan = std::numeric_limits<float>::quiet_NaN();

	const ScopeDef *s = ItemScope( tf_weapon_attach::ItemId::Scope8x );	// P15de.1: the Scout's old row is the 8x's
	Check( s && s->zoomFov == 40 && s->hideViewModelZoomed && s->resumeAfterShot && Near( s->blurTapPx, 1.5f ) && GetScope( WEAPON_SCOUT ) == NULL && GetScope( WEAPON_AUGA3 ) == NULL,
		"P15de.1 ItemScope 8x -> FOV 40, hides the view model, drop and resume after a shot (on a bolt action), 1.5 px tap; the Scout and the AUG A3 have no row of their own" );
	Check( GetScope( WEAPON_AWP ) == NULL, "P15dd.3 GetScope AWP -> nullptr (the AWP has no scope of its own)" );
	{	// P15df.1: the 16x row and the level rules
		const ScopeDef *x16 = ItemScope( tf_weapon_attach::ItemId::Scope16x );
		Check( x16 && x16->zoomFov == 40 && x16->zoomFov2 == 20 && x16->hideViewModelZoomed && !x16->resumeAfterShot && !x16->zoomSelectsTier && IsValidRow( *x16 )
			&& !strcmp( x16->reticleSprite, "sprites/weapons/ar-10/scope_ar-10.spr" ) && !strcmp( x16->zoomSound, "weapons/ar-10/zoom_ar-10.wav" ),
			"P15df.1 ItemScope 16x -> FOV 40 then 20, the AR-10 reticle and click, valid" );
		ScopeDef bad = *x16;
		bad.zoomFov2 = 40;
		ScopeDef bad2 = *x16;
		bad2.zoomFov2 = -3;
		Check( !IsValidRow( bad ) && !IsValidRow( bad2 ), "P15df.1 IsValidRow refuses a second level at or above the first, or negative" );
		const ScopeDef *acog = ItemScope( tf_weapon_attach::ItemId::Acog );
		Check( x16 && acog && LevelCount( *x16 ) == 2 && LevelCount( *acog ) == 1 && LevelFov( *x16, 1 ) == 40 && LevelFov( *x16, 2 ) == 20 && LevelFov( *acog, 2 ) == 55 && LevelFov( *x16, 0 ) == 0 && LevelFov( *x16, 3 ) == 0,
			"P15df.1 LevelCount / LevelFov: the 16x has two levels (40, 20), a one-level row answers its FOV" );
		Check( x16 && LevelOf( *x16, 0.0f ) == 0 && LevelOf( *x16, 40.0f ) == 1 && LevelOf( *x16, 31.0f ) == 1 && LevelOf( *x16, 30.0f ) == 2 && LevelOf( *x16, 20.0f ) == 2 && LevelOf( *x16, nan ) == 0 && LevelOf( *x16, 90.0f ) == 0 && acog && LevelOf( *acog, 55.0f ) == 1,
			"P15df.1 LevelOf: 0 -> 0, 40 -> 1, 31 -> 1, 30 -> 2, 20 -> 2, NaN -> 0, 90 -> 0; a one-level row is 1" );
		float c = 0.0f;
		bool cyc = x16 != NULL;
		if( x16 ) { c = NextFov( *x16, c ); cyc = cyc && c == 40.0f; c = NextFov( *x16, c ); cyc = cyc && c == 20.0f; c = NextFov( *x16, c ); cyc = cyc && c == 0.0f; }
		bool same = acog != NULL;
		if( acog )
			for( float f : { 0.0f, 40.0f, 55.0f, 90.0f, 10.0f } )
				same = same && NextFov( *acog, f ) == ToggleFov( f, acog->zoomFov );
		Check( cyc && same, "P15df.1 NextFov: the 16x cycles 0 -> 40 -> 20 -> 0; a one-level row equals ToggleFov" );
	}
	Check( GetScope( WEAPON_HKUSP ) == NULL && GetScope( WEAPON_COLTPYTHON ) == NULL && GetScope( 0 ) == NULL && GetScope( -1 ) == NULL && GetScope( 99 ) == NULL,
		"GetScope 16 / 26 / 0 / -1 / 99 -> nullptr" );

	Check( !IsZoomedFov( 0.0f ) && !IsZoomedFov( 90.0f ) && !IsZoomedFov( 120.0f ) && !IsZoomedFov( -5.0f ) && !IsZoomedFov( nan ), "IsZoomedFov 0, 90, 120, -5, NaN -> false" );
	Check( IsZoomedFov( 40.0f ) && IsZoomedFov( 10.0f ) && IsZoomedFov( 89.9f ), "IsZoomedFov 40, 10, 89.9 -> true" );
	Check( ToggleFov( 0.0f, 40 ) == 40.0f && ToggleFov( 90.0f, 40 ) == 40.0f && ToggleFov( 40.0f, 40 ) == 0.0f && ToggleFov( 10.0f, 40 ) == 0.0f,
		"ToggleFov 0 -> 40, 90 -> 40, 40 -> 0, 10 -> 0 (never a second level)" );

	using tf_accuracy::FireMode;
	Check( AccuracyMode( WEAPON_AWP, false, true ) == FireMode::Primary && AccuracyMode( WEAPON_AWP, true, true ) == FireMode::Primary, "AccuracyMode AWP zoomed -> Primary" );
	Check( AccuracyMode( WEAPON_AWP, false, false ) == FireMode::Secondary && AccuracyMode( WEAPON_AWP, true, false ) == FireMode::Secondary, "AccuracyMode AWP not zoomed -> Secondary (also with secondaryHeld)" );
	Check( AccuracyMode( WEAPON_HKUSP, true, false ) == FireMode::Secondary && AccuracyMode( WEAPON_HKUSP, false, false ) == FireMode::Primary
		&& AccuracyMode( WEAPON_HKUSP, false, true ) == FireMode::Primary, "AccuracyMode USP: secondaryHeld -> Secondary, otherwise Primary (zoom ignored)" );

	const tf_accuracy::Movement still = { true, false, 0.0f }, duckStill = { true, true, 0.0f }, duckRun = { true, true, 200.0f }, edge = { true, false, 10.0f };
	const tf_accuracy::Movement over = { true, false, 10.1f }, scopedMax = { true, false, 150.0f }, run = { true, false, 250.0f };
	const tf_accuracy::Movement airStill = { false, false, 0.0f }, airDuck = { false, true, 0.0f };
	Check( IsSteady( still ) && IsSteady( duckStill ) && IsSteady( duckRun ) && IsSteady( edge ), "IsSteady: still standing, still ducking, ducking at 200 u/s, standing at exactly 10 -> true" );
	Check( !IsSteady( over ) && !IsSteady( scopedMax ) && !IsSteady( run ) && !IsSteady( airStill ) && !IsSteady( airDuck ),
		"IsSteady: standing at 10.1, 150, 250, airborne still, airborne ducking -> false" );
}

// P12q: the rows of the table
static void TestScopeRows( void )
{
	using namespace tf_scope;
	Check( Count() >= 1, "P12q rows: Count() >= 1" );
	bool valid = true, unique = true, found = true;
	for( int i = 0; i < Count(); i++ )
	{
		valid = valid && IsValidRow( At( i ));
		found = found && GetScope( At( i ).weaponId ) == &At( i );
		for( int j = i + 1; j < Count(); j++ )
			unique = unique && At( i ).weaponId != At( j ).weaponId;
	}
	Check( valid, "P12q rows: every row IsValidRow" );
	Check( unique, "P12q rows: weapon ids are unique" );
	Check( found, "P12q rows: GetScope( At( i ).weaponId ) == &At( i )" );

	const ScopeDef *awp = ItemScope( tf_weapon_attach::ItemId::Scope8x );	// P15de.1: the 8x row (the Scout's old row) is the exemplar
	Check( awp && !awp->zoomSelectsTier && !strcmp( awp->reticleSprite, "sprites/weapons/scout/scope_scout.spr" ) && !strcmp( awp->zoomSound, "weapons/scout/zoom_scout.wav" ) && IsValidRow( *ItemScope( tf_weapon_attach::ItemId::Acog )) && ItemScope( tf_weapon_attach::ItemId::None ) == NULL,
		"P12q / P15de.1 rows: the 8x row has the scope_scout.spr reticle and the zoom_scout.wav click (an optic never picks the tier: the gun does); the ACOG row is valid; None has no row" );

	ScopeDef r = *awp;
	Check( IsValidRow( r ), "P12q IsValidRow: a copy of the Scout row is valid" );
	r = *awp; r.zoomFov = 0;
	Check( !IsValidRow( r ), "P12q IsValidRow: FOV 0 -> false" );
	r = *awp; r.zoomFov = 90;
	Check( !IsValidRow( r ), "P12q IsValidRow: FOV 90 -> false" );
	r = *awp; r.blurTapPx = 0.0f;
	Check( !IsValidRow( r ), "P12q IsValidRow: tap 0 -> false" );
	r = *awp; r.hideViewModelZoomed = false;
	Check( !IsValidRow( r ), "P12q IsValidRow: view model not hidden -> false" );
	r = *awp; r.reticleSprite = NULL;
	Check( !IsValidRow( r ), "P12q IsValidRow: null reticle -> false" );
	r = *awp; r.reticleSprite = "";
	Check( !IsValidRow( r ), "P12q IsValidRow: empty reticle -> false" );
	r = *awp; r.zoomSound = NULL;
	Check( !IsValidRow( r ), "P12q IsValidRow: null sound -> false" );
	r = *awp; r.zoomSound = "";
	Check( !IsValidRow( r ), "P12q IsValidRow: empty sound -> false" );
}

// P12q: the resume rule moved to tf_scope; awp:: keeps the names
static void TestDecideZoomResumeMoved( void )
{
	bool same = true;
	for( int m = 0; m < 16; m++ )
	{
		const bool a = ( m & 1 ) != 0, b = ( m & 2 ) != 0, c = ( m & 4 ) != 0, d = ( m & 8 ) != 0;
		same = same && tf_scope::DecideZoomResume( a, b, c, d ) == tf_scope::DecideZoomResume( a, b, c, d );
	}
	Check( same, "P12q DecideZoomResume: the 16 combinations are deterministic (P15dd.3: the awp:: alias is gone)" );
	Check( tf_scope::DecideZoomResume( true, true, false, false ) == tf_scope::ZoomResume::Resume && tf_scope::DecideZoomResume( true, true, true, false ) == tf_scope::ZoomResume::Drop
		&& tf_scope::DecideZoomResume( true, true, true, true ) == tf_scope::ZoomResume::Wait && tf_scope::DecideZoomResume( false, true, false, false ) == tf_scope::ZoomResume::Wait,
		"P12q DecideZoomResume: resume, drop in a reload, wait for a pending reload, wait without the flag" );
}

// P12q: the accuracy tier is a row property
static void TestAccuracyModeRowDriven( void )
{
	using namespace tf_scope;
	using tf_accuracy::FireMode;
	const int kDevId = 31;
	static const ScopeDef noTier = { kDevId, 40, true, false, 1.5f, false, "sprites/dev.spr", "dev.wav" };
	static const ScopeDef tier = { kDevId, 40, true, false, 1.5f, true, "sprites/dev.spr", "dev.wav" };
	Check( GetScope( kDevId ) == NULL, "P12q AccuracyMode: the dev id has no row to begin with" );
	DevSetScopeOverride( kDevId, &noTier );
	Check( GetScope( kDevId ) == &noTier, "P12q AccuracyMode: the override row is found" );
	Check( AccuracyMode( kDevId, true, true ) == FireMode::Secondary && AccuracyMode( kDevId, false, true ) == FireMode::Primary && AccuracyMode( kDevId, false, false ) == FireMode::Primary,
		"P12q AccuracyMode: a row without zoomSelectsTier behaves as an unscoped weapon (secondaryHeld decides, the zoom is ignored)" );
	DevSetScopeOverride( kDevId, &tier );
	Check( AccuracyMode( kDevId, false, true ) == FireMode::Primary && AccuracyMode( kDevId, true, false ) == FireMode::Secondary,
		"P12q AccuracyMode: a row with zoomSelectsTier follows the zoom" );
	DevSetScopeOverride( kDevId, NULL );
	Check( GetScope( kDevId ) == NULL && AccuracyMode( kDevId, true, true ) == FireMode::Secondary, "P12q AccuracyMode: the override is cleared" );
	Check( AccuracyMode( WEAPON_AWP, false, true ) == FireMode::Primary && AccuracyMode( WEAPON_AWP, true, false ) == FireMode::Secondary, "P12q AccuracyMode: the AWP is unchanged" );
}

static void TestReticleSlot( void )
{
	using scope_math::PickReticleSlot;
	const int ids[4] = { 18, 30, 0, 0 };
	const unsigned use[4] = { 5, 9, 0, 0 };
	Check( PickReticleSlot( ids, use, 4, 30 ) == 1 && PickReticleSlot( ids, use, 4, 18 ) == 0, "P12q PickReticleSlot: the slot holding the weapon is returned" );
	Check( PickReticleSlot( ids, use, 4, 42 ) == 2, "P12q PickReticleSlot: a new weapon takes the first empty slot" );
	const int full[3] = { 18, 30, 42 };
	const unsigned fuse[3] = { 7, 3, 9 };
	Check( PickReticleSlot( full, fuse, 3, 77 ) == 1, "P12q PickReticleSlot: a full cache evicts the smallest lastUse" );
	Check( PickReticleSlot( full, fuse, 3, 42 ) == 2, "P12q PickReticleSlot: a hit in a full cache is returned" );
	Check( PickReticleSlot( ids, use, 0, 18 ) == -1 && PickReticleSlot( NULL, use, 4, 18 ) == -1 && PickReticleSlot( ids, NULL, 4, 18 ) == -1, "P12q PickReticleSlot: n = 0 or null -> -1" );
}

// P12q: the shared scoped context, live (needs a map: the constructor precaches events)
static void TestScopedContext( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State sa = State(), sb = State();
	sa.runfuncs = sb.runfuncs = false;
	sa.time = sb.time = 0.0;
	CScoutWeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
	CScoutWeaponContext b( std::make_unique<CClientWeaponLayerImpl>( sb ));
	tf_weapon_attach::Mounted m8;
	m8.item[0] = tf_weapon_attach::ItemId::Scope8x;	// P15de.1: the Scout zooms through its 8x
	a.SetAttachments( m8 );
	b.SetAttachments( m8 );

	a.m_fResumeZoom = 1;
	a.m_kick.pitch = -8.0f;
	a.m_kick.yaw = 1.5f;
	WeaponNetExtra x;
	a.WriteNetExtra( x );
	Check( x.iuser3 == 1 && Near( x.fuser3, -8.0f ) && Near( x.fuser2, 1.5f ), "P12q Scout WriteNetExtra: iuser3 = resume, fuser3 = kick pitch, fuser2 = kick yaw" );
	b.ReadNetExtra( x );
	Check( b.m_fResumeZoom == 1 && Near( b.m_kick.pitch, -8.0f ) && Near( b.m_kick.yaw, 1.5f ), "P12q Scout ReadNetExtra: a second context gets the same resume flag and kick" );

	sa.fov = 40.0f;
	a.Holster();
	Check( sa.fov == 0.0f && a.m_fResumeZoom == 0, "P12q Holster: zoomed FOV 40 -> FOV 0 and resume 0" );

	sa.fov = 0.0f;
	a.m_flNextSecondaryAttack = 0.0f;
	a.SecondaryAttack();
	const bool on = sa.fov == 40.0f && Near( a.m_flNextSecondaryAttack, tf_scope::kToggleDelay );
	a.SecondaryAttack();
	Check( on && sa.fov == 0.0f && a.IsZoomed() == false, "P12q SecondaryAttack: toggles 0 -> 40 -> 0 and sets the next secondary attack +0.3" );
	a.m_fResumeZoom = 1;
	a.SecondaryAttack();
	Check( a.m_fResumeZoom == 0 && a.IsZoomed(), "P12q SecondaryAttack: a manual toggle cancels a pending resume" );
}

// P15k (P15dd.3: the AWP has no zoom resume any more, the bolt-action Scout keeps it): the Scout zoom after the last round. A player's empty weapon is not reloaded by itself, so nothing follows the bolt and the zoom comes back;
// a bot still reloads by itself, so the zoom stays down (the P12i rule). R drops the zoom and reloads.
struct ScoutEmptyProbe : public CScoutWeaponContext
{
	using CScoutWeaponContext::CScoutWeaponContext;
	bool Pending() { return ReloadPending(); }
};

struct ScoutEmptySim
{
	typedef CWeaponPredictingContext::PlayerState State;
	State st;
	std::unique_ptr<ScoutEmptyProbe> w;
	ScoutEmptySim( tf_empty_weapon::Policy policy, int reserve )
	{
		st = State();
		st.runfuncs = false;
		st.time = 0.0;
		st.emptyPolicy = policy;
		w = std::make_unique<ScoutEmptyProbe>( std::make_unique<CClientWeaponLayerImpl>( st ));
		w->m_iPrimaryAmmoType = 0;
		st.ammo[0] = reserve;
		w->m_iClip = 1;
		tf_weapon_attach::Mounted m8;
		m8.item[0] = tf_weapon_attach::ItemId::Scope8x;	// P15de.1: the Scout's old scope is the 8x
		w->SetAttachments( m8 );
		w->m_flNextSecondaryAttack = 0.0f;
		w->SecondaryAttack();	// zoom in: FOV 40
	}
	void Frame( int buttons )
	{
		st.buttons = buttons;
		if( st.nextAttack <= 0.0f )
			w->ItemPostFrame();
		const float dt = 0.01f;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		st.nextAttack -= dt; if( st.nextAttack < -0.001f ) st.nextAttack = -0.001f;
	}
	void Run( int n, int buttons ) { for( int i = 0; i < n; i++ ) Frame( buttons ); }
};

static void TestScopedZoomAfterLastRound( void )
{
	const tf_empty_weapon::Policy player = tf_empty_weapon::kPlayerPolicy, bot = tf_empty_weapon::kBotPolicy;
	{	// player, reserve 10: the last round drops the zoom, the bolt ends, the zoom comes back
		ScoutEmptySim a( player, 10 );
		const bool zoomed = a.st.fov == 40.0f;
		a.w->PrimaryAttack();
		const bool dropped = a.st.fov == 0.0f && a.w->m_fResumeZoom == 1 && a.w->m_iClip == 0;
		a.Run( 300, 0 );
		Check( zoomed && dropped && !a.w->Pending() && a.st.fov == 40.0f && a.w->m_fResumeZoom == 0 && !a.w->m_fInReload && a.w->m_iClip == 0,
			"P15k Scout (moved from the AWP, P15dd.3) player, last round with reserve 10: ReloadPending false, the zoom (FOV 40) resumes at the end of the bolt, no reload by itself" );
		a.Frame( IN_RELOAD );
		a.Frame( 0 );
		Check( a.w->m_fInReload && a.st.fov == 0.0f && a.w->m_fResumeZoom == 0, "P15k Scout (moved from the AWP, P15dd.3) player: R after the resume drops the zoom (FOV 0) and starts the reload" );
	}
	{	// bot, reserve 10: a reload is pending, the zoom stays down and the reload starts by itself
		ScoutEmptySim a( bot, 10 );
		a.w->PrimaryAttack();
		const bool pending = a.w->Pending();
		a.Run( 300, 0 );
		Check( pending && a.w->m_fInReload && a.st.fov == 0.0f, "P15k Scout (moved from the AWP, P15dd.3) bot, last round with reserve 10: ReloadPending true, the zoom stays down, the reload starts by itself" );
	}
	{	// no reserve: the zoom resumes under both policies (nothing to reload)
		ScoutEmptySim p( player, 0 ), b( bot, 0 );
		p.w->PrimaryAttack();
		b.w->PrimaryAttack();
		p.Run( 300, 0 );
		b.Run( 300, 0 );
		Check( !p.w->Pending() && !b.w->Pending() && p.st.fov == 40.0f && b.st.fov == 40.0f && !p.w->m_fInReload && !b.w->m_fInReload,
			"P15k Scout (moved from the AWP, P15dd.3), last round with no reserve: the zoom resumes under the player and the bot policy" );
	}
	{	// a queued reload (R pressed during the bolt) is pending under both policies (P12i unchanged)
		ScoutEmptySim a( player, 10 );
		a.w->PrimaryAttack();
		a.Frame( IN_RELOAD );
		Check( a.w->m_fReloadQueued == 1 && a.w->Pending(), "P15k Scout (moved from the AWP, P15dd.3) player: R during the bolt queues the reload and ReloadPending is true (the zoom waits)" );
	}
}

// P15v (same move): the Scout keeps a round in the chamber (10 + 1). The zoom rules around a reload do not change; R on a full 10 now reloads and drops the zoom.
static void TestAWPChamberReload( void )
{
	const tf_empty_weapon::Policy player = tf_empty_weapon::kPlayerPolicy, bot = tf_empty_weapon::kBotPolicy;
	auto pressR = []( ScoutEmptySim &a ) { a.Frame( IN_RELOAD ); a.Frame( 0 ); };
	{	// 5 + 30, zoomed: R drops the zoom, the reload ends at 11 + 24 and the zoom does not come back by itself
		ScoutEmptySim a( player, 30 );
		a.w->m_iClip = 5;
		pressR( a );
		const bool started = a.w->m_fInReload && a.st.fov == 0.0f && a.w->m_fResumeZoom == 0;
		a.Run( 400, 0 );
		Check( started && !a.w->m_fInReload && a.w->m_iClip == 11 && a.st.ammo[0] == 24 && a.st.fov == 0.0f,
			"P15v Scout (moved from the AWP, P15dd.3) 5 + 30, zoomed: R drops the zoom, the reload ends at 11 + 24, the zoom does not come back" );
	}
	{	// empty: 0 + 30 -> 10 + 20
		ScoutEmptySim a( player, 30 );
		a.w->m_iClip = 0;
		pressR( a );
		a.Run( 400, 0 );
		Check( !a.w->m_fInReload && a.w->m_iClip == 10 && a.st.ammo[0] == 20, "P15v Scout (moved from the AWP, P15dd.3) 0 + 30: the reload fills to 10 (10 + 20), no chambered round from empty" );
	}
	{	// a full 10, zoomed: R loads the chambered round and drops the zoom (like the Dragunov)
		ScoutEmptySim a( player, 30 );
		a.w->m_iClip = 10;
		pressR( a );
		const bool started = a.w->m_fInReload && a.st.fov == 0.0f;
		a.Run( 400, 0 );
		Check( started && a.w->m_iClip == 11 && a.st.ammo[0] == 29 && a.st.fov == 0.0f, "P15v Scout (moved from the AWP, P15dd.3) 10 + 30, zoomed: R reloads 1 round (11 + 29) and drops the zoom" );
	}
	{	// 11: no reload, the zoom stays
		ScoutEmptySim a( player, 30 );
		a.w->m_iClip = 11;
		pressR( a );
		a.Run( 400, 0 );
		Check( !a.w->m_fInReload && a.w->m_iClip == 11 && a.st.ammo[0] == 30 && a.st.fov == 40.0f, "P15v Scout (moved from the AWP, P15dd.3) 11 + 30, zoomed: R does nothing and the zoom stays (FOV 40)" );
	}
	{	// too little reserve: 5 + 3 -> 8 + 0
		ScoutEmptySim a( player, 3 );
		a.w->m_iClip = 5;
		pressR( a );
		a.Run( 400, 0 );
		Check( a.w->m_iClip == 8 && a.st.ammo[0] == 0, "P15v Scout (moved from the AWP, P15dd.3) 5 + 3: the reload adds what is there (8 + 0)" );
	}
	{	// no reserve at 10: nothing to load, no reload, the zoom stays
		ScoutEmptySim a( player, 0 );
		a.w->m_iClip = 10;
		pressR( a );
		Check( !a.w->m_fInReload && a.w->m_iClip == 10 && a.st.fov == 40.0f, "P15v Scout (moved from the AWP, P15dd.3) 10 + 0: no reload, the zoom stays" );
	}
	{	// bot, last round with reserve 10: the zoom stays down, the reload starts by itself and ends at 10 (from empty)
		ScoutEmptySim a( bot, 10 );
		a.w->PrimaryAttack();
		const bool pending = a.w->Pending();
		a.Run( 700, 0 );
		Check( pending && !a.w->m_fInReload && a.w->m_iClip == 10 && a.st.ammo[0] == 0 && a.st.fov == 0.0f,
			"P15v Scout (moved from the AWP, P15dd.3) bot, last round with reserve 10: reload pending, it reloads by itself to 10, the zoom stays down" );
	}
}

// P12r: the AUG A3 row and its live context (the shared scoped behaviour with a row that keeps the zoom through shots)
static void TestAugA3Scope( void )
{
	using namespace tf_scope;
	const ScopeDef *r = ItemScope( tf_weapon_attach::ItemId::Acog );	// P15de.1 (R1): the AUG A3's old row is the ACOG's, byte for byte
	Check( r && r->zoomFov == 55 && r->hideViewModelZoomed && !r->resumeAfterShot && Near( r->blurTapPx, 1.5f ) && !r->zoomSelectsTier,
		"P12r / P15de.1 ACOG row (the old AUG row): FOV 55, view model hidden zoomed, no resume after a shot, tap 1.5, zoomSelectsTier false" );
	Check( r && IsValidRow( *r ) && !strcmp( r->reticleSprite, "sprites/weapons/aug-a3/scope_aug-a3.spr" ) && !strcmp( r->zoomSound, "weapons/aug-a3/zoom_aug-a3.wav" ),
		"P12r / P15de.1 ACOG row: valid, with the AUG A3's reticle and click sound" );
	Check( ToggleFov( 0.0f, r ? r->zoomFov : 55 ) == 55.0f && ToggleFov( 55.0f, 55 ) == 0.0f && IsZoomedFov( 55.0f ), "P12r AUG: ToggleFov 0 -> 55 -> 0, 55 counts as zoomed" );
	bool same = true;
	for( int zoomed = 0; zoomed < 2; zoomed++ )
		for( int held = 0; held < 2; held++ )
			same = same && AccuracyMode( WEAPON_AUGA3, held != 0, zoomed != 0 ) == ( held ? tf_accuracy::FireMode::Secondary : tf_accuracy::FireMode::Primary );
	Check( same, "P12r AccuracyMode AUG: the zoom is ignored (secondaryHeld decides, the non-scoped rule)" );

	typedef CWeaponPredictingContext::PlayerState State;
	State sa = State();
	sa.runfuncs = false;
	sa.time = 0.0;
	CAugA3WeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
	a.m_flNextSecondaryAttack = 0.0f;
	a.SecondaryAttack();
	Check( sa.fov == 0.0f && !a.IsZoomed() && !a.CanZoomNow() && a.Scope() == NULL, "P15de.1 AUG A3: a bare AUG A3's right button does nothing (no built-in scope)" );
	tf_weapon_attach::Mounted ma;
	ma.item[0] = tf_weapon_attach::ItemId::Acog;
	a.SetAttachments( ma );
	a.m_flNextSecondaryAttack = 0.0f;
	a.SecondaryAttack();
	const bool on = sa.fov == 55.0f && a.IsZoomed() && Near( a.m_flNextSecondaryAttack, kToggleDelay );
	a.SecondaryAttack();
	Check( on && sa.fov == 0.0f && !a.IsZoomed(), "P12r AUG SecondaryAttack: toggles 0 -> 55 -> 0 and sets the next secondary attack +0.3" );
	sa.fov = 55.0f;
	a.m_iClip = 30;
	a.PrimaryAttack();
	Check( sa.fov == 55.0f && a.m_fResumeZoom == 0 && a.m_iClip == 29, "P12r AUG: a shot while zoomed keeps FOV 55 and resume 0 (no drop-and-resume)" );
	Check( Near( a.m_flNextPrimaryAttack, 0.135f, 0.001f ), "P12r AUG: the cycle after a zoomed shot is 0.135 s" );
	sa.fov = 0.0f;
	a.m_flNextPrimaryAttack = 0.0f;
	a.PrimaryAttack();
	Check( sa.fov == 0.0f && Near( a.m_flNextPrimaryAttack, 0.0825f, 0.001f ), "P12r AUG: the cycle after an unzoomed shot is 0.0825 s" );
	sa.fov = 55.0f;
	a.m_iClip = 20;
	a.m_iPrimaryAmmoType = 0;
	sa.ammo[0] = 90;
	a.Reload();
	Check( sa.fov == 0.0f && a.m_fInReload && a.m_fResumeZoom == 0, "P12r AUG Reload with rounds missing: FOV 0, resume 0" );
	sa.fov = 55.0f;
	a.Holster();
	Check( sa.fov == 0.0f, "P12r AUG Holster: FOV 0" );
	CAugA3WeaponContext b( std::make_unique<CClientWeaponLayerImpl>( sa ));
	WeaponNetExtra x;
	a.m_iKickDirection = 1;
	a.WriteNetExtra( x );
	b.ReadNetExtra( x );
	Check( x.fuser2 == 1.0f && b.m_iKickDirection == 1 && b.m_fResumeZoom == 0, "P12r AUG net extra: the kick direction 1 round-trips, resume stays 0" );
}

// P12s, P15df.2: the AR-10 has no built-in scope (no row of its own): bare it cannot zoom; the ACOG, the 8x and the 16x zoom it; it is semi-automatic, so a shot keeps the zoom at either level
static void TestAR10Scope( void )
{
	using namespace tf_scope;
	using tf_weapon_attach::ItemId;
	Check( GetScope( WEAPON_AR10 ) == NULL && IsZoomTierMount( WEAPON_AR10 ) && !IsBoltActionMount( WEAPON_AR10 ) && TierFollowsZoom( WEAPON_AR10, ItemId::None ) && TierFollowsZoom( WEAPON_AR10, ItemId::Scope16x )
		&& !ResumesAfterShot( WEAPON_AR10, ItemId::Scope16x ) && !ResumesAfterShot( WEAPON_AR10, ItemId::Acog ) && ScopeFor( WEAPON_AR10, ItemId::None ) == NULL && ScopeFor( WEAPON_AR10, ItemId::Scope16x ) == ItemScope( ItemId::Scope16x ),
		"P15df.2 AR-10: no own scope row; a zoom-tier gun (not a bolt action), the zoom picks the tier with any optic, a shot never drops the zoom; the optic's row is its scope" );
	bool tier = true;
	for( int held = 0; held < 2; held++ )
		for( ItemId it : { ItemId::None, ItemId::Acog, ItemId::Scope8x, ItemId::Scope16x } )
			tier = tier && AccuracyModeFor( WEAPON_AR10, it, held != 0, true ) == tf_accuracy::FireMode::Primary && AccuracyModeFor( WEAPON_AR10, it, held != 0, false ) == tf_accuracy::FireMode::Secondary;
	Check( tier && AccuracyMode( WEAPON_AR10, false, true ) == tf_accuracy::FireMode::Primary && AccuracyMode( WEAPON_AR10, true, false ) == tf_accuracy::FireMode::Secondary,
		"P12s / P15df.2 AccuracyMode AR-10: zoomed -> Primary (scoped tiers), unzoomed or bare -> Secondary, secondaryHeld ignored, with every optic" );

	typedef CWeaponPredictingContext::PlayerState State;
	auto mount = []( CBasePlayerGun &w, ItemId item ) { tf_weapon_attach::Mounted m; m.item[0] = item; w.SetAttachments( m ); };
	{	// bare: the right button does nothing, the hip crosshair shows, the bare tier
		State sa = State(); sa.runfuncs = false; sa.time = 0.0;
		CAR10WeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
		a.m_flNextSecondaryAttack = 0.0f;
		for( int i = 0; i < 3; i++ ) a.SecondaryAttack();
		Check( sa.fov == 0.0f && !a.IsZoomed() && !a.CanZoomNow() && a.Scope() == NULL && a.m_flNextSecondaryAttack == 0.0f && !a.IsAimingScoped(), "P15df.2 AR-10: a bare AR-10's right button does nothing (no zoom, no delay)" );
		a.m_iClip = 30;
		a.PrimaryAttack();
		Check( sa.fov == 0.0f && a.m_iClip == 29 && Near( a.m_flNextPrimaryAttack, 0.25f, 0.001f ), "P15df.2 AR-10: a bare AR-10 fires (the cycle is 0.25 s)" );
		Check( Near( a.GetSpeedPenalty(), tf_speed::PenaltyFromWeight( 3.9f ), 0.01f ), "P15df.2 AR-10: the bare AR-10 weighs 3.9 kg" );
	}
	const struct { ItemId item; float fov1; float fov2; const char *name; } optics[] = {
		{ ItemId::Acog, 55.0f, 0.0f, "ACOG" }, { ItemId::Scope8x, 40.0f, 0.0f, "8x" }, { ItemId::Scope16x, 40.0f, 20.0f, "16x" } };
	for( const auto &o : optics )
	{
		State sa = State(); sa.runfuncs = false; sa.time = 0.0;
		CAR10WeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
		mount( a, o.item );
		a.m_flNextSecondaryAttack = 0.0f;
		a.SecondaryAttack();
		bool ok = sa.fov == o.fov1 && a.IsZoomed() && Near( a.m_flNextSecondaryAttack, kToggleDelay );
		if( o.fov2 > 0.0f ) { a.m_flNextSecondaryAttack = 0.0f; a.SecondaryAttack(); ok = ok && sa.fov == o.fov2; }
		a.m_iClip = 30;
		a.PrimaryAttack();
		ok = ok && sa.fov == ( o.fov2 > 0.0f ? o.fov2 : o.fov1 ) && a.m_fResumeZoom == 0 && a.m_iClip == 29;	// a shot keeps the zoom at either level
		a.m_flNextSecondaryAttack = 0.0f;
		a.SecondaryAttack();
		if( o.fov2 > 0.0f ) { ok = ok && sa.fov == 0.0f; }
		char line[160];
		snprintf( line, sizeof( line ), "P15df.2 AR-10 + %s: the right button zooms%s, a shot keeps the zoom, the last press unzooms", o.name, o.fov2 > 0.0f ? " 40 -> 20" : "" );
		Check( ok, line );
	}
	{	// the speed with the 16x: 3.9 + 0.6 = today's 4.5 kg; zoomed 0.85 x
		State sa = State(); sa.runfuncs = false; sa.time = 0.0;
		CAR10WeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
		mount( a, ItemId::Scope16x );
		sa.fov = 40.0f;
		Check( Near( a.GetSpeedPenalty(), 36.453f, 0.01f ), "P15df.2 AR-10 + 16x: GetSpeedPenalty is 36.5 while zoomed (111.0 u/s, today's AR-10)" );
		sa.fov = 0.0f;
		Check( Near( a.GetSpeedPenalty(), 16.857f, 0.01f ), "P15df.2 AR-10 + 16x: GetSpeedPenalty is 16.9 while not zoomed (130.6 u/s, today's AR-10)" );
		sa.fov = 20.0f;
		a.m_iClip = 20;
		a.m_iPrimaryAmmoType = 0;
		sa.ammo[0] = 90;
		a.Reload();
		Check( sa.fov == 0.0f && a.m_fInReload && a.m_fResumeZoom == 0, "P15df.2 AR-10 + 16x: a reload from level 2 gives FOV 0, resume 0" );
		sa.fov = 40.0f;
		a.Holster();
		Check( sa.fov == 0.0f, "P15df.2 AR-10 + 16x: a holster gives FOV 0" );
	}
}

// P13d, P15df.3: the Dragunov has no built-in scope (no row of its own): bare it cannot zoom; the ACOG, the 8x and the 16x zoom it; it is semi-automatic, so a shot keeps the zoom at either level
static void TestDragunovScope( void )
{
	using namespace tf_scope;
	using tf_weapon_attach::ItemId;
	Check( GetScope( WEAPON_DRAGUNOV ) == NULL && IsZoomTierMount( WEAPON_DRAGUNOV ) && !IsBoltActionMount( WEAPON_DRAGUNOV ) && TierFollowsZoom( WEAPON_DRAGUNOV, ItemId::None ) && TierFollowsZoom( WEAPON_DRAGUNOV, ItemId::Scope16x )
		&& !ResumesAfterShot( WEAPON_DRAGUNOV, ItemId::Scope16x ) && !ResumesAfterShot( WEAPON_DRAGUNOV, ItemId::Acog ) && ScopeFor( WEAPON_DRAGUNOV, ItemId::None ) == NULL && ScopeFor( WEAPON_DRAGUNOV, ItemId::Scope16x ) == ItemScope( ItemId::Scope16x ),
		"P15df.3 Dragunov: no own scope row; a zoom-tier gun (not a bolt action), the zoom picks the tier with any optic, a shot never drops the zoom; the optic's row is its scope" );
	bool noRows = true;
	for( int id = 0; id < 64; id++ )
		noRows = noRows && ( id == 60 /* WEAPON_TF_METER */ || GetScope( id ) == NULL );
	Check( noRows, "P15df.3: no real weapon id has a scope row of its own (every scope is an optic; only the test-build meter has a row)" );
	bool tier = true;
	for( int held = 0; held < 2; held++ )
		for( ItemId it : { ItemId::None, ItemId::Acog, ItemId::Scope8x, ItemId::Scope16x } )
			tier = tier && AccuracyModeFor( WEAPON_DRAGUNOV, it, held != 0, true ) == tf_accuracy::FireMode::Primary && AccuracyModeFor( WEAPON_DRAGUNOV, it, held != 0, false ) == tf_accuracy::FireMode::Secondary;
	Check( tier && AccuracyMode( WEAPON_DRAGUNOV, false, true ) == tf_accuracy::FireMode::Primary && AccuracyMode( WEAPON_DRAGUNOV, true, false ) == tf_accuracy::FireMode::Secondary,
		"P13d / P15df.3 AccuracyMode Dragunov: zoomed -> Primary (scoped tiers), unzoomed or bare -> Secondary, secondaryHeld ignored, with every optic" );

	typedef CWeaponPredictingContext::PlayerState State;
	auto mount = []( CBasePlayerGun &w, ItemId item ) { tf_weapon_attach::Mounted m; m.item[0] = item; w.SetAttachments( m ); };
	{	// bare: the right button does nothing, the hip crosshair shows, the bare tier
		State sa = State(); sa.runfuncs = false; sa.time = 0.0;
		CDragunovWeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
		a.m_flNextSecondaryAttack = 0.0f;
		for( int i = 0; i < 3; i++ ) a.SecondaryAttack();
		Check( sa.fov == 0.0f && !a.IsZoomed() && !a.CanZoomNow() && a.Scope() == NULL && a.m_flNextSecondaryAttack == 0.0f && !a.IsAimingScoped(), "P15df.3 Dragunov: a bare Dragunov's right button does nothing (no zoom, no delay)" );
		a.m_iClip = 10;
		a.PrimaryAttack();
		Check( sa.fov == 0.0f && a.m_iClip == 9 && Near( a.m_flNextPrimaryAttack, 0.25f, 0.001f ), "P15df.3 Dragunov: a bare Dragunov fires (the cycle is 0.25 s)" );
		Check( Near( a.GetSpeedPenalty(), tf_speed::PenaltyFromWeight( 4.1f ), 0.01f ), "P15df.3 Dragunov: the bare Dragunov weighs 4.1 kg" );
	}
	const struct { ItemId item; float fov1; float fov2; const char *name; } optics[] = {
		{ ItemId::Acog, 55.0f, 0.0f, "ACOG" }, { ItemId::Scope8x, 40.0f, 0.0f, "8x" }, { ItemId::Scope16x, 40.0f, 20.0f, "16x" } };
	for( const auto &o : optics )
	{
		State sa = State(); sa.runfuncs = false; sa.time = 0.0;
		CDragunovWeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
		mount( a, o.item );
		a.m_flNextSecondaryAttack = 0.0f;
		a.SecondaryAttack();
		bool ok = sa.fov == o.fov1 && a.IsZoomed() && Near( a.m_flNextSecondaryAttack, kToggleDelay );
		if( o.fov2 > 0.0f ) { a.m_flNextSecondaryAttack = 0.0f; a.SecondaryAttack(); ok = ok && sa.fov == o.fov2; }
		a.m_iClip = 10;
		a.PrimaryAttack();
		ok = ok && sa.fov == ( o.fov2 > 0.0f ? o.fov2 : o.fov1 ) && a.m_fResumeZoom == 0 && a.m_iClip == 9;	// a shot keeps the zoom at either level
		a.m_flNextSecondaryAttack = 0.0f;
		a.SecondaryAttack();
		if( o.fov2 > 0.0f ) { ok = ok && sa.fov == 0.0f; }
		char line[160];
		snprintf( line, sizeof( line ), "P15df.3 Dragunov + %s: the right button zooms%s, a shot keeps the zoom, the last press unzooms", o.name, o.fov2 > 0.0f ? " 40 -> 20" : "" );
		Check( ok, line );
	}
	{	// the speed with the 16x: 4.1 + 0.6 = today's 4.5 kg; zoomed 0.85 x
		State sa = State(); sa.runfuncs = false; sa.time = 0.0;
		CDragunovWeaponContext a( std::make_unique<CClientWeaponLayerImpl>( sa ));
		mount( a, ItemId::Scope16x );
		sa.fov = 40.0f;
		Check( Near( a.GetSpeedPenalty(), 37.090f, 0.01f ), "P15df.3 Dragunov + 16x: GetSpeedPenalty is 36.5 while zoomed (110.4 u/s, today's Dragunov)" );
		sa.fov = 0.0f;
		Check( Near( a.GetSpeedPenalty(), 17.606f, 0.01f ), "P15df.3 Dragunov + 16x: GetSpeedPenalty is 16.9 while not zoomed (129.9 u/s, today's Dragunov)" );
		sa.fov = 20.0f;
		a.m_iClip = 5;
		a.m_iPrimaryAmmoType = 0;
		sa.ammo[0] = 90;
		a.Reload();
		Check( sa.fov == 0.0f && a.m_fInReload && a.m_fResumeZoom == 0, "P15df.3 Dragunov + 16x: a reload from level 2 gives FOV 0, resume 0" );
		sa.fov = 40.0f;
		a.Holster();
		Check( sa.fov == 0.0f, "P15df.3 Dragunov + 16x: a holster gives FOV 0" );
	}
}

// P15ap: the Scout row (the AWP's row with FOV 40, its own reticle and click: one zoom level) and the live context
static void TestScoutScopeRow( void )
{
	using namespace tf_scope;
	const ScopeDef *r = ItemScope( tf_weapon_attach::ItemId::Scope8x );	// P15de.1 (R2): the Scout's old row is the 8x's
	Check( r && r->zoomFov == 40 && r->hideViewModelZoomed && r->resumeAfterShot && Near( r->blurTapPx, 1.5f ) && TierFollowsZoom( WEAPON_SCOUT, tf_weapon_attach::ItemId::Scope8x ),
		"P15ap / P15de.1 8x row: FOV 40, view model hidden zoomed, drop and resume after a shot, tap 1.5; the Scout's tier follows the zoom" );
	Check( r && IsValidRow( *r ) && !strcmp( r->reticleSprite, "sprites/weapons/scout/scope_scout.spr" ) && !strcmp( r->zoomSound, "weapons/scout/zoom_scout.wav" ),
		"P15ap / P15de.1 8x row: valid, with the Scout's reticle and click sound" );
	float f = ToggleFov( 0.0f, 40 );
	const float f2 = ToggleFov( f, 40 );
	const float f3 = ToggleFov( f2, 40 );
	Check( f == 40.0f && f2 == 0.0f && f3 == 40.0f, "P15ap Scout one zoom level: 0 -> 40 -> 0 -> 40, never 15" );
	bool tier = true;
	for( int held = 0; held < 2; held++ )
		tier = tier && AccuracyMode( WEAPON_SCOUT, held != 0, true ) == tf_accuracy::FireMode::Primary && AccuracyMode( WEAPON_SCOUT, held != 0, false ) == tf_accuracy::FireMode::Secondary;
	Check( tier, "P15ap AccuracyMode Scout: zoomed -> Primary (scoped tiers), unzoomed -> Secondary, secondaryHeld ignored" );
}

// P15ap: the case of the round that empties the magazine stays in the chamber (the human's shoot_empty has no bolt cycle): no shell then
static void TestScoutShellRule( void )
{
	Check( scout::QueuesShell( false ) && !scout::QueuesShell( true ), "P15ap Scout shell rule: a normal round queues its shell, the round that empties the magazine does not" );
}

struct ScoutSim
{
	typedef CWeaponPredictingContext::PlayerState State;
	State st;
	std::unique_ptr<CScoutWeaponContext> w;
	ScoutSim( int clip, int reserve )
	{
		st = State();
		st.runfuncs = false;
		st.time = 0.0;
		st.emptyPolicy = tf_empty_weapon::kPlayerPolicy;
		w = std::make_unique<CScoutWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( st ));
		w->m_iPrimaryAmmoType = 0;
		st.ammo[0] = reserve;
		w->m_iClip = clip;
		w->m_flNextSecondaryAttack = 0.0f;
		tf_weapon_attach::Mounted m8;
		m8.item[0] = tf_weapon_attach::ItemId::Scope8x;	// P15de.1: the Scout of these checks carries the 8x (its old scope)
		w->SetAttachments( m8 );
	}
	void Frame( int buttons )
	{
		st.buttons = buttons;
		if( st.nextAttack <= 0.0f )
			w->ItemPostFrame();
		const float dt = 0.01f;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		st.nextAttack -= dt; if( st.nextAttack < -0.001f ) st.nextAttack = -0.001f;
	}
	void Run( int n, int buttons ) { for( int i = 0; i < n; i++ ) Frame( buttons ); }
	void PressR() { Frame( IN_RELOAD ); Frame( 0 ); }
};

static void TestScoutContext( void )
{
	{	// bolt action: one round per press, a held trigger fires once, the next press at 1.25 s
		ScoutSim s( 10, 30 );
		s.w->PrimaryAttack();
		Check( s.w->m_iClip == 9 && Near( s.w->m_flNextPrimaryAttack, SCOUT_CYCLE_TIME, 0.001f ) && Near( s.w->m_flNextSecondaryAttack, SCOUT_CYCLE_TIME, 0.001f ),
			"P15ap Scout PrimaryAttack: one round, both next-attack times 1.25 s" );
		s.Run( 100, IN_ATTACK );
		const int heldClip = s.w->m_iClip;
		s.Run( 10, 0 );
		s.Run( 10, IN_ATTACK );
		Check( heldClip == 9 && s.w->m_iClip == 9, "P15ap Scout: a held trigger fires once; no second round before 1.25 s" );
		s.Run( 40, 0 );
		s.Run( 5, IN_ATTACK );
		Check( s.w->m_iClip == 8, "P15ap Scout: the next press after the 1.25 s cycle fires" );
	}
	{	// modes: Semi only
		ScoutSim s( 10, 30 );
		Check( s.w->UsesNamedAnims() && s.w->TriggerModeDef().supported == tf_trigger::kSemi && s.w->GetTriggerMode() == tf_trigger::kSemi, "P15ap Scout: Semi only, born Semi, named set" );
	}
	{	// the round that empties the magazine; a dry click once per press 0.2 s
		ScoutSim s( 1, 0 );
		s.w->PrimaryAttack();
		Check( s.w->m_iClip == 0, "P15ap Scout: the last round empties the magazine" );
		s.Run( 200, 0 );
		s.w->m_fFireOnEmpty = 1;
		s.w->PrimaryAttack();
		Check( s.w->m_iClip == 0 && Near( s.w->m_flNextPrimaryAttack, SCOUT_DRY_DELAY, 0.001f ), "P15ap Scout: a dry click at clip 0 delays the next attack 0.2 s and fires nothing" );
	}
	{	// zoom: a scoped shot drops the zoom and arms the resume; it comes back after the 1.25 s bolt
		ScoutSim s( 10, 30 );
		s.w->SecondaryAttack();
		const bool zoomed = s.st.fov == 40.0f;
		s.w->PrimaryAttack();
		const bool dropped = s.st.fov == 0.0f && s.w->m_fResumeZoom == 1;
		s.Run( 60, 0 );
		const bool stillDown = s.st.fov == 0.0f;
		s.Run( 100, 0 );
		Check( zoomed && dropped && stillDown && s.st.fov == 40.0f && s.w->m_fResumeZoom == 0, "P15ap Scout: a scoped shot drops the zoom, it resumes (FOV 40) when the bolt cycle is over, not before" );
	}
	{	// reload: with rounds left 11 (reload), from empty 10 (reload_empty); full or no reserve does nothing and keeps the zoom
		ScoutSim a( 5, 30 );
		a.PressR();
		const bool started = a.w->m_fInReload;
		a.Run( 400, 0 );
		Check( started && a.w->m_iClip == 11 && a.st.ammo[0] == 24, "P15ap Scout tactical reload: clip 5 -> 11 (10 + the chambered round), reserve 30 -> 24" );
		ScoutSim e( 0, 30 );
		e.PressR();
		e.Run( 400, 0 );
		Check( e.w->m_iClip == 10 && e.st.ammo[0] == 20, "P15ap Scout empty reload: clip 0 -> 10, reserve 30 -> 20" );
		ScoutSim f( 11, 30 );
		f.w->SecondaryAttack();
		f.PressR();
		f.Run( 400, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 11 && f.st.ammo[0] == 30 && f.st.fov == 40.0f, "P15ap Scout: no reload at 11, the zoom stays" );
		ScoutSim n( 10, 0 );
		n.w->SecondaryAttack();
		n.PressR();
		Check( !n.w->m_fInReload && n.w->m_iClip == 10 && n.st.fov == 40.0f, "P15ap Scout: no reload without a reserve, the zoom stays" );
		ScoutSim z( 5, 30 );
		z.w->SecondaryAttack();
		z.PressR();
		Check( z.w->m_fInReload && z.st.fov == 0.0f && z.w->m_fResumeZoom == 0, "P15ap Scout: a reload while zoomed drops the zoom" );
	}
	{	// kick: the AWP curve, over before the bolt ends; round trip through the net extra with the resume flag; holster clears it
		ScoutSim s( 10, 30 );
		s.w->PrimaryAttack();
		Check( tf_recoil::Active( s.w->m_kick ) && Near( s.w->m_kick.pitch, SCOUT_KICK_PITCH, 0.01f ) && fabsf( s.w->m_kick.yaw ) <= SCOUT_KICK_YAW_MAX + 0.01f, "P15ap Scout: a shot starts the kick (pitch -8, yaw within 1.5)" );
		float p = 0.0f, y = 0.0f, p0 = 0.0f, y0 = 0.0f, pEnd = 1.0f, yEnd = 1.0f;
		tf_recoil::Offset( scout::kKick, s.w->m_kick, 0.0f, p0, y0 );
		tf_recoil::Offset( scout::kKick, s.w->m_kick, SCOUT_KICK_RISE, p, y );
		tf_recoil::Offset( scout::kKick, s.w->m_kick, SCOUT_KICK_TIME, pEnd, yEnd );
		Check( Near( p0, 0.0f ) && Near( p, SCOUT_KICK_PITCH, 0.05f ) && Near( pEnd, 0.0f ) && Near( yEnd, 0.0f ) && SCOUT_KICK_TIME < SCOUT_CYCLE_TIME, "P15ap Scout kick curve: 0 at the shot, the peak at 0.03 s, 0 at 1.20 s, before the bolt ends" );
		WeaponNetExtra x;
		s.w->m_fResumeZoom = 1;
		s.w->WriteNetExtra( x );
		ScoutSim t( 10, 30 );
		t.w->ReadNetExtra( x );
		Check( x.iuser3 == 1 && Near( x.fuser3, s.w->m_kick.pitch ) && Near( x.fuser2, s.w->m_kick.yaw ) && t.w->m_fResumeZoom == 1 && Near( t.w->m_kick.pitch, s.w->m_kick.pitch ) && Near( t.w->m_kick.yaw, s.w->m_kick.yaw ),
			"P15ap Scout WriteNetExtra / ReadNetExtra: the kick and the resume flag round-trip" );
		s.w->Holster();
		Check( !tf_recoil::Active( s.w->m_kick ), "P15ap Scout Holster clears the kick" );
	}
	{	// speed: 3.6 kg, 0.85 x while zoomed (134.0 u/s in hand, 113.9 zoomed)
		ScoutSim s( 10, 30 );
		const float hand = tf_speed::kBaseMaxSpeed - s.w->GetSpeedPenalty();
		s.w->SecondaryAttack();
		const float zoomedSpeed = tf_speed::kBaseMaxSpeed - s.w->GetSpeedPenalty();
		Check( Near( hand, 134.0f, 0.1f ) && Near( zoomedSpeed, 113.9f, 0.1f ) && zoomedSpeed > tf_speed::kRunThreshold, "P15ap Scout speed: 134.0 u/s in hand, 113.9 u/s zoomed (P15dd.2: 0.85 x, above the run threshold)" );
	}
}

static void TestOpticAccuracy( void )
{
	using namespace tf_scope;
	using tf_weapon_attach::ItemId;
	const ScopeDef *acog = ItemScope( ItemId::Acog ), *x8 = ItemScope( ItemId::Scope8x ), *x16 = ItemScope( ItemId::Scope16x );
	const tf_accuracy::Optic a = OpticFor( WEAPON_M4A1, ItemId::Acog ), b = OpticFor( WEAPON_AWP, ItemId::Scope8x ), c = OpticFor( WEAPON_AR10, ItemId::Scope16x );
	Check( acog && x8 && x16 && Near( a.maxBonus, 10.0f ) && Near( a.dropCut, 0.20f ) && Near( b.maxBonus, 15.0f ) && Near( b.dropCut, 0.30f ) && Near( c.maxBonus, 20.0f ) && Near( c.dropCut, 0.40f ),
		"P15dg.1 OpticFor: ACOG +10 / 20 %, 8x +15 / 30 %, 16x +20 / 40 %" );
	const tf_accuracy::Optic none = OpticFor( WEAPON_M4A1, ItemId::None ), own = OpticFor( WEAPON_TF_METER, ItemId::Scope16x );
	Check( Near( none.maxBonus, 0.0f ) && Near( none.dropCut, 0.0f ) && Near( own.maxBonus, kOwnScopeOptic.maxBonus ) && Near( own.dropCut, kOwnScopeOptic.dropCut ) && Near( kOwnScopeOptic.maxBonus, 10.0f ) && Near( kOwnScopeOptic.dropCut, 0.20f ),
		"P15dg.1 OpticFor: no item = no optic; a gun with a scope row of its own (the meter) counts as the ACOG whatever the item" );
}

static void TestScopeMath( void )
{
	using namespace scope_math;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float tf = 0.15f;

	Check( StepBlurAmount( 1.0f, false, false, 0.016f, tf ) == 0.0f && StepBlurAmount( 0.4f, false, true, 0.0f, tf ) == 0.0f, "StepBlurAmount: not zoomed -> 0 at once" );
	Check( Near( StepBlurAmount( 1.0f, true, true, 0.075f, tf ), 0.5f ) && StepBlurAmount( 1.0f, true, true, 1.0f, tf ) == 0.0f, "StepBlurAmount: zoomed steady from 1: 0.075 s -> 0.5, 1 s -> 0 (floor)" );
	Check( Near( StepBlurAmount( 0.0f, true, false, 0.075f, tf ), 0.5f ) && StepBlurAmount( 0.0f, true, false, 1.0f, tf ) == 1.0f, "StepBlurAmount: zoomed moving from 0: 0.075 s -> 0.5, 1 s -> 1 (cap)" );
	Check( StepBlurAmount( 0.3f, true, false, 0.0f, tf ) == 0.3f && StepBlurAmount( 0.3f, true, false, -1.0f, tf ) == 0.3f && StepBlurAmount( 0.3f, true, false, nan, tf ) == 0.3f
		&& StepBlurAmount( 0.3f, true, true, std::numeric_limits<float>::infinity(), tf ) == 0.3f, "StepBlurAmount: dt 0, -1, NaN, inf -> unchanged" );
	Check( StepBlurAmount( 0.3f, true, false, 0.016f, 0.0f ) == 1.0f && StepBlurAmount( 0.7f, true, true, 0.016f, 0.0f ) == 0.0f, "StepBlurAmount: fade time 0 jumps to the target" );
	Check( StepBlurAmount( nan, true, false, 0.0f, tf ) == 0.0f && StepBlurAmount( 5.0f, true, false, 0.0f, tf ) == 1.0f, "StepBlurAmount: a NaN amount counts as 0, an amount above 1 is clamped" );
	float a = 0.0f, b = 0.0f;
	a = StepBlurAmount( a, true, false, 0.06f, tf );
	for( int i = 0; i < 10; i++ )
		b = StepBlurAmount( b, true, false, 0.006f, tf );
	Check( Near( a, b, 1e-5f ), "StepBlurAmount: 1 x 0.06 s equals 10 x 0.006 s (frame-rate independent)" );

	Check( BlurLevel( 0.0f ) == 0 && BlurLevel( 1.0f ) == kBlurLevels - 1 && BlurLevel( 0.5f ) == 3 && BlurLevel( 0.1f ) == 1 && BlurLevel( 0.09f ) == 0,
		"BlurLevel: 0 -> 0, 1 -> the last level, 0.5 -> 3, rounded" );
	Check( BlurLevel( -1.0f ) == 0 && BlurLevel( 7.0f ) == kBlurLevels - 1 && BlurLevel( nan ) == 0 && BlurLevel( std::numeric_limits<float>::infinity() ) == 0,
		"BlurLevel: below 0 -> 0, above 1 -> the last level, NaN and inf -> 0" );
	Check( Near( SigmaFraction( 1.5f ) * 1080.0f, 5.0f ) && Near( SigmaFraction( 3.0f ) * 1080.0f, 10.0f ) && SigmaFraction( 0.0f ) == 0.0f
		&& SigmaFraction( -2.0f ) == 0.0f && SigmaFraction( nan ) == 0.0f, "SigmaFraction: the table tap 1.5 -> 5 px at 1080 lines, scales with the tap, non-positive or NaN -> 0" );
	Check( Near( BlurFeather( 5.0f / 1080.0f ), 0.01667f, 1e-4f ) && BlurFeather( 0.0f ) == 0.0f && BlurFeather( nan ) == 0.0f, "BlurFeather: 5 px at 1080 lines -> 0.0167 unit, 0 -> 0" );

	// BlurAlpha: a gaussian of an 8 bit mask
	unsigned char src[9 * 9], dst[9 * 9], tmp[9 * 9];
	memset( src, 0, sizeof( src ));
	src[4 * 9 + 4] = 255;
	Check( BlurAlpha( src, dst, tmp, 9, 9, 0.0f ) && !memcmp( src, dst, sizeof( src )), "BlurAlpha: sigma 0 copies" );
	Check( BlurAlpha( src, dst, tmp, 9, 9, nan ) && !memcmp( src, dst, sizeof( src )), "BlurAlpha: NaN sigma copies" );
	Check( BlurAlpha( src, dst, tmp, 9, 9, 1.0f ) && dst[4 * 9 + 4] < 255 && dst[4 * 9 + 4] > dst[4 * 9 + 5] && dst[4 * 9 + 5] > 0 && dst[4 * 9 + 5] == dst[4 * 9 + 3]
		&& dst[3 * 9 + 4] == dst[5 * 9 + 4], "BlurAlpha: a single pixel spreads, symmetrically, and its peak drops" );
	memset( src, 200, sizeof( src ));
	Check( BlurAlpha( src, dst, tmp, 9, 9, 2.0f ) && dst[0] == 200 && dst[4 * 9 + 4] == 200 && dst[80] == 200, "BlurAlpha: a flat mask stays flat (clamped edges)" );
	Check( !BlurAlpha( src, dst, tmp, 0, 9, 1.0f ) && !BlurAlpha( src, dst, tmp, 9, -1, 1.0f ) && !BlurAlpha( NULL, dst, tmp, 9, 9, 1.0f ), "BlurAlpha: a non-positive size or nullptr -> false" );

	// opacity floor (human change 2026-11-29): a drawn pixel never gets less opaque than 0.25 while it blurs
	Check( kMinOpacity == 0.25f && kMinOpacityByte == 64 && (float)kMinOpacityByte / 255.0f >= kMinOpacity, "opacity floor: 0.25 = 64 / 255, never below" );
	bool floorHolds = true, cleanStaysClean = true, maxKept = true;	// cleanStaysClean: a clear pixel only ever gets the blurred halo
	for( int sharp = 0; sharp <= 255; sharp += 5 )
	{
		for( int blurred = 0; blurred <= 255; blurred += 5 )
		{
			for( float t = -0.5f; t <= 1.5f; t += 0.05f )
			{
				const int v = BlendBlurredAlpha( (unsigned char)sharp, (unsigned char)blurred, t );
				const int fl = sharp < kMinOpacityByte ? sharp : kMinOpacityByte;
				if( v < fl )
					floorHolds = false;
				if( sharp == 0 && v > blurred )
					cleanStaysClean = false;
				if( sharp == 255 && v < 64 )
					maxKept = false;
			}
		}
	}
	Check( floorHolds, "BlendBlurredAlpha: sweep over sharp, blurred and t -> never below min( sharp, 64 )" );
	Check( cleanStaysClean, "BlendBlurredAlpha: a clear pixel (sharp 0) never gets more than the blurred value (0 stays 0)" );
	Check( maxKept, "BlendBlurredAlpha: an opaque pixel (sharp 255) keeps at least 0.25 for any blurred value and any t" );
	Check( BlendBlurredAlpha( 255, 255, 0.5f ) == 255 && BlendBlurredAlpha( 255, 0, 0.0f ) == 255 && BlendBlurredAlpha( 255, 0, 1.0f ) == 64 && BlendBlurredAlpha( 100, 200, 0.5f ) == 150
		&& BlendBlurredAlpha( 255, 0, nan ) == 255, "BlendBlurredAlpha: t 0 = sharp, a fully faded opaque pixel -> 64, plain lerp above the floor, NaN t = sharp" );
	// the full chain a fading overlay goes through: the amount over time, then the level, then the alpha of an opaque reticle pixel
	bool chainOk = true;
	for( float fade = 0.01f; fade <= 1.0f; fade += 0.03f )
	{
		float amount = 0.0f;
		for( int i = 0; i < 400; i++ )
		{
			amount = StepBlurAmount( amount, true, ( i / 40 ) % 2 == 0, 0.016f, fade );
			const float t = (float)BlurLevel( amount ) / (float)( kBlurLevels - 1 );
			if( BlendBlurredAlpha( 255, 0, t ) < 64 )
				chainOk = false;
		}
	}
	Check( chainOk, "overlay chain: sweep over fade time and a toggling moving state -> an opaque pixel is never below 0.25" );
	// the black surround stays fully opaque at every blur size: nothing outside the circle (d >= 1.03) is ever see-through
	bool surroundOpaque = true;
	for( float feather = 0.002f; feather <= 0.04f; feather += 0.002f )
		for( float d = 1.03f; d < 1.6f; d += 0.01f )
			if( BlurredMaskAlpha( d, 0.0f, 0.006f, feather ) != 255.0f || BlurredMaskAlpha( 0.0f, -d, 0.006f, feather ) != 255.0f )
				surroundOpaque = false;
	Check( surroundOpaque, "BlurredMaskAlpha: beyond the circle (d >= 1.03) the surround stays fully black for every blur feather" );
	Check( BlurredMaskAlpha( 0.5f, 0.0f, 0.006f, 0.02f ) == 0.0f && BlurredMaskAlpha( 0.9f, 0.0f, 0.006f, 0.0167f ) == 0.0f, "BlurredMaskAlpha: well inside the circle stays clear" );
	Check( BlurredMaskAlpha( 0.99f, 0.0f, 0.006f, 0.0167f ) > MaskAlpha( 0.99f, 0.0f, 0.006f ), "BlurredMaskAlpha: the blur only widens the edge inward (darker just inside)" );

	Layout l = ComputeLayout( 1920, 1080 );
	Check( l.left == 420.0f && l.right == 1500.0f && l.cx == 960.0f && l.cy == 540.0f && l.radius == 540.0f, "ComputeLayout 1920x1080: left 420, right 1500, centre 960 / 540, radius 540 (no cross lines)" );
	l = ComputeLayout( 1080, 1080 );
	Check( l.left == 0.0f && l.right == 1080.0f, "ComputeLayout 1080x1080: no bars" );
	l = ComputeLayout( 800, 1000 );
	Check( l.left == 0.0f && l.right == 800.0f, "ComputeLayout: a portrait screen has no bars (left 0, right = width)" );

	const float f = 0.006f;
	Check( MaskAlpha( 0.0f, 0.0f, f ) == 0.0f && MaskAlpha( 1.0f, 1.0f, f ) == 255.0f, "MaskAlpha: centre 0, far corner 255" );
	Check( Near( MaskAlpha( 1.0f, 0.0f, f ), 127.5f, 0.5f ) && MaskAlpha( 0.5f, 0.0f, f ) == 0.0f && MaskAlpha( 0.0f, 1.2f, f ) == 255.0f, "MaskAlpha: about half on the radius, clear inside, black outside" );
	Check( MaskAlpha( 0.9f, 0.0f, 0.0f ) == 0.0f && MaskAlpha( 1.1f, 0.0f, 0.0f ) == 255.0f, "MaskAlpha: feather 0 is a hard edge" );
}

// P11o (human change 2026-11-29): the sniper crosshair sprite
static void TestCrosshairSprite( void )
{
	using namespace scope_math;
	Check( Near( CrosshairSize( 480 ), 480.0f ) && Near( CrosshairSize( 1080 ), 1080.0f ) && Near( CrosshairSize( 720 ), 720.0f ) && CrosshairSize( 0 ) == 0.0f && CrosshairSize( -3 ) == 0.0f,
		"CrosshairSize: the scope square (= the screen height), 0 for a non-positive height" );

	// a synthetic 2x2 version 2 sprite, texFormat 3 (alpha texture), one single frame
	unsigned char spr[40 + 770 + 20 + 4];
	memset( spr, 0, sizeof( spr ));
	const int hdr[10] = { 0x50534449, 2, 2, 3, 0, 2, 2, 1, 0, 1 };
	memcpy( spr, hdr, sizeof( hdr ));
	const int frame[5] = { 0, 0, 0, 2, 2 };
	memcpy( spr + 40 + 770, frame, sizeof( frame ));
	spr[40 + 770 + 20 + 0] = 0; spr[40 + 770 + 20 + 1] = 10; spr[40 + 770 + 20 + 2] = 128; spr[40 + 770 + 20 + 3] = 255;
	unsigned char a[16];
	int w = 0, h = 0;
	Check( DecodeSpriteAlpha( spr, (int)sizeof( spr ), a, 16, w, h ) && w == 2 && h == 2 && a[0] == 255 && a[1] == 255 && a[2] == 255 && a[3] == 0, "DecodeSpriteAlpha: alpha-test sprite (texFormat 3, like scope_awp) -> opaque except index 255" );

	unsigned char t2[sizeof( spr )];
	memcpy( t2, spr, sizeof( spr ));
	const int tex2 = 2;	// SPR_INDEXALPHA
	memcpy( t2 + 12, &tex2, 4 );
	Check( DecodeSpriteAlpha( t2, (int)sizeof( t2 ), a, 16, w, h ) && a[0] == 0 && a[1] == 10 && a[2] == 128 && a[3] == 255, "DecodeSpriteAlpha: index-alpha sprite (texFormat 2) -> the palette index is the alpha" );
	const int tex0 = 0;
	memcpy( t2 + 12, &tex0, 4 );
	Check( DecodeSpriteAlpha( t2, (int)sizeof( t2 ), a, 16, w, h ) && a[0] == 255 && a[3] == 255, "DecodeSpriteAlpha: a normal sprite -> opaque" );

	Check( !DecodeSpriteAlpha( NULL, 100, a, 16, w, h ) && !DecodeSpriteAlpha( spr, (int)sizeof( spr ), NULL, 16, w, h ) && !DecodeSpriteAlpha( spr, 10, a, 16, w, h ),
		"DecodeSpriteAlpha: nullptr and a too short file -> false" );
	Check( !DecodeSpriteAlpha( spr, (int)sizeof( spr ) - 1, a, 16, w, h ), "DecodeSpriteAlpha: a truncated frame -> false" );

	// P12v (human 2026-11-30): the reticle sprite is never blurred; only the mask keeps its levels
	bool sharp = true;
	for( int lvl = -2; lvl < kBlurLevels + 3; lvl++ )
		sharp = sharp && ReticleLevel( lvl ) == 0;
	Check( sharp && ReticleLevel( BlurLevel( 1.0f )) == 0 && ReticleLevel( BlurLevel( 0.5f )) == 0, "P12v ReticleLevel: the reticle is always drawn from level 0 (the sharp copy), whatever the blur amount" );
	Check( BlurLevel( 1.0f ) == kBlurLevels - 1 && BlurLevel( 0.5f ) == 3, "P12v: the mask keeps all its blur levels (BlurLevel unchanged)" );
	bool exact = true;
	for( int v = 0; v < 256; v++ )
		exact = exact && BlendBlurredAlpha( (unsigned char)v, (unsigned char)( 255 - v ), 0.0f ) == v;
	Check( exact, "P12v: the sharp copy of a reticle texel is its sprite alpha, bit for bit, for every alpha 0 to 255" );
	Check( !DecodeSpriteAlpha( spr, (int)sizeof( spr ), a, 3, w, h ), "DecodeSpriteAlpha: a frame larger than the capacity -> false" );
	memcpy( t2, spr, sizeof( spr ));
	t2[0] = 'X';
	Check( !DecodeSpriteAlpha( t2, (int)sizeof( t2 ), a, 16, w, h ), "DecodeSpriteAlpha: a bad magic -> false" );
	memcpy( t2, spr, sizeof( spr ));
	t2[4] = 1;
	Check( !DecodeSpriteAlpha( t2, (int)sizeof( t2 ), a, 16, w, h ), "DecodeSpriteAlpha: version 1 -> false" );
	memcpy( t2, spr, sizeof( spr ));
	t2[28] = 0;
	Check( !DecodeSpriteAlpha( t2, (int)sizeof( t2 ), a, 16, w, h ), "DecodeSpriteAlpha: zero frames -> false" );
	memcpy( t2, spr, sizeof( spr ));
	t2[40 + 770] = 1;
	Check( !DecodeSpriteAlpha( t2, (int)sizeof( t2 ), a, 16, w, h ), "DecodeSpriteAlpha: a frame group instead of a single frame -> false" );
}

// P15cc.3: the queue keeps the shooter's weapon key; a cleared queue (replay start / end) returns nothing
static void TestDelayedShellKeys( void )
{
	using namespace tf_delayed_shells;
	Pending out[kCapacity];
	Clear();
	Queue( 4, 0.0, 0.5f, "a.mdl", 1, 77 );
	Queue( 5, 0.0, 0.5f, "b.mdl", 1 );
	int n = TakeDue( 0.6, out, kCapacity );
	Check( n == 2 && out[0].weaponKey == 77 && out[1].weaponKey == 0, "P15cc.3 tf_delayed_shells: the weapon key is kept (default 0 = unknown)" );
	Queue( 6, 0.0, 0.5f, "a.mdl", 1, 9 );
	Clear();
	Check( Count() == 0 && TakeDue( 99.0, out, kCapacity ) == 0, "P15cc.3 tf_delayed_shells: a queue cleared at a replay start / end returns nothing later" );
	for( int i = 0; i < kCapacity + 1; i++ )
		Queue( i + 1, 0.0, 1.0f, "m.mdl", 0, 100 + i );
	n = TakeDue( 5.0, out, kCapacity );
	Check( n == kCapacity && out[0].weaponKey == 101 && out[kCapacity - 1].weaponKey == 100 + kCapacity, "P15cc.3 tf_delayed_shells: capacity drops the oldest, the survivors keep their keys" );
	Check( ShooterWeaponKey( NULL ) == 0, "P15cc.3 ShooterWeaponKey: no entity -> 0" );
	const char *why = "x";
	Check( !RemoteShooterAllowsCasing( NULL, 5, &why ) && !strcmp( why, "gone" ), "P15cc.3 RemoteShooterAllowsCasing: no entity -> refused, why=gone" );
	Clear();
}

static void TestDelayedShells( void )
{
	using namespace tf_delayed_shells;
	Pending out[kCapacity];

	Clear();
	Queue( 1, 0.0, 0.55f, "a.mdl", 1 );
	Queue( 2, 0.1, 0.55f, "b.mdl", 1 );
	Queue( 3, 0.2, 0.55f, "c.mdl", 1 );
	Check( Count() == 3, "tf_delayed_shells: 3 entries queued" );
	int n = TakeDue( 0.6, out, kCapacity );
	Check( n == 1 && out[0].entindex == 1 && Count() == 2, "tf_delayed_shells: TakeDue 0.6 -> the first entry only" );
	n = TakeDue( 0.76, out, kCapacity );
	Check( n == 2 && out[0].entindex == 2 && out[1].entindex == 3 && Count() == 0, "tf_delayed_shells: TakeDue 0.76 -> the other two, in order" );
	Check( TakeDue( 9.0, out, kCapacity ) == 0, "tf_delayed_shells: TakeDue 9 on an empty queue -> 0" );

	Clear();
	for( int i = 0; i < kCapacity + 1; i++ )
		Queue( i + 1, 0.0, 1.0f, "m.mdl", 0 );
	n = TakeDue( 5.0, out, kCapacity );
	Check( Count() == 0 && n == kCapacity && out[0].entindex == 2, "tf_delayed_shells: 17 queued -> 16 kept, the oldest dropped" );

	Clear();
	Queue( 1, 0.0, 1.0f, "m.mdl", 0 );
	Queue( 2, 0.0, 1.0f, "m.mdl", 0 );
	Check( TakeDue( 5.0, out, 1 ) == 1 && Count() == 1, "tf_delayed_shells: TakeDue honours maxOut, the rest stays queued" );
	Clear();
	Check( Count() == 0, "tf_delayed_shells: Clear() empties the queue" );

	Queue( 7, 3.0, -2.0f, "m.mdl", 0 );
	Check( TakeDue( 3.0, out, kCapacity ) == 1 && out[0].entindex == 7, "tf_delayed_shells: a negative delay is due at once" );
	Clear();
}

// P15dd.3: the AWP has no scope of its own; with the ACOG it zooms at the ACOG's FOV 55 (P15de.2: a shot drops the zoom and it returns after the bolt)
static void TestAwpMountedScope( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	State sd = State(), sa = State(), sg = State();
	sd.runfuncs = sa.runfuncs = sg.runfuncs = false;
	sd.time = sa.time = sg.time = 0.0;
	CAWPWeaponContext def( std::make_unique<CClientWeaponLayerImpl>( sd ));	// a Default AWP
	CAWPWeaponContext acog( std::make_unique<CClientWeaponLayerImpl>( sa ));
	CAugA3WeaponContext aug( std::make_unique<CClientWeaponLayerImpl>( sg ));
	tf_weapon_attach::Mounted m;
	m.item[(int)tf_weapon_attach::SlotKind::Scope] = tf_weapon_attach::ItemId::Acog;
	acog.SetAttachments( m );
	def.m_flNextSecondaryAttack = acog.m_flNextSecondaryAttack = aug.m_flNextSecondaryAttack = 0.0f;
	def.SecondaryAttack();
	Check( sd.fov == 0.0f && !def.IsMountZoomed() && !def.CanZoomNow() && !def.IsAimingScoped() && def.m_flNextSecondaryAttack == 0.0f, "P15dd.3 AWP: a Default AWP's right button does nothing (FOV 0, cannot zoom)" );
	acog.SecondaryAttack();
	aug.SecondaryAttack();
	Check( sa.fov == 55.0f && sg.fov == 0.0f && acog.IsMountZoomed() && acog.CanZoomNow() && acog.MountedScope() == tf_scope::ItemScope( tf_weapon_attach::ItemId::Acog ) && tf_scope::ScopeFor( WEAPON_AWP, tf_weapon_attach::ItemId::Acog ) == tf_scope::ItemScope( tf_weapon_attach::ItemId::Acog ),
		"P15dd.3 / P15de.1 AWP + ACOG: the right button gives the ACOG's FOV 55 and its row (a bare AUG A3 stays at FOV 0)" );
	acog.m_iClip = 10;
	acog.m_iPrimaryAmmoType = 0;
	sa.ammo[0] = 30;
	acog.PrimaryAttack();
	Check( sa.fov == 0.0f && acog.m_fResumeZoom == 1 && acog.m_iClip == 9 && acog.IsAimingScoped(), "P15de.2 AWP + ACOG: a zoomed shot drops the zoom and arms the resume (a bolt action, either optic)" );
	for( int i = 0; i < 200; i++ )
	{
		acog.ItemPostFrameBegin();
		acog.m_flNextPrimaryAttack -= 0.01f;
	}
	Check( sa.fov == 55.0f && acog.m_fResumeZoom == 0, "P15de.2 AWP + ACOG: the zoom (FOV 55) comes back after the bolt" );
	acog.m_flNextSecondaryAttack = 0.0f;
	acog.SecondaryAttack();
	Check( sa.fov == 0.0f, "P15dd.3 AWP + ACOG: the right button toggles the zoom off again" );
	sa.fov = 55.0f;
	acog.m_iClip = 5;
	acog.Reload();
	Check( sa.fov == 0.0f && acog.m_fInReload, "P15dd.3 AWP + ACOG: a reload start drops the zoom" );
	sa.fov = 55.0f;
	acog.OnHolsterStart();
	Check( sa.fov == 0.0f, "P15dd.3 AWP + ACOG: a holster start drops the zoom" );
	sa.fov = 55.0f;
	acog.Holster();
	Check( sa.fov == 0.0f, "P15dd.3 AWP + ACOG: a holster (switch, drop, death) drops the zoom" );
	acog.m_kick.pitch = -8.0f;
	acog.m_kick.yaw = 1.5f;
	WeaponNetExtra x;
	x.iuser3 = 77;
	acog.WriteNetExtra( x );
	CAWPWeaponContext other( std::make_unique<CClientWeaponLayerImpl>( sd ));
	other.ReadNetExtra( x );
	Check( x.iuser3 == 0 && Near( x.fuser3, -8.0f ) && Near( x.fuser2, 1.5f ) && Near( other.m_kick.pitch, -8.0f ) && Near( other.m_kick.yaw, 1.5f ), "P15de.1 AWP: WriteNetExtra carries the 8x resume flag (iuser3, 0 here) and the kick" );
	using tf_accuracy::FireMode;
	using tf_weapon_attach::ItemId;
	Check( tf_scope::AccuracyMode( WEAPON_AWP, false, false ) == FireMode::Secondary && tf_scope::AccuracyMode( WEAPON_AWP, true, false ) == FireMode::Secondary
		&& tf_scope::AccuracyMode( WEAPON_AWP, false, true ) == FireMode::Primary && tf_scope::AccuracyMode( WEAPON_AWP, true, true ) == FireMode::Primary, "P15dd.3 AccuracyMode AWP: zoomed -> Primary (85 %), not zoomed -> Secondary (75 %)" );
	Check( tf_scope::AccuracyModeFor( WEAPON_AWP, ItemId::None, false, false ) == FireMode::Secondary && tf_scope::AccuracyModeFor( WEAPON_AWP, ItemId::Acog, false, true ) == FireMode::Primary
		&& tf_scope::AccuracyModeFor( WEAPON_AWP, ItemId::Acog, false, false ) == FireMode::Secondary, "P15dd.3 AccuracyModeFor: the Default AWP and the unzoomed ACOG AWP Secondary, the zoomed one Primary" );
	Check( tf_scope::AccuracyModeFor( WEAPON_M4A1, ItemId::Acog, false, true ) == FireMode::Primary && tf_scope::AccuracyModeFor( WEAPON_M4A1, ItemId::Acog, true, false ) == FireMode::Secondary
		&& tf_scope::AccuracyModeFor( WEAPON_M4A1, ItemId::Acog, false, false ) == FireMode::Primary, "P15dd.3 AccuracyModeFor: the other ACOG guns keep the secondaryHeld rule (zoom does not pick their tier)" );
	Check( tf_scope::TierFollowsZoom( WEAPON_AWP, ItemId::None ) && tf_scope::TierFollowsZoom( WEAPON_SCOUT, ItemId::None ) && !tf_scope::TierFollowsZoom( WEAPON_AUGA3, ItemId::None )
		&& !tf_scope::TierFollowsZoom( WEAPON_M4A1, ItemId::Acog ) && !tf_scope::TierFollowsZoom( WEAPON_HKUSP, ItemId::None ), "P15dd.3 TierFollowsZoom: the AWP (mounted) and the row weapons with zoomSelectsTier; not the AUG A3, the ACOG guns or a pistol" );
	Check( tf_scope::TierFollowsZoom( WEAPON_SCOUT, ItemId::Acog ) && tf_scope::TierFollowsZoom( WEAPON_SCOUT, ItemId::Scope8x ) && tf_scope::TierFollowsZoom( WEAPON_AWP, ItemId::Scope8x ) && !tf_scope::TierFollowsZoom( WEAPON_AUGA3, ItemId::Scope8x ) && !tf_scope::TierFollowsZoom( WEAPON_M4A1, ItemId::Scope8x )
		&& tf_scope::TierFollowsZoom( WEAPON_AR10, ItemId::None ), "P15de.1 TierFollowsZoom (R3): the Scout and the AWP follow the zoom with either optic; the AUG A3 and the M4A1 never, with the 8x too; the AR-10's own row" );
	Check( tf_scope::ResumesAfterShot( WEAPON_SCOUT, ItemId::Scope8x ) && tf_scope::ResumesAfterShot( WEAPON_AWP, ItemId::Scope8x ) && tf_scope::ResumesAfterShot( WEAPON_SCOUT, ItemId::Acog ) && tf_scope::ResumesAfterShot( WEAPON_AWP, ItemId::Acog ) && !tf_scope::ResumesAfterShot( WEAPON_AUGA3, ItemId::Acog )
		&& !tf_scope::ResumesAfterShot( WEAPON_AUGA3, ItemId::Scope8x ) && !tf_scope::ResumesAfterShot( WEAPON_M4A1, ItemId::Scope8x ) && !tf_scope::ResumesAfterShot( WEAPON_SCOUT, ItemId::None ) && !tf_scope::ResumesAfterShot( WEAPON_AR10, ItemId::None )
		&& tf_scope::IsBoltActionMount( WEAPON_SCOUT ) && tf_scope::IsBoltActionMount( WEAPON_AWP ) && !tf_scope::IsBoltActionMount( WEAPON_AUGA3 ),
		"P15de.2 ResumesAfterShot: the Scout and the AWP drop and resume with either optic; the 8x (and the ACOG) on the AUG A3 and the M4A1 keep the zoom; a bare gun and the AR-10 row never" );
}

// P15de.1: the two optics on the guns that lost their scope (AUG A3, Scout) and on the M4A1 and the AWP, live
static void TestOpticsLive( void )
{
	typedef CWeaponPredictingContext::PlayerState State;
	using tf_weapon_attach::ItemId;
	auto mount = []( CBasePlayerGun &g, ItemId id ) { tf_weapon_attach::Mounted m; m.item[0] = id; g.SetAttachments( m ); };
	{	// a bare Scout: no zoom
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CScoutWeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		w.m_flNextSecondaryAttack = 0.0f;
		w.SecondaryAttack();
		Check( st.fov == 0.0f && !w.CanZoomNow() && w.Scope() == NULL && w.m_flNextSecondaryAttack == 0.0f, "P15de.1 Scout: a bare Scout's right button does nothing" );
		mount( w, ItemId::Acog );	// P15de.2: the ACOG on the Scout: FOV 55, a shot drops it, it comes back after the bolt
		w.m_flNextSecondaryAttack = 0.0f;
		w.SecondaryAttack();
		const bool on = st.fov == 55.0f;
		w.m_iClip = 10;
		w.PrimaryAttack();
		const bool dropped = st.fov == 0.0f && w.m_fResumeZoom == 1 && w.m_iClip == 9;
		for( int i = 0; i < 200; i++ )
		{
			w.ItemPostFrameBegin();
			w.m_flNextPrimaryAttack -= 0.01f;
		}
		Check( on && dropped && st.fov == 55.0f && w.m_fResumeZoom == 0, "P15de.2 Scout + ACOG: FOV 55; a shot drops the zoom and it resumes after the bolt" );
	}
	{	// the 8x on the AWP: drop after the shot, resume after the bolt
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CAWPWeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		mount( w, ItemId::Scope8x );
		w.m_flNextSecondaryAttack = 0.0f;
		w.SecondaryAttack();
		const bool on = st.fov == 40.0f;
		w.m_iClip = 10;
		w.PrimaryAttack();
		const bool dropped = st.fov == 0.0f && w.m_fResumeZoom == 1;
		for( int i = 0; i < 200; i++ )
		{
			w.ItemPostFrameBegin();
			w.m_flNextPrimaryAttack -= 0.01f;
		}
		Check( on && dropped && st.fov == 40.0f && w.m_fResumeZoom == 0, "P15de.1 AWP + 8x: FOV 40; a shot drops the zoom and it resumes after the bolt (the Scout's rule)" );
	}
	{	// the 8x on the AUG A3: FOV 40, full-auto shots keep the zoom
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CAugA3WeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		mount( w, ItemId::Scope8x );
		w.m_flNextSecondaryAttack = 0.0f;
		w.SecondaryAttack();
		const bool on = st.fov == 40.0f;
		w.m_iClip = 30;
		bool kept = true;
		for( int i = 0; i < 5; i++ )
		{
			w.m_flNextPrimaryAttack = 0.0f;
			w.PrimaryAttack();
			kept = kept && st.fov == 40.0f && w.m_fResumeZoom == 0;
		}
		Check( on && kept && w.m_iClip == 25 && w.GetTriggerMode() == tf_trigger::kFullAuto, "P15de.1 AUG A3 + 8x (Q3): FOV 40, five full-auto shots keep the zoom" );
	}
	{	// the 8x on the M4A1: FOV 40 through the mount path, a shot keeps it
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CM4A1WeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		mount( w, ItemId::Scope8x );
		w.m_flNextSecondaryAttack = 0.0f;
		w.SecondaryAttack();
		const bool on = st.fov == 40.0f && w.IsMountZoomed() && w.MountedScope() == tf_scope::ItemScope( ItemId::Scope8x );
		w.m_iClip = 30;
		w.PrimaryAttack();
		Check( on && st.fov == 40.0f, "P15de.1 M4A1 + 8x: FOV 40 and the 8x row; a shot keeps the zoom" );
	}
}

// P15df.1: the 16x with the bolt actions (the resume returns to the level the shot left), the AUG A3 (full-auto keeps level 2) and a holster
static void Test16xLive( void )
{
	using tf_weapon_attach::ItemId;
	typedef CWeaponPredictingContext::PlayerState State;
	auto mount = []( CBasePlayerGun &w, ItemId item ) { tf_weapon_attach::Mounted m; m.item[0] = item; w.SetAttachments( m ); };
	for( int level = 1; level <= 2; level++ )
	{
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CAWPWeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		mount( w, ItemId::Scope16x );
		w.m_flNextSecondaryAttack = 0.0f;
		w.SecondaryAttack();
		if( level == 2 ) { w.m_flNextSecondaryAttack = 0.0f; w.SecondaryAttack(); }
		const float want = level == 1 ? 40.0f : 20.0f;
		const bool on = st.fov == want;
		w.m_iClip = 10;
		w.PrimaryAttack();
		const bool dropped = st.fov == 0.0f && w.m_fResumeZoom == level;
		for( int i = 0; i < 200; i++ )
		{
			w.ItemPostFrameBegin();
			w.m_flNextPrimaryAttack -= 0.01f;
		}
		Check( on && dropped && st.fov == want && w.m_fResumeZoom == 0, level == 1 ? "P15df.1 AWP + 16x at level 1: a shot drops the zoom and it resumes at FOV 40" : "P15df.1 AWP + 16x at level 2: a shot drops the zoom and it resumes at FOV 20" );
	}
	{
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CScoutWeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		mount( w, ItemId::Scope16x );
		for( int i = 0; i < 2; i++ ) { w.m_flNextSecondaryAttack = 0.0f; w.SecondaryAttack(); }
		w.m_iClip = 10;
		w.PrimaryAttack();
		const bool dropped = st.fov == 0.0f && w.m_fResumeZoom == 2;
		w.OnHolsterStart();
		Check( dropped && st.fov == 0.0f && w.m_fResumeZoom == 0, "P15df.1 Scout + 16x: a holster start clears the resume of level 2" );
	}
	{
		State st = State(); st.runfuncs = false; st.time = 0.0;
		CAugA3WeaponContext w( std::make_unique<CClientWeaponLayerImpl>( st ));
		mount( w, ItemId::Scope16x );
		for( int i = 0; i < 2; i++ ) { w.m_flNextSecondaryAttack = 0.0f; w.SecondaryAttack(); }
		const bool on = st.fov == 20.0f;
		w.m_iClip = 30;
		bool kept = true;
		for( int i = 0; i < 5; i++ )
		{
			w.m_flNextPrimaryAttack = 0.0f;
			w.PrimaryAttack();
			kept = kept && st.fov == 20.0f && w.m_fResumeZoom == 0;
		}
		w.Holster();
		Check( on && kept && st.fov == 0.0f, "P15df.1 AUG A3 + 16x: five full-auto shots at level 2 keep FOV 20; a holster gives 0" );
	}
}

static void ScopeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestScope();
	TestScopeRows();
	TestDecideZoomResumeMoved();
	TestAccuracyModeRowDriven();
	TestReticleSlot();
	TestScopedContext();
	TestAwpMountedScope();	// P15dd.3
	TestOpticsLive();	// P15de.1
	Test16xLive();	// P15df.1
	TestScopedZoomAfterLastRound();	// P15k
	TestAWPChamberReload();	// P15v
	TestAugA3Scope();
	TestAR10Scope();
	TestDragunovScope();
	TestScoutScopeRow();	// P15ap
	TestScoutShellRule();	// P15ap
	TestScoutContext();	// P15ap
	TestScopeMath();
	TestOpticAccuracy();	// P15dg.1
	TestCrosshairSprite();
	TestDelayedShells();
	TestDelayedShellKeys();
	gEngfuncs.Con_Printf( "tf_scope_selftest: %d passed, %d failed\n", g_passed, g_failed );
}

// P15cc.3 evidence: tf_dev_shell_queue <ent> [delay]: queues a delayed AWP casing for that player entity with his current weapon key, as an AWP shot would
// (the delayed path is otherwise rare in a bot match). The due casing then makes a "TFSHELL make" or a "TFSHELL due ... skipped why=..." line.
static void DevShellQueue_f( void )
{
	if( gEngfuncs.Cmd_Argc() < 2 )
		return;
	const int ent = atoi( gEngfuncs.Cmd_Argv( 1 ));
	const float delay = gEngfuncs.Cmd_Argc() > 2 ? (float)atof( gEngfuncs.Cmd_Argv( 2 )) : 0.55f;
	tf_delayed_shells::Queue( ent, gEngfuncs.GetClientTime(), delay, "models/ammo/338mag/shell_338mag.mdl", TE_BOUNCE_SHELL, tf_delayed_shells::ShooterWeaponKey( gEngfuncs.GetEntityByIndex( ent )));
	gEngfuncs.Con_Printf( "TFSHELL devqueue ent=%d delay=%.2f key=%d\n", ent, delay, tf_delayed_shells::ShooterWeaponKey( gEngfuncs.GetEntityByIndex( ent )));
}

void TF_Scope_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_dev_shell_queue", DevShellQueue_f );
	gEngfuncs.pfnAddCommand( "tf_scope_selftest", ScopeSelfTest_f );
}

#endif // TF_DEV_TESTS
