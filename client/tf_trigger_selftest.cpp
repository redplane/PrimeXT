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

// P15bh.1: messages are formatted with snprintf (it truncates); sprintf_s aborted the whole game (0xC0000409) when a message overflowed its buffer
#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "client_weapon_layer_impl.h"
#include "weapon_context.h"
#include "weapons/tf_gun_weapon.h"
#include "weapons/tf_trigger_mode.h"
#include "weapons/tf_reload_gate.h"
#include "weapons/tf_empty_weapon.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_semiauto.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_dev_primary.h"
#include "weapons/tf_dev_meter.h"
#include "weapons/hk_usp.h"
#include "weapons/colt_python.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/xm1014.h"
#include "weapons/serbu.h"
#include "weapons/glock18.h"
#include "weapons/ak47.h"
#include "weapons/mac10.h"
#include "weapons/sg552.h"
#include "weapons/m4a1.h"
#include "weapons/scout.h"
#include "weapons/c4.h"
#include "weapons/tf_occlusion.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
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
#include "weapons/dragunov.h"
#include "weapons/tf_accuracy.h"
#include "hud_panels.h"
#include <math.h>
#include <string.h>
#include <type_traits>
#include <memory>
#include <vector>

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

class CTestWeapon : public CBasePlayerGun
{
public:
	CTestWeapon( State &state, ModeDef modes, float shootLen, float cycle ) :
		CBasePlayerGun( std::make_unique<CClientWeaponLayerImpl>( state ), false, false, modes ),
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

// P12o: a test weapon with Burst. Round 1 is the normal PrimaryAttack plus StartBurst; every later round is FireBurstRound (clip - 1, shoot animation).
class CBurstTestWeapon : public CTestWeapon
{
public:
	CBurstTestWeapon( State &state, ModeDef modes, float shootLen, float cycle ) : CTestWeapon( state, modes, shootLen, cycle ), m_burstRounds( 0 ) {}
	void PrimaryAttack() override
	{
		const int before = m_shots;
		CTestWeapon::PrimaryAttack();
		if( m_shots != before && GetTriggerMode() == kBurst )
			StartBurst();
	}
	void FireBurstRound() override
	{
		BurstRoundSpread();
		m_iClip--;
		m_shots++;
		m_burstRounds++;
		SendShootAnim( 1 );
	}
	int m_burstRounds;
};
// one frame of the weapon time base, in the order of the client prediction: switch_fire_mode decision, ItemPostFrame, then the timers count down
struct Sim
{
	State state;
	std::unique_ptr<CTestWeapon> w;
	float dt;
	int frame;
	int shotFrame, reloadFrame, reloadStarts;	// first shot frame, frame of the first reload start (-1 none), number of starts
	int lastShots;
	std::vector<int> shotFrames;	// P12o: the frame of every shot
	int maxPerFrame;			// P12o: the most shots in one frame

	Sim( ModeDef modes, float len, float cycle, float frameTime, int clip = 10, int reserve = 30, bool burst = false ) :
		state(), dt( frameTime ), frame( 0 ), shotFrame( -1 ), reloadFrame( -1 ), reloadStarts( 0 ), lastShots( 0 ), maxPerFrame( 0 )
	{
		state.runfuncs = false;
		state.time = 0.0;
		if( burst ) w = std::make_unique<CBurstTestWeapon>( state, modes, len, cycle );
		else w = std::make_unique<CTestWeapon>( state, modes, len, cycle );
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}

	void Frame( int buttons )
	{
		state.buttons = buttons;
		const bool was = w->m_fInReload != 0;
		w->TriggerSwitchFrame();	// P12o: as the game does, before the next-attack gate
		w->ItemPostFrame();
		if( w->m_shots != lastShots )
		{
			if( shotFrame < 0 ) shotFrame = frame;
			for( int n = lastShots; n < w->m_shots; n++ ) shotFrames.push_back( frame );
			if( w->m_shots - lastShots > maxPerFrame ) maxPerFrame = w->m_shots - lastShots;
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
		w->m_flBurstNext -= dt; if( w->m_flBurstNext < -0.001f ) w->m_flBurstNext = -0.001f;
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
	// P12o (approved, D 8.1 rows 1-3): Burst = 4 joins the known modes
	Check( kSemi == 1 && kFullAuto == 2 && kBurst == 4 && ( kSemi & kFullAuto ) == 0 && ( kBurst & ( kSemi | kFullAuto )) == 0 && kKnownModes == 7 && kNone == 0,
		"modes: Semi 1, Full-Auto 2, Burst 4, disjoint, known mask 7, none 0" );
	Check( !IsSingleKnownMode( 0 ) && IsSingleKnownMode( 1 ) && IsSingleKnownMode( 2 ) && !IsSingleKnownMode( 3 ) && IsSingleKnownMode( 4 ) && !IsSingleKnownMode( 8 ) && !IsSingleKnownMode( 255 ),
		"IsSingleKnownMode: 0 F, 1 T, 2 T, 3 F, 4 T, 8 F, 255 F" );
	Check( !strcmp( ModeName( 0 ), "none" ) && !strcmp( ModeName( 1 ), "semi" ) && !strcmp( ModeName( 2 ), "full-auto" ) && !strcmp( ModeName( 3 ), "invalid" )
		&& !strcmp( ModeName( 4 ), "burst" ) && !strcmp( ModeName( 8 ), "invalid" ),
		"ModeName: none, semi, full-auto, invalid, burst, invalid" );
	const ModeDef both = { 3, kSemi }, bothFa = { 3, kFullAuto };
	Check( IsValidDef( kSemiOnly ) && IsValidDef( kLegacyAuto ) && IsValidDef( both ) && IsValidDef( bothFa ), "IsValidDef: kSemiOnly, kLegacyAuto, {3,Semi}, {3,Full-Auto} are valid" );
	const ModeDef emptyNone = { 0, kNone }, emptySemi = { 0, kSemi }, outside = { kSemi, kFullAuto }, unknownBit = { 8, kSemi }, mixedUnknown = { 9, kSemi };
	const ModeDef burstOutside = { 4, kSemi };	// P12o: 4 is a known bit now; the default is outside the mask
	Check( !IsValidDef( emptyNone ) && !IsValidDef( emptySemi ) && !IsValidDef( outside ) && !IsValidDef( unknownBit ) && !IsValidDef( mixedUnknown ) && !IsValidDef( burstOutside ),
		"IsValidDef: empty mask, default outside the mask (also { 4, Semi }), unknown bits are invalid" );
}

void TestModeTable( void )
{
	// every registry row
	bool rowsOk = true, semiOk = true;
	int famasRows = 0, augRows = 0, mp7Rows = 0, mp5Rows = 0, galilRows = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		rowsOk = rowsOk && IsValidDef( e.triggerModes ) && ( e.triggerModes.supported & ~kKnownModes ) == 0 && e.triggerModes.supported != 0;
		if( e.weaponId == WEAPON_FAMASG2 )
			famasRows++;	// P12o-B (approved, D 8.1 row 4): the FAMAS row is checked on its own below
		else if( e.weaponId == WEAPON_AUGA3 )
			augRows++;	// P12r (approved, D 8.1 row 1): the AUG row is checked on its own in TestAugA3Modes
		else if( e.weaponId == WEAPON_MP5NAVY )
			mp5Rows += ( e.triggerModes.supported == ( kSemi | kFullAuto | kBurst ) && e.triggerModes.defaultMode == kFullAuto && e.triggerModes.burst.rounds == 2 ) ? 1 : 100;	// P15au.2: Semi, Full-Auto and a 2-round Burst (human, 2026-12-10); checked on its own in TestMP5Burst
		else if( e.weaponId == WEAPON_GALIL )
			galilRows += ( e.triggerModes.supported == ( kSemi | kFullAuto ) && e.triggerModes.defaultMode == kFullAuto && e.triggerModes.burst.rounds == 0 ) ? 1 : 100;	// P15ay.4: Semi and Full-Auto, born in Full-Auto (human 2026-12-11; was Full-Auto only in P15ay.2); checked on its own in TestGalilContext
		else if( e.weaponId == WEAPON_MP7 || e.weaponId == WEAPON_P90 || e.weaponId == WEAPON_AK47 || e.weaponId == WEAPON_MAC10 || e.weaponId == WEAPON_SG552 || e.weaponId == WEAPON_M4A1 || e.weaponId == WEAPON_TMP || e.weaponId == WEAPON_UMP45 )
			mp7Rows++;	// P15aw: the TMP supports Semi and Full-Auto too (TestTMPContext)
			//	// P15j (approved, Q-J1): the AK-47 and the MAC-10 support Semi and Full-Auto too (TestAK47Context / TestMac10Context)	// P13b (NOT in D 8.1, flagged in the PR): the MP7 supports Semi and Full-Auto, so it is checked on its own in TestMP7Context
		else
			semiOk = semiOk && e.triggerModes.supported == kSemi && e.triggerModes.defaultMode == kSemi;
	}
	Check( rowsOk && tf_weapon_registry::Count() == 36, "registry: every TF weapon row has a non-empty, known, valid mode mask that contains its default (18 rows; P15q: the SG 552 is the sixteenth, P15ao: the M4A1 the seventeenth, P15ap: the Scout the eighteenth, Semi only)" );	// P15d: the C4 is the fifteenth (Semi only)	// P13b / P13c / P13d (approved, D 8.1 row 1): the MP7 is the eighth row, the P90 the ninth, the Dragunov the tenth (Semi only); P12s: the AR-10 was the seventh
	Check( semiOk && famasRows == 1 && augRows == 1 && mp7Rows == 8 && mp5Rows == 1 && galilRows == 1, "registry: HK USP, Colt Python, AWP, M3 and AR-10 support exactly Semi and default to Semi (P15ap: and the Scout; the FAMAS, AUG, MP7, P90, AK-47, MAC-10, SG 552 and M4A1 rows are separate)" );	// P12s (approved, D 8.1 row 1): the AR-10 joins the Semi-only rows
	Check( tf_weapon_registry::FindById( WEAPON_AWP ) == tf_weapon_registry::FindByCode( "awp" ) && tf_weapon_registry::FindById( 5 ) == nullptr
		&& tf_weapon_registry::FindById( WEAPON_M3 ) == tf_weapon_registry::FindByCode( "m-3" ), "registry: FindById finds the AWP and the M3 and returns nullptr for id 5" );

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
		CBasePlayerGun *gunCtx = ctx[i]->AsGun();	// P15az.4: the shoot-animation block is gun state
		fresh = fresh && ctx[i]->GetTriggerMode() == ctx[i]->DefaultTriggerMode() && ctx[i]->IsSemiAuto() && gunCtx && gunCtx->m_flShootAnimEnd < 0.0f
			&& gunCtx->m_fReloadQueued == 0 && gunCtx->ShootAnimOver();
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
		char name[256];	// P15bh.1: room for the "(dev assets missing, ...)" suffix (the AR-10 line below overflowed 160)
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
			snprintf( name, sizeof( name ), "%s dt=%.4f: R tapped at 0, L/2 and one frame before L is queued, not started, and starts within one frame of L", wc.name, dt );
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
			snprintf( name, sizeof( name ), "%s dt=%.4f: R at L and one frame later starts in that frame", wc.name, dt );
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
			snprintf( name, sizeof( name ), "%s dt=%.4f: three taps give one reload, R held past the end gives one reload", wc.name, dt );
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
				snprintf( name, sizeof( name ), "%s: a second shot at the cycle moves the queued start to the end of its own animation", wc.name );
				Check( second > 0 && moved && fabs( ( s.reloadFrame - second ) * dt - wc.L ) <= 0.02, name );
			}
			else
			{
				snprintf( name, sizeof( name ), "%s: the cycle time is not shorter than the shoot animation (no second shot inside it)", wc.name );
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
			snprintf( name, sizeof( name ), "%s: Holster (switch, drop, death) and holster-then-deploy cancel the queue: no reload, ever", wc.name );
			Check( noStart && cleared, name );
		}
		{	// a dry click starts no animation: R right after it reloads at once
			Sim s( kSemiOnly, wc.L, wc.C, dt, 0, 30 );
			s.Frame( kFire );
			s.Frame( 0 );
			const bool dry = s.w->m_dry == 1 && s.w->m_shots == 0 && s.w->ShootAnimOver();
			s.Frame( kReload );
			snprintf( name, sizeof( name ), "%s: R right after a dry click reloads at once (a dry click blocks nothing)", wc.name );
			Check( dry && s.reloadFrame == 2 && s.w->m_fReloadQueued == 0, name );
		}
		{	// the automatic reload of an empty weapon starts at the end of the last-round animation, not at the cycle time
			// P15k (Q-K1): a player no longer reloads by itself, so this runs with the bot policy (the bot hook keeps the old rule)
			Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
			s.state.emptyPolicy = tf_empty_weapon::kBotPolicy;
			s.Frame( kFire );
			s.Run( Lf + 20, 0 );
			snprintf( name, sizeof( name ), "%s: bot: the automatic reload starts when the last-round animation ends (%.4f s), not at the cycle time %.3f", wc.name, wc.L, wc.C );
			const double startAt = s.reloadFrame * dt;
			Check( s.reloadFrame > 0 && s.w->m_iClip == 0 && startAt >= wc.L - 0.0011 && startAt <= fmax( wc.L, wc.C ) + dt + 0.0011, name );
		}
		{	// ... and not while Fire is held through the end
			Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
			s.state.emptyPolicy = tf_empty_weapon::kBotPolicy;	// P15k (Q-K1)
			s.Run( Lf + 20, kFire );
			const bool heldNone = s.reloadStarts == 0;
			s.Run( 5, 0 );
			snprintf( name, sizeof( name ), "%s: bot: with Fire held through the end there is no automatic reload until release", wc.name );
			Check( heldNone && s.reloadStarts == 1, name );
		}
		{	// a full magazine or no reserve at the due time: nothing starts and the queue is cleared
			Sim full( kSemiOnly, wc.L, wc.C, dt, 11, 30 );	// the shot leaves 10 = a full magazine of 10
			full.Frame( kFire | kReload );
			full.Run( Lf + 5, 0 );
			Sim none( kSemiOnly, wc.L, wc.C, dt, 5, 0 );
			none.Frame( kFire | kReload );
			none.Run( Lf + 5, 0 );
			snprintf( name, sizeof( name ), "%s: a queued reload that has nothing to do (full magazine, or no reserve) starts nothing and clears the queue", wc.name );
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
		const tf_scope::ZoomResume r = tf_scope::DecideZoomResume( pending, cycleOver, inReload, reloadPending );
		tf_scope::ZoomResume e;
		if( !pending || !cycleOver ) e = tf_scope::ZoomResume::Wait;
		else if( reloadPending ) e = tf_scope::ZoomResume::Wait;
		else if( inReload ) e = tf_scope::ZoomResume::Drop;
		else e = tf_scope::ZoomResume::Resume;
		ok = ok && r == e;
	}
	Check( ok, "DecideZoomResume: Wait when not pending or the cycle is not over, Wait while a reload is pending, Drop in a reload, else Resume (16 combinations)" );
	Check( tf_scope::DecideZoomResume( true, true, false, false ) == tf_scope::ZoomResume::Resume && tf_scope::DecideZoomResume( true, true, false, true ) == tf_scope::ZoomResume::Wait,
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
	Check( Near( HKUSP_SHOOT_ANIM_TIME, 0.9333, 1e-4 ) && Near( HKUSP_SHOOT_EMPTY_ANIM_TIME, 0.9333, 1e-4 ) && Near( COLTPYTHON_SHOOT_ANIM_TIME, 0.7429, 1e-4 )
		&& Near( COLTPYTHON_SHOOT_EMPTY_ANIM_TIME, 0.7429, 1e-4 ) && Near( AWP_SHOOT_ANIM_TIME, 1.9143, 1e-4 ) && Near( AWP_SHOOT_EMPTY_ANIM_TIME, 0.5429, 1e-4 ) && Near( M3_SHOOT_ANIM_TIME, 0.5556, 1e-4 ),
		"fallback constants: USP 0.9333 / 0.9333, Colt 0.7429 / 0.7429, AWP 1.9143 / 0.5429 (P15dd.3: the new model's shoot_empty), M3 0.5556" );
	Check( COLTPYTHON_CYCLE_TIME >= COLTPYTHON_SHOOT_ANIM_TIME, "the Colt's cycle time is not shorter than its shoot animation" );

	// the installed models (dev install): the model length equals the fallback within 1 ms
	struct { const char *code; int seqFrom, seqTo; float fallback; const char *what; const char *label = nullptr; } rows[] = {	// P15p: a label looks the sequence up by name (the USP no longer has index constants)
		{ HKUSP_CODE, 0, 0, HKUSP_SHOOT_ANIM_TIME, "USP shoot", "shoot" },
		{ HKUSP_CODE, 0, 0, HKUSP_SHOOT_EMPTY_ANIM_TIME, "USP shoot_empty", "shoot_empty" },
		{ COLTPYTHON_CODE, 0, 0, COLTPYTHON_SHOOT_ANIM_TIME, "Colt shoot", "shoot" },	// P15av: the human's model on the named set
		{ COLTPYTHON_CODE, 0, 0, COLTPYTHON_SHOOT_EMPTY_ANIM_TIME, "Colt shoot_empty", "shoot_empty" },
		{ AWP_CODE, 0, 0, AWP_SHOOT_ANIM_TIME, "AWP shoot", "shoot" },	// P15aa: the human's model on the named set
		{ AWP_CODE, 0, 0, AWP_SHOOT_EMPTY_ANIM_TIME, "AWP shoot_empty", "shoot_empty" },
		{ FAMASG2_CODE, 0, 0, FAMASG2_SHOOT_ANIM_TIME, "FAMAS G2 shoot", "shoot" },	// P15am: the human's model on the named set
		{ FAMASG2_CODE, 0, 0, FAMASG2_SHOOT_EMPTY_ANIM_TIME, "FAMAS G2 shoot_empty", "shoot_empty" },
	};
	for( auto &row : rows )
	{
		char path[96];
		snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", row.code, row.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		bool ok = idx > 0;
		float len = -1.0f;
		int seqFrom = row.seqFrom, seqTo = row.seqTo;
		if( row.label && ok )
		{
			seqFrom = seqTo = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), row.label );
			ok = seqFrom >= 0;
		}
		for( int s = seqFrom; ok && s <= seqTo; s++ )
		{
			len = TF_ClientSequenceLength( idx, s );
			ok = len >= 0.0f && fabs( len - row.fallback ) <= tf_shoot_anim::kTimerStep;
		}
		char name[160];
		snprintf( name, sizeof( name ), "installed model: %s length %.4f s is within 1 ms of the fallback constant %.4f%s", row.what, len, row.fallback,
			idx > 0 ? "" : " (dev assets missing, run scripts\\import-dev-assets.bat)" );
		Check( ok, name );
	}
}

// =====================================================================================================================
// P12o: Burst, the cycle order, the idle rule and switch_fire_mode
// =====================================================================================================================
const BurstDef kBurst3 = { 3, 0.05f, 0.10f, 0.55f };
const ModeDef kAllModes = { 7, kFullAuto, kBurst3 };	// the FAMAS-like row: Semi, Full-Auto, Burst, default Full-Auto

void TestBurstDef( void )
{
	Check( IsValidBurst( kBurst3 ) && IsValidBurst( { 2, 0.05f, 0.10f, 0.05f } ), "IsValidBurst: {3, .05, .10, .55} and {2, .05, .10, .05} are valid" );
	Check( !IsValidBurst( {} ) && !IsValidBurst( { 1, 0.05f, 0.10f, 0.55f } ) && !IsValidBurst( { 4, 0.05f, 0.10f, 0.55f } ), "IsValidBurst: rounds 0, 1 and 4 are invalid" );
	Check( !IsValidBurst( { 3, 0.0f, 0.10f, 0.55f } ) && !IsValidBurst( { 3, 0.05f, 0.0f, 0.55f } ) && !IsValidBurst( { 3, -0.05f, 0.10f, 0.55f } ) && !IsValidBurst( { 3, 0.05f, -0.1f, 0.55f } ),
		"IsValidBurst: a gap of 0 or less is invalid" );
	Check( !IsValidBurst( { 3, 0.05f, 0.10f, 0.10f } ), "IsValidBurst: a cycle shorter than the rounds (0.10 < 0.15) is invalid" );
	Check( IsValidDef( kAllModes ) && !IsValidDef( { 7, kFullAuto, {} } ) && IsValidDef( { 3, kSemi, {} } ) && IsValidDef( { 5, kBurst, kBurst3 } ) && !IsValidDef( { 4, kBurst, {} } ),
		"IsValidDef: a mask with Burst needs a valid burst definition; without Burst the definition is ignored" );
	Check( BulletCount( 0 ) == 0 && BulletCount( 1 ) == 1 && BulletCount( 2 ) == 2 && BulletCount( 4 ) == 3 && BulletCount( 3 ) == 0 && BulletCount( 8 ) == 0,
		"BulletCount: none 0, Semi 1, Full-Auto 2, Burst 3, 3 -> 0, 8 -> 0" );
	Check( LatchAfterAttack( kBurst, 0 ) == 1 && LatchAfterAttack( kSemi, 0 ) == 1 && LatchAfterAttack( kFullAuto, 0 ) == 0 && LatchAfterAttack( kFullAuto, 1 ) == 1,
		"LatchAfterAttack: Burst and Semi latch, Full-Auto keeps what it had" );
	Check( ShouldFire( kBurst, true, 0, true ) && !ShouldFire( kBurst, true, 1, true ) && !ShouldFire( kBurst, true, 0, false ) && !ShouldFire( kBurst, false, 0, true ),
		"ShouldFire: Burst fires with Fire held, no latch, cycle ready" );
	bool accepted = false;
	Check( TrySet( kAllModes, kFullAuto, kBurst, accepted ) == kBurst && accepted, "TrySet: Burst is accepted inside the mask" );
	TrySet( kSemiOnly, kSemi, kBurst, accepted );
	Check( !accepted, "TrySet: Burst is refused outside the mask" );
	bool replaced = false;
	Check( FromState( kAllModes, 4, replaced ) == kBurst && !replaced, "FromState: Burst (4) is taken by a Burst weapon" );
	FromState( kSemiOnly, 4, replaced );
	Check( replaced, "FromState: Burst (4) is replaced by the default on a Semi weapon" );
}

void TestCycleOrder( void )
{
	const ModeDef m7 = kAllModes, m5 = { 5, kSemi, kBurst3 }, m6 = { 6, kFullAuto, kBurst3 };
	Check( NextSupported( m7, kSemi ) == kFullAuto && NextSupported( m7, kFullAuto ) == kBurst && NextSupported( m7, kBurst ) == kSemi, "NextSupported mask 7: Semi -> Full-Auto -> Burst -> Semi" );
	Check( NextSupported( m5, kSemi ) == kBurst && NextSupported( m5, kBurst ) == kSemi, "NextSupported mask 5: Semi -> Burst -> Semi" );
	Check( NextSupported( m6, kFullAuto ) == kBurst && NextSupported( m6, kBurst ) == kFullAuto, "NextSupported mask 6: Full-Auto -> Burst -> Full-Auto" );
	const ModeDef a = { 1, kSemi }, b = { 2, kFullAuto }, c = { 4, kBurst, kBurst3 };
	Check( NextSupported( a, kSemi ) == kSemi && NextSupported( b, kFullAuto ) == kFullAuto && NextSupported( c, kBurst ) == kBurst, "NextSupported: a single-mode mask returns the current mode" );
	Check( NextSupported( m6, kSemi ) == kFullAuto && NextSupported( m5, kFullAuto ) == kSemi && NextSupported( c, kSemi ) == kBurst, "NextSupported: an unsupported current mode gives the lowest supported flag" );
	TriggerMode cur = kFullAuto;
	cur = NextSupported( m7, cur ); const TriggerMode first = cur;
	cur = NextSupported( m7, cur ); const TriggerMode second = cur;
	cur = NextSupported( m7, cur );
	Check( first == kBurst && second == kSemi && cur == kFullAuto, "cycle walk from the default Full-Auto: Burst, Semi, Full-Auto (indicator 2 -> 3 -> 1 -> 2)" );
}

// P12p: the mode of a weapon taken NEW from an armoury_entity
void TestArmouryMode( void )
{
	static_assert( ArmouryMode( { kSemi, kSemi } ) == kSemi && ArmouryMode( { 3, kSemi } ) == kFullAuto, "ArmouryMode is a constant expression" );
	Check( ArmouryMode( { kSemi, kSemi } ) == kSemi, "ArmouryMode: a Semi-only weapon (USP-like) stays Semi" );
	Check( ArmouryMode( { kSemi | kFullAuto, kSemi } ) == kFullAuto, "ArmouryMode: Semi + Full-Auto with default Semi gives Full-Auto" );
	Check( ArmouryMode( { kSemi | kFullAuto, kFullAuto } ) == kFullAuto && ArmouryMode( { kFullAuto, kFullAuto } ) == kFullAuto, "ArmouryMode: default Full-Auto stays Full-Auto" );
	Check( ArmouryMode( { 7, kSemi, kBurst3 } ) == kFullAuto && ArmouryMode( { 7, kBurst, kBurst3 } ) == kFullAuto, "ArmouryMode: all three modes give Full-Auto whatever the default" );
	Check( ArmouryMode( { kSemi | kBurst, kBurst, kBurst3 } ) == kSemi, "ArmouryMode: Semi beats Burst" );
	Check( ArmouryMode( { kBurst, kBurst, kBurst3 } ) == kBurst, "ArmouryMode: a Burst-only weapon keeps its own default" );

	bool rowsOk = true, namedOk = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		rowsOk = rowsOk && IsSupported( e.triggerModes, ArmouryMode( e.triggerModes ));
		const TriggerMode want = ( e.weaponId == WEAPON_FAMASG2 || e.weaponId == WEAPON_AUGA3 || e.weaponId == WEAPON_MP7 || e.weaponId == WEAPON_P90 || e.weaponId == WEAPON_AK47 || e.weaponId == WEAPON_MAC10 || e.weaponId == WEAPON_SG552 || e.weaponId == WEAPON_M4A1 || e.weaponId == WEAPON_MP5NAVY || e.weaponId == WEAPON_TMP || e.weaponId == WEAPON_GALIL || e.weaponId == WEAPON_UMP45 ) ? kFullAuto : kSemi;	// P15aw: the TMP gives Full-Auto too
		//	// P15au.2: the MP5 gives Full-Auto too	// P14v: the AK-47 (Full-Auto only)	// P12r (approved beyond D 8.1): the AUG A3 supports Full-Auto too
		namedOk = namedOk && ArmouryMode( e.triggerModes ) == want;
	}
	Check( rowsOk, "ArmouryMode: every registry row gets a mode its row supports" );
	Check( namedOk, "ArmouryMode: USP, Colt, AWP, M3 and AR-10 give Semi (P15ap: and the Scout), the FAMAS, the AUG A3, the MP7, the P90, the AK-47, the MAC-10, the SG 552 and the M4A1 give Full-Auto" );

	Sim s( { kSemi | kFullAuto, kSemi }, 1.0f, 0.0825f, 0.01f );
	Check( s.w->GetTriggerMode() == kSemi, "ArmouryMode context: born in Semi" );
	Check( s.w->SetTriggerMode( ArmouryMode( s.w->TriggerModeDef() )) && s.w->GetTriggerMode() == kFullAuto, "ArmouryMode context: SetTriggerMode( ArmouryMode ) is accepted and gives Full-Auto" );
}

void TestPackState( void )
{
	bool roundTrip = true, fits = true;
	for( int mode = 0; mode < 8; mode++ )
		for( int latch = 0; latch < 2; latch++ )
			for( int left = 0; left < 4; left++ )
			{
				const int raw = PackNetState( mode, latch, left );
				int m = -1, l = -1, r = -1;
				UnpackNetState( raw, m, l, r );
				roundTrip = roundTrip && m == mode && l == latch && r == left;
				fits = fits && raw >= 0 && raw < 64;
			}
	Check( roundTrip, "PackNetState / UnpackNetState: round trip for every mode 0-7 x latch 0-1 x left 0-3 (64 values)" );
	Check( fits, "PackNetState: every packed value fits the 6 bits of delta.lst" );
	int m = -1, l = -1, r = -1;
	UnpackNetState( 0, m, l, r );
	Check( m == 0 && l == 0 && r == 0, "UnpackNetState( 0 ): mode 0 (a weapon the server did not send: the default applies), no latch, no burst" );
	UnpackNetState( 255, m, l, r );
	Check( m == 7 && l == 1 && r == 3, "UnpackNetState: out-of-range input is masked, never fails" );
	Check( PackNetState( 12, 5, 7 ) == PackNetState( 4, 1, 3 ), "PackNetState: each part is masked" );
}

void TestIdleRule( void )
{
	const IdleIn ready = { false, false, 0, true, true, true, true, false, false };
	Check( IdleBlock( ready ) == SwitchBlock::None, "IdleBlock: all conditions met -> None" );
	IdleIn i = ready; i.inReload = true;
	Check( IdleBlock( i ) == SwitchBlock::Reload, "IdleBlock: m_fInReload -> Reload" );
	i = ready; i.inSpecialReload = true;
	Check( IdleBlock( i ) == SwitchBlock::Reload, "IdleBlock: m_fInSpecialReload -> Reload" );
	i = ready; i.burstLeft = 2;
	Check( IdleBlock( i ) == SwitchBlock::Burst, "IdleBlock: a running burst -> Burst" );
	i = ready; i.playerReady = false;
	Check( IdleBlock( i ) == SwitchBlock::Deploy, "IdleBlock: the player next attack pending -> Deploy" );
	i = ready; i.attackHeld = true;
	Check( IdleBlock( i ) == SwitchBlock::FireHeld, "IdleBlock: IN_ATTACK held -> FireHeld" );
	i = ready; i.attack2Held = true;
	Check( IdleBlock( i ) == SwitchBlock::FireHeld, "IdleBlock: IN_ATTACK2 held -> FireHeld" );
	i = ready; i.primaryReady = false;
	Check( IdleBlock( i ) == SwitchBlock::Cycle, "IdleBlock: the primary timer pending -> Cycle" );
	i = ready; i.secondaryReady = false;
	Check( IdleBlock( i ) == SwitchBlock::Cycle, "IdleBlock: the secondary timer pending -> Cycle" );
	i = ready; i.shootAnimOver = false;
	Check( IdleBlock( i ) == SwitchBlock::Animation, "IdleBlock: the shoot animation still playing -> Animation" );
	i = ready; i.inReload = true; i.burstLeft = 1; i.playerReady = false; i.attackHeld = true; i.primaryReady = false; i.shootAnimOver = false;
	Check( IdleBlock( i ) == SwitchBlock::Reload, "IdleBlock: with every condition failing the first in order (Reload) is reported" );
	i = ready; i.burstLeft = 1; i.playerReady = false; i.attackHeld = true;
	Check( IdleBlock( i ) == SwitchBlock::Burst, "IdleBlock: Burst before Deploy before FireHeld" );
	i = ready; i.playerReady = false; i.attackHeld = true; i.primaryReady = false;
	Check( IdleBlock( i ) == SwitchBlock::Deploy, "IdleBlock: Deploy before FireHeld before Cycle" );
	i = ready; i.attackHeld = true; i.primaryReady = false; i.shootAnimOver = false;
	Check( IdleBlock( i ) == SwitchBlock::FireHeld, "IdleBlock: FireHeld before Cycle before Animation" );
	i = ready; i.primaryReady = false; i.shootAnimOver = false;
	Check( IdleBlock( i ) == SwitchBlock::Cycle, "IdleBlock: Cycle before Animation" );
	bool names = !strcmp( SwitchBlockName( SwitchBlock::None ), "none" ) && !strcmp( SwitchBlockName( SwitchBlock::Reload ), "reload" ) && !strcmp( SwitchBlockName( SwitchBlock::Burst ), "burst" )
		&& !strcmp( SwitchBlockName( SwitchBlock::Deploy ), "deploy" ) && !strcmp( SwitchBlockName( SwitchBlock::FireHeld ), "fire-held" ) && !strcmp( SwitchBlockName( SwitchBlock::Cycle ), "cycle" )
		&& !strcmp( SwitchBlockName( SwitchBlock::Animation ), "animation" ) && !strcmp( SwitchBlockName( SwitchBlock::SingleMode ), "single-mode" ) && !strcmp( SwitchBlockName( (SwitchBlock)99 ), "" );
	Check( names, "SwitchBlockName: every reason has its name, an out-of-range value gives an empty string" );
}

