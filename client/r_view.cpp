//=======================================================================
//			Copyright (C) Shambler Team 2005
//			r_view.cpp - multipass renderer
//=======================================================================

#include "hud.h"
#include "tf_killcam_client.h"
#include "tf_viewmodel_opacity_client.h"
#include "utils.h"
#include "r_view.h"
#include "ref_params.h"
#include "pm_movevars.h"
#include "pm_defs.h"
#include "gl_local.h"
#include "r_studioint.h"
#include "gl_studio.h"
#include "gl_cvars.h"
#include "tf_view_tilt.h"
#include "tf_view_frame.h"
#include "tf_intermission_view.h"
#include "tf_eye_height.h"
#include "tf_spectate_client.h"
#include <mathlib.h>
#include <vector>

// thirdperson camera
void CAM_Think( void ) {}
extern "C" {
	void DLLEXPORT CL_CameraOffset(float *ofs) { g_vecZero.CopyToArray(ofs); }
	int DLLEXPORT CL_IsThirdPerson(void) { return (gHUD.m_iCameraMode ? 1 : 0); }
}

float v_idlescale;
static bool is_paused = false;

cvar_t	*cl_bobcycle;
cvar_t	*cl_bob;
cvar_t	*cl_bobup;
cvar_t	*cl_waterdist;
cvar_t	*cl_chasedist;
cvar_t	*cl_weaponlag;
cvar_t	*cl_vsmoothing;
cvar_t	*v_centermove;
cvar_t	*v_centerspeed;
cvar_t	*cl_viewsize;

cvar_t	v_iyaw_cycle	= { "v_iyaw_cycle", "2", 0, 2 };
cvar_t	v_iroll_cycle	= { "v_iroll_cycle", "0.5", 0, 0.5 };
cvar_t	v_ipitch_cycle	= { "v_ipitch_cycle", "1", 0, 1 };
cvar_t	v_iyaw_level  	= { "v_iyaw_level", "0.3", 0, 0.3 };
cvar_t	v_iroll_level 	= { "v_iroll_level", "0.1", 0, 0.1 };
cvar_t	v_ipitch_level	= { "v_ipitch_level", "0.3", 0, 0.3 };

//============================================================================== 
//				VIEW RENDERING 
//============================================================================== 

//==========================
// V_ThirdPerson
//
// switch to third person
//==========================
void V_ThirdPerson( void )
{
	gHUD.m_iCameraMode = 1;
}

//==========================
// V_FirstPerson
//
// switch to first person
//==========================
void V_FirstPerson( void )
{
	gHUD.m_iCameraMode = 0;
}

//==========================
// V_Init
//==========================
void V_Init( void )
{
	v_centermove	= CVAR_REGISTER( "v_centermove", "0.15", 0 );
	v_centerspeed	= CVAR_REGISTER( "v_centerspeed","500", 0 );

	cl_bobcycle	= CVAR_REGISTER( "cl_bobcycle","0.8", 0 );
	cl_bob		= CVAR_REGISTER( "cl_bob","0.01", 0 );
	cl_bobup		= CVAR_REGISTER( "cl_bobup","0.5", 0 );
	cl_waterdist	= CVAR_REGISTER( "cl_waterdist","4", 0 );
	cl_chasedist	= CVAR_REGISTER( "cl_chasedist","112", 0 );
	cl_weaponlag	= CVAR_REGISTER( "cl_weaponlag", "0.3", FCVAR_ARCHIVE );
	cl_vsmoothing = CVAR_REGISTER("cl_vsmoothing", "0.05", FCVAR_ARCHIVE);
	cl_viewsize = CVAR_GET_POINTER("viewsize");
	
	R_InitializeConVars();
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( "tf_dev_cam_yaw", "0", 0 );		// P13j: dev aid for the back-weapon screenshots: the third person camera orbits this many degrees around the player (90 = from the right side)
	CVAR_REGISTER( "tf_dev_cam_pitch", "0", 0 );
	CVAR_REGISTER( "tf_dev_shield_cl", "0", 0 );	// P15az.6: 1 = TFSHIELDCL lines: the drawn pose of the held shield and the hand it hangs on (test build)
#endif
	ADD_COMMAND( "thirdperson", V_ThirdPerson );
	ADD_COMMAND( "firstperson", V_FirstPerson );
	ADD_COMMAND( "centerview", V_StartPitchDrift );
}

//==========================
// V_CalcBob
//
// Quakeworld bob code, this fixes jitters in the mutliplayer
// since the clock (pparams->time) isn't quite linear
//==========================
float V_CalcBob( struct ref_params_s *pparams )
{
	static double bobtime;
	static float bob, lasttime;
	float cycle;
	Vector vel;

	if( pparams->onground == -1 || pparams->time == lasttime )
		return bob;	

	lasttime = pparams->time;

	bobtime += pparams->frametime;
	cycle = bobtime - (int)( bobtime / cl_bobcycle->value ) * cl_bobcycle->value;
	cycle /= cl_bobcycle->value;
	
	if( cycle < cl_bobup->value )
	{
		cycle = M_PI * cycle / cl_bobup->value;
	}
	else
	{
		cycle = M_PI + M_PI * ( cycle - cl_bobup->value ) / ( 1.0f - cl_bobup->value );
	}

	vel = pparams->simvel;
	bob = sqrt( vel.x * vel.x + vel.y * vel.y ) * cl_bob->value;
	bob = bob * 0.3f + bob * 0.7f * sin( cycle );

	return bound( -7, bob, 4 );
}

extern cvar_t *cl_forwardspeed;

static struct
{
	float	pitchvel;
	int  	nodrift;
	float	driftmove;
	double	laststop;
} pd;

