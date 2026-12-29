/*
tf_bot_zombie.h - Tactical Force P15ci.5 / P15ci.6: the bots of a Zombie match (engine-free, both DLLs)
P15ci.6 (end of the file): the team phase (surprise or swarm), the target choices, the gather and rush, flee and heal, the last stand and the skill rule of the zombie bots.
The personality names, the drift of a neutral bot that was infected twice, the camp spot score, the groups, "grouped or alone", the back-away rule, the fire mode
a grouped or lone bot wants and the guard of a grenade against the humans near its aim point. Server side: server/bot/tf_bot_zombie_server.h and tf_bot_zombie_run.cpp.
See TACTICAL_FORCE.md "Bots in a Zombie match (P15ci.5)".

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_bot_types.h"
#include "tf_bot_weapon_tactics.h"
#include "tf_zombie_rules.h"	// P15cr.1: kHealCapPercent, HealCap

namespace tf_bot
{
constexpr float kGroupRadiusM = 6.0f, kBackAwayM = 8.0f, kBackAwayClearBehindM = 4.0f, kSpotSeparationM = 6.0f;	// D5.4 - D5.6
constexpr int kGroupMax = 4, kGroupedMates = 2, kDriftInfectedRounds = 2;						// D5.3 - D5.5
constexpr float kCampHeightCapU = 384.0f, kCampHeightStepU = 48.0f;							// D5.4: the score counts a height gain up to 8 m, one point per 48 u
constexpr int kCampApproachCap = 8;												// D5.4: the score counts at most 8 ways in
enum class HumanRole : unsigned char { None = 0, Hunter, Holder };

const char *ZombieTraitName( Personality p );			// D5.1 (Z26): Normal "neutral", Rusher "aggressive", Careful "defensive"; anything else "?"
const char *HumanRoleName( HumanRole r );			// "none" "hunter" "holder"
// P15ci.5c: no roll at the countdown's end: every human bot is a Holder, and only an aggressive bot hunts, after its group had no zombie contact for kHuntQuietS (HuntChance, RollRole and RerollAllowed are gone)
Personality DriftedTrait( Personality base, int infectedRounds );	// D5.3 (Z28): Normal -> Careful from kDriftInfectedRounds; Rusher and Careful never change
// D5.4: higher is better, < 0 = not reachable in the countdown (or an unusable input: NaN, negative path, no speed, no time)
float CampSpotScore( float heightAboveSpawnU, int approaches, float pathU, float countdownLeft, float runSpeed );
bool IsGrouped( int matesWithinRadius );			// D5.5: at least kGroupedMates other living humans within kGroupRadiusM
bool BackAway( float nearestZombieU, bool floorBehind, bool zombieBehindWithin4m );	// D5.6
// D5.7: the fire mode of a rifle or SMG: grouped -> full auto; alone -> burst, else semi, else full auto in short bursts of 2 (roll < 0.5) or 3; every other kind -> mode 0 (leave as today)
ModeWant ZombieModeWant( WeaponKind k, bool grouped, int supportedMask, float roll );
// D5.7a: a grenade is never thrown when a living human (bot or player, the thrower excluded) stands within `radiusU` of the aim point; NaN counts as inside
bool GrenadeHumanGuard( const float *humanDistU, int n, float radiusU );	// true = the throw may go on
// D5.4: groups of at most kGroupMax: the first unassigned bot and its nearest unassigned bots (the order of the array decides ties). group[i] = 0..; returns the number of groups
struct GroupPos { float x, y, z; };
int MakeGroups( const GroupPos *p, int n, int *group );

// P15ci.5b (gap 2): the groups were made first (by straight-line nearness) and the spot was judged on ONE member's route, so the rest of a group often had 40 to 70 m to go (arrival
// 40 to 50 % in the 20 s countdown, most of the late ones still running at full speed at 0). Now the spot is chosen first and every bot is assigned to a spot it can reach:
// a bot's budget is the route it really covers in the countdown (its run speed x kSpotTravelShare, after kSpotStartupS of the build, the first plan and the stagger), the cost of a bot to a spot
// is its own route, and a group is the bots a spot takes (at most kGroupMax, the cheapest routes first), the most bots first, then the better spot.
constexpr float kSpotStartupS = 2.0f, kSpotTravelShare = 0.8f;
constexpr float kBlockedArriveM = 2.5f, kBlockedArriveS = 1.0f;	// a bot held up by its mates within this of its place (speed under kBlockedSpeedU) for this long is at its place
constexpr float kBlockedSpeedU = 20.0f;
float SpotBudgetU( float runSpeed, float countdownLeftS );	// runSpeed x kSpotTravelShare x ( countdownLeft - kSpotStartupS ), 0 when unusable (NaN, no speed, no time)
bool ArrivedAtPlace( float distU, float speedU, float blockedForS, float arriveU );	// within arriveU of the place, or within kBlockedArriveM and held up for kBlockedArriveS
// costU[b * nCands + c]: the route of bot b to spot c in units (< 0 or NaN: no route); budgetU[b]: the bot's budget; score[c] the spot's own score (higher is better); cand / taken: positions
// (a spot is never within separationU of another group's spot); spotOf[b] must be -1 on entry for a bot to assign (a value >= 0 is kept and its spot is not offered again). Returns the bots newly assigned.
int AssignSpots( const float *costU, int nBots, int nCands, const GroupPos *cand, const float *score, const float *budgetU, int maxPerSpot, float separationU, const GroupPos *taken, int nTaken, int *spotOf );

// Task zombie-bot-group-4: groups of up to kGroupMax (4) again. The spawns are scattered over the whole map, so a camp waypoint alone was rarely within the budget of three or four bots
// (39 groups of 1 and 21 of 2 in 9 rounds). The spot candidates now also hold meeting points: the centre of a bot and its k nearest mates (k = 1 .. kGroupMax - 1), moved onto the best waypoint near it.
// MeetingCentre: the centre of bot `seed` and its `mates` nearest other bots (straight line, the array order decides ties); false when the input is unusable (no bots, seed out of range, mates < 1,
// fewer than `mates` other bots, NaN in a used position). `used` (optional, can be null) receives the number of bots in the centre.
constexpr float kMeetSnapM = 10.0f;		// a meeting point is the best waypoint within this of the centre, else the waypoint nearest to it
bool MeetingCentre( const GroupPos *p, int n, int seed, int mates, GroupPos &centre, int *used );

// ---- P15ci.5c: human bots take high ground first, hunt only after a quiet time. Server side: tf_bot_zombie_server.h / tf_bot_zombie_run.cpp ----
constexpr float kHighGroundMinU = 96.0f, kReliefRadiusM = 6.0f, kJumpWayWeight = 0.5f, kWaysCap = 8.0f, kHighDropCapU = 384.0f;	// D1, D2
constexpr int kRoomMinPoints = 3;									// D1 (c): of 8 points 48 u around the spot
constexpr float kHighExtraS = 10.0f, kLateWalkS = 15.0f;						// D3, D4 (HG4)
constexpr float kHuntQuietS = 45.0f, kNeverHunt = -1.0f, kHuntOverLostS = 10.0f, kHuntGiveUpS = 90.0f;	// D7, D8 (HG1, HG3); kHuntGiveUpS: a hunt that never got to fight in this long (a target no route leads to) ends too
// D1 (b): the largest drop of the open directions (drops[i] < 0: that direction is blocked or has no sample); NaN entries skipped; 0 when none
float OverlookDropU( const float *drops, int n );
bool HasRoom( int pointsWithFloor, int pointsTested );			// D1 (c): at least kRoomMinPoints points with floor; false for bad counts
float WaysIn( int walkLinksIn, int jumpLinksIn );			// D1: walk + kJumpWayWeight x jump; a negative count -> -1
constexpr float kHighWaysMax = 4.0f, kLateBadM = 15.0f;	// "few ways in": a spot with more ways in than this is no high ground (ways 6.5 on cs_italy_cz node 280 sent groups across the map for nothing); a member that stops this far from its place drops the spot for the map
bool FewWaysIn( float waysIn );			// 0 <= waysIn <= kHighWaysMax; NaN false
float HighGroundScore( float overlookDropU, float waysIn );		// D2: < 0 when not high ground (drop under kHighGroundMinU) or an unusable input
// D3: like AssignSpots, but the best score first (each spot takes up to maxPerSpot bots that reach it, the cheapest routes first); same arrays and return
int AssignHighSpots( const float *costU, int nBots, int nCands, const GroupPos *cand, const float *score, const float *budgetU, int maxPerSpot, float separationU, const GroupPos *taken, int nTaken, int *spotOf );
// P15ci.5d (C1, pass B): like AssignHighSpots, but the nearest first: costS[b * nCands + c] is the learned trip time (T80, seconds) of bot b to spot c, availS[b] the time it has; the cheapest pair first,
// the spot's score only breaks a tie; each spot takes up to maxPerSpot bots that reach it. Same arrays and return as AssignHighSpots.
int AssignNearestHighSpots( const float *costS, int nBots, int nCands, const GroupPos *cand, const float *score, const float *availS, int maxPerSpot, float separationU, const GroupPos *taken, int nTaken, int *spotOf );
bool KeepWalkingToSpot( float sinceCountdownEndS );			// D4: [0, kLateWalkS); NaN false
float HuntQuietFor( Personality p );					// D7 (HG2): an aggressive bot kHuntQuietS, every other kNeverHunt
// D7: true when the trait's quiet time is reached and the bot is settled (at its place, or its late walk is over); quietOverrideS > 0 replaces the real quiet time (the test build's tf_dev_bot_zombie_quiet); NaN false
bool HuntDue( Personality p, float quietS, bool settled, float quietOverrideS = 0.0f );
bool HuntOver( bool targetAlive, bool foughtSinceStart, float sinceZombieSeenS, float huntAgeS = 0.0f );	// D8 (HG3): the target is dead, or the bot fought and has seen no zombie for kHuntOverLostS, or (huntAgeS) it never fought in kHuntGiveUpS

// ---- P15ci.6: the zombie bots (D6.1 - D6.6). Server side: server/bot/tf_bot_zombie_team.cpp (the team) and tf_bot_zombie_ai_run.cpp (one bot) ----
constexpr float kSwarmShare = 0.40f, kZombieRushM = 20.0f, kSprintRushM = 15.0f;		// Z31, D2.3 (P15cp.2: a stalking zombie runs, and rushes from 20 m, was 5), D6.6 (kRushM is the weapon tactics' own)
constexpr float kEngageM = 10.0f, kPackM = 15.0f;						// P15cp.2 D2.2 (a human seen within this is attacked on the way), D2.7 (no flee with another zombie this near)
constexpr float kFleeShare = 0.30f, kHealResumeShare = 0.50f, kNoFleePassM = 5.0f, kCorneredM = 3.0f, kHealInterruptM = 10.0f;	// Z32, D6.4, D6.5
constexpr int kFleePercent = 30, kHealResumePercent = tf_zombie_rules::kHealCapPercent;		// the same shares in whole percent (the rules compare integers); P15cr.1: the heal ends at the cap (half the start health), was 80
constexpr float kGrenadeAvoidM = 1.0f, kGrenadeKeepM = 2.0f;	// D6.6a (the frag's radius plus a metre; 2 m of the target)
enum class ZombiePhase : unsigned char { Surprise = 0, Swarm };
enum class ZombieState : unsigned char { Roam = 0, Stalk, Rush, Flee, Heal, LastStand };		// P15cp.2 D2.1: no Gather
// D6.1: Surprise below kSwarmShare of the living players (zombies and humans alive), else Swarm. A 1-player hysteresis: from Swarm back to Surprise only when the zombies are below 40 % of the living
// minus one player; no living player -> Surprise. A negative count counts as 0.
ZombiePhase ZombiePhaseFor( int zombiesAlive, int livingPlayers, ZombiePhase previous );
const char *ZombiePhaseName( ZombiePhase p );			// "surprise" "swarm"
const char *ZombieStateName( ZombieState s );			// "roam" "stalk" "rush" "flee" "heal" "laststand"
struct HumanSeen { int id; int matesWithin6m; float pathU; };
int PickIsolatedHuman( const HumanSeen *h, int n );		// D6.2: the id of the human with the fewest mates within 6 m, ties by the shortest path (a NaN or negative path is the longest); -1 none
struct GroupSeen { int id; int humans; float summedPathU; };
int PickSwarmTarget( const GroupSeen *g, int n );		// D6.3: the id of the group with the fewest humans (at least 1), ties by the smallest summed path; -1 none
bool ZombieShouldFlee( int health, int startHealth );		// Z32: 0 < health < kFleeShare x startHealth
// P15cp.2 D2.7 (Q2.1 = b): ZombieShouldFlee and the Surprise phase and no other living zombie within kPackM (a negative count is 0)
bool ZombieMayFlee( int health, int startHealth, ZombiePhase phase, int zombiesWithinPackM );
// ---- P15cp.5: a lone human a zombie bot sees is a high-value target (D5.1 - D5.6) ----
constexpr float kAloneM = 10.0f, kAloneKeepM = 6.0f, kHighValueLightM = 40.0f, kHighValueArmedM = 25.0f, kKeepTargetM = 3.0f, kHighValueKeepS = 2.0f;
enum class VisibleKit : unsigned char { Light = 0, Armed };
VisibleKit KitFromVisible( bool primaryInHand, bool primaryOnBack );		// D5.3: Armed when either
bool HumanAlone( float nearestMateU, bool alreadyHighValue );			// D5.2: farther than kAloneM, or than kAloneKeepM when already taken; NaN false; no mate = 1e9
struct HighValueSeen { int id; bool seen; bool reachable; bool alone; VisibleKit kit; float distU; };
int PickHighValue( const HighValueSeen *h, int n );				// D5.4: -1 none; Light before Armed, then nearest; NaN distance never picked
const char *VisibleKitName( VisibleKit k );					// "light" "armed"
// P15cp.2 D2.1 - D2.5: the plan of one zombie bot for this tick (step 4 of ZombieThink as a pure function). The rows, first match wins: engage (a seen reachable human within kEngageM), swarm
// (the shared group), surprise (rush-on, within kZombieRushM, seen, busy, hit, no hidden path, else stalk). A new priority row (P15cp.5: the lone human) goes above engage.
struct ZombiePlanIn
{
	ZombiePhase phase; ZombieState current; bool currentRushIsSwarm;
	bool haveTarget; float targetU; bool targetSeesMe; bool targetBusy;
	float hurtAgoS; bool swarmActive; bool swarmTargetReachable;
	float engageU;			// the nearest reachable human this bot sees (1e9 none)
	bool stalkPathFound;	// false after kPlanTries failed plans
	int highValueId;		// P15cp.5 D5.4: the picked lone human this bot sees (0 none)
	VisibleKit highValueKit;
	float currentTargetU;	// P15cp.5 D5.5: distance to the current target (0, NaN or 1e9: none / far, does not keep)
};
struct ZombiePlanOut { ZombieState state; bool swarmRush; const char *why; bool retargetToEngage; bool retargetToHighValue; };
ZombiePlanOut ZombiePlanFor( const ZombiePlanIn &in );	// NaN distances count as far; never returns Flee / Heal / LastStand (those stay in ZombieThink)
bool ZombieResume( int health, int startHealth, float nearestHumanU );	// D6.4: the heal ends at the heal cap (P15cr.1: half) of the start health, or when a human is within kHealInterruptM (NaN counts as near)
// ---- P15cs.4: the nemesis bots (D4.1 - D4.3) ----
// A nemesis goes for the NEAREST reachable human (never a hidden stalk): routeU is the route length to him (NaN or negative = unknown, counts last).
struct NemesisTargetIn { int id; bool reachable; float routeU; };
int PickNearestReachable( const NemesisTargetIn *h, int n );	// the reachable one with the shortest route, ties by the lower id; unknown routes only when no known one exists; -1 none
struct NemesisPlanIn { bool haveNearest; float nearestU; float engageU; int highValueId; float currentTargetU; };
struct NemesisPlanOut { ZombieState state; const char *why; bool retargetToEngage; bool retargetToHighValue; };	// state Rush or Roam only
// rows, first match wins: a lone human it sees (P15cp.5, unless about to hit the current target), a seen reachable human within kEngageM, Rush the nearest reachable one; none -> Roam (it hunts toward the nearest human)
NemesisPlanOut NemesisPlanFor( const NemesisPlanIn &in );
bool NemesisSkillUse( bool ready, bool haveTarget, ZombieState s );	// D4.2: the sprint is free: ready and a target and not healing
bool ZombieResume( int health, int startHealth, float nearestHumanU, int capPercent );	// D4.3: the class's heal cap (Nemesis 75); capPercent <= 0 means kHealResumePercent
enum class LastStandWhy : unsigned char { None = 0, NoSpot, Path, Cornered };
// D6.5: no spot -> NoSpot; a spot whose way passes within kNoFleePassM of a human (pathPassesNearHumanU, the nearest approach on the way) -> Path; a human within kCorneredM and the way out blocked -> Cornered
LastStandWhy LastStand( bool fleeSpotFound, float pathPassesNearHumanU, float nearestHumanU, bool wayOutBlocked );
const char *LastStandWhyName( LastStandWhy w );			// "none" "nospot" "path" "cornered"
// D6.6: the sprint (skillKind 1 = tf_zombie_class::SkillKind::Sprint, 0 = none -> never): ready, health after the cost still above the flee level when the skill has a cost (a Flee only needs 1 HP left; P15cr.1: cost 0 asks nothing of the health), and a Rush within kSprintRushM
// of the target, a swarm rush, or a Flee. NaN distance -> false.
bool SkillUseFor( int skillKind, ZombieState s, bool swarmRush, float distToTargetU, int health, int startHealth, int cost, bool ready );

// P15cp.1: a zombie bot is not afraid of a grenade unless the live frags can kill it where it stands (D1.1). Pure; both DLLs.
constexpr float kFragNearerM = 1.0f;		// the frag counts this much nearer than it is (it may still roll toward the zombie, the zombie may still run toward it)
struct LiveFrag { float distU; float radiusU; float maxDamage; };		// one live frag of blast kind Frag
// the sum of the linear blast damage (same falloff as tf_grenade::BlastDamageAt) at max( 0, distU - nearerU ); a NaN or negative distance counts as the centre;
// radius <= 0 or NaN, or a NaN or negative maxDamage -> 0 for that frag; null list or n <= 0 -> 0
float FragExpectedDamage( const LiveFrag *f, int n, float nearerU );
// health >= 1 and expected >= health; NaN expected -> true (unknown counts as dangerous); health < 1 -> false
bool ZombieFragLethal( int health, float expectedDamage );
}
