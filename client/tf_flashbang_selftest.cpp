/*
tf_flashbang_selftest.cpp - Tactical Force P15ag: the flashbang self-test (run from tf_grenade_selftest)
Compiled only when TF_DEV_TESTS is defined (never in real builds). The pure rules (tf_flashbang), the table / registry / ammo rows, the model and the context driven frame by frame.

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
#include "weapons/tf_grenade.h"
#include "weapons/flashbang.h"
#include "weapons/m61.h"
#include "weapons/hk_usp.h"
#include "weapons/tf_flashbang.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_armoury.h"
#include "weapons/tf_carry.h"
#include "tf_view_tilt.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <memory>

namespace
{
int *g_passed, *g_failed;
typedef CWeaponPredictingContext::PlayerState PState;

void Check( bool ok, const char *name )
{
	if( ok ) { ( *g_passed )++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { ( *g_failed )++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}
bool Near( double a, double b, double eps = 0.01 ) { return fabs( a - b ) <= eps; }

using namespace tf_flashbang;
const tf_grenade::Def *FbRow() { return tf_grenade::DefFor( WEAPON_FLASHBANG ); }
constexpr float kR = FLASHBANG_BLAST_RADIUS_M * tf_grenade::kInchesPerMeter;	// P15al: 15 m

void TestFlashTable( void )
{
	const tf_grenade::Def *f = FbRow(), *m = tf_grenade::DefFor( WEAPON_M61 );
	Check( f && m && tf_grenade::IsValid( *f ) && f->grenadeSlot == 2 && f->maxCarry == 5 && Near( f->fuseSeconds, 1.5 ) && Near( f->blastRadius, 590.55, 0.1 ) && f->blastRadius > m->blastRadius
		&& Near( f->maxDamage, 15.0 ) && Near( f->shakeRadius, 0.0 ) && Near( f->throwRange, 472.44, 0.1 ) && Near( f->runThrowRange, 590.55, 0.1 ) && f->blastKind == tf_grenade::BlastKind::Flash
		&& Near( f->effectTime, 5.0 ) && f->explodeSound && f->bounceSound,
		"P15ag table: the flashbang row is slot 2, max 2, fuse 1.5 s, radius 15 m (own value; the M61 keeps 8 m), damage 15, no shake, throw 12 m / 15 m, Flash, effect time 5 s, sounds set" );
	Check( m && m->blastKind == tf_grenade::BlastKind::Frag && Near( m->effectTime, 0.0 ) && !strcmp( m->explodeSound, M61_EXPLODE_SOUND ) && !strcmp( m->bounceSound, M61_BOUNCE_SOUND ),
		"P15ag table: the M61 row is Frag, effect time 0, its own sounds" );
	Check( m && Near( m->blastRadius, 314.96, 0.1 ), "P15al table: the M61 keeps its 8 m radius (314.96 u)" );
	bool lightFits = true;
	for ( int i = 0; i < tf_grenade::Count(); i++ )
		lightFits = lightFits && tf_grenade::At( i ).blastRadius / 10.0f < 256.0f;
	Check( lightFits, "P15al table: every grenade row's blast-light byte (blastRadius / 10) fits in a byte" );
	tf_grenade::Def bad = *f;
	bad.effectTime = 0.0f;
	bool refuse = !tf_grenade::IsValid( bad );
	bad = *m;
	bad.effectTime = 1.0f;
	refuse = refuse && !tf_grenade::IsValid( bad );
	bad = *f;
	bad.explodeSound = nullptr;
	refuse = refuse && !tf_grenade::IsValid( bad );
	bad = *f;
	bad.blastKind = tf_grenade::BlastKind::Count;
	refuse = refuse && !tf_grenade::IsValid( bad );
	Check( refuse && !strcmp( tf_grenade::BlastKindName( tf_grenade::BlastKind::Frag ), "frag" ) && !strcmp( tf_grenade::BlastKindName( tf_grenade::BlastKind::Flash ), "flash" ),
		"P15ag table: IsValid refuses a Flash row with effect time 0, a Frag row with effect time > 0, a null sound and an unknown kind; the kind names" );
	bool oneType = true;
	for( int i = 0; i < tf_grenade::Count(); i++ )
		for( int j = i + 1; j < tf_grenade::Count(); j++ )
		{
			const tf_grenade::Def &a = tf_grenade::At( i ), &b = tf_grenade::At( j );
			if( a.weaponId < 60 && b.weaponId < 60 && a.grenadeSlot == b.grenadeSlot )
				oneType = false;
		}
	Check( oneType, "P15ag table: one type per grenade slot across the real rows (M61 slot 1, flashbang slot 2)" );
}

void TestFlashRegistry( void )
{
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( FLASHBANG_CODE );
	Check( e && !strcmp( e->classname, "weapon_flashbang" ) && e->weaponId == 35 && e->weaponClass == tf_weapon_registry::WeaponClass::Grenade && e->grenadeAnims && !e->namedAnims
		&& !strcmp( e->playerModel, FLASHBANG_P_MODEL ) && Near( e->weightKg, 0.24 ) && !strcmp( e->holdExt, "grenade" ), "P15ag registry: the flashbang row (id 35, Grenade, grenade anims, p_ model, 0.24 kg)" );
	const tf_ammo::AmmoType *am = tf_ammo::ByName( "flashbang" );
	Check( am && am->id == 27 && am->maxCarry == 5 && am->isGrenade && !am->pickupClass, "P15ag registry: ammo flashbang is id 27, max carry 5 (P15bv.4), a grenade type with no ammo_ entity" );
	const tf_armoury::ItemMap *a = tf_armoury::Find( 14 );
	Check( a && !strcmp( a->classname, "weapon_flashbang" ), "P15ag registry: armoury item 14 is the flashbang" );
	Check( tf_carry::DefaultCarryFor( WEAPON_FLASHBANG ) == 1 && !FLASHBANG_CHAMBER && FLASHBANG_GRENADE_SLOT == 2 && tf_grenade::HudPosition( *FbRow(), 0 ) == 4,
		"P15ag registry: a new flashbang brings one grenade, no chamber, HUD position ( slot 2 - 1 ) * 4 = 4" );
}

void TestFlashRange( void )
{
	Check( Near( RangeFactor( 0.0f, kR ), 1.0 ) && Near( RangeFactor( kR * 0.5f, kR ), 0.5 ) && Near( RangeFactor( kR, kR ), 0.0 ) && Near( RangeFactor( kR * 2.0f, kR ), 0.0 )
		&& Near( RangeFactor( -3.0f, kR ), 1.0 ) && Near( RangeFactor( NAN, kR ), 1.0 ) && Near( RangeFactor( 10.0f, 0.0f ), 0.0 ),
		"P15ag range: 1 at 0, 0.5 at R / 2, 0 at R (15 m) and beyond, negative / NaN distance = the centre, radius 0 -> 0" );
}

void TestFlashWalls( void )
{
	Check( Near( WallDamageFactor( 0.0f ), 1.0 ) && Near( WallDamageFactor( 3.937f ), 0.9, 0.001 ) && Near( WallDamageFactor( 7.874f ), 0.8, 0.001 ) && Near( WallDamageFactor( 8.0f ), 0.797, 0.002 )
		&& Near( WallDamageFactor( 16.0f ), 0.594, 0.002 ) && Near( WallDamageFactor( 32.0f ), 0.187, 0.002 ) && Near( WallDamageFactor( 39.37f ), 0.0, 0.001 ) && Near( WallDamageFactor( 100.0f ), 0.0 )
		&& Near( WallDamageFactor( -5.0f ), 1.0 ) && Near( WallDamageFactor( NAN ), 1.0 ),
		"P15ag walls: damage x 1 at 0, 0.9 at 0.1 m, 0.8 at 0.2 m, 0.797 at 8 u, 0.594 at 16 u, 0.187 at 32 u, 0 at 1 m and beyond, negative / NaN = no wall" );
	Check( Near( WallEarFactor( 8.0f ), 0.797, 0.002 ) && Near( WallEarFactor( 16.0f ), 0.594, 0.002 ) && Near( WallEarFactor( 100.0f ), 0.0 ) && Near( WallEarFactor( NAN ), 1.0 ),
		"P15ag walls: the ears follow the same curve" );
	Check( Near( WallAfterimageFactor( true ), 0.0 ) && Near( WallAfterimageFactor( false ), 1.0 ), "P15ag walls: any non-glass wall blocks the screen effect (0), none (1)" );
}

void TestFlashFacing( void )
{
	const tf_grenade::V3 fwd = { 1, 0, 0 };
	Check( Near( FacingFactor( fwd, { 5, 0, 0 } ), 1.0 ) && Near( FacingFactor( fwd, { 0, 5, 0 } ), 1.0 ) && Near( FacingFactor( fwd, { -5, 0, 0 } ), 0.95 ) && Near( FacingFactor( fwd, { -1, 3, 0 } ), 0.95 )
		&& Near( FacingFactor( { 0, 0, 0 }, { 5, 0, 0 } ), 1.0 ) && Near( FacingFactor( fwd, { 0, 0, 0 } ), 1.0 ),
		"P15ag facing: toward 1, exactly sideways 1, behind 0.95, a zero vector 1" );
}

void TestFlashStrength( void )
{
	const tf_grenade::Def &d = *FbRow();
	const tf_grenade::V3 fwd = { 1, 0, 0 }, toward = { 1, 0, 0 }, behind = { -1, 0, 0 };
	Strength s = StrengthFor( d, { 0.0f, 0.0f, false, fwd, toward } );
	Check( Near( s.afterimage, 1.0 ) && Near( s.tinnitus, 1.0 ) && Near( Damage( d, 0.0f, 0.0f ), 15.0 ), "P15ag strength: at the centre, in the open, facing: afterimage 1, tinnitus 1, damage 15" );
	s = StrengthFor( d, { kR * 0.5f, 0.0f, false, fwd, behind } );
	Check( Near( s.afterimage, 0.5 * 0.95, 0.005 ) && Near( s.tinnitus, 0.5, 0.005 ), "P15ag strength: half the radius (7.5 m), open, behind the view: afterimage 0.5 x 0.95, tinnitus 0.5 (facing never changes the ears)" );
	s = StrengthFor( d, { kR * 0.5f, 8.0f, true, fwd, toward } );
	Check( Near( s.afterimage, 0.0 ) && Near( s.tinnitus, 0.5 * 0.797, 0.003 ) && Near( Damage( d, kR * 0.5f, 8.0f ), 15.0 * 0.5 * 0.797, 0.03 ), "P15ag strength: half the radius behind an 8 u wall: afterimage 0, tinnitus 0.5 x 0.797, damage 15 x 0.5 x 0.797" );
	s = StrengthFor( d, { kR * 0.5f, 1.0f, true, fwd, behind } );
	Check( Near( s.afterimage, 0.0 ) && Near( s.tinnitus, 0.5 * 0.975, 0.003 ) && Near( Damage( d, kR * 0.5f, 1.0f ), 15.0 * 0.5 * 0.975, 0.03 ), "P15ag strength: a 1 u wall blocks the screen effect and takes 2.5 % of the ears and damage" );
	s = StrengthFor( d, { kR * 0.5f, 0.0f, false, fwd, toward } );
	Check( Near( s.afterimage, 0.5, 0.005 ), "P15ag strength: glass only (wall 0, not blocked) is the open case" );
	s = StrengthFor( d, { kR, 0.0f, false, fwd, toward } );
	const Strength s2 = StrengthFor( d, { 100.0f, 39.37f, true, fwd, toward } );
	Check( Near( s.afterimage, 0.0 ) && Near( s.tinnitus, 0.0 ) && Near( Damage( d, kR, 0.0f ), 0.0 ) && Near( s2.afterimage, 0.0 ) && Near( s2.tinnitus, 0.0 ) && Near( Damage( d, 100.0f, 39.37f ), 0.0 ),
		"P15ag strength: at R (15 m) everything is 0; a wall of 1 m or more takes everything" );
}

void TestFlashOverlay( void )
{
	Overlay o = OverlayAt( 0.5f, 1.0f, 5.0f );
	const Overlay o2 = OverlayAt( 2.0f, 1.0f, 5.0f ), o3 = OverlayAt( 2.875f, 1.0f, 5.0f ), o4 = OverlayAt( 5.0f, 1.0f, 5.0f );
	Check( Near( o.white, 1.0 ) && Near( o.frame, 1.0 ) && Near( o2.white, 0.0 ) && Near( o2.frame, 0.7059, 0.01 ) && Near( o3.frame, 0.5, 0.01 ) && Near( o4.white, 0.0 ) && Near( o4.frame, 0.0 ),
		"P15ag overlay: strength 1, 5 s: pure white at 0.5 s, white gone at 2.0 s, the frame half at 2.875 s, nothing at 5 s" );
	const Overlay h = OverlayAt( 2.4f, 0.5f, 5.0f ), h2 = OverlayAt( 2.6f, 0.5f, 5.0f );
	Check( h.frame > 0.0f && Near( h2.white, 0.0 ) && Near( h2.frame, 0.0 ) && Near( EffectDuration( 0.5f, 5.0f ), 2.5 ), "P15ag overlay: strength 0.5 ends at 2.5 s" );
	const Overlay w = OverlayAt( 0.0f, 0.04f, 5.0f ), n = OverlayAt( 0.0f, 0.01f, 5.0f ), neg = OverlayAt( -0.1f, 1.0f, 5.0f );
	Check( Near( w.white, 1.0 ) && Near( n.white, 0.0 ) && Near( n.frame, 0.0 ) && Near( neg.white, 0.0 ) && Near( EffectDuration( 0.01f, 5.0f ), 0.0 ) && Near( EffectDuration( 1.0f, 0.0f ), 0.0 ),
		"P15ag overlay: a weak flash (0.04) starts white; under 0.02 there is no effect; t < 0 draws nothing" );
	Check( Near( RingVolumeAt( 0.0f, 1.0f, 5.0f ), 1.0 ) && Near( RingVolumeAt( 2.5f, 1.0f, 5.0f ), 0.5 ) && Near( RingVolumeAt( 5.0f, 1.0f, 5.0f ), 0.0 ) && Near( RingVolumeAt( 1.0f, 0.5f, 5.0f ), 0.5 * 0.6, 0.01 ),
		"P15ag ring: the volume is the strength and falls linearly to 0 at the end of the effect" );
	bool round = true;
	for( int b = 0; b <= 255; b++ )
		round = round && PackStrength( UnpackStrength( (unsigned char)b )) == b;
	Check( round && PackStrength( 2.0f ) == 255 && PackStrength( -1.0f ) == 0 && PackStrength( NAN ) == 0 && Near( UnpackStrength( 255 ), 1.0 ), "P15ag net: PackStrength / UnpackStrength round trip" );
	const Pending run = { 0.5f, 10.0f, 5.0f };	// ends at 12.5
	Check( NewFlashWins( run, 11.0f, 1.0f, 5.0f ) && !NewFlashWins( run, 11.0f, 0.2f, 5.0f ) && NewFlashWins( run, 13.0f, 0.1f, 5.0f ) && !NewFlashWins( run, 11.0f, 0.3f, 5.0f ),
		"P15ag net: a stronger flash wins over a running one, a weaker does not, a finished one never blocks" );
	Check( MuffleApplies( 0.25f ) && MuffleApplies( 1.0f ) && !MuffleApplies( 0.24f ), "P15ag muffle: the world is muffled from tinnitus 0.25 up" );
}

void TestFlashModel( void )
{
	int idx = 0;
	gEngfuncs.CL_LoadModel( FLASHBANG_V_MODEL, &idx );
	const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	if( !hdr )
	{
		gEngfuncs.Con_Printf( "SKIP TestFlashModel: the flashbang v_ model (%s) is not installed\n", FLASHBANG_V_MODEL );
		return;
	}
	char list[100], name[200];
	const uint32_t mask = tf_weapon_anim::GrenadeMissingMask( tf_weapon_anim::ResolveGrenade( hdr ));
	tf_weapon_anim::GrenadeMissingLabels( mask, list, sizeof( list ));
	snprintf( name, sizeof( name ), "P15ag model: the flashbang v_ model (%s) has all 6 grenade animations (missing: %s)", FLASHBANG_V_MODEL, list );
	Check( mask == 0, name );
	// P15ag model: the animation lengths and the pin-seat frame of the weapon's own model are the header's fallbacks
	const tf_weapon_anim::GrenadeAnimSet set = tf_weapon_anim::ResolveGrenade( hdr );
	using tf_weapon_anim::GrenadeRole;
	auto len = [&]( GrenadeRole r ) { return tf_shoot_anim::SequenceLength( hdr, set.seq[(int)r] ); };
	Check( Near( len( GrenadeRole::PullPin ), FLASHBANG_PULLPIN_TIME, 0.02 ) && Near( len( GrenadeRole::Throw ), FLASHBANG_THROW_TIME, 0.02 ) && Near( len( GrenadeRole::Draw ), FLASHBANG_DRAW_TIME, 0.02 )
		&& Near( len( GrenadeRole::Holster ), FLASHBANG_HOLSTER_TIME, 0.02 ) && Near( len( GrenadeRole::HolsterPulledPin ), FLASHBANG_HOLSTER_PULLEDPIN_TIME, 0.02 ),
		"P15ag model: pullpin, throw, draw, holster and holster_pulledpin last the header's fallback lengths" );
	const int pp = set.seq[(int)GrenadeRole::HolsterPulledPin];
	const mstudioseqdesc_t *descs = (const mstudioseqdesc_t *)( (const char *)hdr + hdr->seqindex );
	const float fps = tf_shoot_anim::SequenceFps( hdr, pp );
	Check( descs[pp].numframes > FLASHBANG_PIN_SEAT_FRAME && Near( (float)FLASHBANG_PIN_SEAT_FRAME / fps, FLASHBANG_PIN_SEAT_TIME, 0.01 ),
		"P15ag model: holster_pulledpin has the pin-seat frame (FLASHBANG_PIN_SEAT_FRAME) at FLASHBANG_PIN_SEAT_TIME" );
	int pidx = 0;
	gEngfuncs.CL_LoadModel( FLASHBANG_P_MODEL, &pidx );
	const studiohdr_t *ph = pidx > 0 ? TF_ClientStudioHeader( pidx ) : nullptr;
	Check( ph && tf_shoot_anim::FindSequenceByLabel( ph, "idle" ) >= 0 && tf_shoot_anim::FindSequenceByLabel( ph, "idle_armed" ) >= 0, "P15ag model: the flashbang p_ model has idle and idle_armed" );
}

template<class Ctx, class Ammo>
struct GrenSimT
{
	PState state;
	std::unique_ptr<Ctx> w;
	float dt = 0.01f;
	GrenSimT( int count ) : state()
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 77;
		w = std::make_unique<Ctx>( std::make_unique<CClientWeaponLayerImpl>( state ));
		w->m_iPrimaryAmmoType = tf_ammo::ByName( Ammo::Name() )->id;
		state.ammo[w->m_iPrimaryAmmoType] = count;
	}
	int Count() { return state.ammo[w->m_iPrimaryAmmoType]; }
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->AdvanceTimers( dt );
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
	tf_grenade::State St() { return w->GrenadeState(); }
};

struct FbAmmo { static const char *Name() { return FLASHBANG_AMMO; } };
struct M61Ammo { static const char *Name() { return M61_AMMO; } };
using FbSim = GrenSimT<CFlashbangWeaponContext, FbAmmo>;

// P15ag (human 2026-12-08): a grenade never plays a dry-fire sound, in any state
template<class Sim>
void NoEmptySoundFor( const char *who )
{
	char name[160];
	Sim s( 2 );
	s.w->Deploy();
	s.Run( 120, 0 );
	const int before = CBaseWeaponContext::s_emptySoundsPlayed;
	const int animsBefore = CBaseWeaponContext::s_weaponAnimsSent;
	s.Run( 3, IN_ATTACK );
	s.Run( 160, IN_ATTACK );		// pullpin (1.5 s) ends, the pin is out
	const int animsAfterPull = CBaseWeaponContext::s_weaponAnimsSent;
	s.Run( 500, IN_ATTACK );		// the key stays held for 5 s more
	const bool armed = s.St() == tf_grenade::State::Armed;
	s.w->ResetEmptySound();		// the hook that arms a dry click: a grenade must still stay silent
	s.w->PlayEmptySound();
	snprintf( name, sizeof( name ), "P15ag hold: %s one pullpin per pull: exactly 1 animation sent by the pull and 0 during 5 s of held Fire (got %d / %d)", who, animsAfterPull - animsBefore, CBaseWeaponContext::s_weaponAnimsSent - animsAfterPull );
	Check( armed && animsAfterPull - animsBefore == 1 && CBaseWeaponContext::s_weaponAnimsSent == animsAfterPull, name );
	snprintf( name, sizeof( name ), "P15ag dry fire: %s pin pulled and held for 6.7 s (Armed): no empty sound", who );
	Check( armed && CBaseWeaponContext::s_emptySoundsPlayed == before && !s.w->PlaysEmptySound(), name );
	s.Frame( 0 );
	s.Run( 150, 0 );
	s.Run( 3, IN_ATTACK ); s.Run( 200, IN_ATTACK ); s.Frame( 0 ); s.Run( 150, 0 );	// throw the second one
	s.state.ammo[s.w->m_iPrimaryAmmoType] = 0;				// count 0
	s.Run( 100, IN_ATTACK );
	s.w->ResetEmptySound();
	s.w->PlayEmptySound();
	snprintf( name, sizeof( name ), "P15ag dry fire: %s with the last grenade thrown / count 0 and Fire held: no empty sound", who );
	Check( CBaseWeaponContext::s_emptySoundsPlayed == before, name );
}

void TestGrenadesNoEmptySound( void )
{
	NoEmptySoundFor<GrenSimT<CM61WeaponContext, M61Ammo>>( "M61" );
	NoEmptySoundFor<FbSim>( "flashbang" );
	// control: a gun's context still plays its dry click through the same hook
	CBaseWeaponContext::s_emptySoundsPlayed = 0;
	PState st = PState();
	CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( st ));
	usp.ResetEmptySound();
	usp.PlayEmptySound();
	Check( CBaseWeaponContext::s_emptySoundsPlayed == 1 && usp.PlaysEmptySound(), "P15ag dry fire: control: a gun (USP) still plays its empty sound through the hook" );
}

void TestFlashbangContext( void )
{
	FbSim s( 2 );
	ItemInfo ii;
	memset( &ii, 0, sizeof( ii ));
	s.w->GetItemInfo( &ii );
	Check( ii.iSlot == 3 && ii.iPosition == 4 && ii.iMaxClip == WEAPON_NOCLIP && !strcmp( ii.pszAmmo1, "flashbang" ) && ii.iMaxAmmo1 == 5 && ii.iId == WEAPON_FLASHBANG && Near( s.w->WeightKg(), 0.24 )
		&& ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) && ( ii.iFlags & ITEM_FLAG_EXHAUSTIBLE ), "P15ag flashbang: HUD slot 3 (key 4), position 4, no clip, ammo flashbang max 5 (P15bv.4), select-on-empty and exhaustible, 0.24 kg" );
	Check( !s.w->CanChamberRound() && s.w->UsesGrenadeAnims() && !s.w->UsesNamedAnims() && s.w->m_iDefaultAmmo == 1, "P15ag flashbang: no chamber, the grenade anim set, one grenade when new" );
	s.w->Deploy();
	s.Run( 120, 0 );
	Check( s.St() == tf_grenade::State::Idle, "P15ag flashbang: draw ends in Idle" );
	s.Run( 3, IN_ATTACK );
	Check( s.St() == tf_grenade::State::PinPulling, "P15ag flashbang: Fire starts pullpin" );
	s.Run( 160, IN_ATTACK );
	Check( s.St() == tf_grenade::State::Armed && s.Count() == 2 && s.w->IsPinOut(), "P15ag flashbang: holding Fire keeps the pin out, the count is unchanged" );
	s.Frame( 0 );
	Check( s.St() == tf_grenade::State::Throwing && s.Count() == 1, "P15ag flashbang: Fire let go -> the throw plays and the count drops to 1" );
}
}

void TF_Flashbang_SelfTest( int *passed, int *failed )
{
	g_passed = passed;
	g_failed = failed;
	TestFlashTable();
	TestFlashRegistry();
	TestFlashRange();
	TestFlashWalls();
	TestFlashFacing();
	TestFlashStrength();
	TestFlashOverlay();
	TestFlashModel();
	TestFlashbangContext();
	TestGrenadesNoEmptySound();
}

#endif // TF_DEV_TESTS
