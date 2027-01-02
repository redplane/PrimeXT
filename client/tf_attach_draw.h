/*
tf_attach_draw.h - Tactical Force P15db.4: the client side of an attachment on a gun (the ACOG; P15de.1 also the 8x: one model pair per optic), see game_shared/weapons/tf_weapon_attach.h
The ACOG model is drawn on the `scope_mount` bone of the gun model wherever an ACOG gun is drawn: the first person view model, a player's hand, his back, the floor, the kill cams and the
spectator views. Every ACOG is a client-only "attachment entity" (a persistent cl_entity_t added every frame like the back weapon, never networked, marked by a tag in curstate.iuser4);
the renderer (gl_studio_draw.cpp, StudioAttachRoot) places it on the parent's mount bone times the gun's fit row (data/weapons/<class>.json "mounts.scope"), lit and faded as the gun.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#include "weapons/tf_weapon_attach.h"

struct cl_entity_s;
struct model_s;

enum TfAttachKind { TF_ATTACH_VIEW = 0, TF_ATTACH_HAND = 1, TF_ATTACH_BACK = 2, TF_ATTACH_FLOOR = 3 };
struct TfAttachInfo
{
	int kind;
	const struct cl_entity_s *parent;	// HAND: the player; BACK: the back weapon entity; FLOOR: the floor item; VIEW: null (the view model entity)
	const struct cl_entity_s *player;	// HAND and BACK: the player the gun belongs to
	int weaponId;				// the gun's id (its fit row); 0 = unknown gun (zero row)
	tf_weapon_attach::ItemId item;		// P15de.1: the optic drawn (its model and its fit row)
};

void TF_Attach_Init( void );			// test build commands and cvars (HUD_Init)
void TF_Attach_VidInit( void );			// the pool and the caches cleared (after R_VidInit, as the back weapon)
void TF_Attach_InvalidateModelHandles( void );	// Mod_PrepareModelInstances: the attachment entities forget their renderer instance handles
void TF_Attach_CreateEntities( void );		// HUD_CreateEntities, AFTER TF_BackWeapon_CreateEntities: the Hand, Back and Floor entities of this frame
void TF_Attach_NoteBack( const struct cl_entity_s *player, const struct cl_entity_s *backEnt, int weaponId );	// TF_BackWeapon_CreateEntities: a back weapon entity was added this frame
void TF_Attach_NoteFloor( const struct cl_entity_s *ent );	// HUD_AddEntity: a floor item that carries an item in its tag (nothing for any other entity)
struct cl_entity_s *TF_Attach_ViewEntity( const struct cl_entity_s *view );	// DrawViewModel: the ACOG entity of the view model this frame, or null (no item, no mount bone, no model)
bool TF_Attach_IsAttachEntity( const struct cl_entity_s *e );
bool TF_Attach_Info( const struct cl_entity_s *e, TfAttachInfo &out );	// false when e is not an attachment entity
int TF_Attach_MountBone( struct model_s *m );	// the index of the scope_mount bone of a studio model, -1 = none (logged once per model)
#ifdef TF_DEV_TESTS
void TF_Attach_Skip( int kind, const char *why );	// test build: tf_dev_attach_debug 1 logs why an attachment entity was not drawn (TFATTACH skip, once per kind and reason per 2 s)
#define TF_ATTACH_SKIP( kind, why ) TF_Attach_Skip( kind, why )
#else
#define TF_ATTACH_SKIP( kind, why ) ( (void)0 )
#endif
void TF_Attach_Fit( const struct cl_entity_s *e, float origin[3], float angles[3], float *scale );	// the fit row of this attachment entity (view or player row of its gun and optic, P15de.1 with its scale; a dev override wins)

namespace tf_attach_client
{
tf_weapon_attach::ItemId ViewItem( void );	// the Scope item of the gun in hand now (task 97 reads it): kill cam replay, in-eye observer, else the predicted weapon
tf_weapon_attach::ItemId ViewItemFor( int weaponId );	// the same for the gun whose v_ model is drawn (weaponId 0 = not a gun that takes an item): a holster animation shows the old gun's ACOG, a deploy the new one's
void NoteServer( int vuser2z );			// HUD_TxferLocalOverrides: clientdata vuser2.z
void NotePredicted( tf_weapon_attach::ItemId item );	// the weapon prediction: the Scope item of the weapon in hand after this command
void NotePredictedWeapon( int weaponId, tf_weapon_attach::ItemId item );	// the weapon prediction: the Scope item of the client copy of every weapon (by id) after this command
int WeaponIdForModel( const struct model_s *m, bool viewModel );	// the id of the gun whose p_ (or v_) model this is, among the guns that take an item; 0 = none
}
