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

PlaceResult TryPlace( Store &s, int loadout, const char *classname, Slot *placed, int *costAfter )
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
	if( tf_loadout_choice::IsGrenadeSlot( c->slot ) && !sameGrenade )
		trial.count[(int)c->slot] = tf_loadout_choice::kDefaultGrenadeCount;
	const int cost = LoadoutCost( trial );
	if( costAfter )
		*costAfter = cost;
	if( cost > tf_loadout_choice::kBudget && cost > LoadoutCost( p->loadouts[loadout] ))	// a placement that does not raise an already over-budget (old) loadout is never refused
		return PlaceResult::OverBudget;
	return PlaceWeapon( s, loadout, classname, placed );
}

}
