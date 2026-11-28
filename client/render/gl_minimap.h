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

#include "gl_local.h"
#include "texture_handle.h"

// world rectangle and texture mapping (north = +Y, east = +X, texture row 0 is south)
struct MinimapFrame
{
	Vector2D	worldMins;	// rectangle R (world bounds + margin)
	Vector2D	worldSize;
	float		texelSize;	// world units per texel
	int		width, height;	// texture size in texels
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

	const MinimapFrame &GetFrame() const { return m_frame; }
	bool HasWorld() const { return m_bHasWorld; }
	bool IsAvailable() const;			// false with gl_renderer 0
	const CMinimapTarget &GetFull() const { return m_full; }
	bool HasFullPass() const { return m_full.Valid() && m_fullBaked; }

	void Rebake();
	void Dump();					// tf_minimap_dump
private:
	void ComputeFrame();
	void BakeFullPass( RefParams params );

	bool		m_bHasWorld = false;
	bool		m_bBaking = false;
	bool		m_fullBaked = false;
	bool		m_fullQueued = false;
	MinimapFrame	m_frame;
	ref_overview_t	m_ortho;
	float		m_zTop = 0.0f, m_zBottom = 0.0f;
	CMinimapTarget	m_full;
};

extern CMinimapBaker g_Minimap;

extern cvar_t *tf_minimap;
extern cvar_t *tf_minimap_texel;
extern cvar_t *tf_minimap_debug;

#endif // GL_MINIMAP_H
