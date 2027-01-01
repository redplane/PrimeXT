/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
#ifndef PLAYER_H
#define PLAYER_H


#include "pm_materials.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_attach.h"
#include "weapons/tf_player_anim.h"
#include "tf_teams.h"
#include "tf_kill_mark.h"
#include "tf_bomb_rules.h"
#include "weapons/tf_empty_weapon.h"
#include "weapons/tf_weapon_switch.h"
#include "weapons/tf_loadout.h"
#include "tf_loadout_server.h"
#include "tf_chat.h"	// P15co.1: the flood gate of a player's chat


#define PLAYER_FATAL_FALL_SPEED	1024	// approx 60 feet
#define PLAYER_MAX_SAFE_FALL_SPEED	580	// approx 20 feet
#define DAMAGE_FOR_FALL_SPEED		(float)100 / ( PLAYER_FATAL_FALL_SPEED - PLAYER_MAX_SAFE_FALL_SPEED )// damage per unit per second.
#define PLAYER_MIN_BOUNCE_SPEED	200
#define PLAYER_FALL_PUNCH_THRESHHOLD	(float)350 // won't punch player's screen/make scrape noise unless player falling at least this fast.

//
// Player PHYSICS FLAGS bits
//
#define		PFLAG_ONLADDER		( 1<<0 )
#define		PFLAG_ONSWING		( 1<<0 )
#define		PFLAG_ONTRAIN		( 1<<1 )
#define		PFLAG_ONBARNACLE	( 1<<2 )
#define		PFLAG_DUCKING		( 1<<3 )		// In the process of ducking, but totally squatted yet
#define		PFLAG_USING			( 1<<4 )		// Using a continuous entity
#define		PFLAG_OBSERVER		( 1<<5 )		// player is locked in stationary cam mode. Spectators can move, observers can't.
#define		PFLAG_ONROPE		( 1<<6 )

//
// generic player
//
//-----------------------------------------------------
//This is Half-Life player entity
//-----------------------------------------------------





#define TEAM_NAME_LENGTH	16

typedef enum
{
	PLAYER_IDLE,
	PLAYER_WALK,
	PLAYER_JUMP,
	PLAYER_SUPERJUMP,
	PLAYER_DIE,
	PLAYER_ATTACK1,
	PLAYER_RELOAD,		// P12z: the third-person reload pose
} PLAYER_ANIM;

void TF_ForcePlayerModelKey( CBasePlayer *pl );	// P12z: the "model" userinfo key is always terror
const char *TF_PlayerModelPath( CBasePlayer *pl );	// P15c: the model the player is drawn with (its team's, else g_pszTfPlayerModel)
BOOL IsSpawnPointValid( CBaseEntity *pPlayer, CBaseEntity *pSpot );
extern const char *g_pszTfPlayerModel;	// P12z: the model every player uses (terror.mdl, or models/player.mdl when it is not installed)

class CRope;

#define CHAT_INTERVAL 1.0f

#define MAX_KEYCATCHERS	MAX_ENTITYARRAY

typedef struct
{
	const char	*buttonName;
	int		buttonCode;
} catchtable_t;

class CPlayerKeyCatcher : public CBaseDelay
{
	DECLARE_CLASS( CPlayerKeyCatcher, CBaseDelay );
public:
	string_t	m_iszKeyPressed;
	string_t	m_iszKeyReleased;
	string_t	m_iszKeyHoldDown;

	DECLARE_DATADESC();	

	void	Spawn( void );
	void	KeyValue( KeyValueData *pkvd );
	void	CatchButton( CBaseEntity *pActivator, int buttons, int pressed, int released );
	int	ObjectCaps( void ) { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }

	virtual int Restore( CRestore &restore );
};

class CBasePlayer : public CBaseMonster
{
	DECLARE_CLASS( CBasePlayer, CBaseMonster );
public:
	int TF_OcclusionClass( void ) override { return TF_OCCLUSION_PLAYER; }	// P13q: a player is culled by line of sight
	int		random_seed;    // See that is shared between client & server for shared weapons code

