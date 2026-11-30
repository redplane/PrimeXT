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
#include <string.h>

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

// ===================================================================================================================================================================
// P13h: the two-point sling (see tf_back_fit.h)
// ===================================================================================================================================================================
namespace
{
inline float Dot3( const Vector &a, const Vector &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vector Cross3( const Vector &a, const Vector &b ) { return Vector( a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x ); }
inline Vector Norm3( const Vector &a ) { const float l = sqrtf( Dot3( a, a )); return l > 1e-9f ? a * ( 1.0f / l ) : Vector( 0, 0, 1 ); }
inline Vector Ortho3( const Vector &v, const Vector &axisUnit ) { return Norm3( v - axisUnit * Dot3( v, axisUnit )); }
const float kPi = 3.14159265358979f;

int BoneByName( const studiohdr_t *hdr, const char *name )
{
	const mstudiobone_t *b = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	for( int i = 0; i < hdr->numbones; i++ )
		if( !strcmp( b[i].name, name ))
			return i;
	return -1;
}

struct SkinnedVert { Vector p; int bone; Vector local; };

// every vertex of body part 0 in frame f, with its bone and its model-space (bone frame) position
void SkinWithLocal( const studiohdr_t *hdr, const matrix3x4 bones[], const Frame &f, std::vector<SkinnedVert> &out )
{
	out.clear();
	if( !hdr || hdr->numbodyparts <= 0 )
		return;
	const mstudiobodyparts_t *bp = (const mstudiobodyparts_t *)( (const byte *)hdr + hdr->bodypartindex );
	if( bp[0].nummodels < 1 )
		return;
	const mstudiomodel_t *sub = (const mstudiomodel_t *)( (const byte *)hdr + bp[0].modelindex );
	const byte *vinfo = (const byte *)hdr + sub->vertinfoindex;
	const Vector *verts = (const Vector *)( (const byte *)hdr + sub->vertindex );
	out.reserve( sub->numverts );
	for( int v = 0; v < sub->numverts; v++ )
	{
		const Vector w = bones[vinfo[v]].VectorTransform( verts[v] ) - f.o;
		SkinnedVert s;
		s.p = Vector( Dot3( w, f.x ), Dot3( w, f.y ), Dot3( w, f.z ));
		s.bone = vinfo[v];
		s.local = verts[v];
		out.push_back( s );
	}
}

void FillMask( const studiohdr_t *hdr, const char *prefix, const char *const *needles, int nNeedles, unsigned char *mask )
{
	const mstudiobone_t *b = (const mstudiobone_t *)( (const byte *)hdr + hdr->boneindex );
	for( int i = 0; i < hdr->numbones && i < MAXSTUDIOBONES; i++ )
	{
		if( strncmp( b[i].name, prefix, strlen( prefix )))
			continue;
		for( int k = 0; k < nNeedles; k++ )
			if( strstr( b[i].name, needles[k] ))
				mask[i] = 1;
	}
}

Frame MakeFrame( const Vector &o, const Vector &back, const Vector &up )
{
	Frame f;
	f.o = o;
	f.z = Norm3( up );
	const Vector n = Ortho3( back, f.z );
	f.x = n * -1.0f;
	f.y = Cross3( f.z, f.x );
	return f;
}
}

int SkinFrame( const studiohdr_t *hdr, const matrix3x4 bones[], const Frame &f, float *out3, int maxOut, int onlyBodypart, int *outBone )
{
	if( !hdr || !bones || !out3 || hdr->numbodyparts <= 0 )
		return 0;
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
			const Vector w = bones[vinfo[v]].VectorTransform( verts[v] ) - f.o;
			out3[n * 3 + 0] = Dot3( w, f.x );
			out3[n * 3 + 1] = Dot3( w, f.y );
			out3[n * 3 + 2] = Dot3( w, f.z );
			if( outBone ) outBone[n] = vinfo[v];
			n++;
		}
	}
	return n;
}

