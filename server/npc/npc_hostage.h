/*
npc_hostage.h - Tactical Force P15cm.1 / P15cm.2: CNpcHostage, the hostage of a hostage rescue round (classname hostage_entity)
P15cm.1 is the shell: the model, 100 HP, damage from every kind (no team check), the death (the shared NPC corpse that settles on the floor), the rescue (a hostage that follows a
leader and enters a rescue zone is removed and counts for the round) and the put-back at every round start (tf_hostage_server).
P15cm.2 gives it the Counter-Strike behaviour: its characteristic (coward / neutral / brave, hidden), the voice, the yield to Special Force (turn, wave, a line), the fear of Rebels and of
a gun pointed at it, the blinded pose after a flashbang, the pain and death lines. It never moves on its own; P15cm.3 gives it its following.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "npc/npc_base.h"
#include "tf_hostage_rules.h"

class CNpcHostage : public CNpcBase
{
	DECLARE_CLASS( CNpcHostage, CNpcBase );
public:
	void Spawn( void ) override;
	void Precache( void ) override;
	void KeyValue( KeyValueData *pkvd ) override;			// "trait" (coward / neutral / brave / random); "skin", "body" and "model" are the engine's own fields
	int Classify( void ) override { return CLASS_NONE; }		// nothing fights it by class
	int IRelationship( CBaseEntity *pTarget ) override { return R_NO; }	// it fights nobody
	BOOL TF_MonsterAllowed( void ) override { return TRUE; }	// a hostage is part of the map, whatever the tf_npc setting says
	void SetYawSpeed( void ) override { pev->yaw_speed = 120; }
	Schedule_t *GetSchedule( void ) override;			// stands still while alive
	void Killed( entvars_t *pevAttacker, int iGib ) override;	// every damage kills it the same; then the mode learns it
	void MonsterThink( void ) override;				// the rescue check every 0.1 s while it follows a leader; then the pose (found by sequence name)
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType ) override;	// P15cm.2 (H12, H13): every kind, every attacker; the pain line; a concussion blinds
	int ObjectCaps( void ) override;				// FCAP_IMPULSE_USE (P15cm.3 gives it a Use)

	// P15cm.2: what it is doing (Following, Cowering and Paused belong to P15cm.3)
	enum class State : unsigned char { Idle = 0, Yielding, Scared, Blinded, Following, Cowering, Paused };
	State GetState( void ) const { return m_state; }
	static const char *StateName( State s );
	int StateOf( void ) const { return (int)m_state; }

	void SetLeader( CBaseEntity *leader );				// P15cm.3 sets it when a player calls the hostage; the test commands set it too
	CBaseEntity *Leader( void ) { return m_hLeader; }
	bool Rescued( void ) const { return m_bRescued != 0; }
	bool Dying( void ) const { return m_bDying != 0; }		// Killed ran: dead for the round count at once (pev->deadflag follows in a later frame)
	tf_hostage_rules::Trait TraitOf( void ) const { return m_trait; }

	DECLARE_DATADESC();

protected:
	bool CanFight( void ) const override { return false; }
	bool CanHitFromHere( void ) override { return false; }
	Schedule_t *CombatSchedule( CBaseEntity *pEnemy ) override;	// never in combat: the idle stand
	void TypeThink( float dt ) override;				// every think: SenseTick, then the state
	float WantedSpeed( bool run ) const override;			// tf_speed: run kBaseMaxSpeed, walk kMinMaxSpeed (P15cm.3 uses it)

private:
	void Rescue( void );
	void SenseTick( float now );					// every living player: distance, line of sight (eye to eye), held kind, off-axis angle; the announcements and the aim timers
	void ApplyPose( float now );					// the sequence of the state, by name (re-asserted after the idle schedule)
	void PlayRole( tf_hostage_rules::Seq role );			// LookupSequence by name over the alternatives, resolved once at spawn; a miss logs TFHOSTAGE seq-missing once
	bool Say( tf_hostage_rules::Voice v );				// a random existing file of the group(s), CHAN_VOICE, gated by VoiceAllowed; true = it played
	void ResolveSequences( void );
	bool SequenceGroupsPresent( const char *model );		// the engine loads <model>NN.mdl for a sequence group and stops the game when it is missing: refuse the model instead
	void SetState( State s );
	static void PrecacheVoices( void );
	EHANDLE m_hYieldTo;
	tf_hostage_rules::AimTimer m_aim[33];
	float m_lastSeenSay[33] = {};
	float m_lastVoice = -100.0f, m_blindUntil = 0.0f, m_yieldUntil = 0.0f, m_rebelScaredUntil = 0.0f, m_flinchUntil = 0.0f, m_nextSense = 0.0f;
	bool m_aimScared = false, m_waveDone = true;
	State m_state = State::Idle;
	int m_seqIdx[(int)tf_hostage_rules::Seq::Count] = {};
	int m_curRole = -1;
	int m_voiceCount = 0;
	char m_lastVoiceFile[64] = {};
	EHANDLE m_hLeader;
	int m_bRescued = 0;
	int m_bDying = 0;
	tf_hostage_rules::Trait m_trait = tf_hostage_rules::Trait::Neutral;
	char m_traitText[12] = {};					// the mapper's "trait" key as written, kept for the round records
	float m_flTfNextRescueCheck = 0.0f;
	const char *m_szModelInUse = "";				// the model Precache chose (not saved: a map load runs Spawn again)
#ifdef TF_DEV_TESTS
public:
	void DevFollow( CBaseEntity *leader ) { m_hLeader = leader; m_bDevFollow = 1; }
	void DevSetTrait( tf_hostage_rules::Trait t ) { m_trait = t; }
	void DevBlind( float seconds ) { m_blindUntil = gpGlobals->time + seconds; }
	int DevVoiceCount( void ) const { return m_voiceCount; }
	const char *DevLastVoice( void ) const { return m_lastVoiceFile; }
	int DevSeqIndex( tf_hostage_rules::Seq r ) const { return m_seqIdx[(int)r]; }
	int DevCurrentRole( void ) const { return m_curRole; }
	float DevBlindLeft( void ) const { return m_blindUntil > gpGlobals->time ? m_blindUntil - gpGlobals->time : 0.0f; }
	static void DevIgnoreHost( bool on ) { s_devIgnoreHost = on; }	// the evidence camera: a hostage does not notice the (non-bot) host while it is on
	static bool s_devIgnoreHost;
	float DevRestClearance( void ) { return BodyRestClearance(); }
	void DevForgetAnnounced( void ) { for( int i = 0; i < 33; i++ ) m_lastSeenSay[i] = -100.0f; m_lastVoice = -100.0f; }
private:
	int m_bDevFollow = 0;						// tf_dev_hostage_follow: walk straight at the leader (removed in P15cm.3 when the real following exists)
#endif
};
