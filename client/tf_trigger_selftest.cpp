/*
tf_trigger_selftest.cpp - tf_trigger_selftest console command (Tactical Force P12i)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the firing modes (tf_trigger_mode.h), the reload gate (tf_reload_gate.h), the shoot-animation length (tf_shoot_anim.h) and the real
CBaseWeaponContext::ItemPostFrame through a test-only weapon context.
Run it IN A MAP: it constructs weapon contexts, whose constructors precache events (the main menu is not supported).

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
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_reload_gate.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_dev_primary.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/tf_accuracy.h"
#include <math.h>
#include <string.h>
#include <type_traits>
#include <memory>

using namespace tf_trigger;

namespace
{
int g_passed, g_failed;
typedef CWeaponPredictingContext::PlayerState State;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( double a, double b, double eps = 1e-4 ) { return fabs( a - b ) <= eps; }

// ---- a test-only weapon: the real CBaseWeaponContext::ItemPostFrame, with a shoot animation of length L and a cycle time C
const int kTestId = 31;

class CTestWeapon : public CBaseWeaponContext
{
public:
	CTestWeapon( State &state, ModeDef modes, float shootLen, float cycle ) :
		CBaseWeaponContext( std::make_unique<CClientWeaponLayerImpl>( state ), false, false, modes ),
		m_len( shootLen ), m_cycle( cycle ), m_shots( 0 ), m_dry( 0 )
	{
		m_iId = kTestId;
	}
	void PrimaryAttack() override
	{
		if( m_iClip <= 0 )
		{
			m_dry++;
			m_flNextPrimaryAttack = 0.2f;
			m_fTriggerLatched = tf_semiauto::NextTriggerLatch( m_fTriggerLatched, true, true );	// as every TF weapon's dry click
			return;
		}
		m_iClip--;
		m_shots++;
		SendShootAnim( 1 );
		m_flNextPrimaryAttack = m_cycle;
	}
	void Reload() override { DefaultReload( 10, 2, 2.0f ); }
	float FallbackShootAnimLength( int iAnim ) const override { return iAnim == 1 ? m_len : 0.0f; }

	float m_len, m_cycle;
	int m_shots, m_dry;
};

// one frame of the weapon time base, in the order of the client prediction: ItemPostFrame, then the timers count down
struct Sim
{
	State state;
	std::unique_ptr<CTestWeapon> w;
	float dt;
	int frame;
	int shotFrame, reloadFrame, reloadStarts;	// first shot frame, frame of the first reload start (-1 none), number of starts
	int lastShots;

	Sim( ModeDef modes, float len, float cycle, float frameTime, int clip = 10, int reserve = 30 ) :
		state(), dt( frameTime ), frame( 0 ), shotFrame( -1 ), reloadFrame( -1 ), reloadStarts( 0 ), lastShots( 0 )
	{
		state.runfuncs = false;
		state.time = 0.0;
		w = std::make_unique<CTestWeapon>( state, modes, len, cycle );
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}

	void Frame( int buttons )
	{
		state.buttons = buttons;
		const bool was = w->m_fInReload != 0;
		w->ItemPostFrame();
		if( w->m_shots != lastShots )
		{
			if( shotFrame < 0 ) shotFrame = frame;
			lastShots = w->m_shots;
		}
		if( !was && w->m_fInReload )
		{
			if( reloadFrame < 0 ) reloadFrame = frame;
			reloadStarts++;
		}
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	double Time() const { return frame * (double)dt; }
};

const int kFire = IN_ATTACK, kReload = IN_RELOAD;

struct WeaponCase { const char *name; float L, C; };
const WeaponCase kCases[] = {
	{ "USP", 0.3667f, 0.15f }, { "Colt", 0.7429f, 0.75f }, { "Colt last round", 0.6500f, 0.75f }, { "AWP", 1.9143f, 1.45f }, { "M3", 1.0556f, 0.875f },
};

// ---- tests

void TestModeFlags( void )
{
	Check( kSemi == 1 && kFullAuto == 2 && ( kSemi & kFullAuto ) == 0 && kKnownModes == 3 && kNone == 0, "modes: Semi 1, Full-Auto 2, disjoint, known mask 3, none 0" );
	Check( !IsSingleKnownMode( 0 ) && IsSingleKnownMode( 1 ) && IsSingleKnownMode( 2 ) && !IsSingleKnownMode( 3 ) && !IsSingleKnownMode( 4 ) && !IsSingleKnownMode( 255 ),
		"IsSingleKnownMode: 0 F, 1 T, 2 T, 3 F, 4 F, 255 F" );
	Check( !strcmp( ModeName( 0 ), "none" ) && !strcmp( ModeName( 1 ), "semi" ) && !strcmp( ModeName( 2 ), "full-auto" ) && !strcmp( ModeName( 3 ), "invalid" ),
		"ModeName: none, semi, full-auto, invalid" );
	const ModeDef both = { 3, kSemi }, bothFa = { 3, kFullAuto };
	Check( IsValidDef( kSemiOnly ) && IsValidDef( kLegacyAuto ) && IsValidDef( both ) && IsValidDef( bothFa ), "IsValidDef: kSemiOnly, kLegacyAuto, {3,Semi}, {3,Full-Auto} are valid" );
	const ModeDef emptyNone = { 0, kNone }, emptySemi = { 0, kSemi }, outside = { kSemi, kFullAuto }, unknownBit = { 4, kSemi }, mixedUnknown = { 5, kSemi };
	Check( !IsValidDef( emptyNone ) && !IsValidDef( emptySemi ) && !IsValidDef( outside ) && !IsValidDef( unknownBit ) && !IsValidDef( mixedUnknown ),
		"IsValidDef: empty mask, default outside the mask, unknown bits are invalid" );
}

void TestModeTable( void )
{
	// every registry row
	bool rowsOk = true, semiOk = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		rowsOk = rowsOk && IsValidDef( e.triggerModes ) && ( e.triggerModes.supported & ~kKnownModes ) == 0 && e.triggerModes.supported != 0;
		semiOk = semiOk && e.triggerModes.supported == kSemi && e.triggerModes.defaultMode == kSemi;
	}
	Check( rowsOk && tf_weapon_registry::Count() == 4, "registry: every TF weapon row has a non-empty, known, valid mode mask that contains its default (4 rows)" );
	Check( semiOk, "registry: HK USP, Colt Python, AWP and M3 support exactly Semi and default to Semi" );
	Check( tf_weapon_registry::FindById( WEAPON_AWP ) == tf_weapon_registry::FindByCode( "awp" ) && tf_weapon_registry::FindById( 5 ) == nullptr
		&& tf_weapon_registry::FindById( WEAPON_M3 ) == tf_weapon_registry::FindByCode( "m3" ), "registry: FindById finds the AWP and the M3 and returns nullptr for id 5" );

	// a newly created weapon of each type
	State state = State();
	std::unique_ptr<CBaseWeaponContext> ctx[4];
	ctx[0] = std::make_unique<CHKUSPWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
	ctx[1] = std::make_unique<CColtPythonWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
	ctx[2] = std::make_unique<CAWPWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
	ctx[3] = std::make_unique<CM3WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
	bool agree = true, fresh = true;
	for( int i = 0; i < 4; i++ )
	{
		const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( ctx[i]->m_iId );
		agree = agree && row && ctx[i]->SupportedTriggerModes() == row->triggerModes.supported && ctx[i]->DefaultTriggerMode() == row->triggerModes.defaultMode;
		fresh = fresh && ctx[i]->GetTriggerMode() == ctx[i]->DefaultTriggerMode() && ctx[i]->IsSemiAuto() && ctx[i]->m_flShootAnimEnd < 0.0f
			&& ctx[i]->m_fReloadQueued == 0 && ctx[i]->ShootAnimOver();
	}
	Check( agree, "contexts: the registry row and the context agree on the supported mask and the default (USP, Colt, AWP, M3)" );
	Check( fresh, "contexts: a new weapon is in its default mode (Semi), has no shoot animation block and nothing queued" );
	Check( !ctx[0]->SetTriggerMode( kFullAuto ) && ctx[0]->GetTriggerMode() == kSemi, "USP: Full-Auto is refused, the mode stays Semi" );
#ifdef TF_DEV_TESTS
	CTFDevPrimaryWeaponContext dev( std::make_unique<CClientWeaponLayerImpl>( state ));
	Check( dev.GetTriggerMode() == kSemi && dev.SupportedTriggerModes() == kSemi, "dev primary: inherits the USP, Semi" );
#endif
}

void TestModeInvariant( void )
{
	const ModeDef defs[2] = { kSemiOnly, { 3, kSemi } };
	bool accOk = true, refusedKeeps = true;
	for( const ModeDef &d : defs )
		for( int start = 1; start <= 2; start++ )
		{
			if( !IsSupported( d, start ))
				continue;
			for( int req = 0; req <= 3; req++ )
			{
				bool accepted = false;
				const TriggerMode r = TrySet( d, (TriggerMode)start, req, accepted );
				accOk = accOk && accepted == IsSupported( d, req );
				if( !accepted )
					refusedKeeps = refusedKeeps && r == start;
				else
					refusedKeeps = refusedKeeps && r == req;
			}
		}
	Check( accOk, "TrySet: accepted exactly when the request is one known flag inside the mask (4 combinations x 2 masks)" );
	Check( refusedKeeps, "TrySet: a refused value leaves the current mode unchanged, an accepted one becomes current" );
	bool a = false, b = false, c = false, d2 = false;
	TrySet( kSemiOnly, kSemi, kFullAuto, a ); TrySet( ModeDef{ 3, kSemi }, kSemi, kFullAuto, b ); TrySet( ModeDef{ 3, kSemi }, kSemi, 0, c ); TrySet( ModeDef{ 3, kSemi }, kSemi, 3, d2 );
	Check( !a && b && !c && !d2, "TrySet: Semi-only refuses Full-Auto; the two-mode mask accepts Full-Auto and refuses 0 and 3" );

	// 2000 random requests on both masks: the current mode is always one known flag inside the mask
	bool always = true;
	for( const ModeDef &def : defs )
	{
		TriggerMode cur = def.defaultMode;
		unsigned lcg = 12345u;
		for( int i = 0; i < 2000; i++ )
		{
			lcg = lcg * 1664525u + 1013904223u;
			bool acc;
			cur = TrySet( def, cur, (int)( ( lcg >> 16 ) % 8 ), acc );
			always = always && IsSupported( def, cur );
		}
	}
	Check( always, "TrySet: after 2000 random sets on both masks the current mode is always one flag inside the mask" );

	// state path
	const int raws[7] = { 0, 1, 2, 3, 4, 255, -1 };
	bool stateOk = true;
	for( int raw : raws )
	{
		bool replaced = false;
		const TriggerMode r = FromState( kSemiOnly, raw, replaced );
		stateOk = stateOk && ( raw == 1 ? ( r == kSemi && !replaced ) : ( r == kSemi && replaced ));
		replaced = false;
		const TriggerMode r2 = FromState( ModeDef{ 3, kSemi }, raw, replaced );
		stateOk = stateOk && ( ( raw == 1 || raw == 2 ) ? ( r2 == raw && !replaced ) : ( r2 == kSemi && replaced ));
	}
	Check( stateOk, "FromState: a supported value is kept, 0, 3, 4, 255 and -1 become the default (replaced = true)" );

	// the real context
	State state = State();
	CTestWeapon w( state, ModeDef{ 3, kSemi }, 0.5f, 0.1f );
	Check( w.GetTriggerMode() == kSemi && w.IsSemiAuto(), "context (Semi + Full-Auto mask): starts in the default, Semi" );
	Check( w.SetTriggerMode( kFullAuto ) && w.GetTriggerMode() == kFullAuto && !w.IsSemiAuto(), "context: SetTriggerMode( Full-Auto ) is accepted and IsSemiAuto turns false" );
	Check( !w.SetTriggerMode( 3 ) && !w.SetTriggerMode( 0 ) && w.GetTriggerMode() == kFullAuto, "context: SetTriggerMode( 3 ) and ( 0 ) are refused, the mode is unchanged" );
	w.ApplyTriggerModeState( 3, false );
	Check( w.GetTriggerMode() == kSemi, "context: ApplyTriggerModeState( 3 ) falls back to the default mode" );
	w.ApplyTriggerModeState( 2, false );
	Check( w.GetTriggerMode() == kFullAuto, "context: ApplyTriggerModeState( 2 ) is taken" );
}

void TestTriggerDecision( void )
{
	// ShouldFire truth table
	bool tableOk = true;
	const TriggerMode modes[3] = { kSemi, kFullAuto, kNone };
	for( TriggerMode m : modes )
		for( int held = 0; held < 2; held++ )
			for( int latch = 0; latch < 2; latch++ )
				for( int ready = 0; ready < 2; ready++ )
					tableOk = tableOk && ShouldFire( m, held != 0, latch, ready != 0 ) == ( m != kNone && held && ready && !latch );
	Check( tableOk, "ShouldFire: fires only for a valid mode with Fire held, the cycle ended and no latch (24 combinations)" );
	Check( LatchAfterAttack( kSemi, 0 ) == 1 && LatchAfterAttack( kFullAuto, 0 ) == 0 && LatchAfterAttack( kFullAuto, 1 ) == 1,
		"LatchAfterAttack: Semi latches, Full-Auto keeps what it had" );
	Check( tf_semiauto::NextTriggerLatch( 1, false, false ) == 0, "release clears the latch (the existing P11c rule is unchanged)" );

	// the real ItemPostFrame, 100 fps
	{	// Semi, M3 cycle: Fire held for 3 s -> one shot
		Sim s( kSemiOnly, 1.0556f, 0.875f, 0.01f );
		s.Run( 300, kFire );
		Check( s.w->m_shots == 1, "Semi (cycle 0.875): Fire held 3 s gives exactly 1 shot" );
	}
	{	// release for one frame then press again 0.5 s after the shot: nothing until 0.875 s
		Sim s( kSemiOnly, 1.0556f, 0.875f, 0.01f );
		s.Frame( kFire ); s.Frame( 0 );
		s.Run( 48, 0 );
		s.Frame( kFire );
		const int atHalf = s.w->m_shots;
		s.Frame( 0 );
		s.Run( 50, 0 );
		s.Frame( kFire );
		Check( atHalf == 1 && s.w->m_shots == 2, "Semi: a click 0.5 s after a shot fires nothing, the next click after 0.875 s fires" );
	}
	{	// ten clicks 0.2 s apart -> two shots (0 s and 1.0 s: the first click after 0.875 s)
		Sim s( kSemiOnly, 1.0556f, 0.875f, 0.01f );
		for( int i = 0; i < 10; i++ ) { s.Frame( kFire ); s.Frame( 0 ); s.Run( 18, 0 ); }
		Check( s.w->m_shots == 2, "Semi (cycle 0.875): ten clicks 0.2 s apart (0 to 1.8 s) give 2 shots, at 0 and 1.0 s, never sooner than the cycle" );
	}
	{	// the P11c loop: two presses, 100 frames each -> 2 shots
		Sim s( kSemiOnly, 0.0f, 0.15f, 0.01f );
		s.Run( 100, kFire ); s.Run( 1, 0 ); s.Run( 100, kFire );
		Check( s.w->m_shots == 2, "Semi: two presses of 100 frames each give 2 shots" );
	}
	{	// Full-Auto, cycle 0.1, 30 rounds, held 1 s
		const ModeDef fa = { kFullAuto, kFullAuto };
		Sim s( fa, 0.0f, 0.1f, 0.01f, 30 );
		s.Run( 100, kFire );
		Check( s.w->m_shots == 10 || s.w->m_shots == 11, "Full-Auto (cycle 0.1): Fire held 1 s gives 10 or 11 shots" );
	}
	{	// Full-Auto with 3 rounds: 3 shots, then exactly one dry click while held, one more per new press
		const ModeDef fa = { kFullAuto, kFullAuto };
		Sim s( fa, 0.0f, 0.1f, 0.01f, 3 );
		s.Run( 100, kFire );
		Check( s.w->m_shots == 3 && s.w->m_dry == 1, "Full-Auto: 3 rounds, Fire held: 3 shots then exactly 1 dry click while held" );
		s.Frame( 0 );
		s.Run( 30, kFire );
		Check( s.w->m_dry == 2, "Full-Auto: one more dry click per new press" );
	}
}

void TestReloadGate( void )
{
	// Decide, all 16 combinations
	bool tableOk = true;
	for( int bits = 0; bits < 16; bits++ )
	{
		const tf_reload_gate::In in = { ( bits & 1 ) != 0, ( bits & 2 ) != 0, ( bits & 4 ) != 0, ( bits & 8 ) != 0 };
		const tf_reload_gate::Out o = tf_reload_gate::Decide( in );
		tf_reload_gate::Out e = { false, false, false, false };
		if( in.inReload ) e = { false, false, false, false };
		else if( !in.reloadHeld && !in.queued ) e = { false, false, false, false };
		else if( !in.animOver ) e = { true, false, in.reloadHeld && !in.queued, false };
		else e = { false, true, false, in.queued };
		tableOk = tableOk && o.queued == e.queued && o.startReload == e.startReload && o.newlyQueued == e.newlyQueued && o.fromQueue == e.fromQueue;
	}
	Check( tableOk, "Decide: all 16 input combinations match the rule" );
	Check( tf_reload_gate::Due( 0.0005f ) && tf_reload_gate::Due( 0.0f ) && tf_reload_gate::Due( -0.001f ) && !tf_reload_gate::Due( 0.001f ) && !tf_reload_gate::Due( 0.5f ),
		"Due: less than 1 ms left is due (the CanAttack rule)" );
	bool autoOk = true;
	for( int bits = 0; bits < 16; bits++ )
		autoOk = autoOk && tf_reload_gate::AutoReloadDue( ( bits & 1 ) ? 0 : 3, ( bits & 2 ) != 0, ( bits & 4 ) != 0, ( bits & 8 ) != 0 ) == ( ( bits & 1 ) && !( bits & 2 ) && ( bits & 4 ) && ( bits & 8 ) );
	Check( autoOk, "AutoReloadDue: needs an empty clip, no NOAUTORELOAD flag, the cycle over and the animation over" );

	// frame simulations for every weapon length and three frame rates
	const float dts[3] = { 0.01f, 1.0f / 30.0f, 1.0f / 300.0f };
	for( const WeaponCase &wc : kCases )
	{
		char name[160];
		for( float dt : dts )
		{
			const int Lf = (int)ceil( wc.L / dt );	// frames until the animation has ended
			const double tol = dt + 0.0011;
			bool queuedOk = true, startOk = true, once = true;
			// R tapped (one frame) at 0 (the frame of the shot), at L/2, and one frame before L
			const int tapFrames[3] = { 0, (int)( wc.L / dt / 2 ), Lf - 2 };
			for( int tap : tapFrames )
			{
				Sim s( kSemiOnly, wc.L, wc.C, dt );
				s.Frame( kFire | ( tap == 0 ? kReload : 0 ));
				if( tap > 0 ) { s.Run( tap - 1, 0 ); s.Frame( kReload ); }
				queuedOk = queuedOk && s.w->m_fReloadQueued == 1 && !s.w->m_fInReload;
				s.Run( Lf + 5, 0 );
				startOk = startOk && s.reloadFrame > 0 && s.reloadStarts == 1 && fabs( s.reloadFrame * dt - wc.L ) <= tol;
			}
			sprintf_s( name, sizeof( name ), "%s dt=%.4f: R tapped at 0, L/2 and one frame before L is queued, not started, and starts within one frame of L", wc.name, dt );
			Check( queuedOk && startOk, name );

			// R at L and one frame later starts at once
			bool immediate = true;
			for( int extra = 0; extra < 2; extra++ )
			{
				Sim s( kSemiOnly, wc.L, wc.C, dt );
				s.Frame( kFire );
				s.Run( Lf + extra - 1, 0 );
				const int before = s.frame;
				// the animation is over now (L plus up to one frame passed)
				const bool over = s.w->ShootAnimOver();
				s.Frame( kReload );
				immediate = immediate && over && s.reloadFrame == before && s.w->m_fReloadQueued == 0;
			}
			sprintf_s( name, sizeof( name ), "%s dt=%.4f: R at L and one frame later starts in that frame", wc.name, dt );
			Check( immediate, name );

			// three taps, and R held from 0 to L + 0.5 s
			{
				Sim s( kSemiOnly, wc.L, wc.C, dt );
				s.Frame( kFire );
				for( int i = 0; i < 3; i++ ) { s.Frame( kReload ); s.Frame( 0 ); }
				s.Run( Lf + 5, 0 );
				once = once && s.reloadStarts == 1;
				Sim h( kSemiOnly, wc.L, wc.C, dt );
				h.Frame( kFire | kReload );
				h.Run( (int)( ( wc.L + 0.5f ) / dt ), kReload );
				once = once && h.reloadStarts == 1;
			}
			sprintf_s( name, sizeof( name ), "%s dt=%.4f: three taps give one reload, R held past the end gives one reload", wc.name, dt );
			Check( once, name );
		}

		// 100 fps scenarios
		const float dt = 0.01f;
		const int Lf = (int)ceil( wc.L / dt );
		{	// a second shot at t = cycle (< L) moves the start to t + L; the Colt's cycle is not shorter than its animation
			Sim s( kSemiOnly, wc.L, wc.C, dt );
			s.Frame( kFire | kReload );
			const int Cf = (int)ceil( wc.C / dt );
			if( wc.C < wc.L - dt )
			{
				s.Run( Cf - 1, 0 );
				s.Frame( kFire );	// the second shot as soon as the cycle allows
				const int second = s.w->m_shots == 2 ? s.frame - 1 : -1;
				const bool moved = s.w->m_fReloadQueued == 1 && s.reloadFrame < 0;
				s.Run( Lf + 10, 0 );
				sprintf_s( name, sizeof( name ), "%s: a second shot at the cycle moves the queued start to the end of its own animation", wc.name );
				Check( second > 0 && moved && fabs( ( s.reloadFrame - second ) * dt - wc.L ) <= 0.02, name );
			}
			else
			{
				sprintf_s( name, sizeof( name ), "%s: the cycle time is not shorter than the shoot animation (no second shot inside it)", wc.name );
				Check( wc.C >= wc.L - dt, name );
			}
		}
		{	// a weapon change cancels: holster at L/2, and holster then deploy at L/2 (away and back)
			bool noStart = true, cleared = true;
			for( int mode = 0; mode < 3; mode++ )
			{
				Sim s( kSemiOnly, wc.L, wc.C, dt );
				s.Frame( kFire | kReload );
				s.Run( Lf / 2, 0 );
				if( mode == 0 ) { s.w->Holster(); }
				else if( mode == 1 ) { s.w->Holster(); s.w->DefaultDeploy( (char *)TF_WEAPON_MODEL( AWP_CODE, "v" ), (char *)TF_WEAPON_MODEL( AWP_CODE, "p" ), 0, (char *)"bow" ); }
				else { s.w->Holster(); s.state.buttons = 0; }	// drop and death take the same path
				cleared = cleared && s.w->m_fReloadQueued == 0 && s.w->m_flShootAnimEnd < 0.0f;
				s.Run( Lf * 3, 0 );
				noStart = noStart && s.reloadStarts == 0;
			}
			sprintf_s( name, sizeof( name ), "%s: Holster (switch, drop, death) and holster-then-deploy cancel the queue: no reload, ever", wc.name );
			Check( noStart && cleared, name );
		}
		{	// a dry click starts no animation: R right after it reloads at once
			Sim s( kSemiOnly, wc.L, wc.C, dt, 0, 30 );
			s.Frame( kFire );
			s.Frame( 0 );
			const bool dry = s.w->m_dry == 1 && s.w->m_shots == 0 && s.w->ShootAnimOver();
			s.Frame( kReload );
			sprintf_s( name, sizeof( name ), "%s: R right after a dry click reloads at once (a dry click blocks nothing)", wc.name );
			Check( dry && s.reloadFrame == 2 && s.w->m_fReloadQueued == 0, name );
		}
		{	// the automatic reload of an empty weapon starts at the end of the last-round animation, not at the cycle time
			Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
			s.Frame( kFire );
			s.Run( Lf + 20, 0 );
			sprintf_s( name, sizeof( name ), "%s: the automatic reload starts when the last-round animation ends (%.4f s), not at the cycle time %.3f", wc.name, wc.L, wc.C );
			const double startAt = s.reloadFrame * dt;
			Check( s.reloadFrame > 0 && s.w->m_iClip == 0 && startAt >= wc.L - 0.0011 && startAt <= fmax( wc.L, wc.C ) + dt + 0.0011, name );
		}
		{	// ... and not while Fire is held through the end
			Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
			s.Run( Lf + 20, kFire );
			const bool heldNone = s.reloadStarts == 0;
			s.Run( 5, 0 );
			sprintf_s( name, sizeof( name ), "%s: with Fire held through the end there is no automatic reload until release", wc.name );
			Check( heldNone && s.reloadStarts == 1, name );
		}
		{	// a full magazine or no reserve at the due time: nothing starts and the queue is cleared
			Sim full( kSemiOnly, wc.L, wc.C, dt, 11, 30 );	// the shot leaves 10 = a full magazine of 10
			full.Frame( kFire | kReload );
			full.Run( Lf + 5, 0 );
			Sim none( kSemiOnly, wc.L, wc.C, dt, 5, 0 );
			none.Frame( kFire | kReload );
			none.Run( Lf + 5, 0 );
			sprintf_s( name, sizeof( name ), "%s: a queued reload that has nothing to do (full magazine, or no reserve) starts nothing and clears the queue", wc.name );
			Check( full.reloadStarts == 0 && full.w->m_fReloadQueued == 0 && none.reloadStarts == 0 && none.w->m_fReloadQueued == 0, name );
		}
	}

	// Semi priority: a click in the frame the animation ends wins over the queued reload (a held Fire is latched, so the reload starts)
	{
		Sim s( kSemiOnly, 0.3667f, 0.15f, 0.01f );
		s.Frame( kFire );
		s.Run( 5, kFire | kReload );	// Fire still held (latched), R held: queued
		s.Run( 60, kFire | kReload );
		Check( s.w->m_shots == 1 && s.reloadStarts == 1, "Semi: a held Fire (latched) does not fire again, so the queued reload starts at the end" );
	}
	{	// A8: a shot while a reload is queued does not cancel it
		Sim s( kSemiOnly, 0.3667f, 0.15f, 0.01f );
		s.Frame( kFire | kReload );
		s.Frame( 0 );
		s.Run( 19, 0 );
		s.Frame( kFire );
		Check( s.w->m_shots == 2 && s.w->m_fReloadQueued == 1, "a new shot while a reload is queued keeps the queue" );
	}
}

void TestZoomResume( void )
{
	bool ok = true;
	for( int bits = 0; bits < 16; bits++ )
	{
		const bool pending = ( bits & 1 ) != 0, cycleOver = ( bits & 2 ) != 0, inReload = ( bits & 4 ) != 0, reloadPending = ( bits & 8 ) != 0;
		const awp::ZoomResume r = awp::DecideZoomResume( pending, cycleOver, inReload, reloadPending );
		awp::ZoomResume e;
		if( !pending || !cycleOver ) e = awp::ZoomResume::Wait;
		else if( reloadPending ) e = awp::ZoomResume::Wait;
		else if( inReload ) e = awp::ZoomResume::Drop;
		else e = awp::ZoomResume::Resume;
		ok = ok && r == e;
	}
	Check( ok, "DecideZoomResume: Wait when not pending or the cycle is not over, Wait while a reload is pending, Drop in a reload, else Resume (16 combinations)" );
	Check( awp::DecideZoomResume( true, true, false, false ) == awp::ZoomResume::Resume && awp::DecideZoomResume( true, true, false, true ) == awp::ZoomResume::Wait,
		"DecideZoomResume: the zoom comes back at the end of the bolt unless a reload is queued or pending (no flash)" );
}

void TestShootAnimLength( void )
{
	// a synthetic in-memory header
	alignas( 8 ) static char buf[4096];
	memset( buf, 0, sizeof( buf ));
	studiohdr_t *hdr = (studiohdr_t *)buf;
	hdr->ident = IDSTUDIOHEADER;
	hdr->version = STUDIO_VERSION;
	hdr->numseq = 3;
	hdr->seqindex = 1024;
	mstudioseqdesc_t *seq = (mstudioseqdesc_t *)( buf + 1024 );
	seq[0].fps = 30.0f; seq[0].numframes = 12;
	seq[1].fps = 30.0f; seq[1].numframes = 1;
	seq[2].fps = 0.0f; seq[2].numframes = 20;
	Check( Near( tf_shoot_anim::SequenceLength( hdr, 0 ), 11.0 / 30.0 ), "SequenceLength: 12 frames at 30 fps = 0.3667 s ( ( n - 1 ) / fps )" );
	Check( tf_shoot_anim::SequenceLength( hdr, 1 ) == 0.0f, "SequenceLength: a 1 frame sequence is 0" );
	Check( tf_shoot_anim::SequenceLength( hdr, 2 ) == -1.0f && tf_shoot_anim::SequenceLength( hdr, 3 ) == -1.0f && tf_shoot_anim::SequenceLength( hdr, -1 ) == -1.0f,
		"SequenceLength: fps 0, seq >= numseq and seq < 0 are unknown (-1)" );
	Check( tf_shoot_anim::SequenceLength( nullptr, 0 ) == -1.0f, "SequenceLength: a null header is unknown (-1)" );
	hdr->ident = 0;
	Check( tf_shoot_anim::SequenceLength( hdr, 0 ) == -1.0f, "SequenceLength: a wrong ident is unknown (-1)" );

	// the fallback constants equal the finding values
	Check( Near( HKUSP_SHOOT_ANIM_TIME, 0.3667, 1e-4 ) && Near( HKUSP_SHOOT_EMPTY_ANIM_TIME, 0.3667, 1e-4 ) && Near( COLTPYTHON_SHOOT_ANIM_TIME, 0.7429, 1e-4 )
		&& Near( COLTPYTHON_SHOOT_EMPTY_ANIM_TIME, 0.6500, 1e-4 ) && Near( AWP_SHOOT_ANIM_TIME, 1.9143, 1e-4 ) && Near( M3_SHOOT_ANIM_TIME, 1.0556, 1e-4 ),
		"fallback constants: USP 0.3667 / 0.3667, Colt 0.7429 / 0.6500, AWP 1.9143, M3 1.0556" );
	Check( COLTPYTHON_CYCLE_TIME >= COLTPYTHON_SHOOT_ANIM_TIME, "the Colt's cycle time is not shorter than its shoot animation" );

	// the installed models (dev install): the model length equals the fallback within 1 ms
	struct { const char *code; int seqFrom, seqTo; float fallback; const char *what; } rows[] = {
		{ HKUSP_CODE, HKUSP_SHOOT1, HKUSP_SHOOT3, HKUSP_SHOOT_ANIM_TIME, "USP shoot1-3" },
		{ HKUSP_CODE, HKUSP_SHOOT_EMPTY, HKUSP_SHOOT_EMPTY, HKUSP_SHOOT_EMPTY_ANIM_TIME, "USP shoot_empty" },
		{ COLTPYTHON_CODE, COLTPYTHON_SHOOT1, COLTPYTHON_SHOOT2, COLTPYTHON_SHOOT_ANIM_TIME, "Colt shoot1-2" },
		{ COLTPYTHON_CODE, COLTPYTHON_SHOOT_EMPTY, COLTPYTHON_SHOOT_EMPTY, COLTPYTHON_SHOOT_EMPTY_ANIM_TIME, "Colt shoot_empty" },
		{ AWP_CODE, AWP_SHOOT1, AWP_SHOOT3, AWP_SHOOT_ANIM_TIME, "AWP awm_fire1-3" },
		{ M3_CODE, M3_SHOOT1, M3_SHOOT2, M3_SHOOT_ANIM_TIME, "M3 shoot1-2" },
	};
	for( auto &row : rows )
	{
		char path[96];
		sprintf_s( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", row.code, row.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		bool ok = idx > 0;
		float len = -1.0f;
		for( int s = row.seqFrom; ok && s <= row.seqTo; s++ )
		{
			len = TF_ClientSequenceLength( idx, s );
			ok = len >= 0.0f && fabs( len - row.fallback ) <= tf_shoot_anim::kTimerStep;
		}
		char name[160];
		sprintf_s( name, sizeof( name ), "installed model: %s length %.4f s is within 1 ms of the fallback constant %.4f%s", row.what, len, row.fallback,
			idx > 0 ? "" : " (dev assets missing, run scripts\\import-dev-assets.bat)" );
		Check( ok, name );
	}
}

void TestNoClash( void )
{
	static_assert( !std::is_same_v< tf_trigger::TriggerMode, tf_accuracy::FireMode >, "P12i: the trigger mode is a different type from the accuracy fire mode" );
	Check( true, "naming: tf_trigger::TriggerMode (how the trigger works) is a different type from tf_accuracy::FireMode (primary or secondary attack)" );
}

void TriggerSelfTest_f( void )
{
	g_passed = g_failed = 0;
	// the test-only weapon id needs an ItemInfo row: a 10 round clip, no ammo name, no flags
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[kTestId];
	memset( &CBaseWeaponContext::ItemInfoArray[kTestId], 0, sizeof( ItemInfo ));
	CBaseWeaponContext::ItemInfoArray[kTestId].iMaxClip = 10;
	CBaseWeaponContext::ItemInfoArray[kTestId].iId = kTestId;

	TestModeFlags();
	TestModeTable();
	TestModeInvariant();
	TestTriggerDecision();
	TestReloadGate();
	TestZoomResume();
	TestShootAnimLength();
	TestNoClash();

	CBaseWeaponContext::ItemInfoArray[kTestId] = saved;
	gEngfuncs.Con_Printf( "tf_trigger_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Trigger_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_trigger_selftest", TriggerSelfTest_f );
}

#endif // TF_DEV_TESTS
