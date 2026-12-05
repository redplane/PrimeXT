/*
tf_weapon_pose.h - Tactical Force P15p phase B: the p_ model pose (pure, no engine calls)
A weapon's p_ model has idle (loaded) and idle_empty (empty). The pose follows the weapon's real ammo state in a player's hand, on a
player's back and lying on the ground. A model without an idle_empty sequence always shows sequence 0 (every weapon not migrated).
The two pose bits of a player (hand weapon empty, back weapon empty) travel in the player delta's playerclass together with the back
weapon id: bits 0-5 id, bit 6 hand empty, bit 7 back empty (8 bits in delta.lst; P15q: the id was bits 0-4 until the SG 552, id 33).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "studio.h"
#include "weapons/tf_shoot_anim.h"

namespace tf_weapon_pose
{
constexpr int kHandEmpty = 1, kBackEmpty = 2;		// pose bits of a player
constexpr int kIdBits = 6, kIdMask = 63;		// playerclass bits 0-5: the back weapon id (tf_back_weapon::kMaxId; P15q: 6 bits, was 5)
constexpr int kClassBits = 8;				// playerclass in delta.lst
constexpr int kHandShift = kIdBits, kBackShift = kIdBits + 1;

constexpr int PackPoseBits( bool hand, bool back ) { return ( hand ? kHandEmpty : 0 ) | ( back ? kBackEmpty : 0 ); }
constexpr bool HandEmpty( int bits ) { return ( bits & kHandEmpty ) != 0; }
constexpr bool BackEmpty( int bits ) { return ( bits & kBackEmpty ) != 0; }

// the networked playerclass of a player: the back weapon id (0..63) and the pose bits
constexpr int PackPlayerClass( int backId, int poseBits ) { return ( backId & kIdMask ) | ( HandEmpty( poseBits ) ? ( 1 << kHandShift ) : 0 ) | ( BackEmpty( poseBits ) ? ( 1 << kBackShift ) : 0 ); }
constexpr int BackIdOf( int playerClass ) { return playerClass & kIdMask; }
constexpr int PoseBitsOf( int playerClass ) { return PackPoseBits( ( playerClass >> kHandShift ) & 1, ( playerClass >> kBackShift ) & 1 ); }

// the sequence of a p_ model: empty -> "idle_empty", else "idle" (by name); a model without that label shows sequence 0
inline int PoseSequence( const studiohdr_t *hdr, bool empty )
{
	int seq = tf_shoot_anim::FindSequenceByLabel( hdr, empty ? "idle_empty" : "idle" );
	if( seq < 0 && empty )
		seq = tf_shoot_anim::FindSequenceByLabel( hdr, "idle_armed" );	// P15ac: a grenade model's pin-out pose (the "empty" bit of its hand pose means armed)
	return seq >= 0 ? seq : 0;
}

// what the renderer shows for a model of a weapon held by an entity: players follow their hand bit, anything else (NPCs) keeps sequence 0
inline int HandSequence( const studiohdr_t *hdr, bool isPlayer, int poseBits ) { return isPlayer ? PoseSequence( hdr, HandEmpty( poseBits ) ) : 0; }
// the back weapon entity's sequence from its owner's pose bits
inline int BackSequence( const studiohdr_t *hdr, int poseBits ) { return PoseSequence( hdr, BackEmpty( poseBits ) ); }
}