//==========================
// V_StartPitchDrift
//==========================
void V_StartPitchDrift( void )
{
	if( pd.laststop == GET_CLIENT_TIME( ))
	{
		// something else is keeping it from drifting
		return;
	}

	if( pd.nodrift || !pd.pitchvel )
	{
		pd.pitchvel = v_centerspeed->value;
		pd.driftmove = 0;
		pd.nodrift = 0;
	}
}

//==========================
// V_StopPitchDrift
//==========================
void V_StopPitchDrift( void )
{
	pd.laststop = GET_CLIENT_TIME();
	pd.nodrift = 1;
	pd.pitchvel = 0;
}

/*
===============
V_DriftPitch

Moves the client pitch angle towards idealpitch sent by the server.

If the user is adjusting pitch manually, either with lookup/lookdown,
mlook and mouse, or klook and keyboard, pitch drifting is constantly stopped.
===============
*/
void V_DriftPitch( struct ref_params_s *pparams )
{
	if( gEngfuncs.IsNoClipping() || !pparams->onground || pparams->demoplayback )
	{
		pd.driftmove = 0;
		pd.pitchvel = 0;
		return;
	}

	if( pd.nodrift )
	{
		if( fabs( pparams->cmd->forwardmove ) < cl_forwardspeed->value )
		{
			pd.driftmove = 0;
		}
		else
		{
			pd.driftmove += pparams->frametime;
		}

		if( pd.driftmove > v_centermove->value )
			V_StartPitchDrift ();
		return;
	}
	
	float delta = pparams->idealpitch - pparams->cl_viewangles[PITCH];

	if( !delta )
	{
		pd.pitchvel = 0;
		return;
	}

	float move = pparams->frametime * pd.pitchvel;
	pd.pitchvel += pparams->frametime * v_centerspeed->value;
	
	if( delta > 0 )
	{
		if( move > delta )
		{
			pd.pitchvel = 0;
			move = delta;
		}

		pparams->cl_viewangles[PITCH] += move;
	}
	else if( delta < 0 )
	{
		if( move > -delta )
		{
			pd.pitchvel = 0;
			move = -delta;
		}

		pparams->cl_viewangles[PITCH] -= move;
	}
}

//==========================
// V_CalcGunAngle
//==========================
void V_CalcGunAngle( struct ref_params_s *pparams )
{	
	cl_entity_t *viewent;
	
	viewent = GET_VIEWMODEL();
	if( !viewent ) return;

	viewent->angles[YAW] = pparams->viewangles[YAW] + pparams->crosshairangle[YAW];
	viewent->angles[PITCH] = pparams->viewangles[PITCH] + pparams->crosshairangle[PITCH] * 0.25f;
	viewent->angles[ROLL] -= v_idlescale * sin( pparams->time * v_iroll_cycle.value ) * v_iroll_level.value;
	
	// don't apply all of the v_ipitch to prevent normally unseen parts of viewmodel from coming into view.
	viewent->angles[PITCH] -= v_idlescale * sin( pparams->time*v_ipitch_cycle.value ) * (v_ipitch_level.value * 0.5f);
	viewent->angles[YAW] -= v_idlescale * sin( pparams->time*v_iyaw_cycle.value ) * v_iyaw_level.value;

	viewent->latched.prevangles = viewent->angles;
	viewent->curstate.angles = viewent->angles;
}

//==========================
// V_CalcViewModelLag
//==========================
void V_CalcViewModelLag( ref_params_t *pparams, Vector &origin, Vector &angles, const Vector &original_angles )
{
	static Vector m_vecLastFacing;
	Vector vOriginalOrigin = origin;
	Vector vOriginalAngles = angles;

	// Calculate our drift
	Vector forward, right, up;

	AngleVectors( angles, forward, right, up );

	if( pparams->frametime != 0.0f )	// not in paused
	{
		Vector vDifference;

		vDifference = forward - m_vecLastFacing;

		float flSpeed = 5.0f;

		// If we start to lag too far behind, we'll increase the "catch up" speed.
		// Solves the problem with fast cl_yawspeed, m_yaw or joysticks rotating quickly.
		// The old code would slam lastfacing with origin causing the viewmodel to pop to a new position
		float flDiff = vDifference.Length();

		if(( flDiff > cl_weaponlag->value ) && ( cl_weaponlag->value > 0.0f ))
		{
			float flScale = flDiff / cl_weaponlag->value;
			flSpeed *= flScale;
		}

		// FIXME:  Needs to be predictable?
		m_vecLastFacing = m_vecLastFacing + vDifference * ( flSpeed * pparams->frametime );
		// Make sure it doesn't grow out of control!!!
		m_vecLastFacing = m_vecLastFacing.Normalize();
		origin = origin + (vDifference * -1.0f) * flSpeed;
	}

	AngleVectors( original_angles, forward, right, up );

	float pitch = original_angles[PITCH];

	if( pitch > 180.0f )
	{
		pitch -= 360.0f;
	}
	else if( pitch < -180.0f )
	{
		pitch += 360.0f;
	}

	if( cl_weaponlag->value <= 0.0f )
	{
		origin = vOriginalOrigin;
		angles = vOriginalAngles;
	}
	else
	{
		// FIXME: These are the old settings that caused too many exposed polys on some models
		origin = origin + forward * ( -pitch * 0.035f );
		origin = origin + right * ( -pitch * 0.03f );
		origin = origin + up * ( -pitch * 0.02f );
	}
}

//==========================
// V_AddIdle
//==========================
void V_AddIdle( struct ref_params_s *pparams )
{
	pparams->viewangles[ROLL] += v_idlescale * sin(pparams->time*v_iroll_cycle.value) * v_iroll_level.value;
	pparams->viewangles[PITCH] += v_idlescale * sin(pparams->time*v_ipitch_cycle.value) * v_ipitch_level.value;
	pparams->viewangles[YAW] += v_idlescale * sin(pparams->time*v_iyaw_cycle.value) * v_iyaw_level.value;
}

