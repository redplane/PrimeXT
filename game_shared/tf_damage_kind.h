/*
tf_damage_kind.h - Tactical Force P15cd.2 / P15cd.3: the kind of a damage, from its engine DMG_ bits (pure, no engine calls)
Compiled into both DLLs. The masks are passed in so no engine header is needed (like tf_shield::HookReduces).
Priority: concussion, explosion, bullet, melee (slash or club), else other.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_damage_kind
{
enum class Kind : unsigned char { Other = 0, Bullet, Melee, Explosion, Concussion, Count };
struct Masks { int bullet, slash, club, blast, concussion; };	// the engine DMG_ bits, passed in
Kind FromBits( int bits, const Masks &m );
const char *Name( Kind k );	// "other", "bullet", "melee", "explosion", "concussion"; "" out of range
}
