/*
tf_viewmodel_style_selftest.cpp - tf_viewmodel_style_selftest console command and the tf_dev_viewmodel_* cvars (Tactical Force P15bu.1)
Compiled only when TF_DEV_TESTS is defined (never in release builds). Prints PASS or FAIL per case and a summary line.
Exercises tf_viewmodel_style.h: the key-value block parser, the projection and origin arithmetic (GoldSrc unchanged, model profile), the header read, the
installed v_ models (which carry the block, and that none comes inside its near plane), the bone-weighted skinning and the test-build overrides.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifdef TF_DEV_TESTS

#include "hud.h"
#include "utils.h"
#include "client_weapon_layer_impl.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_weapon_anim.h"
#include "tf_back_fit.h"
#include "tf_viewmodel_style.h"
#include "gl_studio.h"
#include "mathlib.h"
#include <math.h>
#include <string.h>

using namespace tf_viewmodel_style;

namespace
{
int g_passed, g_failed;

void Check( bool ok, const char *name )
{
	if( ok ) { g_passed++; gEngfuncs.Con_Printf( "PASS %s\n", name ); }
	else { g_failed++; gEngfuncs.Con_Printf( "FAIL %s\n", name ); }
}

bool Near( float a, float b, float eps ) { return fabsf( a - b ) <= eps; }

const double kDeg = 3.14159265358979323846 / 180.0;

// the world view for a player's 4:3 horizontal fov and a window (what the engine hands the renderer)
void World( float fov43, int w, int h, float &fovX, float &fovY )
{
	const double y = 2.0 * atan( tan( fov43 * kDeg * 0.5 ) * 0.75 );
	fovY = (float)( y / kDeg );
	fovX = (float)( 2.0 * atan( tan( y * 0.5 ) * (double)w / (double)h ) / kDeg );
}

// the mdlkeyvalue text pxstudiomdl writes for the convention block
const char *kPxText = "mdlkeyvalue\n{\n\"viewmodel\"\n{\n\"game\"\t\"cstrike_source\"\n\"fov\"\t\"74\"\n\"znear\"\t\"1\"\n}\n}\n";

ParseResult Parse( const char *text, Profile &p ) { return ParseKeyValues( text, text ? (int)strlen( text ) : 0, p ); }

void TestParseKeyValues( void )
{
	Profile p;
	Check( Parse( kPxText, p ) == ParseResult::Ok && p.fromModel && Near( p.fov, 74.0f, 1e-4f ) && Near( p.zNear, 1.0f, 1e-4f ), "P15bu.1 parse: the exact pxstudiomdl text of the convention block -> Ok, fov 74, znear 1" );
	p = Profile();
	Check( Parse( "mdlkeyvalue\n{\nviewmodel\n{\nfov 74\n}\n}\n", p ) == ParseResult::Ok && Near( p.zNear, kDefaultZNear, 1e-4f ), "P15bu.1 parse: no znear -> the default 1 (bare tokens too)" );
	p = Profile();
	Check( Parse( "mdlkeyvalue { ViewModel { FOV \"54\" ZNear \"0.5\" } }", p ) == ParseResult::Ok && Near( p.fov, 54.0f, 1e-4f ) && Near( p.zNear, 0.5f, 1e-4f ), "P15bu.1 parse: upper-case names are accepted, znear 0.5" );
	p = Profile();
	Check( Parse( "viewmodel { fov 60 }", p ) == ParseResult::Ok && Near( p.fov, 60.0f, 1e-4f ), "P15bu.1 parse: a bare block without the mdlkeyvalue wrapper" );
	p = Profile();
	Check( Parse( "// a comment { with braces\nviewmodel { // note\n fov 74 // more\n }\n", p ) == ParseResult::Ok && Near( p.fov, 74.0f, 1e-4f ), "P15bu.1 parse: // comments are skipped" );
	p = Profile();
	Check( Parse( "mdlkeyvalue { other { fov 10 } viewmodel { nested { fov 20 } fov 74 game x } }", p ) == ParseResult::Ok && Near( p.fov, 74.0f, 1e-4f ), "P15bu.1 parse: another block before it and a nested unknown block inside it are skipped" );
	p = Profile();
	Check( Parse( "viewmodel { fov 74 } viewmodel { fov 54 }", p ) == ParseResult::Ok && Near( p.fov, 74.0f, 1e-4f ), "P15bu.1 parse: the first viewmodel block wins" );
	p = Profile();
	Check( Parse( "viewmodel { fov 74 extra \"x\" }", p ) == ParseResult::Ok, "P15bu.1 parse: an unknown key is ignored" );

	const char *noBlock[] = { "", "mdlkeyvalue\n{\n}\n", "other { fov 74 }", "fov 74" };
	bool all = true;
	for( const char *t : noBlock ) { p = Profile(); all = all && Parse( t, p ) == ParseResult::NoBlock && !p.fromModel; }
	Check( all && ParseKeyValues( nullptr, 0, p ) == ParseResult::NoBlock && ParseKeyValues( "viewmodel { fov 74 }", 0, p ) == ParseResult::NoBlock, "P15bu.1 parse: null, size 0, empty, no viewmodel block -> NoBlock" );

	const char *badFov[] = { "viewmodel { znear 1 }", "viewmodel { fov abc }", "viewmodel { fov 10 }", "viewmodel { fov 200 }", "viewmodel { fov \"\" }", "viewmodel { fov 74x }" };
	all = true;
	for( const char *t : badFov ) { p = Profile(); all = all && Parse( t, p ) == ParseResult::BadFov && !p.fromModel; }
	Check( all, "P15bu.1 parse: fov missing, abc, 10, 200, empty, 74x -> BadFov" );
	const char *badZNear[] = { "viewmodel { fov 74 znear 0 }", "viewmodel { fov 74 znear 20 }", "viewmodel { fov 74 znear abc }" };
	all = true;
	for( const char *t : badZNear ) { p = Profile(); all = all && Parse( t, p ) == ParseResult::BadZNear && !p.fromModel; }
	Check( all, "P15bu.1 parse: znear 0, 20, abc -> BadZNear" );
	const char *malformed[] = { "viewmodel { fov 74", "viewmodel { fov 74 } }", "viewmodel { fov \"74 }", "} viewmodel { fov 74 }" };
	all = true;
	for( const char *t : malformed ) { p = Profile(); all = all && Parse( t, p ) == ParseResult::Malformed && !p.fromModel; }
	Check( all, "P15bu.1 parse: a missing brace, an extra brace, an open quote, a leading brace -> Malformed" );

	p = Profile();
	Check( Parse( "viewmodel { fov 20 znear 0.25 }", p ) == ParseResult::Ok && Parse( "viewmodel { fov 170 znear 8 }", p ) == ParseResult::Ok, "P15bu.1 parse: the range limits fov 20 / 170 and znear 0.25 / 8 are accepted" );

	bool names = true;
	for( ParseResult r : { ParseResult::NoBlock, ParseResult::Ok, ParseResult::BadFov, ParseResult::BadZNear, ParseResult::Malformed } )
		names = names && ParseResultName( r )[0] != '\0';
	Check( names && strcmp( ParseResultName( ParseResult::Ok ), "ok" ) == 0 && ParseResultName( ParseResult::BadFov ) != ParseResultName( ParseResult::BadZNear ), "P15bu.1 parse: every result has its own name" );
}

struct Legacy { float fovX, fovY, zNear; bool custom; };

// the code of ComputeCustomFov before P15bu.1, copied
Legacy LegacyCompute( float cvarFov, float cvarZNear, float viewFovX, int w, int h )
{
	if( cvarFov < 50 ) cvarFov = 50; else if( cvarFov > 120 ) cvarFov = 120;
	if( cvarZNear <= 0.0f ) cvarZNear = 4.0f;
	const float flFOVOffset = 90.0f - viewFovX;
	float fov_x = cvarFov - flFOVOffset;
	Legacy r;
	r.fovY = V_CalcFov( fov_x, (float)w, (float)h );
	r.fovX = fov_x;
	r.zNear = cvarZNear;
	r.custom = fov_x != viewFovX;
	return r;
}

void TestProjectionGoldSrcUnchanged( void )
{
	struct Case { float cvar, znear; float view43; int w, h; const char *name; };
	const Case cases[] = {
		{ 90, 4, 90, 1600, 900, "1600x900, cvar 90" },
		{ 80, 4, 90, 1600, 900, "cvar 80" },
		{ 40, 4, 90, 1600, 900, "cvar 40 (clamped to 50)" },
		{ 130, 4, 90, 1600, 900, "cvar 130 (clamped to 120)" },
		{ 90, 4, 40, 1600, 900, "a zoomed view" },
		{ 90, 4, 90, 1024, 768, "1024x768" },
		{ 90, 2, 90, 1600, 900, "znear 2" },
		{ 90, 0, 90, 1600, 900, "znear 0 (the legacy 4)" },
	};
	Profile gold;
	for( const Case &c : cases )
	{
		float vx, vy;
		World( c.view43, c.w, c.h, vx, vy );
		const Legacy l = LegacyCompute( c.cvar, c.znear, vx, c.w, c.h );
		const Projection pr = Compute( gold, c.cvar, c.znear, vx, vy, c.w, c.h );
		char name[160];
		snprintf( name, sizeof( name ), "P15bu.1 GoldSrc profile equals the legacy formula: %s", c.name );
		Check( pr.fovX == l.fovX && pr.fovY == l.fovY && pr.zNear == l.zNear && pr.custom == l.custom, name );
	}
	float vx, vy;
	World( 90, 1600, 900, vx, vy );
	const Projection p0 = Compute( gold, 90, 4, vx, vy, 1600, 900 );
	Check( !p0.custom && Near( p0.fovX, 106.26f, 0.01f ), "P15bu.1 GoldSrc profile: 1600x900 at cvar 90 is the world projection (custom false, fovX 106.26)" );
	Check( OriginUp( gold, 120 ) == -1.0f && OriginUp( gold, 110 ) == 0.0f && OriginUp( gold, 100 ) == 1.0f && OriginUp( gold, 90 ) == 0.0f && OriginUp( gold, 80 ) == -0.5f, "P15bu.1 GoldSrc origin: -1, then 0 / +1 / 0 / -0.5 at viewsize 110 / 100 / 90 / 80 (120: -1)" );
}

void TestProjectionModelProfile( void )
{
	Profile p;
	p.fromModel = true; p.fov = 74.0f; p.zNear = 1.0f;
	float vx, vy;
	World( 90, 1600, 900, vx, vy );
	Projection pr = Compute( p, 90, 4, vx, vy, 1600, 900 );
	Check( pr.custom && Near( pr.fovX, 90.27f, 0.05f ) && Near( pr.fovY, 58.95f, 0.05f ) && pr.zNear == 1.0f, "P15bu.1 model profile: fov 74 at 1600x900 -> 90.27 x 58.95, near 1, custom" );
	World( 90, 1024, 768, vx, vy );
	pr = Compute( p, 90, 4, vx, vy, 1024, 768 );
	Check( Near( pr.fovX, 74.0f, 0.05f ), "P15bu.1 model profile: fov 74 at 1024x768 -> 74.0 (the 4:3 value)" );
	float vx2, vy2;
	World( 90, 1920, 1080, vx2, vy2 );
	const Projection a = Compute( p, 90, 4, vx2, vy2, 1920, 1080 );
	World( 90, 1600, 900, vx, vy );
	const Projection b = Compute( p, 90, 4, vx, vy, 1600, 900 );
	Check( Near( a.fovX, b.fovX, 0.01f ) && Near( a.fovY, b.fovY, 0.01f ), "P15bu.1 model profile: 1920x1080 equals 1600x900" );
	World( 40, 1600, 900, vx, vy );
	pr = Compute( p, 90, 4, vx, vy, 1600, 900 );
	const double vm = 2.0 * atan( tan( pr.fovY * kDeg * 0.5 ) * ( 4.0 / 3.0 )) / kDeg;	// back to 4:3 horizontal
	Check( Near( (float)vm, 24.0f, 0.05f ), "P15bu.1 model profile: a zoom to a 4:3 fov of 40 shifts it by 50 -> 24" );
	Profile p54 = p; p54.fov = 54.0f;
	World( 90, 1600, 900, vx, vy );
	pr = Compute( p54, 90, 4, vx, vy, 1600, 900 );
	Check( Near( (float)( 2.0 * atan( tan( pr.fovY * kDeg * 0.5 ) * ( 4.0 / 3.0 )) / kDeg ), 54.0f, 0.05f ), "P15bu.1 model profile: fov 54 -> a 4:3 fov of 54" );
	pr = Compute( p, 100, 4, vx, vy, 1600, 900 );
	Check( Near( (float)( 2.0 * atan( tan( pr.fovY * kDeg * 0.5 ) * ( 4.0 / 3.0 )) / kDeg ), 84.0f, 0.05f ), "P15bu.1 model profile: cl_viewmodel_fov 100 shifts it by +10" );
	pr = Compute( p, 40, 4, vx, vy, 1600, 900 );
	Check( Near( (float)( 2.0 * atan( tan( pr.fovY * kDeg * 0.5 ) * ( 4.0 / 3.0 )) / kDeg ), 34.0f, 0.05f ), "P15bu.1 model profile: cl_viewmodel_fov 40 is bounded to 50 like the GoldSrc one (-40)" );
	Profile wide = p; wide.fov = 170.0f;
	World( 120, 1600, 900, vx, vy );
	pr = Compute( wide, 120, 4, vx, vy, 1600, 900 );
	Profile tiny = p; tiny.fov = 20.0f;
	World( 10, 1600, 900, vx, vy );
	const Projection lo = Compute( tiny, 50, 4, vx, vy, 1600, 900 );
	const double hi43 = 2.0 * atan( tan( pr.fovY * kDeg * 0.5 ) * ( 4.0 / 3.0 )) / kDeg;
	Check( Near( (float)hi43, 170.0f, 0.05f ) && Near( (float)( 2.0 * atan( tan( lo.fovY * kDeg * 0.5 ) * ( 4.0 / 3.0 )) / kDeg ), 1.0f, 0.05f ), "P15bu.1 model profile: the model fov is clamped to 1 and 170" );
	World( 90, 1600, 900, vx, vy );
	pr = Compute( p, 90, 4, vx, vy, 1600, 900 );
	const double worldRatio = tan( vx * kDeg * 0.5 ) / tan( vy * kDeg * 0.5 ), vmRatio = tan( pr.fovX * kDeg * 0.5 ) / tan( pr.fovY * kDeg * 0.5 );
	Check( fabs( worldRatio - vmRatio ) < 1e-3, "P15bu.1 model profile: the fovX / fovY ratio is the window's, like the world's" );
	Profile z = p; z.zNear = 2.5f;
	Check( Compute( z, 90, 4, vx, vy, 1600, 900 ).zNear == 2.5f, "P15bu.1 model profile: the near plane is the block's, not cl_viewmodel_znear" );
	Check( OriginUp( p, 110 ) == 0.0f && OriginUp( p, 100 ) == 0.0f && OriginUp( p, 90 ) == 0.0f && OriginUp( p, 80 ) == 0.0f && OriginUp( p, 120 ) == 0.0f, "P15bu.1 model origin: no drop and no viewsize fudge at any viewsize" );
}

void TestReadProfileFromHeader( void )
{
	static byte buf[1024];
	auto build = [&]( int hdr2Index, int kvIndex, int kvSize, int length, const char *text ) {
		memset( buf, 0, sizeof( buf ));
		studiohdr_t *h = (studiohdr_t *)buf;
		h->length = length;
		h->studiohdr2index = hdr2Index;
		if( hdr2Index > 0 && hdr2Index + (int)sizeof( studiohdr2_t ) <= (int)sizeof( buf ))
		{
			studiohdr2_t *h2 = (studiohdr2_t *)( buf + hdr2Index );
			h2->keyvalueindex = kvIndex;
			h2->keyvaluesize = kvSize;
		}
		if( text && kvIndex > 0 && kvIndex + (int)strlen( text ) < (int)sizeof( buf )) memcpy( buf + kvIndex, text, strlen( text ) + 1 );
	};
	const int n = (int)strlen( kPxText ) + 1;
	Profile p;
	build( 400, 600, n, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::Ok && Near( p.fov, 74.0f, 1e-4f ) && p.fromModel, "P15bu.1 header: a studiohdr2 with the block -> Ok, fov 74" );
	p = Profile();
	build( 0, 600, n, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock, "P15bu.1 header: studiohdr2index 0 (a studiomdl.exe model) -> NoBlock" );
	build( 400, 0, n, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock, "P15bu.1 header: key-value index 0 -> NoBlock" );
	build( 400, 600, 0, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock, "P15bu.1 header: key-value size 0 (an empty section) -> NoBlock" );
	build( 400, 900, n, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock, "P15bu.1 header: key-value index past the header length -> NoBlock, no crash" );
	build( 400, 600, 400, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock, "P15bu.1 header: key-value size running past the header length -> NoBlock" );
	build( 790, 600, n, 800, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock, "P15bu.1 header: studiohdr2 too close to the end for its own size -> NoBlock" );
	build( 400, 600, n, 0, kPxText );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::NoBlock && ParseFromHeader( nullptr, p ) == ParseResult::NoBlock, "P15bu.1 header: a zero length or a null header -> NoBlock" );
	build( 400, 600, 20, 800, "viewmodel { fov 5 }" );
	Check( ParseFromHeader( (studiohdr_t *)buf, p ) == ParseResult::BadFov && !p.fromModel, "P15bu.1 header: a bad value reaches the caller as BadFov" );
}

// ------------------------------------------------------------------------------------------------------------------------------------
// installed models
// ------------------------------------------------------------------------------------------------------------------------------------
struct Loaded { model_t *mod; const studiohdr_t *hdr; };

Loaded LoadViewModel( const char *code )
{
	char path[160];
	snprintf( path, sizeof( path ), "models/weapons/%s/v_%s.mdl", code, code );
	Loaded l = { nullptr, nullptr };
	int idx = 0;
	l.mod = gEngfuncs.CL_LoadModel( path, &idx );
	l.hdr = idx > 0 ? TF_ClientStudioHeader( idx ) : nullptr;
	if( !l.hdr ) l.mod = nullptr;
	return l;
}

const float kTiltMargin = 6.0f;	// degrees added to every frustum side for the target_view tilt
const float kMinMarginU = 0.5f;	// a vertex must stay this far beyond the near plane

// the nearest on-screen depth of a v_ model over `frames` of the sequences, in the profile's projection at 1600x900 and player fov 90 (the vertex x is the depth: the view looks along +x)
// returns false when nothing could be measured
bool NearestDepth( const Loaded &m, const Profile &prof, const int *seqs, int nSeq, int frameStep, float &nearest, int &where )
{
	static matrix3x4 bones[MAXSTUDIOBONES];
	static float pts[60000 * 3];
	float vx, vy;
	World( 90, 1600, 900, vx, vy );
	const Projection pr = Compute( prof, 90, 4, vx, vy, 1600, 900 );
	const double tx = tan(( pr.fovX * 0.5 + kTiltMargin ) * kDeg ), ty = tan(( pr.fovY * 0.5 + kTiltMargin ) * kDeg );
	const float up = OriginUp( prof, 100 );
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );
	nearest = 1e30f;
	where = -1;
	bool any = false;
	for( int s = 0; s < nSeq; s++ )
	{
		const int seq = seqs[s];
		if( seq < 0 || seq >= m.hdr->numseq ) continue;
		const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)m.hdr + m.hdr->seqindex ) + seq;
		const int nf = sd->numframes > 1 ? sd->numframes : 1;
		for( int fr = 0; fr < nf; fr += frameStep )
		{
			const float cycle = nf > 1 ? (float)fr / (float)( nf - 1 ) : 0.0f;
			if( !g_StudioRenderer.StudioPoseSequence( m.mod, bones, seq, cycle )) continue;
			const int n = tf_back_fit::SkinFrame( m.hdr, bones, f, pts, 60000, -1, nullptr, m.mod->poseToBone );
			any = any || n > 0;
			for( int i = 0; i < n; i++ )
			{
				const float x = pts[i * 3], y = pts[i * 3 + 1], z = pts[i * 3 + 2] + up;
				if( x <= 0.0f || fabs( y ) > x * tx || fabs( z ) > x * ty ) continue;	// behind the eye or outside the widened frustum
				if( x < nearest ) { nearest = x; where = seq * 1000 + fr; }
			}
		}
	}
	return any;
}

void TestInstalledViewModelProfiles( void )
{
	// the installed v_ models that carry a viewmodel block: the CS:S conversions (galil, glock-18, five-seven, aug-a3, beretta-m9, serbu-shorty, p228, m4a1: fov 74, znear 1)
	// and the AWP the designer scaled down (P15dd.3: goldsrc_scaled, fov 90, znear 0.5); a new model with a block adds its row
	static const struct { const char *code; float fov; float znear; } pinned[] = { { "galil", 74.0f, 1.0f }, { "glock-18", 74.0f, 1.0f }, { "five-seven", 74.0f, 1.0f }, { "aug-a3", 74.0f, 1.0f }, { "beretta-m9", 74.0f, 1.0f }, { "serbu-shorty", 74.0f, 1.0f }, { "p228", 74.0f, 1.0f }, { "m4a1", 74.0f, 1.0f }, { "awp", 90.0f, 0.5f }, { "sg-552", 74.0f, 1.0f }, { "ar-10", 74.0f, 1.0f }, { "dragunov", 74.0f, 1.0f } };
	for( int i = 0; i < tf_weapon_registry::Count(); i++ )
	{
		const tf_weapon_registry::WeaponEntry &e = tf_weapon_registry::At( i );
		const Loaded m = LoadViewModel( e.code );
		if( !m.hdr )
		{
			gEngfuncs.Con_Printf( "SKIP P15bu.1 profiles: %s v_ model not installed\n", e.code );
			continue;
		}
		Profile p;
		const ParseResult r = ParseFromHeader( m.hdr, p );
		int pin = -1;
		for( int k = 0; k < (int)( sizeof( pinned ) / sizeof( pinned[0] )); k++ )
			if( !Q_stricmp( pinned[k].code, e.code )) pin = k;
		char name[200];
		if( pin >= 0 )
		{
			snprintf( name, sizeof( name ), "P15bu.1 profiles: v_%s.mdl carries the viewmodel block fov %.0f znear %.0f (if this fails: rebuild build_%s with the P15bu.1 $keyvalues; %s)", e.code, pinned[pin].fov, pinned[pin].znear, e.code, ParseResultName( r ));
			Check( r == ParseResult::Ok && Near( p.fov, pinned[pin].fov, 1e-3f ) && Near( p.zNear, pinned[pin].znear, 1e-3f ), name );
		}
		else
		{
			snprintf( name, sizeof( name ), "P15bu.1 profiles: v_%s.mdl carries no viewmodel block (it is drawn the GoldSrc way; %s)", e.code, ParseResultName( r ));
			Check( r == ParseResult::NoBlock, name );
		}

		// the sequences of the named set (a gun) or of the 14-animation shotgun set (P15ca.9: all 14), else sequence 0 only
		int seqs[tf_weapon_anim::kRoleCount + tf_weapon_anim::kShotgunRoleCount];
		int nSeq = 0;
		if( e.namedAnims )
		{
			const tf_weapon_anim::AnimSet set = tf_weapon_anim::Resolve( m.hdr );
			for( int k = 0; k < tf_weapon_anim::kRoleCount; k++ ) if( set.seq[k] >= 0 ) seqs[nSeq++] = set.seq[k];
		}
		else if( e.shotgunAnims )
		{
			const tf_weapon_anim::AnimSet set = tf_weapon_anim::Resolve( m.hdr );
			for( int k = 0; k < tf_weapon_anim::kRoleCount; k++ ) if( set.seq[k] >= 0 ) seqs[nSeq++] = set.seq[k];
			const tf_weapon_anim::ShotgunAnimSet sg = tf_weapon_anim::ResolveShotgun( m.hdr );
			for( int k = 0; k < tf_weapon_anim::kShotgunRoleCount; k++ ) if( sg.seq[k] >= 0 ) seqs[nSeq++] = sg.seq[k];
		}
		else seqs[nSeq++] = 0;

		if( m.hdr->flags & STUDIO_HAS_BONEWEIGHTS && !m.mod->poseToBone )
		{
			gEngfuncs.Con_Printf( "SKIP P15bu.1 near clip %s: bone-weighted model without its poseToBone (run it in a map)\n", e.code );
			continue;
		}
		float nearest;
		int where;
		if( p.fromModel )
		{
			if( !NearestDepth( m, p, seqs, nSeq, 1, nearest, where ))
			{
				gEngfuncs.Con_Printf( "SKIP P15bu.1 near clip %s: no frame could be posed\n", e.code );
				continue;
			}
			snprintf( name, sizeof( name ), "P15bu.1 near clip: no vertex of %s comes nearer than znear %.2f + %.1f in any frame of its set (nearest %.2f at sequence %d frame %d)", e.code, p.zNear, kMinMarginU, nearest, where / 1000, where % 1000 );
			Check( nearest >= p.zNear + kMinMarginU, name );
		}
		else
		{
			if( NearestDepth( m, p, seqs, nSeq, 4, nearest, where ))
				gEngfuncs.Con_Printf( "INFO P15bu.1 GoldSrc %s: nearest on-screen depth %.2f u (znear 4) at sequence %d frame %d\n", e.code, nearest, where / 1000, where % 1000 );
			if( pin >= 0 )
			{
				// the block is not in the installed model yet (it needs the rebuild): the same measure under the profile the block will give, so the projection and the pose are checked now
				Profile preview;
				preview.fromModel = true; preview.fov = pinned[pin].fov; preview.zNear = pinned[pin].znear;
				if( NearestDepth( m, preview, seqs, nSeq, 1, nearest, where ))
				{
					snprintf( name, sizeof( name ), "P15bu.1 near clip PREVIEW (no block installed): no vertex of %s comes nearer than znear %.2f + %.1f under fov %.0f in any frame of its set (nearest %.2f at sequence %d frame %d)", e.code, preview.zNear, kMinMarginU, preview.fov, nearest, where / 1000, where % 1000 );
					Check( nearest >= preview.zNear + kMinMarginU, name );
				}
			}
		}
	}
}

void TestSkinFrameBoneWeights( void )
{
	static matrix3x4 bones[MAXSTUDIOBONES];
	static float withP[60000 * 3], without[60000 * 3];
	tf_back_fit::Frame f;
	f.o = Vector( 0, 0, 0 ); f.x = Vector( 1, 0, 0 ); f.y = Vector( 0, 1, 0 ); f.z = Vector( 0, 0, 1 );

	const Loaded g = LoadViewModel( "galil" );
	if( !g.hdr || !( g.hdr->flags & STUDIO_HAS_BONEWEIGHTS ) || !g.mod->poseToBone )
		gEngfuncs.Con_Printf( "SKIP P15bu.1 skin bone weights: the Galil v_ model is not installed, not bone-weighted or has no poseToBone\n" );
	else if( g.hdr->numattachments <= 0 || !g_StudioRenderer.StudioPoseSequence( g.mod, bones, 0, 0.0f ))
		gEngfuncs.Con_Printf( "SKIP P15bu.1 skin bone weights: the Galil cannot be posed\n" );
	else
	{
		const tf_weapon_anim::AnimSet set = tf_weapon_anim::Resolve( g.hdr );
		const int idle = tf_weapon_anim::Pick( set, tf_weapon_anim::Role::Idle );
		g_StudioRenderer.StudioPoseSequence( g.mod, bones, idle >= 0 ? idle : 0, 0.0f );
		const int nw = tf_back_fit::SkinFrame( g.hdr, bones, f, withP, 60000, -1, nullptr, g.mod->poseToBone );
		const int no = tf_back_fit::SkinFrame( g.hdr, bones, f, without, 60000 );
		const mstudioattachment_t *att = (const mstudioattachment_t *)( (const byte *)g.hdr + g.hdr->attachmentindex );
		const Vector muzzle = bones[att[0].bone].VectorTransform( Vector( att[0].org ));
		auto tipDist = [&]( const float *pts, int n ) {
			int best = 0;
			for( int i = 1; i < n; i++ ) if( pts[i * 3] > pts[best * 3] ) best = i;
			return ( Vector( pts[best * 3], pts[best * 3 + 1], pts[best * 3 + 2] ) - muzzle ).Length();
		};
		const float dWith = nw > 0 ? tipDist( withP, nw ) : 1e9f, dWithout = no > 0 ? tipDist( without, no ) : 1e9f;
		gEngfuncs.Con_Printf( "INFO P15bu.1 skin: Galil idle frame 0, forward-most vertex to attachment 0 (muzzle): %.2f u with poseToBone, %.2f u without\n", dWith, dWithout );
		Check( nw > 0 && nw == no && dWith <= 3.0f, "P15bu.1 skin: the bone-weighted Galil skinned with poseToBone has its forward-most vertex within 3 u of the muzzle" );
	}

	const Loaded ak = LoadViewModel( "ak-47" );
	if( !ak.hdr || !g_StudioRenderer.StudioPoseSequence( ak.mod, bones, 0, 0.0f ))
		gEngfuncs.Con_Printf( "SKIP P15bu.1 skin: the AK-47 v_ model is not installed\n" );
	else
	{
		const int n1 = tf_back_fit::SkinFrame( ak.hdr, bones, f, withP, 60000, -1, nullptr, ak.mod->poseToBone );
		const int n2 = tf_back_fit::SkinFrame( ak.hdr, bones, f, without, 60000 );
		Check( n1 == n2 && n1 > 0 && memcmp( withP, without, sizeof( float ) * 3 * n1 ) == 0, "P15bu.1 skin: a model without bone weights gives identical points with and without poseToBone" );
	}
}

void TestDevOverrides( void )
{
	const float oldFov = gEngfuncs.pfnGetCvarFloat( "tf_dev_viewmodel_fov" ), oldGold = gEngfuncs.pfnGetCvarFloat( "tf_dev_viewmodel_goldsrc" );
	gEngfuncs.Cvar_SetValue( "tf_dev_viewmodel_fov", 0 );
	gEngfuncs.Cvar_SetValue( "tf_dev_viewmodel_goldsrc", 0 );
	const Loaded ak = LoadViewModel( "ak-47" );
	if( ak.mod )
		Check( !g_StudioRenderer.ViewModelProfile( ak.mod ).fromModel, "P15bu.1 dev: without an override a block-less model is GoldSrc" );
	else
		gEngfuncs.Con_Printf( "SKIP P15bu.1 dev: the AK-47 v_ model is not installed\n" );
	gEngfuncs.Cvar_SetValue( "tf_dev_viewmodel_fov", 74 );
	{
		const Profile &p = g_StudioRenderer.ViewModelProfile( ak.mod );
		Check( p.fromModel && Near( p.fov, 74.0f, 1e-4f ) && Near( p.zNear, 1.0f, 1e-4f ), "P15bu.1 dev: tf_dev_viewmodel_fov 74 turns a block-less model into fov 74, znear 1" );
	}
	gEngfuncs.Cvar_SetValue( "tf_dev_viewmodel_goldsrc", 1 );
	Check( !g_StudioRenderer.ViewModelProfile( ak.mod ).fromModel, "P15bu.1 dev: tf_dev_viewmodel_goldsrc 1 forces GoldSrc (wins over the fov override)" );
	gEngfuncs.Cvar_SetValue( "tf_dev_viewmodel_fov", oldFov );
	gEngfuncs.Cvar_SetValue( "tf_dev_viewmodel_goldsrc", oldGold );
	Check( gEngfuncs.pfnGetCvarFloat( "tf_dev_viewmodel_fov" ) == oldFov && gEngfuncs.pfnGetCvarFloat( "tf_dev_viewmodel_goldsrc" ) == oldGold, "P15bu.1 dev: both overrides are restored" );
}

void ViewModelStyleSelfTest_f( void )
{
	g_passed = g_failed = 0;
	TestParseKeyValues();
	TestProjectionGoldSrcUnchanged();
	TestProjectionModelProfile();
	TestReadProfileFromHeader();
	TestInstalledViewModelProfiles();
	TestSkinFrameBoneWeights();
	TestDevOverrides();
	gEngfuncs.Con_Printf( "tf_viewmodel_style_selftest: %d passed, %d failed\n", g_passed, g_failed );
}
}

void TF_ViewModelStyle_RegisterSelfTest( void )
{
	gEngfuncs.pfnRegisterVariable( "tf_dev_viewmodel_fov", "0", FCVAR_CLIENTDLL );	// test build only: > 0 = treat the drawn view model as if its block said that fov (znear 1)
	gEngfuncs.pfnRegisterVariable( "tf_dev_viewmodel_goldsrc", "0", FCVAR_CLIENTDLL );	// test build only: 1 = draw every view model the GoldSrc way
	gEngfuncs.pfnAddCommand( "tf_viewmodel_style_selftest", ViewModelStyleSelfTest_f );
}

#endif // TF_DEV_TESTS