//==========================
// V_CalcViewRoll
//==========================
void V_CalcViewRoll( struct ref_params_s *pparams )
{
	float   sign, side, value;
	Vector  right;
	
	cl_entity_t *viewentity = GET_ENTITY( pparams->viewentity );
	if( !viewentity ) return;

	AngleVectors( viewentity->angles, NULL, right, NULL );
	side = DotProduct( pparams->simvel, right );
	sign = side < 0 ? -1 : 1;
	side = fabs( side );
	value = pparams->movevars->rollangle;

	if( side < pparams->movevars->rollspeed )
		side = side * value / pparams->movevars->rollspeed;
	else side = value;

	side = side * sign;		
	pparams->viewangles[ROLL] += side;

	if( pparams->health <= 0 && ( pparams->viewheight[2] != 0 ))
	{
		// only roll the view if the player is dead and the viewheight[2] is nonzero 
		// this is so deadcam in multiplayer will work.
		pparams->viewangles[ROLL] = 80; // dead view angle
		return;
	}
}

//==========================
// V_CalcSendOrigin
//==========================
void V_CalcSendOrigin( struct ref_params_s *pparams )
{
	// never let view origin sit exactly on a node line, because a water plane can
	// dissapear when viewed with the eye exactly on it.
	// FIXME, we send origin at 1/128 now, change this?
	// the server protocol only specifies to 1/16 pixel, so add 1/32 in each axis
	pparams->vieworg[0] += 1.0f / 32;
	pparams->vieworg[1] += 1.0f / 32;
	pparams->vieworg[2] += 1.0f / 32;
}

//==========================
// V_GetChaseOrigin
//==========================
void V_GetChaseOrigin( const Vector &angles, const Vector &origin, float distance, Vector &returnvec )
{
	Vector vecStart, vecEnd;
	pmtrace_t *trace;
	int maxLoops = 8;

	Vector forward, right, up;	

	// trace back from the target using the player's view angles
	AngleVectors( angles, forward, right, up );
	forward = -forward;

	vecStart = origin;
	vecEnd = vecStart + forward * distance;

	int ignoreent = -1;	// first, ignore no entity
	cl_entity_t *ent = NULL;

	while( maxLoops > 0 )
	{
		trace = gEngfuncs.PM_TraceLine( vecStart, vecEnd, PM_TRACELINE_PHYSENTSONLY, 2, ignoreent );
		if( trace->ent <= 0 ) break; // we hit the world or nothing, stop trace

		ent = GET_ENTITY( PM_GetPhysEntInfo( trace->ent ));
		if( ent == NULL ) break;

		// hit non-player solid BSP, stop here
		if( ent->curstate.solid == SOLID_BSP && !ent->player )
			break;

		// if close enought to end pos, stop, otherwise continue trace
		if(( vecEnd - trace->endpos ).Length() < 1.0f )
		{
			break;
		}
		else
		{
			ignoreent = trace->ent;	// ignore last hit entity
			vecStart = trace->endpos;
		}
		maxLoops--;
	}  

	returnvec = trace->endpos + trace->plane.normal * 8;
}

// remaps an angular variable to a 3 band function:
// 0 <= t < start :		f(t) = 0
// start <= t <= end :	f(t) = end * spline(( t-start) / (end-start) )  // s curve between clamped and linear
// end < t :			f(t) = t
float RemapAngleRange( float startInterval, float endInterval, float value, RemapAngleRange_CurvePart_t *peCurvePart )
{
	// Fixup the roll
	value = AngleNormalize( value );
	float absAngle = fabs(value);

	// beneath cutoff?
	if( absAngle < startInterval )
	{
		if( peCurvePart )
		{
			*peCurvePart = RemapAngleRange_CurvePart_Zero;
		}
		value = 0;
	}
	// in spline range?
	else if( absAngle <= endInterval )
	{
		float newAngle = SimpleSpline(( absAngle - startInterval ) / ( endInterval-startInterval )) * endInterval;

		// grab the sign from the initial value
		if( value < 0 )
		{
			newAngle *= -1;
		}

		if( peCurvePart )
		{
			*peCurvePart = RemapAngleRange_CurvePart_Spline;
		}
		value = newAngle;
	}
	// else leave it alone, in linear range
	else if( peCurvePart )
	{
		*peCurvePart = RemapAngleRange_CurvePart_Linear;
	}

	return value;
}

float ApplyViewLocking( ref_params_t *params, float flAngleRaw, float flAngleClamped, ViewLockData_t &lockData, RemapAngleRange_CurvePart_t eCurvePart )
{
	// If we're set up to never lock this degree of freedom, return the clamped value.
	if( lockData.flLockInterval == 0 )
		return flAngleClamped;

	float flAngleOut = flAngleClamped;

	// Lock the view if we're in the linear part of the curve, and keep it locked
	// until some duration after we return to the flat (zero) part of the curve.
	if(( eCurvePart == RemapAngleRange_CurvePart_Linear ) || ( lockData.bLocked && ( eCurvePart == RemapAngleRange_CurvePart_Spline )))
	{
		lockData.bLocked = true;
		lockData.flUnlockTime = params->time + lockData.flLockInterval;
		flAngleOut = flAngleRaw;
	}
	else
	{
		if(( lockData.bLocked ) && ( params->time > lockData.flUnlockTime ))
		{
			lockData.bLocked = false;
			if ( lockData.flUnlockBlendInterval > 0 )
			{
				lockData.flUnlockTime = params->time;
			}
			else
			{
				lockData.flUnlockTime = 0;
			}
		}

		if ( !lockData.bLocked )
		{
			if( lockData.flUnlockTime != 0 )
			{
				// Blend out from the locked raw view (no remapping) to a remapped view.
				float flBlend = RemapValClamped( params->time-lockData.flUnlockTime, 0, lockData.flUnlockBlendInterval, 0, 1 );
				Msg( "BLEND %f\n", flBlend );

				flAngleOut = Lerp( flBlend, flAngleRaw, flAngleClamped );

				if( flBlend >= 1.0f )
				{
					lockData.flUnlockTime = 0;
				}
			}
			else
			{
				// Not blending out from a locked view to a remapped view.
				Msg( "CLAMPED\n" );
				flAngleOut = flAngleClamped;
			}
		}
		else
		{
			Msg( "STILL LOCKED\n" );
			flAngleOut = flAngleRaw;
		}
	}

	return flAngleOut;
}

