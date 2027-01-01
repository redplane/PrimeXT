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
#include "tf_loadout_lock.h"
#include "tf_chat_notes.h"
#include "tf_loadout_lock.h"
#include "tf_loadout_ui.h"
#include "tf_chat_notes.h"
#include "weapons/tf_map_loadout.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_ammo.h"
#include "weapons/tf_magazines.h"
#include "weapons/tf_ammo_packs.h"
#include "weapon_context.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_weapon_attach.h"
#include "tf_variant_names.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <string>
#include <vector>
#include <utility>
#ifdef _WIN32
#include <direct.h>
#endif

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
		registry = registry && ( e || c.slot == Slot::Armor );	// P15bv.2: the armour rows are not weapons
		tokens = tokens && ( !strncmp( c.classname, "weapon_", 7 ) && !strcmp( c.classname + 7, c.token ) || c.slot == Slot::Armor && !strncmp( c.classname, "item_", 5 ) && !strcmp( c.classname + 5, c.token ));	// P15bv.2: an armour item is item_ + token
		names = names && c.displayName && c.displayName[0];
		for( int j = 0; j < i; j++ )
			names = names && strcmp( At( j ).displayName, c.displayName );
		if( e )
		{
			using WC = tf_weapon_registry::WeaponClass;
			const bool pistol = e->weaponClass == WC::Pistol, grenade = e->weaponClass == WC::Grenade;
			classes = classes && e->weaponClass != WC::Equipment && e->weaponClass != WC::Tool;
			if( e->weaponClass == WC::Melee ) classes = classes && c.slot == Slot::Melee;
			else if( pistol ) classes = classes && c.slot == Slot::Secondary;
			else if( grenade ) classes = classes && ( c.slot == Slot::Explosive || c.slot == Slot::Flash );
			else classes = classes && c.slot == Slot::Primary;
		}
		classes = classes && !strstr( c.classname, "dev" ) && strcmp( c.classname, "weapon_meter" ) && strcmp( c.classname, "weapon_c4" );
	}
	Check( Count() == 32, "P15aq loadout: the catalogue has 32 rows (P15ca.13: the P228; P15ca.9: the Serbu Super-Shorty; P15ca.8: the Beretta M9; P15bv.2: Kevlar and Kevlar + Helmet; P15bl.1: the Five-seveN; P15bf.1: the UMP-45; P15aw: the TMP; P15ay.1: the Desert Eagle; P15ay.2: the Galil; P15az.5: the ballistic shield)" );
	Check( per[0] == 18 && per[1] == 9 && per[2] == 1 && per[3] == 1 && per[4] == 1 && per[5] == 2, "P15as.3 loadout: 2 armour (P15bv.2), 18 primary (P15bn.1: the TMP left it; P15bf.1: the UMP-45; P15aw: the TMP; P15ay.2: the Galil; P15az.5: the ballistic shield), 7 secondary (P15ca.8: the Beretta M9; P15bn.1: the TMP; P15bl.1: the Five-seveN; P15ay.1: the Desert Eagle), 1 melee (the knife), 1 explosive, 1 flash" );
	Check( registry, "P15aq loadout: every catalogue class is in the weapon registry" );
	Check( tokens, "P15aq loadout: a token is the class name without weapon_" );
	Check( names, "P15aq loadout: display names are unique and non-empty" );
	// P15bq.1 (human 2026-12-16): the pistol is shown as "Five Seven"; the token and class stay (old profiles load)
	bool noOldName = true;
	for( int i = 0; i < Count(); i++ )
		noOldName = noOldName && !strstr( At( i ).displayName, "Five-seveN" );
	const Choice *fs = FindByToken( "fiveseven" );
	Check( fs && !strcmp( fs->displayName, "Five Seven" ) && !strcmp( fs->classname, "weapon_fiveseven" ) && fs->slot == Slot::Secondary && noOldName,
		"P15bq.1 loadout: token fiveseven is shown as Five Seven (class and slot unchanged, no catalogue name reads Five-seveN)" );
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
	Parsed p = ParseWire( "1,ak47,glock18,,m61,flashbang", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !strcmp( Cls( p, Slot::Primary ), "weapon_ak47" ) && !strcmp( Cls( p, Slot::Secondary ), "weapon_glock18" )
		&& !p.loadout.slot[2] && !strcmp( Cls( p, Slot::Explosive ), "weapon_m61" ) && !strcmp( Cls( p, Slot::Flash ), "weapon_flashbang" ), "P15aq wire: a full loadout" );
	p = ParseWire( "1,,hkusp,,,", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !p.loadout.slot[0] && !strcmp( Cls( p, Slot::Secondary ), "weapon_hkusp" ), "P15aq wire: a partial loadout" );
	p = ParseWire( "", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !p.loadout.slot[0], "P15aq wire: an empty string is an empty loadout, not an error" );
	p = ParseWire( nullptr, Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0, "P15aq wire: a missing key is an empty loadout" );
	p = ParseWire( "1,,,,,", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && !p.loadout.slot[0] && !p.loadout.slot[4], "P15aq wire: 1,,,,, is empty" );

	p = ParseWire( "1,glock18,ak47,,flashbang,m61", Known );
	Check( p.rejectCount == 4 && HasReject( p, Slot::Primary, Reject::WrongSlot ) && HasReject( p, Slot::Secondary, Reject::WrongSlot ) && HasReject( p, Slot::Explosive, Reject::WrongSlot )
		&& HasReject( p, Slot::Flash, Reject::WrongSlot ) && !p.loadout.slot[0] && !p.loadout.slot[1] && !p.loadout.slot[3] && !p.loadout.slot[4], "P15aq wire: weapons in the wrong slot are refused, each slot empty" );
	p = ParseWire( "1,xyz,AK47,,,abcdefghijklmnopq", Known );
	Check( p.rejectCount == 3 && HasReject( p, Slot::Primary, Reject::Unknown ) && HasReject( p, Slot::Secondary, Reject::Unknown ) && HasReject( p, Slot::Flash, Reject::Unknown ),
		"P15aq wire: unknown tokens (xyz, AK47 in capitals, a 17-character token) are unknown, never matched to another weapon" );
	p = ParseWire( "1,c4,meter,,devgrenade1,", Known );
	Check( HasReject( p, Slot::Primary, Reject::NotChoosable ) && HasReject( p, Slot::Secondary, Reject::NotChoosable ) && HasReject( p, Slot::Explosive, Reject::NotChoosable ),
		"P15aq wire: the C4 and the dev weapons are known but not choosable" );
	p = ParseWire( "1,ak47,,knife,,flashbang", Known );
	Check( p.rejectCount == 0 && !strcmp( Cls( p, Slot::Melee ), "weapon_knife" ) && !strcmp( Cls( p, Slot::Primary ), "weapon_ak47" ) && !strcmp( Cls( p, Slot::Flash ), "weapon_flashbang" ),
		"P15as.3 wire: the knife in the melee field is accepted, the rest is kept" );
	p = ParseWire( "1,ak47,,hkusp,,flashbang", Known );
	Check( HasReject( p, Slot::Melee, Reject::WrongSlot ) && !p.loadout.slot[2] && !strcmp( Cls( p, Slot::Primary ), "weapon_ak47" ) && !strcmp( Cls( p, Slot::Flash ), "weapon_flashbang" ),
		"P15as.3 wire: a non-melee token in the melee field is wrong-slot, the rest is kept" );
	p = ParseWire( "1,c4,,,,", nullptr );
	Check( HasReject( p, Slot::Primary, Reject::Unknown ), "P15aq wire: without a registry lookup a non-choosable token is unknown" );

	char longWire[96];
	memset( longWire, 'a', 80 ); longWire[80] = 0;	// P15bv.4: the limit is 79 now (was 63)
	p = ParseWire( longWire, Known );
	Check( p.malformed == Malformed::TooLong && !p.loadout.slot[0], "P15aq wire: 80 characters is too long (the whole loadout is empty)" );
	Check( ParseWire( "1,ak47,glock18,,m61", Known ).malformed == Malformed::Fields && ParseWire( "1,ak47,glock18,,m61,flashbang,x", Known ).malformed == Malformed::Fields,
		"P15aq wire: 5 or 7 fields is malformed" );
	p = ParseWire( "7,ak47,,,,,,,,,,", Known );	// P15db.1 (V-TEST): was "6,..."; version 6 is the attachment wire now
	Check( p.malformed == Malformed::Version && !p.loadout.slot[0], "P15aq wire: version 7 is malformed (P15db.1: version 6 is the attachment wire; P15bv.2: version 2 is the armour wire; P15bv.4: version 3 has the grenade counts; P15cr.3: version 4 has the extra magazines; P15cu.7: version 5 has the ammo packs)" );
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
		ok = ok && ( e || At( i ).slot == Slot::Armor );	// P15bv.2: the armour rows are not weapons, no registry row
	}
	const tf_ammo::AmmoType *m61 = tf_ammo::ByName( "m61" ), *fb = tf_ammo::ByName( "flashbang" ), *acp = tf_ammo::ByName( "45acp" );
	Check( ok && m61 && fb && acp && m61->maxCarry == 5 && fb->maxCarry == 5 && acp->maxCarry > 0 && m61->isGrenade && fb->isGrenade, "P15aq carry: M61 and flashbang carry 5 (P15bv.4), .45 ACP has a reserve" );
}

const char *kJsonOk = "{\"format\":1,\"selectedProfile\":\"Linh\",\"profiles\":[{\"name\":\"Ann\",\"selectedLoadout\":2,\"loadouts\":[]},"
	"{\"name\":\"Linh\",\"selectedLoadout\":1,\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_glock18\",\"melee\":\"\",\"explosive\":\"weapon_m61\",\"flash\":\"weapon_flashbang\"},"
	"{\"primary\":\"weapon_awp\",\"secondary\":\"weapon_nothere\"},{}]}]}";

void TestLoadoutProfileJson( void )
{
	using namespace tf_loadout_profile;
	Store s;
	LoadReport r = ParseJson( kJsonOk, s );
	Check( r.result == LoadResult::Ok && s.profiles.size() == 2 && s.selectedProfile == 1 && s.profiles[1].loadouts[0].slot[0] == "weapon_ak47" && s.profiles[0].selectedLoadout == 1, "P15aq profile: a valid file" );
	Check( WireForSelected( s ) == "3,ak47,glock18,knife,m61,flashbang,,1,1", "P15as.3 profile: the wire of the selected loadout (the empty melee read as the knife)" );
	s.profiles[1].selectedLoadout = 1;
	Check( WireForSelected( s ) == "3,awp,,knife,,,,,", "P15aq profile: an unknown class name is kept in the store but left out of the wire" );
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
	Check( WireForSelected( u ) == "3,ak47,,knife,,,,," , "P15aq profile: WireForSelected follows the selected loadout" );
}

// ---- P15aq.2: what the menu screen runs (the screen is built on exactly these calls) ----

void TestLoadoutFilter( void )
{
	int n[kFilterCount] = {};
	for( int f = 0; f < kFilterCount; f++ )
		for( int i = 0; i < Count(); i++ )
			if( MatchesFilter( At( i ), (Filter)f ))
				n[f]++;
	Check( n[0] == 32 && n[1] == 18 && n[2] == 9 && n[3] == 1 && n[4] == 2 && n[5] == 2, "P15as.3 filter: All 30 (P15ca.8: the Beretta M9; P15bv.2: Equipment 2), Primary 18 (P15bn.1: the TMP left it; P15bf.1: the UMP-45; P15ay.2: the Galil; P15az.5: the ballistic shield), Secondary 7 (P15ca.8: the Beretta M9; P15bn.1: the TMP; P15bl.1: the Five-seveN; P15ay.1: the Desert Eagle), Melee 1 (the knife), Grenade 2" );
	bool gren = true;
	for( int i = 0; i < Count(); i++ )
		gren = gren && ( MatchesFilter( At( i ), Filter::Grenade ) == ( At( i ).slot == Slot::Explosive || At( i ).slot == Slot::Flash ));
	Check( gren && MatchesFilter( At( 0 ), (Filter)99 ), "P15aq filter: Grenade = explosive or flash; an out-of-range filter matches everything" );
	Check( !strcmp( FilterLabel( Filter::All ), "All" ) && !strcmp( FilterLabel( Filter::Primary ), "Primary" ) && !strcmp( FilterLabel( Filter::Secondary ), "Secondary" )
		&& !strcmp( FilterLabel( Filter::Melee ), "Melee" ) && !strcmp( FilterLabel( Filter::Grenade ), "Grenade" ) && !strcmp( FilterLabel( Filter::Equipment ), "Equipment" ) && !strcmp( FilterLabel( (Filter)99 ), "" ), "P15aq filter: labels" );
}

// ---- P15bv.1: the scrolling card window of the loadout screen ----

void TestLoadoutScrollModel( void )
{
	Check( ScrollMaxRow( 27, 3, 7 ) == 2 && ScrollMaxRow( 21, 3, 7 ) == 0 && ScrollMaxRow( 22, 3, 7 ) == 1 && ScrollMaxRow( 0, 3, 7 ) == 0 && ScrollMaxRow( -5, 3, 7 ) == 0
		&& ScrollMaxRow( 27, 0, 7 ) == 0 && ScrollMaxRow( 27, 3, 0 ) == 0, "P15bv.1 scroll: ScrollMaxRow (27 -> 2, 21 -> 0, 22 -> 1, bad input -> 0)" );
	Check( ClampScrollRow( -1, 27, 3, 7 ) == 0 && ClampScrollRow( 5, 27, 3, 7 ) == 2 && ClampScrollRow( 1, 27, 3, 7 ) == 1 && ClampScrollRow( 3, 10, 3, 7 ) == 0, "P15bv.1 scroll: ClampScrollRow" );
	Check( ScrollRowAfterWheel( 0, 1, 27, 3, 7 ) == 1 && ScrollRowAfterWheel( 0, 10, 27, 3, 7 ) == 2 && ScrollRowAfterWheel( 1, -3, 27, 3, 7 ) == 0 && ScrollRowAfterWheel( 0, 1, 12, 3, 7 ) == 0,
		"P15bv.1 scroll: the wheel moves one row per notch, clamped; a list that fits stays at 0" );
	const int trackY = 152, trackH = 524, minH = 24;
	const ScrollThumb none = ThumbFor( 0, 21, 3, 7, trackY, trackH, minH );
	Check( !none.shown, "P15bv.1 scroll: no thumb when every item fits" );
	const ScrollThumb t0 = ThumbFor( 0, 27, 3, 7, trackY, trackH, minH ), t1 = ThumbFor( 1, 27, 3, 7, trackY, trackH, minH ), t2 = ThumbFor( 2, 27, 3, 7, trackY, trackH, minH );
	Check( t0.shown && t0.h == trackH * 7 / 9 && t0.y == trackY && t2.y + t2.h == trackY + trackH && t0.y < t1.y && t1.y < t2.y, "P15bv.1 scroll: thumb size, ends and monotonic position" );
	const ScrollThumb tiny = ThumbFor( 0, 3000, 3, 7, trackY, trackH, minH );
	Check( tiny.shown && tiny.h == minH && ThumbFor( 0, 27, 3, 7, trackY, 10, 24 ).h == 10 && !ThumbFor( 0, 27, 3, 7, trackY, 0, 24 ).shown, "P15bv.1 scroll: the thumb is at least minThumbH and never longer than the track" );
	Check( RowForTrackClick( 1, t1.y - 5, t1, 27, 3, 7 ) == 0 && RowForTrackClick( 0, t0.y + t0.h + 5, t0, 27, 3, 7 ) == 2 && RowForTrackClick( 1, t1.y + 3, t1, 27, 3, 7 ) == 1
		&& RowForTrackClick( 1, t1.y + t1.h, t1, 27, 3, 7 ) == 2 && RowForTrackClick( 1, 0, none, 21, 3, 7 ) == 0, "P15bv.1 scroll: a click above the thumb pages up, below pages down, on it does nothing (all clamped)" );
	Check( RowForThumbDrag( trackY, trackY, trackH, t0.h, 27, 3, 7 ) == 0 && RowForThumbDrag( trackY + trackH - t0.h, trackY, trackH, t0.h, 27, 3, 7 ) == 2 && RowForThumbDrag( trackY - 50, trackY, trackH, t0.h, 27, 3, 7 ) == 0
		&& RowForThumbDrag( trackY + trackH + 50, trackY, trackH, t0.h, 27, 3, 7 ) == 2 && RowForThumbDrag( trackY + ( trackH - t0.h ) / 2, trackY, trackH, t0.h, 27, 3, 7 ) == 1
		&& RowForThumbDrag( trackY + 9, trackY, trackH, t0.h, 12, 3, 7 ) == 0 && RowForThumbDrag( trackY + 9, trackY, trackH, trackH, 27, 3, 7 ) == 0, "P15bv.1 scroll: a thumb drag maps to the nearest row, clamped" );
	bool reach = true;
	for( int f = 0; f < kFilterCount; f++ )
	{
		int n = 0;
		for( int i = 0; i < Count(); i++ )
			if( MatchesFilter( At( i ), (Filter)f ))
				n++;
		const int max = ScrollMaxRow( n, 3, 7 );
		reach = reach && ( max + 7 ) * 3 >= n && ( n > 21 || max == 0 ) && ( n <= 21 || max > 0 );
	}
	Check( reach, "P15bv.1 scroll: every filter tab can reach its last item at the maximum scroll; a tab of 21 or fewer does not scroll" );
}

void TestLoadoutFitText( void )
{
	char o[64];
	Check( FitText( "AK-47", 12, o, sizeof( o )) == 5 && !strcmp( o, "AK-47" ), "P15aq fit: a short text is unchanged" );
	Check( FitText( "0123456789012345678901234", 12, o, sizeof( o )) == 12 && !strcmp( o, "012345678..." ), "P15aq fit: 25 characters into 12 -> 9 + ..." );
	Check( FitText( "abcdef", 3, o, sizeof( o )) == 3 && !strcmp( o, "abc" ), "P15aq fit: no room for the dots is a plain cut" );
	Check( FitText( "abcdefghij", 20, o, 6 ) == 5 && !strcmp( o, "ab..." ), "P15aq fit: a too-small buffer limits the length and stays terminated" );
	Check( FitText( "", 10, o, sizeof( o )) == 0 && !o[0] && FitText( nullptr, 10, o, sizeof( o )) == 0 && !o[0] && FitText( "x", 5, nullptr, 4 ) == 0 && FitText( "x", 5, o, 0 ) == 0, "P15aq fit: empty, null text, null or empty buffer" );
	bool names = true;
	for( int i = 0; i < Count(); i++ )
		names = names && FitText( At( i ).displayName, 20, o, sizeof( o )) == (int)strlen( At( i ).displayName );
	Check( names, "P15aq fit: every weapon name fits a card (20 characters)" );
}

std::string ScratchDir( const char *leaf )
{
	std::string base;
	if( !tf_loadout_profile::Directory( base ))
		return "";
	return base + "\\selftest-" + leaf;
}

std::string ReadAll( const std::string &path )
{
	std::string r;
	if( FILE *f = fopen( path.c_str(), "rb" ))
	{
		char b[512];
		size_t n;
		while(( n = fread( b, 1, sizeof( b ), f )) > 0 )
			r.append( b, n );
		fclose( f );
	}
	return r;
}

void TestLoadoutUnreadableKeep( void )
{
	using namespace tf_loadout_profile;
	const std::string dir = ScratchDir( "keep" );
	Check( !dir.empty(), "P15aq keep: a folder for the scratch files resolves" );
	if( dir.empty())
		return;
	Store s;
	CreateProfile( s, "Keep" );
	std::string kept;
	Check( SaveFile( dir, s, false, &kept ) == SaveResult::Ok && kept.empty(), "P15aq keep: a normal save keeps no copy" );
	// make the file unreadable, then save with the flag
	if( FILE *f = fopen(( dir + "\\loadouts.json" ).c_str(), "wb" )) { fputs( "{ not json", f ); fclose( f ); }
	Store t;
	Check( LoadFile( dir, t ).result == LoadResult::Unreadable, "P15aq keep: the garbage file is Unreadable" );
	Check( SaveFile( dir, s, true, &kept ) == SaveResult::Ok && !kept.empty() && kept.find( "loadouts.unreadable-" ) != std::string::npos && ReadAll( kept ) == "{ not json", "P15aq keep: the first save keeps the old bytes in loadouts.unreadable-<stamp>.json" );
	Store u;
	Check( LoadFile( dir, u ).result == LoadResult::Ok && u.profiles.size() == 1 && u.profiles[0].name == "Keep", "P15aq keep: the new file reads back" );
	kept.clear();
	Check( SaveFile( dir, s, false, &kept ) == SaveResult::Ok && kept.empty(), "P15aq keep: a later save without the flag keeps nothing" );
	// a folder that cannot be created: a path below a file
	Check( SaveFile( dir + "\\loadouts.json\\sub", s, false, nullptr ) == SaveResult::CannotCreateDir || SaveFile( dir + "\\loadouts.json\\sub", s, false, nullptr ) == SaveResult::CannotWrite, "P15aq keep: a folder below a file cannot be written (an error, no crash)" );
	Check( SaveFile( "", s, false, nullptr ) == SaveResult::CannotCreateDir, "P15aq keep: an empty folder name is CannotCreateDir" );
}