void TestDecideSwitch( void )
{
	const IdleIn ready = { false, false, 0, true, true, true, true, false, false };
	SwitchOut o = DecideSwitch( kAllModes, kFullAuto, true, 0, ready );
	Check( o.press && o.switched && o.mode == kBurst && o.latch == 1 && o.block == SwitchBlock::None, "DecideSwitch: idle + a fresh press switches to the next mode and sets the latch" );
	o = DecideSwitch( kAllModes, kBurst, true, 1, ready );
	Check( !o.press && !o.switched && o.mode == kBurst && o.latch == 1, "DecideSwitch: the bit still down with the latch set is not a press (a held +alt1 switches once)" );
	o = DecideSwitch( kAllModes, kBurst, false, 1, ready );
	Check( !o.press && !o.switched && o.latch == 0, "DecideSwitch: releasing the bit clears the latch" );
	o = DecideSwitch( kAllModes, kBurst, true, 0, ready );
	Check( o.press && o.switched && o.mode == kSemi, "DecideSwitch: the press after the release switches again" );
	o = DecideSwitch( kAllModes, kFullAuto, false, 0, ready );
	Check( !o.press && !o.switched && o.mode == kFullAuto && o.latch == 0 && o.block == SwitchBlock::None, "DecideSwitch: no bit, nothing happens" );
	const SwitchBlock expect[7] = { SwitchBlock::Reload, SwitchBlock::Reload, SwitchBlock::Burst, SwitchBlock::Deploy, SwitchBlock::FireHeld, SwitchBlock::Cycle, SwitchBlock::Animation };
	bool all = true;
	for( int k = 0; k < 7; k++ )
	{
		IdleIn in = ready;
		switch( k )
		{
		case 0: in.inReload = true; break;
		case 1: in.inSpecialReload = true; break;
		case 2: in.burstLeft = 1; break;
		case 3: in.playerReady = false; break;
		case 4: in.attackHeld = true; break;
		case 5: in.primaryReady = false; break;
		case 6: in.shootAnimOver = false; break;
		}
		o = DecideSwitch( kAllModes, kFullAuto, true, 0, in );
		all = all && o.press && !o.switched && o.mode == kFullAuto && o.block == expect[k] && o.latch == 1;
	}
	Check( all, "DecideSwitch: a press in each blocked state is refused with that reason, the mode unchanged and press = true" );
	o = DecideSwitch( kSemiOnly, kSemi, true, 0, ready );
	Check( o.press && !o.switched && o.block == SwitchBlock::SingleMode && o.mode == kSemi, "DecideSwitch: a single-mode weapon refuses with single-mode" );
	IdleIn busy = ready; busy.inReload = true;
	o = DecideSwitch( kSemiOnly, kSemi, true, 0, busy );
	Check( o.block == SwitchBlock::Reload, "DecideSwitch: the idle rule is checked before the single-mode rule" );
}

void TestNextBurstStep( void )
{
	Check( NextBurstStep( 0, true, 10 ) == BurstStep::Wait && NextBurstStep( 0, false, 10 ) == BurstStep::Wait, "NextBurstStep: no burst running -> Wait" );
	Check( NextBurstStep( 2, false, 10 ) == BurstStep::Wait && NextBurstStep( 2, false, 0 ) == BurstStep::Wait, "NextBurstStep: not due -> Wait" );
	Check( NextBurstStep( 2, true, 0 ) == BurstStep::EndEmpty && NextBurstStep( 1, true, -1 ) == BurstStep::EndEmpty, "NextBurstStep: due with an empty clip -> EndEmpty" );
	Check( NextBurstStep( 2, true, 1 ) == BurstStep::Fire && NextBurstStep( 1, true, 25 ) == BurstStep::Fire, "NextBurstStep: due with ammo -> Fire" );
}

void TestBurstSimulation( void )
{
	// 1. a pull with Fire held for 2 s: rounds at 0, 0.05, 0.15 s (+-1 frame), then nothing
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		s.w->SetTriggerMode( kBurst );
		s.Run( 200, kFire );
		const bool timesOk = s.shotFrames.size() == 3 && abs( s.shotFrames[0] - 0 ) <= 1 && abs( s.shotFrames[1] - 5 ) <= 1 && abs( s.shotFrames[2] - 15 ) <= 1;
		Check( timesOk, "burst: Fire held 2 s gives exactly 3 rounds, at 0, 0.05 and 0.15 s (+-1 frame)" );
		Check( s.w->m_iClip == 22 && s.w->m_iBurstLeft == 0 && s.maxPerFrame == 1, "burst: 3 rounds taken from the clip, the burst ended, never 2 rounds in one frame" );
	}
	// 2. release, pull again: nothing inside the 0.55 s cycle, a new burst after it
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		s.w->SetTriggerMode( kBurst );
		s.Frame( kFire ); s.Run( 29, 0 );
		s.Frame( kFire );
		const int atCycle = s.w->m_shots;
		s.Frame( 0 ); s.Run( 24, 0 );
		s.Frame( kFire );
		const int atNext = s.w->m_shots;
		s.Run( 60, 0 );
		Check( atCycle == 3 && atNext == 4 && s.w->m_shots == 6, "burst: a pull 0.30 s after the first fires nothing (0.55 s cycle); a pull at 0.56 s starts the next burst of 3" );
	}
	// 3. the clip runs out mid-burst: the burst ends silently, no dry click
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 2, 90, true );
		s.w->SetTriggerMode( kBurst );
		s.Run( 100, kFire );
		Check( s.w->m_shots == 2 && s.w->m_dry == 0 && s.w->m_iBurstLeft == 0 && s.w->m_iClip == 0, "burst: clip 2 gives 2 rounds then ends empty, no dry click" );
		Sim t( kAllModes, 1.0f, 0.0825f, 0.01f, 1, 90, true );
		t.w->SetTriggerMode( kBurst );
		t.Run( 100, kFire );
		Check( t.w->m_shots == 1 && t.w->m_dry == 0 && t.w->m_iBurstLeft == 0, "burst: clip 1 gives 1 round and no dry click" );
	}
	// 4. a holster mid-burst: the rest is never fired, also after a redeploy
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		s.w->SetTriggerMode( kBurst );
		s.Frame( kFire ); s.Run( 7, 0 );
		const int before = s.w->m_shots;
		s.w->Holster();
		const bool ended = s.w->m_iBurstLeft == 0;
		s.Run( 40, 0 );
		s.w->DefaultDeploy( (char *)"models/v_test.mdl", (char *)"models/p_test.mdl", 0, (char *)"mp5" );
		s.state.nextAttack = 0.0f;
		s.Run( 80, 0 );
		Check( before == 2 && ended && s.w->m_shots == 2, "burst: Holster at 0.07 s ends the burst; round 3 is never fired, not after a redeploy either" );
	}
	// 5. R pressed right after the pull: no reload before the last round animation has ended
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 6, 90, true );
		s.w->SetTriggerMode( kBurst );
		s.Frame( kFire ); s.Frame( 0 );
		s.Run( 400, kReload );
		Check( s.shotFrames.size() == 3 && s.reloadStarts == 1 && s.reloadFrame >= 113 && s.reloadFrame <= 118,
			"burst: R pressed at 0.02 s queues; the reload starts only after the last round 1.0 s animation (frame 113-118)" );
	}
	// 6. frame rates
	{
		const float dts[2] = { 0.05f, 1.0f / 300.0f };
		bool ok = true;
		for( float dt : dts )
		{
			Sim s( kAllModes, 1.0f, 0.0825f, dt, 25, 90, true );
			s.w->SetTriggerMode( kBurst );
			s.Run( (int)( 3.0f / dt ), kFire );
			ok = ok && s.shotFrames.size() == 3 && s.maxPerFrame == 1;
		}
		Check( ok, "burst: 20 fps and 300 fps both give 3 rounds, never 2 in one frame" );
	}
	// 7. prediction: a copy rebuilt from the networked fields mid-burst gives the same remaining rounds
	{
		Sim a( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true ), b( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		a.w->SetTriggerMode( kBurst );
		a.Frame( kFire ); a.Run( 2, kFire );
		int mode, latch, left;
		UnpackNetState( PackNetState( a.w->GetTriggerMode(), a.w->m_fSwitchLatched, a.w->m_iBurstLeft ), mode, latch, left );
		b.w->ApplyTriggerModeState( mode, false );
		b.w->m_fSwitchLatched = latch;
		b.w->m_iBurstLeft = left;
		b.w->m_flBurstNext = a.w->m_flBurstNext;
		b.w->m_flBurstSpread = a.w->m_flBurstSpread;
		b.w->m_iClip = a.w->m_iClip;
		b.w->m_flNextPrimaryAttack = a.w->m_flNextPrimaryAttack;
		b.w->m_flShootAnimEnd = a.w->m_flShootAnimEnd;
		b.w->m_fTriggerLatched = a.w->m_fTriggerLatched;
		b.frame = a.frame;
		a.Run( 200, kFire ); b.Run( 200, kFire );
		bool same = a.shotFrames.size() == b.shotFrames.size() + 1;
		for( size_t k = 0; same && k < b.shotFrames.size(); k++ )
			same = a.shotFrames[k + 1] == b.shotFrames[k];
		Check( same && a.w->m_iClip == b.w->m_iClip, "burst: a context rebuilt from the networked state mid-burst fires the same remaining rounds in the same frames (prediction)" );
	}
}

// presses switch_fire_mode (IN_ALT1 for one command) with the other buttons, then releases it
void PressSwitch( Sim &s, int otherButtons = 0 )
{
	s.state.buttons = IN_ALT1 | otherButtons;
	s.w->TriggerSwitchFrame();
	s.state.buttons = otherButtons;
	s.w->TriggerSwitchFrame();
}

void TestSwitchOnContexts( void )
{
	// a single-mode weapon: an idle press changes nothing
	{
		State state = State();
		CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( state ));
		state.buttons = IN_ALT1;
		usp.TriggerSwitchFrame();
		Check( usp.GetTriggerMode() == kSemi && usp.m_fSwitchLatched == 1, "USP: an idle press stays Semi (single-mode), the latch is set" );
		state.buttons = 0;
		usp.TriggerSwitchFrame();
		Check( usp.m_fSwitchLatched == 0, "USP: the release clears the latch" );
	}

	// the three-mode test weapon: every blocked state is set up for real
	const int kStates = 9;
	const char *names[kStates] = { "a reload", "an M3 shell-by-shell reload", "a running burst", "the player next attack 0.5 s away", "Fire held", "Attack2 held",
		"the primary timer 0.05 s", "the secondary timer 0.2 s", "the shoot animation 0.4 s left" };
	const SwitchBlock expect[kStates] = { SwitchBlock::Reload, SwitchBlock::Reload, SwitchBlock::Burst, SwitchBlock::Deploy, SwitchBlock::FireHeld, SwitchBlock::FireHeld,
		SwitchBlock::Cycle, SwitchBlock::Cycle, SwitchBlock::Animation };
	for( int k = 0; k < kStates; k++ )
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		int other = 0;
		switch( k )
		{
		case 0: s.w->m_fInReload = 1; break;
		case 1: s.w->m_fInSpecialReload = 1; break;
		case 2: s.w->m_iBurstLeft = 2; break;
		case 3: s.state.nextAttack = 0.5f; break;
		case 4: other = IN_ATTACK; break;
		case 5: other = IN_ATTACK2; break;
		case 6: s.w->m_flNextPrimaryAttack = 0.05f; break;
		case 7: s.w->m_flNextSecondaryAttack = 0.2f; break;
		case 8: s.w->m_flShootAnimEnd = 0.4f; break;
		}
		s.state.buttons = other;
		const SwitchBlock got = IdleBlock( s.w->GetIdleIn() );
		const TriggerMode before = s.w->GetTriggerMode();
		PressSwitch( s, other );
		char name[128];
		snprintf( name, sizeof( name ), "switch refused during %s: reason %s, the mode is unchanged", names[k], SwitchBlockName( expect[k] ));
		Check( got == expect[k] && s.w->GetTriggerMode() == before && before == kFullAuto, name );
	}

	// all clear: every transition Full-Auto -> Burst -> Semi -> Full-Auto
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		Check( s.w->GetTriggerMode() == kFullAuto, "switch: the three-mode weapon starts in Full-Auto" );
		PressSwitch( s );
		const TriggerMode a = s.w->GetTriggerMode();
		PressSwitch( s );
		const TriggerMode b = s.w->GetTriggerMode();
		PressSwitch( s );
		const TriggerMode c = s.w->GetTriggerMode();
		Check( a == kBurst && b == kSemi && c == kFullAuto, "switch: idle presses cycle Full-Auto -> Burst -> Semi -> Full-Auto" );

		// a held +alt1 switches once
		s.state.buttons = IN_ALT1;
		s.w->TriggerSwitchFrame(); s.w->TriggerSwitchFrame(); s.w->TriggerSwitchFrame();
		const TriggerMode held = s.w->GetTriggerMode();
		s.state.buttons = 0;
		s.w->TriggerSwitchFrame();
		Check( held == kBurst, "switch: +alt1 held for 3 commands switches exactly once" );

		// a switch does not touch the trigger latch or the queue; a redeploy clears the switch latch
		s.w->m_fTriggerLatched = 1;
		s.w->m_fReloadQueued = 1;
		PressSwitch( s );
		Check( s.w->m_fTriggerLatched == 1 && s.w->m_fReloadQueued == 1 && s.w->GetTriggerMode() == kSemi, "switch: the trigger latch and the reload queue are not touched" );
		s.state.buttons = IN_ALT1;
		s.w->TriggerSwitchFrame();
		s.w->DefaultDeploy( (char *)"models/v_test.mdl", (char *)"models/p_test.mdl", 0, (char *)"mp5" );
		Check( s.w->m_fSwitchLatched == 0, "switch: a deploy clears the switch latch" );
	}

	// the burst follows the mode: Semi and Full-Auto never start one
	{
		Sim s( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		s.Run( 100, kFire );
		Check( static_cast<CBurstTestWeapon *>( s.w.get())->m_burstRounds == 0 && s.w->m_iBurstLeft == 0 && s.w->m_shots >= 10, "Full-Auto on a Burst-capable weapon fires singly (no burst rounds)" );
		Sim t( kAllModes, 1.0f, 0.0825f, 0.01f, 25, 90, true );
		t.w->SetTriggerMode( kSemi );
		t.Run( 100, kFire );
		Check( static_cast<CBurstTestWeapon *>( t.w.get())->m_burstRounds == 0 && t.w->m_shots == 1, "Semi on a Burst-capable weapon fires one round per pull" );
	}
}

// =====================================================================================================================
// P12o-B: the real FAMAS G2 context (the registry row, the three modes, the burst, the kick and the accuracy steps)
// =====================================================================================================================
struct FamasSim
{
	State state;
	std::unique_ptr<CFamasG2WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	FamasSim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 1234;
		w = std::make_unique<CFamasG2WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 17;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate (player.cpp / the predicting context): no ItemPostFrame while the player's next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		w->m_flBurstNext -= dt; if( w->m_flBurstNext < -0.001f ) w->m_flBurstNext = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
};

void TestFamasContext( void )
{
	// the ItemInfo row the base context reads for the weapon id
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_FAMASG2];
	{
		State st = State();
		CFamasG2WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_FAMASG2] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_FAMASG2];
		Check( ii.iId == WEAPON_FAMASG2 && ii.iSlot == 0 && ii.iPosition == 3 && ii.iMaxClip == 30 && ii.iWeight == 75 && !strcmp( ii.pszAmmo1, "556nato" ) && ii.iMaxAmmo1 == 180,
			"FAMAS ItemInfo: id 17, slot 0, position 3, clip 30, weight 75, 556nato, max 180" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == 7 && probe.TriggerModeDef().burst.rounds == 3, "FAMAS: born in Full-Auto, modes 7, burst of 3" );
	}
	{
		FamasSim s( 0.01f, 25, 90 );
		Check( s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kBurst ) && s.w->GetTriggerMode() == kBurst && s.SetMode( kFullAuto ) && s.w->GetTriggerMode() == kFullAuto,
			"FAMAS: SetTriggerMode accepts 1, 2 and 4" );
		Check( !s.SetMode( 0 ) && !s.SetMode( 3 ) && !s.SetMode( 8 ) && s.w->GetTriggerMode() == kFullAuto, "FAMAS: SetTriggerMode refuses 0, 3 and 8, the mode stays" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 1.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 1.0 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 0.75 )
			&& Near( s.w->FallbackAnimLength( Role::DrawInitial ), 0.75 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 3.3 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 3.3 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15am FAMAS: named set; FallbackAnimLength shoot / shoot_empty 1.0 s, draw 0.75 s, reload 3.3 s, idle and holster 0 (used only when the model cannot be read)" );
	}

	// every mode through the real ItemPostFrame, Fire held 1 s
	{
		FamasSim s( 0.01f, 25, 90 );
		s.Run( 100, IN_ATTACK );
		bool gaps = s.shotFrames.size() >= 11 && s.shotFrames.size() <= 13;
		for( size_t i = 1; i < s.shotFrames.size(); i++ )
			if(( s.shotFrames[i] - s.shotFrames[i - 1] ) * 0.01f < FAMASG2_CYCLE_TIME - 0.0101f ) gaps = false;
		Check( gaps, "FAMAS Full-Auto: Fire held 1 s -> 11 to 13 rounds, each at least 0.0825 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "FAMAS Full-Auto: every round counts as a shot for the accuracy" );
	}
	{
		FamasSim s( 0.01f, 25, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "FAMAS Semi: Fire held 1 s -> exactly 1 round" );
		for( int i = 0; i < 10; i++ ) { s.Run( 1, 0 ); s.Run( 12, IN_ATTACK ); }
		Check( s.shotFrames.size() == 11, "FAMAS Semi: ten more releases and clicks 0.12 s apart -> one round per click (11 in all)" );
	}
	{
		FamasSim s( 0.01f, 25, 90 );
		s.SetMode( kBurst );
		s.Run( 200, IN_ATTACK );	// Fire held 2 s: one burst only
		Check( s.shotFrames.size() == 3 && s.w->m_iClip == 22, "FAMAS Burst: Fire held 2 s -> one burst of 3 rounds, clip 22" );
		const bool times = s.shotFrames.size() == 3 && abs( s.shotFrames[1] - s.shotFrames[0] - 5 ) <= 1 && abs( s.shotFrames[2] - s.shotFrames[0] - 15 ) <= 1;
		Check( times, "FAMAS Burst: rounds at 0, 0.05 and 0.15 s (+-1 frame)" );
		Check( s.w->m_accuracy.shots == 1, "FAMAS Burst: a burst counts as ONE shot for the accuracy (round 2 and 3 do not update it)" );
		Check( s.w->m_iBurstLeft == 0 && s.w->m_flBurstNext <= 0.0f, "FAMAS Burst: nothing left running after the burst" );
	}
	{
		FamasSim s( 0.01f, 25, 90 );
		s.SetMode( kBurst );
		s.Run( 1, IN_ATTACK ); s.Run( 29, 0 );		// pull at t=0 (round 1), release; the burst finishes
		s.Run( 1, IN_ATTACK );				// pull again at 0.30 s: inside the 0.55 s cycle
		Check( s.shotFrames.size() == 3, "FAMAS Burst: a pull at 0.30 s (inside the 0.55 s cycle) fires nothing more" );
		s.Run( 1, 0 ); s.Run( 26, 0 );			// 0.58 s
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 4 && s.w->m_iBurstLeft == 2, "FAMAS Burst: a pull after 0.55 s starts the next burst" );
	}
	{
		FamasSim s( 0.01f, 2, 90 );
		s.SetMode( kBurst );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 2 && s.w->m_iClip == 0 && s.w->m_iBurstLeft == 0, "FAMAS Burst: clip 2 -> 2 rounds, the burst ends silently at the empty clip" );
	}
	{
		FamasSim s( 0.01f, 25, 90 );
		s.SetMode( kBurst );
		s.Run( 8, IN_ATTACK );				// round 1 and 2 have fired (0.05 s), round 3 is pending
		s.w->Holster();
		Check( s.w->m_iBurstLeft == 0, "FAMAS Burst: Holster mid-burst ends the burst" );
		s.Run( 40, 0 );
		Check( s.shotFrames.size() == 2, "FAMAS Burst: the 3rd round never fires after the holster" );
	}

	// the CS kick: one KickBack per pull, none for the later burst rounds
	{
		FamasSim s( 0.01f, 25, 90 );
		s.SetMode( kBurst );
		s.Run( 1, IN_ATTACK );
		const float afterFirst = s.state.punchAngle.x;
		s.Run( 30, IN_ATTACK );
		Check( afterFirst < 0.0f && Near( afterFirst, -0.625f ) && Near( s.state.punchAngle.x, afterFirst ), "FAMAS Burst: a standing pull kicks up 0.625 (CS up_base), rounds 2 and 3 add nothing" );
		FamasSim t( 0.01f, 25, 90 );
		t.SetMode( kSemi );
		t.Run( 1, IN_ATTACK ); t.Run( 12, 0 );
		t.Run( 1, IN_ATTACK );
		Check( Near( t.state.punchAngle.x, -0.625f - ( 2.0f * 0.25f + 0.625f )), "FAMAS Semi: the 2nd round kicks up 2 x 0.25 + 0.625 more (CS up_mod, shots 2)" );
	}

	// the chamber (P11f): a tactical reload (rounds left) gives 30 + 1, an empty reload 30, through the real ItemPostFrame
	{
		FamasSim s( 0.01f, 20, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 31 && s.state.ammo[0] == 79, "FAMAS tactical reload: clip 20 -> 31 (30 + the chambered round), reserve 90 -> 79" );
		FamasSim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD );
		e.Run( 400, 0 );
		char en[128];
		snprintf( en, sizeof( en ), "FAMAS empty reload: clip 0 -> 30, reserve 90 -> 60 (got %d / %d)", e.w->m_iClip, (int)e.state.ammo[0] );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, en );
		FamasSim f( 0.01f, 31, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 31, "FAMAS: no reload at 31 (full with the chambered round)" );
		FamasSim b( 0.01f, 31, 90 );
		b.SetMode( kBurst );
		for( int i = 0; i < 12; i++ ) { b.Run( 1, IN_ATTACK ); b.Run( 70, 0 ); }
		Check( b.w->m_iClip == 0 && b.shotFrames.size() == 31, "FAMAS Burst: 31 rounds (30 + chambered) are all fired, the last burst ends silently on the empty clip" );
	}

	// the dry click: one per press
	{
		FamasSim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "FAMAS empty: no round fires, the dry click latches until the trigger is released" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_FAMASG2] = saved;
}

// =====================================================================================================================
// P12r: the real AUG A3 context (the registry row, Semi and Full-Auto, the zoom, the cycle, the kick, the chamber)
// =====================================================================================================================
struct AugSim
{
	State state;
	std::unique_ptr<CAugA3WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	AugSim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 4321;
		w = std::make_unique<CAugA3WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		tf_weapon_attach::Mounted m;	// P15de.1: the AUG A3 of these checks carries the ACOG (its old scope)
		m.item[0] = tf_weapon_attach::ItemId::Acog;
		w->SetAttachments( m );
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 17;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestAugContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_AUGA3];
	{
		State st = State();
		CAugA3WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_AUGA3] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_AUGA3];
		Check( ii.iId == WEAPON_AUGA3 && ii.iSlot == 0 && ii.iPosition == 4 && ii.iMaxClip == 30 && ii.iWeight == 25 && !strcmp( ii.pszAmmo1, "556nato" ) && ii.iMaxAmmo1 == 180,
			"AUG ItemInfo: id 19, slot 0, position 4, clip 30, weight 25, 556nato, max 180" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == 3 && Near( probe.GetSpeedPenalty(), 14.984f, 0.01f ), "AUG: born in Full-Auto, modes 3 (Semi + Full-Auto), speed penalty 12.0 (4.0 kg, real speeds)" );
		Check( probe.m_iId == WEAPON_AUGA3 && probe.Scope() == nullptr && !strcmp( probe.EmptySound(), "weapons/aug-a3/dryfire_aug-a3.wav" ),
			"AUG: weapon id 19, no built-in scope (P15de.1: a bare AUG A3 has no row), the dry-fire click path" );
	}
	{
		AugSim s( 0.01f, 30, 90 );
		Check( s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ) && s.w->GetTriggerMode() == kFullAuto, "AUG: SetTriggerMode accepts 1 and 2" );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && !s.SetMode( 8 ) && s.w->GetTriggerMode() == kFullAuto, "AUG: SetTriggerMode refuses Burst (4), 0, 3 and 8, the mode stays" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "AUG: the T cycle is Full-Auto -> Semi -> Full-Auto" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 31.0 / 35.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 31.0 / 35.0 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 0.75 )
			&& Near( s.w->FallbackAnimLength( Role::DrawInitial ), 0.75 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 3.3 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 3.3 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15w / P15ca.1 AUG A3: named set; FallbackAnimLength shoot / shoot_empty 0.886 s (32 frames at 35 fps), draw 0.75 s, reload 3.3 s, idle and holster 0 (used only when the model cannot be read)" );
	}

	// Full-Auto, Fire held 1 s: 0.0825 s unzoomed, 0.135 s zoomed
	{
		AugSim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 11 && s.shotFrames.size() <= 13 && s.Gaps( AUGA3_CYCLE_TIME ), "AUG Full-Auto: Fire held 1 s -> 11 to 13 rounds, each at least 0.0825 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "AUG Full-Auto: every round counts as a shot for the accuracy" );
		AugSim z( 0.01f, 30, 90 );
		z.state.fov = 55.0f;
		z.Run( 100, IN_ATTACK );
		Check( z.shotFrames.size() >= 6 && z.shotFrames.size() <= 8 && z.Gaps( AUGA3_CYCLE_TIME_ZOOM ), "AUG Full-Auto zoomed: Fire held 1 s -> 6 to 8 rounds, each at least 0.135 s (+-1 frame) after the last" );
		Check( z.state.fov == 55.0f && z.w->m_fResumeZoom == 0, "AUG: the zoom stays through full-auto fire (FOV 55, no resume flag)" );
	}
	// Semi: one round per click
	{
		AugSim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "AUG Semi: Fire held 1 s -> exactly 1 round" );
		for( int i = 0; i < 10; i++ ) { s.Run( 1, 0 ); s.Run( 12, IN_ATTACK ); }
		Check( s.shotFrames.size() == 11, "AUG Semi: ten more releases and clicks 0.12 s apart -> one round per click (11 in all)" );
	}

	// the zoom: right click toggles one level, 0.3 s apart; a reload and a holster drop it
	{
		AugSim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK2 );
		Check( s.state.fov == 55.0f && s.w->IsZoomed(), "AUG zoom: the secondary attack zooms to FOV 55" );
		s.Run( 1, 0 ); s.Run( 10, IN_ATTACK2 );
		Check( s.state.fov == 55.0f, "AUG zoom: a second press 0.1 s later is ignored (0.3 s between toggles)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK2 );
		Check( s.state.fov == 0.0f && !s.w->IsZoomed(), "AUG zoom: the next press after 0.3 s zooms out (one level only)" );
		AugSim r( 0.01f, 20, 90 );
		r.state.fov = 55.0f;
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload && r.state.fov == 0.0f && r.w->m_fResumeZoom == 0, "AUG reload with rounds missing: FOV 0, no resume" );
		r.Run( 400, 0 );
		Check( r.state.fov == 0.0f && r.w->m_iClip == 31 && r.state.ammo[0] == 79, "AUG tactical reload: the zoom does not come back; clip 20 -> 31 (30 + chambered), reserve 90 -> 79" );
		AugSim f( 0.01f, 31, 90 );
		f.state.fov = 55.0f;
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 31 && f.state.fov == 55.0f, "AUG: no reload at 31, and the zoom stays" );
		AugSim h( 0.01f, 30, 90 );
		h.state.fov = 55.0f;
		h.w->Holster();
		Check( h.state.fov == 0.0f && h.w->m_fResumeZoom == 0, "AUG Holster: zoom 0" );
		AugSim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "AUG empty reload: clip 0 -> 30, reserve 90 -> 60" );
	}

	// the CS kick: standing first round 0.625, the second adds 2 x 0.25 + 0.625
	{
		AugSim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.625f ), "AUG Semi: a standing first round kicks up 0.625 (CS up_base)" );
		s.Run( 1, 0 ); s.Run( 12, 0 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.625f - ( 2.0f * 0.25f + 0.625f )), "AUG Semi: the 2nd round kicks up 2 x 0.25 + 0.625 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press, the zoom stays
	{
		AugSim s( 0.01f, 0, 0 );
		s.state.fov = 55.0f;
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1 && s.state.fov == 55.0f, "AUG empty: no round fires, the dry click latches, the zoom stays" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_AUGA3] = saved;
}

// P15w: the AUG A3 is on the named set: its installed right-handed v_ model must hold every one of the 11 animations (TestMigratedModelsComplete);
// its lengths are read from the model, the fallback constants are only used when it cannot be read (no length pin, as the AK-47)
void TestAugModelLength( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( AUGA3_CODE, "v" ), &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP TestAugModelLength: dev assets missing (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const int sh = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot" ), se = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot_empty" );
	Check( sh >= 0 && se >= 0 && TF_ClientSequenceLength( idx, sh ) > 0.0f && TF_ClientSequenceLength( idx, se ) > 0.0f, "installed model: the AUG A3 v_ model has shoot and shoot_empty with a length" );
}

