/*
gl_studio_draw.cpp - rendering studio models
Copyright (C) 2019 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.       
*/

#include "hud.h"
#include "utils.h"
#include "gl_local.h"
#include "tf_stair_hull.h"
#include "tf_gait_mask.h"
#include "tf_npc_ground_draw.h"
#include "com_model.h"
#include "r_studioint.h"
#include "pm_movevars.h"
#include "gl_studio.h"
#include "tf_viewmodel_hand.h"
#include "gl_sprite.h"
#include "event_api.h"
#include <mathlib.h>
#include "pm_defs.h"
#include "stringlib.h"
#include "triangleapi.h"
#include "entity_types.h"
#include "gl_shader.h"
#include "gl_world.h"
#include "gl_cvars.h"
#include "visualizer/debug_visualizer.h"
#include "hud_sniper_scope.h"
#include "tf_back_weapon_draw.h"
#include "tf_attach_draw.h"
#include "tf_ground_weapon_draw.h"
#include "weapons/tf_weapon_pose.h"
#include "tf_back_fit.h"
#include "tf_model_guard.h"
#include "tf_studio_blend.h"
#include "tf_view_tilt.h"
#include "weapons/tf_muzzle_flash.h"

void TF_VmFlash_Retarget( const Vector &pos );	// entity.cpp (P15ca.11)
#include "tf_viewmodel_style.h"
#include "tf_killcam_client.h"
#include "tf_viewmodel_opacity_client.h"
#include <set>
#include <string>
#include "tf_load_entity.h"
#include "tf_weather_client.h"
#include "tf_zombie_rules.h"
#include "weapons/tf_occlusion.h"
#include "tf_hitbox_drawn.h"
#include "tf_drawn_pose.h"
#include <vector>

#define LIGHT_INTERP_UPDATE	0.1f
#define LIGHT_INTERP_FACTOR	(1.0f / LIGHT_INTERP_UPDATE)

// P15ck.4: a player or a bot (a fake client is a player entity) keeps the weather light floor; props, floor weapons and NPCs get the plain factor
static bool TF_StudioIsPlayer( const cl_entity_t *e )
{
	return e != NULL && ( e->player || ( e->index >= 1 && e->index <= gEngfuncs.GetMaxClients( )));
}

/*
=================
SortSolidMeshes

sort by shaders to reduce state switches
=================
*/
int CStudioModelRenderer :: SortSolidMeshes( const CSolidEntry *a, const CSolidEntry *b )
{
	if( a->m_hProgram > b->m_hProgram )
		return -1;
	if( a->m_hProgram < b->m_hProgram )
		return 1;

	return 0;
}

/*
================
StudioExtractBbox

Extract bbox from current sequence
================
*/
int CStudioModelRenderer :: StudioExtractBbox( studiohdr_t *phdr, int sequence, Vector &mins, Vector &maxs )
{
	if( !phdr || sequence < 0 || sequence >= phdr->numseq )
		return 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)phdr + phdr->seqindex) + sequence;
	mins = pseqdesc->bbmin;
	maxs = pseqdesc->bbmax;

	return 1;
}

/*
================
StudioGetBounds

Get bounds for a current sequence
================
*/
int CStudioModelRenderer :: StudioGetBounds( cl_entity_t *e, Vector bounds[2] )
{
	if( !e || e->modelhandle == INVALID_HANDLE )
		return 0;

	ModelInstance_t *inst = &m_ModelInstances[e->modelhandle];
	bounds[0] = inst->absmin;
	bounds[1] = inst->absmax;

	return 1;
}

/*
================
StudioGetBounds

Get bounds for a given mesh
================
*/
int CStudioModelRenderer :: StudioGetBounds( CSolidEntry *entry, Vector bounds[2] )
{
	if( !entry || entry->m_bDrawType != DRAWTYPE_MESH )
		return 0;

	if( !entry->m_pParentEntity || entry->m_pParentEntity->modelhandle == INVALID_HANDLE )
		return 0;

	vbomesh_t *vbo = entry->m_pMesh;

	if( !vbo || vbo->parentbone == 0xFF )
		return 0;

	ModelInstance_t *inst = &m_ModelInstances[entry->m_pParentEntity->modelhandle];
	CBoundingBox meshBounds = StudioGetMeshBounds(inst, vbo);
	bounds[0] = meshBounds.GetMins();
	bounds[1] = meshBounds.GetMaxs();
	return 1;
}

int CStudioModelRenderer::StudioGetBounds( CSolidEntry *entry, CBoundingBox &bounds )
{
	if( !entry || entry->m_bDrawType != DRAWTYPE_MESH )
		return 0;

	if( !entry->m_pParentEntity || entry->m_pParentEntity->modelhandle == INVALID_HANDLE )
		return 0;

	vbomesh_t *vbo = entry->m_pMesh;

	if( !vbo || vbo->parentbone == 0xFF )
		return 0;

	ModelInstance_t *inst = &m_ModelInstances[entry->m_pParentEntity->modelhandle];
	CBoundingBox meshBounds = StudioGetMeshBounds(inst, vbo);
	bounds = meshBounds;
	return 1;
}

/*
================
StudioGetBounds

Get world-space bounds for a given mesh, accounting all contained bones
================
*/
CBoundingBox CStudioModelRenderer::StudioGetMeshBounds(ModelInstance_t *inst, const vbomesh_t *mesh)
{
	Vector mins, maxs;
	bool boneWeighting = inst->m_pModel->poseToBone != nullptr;
	const mposetobone_t	*m = inst->m_pModel->poseToBone;

	ClearBounds(mins, maxs);
	for (const auto &[boneIndex, bound] : mesh->boneBounds) 
	{
		vec3_t worldSpaceMins, worldSpaceMaxs;
		matrix3x4 out = inst->m_pbones[boneIndex];
		if (boneWeighting) {
			out.ConcatTransforms(m->posetobone[boneIndex]);
		}
		TransformAABB(out, bound.GetMins(), bound.GetMaxs(), worldSpaceMins, worldSpaceMaxs);
		AddPointToBounds(worldSpaceMins, mins, maxs);
		AddPointToBounds(worldSpaceMaxs, mins, maxs);
	}
	ExpandBounds(mins, maxs, 0.5f); // create sentinel border for refractions
	return CBoundingBox(mins, maxs);
}

/*
================
UpdateLatchedVars

lerp custom values
================
*/
void CStudioModelRenderer :: UpdateLatchedVars( cl_entity_t *e, qboolean reset )
{
	if( !g_fRenderInitialized ) return;

	if( !StudioSetEntity( e )) return;

	// store old values to right lerping from
	m_pModelInstance->m_oldposeparams[0] = e->prevstate.vuser1[0];
	m_pModelInstance->m_oldposeparams[1] = e->prevstate.vuser1[1];
	m_pModelInstance->m_oldposeparams[2] = e->prevstate.vuser1[2];

	m_pModelInstance->m_oldposeparams[3] = e->prevstate.vuser2[0];
	m_pModelInstance->m_oldposeparams[4] = e->prevstate.vuser2[1];
	m_pModelInstance->m_oldposeparams[5] = e->prevstate.vuser2[2];

	m_pModelInstance->m_oldposeparams[6] = e->prevstate.vuser3[0];
	m_pModelInstance->m_oldposeparams[7] = e->prevstate.vuser3[1];
	m_pModelInstance->m_oldposeparams[8] = e->prevstate.vuser3[2];

	m_pModelInstance->m_oldposeparams[ 9] = e->prevstate.vuser4[0];
	m_pModelInstance->m_oldposeparams[10] = e->prevstate.vuser4[1];
	m_pModelInstance->m_oldposeparams[11] = e->prevstate.vuser4[2];
}

/*
================
StudioComputeBBox

Compute a full bounding box for current sequence
================
*/
int CStudioModelRenderer :: StudioComputeBBox( void )
{
	Vector p1, p2, scale = Vector( 1.0f, 1.0f, 1.0f );
	int sequence = RI->currententity->curstate.sequence;
	Vector origin, mins, maxs;

	if( FBitSet( m_pModelInstance->info_flags, MF_STATIC_BOUNDS ))
		return true; // bounds already computed

	if( !StudioExtractBbox( m_pStudioHeader, sequence, mins, maxs ))
		return false;

	if (m_pModelInstance->m_bExternalBones)
	{
		mins = RI->currententity->curstate.mins;
		maxs = RI->currententity->curstate.maxs;
	}

	// FIXME: some problems in studiomdl compiler?
	if( BoundsIsCleared( mins, maxs ) || BoundsIsNull( mins, maxs ))
	{
		mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + sequence;
		ALERT( at_aiconsole, "%s: sequence: %s has invalid bbox\n", RI->currentmodel->name, pseqdesc->label );
		// some seqeunces can have invalid bbox size, so we need to start from default size
		AddPointToBounds( RI->currentmodel->mins, mins, maxs );
		AddPointToBounds( RI->currentmodel->maxs, mins, maxs );
	}

	// prevent to compute env_static bounds every frame
	if( FBitSet( RI->currententity->curstate.iuser1, CF_STATIC_ENTITY ) )
		SetBits( m_pModelInstance->info_flags, MF_STATIC_BOUNDS );

	if( FBitSet( RI->currententity->curstate.iuser1, CF_STATIC_ENTITY ))
	{
		if( RI->currententity->curstate.startpos != g_vecZero )
			scale = RI->currententity->curstate.startpos;
	}
	else if( RI->currententity->curstate.scale > 0.0f && RI->currententity->curstate.scale <= 16.0f )
	{
		// apply studiomodel scale (clamp scale to prevent too big sizes on some HL maps)
		scale = Vector( RI->currententity->curstate.scale );
	}

	Vector angles = StudioGetAngles();

	// don't rotate player model, only aim
	if( RI->currententity->player ) 
		angles[PITCH] = 0;

	origin = StudioGetOrigin();

	matrix3x4 transform = matrix3x4( g_vecZero, angles, scale );

	// P13p: a weapon lying in the world: the p_ model is drawn with its ground row, so its box is the sequence box moved by the same row (or the culling box sits at hand height)
	{
		float gofs[3], gang[3];
		if( TF_GroundWeapon_GetPlacement( RI->currententity, gofs, gang ))
			transform = transform.ConcatTransforms( matrix3x4( Vector( gofs[0], gofs[1], gofs[2] ), Vector( gang[0], gang[1], gang[2] ), Vector( 1.0f, 1.0f, 1.0f )));
	}

	// rotate and scale bbox for env_static
	TransformAABB( transform, mins, maxs, mins, maxs );

	if( m_pModelInstance->origin != origin )
		SetBits( m_pModelInstance->info_flags, MF_POSITION_CHANGED );

	// compute abs box
	m_pModelInstance->absmin = mins + origin;
	m_pModelInstance->absmax = maxs + origin;
	m_pModelInstance->radius = RadiusFromBounds( mins, maxs );
	m_pModelInstance->origin = origin;

	return true;
}

/*
====================
AddBlendSequence

multiple blends
====================
*/
void CStudioModelRenderer :: AddBlendSequence( int oldseq, int newseq, float prevframe, bool gaitseq )
{
	mstudioseqdesc_t *poldseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + oldseq;
	mstudioseqdesc_t *pnewseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + newseq;

	// sequence has changed, hold the previous sequence info
	if( oldseq != newseq && !FBitSet( pnewseqdesc->flags, STUDIO_SNAP ))
	{
		mstudioblendseq_t	*pseqblending;

		// move current sequence into circular buffer
		m_pModelInstance->m_current_seqblend = (m_pModelInstance->m_current_seqblend + 1) & MASK_SEQBLENDS;

		pseqblending = &m_pModelInstance->m_seqblend[m_pModelInstance->m_current_seqblend];

		pseqblending->blendtime = tr.time;
		pseqblending->sequence = oldseq;
		pseqblending->cycle = prevframe / m_boneSetup.LocalMaxFrame( oldseq );
		pseqblending->gaitseq = gaitseq;
		pseqblending->fadeout = Q_min( poldseqdesc->fadeouttime / 100.0f, pnewseqdesc->fadeintime / 100.0f );
		if( pseqblending->fadeout <= 0.0f )
			pseqblending->fadeout = 0.2f; // force to default
	}
}

/*
====================
CalcStairSmoothValue

smoothing stepsize height
====================
*/
float CStudioModelRenderer :: CalcStairSmoothValue( float oldz, float newz, float smoothtime, float smoothvalue )
{
	if( oldz < newz )
		return bound( newz - tr.movevars->stepsize, oldz + smoothtime * smoothvalue, newz );
	if( oldz > newz )
		return bound( newz, oldz - smoothtime * smoothvalue, newz + tr.movevars->stepsize );
	return 0.0f;
}

/*
====================
StudioCheckLOD

check special bodygroup
====================
*/
int CStudioModelRenderer :: StudioCheckLOD( void )
{
	mstudiobodyparts_t    *m_pBodyPart;
    
	for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
	{
		m_pBodyPart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + i;
        
		if( !Q_stricmp( m_pBodyPart->name, "studioLOD" ))
			return m_pBodyPart->nummodels;
	}

	return 0; // no lod-levels for this model
}

const Vector CStudioModelRenderer::StudioGetOrigin()
{
	return RI->currententity->origin;
}

const Vector CStudioModelRenderer::StudioGetAngles()
{
	return RI->currententity->angles;
}

/*
====================
StudioSetUpTransform

====================
*/
void CStudioModelRenderer :: StudioSetUpTransform( void )
{
	cl_entity_t	*e = RI->currententity;
	bool		disable_smooth = false;
	float		step, smoothtime;
	int		numLods;

	if( !m_fShootDecal && RI->currententity->curstate.renderfx != kRenderFxDeadPlayer )
	{
		if (m_iDrawModelType == DRAWSTUDIO_RUNEVENTS)
			e = gEngfuncs.GetLocalPlayer();

		m_flTfStairIn = e->origin[2];	// P13h: the state z before the smoothing (tf_anim_debug)
		// calculate how much time has passed since the last V_CalcRefdef
		smoothtime = bound( 0.0f, tr.time - m_pModelInstance->lerp.stairtime, 0.1f );
		m_pModelInstance->lerp.stairtime = tr.time;

		if( e->curstate.onground == -1 || FBitSet( e->curstate.effects, EF_NOINTERP ))
			disable_smooth = true;

		// P15ca.18.1: a killcam puppet is placed from the recording, never smoothed: the model instance of the local player (never drawn in the first person view) and of a player
		// whose live entity was hidden holds a stale z, and the live state of the real entity (walking, on the ground) would pull the replayed body up to a step (18 u) below its recorded origin
		if( tf_killcam_client::Active()
#ifdef TF_DEV_TESTS
			&& !tf_killcam_client::DebugSmooth()
#endif
			)
			disable_smooth = true;

		if( e->curstate.movetype != MOVETYPE_STEP && e->curstate.movetype != MOVETYPE_WALK )
			disable_smooth = true;

		if( !FBitSet( m_pModelInstance->info_flags, MF_INIT_SMOOTHSTAIRS ))
		{
			SetBits( m_pModelInstance->info_flags, MF_INIT_SMOOTHSTAIRS );
			m_pModelInstance->lerp.stairhull = -1;
			disable_smooth = true;
		}

		// P13h: a duck / unduck moves the origin by the hull difference (18 units); that is not a stair
		{
			int hull = e->curstate.usehull;
			if( e->index == gEngfuncs.GetLocalPlayer()->index && e->player && !tf_killcam_client::Active())
				hull = gEngfuncs.pEventAPI->EV_LocalPlayerDucking() ? 1 : 0;
			if( tf_stair::ShouldReset( m_pModelInstance->lerp.stairhull, hull, FBitSet( e->curstate.effects, EF_NOINTERP ) != 0, e->curstate.onground != -1, e->curstate.movetype ))
				disable_smooth = true;
			if( m_pModelInstance->lerp.stairhull != hull )
				m_pModelInstance->lerp.stairhold = tr.time + 0.3f;	// the engine interpolates a remote player's origin over the lerp window: the 18 unit step arrives over several frames
			if( tr.time < m_pModelInstance->lerp.stairhold )
				disable_smooth = true;
			m_pModelInstance->lerp.stairhull = hull;
		}

		if( disable_smooth )
		{
			m_pModelInstance->lerp.stairoldz = e->origin[2];
		}
		else
		{
			step = CalcStairSmoothValue( m_pModelInstance->lerp.stairoldz, e->origin[2], smoothtime, STAIR_INTERP_TIME );
			if( step ) m_pModelInstance->lerp.stairoldz = e->origin[2] = step;
		}
#ifdef TF_DEV_TESTS
		if( tf_killcam_client::Active() && e->player )
			gEngfuncs.Con_DPrintf( "TFKCGROUND stair ent=%d in=%.1f out=%.1f disable=%d hull=%d onground=%d movetype=%d\n", e->index, m_flTfStairIn, e->origin[2], disable_smooth ? 1 : 0, e->curstate.usehull, e->curstate.onground, e->curstate.movetype );
#endif
		e = RI->currententity;
	}

	Vector origin = StudioGetOrigin();
	Vector angles = StudioGetAngles();
	Vector scale = Vector( 1.0f, 1.0f, 1.0f );

	// apply lodnum to model
	if(( numLods = StudioCheckLOD( )) != 0 )
	{
		float  radius = Q_max( m_pModelInstance->radius, 1.0f ); // to avoid division by zero
#if 1
		float screenSize = ComputePixelWidthOfSphere( origin, 0.5f );
		float lodMetric = screenSize != 0.0f ? (100.0f / screenSize) : 0.0f;
		int lodnum = (int)( lodMetric / radius * 2.0f );
#else
		float lodDist = (origin - RI->view.origin).Length() * RI->view.lodScale;
		int lodnum = (int)( lodDist / radius );
		if( CVAR_TO_BOOL( m_pCvarLodScale ))
			lodnum /= (int)fabs( m_pCvarLodScale->value );
#endif
		if( CVAR_TO_BOOL( m_pCvarLodBias ))
			lodnum += (int)fabs( m_pCvarLodBias->value );

		// set derived LOD
		e->curstate.body = Q_min( lodnum, numLods - 1 );
	}

	if( e->curstate.renderfx != kRenderFxDeadPlayer )
	{
		int	gaitsequence = 0;

		// don't rotate clients, only aim
		if( e->player ) angles[PITCH] = 0.0f;

		if( e->curstate.gaitsequence != m_pModelInstance->lerp.gaitsequence )
		{
			// P13h: a snap frame (EF_NOINTERP: duck / unduck, reload start) must not blend the legs from the old stance: the origin has stepped 18 units
			if( !FBitSet( e->curstate.effects, EF_NOINTERP ))
			AddBlendSequence( m_pModelInstance->lerp.gaitsequence, e->curstate.gaitsequence, m_pModelInstance->lerp.gaitframe, true );
			m_pModelInstance->lerp.gaitsequence = e->curstate.gaitsequence;
		}
	}

	if( FBitSet( RI->currententity->curstate.effects, EF_NOINTERP ) || ( tr.realframecount - m_pModelInstance->cached_frame ) > 1 )
	{
		m_pModelInstance->lerp.sequence = RI->currententity->curstate.sequence;
	}
	else if( RI->currententity->curstate.sequence != m_pModelInstance->lerp.sequence )
	{
		AddBlendSequence( m_pModelInstance->lerp.sequence, RI->currententity->curstate.sequence, m_pModelInstance->lerp.frame );
		m_pModelInstance->lerp.sequence = RI->currententity->curstate.sequence;
	}

	// store prevseqblending manually, engine doesn't it
	e->latched.prevseqblending[0] = e->curstate.blending[0];
	e->latched.prevseqblending[1] = e->curstate.blending[1];

	// don't blend sequences for a dead player or a viewmodel, faceprotect
	if( m_iDrawModelType > DRAWSTUDIO_NORMAL || RI->currententity->curstate.renderfx == kRenderFxDeadPlayer )
		memset( &m_pModelInstance->m_seqblend, 0, sizeof( m_pModelInstance->m_seqblend ));

	if( RI->currententity->curstate.iuser1 & CF_STATIC_ENTITY )
	{
		if( RI->currententity->curstate.startpos != g_vecZero )
			scale = RI->currententity->curstate.startpos;
	}
	else if( RI->currententity->curstate.scale > 0.0f && RI->currententity->curstate.scale <= 16.0f )
	{
		// apply studiomodel scale (clamp scale to prevent too big sizes on some HL maps)
		scale = Vector( RI->currententity->curstate.scale, RI->currententity->curstate.scale, RI->currententity->curstate.scale );
	}

	// build the rotation matrix
	m_pModelInstance->m_protationmatrix = matrix3x4( origin, angles, scale );

	// TF (P11g): the view model is always mirrored
	if( RI->currententity == GET_VIEWMODEL() && tf_viewmodel::kMirrored )
	{
		// inverse the right vector
		m_pModelInstance->m_protationmatrix.SetRight( -m_pModelInstance->m_protationmatrix.GetRight() );
	}

	// P13p: a weapon lying in the world: the p_ model, posed for the hand, is laid on the floor by its ground row (item frame); the origin (and so the lighting) stays on the floor
	{
		float gofs[3], gang[3];
		if( TF_GroundWeapon_GetPlacement( RI->currententity, gofs, gang ))
			m_pModelInstance->m_protationmatrix = m_pModelInstance->m_protationmatrix.ConcatTransforms( matrix3x4( Vector( gofs[0], gofs[1], gofs[2] ), Vector( gang[0], gang[1], gang[2] ), Vector( 1.0f, 1.0f, 1.0f )));
	}

	StudioFxTransform( e, m_pModelInstance->m_protationmatrix );
}

/*
====================
StudioEstimateFrame

====================
*/
float CStudioModelRenderer :: StudioEstimateFrame( mstudioseqdesc_t *pseqdesc )
{
	int numframes = m_boneSetup.LocalMaxFrame( RI->currententity->curstate.sequence );
	double fps = m_boneSetup.LocalFPS( RI->currententity->curstate.sequence );
	double dfdt = 0, f = 0;

	if( !m_fShootDecal && tr.time >= RI->currententity->curstate.animtime )
		dfdt = (tr.time - RI->currententity->curstate.animtime) * RI->currententity->curstate.framerate * fps;

	if( numframes > 1 )
		f = (RI->currententity->curstate.frame * numframes) / 256.0;

	f += dfdt;

	if( pseqdesc->flags & STUDIO_LOOPING ) 
	{
		if( numframes > 1 )
		{
			f -= (int)(f / numframes) * numframes;
		}

		if( f < 0.0 ) 
		{
			f += numframes;
		}
	}
	else 
	{
		if( f >= numframes ) 
		{
			f = numframes;
		}

		if( f < 0.0 ) 
		{
			f = 0.0;
		}
	}

	return f;
}

/*
====================
StudioEstimateFrame

====================
*/
float CStudioModelRenderer :: StudioEstimateGaitFrame( mstudioseqdesc_t *pseqdesc )
{
	double f;
	cl_entity_t *e = RI->currententity;
	int numframes = m_boneSetup.LocalMaxFrame( e->curstate.gaitsequence );
	float t = StudioEstimateInterpolant();
	float currGaitFrame = e->curstate.fuser1;
	float &lastGaitFrame = m_pModelInstance->lerp.lastgaitframe;
	float &prevGaitFrame = m_pModelInstance->lerp.prevgaitframe;

	if (numframes > 1)
	{
		if (fabsf(currGaitFrame - lastGaitFrame) > 0.001) {
			prevGaitFrame = lastGaitFrame;
		}

		float normCurrFrame = currGaitFrame / (float)numframes;
		float normPrevFrame = prevGaitFrame / (float)numframes;
		f = LoopingLerp(t, normPrevFrame, normCurrFrame) * numframes;
		lastGaitFrame = currGaitFrame;
	}
	else {
		f = 0.0;
	}

	if( pseqdesc->flags & STUDIO_LOOPING ) 
	{
		if( numframes > 1 )
		{
			f -= (int)(f / numframes) * numframes;
		}

		if( f < 0.0 ) 
		{
			f += numframes;
		}
	}
	else 
	{
		if( f >= numframes - 1.001 ) 
		{
			f = numframes - 1.001;
		}

		if( f < 0.0 ) 
		{
			f = 0.0;
		}
	}

	return f;
}

/*
====================
StudioEstimateInterpolant

====================
*/
float CStudioModelRenderer :: StudioEstimateInterpolant()
{
	cl_entity_t *e = RI->currententity;
	double dadt = 1.0;
	const double interval = 0.1; // animtime update interval is always fixed and equals 0.1 sec

	if (!m_fShootDecal && (e->curstate.animtime >= e->latched.prevanimtime + 0.01f))
	{
		dadt = (tr.time - e->curstate.animtime) / interval;
		dadt = bound(0.0, dadt, 2.0); // allow value to be above 1.0 for extrapolation in case of update didn't came in time
	}
	return static_cast<float>(dadt);
}

