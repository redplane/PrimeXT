/*
tf_killcam_client.cpp - Tactical Force P15ca.14: the killcam (client side), see tf_killcam_client.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "tf_delayed_shells.h"
#include "render/tf_instance_handle.h"
#include "hud.h"
#include "utils.h"
#include "ref_params.h"
#include "r_studioint.h"
#include "com_model.h"
#include "studio.h"
#include "event_api.h"
#include "pmtrace.h"
#include "pm_defs.h"
#include "entity_types.h"
#include "r_efx.h"
#include "tf_killcam.h"
#include "tf_ghost_rules.h"
#include "tf_viewmodel_opacity.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_occlusion.h"
#include "weapons/tf_grenade.h"
#include "weapons/tf_ground_weapon.h"
#include "weapons/tf_attach_net.h"
#include "tf_killcam_client.h"
#include "tf_hostage_hp.h"
#include "tf_hostage_hp_client.h"
#include "tf_name_tags.h"
#include "tf_overhead_draw.h"
#include <string.h>
#include <math.h>
#include <vector>

extern float *GetClientColor( int clientIndex );
extern int r_currentMessageNum;
void TF_ReplayBlastLight( int key, const Vector &origin, float radius, const Vector &color, float life );
void HUD_MuzzleFlash( const cl_entity_t *e, const Vector &pos, const Vector &fwd, int type, int weaponId );
extern engine_studio_api_t IEngineStudio;

namespace tf_killcam_client
{
using namespace tf_killcam;

namespace
{
constexpr int kSlots = 33;
struct Track { std::vector<Sample> samples; std::vector<Shot> shots; int shotNext = 0; };
Track g_tr[kSlots];
Header g_hdr = {};
bool g_have = false, g_complete = false, g_playing = false, g_final = false;
double g_clockStart = 0.0;
float g_remaining = 0.0f;
bool g_puppetAdd = false;
#ifdef TF_DEV_TESTS
float g_dbgZ[kSlots];
#endif
bool g_loggedPuppet = false;
#ifdef TF_DEV_TESTS
int g_puppetDrawn[kSlots];	// P15ce.3: frames each recorded slot was handed to the engine and kept (the final-spectate evidence reads the victim's)
bool g_noModelLogged[kSlots];
#endif
// P15ca.18.3: what a replay held back from the live game, and what it played itself (one TFKILLCAM line at its end)
struct Held { int passedEvents = 0, passedTentDraws = 0, passedTentSounds = 0; int events = 0, tentDraws = 0, tentSounds = 0, replaySounds = 0, replayFlashes = 0, replayTentDraws = 0; };
Held g_held;
int g_bytes = 0;
// P15ca.18.4: the map's brush entities as recorded (doors, lifts, breakables ...), posed from the recording during the replay
struct BrushTrack
{
	int key = 0, index = 0, modelIndex = 0, sndNext = 0;
	BrushClass cls = BrushClass::None;
	std::vector<BrushSample> s;
	std::vector<BrushSound> snd;
	cl_entity_t ent;
};
BrushTrack g_bt[kMaxBrushRecords + 8];
int g_nBt = 0;
// P15cc.1: the grenades of the replay (the killing one and the ones the killer saw), posed from the recording with their bounce and blast events
struct GrenadeTrack
{
	int key = 0, weaponId = 0, modelIndex = 0, sequence = 0, eventNext = 0;
	bool killing = false, logged = false;
	std::vector<BrushSample> s;
	std::vector<GrenadeEvent> ev;
	cl_entity_t ent;
};
GrenadeTrack g_gt[kMaxGrenadeRecords];
int g_nGt = 0;
// P15cq.8: the hostages the killer saw, posed from the recording (a studio model of the recorded model index, its sequence and frame), only at the times the server marked visible
struct NpcTrack
{
	int key = 0, modelIndex = 0;
	bool logged = false;
	int barFrames = 0;	// P15cu.2: frames the HP bar of this hostage was drawn in this replay
	std::vector<NpcSample> s;
	cl_entity_t ent;
};
NpcTrack g_nt[kMaxNpcRecords];
#ifdef TF_DEV_TESTS
bool g_liveStudioLogged[1024];
#endif
int g_nNt = 0, g_npcPosed = 0;
int g_grenPosed = 0, g_grenEvents = 0;
struct PlayedSound { int index, channel; std::string name; };
std::vector<PlayedSound> g_played;
int g_brushPosed = 0, g_brushHidden = 0, g_brushSounds = 0, g_silenced = 0;
bool g_wasActive = false;	// the client's own end of the replay is reported to the server once (tf_killcam_over)
#ifdef TF_DEV_TESTS
cvar_t *g_pNoScope = nullptr;	// test build: tf_dev_killcam_noscope 1: the replay does not follow the killer's zoom (the behaviour before P15cc.4, evidence comparison)
cvar_t *g_pAckDelay = nullptr;	// test build: tf_dev_killcam_ackdelay <seconds>: the client reports the end of its replay that much later (a laggy client)
double g_ackDue = 0.0;
#endif
#ifdef TF_DEV_TESTS
float g_savedNotify = 3.0f;
bool g_notifyHeld = false;
#endif

float PlayTime( void ) { return (float)( gEngfuncs.GetClientTime() - g_clockStart ); }

void StopBrushSounds( void )
{
	for( const PlayedSound &p : g_played ) gEngfuncs.pEventAPI->EV_StopSound( p.index, p.channel, p.name.c_str());
	g_played.clear();
}

// the replay is over on this client (its clock ran out, or the server's Stop arrived): the server may let the live game back to him
void ReportOver( void )
{
	if( !g_wasActive ) return;
	g_wasActive = false;
#ifdef TF_DEV_TESTS
	if( g_pAckDelay && g_pAckDelay->value > 0.0f ) { g_ackDue = gEngfuncs.GetClientTime() + g_pAckDelay->value; gEngfuncs.Con_DPrintf( "TFKILLCAM client over, reported in %.1f s (tf_dev_killcam_ackdelay)\n", g_pAckDelay->value ); return; }
#endif
	gEngfuncs.pfnServerCmd( "tf_killcam_over" );
	gEngfuncs.Con_DPrintf( "TFKILLCAM client over (the replay ended here)\n" );
}

#ifdef TF_DEV_TESTS
// P15ce.3: one line per drawn puppet slot at the end of a replay (the victim's is the one the final-spectate stage expects > 0)
void ReportPuppets( void )
{
	for( int i = 1; i < kSlots; i++ )
		if( g_puppetDrawn[i] > 0 )
			gEngfuncs.Con_DPrintf( "TFKILLCAM client puppet slot=%d drawn=%d victim=%d\n", i, g_puppetDrawn[i], i == g_hdr.victim ? 1 : 0 );
	memset( g_puppetDrawn, 0, sizeof( g_puppetDrawn ));
	memset( g_noModelLogged, 0, sizeof( g_noModelLogged ));
}
#endif

void Clear( void )
{
#ifdef TF_DEV_TESTS
	if( g_playing ) ReportPuppets();
#endif
	if( g_playing )
		gEngfuncs.Con_DPrintf( "TFKILLCAM client brush entities: posed-frames=%d live-hidden=%d sounds-replayed=%d | static sounds silenced=%d\n", g_brushPosed, g_brushHidden, g_brushSounds, g_silenced );
	StopBrushSounds();
	tf_delayed_shells::Clear();	// P15cc.3: no casing queued before or during a replay appears after it
	ReportOver();
	for( int i = 0; i < g_nBt; i++ ) { g_bt[i].s.clear(); g_bt[i].snd.clear(); g_bt[i].sndNext = 0; }
	g_nBt = 0;
	if( g_playing && g_nGt > 0 )
		gEngfuncs.Con_DPrintf( "TFKILLCAM client grenades: tracks=%d posed-frames=%d events-replayed=%d\n", g_nGt, g_grenPosed, g_grenEvents );
	for( int i = 0; i < g_nGt; i++ ) { g_gt[i].s.clear(); g_gt[i].ev.clear(); g_gt[i].eventNext = 0; g_gt[i].logged = false; }
	g_nGt = 0; g_grenPosed = g_grenEvents = 0;
	if( g_playing && g_nNt > 0 )
		gEngfuncs.Con_DPrintf( "TFKILLCAM client npcs: tracks=%d posed-frames=%d\n", g_nNt, g_npcPosed );
	for( int i = 0; i < g_nNt; i++ )
	{
		if( g_nt[i].barFrames > 0 ) gEngfuncs.Con_DPrintf( "TFKILLCAM client npc-bars key=%d frames=%d\n", g_nt[i].key, g_nt[i].barFrames );	// P15cu.2
		g_nt[i].s.clear(); g_nt[i].logged = false; g_nt[i].barFrames = 0;
	}
	g_nNt = 0; g_npcPosed = 0;
#ifdef TF_DEV_TESTS
	memset( g_liveStudioLogged, 0, sizeof( g_liveStudioLogged ));
#endif
	g_brushPosed = g_brushHidden = g_brushSounds = g_silenced = 0;
	if( g_playing )
		gEngfuncs.Con_DPrintf( "TFKILLCAM client held back from the live game: events=%d temp-entity-draws=%d temp-entity-sounds=%d | replay itself: shot-sounds=%d muzzle-flashes=%d replay-temp-entity-draws=%d | live let through (tf_dev_killcam_present): events=%d temp-entity-draws=%d temp-entity-sounds=%d\n",
			g_held.events, g_held.tentDraws, g_held.tentSounds, g_held.replaySounds, g_held.replayFlashes, g_held.replayTentDraws, g_held.passedEvents, g_held.passedTentDraws, g_held.passedTentSounds );
	g_held = Held();
#ifdef TF_DEV_TESTS
	if( g_notifyHeld ) { gEngfuncs.Cvar_SetValue( "con_notifytime", g_savedNotify ); g_notifyHeld = false; }
#endif
	for( Track &t : g_tr ) { t.samples.clear(); t.shots.clear(); t.shotNext = 0; }
	g_hdr = Header();
	g_have = g_complete = g_playing = g_final = false;
	g_remaining = 0.0f;
	g_loggedPuppet = false;
	g_bytes = 0;
}

int Message( const char *pszName, int iSize, void *pbuf )
{
	const unsigned char *b = (const unsigned char *)pbuf;
	if( iSize < 1 ) return 1;
	switch( (MsgType)b[0] )
	{
	case MsgType::Begin:
		Clear();
		if( DecodeHeader( b, iSize, g_hdr ))
		{
			g_have = true;
			g_final = ( g_hdr.flags & 1 ) != 0;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client begin killer=%d tracks=%d bytes=%d\n", g_hdr.killer, g_hdr.tracks, iSize );
		}
		break;
	case MsgType::Track:
	{
		int slot = 0;
		if( g_have && DecodeTrackChunk( b, iSize, 0.0f, slot, g_tr[0].samples ) )
		{
			// the decoder appended to track 0; move them to their slot
			if( slot > 0 && slot < kSlots )
			{
				g_tr[slot].samples.insert( g_tr[slot].samples.end(), g_tr[0].samples.begin(), g_tr[0].samples.end());
				g_tr[0].samples.clear();
			}
			else g_tr[0].samples.clear();
			g_bytes += iSize;
		}
		break;
	}
	case MsgType::Shots:
	{
		int slot = 0;
		if( g_have && DecodeShots( b, iSize, 0.0f, slot, g_tr[0].shots ))
		{
			if( slot > 0 && slot < kSlots )
			{
				g_tr[slot].shots.insert( g_tr[slot].shots.end(), g_tr[0].shots.begin(), g_tr[0].shots.end());
				g_tr[0].shots.clear();
			}
			else g_tr[0].shots.clear();
		}
		break;
	}
	case MsgType::Brush:
	{
		int key = 0, index = 0, model = 0;
		BrushClass cls = BrushClass::None;
		std::vector<BrushSample> got;
		if( g_have && DecodeBrushChunk( b, iSize, 0.0f, key, index, model, cls, got ))
		{
			BrushTrack *t = nullptr;
			for( int i = 0; i < g_nBt; i++ ) if( g_bt[i].key == key ) t = &g_bt[i];
			if( !t && g_nBt < kMaxBrushRecords + 8 )
			{
				t = &g_bt[g_nBt++];
				t->key = key; t->index = index; t->modelIndex = model; t->cls = cls; t->sndNext = 0;
				t->s.clear(); t->snd.clear();
				memset( &t->ent, 0, sizeof( t->ent ));
				t->ent.modelhandle = tf_instance_handle::kInvalid;	// P15cg.8: a zeroed cl_entity_t has handle 0 = the first renderer instance, which is somebody else's
			}
			if( t ) t->s.insert( t->s.end(), got.begin(), got.end());
		}
		break;
	}
	case MsgType::BrushSound:
	{
		int key = 0;
		BrushSound snd;
		if( g_have && DecodeBrushSound( b, iSize, 0.0f, key, snd ))
			for( int i = 0; i < g_nBt; i++ ) if( g_bt[i].key == key ) g_bt[i].snd.push_back( snd );
		break;
	}
	case MsgType::Grenade:
	{
		int key = 0, weapon = 0, model = 0, seq = 0;
		unsigned char flags = 0;
		std::vector<BrushSample> got;
		if( g_have && DecodeGrenadeChunk( b, iSize, 0.0f, key, weapon, model, seq, flags, got ))
		{
			GrenadeTrack *t = nullptr;
			for( int i = 0; i < g_nGt; i++ ) if( g_gt[i].key == key ) t = &g_gt[i];
			if( !t && g_nGt < kMaxGrenadeRecords )
			{
				t = &g_gt[g_nGt++];
				t->key = key; t->weaponId = weapon; t->modelIndex = model; t->sequence = seq; t->killing = ( flags & kGrenadeKilling ) != 0; t->eventNext = 0; t->logged = false;
				t->s.clear(); t->ev.clear();
				memset( &t->ent, 0, sizeof( t->ent ));
				t->ent.modelhandle = tf_instance_handle::kInvalid;	// P15cg.8: a zeroed cl_entity_t has handle 0 = the first renderer instance, which is somebody else's
			}
			if( t ) t->s.insert( t->s.end(), got.begin(), got.end());
		}
		break;
	}
	case MsgType::Npc:
	{
		int key = 0, model = 0;
		std::vector<NpcSample> got;
		if( g_have && DecodeNpcChunk( b, iSize, 0.0f, key, model, got ))
		{
			NpcTrack *t = nullptr;
			for( int i = 0; i < g_nNt; i++ ) if( g_nt[i].key == key ) t = &g_nt[i];
			if( !t && g_nNt < kMaxNpcRecords )
			{
				t = &g_nt[g_nNt++];
				t->key = key; t->modelIndex = model; t->logged = false;
				t->s.clear();
				memset( &t->ent, 0, sizeof( t->ent ));
				t->ent.modelhandle = tf_instance_handle::kInvalid;	// P15cg.8: a zeroed cl_entity_t has handle 0 = the first renderer instance, which is somebody else's
			}
			if( t ) t->s.insert( t->s.end(), got.begin(), got.end());
		}
		break;
	}
	case MsgType::GrenadeEvents:
	{
		int key = 0;
		std::vector<GrenadeEvent> got;
		if( g_have && DecodeGrenadeEvents( b, iSize, 0.0f, key, got ))
			for( int i = 0; i < g_nGt; i++ ) if( g_gt[i].key == key ) g_gt[i].ev.insert( g_gt[i].ev.end(), got.begin(), got.end());
		break;
	}
	case MsgType::SilenceStatic:
	{
		int ent = 0, chan = 0;
		std::string sample;
		if( DecodeSilence( b, iSize, ent, chan, sample ))
		{
			gEngfuncs.pEventAPI->EV_StopSound( ent, chan, sample.c_str());
			g_silenced++;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client silenced a live static sound ent=%d chan=%d %s\n", ent, chan, sample.c_str());
		}
		break;
	}
	case MsgType::End:
		if( g_have )
		{
			g_complete = true;
			gEngfuncs.pfnServerCmd( "tf_killcam_ready" );
		}
		break;
	case MsgType::Play:
		if( g_complete && iSize >= 4 )
		{
			g_remaining = ( b[1] | ( b[2] << 8 )) / 1000.0f;
			g_final = ( b[3] & 1 ) != 0;
			g_clockStart = gEngfuncs.GetClientTime();
			g_playing = true;
#ifdef TF_DEV_TESTS
			g_savedNotify = gEngfuncs.pfnGetCvarFloat( "con_notifytime" );	// test build: the on-screen console lines are off during the replay
			gEngfuncs.Cvar_SetValue( "con_notifytime", 0.0f );
			g_notifyHeld = true;
#endif
			for( Track &t : g_tr ) t.shotNext = 0;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client play remaining=%.2f final=%d\n", g_remaining, g_final ? 1 : 0 );
		}
		break;
	case MsgType::Stop:
		gEngfuncs.Con_DPrintf( "TFKILLCAM client stop why=%d\n", iSize >= 2 ? b[1] : -1 );
		Clear();
		break;
	default:
		break;
	}
	return 1;
}

// P15ca.18.3: test build: tf_dev_killcam_present 1 lets the live game through (the old behaviour), to compare in one run
bool LiveShown( void )
{
#ifdef TF_DEV_TESTS
	static cvar_t *p = nullptr;
	if( !p ) p = gEngfuncs.pfnGetCvarPointer( "tf_dev_killcam_present" );
	return p && p->value != 0.0f;
#else
	return false;
#endif
}

bool Done( void ) { return !g_playing || PlayTime() >= g_remaining; }

const studiohdr_t *HeaderOf( model_t *m ) { return m ? (const studiohdr_t *)IEngineStudio.Mod_Extradata( m ) : nullptr; }

// the 0..255 frame of a view model sequence `elapsed` seconds after it started
float FrameFor( model_t *m, int seq, float elapsed )
{
	const studiohdr_t *h = HeaderOf( m );
	if( !h || seq < 0 || seq >= h->numseq ) return 0.0f;
	const mstudioseqdesc_t *sd = (const mstudioseqdesc_t *)( (const byte *)h + h->seqindex ) + seq;
	if( sd->numframes <= 1 ) return 0.0f;
	float f = elapsed * sd->fps;
	const float last = (float)( sd->numframes - 1 );
	if( sd->flags & STUDIO_LOOPING ) f = fmodf( f, last ); else if( f > last ) f = last;
	if( f < 0.0f ) f = 0.0f;
	return f / last * 255.0f;
}

// the numframes of the gait sequence in the model (0 = unknown), so SampleAt can interpolate the leg cycle through its wrap
float GaitFrames( model_t *m, int seq )
{
	const studiohdr_t *h = HeaderOf( m );
	if( !h || seq < 0 || seq >= h->numseq ) return 0.0f;
	return (float)( (const mstudioseqdesc_t *)( (const byte *)h + h->seqindex ) + seq )->numframes;
}

bool KillerSample( float t, Sample &s )
{
	if( g_hdr.killer <= 0 || g_hdr.killer >= kSlots ) return false;
	const std::vector<Sample> &tr = g_tr[g_hdr.killer].samples;
	if( SampleAt( tr, t, s )) return true;
	if( tr.empty()) return false;
	s = t < tr.front().time ? tr.front() : tr.back();
	return true;
}

void ShotEffects( int slot, float t, bool isKiller, const Sample &s )
{
	Track &tr = g_tr[slot];
	while( tr.shotNext < (int)tr.shots.size() && tr.shots[tr.shotNext].time <= t )
	{
		const Shot sh = tr.shots[tr.shotNext++];
		const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( sh.weaponId );
		if( !w ) continue;
		Vector org( s.origin[0], s.origin[1], s.origin[2] + s.viewHeight );
		if( w->weaponClass != tf_weapon_registry::WeaponClass::Melee )
		{
			char path[128];
			snprintf( path, sizeof( path ), "weapons/%s/%s.wav", w->code, w->code );
			// P15cc.5: a world sound at the shooter's recorded eye, with the live event's volume, attenuation and pitch (see tf_killcam.h)
			const int ent = ReplaySoundEntity( slot );
			gEngfuncs.pEventAPI->EV_PlaySound( ent, org, kShotChannel, path, kShotVolume, kShotAttenuation, 0, kShotPitchBase + gEngfuncs.pfnRandomLong( 0, kShotPitchRandom ));
			PlayedSound ps = { ent, kShotChannel, path };
			g_played.push_back( ps );
			g_held.replaySounds++;
			Sample cs;
			const Vector cam = KillerSample( t, cs ) ? Vector( cs.origin[0], cs.origin[1], cs.origin[2] + cs.viewHeight ) : org;
			const float dist = ( org - cam ).Length();
			gEngfuncs.Con_DPrintf( "TFKILLCAM client replay sound t=%.2f slot=%d ent=%d path=%s at=(%.0f %.0f %.0f) cam=(%.0f %.0f %.0f) dist=%.0f gain=%.2f\n",
				t, slot, ent, path, org.x, org.y, org.z, cam.x, cam.y, cam.z, dist, ReplaySoundGain( dist, kShotAttenuation ));
		}
		if( w->weaponClass == tf_weapon_registry::WeaponClass::Melee || w->weaponClass == tf_weapon_registry::WeaponClass::Grenade )
			continue;
		Vector ang( s.pitch, s.yaw, 0 ), fwd, right, up;
		AngleVectors( ang, fwd, right, up );
		const int type = tf_occlusion::MuzzleFlashType( sh.weaponId );
		g_held.replayFlashes++;
		if( isKiller )
			HUD_MuzzleFlash( gEngfuncs.GetViewModel(), org + fwd * 24.0f, fwd, type, sh.weaponId );
		else
		{
			cl_entity_t *e = gEngfuncs.GetEntityByIndex( slot );
			if( e ) HUD_MuzzleFlash( e, org + fwd * 28.0f, fwd, type, sh.weaponId );
		}
	}
}
}

#ifdef TF_DEV_TESTS
static cvar_t *g_pSideCam = nullptr, *g_pSmooth = nullptr, *g_pTarget = nullptr, *g_pNoGait = nullptr, *g_pViewYaw = nullptr;
#endif

// P15ca.18.5: the puppet is posed as the live game sent him; the test build can show the old view-yaw pose (1 = whole replay, 2 = from 2.5 s on)
static bool ViewYawCompat( float t )
{
#ifdef TF_DEV_TESTS
	return g_pViewYaw && ( g_pViewYaw->value == 1.0f || ( g_pViewYaw->value == 2.0f && t >= 2.5f ));
#else
	( void )t;
	return false;
#endif
}

void Init( void )
{
#ifdef TF_DEV_TESTS
	g_pSmooth = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_smooth", "0", 0 );	// P15ca.18.1: 1 = the old behaviour (stair smoothing of the puppets), to compare before and after
	g_pNoGait = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_nogait", "0", 0 );	// P15ca.18.2: 1 = leave the puppets' gait frame alone (the behaviour before the fix), 2 = from 2.5 s into the replay on, to compare in one replay
	g_pViewYaw = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_viewyaw", "0", 0 );	// P15ca.18.5: 1 = the old puppet pose (the view yaw, no recorded blending / controllers), 2 = from 2.5 s into the replay on
	g_pTarget = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_target", "0", 0 );	// P15ca.18.1: the slot the side camera follows (0 = the victim)
	g_pNoScope = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_noscope", "0", 0 );
	g_pAckDelay = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_ackdelay", "0", 0 );	// P15ca.18.4
	g_pSideCam = gEngfuncs.pfnRegisterVariable( "tf_dev_killcam_side", "0", 0 );	// P15ca.18.1: > 0 views the victim from his side at this distance (a negative value from the other side), 0 = the killer's eyes
#endif
	gEngfuncs.pfnHookUserMsg( "TFKillcam", Message );
}

void Reset( void ) { Clear(); }

// P15cg.8: the renderer destroyed every model instance (map change): the replay entities of the game DLL forget their handles
void InvalidateModelHandles( void )
{
	for( int i = 0; i < kMaxBrushRecords + 8; i++ ) g_bt[i].ent.modelhandle = tf_instance_handle::kInvalid;
	for( int i = 0; i < kMaxGrenadeRecords; i++ ) g_gt[i].ent.modelhandle = tf_instance_handle::kInvalid;
	for( int i = 0; i < kMaxNpcRecords; i++ ) g_nt[i].ent.modelhandle = tf_instance_handle::kInvalid;
}

bool Active( void )
{
	const bool a = g_playing && !Done();
#ifdef TF_DEV_TESTS
	if( g_ackDue > 0.0 && gEngfuncs.GetClientTime() >= g_ackDue ) { g_ackDue = 0.0; gEngfuncs.pfnServerCmd( "tf_killcam_over" ); gEngfuncs.Con_DPrintf( "TFKILLCAM client over reported (delayed)\n" ); }
#endif
	if( a ) g_wasActive = true;
	else ReportOver();	// P15ca.18.4: the replay's own clock ran out before the server's Stop arrived
	return a;
}
bool HidesHud( void ) { return Active(); }

// P15cc.4: the killer's zoom at the replay time, for the scope overlay, the field of view and the view model (hud_sniper_scope.cpp, hud_update.cpp)
bool CurrentZoom( ReplayZoom &out )
{
	static int s_lastScoped = -1;
#ifdef TF_DEV_TESTS
	if( g_pNoScope && g_pNoScope->value != 0.0f ) return false;
#endif
	if( !Active())
	{
		s_lastScoped = -1;
		return false;
	}
	const float t = PlayTime();
	Sample s;
	if( !KillerSample( t, s )) return false;
	out.active = true;
	out.fov = s.fov;
	out.weaponId = s.weaponId;
	out.ducking = s.ducking;
	out.onGround = s.onGround;
	out.attach = s.attach;	// P15db.5: the killer's Scope item (an ACOG gun zooms like the AUG A3)
	out.speed2D = 0.0f;
	const std::vector<Sample> &tr = g_tr[g_hdr.killer].samples;	// the speed from the two recorded samples around t
	for( size_t i = 0; i + 1 < tr.size(); i++ )
	{
		if( tr[i + 1].time < t ) continue;
		const float dt = tr[i + 1].time - tr[i].time;
		if( dt > 0.0f )
		{
			const float dx = tr[i + 1].origin[0] - tr[i].origin[0], dy = tr[i + 1].origin[1] - tr[i].origin[1];
			out.speed2D = sqrtf( dx * dx + dy * dy ) / dt;
		}
		break;
	}
	const int scoped = ReplayScoped( s.weaponId, s.fov, s.attach ) ? 1 : 0;
	if( scoped != s_lastScoped )
	{
		s_lastScoped = scoped;
		gEngfuncs.Con_DPrintf( "TFKILLCAM client scope %s t=%.2f weapon=%d fov=%d\n", scoped ? "on" : "off", t, (int)s.weaponId, (int)s.fov );
	}
	return true;
}

bool KillerViewAmt( float t, int &amt )
{
	Sample s;
	if( !KillerSample( t, s ))
		return false;
	amt = tf_viewmodel_opacity::FromKillcamSample( (int)s.renderAmt );
	return true;
}

bool KillerViewAmtNow( int &amt )
{
	return Active() && KillerViewAmt( PlayTime(), amt );
}

bool KillerAttach( int &item )
{
	Sample s;
	if( !Active() || !KillerSample( PlayTime(), s ))
		return false;
	item = (int)s.attach;	// P15db.4: the Scope item of the killer's gun at the replay time (the replayed view model draws the ACOG)
	return true;
}

void CalcRefdef( struct ref_params_s *pparams )
{
	Sample s;
	const float t = PlayTime();
	if( !KillerSample( t, s ))
		return;
	pparams->vieworg = Vector( s.origin[0], s.origin[1], s.origin[2] + s.viewHeight );
	pparams->viewangles = Vector( s.pitch, s.yaw, 0.0f );
#ifdef TF_DEV_TESTS
	const int camSlot = ( g_pTarget && g_pTarget->value > 0.0f ) ? (int)g_pTarget->value : g_hdr.victim;
	if( g_pSideCam && g_pSideCam->value != 0.0f && camSlot > 0 && camSlot < kSlots && !g_tr[camSlot].samples.empty())
	{
		Sample v;
		const std::vector<Sample> &vt = g_tr[camSlot].samples;
		if( !SampleAt( vt, t, v )) v = t < vt.front().time ? vt.front() : vt.back();
		Vector ang( 0, v.yaw, 0 ), fwd, right, up;
		AngleVectors( ang, fwd, right, up );
		const float d = g_pSideCam->value;
		const Vector at( v.origin[0], v.origin[1], v.origin[2] - 30.0f );
		pparams->vieworg = at + right * d + Vector( 0, 0, g_pSideCam->value > 0 ? 6.0f : 6.0f );
		pparams->viewangles = Vector( 0.0f, v.yaw + ( d > 0 ? 90.0f : -90.0f ), 0.0f );
	}
#endif
	pparams->punchangle = Vector( 0, 0, 0 );
	pparams->simorg = pparams->vieworg;
	AngleVectors( pparams->viewangles, pparams->forward, pparams->right, pparams->up );

	cl_entity_t *view = GET_VIEWMODEL();
	if( !view ) return;
	view->origin = pparams->vieworg;
	view->angles = pparams->viewangles;
	model_t *vm = s.viewModel ? IEngineStudio.GetModelByIndex( s.viewModel ) : nullptr;
	view->model = vm;
	view->curstate.modelindex = s.viewModel;
	gHUD.m_iViewModelIndex = s.viewModel;	// the renderer sets the model from this every frame
	view->curstate.sequence = s.weaponAnim;
	view->curstate.framerate = 0.0f;
	view->curstate.frame = vm ? FrameFor( vm, s.weaponAnim, t - s.weaponAnimStart ) : 0.0f;
	view->curstate.body = 0;
}

// P15ca.18.4: every recorded brush entity is drawn as it was at this moment of the window (the live one is hidden in SuppressEntity), the sounds it made then are played again
void PoseBrushEntities( float t )
{
	for( int i = 0; i < g_nBt; i++ )
	{
		BrushTrack &bt = g_bt[i];
		BrushSample s;
		if( !BrushAt( bt.s, t, s )) continue;
		model_t *m = IEngineStudio.GetModelByIndex( bt.modelIndex );
		if( !m ) continue;
		while( bt.sndNext < (int)bt.snd.size() && bt.snd[bt.sndNext].time <= t )
		{
			const BrushSound &sn = bt.snd[bt.sndNext++];
			if( !BrushSoundReplayable( sn.name.c_str())) continue;
			Vector at( s.origin[0] + ( m->mins[0] + m->maxs[0] ) * 0.5f, s.origin[1] + ( m->mins[1] + m->maxs[1] ) * 0.5f, s.origin[2] + ( m->mins[2] + m->maxs[2] ) * 0.5f );
			const int ch = BrushSoundChannel( sn.channel );
			gEngfuncs.pEventAPI->EV_PlaySound( bt.index, at, ch, sn.name.c_str(), sn.volume / 255.0f, sn.attenuation / 64.0f, 0, PITCH_NORM );
			PlayedSound ps = { bt.index, ch, sn.name };
			g_played.push_back( ps );
			g_brushSounds++;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client brush sound t=%.2f ent=%d %s\n", t, bt.index, sn.name.c_str());
		}
		if( !( s.flags & kBrushExists ) || !( s.flags & kBrushVisible )) continue;	// not there yet / broken: nothing is drawn (the live one is hidden too)
		cl_entity_t *e = &bt.ent;
		e->index = bt.index;
		e->player = 0;
		e->model = m;
		e->curstate.number = bt.index;
		e->curstate.modelindex = bt.modelIndex;
		e->curstate.entityType = ENTITY_NORMAL;
		e->curstate.movetype = MOVETYPE_PUSH;
		e->curstate.solid = ( s.flags & kBrushSolid ) ? SOLID_BSP : SOLID_NOT;
		e->origin = Vector( s.origin[0], s.origin[1], s.origin[2] );
		e->angles = Vector( s.angles[0], s.angles[1], s.angles[2] );
		e->curstate.origin = e->origin; e->curstate.angles = e->angles;
		e->latched.prevorigin = e->origin; e->latched.prevangles = e->angles;
		e->curstate.effects = 0;
		e->curstate.rendermode = s.renderMode;
		e->curstate.renderamt = s.renderMode == kRenderNormal ? 255 : s.renderAmt;
		e->curstate.renderfx = 0;
		e->curstate.rendercolor.r = e->curstate.rendercolor.g = e->curstate.rendercolor.b = 255;
		e->curstate.frame = 0; e->curstate.sequence = 0; e->curstate.skin = 0; e->curstate.body = 0;
		e->curstate.scale = 0.0f;
		e->curstate.messagenum = r_currentMessageNum;
		VectorCopy( e->origin, e->attachment[0] );
		g_puppetAdd = true;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, e );
		g_puppetAdd = false;
		g_brushPosed++;
	}
}

// P15cc.1: a replayed grenade event: the sound where it happened, and for a blast the fireball (frag) or the white light (flashbang). Never a scorch, a shake or the flash HUD effect
void PlayGrenadeEvent( const GrenadeTrack &g, const GrenadeEvent &e, float t )
{
	const tf_grenade::Def *def = tf_grenade::DefFor( g.weaponId );
	Vector at( e.origin[0], e.origin[1], e.origin[2] );
	g_grenEvents++;
	gEngfuncs.Con_DPrintf( "TFKILLCAM client grenade event key=%d kind=%s t=%.2f at=(%.0f %.0f %.0f)\n", g.key, e.kind == GrenadeEventKind::Explode ? "explode" : "bounce", t, at.x, at.y, at.z );
	if( !def ) return;
	const bool explode = e.kind == GrenadeEventKind::Explode;
	const char *snd = explode ? def->explodeSound : def->bounceSound;
	const float vol = explode ? def->explodeVolume : 0.5f, attn = explode ? def->explodeAttn : 0.8f;
	if( snd && snd[0] )
	{
		const int ent = ReplaySoundEntity( g.key );	// a world sound at the event, never the grenade's own (stopped) entity (P15cc.5)
		gEngfuncs.pEventAPI->EV_PlaySound( ent, at, kShotChannel, snd, vol, attn, 0, PITCH_NORM );
		PlayedSound ps = { ent, kShotChannel, snd };
		g_played.push_back( ps );
		Sample cs;
		const Vector cam = KillerSample( t, cs ) ? Vector( cs.origin[0], cs.origin[1], cs.origin[2] + cs.viewHeight ) : at;
		const float dist = ( at - cam ).Length();
		gEngfuncs.Con_DPrintf( "TFKILLCAM client grenade sound key=%d %s at=(%.0f %.0f %.0f) dist=%.0f vol=%.2f gain=%.2f\n", g.key, snd, at.x, at.y, at.z, dist, vol, ReplaySoundGain( dist, attn ));
	}
	if( !explode ) return;
	const bool flash = def->blastKind == tf_grenade::BlastKind::Flash;
	if( !flash )
	{
		const int model = gEngfuncs.pEventAPI->EV_FindModelIndex( "sprites/zerogxplode.spr" );	// the live TE_EXPLOSION: scale 80 / 10, 15 fps
		if( model > 0 )
		{
			Vector none( 0, 0, 0 ), pos = at;
			TEMPENTITY *sp = gEngfuncs.pEfxAPI->R_TempSprite( pos, none, 8.0f, model, kRenderTransAdd, kRenderFxNone, 1.0f, 1.5f, FTENT_SPRANIMATE );
			if( sp ) { sp->entity.curstate.framerate = 15.0f; MarkReplayTempEntity( sp ); }
		}
		TF_ReplayBlastLight( 0x4B470000 + g.key, at, 250.0f, Vector( 2.2f, 1.3f, 0.5f ), 0.3f );
	}
	else
	{
		TF_ReplayBlastLight( 0x4B470000 + g.key, at, def->blastRadius, Vector( 3.0f, 3.0f, 3.0f ), 0.3f );	// the live TE_DLIGHT, white; no HUD flash, no tinnitus: the watcher is not blinded
		const int model = gEngfuncs.pEventAPI->EV_FindModelIndex( "sprites/zerogxplode.spr" );
		if( model > 0 )
		{
			Vector none( 0, 0, 0 ), pos = at;
			TEMPENTITY *sp = gEngfuncs.pEfxAPI->R_TempSprite( pos, none, 3.0f, model, kRenderTransAdd, kRenderFxNone, 1.0f, 0.4f, FTENT_SPRANIMATE );
			if( sp ) { sp->entity.curstate.framerate = 30.0f; sp->entity.curstate.rendercolor.r = sp->entity.curstate.rendercolor.g = sp->entity.curstate.rendercolor.b = 255; MarkReplayTempEntity( sp ); }
		}
	}
}

void PoseGrenades( float t )
{
	for( int i = 0; i < g_nGt; i++ )
	{
		GrenadeTrack &g = g_gt[i];
		if( !g.logged )
		{
			g.logged = true;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client grenade key=%d weapon=%d killing=%d samples=%d events=%d\n", g.key, g.weaponId, g.killing ? 1 : 0, (int)g.s.size(), (int)g.ev.size());
		}
		while( g.eventNext < (int)g.ev.size() && g.ev[g.eventNext].time <= t ) PlayGrenadeEvent( g, g.ev[g.eventNext++], t );
		BrushSample s;
		if( g.s.empty() || t < g.s.front().time || !BrushAt( g.s, t, s )) continue;
		if( !( s.flags & kBrushExists ) || !( s.flags & kBrushVisible )) continue;
		model_t *m = IEngineStudio.GetModelByIndex( g.modelIndex );
		if( !m ) continue;
		cl_entity_t *e = &g.ent;
		e->index = 1000 + i;	// a pseudo entity number: no live entity has it in the replay
		e->player = 0;
		e->model = m;
		e->curstate.number = e->index;
		e->curstate.modelindex = g.modelIndex;
		e->curstate.entityType = ENTITY_NORMAL;
		e->curstate.movetype = MOVETYPE_BOUNCE;
		e->curstate.solid = SOLID_NOT;
		e->origin = Vector( s.origin[0], s.origin[1], s.origin[2] );
		e->angles = Vector( s.angles[0], s.angles[1], s.angles[2] );
		e->curstate.origin = e->origin; e->curstate.angles = e->angles;
		e->latched.prevorigin = e->origin; e->latched.prevangles = e->angles;
		e->curstate.effects = 0;
		e->curstate.rendermode = kRenderNormal; e->curstate.renderamt = 255; e->curstate.renderfx = 0;
		e->curstate.rendercolor.r = e->curstate.rendercolor.g = e->curstate.rendercolor.b = 255;
		e->curstate.frame = 0; e->curstate.framerate = 0; e->curstate.sequence = g.sequence; e->curstate.skin = 0; e->curstate.body = 0;
		e->curstate.scale = 0.0f;
		e->curstate.iuser2 = tf_ground_weapon::MakeTag( g.weaponId );	// the live grenade's tag: drawn through the weapon's ground row, as live
		e->curstate.messagenum = r_currentMessageNum;
		VectorCopy( e->origin, e->attachment[0] );
		g_puppetAdd = true;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, e );
		g_puppetAdd = false;
		g_grenPosed++;
	}
}

// P15cq.8: the recorded hostages: a puppet at each time the killer's view saw it (the live hostages are never sent to a watcher); a dead one keeps lying on its last frame
void PoseNpcs( float t, double now )
{
	for( int i = 0; i < g_nNt; i++ )
	{
		NpcTrack &n = g_nt[i];
		if( !n.logged )
		{
			n.logged = true;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client npc key=%d model=%d samples=%d\n", n.key, n.modelIndex, (int)n.s.size());
		}
		NpcSample s;
		if( !NpcSampleAt( n.s, t, s ) || !( s.flags & kNpcExists ) || !( s.flags & kNpcVisible )) continue;
		model_t *m = IEngineStudio.GetModelByIndex( n.modelIndex );
		if( !m ) continue;
		cl_entity_t *e = &n.ent;
		e->index = 1100 + i;	// a pseudo entity number: no live entity has it in the replay
		e->player = 0;
		e->model = m;
		e->curstate.number = e->index;
		e->curstate.modelindex = n.modelIndex;
		e->curstate.entityType = ENTITY_NORMAL;
		e->curstate.movetype = MOVETYPE_STEP;
		e->curstate.solid = SOLID_NOT;
		e->origin = Vector( s.origin[0], s.origin[1], s.origin[2] );
		e->angles = Vector( 0.0f, s.yaw, 0.0f );
		e->curstate.origin = e->origin; e->curstate.angles = e->angles;
		e->latched.prevorigin = e->origin; e->latched.prevangles = e->angles;
		e->curstate.effects = 0;
		e->curstate.rendermode = kRenderNormal; e->curstate.renderamt = 255; e->curstate.renderfx = 0;
		e->curstate.rendercolor.r = e->curstate.rendercolor.g = e->curstate.rendercolor.b = 255;
		e->curstate.sequence = s.sequence; e->curstate.gaitsequence = 0;
		e->curstate.frame = s.frame;
		e->curstate.framerate = s.framerate;
		e->curstate.animtime = (float)( now - ( t - s.animTime ));
		e->curstate.skin = 0; e->curstate.body = 0;
		e->curstate.scale = 0.0f;
		e->curstate.usehull = ( s.flags & kNpcDucked ) ? 1 : 0;
		e->curstate.messagenum = r_currentMessageNum;
		VectorCopy( e->origin, e->attachment[0] );
		g_puppetAdd = true;
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, e );
		g_puppetAdd = false;
		g_npcPosed++;
	}
}

void CreateEntities( void )
{
	if( !Active()) return;
	const float t = PlayTime();
	Sample ks;
	const bool haveKiller = KillerSample( t, ks );
	if( haveKiller ) ShotEffects( g_hdr.killer, t, true, ks );
	const double now = gEngfuncs.GetClientTime();
	if( !LiveShown()) PoseBrushEntities( t );
	PoseGrenades( t );	// P15cc.1
	PoseNpcs( t, now );	// P15cq.8
	for( int slot = 1; slot < kSlots; slot++ )
	{
		if( !Puppeted( slot, g_hdr.killer, (int)g_tr[slot].samples.size())) continue;	// P15ca.18: the victim is puppeted too, even when he is the local player
		Sample s;
		cl_entity_t *pe = gEngfuncs.GetEntityByIndex( slot );
		const std::vector<Sample> &trk = g_tr[slot].samples;
		size_t gi = 0;
		while( gi + 1 < trk.size() && trk[gi + 1].time <= t ) gi++;
		const float gaitFrames = pe ? GaitFrames( pe->model, trk[gi].gaitSequence ) : 0.0f;
		if( !SampleAt( trk, t, s, gaitFrames ))
		{
			// P15ca.18: the victim's body stays (his last recorded frame) until the replay ends
			if( slot != g_hdr.victim || t <= g_tr[slot].samples.back().time ) continue;
			s = g_tr[slot].samples.back();
		}
		if( s.renderAmt == tf_ghost_rules::kRenderAmtStill ) continue;	// P15cf.7: a ghost's samples are cut here (a still ghost): not drawn
		cl_entity_t *e = gEngfuncs.GetEntityByIndex( slot );
		if( !e || !e->model )
		{
#ifdef TF_DEV_TESTS
			if( !g_noModelLogged[slot] ) { g_noModelLogged[slot] = true; gEngfuncs.Con_DPrintf( "TFKILLCAM client puppet-skip slot=%d why=no-model\n", slot ); }
#endif
			continue;
		}
		ShotEffects( slot, t, false, s );
#ifdef TF_DEV_TESTS
		g_dbgZ[slot] = s.origin[2];
		if( slot == g_hdr.victim )
		{
			pmtrace_t tr;
			Vector a( s.origin[0], s.origin[1], s.origin[2] ), b( s.origin[0], s.origin[1], s.origin[2] - 200.0f );
			gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
			gEngfuncs.pEventAPI->EV_PushPMStates();
			gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
			gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
			gEngfuncs.pEventAPI->EV_PlayerTrace( a, b, PM_WORLD_ONLY, -1, &tr );
			gEngfuncs.pEventAPI->EV_PopPMStates();
			gEngfuncs.Con_DPrintf( "TFKCGROUND t=%.2f sampleZ=%.1f floorZ=%.1f above=%.1f hull=%d seq=%d alive=%d ducking=%d live onground=%d movetype=%d\n", t, s.origin[2], tr.endpos[2], s.origin[2] - tr.endpos[2], s.ducking ? 1 : 0, s.sequence, s.alive ? 1 : 0, s.ducking ? 1 : 0, e->curstate.onground, e->curstate.movetype );
		}
#endif
		e->player = 1;
		e->index = slot;
		e->curstate.number = slot;
		e->origin = Vector( s.origin[0], s.origin[1], s.origin[2] );
		e->curstate.origin = e->origin;
		const BodyPose bp = PuppetBodyPose( s, ViewYawCompat( t ));
		e->angles = Vector( ViewYawCompat( t ) ? s.pitch / -3.0f : 0.0f, bp.yaw, 0.0f );
		e->curstate.angles = e->angles;
		for( int k = 0; k < 2; k++ ) e->curstate.blending[k] = e->latched.prevblending[k] = bp.blending[k];
		for( int k = 0; k < 4; k++ ) e->curstate.controller[k] = e->latched.prevcontroller[k] = bp.controller[k];
		e->curstate.sequence = s.sequence;
		e->curstate.gaitsequence = s.gaitSequence;
		e->curstate.frame = s.frame;
		e->curstate.framerate = s.framerate;
#ifdef TF_DEV_TESTS
		if( !( g_pNoGait && ( g_pNoGait->value == 1.0f || ( g_pNoGait->value == 2.0f && t >= 2.5f ))))
#endif
		e->curstate.fuser1 = s.gaitFrame;
		e->curstate.animtime = (float)( now - ( t - s.animTime ));
		e->curstate.weaponmodel = s.weaponModel;
		e->curstate.iuser4 = tf_attach_net::PackPlayer( (tf_weapon_attach::ItemId)s.attach, tf_weapon_attach::ItemId::None );	// P15db.4: the puppet's gun shows its ACOG (his back gun is not replayed)
		e->curstate.usehull = s.ducking ? 1 : 0;
		e->curstate.effects &= ~( EF_NODRAW | EF_NOSHADOW );
		e->curstate.renderfx = 0;
		e->curstate.rendermode = kRenderNormal;
		e->curstate.renderamt = 255;
		if( s.renderAmt != 0 )	// P15cf.7 (D7.8): a ghost is drawn at the watcher's view of him (5 - 10 % or 40 %) and casts no shadow
		{
			e->curstate.rendermode = kRenderTransTexture;
			e->curstate.renderamt = s.renderAmt;
			e->curstate.effects |= EF_NOSHADOW;
		}
		e->curstate.spectator = 0;
		e->curstate.messagenum = r_currentMessageNum;
		e->latched.prevorigin = e->origin;
		e->latched.prevangles = e->angles;
		if( !g_loggedPuppet )
		{
			g_loggedPuppet = true;
			gEngfuncs.Con_DPrintf( "TFKILLCAM client puppet slot=%d technique=own\n", slot );
		}
		g_puppetAdd = true;
		gEngfuncs.CL_CreateVisibleEntity( ET_PLAYER, e );
		g_puppetAdd = false;
	}
}

#ifdef TF_DEV_TESTS
void NotePuppetPassed( int type, const struct cl_entity_s *ent )
{
	if( g_puppetAdd && type == ET_PLAYER && ent && ent->index > 0 && ent->index < kSlots ) g_puppetDrawn[ent->index]++;
}
bool DebugSmooth( void ) { return g_pSmooth && g_pSmooth->value != 0.0f; }
float DebugSampleZ( int slot ) { return slot > 0 && slot < kSlots ? g_dbgZ[slot] : 0.0f; }
#endif

bool SuppressEntity( int type, const struct cl_entity_s *ent )
{
	if( g_puppetAdd || !Active()) return false;
#ifdef TF_DEV_TESTS
	if( type == ET_NORMAL && ent && ent->model && ent->model->type == mod_studio && ent->index > 0 && ent->index < 1024 && !g_liveStudioLogged[ent->index] && !LiveShown())
	{
		g_liveStudioLogged[ent->index] = true;	// P15cq.8 evidence: every live studio entity the engine hands the renderer during a replay, once (a live hostage must not be among them)
		gEngfuncs.Con_DPrintf( "TFKILLCAM client live-studio ent=%d model=%s at=(%.0f %.0f %.0f) seq=%d\n", ent->index, ent->model->name, ent->origin.x, ent->origin.y, ent->origin.z, ent->curstate.sequence );
	}
#endif
	if( type == ET_TEMPENTITY && LiveShown()) { if( !ClientDrawsTempEntity( true, ent ? (unsigned short)ent->curstate.iuser4 : 0 )) g_held.passedTentDraws++; return false; }
	if( type == ET_TEMPENTITY )	// P15ca.18.3: the live temp entities (gibs, sprites, shells, sparks) are hidden, the replay's own muzzle flashes are not
	{
		const bool hide = !ClientDrawsTempEntity( true, ent ? (unsigned short)ent->curstate.iuser4 : 0 );
		if( hide ) g_held.tentDraws++; else g_held.replayTentDraws++;
		return hide;
	}
	if( type == ET_NORMAL && ent && ent->model && ent->model->type == mod_brush && !LiveShown())
	{
		// P15ca.18.4: a live brush entity that the recording holds is drawn from the recording instead (its state of that time)
		for( int i = 0; i < g_nBt; i++ )
			if( g_bt[i].index == ent->index && g_bt[i].modelIndex == ent->curstate.modelindex )
			{
				g_brushHidden++;
				return BrushSuppressLive( true, true );
			}
		return false;
	}
	return type == ET_PLAYER || ( ent && ent->player );
}

void MarkReplayTempEntity( struct tempent_s *pTemp )
{
	if( pTemp && Active()) pTemp->entity.curstate.iuser4 = kReplayMark;
}

bool MuteLive( void ) { return Active() && !LiveShown(); }

bool MuteTempSound( void )
{
	if( !Active()) return false;
	if( LiveShown()) { g_held.passedTentSounds++; return false; }
	g_held.tentSounds++;
	return true;
}

bool DropLiveEvent( void )
{
	if( Active() && LiveShown()) { g_held.passedEvents++; return false; }
	if( ClientRunsLiveEvent( Active())) return false;
	g_held.events++;
	gEngfuncs.Con_DPrintf( "TFKILLCAM client dropped a live event\n" );
	return true;
}

namespace
{
// P15ca.18: a filled triangle, one FillRGBA row per scan line (the victim marker: the pointer under the tag, the edge arrow)
void FillTriangle( float x0, float y0, float x1, float y1, float x2, float y2, int r, int g, int b, int a )
{
	const float xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
	int top = (int)floorf( Q_min( ys[0], Q_min( ys[1], ys[2] )) ), bot = (int)ceilf( Q_max( ys[0], Q_max( ys[1], ys[2] )) );
	for( int y = top; y <= bot; y++ )
	{
		const float fy = y + 0.5f;
		float lo = 1.0e9f, hi = -1.0e9f;
		for( int e = 0; e < 3; e++ )
		{
			const int n = ( e + 1 ) % 3;
			const float ya = ys[e], yb = ys[n];
			if(( fy < ya && fy < yb ) || ( fy > ya && fy > yb ) || ya == yb ) continue;
			const float x = xs[e] + ( xs[n] - xs[e] ) * ( fy - ya ) / ( yb - ya );
			lo = Q_min( lo, x ); hi = Q_max( hi, x );
		}
		if( hi >= lo ) FillRGBA( (int)floorf( lo ), y, Q_max( 1, (int)ceilf( hi - lo )), 1, r, g, b, a );
	}
}

void DrawMarker( float t )
{
	const int v = g_hdr.victim;
	if( v <= 0 || v >= kSlots || g_tr[v].samples.empty()) return;
	// over the body until the replay ends: the last recorded sample holds after the track's end
	Sample s;
	const std::vector<Sample> &tr = g_tr[v].samples;
	if( !SampleAt( tr, t, s )) s = t < tr.front().time ? tr.front() : tr.back();

	char name[64] = "";
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	if( lp && lp->index == v ) snprintf( name, sizeof( name ), "YOU" );
	else
	{
		gHUD.m_Scoreboard.GetAllPlayersInfo();
		const char *n = g_PlayerInfoList[v].name;
		snprintf( name, sizeof( name ), "%s", n && n[0] ? n : "PLAYER" );
	}
	const int textW = ConsoleStringLen( name ), boxH = 20, triH = 11;
	const MarkerLayout lay = MarkerLayoutFor( ScreenWidth, ScreenHeight, textW + 16, boxH + 3 + triH );
	Vector head( s.origin[0], s.origin[1], s.origin[2] + MarkerHeadHeight( s.alive, s.ducking )), scr;
	const bool behind = WorldToScreen( head, scr ) != 0;
	const Marker m = PlaceMarker( lay, scr[0], scr[1], behind );

	// a dark box with a yellow rim behind the text (readable on any wall), the yellow triangle under it (or the edge arrow)
	const int boxX = (int)m.x - lay.labelW / 2, boxY = (int)m.y - lay.labelH / 2;
	FillRGBA( boxX, boxY, lay.labelW, boxH, 0, 0, 0, 170 );
	FillRGBA( boxX, boxY, lay.labelW, 1, 255, 220, 0, 255 );
	FillRGBA( boxX, boxY + boxH - 1, lay.labelW, 1, 255, 220, 0, 255 );
	FillRGBA( boxX, boxY, 1, boxH, 255, 220, 0, 255 );
	FillRGBA( boxX + lay.labelW - 1, boxY, 1, boxH, 255, 220, 0, 255 );
	const int tx = (int)m.x - textW / 2, ty = boxY + 3;
	const float triX = m.x, triY = (float)( boxY + boxH + 3 );
	for( int pass = 0; pass < 2; pass++ )
	{
		const int o = pass == 0 ? 1 : 0;		// pass 0: the dark shadow, pass 1: the bright yellow
		const int r = pass == 0 ? 0 : 255, g = pass == 0 ? 0 : 220, b = 0;
		gEngfuncs.pfnDrawSetTextColor( r / 255.0f, g / 255.0f, b / 255.0f );
		DrawConsoleString( tx + o, ty + o, name );
		if( pass == 1 ) DrawConsoleString( tx + 1, ty, name );	// a second pass one pixel right: heavier letters
		if( !m.arrow )
			FillTriangle( triX - 9 + o, triY + o, triX + 9 + o, triY + o, triX + o, triY + triH + o, r, g, b, 255 );
		else
		{
			const float dx = m.arrowDirX, dy = m.arrowDirY, nx = -dy, ny = dx, L = kMarkerArrowSize;
			const float ax = m.arrowX + o, ay = m.arrowY + o;
			FillTriangle( ax + dx * L, ay + dy * L, ax - dx * L * 0.6f + nx * L * 0.8f, ay - dy * L * 0.6f + ny * L * 0.8f, ax - dx * L * 0.6f - nx * L * 0.8f, ay - dy * L * 0.6f - ny * L * 0.8f, r, g, b, 255 );
		}
	}
}
}

void DrawBanner( void )
{
	if( !Active()) return;
	const float t = PlayTime();
	const char *head = g_final ? ( ( g_hdr.flags & 2 ) ? "MATCH-WINNING KILL" : "ROUND-WINNING KILL" ) : "KILLCAM";
	const tf_weapon_registry::WeaponEntry *w = tf_weapon_registry::FindById( g_hdr.weaponId );
	char killer[64] = "", victim[64] = "";
	gHUD.m_Scoreboard.GetAllPlayersInfo();
	if( g_hdr.killer > 0 && g_hdr.killer < kSlots ) { const char *n = g_PlayerInfoList[g_hdr.killer].name; if( n ) snprintf( killer, sizeof( killer ), "%s", n ); }
	if( g_hdr.victim > 0 && g_hdr.victim < kSlots ) { const char *n = g_PlayerInfoList[g_hdr.victim].name; if( n ) snprintf( victim, sizeof( victim ), "%s", n ); }
	const float *c = GetClientColor( g_hdr.killer );
	const int cx = ScreenWidth / 2, top = ScreenHeight / 12;
	char line[200];

	gEngfuncs.pfnDrawSetTextColor( 1.0f, 1.0f, 1.0f );
	int len = ConsoleStringLen( head );
	DrawConsoleString( cx - len / 2, top, head );

	if( g_final && victim[0] ) snprintf( line, sizeof( line ), "%s  [%s]  %s", killer, w ? w->hudName : "", victim );
	else snprintf( line, sizeof( line ), "%s  [%s]", killer, w ? w->hudName : "" );
	len = ConsoleStringLen( line );
	gEngfuncs.pfnDrawSetTextColor( c[0], c[1], c[2] );
	DrawConsoleString( cx - len / 2, top + 20, line );

	const char *skip = "SPACE: skip";
	gEngfuncs.pfnDrawSetTextColor( 0.8f, 0.8f, 0.8f );
	len = ConsoleStringLen( skip );
	DrawConsoleString( cx - len / 2, ScreenHeight - ScreenHeight / 8 - 24, skip );

	// the progress bar
	const int bw = ScreenWidth / 3, bh = 6, bx = cx - bw / 2, by = ScreenHeight - ScreenHeight / 8;
	float f = g_remaining > 0.0f ? t / g_remaining : 1.0f;
	if( f > 1.0f ) f = 1.0f;
	FillRGBA( bx, by, bw, bh, 255, 255, 255, 60 );
	FillRGBA( bx, by, (int)( bw * f ), bh, 255, 255, 255, 220 );

	DrawMarker( t );	// P15ca.18: which body was the victim
}

// P15cu.2 (H119): the HP bar of a replayed hostage: only where the server put a bar in the sample (the watcher's team led it then), alive and seen by the killer; the name-tag distance rule from the replay eye,
// a clear line to the head, on screen, never over the killer's scope. The value is the earlier sample's (no interpolation of the bar).
void DrawNpcBars( void )
{
	if( !Active() || g_nNt <= 0 ) return;
	const float t = PlayTime();
	Sample ks;
	if( KillerSample( t, ks ) && ReplayScoped( ks.weaponId, ks.fov, ks.attach )) return;
	const Vector eye = GetVieworg();
	for( int i = 0; i < g_nNt; i++ )
	{
		NpcTrack &n = g_nt[i];
		NpcSample s;
		if( !NpcSampleAt( n.s, t, s ) || !( s.flags & kNpcExists ) || !( s.flags & kNpcVisible ) || !( s.flags & kNpcAlive ) || s.bar == 0 ) continue;
		const bool duck = ( s.flags & kNpcDucked ) != 0;
		const Vector org( s.origin[0], s.origin[1], s.origin[2] );
		const Vector head( org.x, org.y, org.z + tf_hostage_hp::HeadHeight( 0.0f, duck )), anchor( org.x, org.y, org.z + tf_hostage_hp::AnchorHeight( 0.0f, duck ));
		if(( head - eye ).Length() > tf_name_tags::kMaxRangeU ) continue;
		Vector scr;
		if( WorldToScreen( anchor, scr ) != 0 ) continue;
		if( !tf_overhead_draw::HeadClear( eye, head )) continue;
		if( tf_hostage_hp_client::DrawBarAt( scr[0], scr[1], s.bar )) n.barFrames++;
	}
}
}