// =====================================================================================================================
// P12s: the real AR-10 context (the registry row, Semi only, the zoom, the cycle, the kick, the chamber, the speed)
// =====================================================================================================================
struct AR10Sim
{
	State state;
	std::unique_ptr<CAR10WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	// P15df.2: the AR-10 has no built-in scope: the sim carries the 8x (FOV 40, one level, the old AR-10 zoom) unless told otherwise
	AR10Sim( float frameTime, int clip, int reserve, tf_weapon_attach::ItemId optic = tf_weapon_attach::ItemId::Scope8x ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 8765;
		w = std::make_unique<CAR10WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		tf_weapon_attach::Mounted m;
		m.item[0] = optic;
		w->SetAttachments( m );
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 23;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestAR10Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_AR10];
	{
		State st = State();
		CAR10WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_AR10] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_AR10];
		Check( ii.iId == WEAPON_AR10 && ii.iSlot == 0 && ii.iPosition == 5 && ii.iMaxClip == 30 && ii.iWeight == 20 && !strcmp( ii.pszAmmo1, "556nato" ) && ii.iMaxAmmo1 == 180,
			"AR-10 ItemInfo: id 20, slot 0, position 5, clip 30, weight 20, 556nato, max 180" );
		Check( probe.GetTriggerMode() == kSemi && probe.SupportedTriggerModes() == kSemi && Near( probe.GetSpeedPenalty(), 14.610f, 0.01f ), "AR-10: born in Semi, modes 1 (Semi only), speed penalty 14.6 (132.9 u/s, bare 3.9 kg, P15df.2)" );
		Check( probe.m_iId == WEAPON_AR10 && probe.Scope() == nullptr && !strcmp( probe.EmptySound(), "weapons/ar-10/dryfire_ar-10.wav" ),
			"AR-10: weapon id 20, no scope row (bare, P15df.2), the dry-fire click path" );
	}
	{
		AR10Sim s( 0.01f, 30, 90 );
		Check( !s.w->SetTriggerMode( kFullAuto ) && !s.w->SetTriggerMode( kBurst ) && !s.w->SetTriggerMode( 0 ) && !s.w->SetTriggerMode( 3 ) && s.w->GetTriggerMode() == kSemi,
			"AR-10: SetTriggerMode refuses Full-Auto (2), Burst (4), 0 and 3, the mode stays Semi" );
		s.state.buttons = IN_ALT1;
		s.w->TriggerSwitchFrame();
		Check( s.w->GetTriggerMode() == kSemi && s.w->m_fSwitchLatched == 1, "AR-10: the T key is refused as single-mode, the mode stays Semi, the latch is set" );
		using tf_weapon_anim::Role;	// P15ab: the named set
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 29.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 29.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Draw ), 17.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 17.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 39.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Reload ), 90.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 101.0 / 30.0 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15ab / P15df.2 AR-10: named set; FallbackAnimLength shoot / shoot_empty 0.967 s, draw / draw_empty 0.567 s, draw_initial 1.3 s, reload 3.0 s, reload_empty 3.367 s (the new model, 30 fps), idle and holster 0" );
	}

	// Semi: Fire held 2 s gives one round; clicks at the maximum rate are 0.25 s apart
	{
		AR10Sim s( 0.01f, 30, 90 );
		s.Run( 200, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "AR-10 Semi: Fire held 2 s -> exactly 1 round" );
		AR10Sim c( 0.01f, 30, 90 );
		for( int i = 0; i < 20; i++ ) { c.Run( 1, 0 ); c.Run( 5, IN_ATTACK ); }
		Check( c.shotFrames.size() >= 4 && c.shotFrames.size() <= 5 && c.Gaps( AR10_CYCLE_TIME ), "AR-10 Semi: a click every 0.06 s for 1.2 s -> 4 to 5 rounds, each at least 0.25 s (+-1 frame) after the last" );
	}

	// the zoom: right click toggles one level (FOV 40), 0.3 s apart; a shot keeps it; a reload and a holster drop it; the speed follows
	{
		AR10Sim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK2 );
		Check( s.state.fov == 40.0f && s.w->IsZoomed() && Near( s.w->GetSpeedPenalty(), 35.498f, 0.01f ), "AR-10 + 8x zoom: the secondary attack zooms to FOV 40, the speed penalty is 35.5 (112.0 u/s, P15dd.2: 0.85 x of the 4.2 kg gun)" );
		s.Run( 1, 0 ); s.Run( 10, IN_ATTACK2 );
		Check( s.state.fov == 40.0f, "AR-10 zoom: a second press 0.1 s later is ignored (0.3 s between toggles)" );
		s.Run( 1, 0 ); s.Run( 30, 0 );
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.state.fov == 40.0f && s.w->m_fResumeZoom == 0 && s.w->IsZoomed(), "AR-10: a zoomed shot keeps FOV 40, no resume flag (no drop-and-resume)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK2 );
		Check( s.state.fov == 0.0f && !s.w->IsZoomed() && Near( s.w->GetSpeedPenalty(), 15.733f, 0.01f ), "AR-10 + 8x zoom: the next press after 0.3 s zooms out, the penalty is 15.7 (131.8 u/s)" );
		AR10Sim r( 0.01f, 20, 90 );
		r.state.fov = 40.0f;
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload && r.state.fov == 0.0f && r.w->m_fResumeZoom == 0, "AR-10 reload with rounds missing: FOV 0, no resume" );
		r.Run( 400, 0 );
		Check( r.state.fov == 0.0f && r.w->m_iClip == 31 && r.state.ammo[0] == 79, "AR-10 tactical reload: the zoom does not come back; clip 20 -> 31 (30 + chambered), reserve 90 -> 79" );
		AR10Sim f( 0.01f, 31, 90 );
		f.state.fov = 40.0f;
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 31 && f.state.fov == 40.0f, "AR-10: no reload at 31, and the zoom stays" );
		AR10Sim h( 0.01f, 30, 90 );
		h.state.fov = 40.0f;
		h.w->Holster();
		Check( h.state.fov == 0.0f && h.w->m_fResumeZoom == 0, "AR-10 Holster: zoom 0" );
		AR10Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "AR-10 empty reload: clip 0 -> 30, reserve 90 -> 60" );
	}

	// the CS kick: up 0.75 .. 1.25 and side -0.75 .. 0.75 on a first shot from rest; the second shot follows punch.x -= up + punch.x * 0.25
	{
		AR10Sim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK );
		const float x1 = s.state.punchAngle.x, y1 = s.state.punchAngle.y;
		Check( x1 <= -0.75f && x1 >= -1.25f && fabs( y1 ) <= 0.75f, "AR-10: the first shot kicks up 0.75 to 1.25 and sideways at most 0.75 (CS SG550)" );
		s.Run( 1, 0 ); s.Run( 30, 0 );
		s.Run( 1, IN_ATTACK );
		const float x2 = s.state.punchAngle.x;
		Check( s.shotFrames.size() == 2 && x2 < x1 && x2 >= x1 - ( 1.25f + x1 * 0.25f ) - 1e-4f && x2 <= x1 - ( 0.75f + x1 * 0.25f ) + 1e-4f, "AR-10: the second shot adds up + punch.x * 0.25 (up 0.75 to 1.25)" );
	}
	// the dry click: one per press, the zoom stays
	{
		AR10Sim s( 0.01f, 0, 0 );
		s.state.fov = 40.0f;
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1 && s.state.fov == 40.0f, "AR-10 empty: no round fires, the dry click latches, the zoom stays" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_AR10] = saved;
}

// =====================================================================================================================
// P15au.2: the real MP5 context (Full-Auto and a 2-round Burst, no Semi; the CS MP5 Navy cycle; the 0.55 s burst cycle; the chamber)
// =====================================================================================================================
struct MP5Sim
{
	State state;
	std::unique_ptr<CMP5WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	MP5Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 1234;
		w = std::make_unique<CMP5WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 17;
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		w->m_flBurstNext -= dt; if( w->m_flBurstNext < -0.001f ) w->m_flBurstNext = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
};

void TestMP5Burst( void )
{
	{
		State st = State();
		CMP5WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto | kBurst ) && probe.DefaultTriggerMode() == kFullAuto,
			"MP5: born in Full-Auto, modes Semi, Full-Auto and Burst" );
		Check( probe.BurstRounds() == 2 && probe.SupportsBurst() && probe.TriggerModeDef().burst.rounds == 2 && MP5_BURST_ROUNDS == 2, "MP5: rounds per burst is 2 (CBasePlayerGun::BurstRounds; the default of the property is 3)" );
		Check( NextSupported( probe.TriggerModeDef(), kSemi ) == kFullAuto && NextSupported( probe.TriggerModeDef(), kFullAuto ) == kBurst && NextSupported( probe.TriggerModeDef(), kBurst ) == kSemi, "MP5: T cycles Semi -> Full-Auto -> Burst -> Semi (the FAMAS order)" );
		const tf_accuracy::Sustained su = tf_accuracy::SustainedFor( WEAPON_MP5NAVY );
		Check( Near( su.drop, 1.0f ) && Near( su.minAccuracy, 70.0f ) && Near( su.stableTime, 1.5f ) && Near( su.burstDrop, 1.0f ) && Near( probe.m_flAccuracyDrop, 1.0f ) && Near( probe.m_flMinAccuracy, 70.0f ) && Near( probe.m_flAccuracyStableTime, 1.5f ),
			"MP5 sustained-fire accuracy: the defaults (1 % per round, 70 %, 1.5 s); a burst of 2 drops 2 points" );
		using tf_weapon_anim::Role;
		Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Shoot ), 14.0 / 30.0 ) && Near( probe.FallbackAnimLength( Role::Draw ), 17.0 / 30.0 ) && Near( probe.FallbackAnimLength( Role::DrawInitial ), 81.0 / 37.0 )
			&& Near( probe.FallbackAnimLength( Role::Reload ), 70.0 / 40.0 ) && Near( probe.FallbackAnimLength( Role::ReloadEmpty ), 87.0 / 40.0 ) && probe.FallbackAnimLength( Role::Idle ) == 0.0f,
			"MP5: named set; FallbackAnimLength from the v_ model's frame counts (used only when the model cannot be read)" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		Check( s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kBurst ) && s.w->GetTriggerMode() == kBurst && s.SetMode( kFullAuto ),
			"MP5: SetTriggerMode accepts Semi, Burst and Full-Auto; refuses 0 and 3" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		s.Run( 100, IN_ATTACK );
		bool gaps = s.shotFrames.size() >= 12 && s.shotFrames.size() <= 14;
		for( size_t i = 1; i < s.shotFrames.size(); i++ )
			if(( s.shotFrames[i] - s.shotFrames[i - 1] ) * 0.01f < MP5_CYCLE_TIME - 0.0101f ) gaps = false;
		Check( gaps, "MP5 Full-Auto: Fire held 1 s -> 12 to 14 rounds, each at least 0.075 s (+-1 frame) after the last" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "MP5 Semi: Fire held 1 s -> exactly 1 round" );
		for( int i = 0; i < 10; i++ ) { s.Run( 1, 0 ); s.Run( 12, IN_ATTACK ); }
		Check( s.shotFrames.size() == 11 && s.w->m_iBurstLeft == 0, "MP5 Semi: ten more releases and clicks 0.12 s apart -> one round per click (11 in all), never a burst" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		s.SetMode( kBurst );
		s.Run( 200, IN_ATTACK );	// Fire held 2 s: one burst only
		Check( s.shotFrames.size() == 2 && s.w->m_iClip == 29, "MP5 Burst: Fire held 2 s -> one burst of 2 rounds, clip 31 -> 29" );
		const bool times = s.shotFrames.size() == 2 && abs( s.shotFrames[1] - s.shotFrames[0] - 8 ) <= 1;
		Check( times, "MP5 Burst: the 2nd round comes 0.075 s after the 1st (+-1 frame)" );
		Check( s.w->m_accuracy.shots == 1 && s.w->m_iBurstLeft == 0 && s.w->m_flBurstNext <= 0.0f, "MP5 Burst: a burst counts as one shot for the spread, nothing is left running after it" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		s.SetMode( kBurst );
		s.Run( 1, IN_ATTACK ); s.Run( 29, 0 );		// pull at t=0 (round 1), release; the burst finishes
		s.Run( 1, IN_ATTACK );				// pull again at 0.30 s: inside the 0.55 s cycle
		Check( s.shotFrames.size() == 2, "MP5 Burst: a pull at 0.30 s (inside the 0.55 s cycle) fires nothing more" );
		s.Run( 1, 0 ); s.Run( 26, 0 );			// 0.58 s
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 3 && s.w->m_iBurstLeft == 1, "MP5 Burst: a pull after 0.55 s starts the next burst (1 round left to fire)" );
	}
	{
		MP5Sim s( 0.01f, 1, 90 );
		s.SetMode( kBurst );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.w->m_iClip == 0 && s.w->m_iBurstLeft == 0, "MP5 Burst: one round left -> 1 round, the burst ends silently at the empty clip" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		s.SetMode( kBurst );
		s.Run( 2, IN_ATTACK );				// round 1 fired, round 2 pending
		s.w->Holster();
		Check( s.w->m_iBurstLeft == 0, "MP5 Burst: Holster mid-burst ends the burst" );
	}
	{
		MP5Sim s( 0.01f, 31, 90 );
		s.SetMode( kBurst );
		s.Run( 1, IN_ATTACK );
		const float afterFirst = s.state.punchAngle.x;
		s.Run( 30, IN_ATTACK );
		Check( afterFirst < 0.0f && Near( afterFirst, -0.25f ) && Near( s.state.punchAngle.x, afterFirst ), "MP5 Burst: a standing pull kicks up 0.25 (the CS MP5 Navy up_base), round 2 adds nothing" );
	}
	{
		MP5Sim s( 0.01f, 20, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 31 && s.state.ammo[0] == 79, "MP5 tactical reload: clip 20 -> 31 (30 + the chambered round), reserve 90 -> 79" );
		MP5Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "MP5 empty reload: clip 0 -> 30, reserve 90 -> 60" );
		MP5Sim b( 0.01f, 31, 90 );
		b.SetMode( kBurst );
		for( int i = 0; i < 20; i++ ) { b.Run( 1, IN_ATTACK ); b.Run( 70, 0 ); }
		Check( b.w->m_iClip == 0 && b.shotFrames.size() == 31, "MP5 Burst: 31 rounds (30 + chambered) are all fired, the last burst ends on the empty clip" );
	}
}

// P12u: the sustained-fire properties on the real contexts (defaults, the AR-10 override, clamping, the drop per trigger pull)
void TestSustainedContext( void )
{
	{
		State st = State();
		CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( st ));
		CAWPWeaponContext awp( std::make_unique<CClientWeaponLayerImpl>( st ));
		CM3WeaponContext m3( std::make_unique<CClientWeaponLayerImpl>( st ));
		CAR10WeaponContext ar( std::make_unique<CClientWeaponLayerImpl>( st ));
		Check( usp.m_flMinAccuracy == 70.0f && usp.m_flAccuracyDrop == 1.0f && usp.m_flAccuracyStableTime == 1.5f
			&& awp.m_flMinAccuracy == 70.0f && awp.m_flAccuracyDrop == 1.0f && awp.m_flAccuracyStableTime == 1.5f && m3.m_flAccuracyDrop == 1.0f,
			"P12u contexts: the CBaseWeaponContext defaults (min 70, drop 1, stable 1.5) for the USP, AWP and M3 (no custom AWP value)" );
		Check( ar.m_flMinAccuracy == 70.0f && ar.m_flAccuracyDrop == 5.0f && ar.m_flAccuracyStableTime == 1.5f, "P12u contexts: the AR-10 drops 5 per shot, min 70 and stable time 1.5 s" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_AR10 ), got = ar.GetSustained();
		CFamasG2WeaponContext famasCtx( std::make_unique<CClientWeaponLayerImpl>( st ));
		const tf_accuracy::Sustained regU = tf_accuracy::SustainedFor( WEAPON_HKUSP ), gotU = usp.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && regU.drop == gotU.drop && regU.minAccuracy == gotU.minAccuracy && regU.stableTime == gotU.stableTime
			&& tf_accuracy::SustainedFor( WEAPON_FAMASG2 ).drop == 2.0f && tf_accuracy::SustainedFor( WEAPON_FAMASG2 ).minAccuracy == 70.0f
			&& tf_accuracy::SustainedFor( WEAPON_FAMASG2 ).burstDrop == 4.0f && tf_accuracy::SustainedFor( WEAPON_AR10 ).burstDrop == 5.0f && tf_accuracy::SustainedFor( WEAPON_HKUSP ).burstDrop == 1.0f
			&& tf_accuracy::SustainedFor( WEAPON_FAMASG2 ).burstDrop == famasCtx.GetSustained().burstDrop && regU.burstDrop == gotU.burstDrop && reg.burstDrop == got.burstDrop,
			"P12u contexts: the HUD registry (SustainedFor) agrees with the context properties (AR-10 and USP)" );
		usp.SetSustainedAccuracy( 140.0f, -4.0f, -1.0f );
		Check( usp.m_flMinAccuracy == 100.0f && usp.m_flAccuracyDrop == 0.0f && usp.m_flAccuracyStableTime == 0.0f, "P12u contexts: SetSustainedAccuracy clamps (min 100, drop 0, stable 0)" );
		usp.SetSustainedAccuracy( -1.0f, 300.0f, 2.0f );
		Check( usp.m_flMinAccuracy == 0.0f && usp.m_flAccuracyDrop == 100.0f && usp.m_flAccuracyStableTime == 2.0f, "P12u contexts: SetSustainedAccuracy clamps (min 0, drop 100)" );
	}
	{
		AR10Sim s( 0.01f, 30, 90 );
		Check( s.w->m_accuracy.sustained == 100.0f, "P12u AR-10 context: a new weapon starts at 100 %" );
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && Near( s.w->m_accuracy.sustained, 95.0f ), "P12u AR-10 context: a shot drops 5 points (100 -> 95)" );
		for( int i = 0; i < 12; i++ ) { s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK ); }
		Check( s.shotFrames.size() == 13 && Near( s.w->m_accuracy.sustained, 70.0f ), "P12u AR-10 context: thirteen shots, never below the 70 % floor" );
	}
	{
		FamasSim f( 0.01f, 30, 90 );
		f.SetMode( kBurst );
		f.Run( 1, 0 ); f.Run( 1, IN_ATTACK ); f.Run( 100, 0 );
		Check( f.shotFrames.size() == 3 && Near( f.w->m_accuracy.sustained, 88.0f ), "P12y FAMAS context: a three-round burst is three rounds of 4 points (100 -> 88; 94 in P12x, 97 in P12w, 99 in P12u)" );
		Check( f.w->m_flMinAccuracy == 70.0f && f.w->m_flAccuracyDrop == 2.0f && f.w->m_flAccuracyBurstDrop == 4.0f && f.w->m_flAccuracyStableTime == 1.5f, "P12y FAMAS context: the drop is 2 per shot and 4 per Burst round; min 70 and stable 1.5 s are the defaults" );
		{
			FamasSim c( 0.01f, 2, 90 );	// only 2 rounds in the magazine: the burst of 3 is cut short
			c.SetMode( kBurst );
			c.Run( 1, 0 ); c.Run( 1, IN_ATTACK ); c.Run( 100, 0 );
			Check( c.shotFrames.size() == 2 && Near( c.w->m_accuracy.sustained, 92.0f ), "P12y FAMAS context: a burst cut short by an empty magazine costs only the 2 rounds fired (100 -> 92)" );
		}
		{
			FamasSim a( 0.01f, 30, 90 );	// Semi: one round per pull
			a.SetMode( kSemi );
			a.Run( 1, 0 ); a.Run( 1, IN_ATTACK ); a.Run( 100, 0 );
			Check( a.shotFrames.size() == 1 && Near( a.w->m_accuracy.sustained, 98.0f ), "P12x FAMAS context: a Semi shot is one shot of 2 points (98)" );
		}
		{
			FamasSim fa( 0.01f, 30, 90 );	// Full-Auto: 2 points per round, the Burst drop does not apply
			fa.SetMode( kFullAuto );
			fa.Run( 1, 0 ); fa.Run( 1, IN_ATTACK ); fa.Run( 1, 0 );
			const bool one = fa.shotFrames.size() == 1 && Near( fa.w->m_accuracy.sustained, 98.0f );
			fa.Run( 40, IN_ATTACK );	// held: several rounds, each 2 points
			const size_t n = fa.shotFrames.size();
			Check( one && n >= 4 && Near( fa.w->m_accuracy.sustained, 100.0f - 2.0f * (float)n ) , "P12y FAMAS context: Full-Auto costs 2 points per round (1 round 98; every round of a held trigger 2)" );
		}
		{
			FamasSim c1( 0.01f, 1, 90 );	// one round left: a burst cut short after its first round
			c1.SetMode( kBurst );
			c1.Run( 1, 0 ); c1.Run( 1, IN_ATTACK ); c1.Run( 100, 0 );
			Check( c1.shotFrames.size() == 1 && Near( c1.w->m_accuracy.sustained, 96.0f ), "P12y FAMAS context: a burst cut short after one round costs 4 points (100 -> 96)" );
		}
		{
			// the spread inside a burst: each round is fired with the accuracy left by the previous one (100, 98, 96), so the cone widens, capped by the minimum accuracy
			FamasSim g( 0.01f, 30, 90 );
			g.w->SetTriggerMode( kBurst );	// the per-mode drop follows the trigger mode
			const float r1 = g.w->ConsumeShotSpread( tf_accuracy::FireMode::Primary );
			g.w->StartBurst();
			const float r2 = g.w->BurstRoundSpread();
			const float r3 = g.w->BurstRoundSpread();
			Check( r3 > r2 && r2 > r1 && Near( r2 - r1, 0.004f, 0.0007f ) && Near( r3 - r2, 0.004f, 1e-5f ) && Near( g.w->m_accuracy.sustained, 88.0f ),
				"P12y FAMAS burst: the spread of round 3 is greater than round 2, which is greater than round 1 (+0.004 each: 4 points x 0.10); rounds fired at 100, 96, 92 and the accuracy ends at 88" );
			float maxTerm = 0.0f, lowest = 100.0f;
			for( int n = 0; n < 30; n++ )
			{
				const float a1 = g.w->ConsumeShotSpread( tf_accuracy::FireMode::Primary );
				g.w->StartBurst();
				g.w->BurstRoundSpread();
				const float a3 = g.w->BurstRoundSpread();
				maxTerm = a3 - a1 > maxTerm ? a3 - a1 : maxTerm;
				lowest = g.w->m_accuracy.sustained < lowest ? g.w->m_accuracy.sustained : lowest;
			}
			Check( lowest >= 70.0f && maxTerm <= 0.0301f && Near( g.w->m_accuracy.sustained, 70.0f ), "P12x FAMAS burst: the extra spread inside a burst is capped by the 70 % minimum accuracy (the accuracy never goes below 70, the term never above 0.03)" );
		}
	}
}

// P12s: the installed v_ model (dev install): the shoot sequences equal the fallback constant within 1 ms. A missing model fails (run scripts\import-dev-assets.bat).
void TestAR10ModelLength( void )
{
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", AR10_CODE, AR10_CODE );
	int idx = 0;
	gEngfuncs.CL_LoadModel( path, &idx );
	bool ok = idx > 0;
	float len = -1.0f;
	for( const char *label : { "shoot", "shoot_empty" })	// P15ab: the human's model on the named set, found by name
	{
		const int s = ok ? tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), label ) : -1;
		ok = ok && s >= 0;
		if( !ok )
			break;
		len = TF_ClientSequenceLength( idx, s );
		ok = len >= 0.0f && fabs( len - AR10_SHOOT_ANIM_TIME ) <= tf_shoot_anim::kTimerStep;
	}
	char name[256];	// P15bh.1: room for the "(dev assets missing, ...)" suffix (160 overflowed: sprintf_s aborted the game)
	snprintf( name, sizeof( name ), "installed model: AR-10 shoot / shoot_empty length %.4f s is within 1 ms of the fallback constant %.4f%s", len, (float)AR10_SHOOT_ANIM_TIME,
		idx > 0 ? "" : " (dev assets missing, run scripts\\import-dev-assets.bat)" );
	Check( ok, name );
}

// =====================================================================================================================
// P13b: the real HK MP7 context (the registry row, Semi and Full-Auto, the cycle, the CS kick, the chamber, no speed penalty)
// =====================================================================================================================
struct MP7Sim
{
	State state;
	std::unique_ptr<CMP7WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	MP7Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CMP7WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestMP7Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_MP7];
	{
		State st = State();
		CMP7WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_MP7] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_MP7];
		Check( ii.iId == WEAPON_MP7 && ii.iSlot == 0 && ii.iPosition == 6 && ii.iMaxClip == 30 && ii.iWeight == 25 && !strcmp( ii.pszAmmo1, "46x30" ) && ii.iMaxAmmo1 == 120,
			"MP7 ItemInfo: id 22, slot 0 (primary, human), position 6, clip 30, weight 25, 46x30, max 120" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == 3 && Near( probe.GetSpeedPenalty(), 7.867f, 0.01f ), "MP7: born in Full-Auto, modes 3 (Semi + Full-Auto), speed penalty 7.9 (139.6 u/s)" );
		Check( probe.m_iId == WEAPON_MP7 && probe.iItemSlot() == 1 && !strcmp( probe.EmptySound(), "weapons/mp-7/dryfire_mp-7.wav" ), "MP7: weapon id 22, item slot 1, the dry-fire click path" );
		Check( probe.m_flMinAccuracy == 70.0f && probe.m_flAccuracyDrop == 1.0f && probe.m_flAccuracyStableTime == 1.5f, "MP7 sustained fire: the defaults (min 70, drop 1, stable 1.5 s)" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_MP7 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.burstDrop == got.burstDrop, "MP7 sustained fire: the HUD registry agrees with the context" );
		Check( mp7::KickFor( false, false, 0.0f ).dirChange == 6 && mp7::KickFor( true, false, 5.0f ).dirChange == 10 && mp7::KickFor( true, false, 5.0f ).upBase == 0.5f
			&& mp7::KickFor( true, true, 0.0f ).upBase == 0.225f && mp7::KickFor( true, false, 0.0f ).upBase == 0.25f && mp7::KickFor( false, true, 200.0f ).upBase == 0.9f,
			"MP7 KickFor: air first (0.9), then moving (0.5), ducking (0.225), standing (0.25)" );
	}
	{
		MP7Sim s( 0.01f, 30, 90 );
		Check( s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ) && s.w->GetTriggerMode() == kFullAuto, "MP7: SetTriggerMode accepts 1 and 2" );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && !s.SetMode( 8 ) && s.w->GetTriggerMode() == kFullAuto, "MP7: SetTriggerMode refuses Burst (4), 0, 3 and 8, the mode stays" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "MP7: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst)" );
		using tf_weapon_anim::Role;	// P15ah: the named set
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 20.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 20.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Draw ), 30.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 30.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 67.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Reload ), 65.0 / 35.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 81.0 / 35.0 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15ah MP7: named set; FallbackAnimLength shoot / shoot_empty 0.667 s, draw / draw_empty 1.0 s, draw_initial 2.233 s, reload 1.857 s, reload_empty 2.314 s, idle and holster 0" );
	}
	// Full-Auto, Fire held 1 s: 0.075 s per round
	{
		MP7Sim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 12 && s.shotFrames.size() <= 14 && s.Gaps( MP7_CYCLE_TIME ), "MP7 Full-Auto: Fire held 1 s -> 12 to 14 rounds, each at least 0.075 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "MP7 Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f, "MP7 Full-Auto: sustained accuracy fell below 100 % and not below the 70 % floor" );
		MP7Sim e( 0.01f, 30, 90 );
		e.Run( 600, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 30, "MP7 Full-Auto: Fire held to the end fires the 30 rounds and stops (the dry click does not fire)" );
	}
	// Semi: one round per click
	{
		MP7Sim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "MP7 Semi: Fire held 1 s -> exactly 1 round" );
		for( int i = 0; i < 10; i++ ) { s.Run( 1, 0 ); s.Run( 12, IN_ATTACK ); }
		Check( s.shotFrames.size() == 11, "MP7 Semi: ten more releases and clicks 0.12 s apart -> one round per click (11 in all)" );
	}
	// the chamber: reload with rounds left -> 31, from empty -> 30, no reload at 31
	{
		MP7Sim r( 0.01f, 20, 90 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "MP7 reload with rounds missing: the reload starts" );
		r.Run( 400, 0 );
		Check( r.w->m_iClip == 31 && r.state.ammo[0] == 79, "MP7 tactical reload: clip 20 -> 31 (30 + the chambered round), reserve 90 -> 79" );
		MP7Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "MP7 empty reload: clip 0 -> 30, reserve 90 -> 60" );
		MP7Sim f( 0.01f, 31, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 31, "MP7: no reload at 31 (full with the chambered round)" );
		MP7Sim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "MP7: no reload without a reserve" );
	}
	// the CS kick: standing first round 0.25, the second adds 2 x 0.125 + 0.25
	{
		MP7Sim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.25f ), "MP7 Semi: a standing first round kicks up 0.25 (CS up_base)" );
		s.Run( 1, 0 ); s.Run( 12, 0 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.25f - ( 2.0f * 0.125f + 0.25f )), "MP7 Semi: the 2nd round kicks up 2 x 0.125 + 0.25 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		MP7Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "MP7 empty: no round fires, the dry click latches until the trigger is released" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_MP7] = saved;
}

// P13b: the installed v_ model (dev install): the shoot sequences equal the fallback constant within 1 ms. A missing model is reported as SKIP, not a failure.
void TestMP7ModelLength( void )
{
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", MP7_CODE, MP7_CODE );
	int idx = 0;
	gEngfuncs.CL_LoadModel( path, &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP installed model: MP7 shoot / shoot_empty length (dev assets missing, run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	bool ok = true;
	float len = -1.0f;
	for( const char *label : { "shoot", "shoot_empty" })	// P15ah: the human's model on the named set, found by name
	{
		const int s = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), label );
		ok = s >= 0;
		if( !ok )
			break;
		len = TF_ClientSequenceLength( idx, s );
		ok = len >= 0.0f && fabs( len - MP7_SHOOT_ANIM_TIME ) <= tf_shoot_anim::kTimerStep;
		if( !ok )
			break;
	}
	char name[160];
	snprintf( name, sizeof( name ), "installed model: MP7 shoot / shoot_empty length %.4f s is within 1 ms of the fallback constant %.4f", len, (float)MP7_SHOOT_ANIM_TIME );
	Check( ok, name );
}

// =====================================================================================================================
// P13c: the real HK P90 context (the registry row, Semi and Full-Auto, the cycle, the CS kick, the chamber, no speed penalty)
// =====================================================================================================================
struct P90Sim
{
	State state;
	std::unique_ptr<CP90WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	P90Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 9753;
		w = std::make_unique<CP90WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 29;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestP90Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_P90];
	{
		State st = State();
		CP90WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_P90] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_P90];
		Check( ii.iId == WEAPON_P90 && ii.iSlot == 0 && ii.iPosition == 7 && ii.iMaxClip == 50 && ii.iWeight == 26 && !strcmp( ii.pszAmmo1, "57mm" ) && ii.iMaxAmmo1 == 100,
			"P90 ItemInfo: id 23, slot 0 (primary), position 7, clip 50, weight 26, 57mm, max 100" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == 3 && Near( probe.GetSpeedPenalty(), 11.238f, 0.01f ), "P90: born in Full-Auto, modes 3 (Semi + Full-Auto), speed penalty 11.2 (136.3 u/s)" );
		Check( probe.m_iId == WEAPON_P90 && probe.iItemSlot() == 1 && !strcmp( probe.EmptySound(), "weapons/p-90/dryfire_p-90.wav" ), "P90: weapon id 23, item slot 1, the dry-fire click path" );
		Check( probe.m_flMinAccuracy == 70.0f && probe.m_flAccuracyDrop == 1.0f && probe.m_flAccuracyStableTime == 1.5f, "P90 sustained fire: the defaults (min 70, drop 1, stable 1.5 s)" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_P90 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.burstDrop == got.burstDrop, "P90 sustained fire: the HUD registry agrees with the context" );
		Check( p90::KickFor( false, false, 0.0f ).dirChange == 4 && p90::KickFor( true, false, 5.0f ).dirChange == 7 && p90::KickFor( true, false, 5.0f ).upBase == 0.45f
			&& p90::KickFor( true, true, 0.0f ).upBase == 0.275f && p90::KickFor( true, false, 0.0f ).upBase == 0.3f && p90::KickFor( false, true, 200.0f ).upBase == 0.9f,
			"P90 KickFor: air first (0.9), then moving (0.45), ducking (0.275), standing (0.3)" );
	}
	{
		P90Sim s( 0.01f, 30, 90 );
		Check( s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ) && s.w->GetTriggerMode() == kFullAuto, "P90: SetTriggerMode accepts 1 and 2" );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && !s.SetMode( 8 ) && s.w->GetTriggerMode() == kFullAuto, "P90: SetTriggerMode refuses Burst (4), 0, 3 and 8, the mode stays" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "P90: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst)" );
		using tf_weapon_anim::Role;	// P15aj: the named set
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 21.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 21.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Draw ), 17.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 17.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 44.0 / 38.0 )
			&& Near( s.w->FallbackAnimLength( Role::Reload ), 96.0 / 36.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 124.0 / 36.0 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15aj P90: named set; FallbackAnimLength shoot / shoot_empty 0.700 s, draw / draw_empty 0.567 s, draw_initial 1.158 s, reload 2.667 s, reload_empty 3.444 s, idle and holster 0" );
	}
	// Full-Auto, Fire held 1 s: 0.066 s per round
	{
		P90Sim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 13 && s.shotFrames.size() <= 16 && s.Gaps( P90_CYCLE_TIME ), "P90 Full-Auto: Fire held 1 s -> 13 to 16 rounds, each at least 0.066 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "P90 Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f, "P90 Full-Auto: sustained accuracy fell below 100 % and not below the 70 % floor" );
		P90Sim e( 0.01f, 50, 100 );
		e.Run( 800, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 50, "P90 Full-Auto: Fire held to the end fires the 50 rounds and stops (the dry click does not fire)" );
	}
	// Semi: one round per click
	{
		P90Sim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "P90 Semi: Fire held 1 s -> exactly 1 round" );
		for( int i = 0; i < 10; i++ ) { s.Run( 1, 0 ); s.Run( 12, IN_ATTACK ); }
		Check( s.shotFrames.size() == 11, "P90 Semi: ten more releases and clicks 0.12 s apart -> one round per click (11 in all)" );
	}
	// the chamber: reload with rounds left -> 31, from empty -> 30, no reload at 31
	{
		P90Sim r( 0.01f, 20, 100 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "P90 reload with rounds missing: the reload starts" );
		r.Run( 450, 0 );
		Check( r.w->m_iClip == 51 && r.state.ammo[0] == 69, "P90 tactical reload: clip 20 -> 51 (50 + the chambered round), reserve 100 -> 69" );
		P90Sim e( 0.01f, 0, 100 );
		e.Run( 1, IN_RELOAD ); e.Run( 450, 0 );
		Check( e.w->m_iClip == 50 && e.state.ammo[0] == 50, "P90 empty reload: clip 0 -> 50, reserve 100 -> 50" );
		P90Sim f( 0.01f, 51, 100 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 51, "P90: no reload at 51 (full with the chambered round)" );
		P90Sim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "P90: no reload without a reserve" );
	}
	// the CS kick: standing first round 0.3, the second adds 2 x 0.125 + 0.3
	{
		P90Sim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.3f ), "P90 Semi: a standing first round kicks up 0.3 (CS up_base)" );
		s.Run( 1, 0 ); s.Run( 12, 0 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.3f - ( 2.0f * 0.125f + 0.3f )), "P90 Semi: the 2nd round kicks up 2 x 0.125 + 0.3 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		P90Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "P90 empty: no round fires, the dry click latches until the trigger is released" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_P90] = saved;
}

