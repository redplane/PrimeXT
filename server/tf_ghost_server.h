/*
tf_ghost_server.h - Tactical Force P15cf.2: the server side of the Ghost game play
Ghost is an overlay on the Default missions (bomb defuse, VIP, elimination): the Rebels are the ghosts. See TACTICAL_FORCE.md "Ghost game play (P15cf)".
*/
#pragma once

#include "tf_game_mode.h"
#include "tf_loadout_choice.h"

class CBasePlayer;

namespace tf_ghost_server
{
void OnDisconnect( int index );	// P15cu.4 (D4.4): the slot's sniper-ban note flag is cleared (BeginMap clears every flag at the map start)
void BeginMap( const tf_game_mode::Resolution &res );	// InstallGameRules, once per map: remembers the resolution and logs TFGHOST
bool MatchOn( void );	// a Ghost match is running (multiplayer, tf_mode ghost, a de_ / cs_ / as_ map): the one question every Ghost rule asks
bool IsGhostTeam( const CBasePlayer *pl );	// MatchOn and the player is a Rebel
bool IsGhost( const CBasePlayer *pl );	// IsGhostTeam, alive and not an observer
// P15cj.1 (D2): a living ghost is immune to concussion (the flashbang's damage kind): CBasePlayer::TakeDamage returns 0 first for it (no health, no armour wear, no pain, no knockback). Logs
// "TFGHOST immune player=<n> kind=concussion dmg=<d>" at most once a second per player.
bool ImmuneToDamage( const CBasePlayer *pl, int bitsDamageType, float damage );
const char *GameDescription( void );
// P15cf.8 (D8.2): sets the physics info key tfgh to "1" for a living ghost and "0" otherwise, only when the value changes (called every frame from PostThink: covers spawn, death, team change,
// map start). The client prediction and PM_Duck read it so the ghost's +10 % speed matches the server. Logs "TFGHOST speedkey player=<n> value=<0|1>" on a change.
void SyncPhysKey( CBasePlayer *pl );

// P15cf.6 (D6.2), P15cu.3: Equip: a Rebel of a Ghost match gets the filtered loadout (tf_ghost_rules::FilterLoadout: melee, flashbangs and the armour; never a shield);
// logs "TFGHOST equip player=<n> kept=<classes> removed=<classes> armour=<none|kevlar|kevlar-helmet>". False (loadout untouched, no log) for anybody else.
bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l );
// P15cf.6 (D6.3), P15cu.4: the gate of every pick-up and give: true = this Rebel may not carry this weapon (a gun, an explosive grenade, a shield), or this Special Force player a sniper or
// marksman rifle (tf_ghost_rules::SpecialForceMayCarry; the shield is allowed). False for any other Special Force weapon and outside a Ghost match; inside a DevGrantScope (test build) every ban but the shield stands down (P15cu.3). A pure answer, no log.
bool WeaponBanned( const CBasePlayer *pl, int weaponId );
// the pick-up guard's log: "TFGHOST pickup refused player=<n> weapon=<classname>" at most once a second
void LogPickupRefused( const CBasePlayer *pl, const char *classname );
// ---- P15cf.7: the ghost's visibility (D7.1 - D7.10). Pure rules: game_shared/tf_ghost_rules ----
void Frame( void );	// StartFrame: the "still" tracking of every living ghost (D7.1); logs "TFGHOST still player=<n> on|off speed=<u/s>"
void OnStrike( CBasePlayer *pl );	// tf_player_melee: a slash or a stab started (the ghost is shown at 10 % for 1 s)
// P15cu.5 (D5.3): the multiplier of this melee hit of `attacker` on `target`: 1.5 for a living ghost's knife (human or bot) on a Special Force player of a Ghost match from the victim's rear 90 degrees,
// else 1.0. rearOffDeg = the flat angle used (tf_ghost_rules::RearOffDeg), or -1 when this is not a ghost knife on a Special Force player of a Ghost match (nothing to log). Logs nothing.
float KnifeMultiplierFor( const CBasePlayer *attacker, const CBaseEntity *target, float &rearOffDeg );
enum class SendDecision : unsigned char { NotGhost = 0, NotSent, Faded, CameraOnly };	// P15cg.2 (D2.2): CameraOnly appended
// D7.4: what a client gets of this entity: NotGhost (not a living ghost, or the ghost's own client: nothing changes), NotSent (a still ghost for a Special Force / no-team viewer: the entity is
// not in the packet at all), Faded (renderAmt 13 - 26; P15cg.2: the same for a Rebel viewer; the caller sets rendermode kRenderTransTexture and EF_NOSHADOW) or
// CameraOnly (a Rebel spectator whose camera watches this still ghost: sent with renderfx 74, renderamt 0 and no gear, never drawn; the stock spectator camera needs the entity)
SendDecision Decide( const edict_t *host, const edict_t *ent, int &renderAmt );
// D7.5: a living ghost casts no shadow for any viewer, a ghost's own client included (the caller sets EF_NOSHADOW whatever Decide says)
bool NoShadow( const edict_t *ent );
// P15cg.3 (D3.2): -1 not a living ghost (outside a match too); else his own view model amount (0 = not drawn, 13 - 26), the test-build reveal overrides applied
int ViewModelAmt( const CBasePlayer *pl );
int KillcamAmt( const CBasePlayer *pl );	// D7.8: 0 not a ghost, 255 (kRenderAmtStill) still, else the Special Force view's renderamt
bool IsGhostEdict( const edict_t *ent );	// D7.9 / D7.10 helper: ent is a living ghost
// P15cf.9: what a Special Force bot may sense of a ghost. IsStill: the P15cf.7 still flag (no strike in the last second, below 5 u/s for 0.3 s); StepsHeard: his footsteps make noise now
// (tf_speed::FootstepHeard: on the ground above the run threshold, or moving on a ladder; a walking ghost is silent)
bool IsStill( const CBasePlayer *pl );
bool StepsHeard( const CBasePlayer *pl );
bool IsRunning( const CBasePlayer *pl );		// P15cl.3 (D1): a living ghost whose footsteps are heard now (above tf_speed::kRunThreshold on the ground, or moving on a ladder): the focus rule
#ifdef TF_DEV_TESTS
// D6.6 (test build only): the give and tf_test_give commands open this so evidence runs can still give a Rebel anything; the real game has no bypass
struct DevGrantScope { DevGrantScope(); ~DevGrantScope(); };
bool SniperNoteShown( int index );	// P15cu.4: the sniper-ban chat note was shown to this slot on this map
bool DevGrantActive( void );	// P15ci.2: a DevGrantScope is open (the Zombie weapon ban stands down too)
// P15cf.7 (tf_test_ghost view): force the still flag and the last strike time of a ghost (the next Frame recomputes the flag from his real movement)
void DevSetState( CBasePlayer *pl, bool still, float lastStrike );
// P15cf.9 (tf_test_ghostsf): the tf_dev_ghost_drive facility for code: the ghost moves at this horizontal speed along this yaw (degrees) from the next Frame on; speed 0 stops it
void DevSetDrive( int player, float speed, float yawDeg );
#endif
}

#ifdef TF_DEV_TESTS
void TF_Ghost_RegisterTest( void );	// server/tf_ghost_server.cpp: tf_test_ghostmatch; server/tf_ghost_test.cpp: tf_test_ghost (P15cf.6)
#endif