void RemapViewAngles( struct ref_params_s *pparams, ViewSmoothingData_t *pData, Vector &vehicleEyeAngles )
{
	Vector vecEyeAnglesRemapped;

	// Clamp pitch.
	RemapAngleRange_CurvePart_t ePitchCurvePart;
	vecEyeAnglesRemapped.x = RemapAngleRange( pData->flPitchCurveZero, pData->flPitchCurveLinear, vehicleEyeAngles.x, &ePitchCurvePart );

	vehicleEyeAngles.z = vecEyeAnglesRemapped.z = AngleNormalize( vehicleEyeAngles.z );

	// Blend out the roll dampening as our pitch approaches 90 degrees, to avoid gimbal lock problems.
	float flBlendRoll = 1.0;

	if( fabs( vehicleEyeAngles.x ) > 60 )
	{
		flBlendRoll = RemapValClamped( fabs( vecEyeAnglesRemapped.x ), 60, 80, 1, 0);
	}

	RemapAngleRange_CurvePart_t eRollCurvePart;
	float flRollDamped = RemapAngleRange( pData->flRollCurveZero, pData->flRollCurveLinear, vecEyeAnglesRemapped.z, &eRollCurvePart );
	vecEyeAnglesRemapped.z = Lerp( flBlendRoll, vecEyeAnglesRemapped.z, flRollDamped );

	//Msg("PITCH ");
	vehicleEyeAngles.x = ApplyViewLocking( pparams, vehicleEyeAngles.x, vecEyeAnglesRemapped.x, pData->pitchLockData, ePitchCurvePart );

	//Msg("ROLL ");
	vehicleEyeAngles.z = ApplyViewLocking( pparams, vehicleEyeAngles.z, vecEyeAnglesRemapped.z, pData->rollLockData, eRollCurvePart );
}

//==========================
// V_CalcCameraRefdef
//==========================
void V_CalcCameraRefdef( struct ref_params_s *pparams )
{
	static float lasttime, oldz = 0;

	// get viewentity and monster eyeposition
	cl_entity_t *view = GET_ENTITY( pparams->viewentity );

 	if( view )
	{		 
		pparams->vieworg = view->origin;
		pparams->viewangles = view->angles;

		studiohdr_t *viewmonster = (studiohdr_t *)IEngineStudio.Mod_Extradata( view->model );

		if( viewmonster && view->curstate.eflags & EFLAG_SLERP )
		{
			Vector forward;
			AngleVectors( pparams->viewangles, forward, NULL, NULL );

			Vector viewpos = viewmonster->eyeposition;

			if( viewpos == g_vecZero )
				viewpos = Vector( 0, 0, 8 );	// monster_cockroach

			pparams->vieworg += viewpos + forward * 8;	// best value for humans
			// NOTE: fov computation moved into r_main.cpp
		}

		// this is smooth stair climbing in thirdperson mode but not affected for client model :(
		if( !pparams->smoothing && pparams->onground && view->origin[2] - oldz > 0.0f && viewmonster != NULL )
		{
			float steptime;
		
			steptime = pparams->time - lasttime;
			if( steptime < 0 ) steptime = 0;

			oldz += steptime * 150.0f;

			if( oldz > view->origin[2] )
				oldz = view->origin[2];
			if( view->origin[2] - oldz > pparams->movevars->stepsize )
				oldz = view->origin[2] - pparams->movevars->stepsize;

			pparams->vieworg[2] += oldz - view->origin[2];
		}
		else
		{
			oldz = view->origin[2];
		}

		lasttime = pparams->time;              	

		// g-cont. apply shake to camera
		gEngfuncs.V_CalcShake();
		gEngfuncs.V_ApplyShake( pparams->vieworg, pparams->viewangles, 1.0f );
	}
}

// P15be.1: the intermission view is latched BY VALUE (tf_intermission_view): no cl_entity_t pointer survives a frame, so a map change that frees the client entity array can not leave a dangling view entity.
static tf_intermission_view::Latch g_intermissionView;
static Vector g_lastVieworg, g_lastViewangles;	// the previous drawn frame (the last resort when even the local player cannot be read)
static bool g_haveLastView = false;
static bool g_drewPlayFrame = false;	// P15bi.2 (D5): a non-intermission frame was drawn since V_ResetIntermission, so the prediction ran and simorg / viewheight are real

//==========================
// V_ResetIntermission: HUD_VidInit (every map load, map change, reconnect, new connection)
//==========================
void V_ResetIntermission( void )
{
	g_intermissionView.Reset();
	g_haveLastView = false;
	g_drewPlayFrame = false;
}

