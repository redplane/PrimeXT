/*
tf_nav_source.cpp - Tactical Force P15cb.1: where navigation comes from (R1) (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "tf_nav_source.h"

namespace tf_nav_source
{
static bool WaypointsWin( PwfState pwf, bool ignorePwf )
{
	return pwf == PwfState::Valid && !ignorePwf;
}

bool NeedsCache( PwfState pwf, bool meshAllowed, bool ignorePwf )
{
	return meshAllowed && !WaypointsWin( pwf, ignorePwf );
}

Source Choose( const Inputs &in )
{
	if( WaypointsWin( in.pwf, in.ignorePwf ))
		return Source::Waypoints;
	if( !in.meshAllowed )
		return Source::None;
	if( in.cache == CacheState::Valid )
		return Source::MeshCache;
	return Source::MeshGenerate;
}

const char *Name( Source s )
{
	switch( s )
	{
	case Source::Waypoints: return "waypoints";
	case Source::MeshCache: return "mesh-cache";
	case Source::MeshGenerate: return "mesh-generate";
	case Source::None: return "none";
	}
	return "?";
}

const char *PwfName( PwfState s )
{
	switch( s )
	{
	case PwfState::Valid: return "valid";
	case PwfState::Missing: return "missing";
	case PwfState::Invalid: return "invalid";
	}
	return "?";
}

const char *CacheName( CacheState s )
{
	switch( s )
	{
	case CacheState::NotRead: return "not-read";
	case CacheState::Valid: return "valid";
	case CacheState::Missing: return "missing";
	case CacheState::Stale: return "stale";
	case CacheState::Corrupt: return "corrupt";
	}
	return "?";
}
}
