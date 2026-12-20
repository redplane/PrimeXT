/*
tf_navmesh_file.h - Tactical Force P15cb.1: navigation mesh cache file maps/<map>.tfnav, format v1 (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_navmesh_types.h"
#include <stddef.h>

namespace tf_navmesh_file
{
struct Key { char mapName[32]; int32_t bspSize; uint64_t bspHash; uint64_t paramsHash; };

uint64_t Fnv1a64( const uint8_t *data, size_t size, uint64_t seed = 0xcbf29ce484222325ull );
uint64_t ParamsHash( const tf_navmesh::Params &p );		// FNV-1a 64 over each float's IEEE-754 bits in field order, then maxAreaSamples

enum class Check : uint8_t { Valid, Stale, Corrupt };
enum class Why : uint8_t { None, Magic, FileVersion, GeneratorVersion, MapName, BspSize, BspHash, Params, Counts, Truncated, Index, NonFinite, Checksum, TooBig };

constexpr size_t kHeaderBytes = 84, kChecksumBytes = 8, kAreaBytes = 58, kConnBytes = 13, kLadderBytes = 32, kSpotBytes = 17;

void Serialize( const tf_navmesh::Mesh &m, const Key &k, std::vector<uint8_t> &out );
// fills out only when the result is Valid; why gets the first failed check (None when Valid). Never reads outside data[0..size).
Check Parse( const uint8_t *data, size_t size, const Key &expected, tf_navmesh::Mesh &out, Why *why );
const char *WhyName( Why w );		// "none", "magic", "file-version", ..., "too-big"; "?" out of range
}
