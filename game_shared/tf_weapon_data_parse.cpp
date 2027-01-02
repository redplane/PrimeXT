/*
tf_weapon_data_parse.cpp - Tactical Force P13l / P15az.6: the pure parsers of the data files (see tf_weapon_data_parse.h)
Moved unchanged from client/tf_weapon_data.cpp so the server reads the same files the same way (the shield's back box). No engine calls.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_weapon_data_parse.h"
#include "weapons/tf_weapon_attach.h"
#include <rapidjson/document.h>
#include <rapidjson/error/en.h>
#include <string>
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

ParseResult ParseMounts( const char *json, size_t length, const char *expectedClass, MountsData &out )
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
	if( !d.HasMember( "class" ) || !d["class"].IsString() || !expectedClass || !EqualNoCase( d["class"].GetString(), expectedClass ))
	{
		SetError( r, "class mismatch" );
		return r;
	}
	strncpy( out.className, d["class"].GetString(), sizeof( out.className ) - 1 );
	if( d.HasMember( "mounts" ))
	{
		if( !d["mounts"].IsObject())
		{
			SetError( r, "mounts is not an object" );
			return r;
		}
		const rapidjson::Value &m = d["mounts"];
		if( m.HasMember( "scope" ))
		{
			const rapidjson::Value &sc = m["scope"];
			if( !sc.IsObject())
			{
				SetError( r, "mounts.scope is not an object" );
				return r;
			}
			// P15de.1: the P15db form (view / player directly under scope) is the ACOG's rows
			const bool legacy = sc.HasMember( "view" ) || sc.HasMember( "player" );
			for( rapidjson::Value::ConstMemberIterator m2 = sc.MemberBegin(); m2 != sc.MemberEnd(); ++m2 )
			{
				const char *key = m2->name.GetString();
				const bool legacyKey = !strcmp( key, "view" ) || !strcmp( key, "player" );
				if( legacyKey )
					continue;
				const tf_weapon_attach::Item *it = tf_weapon_attach::FindItemByToken( key );
				if( !it || (int)it->id >= kMountItems )
				{
					SetError( r, "mounts.scope.%s is not an optic (acog, 8x, 16x expected)", key );
					return r;
				}
				if( !m2->value.IsObject())
				{
					SetError( r, "mounts.scope.%s is not an object", key );
					return r;
				}
			}
			for( int itemCode = 1; itemCode < kMountItems; itemCode++ )
			{
				const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( (tf_weapon_attach::ItemId)itemCode );
				if( !it )
					continue;
				const rapidjson::Value *obj = nullptr;
				char where[48];
				if( sc.HasMember( it->token ))
				{
					obj = &sc[it->token];
					snprintf( where, sizeof( where ), "mounts.scope.%s", it->token );
				}
				else if( legacy && it->id == tf_weapon_attach::ItemId::Acog )
				{
					obj = &sc;
					snprintf( where, sizeof( where ), "mounts.scope" );
				}
				if( !obj )
					continue;
				MountItemRows &ir = out.item[itemCode];
				const char *const names[2] = { "view", "player" };
				MountRow *const rows[2] = { &ir.view, &ir.player };
				bool *const has[2] = { &ir.hasView, &ir.hasPlayer };
				ir.view.scale = ir.player.scale = 1.0f;
				for( int k = 0; k < 2; k++ )
				{
					if( !obj->HasMember( names[k] ))
						continue;
					const rapidjson::Value &v = (*obj)[names[k]];
					if( !v.IsObject() || !v.HasMember( "origin" ) || !ReadVec3( v["origin"], -200.0f, 200.0f, true, rows[k]->origin ))
					{
						SetError( r, "%s.%s bad origin (3 finite numbers in -200..200 expected)", where, names[k] );
						return r;
					}
					if( !v.HasMember( "angles" ) || !ReadVec3( v["angles"], -360.0f, 360.0f, false, rows[k]->angles ))
					{
						SetError( r, "%s.%s bad angles (3 finite numbers in -360..360 expected)", where, names[k] );
						return r;
					}
					if( v.HasMember( "scale" ))
					{
						const rapidjson::Value &sv = v["scale"];
						const float f = sv.IsNumber() ? (float)sv.GetDouble() : -1.0f;
						if( !( f >= 0.05f && f <= 4.0f ))
						{
							SetError( r, "%s.%s bad scale (a number in 0.05..4 expected)", where, names[k] );
							return r;
						}
						rows[k]->scale = f;
					}
					*has[k] = true;
				}
				ir.has = true;
			}
			out.hasScope = true;
		}
	}
	r.ok = true;
	return r;
}
}
