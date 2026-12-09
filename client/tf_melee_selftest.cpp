/*
tf_melee_selftest.cpp - tf_melee_selftest console command (Tactical Force P15as.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the pure melee rules (tf_melee), the melee animation set, the knife weapon context driven frame by frame
(client prediction code, no server), the exemptions and the registry rows. The server side (traces, damage, drop, give) is the tf_test_melee command (server/tf_melee_test.cpp).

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
#include "weapons/tf_melee.h"
#include "weapons/knife.h"
#include "weapons/tf_dev_melee.h"
#include "weapons/hk_usp.h"
#include "weapons/m61.h"
#include "weapons/c4.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_accuracy.h"
#include "weapons/tf_rate_of_fire.h"
#include "weapons/tf_player_anim.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_loadout.h"
#include "weapons/tf_speed.h"
#include "tf_view_tilt.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <memory>

namespace
{
int g_passed, g_failed;
typedef CWeaponPredictingContext::PlayerState PState;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( double a, double b, double eps = 0.01 ) { return fabs( a - b ) <= eps; }

const tf_melee::Def *KnifeRow() { return tf_melee::DefFor( WEAPON_KNIFE ); }

void TestMeleeTable( void )
{
	using namespace tf_melee;
	const Def *k = KnifeRow();
	Check( k && !strcmp( k->code, "knife" ) && Near( k->slashDamage, 35.0 ) && Near( k->slashReach, 48.0 ) && Near( k->slashHitCycle, 0.4 ) && Near( k->slashMissCycle, 0.35 ),
		"P15as table: the knife row is 35 damage, reach 48 u (1.2 m), 0.4 s after a hit, 0.35 s after a miss" );
	Check( Near( k->slashReach / kInchesPerMeter, 1.2, 0.03 ), "P15as table: the reach is 1.2 m" );
	bool valid = true, sounds = true, unique = true;
	for( int i = 0; i < Count(); i++ )
	{
		valid = valid && IsValid( At( i ));
		for( int j = i + 1; j < Count(); j++ )
			unique = unique && At( j ).weaponId != At( i ).weaponId && strcmp( At( j ).code, At( i ).code );
	}
	Check( Count() >= 1 && valid && unique, "P15as table: every row is valid (damage >= 1, reach > 0, cycles > 0, sound paths set and shorter than 64) and unique" );
	sounds = k && !strcmp( k->slashSound[0], "weapons/knife/slash1_knife.wav" ) && !strcmp( k->slashSound[1], "weapons/knife/slash2_knife.wav" ) && !strcmp( k->hitSound[0], "weapons/knife/hit1_knife.wav" )
		&& !strcmp( k->hitSound[3], "weapons/knife/hit4_knife.wav" ) && !strcmp( k->wallSound, "weapons/knife/hitwall_knife.wav" ) && !strcmp( k->deploySound, "weapons/knife/deploy_knife.wav" );
	Check( sounds, "P15as table: the knife sounds live under weapons/knife/ (the weapon's own folder)" );
	Def bad = *k;
	bad.slashDamage = 0.5f;
	Check( !IsValid( bad ), "P15as table: IsValid refuses a damage below 1" );
	bad = *k; bad.slashReach = 0.0f;
	Check( !IsValid( bad ), "P15as table: IsValid refuses a zero reach" );
	bad = *k; bad.slashMissCycle = 0.0f;
	Check( !IsValid( bad ), "P15as table: IsValid refuses a zero cycle" );
	bad = *k; bad.wallSound = "";
	Check( !IsValid( bad ), "P15as table: IsValid refuses an empty sound path" );
	bad = *k; bad.hitSound[2] = "weapons/knife/a_sound_path_that_is_much_too_long_for_the_engine_precache_list_limit.wav";
	Check( !IsValid( bad ), "P15as table: IsValid refuses a sound path of 64 characters or more" );
	Check( DefFor( WEAPON_HKUSP ) == nullptr && DefFor( -1 ) == nullptr && DefFor( 999 ) == nullptr && DefFor( WEAPON_M61 ) == nullptr, "P15as table: DefFor of a gun, a grenade, -1 and 999 is null" );
	Check( DefFor( WEAPON_TF_DEVMELEE ) != nullptr, "P15as table: the dev melee row exists in the test build" );
	// every melee row has a registry row with the melee class and the melee set, and back
	bool both = true;
	for( int i = 0; i < Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( At( i ).weaponId );
		both = both && e && e->weaponClass == tf_weapon_registry::WeaponClass::Melee && e->meleeAnims && !strcmp( e->code, At( i ).code );
	}
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass == tf_weapon_registry::WeaponClass::Melee || e.meleeAnims )
			both = both && e.weaponClass == tf_weapon_registry::WeaponClass::Melee && e.meleeAnims && DefFor( e.weaponId ) != nullptr;
	}
	Check( both, "P15as table: every tf_melee row has a registry row of class Melee with meleeAnims, and every such registry row has a tf_melee row" );
}

void TestMeleeStepSlash( void )
{
	using namespace tf_melee;
	StepIn in = { State::Idle, 0.0f, true, false, false, true, false };
	Check( Step( in ).action == Action::Slash && Step( in ).state == State::Idle, "P15as step: Idle + attack + cycle over -> Slash, still Idle" );
	StepIn a = in; a.cycleReady = false;
	Check( Step( a ).action == Action::None, "P15as step: the cycle is not over -> nothing" );
	a = in; a.switchDeferred = true;
	Check( Step( a ).action == Action::None, "P15as step: a switch waits for this weapon -> no new slash" );
	a = in; a.attack = false;
	Check( Step( a ).action == Action::None, "P15as step: no attack -> nothing" );
	a = in; a.attack = false; a.attack2 = true;
	Check( Step( a ).action == Action::None && Step( a ).state == State::Idle, "P15as step: attack2 alone does nothing in P15as.1 (P15as.2 adds the stab)" );
	a = in; a.attack2 = true;
	Check( Step( a ).action == Action::Slash, "P15as step: both buttons down -> the slash (primary attack)" );
	a = in; a.state = State::Count;
	Check( Step( a ).state == State::Idle && Step( a ).action == Action::Slash, "P15as step: a state out of range reads as Idle" );
	a = in; a.state = (State)200;
	Check( Step( a ).state == State::Idle, "P15as step: a wild state reads as Idle" );
	a = in; a.state = State::Windup;
	Check( Step( a ).action == Action::None && Step( a ).state == State::Windup, "P15as step: no slash in a stab state (declared for P15as.2, never entered now)" );
	a = in; a.attack2Latched = true;
	Check( Step( a ).attack2Latched, "P15as step: the latch passes through" );
	Check( !strcmp( ActionName( Action::Slash ), "slash" ) && !strcmp( ActionName( Action::None ), "none" ) && !strcmp( ActionName( Action::BackToIdle ), "back-to-idle" ) && !*ActionName( (Action)99 ),
		"P15as step: action names" );
	Check( !strcmp( StateName( State::Idle ), "idle" ) && !strcmp( StateName( State::Thrust ), "thrust" ) && !*StateName( State::Count ), "P15as step: state names, empty out of range" );
	Check( !strcmp( SlashResultName( SlashResult::Miss ), "miss" ) && !strcmp( SlashResultName( SlashResult::Wall ), "wall" ) && !strcmp( SlashResultName( SlashResult::Flesh ), "flesh" )
		&& !*SlashResultName( (SlashResult)9 ), "P15as step: slash result names" );
}

void TestSlashCycleAndDamage( void )
{
	using namespace tf_melee;
	const Def &k = *KnifeRow();
	Check( Near( SlashCycle( k, SlashResult::Miss ), 0.35 ) && Near( SlashCycle( k, SlashResult::Wall ), 0.4 ) && Near( SlashCycle( k, SlashResult::Flesh ), 0.4 ) && Near( SlashCycle( k, (SlashResult)9 ), 0.35 ),
		"P15as cycle: a miss 0.35 s, a wall 0.4 s (anything touched is a hit), flesh 0.4 s, an out-of-range result counts as a miss" );
	Check( SlashDamage( k ) == 35, "P15as damage: a slash is 35" );
	Def d = k;
	d.slashDamage = 0.4f;
	Check( SlashDamage( d ) == 1, "P15as damage: never below 1" );
	d.slashDamage = 49.0f;
	Check( SlashDamage( d ) == 49, "P15as damage: whole points" );
}

void TestBusyLeft( void )
{
	using namespace tf_melee;
	Check( Near( BusyLeft( State::Idle, 0.0f, 0.9f, 0.2f, SwitchLock::WholeAnimation ), 0.9 ), "P15as busy: Idle in a slash, the whole-animation lock = the animation left" );
	Check( Near( BusyLeft( State::Idle, 0.0f, 0.9f, 0.2f, SwitchLock::SlashCycle ), 0.2 ), "P15as busy: Idle in a slash, the cycle lock = the cycle left" );
	Check( BusyLeft( State::Idle, 0.0f, 0.0f, 0.0f, SwitchLock::WholeAnimation ) == 0.0f && BusyLeft( State::Idle, 0.0f, -0.001f, -0.001f, SwitchLock::SlashCycle ) == 0.0f, "P15as busy: Idle with nothing running is not busy" );
	Check( BusyLeft( State::Hold, 0.7f, 0.9f, 0.2f, SwitchLock::WholeAnimation ) == 0.0f, "P15as busy: the hold of a stab lets a switch through (P15as.2)" );
	Check( Near( BusyLeft( State::Windup, 0.3f, 0.0f, 0.0f, SwitchLock::WholeAnimation ), 0.3 ) && Near( BusyLeft( State::Reverse, 0.2f, 0.0f, 0.0f, SwitchLock::WholeAnimation ), 0.2 )
		&& Near( BusyLeft( State::Thrust, 0.5f, 0.0f, 0.0f, SwitchLock::WholeAnimation ), 0.5 ), "P15as busy: windup, reverse and thrust are busy for the phase left" );
	Check( BusyLeft( State::Windup, -1.0f, -1.0f, -1.0f, SwitchLock::WholeAnimation ) == 0.0f && BusyLeft( State::Idle, 0.0f, -5.0f, -5.0f, SwitchLock::WholeAnimation ) == 0.0f && BusyLeft( State::Count, 1.0f, 1.0f, 1.0f, SwitchLock::WholeAnimation ) == 0.0f,
		"P15as busy: negative inputs count as 0, a state out of range is not busy" );
	Check( kSlashSwitchLock == SwitchLock::WholeAnimation, "P15as busy: O1 assumption pinned: the slash locks the switch for its whole animation" );
	Check( kAutoSelectWeight == 4, "P15as weight: O2 assumption pinned: the auto-select weight of a melee weapon is 4" );
}

void TestMeleeNetPack( void )
{
	using namespace tf_melee;
	bool ok = true;
	for( int s = 0; s < (int)State::Count; s++ )
		for( int d = 0; d < 2; d++ )
			for( int l = 0; l < 2; l++ )
			{
				const int raw = PackNet( (State)s, d != 0, l != 0 );
				ok = ok && NetState( raw ) == (State)s && NetDeferred( raw ) == ( d != 0 ) && NetLatched( raw ) == ( l != 0 ) && raw >= 0 && raw < 512;	// iuser3 is 10 bits signed
			}
	Check( ok, "P15as net: PackNet / NetState / NetDeferred / NetLatched round trip for every state and flag, inside 9 bits" );
	Check( NetState( 7 ) == State::Idle && NetState( 5 ) == State::Idle && NetState( -1 ) == State::Idle, "P15as net: a state out of range reads as Idle" );
	Check( PackNet( State::Count, false, false ) == 0 && PackNet( (State)99, true, false ) == 8, "P15as net: packing a bad state writes Idle" );
}

// a synthetic studio header with the given sequence labels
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

void TestMeleeAnimSet( void )
{
	using namespace tf_weapon_anim;
	const char *want[] = { "idle", "slash", "draw", "stab_start", "stab_release", "holster" };
	bool lab = true;
	for( int i = 0; i < kMeleeRoleCount; i++ )
		lab = lab && !strcmp( MeleeRoleLabel( (MeleeRole)i ), want[i] );
	Check( lab && kMeleeRoleCount == 6 && !*MeleeRoleLabel( MeleeRole::Count ), "P15as anims: the six melee labels in order, empty out of range" );
	const MeleeAnimSet none = ResolveMelee( nullptr );
	bool allNone = true;
	for( int i = 0; i < kMeleeRoleCount; i++ )
		allNone = allNone && none.seq[i] == -1;
	Check( allNone && MeleeMissingMask( none ) == 63u, "P15as anims: a null header resolves nothing, every bit is missing" );
	char buf[64];
	MeleeMissingLabels( 0, buf, sizeof( buf ));
	Check( !strcmp( buf, "none" ), "P15as anims: an empty mask prints none" );
	MeleeMissingLabels( 0x22u, buf, sizeof( buf ));
	Check( !strcmp( buf, "slash,holster" ), "P15as anims: the missing labels are listed in order" );
	MeleeMissingLabels( 0x3fu, buf, 12 );
	Check( strlen( buf ) < 12, "P15as anims: a small buffer is never overrun" );

	// the six names in a shuffled order resolve by NAME (not by index), case-insensitive
	const char *const shuffled[] = { "holster", "STAB_RELEASE", "Draw", "stab_start", "slash", "idle" };
	FakeModel fm( shuffled, 6 );
	const MeleeAnimSet set = ResolveMelee( fm.hdr );
	Check( set.seq[(int)MeleeRole::Idle] == 5 && set.seq[(int)MeleeRole::Slash] == 4 && set.seq[(int)MeleeRole::Draw] == 2 && set.seq[(int)MeleeRole::StabStart] == 3
		&& set.seq[(int)MeleeRole::StabRelease] == 1 && set.seq[(int)MeleeRole::Holster] == 0 && MeleeMissingMask( set ) == 0, "P15as anims: a header with the 6 names in a shuffled order resolves by name, case-insensitive" );
	const char *const partial[] = { "idle", "draw", "stab_start", "stab_release" };
	FakeModel pm( partial, 4 );
	const MeleeAnimSet ps = ResolveMelee( pm.hdr );
	MeleeMissingLabels( MeleeMissingMask( ps ), buf, sizeof( buf ));
	Check( !strcmp( buf, "slash,holster" ), "P15as anims: a header missing slash and holster reports exactly those two" );
	// a gun set is NOT a melee set: no fallbacks, no index
	const char *const gun[] = { "idle", "idle_empty", "draw", "draw_initial", "draw_empty", "shoot", "shoot_empty", "reload", "reload_empty", "holster", "holster_empty" };
	FakeModel gm( gun, 11 );
	MeleeMissingLabels( MeleeMissingMask( ResolveMelee( gm.hdr )), buf, sizeof( buf ));
	Check( !strcmp( buf, "slash,stab_start,stab_release" ), "P15as anims: a gun model has idle, draw, holster but not slash, stab_start, stab_release" );
}

void TestMeleeModelsComplete( void )
{
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( !e.meleeAnims || e.weaponId >= 59 )
			continue;
		char path[128];
		sprintf_s( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP TestMeleeModelsComplete: %s v_ model not installed (run scripts\\import-dev-assets.bat)\n", e.code );
			continue;
		}
		char list[100], name[200];
		const uint32_t mask = tf_weapon_anim::MeleeMissingMask( tf_weapon_anim::ResolveMelee( hdr ));
		tf_weapon_anim::MeleeMissingLabels( mask, list, sizeof( list ));
		sprintf_s( name, sizeof( name ), "P15as melee model: %s v_ model has all 6 animations (missing: %s)", e.code, list );
		Check( mask == 0, name );
		if( mask == 0 )
		{
			const tf_weapon_anim::MeleeAnimSet set = tf_weapon_anim::ResolveMelee( hdr );
			using tf_weapon_anim::MeleeRole;
			Check( tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)MeleeRole::Draw] ) && tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)MeleeRole::Holster] ) && !tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)MeleeRole::Idle] ),
				"P15as melee model: draw and holster tilt the view (P15r camera bone), idle does not" );
			Check( Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)MeleeRole::Slash] ), 1.18, 0.03 ) && Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)MeleeRole::Draw] ), 1.0, 0.03 )
				&& Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)MeleeRole::Holster] ), 0.433, 0.03 ), "P15as melee model: slash 1.18 s, draw 1.0 s, holster 0.433 s (the fallback lengths are the model's)" );
		}
	}
	// the p_ model only needs idle
	int idx = 0;
	gEngfuncs.CL_LoadModel( KNIFE_P_MODEL, &idx );
	const studiohdr_t *ph = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	if( !ph )
		gEngfuncs.Con_Printf( "SKIP TestMeleeModelsComplete (p_ model): the knife p_ model is not installed\n" );
	else
		Check( tf_shoot_anim::FindSequenceByLabel( ph, "idle" ) >= 0, "P15as melee model: the p_ knife model has idle (no idle_empty needed)" );
}

// the knife context driven frame by frame (client prediction code, no server)
template<class Ctx>
struct MeleeSim
{
	PState state;
	std::unique_ptr<Ctx> w;
	float dt = 0.01f;
	int slashes = 0;
	double t = 0.0;
	double lastSlashAt = -1.0;
	double minGap = 99.0, maxGap = 0.0;
	MeleeSim() : state()
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 77;
		w = std::make_unique<Ctx>( std::make_unique<CClientWeaponLayerImpl>( state ));
	}
	void Frame( int buttons )
	{
		state.buttons = buttons;
		state.randomSeed += 19;
		const float before = w->m_flNextPrimaryAttack;
		if( state.nextAttack <= 0.0f )
			w->ItemPostFrame();
		if( w->m_flNextPrimaryAttack > before + 0.2f )	// a slash set the next-attack time again
		{
			slashes++;
			if( lastSlashAt >= 0.0 )
			{
				const double gap = t - lastSlashAt;
				if( gap < minGap ) minGap = gap;
				if( gap > maxGap ) maxGap = gap;
			}
			lastSlashAt = t;
		}
		w->m_flNextPrimaryAttack -= dt; if( w->m_flNextPrimaryAttack < -1.0f ) w->m_flNextPrimaryAttack = -1.0f;
		w->m_flNextSecondaryAttack -= dt; if( w->m_flNextSecondaryAttack < -0.001f ) w->m_flNextSecondaryAttack = -0.001f;
		w->m_flTimeWeaponIdle -= dt; if( w->m_flTimeWeaponIdle < -0.001f ) w->m_flTimeWeaponIdle = -0.001f;
		w->AdvanceTimers( dt );
		state.nextAttack -= dt; if( state.nextAttack < -0.001f ) state.nextAttack = -0.001f;
		t += dt;
	}
	void Run( int frames, int buttons ) { for( int i = 0; i < frames; i++ ) Frame( buttons ); }
};

void TestKnifeContext( void )
{
	using tf_melee::State;
	MeleeSim<CPlayerMeleeKnife> s;
	ItemInfo ii;
	memset( &ii, 0, sizeof( ii ));
	Check( s.w->GetItemInfo( &ii ) == 1 && ii.iSlot == 2 && ii.iPosition == 0 && ii.iMaxClip == WEAPON_NOCLIP && ii.pszAmmo1 == NULL && ii.pszAmmo2 == NULL && ii.iMaxAmmo1 == -1 && ii.iId == WEAPON_KNIFE
		&& s.w->iItemSlot() == 3 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) && ( ii.iFlags & ITEM_FLAG_NOAUTORELOAD ) && ( ii.iFlags & ITEM_FLAG_NOAUTOSWITCHEMPTY ) && ii.iWeight == tf_melee::kAutoSelectWeight
		&& !strcmp( ii.pszName, "weapon_knife" ), "P15as knife: HUD slot 3 (iSlot 2, list index 3), position 0, no clip, no ammo, weight 4" );
	Check( !s.w->CanChamberRound() && !s.w->EjectsShells() && !s.w->AccuracyProfile() && s.w->m_iMinRateOfFire == 0 && s.w->m_iMaxRateOfFire == 0 && s.w->UsesMeleeAnims() && !s.w->UsesNamedAnims()
		&& !s.w->UsesGrenadeAnims() && !s.w->UsesShotgunAnims() && s.w->m_iDefaultAmmo == 0, "P15as knife: no chamber, no shells, no accuracy profile, no rate of fire range, the melee anim set only, no ammo" );
	Check( Near( s.w->WeightKg(), 0.0 ) && s.w->GetSpeedPenalty() == 0.0f, "P15as knife: no weight penalty (the full 147.5 u/s run)" );
	Check( !s.w->IsDroppable() && s.w->DropOverride() == tf_loadout::DropOverride::NotDroppable, "P15as knife: not droppable, the override says NotDroppable" );
	{
		MeleeSim<CDevMeleeWeaponContext> dev;
		Check( dev.w->IsDroppable() && dev.w->DropOverride() == tf_loadout::DropOverride::Droppable && dev.w->m_iId == WEAPON_TF_DEVMELEE, "P15as dev melee: the droppable property is set, the override says Droppable" );
		MeleeSim<CHKUSPWeaponContext> gun;
		Check( gun.w->DropOverride() == tf_loadout::DropOverride::SlotRule, "P15as drop override: a gun says SlotRule (its slot decides)" );
	}
	Check( s.w->IsUseable() && s.w->CanHolster() && !s.w->PlaysEmptySound(), "P15as knife: always useable, never refuses a holster, never plays an empty sound" );

	s.w->Deploy();
	Check( s.w->MeleeState() == State::Idle && s.state.nextAttack > 0.99f && s.state.nextAttack < 1.01f && s.w->BusyAnimLeft() == 0.0f && s.w->m_iClip == WEAPON_NOCLIP,
		"P15as knife: deploy plays draw (1.0 s fallback), the state is Idle, the weapon is not busy (a switch holsters at once)" );
	const int emptyBefore = CBaseWeaponContext::s_emptySoundsPlayed;
	s.Run( 3, IN_ATTACK );	// pressed during the draw: the player timer refuses it
	Check( s.slashes == 0, "P15as knife: an attack during the draw does nothing yet" );
	s.Run( 100, 0 );
	Check( s.slashes == 0 && s.w->MeleeState() == State::Idle, "P15as knife: the draw ends in Idle" );

	s.Frame( IN_ATTACK );
	Check( s.slashes == 1 && Near( s.w->SlashAnimLeft(), KNIFE_SLASH_TIME, 0.02 ) && s.w->m_flNextPrimaryAttack > 0.33f && s.w->m_flNextPrimaryAttack < 0.36f && s.w->BusyAnimLeft() > 1.1f,
		"P15as knife: a press slashes: the slash animation (1.18 s), the next slash due in 0.35 s (the client predicts a miss), the weapon busy for the animation (O1)" );
	s.Run( 40, 0 );
	s.Frame( IN_ATTACK );
	Check( s.slashes == 2, "P15as knife: a new slash after the cycle restarts the animation" );

	// a held attack keeps slashing at the 0.35 s rhythm (the client's miss prediction)
	MeleeSim<CPlayerMeleeKnife> h;
	h.w->Deploy();
	h.Run( 101, 0 );
	h.Run( 100, IN_ATTACK );
	Check( h.slashes >= 3 && h.slashes <= 4 && h.minGap > 0.33 && h.maxGap < 0.38, "P15as knife: a held attack slashes 3-4 times a second, 0.35 s apart" );
	MeleeSim<CPlayerMeleeKnife> e;
	e.w->Deploy();
	e.Run( 101, 0 );
	e.Frame( IN_ATTACK );
	e.Run( 10, IN_ATTACK );
	Check( e.slashes == 1, "P15as knife: held, no second slash before the cycle ends (0.1 s in)" );

	// busy during the slash, free after it
	MeleeSim<CPlayerMeleeKnife> b;
	b.w->Deploy();
	b.Run( 101, 0 );
	b.Frame( IN_ATTACK );
	b.Run( 50, 0 );
	Check( b.w->BusyAnimLeft() > 0.6f && tf_weapon_switch::OnRequest( { true, true, WEAPON_KNIFE, WEAPON_HKUSP, 0, 0.433f, tf_weapon_switch::How::Holster, b.w->BusyAnimLeft() } ) == tf_weapon_switch::Request::Defer,
		"P15as switch lock: 0.5 s into the slash the weapon is still busy and a switch request is deferred (O1)" );
	b.Run( 100, 0 );
	Check( b.w->BusyAnimLeft() == 0.0f && tf_weapon_switch::OnRequest( { true, true, WEAPON_KNIFE, WEAPON_HKUSP, 0, 0.433f, tf_weapon_switch::How::Holster, b.w->BusyAnimLeft() } ) == tf_weapon_switch::Request::StartHolster,
		"P15as switch lock: after the animation the weapon is free: a switch starts the holster at once" );
	Check( tf_weapon_switch::OnRequest( { true, true, WEAPON_KNIFE, WEAPON_HKUSP, 0, 0.433f, tf_weapon_switch::How::Instant, 1.0f } ) == tf_weapon_switch::Request::SwitchNow,
		"P15as switch lock: a system switch (give, drop, death) never waits" );

	// a queued switch blocks the next slash (so the wait is bounded)
	MeleeSim<CPlayerMeleeKnife> q;
	q.w->Deploy();
	q.Run( 101, 0 );
	q.Frame( IN_ATTACK );
	q.w->SetSwitchDeferred( true );
	q.Run( 100, IN_ATTACK );
	Check( q.slashes == 1 && q.w->SwitchDeferred(), "P15as switch lock: while a switch is queued a held attack starts no new slash" );
	q.w->Holster();
	Check( q.w->MeleeState() == State::Idle && !q.w->SwitchDeferred() && q.w->SlashAnimLeft() == 0.0f && q.w->BusyAnimLeft() == 0.0f, "P15as knife: Holster resets the state, the timers and the queued switch" );
	q.w->SetSwitchDeferred( true );
	q.w->Deploy();
	Check( !q.w->SwitchDeferred(), "P15as knife: Deploy clears a stale queued switch" );

	// net round trip
	MeleeSim<CPlayerMeleeKnife> n;
	n.w->Deploy();
	n.Run( 101, 0 );
	n.Frame( IN_ATTACK );
	n.w->SetSwitchDeferred( true );
	WeaponNetExtra x;
	n.w->WriteNetExtra( x );
	MeleeSim<CPlayerMeleeKnife> m;
	m.w->ReadNetExtra( x );
	Check( m.w->SwitchDeferred() && m.w->MeleeState() == State::Idle && Near( m.w->SlashAnimLeft(), n.w->SlashAnimLeft(), 0.01 ) && x.iuser3 >= 0 && x.iuser3 < 512,
		"P15as knife: WriteNetExtra / ReadNetExtra carry the state, the queued switch and the slash animation left" );

	// the knife never dry-fires
	MeleeSim<CPlayerMeleeKnife> z;
	z.w->Deploy();
	z.Run( 101, 0 );
	z.Run( 200, IN_ATTACK );
	z.Run( 20, IN_ATTACK2 );
	z.Run( 20, IN_RELOAD );
	Check( CBaseWeaponContext::s_emptySoundsPlayed == emptyBefore && !z.w->m_fInReload && z.w->m_iClip == WEAPON_NOCLIP, "P15as knife: attacks, attack2 and reload never play an empty sound, start a reload or touch a magazine" );
}

void TestMeleeExemptions( void )
{
	using tf_weapon_registry::WeaponClass;
	Check( tf_accuracy::GetProfile( WEAPON_KNIFE ) == nullptr && tf_accuracy::GetProfile( WEAPON_TF_DEVMELEE ) == nullptr, "P15as exempt: the knife has no accuracy profile (no sustained-fire accuracy)" );
	const tf_rate_of_fire::Range r = tf_rate_of_fire::RangeFor( WEAPON_KNIFE );
	Check( r.minRpm == 0 && r.maxRpm == 0, "P15as exempt: the knife has no rate of fire range" );
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByCode( "knife" );
	Check( e && !strcmp( e->classname, "weapon_knife" ) && e->weaponId == 38 && !strcmp( e->hudName, "KNIFE" ) && e->weaponClass == WeaponClass::Melee && !strcmp( e->playerModel, KNIFE_P_MODEL )
		&& e->weightKg == 0.0f && e->lastShotAnim == -1 && !strcmp( e->holdExt, "knife" ) && e->meleeAnims && !e->namedAnims && !e->grenadeAnims && !e->shotgunAnims, "P15as registry: the knife row (id 38, class melee, the melee set only)" );
	bool exclusive = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &x = tf_weapon_registry::At( i );
		exclusive = exclusive && ( (int)x.namedAnims + (int)x.grenadeAnims + (int)x.shotgunAnims + (int)x.meleeAnims ) <= 1;
	}
	Check( exclusive, "P15as registry: no row has two animation sets" );
	Check( !strcmp( tf_weapon_registry::WeaponClassName( WeaponClass::Melee ), "melee" ) && !tf_weapon_registry::HidesCrosshair( WeaponClass::Melee ) && !tf_weapon_registry::HidesHipCrosshair( WeaponClass::Melee ),
		"P15as registry: the class name is melee and its crosshair is shown" );
	Check( !tf_player_anim::HasReloadPose( WeaponClass::Melee ) && tf_player_anim::ForClass( WeaponClass::Melee ) != nullptr, "P15as player anim: the knife class has a hold set and no reload pose" );
	// the auto-select weight differs from every other category (no same-weight collision in GetNextBestWeapon)
	bool distinct = true;
	{
		MeleeSim<CHKUSPWeaponContext> gun;
		MeleeSim<CM61WeaponContext> gren;
		ItemInfo a, b;
		memset( &a, 0, sizeof( a )); memset( &b, 0, sizeof( b ));
		gun.w->GetItemInfo( &a );
		gren.w->GetItemInfo( &b );
		distinct = a.iWeight != tf_melee::kAutoSelectWeight && b.iWeight != tf_melee::kAutoSelectWeight && b.iWeight < tf_melee::kAutoSelectWeight && a.iWeight > tf_melee::kAutoSelectWeight;
	}
	Check( distinct, "P15as weight: the knife ranks above the grenades and below the secondary (the auto-select order after a drop, spawn or the last grenade)" );
	// the tf_speed values: a knife in hand runs at the full speed
	Check( Near( tf_speed::kBaseMaxSpeed, 147.5, 0.01 ) && tf_speed::PenaltyFromWeight( KNIFE_WEIGHT_KG ) == 0.0f, "P15as speed: the knife adds no weight penalty (147.5 u/s run, 68.75 u/s walk)" );
}

void MeleeSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMeleeTable();
	TestMeleeStepSlash();
	TestSlashCycleAndDamage();
	TestBusyLeft();
	TestMeleeNetPack();
	TestMeleeAnimSet();
	TestMeleeModelsComplete();
	TestKnifeContext();
	TestMeleeExemptions();
	gEngfuncs.Con_Printf( "tf_melee_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Melee_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_melee_selftest", MeleeSelfTest_f );
}

#endif // TF_DEV_TESTS