/*
====================
StudioInterpolatePoseParams

====================
*/
void CStudioModelRenderer :: StudioInterpolatePoseParams( cl_entity_t *e, float dadt )
{
	if( !m_boneSetup.CountPoseParameters( ))
	{
		// interpolate blends
		m_pModelInstance->m_poseparameter[0] = (e->curstate.blending[0] * dadt + e->latched.prevblending[0] * (1.0f - dadt)) / 255.0f;
		m_pModelInstance->m_poseparameter[1] = (e->curstate.blending[1] * dadt + e->latched.prevblending[1] * (1.0f - dadt)) / 255.0f;
	}
	else
	{
		m_pModelInstance->m_poseparameter[0] = (e->curstate.vuser1[0] * dadt + m_pModelInstance->m_oldposeparams[0] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[1] = (e->curstate.vuser1[1] * dadt + m_pModelInstance->m_oldposeparams[1] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[2] = (e->curstate.vuser1[2] * dadt + m_pModelInstance->m_oldposeparams[2] * (1.0f - dadt));

		m_pModelInstance->m_poseparameter[3] = (e->curstate.vuser2[0] * dadt + m_pModelInstance->m_oldposeparams[3] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[4] = (e->curstate.vuser2[1] * dadt + m_pModelInstance->m_oldposeparams[4] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[5] = (e->curstate.vuser2[2] * dadt + m_pModelInstance->m_oldposeparams[5] * (1.0f - dadt));

		m_pModelInstance->m_poseparameter[6] = (e->curstate.vuser3[0] * dadt + m_pModelInstance->m_oldposeparams[6] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[7] = (e->curstate.vuser3[1] * dadt + m_pModelInstance->m_oldposeparams[7] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[8] = (e->curstate.vuser3[2] * dadt + m_pModelInstance->m_oldposeparams[8] * (1.0f - dadt));

		m_pModelInstance->m_poseparameter[ 9] = (e->curstate.vuser4[0] * dadt + m_pModelInstance->m_oldposeparams[ 9] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[10] = (e->curstate.vuser4[1] * dadt + m_pModelInstance->m_oldposeparams[10] * (1.0f - dadt));
		m_pModelInstance->m_poseparameter[11] = (e->curstate.vuser4[2] * dadt + m_pModelInstance->m_oldposeparams[11] * (1.0f - dadt));
	}
}

/*
====================
StudioInterpolateControllers

====================
*/
void CStudioModelRenderer :: StudioInterpolateControllers( cl_entity_t *e, float dadt )
{
	mstudiobonecontroller_t *pbonecontroller = (mstudiobonecontroller_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bonecontrollerindex);

	// interpolate controllers
	for( int j = 0; j < m_pStudioHeader->numbonecontrollers; j++ )
	{
		int i = pbonecontroller[j].index;
		float value;

		if( i <= 3 )
		{
			// check for 360% wrapping
			if( FBitSet( pbonecontroller[j].type, STUDIO_RLOOP ))
			{
				if( abs( e->curstate.controller[i] - e->latched.prevcontroller[i] ) > 128 )
				{
					int a = (e->curstate.controller[j] + 128) % 256;
					int b = (e->latched.prevcontroller[j] + 128) % 256;
					value = ((a * dadt) + (b * (1.0f - dadt)) - 128);
				}
				else 
				{
					value = ((e->curstate.controller[i] * dadt + (e->latched.prevcontroller[i]) * (1.0f - dadt)));
				}
			}
			else 
			{
				value = (e->curstate.controller[i] * dadt + e->latched.prevcontroller[i] * (1.0 - dadt));
			}
			m_pModelInstance->m_controller[i] = bound( 0, Q_rint( value ), 255 );
		}
	}
}

/*
====================
StudioGetAnim

====================
*/
mstudioanim_t *CStudioModelRenderer :: StudioGetAnim( model_t *pModel, mstudioseqdesc_t *pseqdesc )
{
	mstudioseqgroup_t *pseqgroup;
	cache_user_t *paSequences;

	pseqgroup = (mstudioseqgroup_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqgroupindex) + pseqdesc->seqgroup;

	if( pseqdesc->seqgroup == 0 )
		return (mstudioanim_t *)((byte *)m_pStudioHeader + pseqgroup->data + pseqdesc->animindex);

	paSequences = (cache_user_t *)pModel->submodels;

	if( paSequences == NULL )
	{
		paSequences = (cache_user_t *)IEngineStudio.Mem_Calloc( MAXSTUDIOGROUPS, sizeof( cache_user_t ));
		pModel->submodels = (dmodel_t *)paSequences;
	}

	// check for already loaded
	if( !IEngineStudio.Cache_Check(( struct cache_user_s *)&(paSequences[pseqdesc->seqgroup] )))
	{
		char filepath[128], modelpath[128], modelname[64];

		COM_FileBase( pModel->name, modelname );
		COM_ExtractFilePath( pModel->name, modelpath );

		// NOTE: here we build real sub-animation filename because stupid user may rename model without recompile
		Q_snprintf( filepath, sizeof( filepath ), "%s/%s%i%i.mdl", modelpath, modelname, pseqdesc->seqgroup / 10, pseqdesc->seqgroup % 10 );

		ALERT( at_console, "loading: %s\n", filepath );
		IEngineStudio.LoadCacheFile( filepath, (struct cache_user_s *)&paSequences[pseqdesc->seqgroup] );			
	}

	return (mstudioanim_t *)((byte *)paSequences[pseqdesc->seqgroup].data + pseqdesc->animindex);
}

/*
====================
Studio_FxTransform

====================
*/
void CStudioModelRenderer :: StudioFxTransform( cl_entity_t *ent, matrix3x4 &transform )
{
	switch( ent->curstate.renderfx )
	{
	case kRenderFxDistort:
	case kRenderFxHologram:
		if( RANDOM_LONG( 0, 49 ) == 0 )
		{
			// choose between x & z
			switch( RANDOM_LONG( 0, 1 ))
			{
			case 0:
				transform.SetForward( transform.GetForward() * RANDOM_FLOAT( 1.0f, 1.484f ));
				break; 
			case 1:
				transform.SetUp( transform.GetUp() * RANDOM_FLOAT( 1.0f, 1.484f ));
				break;
			}
		}
		else if( RANDOM_LONG( 0, 49 ) == 0 )
		{
			transform[3][RANDOM_LONG( 0, 2 )] += RANDOM_FLOAT( -10.0f, 10.0f );
		}
		break;
	case kRenderFxExplode:
		{
			float scale = 1.0f + ( tr.time - ent->curstate.animtime ) * 10.0f;
			if( scale > 2 ) scale = 2; // don't blow up more than 200%
			transform.SetRight( transform.GetRight() * scale );
		}
		break;
	}
}

void CStudioModelRenderer :: BlendSequence( Vector pos[], Vector4D q[], mstudioblendseq_t *pseqblend )
{
	float m_flGaitBoneWeights[MAXSTUDIOBONES];
	CIKContext *pIK = NULL;

	// to prevent division by zero
	if( pseqblend->fadeout <= 0.0f )
		pseqblend->fadeout = 0.2f;

	if( m_boneSetup.GetNumIKChains( ))
		pIK = &m_pModelInstance->m_ik;

	if( pseqblend->blendtime && ( pseqblend->blendtime + pseqblend->fadeout > tr.time ) && ( pseqblend->sequence < m_pStudioHeader->numseq ))
	{
		float	s = 1.0f - (tr.time - pseqblend->blendtime) / pseqblend->fadeout;

		if( s > 0 && s <= 1.0 )
		{
			// do a nice spline curve
			s = 3.0f * s * s - 2.0f * s * s * s;
		}
		else if( s > 1.0f )
		{
			// Shouldn't happen, but maybe curtime is behind animtime?
			s = 1.0f;
		}

		{
			// P13h: the gait blend keeps the gait weights; an upper-body blend on a player never touches the legs (tf_gait::BlendWeights)
			mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
			float gait[MAXSTUDIOBONES];

			tf_gait::BuildGaitWeights( pbones, m_pStudioHeader->numbones, gait, RI->currententity->player ? 1.0f : TF_NpcGaitRootWeight( ));	// P14n: an NPC legs layer keeps the root of the main sequence
			if( tf_gait::BlendWeights( pseqblend->gaitseq, RI->currententity->curstate.gaitsequence != 0, gait, m_pStudioHeader->numbones, m_flGaitBoneWeights ))
				m_boneSetup.SetBoneWeights( m_flGaitBoneWeights );
		}

		m_boneSetup.AccumulatePose( pIK, pos, q, pseqblend->sequence, pseqblend->cycle, s );
		m_boneSetup.SetBoneWeights( NULL ); // back to default rules
	}
}

//-----------------------------------------------------------------------------
// Purpose: update latched IK contacts if they're in a moving reference frame.
//-----------------------------------------------------------------------------
void CStudioModelRenderer :: UpdateIKLocks( CIKContext *pIK )
{
	if( !pIK ) return;

	int targetCount = pIK->m_target.Count();

	if( targetCount == 0 )
		return;

	for( int i = 0; i < targetCount; i++ )
	{
		CIKTarget *pTarget = &pIK->m_target[i];

		if( !pTarget->IsActive( ))
			continue;

		if( pTarget->GetOwner() != -1 )
		{
			cl_entity_t *pOwner = GET_ENTITY( pTarget->GetOwner() );

			if( pOwner != NULL )
			{
				pTarget->UpdateOwner( pOwner->index, pOwner->origin, pOwner->angles );
			}				
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Find the ground or external attachment points needed by IK rules
//-----------------------------------------------------------------------------
void CStudioModelRenderer :: CalculateIKLocks( CIKContext *pIK )
{
	if( !pIK ) return;

	int targetCount = pIK->m_target.Count();

	if( targetCount == 0 )
		return;

	Vector up = Vector( 0.0f, 0.0f, 1.0f );
	// FIXME: check number of slots?
	float minHeight = FLT_MAX;
	float maxHeight = -FLT_MAX;

	for( int i = 0, j = 0; i < targetCount; i++ )
	{
		pmtrace_t *trace;
		CIKTarget *pTarget = &pIK->m_target[i];
		float flDist = pTarget->est.radius;

		if( !pTarget->IsActive( ))
			continue;

		switch( pTarget->type )
		{
		case IK_GROUND:
			{
				Vector estGround;
				Vector p1, p2;

				// adjust ground to original ground position
				estGround = (pTarget->est.pos - StudioGetOrigin());
				estGround = estGround - (estGround * up) * up;
				estGround = StudioGetOrigin() + estGround + pTarget->est.floor * up;

				p1 = estGround + up * pTarget->est.height;
				p2 = estGround - up * pTarget->est.height;
				float r = Q_max( pTarget->est.radius, 1 );

				Vector mins = Vector( -r, -r, 0.0f );
				Vector maxs = Vector(  r,  r, r * 2.0f );

				// don't IK to other characters
				gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
				gEngfuncs.pEventAPI->EV_PushTraceBounds( 2, mins, maxs );
				trace = gEngfuncs.pEventAPI->EV_VisTraceLine( p1, p2, PM_STUDIO_IGNORE );
				physent_t *ve = gEngfuncs.pEventAPI->EV_GetVisent( trace->ent );
				cl_entity_t *m_pGround = (ve) ? GET_ENTITY( ve->info ) : NULL;
				gEngfuncs.pEventAPI->EV_PopTraceBounds();

				if( m_pGround != NULL && m_pGround->curstate.movetype == MOVETYPE_PUSH )
				{
					pTarget->SetOwner( m_pGround->index, m_pGround->origin, m_pGround->angles );
				}
				else
				{
					pTarget->ClearOwner();
				}

				if( trace->startsolid )
				{
					// trace from back towards hip
					Vector tmp = (estGround - pTarget->trace.closest).Normalize();

					p1 = estGround - tmp * pTarget->est.height;
					p2 = estGround;
					mins = Vector( -r, -r, 0.0f );
					maxs = Vector(  r,  r, 1.0f );

					gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
					gEngfuncs.pEventAPI->EV_PushTraceBounds( 2, mins, maxs );
					trace = gEngfuncs.pEventAPI->EV_VisTraceLine( p1, p2, PM_STUDIO_IGNORE );
					ve = gEngfuncs.pEventAPI->EV_GetVisent( trace->ent );
					m_pGround = (ve) ? GET_ENTITY( ve->info ) : NULL;
					gEngfuncs.pEventAPI->EV_PopTraceBounds();

					if( !trace->startsolid )
					{
						p1 = trace->endpos;
						p2 = p1 - up * pTarget->est.height;

						gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
						trace = gEngfuncs.pEventAPI->EV_VisTraceLine( p1, p2, PM_STUDIO_IGNORE );
						ve = gEngfuncs.pEventAPI->EV_GetVisent( trace->ent );
						m_pGround = (ve) ? GET_ENTITY( ve->info ) : NULL;
					}
				}

				if( !trace->startsolid )
				{
					if( m_pGround == GET_ENTITY( 0 ))
					{
						// clamp normal to 33 degrees
						const float limit = 0.832;
						float dot = DotProduct( trace->plane.normal, up );

						if( dot < limit )
						{
							ASSERT( dot >= 0 );
							// subtract out up component
							Vector diff = trace->plane.normal - up * dot;
							// scale remainder such that it and the up vector are a unit vector
							float d = sqrt(( 1.0f - limit * limit ) / DotProduct( diff, diff ) );
							trace->plane.normal = up * limit + d * diff;
						}

						// FIXME: this is wrong with respect to contact position and actual ankle offset
						pTarget->SetPosWithNormalOffset( trace->endpos, trace->plane.normal );
						pTarget->SetNormal( trace->plane.normal );
						pTarget->SetOnWorld( true );

						// only do this on forward tracking or commited IK ground rules
						if( pTarget->est.release < 0.1f )
						{
							// keep track of ground height
							float offset = DotProduct( pTarget->est.pos, up );

							if( minHeight > offset )
								minHeight = offset;
							if( maxHeight < offset )
								maxHeight = offset;
						}
						// FIXME: if we don't drop legs, running down hills looks horrible
						/*
						if (DotProduct( pTarget->est.pos, up ) < DotProduct( estGround, up ))
						{
							pTarget->est.pos = estGround;
						}
						*/
					}
					else if( m_pGround != NULL )
					{
						pTarget->SetPos( trace->endpos );
						pTarget->SetAngles( StudioGetAngles() );

						// only do this on forward tracking or commited IK ground rules
						if( pTarget->est.release < 0.1f )
						{
							float offset = DotProduct( pTarget->est.pos, up );

							if( minHeight > offset )
								minHeight = offset;

							if( maxHeight < offset )
								maxHeight = offset;
						}
						// FIXME: if we don't drop legs, running down hills looks horrible
						/*
						if (DotProduct( pTarget->est.pos, up ) < DotProduct( estGround, up ))
						{
							pTarget->est.pos = estGround;
						}
						*/
					}
					else
					{
						pTarget->IKFailed();
					}
				}
				else
				{
					if( m_pGround != GET_ENTITY( 0 ))
					{
						pTarget->IKFailed( );
					}
					else
					{
						pTarget->SetPos( trace->endpos );
						pTarget->SetAngles( StudioGetAngles() );
						pTarget->SetOnWorld( true );
					}
				}
			}
			break;
		case IK_ATTACHMENT:
			flDist = pTarget->est.radius;
			for( j = 1; j < RENDER_GET_PARM( PARM_MAX_ENTITIES, 0 ); j++ )
			{
				cl_entity_t *m_pEntity = GET_ENTITY( j );
				float flRadius = 4096.0f; // (64.0f * 64.0f)

				if( !m_pEntity || m_pEntity->modelhandle == INVALID_HANDLE )
					continue;	// not a studiomodel or not in PVS

				ModelInstance_t *inst = &m_ModelInstances[m_pEntity->modelhandle];
				float distSquared = 0.0f, eorg;

				for( int k = 0; k < 3 && distSquared <= flRadius; k++ )
				{
					if( pTarget->est.pos[j] < inst->absmin[j] )
						eorg = pTarget->est.pos[j] - inst->absmin[j];
					else if( pTarget->est.pos[j] > inst->absmax[j] )
						eorg = pTarget->est.pos[j] - inst->absmax[j];
					else eorg = 0.0f;

					distSquared += eorg * eorg;
				}

				if( distSquared >= flRadius )
					continue;	// not in radius

				// Extract the bone index from the name
				if( pTarget->offset.attachmentIndex >= inst->numattachments )
					continue;

				// FIXME: how to validate a index?
				Vector origin = inst->attachment[pTarget->offset.attachmentIndex].origin;
				Vector angles = inst->attachment[pTarget->offset.attachmentIndex].angles;
				float d = (pTarget->est.pos - origin).Length();

				if( d >= flDist )
					continue;
				flDist = d;
				pTarget->SetPos( origin );
				pTarget->SetAngles( angles );
			}

			if( flDist >= pTarget->est.radius )
			{
				// no solution, disable ik rule
				pTarget->IKFailed( );
			}
			break;
		}
	}
}

/*
================
CheckBoneCache

validate cache
================
*/
bool CStudioModelRenderer :: CheckBoneCache( float f )
{
	if( !m_pModelInstance )
		return false;

	ModelInstance_t *inst = m_pModelInstance;	
	BoneCache_t *cache = &inst->bonecache;
	cl_entity_t *e = RI->currententity;

	if(( tr.time - inst->lighttimecheck ) > LIGHT_INTERP_UPDATE )
	{
		// shuffle states
		inst->oldlight = inst->newlight;
		inst->lighttimecheck = tr.time;
		inst->light_update = true;
	}

	// can't use cache if jiggle bones enabled, because it need to be updated every frame
	if (inst->m_pJiggleBones) {
		return false;
	}

	// external bones also need to be updated every frame
	if (m_pModelInstance->m_bExternalBones) {
		return false; 
	}

	// no cache for local player
	if( RP_LOCALCLIENT( RI->currententity ) && !FBitSet( RI->params, RP_THIRDPERSON ))
		return false;

	bool pos_valid = (cache->transform == inst->m_protationmatrix) ? true : false;
	bool param_valid = !memcmp( cache->poseparam, inst->m_poseparameter, sizeof( float ) * MAXSTUDIOPOSEPARAM );

	// make sure what all cached values are unchanged
	if( cache->frame == f && cache->sequence == e->curstate.sequence && pos_valid && !memcmp( cache->blending, e->curstate.blending, 2 )
	&& !memcmp( cache->controller, e->curstate.controller, 4 ) && cache->mouthopen == e->mouth.mouthopen && param_valid )
	{
		if( cache->gaitsequence == e->curstate.gaitsequence && cache->gaitframe == e->curstate.fuser1 )
			return true;
	}

	// time to check cubemaps
	if( cache->transform.GetOrigin() != inst->m_protationmatrix.GetOrigin() )
	{
		// search for center of bbox
		Vector pos = ( inst->absmin + inst->absmax ) * 0.5f;
		CL_FindTwoNearestCubeMap( pos, &inst->cubemap[0], &inst->cubemap[1] );

		float dist0 = ( inst->cubemap[0]->origin - pos ).Length();
		float dist1 = ( inst->cubemap[1]->origin - pos ).Length();
		inst->lerpFactor = dist0 / (dist0 + dist1);
	}

	// save rotationmatrix to GL-style array
	inst->m_protationmatrix.CopyToArray( inst->m_glmatrix );

	// update bonecache
	cache->frame = f;
	cache->mouthopen = e->mouth.mouthopen;
	cache->sequence = e->curstate.sequence;
	cache->transform = inst->m_protationmatrix;
	memcpy( cache->blending, e->curstate.blending, 2 );
	memcpy( cache->controller, e->curstate.controller, 4 );
	memcpy( cache->poseparam, inst->m_poseparameter, sizeof( float ) * MAXSTUDIOPOSEPARAM );
	cache->gaitsequence = e->curstate.gaitsequence;
	cache->gaitframe = e->curstate.fuser1;

	// P14r: a pose that includes a fading blend of the previous sequence depends on the time, not only on the cached values: a body drawn for the first time inside the 0.2 s blend
	// (a corpse first seen after its death, frozen on its last frame) would keep the blend pose in the cache for ever (a standing body). Such a pose is never reused.
	for( int i = 0; i < MAX_SEQBLENDS; i++ )
	{
		const mstudioblendseq_t &sb = inst->m_seqblend[i];
		if( sb.blendtime && sb.blendtime + sb.fadeout > tr.time )
		{
			cache->frame = -1.0e9f;
			break;
		}
	}

	return false;
}

void CStudioModelRenderer :: StudioSetBonesExternal( const cl_entity_t *ent, const Vector pos[], const Radian ang[] )
{
	RI->currententity = (cl_entity_t *)ent;
	RI->currentmodel = ent->model;

	if (!RI->currentmodel)
		return;

	// setup global pointers
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata(RI->currentmodel);

	// aliasmodel instead of studio?
	if (!m_pStudioHeader)
		return;

	if (RI->currententity->modelhandle == INVALID_HANDLE)
		return; // out of memory ?

	m_pModelInstance = &m_ModelInstances[RI->currententity->modelhandle];

	for (int i = 0; i < m_pStudioHeader->numbones; i++)
	{
		m_pModelInstance->m_externalBonesAngles[i] = ang[i];
		m_pModelInstance->m_externalBonesOrigin[i] = pos[i];
	}

	m_pModelInstance->m_flLastExternalBonesUpdate = tr.time + 0.1f;
	m_pModelInstance->m_bExternalBones = true;
}

void CStudioModelRenderer :: StudioCalcBonesExternal( Vector pos[], Vector4D q[] )
{
	if (!m_pModelInstance->m_bExternalBones)
		return;

	for (int i = 0; i < m_pStudioHeader->numbones; i++)
	{
		q[i] = m_pModelInstance->m_externalBonesAngles[i];
		pos[i] = m_pModelInstance->m_externalBonesOrigin[i];
	}

	// update is expired, reset extenal bones status
	if (tr.time > m_pModelInstance->m_flLastExternalBonesUpdate) {
		m_pModelInstance->m_bExternalBones = false;
	}
}

/*
====================
StudioSetupBones

====================
*/
void CStudioModelRenderer :: StudioSetupBones( void )
{
	float		adj[MAXSTUDIOCONTROLLERS];
	cl_entity_t	*e = RI->currententity;	// for more readability
	CIKContext	*pIK = NULL;
	mstudioboneinfo_t	*pboneinfo;
	mstudioseqdesc_t	*pseqdesc;
	matrix3x4		bonematrix;
	mstudiobone_t	*pbones;

	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];

	if( e->curstate.sequence < 0 || e->curstate.sequence >= m_pStudioHeader->numseq ) 
	{
		int sequence = (short)e->curstate.sequence;
		ALERT( at_aiconsole, "StudioSetupBones: sequence %i/%i out of range for model %s\n",
		sequence, m_pStudioHeader->numseq, RI->currentmodel->name );
		e->curstate.sequence = 0;
    }

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.sequence;
	float f = StudioEstimateFrame( pseqdesc );
	float dadt = StudioEstimateInterpolant();
	
	StudioInterpolatePoseParams( e, dadt );

	if( CheckBoneCache( f )) 
		return; // using a cached bones no need transformations

	if( m_boneSetup.GetNumIKChains( ))
	{
		if( FBitSet( e->curstate.effects, EF_NOINTERP ))
			m_pModelInstance->m_ik.ClearTargets();
		m_pModelInstance->m_ik.Init( &m_boneSetup, StudioGetAngles(), StudioGetOrigin(), tr.time, tr.realframecount );
		pIK = &m_pModelInstance->m_ik;
	}

	float cycle = f / m_boneSetup.LocalMaxFrame( e->curstate.sequence );
	StudioInterpolateControllers( e, dadt );

	m_boneSetup.InitPose( pos, q );
	m_boneSetup.UpdateRealTime( tr.time );
	if( CVAR_TO_BOOL( m_pCvarCompatible ))
		m_boneSetup.CalcBoneAdj( adj, m_pModelInstance->m_controller, e->mouth.mouthopen );
	m_boneSetup.AccumulatePose( pIK, pos, q, e->curstate.sequence, cycle, 1.0 );
	m_pModelInstance->lerp.frame = f;
	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	pboneinfo = (mstudioboneinfo_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex + m_pStudioHeader->numbones * sizeof( mstudiobone_t ));

	if( e->curstate.gaitsequence < 0 || e->curstate.gaitsequence >= m_pStudioHeader->numseq ) 
		e->curstate.gaitsequence = 0;

	// calc gait animation
	if( e->curstate.gaitsequence != 0 )
	{
		float m_flGaitBoneWeights[MAXSTUDIOBONES];

		tf_gait::BuildGaitWeights( pbones, m_pStudioHeader->numbones, m_flGaitBoneWeights, e->player ? 1.0f : TF_NpcGaitRootWeight( ));	// P13h: by ancestry, not by bone order (the Bomb bone is upper body)

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.gaitsequence;
		f = StudioEstimateGaitFrame( pseqdesc );

		// convert gaitframe to cycle
		cycle = f / m_boneSetup.LocalMaxFrame( e->curstate.gaitsequence );

		m_boneSetup.SetBoneWeights( m_flGaitBoneWeights ); // install weightlist for gait sequence
		m_boneSetup.AccumulatePose( pIK, pos, q, e->curstate.gaitsequence, cycle, 1.0 );
		m_boneSetup.SetBoneWeights( NULL ); // back to default rules
		m_pModelInstance->lerp.gaitframe = f;
	}

	// run blends from previous sequences
	for( int i = 0; i < MAX_SEQBLENDS; i++ )
		BlendSequence( pos, q, &m_pModelInstance->m_seqblend[i] );

	CIKContext auto_ik;
	auto_ik.Init( &m_boneSetup, StudioGetAngles(), StudioGetOrigin(), 0.0f, 0 );
	m_boneSetup.CalcAutoplaySequences( &auto_ik, pos, q );
	if( !CVAR_TO_BOOL( m_pCvarCompatible ))
		m_boneSetup.CalcBoneAdj( pos, q, m_pModelInstance->m_controller, e->mouth.mouthopen );

	byte	boneComputed[MAXSTUDIOBONES];

	memset( boneComputed, 0, sizeof( boneComputed ));

	// don't calculate IK on ragdolls
	if( pIK != NULL )
	{
		UpdateIKLocks( pIK );
		pIK->UpdateTargets( pos, q, m_pModelInstance->m_pbones, boneComputed );
		CalculateIKLocks( pIK );
		pIK->SolveDependencies( pos, q, m_pModelInstance->m_pbones, boneComputed );
	}

	StudioCalcBonesExternal( pos, q );

	for( int i = 0; i < m_pStudioHeader->numbones; i++ ) 
	{
		// animate all non-simulated bones
		if( CalcProceduralBone( m_pStudioHeader, i, m_pModelInstance->m_pbones ))
			continue;

		// initialize bonematrix
		bonematrix = matrix3x4( pos[i], q[i] );

		if( FBitSet( pbones[i].flags, BONE_JIGGLE_PROCEDURAL ) && FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEINFO ))
		{
			// Physics-based "jiggle" bone
			// Bone is assumed to be along the Z axis
			// Pitch around X, yaw around Y

			// compute desired bone orientation
			matrix3x4 goalMX;

			if (pbones[i].parent == -1) {
				goalMX = m_pModelInstance->m_protationmatrix.ConcatTransforms(bonematrix);
			}
			else {
				goalMX = m_pModelInstance->m_pbones[pbones[i].parent].ConcatTransforms(bonematrix);
			}

			// get jiggle properties from QC data
			mstudiojigglebone_t *jiggleInfo = (mstudiojigglebone_t *)((byte *)m_pStudioHeader + pboneinfo[i].procindex);
			if (!m_pModelInstance->m_pJiggleBones) {
				m_pModelInstance->m_pJiggleBones = new CJiggleBones;
			}

			// do jiggle physics
			if (pboneinfo[i].proctype == STUDIO_PROC_JIGGLE) {
				m_pModelInstance->m_pJiggleBones->BuildJiggleTransformations(i, tr.time, jiggleInfo, goalMX, m_pModelInstance->m_pbones[i]);
			}
			else {
				m_pModelInstance->m_pbones[i] = goalMX; // fallback
			}
		}
		else
		{
			if (pbones[i].parent == -1) {
				m_pModelInstance->m_pbones[i] = m_pModelInstance->m_protationmatrix.ConcatTransforms(bonematrix);
			}
			else {
				m_pModelInstance->m_pbones[i] = m_pModelInstance->m_pbones[pbones[i].parent].ConcatTransforms(bonematrix);
			}
		}
	}

	// convert bones into compacted GLSL array
	mposetobone_t *m = m_pModelInstance->m_pModel->poseToBone;
	bool has_boneweights = FBitSet(m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS) != 0;
	if (has_boneweights)
	{
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			matrix3x4 out = m_pModelInstance->m_pbones[i].ConcatTransforms( m->posetobone[i] );
			out.CopyToArray4x3( &m_pModelInstance->m_glstudiobones[i*3] );
			m_pModelInstance->m_studioquat[i] = out.GetQuaternion();
			m_pModelInstance->m_studiopos[i] = out.GetOrigin();
		}
	}
	else
	{
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			m_pModelInstance->m_pbones[i].CopyToArray4x3( &m_pModelInstance->m_glstudiobones[i*3] );
			m_pModelInstance->m_studioquat[i] = m_pModelInstance->m_pbones[i].GetQuaternion();
			m_pModelInstance->m_studiopos[i] = m_pModelInstance->m_pbones[i].GetOrigin();
		}
	}
}

#ifdef TF_DEV_TESTS
/*
====================
TfHitboxNote (P15ct.9)

the world centres of the hit boxes of the remote player just posed (tf_dev_hitbox_shotlog), and the shared pose rule against the renderer's own bones (tf_dev_hitbox_drawncheck)
====================
*/
void CStudioModelRenderer :: TfHitboxNote( void )
{
	cl_entity_t *e = RI->currententity;
	if( !e || e->index < 1 || e->index > 32 || e == gEngfuncs.GetLocalPlayer( ) || !m_pModelInstance )
		return;
	tf_hitbox_drawn::Note( e->index, m_pStudioHeader, m_pModelInstance->m_pbones, fabsf( m_flTfStairIn - e->origin[2] ));
	if( !tf_hitbox_drawn::DrawnCheckOn( ) || e->curstate.renderfx == kRenderFxDeadPlayer )
		return;
	static CStudioBoneSetup bs;
	static matrix3x4 world[MAXSTUDIOBONES];
	tf_drawn_pose::Inputs in;
	memset( &in, 0, sizeof( in ));
	in.sequence = e->curstate.sequence;
	in.cycle = m_pModelInstance->lerp.frame / m_boneSetup.LocalMaxFrame( in.sequence );
	in.gaitSequence = e->curstate.gaitsequence;
	if( in.gaitSequence )
		in.gaitCycle = m_pModelInstance->lerp.gaitframe / m_boneSetup.LocalMaxFrame( in.gaitSequence );
	for( int i = 0; i < MAXSTUDIOPOSEPARAM; i++ ) in.poseParams[i] = m_pModelInstance->m_poseparameter[i];
	for( int i = 0; i < 4; i++ ) in.controllers[i] = m_pModelInstance->m_controller[i];
	for( int i = 0; i < MAX_SEQBLENDS && in.blendCount < tf_drawn_pose::kMaxBlends; i++ )
	{
		const mstudioblendseq_t &b = m_pModelInstance->m_seqblend[i];
		float fade = b.fadeout <= 0.0f ? 0.2f : b.fadeout;
		if( !b.blendtime || b.blendtime + fade <= tr.time || b.sequence >= m_pStudioHeader->numseq )
			continue;
		float s = 1.0f - ( tr.time - b.blendtime ) / fade;
		if( s > 0.0f && s <= 1.0f ) s = 3.0f * s * s - 2.0f * s * s * s;
		else if( s > 1.0f ) s = 1.0f;
		else continue;
		tf_drawn_pose::SeqBlend &o = in.blends[in.blendCount++];
		o.sequence = b.sequence; o.cycle = b.cycle; o.weight = s; o.gaitSeq = b.gaitseq;
	}
	const Vector org = StudioGetOrigin(), ang = StudioGetAngles();
	in.origin[0] = org.x; in.origin[1] = org.y; in.origin[2] = org.z;
	in.angles[0] = 0.0f; in.angles[1] = ang.y; in.angles[2] = ang.z;
	if( !tf_drawn_pose::Build( m_pStudioHeader, bs, in, world, MAXSTUDIOBONES ))
		return;
	float maxDiff = 0.0f;
	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		const Vector d = world[i].GetOrigin() - m_pModelInstance->m_pbones[i].GetOrigin();
		if( d.Length() > maxDiff ) maxDiff = d.Length();
	}
	char name[64];
	COM_FileBase( RI->currentmodel->name, name );
	tf_hitbox_drawn::ReportCheck( e->index, name, maxDiff );
}
#endif

// P15p B: one TFWPOSE line per player when the hand pose changes (developer 2)
static void TF_LogHandPose( cl_entity_t *e, int seq )
{
	static int s_last[65];
	if( !e || !e->player || e->index < 0 || e->index > 64 || s_last[e->index] == seq + 1 )
		return;
	s_last[e->index] = seq + 1;
	ALERT( at_aiconsole, "TFWPOSE p=%d hand=%d seq=%d\n", e->index, tf_weapon_pose::HandEmpty( tf_weapon_pose::PoseBitsOf( e->curstate.playerclass )) ? 1 : 0, seq );
}

/*
====================
StudioMergeBones

====================
*/
void CStudioModelRenderer :: StudioMergeBones( matrix3x4 &transform, matrix3x4 bones[], matrix3x4 cached_bones[], model_t *pModel, model_t *pParentModel )
{
	matrix3x4		bonematrix;
	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];
	float		poseparams[MAXSTUDIOPOSEPARAM];
	int		sequence = RI->currententity->curstate.sequence;
	model_t		*oldmodel = RI->currentmodel;
	studiohdr_t	*oldheader = m_pStudioHeader;
	bool		weapon_model = false;

	ASSERT( pModel != NULL && pModel->type == mod_studio );
	ASSERT( pParentModel != NULL && pParentModel->type == mod_studio );

	RI->currentmodel = pModel;
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( RI->currentmodel );

	// tell the bonesetup about current model
	m_boneSetup.SetStudioPointers( m_pStudioHeader, poseparams ); // don't touch original parameters
	m_boneSetup.CalcDefaultPoseParameters( poseparams ); // just to have something valid here

	if( pModel == IEngineStudio.GetModelByIndex( RI->currententity->curstate.weaponmodel ))
		weapon_model = true;

	// P15p B: the p_ model shows idle (loaded) or idle_empty (empty) of the holder's real ammo state; a model without idle_empty and an NPC's weapon show sequence 0
	if( weapon_model )
	{
		sequence = tf_weapon_pose::HandSequence( m_pStudioHeader, RI->currententity->player, tf_weapon_pose::PoseBitsOf( RI->currententity->curstate.playerclass ));
		TF_LogHandPose( RI->currententity, sequence );
	}

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + sequence;
	float f = StudioEstimateFrame( pseqdesc );
	float cycle = f / m_boneSetup.LocalMaxFrame( sequence );

	m_boneSetup.InitPose( pos, q );
	m_boneSetup.AccumulatePose( NULL, pos, q, sequence, cycle, 1.0 );

	studiohdr_t *m_pParentHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( pParentModel );

	ASSERT( m_pParentHeader != NULL );

	mstudiobone_t *pchildbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	mstudiobone_t *pparentbones = (mstudiobone_t *)((byte *)m_pParentHeader + m_pParentHeader->boneindex);

	for( int i = 0; i < m_pStudioHeader->numbones; i++ ) 
	{
		int j;

		for( j = 0; j < m_pParentHeader->numbones; j++ )
		{
			// P14c: an NPC (not a player) keeps its own "flash" bone out of the match: the weapon hangs on its own flash offset from the hand,
			// not on the NPC model's (the Opposing Force soldier's flash sits where its own MP5 muzzle is)
			if( weapon_model && !RI->currententity->player && !Q_stricmp( pchildbones[i].name, "flash" ))
				continue;
			if( !Q_stricmp( pchildbones[i].name, pparentbones[j].name ))
			{
				bones[i] = cached_bones[j];
				break;
			}
		}

		if( j >= m_pParentHeader->numbones )
		{
			// initialize bonematrix
			bonematrix = matrix3x4( pos[i], q[i] );
			if( pchildbones[i].parent == -1 ) bones[i] = transform.ConcatTransforms( bonematrix ); 
			else bones[i] = bones[pchildbones[i].parent].ConcatTransforms( bonematrix );
		}
	}

	RI->currentmodel = oldmodel;
	m_pStudioHeader = oldheader;
	m_pStudioHeader = oldheader;

	// restore the bonesetup pointers
	m_boneSetup.SetStudioPointers( m_pStudioHeader, m_pModelInstance->m_poseparameter );
}

/*
====================
StudioCalcAttachments

====================
*/
void CStudioModelRenderer :: StudioCalcAttachments( matrix3x4 bones[] )
{
	if( RI->currententity->modelhandle == INVALID_HANDLE || !m_pModelInstance )
		return; // too early ?

	if( FBitSet( m_pModelInstance->info_flags, MF_ATTACHMENTS_DONE ))
		return; // already computed

	StudioAttachment_t *att = m_pModelInstance->attachment;
	mstudioattachment_t *pattachment;
	cl_entity_t *e = RI->currententity;

	// prevent to compute env_static bounds every frame
	if( FBitSet( e->curstate.iuser1, CF_STATIC_ENTITY ))
		SetBits( m_pModelInstance->info_flags, MF_ATTACHMENTS_DONE );

	if( m_pStudioHeader->numattachments <= 0 )
	{
		// clear attachments
		for( int i = 0; i < MAXSTUDIOATTACHMENTS; i++ )
		{
			if( i < 4 ) e->attachment[i] = StudioGetOrigin();
			att[i].angles = StudioGetAngles();
			att[i].origin = StudioGetOrigin();
		}
		return;
	}
	else if( m_pStudioHeader->numattachments > MAXSTUDIOATTACHMENTS )
	{
		m_pStudioHeader->numattachments = MAXSTUDIOATTACHMENTS; // reduce it
		ALERT( at_error, "Too many attachments on %s\n", e->model->name );
	}

	// calculate attachment points
	pattachment = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);

	for( int i = 0; i < m_pStudioHeader->numattachments; i++ )
	{
		matrix3x4 world = bones[pattachment[i].bone].ConcatTransforms( att[i].local );
		Vector p1 = bones[pattachment[i].bone].GetOrigin();

		att[i].origin = world.GetOrigin();
		att[i].angles = world.GetAngles();

		// merge attachments position for viewmodel
		if( m_iDrawModelType == DRAWSTUDIO_VIEWMODEL || m_iDrawModelType == DRAWSTUDIO_RUNEVENTS )
		{
			StudioFormatAttachment( att[i].origin );
			StudioFormatAttachment( p1 );
		}

		if( i < 4 ) e->attachment[i] = att[i].origin;
		att[i].dir = (att[i].origin - p1).Normalize(); // forward vec
	}

	// P11e: remember where the barrel tip is drawn, relative to the rendered view. The event rebuilds the point from the
	// current eye, so the tracer does not lag during a fast turn.
	if(( m_iDrawModelType == DRAWSTUDIO_VIEWMODEL || m_iDrawModelType == DRAWSTUDIO_RUNEVENTS ) && m_pStudioHeader->numattachments > 0 && e == GET_VIEWMODEL())
	{
		const Vector d = att[0].origin - GetVieworg();
		m_vmMuzzleRel = Vector( DotProduct( d, GetVForward()), DotProduct( d, GetVRight()), DotProduct( d, GetVUp()));
		m_vmMuzzleFrame = tr.realframecount;
		// P15ca.11: the first-person flash sprite follows attachment 0 of THIS frame's pose (a model on tf_muzzle_flash::UsesTipFallback: the drawn tip of this frame)
		if( m_trackTip )	// a first-person flash is alive: its sprite is moved to the drawn tip of THIS frame
		{
			Vector anchor = att[0].origin;
			if( StudioViewModelTip( anchor ))
				TF_VmFlash_Retarget( anchor );
			if( gEngfuncs.pfnGetCvarFloat( "tf_muzzle_debug" ) >= 3.0f )
			{
				const Vector dd = anchor - GetVieworg();
				ALERT( at_aiconsole, "TFMUZZLEPASS rf=%d pass=%d seq=%d anim=%.2f tiprel=(%.1f %.1f %.1f)\n", tr.realframecount, m_iDrawModelType, RI->currententity->curstate.sequence, RI->currententity->curstate.frame, DotProduct( dd, GetVForward()), DotProduct( dd, GetVRight()), DotProduct( dd, GetVUp()));
			}
			if( gEngfuncs.pfnGetCvarFloat( "tf_muzzle_debug" ) >= 3.0f && RI->currentmodel )
				ALERT( at_aiconsole, "TFMUZZLEFRAME %s seq=%d frame=%.1f att0-tip=%.1f\n", RI->currentmodel->name, RI->currententity->curstate.sequence, RI->currententity->curstate.frame, ( anchor - att[0].origin ).Length());
		}
		Vector tipPoint;
		if(( m_trackTip || m_trackTipTool || gEngfuncs.pfnGetCvarFloat( "tf_muzzle_debug" ) >= 2.0f ) && StudioViewModelTip( tipPoint ))
		{
			const Vector dt = tipPoint - GetVieworg();
			m_vmTipRel = Vector( DotProduct( dt, GetVForward()), DotProduct( dt, GetVRight()), DotProduct( dt, GetVUp()));
			m_vmTipFrame = tr.realframecount;
		}
	}

	if(( m_iDrawModelType == DRAWSTUDIO_VIEWMODEL || m_iDrawModelType == DRAWSTUDIO_RUNEVENTS ) && e == GET_VIEWMODEL())
		StudioCaptureViewModelCamera();
}

/*
====================
StudioCaptureViewModelCamera

P15r: the view model's camera bone (target_view) relative to the model root, read by r_view.cpp next frame to tilt the view (tf_view_tilt.h).
A model without the bone leaves no capture, so its view never tilts.
====================
*/
void CStudioModelRenderer :: StudioCaptureViewModelCamera( void )
{
	if( RI->currentmodel != m_vmCamModel )
	{
		m_vmCamModel = RI->currentmodel;
		m_vmCamBone = tf_view_tilt::FindCameraBone( m_pStudioHeader );
	}
	if( m_vmCamBone < 0 || m_vmCamBone >= m_pStudioHeader->numbones )
		return;

	m_vmCamTilt = tf_view_tilt::RelativeRotation( m_pModelInstance->m_protationmatrix, m_pModelInstance->m_pbones[m_vmCamBone] );
	m_vmCamTiltSeq = tf_view_tilt::IsTiltSequence( m_pStudioHeader, RI->currententity->curstate.sequence );
	m_vmCamFrame = tr.realframecount;
}

bool CStudioModelRenderer :: StudioGetViewModelMuzzleRel( Vector &rel, int &ageFrames ) const
{
	if( m_vmMuzzleFrame <= 0 )
	{
		ageFrames = -1;
		return false;
	}

	rel = m_vmMuzzleRel;
	ageFrames = tr.realframecount - m_vmMuzzleFrame;
	return true;
}

/*
====================
StudioViewModelTip

P13t: the third-party v_ models do not all put attachment 0 on the barrel tip, so the muzzle flash of the view model sits at the farthest mesh vertex along the view forward (the
barrel or its flash hider; the arms are behind). The vertices are skinned with the bones of this frame, so the point is the tip as drawn (mirror included), then formatted for the world
projection like the attachments.
====================
*/
bool CStudioModelRenderer :: StudioViewModelTip( Vector &tip, bool pick )
{
	static float verts[60000 * 3];

	if( !m_pStudioHeader || !m_pModelInstance || m_pStudioHeader->numbones <= 0 )
		return false;

	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	// P15bu.1: a bone-weighted model is skinned with its poseToBone, as it is drawn
	const int n = tf_back_fit::SkinFrame( m_pStudioHeader, m_pModelInstance->m_pbones, f, verts, 60000, -1, nullptr, m_pModelInstance->m_pModel ? m_pModelInstance->m_pModel->poseToBone : nullptr );
	if( n <= 0 )
		return false;

	// P15ca.12: the muzzle is followed as the SAME vertices from the frame of the shot: re-picking the farthest vertex every frame jumped to other geometry in the Serbu's recoil
	// (the retracted barrel is no longer the farthest point along the view, the pump area is: the flash jumped 14 u down to the hand). The vertices are picked at the event
	// (`pick`) or at the first frame a flash is alive, and kept until the flash ends.
	if( !pick && !m_tipVerts.empty() && m_tipVertsCount == n )
	{
		Vector s = g_vecZero;
		for( int i : m_tipVerts ) s += Vector( verts[i * 3], verts[i * 3 + 1], verts[i * 3 + 2] );
		Vector c = s * ( 1.0f / (float)m_tipVerts.size());
		StudioFormatAttachment( c );
		tip = c;
		return true;
	}

	const Vector org = GetVieworg(), fwd = GetVForward();
	float best = -1e30f;
	Vector bestPoint = g_vecZero;
	for( int i = 0; i < n; i++ )
	{
		const Vector p( verts[i * 3], verts[i * 3 + 1], verts[i * 3 + 2] );
		const float d = DotProduct( p - org, fwd );
		if( d > best ) { best = d; bestPoint = p; }
	}
	// P15ca.11: the centre of the muzzle face, not its lowest or highest vertex: the mean of the vertices within 0.6 u of the farthest depth (a flat muzzle face is a ring of vertices)
	Vector sum = g_vecZero;
	int count = 0;
	for( int i = 0; i < n; i++ )
	{
		const Vector p( verts[i * 3], verts[i * 3 + 1], verts[i * 3 + 2] );
		if( DotProduct( p - org, fwd ) >= best - 0.6f ) { sum += p; count++; }
	}
	if( count > 0 )
		bestPoint = sum * ( 1.0f / (float)count );
	if( pick || m_trackTip )
	{
		m_tipVerts.clear();
		m_tipVertsCount = n;
		for( int i = 0; i < n && m_tipVerts.size() < 256; i++ )
		{
			const Vector p( verts[i * 3], verts[i * 3 + 1], verts[i * 3 + 2] );
			if( DotProduct( p - org, fwd ) >= best - 0.6f ) m_tipVerts.push_back( i );
		}
	}
	StudioFormatAttachment( bestPoint );
	tip = bestPoint;
	return true;
}

bool CStudioModelRenderer :: StudioGetWeaponMuzzle( const cl_entity_t *ent, Vector &pos, int &ageFrames )
{
	ageFrames = -1;

	if( !ent || ent->modelhandle == INVALID_HANDLE )
		return false;

	ModelInstance_t *inst = &m_ModelInstances[ent->modelhandle];

	if( inst->weaponMuzzleFrame <= 0 )
		return false;

	pos = inst->weaponMuzzle;
	ageFrames = tr.realframecount - inst->weaponMuzzleFrame;
	return true;
}

/*
====================
StudioGetAttachment

====================
*/
void CStudioModelRenderer :: StudioGetAttachment( const cl_entity_t *ent, int iAttachment, Vector *pos, Vector *ang, Vector *dir)
{
	if( !ent || !ent->model || (!pos && !ang))
		return;

	studiohdr_t *phdr = (studiohdr_t *)IEngineStudio.Mod_Extradata( ent->model );
	if (!phdr ) 
		return;

	if( ent->modelhandle == INVALID_HANDLE )
		return; // too early ?

	ModelInstance_t *inst = &m_ModelInstances[ent->modelhandle];

	// make sure we not overflow
	iAttachment = bound( 0, iAttachment, phdr->numattachments - 1 );

	if( pos ) *pos = inst->attachment[iAttachment].origin;
	if( ang ) *ang = inst->attachment[iAttachment].angles;
	if( dir ) *dir = inst->attachment[iAttachment].dir;
}

int CStudioModelRenderer::StudioGetAttachmentNumber(const cl_entity_t *ent, const char *attachment)
{
	if (!ent || ent->modelhandle == INVALID_HANDLE)
		return -1;

	ModelInstance_t *inst = &m_ModelInstances[ent->modelhandle];

	for (int i = 0; i < inst->numattachments; i++)
	{
		StudioAttachment_t *att = &inst->attachment[i];
		if (!Q_stricmp(att->name, attachment))
			return i;
	}

	return -1;
}

/*
====================
StudioSetupModel

used only by decals code
====================
*/
int CStudioModelRenderer :: StudioSetupModel( int bodypart, mstudiomodel_t **ppsubmodel, msubmodel_t **ppvbomodel )
{
	mstudiobodyparts_t *pbodypart;
	mstudiomodel_t *psubmodel;
	mbodypart_t *pCachedParts;
	msubmodel_t *pvbomodel;
	int index;

	if( bodypart > m_pStudioHeader->numbodyparts )
		bodypart = 0;

	if( m_pModelInstance->m_VlCache != NULL )
		pCachedParts = &m_pModelInstance->m_VlCache->bodyparts[bodypart];
	else pCachedParts = &RI->currentmodel->studiocache->bodyparts[bodypart];
	pbodypart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + bodypart;

	index = RI->currententity->curstate.body / pbodypart->base;
	index = index % pbodypart->nummodels;

	psubmodel = (mstudiomodel_t *)((byte *)m_pStudioHeader + pbodypart->modelindex) + index;
	pvbomodel = pCachedParts->models[index];

	*ppsubmodel = psubmodel;
	*ppvbomodel = pvbomodel;

	return index;
}

/*
===============
StudioLighting

used for lighting decals
===============
*/
void CStudioModelRenderer :: StudioLighting( float *lv, int bone, int flags, const Vector &normal )
{
	mstudiolight_t	*light = &m_pModelInstance->light;

	if( FBitSet( flags, STUDIO_NF_FULLBRIGHT ) || FBitSet( RI->currententity->curstate.effects, EF_FULLBRIGHT ) || R_FullBright( ))
	{
		*lv = 1.0f;
		return;
	}

	float	illum = light->ambientlight;

	if( FBitSet( flags, STUDIO_NF_FLATSHADE ))
	{
		illum += light->shadelight * 0.8f;
	}
          else
          {
		float	lightcos;

		if( bone != -1 ) lightcos = DotProduct( normal, m_bonelightvecs[bone] );
		else lightcos = DotProduct( normal, -light->normal ); // -1 colinear, 1 opposite
		if( lightcos > 1.0f ) lightcos = 1.0f;

		illum += light->shadelight;

 		// do modified hemispherical lighting
		lightcos = (lightcos + ( SHADE_LAMBERT - 1.0f )) / SHADE_LAMBERT;
		if( lightcos > 0.0f )
			illum -= light->shadelight * lightcos; 
		illum = Q_max( illum, 0.0f );
	}

	illum = Q_min( illum, 255.0f );
	*lv = illum * (1.0f / 255.0f);
}

/*
===============
CacheVertexLight

===============
*/
void CStudioModelRenderer :: CacheVertexLight( cl_entity_t *ent )
{
	if( FBitSet( ent->curstate.iuser1, CF_STATIC_ENTITY ) && ( ent->curstate.colormap > 0 ) && world->vertex_lighting != NULL )
	{
		Vector		org = m_pModelInstance->m_protationmatrix[3]; // model origin
		int		cacheID = ent->curstate.colormap - 1;
		dvlightlump_t	*vl = world->vertex_lighting;

		if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ))
		{
			// does nothing
		}
		else if( !FBitSet( m_pModelInstance->info_flags, MF_VL_BAD_CACHE ))
		{
			// first initialization
			if( cacheID < vl->nummodels && vl->dataofs[cacheID] != -1 )
			{
				dmodelvertlight_t	*dml = (dmodelvertlight_t *)((byte *)world->vertex_lighting + vl->dataofs[cacheID]);
				byte		*vislight = ((byte *)world->vertex_lighting + vl->dataofs[cacheID]);

				// we have ID of vertex light cache and cache is present
				CreateStudioCacheVL( dml, cacheID );

				vislight += sizeof( *dml ) - ( sizeof( dvertlight_t ) * 3 ) + sizeof( dvertlight_t ) * dml->numverts;
				Mod_FindStaticLights( vislight, m_pModelInstance->lights, org );
			}
		}
	}
}

/*
===============
CacheSurfaceLight

===============
*/
void CStudioModelRenderer :: CacheSurfaceLight( cl_entity_t *ent )
{
	if( FBitSet( ent->curstate.iuser1, CF_STATIC_ENTITY ) && ( ent->curstate.colormap > 0 ) && world->surface_lighting != NULL )
	{
		Vector		org = m_pModelInstance->m_protationmatrix[3]; // model origin
		int		cacheID = ent->curstate.colormap - 1;
		dvlightlump_t	*vl = world->surface_lighting;

		if( FBitSet( m_pModelInstance->info_flags, MF_SURFACE_LIGHTING ))
		{
			if( m_pModelInstance->m_FlCache && m_pModelInstance->m_FlCache->update_light )
			{
				for( int j = 0; j < m_pModelInstance->m_FlCache->surfaces.size(); j++ )
				{
					mstudiosurface_t *surf = &m_pModelInstance->m_FlCache->surfaces[j];
					R_UpdateSurfaceParams( surf );
				}
				m_pModelInstance->m_FlCache->update_light = false;
			}
		}
		else if( !FBitSet( m_pModelInstance->info_flags, MF_VL_BAD_CACHE ))
		{
			// first initialization
			if( cacheID < vl->nummodels && vl->dataofs[cacheID] != -1 )
			{
				dmodelfacelight_t	*dml = (dmodelfacelight_t *)((byte *)world->surface_lighting + vl->dataofs[cacheID]);
				byte		*vislight = ((byte *)world->surface_lighting + vl->dataofs[cacheID]);

				// we have ID of vertex light cache and cache is present
				CreateStudioCacheFL( dml, cacheID );

				vislight += sizeof( *dml ) - ( sizeof( dfacelight_t ) * 3 ) + sizeof( dfacelight_t ) * dml->numfaces;
				Mod_FindStaticLights( vislight, m_pModelInstance->lights, org );
			}
		}
	}
}

/*
===============
StudioStaticLight

===============
*/
void CStudioModelRenderer :: StudioStaticLight( cl_entity_t *ent, mstudiolight_t *light )
{
	bool	ambient_light = false;
	bool	skipZCheck = true;
	bool	staticEntity = FBitSet(ent->curstate.iuser1, CF_STATIC_ENTITY);
	bool	badVertexLightCache = FBitSet(m_pModelInstance->info_flags, MF_VL_BAD_CACHE);
	bool	lightprobesAvailable = world->numleaflights > 0;

	if( FBitSet( ent->model->flags, STUDIO_AMBIENT_LIGHT ))
		ambient_light = true;
#if 0
	if( ent->curstate.movetype == MOVETYPE_STEP )
		skipZCheck = false;
#endif

	if( FBitSet( ent->curstate.iuser1, CF_STATIC_LIGHTMAPPED ))
		CacheSurfaceLight( ent );
	else CacheVertexLight( ent );

	if( m_pModelInstance->oldlight.nointerp )
	{
		m_pModelInstance->light_update = true;
		m_pModelInstance->lighttimecheck = 0.0f;
	}

	// refresh lighting every 0.1 secs
	if( m_pModelInstance->light_update )
	{
		if (staticEntity && badVertexLightCache || !lightprobesAvailable)
		{
			float dynamic = r_dynamic->value;
			alight_t lighting;
			Vector dir;

			lighting.plightvec = dir;

			// setup classic Half-Life lighting
			r_dynamic->value = 0.0f; // ignore dlights
			IEngineStudio.StudioDynamicLight( ent, &lighting );
			r_dynamic->value = dynamic;

			m_pModelInstance->newlight.ambientlight = lighting.ambientlight;
			m_pModelInstance->newlight.shadelight = lighting.shadelight;
			m_pModelInstance->newlight.diffuse = lighting.color;
			m_pModelInstance->newlight.normal = -Vector( lighting.plightvec );
			R_PointAmbientFromLeaf( ent->origin, &m_pModelInstance->newlight );
		}
		else
		{
			R_LightForStudio( ent->origin, &m_pModelInstance->newlight, ambient_light );
		}
		m_pModelInstance->light_update = false;

		// init state if was not in frustum
		if( Q_abs( m_pModelInstance->cached_frame - tr.realframecount ) > 2 )
			m_pModelInstance->oldlight = m_pModelInstance->newlight;
	}

	float frac = (tr.time - m_pModelInstance->lighttimecheck) * LIGHT_INTERP_FACTOR;
	frac = bound( 0.0f, frac, 1.0f );

	memset( light, 0, sizeof( *light ));
	InterpolateOrigin( m_pModelInstance->oldlight.diffuse, m_pModelInstance->newlight.diffuse, light->diffuse, frac );
	InterpolateOrigin( m_pModelInstance->oldlight.normal, m_pModelInstance->newlight.normal, light->normal, frac );
	light->ambientlight = Lerp( frac, m_pModelInstance->oldlight.ambientlight, m_pModelInstance->newlight.ambientlight );
	light->shadelight = Lerp( frac, m_pModelInstance->oldlight.shadelight, m_pModelInstance->newlight.shadelight );

	for( int i = 0; i < 6; i++ )
		InterpolateOrigin( m_pModelInstance->oldlight.ambient[i], m_pModelInstance->newlight.ambient[i], light->ambient[i], frac );

	// P15ck.4: the world light the model samples is already darkened by the weather (tr.lightstyle); a player or bot is lifted to the light floor (colour only)
	const float lightFactor = tf_weather_client::LightFactor();
	if( lightFactor > 0.0f && lightFactor < 1.0f && TF_StudioIsPlayer( ent ))
	{
		const float lift = tf_weather_client::ModelLightFactor( true ) / lightFactor;
		if( lift > 1.0f )
		{
			light->diffuse *= lift;
			light->ambientlight = Q_min( 128, (int)( light->ambientlight * lift ));	// the classic clips
			light->shadelight = Q_min( 192 - light->ambientlight, (int)( light->shadelight * lift ));
			for( int i = 0; i < 6; i++ )
				light->ambient[i] *= lift;
		}
	}

	// find worldlights for dynamic lighting
	if( FBitSet( m_pModelInstance->info_flags, MF_POSITION_CHANGED ) && !staticEntity)
	{
		Vector origin = (m_pModelInstance->absmin + m_pModelInstance->absmax) * 0.5f;
		Vector mins = m_pModelInstance->absmin - origin;
		Vector maxs = m_pModelInstance->absmax - origin;
		// search for worldlights that affected to model bbox
		R_FindWorldLights( origin, mins, maxs, m_pModelInstance->lights, skipZCheck );
		ClearBits( m_pModelInstance->info_flags, MF_POSITION_CHANGED );
	}
}

/*
===============
StudioClientEvents

===============
*/
void CStudioModelRenderer :: StudioClientEvents( void )
{
	mstudioseqdesc_t	*pSeqDesc;
	mstudioevent_t	*pEvent;
	int iSeqNum = RI->currententity->curstate.sequence;

	// invalid sequence number, just ignore it
	if (iSeqNum < 0 || iSeqNum >= m_pStudioHeader->numseq)
		return;

	pSeqDesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + iSeqNum;
	pEvent = (mstudioevent_t *)((byte *)m_pStudioHeader + pSeqDesc->eventindex);

	// no events for this animation or gamepaused
	if( pSeqDesc->numevents == 0 || tr.frametime == 0 )
		return;

	// don't playing events from thirdperson model
	if( RP_LOCALCLIENT( RI->currententity ) && !FBitSet( RI->params, RP_THIRDPERSON ))
		return;

	float frame = StudioEstimateFrame( pSeqDesc ); // get start offset
	float start = frame - RI->currententity->curstate.framerate * tr.frametime * pSeqDesc->fps;
	float end = frame;
	// P14r: a player-model NPC (centred hull, not a client) plays a shoot sequence of the player model, whose muzzle flash event sits on frame 0: by the time the sequence is first drawn
	// the estimated frame has already left 0 and the window below never contains it. The event fires once per (re)start of the sequence (a new sequence, or the frame going back).
	const bool npcPlayerModel = !RI->currententity->player && RI->currententity->curstate.mins[2] < -17.0f;
	bool startEventDue = false;
	if( npcPlayerModel && ( m_pModelInstance->lerp.evseq != iSeqNum || RI->currententity->curstate.frame < m_pModelInstance->lerp.evanim - 1.0f ))
	{
		startEventDue = true;
	}
	if( npcPlayerModel )
	{
		m_pModelInstance->lerp.evseq = iSeqNum;
		m_pModelInstance->lerp.evanim = RI->currententity->curstate.frame;
	}

	for( int i = 0; i < pSeqDesc->numevents; i++ )
	{
		// ignore all non-client-side events
		if( pEvent[i].event < EVENT_CLIENT )
			continue;

		if(( (float)pEvent[i].frame > start && (float)pEvent[i].frame <= end ) || ( startEventDue && pEvent[i].frame == 0 ))
			HUD_StudioEvent( &pEvent[i], RI->currententity );
	}
}

/*
===============
StudioDrawBones

===============
*/
void CStudioModelRenderer :: StudioDrawBones( void )
{
	mstudiobone_t *pbones = (mstudiobone_t *) ((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	auto &visualizer = CDebugVisualizer::GetInstance();

	const Vector limbColor( 1.0f, 0.7f, 0.0f );       // orange: bone -> parent segment
	const Vector jointColor( 0.0f, 0.0f, 0.8f );      // blue:   interior joint markers
	const Vector rootColor( 0.8f, 0.0f, 0.0f );       // red:    root-bone marker
	const float jointRadius = 1.5f;
	const float rootRadius = 2.5f;

	Vector origin, parentOrigin;
	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		m_pModelInstance->m_pbones[i].GetOrigin( origin );

		if( pbones[i].parent >= 0 )
		{
			m_pModelInstance->m_pbones[pbones[i].parent].GetOrigin( parentOrigin );
			visualizer.DrawVector( parentOrigin, origin - parentOrigin, limbColor, std::nullopt, true );

			if( pbones[pbones[i].parent].parent != -1 )
				visualizer.DrawSphere( parentOrigin, jointRadius, jointColor, std::nullopt, true );
			visualizer.DrawSphere( origin, jointRadius, jointColor, std::nullopt, true );
		}
		else
		{
			visualizer.DrawSphere( origin, rootRadius, rootColor, std::nullopt, true );
		}
	}
}

/*
===============
StudioDrawHulls

===============
*/
void CStudioModelRenderer :: StudioDrawHulls( int iHitbox )
{
	const float alpha = (r_drawentities->value == 4) ? 0.5f : 1.0f;

	// setup bone lighting
	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		m_bonelightvecs[i] = m_pModelInstance->m_pbones[i].VectorIRotate( -m_pModelInstance->light.normal );

	auto &visualizer = CDebugVisualizer::GetInstance();

	for( int i = 0; i < m_pStudioHeader->numhitboxes; i++ )
	{
		mstudiobbox_t *pbbox = (mstudiobbox_t *)((byte *)m_pStudioHeader + m_pStudioHeader->hitboxindex);
		if( iHitbox >= 0 && iHitbox != i )
			continue;

		std::array<Vector, 8> corners;
		for( int k = 0; k < 8; k++ )
		{
			vec3_t tmp;
			tmp[0] = (k & 1) ? pbbox[i].bbmin[0] : pbbox[i].bbmax[0];
			tmp[1] = (k & 2) ? pbbox[i].bbmin[1] : pbbox[i].bbmax[1];
			tmp[2] = (k & 4) ? pbbox[i].bbmin[2] : pbbox[i].bbmax[2];
			corners[k] = m_pModelInstance->m_pbones[pbbox[i].bone].VectorTransform( tmp );
		}

		const int colorIdx = pbbox[i].group % ARRAYSIZE( g_hullcolor );
		const Vector baseColor( g_hullcolor[colorIdx][0], g_hullcolor[colorIdx][1], g_hullcolor[colorIdx][2] );

		std::array<Vector, 6> faceColors;
		for( int j = 0; j < 6; j++ )
		{
			vec3_t normal = { 0.f, 0.f, 0.f };
			normal[j % 3] = (j < 3) ? 1.0f : -1.0f;
			float lv;
			StudioLighting( &lv, pbbox[i].bone, 0, normal );
			faceColors[j] = baseColor * Q_max( lv, tr.ambientFactor );
		}

		visualizer.DrawFilledBox( corners, faceColors, alpha, std::nullopt, true );
	}
}

/*
===============
StudioDrawAbsBBox

===============
*/
void CStudioModelRenderer :: StudioDrawAbsBBox( void )
{
	// looks ugly, skip
	if( RI->currententity == GET_VIEWMODEL( ))
		return;

	std::array<Vector, 8> corners;
	for( int i = 0; i < 8; i++ )
	{
		corners[i].x = (i & 1) ? m_pModelInstance->absmin[0] : m_pModelInstance->absmax[0];
		corners[i].y = (i & 2) ? m_pModelInstance->absmin[1] : m_pModelInstance->absmax[1];
		corners[i].z = (i & 4) ? m_pModelInstance->absmin[2] : m_pModelInstance->absmax[2];
	}

	const Vector baseColor( 0.5f, 0.5f, 1.0f );
	std::array<Vector, 6> faceColors;
	for( int j = 0; j < 6; j++ )
	{
		vec3_t normal = { 0.f, 0.f, 0.f };
		normal[j % 3] = (j < 3) ? 1.0f : -1.0f;
		float lv;
		StudioLighting( &lv, -1, 0, normal );
		faceColors[j] = baseColor * Q_max( lv, tr.ambientFactor );
	}

	CDebugVisualizer::GetInstance().DrawFilledBox( corners, faceColors, 0.5f, std::nullopt, true, CDebugVisualizer::BlendMode::Additive );
}

void CStudioModelRenderer :: StudioDrawAttachments( bool bCustomFov )
{
	auto &visualizer = CDebugVisualizer::GetInstance();
	const Vector axisColor( 1.0f, 0.0f, 0.0f );    // red: attachment axes
	const Vector originColor( 0.0f, 1.0f, 0.0f );  // green: attachment origin marker
	const float originRadius = 2.5f;

	for( int i = 0; i < m_pStudioHeader->numattachments; i++ )
	{
		mstudioattachment_t *pattachments = (mstudioattachment_t *) ((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);
		Vector v[4];

		v[0] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( pattachments[i].org );
		v[1] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( g_vecZero );
		v[2] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( g_vecZero );
		v[3] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( g_vecZero );

		for( int j = 0; j < 4 && bCustomFov; j++ )
			StudioFormatAttachment( v[j] );

		visualizer.DrawVector( v[0], v[1] - v[0], axisColor, std::nullopt, false );
		visualizer.DrawVector( v[0], v[2] - v[0], axisColor, std::nullopt, false );
		visualizer.DrawVector( v[0], v[3] - v[0], axisColor, std::nullopt, false );
		visualizer.DrawSphere( v[0], originRadius, originColor, std::nullopt, false );
	}
}

void CStudioModelRenderer::StudioDrawBodyPartsBBox()
{
	mbodypart_t *bodyparts;

	// looks ugly, skip
	if( RI->currententity == GET_VIEWMODEL( ))
		return;

	if (m_pModelInstance->m_FlCache != NULL)
		bodyparts = &m_pModelInstance->m_FlCache->bodyparts.front();
	else if (m_pModelInstance->m_VlCache != NULL)
		bodyparts = &m_pModelInstance->m_VlCache->bodyparts.front();
	else
		bodyparts = &RI->currentmodel->studiocache->bodyparts.front();

	if (!bodyparts) {
		HOST_ERROR("%s missed cache\n", RI->currententity->model->name);
		return;
	}

	for (int i = 0; i < m_pStudioHeader->numbodyparts; ++i)
	{
		mbodypart_t* pBodyPart = &bodyparts[i];
		int index = RI->currententity->curstate.body / pBodyPart->base;
		index = index % pBodyPart->models.size();

		msubmodel_t* pSubModel = pBodyPart->models[index];
		if (!pSubModel) 
			continue; // blank submodel, just ignore

		for (int j = 0; j < pSubModel->meshes.size(); j++)
		{
			vbomesh_t *mesh = &pSubModel->meshes[j];
			CBoundingBox meshBounds = StudioGetMeshBounds(m_pModelInstance, mesh);
			CDebugVisualizer::GetInstance().DrawAABB(
				meshBounds.GetMins(), meshBounds.GetMaxs(),
				Vector(0.2f, 1.0f, 0.2f), std::nullopt, true);
		}
	}
}

void CStudioModelRenderer :: StudioDrawDebug( cl_entity_t *e )
{
	matrix4x4 projMatrix, worldViewProjMatrix;
	bool bCustomFov = false;

	// don't reflect this entity in mirrors
	if( e->curstate.effects & EF_NOREFLECT && FBitSet( RI->params, RP_MIRRORVIEW ))
		return;

	// draw only in mirrors
	if( e->curstate.effects & EF_REFLECTONLY && !FBitSet( RI->params, RP_MIRRORVIEW ))
		return;

	// ignore in thirdperson, camera view or client is died
	if (e == GET_VIEWMODEL())
	{
		if( FBitSet( RI->params, RP_THIRDPERSON ) || ( CL_IsDead() && !tf_killcam_client::Active()) || !UTIL_IsLocal( RI->view.entity ))	// P15ca.14: a killcam shows the killer's view model to the dead
			return;

		if( !RP_NORMALPASS( ))
			return;

		bCustomFov = ComputeCustomFov( projMatrix, worldViewProjMatrix );
	}

	if( !StudioSetEntity( e ))
		return;

	GL_Blend( GL_FALSE );
	GL_AlphaTest( GL_FALSE );
	GL_BindShader( NULL );

	switch( (int)r_drawentities->value )
	{
	case 2:
		StudioDrawBones();
		break;
	case 3:
		StudioDrawHulls();
		break;
	case 4:
		gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
		StudioDrawHulls ();
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
		break;
	case 5:
		StudioDrawAbsBBox();
		break;
	case 6:
		StudioDrawAttachments( bCustomFov );
		break;
	case 7:
		StudioDrawBodyPartsBBox();
		break;
	}

	if( bCustomFov ) RestoreNormalFov( projMatrix, worldViewProjMatrix );
}

/*
====================
StudioFormatAttachment

====================
*/
void CStudioModelRenderer :: StudioFormatAttachment( Vector &point )
{
	float worldx = tan( (float)RI->view.fov_x * M_PI / 360.0 );
	float viewx = tan( m_flViewmodelFov * M_PI / 360.0 );

	// BUGBUG: workaround
	if( viewx == 0.0f ) viewx = 1.0f;

	// aspect ratio cancels out, so only need one factor
	// the difference between the screen coordinates of the 2 systems is the ratio
	// of the coefficients of the projection matrices (tan (fov/2) is that coefficient)
	float factor = worldx / viewx;

	// get the coordinates in the viewer's space.
	Vector tmp = point - GetVieworg();
	Vector vTransformed;

	vTransformed.x = DotProduct( GetVLeft(), tmp );
	vTransformed.y = DotProduct( GetVUp(), tmp );
	vTransformed.z = DotProduct( GetVForward(), tmp );
	vTransformed.x *= factor;
	vTransformed.y *= factor;

	// Transform back to world space.
	Vector vOut = (GetVLeft() * vTransformed.x) + (GetVUp() * vTransformed.y) + (GetVForward() * vTransformed.z);
	point = GetVieworg() + vOut;
}

/*
===============
ChooseStudioProgram

Select the program for mesh (diffuse\bump\debug)
===============
*/
word CStudioModelRenderer :: ChooseStudioProgram( studiohdr_t *phdr, mstudiomaterial_t *mat, bool lightpass )
{
	bool bone_weights = FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) != 0;
	int lightmode = LIGHTSTATIC_NONE;

	if( FBitSet( m_pModelInstance->info_flags, MF_SURFACE_LIGHTING ))
		lightmode = LIGHTSTATIC_SURFACE;
	else if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ))
		lightmode = LIGHTSTATIC_VERTEX;

	if( FBitSet( RI->params, RP_SHADOWVIEW ))
		return ShaderSceneDepth( mat, bone_weights, phdr->numbones );

	if( lightpass )
	{
		return ShaderLightForward( RI->currentlight, mat, bone_weights, phdr->numbones );
	}
	else
	{
		return ShaderSceneForward( mat, lightmode, bone_weights, phdr->numbones );
	}
}