// the intermission spots the client knows now: entities after the players with EFLAG_INTERMISSION; present = in the latest packet. The latest packet is the highest curstate.messagenum of any
// entity (every entity of one packet shares it): the local player is not used, he is not in the packet while he is not spawned or is spectating
static int V_CollectIntermissionSpots( int maxclients, int maxentities, std::vector<tf_intermission_view::SpotCandidate> &out, int *flagged )
{
	int present = 0;
	int latest = 0;

	*flagged = 0;
	for( int i = 1; i < maxentities; i++ )
	{
		cl_entity_t *ent = GET_ENTITY( i );
		if( ent && ent->curstate.messagenum > latest )
			latest = ent->curstate.messagenum;
	}

	for( int i = maxclients + 1; i < maxentities; i++ )
	{
		cl_entity_t *ent = GET_ENTITY( i );
		if( !ent || !( ent->curstate.eflags & EFLAG_INTERMISSION ))
			continue;

		tf_intermission_view::SpotCandidate c;
		c.entIndex = i;
		c.present = ent->curstate.messagenum == latest;
		for( int k = 0; k < 3; k++ )
		{
			c.origin[k] = ent->curstate.origin[k];
			c.angles[k] = ent->curstate.angles[k];
		}
		(*flagged)++;
		if( c.present )
			present++;
		out.push_back( c );
	}
	return present;
}

//==========================
// V_ChooseIntermissionView: once per intermission (D2, D3): a random present spot, else the player's own view, else the previous frame
//==========================
static void V_ChooseIntermissionView( struct ref_params_s *pparams )
{
	using namespace tf_intermission_view;

	std::vector<SpotCandidate> spots;
	int flagged = 0;
	const int present = V_CollectIntermissionSpots( pparams->maxclients, pparams->max_entities, spots, &flagged );
	const int chosen = ChooseSpot( spots.empty() ? nullptr : spots.data(), (int)spots.size(), (unsigned)RANDOM_LONG( 0, 0x7fffffff ));
	cl_entity_t *local = GET_LOCAL_PLAYER();

	// P15bi.2 (D5): a joiner whose first drawn frame is an intermission frame never ran the prediction (simorg and viewheight are zero): his eye is then his entity of the latest packet
	int latest = 0;
	for( int i = 1; i < pparams->max_entities; i++ )
	{
		cl_entity_t *e = GET_ENTITY( i );
		if( e && e->curstate.messagenum > latest )
			latest = e->curstate.messagenum;
	}
	const bool packetValid = local != NULL && local->curstate.messagenum == latest;
	tf_eye::Heights eyes = tf_eye::Stock();
	if( !tf_eye::Parse( gEngfuncs.PhysInfo_ValueForKey( tf_eye::kPhysKey ), &eyes ))
		eyes = tf_eye::Stock();
	float eyeOrg[3] = { 0, 0, 0 };
	const EyeSource eye = PlayerEye( g_drewPlayFrame, pparams->simorg, pparams->viewheight, packetValid, local ? (const float *)local->curstate.origin : nullptr, eyes.h[tf_eye::kStand], eyeOrg );
	const bool playerReadable = eye != EyeSource::None;
	const Source src = Resolve( chosen, playerReadable );

	Vector org, ang;
	int entIndex = -1;
	if( src == Source::Spot )
	{
		org = Vector( spots[chosen].origin );
		ang = Vector( spots[chosen].angles );
		entIndex = spots[chosen].entIndex;
	}
	else if( src == Source::PlayerView )
	{
		org = Vector( eyeOrg );
		ang = pparams->cl_viewangles;
	}
	else if( g_haveLastView )
	{
		org = g_lastVieworg;
		ang = g_lastViewangles;
	}
	else
	{
		org = pparams->vieworg;
		ang = pparams->viewangles;
	}

	g_intermissionView.Store( src, entIndex, org, ang );
	gEngfuncs.Con_DPrintf( "TFINTERMISSION client n=%d view=%s ent=%d spots=%d/%d origin=%.1f %.1f %.1f angles=%.1f %.1f %.1f map=%s eye=%s\n", g_intermissionView.Serial(), SourceName( src ), entIndex,
		present, flagged, org.x, org.y, org.z, ang.x, ang.y, ang.z, gEngfuncs.pfnGetLevelName(), src == Source::PlayerView ? EyeSourceName( eye ) : "-" );
}

#ifdef TF_DEV_TESTS
// tf_dev_intermission_dump
void TF_IntermissionDump( void )
{
	std::vector<tf_intermission_view::SpotCandidate> spots;
	int flagged = 0;
	const int maxclients = gEngfuncs.GetMaxClients();
	const int present = V_CollectIntermissionSpots( maxclients, tr.viewparams.max_entities > 0 ? tr.viewparams.max_entities : 2048, spots, &flagged );
	for( const auto &c : spots )
		gEngfuncs.Con_Printf( "TFINTERMISSION dump ent=%d present=%d origin=%.1f %.1f %.1f angles=%.1f %.1f %.1f\n", c.entIndex, c.present ? 1 : 0, c.origin[0], c.origin[1], c.origin[2], c.angles[0], c.angles[1], c.angles[2] );
	gEngfuncs.Con_Printf( "TFINTERMISSION dump total=%d present=%d latch has=%d kind=%s ent=%d serial=%d\n", flagged, present, g_intermissionView.Has() ? 1 : 0,
		tf_intermission_view::SourceName( g_intermissionView.Kind()), g_intermissionView.EntIndex(), g_intermissionView.Serial());
}
#endif

// the intermission view is latched (the renderer must not draw the v_ model then: it re-sets the model every frame)
bool V_IntermissionActive( void )
{
	return g_intermissionView.Has();
}

