/*
tf_net_models.h - Tactical Force P13n: the width of every networked model index (delta.lst) and the dev model padding helpers
Pure rule and data, compiled into both DLLs (no engine calls). A model index travels in 12 bits (FWGS MAX_MODEL_BITS, engine/common/protocol.h):
indices 0..4095. The engine CLAMPS a value that does not fit its field (net_encode.c Delta_ClampIntegerField), so a 10 bit field turns every index
above 1023 into 1023 (a wrong model on the client). The reader checks the real delta.lst text; it skips comments and matches struct and
field names as exact tokens.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

#include <stddef.h>

namespace tf_net_models
{
constexpr int kModelIndexBits = 12;				// FWGS MAX_MODEL_BITS
constexpr int kMaxModelIndex = ( 1 << kModelIndexBits ) - 1;	// 4095
constexpr int kMaxModelPad = 3300;				// tf_dev_model_pad ceiling (room for the map and the mod below 4096)

enum class FieldStatus : unsigned char { Ok = 0, NoStruct, NoField, Duplicate, NotInteger, BadBits };
struct FieldInfo { FieldStatus status; int bits; bool isSigned; float multiplier; };

// the field `fieldName` of the struct `structName`; text need not be NUL terminated
FieldInfo FindField( const char *text, size_t len, const char *structName, const char *fieldName );
typedef void ( *FieldVisitor )( const char *structName, const char *fieldName, const FieldInfo &info, void *user );
// visits every field in file order; returns the number of fields seen (a null visitor only counts)
int ForEachField( const char *text, size_t len, FieldVisitor fn, void *user );
const char *FieldStatusName( FieldStatus s );			// "" out of range

struct FieldRef { const char *structName; const char *fieldName; int expectedBits; };
extern const FieldRef kModelIndexFields[];
extern const int kModelIndexFieldCount;
bool IsModelIndexField( const char *structName, const char *fieldName );
unsigned MaxUnsigned( int bits );				// 1..32; 0 otherwise

int ClampPad( float requested );				// 0..kMaxModelPad; NaN and negative = 0
bool PadModelName( int i, char *out, size_t outSize );		// "models/tfpad/%04d.mdl"; false (and an empty buffer) for i outside 0..kMaxModelPad-1 or a short buffer
}