	int		m_iPlayerSound;// the index of the sound list slot reserved for this player
	int		m_iTargetVolume;// ideal sound volume. 
	int		m_iWeaponVolume;// how loud the player's weapon is right now.
	int		m_iExtraSoundTypes;// additional classification for this weapon's sound
	int		m_iWeaponFlash;// brightness of the weapon flash
	float		m_flStopExtraSoundTime;
	

	int		m_afButtonLast;
	int		m_afButtonPressed;
	int		m_afButtonReleased;
	
	edict_t		*m_pentSndLast;			// last sound entity to modify player room type
	float		m_flSndRange;			// dist from player to sound entity
	float		m_flSndRoomtype;
	float		m_flFlashMuffleEnd;	// P15ag: the world sound is muffled (DSP room type) until this time; 0 = not muffled (saved)
	float		m_flTfFlashAt = -100.0f, m_flTfFlashImg = 0.0f, m_flTfFlashT = 0.0f;	// P15by.1: the flash afterimage that blinds this player now (time, strength, effect time; not saved): the radar hearing rule reads it
	float		m_flFallVelocity;
	
	int		m_rgItems[MAX_ITEMS];
	int		m_fKnownItem;		// True when a new item needs to be added
	int		m_fNewAmmo;			// True when a new item has been added

	unsigned int	m_afPhysicsFlags;	// physics flags - set when 'normal' physics should be revisited or overriden
	float		m_fNextSuicideTime; // the time after which the player can next use the suicide command


// these are time-sensitive things that we keep track of
	float		m_flTimeStepSound;	// when the last stepping sound was made
	float		m_flTimeWeaponIdle; // when to play another weapon idle animation.
	float		m_flSwimTime;		// how long player has been underwater
	float		m_flDuckTime;		// how long we've been ducking
	float		m_flWallJumpTime;	// how long until next walljump

	int		m_lastDamageAmount;		// Last damage taken
	float		m_tbdPrev;				// Time-based damage timer

	float		m_flgeigerRange;		// range to nearest radiation source
	float		m_flgeigerDelay;		// delay per update of range msg to client
	int		m_igeigerRangePrev;
	int		m_iStepLeft;			// alternate left/right foot stepping sound
	char		m_szTextureName[CBTEXTURENAMEMAX];	// current texture name we're standing on
	char		m_chTextureType;		// current texture type

	int		m_idrowndmg;			// track drowning damage taken
	int		m_idrownrestored;		// track drowning damage restored

	int		m_bitsHUDDamage;		// Damage bits for the current fame. These get sent to 
												// the hude via the DAMAGE message
	BOOL		m_fInitHUD;				// True when deferred HUD restart msg needs to be sent
	BOOL		m_fGameHUDInitialized;
	int		m_iTrain;				// Train control position
	BOOL		m_fWeapon;				// Set this to FALSE to force a reset of the current weapon HUD info

	EHANDLE		m_pTank;				// the tank which the player is currently controlling,  NULL if no tank
	EHANDLE		m_pMonitor;
	EHANDLE		m_pHoldableItem;
	EHANDLE		m_pVehicle;
	float		m_fDeadTime;			// the time at which the player died  (used in PlayerDeathThink())

	BOOL		m_fNoPlayerSound;	// a debugging feature. Player makes no sound if this is true. 
	BOOL		m_fLongJump; // does this player have the longjump module?
	int		m_iInCarState;		// player in car

	float		m_tSneaking;
	int		m_iUpdateTime;		// stores the number of frame ticks before sending HUD update messages
	int		m_iClientBattery;	// P15ba.7: the armour the client knows (-1 = resend)
	int		m_iClientHealth;	// the health currently known by the client.  If this changes, send a new
	int		m_iHideHUD;		// the players hud weapon info is to be hidden
	int		m_iClientHideHUD;
	int		m_iClientTriggerState;	// P12o: (weapon id << 8 | mode) last sent in TFTrigger, -1 = resend
	int		m_iFOV;			// field of view
	int		m_iClientFOV;	// client's known FOV
	byte		m_iClientWeapons[MAX_WEAPON_BYTES];	// client's known weapon flags
	int		m_iClientSndRoomtype;	// client last roomtype set by sound entity