void TestLoadoutTwoWriters( void )
{
	using namespace tf_loadout_profile;
	const std::string dir = ScratchDir( "two" );
	if( dir.empty())
		return;
	Store a, b;
	CreateProfile( a, "First" );
	CreateProfile( b, "Second" );
	Check( SaveFile( dir, a, false, nullptr ) == SaveResult::Ok && SaveFile( dir, b, false, nullptr ) == SaveResult::Ok, "P15aq two writers: both saves succeed" );
	Store r;
	Check( LoadFile( dir, r ).result == LoadResult::Ok && r.profiles.size() == 1 && r.profiles[0].name == "Second", "P15aq two writers: the last save wins" );
	Check( ReadAll( dir + "\\loadouts.json.tmp" ).empty(), "P15aq two writers: no temp file is left" );
}

// the exact call sequence of the screen: place / tab / remove / marks / profile limits / wire after each step
void TestLoadoutMenuModelFlow( void )
{
	using namespace tf_loadout_profile;
	Store s;
	Slot placed;
	Check( PlaceWeapon( s, 0, "weapon_ak47", &placed ) == PlaceResult::NoProfile && WireForSelected( s ).empty(), "P15aq flow: no profile -> a click is refused and the wire is empty" );
	CreateProfile( s, "Linh" );
	PlaceWeapon( s, 0, "weapon_ak47", &placed );
	PlaceWeapon( s, 0, "weapon_glock18", &placed );
	PlaceWeapon( s, 0, "weapon_m61", &placed );
	PlaceWeapon( s, 0, "weapon_flashbang", &placed );
	Check( WireForSelected( s ) == "3,ak47,glock18,knife,m61,flashbang,,1,1", "P15aq flow: four clicks fill primary, secondary, explosive and flash of loadout 1" );
	SelectLoadout( s, 1 );
	PlaceWeapon( s, 1, "weapon_awp", &placed );
	Check( WireForSelected( s ) == "3,awp,,knife,,,,," , "P15aq flow: tab 2 and the AWP" );
	SelectLoadout( s, 2 );
	PlaceWeapon( s, 2, "weapon_ak47", &placed );
	Check( LoadoutMarks( s.profiles[0], "weapon_ak47" ) == 5u && LoadoutMarks( s.profiles[0], "weapon_awp" ) == 2u, "P15aq flow: the AK-47 is marked in loadouts 1 and 3, the AWP in 2" );
	ClearSlot( s, 2, Slot::Primary );
	Check( WireForSelected( s ) == "3,,,knife,,,,," && LoadoutMarks( s.profiles[0], "weapon_ak47" ) == 1u, "P15aq flow: remove primary of loadout 3 -> an empty wire, the mark stays in loadout 1" );
	Check( CreateProfile( s, "linh" ) == NameCheck::Duplicate && CreateProfile( s, "" ) == NameCheck::Empty && CreateProfile( s, "0123456789012345678901234" ) == NameCheck::TooLong, "P15aq flow: duplicate, empty and 25-character names are refused" );
	int made = 1;
	for( int i = 0; i < 12; i++ )
		if( CreateProfile( s, ( "p" + std::to_string( i )).c_str()) == NameCheck::Ok )
			made++;
	Check( made == 10 && s.profiles.size() == 10, "P15aq flow: at most 10 profiles (the 11th is refused)" );
	const int sel = s.selectedProfile;
	DeleteProfile( s, sel );
	Check( s.profiles.size() == 9 && s.selectedProfile >= 0 && s.selectedProfile < 9, "P15aq flow: deleting the selected profile selects another" );
	// a name of 24 characters is accepted; a stored unknown class is kept and is not in the wire
	Store t;
	Check( CreateProfile( t, "012345678901234567890123" ) == NameCheck::Ok, "P15aq flow: a 24-character name is accepted" );
	t.profiles[0].loadouts[0].slot[0] = "weapon_from_a_newer_version";
	Check( WireForSelected( t ) == "3,,,knife,,,,," && t.profiles[0].loadouts[0].slot[0] == "weapon_from_a_newer_version", "P15aq flow: an unknown stored class is kept but never sent" );
}


// ---- P15aq.3: the in-game change (B) ----

void TestLoadoutWeaponAction( void )
{
	Check( WeaponActionFromButtons( IN_ATTACK ) == WeaponAction::Attack, "P15aq.3 action: IN_ATTACK is the attack action" );
	Check( WeaponActionFromButtons( IN_ATTACK2 ) == WeaponAction::Attack2, "P15aq.3 action: IN_ATTACK2 (scope / zoom) is an action" );
	Check( WeaponActionFromButtons( IN_RELOAD ) == WeaponAction::Reload, "P15aq.3 action: IN_RELOAD is an action" );
	Check( WeaponActionFromButtons( IN_ALT1 ) == WeaponAction::FireMode, "P15aq.3 action: IN_ALT1 (the fire-mode key) is an action" );
	Check( WeaponActionFromButtons( IN_ATTACK | IN_RELOAD | IN_ALT1 | IN_ATTACK2 ) == WeaponAction::Attack, "P15aq.3 action: priority attack first" );
	Check( WeaponActionFromButtons( IN_ATTACK2 | IN_RELOAD | IN_ALT1 ) == WeaponAction::Attack2, "P15aq.3 action: then attack2" );
	Check( WeaponActionFromButtons( IN_RELOAD | IN_ALT1 ) == WeaponAction::Reload, "P15aq.3 action: then reload, then the fire-mode key" );
	Check( WeaponActionFromButtons( IN_ATTACK | IN_USE | IN_JUMP ) == WeaponAction::Attack, "P15aq.3 action: other buttons do not hide an action" );
	const int none[] = { 0, IN_USE, IN_JUMP, IN_DUCK, IN_FORWARD, IN_BACK, IN_MOVELEFT, IN_MOVERIGHT, IN_LEFT, IN_RIGHT, IN_RUN, IN_SCORE,
		IN_USE | IN_JUMP | IN_DUCK | IN_FORWARD | IN_MOVELEFT };
	bool noneOk = true;
	for( int b : none )
		noneOk = noneOk && WeaponActionFromButtons( b ) == WeaponAction::None;
	Check( noneOk, "P15aq.3 action: no button, use, jump, duck, movement, turning, run and score are not weapon actions" );
	Check( !strcmp( WeaponActionName( WeaponAction::None ), "none" ) && !strcmp( WeaponActionName( WeaponAction::Attack ), "attack" ) && !strcmp( WeaponActionName( WeaponAction::Attack2 ), "attack2" )
		&& !strcmp( WeaponActionName( WeaponAction::Reload ), "reload" ) && !strcmp( WeaponActionName( WeaponAction::FireMode ), "firemode" ) && !strcmp( WeaponActionName( (WeaponAction)99 ), "" ),
		"P15aq.3 action: names (out of range -> empty)" );
}

void TestLoadoutChangeRule( void )
{
	const ChangeFacts good = { true, true, false, true, 0.0f };
	Check( DecideChange( good ) == Verdict::Allowed, "P15aq.3 rule: every condition good -> Allowed" );
	ChangeFacts f = good;
	f.playing = false;
	Check( DecideChange( f ) == Verdict::NotPlaying, "P15aq.3 rule: not playing alone -> NotPlaying" );
	f = good; f.modeAllows = false;
	Check( DecideChange( f ) == Verdict::ModeForbids, "P15aq.3 rule: the mode forbids alone -> ModeForbids" );
	f = good; f.weaponUsed = true;
	Check( DecideChange( f ) == Verdict::WeaponUsed, "P15aq.3 rule: a weapon was used alone -> WeaponUsed" );
	f = good; f.hasSpawnPoint = false;
	Check( DecideChange( f ) == Verdict::NoSpawnPoint, "P15aq.3 rule: no spawn point alone -> NoSpawnPoint" );
	f = good; f.distance = 500.0f;
	Check( DecideChange( f ) == Verdict::TooFar, "P15aq.3 rule: 500 u alone -> TooFar" );

	// the order when several fail: NotPlaying, ModeForbids, WeaponUsed, NoSpawnPoint, TooFar
	const ChangeFacts bad = { false, false, true, false, 9999.0f };
	f = bad;
	Check( DecideChange( f ) == Verdict::NotPlaying, "P15aq.3 rule: all fail -> NotPlaying first" );
	f.playing = true;
	Check( DecideChange( f ) == Verdict::ModeForbids, "P15aq.3 rule: then ModeForbids" );
	f.modeAllows = true;
	Check( DecideChange( f ) == Verdict::WeaponUsed, "P15aq.3 rule: then WeaponUsed" );
	f.weaponUsed = false;
	Check( DecideChange( f ) == Verdict::NoSpawnPoint, "P15aq.3 rule: then NoSpawnPoint" );
	f.hasSpawnPoint = true;
	Check( DecideChange( f ) == Verdict::TooFar, "P15aq.3 rule: then TooFar" );

	// the 10 m boundary: 393.7 u allowed, just above refused
	f = good;
	bool edge = true;
	f.distance = 0.0f;       edge = edge && DecideChange( f ) == Verdict::Allowed;
	f.distance = kChangeRadius; edge = edge && DecideChange( f ) == Verdict::Allowed;
	Check( edge && fabsf( kChangeRadius - 393.7f ) < 0.001f, "P15aq.3 rule: 0 and 393.7 u are allowed (the radius is 10 m x 39.37)" );
	f.distance = 393.71f;
	const bool a = DecideChange( f ) == Verdict::TooFar;
	f.distance = 394.0f;
	const bool b = DecideChange( f ) == Verdict::TooFar;
	f.distance = nextafterf( kChangeRadius, 1000.0f );
	const bool c = DecideChange( f ) == Verdict::TooFar;
	Check( a && b && c, "P15aq.3 rule: 393.71, 394 and the next float above 393.7 are TooFar" );
	f.distance = nanf( "" );
	const bool n1 = DecideChange( f ) == Verdict::TooFar;
	f.distance = -1.0f;
	const bool n2 = DecideChange( f ) == Verdict::TooFar;
	Check( n1 && n2, "P15aq.3 rule: a NaN or negative distance is TooFar (never a free change)" );
}

void TestLoadoutChangeCooldown( void )
{
	Check( !ApplyCooldownOver( 10.0f, 9.51f ), "P15aq.3 cooldown: 0.49 s after the last apply is refused" );
	Check( ApplyCooldownOver( 10.0f, 9.5f ), "P15aq.3 cooldown: 0.5 s after is allowed" );
	Check( ApplyCooldownOver( 10.0f, 5.0f ), "P15aq.3 cooldown: much later is allowed" );
	Check( ApplyCooldownOver( 0.0f, -1000.0f ) && ApplyCooldownOver( 5.0f, -1.0e30f ), "P15aq.3 cooldown: the first apply (last = long ago) is allowed" );
	Check( ApplyCooldownOver( 2.0f, 50.0f ), "P15aq.3 cooldown: a clock that went back (a new map) counts as over" );
	Check( kApplyCooldown == 0.5f && kStatusInterval == 0.25f, "P15aq.3 cooldown: constants 0.5 s and 0.25 s" );
}

void TestLoadoutVerdictText( void )
{
	bool all = true, distinct = true;
	for( int v = 0; v < kVerdictCount; v++ )
	{
		const char *n = VerdictName( (Verdict)v ), *t = VerdictText( (Verdict)v );
		all = all && n[0] && t[0];
		for( int w = 0; w < v; w++ )
			distinct = distinct && strcmp( n, VerdictName( (Verdict)w )) && strcmp( t, VerdictText( (Verdict)w ));
	}
	Check( all && distinct, "P15aq.3 text: every verdict has a distinct name and status text" );
	Check( !strcmp( VerdictText( Verdict::WeaponUsed ), "Locked: you have used a weapon" ) && !strcmp( VerdictText( Verdict::Allowed ), "Change allowed" ), "P15aq.3 text: the status lines of the description" );
	Check( strstr( VerdictText( Verdict::TooFar ), "10 m" ) && strstr( VerdictText( Verdict::ModeForbids ), "mode" ), "P15aq.3 text: too far and mode lines" );
	Check( !strcmp( VerdictName( Verdict::Allowed ), "allowed" ) && !strcmp( VerdictName( Verdict::WeaponUsed ), "weapon-used" ) && !strcmp( VerdictName( Verdict::TooFar ), "too-far" )
		&& !strcmp( VerdictName( Verdict::NoSpawnPoint ), "no-spawn-point" ) && !strcmp( VerdictName( Verdict::NotPlaying ), "not-playing" ) && !strcmp( VerdictName( Verdict::ModeForbids ), "mode" ),
		"P15aq.3 text: the log names" );
	Check( !VerdictText( (Verdict)99 )[0] && !VerdictName( (Verdict)99 )[0], "P15aq.3 text: out of range -> empty" );
}

void TestBOpensScreen( void )
{
	// P15da.2 (L7): replaces TestLoadoutBKey (P15aq.3c: B opened only on an Allowed verdict)
	Check( BOpensScreen( true ), "P15da.2 B: in a game B opens the screen whatever the verdict (allowed, weapon used, too far, not playing, mode, no spawn point) and before any verdict" );
	Check( !BOpensScreen( false ), "P15da.2 B: before a game B does nothing" );
}

void TestLoadoutUiState( void )
{
	UiState s = ParseState( "0 1 7 1234" );
	Check( s.verdict == 0 && s.event == 1 && s.sequence == 7 && s.tag == 1234, "P15aq.3 state: a good text parses" );
	Check( ParseState( nullptr ).verdict == -1 && ParseState( "" ).verdict == -1 && ParseState( "x" ).verdict == -1 && ParseState( "0 1 2" ).verdict == -1, "P15aq.3 state: null, empty, junk and a short text are 'waiting'" );
	Check( ParseState( "9 0 1 0" ).verdict == -1 && ParseState( "0 5 1 0" ).verdict == -1 && ParseState( "0 0 -1 0" ).verdict == -1 && ParseState( "0 0 1 70000" ).verdict == -1, "P15aq.3 state: out-of-range fields are 'waiting'" );
	Check( ParseState( "-1 0 3 0" ).verdict == -1 && ParseState( "-1 0 3 0" ).sequence == 3, "P15aq.3 state: -1 is the waiting verdict" );
	Check( !strcmp( UiStatusLine( ParseState( "-1 0 0 0" )), "Waiting for the server" ), "P15aq.3 state: waiting line" );
	Check( !strcmp( UiStatusLine( ParseState( "0 0 1 0" )), "Change allowed" ) && !strcmp( UiStatusLine( ParseState( "3 2 1 0" )), "Locked: you have used a weapon" ), "P15aq.3 state: allowed and refused lines" );
	Check( !strcmp( UiStatusLine( ParseState( "0 1 1 0" )), "Loadout changed" ), "P15aq.3 state: an Applied event says the loadout changed" );
	Check( UiCanApply( ParseState( "0 0 1 0" )) && !UiCanApply( ParseState( "3 0 1 0" )) && !UiCanApply( ParseState( "-1 0 0 0" )) && !UiCanApply( ParseState( "5 2 1 0" )), "P15aq.3 state: Use now is enabled only for an Allowed verdict" );
	const unsigned a = WireTag( "1,ak47,glock18,,m61,flashbang" ), b = WireTag( "1,awp,,,," ), c = WireTag( "" );
	Check( a && b && c && a != b && a == WireTag( "1,ak47,glock18,,m61,flashbang" ) && a <= 65535 && WireTag( nullptr ) == 0, "P15aq.3 state: the wire tag is stable, distinct for two loadouts, never 0 (0 = none)" );
}

// ---- P15az.3: the 1 / 2 / 3 keys ----

void TestLoadoutTabKeys( void )
{
	const int kEnd = 1001, kDown = 1002, kPgDn = 1003;
	Check( TabForKey( '1', kEnd, kDown, kPgDn ) == 0 && TabForKey( '2', kEnd, kDown, kPgDn ) == 1 && TabForKey( '3', kEnd, kDown, kPgDn ) == 2, "P15az.3 keys: 1, 2, 3 select tab 1, 2, 3" );
	Check( TabForKey( '0', kEnd, kDown, kPgDn ) == -1 && TabForKey( '4', kEnd, kDown, kPgDn ) == -1 && TabForKey( 'b', kEnd, kDown, kPgDn ) == -1 && TabForKey( -1, kEnd, kDown, kPgDn ) == -1, "P15az.3 keys: 0, 4, b and -1 select nothing" );
	Check( TabForKey( kEnd, kEnd, kDown, kPgDn ) == 0 && TabForKey( kDown, kEnd, kDown, kPgDn ) == 1 && TabForKey( kPgDn, kEnd, kDown, kPgDn ) == 2, "P15az.3 keys: the keypad End, Down and PgDn select tab 1, 2, 3" );
	Check( ActionForTabKey( false, true, 1, -1 ) == KeyAction::SelectOnly && ActionForTabKey( false, false, 1, -1 ) == KeyAction::SelectOnly, "P15az.3 keys: before a game a key only selects" );
	Check( ActionForTabKey( true, false, 1, -1 ) == KeyAction::Nothing, "P15az.3 keys: in game with no profile nothing happens" );
	Check( ActionForTabKey( true, true, 1, 1 ) == KeyAction::Close, "P15az.3 keys: in game the tab in use closes the screen" );
	Check( ActionForTabKey( true, true, 2, 1 ) == KeyAction::Apply && ActionForTabKey( true, true, 0, -1 ) == KeyAction::Apply, "P15az.3 keys: in game another tab (or an unknown one in use) asks the server" );
	Check( !strcmp( KeyActionName( KeyAction::Apply ), "apply" ) && !strcmp( KeyActionName( KeyAction::Close ), "close" ) && !strcmp( KeyActionName( KeyAction::SelectOnly ), "select" ) && !strcmp( KeyActionName( KeyAction::Nothing ), "nothing" ), "P15az.3 keys: action names" );
}

// ---- P15as.3: the knife in every loadout ----

void TestMeleeCatalogue( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	const Choice *k = FindByClassname( "weapon_knife" );
	Check( k && k->slot == Slot::Melee && !strcmp( k->token, "knife" ) && !strcmp( k->displayName, "Knife" ) && FindByToken( "knife" ) == k, "P15as.3 catalogue: the knife row is in the Melee slot" );
	int melee = 0;
	for( int i = 0; i < Count(); i++ )
		if( At( i ).slot == Slot::Melee )
			melee++;
	Check( melee == 1, "P15as.3 catalogue: the Melee slot holds only the knife" );
	Parsed p = ParseWire( "1,,,knife,,", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.slot[2] == k && !p.loadout.slot[0] && !p.loadout.slot[1], "P15as.3 wire: 1,,,knife,, is accepted" );
	const char *wrong[] = { "1,knife,,,,", "1,,knife,,,", "1,,,,knife,", "1,,,,,knife" };
	const Slot wrongSlot[] = { Slot::Primary, Slot::Secondary, Slot::Explosive, Slot::Flash };
	bool ok = true;
	for( int i = 0; i < 4; i++ )
	{
		p = ParseWire( wrong[i], Known );
		ok = ok && p.rejectCount == 1 && HasReject( p, wrongSlot[i], Reject::WrongSlot ) && !p.loadout.slot[(int)wrongSlot[i]];
	}
	Check( ok, "P15as.3 wire: the knife in the primary, secondary, explosive or flash field is wrong-slot" );
	p = ParseWire( "1,,,ak47,,", Known );
	Check( HasReject( p, Slot::Melee, Reject::WrongSlot ) && !p.loadout.slot[2], "P15as.3 wire: the AK-47 in the melee field is wrong-slot" );
	p = ParseWire( "1,,,c4,,", Known );
	Check( HasReject( p, Slot::Melee, Reject::NotChoosable ), "P15as.3 wire: the C4 in the melee field is not choosable" );
	p = ParseWire( "1,,,zzz,,", Known );
	Check( HasReject( p, Slot::Melee, Reject::Unknown ), "P15as.3 wire: an unknown token in the melee field is unknown" );
	Check( DefaultMelee() == k && !strcmp( kDefaultMeleeClassname, "weapon_knife" ), "P15as.3 catalogue: DefaultMelee is the knife" );
	Loadout l = {};
	Check( FillDefaultMelee( l ) && l.slot[2] == k && !FillDefaultMelee( l ) && l.slot[2] == k, "P15as.3 catalogue: FillDefaultMelee fills an empty melee slot once" );
	Loadout other = {};
	other.slot[2] = FindByToken( "ak47" );
	Check( !FillDefaultMelee( other ) && other.slot[2] == FindByToken( "ak47" ), "P15as.3 catalogue: FillDefaultMelee never replaces a filled slot" );
	Check( IsMeleeChoice( "weapon_knife" ) && !IsMeleeChoice( "weapon_ak47" ) && !IsMeleeChoice( "weapon_c4" ) && !IsMeleeChoice( nullptr ) && !IsMeleeChoice( "weapon_nothere" ), "P15as.3 catalogue: IsMeleeChoice" );
	bool reg = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass == WC::Melee && !strstr( e.classname, "dev" ))
			reg = reg && IsMeleeChoice( e.classname );
	}
	Check( reg, "P15as.3 catalogue: every registry melee weapon has a catalogue row in the Melee slot" );
	Check( !strcmp( RejectName( Reject::NotChoosable ), "not-choosable" ) && !strcmp( RejectName( (Reject)9 ), "" ), "P15as.3 wire: no melee-locked reject name remains" );
}

