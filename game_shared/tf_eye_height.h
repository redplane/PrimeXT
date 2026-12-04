/*
tf_eye_height.h - Tactical Force P15z: the first-person camera height per player state (pure rules, no studio or engine dependency).
The heights of a player model come from tf_eye_model (computed once when the model is precached on the server) and reach the shared movement
code of the server and of the client prediction through the player's physics info key "tfeye" ("<stand>,<duck>,<swim>,<jump>").

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

namespace tf_eye
{
enum State : int { kStand = 0, kDuck = 1, kSwim = 2, kJump = 3, kStateCount = 4 };
struct Heights { float h[kStateCount]; };	// view_ofs z per state, relative to the origin of that state's hull

constexpr float kStockStand = 28.0f, kStockDuck = 12.0f;	// stock HL (util.h VEC_VIEW / VEC_DUCK_VIEW, unchanged for NPCs)
constexpr float kStandHullTop = 36.0f, kStandHullBottom = -36.0f, kDuckHullTop = 18.0f, kDuckHullBottom = -18.0f;
constexpr float kDuckOriginShift = 18.0f;	// VEC_DUCK_HULL_MIN - VEC_HULL_MIN (the duck blend's fMore)
constexpr float kQuantum = 0.25f;		// the stored heights are multiples of this
constexpr float kApproachPerMsec = 1.0f / 16.0f;	// 62.5 units per second, exact in float
constexpr const char *kPhysKey = "tfeye";
constexpr int kKeyMaxLen = 64;

Heights Stock( void );				// { 28, 12, 28, 28 }
const char *StateName( int s );			// "stand" "duck" "swim" "jump", "?" otherwise
float StockFor( int s );
float HullTop( int s );
float HullBottom( int s );
float Quantize( float z );			// floor( z * 4 + 0.5 ) / 4; NaN stays NaN

enum class Verdict : unsigned char { Eye, Hull, Below, Missing };
// computed false or non-finite -> stock, Missing; > HullTop -> stock, Hull; <= HullBottom -> stock, Below; else Quantize( z ), Eye
float ApplyHullRule( int s, float rawZ, bool computed, Verdict *verdict );
const char *VerdictName( Verdict v );

int Format( const Heights &h, char *out, int outSize );	// "%g,%g,%g,%g"; returns the length, 0 on a too-small buffer
bool Parse( const char *text, Heights *out );		// exactly 4 finite numbers, each in ( HullBottom, HullTop ] of its state; else false, *out untouched

struct MoveInput
{
	bool dead, noMove /* MOVETYPE_NONE */, inDuckBlend /* bInDuck */, ducking /* FL_DUCKING */;
	bool onLadderOrNoclip /* on a ladder, MOVETYPE_FLY or MOVETYPE_NOCLIP */, inWater /* PM_InWater() */, onGround /* onground != -1 */;
};
bool PickState( const MoveInput &in, int *state );	// false = leave view_ofs alone (dead, noMove, inDuckBlend); order: ducking, ladder / noclip, water, air, ground
int NonDuckState( const MoveInput &in );		// PickState as if not ducking and not blending (the duck blend's start)
float Approach( float current, float target, int msec );	// msec <= 0 -> current; moves by msec * kApproachPerMsec, never past target
float DuckBlend( const Heights &h, int startState, float fraction );	// ( h[kDuck] - kDuckOriginShift ) * f + h[startState] * ( 1 - f )
}