	// usable player items 
	CBasePlayerItem	*m_rgpPlayerItems[MAX_ITEM_TYPES];
	CBasePlayerItem	*m_pActiveItem;
	CBasePlayerItem	*m_pClientActiveItem;  // client version of the active item
	CBasePlayerItem	*m_pLastItem;
	// P15p: a switch away from a weapon with a holster animation waits for it; the target is kept here, the wait is m_flNextAttack
	CBasePlayerItem	*m_pTfPendingItem = NULL;		// saved; NULL = no holster running
	int TF_PendingSwitchId();				// the pending target's weapon id, 0 = none (clientdata_t.vuser3.x)
	void TF_StartPendingSwitch( CBasePlayerItem *target, float holsterLen );
	void TF_CompletePendingSwitch();			// the wait is over: holster the weapon in hand, deploy the target
	void TF_CancelPendingSwitch( const char *why, bool redeploy );	// no holster is running any more; redeploy = the weapon in hand plays its draw again
	float TF_HolsterLengthOf( CBasePlayerItem *item );	// 0 = no holster animation (instant)

	// don't save restore this
	EHANDLE		m_hKeyCatchers[MAX_KEYCATCHERS];
	int		m_iNumKeyCatchers;

	// shared ammo slots
	int		m_rgAmmo[MAX_AMMO_SLOTS];
	int		m_rgAmmoLast[MAX_AMMO_SLOTS];

	// P15cr.2: a human's carry limit per ammo type (-1 = the type's maxCarry: bots, grenades), set by tf_magazines_server; not saved, reset at Spawn
	int		m_tfAmmoLimit[MAX_AMMO_SLOTS];
	int		m_tfMagGuns[MAX_AMMO_SLOTS] = {};	// P15cw.2: the normal spare of the guns counted so far per ammo type (before the Zombie floor), cleared by ResetLimits
	int		m_tfMagBought[MAX_AMMO_SLOTS] = {};	// P15cu.7: the pack rounds bought per ammo type this life (inside m_tfAmmoLimit; set by Equip, cleared by ResetLimits)
	unsigned long long m_tfMagCounted = 0;		// bit = weapon id that has added to a limit this life
	unsigned long long m_tfMagLoadoutTypes = 0;	// bit = ammo index his loadout gave (a gun of another type raises the limit when picked up)
	bool		m_tfMagEquipping = false;	// inside Equip: the pick-up raise and the cap log are silent
	bool		m_tfMagLimited = false;		// a human whose limits were set by Equip
	float		m_tfMagNextCapLog = 0.0f;

	Vector		m_vecAutoAim;
	BOOL		m_fOnTarget;
	int		m_iDeaths;
	float		m_flRespawnTimer;	// used in PlayerDeathThink() to make sure players can always respawn

	int		m_lastx, m_lasty;  // These are the previous update's crosshair angles, DON"T SAVE/RESTORE

	int		m_nCustomSprayFrames;// Custom clan logo frames for this player
	float		m_flNextDecalTime;// next time this player can spray a decal

