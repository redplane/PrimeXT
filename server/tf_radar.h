/*
tf_radar.h - minimap radar data for Tactical Force (P9, P15by.1)
Sends each human client the positions of its living teammates (humans and bots, also outside its PVS, team game plays only) and the enemies it heard
firing within 25 m during the last 3 s (a red diamond frozen at the firing position, per hearer), as the TFRadar user message.
In single-player (and coop) the hostile NPCs the player's side sees are sent as before.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include <vector>
#include "tf_radar_rules.h"

#define TFRADAR_MAX_ENTRIES	64
#define TFRADAR_FLAG_TEAMMATE	(1 << 0)
#define TFRADAR_FLAG_SPOTTED	(1 << 1)
#define TFRADAR_FLAG_MONSTER	(1 << 2)
#define TFRADAR_FLAG_BOMB	(1 << 3)	// P15i: this entry carries the bomb (carried: on the carrier's entry; dropped / planted: an entry of its own)
#define TFRADAR_BOMB_KIND_SHIFT	4		// P15i: 2 bits, 1 carried, 2 dropped, 3 planted (tf_bomb_rules::BombKind)
#define TFRADAR_FLAG_LASTKNOWN	(1 << 6)
#define TFRADAR_FLAG_HOSTAGE	(1 << 7)	// P15cq.7 (H75): a hostage entry (tf_radar_rules::kFlagHostage), sent only to the living members of the team that controls it	// P15by.1: an enemy entry at a position from the past (the shot he was heard firing), frozen

class CBaseEntity;
class CBasePlayer;
class Vector;
struct edict_s;
typedef struct edict_s edict_t;

class CTFRadar
{
public:
	void Think();	// StartFrame; rate-limited by tf_radar_hz
	void Reset();	// map change
	void OnShot( CBasePlayer *shooter, bool suppressed );
	void OnSpawn( CBasePlayer *pl );
	void OnDisconnect( edict_t *e );
	const tf_radar_rules::RevealBook &Book() const { return m_book; }
private:
	bool IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target );
	// P15i: the bomb that exists now (tf_bomb_vis::Current), asked once per tick
	struct BombNow { bool exists = false; int kind = 0; CBaseEntity *ent = nullptr; CBasePlayer *carrier = nullptr; };	// kind: tf_bomb_rules::BombKind
	// P15cs.3: tracked = the living humans a living nemesis's minimap shows live (SPOTTED only); empty for everybody else. Every entry passes the nemesis guard (tf_radar_rules::MayHoldNemesisPosition).
	void SendTo( CBasePlayer *client, const std::vector<CBaseEntity *> &teammates, const std::vector<CBaseEntity *> &spotted, const std::vector<int> &heardIdx, const std::vector<float> &heardPos, const BombNow &bomb, const std::vector<CBaseEntity *> &tracked );
public:
#ifdef TF_DEV_TESTS
	// P15cs.3 (test build): hands this client a message in which every list holds the nemesis (teammate, spotted, heard, tracked); the guard must drop every entry (logs probe-leak lines)
	int DevProbe( CBasePlayer *client, CBasePlayer *nemesis );	// returns how many entries of the probe message hold the nemesis (must be 0 for a client that is not a living nemesis)
#endif
private:
	void LogPolicy( bool teammates, bool enemies, bool monsters, bool everyone );
	void ForgetLogged( int player, const char *why );

	float m_flNext = 0.0f;
	int m_iTraces = 0;		// traces in the current one second window (developer log)
	float m_flLogTime = 0.0f;
	tf_radar_rules::RevealBook m_book;
	unsigned char m_state[tf_radar_rules::kMaxPlayers + 1][tf_radar_rules::kMaxPlayers + 1] = {};	// [receiver][target]: 1 = heard (logged), for TFRADARREVEAL
	int m_lastPolicy = -1;
};

extern CTFRadar g_TFRadar;

// P15e: the radar's spotting test (view cone tf_radar_fov, a clear line from the viewer's eye) as a free function, used by the bomb visibility rule
bool TFRadar_IsSpottedBy( CBaseEntity *viewer, CBaseEntity *target );
bool TFRadar_IsPointSpottedBy( CBaseEntity *viewer, const Vector &point, CBaseEntity *target );	// the cone and line to a point (the bomb: origin + 4 u)

// P15by.1: a player fired a gun (CServerWeaponLayerImpl::FireBullets). suppressed is the hook of a future silencer (no gun is silenced today).
void TFRadar_OnPlayerShot( CBasePlayer *shooter, bool suppressed = false );
void TFRadar_OnPlayerSpawn( CBasePlayer *pl );		// CBasePlayer::Spawn: the reveal records of this player (as hearer and as shooter) are dropped
void TFRadar_OnPlayerDisconnect( edict_t *e );		// ClientDisconnect
namespace tf_radar_server
{
bool IsFlashed( CBasePlayer *pl, float now );		// P15by.1 D8: the afterimage blinds him (Blind) or his ears ring
}

#ifdef TF_DEV_TESTS
// P15cs.3 (test build): the entries of the last message to this client (entity, flags, origin as sent); returns how many (at most cap); sentAt = the game time of that message (0 = none yet)
struct TFRadarDevEntry { int ent; int flags; float org[3]; };
int TFRadar_DevLastSent( int client, TFRadarDevEntry *out, int cap, float *sentAt );
int TFRadar_DevHostageLeaks( void );	// P15cv.4: hostage entries the guard dropped for a client that may not have them (never above 0 outside the probe)
int TFRadar_DevHostageProbeLeaks( void );
void TFRadar_DevHostageIgnoreRule( bool on );	// the guard probe: the hostage rule is skipped for the next thinks
int TFRadar_DevLeakCount( void );	// every leak the guard dropped since the map load (a probe counts separately: TFRadar_DevProbeLeaks)
int TFRadar_DevProbeLeaks( void );
int TFRadar_DevNemesisShots( void );	// shots of a living nemesis that reached the radar rule (FireBullets)
// P15cq.7 (test build): the hostage entity indexes in the last list sent to this client (the message as written); returns how many (at most cap); sentAt = the game time of that list (0 = none sent yet)
int TFRadar_DevLastHostages( int client, int *ents, int cap, float *sentAt );
#endif

// registers the tf_radar* cvars (and the dev-only tf_test_radar commands), called from GameDLLInit
void TFRadar_RegisterCvars( void );
