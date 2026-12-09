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
void SetError( ParseResult &r, const char *fmt, ... )
{
	va_list args;
	va_start( args, fmt );
	vsnprintf( r.error, sizeof( r.error ), fmt, args );
	va_end( args );
	r.ok = false;
}

bool EqualNoCase( const char *a, const char *b )
{
	for( ; *a && *b; a++, b++ )
		if( tolower( (unsigned char)*a ) != tolower( (unsigned char)*b ))
			return false;
	return *a == *b;
}

// a JSON array of exactly 3 finite numbers within the range (exclusive when `open`)
bool ReadVec3( const rapidjson::Value &v, float lo, float hi, bool open, float out[3] )
{
	if( !v.IsArray() || v.Size() != 3 )
		return false;
	for( rapidjson::SizeType i = 0; i < 3; i++ )
	{
		if( !v[i].IsNumber() )
			return false;
		const double d = v[i].GetDouble();
		if( !( d == d ) || fabs( d ) > 1e30 )
			return false;
		if( open ? !( d > lo && d < hi ) : !( d >= lo && d <= hi ))
			return false;
		out[i] = (float)d;
	}
	return true;
}

std::string RelPath( const char *className ) { return std::string( "data/weapons/" ) + className + ".json"; }

void Warn( const char *className, const char *why, bool keeping )
{
	gEngfuncs.Con_Printf( "Warning: TFDATA %s: %s; %s %s\n", RelPath( className ).c_str(), why, className, keeping ? "keeps its previous row" : "is not drawn on the back" );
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

ParseResult Parse( const char *json, size_t length, const char *expectedClass, WeaponData &out )
{
	ParseResult r;
	memset( &r, 0, sizeof( r ));
	memset( &out, 0, sizeof( out ));
	if( !json || length == 0 )
	{
		SetError( r, "not JSON (offset 0: empty file)" );
		return r;
	}
	const std::string buf( json, length );	// length-bounded, NUL-terminated copy
	rapidjson::Document d;
	d.Parse( buf.c_str());
	if( d.HasParseError())
	{
		SetError( r, "not JSON (offset %u: %s)", (unsigned)d.GetErrorOffset(), rapidjson::GetParseError_En( d.GetParseError()));
		return r;
	}
	if( !d.IsObject())
	{
		SetError( r, "not JSON (offset 0: the top level is not an object)" );
		return r;
	}
	if( !d.HasMember( "version" ) || !d["version"].IsInt())
	{
		SetError( r, "no version" );
		return r;
	}
	out.version = d["version"].GetInt();
	if( out.version < 1 )
	{
		SetError( r, "bad version %d", out.version );
		return r;
	}
	r.newerVersion = out.version > kVersion;
	if( !d.HasMember( "class" ) || !d["class"].IsString())
	{
		SetError( r, "no class" );
		return r;
	}
	const char *cls = d["class"].GetString();
	if( !expectedClass || !EqualNoCase( cls, expectedClass ))
	{
		SetError( r, "class mismatch \"%.60s\"", cls );
		return r;
	}
	strncpy( out.className, cls, sizeof( out.className ) - 1 );
	if( !d.HasMember( "backWeapon" ) || !d["backWeapon"].IsObject())
	{
		SetError( r, "no backWeapon" );
		return r;
	}
	const rapidjson::Value &bw = d["backWeapon"];
	if( !bw.HasMember( "slots" ) || !bw["slots"].IsArray())
	{
		SetError( r, "backWeapon.slots is not an array" );
		return r;
	}
	const rapidjson::Value &slots = bw["slots"];
	if( slots.Size() < 1 || slots.Size() > 2 )
	{
		SetError( r, "backWeapon.slots has %u entries (1 or 2 expected)", (unsigned)slots.Size());
		return r;
	}
	bool have[2] = { false, false };
	for( rapidjson::SizeType i = 0; i < slots.Size(); i++ )
	{
		const rapidjson::Value &s = slots[i];
		if( !s.IsObject() || !s.HasMember( "slot" ) || !s["slot"].IsInt())
		{
			SetError( r, "slot entry %u has no integer slot", (unsigned)i );
			return r;
		}
		const int slot = s["slot"].GetInt();
		if( slot < 0 || slot > 1 )
		{
			SetError( r, "slot %d is out of range (0 or 1)", slot );
			return r;
		}
		if( have[slot] )
		{
			SetError( r, "duplicate slot %d", slot );
			return r;
		}
		BackSlot &b = out.slots[out.slotCount];
		b.slot = slot;
		if( !s.HasMember( "origin" ) || !ReadVec3( s["origin"], -200.0f, 200.0f, true, b.origin ))
		{
			SetError( r, "slot %d bad origin (3 finite numbers in -200..200 expected)", slot );
			return r;
		}
		if( !s.HasMember( "angles" ) || !ReadVec3( s["angles"], -360.0f, 360.0f, false, b.angles ))
		{
			SetError( r, "slot %d bad angles (3 finite numbers in -360..360 expected)", slot );
			return r;
		}
		have[slot] = true;
		out.slotCount++;
	}
	if( !have[0] )
	{
		SetError( r, "no slot 0" );
		return r;
	}
	r.ok = true;
	return r;
}

ParseResult ParseGround( const char *json, size_t length, const char *expectedClass, GroundData &out )
{
	ParseResult r;
	memset( &r, 0, sizeof( r ));
	memset( &out, 0, sizeof( out ));
	if( !json || length == 0 )
	{
		SetError( r, "not JSON (offset 0: empty file)" );
		return r;
	}
	const std::string buf( json, length );
	rapidjson::Document d;
	d.Parse( buf.c_str());
	if( d.HasParseError())
	{
		SetError( r, "not JSON (offset %u: %s)", (unsigned)d.GetErrorOffset(), rapidjson::GetParseError_En( d.GetParseError()));
		return r;
	}
	if( !d.IsObject())
	{
		SetError( r, "not JSON (offset 0: the top level is not an object)" );
		return r;
	}
	if( !d.HasMember( "version" ) || !d["version"].IsInt())
	{
		SetError( r, "no version" );
		return r;
	}
	out.version = d["version"].GetInt();
	if( out.version < 1 )
	{
		SetError( r, "bad version %d", out.version );
		return r;
	}
	r.newerVersion = out.version > kVersion;
	if( !d.HasMember( "class" ) || !d["class"].IsString())
	{
		SetError( r, "no class" );
		return r;
	}
	const char *cls = d["class"].GetString();
	if( !expectedClass || !EqualNoCase( cls, expectedClass ))
	{
		SetError( r, "class mismatch \"%.60s\"", cls );
		return r;
	}
	strncpy( out.className, cls, sizeof( out.className ) - 1 );
	if( d.HasMember( "ground" ))
	{
		const rapidjson::Value &g = d["ground"];
		if( !g.IsObject())
		{
			SetError( r, "ground is not an object" );
			return r;
		}
		if( !g.HasMember( "origin" ) || !ReadVec3( g["origin"], -200.0f, 200.0f, true, out.origin ))
		{
			SetError( r, "ground bad origin (3 finite numbers in -200..200 expected)" );
			return r;
		}
		if( !g.HasMember( "angles" ) || !ReadVec3( g["angles"], -360.0f, 360.0f, false, out.angles ))
		{
			SetError( r, "ground bad angles (3 finite numbers in -360..360 expected)" );
			return r;
		}
		out.hasGround = true;
	}
	r.ok = true;
	return r;
}

ParseResult ParsePlayerCorrection( const char *json, size_t length, const char *expectedModel, PlayerCorrection &out )
{
	ParseResult r;
	memset( &r, 0, sizeof( r ));
	memset( &out, 0, sizeof( out ));
	if( !json || length == 0 )
	{
		SetError( r, "not JSON (offset 0: empty file)" );
		return r;
	}
	const std::string buf( json, length );
	rapidjson::Document d;
	d.Parse( buf.c_str());
	if( d.HasParseError())
	{
		SetError( r, "not JSON (offset %u: %s)", (unsigned)d.GetErrorOffset(), rapidjson::GetParseError_En( d.GetParseError()));
		return r;
	}
	if( !d.IsObject())
	{
		SetError( r, "not JSON (offset 0: the top level is not an object)" );
		return r;
	}
	if( !d.HasMember( "version" ) || !d["version"].IsInt() || d["version"].GetInt() < 1 )
	{
		SetError( r, "no valid version" );
		return r;
	}
	out.version = d["version"].GetInt();
	r.newerVersion = out.version > kVersion;
	if( !d.HasMember( "model" ) || !d["model"].IsString() || !expectedModel || !EqualNoCase( d["model"].GetString(), expectedModel ))
	{
		SetError( r, "model mismatch" );
		return r;
	}
	strncpy( out.model, d["model"].GetString(), sizeof( out.model ) - 1 );
	if( !d.HasMember( "backCorrection" ) || !d["backCorrection"].IsObject())
	{
		SetError( r, "no backCorrection" );
		return r;
	}
	const rapidjson::Value &c = d["backCorrection"];
	if( !c.HasMember( "origin" ) || !ReadVec3( c["origin"], -64.0f, 64.0f, false, out.origin ))
	{
		SetError( r, "backCorrection.origin is not 3 numbers within +-64" );
		return r;
	}
	if( !c.HasMember( "angles" ) || !ReadVec3( c["angles"], -360.0f, 360.0f, false, out.angles ))
	{
		SetError( r, "backCorrection.angles is not 3 numbers within +-360" );
		return r;
	}
	r.ok = true;
	return r;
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
		gEngfuncs.Con_Printf( "Warning: TFDATA %s: %s (no back-weapon correction for this model)\n", rel.c_str(), r.error );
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
				gEngfuncs.Con_Printf( "Warning: TFDATA %s: version %d newer than %d, reading known keys\n", RelPath( className ).c_str(), out.version, kVersion );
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
	Target targets[32];
	const int nt = Targets( targets, 32 );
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
				gEngfuncs.Con_Printf( "Warning: TFDATA %s: version %d newer than %d, reading known keys\n", RelPath( targets[t].className ).c_str(), d.version, kVersion );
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
	gEngfuncs.Con_Printf( "%s\n", line );
	if( summary && summarySize > 0 ) snprintf( summary, summarySize, "%s", line );
	return problems;
}

int LoadAllGround( bool keepPrevious, char *summary, int summarySize )
{
	Target targets[32];
	const int nt = GroundTargets( targets, 32 );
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
					gEngfuncs.Con_Printf( "Warning: TFDATA %s: version %d newer than %d, reading known keys\n", RelPath( cls ).c_str(), g.version, kVersion );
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
		gEngfuncs.Con_Printf( "Warning: TFDATA %s: %s; %s %s\n", RelPath( cls ).c_str(), why, cls, kept ? "keeps its previous row" : "lies on the ground with the automatic row" );
	}
	tf_ground_weapon::SetLoadedRows( rows.data(), (int)rows.size());
	char line[200];
	snprintf( line, sizeof( line ), "TFDATA ground: %d rows, %d problems", (int)rows.size(), problems );
	gEngfuncs.Con_Printf( "%s\n", line );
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
	w.SetMaxDecimalPlaces( 1 );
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
	w.SetMaxDecimalPlaces( 1 );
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
}
}
