/*
minimap_markers.cpp - minimap maths, zone names and marker data (Tactical Force P9)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "minimap_markers.h"
#include "hud.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

namespace MinimapMath
{

static float WrapDegrees( float deg )
{
	deg = fmodf( deg, 360.0f );
	if( deg < 0.0f ) deg += 360.0f;
	return deg;
}

float BearingFromYaw( float yawDeg )
{
	return WrapDegrees( 90.0f - yawDeg );
}

const char *Cardinal8( float bearingDeg )
{
	static const char *names[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
	int index = (int)floorf(( WrapDegrees( bearingDeg ) + 22.5f ) / 45.0f ) % 8;
	return names[index];
}

int BandIndex( float feetZ, float worldMinZ, float step )
{
	int band = (int)floorf(( feetZ - worldMinZ ) / step );
	return band < 0 ? 0 : band;
}

bool KeepBand( int band, float feetZ, float worldMinZ, float step, float hysteresis )
{
	float lower = worldMinZ + band * step - hysteresis;
	float upper = worldMinZ + ( band + 1 ) * step + hysteresis;

	// everything below the world belongs to band 0
	if( band == 0 )
		lower = -FLT_MAX;

	return feetZ >= lower && feetZ <= upper;
}

Vector2D WorldToUV( const Vector2D &w, const MinimapFrame &f )
{
	return Vector2D(( w.x - f.worldMins.x ) / f.worldSize.x, ( w.y - f.worldMins.y ) / f.worldSize.y );
}

static Vector2D Rotate( const Vector2D &v, float deg )
{
	float s = sinf( deg * (float)M_PI / 180.0f );
	float c = cosf( deg * (float)M_PI / 180.0f );
	return Vector2D( v.x * c - v.y * s, v.x * s + v.y * c );
}

Vector2D WorldToDisc( const Vector2D &w, const Vector2D &player, float thetaDeg, float zoom, float radiusPx )
{
	Vector2D off = Vector2D(( w.x - player.x ) / zoom * radiusPx, ( w.y - player.y ) / zoom * radiusPx );
	return Rotate( off, -thetaDeg );
}

Vector2D DiscToWorld( const Vector2D &disc, const Vector2D &player, float thetaDeg, float zoom, float radiusPx )
{
	Vector2D off = Rotate( disc, thetaDeg );
	return Vector2D( player.x + off.x * zoom / radiusPx, player.y + off.y * zoom / radiusPx );
}

Vector2D PinToRim( const Vector2D &discPos, float radiusPx, float marginPx, bool *pinned )
{
	float limit = radiusPx - marginPx;
	float len = sqrtf( discPos.x * discPos.x + discPos.y * discPos.y );

	if( len > limit && len > 0.0f )
	{
		if( pinned ) *pinned = true;
		return Vector2D( discPos.x / len * limit, discPos.y / len * limit );
	}

	if( pinned ) *pinned = false;
	return discPos;
}

} // namespace MinimapMath

const char *CMinimapZones::SectorName( const Vector2D &p, const Vector2D &worldMins, const Vector2D &worldMaxs )
{
	static const char *names[3][3] =
	{
		{ "North-West", "North", "North-East" },
		{ "West", "Middle", "East" },
		{ "South-West", "South", "South-East" },
	};

	float w = worldMaxs.x - worldMins.x;
	float h = worldMaxs.y - worldMins.y;
	int col = 1, row = 1;

	if( w > 0.0f ) col = (int)floorf(( p.x - worldMins.x ) / w * 3.0f );
	if( h > 0.0f ) row = 2 - (int)floorf(( p.y - worldMins.y ) / h * 3.0f ); // north (+Y) is the top row

	col = col < 0 ? 0 : ( col > 2 ? 2 : col );
	row = row < 0 ? 0 : ( row > 2 ? 2 : row );
	return names[row][col];
}

/*
=============================================================================

  BSP entity lump reader (objectives and zones)

=============================================================================
*/
namespace
{
	struct KeyValue { char key[48]; char value[160]; };
	struct LumpEntity { std::vector<KeyValue> kv; };

	// reads one quoted string; returns false at the end of the text or on a malformed token
	bool ReadQuoted( const char *&p, char *out, int outSize )
	{
		while( *p && *p != '"' && *p != '{' && *p != '}' )
			p++;
		if( *p != '"' )
			return false;
		p++;
		int n = 0;
		while( *p && *p != '"' )
		{
			if( n < outSize - 1 ) out[n++] = *p;
			p++;
		}
		out[n] = 0;
		if( *p != '"' )
			return false;	// unterminated string
		p++;
		return true;
	}