	char		m_szTeamName[TEAM_NAME_LENGTH];
	int		m_iTfDamageHitgroup;	// P15bv.3: the hit group of the damage being applied (generic 0 unless TraceAttack set it); read and reset by TakeDamage, not saved
	int		m_iTfArmorKind;	// P15bv.2: tf_loadout_choice::ArmorKind of the armour worn (None when armorvalue is 0); P15bv.3 reads it
	int		m_tfZombieClass = -1;	// P15ci.2: the tf_zombie_class::ClassId of a zombie (a Zombie match), -1 = none
	tf_teams::Team	m_tfLookTeam;	// P15ci.1: the look (model, spawn points) a player chose in a Zombie match, Rebel or Special Force; Unassigned outside a Zombie match
	tf_teams::Team	m_tfTeam;		// P15c: Rebel / Special Force in bomb defuse (Unassigned in the classic mode); m_szTeamName holds its display name
	tf_bomb_rules::PlantState m_tfPlant;	// P15e: the C4 arming of this player (not saved: bomb defuse is multiplayer only)
	float		m_tfBombZoneUntil;	// P15e: a func_bomb_target touched this player until this time (0.25 s windows, the CS per-frame signal)
	EHANDLE		m_hTfBombSite;		// P15e: that func_bomb_target
	int		m_iTfModelIndex;	// P15c: the model index of this player's own model (terror or sas); 0 = use g_ulModelIndexPlayer
	// P15aq.1: the spawn point (P15aq.3 reads it for the B loadout change), the weapon-used latch (set in P15aq.3, reset at every spawn here) and the loadout the client sent
	Vector m_vecTfSpawnPoint;
	BOOL m_fTfHasSpawnPoint = FALSE;
	BOOL m_fTfWeaponUsed = FALSE;
	tf_loadout_server::PlayerState m_tfLoadout;	// not saved
	float m_flTfLastApply = -1000.0f;	// P15aq.3: the time of the last accepted tf_loadout_apply (not saved)
	float m_flTfNextStatus = 0.0f;		// P15aq.3: the next time the loadout verdict is checked for the status push (not saved)
	int m_iTfVerdictSent = -1;		// P15aq.3: the last verdict sent in TFLoadout (-1 = none yet; not saved)
	int m_iTfKillerIndex = 0;	// P15ca.15: the player index of the killer of the last death (0 = the world, an NPC, himself; not saved)
	float m_flTfDiedAt = 0.0f;	// P15bm.1: gpGlobals->time of the last death (CBasePlayer::Killed); the body hides this long after it in team deathmatch / free-for-all (not saved)
	float m_flTfSpawnTime = -1000.0f;	// P15aq.3: gpGlobals->time of the last spawn (not saved); the "weapon-used" log shows the seconds since
	int m_iTfSpawnPressed = 0;		// P15aq.3: the buttons "newly pressed" in the frame of the last spawn (the press that respawned the player is no weapon action; not saved)
	tf_kill_mark::PlayerState m_tfKillMark;	// P15ca.6: the kill streak, the last kill time and who killed him last (not saved)

