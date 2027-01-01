/*
tf_hostage_rules.h - Tactical Force P15cm.1: the pure rules of hostage rescue (zones, the map filter, the killer's team, the hostage characteristic and its model)
Compiled into the client, server and menu DLL. No engine calls, so the client self-test (tf_hostage_selftest) checks every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_round_rules.h"

namespace tf_hostage_rules
{
constexpr float kInchesPerMeter = 39.37f;
constexpr float kHealth = 100.0f;						// H12
constexpr float kInfoRescueHalfWidth = 64.0f, kInfoRescueHalfHeight = 64.0f;	// H29: info_hostage_rescue, a 128 u box
constexpr float kSpawnRescueRadius = 4.0f * kInchesPerMeter;			// H29: the fallback, within 4 m of a Special Force spawn point
constexpr float kSpawnRescueHeight = 72.0f;					// u above and below the spawn point's origin
constexpr const char *kClassname = "hostage_entity";

// H14 (human addition 2026-12-26): the characteristic stays hidden from players. It is one small enum with ONE mapping function from a characteristic to a model, so a model per characteristic
// can be added later (models/npc/hostage/<trait>.mdl) without touching any other code; today every characteristic maps to the same model.
enum class Trait : unsigned char { Coward = 0, Neutral, Brave, Count };
bool TraitFromName( const char *name, Trait &out );	// "coward" / "neutral" / "brave" (letter case ignored); anything else (nullptr, "", "random") -> false, out untouched
const char *TraitName( Trait t );			// "coward", "neutral", "brave"; "" out of range
bool TraitFromKey( const char *value, Trait &out, bool &random );	// P15cm.2 (H14): the mapper's key: a name -> that trait; "random", "" or nullptr -> random = true; anything else -> false
Trait DrawTrait( float roll );						// roll in [0,1): < 1/3 Coward, < 2/3 Neutral, else Brave (one third each); out of range is clamped
// P15cq.2 (H66, H67): the models of a characteristic: coward -> the two EP1 workers, neutral and brave -> the two CSO models (mechanic, salesman); a variant is drawn at every round start
int ModelVariants( Trait t );				// 2 for a valid trait, 0 for Trait::Count
const char *ModelFor( Trait t, int variant );		// the variant is clamped; never null (Trait::Count gives the first calm model)
int ModelPathCount( void );				// 4: every installed path once (precache, import check)
const char *ModelPathAt( int i );			// nullptr out of range

enum class ZoneKind : unsigned char { Brush = 0, Point, SpawnFallback };
struct Zone { ZoneKind kind; float mins[3], maxs[3]; };	// Brush / Point: the box; SpawnFallback: the box around the spawn point (the radius is horizontal, see Inside)
Zone BrushZone( const float mins[3], const float maxs[3] );
Zone PointZone( const float origin[3] );	// 128 u box (+/- 64 on every axis)
Zone SpawnZone( const float origin[3] );	// a cylinder of kSpawnRescueRadius, +/- kSpawnRescueHeight, stored as the box around it
bool Inside( const Zone &z, const float point[3] );	// a box test (edges inside); a SpawnFallback is also within the radius horizontally
// the zones of a map: the brush and point zones when there is at least one (no fallback); else one SpawnFallback per Special Force spawn; returns the count written (<= cap)
int BuildZones( const Zone *brushAndPoint, int nBrushAndPoint, const float ( *sfSpawns )[3], int nSpawns, Zone *out, int cap );
bool InsideAny( const Zone *zones, int n, const float point[3] );
// P15cm.7c (H50): how deep a point is inside the zone: the horizontal distance to the nearest side of the box (a SpawnFallback: to its circle); < 0 when the point is not inside (Inside is false)
float InsideDepth( const Zone &z, const float point[3] );
// the depth where a leader may stop so that the hostages (1.5 to 3 m behind him) are inside too: kZoneStopDepth, at most 0.6 of the zone's half width (a small zone: nearer its middle)
constexpr float kZoneStopDepth = 4.0f * kInchesPerMeter, kZoneStopShare = 0.6f;
float ZoneStopDepthFor( float halfWidth );
// P15cm.7d (H51): a zone with no waypoint inside (cs_italy: a 128 u box). The rescue spot is then an APPROACH node: a waypoint a hostage can reach and leave (the leader's hostage component) that lies within
// kApproachReach of the zone's middle (flat), at most kApproachRise of height away, with a clear straight walk from it to the middle (the server's hull probe). The leader walks the route to it, then the last stretch off the graph.
constexpr float kApproachReach = 10.0f * kInchesPerMeter, kApproachRise = 64.0f;
bool ApproachNodeOk( float flatDist, float dz, bool clearWalk );
// the waiting spot of the leader in such a zone: kApproachSpotShare of the half width from the middle (at most kApproachSpotMax), on the side AWAY from the approach, so the followers
// (1.5 m behind him, toward the approach) are inside the box too; towardApproach = the flat direction from the middle to the approach node (any length; zero: the middle itself)
constexpr float kApproachSpotShare = 0.45f, kApproachSpotMax = 72.0f;
void ApproachSpot( const float middle[3], const float towardApproach[2], float halfWidth, float out[3] );

// the map filter (H2, H3, H4): true = the entity is refused at spawn
bool IsHostageClass( const char *classname );				// hostage_entity, func_hostage_rescue, info_hostage_rescue (letter case ignored)
bool IsScientistOnCsMap( const char *classname, const char *map );	// monster_scientist on a cs_ map
bool ShouldRemove( const char *classname, const char *map, bool keepsHostages );	// a hostage class outside hostage rescue
bool ReplaceScientist( const char *classname, const char *map, bool keepsHostages );	// a scientist on a cs_ map in hostage rescue: becomes a hostage_entity (H4)
// P15cv.3 (H123): the frag a hostage's death gives its killer, by the killer's team (tf_teams numbers): a Rebel +1, a Special Force player -1, the world / an NPC / a player with no team (0, 3, -1) 0
int HostageFragFor( int killerTeam );
// P15cv.3 (H129, H132; task 62 reuses it for the radar): who learns the hostage situation (the counters, the kill-feed row, the minimap markers): Special Force (2) and a team-less spectator (0); a Rebel (1), a ghost
// (a Rebel) and anything else never (tf_teams numbers; a dead or spectating player keeps his team)
bool KnowsHostages( int tfTeam );

// ---- P15cm.2: what the hostage notices (H8 to H11), what it says (H7), and the animation names it asks the model for ----

// H9, H10: a player the hostage "sees": alive, not a ghost, in line of sight (the server's trace), within kSeeRange, and not announced to this player within kSeeRepeat
constexpr float kSeeRange = 25.0f * kInchesPerMeter, kSeeRepeat = 10.0f;
bool SeesFor( float dist, bool lineOfSight, bool alive, bool ghost, float now, float lastAnnouncedForHim );

// H11: a gun pointed at the hostage
constexpr float kAimConeDeg = 10.0f, kAimRange = 15.0f * kInchesPerMeter, kAimHold = 0.3f, kScaredLinger = 1.0f;
enum class HeldKind : unsigned char { None = 0, Gun, Melee, Grenade, Shield, Other };	// Other: the C4 and the tools
bool AimCounts( HeldKind held, bool alive, float dist, float offAxisDeg, bool lineOfSight );	// a Gun, alive, dist <= kAimRange, offAxis <= kAimConeDeg, line of sight
// the per-player aim timer: aimed for at least kAimHold -> scared; the fear stays kScaredLinger after the last tick of a qualified aim; a break in the aim resets the hold
struct AimTimer { float since = -1.0f, lastAimed = -100.0f; };
bool StepAim( AimTimer &t, bool aimedNow, float now );	// true while the hostage is scared by this player

// H7: the voice, at most one line every kVoiceGap s per hostage; a death line is always allowed
constexpr float kVoiceGap = 3.0f;
enum class Voice : unsigned char { SeenBySf = 0, SeenByRebel, Pain, Death, Flashed, Grenade, Obeyed, Refused, Rescued, NearZone, Flee, Count };
int VoiceGroupCount( Voice v );				// the groups a voice draws from: SeenBySf 2 (hwavect, hseenbyct), the others 1; 0 out of range
const char *VoiceGroup( Voice v, int alternative );	// SeenBySf: "hwavect" (0) / "hseenbyct" (1); SeenByRebel "hseenbyt"; Pain "hpain"; Death "hdie"; Flashed "hflash"; Grenade "hgrenade"; Obeyed "huse"; Refused "hunuse";
							// Rescued "hrescued"; NearZone "hseezone"; Flee "hretreat"; nullptr past the end
int VoiceFileCount( const char *group );		// the fixed list of the CS RED names (no .ztmp); 0 for an unknown group
const char *VoiceFile( const char *group, int i );	// "hostage/hwavect/overhere1.wav" (the path below sound/); nullptr out of range
bool VoiceAllowed( float now, float lastVoice, bool deathOrPain );	// now - lastVoice >= kVoiceGap; a death line is always allowed ("deathOrPain" is the death only: a pain line waits for the gap)
int VoiceGroupTotal( void );				// the number of groups, for the import check and the tests
const char *VoiceGroupAt( int i );			// every group name once

// the sequences, found by name (never by index), the first name present in the model wins; the role is what the code asks for
enum class Seq : unsigned char { Idle = 0, IdleFollow, Scared, ScaredFollow, Blinded, Walk, Run, WalkScared, RunScared, WalkBack,
	CrouchIdle, CrouchWalk, CrouchScared, CrouchWalkScared, CowerInto, CowerLoop, CowerExit, SneakIdle, SneakWalk, Wave, Yes, No,
	Flinch, FlinchLeftArm, FlinchRightArm, FlinchLeftLeg, FlinchRightLeg, Die, DieHead, DieChest, DieGut, DieCrouch, Jump, Fall, Count };
const char *SeqName( Seq s, int alternative );		// P15cq.2: the names of the role in order (numbered variants listed: idle_1 .. idle_8); nullptr past the end
const char *SeqRoleName( Seq s );			// "idle", "wave", ... for the log lines; "" out of range
// P15cq.2 (D2.9): the death and pain roles by hit group (the Half-Life numbers: 1 head, 2 chest, 3 stomach, 4 left arm, 5 right arm, 6 left leg, 7 right leg)
Seq DeathRoleFor( int hitgroup, bool ducked );		// ducked -> DieCrouch; head -> DieHead; chest -> DieChest; stomach -> DieGut; else Die
Seq FlinchRoleFor( int hitgroup );			// a limb -> its flinch; else Flinch

// ---- P15cm.3: calling, the gunfight, the cover spot and following (H15 to H24) ----

// H15 to H18: the Use call. The outcome is one pure decision on the facts the server collects; the first row that matches wins
constexpr float kCallRange = 15.0f * kInchesPerMeter;		// H15: the crosshair call reaches 15 m (with a line of sight)
constexpr float kCloseRange = 2.0f * kInchesPerMeter;		// H17: within 2 m every characteristic follows, with no roll
constexpr float kCallLock = 5.0f;				// H16: after a failed roll the calls of that member do nothing for 5 s
constexpr float kNeutralObey = 50.0f, kBraveObey = 80.0f;	// percent, before the P15cm.4 braveness drop
float ObeyChance( Trait t );				// Coward 0; Neutral 50; Brave 80; any other trait 0 (P15cv.2, H126: no drop for hostages that died while following)

enum class CallResult : unsigned char { Follow = 0, StopFollow, OutOfReach, Yield, Locked, RollFailed, GunfightRefused, Ignored, Taken, Count };
struct CallFacts
{
	bool callerSf = false;		// a Special Force member (a Rebel: Ignored, P15cv.2 H125)
	bool callerIsLeader = false;	// he leads it now: StopFollow (H18; a Rebel leader too, H77)
	bool followsOtherSf = false;	// P15ct.7 (H97): it follows a living Special Force member who is not the caller (the rescuer's own Use is callerIsLeader): the call is Taken
	float dist = 0.0f;		// eye to body centre, u
	bool lineOfSight = false;	// the crosshair trace hit the hostage (or the short Use search found it and nothing is between)
	Trait trait = Trait::Neutral;
	float obeyChance = 0.0f;	// ObeyChance( trait ), percent
	bool lockedForCaller = false;	// a failed roll of this caller less than kCallLock ago (H16)
	bool gunfightNear = false;	// GunfightNear for this hostage now (H21)
	bool cowering = false;		// the coward hid after a gunfight (H22)
	float roll = 0.0f;		// [0,1)
};
// first match wins: a Rebel (P15cv.2, H125): Ignored, whatever else the facts say (no lead, no scare, no lock);
// then for Special Force: callerIsLeader -> StopFollow; dist > kCallRange || !lineOfSight -> OutOfReach; followsOtherSf -> Taken (P15ct.7, H97: before the 2 m rule);
// dist <= kCloseRange -> Follow (every trait, cowering or not, gunfight or not: H17, H22); cowering -> Yield; trait Coward -> Yield;
// lockedForCaller -> Locked; gunfightNear && trait Neutral -> GunfightRefused; roll * 100 < obeyChance -> Follow; else RollFailed (the caller is locked kCallLock)
CallResult DecideCall( const CallFacts &f );
const char *CallResultName( CallResult r );	// "follow", "stop", "out-of-reach", "yield", "locked", "roll-failed", "gunfight", "ignored", "taken"; "" out of range

// H21: a gunfight near the hostage: a gunshot fired, a bullet impact or an explosion within 10 m in the last 3 s
constexpr float kGunfightRadius = 10.0f * kInchesPerMeter, kGunfightWindow = 3.0f, kQuietToResume = 3.0f;
enum class FightEvent : unsigned char { Shot = 0, Impact, Explosion };
struct FightMark { float pos[3]; float time; FightEvent kind; };
constexpr int kFightMarks = 64;	// a ring: the oldest mark is overwritten
struct FightLog { FightMark marks[kFightMarks]; int next = 0, count = 0; };
void AddFight( FightLog &log, const float pos[3], float time, FightEvent kind );
// the nearest mark within radius (edges inside) and window (the age, edges inside) of `at`: its index in log.marks, -1 for none
int GunfightNear( const FightLog &log, const float at[3], float now, float radius = kGunfightRadius, float window = kGunfightWindow );

// H21, H22: what a gunfight does to a hostage
enum class FightReaction : unsigned char { None = 0, FleeToCover, Pause };
FightReaction ReactToFight( Trait t, bool following );	// Coward -> FleeToCover (following or not); Neutral and following -> Pause; anything else None (a brave ignores it)

// H22: the cover spot: the shortest path among the reachable candidates that are out of sight of the fight, at most kCoverMaxDist away
constexpr float kCoverMaxDist = 15.0f * kInchesPerMeter;
struct CoverCand { float pathLen; bool reachable; bool hiddenFromFight; };
int PickCover( const CoverCand *c, int n );	// index of the pick, ties -> the first; -1 for none (the coward then cowers where it stands)

// H23: following: it keeps 1.5 to 3 m behind the leader, walks up to 5 m, runs beyond, and waits when the leader is farther than 25 m with no path
constexpr float kFollowNear = 1.5f * kInchesPerMeter, kFollowFar = 3.0f * kInchesPerMeter, kLeaderLost = 25.0f * kInchesPerMeter;
constexpr float kRunBeyond = 5.0f * kInchesPerMeter, kRunHysteresis = 1.0f * kInchesPerMeter;	// P15cm.3b: a walker switches to a run only beyond 6 m
enum class FollowMove : unsigned char { Stand = 0, Walk, Run, Wait };
// P15cm.3b (H42, H23 amended): dist <= kFollowNear: Stand; no path (at any distance beyond kFollowNear): Wait; dist <= kFollowFar: Stand, or Walk when `last` was moving (it keeps going until kFollowNear); dist <= kRunBeyond: Walk; else Run
FollowMove FollowStep( float dist, bool hasPath, FollowMove last = FollowMove::Stand );
const char *FollowMoveName( FollowMove m );		// "stand", "walk", "run", "wait"

// the doorway step-aside: the leader walks into it from within 1 m at more than 40 u/s (his speed toward the hostage)
constexpr float kBlockDist = 1.0f * kInchesPerMeter, kBlockSpeed = 40.0f, kSideStep = 32.0f, kSideStepGap = 1.0f;
bool BlocksLeader( float leaderDist, float speedToward );	// leaderDist <= kBlockDist and speedToward > kBlockSpeed

// ---- P15cm.3b: the links a hostage takes (H41, H42) and the body that blocks it (H43) ----
// H42: the hostage walks, runs, crouches, jumps and drops like a person; it never climbs a ladder or swims. The bits are those of tf_nav::Ability (the server asserts it):
// walk 1, run 2, crouch 4, jump 8, swim 16, ladder 32, drop 64. The menu DLL and the client compile this file without the navigation headers.
constexpr unsigned kAbilityHostage = 1u | 2u | 4u | 8u | 64u;
constexpr float kMaxJumpRise = 46.0f, kMaxJumpGap = 96.0f;	// a plain jump link: at most 46 u up and 96 u across (the step hop of a person and a running jump)
constexpr float kMaxDrop = 210.0f;				// a drop: at most 210 u (the player's safe fall: 580 u/s at sv_gravity 800, 580 x 580 / 1600)
constexpr unsigned short kLinkFlagJump = 1u << 0, kLinkFlagDouble = 1u << 1, kLinkFlagCrouchJump = 1u << 2;	// tf_nav::LinkFlag (asserted by the server)
constexpr unsigned char kLinkDerivedDropBit = 1u << 0;						// tf_nav::kLinkDerivedDrop
struct LinkFacts { unsigned short flags; unsigned char derived; float rise; float gap; };	// rise = the far floor point z minus the near one, gap = the horizontal distance
// kLinkDouble (a boost jump) or kLinkCrouchJump -> false; kLinkJump: rise <= kMaxJumpRise and gap <= kMaxJumpGap; a jump or a drop (kLinkDerivedDrop) that falls (rise < 0): -rise <= kMaxDrop;
// anything else (walk, crouch: the node flags are the graph's business) -> true
bool HostageMayTake( const LinkFacts &l );

// H43: a living player who is not its leader, or another hostage, blocks its next link. The first row that matches wins:
// its own leader -> SideStep (the P15cm.3 step aside); the slide past moved it -> Slide; blocked for less than kBlockedReplan -> Slide (keep sliding);
// a re-route (the blocked link avoided for kBlockedAvoid) exists and is at most kBlockedDetour times the remaining route -> Reroute; else Wait for him to move
constexpr float kBlockedReplan = 1.5f, kBlockedAvoid = 5.0f, kBlockedDetour = 2.0f;
enum class BlockedAction : unsigned char { Slide = 0, Reroute, Wait, SideStep, Count };
BlockedAction OnBlocked( bool bodyIsLeader, bool slideMoved, float blockedFor, bool rerouteFound, float rerouteLen, float remainingLen );
const char *BlockedActionName( BlockedAction a );	// "slide", "reroute", "wait", "sidestep"; "" out of range
// ---- P15cm.6b: no mutual wait (the tie-break of H43) ----
// A body that blocks a hostage for kYieldAfter and is not its leader no longer makes both wait for each other for good (P15cm.6 evidence: two hostages in a doorway waited 20 s and more):
// exactly one of the two steps aside. A player, a bot or an NPC always wins over a hostage; a hostage that follows wins over one that stands; of two followers the one nearer to its
// leader goes first (the farther one steps back kYieldDist, holds kYieldHold, then follows again); an equal case (within kYieldLeaderMargin) is decided by the entity index (the higher yields).
constexpr float kYieldAfter = 2.0f, kYieldDist = 96.0f, kYieldHold = 3.0f, kYieldLeaderMargin = 1.0f * kInchesPerMeter;
struct BodyFacts { bool hostage; bool following; float leaderDist; int index; };
bool YieldsTo( const BodyFacts &me, const BodyFacts &other );	// true: `me` steps aside; false: `other` must (it is asked to)
// P15cm.6b: no route to the leader is no longer a permanent wait: after kNoRouteGrace s without one it walks toward him in hops of up to kHopDist (a straight walk it can take: nothing in the way,
// floor under the end of the hop, at most kHopRise of height difference), and after kNoRouteCallBack s the bot that leads it goes back to it
constexpr float kNoRouteGrace = 2.5f, kHopDist = 160.0f, kHopGap = 1.0f, kHopRise = 60.0f, kNoRouteCallBack = 5.0f;
bool NoRouteHop( float noRouteFor, float leaderDist );	// noRouteFor >= kNoRouteGrace and the leader farther than kFollowNear
// ---- P15cm.7d (H51): the crowd rule at a narrow link ----
// Following hostages cross a narrow link (a doorway, a ledge, a hop, a crouch passage) one at a time: the first to ask holds the link's ticket until he is across; the others wait
// kQueueBack behind its start, in the order they came, and go when the ticket is free. A ticket lapses when its holder is not heard from for kTurnGrace (he died, stopped following, got stuck) or
// after kTurnHoldMax in all; a hostage that has waited kTurnWaitMax goes anyway (never a permanent wait). Shared by every hostage in single-player and multiplayer (it is per link, not per leader).
constexpr float kNarrowWidth = 76.0f;			// a link clear of walls for less than this across cannot take two hostages side by side (a door is 64 u: the hull 32 u + a 4 u margin each side makes 76 u the width of two)
constexpr float kNarrowRise = 18.0f;			// a step this high or higher (or any drop, jump or crouch link) is a ledge: one at a time
constexpr float kQueueBack = 72.0f;				// the hostages that wait stand this far before the start of the link
constexpr float kTurnGrace = 0.75f, kTurnHoldMax = 6.0f, kTurnWaitMax = 8.0f;
struct NarrowFacts { unsigned short flags; unsigned char derived; bool crouch; float rise; float clearWidth; };	// clearWidth: the clear width across the link (kNarrowWidth or more = wide; < 0 = not measured: wide)
bool NarrowLink( const NarrowFacts &l );		// a jump or drop link, a crouch link, a rise of kNarrowRise or more (up or down), or a measured clear width below kNarrowWidth
constexpr int kTurnLinks = 12, kTurnQueue = 6;
enum class Turn : unsigned char { Go = 0, Wait };
class LinkTurns
{
public:
	LinkTurns() { Clear(); }
	void Clear( void );
	// who (an entity index, > 0) wants to cross from -> to now; waitedFor = how long he has been waiting for this link (0 = not waiting). Go: he holds the ticket (asking again refreshes it); Wait: another holds it or
	// is ahead in the queue and he is queued. A hostage that waited kTurnWaitMax, or a full table, is always Go (the table never blocks for good)
	Turn Request( int from, int to, int who, float now, float waitedFor );
	// who is across (or gave up): his ticket is free at once; he leaves the queue too
	void Release( int from, int to, int who );
	int Holder( int from, int to, float now ) const;		// the entity holding the ticket (not lapsed), 0 = none
	int Queued( int from, int to, float now ) const;		// how many are waiting for it
private:
	struct Slot { int from, to, holder; float holderSince, holderLast; int queue[kTurnQueue]; float queueLast[kTurnQueue]; int queued; bool used; };
	Slot m_slot[kTurnLinks];
	Slot *Find( int from, int to );
	const Slot *Find( int from, int to ) const;
	bool HolderLive( const Slot &s, float now ) const;
	void Drop( Slot &s, float now );
};
const char *TurnName( Turn t );	// "go", "wait"
// H28 (voice cues): near a rescue zone (within 6 m, once per round) and an armed grenade within 6 m
constexpr float kNearZoneDist = 6.0f * kInchesPerMeter, kGrenadeNearDist = 6.0f * kInchesPerMeter;

// ---- P15cm.5: the hostage HUD (H14, H28): the TFHostage message, the round-end texts, the kill-feed line ----
// Wire (user message TFHostage, variable size, at most 5 bytes): byte 0 = kind (0 counts, 1 hostage killed); kind 0: bytes 1..4 = alive (not rescued), rescued, dead, target (P15cv.3, H129: the hostages that
// decide the round, ceil( N / 2 )), each 0..255 (clamped); an older 4-byte counts message decodes with target 0 (unknown: drawn without "/ n"); kind 1: byte 1 = the killer's player index (1..32).
// The hostage characteristic is never on the wire (H14). Since P15cv.3 only Special Force and a team-less spectator are sent either kind (KnowsHostages).
struct HudCounts { int alive, rescued, dead, target; };
constexpr int kMsgCounts = 0, kMsgKilled = 1, kMsgMaxSize = 5;
int EncodeCounts( const HudCounts &c, unsigned char out[5] );		// kind 0 + four clamped bytes; returns 5
int EncodeKilled( int killerIndex, unsigned char out[5] );		// kind 1 + the index (clamped to 1..32); returns 2
bool DecodeHostageMsg( const unsigned char *in, int size, int &kind, HudCounts &counts, int &killer );	// false on nullptr, a short or unknown message, a counts message over 5 bytes; kind 0 fills counts (target 0 when 4 bytes), kind 1 fills killer
inline int DeadTarget( int alive, int rescued, int dead ) { return alive + rescued + dead; }	// P15cx.10 (H188): the HUD's DEAD x / N: every hostage of the round start
const char *RoundEndText( tf_round_rules::Why w );	// HostagesRescued "Special Force rescued a hostage"; HostagesKilled "The Rebels killed every hostage" (P15cx.10, H188); HostagesNotRescued "Special Force failed to rescue the hostages";
							// every other reason nullptr (LastHostageKilled and HostagesDead are retired, P15cv.3)
// mode 7 (hostage rescue), phase Freeze / Live / Ended (tf_round_rules::Phase) and the local player's team is not Rebel (P15cv.3, H129: a Rebel, a ghost too, sees no counters)
bool ShowsHostageCounts( int tfMode, int phase, int localTeam );
// P15cx.11 (H198): a Held or Lost hostage that sees a Special Force member walks to him within 8 m, runs beyond, stops 2 m from him (where a Use always works); out of sight for 3 s it stops
constexpr float kApproachStopM = 2.0f, kApproachRunBeyondM = 8.0f, kApproachLoseS = 3.0f;
inline FollowMove ApproachMove( float distM ) { return distM <= kApproachStopM ? FollowMove::Stand : ( distM <= kApproachRunBeyondM ? FollowMove::Walk : FollowMove::Run ); }
constexpr const char *kKillFeedVictim = "a hostage";	// the kill-feed row: "<killer> -> a hostage"
}