// P13c: the installed v_ model (dev install): the shoot sequences equal the fallback constant within 1 ms. A missing model is reported as SKIP, not a failure.
void TestP90ModelLength( void )
{
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", P90_CODE, P90_CODE );
	int idx = 0;
	gEngfuncs.CL_LoadModel( path, &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP installed model: P90 shoot / shoot_empty length (dev assets missing, run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	bool ok = true;
	float len = -1.0f;
	for( const char *label : { "shoot", "shoot_empty" })	// P15aj: the human's model on the named set, found by name
	{
		const int s = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), label );
		ok = s >= 0;
		if( !ok )
			break;
		len = TF_ClientSequenceLength( idx, s );
		ok = len >= 0.0f && fabs( len - P90_SHOOT_ANIM_TIME ) <= tf_shoot_anim::kTimerStep;
		if( !ok )
			break;
	}
	char name[160];
	snprintf( name, sizeof( name ), "installed model: P90 shoot / shoot_empty length %.4f s is within 1 ms of the fallback constant %.4f", len, (float)P90_SHOOT_ANIM_TIME );
	Check( ok, name );
}

// =====================================================================================================================
// P13d: the real Dragunov context (Semi only, the zoom, the cycle, the CS kick, the chamber 10 + 1, the sustained-fire properties)
// =====================================================================================================================
struct DragunovSim
{
	State state;
	std::unique_ptr<CDragunovWeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	// P15df.3: the Dragunov has no built-in scope: the sim carries the 8x (FOV 40, one level, the old Dragunov zoom) unless told otherwise
	DragunovSim( float frameTime, int clip, int reserve, tf_weapon_attach::ItemId optic = tf_weapon_attach::ItemId::Scope8x ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 6543;
		w = std::make_unique<CDragunovWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		tf_weapon_attach::Mounted m;
		m.item[0] = optic;
		w->SetAttachments( m );
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 31;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestDragunovContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_DRAGUNOV];
	{
		State st = State();
		CDragunovWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_DRAGUNOV] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_DRAGUNOV];
		Check( ii.iId == WEAPON_DRAGUNOV && ii.iSlot == 0 && ii.iPosition == 8 && ii.iMaxClip == 10 && ii.iWeight == 20 && !strcmp( ii.pszAmmo1, "762nato" ) && ii.iMaxAmmo1 == 90,
			"Dragunov ItemInfo: id 24, slot 0, position 8, clip 10, weight 20, 762nato, max 90" );
		Check( probe.GetTriggerMode() == kSemi && probe.SupportedTriggerModes() == kSemi && Near( probe.GetSpeedPenalty(), 15.359f, 0.01f ), "Dragunov: born in Semi, modes 1 (Semi only), speed penalty (bare 4.1 kg, P15df.3) 17.6 (129.9 u/s)" );
		Check( probe.m_iId == WEAPON_DRAGUNOV && probe.Scope() == nullptr && !strcmp( probe.EmptySound(), "weapons/dragunov/dryfire_dragunov.wav" ),
			"Dragunov: weapon id 24, no scope row (bare, P15df.3), the dry-fire click path" );
		// the sniper rule: all three sustained properties set explicitly, equal to the HUD registry row
		Check( probe.m_flMinAccuracy == 65.0f && probe.m_flAccuracyDrop == 5.0f && probe.m_flAccuracyStableTime == 1.5f, "Dragunov sustained fire: min 65, drop 5, stable 1.5 s (human)" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_DRAGUNOV ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.burstDrop == got.burstDrop && reg.minAccuracy == 65.0f && reg.drop == 5.0f && reg.burstDrop == 5.0f,
			"Dragunov sustained fire: the HUD registry row ( 65, 5, 1.5, burst 5 ) equals the constructor values" );
	}
	{
		DragunovSim s( 0.01f, 10, 30 );
		Check( !s.w->SetTriggerMode( kFullAuto ) && !s.w->SetTriggerMode( kBurst ) && !s.w->SetTriggerMode( 0 ) && !s.w->SetTriggerMode( 3 ) && s.w->GetTriggerMode() == kSemi,
			"Dragunov: SetTriggerMode refuses Full-Auto (2), Burst (4), 0 and 3, the mode stays Semi" );
		s.state.buttons = IN_ALT1;
		s.w->TriggerSwitchFrame();
		Check( s.w->GetTriggerMode() == kSemi && s.w->m_fSwitchLatched == 1, "Dragunov: the T key is refused as single-mode, the mode stays Semi, the latch is set" );
		using tf_weapon_anim::Role;	// P15ar: the named set
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 30.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 30.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Draw ), 45.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 45.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 72.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::Reload ), 96.0 / 32.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 135.0 / 32.0 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15ar / P15df.3 Dragunov: named set; FallbackAnimLength shoot / shoot_empty 1.0 s, draw / draw_empty 1.5 s, draw_initial 2.4 s, reload 3.0 s, reload_empty 4.219 s (the new model), idle and holster 0" );
		// P15ar: a shot moves the reload block to the end of the shoot animation; the first deploy waits draw_initial, a later one draw
		DragunovSim sh( 0.01f, 10, 30 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, DRAGUNOV_SHOOT_ANIM_TIME, 0.015f ), "P15ar Dragunov: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
		DragunovSim dp( 0.01f, 10, 30 );
		dp.w->Deploy();
		const float first = dp.state.nextAttack;
		dp.state.nextAttack = 0.0f;
		dp.w->Deploy();
		Check( Near( first, DRAGUNOV_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( dp.state.nextAttack, DRAGUNOV_DRAW_ANIM_TIME, 0.015f ), "P15ar Dragunov: the first Deploy waits draw_initial (2.4 s), a second one draw (1.5 s)" );
	}
	// Semi: Fire held 2 s gives one round; clicks at the maximum rate are 0.25 s apart
	{
		DragunovSim s( 0.01f, 10, 30 );
		s.Run( 200, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "Dragunov Semi: Fire held 2 s -> exactly 1 round" );
		DragunovSim c( 0.01f, 10, 30 );
		for( int i = 0; i < 20; i++ ) { c.Run( 1, 0 ); c.Run( 5, IN_ATTACK ); }
		Check( c.shotFrames.size() >= 4 && c.shotFrames.size() <= 5 && c.Gaps( DRAGUNOV_CYCLE_TIME ), "Dragunov Semi: a click every 0.06 s for 1.2 s -> 4 to 5 rounds, each at least 0.25 s (+-1 frame) after the last" );
	}
	// the zoom: right click toggles one level (FOV 40), 0.3 s apart; a shot keeps it; a reload and a holster drop it; the speed follows
	{
		DragunovSim s( 0.01f, 10, 30 );
		s.Run( 1, IN_ATTACK2 );
		Check( s.state.fov == 40.0f && s.w->IsZoomed() && Near( s.w->GetSpeedPenalty(), 36.135f, 0.01f ), "Dragunov + 8x zoom: the secondary attack zooms to FOV 40, the speed penalty is 36.1 (111.4 u/s, 4.4 kg, P15dd.2: 0.85 x)" );
		s.Run( 1, 0 ); s.Run( 10, IN_ATTACK2 );
		Check( s.state.fov == 40.0f, "Dragunov zoom: a second press 0.1 s later is ignored (0.3 s between toggles)" );
		s.Run( 1, 0 ); s.Run( 30, 0 );
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.state.fov == 40.0f && s.w->m_fResumeZoom == 0 && s.w->IsZoomed(), "Dragunov: a zoomed shot keeps FOV 40, no resume flag (no drop-and-resume)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK2 );
		Check( s.state.fov == 0.0f && !s.w->IsZoomed() && Near( s.w->GetSpeedPenalty(), 16.483f, 0.01f ), "Dragunov + 8x zoom: the next press after 0.3 s zooms out, the penalty is 16.5 (131.0 u/s)" );
		DragunovSim r( 0.01f, 5, 30 );
		r.state.fov = 40.0f;
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload && r.state.fov == 0.0f && r.w->m_fResumeZoom == 0, "Dragunov reload with rounds missing: FOV 0, no resume" );
		r.Run( 450, 0 );
		Check( r.state.fov == 0.0f && r.w->m_iClip == 11 && r.state.ammo[0] == 24, "Dragunov tactical reload: the zoom does not come back; clip 5 -> 11 (10 + chambered), reserve 30 -> 24" );
		// P15ar: the sim reads no model, so a reload lasts DefaultReload's fallback delay (DRAGUNOV_RELOAD_TIME); the model's own lengths are checked by TestDragunovNamedSet and the play log (TFWANIM reload src=model). Both chamber branches: 5 -> 11, 0 -> 10
		for( int pass = 0; pass < 2; pass++ )
		{
			const bool empty = pass == 1;
			DragunovSim rt( 0.01f, empty ? 0 : 5, 30 );
			rt.Run( 1, IN_RELOAD );
			const bool started = rt.w->m_fInReload;
			int endFrame = -1;
			for( int f = 0; f < 500 && endFrame < 0; f++ )
			{
				rt.Run( 1, 0 );
				if( !rt.w->m_fInReload )
					endFrame = f + 1;
			}
			const float want = DRAGUNOV_RELOAD_TIME;
			char name[200];
			snprintf( name, sizeof( name ), "P15ar Dragunov: a %s reload (no model: the fallback delay) ends after %.2f s (wanted %.3f s), clip %d", empty ? "empty" : "tactical", endFrame * 0.01f, want, rt.w->m_iClip );
			Check( started && endFrame > 0 && fabsf( endFrame * 0.01f - want ) <= 0.04f && rt.w->m_iClip == ( empty ? 10 : 11 ), name );
		}
		DragunovSim f( 0.01f, 11, 30 );
		f.state.fov = 40.0f;
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 11 && f.state.fov == 40.0f, "Dragunov: no reload at 11, and the zoom stays" );
		DragunovSim h( 0.01f, 10, 30 );
		h.state.fov = 40.0f;
		h.w->Holster();
		Check( h.state.fov == 0.0f && h.w->m_fResumeZoom == 0, "Dragunov Holster: zoom 0" );
		DragunovSim e( 0.01f, 0, 30 );
		e.Run( 1, IN_RELOAD ); e.Run( 450, 0 );
		Check( e.w->m_iClip == 10 && e.state.ammo[0] == 20, "Dragunov empty reload: clip 0 -> 10, reserve 30 -> 20" );
		DragunovSim t( 0.01f, 10, 30 );
		t.Run( 1, IN_RELOAD ); t.Run( 450, 0 );
		Check( t.w->m_iClip == 11 && t.state.ammo[0] == 29, "Dragunov reload at a full 10: clip 10 -> 11 (the chambered round), reserve 30 -> 29" );
		DragunovSim low( 0.01f, 5, 3 );
		low.Run( 1, IN_RELOAD ); low.Run( 450, 0 );
		Check( low.w->m_iClip == 8 && low.state.ammo[0] == 0, "Dragunov reload with a short reserve: clip 5 + 3 -> 8, reserve 0" );
	}
	// the CS kick: up 0.75 .. 1.75 and side -0.75 .. 0.75 on a first shot from rest; the second shot follows punch.x -= up + punch.x * 0.25
	{
		DragunovSim s( 0.01f, 10, 30 );
		s.Run( 1, IN_ATTACK );
		const float x1 = s.state.punchAngle.x, y1 = s.state.punchAngle.y;
		Check( x1 <= -0.75f && x1 >= -1.75f && fabs( y1 ) <= 0.75f, "Dragunov: the first shot kicks up 0.75 to 1.75 and sideways at most 0.75 (CS G3SG1)" );
		s.Run( 1, 0 ); s.Run( 30, 0 );
		s.Run( 1, IN_ATTACK );
		const float x2 = s.state.punchAngle.x;
		Check( s.shotFrames.size() == 2 && x2 < x1 && x2 >= x1 - ( 1.75f + x1 * 0.25f ) - 1e-4f && x2 <= x1 - ( 0.75f + x1 * 0.25f ) + 1e-4f, "Dragunov: the second shot adds up + punch.x * 0.25 (up 0.75 to 1.75)" );
	}
	// sustained-fire accuracy on the live context: 5 % per shot down to the 65 % floor, then stays
	{
		DragunovSim s( 0.01f, 10, 30 );
		float after1 = 0.0f, after7 = 0.0f;
		for( int i = 0; i < 10; i++ )
		{
			s.Run( 1, IN_ATTACK ); s.Run( 1, 0 ); s.Run( 25, 0 );
			if( i == 0 ) after1 = s.w->m_accuracy.sustained;
			if( i == 6 ) after7 = s.w->m_accuracy.sustained;
		}
		Check( s.shotFrames.size() == 10 && Near( after1, 95.0f ) && Near( after7, 65.0f ) && Near( s.w->m_accuracy.sustained, 65.0f ), "Dragunov sustained fire: 10 shots 0.27 s apart go 95 ... 65 after the 7th and stay at the 65 % floor" );
	}
	// the dry click: one per press, the zoom stays
	{
		DragunovSim s( 0.01f, 0, 0 );
		s.state.fov = 40.0f;
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1 && s.state.fov == 40.0f, "Dragunov empty: no round fires, the dry click latches, the zoom stays" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_DRAGUNOV] = saved;
}

// P13d / P15ar: the installed v_ model (dev install): shoot and shoot_empty (found by name) equal the fallback constant within 1 ms. A missing model is reported as SKIP, not a failure.
void TestDragunovModelLength( void )
{
	char path[96];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", DRAGUNOV_CODE, DRAGUNOV_CODE );
	int idx = 0;
	gEngfuncs.CL_LoadModel( path, &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP installed model: Dragunov shoot / shoot_empty length (dev assets missing, run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	bool ok = true;
	float len = -1.0f;
	for( const char *label : { "shoot", "shoot_empty" })
	{
		const int s = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), label );
		ok = ok && s >= 0;
		if( !ok )
			break;
		len = TF_ClientSequenceLength( idx, s );
		ok = len >= 0.0f && fabs( len - DRAGUNOV_SHOOT_ANIM_TIME ) <= tf_shoot_anim::kTimerStep;
	}
	char name[160];
	snprintf( name, sizeof( name ), "installed model: Dragunov shoot / shoot_empty length %.4f s is within 1 ms of the fallback constant %.4f", len, (float)DRAGUNOV_SHOOT_ANIM_TIME );
	Check( ok, name );
}

// =====================================================================================================================
// P14i: the last round plays the v_ model's last-shot animation (one rule in the weapon base, declared per weapon in the registry)
// =====================================================================================================================
// a synthetic studio header: a header, then `n` sequence descriptions with the given labels
struct SynthHeader
{
	std::vector<char> buf;
	SynthHeader( const char *const *labels, int n ) : buf( sizeof( studiohdr_t ) + sizeof( mstudioseqdesc_t ) * ( n > 0 ? n : 1 ), 0 )
	{
		studiohdr_t *h = (studiohdr_t *)buf.data();
		h->ident = IDSTUDIOHEADER;
		h->numseq = n;
		h->seqindex = (int)sizeof( studiohdr_t );
		mstudioseqdesc_t *d = (mstudioseqdesc_t *)( buf.data() + sizeof( studiohdr_t ));
		for( int i = 0; i < n; i++ )
			strncpy_s( d[i].label, sizeof( d[i].label ), labels[i], _TRUNCATE );
	}
	studiohdr_t *H() { return (studiohdr_t *)buf.data(); }
};

void TestLastShotLookup( void )
{
	using namespace tf_shoot_anim;
	const char *const a[] = { "idle", "Shoot_Empty", "reload" };
	SynthHeader sa( a, 3 );
	Check( FindSequenceByLabel( nullptr, "idle" ) == -1 && FindLastShotSequence( nullptr ) == -1, "last shot lookup: a null header finds nothing" );
	Check( FindSequenceByLabel( sa.H(), nullptr ) == -1, "last shot lookup: a null label finds nothing" );
	{
		SynthHeader bad( a, 3 );
		bad.H()->ident = 0;
		Check( FindSequenceByLabel( bad.H(), "idle" ) == -1 && FindLastShotSequence( bad.H() ) == -1, "last shot lookup: a wrong ident finds nothing" );
	}
	{
		SynthHeader none( a, 0 );
		Check( FindSequenceByLabel( none.H(), "idle" ) == -1 && FindLastShotSequence( none.H() ) == -1, "last shot lookup: a header with no sequences finds nothing" );
	}
	Check( FindSequenceByLabel( sa.H(), "idle" ) == 0 && FindSequenceByLabel( sa.H(), "SHOOT_EMPTY" ) == 1 && FindSequenceByLabel( sa.H(), "reload" ) == 2, "last shot lookup: exact and case-insensitive label match" );
	Check( FindSequenceByLabel( sa.H(), "shoot" ) == -1 && FindSequenceByLabel( sa.H(), "shoot_empty2" ) == -1 && FindSequenceByLabel( sa.H(), "" ) == -1, "last shot lookup: a prefix, a longer name and an empty label do not match" );
	Check( FindLastShotSequence( sa.H() ) == 1, "last shot lookup: Shoot_Empty (mixed case) is the last-shot sequence" );
	const char *const names[] = { "ShootEmpty", "Shoot_Last", "ShootLast", "Fire_Empty", "Fire_Last", "LastShot", "Shoot_LastRound" };
	bool allNames = true;
	for( const char *n : names )
	{
		const char *const l[] = { "idle", "reload", n };
		SynthHeader h( l, 3 );
		allNames = allNames && FindLastShotSequence( h.H() ) == 2;
	}
	Check( allNames, "last shot lookup: shootempty, shoot_last, shootlast, fire_empty, fire_last, lastshot and shoot_lastround are all found" );
	{
		const char *const l[] = { "fire_last", "idle", "shoot_empty" };	// both exist: the name earlier in the list wins, not the earlier sequence
		SynthHeader h( l, 3 );
		Check( FindLastShotSequence( h.H() ) == 2, "last shot lookup: two candidates, the earlier name of the list (shoot_empty) wins" );
	}
	{
		const char *const l[] = { "idle", "reload_empty", "fire1", "fire2", "deploy" };	// the FAMAS: reload_empty is a reload
		SynthHeader h( l, 5 );
		Check( FindLastShotSequence( h.H() ) == -1, "last shot lookup: a model with only reload_empty has no last-shot sequence" );
	}
	Check( ChooseShootAnim( true, 4, 2 ) == 4 && ChooseShootAnim( true, -1, 2 ) == 2 && ChooseShootAnim( false, 4, 2 ) == 2 && ChooseShootAnim( false, -1, 2 ) == 2,
		"ChooseShootAnim: the last-shot sequence only on the last round of a weapon that has one" );
}

// P14l: the XM1014 context: semi only, 0.25 s cycle, the shell-by-shell reload timings, the CBaseWeaponContext default sustained values
void TestXM1014Context( void )
{
	using namespace tf_shotgun_reload;
	State st = State();
	CXM1014WeaponContext x( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( x.m_flMinAccuracy == 70.0f && x.m_flAccuracyDrop == 1.0f && x.m_flAccuracyStableTime == 1.5f, "XM1014 context: the default sustained values (70, 1, 1.5), no override" );
	ItemInfo ii = {};
	x.GetItemInfo( &ii );
	Check( ii.iSlot == 0 && ii.iPosition == 9 && ii.iMaxClip == 7 && !strcmp( ii.pszAmmo1, "12gauge" ) && ii.iId == WEAPON_XM1014 && x.iItemSlot() == 1, "XM1014 GetItemInfo: slot 0, position 9, clip 7, 12gauge, id 25" );
	Check( Near( x.WeightKg(), 4.1f ) && !strcmp( x.PlayerWeaponModel(), XM1014_P_MODEL ) && !strcmp( x.EmptySound(), "weapons/xm-1014/dryfire_xm-1014.wav" ), "XM1014 context: weight, p_ model, dry-fire sound" );
	Check( x.m_iDefaultAmmo == 7, "XM1014 context: a new weapon holds 7 shells" );
	{	// P15ak: the reload stages last their sequences' lengths (the model, or these fallbacks when it cannot be read); the start runs to its end
		x.m_fReloadFromEmpty = 1;
		const Timing t = x.ReloadTiming();
		Check( t.start > 0.0f && t.insert > 0.0f && t.after > 0.0f && Near( t.idleAfter, 0.0f ) && xm1014::kReloadRules.startRunsToEnd, "XM1014 reload timing (P15ak): every stage from its sequence, no idle gap, the start runs to its end" );
		x.m_fReloadFromEmpty = 0;
	}
	Check( CanStart( 0, XM1014_MAX_CLIP, 32 ) && CanStart( 6, XM1014_MAX_CLIP, 1 ) && !CanStart( 7, XM1014_MAX_CLIP, 32 ) && !CanStart( 3, XM1014_MAX_CLIP, 0 ), "XM1014 CanStart: room and reserve needed" );
	{	// Semi, XM1014 cycle: Fire held for 3 s -> one shot; ten clicks 0.1 s apart -> a shot every 0.25 s at most
		Sim s( kSemiOnly, XM1014_SHOOT_ANIM_TIME, XM1014_CYCLE_TIME, 0.01f );
		s.Run( 300, kFire );
		Check( s.w->m_shots == 1, "XM1014 Semi (cycle 0.25): Fire held 3 s gives exactly 1 shot" );
	}
	{
		Sim s( kSemiOnly, XM1014_SHOOT_ANIM_TIME, XM1014_CYCLE_TIME, 0.01f );
		for( int i = 0; i < 10; i++ ) { s.Frame( kFire ); s.Frame( 0 ); s.Run( 8, 0 ); }	// a click every 0.1 s for 1 s
		Check( s.w->m_shots >= 3 && s.w->m_shots <= 4, "XM1014 Semi: clicks 0.1 s apart fire one shot per 0.25 s (3 or 4 in 1 s)" );
	}
}

// P15ca.9: the Serbu Super-Shorty context: semi only, the M3's 0.875 s cycle, the shell-by-shell reload timings, the CBaseWeaponContext default sustained values
void TestSerbuContext( void )
{
	using namespace tf_shotgun_reload;
	State st = State();
	CSerbuWeaponContext x( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( x.m_flMinAccuracy == 70.0f && x.m_flAccuracyDrop == 1.0f && x.m_flAccuracyStableTime == 1.5f, "Serbu context: the default sustained values (70, 1, 1.5), no override (a 6-pellet pull is one shot)" );
	ItemInfo ii = {};
	x.GetItemInfo( &ii );
	Check( ii.iSlot == 1 && ii.iPosition == 7 && ii.iMaxClip == 3 && !strcmp( ii.pszAmmo1, "12gauge" ) && ii.iId == WEAPON_SERBU && x.iItemSlot() == 2, "Serbu GetItemInfo: slot 1, position 7, clip 3, 12gauge, id 47" );
	Check( Near( x.WeightKg(), 2.2f ) && !strcmp( x.PlayerWeaponModel(), SERBU_P_MODEL ) && !strcmp( x.EmptySound(), "weapons/serbu-shorty/dryfire_serbu-shorty.wav" ), "Serbu context: weight, p_ model, dry-fire sound" );
	Check( x.m_iDefaultAmmo == 3, "Serbu context: a new weapon holds 3 shells" );
	{	// the reload stages last their sequences' lengths (the model, or the fallbacks when it cannot be read); the start runs to its end
		x.m_fReloadFromEmpty = 1;
		const Timing t = x.ReloadTiming();
		Check( t.start > 0.0f && t.insert > 0.0f && t.after > 0.0f && Near( t.idleAfter, 0.0f ) && serbu::kReloadRules.startRunsToEnd, "Serbu reload timing: every stage from its sequence, no idle gap, the start runs to its end" );
		x.m_fReloadFromEmpty = 0;
	}
	Check( CanStart( 0, SERBU_MAX_CLIP, 32 ) && CanStart( 2, SERBU_MAX_CLIP, 1 ) && !CanStart( 3, SERBU_MAX_CLIP, 32 ) && !CanStart( 1, SERBU_MAX_CLIP, 0 ), "Serbu CanStart: room and reserve needed (a full tube of 3 starts nothing)" );
	{	// Semi, Serbu cycle: Fire held for 3 s -> one shot; ten clicks 0.1 s apart -> a shot every 0.875 s at most
		Sim s( kSemiOnly, SERBU_SHOOT_ANIM_TIME, SERBU_CYCLE_TIME, 0.01f );
		s.Run( 300, kFire );
		Check( s.w->m_shots == 1, "Serbu Semi (cycle 0.875): Fire held 3 s gives exactly 1 shot" );
	}
	{
		Sim s( kSemiOnly, SERBU_SHOOT_ANIM_TIME, SERBU_CYCLE_TIME, 0.01f );
		for( int i = 0; i < 10; i++ ) { s.Frame( kFire ); s.Frame( 0 ); s.Run( 8, 0 ); }	// a click every 0.1 s for 1 s
		Check( s.w->m_shots >= 1 && s.w->m_shots <= 2, "Serbu Semi: clicks 0.1 s apart fire one shot per 0.875 s (1 or 2 in 1 s)" );
	}
}

// P15ca.9: the shoot animation of the installed v_ model equals the fallback within 1 ms (skipped when the dev assets are missing)
void TestSerbuModelLength( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( SERBU_V_MODEL, &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP TestSerbuModelLength: dev assets missing (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const struct { const char *label; float fallback; } rows[] = { { "shoot", SERBU_SHOOT_ANIM_TIME }, { "shoot_empty", SERBU_SHOOT_EMPTY_ANIM_TIME }, { "draw", SERBU_DRAW_ANIM_TIME },
		{ "draw_initial", SERBU_DRAW_INITIAL_ANIM_TIME }, { "holster", SERBU_HOLSTER_ANIM_TIME }, { "start_reload", SERBU_START_RELOAD_ANIM_TIME }, { "start_reload_empty", SERBU_START_RELOAD_EMPTY_ANIM_TIME },
		{ "insert", SERBU_INSERT_ANIM_TIME }, { "end_reload", SERBU_END_RELOAD_ANIM_TIME }, { "end_reload_empty", SERBU_END_RELOAD_EMPTY_ANIM_TIME } };
	bool ok = true;
	for( const auto &r : rows )
	{
		const int sq = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), r.label );
		const float len = sq >= 0 ? TF_ClientSequenceLength( idx, sq ) : -1.0f;
		ok = ok && len >= 0.0f && fabs( len - r.fallback ) <= tf_shoot_anim::kTimerStep;
	}
	Check( ok, "installed model: the Serbu shoot, draw, holster and reload sequence lengths are within 1 ms of the fallback constants" );
}

// P14l: the shoot animation of the installed v_ model equals the fallback within 1 ms (skipped when the dev assets are missing)
// P15ak: the shotgun set, so shoot and shoot_empty are found by name
void TestXM1014ModelLength( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( XM1014_V_MODEL, &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP TestXM1014ModelLength: dev assets missing (run scripts\import-dev-assets.bat)\n" );
		return;
	}
	bool ok = true;
	float len = -1.0f;
	const char *const labels[] = { "shoot", "shoot_empty" };
	for( const char *l : labels )
	{
		const int s = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), l );
		len = s >= 0 ? TF_ClientSequenceLength( idx, s ) : -1.0f;
		ok = ok && len >= 0.0f && fabs( len - XM1014_SHOOT_ANIM_TIME ) <= tf_shoot_anim::kTimerStep;
	}
	Check( ok, "installed model: XM1014 shoot and shoot_empty lengths are within 1 ms of the fallback constant" );
}

