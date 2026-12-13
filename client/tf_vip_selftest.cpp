/*
tf_vip_selftest.cpp - tf_vip_selftest console command (Tactical Force P15ba.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS / FAIL / SKIP per case and a summary line.
Exercises game_shared/tf_vip_rules.h, the VIP assassination mode resolution, its Create server rows and the installed as_oilrig assets.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "studio.h"
#include "filesystem_utils.h"
#include "tf_vip_rules.h"
#include "tf_game_mode.h"
#include "tf_create_server.h"
#include "nav/tf_nav_pwf.h"
#include <string.h>
#include <vector>

namespace {

int g_passed, g_failed, g_skipped;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

void TestVipMapName( void )
{
	using tf_vip_rules::IsVipMapName;
	Check( IsVipMapName( "as_oilrig" ) && IsVipMapName( "AS_X" ) && IsVipMapName( "maps/as_oilrig.bsp" ) && IsVipMapName( "maps\\As_y" ) && IsVipMapName( "As_" ),
		"P15ba.1 IsVipMapName: as_oilrig, AS_X, maps/as_oilrig.bsp, maps/As_y are VIP maps (any case, path stripped)" );
	Check( !IsVipMapName( "cs_office" ) && !IsVipMapName( "das_x" ) && !IsVipMapName( "as" ) && !IsVipMapName( "" ) && !IsVipMapName( nullptr ) && !IsVipMapName( "maps/das_x" ) && !IsVipMapName( "as/" ) && !IsVipMapName( "a" ),
		"P15ba.1 IsVipMapName: cs_office, das_x, as, empty, nullptr are not" );
}

void TestVipModeResolve( void )
{
	using namespace tf_game_mode;
	Missing missing = Missing::Escape;
	Check( FromMapName( "as_oilrig", missing ) == Mode::VipAssassination && missing == Missing::None, "P15ba.1 FromMapName: as_oilrig -> VipAssassination, nothing missing" );
	Mode m = Mode::Classic;
	bool known = false;
	bool ok = FromSetting( "vip", m, known ) && known && m == Mode::VipAssassination;
	m = Mode::Classic; known = false;
	ok = ok && FromSetting( "AS", m, known ) && known && m == Mode::VipAssassination;
	m = Mode::Classic; known = false;
	ok = ok && FromSetting( " assassination ", m, known ) && known && m == Mode::VipAssassination;
	Check( ok, "P15ba.1 FromSetting: vip, AS, assassination -> VipAssassination (known)" );
	m = Mode::VipAssassination; known = true;
	Check( FromSetting( "vips", m, known ) && !known && m == Mode::Classic, "P15ba.1 FromSetting: vips is unknown" );
	Resolution r = Resolve( "", "as_x", true );
	Check( r.mode == Mode::VipAssassination && r.source == Source::Prefix && !r.spDowngraded && r.missing == Missing::None, "P15ba.1 Resolve: as_x multiplayer -> VipAssassination / prefix, not downgraded" );
	r = Resolve( "", "as_x", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::VipAssassination, "P15ba.1 Resolve: as_x single-player -> Classic, downgraded, requested VipAssassination" );
	r = Resolve( "vip", "de_x", false );
	Check( r.mode == Mode::Classic && r.spDowngraded && r.requested == Mode::VipAssassination, "P15ba.1 Resolve: vip on de_x single-player -> Classic downgraded" );
	r = Resolve( "vip", "de_x", true );
	Check( r.mode == Mode::VipAssassination && r.source == Source::Setting, "P15ba.1 Resolve: vip on de_x multiplayer -> VipAssassination / setting" );
	r = Resolve( "classic", "as_x", true );
	Check( r.mode == Mode::Classic && r.source == Source::Setting && !r.spDowngraded, "P15ba.1 Resolve: classic on as_x -> Classic" );
	Check( !strcmp( Name( Mode::VipAssassination ), "vip-assassination" ) && HasTeams( Mode::VipAssassination ) && PlaysTeamRounds( Mode::VipAssassination ) && !KeepsBombSites( Mode::VipAssassination ),
		"P15ba.1 Name / HasTeams / PlaysTeamRounds / KeepsBombSites for VipAssassination" );
	Check( FromMapName( "es_trinity", missing ) == Mode::Classic && missing == Missing::Escape, "P15ba.1 FromMapName: es_ keeps Classic + Escape" );
}

void TestVipCreateServer( void )
{
	using namespace tf_create_server;
	Check( DefaultPlayFor( "as_oilrig" ) == DefaultPlay::VipRounds && DefaultPlayFor( "AS_x" ) == DefaultPlay::VipRounds, "P15ba.1 DefaultPlayFor: as_ maps are VIP rounds" );
	Check( !strcmp( DefaultPlayLabel( DefaultPlay::VipRounds ), "VIP assassination" ), "P15ba.1 DefaultPlayLabel: VipRounds is VIP assassination" );
	char buf[64];
	Check( MapEntry( "as_oilrig", buf, sizeof( buf )) > 0 && !strcmp( buf, "as_oilrig: VIP assassination" ), "P15ba.1 MapEntry: as_oilrig: VIP assassination" );
	Check( RoundsActive( Mode::Default, "as_x" ) && !RoundsActive( Mode::TeamDeathmatch, "as_x" ) && !RoundsActive( Mode::FreeForAll, "as_x" ), "P15ba.1 RoundsActive: Default on an as_ map only" );
}

void TestVipAssetsInstalled( void )
{
	std::vector<uint8_t> bsp;
	if( !fs::LoadFileToBuffer( "maps/as_oilrig.bsp", bsp ) || bsp.empty())
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP P15ba.1 TestVipAssetsInstalled: maps/as_oilrig.bsp is not installed\n" );
	}
	else
		Check( bsp.size() > 1024 && bsp[0] == 30, "P15ba.1 assets: as_oilrig.bsp is a BSP version 30" );

	std::vector<uint8_t> mdl;
	if( !fs::LoadFileToBuffer( "models/player/vip/vip.mdl", mdl ) || mdl.size() < sizeof( studiohdr_t ))
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP P15ba.1 TestVipAssetsInstalled: models/player/vip/vip.mdl is not installed\n" );
	}
	else
	{
		const studiohdr_t *hdr = (const studiohdr_t *)mdl.data();
		bool shielded = false;
		if( hdr->seqindex > 0 && (size_t)hdr->seqindex + sizeof( mstudioseqdesc_t ) * hdr->numseq <= mdl.size())
		{
			const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)( mdl.data() + hdr->seqindex );
			for( int i = 0; i < hdr->numseq; i++ )
				if( !strcmp( seq[i].label, "ref_aim_shielded" ))
					shielded = true;
		}
		Check( hdr->ident == IDSTUDIOHEADER && hdr->numseq == 111 && shielded, "P15ba.1 assets: vip.mdl has 111 sequences including ref_aim_shielded" );
	}

	std::vector<uint8_t> pwf;
	if( !fs::LoadFileToBuffer( "maps/as_oilrig.pwf", pwf ) || pwf.empty())
	{
		g_skipped++;
		gEngfuncs.Con_Printf( "SKIP P15ba.1 TestVipAssetsInstalled: maps/as_oilrig.pwf is not installed\n" );
	}
	else
	{
		tf_nav::Graph g;
		const tf_nav_pwf::LoadError e = tf_nav_pwf::Parse( pwf.data(), pwf.size(), "as_oilrig", g );
		bool goal = false;
		for( int i = 0; i < g.Count(); i++ )
			if( g.At( i ).flags & tf_nav::kNodeGoal )
				goal = true;
		Check( e == tf_nav_pwf::LoadError::None && g.Count() > 0 && goal, "P15ba.1 assets: as_oilrig.pwf parses for as_oilrig and has a goal node" );
	}
}

void VipSelfTest_f( void )
{
	g_passed = g_failed = g_skipped = 0;
	TestVipMapName();
	TestVipModeResolve();
	TestVipCreateServer();
	TestVipAssetsInstalled();
	gEngfuncs.Con_Printf( "tf_vip_selftest: %d passed, %d failed, %d skipped\n", g_passed, g_failed, g_skipped );
}
}

void TF_Vip_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_vip_selftest", VipSelfTest_f );
}

#endif // TF_DEV_TESTS