void TestMeleeProfile( void )
{
	using namespace tf_loadout_profile;
	Store s;
	CreateProfile( s, "New" );
	bool all = true;
	for( int l = 0; l < kLoadouts; l++ )
		all = all && s.profiles[0].loadouts[l].slot[(int)Slot::Melee] == "weapon_knife";
	Check( all && WireForSelected( s ) == "3,,,knife,,,,,", "P15as.3 profile: a new profile has the knife in all 3 loadouts" );

	// an old file: an empty melee and no melee key at all
	const char *old = "{\"format\":1,\"selectedProfile\":\"Old\",\"profiles\":[{\"name\":\"Old\",\"selectedLoadout\":1,\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_glock17\",\"melee\":\"\",\"explosive\":\"weapon_m61\",\"flash\":\"weapon_flashbang\"},"
		"{\"primary\":\"weapon_awp\"},{\"melee\":\"weapon_future_blade\"}]}]}";
	Store o;
	const LoadReport r = ParseJson( old, o );
	Check( r.result == LoadResult::Ok && r.filledMelee == 2 && o.profiles[0].loadouts[0].slot[2] == "weapon_knife" && o.profiles[0].loadouts[1].slot[2] == "weapon_knife", "P15as.3 profile: an old file's empty or missing melee reads as the knife (2 filled)" );
	Check( o.profiles[0].loadouts[2].slot[2] == "weapon_future_blade", "P15as.3 profile: an unknown stored melee name is kept" );
	Check( o.profiles[0].loadouts[0].slot[0] == "weapon_ak47" && o.profiles[0].loadouts[0].slot[1] == "weapon_glock18" && o.profiles[0].loadouts[0].slot[3] == "weapon_m61" && o.profiles[0].loadouts[0].slot[4] == "weapon_flashbang"
		&& o.profiles[0].loadouts[1].slot[0] == "weapon_awp", "P15as.3 profile: the rest of an old loadout is unchanged" );
	o.profiles[0].selectedLoadout = 1;
	Check( WireForSelected( o ) == "3,awp,,knife,,,,,", "P15as.3 profile: the wire of an old loadout carries the knife" );
	o.profiles[0].selectedLoadout = 2;
	Check( WireForSelected( o ) == "3,,,,,,,,", "P15as.3 profile: an unknown melee name is left out of the wire (the server gives the knife)" );
	Store none;
	Check( ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\"}]}", none ).filledMelee == 3 && none.profiles[0].loadouts[2].slot[2] == "weapon_knife", "P15as.3 profile: a profile with no loadouts at all gets the knife in all 3" );
	Check( EnsureMeleeAll( none ) == 0, "P15as.3 profile: EnsureMeleeAll on a filled store fills nothing" );
	tf_loadout_profile::Loadout lo;
	Check( EnsureMelee( lo ) && lo.slot[2] == "weapon_knife" && !EnsureMelee( lo ), "P15as.3 profile: EnsureMelee fills an empty slot once" );

	{	// P15bn.1: a stored weapon in a slot that is not its catalogue slot moves there
		Store m;
		const LoadReport mr = ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_tmp\",\"secondary\":\"weapon_hkusp\",\"melee\":\"weapon_knife\"},"
			"{\"primary\":\"weapon_future_gun\",\"secondary\":\"weapon_deagle\"},{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_tmp\"}]},{\"name\":\"B\",\"loadouts\":[{\"primary\":\"weapon_tmp\"}]}]}", m );
		Check( mr.result == LoadResult::Ok && mr.movedSlots == 2, "P15bn.1 profile: reading moves the TMP stored as Primary in two profiles (2 moved)" );
		Check( m.profiles[0].loadouts[0].slot[0].empty() && m.profiles[0].loadouts[0].slot[1] == "weapon_tmp" && m.profiles[0].loadouts[0].slot[2] == "weapon_knife", "P15bn.1 profile: Primary empty, Secondary = TMP (it replaced the USP), melee untouched" );
		Check( m.profiles[0].loadouts[1].slot[0] == "weapon_future_gun" && m.profiles[0].loadouts[1].slot[1] == "weapon_deagle", "P15bn.1 profile: an unknown name stays, a right slot is untouched" );
		Check( m.profiles[0].loadouts[2].slot[0] == "weapon_ak47" && m.profiles[0].loadouts[2].slot[1] == "weapon_tmp", "P15bn.1 profile: the TMP already in Secondary is unchanged" );
		Check( m.profiles[1].loadouts[0].slot[0].empty() && m.profiles[1].loadouts[0].slot[1] == "weapon_tmp", "P15bn.1 profile: the second profile is fixed too" );
		Check( RelocateMisplacedAll( m ) == 0, "P15bn.1 profile: a second pass moves nothing" );
		Store empty;
		Check( RelocateMisplacedAll( empty ) == 0, "P15bn.1 profile: an empty store moves nothing" );
	}

	// ClearSlot never empties the Melee slot
	Check( !ClearSlot( s, 0, Slot::Melee ) && s.profiles[0].loadouts[0].slot[2] == "weapon_knife" && ClearSlot( s, 0, Slot::Primary ), "P15as.3 profile: ClearSlot( Melee ) is false and changes nothing" );
	Slot placed = Slot::Primary;
	Check( PlaceWeapon( s, 1, "weapon_knife", &placed ) == PlaceResult::Placed && placed == Slot::Melee && s.profiles[0].loadouts[1].slot[2] == "weapon_knife", "P15as.3 profile: PlaceWeapon( knife ) places it in Melee" );

	// the round trip keeps it, and a save writes weapon_knife
	Store back;
	const std::string text = ToJson( o );
	ParseJson( text.c_str(), back );
	Check( text.find( "\"melee\": \"weapon_knife\"" ) != std::string::npos && back.profiles[0].loadouts[0].slot[2] == "weapon_knife" && ParseJson( text.c_str(), back ).filledMelee == 0, "P15as.3 profile: ToJson writes weapon_knife and reads it back (nothing left to fill)" );
}

void TestPickInHand( void )
{
	// weights: primary 25, secondary 5, melee 4, explosive 2, flash 2 (the HL auto-switch weights)
	int w[kSlotCount] = { 25, 5, 4, 2, 2, -1 };	// P15bv.2: the Armor slot is never put in hand (-1)
	Check( PickInHand( w ) == 0, "P15as.3 pick: a full loadout puts the primary in hand" );
	w[0] = -1;
	Check( PickInHand( w ) == 1, "P15as.3 pick: no primary -> the secondary" );
	w[1] = -1;
	Check( PickInHand( w ) == 2, "P15as.3 pick: only the knife and grenades -> the knife (a grenade is never put in hand over it)" );
	w[2] = -1;
	Check( PickInHand( w ) == 3, "P15as.3 pick: only grenades -> the explosive (a tie goes to the lower slot)" );
	w[3] = -1;
	Check( PickInHand( w ) == 4, "P15as.3 pick: only the flashbang" );
	w[4] = -1;
	Check( PickInHand( w ) == -1, "P15as.3 pick: nothing given -> -1" );
	const int alt[kSlotCount] = { -1, 5, 8, -1, -1, -1 };
	Check( PickInHand( alt ) == 2, "P15as.3 pick: a melee weight of 8 would beat the secondary (the O2 alternative is one constant)" );
	const int tie[kSlotCount] = { -1, 4, 4, -1, -1, -1 };
	Check( PickInHand( tie ) == 1, "P15as.3 pick: equal weights -> the lower slot" );
}

void TestMapRule( void )
{
	using namespace tf_map_loadout;
	const char *melee[] = { "fy_dust_c11", "FY_x", "Fy_X", "aim_map", "Aim_map", "AIM_AWP", "fy_", "maps/fy_x.bsp", "maps\\aim_x.bsp", "fy_x.BSP" };
	for( const char *m : melee )
	{
		char name[96];
		snprintf( name, sizeof( name ), "P15as.5 RuleForMap: %s -> melee-only", m );
		Check( RuleForMap( m ) == MapRule::MeleeOnly, name );
	}
	const char *full[] = { "de_dust2_cz", "cs_office", "dust", "fy", "aim", "fyx_map", "aimx", "de_fy_x", "x_aim_y", "afy_x", "c:/game/maps/de_x.bsp", "", "maps/", "fy" };
	for( const char *m : full )
	{
		char name[96];
		snprintf( name, sizeof( name ), "P15as.5 RuleForMap: '%s' -> full loadout", m );
		Check( RuleForMap( m ) == MapRule::FullLoadout, name );
	}
	Check( RuleForMap( nullptr ) == MapRule::FullLoadout, "P15as.5 RuleForMap: nullptr -> full loadout" );

	Check( Override( MapRule::MeleeOnly, -1 ) == MapRule::MeleeOnly && Override( MapRule::FullLoadout, -1 ) == MapRule::FullLoadout, "P15as.5 Override: -1 keeps the name's rule" );
	Check( Override( MapRule::MeleeOnly, 2 ) == MapRule::MeleeOnly && Override( MapRule::FullLoadout, -5 ) == MapRule::FullLoadout, "P15as.5 Override: 2 and -5 keep the name's rule" );
	Check( Override( MapRule::MeleeOnly, 0 ) == MapRule::FullLoadout && Override( MapRule::FullLoadout, 0 ) == MapRule::FullLoadout, "P15as.5 Override: 0 -> full loadout" );
	Check( Override( MapRule::FullLoadout, 1 ) == MapRule::MeleeOnly && Override( MapRule::MeleeOnly, 1 ) == MapRule::MeleeOnly, "P15as.5 Override: 1 -> melee only" );

	bool onlyMelee = true, allFull = true;
	for( int s = 0; s < kSlotCount; s++ )
	{
		if( SlotGiven( MapRule::MeleeOnly, (Slot)s ) != ( (Slot)s == Slot::Melee || (Slot)s == Slot::Armor ))	// P15bv.2: the armour is given on every map
			onlyMelee = false;
		if( !SlotGiven( MapRule::FullLoadout, (Slot)s ))
			allFull = false;
	}
	Check( onlyMelee, "P15as.5 SlotGiven: melee-only gives only the melee slot" );
	Check( allFull, "P15as.5 SlotGiven: full loadout gives every slot" );

	Loadout l = {};
	l.slot[(int)Slot::Primary] = FindByClassname( "weapon_ak47" );
	l.slot[(int)Slot::Secondary] = FindByClassname( "weapon_glock18" );
	l.slot[(int)Slot::Melee] = FindByClassname( "weapon_knife" );
	l.slot[(int)Slot::Explosive] = FindByClassname( "weapon_m61" );
	l.slot[(int)Slot::Flash] = FindByClassname( "weapon_flashbang" );
	Loadout fullCopy = l;
	Apply( MapRule::FullLoadout, fullCopy );
	bool same = true;
	for( int s = 0; s < kSlotCount; s++ )
		if( fullCopy.slot[s] != l.slot[s] )
			same = false;
	Check( same, "P15as.5 Apply: full loadout leaves the loadout as it is" );
	Apply( MapRule::MeleeOnly, l );
	bool kept = l.slot[(int)Slot::Melee] && !strcmp( l.slot[(int)Slot::Melee]->classname, "weapon_knife" );
	for( int s = 0; s < kSlotCount; s++ )
		if( s != (int)Slot::Melee && l.slot[s] )
			kept = false;
	Check( kept, "P15as.5 Apply: melee-only keeps only the knife of a full loadout" );
	Loadout empty = {};
	Apply( MapRule::MeleeOnly, empty );
	bool stillEmpty = true;
	for( int s = 0; s < kSlotCount; s++ )
		if( empty.slot[s] )
			stillEmpty = false;
	Check( stillEmpty, "P15as.5 Apply: an empty loadout stays empty (the server fills the knife before)" );

	Check( BotItemGiven( MapRule::MeleeOnly, true ) && !BotItemGiven( MapRule::MeleeOnly, false ), "P15as.5 BotItemGiven: melee-only gives the knife and not the USP" );
	Check( BotItemGiven( MapRule::FullLoadout, true ) && BotItemGiven( MapRule::FullLoadout, false ), "P15as.5 BotItemGiven: full loadout gives both" );
	Check( !strcmp( RuleName( MapRule::FullLoadout ), "full" ) && !strcmp( RuleName( MapRule::MeleeOnly ), "melee-only" ) && !strcmp( RuleName( (MapRule)9 ), "" ), "P15as.5 RuleName: both rules and out of range" );
}

// ---- P15bv.2: the Armor slot (Kevlar, Kevlar + Helmet) ----

void TestLoadoutArmorCatalogue( void )
{
	const Choice *k = FindByClassname( "item_kevlar" ), *a = FindByClassname( "item_assaultsuit" );
	int armour = 0;
	bool filterOk = true;
	for( int i = 0; i < Count(); i++ )
	{
		armour += At( i ).slot == Slot::Armor ? 1 : 0;
		filterOk = filterOk && MatchesFilter( At( i ), Filter::Equipment ) == ( At( i ).slot == Slot::Armor ) && MatchesFilter( At( i ), Filter::All );
	}
	Check( armour == 2 && k && a && !strcmp( k->token, "kevlar" ) && !strcmp( k->displayName, "Kevlar" ) && k->slot == Slot::Armor
		&& !strcmp( a->token, "assaultsuit" ) && !strcmp( a->displayName, "Kevlar + Helmet" ) && a->slot == Slot::Armor, "P15bv.2 catalogue: two Armor rows, item_kevlar and item_assaultsuit" );
	Check( !tf_weapon_registry::FindByClassname( "item_kevlar" ) && !tf_weapon_registry::FindByClassname( "item_assaultsuit" ), "P15bv.2 catalogue: the armour items are not weapons (not in the registry)" );
	Check( IsArmorChoice( "item_kevlar" ) && IsArmorChoice( "item_assaultsuit" ) && !IsArmorChoice( "weapon_ak47" ) && !IsArmorChoice( nullptr ) && !IsArmorChoice( "" ), "P15bv.2 catalogue: IsArmorChoice" );
	Check( ArmorKindOfClassname( "item_kevlar" ) == ArmorKind::Kevlar && ArmorKindOfClassname( "item_assaultsuit" ) == ArmorKind::KevlarHelmet && ArmorKindOfClassname( "weapon_ak47" ) == ArmorKind::None && ArmorKindOfClassname( nullptr ) == ArmorKind::None, "P15bv.2 catalogue: ArmorKindOfClassname" );
	Check( !strcmp( ArmorKindName( ArmorKind::None ), "none" ) && !strcmp( ArmorKindName( ArmorKind::Kevlar ), "kevlar" ) && !strcmp( ArmorKindName( ArmorKind::KevlarHelmet ), "kevlar-helmet" ) && !strcmp( ArmorKindName( (ArmorKind)9 ), "" ), "P15bv.2 catalogue: ArmorKindName" );
	Loadout l = {};
	Check( ArmorOf( l ) == ArmorKind::None, "P15bv.2 catalogue: an empty Armor slot is None" );
	l.slot[(int)Slot::Armor] = k;
	const bool kev = ArmorOf( l ) == ArmorKind::Kevlar;
	l.slot[(int)Slot::Armor] = a;
	Check( kev && ArmorOf( l ) == ArmorKind::KevlarHelmet && kSpawnArmour == 100, "P15bv.2 catalogue: ArmorOf and the spawn armour 100" );
	Check( filterOk && !strcmp( FilterLabel( Filter::Equipment ), "Equipment" ) && kFilterCount == 6, "P15bv.2 filter: Equipment matches exactly the two Armor rows, All matches everything" );
	Check( !strcmp( SlotName( Slot::Armor ), "armor" ) && !strcmp( SlotLabel( Slot::Armor ), "Armor" ) && kSlotCount == 6, "P15bv.2 catalogue: the Armor slot name and label" );
}

void TestLoadoutArmorWire( void )
{
	Parsed p = ParseWire( "2,ak47,hkusp,knife,m61,flashbang,kevlar", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && ArmorOf( p.loadout ) == ArmorKind::Kevlar && !strcmp( Cls( p, Slot::Primary ), "weapon_ak47" ), "P15bv.2 wire: v2 with kevlar" );
	p = ParseWire( "2,,,knife,,,assaultsuit", Known );
	Check( p.malformed == Malformed::None && ArmorOf( p.loadout ) == ArmorKind::KevlarHelmet, "P15bv.2 wire: v2 with assaultsuit" );
	p = ParseWire( "2,,,knife,,,", Known );
	Check( p.malformed == Malformed::None && ArmorOf( p.loadout ) == ArmorKind::None, "P15bv.2 wire: v2 with an empty armour field" );
	p = ParseWire( "1,ak47,hkusp,knife,m61,flashbang", Known );
	Check( p.malformed == Malformed::None && ArmorOf( p.loadout ) == ArmorKind::None && p.loadout.slot[0], "P15bv.2 wire: a v1 wire (6 fields) still parses, no armour" );
	Check( ParseWire( "2,ak47,hkusp,knife,m61,flashbang", Known ).malformed == Malformed::Fields && ParseWire( "1,ak47,hkusp,knife,m61,flashbang,kevlar", Known ).malformed == Malformed::Fields, "P15bv.2 wire: v2 with 6 fields and v1 with 7 fields are Fields" );
	Check( ParseWire( "2,,,,,,,", Known ).malformed == Malformed::Fields, "P15bv.2 wire: 8 fields are Fields" );
	Check( ParseWire( "7,,,,,,", Known ).malformed == Malformed::Version && ParseWire( "0,,,,,", Known ).malformed == Malformed::Version, "P15bv.2 wire: version 7 and 0 are Version (P15cu.7: 5 is the pack wire; P15db.1: 6 is the attachment wire)" );	// P15db.1 (V-TEST): was version 6
	p = ParseWire( "2,,,knife,,,ak47", Known );
	Check( HasReject( p, Slot::Armor, Reject::WrongSlot ) && ArmorOf( p.loadout ) == ArmorKind::None, "P15bv.2 wire: a weapon in the armour field is WrongSlot" );
	p = ParseWire( "2,,,knife,,,xyz", Known );
	Check( HasReject( p, Slot::Armor, Reject::Unknown ), "P15bv.2 wire: an unknown token in the armour field is Unknown" );
	p = ParseWire( "2,,,knife,,,c4", Known );
	Check( HasReject( p, Slot::Armor, Reject::Unknown ) && !HasReject( p, Slot::Armor, Reject::NotChoosable ), "P15bv.2 wire: a registry weapon that is not choosable is never NotChoosable in the armour field" );
	p = ParseWire( "2,kevlar,,knife,,,", Known );
	Check( HasReject( p, Slot::Primary, Reject::WrongSlot ), "P15bv.2 wire: kevlar in the primary field is WrongSlot" );
	for( int i = 0; i < 2; i++ )
	{
		Loadout l = {};
		l.slot[(int)Slot::Armor] = FindByToken( i ? "assaultsuit" : "kevlar" );
		char buf[kMaxWireLength + 1];
		const int n = BuildWire( l, buf, sizeof( buf ));
		const Parsed r = ParseWire( buf, Known );
		Check( n > 0 && buf[0] == '3' && r.malformed == Malformed::None && ArmorOf( r.loadout ) == ( i ? ArmorKind::KevlarHelmet : ArmorKind::Kevlar ), i ? "P15bv.2 wire: BuildWire round trip with Kevlar + Helmet" : "P15bv.2 wire: BuildWire round trip with Kevlar" );
	}
	Loadout big = {};
	big.slot[0] = FindByToken( "ballisticshield" ); big.slot[1] = FindByToken( "coltpython" ); big.slot[2] = FindByToken( "knife" ); big.slot[3] = FindByToken( "m61" ); big.slot[4] = FindByToken( "flashbang" ); big.slot[5] = FindByToken( "assaultsuit" );
	char longest[kMaxWireLength + 1];
	const int n = BuildWire( big, longest, sizeof( longest ));
	Check( n == 64 && n <= kMaxWireLength && !strcmp( longest, "3,ballisticshield,coltpython,knife,m61,flashbang,assaultsuit,1,1" ), "P15bv.2 wire: the longest wire is 64 characters with the P15bv.4 counts (limit 79)" );
	Check( WireFieldCount( 1 ) == 6 && WireFieldCount( 2 ) == 7 && WireFieldCount( 0 ) == 0 && WireFieldCount( 3 ) == 9 && WireFieldCount( 4 ) == 11 && WireFieldCount( 5 ) == 10 && WireFieldCount( 6 ) == 11 && WireFieldCount( 7 ) == 0 && kWireVersion == 6 && kBaseWireVersion == 3 && kMinWireVersion == 1, "P15bv.2 wire: WireFieldCount (P15cu.7: version 5 has 10 fields; P15db.1: version 6 has 11)" );	// P15db.1 (V-TEST)
}

