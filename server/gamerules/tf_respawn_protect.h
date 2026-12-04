/*
tf_respawn_protect.h - Tactical Force P15y: the respawn and spawn-protection bookkeeping shared by the team deathmatch and the free-for-all
The per-slot state that CTeamDeathmatchMode (P15s) kept in private arrays: when a player's protection starts and ends, when he died, the "Respawning in N" count last shown,
the damage-blocked log throttle; and the per-frame update (protection end, the 7 s respawn, the countdown to humans). The timing rules are the pure ones of
game_shared/tf_tdm_rules.h (RespawnDue, RespawnCountdown, Protected, DamageBlock). A mode owns one Tracker with its Style: the log prefix ("TFTDM" / "TFFFA"), the glow
colour and an optional " team=<name>" log field, so the team deathmatch's log lines stay byte-identical to P15s.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

class CBasePlayer;
class CBaseEntity;

namespace tf_respawn_protect
{
struct Style
{
	const char *logPrefix;						// "TFTDM", "TFFFA"
	bool (*glow)( CBasePlayer *pl, unsigned char rgb[3] );		// the glow shell colour of this player (rgb preset to white); null: white
	const char *(*teamField)( CBasePlayer *pl );			// the name logged as " team=<name>"; null function: no team field in the log lines
};

class Tracker
{
public:
	explicit Tracker( const Style &s );
	void Clear( void );					// every slot back to "not protected, alive, no countdown" (a level start)

	void OnSpawn( CBasePlayer *pl, bool protect, float protectSeconds );	// a respawn: the dead state clears; protect: the protection and the glow start, else the glow is cleared
	void OnDeath( CBasePlayer *pl );			// ends the protection ("death"), the death time is now
	void OnDisconnect( CBasePlayer *pl );			// ends the protection ("disconnect"), forgets the slot
	void EndForRestart( CBasePlayer *pl );			// a match restart: ends the protection ("restart")
	void EndProtect( CBasePlayer *pl, const char *why );	// ends the protection and the glow, logs "protect end"
	bool IsProtected( const CBasePlayer *pl ) const;

	// each Live frame: ends the protection that ran out, and for each dead player of the match (inMatch) whose 7 s are over logs "respawn" and calls respawn( pl, ctx );
	// the dead humans are told "Respawning in N" (once per number), the text clears at the respawn
	void Update( float now, float protectSeconds, bool (*inMatch)( CBasePlayer * ), void (*respawn)( CBasePlayer *, void * ), void *ctx );

	// true (and logged once a second per attacker, "damage blocked ... why=<victim-protected|match-ended>") when the victim must not take this damage; world damage never
	bool BlockDamage( CBasePlayer *victim, CBaseEntity *attacker, bool matchEnded );

	static void ClearGlow( CBasePlayer *pl );

	// public so the test build's self-tests can read and age them
	float protectUntil[33] = {};	// 0 = not protected
	float protectStart[33] = {};
	float deadAt[33] = {};		// 0 = alive

private:
	Style m_style;
	int m_countdown[33] = {};	// the last "Respawning in N" shown, -1 none
	float m_nextBlockLog[33] = {};

	static int Slot( const CBasePlayer *pl );
	void StartProtect( CBasePlayer *pl, float seconds );
};
}