/*
====================
AddMeshToDrawList

====================
*/
void CStudioModelRenderer :: AddMeshToDrawList( studiohdr_t *phdr, vbomesh_t *mesh, bool lightpass )
{
	// static entities allows to cull each part individually
	const bool skipCulling = CVAR_TO_BOOL(r_nocull);
	if( FBitSet( RI->currententity->curstate.iuser1, CF_STATIC_ENTITY ) )
	{
		CBoundingBox meshBounds = StudioGetMeshBounds(m_pModelInstance, mesh);
		if (!skipCulling)
		{
			if (!Mod_CheckBoxVisible(meshBounds.GetMins(), meshBounds.GetMaxs()))
				return; // occulded

			if (R_CullBox(meshBounds.GetMins(), meshBounds.GetMaxs()))
				return; // culled
		}
	}

	int m_skinnum = bound( 0, RI->currententity->curstate.skin, phdr->numskinfamilies - 1 );
	short *pskinref = (short *)((byte *)phdr + phdr->skinindex);
	if( m_skinnum != 0 && m_skinnum < phdr->numskinfamilies )
		pskinref += (m_skinnum * phdr->numskinref);

	mstudiomaterial_t *mat = NULL;
	bool cache_from_model = false;

	if( RI->currentmodel == IEngineStudio.GetModelByIndex( RI->currententity->curstate.weaponmodel ))
		cache_from_model = true;

	if( cache_from_model )
		mat = &RI->currentmodel->materials[pskinref[mesh->skinref]];
	else mat = &m_pModelInstance->materials[pskinref[mesh->skinref]]; // NOTE: use local copy for right cache shadernums

	bool flagAdditive = FBitSet(mat->flags, STUDIO_NF_ADDITIVE);
	bool flagMasked = FBitSet(mat->flags, STUDIO_NF_MASKED);
	bool texAlphaBlend = (flagAdditive || flagMasked) && FBitSet(mat->flags, STUDIO_NF_HAS_ALPHA);
	bool texAlphaToCoverage = FBitSet(mat->flags, STUDIO_NF_ALPHATOCOVERAGE);
	bool transparent = texAlphaBlend && !texAlphaToCoverage;
	bool solid = R_OpaqueEntity(RI->currententity) && !transparent ? true : false;

	// P14j: embedded additive texture (no alpha channel): translucent pass, no shadow, no dynamic light
	const tf_studio_blend::DrawClass drawClass = tf_studio_blend::Classify( mat->flags, FBitSet( mat->flags, STUDIO_NF_HAS_ALPHA ) != 0, texAlphaToCoverage );
	if( drawClass == tf_studio_blend::DrawClass::Additive )
	{
		if( lightpass || FBitSet( RI->params, RP_SHADOWVIEW ))
			return;
		solid = false;
	}

	// goes into regular arrays
	if( FBitSet( RI->params, RP_SHADOWVIEW ))
	{
		if( FBitSet( mat->flags, STUDIO_NF_ADDITIVE ) && FBitSet( mat->flags, STUDIO_NF_HAS_ALPHA ))
			solid = true; // add alpha-glasses to shadowlist
		lightpass = false;
	}

	if( lightpass )
	{
		if( FBitSet( mat->flags, STUDIO_NF_FULLBRIGHT ))
			return; // can't light fullbrights

		if( RI->currentlight->type == LIGHT_DIRECTIONAL )
		{
			if( FBitSet( mat->flags, STUDIO_NF_NOSUNLIGHT ))
				return; // shader was failed to compile
		}
		else
		{
			if( FBitSet( mat->flags, STUDIO_NF_NODLIGHT ))
				return; // shader was failed to compile
		}
	}
	else
	{
		if( FBitSet( mat->flags, STUDIO_NF_NODRAW ))
			return; // shader was failed to compile
	}

	word hProgram = 0;

	if( !( hProgram = ChooseStudioProgram( phdr, mat, lightpass )))
		return; // failed to build shader, don't draw this surface
	glsl_program_t *shader = &glsl_programs[hProgram];

	if( lightpass )
	{
		CSolidEntry entry;
		entry.SetRenderMesh( mesh, hProgram );
		RI->frame.light_meshes.AddToTail( entry );
	}
	else if( solid )
	{
		CSolidEntry entry;
		entry.SetRenderMesh( mesh, hProgram );
		RI->frame.solid_meshes.AddToTail( entry );
	}
	else
	{
		CTransEntry entry;
		entry.SetRenderMesh(mesh, hProgram);
		if (mesh->parentbone != 0xFF)
		{
			CBoundingBox meshBounds = StudioGetMeshBounds(m_pModelInstance, mesh);
			if (ScreenCopyRequired(shader)) {
				entry.ComputeScissor(meshBounds.GetMins(), meshBounds.GetMaxs());
			}
			else {
				entry.ComputeViewDistance(meshBounds.GetMins(), meshBounds.GetMaxs());
			}
		}
		RI->frame.trans_list.AddToTail(entry);
	}
}

