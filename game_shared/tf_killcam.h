/*
tf_killcam.h - Tactical Force P15ca.14: the killcam rules, the replay window, the wire format and the playback sampling (pure, no engine calls)
Compiled into both DLLs so the client self-test (tf_killcam_selftest) can check every branch.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include <vector>
#include <string>

namespace tf_killcam
{
constexpr float kRecordHz = 30.0f, kHistorySeconds = 6.0f, kBefore = 4.5f, kAfter = 0.5f, kMinWindow = 1.0f;
constexpr float kDeathHold = 1.5f, kVisHz = 10.0f, kLinger = 0.25f, kViewConeDeg = 120.0f;
constexpr int kMaxTracesPerFrame = 300, kChunkBytes = 1000, kMaxChunksPerFrame = 2, kMaxShotsPerSlot = 64;
constexpr float kFinalDelay = 1.0f, kFinalTail = 1.0f, kFinalKillMatch = 1.0f;

struct Sample
{
	float time;
	float origin[3];
	float pitch, yaw;
	float viewHeight;
	short sequence, gaitSequence;
	float frame, framerate;
	float gaitFrame;		// P15ca.18.2: pev->fuser1, the server's leg cycle frame (0 .. gait numframes)
	short weaponModel, viewModel;
	unsigned char weaponAnim;
	float weaponAnimStart;
	bool alive, ducking;
	unsigned char team;
	float bodyYaw;			// P15ca.18.5: pev->angles.y as the server sent it (the gait yaw), degrees
	unsigned char blending[2];	// pev->blending: 0 aim pitch, 1 torso yaw
	unsigned char controller[4];	// pev->controller
	unsigned char fov, weaponId;	// P15cc.4: pev->fov rounded (0 = not zoomed) and the active weapon's id (0 = none)
	unsigned char attach;		// P15db.4: the Scope item (tf_weapon_attach::ItemId, 0..3) of the active weapon; on the wire in bits 6-7 of the weapon-id byte (ids are at most 63)
	bool onGround;			// P15cc.4: FL_ONGROUND (the scope blur rule)
	unsigned char renderAmt;	// P15cf.7: a ghost's look for the watcher: 0 = not a ghost (drawn normally), 13 - 26 the Special Force view, 102 the Rebel view, 255 = not drawn (a cut)
	float animTime;			// not on the wire: the time the frame / animtime clock runs from (SampleAt: the earlier sample's time)
};
// P15cf.7: renderAmt rides in the free bits 3 - 7 of the sample's flags byte (the sample stays 46 bytes): 0 none, 1 - 29 the amount, 30 the teammate view (102), 31 not drawn (255)
int PackRenderAmt( int renderAmt );
int UnpackRenderAmt( int code );
struct Shot { float time; unsigned char weaponId; };
// P15cc.4: the scope picture of a replay: shown when the killer's weapon has a scope row and his recorded fov is a zoomed one (tf_scope::IsZoomedFov)
bool ReplayScoped( int weaponId, int fov, int attachItem = 0 );	// P15db.5: attachItem = the recorded Scope item (tf_weapon_attach::ItemId as an int): an ACOG gun is scoped like the AUG A3
int ReplayFov( int recordedFov, int watcherDefaultFov );	// recorded 0 (not zoomed) -> the watcher's default fov; else the recorded one
struct Interval { float from, to; };

enum class SkipWhy : unsigned char { None = 0, Off, SinglePlayer, BotVictim, Suicide, World, Npc, Bomb, ShortHistory };
struct KillFacts { bool enabled, multiplayer, victimIsBot, killerIsPlayer, killerIsVictim, killerIsNpc, inflictorIsBomb; float killerHistory; };
SkipWhy Eligible( const KillFacts &f );		// None = start a killcam
const char *SkipName( SkipWhy w );

enum class FinalKind : unsigned char { None = 0, Round, Match };
// roundEndWhy = tf_round_rules::Why as int (0 for a TDM / FFA match end); lastKillAge = round end time - last player kill time
struct FinalFacts
{
	bool enabled, multiplayer, anyHuman;
	int roundEndWhy;
	bool matchWinningKill;
	bool killerIsPlayer, killerIsVictim, killerIsNpc, inflictorIsBomb;
	bool victimWasLastOrVip;
	float lastKillAge;
	float killerHistory;
};
FinalKind FinalEligible( const FinalFacts &f );
float FinalEnd( float killTime, float windowLength );		// killTime + kFinalDelay + windowLength
float FinalHoldUntil( float finalEnd );				// finalEnd + kFinalTail
float RestartAt( float todaysRestart, float holdUntil );	// max; holdUntil 0 = today's

struct Window { float from, to, killTime; };
Window MakeWindow( float killTime, float killerSpawnTime );

std::vector<Interval> MergeIntervals( const std::vector<float> &visibleTimes, float linger, float from, float to );
bool InIntervals( const std::vector<Interval> &iv, float t );
bool InViewCone( float viewerYawDeg, const float eye[3], const float target[3], float coneDeg );

enum class Phase : unsigned char { None = 0, Hold, Streaming, Playing, Done };
// now: server time; killTime: the kill; streamDone: every chunk sent; clientReady: the victim confirmed End; playStart: the time Playing began (0 = not yet); length: window length
Phase PhaseAt( float now, float killTime, bool streamDone, bool clientReady, float playStart, float length );
float PlayStartAt( float now, float killTime, bool streamDone, bool clientReady );	// the time playback may begin (0 = not yet)

enum class MsgType : unsigned char { Begin = 1, Track = 2, Shots = 3, Play = 4, Stop = 5, End = 6, Brush = 7, BrushSound = 8, SilenceStatic = 9, Grenade = 10, GrenadeEvents = 11, Npc = 12 };	// P15ca.18.4: 7 a map brush entity track, 8 a sound a brush entity made, 9 stop a live static sound
struct Header { unsigned char killer, victim, weaponId, killerTeam, flags; float windowLength, killOffset; unsigned short tracks, shots; };	// flags: 1 final, 2 match
int EncodeHeader( const Header &h, unsigned char *out, int cap );
bool DecodeHeader( const unsigned char *in, int len, Header &h );
// returns bytes written (0 when nothing fits); `written` = how many samples (shots) fitted
int EncodeTrackChunk( int slot, const Sample *samples, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeTrackChunk( const unsigned char *in, int len, float windowStart, int &slot, std::vector<Sample> &appendTo );
int EncodeShots( int slot, const Shot *shots, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeShots( const unsigned char *in, int len, float windowStart, int &slot, std::vector<Shot> &appendTo );

// gaitFrames: the numframes of the gait sequence (0 = unknown). The gait frame is interpolated between two samples with the same gait sequence;
// with gaitFrames known, a drop from a high frame to a low one is a wrap of the looping cycle and is interpolated through it
bool SampleAt( const std::vector<Sample> &track, float t, Sample &out, float gaitFrames = 0.0f );
float LerpGaitFrame( float a, float b, float f, float gaitFrames );

// P15ca.18.5: the puppet's body is posed as the live game sent it (hips along the movement, torso twisted back to the aim), not turned to the view yaw
constexpr float kBodyYawSnapDeg = 90.0f;
float LerpBodyYaw( float a, float b, float f );	// the server's 180 degree gait flip between two samples is not interpolated (it would spin the hips through sideways): a is kept
struct BodyPose { float yaw; unsigned char blending[2]; unsigned char controller[4]; };
BodyPose PuppetBodyPose( const Sample &s, bool viewYawCompat );	// compat (test-build A/B): the old pose, view yaw and centred blending / controllers

// P15ca.18: the victim marker (a tag "YOU" / the victim's name over his body, pinned to the screen edge with an arrow when he is off screen)
constexpr float kMarkerHeadStanding = 44.0f, kMarkerHeadDucking = 26.0f, kMarkerHeadDead = 6.0f;	// units above the origin (hull centre) where the tag's triangle points
constexpr float kMarkerArrowGap = 14.0f, kMarkerArrowSize = 14.0f;					// pixels: label edge to arrow centre, arrow half length
float MarkerHeadHeight( bool alive, bool ducking );
// does the client draw a puppet for this slot? Every recorded player but the killer (his eye is the camera): the victim too, whoever he is (the local player included)
bool Puppeted( int slot, int killerSlot, int sampleCount );

// P15cc.5: a replayed shot is a positioned WORLD sound (entity 0) at the shooter's recorded eye, never the shooter's own entity: the engine plays the
// listener's own entity as the view entity (full volume, at the camera: the victim's own gun sounded "inside the killer's head"), and a slot entity that
// is in the live packet takes its live origin. Entity 0 is static, played at the given origin and spatialised against the replay camera. It is played on
// CHAN_AUTO (0): on entity 0 a CHAN_WEAPON sound would cut the previous shot of every other shooter.
constexpr int kShotEntity = 0, kShotChannel = 0;
constexpr float kShotVolume = 1.0f, kShotAttenuation = 0.8f;	// the live fire events: VOL_NORM, ATTN_NORM
constexpr int kShotPitchBase = 94, kShotPitchRandom = 15;		// the live fire events: 94 + random( 0 .. 15 )
int ReplaySoundEntity( int slot );					// kShotEntity for every slot
float ReplaySoundGain( float distance, float attenuation );		// the engine's distance factor: max( 0, 1 - distance * attenuation / 1000 )
struct MarkerLayout
{
	int screenW, screenH;
	int labelW, labelH;		// the tag (text plus triangle) in pixels
	int top, bottom, margin;	// the safe band: below the top banner, above the "SPACE: skip" line, in from the left and right
};
MarkerLayout MarkerLayoutFor( int screenW, int screenH, int labelW, int labelH );	// the banner / footer rows of tf_killcam_client::DrawBanner
struct Marker { bool arrow; float x, y; float arrowX, arrowY, arrowDirX, arrowDirY; };	// x, y: the centre of the tag; arrow*: the arrow centre and its unit direction (arrow only)
// px, py: the projected head point in pixels (utils.cpp WorldToScreen: also valid, with the right sign, for a point behind the camera); behind: it is behind the camera
Marker PlaceMarker( const MarkerLayout &l, float px, float py, bool behind );

// P15ca.18.3: a killcam shows only the past. While it plays, nothing of the live game reaches the watcher
constexpr unsigned short kReplayMark = 0x4B43;		// curstate.iuser4 of a temp entity the replay itself made (its muzzle flashes): the only temp entities drawn during a replay
constexpr int kSvcTempEntity = 23;				// the engine's svc_temp_entity (the first byte of every TE message)
// what the server knows about an entity it is about to send to a watcher
struct LiveEntityFacts
{
	bool isHost;		// the watcher's own entity (the client needs it for its fields)
	bool isPlayerOrNpc;	// FL_CLIENT, FL_FAKECLIENT, FL_MONSTER or a player class
	bool isBrushModel;	// a "*N" model: the map's doors, lifts, buttons
	bool hasOwner;		// pev->owner is set: a thrown grenade, a projectile, a shell, an effect of someone
	bool movesFreely;	// movetype toss, bounce, fly, bounce-missile, fly-missile, step or walk
};
bool LiveEntityReachesWatcher( const LiveEntityFacts &f );	// false = do not send it to this watcher
// a temp entity message sent to everybody (MSG_BROADCAST, MSG_ALL) is split per client while somebody watches a killcam, so the watcher is skipped
bool TempEntityNeedsSplit( bool broadcastDest, int msgType, bool anyWatcher );
bool ClientDrawsTempEntity( bool killcamActive, unsigned short mark );	// client: a live temp entity is not drawn during a replay, the replay's own is
bool ClientRunsLiveEvent( bool killcamActive );				// client: a gunfire / impact event of the live game is dropped during a replay

// ---- P15ca.18.4: the remaining present leaks ----
// (1) map brush entities: doors, lifts, trains, rotating things, pushables and breakables are recorded where they changed and posed from the recording during the replay
enum class BrushClass : unsigned char { None = 0, Door, Lift, Train, Rotating, Pushable, Breakable, Button };
BrushClass BrushClassOf( const char *classname );		// None = not tracked
constexpr unsigned char kBrushExists = 1, kBrushVisible = 2, kBrushSolid = 4;
constexpr float kBrushMinGap = 1.0f / 15.0f, kBrushHistory = 14.0f;	// a moving one is recorded at most 15 times a second; the history outlives the longest build + replay
constexpr int kMaxBrushRecords = 96, kMaxBrushSounds = 64;
struct BrushSample { float time; float origin[3]; float angles[3]; unsigned char flags, renderMode, renderAmt; };	// flags: kBrush*
struct BrushSound { float time; unsigned char channel, volume, attenuation; std::string name; };	// volume 0..255, attenuation x 64
bool BrushStateDiffers( const BrushSample &a, const BrushSample &b );	// origin 0.05 u, angles 0.05 deg, flags and render fields
bool BrushRecordDue( const BrushSample &last, const BrushSample &cur, float minGap );	// differs, and a flag change at once, a mere move at most every minGap
void BrushPrune( std::vector<BrushSample> &s, float cutoff );		// drops the samples older than cutoff, keeps the last older one (the state that holds into the history)
bool BrushNeedsSending( const std::vector<BrushSample> &s, float from );	// it changed since the window start (a sample at or after it): the present may differ from the past
// the replay's samples: the state at `from` (carried forward, or absent / the first seen state when nothing older is known) and every sample in (from, to]
void BrushWindow( const std::vector<BrushSample> &s, bool existedBefore, float from, float to, std::vector<BrushSample> &out );
bool BrushAt( const std::vector<BrushSample> &s, float t, BrushSample &out );	// interpolated origin and angles, the flags of the earlier sample; false when empty
int EncodeBrushChunk( int key, int index, int modelIndex, BrushClass cls, const BrushSample *s, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeBrushChunk( const unsigned char *in, int len, float windowStart, int &key, int &index, int &modelIndex, BrushClass &cls, std::vector<BrushSample> &appendTo );
int EncodeBrushSound( int key, const BrushSound &s, float windowStart, unsigned char *out, int cap );
bool DecodeBrushSound( const unsigned char *in, int len, float windowStart, int &key, BrushSound &out );
bool BrushSuppressLive( bool killcamActive, bool recorded );		// client: the live brush entity is not drawn when the replay poses its recorded state
bool BrushSoundReplayable( const char *name );				// a sound a brush entity made is replayed (not a sentence or a stream)
int BrushSoundChannel( int channel );				// the replay plays a static-channel sound on the body channel: the client stops it when the replay ends

// (2) a live static or looping sound (CHAN_STATIC, ambient) goes to everybody (MSG_ALL): the watcher gets a message that stops it again at once
constexpr int kChanStatic = 6, kSndStop = 1 << 5, kSndChangeVol = 1 << 6, kSndChangePitch = 1 << 7;
bool StaticSoundNeedsSilencing( int channel, int soundFlags );	// a start of a static sound (not a stop or a volume / pitch change of one already playing)
int EncodeSilence( int entIndex, int channel, const char *sample, unsigned char *out, int cap );
bool DecodeSilence( const unsigned char *in, int len, int &entIndex, int &channel, std::string &sample );

// (3) user messages that show the live world: held back from a watcher, or kept and sent when his replay is over
enum class LiveMsg : unsigned char { Other = 0, TempEntity, Shake, Fade, Flash, Particle, BombSound, MusicFade, Decal, PostFx };
enum class LiveMsgAction : unsigned char { Pass = 0, Drop, Defer };
LiveMsgAction LiveMessageAction( LiveMsg k );	// Drop: an effect of the moment; Defer: persistent world state (decals, post effects), sent once the replay is over; Pass: HUD text, scores, round state
bool MessageNeedsSplit( bool broadcastDest, LiveMsgAction action, bool anyWatcher );	// sent to everybody: one message per client that does not watch
bool MessageHeldForWatcher( bool destIsOneClient, bool thatClientWatches, LiveMsgAction action );	// sent to one client who watches: swallowed

// (4) skip timing: the gate stays on after the replay ended on the server until the client says it ended too (or a timeout)
constexpr float kGraceMax = 1.5f;
bool GateOn( bool playing, bool skipped, bool graceOn, float graceUntil, float now );
// P15cc.2: does the server hold the live entities (players, items, bomb, NPCs, grenades, effects) back from this client now? A personal killcam: only while it plays (not skipped), then in the grace after it (P15ca.18.4).
// A final killcam viewer: from his play start to his stop, a skip included (F7). Never during the death hold, the stream or the final killcam's pre-roll: a death never hides a visible player.
bool HidesLiveEntities( bool hasView, bool final, bool playing, bool skipped, bool graceOn, float graceUntil, float now );

// (5) a fire event with an invoker that is not global is filtered by the position of each client's entity: parked, it never reaches a watcher
bool EventParkable( bool globalEvent, bool hasInvoker );

// (6) voice: a watcher hears nobody but himself for the length of the replay
bool VoiceListens( bool listenerWatches, int listener, int talker );

// ---- P15cc.1: the kill cam shows the grenade ----
// a thrown grenade is recorded like a brush entity (BrushSample: origin, angles, kBrushExists | kBrushVisible) plus its bounces and its blast; the replay draws it and plays them again
enum class GrenadeEventKind : unsigned char { Bounce = 1, Explode = 2 };
struct GrenadeEvent { float time; GrenadeEventKind kind; float origin[3]; };
constexpr int kMaxGrenadeRecords = 48, kMaxGrenadeEvents = 32;
constexpr unsigned char kGrenadeKilling = 1;	// chunk flag: the grenade that made this kill
int EncodeGrenadeChunk( int key, int weaponId, int modelIndex, int sequence, unsigned char flags, const BrushSample *s, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeGrenadeChunk( const unsigned char *in, int len, float windowStart, int &key, int &weaponId, int &modelIndex, int &sequence, unsigned char &flags, std::vector<BrushSample> &appendTo );
int EncodeGrenadeEvents( int key, const GrenadeEvent *e, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeGrenadeEvents( const unsigned char *in, int len, float windowStart, int &key, std::vector<GrenadeEvent> &appendTo );
// which grenade samples go into a build: the killing one always (it is the cause of death), another only inside the killer's visible intervals
bool GrenadeSampleSent( bool killing, const std::vector<Interval> &visible, float t );
// the banner weapon of a kill: the grenade that killed (its weapon id, 0 = not a grenade kill) else the killer's weapon in hand
int BannerWeapon( int inflictorGrenadeId, int activeWeaponId );
// the samples of a window as a build sends them: every one for the killing grenade; for another only those inside the visible intervals, a gap between two kept runs is closed by
// "not there" markers (flags 0) so the client neither draws nor interpolates the grenade across it
void GrenadeGate( const std::vector<BrushSample> &window, bool killing, const std::vector<Interval> &visible, std::vector<BrushSample> &out );

// ---- P15cq.8: the kill cam shows the hostages ----
// a hostage is recorded at 15 Hz (origin, yaw, the pose as sequence / frame / framerate, flags); a build sends only the samples the killer's view saw (kNpcVisible), as for players,
// and the client draws a puppet of it (a studio model of the recorded model index) only at those times. The live hostages stay held back (LiveEntityReachesWatcher)
constexpr float kNpcRecordHz = 15.0f;
constexpr int kMaxNpcRecords = 8;
constexpr unsigned char kNpcAlive = 1, kNpcDucked = 2, kNpcVisible = 4, kNpcExists = 8;	// kNpcExists: the entity was there (a rescued hostage is gone: a sample with no flags)
struct NpcSample { float time; float origin[3]; float yaw; short sequence; float frame, framerate; unsigned char flags; float animTime; unsigned char bar, ledTeam, health; };	// animTime, ledTeam, health: not on the wire (animTime: the earlier sample's time; ledTeam, health: the server's record, P15cu.2); bar (P15cu.2): on the wire, 0 = no HP bar, 1..100 = the bar's health %
int EncodeNpcChunk( int key, int modelIndex, const NpcSample *s, int count, float windowStart, unsigned char *out, int cap, int &written );
bool DecodeNpcChunk( const unsigned char *in, int len, float windowStart, int &key, int &modelIndex, std::vector<NpcSample> &appendTo );
// origin and yaw interpolated between two samples that both exist and are visible; else the earlier sample as it is (sequence, flags); false before the first sample and on an empty track; after the last: the last
bool NpcSampleAt( const std::vector<NpcSample> &track, float t, NpcSample &out );
// P15cu.2 (H119): the hostage HP bar of a replay. The bar is decided per watcher view when a build is encoded, so the stream of a watcher never holds the health of a hostage his team did not lead
enum class NpcView : unsigned char { SpecialForce = 0, Rebels, Everyone };	// the watcher's hostage view
NpcView WatcherView( int watcherTeam );	// tf_teams::Team as an int: 1 (Rebel) -> Rebels, 2 (Special Force) -> SpecialForce, anything else (none, spectator, unknown) -> Everyone
unsigned char NpcBarFor( NpcView v, unsigned char ledTeam, unsigned char health );	// the bar byte: 0 when this view does not show that leader's hostage or health is 0; else health clamped to 1..100
const char *NpcViewName( NpcView v );	// "sf", "rebels", "everyone" (the log lines)
// the samples of a window as a build sends them: only those inside the visible intervals (flagged kNpcVisible); where a visible run ends, a "not there" marker (flags 0) at the next sample's time,
// so the client neither draws nor interpolates the hostage across the cut
void NpcGate( const std::vector<NpcSample> &window, const std::vector<Interval> &visible, std::vector<NpcSample> &out );
}