	virtual void Spawn( void );
	void Pain( void );

//	virtual void Think( void );
	virtual void Jump( void );
	virtual void Duck( void );
	virtual void PreThink( void );
	virtual void SetObjectCollisionBox( void );	// P15ct.9: widened for the length of a shot scope (limbs drawn outside the hull box)
	virtual void PostThink( void );
	virtual Vector GetGunPosition( void );
	virtual int TakeHealth( float flHealth, int bitsDamageType );
	virtual void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType);
	virtual int TakeDamage( entvars_t* pevInflictor, entvars_t* pevAttacker, float flDamage, int bitsDamageType);
	int ArmourCap( void ) const override;	// P15ba.3: 200 for the VIP, 100 for everyone else
	virtual void	Killed( entvars_t *pevAttacker, int iGib );
	virtual Vector BodyTarget( const Vector &posSrc ) { return Center( ) + pev->view_ofs * RANDOM_FLOAT( 0.5, 1.1 ); };		// position to shoot at
	virtual void StartSneaking( void ) { m_tSneaking = gpGlobals->time - 1; }
	virtual void StopSneaking( void ) { m_tSneaking = gpGlobals->time + 30; }
	virtual BOOL IsSneaking( void ) { return m_tSneaking <= gpGlobals->time; }
	virtual BOOL IsAlive( void ) { return (pev->deadflag == DEAD_NO) && pev->health > 0; }
	virtual BOOL ShouldFadeOnDeath( void ) { return FALSE; }
	virtual BOOL IsPlayer( void ) { return TRUE; }		// Spectators should return FALSE for this, they aren't "players" as far as game logic is concerned

	virtual BOOL IsNetClient( void ) { return TRUE; }		// Bots should return FALSE for this, they can't receive NET messages
															// Spectators should return TRUE for this
	virtual const char *TeamID( void );

	virtual int Restore( CRestore &restore );

	void RenewItems(void);
	void PackDeadPlayerItems( void );
	// P15cw.4: the GR_PLR_DROP_GUN_TF drop (primary, secondary, equipment; each its own box with its rounds and his reserve of its type); returns the boxes dropped;
	// leaves every other item with him (the death drop and the Classic zombie conversion share it)
	int TF_DropLoadoutWeapons( const char *why );
	void RemoveAllItems( BOOL removeCycler = TRUE );
	BOOL SwitchWeapon( CBasePlayerItem *pWeapon );

	// JOHN:  sends custom messages if player HUD data has changed  (eg health, ammo)
	virtual void UpdateClientData( void );
	void SendInitHUD( bool fireMapTargets );	// P15bi.2: the HUD start of UpdateClientData (m_fInitHUD pending); fireMapTargets false = no game_playerjoin / game_playerspawn (the intermission)
	int		m_iTfServerSwitch = 0;	// P15ca.2: > 0 while the server deploys a weapon the client did not ask for (CTfServerSwitchScope; not saved)
	bool		m_fTfInSpawn = false;	// P15ca.2: true during CBasePlayer::Spawn (SwitchWeapon opens no scope then; not saved)
	bool		TF_AnimToOwner() const { return m_iTfServerSwitch > 0; }
	bool		m_bTfIntermissionHeld;	// P15bi.2: spawned while the match was over: held until the map change (not saved)
	Vector		m_vecTfHoldOrigin;		// P15bi.2: where a held player was put
	
	DECLARE_DATADESC();

	// Player is moved across the transition by other means
	virtual int	ObjectCaps( void ) { return CBaseMonster :: ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void	Precache( void );
	BOOL		IsOnLadder( void );
	
	void UpdatePlayerSound ( void );
	void UpdatePlayerTimers();
	void UpdateWeaponTimers();
	void DeathSound ( void );

	void TransferReset( void );
	void UpdateKeyCatchers( void );

	int Classify ( void );
	void SetAnimation( PLAYER_ANIM playerAnim );
	const char *CurrentAnimExtension();		// P12z: the animation set of the active weapon (ak47, or rifle while scoped)
	void SetWeaponAnimType( const char *szExtention );
	char m_szAnimExtention[32];
	char m_szLastAnimExt[32];			// P12z: last value CurrentAnimExtension() returned (log only, not saved)

	// custom player functions
	virtual void ImpulseCommands( void );
	void CheatImpulseCommands( int iImpulse );

	void StartDeathCam( void );
	void StartObserver( Vector vecPosition, Vector vecViewAngle );

	void AddPoints( int score, BOOL bAllowNegativeScore );
	void AddPointsToTeam( int score, BOOL bAllowNegativeScore );
	BOOL AddPlayerItem( CBasePlayerItem *pItem );
	BOOL RemovePlayerItem( CBasePlayerItem *pItem );
	void DropPlayerItem ( char *pszItemName, bool withReserve = false );	// P15t: withReserve = the held-key drop (the whole reserve of the ammo type goes in the box)
	// P15k: what an empty weapon of this player does by itself. A player: nothing (stays in hand, reloaded by hand). A bot (a fake client,
	// or a CBasePlayer subclass overriding this): the automatic switch and reload. The one hook future bots use.
	virtual tf_empty_weapon::Policy EmptyWeaponPolicy( void ) const;
#ifdef TF_DEV_TESTS
	int m_iTfDevEmptyOwner;		// P15k test build: -1 automatic, 0 player, 1 bot (tf_test_emptyweapon owner); not saved, not networked
	int m_iTfDevForceButtons;	// P15k test build: buttons held by tf_test_emptyweapon press until m_flTfDevForceUntil (a second client of a listen server has no keyboard here)
	float m_flTfDevForceUntil;
#endif
	bool TF_DropItem( CBasePlayerItem *pItem, bool withReserve = false );		// P11j: drop one specific item exactly as the G key does; false if a rule refused
	float m_flTfReloadPoseEnd;		// P13g: the third-person reload pose is held until this time (0 = none); not saved
	float m_flTfReloadPoseStart, m_flTfReloadSeqSeconds;
	int m_iTfReloadWeapon;
#ifdef TF_DEV_TESTS
	float m_flTfSpeedLogAt = 0.0f;	// real speeds (test build): the next TFSPEEDLOG line (tf_dev_speed_log)
#endif
	tf_player_anim::Gait m_tfLastGait;	// P13i: the gait of the previous SetAnimation (walk / run hysteresis); Idle (0) after a spawn; not saved
	float m_flTfSnapUntil;		// P13h: EF_NOINTERP is kept on until this time (a clients snapshot rate is below the server frame rate, a one-frame flag is missed)
	void TF_NetSnapFrame( void );
	bool m_fTfWasDucking;		// P13h: the previous frame's FL_DUCKING (hull change -> one frame of EF_NOINTERP); not saved
	bool m_fTfReloadDucking;	// P13h: the stance of the reload sequence now playing; not saved
	void TF_StartReloadPose( float duration, int weaponId );
	void TF_RetimeReloadPose( float remaining );
	void TF_EndReloadPose( const char *why );
	int TF_WeaponPoseBits( void );	// P15p B: tf_weapon_pose bits (hand weapon empty, back weapon empty), sent in playerclass
	int TF_BackWeaponId( void );		// P13e: the Primary-slot weapon id shown on this player's back (0 = none), see game_shared/weapons/tf_back_weapon.h
	int TF_AttachPacked( void );		// P15db.4: tf_attach_net::PackPlayer( the Scope item of the gun in hand, the Scope item of the gun shown on the back ); 0 = none
	tf_weapon_attach::ItemId TF_HandScopeItem( void );	// P15db.4: the Scope item of the gun in hand (None when none)
	int TF_BackWeaponModelIndex( int backId );	// P13m: the server precache index of the carried Primary-slot weapon's p_ model (0 = none or not precached)
	int m_iTfBackModelLogged;	// P13m: the last model index logged by TFBACK (not saved)
	int m_iTfNetWeaponModelLogged;	// P13n: the last pev->weaponmodel string logged by TFNET server (not saved)
	int m_iTfNetViewModelLogged;	// P13n: the last viewmodel index logged by TFNET server (not saved)
	int m_iTfBackWeaponLogged;		// P13e: the last id logged by TFBACK (not saved)
	int TF_CountItemsInSlot( int iSlot, CBasePlayerItem **ppOut, int iMaxOut, CBasePlayerItem *pExclude = NULL );	// P11j: items in a HUD slot
	void TF_UpdateCarrierBody( void );	// P15d D4: pev->body 1 (the backpack part: the C4 pack) while a C4 is carried and not in hand, else 0
	void TF_ApplyFlash( float afterimage, float tinnitus, float effectTime, const Vector &blast );	// P15ag: sends TFFlash to this player and starts the muffle
	bool TF_GiveWeapon( const tf_weapon_registry::WeaponEntry &entry );	// P11j: the TF give path; false (with a console message) if refused
	bool TF_GiveNewItem( const char *classname, bool armouryMode = false, int grenadeCount = 0 );	// P12e: GiveNamedItem that reports whether anything was taken (weapon or reserve); a refused leftover is removed
	// P11d: packs one weapon (and optionally the reserve ammo of its type) into its own weaponbox, shared by G and the death drop
	// P15t: withReserve packs the reserve of the weapon's ammo type (reserveOverride >= 0: that many, the death-drop split) and takes it from the player
	class CWeaponBox *TF_DropWeaponInBox( CBasePlayerItem *pItem, const Vector &origin, const Vector &velocity, bool withReserve = false, int reserveOverride = -1 );
	// P15t: the drop key (+tfdrop / -tfdrop): a tap drops the weapon in hand without the reserve on release, a hold of tf_loadout::kDropReserveHoldSeconds drops it with the reserve
	tf_loadout::DropKey m_tfDropKey;
	int m_iTfDropKeyWeapon;				// the weapon id in hand when the key went down; a different weapon in hand cancels the hold; not saved
	void TF_DropKeyDown( void );
	void TF_DropKeyUp( void );
	void TF_DropKeyThink( void );
	void TF_DropKeyCancel( const char *why );
	BOOL HasPlayerItem( CBasePlayerItem *pCheckItem );
	BOOL HasNamedPlayerItem( const char *pszItemName );
	BOOL HasWeapons( void );// do I have ANY weapons?
	void SelectPrevItem( int iItem );
	void SelectNextItem( int iItem );
	void SelectLastItem(void);
	void SelectItem(const char *pstr, tf_weapon_switch::How how = tf_weapon_switch::How::Holster);	// P15p: Holster = a player's own switch (plays the holster first); Instant = a system selection (give, loadout, tests)
	void ItemPreFrame( void );
	void ItemPostFrame( void );
	void GiveNamedItem( const char *szName );
	void EnableControl(BOOL fControl);
	void HideWeapons( BOOL fHideWeapons );
	void SnapEyeAngles( const Vector &viewAngles );

	int  GiveAmmo( int iAmount, char *szName, int iMax );
	void SendAmmoUpdate(void);

	void WaterMove( void );
	void PlayerDeathThink( void );
	void PlayerUse( void );

	void CheckGeiger();
	void UpdateGeigerCounter( void );
	void CheckTimeBasedDamage( void );

	BOOL FBecomeProne ( void );
	void BarnacleVictimBitten ( entvars_t *pevBarnacle );
	void BarnacleVictimReleased ( void );
	static int GetAmmoIndex(const char *psz);
	int AmmoInventory( int iAmmoIndex );
	int Illumination( void );

	void ResetAutoaim( void );
	Vector AutoaimDeflection( Vector &vecSrc, float flDist, float flDelta  );

	void ForceClientDllUpdate( void );  // Forces all client .dll specific data to be resent to client.

	void DeathMessage( entvars_t *pevKiller );
          void SendStartMessages( void );
 
	void SetCustomDecalFrames( int nFrames );
	int GetCustomDecalFrames( void );

	bool IsOnRope() const { return ( m_afPhysicsFlags & PFLAG_ONROPE ) != 0; }

	void SetOnRopeState( bool bOnRope )
	{
		if( bOnRope )
			m_afPhysicsFlags |= PFLAG_ONROPE;
		else
			m_afPhysicsFlags &= ~PFLAG_ONROPE;
	}

	CRope* GetRope() { return m_pRope; }

	void SetRope( CRope* pRope )
	{
		m_pRope = pRope;
	}

	void SetIsClimbing( const bool bIsClimbing )
	{
		m_bIsClimbing = bIsClimbing;
	}

	void CheckCompatibility( void );
	bool CanEnterVehicle( CBaseEntity *pVehicle );
	bool EnterVehicle( CBaseEntity *pVehicle );
	void LeaveVehicle( const Vector &vecExitPoint, const Vector &vecExitAngles );

	void UpdateHoldableItem( void );
	void PickHoldableItem( CBaseEntity *pObject );
	void DropHoldableItem( void );

	float m_flNextChatTime;	// P15co.1: the single-player (stock Host_Say) path only; multiplayer uses m_tfChatFlood
	tf_chat::FloodGate m_tfChatFlood;	// P15co.1: at most 10 chat lines in 5 s (reset in ClientPutInServer)
	int m_iStartMessage;	
	int	m_iSndRoomtype;	// last roomtype set by sound entity
 
	float	m_flHoldableItemDistance;
	Vector	m_vecHoldableItemPosition;
	Vector4D m_quatHoldableRelative; // camera-to-object relative rotation at pickup
	CRope*	m_pRope;

	float	m_flLastClimbTime;
	bool	m_bIsClimbing;

	// rain variables
	int	m_iRainDripsPerSecond;
	float	m_flRainWindX;
	float	m_flRainWindY;
	float	m_flRainRandX;
	float	m_flRainRandY;

	int	m_iRainIdealDripsPerSecond;
	float	m_flRainIdealWindX;
	float	m_flRainIdealWindY;
	float	m_flRainIdealRandX;
	float	m_flRainIdealRandY;

	float	m_flRainEndFade;		// 0 means off
	float	m_flRainNextFadeUpdate;

	bool	m_bRainNeedsUpdate;		// don't save\restore this
};


extern BOOL gInitHUD;

// P11c: gives the default Tactical Force loadout (tf_loadout.h) to a spawning player
void TF_GiveDefaultLoadout( CBasePlayer *pPlayer );

#endif // PLAYER_H

