/*
tf_flash_trace.cpp - Tactical Force P15ag: the wall thickness on a flashbang path (see tf_flash_trace.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_flash_trace.h"
#include "physcallback.h"
#include "material.h"
#include "entities/func_break.h"
#include "weapons/tf_flashbang.h"
#include <string.h>

namespace
{
constexpr float kStep = 1.0f;		// u: the exit of a wall is searched in 1 u steps (2.54 cm)
constexpr float kProbe = 0.5f;		// u: a probe from each step point; startsolid = still inside the solid
constexpr int kMaxSegments = 16;
}

bool TF_IsGlassHit( const TraceResult &tr, const Vector &start, const Vector &end )
{
	if( !UTIL_IsValidEntity( tr.pHit ))
		return false;
	CBaseEntity *hit = CBaseEntity::Instance( tr.pHit );
	if( !hit )
		return false;
	const bool brush = UTIL_GetModelType( hit->pev->modelindex ) == mod_brush;
	if( hit->pev->rendermode != kRenderNormal && brush && ENTINDEX( tr.pHit ) != 0 )
		return true;	// the engine's own idea of glass (ignore_glass): a translucent brush entity
	if( CBreakable *b = dynamic_cast<CBreakable *>( hit ))
		if( b->m_Material == matGlass || b->m_Material == matUnbreakableGlass )
			return true;
	if( brush )
	{
		msurface_t *surf = TRACE_SURFACE( tr.pHit, start, end );
		if( surf )
		{
			matdef_t *m = COM_MatDefFromSurface( surf, tr.vecEndPos );
			if( m && !strcmp( m->name, "glass" ))
				return true;
		}
	}
	return false;
}

FlashPath TF_FlashPath( const Vector &from, const Vector &to, edict_t *ignore, edict_t *target )
{
	FlashPath path = { 0.0f, 0.0f, 0, false, false };
	Vector cur = from;
	for( int seg = 0; seg < kMaxSegments; seg++ )
	{
		TraceResult tr;
		UTIL_TraceLine( cur, to, ignore_monsters, dont_ignore_glass, ignore, &tr );
		if( tr.flFraction >= 1.0f || ( target && tr.pHit == target ))
			return path;

		const Vector entry = tr.vecEndPos;
		const float total = ( to - entry ).Length();
		if( total < 0.01f )
			return path;
		const Vector dir = ( to - entry ) * ( 1.0f / total );
		const bool glass = TF_IsGlassHit( tr, cur, to );

		// the exit: the first step point whose probe no longer starts inside a solid
		float d = kStep;
		bool exited = false;
		const float limit = tf_flashbang::kMaxWallU + kStep;
		for( ; d <= total && d <= limit; d += kStep )
		{
			TraceResult pr;
			const Vector pt = entry + dir * d;
			UTIL_TraceLine( pt, pt + dir * kProbe, ignore_monsters, dont_ignore_glass, ignore, &pr );
			if( !pr.fStartSolid )
			{
				exited = true;
				break;
			}
		}
		if( d > total )
			d = total;	// the far end itself is inside the solid
		else if( exited )
		{
			// refine the exit between the last step point inside (d - kStep) and the first one outside (d): 5 halvings, about 0.03 u
			float lo = d - kStep, hi = d;
			for( int k = 0; k < 5; k++ )
			{
				const float mid = 0.5f * ( lo + hi );
				TraceResult mr;
				const Vector mp = entry + dir * mid;
				UTIL_TraceLine( mp, mp + dir * kProbe, ignore_monsters, dont_ignore_glass, ignore, &mr );
				if( mr.fStartSolid ) lo = mid; else hi = mid;
			}
			d = hi;
		}
		path.segments++;
		if( glass )
			path.glassU += d;
		else
		{
			path.wallU += d;
			path.blocked = true;
		}
		if( path.wallU >= tf_flashbang::kMaxWallU )
		{
			path.wallU = tf_flashbang::kMaxWallU;
			path.capped = true;
			return path;
		}
		if( !exited && d >= total )
			return path;	// the path ends inside the solid (a target embedded in a wall)
		cur = entry + dir * ( d + 0.1f );
	}
	path.capped = true;
	return path;
}
