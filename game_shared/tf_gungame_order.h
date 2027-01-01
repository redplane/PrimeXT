/*
tf_gungame_order.h - Tactical Force P15dc.1: the weapon order of a Gun game match (Sequential or Random)
Pure rules, compiled into the server, the client and the menu DLL (task 100 uses it in the Create Server screen, the vote and the server list). No engine calls.
The host's setting is the server cvar tf_gungame_order ("random" the default, "sequential"); it is read once per map load and used only when the map plays Gun game.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_gungame_order
{
enum class Order : unsigned char { Sequential = 0, Random, Count };	// the tile / segment order "Sequential, Random" (O13)
constexpr Order kDefaultOrder = Order::Random;

const char *Word( Order o );		// "sequential", "random"; "" for Count
const char *Label( Order o );		// "Sequential", "Random"; ""
// a word or a label, letter case and spaces ignored ("Sequential", " RANDOM "); false (out = Random) for anything else, nullptr and ""
bool FromWord( const char *text, Order &out );
Order FromSaved( const char *saved );	// FromWord, else kDefaultOrder
}