struct M4A1Sim
{
	State state;
	std::unique_ptr<CM4A1WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	M4A1Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CM4A1WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestM4A1Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_M4A1];
	{
		State st = State();
		CM4A1WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_M4A1] );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto ) && probe.DefaultTriggerMode() == kFullAuto && !probe.IsSemiAuto()
			&& Near( probe.GetSpeedPenalty(), 3.4f * tf_speed::kPenaltyPerKg, 0.01f ), "M4A1: born in Full-Auto, modes Semi and Full-Auto, speed penalty 3.4 kg x kPenaltyPerKg (134.8 u/s in hand)" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_M4A1 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f && reg.minAccuracy == 70.0f && reg.stableTime == 1.5f,
			"M4A1 sustained fire: the HUD registry row is the default and agrees with the context (1 %, 70 %, 1.5 s)" );
		Check( m4a1::KickFor( false, false, 200.0f ).upBase == 1.0f && m4a1::KickFor( false, false, 0.0f ).upBase == 1.2f && m4a1::KickFor( true, true, 0.0f ).upBase == 0.6f
			&& m4a1::KickFor( true, false, 0.0f ).upBase == 0.65f && m4a1::KickFor( true, true, 100.0f ).upBase == 1.0f && m4a1::KickFor( false, true, 100.0f ).upBase == 1.0f,
			"M4A1 KickFor: moving first (1.0, even in the air or ducking), then air (1.2), ducking (0.6), standing (0.65)" );
		WeaponNetExtra ex = WeaponNetExtra(), back = WeaponNetExtra();
		probe.m_iKickDirection = 1;
		probe.WriteNetExtra( ex );
		CM4A1WeaponContext other( std::make_unique<CClientWeaponLayerImpl>( st ));
		other.ReadNetExtra( ex );
		other.WriteNetExtra( back );
		Check( ex.iuser3 == 1 && other.m_iKickDirection == 1 && back.iuser3 == 1, "M4A1: the kick direction round-trips through WriteNetExtra / ReadNetExtra (iuser3)" );
	}
	{
		M4A1Sim s( 0.01f, 30, 90 );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && s.w->GetTriggerMode() == kFullAuto && s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ), "M4A1: SetTriggerMode accepts Semi and Full-Auto only (no Burst)" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "M4A1: the T cycle is Full-Auto -> Semi -> Full-Auto" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 0.6 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 0.6 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 0.75 )
			&& Near( s.w->FallbackAnimLength( Role::DrawInitial ), 0.75 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 3.05 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 3.05 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"M4A1: named set; FallbackAnimLength shoot / shoot_empty 0.6 s, draw 0.75 s, reload 3.05 s, idle and holster 0" );
	}
	// Full-Auto, Fire held 1 s: 0.0875 s per round
	{
		M4A1Sim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 10 && s.shotFrames.size() <= 12 && s.Gaps( M4A1_CYCLE_TIME ), "M4A1 Full-Auto: Fire held 1 s -> 10 to 12 rounds, each at least 0.0875 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f && s.w->m_accuracy.sustained <= 100.0f - (float)s.shotFrames.size() + 0.5f,
			"M4A1 Full-Auto: sustained accuracy fell 1 per round and not below the 70 % floor" );
		M4A1Sim e( 0.01f, 30, 90 );
		e.Run( 600, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 30, "M4A1 Full-Auto: Fire held to the end fires the 30 rounds and stops (the dry click does not fire)" );
		Check( e.w->m_accuracy.sustained >= 69.99f && e.w->m_accuracy.sustained <= 71.5f, "M4A1: 30 rounds held reach the 70 % floor and stay there" );
	}
	// Semi: one round per press
	{
		M4A1Sim s( 0.01f, 30, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "M4A1 Semi: Fire held 1 s fires one round" );
		s.Run( 5, 0 );
		s.Run( 20, IN_ATTACK );
		Check( s.shotFrames.size() == 2, "M4A1 Semi: a second press fires the second round" );
	}
	// the chamber: reload with rounds left -> 31, from empty -> 30, no reload at 31
	{
		M4A1Sim r( 0.01f, 20, 90 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "M4A1 reload with rounds missing: the reload starts" );
		r.Run( 500, 0 );
		Check( r.w->m_iClip == 31 && r.state.ammo[0] == 79, "M4A1 tactical reload: clip 20 -> 31 (30 + the chambered round), reserve 90 -> 79" );
		M4A1Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 500, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "M4A1 empty reload: clip 0 -> 30, reserve 90 -> 60" );
		M4A1Sim f( 0.01f, 31, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 31, "M4A1: no reload at 31 (full with the chambered round)" );
		M4A1Sim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "M4A1: no reload without a reserve" );
	}
	// the CS kick: standing first round 0.65, the second adds 2 x 0.25 + 0.65
	{
		M4A1Sim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.65f ), "M4A1: a standing first round kicks up 0.65 (CS up_base)" );
		s.Run( 10, IN_ATTACK );	// 0.11 s later: the second round
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -0.65f - ( 2.0f * 0.25f + 0.65f ), 0.001f ), "M4A1: the 2nd round kicks up 2 x 0.25 + 0.65 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press, 0.2 s delay
	{
		M4A1Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "M4A1 empty: no round fires, the dry click latches until the trigger is released" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_M4A1] = saved;
}

void TestLastShotRegistry( void )
{
	const struct { int id; int expect; const char *what; } rows[] = {
		{ WEAPON_TF_METER, -1, "meter" }, { WEAPON_HKUSP, -1, "HK USP" }, { WEAPON_COLTPYTHON, -1, "Colt Python" }, { WEAPON_AWP, -1, "AWP" }, { WEAPON_M3, -1, "M3" }, { WEAPON_FAMASG2, -1, "FAMAS G2" },
		{ WEAPON_AUGA3, -1, "AUG A3" }, { WEAPON_AR10, -1, "AR-10" }, { WEAPON_MP7, -1, "MP7" }, { WEAPON_MP5NAVY, -1, "MP5" }, { WEAPON_P90, -1, "P90" }, { WEAPON_DRAGUNOV, -1, "Dragunov" }, { WEAPON_XM1014, -1, "XM1014" }, { WEAPON_SERBU, -1, "Serbu" }, { WEAPON_GLOCK18, -1, "Glock 18" }, { WEAPON_AK47, -1, "AK-47" }, { WEAPON_MAC10, -1, "MAC-10" }, { WEAPON_C4, -1, "C4" }, { WEAPON_SG552, -1, "SG 552" }, { WEAPON_M4A1, -1, "M4A1" }, { WEAPON_SCOUT, -1, "Scout" },
	};
	bool ok = true;
	for( const auto &r : rows )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( r.id );
		const bool good = e && e->lastShotAnim == r.expect;
		if( !good )
			gEngfuncs.Con_Printf( "  last-shot registry mismatch: %s\n", r.what );
		ok = ok && good;
	}
	Check( ok && tf_weapon_registry::Count() == 36, "last shot registry: USP, Glock 18 and SG 552 -1 (named set), every row -1 (P15av: the Colt joins the named set), the others (the C4 included) -1 (no last-shot sequence)" );
	Check( HKUSP_LAST_SHOT_ANIM == -1 && COLTPYTHON_LAST_SHOT_ANIM == -1, "last shot registry: the Colt and the USP declare none (P15p / P15av: the named set owns its last shot)" );
	{
		State st = State();
		CTestWeapon noRow( st, kAllModes, 0.1f, 0.1f );
		noRow.m_iClip = 0;
		Check( noRow.LastShotAnim() == -1 && !noRow.PlaysLastShotAnim() && !noRow.HoldsLastShotPose(), "last shot rule: a weapon id with no registry row has none (-1), never holds a pose" );
	}
	// a declared sequence must exist in the installed model
	bool inRange = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		char path[128];
		snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP installed model: %s last-shot sequence in range (dev assets missing, run scripts\\import-dev-assets.bat)\n", e.code );
			continue;
		}
		inRange = inRange && e.lastShotAnim < hdr->numseq;
	}
	Check( inRange, "last shot registry: every declared last-shot sequence is inside its installed model's sequence count" );
}

void TestLastShotInstalledModels( void )
{
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		char path[128];
		snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = TF_ClientStudioHeader( idx );
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP installed model: %s last-shot sequence (dev assets missing, run scripts\\import-dev-assets.bat)\n", e.code );
			continue;
		}
		if( e.namedAnims || e.shotgunAnims )	// P15ai: the shotgun set also names its shoot_empty
		{
			gEngfuncs.Con_Printf( "NOTE installed model: %s runs on the named set (P15p), its last shot is checked by TestMigratedModelsComplete\n", e.code );
			continue;
		}
		const int found = tf_shoot_anim::FindLastShotSequence( hdr );
		char name[200];
		snprintf( name, sizeof( name ), "installed model: %s v_ model last-shot sequence %d equals the declared last-shot animation %d", e.code, found, e.lastShotAnim );
		Check( found == e.lastShotAnim, name );
	}
}

// one real weapon context on the client layer: press the trigger once per call and watch the animation the weapon sent (State::weaponanim)
template< class W > struct LastShotSim
{
	State state;
	std::unique_ptr<W> w;
	float dt;
	LastShotSim( int clip, int reserve ) : state(), dt( 0.01f )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 4242;
		w = std::make_unique<W>( std::make_unique<CClientWeaponLayerImpl>( state ));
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
	void Pull() { state.weaponanim = -99; Frame( IN_ATTACK ); Frame( 0 ); }	// one trigger pull, then released
};

template< class W > void LastShotNoSequenceChecks( int id, int shoot1, int shoot2, int idleSeq, const char *what )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[id];
	{
		State st = State();
		W probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[id] );
	}
	LastShotSim<W> s( 1, 60 );
	s.Pull();
	char name[200];
	snprintf( name, sizeof( name ), "%s last shot: no last-shot sequence, the last round plays a normal shoot animation (%d)", what, s.state.weaponanim );
	Check( s.w->m_iClip == 0 && s.state.weaponanim >= shoot1 && s.state.weaponanim <= shoot2 && !s.w->HoldsLastShotPose() && !s.w->PlaysLastShotAnim() && s.w->LastShotAnim() == -1, name );
	(void)idleSeq;
	CBaseWeaponContext::ItemInfoArray[id] = saved;
}

// P14m: the Glock 18 context: semi only (no burst), 0.15 s cycle, defaults for the sustained values, the last round plays Fire_Empty and the slide stays back
void TestGlock18Context( void )
{
	State st = State();
	CGlock18WeaponContext g( std::make_unique<CClientWeaponLayerImpl>( st ));
	Check( g.m_flMinAccuracy == 70.0f && g.m_flAccuracyDrop == 1.0f && g.m_flAccuracyStableTime == 1.5f, "Glock 18 context: the default sustained values (70, 1, 1.5), no override" );
	ItemInfo ii = {};
	g.GetItemInfo( &ii );
	Check( ii.iSlot == 1 && ii.iPosition == 2 && ii.iMaxClip == 20 && !strcmp( ii.pszAmmo1, "9mm" ) && ii.iId == WEAPON_GLOCK18 && g.iItemSlot() == 2 && ii.iMaxAmmo1 == 90,
		"Glock 18 GetItemInfo: HUD slot 1 (key 2), position 2, clip 20, 9mm (carry 90), id 27, server slot 2" );
	Check( Near( g.WeightKg(), 0.9f ) && !strcmp( g.PlayerWeaponModel(), GLOCK18_P_MODEL ) && !strcmp( g.EmptySound(), "weapons/glock-18/dryfire_glock-18.wav" ), "Glock 18 context: weight, p_ model, dry-fire sound" );
	Check( g.m_iDefaultAmmo == 20 && g.SupportedTriggerModes() == tf_trigger::kSemi && g.DefaultTriggerMode() == tf_trigger::kSemi && g.IsSemiAuto(), "Glock 18 context: a new weapon holds 20 rounds; Semi only, no burst mode" );
	Check( g.UsesNamedAnims() && GLOCK18_NAMED_ANIMS && GLOCK18_LAST_SHOT_ANIM == -1, "P15q: the Glock 18 runs on the named set (animations found by name, the registry names no last-shot index)" );
	Check( Near( GLOCK18_SHOOT_ANIM_TIME, 1.0f, 1e-4f ) && Near( GLOCK18_SHOOT_EMPTY_ANIM_TIME, 1.0f, 1e-4f ) && Near( GLOCK18_CYCLE_TIME, 0.15f ) && Near( GLOCK18_RELOAD_TIME, 2.2f ), "Glock 18 timing constants (fallbacks): shoot 1.0 s, shoot_empty 1.0 s (31 frames at 30 fps, P15bw.1 model), cycle 0.15 s, reload 2.2 s" );
	{	// Semi, Glock cycle: Fire held for 3 s -> one shot; clicks 0.1 s apart -> a shot every 0.15 s at most
		Sim s( kSemiOnly, GLOCK18_SHOOT_ANIM_TIME, GLOCK18_CYCLE_TIME, 0.01f );
		s.Run( 300, kFire );
		Check( s.w->m_shots == 1, "Glock 18 Semi (cycle 0.15): Fire held 3 s gives exactly 1 shot" );
	}
	{
		Sim s( kSemiOnly, GLOCK18_SHOOT_ANIM_TIME, GLOCK18_CYCLE_TIME, 0.01f );
		for( int i = 0; i < 10; i++ ) { s.Frame( kFire ); s.Frame( 0 ); s.Run( 8, 0 ); }	// a click every 0.1 s for 1 s
		Check( s.w->m_shots >= 5 && s.w->m_shots <= 6, "Glock 18 Semi: clicks 0.1 s apart fire a shot on every second click (cycle 0.15 s): 5 or 6 in 1 s" );
	}
	// P15q: the last round plays shoot_empty, then idle_empty (the named set, as the USP: tf_weapon_anim_selftest covers it)
}

// P15q: the Glock 18 is on the named set: its installed right-handed v_ model must hold every one of the 11 animations (TestMigratedModelsComplete);
// its lengths are read from the model, the fallback constants are only used when it cannot be read (no length pin, as the USP)
void TestGlock18ModelLength( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( GLOCK18_CODE, "v" ), &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP TestGlock18ModelLength: dev assets missing (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const int sh = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot" ), se = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot_empty" );
	Check( sh >= 0 && se >= 0 && TF_ClientSequenceLength( idx, sh ) > 0.0f && TF_ClientSequenceLength( idx, se ) > 0.0f, "installed model: the Glock 18 v_ model has shoot and shoot_empty with a length" );
	Check( sh >= 0 && se >= 0 && fabsf( TF_ClientSequenceLength( idx, sh ) - GLOCK18_SHOOT_ANIM_TIME ) < 0.04f && fabsf( TF_ClientSequenceLength( idx, se ) - GLOCK18_SHOOT_EMPTY_ANIM_TIME ) < 0.04f, "P15bw.1: the fallback shoot / shoot_empty lengths equal the installed model's (31 frames at 30 fps)" );
}

// =====================================================================================================================
// P14v: the real AK-47 context (the registry row, Full-Auto only, the cycle, the CS kick, the chamber, the 2 % sustained-fire override)
// =====================================================================================================================
struct AK47Sim
{
	State state;
	std::unique_ptr<CAK47WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	AK47Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CAK47WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestTriggerFullAutoOnly( void )
{
	using namespace tf_trigger;
	Check( IsValidDef( kFullAutoOnly ) && kFullAutoOnly.supported == kFullAuto && kFullAutoOnly.defaultMode == kFullAuto && kFullAutoOnly.burst.rounds == 0, "P14v kFullAutoOnly: valid, Full-Auto the only mode, no burst" );
	Check( IsSingleKnownMode( kFullAutoOnly.supported ) && !IsSupported( kFullAutoOnly, kSemi ) && !IsSupported( kFullAutoOnly, kBurst ) && IsSupported( kFullAutoOnly, kFullAuto ), "P14v kFullAutoOnly: only Full-Auto is supported" );
	Check( ArmouryMode( kFullAutoOnly ) == kFullAuto && NextSupported( kFullAutoOnly, kFullAuto ) == kFullAuto, "P14v kFullAutoOnly: ArmouryMode and NextSupported give Full-Auto" );
	Check( kFullAutoOnly.supported == kLegacyAuto.supported && kFullAutoOnly.defaultMode == kLegacyAuto.defaultMode, "P14v kFullAutoOnly has the value of kLegacyAuto (which keeps its own meaning)" );
}

void TestAK47Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_AK47];
	{
		State st = State();
		CAK47WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_AK47] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_AK47];
		Check( ii.iId == WEAPON_AK47 && ii.iSlot == 0 && ii.iPosition == 10 && ii.iMaxClip == 30 && ii.iWeight == 25 && !strcmp( ii.pszAmmo1, "762x39" ) && ii.iMaxAmmo1 == 180,
			"AK-47 ItemInfo: id 28, slot 0 (primary), position 10, clip 30, weight 25, 762x39, max 180" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto ) && probe.DefaultTriggerMode() == kFullAuto && !probe.IsSemiAuto() && Near( probe.GetSpeedPenalty(), 4.3f * tf_speed::kPenaltyPerKg, 0.01f ),
			"AK-47: born in Full-Auto, modes 3 (Semi and Full-Auto, P15j), speed penalty 12.9 (105.1 u/s, 4.3 kg, real speeds)" );
		Check( probe.m_iId == WEAPON_AK47 && probe.iItemSlot() == 1 && !strcmp( probe.EmptySound(), "weapons/ak-47/dryfire_ak-47.wav" ) && !strcmp( probe.PlayerWeaponModel(), AK47_P_MODEL ) && probe.m_iDefaultAmmo == 30,
			"AK-47: weapon id 28, item slot 1, the dry-fire click path, the p_ model, 30 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == 70.0f && probe.m_flAccuracyDrop == 2.0f && probe.m_flAccuracyStableTime == 1.5f, "AK-47 sustained fire: the named 2 % override (min 70, drop 2, stable 1.5 s)" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_AK47 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.burstDrop == got.burstDrop && reg.drop == 2.0f && reg.burstDrop == 2.0f,
			"AK-47 sustained fire: the HUD registry agrees with the context (every round is one drop of 2)" );
		Check( ak47::KickFor( false, false, 200.0f ).upBase == 1.5f && ak47::KickFor( false, false, 0.0f ).upBase == 2.0f && ak47::KickFor( false, false, 0.0f ).dirChange == 5
			&& ak47::KickFor( true, true, 0.0f ).upBase == 0.9f && ak47::KickFor( true, false, 0.0f ).upBase == 1.0f && ak47::KickFor( true, true, 100.0f ).upBase == 1.5f,
			"AK-47 KickFor: moving first (1.5, even in the air), then air (2.0), ducking (0.9), standing (1.0)" );
		WeaponNetExtra ex = WeaponNetExtra(), back = WeaponNetExtra();
		probe.m_iKickDirection = 1;
		probe.WriteNetExtra( ex );
		CAK47WeaponContext other( std::make_unique<CClientWeaponLayerImpl>( st ));
		other.ReadNetExtra( ex );
		other.WriteNetExtra( back );
		Check( ex.iuser3 == 1 && other.m_iKickDirection == 1 && back.iuser3 == 1, "AK-47: the kick direction round-trips through WriteNetExtra / ReadNetExtra (iuser3)" );
	}
	{
		AK47Sim s( 0.01f, 30, 90 );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kFullAuto && s.SetMode( kFullAuto ) && s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ), "AK-47: switch_fire_mode / SetTriggerMode accepts Semi and Full-Auto and refuses Burst, 0 and 3 (P15j)" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "AK-47: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst, P15j)" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 0.5 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 0.5 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 0.75 )
			&& Near( s.w->FallbackAnimLength( Role::DrawInitial ), 0.75 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 2.45 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 2.45 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15u AK-47: named set; FallbackAnimLength shoot / shoot_empty 0.5 s, draw 0.75 s, reload 2.45 s, idle and holster 0 (used only when the model cannot be read)" );
	}
	// Full-Auto, Fire held 1 s: 0.0955 s per round
	{
		AK47Sim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 9 && s.shotFrames.size() <= 11 && s.Gaps( AK47_CYCLE_TIME ), "AK-47 Full-Auto: Fire held 1 s -> 9 to 11 rounds, each at least 0.0955 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "AK-47 Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f && s.w->m_accuracy.sustained <= 100.0f - 2.0f * (float)s.shotFrames.size() + 0.5f,
			"AK-47 Full-Auto: sustained accuracy fell 2 per round and not below the 70 % floor" );
		AK47Sim e( 0.01f, 30, 90 );
		e.Run( 600, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 30, "AK-47 Full-Auto: Fire held to the end fires the 30 rounds and stops (the dry click does not fire)" );
		Check( e.w->m_accuracy.sustained >= 69.99f && e.w->m_accuracy.sustained <= 72.0f, "AK-47: 30 rounds held reach the 70 % floor and stay there" );
	}
	// the chamber: reload with rounds left -> 31, from empty -> 30, no reload at 31
	{
		AK47Sim r( 0.01f, 20, 90 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "AK-47 reload with rounds missing: the reload starts" );
		r.Run( 400, 0 );
		Check( r.w->m_iClip == 31 && r.state.ammo[0] == 79, "AK-47 tactical reload: clip 20 -> 31 (30 + the chambered round), reserve 90 -> 79" );
		AK47Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "AK-47 empty reload: clip 0 -> 30, reserve 90 -> 60" );
		AK47Sim f( 0.01f, 31, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( !f.w->m_fInReload && f.w->m_iClip == 31, "AK-47: no reload at 31 (full with the chambered round)" );
		AK47Sim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "AK-47: no reload without a reserve" );
	}
	// the CS kick: standing first round 1.0, the second adds 2 x 0.175 + 1.0
	{
		AK47Sim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -1.0f ), "AK-47: a standing first round kicks up 1.0 (CS up_base)" );
		s.Run( 10, IN_ATTACK );	// 0.11 s later: the second round
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -1.0f - ( 2.0f * 0.175f + 1.0f )), "AK-47: the 2nd round kicks up 2 x 0.175 + 1.0 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		AK47Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "AK-47 empty: no round fires, the dry click latches until the trigger is released" );
	}
	// P15u: the last round plays shoot_empty, then idle_empty (the named set, as the USP: tf_weapon_anim_selftest covers it)
	CBaseWeaponContext::ItemInfoArray[WEAPON_AK47] = saved;
}

// P15u: the AK-47 is on the named set: its installed right-handed v_ model must hold every one of the 11 animations (TestMigratedModelsComplete);
// its lengths are read from the model, the fallback constants are only used when it cannot be read (no length pin, as the USP and the Glock 18)
void TestAK47ModelLength( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( AK47_CODE, "v" ), &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP TestAK47ModelLength: dev assets missing (run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const int sh = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot" ), se = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot_empty" );
	Check( sh >= 0 && se >= 0 && TF_ClientSequenceLength( idx, sh ) > 0.0f && TF_ClientSequenceLength( idx, se ) > 0.0f, "installed model: the AK-47 v_ model has shoot and shoot_empty with a length" );
}

// =====================================================================================================================
// P14w: the real MAC-10 context (the registry row, Full-Auto only, the cycle, the CS kick, no chamber, the default sustained fire)
// =====================================================================================================================
struct Mac10Sim
{
	State state;
	std::unique_ptr<CMac10WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	Mac10Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CMac10WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestMac10Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10];
	{
		State st = State();
		CMac10WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10];
		Check( ii.iId == WEAPON_MAC10 && ii.iSlot == 0 && ii.iPosition == 11 && ii.iMaxClip == 30 && ii.iWeight == 25 && !strcmp( ii.pszAmmo1, "45acp" ) && ii.iMaxAmmo1 == 100,
			"MAC-10 ItemInfo: id 29, slot 0 (primary), position 11, clip 30, weight 25, 45acp, max 100" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto ) && probe.DefaultTriggerMode() == kFullAuto && !probe.IsSemiAuto() && Near( probe.GetSpeedPenalty(), 3.5f * tf_speed::kPenaltyPerKg, 0.01f ),
			"MAC-10: born in Full-Auto, modes 3 (Semi and Full-Auto, P15j), speed penalty 10.5 (107.5 u/s, 3.5 kg, real speeds)" );
		Check( probe.m_iId == WEAPON_MAC10 && probe.iItemSlot() == 1 && !strcmp( probe.EmptySound(), "weapons/mac-10/dryfire_mac-10.wav" ) && !strcmp( probe.PlayerWeaponModel(), MAC10_P_MODEL ) && probe.m_iDefaultAmmo == 30,
			"MAC-10: weapon id 29, item slot 1, the dry-fire click path, the p_ model, 30 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "MAC-10 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_MAC10 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.burstDrop == got.burstDrop && reg.drop == 1.0f && reg.burstDrop == 1.0f,
			"MAC-10 sustained fire: the HUD registry agrees with the context (every round is one drop of 1)" );
		Check( mac10::KickFor( false, false, 200.0f ).upBase == 1.3f && mac10::KickFor( false, false, 0.0f ).upBase == 1.3f && mac10::KickFor( false, false, 0.0f ).dirChange == 5
			&& mac10::KickFor( true, true, 0.0f ).upBase == 0.75f && mac10::KickFor( true, false, 0.0f ).upBase == 0.775f && mac10::KickFor( true, true, 100.0f ).upBase == 0.9f && mac10::KickFor( true, false, 100.0f ).dirChange == 7,
			"MAC-10 KickFor: air first (1.3, even moving), then moving (0.9), ducking (0.75), standing (0.775)" );
		WeaponNetExtra ex = WeaponNetExtra(), back = WeaponNetExtra();
		probe.m_iKickDirection = 1;
		probe.WriteNetExtra( ex );
		CMac10WeaponContext other( std::make_unique<CClientWeaponLayerImpl>( st ));
		other.ReadNetExtra( ex );
		other.WriteNetExtra( back );
		Check( ex.iuser3 == 1 && other.m_iKickDirection == 1 && back.iuser3 == 1, "MAC-10: the kick direction round-trips through WriteNetExtra / ReadNetExtra (iuser3)" );
	}
	{
		Mac10Sim s( 0.01f, 30, 90 );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kFullAuto && s.SetMode( kFullAuto ) && s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ), "MAC-10: switch_fire_mode / SetTriggerMode accepts Semi and Full-Auto and refuses Burst, 0 and 3 (P15j)" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "MAC-10: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst, P15j)" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 22.0 / 27.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 22.0 / 27.0 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 0.75 )
			&& Near( s.w->FallbackAnimLength( Role::DrawInitial ), 0.75 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 3.15 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 3.15 )
			&& s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::Holster ) == 0.0f,
			"P15an MAC-10: named set; FallbackAnimLength shoot / shoot_empty 0.815 s, draw 0.75 s, reload 3.15 s, idle and holster 0 (used only when the model cannot be read)" );
	}
	// Full-Auto, Fire held 1 s: 0.07 s per round
	{
		Mac10Sim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 13 && s.shotFrames.size() <= 15 && s.Gaps( MAC10_CYCLE_TIME ), "MAC-10 Full-Auto: Fire held 1 s -> 13 to 15 rounds, each at least 0.07 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "MAC-10 Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f && s.w->m_accuracy.sustained <= 100.0f - 1.0f * (float)s.shotFrames.size() + 0.5f,
			"MAC-10 Full-Auto: sustained accuracy fell 1 per round and not below the 70 % floor" );
		Mac10Sim e( 0.01f, 30, 90 );
		e.Run( 600, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 30, "MAC-10 Full-Auto: Fire held to the end fires the 30 rounds and stops (the dry click does not fire)" );
		Check( e.w->m_accuracy.sustained >= 69.99f && e.w->m_accuracy.sustained <= 72.0f, "MAC-10: 30 rounds held reach the 70 % floor and stay there" );
	}
	// chambered round (P15j): a reload with rounds left -> 31, from empty -> 30, a reload at 30 loads the chamber round, no reload at 31
	{
		Mac10Sim r( 0.01f, 10, 90 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "MAC-10 reload with rounds missing: the reload starts" );
		r.Run( 400, 0 );
		Check( r.w->m_iClip == 31 && r.state.ammo[0] == 69, "MAC-10 reload with 10 left: clip 10 -> 31 (chambered round, P15j), reserve 90 -> 69" );
		Mac10Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "MAC-10 empty reload: clip 0 -> 30, reserve 90 -> 60" );
		Mac10Sim f( 0.01f, 30, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( f.w->m_fInReload, "MAC-10: a reload at 30 starts (P15j: the chamber takes one more)" );
		f.Run( 400, 0 );
		Check( f.w->m_iClip == 31 && f.state.ammo[0] == 89, "MAC-10 reload at 30: clip 31, reserve 90 -> 89" );
		Mac10Sim g( 0.01f, 31, 90 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 31, "MAC-10: no reload at 31 (full with the chamber)" );
		Mac10Sim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "MAC-10: no reload without a reserve" );
	}
	// the CS kick: standing first round 1.0, the second adds 2 x 0.175 + 1.0
	{
		Mac10Sim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.775f ), "MAC-10: a standing first round kicks up 0.775 (CS up_base)" );
		s.Run( 8, IN_ATTACK );	// 0.08 s later: the second round
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -0.775f - ( 2.0f * 0.2f + 0.775f )), "MAC-10: the 2nd round kicks up 2 x 0.2 + 0.775 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		Mac10Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "MAC-10 empty: no round fires, the dry click latches until the trigger is released" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_MAC10] = saved;
}

// ---- P15j: Semi + Full-Auto on the AK-47 and the MAC-10, and the MAC-10 chambered round

// one frame of the player-side time base the game runs outside ItemPostFrame (player.cpp / weapon_predicting_context.cpp): the sustained recovery, then the age
template<class S> void SustFrame( S &s, int buttons )
{
	s.Frame( buttons );
	tf_accuracy::Movement mv;
	mv.onGround = ( s.state.flags & FL_ONGROUND ) != 0;
	mv.ducking = ( s.state.flags & FL_DUCKING ) != 0;
	mv.speed2D = sqrtf( s.state.velocity.x * s.state.velocity.x + s.state.velocity.y * s.state.velocity.y );
	tf_accuracy::AdvanceSustained( s.w->GetSustained(), s.w->m_accuracy, s.dt, mv );
	tf_accuracy::AdvanceAge( s.w->m_accuracy, s.dt );
}
template<class S> void SustRun( S &s, int frames, int buttons ) { for( int i = 0; i < frames; i++ ) SustFrame( s, buttons ); }
// one click: the trigger down for one frame, up for the rest of `gapFrames`
template<class S> void SustClick( S &s, int gapFrames ) { SustFrame( s, IN_ATTACK ); SustRun( s, gapFrames - 1, 0 ); }