void TestLoadoutArmorProfile( void )
{
	using namespace tf_loadout_profile;
	Store s;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_ak47\",\"armor\":\"item_assaultsuit\"},{},{}]}]}", s );
	Check( s.profiles.size() == 1 && s.profiles[0].loadouts[0].slot[(int)Slot::Armor] == "item_assaultsuit" && WireForSelected( s ) == "3,ak47,,knife,,,assaultsuit,,", "P15bv.2 profile: the armor key is read and sent (WireForSelected ends with assaultsuit)" );
	Store back;
	ParseJson( ToJson( s ).c_str(), back );
	Check( back.profiles.size() == 1 && back.profiles[0].loadouts[0].slot[(int)Slot::Armor] == "item_assaultsuit" && ToJson( s ).find( "\"armor\"" ) != std::string::npos, "P15bv.2 profile: the armor key round trips through ToJson" );
	Store old;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"B\",\"loadouts\":[{\"primary\":\"weapon_ak47\"},{},{}]}]}", old );
	Check( old.profiles.size() == 1 && old.profiles[0].loadouts[0].slot[(int)Slot::Armor].empty() && WireForSelected( old ) == "3,ak47,,knife,,,,,", "P15bv.2 profile: a file without the armor key means no armour" );
	Slot placed = Slot::Primary;
	Check( PlaceWeapon( s, 0, "item_kevlar", &placed ) == PlaceResult::Placed && placed == Slot::Armor && s.profiles[0].loadouts[0].slot[(int)Slot::Armor] == "item_kevlar", "P15bv.2 profile: clicking Kevlar fills the Armor slot" );
	PlaceWeapon( s, 0, "item_assaultsuit", &placed );
	int armourSlots = 0;
	for( int i = 0; i < kSlotCount; i++ )
		armourSlots += ( s.profiles[0].loadouts[0].slot[i] == "item_kevlar" || s.profiles[0].loadouts[0].slot[i] == "item_assaultsuit" ) ? 1 : 0;
	Check( armourSlots == 1 && s.profiles[0].loadouts[0].slot[(int)Slot::Armor] == "item_assaultsuit", "P15bv.2 profile: Kevlar then Kevlar + Helmet leaves only the helmet (one of them, never both)" );
	Check( LoadoutMarks( s.profiles[0], "item_assaultsuit" ) == 1u && LoadoutMarks( s.profiles[0], "item_kevlar" ) == 0u, "P15bv.2 profile: the loadout mark of an armour item" );
	Check( ClearSlot( s, 0, Slot::Armor ) && s.profiles[0].loadouts[0].slot[(int)Slot::Armor].empty() && WireForSelected( s ) == "3,ak47,,knife,,,,,", "P15bv.2 profile: Remove empties the Armor slot" );
	Store mis;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"C\",\"loadouts\":[{\"primary\":\"item_kevlar\"},{},{}]}]}", mis );
	RelocateMisplacedAll( mis );
	Check( mis.profiles[0].loadouts[0].slot[(int)Slot::Armor] == "item_kevlar" && mis.profiles[0].loadouts[0].slot[0].empty(), "P15bv.2 profile: an armour item stored in a weapon slot moves to the Armor slot" );
}

void TestLoadoutArmorMapRule( void )
{
	using namespace tf_map_loadout;
	Loadout l = {};
	l.slot[(int)Slot::Primary] = FindByToken( "ak47" );
	l.slot[(int)Slot::Melee] = FindByToken( "knife" );
	l.slot[(int)Slot::Armor] = FindByToken( "kevlar" );
	Check( SlotGiven( MapRule::MeleeOnly, Slot::Armor ) && SlotGiven( MapRule::FullLoadout, Slot::Armor ), "P15bv.2 map rule: the armour is given on every map" );
	Apply( MapRule::MeleeOnly, l );
	Check( !l.slot[(int)Slot::Primary] && l.slot[(int)Slot::Melee] && ArmorOf( l ) == ArmorKind::Kevlar, "P15bv.2 map rule: a melee-only map keeps the knife and the armour, drops the rest" );
}

// ---- P15bv.4: the grenade count of a loadout (1 to 5) and wire v3 ----

void TestLoadoutGrenadeCountWire( void )
{
	Parsed p = ParseWire( "3,,,knife,m61,flashbang,,3,5", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.count[(int)Slot::Explosive] == 3 && p.loadout.count[(int)Slot::Flash] == 5, "P15bv.4 wire: v3 counts 3 and 5" );
	p = ParseWire( "3,ak47,hkusp,knife,m61,flashbang,kevlar,1,1", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.count[3] == 1 && p.loadout.count[4] == 1 && p.loadout.count[0] == 1 && p.loadout.count[5] == 1 && p.loadout.count[2] == 1, "P15bv.4 wire: counts 1 and 1; a filled weapon or armour slot counts 1" );
	p = ParseWire( "3,,,knife,m61,,,5,", Known );
	Check( p.malformed == Malformed::None && p.loadout.count[3] == 5 && !p.loadout.slot[4] && p.loadout.count[4] == 0, "P15bv.4 wire: an empty flash slot has an empty count and count 0" );
	const char *bad[] = { "0", "6", "10", "03", "-1", "+2", "x", "", "55", "1a" };
	bool allBad = true, otherKept = true;
	for( const char *b : bad )
	{
		char w[80];
		snprintf( w, sizeof( w ), "3,,,knife,m61,flashbang,,%s,2", b );
		p = ParseWire( w, Known );
		allBad = allBad && p.malformed == Malformed::None && HasReject( p, Slot::Explosive, Reject::BadCount ) && !p.loadout.slot[3] && p.loadout.count[3] == 0 && p.rejectCount == 1;
		otherKept = otherKept && p.loadout.slot[4] && p.loadout.count[4] == 2;
	}
	Check( allBad, "P15bv.4 wire: a count of 0, 6, 10, 03, -1, +2, x, empty, 55 or 1a is a BadCount reject and the slot is emptied" );
	Check( otherKept, "P15bv.4 wire: a bad count empties only its own slot" );
	p = ParseWire( "3,,,knife,,,,2,", Known );
	Check( HasReject( p, Slot::Explosive, Reject::BadCount ) && p.rejectCount == 1, "P15bv.4 wire: a count with no grenade in the slot is BadCount" );
	p = ParseWire( "3,,,knife,zzz,,,2,", Known );
	Check( HasReject( p, Slot::Explosive, Reject::Unknown ) && !HasReject( p, Slot::Explosive, Reject::BadCount ) && p.rejectCount == 1, "P15bv.4 wire: an unknown grenade token keeps its own reject (one per slot)" );
	p = ParseWire( "2,,,knife,m61,flashbang,", Known );
	Check( p.malformed == Malformed::None && p.loadout.count[3] == 1 && p.loadout.count[4] == 1, "P15bv.4 wire: a v2 wire means 1 grenade of each type (Q-OLDCOUNT)" );
	p = ParseWire( "1,,,knife,m61,flashbang", Known );
	Check( p.malformed == Malformed::None && p.loadout.count[3] == 1 && p.loadout.count[4] == 1, "P15bv.4 wire: a v1 wire means 1 grenade of each type" );
	Check( ParseWire( "3,,,knife,m61,flashbang,,1", Known ).malformed == Malformed::Fields && ParseWire( "3,,,knife,m61,flashbang,,1,1,1", Known ).malformed == Malformed::Fields, "P15bv.4 wire: v3 with 8 or 10 fields is Fields" );
	Check( WireFieldCount( 3 ) == 9 && kMaxGrenadeCount == 5 && kDefaultGrenadeCount == 1 && IsGrenadeSlot( Slot::Explosive ) && IsGrenadeSlot( Slot::Flash ) && !IsGrenadeSlot( Slot::Primary ) && !IsGrenadeSlot( Slot::Armor ), "P15bv.4 wire: field count 9, the count limits, IsGrenadeSlot" );
	Check( kMaxGrenadeCount == tf_grenade::kMaxPerSlot && tf_ammo::ByName( "m61" )->maxCarry == kMaxGrenadeCount && tf_ammo::ByName( "flashbang" )->maxCarry == kMaxGrenadeCount, "P15bv.4: the loadout count limit equals the grenade carry cap (5)" );
	Check( !strcmp( RejectName( Reject::BadCount ), "bad-count" ), "P15bv.4 wire: RejectName( BadCount )" );
	bool round = true;
	for( int a = 1; a <= kMaxGrenadeCount; a++ )
		for( int b = 1; b <= kMaxGrenadeCount; b++ )
		{
			Loadout l = {};
			l.slot[3] = FindByToken( "m61" ); l.slot[4] = FindByToken( "flashbang" ); l.count[3] = a; l.count[4] = b;
			char buf[kMaxWireLength + 1];
			const int n = BuildWire( l, buf, sizeof( buf ));
			const Parsed r = ParseWire( buf, Known );
			round = round && n > 0 && r.malformed == Malformed::None && r.rejectCount == 0 && r.loadout.count[3] == a && r.loadout.count[4] == b;
		}
	Check( round, "P15bv.4 wire: BuildWire then ParseWire keeps every pair of counts 1 to 5" );
	Loadout z = {};
	z.slot[3] = FindByToken( "m61" );	// a hand-built grenade slot with no count: written as 1
	char zb[kMaxWireLength + 1];
	BuildWire( z, zb, sizeof( zb ));
	Check( !strcmp( zb, "3,,,,m61,,,1," ), "P15bv.4 wire: a grenade slot with count 0 is written as 1, an empty flash slot as an empty field" );
	Loadout big = {};
	big.slot[0] = FindByToken( "ballisticshield" ); big.slot[1] = FindByToken( "coltpython" ); big.slot[2] = FindByToken( "knife" ); big.slot[3] = FindByToken( "m61" ); big.slot[4] = FindByToken( "flashbang" ); big.slot[5] = FindByToken( "assaultsuit" );
	big.count[3] = big.count[4] = 5;
	char lb[kMaxWireLength + 1];
	const int n = BuildWire( big, lb, sizeof( lb ));
	Check( n == 64 && !strcmp( lb, "3,ballisticshield,coltpython,knife,m61,flashbang,assaultsuit,5,5" ) && strlen( kUserInfoKey ) + 1 + n < 128, "P15bv.4 wire: the longest v3 wire is 64 characters (limit 79; key + value under 128)" );
}

void TestLoadoutGrenadeCountProfile( void )
{
	using namespace tf_loadout_profile;
	Store s;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"G\",\"loadouts\":[{\"explosive\":\"weapon_m61\",\"flash\":\"weapon_flashbang\",\"explosiveCount\":3,\"flashCount\":2},"
		"{\"explosive\":\"weapon_m61\",\"flash\":\"weapon_flashbang\"},{\"explosive\":\"weapon_m61\",\"explosiveCount\":12,\"flash\":\"weapon_flashbang\",\"flashCount\":-4}]}]}", s );
	const Profile &p = s.profiles[0];
	Check( p.loadouts[0].count[3] == 3 && p.loadouts[0].count[4] == 2 && p.loadouts[1].count[3] == 1 && p.loadouts[1].count[4] == 1, "P15bv.4 profile: counts are read, a missing count key means 1 (Q-OLDCOUNT)" );
	Check( p.loadouts[2].count[3] == 12 && p.loadouts[2].count[4] == 1, "P15bv.4 profile: a hand-edited 12 is kept (the server refuses it), a negative one becomes 1" );
	Check( WireForSelected( s ) == "3,,,knife,m61,flashbang,,3,2", "P15bv.4 profile: the wire of the selected loadout carries the counts" );
	SelectLoadout( s, 2 );
	Check( WireForSelected( s ) == "3,,,knife,m61,flashbang,,12,1", "P15bv.4 profile: a stored 12 is sent as 12 (the server answers BadCount)" );
	SelectLoadout( s, 0 );
	Store back;
	ParseJson( ToJson( s ).c_str(), back );
	Check( back.profiles[0].loadouts[0].count[3] == 3 && back.profiles[0].loadouts[0].count[4] == 2 && ToJson( s ).find( "explosiveCount" ) != std::string::npos, "P15bv.4 profile: ToJson then ParseJson keeps the counts" );
	Store e;
	CreateProfile( e, "E" );
	Check( ToJson( e ).find( "explosiveCount" ) == std::string::npos && ToJson( e ).find( "flashCount" ) == std::string::npos, "P15bv.4 profile: no count key is written for an empty grenade slot" );
	Slot placed = Slot::Primary;
	Store noProfile;
	Check( PlaceWeapon( e, 0, "weapon_m61", &placed ) == PlaceResult::Placed && e.profiles[0].loadouts[0].count[3] == 1, "P15bv.4 profile: a new grenade counts 1" );
	Check( SetGrenadeCount( e, 0, Slot::Explosive, 4 ) == CountResult::Set && e.profiles[0].loadouts[0].count[3] == 4, "P15bv.4 profile: SetGrenadeCount 4" );
	PlaceWeapon( e, 0, "weapon_m61", &placed );
	Check( e.profiles[0].loadouts[0].count[3] == 4, "P15bv.4 profile: placing the same grenade again keeps the count" );
	Check( SetGrenadeCount( e, 0, Slot::Explosive, 0 ) == CountResult::OutOfRange && SetGrenadeCount( e, 0, Slot::Explosive, 6 ) == CountResult::OutOfRange && SetGrenadeCount( e, 0, Slot::Explosive, 5 ) == CountResult::Set, "P15bv.4 profile: SetGrenadeCount 0 and 6 are OutOfRange, 5 is Set" );
	Check( SetGrenadeCount( e, 0, Slot::Flash, 2 ) == CountResult::Empty && SetGrenadeCount( e, 0, Slot::Primary, 2 ) == CountResult::NotGrenadeSlot && SetGrenadeCount( noProfile, 0, Slot::Explosive, 2 ) == CountResult::NoProfile, "P15bv.4 profile: Empty, NotGrenadeSlot, NoProfile" );
	Check( StepGrenadeCount( e, 0, Slot::Explosive, 1 ) == CountResult::OutOfRange && e.profiles[0].loadouts[0].count[3] == 5, "P15bv.4 profile: StepGrenadeCount stops at 5" );
	SetGrenadeCount( e, 0, Slot::Explosive, 1 );
	Check( StepGrenadeCount( e, 0, Slot::Explosive, -1 ) == CountResult::OutOfRange && e.profiles[0].loadouts[0].count[3] == 1 && StepGrenadeCount( e, 0, Slot::Explosive, 1 ) == CountResult::Set && e.profiles[0].loadouts[0].count[3] == 2, "P15bv.4 profile: StepGrenadeCount stops at 1 and steps by 1" );
	PlaceWeapon( e, 0, "weapon_flashbang", &placed );
	SetGrenadeCount( e, 0, Slot::Flash, 3 );
	Check( WireForSelected( e ) == "3,,,knife,m61,flashbang,,2,3", "P15bv.4 profile: WireForSelected ends ,2,3" );
	Check( ClearSlot( e, 0, Slot::Flash ) && e.profiles[0].loadouts[0].count[4] == 0 && WireForSelected( e ) == "3,,,knife,m61,,,2,", "P15bv.4 profile: Remove empties the slot and zeroes the count" );
	PlaceWeapon( e, 0, "weapon_flashbang", &placed );
	Check( e.profiles[0].loadouts[0].count[4] == 1, "P15bv.4 profile: a grenade placed again after Remove counts 1" );
}

// ---- P15bv.5: the point budget ----

void TestLoadoutCosts( void )
{
	// the human's table (2026-12-16)
	const struct { const char *token; int cost; } table[] = {
		{ "ak47", 5 }, { "ar10", 6 }, { "aug", 5 }, { "awp", 6 }, { "ballisticshield", 4 }, { "dragunov", 5 }, { "famasg2", 4 }, { "galil", 4 }, { "m3", 4 }, { "m4a1", 4 },
		{ "mac10", 2 }, { "mp5navy", 3 }, { "mp7", 3 }, { "p90", 3 }, { "scout", 5 }, { "sg552", 4 }, { "ump45", 3 }, { "xm1014", 5 },
		{ "hkusp", 2 }, { "coltpython", 5 }, { "glock18", 2 }, { "deagle", 4 }, { "fiveseven", 3 }, { "elite", 2 }, { "tmp", 5 }, { "serbu", 5 }, { "p228", 2 },
		{ "knife", 0 }, { "m61", 2 }, { "flashbang", 2 }, { "kevlar", 2 }, { "assaultsuit", 3 } };
	bool all = true;
	for( const auto &t : table )
	{
		const Choice *c = FindByToken( t.token );
		all = all && c && c->cost == t.cost;
		if( !c || c->cost != t.cost )
			gEngfuncs.Con_Printf( "  cost mismatch: %s\n", t.token );
	}
	Check( all && (int)( sizeof( table ) / sizeof( table[0] )) == Count(), "P15bv.5 costs: every catalogue row has the cost the human named (32 rows)" );
	bool nonNeg = true;
	for( int i = 0; i < Count(); i++ )
		nonNeg = nonNeg && At( i ).cost >= 0;
	Check( nonNeg && FindByToken( "knife" )->cost == 0 && kBudget == 10 && kLowPointsLeft == 2, "P15bv.5 costs: no negative cost, the knife is free, the budget is 10, the bar turns red at 2 left" );
}

void TestLoadoutCostSum( void )
{
	Loadout l = {};
	l.slot[0] = FindByToken( "ak47" ); l.slot[1] = FindByToken( "hkusp" ); l.slot[2] = FindByToken( "knife" ); l.slot[3] = FindByToken( "m61" ); l.count[3] = 1;
	Check( LoadoutCost( l ) == 9, "P15bv.5 cost: AK-47 + HK USP + knife + M61 x1 = 9" );
	l.slot[4] = FindByToken( "flashbang" ); l.count[4] = 1;
	Check( LoadoutCost( l ) == 11, "P15bv.5 cost: + Flashbang x1 = 11" );
	Loadout g = {};
	g.slot[3] = FindByToken( "m61" ); g.count[3] = 5;
	Check( LoadoutCost( g ) == 10 && SlotCost( g, Slot::Explosive ) == 10, "P15bv.5 cost: M61 x5 = 10 (cost x count)" );
	g.count[3] = 0;
	Check( SlotCost( g, Slot::Explosive ) == 2, "P15bv.5 cost: a grenade slot with no count counts 1" );
	Loadout a = {};
	a.slot[0] = FindByToken( "awp" ); a.slot[1] = FindByToken( "deagle" );
	Check( LoadoutCost( a ) == 10, "P15bv.5 cost: AWP + Desert Eagle = 10" );
	Loadout none = {};
	Check( LoadoutCost( none ) == 0 && SlotCost( none, Slot::Primary ) == 0, "P15bv.5 cost: an empty loadout is 0" );
	Loadout k = {};
	k.slot[5] = FindByToken( "assaultsuit" );
	Check( LoadoutCost( k ) == 3 && SlotCost( k, Slot::Armor ) == 3, "P15bv.5 cost: Kevlar + Helmet is 3" );
}