/*
====================
AddBodyPartToDrawList

====================
*/
void CStudioModelRenderer :: AddBodyPartToDrawList( studiohdr_t *phdr, mbodypart_t *bodyparts, int bodypart, bool lightpass )
{
	if( !bodyparts ) bodyparts = &RI->currentmodel->studiocache->bodyparts.front();
	if( !bodyparts ) HOST_ERROR( "%s missed cache\n", RI->currententity->model->name );

	bodypart = bound( 0, bodypart, phdr->numbodyparts );
	mbodypart_t *pBodyPart = &bodyparts[bodypart];
	int index = RI->currententity->curstate.body / pBodyPart->base;
	index = index % pBodyPart->models.size();

	msubmodel_t *pSubModel = pBodyPart->models[index];
	if( !pSubModel ) return; // blank submodel, just ignore

	for( int i = 0; i < pSubModel->meshes.size(); i++ )
		AddMeshToDrawList( phdr, &pSubModel->meshes[i], lightpass );
}

/*
====================
StudioAttachRoot

P15db.4: the root matrix of the ACOG (an attachment entity, tf_attach_draw.h): the mount bone of the parent gun times the gun's fit row. The parent's bones must be of this frame
(a parent that was culled or not drawn this frame leaves its cache stale: the ACOG is skipped, never drawn at an old place). False = draw nothing.
====================
*/
bool CStudioModelRenderer :: StudioAttachRoot( matrix3x4 &root )
{
	TfAttachInfo ai;
	if( !TF_Attach_Info( RI->currententity, ai ))
		return false;

	const cl_entity_t *parent = ( ai.kind == TF_ATTACH_VIEW ) ? GET_VIEWMODEL() : ai.parent;
	if( !parent || parent->modelhandle == INVALID_HANDLE || !parent->model || parent->model->type != mod_studio )
	{
		TF_ATTACH_SKIP( ai.kind, "parent-not-drawn" );
		return false;
	}

	// the same rule as the body of the local player: no gun on him in the first person view, but in the other passes (shadows, mirrors)
	if(( ai.kind == TF_ATTACH_HAND || ai.kind == TF_ATTACH_BACK ) && ai.player && RP_NORMALPASS() && RP_LOCALCLIENT( ai.player ) && !FBitSet( RI->params, RP_THIRDPERSON ))
		return false;

	if( !m_ModelInstances.IsValidIndex( parent->modelhandle ))
		return false;
	ModelInstance_t *inst = &m_ModelInstances[parent->modelhandle];
	if( inst->m_pEntity != parent )
	{
		TF_ATTACH_SKIP( ai.kind, "parent-instance-owner" );
		return false;
	}
	if( inst->cached_frame != tr.realframecount )
	{
		TF_ATTACH_SKIP( ai.kind, "parent-stale" );
		return false;
	}

	model_t *mountModel = parent->model;
	const matrix3x4 *bones = inst->m_pbones;
	if( ai.kind == TF_ATTACH_HAND )
	{
		// the gun in the hand is merged into the holder's weapon bones (m_pwpnbones) when the holder is drawn
		mountModel = parent->curstate.weaponmodel ? IEngineStudio.GetModelByIndex( parent->curstate.weaponmodel ) : NULL;
		if( !mountModel || !TF_IsStudioModel( mountModel ))
			return false;
		bones = inst->m_pwpnbones;
	}

	const int bone = TF_Attach_MountBone( mountModel );
	if( bone < 0 )
	{
		TF_ATTACH_SKIP( ai.kind, "no-bone" );
		return false;
	}

	float ofs[3], ang[3], sc = 1.0f;
	TF_Attach_Fit( RI->currententity, ofs, ang, &sc );	// P15de.1: the row of this gun and optic, with its uniform scale (the 8x is resized on the smaller guns)
	root = bones[bone].ConcatTransforms( matrix3x4( Vector( ofs[0], ofs[1], ofs[2] ), Vector( ang[0], ang[1], ang[2] ), Vector( sc, sc, sc )));
	TF_ATTACH_SKIP( ai.kind, "drawn" );
	return true;
}

