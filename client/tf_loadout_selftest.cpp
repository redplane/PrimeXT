/*
tf_loadout_selftest.cpp - tf_loadout_selftest console command (Tactical Force P15aq.1)
Compiled only when TF_DEV_TESTS is defined (never in real builds). Exercises the loadout catalogue, the wire format and the profile file model
(pure code, the same in single-player and multiplayer). The ammo / HUD-slot checks that need ItemInfo run on the server (tf_test_loadout carry).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "tf_loadout_choice.h"
#include "tf_loadout_profile.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include <string.h>
#include <stdio.h>
#include <string>

using namespace tf_loadout_choice;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Known( const char *classname ) { return tf_weapon_registry::FindByClassname( classname ) != nullptr; }

bool HasReject( const Parsed &p, Slot s, Reject why )
{
	for( int i = 0; i < p.rejectCount; i++ )
		if( p.rejects[i].slot == s && p.rejects[i].why == why )
			return true;
	return false;
}

const char *Cls( const Parsed &p, Slot s ) { return p.loadout.slot[(int)s] ? p.loadout.slot[(int)s]->classname : ""; }

void TestLoadoutCatalogue( void )
{
	int per[kSlotCount] = {};
	bool registry = true, tokens = true, names = true, classes = true;
	for( int i = 0; i < Count(); i++ )
	{
		const Choice &c = At( i );
		per[(int)c.slot]++;
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( c.classname );
		registry = registry && e;
		tokens = tokens && !strncmp( c.classname, "weapon_", 7 ) && !strcmp( c.classname + 7, c.token );
		names = names && c.displayName && c.displayName[0];
		for( int j = 0; j < i; j++ )
			names = names && strcmp( At( j ).displayName, c.displayName );
		if( e )
		{
			using WC = tf_weapon_registry::WeaponClass;
			const bool pistol = e->weaponClass == WC::Pistol, grenade = e->weaponClass == WC::Grenade;
			classes = classes && e->weaponClass != WC::Equipment && e->weaponClass != WC::Tool;
			if( pistol ) classes = classes && c.slot == Slot::Secondary;
			else if( grenade ) classes = classes && ( c.slot == Slot::Explosive || c.slot == Slot::Flash );
			else classes = classes && c.slot == Slot::Primary;
		}
		classes = classes && !strstr( c.classname, "dev" ) && strcmp( c.classname, "weapon_meter" ) && strcmp( c.classname, "weapon_c4" );
	}
	Check( Count() == 19, "P15aq loadout: the catalogue has 19 rows" );
	Check( per[0] == 14 && per[1] == 3 && per[2] == 0 && per[3] == 1 && per[4] == 1, "P15aq loadout: 14 primary, 3 secondary, 0 melee, 1 explosive, 1 flash" );
	Check( registry, "P15aq loadout: every catalogue class is in the weapon registry" );
	Check( tokens, "P15aq loadout: a token is the class name without weapon_" );
	Check( names, "P15aq loadout: display names are unique and non-empty" );
	Check( classes, "P15aq loadout: a pistol is a secondary, a grenade a grenade slot, the rest primary; no C4, tool or dev weapon" );
	Check( FindByClassname( "weapon_ak47" ) && !FindByClassname( "weapon_AK47" ) && !FindByClassname( "weapon_c4" ) && FindByToken( "m61" ) && !FindByToken( "M61" ) && !FindByToken( nullptr ),
		"P15aq loadout: lookups are exact" );
	Check( !strcmp( SlotName( Slot::Flash ), "flash" ) && !strcmp( SlotLabel( Slot::Explosive ), "Explosive grenade" ) && !strcmp( SlotName( (Slot)9 ), "" ) && !strcmp( SlotLabel( (Slot)9 ), "" ),
		"P15aq loadout: slot names and labels" );
}

void TestLoadoutCatalogueCoversRegistry( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	bool covered = true, c4 = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( strstr( e.classname, "dev" ) || !strcmp( e.classname, "weapon_meter" ))
			continue;
		const bool weapon = e.weaponClass != WC::Equipment && e.weaponClass != WC::Tool;
		if( weapon && !FindByClassname( e.classname ))
		{
			covered = false;
			gEngfuncs.Con_Printf( "  no loadout catalogue row for %s (add one in game_shared/tf_loadout_choice.cpp)\n", e.classname );
		}
		if( !weapon && FindByClassname( e.classname ))
			c4 = false;
	}
	Check( covered, "P15aq loadout: every registry weapon has a catalogue row (a new weapon needs one)" );
	Check( c4 && !FindByClassname( "weapon_c4" ), "P15aq loadout: the C4 has no row" );
}

void TestLoadoutWireParse( void )
{
	Parsed p = ParseWire( "1,ak47,glock17,,m61,flashbang", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !strcmp( Cls( p, Slot::Primary ), "weapon_ak47" ) && !strcmp( Cls( p, Slot::Secondary ), "weapon_glock17" )
		&& !p.loadout.slot[2] && !strcmp( Cls( p, Slot::Explosive ), "weapon_m61" ) && !strcmp( Cls( p, Slot::Flash ), "weapon_flashbang" ), "P15aq wire: a full loadout" );
	p = ParseWire( "1,,hkusp,,,", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !p.loadout.slot[0] && !strcmp( Cls( p, Slot::Secondary ), "weapon_hkusp" ), "P15aq wire: a partial loadout" );
	p = ParseWire( "", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !p.loadout.slot[0], "P15aq wire: an empty string is an empty loadout, not an error" );
	p = ParseWire( nullptr, Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0, "P15aq wire: a missing key is an empty loadout" );
	p = ParseWire( "1,,,,,", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !p.loadout.slot[0] && !p.loadout.slot[4], "P15aq wire: 1,,,,, is empty" );

	p = ParseWire( "1,glock17,ak47,,flashbang,m61", Known );
	Check( p.rejectCount == 4 && HasReject( p, Slot::Primary, Reject::WrongSlot ) && HasReject( p, Slot::Secondary, Reject::WrongSlot ) && HasReject( p, Slot::Explosive, Reject::WrongSlot )
		&& HasReject( p, Slot::Flash, Reject::WrongSlot ) && !p.loadout.slot[0] && !p.loadout.slot[1] && !p.loadout.slot[3] && !p.loadout.slot[4], "P15aq wire: weapons in the wrong slot are refused, each slot empty" );
	p = ParseWire( "1,xyz,AK47,,,abcdefghijklmnopq", Known );
	Check( p.rejectCount == 3 && HasReject( p, Slot::Primary, Reject::Unknown ) && HasReject( p, Slot::Secondary, Reject::Unknown ) && HasReject( p, Slot::Flash, Reject::Unknown ),
		"P15aq wire: unknown tokens (xyz, AK47 in capitals, a 17-character token) are unknown, never matched to another weapon" );
	p = ParseWire( "1,c4,meter,,devgrenade1,", Known );
	Check( HasReject( p, Slot::Primary, Reject::NotChoosable ) && HasReject( p, Slot::Secondary, Reject::NotChoosable ) && HasReject( p, Slot::Explosive, Reject::NotChoosable ),
		"P15aq wire: the C4 and the dev weapons are known but not choosable" );
	p = ParseWire( "1,ak47,,hkusp,,flashbang", Known );
	Check( HasReject( p, Slot::Melee, Reject::MeleeLocked ) && !strcmp( Cls( p, Slot::Primary ), "weapon_ak47" ) && !strcmp( Cls( p, Slot::Flash ), "weapon_flashbang" ),
		"P15aq wire: anything in the melee field is refused, the rest is kept" );
	p = ParseWire( "1,c4,,,,", nullptr );
	Check( HasReject( p, Slot::Primary, Reject::Unknown ), "P15aq wire: without a registry lookup a non-choosable token is unknown" );

	char longWire[80];
	memset( longWire, 'a', 64 ); longWire[64] = 0;
	p = ParseWire( longWire, Known );
	Check( p.malformed == Malformed::TooLong && !p.loadout.slot[0], "P15aq wire: 64 characters is too long (the whole loadout is empty)" );
	Check( ParseWire( "1,ak47,glock17,,m61", Known ).malformed == Malformed::Fields && ParseWire( "1,ak47,glock17,,m61,flashbang,x", Known ).malformed == Malformed::Fields,
		"P15aq wire: 5 or 7 fields is malformed" );
	p = ParseWire( "2,ak47,,,,", Known );
	Check( p.malformed == Malformed::Version && !p.loadout.slot[0], "P15aq wire: version 2 is malformed" );
	p = ParseWire( "1,a\x01z\xff,,,,", Known );
	bool clean = p.rejectCount == 1;
	for( const char *c = p.rejects[0].token; *c; c++ )
		clean = clean && (unsigned char)*c >= 0x20 && (unsigned char)*c < 0x7f;
	Check( clean && strlen( p.rejects[0].token ) <= (size_t)kMaxTokenLength, "P15aq wire: a reject token is sanitised (printable, at most 16 characters)" );
	Check( !strcmp( RejectName( Reject::WrongSlot ), "wrong-slot" ) && !strcmp( RejectName( Reject::None ), "" ) && !strcmp( MalformedName( Malformed::TooLong ), "too-long" ) && !strcmp( MalformedName( Malformed::None ), "none" ),
		"P15aq wire: reject and malformed names" );
}

void TestLoadoutWireRoundTrip( void )
{
	bool ok = true;
	for( int i = 0; i < Count(); i++ )
	{
		Loadout l = {};
		l.slot[(int)At( i ).slot] = &At( i );
		char buf[kMaxWireLength + 1];
		const int n = BuildWire( l, buf, sizeof( buf ));
		const Parsed p = ParseWire( buf, Known );
		ok = ok && n > 0 && n <= kMaxWireLength && p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.slot[(int)At( i ).slot] == &At( i );
	}
	Check( ok, "P15aq wire: every row survives BuildWire then ParseWire in its own slot" );
	// the longest real combination
	Loadout l = {};
	size_t bestP = 0, bestS = 0;
	int ip = 0, is = 0;
	for( int i = 0; i < Count(); i++ )
	{
		if( At( i ).slot == Slot::Primary && strlen( At( i ).token ) > bestP ) { bestP = strlen( At( i ).token ); ip = i; }
		if( At( i ).slot == Slot::Secondary && strlen( At( i ).token ) > bestS ) { bestS = strlen( At( i ).token ); is = i; }
	}
	l.slot[0] = &At( ip ); l.slot[1] = &At( is ); l.slot[3] = FindByToken( "m61" ); l.slot[4] = FindByToken( "flashbang" );
	char big[kMaxWireLength + 1];
	const int n = BuildWire( l, big, sizeof( big ));
	Check( n > 0 && n <= kMaxWireLength, "P15aq wire: the longest real combination fits 63 characters" );
	char tiny[8];
	Check( BuildWire( l, tiny, sizeof( tiny )) == -1 && BuildWire( l, nullptr, 0 ) == -1, "P15aq wire: a too-small buffer returns -1" );
}

void TestLoadoutUserInfoKey( void )
{
	Check( kUserInfoKey[0] == '_', "P15aq wire: the key starts with _ (the engine never sends it to other players)" );
	Check( strlen( kUserInfoKey ) + 1 + kMaxWireLength < 128, "P15aq wire: key + longest value fit the 128-character key / value limit" );
}

void TestLoadoutFullCarry( void )
{
	// the ammo table half (the ItemInfo half runs on the server): the types the loadout fills exist and are non-empty
	bool ok = true;
	for( int i = 0; i < Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( At( i ).classname );
		ok = ok && e;
	}
	const tf_ammo::AmmoType *m61 = tf_ammo::ByName( "m61" ), *fb = tf_ammo::ByName( "flashbang" ), *acp = tf_ammo::ByName( "45acp" );
	Check( ok && m61 && fb && acp && m61->maxCarry == 2 && fb->maxCarry == 2 && acp->maxCarry > 0 && m61->isGrenade && fb->isGrenade, "P15aq carry: M61 and flashbang carry 2, .45 ACP has a reserve" );
}

const char *kJsonOk = "{\"format\":1,\"selectedProfile\":\"Linh\",\"profiles\":[{\"name\":\"Ann\",\"selectedLoadout\":2,\"loadouts\":[]},"
	"{\"name\":\"Linh\",\"selectedLoadout\":1,\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_glock17\",\"melee\":\"\",\"explosive\":\"weapon_m61\",\"flash\":\"weapon_flashbang\"},"
	"{\"primary\":\"weapon_awp\",\"secondary\":\"weapon_nothere\"},{}]}]}";

void TestLoadoutProfileJson( void )
{
	using namespace tf_loadout_profile;
	Store s;
	LoadReport r = ParseJson( kJsonOk, s );
	Check( r.result == LoadResult::Ok && s.profiles.size() == 2 && s.selectedProfile == 1 && s.profiles[1].loadouts[0].slot[0] == "weapon_ak47" && s.profiles[0].selectedLoadout == 1, "P15aq profile: a valid file" );
	Check( WireForSelected( s ) == "1,ak47,glock17,,m61,flashbang", "P15aq profile: the wire of the selected loadout" );
	s.profiles[1].selectedLoadout = 1;
	Check( WireForSelected( s ) == "1,awp,,,,", "P15aq profile: an unknown class name is kept in the store but left out of the wire" );
	Check( s.profiles[1].loadouts[1].slot[1] == "weapon_nothere", "P15aq profile: the unknown class name stays in the store" );
	Store e;
	Check( ParseJson( "not json", e ).result == LoadResult::Unreadable && ParseJson( "[1]", e ).result == LoadResult::Unreadable && ParseJson( "{}", e ).result == LoadResult::Unreadable && ParseJson( nullptr, e ).result == LoadResult::Unreadable,
		"P15aq profile: garbage is Unreadable" );
	Check( ParseJson( "{\"format\":2,\"profiles\":[]}", e ).result == LoadResult::NewerFormat, "P15aq profile: format 2 is NewerFormat" );
	std::string many = "{\"format\":1,\"profiles\":[";
	for( int i = 0; i < 11; i++ )
		many += ( i ? ",{\"name\":\"p" : "{\"name\":\"p" ) + std::to_string( i ) + "\"}";
	many += "]}";
	r = ParseJson( many.c_str(), e );
	Check( e.profiles.size() == 10 && r.droppedProfiles == 1, "P15aq profile: 11 profiles keep the first 10" );
	r = ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"Bob\"},{\"name\":\"bob\"},{\"name\":\"\"},{\"x\":1}]}", e );
	Check( e.profiles.size() == 1 && r.droppedProfiles == 3, "P15aq profile: a duplicate (other case), an empty and a nameless profile are dropped" );
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"selectedLoadout\":0},{\"name\":\"B\",\"selectedLoadout\":4}],\"selectedProfile\":\"zzz\"}", e );
	Check( e.profiles[0].selectedLoadout == 0 && e.profiles[1].selectedLoadout == 0 && e.selectedProfile == 0, "P15aq profile: selectedLoadout 0 / 4 gives 1, an unknown selected profile gives the first" );
	Store back;
	ParseJson( ToJson( s ).c_str(), back );
	Check( back.profiles.size() == 2 && back.selectedProfile == 1 && back.profiles[1].loadouts[1].slot[1] == "weapon_nothere" && back.profiles[1].selectedLoadout == 1, "P15aq profile: ToJson then ParseJson round trip" );
	Store none;
	Check( WireForSelected( none ).empty() && ParseJson( "{\"format\":1}", none ).result == LoadResult::Ok && none.selectedProfile == -1, "P15aq profile: no profile gives an empty wire" );
}

void TestLoadoutProfileOps( void )
{
	using namespace tf_loadout_profile;
	Store s;
	Check( CreateProfile( s, "" ) == NameCheck::Empty && CreateProfile( s, "0123456789012345678901234" ) == NameCheck::TooLong && CreateProfile( s, "a\"b" ) == NameCheck::BadChar
		&& CreateProfile( s, "a\x01" ) == NameCheck::BadChar, "P15aq profile: create refuses empty, 25 characters, a quote and a control character" );
	Check( CreateProfile( s, "Linh" ) == NameCheck::Ok && s.selectedProfile == 0 && CreateProfile( s, "LINH" ) == NameCheck::Duplicate, "P15aq profile: create selects the new profile, refuses a duplicate in other case" );
	for( int i = 0; i < 9; i++ )
		CreateProfile( s, ( "p" + std::to_string( i )).c_str());
	Check( s.profiles.size() == 10 && CreateProfile( s, "extra" ) == NameCheck::TooMany, "P15aq profile: an 11th profile is refused (TooMany)" );
	Check( RenameProfile( s, 0, "LINH" ) == NameCheck::Ok && s.profiles[0].name == "LINH" && RenameProfile( s, 0, "p1" ) == NameCheck::Duplicate && RenameProfile( s, 99, "x" ) == NameCheck::Empty,
		"P15aq profile: rename may change the case of its own name, refuses another profile's name" );

	Store t;
	CreateProfile( t, "A" ); CreateProfile( t, "B" ); CreateProfile( t, "C" );
	SelectProfile( t, 1 );
	DeleteProfile( t, 1 );
	Check( t.profiles.size() == 2 && t.selectedProfile == 1 && t.profiles[1].name == "C", "P15aq profile: deleting the selected one selects the next" );
	DeleteProfile( t, 1 );
	Check( t.selectedProfile == 0 && t.profiles[0].name == "A", "P15aq profile: deleting the last selected one selects the previous" );
	DeleteProfile( t, 0 );
	Check( t.selectedProfile == -1 && !DeleteProfile( t, 0 ) && !SelectProfile( t, 0 ) && !SelectLoadout( t, 0 ), "P15aq profile: deleting the only one leaves none" );

	Store u;
	Slot placed = Slot::Melee;
	Check( PlaceWeapon( u, 0, "weapon_ak47", &placed ) == PlaceResult::NoProfile, "P15aq profile: PlaceWeapon without a profile is NoProfile" );
	CreateProfile( u, "P" );
	bool all = true;
	for( int i = 0; i < tf_loadout_choice::Count(); i++ )
		all = all && PlaceWeapon( u, 0, tf_loadout_choice::At( i ).classname, &placed ) == PlaceResult::Placed && placed == tf_loadout_choice::At( i ).slot && u.profiles[0].loadouts[0].slot[(int)placed] == tf_loadout_choice::At( i ).classname;
	Check( all, "P15aq profile: PlaceWeapon puts each row in its own slot (replacing the one before)" );
	Check( PlaceWeapon( u, 0, "weapon_c4", &placed ) == PlaceResult::NotChoosable && PlaceWeapon( u, 5, "weapon_ak47", &placed ) == PlaceResult::NoProfile, "P15aq profile: the C4 is NotChoosable, a bad loadout index is refused" );
	PlaceWeapon( u, 0, "weapon_ak47", &placed ); PlaceWeapon( u, 2, "weapon_ak47", &placed );
	Check( LoadoutMarks( u.profiles[0], "weapon_ak47" ) == 5u && LoadoutMarks( u.profiles[0], "weapon_awp" ) == 0u && LoadoutMarks( u.profiles[0], "" ) == 0u, "P15aq profile: LoadoutMarks bits for loadouts 1 and 3" );
	Check( ClearSlot( u, 0, Slot::Primary ) && u.profiles[0].loadouts[0].slot[0].empty() && !ClearSlot( u, 7, Slot::Primary ), "P15aq profile: ClearSlot" );
	SelectLoadout( u, 2 );
	Check( WireForSelected( u ) == "1,ak47,,,," , "P15aq profile: WireForSelected follows the selected loadout" );
}

void LoadoutSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestLoadoutCatalogue();
	TestLoadoutCatalogueCoversRegistry();
	TestLoadoutWireParse();
	TestLoadoutWireRoundTrip();
	TestLoadoutUserInfoKey();
	TestLoadoutFullCarry();
	TestLoadoutProfileJson();
	TestLoadoutProfileOps();
	gEngfuncs.Con_Printf( "tf_loadout_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Loadout_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_loadout_selftest", LoadoutSelfTest_f );
}

#endif // TF_DEV_TESTS