//==========================
// V_CalcIntermisionRefdef
//==========================
void V_CalcIntermisionRefdef( struct ref_params_s *pparams, bool begin )
{
	if( begin )
		V_ChooseIntermissionView( pparams );

	if( g_intermissionView.Has())
	{
		pparams->vieworg = Vector( g_intermissionView.Origin());
		pparams->viewangles = Vector( g_intermissionView.Angles());
	}

	cl_entity_t *view = GET_VIEWMODEL();
	if( view )
		view->model = NULL;

	// allways idle in intermission
	float old = v_idlescale;
	v_idlescale = 1;
	V_AddIdle( pparams );
	v_idlescale = old;
}

//==========================
// V_CalcThirdPersonRefdef
//==========================
void V_CalcThirdPersonRefdef( struct ref_params_s * pparams )
{
	static float lasttime, oldz = 0;

	if( !GET_LOCAL_PLAYER())
		return;	// P15be.1 (D8): the local player is missing

	pparams->vieworg = pparams->simorg;
	pparams->vieworg += pparams->viewheight;
	pparams->viewangles = pparams->cl_viewangles;

	V_CalcSendOrigin( pparams );

	// this is smooth stair climbing in thirdperson mode but not affected for client model :(
	if( !pparams->smoothing && pparams->onground && pparams->simorg[2] - oldz > 0.0f )
	{
		float steptime;
		
		steptime = pparams->time - lasttime;
		if( steptime < 0 ) steptime = 0;

		oldz += steptime * 150.0f;

		if( oldz > pparams->simorg[2] )
			oldz = pparams->simorg[2];
		if( pparams->simorg[2] - oldz > pparams->movevars->stepsize )
			oldz = pparams->simorg[2] - pparams->movevars->stepsize;

		pparams->vieworg[2] += oldz - pparams->simorg[2];
	}
	else
	{
		oldz = pparams->simorg[2];
	}

	lasttime = pparams->time;

	const float ownPitch = pparams->viewangles[PITCH];
	Vector chaseAngles = pparams->viewangles;
#ifdef TF_DEV_TESTS
	chaseAngles[YAW] += CVAR_GET_FLOAT( "tf_dev_cam_yaw" );
	chaseAngles[PITCH] += CVAR_GET_FLOAT( "tf_dev_cam_pitch" );
#endif
	V_GetChaseOrigin( chaseAngles, pparams->vieworg, cl_chasedist->value, pparams->vieworg );
	pparams->viewangles = chaseAngles;

	float pitch = ownPitch;

	// normalize angles
	if( pitch > 180.0f ) 
		pitch -= 360.0f;
	else if( pitch < -180.0f )
		pitch += 360.0f;

	// player pitch is inverted
	pitch /= -3.0;

	cl_entity_t *ent = GET_LOCAL_PLAYER();
	if( !ent )
		return;	// P15be.1: never dereference a missing local player

	// slam local player's pitch value
	ent->angles[PITCH] = pitch;
	ent->curstate.angles[PITCH] = pitch;
	ent->prevstate.angles[PITCH] = pitch;
	ent->latched.prevangles[PITCH] = pitch;
}

//==========================
// V_CalcWaterLevel
//==========================
float V_CalcWaterLevel( struct ref_params_s *pparams )
{
	float waterOffset = 0.0f;
	
	if( pparams->waterlevel >= 2 )
	{
		int waterEntity = WATER_ENTITY( pparams->simorg );
		float waterDist = cl_waterdist->value;

		if( waterEntity >= 0 && waterEntity < pparams->max_entities )
		{
			cl_entity_t *pwater = GET_ENTITY( waterEntity );
			if( pwater && ( pwater->model != NULL ))
				waterDist += ( pwater->curstate.scale * 16.0f );
		}

		Vector point = pparams->vieworg;

		// eyes are above water, make sure we're above the waves
		if( pparams->waterlevel == 2 )	
		{
			point.z -= waterDist;

			for( int i = 0; i < waterDist; i++ )
			{
				int contents = POINT_CONTENTS( point );
				if( contents > CONTENTS_WATER )
					break;
				point.z += 1;
			}
			waterOffset = (point.z + waterDist) - pparams->vieworg[2];
		}
		else
		{
			// eyes are under water. Make sure we're far enough under
			point[2] += waterDist;

			for( int i = 0; i < waterDist; i++ )
			{
				int contents = POINT_CONTENTS( point );
				if( contents <= CONTENTS_WATER )
					break;

				point.z -= 1;
			}
			waterOffset = (point.z - waterDist) - pparams->vieworg[2];
		}
	}

	return waterOffset;
}

#define ORIGIN_BACKUP	64
#define ORIGIN_MASK		( ORIGIN_BACKUP - 1 )

typedef struct 
{
	Vector	Origins[ORIGIN_BACKUP];
	float	OriginTime[ORIGIN_BACKUP];

	Vector	Angles[ORIGIN_BACKUP];
	float	AngleTime[ORIGIN_BACKUP];

	int	CurrentOrigin;
	int	CurrentAngle;
} viewinterp_t;

