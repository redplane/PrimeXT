/*
tf_zombie_hud.h - Tactical Force P15ci.2: the client side of the zombie HUD
The TFZombie user message (byte kind, byte phase, byte countdown, short health, byte skill state, byte skill tenths) carries a zombie's real health: the stock Health message holds one byte
(at most 255), a Classic zombie has 2500. While the server says "zombie" (health >= 0) the HUD health slot shows that number and the armour row shows 0. P15ci.3 adds the countdown, P15ci.4 the skill bar.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_zombie_hud
{
int MsgTFZombie( const char *pszName, int iSize, void *pbuf );	// the TFZombie user message
void Reset( void );		// a new map: not a zombie
// P15ci.5: the live HUD state, saved and put back, so a self-test that needs "told nothing" does not depend on (or disturb) what the host client was told (a zombie host)
struct State { int health, phase, left, skillState, cue; float skillEnd, cueUntil; int kind; bool mix; float pickAt; int maxHealth; };	// P15cr.4: kind, mix, pickAt; P15cs.1: maxHealth
State Save( void );
void Restore( const State &s );
bool IsZombie( void );		// the server says this client is a living zombie
int Health( void );		// his real health, -1 when not a zombie
int MaxHealth( void );		// P15cs.1: his start health from TFZombie (a nemesis 10000), -1 when not a zombie or the server's message is older: the HUD health field has 5 cells above 9999
int DisplayHealth( int stockHealth );	// the number the health slot draws: the zombie health while a zombie, else the stock one
int DisplayArmour( int stockArmour );	// 0 while a zombie, else the stock one
// P15ci.3: the round state the server sends: the wire phase (0 no live round, 1 countdown, 2 waiting for players, 3 selected) and the whole seconds of countdown left
int WirePhase( void );
int CountdownLeft( void );
void DrawCentreText( void );	// "Zombies appear in N" / "Waiting for players" in the centre of the screen; P15ci.4: and the short skill refusal under it
// P15ci.4: the skill: the wire state (0 Ready, 1 Active, 2 Cooldown) and the seconds left, counted down on the client's own clock from the tenths the server sent
int SkillState( void );
float SkillLeft( void );
// P15cr.4: the round kind the server sends (0 Classic, 1 Survivor, 2 Nemesis: P15cs.1) and whether the match type is Mix; the "You are a SURVIVOR / ZOMBIE" (Nemesis: "You are the NEMESIS" / "The Nemesis has appeared") text shows 3 s from the pick
int RoundKind( void );
bool MixMatch( void );
bool PickTextShown( void );	// the pick text is up now (3 s from the countdown ending in a Survivor or Nemesis round)
bool TeammatesAreNemeses( void );	// P15cs.1: this client is a living nemesis in a Nemesis round after the pick: the tags of his teammates read "Nemesis <name>"
void DrawSkillBar( int x, int y, int w );	// the bar and its label ("SPRINT 7.3" / "READY IN 12" / "READY") just above the health panel box (x, y, w); nothing unless he is a zombie
}