void TestLoadoutValidate( void )
{
	Validity v = Validate( ParseWire( "3,ak47,hkusp,knife,m61,,,1,", Known ));
	Check( v.kind == ValidityKind::Valid && v.cost == 9, "P15bv.5 validate: 9 points is valid" );
	v = Validate( ParseWire( "3,awp,deagle,knife,,,,,", Known ));
	Check( v.kind == ValidityKind::Valid && v.cost == 10, "P15bv.5 validate: exactly 10 points is valid" );
	v = Validate( ParseWire( "3,awp,deagle,knife,m61,,,1,", Known ));
	Check( v.kind == ValidityKind::OverBudget && v.cost == 12, "P15bv.5 validate: 12 points is over budget (cost 12)" );
	Check( Validate( ParseWire( "", Known )).kind == ValidityKind::Valid && Validate( ParseWire( nullptr, Known )).kind == ValidityKind::Valid, "P15bv.5 validate: an empty wire (no profile) is valid" );
	Check( Validate( ParseWire( "3,ak47,,,,,,,", Known )).kind == ValidityKind::Valid, "P15bv.5 validate: a missing melee entry is valid" );
	char big[96];
	memset( big, 'a', 80 ); big[80] = 0;
	v = Validate( ParseWire( big, Known ));
	Check( v.kind == ValidityKind::Malformed && v.malformed == Malformed::TooLong, "P15bv.5 validate: a too-long wire is Malformed" );
	Check( Validate( ParseWire( "3,ak47,hkusp", Known )).malformed == Malformed::Fields && Validate( ParseWire( "9,,,,,", Known )).malformed == Malformed::Version, "P15bv.5 validate: wrong field count and version are Malformed" );
	v = Validate( ParseWire( "3,xyz,,,,,,,", Known ));
	Check( v.kind == ValidityKind::Rejected && v.reject == Reject::Unknown && v.slot == Slot::Primary && !strcmp( v.token, "xyz" ), "P15bv.5 validate: an unknown token is Rejected with its slot and token" );
	v = Validate( ParseWire( "3,hkusp,,,,,,,", Known ));
	Check( v.kind == ValidityKind::Rejected && v.reject == Reject::WrongSlot, "P15bv.5 validate: a wrong-slot item is Rejected" );
	v = Validate( ParseWire( "3,,,,,,c4,,", Known ));
	Check( v.kind == ValidityKind::Rejected, "P15bv.5 validate: a bad armour field is Rejected" );
	v = Validate( ParseWire( "3,,,knife,m61,,,9,", Known ));
	Check( v.kind == ValidityKind::Rejected && v.reject == Reject::BadCount && v.slot == Slot::Explosive, "P15bv.5 validate: a grenade count out of 1 to 5 is Rejected (bad count)" );
	v = Validate( ParseWire( "3,awp,deagle,knife,m61,,,9,", Known ));
	Check( v.kind == ValidityKind::Rejected, "P15bv.5 validate: a reject is reported before the budget (the order of the rule)" );
	v = Validate( ParseWire( "3,ballisticshield,,knife,,,,,", Known ));
	Check( v.kind == ValidityKind::Valid, "P15bv.5 validate: an item the as_ VIP rule bans is valid (the ban is about the map)" );
	char t[160];
	bool fit = true;
	const char *wires[] = { "3,awp,deagle,knife,m61,,,1,", big, "3,abcdefghijklmnop,,,,,,,", "3,,,knife,m61,,,9,", "3,hkusp,,,,,,,", "4,,,,,,,,,", "3,,,,,,c4,," };
	for( const char *w : wires )
	{
		const Validity vv = Validate( ParseWire( w, Known ));
		const int n = ValidityText( vv, t, sizeof( t ));
		fit = fit && n > 0 && n <= 80 && (int)strlen( t ) == n && ValidityKindName( vv.kind )[0];
	}
	Check( fit, "P15bv.5 validate: ValidityText gives a short one-line reason for each kind" );
	ValidityText( Validate( ParseWire( "3,awp,deagle,knife,m61,,,1,", Known )), t, sizeof( t ));
	Check( !strcmp( t, "Loadout over 10 points (12)" ), "P15bv.5 validate: the over-budget text names the points" );
	Check( ValidityText( Validate( ParseWire( "", Known )), t, sizeof( t )) == 0 && t[0] == 0 && ValidityText( Validate( ParseWire( "", Known )), nullptr, 0 ) == 0, "P15bv.5 validate: a valid loadout has no text" );
	Check( !strcmp( ValidityKindName( ValidityKind::Valid ), "valid" ) && !strcmp( ValidityKindName( ValidityKind::Malformed ), "malformed" ) && !strcmp( ValidityKindName( ValidityKind::Rejected ), "rejected" ) && !strcmp( ValidityKindName( ValidityKind::OverBudget ), "over-budget" ), "P15bv.5 validate: kind names" );
	// the longest reason the server prints at connect fits the 127 characters of the engine's reject reason
	ValidityText( Validate( ParseWire( "3,abcdefghijklmnop,,,,,,,", Known )), t, sizeof( t ));
	char r[256];
	snprintf( r, sizeof( r ), "Tactical Force: your loadout is not valid: %s. Fix it in Loadouts.", t );
	Check( strlen( r ) <= 127, "P15bv.5 validate: the connect refusal reason fits 127 characters, even with a 16-character token" );
}

void TestLoadoutTryPlace( void )
{
	using namespace tf_loadout_profile;
	Store s;
	CreateProfile( s, "T" );
	Slot placed = Slot::Primary;
	int after = 0;
	Check( TryPlace( s, 0, "weapon_awp", &placed, &after ) == PlaceResult::Placed && after == 6, "P15bv.5 TryPlace: the AWP (6) fits" );
	Check( TryPlace( s, 0, "weapon_deagle", &placed, &after ) == PlaceResult::Placed && after == 10, "P15bv.5 TryPlace: + Desert Eagle = 10 fits" );
	Check( TryPlace( s, 0, "weapon_m61", &placed, &after ) == PlaceResult::OverBudget && after == 12 && s.profiles[0].loadouts[0].slot[3].empty(), "P15bv.5 TryPlace: + M61 = 12 is refused, the store is unchanged, costAfter 12" );
	Check( TryPlace( s, 0, "weapon_mac10", &placed, &after ) == PlaceResult::Placed && after == 6, "P15bv.5 TryPlace: the MAC-10 (2) replacing the AWP (6) frees points" );
	Check( TryPlace( s, 0, "weapon_ak47", &placed, &after ) == PlaceResult::Placed && after == 9 && s.profiles[0].loadouts[0].slot[0] == "weapon_ak47", "P15bv.5 TryPlace: the AK-47 (5) replacing the MAC-10 (2) beside the Desert Eagle (4) = 9 fits" );
	Check( TryPlace( s, 0, "weapon_awp", &placed, &after ) == PlaceResult::Placed && after == 10, "P15bv.5 TryPlace: the AWP (6) replacing the AK-47 (5) beside the Desert Eagle (4) = 10 fits" );
	Check( TryPlace( s, 0, "weapon_nothere", &placed, &after ) == PlaceResult::NotChoosable, "P15bv.5 TryPlace: an item not in the catalogue is NotChoosable" );
	Store none;
	Check( TryPlace( none, 0, "weapon_awp", &placed, &after ) == PlaceResult::NoProfile, "P15bv.5 TryPlace: no profile" );
	Store g;
	CreateProfile( g, "G" );
	PlaceWeapon( g, 0, "weapon_awp", &placed );
	TryPlace( g, 0, "weapon_m61", &placed, &after );
	Check( g.profiles[0].loadouts[0].count[3] == 1 && StepGrenadeCount( g, 0, Slot::Explosive, 1 ) == CountResult::Set && StepGrenadeCount( g, 0, Slot::Explosive, 1 ) == CountResult::OverBudget && g.profiles[0].loadouts[0].count[3] == 2, "P15bv.5 StepGrenadeCount: AWP (6) + M61 x2 = 10, a third M61 is OverBudget" );
	Check( StepGrenadeCount( g, 0, Slot::Explosive, -1 ) == CountResult::Set && g.profiles[0].loadouts[0].count[3] == 1 && StepGrenadeCount( g, 0, Slot::Explosive, -1 ) == CountResult::OutOfRange, "P15bv.5 StepGrenadeCount: lowering always works, stops at 1" );
	Check( ClearSlot( g, 0, Slot::Primary ) && TryPlace( g, 0, "weapon_ak47", &placed, &after ) == PlaceResult::Placed, "P15bv.5 TryPlace: Remove frees points" );
	// an old profile over budget: a placement that does not raise the cost is not refused, one that raises it is
	Store old;
	ParseJson( "{" "\"format\":1,\"profiles\":[{\"name\":\"Old\",\"loadouts\":[{\"primary\":\"weapon_awp\",\"secondary\":\"weapon_deagle\",\"explosive\":\"weapon_m61\"},{},{}]}]}", old );
	Check( LoadoutCost( old.profiles[0].loadouts[0] ) == 12 && SlotCostOf( old.profiles[0].loadouts[0], Slot::Explosive ) == 2, "P15bv.5 profile cost: an old loadout of 12 points reads as 12 (M61 slot 2)" );
	Check( TryPlace( old, 0, "weapon_mac10", &placed, &after ) == PlaceResult::Placed && after == 8, "P15bv.5 TryPlace: swapping the AWP for the MAC-10 on an old over-budget loadout is allowed (it lowers the cost)" );
}

void TestLoadoutProfileValidity( void )
{
	using namespace tf_loadout_profile;
	Store s;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"V\",\"loadouts\":[{\"primary\":\"weapon_ak47\"},{\"primary\":\"weapon_awp\",\"secondary\":\"weapon_deagle\",\"explosive\":\"weapon_m61\",\"explosiveCount\":2},{}]}]}", s );
	ProfileCheck pc = ProfileValidity( s.profiles[0] );
	Check( pc.loadout == 1 && pc.validity.kind == ValidityKind::OverBudget && pc.validity.cost == 14, "P15bv.5 profile validity: loadout 2 at 14 points -> index 1, OverBudget 14 (any invalid loadout invalidates the profile)" );
	s.profiles[0].loadouts[1].slot[3].clear();
	s.profiles[0].loadouts[1].count[3] = 0;
	pc = ProfileValidity( s.profiles[0] );
	Check( pc.loadout == -1 && pc.validity.kind == ValidityKind::Valid, "P15bv.5 profile validity: all three loadouts valid -> -1" );
	s.profiles[0].loadouts[2].slot[3] = "weapon_m61";
	s.profiles[0].loadouts[2].count[3] = 12;
	pc = ProfileValidity( s.profiles[0] );
	Check( pc.loadout == 2 && pc.validity.kind == ValidityKind::Rejected && pc.validity.reject == Reject::BadCount, "P15bv.5 profile validity: a stored count 12 -> Rejected bad count in loadout 3" );
	s.profiles[0].loadouts[2].slot[3] = "weapon_from_a_newer_version";
	pc = ProfileValidity( s.profiles[0] );
	Check( pc.loadout == -1, "P15bv.5 profile validity: an unknown stored class is left out of the wire and does not invalidate" );
	Check( WireForLoadout( s.profiles[0], 0 ) == "3,ak47,,knife,,,,,", "P15bv.5 profile validity: WireForLoadout gives the wire of a loadout" );
	Check( WireForLoadout( s.profiles[0], 3 ).empty() && WireForLoadout( s.profiles[0], -1 ).empty(), "P15bv.5 profile validity: WireForLoadout out of range is empty" );
}

void TestLoadoutPointsBar( void )
{
	Check( BarFill( 10, 356 ) == 356 && BarFill( 5, 356 ) == 178 && BarFill( 0, 356 ) == 0 && BarFill( -2, 356 ) == 0 && BarFill( 12, 356 ) == 356 && BarFill( 5, 0 ) == 0, "P15bv.5 bar: the fill is full at 10 left, half at 5, empty at 0 and over budget" );
	Check( !BarIsLow( 10 ) && !BarIsLow( 3 ) && BarIsLow( 2 ) && BarIsLow( 1 ) && BarIsLow( 0 ) && BarIsLow( -1 ), "P15bv.5 bar: red at 2 left or fewer, over budget too, not at 3" );
}

// P15bw.1: a retired weapon (the Glock 17) still reads as its replacement (the Glock 18)
void TestLoadoutRetired( void )
{
	using namespace tf_loadout_profile;
	Check( ReplacementFor( "weapon_glock17" ) && !strcmp( ReplacementFor( "weapon_glock17" ), "weapon_glock18" ) && !ReplacementFor( "weapon_ak47" ) && !ReplacementFor( nullptr ),
		"P15bw.1 retired: weapon_glock17 -> weapon_glock18; a live weapon and nullptr -> nullptr" );
	bool inv = RetiredCount() >= 1;
	for( int i = 0; i < RetiredCount(); i++ )
	{
		const Retired &r = RetiredAt( i );
		inv = inv && FindByClassname( r.replacedBy ) && !FindByClassname( r.classname ) && !FindByToken( r.token ) && !tf_weapon_registry::Resolve( r.classname );
	}
	Check( inv, "P15bw.1 retired: every replacement is a catalogue row; no retired class or token is a catalogue row or a registry class" );

	Parsed p = ParseWire( "1,ak47,glock17,,m61,flashbang", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.slot[(int)Slot::Secondary] && !strcmp( p.loadout.slot[(int)Slot::Secondary]->classname, "weapon_glock18" ),
		"P15bw.1 retired: the wire token glock17 (an older client) is accepted as the Glock 18" );
	p = ParseWire( "1,glock17,,,,", Known );
	Check( p.rejectCount == 1 && p.rejects[0].why == Reject::WrongSlot, "P15bw.1 retired: glock17 in the Primary slot is still a wrong-slot reject (as the Glock 18 would be)" );

	Store s;
	LoadReport r = ParseJson( "{\"format\":1,\"selectedProfile\":\"P\",\"profiles\":[{\"name\":\"P\",\"selectedLoadout\":1,\"loadouts\":["
		"{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_glock17\",\"melee\":\"weapon_knife\",\"explosive\":\"\",\"flash\":\"\"},"
		"{\"primary\":\"weapon_glock17\",\"secondary\":\"\",\"melee\":\"weapon_knife\"}]}]}", s );
	Check( r.result == LoadResult::Ok && r.renamedSlots == 2 && r.movedSlots == 1 && s.profiles[0].loadouts[0].slot[1] == "weapon_glock18" && s.profiles[0].loadouts[1].slot[0].empty() && s.profiles[0].loadouts[1].slot[1] == "weapon_glock18",
		"P15bw.1 retired: a stored weapon_glock17 reads as weapon_glock18 (renamed 2), one in Primary is then moved to Secondary (moved 1)" );
	Check( WireForSelected( s ) == "3,ak47,glock18,knife,,,,,", "P15bw.1 retired: the wire of the renamed profile carries glock18" );
	Check( RenameRetiredAll( s ) == 0, "P15bw.1 retired: a second pass renames nothing" );
	s.profiles[0].loadouts[2].slot[1] = "weapon_foo";
	Check( RenameRetiredAll( s ) == 0 && s.profiles[0].loadouts[2].slot[1] == "weapon_foo", "P15bw.1 retired: an unknown name is kept and not counted" );
}

// P15ca.1: the AUG A1 is retired: its class and wire token read as the AUG A3 (weapon_aug), no alias of the class itself
void TestLoadoutRetiredAug( void )
{
	using namespace tf_loadout_profile;
	Check( ReplacementFor( "weapon_auga1" ) && !strcmp( ReplacementFor( "weapon_auga1" ), "weapon_aug" ) && !ReplacementFor( "weapon_aug" ),
		"P15ca.1 retired: weapon_auga1 -> weapon_aug; the live class is not retired" );
	Check( !tf_weapon_registry::Resolve( "weapon_auga1" ) && !tf_weapon_registry::Resolve( "aug-a1" ) && tf_weapon_registry::Resolve( "weapon_aug" ),
		"P15ca.1 retired: no alias of the old names, weapon_aug is the class" );
	Parsed p = ParseWire( "1,auga1,,,,", Known );
	Check( p.malformed == Malformed::None && p.rejectCount == 0 && p.loadout.slot[(int)Slot::Primary] && !strcmp( p.loadout.slot[(int)Slot::Primary]->classname, "weapon_aug" ),
		"P15ca.1 retired: the wire token auga1 (an older client) is accepted as the AUG A3" );
	Store s;
	LoadReport r = ParseJson( "{\"format\":1,\"selectedProfile\":\"P\",\"profiles\":[{\"name\":\"P\",\"selectedLoadout\":1,\"loadouts\":["
		"{\"primary\":\"weapon_auga1\",\"secondary\":\"weapon_hkusp\",\"melee\":\"weapon_knife\",\"explosive\":\"\",\"flash\":\"\"}]}]}", s );
	Check( r.result == LoadResult::Ok && r.renamedSlots == 1 && s.profiles[0].loadouts[0].slot[0] == "weapon_aug",
		"P15ca.1 retired: a stored weapon_auga1 reads as weapon_aug (renamed 1)" );
	Check( WireForSelected( s ).find( ",aug," ) != std::string::npos && WireForSelected( s ).find( "auga1" ) == std::string::npos, "P15ca.1 retired: the wire of the renamed profile carries aug" );
}

// ---- P15cr.2: the spare magazines at spawn ----

void TestMagazineTable( void )
{
	using namespace tf_magazines;
	Check( SpareAtSpawn( Kind::Rifle ) == 2 && SpareAtSpawn( Kind::Marksman ) == 2 && SpareAtSpawn( Kind::Sniper ) == 2 && SpareAtSpawn( Kind::Smg ) == 3
		&& SpareAtSpawn( Kind::Pistol ) == 5 && SpareAtSpawn( Kind::Shotgun ) == 3 && SpareAtSpawn( Kind::SecondaryShotgun ) == 5 && SpareAtSpawn( Kind::None ) == 0,
		"P15cr.2 magazines: spare at spawn rifle 2, marksman 2, sniper 2, SMG 3, pistol 5, shotgun 3, Serbu 5, none 0" );
	Check( RowCount() == 26, "P15cr.2 magazines: the table holds the 26 guns" );
	int kinds[(int)Kind::Count] = {};
	for( int i = 0; i < RowCount(); i++ )
		kinds[(int)RowAt( i ).kind]++;
	Check( kinds[(int)Kind::Rifle] == 5 && kinds[(int)Kind::Marksman] == 1 && kinds[(int)Kind::Sniper] == 4 && kinds[(int)Kind::Smg] == 6
		&& kinds[(int)Kind::Pistol] == 7 && kinds[(int)Kind::Shotgun] == 2 && kinds[(int)Kind::SecondaryShotgun] == 1 && kinds[(int)Kind::None] == 0,
		"P15cr.2 magazines: 5 rifles, 1 marksman, 4 snipers, 6 SMGs, 7 pistols, 2 shotguns, the Serbu" );
	Check( Find( "weapon_knife" ) == nullptr && Find( "weapon_m61" ) == nullptr && Find( "weapon_flashbang" ) == nullptr && Find( "weapon_ballisticshield" ) == nullptr
		&& Find( "weapon_c4" ) == nullptr && Find( "" ) == nullptr && Find( nullptr ) == nullptr && Find( "weapon_nothere" ) == nullptr,
		"P15cr.2 magazines: the knife, grenades, shield, C4, empty and unknown names are not in the table" );
	Check( SpareRounds( "weapon_ak47" ) == 60 && SpareRounds( "weapon_aug" ) == 60 && SpareRounds( "weapon_awp" ) == 20 && SpareRounds( "weapon_mp5navy" ) == 90
		&& SpareRounds( "weapon_tmp" ) == 90 && SpareRounds( "weapon_hkusp" ) == 60 && SpareRounds( "weapon_coltpython" ) == 30 && SpareRounds( "weapon_m3" ) == 24
		&& SpareRounds( "weapon_xm1014" ) == 21 && SpareRounds( "weapon_serbu" ) == 15 && SpareRounds( "weapon_p90" ) == 150 && SpareRounds( "weapon_knife" ) == 0 && SpareRounds( nullptr ) == 0,
		"P15cr.2 magazines: AK-47 60, AUG 60, AWP 20, MP5 90, TMP 90, USP 60, Python 30, M3 24, XM1014 21, Serbu 15, P90 150, the knife 0" );
	Check( SpareRounds( "weapon_hkusp" ) + SpareRounds( "weapon_ump45" ) == 135, "P15cr.2 magazines: USP + UMP-45 on .45 ACP bring 5 x 12 + 3 x 25 = 135" );
	Check( !strcmp( KindName( Kind::Smg ), "smg" ) && !strcmp( KindName( Kind::SecondaryShotgun ), "secondary-shotgun" ) && !strcmp( KindName( Kind::None ), "none" ) && !strcmp( KindName( Kind::Count ), "" ),
		"P15cr.2 magazines: the kind names" );
}

void TestMagazineTableCoversGuns( void )
{
	using WC = tf_weapon_registry::WeaponClass;
	bool covered = true, rowsAreGuns = true;
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const bool gun = e.weaponClass == WC::Pistol || e.weaponClass == WC::Shotgun || e.weaponClass == WC::Rifle || e.weaponClass == WC::MarksmanRifle
			|| e.weaponClass == WC::SniperRifle || e.weaponClass == WC::SubmachineGun;
		const bool has = tf_magazines::Find( e.classname ) != nullptr;
		if( gun && !has )
		{
			gEngfuncs.Con_Printf( "gun with no magazine row: %s\n", e.classname );
			covered = false;
		}
		if( has && !gun )
			rowsAreGuns = false;
	}
	for( int i = 0; i < tf_magazines::RowCount(); i++ )
		if( !tf_weapon_registry::FindByClassname( tf_magazines::RowAt( i ).classname ))
			rowsAreGuns = false;
	Check( covered, "P15cr.2 magazines: every registry gun (pistol, shotgun, rifle, marksman, sniper, SMG) has a magazine row" );
	Check( rowsAreGuns, "P15cr.2 magazines: every magazine row names a registry gun" );
}