SlingAnchors FindSlingAnchors( const studiohdr_t *body, const matrix3x4 refBones[], const Vector &origin, float yawDeg, const char **why )
{
	if( why ) *why = "ok";
	SlingAnchors a;
	memset( &a, 0, sizeof( a ));
	a.valid = false;
	if( !body || !refBones || body->numbones <= 0 || body->numbones > MAXSTUDIOBONES || body->numbodyparts <= 0 )
		{ if( why ) *why = "bad input"; return a; }
	BodyBones &bb = a.b;
	bb.pelvis = BoneByName( body, "Bip01 Pelvis" );
	bb.spine1 = BoneByName( body, "Bip01 Spine1" );
	bb.spine2 = BoneByName( body, "Bip01 Spine2" );
	bb.spine3 = BoneByName( body, "Bip01 Spine3" );
	bb.neck = BoneByName( body, "Bip01 Neck" );
	bb.head = BoneByName( body, "Bip01 Head" );
	bb.clavicle[0] = BoneByName( body, "Bip01 L Clavicle" );
	bb.clavicle[1] = BoneByName( body, "Bip01 R Clavicle" );
	bb.calf[0] = BoneByName( body, "Bip01 L Calf" );
	bb.calf[1] = BoneByName( body, "Bip01 R Calf" );
	if( bb.pelvis < 0 || bb.spine1 < 0 || bb.spine2 < 0 || bb.neck < 0 || bb.head < 0 || bb.clavicle[0] < 0 || bb.clavicle[1] < 0 || bb.calf[0] < 0 || bb.calf[1] < 0 )
		{ if( why ) *why = "missing bone"; return a; }
	static const char *const armNames[] = { "Clavicle", "UpperArm", "Forearm", "Hand", "Finger" };
	static const char *const legNames[] = { "Thigh", "Calf", "Foot", "Toe" };
	FillMask( body, "Bip01 R ", armNames, 5, bb.arm );
	FillMask( body, "Bip01 L ", legNames, 4, bb.leg );
	FillMask( body, "Bip01 R ", legNames, 4, bb.leg );
	bb.headMask[bb.head] = 1;
	bb.spineMask[bb.spine1] = bb.spineMask[bb.spine2] = 1;
	if( bb.spine3 >= 0 ) bb.spineMask[bb.spine3] = 1;

	// the rough frame: T from Spine1 -> Neck, the back = the player's back made orthogonal to T
	const float yr = yawDeg * kPi / 180.0f;
	const Vector T0 = Norm3( refBones[bb.neck].GetOrigin() - refBones[bb.spine1].GetOrigin());
	Frame f0 = MakeFrame( refBones[bb.pelvis].GetOrigin(), Vector( -cosf( yr ), -sinf( yr ), 0.0f ), T0 );
	( void )origin;
	std::vector<SkinnedVert> sv;
	SkinWithLocal( body, refBones, f0, sv );
	if( sv.empty() )
		{ if( why ) *why = "no vertices"; return a; }
	std::vector<float> p3( sv.size() * 3 );
	for( size_t i = 0; i < sv.size(); i++ ) { p3[i * 3] = sv[i].p.x; p3[i * 3 + 1] = sv[i].p.y; p3[i * 3 + 2] = sv[i].p.z; }
	Surface surf;
	BuildSurface( body, p3.data(), (int)sv.size(), 0, surf );
	float hip = Dot3( refBones[bb.pelvis].GetOrigin() - f0.o, f0.z ), shoulder = -1e9f;
	for( int c = 0; c < 2; c++ )
		shoulder = fmaxf( shoulder, Dot3( refBones[bb.clavicle[c]].GetOrigin() - f0.o, f0.z ));
	// the back normal: the plane x = a + b y + c z fitted on the back-most x of the cells of the right half of the back between the hip and the shoulder
	double A[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } }, rhs[3] = { 0, 0, 0 };
	int used = 0;
	for( const auto &c : surf.cells )
	{
		const float y = c.first.first * 0.5f, z = c.first.second * 0.5f;
		if( y > 0.0f || y < -10.0f || z < hip || z > shoulder )
			continue;
		const double v[3] = { 1.0, y, z };
		for( int i = 0; i < 3; i++ ) { for( int j = 0; j < 3; j++ ) A[i][j] += v[i] * v[j]; rhs[i] += v[i] * c.second; }
		used++;
	}
	if( used < 20 )
		{ if( why ) *why = "too few back cells"; return a; }
	double M[3][4];
	for( int i = 0; i < 3; i++ ) { for( int j = 0; j < 3; j++ ) M[i][j] = A[i][j]; M[i][3] = rhs[i]; }
	for( int i = 0; i < 3; i++ )
	{
		int piv = i;
		for( int r = i + 1; r < 3; r++ ) if( fabs( M[r][i] ) > fabs( M[piv][i] )) piv = r;
		if( fabs( M[piv][i] ) < 1e-9 )
			{ if( why ) *why = "singular plane fit"; return a; }
		for( int k = 0; k < 4; k++ ) { const double t = M[i][k]; M[i][k] = M[piv][k]; M[piv][k] = t; }
		for( int r = 0; r < 3; r++ )
		{
			if( r == i ) continue;
			const double fct = M[r][i] / M[i][i];
			for( int k = i; k < 4; k++ ) M[r][k] -= fct * M[i][k];
		}
	}
	const float pb = (float)( M[1][3] / M[1][1] ), pc = (float)( M[2][3] / M[2][2] );
	const Vector nBack = f0.x * -1.0f + f0.y * pb + f0.z * pc;	// the plane's normal on the back side
	const Frame f1 = MakeFrame( f0.o, nBack, T0 );
	SkinWithLocal( body, refBones, f1, sv );

	// the spine line's lateral position and the windows
	float y0 = 0.0f;
	int ny = 0;
	const int spines[3] = { bb.spine1, bb.spine2, bb.spine3 };
	for( int k = 0; k < 3; k++ )
		if( spines[k] >= 0 ) { y0 += Dot3( refBones[spines[k]].GetOrigin() - f1.o, f1.y ); ny++; }
	y0 /= ny;
	hip = Dot3( refBones[bb.pelvis].GetOrigin() - f1.o, f1.z );
	shoulder = -1e9f;
	for( int c = 0; c < 2; c++ )
		shoulder = fmaxf( shoulder, Dot3( refBones[bb.clavicle[c]].GetOrigin() - f1.o, f1.z ));
	float bestS = 1e9f, bestB = 1e9f;
	for( const SkinnedVert &v : sv )
	{
		const float R = -( v.p.y - y0 ), z = v.p.z;
		if( v.bone == bb.pelvis && fabsf( R ) <= 2.0f && z >= hip - 7.0f && z <= hip && v.p.x < bestS )
		{
			bestS = v.p.x; a.stock.bone = v.bone; a.stock.local = v.local; a.stock.valid = true;
		}
		if(( v.bone == bb.spine2 || ( bb.spine3 >= 0 && v.bone == bb.spine3 )) && R >= 4.0f && R <= 9.0f && z >= shoulder - 8.0f && z <= shoulder && v.p.x < bestB )
		{
			bestB = v.p.x; a.blade.bone = v.bone; a.blade.local = v.local; a.blade.valid = true;
		}
	}
	if( !a.stock.valid || !a.blade.valid )
		{ if( why ) *why = "no stock or blade vertex in the windows"; return a; }
	const Vector Nref = f1.x * -1.0f;
	a.normalInBlade = refBones[a.blade.bone].VectorIRotate( Nref );
	a.rightInBlade = refBones[a.blade.bone].VectorIRotate( f1.y * -1.0f );
	a.valid = true;
	return a;
}

