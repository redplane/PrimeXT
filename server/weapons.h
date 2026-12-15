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
#ifndef WEAPONS_H
#define WEAPONS_H

#include "cbase.h"
#include "effects.h"
#include "item_info.h"
#include "weapon_context.h"
#include "weapons/tf_gun_weapon.h"
#include <memory>
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_item_push.h"

extern tf_back_weapon::ModelIndexCache g_tfBackModelIndex;	// P13m: ( weapon id -> the server precache index of its p_ model ), reset by W_Precache

class CBasePlayer;


// constant items
#define ITEM_HEALTHKIT		1
#define ITEM_ANTIDOTE		2
#define ITEM_SECURITY		3
#define ITEM_BATTERY		4

#define WEAPON_NONE				0

#define MAX_NORMAL_BATTERY	100

// the default amount of ammo that comes with each gun when it spawns
#define MP5_M203_DEFAULT_GIVE		0

// The amount of ammo given to a player by an ammo item.
#define AMMO_URANIUMBOX_GIVE	20
#define AMMO_CHAINBOX_GIVE		200
#define AMMO_M203BOX_GIVE		2
#define AMMO_BUCKSHOTBOX_GIVE	12
#define AMMO_RPGCLIP_GIVE		1
#define AMMO_URANIUMBOX_GIVE	20
#define AMMO_SNARKBOX_GIVE		5

#define WEAPON_IS_ONTARGET 0x40

// Items that the player has in their inventory that they can use
class CBasePlayerItem : public CBaseAnimating
{
	DECLARE_CLASS( CBasePlayerItem, CBaseAnimating );
public:
	int TF_OcclusionClass( void ) override { return TF_OCCLUSION_ITEM; }	// P13q: a weapon, ammo or item lying in the world is culled by line of sight
	virtual void SetObjectCollisionBox( void );

	DECLARE_DATADESC();

	virtual int AddToPlayer( CBasePlayer *pPlayer );	// return TRUE if the item you want the item added to the player inventory
	virtual int AddDuplicate( CBasePlayerItem *pItem ) { return FALSE; }	// return TRUE if you want your duplicate removed from world
	void DestroyItem( void );
	void DefaultTouch( CBaseEntity *pOther );	// default weapon touch
	void FallThink ( void );// when an item is first spawned, this think is run to determine when the object has hit the ground.
	void Materialize( void );// make a weapon visible and tangible
	void AttemptToMaterialize( void );  // the weapon desires to become visible and tangible, if the game rules allow for it
	CBaseEntity* Respawn ( void );// copy a weapon
	void FallInit( void );
	void CheckRespawn( void );
	virtual int GetItemInfo(ItemInfo *p) const { return 0; };	// returns 0 if struct not filled out
	virtual BOOL CanDeploy( void ) { return TRUE; };
	virtual BOOL Deploy( ) { return TRUE; };		// returns is deploy was successful
		 
	virtual BOOL CanHolster( void ) { return TRUE; };		// can this weapon be put away right now?
	virtual void Holster( void );
	virtual void UpdateItemInfo( void ) { return; };

	virtual void ItemPreFrame( void ) { return; }		// called each frame by the player PreThink
	virtual void ItemPostFrame( void ) { return; }		// called each frame by the player PostThink

	virtual void Drop( void );
	virtual void Kill( void );
	virtual void AttachToPlayer ( CBasePlayer *pPlayer );

	virtual int PrimaryAmmoIndex() { return -1; };
	virtual int SecondaryAmmoIndex() { return -1; };

	virtual int UpdateClientData( CBasePlayer *pPlayer ) { return 0; }

	virtual CBasePlayerItem *GetWeaponPtr( void ) { return NULL; };
	virtual const char *PlayerWeaponModel() const { return nullptr; }	// P13m: the p_ model this item shows in the hand and on the back (nullptr = none)

	CBasePlayer	*m_pPlayer;
	CBasePlayerItem	*m_pNext;

	virtual int	iItemSlot() = 0;
	virtual int	iItemPosition() = 0;
	virtual const char *pszAmmo1() = 0;
	virtual int	iMaxAmmo1() = 0;
	virtual const char *pszAmmo2() = 0;
	virtual int	iMaxAmmo2() = 0;
	virtual const char *pszName() = 0;
	virtual int	iMaxClip() = 0;
	virtual int	iWeight() = 0;
	virtual int	iFlags() = 0;
	virtual int	iWeaponID() = 0;