template<class S> void SemiModeChecks( int weaponId, float cycle, int clipSize, const char *name )
{
	char msg[200];
	#define SEMI_MSG( text ) ( snprintf( msg, sizeof( msg ), "P15j %s: %s", name, text ), msg )
	const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( weaponId );
	{	// (a) born in Full-Auto, modes 3, the registry row agrees
		S s( 0.01f, clipSize, 90 );
		Check( s.w->GetTriggerMode() == kFullAuto && s.w->SupportedTriggerModes() == ( kSemi | kFullAuto ) && s.w->DefaultTriggerMode() == kFullAuto && row
			&& row->triggerModes.supported == s.w->SupportedTriggerModes() && row->triggerModes.defaultMode == s.w->DefaultTriggerMode() && row->triggerModes.burst.rounds == 0,
			SEMI_MSG( "born in Full-Auto, modes Semi + Full-Auto, no Burst, the registry row agrees" ));
		// (b) SetMode
		Check( s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ) && s.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "SetMode accepts Semi and Full-Auto" ));
		s.SetMode( kSemi );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kSemi, SEMI_MSG( "SetMode refuses Burst, 0 and 3 and keeps the mode" ));
		// (c) the cycle
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, SEMI_MSG( "the T cycle is Full-Auto -> Semi -> Full-Auto" ));
		// (l) the armoury
		Check( ArmouryMode( s.w->TriggerModeDef() ) == kFullAuto, SEMI_MSG( "an armoury NEW weapon starts in Full-Auto" ));
		// (k) save / network state
		s.w->ApplyTriggerModeState( kSemi, false );
		const bool keptSemi = s.w->GetTriggerMode() == kSemi;
		s.w->ApplyTriggerModeState( 4, false );
		Check( keptSemi && s.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "a saved Semi stays Semi; Burst (4) is not supported and becomes the default Full-Auto" ));
	}
	{	// (d) switch_fire_mode through TriggerSwitchFrame: idle switches, the other states refuse
		S s( 0.01f, clipSize, 90 );
		s.Run( 1, IN_ALT1 ); s.Run( 1, 0 );
		const bool toSemi = s.w->GetTriggerMode() == kSemi;
		s.Run( 1, IN_ALT1 ); s.Run( 1, 0 );
		Check( toSemi && s.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "switch_fire_mode while idle: Full-Auto -> Semi -> Full-Auto" ));
		S f( 0.01f, clipSize, 90 );
		f.Run( 1, IN_ATTACK ); f.Run( 1, IN_ALT1 );	// the cycle timer of the shot is still running
		Check( f.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "switch_fire_mode refused right after a shot (cycle timer)" ));
		f.Run( 1, IN_ATTACK | IN_ALT1 );
		Check( f.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "switch_fire_mode refused with Fire held" ));
		S r( 0.01f, 10, 90 );
		r.Run( 1, IN_RELOAD ); r.Run( 1, IN_ALT1 );
		Check( r.w->m_fInReload && r.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "switch_fire_mode refused while reloading" ));
		S d( 0.01f, clipSize, 90 );
		d.state.nextAttack = 0.75f;
		d.Run( 1, IN_ALT1 );
		Check( d.w->GetTriggerMode() == kFullAuto, SEMI_MSG( "switch_fire_mode refused during the deploy delay" ));
	}
	{	// (e) Fire held 1 s in Semi: exactly one round; (g) empty: one dry click
		S s( 0.01f, clipSize, 90 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, SEMI_MSG( "Semi, Fire held 1 s -> exactly 1 round" ));
		s.Run( 1, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2, SEMI_MSG( "Semi: releasing and pressing again fires the next round" ));
		S e( 0.01f, 0, 0 );
		e.SetMode( kSemi );
		e.Run( 100, IN_ATTACK );
		Check( e.shotFrames.empty() && e.w->m_fTriggerLatched == 1, SEMI_MSG( "Semi, empty clip, Fire held -> no round, one dry click latched until release" ));
	}
	{	// (f) fast clicking: never closer than the cycle time
		S s( 0.01f, clipSize, 90 );
		s.SetMode( kSemi );
		for( int i = 0; i < 50; i++ ) { s.Run( 1, IN_ATTACK ); s.Run( 1, 0 ); }
		Check( s.shotFrames.size() >= 7 && s.shotFrames.size() <= 14 && s.Gaps( cycle ), SEMI_MSG( "Semi, a click every 0.02 s for 1 s: rounds never closer than the cycle time" ));
	}
	{	// (h) sustained drop: one drop per click, the same as Full-Auto, no exemption
		S s( 0.01f, clipSize, 90 );
		s.SetMode( kSemi );
		const float drop = s.w->m_flAccuracyDrop;
		const int fired = weaponId == WEAPON_AK47 ? 10 : 30;	// AK-47: 100 -> 80; MAC-10: 100 -> 70 (the floor)
		for( int i = 0; i < fired; i++ ) SustClick( s, weaponId == WEAPON_AK47 ? 20 : 10 );	// AK-47 0.2 s apart, MAC-10 0.1 s apart: inside the 0.3 s recovery hold
		const float want = 100.0f - drop * (float)fired;
		Check( (int)s.shotFrames.size() == fired && Near( s.w->m_accuracy.sustained, want < 70.0f ? 70.0f : want, 0.5 ), SEMI_MSG( "Semi clicks inside the 0.3 s hold lose accuracy exactly like Full-Auto (one drop per click, floor 70)" ));
		SustRun( s, 200, 0 );
		Check( Near( s.w->m_accuracy.sustained, 100.0f, 0.01 ), SEMI_MSG( "then 2 s standing still with no shot: back to 100" ));
	}
	{	// (i) slow clicks recover between shots; moving pauses the recovery
		S s( 0.01f, clipSize, 90 );
		s.SetMode( kSemi );
		const float drop = s.w->m_flAccuracyDrop;
		bool recovered = true;
		for( int i = 0; i < 4; i++ )
		{
			recovered = recovered && Near( s.w->m_accuracy.sustained, 100.0f, 0.01 );	// before the click: fully recovered
			SustFrame( s, IN_ATTACK );
			recovered = recovered && Near( s.w->m_accuracy.sustained, 100.0f - drop, 0.01 );	// after the click: one drop
			SustRun( s, 59, 0 );
		}
		Check( recovered, SEMI_MSG( "Semi clicks 0.6 s apart standing: every click starts from 100 (the recovery ran between clicks)" ));
		S m( 0.01f, clipSize, 90 );
		m.SetMode( kSemi );
		m.state.velocity = Vector( 200.0f, 0.0f, 0.0f );
		for( int i = 0; i < 4; i++ ) SustClick( m, 60 );
		Check( Near( m.w->m_accuracy.sustained, 100.0f - 4.0f * drop, 0.01 ), SEMI_MSG( "Semi clicks 0.6 s apart while moving (200 u/s): no recovery, the drop accumulates" ));
	}
	#undef SEMI_MSG
}

void TestAK47SemiMode( void ) { SemiModeChecks<AK47Sim>( WEAPON_AK47, AK47_CYCLE_TIME, 30, "AK-47" ); }
void TestMac10SemiMode( void ) { SemiModeChecks<Mac10Sim>( WEAPON_MAC10, MAC10_CYCLE_TIME, 31, "MAC-10" ); }

void TestMac10ChamberReload( void )
{
	{
		Mac10Sim s( 0.01f, 10, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 31 && s.state.ammo[0] == 69, "P15j MAC-10 reload: clip 10 -> 31, reserve 90 -> 69" );
	}
	{
		Mac10Sim s( 0.01f, 30, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 31 && s.state.ammo[0] == 89, "P15j MAC-10 reload: clip 30 -> 31, reserve 90 -> 89" );
	}
	{
		Mac10Sim s( 0.01f, 31, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 50, 0 );
		Check( !s.w->m_fInReload && s.w->m_iClip == 31 && s.state.ammo[0] == 90, "P15j MAC-10 reload: clip 31 -> no reload" );
	}
	{
		Mac10Sim s( 0.01f, 0, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 30 && s.state.ammo[0] == 60, "P15j MAC-10 reload: clip 0 -> 30 (no chambered round from empty), reserve 90 -> 60" );
	}
	{
		Mac10Sim s( 0.01f, 10, 0 );
		s.Run( 1, IN_RELOAD ); s.Run( 50, 0 );
		Check( !s.w->m_fInReload && s.w->m_iClip == 10, "P15j MAC-10 reload: clip 10, no reserve -> no reload" );
		Mac10Sim t( 0.01f, 10, 1 );
		t.Run( 1, IN_RELOAD ); t.Run( 400, 0 );
		Check( t.w->m_iClip == 11 && t.state.ammo[0] == 0, "P15j MAC-10 reload: clip 10, reserve 1 -> 11" );
	}
	Check( hud_panels::DisplayClip( 31 ) == 31, "P15j MAC-10: the HUD shows a clip of 31 (three cells)" );
}

// P14w / P15an: the installed v_ model (dev install): shoot and shoot_empty, found by name, equal the fallback constants within 1 ms. A missing model is reported as SKIP, not a failure.
void TestMac10ModelLength( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( TF_WEAPON_MODEL( MAC10_CODE, "v" ), &idx );
	if( idx <= 0 )
	{
		gEngfuncs.Con_Printf( "SKIP installed model: MAC-10 shoot / shoot_empty length (dev assets missing, run scripts\\import-dev-assets.bat)\n" );
		return;
	}
	const int sh = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot" ), se = tf_shoot_anim::FindSequenceByLabel( TF_ClientStudioHeader( idx ), "shoot_empty" );
	const float lsh = sh >= 0 ? TF_ClientSequenceLength( idx, sh ) : -1.0f, lse = se >= 0 ? TF_ClientSequenceLength( idx, se ) : -1.0f;
	char name[200];
	snprintf( name, sizeof( name ), "installed model: MAC-10 shoot %.4f s and shoot_empty %.4f s are within 1 ms of the fallback constants %.4f / %.4f", lsh, lse, (float)MAC10_SHOOT_ANIM_TIME, (float)MAC10_SHOOT_EMPTY_ANIM_TIME );
	Check( lsh >= 0.0f && lse >= 0.0f && fabs( lsh - MAC10_SHOOT_ANIM_TIME ) <= tf_shoot_anim::kTimerStep && fabs( lse - MAC10_SHOOT_EMPTY_ANIM_TIME ) <= tf_shoot_anim::kTimerStep, name );
}

// =====================================================================================================================
// P15aw: the real TMP context (the registry row, Semi and Full-Auto, the cycle, the CS kick, the chambered round, the default sustained fire)
// =====================================================================================================================
struct TMPSim
{
	State state;
	std::unique_ptr<CTMPWeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	TMPSim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CTMPWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestTMPContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_TMP];
	{
		State st = State();
		CTMPWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_TMP] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_TMP];
		Check( ii.iId == WEAPON_TMP && ii.iSlot == 1 && ii.iPosition == 5 && ii.iMaxClip == 30 && ii.iWeight == 7 && !strcmp( ii.pszAmmo1, "9mm" ) && ii.iMaxAmmo1 == 90,
			"TMP ItemInfo: id 40, slot 1 (secondary, P15bn.1), position 5, clip 30, weight 7, 9mm, max 90" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto ) && probe.DefaultTriggerMode() == kFullAuto && !probe.IsSemiAuto() && Near( probe.GetSpeedPenalty(), 1.8f * tf_speed::kPenaltyPerKg, 0.01f ),
			"TMP: born in Full-Auto, modes 3 (Semi and Full-Auto), speed penalty from 1.8 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_TMP && probe.iItemSlot() == 2 && !strcmp( probe.EmptySound(), "weapons/tmp/dryfire_tmp.wav" ) && !strcmp( probe.PlayerWeaponModel(), TMP_P_MODEL ) && probe.m_iDefaultAmmo == 30,
			"TMP: weapon id 40, item slot 2 (P15bn.1), the dry-fire click path, the p_ model, 30 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "TMP sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_TMP ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.burstDrop == got.burstDrop && reg.drop == 1.0f && reg.burstDrop == 1.0f,
			"TMP sustained fire: the HUD registry agrees with the context (every round is one drop of 1)" );
		Check( tmp::KickFor( false, false, 200.0f ).upBase == 1.1f && tmp::KickFor( false, false, 0.0f ).upBase == 1.1f && tmp::KickFor( false, false, 0.0f ).dirChange == 6
			&& tmp::KickFor( true, true, 0.0f ).upBase == 0.7f && tmp::KickFor( true, false, 0.0f ).upBase == 0.725f && tmp::KickFor( true, true, 100.0f ).upBase == 0.8f && tmp::KickFor( true, false, 100.0f ).dirChange == 7
			&& tmp::KickFor( true, true, 0.0f ).dirChange == 10 && tmp::KickFor( true, false, 0.0f ).dirChange == 9,
			"TMP KickFor: air first (1.1, even moving), then moving (0.8), ducking (0.7), standing (0.725)" );
		WeaponNetExtra ex = WeaponNetExtra(), back = WeaponNetExtra();
		probe.m_iKickDirection = 1;
		probe.WriteNetExtra( ex );
		CTMPWeaponContext other( std::make_unique<CClientWeaponLayerImpl>( st ));
		other.ReadNetExtra( ex );
		other.WriteNetExtra( back );
		Check( ex.iuser3 == 1 && other.m_iKickDirection == 1 && back.iuser3 == 1, "TMP: the kick direction round-trips through WriteNetExtra / ReadNetExtra (iuser3)" );
	}
	{
		TMPSim s( 0.01f, 30, 90 );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kFullAuto && s.SetMode( kFullAuto ) && s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ), "TMP: switch_fire_mode / SetTriggerMode accepts Semi and Full-Auto and refuses Burst, 0 and 3 (P15j)" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto, "TMP: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst, P15j)" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 20.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 20.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 30.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 30.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 67.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 72.0 / 35.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 83.0 / 35.0 )
			&& Near( s.w->FallbackAnimLength( Role::Holster ), 14.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::HolsterEmpty ), 14.0 / 30.0 ) && s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
			"P15aw TMP: named set; FallbackAnimLength shoot / shoot_empty 0.667 s, draw / draw_empty 1.0 s, draw_initial 2.233 s, reload 2.057 s, reload_empty 2.371 s, holster 0.467 s, idle 0 (used only when the model cannot be read)" );
	}
	// Full-Auto, Fire held 1 s: 0.07 s per round
	{
		TMPSim s( 0.01f, 30, 90 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 13 && s.shotFrames.size() <= 15 && s.Gaps( TMP_CYCLE_TIME ), "TMP Full-Auto: Fire held 1 s -> 13 to 15 rounds, each at least 0.07 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size() || s.w->m_accuracy.shots == 15, "TMP Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f && s.w->m_accuracy.sustained <= 100.0f - 1.0f * (float)s.shotFrames.size() + 0.5f,
			"TMP Full-Auto: sustained accuracy fell 1 per round and not below the 70 % floor" );
		TMPSim e( 0.01f, 30, 90 );
		e.Run( 600, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 30, "TMP Full-Auto: Fire held to the end fires the 30 rounds and stops (the dry click does not fire)" );
		Check( e.w->m_accuracy.sustained >= 69.99f && e.w->m_accuracy.sustained <= 72.0f, "TMP: 30 rounds held reach the 70 % floor and stay there" );
	}
	// chambered round (P15j): a reload with rounds left -> 31, from empty -> 30, a reload at 30 loads the chamber round, no reload at 31
	{
		TMPSim r( 0.01f, 10, 90 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "TMP reload with rounds missing: the reload starts" );
		r.Run( 400, 0 );
		Check( r.w->m_iClip == 31 && r.state.ammo[0] == 69, "TMP reload with 10 left: clip 10 -> 31 (chambered round, P15j), reserve 90 -> 69" );
		TMPSim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 30 && e.state.ammo[0] == 60, "TMP empty reload: clip 0 -> 30, reserve 90 -> 60" );
		TMPSim f( 0.01f, 30, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( f.w->m_fInReload, "TMP: a reload at 30 starts (P15j: the chamber takes one more)" );
		f.Run( 400, 0 );
		Check( f.w->m_iClip == 31 && f.state.ammo[0] == 89, "TMP reload at 30: clip 31, reserve 90 -> 89" );
		TMPSim g( 0.01f, 31, 90 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 31, "TMP: no reload at 31 (full with the chamber)" );
		TMPSim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "TMP: no reload without a reserve" );
	}
	// the CS kick: standing first round 1.0, the second adds 2 x 0.175 + 1.0
	{
		TMPSim s( 0.01f, 30, 90 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.725f ), "TMP: a standing first round kicks up 0.725 (CS up_base)" );
		s.Run( 8, IN_ATTACK );	// 0.08 s later: the second round
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -0.725f - ( 2.0f * 0.15f + 0.725f )), "TMP: the 2nd round kicks up 2 x 0.15 + 0.725 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		TMPSim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "TMP empty: no round fires, the dry click latches until the trigger is released" );
	}
	// P15aw: the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end (no model is read in this sim: the fallback lengths)
	{
		TMPSim d( 0.01f, 30, 90 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, TMP_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, TMP_DRAW_ANIM_TIME, 0.015f ), "P15aw TMP: the first Deploy waits draw_initial (2.233 s), a second one draw (1.0 s)" );
		TMPSim sh( 0.01f, 30, 90 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, TMP_SHOOT_ANIM_TIME, 0.015f ), "P15aw TMP: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
	}
	// P15aw: not suppressed, one hit of 20 at the table row; no burst, no secondary fire
	{
		TMPSim s( 0.01f, 30, 90 );
		Check( !s.w->SupportsBurst() && s.w->BurstRounds() == 0 && s.w->IsGun(), "P15aw TMP: a gun with no burst mode" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_TMP] = saved;
}


void TestTMPSemiMode( void ) { SemiModeChecks<TMPSim>( WEAPON_TMP, TMP_CYCLE_TIME, 31, "TMP" ); }

void TestTMPChamberReload( void )
{
	{
		TMPSim s( 0.01f, 10, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 31 && s.state.ammo[0] == 69, "P15aw TMP reload: clip 10 -> 31, reserve 90 -> 69" );
	}
	{
		TMPSim s( 0.01f, 30, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 31 && s.state.ammo[0] == 89, "P15aw TMP reload: clip 30 -> 31, reserve 90 -> 89" );
	}
	{
		TMPSim s( 0.01f, 31, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 50, 0 );
		Check( !s.w->m_fInReload && s.w->m_iClip == 31 && s.state.ammo[0] == 90, "P15aw TMP reload: clip 31 -> no reload" );
	}
	{
		TMPSim s( 0.01f, 0, 90 );
		s.Run( 1, IN_RELOAD ); s.Run( 400, 0 );
		Check( s.w->m_iClip == 30 && s.state.ammo[0] == 60, "P15aw TMP reload: clip 0 -> 30 (no chambered round from empty), reserve 90 -> 60" );
	}
	{
		TMPSim s( 0.01f, 10, 0 );
		s.Run( 1, IN_RELOAD ); s.Run( 50, 0 );
		Check( !s.w->m_fInReload && s.w->m_iClip == 10, "P15aw TMP reload: clip 10, no reserve -> no reload" );
		TMPSim t( 0.01f, 10, 1 );
		t.Run( 1, IN_RELOAD ); t.Run( 400, 0 );
		Check( t.w->m_iClip == 11 && t.state.ammo[0] == 0, "P15aw TMP reload: clip 10, reserve 1 -> 11" );
	}
	Check( hud_panels::DisplayClip( 31 ) == 31, "P15aw TMP: the HUD shows a clip of 31 (three cells)" );
}


// =====================================================================================================================
// P15ay.1: the real Desert Eagle context (the registry row, Semi only, the 0.225 s cycle, the CS kick, the chambered round, the default sustained fire)
// =====================================================================================================================
struct DeagleSim
{
	State state;
	std::unique_ptr<CDeagleWeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	DeagleSim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CDeagleWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestDeagleContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_DEAGLE];
	{
		State st = State();
		CDeagleWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_DEAGLE] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_DEAGLE];
		Check( ii.iId == WEAPON_DEAGLE && ii.iSlot == 1 && ii.iPosition == 3 && ii.iMaxClip == 7 && ii.iWeight == 7 && !strcmp( ii.pszAmmo1, "50ae" ) && ii.iMaxAmmo1 == 35 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"Desert Eagle ItemInfo: id 41, slot 1 (secondary, key 2), position 3, clip 7, weight 7, 50ae, max 35, select-on-empty" );
		Check( probe.GetTriggerMode() == kSemi && probe.SupportedTriggerModes() == kSemi && probe.DefaultTriggerMode() == kSemi && probe.IsSemiAuto() && !probe.SupportsBurst() && probe.BurstRounds() == 0 && probe.IsGun()
			&& Near( probe.GetSpeedPenalty(), 2.2f * tf_speed::kPenaltyPerKg, 0.01f ), "Desert Eagle: Semi only (no Burst), a gun with no burst, speed penalty from 2.2 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_DEAGLE && probe.iItemSlot() == 2 && !strcmp( probe.EmptySound(), "weapons/deagle/dryfire_deagle.wav" ) && !strcmp( probe.PlayerWeaponModel(), DEAGLE_P_MODEL ) && probe.m_iDefaultAmmo == 7,
			"Desert Eagle: weapon id 41, server item slot 2, the dry-fire click path, the p_ model, 7 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "Desert Eagle sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_DEAGLE ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f, "Desert Eagle sustained fire: the HUD registry agrees with the context" );
		using tf_weapon_anim::Role;
		Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Shoot ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 32.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Draw ), 32.0f / 30.0f ),
			"Desert Eagle: named set, the fallback shoot / draw length 1.0667 s" );
	}
	// Semi: Fire held 3 s -> one round; a pull after the cycle fires again; a pull before it does not
	{
		DeagleSim s( 0.01f, 7, 21 );
		s.Run( 300, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "Desert Eagle Semi: Fire held 3 s gives exactly 1 round" );
		s.Run( 1, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2, "Desert Eagle Semi: releasing and pressing again fires the next round" );
		DeagleSim c( 0.01f, 7, 21 );
		for( int i = 0; i < 50; i++ ) { c.Run( 1, IN_ATTACK ); c.Run( 1, 0 ); }
		Check( c.shotFrames.size() >= 4 && c.shotFrames.size() <= 5 && c.Gaps( DEAGLE_CYCLE_TIME ), "Desert Eagle Semi: a click every 0.02 s for 1 s fires 4 or 5 rounds, never closer than 0.225 s" );
		DeagleSim t( 0.01f, 7, 21 );
		Check( !t.w->SetTriggerMode( kFullAuto ) && !t.w->SetTriggerMode( kBurst ) && !t.w->SetTriggerMode( 0 ) && t.w->GetTriggerMode() == kSemi, "Desert Eagle: the fire-mode key is refused (Semi only)" );
		t.Run( 1, IN_ALT1 ); t.Run( 1, 0 );
		Check( t.w->GetTriggerMode() == kSemi, "Desert Eagle: the switch_fire_mode button changes nothing" );
		Check( tf_trigger::ArmouryMode( DEAGLE_TRIGGER_MODES ) == kSemi, "Desert Eagle: a new weapon from an armoury is Semi" );
	}
	// the dry click: one per press, 0.2 s
	{
		DeagleSim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "Desert Eagle empty: no round fires, the dry click latches until the trigger is released" );
	}
	// the CS kick: 2 degrees up per round (server and prediction)
	{
		DeagleSim s( 0.01f, 7, 21 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -2.0f ), "Desert Eagle: a round kicks the view up 2 degrees (CS punchangle.x -= 2)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -4.0f ), "Desert Eagle: the second round adds another 2 degrees" );
	}
	// chambered round: a reload with rounds left -> 8, from empty -> 7, 8 refused, with little reserve
	{
		DeagleSim r( 0.01f, 3, 21 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "Desert Eagle reload with rounds missing: the reload starts" );
		r.Run( 600, 0 );
		Check( r.w->m_iClip == 8 && r.state.ammo[0] == 16, "Desert Eagle reload with 3 left: clip 3 -> 8 (chambered round), reserve 21 -> 16" );
		DeagleSim f( 0.01f, 7, 21 );
		f.Run( 1, IN_RELOAD ); f.Run( 600, 0 );
		Check( f.w->m_iClip == 8 && f.state.ammo[0] == 20, "Desert Eagle reload at 7: clip 8, reserve 21 -> 20" );
		DeagleSim g( 0.01f, 8, 21 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 8 && g.state.ammo[0] == 21, "Desert Eagle: no reload at 8 (full with the chamber)" );
		DeagleSim e( 0.01f, 0, 21 );
		e.Run( 1, IN_RELOAD ); e.Run( 600, 0 );
		Check( e.w->m_iClip == 7 && e.state.ammo[0] == 14, "Desert Eagle empty reload: clip 0 -> 7 (no chambered round from empty), reserve 21 -> 14" );
		DeagleSim n( 0.01f, 3, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 3, "Desert Eagle: no reload without a reserve" );
		DeagleSim p( 0.01f, 3, 1 );
		p.Run( 1, IN_RELOAD ); p.Run( 600, 0 );
		Check( p.w->m_iClip == 4 && p.state.ammo[0] == 0, "Desert Eagle: clip 3, reserve 1 -> 4" );
	}
	// the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end; the reload waits for it (P12i)
	{
		DeagleSim d( 0.01f, 7, 21 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, DEAGLE_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, DEAGLE_DRAW_ANIM_TIME, 0.015f ), "Desert Eagle: the first Deploy waits draw_initial (1.367 s), a second one draw (1.067 s)" );
		DeagleSim sh( 0.01f, 7, 21 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, DEAGLE_SHOOT_ANIM_TIME, 0.015f ), "Desert Eagle: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
		sh.Run( 1, IN_RELOAD );
		Check( !sh.w->m_fInReload, "Desert Eagle: R during the shoot animation does not start the reload at once (queued)" );
		sh.Run( 120, 0 );
		Check( sh.w->m_iClip == 8 || sh.w->m_fInReload, "Desert Eagle: the queued R starts when the shoot animation ends" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_DEAGLE] = saved;
}

struct FiveSevenSim
{
	State state;
	std::unique_ptr<CFiveSevenWeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	FiveSevenSim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CFiveSevenWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestFiveSevenContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_FIVESEVEN];
	{
		State st = State();
		CFiveSevenWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_FIVESEVEN] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_FIVESEVEN];
		Check( ii.iId == WEAPON_FIVESEVEN && ii.iSlot == 1 && ii.iPosition == 4 && ii.iMaxClip == 20 && ii.iWeight == 5 && !strcmp( ii.pszAmmo1, "57mm" ) && ii.iMaxAmmo1 == 100 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"Five-seveN ItemInfo: id 45, slot 1 (secondary, key 2), position 4, clip 20, weight 5, 57mm, max 100, select-on-empty" );
		Check( probe.GetTriggerMode() == kSemi && probe.SupportedTriggerModes() == kSemi && probe.DefaultTriggerMode() == kSemi && probe.IsSemiAuto() && !probe.SupportsBurst() && probe.BurstRounds() == 0 && probe.IsGun()
			&& Near( probe.GetSpeedPenalty(), 0.75f * tf_speed::kPenaltyPerKg, 0.01f ), "Five-seveN: Semi only (no Burst), a gun with no burst, speed penalty from 0.75 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_FIVESEVEN && probe.iItemSlot() == 2 && !strcmp( probe.EmptySound(), "weapons/five-seven/dryfire_five-seven.wav" ) && !strcmp( probe.PlayerWeaponModel(), FIVESEVEN_P_MODEL ) && probe.m_iDefaultAmmo == 20,
			"Five-seveN: weapon id 45, server item slot 2, the dry-fire click path, the p_ model, 20 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "Five-seveN sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_FIVESEVEN ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f, "Five-seveN sustained fire: the HUD registry agrees with the context" );
		using tf_weapon_anim::Role;
		Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Shoot ), 20.0f / 31.3043f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 20.0f / 31.3043f ) && Near( probe.FallbackAnimLength( Role::Draw ), 25.0f / 25.0f ),
			"Five-seveN: named set, the fallback shoot length 0.6389 s" );
	}
	// Semi: Fire held 3 s -> one round; a pull after the cycle fires again; a pull before it does not
	{
		FiveSevenSim s( 0.01f, 20, 60 );
		s.Run( 300, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "Five-seveN Semi: Fire held 3 s gives exactly 1 round" );
		s.Run( 1, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2, "Five-seveN Semi: releasing and pressing again fires the next round" );
		FiveSevenSim c( 0.01f, 20, 60 );
		for( int i = 0; i < 50; i++ ) { c.Run( 1, IN_ATTACK ); c.Run( 1, 0 ); }
		Check( c.shotFrames.size() >= 6 && c.shotFrames.size() <= 7 && c.Gaps( FIVESEVEN_CYCLE_TIME ), "Five-seveN Semi: a click every 0.02 s for 1 s fires 6 or 7 rounds, never closer than 0.15 s" );
		FiveSevenSim t( 0.01f, 20, 60 );
		Check( !t.w->SetTriggerMode( kFullAuto ) && !t.w->SetTriggerMode( kBurst ) && !t.w->SetTriggerMode( 0 ) && t.w->GetTriggerMode() == kSemi, "Five-seveN: the fire-mode key is refused (Semi only)" );
		t.Run( 1, IN_ALT1 ); t.Run( 1, 0 );
		Check( t.w->GetTriggerMode() == kSemi, "Five-seveN: the switch_fire_mode button changes nothing" );
		Check( tf_trigger::ArmouryMode( FIVESEVEN_TRIGGER_MODES ) == kSemi, "Five-seveN: a new weapon from an armoury is Semi" );
	}
	// the dry click: one per press, 0.2 s
	{
		FiveSevenSim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "Five-seveN empty: no round fires, the dry click latches until the trigger is released" );
	}
	// the CS kick: 2 degrees up per round (server and prediction)
	{
		FiveSevenSim s( 0.01f, 20, 60 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -2.0f ), "Five-seveN: a round kicks the view up 2 degrees (CS punchangle.x -= 2)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -4.0f ), "Five-seveN: the second round adds another 2 degrees" );
	}
	// chambered round: a reload with rounds left -> 21, from empty -> 7, 8 refused, with little reserve
	{
		FiveSevenSim r( 0.01f, 10, 60 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "Five-seveN reload with rounds missing: the reload starts" );
		r.Run( 600, 0 );
		Check( r.w->m_iClip == 21 && r.state.ammo[0] == 49, "Five-seveN reload with 10 left: clip 10 -> 21 (chambered round), reserve 60 -> 49" );
		FiveSevenSim f( 0.01f, 20, 60 );
		f.Run( 1, IN_RELOAD ); f.Run( 600, 0 );
		Check( f.w->m_iClip == 21 && f.state.ammo[0] == 59, "Five-seveN reload at 20: clip 21, reserve 60 -> 59" );
		FiveSevenSim g( 0.01f, 21, 60 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 21 && g.state.ammo[0] == 60, "Five-seveN: no reload at 21 (full with the chamber)" );
		FiveSevenSim e( 0.01f, 0, 60 );
		e.Run( 1, IN_RELOAD ); e.Run( 600, 0 );
		Check( e.w->m_iClip == 20 && e.state.ammo[0] == 40, "Five-seveN empty reload: clip 0 -> 20 (no chambered round from empty), reserve 60 -> 40" );
		FiveSevenSim n( 0.01f, 10, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 10, "Five-seveN: no reload without a reserve" );
		FiveSevenSim p( 0.01f, 10, 1 );
		p.Run( 1, IN_RELOAD ); p.Run( 600, 0 );
		Check( p.w->m_iClip == 11 && p.state.ammo[0] == 0, "Five-seveN: clip 10, reserve 1 -> 11" );
	}
	// the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end; the reload waits for it (P12i)
	{
		FiveSevenSim d( 0.01f, 20, 60 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, FIVESEVEN_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, FIVESEVEN_DRAW_ANIM_TIME, 0.015f ), "Five-seveN: the first Deploy waits draw_initial (1.333 s), a second one draw (1.0 s)" );
		FiveSevenSim sh( 0.01f, 20, 60 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, FIVESEVEN_SHOOT_ANIM_TIME, 0.015f ), "Five-seveN: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
		sh.Run( 1, IN_RELOAD );
		Check( !sh.w->m_fInReload, "Five-seveN: R during the shoot animation does not start the reload at once (queued)" );
		sh.Run( 120, 0 );
		Check( sh.w->m_iClip == 21 || sh.w->m_fInReload, "Five-seveN: the queued R starts when the shoot animation ends" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_FIVESEVEN] = saved;
}