Frame TorsoFrame( const SlingAnchors &a, const matrix3x4 bones[] )
{
	const Vector T = Norm3( bones[a.b.neck].GetOrigin() - bones[a.b.spine1].GetOrigin());
	const Vector Nw = bones[a.blade.bone].VectorRotate( a.normalInBlade );
	return MakeFrame( bones[a.b.pelvis].GetOrigin(), Nw, T );
}

WeaponAxes ComputeWeaponAxes( const float *own3, int n )
{
	WeaponAxes w;
	memset( &w, 0, sizeof( w ));
	if( !own3 || n < 8 )
		return w;
	double m[3] = { 0, 0, 0 };
	for( int i = 0; i < n; i++ ) for( int k = 0; k < 3; k++ ) m[k] += own3[i * 3 + k];
	for( int k = 0; k < 3; k++ ) m[k] /= n;
	double c[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
	for( int i = 0; i < n; i++ )
	{
		const double d[3] = { own3[i * 3] - m[0], own3[i * 3 + 1] - m[1], own3[i * 3 + 2] - m[2] };
		for( int a = 0; a < 3; a++ ) for( int b = 0; b < 3; b++ ) c[a][b] += d[a] * d[b];
	}
	auto power = [&]( double cc[3][3], double *v ) {
		for( int it = 0; it < 100; it++ )
		{
			double nx[3];
			for( int a = 0; a < 3; a++ ) nx[a] = cc[a][0] * v[0] + cc[a][1] * v[1] + cc[a][2] * v[2];
			const double len = sqrt( nx[0] * nx[0] + nx[1] * nx[1] + nx[2] * nx[2] );
			if( len < 1e-12 ) break;
			for( int a = 0; a < 3; a++ ) v[a] = nx[a] / len;
		}
		double lam = 0;
		for( int a = 0; a < 3; a++ ) lam += v[a] * ( cc[a][0] * v[0] + cc[a][1] * v[1] + cc[a][2] * v[2] );
		return lam;
	};
	double l[3] = { 0.57, 0.31, 0.76 };
	const double lam1 = power( c, l );
	double d2[3][3];
	for( int a = 0; a < 3; a++ ) for( int b = 0; b < 3; b++ ) d2[a][b] = c[a][b] - lam1 * l[a] * l[b];
	double wv[3] = { 0.2, 0.9, 0.4 };
	power( d2, wv );
	Vector L( (float)l[0], (float)l[1], (float)l[2] ), W( (float)wv[0], (float)wv[1], (float)wv[2] );
	L = Norm3( L );
	W = Ortho3( W, L );
	const Vector T = Cross3( L, W );
	// the muzzle end is the narrower one: the cross-section extent (w x t) of the first and last 15 % along l
	float lo = 1e9f, hi = -1e9f;
	for( int i = 0; i < n; i++ )
	{
		const Vector p( own3[i * 3], own3[i * 3 + 1], own3[i * 3 + 2] );
		const float s = Dot3( p, L );
		lo = fminf( lo, s ); hi = fmaxf( hi, s );
	}
	float loW[2] = { 1e9f, 1e9f }, hiW[2] = { -1e9f, -1e9f }, loT[2] = { 1e9f, 1e9f }, hiT[2] = { -1e9f, -1e9f };
	for( int i = 0; i < n; i++ )
	{
		const Vector p( own3[i * 3], own3[i * 3 + 1], own3[i * 3 + 2] );
		const float s = ( Dot3( p, L ) - lo ) / ( hi - lo + 1e-6f ), pw = Dot3( p, W ), pt = Dot3( p, T );
		const int e = s < 0.15f ? 0 : ( s > 0.85f ? 1 : -1 );
		if( e < 0 ) continue;
		loW[e] = fminf( loW[e], pw ); hiW[e] = fmaxf( hiW[e], pw ); loT[e] = fminf( loT[e], pt ); hiT[e] = fmaxf( hiT[e], pt );
	}
	const float areaStock = ( hiW[0] - loW[0] ) * ( hiT[0] - loT[0] ), areaTip = ( hiW[1] - loW[1] ) * ( hiT[1] - loT[1] );
	if( areaStock < areaTip )
	{
		L = L * -1.0f;
		W = W * -1.0f;	// l x w = t stays
	}
	w.l = L; w.w = W; w.t = Cross3( L, W );
	w.lMin = w.wMin = w.tMin = 1e9f;
	w.lMax = w.wMax = w.tMax = -1e9f;
	for( int i = 0; i < n; i++ )
	{
		const Vector p( own3[i * 3], own3[i * 3 + 1], own3[i * 3 + 2] );
		const float a = Dot3( p, w.l ), b = Dot3( p, w.w ), c2 = Dot3( p, w.t );
		w.lMin = fminf( w.lMin, a ); w.lMax = fmaxf( w.lMax, a );
		w.wMin = fminf( w.wMin, b ); w.wMax = fmaxf( w.wMax, b );
		w.tMin = fminf( w.tMin, c2 ); w.tMax = fmaxf( w.tMax, c2 );
	}
	w.valid = ( w.lMax - w.lMin ) > 1.0f;
	return w;
}

bool SlingRoot( const SlingAnchors &a, const matrix3x4 bones[], const WeaponAxes &w, const tf_back_weapon::SlingRow &row, float gapTarget, matrix3x4 &root )
{
	if( !a.valid || !w.valid )
		return false;
	const Vector Sw = bones[a.stock.bone].VectorTransform( a.stock.local );
	const Vector bl = a.blade.local + a.rightInBlade * row.bladeShift;
	const Vector Bw = bones[a.blade.bone].VectorTransform( bl );
	const Vector D = Norm3( Bw - Sw );
	const Vector N = Ortho3( bones[a.blade.bone].VectorRotate( a.normalInBlade ), D );
	const Vector W = Cross3( N, D );
	const float rr = row.rollDeg * kPi / 180.0f, cr = cosf( rr ), sr = sinf( rr );
	// the roll about D: N' = N cr + W sr, W' = W cr - N sr
	const Vector N2 = N * cr + W * sr, W2 = W * cr - N * sr;
	// own axes after the optional flip of the long axis (l and w change sign together: l x w = t holds)
	const float sg = row.flipLong ? -1.0f : 1.0f;
	const Vector l = w.l * sg, wd = w.w * sg, t = w.t;
	const float lStock = row.flipLong ? -w.lMax : w.lMin;
	const float wMid = sg * 0.5f * ( w.wMin + w.wMax );
	const float face = ( cr >= 0.0f ) ? w.tMin : w.tMax;
	// linear part A: rows are the images of the model axes ex, ey, ez
	auto img = [&]( const Vector &e ) { return D * Dot3( e, l ) + W2 * Dot3( e, wd ) + N2 * Dot3( e, t ); };
	const Vector rx = img( Vector( 1, 0, 0 )), ry = img( Vector( 0, 1, 0 )), rz = img( Vector( 0, 0, 1 ));
	// world( p = 0 ) = Sw + D*slide + N*gap - ( D*lStock + W2*wMid + N2*face )
	const Vector o = Sw + D * row.slide + N * gapTarget - ( D * lStock + W2 * wMid + N2 * face );
	root = matrix3x4( rx.x, rx.y, rx.z, ry.x, ry.y, ry.z, rz.x, rz.y, rz.z, o.x, o.y, o.z );
	return true;
}

float Relief( const WeaponAxes &w, const float *own3, int n, bool faceMin )
{
	if( !w.valid || !own3 || n <= 0 )
		return 0.0f;
	std::map<std::pair<int, int>, float> face;
	for( int i = 0; i < n; i++ )
	{
		const Vector p( own3[i * 3], own3[i * 3 + 1], own3[i * 3 + 2] );
		const std::pair<int, int> k( (int)floorf( Dot3( p, w.l ) / 0.5f + 0.5f ), (int)floorf( Dot3( p, w.w ) / 0.5f + 0.5f ));
		const float t = Dot3( p, w.t );
		auto it = face.find( k );
		if( it == face.end() || ( faceMin ? t < it->second : t > it->second ))
			face[k] = t;
	}
	if( face.empty() )
		return 0.0f;
	std::vector<float> h;
	h.reserve( face.size() );
	for( const auto &c : face ) h.push_back( faceMin ? c.second - w.tMin : w.tMax - c.second );
	std::sort( h.begin(), h.end() );
	return h[(int)( 0.9f * ( h.size() - 1 ) + 0.5f )];
}

struct PoseCtx
{
	const SlingAnchors *a;
	const matrix3x4 *bones;
	Frame f;
	std::vector<float> body;
	std::vector<int> bone;
	std::vector<Vector> bodyW;	// world positions
	Surface surf;
	float hip, shoulder, headTop, kneeZ, y0;
	SlingAnchors anchors;
	matrix3x4 boneCopy[MAXSTUDIOBONES];
};

PoseCtx *CreatePoseCtx( const studiohdr_t *body, const matrix3x4 bones[], const SlingAnchors &a )
{
	if( !body || !bones || !a.valid || body->numbones > MAXSTUDIOBONES )
		return nullptr;
	PoseCtx *c = new PoseCtx();
	c->anchors = a;
	c->a = &c->anchors;
	for( int i = 0; i < body->numbones; i++ ) c->boneCopy[i] = bones[i];
	c->bones = c->boneCopy;
	c->f = TorsoFrame( a, c->bones );
	c->body.resize( 40000 * 3 );
	c->bone.resize( 40000 );
	const int n = SkinFrame( body, c->bones, c->f, c->body.data(), 40000, 0, c->bone.data());
	c->body.resize( n * 3 );
	c->bone.resize( n );
	c->bodyW.resize( n );
	for( int i = 0; i < n; i++ )
		c->bodyW[i] = c->f.o + c->f.x * c->body[i * 3] + c->f.y * c->body[i * 3 + 1] + c->f.z * c->body[i * 3 + 2];
	BuildSurface( body, c->body.data(), n, 0, c->surf );
	c->hip = Dot3( c->bones[a.b.pelvis].GetOrigin() - c->f.o, c->f.z );
	c->shoulder = -1e9f;
	for( int k = 0; k < 2; k++ ) c->shoulder = fmaxf( c->shoulder, Dot3( c->bones[a.b.clavicle[k]].GetOrigin() - c->f.o, c->f.z ));
	c->headTop = -1e9f;
	for( int i = 0; i < n; i++ ) c->headTop = fmaxf( c->headTop, c->body[i * 3 + 2] );
	c->kneeZ = -1e9f;
	for( int k = 0; k < 2; k++ ) c->kneeZ = fmaxf( c->kneeZ, Dot3( c->bones[a.b.calf[k]].GetOrigin() - c->f.o, c->f.z ));
	c->y0 = 0.0f;
	int ny = 0;
	const int spines[3] = { a.b.spine1, a.b.spine2, a.b.spine3 };
	for( int k = 0; k < 3; k++ )
		if( spines[k] >= 0 ) { c->y0 += Dot3( c->bones[spines[k]].GetOrigin() - c->f.o, c->f.y ); ny++; }
	c->y0 /= ny;
	return c;
}

void DestroyPoseCtx( PoseCtx *ctx ) { delete ctx; }

namespace
{
// the deepest vertex of the masked body bones inside the gun's own box (own principal axes), 0 when none
float DeepestInside( const PoseCtx *c, const unsigned char *mask, const WeaponAxes &w, const matrix3x4 &rootInv )
{
	float best = 0.0f;
	for( size_t i = 0; i < c->bone.size(); i++ )
	{
		if( c->bone[i] < 0 || c->bone[i] >= MAXSTUDIOBONES || !mask[c->bone[i]] )
			continue;
		const Vector po = rootInv.VectorTransform( c->bodyW[i] );
		const float cl = Dot3( po, w.l ), cw = Dot3( po, w.w ), ct = Dot3( po, w.t );
		const float d = fminf( fminf( fminf( cl - w.lMin, w.lMax - cl ), fminf( cw - w.wMin, w.wMax - cw )), fminf( ct - w.tMin, w.tMax - ct ));
		if( d > best ) best = d;
	}
	return best;
}
}

Metrics MeasureSling( const PoseCtx *c, const WeaponAxes &w, const float *own3, int n, const tf_back_weapon::SlingRow &row, float gapTarget )
{
	Metrics m;
	memset( &m, 0, sizeof( m ));
	matrix3x4 root;
	if( !c || !w.valid || !own3 || n <= 0 || !SlingRoot( *c->a, c->bones, w, row, gapTarget, root ))
		return m;
	std::vector<float> g( n * 3 );
	const Vector axisMuz = root.VectorRotate( w.l * ( row.flipLong ? -1.0f : 1.0f ));	// toward the muzzle
	float zMin = 1e9f, zMax = -1e9f, xMin = 1e9f, xMax = -1e9f, projMin = 1e9f, projMax = -1e9f, stockR = 0, tipR = 0;
	for( int i = 0; i < n; i++ )
	{
		const Vector pw = root.VectorTransform( Vector( own3[i * 3], own3[i * 3 + 1], own3[i * 3 + 2] )) - c->f.o;
		const float x = Dot3( pw, c->f.x ), y = Dot3( pw, c->f.y ), z = Dot3( pw, c->f.z );
		g[i * 3] = x; g[i * 3 + 1] = y; g[i * 3 + 2] = z;
		zMin = fminf( zMin, z ); zMax = fmaxf( zMax, z ); xMin = fminf( xMin, x ); xMax = fmaxf( xMax, x );
		const float pr = Dot3( pw, axisMuz );
		if( pr < projMin ) { projMin = pr; stockR = -( y - c->y0 ); }
		if( pr > projMax ) { projMax = pr; tipR = -( y - c->y0 ); }
	}
	const SurfaceFit all = MeasureSurface( c->surf, g.data(), n, c->hip, c->shoulder + 2.0f );
	const SurfaceFit st = MeasureSurface( c->surf, g.data(), n, c->hip - 8.0f, c->hip + 4.0f );
	const SurfaceFit bl = MeasureSurface( c->surf, g.data(), n, c->shoulder - 10.0f, c->shoulder + 2.0f );
	m.valid = all.valid;
	m.gapMin = all.gapMin; m.gapMed = all.gapMed; m.gapP90 = all.gapP90; m.gapMax = all.gapMax; m.contact = all.contact;
	m.stockGapMin = st.valid ? st.gapMin : 99.0f;
	m.bladeGapMin = bl.valid ? bl.gapMin : 99.0f;
	m.depth = xMax - xMin;
	m.leanDeg = acosf( fminf( 1.0f, fabsf( Dot3( Norm3( axisMuz ), c->f.z )))) * 180.0f / kPi;
	m.tipR = tipR; m.stockR = stockR;
	m.topHead = zMax - c->headTop;
	m.bottomKnee = zMin - c->kneeZ;
	const matrix3x4 inv = root.Invert();
	m.headClip = -DeepestInside( c, c->a->b.headMask, w, inv );
	m.armClip = DeepestInside( c, c->a->b.arm, w, inv );
	m.legClip = DeepestInside( c, c->a->b.leg, w, inv );
	m.relief = Relief( w, own3, n, cosf( row.rollDeg * kPi / 180.0f ) >= 0.0f );
	return m;
}

tf_back_weapon::SlingRow SolveSling( int weaponId, const PoseCtx *c, const WeaponAxes &w, const float *own3, int n, const SolveParams &p, Metrics *out )
{
	tf_back_weapon::SlingRow best = { weaponId, 0.0f, 0.0f, false, 0.0f };
	Metrics bm;
	memset( &bm, 0, sizeof( bm ));
	auto score = [&]( const Metrics &m ) {
		if( !m.valid )
			return 1e9f;
		float s = m.gapP90 + 0.5f * m.gapMed;
		s += 20.0f * fmaxf( 0.0f, -m.gapMin );
		s += 50.0f * fmaxf( 0.0f, m.topHead - p.headMargin ) + 50.0f * fmaxf( 0.0f, p.kneeMargin - m.bottomKnee );
		s += 50.0f * fmaxf( 0.0f, -0.5f - m.headClip ) + 50.0f * fmaxf( 0.0f, m.armClip - 0.5f );
		s += 5.0f * fmaxf( 0.0f, m.legClip - 0.5f );
		s += 0.5f * ( fmaxf( 0.0f, 8.0f - m.leanDeg ) + fmaxf( 0.0f, m.leanDeg - 25.0f ));
		s += 2.0f * ( fmaxf( 0.0f, 4.0f - m.tipR ) + fmaxf( 0.0f, m.tipR - 13.0f ) + fmaxf( 0.0f, -2.0f - m.stockR ) + fmaxf( 0.0f, m.stockR - 3.0f ));
		return s;
	};
	float bestScore = 1e9f;
	auto tryRow = [&]( const tf_back_weapon::SlingRow &r ) {
		const Metrics m = MeasureSling( c, w, own3, n, r, p.gapTarget );
		const float s = score( m );
		if( s < bestScore ) { bestScore = s; best = r; bm = m; }
	};
	// stage 1: flip x face x slide
	for( int fl = 0; fl < 2; fl++ )
		for( int face = 0; face < 2; face++ )
			for( int sl = -10; sl <= 25; sl++ )
			{
				tf_back_weapon::SlingRow r = { weaponId, 0.0f, (float)sl, fl != 0, face ? 180.0f : 0.0f };
				tryRow( r );
			}
	// stage 2: coordinate descent on roll, blade shift, slide (3 passes)
	for( int pass = 0; pass < 3; pass++ )
	{
		const tf_back_weapon::SlingRow base = best;
		for( int d = -30; d <= 30; d += 5 ) { tf_back_weapon::SlingRow r = best; r.rollDeg = base.rollDeg + d; tryRow( r ); }
		for( int k = 0; k <= 12; k++ ) { tf_back_weapon::SlingRow r = best; r.bladeShift = -0.5f * k; tryRow( r ); }
		for( int k = -40; k <= 40; k++ ) { tf_back_weapon::SlingRow r = best; r.slide = base.slide + 0.5f * k; if( r.slide < -30.0f || r.slide > 30.0f ) continue; tryRow( r ); }
	}
	if( out ) *out = bm;
	return best;
}
}
