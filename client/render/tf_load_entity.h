/*
tf_load_entity.h - client entity 0 for render code that runs while models load (Tactical Force P15at)
During a multiplayer map change the engine frees the client entity array (CL_Disconnect -> CL_ClearState -> CL_FreeEdicts)
until the new serverdata arrives, while the listen server already spawns the new map's entities and precaches their models.
Load-time render code (studio ProcessUserData, world shader scene) must use ForLoad, never GET_ENTITY( 0 ) directly.
*/
#pragma once

#include "cl_entity.h"

namespace tf_load_entity
{
enum class Site : unsigned char { Studio = 0, World };

// a static, zeroed cl_entity_t (index 0, no model, kRenderNormal, no effects), re-zeroed on every call; never null, never drawn
cl_entity_t *Fallback( void );
// pure: world != nullptr -> world, else Fallback()
cl_entity_t *WorldOrFallback( cl_entity_t *world );
bool IsFallback( const cl_entity_t *e );
// WorldOrFallback( GET_ENTITY( 0 )); in the test build tf_dev_load_fallback 1 forces the fallback. Logs a TFLOADENT line when the fallback is used.
cl_entity_t *ForLoad( Site site, const char *what );
const char *SiteName( Site s );
#ifdef TF_DEV_TESTS
void RegisterDevCvar( void );
#endif
}
