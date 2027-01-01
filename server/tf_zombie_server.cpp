/*
tf_zombie_server.cpp - Tactical Force P15ci.1: the server side of the Zombie game play (see tf_zombie_server.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "tf_zombie_server.h"
#include "tf_knockback.h"
#include "weapons/tf_magazines.h"
#include "tf_zombie_rules.h"
#include "tf_zombie_mode.h"
#include "tf_survivor_rules.h"
#include "tf_nemesis_rules.h"
#include "tf_zombie_type_server.h"
#include "weapons/tf_gun_weapon.h"
#include "tf_zombie_assets.h"
#include "bot/tf_bot_chat_server.h"
#include "tf_ghost_server.h"
#include "tf_ghost_rules.h"
#include "tf_vip_server.h"
#include "tf_eye_server.h"
#include "tf_loadout_server.h"
#include "tf_mode.h"
#include "weapons/tf_speed.h"
#include "weapons/tf_weapon_registry.h"
#include "user_messages.h"
#include "bot/tf_bot_zombie_server.h"
#include "bot/tf_bot_climb.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

namespace tf_zombie_server
{
namespace
{
bool g_matchOn = false;
bool g_modelOk = false, g_handOk = false, g_handSoundsOk = false, g_hurtSoundsOk = false, g_regainOk = false;
constexpr int kMaxP = 33;
tf_zombie_rules::HealClock g_heal[kMaxP];
tf_ghost_rules::StillTrack g_still[kMaxP];
int g_prevHealth[kMaxP];
float g_lastHurt[kMaxP];
// P15ci.8: the last slash or stab of each zombie, the last shove (-1 never), the end of the stagger, what the logs last said
float g_lastAttack[kMaxP];
float g_lastShove[kMaxP];
float g_staggerUntil[kMaxP];
// P15cp.3: the last take-off of each player (feet height and time), for the no-shove-in-the-air-on-a-climb rule
bool g_wasGround[kMaxP];
float g_takeoffZ[kMaxP], g_takeoffAt[kMaxP];
bool g_staggerLogged[kMaxP];
int g_blockWhy[kMaxP];	// 0 none, 1 hurt, 2 attack, 3 move
bool g_lowLogged[kMaxP];
int g_sentHealth[kMaxP];
float g_sentAt[kMaxP];
char g_modelPath[96] = "";
// a missing required file (tf_zombie_assets): the error text, and the refusal state (true while the server still has to be stopped or sent back to the menu), the map time it began
char g_assetsError[tf_zombie_assets::kErrorMax] = "";
bool g_refusePending = false;
float g_refuseSince = 0.0f;
// P15ci.3: the round state the mode publishes, the sounds that are installed (precached), what each client was last sent
bool g_roundLive = false;
tf_zombie_rules::ZPhase g_phase = tf_zombie_rules::ZPhase::Countdown;
int g_countdownLeft = 0;
const char *g_okSounds[64];
int g_nOkSounds = 0;
int g_sentPhase[kMaxP];
int g_sentLeft[kMaxP];
// P15cr.4: the kind of the round (Classic / Survivor), what each client was last sent (kind | Mix flag << 1)
tf_zombie_type::RoundKind g_kind = tf_zombie_type::RoundKind::Classic;
int g_sentKind[kMaxP];
int g_survivorUser[kMaxP];	// the engine user id of each player picked as a survivor this round (0 none): a late joiner or a new player in a freed slot is none
// P15ci.4: the skill clock of each player, the IN_ALT1 latch (a held key presses once), what each client was last sent, the last cue
tf_zombie_class::SkillClock g_skill[kMaxP];
bool g_altDown[kMaxP];
bool g_skillWasActive[kMaxP];
int g_sentSkill[kMaxP];
float g_cueAt[kMaxP];
bool g_skillSoundOk = false;
#ifdef TF_DEV_TESTS
int g_healCount[kMaxP];
float g_firstHealAt[kMaxP];
#endif

bool FileExists( const char *path )
{
	return g_engfuncs.pfnGetFileSize( (char *)path ) > 0;
}

// the horizontal speed relative to the ground he stands on (a lift under his feet is not his movement)
float RelSpeed2D( const CBasePlayer *pl )
{
	Vector v = pl->pev->velocity;
	const edict_t *g = pl->pev->groundentity;
	if(( pl->pev->flags & FL_ONGROUND ) && g && !g->free && g != INDEXENT( 0 ))
		v = v - g->v.velocity;
	return sqrtf( v.x * v.x + v.y * v.y );
}

CBasePlayer *PlayerAt( int i )
{
	CBasePlayer *p = (CBasePlayer *)UTIL_PlayerByIndex( i );
	return ( p && p->IsPlayer()) ? p : nullptr;
}

bool Living( const CBasePlayer *pl )
{
	CBasePlayer *p = const_cast<CBasePlayer *>( pl );
	return p->IsAlive() && !( p->m_afPhysicsFlags & PFLAG_OBSERVER );
}

// P15ci.8 (D8.13): the clocks of damage, attack, shove and stagger (death, Zombify, Humanize, the round and the map start clean)
void ResetPain( int i )
{
	if( i <= 0 || i >= kMaxP )
		return;
	g_lastHurt[i] = -1.0f;
	g_lastAttack[i] = -1.0f;
	g_lastShove[i] = -1.0f;
	g_staggerUntil[i] = 0.0f;
	g_staggerLogged[i] = false;
	g_blockWhy[i] = 0;
	g_lowLogged[i] = false;
}

// P15ci.3: a round sound is precached and played only when its file is installed (a dev asset); one warning per missing file per map
void PrecacheRoundSound( const char *snd )
{
	char path[128];
	snprintf( path, sizeof( path ), "sound/%s", snd );
	if( FileExists( path ))
	{
		PRECACHE_SOUND( (char *)snd );
		if( g_nOkSounds < 64 )
			g_okSounds[g_nOkSounds++] = snd;
	}
	else
		ALERT( at_console, "TFZOMBIE warning: round sound %s is missing (it is not played)\n", snd );
}

bool SoundInstalled( const char *snd )
{
	for( int i = 0; i < g_nOkSounds; i++ )
		if( !strcmp( g_okSounds[i], snd ))
			return true;
	return false;
}

// to every client, whatever the distance (the C4 explosion's way): an ambient sound with no attenuation
bool PlayEverywhere( const char *snd )
{
	if( !snd || !SoundInstalled( snd ))
		return false;
	Vector at = g_vecZero;
	EMIT_AMBIENT_SOUND( INDEXENT( 0 ), at, snd, 1.0f, ATTN_NONE, 0, PITCH_NORM );
	return true;
}

void PrecacheRoundSounds( void )
{
	for( int s = 1; s <= tf_zombie_rules::kCountdownSoundFrom; s++ )
		PrecacheRoundSound( tf_zombie_rules::CountdownSoundFor( s ));
	for( int i = 0; i < tf_zombie_rules::kInfectedSoundCount; i++ )
		PrecacheRoundSound( tf_zombie_rules::InfectedSound( i ));
	for( int i = 0; i < tf_zombie_rules::kAppearSoundCount; i++ )
		PrecacheRoundSound( tf_zombie_rules::AppearSound( i ));
	PrecacheRoundSound( tf_zombie_rules::WinSound( true ));
	PrecacheRoundSound( tf_zombie_rules::WinSound( false ));
}
}

void BeginMap( const tf_game_mode::Resolution &res )
{
	g_matchOn = res.mode == tf_game_mode::Mode::Zombie;
	g_modelOk = g_handOk = g_handSoundsOk = g_hurtSoundsOk = g_regainOk = g_skillSoundOk = false;
	for( int i = 0; i < kMaxP; i++ )
	{
		tf_zombie_class::SkillReset( g_skill[i] );
		g_altDown[i] = false;
		g_skillWasActive[i] = false;
		g_sentSkill[i] = -1;
		g_cueAt[i] = -1.0f;
		g_heal[i] = tf_zombie_rules::HealClock();
		g_still[i] = tf_ghost_rules::StillTrack();
#ifdef TF_DEV_TESTS
		g_healCount[i] = 0;
		g_firstHealAt[i] = -1.0f;
#endif
		g_prevHealth[i] = 0;
		g_lastHurt[i] = -1.0f;
		ResetPain( i );
		g_sentHealth[i] = -2;
		g_sentAt[i] = -1.0f;
		g_sentPhase[i] = -1;
		g_sentLeft[i] = -1;
		g_sentKind[i] = -1;
	}
	g_kind = tf_zombie_type::RoundKind::Classic;
	memset( g_survivorUser, 0, sizeof( g_survivorUser ));
	g_roundLive = false;
	g_phase = tf_zombie_rules::ZPhase::Countdown;
	g_countdownLeft = 0;
	g_nOkSounds = 0;
	const char *map = STRING( gpGlobals->mapname );
	ALERT( at_console, "TFZOMBIE match=%s map=%s\n", g_matchOn ? "on" : "off", map );
}

bool MatchOn( void )
{
	return g_matchOn;
}

bool IsHuman( const CBasePlayer *pl )
{
	return g_matchOn && pl && (int)pl->m_tfTeam == tf_zombie_rules::kHumanTeam;
}

bool IsZombie( const CBasePlayer *pl )
{
	return g_matchOn && pl && (int)pl->m_tfTeam == tf_zombie_rules::kZombieTeam;
}

tf_teams::Team LookTeam( const CBasePlayer *pl )
{
	return ( g_matchOn && pl ) ? pl->m_tfLookTeam : tf_teams::Team::Unassigned;
}

const char *GameDescription( void )
{
	return "Tactical Force - Zombie";
}

bool ApplyLoadout( CBasePlayer *pl, tf_loadout_choice::Loadout &l )
{
	if( !pl || !g_matchOn )
		return false;
	if( IsZombie( pl ))	// P15ci.2 (D2.8): a zombie's loadout is his hand only
	{
		int cleared = 0;
		for( int s = 0; s < tf_loadout_choice::kSlotCount; s++ )
			if( s != (int)tf_loadout_choice::Slot::Melee && l.slot[s] )
			{
				l.slot[s] = nullptr;
				cleared++;
			}
		return cleared > 0;
	}
	const tf_loadout_choice::Choice *shield = l.slot[(int)tf_loadout_choice::Slot::Primary];
	if( tf_zombie_rules::FilterHumanLoadout( l ) == 0 )
		return false;
	ALERT( at_console, "TFZOMBIE equip player=%d removed=%s\n", pl->entindex(), shield ? shield->classname : "" );
	return true;
}

// ---- P15ci.2 ----
const tf_zombie_class::Def *ClassOf( const CBasePlayer *pl )
{
	if( !IsZombie( pl ))
		return nullptr;
	const tf_zombie_class::Def *d = tf_zombie_class::Find( (tf_zombie_class::ClassId)pl->m_tfZombieClass );
	return d ? d : tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );	// a zombie with no class row yet is a Classic
}

// the file is in the mod's own folder (tactical-force/<path>), not only somewhere on the engine's search path: the Half-Life base folder holds a stock models/player/zombie/zombie.mdl
// that would answer for a missing mod model and play the match with the wrong model
bool InstalledInMod( const char *path )
{
	char dir[64] = "";
	GET_GAME_DIR( dir );
	char full[256];
	snprintf( full, sizeof( full ), "%s/%s", dir[0] ? dir : "tactical-force", path );
	FILE *f = fopen( full, "rb" );
	if( !f )
		return false;
	fseek( f, 0, SEEK_END );
	const long size = ftell( f );
	fclose( f );
	return size > 0;
}

bool CheckAssets( const char *map, bool wanted )
{
	g_assetsError[0] = '\0';
	g_refusePending = false;
	if( !wanted )
		return true;
	tf_zombie_assets::Required req[tf_zombie_assets::kMaxRequired];
	bool present[tf_zombie_assets::kMaxRequired];
	const int n = tf_zombie_assets::RequiredFiles( req, tf_zombie_assets::kMaxRequired );
	for( int i = 0; i < n; i++ )
		present[i] = InstalledInMod( req[i].path );
	if( tf_zombie_assets::FirstMissing( present, n ) < 0 )
		return true;
	tf_zombie_assets::ErrorText( g_assetsError, sizeof( g_assetsError ), req, present, n, map );
	g_refusePending = true;
	g_refuseSince = -1.0f;
	ALERT( at_error, "TFZOMBIE error: %s\n", g_assetsError );
	return false;
}

bool AssetsPresent( void )
{
	return g_assetsError[0] == '\0';
}

const char *AssetsError( void )
{
	return g_assetsError;
}

bool RefusePending( void )
{
	return g_refusePending;
}

// The server does not start a Zombie match without its files and does not play another game play instead (human 2026-12-25): the error is printed (ServerPrint: the engine log once the console is
// allowed, which a connected multiplayer client switches on, and the dedicated console), the menu is handed the text (the cvar tf_menu_error, registered by menu_amd64.dll: its frame hook shows a message
// box at the main menu) and the server is shut down with the engine's own commands (no Host_Error, no Sys_Error: the process keeps running at the menu).
void RefuseFrame( void )
{
	if( !g_refusePending )
		return;
	const bool dedicated = IS_DEDICATED_SERVER() ? true : false;
	if( g_refuseSince < 0.0f )
		g_refuseSince = gpGlobals->time;
	bool human = false;
	for( int i = 1; i <= gpGlobals->maxClients && !human; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		human = pl && !( pl->pev->flags & FL_FAKECLIENT );
	}
	const tf_zombie_assets::Refuse what = tf_zombie_assets::RefuseAction( dedicated, human, gpGlobals->time - g_refuseSince );
	if( what == tf_zombie_assets::Refuse::Wait )
		return;
	g_refusePending = false;
	char printed[tf_zombie_assets::kErrorMax + 32];
	snprintf( printed, sizeof( printed ), "TFZOMBIE error: %s\n", g_assetsError );
	g_engfuncs.pfnServerPrint( printed );
	if( what == tf_zombie_assets::Refuse::StopServer )
	{
		ALERT( at_console, "TFZOMBIE refuse action=stop-server dedicated=1\n" );
		SERVER_COMMAND( "shutdownserver\n" );
		return;
	}
	ALERT( at_console, "TFZOMBIE refuse action=return-to-menu dedicated=0 human=%d\n", human ? 1 : 0 );
	if( CVAR_GET_POINTER( "tf_menu_error" ))
		CVAR_SET_STRING( "tf_menu_error", g_assetsError );
	SERVER_COMMAND( "disconnect\n" );
}

bool PlayerModelInstalled( void )
{
	return g_modelOk;
}

const char *PlayerModelPath( void )
{
	const tf_zombie_class::Def *d = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	snprintf( g_modelPath, sizeof( g_modelPath ), "models/player/%s/%s.mdl", d->modelKey, d->modelKey );
	return g_modelPath;
}

void Precache( void )
{
	if( !g_matchOn )
		return;
	int n = 0;
	const tf_zombie_class::Def *table = tf_zombie_class::Table( n );
	const char *modelPath = PlayerModelPath();
	if( FileExists( modelPath ))
	{
		tf_eye_server::PrecachePlayerModel( modelPath );
		g_modelOk = true;
	}
	else
		ALERT( at_console, "TFZOMBIE warning: player model %s is missing (the zombie keeps the look model)\n", modelPath );
	g_handOk = g_handSoundsOk = g_hurtSoundsOk = g_regainOk = true;
	for( int i = 0; i < n; i++ )
	{
		const tf_zombie_class::Def &d = table[i];
		if( FileExists( d.handModel ))
			PRECACHE_MODEL( (char *)d.handModel );
		else
		{
			g_handOk = false;
			ALERT( at_console, "TFZOMBIE warning: hand model %s is missing (the zombie hand is the knife's own v_ model)\n", d.handModel );
		}
		char path[128];
		bool hand = true, hurt = true, regain = true;
		const char *handSounds[] = { d.handSlash[0], d.handSlash[1], d.handHit[0], d.handHit[1], d.handHit[2], d.handHit[3], d.handWall, d.handStab, d.handDeploy };
		for( const char *snd : handSounds )
		{
			snprintf( path, sizeof( path ), "sound/%s", snd );
			if( FileExists( path )) PRECACHE_SOUND( (char *)snd ); else hand = false;
		}
		for( int k = 0; k < 5; k++ )
		{
			snprintf( path, sizeof( path ), "sound/%s", d.pain[k] );
			if( FileExists( path )) PRECACHE_SOUND( (char *)d.pain[k] ); else hurt = false;
			snprintf( path, sizeof( path ), "sound/%s", d.death[k] );
			if( FileExists( path )) PRECACHE_SOUND( (char *)d.death[k] ); else hurt = false;
		}
		snprintf( path, sizeof( path ), "sound/%s", d.regainSound );
		if( FileExists( path )) PRECACHE_SOUND( (char *)d.regainSound ); else regain = false;
		g_handSoundsOk = g_handSoundsOk && hand;
		g_hurtSoundsOk = g_hurtSoundsOk && hurt;
		g_regainOk = g_regainOk && regain;
		snprintf( path, sizeof( path ), "sound/%s", d.skillSound );	// P15ci.4: one sound, its own flag (the class keeps working without it)
		if( FileExists( path )) { PRECACHE_SOUND( (char *)d.skillSound ); g_skillSoundOk = true; } else ALERT( at_console, "TFZOMBIE warning: skill sound %s is missing (it is not played)\n", d.skillSound );
		if( !hand || !hurt || !regain )
			ALERT( at_console, "TFZOMBIE warning: class %s sounds missing (hand=%d pain-death=%d regain=%d): the stock sounds play\n", d.code, hand ? 1 : 0, hurt ? 1 : 0, regain ? 1 : 0 );
	}
	PrecacheRoundSounds();
	ALERT( at_console, "TFZOMBIE precache model=%d hand=%d handsounds=%d painsounds=%d regain=%d\n", g_modelOk ? 1 : 0, g_handOk ? 1 : 0, g_handSoundsOk ? 1 : 0, g_hurtSoundsOk ? 1 : 0, g_regainOk ? 1 : 0 );
}

namespace
{
const char *g_gravityWhy = nullptr;	// P15cs.2: set by EndNemesisSprints around its key sync (the reason of the log line)

void SyncClassKey( CBasePlayer *pl )
{
	if( !pl || !pl->edict())
		return;
	const tf_zombie_class::Def *d = ClassOf( pl );
	const char *want = ( d && Living( pl )) ? ( SkillActive( pl ) ? d->physKeySkill : d->physKey ) : "0";	// P15ci.4: "1s" while the sprint runs
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( pl->edict());
	const char *have = info ? g_engfuncs.pfnInfoKeyValue( info, tf_speed::kZombiePhysKey ) : "";
	if( have && !strcmp( have, want ))
		return;
	if( want[0] == '0' && ( !have || !have[0] ))	// never set: reads as "0" already
		return;
	const float gravityWas = tf_zombie_class::GravityFactorFromPhysKey( have ), gravityNow = tf_zombie_class::GravityFactorFromPhysKey( want );
	g_engfuncs.pfnSetPhysicsKeyValue( pl->edict(), tf_speed::kZombiePhysKey, want );
	if( g_matchOn )
		ALERT( at_console, "TFZOMBIE speedkey player=%d value=%s\n", pl->entindex(), want );
	if( gravityWas != gravityNow )	// P15cs.2: the nemesis's sprint changes his gravity (the movement code reads this key on both sides)
	{
		const char *why = g_gravityWhy ? g_gravityWhy : ( gravityNow != 1.0f ? "sprint" : ( Living( pl ) ? "end" : "death" ));
		ALERT( at_console, "TFZOMBIE gravity player=%d factor=%.2f why=%s\n", pl->entindex(), gravityNow, why );
	}
}
}

bool Staggered( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return i > 0 && i < kMaxP && g_matchOn && gpGlobals->time < g_staggerUntil[i] && ClassOf( pl ) && Living( pl );
}

void SyncPhysKey( CBasePlayer *pl )
{
	if( !pl || !pl->edict())
		return;
	SyncClassKey( pl );
	// P15ci.8: the stagger key ("1" for 0.25 s after a shove, else "0"), read by the prediction and PM_Duck like tfzm
	const char *want = Staggered( pl ) ? "1" : "0";
	char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( pl->edict());
	const char *have = info ? g_engfuncs.pfnInfoKeyValue( info, tf_speed::kZombieStaggerPhysKey ) : "";
	if( have && !strcmp( have, want ))
		return;
	if( want[0] == '0' && ( !have || !have[0] ))
		return;
	g_engfuncs.pfnSetPhysicsKeyValue( pl->edict(), tf_speed::kZombieStaggerPhysKey, want );
}

float SpeedFactor( const CBasePlayer *pl )
{
	const tf_zombie_class::Def *d = ClassOf( pl );
	if( !d || !Living( pl ))
		return 1.0f;
	const float speed = ( SkillActive( pl ) && d->skill.speed > d->runSpeed ) ? d->skill.speed : d->runSpeed;	// P15ci.4: 275 while the sprint runs
	return speed / tf_speed::kBaseMaxSpeed * ( Staggered( pl ) ? tf_speed::kZombieStaggerRunFactor : 1.0f );	// P15ci.8: a fifth for 0.25 s after a shove
}

namespace
{
// P15ci.4: the clock back to Ready (death, Humanize, a new zombie, the map); the end of a running sprint is logged
void ResetSkill( int i, const char *why )
{
	if( i <= 0 || i >= kMaxP )
		return;
	if( g_skillWasActive[i] )
		ALERT( at_console, "TFZOMBIE skill end player=%d why=%s\n", i, why );
	tf_zombie_class::SkillReset( g_skill[i] );
	g_skillWasActive[i] = false;
}

void SetLookModel( CBasePlayer *pl )
{
	SET_MODEL( ENT( pl->pev ), TF_PlayerModelPath( pl ));
	pl->m_iTfModelIndex = pl->pev->modelindex;
	TF_ForcePlayerModelKey( pl );
	if( FBitSet( pl->pev->flags, FL_DUCKING ))	// a model change may reset the box: keep the stance's hull
		UTIL_SetSize( pl->pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX );
	else
		UTIL_SetSize( pl->pev, VEC_HULL_MIN, VEC_HULL_MAX );
}
}

void EndNemesisSprints( const char *why )
{
	for( int i = 1; i < kMaxP && i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		const tf_zombie_class::Def *d = pl ? ClassOf( pl ) : nullptr;
		if( !d || d->skillGravity == 1.0f || !Living( pl ) || !SkillActive( pl ))
			continue;
		ResetSkill( i, why );
		g_gravityWhy = why;
		SyncClassKey( pl );	// the key is back to "2" at once: normal gravity from the next movement frame
		g_gravityWhy = nullptr;
	}
}

bool Zombify( CBasePlayer *pl, tf_zombie_class::ClassId c, int startHealth, const char *why )
{
	const tf_zombie_class::Def *d = tf_zombie_class::Find( c );
	if( !g_matchOn || !pl || !d || !Living( pl ) || pl->m_tfTeam == tf_teams::Team::Unassigned )
		return false;
	// P15cw.4 (replaces Z15): a Classic round's conversion drops the primary and the secondary like a death (each its own box with its rounds and his reserve of its type);
	// grenades, the knife and armour are not dropped. A pin that is out goes back in with the other grenades below (nothing is thrown).
	if( tf_zombie_rules::DropsWeaponsOnZombify( g_kind, tf_zombie_rules::CauseFromWhy( why )))
	{
		const int boxes = pl->TF_DropLoadoutWeapons( why ? why : "" );
		ALERT( at_console, "TFZOMBIE infect-drop player=%d boxes=%d why=%s\n", pl->entindex(), boxes, why ? why : "" );
	}
	// nothing in hand any more: the reload, the zoom and a pulled pin end with the weapon (RemoveAllItems holsters it first); what is left is removed, not dropped
	pl->RemoveAllItems( FALSE );
	if( pl->pev->fov != 0.0f || pl->m_iFOV != 0 )
	{
		pl->pev->fov = pl->m_iFOV = pl->m_iClientFOV = 0;
		MESSAGE_BEGIN( MSG_ONE, gmsgSetFOV, NULL, pl->pev );
			WRITE_BYTE( 0 );
		MESSAGE_END();
	}
	tf_loadout_server::ApplyArmour( pl, tf_loadout_choice::ArmorKind::None );
	pl->pev->armorvalue = 0;
	if( !tf_zombie_mode::MoveToSide( pl, tf_zombie_rules::kZombieTeam, why ))
		return false;
	pl->m_tfZombieClass = (int)c;
	SyncPhysKey( pl );	// the hand model and the speed read the key: it is set before the knife is drawn
	SetLookModel( pl );
	const int hp = tf_zombie_rules::ClampHealth( startHealth );
	pl->pev->max_health = pl->pev->health = (float)hp;
	{
		tf_vip_server::GrantScope grant;	// the knife is the zombie's hand: given by the mode, not by a pick-up
		pl->GiveNamedItem( "weapon_knife" );
	}
	pl->SelectItem( "weapon_knife", tf_weapon_switch::How::Instant );
	const int i = pl->entindex();
	if( i > 0 && i < kMaxP )
	{
		g_heal[i] = tf_zombie_rules::HealClock();
		g_still[i] = tf_ghost_rules::StillTrack();
		g_prevHealth[i] = hp;
		ResetPain( i );
		ResetSkill( i, "zombify" );
	}
	ALERT( at_console, "TFZOMBIE zombify player=%d class=%s health=%d why=%s\n", pl->entindex(), d->code, hp, why ? why : "" );
	SendState( pl, true );
	return true;
}

void Humanize( CBasePlayer *pl, const char *why )
{
	if( !g_matchOn || !pl )
		return;
	const bool wasZombie = IsZombie( pl );
	if( wasZombie )
		ResetSkill( pl->entindex(), "humanize" );
	ResetPain( pl->entindex());	// P15ci.8
	pl->m_tfZombieClass = -1;
	if( (int)pl->m_tfTeam != tf_zombie_rules::kHumanTeam )
		tf_zombie_mode::MoveToSide( pl, tf_zombie_rules::kHumanTeam, why );
	SyncPhysKey( pl );
	if( wasZombie )
	{
		if( Living( pl ))
			SetLookModel( pl );	// a living zombie turned back in place; a dead one gets the model at the respawn
		ALERT( at_console, "TFZOMBIE humanize player=%d reason=%s\n", pl->entindex(), why ? why : "" );
	}
	SendState( pl, true );
}

tf_melee::Def HandDef( const CBasePlayer *pl, const tf_melee::Def &d )
{
	const tf_zombie_class::Def *cls = ClassOf( pl );
	if( !cls )
		return d;
	tf_melee::Def o = d;
	o.slashDamage *= cls->handDamageScale;	// P15cs.1: the nemesis's hand does double damage (70 / 160); every other class 1
	o.stabMaxDamage *= cls->handDamageScale;
	const tf_zombie_class::Def *z = g_handSoundsOk ? cls : nullptr;
	if( !z )
		return o;
	o.slashSound[0] = z->handSlash[0];
	o.slashSound[1] = z->handSlash[1];
	for( int i = 0; i < 4; i++ )
		o.hitSound[i] = z->handHit[i];
	o.wallSound = z->handWall;
	o.stabSound = z->handStab;
	o.deploySound = z->handDeploy;
	return o;
}

bool PainSound( CBasePlayer *pl )
{
	const tf_zombie_class::Def *z = g_hurtSoundsOk ? ClassOf( pl ) : nullptr;
	if( !z )
		return false;
	EMIT_SOUND( ENT( pl->pev ), CHAN_VOICE, z->pain[RANDOM_LONG( 0, 4 )], 1.0f, ATTN_NORM );
	return true;
}

bool DeathSound( CBasePlayer *pl )
{
	const tf_zombie_class::Def *z = g_hurtSoundsOk ? ClassOf( pl ) : nullptr;
	if( !z )
		return false;
	EMIT_SOUND( ENT( pl->pev ), CHAN_VOICE, z->death[RANDOM_LONG( 0, 4 )], 1.0f, ATTN_NORM );
	return true;
}

bool RefusesPickup( const CBasePlayer *pl, const char *what )
{
	if( !IsZombie( pl ))
		return false;
#ifdef TF_DEV_TESTS
	if( tf_ghost_server::DevGrantActive())
		return false;
#endif
	static float s_next = 0.0f;
	if( gpGlobals->time >= s_next || gpGlobals->time < s_next - 5.0f )
	{
		s_next = gpGlobals->time + 1.0f;
		ALERT( at_console, "TFZOMBIE pickup refused player=%d what=%s\n", const_cast<CBasePlayer *>( pl )->entindex(), what ? what : "" );
	}
	return true;
}

bool WeaponBanned( const CBasePlayer *pl, int weaponId )
{
	if( !IsZombie( pl ))
		return false;
#ifdef TF_DEV_TESTS
	if( tf_ghost_server::DevGrantActive())
		return false;
#endif
	const tf_weapon_registry::WeaponEntry *we = tf_weapon_registry::FindById( weaponId );
	return we && we->weaponClass != tf_weapon_registry::WeaponClass::Melee;
}

void SendState( CBasePlayer *pl, bool force )
{
	if( !pl || !pl->edict() || ( pl->pev->flags & FL_FAKECLIENT ))
		return;
	const int i = pl->entindex();
	if( i <= 0 || i >= kMaxP )
		return;
	const int health = ( IsZombie( pl ) && Living( pl )) ? (int)pl->pev->health : -1;
	const bool fresh = g_sentAt[i] >= 0.0f && gpGlobals->time >= g_sentAt[i];
	const bool stale = !fresh || gpGlobals->time - g_sentAt[i] > 3.0f;	// a client that joined later gets the state again within 3 s
	int skillState = 0, skillTenths = 0;	// P15ci.4: the wire state (0 Ready, 1 Active, 2 Cooldown) and the tenths of a second left, counted down by the client
	if( IsZombie( pl ) && Living( pl ))
	{
		const tf_zombie_class::Def *zd = ClassOf( pl );
		tf_zombie_class::SkillTick( g_skill[i], gpGlobals->time, zd->skill );
		skillState = (int)g_skill[i].state;
		const float left = tf_zombie_class::SkillTimeLeft( g_skill[i], gpGlobals->time );
		skillTenths = (int)ceilf( left * 10.0f );
		skillTenths = skillTenths > 255 ? 255 : ( skillTenths < 0 ? 0 : skillTenths );
	}
	const int wirePhase = tf_zombie_rules::WirePhase( RoundLive(), g_phase );
	const int left = wirePhase == 1 ? ( g_countdownLeft > 255 ? 255 : g_countdownLeft ) : 0;
	const int kindWire = (int)g_kind | ( tf_zombie_type_server::MatchType() == tf_zombie_type::ZombieType::Mix ? 4 : 0 );	// P15cs.1: bits 0-1 the round kind (0 Classic, 1 Survivor, 2 Nemesis), bit 2 a Mix match
	const int maxHealth = ( IsZombie( pl ) && Living( pl )) ? tf_zombie_rules::ClampHealth( (int)pl->pev->max_health ) : -1;	// P15cs.1: the HUD sizes its health field by it
	const bool roundChanged = wirePhase != g_sentPhase[i] || left != g_sentLeft[i] || kindWire != g_sentKind[i];
	const bool skillChanged = skillState != g_sentSkill[i];
	if( !force && !stale && !roundChanged && !skillChanged && ( health == g_sentHealth[i] || gpGlobals->time - g_sentAt[i] < 0.1f ))
		return;
	g_sentHealth[i] = health;
	g_sentAt[i] = gpGlobals->time;
	g_sentPhase[i] = wirePhase;
	g_sentLeft[i] = left;
	g_sentKind[i] = kindWire;
	g_sentSkill[i] = skillState;
	if( force || roundChanged )
		ALERT( at_aiconsole, "TFZOMBIE state player=%d phase=%d kind=%d max=%d health=%d\n", i, wirePhase, kindWire & 3, maxHealth, health );
	MESSAGE_BEGIN( MSG_ONE, gmsgTFZombie, NULL, pl->pev );
		WRITE_BYTE( 0 );	// kind: state
		WRITE_BYTE( wirePhase );	// P15ci.3: 0 no live round, 1 countdown, 2 waiting for players, 3 selected
		WRITE_BYTE( left );	// P15ci.3: the whole seconds of countdown left
		WRITE_SHORT( health );
		WRITE_BYTE( skillState );	// P15ci.4: 0 Ready, 1 Active, 2 Cooldown
		WRITE_BYTE( skillTenths );	// P15ci.4: tenths of a second left of the Active or Cooldown state at this moment
		WRITE_BYTE( kindWire & 3 );	// P15cr.4: the round kind, 0 Classic, 1 Survivor
		WRITE_BYTE( ( kindWire >> 2 ) & 1 );	// P15cr.4: type flags, bit 0: the match type is Mix
		WRITE_SHORT( maxHealth );	// P15cs.1: his start health (-1 not a zombie): the HUD health field gets a fifth cell above 9999
	MESSAGE_END();
}

void Frame( void )
{
#ifdef TF_DEV_TESTS
	TF_Zombie_TestFrame();
	TF_Nemesis_TestFrame();
#endif
	RefuseFrame();	// a Zombie match refused for a missing file: the server is stopped or the host sent back to the menu
	if( !g_matchOn )
		return;
	// the server's sv_maxspeed would hold a 250 / 275 u/s zombie down (PM_CheckParamters takes the lower): raise it, once a second, only in a match
	static float s_nextCapCheck = 0.0f;
	if( gpGlobals->time >= s_nextCapCheck )
	{
		s_nextCapCheck = gpGlobals->time + 1.0f;
		const float cur = CVAR_GET_FLOAT( "sv_maxspeed" );
		const float raise = tf_zombie_rules::MaxSpeedCvarRaise( true, cur );
		if( raise > 0.0f )
		{
			CVAR_SET_FLOAT( "sv_maxspeed", raise );
			ALERT( at_console, "TFZOMBIE maxspeed raised from=%g to=%g\n", cur, raise );
		}
	}
	for( int i = 1; i < kMaxP && i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		if( !pl )
			continue;
		const tf_zombie_class::Def *d = ClassOf( pl );
		if( !d || !Living( pl ))
		{
			ResetSkill( i, "gone" );	// P15ci.4: death, Humanize and the round start clear the skill and its cooldown
			g_still[i] = tf_ghost_rules::StillTrack();
			g_heal[i] = tf_zombie_rules::HealClock();
			ResetPain( i );	// P15ci.8
			SendState( pl, false );
			continue;
		}
		{
			// P15cp.3: where and when this zombie last left the ground
			const bool ground = ( pl->pev->flags & FL_ONGROUND ) != 0;
			if( g_wasGround[i] && !ground )
			{
				g_takeoffZ[i] = pl->pev->origin.z + pl->pev->mins.z;
				g_takeoffAt[i] = gpGlobals->time;
			}
			g_wasGround[i] = ground;
		}
		const int hp = (int)pl->pev->health;
		if( hp < g_prevHealth[i] )
			g_lastHurt[i] = gpGlobals->time;	// hurt: the healing starts again
		const bool still = tf_ghost_rules::UpdateStill( g_still[i], RelSpeed2D( pl ), ( pl->pev->flags & FL_ONGROUND ) != 0, gpGlobals->time, -1.0f );
		const float now = gpGlobals->time;
		// P15ci.8: why he does not heal, logged on a change of reason only (hurt, attack or move within the heal delay)
		int why = 0;
		if( g_lastHurt[i] >= 0.0f && now - g_lastHurt[i] < d->heal.delay ) why = 1;
		else if( g_lastAttack[i] >= 0.0f && now - g_lastAttack[i] < d->heal.delay ) why = 2;
		else if( !still ) why = 3;
		if( why != g_blockWhy[i] )
		{
			g_blockWhy[i] = why;
			if( why )
				ALERT( at_aiconsole, "TFZOMBIE heal-block player=%d why=%s\n", i, why == 1 ? "hurt" : ( why == 2 ? "attack" : "move" ));
		}
		const tf_zombie_rules::HealInputs hin = { still, g_lastHurt[i], g_lastAttack[i] };
		const int add = tf_zombie_rules::HealStep( g_heal[i], now, hin, hp, (int)pl->pev->max_health, d->heal );
		if( add > 0 )
		{
			pl->pev->health = (float)tf_zombie_rules::ClampHealth( hp + add );
			if( g_regainOk )
				EMIT_SOUND( ENT( pl->pev ), CHAN_ITEM, d->regainSound, 1.0f, ATTN_NORM );
#ifdef TF_DEV_TESTS
			if( g_healCount[i]++ == 0 )
				g_firstHealAt[i] = gpGlobals->time;
#endif
			ALERT( at_console, "TFZOMBIE heal player=%d +%d health=%d cap=%d\n", i, add, (int)pl->pev->health, tf_zombie_rules::HealCap( (int)pl->pev->max_health, d->heal.capPercent > 0 ? d->heal.capPercent : tf_zombie_rules::kHealCapPercent ));
		}
		g_prevHealth[i] = (int)pl->pev->health;
		const bool low = tf_zombie_rules::IsLowHealth( (int)pl->pev->health, (int)pl->pev->max_health );
		if( low != g_lowLogged[i] )
		{
			g_lowLogged[i] = low;
			ALERT( at_console, "TFZOMBIE lowhp player=%d %s health=%d max=%d\n", i, low ? "on" : "off", (int)pl->pev->health, (int)pl->pev->max_health );
		}
		if( g_staggerLogged[i] && now >= g_staggerUntil[i] )
		{
			g_staggerLogged[i] = false;
			ALERT( at_aiconsole, "TFZOMBIE stagger player=%d off\n", i );
		}
		const bool wasActive = g_skillWasActive[i];
		tf_zombie_class::SkillTick( g_skill[i], gpGlobals->time, d->skill );
		g_skillWasActive[i] = tf_zombie_class::SkillActiveAt( g_skill[i], gpGlobals->time );
		if( wasActive && !g_skillWasActive[i] )
			ALERT( at_console, "TFZOMBIE skill end player=%d why=time\n", i );
		SendState( pl, false );
	}
	SurvivorFrame();	// P15cr.4
}

// ---- P15ci.8 ----
// P15cp.3 (D3.4): the floor falls away 32 u or more within 16 u of his centre in front, behind or to either side: the narrow climb ledge (the facade moulding, the barrel top)
bool OnClimbLedge( CBasePlayer *pl )
{
	if(( pl->pev->flags & FL_ONGROUND ) == 0 )
		return false;
	const float yaw = pl->pev->v_angle.y * 3.14159265f / 180.0f;
	const float fx = cosf( yaw ), fy = sinf( yaw );
	const float dirs[4][2] = { { fx, fy }, { -fx, -fy }, { -fy, fx }, { fy, -fx } };
	const float feetZ = pl->pev->origin.z + pl->pev->mins.z;
	for( int d = 0; d < 4; d++ )
	{
		const Vector start( pl->pev->origin.x + dirs[d][0] * tf_knockback::kNarrowLedgeU, pl->pev->origin.y + dirs[d][1] * tf_knockback::kNarrowLedgeU, feetZ + 4.0f );
		TraceResult tr;
		UTIL_TraceLine( start, start - Vector( 0, 0, 72.0f ), ignore_monsters, pl->edict(), &tr );
		const float drop = tr.fStartSolid ? 0.0f : tr.flFraction * 72.0f - 4.0f;		// from his feet level down to the floor there (no floor: the whole probe)
		const float floorBeside = drop >= tf_knockback::kLedgeDropU ? 0.0f : tf_knockback::kNarrowLedgeU;
		if( tf_knockback::OnNarrowLedge( true, floorBeside, drop ))
			return true;
	}
	return false;
}

bool Shove( CBasePlayer *victim, entvars_t *inflictor, entvars_t *attacker, tf_damage_kind::Kind k, float damage )
{
	const int i = victim ? victim->entindex() : 0;
	if( !g_matchOn || i <= 0 || i >= kMaxP || !inflictor || !attacker || !IsZombie( victim ) || !Living( victim ))
		return false;
	if( !RoundLive() || g_phase != tf_zombie_rules::ZPhase::Live )	// the first zombies are picked
		return false;
	CBaseEntity *who = CBaseEntity::Instance( attacker );
	if( !who || !who->IsPlayer() || who == (CBaseEntity *)victim )
		return false;
	CBasePlayer *human = (CBasePlayer *)who;
	if( !IsHuman( human ) || !Living( human ))
		return false;
	if( !tf_bot_climb::P3Legacy())
	{
		// P15cp.3 (Q3.1 = b, human 2026-12-28): a zombie in the air on a climb or on a narrow climb ledge is never shoved (the damage still applies, the interval does not start)
		const bool ground = ( victim->pev->flags & FL_ONGROUND ) != 0;
		const float rise = victim->pev->origin.z + victim->pev->mins.z - g_takeoffZ[i];
		const bool air = tf_knockback::InAirOnClimb( ground, rise, gpGlobals->time - g_takeoffAt[i] );
		const bool ledge = !air && OnClimbLedge( victim );
		if( !tf_knockback::ShoveAllowedClimbing( air, ledge ))
		{
			ALERT( at_aiconsole, "TFZOMBIE shove-skip player=%d why=%s\n", i, air ? "air-climb" : "ledge" );
			return false;
		}
	}
	const Vector src = k == tf_damage_kind::Kind::Explosion ? inflictor->origin : attacker->origin;	// from the blast for a grenade
	float ax = victim->pev->origin.x - src.x, ay = victim->pev->origin.y - src.y;
	if( ax * ax + ay * ay < 1.0f )	// on top of the source: along the attacker's view
	{
		ax = cosf( attacker->v_angle.y * 3.14159265f / 180.0f );
		ay = sinf( attacker->v_angle.y * 3.14159265f / 180.0f );
	}
	const Vector v = victim->GetAbsVelocity();
	const tf_zombie_class::Def *cls = ClassOf( victim );
	tf_knockback::ShoveIn in = { k, damage, v.x, v.y, ax, ay, gpGlobals->time, g_lastShove[i] };
	in.strength = cls->shoveScale;	// P15cs.1 / P15cw.1: a nemesis is shoved at 80 % strength and never staggered
	in.stagger = cls->staggers;
	if( k == tf_damage_kind::Kind::Bullet && human->m_pActiveItem )	// P15cw.1: the gun kind of the attacker's weapon (None when it is not a gun of the table)
	{
		const tf_magazines::Row *row = tf_magazines::Find( STRING( human->m_pActiveItem->pev->classname ));
		if( row )
			in.gun = row->kind;
	}
	const tf_knockback::ShoveOut out = tf_knockback::ZombieShove( in );
	if( !out.shoved )
		return false;
	victim->SetAbsVelocity( Vector( out.vx, out.vy, v.z ));	// the vertical speed is never changed
	g_lastShove[i] = gpGlobals->time;
	g_staggerUntil[i] = out.staggerUntil;
	g_staggerLogged[i] = cls->staggers;
	SyncPhysKey( victim );	// "1" now, not at the next PostThink
	ALERT( at_aiconsole, "TFZOMBIE shove victim=%d attacker=%d kind=%s dmg=%.1f push=%.1f before=%.1f,%.1f,%.1f after=%.1f,%.1f,%.1f scale=%.2f stagger=%d\n", i, human->entindex(), tf_damage_kind::Name( k ), damage, out.push,
		v.x, v.y, v.z, out.vx, out.vy, v.z, cls->shoveScale, cls->staggers ? 1 : 0, tf_magazines::KindName( in.gun ));
	if( cls->staggers )
		ALERT( at_aiconsole, "TFZOMBIE stagger player=%d on\n", i );
	return true;
}

void SinceHurtShove( const CBasePlayer *pl, float &sinceHurt, float &sinceShove )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	const bool ok = i > 0 && i < kMaxP;
	sinceHurt = ( ok && g_lastHurt[i] >= 0.0f ) ? gpGlobals->time - g_lastHurt[i] : 1.0e9f;
	sinceShove = ( ok && g_lastShove[i] >= 0.0f ) ? gpGlobals->time - g_lastShove[i] : 1.0e9f;
}

void NoteDamage( CBasePlayer *victim, float damage )
{
	const int i = victim ? victim->entindex() : 0;
	if( !g_matchOn || i <= 0 || i >= kMaxP || !( damage > 0.0f ) || !IsZombie( victim ) || !Living( victim ) || FBitSet( victim->pev->flags, FL_GODMODE ))
		return;
	g_lastHurt[i] = gpGlobals->time;
}

void OnStrike( CBasePlayer *pl )
{
	const int i = pl ? pl->entindex() : 0;
	if( !g_matchOn || i <= 0 || i >= kMaxP || !IsZombie( pl ) || !Living( pl ))
		return;
	g_lastAttack[i] = gpGlobals->time;
}

bool LowHealthFor( const CBasePlayer *target, const CBasePlayer *viewer )
{
	if( !g_matchOn || !target )
		return false;
	const bool zombie = IsZombie( target ) && Living( target );
	const int team = viewer ? (int)viewer->m_tfTeam : 0;
	return tf_zombie_rules::LowHealthBlinkShown( true, zombie, (int)target->pev->health, (int)target->pev->max_health, team, target == viewer );
}

// ---- P15ci.4 ----
namespace
{
const char *ResultName( tf_zombie_class::SkillResult r )
{
	switch( r )
	{
	case tf_zombie_class::SkillResult::Started: return "started";
	case tf_zombie_class::SkillResult::NotReady: return "not-ready";
	case tf_zombie_class::SkillResult::NoHealth: return "no-health";
	default: return "no-skill";
	}
}

// a short refusal on the zombie's screen (and a click on his client): at most twice a second
void SendCue( CBasePlayer *pl, int cue )
{
	const int i = pl->entindex();
	if( !pl->edict() || ( pl->pev->flags & FL_FAKECLIENT ) || i <= 0 || i >= kMaxP )
		return;
	if( g_cueAt[i] >= 0.0f && gpGlobals->time >= g_cueAt[i] && gpGlobals->time - g_cueAt[i] < 0.5f )
		return;
	g_cueAt[i] = gpGlobals->time;
	MESSAGE_BEGIN( MSG_ONE, gmsgTFZombie, NULL, pl->pev );
		WRITE_BYTE( 1 );	// kind: cue
		WRITE_BYTE( cue );	// 1 not ready, 2 not enough health
	MESSAGE_END();
}
}

tf_zombie_class::SkillResult TryUseSkill( CBasePlayer *pl )
{
	const tf_zombie_class::Def *d = ClassOf( pl );
	const int i = pl ? pl->entindex() : 0;
	if( !d || !Living( pl ) || i <= 0 || i >= kMaxP )
		return tf_zombie_class::SkillResult::NoSkill;
	const bool live = RoundLive() && g_phase == tf_zombie_rules::ZPhase::Live;	// no skill before the selection or after the round ended
	const int health = (int)pl->pev->health;
	const tf_zombie_class::SkillResult r = live ? tf_zombie_class::SkillTry( g_skill[i], gpGlobals->time, health, d->skill ) : tf_zombie_class::SkillResult::NotReady;
	if( r == tf_zombie_class::SkillResult::Started )
	{
		if( d->skill.healthCost > 0 )	// P15cr.1: the Classic sprint is free; a row with a cost still pays at once (D4.4)
		{
			pl->pev->health -= (float)d->skill.healthCost;	// health was above the cost, so he keeps at least 1
			g_lastHurt[i] = gpGlobals->time;	// the payment counts as hurt: no healing for 3 s
			g_prevHealth[i] = (int)pl->pev->health;
		}
		g_skillWasActive[i] = true;
		if( g_skillSoundOk )
			EMIT_SOUND( ENT( pl->pev ), CHAN_BODY, d->skillSound, 1.0f, ATTN_NORM );
		SyncPhysKey( pl );	// "1s" now, not at the next PostThink
		SendState( pl, true );
	}
	else if( r == tf_zombie_class::SkillResult::NotReady || r == tf_zombie_class::SkillResult::NoHealth )
		SendCue( pl, r == tf_zombie_class::SkillResult::NotReady ? 1 : 2 );
	ALERT( at_console, "TFZOMBIE skill player=%d class=%s result=%s health=%d cost=%d\n", i, d->code, ResultName( r ), (int)pl->pev->health, d->skill.healthCost );
	return r;
}

bool SkillActive( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return i > 0 && i < kMaxP && ClassOf( pl ) && Living( pl ) && tf_zombie_class::SkillActiveAt( g_skill[i], gpGlobals->time );
}

bool SkillReady( const CBasePlayer *pl )
{
	const tf_zombie_class::Def *d = ClassOf( pl );
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	if( !d || !Living( pl ) || i <= 0 || i >= kMaxP )
		return false;
	tf_zombie_class::SkillClock c = g_skill[i];	// a copy ticked to now: asking never changes the clock
	tf_zombie_class::SkillTick( c, gpGlobals->time, d->skill );
	return c.state == tf_zombie_class::SkillState::Ready;
}

void OnButtons( CBasePlayer *pl )
{
	const int i = pl ? pl->entindex() : 0;
	if( !g_matchOn || i <= 0 || i >= kMaxP )
		return;
	const bool down = ( pl->pev->button & IN_ALT1 ) != 0;
	const bool press = down && !g_altDown[i];
	g_altDown[i] = down;
	if( press && IsZombie( pl ) && Living( pl ))
		TryUseSkill( pl );
}

// ---- P15ci.3 ----
void SetRound( bool live, tf_zombie_rules::ZPhase phase, int countdownLeft )
{
	g_roundLive = live;
	g_phase = phase;
	g_countdownLeft = countdownLeft < 0 ? 0 : countdownLeft;
}

bool RoundLive( void )
{
	return g_matchOn && g_roundLive && tf_zombie_mode::LivePhase();	// the mode's own phase too: a voided round is not live although nobody published it
}

tf_zombie_rules::ZPhase Phase( void )
{
	return g_phase;
}

int CountdownLeft( void )
{
	return g_phase == tf_zombie_rules::ZPhase::Countdown ? g_countdownLeft : 0;
}

bool PlayCountdown( int secondsLeft )
{
	const char *snd = tf_zombie_rules::CountdownSoundFor( secondsLeft );
	const bool played = PlayEverywhere( snd );
	ALERT( at_console, "TFZOMBIE countdown n=%d sound=%s\n", secondsLeft, snd ? ( played ? snd : "missing" ) : "none" );
	return played;
}

void PlayAppear( void )
{
	const char *snd = tf_zombie_rules::AppearSound( RANDOM_LONG( 0, tf_zombie_rules::kAppearSoundCount - 1 ));
	const bool played = PlayEverywhere( snd );
	ALERT( at_console, "TFZOMBIE appear sound=%s\n", played ? snd : "none" );
}

void PlayWin( bool zombiesWin )
{
	const char *snd = tf_zombie_rules::WinSound( zombiesWin );
	const bool played = PlayEverywhere( snd );
	ALERT( at_console, "TFZOMBIE win sound=%s\n", played ? snd : "none" );
}

int SelectFirstZombies( const int *candidates, int n, const int *previous, int nPrevious, int *picked, int maxPicked, int forced )
{
	const tf_zombie_class::Def *cls = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	if( !g_matchOn || !cls || !candidates || !picked || n < tf_zombie_rules::kMinPlayersToStart )
		return 0;
	int count = tf_zombie_rules::FirstZombieCount( n );
	if( count > maxPicked )
		count = maxPicked;
	int ids[tf_zombie_rules::kMaxFirstZombies];
	int k = 0;
	if( forced > 0 )	// test build (tf_dev_zombie_pick): this player is the first zombie
		for( int i = 0; i < n && k < 1; i++ )
			if( candidates[i] == forced )
				ids[k++] = forced;
	int rest[64], nRest = 0;
	for( int i = 0; i < n && nRest < 64; i++ )
		if( k == 0 || candidates[i] != ids[0] )
			rest[nRest++] = candidates[i];
	float rolls[tf_zombie_rules::kMaxFirstZombies];
	for( int i = 0; i < tf_zombie_rules::kMaxFirstZombies; i++ )
		rolls[i] = RANDOM_FLOAT( 0.0f, 0.9999f );
	k += tf_zombie_rules::PickFirstZombies( rest, nRest, count - k, previous, nPrevious, rolls, ids + k );
	int made = 0;
	char list[96] = "";
	for( int j = 0; j < k; j++ )
	{
		CBasePlayer *pl = PlayerAt( ids[j] );
		if( !pl )
			continue;
		const int hp = tf_zombie_rules::FirstZombieHealth( cls->health, cls->firstBonusPerPlayer, cls->firstHealthMax, n, j );
		if( Zombify( pl, tf_zombie_class::ClassId::Classic, hp, "first" ))
		{
			picked[made++] = ids[j];
			size_t len = strlen( list );
			snprintf( list + len, sizeof( list ) - len, "%s%d", len ? "," : "", ids[j] );
		}
	}
	ALERT( at_console, "TFZOMBIE select living=%d count=%d picked=%s\n", n, count, list );
	return made;
}

bool WouldInfect( const CBasePlayer *attacker, const CBaseEntity *target )
{
	if( !g_matchOn || !attacker || !target || !const_cast<CBaseEntity *>( target )->IsPlayer())
		return false;
	const CBasePlayer *victim = static_cast<const CBasePlayer *>( target );
	const bool live = RoundLive() && g_phase == tf_zombie_rules::ZPhase::Live;
	return tf_survivor_rules::InfectsOnHit( g_kind, live, IsZombie( attacker ) && Living( attacker ), IsHuman( victim ) && Living( victim ));
}

MeleeHit OnMeleeHit( CBasePlayer *attacker, CBaseEntity *target, bool stab )
{
	if( !WouldInfect( attacker, target ))
		return MeleeHit::NotHandled;
	return Infect( attacker, static_cast<CBasePlayer *>( target ), stab ) ? MeleeHit::Handled : MeleeHit::NotHandled;
}

bool Infect( CBasePlayer *attacker, CBasePlayer *victim, bool stab )
{
	const tf_zombie_class::Def *cls = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	if( !g_matchOn || !attacker || !victim || !cls || !IsHuman( victim ) || !Living( victim ))
		return false;
	const float armour = victim->pev->armorvalue;	// Z14: armour never prevents it, and is not touched before
	if( !Zombify( victim, tf_zombie_class::ClassId::Classic, cls->health, "infect" ))
		return false;
	ALERT( at_console, "TFZOMBIE infect attacker=%d victim=%d armour=%.0f kind=%s\n", attacker->entindex(), victim->entindex(), armour, stab ? "stab" : "slash" );
	tf_bot_zombie_server::OnInfected( victim );	// P15ci.5 (Z28): a bot counts the round it was infected in
	// the infected cry is his own voice (the engine plays it at his position: he and everybody near hear it), the appear sound is heard everywhere
	if( const char *cry = tf_zombie_rules::InfectedSound( RANDOM_LONG( 0, tf_zombie_rules::kInfectedSoundCount - 1 )); cry && SoundInstalled( cry ))
		EMIT_SOUND( ENT( victim->pev ), CHAN_VOICE, cry, 1.0f, ATTN_NORM );
	PlayAppear();
	// the kill feed: infector -> victim with the hand icon, no death
	MESSAGE_BEGIN( MSG_ALL, gmsgDeathMsg );
		WRITE_BYTE( attacker->entindex());
		WRITE_BYTE( victim->entindex());
		WRITE_STRING( "zombie_infect" );
	MESSAGE_END();
	UTIL_LogPrintf( "\"%s<%i><%s><%i>\" infected \"%s<%i><%s><%i>\"\n", STRING( attacker->pev->netname ), GETPLAYERUSERID( attacker->edict()), GETPLAYERAUTHID( attacker->edict()), GETPLAYERUSERID( attacker->edict()),
		STRING( victim->pev->netname ), GETPLAYERUSERID( victim->edict()), GETPLAYERAUTHID( victim->edict()), GETPLAYERUSERID( victim->edict()));
	attacker->AddPoints( 1, TRUE );	// Z16: +1 frag, the victim has no death
	tf_zombie_mode::CheckRound();	// D3.7: the last human infected ends the round in this frame
	tf_bot_chat_server::OnInfected( attacker, victim );	// P15co.5: a zombie bot may taunt
	return true;
}

bool NoteGrenadeDamage( const CBasePlayer *victim, const CBaseEntity *attacker, tf_damage_kind::Kind k, float damage )
{
	if( !IsZombie( victim ) || !attacker || !const_cast<CBaseEntity *>( attacker )->IsPlayer() || !IsHuman( static_cast<const CBasePlayer *>( attacker )))
		return false;
	if( k != tf_damage_kind::Kind::Explosion && k != tf_damage_kind::Kind::Concussion )
		return false;
	ALERT( at_console, "TFZOMBIE grenade victim=%d kind=%s dmg=%.1f\n", const_cast<CBasePlayer *>( victim )->entindex(), k == tf_damage_kind::Kind::Explosion ? "frag" : "flash", damage );
	return true;
}

// ---- P15cr.4: the Survivor round ----
void BeginRound( tf_zombie_type::RoundKind k )
{
	g_kind = g_matchOn ? k : tf_zombie_type::RoundKind::Classic;
	memset( g_survivorUser, 0, sizeof( g_survivorUser ));
	if( !g_matchOn )
		return;
	for( int i = 1; i < kMaxP && i <= gpGlobals->maxClients; i++ )
		if( CBasePlayer *pl = PlayerAt( i ))
			SendState( pl, true );
}

tf_zombie_type::RoundKind RoundKind( void )
{
	return g_kind;
}

bool IsSurvivor( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return g_matchOn && g_kind == tf_zombie_type::RoundKind::Survivor && i > 0 && i < kMaxP && g_survivorUser[i] != 0 && GETPLAYERUSERID( const_cast<CBasePlayer *>( pl )->edict()) == g_survivorUser[i]
		&& IsHuman( pl ) && Living( pl ) && RoundLive() && g_phase == tf_zombie_rules::ZPhase::Live;
}

int SelectSurvivors( const int *candidates, int n, const int *previous, int nPrevious, int *picked, int maxPicked, int forced )
{
	const tf_zombie_class::Def *cls = tf_zombie_class::Find( tf_zombie_class::ClassId::Classic );
	if( !g_matchOn || !cls || !candidates || !picked || n < tf_zombie_rules::kMinPlayersToStart )
		return 0;
	int count = tf_survivor_rules::SurvivorCount( n );
	if( count > maxPicked )
		count = maxPicked;
	int ids[tf_zombie_rules::kMaxFirstZombies];
	int k = 0;
	if( forced > 0 )	// test build (tf_dev_survivor_pick): this player is a survivor
		for( int i = 0; i < n && k < 1; i++ )
			if( candidates[i] == forced )
				ids[k++] = forced;
	int rest[64], nRest = 0;
	for( int i = 0; i < n && nRest < 64; i++ )
		if( k == 0 || candidates[i] != ids[0] )
			rest[nRest++] = candidates[i];
	float rolls[tf_zombie_rules::kMaxFirstZombies];
	for( int i = 0; i < tf_zombie_rules::kMaxFirstZombies; i++ )
		rolls[i] = RANDOM_FLOAT( 0.0f, 0.9999f );
	k += tf_survivor_rules::PickSurvivors( rest, nRest, count - k, previous, nPrevious, rolls, ids + k );
	char list[96] = "";
	int made = 0;
	for( int j = 0; j < k; j++ )
	{
		if( CBasePlayer *sp = PlayerAt( ids[j] ))
			g_survivorUser[ids[j]] = GETPLAYERUSERID( sp->edict());
		picked[made++] = ids[j];
		const size_t len = strlen( list );
		snprintf( list + len, sizeof( list ) - len, "%s%d", len ? "," : "", ids[j] );
	}
	// everybody else becomes a zombie in place with the class health
	int zombies = 0;
	for( int i = 0; i < n; i++ )
	{
		bool survivor = false;
		for( int j = 0; j < made; j++ )
			survivor = survivor || candidates[i] == picked[j];
		if( survivor )
			continue;
		if( CBasePlayer *pl = PlayerAt( candidates[i] ))
			if( Zombify( pl, tf_zombie_class::ClassId::Classic, cls->health, "survivor-round" ))
				zombies++;
	}
	ALERT( at_console, "TFZOMBIE survivor-select living=%d count=%d survivors=%s zombies=%d\n", n, count, list, zombies );
	return made;
}

// ---- P15cs.1: the Nemesis round ----
bool IsNemesis( const CBasePlayer *pl )
{
	const tf_zombie_class::Def *d = ClassOf( pl );
	return d && d->id == tf_zombie_class::ClassId::Nemesis && Living( pl );
}

#ifdef TF_DEV_TESTS
static int g_devPickLiving = 0, g_devPickMade = 0;
int DevLastNemesisPick( int &made )
{
	made = g_devPickMade;
	return g_devPickLiving;
}
#endif

int SelectNemeses( const int *candidates, int n, const int *previous, int nPrevious, int *picked, int maxPicked, int forced )
{
	const tf_zombie_class::Def *cls = tf_zombie_class::Find( tf_zombie_class::ClassId::Nemesis );
	if( !g_matchOn || !cls || !candidates || !picked || n < tf_zombie_rules::kMinPlayersToStart )
		return 0;
	int count = tf_nemesis_rules::NemesisCount( n );
	if( count > maxPicked )
		count = maxPicked;
	int ids[tf_zombie_rules::kMaxFirstZombies];
	int k = 0;
	if( forced > 0 )	// test build (tf_dev_nemesis_pick): this player is a nemesis
		for( int i = 0; i < n && k < 1; i++ )
			if( candidates[i] == forced )
				ids[k++] = forced;
	int rest[64], nRest = 0;
	for( int i = 0; i < n && nRest < 64; i++ )
		if( k == 0 || candidates[i] != ids[0] )
			rest[nRest++] = candidates[i];
	float rolls[tf_zombie_rules::kMaxFirstZombies];
	for( int i = 0; i < tf_zombie_rules::kMaxFirstZombies; i++ )
		rolls[i] = RANDOM_FLOAT( 0.0f, 0.9999f );
	k += tf_nemesis_rules::PickNemeses( rest, nRest, count - k, previous, nPrevious, rolls, ids + k );
	char list[96] = "";
	int made = 0;
	for( int j = 0; j < k; j++ )
	{
		CBasePlayer *pl = PlayerAt( ids[j] );
		if( !pl || !Zombify( pl, tf_zombie_class::ClassId::Nemesis, cls->health, "nemesis" ))
			continue;
		picked[made++] = ids[j];
		const size_t len = strlen( list );
		snprintf( list + len, sizeof( list ) - len, "%s%d", len ? "," : "", ids[j] );
	}
#ifdef TF_DEV_TESTS
	g_devPickLiving = n;
	g_devPickMade = made;
#endif
	ALERT( at_console, "TFZOMBIE nemesis-select living=%d count=%d nemeses=%s humans=%d\n", n, count, list, n - made );
	return made;
}

const char *KillIconFor( const CBasePlayer *killer )
{
	return tf_survivor_rules::KillIcon( IsZombie( killer ) && Living( killer ));
}

void SurvivorFrame( void )
{
	for( int i = 1; i < kMaxP && i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pl = PlayerAt( i );
		if( !pl || !pl->edict())
			continue;
		const bool survivor = IsSurvivor( pl );
		const char *want = survivor ? "1" : "0";
		char *info = (char *)g_engfuncs.pfnGetPhysicsInfoString( pl->edict());
		const char *have = info ? g_engfuncs.pfnInfoKeyValue( info, tf_survivor_rules::kUnlimitedPhysKey ) : "";
		if( !( have && !strcmp( have, want )) && !( !survivor && ( !have || !have[0] )))
		{
			g_engfuncs.pfnSetPhysicsKeyValue( pl->edict(), tf_survivor_rules::kUnlimitedPhysKey, want );
			ALERT( at_aiconsole, "TFZOMBIE survivor-key player=%d value=%s\n", i, want );
		}
		if( !survivor )
			continue;
		// a gun picked up empty can still reload: at least one full load of its ammo type
		for( int s = 0; s < MAX_ITEM_TYPES; s++ )
			for( CBasePlayerItem *it = pl->m_rgpPlayerItems[s]; it; it = it->m_pNext )
			{
				CBasePlayerWeapon *w = dynamic_cast<CBasePlayerWeapon *>( it->GetWeaponPtr());
				CBasePlayerGun *gun = ( w && w->m_pWeaponContext ) ? w->m_pWeaponContext->AsGun() : nullptr;
				if( !gun )
					continue;
				const int floorRounds = tf_survivor_rules::ReserveFloor( gun->FullLoad());
				if( gun->ReserveAmmo() < floorRounds )
					gun->SetReserveAmmo( floorRounds );
			}
	}
}

#ifdef TF_DEV_TESTS
float DevSkillTimeLeft( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < kMaxP ) ? tf_zombie_class::SkillTimeLeft( g_skill[i], gpGlobals->time ) : 0.0f;
}

int DevHealCount( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < kMaxP ) ? g_healCount[i] : 0;
}

float DevFirstHealAt( const CBasePlayer *pl )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	return ( i > 0 && i < kMaxP ) ? g_firstHealAt[i] : -1.0f;
}

void DevClocks( const CBasePlayer *pl, float &lastHurt, float &lastAttack, float &lastShove )
{
	const int i = pl ? const_cast<CBasePlayer *>( pl )->entindex() : 0;
	const bool ok = i > 0 && i < kMaxP;
	lastHurt = ok ? g_lastHurt[i] : -1.0f;
	lastAttack = ok ? g_lastAttack[i] : -1.0f;
	lastShove = ok ? g_lastShove[i] : -1.0f;
}

void DevFakeTakeoff( CBasePlayer *pl, float riseU, float agoS )
{
	const int i = pl ? pl->entindex() : 0;
	if( i <= 0 || i >= kMaxP )
		return;
	g_takeoffZ[i] = pl->pev->origin.z + pl->pev->mins.z - riseU;		// his feet are riseU above where he left the ground
	g_takeoffAt[i] = gpGlobals->time - agoS;
}

void DevResetHeal( CBasePlayer *pl )
{
	const int i = pl ? pl->entindex() : 0;
	if( i <= 0 || i >= kMaxP )
		return;
	g_heal[i] = tf_zombie_rules::HealClock();
	g_still[i] = tf_ghost_rules::StillTrack();
	g_healCount[i] = 0;
	g_firstHealAt[i] = -1.0f;
	ResetPain( i );
	g_prevHealth[i] = (int)pl->pev->health;
}
#endif
}