	// P11d: the world (w_) model, saved when the item spawns because it is cleared while carried. Used for the weaponbox
	string_t m_iszWorldModel;
	// P13p: the p_ model IS the world model (a weapon ships a v_ and a p_ model only); an item without a p_ model keeps the saved one
	virtual const char *GetWorldModel( void ) { const char *p = PlayerWeaponModel(); return ( p && *p ) ? p : STRING( m_iszWorldModel ); }
	// P13p: the weapon id tag in pev->iuser2 of an item lying in the world, so the client can place its p_ model on the floor (0 = none)
	void TF_SetGroundTag( bool on );
	// P15p phase B: the p_ model pose of an item lying in the world (idle_empty when the weapon is empty): the sequence for pev->sequence of the entity that shows it
	virtual bool TF_AnimEmpty( void ) { return false; }
	int TF_GroundPoseSequence( void );
	void TF_SetGroundPose( void );	// sets this item's own pev->sequence (a spawned weapon)
	// P15d: this item is the C4 (a bomb for the team visibility rule of P15e / P15i). weapon_c4 overrides it.
	virtual bool TF_IsBomb( void ) const { return false; }
	// P15as: what this item says about being dropped, beyond its slot's rule: a tf_loadout::DropOverride value (0 = the slot rule decides; a melee weapon says Droppable / NotDroppable)
	virtual int TF_DropOverride( void ) const { return 0; }
};

// inventory items that 
class CBasePlayerWeapon : public CBasePlayerItem
{
	DECLARE_CLASS( CBasePlayerWeapon, CBasePlayerItem );
public:
	DECLARE_DATADESC();

	CBasePlayerWeapon();
	~CBasePlayerWeapon();

	// generic weapon versions of CBasePlayerItem calls
	virtual int AddToPlayer( CBasePlayer *pPlayer ) override; 
	virtual int AddDuplicate( CBasePlayerItem *pItem ) override;
	
	int UpdateClientData( CBasePlayer *pPlayer ) override;	// sends hud info to client dll, if things have changed
	virtual void ItemPostFrame() override;	// called each frame by the player PostThink
	void TF_EnsureRateOfFire( const char *why );	// P15x: NeedsPick -> picks this instance's RPM once (server only); on why == "give" with an RPM already picked logs TFROF keep

	int	PrimaryAmmoIndex() override { return m_pWeaponContext->PrimaryAmmoIndex(); }; // forward to weapon logic

	// P11f: read-only; the value lives in the shared context so client prediction reads the same one
	int TF_DropOverride( void ) const override { return m_pWeaponContext ? (int)m_pWeaponContext->DropOverride() : 0; }	// P15as
	bool TF_AnimEmpty( void ) override { return m_pWeaponContext && ( m_pWeaponContext->IsPinOutPose() || ( m_pWeaponContext->m_iDefaultAmmo <= 0 && m_pWeaponContext->IsAnimEmpty())); }	// P15ac: a grenade with the pin out shows the "empty" pose = idle_armed	// P15p B: the p_ pose follows the real clip; a new weapon of the world (m_iDefaultAmmo > 0, its clip is filled when picked up) is a loaded one
	bool EjectsShells() const { return m_pWeaponContext && m_pWeaponContext->EjectsShells(); }	// P11h: read-only, fixed per weapon
	bool CanChamberRound() const { return m_pWeaponContext && m_pWeaponContext->CanChamberRound(); }
	int	SecondaryAmmoIndex() override { return m_pWeaponContext->SecondaryAmmoIndex(); }; // forward to weapon logic

	virtual int GetItemInfo(ItemInfo *p) const override { return m_pWeaponContext->GetItemInfo(p); };	// returns 0 if struct not filled out
	virtual BOOL CanDeploy( void ) override { return m_pWeaponContext->CanDeploy(); };
	virtual BOOL Deploy() override { return m_pWeaponContext->Deploy(); };					// returns is deploy was successful	 
	virtual BOOL CanHolster( void ) override { return m_pWeaponContext->CanHolster(); };	// can this weapon be put away right nxow?
	virtual void Holster(void) override { m_pWeaponContext->Holster(); };

	void UpdateItemInfo( void ) override {};	// updates HUD state
	CBasePlayerItem *GetWeaponPtr( void ) override { return (CBasePlayerItem *)this; };
	void RetireWeapon( void );

