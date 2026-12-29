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

#include "hud.h"
#include "utils.h"
#include "tf_killcam_client.h"
#include "tf_killcam.h"
#include "tf_sprint_fx_client.h"	// P15cr.1

int CHud::UpdateClientData(client_data_t *cdata, float time)
{
	m_vecOrigin = cdata->origin;
	m_vecAngles = cdata->viewangles;
	m_iKeyBits = CL_ButtonBits( 0 );
//	m_iWeaponBits = cdata->iWeaponBits;

	Think();

	cdata->fov = m_iFOV + tf_sprint_fx_client::FovAdd();	// P15cr.1: the zombie sprint widens the world view only (m_iFOV, so the sensitivity and the zoom, is untouched)
	tf_killcam_client::ReplayZoom rz = {};
	if( tf_killcam_client::CurrentZoom( rz ))	// P15cc.4: a kill cam's field of view is the killer's recorded one, never the watcher's own
		cdata->fov = tf_killcam::ReplayFov( rz.fov, (int)Q_max( default_fov->value, 90.0f ));
	v_idlescale = m_iConcussionEffect;
	CL_ResetButtonBits( m_iKeyBits );

	// return 1 if in anything in the client_data struct has been changed, 0 otherwise
	return 1;
}