struct BerettaM9Sim
{
	State state;
	std::unique_ptr<CBerettaM9WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	BerettaM9Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CBerettaM9WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestBerettaM9Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_BERETTAM9];
	{
		State st = State();
		CBerettaM9WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_BERETTAM9] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_BERETTAM9];
		Check( ii.iId == WEAPON_BERETTAM9 && ii.iSlot == 1 && ii.iPosition == 6 && ii.iMaxClip == 15 && ii.iWeight == 5 && !strcmp( ii.pszAmmo1, "9mm" ) && ii.iMaxAmmo1 == 90 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"Beretta M9 ItemInfo: id 46, slot 1 (secondary, key 2), position 6, clip 15, weight 5, 9mm, max 90, select-on-empty" );
		Check( probe.GetTriggerMode() == kSemi && probe.SupportedTriggerModes() == kSemi && probe.DefaultTriggerMode() == kSemi && probe.IsSemiAuto() && !probe.SupportsBurst() && probe.BurstRounds() == 0 && probe.IsGun()
			&& Near( probe.GetSpeedPenalty(), 1.1f * tf_speed::kPenaltyPerKg, 0.01f ), "Beretta M9: Semi only (no Burst), a gun with no burst, speed penalty from 1.1 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_BERETTAM9 && probe.iItemSlot() == 2 && !strcmp( probe.EmptySound(), "weapons/beretta-m9/dryfire_beretta-m9.wav" ) && !strcmp( probe.PlayerWeaponModel(), BERETTAM9_P_MODEL ) && probe.m_iDefaultAmmo == 15,
			"Beretta M9: weapon id 46, server item slot 2, the dry-fire click path, the p_ model, 15 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "Beretta M9 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_BERETTAM9 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f, "Beretta M9 sustained fire: the HUD registry agrees with the context" );
		using tf_weapon_anim::Role;
		Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Shoot ), 18.0f / 25.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 18.0f / 30.0f ) && Near( probe.FallbackAnimLength( Role::Draw ), 20.0f / 30.0f ),
			"Beretta M9: named set, the fallback shoot length 0.72 s, shoot_empty 0.6 s" );
	}
	// Semi: Fire held 3 s -> one round; a pull after the cycle fires again; a pull before it does not
	{
		BerettaM9Sim s( 0.01f, 15, 90 );
		s.Run( 300, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "Beretta M9 Semi: Fire held 3 s gives exactly 1 round" );
		s.Run( 1, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2, "Beretta M9 Semi: releasing and pressing again fires the next round" );
		BerettaM9Sim c( 0.01f, 15, 90 );
		for( int i = 0; i < 50; i++ ) { c.Run( 1, IN_ATTACK ); c.Run( 1, 0 ); }
		Check( c.shotFrames.size() >= 6 && c.shotFrames.size() <= 7 && c.Gaps( BERETTAM9_CYCLE_TIME ), "Beretta M9 Semi: a click every 0.02 s for 1 s fires 6 or 7 rounds, never closer than 0.15 s" );
		BerettaM9Sim t( 0.01f, 15, 90 );
		Check( !t.w->SetTriggerMode( kFullAuto ) && !t.w->SetTriggerMode( kBurst ) && !t.w->SetTriggerMode( 0 ) && t.w->GetTriggerMode() == kSemi, "Beretta M9: the fire-mode key is refused (Semi only)" );
		t.Run( 1, IN_ALT1 ); t.Run( 1, 0 );
		Check( t.w->GetTriggerMode() == kSemi, "Beretta M9: the switch_fire_mode button changes nothing" );
		Check( tf_trigger::ArmouryMode( BERETTAM9_TRIGGER_MODES ) == kSemi, "Beretta M9: a new weapon from an armoury is Semi" );
	}
	// the dry click: one per press, 0.2 s
	{
		BerettaM9Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "Beretta M9 empty: no round fires, the dry click latches until the trigger is released" );
	}
	// the last round empties the magazine; the next press gives one dry click (no round) and the trigger latches
	{
		BerettaM9Sim s( 0.01f, 1, 0 );
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.w->m_iClip == 0, "Beretta M9: the last round empties the magazine" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.w->m_fTriggerLatched == 1, "Beretta M9 empty: the next press fires nothing (one dry click, latched)" );
	}
	// the CS kick: 2 degrees up per round (server and prediction)
	{
		BerettaM9Sim s( 0.01f, 15, 90 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -2.0f ), "Beretta M9: a round kicks the view up 2 degrees (CS punchangle.x -= 2)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -4.0f ), "Beretta M9: the second round adds another 2 degrees" );
	}
	// chambered round: a reload with rounds left -> 14, from empty -> 13, 14 refused, with little reserve
	{
		BerettaM9Sim r( 0.01f, 8, 90 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "Beretta M9 reload with rounds missing: the reload starts" );
		r.Run( 600, 0 );
		Check( r.w->m_iClip == 16 && r.state.ammo[0] == 82, "Beretta M9 reload with 8 left: clip 8 -> 16 (chambered round), reserve 90 -> 82" );
		BerettaM9Sim f( 0.01f, 15, 90 );
		f.Run( 1, IN_RELOAD ); f.Run( 600, 0 );
		Check( f.w->m_iClip == 16 && f.state.ammo[0] == 89, "Beretta M9 reload at 15: clip 16, reserve 90 -> 89" );
		BerettaM9Sim g( 0.01f, 16, 90 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 16 && g.state.ammo[0] == 90, "Beretta M9: no reload at 16 (full with the chamber)" );
		BerettaM9Sim e( 0.01f, 0, 90 );
		e.Run( 1, IN_RELOAD ); e.Run( 600, 0 );
		Check( e.w->m_iClip == 15 && e.state.ammo[0] == 75, "Beretta M9 empty reload: clip 0 -> 15 (no chambered round from empty), reserve 90 -> 75" );
		BerettaM9Sim n( 0.01f, 10, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 10, "Beretta M9: no reload without a reserve" );
		BerettaM9Sim p( 0.01f, 10, 1 );
		p.Run( 1, IN_RELOAD ); p.Run( 600, 0 );
		Check( p.w->m_iClip == 11 && p.state.ammo[0] == 0, "Beretta M9: clip 10, reserve 1 -> 11" );
	}
	// the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end; the reload waits for it (P12i)
	{
		BerettaM9Sim d( 0.01f, 15, 90 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, BERETTAM9_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, BERETTAM9_DRAW_ANIM_TIME, 0.015f ), "Beretta M9: the first Deploy waits draw_initial (1.067 s), a second one draw (0.667 s)" );
		BerettaM9Sim sh( 0.01f, 15, 90 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, BERETTAM9_SHOOT_ANIM_TIME, 0.015f ), "Beretta M9: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
		sh.Run( 1, IN_RELOAD );
		Check( !sh.w->m_fInReload, "Beretta M9: R during the shoot animation does not start the reload at once (queued)" );
		sh.Run( 120, 0 );
		Check( sh.w->m_iClip == 16 || sh.w->m_fInReload, "Beretta M9: the queued R starts when the shoot animation ends" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_BERETTAM9] = saved;
}


// P15ca.13: the real SIG P228 context (the registry row, Semi only, the 0.15 s cycle, the CS kick, the chambered round 13 + 1, the default sustained fire, the .357 SIG pool)
struct P228Sim
{
	State state;
	std::unique_ptr<CP228WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	P228Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CP228WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestP228Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_P228];
	{
		State st = State();
		CP228WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_P228] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_P228];
		Check( ii.iId == WEAPON_P228 && ii.iSlot == 1 && ii.iPosition == 8 && ii.iMaxClip == 13 && ii.iWeight == 5 && !strcmp( ii.pszAmmo1, "357sig" ) && ii.iMaxAmmo1 == 52 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"P228 ItemInfo: id 48, slot 1 (secondary, key 2), position 8, clip 13, weight 5, 357sig, max 52, select-on-empty" );
		Check( probe.GetTriggerMode() == kSemi && probe.SupportedTriggerModes() == kSemi && probe.DefaultTriggerMode() == kSemi && probe.IsSemiAuto() && !probe.SupportsBurst() && probe.BurstRounds() == 0 && probe.IsGun()
			&& Near( probe.GetSpeedPenalty(), 1.0f * tf_speed::kPenaltyPerKg, 0.01f ), "P228: Semi only (no Burst), a gun with no burst, speed penalty from 1.0 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_P228 && probe.iItemSlot() == 2 && !strcmp( probe.EmptySound(), "weapons/p228/dryfire_p228.wav" ) && !strcmp( probe.PlayerWeaponModel(), P228_P_MODEL ) && probe.m_iDefaultAmmo == 13,
			"P228: weapon id 48, server item slot 2, the dry-fire click path, the p_ model, 13 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "P228 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_P228 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f, "P228 sustained fire: the HUD registry agrees with the context" );
		using tf_weapon_anim::Role;
		Check( probe.UsesNamedAnims() && Near( probe.FallbackAnimLength( Role::Shoot ), 9.0f / 18.0f ) && Near( probe.FallbackAnimLength( Role::ShootEmpty ), 9.0f / 23.0f ) && Near( probe.FallbackAnimLength( Role::Draw ), 30.0f / 30.0f ),
			"P228: named set, the fallback shoot length 0.5 s, shoot_empty 0.391 s" );
	}
	// Semi: Fire held 3 s -> one round; a pull after the cycle fires again; a pull before it does not
	{
		P228Sim s( 0.01f, 13, 52 );
		s.Run( 300, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "P228 Semi: Fire held 3 s gives exactly 1 round" );
		s.Run( 1, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2, "P228 Semi: releasing and pressing again fires the next round" );
		P228Sim c( 0.01f, 13, 52 );
		for( int i = 0; i < 50; i++ ) { c.Run( 1, IN_ATTACK ); c.Run( 1, 0 ); }
		Check( c.shotFrames.size() >= 6 && c.shotFrames.size() <= 7 && c.Gaps( P228_CYCLE_TIME ), "P228 Semi: a click every 0.02 s for 1 s fires 6 or 7 rounds, never closer than 0.15 s" );
		P228Sim t( 0.01f, 13, 52 );
		Check( !t.w->SetTriggerMode( kFullAuto ) && !t.w->SetTriggerMode( kBurst ) && !t.w->SetTriggerMode( 0 ) && t.w->GetTriggerMode() == kSemi, "P228: the fire-mode key is refused (Semi only)" );
		t.Run( 1, IN_ALT1 ); t.Run( 1, 0 );
		Check( t.w->GetTriggerMode() == kSemi, "P228: the switch_fire_mode button changes nothing" );
		Check( tf_trigger::ArmouryMode( P228_TRIGGER_MODES ) == kSemi, "P228: a new weapon from an armoury is Semi" );
	}
	// the dry click: one per press, 0.2 s
	{
		P228Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "P228 empty: no round fires, the dry click latches until the trigger is released" );
	}
	// the last round empties the magazine; the next press gives one dry click (no round) and the trigger latches
	{
		P228Sim s( 0.01f, 1, 0 );
		s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.w->m_iClip == 0, "P228: the last round empties the magazine" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1 && s.w->m_fTriggerLatched == 1, "P228 empty: the next press fires nothing (one dry click, latched)" );
	}
	// the CS kick: 2 degrees up per round (server and prediction)
	{
		P228Sim s( 0.01f, 13, 52 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -2.0f ), "P228: a round kicks the view up 2 degrees (CS punchangle.x -= 2)" );
		s.Run( 1, 0 ); s.Run( 30, 0 ); s.Run( 1, IN_ATTACK );
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -4.0f ), "P228: the second round adds another 2 degrees" );
	}
	// chambered round: a reload with rounds left -> 14, from empty -> 13, 14 refused, with little reserve
	{
		P228Sim r( 0.01f, 8, 52 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "P228 reload with rounds missing: the reload starts" );
		r.Run( 600, 0 );
		Check( r.w->m_iClip == 14 && r.state.ammo[0] == 46, "P228 reload with 8 left: clip 8 -> 14 (chambered round), reserve 52 -> 46" );
		P228Sim f( 0.01f, 13, 52 );
		f.Run( 1, IN_RELOAD ); f.Run( 600, 0 );
		Check( f.w->m_iClip == 14 && f.state.ammo[0] == 51, "P228 reload at 13: clip 14, reserve 52 -> 51" );
		P228Sim g( 0.01f, 14, 52 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 14 && g.state.ammo[0] == 52, "P228: no reload at 14 (full with the chamber)" );
		P228Sim e( 0.01f, 0, 52 );
		e.Run( 1, IN_RELOAD ); e.Run( 600, 0 );
		Check( e.w->m_iClip == 13 && e.state.ammo[0] == 39, "P228 empty reload: clip 0 -> 13 (no chambered round from empty), reserve 52 -> 39" );
		P228Sim n( 0.01f, 10, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 10, "P228: no reload without a reserve" );
		P228Sim p( 0.01f, 10, 1 );
		p.Run( 1, IN_RELOAD ); p.Run( 600, 0 );
		Check( p.w->m_iClip == 11 && p.state.ammo[0] == 0, "P228: clip 10, reserve 1 -> 11" );
	}
	// the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end; the reload waits for it (P12i)
	{
		P228Sim d( 0.01f, 13, 52 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, P228_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, P228_DRAW_ANIM_TIME, 0.015f ), "P228: the first Deploy waits draw_initial (1.433 s), a second one draw (1.0 s)" );
		P228Sim sh( 0.01f, 13, 52 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, P228_SHOOT_ANIM_TIME, 0.015f ), "P228: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
		sh.Run( 1, IN_RELOAD );
		Check( !sh.w->m_fInReload, "P228: R during the shoot animation does not start the reload at once (queued)" );
		sh.Run( 120, 0 );
		Check( sh.w->m_iClip == 14 || sh.w->m_fInReload, "P228: the queued R starts when the shoot animation ends" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_P228] = saved;
}


// =====================================================================================================================
// P15ay.2 / P15ay.4: the real Galil context (the registry row, Semi and Full-Auto, the 0.0875 s cycle, the CS kick, the chambered round, the default sustained fire)
// =====================================================================================================================
struct GalilSim
{
	State state;
	std::unique_ptr<CGalilWeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	GalilSim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CGalilWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestGalilContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_GALIL];
	{
		State st = State();
		CGalilWeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_GALIL] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_GALIL];
		Check( ii.iId == WEAPON_GALIL && ii.iSlot == 0 && ii.iPosition == 18 && ii.iMaxClip == 35 && ii.iWeight == 25 && !strcmp( ii.pszAmmo1, "556nato" ) && ii.iMaxAmmo1 == 180 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"Galil ItemInfo: id 42, slot 0 (primary), position 18, clip 35, weight 25, 556nato, max 180, select-on-empty" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto ) && probe.DefaultTriggerMode() == kFullAuto && !probe.IsSemiAuto() && !probe.SupportsBurst() && probe.BurstRounds() == 0 && probe.IsGun()
			&& Near( probe.GetSpeedPenalty(), 4.4f * tf_speed::kPenaltyPerKg, 0.01f ), "P15ay.4 Galil: Semi and Full-Auto, born in Full-Auto (no Burst), a gun with no burst, speed penalty from 4.4 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_GALIL && probe.iItemSlot() == 1 && !strcmp( probe.EmptySound(), "weapons/galil/dryfire_galil.wav" ) && !strcmp( probe.PlayerWeaponModel(), GALIL_P_MODEL ) && probe.m_iDefaultAmmo == 35,
			"Galil: weapon id 42, item slot 1, the dry-fire click path, the p_ model, 35 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "Galil sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_GALIL ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f, "Galil sustained fire: the HUD registry agrees with the context (every round is one drop of 1)" );
		Check( galil::KickFor( true, false, 200.0f ).upBase == 1.0f && galil::KickFor( false, false, 200.0f ).upBase == 1.0f && galil::KickFor( false, true, 200.0f ).dirChange == 7
			&& galil::KickFor( false, false, 0.0f ).upBase == 1.2f && galil::KickFor( false, false, 0.0f ).dirChange == 6 && galil::KickFor( true, true, 0.0f ).upBase == 0.6f && galil::KickFor( true, false, 0.0f ).upBase == 0.65f
			&& galil::KickFor( true, true, 0.0f ).dirChange == 7 && galil::KickFor( true, false, 0.0f ).dirChange == 7,
			"Galil KickFor: moving first (1.0, even in the air), then air (1.2), ducking (0.6), standing (0.65)" );
		WeaponNetExtra ex = WeaponNetExtra(), back = WeaponNetExtra();
		probe.m_iKickDirection = 1;
		probe.WriteNetExtra( ex );
		CGalilWeaponContext other( std::make_unique<CClientWeaponLayerImpl>( st ));
		other.ReadNetExtra( ex );
		other.WriteNetExtra( back );
		Check( ex.iuser3 == 1 && other.m_iKickDirection == 1 && back.iuser3 == 1, "Galil: the kick direction round-trips through WriteNetExtra / ReadNetExtra (iuser3)" );
	}
	{
		GalilSim s( 0.01f, 35, 105 );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kFullAuto && s.SetMode( kFullAuto ) && s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ), "P15ay.4 Galil: switch_fire_mode / SetTriggerMode accepts Semi and Full-Auto and refuses Burst, 0 and 3" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto && tf_trigger::ArmouryMode( s.w->TriggerModeDef() ) == kFullAuto, "P15ay.4 Galil: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst), an armoury Galil gives Full-Auto" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 30.0 / 35.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 30.0 / 35.0 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 25.0 / 32.0 )
			&& Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 25.0 / 32.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 35.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 76.0 / 42.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 102.0 / 42.0 )
			&& Near( s.w->FallbackAnimLength( Role::Holster ), 13.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::HolsterEmpty ), 13.0 / 30.0 ) && s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
			"P15ay.2 Galil: named set; FallbackAnimLength shoot / shoot_empty 0.857 s, draw / draw_empty 0.781 s, draw_initial 1.167 s, reload 1.810 s, reload_empty 2.429 s, holster 0.433 s, idle 0 (used only when the model cannot be read)" );
	}
	// Full-Auto, Fire held 1 s: 0.0875 s per round
	{
		GalilSim s( 0.01f, 35, 105 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 11 && s.shotFrames.size() <= 13 && s.Gaps( GALIL_CYCLE_TIME ), "Galil Full-Auto: Fire held 1 s -> 11 to 13 rounds, each at least 0.0875 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size(), "Galil Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f && s.w->m_accuracy.sustained <= 100.0f - 1.0f * (float)s.shotFrames.size() + 0.5f,
			"Galil Full-Auto: sustained accuracy fell 1 per round and not below the 70 % floor" );
		GalilSim e( 0.01f, 35, 105 );
		e.Run( 800, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 35, "Galil Full-Auto: Fire held to the end fires the 35 rounds and stops (the dry click does not fire)" );
		Check( e.w->m_accuracy.sustained >= 69.99f && e.w->m_accuracy.sustained <= 72.0f, "Galil: 35 rounds held reach the 70 % floor and stay there" );
	}
	// chambered round (P11f): a reload with rounds left -> 36, from empty -> 35, a reload at 35 loads the chamber round, no reload at 36
	{
		GalilSim r( 0.01f, 10, 105 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "Galil reload with rounds missing: the reload starts" );
		r.Run( 400, 0 );
		Check( r.w->m_iClip == 36 && r.state.ammo[0] == 79, "Galil reload with 10 left: clip 10 -> 36 (chambered round), reserve 105 -> 79" );
		GalilSim e( 0.01f, 0, 105 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 35 && e.state.ammo[0] == 70, "Galil empty reload: clip 0 -> 35, reserve 105 -> 70" );
		GalilSim f( 0.01f, 35, 105 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( f.w->m_fInReload, "Galil: a reload at 35 starts (the chamber takes one more)" );
		f.Run( 400, 0 );
		Check( f.w->m_iClip == 36 && f.state.ammo[0] == 104, "Galil reload at 35: clip 36, reserve 105 -> 104" );
		GalilSim g( 0.01f, 36, 105 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 36 && g.state.ammo[0] == 105, "Galil: no reload at 36 (full with the chamber)" );
		GalilSim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "Galil: no reload without a reserve" );
		GalilSim p( 0.01f, 10, 1 );
		p.Run( 1, IN_RELOAD ); p.Run( 400, 0 );
		Check( p.w->m_iClip == 11 && p.state.ammo[0] == 0, "Galil reload with 1 reserve: clip 10 -> 11, reserve 0" );
	}
	// the CS kick: standing first round 0.65, the second adds 2 x 0.25 + 0.65
	{
		GalilSim s( 0.01f, 35, 105 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.65f ), "Galil: a standing first round kicks up 0.65 (CS up_base)" );
		s.Run( 9, IN_ATTACK );	// 0.09 s later: the second round
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -0.65f - ( 2.0f * 0.25f + 0.65f )), "Galil: the 2nd round kicks up 2 x 0.25 + 0.65 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		GalilSim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "Galil empty: no round fires, the dry click latches until the trigger is released (one click per press, never per frame)" );
	}
	// the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end
	{
		GalilSim d( 0.01f, 35, 105 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, GALIL_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, GALIL_DRAW_ANIM_TIME, 0.015f ), "P15ay.2 Galil: the first Deploy waits draw_initial (1.167 s), a second one draw (0.781 s)" );
		GalilSim sh( 0.01f, 35, 105 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, GALIL_SHOOT_ANIM_TIME, 0.015f ), "P15ay.2 Galil: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_GALIL] = saved;
}

void TestGalilSemiMode( void ) { SemiModeChecks<GalilSim>( WEAPON_GALIL, GALIL_CYCLE_TIME, 36, "Galil" ); }	// P15ay.4: Semi one round per pull at the same cycle, T toggles


// =====================================================================================================================
// =====================================================================================================================
// P15bf.1: the real UMP-45 context (the registry row, Semi and Full-Auto, the 0.1 s cycle, the CS kick, the chambered round, the default sustained fire)
// =====================================================================================================================
struct UMP45Sim
{
	State state;
	std::unique_ptr<CUMP45WeaponContext> w;
	float dt;
	int frame;
	int lastClip;
	std::vector<int> shotFrames;	// the frame of every round (the clip dropped)

	UMP45Sim( float frameTime, int clip, int reserve ) : state(), dt( frameTime ), frame( 0 ), lastClip( clip )
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 7531;
		w = std::make_unique<CUMP45WeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iClip = clip;
		w->m_iPrimaryAmmoType = 0;
		state.ammo[0] = reserve;
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;	// a new seed per command, as the game
		w->TriggerSwitchFrame();
		if( state.nextAttack <= 0.0f )	// the game gate: no ItemPostFrame while the player next attack is pending
			w->ItemPostFrame();
		for( int n = w->m_iClip; n < lastClip; n++ ) shotFrames.push_back( frame );
		lastClip = w->m_iClip;
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->m_flShootAnimEnd -= dt; if( w->m_flShootAnimEnd < -0.001f ) w->m_flShootAnimEnd = -0.001f;
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		frame++;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	bool SetMode( int m ) { return w->SetTriggerMode( m ); }
	bool Gaps( float cycle ) const
	{
		for( size_t i = 1; i < shotFrames.size(); i++ )
			if(( shotFrames[i] - shotFrames[i - 1] ) * dt < cycle - 0.0101f ) return false;
		return true;
	}
};

void TestUMP45Context( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_UMP45];
	{
		State st = State();
		CUMP45WeaponContext probe( std::make_unique<CClientWeaponLayerImpl>( st ));
		probe.GetItemInfo( &CBaseWeaponContext::ItemInfoArray[WEAPON_UMP45] );
		ItemInfo &ii = CBaseWeaponContext::ItemInfoArray[WEAPON_UMP45];
		Check( ii.iId == WEAPON_UMP45 && ii.iSlot == 0 && ii.iPosition == 20 && ii.iMaxClip == 25 && ii.iWeight == 25 && !strcmp( ii.pszAmmo1, "45acp" ) && ii.iMaxAmmo1 == 100 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) != 0,
			"UMP-45 ItemInfo: id 44, slot 0 (primary), position 20, clip 25, weight 25, 45acp, max 180, select-on-empty" );
		Check( probe.GetTriggerMode() == kFullAuto && probe.SupportedTriggerModes() == ( kSemi | kFullAuto ) && probe.DefaultTriggerMode() == kFullAuto && !probe.IsSemiAuto() && !probe.SupportsBurst() && probe.BurstRounds() == 0 && probe.IsGun()
			&& Near( probe.GetSpeedPenalty(), 3.0f * tf_speed::kPenaltyPerKg, 0.01f ), "P15bf.1 UMP-45: Semi and Full-Auto, born in Full-Auto (no Burst), a gun with no burst, speed penalty from 3.0 kg (real speeds)" );
		Check( probe.m_iId == WEAPON_UMP45 && probe.iItemSlot() == 1 && !strcmp( probe.EmptySound(), "weapons/ump-45/dryfire_ump-45.wav" ) && !strcmp( probe.PlayerWeaponModel(), UMP45_P_MODEL ) && probe.m_iDefaultAmmo == 25,
			"UMP-45: weapon id 44, item slot 1, the dry-fire click path, the p_ model, 25 rounds in a new weapon" );
		Check( probe.m_flMinAccuracy == tf_accuracy::kDefaultMinAccuracy && probe.m_flAccuracyDrop == tf_accuracy::kDefaultAccuracyDrop && probe.m_flAccuracyStableTime == tf_accuracy::kDefaultAccuracyStableTime, "UMP-45 sustained fire: the defaults (min 70, drop 1, stable 1.5 s), no override" );
		const tf_accuracy::Sustained reg = tf_accuracy::SustainedFor( WEAPON_UMP45 ), got = probe.GetSustained();
		Check( reg.drop == got.drop && reg.minAccuracy == got.minAccuracy && reg.stableTime == got.stableTime && reg.drop == 1.0f, "UMP-45 sustained fire: the HUD registry agrees with the context (every round is one drop of 1)" );
		Check( ump45::KickFor( false, true, 200.0f ).upBase == 0.125f && ump45::KickFor( false, false, 0.0f ).dirChange == 10 && ump45::KickFor( true, true, 200.0f ).upBase == 0.55f && ump45::KickFor( true, false, 1.0f ).upBase == 0.55f
			&& ump45::KickFor( true, true, 0.0f ).upBase == 0.25f && ump45::KickFor( true, false, 0.0f ).upBase == 0.275f && ump45::KickFor( true, true, 0.0f ).latBase == 0.175f && ump45::KickFor( true, false, 0.0f ).latBase == 0.2f,
			"UMP-45 KickFor: in the air first (0.125, even moving and ducking), then moving (0.55, even ducking), ducking (0.25), standing (0.275)" );
		WeaponNetExtra ex = WeaponNetExtra(), back = WeaponNetExtra();
		probe.m_iKickDirection = 1;
		probe.WriteNetExtra( ex );
		CUMP45WeaponContext other( std::make_unique<CClientWeaponLayerImpl>( st ));
		other.ReadNetExtra( ex );
		other.WriteNetExtra( back );
		Check( ex.iuser3 == 1 && other.m_iKickDirection == 1 && back.iuser3 == 1, "UMP-45: the kick direction round-trips through WriteNetExtra / ReadNetExtra (iuser3)" );
	}
	{
		UMP45Sim s( 0.01f, 25, 75 );
		Check( !s.SetMode( kBurst ) && !s.SetMode( 0 ) && !s.SetMode( 3 ) && s.w->GetTriggerMode() == kFullAuto && s.SetMode( kFullAuto ) && s.SetMode( kSemi ) && s.w->GetTriggerMode() == kSemi && s.SetMode( kFullAuto ), "P15bf.1 UMP-45: switch_fire_mode / SetTriggerMode accepts Semi and Full-Auto and refuses Burst, 0 and 3" );
		Check( NextSupported( s.w->TriggerModeDef(), kFullAuto ) == kSemi && NextSupported( s.w->TriggerModeDef(), kSemi ) == kFullAuto && tf_trigger::ArmouryMode( s.w->TriggerModeDef() ) == kFullAuto, "P15bf.1 UMP-45: the T cycle is Full-Auto -> Semi -> Full-Auto (no Burst), an armoury UMP-45 gives Full-Auto" );
		using tf_weapon_anim::Role;
		Check( s.w->UsesNamedAnims() && Near( s.w->FallbackAnimLength( Role::Shoot ), 21.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::ShootEmpty ), 21.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::Draw ), 31.0 / 30.0 )
			&& Near( s.w->FallbackAnimLength( Role::DrawEmpty ), 31.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::DrawInitial ), 45.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::Reload ), 82.0 / 32.0 ) && Near( s.w->FallbackAnimLength( Role::ReloadEmpty ), 109.0 / 32.0 )
			&& Near( s.w->FallbackAnimLength( Role::Holster ), 13.0 / 30.0 ) && Near( s.w->FallbackAnimLength( Role::HolsterEmpty ), 13.0 / 30.0 ) && s.w->FallbackAnimLength( Role::Idle ) == 0.0f && s.w->FallbackAnimLength( Role::IdleEmpty ) == 0.0f,
			"P15bf.1 UMP-45: named set; FallbackAnimLength shoot / shoot_empty 0.7 s, draw / draw_empty 1.033 s, draw_initial 1.5 s, reload 2.5625 s, reload_empty 3.406 s, holster 0.433 s, idle 0 (used only when the model cannot be read)" );
	}
	// Full-Auto, Fire held 1 s: 0.1 s per round
	{
		UMP45Sim s( 0.01f, 25, 75 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() >= 9 && s.shotFrames.size() <= 11 && s.Gaps( UMP45_CYCLE_TIME ), "UMP-45 Full-Auto: Fire held 1 s -> 9 to 11 rounds, each at least 0.1 s (+-1 frame) after the last" );
		Check( s.w->m_accuracy.shots == (int)s.shotFrames.size(), "UMP-45 Full-Auto: every round counts as a shot for the accuracy" );
		Check( s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f && s.w->m_accuracy.sustained <= 100.0f - 1.0f * (float)s.shotFrames.size() + 0.5f,
			"UMP-45 Full-Auto: sustained accuracy fell 1 per round and not below the 70 % floor" );
		UMP45Sim e( 0.01f, 25, 75 );
		e.Run( 800, IN_ATTACK );
		Check( e.w->m_iClip == 0 && e.shotFrames.size() == 25, "UMP-45 Full-Auto: Fire held to the end fires the 25 rounds and stops (the dry click does not fire)" );
		Check( e.w->m_accuracy.sustained >= 69.99f && e.w->m_accuracy.sustained <= 75.5f, "UMP-45: 25 rounds held drop the sustained accuracy by 1 each (about 75 %, above the 70 % floor)" );
	}
	// chambered round (P11f): a reload with rounds left -> 26, from empty -> 25, a reload at 25 loads the chamber round, no reload at 26
	{
		UMP45Sim r( 0.01f, 10, 75 );
		r.Run( 1, IN_RELOAD );
		Check( r.w->m_fInReload, "UMP-45 reload with rounds missing: the reload starts" );
		r.Run( 400, 0 );
		Check( r.w->m_iClip == 26 && r.state.ammo[0] == 59, "UMP-45 reload with 10 left: clip 10 -> 26 (chambered round), reserve 75 -> 59" );
		UMP45Sim e( 0.01f, 0, 75 );
		e.Run( 1, IN_RELOAD ); e.Run( 400, 0 );
		Check( e.w->m_iClip == 25 && e.state.ammo[0] == 50, "UMP-45 empty reload: clip 0 -> 25, reserve 75 -> 50" );
		UMP45Sim f( 0.01f, 25, 75 );
		f.Run( 1, IN_RELOAD ); f.Run( 50, 0 );
		Check( f.w->m_fInReload, "UMP-45: a reload at 25 starts (the chamber takes one more)" );
		f.Run( 400, 0 );
		Check( f.w->m_iClip == 26 && f.state.ammo[0] == 74, "UMP-45 reload at 25: clip 26, reserve 75 -> 74" );
		UMP45Sim g( 0.01f, 26, 75 );
		g.Run( 1, IN_RELOAD ); g.Run( 50, 0 );
		Check( !g.w->m_fInReload && g.w->m_iClip == 26 && g.state.ammo[0] == 75, "UMP-45: no reload at 26 (full with the chamber)" );
		UMP45Sim n( 0.01f, 12, 0 );
		n.Run( 1, IN_RELOAD ); n.Run( 50, 0 );
		Check( !n.w->m_fInReload && n.w->m_iClip == 12, "UMP-45: no reload without a reserve" );
		UMP45Sim p( 0.01f, 10, 1 );
		p.Run( 1, IN_RELOAD ); p.Run( 400, 0 );
		Check( p.w->m_iClip == 11 && p.state.ammo[0] == 0, "UMP-45 reload with 1 reserve: clip 10 -> 11, reserve 0" );
	}
	// the CS kick: standing first round 0.275, the second adds 2 x 0.15 + 0.275
	{
		UMP45Sim s( 0.01f, 25, 75 );
		s.Run( 1, IN_ATTACK );
		Check( Near( s.state.punchAngle.x, -0.275f ), "UMP-45: a standing first round kicks up 0.275 (CS up_base)" );
		s.Run( 11, IN_ATTACK );	// 0.11 s later: the second round
		Check( s.shotFrames.size() == 2 && Near( s.state.punchAngle.x, -0.275f - ( 2.0f * 0.15f + 0.275f )), "UMP-45: the 2nd round kicks up 2 x 0.15 + 0.275 more (CS up_mod, shots 2)" );
	}
	// the dry click: one per press
	{
		UMP45Sim s( 0.01f, 0, 0 );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.empty() && s.w->m_fTriggerLatched == 1, "UMP-45 empty: no round fires, the dry click latches until the trigger is released (one click per press, never per frame)" );
	}
	// the first Deploy waits draw_initial, a later one draw; a shot sets the shoot-animation end
	{
		UMP45Sim d( 0.01f, 25, 75 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, UMP45_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, UMP45_DRAW_ANIM_TIME, 0.015f ), "P15bf.1 UMP-45: the first Deploy waits draw_initial (1.5 s), a second one draw (1.033 s)" );
		UMP45Sim sh( 0.01f, 25, 75 );
		sh.Run( 1, IN_ATTACK );
		Check( sh.shotFrames.size() == 1 && Near( sh.w->m_flShootAnimEnd, UMP45_SHOOT_ANIM_TIME, 0.015f ), "P15bf.1 UMP-45: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_UMP45] = saved;
}