/*
=================
AddStudioModelToDrawList

do culling, compute bones, add meshes to list
=================
*/
/*
====================
StudioPoseReference

P13h: the reference pose of a player model (standing, idle1 gait, ref_aim_onehanded upper body, default pose parameters, frame 0) with an identity root, posed with the shared
CStudioBoneSetup. The sling anchors are found on it once per player model.
====================
*/
bool CStudioModelRenderer :: StudioPoseReference( model_t *mod, matrix3x4 *out, int *aimSeq, int *gaitSeq )
{
	studiohdr_t *hdr = ( mod && mod->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	if( !hdr || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES )
		return false;

	int aim = -1, gait = -1;
	mstudioseqdesc_t *seqs = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex);
	for( int i = 0; i < hdr->numseq; i++ )
	{
		if( aim < 0 && !Q_stricmp( seqs[i].label, "ref_aim_onehanded" )) aim = i;
		if( gait < 0 && !Q_stricmp( seqs[i].label, "idle1" )) gait = i;
	}
	if( aim < 0 || gait < 0 )
		return false;
	if( aimSeq ) *aimSeq = aim;
	if( gaitSeq ) *gaitSeq = gait;
	return StudioPoseLayers( mod, out, aim, 0.0f, gait, 0.0f );
}

// the upper body sequence at a cycle (0..1) and the gait sequence at a cycle, default pose parameters, identity root
bool CStudioModelRenderer :: StudioPoseLayers( model_t *mod, matrix3x4 *out, int aim, float aimCycle, int gait, float gaitCycle )
{
	studiohdr_t *hdr = ( mod && mod->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];
	float		poseparams[MAXSTUDIOPOSEPARAM];

	if( !hdr || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES || aim < 0 || gait < 0 || aim >= hdr->numseq || gait >= hdr->numseq )
		return false;

	studiohdr_t *oldheader = m_pStudioHeader;
	model_t *oldmodel = RI->currentmodel;
	RI->currentmodel = mod;	// CBaseBoneSetup::GetAnimSourceData reads RI->currentmodel and the renderer's m_pStudioHeader (StudioGetAnim)
	m_pStudioHeader = hdr;
	m_boneSetup.SetStudioPointers( hdr, poseparams );
	m_boneSetup.CalcDefaultPoseParameters( poseparams );
	m_boneSetup.SetBoneWeights( NULL );
	m_boneSetup.UpdateRealTime( tr.time );
	m_boneSetup.InitPose( pos, q );
	m_boneSetup.AccumulatePose( NULL, pos, q, aim, aimCycle, 1.0f );

	float gw[MAXSTUDIOBONES];
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);
	tf_gait::BuildGaitWeights( pbones, hdr->numbones, gw );
	m_boneSetup.SetBoneWeights( gw );
	m_boneSetup.AccumulatePose( NULL, pos, q, gait, gaitCycle, 1.0f );
	m_boneSetup.SetBoneWeights( NULL );

	for( int i = 0; i < hdr->numbones; i++ )
	{
		matrix3x4 bm( pos[i], q[i] );
		out[i] = ( pbones[i].parent < 0 ) ? bm : out[pbones[i].parent].ConcatTransforms( bm );
	}

	RI->currentmodel = oldmodel;
	m_pStudioHeader = oldheader;
	if( m_pModelInstance )
		m_boneSetup.SetStudioPointers( oldheader, m_pModelInstance->m_poseparameter );
	return true;
}

/*
====================
StudioPoseSequence0

P13h: a model posed in its sequence 0, frame 0, identity root (a weapon w_ model; the self-test uses it too).
====================
*/
bool CStudioModelRenderer :: StudioPoseSequence0( model_t *mod, matrix3x4 *out )
{
	return StudioPoseSequence( mod, out, 0, 0.0f );
}

/*
====================
StudioPoseSequence

P15bu.1: the same, in any sequence at any cycle (0 to 1): the view-model near-plane self-test poses every frame of a v_ model with it.
====================
*/
bool CStudioModelRenderer :: StudioPoseSequence( model_t *mod, matrix3x4 *out, int sequence, float cycle )
{
	studiohdr_t *hdr = ( mod && mod->type == mod_studio ) ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];
	float		poseparams[MAXSTUDIOPOSEPARAM];

	if( !hdr || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES || hdr->numseq <= 0 || sequence < 0 || sequence >= hdr->numseq )
		return false;

	studiohdr_t *oldheader = m_pStudioHeader;
	model_t *oldmodel = RI->currentmodel;
	RI->currentmodel = mod;
	m_pStudioHeader = hdr;
	m_boneSetup.SetStudioPointers( hdr, poseparams );
	m_boneSetup.CalcDefaultPoseParameters( poseparams );
	m_boneSetup.InitPose( pos, q );
	m_boneSetup.AccumulatePose( NULL, pos, q, sequence, cycle, 1.0f );
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);
	for( int i = 0; i < hdr->numbones; i++ )
	{
		matrix3x4 bm( pos[i], q[i] );
		out[i] = ( pbones[i].parent < 0 ) ? bm : out[pbones[i].parent].ConcatTransforms( bm );
	}
	RI->currentmodel = oldmodel;
	m_pStudioHeader = oldheader;
	if( m_pModelInstance )
		m_boneSetup.SetStudioPointers( oldheader, m_pModelInstance->m_poseparameter );
	return true;
}



// P13h: tf_anim_debug 1. foot = the lowest foot bone z above the floor of the current hull (origin z + hull mins z), the direct measure of sinking.
static void TF_AnimDebugLine( studiohdr_t *hdr, matrix3x4 *bones, cl_entity_t *e, float zState, const mstudioblendseq_t *blends, const mstudiolerp_t *lerp, int level, bool maskedUpper )
{
	static float s_sec = 0.0f;
	static int s_lines = 0;
	const float now = gEngfuncs.GetClientTime();
	if( (int)now != (int)s_sec ) { s_sec = now; s_lines = 0; }
	if( s_lines++ >= 200 || !hdr )
		return;
	const bool local = e->index == gEngfuncs.GetLocalPlayer()->index;
	const int phull = local ? ( gEngfuncs.pEventAPI->EV_LocalPlayerDucking() ? 1 : 0 ) : -1;
	const int hull = e->curstate.usehull;
	const float minsZ = ( local ? phull : hull ) ? -18.0f : -36.0f;
	float foot = 9999.0f;
	Vector lf = g_vecZero, rf = g_vecZero;
	mstudiobone_t *pb = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);
	for( int i = 0; i < hdr->numbones; i++ )
	{
		const bool l = !Q_stricmp( pb[i].name, "Bip01 L Foot" ), r = !Q_stricmp( pb[i].name, "Bip01 R Foot" );
		if( l || r )
		{
			foot = Q_min( foot, bones[i].GetOrigin().z );
			( l ? lf : rf ) = bones[i].GetOrigin() - e->origin;
		}
	}
	mstudioseqdesc_t *seqs = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex);
	const int sq = e->curstate.sequence, gs = e->curstate.gaitsequence;
	char extra[768];
	extra[0] = 0;
	if( level >= 2 && blends && lerp )
	{
		// level 2: the drawn gait frame, the upper-body sequence, the active fading blends, the leg bones relative to the pelvis and their change since the previous drawn frame
		static Vector s_prev[65][5];
		static bool s_have[65];
		static float s_lastT[65];
		int pel = -1, idx[5] = { -1, -1, -1, -1, -1 };
		for( int i = 0; i < hdr->numbones; i++ )
		{
			if( !Q_stricmp( pb[i].name, "Bip01 Pelvis" )) pel = i;
			else if( !Q_stricmp( pb[i].name, "Bip01 L Calf" )) idx[0] = i;
			else if( !Q_stricmp( pb[i].name, "Bip01 R Calf" )) idx[1] = i;
			else if( !Q_stricmp( pb[i].name, "Bip01 L Foot" )) idx[2] = i;
			else if( !Q_stricmp( pb[i].name, "Bip01 R Foot" )) idx[3] = i;
			else if( !Q_stricmp( pb[i].name, "Bip01 L Thigh" )) idx[4] = i;
		}
		char bl[256];
		bl[0] = 0;
		int nb = 0;
		for( int i = 0; i < MAX_SEQBLENDS; i++ )
		{
			const mstudioblendseq_t *b = &blends[i];
			if( b->blendtime && b->fadeout > 0.0f && b->blendtime + b->fadeout > tr.time && b->sequence >= 0 && b->sequence < hdr->numseq )
			{
				const float sw = 1.0f - ( tr.time - b->blendtime ) / b->fadeout;
				char one[64];
				_snprintf( one, sizeof( one ), " [%s:%.2f %s%s]", seqs[b->sequence].label, sw, b->gaitseq ? "gait" : "upper", ( !b->gaitseq && !maskedUpper ) ? "+legs" : "" );
				one[sizeof( one ) - 1] = 0;
				if( strlen( bl ) + strlen( one ) < sizeof( bl ))
					strcat( bl, one );
				nb++;
			}
		}
		Vector cur[5];
		float dmax = 0.0f;
		char legs[200];
		legs[0] = 0;
		if( pel >= 0 )
		{
			for( int k = 0; k < 5; k++ )
				cur[k] = idx[k] >= 0 ? bones[idx[k]].GetOrigin() - bones[pel].GetOrigin() : g_vecZero;
			const int ei = ( e->index > 0 && e->index < 65 ) ? e->index : 0;
			if( s_have[ei] && now - s_lastT[ei] < 0.5f )
				for( int k = 0; k < 5; k++ )
					dmax = Q_max( dmax, ( cur[k] - s_prev[ei][k] ).Length());
			for( int k = 0; k < 5; k++ ) s_prev[ei][k] = cur[k];
			s_have[ei] = true;
			s_lastT[ei] = now;
			_snprintf( legs, sizeof( legs ), "(%.1f %.1f %.1f)(%.1f %.1f %.1f)(%.1f %.1f %.1f)(%.1f %.1f %.1f)", cur[0].x, cur[0].y, cur[0].z, cur[1].x, cur[1].y, cur[1].z, cur[2].x, cur[2].y, cur[2].z, cur[3].x, cur[3].y, cur[3].z );
			legs[sizeof( legs ) - 1] = 0;
		}
		_snprintf( extra, sizeof( extra ), " org=(%.1f %.1f) gaitframe=%.1f upper=%s:%.1f blends=%d%s legs=%s dlegs=%.2f", e->origin.x, e->origin.y, lerp->gaitframe,
			( lerp->sequence >= 0 && lerp->sequence < hdr->numseq ) ? seqs[lerp->sequence].label : "?", lerp->frame, nb, bl, legs, dmax );
		extra[sizeof( extra ) - 1] = 0;
	}
	ALERT( at_console, "TFANIMDBG t=%.3f ent=%d local=%d z_state=%.2f z_drawn=%.2f stair=%.2f hull=%d phull=%d noint=%d seq=%s:%.1f gait=%s:%.1f rate=%.4f foot=%.2f lf=(%.1f %.1f %.1f) rf=(%.1f %.1f %.1f) eff=%d%s\n",
		now, e->index, local ? 1 : 0, zState, e->origin[2], e->origin[2] - zState, hull, phull, FBitSet( e->curstate.effects, EF_NOINTERP ) ? 1 : 0,
		( sq >= 0 && sq < hdr->numseq ) ? seqs[sq].label : "?", e->curstate.frame, ( gs >= 0 && gs < hdr->numseq ) ? seqs[gs].label : "?", e->curstate.fuser1,
		e->curstate.framerate, foot - ( e->origin[2] + minsZ ), lf.x, lf.y, lf.z, rf.x, rf.y, rf.z, e->curstate.effects, extra );
}

