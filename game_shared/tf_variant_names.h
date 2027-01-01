/*
tf_variant_names.h - Tactical Force P15db.1 (V19): the variant names of a loadout, carried beside its wire (pure, no engine calls)
The wire cannot hold two 24-character names (the longest v6 wire is already 73 of 79 characters), so the client sends the client command
  tf_loadout_names 1 "<wire>" "<primary name>" "<secondary name>"      ("" = Default)
just before each wire it sends that has a variant name (join, Use now, a profile change). The server keeps, per player, the last kMaxNameSets
(wire -> names) pairs and looks the names up by the wire it actually applies. A bad name is ignored (Default), nobody is kicked for a name.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_loadout_choice.h"

namespace tf_variant_names
{
constexpr int kNamesVersion = 1, kMaxNameSets = 8, kNamesPerSecond = 8;
constexpr int kArgCount = 5;	// tf_loadout_names <version> "<wire>" "<primary>" "<secondary>"
constexpr const char *kCommand = "tf_loadout_names";

struct Names { char name[2][tf_loadout_choice::kVariantNameMax + 1] = { "", "" }; };	// "" = Default; [0] the Primary's, [1] the Secondary's
bool AnyName( const Names &n );

enum class Bad : unsigned char { None = 0, Args, Version, Wire };
struct Request
{
	char wire[tf_loadout_choice::kMaxWireLength + 1] = "";
	Names names;
	Bad bad = Bad::None;
	tf_loadout_choice::VariantName why[2] = { tf_loadout_choice::VariantName::Ok, tf_loadout_choice::VariantName::Ok };	// a name the rule refused (cleared)
	bool noAttachment[2] = { false, false };	// a name on a slot whose wire carries no attachment (cleared)
};
Request ParseRequest( int argc, const char *const *argv );	// argv[0] = "tf_loadout_names"
const char *BadName( Bad b );	// "none", "args", "version", "wire"

class Table
{
public:
	void Clear( void ) { m_count = 0; }
	void Put( const char *wire, const Names &n );		// most recent first, the same wire replaced, at most kMaxNameSets
	const Names *Find( const char *wire ) const;		// nullptr when unknown
	int Count( void ) const { return m_count; }
private:
	struct Entry { char wire[tf_loadout_choice::kMaxWireLength + 1]; Names names; };
	Entry m_entry[kMaxNameSets];
	int m_count = 0;
};

bool Format( char *out, int size, const char *wire, const Names &n );	// the client's command text (quoted); false when it does not fit
}