void TestMagazineSizesAgree( void )
{
	bool ok = true;
	for( int i = 0; i < tf_magazines::RowCount(); i++ )
	{
		const tf_magazines::Row &r = tf_magazines::RowAt( i );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( r.classname );
		const int clip = e ? CBaseWeaponContext::ItemInfoArray[e->weaponId].iMaxClip : -1;
		if( clip != r.magazine )
		{
			gEngfuncs.Con_Printf( "magazine mismatch: %s table %d, weapon %d\n", r.classname, r.magazine, clip );
			ok = false;
		}
	}
	Check( ok, "P15cr.2 magazines: every row's magazine equals the weapon's MAX_CLIP" );
}

void TestAmmoCap( void )
{
	using namespace tf_magazines;
	Check( CapFor( -1, 180 ) == 180 && CapFor( 60, 180 ) == 60 && CapFor( 0, 180 ) == 0 && CapFor( 135, 100 ) == 135 && kMaxReserve == 999,
		"P15cr.2 magazines: the cap is the player's limit when set (also above the type's maximum), else the type's maximum" );
}


// ---- P15cu.7: ammunition packs by calibre (replaces the P15cr.3 per-kind extra-magazine prices) ----

// the pinned pack table (human 2026-12-30; Q18): changed only by the human
void TestAmmoPackTable( void )
{
	const struct { const char *ammo; const char *name; int rounds; } want[tf_ammo_packs::kTypes] = {
		{ "338mag", ".338 Lapua Magnum", 10 }, { "762nato", "7.62 NATO", 10 }, { "556nato", "5.56 NATO", 30 }, { "762x39", "7.62x39mm", 30 }, { "9mm", "9x19mm", 30 }, { "45acp", ".45 ACP", 30 },
		{ "46x30", "4.6x30mm", 30 }, { "57mm", "5.7x28mm", 30 }, { "357sig", ".357 SIG", 26 }, { "50ae", ".50 AE", 14 }, { "357mag", ".357 Magnum", 12 }, { "12gauge", "12-gauge", 8 } };
	bool same = tf_ammo_packs::Count() == 12 && tf_ammo_packs::kTypes == 12 && tf_ammo_packs::kPackCost == 1 && tf_ammo_packs::kMaxPacksPerType == kBudget && tf_loadout_choice::kPackTypes == tf_ammo_packs::kTypes;
	for( int i = 0; same && i < tf_ammo_packs::kTypes; i++ )
		same = !strcmp( tf_ammo_packs::At( i ).ammo, want[i].ammo ) && !strcmp( tf_ammo_packs::At( i ).displayName, want[i].name ) && tf_ammo_packs::At( i ).rounds == want[i].rounds && tf_ammo_packs::IndexOf( want[i].ammo ) == i;
	Check( same, "P15cu.7 pack table: exactly the 12 rows (.338 10, 7.62 NATO 10, 5.56 30, 7.62x39 30, 9 mm 30, .45 30, 4.6x30 30, 5.7x28 30, .357 SIG 26, .50 AE 14, .357 Mag 12, 12-gauge 8), 1 point each" );
	bool names = true;
	int ammoTypes = 0;
	for( int i = 0; i < tf_ammo::Count(); i++ )
		if( !tf_ammo::At( i ).isGrenade )
			ammoTypes++;
	for( int i = 0; i < tf_ammo_packs::kTypes; i++ )
	{
		const tf_ammo::AmmoType *a = tf_ammo::ByName( tf_ammo_packs::At( i ).ammo );
		names = names && a && !a->isGrenade && !strcmp( a->displayName, tf_ammo_packs::At( i ).displayName );
		if( !a || strcmp( a->displayName, tf_ammo_packs::At( i ).displayName ))
			gEngfuncs.Con_Printf( "  pack type %s does not agree with tf_ammo\n", tf_ammo_packs::At( i ).ammo );
	}
	Check( names && ammoTypes == tf_ammo_packs::kTypes, "P15cu.7 pack table: every row names a tf_ammo non-grenade type with the same display name, and tf_ammo has no other" );
	Check( tf_ammo_packs::IndexOf( nullptr ) == -1 && tf_ammo_packs::IndexOf( "" ) == -1 && tf_ammo_packs::IndexOf( "m61" ) == -1 && tf_ammo_packs::IndexOf( "556NATO" ) == -1 && tf_ammo_packs::IndexOf( "nothere" ) == -1, "P15cu.7 pack table: IndexOf of null, empty, a grenade, a wrong case and an unknown name is -1" );
}

// the rule behind every new gun: its ammo type has a pack row
void TestAmmoPackCoversGuns( void )
{
	bool agree = true, covered = true;
	bool used[tf_ammo_packs::kTypes] = {};
	for( int i = 0; i < tf_magazines::RowCount(); i++ )
	{
		const tf_magazines::Row &r = tf_magazines::RowAt( i );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( r.classname );
		const char *a = e ? CBaseWeaponContext::ItemInfoArray[e->weaponId].pszAmmo1 : nullptr;
		if( !a || !r.ammo || strcmp( a, r.ammo ))
		{
			gEngfuncs.Con_Printf( "  gun %s: table ammo %s, weapon ammo %s\n", r.classname, r.ammo ? r.ammo : "(null)", a ? a : "(null)" );
			agree = false;
		}
		const int t = tf_ammo_packs::TypeOfGun( r.classname );
		if( t < 0 )
		{
			gEngfuncs.Con_Printf( "  gun %s: its ammo type has no pack row\n", r.classname );
			covered = false;
		}
		else
			used[t] = true;
	}
	bool allUsed = true;
	for( int t = 0; t < tf_ammo_packs::kTypes; t++ )
		allUsed = allUsed && used[t];
	Check( agree, "P15cu.7 packs: every magazine row's ammo equals the weapon's pszAmmo1" );
	Check( covered, "P15cu.7 packs: every gun's ammo type has a pack row (a new gun adds its row)" );
	Check( allUsed && tf_ammo_packs::TypeOfGun( "weapon_knife" ) == -1 && tf_ammo_packs::TypeOfGun( nullptr ) == -1 && tf_ammo_packs::TypeOfGun( "weapon_m61" ) == -1, "P15cu.7 packs: every pack type is used by a gun; the knife, a grenade and null have no type" );
}

void TestAmmoPackHelpers( void )
{
	Check( tf_ammo_packs::RoundsFor( 2, 3 ) == 90 && tf_ammo_packs::RoundsFor( 0, 2 ) == 20 && tf_ammo_packs::RoundsFor( 11, 1 ) == 8 && tf_ammo_packs::RoundsFor( 2, 0 ) == 0 && tf_ammo_packs::RoundsFor( 2, -1 ) == 0 && tf_ammo_packs::RoundsFor( -1, 3 ) == 0 && tf_ammo_packs::RoundsFor( 12, 3 ) == 0, "P15cu.7 packs: RoundsFor" );
	Check( tf_ammo_packs::PacksForRounds( 5, 24 ) == 1 && tf_ammo_packs::PacksForRounds( 5, 30 ) == 1 && tf_ammo_packs::PacksForRounds( 5, 31 ) == 2 && tf_ammo_packs::PacksForRounds( 5, 0 ) == 0 && tf_ammo_packs::PacksForRounds( 5, -4 ) == 0 && tf_ammo_packs::PacksForRounds( 0, 400 ) == 10 && tf_ammo_packs::PacksForRounds( 12, 30 ) == 0,
		"P15cu.7 packs: PacksForRounds rounds up (24 -> 1, 30 -> 1, 31 -> 2), 0 for nothing, capped at 10" );
	int pk[tf_ammo_packs::kTypes] = { 3, 0, 2, -5, 1 };
	Check( tf_ammo_packs::PacksCost( pk ) == 6, "P15cu.7 packs: PacksCost is the sum, a negative entry counts 0" );
	Check( tf_ammo_packs::Compatible( 2, "weapon_m4a1", nullptr ) && tf_ammo_packs::Compatible( 4, "weapon_m4a1", "weapon_glock18" ) && !tf_ammo_packs::Compatible( 3, "weapon_m4a1", nullptr ) && !tf_ammo_packs::Compatible( 2, "weapon_knife", nullptr ) && !tf_ammo_packs::Compatible( 2, nullptr, nullptr ) && !tf_ammo_packs::Compatible( 99, "weapon_m4a1", nullptr ),
		"P15cu.7 packs: Compatible (M4A1 uses 5.56, M4A1 + Glock use 9 mm, M4A1 does not use 7.62x39, no gun uses nothing)" );
	int order[tf_ammo_packs::kTypes];
	Check( tf_ammo_packs::DisplayOrder( "weapon_m4a1", "weapon_hkusp", order ) == tf_ammo_packs::kTypes && order[0] == 2 && order[1] == 5 && order[2] == 0 && order[3] == 1 && order[4] == 3 && order[5] == 4 && order[11] == 11,
		"P15cu.7 packs: DisplayOrder lists the Primary's type, the Secondary's, then the rest in table order" );
	tf_ammo_packs::DisplayOrder( "weapon_mp5navy", "weapon_glock18", order );
	bool once = order[0] == 4 && order[1] == 0 && order[2] == 1 && order[3] == 2;
	int seen[tf_ammo_packs::kTypes] = {};
	for( int i = 0; i < tf_ammo_packs::kTypes; i++ )
		seen[order[i]]++;
	for( int i = 0; i < tf_ammo_packs::kTypes; i++ )
		once = once && seen[i] == 1;
	tf_ammo_packs::DisplayOrder( nullptr, nullptr, order );
	bool plain = true;
	for( int i = 0; i < tf_ammo_packs::kTypes; i++ )
		plain = plain && order[i] == i;
	Check( once && plain, "P15cu.7 packs: DisplayOrder lists a shared type once (MP5 + Glock: 9 mm first) and null + null is the table order" );
	char b[64];
	const int n = tf_ammo_packs::GunRowText( "M4A1", 2, 60, b, sizeof( b ));
	Check( n == (int)strlen( b ) && !strcmp( b, "M4A1 - 2 spare magazines + 60 rounds" ), "P15cu.7 packs: GunRowText with pack rounds" );
	tf_ammo_packs::GunRowText( "M4A1", 2, 0, b, sizeof( b ));
	Check( !strcmp( b, "M4A1 - 2 spare magazines" ), "P15cu.7 packs: GunRowText without pack rounds" );
	char s[8];
	const int m = tf_ammo_packs::GunRowText( "Desert Eagle", 5, 0, s, sizeof( s ));
	Check( m == 7 && s[7] == 0 && tf_ammo_packs::GunRowText( nullptr, 1, 0, b, sizeof( b )) > 0 && tf_ammo_packs::GunRowText( "x", 1, 0, nullptr, 0 ) == 0, "P15cu.7 packs: GunRowText cuts a small buffer and terminates it; null name and null buffer are safe" );
	Check( tf_ammo_packs::GivenAtSpawn( false, false ) && tf_ammo_packs::GivenAtSpawn( true, false ) && tf_ammo_packs::GivenAtSpawn( false, true ) && tf_ammo_packs::GivenAtSpawn( true, true ), "P15cu.7 packs: given at every spawn: a normal one, a melee-only map, the VIP (human 2026-12-30: 1. Yes, 2. Yes)" );
	int tk[tf_ammo_packs::kTypes] = {};
	char tok[16];
	tk[2] = 3;
	Check( tf_ammo_packs::EncodeToken( tk, tok, sizeof( tok )) == 12 && !strcmp( tok, "003000000000" ), "P15cu.7 packs: EncodeToken 3 packs of 5.56" );
	tk[11] = 10;
	Check( tf_ammo_packs::EncodeToken( tk, tok, sizeof( tok )) == 12 && !strcmp( tok, "00300000000a" ), "P15cu.7 packs: 10 packs is the character a" );
	int back[tf_ammo_packs::kTypes];
	Check( tf_ammo_packs::DecodeToken( tok, 12, back ) && back[2] == 3 && back[11] == 10 && back[0] == 0, "P15cu.7 packs: DecodeToken round trip" );
	tk[11] = 11;
	Check( tf_ammo_packs::EncodeToken( tk, tok, sizeof( tok )) == -1, "P15cu.7 packs: EncodeToken refuses 11" );
	tk[11] = 0; tk[3] = -1;
	Check( tf_ammo_packs::EncodeToken( tk, tok, sizeof( tok )) == -1 && tf_ammo_packs::EncodeToken( back, tok, 12 ) == -1 && tf_ammo_packs::EncodeToken( back, nullptr, 16 ) == -1, "P15cu.7 packs: EncodeToken refuses a negative, a small buffer and null" );
	bool bad = true;
	bad = bad && !tf_ammo_packs::DecodeToken( "00300000000", 11, back ) && back[2] == 0;
	bad = bad && !tf_ammo_packs::DecodeToken( "0030000000000", 13, back );
	bad = bad && !tf_ammo_packs::DecodeToken( "00300000000b", 12, back );
	bad = bad && !tf_ammo_packs::DecodeToken( "-03000000000", 12, back );
	bad = bad && !tf_ammo_packs::DecodeToken( nullptr, 12, back );
	Check( bad, "P15cu.7 packs: DecodeToken refuses length 11 / 13, b, a sign and null (the counts are zeroed)" );
	int cv[tf_ammo_packs::kTypes] = {};
	const int a1 = tf_ammo_packs::ConvertExtraMags( "weapon_ak47", 1, cv );
	const int a2 = tf_ammo_packs::ConvertExtraMags( "weapon_hkusp", 2, cv );
	int cv2[tf_ammo_packs::kTypes] = {};
	tf_ammo_packs::ConvertExtraMags( "weapon_p90", 1, cv2 );
	tf_ammo_packs::ConvertExtraMags( "weapon_awp", 1, cv2 );
	Check( a1 == 1 && a2 == 1 && cv[3] == 1 && cv[5] == 1 && cv2[7] == 2 && cv2[0] == 1, "P15cu.7 packs: old extra magazines convert (AK-47 +1 -> 1 pack 7.62x39, USP +2 -> 1 pack .45, P90 +1 -> 2 packs 5.7x28, AWP +1 -> 1 pack .338)" );
	int cv3[tf_ammo_packs::kTypes] = {};
	cv3[2] = 9;
	const int a3 = tf_ammo_packs::ConvertExtraMags( "weapon_m4a1", 5, cv3 );
	int cv4[tf_ammo_packs::kTypes] = {};
	Check( a3 == 1 && cv3[2] == 10 && tf_ammo_packs::ConvertExtraMags( "weapon_knife", 3, cv4 ) == 0 && tf_ammo_packs::ConvertExtraMags( nullptr, 3, cv4 ) == 0 && tf_ammo_packs::ConvertExtraMags( "weapon_ak47", 0, cv4 ) == 0 && tf_ammo_packs::ConvertExtraMags( "weapon_ak47", -2, cv4 ) == 0 && tf_ammo_packs::PacksCost( cv4 ) == 0,
		"P15cu.7 packs: a conversion is capped at 10 packs of a type; a knife, null, 0 or negative converts to nothing" );
}

void TestLoadoutPackWire( void )
{
	Parsed r = ParseWire( "3,ak47,hkusp,knife,,,,,", Known );
	bool none = r.malformed == Malformed::None && r.rejectCount == 0;
	for( int i = 0; i < kPackTypes; i++ )
		none = none && r.loadout.packs[i] == 0;
	Check( none, "P15cu.7 wire: a v3 wire parses with no packs" );
	r = ParseWire( "5,m4a1,hkusp,knife,,,,,,003000000000", Known );
	Check( r.malformed == Malformed::None && r.rejectCount == 0 && r.loadout.packs[2] == 3 && PacksCost( r.loadout ) == 3 && Validate( r ).cost == 4 + 2 + 3 && Validate( r ).kind == ValidityKind::Valid, "P15cu.7 wire: a v5 wire parses 3 packs of 5.56 (cost 4 + 2 + 3 = 9)" );
	Loadout l = {};
	l.slot[0] = FindByToken( "m4a1" ); l.slot[1] = FindByToken( "hkusp" ); l.count[0] = l.count[1] = 1;
	char buf[96];
	int n = BuildWire( l, buf, sizeof( buf ));
	Check( n > 0 && !strcmp( buf, "3,m4a1,hkusp,,,,,," ), "P15cu.7 wire: no pack is written as the v3 text of before" );
	l.packs[2] = 3; l.packs[11] = 10;
	n = BuildWire( l, buf, sizeof( buf ));
	Check( n > 0 && !strcmp( buf, "5,m4a1,hkusp,,,,,,,00300000000a" ), "P15cu.7 wire: packs are written as v5" );
	r = ParseWire( buf, Known );
	Check( r.malformed == Malformed::None && r.rejectCount == 0 && r.loadout.packs[2] == 3 && r.loadout.packs[11] == 10 && r.loadout.slot[0] && r.loadout.slot[1], "P15cu.7 wire: the v5 text round-trips" );
	Check( WireFieldCount( 5 ) == 10 && WireFieldCount( 4 ) == 11 && WireFieldCount( 6 ) == 11 && WireFieldCount( 7 ) == 0 && kWireVersion == 6 && kBaseWireVersion == 3 && kPackTypes == 12 && kMaxExtraMags == kBudget, "P15cu.7 wire: v5 has 10 fields, v4 still 11, the constants" );
	Loadout bigPacks = l;
	bigPacks.packs[0] = 11;
	Check( BuildWire( bigPacks, buf, sizeof( buf )) == -1 && BuildWire( l, buf, 10 ) == -1, "P15cu.7 wire: a count above 10 and a small buffer have no wire form" );
	const char *badPacks[] = { "5,m4a1,hkusp,knife,,,,,,00300000000", "5,m4a1,hkusp,knife,,,,,,0030000000000", "5,m4a1,hkusp,knife,,,,,,00300000000x", "5,m4a1,hkusp,knife,,,,,,00300000000b", "5,m4a1,hkusp,knife,,,,,,-03000000000", "5,m4a1,hkusp,knife,,,,,," };
	bool allBad = true;
	for( const char *w : badPacks )
	{
		r = ParseWire( w, Known );
		const bool one = r.malformed == Malformed::Packs && Validate( r ).kind == ValidityKind::Malformed;
		if( !one )
			gEngfuncs.Con_Printf( "  not refused as packs: %s\n", w );
		allBad = allBad && one;
	}
	Check( allBad && !strcmp( MalformedName( Malformed::Packs ), "packs" ), "P15cu.7 wire: a pack field that is not 12 characters of 0-9 / a is Malformed::Packs" );
	r = ParseWire( "5,m4a1,hkusp,knife,,,,,003000000000", Known );
	Check( r.malformed == Malformed::Fields, "P15cu.7 wire: a v5 wire with 9 fields is malformed" );
	Loadout big = {};
	big.slot[0] = FindByToken( "ballisticshield" ); big.slot[1] = FindByToken( "coltpython" ); big.slot[2] = FindByToken( "knife" ); big.slot[3] = FindByToken( "m61" ); big.slot[4] = FindByToken( "flashbang" ); big.slot[5] = FindByToken( "assaultsuit" );
	big.count[3] = big.count[4] = 5;
	for( int i = 0; i < kPackTypes; i++ )
		big.packs[i] = 10;
	char longest[kMaxWireLength + 1];
	n = BuildWire( big, longest, sizeof( longest ));
	Check( n == 77 && n <= kMaxWireLength && !strcmp( longest, "5,ballisticshield,coltpython,knife,m61,flashbang,assaultsuit,5,5,aaaaaaaaaaaa" ), "P15cu.7 wire: the longest v5 wire is 77 characters (limit 79)" );
	// an old client's v4 wire: its extra magazines convert to packs
	r = ParseWire( "4,ak47,hkusp,knife,,,,,,1,2", Known );
	Check( r.malformed == Malformed::None && r.rejectCount == 0 && r.loadout.packs[3] == 1 && r.loadout.packs[5] == 1 && PacksCost( r.loadout ) == 2 && Validate( r ).cost == 5 + 2 + 2 && Validate( r ).kind == ValidityKind::Valid,
		"P15cu.7 wire: a v4 wire 1 / 2 converts to 1 pack of 7.62x39 and 1 of .45 (cost 9, valid: it was 12, over budget, before)" );
	const char *bad[] = { "4,ak47,hkusp,knife,,,,,,-1,0", "4,ak47,hkusp,knife,,,,,,11,0", "4,ak47,hkusp,knife,,,,,,x,0", "4,ak47,hkusp,knife,,,,,,,0", "4,ak47,hkusp,knife,,,,,,01,0", "4,,hkusp,knife,,,,,,1,0", "4,ak47,hkusp,knife,,,,,,0,3x" };
	for( int i = 0; i < 7; i++ )
	{
		r = ParseWire( bad[i], Known );
		bool primaryBad = r.rejectCount == 1 && r.rejects[0].why == Reject::BadCount && r.rejects[0].slot == ( i == 6 ? Slot::Secondary : Slot::Primary ) && Validate( r ).kind == ValidityKind::Rejected;
		Check( primaryBad, bad[i] );
	}
	r = ParseWire( "4,knife,hkusp,knife,,,,,,1,0", Known );
	Check( r.rejectCount >= 1, "P15cu.7 wire: a v4 count on a slot whose weapon was rejected is still refused" );
	r = ParseWire( "4,ak47,hkusp,knife,,,,,,1", Known );
	Check( r.malformed == Malformed::Fields, "P15cu.7 wire: a v4 wire with 10 fields is malformed" );
	r = ParseWire( "4,ballisticshield,hkusp,knife,,,,,,2,0", Known );
	Check( r.rejectCount == 1 && r.rejects[0].why == Reject::BadCount && r.rejects[0].slot == Slot::Primary, "P15cu.7 wire: a v4 count on a shield (no magazine row) is refused" );
}

