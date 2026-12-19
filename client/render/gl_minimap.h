/*
gl_minimap.h - automatic top-down minimap bake (Tactical Force P9)
Renders the loaded BSP with the orthographic overview path into an off-screen
texture, so the HUD can draw a circular minimap without any hand-made overview image.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef GL_MINIMAP_H
#define GL_MINIMAP_H

#include "cvardef.h"
#include "gl_local.h"
#include "texture_handle.h"

#define MINIMAP_MAX_SLICES	16
#define MINIMAP_BAND_FULL	(-1)	// special band: the unsliced full pass (tf_minimap_debug 2)

// world rectangle and texture mapping (north = +Y, east = +X, texture row 0 is south)
struct MinimapFrame
{
	Vector2D	worldMins;	// rectangle R (world bounds + margin)
	Vector2D	worldSize;
	float		texelSize;	// world units per texel
	int		width, height;	// texture size in texels
};

// one composed height slice: RGBA8, mipmapped
struct MinimapSlice
{
	TextureHandle	texture;
	char		texName[32] = "";	// P15ca.19: the name the texture was made under (it owns the slot only while the slot carries it)
	int		band = 0;
	float		zTop = 0.0f, zBottom = 0.0f, refZ = 0.0f;
	unsigned int	lastUsed = 0;
	bool		used = false;
};

// an off-screen RGBA8 colour target with a readable depth texture
class CMinimapTarget
{
public:
	bool Init( const char *name, int width, int height );
	void Free();
	void Bind();
	bool Valid() const { return m_fbo != 0; }
	TextureHandle GetColor() const { return m_color; }
	TextureHandle GetDepth() const { return m_depth; }
	int GetWidth() const { return m_width; }
	int GetHeight() const { return m_height; }
private:
	GLuint		m_fbo = 0;
	TextureHandle	m_color;
	TextureHandle	m_depth;
	char		m_colorName[48] = "", m_depthName[48] = "";	// P15ca.19: the names the textures were made under
	int		m_width = 0, m_height = 0;
};

class CMinimapBaker
{
public:
	void Init();					// cvars, commands
	void OnWorldLoaded();				// compute R, queue the full pass
	void OnWorldFreed();				// free every target
	void RunPendingBakes( RefParams params );	// from GL_BackendStartFrame; at most one job per frame

	const ref_overview_t *GetOrthoParms() const { return &m_ortho; }
	bool IsMinimapPass() const { return m_bBaking; }
	bool GetOrthoRect( Vector2D &center, Vector2D &half ) const;

	// returns the slice for the player's height: the current one, or the last good one while a new band bakes
	const MinimapSlice *AcquireSlice( float feetZ );
	const MinimapFrame &GetFrame() const { return m_frame; }
	bool HasWorld() const { return m_bHasWorld; }
	bool IsAvailable() const;			// false with gl_renderer 0
	bool HasFullPass() const { return m_full.Valid() && m_fullBaked; }
	float GetWorldMinZ() const { return m_worldMinZ; }
	Vector2D GetWorldMaxXY() const { return Vector2D( m_frame.worldMins.x + m_frame.worldSize.x, m_frame.worldMins.y + m_frame.worldSize.y ); }

	void Rebake();
	void Dump();					// tf_minimap_dump
private:
	void ComputeFrame();
	void CheckCvarChanges();
	void SetOrtho( float zTop, float zBottom );
	void RenderPass( CMinimapTarget &target, float zTop, float zBottom );
	void BakeFullPass();
	void BakeBand( int band );
	bool EnsureComposeShader();
	void FreeComposeShader();
	void Compose( MinimapSlice &slice, const CMinimapTarget &bandTarget, float bandZTop, float bandD );
	MinimapSlice *FindSlice( int band );
	MinimapSlice *AllocSlice();
	void FreeSlices();
	void QueueBand( int band );
	void WriteTga( CMinimapTarget &target, const char *path );

	bool		m_bHasWorld = false;
	bool		m_bBaking = false;
	bool		m_fullBaked = false;
	bool		m_fullQueued = false;
	MinimapFrame	m_frame;
	ref_overview_t	m_ortho;
	float		m_worldMinZ = 0.0f, m_worldMaxZ = 0.0f;
	float		m_fullZTop = 0.0f, m_fullD = 1.0f;
	CMinimapTarget	m_full;
	CMinimapTarget	m_scratch;

	// slices: LRU cache
	MinimapSlice	m_slices[MINIMAP_MAX_SLICES];
	unsigned int	m_useCounter = 0;
	int		m_curBand = -2;
	int		m_travelDir = 0;		// +1 climbing, -1 descending (last significant height change)
	float		m_lastFeetZ = 0.0f;
	int		m_maxBand = 0;
	const MinimapSlice *m_lastGood = NULL;
	int		m_jobs[4];			// queued band jobs
	int		m_numJobs = 0;

	// compose shader
	GLuint		m_composeProg = 0;
	GLuint		m_composeVAO = 0, m_composeVBO = 0, m_composeFBO = 0;
	bool		m_composeFailed = false;
	GLint		m_uBandColor = -1, m_uBandDepth = -1, m_uFullColor = -1, m_uFullDepth = -1;
	GLint		m_uTexel = -1, m_uBandRange = -1, m_uFullRange = -1, m_uBandInfo = -1;

	// cvar snapshot for change detection
	float		m_oldTexel = 0.0f, m_oldStep = 0.0f, m_oldAbove = 0.0f, m_oldBelow = 0.0f, m_oldCache = 0.0f, m_oldDebug = 0.0f;
};

extern CMinimapBaker g_Minimap;

extern cvar_t *tf_minimap;
extern cvar_t *tf_minimap_texel;
extern cvar_t *tf_minimap_debug;
extern cvar_t *tf_minimap_slice_step;
extern cvar_t *tf_minimap_slice_above;
extern cvar_t *tf_minimap_slice_below;
extern cvar_t *tf_minimap_cache;

#endif // GL_MINIMAP_H
