/*
tf_nav_source.h - Tactical Force P15cb.1: where navigation comes from (R1: waypoints always win) (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <stdint.h>

namespace tf_nav_source
{
enum class PwfState : uint8_t { Valid, Missing, Invalid };
enum class CacheState : uint8_t { NotRead, Valid, Missing, Stale, Corrupt };
enum class Source : uint8_t { Waypoints, MeshCache, MeshGenerate, None };
struct Inputs { PwfState pwf; CacheState cache; bool meshAllowed; bool ignorePwf; };

// D2: false whenever waypoints win or the mesh is off (the cache is then never opened)
bool NeedsCache( PwfState pwf, bool meshAllowed, bool ignorePwf );
// D1 (R1): valid pwf (and not ignored) -> Waypoints; mesh off -> None; valid cache -> MeshCache; else MeshGenerate
// (CacheState::NotRead on the mesh branch gives MeshGenerate: "a mesh is needed"; the caller reads the cache and asks again)
Source Choose( const Inputs &in );
const char *Name( Source s );			// "waypoints", "mesh-cache", "mesh-generate", "none"; "?" out of range
const char *PwfName( PwfState s );		// "valid", "missing", "invalid"
const char *CacheName( CacheState s );	// "not-read", "valid", "missing", "stale", "corrupt"
}
