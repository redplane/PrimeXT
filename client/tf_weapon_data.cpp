/*
tf_weapon_data.cpp - Tactical Force P13l: see tf_weapon_data.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "tf_weapon_data.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_attach_ids.h"
#include "filesystem_utils.h"
#ifdef TF_DEV_TESTS
#include "weapons/tf_dev_primary.h"
#endif
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <string>
#include <vector>
#include <math.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace tf_weapon_data
{
namespace
{

std::string RelPath( const char *className ) { return std::string( "data/weapons/" ) + className + ".json"; }

void Warn( const char *className, const char *why, bool keeping )
{
	gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: %s; %s %s\n", RelPath( className ).c_str(), why, className, keeping ? "keeps its previous row" : "is not drawn on the back" );
}

struct Target { const char *className; int id; };

// P13p: every registry weapon (pistols too) and, in dev builds, the dev primary
int GroundTargets( Target *out, int maxOut )
{
	int n = 0;
	for( int i = 0; i < tf_weapon_registry::Count() && n < maxOut; i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		out[n].className = e.classname;
		out[n].id = e.weaponId;
		n++;
	}
#ifdef TF_DEV_TESTS
	if( n < maxOut ) { out[n].className = "weapon_tf_devprimary"; out[n].id = WEAPON_TF_DEVPRIMARY; n++; }
#endif
	return n;
}

int Targets( Target *out, int maxOut )
{
	int n = 0;
	for( int i = 0; i < tf_weapon_registry::Count() && n < maxOut; i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		if( e.weaponClass != tf_weapon_registry::WeaponClass::Pistol && e.weaponClass != tf_weapon_registry::WeaponClass::Equipment && e.weaponClass != tf_weapon_registry::WeaponClass::Grenade && e.weaponClass != tf_weapon_registry::WeaponClass::Melee )	// P15d: the C4 has no back row (slot 5); P15ac: nor has a grenade; P15as: nor has a melee weapon (never drawn on the back or hip)
		{
			out[n].className = e.classname;
			out[n].id = e.weaponId;
			n++;
		}
	}
#ifdef TF_DEV_TESTS
	if( n < maxOut ) { out[n].className = "weapon_tf_devprimary"; out[n].id = WEAPON_TF_DEVPRIMARY; n++; }
#endif
	return n;
}
}

bool LoadPlayerCorrection( const char *modelKey, PlayerCorrection &out )
{
	memset( &out, 0, sizeof( out ));
	if( !modelKey || !*modelKey )
		return false;
	const std::string rel = std::string( "data/players/" ) + modelKey + ".json";
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( rel.c_str(), buf ))
		return false;	// no file = no correction
	const ParseResult r = ParsePlayerCorrection( (const char *)buf.data(), buf.size(), modelKey, out );
	if( !r.ok )
		gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: %s (no back-weapon correction for this model)\n", rel.c_str(), r.error );
	return r.ok;
}

bool LoadOne( const char *className, WeaponData &out, char *error, int errorSize, bool quiet )
{
	char why[160];
	std::vector<uint8_t> buf;
	if( !fs::LoadFileToBuffer( RelPath( className ).c_str(), buf ))
	{
		snprintf( why, sizeof( why ), "missing" );
	}
	else
	{
		const ParseResult r = Parse( (const char *)buf.data(), buf.size(), className, out );
		if( r.ok )
		{
			if( r.newerVersion && !quiet )
				gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: version %d newer than %d, reading known keys\n", RelPath( className ).c_str(), out.version, kVersion );
			if( error && errorSize > 0 ) error[0] = 0;
			return true;
		}
		snprintf( why, sizeof( why ), "%s", r.error );
	}
	if( error && errorSize > 0 ) snprintf( error, errorSize, "%s", why );
	if( !quiet ) Warn( className, why, false );
	return false;
}

int LoadAll( bool keepPrevious, char *summary, int summarySize )
{
	Target targets[64];
	const int nt = Targets( targets, 64 );
	std::vector<tf_back_weapon::Placement> rows;
	int problems = 0, files = 0;
	for( int t = 0; t < nt; t++ )
	{
		WeaponData d;
		char why[160];
		if( LoadOne( targets[t].className, d, why, sizeof( why ), true ))
		{
			files++;
			if( d.version > kVersion )
				gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: version %d newer than %d, reading known keys\n", RelPath( targets[t].className ).c_str(), d.version, kVersion );
			for( int i = 0; i < d.slotCount; i++ )
			{
				tf_back_weapon::Placement p;
				memset( &p, 0, sizeof( p ));
				p.weaponId = targets[t].id;
				p.slot = d.slots[i].slot;
				for( int k = 0; k < 3; k++ ) { p.origin[k] = d.slots[i].origin[k]; p.angles[k] = d.slots[i].angles[k]; }
				rows.push_back( p );
			}
			continue;
		}
		problems++;
		bool kept = false;
		if( keepPrevious )
		{
			// a bad reload keeps the previous rows of that weapon
			for( int s = 0; s < tf_back_weapon::kBackSlots; s++ )
				if( tf_back_weapon::HasOwnPlacement( targets[t].id, s ))
				{
					rows.push_back( tf_back_weapon::PlacementFor( targets[t].id, s ));
					kept = true;
				}
		}
		Warn( targets[t].className, why, kept );
	}
	tf_back_weapon::SetLoadedPlacements( rows.data(), (int)rows.size());
	char line[200];
	snprintf( line, sizeof( line ), "TFDATA %s %d files, %d problems", keepPrevious ? "reloaded" : "loaded", files, problems );
	gEngfuncs.Con_DPrintf( "%s\n", line );
	if( summary && summarySize > 0 ) snprintf( summary, summarySize, "%s", line );
	return problems;
}

int LoadAllGround( bool keepPrevious, char *summary, int summarySize )
{
	Target targets[64];
	const int nt = GroundTargets( targets, 64 );
	std::vector<tf_ground_weapon::Row> rows;
	int problems = 0;
	for( int t = 0; t < nt; t++ )
	{
		const char *cls = targets[t].className;
		char why[160];
		bool ok = false;
		std::vector<uint8_t> buf;
		if( !fs::LoadFileToBuffer( RelPath( cls ).c_str(), buf ))
		{
			snprintf( why, sizeof( why ), "missing" );
		}
		else
		{
			GroundData g;
			const ParseResult r = ParseGround( (const char *)buf.data(), buf.size(), cls, g );
			if( !r.ok )
				snprintf( why, sizeof( why ), "%s", r.error );
			else if( !g.hasGround )
				snprintf( why, sizeof( why ), "no ground row" );
			else
			{
				if( r.newerVersion )
					gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: version %d newer than %d, reading known keys\n", RelPath( cls ).c_str(), g.version, kVersion );
				tf_ground_weapon::Row row;
				memset( &row, 0, sizeof( row ));
				row.weaponId = targets[t].id;
				for( int k = 0; k < 3; k++ ) { row.origin[k] = g.origin[k]; row.angles[k] = g.angles[k]; }
				rows.push_back( row );
				ok = true;
			}
		}
		if( ok ) continue;
		problems++;
		bool kept = false;
		if( keepPrevious )
		{
			const tf_ground_weapon::Row *old = tf_ground_weapon::RowFor( targets[t].id );
			if( old ) { rows.push_back( *old ); kept = true; }
		}
		gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: %s; %s %s\n", RelPath( cls ).c_str(), why, cls, kept ? "keeps its previous row" : "lies on the ground with the automatic row" );
	}
	tf_ground_weapon::SetLoadedRows( rows.data(), (int)rows.size());
	char line[200];
	snprintf( line, sizeof( line ), "TFDATA ground: %d rows, %d problems", (int)rows.size(), problems );
	gEngfuncs.Con_DPrintf( "%s\n", line );
	if( summary && summarySize > 0 ) snprintf( summary, summarySize, "%s", line );
	return problems;
}

bool SaveGroundRow( const char *className, const tf_ground_weapon::Row &row, char *pathOut, int pathSize )
{
	if( !className || !*className )
		return false;
	namespace rj = rapidjson;
	rj::Document d;
	std::vector<uint8_t> old;
	bool parsed = false;
	if( fs::LoadFileToBuffer( RelPath( className ).c_str(), old ) && !old.empty())
	{
		const std::string text( (const char *)old.data(), old.size());
		d.Parse( text.c_str());
		parsed = !d.HasParseError() && d.IsObject();
	}
	if( !parsed )
		d.SetObject();
	rj::Document::AllocatorType &al = d.GetAllocator();
	auto setMember = [&]( rj::Value &obj, const char *key, rj::Value &val ) {
		if( obj.HasMember( key )) obj[key] = val; else obj.AddMember( rj::Value( key, al ).Move(), val, al );
	};
	if( !d.HasMember( "version" ) || !d["version"].IsInt() || d["version"].GetInt() < 1 ) { rj::Value v( 1 ); setMember( d, "version", v ); }
	{ rj::Value v( className, al ); setMember( d, "class", v ); }
	auto round1 = []( float f ) { return (double)llround( (double)f * 10.0 ) / 10.0; };
	auto makeVec = [&]( const float v[3] ) {
		rj::Value arr( rj::kArrayType );
		for( int k = 0; k < 3; k++ ) arr.PushBack( round1( v[k] ), al );
		return arr;
	};
	rj::Value g( rj::kObjectType );
	g.AddMember( "origin", makeVec( row.origin ), al );
	g.AddMember( "angles", makeVec( row.angles ), al );
	setMember( d, "ground", g );
	rj::StringBuffer sb;
	rj::PrettyWriter<rj::StringBuffer> w( sb );
	w.SetIndent( ' ', 2 );
	w.SetMaxDecimalPlaces( 3 );	// P15de.1: the mounts rows keep 3 decimals (scale, small offsets); the rows written here are rounded to 1 decimal anyway
	w.SetFormatOptions( rj::kFormatSingleLineArray );
	d.Accept( w );
	std::string out( sb.GetString(), sb.GetSize());
	out += "\n";
	fs::File f;
	if( !f.Open( RelPath( className ).c_str(), "w" ))
		return false;
	const int32_t n = f.Write( (void *)out.data(), (int32_t)out.size());
	f.Close();
	if( pathOut && pathSize > 0 )
		snprintf( pathOut, pathSize, "%s/%s", gEngfuncs.pfnGetGameDirectory(), RelPath( className ).c_str());
	return n == (int32_t)out.size();
}

bool SaveBackRow( const char *className, const tf_back_weapon::Placement &row, char *pathOut, int pathSize )
{
	if( !className || !*className )
		return false;
	namespace rj = rapidjson;
	rj::Document d;
	std::vector<uint8_t> old;
	bool parsed = false;
	if( fs::LoadFileToBuffer( RelPath( className ).c_str(), old ) && !old.empty())
	{
		const std::string text( (const char *)old.data(), old.size());
		d.Parse( text.c_str());
		parsed = !d.HasParseError() && d.IsObject();
	}
	if( !parsed )
		d.SetObject();
	rj::Document::AllocatorType &al = d.GetAllocator();
	auto setMember = [&]( rj::Value &obj, const char *key, rj::Value &val ) {
		if( obj.HasMember( key )) obj[key] = val; else obj.AddMember( rj::Value( key, al ).Move(), val, al );
	};
	if( !d.HasMember( "version" ) || !d["version"].IsInt() || d["version"].GetInt() < 1 ) { rj::Value v( 1 ); setMember( d, "version", v ); }
	{ rj::Value v( className, al ); setMember( d, "class", v ); }
	if( !d.HasMember( "backWeapon" ) || !d["backWeapon"].IsObject()) { rj::Value v( rj::kObjectType ); setMember( d, "backWeapon", v ); }
	rj::Value &bw = d["backWeapon"];
	if( !bw.HasMember( "slots" ) || !bw["slots"].IsArray()) { rj::Value v( rj::kArrayType ); setMember( bw, "slots", v ); }
	rj::Value &slots = bw["slots"];
	auto round1 = []( float f ) { return (double)llround( (double)f * 10.0 ) / 10.0; };	// a double that prints as the one-decimal value (a float widened to double would print 66.5999984)
	auto makeVec = [&]( const float v[3] ) {
		rj::Value arr( rj::kArrayType );
		for( int k = 0; k < 3; k++ ) arr.PushBack( round1( v[k] ), al );
		return arr;
	};
	bool replaced = false;
	for( rj::SizeType i = 0; i < slots.Size(); i++ )
	{
		rj::Value &s = slots[i];
		if( s.IsObject() && s.HasMember( "slot" ) && s["slot"].IsInt() && s["slot"].GetInt() == 0 )
		{
			// only origin and angles change; the other keys of the slot object stay
			rj::Value o = makeVec( row.origin ), a = makeVec( row.angles );
			setMember( s, "origin", o );
			setMember( s, "angles", a );
			replaced = true;
			break;
		}
	}
	if( !replaced )
	{
		rj::Value s( rj::kObjectType );
		s.AddMember( "slot", 0, al );
		s.AddMember( "origin", makeVec( row.origin ), al );
		s.AddMember( "angles", makeVec( row.angles ), al );
		slots.PushBack( s, al );
	}
	rj::StringBuffer sb;
	rj::PrettyWriter<rj::StringBuffer> w( sb );
	w.SetIndent( ' ', 2 );
	w.SetMaxDecimalPlaces( 3 );	// P15de.1: the mounts rows keep 3 decimals (scale, small offsets); the rows written here are rounded to 1 decimal anyway
	w.SetFormatOptions( rj::kFormatSingleLineArray );
	d.Accept( w );
	std::string out( sb.GetString(), sb.GetSize());
	out += "\n";
	fs::File f;
	if( !f.Open( RelPath( className ).c_str(), "w" ))
		return false;
	const int32_t n = f.Write( (void *)out.data(), (int32_t)out.size());
	f.Close();
	if( pathOut && pathSize > 0 )
		snprintf( pathOut, pathSize, "%s/%s", gEngfuncs.pfnGetGameDirectory(), RelPath( className ).c_str());
	return n == (int32_t)out.size();
}

int LoadAllMounts( bool keepPrevious, char *summary, int summarySize )
{
	std::vector<tf_attach_fit::Row> rows;
	int problems = 0;
	for( int t = 0; t < tf_weapon_attach::SupportCount(); t++ )
	{
		const tf_weapon_attach::Support &sup = tf_weapon_attach::SupportAt( t );
		const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindByClassname( sup.classname );
		const tf_weapon_attach::Item *item = tf_weapon_attach::FindItem( sup.item );
		if( !e || !item )
			continue;
		const char *cls = e->classname;
		char why[160];
		bool ok = false;
		std::vector<uint8_t> buf;
		if( !fs::LoadFileToBuffer( RelPath( cls ).c_str(), buf ))
			snprintf( why, sizeof( why ), "missing" );
		else
		{
			MountsData m;
			const ParseResult r = ParseMounts( (const char *)buf.data(), buf.size(), cls, m );
			const int code = (int)sup.item;
			if( !r.ok )
				snprintf( why, sizeof( why ), "%s", r.error );
			else if( code >= kMountItems || !m.item[code].has )
				snprintf( why, sizeof( why ), "no mounts.scope.%s row", item->token );
			else
			{
				const MountItemRows &ir = m.item[code];
				tf_attach_fit::Row row;
				memset( &row, 0, sizeof( row ));
				row.weaponId = e->weaponId;
				row.item = sup.item;
				for( int k = 0; k < 3; k++ ) { row.viewOrigin[k] = ir.view.origin[k]; row.viewAngles[k] = ir.view.angles[k]; row.playerOrigin[k] = ir.player.origin[k]; row.playerAngles[k] = ir.player.angles[k]; }
				row.viewScale = ir.hasView ? ir.view.scale : 1.0f;
				row.playerScale = ir.hasPlayer ? ir.player.scale : 1.0f;
				rows.push_back( row );
				ok = true;
			}
		}
		if( ok ) continue;
		problems++;
		bool kept = false;
		if( keepPrevious )
		{
			const tf_attach_fit::Row *old = tf_attach_fit::RowFor( e->weaponId, sup.item );
			if( old ) { rows.push_back( *old ); kept = true; }
		}
		gEngfuncs.Con_DPrintf( "Warning: TFDATA %s: %s; %s %s\n", RelPath( cls ).c_str(), why, cls, kept ? "keeps its previous mount row" : ( sup.item == tf_weapon_attach::ItemId::Acog ? "draws the ACOG exactly on the bone" : "draws the 8x exactly on the bone" ));
	}
	tf_attach_fit::SetLoadedRows( rows.data(), (int)rows.size());
	char line[200];
	snprintf( line, sizeof( line ), "TFDATA mounts: %d rows, %d problems", (int)rows.size(), problems );
	gEngfuncs.Con_DPrintf( "%s\n", line );
	if( summary && summarySize > 0 ) snprintf( summary, summarySize, "%s", line );
	return problems;
}

bool SaveMountRow( const char *className, const char *itemToken, const char *which, const float origin[3], const float angles[3], float scale, char *pathOut, int pathSize )
{
	if( !className || !*className || !which || ( strcmp( which, "view" ) && strcmp( which, "player" )) || !tf_weapon_attach::FindItemByToken( itemToken ))
		return false;
	namespace rj = rapidjson;
	rj::Document d;
	std::vector<uint8_t> old;
	bool parsed = false;
	if( fs::LoadFileToBuffer( RelPath( className ).c_str(), old ) && !old.empty())
	{
		const std::string text( (const char *)old.data(), old.size());
		d.Parse( text.c_str());
		parsed = !d.HasParseError() && d.IsObject();
	}
	if( !parsed )
		d.SetObject();
	rj::Document::AllocatorType &al = d.GetAllocator();
	auto setMember = [&]( rj::Value &obj, const char *key, rj::Value &val ) {
		if( obj.HasMember( key )) obj[key] = val; else obj.AddMember( rj::Value( key, al ).Move(), val, al );
	};
	if( !d.HasMember( "version" ) || !d["version"].IsInt() || d["version"].GetInt() < 1 ) { rj::Value v( 1 ); setMember( d, "version", v ); }
	{ rj::Value v( className, al ); setMember( d, "class", v ); }
	if( !d.HasMember( "mounts" ) || !d["mounts"].IsObject()) { rj::Value v( rj::kObjectType ); setMember( d, "mounts", v ); }
	rj::Value &mounts = d["mounts"];
	if( !mounts.HasMember( "scope" ) || !mounts["scope"].IsObject()) { rj::Value v( rj::kObjectType ); setMember( mounts, "scope", v ); }
	rj::Value &slot = mounts["scope"];
	// P15de.1: a P15db-form file (view / player directly under scope) moves those rows under "acog" first
	if( slot.HasMember( "view" ) || slot.HasMember( "player" ))
	{
		rj::Value acog( rj::kObjectType );
		for( const char *k : { "view", "player" } )
			if( slot.HasMember( k ))
			{
				rj::Value v( slot[k], al );
				acog.AddMember( rj::Value( k, al ).Move(), v, al );
				slot.RemoveMember( k );
			}
		if( !slot.HasMember( "acog" ))
			slot.AddMember( rj::Value( "acog", al ).Move(), acog, al );
	}
	if( !slot.HasMember( itemToken ) || !slot[itemToken].IsObject()) { rj::Value v( rj::kObjectType ); setMember( slot, itemToken, v ); }
	rj::Value &scope = slot[itemToken];
	auto round1 = []( float f ) { return (double)llround( (double)f * 10.0 ) / 10.0; };
	auto round3 = []( float f ) { return (double)llround( (double)f * 1000.0 ) / 1000.0; };
	auto makeVec = [&]( const float v[3], bool fine ) {
		rj::Value arr( rj::kArrayType );
		for( int k = 0; k < 3; k++ ) arr.PushBack( fine ? round3( v[k] ) : round1( v[k] ), al );
		return arr;
	};
	rj::Value row( rj::kObjectType );
	row.AddMember( "origin", makeVec( origin, true ), al );
	row.AddMember( "angles", makeVec( angles, false ), al );
	if( fabsf( scale - 1.0f ) > 0.0005f )
		row.AddMember( "scale", round3( scale ), al );
	setMember( scope, which, row );
	// a row of the other kind that does not exist yet is written as zero, so the optic always has both
	const char *other = strcmp( which, "view" ) ? "view" : "player";
	if( !scope.HasMember( other ))
	{
		const float zero[3] = { 0.0f, 0.0f, 0.0f };
		rj::Value z( rj::kObjectType );
		z.AddMember( "origin", makeVec( zero, false ), al );
		z.AddMember( "angles", makeVec( zero, false ), al );
		setMember( scope, other, z );
	}
	rj::StringBuffer sb;
	rj::PrettyWriter<rj::StringBuffer> w( sb );
	w.SetIndent( ' ', 2 );
	w.SetMaxDecimalPlaces( 3 );
	w.SetFormatOptions( rj::kFormatSingleLineArray );
	d.Accept( w );
	std::string out( sb.GetString(), sb.GetSize());
	out += "\n";
	fs::File f;
	if( !f.Open( RelPath( className ).c_str(), "w" ))
		return false;
	const int32_t n = f.Write( (void *)out.data(), (int32_t)out.size());
	f.Close();
	if( pathOut && pathSize > 0 )
		snprintf( pathOut, pathSize, "%s/%s", gEngfuncs.pfnGetGameDirectory(), RelPath( className ).c_str());
	return n == (int32_t)out.size();
}

namespace
{
#ifdef TF_DEV_TESTS
void ReloadCmd_f( void )
{
	LoadAll( true, nullptr, 0 );
	LoadAllGround( true, nullptr, 0 );
	LoadAllMounts( true, nullptr, 0 );
}
#endif
}

void Init( void )
{
#ifdef TF_DEV_TESTS
	gEngfuncs.pfnAddCommand( "tf_weapondata_reload", ReloadCmd_f );	// P14e: test build only
#endif
	LoadAll( false, nullptr, 0 );
	LoadAllGround( false, nullptr, 0 );
	LoadAllMounts( false, nullptr, 0 );
}
}
