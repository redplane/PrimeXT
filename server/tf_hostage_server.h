/*
tf_hostage_server.h - Tactical Force P15cm.1: the hostages of a hostage rescue round (map records, rescue zones, the round reset, the counts the round decision reads)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_round_rules.h"
#include "tf_hostage_rules.h"
#include "tf_hostage_control.h"
#include "tf_loadout_choice.h"
#include "nav/tf_nav_blockers.h"
#include "bot/tf_bot_hostage.h"

class CBasePlayer;
class CNpcHostage;

namespace tf_hostage_server
{
constexpr int kMaxRecords = 32;
// one per hostage the map places (kept for the whole map; every round puts the hostages back from them)
struct Record { Vector origin, angles; int skin, body; char model[64]; char trait[12]; };	// P15cq.2 (H67): skin, body and model stay empty: the mapper's keys are ignored

void Clear( void );				// a new map (the hostage mode's constructor): no records, no zones
void BeginMap( void );				// the mode's OnLevelStart: the rescue zones (func / info / the Special Force spawn fallback); logs TFHOSTAGE zones
void NoteMapHostage( const Record &r );		// CNpcHostage::Spawn of a hostage the map places (the first spawn only)
int RecordCount( void );
int RescuedCount( void );
#ifdef TF_DEV_TESTS
int BotRescues( void );				// P15cm.6: the hostages a bot led into a zone this map
#endif			// P15cm.6: the hostages rescued this round
int ResetRound( void );				// removes the live hostages and their corpses and creates them again from the records; returns the number created
tf_round_rules::HostageCounts Counts( void );	// total = records; alive = living and not rescued; rescued of this round; dead = the rest; target = ceil( N / 2 ) of the round start; first = the first target reached (latched)
void OnKilled( CBaseEntity *hostage, CBaseEntity *attacker );	// P15cv.3: counts the death (every death counts, H124), latches the Killed target, gives the killer's frag (Rebel +1, Special Force -1, world 0); logs TFHOSTAGE killed
void OnRescued( CBaseEntity *hostage, CBasePlayer *leader );	// counts the rescue, latches the Rescued target; logs TFHOSTAGE rescued
bool InRescueZone( const Vector &p );
// P15cv.3 (H129): TFHostage kind 0 (alive, rescued, dead, target) goes to each human client that KnowsHostages (Special Force and a team-less spectator) when its values or its audience changed; a Rebel is never sent one.
// SendCounts( nullptr ) runs that pass for everybody now (ResetRound, OnKilled, OnRescued); SendCounts( pl ) for one player (a late joiner, SendModeState); CountsFrame runs it at most 4 times a second
// (a client that switched team, a joiner)
void SendCounts( CBasePlayer *to );
void CountsFrame( void );
void SendKilled( int killerIndex );		// P15cm.5: TFHostage kind 1: the kill-feed row "<killer> killed a hostage" (a player killer only) to each human client that KnowsHostages (H132: never a Rebel)
int TargetOf( void );				// the rescue target of this round: 1 (P15cx.10, H184; 0 with no hostage)
int KillTargetOf( void );			// every hostage of the round start (0 with no hostage)
int FirstReached( void );			// tf_round_rules::HostageFirst as an int
int ZoneCount( void );
int Zones( tf_hostage_rules::Zone *out, int cap );		// P15ct.3: the rescue zones of the map (boxes), at most cap; returns the count
int RecordOrigins( float ( *out )[3], int cap );		// P15ct.3: the map's hostage records (origins), at most cap; returns the count
// P15cq.6 (H73, D6.2): the nearest rescue zone within `range` (a straight line to its box) that a hostage's eye sees: a clear line to the zone's rescue point or to the middle of its box. zone, point (the floor under the middle) and dist are set
bool ZoneSeenFrom( const Vector &eye, float range, int &zone, Vector &point, float &dist );	// P15cx.1: the first of ZonesSeenFrom
// P15cx.1 (H144): every zone whose box is within `range` of the eye (straight line to the nearest box point) and that a clear line from the eye reaches at one of at most 7 sampled points
// (the rescue point, the nearest box point and the four upper corners pulled 8 u inside, the middle; ignore_monsters, ignore_glass: a window counts, a wall does not); sorted by distance, at most cap written
struct SeenZone { int zone; float straightU; Vector point; };	// point: the floor under the middle of the zone
int ZonesSeenFrom( const Vector &eye, float range, SeenZone *out, int cap );
// P15cq.6 (D6.3): the waypoint a hostage runs to for the zone: a node just inside it in the hostage graph of fromNode, else an approach node of that zone (the walk goes on to the zone's middle); false = none
bool ZoneGoalNode( int zone, int fromNode, float now, int &node, bool &inside, const int *skip = nullptr, int nSkip = 0 );	// P15ct.8: skip = nodes not to pick (a goal whose last stretch was walked in vain)
bool ZoneCentre( int i, Vector &out );		// the middle of zone i (tests)
struct RadarHostage { int ent; Vector origin; };	// P15cv.4 (H128): no controlling team any more; the audience is tf_radar_rules::HostageShownTo
int RadarList( RadarHostage *out, int cap );			// P15cq.7, P15cv.4: every living, not rescued hostage (whatever its state) with its entity index and origin (once per radar think)
int HostageEntities( CBaseEntity **out, int max );	// the living hostage_entity entities (not dead, not rescued)
// P15ct.7 (H96 to H104): the strict follow. StrictFollowOn: always true in the real game; the test-build cvar tf_dev_hostage_strict (default 1, 0 = the follow of before this task) for the before / after evidence
bool StrictFollowOn( void );
bool Rescue86( void );		// P15cx.11: the test-build cvar tf_dev_rescue_86 1 = task 86 as merged (the before of the group escort); always false in the real game
bool Rescue83( void );		// P15cx.8: the test-build cvar tf_dev_rescue_83 1 = task 83 as merged (no follow behind the attackers, the old task gate); always false in the real game
bool Rescue76( void );		// P15cx.7: the test-build cvar tf_dev_rescue_76 1 = task 76 as merged (the 10 m hand-over, the 2 s leader stop, two guards, no second trip); always false in the real game
#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_rescue_76;
extern cvar_t tf_dev_rescue_83;
extern cvar_t tf_dev_rescue_86;
#endif
#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_hostage_strict;
extern cvar_t tf_dev_hostage_zonerun;
extern cvar_t tf_dev_hostage_walkblock;
#endif
void SetGuideOf( int leaderIndex, int guideSlot, const char *why );	// P15cx.11 (H190): every follower of that control leader walks behind the guide (0: back to him), in the order of his file
int FollowersOf( int leaderIndex, CNpcHostage **out, int cap );	// the living hostages that follow that player, by their place in his file (the order they started following)
void NoteHandover( void );					// H104: one hostage was handed over to another Special Force member (counted per round, logged with the next round start)
int Handovers( void );
// P15ct.8 (H105 to H109): the zone run of a hostage that nobody leads
bool ZoneRunOn( void );					// always true in the real game; the test-build cvar tf_dev_hostage_zonerun 0 stops every zone run start (a test aid)
void OnRoundLive( void );					// the mode's OnRoundLive: the round went Live (the clock of LiveFor starts)
float LiveFor( void );						// seconds since the round went Live; 0 before it did
bool TakeRunSearch( void );					// AC9: at most 2 zone-run route searches per server frame for all hostages (true = this one may search)
float SinceFight( const Vector &at, float radius );		// seconds since the newest shot, impact or blast mark within radius of `at` (1e9 = none kept)
enum class RunEvent : unsigned char { Started = 0, RescuedAlone, EndedUnsafe, Hid };
void NoteRun( RunEvent e );					// counted per round (the round summary line of ResetRound)
void RunCounts( int &started, int &rescued, int &unsafe, int &hid );
void NoteRunAhead( void );					// P15cx.1 (H146): a run that started from Led by Special Force (counted per round, "ahead=" of the round summary)
void NoteHold( const char *why );				// P15cx.1: a zone-run check that held for this reason (counted per round, "holds=" of the round summary: checks, one per hostage per second)
#ifdef TF_DEV_TESTS
void NoteRunCost( float us );				// AC9 evidence: one call of the zone-run code took us microseconds (summed per frame; the round summary prints the worst frame)
#endif						// the hand-overs of the round so far
// P15cm.3b (H42, H44): the link view of a hostage's route search (no link into a kNodeNoHostage node, none through a breakable, only the links a person takes: tf_hostage_rules::HostageMayTake);
// the one object CNpcHostage::PathLinkCost returns and a Special Force bot that leads hostages plans with (P15cm.6)
const tf_nav::ILinkCost *HostageLinkCost( void );
// P15cm.7c: the strongly connected component of a node in the graph a hostage walks (its abilities, its link view); -1 for none. Recomputed at most every 5 s (breakables change links).
int HostageComponent( int node, float now );
// P15cm.7c (H50): the goal nodes of an escort: every node a hostage may stand on (its abilities, not kNodeNoHostage) that lies inside a rescue zone at least `ZoneStopDepthFor( half width )` deep (deep = false: just inside),
// and, when fromNode >= 0 and has a component, in the same hostage component as fromNode (so a hostage can both reach it and leave it). goal[0..cap) gets 0 / 1, zoneOf[node] the zone; returns the number of goal nodes.
// P15cm.7d (H51): `stage` picks which nodes: kStageDeep (deep inside), kStageInside (just inside), kStageApproach (a zone with no waypoint inside: the approach nodes of tf_hostage_rules::ApproachNodeOk with a clear
// straight walk to the zone's middle), kStageInsideAny (just inside; the caller passes fromNode = -1 for any component)
constexpr int kStageDeep = 0, kStageInside = 1, kStageApproach = 2, kStageInsideAny = 3, kStageCount = 4;
int MarkZoneGoals( unsigned char *goal, int *zoneOf, int cap, int fromNode, int stage, float now );
bool NoHostageRelaxed( void );		// P15cm.7d (H51): the kNodeNoHostage flags are advice on this map (ReviewStranding found a hostage they strand)
int ReviewStranding( void );		// the hostages of the map that have no way to a rescue spot in the graph they walk; relaxes the flags when there are some (once per map); called at every round reset
// the point a rescue test uses for a leader: the height of a hostage's origin on the floor (feet + 36); the zone box is 3D
Vector RescuePoint( const Vector &feet );
// P15cm.7d (H51): the crowd rule: a link that takes one hostage at a time (tf_hostage_rules::NarrowLink; the clear width across it is measured once with world traces) and the ticket table of the following hostages
bool LinkNarrow( int from, int to );
tf_hostage_rules::LinkTurns &Turns( void );
float ZoneDepth( const Vector &p, int *zone = nullptr );	// the depth of p in the deepest zone it is inside (see tf_hostage_rules::InsideDepth), < 0 outside every zone
float ZoneStopDepth( int zone );				// the depth a leader stops at in that zone (tf_hostage_rules::ZoneStopDepthFor of its half width)

// P15cm.6: what a bot sees of the hostages (the same as a player: where each one is, whether it follows somebody, whether it cowers; never its characteristic, its roll or whom it refuses).
// Fills at most cap views of the living, not rescued hostages (the bot's own fields wasMine, refusesMe, unreachable, pathToMe are left for the caller); `me` may be null. Returns the count.
int Snapshot( tf_bot::HostageView *out, int cap, CBasePlayer *me );
int HostageEntitiesFrame( CBaseEntity **out, int max );		// the same list as HostageEntities, built once per game frame (the line-of-fire check of every bot reads it)
bool HostageNear( const Vector &p, float radius );			// a living hostage within radius of p (the stuck report of a bot ignores a link a hostage body blocks)
int NearestZone( const Vector &from, Vector &point );			// the rescue zone nearest to `from` (straight line to its box): its index (-1 none); point = its centre on the floor (a bot walks there to lead the hostages in)
bool ZonePoint( int i, Vector &out );
float ZoneHalfWidth( int i );						// half of the shorter horizontal side of zone i (0 when there is none)					// the floor point of zone i

// P15cm.3: the gunfight log (H21): a shot, a bullet impact or an explosion, noted only while the round keeps hostages; one log for the map, cleared at every round start
void NoteShot( const Vector &gunPos );		// tf_bullets: once per trigger pull, at the gun position
void NoteImpact( const Vector &hitPos );	// tf_bullets: the end of a bullet's trace when it hit something
void NoteExplosion( const Vector &pos );	// the frag, the flashbang and the C4 blast
int FightNear( const Vector &at, Vector &markPos, float window = -1.0f, float radius = -1.0f );	// the nearest mark within 10 m and 3 s of `at` (its index), -1 for none; markPos is its position
float ZoneDistance( const Vector &p );		// how far p is from the nearest rescue zone box (0 inside); 1e9 with no zone
bool CallFromCrosshair( CBasePlayer *pl );	// CBasePlayer::PlayerUse, Use pressed: a living hostage under the crosshair within 15 m is called (true = handled, the normal Use search is skipped)
// P15cq.3 (D3.7, D3.11): who controls a hostage and where it is held; for the server code and the bots (Dead / false for an entity that is not a living hostage)
tf_hostage_control::Control ControlOf( CBaseEntity *hostage );
tf_hostage_control::Control ControlOfIndex( int entIndex );	// P15cq.9: the same by entity index (Dead for an index that is not a living hostage)
int ControlLeaderOf( int entIndex );				// P15cq.9: the player index a hostage follows by its control state (Led by Rebel / Special Force), 0 none
bool HoldSpot( CBaseEntity *hostage, Vector &out );
void OnRoundBegun( void );					// the mode's OnRoundBegun (after the respawns and the bots' kit); P15cv.2: nothing to do any more (no punishment, no refusal rolls)
#ifdef TF_DEV_TESTS
bool DevLastSent( int &alive, int &rescued, int &dead, int &killer );	// P15cm.5: the values of the last TFHostage counts send and the last killer index sent (0 = none yet); false before the first send
int DevSentCount( void );			// P15cv.3: the per-client counts messages sent this map
int DevSentToRebel( void );			// P15cv.3 (AC4): the hostage messages (counts or kill-feed) a Rebel client was sent this map: must stay 0
void SetForcedRoll( float roll );		// tf_dev_hostage_roll: the next call rolls this [0,1) instead of a random number (a negative value = random again)
float ForcedRoll( void );
int FightMarkCount( void );
#endif
}