//==========================
// V_InterpolatePos
//==========================
void V_InterpolatePos( struct ref_params_s *pparams )
{
	static Vector lastorg;
	static viewinterp_t	ViewInterp;

	// view is the weapon model (only visible from inside body )
	cl_entity_t *view = GET_VIEWMODEL();

	Vector delta = pparams->simorg - lastorg;

	if( delta.Length() != 0.0f )
	{
		ViewInterp.Origins[ViewInterp.CurrentOrigin & ORIGIN_MASK] = pparams->simorg;
		ViewInterp.OriginTime[ViewInterp.CurrentOrigin & ORIGIN_MASK] = pparams->time;
		ViewInterp.CurrentOrigin++;

		lastorg = pparams->simorg;
	}

	if( cl_vsmoothing->value && pparams->smoothing && ( pparams->maxclients > 1 ))
	{
		int i, foundidx;
		float t;

		if( cl_vsmoothing->value < 0.0f )
			CVAR_SET_FLOAT( "cl_vsmoothing", 0.0 );

		t = pparams->time - cl_vsmoothing->value;

		for( i = 1; i < ORIGIN_MASK; i++ )
		{
			foundidx = ViewInterp.CurrentOrigin - 1 - i;

			if( ViewInterp.OriginTime[foundidx & ORIGIN_MASK] <= t )
				break;
		}

		if( i < ORIGIN_MASK &&  ViewInterp.OriginTime[foundidx & ORIGIN_MASK] != 0.0f )
		{
			// Interpolate
			Vector neworg;
			double dt, frac;

			dt = ViewInterp.OriginTime[(foundidx + 1) & ORIGIN_MASK] - ViewInterp.OriginTime[foundidx & ORIGIN_MASK];
			if( dt > 0.0f )
			{
				frac = ( t - ViewInterp.OriginTime[foundidx & ORIGIN_MASK] ) / dt;
				delta = ViewInterp.Origins[( foundidx + 1 ) & ORIGIN_MASK] - ViewInterp.Origins[foundidx & ORIGIN_MASK];
				frac = Q_min( 1.0, frac );

				neworg = ViewInterp.Origins[foundidx & ORIGIN_MASK] + delta * frac;

				// dont interpolate large changes (less than 64 units)
				if( delta.Length() < 64 )
				{
					delta = neworg - pparams->simorg;
					pparams->simorg += delta;
					pparams->vieworg += delta;
					view->origin += delta;
				}
			}
		}
	}
}

//==========================
// V_CalcFirstPersonRefdef
//==========================
void V_CalcFirstPersonRefdef( struct ref_params_s *pparams )
{
	V_DriftPitch( pparams );

	float bob = V_CalcBob( pparams );

	pparams->vieworg = pparams->simorg;
	pparams->vieworg += pparams->viewheight;
	pparams->vieworg.z += bob;

	pparams->viewangles = pparams->cl_viewangles;

	gEngfuncs.V_CalcShake();
	gEngfuncs.V_ApplyShake( pparams->vieworg, pparams->viewangles, 1.0f );

	V_CalcSendOrigin( pparams );

	float waterOffset = V_CalcWaterLevel( pparams );
	pparams->vieworg[2] += waterOffset;

	V_CalcViewRoll( pparams );
	V_AddIdle( pparams );

	// offsets
	AngleVectors( pparams->cl_viewangles, pparams->forward, pparams->right, pparams->up );

	cl_entity_t *view = GET_VIEWMODEL();
	Vector lastAngles = view->angles = pparams->cl_viewangles;

	V_CalcGunAngle( pparams );

	// use predicted origin as view origin.
	view->origin = pparams->simorg;      
	view->origin += pparams->viewheight;
	view->origin.z += waterOffset;

	// Let the viewmodel shake at about 10% of the amplitude
	gEngfuncs.V_ApplyShake( view->origin, view->angles, 0.9f );

	view->origin += pparams->forward * bob * 0.4f;
	view->origin.z += bob;

	view->angles[PITCH] -= bob * 0.3f;
	view->angles[YAW] -= bob * 0.5f;
	view->angles[ROLL] -= bob * 1.0f;
	// P15bu.1: the GoldSrc 1-unit drop plus the viewsize fudge (keeps the amount of weapon visible roughly equal with different FOV), or none for a
	// model that carries its own view settings (the CS:S eye position); tf_viewmodel_style::OriginUp
	view->origin.z += tf_viewmodel_style::OriginUp( R_ViewModelProfile(), pparams->viewsize );

	V_CalcViewModelLag( pparams, view->origin, view->angles, lastAngles );

	pparams->viewangles += pparams->punchangle;

	// P15r: look through the view model's animated camera bone during draw, reload and holster (tf_view_tilt.h). Only the rendered
	// view turns; the aim and the view model's placement do not.
	{
		static tf_view_tilt::Fader s_tilt;
		Vector4D captured;
		bool tiltSequence = false;
		int age = -1;
		const bool fresh = R_StudioGetViewModelCameraTilt( captured, tiltSequence, age ) && age >= 0 && age < 3 && tiltSequence;
		const Vector4D tilt = s_tilt.Step( fresh, captured, pparams->frametime );
		if( s_tilt.weight > 0.0f )
			pparams->viewangles = tf_view_tilt::ApplyTilt( pparams->viewangles, tilt );
#ifdef TF_DEV_TESTS
		// tf_view_tilt_debug 1: the captured bone turn (also outside the tilt sequences, to show the rest pose is no turn) and the applied tilt
		static float s_nextTiltLog = 0.0f;
		if( gEngfuncs.pfnGetCvarFloat( "tf_view_tilt_debug" ) >= 1.0f && ( pparams->time >= s_nextTiltLog || pparams->time + 1.0f < s_nextTiltLog ))
		{
			s_nextTiltLog = pparams->time + 0.1f;
			matrix3x4 capM( g_vecZero, age >= 0 ? captured : tf_view_tilt::Identity() ), appM( g_vecZero, tilt );
			const Vector cap = capM.GetAngles(), app = appM.GetAngles();
			gEngfuncs.Con_Printf( "TFViewTilt t=%.2f model=%s seq=%d tiltSeq=%d age=%d captured=(%.2f %.2f %.2f) weight=%.2f applied=(%.2f %.2f %.2f)\n",
				pparams->time, view->model ? view->model->name : "-", view->curstate.sequence, tiltSequence ? 1 : 0, age,
				cap[PITCH], cap[YAW], cap[ROLL], s_tilt.weight, app[PITCH], app[YAW], app[ROLL] );
		}
#endif
	}

	static float lasttime, oldz = 0;

	if( !pparams->smoothing && pparams->onground && pparams->simorg[2] - oldz > 0.0f )
	{
		float steptime;
		
		steptime = pparams->time - lasttime;
		if( steptime < 0 ) steptime = 0;

		oldz += steptime * 150.0f;

		if( oldz > pparams->simorg[2] )
			oldz = pparams->simorg[2];
		if( pparams->simorg[2] - oldz > pparams->movevars->stepsize )
			oldz = pparams->simorg[2] - pparams->movevars->stepsize;

		pparams->vieworg[2] += oldz - pparams->simorg[2];
		view->origin.z += oldz - pparams->simorg[2];
	}
	else
	{
		oldz = pparams->simorg[2];
	}

	lasttime = pparams->time;

	// smooth player view in multiplayer
	V_InterpolatePos( pparams );
}

