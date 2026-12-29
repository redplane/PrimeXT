/*
tf_shield_server.cpp - Tactical Force P15az.6: see tf_shield_server.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "studio.h"
#include "matrix.h"
#include "mathlib.h"
#include "bs_defs.h"
#include "tf_gait_mask.h"
#include "tf_shield_server.h"
#include "weapons/tf_shield_weapon.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_back_weapon.h"
#include "weapons/tf_shoot_anim.h"
#include "tf_weapon_data_parse.h"
#include <string.h>
#include <stdio.h>

#ifdef TF_DEV_TESTS
extern cvar_t tf_dev_shield_draw;
extern short g_sModelIndexLaser;
#endif

namespace tf_shield_server
{
#ifdef TF_DEV_TESTS
extern float g_lastShieldBone[4][3], g_lastInModel[4][3], g_lastAnchor[4][3], g_lastLocalMid[3];
extern bool g_lastAnchorOk;
#endif
namespace
{
// ---- the p_ model of a shield type: the `shield` bone, its hitbox, its pose in the model and the data rows (read once per map, D9 / D10)
struct ShieldModel
{
	bool tried = false, ok = false;
	int weaponId = 0;
	char classname[64] = { 0 };
	char parentBone[64] = { 0 };		// the bone the shield hangs on in the p_ model: the player's bone of the same name carries it (the bone merge)
	float mins[3] = { 0, 0, 0 }, maxs[3] = { 0, 0, 0 };
	float handLocal[4][3];			// the shield bone relative to its parent bone (what the bone merge adds to the player's bone)
	float inModel[4][3];			// the shield bone in model space (idle, frame 0, identity root: the back renderer's root is the anchor times the row)
	bool hasBack = false;
	float backOrigin[3] = { 0, 0, 0 }, backAngles[3] = { 0, 0, 0 };
};
ShieldModel g_models[4];
int g_modelCount = 0;

// the file under the game directory through the engine filesystem; false when missing
bool ReadFile( const char *path, char *&data, int &length )
{
	length = 0;
	data = (char *)LOAD_FILE( (char *)path, &length );
	return data != nullptr && length > 0;
}

const mstudiobone_t *Bones( const studiohdr_t *hdr ) { return (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex ); }

int FindBone( const studiohdr_t *hdr, const char *name )
{
	if( !hdr || hdr->numbones <= 0 || hdr->boneindex <= 0 )
		return -1;
	const mstudiobone_t *b = Bones( hdr );
	for( int i = 0; i < hdr->numbones; i++ )
		if( !Q_stricmp( b[i].name, name ))
			return i;
	return -1;
}

// the engine's posed bone (the same call and skeleton the engine's player hitboxes use) as a matrix3x4 layout
bool BoneMatrix( edict_t *ent, int bone, float out[4][3] )
{
	Vector o, a;
	g_engfuncs.pfnGetBonePosition( ent, bone, o, a );
	const float org[3] = { o.x, o.y, o.z }, ang[3] = { a.x, a.y, a.z };
	tf_shield::FromOriginAngles( org, ang, out );
	return true;
}

void LoadModel( ShieldModel &m )
{
	m.tried = true;
	const tf_weapon_registry::WeaponEntry *e = tf_weapon_registry::FindById( m.weaponId );
	if( !e || !e->playerModel )
		return;
	strncpy( m.classname, e->classname, sizeof( m.classname ) - 1 );
	const int idx = MODEL_INDEX( e->playerModel );
	if( idx <= 0 )
	{
		ALERT( at_console, "TFSHIELD model=%s box=none (the p_ model is not precached)\n", e->code );
		return;
	}
	// a scratch entity posed with the p_ model: the engine's bone code gives the bones of the model itself
	edict_t *tmp = CREATE_ENTITY();
	if( FNullEnt( tmp ))
		return;
	tmp->v.modelindex = idx;
	tmp->v.origin = g_vecZero;
	tmp->v.angles = g_vecZero;
	tmp->v.frame = 0.0f;
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( tmp );
	if( !hdr || hdr->ident != IDSTUDIOHEADER )
	{
		REMOVE_ENTITY( tmp );
		ALERT( at_console, "TFSHIELD model=%s box=none (not a studio model)\n", e->code );
		return;
	}
	const int seq = tf_shoot_anim::FindSequenceByLabel( hdr, "idle" );
	tmp->v.sequence = seq >= 0 ? seq : 0;
	const int shield = FindBone( hdr, "shield" );
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	int box = -1;
	for( int i = 0; shield >= 0 && hdr->hitboxindex > 0 && i < hdr->numhitboxes; i++ )
		if( hb[i].bone == shield ) { box = i; break; }
	if( shield < 0 || box < 0 )
	{
		REMOVE_ENTITY( tmp );
		ALERT( at_console, "TFSHIELD model=%s box=none (no `shield` bone with a hitbox: this shield protects nothing)\n", e->code );
		return;
	}
	const int parent = Bones( hdr )[shield].parent;
	float shieldM[4][3];
	BoneMatrix( tmp, shield, shieldM );
	memcpy( m.inModel, shieldM, sizeof( shieldM ));
	if( parent >= 0 )
	{
		float parentM[4][3], inv[4][3];
		BoneMatrix( tmp, parent, parentM );
		tf_shield::InvertRigid( parentM, inv );
		tf_shield::Concat( inv, shieldM, m.handLocal );
		strncpy( m.parentBone, Bones( hdr )[parent].name, sizeof( m.parentBone ) - 1 );
	}
	else
	{
		memcpy( m.handLocal, shieldM, sizeof( shieldM ));
		m.parentBone[0] = 0;
	}
	REMOVE_ENTITY( tmp );
	for( int k = 0; k < 3; k++ ) { m.mins[k] = hb[box].bbmin[k]; m.maxs[k] = hb[box].bbmax[k]; }
	m.ok = true;

	// the back row, with the client's own parser (D10)
	char path[128];
	snprintf( path, sizeof( path ), "data/weapons/%s.json", e->classname );
	char *data = nullptr;
	int len = 0;
	if( ReadFile( path, data, len ))
	{
		tf_weapon_data::WeaponData wd;
		const tf_weapon_data::ParseResult r = tf_weapon_data::Parse( data, (size_t)len, e->classname, wd );
		if( r.ok )
			for( int i = 0; i < wd.slotCount && i < 2; i++ )
				if( wd.slots[i].slot == 0 )
				{
					m.hasBack = true;
					for( int k = 0; k < 3; k++ ) { m.backOrigin[k] = wd.slots[i].origin[k]; m.backAngles[k] = wd.slots[i].angles[k]; }
				}
		FREE_FILE( data );
	}
	ALERT( at_console, "TFSHIELD model=%s box=ok bone=shield parent=%s mins=(%.1f %.1f %.1f) maxs=(%.1f %.1f %.1f) back=%s\n", e->code, m.parentBone[0] ? m.parentBone : "none",
		m.mins[0], m.mins[1], m.mins[2], m.maxs[0], m.maxs[1], m.maxs[2], m.hasBack ? "row" : "none" );
}

ShieldModel *ModelFor( int weaponId )
{
	for( int i = 0; i < g_modelCount; i++ )
		if( g_models[i].weaponId == weaponId )
		{
			if( !g_models[i].tried )
				LoadModel( g_models[i] );
			return g_models[i].ok ? &g_models[i] : nullptr;
		}
	if( g_modelCount >= (int)( sizeof( g_models ) / sizeof( g_models[0] )))
		return nullptr;
	ShieldModel &m = g_models[g_modelCount++];
	m = ShieldModel();
	m.weaponId = weaponId;
	LoadModel( m );
	return m.ok ? &m : nullptr;
}

// The player's pose as the client draws it (CStudioModelRenderer::StudioSetupBones): the upper sequence at its networked frame, the gait sequence on the gait bones (tf_gait::BuildGaitWeights),
// the pose parameters from the blending bytes (a model without pose parameters) or vuser1..4, the entity matrix as the root. The engine's own pfnGetBonePosition poses the single sequence
// only (no gait layer: the pelvis, so the arm that holds the shield, sits 10 u off the drawn one). IK is not run (terror.mdl and sas.mdl have none).
bool PosePlayer( CBasePlayer *pl, const studiohdr_t *hdr, matrix3x4 *world )
{
	if( !hdr || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES || hdr->numseq <= 0 )
		return false;
	studiohdr_t *h = (studiohdr_t *)hdr;
	const int seq = pl->pev->sequence;
	if( seq < 0 || seq >= hdr->numseq )
		return false;
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)hdr + hdr->seqindex );
	if( sd[seq].seqgroup != 0 )
		return false;
	static CStudioBoneSetup bs;	// the matrix arrays are too large for the stack
	static Vector pos[MAXSTUDIOBONES];
	static Vector4D q[MAXSTUDIOBONES];
	static float poseparams[MAXSTUDIOPOSEPARAM];
	static float gaitWeights[MAXSTUDIOBONES];
	bs.SetStudioPointers( h, poseparams );
	bs.CalcDefaultPoseParameters( poseparams );
	if( !bs.CountPoseParameters())
	{
		poseparams[0] = pl->pev->blending[0] / 255.0f;
		poseparams[1] = pl->pev->blending[1] / 255.0f;
	}
	else
	{
		const float *v[4] = { pl->pev->vuser1, pl->pev->vuser2, pl->pev->vuser3, pl->pev->vuser4 };
		for( int g = 0; g < 4; g++ )
			for( int k = 0; k < 3; k++ )
				poseparams[g * 3 + k] = v[g][k];
	}
	bs.SetBoneControllers( NULL );
	bs.SetBoneWeights( NULL );
	bs.SetBoneMask( 0 );
	bs.InitPose( pos, q );
	float cycle = pl->pev->frame / 256.0f;
	if( cycle < 0.0f ) cycle = 0.0f;
	if( cycle > 1.0f ) cycle = 1.0f;
	bs.AccumulatePose( NULL, pos, q, seq, cycle, 1.0f );
	const int gait = pl->pev->gaitsequence;
	if( gait > 0 && gait < hdr->numseq && sd[gait].seqgroup == 0 )
	{
		const mstudiobone_t *bones = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
		tf_gait::BuildGaitWeights( bones, hdr->numbones, gaitWeights, 1.0f );
		const float maxf = (float)bs.LocalMaxFrame( gait );
		float gc = maxf > 0.0f ? pl->pev->fuser1 / maxf : 0.0f;
		if( gc < 0.0f ) gc = 0.0f;
		if( gc > 1.0f ) gc = 1.0f;
		bs.SetBoneWeights( gaitWeights );
		bs.AccumulatePose( NULL, pos, q, gait, gc, 1.0f );
		bs.SetBoneWeights( NULL );
	}
	byte ctrl[MAXSTUDIOCONTROLLERS];
	for( int i = 0; i < MAXSTUDIOCONTROLLERS; i++ )
		ctrl[i] = i < 4 ? pl->pev->controller[i] : 127;
	bs.CalcBoneAdj( pos, q, ctrl, 0 );
	const matrix3x4 root( pl->pev->origin, pl->pev->angles, 1.0f );
	const mstudiobone_t *bn = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	for( int i = 0; i < hdr->numbones; i++ )
	{
		const matrix3x4 local( pos[i], q[i] );
		world[i] = bn[i].parent < 0 ? root.ConcatTransforms( local ) : world[bn[i].parent].ConcatTransforms( local );
	}
	return true;
}

// terror.mdl's Bomb bone relative to its Bip01 Spine2 (the client's TF_BackWeapon_TerrorBombLocal): for a model with no Bomb of its own (sas.mdl)
bool TerrorBombLocal( float out[4][3] )
{
	static int state = 0;
	static float local[4][3];
	if( state == 0 )
	{
		state = -1;
		char *data = nullptr;
		int len = 0;
		if( ReadFile( "models/player/terror/terror.mdl", data, len ))
		{
			const studiohdr_t *hdr = (const studiohdr_t *)data;
			if( hdr->numbones > 0 && hdr->boneindex > 0 )
			{
				const mstudiobone_t *bones = Bones( hdr );
				for( int i = 0; i < hdr->numbones; i++ )
				{
					if( strcmp( bones[i].name, "Bomb" ) || bones[i].parent < 0 || strcmp( bones[bones[i].parent].name, "Bip01 Spine2" ))
						continue;
					Vector4D q;
					AngleQuaternion( Radian( bones[i].value[3], bones[i].value[4], bones[i].value[5] ), q );
					const matrix3x4 mm( Vector( bones[i].value[0], bones[i].value[1], bones[i].value[2] ), q );
					memcpy( local, &mm.mat[0][0], sizeof( local ));
					state = 1;
					break;
				}
			}
			FREE_FILE( data );
		}
	}
	if( state != 1 )
		return false;
	memcpy( out, local, sizeof( local ));
	return true;
}

// the model key of "models/player/<key>/<key>.mdl"
bool PlayerModelKey( const char *modelName, char *key, int keySize )
{
	static const char prefix[] = "models/player/";
	if( !modelName || strncmp( modelName, prefix, sizeof( prefix ) - 1 ))
		return false;
	const char *k = modelName + sizeof( prefix ) - 1;
	const char *slash = strchr( k, '/' );
	if( !slash || slash == k || slash - k >= keySize )
		return false;
	memcpy( key, k, slash - k );
	key[slash - k] = 0;
	return true;
}

// the player-model correction (data/players/<key>.json), read once per key
void PlayerCorrection( const char *modelName, float origin[3], float angles[3] )
{
	struct Entry { char key[32]; bool has; tf_weapon_data::PlayerCorrection c; };
	static Entry cache[4];
	static int count = 0;
	for( int k = 0; k < 3; k++ ) { origin[k] = 0.0f; angles[k] = 0.0f; }
	char key[32];
	if( !PlayerModelKey( modelName, key, sizeof( key )))
		return;
	int idx = -1;
	for( int i = 0; i < count; i++ )
		if( !strcmp( cache[i].key, key )) { idx = i; break; }
	if( idx < 0 && count < 4 )
	{
		idx = count++;
		memset( &cache[idx], 0, sizeof( cache[idx] ));
		strncpy( cache[idx].key, key, sizeof( cache[idx].key ) - 1 );
		char path[96];
		snprintf( path, sizeof( path ), "data/players/%s.json", key );
		char *data = nullptr;
		int len = 0;
		if( ReadFile( path, data, len ))
		{
			cache[idx].has = tf_weapon_data::ParsePlayerCorrection( data, (size_t)len, key, cache[idx].c ).ok;
			FREE_FILE( data );
		}
	}
	if( idx >= 0 && cache[idx].has )
		for( int k = 0; k < 3; k++ ) { origin[k] = cache[idx].c.origin[k]; angles[k] = cache[idx].c.angles[k]; }
}

// the shield item a player carries (the one carried primary), nullptr when none
CBasePlayerWeapon *CarriedShield( CBasePlayer *pl )
{
	for( int i = 0; i < MAX_ITEM_TYPES; i++ )
		for( CBasePlayerItem *it = pl->m_rgpPlayerItems[i]; it; it = it->m_pNext )
		{
			CBasePlayerWeapon *w = (CBasePlayerWeapon *)it->GetWeaponPtr();
			if( w && w->m_pWeaponContext && w->m_pWeaponContext->IsShield())
				return w;
		}
	return nullptr;
}

struct Cached
{
	bool valid = false;
	float time = -1.0f;
	Vector origin, angles;
	int sequence = 0;
	float frame = 0.0f;
	CBasePlayerWeapon *shield = nullptr;
	tf_shield::Carry carry = tf_shield::Carry::None;
	bool ok = false;
	tf_shield::Box box;
	int reduction = 0;
};
Cached g_cache[33];

// who carries which shield and how: cheap, no bones (a player without a shield costs one walk of his items)
CBasePlayerWeapon *Resolve( CBasePlayer *pl, tf_shield::Carry &carry )
{
	carry = tf_shield::Carry::None;
	if( !pl || !pl->IsAlive() || ( pl->pev->flags & FL_SPECTATOR ) || ( pl->m_afPhysicsFlags & PFLAG_OBSERVER ))
		return nullptr;
	CBasePlayerWeapon *sh = CarriedShield( pl );
	const bool active = sh && pl->m_pActiveItem == (CBasePlayerItem *)sh;
	carry = tf_shield::CarryOf( true, sh != nullptr, active );
	if( carry == tf_shield::Carry::OnBack && pl->TF_BackWeaponId() != sh->iWeaponID())
		carry = tf_shield::Carry::None;	// the back weapon is not shown (hidden, no row): nothing on the back to protect
	return carry == tf_shield::Carry::None ? nullptr : sh;
}

bool Compute( CBasePlayer *pl, CBasePlayerWeapon *sh, tf_shield::Carry carry, tf_shield::Box &out, int &reduction )
{
	const CBasePlayerShield *ctx = sh->m_pWeaponContext->AsShield();
	ShieldModel *m = ModelFor( sh->iWeaponID());
	if( !m )
	{
		return false;
	}
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	if( !hdr || hdr->ident != IDSTUDIOHEADER )
	{
		return false;
	}
	static matrix3x4 pose[MAXSTUDIOBONES];
	const bool posed = PosePlayer( pl, hdr, pose );
	auto bone = [&]( int index, float out[4][3] ) { if( posed ) memcpy( out, &pose[index].mat[0][0], sizeof( float ) * 12 ); else BoneMatrix( pl->edict(), index, out ); };
	// the anchor of the back weapon (Bomb / Bip01 Spine2 / Bip01 Spine, the virtual Bomb of a model with no Bomb, then the model's correction); false when the model has none
	auto anchorOf = [&]( float anchor[4][3] ) -> bool
	{
		int bn = -1;
		const char *name = nullptr;
		for( int a = 0; a < tf_back_weapon::kAnchorBoneCount && bn < 0; a++ )
		{
			bn = FindBone( hdr, tf_back_weapon::kAnchorBones[a] );
			if( bn >= 0 ) name = tf_back_weapon::kAnchorBones[a];
		}
		if( bn < 0 )
			return false;
		bone( bn, anchor );
		float bomb[4][3];
		if( name && !strcmp( name, "Bip01 Spine2" ) && TerrorBombLocal( bomb ))
			tf_back_weapon::VirtualBombFromSpine2( anchor, bomb, anchor );
		float co[3], ca[3], corr[4][3];
		PlayerCorrection( TF_PlayerModelPath( pl ), co, ca );
		tf_shield::FromOriginAngles( co, ca, corr );
		tf_shield::Concat( anchor, corr, anchor );
		return true;
	};
	float world[4][3];
	if( carry == tf_shield::Carry::InHand )
	{
		const int bn = m->parentBone[0] ? FindBone( hdr, m->parentBone ) : -1;
		if( bn < 0 )
		{
			return false;
		}
		float hand[4][3];
		bone( bn, hand );
		tf_shield::Concat( hand, m->handLocal, world );
	}
	else
	{
		if( !m->hasBack )
		{
			return false;
		}
		float anchor[4][3];
		if( !anchorOf( anchor ))
			return false;
		float row[4][3], root[4][3];
		tf_shield::FromOriginAngles( m->backOrigin, m->backAngles, row );
		tf_shield::Concat( anchor, row, root );
		tf_shield::Concat( root, m->inModel, world );
	}
	out = tf_shield::BoxFromBone( world, m->mins, m->maxs );
#ifdef TF_DEV_TESTS
	memcpy( g_lastShieldBone, world, sizeof( world ));
	memcpy( g_lastInModel, m->inModel, sizeof( m->inModel ));
	for( int k = 0; k < 3; k++ ) g_lastLocalMid[k] = 0.5f * ( m->mins[k] + m->maxs[k] );
	g_lastAnchorOk = anchorOf( g_lastAnchor );
#endif
	reduction = ctx->DamageReduction();
	return true;
}
}

void Reset( void )
{
	g_modelCount = 0;
	for( int i = 0; i < 33; i++ )
		g_cache[i].valid = false;
}

#ifdef TF_DEV_TESTS
float g_lastShieldBone[4][3], g_lastInModel[4][3], g_lastAnchor[4][3], g_lastLocalMid[3];
bool g_lastAnchorOk = false;
LastHit g_lastHit = { 0, tf_shield::Kind::Bullet, tf_shield::Carry::None, 0, 0, 0, 0.0f };
bool g_forceNoBox = false;
int g_blastHits = 0;
#endif

bool BoxFor( CBasePlayer *pl, tf_shield::Box &out, int &reduction, tf_shield::Carry &carry )
{
	carry = tf_shield::Carry::None;
	if( !pl || !pl->pev )
		return false;
#ifdef TF_DEV_TESTS
	if( g_forceNoBox )
		return false;
#endif
	CBasePlayerWeapon *sh = Resolve( pl, carry );
	if( !sh )
		return false;
	const int index = ENTINDEX( pl->edict());
	Cached *c = ( index >= 1 && index <= 32 ) ? &g_cache[index] : nullptr;
	if( c && c->valid && c->time == gpGlobals->time && c->shield == sh && c->carry == carry && c->origin == pl->pev->origin && c->angles == pl->pev->angles
		&& c->sequence == pl->pev->sequence && c->frame == pl->pev->frame )
	{
		if( c->ok ) { out = c->box; reduction = c->reduction; }
		return c->ok;
	}
	const bool ok = Compute( pl, sh, carry, out, reduction );
	if( c )
	{
		c->valid = true;
		c->time = gpGlobals->time;
		c->shield = sh;
		c->carry = carry;
		c->origin = pl->pev->origin;
		c->angles = pl->pev->angles;
		c->sequence = pl->pev->sequence;
		c->frame = pl->pev->frame;
		c->ok = ok;
		if( ok ) { c->box = out; c->reduction = reduction; }
	}
	return ok;
}

#ifdef TF_DEV_TESTS
int DrawnPose( CBasePlayer *pl, float ( *out )[4][3], int max )
{
	if( !pl || !pl->pev || !out )
		return 0;
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	if( !hdr || hdr->ident != IDSTUDIOHEADER || hdr->numbones > max )
		return 0;
	static matrix3x4 pose[MAXSTUDIOBONES];
	if( !PosePlayer( pl, hdr, pose ))
		return 0;
	for( int i = 0; i < hdr->numbones; i++ )
		memcpy( out[i], &pose[i].mat[0][0], sizeof( out[i] ));
	return hdr->numbones;
}
#endif

int BodySamples( CBasePlayer *pl, BodySample *out, int max )
{
	if( !pl || !pl->pev || !out || max <= 0 )
		return 0;
	const studiohdr_t *hdr = (const studiohdr_t *)GET_MODEL_PTR( pl->edict());
	if( !hdr || hdr->ident != IDSTUDIOHEADER || hdr->numhitboxes <= 0 || hdr->hitboxindex <= 0 )
		return 0;
	static matrix3x4 pose[MAXSTUDIOBONES];
	if( !PosePlayer( pl, hdr, pose ))
		return 0;
	const mstudiobbox_t *hb = (const mstudiobbox_t *)( (const byte *)hdr + hdr->hitboxindex );
	int n = 0;
	for( int i = 0; i < hdr->numhitboxes && n < max; i++ )
	{
		if( hb[i].group == 8 || hb[i].bone < 0 || hb[i].bone >= hdr->numbones )
			continue;
		float m[4][3], w[3];
		memcpy( m, &pose[hb[i].bone].mat[0][0], sizeof( m ));
		const float mid[3] = { 0.5f * ( hb[i].bbmin[0] + hb[i].bbmax[0] ), 0.5f * ( hb[i].bbmin[1] + hb[i].bbmax[1] ), 0.5f * ( hb[i].bbmin[2] + hb[i].bbmax[2] ) };
		tf_shield::TransformPoint( m, mid, w );
		out[n].hitgroup = hb[i].group;
		out[n].point = Vector( w[0], w[1], w[2] );
		n++;
	}
	return n;
}

bool InterceptBullet( CBaseEntity *shooter, const Vector &start, const Vector &end, BulletStop &out )
{
	bool found = false;
	const float s[3] = { start.x, start.y, start.z }, e[3] = { end.x, end.y, end.z };
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( !pl || !pl->IsPlayer() || pl == shooter )
			continue;	// D7: the shooter's own shield never stops his own bullets
		tf_shield::Box box;
		int reduction = 0;
		tf_shield::Carry carry;
		if( !BoxFor( pl, box, reduction, carry ))
			continue;
		float f = 0.0f;
		if( !tf_shield::SegmentHitsBox( box, s, e, f ))
			continue;
		if( found && f >= out.fraction )
			continue;
		found = true;
		out.holder = pl;
		out.fraction = f;
		out.point = start + ( end - start ) * f;
		out.carry = carry;
		out.reduction = reduction;
	}
	return found;
}

void HitEffects( CBasePlayer *holder, const Vector &point, const Vector &dir )
{
	( void )dir;
	UTIL_Sparks( point );
	const CBasePlayerWeapon *sh = CarriedShield( holder );
	const CBasePlayerShield *ctx = ( sh && sh->m_pWeaponContext ) ? sh->m_pWeaponContext->AsShield() : nullptr;
	const char *snd = ctx ? ctx->HitSound() : "weapons/ric1.wav";
	ALERT( at_aiconsole, "TFSHIELD fx spark=(%.0f %.0f %.0f) sound=%s\n", point.x, point.y, point.z, snd );
	UTIL_EmitAmbientSound( ENT( 0 ), point, snd, 1.0f, ATTN_NORM, 0, PITCH_NORM );
}

void Log( CBasePlayer *holder, tf_shield::Carry carry, tf_shield::Kind kind, CBaseEntity *attacker, float dist, int before, int reduction, int after )
{
	char who[32];
	if( attacker && attacker->pev && ENTINDEX( attacker->edict()) > 0 )
		snprintf( who, sizeof( who ), "%d(%s)", ENTINDEX( attacker->edict()), STRING( attacker->pev->classname ));
	else
		snprintf( who, sizeof( who ), "world" );
	ALERT( at_console, "TFSHIELD hit holder=%d carry=%s kind=%s attacker=%s dist=%.0f before=%d reduction=%d after=%d t=%.2f\n", holder ? ENTINDEX( holder->edict()) : 0,
		tf_shield::CarryName( carry ), tf_shield::KindName( kind ), who, dist, before, reduction, after, gpGlobals->time );
#ifdef TF_DEV_TESTS
	g_lastHit.count++;
	if( kind == tf_shield::Kind::Blast )
		g_blastHits++;
	g_lastHit.kind = kind;
	g_lastHit.carry = carry;
	g_lastHit.before = before;
	g_lastHit.reduction = reduction;
	g_lastHit.after = after;
	g_lastHit.dist = dist;
#endif
}

float FilterDamage( CBasePlayer *victim, entvars_t *inflictor, entvars_t *attacker, float damage, int bitsDamageType )
{
	if( damage <= 0.0f || !victim || !victim->pev )
		return damage;
	tf_shield::Kind kind = tf_shield::HookKind( bitsDamageType, DMG_BLAST | DMG_CONCUSSION );
	Vector src;
	if( kind == tf_shield::Kind::Blast )
	{
		if( !inflictor )
			return damage;
		src = inflictor->origin + Vector( 0, 0, 1 );
	}
	else
	{
		if( !attacker || attacker == victim->pev )
			return damage;
		src = attacker->origin + attacker->view_ofs;
	}
	tf_shield::Box box;
	int reduction = 0;
	tf_shield::Carry carry;
	if( !BoxFor( victim, box, reduction, carry ))
		return damage;
	const Vector dst = victim->pev->origin;
	const float s[3] = { src.x, src.y, src.z }, e[3] = { dst.x, dst.y, dst.z };
	float f = 0.0f;
	if( !tf_shield::SegmentHitsBox( box, s, e, f ))
		return damage;
	const Vector point = src + ( dst - src ) * f;
	const int before = (int)damage, after = tf_shield::ReduceDamage( before, reduction );
	CBaseEntity *who = CBaseEntity::Instance( attacker );
	HitEffects( victim, point, ( dst - src ).Normalize());
	Log( victim, carry, kind, who, ( point - src ).Length(), before, reduction, after );
	return (float)after;
}

#ifdef TF_DEV_TESTS
void StartFrame( void )
{
	static float next = 0.0f;
	if( tf_dev_shield_draw.value <= 0.0f || gpGlobals->time < next )
		return;
	next = gpGlobals->time + 0.1f;
	static const int edges[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = (CBasePlayer *)UTIL_PlayerByIndex( i );
		tf_shield::Box box;
		int reduction;
		tf_shield::Carry carry;
		if( !pl || !pl->IsPlayer() || !BoxFor( pl, box, reduction, carry ))
			continue;
		const int r = carry == tf_shield::Carry::InHand ? 255 : 0, g = carry == tf_shield::Carry::InHand ? 255 : 160, b = carry == tf_shield::Carry::InHand ? 0 : 255;
		for( int k = 0; k < 12; k++ )
		{
			float a[3], c[3];
			tf_shield::BoxCorner( box, edges[k][0], a );
			tf_shield::BoxCorner( box, edges[k][1], c );
			MESSAGE_BEGIN( MSG_ALL, SVC_TEMPENTITY );
				WRITE_BYTE( TE_BEAMPOINTS );
				WRITE_COORD( a[0] ); WRITE_COORD( a[1] ); WRITE_COORD( a[2] );
				WRITE_COORD( c[0] ); WRITE_COORD( c[1] ); WRITE_COORD( c[2] );
				WRITE_SHORT( g_sModelIndexLaser );
				WRITE_BYTE( 0 ); WRITE_BYTE( 10 ); WRITE_BYTE( 2 ); WRITE_BYTE( 4 ); WRITE_BYTE( 0 );
				WRITE_BYTE( r ); WRITE_BYTE( g ); WRITE_BYTE( b );
				WRITE_BYTE( 255 ); WRITE_BYTE( 10 );
			MESSAGE_END();
		}
	}
}
#endif
}
