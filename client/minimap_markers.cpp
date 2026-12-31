/*
minimap_markers.cpp - minimap maths, marker data (Tactical Force P9)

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
#include "hud_style.h"
#include "utils.h"
#include "tf_bomb_rules.h"
#include "tf_radar_rules.h"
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

float Diameter( float sizeCvar, int screenH )
{
	float d = sizeCvar;
	if( d <= 0.0f )
		d = 0.24f * (float)screenH;
	return d < 128.0f ? 128.0f : ( d > 480.0f ? 480.0f : d );
}

int BorderWidth( int screenH )
{
	int w = (int)floorf( kBorderAt1080 * (float)screenH / 1080.0f + 0.5f );
	return w < kMinBorderPx ? kMinBorderPx : w;
}

RadarLayout Layout( float diameter, int borderPx )
{
	RadarLayout L;
	L.R = diameter * 0.5f;
	L.borderPx = borderPx;
	L.ringInner = L.R - kBorderOverlapPx;
	L.ringOuter = L.ringInner + (float)borderPx;
	L.cx = L.cy = kMarginPx + L.R + (float)borderPx;
	return L;
}

float BorderGreyAt( const RadarLayout &L, float y, const hud_style::GreyRamp &ramp )
{
	return hud_style::GradientGrey(( y - ( L.cy - L.ringOuter )) / ( 2.0f * L.ringOuter ), ramp );
}

float RingProfileAlpha( float distFromOuterPx, int borderPx, float opacity )
{
	if( !( opacity > 0.0f )) return 0.0f;
	if( opacity > 1.0f ) opacity = 1.0f;
	if( !( distFromOuterPx > 0.0f ) || distFromOuterPx > (float)borderPx ) return 0.0f;
	float feather = kRingFeatherFrac * (float)borderPx;
	if( feather > kFeatherPx ) feather = kFeatherPx;
	const float f = distFromOuterPx / feather;
	return opacity * ( f < 1.0f ? f : 1.0f );
}

int ZonePolygon( const tf_hostage_rules::Zone &z, Vector2D *out, int cap )
{
	if( !out )
		return 0;
	if( z.kind == tf_hostage_rules::ZoneKind::SpawnFallback )
	{
		if( cap < kRescueCircleSegments )
			return 0;
		const float cx = ( z.mins[0] + z.maxs[0] ) * 0.5f, cy = ( z.mins[1] + z.maxs[1] ) * 0.5f;
		for( int i = 0; i < kRescueCircleSegments; i++ )
		{
			const float a = (float)i / (float)kRescueCircleSegments * 2.0f * (float)M_PI;
			out[i] = Vector2D( cx + cosf( a ) * tf_hostage_rules::kSpawnRescueRadius, cy + sinf( a ) * tf_hostage_rules::kSpawnRescueRadius );
		}
		return kRescueCircleSegments;
	}
	if( cap < 4 )
		return 0;
	out[0] = Vector2D( z.mins[0], z.mins[1] );
	out[1] = Vector2D( z.maxs[0], z.mins[1] );
	out[2] = Vector2D( z.maxs[0], z.maxs[1] );
	out[3] = Vector2D( z.mins[0], z.maxs[1] );
	return 4;
}

} // namespace MinimapMath

/*
=============================================================================

  BSP entity lump reader (objectives)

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

/*
=============================================================================

  CMinimapMarkers

=============================================================================
*/
void CMinimapMarkers::SetModeObjectives( int mode )
{
	m_showBombSites = ( mode == 1 );	// tf_game_mode::Mode::BombDefuse (game_shared is not part of the client's radar code)
	m_showBombRadar = m_showBombSites;
	const bool zones = ( mode == 7 );	// tf_game_mode::Mode::HostageRescue (P15cv.4): the rescue zones are on every player's minimap
	if( zones != m_showRescueZones )
		gEngfuncs.Con_DPrintf( "TFMINIMAP rescue zones %s count=%d brush=%d point=%d fallback=%d\n", zones ? "shown" : "hidden", (int)m_zones.size(), m_zoneBrush, m_zonePoint, m_zoneFallback );
	m_showRescueZones = zones;
	RefreshVisible( true );
}

