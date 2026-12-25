/*
tf_bot_ghost.h - Tactical Force P15cf.9: Special Force bots hunt ghosts by "shooting to check" (engine-free, both DLLs)
What a Special Force bot may notice of a ghost (decision 20), the worse aim against him, the checking cues and the Listen -> Check -> Attack state of one bot (decision 24).
Server side: server/bot/tf_bot_ghost_server.h and tf_bot_ghost_run.cpp. See TACTICAL_FORCE.md "Special Force bots in a Ghost match (P15cf.9)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_weapon_tactics.h"
#include "weapons/tf_grenade.h"

namespace tf_bot
{
constexpr float kGhostSightM = 10.0f, kGhostTouchM = 3.0f, kHitNoticeSeconds = 1.5f, kGhostAimFactor = 0.5f;				// D9.3, D9.4
constexpr float kFootstepReachU = 400.0f, kCueGap = 0.5f, kCueMaxAge = 1.5f, kCheckRearm = 1.0f, kCheckShotGap = 0.35f, kAttackWindow = 3.0f;	// D9.5, D9.7, D9.8
enum class NoticeWhy : unsigned char { None = 0, Hit, Touch, Sight };
// D9.3: sinceHitByHim < 0 = never hit by him. A hit within kHitNoticeSeconds wins (even when still), then still -> None, then touch (< 3 m, no trace), then sight (< 10 m with a clear view). NaN -> None.
NoticeWhy NoticesGhost( bool still, float distU, bool sees, float sinceHitByHim );
const char *NoticeWhyName( NoticeWhy w );		// "none" "hit" "touch" "sight"
float GhostAimAccuracy( float accuracyPct );		// D9.4: x kGhostAimFactor, clamped 0..100, NaN -> 0
// P15cl.2 (human 2026-12-25): a Special Force bot lands 30 % fewer aimed shots on a ghost than the P15cf.9 rule gives, at every distance (the share at the real distance of the shot)
constexpr float kGhostSfHitCut = 0.70f, kGhostSfMinDistU = 32.0f;
// the aim cone (degrees) whose modelled hit share at distU is kGhostSfHitCut x the share of today's cone; accuracyPct is the 20 m share after GhostAimAccuracy. distU NaN or < 32 -> 32 u; at most kMaxDeviationDeg; accuracy 0 / NaN -> the cap
float GhostSfAimConeDeg( float accuracyPct, float distU, bool targetCrouched );
int CheckShots( WeaponKind k, float roll );		// D9.7: a shotgun 1, else 2 (roll < 0.5) or 3
enum class CheckMode : unsigned char { Semi = 0, Tap, Shotgun };
CheckMode CheckModeFor( WeaponKind k, bool hasSemi );	// D9.7: a shotgun fires its one shot; a weapon with a semi-auto mode uses it; an auto-only weapon taps single shots (one command each)
const char *CheckModeName( CheckMode m );			// "semi" "tap" "shotgun"
struct Cue { int ghost; Vec3 pos; float time; float dist; };
int PickCue( const Cue *c, int n, float now );		// D9.7: the freshest cue not older than kCueMaxAge (ties: the nearest); -1 none
enum class CheckPhase : unsigned char { Listen = 0, Check, Attack, Probe };	// P15cl.3: Probe appended (a probing shot at a place with no cue)
struct CheckState { CheckPhase phase = CheckPhase::Listen; int ghost = 0; Vec3 point = {}; int shotsLeft = 0; float nextShotAt = 0.0f, attackUntil = 0.0f, lastCheckEnd = -100.0f; };
void OnCue( CheckState &s, const Cue &c, int shots, float now, bool fighting, bool blind );	// Listen -> Check, unless fighting, blind, no shots or checked less than kCheckRearm ago
void OnShotFired( CheckState &s, float now );		// Check: one shot less, the next one kCheckShotGap later; none left -> Listen (lastCheckEnd = now)
void OnHitGhost( CheckState &s, int ghost, const Vec3 &at, float now );	// any phase -> Attack, attackUntil = now + kAttackWindow (a new hit restarts it)
void Tick( CheckState &s, float now );			// Attack past attackUntil -> Listen (lastCheckEnd = now)
const char *CheckPhaseName( CheckPhase p );		// "listen" "check" "attack" "probe"

// ---- P15cf.10: Rebel bots play as ghosts (D10.3 - D10.9) ----
constexpr float kSfFresh = 3.0f, kSafeRunM = 20.0f, kSfViewHalfDeg = 50.0f, kRunHold = 1.0f;				// D10.2, D10.3
constexpr float kChargeM = 10.0f, kBusyOffDeg = 30.0f, kCircleSeconds = 2.0f, kStalkBackU = 128.0f, kFlashWaitMax = 2.0f;	// D10.6, D10.7
constexpr float kFleeHealth = 40.0f, kFleeMinPathM = 15.0f, kFleeSearchU = 2400.0f, kResumeQuiet = 10.0f, kFleeCooldown = 12.0f;	// D10.8
constexpr float kGhostRushLeft = 45.0f, kPlantSlack = 10.0f;								// D10.9
bool InSfView( float angleOffAimDeg, bool clearTrace );			// D10.3: angle <= kSfViewHalfDeg and a clear trace from his eye to the bot's chest
bool SafeToRun( float nearestKnownSfU, bool inAnyKnownSfView );		// D10.3: nothing known within kSafeRunM and not in any known view (no known SF: pass +inf); NaN -> false
struct GhostAttackIn { float distU; bool inHisView, reloading, plantingOrDefusing, blinded, firingElsewhere; float aimOffDeg; bool otherSfSeesMe; };
bool GhostAttackSafe( const GhostAttackIn &in );					// D10.6: within kChargeM, nobody else sees the bot, and the target is unaware (not in his view) or busy
bool ShouldFlee( float health, int sfSeenMe, int sfAware, float sinceLastResume );	// D10.8: health < kFleeHealth and seen, or 2+ aware; never within kFleeCooldown of the last resume
bool FleeSpotOk( float pathU, bool visibleFromAnyAware );			// D10.8: the path is more than kFleeMinPathM and no aware player sees the spot
bool ShouldResume( float quietSeconds );					// D10.8: >= kResumeQuiet
bool CarrierMustRush( float roundLeft, float pathToSiteU );			// D10.9: roundLeft < max( kGhostRushLeft, path / walk speed + kPlantSlack )

// ---- P15cf.11 (D30): the speed of a Rebel ghost bot's step. Precedence Flee > Attack > Rush > Safe > Walk ----
enum class GhostRunWhy : unsigned char { Walk = 0, Safe, Rush, Attack, Flee };
struct GhostStepIn { bool fleeing; bool safeRun; bool runHoldOver; bool rush; bool attackRun; };	// fleeing = on the way to the spot; attackRun = atkSafe && !chargeWant
GhostRunWhy GhostStepRuns( const GhostStepIn &in );		// a fleeing bot always runs; otherwise D10.3 (safeRun && runHoldOver), D10.9 (rush) or D10.6 (attackRun) runs, else Walk
const char *GhostRunWhyName( GhostRunWhy w );			// "walk" "safe" "rush-plant" "attack" "flee"
inline bool Runs( GhostRunWhy w ) { return w != GhostRunWhy::Walk; }

// ---- P15cj.1 (human 2026-12-24): the ghost bots carry the shield and the flashbang and use them on the way to the Special Force player (D7, D8) ----
// D7: how a ghost bot that carries the shield covers its approach: the aggressive one (Rusher) keeps the knife in hand and its back (the shield on it) toward him (Back); the neutral (Normal) and
// the defensive (Careful) hold the shield in hand toward him (Front); a bot with no shield has no style (None)
enum class GhostShieldStyle : unsigned char { None = 0, Back, Front };
GhostShieldStyle GhostShieldStyleFor( bool carriesShield, Personality p );
const char *GhostShieldStyleName( GhostShieldStyle s );		// "none" "back" "front"
constexpr float kGhostApproachM = 20.0f;			// the approach starts when the target is within this (= kSafeRunM)
constexpr float kGhostFlashM = 12.0f;				// the flashbang is thrown from within this (the flashbang's throw range)
constexpr float kGhostShieldDropM = 4.0f;			// a front-shield bot with no flashbang to throw draws the knife and charges within this
constexpr float kGhostFlashWaitMax = 3.0f;			// s: the wait for a throw in progress and for the burst (the throw animation plus the 1.5 s fuse)
constexpr float kGhostFlashSearchS = 2.0f;			// s: no landing found in this time: the flash is given up (flashDone, why=no-landing)
enum class GhostApproachStep : unsigned char { Stalk = 0, ShieldFront, ShieldBack, Flash, Charge };
struct GhostApproachIn { GhostShieldStyle style; bool hasFlash, flashDone, flashWaiting; float distU; bool attackSafe, targetAware; bool guessBlind = false; };	// P15cl.4: guessBlind appended (default false: the order is unchanged)
// D8: what the ghost bot does on its way to the Special Force target this step. First match wins: (0) a NaN distance -> Stalk; (1) flashWaiting -> Flash; (1a) P15cl.4: guessBlind within kFlashChargeM -> Charge; (1b) beyond kGhostApproachM -> Stalk;
// (2) a flashbang not thrown yet within kGhostFlashM -> Flash; (3) attackSafe and (flash thrown or none) -> Charge; (4) style Front: beyond kGhostShieldDropM -> ShieldFront, within it -> Charge;
// (5) style Back and the target aware of the bot -> ShieldBack; (6) otherwise Stalk (P15cf.10: stalk to his back, wait or circle). The edges 12 m and 4 m are inclusive.
GhostApproachStep NextGhostApproach( const GhostApproachIn &in );
const char *GhostApproachStepName( GhostApproachStep s );	// "stalk" "shield-front" "shield-back" "flash" "charge"

// ---- P15cl.4 (human 2026-12-25): a ghost bot attacks the Special Force players it GUESSES a flashbang blinded ----
constexpr float kGuessBlindMin = 0.5f, kGuessBlindShare = 0.8f, kFlashChargeM = 15.0f, kFlashChargeSlack = 0.5f, kBurstNoticeM = 25.0f;	// L4.3 L4.5; kSfFresh (3 s) is the age of what it knows
// what the bot knows: the burst to his LAST KNOWN eye (distance, wall thickness and a blocked eye line from a world trace), the time since the burst. Nothing here is a player's real state.
struct GuessBlindIn { float distU; float wallU; bool eyeBlocked; float sinceBurst; };
// seconds of guessed blindness left, 0 = not blind: the strength the flashbang gives at that distance and wall, facing the burst (facing changes only 5 %); under kGuessBlindMin -> 0;
// else kGuessBlindShare x the effect time of that strength - sinceBurst, at least 0. A NaN or negative input -> 0.
float GuessBlindLeft( const tf_grenade::Def &flash, const GuessBlindIn &in );
// the charge is worth it: the path is at most kFlashChargeM (inclusive) and the run at tf_speed::kGhostRunSpeed plus kFlashChargeSlack fits in the guessed time left. NaN -> false.
bool FlashChargeWorth( float pathU, float leftS );

// ---- P15cl.5 (human 2026-12-25): ghosts that stay together are a group: they share what a flashbang guess says and rush together ----
constexpr float kGhostGroupLinkM = 8.0f, kGhostGroupDzU = 96.0f, kGroupFlashStartM = 12.0f;	// L5.1: each member within 8 m (horizontal) of another and 96 u (height); a group's flash start is within the throw range
constexpr int kGroupAttackersPerSf = 2;								// L5.3
struct GhostGroupPos { float x, y, z; };
// connected components of "within linkU horizontally and maxDzU in height" (inclusive); group[i] = 0.. in order of the first member; returns the group count; a NaN position is alone; n <= 0 -> 0
int GhostGroups( const GhostGroupPos *p, int n, float linkU, float maxDzU, int *group );
// L5.3: the index of the nearest player (distU) that is worth the run (leftS > 0 and not NaN distance) and has fewer than kGroupAttackersPerSf attackers; else the nearest worth; -1 none. Ties: the lower index.
int PickGroupTarget( const float *distU, const int *attackers, const float *leftS, int n );
// L5.4: a group of 2 or more charges although watchersNotBlind Special Force players who are not guessed blind see a member, while the group is bigger than they are. A negative count -> false.
bool GroupChargeSafe( int groupSize, int watchersNotBlind );
// L5.5: which member throws the group's flash: the nearest (distU) of those that hold a flashbang (hasFlash) within kGroupFlashStartM (inclusive); -1 when none or when the group's flash is already on the way (busy)
int GroupFlashStartAsk( const float *distU, const bool *hasFlash, int n, bool busy );

// ---- P15cl.6 (human 2026-12-25, L6.1 - L6.6 "Defaults OK"): a wounded ghost weighs his teammates against the Special Force near him ----
constexpr float kLowHealthEnemyM = 20.0f, kRevengeSeconds = 30.0f, kLowOrderValidS = 2.0f, kLowPushHoldS = 8.0f;	// the enemy radius, the stalk after a flee, how long a group order waits for a flee spot, how long a push target is kept
constexpr int kRevengeMax = 3;
enum class LowHealthChoice : unsigned char { None = 0, Attack, Flee };
// L6.1 - L6.3: health < kFleeHealth and enemiesNear > 0 (the Special Force players the group knows within kLowHealthEnemyM); `teammates` = the other ghosts of his group (he is not counted; a negative count is 0).
// Fewer teammates than enemies -> Flee; as many or more -> Attack. Within kFleeCooldown of the last resume a Flee becomes None (no flee in the cooldown, as P15cf.10); NaN health, health >= kFleeHealth or no enemy -> None.
LowHealthChoice ChooseLowHealth( float health, int teammates, int enemiesNear, float sinceLastResume );
const char *LowHealthChoiceName( LowHealthChoice c );	// "none" "attack" "flee"
// L6.6: the full-health "2 or more aware" flee is skipped when the ghost has as many teammates as there are aware Special Force players or more
bool AwareFleeStays( int teammates, int aware );
}