void CStudioModelRenderer :: AddStudioModelToDrawList( cl_entity_t *e, bool update )
{
	if( !StudioSetEntity( e ))
		return;

	if( !StudioComputeBBox( ))
		return; // invalid sequence

	if( !Mod_CheckBoxVisible( m_pModelInstance->absmin, m_pModelInstance->absmax ))
	{
		r_stats.c_culled_entities++;
		return;
	}

	// P13j: the back weapon is placed by the renderer on the Bomb bone, far from the box the model's own sequence gives around the player origin (a p_ mesh sits 50 to 70 u from its origin): it is not frustum culled by that box
	if( !TF_BackWeapon_IsBackEntity( RI->currententity ) && !TF_Attach_IsAttachEntity( RI->currententity ) && R_CullModel( RI->currententity, m_pModelInstance->absmin, m_pModelInstance->absmax ))	// P15db.4: nor is the ACOG
	{
		r_stats.c_culled_entities++;
		return; // culled
	}

	// no cache for local player in firstperson
	if( RP_LOCALCLIENT( RI->currententity ) && !FBitSet( RI->params, RP_THIRDPERSON ))
		m_pModelInstance->cached_frame = -1;

	bool has_boneweights = FBitSet(m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS) != 0;
	m_pModelInstance->visframe = tr.realframecount; // visible	

	if( m_pModelInstance->cached_frame != tr.realframecount )
	{
		StudioSetUpTransform( );

		if( TF_Attach_IsAttachEntity( RI->currententity ))
		{
			// P15db.4: the ACOG: the root is the parent gun's scope_mount bone of this frame times the fit row, then the model's own bones (sequence 0) are set up from it
			matrix3x4 root;
			if( !StudioAttachRoot( root ))
				return;
			m_pModelInstance->m_protationmatrix = root;
			StudioSetupBones();
		}
		else if( RI->currententity->curstate.movetype == MOVETYPE_FOLLOW && RI->currententity->curstate.aiment > 0 )
		{
			cl_entity_t *parent = gEngfuncs.GetEntityByIndex( RI->currententity->curstate.aiment );
			if( parent != NULL && parent->modelhandle != INVALID_HANDLE )
			{
				ModelInstance_t *inst = &m_ModelInstances[parent->modelhandle];

				// TF (P13e): the back weapon. The w_ model of a carried primary hangs on an anchor bone of the player (terror.mdl "Bomb"): the root matrix is the
				// parent's bone matrix times the weapon's placement, and the model's own bones (sequence 0) are set up from it. A plain merge would find no bone of
				// the same name and leave the model at the player's feet.
				if( TF_BackWeapon_IsBackEntity( RI->currententity ))
				{
					// the same rule as the body of the local player: no weapon in the first person view, but in the other passes (shadows, mirrors)
					if( RP_NORMALPASS() && RP_LOCALCLIENT( parent ) && !FBitSet( RI->params, RP_THIRDPERSON ))
						return;

					// the parent's bones of this frame (players come first in the visible list, so they are computed before this entity)
					if( inst->cached_frame != tr.realframecount || parent->model == NULL || parent->model->type != mod_studio )
						return;

					studiohdr_t *phdr = (studiohdr_t *)IEngineStudio.Mod_Extradata( parent->model );
					static model_t *s_anchorModel = NULL;
					static int s_anchorBone = -1;
					if( s_anchorModel != parent->model )
					{
						const char *name = NULL;
						s_anchorModel = parent->model;
						s_anchorBone = TF_BackWeapon_FindAnchorBone( phdr, &name );
						ALERT( at_aiconsole, "TFBACK anchor model=%s bone=%s (%d)\n", parent->model->name, name ? name : "none", s_anchorBone );
					}
					if( s_anchorBone < 0 || s_anchorBone >= phdr->numbones )
						return;

					float ofs[3], ang[3];
					TF_BackWeapon_GetPlacement( RI->currententity, ofs, ang );
					matrix3x4 placement( Vector( ofs[0], ofs[1], ofs[2] ), Vector( ang[0], ang[1], ang[2] ), Vector( 1.0f, 1.0f, 1.0f ));
					// P13j: rigid on the Bomb bone; P15c: on the virtual Bomb of a model without one (sas.mdl)
					matrix3x4 anchor = inst->m_pbones[s_anchorBone];
					TF_BackWeapon_ResolveAnchor( phdr, inst->m_pbones, parent->model->name, anchor, NULL );
					m_pModelInstance->m_protationmatrix = anchor.ConcatTransforms( placement );
					if( gEngfuncs.pfnGetCvarFloat( "tf_backweapon_debug" ) >= 2.0f )
					{
						static float s_dbgTime = 0.0f;
						if( tr.time - s_dbgTime > 1.0f )
						{
							s_dbgTime = tr.time;
							const matrix3x4 &am = inst->m_pbones[s_anchorBone];
							Vector o = am.GetOrigin() - parent->origin;
							ALERT( at_console, "TFBACK anchor: origin-player=(%.1f %.1f %.1f) fwd=(%.2f %.2f %.2f) right=(%.2f %.2f %.2f) up=(%.2f %.2f %.2f) playerYaw=%.1f\n", o.x, o.y, o.z,
								am.GetForward().x, am.GetForward().y, am.GetForward().z, am.GetRight().x, am.GetRight().y, am.GetRight().z, am.GetUp().x, am.GetUp().y, am.GetUp().z, parent->angles.y );
						}
					}

					if( gEngfuncs.pfnGetCvarFloat( "tf_backweapon_debug" ) >= 3.0f )
					{
						static float s_dbg3 = 0.0f;
						if( tr.time - s_dbg3 > 1.0f )
						{
							s_dbg3 = tr.time;
							const mstudioseqdesc_t *sq = (const mstudioseqdesc_t *)( (const byte *)m_pStudioHeader + m_pStudioHeader->seqindex );
							Vector c = ( Vector( sq->bbmin ) + Vector( sq->bbmax )) * 0.5f;
							Vector w = m_pModelInstance->m_protationmatrix.VectorTransform( c ) - parent->origin;
							Vector ro = m_pModelInstance->m_protationmatrix.GetOrigin() - parent->origin;
							ALERT( at_console, "TFBACK center id=%d bbcenter-player=(%.1f %.1f %.1f) rootorigin-player=(%.1f %.1f %.1f) playerYaw=%.1f\n", tf_back_weapon::TagWeaponId( RI->currententity->curstate.iuser4 ), w.x, w.y, w.z, ro.x, ro.y, ro.z, parent->angles.y );
						}
					}
					if( gEngfuncs.pfnGetCvarFloat( "tf_backweapon_debug" ) >= 4.0f )
					{
						// P13j: one TFBACK pen line per second per player slot: the gun's deepest point against the back-most skin of the torso, the head and the right arm (negative = inside)
						static float s_dbg4[65];
						const int slotIdx = ( parent->index > 0 && parent->index < 65 ) ? parent->index : 0;
						if( tr.time - s_dbg4[slotIdx] > 1.0f )
						{
							s_dbg4[slotIdx] = tr.time;
							StudioSetupBones();
							static float s_body[40000 * 3], s_weap[40000 * 3];
							static int s_bodyBone[40000];
							const int nb = tf_back_fit::SkinPlayerFrame( phdr, inst->m_pbones, parent->origin, parent->angles.y, s_body, 40000, 0, s_bodyBone );
							const int nw = tf_back_fit::SkinPlayerFrame( m_pStudioHeader, m_pModelInstance->m_pbones, parent->origin, parent->angles.y, s_weap, 40000 );
							float gap[3] = { 99.0f, 99.0f, 99.0f };
							static const tf_back_fit::BodyRegion regions[3] = { tf_back_fit::BodyRegion::Torso, tf_back_fit::BodyRegion::Head, tf_back_fit::BodyRegion::RightArm };
							for( int ri = 0; ri < 3; ri++ )
							{
								tf_back_fit::Surface surf;
								if( tf_back_fit::BuildRegionSurface( phdr, s_body, nb, s_bodyBone, regions[ri], surf ))
									gap[ri] = tf_back_fit::PenetrationGapMin( surf, s_weap, nw );
							}
							ALERT( at_console, "TFBACK pen id=%d seq=%d gait=%d torso=%.2f head=%.2f rightArm=%.2f 100%% verbatim\n", tf_back_weapon::TagWeaponId( RI->currententity->curstate.iuser4 ), parent->curstate.sequence, parent->curstate.gaitsequence, gap[0], gap[1], gap[2] );
						}
					}
					StudioSetupBones(); // the model's own bones from the new root (the bone cache compares the root, so a moving player recomputes them)
				}
				else
				{
				StudioMergeBones( m_pModelInstance->m_protationmatrix, m_pModelInstance->m_pbones, inst->m_pbones, RI->currentmodel, parent->model );

				mposetobone_t *m = m_pModelInstance->m_pModel->poseToBone;

				// convert bones into compacted GLSL array
				if (has_boneweights)
				{
					for( int i = 0; i < m_pStudioHeader->numbones; i++ )
					{
						matrix3x4 out = m_pModelInstance->m_pbones[i].ConcatTransforms( m->posetobone[i] );
						out.CopyToArray4x3( &m_pModelInstance->m_glstudiobones[i*3] );
						m_pModelInstance->m_studioquat[i] = out.GetQuaternion();
						m_pModelInstance->m_studiopos[i] = out.GetOrigin();
					}
				}
				else
				{
					for( int i = 0; i < m_pStudioHeader->numbones; i++ )
					{
						m_pModelInstance->m_pbones[i].CopyToArray4x3( &m_pModelInstance->m_glstudiobones[i*3] );
						m_pModelInstance->m_studioquat[i] = m_pModelInstance->m_pbones[i].GetQuaternion();
						m_pModelInstance->m_studiopos[i] = m_pModelInstance->m_pbones[i].GetOrigin();
					}
				}
				}
			}
			else
			{
				if( TF_BackWeapon_IsBackEntity( RI->currententity ))
					return; // P13e: the player has no model instance yet (not drawn this frame): nothing to hang the weapon on, no error
				ALERT( at_error, "FollowEntity: %i with model %s has missed parent!\n",
				RI->currententity->index, RI->currentmodel->name );
				return;
			}
		}
		else StudioSetupBones( );

#ifdef TF_DEV_TESTS
		if( RI->currententity->player && RI->currentmodel && RP_NORMALPASS( ))
			TfHitboxNote();	// P15ct.9
		if( tf_killcam_client::Active() && RI->currententity->player && RI->currentmodel && RP_NORMALPASS( ))
		{
			float low = 9999.0f, foot = 9999.0f;
			mstudiobone_t *pbn = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
			for( int bi = 0; bi < m_pStudioHeader->numbones; bi++ )
			{
				const float z = m_pModelInstance->m_pbones[bi].GetOrigin().z;
				low = Q_min( low, z );
				if( !Q_stricmp( pbn[bi].name, "Bip01 L Foot" ) || !Q_stricmp( pbn[bi].name, "Bip01 R Foot" )) foot = Q_min( foot, z );
			}
			const float drift = RI->currententity->origin[2] - tf_killcam_client::DebugSampleZ( RI->currententity->index );
			const float dev = low - ( RI->currententity->origin[2] - ( RI->currententity->curstate.usehull ? 18.0f : 36.0f ));
			if( dev > 4.0f || dev < -4.0f || drift > 1.0f || drift < -1.0f )
			gEngfuncs.Con_DPrintf( "TFKCGROUND draw drift=%.1f dev=%.1f ent=%d z=%.1f lowbone=%.1f footbone=%.1f (floor expected %.1f) seq=%d frame=%.1f hull=%d renderfx=%d\n", drift, dev, RI->currententity->index, RI->currententity->origin[2], low, foot, RI->currententity->origin[2] - ( RI->currententity->curstate.usehull ? 18.0f : 36.0f ), RI->currententity->curstate.sequence, RI->currententity->curstate.frame, RI->currententity->curstate.usehull, RI->currententity->curstate.renderfx );
		}
#endif
		// P13h: tf_anim_debug 1: one line per drawn player frame (the crouch-to-stand regression instrument)
		if( RI->currententity->player && RI->currentmodel && gEngfuncs.pfnGetCvarFloat( "tf_anim_debug" ) >= 1.0f )
			TF_AnimDebugLine( m_pStudioHeader, m_pModelInstance->m_pbones, RI->currententity, m_flTfStairIn, m_pModelInstance->m_seqblend, &m_pModelInstance->lerp, (int)gEngfuncs.pfnGetCvarFloat( "tf_anim_debug" ), true );

		// calc attachments only once per frame
		StudioCalcAttachments( m_pModelInstance->m_pbones );
		StudioClientEvents( );

		if( RI->currententity->index > 0 )
		{
			// because RI->currententity may be not equal his index e.g. for viewmodel
			cl_entity_t *ent = GET_ENTITY( RI->currententity->index );
			memcpy( ent->attachment, RI->currententity->attachment, sizeof( Vector ) * 4 );
		}

		// grab the static lighting from world
		StudioStaticLight( RI->currententity, &m_pModelInstance->light );

		model_t *pweaponmodel = NULL;

		if( RI->currententity->curstate.weaponmodel )
		{
			pweaponmodel = IEngineStudio.GetModelByIndex( RI->currententity->curstate.weaponmodel );
			if( !TF_IsStudioModel( pweaponmodel ))
				pweaponmodel = NULL;	// P13n: a sprite, a brush or an unloaded model has no studio header
		}

		if (pweaponmodel && RI->currentmodel)
		{
			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( pweaponmodel );

			StudioMergeBones( m_pModelInstance->m_protationmatrix, m_pModelInstance->m_pwpnbones, m_pModelInstance->m_pbones, pweaponmodel, RI->currentmodel );

			// P11e: the weapon (p_) model's attachment 0 is its muzzle (asset convention); without one use the body's attachment 0
			{
				mstudioattachment_t *pwa = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);

				if( m_pStudioHeader->numattachments > 0 && pwa[0].bone >= 0 && pwa[0].bone < m_pStudioHeader->numbones )
					m_pModelInstance->weaponMuzzle = m_pModelInstance->m_pwpnbones[pwa[0].bone].VectorTransform( Vector( pwa[0].org ));
				else
					m_pModelInstance->weaponMuzzle = m_pModelInstance->attachment[0].origin;

				m_pModelInstance->weaponMuzzleFrame = tr.realframecount;
			}

#ifdef TF_DEV_TESTS
			// P15az.6: tf_dev_shield_cl 1: the drawn pose of the held shield (the truth the server's box is compared with), one TFSHIELDCL line per second per player
			if( gEngfuncs.pfnGetCvarFloat( "tf_dev_shield_cl" ) > 0.0f && RI->currententity->player )
			{
				static float s_nextLog = 0.0f;
				if( tr.time > s_nextLog )
				{
					s_nextLog = tr.time + 1.0f;
					const mstudiobone_t *wb = (const mstudiobone_t *)( (const byte *)m_pStudioHeader + m_pStudioHeader->boneindex );
					const studiohdr_t *ph = (const studiohdr_t *)IEngineStudio.Mod_Extradata( RI->currentmodel );
					const mstudiobone_t *pb = (const mstudiobone_t *)( (const byte *)ph + ph->boneindex );
					int sh = -1, hand = -1;
					for( int i = 0; i < m_pStudioHeader->numbones; i++ ) if( !Q_stricmp( wb[i].name, "shield" )) sh = i;
					for( int i = 0; i < ph->numbones; i++ ) if( !Q_stricmp( pb[i].name, "Bip01 L Hand" )) hand = i;
					if( sh >= 0 && hand >= 0 )
					{
						const Vector po = RI->currententity->origin;
						const matrix3x4 &hm = m_pModelInstance->m_pbones[hand], &sm = m_pModelInstance->m_pwpnbones[sh];
						const Vector ho = hm.GetOrigin() - po, so = sm.GetOrigin() - po;
						ALERT( at_console, "TFSHIELDCL ent=%d seq=%d gait=%d frame=%.2f blend=%d,%d ctrl=%d,%d yaw=%.1f hand-origin=(%.1f %.1f %.1f) hand-fwd=(%.2f %.2f %.2f) hand-up=(%.2f %.2f %.2f) shield-origin=(%.1f %.1f %.1f) shield-fwd=(%.2f %.2f %.2f) shield-up=(%.2f %.2f %.2f)\n",
							RI->currententity->index, RI->currententity->curstate.sequence, RI->currententity->curstate.gaitsequence, RI->currententity->curstate.frame, RI->currententity->curstate.blending[0], RI->currententity->curstate.blending[1],
							RI->currententity->curstate.controller[0], RI->currententity->curstate.controller[1], RI->currententity->angles.y, ho.x, ho.y, ho.z, hm.GetForward().x, hm.GetForward().y, hm.GetForward().z, hm.GetUp().x, hm.GetUp().y, hm.GetUp().z,
							so.x, so.y, so.z, sm.GetForward().x, sm.GetForward().y, sm.GetForward().z, sm.GetUp().x, sm.GetUp().y, sm.GetUp().z );
					}
				}
			}
#endif
			mposetobone_t *m = pweaponmodel->poseToBone;

			// convert bones into compacted GLSL array
			if (has_boneweights)
			{
				for( int i = 0; i < m_pStudioHeader->numbones; i++ )
				{
					matrix3x4 out = m_pModelInstance->m_pwpnbones[i].ConcatTransforms( m->posetobone[i] );
					out.CopyToArray4x3( &m_pModelInstance->m_glweaponbones[i*3] );
					m_pModelInstance->m_weaponquat[i] = out.GetQuaternion();
					m_pModelInstance->m_weaponpos[i] = out.GetOrigin();
				}
			}
			else
			{
				for( int i = 0; i < m_pStudioHeader->numbones; i++ )
				{
					m_pModelInstance->m_pwpnbones[i].CopyToArray4x3( &m_pModelInstance->m_glweaponbones[i*3] );
					m_pModelInstance->m_weaponquat[i] = m_pModelInstance->m_pwpnbones[i].GetQuaternion();
					m_pModelInstance->m_weaponpos[i] = m_pModelInstance->m_pwpnbones[i].GetOrigin();
				}
			}

			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( RI->currentmodel );
		}

		// add visible lights to vislight matrix
		R_MarkVisibleLights( m_pModelInstance->lights );

		// now this frame cached
		m_pModelInstance->cached_frame = tr.realframecount;
	}

	if(( m_iDrawModelType == DRAWSTUDIO_RUNEVENTS ) || r_drawentities->value == 2.0f )
		return;

	model_t *pweaponmodel = NULL;
	mbodypart_t *pbodyparts = NULL;

	if( update )
	{
		if( RI->currententity->curstate.weaponmodel )
		{
			pweaponmodel = IEngineStudio.GetModelByIndex( RI->currententity->curstate.weaponmodel );
			if( !TF_IsStudioModel( pweaponmodel ))
				pweaponmodel = NULL;	// P13n: a sprite, a brush or an unloaded model has no studio header
		}
		m_pModelInstance = NULL;
		return;
	}

	// change shared model with instanced model for this entity (it has personal vertex light cache)
	if( m_pModelInstance->m_FlCache != NULL )
		pbodyparts = &m_pModelInstance->m_FlCache->bodyparts.front();
	else if( m_pModelInstance->m_VlCache != NULL )
		pbodyparts = &m_pModelInstance->m_VlCache->bodyparts.front();

	for( int i = 0 ; i < m_pStudioHeader->numbodyparts; i++ )
		AddBodyPartToDrawList( m_pStudioHeader, pbodyparts, i, ( RI->currentlight != NULL ));

	if( RI->currententity->curstate.weaponmodel )
	{
		pweaponmodel = IEngineStudio.GetModelByIndex( RI->currententity->curstate.weaponmodel );
		if( !TF_IsStudioModel( pweaponmodel ))
			pweaponmodel = NULL;	// P13n: a sprite, a brush or an unloaded model has no studio header
	}

	if (pweaponmodel && RI->currentmodel)
	{
		RI->currentmodel = pweaponmodel;
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( RI->currentmodel );

		// add weaponmodel parts
		for( int i = 0 ; i < m_pStudioHeader->numbodyparts; i++ )
			AddBodyPartToDrawList( m_pStudioHeader, NULL, i, ( RI->currentlight != NULL ));
	}

	m_pModelInstance = NULL;
}

/*
=================
RunViewModelEvents

=================
*/
void CStudioModelRenderer :: RunViewModelEvents( void )
{
	if( !CVAR_TO_BOOL( m_pCvarDrawViewModel ))
		return;

	// ignore in thirdperson, camera view or client is died
	if( FBitSet( RI->params, RP_THIRDPERSON ) || ( CL_IsDead() && !tf_killcam_client::Active()) || !UTIL_IsLocal( RI->view.entity ))	// P15ca.14: a killcam shows the killer's view model to the dead
		return;

	if( !RP_NORMALPASS( )) return;

	if( !IEngineStudio.Mod_Extradata( GET_VIEWMODEL()->model ))
		return;

	RI->currententity = GET_VIEWMODEL();
	RI->currentmodel = RI->currententity->model;
	if( !RI->currentmodel ) return;

	RI->currententity->curstate.renderamt = R_ComputeFxBlend( RI->currententity );

	// tell the particle system about visibility
	RI->currententity->curstate.messagenum = r_currentMessageNum;

	m_iDrawModelType = DRAWSTUDIO_RUNEVENTS;

	SET_CURRENT_ENTITY( RI->currententity );
	AddStudioModelToDrawList( RI->currententity );
	SET_CURRENT_ENTITY( NULL );

	m_iDrawModelType = DRAWSTUDIO_NORMAL;
	RI->currententity = NULL;
	RI->currentmodel = NULL;
}

/*
====================
ViewModelProfile

P15bu.1: the view-model settings of a v_ model, read from the "viewmodel" block of its own key-values (tf_viewmodel_style.h). No block: the GoldSrc profile, exactly the
code before this task. A block with a bad value: GoldSrc plus one TFVIEWMODEL warning per model per session. Cached for the last model.
====================
*/
const tf_viewmodel_style::Profile &CStudioModelRenderer :: ViewModelProfile( model_t *mod )
{
	static const tf_viewmodel_style::Profile goldSrc;

#ifdef TF_DEV_TESTS
	// test-build tools: tf_dev_viewmodel_goldsrc 1 forces the GoldSrc profile, tf_dev_viewmodel_fov > 0 treats the model as if its block said that fov (znear 1)
	{
		static tf_viewmodel_style::Profile forced;
		if( gEngfuncs.pfnGetCvarFloat( "tf_dev_viewmodel_goldsrc" ) != 0.0f )
			return goldSrc;
		const float devFov = gEngfuncs.pfnGetCvarFloat( "tf_dev_viewmodel_fov" );
		if( devFov > 0.0f )
		{
			forced.fromModel = true;
			forced.fov = devFov;
			forced.zNear = tf_viewmodel_style::kDefaultZNear;
			return forced;
		}
	}
#endif

	if( !mod || mod->type != mod_studio )
		return goldSrc;

	if( mod == m_profileModel && !Q_stricmp( mod->name, m_profileName ))
		return m_profile;

	const studiohdr_t *hdr = (const studiohdr_t *)IEngineStudio.Mod_Extradata( mod );
	if( !hdr )
		return goldSrc;	// not loaded yet: ask again next frame

	tf_viewmodel_style::Profile p;
	const tf_viewmodel_style::ParseResult r = tf_viewmodel_style::ParseFromHeader( hdr, p );
	if( r != tf_viewmodel_style::ParseResult::Ok )
	{
		p = tf_viewmodel_style::Profile();
		if( r != tf_viewmodel_style::ParseResult::NoBlock )
		{
			static std::set<std::string> warned;
			if( warned.insert( mod->name ).second )
				gEngfuncs.Con_DPrintf( "TFVIEWMODEL warning model=%s reason=%s\n", mod->name, tf_viewmodel_style::ParseResultName( r ));
		}
	}

	m_profileModel = mod;
	Q_strncpy( m_profileName, mod->name, sizeof( m_profileName ));
	m_profile = p;
	return m_profile;
}

// P15bu.1: the profile of the view model the player holds (r_view.cpp places the model by it)
const tf_viewmodel_style::Profile &R_ViewModelProfile( void )
{
	return g_StudioRenderer.ViewModelProfile( MODEL_HANDLE( gHUD.m_iViewModelIndex ));
}

bool CStudioModelRenderer :: ComputeCustomFov( matrix4x4 &projMatrix, matrix4x4 &worldViewProjMatrix )
{
	// bound FOV values
	if( m_pCvarViewmodelFov->value < 50 )
		gEngfuncs.Cvar_SetValue( "cl_viewmodel_fov", 50 );
	else if( m_pCvarViewmodelFov->value > 120 )
		gEngfuncs.Cvar_SetValue( "cl_viewmodel_fov", 120 );

	if (m_pCvarViewmodelZNear->value <= 0.0)
		m_pCvarViewmodelZNear->value = 4.0f;

	// any other draw type: the world projection, unchanged
	if( m_iDrawModelType != DRAWSTUDIO_VIEWMODEL )
		return false;

	// P15bu.1: the profile of the model (GoldSrc when it has no block, then the legacy arithmetic inside Compute)
	model_t *vmodel = MODEL_HANDLE( gHUD.m_iViewModelIndex );
	const tf_viewmodel_style::Profile &profile = ViewModelProfile( vmodel );
	float worldFovX = RI->view.fov_x;
	const float worldFovY = V_CalcFov( worldFovX, ScreenWidth, ScreenHeight );
	const tf_viewmodel_style::Projection pr = tf_viewmodel_style::Compute( profile, m_pCvarViewmodelFov->value, m_pCvarViewmodelZNear->value, RI->view.fov_x, worldFovY, ScreenWidth, ScreenHeight );

	// Adjust the viewmodel's FOV to move with any FOV offsets on the viewer's end
	m_flViewmodelFov = pr.fovX;

	if( vmodel != m_profileLogModel || ScreenWidth != m_profileLogW || ScreenHeight != m_profileLogH || ( profile.fromModel ? 1 : 0 ) != m_profileLogKind )
	{
		m_profileLogModel = vmodel;
		m_profileLogKind = profile.fromModel ? 1 : 0;
		m_profileLogW = ScreenWidth;
		m_profileLogH = ScreenHeight;
		char fovText[16];
		if( profile.fromModel ) Q_snprintf( fovText, sizeof( fovText ), "%.2f", profile.fov ); else Q_strcpy( fovText, "-" );
		gEngfuncs.Con_DPrintf( "TFVIEWMODEL model=%s profile=%s fov=%s fovX=%.2f fovY=%.2f znear=%.2f up=%.2f custom=%d\n", vmodel ? vmodel->name : "-", profile.fromModel ? "model" : "goldsrc",
			fovText, pr.fovX, pr.fovY, pr.zNear, tf_viewmodel_style::OriginUp( profile, gEngfuncs.pfnGetCvarFloat( "viewsize" )), pr.custom ? 1 : 0 );
	}

	if( pr.custom )
	{
		const float fov_x = pr.fovX, fov_y = pr.fovY;
		projMatrix = RI->view.projectionMatrix;
		worldViewProjMatrix = RI->view.worldProjectionMatrix;
		R_SetupProjectionMatrix( fov_x, fov_y, RI->view.projectionMatrix, pr.zNear );
		RI->view.worldProjectionMatrix = RI->view.projectionMatrix.Concat( RI->view.worldMatrix );
		RI->view.worldProjectionMatrix.CopyToArray( RI->glstate.modelviewProjectionMatrix );
		RI->view.projectionMatrix.CopyToArray( RI->glstate.projectionMatrix );

		pglMatrixMode( GL_PROJECTION );
		pglLoadMatrixf( RI->glstate.projectionMatrix );

		return true;
	}

	return false;
}

void CStudioModelRenderer :: RestoreNormalFov( matrix4x4 &projMatrix, matrix4x4 &worldViewProjMatrix )
{
	// restore original matrix
	RI->view.projectionMatrix = projMatrix;
	RI->view.worldProjectionMatrix = worldViewProjMatrix;
	RI->view.worldProjectionMatrix.CopyToArray( RI->glstate.modelviewProjectionMatrix );
	RI->view.projectionMatrix.CopyToArray( RI->glstate.projectionMatrix );

	pglMatrixMode( GL_PROJECTION );
	pglLoadMatrixf( RI->glstate.projectionMatrix );
}

/*
=================
DrawViewModel

=================
*/
void CStudioModelRenderer :: DrawViewModel( void )
{
	cl_entity_t	*view = GET_VIEWMODEL();

	if( !CVAR_TO_BOOL( m_pCvarDrawViewModel ))
		return;

	// ignore in thirdperson, camera view or client is died
	if( FBitSet( RI->params, RP_THIRDPERSON ) || ( CL_IsDead() && !tf_killcam_client::Active()) || !UTIL_IsLocal( RI->view.entity ))	// P15ca.14
		return;

	// P15be.1: the weapon is hidden in the intermission view
	if( V_IntermissionActive( ))
		return;

	if( !RP_NORMALPASS( ) )
		return;

	// TF P11o (human requirement): the v_ model is not drawn while the scope zoom is shown. The same scope state as the overlay,
	// so it is never visible inside the scope and never missing outside it.
	if( TF_ScopeHidesViewModel( ))
		return;

	// tell the particle system about visibility
	view->curstate.messagenum = r_currentMessageNum;

	// hack the depth range to prevent view model from poking into walls
	GL_DepthRange( gldepthmin, gldepthmin + 0.3f * ( gldepthmax - gldepthmin ));

	// backface culling for left-handed weapons
	// TF (P11g): always mirrored
	if( tf_viewmodel::kMirrored )
		GL_FrontFace( !glState.frontFace );

	m_iDrawModelType = DRAWSTUDIO_VIEWMODEL;
	RI->frame.solid_meshes.RemoveAll();
	RI->frame.trans_list.RemoveAll();
	view->curstate.weaponmodel = 0;

	matrix4x4 projMatrix, worldViewProjMatrix;

	bool bCustom = ComputeCustomFov( projMatrix, worldViewProjMatrix );

	// prevent ugly blinking when weapon is changed
	view->model = MODEL_HANDLE( gHUD.m_iViewModelIndex );

	// copy viewhands modelindx into weaponmodel
	if( view->index > 0 )
	{
		cl_entity_t *ent = GET_ENTITY( view->index );
		view->curstate.weaponmodel = ent->curstate.iuser3;
	}

	// we can't draw head shield and viewmodel for once call
	// because water blur separates them
	// P15cg.3: a view model at 0 % (a still ghost) is not drawn; its events and animation still run (RunViewModelEvents)
	if( tf_viewmodel_opacity_client::DrawnThisFrame( ))
	{
		AddStudioModelToDrawList( view );
		// P15db.4: the ACOG of the gun in the hand, in the same pass and projection as the view model (the CS:S fov and near plane of the Galil and the M4A1 included)
		cl_entity_t *acog = TF_Attach_ViewEntity( view );
		if( acog )
			AddStudioModelToDrawList( acog );
	}

	RenderSolidStudioList();
	R_RenderTransList();

	if( bCustom ) RestoreNormalFov( projMatrix, worldViewProjMatrix );

	// restore depth range
	GL_DepthRange( gldepthmin, gldepthmax );

	// backface culling for left-handed weapons
	// TF (P11g): always mirrored
	if( tf_viewmodel::kMirrored )
		GL_FrontFace( !glState.frontFace );

	m_iDrawModelType = DRAWSTUDIO_NORMAL;
	GL_BindShader( NULL );
}

void CStudioModelRenderer :: DrawMeshFromBuffer( const vbomesh_t *mesh )
{
	pglBindVertexArray( mesh->vao );

	if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ))
		pglDrawRangeElements( GL_TRIANGLES, 0, mesh->numVerts - 1, mesh->numElems, GL_UNSIGNED_INT, 0 );
	else pglDrawElements( GL_TRIANGLES, mesh->numElems, GL_UNSIGNED_INT, 0 );

	r_stats.c_total_tris += (mesh->numElems / 3);
	r_stats.num_flushes_total++;
}

void CStudioModelRenderer :: BuildMeshListForLight( CDynLight *pl, bool solid )
{
	Vector bounds[2];
	const bool skipCulling = CVAR_TO_BOOL(r_nocull);
	RI->frame.light_meshes.RemoveAll();

	if( solid )
	{
		// check solid meshes for light intersection
		for( int i = 0; i < RI->frame.solid_meshes.Count(); i++ )
		{
			CSolidEntry *entry = &RI->frame.solid_meshes[i];
			StudioGetBounds( entry, bounds );

			if( !skipCulling && pl->frustum.CullBoxFast( bounds[0], bounds[1] ))
				continue;	// no interaction

			// setup the global pointers
			if( !StudioSetEntity( entry ))
				continue;

			if( FBitSet( RI->currententity->curstate.effects, EF_FULLBRIGHT ))
				continue;

			AddMeshToDrawList( m_pStudioHeader, entry->m_pMesh, true );
		}
	}
	else
	{
		// check trans meshes for light intersection
		for( int i = 0; i < RI->frame.trans_list.Count(); i++ )
		{
			CTransEntry *entry = &RI->frame.trans_list[i];

			if( entry->m_bDrawType != DRAWTYPE_MESH )
				continue;

			StudioGetBounds( entry, bounds );
			if( !skipCulling && pl->frustum.CullBoxFast( bounds[0], bounds[1] ))
				continue;	// no interaction

			// setup the global pointers
			if( !StudioSetEntity( entry ))
				continue;

			if( FBitSet( RI->currententity->curstate.effects, EF_FULLBRIGHT ))
				continue;

			AddMeshToDrawList( m_pStudioHeader, entry->m_pMesh, true );
		}
	}
}