void CMinimapMarkers::RefreshVisible( bool log )
{
	m_visible.clear();
	int bombSites = 0;
	for( size_t i = 0; i < m_objectives.size(); i++ )
	{
		if( m_objectives[i].isBombSite )
		{
			bombSites++;
			if( !m_showBombSites )
				continue;
		}
		m_visible.push_back( m_objectives[i] );
	}
	if( log )
		gEngfuncs.Con_DPrintf( "TFMINIMAP bomb sites %s mode=%d count=%d\n", m_showBombSites ? "shown" : "hidden", m_showBombSites ? 1 : 0, bombSites );
}

void CMinimapMarkers::Reset( void )
{
	m_objectives.clear();
	m_visible.clear();
	m_radar.clear();
	m_loggedBombKind = -1;
	m_loggedHostages = -1;
	m_zones.clear();
	m_zoneBrush = m_zonePoint = m_zoneFallback = 0;
}

void CMinimapMarkers::ParseWorldEntities( const char *entities, const dmodel_t *submodels, int numSubmodels )
{
	m_objectives.clear();
	m_visible.clear();
	m_zones.clear();
	m_zoneBrush = m_zonePoint = m_zoneFallback = 0;

	if( !entities )
		return;

	// P15cv.4: the rescue zones, with the server's own rule (the same BuildZones: brush and point zones, else 4 m round every info_player_start)
	std::vector<tf_hostage_rules::Zone> brushAndPoint;
	std::vector<float> spawns;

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
		else if( !Q_stricmp( classname, "func_hostage_rescue" ))
		{
			Vector mins, maxs;
			if( SubmodelBounds( Find( ent, "model" ), submodels, numSubmodels, mins, maxs ))
			{
				const float mn[3] = { mins.x, mins.y, mins.z }, mx[3] = { maxs.x, maxs.y, maxs.z };
				brushAndPoint.push_back( tf_hostage_rules::BrushZone( mn, mx ));
			}
			continue;
		}
		else if( !Q_stricmp( classname, "info_hostage_rescue" ))
		{
			Vector o;
			if( ParseVector( Find( ent, "origin" ), o ))
			{
				const float f[3] = { o.x, o.y, o.z };
				brushAndPoint.push_back( tf_hostage_rules::PointZone( f ));
			}
			continue;
		}
		else if( !Q_stricmp( classname, "info_player_start" ))
		{
			Vector o;
			if( ParseVector( Find( ent, "origin" ), o ))
			{
				spawns.push_back( o.x ); spawns.push_back( o.y ); spawns.push_back( o.z );
			}
			continue;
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

		m.isBombSite = Q_stricmp( classname, "info_tf_objective" ) != 0;	// the two bomb classes
		m_objectives.push_back( m );
	}
	// the zones: the server's own rule on the same entities
	enum { kMaxZones = 64 };
	tf_hostage_rules::Zone built[kMaxZones];
	const int nSp = Q_min( (int)( spawns.size() / 3 ), (int)kMaxZones );
	const int nBp = Q_min( (int)brushAndPoint.size(), (int)kMaxZones );
	const int n = tf_hostage_rules::BuildZones( brushAndPoint.data(), nBp, nSp ? (const float ( * )[3])spawns.data() : nullptr, nSp, built, kMaxZones );
	m_zones.assign( built, built + n );
	for( int i = 0; i < n; i++ )
	{
		if( built[i].kind == tf_hostage_rules::ZoneKind::Brush ) m_zoneBrush++;
		else if( built[i].kind == tf_hostage_rules::ZoneKind::Point ) m_zonePoint++;
		else m_zoneFallback++;
	}
	RefreshVisible( false );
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
	{
		LogBombEntries();
		return 1;
	}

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

	LogBombEntries();
	return 1;
}