	int iItemSlot() override		{ return m_pWeaponContext->iItemSlot(); }
	int	iItemPosition() override	{ return m_pWeaponContext->iItemPosition(); }
	const char *pszAmmo1() override	{ return m_pWeaponContext->pszAmmo1(); }
	int iMaxAmmo1() override		{ return m_pWeaponContext->iMaxAmmo1(); }
	const char *pszAmmo2() override	{ return m_pWeaponContext->pszAmmo2(); }
	int	iMaxAmmo2() override		{ return m_pWeaponContext->iMaxAmmo2(); }
	const char *pszName() override	{ return m_pWeaponContext->pszName(); }
	int	iMaxClip() override			{ return m_pWeaponContext->iMaxClip(); }
	int	iWeight() override			{ return m_pWeaponContext->iWeight(); }
	int	iFlags() override			{ return m_pWeaponContext->iFlags(); }
	int iWeaponID() override		{ return m_pWeaponContext->m_iId; }
	const char *PlayerWeaponModel() const override { return m_pWeaponContext ? m_pWeaponContext->PlayerWeaponModel() : nullptr; }	// P13m

	std::unique_ptr<CBaseWeaponContext> m_pWeaponContext;

protected:
	int ExtractAmmo( CBasePlayerWeapon *pWeapon );		// Return TRUE if you can add ammo to yourself when picked up
	int ExtractClipAmmo( CBasePlayerWeapon *pWeapon );		// Return TRUE if you can add ammo to yourself when picked up

	int AddWeapon( void ) { ExtractAmmo( this ); return TRUE; };	// Return TRUE if you want to add yourself to the player

	// generic "shared" ammo handlers
	BOOL AddPrimaryAmmo( int iCount, char *szName, int iMaxClip, int iMaxCarry );
	BOOL AddSecondaryAmmo( int iCount, char *szName, int iMaxCarry );
	void PrintState( void );
};

class CBasePlayerAmmo : public CBaseEntity
{
	DECLARE_CLASS( CBasePlayerAmmo, CBaseEntity );
public:
	int TF_OcclusionClass( void ) override { return TF_OCCLUSION_ITEM; }	// P13q: a weapon, ammo or item lying in the world is culled by line of sight
	virtual void Spawn( void );
	void DefaultTouch( CBaseEntity *pOther ); // default weapon touch
	virtual BOOL AddAmmo( CBaseEntity *pOther ) { return TRUE; };

	CBaseEntity* Respawn( void );
	void Materialize( void );

	DECLARE_DATADESC();
};

extern DLL_GLOBAL	short	g_sModelIndexLaser;// holds the index for the laser beam
extern DLL_GLOBAL	const char *g_pModelNameLaser;

extern DLL_GLOBAL	short	g_sModelIndexLaserDot;// holds the index for the laser beam dot
extern DLL_GLOBAL	short	g_sModelIndexFireball;// holds the index for the fireball
extern DLL_GLOBAL	short	g_sModelIndexSmoke;// holds the index for the smoke cloud
extern DLL_GLOBAL	short	g_sModelIndexWExplosion;// holds the index for the underwater explosion
extern DLL_GLOBAL	short	g_sModelIndexBubbles;// holds the index for the bubbles model
extern DLL_GLOBAL	short	g_sModelIndexBloodDrop;// holds the sprite index for blood drops
extern DLL_GLOBAL	short	g_sModelIndexBloodSpray;// holds the sprite index for blood spray (bigger)

extern void ClearMultiDamage(void);
extern void ApplyMultiDamage(entvars_t* pevInflictor, entvars_t* pevAttacker );
extern void AddMultiDamage( entvars_t *pevInflictor, CBaseEntity *pEntity, float flDamage, int bitsDamageType);

extern void DecalGunshot( TraceResult *pTrace, int iBulletType, const vec3_t &origin, const vec3_t &vecEnd );
extern void SpawnBlood(Vector vecSpot, int bloodColor, float flDamage);
extern const char* DamageDecal( CBaseEntity *pEntity, int bitsDamageType );
extern void RadiusDamage( Vector vecSrc, entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, float flRadius, int iClassIgnore, int bitsDamageType );

typedef struct 
{
	CBaseEntity		*pEntity;
	float			amount;
	int			type;
} MULTIDAMAGE;

extern MULTIDAMAGE gMultiDamage;


#define LOUD_GUN_VOLUME		1000
#define NORMAL_GUN_VOLUME		600
#define QUIET_GUN_VOLUME		200

