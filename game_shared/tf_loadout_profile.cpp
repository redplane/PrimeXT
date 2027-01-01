/*
tf_loadout_profile.cpp - Tactical Force P15aq.1: see tf_loadout_profile.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_loadout_profile.h"
#include "weapons/tf_magazines.h"
#include "weapons/tf_ammo_packs.h"
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <array>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define TFLP_MKDIR( d ) _mkdir( d )
#else
#include <sys/stat.h>
#define TFLP_MKDIR( d ) mkdir( d, 0755 )
#endif

namespace tf_loadout_profile
{
using tf_loadout_choice::Slot;
using tf_loadout_choice::kSlotCount;

namespace
{
bool EqualNoCase( const std::string &a, const std::string &b )
{
	if( a.size() != b.size())
		return false;
	for( size_t i = 0; i < a.size(); i++ )
		if( tolower( (unsigned char)a[i] ) != tolower( (unsigned char)b[i] ))
			return false;
	return true;
}

NameCheck CheckName( const Store &s, const char *name, int ignoreIndex )
{
	if( !name || !*name )
		return NameCheck::Empty;
	const size_t len = strlen( name );
	if( len > (size_t)kNameMax )
		return NameCheck::TooLong;
	for( size_t i = 0; i < len; i++ )
	{
		const unsigned char c = (unsigned char)name[i];
		if( c < 0x20 || c == 0x7f || c == '"' || c == '\\' )
			return NameCheck::BadChar;
	}
	for( int i = 0; i < (int)s.profiles.size(); i++ )
		if( i != ignoreIndex && EqualNoCase( s.profiles[i].name, name ))
			return NameCheck::Duplicate;
	return NameCheck::Ok;
}

bool IsGunSlot( int slot ) { return slot >= 0 && slot < tf_loadout_choice::kAttachSlots; }

// P15db.2: a variant never outlives the gun it was chosen for
void ResetVariant( Loadout &l, int slot )
{
	if( !IsGunSlot( slot ))
		return;
	l.variant[slot].clear();
	l.attach[slot] = tf_weapon_attach::Mounted();
}

bool IsDefaultName( const char *name ) { return !name || !*name || EqualNoCase( name, "default" ); }

const char *FieldName( int slot ) { return tf_loadout_choice::SlotName( (Slot)slot ); }
}

bool EnsureMelee( Loadout &l )
{
	std::string &m = l.slot[(int)Slot::Melee];
	if( !m.empty())
		return false;
	m = tf_loadout_choice::kDefaultMeleeClassname;
	return true;
}

int EnsureMeleeAll( Store &s )
{
	int n = 0;
	for( Profile &p : s.profiles )
		for( int l = 0; l < kLoadouts; l++ )
			if( EnsureMelee( p.loadouts[l] ))
				n++;
	return n;
}

int RenameRetiredAll( Store &s )
{
	int n = 0;
	// P15db.2: the variants of a retired class move to its replacement (after the replacement's own list; the checks of ParseJson apply afterwards)
	for( size_t i = 0; i < s.variants.size(); )
	{
		const char *to = tf_loadout_choice::ReplacementFor( s.variants[i].first.c_str());
		if( !to )
		{
			i++;
			continue;
		}
		std::vector<Variant> moved = s.variants[i].second;
		s.variants.erase( s.variants.begin() + i );
		bool merged = false;
		for( auto &pr : s.variants )
			if( pr.first == to )
			{
				pr.second.insert( pr.second.end(), moved.begin(), moved.end());
				merged = true;
			}
		if( !merged )
			s.variants.push_back( std::make_pair( std::string( to ), moved ));
	}
	for( Profile &p : s.profiles )
		for( int l = 0; l < kLoadouts; l++ )
			for( int sl = 0; sl < kSlotCount; sl++ )
			{
				std::string &name = p.loadouts[l].slot[sl];
				const char *to = name.empty() ? nullptr : tf_loadout_choice::ReplacementFor( name.c_str());
				if( !to )
					continue;
				name = to;
				n++;
			}
	return n;
}

int RelocateMisplacedAll( Store &s )
{
	int n = 0;
	for( Profile &p : s.profiles )
		for( int l = 0; l < kLoadouts; l++ )
			for( int sl = 0; sl < kSlotCount; sl++ )
			{
				std::string &name = p.loadouts[l].slot[sl];
				if( name.empty())
					continue;
				const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( name.c_str());
				if( !c || (int)c->slot == sl )
					continue;		// unknown name: kept; right slot: nothing to do
				p.loadouts[l].slot[(int)c->slot] = name;
				name.clear();
				{	// P15db.2: the variant name goes with the gun (a non-gun slot has none)
					const std::string v = IsGunSlot( sl ) ? p.loadouts[l].variant[sl] : std::string();
					ResetVariant( p.loadouts[l], sl );
					ResetVariant( p.loadouts[l], (int)c->slot );
					if( IsGunSlot( (int)c->slot ))
						p.loadouts[l].variant[(int)c->slot] = v;
				}
				n++;
			}
	return n;
}

LoadReport ParseJson( const char *text, Store &out )
{
	LoadReport rep;
	out = Store();
	if( !text )
	{
		rep.result = LoadResult::Unreadable;
		rep.detail = "no data";
		return rep;
	}
	rapidjson::Document doc;
	doc.Parse( text );
	if( doc.HasParseError() || !doc.IsObject())
	{
		rep.result = LoadResult::Unreadable;
		rep.detail = "not a JSON object";
		return rep;
	}
	if( !doc.HasMember( "format" ) || !doc["format"].IsInt())
	{
		rep.result = LoadResult::Unreadable;
		rep.detail = "no format number";
		return rep;
	}
	if( doc["format"].GetInt() != kFormat )
	{
		rep.result = LoadResult::NewerFormat;
		rep.detail = "format " + std::to_string( doc["format"].GetInt());
		return rep;
	}
	// P15db.2 (V3): the variants of each weapon, read raw here (structure, slot and item tokens); the gun checks follow the retired rename
	if( doc.HasMember( "variants" ))
	{
		if( !doc["variants"].IsObject())
			rep.droppedVariants++;
		else
			for( auto it = doc["variants"].MemberBegin(); it != doc["variants"].MemberEnd(); ++it )
			{
				if( !it->value.IsArray())
				{
					rep.droppedVariants++;
					continue;
				}
				std::vector<Variant> list;
				for( const auto &ev : it->value.GetArray())
				{
					if( !ev.IsObject() || !ev.HasMember( "name" ) || !ev["name"].IsString() || !ev.HasMember( "attachments" ) || !ev["attachments"].IsObject())
					{
						rep.droppedVariants++;
						continue;
					}
					Variant v;
					v.name = ev["name"].GetString();
					bool bad = false;
					for( auto at = ev["attachments"].MemberBegin(); at != ev["attachments"].MemberEnd(); ++at )
					{
						int kind = -1;
						for( int k = 0; k < tf_weapon_attach::kSlotKinds; k++ )
							if( !strcmp( at->name.GetString(), tf_weapon_attach::SlotToken( (tf_weapon_attach::SlotKind)k )))
								kind = k;
						const tf_weapon_attach::Item *item = at->value.IsString() ? tf_weapon_attach::FindItemByToken( at->value.GetString()) : nullptr;
						if( kind < 0 || !item || (int)item->slot != kind )
						{
							bad = true;
							break;
						}
						v.attach.item[kind] = item->id;
					}
					if( bad )
					{
						rep.droppedVariants++;
						continue;
					}
					list.push_back( v );
				}
				bool merged = false;
				for( auto &pr : out.variants )
					if( pr.first == it->name.GetString())
					{
						pr.second.insert( pr.second.end(), list.begin(), list.end());
						merged = true;
					}
				if( !merged )
					out.variants.push_back( std::make_pair( std::string( it->name.GetString()), list ));
			}
	}
	std::vector<std::array<int, kLoadouts * 2>> legacy;	// P15cu.7: the old extra-magazine counts of each profile (loadout * 2 + 0 Primary / 1 Secondary), in the order of out.profiles
	std::string selected;
	if( doc.HasMember( "selectedProfile" ) && doc["selectedProfile"].IsString())
		selected = doc["selectedProfile"].GetString();
	if( doc.HasMember( "profiles" ) && doc["profiles"].IsArray())
	{
		for( const auto &pv : doc["profiles"].GetArray())
		{
			if( !pv.IsObject() || !pv.HasMember( "name" ) || !pv["name"].IsString())
			{
				rep.droppedProfiles++;
				continue;
			}
			if( (int)out.profiles.size() >= kMaxProfiles )
			{
				rep.droppedProfiles++;
				continue;
			}
			Store probe = out;
			if( CheckName( probe, pv["name"].GetString(), -1 ) != NameCheck::Ok )
			{
				rep.droppedProfiles++;
				continue;
			}
			Profile p;
			legacy.push_back( std::array<int, kLoadouts * 2>());
			legacy.back().fill( 0 );
			p.name = pv["name"].GetString();
			int sel = 1;
			if( pv.HasMember( "selectedLoadout" ) && pv["selectedLoadout"].IsInt())
				sel = pv["selectedLoadout"].GetInt();
			p.selectedLoadout = ( sel >= 1 && sel <= kLoadouts ) ? sel - 1 : 0;
			if( pv.HasMember( "loadouts" ) && pv["loadouts"].IsArray())
			{
				int li = 0;
				for( const auto &lv : pv["loadouts"].GetArray())
				{
					if( li >= kLoadouts )
						break;
					if( lv.IsObject())
						for( int s = 0; s < kSlotCount; s++ )
							if( lv.HasMember( FieldName( s )) && lv[FieldName( s )].IsString())
								p.loadouts[li].slot[s] = lv[FieldName( s )].GetString();
						if( lv.IsObject())	// P15db.2: the variant each gun slot uses (resolved against the list below)
							for( int g = 0; g < tf_loadout_choice::kAttachSlots; g++ )
							{
								const char *vkey = g == 0 ? "primaryVariant" : "secondaryVariant";
								if( lv.HasMember( vkey ) && lv[vkey].IsString())
									p.loadouts[li].variant[g] = lv[vkey].GetString();
							}
						// P15bv.4: the grenade counts ("explosiveCount", "flashCount"): missing -> 1 (Q-OLDCOUNT, human 2026-12-16); a stored number is kept (1..99) so a hand-edited 12 shows up and is refused by the server, never silently changed
						for( int g = 0; g < 2; g++ )
						{
							const int s = g == 0 ? (int)Slot::Explosive : (int)Slot::Flash;
							const char *key = g == 0 ? "explosiveCount" : "flashCount";
							int n = tf_loadout_choice::kDefaultGrenadeCount;
							if( lv.IsObject() && lv.HasMember( key ) && lv[key].IsInt())
								n = lv[key].GetInt();
							p.loadouts[li].count[s] = n < 1 ? 1 : ( n > 99 ? 99 : n );
						}
						// P15cu.7: the ammunition packs ("ammoPacks": { "556nato": 3 }): an entry with an unknown type or a value that is not an integer 0..kMaxPacksPerType is dropped
						// (counted), the rest loads. The old P15cr.3 keys ("primaryMags", "secondaryMags") are kept aside and converted to packs once the slots are final (below).
						if( lv.IsObject() && lv.HasMember( "ammoPacks" ) && lv["ammoPacks"].IsObject())
							for( auto it = lv["ammoPacks"].MemberBegin(); it != lv["ammoPacks"].MemberEnd(); ++it )
							{
								const int type = tf_ammo_packs::IndexOf( it->name.GetString());
								if( type < 0 || !it->value.IsInt() || it->value.GetInt() < 0 || it->value.GetInt() > tf_ammo_packs::kMaxPacksPerType )
								{
									rep.rejectedPacks++;
									continue;
								}
								p.loadouts[li].packs[type] = it->value.GetInt();
							}
						for( int m = 0; m < 2; m++ )
						{
							const char *key = m == 0 ? "primaryMags" : "secondaryMags";
							int n = 0;
							if( lv.IsObject() && lv.HasMember( key ) && lv[key].IsInt())
								n = lv[key].GetInt();
							legacy.back()[li * 2 + m] = n < 0 ? 0 : ( n > 99 ? 99 : n );
						}
					li++;
				}
			}
			out.profiles.push_back( p );
		}
	}
	rep.renamedSlots = RenameRetiredAll( out );		// P15bw.1: before the relocation
	{	// P15db.2: the gun checks of every variant (AC5): an attachment the gun does not take, no attachment, a bad or duplicate name, past the 10th of a gun
		for( auto &pr : out.variants )
		{
			std::vector<Variant> kept;
			for( const Variant &v : pr.second )
			{
				bool ok = !tf_weapon_attach::IsEmpty( v.attach ) && tf_loadout_choice::CheckVariantName( v.name.c_str()) == tf_loadout_choice::VariantName::Ok;
				for( int k = 0; ok && k < tf_weapon_attach::kSlotKinds; k++ )
					if( v.attach.item[k] != tf_weapon_attach::ItemId::None && !tf_weapon_attach::Supports( pr.first.c_str(), v.attach.item[k] ))
						ok = false;
				for( const Variant &o : kept )
					if( ok && EqualNoCase( o.name, v.name ))
						ok = false;
				if( ok && (int)kept.size() >= kMaxVariantsPerWeapon )
					ok = false;
				if( ok )
					kept.push_back( v );
				else
					rep.droppedVariants++;
			}
			pr.second = kept;
		}
		for( size_t i = 0; i < out.variants.size(); )
			if( out.variants[i].second.empty())
				out.variants.erase( out.variants.begin() + i );
			else
				i++;
	}
	rep.movedSlots = RelocateMisplacedAll( out );		// P15bn.1: before the knife fill
	rep.filledMelee = EnsureMeleeAll( out );
	// P15cu.7: the old extra magazines become packs of the type of the gun now stored in the Primary / Secondary slot (at least the same rounds, rounded up)
	for( int pi = 0; pi < (int)out.profiles.size() && pi < (int)legacy.size(); pi++ )
		for( int l = 0; l < kLoadouts; l++ )
			for( int m = 0; m < 2; m++ )
			{
				const int n = legacy[pi][l * 2 + m];
				if( n <= 0 )
					continue;
				rep.convertedMags++;
				tf_ammo_packs::ConvertExtraMags( out.profiles[pi].loadouts[l].slot[m == 0 ? (int)Slot::Primary : (int)Slot::Secondary].c_str(), n, out.profiles[pi].loadouts[l].packs );
			}
	rep.variantFallbacks = ResolveVariants( out );
	out.selectedProfile = out.profiles.empty() ? -1 : 0;
	for( int i = 0; i < (int)out.profiles.size(); i++ )
		if( out.profiles[i].name == selected )
			out.selectedProfile = i;
	return rep;
}

std::string ToJson( const Store &store )
{
	rapidjson::Document doc;
	doc.SetObject();
	auto &al = doc.GetAllocator();
	doc.AddMember( "format", kFormat, al );
	const bool hasSel = store.selectedProfile >= 0 && store.selectedProfile < (int)store.profiles.size();
	doc.AddMember( "selectedProfile", rapidjson::Value( hasSel ? store.profiles[store.selectedProfile].name.c_str() : "", al ), al );
	if( !store.variants.empty())	// P15db.2: a file with no variants is written exactly as before
	{
		rapidjson::Value vs( rapidjson::kObjectType );
		for( const auto &pr : store.variants )
		{
			rapidjson::Value arr( rapidjson::kArrayType );
			for( const Variant &v : pr.second )
			{
				rapidjson::Value ev( rapidjson::kObjectType ), at( rapidjson::kObjectType );
				ev.AddMember( "name", rapidjson::Value( v.name.c_str(), al ), al );
				for( int k = 0; k < tf_weapon_attach::kSlotKinds; k++ )
					if( const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( v.attach.item[k] ))
						at.AddMember( rapidjson::Value( tf_weapon_attach::SlotToken( (tf_weapon_attach::SlotKind)k ), al ), rapidjson::Value( it->token, al ), al );
				ev.AddMember( "attachments", at, al );
				arr.PushBack( ev, al );
			}
			vs.AddMember( rapidjson::Value( pr.first.c_str(), al ), arr, al );
		}
		doc.AddMember( "variants", vs, al );
	}
	rapidjson::Value profiles( rapidjson::kArrayType );
	for( const Profile &p : store.profiles )
	{
		rapidjson::Value pv( rapidjson::kObjectType );
		pv.AddMember( "name", rapidjson::Value( p.name.c_str(), al ), al );
		pv.AddMember( "selectedLoadout", p.selectedLoadout + 1, al );
		rapidjson::Value lds( rapidjson::kArrayType );
		for( int l = 0; l < kLoadouts; l++ )
		{
			rapidjson::Value lv( rapidjson::kObjectType );
			for( int s = 0; s < kSlotCount; s++ )
				lv.AddMember( rapidjson::Value( FieldName( s ), al ), rapidjson::Value( p.loadouts[l].slot[s].c_str(), al ), al );
			for( int g = 0; g < tf_loadout_choice::kAttachSlots; g++ )	// P15db.2: only a variant that is not the Default
				if( !p.loadouts[l].variant[g].empty())
					lv.AddMember( rapidjson::Value( g == 0 ? "primaryVariant" : "secondaryVariant", al ), rapidjson::Value( p.loadouts[l].variant[g].c_str(), al ), al );
			// P15bv.4: the counts, only for a filled grenade slot
			if( !p.loadouts[l].slot[(int)Slot::Explosive].empty())
				lv.AddMember( "explosiveCount", p.loadouts[l].count[(int)Slot::Explosive] > 0 ? p.loadouts[l].count[(int)Slot::Explosive] : tf_loadout_choice::kDefaultGrenadeCount, al );
			if( !p.loadouts[l].slot[(int)Slot::Flash].empty())
				lv.AddMember( "flashCount", p.loadouts[l].count[(int)Slot::Flash] > 0 ? p.loadouts[l].count[(int)Slot::Flash] : tf_loadout_choice::kDefaultGrenadeCount, al );
			{	// P15cu.7: the ammunition packs, only the types with a pack (a file with none stays free of the key); the old primaryMags / secondaryMags are never written again
				rapidjson::Value pk( rapidjson::kObjectType );
				for( int t = 0; t < tf_ammo_packs::kTypes; t++ )
					if( p.loadouts[l].packs[t] > 0 )
						pk.AddMember( rapidjson::Value( tf_ammo_packs::At( t ).ammo, al ), p.loadouts[l].packs[t], al );
				if( pk.MemberCount() > 0 )
					lv.AddMember( "ammoPacks", pk, al );
			}
			lds.PushBack( lv, al );
		}
		pv.AddMember( "loadouts", lds, al );
		profiles.PushBack( pv, al );
	}
	doc.AddMember( "profiles", profiles, al );
	rapidjson::StringBuffer sb;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> w( sb );
	doc.Accept( w );
	return sb.GetString();
}

bool Directory( std::string &out )
{
	const char *d = getenv( kDirEnv );
	if( d && *d )
	{
		out = d;
		return true;
	}
	const char *a = getenv( "APPDATA" );
	if( a && *a )
	{
		out = std::string( a ) + "\\TacticalForce";
		return true;
	}
	return false;
}

static std::string Join( const std::string &dir, const char *file )
{
	if( !dir.empty() && dir.back() != '\\' && dir.back() != '/' )
		return dir + "\\" + file;
	return dir + file;
}

LoadReport LoadFile( const std::string &dir, Store &out )
{
	out = Store();
	LoadReport rep;
	FILE *f = fopen( Join( dir, kFileName ).c_str(), "rb" );
	if( !f )
	{
		rep.result = LoadResult::Missing;
		rep.detail = "no file";
		return rep;
	}
	std::string text;
	char buf[4096];
	size_t n;
	while(( n = fread( buf, 1, sizeof( buf ), f )) > 0 )
		text.append( buf, n );
	fclose( f );
	return ParseJson( text.c_str(), out );
}

SaveResult SaveFile( const std::string &dir, const Store &store, bool keepUnreadableCopy, std::string *keptAs )
{
	if( dir.empty())
		return SaveResult::CannotCreateDir;
	// create the folder (and its parent)
	std::string d = dir;
	for( size_t i = 1; i < d.size(); i++ )
		if(( d[i] == '\\' || d[i] == '/' ) && d[i - 1] != ':' )
			TFLP_MKDIR( d.substr( 0, i ).c_str());
	TFLP_MKDIR( d.c_str());

	const std::string path = Join( dir, kFileName );
	const std::string tmp = path + ".tmp";
	if( keepUnreadableCopy )
	{
		if( FILE *e = fopen( path.c_str(), "rb" ))
		{
			fclose( e );
			char stamp[32] = "";
			const time_t now = time( nullptr );
			if( const struct tm *lt = localtime( &now ))
				strftime( stamp, sizeof( stamp ), "%Y%m%d-%H%M%S", lt );
			const std::string copy = Join( dir, ( std::string( "loadouts.unreadable-" ) + stamp + ".json" ).c_str());
			remove( copy.c_str());
			if( !rename( path.c_str(), copy.c_str()) && keptAs )
				*keptAs = copy;
		}
	}
	FILE *f = fopen( tmp.c_str(), "wb" );
	if( !f )
		return SaveResult::CannotWrite;
	const std::string text = ToJson( store );
	const bool ok = fwrite( text.data(), 1, text.size(), f ) == text.size();
	fclose( f );
	if( !ok )
	{
		remove( tmp.c_str());
		return SaveResult::CannotWrite;
	}
	remove( path.c_str());
	if( rename( tmp.c_str(), path.c_str()))
		return SaveResult::CannotWrite;
	return SaveResult::Ok;
}

NameCheck CreateProfile( Store &s, const char *name )
{
	if( (int)s.profiles.size() >= kMaxProfiles )
		return NameCheck::TooMany;
	const NameCheck c = CheckName( s, name, -1 );
	if( c != NameCheck::Ok )
		return c;
	Profile p;
	p.name = name;
	for( int l = 0; l < kLoadouts; l++ )
		EnsureMelee( p.loadouts[l] );
	s.profiles.push_back( p );
	s.selectedProfile = (int)s.profiles.size() - 1;
	return NameCheck::Ok;
}

NameCheck RenameProfile( Store &s, int index, const char *name )
{
	if( index < 0 || index >= (int)s.profiles.size())
		return NameCheck::Empty;
	const NameCheck c = CheckName( s, name, index );
	if( c != NameCheck::Ok )
		return c;
	s.profiles[index].name = name;
	return NameCheck::Ok;
}

bool DeleteProfile( Store &s, int index )
{
	if( index < 0 || index >= (int)s.profiles.size())
		return false;
	s.profiles.erase( s.profiles.begin() + index );
	if( s.profiles.empty())
		s.selectedProfile = -1;
	else if( s.selectedProfile > index )
		s.selectedProfile--;
	else if( s.selectedProfile == index )
		s.selectedProfile = ( index < (int)s.profiles.size()) ? index : index - 1;	// the next took the index, else the previous
	return true;
}

bool SelectProfile( Store &s, int index )
{
	if( index < 0 || index >= (int)s.profiles.size())
		return false;
	s.selectedProfile = index;
	return true;
}

static Profile *Selected( Store &s )
{
	if( s.selectedProfile < 0 || s.selectedProfile >= (int)s.profiles.size())
		return nullptr;
	return &s.profiles[s.selectedProfile];
}

bool SelectLoadout( Store &s, int loadout )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return false;
	p->selectedLoadout = loadout;
	return true;
}

PlaceResult PlaceWeapon( Store &s, int loadout, const char *classname, Slot *placed )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return PlaceResult::NoProfile;
	const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( classname );
	if( !c )
		return PlaceResult::NotChoosable;
	// P15bv.4: a grenade placed into an empty slot or over another type counts 1; over the same type the count stays
	const bool sameGrenade = tf_loadout_choice::IsGrenadeSlot( c->slot ) && p->loadouts[loadout].slot[(int)c->slot] == c->classname;
	p->loadouts[loadout].slot[(int)c->slot] = c->classname;
	ResetVariant( p->loadouts[loadout], (int)c->slot );	// P15db.2: a placed gun is the plain gun until EquipVariant sets a variant
	if( tf_loadout_choice::IsGrenadeSlot( c->slot ) && !sameGrenade )
		p->loadouts[loadout].count[(int)c->slot] = tf_loadout_choice::kDefaultGrenadeCount;
	if( placed )
		*placed = c->slot;
	return PlaceResult::Placed;
}

bool ClearSlot( Store &s, int loadout, Slot slot )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts || (int)slot < 0 || (int)slot >= kSlotCount )
		return false;
	if( slot == Slot::Melee )
		return false;
	p->loadouts[loadout].slot[(int)slot].clear();
	p->loadouts[loadout].count[(int)slot] = 0;
	ResetVariant( p->loadouts[loadout], (int)slot );	// P15db.2
	return true;
}

CountResult SetGrenadeCount( Store &s, int loadout, Slot slot, int count )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return CountResult::NoProfile;
	if( !tf_loadout_choice::IsGrenadeSlot( slot ))
		return CountResult::NotGrenadeSlot;
	if( p->loadouts[loadout].slot[(int)slot].empty())
		return CountResult::Empty;
	if( count < 1 || count > tf_loadout_choice::kMaxGrenadeCount )
		return CountResult::OutOfRange;
	p->loadouts[loadout].count[(int)slot] = count;
	return CountResult::Set;
}

CountResult StepGrenadeCount( Store &s, int loadout, Slot slot, int delta )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return CountResult::NoProfile;
	if( !tf_loadout_choice::IsGrenadeSlot( slot ))
		return CountResult::NotGrenadeSlot;
	if( p->loadouts[loadout].slot[(int)slot].empty())
		return CountResult::Empty;
	const int cur = p->loadouts[loadout].count[(int)slot] > 0 ? p->loadouts[loadout].count[(int)slot] : tf_loadout_choice::kDefaultGrenadeCount;
	if( delta > 0 && cur + delta <= tf_loadout_choice::kMaxGrenadeCount )	// P15bv.5: "+" never takes the loadout over the budget
	{
		Loadout trial = p->loadouts[loadout];
		trial.count[(int)slot] = cur + delta;
		if( LoadoutCost( trial ) > tf_loadout_choice::kBudget )
			return CountResult::OverBudget;
	}
	return SetGrenadeCount( s, loadout, slot, cur + delta );
}

CountResult StepPacks( Store &s, int loadout, int type, int delta )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return CountResult::NoProfile;
	if( type < 0 || type >= tf_ammo_packs::kTypes )
		return CountResult::NotPackType;
	Loadout &l = p->loadouts[loadout];
	const int next = l.packs[type] + delta;
	if( next < 0 || next > tf_ammo_packs::kMaxPacksPerType )
		return CountResult::OutOfRange;
	if( delta > 0 )	// "+" never takes the loadout over the budget
	{
		Loadout trial = l;
		trial.packs[type] = next;
		if( LoadoutCost( trial ) > tf_loadout_choice::kBudget )
			return CountResult::OverBudget;
	}
	l.packs[type] = next;
	return CountResult::Set;
}

unsigned LoadoutMarks( const Profile &p, const char *classname )
{
	unsigned bits = 0;
	if( !classname || !*classname )
		return 0;
	for( int l = 0; l < kLoadouts; l++ )
		for( int s = 0; s < kSlotCount; s++ )
			if( p.loadouts[l].slot[s] == classname )
				bits |= 1u << l;
	return bits;
}

std::string WireForSelected( const Store &s )
{
	if( s.selectedProfile < 0 || s.selectedProfile >= (int)s.profiles.size())
		return "";
	const Profile &p = s.profiles[s.selectedProfile];
	return WireForLoadout( p, ( p.selectedLoadout >= 0 && p.selectedLoadout < kLoadouts ) ? p.selectedLoadout : 0 );
}

// the catalogue loadout a stored loadout means (unknown or misplaced names are left out, like the wire does; a grenade slot with no count counts 1)
static tf_loadout_choice::Loadout ToChoice( const Loadout &l )
{
	tf_loadout_choice::Loadout out = {};
	for( int i = 0; i < kSlotCount; i++ )
	{
		const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( l.slot[i].c_str());
		if( c && (int)c->slot == i )
		{
			out.slot[i] = c;
			out.count[i] = tf_loadout_choice::IsGrenadeSlot( c->slot ) ? ( l.count[i] > 0 ? l.count[i] : tf_loadout_choice::kDefaultGrenadeCount ) : 1;
		}
	}
	for( int t = 0; t < tf_loadout_choice::kPackTypes; t++ )
		out.packs[t] = l.packs[t];
	for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )	// P15db.2: the attachments of a gun that is there
		if( out.slot[k] )
			out.attach[k] = l.attach[k];
	return out;
}

int LoadoutCost( const Loadout &l )
{
	return tf_loadout_choice::LoadoutCost( ToChoice( l ));
}

int SlotCostOf( const Loadout &l, tf_loadout_choice::Slot slot )
{
	return tf_loadout_choice::SlotCost( ToChoice( l ), slot );
}

std::string WireForLoadout( const Profile &p, int loadout )
{
	if( loadout < 0 || loadout >= kLoadouts )
		return "";
	const Loadout &l = p.loadouts[loadout];
	tf_loadout_choice::Loadout out = {};
	for( int i = 0; i < kSlotCount; i++ )
	{
		const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( l.slot[i].c_str());
		if( c && (int)c->slot == i )
		{
			out.slot[i] = c;
			out.count[i] = tf_loadout_choice::IsGrenadeSlot( c->slot ) ? ( l.count[i] > 0 ? l.count[i] : tf_loadout_choice::kDefaultGrenadeCount ) : 1;
		}
	}
	for( int t = 0; t < tf_loadout_choice::kPackTypes; t++ )
		out.packs[t] = l.packs[t];
	for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )	// P15db.2: the wire is v6 when an attachment is set (BuildWire)
		if( out.slot[k] )
			out.attach[k] = l.attach[k];
	char buf[128];
	if( tf_loadout_choice::BuildWire( out, buf, sizeof( buf )) < 0 )
		return "";
	return buf;
}

ProfileCheck ProfileValidity( const Profile &p )
{
	ProfileCheck pc;
	memset( &pc, 0, sizeof( pc ));
	pc.loadout = -1;
	for( int i = 0; i < kLoadouts; i++ )
	{
		// the rule of the server: the loadout's wire, parsed and validated; the knife the server adds costs nothing
		const tf_loadout_choice::Validity v = tf_loadout_choice::Validate( tf_loadout_choice::ParseWire( WireForLoadout( p, i ).c_str(), nullptr ));
		if( v.kind != tf_loadout_choice::ValidityKind::Valid )
		{
			pc.loadout = i;
			pc.validity = v;
			return pc;
		}
	}
	return pc;
}

static PlaceResult TryPlaceImpl( Store &s, int loadout, const char *classname, const Variant *var, Slot *placed, int *costAfter )
{
	Profile *p = Selected( s );
	if( !p || loadout < 0 || loadout >= kLoadouts )
		return PlaceResult::NoProfile;
	const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( classname );
	if( !c )
		return PlaceResult::NotChoosable;
	Loadout trial = p->loadouts[loadout];
	const bool sameGrenade = tf_loadout_choice::IsGrenadeSlot( c->slot ) && trial.slot[(int)c->slot] == c->classname;
	trial.slot[(int)c->slot] = c->classname;
	ResetVariant( trial, (int)c->slot );
	if( var && IsGunSlot( (int)c->slot ))
		trial.attach[(int)c->slot] = var->attach;
	if( tf_loadout_choice::IsGrenadeSlot( c->slot ) && !sameGrenade )
		trial.count[(int)c->slot] = tf_loadout_choice::kDefaultGrenadeCount;
	const int cost = LoadoutCost( trial );
	if( costAfter )
		*costAfter = cost;
	if( cost > tf_loadout_choice::kBudget && cost > LoadoutCost( p->loadouts[loadout] ))	// a placement that does not raise an already over-budget (old) loadout is never refused
		return PlaceResult::OverBudget;
	const PlaceResult r = PlaceWeapon( s, loadout, classname, placed );
	if( r == PlaceResult::Placed && var && IsGunSlot( (int)c->slot ))
	{
		p->loadouts[loadout].variant[(int)c->slot] = var->name;
		p->loadouts[loadout].attach[(int)c->slot] = var->attach;
	}
	return r;
}

PlaceResult TryPlace( Store &s, int loadout, const char *classname, Slot *placed, int *costAfter )
{
	return TryPlaceImpl( s, loadout, classname, nullptr, placed, costAfter );
}

// ---- P15db.2: variants ----

const char *VariantCheckText( VariantCheck c )
{
	switch( c )
	{
	case VariantCheck::Ok: return "";
	case VariantCheck::Empty: return "Name is empty";
	case VariantCheck::TooLong: return "Name is longer than 24 characters";
	case VariantCheck::BadChar: return "Name has a character that is not allowed";
	case VariantCheck::Spaces: return "Name cannot start or end with a space";
	case VariantCheck::Reserved: return "\"Default\" is reserved";
	case VariantCheck::Duplicate: return "A variant with this name exists";
	case VariantCheck::TooMany: return "10 variants at most";
	case VariantCheck::NoAttachment: return "Choose an attachment";
	case VariantCheck::NotSupported: return "This weapon takes no attachments yet";
	case VariantCheck::NoProfile: return "Create a profile first";
	case VariantCheck::NotFound: return "Variant not found";
	case VariantCheck::IsDefault: return "The Default cannot be changed";
	}
	return "";
}

const std::vector<Variant> *VariantsOf( const Store &s, const char *classname )
{
	if( !classname )
		return nullptr;
	for( const auto &pr : s.variants )
		if( pr.first == classname )
			return &pr.second;
	return nullptr;
}

const Variant *FindVariant( const Store &s, const char *classname, const char *name )
{
	if( IsDefaultName( name ))
		return nullptr;
	const std::vector<Variant> *list = VariantsOf( s, classname );
	if( !list )
		return nullptr;
	for( const Variant &v : *list )
		if( EqualNoCase( v.name, name ))
			return &v;
	return nullptr;
}

static VariantCheck NameCheckOf( tf_loadout_choice::VariantName v )
{
	switch( v )
	{
	case tf_loadout_choice::VariantName::Ok: return VariantCheck::Ok;
	case tf_loadout_choice::VariantName::Empty: return VariantCheck::Empty;
	case tf_loadout_choice::VariantName::TooLong: return VariantCheck::TooLong;
	case tf_loadout_choice::VariantName::BadChar: return VariantCheck::BadChar;
	case tf_loadout_choice::VariantName::Spaces: return VariantCheck::Spaces;
	case tf_loadout_choice::VariantName::Reserved: return VariantCheck::Reserved;
	}
	return VariantCheck::BadChar;
}

VariantCheck CreateVariant( Store &s, const char *classname, const char *name, const tf_weapon_attach::Mounted &m )
{
	if( s.profiles.empty())
		return VariantCheck::NoProfile;
	if( !classname || !tf_weapon_attach::TakesAny( classname ))
		return VariantCheck::NotSupported;
	if( tf_weapon_attach::IsEmpty( m ))
		return VariantCheck::NoAttachment;
	for( int k = 0; k < tf_weapon_attach::kSlotKinds; k++ )
		if( m.item[k] != tf_weapon_attach::ItemId::None && !tf_weapon_attach::Supports( classname, m.item[k] ))
			return VariantCheck::NotSupported;
	const VariantCheck nc = NameCheckOf( tf_loadout_choice::CheckVariantName( name ));
	if( nc != VariantCheck::Ok )
		return nc;
	if( FindVariant( s, classname, name ))
		return VariantCheck::Duplicate;
	const std::vector<Variant> *list = VariantsOf( s, classname );
	if( list && (int)list->size() >= kMaxVariantsPerWeapon )
		return VariantCheck::TooMany;
	Variant v;
	v.name = name;
	v.attach = m;
	for( auto &pr : s.variants )
		if( pr.first == classname )
		{
			pr.second.push_back( v );
			return VariantCheck::Ok;
		}
	s.variants.push_back( std::make_pair( std::string( classname ), std::vector<Variant>( 1, v )));
	return VariantCheck::Ok;
}

VariantCheck RenameVariant( Store &s, const char *classname, const char *oldName, const char *newName )
{
	if( IsDefaultName( oldName ))
		return VariantCheck::IsDefault;
	const Variant *found = FindVariant( s, classname, oldName );
	if( !found )
		return VariantCheck::NotFound;
	const VariantCheck nc = NameCheckOf( tf_loadout_choice::CheckVariantName( newName ));
	if( nc != VariantCheck::Ok )
		return nc;
	const Variant *other = FindVariant( s, classname, newName );
	if( other && other != found )
		return VariantCheck::Duplicate;
	const std::string oldCase = found->name;
	for( auto &pr : s.variants )
		if( pr.first == classname )
			for( Variant &v : pr.second )
				if( EqualNoCase( v.name, oldCase ))
					v.name = newName;
	for( Profile &p : s.profiles )	// every loadout using it follows the new name
		for( int l = 0; l < kLoadouts; l++ )
			for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
				if( p.loadouts[l].slot[k] == classname && EqualNoCase( p.loadouts[l].variant[k], oldCase ))
					p.loadouts[l].variant[k] = newName;
	return VariantCheck::Ok;
}

VariantCheck DeleteVariant( Store &s, const char *classname, const char *name, int *fellBack )
{
	if( fellBack )
		*fellBack = 0;
	if( IsDefaultName( name ))
		return VariantCheck::IsDefault;
	const Variant *found = FindVariant( s, classname, name );
	if( !found )
		return VariantCheck::NotFound;
	const std::string oldCase = found->name;
	for( size_t i = 0; i < s.variants.size(); i++ )
		if( s.variants[i].first == classname )
		{
			std::vector<Variant> &list = s.variants[i].second;
			for( size_t j = 0; j < list.size(); j++ )
				if( EqualNoCase( list[j].name, oldCase ))
				{
					list.erase( list.begin() + j );
					break;
				}
			if( list.empty())
				s.variants.erase( s.variants.begin() + i );
			break;
		}
	int n = 0;
	for( Profile &p : s.profiles )
		for( int l = 0; l < kLoadouts; l++ )
			for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
				if( p.loadouts[l].slot[k] == classname && EqualNoCase( p.loadouts[l].variant[k], oldCase ))
				{
					ResetVariant( p.loadouts[l], k );
					n++;
				}
	if( fellBack )
		*fellBack = n;
	return VariantCheck::Ok;
}

PlaceResult EquipVariant( Store &s, int loadout, const char *classname, const char *variantName, Slot *placed, int *costAfter )
{
	if( !Selected( s ) || loadout < 0 || loadout >= kLoadouts )
		return PlaceResult::NoProfile;
	const Variant *var = nullptr;
	if( !IsDefaultName( variantName ))
	{
		var = FindVariant( s, classname, variantName );
		if( !var )
			return PlaceResult::NotChoosable;
	}
	return TryPlaceImpl( s, loadout, classname, var, placed, costAfter );
}

int ResolveVariants( Store &s )
{
	int fallbacks = 0;
	for( Profile &p : s.profiles )
		for( int l = 0; l < kLoadouts; l++ )
			for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
			{
				Loadout &ld = p.loadouts[l];
				ld.attach[k] = tf_weapon_attach::Mounted();
				if( IsDefaultName( ld.variant[k].c_str()))
				{
					ld.variant[k].clear();
					continue;
				}
				const Variant *v = ld.slot[k].empty() ? nullptr : FindVariant( s, ld.slot[k].c_str(), ld.variant[k].c_str());
				if( !v )
				{
					ld.variant[k].clear();
					fallbacks++;
					continue;
				}
				ld.variant[k] = v->name;
				ld.attach[k] = v->attach;
			}
	return fallbacks;
}

tf_variant_names::Names NamesForLoadout( const Profile &p, int loadout )
{
	tf_variant_names::Names n;
	if( loadout < 0 || loadout >= kLoadouts )
		return n;
	for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
		snprintf( n.name[k], sizeof( n.name[k] ), "%s", p.loadouts[loadout].variant[k].c_str());
	return n;
}

static bool HasName( const tf_variant_names::Names &n ) { return n.name[0][0] || n.name[1][0]; }

bool NamesForWire( const Store &s, const char *wire, int preferTab, tf_variant_names::Names &out )
{
	out = tf_variant_names::Names();
	if( !wire || !*wire || s.selectedProfile < 0 || s.selectedProfile >= (int)s.profiles.size())
		return false;
	const Profile &p = s.profiles[s.selectedProfile];
	if( preferTab >= 0 && preferTab < kLoadouts && WireForLoadout( p, preferTab ) == wire )
	{
		out = NamesForLoadout( p, preferTab );
		return HasName( out );
	}
	for( int l = 0; l < kLoadouts; l++ )
		if( WireForLoadout( p, l ) == wire )
		{
			out = NamesForLoadout( p, l );
			return HasName( out );
		}
	return false;
}

std::vector<NameSend> NameSendsForProfile( const Profile &p )
{
	std::vector<NameSend> out;
	const int sel = p.selectedLoadout >= 0 && p.selectedLoadout < kLoadouts ? p.selectedLoadout : 0;
	for( int pass = 0; pass < 2; pass++ )
		for( int l = 0; l < kLoadouts; l++ )
		{
			if(( pass == 0 ) == ( l == sel ))
				continue;	// the selected loadout is the second pass
			NameSend ns;
			ns.names = NamesForLoadout( p, l );
			if( !HasName( ns.names ))
				continue;
			ns.wire = WireForLoadout( p, l );
			bool dup = false;
			for( const NameSend &o : out )
				dup = dup || o.wire == ns.wire;
			if( !ns.wire.empty() && !dup )
				out.push_back( ns );
		}
	return out;
}

std::vector<NameSend> NameSendsForSelected( const Store &s )
{
	std::vector<NameSend> out;
	if( s.selectedProfile < 0 || s.selectedProfile >= (int)s.profiles.size())
		return out;
	const Profile &p = s.profiles[s.selectedProfile];
	const int sel = p.selectedLoadout >= 0 && p.selectedLoadout < kLoadouts ? p.selectedLoadout : 0;
	NameSend ns;
	ns.names = NamesForLoadout( p, sel );
	ns.wire = WireForLoadout( p, sel );
	if( HasName( ns.names ) && !ns.wire.empty())
		out.push_back( ns );
	return out;
}

std::string SlotLabelWithVariant( const Loadout &l, Slot slot )
{
	const std::string &stored = l.slot[(int)slot];
	if( stored.empty())
		return "";
	const tf_loadout_choice::Choice *c = tf_loadout_choice::FindByClassname( stored.c_str());
	std::string label = c ? c->displayName : stored;
	if( IsGunSlot( (int)slot ) && !l.variant[(int)slot].empty())
		label += " (" + l.variant[(int)slot] + ")";
	return label;
}

// ---- P15db.3 ----

std::string CardMarkText( const Profile &p, const char *classname )
{
	std::string out;
	if( !classname || !*classname )
		return out;
	for( int l = 0; l < kLoadouts; l++ )
		for( int s = 0; s < kSlotCount; s++ )
			if( p.loadouts[l].slot[s] == classname )
			{
				out += out.empty() ? "Loadout " : ", ";
				out += std::to_string( l + 1 );
				if( IsGunSlot( s ) && !p.loadouts[l].variant[s].empty())
					out += " (" + p.loadouts[l].variant[s] + ")";
				break;
			}
	return out;
}

std::string VariantsPageTitle( const char *displayName )
{
	return std::string( displayName && *displayName ? displayName : "Weapon" ) + " variants";
}

CreateState CreateStateFor( const Store &s, const char *classname )
{
	if( s.profiles.empty())
		return CreateState::NoProfile;
	if( !classname || !tf_weapon_attach::TakesAny( classname ))
		return CreateState::NoSlot;
	const std::vector<Variant> *list = VariantsOf( s, classname );
	if( list && (int)list->size() >= kMaxVariantsPerWeapon )
		return CreateState::AtCap;
	return CreateState::Enabled;
}

const char *CreateStateText( CreateState c )
{
	switch( c )
	{
	case CreateState::Enabled: return "";
	case CreateState::NoProfile: return "Create a profile first";
	case CreateState::NoSlot: return "This weapon takes no attachments yet";
	case CreateState::AtCap: return "10 variants at most";
	}
	return "";
}

std::string SlotRowText( tf_weapon_attach::SlotKind slot, tf_weapon_attach::ItemId chosen )
{
	const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( chosen );
	return std::string( tf_weapon_attach::SlotLabel( slot )) + ": " + ( it ? it->displayName : "None" );
}

unsigned VariantUsedIn( const Profile &p, const char *classname, const char *variantName )
{
	unsigned bits = 0;
	if( !classname || !*classname )
		return 0;
	for( int l = 0; l < kLoadouts; l++ )
		for( int k = 0; k < tf_loadout_choice::kAttachSlots; k++ )
			if( p.loadouts[l].slot[k] == classname )
			{
				const std::string &v = p.loadouts[l].variant[k];
				if( IsDefaultName( v.c_str()) ? IsDefaultName( variantName ) : EqualNoCase( v, variantName ? variantName : "" ))
					bits |= 1u << l;
			}
	return bits;
}

bool VariantNameCharOk( int c )
{
	return tf_loadout_choice::VariantCharAllowed( c );
}

}
