/*
tf_bot_ghost_sneak.h - Tactical Force P15cu.6: ghost bots sneak and play the mission (engine-free, both DLLs)
The pure rules of the ghost bot's target (the mission first, then the lone player), the side it attacks a player from (his back, or the side the shield does not cover), the "never charge
a group" test, the sneaking pace, the held position a flashbang flank needs, the ambush spot score and the freeze guard. Server side: server/bot/tf_bot_ghost_run.cpp and
tf_bot_ghost_ambush.cpp. See TACTICAL_FORCE.md "Ghost bots sneak and play the mission (P15cu.6)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_weapon_tactics.h"
#include "tf_bot_shield.h"
#include "tf_bot_hostage.h"

namespace tf_bot
{
constexpr float kSneakM = 10.0f, kStandOffU = 64.0f, kFinalDashU = 96.0f, kHeldS = 3.0f, kHeldMoveU = 39.37f, kFreezeS = 2.0f, kFreezeM = 3.0f, kWaitSwitchS = 4.0f;
constexpr int kGroupWatchers = 2;
constexpr float kFlankEntryMinDeg = 60.0f, kAmbushMinM = 3.0f, kAmbushMaxM = 10.0f, kAmbushSpreadM = 8.0f, kAmbushRepickS = 45.0f, kPlantCoverM = 15.0f;
constexpr float kSneakViewNearDeg = 15.0f;

// ---- D6.1: the target ----
enum class GhostMission : unsigned char { None = 0, Vip, Bomb, Hostage };
enum class GhostTargetWhy : unsigned char { None = 0, Vip, Plant, PlantCover, Defuser, Escort, HostageHunt, Ambush, Lone, Nearest };
struct GhostTargetCand { int ent; bool known, isVip, defusing, leadsHostages; int watchersOfWay; float pathU; };
struct GhostTargetIn { GhostMission mission; bool iCarryC4, iAmPlantCover, bombPlanted; };
// index into c (-1 none) and the reason. Only known candidates count. Order: the mission reason (as_: the VIP; de_: the carrier plants and has no target, the cover bot takes a player within
// kAmbushMaxM of its path, a planted bomb: the defusers first; cs_ with hostages: the escort leader), then the lone player (fewest other Special Force who see the way in), then the shortest path.
// No candidate: -1 and the reason Ambush when the map has no mission, else None.
int PickGhostTarget( const GhostTargetIn &in, const GhostTargetCand *c, int n, GhostTargetWhy &why );
const char *GhostTargetWhyName( GhostTargetWhy w );

// ---- D6.2: the side to attack from ----
enum class AttackSide : unsigned char { Back = 0, Left, Right, Front };
// no shield: Back. In hand: Back, or the nearer side (Left / Right) when the back is watched. On the back: Front, or the nearer side when the front is watched; never Back.
AttackSide AttackSideFor( ShieldCarry carry, bool backWatched, bool leftNearer );
// offFacingDeg: signed -180..180, 0 = in front of him, + = his left. Back: |off| >= 135 (the rear 90 degrees); Left: 45..135 inclusive; Right: -135..-45; Front: |off| <= 45. NaN -> false.
bool InSideArc( AttackSide s, float offFacingDeg );
// the point kStandOff away from the target on that side (yaw 0 = +x; Left = +90 degrees); out has 3 floats (z copied)
void SidePoint( const float target[3], float targetYawDeg, AttackSide s, float standOffU, float out[3] );
const char *AttackSideName( AttackSide s );
const char *ShieldCarryName( ShieldCarry c );

// ---- D6.3: never charge a group ----
bool MayStartApproach( int watchersOfWay, bool targetBlindOrBusy );

// ---- D6.4: the sneaky pace ----
enum class SneakPace : unsigned char { Run = 0, Walk, Crouch };
struct PaceIn { float distU; bool targetBlindOrBusy, finalDash, fleeing, rush, inHisViewNear; int otherSeers; bool farSafeRun; };
// fleeing / rush / finalDash / blind-or-busy -> Run; a NaN distance -> Walk; beyond kSneakM (exclusive) Run when farSafeRun else Walk; within it Crouch when inHisViewNear or otherSeers > 0, else Walk
SneakPace PaceFor( const PaceIn &in );
const char *SneakPaceName( SneakPace p );

// ---- D6.5: the flashbang flank ----
bool IsHeld( float movedU, float sinceS, bool busy );		// moved less than kHeldMoveU over at least kHeldS and not busy
bool FlankEntryOk( float offFacingDeg );			// |off| >= kFlankEntryMinDeg (inclusive); NaN -> false

// ---- D6.6: the ambush spot ----
struct AmbushCand { float distToRouteU; bool seenFromRoute; bool corner; float nearestMateU; };
// < 0 refused (outside kAmbushMinM..kAmbushMaxM from the route, seen from the route, a mate's spot within kAmbushSpreadM, NaN); else 1 + (corner ? 1 : 0) + the nearness to the route inside the band (0..1)
float AmbushScore( const AmbushCand &c );

// ---- D6.7: still a fight ----
bool FrozenInFront( float distU, bool targetFacing, float heldS );	// within kFreezeM (inclusive), he faces the bot, for at least kFreezeS

// ---- P15cu.6b (D7): the led hostage, and the back arc of a blind or busy target ----
constexpr float kBlindArcMinS = 1.0f;		// a target blinded for at least this long is struck from his back, after the run round to it (less: the nearest way)
constexpr float kHostageHuntSeeM = 25.0f, kHostageHuntKeepS = 6.0f, kHostageHuntGiveUpS = 25.0f, kHostageHuntPauseS = 10.0f, kHostageStrikeU = 40.0f;
// D7.1 (P15cv.5, H127): the ghost bot hunts a hostage by the Rebel hunters' goal (tf_bot::RebelHunterGoal): a hostage it knows (seen, heard or its start place), the sneak approach
// D7.2: a knife swing at any living hostage (every state, H127); the lines of the old rule (a led hostage only) are gone
// D7.3: a hostage hunt waits for a group watching the way like any other approach (MayStartApproach); the rescue-about-to-finish exception is gone with the HunterPick rule
bool HostageHuntMayGo( int watchersOfWay );
// D7.7: the arc a swing may START from. The rear arc (InSideArc Back, 45 degrees each side of straight behind) let the dash begin at its edge and the hit land just outside it (the P15cu.6 logs: 7 of 24
// stealth swings hit 45-60 degrees off his rear); a swing at his back starts only within kStrikeBackHalfDeg (30) of straight behind, the sides are InSideArc. NaN -> false
constexpr float kStrikeBackHalfDeg = 30.0f;
bool InStrikeArc( AttackSide s, float offFacingDeg );
// D7.4: the swing at a blind (blinded for blindLeftS more seconds) or busy (planting, defusing) target comes from his back arc; blind for less than kBlindArcMinS or reloading: the nearest way. NaN -> false
bool WantsBackArc( float blindLeftS, bool planting );

// ---- P15cx.4 (H157, H142, H158): a near hostage first; the ghost's route spots ----
constexpr float kNearHostageM = 10.0f;		// straight line, the ghost's eye to the hostage's centre (= kSneakM)
constexpr float kNearHostageKeepM = 12.0f;	// a hostage already hunted stays the target up to this (no flip at the edge)
constexpr float kNearHostageRouteM = 15.0f;	// the walk to it (a hostage across a rail or a drop is not near)
constexpr float kHostageDashM = 3.0f;		// within this the ghost dashes
constexpr float kGhostKeepAwayM = 15.0f;	// a ghost spot is at least this far from every hostage start position
struct NearHostageIn { float distU; bool clearLine; float routeU; bool living; };	// living = not rescued, not dead
// living && clear line && distU <= 10 m && 0 <= routeU <= 15 m (a NaN or a negative route = no route: false)
bool HostageIsNear( const NearHostageIn &in );
enum class GhostFirst : unsigned char { None = 0, Hostage, SfPlayer };
// H157, then H142: a near hostage first, else the Special Force target (the leader of hostages first), else None
GhostFirst GhostFirstTarget( bool nearHostage, bool sfTarget );
// the go for a near hostage is held by nothing but a grenade throw in progress (not the ghost-wait, a Special Force player near, a recent hit, the ambush hold or an alarm answer)
bool NearHostageMayGo( bool throwing );
// the pace: the dash (run) within kHostageDashM or while any Special Force player sees the ghost; else the sneak walk
bool HostageDash( float distU, bool anySfSeesGhost );
// H142: a ghost spot on a hostage map: on an escort route only, outside every zone, at least kGhostKeepAwayM from every hostage start; else AmbushScore( c ). < 0 refused
float GhostRouteSpotScore( const AmbushCand &c, float toHostageStartU, bool insideZone, bool escortRoute );
}