#define BRIGHT_GUN_FLASH		512
#define NORMAL_GUN_FLASH		256
#define DIM_GUN_FLASH		128

#define BIG_EXPLOSION_VOLUME	2048
#define NORMAL_EXPLOSION_VOLUME	1024
#define SMALL_EXPLOSION_VOLUME	512

#define WEAPON_ACTIVITY_VOLUME	64

//=========================================================
// CWeaponBox - a single entity that can store weapons
// and ammo. 
//=========================================================
class CWeaponBox : public CBaseEntity
{
	DECLARE_CLASS( CWeaponBox, CBaseEntity );

	void Precache( void );
	void Spawn( void );
	void Touch( CBaseEntity *pOther );
	void KeyValue( KeyValueData *pkvd );
	BOOL IsEmpty( void );
	int  GiveAmmo( int iCount, char *szName, int iMax, int *pIndex = NULL );
	void SetObjectCollisionBox( void );

public:
	void Kill ( void );
	void TF_ExpireThink( void );	// P15bd.1: the stay time ran out: log reason=expired, then Kill()
	void TF_RemoveNow( void );	// P15bd.1: UTIL_Remove every item still linked in the box, then the box (cap and low-edict backstop)
	int  TF_PackedItemCount( void ) const;	// P15bd.1: items still linked in m_rgpPlayerItems
	float m_flTFDropTime = 0.0f;	// P15bd.1: gpGlobals->time of the drop (tf_dropped_server::OnDropped)
	int   m_iTFDropSeq = 0;	// P15bd.1: drop sequence, higher = newer
	bool  m_bTFDropped = false;	// P15bd.1: a dropped item (counts toward the cap of 128)

	DECLARE_DATADESC();

	BOOL HasWeapon( CBasePlayerItem *pCheckItem );
	BOOL HasAnyWeapon( void );	// P11d: is any weapon packed in this box?
	bool TF_IsBomb( void ) const;	// P15d: the box holds the C4 (a dropped bomb: the team visibility rule of P15e / P15i reads this)
	int TF_BombKind( void ) override { return TF_IsBomb() ? 1 : 0; }	// P15e: a dropped C4 (3.9)
	BOOL PackWeapon( CBasePlayerItem *pWeapon );
	BOOL PackAmmo( int iszName, int iCount );
	tf_item_push::SlideState *TF_ShotPushState( void ) override { return &m_tfSlide; }	// P13o
	int TF_OcclusionClass( void ) override { return TF_OCCLUSION_ITEM; }	// P13q: a weapon, ammo or item lying in the world is culled by line of sight
	tf_item_push::SlideState m_tfSlide = {};	// not saved
	float m_flDropperNoTakeUntil = 0.0f;	// P14z2: the dropper (pev->owner) may not take this box before this time (0 = no limit)
	bool m_bDropperRefusedLogged = false;	// not saved: log the refusal once per box, Touch runs every frame
	BOOL SetModelOfContents( void );	// P11d: show the first packed weapon's world model. P11l: FALSE (box removed) if no weapon has one
	
	CBasePlayerItem	*m_rgpPlayerItems[MAX_ITEM_TYPES];// one slot for each 

	int m_rgiszAmmo[MAX_AMMO_SLOTS];// ammo names
	int m_rgAmmo[MAX_AMMO_SLOTS];// ammo quantities

	int m_cAmmoTypes;// how many ammo types packed into this box (if packed by a level designer)
};

class CLaserSpot : public CBaseEntity
{
	DECLARE_CLASS( CLaserSpot, CBaseEntity );

	void Spawn( void );
	void Precache( void );

	int ObjectCaps( void ) { return FCAP_DONT_SAVE; }

public:
	void Suspend( float flSuspendTime );
	void Revive( void );

	DECLARE_DATADESC();
	
	static CLaserSpot *CreateSpot( void );
};

// P14c: pack one weapon into its own weaponbox (the body of CBasePlayer::TF_DropWeaponInBox, shared with the NPC death drop). The box shows the
// weapon's p_ model; in multiplayer it expires after tf_weapon_staytime. P15t: reservePacked rounds of the weapon's ammo type go into the box with it (0 = none, the P12m clip-only drop); reserveLeft is only logged. NULL on failure.
CWeaponBox *TF_PackWeaponInBox( CBasePlayerItem *pItem, const Vector &origin, const Vector &angles, const Vector &velocity, edict_t *pOwner, int reservePacked = 0, int reserveLeft = 0 );

#endif // WEAPONS_H
