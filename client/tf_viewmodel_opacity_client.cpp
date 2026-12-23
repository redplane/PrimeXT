/*
tf_viewmodel_opacity_client.cpp - Tactical Force P15cg.3: the view model takes the player's opacity
*/
#include "hud.h"
#include "utils.h"
#include "cl_entity.h"
#include "const.h"
#include "tf_viewmodel_opacity.h"
#include "tf_viewmodel_opacity_client.h"
#include "tf_killcam_client.h"

namespace tf_viewmodel_opacity_client
{
namespace
{
int g_code = 0;
int g_amt = tf_viewmodel_opacity::kOpaque;
bool g_draw = true;
int g_loggedAmt = -1;
}

void NoteServer( int code )
{
	g_code = code;
}

void Apply( struct cl_entity_s *view )
{
	int amt = tf_viewmodel_opacity::DecodeCode( g_code );
	const char *source = "self";
	int killAmt = 0;
	if( tf_killcam_client::KillerViewAmtNow( killAmt ))
	{
		amt = killAmt;
		source = "killcam";
	}
	else if( gHUD.m_iObserverMode != 0 )
		source = "spectate";
	const tf_viewmodel_opacity::ViewDraw d = tf_viewmodel_opacity::ForAmt( amt );
	g_amt = amt;
	g_draw = d.draw;
	if( view )
	{
		view->curstate.rendermode = d.renderMode;
		view->curstate.renderamt = d.renderAmt;
		view->curstate.renderfx = kRenderFxNone;
	}
	if( amt != g_loggedAmt )
	{
		g_loggedAmt = amt;
		gEngfuncs.Con_DPrintf( "TFVIEWMODEL opacity amt=%d source=%s\n", amt, source );
	}
}

bool DrawnThisFrame( void ) { return g_draw; }
int CurrentAmt( void ) { return g_amt; }
}
