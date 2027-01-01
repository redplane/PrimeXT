/*
tf_team_round_mode.h - Tactical Force P15az.7: the round machinery shared by every team-round mode (bomb defuse and elimination)
CTeamRoundModeBase holds what CBombDefuseMode (P15f) kept that is not about the bomb: the phases (Idle, Freeze, Live, Ended), the round and its clock, the best of N
match, the late joiners, the restart (map clean-up, every player back on a team), the dead who wait for the next round (no respawn) and the P15h mission-result
images. A mode derives from it and supplies the round decision (DecideRound) plus the optional hooks of the bomb. Moved here from tf_mode.cpp; behaviour and log
lines of bomb defuse are unchanged.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_team_mode.h"

class CTeamRoundModeBase : public CTeamModeBase
{
public:
	CTeamRoundModeBase();
	~CTeamRoundModeBase() override;
	static bool Frozen( void );	// the freeze time of a round is running (players cannot move or fire)

	// A player who died waits for the next round; one who joins in the first 20 s of a round spawns at once (a later joiner is put to wait at once).
	bool FPlayerCanRespawn( CBasePlayer *pl, bool defaultAnswer ) override;
	bool SkipSpawnLoadout( CBasePlayer *pl ) override;	// P15aq.1 (NQ-5): bots only; a human survivor is stripped and re-equipped at every round start
	void ClientDisconnected( CBasePlayer *pl ) override;
	bool WeaponBanned( const CBasePlayer *pl, int weaponId ) const override;	// P15cf.6 (D6.3): a Ghost Rebel may carry only melee, the flashbang, the C4 and (not on as_) the shield
	void PlayerKilled( CBasePlayer *victim, entvars_t *killer, entvars_t *inflictor ) override;	// P15bb.4: the bot team split's death experience

protected:
	virtual tf_round_rules::Decision DecideRound( const tf_round_rules::Counts &c, bool clockExpired ) = 0;	// bomb defuse: Decide( c, bomb, ... ); elimination: DecideElimination
	virtual const char *MatchKind( void ) const = 0;							// "bomb-defuse" / "elimination": RequestMatchEnd
	virtual void OnRoundReset( void ) {}									// StartRound, first: the mode's own round state goes
	virtual int OnRoundCleanup( void ) { return 0; }							// StartRound: the mode's map clean-up (bomb: the planted bombs); returns how many entities went
	virtual float FreezeSeconds( void ) const;						// P15ci.1: the freeze time of the round that starts (default: the mp_freezetime setting; a Zombie round has none)
	virtual void OnRoundPrepare( void ) {}									// StartRound: after OnRoundCleanup / CleanUpMapCommon, before tf_bot_manager::RoundStartBegin and the respawns (VIP: the pick)
	virtual bool KeepsCarried( CBasePlayer *p ) const { return true; }					// RespawnSurvivor: a bot survivor keeps his weapons only when true (else the plain respawn)
	virtual void OnRoundPlayer( CBasePlayer *p ) {}								// StartRound, per player on a team, before the respawn (bomb: strip the C4)
	virtual void OnRoundSpawned( CBasePlayer **rebels, int nRebels ) {}					// after every respawn (bomb: the C4 carrier is drawn)
	virtual void OnRoundBegun( void ) {}									// after the bots' round start (bomb: the bomb state goes to every client)
	virtual void OnRoundLive( void ) {}									// P15ba.5: end of GoLive (VIP: the "is the VIP" print again when the freeze was long)
	virtual void OnRoundEnded( const tf_round_rules::Decision &d ) {}					// EndRound (bomb: the bomb icon goes away)
	virtual void OnRoundTick( void ) {}									// P15ci.3: every frame of a Live round, after the joiners and before the decision (Zombie: the countdown and the selection)
	virtual bool SpectatorWaitsForNextRound( void ) const { return false; }				// P15cv.4 (Q14): a player who was team-less after the round went Live waits for the next round (hostage rescue)
	virtual bool JoinsLateRound( float secondsIntoLive ) const;						// P15ci.3: a player put on a team in a Live round spawns at once (default: the first 20 s; Zombie: until the first zombies are picked)
	void CheckRoundNow( void );										// P15ci.3: decide the Live round now (an infection ends it in its own frame); no effect outside a Live round

	void EndRoundDev( void ) override;
	int KillLimitByte( void ) const override;	// the 8th byte of TFRound carries the best-of-N target (N rides in the byte; no HUD text since P15ce.2)

	bool m_spectated[33] = {};	// P15cv.4: a human seen team-less since the round went Live (reset at every Live)
	bool m_inRound[33] = {};	// takes part in the round (alive, or died in it); a late joiner who waits is not

private:
	bool m_matchOver = false;
	int m_target = 0;	// P15ax.3: latched at the first round
	CBasePlayer *m_keepFor = nullptr;	// the survivor being respawned: no loadout top-up

	void RoundThink( void ) override;
	tf_round_rules::Counts CountRound( void );
	void GoIdle( void );
	void GoLive( void );
	void NoteSpectators( void );			// P15cv.4 (Q14)
	void HandleJoiners( void );
	int HumansInRound( int exceptIndex ) const;	// P15ce.1: humans with m_inRound true (a bot is not one), the player exceptIndex excluded
	void VoidRound( int joiner );			// P15ce.1: the round is called off (no winner, not counted), "Game commencing", the next round starts after kVoidRestartDelay
	void EndRound( const tf_round_rules::Decision &d, const char *whyName );
	void RespawnSurvivor( CBasePlayer *p );
	void LatchTarget( void );
	void StartRound( void );
};
