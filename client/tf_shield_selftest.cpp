/*
tf_shield_selftest.cpp - tf_shield_selftest console command (Tactical Force P15az.5)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises CBasePlayerShield (damage reduction, bashable, no gun state), the ballistic shield context driven
frame by frame (client prediction code, no server), the shield animation set, the installed v_ / p_ models, the registry row, the armoury item 19 and the loadout catalogue row.
The server side (give, drop, armoury, bots, speed) is the tf_test_shield command (server/tf_shield_test.cpp).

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
#include "weapons/ballistic_shield.h"
#include "weapons/knife.h"
#include "weapons/hk_usp.h"
#include "weapons/tf_weapon_anim.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_shield.h"
#include "weapons/tf_ballistics.h"
#include "weapons/tf_player_anim.h"
#include "weapons/tf_shoot_anim.h"
#include "weapons/tf_armoury.h"
#include "weapons/tf_speed.h"
#include "tf_loadout_choice.h"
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

// a shield that can bash: the test-only probe of the bashable branch (no bashable shield is in the game yet)
struct BashProbe : CBasePlayerShield
{
	int bashes = 0;
	BashProbe( std::unique_ptr<IWeaponLayer> &&l, int reduction, bool bashable ) : CBasePlayerShield( std::move( l ), reduction, bashable ) {}
	void Bash() override { bashes++; }
	const char *ViewModel() const override { return BALLISTICSHIELD_V_MODEL; }
	const char *WorldModel() const override { return BALLISTICSHIELD_P_MODEL; }
	const char *HoldExtension() const override { return BALLISTICSHIELD_HOLD_EXT; }
};

// the shield driven frame by frame (the client prediction code, no server)
struct ShieldSim
{
	PState state;
	std::unique_ptr<CBallisticShieldWeaponContext> w;
	float dt = 0.01f;
	ShieldSim() : state()
	{
		state.runfuncs = false;
		state.time = 0.0;
		state.flags = FL_ONGROUND;
		state.randomSeed = 77;
		w = std::make_unique<CBallisticShieldWeaponContext>( std::make_unique<CClientWeaponLayerImpl>( state ));
	}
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
};

void TestShieldBase( void )
{
	ShieldSim s;
	CBasePlayerShield *sh = s.w->AsShield();
	const CBaseWeaponContext *cw = s.w.get();
	Check( sh != nullptr && sh == static_cast<CBasePlayerShield *>( s.w.get() ) && cw->AsShield() == sh && s.w->IsShield(), "P15az.5 shield base: AsShield() of the ballistic shield is itself, const and non-const" );
	Check( s.w->AsGun() == nullptr && cw->AsGun() == nullptr && !s.w->IsGun(), "P15az.5 shield base: a shield is not a gun (AsGun() is nullptr, both overloads)" );
	Check( sh && sh->DamageReduction() == 80 && !sh->IsBashable() && BALLISTICSHIELD_DAMAGE_REDUCTION == 80 && !BALLISTICSHIELD_BASHABLE, "P15az.5 shield base: the ballistic shield has damage reduction 80 and cannot bash" );
	ItemInfo ii;
	memset( &ii, 0, sizeof( ii ));
	Check( s.w->GetItemInfo( &ii ) == 1 && ii.iSlot == 0 && ii.iPosition == 19 && ii.iMaxClip == WEAPON_NOCLIP && ii.pszAmmo1 == NULL && ii.pszAmmo2 == NULL && ii.iMaxAmmo1 == -1 && ii.iId == WEAPON_BALLISTICSHIELD
		&& s.w->iItemSlot() == 1 && ( ii.iFlags & ITEM_FLAG_SELECTONEMPTY ) && ( ii.iFlags & ITEM_FLAG_NOAUTORELOAD ) && ( ii.iFlags & ITEM_FLAG_NOAUTOSWITCHEMPTY ) && !strcmp( ii.pszName, "weapon_ballisticshield" ),
		"P15az.5 shield base: Primary slot (iSlot 0, list index 1), position 19, no clip, no ammo, id 43" );
	Check( WEAPON_BALLISTICSHIELD == 43 && WEAPON_BALLISTICSHIELD <= 63, "P15az.5 shield base: the weapon id is 43, inside the 6-bit id range" );
	Check( !s.w->CanChamberRound() && !s.w->EjectsShells() && s.w->m_iDefaultAmmo == 0 && s.w->m_iClip == WEAPON_NOCLIP && !BALLISTICSHIELD_CHAMBER, "P15az.5 shield base: no chamber, no shells, no ammo, no magazine" );
	Check( !s.w->PlaysEmptySound() && s.w->IsUseable() && s.w->CanHolster() && s.w->DropOverride() == tf_loadout::DropOverride::SlotRule, "P15az.5 shield base: never plays an empty sound, always useable, droppable by the Primary slot rule" );
	Check( s.w->GetTriggerMode() == tf_trigger::kSemi && s.w->SupportedTriggerModes() == tf_trigger::kSemi, "P15az.5 shield base: a single trigger mode (the fire-mode key is refused)" );
	Check( Near( s.w->WeightKg(), 8.0 ) && Near( s.w->GetSpeedPenalty(), tf_speed::PenaltyFromWeight( 8.0f )) && s.w->GetSpeedPenalty() > 0.0f, "P15az.5 shield base: the held shield weighs 8.0 kg and slows by the tf_speed weight rule" );
	Check( !strcmp( s.w->PlayerWeaponModel(), BALLISTICSHIELD_P_MODEL ) && !strcmp( s.w->WorldModel(), BALLISTICSHIELD_P_MODEL ) && !strcmp( s.w->HoldExtension(), "shielded" )
		&& !strcmp( BALLISTICSHIELD_P_MODEL, "models/weapons/ballistic-shield/p_ballistic-shield.mdl" ), "P15az.5 shield base: the p_ model is the world model, the hold extension is shielded" );
	// a gun is not a shield
	ShieldSim dummy;
	CHKUSPWeaponContext usp( std::make_unique<CClientWeaponLayerImpl>( dummy.state ));
	CPlayerMeleeKnife kn( std::make_unique<CClientWeaponLayerImpl>( dummy.state ));
	Check( !usp.IsShield() && usp.AsShield() == nullptr && !kn.IsShield() && kn.AsShield() == nullptr, "P15az.5 shield base: a gun and the knife are not shields" );

	// the properties of the constructor: clamped, and bashable calls Bash() on attack
	BashProbe bashy( std::make_unique<CClientWeaponLayerImpl>( dummy.state ), 50, true );
	BashProbe plain( std::make_unique<CClientWeaponLayerImpl>( dummy.state ), 50, false );
	Check( bashy.IsBashable() && bashy.DamageReduction() == 50 && !plain.IsBashable() && plain.DamageReduction() == 50, "P15az.5 shield base: a probe shield reports the damage reduction and bashable it was built with" );
	bashy.PrimaryAttack();
	bashy.PrimaryAttack();
	plain.PrimaryAttack();
	bashy.SecondaryAttack();
	bashy.Reload();
	plain.SecondaryAttack();
	plain.Reload();
	Check( bashy.bashes == 2 && plain.bashes == 0, "P15az.5 shield base: attack calls Bash() of a bashable shield, never of one that cannot bash; attack 2 and reload never do" );
	BashProbe neg( std::make_unique<CClientWeaponLayerImpl>( dummy.state ), -7, false );
	BashProbe huge( std::make_unique<CClientWeaponLayerImpl>( dummy.state ), 5000, false );
	BashProbe zero( std::make_unique<CClientWeaponLayerImpl>( dummy.state ), 0, false );
	Check( neg.DamageReduction() == 0 && huge.DamageReduction() == CBasePlayerShield::kMaxDamageReduction && zero.DamageReduction() == 0 && CBasePlayerShield::kMaxDamageReduction == 1000,
		"P15az.5 shield base: the constructor clamps the damage reduction to 0..1000" );
}

void TestShieldContext( void )
{
	ShieldSim s;
	s.w->Deploy();
	Check( s.state.nextAttack > 0.46f && s.state.nextAttack < 0.47f && s.w->m_iClip == WEAPON_NOCLIP && s.w->m_fDrawnBefore == 1, "P15az.5 shield: deploy plays draw (0.4667 s fallback length), no magazine" );
	const int animsAfterDeploy = CBaseWeaponContext::s_weaponAnimsSent;
	const int emptyBefore = CBaseWeaponContext::s_emptySoundsPlayed;
	const float nextBefore = s.w->m_flNextPrimaryAttack, next2Before = s.w->m_flNextSecondaryAttack;
	s.Run( 100, 0 );	// the draw ends, the idle plays
	const int animsAfterIdle = CBaseWeaponContext::s_weaponAnimsSent;
	Check( animsAfterIdle == animsAfterDeploy + 1, "P15az.5 shield: after the draw the idle plays once (WeaponIdle)" );
	// attack, attack 2, reload: nothing at all (no animation, no sound, no dry-fire click, no timer)
	s.Run( 50, IN_ATTACK );
	s.Run( 5, 0 );
	s.Run( 50, IN_ATTACK2 );
	s.Run( 5, 0 );
	s.Run( 50, IN_RELOAD );
	s.Run( 5, 0 );
	s.Run( 50, IN_ATTACK | IN_ATTACK2 | IN_RELOAD );
	Check( CBaseWeaponContext::s_weaponAnimsSent == animsAfterIdle && CBaseWeaponContext::s_emptySoundsPlayed == emptyBefore, "P15az.5 shield: attack, attack 2 and reload send no animation and play no empty sound" );
	Check( s.w->m_flNextPrimaryAttack <= nextBefore && s.w->m_flNextSecondaryAttack <= next2Before && !s.w->m_fInReload && s.w->m_iClip == WEAPON_NOCLIP,
		"P15az.5 shield: the attack timers are not touched and no reload starts" );
	Check( s.w->PlayEmptySound() == false, "P15az.5 shield: PlayEmptySound is a no-op" );
	// a long idle: sent again at its end (4.0 s)
	const int before = CBaseWeaponContext::s_weaponAnimsSent;
	s.Run( 450, 0 );
	Check( CBaseWeaponContext::s_weaponAnimsSent == before + 1, "P15az.5 shield: the 4 s idle is sent again at its end" );
	// without a model header the holster is an instant switch (the registry-driven model path is covered by TestShieldModelsComplete)
	Check( s.w->UsesShieldAnims() && !s.w->UsesNamedAnims() && !s.w->UsesGrenadeAnims() && !s.w->UsesShotgunAnims() && !s.w->UsesMeleeAnims(), "P15az.5 shield: the shield animation set only" );
	Check( Near( s.w->FallbackShieldAnimLength( tf_weapon_anim::ShieldRole::Draw ), 0.4667, 0.001 ) && Near( s.w->FallbackShieldAnimLength( tf_weapon_anim::ShieldRole::Holster ), 0.4667, 0.001 )
		&& Near( s.w->FallbackShieldAnimLength( tf_weapon_anim::ShieldRole::Idle ), 4.0, 0.001 ) && Near( s.w->FallbackShieldAnimLength( tf_weapon_anim::ShieldRole::Bash ), 0.7, 0.001 )
		&& s.w->FallbackShieldAnimLength( tf_weapon_anim::ShieldRole::Count ) == 0.0f, "P15az.5 shield: the fallback lengths are the model's (draw / holster 22 frames at 45 fps, idle 49 at 12, bash 29 at 40)" );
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

void TestShieldAnimSet( void )
{
	using namespace tf_weapon_anim;
	const char *want[] = { "idle", "draw", "holster", "bash" };
	bool lab = true;
	for( int i = 0; i < kShieldRoleCount; i++ )
		lab = lab && !strcmp( ShieldRoleLabel( (ShieldRole)i ), want[i] );
	Check( lab && kShieldRoleCount == 4 && !*ShieldRoleLabel( ShieldRole::Count ), "P15az.5 anims: the four shield labels in order, empty out of range" );
	Check( kFromShieldSet != kFromSet && kFromShieldSet != kFromGrenadeSet && kFromShieldSet != kFromMeleeSet && kFromShieldSet < 0, "P15az.5 anims: the shield deploy sentinel differs from the other sets'" );
	const ShieldAnimSet none = ResolveShield( nullptr );
	bool allNone = true;
	for( int i = 0; i < kShieldRoleCount; i++ )
		allNone = allNone && none.seq[i] == -1;
	Check( allNone && ShieldMissingMask( none ) == 15u && !ShieldSetComplete( none, false ) && !ShieldSetComplete( none, true ), "P15az.5 anims: a null header resolves nothing, every bit is missing, the set is incomplete" );
	char buf[64];
	ShieldMissingLabels( 0, buf, sizeof( buf ));
	Check( !strcmp( buf, "none" ), "P15az.5 anims: an empty mask prints none" );
	ShieldMissingLabels( 0xcu, buf, sizeof( buf ));
	Check( !strcmp( buf, "holster,bash" ), "P15az.5 anims: the missing labels are listed in order" );
	ShieldMissingLabels( 0xfu, buf, 8 );
	Check( strlen( buf ) < 8, "P15az.5 anims: a small buffer is never overrun" );
	ShieldMissingLabels( 0xfu, nullptr, 8 );
	Check( ShieldMissingLabels( 0xfu, buf, 0 ) == 0, "P15az.5 anims: a null or empty buffer is refused" );

	// the four names in a shuffled order resolve by NAME (not by index), case-insensitive
	const char *const shuffled[] = { "holster", "BASH", "Draw", "idle" };
	FakeModel fm( shuffled, 4 );
	const ShieldAnimSet set = ResolveShield( fm.hdr );
	Check( set.seq[(int)ShieldRole::Idle] == 3 && set.seq[(int)ShieldRole::Draw] == 2 && set.seq[(int)ShieldRole::Holster] == 0 && set.seq[(int)ShieldRole::Bash] == 1 && ShieldMissingMask( set ) == 0
		&& ShieldSetComplete( set, true ) && ShieldSetComplete( set, false ), "P15az.5 anims: a header with the 4 names in a shuffled order resolves by name, case-insensitive, and is complete" );
	// no bash: complete for a shield that cannot bash, incomplete for one that can
	const char *const noBash[] = { "idle", "draw", "holster" };
	FakeModel nb( noBash, 3 );
	const ShieldAnimSet ns = ResolveShield( nb.hdr );
	Check( ShieldSetComplete( ns, false ) && !ShieldSetComplete( ns, true ), "P15az.5 anims: a model without bash is complete for a shield that cannot bash and incomplete for a bashable one" );
	// each of the three required roles missing
	const char *const noIdle[] = { "draw", "holster", "bash" };
	const char *const noDraw[] = { "idle", "holster", "bash" };
	const char *const noHolster[] = { "idle", "draw", "bash" };
	FakeModel mi( noIdle, 3 ), md( noDraw, 3 ), mh( noHolster, 3 );
	Check( !ShieldSetComplete( ResolveShield( mi.hdr ), false ) && !ShieldSetComplete( ResolveShield( md.hdr ), false ) && !ShieldSetComplete( ResolveShield( mh.hdr ), false ),
		"P15az.5 anims: a model missing idle, draw or holster is incomplete even when the shield cannot bash" );
	// a gun set is NOT a shield set: no fallbacks
	const char *const gun[] = { "idle", "idle_empty", "draw", "draw_initial", "draw_empty", "shoot", "shoot_empty", "reload", "reload_empty", "holster", "holster_empty" };
	FakeModel gm( gun, 11 );
	ShieldMissingLabels( ShieldMissingMask( ResolveShield( gm.hdr )), buf, sizeof( buf ));
	Check( !strcmp( buf, "bash" ), "P15az.5 anims: a gun model has idle, draw and holster but not bash" );
}

void TestShieldModelsComplete( void )
{
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( !e.shieldAnims || e.weaponId >= 59 )
			continue;
		char path[128];
		sprintf_s( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", e.code, e.code );
		int idx = 0;
		gEngfuncs.CL_LoadModel( path, &idx );
		const studiohdr_t *hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
		if( !hdr )
		{
			gEngfuncs.Con_Printf( "SKIP TestShieldModelsComplete: %s v_ model not installed (run scripts\\import-dev-assets.bat)\n", e.code );
			continue;
		}
		const bool bashable = e.weaponId == WEAPON_BALLISTICSHIELD ? BALLISTICSHIELD_BASHABLE : false;
		char list[100], name[200];
		const tf_weapon_anim::ShieldAnimSet set = tf_weapon_anim::ResolveShield( hdr );
		const uint32_t mask = tf_weapon_anim::ShieldMissingMask( set );
		tf_weapon_anim::ShieldMissingLabels( mask, list, sizeof( list ));
		sprintf_s( name, sizeof( name ), "P15az.5 shield model: %s v_ model has the required animations idle, draw, holster (missing: %s)", e.code, list );
		Check( tf_weapon_anim::ShieldSetComplete( set, bashable ), name );
		using tf_weapon_anim::ShieldRole;
		if( tf_weapon_anim::ShieldSetComplete( set, bashable ))
		{
			Check( Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)ShieldRole::Draw] ), BALLISTICSHIELD_DRAW_ANIM_TIME, 0.03 ) && Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)ShieldRole::Holster] ), BALLISTICSHIELD_HOLSTER_ANIM_TIME, 0.03 )
				&& Near( tf_shoot_anim::SequenceLength( hdr, set.seq[(int)ShieldRole::Idle] ), BALLISTICSHIELD_IDLE_ANIM_TIME, 0.03 ), "P15az.5 shield model: draw and holster 0.467 s, idle 4.0 s (the fallback lengths are the model's)" );
			Check( tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)ShieldRole::Draw] ) && tf_view_tilt::IsTiltSequence( hdr, set.seq[(int)ShieldRole::Holster] ), "P15az.5 shield model: draw and holster tilt the view (P15r target_view camera bone)" );
		}
	}
	// the p_ model only needs idle
	int idx = 0;
	gEngfuncs.CL_LoadModel( BALLISTICSHIELD_P_MODEL, &idx );
	const studiohdr_t *ph = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	if( !ph )
		gEngfuncs.Con_Printf( "SKIP TestShieldModelsComplete (p_ model): the ballistic shield p_ model is not installed\n" );
	else
		Check( tf_shoot_anim::FindSequenceByLabel( ph, "idle" ) >= 0, "P15az.5 shield model: the p_ ballistic shield model has idle (no idle_empty needed)" );
}

void TestShieldRegistry( void )
{
	using tf_weapon_registry::WeaponClass;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( WEAPON_BALLISTICSHIELD );
	Check( e && e == tf_weapon_registry::FindByCode( "ballistic-shield" ) && e == tf_weapon_registry::FindByClassname( "weapon_ballisticshield" ) && e->weaponId == 43 && e->weaponClass == WeaponClass::Shield
		&& !strcmp( e->playerModel, BALLISTICSHIELD_P_MODEL ) && !strcmp( e->holdExt, "shielded" ) && Near( e->weightKg, 8.0 ) && e->lastShotAnim == -1, "P15az.5 registry: the row (id 43, class Shield, p_ model, hold shielded, 8.0 kg, no last-shot animation)" );
	Check( e && e->shieldAnims && !e->namedAnims && !e->grenadeAnims && !e->shotgunAnims && !e->meleeAnims, "P15az.5 registry: the row sets the shield set only" );
	bool exclusive = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &x = tf_weapon_registry::At( i );
		exclusive = exclusive && ( (int)x.namedAnims + (int)x.grenadeAnims + (int)x.shotgunAnims + (int)x.meleeAnims + (int)x.shieldAnims ) <= 1;
	}
	Check( exclusive, "P15az.5 registry: no row has two animation sets" );
	Check( !strcmp( tf_weapon_registry::WeaponClassName( WeaponClass::Shield ), "shield" ) && tf_weapon_registry::HidesCrosshair( WeaponClass::Shield ) && !tf_weapon_registry::HidesHipCrosshair( WeaponClass::Shield )
		&& !tf_weapon_registry::BotMayCarry( WeaponClass::Shield ) && tf_weapon_registry::BotMayCarry( WeaponClass::Rifle ) && tf_weapon_registry::BotMayCarry( WeaponClass::Melee ),
		"P15az.5 registry: the class is named shield, shows no crosshair, and no bot may carry it" );
	Check( !tf_player_anim::HasReloadPose( WeaponClass::Shield ) && tf_player_anim::ForClass( WeaponClass::Shield ) != nullptr, "P15az.5 player anim: the shield class has a hold set (the deploy extension) and no reload pose" );
	// exactly one registry row is a shield, and its context says so
	int shields = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
		if( tf_weapon_registry::At( i ).weaponClass == WeaponClass::Shield )
			shields++;
	Check( shields == 1, "P15az.5 registry: one shield row today (the ballistic shield)" );
	// the armoury item 19 (the Counter-Strike tactical shield)
	const tf_armoury::ItemMap *m = tf_armoury::Find( 19 );
	Check( m && !strcmp( m->classname, "weapon_ballisticshield" ) && !strcmp( tf_armoury::ModelFor( *m ), BALLISTICSHIELD_P_MODEL ) && BALLISTICSHIELD_ARMOURY_ITEM == 19 && tf_armoury::Find( 16 ) == nullptr,
		"P15az.5 armoury: item 19 gives the ballistic shield (its p_ model); item 16 (the kevlar) stays unmapped" );
	// the loadout catalogue
	const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( "weapon_ballisticshield" );
	Check( c && c->slot == tf_loadout_choice::Slot::Primary && !strcmp( c->token, "ballisticshield" ) && !strcmp( c->displayName, "Ballistic Shield" ) && c == tf_loadout_choice::FindByToken( "ballisticshield" )
		&& strlen( c->token ) <= (size_t)tf_loadout_choice::kMaxTokenLength, "P15az.5 loadout: the catalogue row is in the Primary slot (token ballisticshield, name Ballistic Shield)" );
}


// ---- P15az.6: the shield's protection (the pure rule and geometry; the server side is tf_test_shield)
bool V3Near( const float a[3], float x, float y, float z, float eps = 0.001f ) { return Near( a[0], x, eps ) && Near( a[1], y, eps ) && Near( a[2], z, eps ); }

void TestShieldReduce( void )
{
	using tf_shield::ReduceDamage;
	Check( ReduceDamage( 0, 80 ) == 0 && ReduceDamage( 79, 80 ) == 0 && ReduceDamage( 80, 80 ) == 0, "P15az.6 reduce: 0, 79 and 80 points become 0 with reduction 80" );
	Check( ReduceDamage( 81, 80 ) == 1 && ReduceDamage( 115, 80 ) == 35 && ReduceDamage( 1000, 80 ) == 920, "P15az.6 reduce: 81 -> 1, 115 -> 35 (the AWP), 1000 -> 920" );
	Check( ReduceDamage( -5, 80 ) == 0 && ReduceDamage( 50, 0 ) == 50 && ReduceDamage( 50, -10 ) == 50 && ReduceDamage( 0, 0 ) == 0, "P15az.6 reduce: a negative damage is 0, reduction 0 or negative leaves the damage" );
	CBasePlayerShield *sh = nullptr;
	ShieldSim s;
	sh = s.w->AsShield();
	Check( sh && tf_shield::ReduceDamage( 34, sh->DamageReduction()) == 0 && tf_shield::ReduceDamage( 113, sh->DamageReduction()) == 33, "P15az.6 reduce: the number is read from the ballistic shield's damage reduction property (80)" );
	Check( !strcmp( s.w->HitSound(), BALLISTICSHIELD_HIT_SOUND ) && !strcmp( BALLISTICSHIELD_HIT_SOUND, "weapons/ballistic-shield/hit_ballistic-shield.wav" ), "P15az.6 reduce: the shield's hit sound is its own file" );
	Check( tf_ballistics::kHitShield == 8 && tf_ballistics::PlayerHitgroupMultiplier( tf_ballistics::kHitShield ) == 1.0f, "P15az.6 reduce: the shield hit group is 8 and takes no multiplier" );
}

void TestShieldBox( void )
{
	using namespace tf_shield;
	float id[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 0 } };
	const float mins[3] = { -10, -5, -2 }, maxs[3] = { 10, 5, 2 };
	Box b = BoxFromBone( id, mins, maxs );
	Check( V3Near( b.centre, 0, 0, 0 ) && V3Near( b.half, 10, 5, 2 ), "P15az.6 box: an identity bone gives the centred box with the hitbox half sizes" );
	float f = -1.0f;
	const float a1[3] = { -20, 0, 0 }, a2[3] = { 20, 0, 0 };
	Check( SegmentHitsBox( b, a1, a2, f ) && Near( f, 0.25 ), "P15az.6 box: a segment through the centre enters at fraction 0.25" );
	const float m1[3] = { -20, 0, 2.01f }, m2[3] = { 20, 0, 2.01f }, h1[3] = { -20, 0, 1.99f }, h2[3] = { 20, 0, 1.99f };
	Check( !SegmentHitsBox( b, m1, m2, f ) && SegmentHitsBox( b, h1, h2, f ), "P15az.6 box: a parallel segment 0.01 above the top face misses, 0.01 below hits" );
	const float in1[3] = { 1, 1, 0 }, in2[3] = { 30, 0, 0 };
	Check( SegmentHitsBox( b, in1, in2, f ) && Near( f, 0.0 ), "P15az.6 box: a segment starting inside enters at fraction 0" );
	const float e1[3] = { -20, 0, 0 }, e2[3] = { -12, 0, 0 };
	Check( !SegmentHitsBox( b, e1, e2, f ), "P15az.6 box: a segment that ends before the box misses" );
	const float p1[3] = { -20, 1, 1 }, p2[3] = { 20, 1, 1 }, o1[3] = { -20, 6, 1 }, o2[3] = { 20, 6, 1 };
	Check( SegmentHitsBox( b, p1, p2, f ) && !SegmentHitsBox( b, o1, o2, f ), "P15az.6 box: a segment parallel to a face is inside or outside its slab" );
	const float d1[3] = { 0, 0, 0 };
	Check( SegmentHitsBox( b, d1, d1, f ) && Near( f, 0.0 ) && !SegmentHitsBox( b, a1, a1, f ), "P15az.6 box: a zero length segment is a point test" );

	// rotated: yaw 90 turns the long axis along world y
	float yaw90[4][3];
	const float o0[3] = { 0, 0, 0 }, ang90[3] = { 0, 90, 0 };
	FromOriginAngles( o0, ang90, yaw90 );
	Box r = BoxFromBone( yaw90, mins, maxs );
	const float x1[3] = { -20, 0, 0 }, x2[3] = { 20, 0, 0 };
	Check( SegmentHitsBox( r, x1, x2, f ) && Near( f, 0.375 ), "P15az.6 box: the box turned 90 degrees in yaw is 5 u wide along world x (enters at x = -5, fraction 0.375)" );
	// roll 30 and a translation: a segment along the box's own first axis through its centre enters at 0.25 whatever the rotation
	const float org[3] = { 100, -40, 7 }, ang[3] = { 20, 33, 30 };
	float m[4][3];
	FromOriginAngles( org, ang, m );
	Box t = BoxFromBone( m, mins, maxs );
	const float s1[3] = { t.centre[0] - t.axis[0][0] * 20, t.centre[1] - t.axis[0][1] * 20, t.centre[2] - t.axis[0][2] * 20 };
	const float s2[3] = { t.centre[0] + t.axis[0][0] * 20, t.centre[1] + t.axis[0][1] * 20, t.centre[2] + t.axis[0][2] * 20 };
	Check( SegmentHitsBox( t, s1, s2, f ) && Near( f, 0.25, 0.001 ), "P15az.6 box: a rotated, moved box is hit along its own axis at 0.25" );
	const float n1[3] = { t.centre[0] + t.axis[2][0] * 2.05f - t.axis[0][0] * 20, t.centre[1] + t.axis[2][1] * 2.05f - t.axis[0][1] * 20, t.centre[2] + t.axis[2][2] * 2.05f - t.axis[0][2] * 20 };
	const float n2[3] = { n1[0] + t.axis[0][0] * 40, n1[1] + t.axis[0][1] * 40, n1[2] + t.axis[0][2] * 40 };
	Check( !SegmentHitsBox( t, n1, n2, f ), "P15az.6 box: 0.05 above the top face of the rotated box misses" );
	// a translated bone and an off-centre hitbox
	float tr[4][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 100, 0, 0 } };
	const float om[3] = { -1, -2, -3 }, ox[3] = { 3, 2, 1 };
	Box off = BoxFromBone( tr, om, ox );
	Check( V3Near( off.centre, 101, 0, -1 ) && V3Near( off.half, 2, 2, 2 ), "P15az.6 box: a translated bone and an off-centre hitbox give the centre (101, 0, -1), half sizes 2" );
	float c[3];
	BoxCorner( off, 7, c );
	Check( V3Near( c, 103, 2, 1 ), "P15az.6 box: corner 7 is the max corner" );
	BoxCorner( off, 0, c );
	Check( V3Near( c, 99, -2, -3 ), "P15az.6 box: corner 0 is the min corner" );
}

void TestShieldMatrix( void )
{
	using namespace tf_shield;
	const float zero[3] = { 0, 0, 0 };
	float m[4][3];
	const float yaw[3] = { 0, 90, 0 }, pitch[3] = { 90, 0, 0 }, roll[3] = { 0, 0, 90 };
	FromOriginAngles( zero, yaw, m );
	Check( V3Near( m[0], 0, 1, 0 ) && V3Near( m[1], -1, 0, 0 ) && V3Near( m[2], 0, 0, 1 ), "P15az.6 matrix: yaw 90 turns forward to +y, left to -x" );
	FromOriginAngles( zero, pitch, m );
	Check( V3Near( m[0], 0, 0, -1 ) && V3Near( m[2], 1, 0, 0 ), "P15az.6 matrix: pitch 90 points forward down (the engine pitch sign)" );
	FromOriginAngles( zero, roll, m );
	Check( V3Near( m[1], 0, 0, 1 ) && V3Near( m[2], 0, -1, 0 ), "P15az.6 matrix: roll 90 turns left to up" );
	// Concat: the parent a quarter turn in yaw at (10, 0, 0), the child 1 u ahead of it
	float par[4][3], loc[4][3], out[4][3];
	const float po[3] = { 10, 0, 0 }, lo[3] = { 1, 0, 0 };
	FromOriginAngles( po, yaw, par );
	FromOriginAngles( lo, zero, loc );
	Concat( par, loc, out );
	Check( V3Near( out[3], 10, 1, 0 ) && V3Near( out[0], 0, 1, 0 ), "P15az.6 matrix: Concat puts the child 1 u along the parent's forward (10, 1, 0), turned with it" );
	// InvertRigid and TransformPoint
	const float ro[3] = { 5, -7, 3 }, ra[3] = { 20, 40, 60 };
	float g[4][3], inv[4][3], idm[4][3];
	FromOriginAngles( ro, ra, g );
	InvertRigid( g, inv );
	Concat( g, inv, idm );
	Check( V3Near( idm[0], 1, 0, 0, 0.0005f ) && V3Near( idm[1], 0, 1, 0, 0.0005f ) && V3Near( idm[2], 0, 0, 1, 0.0005f ) && V3Near( idm[3], 0, 0, 0, 0.0005f ), "P15az.6 matrix: a matrix times its inverse is the identity" );
	const float pt[3] = { 1, 2, 3 };
	float w[3], back[3];
	TransformPoint( g, pt, w );
	TransformPoint( inv, w, back );
	Check( V3Near( back, 1, 2, 3, 0.001f ), "P15az.6 matrix: TransformPoint and the inverse bring a point back" );
}

void TestShieldCarry( void )
{
	using namespace tf_shield;
	Check( CarryOf( false, true, true ) == Carry::None && CarryOf( false, true, false ) == Carry::None, "P15az.6 carry: a dead holder protects nobody" );
	Check( CarryOf( true, false, false ) == Carry::None && CarryOf( true, false, true ) == Carry::None, "P15az.6 carry: a living player without a shield has none" );
	Check( CarryOf( true, true, true ) == Carry::InHand && CarryOf( true, true, false ) == Carry::OnBack, "P15az.6 carry: active = in hand, carried but not active = on the back" );
	Check( !strcmp( CarryName( Carry::None ), "none" ) && !strcmp( CarryName( Carry::InHand ), "hand" ) && !strcmp( CarryName( Carry::OnBack ), "back" ), "P15az.6 carry: the names" );
	Check( !strcmp( KindName( Kind::Bullet ), "bullet" ) && !strcmp( KindName( Kind::Melee ), "melee" ) && !strcmp( KindName( Kind::Blast ), "blast" ), "P15az.6 carry: the hit kind names" );
}

void TestShieldHook( void )
{
	using namespace tf_shield;
	auto reduces = []( int bits ) { return HookReduces( bits, DMG_BULLET, DMG_SLASH, DMG_CLUB, DMG_BLAST ); };
	Check( reduces( DMG_SLASH ) && reduces( DMG_CLUB ) && reduces( DMG_BLAST ) && reduces( DMG_SLASH | DMG_NEVERGIB ), "P15az.6 hook: slash, club and blast damage are reduced" );
	Check( !reduces( DMG_BULLET ) && !reduces( DMG_BULLET | DMG_BLAST ) && !reduces( DMG_BULLET | DMG_NEVERGIB ), "P15az.6 hook: a bullet is never reduced by the hook (the bullet loop did it)" );
	Check( !reduces( DMG_FALL ) && !reduces( DMG_DROWN ) && !reduces( DMG_BURN ) && !reduces( DMG_GENERIC ) && !reduces( DMG_ACID ) && !reduces( 0 ), "P15az.6 hook: falls, drowning, burns and generic damage are not reduced" );
	Check( HookKind( DMG_BLAST, DMG_BLAST ) == Kind::Blast && HookKind( DMG_SLASH, DMG_BLAST ) == Kind::Melee && HookKind( DMG_CLUB, DMG_BLAST ) == Kind::Melee, "P15az.6 hook: a blast is a blast, slash and club are melee" );
}

void ShieldSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestShieldBase();
	TestShieldContext();
	TestShieldAnimSet();
	TestShieldModelsComplete();
	TestShieldRegistry();
	TestShieldReduce();
	TestShieldBox();
	TestShieldMatrix();
	TestShieldCarry();
	TestShieldHook();
	gEngfuncs.Con_Printf( "tf_shield_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Shield_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_shield_selftest", ShieldSelfTest_f );
}

#endif // TF_DEV_TESTS