//==========================
// V_CalcSpectatorRefdef (P15ca.15)
// A dead player watching the round: first person = the watched player's eye (his origin + the server's view height, his angles; the player pitch is
// sent divided by -3) with his view model, chase = behind him, roam = the stock free camera. The server put the spectator's own origin on the
// watched player, so the engine's visibility is already his.
//==========================
void V_CalcSpectatorRefdef( struct ref_params_s *pparams )
{
	cl_entity_t *view = GET_VIEWMODEL();
	const int mode = gHUD.m_iObserverMode;
	const int target = tf_spectate_client::Target();
	cl_entity_t *ent = target > 0 ? GET_ENTITY( target ) : NULL;

	if( mode == OBS_ROAMING || !ent || !ent->player || ( mode != OBS_IN_EYE && mode != OBS_CHASE_FREE ))
	{
		// a free camera, or nobody to follow (the fixed death view): the predicted position and the player's own mouse angles
		pparams->vieworg = pparams->simorg;
		pparams->vieworg += pparams->viewheight;
		pparams->viewangles = pparams->cl_viewangles;
		if( view )
			view->model = NULL;
		return;
	}

	Vector eye = ent->origin;
	eye += pparams->viewheight;
	Vector angles = ent->angles;
	angles[PITCH] *= -3.0f;
	angles[ROLL] = 0.0f;
	if( angles[PITCH] > 180.0f )
		angles[PITCH] -= 360.0f;

#ifdef TF_DEV_TESTS
	{
		static float s_next = 0.0f;
		if( pparams->time >= s_next || pparams->time + 1.0f < s_next )
		{
			s_next = pparams->time + 1.0f;
			gEngfuncs.Con_Printf( "TFSPECVIEW mode=%d target=%d eye=(%.1f %.1f %.1f) ang=(%.1f %.1f %.1f) entang=(%.1f %.1f %.1f) cur=(%.1f %.1f %.1f) viewheight=%.1f simorg=(%.1f %.1f %.1f)\n", mode, target, eye[0], eye[1], eye[2], angles[0], angles[1], angles[2],
				ent->angles[0], ent->angles[1], ent->angles[2], ent->curstate.angles[0], ent->curstate.angles[1], ent->curstate.angles[2], pparams->viewheight[2], pparams->simorg[0], pparams->simorg[1], pparams->simorg[2] );
		}
	}
#endif
	if( mode == OBS_CHASE_FREE )
	{
		V_GetChaseOrigin( angles, eye, cl_chasedist->value, pparams->vieworg );
		pparams->viewangles = angles;
		if( view )
			view->model = NULL;
		return;
	}

	pparams->vieworg = eye;
	pparams->viewangles = angles;
	AngleVectors( angles, pparams->forward, pparams->right, pparams->up );
	if( view )
	{
		view->origin = eye;
		view->origin.z += tf_viewmodel_style::OriginUp( R_ViewModelProfile(), pparams->viewsize );
		view->angles = angles;
	}
}

//==========================
// V_CalcRefdef
//==========================
extern void TF_NoteViewMovement( const float *simvel, int onground );

void V_CalcRefdef( struct ref_params_s *pparams )
{
	// store a local copy in case we need to calc firstperson later
	memcpy( &tr.viewparams, pparams, sizeof( ref_params_t ));

	TF_NoteViewMovement( pparams->simvel, pparams->onground );	// P10a: cl_lw 0 accuracy fallback
	is_paused = pparams->paused != 0;
	if( is_paused ) 
		return;

	const bool beginIntermission = g_intermissionView.Begin( pparams->intermission != 0 );	// P15be.1: true on the first intermission frame only

	if( tf_killcam_client::Active())
	{
		tf_killcam_client::CalcRefdef( pparams );	// P15ca.14: through the killer's eyes (a final killcam also plays over the intermission)
	}
	else if( pparams->intermission )
	{
		V_CalcIntermisionRefdef( pparams, beginIntermission );
	}
	else if( gHUD.m_iObserverMode != 0 )
	{
		V_CalcSpectatorRefdef( pparams );	// P15ca.15
	}
	else if( pparams->viewentity > pparams->maxclients )
	{
		V_CalcCameraRefdef( pparams );
	}
	else if( gHUD.m_iCameraMode )
	{
		V_CalcThirdPersonRefdef( pparams );
	}
	else
	{
		V_CalcFirstPersonRefdef( pparams );
		TF_ApplyViewFrameOverride( GET_VIEWMODEL());	// P15as.2: the stab's reverse draws stab_start backwards
	}

	tf_viewmodel_opacity_client::Apply( GET_VIEWMODEL());	// P15cg.3: the view model's opacity of this frame

	if( !pparams->intermission )
		g_drewPlayFrame = true;		// P15bi.2 (D5)

	// P15be.1: the last drawn view, the last resort of an intermission that cannot read even the local player
	g_lastVieworg = pparams->vieworg;
	g_lastViewangles = pparams->viewangles;
	g_haveLastView = true;
}