void CStudioModelRenderer :: DrawLightForMeshList( CDynLight *pl )
{
	pglBlendFunc( GL_ONE, GL_ONE );
	float y2 = (float)RI->view.port[3] - pl->h - pl->y;
	pglScissor( pl->x, y2, pl->w, pl->h );

	// sorting list to reduce shader switches
	if( !CVAR_TO_BOOL( cv_nosort ))
		RI->frame.light_meshes.Sort( SortSolidMeshes );

	pglAlphaFunc( GL_GEQUAL, 0.5f );
	RI->currententity = NULL;
	RI->currentmodel = NULL;
	m_pCurrentMaterial = NULL;

	for( int i = 0; i < RI->frame.light_meshes.Count(); i++ )
	{
		CSolidEntry *entry = &RI->frame.light_meshes[i];
		DrawSingleMesh(entry, ( i == 0 ), true);
	}

	GL_Cull( GL_FRONT );
}

void CStudioModelRenderer :: RenderDynLightList( bool solid )
{
	if( FBitSet( RI->params, RP_ENVVIEW|RP_SKYVIEW ))
		return;

	if( !FBitSet( RI->view.flags, RF_HASDYNLIGHTS ))
		return;

	if( R_FullBright( )) return;

	GL_DEBUG_SCOPE();
	GL_Blend( GL_TRUE );
	GL_AlphaTest( GL_FALSE );
	GL_DepthMask( GL_FALSE );

	CDynLight *pl = tr.dlights;

	for( int i = 0; i < MAX_DLIGHTS; i++, pl++ )
	{
		if( pl->Expired( )) continue;

		if( pl->type == LIGHT_SPOT || pl->type == LIGHT_OMNI )
		{
			if( !pl->Active( )) continue;

			if( !Mod_CheckBoxVisible( pl->absmin, pl->absmax ))
				continue;

			if( R_CullFrustum( &pl->frustum ))
				continue;

			pglEnable( GL_SCISSOR_TEST );
		}
		else
		{
			// couldn't use scissor for sunlight
			pglDisable( GL_SCISSOR_TEST );
		}

		RI->currentlight = pl;

		// draw world from light position
		BuildMeshListForLight( pl, solid );

		if( !RI->frame.light_meshes.Count( ))
			continue;	// no interaction with this light?

		DrawLightForMeshList( pl );
	}

	GL_SelectTexture( glConfig.max_texture_units - 1 ); // force to cleanup all the units
	pglDisable( GL_SCISSOR_TEST );
	GL_CleanUpTextureUnits( 0 );
	RI->currentlight = NULL;
}

word CStudioModelRenderer :: ShaderSceneForward( mstudiomaterial_t *mat, int lightmode, bool bone_weighting, int numbones )
{
	char glname[64];
	char options[MAX_OPTIONS_LENGTH];
	bool shader_use_screencopy = false;
	bool using_screenrect = false;
	bool using_cubemaps = false;
	bool has_normalmap = false;

	// P15at: no current entity while models load during a multiplayer map change: read a normal entity
	const cl_entity_t *e = RI->currententity ? RI->currententity : tf_load_entity::Fallback();

	if( mat->forwardScene.IsValid() && mat->lastRenderMode == e->curstate.rendermode )
		return mat->forwardScene.GetHandle(); // valid

	bool flagAdditive = FBitSet(mat->flags, STUDIO_NF_ADDITIVE);
	bool flagMasked = FBitSet(mat->flags, STUDIO_NF_MASKED);
	bool texTransparent = flagAdditive || flagMasked;
	bool texAlphaToCoverage = FBitSet(mat->flags, STUDIO_NF_ALPHATOCOVERAGE);
	bool usingAlphaBlend = texTransparent && FBitSet(mat->flags, STUDIO_NF_HAS_ALPHA) && !texAlphaToCoverage;
	bool usingAdditiveBlend = FBitSet( mat->flags, STUDIO_NF_TF_ADDITIVE_BLEND ) != 0; // P14j
	bool usingAberrations = mat->aberrationScale > 0.0f;
	bool usingRefractions = mat->refractScale > 0.0f;

	Q_strncpy( glname, "forward/scene_studio", sizeof( glname ));
	memset( options, 0, sizeof( options ));

	if( numbones == 1 )
		GL_AddShaderDirective( options, "MAXSTUDIOBONES 1" );

	if( bone_weighting )
		GL_AddShaderDirective( options, "APPLY_BONE_WEIGHTING" );

	if( FBitSet( mat->flags, STUDIO_NF_CHROME ))
		GL_AddShaderDirective( options, "HAS_CHROME" );

	if( e->curstate.rendermode == kRenderTransAdd || e->curstate.rendermode == kRenderGlow )
	{
		// additive and glow is always fullbright
		GL_AddShaderDirective( options, "LIGHTING_FULLBRIGHT" );

		//if( e->curstate.rendermode == kRenderTransAdd )
		//	shader_use_screencopy = true;
	}
	else if( FBitSet( mat->flags, STUDIO_NF_FULLBRIGHT ) || R_FullBright() || FBitSet( e->curstate.effects, EF_FULLBRIGHT ))
	{
		GL_AddShaderDirective( options, "LIGHTING_FULLBRIGHT" );
	}
	else
	{
		if (CVAR_TO_BOOL(cv_brdf))
		{
			GL_AddShaderDirective(options, "APPLY_PBS");
			using_cubemaps = true;
		}

		if( lightmode == LIGHTSTATIC_VERTEX )
			GL_AddShaderDirective( options, "VERTEX_LIGHTING" );
		else if( lightmode == LIGHTSTATIC_SURFACE )
			GL_AddShaderDirective( options, "SURFACE_LIGHTING" );
		else if( FBitSet( mat->flags, STUDIO_NF_FLATSHADE ))
			GL_AddShaderDirective( options, "LIGHTING_FLATSHADE" );

		if( lightmode == LIGHTSTATIC_SURFACE )
		{
			// process lightstyles
			for( int i = 0; i < MAXLIGHTMAPS && m_pModelInstance->styles[i] != LS_NONE; i++ )
			{
				if (!R_UseSkyLightstyle(m_pModelInstance->styles[i]))
					continue;	// skip the sunlight due realtime sun is enabled

				GL_AddShaderDirective( options, va( "APPLY_STYLE%i", i ));
			}

			if( FBitSet( world->features, WORLD_HAS_DELUXEMAP ))
				GL_AddShaderDirective( options, "HAS_DELUXEMAP" );
		}

		// debug visualization
		if( r_lightmap->value > 0.0f && r_lightmap->value <= 2.0f )
		{
			if( r_lightmap->value == 1.0f && worldmodel->lightdata )
				GL_AddShaderDirective( options, "LIGHTMAP_DEBUG" );
			else if( r_lightmap->value == 2.0f && FBitSet( world->features, WORLD_HAS_DELUXEMAP ))
				GL_AddShaderDirective( options, "LIGHTVEC_DEBUG" );
		}

		// deluxemap required
		if( !RP_CUBEPASS() && ( CVAR_TO_BOOL( cv_bump ) && FBitSet( world->features, WORLD_HAS_DELUXEMAP ) && FBitSet( mat->flags, STUDIO_NF_NORMALMAP )))
		{
			has_normalmap = true;
			GL_AddShaderDirective( options, "HAS_NORMALMAP" );
			GL_EncodeNormal( options, mat->gl_normalmap_id );
			GL_AddShaderDirective( options, "COMPUTE_TBN" );
		}

		// parallax mapping
		if (FBitSet(mat->flags, STUDIO_NF_HEIGHTMAP) && mat->reliefScale > 0.0f)
		{
			if (cv_parallax->value > 0.0f)
			{
				if (cv_parallax->value == 1.0f)
					GL_AddShaderDirective(options, "PARALLAX_SIMPLE");
				else if (cv_parallax->value >= 2.0f)
					GL_AddShaderDirective(options, "PARALLAX_OCCLUSION");
			}
		}

		// deluxemap required
		if( !RP_CUBEPASS() && ( CVAR_TO_BOOL( cv_specular ) && FBitSet( world->features, WORLD_HAS_DELUXEMAP ) && FBitSet( mat->flags, STUDIO_NF_GLOSSMAP )))
			GL_AddShaderDirective( options, "HAS_GLOSSMAP" );

		if( FBitSet( mat->flags, STUDIO_NF_LUMA ))
			GL_AddShaderDirective( options, "HAS_LUMA" );
	}

	if (has_normalmap)
	{
		if (usingAberrations) {
			GL_AddShaderDirective(options, "APPLY_ABERRATION");
		}
		if (usingRefractions) {
			GL_AddShaderDirective(options, "APPLY_REFRACTION");
		}
	}

	if(( world->num_cubemaps > 0 ) && CVAR_TO_BOOL( r_cubemap ) && (mat->reflectScale > 0.0f) && !RP_CUBEPASS( ))
	{
		GL_AddShaderDirective( options, "REFLECTION_CUBEMAP" );
		using_cubemaps = true;
	}

	if (tr.fogEnabled && !RP_CUBEPASS())
		GL_AddShaderDirective( options, "APPLY_FOG_EXP" );

	// mixed mode: solid & transparent controlled by alpha-channel
	if (texTransparent && e->curstate.rendermode != kRenderGlow)
	{
		if (usingAdditiveBlend) {
			GL_AddShaderDirective(options, "ADDITIVE_BLENDING");
		}
		else if (usingAlphaBlend) {
			GL_AddShaderDirective(options, "ALPHA_BLENDING");
		}
		else if (texAlphaToCoverage && GL_UsingAlphaToCoverage()) 
		{
			if (GL_Support(R_A2C_DITHER_CONTROL)) 
			{
				// enable macro only when we're disabled dithering for A2C
				GL_AddShaderDirective(options, "ALPHA_TO_COVERAGE");
			}
		}
	}

	//if( e->curstate.rendermode == kRenderTransColor || e->curstate.rendermode == kRenderTransTexture )
	//	shader_use_screencopy = true;

	if (has_normalmap && texTransparent && (usingAberrations || usingRefractions)) {
		shader_use_screencopy = true;
	}

	if( shader_use_screencopy )
		GL_AddShaderDirective( options, "USING_SCREENCOPY" );

	if( FBitSet( mat->flags, STUDIO_NF_HAS_DETAIL ) && CVAR_TO_BOOL( r_detailtextures ))
		GL_AddShaderDirective( options, "HAS_DETAIL" );

	word shaderNum = GL_FindUberShader( glname, options );
	if( !shaderNum )
	{
		SetBits( mat->flags, STUDIO_NF_NODRAW );
		return 0; // something bad happens
	}

	if( shader_use_screencopy )
		GL_AddShaderFeature( shaderNum, SHADER_USE_SCREENCOPY );

	if( using_cubemaps )
		GL_AddShaderFeature( shaderNum, SHADER_USE_CUBEMAPS );

	// done
	mat->lastRenderMode = e->curstate.rendermode;
	ClearBits( mat->flags, STUDIO_NF_NODRAW );
	mat->forwardScene.SetShader( shaderNum );

	return shaderNum;
}

word CStudioModelRenderer :: ShaderLightForward( CDynLight *dl, mstudiomaterial_t *mat, bool bone_weighting, int numbones )
{
	char glname[64];
	char options[MAX_OPTIONS_LENGTH];
	int32_t lightShadowType = !FBitSet(dl->flags, DLF_NOSHADOWS) ? 0 : 1;

	switch( dl->type )
	{
		case LIGHT_SPOT:
			if (mat->forwardLightSpot[lightShadowType].IsValid()) {
				return mat->forwardLightSpot[lightShadowType].GetHandle(); // valid
			}
			break;
		case LIGHT_OMNI:
			if (mat->forwardLightOmni[lightShadowType].IsValid()) {
				return mat->forwardLightOmni[lightShadowType].GetHandle(); // valid
			}
			break;
		case LIGHT_DIRECTIONAL:
			if (mat->forwardLightProj.IsValid()) {
				return mat->forwardLightProj.GetHandle(); // valid
			}
			break;
	}

	Q_strncpy( glname, "forward/light_studio", sizeof( glname ));
	memset( options, 0, sizeof( options ));

	switch( dl->type )
	{
	case LIGHT_SPOT:
		GL_AddShaderDirective( options, "LIGHT_SPOT" );
		break;
	case LIGHT_OMNI:
		GL_AddShaderDirective( options, "LIGHT_OMNI" );
		break;
	case LIGHT_DIRECTIONAL:
		GL_AddShaderDirective( options, "LIGHT_PROJ" );
		break;
	}

	if( numbones == 1 )
		GL_AddShaderDirective( options, "MAXSTUDIOBONES 1" );

	if( bone_weighting )
		GL_AddShaderDirective( options, "APPLY_BONE_WEIGHTING" );

	if( FBitSet( mat->flags, STUDIO_NF_CHROME ))
		GL_AddShaderDirective( options, "HAS_CHROME" );

	if( CVAR_TO_BOOL( cv_brdf ))
		GL_AddShaderDirective( options, "APPLY_PBS" );

	if( FBitSet( mat->flags, STUDIO_NF_HAS_DETAIL ) && CVAR_TO_BOOL( r_detailtextures ))
		GL_AddShaderDirective( options, "HAS_DETAIL" );

	if( CVAR_TO_BOOL( cv_bump ) && FBitSet( mat->flags, STUDIO_NF_NORMALMAP ) && !FBitSet( dl->flags, DLF_NOBUMP ))
	{
		GL_AddShaderDirective( options, "HAS_NORMALMAP" );
		GL_EncodeNormal( options, mat->gl_normalmap_id );
		GL_AddShaderDirective( options, "COMPUTE_TBN" );
	}

	// parallax mapping
	if (FBitSet(mat->flags, STUDIO_NF_HEIGHTMAP) && mat->reliefScale > 0.0f)
	{
		if (cv_parallax->value > 0.0f)
		{
			if (cv_parallax->value == 1.0f)
				GL_AddShaderDirective(options, "PARALLAX_SIMPLE");
			else if (cv_parallax->value >= 2.0f)
				GL_AddShaderDirective(options, "PARALLAX_OCCLUSION");
		}
	}

	// debug visualization
	if( r_lightmap->value > 0.0f && r_lightmap->value <= 2.0f )
	{
		if( r_lightmap->value == 1.0f && worldmodel->lightdata )
			GL_AddShaderDirective( options, "LIGHTMAP_DEBUG" );
		else if( r_lightmap->value == 2.0f && FBitSet( world->features, WORLD_HAS_DELUXEMAP ))
			GL_AddShaderDirective( options, "LIGHTVEC_DEBUG" );
	}

	if( CVAR_TO_BOOL( cv_specular ) && FBitSet( mat->flags, STUDIO_NF_GLOSSMAP ))
		GL_AddShaderDirective( options, "HAS_GLOSSMAP" );

	if( CVAR_TO_BOOL( r_shadows ) && !FBitSet( dl->flags, DLF_NOSHADOWS ))
	{
		int shadow_smooth_type = static_cast<int>(r_shadows->value);
		if( dl->type == LIGHT_DIRECTIONAL && CVAR_TO_BOOL( r_sunshadows ))
		{
			GL_AddShaderDirective( options, "APPLY_SHADOW" );
			if (shadow_smooth_type == 4)
				GL_AddShaderDirective(options, "SHADOW_VOGEL_DISK");
		}
		else
		{
			GL_AddShaderDirective( options, "APPLY_SHADOW" );
			if (shadow_smooth_type == 2)
				GL_AddShaderDirective(options, "SHADOW_PCF2X2");
			else if (shadow_smooth_type == 3)
				GL_AddShaderDirective(options, "SHADOW_PCF3X3");
			else if (shadow_smooth_type == 4)
				GL_AddShaderDirective(options, "SHADOW_VOGEL_DISK");
		}
	}

	word shaderNum = GL_FindUberShader( glname, options );

	if( !shaderNum )
	{
		if( dl->type == LIGHT_DIRECTIONAL )
			SetBits( mat->flags, STUDIO_NF_NOSUNLIGHT );
		else SetBits( mat->flags, STUDIO_NF_NODLIGHT );

		return 0; // something bad happens
	}

	// done
	switch( dl->type )
	{
	case LIGHT_SPOT:
		mat->forwardLightSpot[lightShadowType].SetShader(shaderNum);
		ClearBits( mat->flags, STUDIO_NF_NODLIGHT );
		break;
	case LIGHT_OMNI:
		mat->forwardLightOmni[lightShadowType].SetShader( shaderNum );
		ClearBits( mat->flags, STUDIO_NF_NODLIGHT );
		break;
	case LIGHT_DIRECTIONAL:
		mat->forwardLightProj.SetShader( shaderNum );
		ClearBits( mat->flags, STUDIO_NF_NOSUNLIGHT );
		break;
	}

	return shaderNum;
}

word CStudioModelRenderer :: ShaderSceneDepth( mstudiomaterial_t *mat, bool bone_weighting, int numbones )
{
	char glname[64];
	char options[MAX_OPTIONS_LENGTH];

	if( mat->forwardDepth.IsValid( ))
		return mat->forwardDepth.GetHandle(); // valid

	Q_strncpy( glname, "forward/depth_studio", sizeof( glname ));
	memset( options, 0, sizeof( options ));

	if( numbones == 1 )
		GL_AddShaderDirective( options, "MAXSTUDIOBONES 1" );

	if( bone_weighting )
		GL_AddShaderDirective( options, "APPLY_BONE_WEIGHTING" );

	word shaderNum = GL_FindUberShader( glname, options );
	if( !shaderNum ) return 0; // something bad happens

	mat->forwardDepth.SetShader( shaderNum );

	return shaderNum;
}

// P15ck.1: true only while RenderTransMesh draws (the translucent pass restores the depth mask after the mesh)
static bool g_bTransMeshPass = false;
#ifdef TF_DEV_TESTS
extern bool TF_GhostDepthLogOn( void );
extern bool TF_GhostDepthLegacy( void );
#endif

