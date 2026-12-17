/*
tf_load_entity.cpp - client entity 0 for render code that runs while models load (Tactical Force P15at)
*/

#include "hud.h"
#include "utils.h"
#include "tf_load_entity.h"
#include <string.h>

namespace tf_load_entity
{
static cl_entity_t g_fallback;

cl_entity_t *Fallback( void )
{
	memset( &g_fallback, 0, sizeof( g_fallback ));
	g_fallback.curstate.rendermode = kRenderNormal;
	return &g_fallback;
}

cl_entity_t *WorldOrFallback( cl_entity_t *world )
{
	return world ? world : Fallback();
}

bool IsFallback( const cl_entity_t *e )
{
	return e == &g_fallback;
}

const char *SiteName( Site s )
{
	switch( s )
	{
	case Site::Studio: return "studio";
	case Site::World: return "world";
	}
	return "";
}

#ifdef TF_DEV_TESTS
static bool DevForced( void )
{
	return gEngfuncs.pfnGetCvarFloat( "tf_dev_load_fallback" ) == 1.0f;
}

void RegisterDevCvar( void )
{
	gEngfuncs.pfnRegisterVariable( "tf_dev_load_fallback", "0", FCVAR_CLIENTDLL );	// test build: 1 = every load-time lookup uses the fallback entity
}
#endif

cl_entity_t *ForLoad( Site site, const char *what )
{
	cl_entity_t *world = GET_ENTITY( 0 );
	const char *reason = "no-entities";
#ifdef TF_DEV_TESTS
	if( DevForced( ))
	{
		world = nullptr;
		reason = "dev";
	}
#endif
	if( world )
		return world;

	// one line per (site, model): the world site is asked once per surface
	static Site lastSite = Site::World;
	static char lastWhat[256] = "";
	static bool haveLast = false;
	if( !what ) what = "";
	if( !haveLast || lastSite != site || strcmp( lastWhat, what ))
	{
		gEngfuncs.Con_DPrintf( "TFLOADENT fallback site=%s model=%s reason=%s\n", SiteName( site ), what, reason );
		lastSite = site;
		strncpy( lastWhat, what, sizeof( lastWhat ) - 1 );
		lastWhat[sizeof( lastWhat ) - 1] = '\0';
		haveLast = true;
	}
	return Fallback();
}
}
