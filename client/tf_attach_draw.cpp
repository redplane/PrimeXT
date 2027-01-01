/*
tf_attach_draw.cpp - Tactical Force P15db.4: see tf_attach_draw.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "utils.h"
#include "const.h"
#include "entity_types.h"
#include "com_model.h"
#include "studio.h"
#include "gl_local.h"
#include "gl_studio.h"
#include "tf_attach_draw.h"
#include "tf_weapon_data.h"
#include "tf_killcam_client.h"
#include "weapons/tf_attach_net.h"
#include "weapons/tf_attach_fit.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_weapon_attach_ids.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_occlusion.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
constexpr int kTag = 0x20000000;	// client-only mark in curstate.iuser4 of an attachment entity (tf_back_weapon::kRenderTag is 0x40000000)
constexpr int kMaxSlot = MAX_PLAYERS;
constexpr int kSlots = kMaxSlot + 1;
constexpr int kFloors = 48;
constexpr int kNotes = 96;

struct Slot
{
	cl_entity_t ent;		// first member: a pointer to the entity is a pointer to the slot
	int kind;
	const cl_entity_t *parent;
	const cl_entity_t *player;
	int weaponId;
};
Slot g_hand[kSlots], g_back[kSlots], g_floor[kFloors], g_view;

struct BackNote { const cl_entity_t *player, *ent; int weaponId; };
BackNote g_backNotes[kSlots];
int g_backNoteCount;
struct FloorNote { const cl_entity_t *ent; int weaponId; tf_weapon_attach::ItemId item; };
FloorNote g_floorNotes[kNotes];
int g_floorNoteCount;

model_t *g_viewModel, *g_playerModel;	// models/weapons/acog/v_acog.mdl, p_acog.mdl (the server's precache list)
double g_nextModelTry;

struct MountEntry { model_t *model; int bone; };
MountEntry g_mounts[48];
int g_mountCount;

struct WeaponIdEntry { model_t *model; bool view; int id; };
WeaponIdEntry g_idCache[64];
int g_idCount;

int g_serverItem;			// clientdata vuser2.z
tf_weapon_attach::ItemId g_predictedItem;
tf_weapon_attach::ItemId g_itemById[64];
double g_predictedTime = -100.0;

#ifdef TF_DEV_TESTS
cvar_t *g_pDevId, *g_pDevRow, *g_pDevOfs, *g_pDevAng, *g_pDevForce, *g_pDevDebug;
#endif

void ClearSlot( Slot &s )
{
	memset( &s, 0, sizeof( s ));
	s.ent.modelhandle = INVALID_HANDLE;
}

void ClearAll( void )
{
	for( int i = 0; i < kSlots; i++ ) { ClearSlot( g_hand[i] ); ClearSlot( g_back[i] ); }
	for( int i = 0; i < kFloors; i++ ) ClearSlot( g_floor[i] );
	ClearSlot( g_view );
	g_backNoteCount = g_floorNoteCount = 0;
	g_viewModel = g_playerModel = nullptr;
	g_nextModelTry = 0.0;
	g_mountCount = 0;
	g_idCount = 0;
}

bool InPool( const cl_entity_t *e, const Slot *arr, int n ) { const Slot *s = (const Slot *)e; return s >= arr && s < arr + n; }

const Slot *SlotOf( const cl_entity_t *e )
{
	if( !e || !( e->curstate.iuser4 & kTag )) return nullptr;
	if( InPool( e, g_hand, kSlots )) return (const Slot *)e;
	if( InPool( e, g_back, kSlots )) return (const Slot *)e;
	if( InPool( e, g_floor, kFloors )) return (const Slot *)e;
	if( e == &g_view.ent ) return &g_view;
	return nullptr;
}

// the acog models of the server's precache list; tried again every 2 s while missing
void EnsureModels( void )
{
	if( g_viewModel && g_playerModel ) return;
	const double now = gEngfuncs.GetClientTime();
	if( now < g_nextModelTry ) return;
	g_nextModelTry = now + 2.0;
	const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( tf_weapon_attach::ItemId::Acog );
	if( !it ) return;
	int idx = 0;
	if( !g_viewModel )
	{
		model_t *m = gEngfuncs.CL_LoadModel( it->viewModel, &idx );
		if( m && idx > 0 && m->type == mod_studio ) g_viewModel = m;
	}
	if( !g_playerModel )
	{
		model_t *m = gEngfuncs.CL_LoadModel( it->playerModel, &idx );
		if( m && idx > 0 && m->type == mod_studio ) g_playerModel = m;
	}
}

// copies the look of the parent: the attachment is lit and faded as its gun (AC7); a camera-only render code hides it
bool CopyLook( cl_entity_t *e, const cl_entity_t *src )
{
	if( src->curstate.renderfx == tf_occlusion::kRenderFxTfCameraOnly ) return false;
	e->curstate.effects = src->curstate.effects & EF_NOSHADOW;
	e->curstate.rendermode = src->curstate.rendermode;
	e->curstate.renderamt = src->curstate.renderamt;
	e->curstate.renderfx = src->curstate.renderfx;
	e->curstate.rendercolor = src->curstate.rendercolor;
	return true;
}

void Prepare( Slot &s, int kind, model_t *mod, const cl_entity_t *parent, const cl_entity_t *player, int weaponId, const cl_entity_t *look )
{
	cl_entity_t *e = &s.ent;
	const int handle = e->modelhandle;
	model_t *oldModel = e->model;
	s.kind = kind;
	s.parent = parent;
	s.player = player;
	s.weaponId = weaponId;
	e->index = 0;
	e->player = false;
	e->model = mod;
	e->modelhandle = ( oldModel == mod ) ? handle : (int)INVALID_HANDLE;
	e->curstate.modelindex = 0;
	e->curstate.sequence = 0;
	e->curstate.frame = 0.0f;
	e->curstate.framerate = 1.0f;
	e->curstate.body = 0;
	e->curstate.skin = 0;
	e->curstate.animtime = 0.0f;
	e->curstate.scale = 0.0f;
	e->curstate.movetype = MOVETYPE_FOLLOW;
	e->curstate.aiment = 1;				// any parent index above 0: the renderer's follow branch asks TF_Attach_Info for the real parent
	e->curstate.iuser4 = kTag;
	e->origin = look->origin;
	e->angles = look->angles;
	e->curstate.origin = look->origin;
	e->curstate.angles = look->angles;
	e->prevstate = e->curstate;
}

#ifdef TF_DEV_TESTS
bool Dev3( const cvar_t *cv, float v[3] )
{
	return cv && cv->string[0] && sscanf( cv->string, "%f %f %f", &v[0], &v[1], &v[2] ) == 3;
}

bool DevRowIsView( void ) { return !g_pDevRow || strcmp( g_pDevRow->string, "player" ) != 0; }

void EffectiveFit( int weaponId, bool view, float o[3], float a[3] )
{
	const tf_attach_fit::Row *r = tf_attach_fit::RowFor( weaponId );
	for( int k = 0; k < 3; k++ )
	{
		o[k] = r ? ( view ? r->viewOrigin[k] : r->playerOrigin[k] ) : 0.0f;
		a[k] = r ? ( view ? r->viewAngles[k] : r->playerAngles[k] ) : 0.0f;
	}
	if( g_pDevId && (int)g_pDevId->value == weaponId && weaponId > 0 && view == DevRowIsView())
	{
		float v[3];
		if( Dev3( g_pDevOfs, v )) for( int k = 0; k < 3; k++ ) o[k] = v[k];
		if( Dev3( g_pDevAng, v )) for( int k = 0; k < 3; k++ ) a[k] = v[k];
	}
}

// tf_dev_attach_fps <frames>: AC11, the average real time per frame over the next <frames> frames (TFATTACH fps ...), to compare a scene with ACOG guns and the same scene with plain guns
int g_fpsFrames, g_fpsLeft;
double g_fpsStart, g_fpsLast, g_fpsWorst;
void FpsCmd_f( void )
{
	g_fpsFrames = g_fpsLeft = gEngfuncs.Cmd_Argc() > 1 ? atoi( gEngfuncs.Cmd_Argv( 1 )) : 600;
	g_fpsStart = g_fpsLast = 0.0;
	g_fpsWorst = 0.0;
}
void FpsTick( void )
{
	if( g_fpsLeft <= 0 ) return;
	const double now = gEngfuncs.GetClientTime();
	if( g_fpsLast > 0.0 )
	{
		if( g_fpsStart == 0.0 ) g_fpsStart = g_fpsLast;
		if( now - g_fpsLast > g_fpsWorst ) g_fpsWorst = now - g_fpsLast;
		if( --g_fpsLeft == 0 )
			gEngfuncs.Con_Printf( "TFATTACH fps frames=%d avg_ms=%.3f worst_ms=%.3f\n", g_fpsFrames, ( now - g_fpsStart ) * 1000.0 / g_fpsFrames, g_fpsWorst * 1000.0 );
	}
	g_fpsLast = now;
}

// tf_dev_attach_print [save]: the effective row of the weapon in tf_dev_attach_id (the row kind in tf_dev_attach_row), as a line; "save" writes it to data/weapons/<class>.json
void PrintCmd_f( void )
{
	const int id = g_pDevId ? (int)g_pDevId->value : 0;
	const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( id );
	if( !w || !tf_weapon_attach::Supports( w->classname, tf_weapon_attach::ItemId::Acog ))
	{
		gEngfuncs.Con_Printf( "tf_dev_attach_print: set tf_dev_attach_id to the id of a gun that takes the ACOG first\n" );
		return;
	}
	const bool view = DevRowIsView();
	float o[3], a[3];
	EffectiveFit( id, view, o, a );
	gEngfuncs.Con_Printf( "TFATTACH fit %s %s origin=[%.1f, %.1f, %.1f] angles=[%.1f, %.1f, %.1f]\n", w->classname, view ? "view" : "player", o[0], o[1], o[2], a[0], a[1], a[2] );
	for( int i = 1; i < gEngfuncs.Cmd_Argc(); i++ )
		if( !strcmp( gEngfuncs.Cmd_Argv( i ), "save" ))
		{
			char path[260];
			if( tf_weapon_data::SaveMountRow( w->classname, view ? "view" : "player", o, a, path, sizeof( path )))
			{
				tf_weapon_data::LoadAllMounts( true, nullptr, 0 );
				gEngfuncs.Con_Printf( "TFDATA saved %s (copy it to content/tactical-force/data/weapons/ to commit)\n", path );
			}
			else
				gEngfuncs.Con_Printf( "TFDATA could not write data/weapons/%s.json\n", w->classname );
		}
}
#endif
}

void TF_Attach_Init( void )
{
#ifdef TF_DEV_TESTS
	g_pDevId = gEngfuncs.pfnRegisterVariable( "tf_dev_attach_id", "0", FCVAR_CLIENTDLL );		// the weapon id whose row is tuned (0 = off)
	g_pDevRow = gEngfuncs.pfnRegisterVariable( "tf_dev_attach_row", "view", FCVAR_CLIENTDLL );	// view or player
	g_pDevOfs = gEngfuncs.pfnRegisterVariable( "tf_dev_attach_ofs", "", FCVAR_CLIENTDLL );		// "x y z" override of the tuned row's origin
	g_pDevAng = gEngfuncs.pfnRegisterVariable( "tf_dev_attach_ang", "", FCVAR_CLIENTDLL );		// "p y r" override of its angles
	g_pDevForce = gEngfuncs.pfnRegisterVariable( "tf_dev_attach_force", "0", FCVAR_CLIENTDLL );	// 1 = the weapon in hand shows the ACOG whatever the server says (a model without the bone logs TFATTACH nobone once)
	g_pDevDebug = gEngfuncs.pfnRegisterVariable( "tf_dev_attach_debug", "0", FCVAR_CLIENTDLL );	// 1 = TFATTACH skip lines: why an attachment entity was not drawn
	gEngfuncs.pfnAddCommand( "tf_dev_attach_print", PrintCmd_f );
	gEngfuncs.pfnAddCommand( "tf_dev_attach_fps", FpsCmd_f );
#endif
	ClearAll();
}

#ifdef TF_DEV_TESTS
void TF_Attach_Skip( int kind, const char *why )
{
	if( !g_pDevDebug || g_pDevDebug->value == 0.0f ) return;
	static struct { int kind; const char *why; double t; } seen[16];
	const double now = gEngfuncs.GetClientTime();
	for( int i = 0; i < 16; i++ )
		if( seen[i].why == why && seen[i].kind == kind )
		{
			if( now - seen[i].t < 2.0 ) return;
			seen[i].t = now;
			gEngfuncs.Con_Printf( "TFATTACH skip kind=%d why=%s\n", kind, why );
			return;
		}
	for( int i = 0; i < 16; i++ )
		if( !seen[i].why ) { seen[i].kind = kind; seen[i].why = why; seen[i].t = now; gEngfuncs.Con_Printf( "TFATTACH skip kind=%d why=%s\n", kind, why ); return; }
}
#endif

void TF_Attach_VidInit( void )
{
	ClearAll();
	g_serverItem = 0;
	g_predictedTime = -100.0;
}

void TF_Attach_InvalidateModelHandles( void )
{
	for( int i = 0; i < kSlots; i++ ) { g_hand[i].ent.modelhandle = INVALID_HANDLE; g_back[i].ent.modelhandle = INVALID_HANDLE; }
	for( int i = 0; i < kFloors; i++ ) g_floor[i].ent.modelhandle = INVALID_HANDLE;
	g_view.ent.modelhandle = INVALID_HANDLE;
}

bool TF_Attach_IsAttachEntity( const cl_entity_t *e ) { return SlotOf( e ) != nullptr; }

bool TF_Attach_Info( const cl_entity_t *e, TfAttachInfo &out )
{
	const Slot *s = SlotOf( e );
	if( !s ) return false;
	out.kind = s->kind;
	out.parent = s->parent;
	out.player = s->player;
	out.weaponId = s->weaponId;
	return true;
}

int TF_Attach_MountBone( model_t *m )
{
	if( !m || m->type != mod_studio ) return -1;
	for( int i = 0; i < g_mountCount; i++ )
		if( g_mounts[i].model == m ) return g_mounts[i].bone;
	int bone = -1;
	const studiohdr_t *hdr = (const studiohdr_t *)IEngineStudio.Mod_Extradata( m );
	if( !hdr ) return -1;	// not loaded yet: ask again
	const tf_weapon_attach::Item *it = tf_weapon_attach::FindItem( tf_weapon_attach::ItemId::Acog );
	const char *want = it && it->mountBone ? it->mountBone : "scope_mount";
	const mstudiobone_t *bones = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	for( int i = 0; i < hdr->numbones; i++ )
		if( !Q_stricmp( bones[i].name, want )) { bone = i; break; }
	if( bone < 0 )
		ALERT( at_console, "TFATTACH nobone model=%s\n", m->name );
	if( g_mountCount < (int)( sizeof( g_mounts ) / sizeof( g_mounts[0] )))
	{
		g_mounts[g_mountCount].model = m;
		g_mounts[g_mountCount].bone = bone;
		g_mountCount++;
	}
	return bone;
}

void TF_Attach_Fit( const cl_entity_t *e, float origin[3], float angles[3] )
{
	const Slot *s = SlotOf( e );
	for( int k = 0; k < 3; k++ ) { origin[k] = 0.0f; angles[k] = 0.0f; }
	if( !s ) return;
	const bool view = s->kind == TF_ATTACH_VIEW;
#ifdef TF_DEV_TESTS
	EffectiveFit( s->weaponId, view, origin, angles );
#else
	const tf_attach_fit::Row *r = tf_attach_fit::RowFor( s->weaponId );
	if( !r ) return;
	for( int k = 0; k < 3; k++ )
	{
		origin[k] = view ? r->viewOrigin[k] : r->playerOrigin[k];
		angles[k] = view ? r->viewAngles[k] : r->playerAngles[k];
	}
#endif
}

namespace tf_attach_client
{
int WeaponIdForModel( const model_t *m, bool viewModel )
{
	if( !m ) return 0;
	for( int i = 0; i < g_idCount; i++ )
		if( g_idCache[i].model == m && g_idCache[i].view == viewModel ) return g_idCache[i].id;
	int ids[32];
	const int n = tf_weapon_attach::ScopeItemWeaponIds( ids, 32 );
	int found = 0;
	for( int k = 0; k < n && !found; k++ )
	{
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( ids[k] );
		if( !w || !w->playerModel ) continue;
		char path[128];
		Q_strncpy( path, w->playerModel, sizeof( path ));
		if( viewModel )
		{
			char *slash = strrchr( path, '/' );
			if( !slash || slash[1] != 'p' || slash[2] != '_' ) continue;
			slash[1] = 'v';
		}
		if( !Q_stricmp( path, m->name )) found = ids[k];
	}
	if( g_idCount < (int)( sizeof( g_idCache ) / sizeof( g_idCache[0] )))
	{
		g_idCache[g_idCount].model = (model_t *)m;
		g_idCache[g_idCount].view = viewModel;
		g_idCache[g_idCount].id = found;
		g_idCount++;
	}
	return found;
}

void NoteServer( int vuser2z ) { g_serverItem = vuser2z; }

void NotePredicted( tf_weapon_attach::ItemId item )
{
	g_predictedItem = item;
	g_predictedTime = gEngfuncs.GetClientTime();
}

void NotePredictedWeapon( int weaponId, tf_weapon_attach::ItemId item )
{
	if( weaponId >= 0 && weaponId < 64 ) g_itemById[weaponId] = item;
}

tf_weapon_attach::ItemId ViewItemFor( int weaponId )
{
#ifdef TF_DEV_TESTS
	if( g_pDevForce && g_pDevForce->value != 0.0f )
		return tf_weapon_attach::ItemId::Acog;
#endif
	int killcamItem = 0;
	if( tf_killcam_client::Active())
		return tf_killcam_client::KillerAttach( killcamItem ) ? tf_attach_net::FromWeaponData( (float)killcamItem ) : tf_weapon_attach::ItemId::None;
	if( gHUD.m_iObserverMode )
		return tf_attach_net::FromWeaponData( (float)g_serverItem );
	if( gEngfuncs.GetClientTime() - g_predictedTime < 0.25 && weaponId >= 0 && weaponId < 64 )
		return g_itemById[weaponId];	// the client copy of the gun whose v_ model is drawn: its own item, whatever the prediction holds in the hand
	return tf_attach_net::FromWeaponData( (float)g_serverItem );
}

tf_weapon_attach::ItemId ViewItem( void )
{
#ifdef TF_DEV_TESTS
	if( g_pDevForce && g_pDevForce->value != 0.0f )
		return tf_weapon_attach::ItemId::Acog;
#endif
	int killcamItem = 0;
	if( tf_killcam_client::Active())
		return tf_killcam_client::KillerAttach( killcamItem ) ? tf_attach_net::FromWeaponData( (float)killcamItem ) : tf_weapon_attach::ItemId::None;
	if( gHUD.m_iObserverMode )
		return tf_attach_net::FromWeaponData( (float)g_serverItem );	// the in-eye view takes the watched player's item from clientdata (0 for every other observer view)
	if( gEngfuncs.GetClientTime() - g_predictedTime < 0.25 )
		return g_predictedItem;	// the weapon prediction: a predicted switch shows or hides the ACOG with the new v_ model
	return tf_attach_net::FromWeaponData( (float)g_serverItem );
}
}

void TF_Attach_NoteBack( const cl_entity_t *player, const cl_entity_t *backEnt, int weaponId )
{
	if( !player || !backEnt || g_backNoteCount >= kSlots ) return;
	g_backNotes[g_backNoteCount].player = player;
	g_backNotes[g_backNoteCount].ent = backEnt;
	g_backNotes[g_backNoteCount].weaponId = weaponId;
	g_backNoteCount++;
}

void TF_Attach_NoteFloor( const cl_entity_t *ent )
{
	if( !ent || !ent->model || ent->model->type != mod_studio || !tf_ground_weapon::IsTag( ent->curstate.iuser2 ) || g_floorNoteCount >= kNotes ) return;
	const tf_weapon_attach::ItemId item = tf_ground_weapon::TagScopeItem( ent->curstate.iuser2 );
	if( item == tf_weapon_attach::ItemId::None ) return;
	g_floorNotes[g_floorNoteCount].ent = ent;
	g_floorNotes[g_floorNoteCount].weaponId = tf_ground_weapon::TagWeaponId( ent->curstate.iuser2 );
	g_floorNotes[g_floorNoteCount].item = item;
	g_floorNoteCount++;
}

cl_entity_t *TF_Attach_ViewEntity( const cl_entity_t *view )
{
	if( !view || !view->model || view->model->type != mod_studio ) return nullptr;
	const int wid = tf_attach_client::WeaponIdForModel( view->model, true );
	if( tf_attach_client::ViewItemFor( wid ) == tf_weapon_attach::ItemId::None ) return nullptr;
	EnsureModels();
	if( !g_viewModel || TF_Attach_MountBone( view->model ) < 0 ) return nullptr;
	Prepare( g_view, TF_ATTACH_VIEW, g_viewModel, nullptr, nullptr, wid, view );
	cl_entity_t *e = &g_view.ent;
	e->curstate.effects = 0;
	e->curstate.rendermode = view->curstate.rendermode;
	e->curstate.renderamt = view->curstate.renderamt;
	e->curstate.renderfx = view->curstate.renderfx;
	e->curstate.rendercolor = view->curstate.rendercolor;
	return e;
}

void TF_Attach_CreateEntities( void )
{
	const int nBack = g_backNoteCount, nFloor = g_floorNoteCount;
	if( nBack ) TF_ATTACH_SKIP( TF_ATTACH_BACK, "back-notes" );
	g_backNoteCount = g_floorNoteCount = 0;	// the notes of the next frame are taken from here on (this frame's are read below, they stay in the arrays)
#ifdef TF_DEV_TESTS
	FpsTick();
#endif
	EnsureModels();
	if( !g_playerModel ) return;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !local ) return;
	const int maxClients = gEngfuncs.GetMaxClients();

	// a gun in a hand
	for( int i = 1; i <= maxClients && i <= kMaxSlot; i++ )
	{
		cl_entity_t *pl = gEngfuncs.GetEntityByIndex( i );
		if( !pl || !pl->player || !pl->model || pl->curstate.messagenum != local->curstate.messagenum
			|| FBitSet( pl->curstate.effects, EF_NODRAW ) || pl->curstate.spectator || pl->curstate.weaponmodel <= 0 )
			continue;
		tf_weapon_attach::ItemId item = tf_attach_net::HandOf( pl->curstate.iuser4 );
#ifdef TF_DEV_TESTS
		if( g_pDevForce && g_pDevForce->value != 0.0f && i == local->index ) item = tf_weapon_attach::ItemId::Acog;
#endif
		if( item == tf_weapon_attach::ItemId::None ) continue;
		model_t *gun = IEngineStudio.GetModelByIndex( pl->curstate.weaponmodel );
		if( !gun || gun->type != mod_studio ) continue;
		if( TF_Attach_MountBone( gun ) < 0 ) continue;
		Slot &s = g_hand[i];
		Prepare( s, TF_ATTACH_HAND, g_playerModel, pl, pl, tf_attach_client::WeaponIdForModel( gun, false ), pl );
		if( !CopyLook( &s.ent, pl )) continue;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, &s.ent );
	}

	// a gun on a back
	for( int n = 0; n < nBack; n++ )
	{
		const BackNote &b = g_backNotes[n];
		const cl_entity_t *pl = b.player;
		if( tf_attach_net::BackOf( pl->curstate.iuser4 ) == tf_weapon_attach::ItemId::None ) { TF_ATTACH_SKIP( TF_ATTACH_BACK, "no-item-in-state" ); continue; }
		if( !b.ent->model || TF_Attach_MountBone( b.ent->model ) < 0 ) { TF_ATTACH_SKIP( TF_ATTACH_BACK, "no-bone-on-back-model" ); continue; }
		const int idx = pl->index;
		if( idx < 1 || idx > kMaxSlot ) continue;
		TF_ATTACH_SKIP( TF_ATTACH_BACK, "created" );
		Slot &s = g_back[idx];
		Prepare( s, TF_ATTACH_BACK, g_playerModel, b.ent, pl, b.weaponId, b.ent );
		if( !CopyLook( &s.ent, b.ent )) continue;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, &s.ent );
	}

	// a gun on the floor (V16)
	for( int n = 0; n < nFloor && n < kFloors; n++ )
	{
		const FloorNote &f = g_floorNotes[n];
		if( TF_Attach_MountBone( f.ent->model ) < 0 ) continue;
		Slot &s = g_floor[n];
		Prepare( s, TF_ATTACH_FLOOR, g_playerModel, f.ent, nullptr, f.weaponId, f.ent );
		if( !CopyLook( &s.ent, f.ent )) continue;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, &s.ent );
	}
}