// P15i: one developer log line when the bomb entries of the radar list change (the evidence that a Special Force client was or was not sent the bomb)
void CMinimapMarkers::LogBombEntries()
{
	int kind = 0, n = (int)m_radar.size(), mates = 0, enemies = 0, hostages = 0;
	for( size_t i = 0; i < m_radar.size(); i++ )
	{
		if( tf_radar_rules::IsHostageEntry( m_radar[i].flags ))
			hostages++;
		else if( FBitSet( m_radar[i].flags, 1 ))
			mates++;
		else if( FBitSet( m_radar[i].flags, 2 ))
			enemies++;
	}
	if( mates * 1000 + enemies != m_loggedPlayers )
	{
		m_loggedPlayers = mates * 1000 + enemies;
		gEngfuncs.Con_DPrintf( "TFRADARRX players teammates=%d enemies=%d\n", mates, enemies );
	}
	if( hostages != m_loggedHostages )
	{
		m_loggedHostages = hostages;
		gEngfuncs.Con_DPrintf( "TFRADARRX hostages=%d\n", hostages );
	}
	for( size_t i = 0; i < m_radar.size(); i++ )
	{
		const int k = (int)tf_bomb_rules::RadarBombKindOf( m_radar[i].flags );
		if( k )
			kind = k;
	}
	if( kind != m_loggedBombKind )
	{
		m_loggedBombKind = kind;
		gEngfuncs.Con_DPrintf( "TFRADARRX bomb=%s entries=%d\n", kind == 1 ? "carried" : ( kind == 2 ? "dropped" : ( kind == 3 ? "planted" : "none" )), n );
	}
}

int CMinimapMarkers::MsgFunc_TFRadar( const char *name, int size, void *buf )
{
	return ParseRadar( (const byte *)buf, size );
}

void CMinimapMarkers::Collect( std::vector<MinimapMarker> &out ) const
{
	out = m_visible;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	std::vector<MinimapMarker> bombs;	// drawn above the others
	std::vector<MinimapMarker> hostages;	// P15cq.7: drawn under the players (right after the objectives)

	for( size_t i = 0; i < m_radar.size(); i++ )
	{
		const RadarEntry &e = m_radar[i];
		const bool isLocal = local && e.entindex == local->index;

		// P15cq.7 (H75): a hostage entry (bit 7, no other bit) is a hostage marker and never a teammate, enemy or bomb; the server sends it only to the team that controls it
		if( tf_radar_rules::IsHostageEntry( e.flags ))
		{
			MinimapMarker h;
			memset( &h, 0, sizeof( h ));
			h.type = MinimapMarkerType::Hostage;
			h.entindex = e.entindex;
			h.origin = e.origin;
			hostages.push_back( h );
			continue;
		}

		// in the PVS the entity origin is interpolated at frame rate (the radar is 5 Hz)
		Vector origin = e.origin;
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( e.entindex );
		const bool frozen = FBitSet( e.flags, 2 ) && !FBitSet( e.flags, 1 ) && FBitSet( e.flags, tf_radar_rules::kFlagLastKnown );	// P15by.1: a heard enemy stays where he fired
		if( !isLocal && !frozen && ent && ent->curstate.messagenum == r_currentMessageNum && ent->model )
			origin = ent->origin;

		bool teammate = FBitSet( e.flags, 1 );
		const bool lastKnown = !teammate && FBitSet( e.flags, 2 ) && FBitSet( e.flags, tf_radar_rules::kFlagLastKnown );
		bool enemy = FBitSet( e.flags, 2 );
		if( !isLocal && ( teammate || enemy ))
		{
			MinimapMarker m;
			memset( &m, 0, sizeof( m ));
			m.type = teammate ? MinimapMarkerType::Teammate : MinimapMarkerType::SpottedEnemy;
			m.entindex = e.entindex;
			m.lastKnown = lastKnown;
			m.tracked = !teammate && e.flags == tf_radar_rules::kFlagSpotted;	// P15cs.3: only a living nemesis is sent this (SPOTTED and nothing else)
			m.origin = origin;
			out.push_back( m );
		}

		// P15i: the bomb (carried: on the carrier's own marker; dropped, planted: an entry of its own), only in bomb defuse
		const tf_bomb_rules::BombKind kind = m_showBombRadar ? tf_bomb_rules::RadarBombKindOf( e.flags ) : tf_bomb_rules::BombKind::None;
		if( kind != tf_bomb_rules::BombKind::None )
		{
			MinimapMarker b;
			memset( &b, 0, sizeof( b ));
			b.type = MinimapMarkerType::Bomb;
			b.entindex = e.entindex;
			b.origin = isLocal ? local->origin : origin;
			b.bombKind = (unsigned char)kind;
			b.isLocal = isLocal;
			b.onEnemy = enemy;
			bombs.push_back( b );
		}
	}

	out.insert( out.begin() + m_visible.size(), hostages.begin(), hostages.end());	// under the players, over the objectives
	out.insert( out.end(), bombs.begin(), bombs.end());
}