void TestLoadoutPackCost( void )
{
	Loadout l = {};
	l.slot[0] = FindByToken( "m4a1" ); l.slot[1] = FindByToken( "hkusp" ); l.slot[2] = FindByToken( "knife" ); l.packs[2] = 4;
	Check( LoadoutCost( l ) == 10 && SlotCost( l, Slot::Primary ) == 4 && SlotCost( l, Slot::Secondary ) == 2 && PacksCost( l ) == 4, "P15cu.7 pack cost: M4A1 (4) + HK USP (2) + 4 packs = 10; the packs are no slot's" );
	Check( Validate( ParseWire( "5,m4a1,hkusp,knife,,,,,,004000000000", Known )).kind == ValidityKind::Valid, "P15cu.7 pack cost: that loadout is valid" );
	const Validity over = Validate( ParseWire( "5,m4a1,hkusp,knife,,,,,,005000000000", Known ));
	char text[96];
	ValidityText( over, text, sizeof( text ));
	Check( over.kind == ValidityKind::OverBudget && over.cost == 11 && strstr( text, "over 10 points" ), "P15cu.7 pack cost: one more pack is refused with 'over 10 points'" );
	Loadout k = {};
	k.slot[2] = FindByToken( "knife" );
	Check( LoadoutCost( k ) == 0, "P15cu.7 pack cost: the knife stays free" );
	k.packs[0] = 10;
	Check( LoadoutCost( k ) == 10 && Validate( ParseWire( "5,,,knife,,,,,,a00000000000", Known )).kind == ValidityKind::Valid, "P15cu.7 pack cost: packs with no gun cost their points (10 packs of .338 = 10, valid)" );
	k.packs[1] = 1;
	Check( LoadoutCost( k ) == 11 && Validate( ParseWire( "5,,,knife,,,,,,a10000000000", Known )).kind == ValidityKind::OverBudget, "P15cu.7 pack cost: 11 packs with no gun are over budget" );
	k.packs[0] = 0; k.packs[1] = 0; k.packs[5] = -3;
	Check( LoadoutCost( k ) == 0, "P15cu.7 pack cost: a negative count costs nothing" );
	Check( Validate( ParseWire( "5,,,knife,,,,,,a0000000000", Known )).malformed == Malformed::Packs && Validate( ParseWire( "5,,,knife,,,,,,a0000000000b", Known )).malformed == Malformed::Packs, "P15cu.7 pack cost: a non-number is refused" );
}

void TestLoadoutPackProfile( void )
{
	using namespace tf_loadout_profile;
	Store s;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"selectedLoadout\":1,\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_hkusp\",\"melee\":\"weapon_knife\"},{},{}]}]}", s );
	bool zero = s.profiles.size() == 1;
	for( int t = 0; t < kPackTypes; t++ )
		zero = zero && s.profiles[0].loadouts[0].packs[t] == 0;
	Check( zero, "P15cu.7 profile: a file without the key loads no packs" );
	Check( ToJson( s ).find( "ammoPacks" ) == std::string::npos && WireForSelected( s ) == "3,ak47,hkusp,knife,,,,,", "P15cu.7 profile: nothing is written until a pack is bought; the wire is the v3 text" );
	Check( StepPacks( s, 0, 3, 1 ) == CountResult::Set && s.profiles[0].loadouts[0].packs[3] == 1, "P15cu.7 profile: + a 7.62x39 pack" );
	Check( StepPacks( s, 0, 3, 1 ) == CountResult::Set && StepPacks( s, 0, 3, 1 ) == CountResult::Set && StepPacks( s, 0, 3, 1 ) == CountResult::OverBudget && s.profiles[0].loadouts[0].packs[3] == 3, "P15cu.7 profile: + over the budget (AK-47 5 + USP 2 + 4 packs = 11) is refused" );
	Check( WireForSelected( s ) == "5,ak47,hkusp,knife,,,,,,000300000000", "P15cu.7 profile: WireForSelected carries the packs (v5)" );
	const std::string json = ToJson( s );
	Check( json.find( "\"ammoPacks\"" ) != std::string::npos && json.find( "\"762x39\": 3" ) != std::string::npos && json.find( "primaryMags" ) == std::string::npos, "P15cu.7 profile: only the bought type is written, under ammoPacks" );
	Store back;
	ParseJson( json.c_str(), back );
	Check( back.profiles.size() == 1 && back.profiles[0].loadouts[0].packs[3] == 3 && WireForSelected( back ) == WireForSelected( s ), "P15cu.7 profile: the packs round-trip through the file" );
	Check( StepPacks( s, 0, 3, -3 ) == CountResult::Set && s.profiles[0].loadouts[0].packs[3] == 0 && StepPacks( s, 0, 3, -1 ) == CountResult::OutOfRange, "P15cu.7 profile: - gives packs back; below 0 is OutOfRange" );
	Check( StepPacks( s, 0, 12, 1 ) == CountResult::NotPackType && StepPacks( s, 0, -1, 1 ) == CountResult::NotPackType && StepPacks( s, 7, 0, 1 ) == CountResult::NoProfile, "P15cu.7 profile: a bad type is NotPackType, a bad loadout index NoProfile" );
	// a pack belongs to no slot
	s.profiles[0].loadouts[0].packs[2] = 2;
	int cost = 0;
	Check( TryPlace( s, 0, "weapon_mac10", nullptr, &cost ) == PlaceResult::Placed && s.profiles[0].loadouts[0].packs[2] == 2 && cost == 2 + 2 + 2, "P15cu.7 profile: another gun in the slot keeps the packs (cost 2 + 2 + 2 packs)" );
	Check( ClearSlot( s, 0, Slot::Secondary ) && s.profiles[0].loadouts[0].packs[2] == 2, "P15cu.7 profile: Remove keeps the packs" );
	Check( PlaceWeapon( s, 0, "weapon_ak47", nullptr ) == PlaceResult::Placed && s.profiles[0].loadouts[0].packs[2] == 2, "P15cu.7 profile: PlaceWeapon keeps the packs" );
	// old keys convert
	Store old;
	const LoadReport rep = ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_hkusp\",\"primaryMags\":1,\"secondaryMags\":2},{},{}]}]}", old );
	Check( rep.convertedMags == 2 && old.profiles[0].loadouts[0].packs[3] == 1 && old.profiles[0].loadouts[0].packs[5] == 1 && ProfileValidity( old.profiles[0] ).loadout == -1 && LoadoutCost( old.profiles[0].loadouts[0] ) == 9,
		"P15cu.7 profile: an old file (AK-47 primaryMags 1, HK USP secondaryMags 2) loads as 1 pack of 7.62x39 and 1 of .45 ACP (convertedMags 2, cost 9, valid)" );
	const std::string newForm = ToJson( old );
	Check( newForm.find( "primaryMags" ) == std::string::npos && newForm.find( "secondaryMags" ) == std::string::npos && newForm.find( "\"ammoPacks\"" ) != std::string::npos, "P15cu.7 profile: the saved file has ammoPacks and no old key" );
	Store again;
	const LoadReport rep2 = ParseJson( newForm.c_str(), again );
	Check( rep2.convertedMags == 0 && again.profiles[0].loadouts[0].packs[3] == 1 && again.profiles[0].loadouts[0].packs[5] == 1, "P15cu.7 profile: the new form loads with nothing to convert" );
	Store hand;
	const LoadReport rep3 = ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_m4a1\",\"ammoPacks\":{\"556nato\":3,\"badtype\":2,\"9mm\":-1,\"45acp\":\"x\",\"57mm\":11}},{},{}]}]}", hand );
	Check( rep3.rejectedPacks == 4 && hand.profiles[0].loadouts[0].packs[2] == 3 && hand.profiles[0].loadouts[0].packs[4] == 0 && hand.profiles[0].loadouts[0].packs[5] == 0 && hand.profiles[0].loadouts[0].packs[7] == 0,
		"P15cu.7 profile: a hand-edited ammoPacks keeps the good entry and drops an unknown type, a negative, a non-number and 11 (rejectedPacks 4)" );
	Store both;
	ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_ak47\",\"primaryMags\":40,\"secondaryMags\":-3,\"ammoPacks\":{\"762x39\":2}},{},{}]}]}", both );
	Check( both.profiles[0].loadouts[0].packs[3] == 10 && ProfileValidity( both.profiles[0] ).loadout == 0, "P15cu.7 profile: a hand-edited old count is capped at 10 packs and the profile is refused as over budget" );
	Check( LoadoutCost( both.profiles[0].loadouts[0] ) == 15 && SlotCostOf( both.profiles[0].loadouts[0], Slot::Primary ) == 5, "P15cu.7 profile: LoadoutCost counts the packs, SlotCostOf does not" );
}

// P15cu.8: the pure inputs of the Equipment tab's ammo pack cards (order, warning, the packs kept when the gun changes)
void TestPackCardRules( void )
{
	using namespace tf_ammo_packs;
	int order[kTypes];
	auto warned = [&]( const char *pri, const char *sec ) { int n = 0; for( int t = 0; t < kTypes; t++ ) if( !Compatible( t, pri, sec )) n++; return n; };
	Check( DisplayOrder( "weapon_m4a1", "weapon_hkusp", order ) == kTypes && !strcmp( tf_ammo_packs::At( order[0] ).ammo, "556nato" ) && !strcmp( tf_ammo_packs::At( order[1] ).ammo, "45acp" ), "P15cu.8 cards: M4A1 + HK USP show 5.56 NATO then .45 ACP first" );
	Check( warned( "weapon_m4a1", "weapon_hkusp" ) == 10 && Compatible( IndexOf( "556nato" ), "weapon_m4a1", "weapon_hkusp" ) && Compatible( IndexOf( "45acp" ), "weapon_m4a1", "weapon_hkusp" ), "P15cu.8 cards: the warning is on the other 10 types" );
	Check( DisplayOrder( "weapon_ak47", "weapon_hkusp", order ) == kTypes && !strcmp( tf_ammo_packs::At( order[0] ).ammo, "762x39" ) && !strcmp( tf_ammo_packs::At( order[1] ).ammo, "45acp" ) && !Compatible( IndexOf( "556nato" ), "weapon_ak47", "weapon_hkusp" ) && Compatible( IndexOf( "762x39" ), "weapon_ak47", "weapon_hkusp" ),
		"P15cu.8 cards: with an AK-47 the 7.62x39 card is first and the 5.56 card has the warning" );
	// the packs stay when the Primary changes (task 54), so the warning moves with the 5.56 packs kept
	tf_loadout_profile::Store s;
	tf_loadout_profile::ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_m4a1\",\"secondary\":\"weapon_hkusp\",\"ammoPacks\":{\"556nato\":3}},{},{}]}]}", s );
	Check( s.profiles.size() == 1 && s.profiles[0].loadouts[0].packs[IndexOf( "556nato" )] == 3, "P15cu.8 cards: the file's 5.56 packs load" );
	Check( tf_loadout_profile::PlaceWeapon( s, 0, "weapon_ak47", nullptr ) == tf_loadout_profile::PlaceResult::Placed && s.profiles[0].loadouts[0].packs[IndexOf( "556nato" )] == 3
		&& !Compatible( IndexOf( "556nato" ), s.profiles[0].loadouts[0].slot[0].c_str(), s.profiles[0].loadouts[0].slot[1].c_str()) && Compatible( IndexOf( "762x39" ), s.profiles[0].loadouts[0].slot[0].c_str(), s.profiles[0].loadouts[0].slot[1].c_str()),
		"P15cu.8 cards: M4A1 -> AK-47 moves the warning to the 5.56 card and keeps its 3 packs" );
	Check( warned( "", "" ) == kTypes && warned( nullptr, nullptr ) == kTypes && warned( "weapon_knife", "weapon_ballisticshield" ) == kTypes, "P15cu.8 cards: a knife-only or shield-only loadout warns all 12 cards" );
	Check( DisplayOrder( "weapon_mp5navy", "weapon_glock18", order ) == kTypes && !strcmp( tf_ammo_packs::At( order[0] ).ammo, "9mm" ) && strcmp( tf_ammo_packs::At( order[1] ).ammo, "9mm" ) && Compatible( IndexOf( "9mm" ), "weapon_mp5navy", "weapon_glock18" ) && warned( "weapon_mp5navy", "weapon_glock18" ) == 11,
		"P15cu.8 cards: MP5 + Glock 18 show one 9 mm card first, without the warning" );
	bool seen[kTypes] = {};
	DisplayOrder( "weapon_awp", "weapon_deagle", order );
	bool perm = true;
	for( int t = 0; t < kTypes; t++ ) { perm = perm && order[t] >= 0 && order[t] < kTypes && !seen[order[t]]; seen[order[t]] = true; }
	Check( perm, "P15cu.8 cards: the order is a permutation of the 12 types" );
	tf_loadout_profile::Store old;
	tf_loadout_profile::ParseJson( "{\"format\":1,\"profiles\":[{\"name\":\"A\",\"loadouts\":[{\"primary\":\"weapon_ak47\",\"secondary\":\"weapon_hkusp\",\"primaryMags\":1,\"secondaryMags\":2},{},{}]}]}", old );
	const tf_loadout_profile::Loadout &ol = old.profiles[0].loadouts[0];
	DisplayOrder( ol.slot[0].c_str(), ol.slot[1].c_str(), order );
	Check( ol.packs[IndexOf( "762x39" )] == 1 && ol.packs[IndexOf( "45acp" )] == 1 && !strcmp( tf_ammo_packs::At( order[0] ).ammo, "762x39" ) && !strcmp( tf_ammo_packs::At( order[1] ).ammo, "45acp" ), "P15cu.8 cards: a converted old profile shows its packs on the first two cards" );
	char t[96];
	GunRowText( "M4A1", 2, RoundsFor( IndexOf( "556nato" ), 2 ), t, sizeof( t ));
	Check( !strcmp( t, "M4A1 - 2 spare magazines + 60 rounds" ), "P15cu.8 cards: the gun row reads \"M4A1 - 2 spare magazines + 60 rounds\"" );
	GunRowText( "M4A1", 2, 0, t, sizeof( t ));
	Check( !strcmp( t, "M4A1 - 2 spare magazines" ), "P15cu.8 cards: no packs of its type: \"M4A1 - 2 spare magazines\"" );
}

// ---- P15cz.7 (was P15cw.2): the spare-round floors of a human in every game play ----

void TestSpareRoundFloors( void )
{
	using namespace tf_magazines;
	Check( SpareFloor( "556nato" ) == 90 && SpareFloor( "762x39" ) == 90 && SpareFloor( "762nato" ) == 90 && SpareFloor( "9mm" ) == 120 && SpareFloor( "12gauge" ) == 56,
		"P15cz.7 floors: 5.56 / 7.62x39 / 7.62 NATO 90, 9x19 120, 12-gauge 56 (no context any more)" );
	const char *others[] = { "45acp", "57mm", "46x30", "338mag", "357sig", "50ae", "357mag" };
	bool zero = true;
	for( const char *o : others )
		zero = zero && SpareFloor( o ) == 0;
	Check( zero && SpareFloor( nullptr ) == 0 && SpareFloor( "" ) == 0, "P15cz.7 floors: every other ammo type, null and \"\" have no floor" );
	const char *r90[] = { "weapon_m4a1", "weapon_famasg2", "weapon_sg552", "weapon_galil", "weapon_aug", "weapon_ar10", "weapon_ak47", "weapon_scout", "weapon_dragunov" };
	bool ok = true;
	for( const char *c : r90 )
		ok = ok && TypeSpareAfter( 0, c ) == 90;
	Check( ok, "P15cz.7 spare: every 5.56, 7.62x39 and 7.62 NATO gun gets 90 (the Galil 90, not 70 or 105)" );
	const char *r120[] = { "weapon_glock18", "weapon_elite", "weapon_mp5navy", "weapon_tmp" };
	ok = true;
	for( const char *c : r120 )
		ok = ok && TypeSpareAfter( 0, c ) == 120;
	Check( ok, "P15cz.7 spare: every 9x19 gun gets 120" );
	Check( TypeSpareAfter( 0, "weapon_m3" ) == 56 && TypeSpareAfter( 0, "weapon_xm1014" ) == 56 && TypeSpareAfter( 0, "weapon_serbu" ) == 56
		&& TypeSpareAfter( 24, "weapon_serbu" ) == 56, "P15cz.7 spare: every 12-gauge gun gets 56 (M3 then Serbu 24 + 15 = 39 < 56)" );
	Check( TypeSpareAfter( 0, "weapon_hkusp" ) == 60 && TypeSpareAfter( 0, "weapon_p90" ) == 150 && TypeSpareAfter( 0, "weapon_mp7" ) == 90 && TypeSpareAfter( 0, "weapon_awp" ) == 20
		&& TypeSpareAfter( 0, "weapon_deagle" ) == 35 && TypeSpareAfter( 0, "weapon_ump45" ) == 75,
		"P15cz.7 spare: USP 60, P90 150, MP7 90, AWP 20, Deagle 35, UMP-45 75 unchanged (no floor for their types)" );
	Check( TypeSpareAfter( 100, "weapon_mp5navy" ) == 190 && TypeSpareAfter( 90, "weapon_glock18" ) == 190, "P15cz.7 spare: Glock then MP5 and MP5 then Glock keep 190 (the sum is above the floor)" );
	ok = true;
	for( int i = 0; i < RowCount(); i++ )
	{
		const int want = SpareRounds( RowAt( i ).classname ) > SpareFloor( RowAt( i ).ammo ) ? SpareRounds( RowAt( i ).classname ) : SpareFloor( RowAt( i ).ammo );
		ok = ok && TypeSpareAfter( 0, RowAt( i ).classname ) == want;
	}
	Check( ok && TypeSpareAfter( SpareRounds( "weapon_hkusp" ), "weapon_ump45" ) == 135, "P15cz.7 spare: every row is max( SpareRounds, floor ) and USP + UMP-45 = 135" );
	Check( TypeSpareAfter( 950, "weapon_m4a1" ) == kMaxReserve && TypeSpareAfter( 990, "weapon_ak47" ) == kMaxReserve, "P15cz.7 spare: clamped at 999" );
	Check( TypeSpareAfter( 7, "weapon_knife" ) == 7 && TypeSpareAfter( 7, nullptr ) == 7 && TypeSpareAfter( 0, "weapon_nothere" ) == 0, "P15cz.7 spare: a class not in the table returns what the guns gave" );
}