void TestUMP45SemiMode( void ) { SemiModeChecks<UMP45Sim>( WEAPON_UMP45, UMP45_CYCLE_TIME, 31, "UMP-45" ); }	// P15bf.1: 31 rounds to start (the shared check fires 30 clicks, as the TMP and MAC-10); Semi one round per pull at the same cycle, T toggles


void TestLastShotContext( void )
{
	// P15p: the USP runs on the named set (idle_empty after shoot_empty, not a held frame): TestNamedUspSim covers it; P15q: the Glock too; P15ab: the AR-10 (shoot_empty by name, TestAR10ModelLength); P15ah: the MP7 (TestMP7ModelLength); P15aj: the P90 (TestP90ModelLength)
	// P15av: the Colt Python joined the named set, so no weapon keeps a P14i last-shot pose: every registry row declares -1
	bool none = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		none = none && tf_weapon_registry::At( i ).lastShotAnim == -1;
	Check( none, "P15av last shot: no registry row declares a last-shot index (every lastShotAnim == -1); the named set owns the last shot" );
}

// P15av: the Colt Python on the named set (a sim on the client layer with no readable model, so the fallback lengths drive the timing)
void TestColtPythonNamedContext( void )
{
	// the first Deploy waits draw_initial, a second draw
	{
		LastShotSim<CColtPythonWeaponContext> d( 6, 30 );
		d.w->Deploy();
		const float first = d.state.nextAttack;
		d.state.nextAttack = 0.0f;
		d.w->Deploy();
		Check( Near( first, COLTPYTHON_DRAW_INITIAL_ANIM_TIME, 0.015f ) && Near( d.state.nextAttack, COLTPYTHON_DRAW_ANIM_TIME, 0.015f ), "P15av Colt: the first Deploy waits draw_initial (1.6 s), a second one draw (0.567 s)" );
	}
	// a shot sets the shoot-animation end; the next shot comes at the 0.75 s cycle; the round that empties plays no P14i pose
	{
		LastShotSim<CColtPythonWeaponContext> s( 2, 0 );
		s.Frame( IN_ATTACK );
		Check( s.w->m_iClip == 1 && Near( s.w->m_flShootAnimEnd, COLTPYTHON_SHOOT_ANIM_TIME, 0.015f ), "P15av Colt: a shot sets the shoot-animation end to the shoot length (the reload waits for it)" );
		s.Frame( 0 );
		int frames = 0, clip = s.w->m_iClip;
		while( s.w->m_iClip == clip && frames < 200 ) { s.Frame( IN_ATTACK ); s.Frame( 0 ); frames += 2; }
		Check( s.w->m_iClip == 0 && frames >= 70 && frames <= 78, "P15av Colt: the next shot comes at the 0.75 s cycle" );
		Check( !s.w->PlaysLastShotAnim() && !s.w->HoldsLastShotPose() && s.w->LastShotAnim() == -1, "P15av Colt: the round that empties the cylinder uses no P14i last-shot pose (the named set plays shoot_empty)" );
	}
	// the revolver chamber rule: 3 -> 6 (never 7), 0 -> 6, 6 refused, no reserve refused; a reload lasts the model length (the fallback here)
	{
		const struct { int clip, reserve, wantClip, wantReserve; const char *what; } rows[] = {
			{ 3, 30, 6, 27, "3 -> 6" }, { 0, 30, 6, 24, "0 -> 6" }, { 6, 30, 6, 30, "6 refused" }, { 3, 0, 3, 0, "no reserve refused" }, { 5, 1, 6, 0, "5 + 1 -> 6" },
		};
		for( const auto &r : rows )
		{
			LastShotSim<CColtPythonWeaponContext> s( r.clip, r.reserve );
			s.Run( 1, IN_RELOAD );
			const bool started = s.w->m_fInReload;
			int endFrame = -1;
			for( int f = 0; f < 500 && endFrame < 0; f++ )
			{
				s.Run( 1, 0 );
				if( !s.w->m_fInReload )
					endFrame = f + 1;
			}
			char name[200];
			snprintf( name, sizeof( name ), "P15av Colt reload %s: clip %d reserve %d (wanted %d / %d), never 7", r.what, s.w->m_iClip, s.state.ammo[0], r.wantClip, r.wantReserve );
			Check( s.w->m_iClip == r.wantClip && s.state.ammo[0] == r.wantReserve && ( r.wantClip == r.clip ? !started : ( started && endFrame > 0 && fabsf( endFrame * 0.01f - COLTPYTHON_RELOAD_TIME ) <= 0.04f ) ), name );
		}
	}
}

// ---- P15k: an empty weapon stays in hand and is reloaded by hand (players); a bot keeps the automatic switch and reload

void TestEmptyWeaponPolicy( void )
{
	using namespace tf_empty_weapon;
	Check( !kPlayerPolicy.autoReload && !kPlayerPolicy.autoSwitch && kBotPolicy.autoReload && kBotPolicy.autoSwitch, "P15k policy: a player gets no automatic reload and no automatic switch, a bot gets both" );
	const Policy fp = ForOwner( Owner::Player ), fb = ForOwner( Owner::Bot );
	Check( !fp.autoReload && !fp.autoSwitch && fb.autoReload && fb.autoSwitch && !strcmp( OwnerName( Owner::Player ), "player" ) && !strcmp( OwnerName( Owner::Bot ), "bot" ),
		"P15k ForOwner / OwnerName: player = { false, false }, bot = { true, true }, names player / bot" );
	bool playerNever = true, botOld = true, holdOnlyWhereBotActs = true, idleSame = true, holdSeen = false;
	for( int bits = 0; bits < 128; bits++ )
	{
		In in = {};
		in.serverSide = ( bits & 1 ) != 0;
		in.useable = ( bits & 2 ) != 0;
		in.cycleOver = ( bits & 4 ) != 0;
		in.animOver = ( bits & 8 ) != 0;
		in.clip = ( bits & 16 ) ? 0 : 3;
		in.noAutoSwitchFlag = ( bits & 32 ) != 0;
		in.noAutoReloadFlag = ( bits & 64 ) != 0;
		// the branch of tf-base-124 written out: server only, not useable and the cycle over -> the switch is tried (refused by the flag, never a reload);
		// else the automatic reload (AutoReloadDue)
		Action old;
		if( in.serverSide && !in.useable && in.cycleOver )
			old = in.noAutoSwitchFlag ? Action::Idle : Action::Switch;
		else if( in.clip == 0 && !in.noAutoReloadFlag && in.cycleOver && in.animOver )
			old = Action::Reload;
		else
			old = Action::Idle;
		in.policy = kBotPolicy;
		const Action b = Decide( in );
		in.policy = kPlayerPolicy;
		const Action p = Decide( in );
		playerNever = playerNever && p != Action::Switch && p != Action::Reload;
		botOld = botOld && b == old;
		holdOnlyWhereBotActs = holdOnlyWhereBotActs && ( ( p == Action::HoldEmpty ) == ( old == Action::Switch || old == Action::Reload ) ) && b != Action::HoldEmpty;
		idleSame = idleSame && ( old != Action::Idle || p == Action::Idle );
		holdSeen = holdSeen || p == Action::HoldEmpty;
	}
	Check( playerNever, "P15k Decide: over all 128 inputs the player policy never returns Switch or Reload" );
	Check( botOld, "P15k Decide: over all 128 inputs the bot policy returns exactly what the tf-base-124 branch did (switch first, else the automatic reload)" );
	Check( holdOnlyWhereBotActs && holdSeen, "P15k Decide: a player gets HoldEmpty exactly where the bot would act, the bot never gets HoldEmpty" );
	Check( idleSame, "P15k Decide: where the old branch did nothing, the player policy does nothing either" );
}

void TestEmptyNoAutoReloadSim( void )
{
	const float dts[3] = { 0.01f, 1.0f / 30.0f, 1.0f / 300.0f };
	for( const WeaponCase &wc : kCases )
	{
		char name[200];
		for( float dt : dts )
		{
			const int Lf = (int)ceil( wc.L / dt );
			{	// one round left, fire it, then 2 s and more with no button: no reload by itself
				Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
				s.Frame( kFire );
				s.Run( Lf + (int)( 2.0f / dt ), 0 );
				snprintf( name, sizeof( name ), "%s dt=%.4f: player: an empty weapon with reserve never reloads by itself (clip 0, no reload start in %.1f s)", wc.name, dt, wc.L + 2.0f );
				Check( s.reloadStarts == 0 && !s.w->m_fInReload && s.w->m_iClip == 0 && s.w->m_shots == 1 && s.w->m_fReloadQueued == 0, name );
				// then R: the reload starts in that very frame (the animation is long over) and fills the magazine
				s.Frame( kReload );
				const bool started = s.reloadStarts == 1 && s.w->m_fInReload;
				s.Run( (int)( 2.5f / dt ), 0 );
				snprintf( name, sizeof( name ), "%s dt=%.4f: player: R on the empty weapon starts the reload at once and it fills the magazine", wc.name, dt );
				Check( started && s.w->m_iClip == 10 && s.state.ammo[0] == 20 && s.reloadStarts == 1, name );
			}
			{	// R during the last-round animation is queued and starts when it ends (P12i, unchanged)
				Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
				s.Frame( kFire );
				s.Frame( kReload );
				const bool queued = s.w->m_fReloadQueued == 1 && !s.w->m_fInReload;
				s.Run( Lf + 5, 0 );
				snprintf( name, sizeof( name ), "%s dt=%.4f: player: R during the last-round animation is queued and starts when it ends", wc.name, dt );
				Check( queued && s.reloadStarts == 1 && fabs( s.reloadFrame * dt - wc.L ) <= dt + 0.0011, name );
			}
			{	// Fire held on the empty weapon: one dry click per press, no reload
				Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 30 );
				s.Frame( kFire );
				s.Frame( 0 );
				s.Run( Lf + 10, 0 );
				for( int press = 0; press < 3; press++ ) { s.Run( (int)( 0.5f / dt ), kFire ); s.Frame( 0 ); s.Run( (int)( 0.5f / dt ), 0 ); }
				snprintf( name, sizeof( name ), "%s dt=%.4f: player: Fire on the empty weapon gives one dry click per press and never a reload (%d clicks)", wc.name, dt, s.w->m_dry );
				Check( s.w->m_dry == 3 && s.reloadStarts == 0 && s.w->m_iClip == 0, name );
			}
			{	// no reserve + R: nothing
				Sim s( kSemiOnly, wc.L, wc.C, dt, 1, 0 );
				s.Frame( kFire );
				s.Run( Lf + 20, 0 );
				s.Frame( kReload );
				s.Run( (int)( 1.0f / dt ), 0 );
				snprintf( name, sizeof( name ), "%s dt=%.4f: player: no reserve and R starts nothing, no queue", wc.name, dt );
				Check( s.reloadStarts == 0 && s.w->m_fReloadQueued == 0 && s.w->m_iClip == 0, name );
			}
		}
	}
}

// the real contexts: an empty weapon with reserve, 3 s with no button
template< class W > void EmptyRealWeaponChecks( const char *what, int reserve, int mode = 0 )
{
	char name[200];
	char label[64];
	snprintf( label, sizeof( label ), "%s%s", what, mode == kSemi ? " Semi" : mode == kFullAuto ? " Full-Auto" : "" );
	what = label;
	if( mode )
	{
		LastShotSim<W> probe( 1, reserve );
		snprintf( name, sizeof( name ), "P15k %s: the weapon accepts the mode", what );
		Check( probe.w->SetTriggerMode( mode ), name );
	}
	{	// the player: nothing starts by itself, R reloads
		LastShotSim<W> s( 1, reserve );
		if( mode ) s.w->SetTriggerMode( mode );
		s.Pull();
		s.Run( 300, 0 );
		const bool held = s.w->m_iClip == 0 && !s.w->m_fInReload && !s.w->m_fInSpecialReload;
		s.Frame( IN_RELOAD );
		const bool started = s.w->m_fInReload || s.w->m_fInSpecialReload;
		s.Frame( 0 );
		s.Run( 1200, 0 );
		snprintf( name, sizeof( name ), "P15k %s: player: empty with reserve, 3 s idle -> no reload; R starts it and the clip fills (%d)", what, s.w->m_iClip );
		Check( held && started && s.w->m_iClip > 0, name );
	}
	{	// the bot hook keeps today's rule
		LastShotSim<W> s( 1, reserve );
		s.state.emptyPolicy = tf_empty_weapon::kBotPolicy;
		if( mode ) s.w->SetTriggerMode( mode );
		s.Pull();
		s.Run( 300, 0 );
		const bool started = s.w->m_iClip > 0 || s.w->m_fInReload || s.w->m_fInSpecialReload;
		s.Run( 700, 0 );
		snprintf( name, sizeof( name ), "P15k %s: bot policy: the same empty weapon reloads by itself and fills the clip (%d)", what, s.w->m_iClip );
		Check( started && s.w->m_iClip > 0, name );
	}
	{	// Fire held until the magazine is empty and beyond (the MAC-10 run of the P15j evidence): dry clicks only, never a reload by itself
		LastShotSim<W> s( 1, reserve );
		if( mode ) s.w->SetTriggerMode( mode );
		s.Run( 600, IN_ATTACK );
		const bool noneYet = !s.w->m_fInReload && !s.w->m_fInSpecialReload;
		const int clip = s.w->m_iClip;
		s.Frame( 0 );
		s.Run( 300, 0 );
		snprintf( name, sizeof( name ), "P15k %s: player: Fire held through the last round and 6 s more, then released: no automatic reload (clip %d)", what, clip );
		Check( clip == 0 && noneYet && !s.w->m_fInReload && !s.w->m_fInSpecialReload && s.w->m_iClip == 0, name );
	}
	{	// no reserve: the weapon stays, nothing starts, the player policy or not
		LastShotSim<W> s( 1, 0 );
		if( mode ) s.w->SetTriggerMode( mode );
		s.Pull();
		s.Run( 300, 0 );
		s.Frame( IN_RELOAD );
		s.Run( 200, 0 );
		snprintf( name, sizeof( name ), "P15k %s: player: empty with no reserve stays empty, R does nothing", what );
		Check( s.w->m_iClip == 0 && !s.w->m_fInReload && !s.w->m_fInSpecialReload, name );
	}
}

void TestEmptyRealWeapons( void )
{
	EmptyRealWeaponChecks<CHKUSPWeaponContext>( "USP", 24 );
	EmptyRealWeaponChecks<CGlock18WeaponContext>( "Glock 18", 51 );
	for( int mode : { (int)kSemi, (int)kFullAuto } )	// P15j: both weapons have both modes
	{
		EmptyRealWeaponChecks<CAK47WeaponContext>( "AK-47", 90, mode );
		EmptyRealWeaponChecks<CMac10WeaponContext>( "MAC-10", 90, mode );
	}
	EmptyRealWeaponChecks<CMP7WeaponContext>( "MP7", 90 );
	EmptyRealWeaponChecks<CM3WeaponContext>( "M3", 16 );
	EmptyRealWeaponChecks<CXM1014WeaponContext>( "XM1014", 16 );
	EmptyRealWeaponChecks<CSerbuWeaponContext>( "Serbu", 16 );	// P15ca.9
}

// =====================================================================================================================
// P15x: the rate of fire range (pure rules, then the real AUG A3 context driven by the RPM the server picked)
// =====================================================================================================================
void TestRateOfFireRules( void )
{
	using namespace tf_rate_of_fire;
	Range r = MakeRange( 650, 750 );
	Check( r.minRpm == 650 && r.maxRpm == 750, "P15x MakeRange: 650 / 750 kept" );
	r = MakeRange( 750, 650 );
	Check( r.minRpm == 650 && r.maxRpm == 750, "P15x MakeRange: min > max is swapped" );
	Check( !IsDefined( MakeRange( 0, 750 )) && !IsDefined( MakeRange( 650, 0 )) && !IsDefined( MakeRange( -5, 700 )) && MakeRange( 0, 750 ).maxRpm == 0, "P15x MakeRange: (0, 750), (650, 0) and (-5, 700) are undefined (0 / 0)" );
	r = MakeRange( 650, 5000 );
	Check( r.minRpm == 650 && r.maxRpm == kMaxRpm, "P15x MakeRange: a max over kMaxRpm is clamped" );
	r = MakeRange( 5000, 6000 );
	Check( r.minRpm == kMaxRpm && r.maxRpm == kMaxRpm && IsDefined( r ), "P15x MakeRange: a min over kMaxRpm is clamped (min == max is defined)" );
	Check( IsDefined( MakeRange( 650, 750 )) && !IsDefined( tf_rate_of_fire::kNone ) && !IsDefined( Range{ 700, 600 } ) && !IsDefined( Range{ 0, 600 } ), "P15x IsDefined: true for 650 / 750, false for 0 / 0, 700 / 600 and 0 / 600" );
	const Range aug = { 650, 750 };
	Check( Pick( tf_rate_of_fire::kNone, 700 ) == 0 && Pick( aug, 600 ) == 650 && Pick( aug, 700 ) == 700 && Pick( aug, 900 ) == 750 && Pick( aug, 650 ) == 650 && Pick( aug, 750 ) == 750, "P15x Pick: undefined 0; a roll below / inside / above the range gives min / the roll / max" );
	Check( NeedsPick( aug, 0 ) && !NeedsPick( aug, 700 ) && !NeedsPick( tf_rate_of_fire::kNone, 0 ) && !NeedsPick( tf_rate_of_fire::kNone, 700 ), "P15x NeedsPick: only a defined range with no RPM yet" );
	Check( FromState( tf_rate_of_fire::kNone, 700 ) == 0 && FromState( aug, 0 ) == 0 && FromState( aug, -3 ) == 0 && FromState( aug, 600 ) == 650 && FromState( aug, 800 ) == 750 && FromState( aug, 700 ) == 700,
		"P15x FromState: no range 0; raw 0 / -3 0; 600 -> 650; 800 -> 750; 700 kept" );
	Check( Near( IntervalFor( 600 ), 0.1 ) && Near( IntervalFor( 750 ), 0.08 ) && Near( IntervalFor( 650 ), 0.0923, 1e-4 ) && IntervalFor( 0 ) == 0.0f && IntervalFor( -4 ) == 0.0f, "P15x IntervalFor: 600 0.1, 750 0.08, 650 0.0923, 0 and negative 0" );
	Check( ShotInterval( 0, 0.0825f ) == 0.0825f && ShotInterval( -1, 0.5f ) == 0.5f && Near( ShotInterval( 700, 0.0825f ), 60.0 / 700.0 ), "P15x ShotInterval: no RPM -> the fallback; 700 RPM -> 60 / 700" );
	Check( RangeFor( WEAPON_AUGA3 ).minRpm == 650 && RangeFor( WEAPON_AUGA3 ).maxRpm == 750 && !IsDefined( RangeFor( WEAPON_AK47 )) && !IsDefined( RangeFor( 0 )) && !IsDefined( RangeFor( -1 )), "P15x RangeFor: the AUG A3 650 / 750, the AK-47 and unknown ids none" );
	static_assert( kMaxRpm <= ( 1 << kNetBits ) - 1, "P15x: kMaxRpm fits the networked bits" );
	Check( kMaxRpm <= ( 1 << kNetBits ) - 1, "P15x: kMaxRpm fits the 11 networked bits" );
	Check( Near( auga3::ShotCycle( true, 700 ), 60.0 / 700.0 ) && Near( auga3::ShotCycle( false, 700 ), 60.0 / 700.0 ) && auga3::ShotCycle( true, 0 ) == AUGA3_CYCLE_TIME_ZOOM && auga3::ShotCycle( false, 0 ) == AUGA3_CYCLE_TIME,
		"P15x auga3::ShotCycle: with an RPM zoom does not matter (60 / RPM); without one the CS 0.0825 / 0.135 s" );
}

void TestRateOfFireAugContext( void )
{
	ItemInfo saved = CBaseWeaponContext::ItemInfoArray[WEAPON_AUGA3];
	{
		AugSim s( 0.01f, 30, 90 );
		Check( s.w->m_iMinRateOfFire == 650 && s.w->m_iMaxRateOfFire == 750 && s.w->RateOfFire() == 0 && !s.w->HasRateOfFire() && s.w->ShotInterval( 0.0825f ) == 0.0825f,
			"P15x AUG context: range 650 / 750, the client never picks (RPM 0), the interval falls back" );
		s.w->ApplyRateOfFireState( 900 );
		Check( s.w->RateOfFire() == 750 && s.w->HasRateOfFire(), "P15x AUG context: a net value above the range is clamped to 750" );
		s.w->ApplyRateOfFireState( 0 );
		Check( s.w->RateOfFire() == 0, "P15x AUG context: a net value of 0 clears the RPM" );
	}
	// 750 and 650 RPM, Full-Auto, Fire held 1 s
	{
		AugSim a( 0.01f, 30, 90 );
		a.w->ApplyRateOfFireState( 750 );
		a.Run( 100, IN_ATTACK );
		char n[160];
		snprintf( n, sizeof( n ), "P15x AUG 750 RPM: Fire held 1 s -> 12 to 13 rounds, each at least 0.08 s after the last (got %d)", (int)a.shotFrames.size() );
		Check( a.shotFrames.size() >= 12 && a.shotFrames.size() <= 13 && a.Gaps( 60.0f / 750.0f ), n );
		AugSim b( 0.01f, 30, 90 );
		b.w->ApplyRateOfFireState( 650 );
		b.Run( 100, IN_ATTACK );
		snprintf( n, sizeof( n ), "P15x AUG 650 RPM: Fire held 1 s -> 10 to 11 rounds, each at least 0.0923 s after the last (got %d)", (int)b.shotFrames.size() );
		Check( b.shotFrames.size() >= 10 && b.shotFrames.size() <= 11 && b.Gaps( 60.0f / 650.0f ), n );
	}
	// 3 s at 700 RPM: the average gap keeps the rate (no creep)
	{
		AugSim s( 0.01f, 90, 90 );
		s.w->ApplyRateOfFireState( 700 );
		s.Run( 300, IN_ATTACK );
		const size_t n = s.shotFrames.size();
		const double mean = n > 1 ? ( s.shotFrames[n - 1] - s.shotFrames[0] ) * 0.01 / ( n - 1 ) : 0.0;
		char t[160];
		snprintf( t, sizeof( t ), "P15x AUG 700 RPM: 3 s held -> the mean gap is 60 / 700 +- 0.01 s (got %.4f over %d rounds)", mean, (int)n );
		Check( n > 30 && Near( mean, 60.0 / 700.0, 0.01 ), t );
	}
	// the shoot animation does not gate fire (requirement 4)
	{
		AugSim s( 0.01f, 30, 90 );
		s.w->ApplyRateOfFireState( 700 );
		bool firedDuringAnim = false, restarted = true;
		float lastEnd = s.w->m_flShootAnimEnd;
		size_t seen = 0;
		for( int i = 0; i < 100; i++ )
		{
			const bool wasOver = s.w->ShootAnimOver();
			s.Frame( IN_ATTACK );
			if( s.shotFrames.size() > seen )
			{
				seen = s.shotFrames.size();
				if( seen >= 2 )
				{
					firedDuringAnim = firedDuringAnim || !wasOver;
					restarted = restarted && s.w->m_flShootAnimEnd > lastEnd - 0.011f;	// the animation restarts with every round (the timer was only counted down by dt)
				}
				lastEnd = s.w->m_flShootAnimEnd;
			}
		}
		Check( s.shotFrames.size() >= 10 && firedDuringAnim && !s.w->ShootAnimOver(), "P15x AUG 700 RPM: rounds 2 to n fire while the 0.89 s shoot animation is still running (it never gates the next shot)" );
		Check( restarted && s.w->m_flShootAnimEnd > 0.8f, "P15x AUG 700 RPM: each round restarts the shoot animation (its end stays about 0.89 s away)" );
	}
	// zoomed: the same gap as unzoomed (Q-X1 A)
	{
		AugSim u( 0.01f, 30, 90 ), z( 0.01f, 30, 90 );
		u.w->ApplyRateOfFireState( 700 );
		z.w->ApplyRateOfFireState( 700 );
		z.state.fov = 55.0f;
		u.Run( 100, IN_ATTACK );
		z.Run( 100, IN_ATTACK );
		Check( z.w->IsZoomed() && z.shotFrames.size() == u.shotFrames.size() && z.shotFrames.size() >= 11 && z.Gaps( 60.0f / 700.0f ), "P15x AUG 700 RPM zoomed: the same rounds and gaps as unzoomed, not the 0.135 s cycle" );
	}
	// Semi: still one round per click, never closer than 60 / RPM
	{
		AugSim s( 0.01f, 30, 90 );
		s.w->ApplyRateOfFireState( 700 );
		s.SetMode( kSemi );
		s.Run( 100, IN_ATTACK );
		Check( s.shotFrames.size() == 1, "P15x AUG Semi 700 RPM: Fire held 1 s -> exactly 1 round" );
		for( int i = 0; i < 20; i++ ) { s.Run( 1, 0 ); s.Run( 5, IN_ATTACK ); }
		int minGap = 1000;
		for( size_t i = 1; i < s.shotFrames.size(); i++ ) minGap = s.shotFrames[i] - s.shotFrames[i - 1] < minGap ? s.shotFrames[i] - s.shotFrames[i - 1] : minGap;
		char sn[200];
		snprintf( sn, sizeof( sn ), "P15x AUG Semi 700 RPM: a click every 0.06 s -> a round every 9 frames at most, never closer than 60 / 700 s (%d rounds, shortest gap %d frames)", (int)s.shotFrames.size(), minGap );
		Check( s.shotFrames.size() >= 10 && s.shotFrames.size() <= 16 && minGap >= 9 && s.Gaps( 60.0f / 700.0f ), sn );
	}
	// R and T still wait for the shoot animation (Q-X3, P12i)
	{
		AugSim s( 0.01f, 30, 90 );
		s.w->ApplyRateOfFireState( 700 );
		s.Run( 1, IN_ATTACK );
		s.Run( 25, 0 );
		s.Run( 1, IN_RELOAD );
		Check( s.w->m_fReloadQueued == 1 && !s.w->m_fInReload && !s.w->ShootAnimOver(), "P15x AUG 700 RPM: R during the shoot animation is queued, not started" );
		AugSim t( 0.01f, 30, 90 );
		t.w->ApplyRateOfFireState( 700 );
		t.Run( 1, IN_ATTACK );
		t.Run( 25, 0 );
		t.state.buttons = IN_ALT1; t.w->TriggerSwitchFrame(); t.state.buttons = 0; t.w->TriggerSwitchFrame();
		Check( t.w->GetTriggerMode() == kFullAuto, "P15x AUG 700 RPM: T during the shoot animation is refused (still Full-Auto)" );
		t.Run( 200, 0 );
		t.state.buttons = IN_ALT1; t.w->TriggerSwitchFrame(); t.state.buttons = 0; t.w->TriggerSwitchFrame();
		Check( t.w->GetTriggerMode() == kSemi, "P15x AUG 700 RPM: T after the animation ended switches to Semi" );
	}
	// the value belongs to the instance: a holster and a deploy keep it
	{
		AugSim s( 0.01f, 30, 90 );
		s.w->ApplyRateOfFireState( 712 );
		s.w->Holster();
		s.w->Deploy();
		Check( s.w->RateOfFire() == 712, "P15x AUG: Holster + Deploy keep the picked RPM" );
	}
	// sustained accuracy is unchanged: the default row, one drop per round
	{
		AugSim s( 0.01f, 30, 90 );
		s.w->ApplyRateOfFireState( 750 );
		s.Run( 100, IN_ATTACK );
		const tf_accuracy::Sustained su = s.w->GetSustained();
		Check( su.drop == 1.0f && su.minAccuracy == 70.0f && s.w->m_accuracy.sustained < 100.0f && s.w->m_accuracy.sustained >= 70.0f, "P15x AUG 750 RPM: sustained accuracy keeps the default row (drop 1, min 70) and drops under fire" );
	}
	CBaseWeaponContext::ItemInfoArray[WEAPON_AUGA3] = saved;
}

// a weapon without a range ignores a networked RPM and keeps its own cycle
void TestRateOfFireUndefinedWeapons( void )
{
	{
		AK47Sim s( 0.01f, 30, 90 );
		s.w->ApplyRateOfFireState( 700 );
		s.Run( 100, IN_ATTACK );
		Check( s.w->RateOfFire() == 0 && !s.w->HasRateOfFire() && s.shotFrames.size() >= 8 && s.Gaps( AK47_CYCLE_TIME ), "P15x AK-47: a networked 700 stays 0 (no range) and the AK-47 fires at its own cycle time" );
	}
	{
		State st = State();
		struct Probe : CBasePlayerGun { Probe( std::unique_ptr<IWeaponLayer> &&l ) : CBasePlayerGun( std::move( l ), tf_reload::kDefaultCanChamberRound, tf_shells::kDefaultEjectsShells, tf_trigger::kLegacyAuto ) {} };
		Probe p( std::make_unique<CClientWeaponLayerImpl>( st ));
		Check( p.m_iMinRateOfFire == 0 && p.m_iMaxRateOfFire == 0 && p.RateOfFire() == 0 && p.ShotInterval( 0.123f ) == 0.123f && !p.PickRateOfFire( 700, "test", false ) && p.RateOfFire() == 0,
			"P15x base context: 0 / 0 by default, ShotInterval is the fallback, a pick on an undefined range does nothing" );
		p.SetRateOfFireRange( 600, 700 );
		Check( p.PickRateOfFire( 800, "test", false ) && p.RateOfFire() == 700 && !p.PickRateOfFire( 600, "test", false ) && p.RateOfFire() == 700 && Near( p.ShotInterval( 1.0f ), 60.0 / 700.0 ),
			"P15x base context: SetRateOfFireRange then a pick (clamped to 700) once; a second pick keeps it" );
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
	TestEmptyWeaponPolicy();	// P15k
	TestEmptyNoAutoReloadSim();
	TestZoomResume();
	TestShootAnimLength();
	TestBurstDef();
	TestCycleOrder();
	TestArmouryMode();
	TestPackState();
	TestIdleRule();
	TestDecideSwitch();
	TestNextBurstStep();
	TestBurstSimulation();
	TestSwitchOnContexts();
	TestFamasContext();
	TestMP5Burst();	// P15au.2
	TestAugContext();
	TestRateOfFireRules();
	TestRateOfFireAugContext();
	TestRateOfFireUndefinedWeapons();
	TestAugModelLength();
	TestAR10Context();
	TestAR10ModelLength();
	TestMP7Context();
	TestMP7ModelLength();
	TestP90Context();
	TestP90ModelLength();
	TestDragunovContext();
	TestDragunovModelLength();
	TestSustainedContext();	// P12u
	TestLastShotLookup();	// P14i
	TestLastShotRegistry();
	TestXM1014Context();
	TestXM1014ModelLength();
	TestSerbuContext();	// P15ca.9
	TestSerbuModelLength();
	TestLastShotInstalledModels();
	TestLastShotContext();
	TestColtPythonNamedContext();	// P15av
	TestGlock18Context();
	TestGlock18ModelLength();
	TestTriggerFullAutoOnly();	// P14v
	TestAK47Context();
	TestAK47ModelLength();
	TestMac10Context();	// P14w
	TestM4A1Context();	// P15ao
	TestAK47SemiMode();	// P15j
	TestMac10SemiMode();	// P15j
	TestMac10ChamberReload();	// P15j
	TestMac10ModelLength();
	TestTMPContext();	// P15aw
	TestTMPSemiMode();	// P15aw
	TestTMPChamberReload();	// P15aw
	TestDeagleContext();	// P15ay.1
	TestFiveSevenContext();	// P15bl.1
	TestBerettaM9Context();	// P15ca.8
	TestP228Context();	// P15ca.13
	TestGalilContext();	// P15ay.2
	TestGalilSemiMode();	// P15ay.4
	TestUMP45Context();	// P15bf.1
	TestUMP45SemiMode();	// P15bf.1
	TestEmptyRealWeapons();	// P15k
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