void CStudioModelRenderer :: DrawSingleMesh( CSolidEntry *entry, bool force, bool specialPass )
{
	bool	cache_has_changed = false;
	static int cached_lightmap = -1;
	Vector4D	lightstyles, lightdir;
	bool	weapon_model = false;
	float	r, g, b, a, *v;
	int	map;

	if( entry->m_bDrawType != DRAWTYPE_MESH )
		return;

	if( RI->currentmodel != entry->m_pRenderModel )
		cache_has_changed = true;

	if( RI->currententity != entry->m_pParentEntity )
		cache_has_changed = true;

	RI->currentmodel = entry->m_pRenderModel;
	cl_entity_t *e = RI->currententity = entry->m_pParentEntity;
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( RI->currentmodel );
	int m_skinnum = bound( 0, RI->currententity->curstate.skin, MAXSTUDIOSKINS - 1 );

	ASSERT( RI->currententity->modelhandle != INVALID_HANDLE );

	ModelInstance_t *inst = m_pModelInstance = &m_ModelInstances[e->modelhandle];
	int num_bones = Q_min( m_pStudioHeader->numbones, glConfig.max_skinning_bones );
	vbomesh_t *pMesh = entry->m_pMesh;
	mstudiomaterial_t *mat;

	if( pMesh->lightmapnum != cached_lightmap )
	{
		cached_lightmap = pMesh->lightmapnum;
		cache_has_changed = true;
	}

	short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
	if( m_skinnum != 0 && m_skinnum < m_pStudioHeader->numskinfamilies )
		pskinref += (m_skinnum * m_pStudioHeader->numskinref);

	if( entry->m_pRenderModel == IEngineStudio.GetModelByIndex( e->curstate.weaponmodel ))
		weapon_model = true;

	if (weapon_model)
		mat = &entry->m_pRenderModel->materials[pskinref[pMesh->skinref]];
	else 
		mat = &m_pModelInstance->materials[pskinref[pMesh->skinref]]; // NOTE: use local copy for right cache shadernums

	mstudiolight_t *light = &inst->light;

	if( mat != m_pCurrentMaterial )
		cache_has_changed = true;

	m_pCurrentMaterial = mat;
	bool texHasAlpha = FBitSet(mat->flags, STUDIO_NF_HAS_ALPHA);
	bool texFlagMasked = FBitSet(mat->flags, STUDIO_NF_MASKED);
	bool texAlphaToCoverage = FBitSet(mat->flags, STUDIO_NF_ALPHATOCOVERAGE);

	if( force || ( RI->currentshader != &glsl_programs[entry->m_hProgram] ))
	{
		// force to bind new shader
		GL_BindShader( &glsl_programs[entry->m_hProgram] );	
		cache_has_changed = true;
	}

	bool screenCopyRequired = ScreenCopyRequired(RI->currentshader);
	if( FBitSet( RI->params, RP_SHADOWVIEW ))
	{
		if (texFlagMasked)
		{
			pglAlphaFunc( GL_GEQUAL, 0.5f );
			GL_AlphaTest( GL_TRUE );
		}
		else if (texHasAlpha)
		{
			pglAlphaFunc( GL_GEQUAL, 0.999f );
			GL_AlphaTest( GL_TRUE );
		}
		else GL_AlphaTest( GL_FALSE );
	}
	else
	{
		if (!specialPass)
		{
			if (!screenCopyRequired)
			{
				if (texFlagMasked && texHasAlpha && !texAlphaToCoverage)
				{
					GL_AlphaTest(GL_FALSE);
					GL_Blend(GL_TRUE);
				}
				else if (texFlagMasked)
				{
					GL_AlphaTest(GL_TRUE);
					GL_Blend(GL_FALSE);
				}
				else if (FBitSet(mat->flags, STUDIO_NF_TF_ADDITIVE_BLEND))
				{
					// P14j: GoldSrc additive: black adds nothing, no depth write
					GL_AlphaTest(GL_FALSE);
					GL_Blend(GL_TRUE);
					pglBlendFunc(GL_ONE, GL_ONE);
					GL_DepthMask(GL_FALSE);
				}
				else
				{
					GL_AlphaTest(GL_FALSE);
					GL_Blend(GL_FALSE);
				}
			}
			else
			{
				// we don't need alpha test nor alpha blending, because screencopy used for that
				GL_AlphaTest(GL_FALSE);
				GL_Blend(GL_FALSE);
			}

			// P15cf.7: a studio model in kRenderTransTexture (the ghost seen at 5 - 40 %) blends by its renderamt (the shader writes alpha = texture alpha x renderamt);
			// the translucent pass (RenderTransMesh) has set GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA
			if( e->curstate.rendermode == kRenderTransTexture && !screenCopyRequired )
				GL_Blend( GL_TRUE );

			// P15ck.1: a faded model drawn in the translucent pass tests depth but never writes it: rain, snow and particles behind it show through
			if( g_bTransMeshPass && !screenCopyRequired )
			{
				const bool writes = tf_studio_blend::WritesDepthInTransPass( e->curstate.rendermode, e->curstate.renderamt,
					tf_studio_blend::Classify( mat->flags, texHasAlpha, texAlphaToCoverage ));
				if( !writes
#ifdef TF_DEV_TESTS
					&& !TF_GhostDepthLegacy( )	// tf_dev_ghostdepth_legacy 1: the pre-P15ck.1 behaviour, for the before / after evidence
#endif
					) GL_DepthMask( GL_FALSE );
#ifdef TF_DEV_TESTS
				if( TF_GhostDepthLogOn( )) gEngfuncs.Con_Printf( "TFGHOSTDEPTH ent=%d mode=%d amt=%d depthwrite=%d\n", e->index, e->curstate.rendermode, e->curstate.renderamt, writes ? 1 : 0 );
#endif
			}
		}
		else 
		{
			// in shadow/light pass we shouldn't use alpha blending
			if (FBitSet(mat->flags, STUDIO_NF_MASKED))
				GL_AlphaTest(GL_TRUE);
			else
				GL_AlphaTest(GL_FALSE);
		}
	}

	if (!specialPass)
	{
		if (texFlagMasked && texHasAlpha && texAlphaToCoverage) {
			GL_AlphaToCoverage(true);
		}
		else {
			GL_AlphaToCoverage(false);
		}
	}

	if (FBitSet(mat->flags, STUDIO_NF_TWOSIDE)) {
		GL_Cull(GL_NONE);
	}
	else {
		GL_Cull(GL_FRONT);
	}

	// each transparent surfaces reqiured an actual screencopy
	if (screenCopyRequired && entry->IsTranslucent())
	{
		CTransEntry *trans = (CTransEntry *)entry;
		if (trans->m_bScissorReady)
		{
			trans->RequestScreencopy();
			cache_has_changed = true; // force to refresh uniforms
			r_stats.c_screen_copy++;
		}
	}

	glsl_program_t *shader = RI->currentshader;
	CDynLight *pl = RI->currentlight;	// may be NULL

	// sometime we can't set the uniforms
	if( !cache_has_changed || !shader || !shader->numUniforms || !shader->uniforms )
	{
		// just draw mesh and out
		DrawMeshFromBuffer( pMesh );
		return;
	}

	// setup specified uniforms (and texture bindings)
	for( int i = 0; i < shader->numUniforms; i++ )
	{
		uniform_t *u = &shader->uniforms[i];

		switch( u->type )
		{
		case UT_COLORMAP:
			u->SetValue( mat->gl_diffuse_id.ToInt() );
			break;
		case UT_NORMALMAP:
			u->SetValue( mat->gl_normalmap_id.ToInt() );
			break;
		case UT_GLOSSMAP:
			u->SetValue( mat->gl_specular_id.ToInt() );
			break;
		case UT_DETAILMAP:
			u->SetValue( mat->gl_detailmap_id.ToInt() );
			break;
		case UT_PROJECTMAP:
			if( pl && pl->type == LIGHT_SPOT )
				u->SetValue( pl->spotlightTexture.ToInt() );
			else u->SetValue( tr.whiteTexture.ToInt() );
			break;
		case UT_SHADOWMAP:
		case UT_SHADOWMAP0:
			if( pl ) u->SetValue( pl->shadowTexture[0].ToInt() );
			else u->SetValue( tr.depthTexture.ToInt() );
			break;
		case UT_SHADOWMAP1:
			if( pl ) u->SetValue( pl->shadowTexture[1].ToInt() );
			else u->SetValue( tr.depthTexture.ToInt() );
			break;
		case UT_SHADOWMAP2:
			if( pl ) u->SetValue( pl->shadowTexture[2].ToInt() );
			else u->SetValue( tr.depthTexture.ToInt() );
			break;
		case UT_SHADOWMAP3:
			if( pl ) u->SetValue( pl->shadowTexture[3].ToInt() );
			else u->SetValue( tr.depthTexture.ToInt() );
			break;
		case UT_LIGHTMAP:
			if( pMesh->lightmapnum != -1 )
				u->SetValue( tr.lightmaps[pMesh->lightmapnum].lightmap.ToInt() );
			else u->SetValue( tr.whiteTexture.ToInt() );
			break;
		case UT_DELUXEMAP:
			if( pMesh->lightmapnum != -1 )
				u->SetValue( tr.lightmaps[pMesh->lightmapnum].deluxmap.ToInt() );
			else u->SetValue( tr.whiteTexture.ToInt() );
			break;
		case UT_DECALMAP:
			// unacceptable for studiomodels
			u->SetValue( tr.whiteTexture.ToInt() );
			break;
		case UT_SCREENMAP:
			u->SetValue( tr.screen_color.ToInt() );
			break;
		case UT_DEPTHMAP:
			u->SetValue( tr.screen_depth.ToInt() );
			break;
		case UT_ENVMAP0:
		case UT_ENVMAP:
			if (!RP_CUBEPASS() && inst->cubemap[0] != NULL) {
				u->SetValue(inst->cubemap[0]->texture.ToInt());
			}
			else {
				u->SetValue(world->defaultCubemap.texture.ToInt());
			}
			break;
		case UT_ENVMAP1:
			if (!RP_CUBEPASS() && inst->cubemap[1] != NULL) {
				u->SetValue(inst->cubemap[1]->texture.ToInt());
			}
			else {
				u->SetValue(world->defaultCubemap.texture.ToInt());
			}
			break;
		case UT_SPECULARMAPIBL0:
			if (!RP_CUBEPASS() && inst->cubemap[0] != NULL) {
				u->SetValue(inst->cubemap[0]->textureSpecularIBL.ToInt());
			}
			else {
				u->SetValue(world->defaultCubemap.textureSpecularIBL.ToInt());
			}
			break;
		case UT_SPECULARMAPIBL1:
			if (!RP_CUBEPASS() && inst->cubemap[1] != NULL) {
				u->SetValue(inst->cubemap[1]->textureSpecularIBL.ToInt());
			}
			else {
				u->SetValue(world->defaultCubemap.textureSpecularIBL.ToInt());
			}
			break;
		case UT_BRDFAPPROXMAP:
			u->SetValue(tr.brdfApproxTexture.ToInt());
			break;
		case UT_GLOWMAP:
			u->SetValue( mat->gl_glowmap_id.ToInt() );
			break;
		case UT_HEIGHTMAP:
			u->SetValue( mat->gl_heightmap_id.ToInt() );
			break;
		case UT_RELIEFPARAMS:
		{
			float width = mat->gl_heightmap_id.GetWidth();
			float height = mat->gl_heightmap_id.GetHeight();
			u->SetValue(width, height, mat->reliefScale, cv_shadow_offset->value);
			break;
		}
		case UT_FITNORMALMAP:
			u->SetValue( tr.normalsFitting.ToInt() );
			break;
		case UT_MODELMATRIX:
			u->SetValue( &inst->m_glmatrix[0] );
			break;
		case UT_BONESARRAY:
			if( weapon_model )
				u->SetValue( &inst->m_glweaponbones[0][0], num_bones * 3 );
			else u->SetValue( &inst->m_glstudiobones[0][0], num_bones * 3 );
			break;
		case UT_BONEQUATERNION:
			if( weapon_model )
				u->SetValue( &inst->m_weaponquat[0][0], num_bones );
			else u->SetValue( &inst->m_studioquat[0][0], num_bones );
			break;
		case UT_BONEPOSITION:
			if( weapon_model )
				u->SetValue( &inst->m_weaponpos[0][0], num_bones );
			else u->SetValue( &inst->m_studiopos[0][0], num_bones );
			break;
		case UT_SCREENSIZEINV:
			u->SetValue( 1.0f / (float)glState.width, 1.0f / (float)glState.height );
			break;
		case UT_ZFAR:
			u->SetValue( -tr.farclip * 1.74f );
			break;
		case UT_LIGHTSTYLES:
			for( map = 0; map < MAXLIGHTMAPS; map++ )
			{
				if( inst->styles[map] == 0 ) // P15ck.4: the main style, darkened by the weather; a player (or bot) keeps the light floor
					lightstyles[map] = tr.lightstyleBase[0] * tf_weather_client::ModelLightFactor( TF_StudioIsPlayer( e ));
				else if( inst->styles[map] != 255 )
					lightstyles[map] = tr.lightstyle[inst->styles[map]];
				else lightstyles[map] = 0.0f;
			}
			u->SetValue( lightstyles.x, lightstyles.y, lightstyles.z, lightstyles.w );
			break;
		case UT_LIGHTSTYLEVALUES:
		{
			static float modelStyles[MAX_LIGHTSTYLES];
			memcpy( modelStyles, &tr.lightstyle[0], sizeof( modelStyles ));
			modelStyles[0] = tr.lightstyleBase[0] * tf_weather_client::ModelLightFactor( TF_StudioIsPlayer( e )); // P15ck.4
			u->SetValue( modelStyles, MAX_LIGHTSTYLES );
			break;
		}
		case UT_REALTIME:
			u->SetValue( (float)tr.time );
			break;
		case UT_DETAILSCALE:
			u->SetValue( mat->detailScale[0], mat->detailScale[1] );
			break;
		case UT_FOGPARAMS:
			u->SetValue( tr.fogColor[0], tr.fogColor[1], tr.fogColor[2], tr.fogDensity );
			break;
		case UT_SHADOWPARMS:
			if( pl != NULL )
			{
				float shadowWidth = 1.0f / (float)pl->shadowTexture[0].GetWidth();
				float shadowHeight = 1.0f / (float)pl->shadowTexture[0].GetHeight();
				// depth scale and bias and shadowmap resolution
				u->SetValue( shadowWidth, shadowHeight, -pl->projectionMatrix[2][2], pl->projectionMatrix[3][2] );
			}
			else u->SetValue( 0.0f, 0.0f, 0.0f, 0.0f );
			break;
		case UT_TEXOFFSET: // FIXME: implement conveyors?
			u->SetValue( 0.0f, 0.0f );
			break;
		case UT_VIEWORIGIN:
			u->SetValue( GetVieworg().x, GetVieworg().y, GetVieworg().z );
			break;
		case UT_VIEWRIGHT:
			u->SetValue( GetVRight().x, GetVRight().y, GetVRight().z );
			break;
		case UT_RENDERCOLOR:
			if( e->curstate.rendermode == kRenderNormal )
			{
				r = g = b = a = 1.0f;
			}
			else
			{
				int sum = (e->curstate.rendercolor.r + e->curstate.rendercolor.g + e->curstate.rendercolor.b);

				if( sum > 0 )
				{
					r = e->curstate.rendercolor.r / 255.0f;
					g = e->curstate.rendercolor.g / 255.0f;
					b = e->curstate.rendercolor.b / 255.0f;
				}
				else
				{
					r = g = b = 1.0f;
				}

				if( e->curstate.rendermode != kRenderTransAlpha )
					a = e->curstate.renderamt / 255.0f;
				else a = 1.0f;
			}

			if( FBitSet( mat->flags, STUDIO_NF_ADDITIVE ) && !FBitSet( mat->flags, STUDIO_NF_TF_ADDITIVE_BLEND ))
				a = 0.65f; // FIXME: 0.5 looks ugly
			u->SetValue( r, g, b, a );
			break;
		case UT_TFBODYTINT:
		case UT_TFBODYTINTPARM:
			{
				// P15ci.8: a visible living zombie below 20 % blinks red for a human (renderfx 75 from the server): his own body recoloured in the shader, strength by client time
				const tf_zombie_rules::BodyTint tint = tf_zombie_rules::LowHealthTint();
				const bool blink = e->curstate.renderfx == tf_occlusion::kRenderFxTfLowHealth && TF_StudioIsPlayer( e );
				const float strength = blink ? tf_zombie_rules::BlinkStrength( (float)tr.time ) : 0.0f;
				if( u->type == UT_TFBODYTINT )
					u->SetValue( tint.r, tint.g, tint.b, tint.maxMix * strength );
				else u->SetValue( tint.gain, tint.floor );
			}
			break;
		case UT_SMOOTHNESS:
			u->SetValue( mat->smoothness );
			break;
		case UT_SHADOWMATRIX:
			if( pl ) u->SetValue( &pl->gl_shadowMatrix[0][0], MAX_SHADOWMAPS );
			break;
		case UT_SHADOWSPLITDIST:
			v = RI->view.parallelSplitDistances;
			u->SetValue( v[0], v[1], v[2], v[3] );
			break;
		case UT_TEXELSIZE:
			u->SetValue( 1.0f / (float)sunSize[0], 1.0f / (float)sunSize[1], 1.0f / (float)sunSize[2], 1.0f / (float)sunSize[3] );
			break;
		case UT_LIGHTGAMMA:
			u->SetValue(tr.light_gamma);
			break;
		case UT_LIGHTDIR:
			if( pl )
			{
				if( pl->type == LIGHT_DIRECTIONAL ) lightdir = -tr.sky_normal;
				else lightdir = pl->frustum.GetPlane( FRUSTUM_FAR )->normal;
				u->SetValue( lightdir.x, lightdir.y, lightdir.z, pl->fov );
			}
			else u->SetValue( light->normal.x, light->normal.y, light->normal.z );
			break;
		case UT_LIGHTDIFFUSE:
			if( pl ) u->SetValue( pl->color.x, pl->color.y, pl->color.z );
			else u->SetValue( light->diffuse.x, light->diffuse.y, light->diffuse.z );
			break;
		case UT_LIGHTSHADE:
			u->SetValue( (float)light->ambientlight / 255.0f, (float)light->shadelight / 255.0f );
			break;
		case UT_LIGHTORIGIN:
			if( pl ) u->SetValue( pl->origin.x, pl->origin.y, pl->origin.z, ( 1.0f / pl->radius )); 
			break;
		case UT_LIGHTVIEWPROJMATRIX:
			if( pl )
			{
				GLfloat gl_lightViewProjMatrix[16];
				pl->lightviewProjMatrix.CopyToArray( gl_lightViewProjMatrix );
				u->SetValue( &gl_lightViewProjMatrix[0] );
			}
			break;
		case UT_AMBIENTFACTOR:
			if( pl && pl->type == LIGHT_DIRECTIONAL )
				u->SetValue( tr.sun_ambient );
			else u->SetValue( tr.ambientFactor );
			break;
		case UT_SUNREFRACT:
			u->SetValue( tr.sun_refract );
			break;
		case UT_AMBIENTCUBE:
			u->SetValue( &light->ambient[0][0], 6 );
			break;
		case UT_LERPFACTOR:
			u->SetValue( inst->lerpFactor );
#if 0
			ALERT(at_console, "lerp %f, c1 %d, c2 %d\n", inst->lerpFactor, inst->cubemap[0]->texture, inst->cubemap[1]->texture);
#endif
			break;
		case UT_REFRACTSCALE:
			u->SetValue( bound( 0.0f, mat->refractScale, 1.0f ));
			break;
		case UT_REFLECTSCALE:
			u->SetValue( bound( 0.0f, mat->reflectScale, 1.0f ));
			break;
		case UT_ABERRATIONSCALE:
			u->SetValue( bound( 0.0f, mat->aberrationScale, 1.0f ));
			break;
		case UT_BOXMINS:
			if( world->num_cubemaps > 0 )
			{
				Vector mins[2];
				mins[0] = inst->cubemap[0]->mins;
				mins[1] = inst->cubemap[1]->mins;
				u->SetValue( &mins[0][0], 2 );
			}
			break;
		case UT_BOXMAXS:
			if( world->num_cubemaps > 0 )
			{
				Vector maxs[2];
				maxs[0] = inst->cubemap[0]->maxs;
				maxs[1] = inst->cubemap[1]->maxs;
				u->SetValue( &maxs[0][0], 2 );
			}
			break;
		case UT_CUBEORIGIN:
			if( world->num_cubemaps > 0 )
			{
				Vector origin[2];
				origin[0] = inst->cubemap[0]->origin;
				origin[1] = inst->cubemap[1]->origin;
				u->SetValue( &origin[0][0], 2 );
			}
			break;
		case UT_CUBEMIPCOUNT:
			if( world->num_cubemaps > 0 )
			{
				r = Q_max( 1, inst->cubemap[0]->numMips - cv_cube_lod_bias->value );
				g = Q_max( 1, inst->cubemap[1]->numMips - cv_cube_lod_bias->value );
				u->SetValue( r, g );
			}
			break;
		case UT_LIGHTNUMS0:
			u->SetValue( (float)inst->lights[0], (float)inst->lights[1], (float)inst->lights[2], (float)inst->lights[3] );
			break;
		case UT_LIGHTNUMS1:
			u->SetValue( (float)inst->lights[4], (float)inst->lights[5], (float)inst->lights[6], (float)inst->lights[7] );
			break;
		case UT_LIGHTSCALE:
			u->SetValue( tr.direct_scale );
			break;
		case UT_LIGHTTHRESHOLD:
			u->SetValue( tr.light_threshold );
			break;
		case UT_SWAYHEIGHT:
			u->SetValue(mat->swayHeight);
			break;
		default:
			ALERT( at_error, "%s: unhandled uniform %s\n", RI->currentshader->name, u->name );
			break;
		}
	}

	DrawMeshFromBuffer( pMesh );
}

void CStudioModelRenderer :: RenderSolidStudioList( void )
{
	if( !RI->frame.solid_meshes.Count() )
		return;

	pglAlphaFunc( GL_GEQUAL, 0.5f );
	GL_Blend( GL_FALSE );
	GL_AlphaTest( GL_FALSE );
	GL_DepthMask( GL_TRUE );

	if( GL_Support( R_SEAMLESS_CUBEMAP ))
		pglEnable( GL_TEXTURE_CUBE_MAP_SEAMLESS );

	// sorting list to reduce shader switches
	if( !CVAR_TO_BOOL( cv_nosort ))
		RI->frame.solid_meshes.Sort( SortSolidMeshes );

	RI->currententity = NULL;
	RI->currentmodel = NULL;
	m_pCurrentMaterial = NULL;

	int i;

	for( i = 0; i < RI->frame.solid_meshes.Count(); i++ )
	{
		CSolidEntry *entry = &RI->frame.solid_meshes[i];

		if( entry->m_bDrawType != DRAWTYPE_MESH )
			continue;

		if( m_iDrawModelType == DRAWSTUDIO_NORMAL )
		{
			GL_DepthRange( gldepthmin, gldepthmax );
			GL_ClipPlane( true );
		}

		DrawSingleMesh(entry, (i == 0), false);
	}

	if( GL_Support( R_SEAMLESS_CUBEMAP ))
		pglDisable( GL_TEXTURE_CUBE_MAP_SEAMLESS );

	if( m_iDrawModelType == DRAWSTUDIO_NORMAL )
		GL_DepthRange( gldepthmin, gldepthmax );

	GL_AlphaToCoverage( false );
	GL_AlphaTest( GL_FALSE );
	GL_ClipPlane( true );
	GL_Cull( GL_FRONT );

	RenderDynLightList( true );

	RenderGlowShells();	// P15s

	GL_CleanupDrawState();

	// now draw studio decals (unsorted)
	for( i = 0; i < RI->frame.solid_meshes.Count(); i++ )
	{
		DrawDecal( &RI->frame.solid_meshes[i] );
	}
}

// ---- P15s: the glow shell (GoldSrc kRenderFxGlowShell: the model drawn again, pushed out along its normals by renderamt, additive, in rendercolor) ----
constexpr float kShellUnitsPerAmt = 0.1f;	// world units of shell thickness per renderamt unit (renderamt 16 -> 1.6 u); judged on screenshots

word CStudioModelRenderer :: ShaderGlowShell( mstudiomaterial_t *mat, bool bone_weighting, int numbones )
{
	char glname[64];
	char options[MAX_OPTIONS_LENGTH];

	if( mat->forwardGlow.IsValid( ))
		return mat->forwardGlow.GetHandle(); // valid

	Q_strncpy( glname, "forward/glow_studio", sizeof( glname ));
	memset( options, 0, sizeof( options ));

	if( numbones == 1 )
		GL_AddShaderDirective( options, "MAXSTUDIOBONES 1" );

	if( bone_weighting )
		GL_AddShaderDirective( options, "APPLY_BONE_WEIGHTING" );

	word shaderNum = GL_FindUberShader( glname, options );
	if( !shaderNum ) return 0; // something bad happens

	mat->forwardGlow.SetShader( shaderNum );

	return shaderNum;
}

void CStudioModelRenderer :: DrawGlowShellMesh( CSolidEntry *entry )
{
	cl_entity_t *e = entry->m_pParentEntity;
	if( entry->m_bDrawType != DRAWTYPE_MESH || !e || e->modelhandle == INVALID_HANDLE )
		return;

	// the carried weapon (p_ model) is not part of the shell
	if( entry->m_pRenderModel == IEngineStudio.GetModelByIndex( e->curstate.weaponmodel ))
		return;

	RI->currentmodel = entry->m_pRenderModel;
	RI->currententity = e;
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( RI->currentmodel );
	const int skinnum = bound( 0, e->curstate.skin, MAXSTUDIOSKINS - 1 );
	ModelInstance_t *inst = m_pModelInstance = &m_ModelInstances[e->modelhandle];
	const int num_bones = Q_min( m_pStudioHeader->numbones, glConfig.max_skinning_bones );
	vbomesh_t *pMesh = entry->m_pMesh;

	short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
	if( skinnum != 0 && skinnum < m_pStudioHeader->numskinfamilies )
		pskinref += (skinnum * m_pStudioHeader->numskinref);
	mstudiomaterial_t *mat = &m_pModelInstance->materials[pskinref[pMesh->skinref]];

	// an additive or masked texture has no solid body to wrap
	if( FBitSet( mat->flags, STUDIO_NF_ADDITIVE|STUDIO_NF_MASKED|STUDIO_NF_TF_ADDITIVE_BLEND ))
		return;

	const bool bone_weights = FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) != 0;
	word hProgram = ShaderGlowShell( mat, bone_weights, m_pStudioHeader->numbones );
	if( !hProgram ) return;

	GL_BindShader( &glsl_programs[hProgram] );
	glsl_program_t *shader = RI->currentshader;
	if( !shader || !shader->numUniforms || !shader->uniforms )
		return;

	float units = kShellUnitsPerAmt;
#ifdef TF_DEV_TESTS
	{
		static cvar_t *s_units = nullptr;	// tf_dev_glowshell_units: overrides the thickness per renderamt unit (screenshot tuning); 0 = the built-in value
		if( !s_units ) s_units = CVAR_REGISTER( "tf_dev_glowshell_units", "0", 0 );
		if( s_units && s_units->value > 0.0f ) units = s_units->value;
	}
#endif
	for( int i = 0; i < shader->numUniforms; i++ )
	{
		uniform_t *u = &shader->uniforms[i];

		switch( u->type )
		{
		case UT_BONESARRAY:
			u->SetValue( &inst->m_glstudiobones[0][0], num_bones * 3 );
			break;
		case UT_BONEQUATERNION:
			u->SetValue( &inst->m_studioquat[0][0], num_bones );
			break;
		case UT_BONEPOSITION:
			u->SetValue( &inst->m_studiopos[0][0], num_bones );
			break;
		case UT_VIEWORIGIN:
			u->SetValue( GetVieworg().x, GetVieworg().y, GetVieworg().z );
			break;
		case UT_RENDERCOLOR:
			u->SetValue( e->curstate.rendercolor.r / 255.0f, e->curstate.rendercolor.g / 255.0f, e->curstate.rendercolor.b / 255.0f, (float)e->curstate.renderamt * units );
			break;
		default:
			break;
		}
	}

	DrawMeshFromBuffer( pMesh );
}

void CStudioModelRenderer :: RenderGlowShells( void )
{
	if( m_iDrawModelType != DRAWSTUDIO_NORMAL || !RP_NORMALPASS( ))
		return;

	bool began = false;
	for( int i = 0; i < RI->frame.solid_meshes.Count(); i++ )
	{
		CSolidEntry *entry = &RI->frame.solid_meshes[i];
		if( entry->m_bDrawType != DRAWTYPE_MESH || !entry->m_pParentEntity )
			continue;
		const entity_state_t &st = entry->m_pParentEntity->curstate;
		if( st.renderfx != kRenderFxGlowShell || st.renderamt <= 0 )
			continue;
		if( !began )
		{
			began = true;
			GL_AlphaToCoverage( false );
			GL_AlphaTest( GL_FALSE );
			GL_Blend( GL_TRUE );
			pglBlendFunc( GL_ONE, GL_ONE );
			GL_DepthMask( GL_FALSE );
			GL_Cull( GL_FRONT );
		}
		DrawGlowShellMesh( entry );
	}

	if( !began )
		return;

	pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	GL_Blend( GL_FALSE );
	GL_DepthMask( GL_TRUE );
	GL_Cull( GL_FRONT );
}

void CStudioModelRenderer :: RenderTransMesh( CTransEntry *entry )
{
	if( entry->m_bDrawType != DRAWTYPE_MESH )
		return;

	GL_DEBUG_SCOPE();
	pglAlphaFunc( GL_GEQUAL, 0.5f );
	GL_DepthMask( GL_TRUE );

	if( m_iDrawModelType == DRAWSTUDIO_NORMAL )
	{
		GL_DepthRange( gldepthmin, gldepthmax );
		GL_ClipPlane( true );
	}

	if( entry->m_pParentEntity->curstate.rendermode == kRenderGlow )
	{
		pglBlendFunc( GL_ONE, GL_ONE );
		if( FBitSet( entry->m_pParentEntity->curstate.effects, EF_NODEPTHTEST ))
			pglDisable( GL_DEPTH_TEST );
	}
	else
	{
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		pglEnable( GL_DEPTH_TEST );
	}

	// draw decals behind the glass
	DrawDecal( entry, GL_BACK );

	g_bTransMeshPass = true;
	DrawSingleMesh( entry, true, false );
	g_bTransMeshPass = false;
	GL_AlphaToCoverage( false );
	pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA ); // P14j: an additive mesh changed it
	GL_DepthMask( GL_TRUE );

	// draw decals that lies on glass
	DrawDecal( entry, GL_FRONT );

	pglEnable( GL_DEPTH_TEST );
	GL_Blend( GL_FALSE );
	GL_ClipPlane( true );
}

void CStudioModelRenderer :: RenderShadowStudioList( void )
{
	if( !RI->frame.solid_meshes.Count() )
		return;

	RI->currententity = NULL;
	RI->currentmodel = NULL;
	m_pCurrentMaterial = NULL;
	GL_DEBUG_SCOPE();

	for( int i = 0; i < RI->frame.solid_meshes.Count(); i++ )
	{
		CSolidEntry *entry = &RI->frame.solid_meshes[i];
		DrawSingleMesh(entry, ( i == 0 ), true);
	}

	GL_AlphaToCoverage( false );
	GL_AlphaTest( GL_FALSE );
	GL_CleanupDrawState();
}

void CStudioModelRenderer :: RenderDebugStudioList( bool bViewModel )
{
	int i;

	if( r_drawentities->value <= 1.0f ) return;

	if( FBitSet( RI->params, RP_SHADOWVIEW|RP_ENVVIEW|RP_SKYVIEW ))
		return;

	GL_DEBUG_SCOPE();
	GL_CleanupDrawState();

	if( bViewModel )
	{
		StudioDrawDebug( GET_VIEWMODEL( ));
	}
	else
	{
		// render debug lines
		for( i = 0; i < tr.num_draw_entities; i++ )
			StudioDrawDebug( tr.draw_entities[i] );
	}
}

void CStudioModelRenderer :: ClearLightCache( void )
{
	for (int i = 0; i < m_ModelInstances.MaxElementIndex(); i++)
	{
		if( !m_ModelInstances.IsValidIndex( i ))
			continue;	// P15cg.8: a freed index of the sparse list
		ModelInstance_t *instance = &m_ModelInstances[i];
		instance->light_update = true;
	}

	// clear models lightmaps cache
	for (int i = 0; i < MAX_LIGHTCACHE; i++)
	{
		mstudiocache_t *cache = tr.surface_light_cache[i];

		if (!cache || cache->surfaces.empty())
			continue;

		for (int j = 0; j < cache->surfaces.size(); j++)
		{
			mstudiosurface_t *surf = &cache->surfaces[j];
			SetBits(surf->flags, SURF_LM_UPDATE | SURF_GRASS_UPDATE);
		}
		cache->update_light = true;
	}
}