void TestGunRowSpare( void )
{
	using namespace tf_ammo_packs;
	char t[96];
	GunRowSpareInfo a = GunRowSpare( "weapon_m4a1", "weapon_hkusp" );
	GunRowSpareText( "M4A1", a, 0, t, sizeof( t ));
	Check( a.rounds == 90 && a.raised && !a.shared && !strcmp( t, "M4A1 - 90 spare rounds" ), "P15cz.7 row: M4A1 (USP) 90 spare rounds, raised, not shared" );
	GunRowSpareText( "M4A1", a, RoundsFor( IndexOf( "556nato" ), 2 ), t, sizeof( t ));
	Check( !strcmp( t, "M4A1 - 90 spare rounds + 60 rounds" ), "P15cz.7 row: M4A1 with 2 packs \"M4A1 - 90 spare rounds + 60 rounds\"" );
	Check( GunRowSpare( "weapon_galil", "" ).rounds == 90 && GunRowSpare( "weapon_scout", nullptr ).raised && GunRowSpare( "weapon_scout", nullptr ).rounds == 90, "P15cz.7 row: Galil and Scout alone 90 raised" );
	a = GunRowSpare( "weapon_glock18", nullptr );
	GunRowSpareText( "Glock 18", a, 0, t, sizeof( t ));
	Check( !strcmp( t, "Glock 18 - 120 spare rounds" ), "P15cz.7 row: Glock alone 120 spare rounds" );
	GunRowSpareInfo mp = GunRowSpare( "weapon_mp5navy", "weapon_glock18" ), gl = GunRowSpare( "weapon_glock18", "weapon_mp5navy" );
	char t2[96];
	GunRowSpareText( "MP5", mp, 0, t, sizeof( t ));
	GunRowSpareText( "Glock 18", gl, 0, t2, sizeof( t2 ));
	Check( mp.rounds == 190 && gl.rounds == 190 && !mp.raised && !gl.raised && mp.shared && gl.shared && !strcmp( t, "MP5 - 3 spare magazines" ) && !strcmp( t2, "Glock 18 - 5 spare magazines" ),
		"P15cz.7 row: MP5 + Glock both 190, not raised, shared, today's magazines text" );
	GunRowSpareInfo m3 = GunRowSpare( "weapon_m3", "weapon_serbu" ), sb = GunRowSpare( "weapon_serbu", "weapon_m3" );
	GunRowSpareText( "M3", m3, 0, t, sizeof( t ));
	GunRowSpareText( "Serbu Super-Shorty", sb, RoundsFor( IndexOf( "12gauge" ), 1 ), t2, sizeof( t2 ));
	Check( m3.rounds == 56 && sb.rounds == 56 && m3.raised && sb.raised && m3.shared && sb.shared && !strcmp( t, "M3 - 56 spare rounds (shared)" )
		&& !strcmp( t2, "Serbu Super-Shorty - 56 spare rounds (shared) + 8 rounds" ), "P15cz.7 row: M3 + Serbu both 56 rounds, raised, shared, with the pack rounds" );
	GunRowSpareText( "XM1014", GunRowSpare( "weapon_xm1014", "weapon_hkusp" ), 0, t, sizeof( t ));
	Check( !strcmp( t, "XM1014 - 56 spare rounds" ), "P15cz.7 row: XM1014 alone 56 spare rounds" );
	GunRowSpareText( "HK USP", GunRowSpare( "weapon_hkusp", nullptr ), 0, t, sizeof( t ));
	GunRowSpareText( "AWP", GunRowSpare( "weapon_awp", "weapon_hkusp" ), 0, t2, sizeof( t2 ));
	Check( !strcmp( t, "HK USP - 5 spare magazines" ) && !strcmp( t2, "AWP - 2 spare magazines" ), "P15cz.7 row: USP and AWP keep the magazines text" );
	GunRowSpareInfo p9 = GunRowSpare( "weapon_p90", "weapon_fiveseven" );
	Check( !p9.raised && p9.shared && p9.rounds == 250, "P15cz.7 row: P90 + Five Seven (5.7x28, no floor) not raised, shared, 250" );
	Check( !GunRowSpare( "weapon_mp7", "weapon_glock18" ).shared, "P15cz.7 row: MP7 + Glock (different types) not shared" );
	GunRowSpareInfo z = GunRowSpare( nullptr, nullptr ), z2 = GunRowSpare( "", "weapon_m4a1" ), z3 = GunRowSpare( "weapon_knife", "weapon_m4a1" );
	bool zero = !z.magazines && !z.rounds && !z.raised && !z.shared && !z2.rounds && !z3.rounds && !z3.shared;
	Check( zero && GunRowSpareText( nullptr, z, 0, t, sizeof( t )) > 0 && GunRowSpareText( "x", a, 0, nullptr, 0 ) == 0, "P15cz.7 row: null, \"\" and the knife give all zero; the text is null safe" );
	char s[8];
	const int n = GunRowSpareText( "Glock 18", GunRowSpare( "weapon_glock18", nullptr ), 0, s, sizeof( s ));
	Check( n == 7 && s[7] == 0, "P15cz.7 row: a small buffer is cut and terminated" );
}

#include "tf_loadout_lock_selftest.inc"

// ---- P15da.2: the in-game loadout screen's profile rules (tf_loadout_ui)
namespace tl = tf_loadout_lock;

tf_loadout_profile::Profile MkProfile( const char *name, const char *primary, const char *secondary, int sel = 0 )
{
	using namespace tf_loadout_profile;
	Store s;
	CreateProfile( s, name );
	Slot placed;
	if( primary )
		PlaceWeapon( s, 0, primary, &placed );
	if( secondary )
		PlaceWeapon( s, 0, secondary, &placed );
	s.profiles[0].selectedLoadout = sel;
	return s.profiles[0];
}

void TestProfileUiState( void )
{
	tl::UiState s;
	s.phase = tl::Phase::Pending;
	s.left = 1;
	s.event = tl::ProfileEvent::Same;
	s.reason = tl::Refusal::NoChangesLeft;
	s.flags = 10;
	s.tag = 4242;
	s.seq = 17;
	s.mapSeq = 3;
	char t[96];
	Check( tl::FormatUiState( s, t, sizeof( t )) > 0, "P15da.2 state: formats" );
	const tl::UiState r = tl::ParseUiState( t );
	Check( r.phase == s.phase && r.left == 1 && r.event == s.event && r.reason == s.reason && r.flags == 10 && r.tag == 4242 && r.seq == 17 && r.mapSeq == 3, "P15da.2 state: the round trip keeps every field" );
	Check( tl::FormatUiState( s, t, 4 ) < 0 && tl::FormatUiState( s, nullptr, 10 ) < 0, "P15da.2 state: a too small buffer is refused" );
	const char *bad[] = { "", "x", "0 1 2", "9 0 0 0 0 0 0 0", "0 3 0 0 0 0 0 0", "0 0 9 0 0 0 0 0", "0 0 0 9 0 0 0 0", "0 0 0 0 99 0 0 0", "0 0 0 0 0 70000 0 0", "0 0 0 0 0 0 -1 0", "0 0 0 0 0 0 0 -1" };
	bool allDefault = tl::ParseUiState( nullptr ).phase == tl::Phase::Waiting;
	for( const char *b : bad )
	{
		const tl::UiState d = tl::ParseUiState( b );
		allDefault = allDefault && d.phase == tl::Phase::Waiting && d.left == tl::kChangesPerMap && d.seq == 0 && d.tag == 0;
	}
	Check( allDefault, "P15da.2 state: null, empty, junk, short and every out-of-range field give the Waiting state" );
}

void TestChangeButton( void )
{
	tl::UiState s;
	s.phase = tl::Phase::Known;
	s.left = 2;
	tl::ChangeButton b = tl::ButtonFor( s );
	Check( b.why == tl::ButtonWhy::Enabled && !strcmp( b.label, "Change (2 left)" ) && !b.hint[0], "P15da.2 button: 2 left is enabled" );
	s.left = 1;
	b = tl::ButtonFor( s );
	Check( b.why == tl::ButtonWhy::Enabled && !strcmp( b.label, "Change (1 left)" ), "P15da.2 button: 1 left is enabled" );
	s.left = 0;
	b = tl::ButtonFor( s );
	Check( b.why == tl::ButtonWhy::NoChangesLeft && !strcmp( b.label, "Change (0 left)" ) && !strcmp( b.hint, "No profile changes left on this map" ), "P15da.2 button: 0 left is greyed with the hint (AC5)" );
	s.left = 2;
	s.flags = tl::kFlagGunGame;
	b = tl::ButtonFor( s );
	Check( b.why == tl::ButtonWhy::GunGame && !strcmp( b.hint, "Loadouts are not used in Gun game" ), "P15da.2 button: Gun game is greyed with its text (AC6)" );
	s.left = 0;
	Check( tl::ButtonFor( s ).why == tl::ButtonWhy::GunGame, "P15da.2 button: Gun game beats 0 left" );
	s.flags = 0;
	s.phase = tl::Phase::Pending;
	b = tl::ButtonFor( s );
	Check( b.why == tl::ButtonWhy::Pending && !strcmp( b.hint, "Waiting for the server" ) && !strcmp( b.label, "Change" ), "P15da.2 button: a Change waiting for its answer is greyed (AC9)" );
	s.phase = tl::Phase::Waiting;
	Check( tl::ButtonFor( s ).why == tl::ButtonWhy::Waiting, "P15da.2 button: no answer yet is Waiting" );
	s.phase = tl::Phase::Unsupported;
	s.flags = tl::kFlagGunGame;
	b = tl::ButtonFor( s );
	Check( b.why == tl::ButtonWhy::Unsupported && !strcmp( b.hint, "Not supported by this server" ), "P15da.2 button: an old server beats everything" );
	Check( !strcmp( tl::ButtonWhyName( tl::ButtonWhy::Enabled ), "enabled" ) && !strcmp( tl::ButtonWhyName( tl::ButtonWhy::NoChangesLeft ), "no-changes-left" ) && !strcmp( tl::ButtonWhyName( tl::ButtonWhy::GunGame ), "gungame" )
		&& !strcmp( tl::ButtonWhyName( tl::ButtonWhy::Unsupported ), "unsupported" ) && !strcmp( tl::ButtonWhyName( tl::ButtonWhy::Waiting ), "waiting" ) && !strcmp( tl::ButtonWhyName( tl::ButtonWhy::Pending ), "pending" ), "P15da.2 button: the log names" );
}

void TestFindViewProfile( void )
{
	using namespace tf_loadout_profile;
	Store s;
	Check( tl::FindViewProfile( s, 5 ) == -1, "P15da.2 view: an empty store has no match" );
	s.profiles.push_back( MkProfile( "Alpha", "weapon_ak47", "weapon_glock18" ));
	s.profiles.push_back( MkProfile( "Bravo", "weapon_m4a1", "weapon_hkusp" ));
	s.profiles.push_back( MkProfile( "Copy of Bravo", "weapon_m4a1", "weapon_hkusp", 2 ));
	s.selectedProfile = 0;
	const unsigned tagB = tl::SetTag( tl::SetOf( s.profiles[1] ));
	Check( tl::FindViewProfile( s, tagB ) == 1, "P15da.2 view: the profile with the registered tag is found (the name is not compared), not the selected one (L12)" );
	Check( tl::SetTag( tl::SetOf( s.profiles[2] )) == tagB, "P15da.2 view: two profiles with the same 3 loadouts share the tag (the selected tab is not part of the set): the first one is the match" );
	Check( tl::FindViewProfile( s, 1 ) == -1 && tl::FindViewProfile( s, 0 ) == -1, "P15da.2 view: no match and tag 0 give -1" );
}

void TestProfileFromWires( void )
{
	using namespace tf_loadout_profile;
	Store s;
	CreateProfile( s, "Full" );
	Slot placed;
	PlaceWeapon( s, 0, "weapon_ak47", &placed );
	PlaceWeapon( s, 0, "weapon_glock18", &placed );
	PlaceWeapon( s, 0, "weapon_m61", &placed );
	SetGrenadeCount( s, 0, Slot::Explosive, 2 );
	s.profiles[0].loadouts[1].slot[(int)Slot::Primary] = "weapon_awp";
	s.profiles[0].loadouts[1].slot[(int)Slot::Armor] = "item_kevlar";
	s.profiles[0].loadouts[1].packs[0] = 1;
	s.profiles[0].loadouts[1].packs[2] = 2;
	s.profiles[0].selectedLoadout = 1;
	const tl::ProfileSet set = tl::SetOf( s.profiles[0] );
	const Profile back = tl::ProfileFromWires( set );
	Check( tl::SameSet( tl::SetOf( back ), set ) && tl::SetOf( back ).selected == 1, "P15da.2 rebuild: the rebuilt profile has the same 3 wires and the selected tab" );
	Check( back.name == tl::kLockedProfileName && back.name == "Previous profile (locked on this map)", "P15da.2 rebuild: the name" );
	Check( back.loadouts[0].slot[(int)Slot::Explosive] == "weapon_m61" && back.loadouts[0].count[(int)Slot::Explosive] == 2 && back.loadouts[1].packs[2] == 2 && back.loadouts[1].slot[(int)Slot::Armor] == "item_kevlar", "P15da.2 rebuild: grenade counts, packs and armour come back" );
	tl::ProfileSet empty;
	tl::Clear( empty );
	Check( tl::SetIsEmpty( empty ) && !tl::SetIsEmpty( set ) && tl::ProfileFromWires( empty ).loadouts[0].slot[(int)Slot::Primary].empty(), "P15da.2 rebuild: an empty set (a player with no profile) is recognised and rebuilds to empty loadouts" );
	tl::ProfileSet v3 = set;
	snprintf( v3.wire[2], sizeof( v3.wire[2] ), "3,ak47,glock18,knife,m61,flashbang,,1,1" );
	Check( tl::ProfileFromWires( v3 ).loadouts[2].slot[(int)Slot::Primary] == "weapon_ak47", "P15da.2 rebuild: an older wire version is read" );
}

void TestPickerRows( void )
{
	using namespace tf_loadout_profile;
	const Profile a = MkProfile( "Alpha", "weapon_ak47", "weapon_glock18" );
	Profile over = MkProfile( "Over", "weapon_awp", "weapon_deagle" );
	over.loadouts[1].slot[(int)Slot::Primary] = "weapon_awp";
	over.loadouts[1].slot[(int)Slot::Secondary] = "weapon_coltpython";
	over.loadouts[1].slot[(int)Slot::Explosive] = "weapon_m61";
	over.loadouts[1].slot[(int)Slot::Armor] = "item_assaultsuit";
	const unsigned inUse = tl::SetTag( tl::SetOf( a ));
	tl::PickerRow r = tl::PickerRowFor( a, inUse );
	Check( r.inUse && !r.pickable && !strcmp( r.note, "In use" ), "P15da.2 picker: the profile in use is marked and not pickable (AC7)" );
	r = tl::PickerRowFor( over, inUse );
	Check( !r.pickable && !r.inUse && !strncmp( r.note, "Invalid: Loadout 2: ", 20 ) && strstr( r.note, "over 10 points" ), "P15da.2 picker: an over-budget loadout greys the profile with its reason" );
	const Profile ok = MkProfile( "Other", "weapon_m4a1", "weapon_hkusp" );
	r = tl::PickerRowFor( ok, inUse );
	Check( r.pickable && !r.inUse && !r.note[0], "P15da.2 picker: another valid profile is pickable" );
	r = tl::PickerRowFor( ok, 0 );
	Check( r.pickable, "P15da.2 picker: with no set registered (tag 0) nothing is in use" );
	Check( !tl::PickerRowFor( a, inUse ).pickable, "P15da.2 picker: the only profile being in use leaves nothing pickable" );
}

void TestPreviewLines( void )
{
	using namespace tf_loadout_profile;
	Store s;
	CreateProfile( s, "Full" );
	Slot placed;
	PlaceWeapon( s, 0, "weapon_ak47", &placed );
	PlaceWeapon( s, 0, "weapon_glock18", &placed );
	PlaceWeapon( s, 0, "weapon_m61", &placed );
	SetGrenadeCount( s, 0, Slot::Explosive, 2 );
	PlaceWeapon( s, 0, "item_kevlar", &placed );
	Profile p = s.profiles[0];
	p.loadouts[0].packs[2] = 2;	// a hand-built loadout (over the 10 points: the preview does not judge)
	char a[200], b[200];
	tl::PreviewLine( p, 0, 0, a, sizeof( a ));
	tl::PreviewLine( p, 0, 1, b, sizeof( b ));
	Check( !strcmp( a, "Loadout 1 (selected): Primary AK-47 | Secondary Glock 18" ), "P15da.2 preview: part 0 names the primary and secondary and marks the selected loadout" );
	Check( !strcmp( b, "Explosive 2 x M61 | Flashbang none | Armor Kevlar | Packs 2 x 5.56 NATO" ), "P15da.2 preview: part 1 has the grenades (count), flashbang none, armour and packs" );
	tl::PreviewLine( p, 1, 0, a, sizeof( a ));
	tl::PreviewLine( p, 1, 1, b, sizeof( b ));
	Check( !strcmp( a, "Loadout 2: Primary none | Secondary none" ) && !strcmp( b, "Explosive none | Flashbang none | Armor none | Packs none" ), "P15da.2 preview: an empty loadout shows none everywhere, no mark" );
	p.loadouts[2].slot[(int)Slot::Melee] = "weapon_knife";
	p.loadouts[2].slot[(int)Slot::Primary] = "weapon_zzz_future";
	tl::PreviewLine( p, 2, 0, a, sizeof( a ));
	Check( !strstr( a, "Melee" ) && strstr( a, "Primary weapon_zzz_future" ), "P15da.2 preview: the knife is not listed; an unknown stored name is shown as stored" );
	p.loadouts[2].slot[(int)Slot::Melee] = "weapon_zzz_blade";
	tl::PreviewLine( p, 2, 0, a, sizeof( a ));
	Check( strstr( a, "| Melee weapon_zzz_blade" ) != nullptr, "P15da.2 preview: a melee weapon that is not the knife is listed" );
	Check( tl::PreviewLine( p, 5, 0, a, sizeof( a )) == 0 && !a[0] && tl::PreviewLine( p, 0, 0, nullptr, 10 ) == 0, "P15da.2 preview: a bad loadout or buffer gives nothing" );
	char tiny[12];
	tl::PreviewLine( p, 0, 0, tiny, sizeof( tiny ));
	Check( strlen( tiny ) < sizeof( tiny ), "P15da.2 preview: a small buffer is cut, terminated" );
	char t[120];
	tl::ConfirmTitle( "Raid", 2, t, sizeof( t ));
	Check( !strcmp( t, "Change to Raid? 2 changes left on this map" ), "P15da.2 confirm: plural" );
	tl::ConfirmTitle( "Raid", 1, t, sizeof( t ));
	Check( !strcmp( t, "Change to Raid? 1 change left on this map" ), "P15da.2 confirm: singular" );
}

#include "tf_loadout_variant_selftest.inc"
#include "tf_loadout_variant_pages_selftest.inc"

void LoadoutSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestMagazineTable();
	TestSpareRoundFloors();
	TestGunRowSpare();
	TestMagazineTableCoversGuns();
	TestMagazineSizesAgree();
	TestAmmoCap();
	TestLoadoutCatalogue();
	TestLoadoutCatalogueCoversRegistry();
	TestLoadoutWireParse();
	TestLoadoutWireRoundTrip();
	TestLoadoutUserInfoKey();
	TestLoadoutFullCarry();
	TestLoadoutProfileJson();
	TestLoadoutProfileOps();
	TestLoadoutFilter();
	TestLoadoutScrollModel();
	TestLoadoutFitText();
	TestLoadoutUnreadableKeep();
	TestLoadoutTwoWriters();
	TestLoadoutMenuModelFlow();
	TestLoadoutWeaponAction();
	TestLoadoutChangeRule();
	TestLoadoutChangeCooldown();
	TestLoadoutVerdictText();
	TestLoadoutUiState();
	TestBOpensScreen();
	TestLoadoutTabKeys();
	TestMeleeCatalogue();
	TestMeleeProfile();
	TestPickInHand();
	TestMapRule();
	TestLoadoutArmorCatalogue();
	TestLoadoutArmorWire();
	TestLoadoutArmorProfile();
	TestLoadoutArmorMapRule();
	TestLoadoutGrenadeCountWire();
	TestLoadoutGrenadeCountProfile();
	TestLoadoutCosts();
	TestLoadoutCostSum();
	TestLoadoutValidate();
	TestLoadoutTryPlace();
	TestLoadoutProfileValidity();
	TestLoadoutPointsBar();
	TestLoadoutRetired();
	TestLoadoutRetiredAug();
	TestAmmoPackTable();
	TestAmmoPackCoversGuns();
	TestAmmoPackHelpers();
	TestLoadoutPackWire();
	TestLoadoutPackCost();
	TestLoadoutPackProfile();
	TestPackCardRules();
	TestProfileRequestParse();
	TestProfileDecideOrder();
	TestProfileSetCompare();
	TestProfileSetAttach();	// P15db.1
	TestProfileSetTag();
	TestProfileIdentity();
	TestProfileNoteTexts();
	TestProfileUiState();
	TestChangeButton();
	TestFindViewProfile();
	TestProfileFromWires();
	TestPickerRows();
	tv::TestVariantSuite();	// P15db.2
	tvp::TestVariantPagesSuite();	// P15db.3
	TestPreviewLines();
	gEngfuncs.Con_Printf( "tf_loadout_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_Loadout_RegisterSelfTest( void )
{
	gEngfuncs.pfnAddCommand( "tf_loadout_selftest", LoadoutSelfTest_f );
}

#endif // TF_DEV_TESTS