	// { "key" "value" ... } blocks; a malformed lump ends the parse early, it never crashes
	bool NextEntity( const char *&p, LumpEntity &ent )
	{
		ent.kv.clear();
		while( *p && *p != '{' )
			p++;
		if( *p != '{' )
			return false;
		p++;

		for( ;; )
		{
			while( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' )
				p++;
			if( *p == '}' ) { p++; return true; }
			if( *p != '"' ) return false;	// garbage or the end of the text

			KeyValue kv;
			if( !ReadQuoted( p, kv.key, sizeof( kv.key ))) return false;
			if( !ReadQuoted( p, kv.value, sizeof( kv.value ))) return false;
			ent.kv.push_back( kv );
		}
	}

	const char *Find( const LumpEntity &ent, const char *key )
	{
		for( size_t i = 0; i < ent.kv.size(); i++ )
		{
			if( !Q_stricmp( ent.kv[i].key, key ))
				return ent.kv[i].value;
		}
		return NULL;
	}

	bool ParseVector( const char *s, Vector &out )
	{
		float x, y, z;
		if( !s || sscanf( s, "%f %f %f", &x, &y, &z ) != 3 )
			return false;
		out = Vector( x, y, z );
		return true;
	}

	// "*N" -> the bounds of submodel N
	bool SubmodelBounds( const char *model, const dmodel_t *submodels, int numSubmodels, Vector &mins, Vector &maxs )
	{
		if( !model || model[0] != '*' || !submodels )
			return false;
		int n = atoi( model + 1 );
		if( n <= 0 || n >= numSubmodels )
			return false;
		mins = Vector( submodels[n].mins[0], submodels[n].mins[1], submodels[n].mins[2] );
		maxs = Vector( submodels[n].maxs[0], submodels[n].maxs[1], submodels[n].maxs[2] );
		return true;
	}
}

CMinimapMarkers g_MinimapMarkers;
CMinimapZones g_MinimapZones;

/*
=============================================================================

  CMinimapMarkers

=============================================================================
*/
void CMinimapMarkers::Reset( void )
{
	m_objectives.clear();
	m_radar.clear();
}

void CMinimapMarkers::ParseWorldEntities( const char *entities, const dmodel_t *submodels, int numSubmodels )
{
	m_objectives.clear();

	if( !entities )
		return;

	const char *p = entities;
	LumpEntity ent;

	while( NextEntity( p, ent ))
	{
		const char *classname = Find( ent, "classname" );
		if( !classname )
			continue;

		MinimapMarker m;
		memset( &m, 0, sizeof( m ));
		m.type = MinimapMarkerType::Objective;

		if( !Q_stricmp( classname, "func_bomb_target" ))
		{
			Vector mins, maxs;
			if( !SubmodelBounds( Find( ent, "model" ), submodels, numSubmodels, mins, maxs ))
				continue;
			m.origin = ( mins + maxs ) * 0.5f;
		}
		else if( !Q_stricmp( classname, "info_bomb_target" ) || !Q_stricmp( classname, "info_tf_objective" ))
		{
			if( !ParseVector( Find( ent, "origin" ), m.origin ))
				continue;
		}
		else continue;

		// letter: key label, otherwise A, B, C ... in lump order
		const char *label = Find( ent, "label" );
		int index = (int)m_objectives.size();
		if( label && label[0] )
			m.label[0] = label[0];
		else m.label[0] = (char)( 'A' + ( index % 26 ));
		m.label[1] = 0;

		m_objectives.push_back( m );
	}
}

/*
==================
ParseRadar

only whole entries are read: a message that declares more entries than it carries (or more than the
64 limit) is cut and logged once, it never reads past the buffer. The message is the complete list:
anything not in it is dropped, which gives "shown only while seen".
==================
*/
int CMinimapMarkers::ParseRadar( const byte *data, int size )
{
	m_radar.clear();

	if( !data || size < 1 )
		return 1;

	int count = data[0];
	int available = ( size - 1 ) / MINIMAP_RADAR_ENTRY_SIZE;
	int use = count;

	if( use > MINIMAP_MAX_RADAR_ENTRIES )
		use = MINIMAP_MAX_RADAR_ENTRIES;
	if( use > available )
		use = available;

	if( use < count )
		gEngfuncs.Con_DPrintf( "TFRadar: message declares %i entries, reading %i\n", count, use );

	const byte *p = data + 1;
	for( int i = 0; i < use; i++, p += MINIMAP_RADAR_ENTRY_SIZE )
	{
		RadarEntry e;
		e.entindex = (short)( p[0] | ( p[1] << 8 ));
		e.flags = p[2];	// unknown bits are ignored by the consumers
		e.origin = Vector( (short)( p[3] | ( p[4] << 8 )), (short)( p[5] | ( p[6] << 8 )), (short)( p[7] | ( p[8] << 8 )));
		m_radar.push_back( e );
	}

	return 1;
}

int CMinimapMarkers::MsgFunc_TFRadar( const char *name, int size, void *buf )
{
	return ParseRadar( (const byte *)buf, size );
}

void CMinimapMarkers::Collect( std::vector<MinimapMarker> &out ) const
{
	out = m_objectives;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	for( size_t i = 0; i < m_radar.size(); i++ )
	{
		const RadarEntry &e = m_radar[i];

		if( local && e.entindex == local->index )
			continue;

		bool teammate = FBitSet( e.flags, 1 );
		bool enemy = FBitSet( e.flags, 2 );
		if( !teammate && !enemy )
			continue;

		MinimapMarker m;
		memset( &m, 0, sizeof( m ));
		m.type = teammate ? MinimapMarkerType::Teammate : MinimapMarkerType::SpottedEnemy;
		m.entindex = e.entindex;
		m.origin = e.origin;

		// in the PVS the entity origin is interpolated at frame rate (the radar is 5 Hz)
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( e.entindex );
		if( ent && ent->curstate.messagenum == r_currentMessageNum && ent->model )
			m.origin = ent->origin;

		out.push_back( m );
	}
}

/*
=============================================================================

  CMinimapZones

=============================================================================
*/
void CMinimapZones::Reset( void )
{
	m_zones.clear();
}

void CMinimapZones::ParseWorldEntities( const char *entities, const dmodel_t *submodels, int numSubmodels, const Vector2D &worldMins, const Vector2D &worldMaxs )
{
	m_zones.clear();
	m_worldMins = worldMins;
	m_worldMaxs = worldMaxs;

	if( !entities )
		return;

	const char *p = entities;
	LumpEntity ent;

	while( NextEntity( p, ent ))
	{
		const char *classname = Find( ent, "classname" );
		const char *zonename = Find( ent, "zonename" );
		if( !classname || Q_stricmp( classname, "func_tf_zone" ) || !zonename || !zonename[0] )
			continue;

		MinimapZone z;
		memset( &z, 0, sizeof( z ));
		if( !SubmodelBounds( Find( ent, "model" ), submodels, numSubmodels, z.mins, z.maxs ))
			continue;

		Q_strncpy( z.name, zonename, sizeof( z.name ));
		m_zones.push_back( z );
	}
}

const char *CMinimapZones::Resolve( const Vector &feet, const std::vector<MinimapMarker> &objectives ) const
{
	// 1. the smallest zone that contains the feet
	const MinimapZone *best = NULL;
	float bestVolume = 0.0f;

	for( size_t i = 0; i < m_zones.size(); i++ )
	{
		const MinimapZone &z = m_zones[i];
		if( feet.x < z.mins.x || feet.x > z.maxs.x || feet.y < z.mins.y || feet.y > z.maxs.y || feet.z < z.mins.z || feet.z > z.maxs.z )
			continue;

		Vector size = z.maxs - z.mins;
		float volume = size.x * size.y * size.z;
		if( !best || volume < bestVolume )
		{
			best = &z;
			bestVolume = volume;
		}
	}

	if( best )
		return best->name;

	// 2. close to an objective: "Bombsite X" (distance to the centre of its bounds)
	const MinimapMarker *nearest = NULL;
	float nearestDist = 384.0f;

	for( size_t i = 0; i < objectives.size(); i++ )
	{
		if( objectives[i].type != MinimapMarkerType::Objective )
			continue;
		Vector2D d( objectives[i].origin.x - feet.x, objectives[i].origin.y - feet.y );
		float dist = sqrtf( d.x * d.x + d.y * d.y );
		if( dist <= nearestDist )
		{
			nearest = &objectives[i];
			nearestDist = dist;
		}
	}

	if( nearest )
	{
		Q_snprintf( m_name, sizeof( m_name ), "Bombsite %s", nearest->label );
		return m_name;
	}

	// 3. the compass sector of the world rectangle
	return SectorName( Vector2D( feet.x, feet.y ), m_worldMins, m_worldMaxs );
}
