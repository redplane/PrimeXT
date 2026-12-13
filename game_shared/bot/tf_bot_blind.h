/*
tf_bot_blind.h - Tactical Force P15ba.9: bots blinded by flashbangs, the retreat pick and the facing rule (pure, engine-free, compiled into both DLLs)
A flashbang blinds a bot by the rule that blinds a human in its place (tf_flashbang): the same strength, the same overlay curves decide when the bot sees
nothing (Blind), sees through a fading afterimage (Dazzled) and hears nothing (the ears ring). The reaction to it is the Retreat task: out of the threat's line
of fire, facing the threat, with a blind burst of fire when the weapon holds many rounds.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"

namespace tf_bot
{
constexpr float kBotBlindSee = 0.5f, kBotDazzle = 0.15f, kDazzleReactionScale = 2.0f;
constexpr int kBlindFireMinMag = 20, kBlindFireMinClip = 10, kBlindFireStopClip = 5, kBlindBurstMin = 3, kBlindBurstMax = 5;
constexpr float kBlindPauseMin = 0.4f, kBlindPauseMax = 0.8f, kBlindSpreadDeg = 6.0f;
constexpr float kRetreatRadius = 900.0f, kRetreatMinDist = 64.0f, kRetreatMaxAwayDeg = 100.0f, kRetreatMaxBackDeg = 90.0f;
constexpr float kFacePitchClamp = 30.0f;
constexpr float kRetreatThreatFresh = 3.0f;	// a remembered enemy newer than this is the threat

enum class Sight : unsigned char { Clear = 0, Dazzled, Blind };
float BlindLevel( float t, float afterimage, float effectTime );	// max( white, frame ) of tf_flashbang::OverlayAt: what covers a human's screen; 0 outside the duration
Sight SightAt( float level );						// >= kBotBlindSee Blind, >= kBotDazzle Dazzled, else Clear
bool DeafAt( float now, float muffleEnd );				// now < muffleEnd
float BlindFireChance( Personality p );					// Rusher 0.8, Normal 0.5, Careful 0.25
struct BlindFireIn { bool gun; int maxClip, clip; float roll; Personality p; };
bool BlindFireAllowed( const BlindFireIn &in );				// a gun with maxClip >= kBlindFireMinMag, clip >= kBlindFireMinClip, and roll < the personality's chance
struct BlindBurstIn { bool blind, frozen, friendInLine; int clip; float sincePhase; int roundsInBurst, burstSize; float pause; };
struct BlindBurstOut { bool attack; bool startPause; bool stop; };
BlindBurstOut DecideBlindBurst( const BlindBurstIn &in );		// pause > 0 and sincePhase < pause: the pause is running

float FacedLookYaw( bool faceOn, bool threatKnown, float threatYaw, float moveYaw );	// threatYaw when on and known, else moveYaw
bool BackTurned( float viewYaw, float threatYaw );					// |NormalizeAngle( view - threat )| > kRetreatMaxBackDeg
struct RetreatCand { float dist; bool reachable, ladderOnPath, blockedFromThreat; float awayDeg, threatDist; };
// the index of the chosen candidate, -1 none: rejected when nearer than kRetreatMinDist, unreachable, a ladder on its path, or toward the threat (awayDeg above
// kRetreatMaxAwayDeg); then the nearest one out of the threat's line of fire, else the one farthest from the threat
int PickRetreatNode( const RetreatCand *c, int n );
}
