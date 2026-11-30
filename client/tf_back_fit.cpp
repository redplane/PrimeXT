/*
tf_back_fit.cpp - Tactical Force P13g: see tf_back_fit.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_back_fit.h"
#include <math.h>
#include <map>
#include <utility>
#include <vector>
#include <algorithm>

namespace tf_back_fit
{
int SkinPlayerFrame( const studiohdr_t *hdr, const matrix3x4 bones[], const Vector &origin, float yawDegrees, float *out3, int maxOut, int onlyBodypart, int *outBone )
{
	if( !hdr || !bones || !out3 || hdr->numbodyparts <= 0 )
		return 0;
	const float yaw = yawDegrees * 3.14159265f / 180.0f;
	const float cy = cosf( yaw ), sy = sinf( yaw );
	int n = 0;
	const mstudiobodyparts_t *bp = (const mstudiobodyparts_t *)( (const byte *)hdr + hdr->bodypartindex );
	for( int b = 0; b < hdr->numbodyparts; b++ )
	{
		if( bp[b].nummodels < 1 || ( onlyBodypart >= 0 && b != onlyBodypart ))
			continue;
		const mstudiomodel_t *sub = (const mstudiomodel_t *)( (const byte *)hdr + bp[b].modelindex );
		const byte *vinfo = (const byte *)hdr + sub->vertinfoindex;
		const Vector *verts = (const Vector *)( (const byte *)hdr + sub->vertindex );
		for( int v = 0; v < sub->numverts && n < maxOut; v++ )
		{
			Vector w = bones[vinfo[v]].VectorTransform( verts[v] ) - origin;
			out3[n * 3 + 0] = w.x * cy + w.y * sy;		// forward
			out3[n * 3 + 1] = -w.x * sy + w.y * cy;		// left
			out3[n * 3 + 2] = w.z;
			if( outBone ) outBone[n] = vinfo[v];
			n++;
		}
	}
	return n;
}

void BuildSurface( const studiohdr_t *hdr, const float *p3, int nSkinned, int bodypart, Surface &out )
{
	out.cells.clear();
	if( !hdr || !p3 || bodypart < 0 || bodypart >= hdr->numbodyparts )
		return;
	const float cs = 0.5f;
	const mstudiobodyparts_t *bp = (const mstudiobodyparts_t *)( (const byte *)hdr + hdr->bodypartindex );
	if( bp[bodypart].nummodels < 1 )
		return;
	const mstudiomodel_t *sub = (const mstudiomodel_t *)( (const byte *)hdr + bp[bodypart].modelindex );
	const mstudiomesh_t *meshes = (const mstudiomesh_t *)( (const byte *)hdr + sub->meshindex );
	for( int m = 0; m < sub->nummesh; m++ )
	{
		const short *cmd = (const short *)( (const byte *)hdr + meshes[m].triindex );
		int guard = 0;
		while( *cmd && guard++ < 100000 )
		{
			int n = *cmd++;
			const bool fan = n < 0;
			if( fan ) n = -n;
			const short *vs = cmd;
			cmd += n * 4;
			for( int k = 0; k + 2 < n; k++ )
			{
				int ia, ib, ic;
				if( fan ) { ia = vs[0]; ib = vs[( k + 1 ) * 4]; ic = vs[( k + 2 ) * 4]; }
				else if( k % 2 == 0 ) { ia = vs[k * 4]; ib = vs[( k + 1 ) * 4]; ic = vs[( k + 2 ) * 4]; }
				else { ia = vs[( k + 1 ) * 4]; ib = vs[k * 4]; ic = vs[( k + 2 ) * 4]; }
				if( ia >= nSkinned || ib >= nSkinned || ic >= nSkinned )
					continue;
				const float *pa = &p3[ia * 3], *pb = &p3[ib * 3], *pc = &p3[ic * 3];
				const float det = ( pb[1] - pa[1] ) * ( pc[2] - pa[2] ) - ( pc[1] - pa[1] ) * ( pb[2] - pa[2] );
				if( fabsf( det ) < 1e-9f )
					continue;
				const float y0 = fminf( pa[1], fminf( pb[1], pc[1] )), y1 = fmaxf( pa[1], fmaxf( pb[1], pc[1] ));
				const float z0 = fminf( pa[2], fminf( pb[2], pc[2] )), z1 = fmaxf( pa[2], fmaxf( pb[2], pc[2] ));
				for( int iy = (int)floorf( y0 / cs ); iy <= (int)ceilf( y1 / cs ); iy++ )
					for( int iz = (int)floorf( z0 / cs ); iz <= (int)ceilf( z1 / cs ); iz++ )
					{
						const float y = iy * cs, z = iz * cs;
						const float l1 = (( y - pa[1] ) * ( pc[2] - pa[2] ) - ( pc[1] - pa[1] ) * ( z - pa[2] )) / det;
						const float l2 = (( pb[1] - pa[1] ) * ( z - pa[2] ) - ( y - pa[1] ) * ( pb[2] - pa[2] )) / det;
						if( l1 < -1e-6f || l2 < -1e-6f || l1 + l2 > 1.000001f )
							continue;
						const float x = pa[0] + l1 * ( pb[0] - pa[0] ) + l2 * ( pc[0] - pa[0] );
						const std::pair<int, int> key( iy, iz );
						auto it = out.cells.find( key );
						if( it == out.cells.end() || x < it->second )
							out.cells[key] = x;
					}
			}
		}
	}
}

SurfaceFit MeasureSurface( const Surface &surf, const float *w3, int nW, float bandLow, float bandHigh )
{
	SurfaceFit r;
	r.valid = false; r.gapMin = r.gapMed = r.gapP90 = r.gapMax = r.contact = 0.0f;
	if( !w3 || nW <= 0 )
		return r;
	const float cs = 0.5f;
	std::map<std::pair<int, int>, float> inner;	// the weapon's largest x per cell
	for( int i = 0; i < nW; i++ )
	{
		const std::pair<int, int> key( (int)floorf( w3[i * 3 + 1] / cs + 0.5f ), (int)floorf( w3[i * 3 + 2] / cs + 0.5f ));
		auto it = inner.find( key );
		if( it == inner.end() || w3[i * 3] > it->second )
			inner[key] = w3[i * 3];
	}
	std::vector<float> gaps;
	int total = 0;
	for( const auto &c : inner )
	{
		const float z = c.first.second * cs;
		if( z < bandLow || z > bandHigh )
			continue;
		total++;
		auto s = surf.cells.find( c.first );
		if( s != surf.cells.end() )
			gaps.push_back( s->second - c.second );
	}
	if( gaps.empty() )
		return r;
	std::sort( gaps.begin(), gaps.end() );
	const int n = (int)gaps.size();
	r.valid = true;
	r.gapMin = gaps[0];
	r.gapMax = gaps[n - 1];
	r.gapMed = gaps[(int)( 0.5f * ( n - 1 ) + 0.5f )];
	r.gapP90 = gaps[(int)( 0.9f * ( n - 1 ) + 0.5f )];
	r.contact = 100.0f * n / ( total ? total : 1 );
	return r;
}

Shape MeasureShape( const float *weapon3, int nWeapon, const float *body3, const int *bodyBone, int nBody, const unsigned char *armMask, int maskCount )
{
	Shape s;
	s.vertDeg = 0.0f; s.yMin = s.yMax = s.zMin = s.zMax = s.length = s.armDepth = 0.0f; s.armInside = 0;
	if( !weapon3 || nWeapon < 3 )
		return s;
	double mx = 0, my = 0, mz = 0;
	for( int i = 0; i < nWeapon; i++ ) { mx += weapon3[i * 3]; my += weapon3[i * 3 + 1]; mz += weapon3[i * 3 + 2]; }
	mx /= nWeapon; my /= nWeapon; mz /= nWeapon;
	double c[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
	float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
	for( int i = 0; i < nWeapon; i++ )
	{
		const double d[3] = { weapon3[i * 3] - mx, weapon3[i * 3 + 1] - my, weapon3[i * 3 + 2] - mz };
		for( int a = 0; a < 3; a++ )
		{
			for( int b = 0; b < 3; b++ ) c[a][b] += d[a] * d[b];
			const float v = weapon3[i * 3 + a];
			if( v < lo[a] ) lo[a] = v;
			if( v > hi[a] ) hi[a] = v;
		}
	}
	double ax[3] = { 0.3, 0.2, 1.0 };	// power iteration: the principal axis
	for( int it = 0; it < 60; it++ )
	{
		double nx[3];
		for( int a = 0; a < 3; a++ ) nx[a] = c[a][0] * ax[0] + c[a][1] * ax[1] + c[a][2] * ax[2];
		const double len = sqrt( nx[0] * nx[0] + nx[1] * nx[1] + nx[2] * nx[2] );
		if( len < 1e-12 ) break;
		for( int a = 0; a < 3; a++ ) ax[a] = nx[a] / len;
	}
	s.vertDeg = (float)( acos( fabs( ax[2] ) > 1.0 ? 1.0 : fabs( ax[2] )) * 180.0 / 3.14159265358979 );
	s.yMin = lo[1]; s.yMax = hi[1]; s.zMin = lo[2]; s.zMax = hi[2];
	s.length = hi[2] - lo[2];
	if( body3 && bodyBone && armMask )
	{
		for( int i = 0; i < nBody; i++ )
		{
			const int b = bodyBone[i];
			if( b < 0 || b >= maskCount || !armMask[b] )
				continue;
			const float *p = &body3[i * 3];
			if( p[0] >= lo[0] && p[0] <= hi[0] && p[1] >= lo[1] && p[1] <= hi[1] && p[2] >= lo[2] && p[2] <= hi[2] )
			{
				s.armInside++;
				if( hi[0] - p[0] > s.armDepth ) s.armDepth = hi[0] - p[0];
			}
		}
	}
	return s;
}

Result Measure( const float *body3, int nBody, const float *weapon3, int nWeapon )
{
	Result r;
	r.valid = false;
	r.gapMin = r.gapMax = r.depth = r.overlap = 0.0f;
	r.bodyVerts = nBody;
	r.weaponVerts = nWeapon;
	if( !body3 || !weapon3 || nBody <= 0 || nWeapon <= 0 )
		return r;

	const float cell = 1.5f;
	std::map<std::pair<int, int>, float> surface;
	for( int i = 0; i < nBody; i++ )
	{
		const std::pair<int, int> k( (int)floorf( body3[i * 3 + 1] / cell + 0.5f ), (int)floorf( body3[i * 3 + 2] / cell + 0.5f ));
		auto it = surface.find( k );
		if( it == surface.end() || body3[i * 3] < it->second )
			surface[k] = body3[i * 3];
	}

	float gmin = 1e9f, gmax = -1e9f, xmin = 1e9f, xmax = -1e9f;
	int covered = 0;
	for( int i = 0; i < nWeapon; i++ )
	{
		const float x = weapon3[i * 3];
		if( x < xmin ) xmin = x;
		if( x > xmax ) xmax = x;
		const std::pair<int, int> k( (int)floorf( weapon3[i * 3 + 1] / cell + 0.5f ), (int)floorf( weapon3[i * 3 + 2] / cell + 0.5f ));
		auto it = surface.find( k );
		if( it == surface.end() )
			continue;
		covered++;
		const float g = it->second - x;
		if( g < gmin ) gmin = g;
		if( g > gmax ) gmax = g;
	}
	r.depth = xmax - xmin;
	r.overlap = 100.0f * covered / nWeapon;
	if( covered > 0 )
	{
		r.gapMin = gmin;
		r.gapMax = gmax;
		r.valid = true;
	}
	return r;
}
}
