/*
tf_ghost_selftest.cpp - tf_ghost_selftest console command (Tactical Force P15cf.2)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises the pure Ghost rules (game_shared/tf_ghost_rules.h) against the Create server map rule. P15cf.6 to P15cf.8 add to it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_ghost_rules.h"
#include "tf_create_server.h"
#include "tf_game_mode.h"
#include "tf_loadout_choice.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_speed.h"
#include "bot/tf_bot_shieldcarry.h"
#include "tf_damage_kind.h"
#include "tf_vip_rules.h"
#include <stdio.h>
#include "tf_armour.h"
#include "weapons/tf_melee.h"
#include "weapons/tf_shield.h"
#include <string.h>
#include <math.h>

namespace {

int g_passed, g_failed;

const char *Fmt( const char *f, const char *a )
{
	static char buf[256];
	snprintf( buf, sizeof( buf ), f, a );
	return buf;
}

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestMapRule( void )
{
	const char *const maps[] = { "de_dust2_cz", "DE_Nuke", "cs_office", "CS_Italy", "as_oilrig", "AS_x", "fy_iceworld", "aim_map", "crossfire", "tf_arena", "", nullptr };
	const bool want[] = { true, true, true, true, true, true, false, false, false, false, false, false };
	bool ok = true, agree = true;
	for( int i = 0; i < 12; i++ )
	{
		ok = ok && tf_ghost_rules::MapAllowsGhost( maps[i] ) == want[i];
		agree = agree && tf_ghost_rules::MapAllowsGhost( maps[i] ) == tf_create_server::MapFits( tf_create_server::GamePlay::Ghost, maps[i] );
	}
	Check( ok, "MapAllowsGhost: de_ cs_ as_ (any case) yes; fy_ aim_ others empty nullptr no" );
	Check( agree, "MapAllowsGhost agrees with MapFits( Ghost ) over 12 names" );
}

// Ghost's round rules per map prefix: the mission of the prefix, the same as Default (decision 15)
void TestMissions( void )
{
	using namespace tf_game_mode;
	Check( Resolve( "ghost", "de_x", true ).mode == Mode::BombDefuse && Resolve( "", "de_x", true ).mode == Mode::BombDefuse, "Ghost on de_: the Default bomb defuse mission" );
	Check( Resolve( "ghost", "as_x", true ).mode == Mode::VipAssassination && Resolve( "", "as_x", true ).mode == Mode::VipAssassination, "Ghost on as_: the Default VIP mission" );
	Check( Resolve( "ghost", "cs_x", true ).mode == Mode::HostageRescue && Resolve( "", "cs_x", true ).mode == Mode::HostageRescue, "Ghost on cs_: hostage rescue as Default (P15cm.1, H2)" );
	Check( PlaysTeamRounds( Resolve( "ghost", "de_x", true ).mode ) && PlaysTeamRounds( Resolve( "ghost", "as_x", true ).mode ) && PlaysTeamRounds( Resolve( "ghost", "cs_x", true ).mode ), "Ghost plays team rounds on every fitting map" );
}

// P15cf.6 (D6.1): what a Rebel of a Ghost match may carry, over every row of the registry
void TestGhostMayCarry( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	Check( tf_ghost_rules::GhostMayCarry( (int)WC::Melee, false ), "GhostMayCarry: the knife (melee) yes" );
	Check( tf_ghost_rules::GhostMayCarry( (int)WC::Grenade, false ), "GhostMayCarry: the flashbang (a grenade that is not a frag) yes" );
	Check( !tf_ghost_rules::GhostMayCarry( (int)WC::Grenade, true ), "GhostMayCarry: the M61 (a frag) no" );
	Check( tf_ghost_rules::GhostMayCarry( (int)WC::Equipment, false ), "GhostMayCarry: the C4 (equipment) yes" );
	Check( !tf_ghost_rules::GhostMayCarry( (int)WC::Shield, false ) && !tf_ghost_rules::GhostMayCarry( (int)WC::Shield, true ), "GhostMayCarry: a ghost never carries a shield (P15cu.3, Q7)" );
	bool guns = true, sawGun = false, registry = true, shieldRows = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const tf_grenade::Def *gd = tf_grenade::DefFor( e.weaponId );
		const bool frag = gd && gd->blastKind == tf_grenade::BlastKind::Frag;
		const bool gun = e.weaponClass == WC::Pistol || e.weaponClass == WC::Shotgun || e.weaponClass == WC::Rifle || e.weaponClass == WC::MarksmanRifle || e.weaponClass == WC::SniperRifle || e.weaponClass == WC::SubmachineGun;
		if( gun )
		{
			sawGun = true;
			guns = guns && !tf_ghost_rules::GhostMayCarry( (int)e.weaponClass, frag );
		}
		if( e.weaponClass == WC::Tool )
			registry = registry && !tf_ghost_rules::GhostMayCarry( (int)e.weaponClass, frag );
		if( e.weaponClass == WC::Shield )
			shieldRows = shieldRows && !tf_ghost_rules::GhostMayCarry( (int)e.weaponClass, frag );
	}
	Check( shieldRows, "GhostMayCarry: every shield row of the registry no" );
	Check( sawGun && guns && registry, "GhostMayCarry: every pistol, shotgun, rifle, marksman, sniper and SMG row of the registry no, and the tools" );
}

const tf_loadout_choice::Choice *Row( const char *classname )
{
	return tf_loadout_choice::FindByClassname( classname );
}

// P15cf.6 (D6.2): the filter of the spawn loadout
void TestFilterLoadout( void )
{
	using namespace tf_loadout_choice;
	auto full = [&]( const char *primary, int flash ) {
		Loadout l;
		memset( &l, 0, sizeof( l ));
		l.slot[(int)Slot::Primary] = Row( primary );
		l.slot[(int)Slot::Secondary] = Row( "weapon_hkusp" );
		l.slot[(int)Slot::Melee] = Row( "weapon_knife" );
		l.slot[(int)Slot::Explosive] = Row( "weapon_m61" );
		l.slot[(int)Slot::Flash] = flash > 0 ? Row( "weapon_flashbang" ) : nullptr;
		l.slot[(int)Slot::Armor] = Row( "item_assaultsuit" );
		for( int s = 0; s < kSlotCount; s++ )
			l.count[s] = l.slot[s] ? 1 : 0;
		l.count[(int)Slot::Explosive] = flash > 0 ? 2 : 0;
		l.count[(int)Slot::Flash] = flash;
		return l;
	};
	Loadout l = full( "weapon_ak47", 3 );
	const int cleared = tf_ghost_rules::FilterLoadout( l );
	Check( cleared == 3 && !l.slot[(int)Slot::Primary] && !l.slot[(int)Slot::Secondary] && !l.slot[(int)Slot::Explosive], "FilterLoadout: a full profile (AK-47, USP, M61, flashbangs, armour): gun, pistol and frag cleared (3)" );
	Check( l.slot[(int)Slot::Armor] && ArmorOf( l ) == ArmorKind::KevlarHelmet, "FilterLoadout: the Kevlar + Helmet stays (P15cu.3, Q8)" );
	Check( l.slot[(int)Slot::Melee] && !strcmp( l.slot[(int)Slot::Melee]->classname, "weapon_knife" ) && l.slot[(int)Slot::Flash] && l.count[(int)Slot::Flash] == 3, "FilterLoadout: the knife and the 3 flashbangs stay" );
	l = full( "weapon_ballisticshield", 3 );
	tf_ghost_rules::FilterLoadout( l );
	Check( !l.slot[(int)Slot::Primary] && l.count[(int)Slot::Primary] == 0 && l.slot[(int)Slot::Melee] && l.count[(int)Slot::Flash] == 3, "FilterLoadout: the shield is cleared (the function has no map input: de_, cs_ and as_ alike), the knife and flashbangs stay" );
	l = full( "weapon_ballisticshield", 3 );
	l.slot[(int)Slot::Armor] = Row( "item_kevlar" );
	l.slot[(int)Slot::Secondary] = nullptr; l.slot[(int)Slot::Explosive] = nullptr;
	Check( tf_ghost_rules::FilterLoadout( l ) == 1 && !l.slot[(int)Slot::Primary] && ArmorOf( l ) == ArmorKind::Kevlar, "FilterLoadout: only a shield and Kevlar: the shield is cleared (1), the Kevlar stays" );
	l = full( "weapon_ak47", 0 );
	l.slot[(int)Slot::Armor] = nullptr;
	tf_ghost_rules::FilterLoadout( l );
	Check( ArmorOf( l ) == ArmorKind::None, "FilterLoadout: a profile with no armour gets none" );
	l = full( "weapon_ak47", 0 );
	tf_ghost_rules::FilterLoadout( l );
	Check( !l.slot[(int)Slot::Flash] && l.count[(int)Slot::Flash] == 0 && !l.slot[(int)Slot::Primary], "FilterLoadout: a loadout without a flashbang gets none (nothing added in its place)" );
	Loadout e;
	memset( &e, 0, sizeof( e ));
	Check( tf_ghost_rules::FilterLoadout( e ) == 0 && !e.slot[(int)Slot::Melee] && !e.slot[(int)Slot::Flash], "FilterLoadout: an empty loadout stays empty (the server adds the knife)" );
}

// P15cu.4 (Q7, Q13; replaces P15cg.4): the Special Force of a Ghost match never carry a sniper or marksman rifle, and may carry the shield
void TestSpecialForceMayCarry( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	bool banned = true, others = true, sawOther = false, shield = false, sawShield = false;
	int bannedRows = 0;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass == WC::SniperRifle || e.weaponClass == WC::MarksmanRifle )
		{
			bannedRows++;
			banned = banned && !tf_ghost_rules::SpecialForceMayCarry( (int)e.weaponClass );
			Check( !tf_ghost_rules::SpecialForceMayCarry( (int)e.weaponClass ), Fmt( "SpecialForceMayCarry: the sniper / marksman row %s no", e.classname ));
		}
		else if( e.weaponClass == WC::Shield ) { sawShield = true; shield = tf_ghost_rules::SpecialForceMayCarry( (int)e.weaponClass ); }
		else { sawOther = true; others = others && tf_ghost_rules::SpecialForceMayCarry( (int)e.weaponClass ); }
	}
	Check( bannedRows == 5 && banned, "SpecialForceMayCarry: five rows banned today (AWP, Scout, AR-10, Dragunov, AUG A3); a sixth sniper shows up here" );
	Check( sawShield && shield, "SpecialForceMayCarry: the shield row yes (Q7)" );
	Check( sawOther && others, "SpecialForceMayCarry: every other registry row (rifles, shotguns, SMGs, pistols, grenades, melee, C4, tools) yes" );
}

void TestSniperBanNote( void )
{
	Check( !strcmp( tf_ghost_rules::kSniperBanNote, "Sniper rifles are not allowed for Special Force in Ghost" ), "kSniperBanNote: the decided wording (Q15)" );
}

void TestFilterSpecialForceLoadout( void )
{
	using namespace tf_loadout_choice;
	auto mk = [&]( const char *primary ) {
		Loadout l;
		memset( &l, 0, sizeof( l ));
		l.slot[(int)Slot::Primary] = primary ? Row( primary ) : nullptr;
		l.slot[(int)Slot::Secondary] = Row( "weapon_hkusp" );
		l.slot[(int)Slot::Melee] = Row( "weapon_knife" );
		l.slot[(int)Slot::Explosive] = Row( "weapon_m61" );
		l.slot[(int)Slot::Flash] = Row( "weapon_flashbang" );
		l.slot[(int)Slot::Armor] = Row( "item_assaultsuit" );
		for( int s = 0; s < kSlotCount; s++ )
			l.count[s] = l.slot[s] ? 1 : 0;
		l.count[(int)Slot::Explosive] = 2;
		l.count[(int)Slot::Flash] = 3;
		return l;
	};
	Loadout l = mk( "weapon_awp" );
	const int n = tf_ghost_rules::FilterSpecialForceLoadout( l );
	Check( n == 1 && !l.slot[(int)Slot::Primary] && l.count[(int)Slot::Primary] == 0, "FilterSpecialForceLoadout: an AWP Primary is cleared (slot and count), returns 1" );
	Check( l.slot[(int)Slot::Secondary] && l.slot[(int)Slot::Melee] && l.slot[(int)Slot::Explosive] && l.count[(int)Slot::Explosive] == 2 && l.slot[(int)Slot::Flash] && l.count[(int)Slot::Flash] == 3 && l.slot[(int)Slot::Armor], "FilterSpecialForceLoadout: pistol, knife, M61 x2, flashbang x3 and armour are kept" );
	static const char *const k_banned[] = { "weapon_scout", "weapon_ar10", "weapon_dragunov", "weapon_aug" };
	for( const char *cn : k_banned )
	{
		l = mk( cn );
		Check( tf_ghost_rules::FilterSpecialForceLoadout( l ) == 1 && !l.slot[(int)Slot::Primary], Fmt( "FilterSpecialForceLoadout: a %s Primary is cleared (1)", cn ));
	}
	static const char *const k_kept[] = { "weapon_ak47", "weapon_famasg2", "weapon_galil", "weapon_m4a1", "weapon_sg552", "weapon_m3", "weapon_xm1014", "weapon_mac10", "weapon_mp5navy", "weapon_mp7", "weapon_p90", "weapon_ump45", "weapon_ballisticshield" };
	for( const char *cn : k_kept )
	{
		l = mk( cn );
		Check( tf_ghost_rules::FilterSpecialForceLoadout( l ) == 0 && l.slot[(int)Slot::Primary] && l.slot[(int)Slot::Armor], Fmt( "FilterSpecialForceLoadout: a %s Primary is kept (0)", cn ));
	}
	l = mk( nullptr );
	Check( tf_ghost_rules::FilterSpecialForceLoadout( l ) == 0 && !l.slot[(int)Slot::Primary] && l.slot[(int)Slot::Secondary], "FilterSpecialForceLoadout: an empty Primary is unchanged (0)" );
	Loadout e;
	memset( &e, 0, sizeof( e ));
	Check( tf_ghost_rules::FilterSpecialForceLoadout( e ) == 0 && !e.slot[(int)Slot::Melee], "FilterSpecialForceLoadout: an empty loadout stays empty (0)" );
}

void TestShieldPickupPerTeam( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	Check( tf_ghost_rules::SpecialForceMayCarry( (int)WC::Shield ), "shield pick-up: the Special Force may take it (P15cu.4, Q7; as_ keeps the VIP ban P15ba.4, tested in tf_vip_selftest)" );
	// P15cu.3 (Q7): a Rebel is refused it on every map (the rule has no map input: de_, cs_ and as_ alike)
	Check( !tf_ghost_rules::GhostMayCarry( (int)WC::Shield, false ), "shield pick-up: a Rebel is refused it on de_, cs_ and as_ (P15cu.3)" );
}

void TestVipKitInGhost( void )
{
	int keptGhost = 0, keptNormal = 0;
	bool inHandKept = false;
	for( int i = 0; i < tf_vip_rules::KitCount(); i++ )
	{
		const char *cn = tf_vip_rules::KitAt( i ).classname;
		if( tf_ghost_rules::VipKitRowKept( cn, true ))
		{
			keptGhost++;
			if( !strcmp( cn, tf_vip_rules::kKitInHand )) inHandKept = true;
		}
		if( tf_ghost_rules::VipKitRowKept( cn, false )) keptNormal++;
	}
	Check( keptGhost == tf_vip_rules::KitCount(), "VipKitRowKept: in a Ghost match every row stays, the shield too (P15cu.4, Q7)" );
	Check( inHandKept, "VipKitRowKept: the Deagle (in hand) stays" );
	Check( keptNormal == tf_vip_rules::KitCount() && keptNormal == 5, "VipKitRowKept: outside Ghost all 5 rows stay" );
	Check( tf_ghost_rules::VipKitRowKept( nullptr, true ) && tf_ghost_rules::VipKitRowKept( "", true ) && tf_ghost_rules::VipKitRowKept( "weapon_nosuchthing", true ), "VipKitRowKept: nullptr, empty and unknown class stay" );
}

void TestShieldBotsInGhost( void )
{
	using namespace tf_bot;
	Check( !ShieldBotsAllowed( ShieldMapRule::Normal, false, true ) && !ShieldBotsAllowed( ShieldMapRule::Normal, true, true ) && !ShieldBotsAllowed( ShieldMapRule::MeleeOnly, false, true ), "ShieldBotsAllowed: a Ghost match -> none" );
	Check( ShieldBotsAllowed( ShieldMapRule::Normal, false, false ) && ShieldBotsAllowed( ShieldMapRule::Normal, false ), "ShieldBotsAllowed: outside Ghost unchanged (allowed)" );
	Check( !ShieldBotsAllowed( ShieldMapRule::Normal, true ) && !ShieldBotsAllowed( ShieldMapRule::MeleeOnly, false ), "ShieldBotsAllowed: the 2-argument forms are unchanged" );
}

// ---- P15cf.7: the visibility rules ----
void TestStill( void )
{
	using namespace tf_ghost_rules;
	StillTrack t;
	bool r = UpdateStill( t, 4.9f, true, 10.0f, -1.0f );
	r = r || UpdateStill( t, 4.9f, true, 10.29f, -1.0f );
	Check( !r, "TestStill: 4.9 u/s on the ground for 0.29 s is not still yet" );
	Check( UpdateStill( t, 4.9f, true, 10.35f, -1.0f ), "TestStill: ... still after 0.3 s" );
	Check( !UpdateStill( t, 5.0f, true, 10.36f, -1.0f ) && !t.still, "TestStill: 5.0 u/s is not still at once" );
	Check( !UpdateStill( t, 4.0f, true, 10.37f, -1.0f ), "TestStill: back under 5 u/s the hold starts over (no flicker)" );
	StillTrack a;
	UpdateStill( a, 0.0f, true, 20.0f, -1.0f );
	Check( UpdateStill( a, 0.0f, true, 20.5f, -1.0f ) && !UpdateStill( a, 0.0f, false, 20.51f, -1.0f ), "TestStill: leaving the ground is not still at once" );
	StillTrack s;
	UpdateStill( s, 0.0f, true, 30.0f, -1.0f );
	Check( !UpdateStill( s, 0.0f, true, 31.0f, 30.5f ) && !s.still, "TestStill: a strike 0.5 s ago is not still" );
	Check( !UpdateStill( s, 0.0f, true, 31.6f, 30.5f ), "TestStill: 1.1 s after the strike the hold starts" );
	Check( UpdateStill( s, 0.0f, true, 31.95f, 30.5f ), "TestStill: ... and he is still 0.3 s later" );
	StillTrack n;
	Check( !UpdateStill( n, nanf( "" ), true, 40.0f, -1.0f ) && !UpdateStill( n, nanf( "" ), true, 41.0f, -1.0f ), "TestStill: a NaN speed is moving" );
	// riding a lift: the caller passes the speed relative to the ground entity, 0 while the absolute speed is 200
	StillTrack lift;
	UpdateStill( lift, 0.0f, true, 50.0f, -1.0f );
	Check( UpdateStill( lift, 0.0f, true, 50.5f, -1.0f ), "TestStill: riding a lift (relative speed 0) is still" );
}

void TestEnemyOpacity( void )
{
	using namespace tf_ghost_rules;
	auto look = []( bool still, bool duck, bool ground, float sp, float since ) { GhostLook l; l.still = still; l.ducking = duck; l.onGround = ground; l.speed2d = sp; l.sinceStrike = since; return l; };
	const float nan = nanf( "" );
	Check( EnemyOpacity( look( true, false, true, 0.0f, 1000.0f )) < 0.0f, "TestEnemyOpacity: still is not sent" );
	Check( EnemyOpacity( look( false, false, true, 0.0f, 1000.0f )) == 0.05f && EnemyOpacity( look( false, false, true, 30.0f, 1000.0f )) == 0.05f && EnemyOpacity( look( false, false, true, 68.75f, 1000.0f )) == 0.05f, "TestEnemyOpacity: 0, 30 and 68.75 u/s are 5 %" );
	const float half = ( 68.75f + 250.0f ) * 0.5f;
	Check( fabsf( EnemyOpacity( look( false, false, true, half, 1000.0f )) - 0.075f ) < 0.0005f, "TestEnemyOpacity: half way (159.375 u/s) is 7.5 %" );
	Check( fabsf( EnemyOpacity( look( false, false, true, 162.25f, 1000.0f )) - 0.0758f ) < 0.0005f && EnemyOpacity( look( false, false, true, 162.25f, 1000.0f )) < 0.10f, "TestEnemyOpacity: 162.25 u/s (the old full run) is about 7.58 %, no longer full" );
	Check( fabsf( EnemyOpacity( look( false, false, true, 250.0f, 1000.0f )) - 0.10f ) < 0.0001f && EnemyOpacity( look( false, false, true, 300.0f, 1000.0f )) == 0.10f, "TestEnemyOpacity: 250 and 300 u/s are 10 %" );
	Check( EnemyOpacity( look( false, true, true, 54.0f, 1000.0f )) == 0.05f && EnemyOpacity( look( false, true, true, 140.0f, 1000.0f )) == 0.05f, "TestEnemyOpacity: crouched and moving is 5 %" );
	Check( EnemyOpacity( look( false, false, false, 0.0f, 1000.0f )) == 0.05f, "TestEnemyOpacity: in the air at 0 u/s is 5 %" );
	Check( EnemyOpacity( look( false, false, true, 0.0f, 0.5f )) == 0.10f && EnemyOpacity( look( true, true, true, 0.0f, 0.5f )) == 0.10f && EnemyOpacity( look( false, true, true, 0.0f, 0.99f )) == 0.10f, "TestEnemyOpacity: the strike window is 10 %, still or crouched too" );
	Check( EnemyOpacity( look( false, false, true, 0.0f, 1.0f )) == 0.05f, "TestEnemyOpacity: 1 s after the strike the window is over" );
	Check( EnemyOpacity( look( false, false, true, nan, 1000.0f )) == 0.05f, "TestEnemyOpacity: a NaN speed is 5 %" );
}

void TestRenderAmt( void )
{
	using namespace tf_ghost_rules;
	Check( RenderAmt( 0.05f ) == 13 && RenderAmt( 0.10f ) == 26 && RenderAmt( 0.40f ) == 102 && RenderAmt( -1.0f ) == 0 && RenderAmt( 2.0f ) == 255, "TestRenderAmt: 5 % -> 13, 10 % -> 26, 40 % -> 102, clamped to 0..255" );
	GhostLook still = { true, false, true, 0.0f, 1000.0f }, run = { false, false, true, 250.0f, 1000.0f }, shieldRun = { false, false, true, 199.15f, 1000.0f }, walk = { false, false, true, 60.0f, 1000.0f }, slash = { true, false, true, 0.0f, 0.2f };
	Check( RenderAmtFor( View::Teammate, still ) == -1 && RenderAmtFor( View::Teammate, run ) == 26 && RenderAmtFor( View::Teammate, slash ) == 26 && RenderAmtFor( View::Teammate, walk ) == 13, "TestRenderAmt: a Rebel teammate sees what the Special Force see: still -1, running 26, slashing 26, walking 13 (P15cg.2, human 2026-12-24; was 102)" );
	Check( RenderAmtFor( View::Teammate, shieldRun ) == RenderAmtFor( View::Enemy, shieldRun ) && RenderAmtFor( View::Teammate, still ) == RenderAmtFor( View::Enemy, still ), "TestRenderAmt: the Teammate view equals the Enemy view" );
	Check( RenderAmtFor( View::Enemy, still ) == -1, "TestRenderAmt: Enemy view of a still ghost is not sent" );
	Check( RenderAmtFor( View::Enemy, walk ) == 13 && RenderAmtFor( View::Enemy, run ) == 26 && RenderAmtFor( View::Enemy, slash ) == 26, "TestRenderAmt: Enemy walking 13, running 26, slashing 26" );
	Check( RenderAmtFor( View::Enemy, shieldRun ) == 22, "TestRenderAmt: Enemy view of a shield ghost at full run (199.15 u/s, 8.6 %) is 22" );
}

void TestSendFor( void )
{
	using namespace tf_ghost_rules;
	GhostLook still = { true, false, true, 0.0f, 1000.0f }, run = { false, false, true, 250.0f, 1000.0f }, walk = { false, false, true, 60.0f, 1000.0f }, slash = { true, false, true, 0.0f, 0.2f };
	int amt = 77;
	Check( SendFor( View::Teammate, still, false, amt ) == Send::NotSent && amt == 77, "TestSendFor: a Rebel not watching a still ghost is sent nothing (the Special Force rule)" );
	Check( SendFor( View::Teammate, run, false, amt ) == Send::Faded && amt == 26 && SendFor( View::Teammate, walk, false, amt ) == Send::Faded && amt == 13 && SendFor( View::Teammate, slash, false, amt ) == Send::Faded && amt == 26, "TestSendFor: a Rebel gets the Special Force amounts: running 26, walking 13, striking 26" );
	amt = 77;
	Check( SendFor( View::Teammate, still, true, amt ) == Send::CameraOnly && amt == 77, "TestSendFor: the Rebel spectator watching a still ghost gets the camera-only entity (amount untouched)" );
	Check( SendFor( View::Teammate, run, true, amt ) == Send::Faded && amt == 26, "TestSendFor: the Rebel spectator watching a moving ghost gets him faded like everybody" );
	amt = 77;
	Check( SendFor( View::Enemy, still, false, amt ) == Send::NotSent && amt == 77, "TestSendFor: Enemy, still -> not sent" );
	Check( SendFor( View::Enemy, run, false, amt ) == Send::Faded && amt == 26, "TestSendFor: Enemy, running at 250 -> Faded 26" );
	Check( SendFor( View::Enemy, walk, false, amt ) == Send::Faded && amt == 13, "TestSendFor: Enemy, walking -> Faded 13" );
	Check( SendFor( View::Enemy, slash, false, amt ) == Send::Faded && amt == 26, "TestSendFor: Enemy, striking while still -> Faded 26" );
	amt = 5;
	Check( SendFor( View::Enemy, still, true, amt ) == Send::NotSent && amt == 5, "TestSendFor: a Special Force spectator watching a still ghost gets nothing (D7.7 kept)" );
	Check( SendFor( View::Enemy, run, true, amt ) == Send::Faded && amt == 26, "TestSendFor: a Special Force spectator watching a running ghost gets 26" );
}

// P15cu.5 (Q10a): the rear 90 degree arc, flat, inclusive at 45 degrees
void TestGhostBackArc( void )
{
	using namespace tf_ghost_rules;
	const float kPi = 3.14159265358979f;
	// the victim at the origin facing yaw `yaw`; the attacker on a 100 u circle `off` degrees away from straight behind (side = +1 / -1)
	const float yaws[4] = { 0.0f, 90.0f, 270.0f, -45.0f };
	const float offs[6] = { 0.0f, 30.0f, 44.0f, 45.0f, 46.0f, 90.0f };
	const bool want[6] = { true, true, true, true, false, false };
	bool allOk = true, allMeasured = true;
	for( int y = 0; y < 4; y++ )
		for( int side = -1; side <= 1; side += 2 )
			for( int k = 0; k < 6; k++ )
			{
				const float ang = ( yaws[y] + 180.0f + side * offs[k] ) * kPi / 180.0f;
				const float off = RearOffDeg( yaws[y], 0.0f, 0.0f, 100.0f * cosf( ang ), 100.0f * sinf( ang ));
				if( FromBehind( off ) != want[k] )
					allOk = false;
				if( fabsf( off - offs[k] ) > 0.05f )
					allMeasured = false;
			}
	Check( allOk, "TestGhostBackArc: behind at 0, 30, 44 and 45 (inclusive) degrees, not at 46 or 90, every victim yaw, both sides" );
	Check( allMeasured, "TestGhostBackArc: the measured angle is the angle off straight behind" );
	Check( RearOffDeg( 0.0f, 0.0f, 0.0f, -100.0f, 0.0f ) < 0.01f && FromBehind( RearOffDeg( 0.0f, 0.0f, 0.0f, -100.0f, 0.0f )), "TestGhostBackArc: straight behind a victim facing east is 0 degrees" );
	Check( RearOffDeg( 0.0f, 0.0f, 0.0f, 100.0f, 0.0f ) > 179.9f && !FromBehind( RearOffDeg( 0.0f, 0.0f, 0.0f, 100.0f, 0.0f )), "TestGhostBackArc: in front is 180 degrees, not behind" );
	// height is not an argument at all: an attacker 100 u above at the same flat spot is the same call
	Check( FromBehind( RearOffDeg( 0.0f, 0.0f, 0.0f, -50.0f, 0.0f )), "TestGhostBackArc: the flat spot decides (height, pitch and crouch are not inputs)" );
	Check( RearOffDeg( 0.0f, 10.0f, 10.0f, 10.0f, 10.0f ) == 180.0f && !FromBehind( 180.0f ), "TestGhostBackArc: an attacker on the victim's spot is 180, not behind" );
	Check( RearOffDeg( 0.0f, 10.0f, 10.0f, 10.5f, 10.0f ) == 180.0f, "TestGhostBackArc: under 1 u flat distance is 180" );
	const float nan = nanf( "" );
	Check( RearOffDeg( nan, 0.0f, 0.0f, -100.0f, 0.0f ) == 180.0f && RearOffDeg( 0.0f, nan, 0.0f, -100.0f, 0.0f ) == 180.0f && RearOffDeg( 0.0f, 0.0f, 0.0f, nan, 0.0f ) == 180.0f, "TestGhostBackArc: NaN inputs are not behind" );
	Check( !FromBehind( nan ) && FromBehind( 45.0f ) && !FromBehind( 45.01f ), "TestGhostBackArc: FromBehind is inclusive at 45, false for NaN" );
	Check( kBackArcHalfDeg == 45.0f && kBackMultiplier == 1.5f, "TestGhostBackArc: the constants are 45 degrees and x 1.5" );
}

// P15cu.5 (D5.3): who gets the x 1.5
void TestGhostKnifeMultiplier( void )
{
	using namespace tf_ghost_rules;
	const int sf = 2, rebel = 1;
	Check( KnifeMultiplier( true, true, sf, true, true ) == 1.5f, "TestGhostKnifeMultiplier: a living ghost's knife on a Special Force player from behind in a Ghost match is x 1.5" );
	Check( KnifeMultiplier( true, true, sf, true, false ) == 1.0f, "TestGhostKnifeMultiplier: not from behind: x 1" );
	Check( KnifeMultiplier( false, true, sf, true, true ) == 1.0f, "TestGhostKnifeMultiplier: outside a Ghost match: x 1" );
	Check( KnifeMultiplier( true, false, sf, true, true ) == 1.0f, "TestGhostKnifeMultiplier: a knife that is not a living ghost's (Special Force, zombie, nemesis): x 1" );
	Check( KnifeMultiplier( true, true, rebel, true, true ) == 1.0f && KnifeMultiplier( true, true, 0, true, true ) == 1.0f, "TestGhostKnifeMultiplier: a Rebel or unassigned victim: x 1" );
	Check( KnifeMultiplier( true, true, sf, false, true ) == 1.0f, "TestGhostKnifeMultiplier: a hostage (not a player): x 1" );
}

// P15cu.5 (D5.4): the order: knife damage (and bot bonus) x 1.5 -> the shield reduction -> the armour (90 % of melee to health), all in floats
void TestGhostKnifeDamageOrder( void )
{
	using namespace tf_ghost_rules;
	const float armour = tf_armour::kMeleeHealthShare;
	const float slash = 35.0f, stab = 80.0f;
	const float mul = KnifeMultiplier( true, true, 2, true, true );
	Check( fabsf( slash * armour - 31.5f ) < 0.001f && fabsf( stab * armour - 72.0f ) < 0.001f, "TestGhostKnifeDamageOrder: from the front a slash takes 31.5 and a full stab 72 through Kevlar, no one-hit kill" );
	Check( fabsf( slash * mul - 52.5f ) < 0.001f && fabsf( slash * mul * armour - 47.25f ) < 0.001f && (int)( slash * mul * armour ) == 47, "TestGhostKnifeDamageOrder: a slash from behind is 52.5, 47.25 through Kevlar (47 dealt)" );
	Check( fabsf( stab * mul - 120.0f ) < 0.001f && fabsf( stab * mul * armour - 108.0f ) < 0.001f && stab * mul * armour >= 100.0f, "TestGhostKnifeDamageOrder: a full stab from behind is 120, 108 through Kevlar: it kills a 100 HP man" );
	Check( stab * mul >= 100.0f, "TestGhostKnifeDamageOrder: without armour a full stab from behind does 120 (it kills)" );
	const int botSlash = tf_melee::BotBonusDamage( 35, true, true ), botStab = tf_melee::BotBonusDamage( 80, true, true );
	Check( botSlash == 42 && fabsf( botSlash * mul - 63.0f ) < 0.001f && fabsf( botStab * mul - 144.0f ) < 0.001f, "TestGhostKnifeDamageOrder: a bot ghost against a human: x 1.2 then x 1.5 (63 and 144)" );
	// the shield (reduction 80 on the back): 120 -> 40 -> 36 through armour; a slash from the front into a hand-held shield: 35 -> 0
	const float afterBack = 120.0f <= 80.0f ? 0.0f : 120.0f - 80.0f;
	Check( afterBack == 40.0f && fabsf( afterBack * armour - 36.0f ) < 0.001f, "TestGhostKnifeDamageOrder: a full stab from behind into a back-carried shield (80): 120 -> 40 -> 36 through armour" );
	Check( tf_shield::ReduceDamage( 35, 80 ) == 0 && tf_shield::ReduceDamage( 80, 80 ) == 0 && tf_shield::ReduceDamage( 81, 80 ) == 1, "TestGhostKnifeDamageOrder: a slash into a shield of 80 is stopped, as before" );
}

// P15cj.1 (D1): a living ghost takes no concussion (flashbang) damage; nobody else is protected, no other kind is stopped
void TestConcussionImmune( void )
{
	using namespace tf_ghost_rules;
	using tf_damage_kind::Kind;
	const int conc = (int)Kind::Concussion;
	Check( ConcussionImmune( true, conc ), "TestConcussionImmune: a living ghost is immune to concussion" );
	Check( !ConcussionImmune( true, (int)Kind::Bullet ) && !ConcussionImmune( true, (int)Kind::Melee ) && !ConcussionImmune( true, (int)Kind::Explosion ) && !ConcussionImmune( true, (int)Kind::Other ),
		"TestConcussionImmune: a bullet, a knife, an explosion and any other damage still hurt him" );
	Check( !ConcussionImmune( false, conc ), "TestConcussionImmune: a player who is not a living ghost (Special Force, dead, spectator, no Ghost match) is not immune" );
	Check( !ConcussionImmune( true, -1 ) && !ConcussionImmune( true, (int)Kind::Count ) && !ConcussionImmune( true, 99 ) && !ConcussionImmune( false, 99 ), "TestConcussionImmune: an out-of-range kind is never immune" );
	// the flashbang's bits map to concussion through the one kind rule; the frag's bits do not
	const tf_damage_kind::Masks m = { 1, 2, 4, 8, 16 };
	const Kind flashKind = tf_grenade::DamageKindFor( tf_grenade::BlastKind::Flash ), fragKind = tf_grenade::DamageKindFor( tf_grenade::BlastKind::Frag );
	Check( flashKind == Kind::Concussion && ConcussionImmune( true, (int)tf_damage_kind::FromBits( m.concussion, m )), "TestConcussionImmune: the flashbang's damage is concussion and a ghost is immune to it" );
	Check( fragKind == Kind::Explosion && !ConcussionImmune( true, (int)tf_damage_kind::FromBits( m.blast, m )), "TestConcussionImmune: the frag's damage is an explosion and a ghost is not immune to it" );
	Check( ConcussionImmune( true, (int)tf_damage_kind::FromBits( m.blast | m.concussion, m )), "TestConcussionImmune: a blast that also carries the concussion bit is concussion (FromBits' precedence)" );
}

void TestViewOf( void )
{
	using namespace tf_ghost_rules;
	Check( ViewOf( 1 ) == View::Teammate, "TestViewOf: Rebel is a Teammate view" );
	Check( ViewOf( 2 ) == View::Enemy && ViewOf( 0 ) == View::Enemy && ViewOf( 99 ) == View::Enemy && ViewOf( -1 ) == View::Enemy, "TestViewOf: Special Force, no team and an unknown number are the Enemy view" );
}

void TestGhostSpeed( void )
{
	using namespace tf_speed;
	auto closeTo = []( float x, float y, float e = 0.01f ) { return fabsf( x - y ) <= e; };
	const float nan = NAN, inf = INFINITY;
	const float gf = kGhostSpeedFactor;
	Check( kGhostRunSpeed == 250.0f && closeTo( kBaseMaxSpeed * gf, 250.0f, 0.001f ), "TestGhostSpeed: kGhostRunSpeed is 250 u/s and kBaseMaxSpeed x kGhostSpeedFactor is 250" );
	Check( closeTo( EffectiveMaxSpeed( true, false, true, 0.0f, false, gf ), 250.0f ) && closeTo( EffectiveMaxSpeed( true, false, false, 0.0f, false, gf ), 250.0f ), "TestGhostSpeed: a ghost with the knife (or no weapon) runs at 250" );
	{
		const float shield = EffectiveMaxSpeed( true, false, true, 30.0f );	// the ballistic shield, 117.5 u/s
		Check( closeTo( shield, 117.5f ) && closeTo( EffectiveMaxSpeed( true, false, true, 30.0f, false, gf ), 199.15f ) && closeTo( EffectiveMaxSpeed( true, false, true, 30.0f, false, gf ), shield * gf ),
			"TestGhostSpeed: the run factor multiplies after the shield penalty (117.5 -> 199.15)" );
	}
	Check( EffectiveMaxSpeed( true, false, true, 0.0f, true, gf ) == kFrozenSpeed && EffectiveMaxSpeed( false, false, true, 0.0f, false, gf ) == 0.0f && EffectiveMaxSpeed( true, true, true, 0.0f, false, gf ) == 0.0f, "TestGhostSpeed: frozen stays 1 (not x factor), dead and observing stay 0" );
	{
		bool same = true;
		for( int p = -10; p <= 600; p += 5 )
		{
			same = same && EffectiveMaxSpeed( true, false, true, (float)p ) == EffectiveMaxSpeed( true, false, true, (float)p, false, 1.0f ) && EffectiveMaxSpeed( true, false, true, (float)p ) == SpeedFromPenalty( (float)p );
			same = same && closeTo( EffectiveMaxSpeed( true, false, true, (float)p, false, gf ), SpeedFromPenalty( (float)p ) * gf, 0.001f );
		}
		Check( same, "TestGhostSpeed: factor 1 (the default) is today's speed for every penalty; the ghost is exactly x kGhostSpeedFactor" );
	}
	Check( EffectiveMaxSpeed( true, false, true, 0.0f, false, nan ) == kBaseMaxSpeed && EffectiveMaxSpeed( true, false, true, 0.0f, false, 0.0f ) == kBaseMaxSpeed && EffectiveMaxSpeed( true, false, true, 0.0f, false, -2.0f ) == kBaseMaxSpeed, "TestGhostSpeed: a NaN, zero or negative factor counts as 1" );
	{
		const SpeedFactors on = FactorsFromKey( "1" );
		Check( closeTo( on.run, 1.6949f, 0.0001f ) && on.crouch == 1.1f && closeTo( GhostFactorFromKey( "1" ), FactorsFromKey( "1" ).run, 0.0f ), "TestGhostSpeed: FactorsFromKey( \"1\" ) is { 1.6949, 1.1 }" );
		bool plain = true;
		const char *others[] = { "0", "", nullptr, "yes", "11" };
		for( const char *k : others )
		{
			const SpeedFactors f = FactorsFromKey( k );
			plain = plain && f.run == 1.0f && f.crouch == 1.0f && GhostFactorFromKey( k ) == 1.0f;
		}
		Check( plain, "TestGhostSpeed: FactorsFromKey: only \"1\" is the ghost; \"0\", \"\", nullptr, \"yes\", \"11\" are { 1, 1 }" );
	}
	Check( !strcmp( kGhostPhysKey, "tfgh" ), "TestGhostSpeed: the physics key is tfgh" );
	{	// crouch: +10 % under the same load, never the run factor
		const SpeedFactors gfs = kGhostFactors;
		const float ghostTop = kGhostRunSpeed * CrouchMoveScale( kGhostRunSpeed, gfs );
		Check( closeTo( ghostTop, 54.03f, 0.02f ) && closeTo( ghostTop, kGhostCrouchSpeed, 0.02f ) && closeTo( kGhostCrouchSpeed, kMinCrouchSpeed * 1.1f, 0.001f ), "TestGhostSpeed: a crouched ghost with the knife moves at 54.0 (Special Force 49.1)" );
		bool ok = true;
		for( int p = 0; p <= 80; p += 5 )
		{
			const float sf = EffectiveMaxSpeed( true, false, true, (float)p ), gh = EffectiveMaxSpeed( true, false, true, (float)p, false, gf );
			const float ghTop = gh * CrouchMoveScale( gh, gfs );
			ok = ok && closeTo( ghTop, 1.1f * sf * CrouchMoveScale( sf ), 0.05f ) && ghTop < kRunThreshold;
		}
		Check( ok, "TestGhostSpeed: under every load (the shield included) a crouched ghost is 1.1 x the Special Force crouch speed and below 75" );
		const float sh = EffectiveMaxSpeed( true, false, true, 30.0f ), gsh = EffectiveMaxSpeed( true, false, true, 30.0f, false, gf );
		Check( closeTo( sh * CrouchMoveScale( sh ), 49.1175f ) && closeTo( gsh * CrouchMoveScale( gsh, gfs ), 54.03f, 0.02f ), "TestGhostSpeed: the shield crouched: Special Force 49.1, ghost 54.0" );
		bool same = true;
		for( int m = 1; m <= 400; m += 40 )
		{
			const float fm = (float)m;
			same = same && CrouchMoveScale( fm ) == CrouchMoveScale( fm, kPlainFactors ) && CrouchCommandScale( fm, 68.75f ) == CrouchCommandScale( fm, 68.75f, kPlainFactors );
			float want = kMinCrouchSpeed / fm > kCrouchFactor ? kMinCrouchSpeed / fm : kCrouchFactor;
			if( want > 1.0f ) want = 1.0f;
			if( IsFrozenSpeed( fm ))	// m = 1 is the plant / defuse freeze: the plain factor
				want = kCrouchFactor;
			same = same && CrouchMoveScale( fm, kPlainFactors ) == want;
		}
		Check( same, "TestGhostSpeed: plain factors crouch exactly as today: max( kCrouchFactor, kMinCrouchSpeed / maxspeed ), at most 1" );
		const SpeedFactors bad1 = { nan, 0.0f }, bad2 = { -1.0f, inf };
		bool guard = true;
		for( int m = 20; m <= 300; m += 40 )
			guard = guard && CrouchMoveScale( (float)m, bad1 ) == CrouchMoveScale( (float)m ) && CrouchMoveScale( (float)m, bad2 ) == CrouchMoveScale( (float)m );
		Check( guard, "TestGhostSpeed: NaN / zero / negative / +inf factors crouch exactly as plain" );
		Check( closeTo( kMinMaxSpeed * CrouchCommandScale( kGhostRunSpeed, kMinMaxSpeed, gfs ), kGhostCrouchSpeed, 0.05f ) && closeTo( 400.0f * CrouchCommandScale( kGhostRunSpeed, 400.0f, gfs ), kGhostCrouchSpeed, 0.05f ), "TestGhostSpeed: crouch + full input gives the ghost crouch top speed 54.03 (the walk key and 400)" );
		Check( CrouchMoveScale( kFrozenSpeed, gfs ) == kCrouchFactor && CrouchMoveScale( 0.0f, gfs ) == kCrouchFactor, "TestGhostSpeed: a frozen speed or maxspeed 0 keeps the plain crouch factor" );
	}
	Check( closeTo( WalkCommandScale( 97.2f, kMinMaxSpeed ) * 97.2f, kMinMaxSpeed ) && kMinMaxSpeed < kRunThreshold && kGhostRunSpeed > kRunThreshold && !FootstepHeard( false, kMinMaxSpeed ) && !FootstepHeard( false, kGhostCrouchSpeed )
		&& FootstepHeard( false, kGhostRunSpeed ) && FootstepHeard( false, 199.15f ), "TestGhostSpeed: the walk (68.75) and the ghost crouch are silent; the ghost run, the shield included, is heard" );
	Check( EffectiveMaxSpeed( true, false, true, 0.0f ) == 147.5f && closeTo( EffectiveMaxSpeed( true, false, true, 30.0f ), 117.5f ) && kBaseMaxSpeed == 147.5f && kMinMaxSpeed == 68.75f && closeTo( kMinCrouchSpeed, 49.1175f, 0.001f ), "TestGhostSpeed: Special Force speeds are unchanged (147.5, shield 117.5, walk 68.75, crouch 49.12)" );
}

// P15cg.3 (D3.2): the ghost's own view model amount: 0 when still, else the Special Force opacity as a renderamt
void TestViewModelAmt( void )
{
	using namespace tf_ghost_rules;
	auto amt = []( bool still, bool duck, bool ground, float sp, float since ) { GhostLook l; l.still = still; l.ducking = duck; l.onGround = ground; l.speed2d = sp; l.sinceStrike = since; return ViewModelAmt( l ); };
	Check( amt( true, false, true, 0.0f, 1000.0f ) == 0, "TestViewModelAmt: still -> 0 (not drawn)" );
	Check( amt( false, false, true, 0.0f, 1000.0f ) == 13 && amt( false, false, true, 30.0f, 1000.0f ) == 13 && amt( false, false, true, 68.75f, 1000.0f ) == 13, "TestViewModelAmt: 0, 30, 68.75 u/s -> 13" );
	Check( amt( false, false, true, 159.375f, 1000.0f ) == 19, "TestViewModelAmt: 159.375 u/s -> 19" );
	Check( amt( false, false, true, 250.0f, 1000.0f ) == 26 && amt( false, false, true, 300.0f, 1000.0f ) == 26, "TestViewModelAmt: 250 and 300 u/s -> 26" );
	Check( amt( false, true, true, 54.0f, 1000.0f ) == 13, "TestViewModelAmt: crouched at 54 u/s -> 13" );
	Check( amt( false, false, false, 0.0f, 1000.0f ) == 13, "TestViewModelAmt: in the air at 0 u/s -> 13" );
	Check( amt( true, false, true, 0.0f, 0.5f ) == 26 && amt( true, false, true, 0.0f, 1.5f ) == 0, "TestViewModelAmt: a strike shows 26 for 1 s while still, then 0" );
	Check( amt( false, false, true, NAN, 1000.0f ) == 13, "TestViewModelAmt: NaN speed -> 13" );
}

void TestMaxSpeedCvarRaise( void )
{
	using namespace tf_ghost_rules;
	Check( MaxSpeedCvarRaise( true, 320.0f ) == 0.0f && MaxSpeedCvarRaise( true, 250.0f ) == 0.0f, "TestMaxSpeedCvarRaise: sv_maxspeed 320 or 250 is left alone" );
	Check( MaxSpeedCvarRaise( true, 200.0f ) == 250.0f && MaxSpeedCvarRaise( true, 0.0f ) == 250.0f && MaxSpeedCvarRaise( true, NAN ) == 250.0f, "TestMaxSpeedCvarRaise: 200, 0 and NaN are raised to 250" );
	Check( MaxSpeedCvarRaise( false, 100.0f ) == 0.0f, "TestMaxSpeedCvarRaise: outside a Ghost match nothing is raised" );
}

// tf_ghost_clientdump: what this client received of every other player (P15cf.7 evidence): the shadow flag (the shadow pass skips EF_NOSHADOW, gl_shadows.cpp) and the fade
void GhostClientDump_f( void )
{
	cl_entity_s *me = gEngfuncs.GetLocalPlayer();
	for( int i = 1; i <= gEngfuncs.GetMaxClients(); i++ )
	{
		cl_entity_s *e = gEngfuncs.GetEntityByIndex( i );
		if( !e || !e->player || !e->model || e == me )
			continue;
		gEngfuncs.Con_Printf( "TFGHOSTCL ent=%d team=%d noshadow=%d rendermode=%d renderamt=%d effects=0x%x drawn=%d\n", i, e->curstate.team, ( e->curstate.effects & EF_NOSHADOW ) ? 1 : 0,
			e->curstate.rendermode, e->curstate.renderamt, e->curstate.effects, e->curstate.messagenum == gEngfuncs.GetLocalPlayer()->curstate.messagenum ? 1 : 0 );
	}
}

void GhostSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMapRule();
	TestMissions();
	TestGhostMayCarry();
	TestFilterLoadout();
	TestSpecialForceMayCarry();	// P15cg.4
	TestFilterSpecialForceLoadout();
	TestSniperBanNote();	// P15cu.4
	TestShieldPickupPerTeam();
	TestVipKitInGhost();
	TestShieldBotsInGhost();
	TestStill();
	TestEnemyOpacity();
	TestRenderAmt();
	TestSendFor();
	TestViewOf();
	TestGhostBackArc();	// P15cu.5 (replaces TestMeleeOneHit, P15cg.7)
	TestGhostKnifeMultiplier();
	TestGhostKnifeDamageOrder();
	TestConcussionImmune();	// P15cj.1
	TestGhostSpeed();
	TestMaxSpeedCvarRaise();
	TestViewModelAmt();	// P15cg.3
	gEngfuncs.Con_Printf( "tf_ghost_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

// P15ck.1: tf_dev_ghostdepth - for 0.25 s of client time the renderer logs TFGHOSTDEPTH for every studio mesh drawn in the translucent pass
static double g_ghostDepthUntil = 0.0;

bool TF_GhostDepthLogOn( void )
{
	return gEngfuncs.GetClientTime() < g_ghostDepthUntil;
}

static void GhostDepth_f( void )
{
	g_ghostDepthUntil = gEngfuncs.GetClientTime() + 0.25;
	gEngfuncs.Con_Printf( "tf_dev_ghostdepth: logging TFGHOSTDEPTH lines for the next 0.25 s\n" );
}

static int g_ghostDepthLegacy = 0;

bool TF_GhostDepthLegacy( void )
{
	return g_ghostDepthLegacy != 0;
}

static void GhostDepthLegacy_f( void )
{
	g_ghostDepthLegacy = gEngfuncs.Cmd_Argc() > 1 ? atoi( gEngfuncs.Cmd_Argv( 1 )) : 1;
	gEngfuncs.Con_Printf( "tf_dev_ghostdepth_legacy: %d (1 = a faded model writes depth again, the pre-P15ck.1 look)\n", g_ghostDepthLegacy );
}

void TF_Ghost_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_ghost_selftest", GhostSelfTest_f );
	gEngfuncs.pfnAddCommand( "tf_ghost_clientdump", GhostClientDump_f );
	gEngfuncs.pfnAddCommand( "tf_dev_ghostdepth", GhostDepth_f );
	gEngfuncs.pfnAddCommand( "tf_dev_ghostdepth_legacy", GhostDepthLegacy_f );
}

#endif // TF_DEV_TESTS
