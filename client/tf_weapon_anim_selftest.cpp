/*
tf_weapon_anim_selftest.cpp - tf_weapon_anim_selftest console command (Tactical Force P15p)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the named weapon animation set (tf_weapon_anim.h), the switch state machine (tf_weapon_switch.h), the drawn-before flag
packing, the HK USP on the real CBaseWeaponContext (installed v_ model, SKIP with a line when it is not installed) and the real
client prediction (CWeaponPredictingContext::PostThink) through a holster switch.
Run it IN A MAP: it constructs weapon contexts, whose constructors precache events (the main menu is not supported).
The server side and the rules classes are proven by tf_test_weaponanim (single-player and multiplayer).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "client_weapon_layer_impl.h"
#include "weapon_context.h"
#include "weapon_predicting_context.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_weapon_pose.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_weapon_select.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/c4.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/dragunov.h"
#include "weapons/aug_a3.h"
#include "weapons/awp.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/mp5.h"
#include "weapons/tmp.h"
#include "weapons/deagle.h"
#include "weapons/fiveseven.h"
#include "weapons/beretta_m9.h"
#include "weapons/p228.h"
#include "weapons/galil.h"
#include "weapons/ump45.h"
#include "weapons/p90.h"
#include "weapons/famas_g2.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/tf_dev_meter.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <memory>
#include <vector>

using namespace tf_weapon_anim;

namespace
{
int g_passed, g_failed;
typedef CWeaponPredictingContext::PlayerState State;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( double a, double b, double eps = 2e-3 ) { return fabs( a - b ) <= eps; }

// ---- a synthetic studio header with the given sequence labels (all 30 fps, 12 frames)
struct FakeModel
{
	alignas( 8 ) char buf[8192];
	studiohdr_t *hdr;
	FakeModel( const char *const *labels, int n )
	{
		memset( buf, 0, sizeof( buf ));
		hdr = (studiohdr_t *)buf;
		hdr->ident = IDSTUDIOHEADER;
		hdr->version = STUDIO_VERSION;
		hdr->numseq = n;
		hdr->seqindex = 1024;
		mstudioseqdesc_t *seq = (mstudioseqdesc_t *)( buf + 1024 );
		for( int i = 0; i < n; i++ )
		{
			strncpy( seq[i].label, labels[i], sizeof( seq[i].label ) - 1 );
			seq[i].fps = 30.0f;
			seq[i].numframes = 12;
		}
	}
};

const char *const kAll11[] = { "idle", "idle_empty", "draw", "draw_initial", "draw_empty", "shoot", "shoot_empty", "reload", "reload_empty", "holster", "holster_empty" };

// ---- the pure rules
void TestAnimRoles( void )
{
	bool labels = true;
	for( int i = 0; i < kRoleCount; i++ )
		labels = labels && !strcmp( RoleLabel( (Role)i ), kAll11[i] );
	Check( labels && kRoleCount == 11 && !strcmp( RoleLabel( Role::Count ), "" ), "P15p roles: the 11 labels are exact and in the requested order, out of range is empty" );

	const Role fb[][2] = { { Role::IdleEmpty, Role::Idle }, { Role::DrawInitial, Role::Draw }, { Role::DrawEmpty, Role::Draw }, { Role::ShootEmpty, Role::Shoot },
		{ Role::ReloadEmpty, Role::Reload }, { Role::HolsterEmpty, Role::Holster } };
	bool ok = true;
	for( auto &r : fb )
		ok = ok && HasFallback( r[0] ) && Fallback( r[0] ) == r[1];
	const Role base[] = { Role::Idle, Role::Draw, Role::Shoot, Role::Reload, Role::Holster };
	for( Role r : base )
		ok = ok && !HasFallback( r ) && Fallback( r ) == r;
	Check( ok, "P15p fallback (Q1): idle_empty->idle, draw_initial->draw, draw_empty->draw, shoot_empty->shoot, reload_empty->reload, holster_empty->holster; the 5 base roles have none" );

	Check( DrawRole( false, false ) == Role::DrawInitial && DrawRole( false, true ) == Role::Draw && DrawRole( true, false ) == Role::DrawEmpty && DrawRole( true, true ) == Role::DrawEmpty,
		"P15p DrawRole: first draw -> draw_initial, later -> draw, empty -> draw_empty (also at the first draw)" );
	Check( ShootRole( false ) == Role::Shoot && ShootRole( true ) == Role::ShootEmpty && ReloadRole( false ) == Role::Reload && ReloadRole( true ) == Role::ReloadEmpty
		&& HolsterRole( false ) == Role::Holster && HolsterRole( true ) == Role::HolsterEmpty, "P15p ShootRole, ReloadRole, HolsterRole pick the _empty variant when told" );

	bool idleOk = true;
	for( int empty = 0; empty < 2; empty++ )
		for( int hasIE = 0; hasIE < 2; hasIE++ )
			for( int hasSE = 0; hasSE < 2; hasSE++ )
			{
				AnimSet s;
				for( int i = 0; i < kRoleCount; i++ ) s.seq[i] = -1;
				s.seq[(int)Role::Idle] = 0;
				if( hasIE ) s.seq[(int)Role::IdleEmpty] = 1;
				if( hasSE ) s.seq[(int)Role::ShootEmpty] = 6;
				const IdleAction a = IdleFor( empty != 0, s );
				IdleAction e;
				if( !empty ) e = { IdleKind::Play, Role::Idle };
				else if( hasIE ) e = { IdleKind::Play, Role::IdleEmpty };
				else if( hasSE ) e = { IdleKind::Hold, Role::ShootEmpty };
				else e = { IdleKind::Play, Role::Idle };
				idleOk = idleOk && a.kind == e.kind && a.role == e.role;
			}
	Check( idleOk, "P15p IdleFor: all 8 combinations of (empty, has idle_empty, has shoot_empty): Hold only for empty + no idle_empty + shoot_empty" );
}

void TestAnimSetResolve( void )
{
	{
		FakeModel m( kAll11, 11 );
		const AnimSet s = Resolve( m.hdr );
		bool ok = MissingMask( s ) == 0;
		for( int i = 0; i < kRoleCount; i++ )
			ok = ok && s.seq[i] == i && Pick( s, (Role)i ) == i;
		Check( ok, "P15p Resolve: a model with all 11 names resolves each to its own index, nothing missing" );
	}
	{
		const char *const mixed[] = { "IDLE", "Idle_Empty", "DRAW", "Draw_Initial", "draw_EMPTY", "Shoot", "SHOOT_EMPTY", "Reload", "RELOAD_empty", "HOLSTER", "Holster_Empty" };
		FakeModel m( mixed, 11 );
		const AnimSet s = Resolve( m.hdr );
		Check( MissingMask( s ) == 0 && s.seq[(int)Role::IdleEmpty] == 1 && s.seq[(int)Role::HolsterEmpty] == 10, "P15p Resolve: names are found case-insensitively (IDLE_Empty)" );
	}
	{
		const AnimSet none = Resolve( nullptr );
		bool ok = MissingMask( none ) == ( 1u << kRoleCount ) - 1;
		for( int i = 0; i < kRoleCount; i++ )
			ok = ok && none.seq[i] == -1 && Pick( none, (Role)i ) == -1;
		Check( ok, "P15p Resolve: a null header resolves nothing (every role -1)" );
	}
	{
		// the pre-P15p installed USP model: idle, shoot1-3, shoot_empty, reload, draw, inspect
		const char *const old[] = { "idle", "shoot1", "shoot2", "shoot3", "shoot_empty", "reload", "draw", "inspect" };
		FakeModel m( old, 8 );
		const AnimSet s = Resolve( m.hdr );
		Check( s.seq[(int)Role::Shoot] == 1 && s.seq[(int)Role::ShootEmpty] == 4 && Pick( s, Role::Holster ) == -1 && Pick( s, Role::HolsterEmpty ) == -1
			&& Pick( s, Role::IdleEmpty ) == 0 && Pick( s, Role::DrawInitial ) == 6 && Pick( s, Role::ReloadEmpty ) == 5,
			"P15p Resolve: the old USP model resolves shoot by the alias shoot1, has no holster (instant switch), falls back for the other _empty roles" );
		char list[200];
		MissingLabels( MissingMask( s ), list, sizeof( list ));
		Check( strstr( list, "idle_empty" ) && strstr( list, "draw_initial" ) && strstr( list, "holster" ) && strstr( list, "reload_empty" ) && !strstr( list, "shoot_empty" ),
			"P15p MissingLabels names what the old USP model lacks (the AC9 report)" );
	}
	{
		// each fallback row on its own: a model with only the base roles
		const char *const base[] = { "idle", "draw", "shoot", "reload", "holster" };
		FakeModel m( base, 5 );
		const AnimSet s = Resolve( m.hdr );
		Check( Pick( s, Role::IdleEmpty ) == 0 && Pick( s, Role::DrawInitial ) == 1 && Pick( s, Role::DrawEmpty ) == 1 && Pick( s, Role::ShootEmpty ) == 2
			&& Pick( s, Role::ReloadEmpty ) == 3 && Pick( s, Role::HolsterEmpty ) == 4, "P15p Pick: every _empty role falls back to its base animation" );
		char list[200];
		const int n = MissingLabels( 0, list, sizeof( list ));
		Check( n == 4 && !strcmp( list, "none" ), "P15p MissingLabels: an empty mask prints none" );
	}
}

void TestDrawnFlagPack( void )
{
	using namespace tf_trigger;
	bool ok = true;
	for( int raw = 0; raw < 64; raw++ )
		for( int drawn = 0; drawn < 2; drawn++ )
		{
			const int packed = PackDrawn( raw, drawn != 0 );
			int mode, latch, left;
			UnpackNetState( packed, mode, latch, left );
			int mode0, latch0, left0;
			UnpackNetState( raw, mode0, latch0, left0 );
			ok = ok && DrawnOf( packed ) == ( drawn != 0 ) && ( packed & 63 ) == raw && packed < 128 && mode == mode0 && latch == latch0 && left == left0;
		}
	Check( ok, "P15p drawn flag: PackDrawn / DrawnOf round trip for all 64 trigger states x 2, UnpackNetState ignores bit 6, every value fits 7 bits" );
	Check( PackNetState( 7, 1, 3 ) < 64 && kNetStateBits == 7, "P15p drawn flag: PackNetState keeps its 6 bit output" );

	int len = 0;
	char *file = (char *)gEngfuncs.COM_LoadFile( "delta.lst", 5, &len );
	if( !file )
		gEngfuncs.Con_Printf( "SKIP delta.lst: not loadable from the client\n" );
	else
	{
		bool seven = false;
		const char *p = strstr( file, "m_iWeaponState" );
		if( p )
		{
			const char *comma = strchr( p, ',' );
			comma = comma ? strchr( comma + 1, ',' ) : nullptr;
			seven = comma && atoi( comma + 1 ) == 7;
		}
		Check( seven, "P15p drawn flag: delta.lst sends weapon_data_t.m_iWeaponState with 7 bits" );
		gEngfuncs.COM_FreeFile( file );
	}
}

void TestSwitchStateMachine( void )
{
	using namespace tf_weapon_switch;
	const int USP = 16, AK = 28, COLT = 20;
	auto in = []( bool has, bool can, int active, int req, int pending, float len, How how ) { return RequestIn{ has, can, active, req, pending, len, how }; };
	Check( OnRequest( in( true, true, USP, AK, 0, 0.43f, How::Instant ) ) == Request::SwitchNow, "P15p OnRequest: an Instant request switches at once" );
	Check( OnRequest( in( true, true, USP, AK, AK, 0.43f, How::Instant ) ) == Request::SwitchNow, "P15p OnRequest: an Instant request with a holster running switches at once (the caller drops the holster)" );
	Check( OnRequest( in( true, true, USP, USP, AK, 0.43f, How::Holster ) ) == Request::CancelHolster, "P15p OnRequest: selecting the weapon in hand during a holster cancels it" );
	Check( OnRequest( in( true, true, USP, AK, AK, 0.43f, How::Holster ) ) == Request::Ignore, "P15p OnRequest: selecting the pending target again changes nothing" );
	Check( OnRequest( in( true, true, USP, COLT, AK, 0.43f, How::Holster ) ) == Request::Retarget, "P15p OnRequest: another weapon during a holster retargets (the last request wins)" );
	Check( OnRequest( in( false, true, 0, AK, 0, 0.0f, How::Holster ) ) == Request::SwitchNow, "P15p OnRequest: nothing in hand switches at once" );
	Check( OnRequest( in( true, true, USP, USP, 0, 0.43f, How::Holster ) ) == Request::Ignore, "P15p OnRequest: the same weapon with no holster running is ignored" );
	Check( OnRequest( in( true, false, USP, AK, 0, 0.43f, How::Holster ) ) == Request::Ignore, "P15p OnRequest: a weapon that cannot be put away refuses the switch (the Q4 rule)" );
	Check( OnRequest( in( true, true, USP, AK, 0, 0.0f, How::Holster ) ) == Request::SwitchNow, "P15p OnRequest: a weapon with no holster animation switches at once" );
	Check( OnRequest( in( true, true, USP, AK, 0, 0.43f, How::Holster ) ) == Request::StartHolster, "P15p OnRequest: a holster length > 0 starts the holster" );
	Check( CompleteDue( 0, -0.001f ) == false && CompleteDue( 0, 0.2f ) == false && CompleteDue( AK, -0.001f ) == true && CompleteDue( AK, 0.2f ) == false && CompleteDue( AK, 0.0f ) == true,
		"P15p CompleteDue: a holster is done when a target is pending and the player's next attack has run out" );
	bool names = true;
	for( int r = 0; r < 5; r++ )
		names = names && *RequestName( (Request)r );
	Check( names && !*RequestName( (Request)9 ), "P15p RequestName: every request has a name" );
}

// ---- the HK USP on the real context
void UspItemInfo()
{
	State st = State();
	CHKUSPWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_HKUSP] );
}

struct UspSim
{
	State state;
	std::unique_ptr<CHKUSPWeaponContext> w;
	float dt = 0.01f;
	UspSim( int clip, int reserve ) : state()
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 4242;
		w = std::make_unique<CHKUSPWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	void Pull() { state.weaponanim = -99; Frame( IN_ATTACK ); Frame( 0 ); }
	int Seq( const char *label ) { return tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( state.viewmodel ), label ); }
};

bool UspModelInstalled( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( HKUSP_CODE, "v" ), &idx );
	return idx > 0 && TF_ClientStudioHeader( idx ) != nullptr;
}

// the length of a named sequence of the installed USP v_ model (the tests follow the human's model instead of pinning one model's lengths); -1 if unreadable
float UspSeqLength( const char *label )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( HKUSP_CODE, "v" ), &idx );
	const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	return tf_shoot_anim::SequenceLength( hdr, tf_shoot_anim::FindSequenceByLabel( hdr, label ));
}

void TestNamedUspSim( void )
{
	if( !UspModelInstalled() )
	{
		gEngfuncs.Con_Printf( "SKIP TestNamedUspSim: the USP v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	UspItemInfo();
	char name[220];

	UspSim s( 12, 24 );
	s.state.weaponanim = -99;
	Check( s.w->m_fDrawnBefore == 0, "P15p USP: a fresh weapon instance starts with the drawn flag 0" );
	Check( s.w->Deploy(), "P15p USP: Deploy succeeds" );
	const int sDI = s.Seq( "draw_initial" ), sD = s.Seq( "draw" ), sDE = s.Seq( "draw_empty" ), sIdle = s.Seq( "idle" ), sIE = s.Seq( "idle_empty" );
	const int sShoot = s.Seq( "shoot" ), sSE = s.Seq( "shoot_empty" ), sRel = s.Seq( "reload" ), sREmpty = s.Seq( "reload_empty" ), sH = s.Seq( "holster" ), sHE = s.Seq( "holster_empty" );
	snprintf( name, sizeof( name ), "P15p USP: the first draw plays draw_initial (seq %d, got %d), next attack %.4f is its length, the drawn flag is set", sDI, s.state.weaponanim, s.state.nextAttack );
	Check( s.state.weaponanim == sDI && Near( s.state.nextAttack, tf_shoot_anim::SequenceLength( TF_ClientStudioHeader( s.state.viewmodel ), sDI )) && s.w->m_fDrawnBefore == 1, name );
	s.state.weaponanim = -99;
	s.Run( 200, 0 );
	Check( s.state.weaponanim == sIdle, "P15p USP: after the draw the idle plays" );

	s.state.weaponanim = -99;
	s.w->Deploy();
	snprintf( name, sizeof( name ), "P15p USP: a later draw plays draw (seq %d, got %d), %.4f s", sD, s.state.weaponanim, s.state.nextAttack );
	const float lenDraw = UspSeqLength( "draw" ), lenRel = UspSeqLength( "reload" ), lenREmpty = UspSeqLength( "reload_empty" );
	Check( s.state.weaponanim == sD && lenDraw > 0.0f && Near( s.state.nextAttack, lenDraw ), name );
	s.Run( (int)( lenDraw / s.dt ) + 10, 0 );

	// 12 pulls: 11 x shoot then shoot_empty
	int shootOk = 0;
	for( int i = 0; i < 11; i++ )
	{
		s.Pull();
		if( s.state.weaponanim == sShoot ) shootOk++;
		s.Run( 45, 0 );
	}
	Check( shootOk == 11 && s.w->m_iClip == 1, "P15p USP: eleven pulls play shoot (the one animation, no random pick)" );
	s.Pull();
	snprintf( name, sizeof( name ), "P15p USP: the last round plays shoot_empty (seq %d, got %d), clip %d", sSE, s.state.weaponanim, s.w->m_iClip );
	Check( s.state.weaponanim == sSE && s.w->m_iClip == 0 && !s.w->HoldsLastShotPose(), name );
	s.state.weaponanim = -99;
	s.Run( (int)( UspSeqLength( "shoot_empty" ) / s.dt ) + 20, 0 );	// the whole shoot_empty, then the idle
	snprintf( name, sizeof( name ), "P15p USP: after shoot_empty the idle_empty plays (seq %d, got %d), no held frame", sIE, s.state.weaponanim );
	Check( s.state.weaponanim == sIE, name );

	// reload from empty
	s.state.weaponanim = -99;
	s.Frame( IN_RELOAD );
	snprintf( name, sizeof( name ), "P15p USP: a reload from empty plays reload_empty (seq %d, got %d), %.4f s", sREmpty, s.state.weaponanim, s.state.nextAttack );
	Check( s.state.weaponanim == sREmpty && lenREmpty > 0.0f && Near( s.state.nextAttack, lenREmpty, 0.02 ), name );
	s.Run( (int)( lenREmpty / s.dt ) + 20, 0 );
	snprintf( name, sizeof( name ), "P15p USP: the empty reload fills the magazine to 12 after %.3f s (clip %d), then the idle shows (anim %d)", lenREmpty, s.w->m_iClip, s.state.weaponanim );
	Check( s.w->m_iClip == 12 && s.state.weaponanim == sIdle, name );

	// reload with rounds left
	UspSim r( 5, 24 );
	r.w->Deploy();
	r.Run( 200, 0 );
	r.state.weaponanim = -99;
	r.Frame( IN_RELOAD );
	snprintf( name, sizeof( name ), "P15p USP: a reload with 5 rounds plays reload (seq %d, got %d), %.4f s", sRel, r.state.weaponanim, r.state.nextAttack );
	Check( r.state.weaponanim == sRel && lenRel > 0.0f && Near( r.state.nextAttack, lenRel, 0.02 ), name );
	r.Run( (int)( lenRel / r.dt ) + 20, 0 );
	Check( r.w->m_iClip == 13, "P15p USP: a reload with rounds left fills 12 + 1 (the chambered round) after the reload animation" );

	// empty draws
	UspSim e( 0, 0 );
	e.w->Deploy();
	Check( e.state.weaponanim == sDE && e.w->m_fDrawnBefore == 1, "P15p USP: the first draw of an empty USP plays draw_empty, not draw_initial" );
	e.w->m_fDrawnBefore = 0;
	e.state.weaponanim = -99;
	e.w->Deploy();
	Check( e.state.weaponanim == sDE, "P15p USP: a fresh empty USP (flag 0) draws draw_empty" );
	e.w->Holster();
	e.state.weaponanim = -99;
	e.w->Deploy();
	Check( e.w->m_fDrawnBefore == 1 && e.state.weaponanim == sDE, "P15p USP: Holster does not clear the drawn flag" );
	UspSim n( 12, 0 );
	n.w->Deploy();
	Check( n.state.weaponanim == sDI, "P15p USP: a fresh instance plays draw_initial" );
	n.w->Holster();
	n.state.weaponanim = -99;
	n.w->Deploy();
	Check( n.state.weaponanim == sD, "P15p USP: after a drop and pick-up (same instance, flag kept 1) the draw is draw, not draw_initial" );

	// holster
	UspSim h( 12, 24 );
	h.w->Deploy();
	h.Run( 200, 0 );
	snprintf( name, sizeof( name ), "P15p USP: HolsterLength is the model's 0.4333 s (%.4f)", h.w->HolsterLength() );
	Check( Near( h.w->HolsterLength(), 0.4333 ), name );
	h.w->m_fInReload = 1;
	h.w->m_fReloadQueued = 1;
	h.state.weaponanim = -99;
	Check( h.w->StartHolster() && h.state.weaponanim == sH && h.w->m_fInReload == 0 && h.w->m_fReloadQueued == 0,
		"P15p USP: StartHolster plays holster and cancels a running and a queued reload" );
	UspSim he( 0, 24 );
	he.w->Deploy();
	he.Run( 200, 0 );
	he.state.weaponanim = -99;
	Check( Near( he.w->HolsterLength(), 0.4333 ) && he.w->StartHolster() && he.state.weaponanim == sHE, "P15p USP: an empty USP holsters with holster_empty" );
}

void TestNamedUspFallback( void )
{
	if( !UspModelInstalled() )
	{
		gEngfuncs.Con_Printf( "SKIP TestNamedUspFallback: the USP v_ model is not installed\n" );
		return;
	}
	UspItemInfo();
	UspSim s( 12, 24 );
	s.w->Deploy();
	s.Run( 200, 0 );
	s.state.viewmodel = 0;	// the model can no longer be read
	Check( Near( s.w->NamedAnimLength( Role::Draw ), HKUSP_DEPLOY_DELAY ) && Near( s.w->NamedAnimLength( Role::Reload ), HKUSP_RELOAD_TIME )
		&& Near( s.w->NamedAnimLength( Role::Shoot ), HKUSP_SHOOT_ANIM_TIME ), "P15p USP fallback: an unreadable model uses the constants (draw 0.75, reload 2.7, shoot 0.9333)" );
	Check( s.w->HolsterLength() == 0.0f && !s.w->StartHolster(), "P15p USP fallback: an unreadable model has no holster, the switch is instant" );
	s.Pull();
	s.Run( 100, 0 );
	Check( s.w->m_iClip == 11, "P15p USP fallback: a shot without a readable model still fires and does not crash" );
	s.Frame( IN_RELOAD );
	Check( Near( s.state.nextAttack, HKUSP_RELOAD_TIME, 0.02 ), "P15p USP fallback: the reload takes today's 2.7 s" );
}

void TestMigratedModelsComplete( void )
{
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( !e.namedAnims )
			continue;
		char path[128];
		snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP TestMigratedModelsComplete: %s v_ model not installed\n", e.code );
			continue;
		}
		uint32_t mask = 0;
		for( int r = 0; r < kRoleCount; r++ )
			if( tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( (Role)r )) < 0 )
				mask |= 1u << r;
		char list[200], name[300];
		MissingLabels( mask, list, sizeof( list ));
		snprintf( name, sizeof( name ), "P15p migrated model: %s v_ model has all 11 animations (missing: %s)", e.code, list );
		Check( mask == 0, name );
	}
}

// P15ao: the M4A1 on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestM4A1NamedSet( void )
{
	State st = State();
	CM4A1WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), M4A1_DEPLOY_DELAY ) && Near( probe.FallbackAnimLength( Role::Reload ), M4A1_RELOAD_TIME ) && Near( probe.FallbackAnimLength( Role::Shoot ), M4A1_SHOOT_ANIM_TIME ),
		"P15ao M4A1: named set, the fallback lengths are the constants" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( M4A1_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestM4A1NamedSet (model part): the M4A1 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 0.9667f, "draw" }, { Role::DrawInitial, 1.3f, "draw_initial" }, { Role::Shoot, 0.8f, "shoot" },
		{ Role::Reload, 2.0625f, "reload" }, { Role::ReloadEmpty, 2.5938f, "reload_empty" }, { Role::Holster, 0.433f, "holster" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  M4A1 %s length %.4f, expected %.3f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ao M4A1 installed model: draw 0.9667, draw_initial 1.3, shoot 0.8, reload 2.0625, reload_empty 2.5938, holster 0.433 s (the human's CS:S-converted model of 2026-12-19; within 1 ms)" );
}

// P15ap: the Scout on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestScoutNamedSet( void )
{
	State st = State();
	CScoutWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 1.2f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 1.2f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 40.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Shoot ), 48.0f / 36.0f )
		&& Near( probe.FallbackAnimLength( Role::ShootEmpty ), 16.0f / 36.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 38.0f / 33.0f ) && Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 2.0f ) && probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::Holster ) == 0.0f,
		"P15ap Scout: named set, the fallback lengths per role (draw 1.2, draw_initial 1.333, shoot 1.333, shoot_empty 0.444, reload 1.152, reload_empty 2.0, idle and holster 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( SCOUT_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestScoutNamedSet (model part): the Scout v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.2f, "draw" }, { Role::DrawEmpty, 1.2f, "draw_empty" }, { Role::DrawInitial, 1.3333f, "draw_initial" }, { Role::Shoot, 1.3333f, "shoot" }, { Role::ShootEmpty, 0.4444f, "shoot_empty" },
		{ Role::Reload, 1.1515f, "reload" }, { Role::ReloadEmpty, 2.0f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Scout %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ap Scout installed model: all named sequences found, draw 1.2, draw_initial 1.333, shoot 1.333, shoot_empty 0.444, reload 1.152, reload_empty 2.0, holster 0.433 s (within 1 ms)" );
	bool allNamed = true;
	for( int i = 0; i < kRoleCount; i++ )
		allNamed = allNamed && tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( (Role)i )) >= 0;
	Check( allNamed, "P15ap Scout installed model: the 11 named sequences are all present" );
}

// P15ar: the Dragunov on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
// P15av: the Colt Python on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestColtPythonNamedSet( void )
{
	State st = State();
	CColtPythonWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 17.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 17.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 48.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 26.0f / 35.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 26.0f / 35.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 97.0f / 34.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 97.0f / 34.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15av Colt: named set, the fallback lengths per role (draw 0.567, draw_initial 1.6, shoot 0.743, reload 2.853, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( COLTPYTHON_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestColtPythonNamedSet (model part): the Colt Python v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 0.5667f, "draw" }, { Role::DrawInitial, 1.6f, "draw_initial" }, { Role::DrawEmpty, 0.5667f, "draw_empty" }, { Role::Shoot, 0.7429f, "shoot" }, { Role::ShootEmpty, 0.7429f, "shoot_empty" },
		{ Role::Reload, 2.8529f, "reload" }, { Role::ReloadEmpty, 2.8529f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Colt %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15av Colt installed model: draw 0.567, draw_initial 1.6, draw_empty 0.567, shoot 0.743, shoot_empty 0.743, reload 2.853, reload_empty 2.853, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

// P15aw: the TMP on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestTMPNamedSet( void )
{
	State st = State();
	CTMPWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 30.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 30.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 67.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 20.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 20.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 72.0f / 35.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 83.0f / 35.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 14.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 14.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15aw TMP: named set, the fallback lengths per role (draw 1.0, draw_initial 2.233, shoot 0.667, reload 2.057, reload_empty 2.371, holster 0.467, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( TMP_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestTMPNamedSet (model part): the TMP v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.0f, "draw" }, { Role::DrawInitial, 2.2333f, "draw_initial" }, { Role::DrawEmpty, 1.0f, "draw_empty" }, { Role::Shoot, 0.6667f, "shoot" }, { Role::ShootEmpty, 0.6667f, "shoot_empty" },
		{ Role::Reload, 2.0571f, "reload" }, { Role::ReloadEmpty, 2.3714f, "reload_empty" }, { Role::Holster, 0.4667f, "holster" }, { Role::HolsterEmpty, 0.4667f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  TMP %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15aw TMP installed model: draw 1.0, draw_initial 2.233, draw_empty 1.0, shoot 0.667, shoot_empty 0.667, reload 2.057, reload_empty 2.371, holster 0.467, holster_empty 0.467 s (within 1 ms)" );
}

// P15ay.1: the Desert Eagle on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestDeagleNamedSet( void )
{
	State st = State();
	CDeagleWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 41.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 81.0f / 42.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 94.0f / 42.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15ay.1 Desert Eagle: named set, the fallback lengths per role (draw 1.067, draw_initial 1.367, shoot 1.067, reload 1.929, reload_empty 2.238, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( DEAGLE_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestDeagleNamedSet (model part): the Desert Eagle v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.0667f, "draw" }, { Role::DrawInitial, 1.3667f, "draw_initial" }, { Role::DrawEmpty, 1.0667f, "draw_empty" }, { Role::Shoot, 1.0667f, "shoot" }, { Role::ShootEmpty, 1.0667f, "shoot_empty" },
		{ Role::Reload, 1.9286f, "reload" }, { Role::ReloadEmpty, 2.2381f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Desert Eagle %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ay.1 Desert Eagle installed model: draw 1.067, draw_initial 1.367, draw_empty 1.067, shoot 1.067, shoot_empty 1.067, reload 1.929, reload_empty 2.238, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

// P15bl.1: the Five-seveN on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestFiveSevenNamedSet( void )
{
	State st = State();
	CFiveSevenWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 25.0f / 25.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 25.0f / 25.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 40.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 20.0f / 31.3043f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 20.0f / 31.3043f ) && Near( probe.FallbackAnimLength( Role::Reload ), 71.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 96.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15bl.1 Five-seveN: named set, the fallback lengths per role (draw 1.0, draw_initial 1.333, shoot 0.639, reload 2.367, reload_empty 3.2, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( FIVESEVEN_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestFiveSevenNamedSet (model part): the Five-seveN v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.0f, "draw" }, { Role::DrawInitial, 1.3333f, "draw_initial" }, { Role::DrawEmpty, 1.0f, "draw_empty" }, { Role::Shoot, 0.6389f, "shoot" }, { Role::ShootEmpty, 0.6389f, "shoot_empty" },
		{ Role::Reload, 2.3667f, "reload" }, { Role::ReloadEmpty, 3.2f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Five-seveN %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15bl.1 Five-seveN installed model: draw 1.0, draw_initial 1.333, draw_empty 1.0, shoot 0.639, shoot_empty 0.639, reload 2.367, reload_empty 3.2, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

// P15ca.13: the P228 on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestP228NamedSet( void )
{
	State st = State();
	CP228WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 30.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 30.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 43.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 9.0f / 18.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 9.0f / 23.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 72.0f / 28.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 95.0f / 28.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15ca.13 P228: named set, the fallback lengths per role (draw 1.0, draw_initial 1.433, shoot 0.5, shoot_empty 0.391, reload 2.571, reload_empty 3.393, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( P228_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestP228NamedSet (model part): the P228 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.0f, "draw" }, { Role::DrawInitial, 1.4333f, "draw_initial" }, { Role::DrawEmpty, 1.0f, "draw_empty" }, { Role::Shoot, 0.5f, "shoot" }, { Role::ShootEmpty, 0.3913f, "shoot_empty" },
		{ Role::Reload, 2.5714f, "reload" }, { Role::ReloadEmpty, 3.3929f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  P228 %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ca.13 P228 installed model: draw 1.0, draw_initial 1.433, draw_empty 1.0, shoot 0.5, shoot_empty 0.391, reload 2.571, reload_empty 3.393, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

// P15ca.8: the Beretta M9 on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestBerettaM9NamedSet( void )
{
	State st = State();
	CBerettaM9WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 20.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 20.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 32.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 18.0f / 25.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 18.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 66.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 78.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15ca.8 Beretta M9: named set, the fallback lengths per role (draw 0.667, draw_initial 1.067, shoot 0.72, shoot_empty 0.6, reload 2.2, reload_empty 2.6, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( BERETTAM9_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestBerettaM9NamedSet (model part): the Beretta M9 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 0.6667f, "draw" }, { Role::DrawInitial, 1.0667f, "draw_initial" }, { Role::DrawEmpty, 0.6667f, "draw_empty" }, { Role::Shoot, 0.72f, "shoot" }, { Role::ShootEmpty, 0.6f, "shoot_empty" },
		{ Role::Reload, 2.2f, "reload" }, { Role::ReloadEmpty, 2.6f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Beretta M9 %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ca.8 Beretta M9 installed model: draw 0.667, draw_initial 1.067, draw_empty 0.667, shoot 0.72, shoot_empty 0.6, reload 2.2, reload_empty 2.6, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

// P15ay.2: the Galil on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestGalilNamedSet( void )
{
	State st = State();
	CGalilWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 25.0f / 32.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 25.0f / 32.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 35.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 30.0f / 35.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 30.0f / 35.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 76.0f / 42.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 102.0f / 42.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15ay.2 Galil: named set, the fallback lengths per role (draw 0.781, draw_initial 1.167, shoot 0.857, reload 1.810, reload_empty 2.429, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( GALIL_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestGalilNamedSet (model part): the Galil v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 0.7813f, "draw" }, { Role::DrawInitial, 1.1667f, "draw_initial" }, { Role::DrawEmpty, 0.7813f, "draw_empty" }, { Role::Shoot, 0.8571f, "shoot" }, { Role::ShootEmpty, 0.8571f, "shoot_empty" },
		{ Role::Reload, 1.8095f, "reload" }, { Role::ReloadEmpty, 2.4286f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Galil %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ay.2 Galil installed model: draw 0.781, draw_initial 1.167, draw_empty 0.781, shoot 0.857, shoot_empty 0.857, reload 1.810, reload_empty 2.429, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

// P15bf.1: the UMP-45 on the human's v_ model: the lengths the named set reads (SKIP when the model is not installed)
void TestUMP45NamedSet( void )
{
	State st = State();
	CUMP45WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 31.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 31.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 45.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 21.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 21.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 82.0f / 32.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 109.0f / 32.0f ) && Near( probe.FallbackAnimLength( Role::Holster ), 13.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::HolsterEmpty ), 13.0f / 30.0f )
		&& probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
		"P15bf.1 UMP-45: named set, the fallback lengths per role (draw 1.033, draw_initial 1.5, shoot 0.7, reload 2.5625, reload_empty 3.406, holster 0.433, idle 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( UMP45_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestUMP45NamedSet (model part): the UMP-45 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.0333f, "draw" }, { Role::DrawInitial, 1.5f, "draw_initial" }, { Role::DrawEmpty, 1.0333f, "draw_empty" }, { Role::Shoot, 0.7f, "shoot" }, { Role::ShootEmpty, 0.7f, "shoot_empty" },
		{ Role::Reload, 2.5625f, "reload" }, { Role::ReloadEmpty, 3.4063f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  UMP-45 %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15bf.1 UMP-45 installed model: draw 1.033, draw_initial 1.5, draw_empty 1.033, shoot 0.7, shoot_empty 0.7, reload 2.5625, reload_empty 3.406, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

void TestDragunovNamedSet( void )
{
	State st = State();
	CDragunovWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Draw ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawEmpty ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 42.0f / 30.0f )
		&& Near( probe.FallbackAnimLength( Role::Shoot ), 31.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 31.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Reload ), 73.0f / 38.0f )
		&& Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 102.0f / 38.0f ) && probe.FallbackAnimLength( Role::Idle ) == 0.0f && probe.FallbackAnimLength( Role::Holster ) == 0.0f,
		"P15ar Dragunov: named set, the fallback lengths per role (draw 1.067, draw_initial 1.4, shoot 1.033, shoot_empty 1.033, reload 1.921, reload_empty 2.684, idle and holster 0)" );
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( DRAGUNOV_CODE, "v" ), &idx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestDragunovNamedSet (model part): the Dragunov v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { Role role; float len; const char *what; } rows[] = {
		{ Role::Draw, 1.0667f, "draw" }, { Role::DrawInitial, 1.4f, "draw_initial" }, { Role::DrawEmpty, 1.0667f, "draw_empty" }, { Role::Shoot, 1.0333f, "shoot" }, { Role::ShootEmpty, 1.0333f, "shoot_empty" },
		{ Role::Reload, 1.9211f, "reload" }, { Role::ReloadEmpty, 2.6842f, "reload_empty" }, { Role::Holster, 0.4333f, "holster" }, { Role::HolsterEmpty, 0.4333f, "holster_empty" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( r.role ));
		const float got = seq >= 0 ? tf_shoot_anim::SequenceLength( hdr, seq ) : -1.0f;
		const bool good = fabsf( got - r.len ) <= 0.001f;
		if( !good )
			gEngfuncs.Con_Printf( "  Dragunov %s length %.4f, expected %.4f\n", r.what, got, r.len );
		ok = ok && good;
	}
	Check( ok, "P15ar Dragunov installed model: draw 1.067, draw_initial 1.4, draw_empty 1.067, shoot 1.033, shoot_empty 1.033, reload 1.921, reload_empty 2.684, holster 0.433, holster_empty 0.433 s (within 1 ms)" );
}

void TestNonMigratedUnchanged( void )
{
	bool onlyMigrated = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		onlyMigrated = onlyMigrated && ( e.namedAnims == ( e.weaponId == WEAPON_FIVESEVEN || e.weaponId == WEAPON_BERETTAM9 || e.weaponId == WEAPON_P228 || e.weaponId == WEAPON_HKUSP || e.weaponId == WEAPON_GLOCK18 || e.weaponId == WEAPON_SG552 || e.weaponId == WEAPON_AK47 || e.weaponId == WEAPON_AUGA3 || e.weaponId == WEAPON_AWP || e.weaponId == WEAPON_AR10 || e.weaponId == WEAPON_MP7 || e.weaponId == WEAPON_MP5NAVY || e.weaponId == WEAPON_P90 || e.weaponId == WEAPON_FAMASG2 || e.weaponId == WEAPON_MAC10 || e.weaponId == WEAPON_M4A1 || e.weaponId == WEAPON_SCOUT || e.weaponId == WEAPON_DRAGUNOV || e.weaponId == WEAPON_COLTPYTHON || e.weaponId == WEAPON_TMP || e.weaponId == WEAPON_DEAGLE || e.weaponId == WEAPON_GALIL || e.weaponId == WEAPON_UMP45 || e.weaponId == WEAPON_TF_METER ));	// P15bf.1: the UMP-45	// P15ay.1: the Desert Eagle	// P15aw: the TMP	// P15av: the Colt Python	// P15ar: the Dragunov	// P15ap: the Scout	// P15ao: the M4A1	// P15an: the MAC-10	// P15am: the FAMAS G2	// P15aj: the P90	// P15ah: the MP7	// P15ae: weapon_meter runs on the AR-10 named set
	}
	Check( onlyMigrated, "P15p / P15q / P15u / P15w / P15aa / P15ab / P15ah / P15aj / P15am / P15an / P15ao / P15ap / P15ar registry: the HK USP, the Glock 18, the SG 552, the AK-47, the AUG A3, the AWP, the AR-10, the MP7, the MP5 (P15au.2), the P90, the FAMAS G2, the MAC-10, the M4A1, the Scout, the Dragunov, the Colt Python (P15av) and the TMP (P15aw) run on the named set; the other weapons keep their index lists" );

	State st = State();
	CC4WeaponContext c4( std::make_unique<CClientWeaponLayerImpl>( st ));	// P15av: the one shipped weapon with no animation set (the Colt moved to the named set)
	CMac10WeaponContext mac( std::make_unique<CClientWeaponLayerImpl>( st ));
	CAK47WeaponContext ak( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( !c4.UsesNamedAnims() && c4.HolsterLength() == 0.0f
		&& !c4.StartHolster(), "P15p non-migrated weapon (C4, P15av): no named set, no holster wait, StartHolster refuses (instant switch as today)" );
	Check( CColtPythonWeaponContext( std::make_unique<CClientWeaponLayerImpl>( st )).UsesNamedAnims(), "P15av: the Colt Python context runs on the named set" );
	Check( ak.UsesNamedAnims(), "P15u: the AK-47 context runs on the named set" );
	Check( mac.UsesNamedAnims(), "P15an: the MAC-10 context runs on the named set" );
	// P15aa: the AWP (the human's build_awp model) runs on the named set; the fallback lengths match that model (used only when it cannot be read)
	CAWPWeaponContext awp( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( awp.UsesNamedAnims() && fabs( awp.FallbackAnimLength( Role::Shoot ) - 67.0f / 35.0f ) < 1e-4f && fabs( awp.FallbackAnimLength( Role::ShootEmpty ) - 19.0f / 35.0f ) < 1e-4f
		&& fabs( awp.FallbackAnimLength( Role::Draw ) - 31.0f / 30.0f ) < 1e-4f && fabs( awp.FallbackAnimLength( Role::DrawEmpty ) - 31.0f / 30.0f ) < 1e-4f
		&& fabs( awp.FallbackAnimLength( Role::DrawInitial ) - 70.0f / 30.0f ) < 1e-4f && fabs( awp.FallbackAnimLength( Role::Reload ) - AWP_RELOAD_TIME ) < 1e-4f
		&& fabs( awp.FallbackAnimLength( Role::ReloadEmpty ) - AWP_RELOAD_TIME ) < 1e-4f && awp.FallbackAnimLength( Role::Idle ) == 0.0f && awp.FallbackAnimLength( Role::Holster ) == 0.0f,
		"P15aa AWP: named set; FallbackAnimLength shoot 1.9143 s, shoot_empty 0.5429 s (P15dd.3), draw / draw_empty 1.0333 s, draw_initial 2.3333 s, reload 2.9 s, idle and holster 0" );
}

// ---- the real client prediction through a holster switch
void TestPredictedHolsterReal( void )
{
	if( !UspModelInstalled() )
	{
		gEngfuncs.Con_Printf( "SKIP TestPredictedHolsterReal: the USP v_ model is not installed\n" );
		return;
	}
	UspItemInfo();
	static local_state_t from, to;
	static usercmd_t cmd;
	CWeaponPredictingContext ctx;
	int uspIdx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( HKUSP_CODE, "v" ), &uspIdx );
	const studiohdr_t *hdr = TF_ClientStudioHeader( uspIdx );
	auto seqOf = [&]( const char *l ) { return tf_shoot_anim::FindSequenceByLabel( hdr, l ); };

	auto reset = [&]( int clip )
	{
		memset( &from, 0, sizeof( from ));
		memset( &to, 0, sizeof( to ));
		from.client.m_iId = WEAPON_HKUSP;
		from.client.viewmodel = uspIdx;
		from.client.health = 100;
		from.client.vuser4.x = 0;
		from.client.vuser4.y = 24;
		from.weapondata[WEAPON_HKUSP].m_iId = WEAPON_HKUSP;
		from.weapondata[WEAPON_HKUSP].m_iClip = clip;
		from.weapondata[WEAPON_HKUSP].m_iWeaponState = PackDrawn( tf_trigger::PackNetState( tf_trigger::kSemi, 0, 0 ), true );
		from.weapondata[WEAPON_AK47].m_iId = WEAPON_AK47;
		from.weapondata[WEAPON_AK47].m_iClip = 30;
		from.weapondata[WEAPON_AK47].m_iWeaponState = tf_trigger::PackNetState( tf_trigger::kFullAuto, 0, 0 );
		from.weapondata[WEAPON_COLTPYTHON].m_iId = WEAPON_COLTPYTHON;
		from.weapondata[WEAPON_COLTPYTHON].m_iClip = 6;
		from.weapondata[WEAPON_COLTPYTHON].m_iWeaponState = tf_trigger::PackNetState( tf_trigger::kSemi, 0, 0 );
	};
	double t = 0.0;
	auto step = [&]( int select, int buttons )
	{
		memcpy( &to, &from, sizeof( to ));
		memset( &cmd, 0, sizeof( cmd ));
		cmd.msec = 10;
		cmd.weaponselect = select;
		cmd.buttons = buttons;
		t += 0.01;
		ctx.PostThink( &from, &to, &cmd, false, t, 1234 + (uint32_t)( t * 1000 ));
		memcpy( &from, &to, sizeof( from ));
	};
	auto pending = [&]() { return (int)to.client.vuser3.x; };
	char name[220];

	// the owner starts a switch USP -> AK-47
	reset( 12 );
	step( 0, 0 );
	step( WEAPON_AK47, 0 );
	snprintf( name, sizeof( name ), "P15p prediction: selecting the AK-47 starts the USP holster (anim %d = holster %d, pending %d, hand %d, next attack %.3f)", to.client.weaponanim, seqOf( "holster" ), pending(), to.client.m_iId, to.client.m_flNextAttack );
	Check( to.client.weaponanim == seqOf( "holster" ) && pending() == WEAPON_AK47 && to.client.m_iId == WEAPON_HKUSP && Near( to.client.m_flNextAttack, 0.4233, 0.005 ), name );
	int cmds = 0, shots = 0;
	while( pending() && cmds < 100 )
	{
		const int clipBefore = from.weapondata[WEAPON_HKUSP].m_iClip;
		step( 0, IN_ATTACK );	// fire held through the holster
		shots += clipBefore != from.weapondata[WEAPON_HKUSP].m_iClip;
		cmds++;
	}
	snprintf( name, sizeof( name ), "P15p prediction: the holster ends after %d commands (about 43), the AK-47 is in hand (id %d), the USP fired %d times", cmds, to.client.m_iId, shots );
	Check( cmds >= 40 && cmds <= 46 && to.client.m_iId == WEAPON_AK47 && shots == 0 && from.weapondata[WEAPON_HKUSP].m_iClip == 12, name );

	// the same with an empty USP: holster_empty
	reset( 0 );
	step( 0, 0 );
	step( WEAPON_AK47, 0 );
	Check( to.client.weaponanim == seqOf( "holster_empty" ) && pending() == WEAPON_AK47, "P15p prediction: an empty USP holsters with holster_empty" );

	// a second request during the holster: the last one wins
	reset( 12 );
	step( 0, 0 );
	step( WEAPON_AK47, 0 );
	step( WEAPON_COLTPYTHON, 0 );
	Check( pending() == WEAPON_COLTPYTHON && to.client.m_iId == WEAPON_HKUSP, "P15p prediction: a second request during the holster replaces the target (the last request wins)" );
	step( WEAPON_COLTPYTHON, 0 );
	Check( pending() == WEAPON_COLTPYTHON, "P15p prediction: asking for the pending target again changes nothing" );

	// selecting the USP again cancels and plays draw
	step( WEAPON_HKUSP, 0 );
	snprintf( name, sizeof( name ), "P15p prediction: selecting the USP during its holster cancels the switch and plays draw (anim %d = %d, pending %d, next attack %.3f)", to.client.weaponanim, seqOf( "draw" ), pending(), to.client.m_flNextAttack );
	Check( pending() == 0 && to.client.m_iId == WEAPON_HKUSP && to.client.weaponanim == seqOf( "draw" ) && Near( to.client.m_flNextAttack, UspSeqLength( "draw" ) - 0.01f, 0.01 ), name );	// one 10 ms command after the draw started

	// a weapon with no holster animation switches at once (AK-47 -> USP)
	reset( 12 );
	from.client.m_iId = WEAPON_AK47;
	from.client.viewmodel = 0;
	step( 0, 0 );
	step( WEAPON_HKUSP, 0 );
	Check( pending() == 0 && to.client.m_iId == WEAPON_HKUSP, "P15p prediction: switching away from a weapon without a holster animation is instant (AK-47 -> USP)" );
}

// ---- P15p phase B: the p_ model pose
const studiohdr_t *LoadHeader( const char *path )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( path, &idx );
	return TF_ClientStudioHeader( idx );
}

int DeltaBits( const char *text, const char *block, const char *field )
{
	const char *b = strstr( text, block );
	if( !b ) return -1;
	char key[96];
	snprintf( key, sizeof( key ), "DEFINE_DELTA( %s,", field );
	const char *p = strstr( b, key );
	if( !p ) return -1;
	const char *t = strstr( p, "DT_INTEGER," );
	const char *eol = strchr( p, '\n' );
	if( !t || ( eol && t > eol )) return -2;
	return atoi( t + strlen( "DT_INTEGER," ));
}

void TestPoseSequence( void )
{
	using namespace tf_weapon_pose;
	const char *const both[] = { "idle", "idle_empty" };
	FakeModel m2( both, 2 );
	Check( PoseSequence( m2.hdr, false ) == 0 && PoseSequence( m2.hdr, true ) == 1, "P15p pose: (idle, idle_empty) -> loaded 0, empty 1" );
	const char *const at3[] = { "idle", "draw", "shoot", "idle_empty" };
	FakeModel m3( at3, 4 );
	Check( PoseSequence( m3.hdr, true ) == 3 && PoseSequence( m3.hdr, false ) == 0, "P15p pose: idle_empty at index 3 -> 3 when empty, 0 loaded" );
	const char *const none[] = { "idle", "draw" };
	FakeModel m4( none, 2 );
	Check( PoseSequence( m4.hdr, true ) == 0 && PoseSequence( m4.hdr, false ) == 0, "P15p pose: a model without idle_empty shows sequence 0 in both states (every weapon not migrated)" );
	const char *const mixed[] = { "IDLE", "IDLE_Empty" };
	FakeModel m5( mixed, 2 );
	Check( PoseSequence( m5.hdr, true ) == 1 && PoseSequence( m5.hdr, false ) == 0, "P15p pose: labels found case-insensitively" );
	Check( PoseSequence( nullptr, true ) == 0 && PoseSequence( nullptr, false ) == 0, "P15p pose: a null header -> 0" );

	const studiohdr_t *usp = LoadHeader( "models/weapons/hk-usp/p_hk-usp.mdl" );
	if( !usp ) gEngfuncs.Con_Printf( "SKIP TestPoseSequence: USP p_ model not installed\n" );
	else Check( PoseSequence( usp, false ) == 0 && PoseSequence( usp, true ) == 1, "P15p pose: installed USP p_ model -> idle 0, idle_empty 1" );
	const studiohdr_t *ak = LoadHeader( AK47_P_MODEL );
	if( !ak ) gEngfuncs.Con_Printf( "SKIP TestPoseSequence: AK-47 p_ model not installed\n" );
	else Check( PoseSequence( ak, false ) == 0 && PoseSequence( ak, true ) == 1, "P15u pose: installed AK-47 p_ model (the human's, named set) -> idle 0, idle_empty 1" );

	Check( PackPoseBits( false, false ) == 0 && PackPoseBits( true, false ) == kHandEmpty && PackPoseBits( false, true ) == kBackEmpty && PackPoseBits( true, true ) == 3, "P15p pose: PackPoseBits 4 combinations" );
	bool ok = true;
	for( int id = 0; id <= tf_back_weapon::kMaxId; id++ )
		for( int bits = 0; bits < 4; bits++ )
		{
			const int pc = PackPlayerClass( id, bits );
			ok = ok && BackIdOf( pc ) == id && PoseBitsOf( pc ) == bits && pc < ( 1 << kClassBits ) && HandEmpty( bits ) == HandEmpty( PoseBitsOf( pc )) && BackEmpty( bits ) == BackEmpty( PoseBitsOf( pc ));
		}
	Check( ok, "P15p / P15q pose: playerclass carrier round trip for every back id 0..63 x 4 pose combinations, value < 256" );
	Check( ( tf_back_weapon::kRenderTag & 7 ) == 0, "P15p pose: the back weapon render tag does not clash with the pose bits" );

	int len = 0;
	char *file = (char *)gEngfuncs.COM_LoadFile( "delta.lst", 5, &len );
	if( !file ) gEngfuncs.Con_Printf( "SKIP delta.lst: not loadable from the client\n" );
	else
	{
		Check( DeltaBits( file, "entity_state_player_t", "playerclass" ) == kClassBits, "P15p pose: delta.lst sends the player's playerclass with 8 bits" );
		gEngfuncs.COM_FreeFile( file );
	}
}

void TestPoseRenderRules( void )
{
	using namespace tf_weapon_pose;
	const char *const both[] = { "idle", "idle_empty" };
	FakeModel m( both, 2 );
	const int empty = PackPlayerClass( 7, PackPoseBits( true, false ) ), loaded = PackPlayerClass( 7, 0 );
	Check( HandSequence( m.hdr, true, PoseBitsOf( empty )) == 1, "P15p pose render: a player with the hand-empty bit shows idle_empty" );
	Check( HandSequence( m.hdr, true, PoseBitsOf( loaded )) == 0, "P15p pose render: a loaded player shows idle" );
	const char *const none[] = { "idle", "draw" };
	FakeModel n( none, 2 );
	Check( HandSequence( n.hdr, true, PoseBitsOf( empty )) == 0, "P15p pose render: a model without idle_empty shows 0 even with the bit set" );
	Check( HandSequence( m.hdr, false, PoseBitsOf( empty )) == 0, "P15p pose render: an NPC (not a player) keeps sequence 0 with the bit set" );
	Check( BackSequence( m.hdr, PackPoseBits( false, true )) == 1 && BackSequence( m.hdr, PackPoseBits( true, false )) == 0, "P15p pose render: a back weapon follows the back bit only (the hand bit does not change it)" );
	Check( BackSequence( n.hdr, PackPoseBits( true, true )) == 0, "P15p pose render: a back weapon whose model has no idle_empty shows 0" );
}

// ---- P15ai: the shotgun reload roles and the M3 on the 14-animation shotgun set
const char *const kShotgun14[] = { "idle", "idle_empty", "draw", "draw_initial", "draw_empty", "shoot", "shoot_empty", "start_reload", "start_reload_empty",
	"insert", "end_reload", "end_reload_empty", "holster", "holster_empty" };

void TestShotgunRoles( void )
{
	const char *const want[] = { "start_reload", "start_reload_empty", "insert", "end_reload", "end_reload_empty" };
	bool labels = true;
	for( int i = 0; i < kShotgunRoleCount; i++ )
		labels = labels && !strcmp( ShotgunRoleLabel( (ShotgunRole)i ), want[i] );
	Check( labels && kShotgunRoleCount == 5 && kShotgunSetSize == 14 && !strcmp( ShotgunRoleLabel( ShotgunRole::Count ), "" ),
		"P15ai shotgun roles: the 5 labels are exact and in order, the set has 14 names, out of range is empty" );
	Check( ShotgunFallback( ShotgunRole::StartReloadEmpty ) == ShotgunRole::StartReload && ShotgunFallback( ShotgunRole::EndReloadEmpty ) == ShotgunRole::EndReload
		&& ShotgunFallback( ShotgunRole::StartReload ) == ShotgunRole::StartReload && ShotgunFallback( ShotgunRole::Insert ) == ShotgunRole::Insert
		&& ShotgunFallback( ShotgunRole::EndReload ) == ShotgunRole::EndReload, "P15ai shotgun fallbacks: both _empty roles fall back, the 3 base roles return themselves" );
	Check( StartReloadRole( true ) == ShotgunRole::StartReloadEmpty && StartReloadRole( false ) == ShotgunRole::StartReload
		&& EndReloadRole( true ) == ShotgunRole::EndReloadEmpty && EndReloadRole( false ) == ShotgunRole::EndReload, "P15ai StartReloadRole / EndReloadRole follow the empty flag" );
	Check( kGunReloadMask == ( ( 1u << (int)Role::Reload ) | ( 1u << (int)Role::ReloadEmpty )), "P15ai: the gun reload mask is reload + reload_empty" );
}

void TestShotgunResolve( void )
{
	FakeModel m( kShotgun14, 14 );
	const ShotgunAnimSet s = ResolveShotgun( m.hdr );
	const AnimSet g = Resolve( m.hdr );
	bool ok = true;
	for( int i = 0; i < kShotgunRoleCount; i++ )
		ok = ok && s.seq[i] == 7 + i;
	bool gunOk = true;
	for( int r = 0; r < kRoleCount; r++ )
		if( r != (int)Role::Reload && r != (int)Role::ReloadEmpty )
			gunOk = gunOk && g.seq[r] >= 0;
	Check( ok && gunOk && ShotgunMissingMask( s ) == 0 && ( MissingMask( g ) & ~kGunReloadMask ) == 0,
		"P15ai shotgun resolve: the 14 names resolve (the gun roles but reload / reload_empty, and the 5 shotgun roles)" );

	const char *const shuffled[] = { "END_RELOAD_EMPTY", "Insert", "start_reload_empty", "end_reload", "START_reload" };
	FakeModel sh( shuffled, 5 );
	const ShotgunAnimSet ss = ResolveShotgun( sh.hdr );
	Check( ss.seq[(int)ShotgunRole::EndReloadEmpty] == 0 && ss.seq[(int)ShotgunRole::Insert] == 1 && ss.seq[(int)ShotgunRole::StartReloadEmpty] == 2
		&& ss.seq[(int)ShotgunRole::EndReload] == 3 && ss.seq[(int)ShotgunRole::StartReload] == 4, "P15ai shotgun resolve: shuffled order and mixed case resolve by name" );

	const char *const noEmpty[] = { "start_reload", "insert", "end_reload" };
	FakeModel ne( noEmpty, 3 );
	const ShotgunAnimSet ns = ResolveShotgun( ne.hdr );
	char list[100];
	ShotgunMissingLabels( ShotgunMissingMask( ns ), list, sizeof( list ));
	Check( PickShotgun( ns, ShotgunRole::StartReloadEmpty ) == 0 && PickShotgun( ns, ShotgunRole::EndReloadEmpty ) == 2
		&& ShotgunMissingMask( ns ) == ( ( 1u << (int)ShotgunRole::StartReloadEmpty ) | ( 1u << (int)ShotgunRole::EndReloadEmpty ) ) && !strcmp( list, "start_reload_empty,end_reload_empty" ),
		"P15ai shotgun resolve: a model without the _empty stages picks the base stage; the mask and labels name the 2 missing" );

	const char *const noInsert[] = { "start_reload", "end_reload" };
	FakeModel ni( noInsert, 2 );
	Check( PickShotgun( ResolveShotgun( ni.hdr ), ShotgunRole::Insert ) == -1 && PickShotgun( ResolveShotgun( ni.hdr ), ShotgunRole::Count ) == -1, "P15ai shotgun resolve: a model without insert gives -1" );

	const ShotgunAnimSet none = ResolveShotgun( nullptr );
	char all[100], nn[20];
	ShotgunMissingLabels( ShotgunMissingMask( none ), all, sizeof( all ));
	ShotgunMissingLabels( 0, nn, sizeof( nn ));
	bool allNeg = true;
	for( int i = 0; i < kShotgunRoleCount; i++ )
		allNeg = allNeg && none.seq[i] == -1;
	Check( allNeg && ShotgunMissingMask( none ) == ( 1u << 5 ) - 1 && !strcmp( nn, "none" ) && !strcmp( all, "start_reload,start_reload_empty,insert,end_reload,end_reload_empty" ),
		"P15ai shotgun resolve: a null header gives all -1 and the full mask; labels none / list" );
}

void TestShotgunModelsComplete( void )
{
	int rows = 0, twoSets = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( ( e.namedAnims ? 1 : 0 ) + ( e.grenadeAnims ? 1 : 0 ) + ( e.shotgunAnims ? 1 : 0 ) > 1 )
			twoSets++;
		if( !e.shotgunAnims )
			continue;
		rows++;
		char path[128];
		snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP TestShotgunModelsComplete: %s v_ model not installed\n", e.code );
			continue;
		}
		uint32_t mask = 0;
		for( int r = 0; r < kRoleCount; r++ )
			if( r != (int)Role::Reload && r != (int)Role::ReloadEmpty && tf_shoot_anim::FindSequenceByLabel( hdr, RoleLabel( (Role)r )) < 0 )
				mask |= 1u << r;
		uint32_t smask = ShotgunMissingMask( ResolveShotgun( hdr ));
		char l1[200], l2[200], name[500];
		MissingLabels( mask, l1, sizeof( l1 ));
		ShotgunMissingLabels( smask, l2, sizeof( l2 ));
		snprintf( name, sizeof( name ), "P15ai shotgun model: %s v_ model has all 14 animations (missing gun: %s, shotgun: %s)", e.code, l1, l2 );
		Check( mask == 0 && smask == 0, name );
	}
	Check( twoSets == 0 && rows == 3 && tf_weapon_registry::FindById( WEAPON_SERBU ) && tf_weapon_registry::FindById( WEAPON_SERBU )->shotgunAnims && tf_weapon_registry::FindById( WEAPON_M3 ) && tf_weapon_registry::FindById( WEAPON_M3 )->shotgunAnims
		&& tf_weapon_registry::FindById( WEAPON_XM1014 ) && tf_weapon_registry::FindById( WEAPON_XM1014 )->shotgunAnims,
		"P15ai/P15ak registry: no row sets two animation sets; exactly the M3, the XM1014 and the Serbu (P15ca.9) rows run on the shotgun set" );
}

template<class Ctx>
struct ShotgunSim
{
	State state;
	std::unique_ptr<Ctx> w;
	std::vector<int> seqs;
	std::vector<int> frameOf;	// the frame index of each recorded sequence
	int frameNo = 0;
	float dt = 0.01f;
	ShotgunSim( int clip, int reserve ) : state()
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 4242;
		w = std::make_unique<Ctx>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
		state.weaponanim = -99;
	}
	void Clear() { seqs.clear(); frameOf.clear(); }
	void Note()
	{
		if( state.weaponanim != -99 ) { seqs.push_back( state.weaponanim ); frameOf.push_back( frameNo ); state.weaponanim = -99; }
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;
		frameNo++;
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		Note();
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	void Pull() { Frame( IN_ATTACK ); Frame( 0 ); }
	void RunUntilIdle( int maxFrames ) { for( int i = 0; i < maxFrames && ( w->m_fInSpecialReload != 0 || i < 3 ); i++ ) Frame( 0 ); }
	int Seq( const char *label ) { return tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( state.viewmodel ), label ); }
	float Len( const char *label ) { return tf_shoot_anim::SequenceLength( TF_ClientStudioHeader( state.viewmodel ), Seq( label )); }
	int Count( int seq ) const { int n = 0; for( int s : seqs ) if( s == seq ) n++; return n; }
	int Frames( float s ) const { return (int)( s / dt ) + 15; }
};
using M3Sim = ShotgunSim<CM3WeaponContext>;
using XMSim = ShotgunSim<CXM1014WeaponContext>;	// P15ak
using SerbuSim = ShotgunSim<CSerbuWeaponContext>;	// P15ca.9

bool M3ModelInstalled( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( M3_V_MODEL, &idx );
	return idx > 0 && TF_ClientStudioHeader( idx ) != nullptr;
}

void M3ItemInfo()
{
	State st = State();
	CM3WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
	probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_M3] );
}

void TestM3NamedSim( void )
{
	M3ItemInfo();
	char name[300];
	if( !M3ModelInstalled() )
	{
		gEngfuncs.Con_Printf( "SKIP TestM3NamedSim (model part): the M3 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
	}
	else
	{
		// draw
		M3Sim d( 8, 32 );
		d.w->Deploy();
		const int sDI = d.Seq( "draw_initial" ), sD = d.Seq( "draw" ), sDE = d.Seq( "draw_empty" ), sIdle = d.Seq( "idle" ), sIE = d.Seq( "idle_empty" ), sShoot = d.Seq( "shoot" ), sSE = d.Seq( "shoot_empty" );
		const int sSR = d.Seq( "start_reload" ), sSRE = d.Seq( "start_reload_empty" ), sIns = d.Seq( "insert" ), sER = d.Seq( "end_reload" ), sERE = d.Seq( "end_reload_empty" ), sH = d.Seq( "holster" ), sHE = d.Seq( "holster_empty" );
		Check( d.state.weaponanim == sDI && Near( d.state.nextAttack, d.Len( "draw_initial" )) && d.w->m_fDrawnBefore == 1, "P15ai M3: a fresh weapon draws draw_initial, its length gates the first shot" );
		d.state.weaponanim = -99;
		d.w->Deploy();
		Check( d.state.weaponanim == sD, "P15ai M3: a later draw plays draw" );
		M3Sim de( 0, 32 );
		de.w->Deploy();
		Check( de.state.weaponanim == sDE, "P15ai M3: an empty M3 draws draw_empty" );

		// shoot: 2 shells -> shoot, shoot_empty; idle follows
		M3Sim s( 2, 0 );
		s.w->Deploy();
		s.Run( 200, 0 );
		s.Clear();
		s.Pull();
		Check( !s.seqs.empty() && s.seqs[0] == sShoot && s.w->m_iClip == 1 && Near( s.w->m_flNextPrimaryAttack, M3_CYCLE_TIME - 0.01f, 0.03 ), "P15ai M3: the shot plays shoot, cycle time 0.875 s is kept" );
		s.Run( 100, 0 );
		s.Clear();
		s.Pull();
		Check( !s.seqs.empty() && s.seqs[0] == sSE && s.w->m_iClip == 0, "P15ai M3: the last shell plays shoot_empty" );
		s.Clear();
		s.Run( s.Frames( s.Len( "shoot_empty" ) ), 0 );
		Check( !s.seqs.empty() && s.seqs.back() == sIE, "P15ai M3: after shoot_empty the idle_empty plays" );

		// reload from empty
		M3Sim r( 0, 32 );
		r.w->Deploy();
		r.Run( 200, 0 );
		r.Clear();
		r.Frame( IN_RELOAD );
		const bool latched = r.w->m_fReloadFromEmpty == 1;
		r.Run( 1000, 0 );
		bool order = r.seqs.size() >= 10 && r.seqs[0] == sSRE && r.seqs[9] == sERE;
		for( int i = 1; i <= 8 && order; i++ ) order = r.seqs[i] == sIns;
		snprintf( name, sizeof( name ), "P15ai M3: reload from empty plays start_reload_empty, 8 inserts, end_reload_empty (got %d stages), clip %d reserve %d", (int)r.seqs.size(), r.w->m_iClip, r.state.ammo[0] );
		Check( latched && order && r.w->m_iClip == 8 && r.state.ammo[0] == 24 && r.w->m_fReloadFromEmpty == 0 && r.seqs.size() >= 11 && r.seqs[10] == sIdle, name );
		// each stage starts at the previous stage's length
		bool timing = r.frameOf.size() >= 10;
		if( timing )
		{
			const float want[] = { r.Len( "start_reload_empty" ), r.Len( "insert" ), r.Len( "insert" ), r.Len( "insert" ), r.Len( "insert" ), r.Len( "insert" ), r.Len( "insert" ), r.Len( "insert" ), r.Len( "insert" ) };
			for( int i = 0; i < 9 && timing; i++ )
				timing = fabs( ( r.frameOf[i + 1] - r.frameOf[i] ) * r.dt - want[i] ) <= 0.025f;
		}
		snprintf( name, sizeof( name ), "P15ai M3: each reload stage starts when the previous stage's length is over (AC 12) [d0=%.3f want %.3f, d1=%.3f want %.3f, n=%d]", r.frameOf.size() > 1 ? ( r.frameOf[1] - r.frameOf[0] ) * r.dt : -1.0f,
			r.Len( "start_reload_empty" ), r.frameOf.size() > 2 ? ( r.frameOf[2] - r.frameOf[1] ) * r.dt : -1.0f, r.Len( "insert" ), (int)r.frameOf.size() );
		Check( timing, name );

		// top-up from 5
		M3Sim t( 5, 32 );
		t.w->Deploy();
		t.Run( 200, 0 );
		t.Clear();
		t.Frame( IN_RELOAD );
		t.Run( 800, 0 );
		Check( t.seqs.size() >= 5 && t.seqs[0] == sSR && t.seqs[1] == sIns && t.seqs[2] == sIns && t.seqs[3] == sIns && t.seqs[4] == sER && t.w->m_iClip == 8 && t.state.ammo[0] == 29, "P15ai M3: a top-up from 5 plays start_reload, 3 inserts, end_reload" );

		// latched end: a pull during insert 2 from empty
		M3Sim p( 0, 32 );
		p.w->Deploy();
		p.Run( 200, 0 );
		p.Clear();
		p.Frame( IN_RELOAD );
		for( int i = 0; i < 1000 && p.Count( sIns ) < 2; i++ ) p.Frame( 0 );
		p.Frame( IN_ATTACK );
		p.Run( 1000, 0 );
		snprintf( name, sizeof( name ), "P15ai M3: a pull during insert 2 (from empty) lets it finish, 2 shells, end_reload_empty, no shot (clip %d, inserts %d)", p.w->m_iClip, p.Count( sIns ) );
		Check( p.w->m_iClip == 2 && p.Count( sIns ) == 2 && p.Count( sERE ) == 1 && p.Count( sShoot ) == 0 && p.Count( sSE ) == 0, name );
		p.Clear();
		p.Pull();
		Check( !p.seqs.empty() && p.seqs[0] == sShoot && p.w->m_iClip == 1, "P15ai M3: after the reload ends, the next press fires (Q-S2)" );

		// a pull during start_reload_empty: the start runs to its end, then end_reload_empty, no shell
		M3Sim q( 0, 32 );
		q.w->Deploy();
		q.Run( 200, 0 );
		q.Clear();
		q.Frame( IN_RELOAD );
		q.Run( 20, 0 );
		q.Frame( IN_ATTACK );
		q.Run( 1000, 0 );
		const float startLen = q.Len( "start_reload_empty" );
		const bool startRan = q.frameOf.size() >= 2 && q.seqs[0] == sSRE && q.seqs[1] == sERE && fabs( ( q.frameOf[1] - q.frameOf[0] ) * q.dt - startLen ) <= 0.03f;
		Check( startRan && q.w->m_iClip == 0 && q.Count( sIns ) == 0 && q.Count( sShoot ) == 0, "P15ai M3: a pull during start_reload_empty: the start runs to its end, then end_reload_empty, no shell, no shot (Q-S1)" );
		q.Clear();
		q.Pull();
		Check( q.w->m_iClip == 0 && q.Count( sShoot ) == 0 && q.Count( sSE ) == 0, "P15ai M3: the next press on the still empty tube dry-fires" );

		// the reserve runs out
		M3Sim o( 0, 2 );
		o.w->Deploy();
		o.Run( 200, 0 );
		o.Clear();
		o.Frame( IN_RELOAD );
		o.Run( 600, 0 );
		Check( o.seqs.size() >= 4 && o.seqs[0] == sSRE && o.seqs[1] == sIns && o.seqs[2] == sIns && o.seqs[3] == sERE && o.w->m_iClip == 2 && o.state.ammo[0] == 0, "P15ai M3: 0 + 2 reserve: start_reload_empty, 2 inserts, end_reload_empty" );

		// full tube / no reserve: nothing starts
		M3Sim f( 8, 32 );
		f.w->Deploy();
		f.Run( 200, 0 );
		f.Clear();
		f.Frame( IN_RELOAD );
		f.Run( 20, 0 );
		M3Sim n( 3, 0 );
		n.w->Deploy();
		n.Run( 200, 0 );
		n.Clear();
		n.Frame( IN_RELOAD );
		n.Run( 20, 0 );
		Check( f.seqs.empty() && f.w->m_fInSpecialReload == 0 && n.seqs.empty() && n.w->m_fInSpecialReload == 0, "P15ai M3: a full tube or no spare shells starts nothing" );

		// holster mid-reload
		M3Sim h( 2, 32 );
		h.w->Deploy();
		h.Run( 200, 0 );
		h.Frame( IN_RELOAD );
		h.Run( 80, 0 );
		const bool running = h.w->m_fInSpecialReload != 0;
		h.state.weaponanim = -99;
		const bool started = h.w->StartHolster();
		Check( running && started && h.state.weaponanim == sH && h.w->m_fInSpecialReload == 0 && h.w->m_fReloadInterrupt == 0 && h.w->m_fReloadFromEmpty == 0,
			"P15ai M3: a switch mid-reload ends the reload, flags cleared, holster by the current count (2 shells: holster)" );
		h.w->Deploy();
		Check( h.w->m_fInSpecialReload == 0, "P15ai M3: drawing it again never resumes the reload" );
		M3Sim he( 0, 32 );
		he.w->Deploy();
		he.Run( 200, 0 );
		he.Frame( IN_RELOAD );
		he.Run( 30, 0 );
		he.state.weaponanim = -99;
		Check( he.w->StartHolster() && he.state.weaponanim == sHE && he.w->m_fReloadFromEmpty == 0, "P15ai M3: an empty M3 mid-reload holsters with holster_empty" );
		(void)sIdle;
	}

	// net round trip (no model needed)
	{
		State st = State();
		CM3WeaponContext a( std::make_unique<CClientWeaponLayerImpl>( st ));
		CM3WeaponContext b( std::make_unique<CClientWeaponLayerImpl>( st ));
		bool ok = true;
		for( int i = 0; i < 4; i++ )
		{
			a.m_fReloadInterrupt = i & 1;
			a.m_fReloadFromEmpty = ( i >> 1 ) & 1;
			WeaponNetExtra ex;
			a.WriteNetExtra( ex );
			b.m_fReloadInterrupt = 7;
			b.m_fReloadFromEmpty = 7;
			b.ReadNetExtra( ex );
			ok = ok && b.m_fReloadInterrupt == a.m_fReloadInterrupt && b.m_fReloadFromEmpty == a.m_fReloadFromEmpty && ex.iuser3 < ( 1 << 9 ) && ex.iuser3 == i;
		}
		Check( ok && m3::PackNetExtra( 1, 1 ) == 3 && m3::InterruptOf( 2 ) == 0 && m3::FromEmptyOf( 2 ) == 1, "P15ai M3: iuser3 round trip for the 4 flag combinations (bit 0 interrupt, bit 1 fromEmpty)" );
	}

	// unreadable model: the fallback constants, and a reload still completes
	{
		M3Sim u( 0, 32 );
		u.w->Deploy();
		u.Run( 200, 0 );
		u.state.viewmodel = 0;
		using tf_weapon_anim::ShotgunRole;
		Check( Near( u.w->ShotgunAnimLength( ShotgunRole::StartReload ), M3_START_RELOAD_ANIM_TIME ) && Near( u.w->ShotgunAnimLength( ShotgunRole::StartReloadEmpty ), M3_START_RELOAD_EMPTY_ANIM_TIME )
			&& Near( u.w->ShotgunAnimLength( ShotgunRole::Insert ), M3_INSERT_ANIM_TIME ) && Near( u.w->ShotgunAnimLength( ShotgunRole::EndReload ), M3_END_RELOAD_ANIM_TIME )
			&& Near( u.w->ShotgunAnimLength( ShotgunRole::EndReloadEmpty ), M3_END_RELOAD_EMPTY_ANIM_TIME ) && Near( u.w->NamedAnimLength( Role::Shoot ), M3_SHOOT_ANIM_TIME )
			&& Near( u.w->NamedAnimLength( Role::Draw ), M3_DRAW_ANIM_TIME ) && Near( u.w->NamedAnimLength( Role::DrawInitial ), M3_DRAW_INITIAL_ANIM_TIME ),
			"P15ai M3 fallback: an unreadable model uses the constants" );
		u.Frame( IN_RELOAD );
		u.Run( 1000, 0 );
		Check( u.w->m_iClip == 8 && u.state.ammo[0] == 24, "P15ai M3 fallback: a reload from empty still completes (8 shells)" );
	}
}

// ---- P15ak: the XM1014 on the 14-animation shotgun set (the M3 cases of P15ai with the XM1014's 7-shell tube and 0.25 s cycle)
bool XMModelInstalled( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( XM1014_V_MODEL, &idx );
	return idx > 0 && TF_ClientStudioHeader( idx ) != nullptr;
}

void TestXM1014NamedSim( void )
{
	{
		State st = State();
		CXM1014WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_XM1014] );
	}
	char name[300];
	if( !XMModelInstalled() )
	{
		gEngfuncs.Con_Printf( "SKIP TestXM1014NamedSim (model part): the XM1014 v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
	}
	else
	{
		// draw
		XMSim d( 7, 32 );
		d.w->Deploy();
		const int sDI = d.Seq( "draw_initial" ), sD = d.Seq( "draw" ), sDE = d.Seq( "draw_empty" ), sIdle = d.Seq( "idle" ), sIE = d.Seq( "idle_empty" ), sShoot = d.Seq( "shoot" ), sSE = d.Seq( "shoot_empty" );
		const int sSR = d.Seq( "start_reload" ), sSRE = d.Seq( "start_reload_empty" ), sIns = d.Seq( "insert" ), sER = d.Seq( "end_reload" ), sERE = d.Seq( "end_reload_empty" ), sH = d.Seq( "holster" ), sHE = d.Seq( "holster_empty" );
		Check( d.state.weaponanim == sDI && Near( d.state.nextAttack, d.Len( "draw_initial" )) && d.w->m_fDrawnBefore == 1, "P15ak XM1014: a fresh weapon draws draw_initial, its length gates the first shot" );
		d.state.weaponanim = -99;
		d.w->Deploy();
		Check( d.state.weaponanim == sD, "P15ak XM1014: a later draw plays draw" );
		XMSim de( 0, 32 );
		de.w->Deploy();
		Check( de.state.weaponanim == sDE, "P15ak XM1014: an empty XM1014 draws draw_empty" );

		// shoot: 2 shells -> shoot, shoot_empty; idle_empty follows
		XMSim s( 2, 0 );
		s.w->Deploy();
		s.Run( 250, 0 );
		s.Clear();
		s.Pull();
		Check( !s.seqs.empty() && s.seqs[0] == sShoot && s.w->m_iClip == 1 && Near( s.w->m_flNextPrimaryAttack, XM1014_CYCLE_TIME - 0.01f, 0.03 ), "P15ak XM1014: the shot plays shoot, cycle time 0.25 s is kept" );
		s.Run( 100, 0 );
		s.Clear();
		s.Pull();
		Check( !s.seqs.empty() && s.seqs[0] == sSE && s.w->m_iClip == 0, "P15ak XM1014: the last shell plays shoot_empty" );
		s.Clear();
		s.Run( s.Frames( s.Len( "shoot_empty" ) ), 0 );
		Check( !s.seqs.empty() && s.seqs.back() == sIE, "P15ak XM1014: after shoot_empty the idle_empty plays" );

		// reload from empty: start_reload_empty, 7 inserts, end_reload_empty, idle
		XMSim r( 0, 32 );
		r.w->Deploy();
		r.Run( 250, 0 );
		r.Clear();
		r.Frame( IN_RELOAD );
		const bool latched = r.w->m_fReloadFromEmpty == 1;
		r.Run( 1000, 0 );
		bool order = r.seqs.size() >= 9 && r.seqs[0] == sSRE && r.seqs[8] == sERE;
		for( int i = 1; i <= 7 && order; i++ ) order = r.seqs[i] == sIns;
		snprintf( name, sizeof( name ), "P15ak XM1014: reload from empty plays start_reload_empty, 7 inserts, end_reload_empty, idle (got %d stages), clip %d reserve %d", (int)r.seqs.size(), r.w->m_iClip, r.state.ammo[0] );
		Check( latched && order && r.w->m_iClip == 7 && r.state.ammo[0] == 25 && r.w->m_fReloadFromEmpty == 0 && r.seqs.size() >= 10 && r.seqs[9] == sIdle, name );
		bool timing = r.frameOf.size() >= 9;
		for( int i = 0; i < 8 && timing; i++ )
			timing = fabs( ( r.frameOf[i + 1] - r.frameOf[i] ) * r.dt - ( i == 0 ? r.Len( "start_reload_empty" ) : r.Len( "insert" ))) <= 0.025f;
		Check( timing, "P15ak XM1014: each reload stage starts when the previous stage's length is over" );

		// top-up from 5: start_reload, 2 inserts, end_reload
		XMSim t( 5, 32 );
		t.w->Deploy();
		t.Run( 250, 0 );
		t.Clear();
		t.Frame( IN_RELOAD );
		t.Run( 800, 0 );
		Check( t.seqs.size() >= 4 && t.seqs[0] == sSR && t.seqs[1] == sIns && t.seqs[2] == sIns && t.seqs[3] == sER && t.w->m_iClip == 7 && t.state.ammo[0] == 30, "P15ak XM1014: a top-up from 5 plays start_reload, 2 inserts, end_reload" );

		// a pull during insert 2 from empty: it finishes, end_reload_empty (latched), no shot; the next press fires
		XMSim p( 0, 32 );
		p.w->Deploy();
		p.Run( 250, 0 );
		p.Clear();
		p.Frame( IN_RELOAD );
		for( int i = 0; i < 1000 && p.Count( sIns ) < 2; i++ ) p.Frame( 0 );
		p.Frame( IN_ATTACK );
		p.Run( 1000, 0 );
		snprintf( name, sizeof( name ), "P15ak XM1014: a pull during insert 2 (from empty) lets it finish, 2 shells, end_reload_empty, no shot (clip %d, inserts %d)", p.w->m_iClip, p.Count( sIns ) );
		Check( p.w->m_iClip == 2 && p.Count( sIns ) == 2 && p.Count( sERE ) == 1 && p.Count( sShoot ) == 0 && p.Count( sSE ) == 0, name );
		p.Clear();
		p.Pull();
		Check( !p.seqs.empty() && p.seqs[0] == sShoot && p.w->m_iClip == 1, "P15ak XM1014: after the reload ends, the next press fires" );

		// a pull during start_reload_empty: the start runs to its end (the shotgun-set rule), then end_reload_empty, no shell
		XMSim q( 0, 32 );
		q.w->Deploy();
		q.Run( 250, 0 );
		q.Clear();
		q.Frame( IN_RELOAD );
		q.Run( 20, 0 );
		q.Frame( IN_ATTACK );
		q.Run( 1000, 0 );
		const bool startRan = q.frameOf.size() >= 2 && q.seqs[0] == sSRE && q.seqs[1] == sERE && fabs( ( q.frameOf[1] - q.frameOf[0] ) * q.dt - q.Len( "start_reload_empty" )) <= 0.03f;
		Check( startRan && q.w->m_iClip == 0 && q.Count( sIns ) == 0 && q.Count( sShoot ) == 0, "P15ak XM1014: a pull during start_reload_empty: the start runs to its end, then end_reload_empty, no shell, no shot" );

		// full tube / no reserve: nothing starts
		XMSim f( 7, 32 );
		f.w->Deploy();
		f.Run( 250, 0 );
		f.Clear();
		f.Frame( IN_RELOAD );
		f.Run( 20, 0 );
		XMSim n( 3, 0 );
		n.w->Deploy();
		n.Run( 250, 0 );
		n.Clear();
		n.Frame( IN_RELOAD );
		n.Run( 20, 0 );
		Check( f.seqs.empty() && f.w->m_fInSpecialReload == 0 && n.seqs.empty() && n.w->m_fInSpecialReload == 0, "P15ak XM1014: a full tube or no spare shells starts nothing" );

		// holster mid-reload
		XMSim h( 2, 32 );
		h.w->Deploy();
		h.Run( 250, 0 );
		h.Frame( IN_RELOAD );
		h.Run( 100, 0 );
		const bool running = h.w->m_fInSpecialReload != 0;
		h.state.weaponanim = -99;
		const bool started = h.w->StartHolster();
		Check( running && started && h.state.weaponanim == sH && h.w->m_fInSpecialReload == 0 && h.w->m_fReloadInterrupt == 0 && h.w->m_fReloadFromEmpty == 0,
			"P15ak XM1014: a switch mid-reload ends the reload, flags cleared, holster by the current count" );
		XMSim he( 0, 32 );
		he.w->Deploy();
		he.Run( 250, 0 );
		he.Frame( IN_RELOAD );
		he.Run( 30, 0 );
		he.state.weaponanim = -99;
		Check( he.w->StartHolster() && he.state.weaponanim == sHE && he.w->m_fReloadFromEmpty == 0, "P15ak XM1014: an empty XM1014 mid-reload holsters with holster_empty" );
	}

	// net round trip (no model needed)
	{
		State st = State();
		CXM1014WeaponContext a( std::make_unique<CClientWeaponLayerImpl>( st ));
		CXM1014WeaponContext b( std::make_unique<CClientWeaponLayerImpl>( st ));
		bool ok = true;
		for( int i = 0; i < 4; i++ )
		{
			a.m_fReloadInterrupt = i & 1;
			a.m_fReloadFromEmpty = ( i >> 1 ) & 1;
			WeaponNetExtra ex;
			a.WriteNetExtra( ex );
			b.m_fReloadInterrupt = 7;
			b.m_fReloadFromEmpty = 7;
			b.ReadNetExtra( ex );
			ok = ok && b.m_fReloadInterrupt == a.m_fReloadInterrupt && b.m_fReloadFromEmpty == a.m_fReloadFromEmpty && ex.iuser3 == i;
		}
		Check( ok, "P15ak XM1014: iuser3 round trip for the 4 flag combinations (bit 0 interrupt, bit 1 fromEmpty)" );
	}

	// unreadable model: the fallback constants, and a reload still completes
	{
		XMSim u( 0, 32 );
		u.w->Deploy();
		u.Run( 250, 0 );
		u.state.viewmodel = 0;
		using tf_weapon_anim::ShotgunRole;
		Check( Near( u.w->ShotgunAnimLength( ShotgunRole::StartReload ), XM1014_START_RELOAD_ANIM_TIME ) && Near( u.w->ShotgunAnimLength( ShotgunRole::StartReloadEmpty ), XM1014_START_RELOAD_EMPTY_ANIM_TIME )
			&& Near( u.w->ShotgunAnimLength( ShotgunRole::Insert ), XM1014_INSERT_ANIM_TIME ) && Near( u.w->ShotgunAnimLength( ShotgunRole::EndReload ), XM1014_END_RELOAD_ANIM_TIME )
			&& Near( u.w->ShotgunAnimLength( ShotgunRole::EndReloadEmpty ), XM1014_END_RELOAD_EMPTY_ANIM_TIME ) && Near( u.w->NamedAnimLength( Role::Shoot ), XM1014_SHOOT_ANIM_TIME )
			&& Near( u.w->NamedAnimLength( Role::Draw ), XM1014_DRAW_ANIM_TIME ) && Near( u.w->NamedAnimLength( Role::DrawInitial ), XM1014_DRAW_INITIAL_ANIM_TIME ),
			"P15ak XM1014 fallback: an unreadable model uses the constants" );
		u.Frame( IN_RELOAD );
		u.Run( 1000, 0 );
		Check( u.w->m_iClip == 7 && u.state.ammo[0] == 25, "P15ak XM1014 fallback: a reload from empty still completes (7 shells)" );
	}
}

// ---- P15ca.9: the Serbu Super-Shorty
bool SerbuModelInstalled( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( SERBU_V_MODEL, &idx );
	return idx > 0 && TF_ClientStudioHeader( idx ) != nullptr;
}

void TestSerbuShotgunSim( void )
{
	{
		State st = State();
		CSerbuWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_SERBU] );
	}
	char name[300];
	if( !SerbuModelInstalled() )
	{
		gEngfuncs.Con_Printf( "SKIP TestSerbuShotgunSim (model part): the Serbu v_ model is not installed (run scripts\\import-dev-assets.bat)\n" );
	}
	else
	{
		// draw
		SerbuSim d( 3, 32 );
		d.w->Deploy();
		const int sDI = d.Seq( "draw_initial" ), sD = d.Seq( "draw" ), sDE = d.Seq( "draw_empty" ), sIdle = d.Seq( "idle" ), sIE = d.Seq( "idle_empty" ), sShoot = d.Seq( "shoot" ), sSE = d.Seq( "shoot_empty" );
		const int sSR = d.Seq( "start_reload" ), sSRE = d.Seq( "start_reload_empty" ), sIns = d.Seq( "insert" ), sER = d.Seq( "end_reload" ), sERE = d.Seq( "end_reload_empty" ), sH = d.Seq( "holster" ), sHE = d.Seq( "holster_empty" );
		Check( d.state.weaponanim == sDI && Near( d.state.nextAttack, d.Len( "draw_initial" )) && d.w->m_fDrawnBefore == 1, "P15ca.9 Serbu: a fresh weapon draws draw_initial, its length gates the first shot" );
		d.state.weaponanim = -99;
		d.w->Deploy();
		Check( d.state.weaponanim == sD, "P15ca.9 Serbu: a later draw plays draw" );
		SerbuSim de( 0, 32 );
		de.w->Deploy();
		Check( de.state.weaponanim == sDE, "P15ca.9 Serbu: an empty Serbu draws draw_empty" );

		// shoot: 2 shells -> shoot, shoot_empty; idle_empty follows
		SerbuSim s( 2, 0 );
		s.w->Deploy();
		s.Run( 250, 0 );
		s.Clear();
		s.Pull();
		Check( !s.seqs.empty() && s.seqs[0] == sShoot && s.w->m_iClip == 1 && Near( s.w->m_flNextPrimaryAttack, SERBU_CYCLE_TIME - 0.01f, 0.03 ), "P15ca.9 Serbu: the shot plays shoot, cycle time 0.875 s is kept" );
		s.Run( 100, 0 );
		s.Clear();
		s.Pull();
		Check( !s.seqs.empty() && s.seqs[0] == sSE && s.w->m_iClip == 0, "P15ca.9 Serbu: the last shell plays shoot_empty" );
		s.Clear();
		s.Run( s.Frames( s.Len( "shoot_empty" ) ), 0 );
		Check( !s.seqs.empty() && s.seqs.back() == sIE, "P15ca.9 Serbu: after shoot_empty the idle_empty plays" );

		// reload from empty: start_reload_empty, 3 inserts, end_reload_empty, idle
		SerbuSim r( 0, 32 );
		r.w->Deploy();
		r.Run( 250, 0 );
		r.Clear();
		r.Frame( IN_RELOAD );
		const bool latched = r.w->m_fReloadFromEmpty == 1;
		r.Run( 1000, 0 );
		bool order = r.seqs.size() >= 5 && r.seqs[0] == sSRE && r.seqs[4] == sERE;
		for( int i = 1; i <= 3 && order; i++ ) order = r.seqs[i] == sIns;
		snprintf( name, sizeof( name ), "P15ca.9 Serbu: reload from empty plays start_reload_empty, 3 inserts, end_reload_empty, idle (got %d stages), clip %d reserve %d", (int)r.seqs.size(), r.w->m_iClip, r.state.ammo[0] );
		Check( latched && order && r.w->m_iClip == 3 && r.state.ammo[0] == 29 && r.w->m_fReloadFromEmpty == 0 && r.seqs.size() >= 6 && r.seqs[5] == sIdle, name );
		bool timing = r.frameOf.size() >= 5;
		for( int i = 0; i < 4 && timing; i++ )
			timing = fabs( ( r.frameOf[i + 1] - r.frameOf[i] ) * r.dt - ( i == 0 ? r.Len( "start_reload_empty" ) : r.Len( "insert" ))) <= 0.025f;
		Check( timing, "P15ca.9 Serbu: each reload stage starts when the previous stage's length is over" );

		// top-up from 1: start_reload, 2 inserts, end_reload
		SerbuSim t( 1, 32 );
		t.w->Deploy();
		t.Run( 250, 0 );
		t.Clear();
		t.Frame( IN_RELOAD );
		t.Run( 800, 0 );
		Check( t.seqs.size() >= 4 && t.seqs[0] == sSR && t.seqs[1] == sIns && t.seqs[2] == sIns && t.seqs[3] == sER && t.w->m_iClip == 3 && t.state.ammo[0] == 30 && t.w->m_iClip <= SERBU_MAX_CLIP, "P15ca.9 Serbu: a top-up from 1 plays start_reload, 2 inserts, end_reload" );

		// a pull during insert 2 from empty: it finishes, end_reload_empty (latched), no shot; the next press fires
		SerbuSim p( 0, 32 );
		p.w->Deploy();
		p.Run( 250, 0 );
		p.Clear();
		p.Frame( IN_RELOAD );
		for( int i = 0; i < 1000 && p.Count( sIns ) < 2; i++ ) p.Frame( 0 );
		p.Frame( IN_ATTACK );
		p.Run( 1000, 0 );
		snprintf( name, sizeof( name ), "P15ca.9 Serbu: a pull during insert 2 (from empty) lets it finish, 2 shells, end_reload_empty, no shot (clip %d, inserts %d)", p.w->m_iClip, p.Count( sIns ) );
		Check( p.w->m_iClip == 2 && p.Count( sIns ) == 2 && p.Count( sERE ) == 1 && p.Count( sShoot ) == 0 && p.Count( sSE ) == 0, name );
		p.Clear();
		p.Pull();
		Check( !p.seqs.empty() && p.seqs[0] == sShoot && p.w->m_iClip == 1, "P15ca.9 Serbu: after the reload ends, the next press fires" );

		// a pull during start_reload_empty: the start runs to its end (the shotgun-set rule), then end_reload_empty, no shell
		SerbuSim q( 0, 32 );
		q.w->Deploy();
		q.Run( 250, 0 );
		q.Clear();
		q.Frame( IN_RELOAD );
		q.Run( 20, 0 );
		q.Frame( IN_ATTACK );
		q.Run( 1000, 0 );
		const bool startRan = q.frameOf.size() >= 2 && q.seqs[0] == sSRE && q.seqs[1] == sERE && fabs( ( q.frameOf[1] - q.frameOf[0] ) * q.dt - q.Len( "start_reload_empty" )) <= 0.03f;
		Check( startRan && q.w->m_iClip == 0 && q.Count( sIns ) == 0 && q.Count( sShoot ) == 0, "P15ca.9 Serbu: a pull during start_reload_empty: the start runs to its end, then end_reload_empty, no shell, no shot" );

		// full tube / no reserve: nothing starts
		SerbuSim f( 3, 32 );
		f.w->Deploy();
		f.Run( 250, 0 );
		f.Clear();
		f.Frame( IN_RELOAD );
		f.Run( 20, 0 );
		SerbuSim n( 1, 0 );
		n.w->Deploy();
		n.Run( 250, 0 );
		n.Clear();
		n.Frame( IN_RELOAD );
		n.Run( 20, 0 );
		Check( f.seqs.empty() && f.w->m_fInSpecialReload == 0 && n.seqs.empty() && n.w->m_fInSpecialReload == 0, "P15ca.9 Serbu: a full tube or no spare shells starts nothing" );

		// holster mid-reload
		SerbuSim h( 2, 32 );
		h.w->Deploy();
		h.Run( 250, 0 );
		h.Frame( IN_RELOAD );
		h.Run( 100, 0 );
		const bool running = h.w->m_fInSpecialReload != 0;
		h.state.weaponanim = -99;
		const bool started = h.w->StartHolster();
		Check( running && started && h.state.weaponanim == sH && h.w->m_fInSpecialReload == 0 && h.w->m_fReloadInterrupt == 0 && h.w->m_fReloadFromEmpty == 0,
			"P15ca.9 Serbu: a switch mid-reload ends the reload, flags cleared, holster by the current count" );
		SerbuSim he( 0, 32 );
		he.w->Deploy();
		he.Run( 250, 0 );
		he.Frame( IN_RELOAD );
		he.Run( 30, 0 );
		he.state.weaponanim = -99;
		Check( he.w->StartHolster() && he.state.weaponanim == sHE && he.w->m_fReloadFromEmpty == 0, "P15ca.9 Serbu: an empty Serbu mid-reload holsters with holster_empty" );
	}


	// no chamber: a reload from 1 or 2 shells fills to 3, never 4; a full tube starts nothing; one spare shell from empty gives one insert and end_reload_empty
	if( SerbuModelInstalled() )
	{
		SerbuSim o( 2, 32 );
		o.w->Deploy();
		o.Run( 250, 0 );
		o.Clear();
		o.Frame( IN_RELOAD );
		o.Run( 800, 0 );
		const int sIns = o.Seq( "insert" ), sSR = o.Seq( "start_reload" ), sER = o.Seq( "end_reload" );
		Check( o.w->m_iClip == 3 && o.state.ammo[0] == 31 && o.Count( sIns ) == 1 && !o.seqs.empty() && o.seqs[0] == sSR && o.Count( sER ) == 1, "P15ca.9 Serbu: a reload from 2 shells inserts one shell, clip 3 (never 4), reserve 31" );
		SerbuSim one( 0, 1 );
		one.w->Deploy();
		one.Run( 250, 0 );
		one.Clear();
		one.Frame( IN_RELOAD );
		one.Run( 800, 0 );
		Check( one.w->m_iClip == 1 && one.state.ammo[0] == 0 && one.Count( one.Seq( "insert" )) == 1 && one.Count( one.Seq( "end_reload_empty" )) == 1, "P15ca.9 Serbu: one spare shell from empty gives one insert and end_reload_empty" );
	}

	// net round trip (no model needed)
	{
		State st = State();
		CSerbuWeaponContext a( std::make_unique<CClientWeaponLayerImpl>( st ));
		CSerbuWeaponContext b( std::make_unique<CClientWeaponLayerImpl>( st ));
		bool ok = true;
		for( int i = 0; i < 4; i++ )
		{
			a.m_fReloadInterrupt = i & 1;
			a.m_fReloadFromEmpty = ( i >> 1 ) & 1;
			WeaponNetExtra ex;
			a.WriteNetExtra( ex );
			b.m_fReloadInterrupt = 7;
			b.m_fReloadFromEmpty = 7;
			b.ReadNetExtra( ex );
			ok = ok && b.m_fReloadInterrupt == a.m_fReloadInterrupt && b.m_fReloadFromEmpty == a.m_fReloadFromEmpty && ex.iuser3 == i;
		}
		Check( ok, "P15ca.9 Serbu: iuser3 round trip for the 4 flag combinations (bit 0 interrupt, bit 1 fromEmpty)" );
	}

	// unreadable model: the fallback constants, and a reload still completes
	{
		SerbuSim u( 0, 32 );
		u.w->Deploy();
		u.Run( 250, 0 );
		u.state.viewmodel = 0;
		using tf_weapon_anim::ShotgunRole;
		Check( Near( u.w->ShotgunAnimLength( ShotgunRole::StartReload ), SERBU_START_RELOAD_ANIM_TIME ) && Near( u.w->ShotgunAnimLength( ShotgunRole::StartReloadEmpty ), SERBU_START_RELOAD_EMPTY_ANIM_TIME )
			&& Near( u.w->ShotgunAnimLength( ShotgunRole::Insert ), SERBU_INSERT_ANIM_TIME ) && Near( u.w->ShotgunAnimLength( ShotgunRole::EndReload ), SERBU_END_RELOAD_ANIM_TIME )
			&& Near( u.w->ShotgunAnimLength( ShotgunRole::EndReloadEmpty ), SERBU_END_RELOAD_EMPTY_ANIM_TIME ) && Near( u.w->NamedAnimLength( Role::Shoot ), SERBU_SHOOT_ANIM_TIME )
			&& Near( u.w->NamedAnimLength( Role::Draw ), SERBU_DRAW_ANIM_TIME ) && Near( u.w->NamedAnimLength( Role::DrawInitial ), SERBU_DRAW_INITIAL_ANIM_TIME ),
			"P15ca.9 Serbu fallback: an unreadable model uses the constants" );
		u.Frame( IN_RELOAD );
		u.Run( 1000, 0 );
		Check( u.w->m_iClip == 3 && u.state.ammo[0] == 29, "P15ca.9 Serbu fallback: a reload from empty still completes (3 shells)" );
	}
}

void WeaponAnimSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestAnimRoles();
	TestAnimSetResolve();
	TestDrawnFlagPack();
	TestSwitchStateMachine();
	TestNamedUspSim();
	TestNamedUspFallback();
	TestMigratedModelsComplete();
	TestNonMigratedUnchanged();
	TestShotgunRoles();
	TestShotgunResolve();
	TestShotgunModelsComplete();
	TestM3NamedSim();
	TestXM1014NamedSim();
	TestSerbuShotgunSim();	// P15ca.9
	TestM4A1NamedSet();	// P15ao
	TestScoutNamedSet();	// P15ap
	TestDragunovNamedSet();	// P15ar
	TestColtPythonNamedSet();	// P15av
	TestTMPNamedSet();	// P15aw
	TestDeagleNamedSet();	// P15ay.1
	TestFiveSevenNamedSet();	// P15bl.1
	TestBerettaM9NamedSet();	// P15ca.8
	TestP228NamedSet();	// P15ca.13
	TestGalilNamedSet();	// P15ay.2
	TestUMP45NamedSet();	// P15bf.1
	TestPredictedHolsterReal();
	TestPoseSequence();
	TestPoseRenderRules();
	gEngfuncs.Con_Printf( "tf_weapon_anim_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_WeaponAnim_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_weapon_anim_selftest", WeaponAnimSelfTest_f );
}

#endif // TF_DEV_TESTS
