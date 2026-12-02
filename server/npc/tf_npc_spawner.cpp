/*
tf_npc_spawner.cpp - Tactical Force P14c: where and when NPCs appear (see tf_npc_spawner.h)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#include "npc/tf_npc_spawner.h"
#include "npc/tf_npc_corpse.h"
#include "npc/npc_human.h"
#include "npc/npc_player.h"
#include "npc/tf_npc_player.h"
#include "npc/tf_npc_types.h"
#include "npc/tf_npc_loadout.h"
#include "npc/tf_npc_spawn_rule.h"
#include "gamerules.h"
#include "tf_build.h"
#include "nav/tf_nav_world.h"
#include "npc/tf_npc_goto.h"
#include "npc/tf_npc_break.h"
#include "npc/tf_npc_break_server.h"
#include "player.h"
#include <stdlib.h>
#include <string.h>

// Server settings (both builds). tf_npc_debug is registered by the test build only (an unregistered cvar_t keeps value 0).
static cvar_t tf_npc_cvar = { "tf_npc", "1", FCVAR_SERVER };
static cvar_t tf_npc_test_count = { "tf_npc_test_count", "4", FCVAR_SERVER };
static cvar_t tf_npc_test_respawn = { "tf_npc_test_respawn", "0", FCVAR_SERVER };
static cvar_t tf_npc_test_zombies = { "tf_npc_test_zombies", "0", FCVAR_SERVER };	// P14r, test build only (an unregistered cvar_t keeps 0): zombies the test spawner adds after the Black Ops
static cvar_t tf_npc_debug = { "tf_npc_debug", "0", FCVAR_SERVER };
static cvar_t tf_npc_reaction = { "tf_npc_reaction", "1", FCVAR_SERVER };	// P14d: scale of the NPC reaction times (both builds)
static cvar_t tf_npc_test_mission = { "tf_npc_test_mission", "3", FCVAR_SERVER };	// P14f: mission of the spawned NPCs (3 = Hunt | Patrol)
static cvar_t tf_npc_defend_radius = { "tf_npc_defend_radius", "512", FCVAR_SERVER };
static cvar_t tf_npc_hunt_after = { "tf_npc_hunt_after", "20", FCVAR_SERVER };
static cvar_t tf_npc_sniper_sight = { "tf_npc_sniper_sight", "4096", FCVAR_SERVER };
static cvar_t tf_npc_break_cvar = { "tf_npc_break", "1", FCVAR_SERVER };	// P14g: 0 = NPCs never shoot an obstacle (both builds)
static cvar_t tf_npc_break_chance = { "tf_npc_break_chance", "30", FCVAR_SERVER };
static cvar_t tf_npc_break_max_health = { "tf_npc_break_max_health", "300", FCVAR_SERVER };
static cvar_t tf_npc_break_giveup = { "tf_npc_break_giveup", "15", FCVAR_SERVER };
static cvar_t tf_npc_corpse_time = { "tf_npc_corpse_time", "15", FCVAR_SERVER };	// P14h: seconds from the end of the death animation to the removal of the corpse, 0 = keep (both builds)
static cvar_t tf_npc_show_mission = { "tf_npc_show_mission", "0", FCVAR_SERVER };	// test build only
static cvar_t tf_npc_run_rate_min = { "tf_npc_run_rate_min", "", FCVAR_SERVER };	// P14n, test build only: overrides the type row's run floor when set (empty = the row)
static cvar_t tf_npc_fire_legs = { "tf_npc_fire_legs", "", FCVAR_SERVER };		// P14n, test build only: overrides the legs sequence (a name, or "none"; empty = the row)
static cvar_t tf_npc_force_pitch = { "tf_npc_force_pitch", "", FCVAR_SERVER };	// P14n, test build only: forces the aim pitch of every NPC (degrees, + = down; empty = the enemy)
static cvar_t tf_npc_corpse_ground = { "tf_npc_corpse_ground", "1", FCVAR_SERVER };	// P14o, test build only: 0 = the old behaviour (before / after evidence)
static cvar_t tf_npc_force_death = { "tf_npc_force_death", "0", FCVAR_SERVER };	// P14o, test build only: the death activity of every NPC (36 diesimple, 37 dieback1 / diebackwards, 38 dieforward, 66 dieheadshot, 68 diegutshot); 0 = by the hit
static Vector g_lastCorpse;
static bool g_haveCorpse = false;
static cvar_t tf_dev_npc_head = { "tf_dev_npc_head", "-1", FCVAR_SERVER };	// test build only (P14j)
static cvar_t tf_npc_patrol_run = { "tf_npc_patrol_run", "0", FCVAR_SERVER };	// test build only
static cvar_t tf_npc_attack = { "tf_npc_attack", "1", FCVAR_SERVER };	// P14d: test build only; 0 = the NPCs patrol and never fire

namespace
{
constexpr int kMaxSpots = 64, kMaxNpcs = 16;

// The player spawn class the rules do not use (P14c Q3 / acceptance 4)
class PlayerSpawnSwapSource : public INpcSpawnSource
{
public:
	int Collect( CBaseEntity **out, int max ) override
	{
		const char *cls = tf_npc_spawn_rule::TestSpawnClass( g_pGameRules && g_pGameRules->IsDeathmatch() );
		int n = 0;
		CBaseEntity *e = nullptr;
		while( n < max && ( e = UTIL_FindEntityByClassname( e, cls )) != nullptr )
			out[n++] = e;
		return n;
	}
	const char *Name( void ) const override { return "player-spawn-swap"; }
};

// the spot origin is a player hull centre; an NPC stands on its feet
Vector FeetOf( const Vector &spotOrigin ) { return spotOrigin - Vector( 0, 0, 35 ); }

bool SpotFree( const Vector &feet )
{
	TraceResult tr;
	UTIL_TraceHull( feet + Vector( 0, 0, 37 ), feet + Vector( 0, 0, 37 ), dont_ignore_monsters, human_hull, nullptr, &tr );	// the human hull is centred 36 u above the feet
	return !tr.fStartSolid && !tr.fAllSolid;
}

#ifdef TF_DEV_TESTS
// tf_npc_spawn: the first place near want (feet) where a standing hull fits, stepping back along -forward and sideways along right in 40 u
// steps (a hull is 32 u wide), and up one stair step (18 u) on uneven ground. false = nothing free within 200 u.
bool FreeFeetNear( const Vector &want, const Vector &forward, const Vector &right, Vector &out )
{
	static const float kSide[] = { 0.0f, 40.0f, -40.0f, 80.0f, -80.0f };
	for( int back = 0; back <= 5; back++ )
		for( float side : kSide )
			for( float up = 0.0f; up <= 18.0f; up += 18.0f )
			{
				const Vector p = want - forward * ( 40.0f * back ) + right * side + Vector( 0, 0, up );
				if( SpotFree( p ))
				{
					out = p;
					return true;
				}
			}
	return false;
}
#endif

bool ModelPresentImpl( const char *model )
{
	int cmp;
	return g_engfuncs.pfnCompareFileTime( (char *)model, (char *)model, &cmp ) != 0;
}

}	// anonymous namespace (the entity class below is global: the datadesc and link macros need it)

// the spawner: one think entity per level; saved in single-player with its "done" flag so a load does not spawn a second wave
class CNpcSpawnerEntity : public CBaseEntity
{
	DECLARE_CLASS( CNpcSpawnerEntity, CBaseEntity );
public:
	void Spawn( void ) override
	{
		pev->effects |= EF_NODRAW;
		pev->solid = SOLID_NOT;
		pev->movetype = MOVETYPE_NONE;
		SetThink( &CNpcSpawnerEntity::SpawnThink );
		SetNextThink( 1.0f );
	}
	int ObjectCaps( void ) override { return CBaseEntity::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }

	void SpawnThink( void )
	{
		if( m_fDone )
		{
			Poll();
			return;
		}
		m_fDone = true;
		PopulateAll();
		SetThink( &CNpcSpawnerEntity::Poll );
		SetNextThink( 1.0f );
	}

	void Poll( void )
	{
		SetNextThink( 1.0f );
		const float respawn = tf_npc_test_respawn.value;
		if( !( respawn > 0.0f ) || !tf_npc_spawner::Enabled())
			return;
		for( int i = 0; i < kMaxNpcs; i++ )
		{
			if( !m_fUsed[i] )
				continue;
			CBaseEntity *e = m_hNpc[i];
			const bool dead = !e || e->pev->deadflag != DEAD_NO;
			if( !dead )
				continue;
			if( m_flDeadAt[i] == 0.0f )
				m_flDeadAt[i] = gpGlobals->time;
			else if( gpGlobals->time - m_flDeadAt[i] >= respawn )
			{
				m_flDeadAt[i] = 0.0f;
				m_fUsed[i] = false;
				m_hNpc[i] = nullptr;
				CBaseEntity *spots[kMaxSpots];
				PlayerSpawnSwapSource src;
				const int n = src.Collect( spots, kMaxSpots );
				if( n > 0 )
					for( int tries = 0; tries < 8; tries++ )
					{
						CBaseEntity *spot = spots[RANDOM_LONG( 0, n - 1 )];
						if( !SpotFree( FeetOf( spot->GetAbsOrigin())))
							continue;
						CBaseEntity *made = m_fZombie[i] ? (CBaseEntity *)tf_npc_spawner::SpawnPlayerNpcAt( "zombie", FeetOf( spot->GetAbsOrigin()), spot->GetAbsAngles(), nullptr )
							: (CBaseEntity *)tf_npc_spawner::SpawnOne( "blackops", spot, nullptr );
						m_hNpc[i] = made;
						m_fUsed[i] = made != nullptr;
						break;
					}
			}
		}
	}

	void PopulateAll( void )
	{
		if( !tf_npc_spawner::Enabled())
		{
			ALERT( at_console, "TFNPC spawn skipped: tf_npc is 0\n" );
			return;
		}
		if( !tf_nav_world::Loaded())
		{
			ALERT( at_console, "TFNPC spawn skipped: no waypoints\n" );
			return;
		}
		int want = (int)tf_npc_test_count.value;
		want = want < 0 ? 0 : ( want > kMaxNpcs ? kMaxNpcs : want );
		int zombies = (int)tf_npc_test_zombies.value;
		zombies = zombies < 0 ? 0 : ( zombies > kMaxNpcs ? kMaxNpcs : zombies );
		if( want + zombies > kMaxNpcs )
			zombies = kMaxNpcs - want;
		if( want == 0 && zombies == 0 )
			return;

		PlayerSpawnSwapSource src;
		CBaseEntity *spots[kMaxSpots];
		const int total = src.Collect( spots, kMaxSpots );
		CBaseEntity *free[kMaxSpots];
		int nFree = 0;
		for( int i = 0; i < total; i++ )
			if( SpotFree( FeetOf( spots[i]->GetAbsOrigin())))
				free[nFree++] = spots[i];

		int picks[kMaxSpots];
		const int n = tf_npc_spawn_rule::PickDistinct( want + zombies, nFree, (unsigned)RANDOM_LONG( 1, 0x7fffffff ), picks );
		int made = 0, madeZ = 0;
		for( int i = 0; i < n; i++ )
		{
			const bool zombie = i >= want;		// the first picks are the Black Ops (their spawn pass is unchanged), the rest zombies
			CBaseEntity *npc = zombie ? (CBaseEntity *)tf_npc_spawner::SpawnPlayerNpcAt( "zombie", FeetOf( free[picks[i]]->GetAbsOrigin()), free[picks[i]]->GetAbsAngles(), nullptr )
				: (CBaseEntity *)tf_npc_spawner::SpawnOne( "blackops", free[picks[i]], nullptr );
			if( npc && made + madeZ < kMaxNpcs )
			{
				m_fUsed[made + madeZ] = true;
				m_fZombie[made + madeZ] = zombie;
				m_hNpc[made + madeZ] = npc;
				if( zombie ) madeZ++; else made++;
			}
		}
		ALERT( at_console, "TFNPC spawn pass source=%s class=%s spots=%d free=%d wanted=%d spawned=%d\n", src.Name(),
			tf_npc_spawn_rule::TestSpawnClass( g_pGameRules && g_pGameRules->IsDeathmatch() ), total, nFree, want, made );
		if( zombies > 0 )
			ALERT( at_console, "TFNPC spawn pass zombies wanted=%d spawned=%d\n", zombies, madeZ );
	}

	DECLARE_DATADESC();

private:
	bool m_fDone = false;
	EHANDLE m_hNpc[kMaxNpcs];
	float m_flDeadAt[kMaxNpcs] = {};
	bool m_fUsed[kMaxNpcs] = {};
	bool m_fZombie[kMaxNpcs] = {};
};

BEGIN_DATADESC( CNpcSpawnerEntity )
	DEFINE_FIELD( m_fDone, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( SpawnThink ),
	DEFINE_FUNCTION( Poll ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( tf_npc_manager, CNpcSpawnerEntity );

namespace tf_npc_spawner
{
bool Enabled( void ) { return tf_npc_cvar.value != 0.0f; }
bool ModelPresent( const char *model ) { return ModelPresentImpl( model ); }
int DebugLevel( void ) { return tf_build::DebugLevel( &tf_npc_debug ); }
int ForcedHead( void ) { return tf_build::kTestBuild ? (int)tf_dev_npc_head.value : -1; }
bool PatrolRun( void ) { return tf_build::kTestBuild && tf_npc_patrol_run.value != 0.0f; }
bool AttackEnabled( void ) { return !tf_build::kTestBuild || tf_npc_attack.value != 0.0f; }
unsigned int TestMission( void )
{
	return tf_npc_mission::SettingMask( tf_npc_test_mission.string, tf_npc_test_mission.value );	// P14q: a number or names (idle, hunt|idle ...)
}
int ForcedDeathActivity( void ) { return tf_build::kTestBuild ? (int)tf_npc_force_death.value : 0; }
void NoteCorpse( const Vector &o ) { g_lastCorpse = o; g_haveCorpse = true; }
bool CorpseGroundEnabled( void ) { return !tf_build::kTestBuild || tf_npc_corpse_ground.value != 0.0f; }
bool ForcedPitch( float &out )
{
	if( !tf_build::kTestBuild || !tf_npc_force_pitch.string || !*tf_npc_force_pitch.string ) return false;
	out = (float)atof( tf_npc_force_pitch.string );
	return true;
}
float RunRateMin( float rowValue )
{
	if( tf_build::kTestBuild && tf_npc_run_rate_min.string && *tf_npc_run_rate_min.string )
	{
		const float v = atof( tf_npc_run_rate_min.string );
		if( v > 0.0f && v <= 1.0f ) return v;
	}
	return rowValue;
}
const char *FireLegsName( const char *rowValue )
{
	if( tf_build::kTestBuild && tf_npc_fire_legs.string && *tf_npc_fire_legs.string )
		return !stricmp( tf_npc_fire_legs.string, "none" ) ? nullptr : tf_npc_fire_legs.string;
	return rowValue;
}
float CorpseTime( void ) { return tf_npc::ClampCorpseTime( tf_npc_corpse_time.value ); }
float DefendRadius( void ) { return tf_npc_mission::ClampRadius( tf_npc_defend_radius.value ); }
float HuntAfter( void ) { return tf_npc_mission::ClampHuntAfter( tf_npc_hunt_after.value ); }
float SniperSight( void )
{
	const float v = tf_npc_sniper_sight.value;
	if( !( v == v )) return 4096.0f;
	return v < 500.0f ? 500.0f : ( v > 8192.0f ? 8192.0f : v );
}
bool BreakEnabled( void ) { return tf_npc_break_cvar.value != 0.0f; }
float BreakChance( void ) { return tf_npc_break::ClampChance( tf_npc_break_chance.value ); }
float BreakMaxHealth( void ) { return tf_npc_break::ClampMaxHealth( tf_npc_break_max_health.value ); }
float BreakGiveUp( void ) { return tf_npc_break::ClampGiveUp( tf_npc_break_giveup.value ); }
bool ShowMission( void ) { return tf_build::kTestBuild && tf_npc_show_mission.value != 0.0f; }
float ReactionScale( void )
{
	const float v = tf_npc_reaction.value;
	if( !( v == v ) ) return 1.0f;
	return v < 0.25f ? 0.25f : ( v > 4.0f ? 4.0f : v );
}

CNpcHuman *SpawnAt( const char *typeCode, const Vector &feet, const Vector &angles, const char *weaponCode, int team, float minAcc, float maxAcc, int reserve, int mission )
{
	const tf_npc::NpcType *t = tf_npc::FindType( typeCode );
	if( !t )
	{
		ALERT( at_console, "TFNPC spawn refused: unknown type '%s'\n", typeCode ? typeCode : "" );
		return nullptr;
	}
	if( !tf_npc_spawner::Enabled())
	{
		ALERT( at_console, "TFNPC spawn refused: tf_npc is 0\n" );
		return nullptr;
	}
	char path[128];
	snprintf( path, sizeof( path ), "%s", t->model );
	if( !ModelPresentImpl( path ))
	{
		ALERT( at_console, "TFNPC spawn skipped: %s is missing (run scripts\\import-dev-assets.bat)\n", path );
		return nullptr;
	}
	const tf_weapon_registry::WeaponEntry *forced = nullptr;
	if( weaponCode && *weaponCode )
	{
		forced = tf_npc_loadout::ForCode( weaponCode );
		if( !forced )
		{
			ALERT( at_console, "TFNPC spawn refused: '%s' is not an NPC weapon\n", weaponCode );
			return nullptr;
		}
	}

	CBaseEntity *pEnt = CreateEntityByName( t->classname );
	CNpcHuman *npc = pEnt ? dynamic_cast<CNpcHuman *>( pEnt ) : nullptr;
	if( !npc )
		return nullptr;
	npc->SetAbsOrigin( feet );
	npc->SetAbsAngles( Vector( 0, angles.y, 0 ));
	npc->ForceWeapon( forced );
	if( team > -2 )
		npc->SetTeam( team );
	if( minAcc >= 0.0f || maxAcc >= 0.0f )
		npc->SetAccuracyRange( minAcc >= 0.0f ? minAcc : t->minAccuracy, maxAcc >= 0.0f ? maxAcc : t->maxAccuracy );
	if( reserve > -2 )
		npc->SetReserveAmmo( reserve );
	if( mission >= 0 )
		npc->SetMission( (tf_npc_mission::MissionMask)mission );		// a keyvalue cannot have set it on a spawner NPC: the spawner decides
	else if( !npc->MissionWasSet())
		npc->SetMission( tf_npc_spawner::TestMission());
	if( DispatchSpawn( npc->edict()) < 0 )
		return nullptr;
	return npc;
}

CNpcBase *SpawnPlayerNpcAt( const char *code, const Vector &feet, const Vector &angles, const char *weaponCode, int team, int mission )
{
	const tf_npc_player::PlayerNpcType *t = tf_npc_player::FindByCode( code );
	if( !t )
	{
		ALERT( at_console, "TFNPC spawn refused: unknown player-model type '%s'\n", code ? code : "" );
		return nullptr;
	}
	if( !tf_npc_spawner::Enabled())
	{
		ALERT( at_console, "TFNPC spawn refused: tf_npc is 0\n" );
		return nullptr;
	}
	if( !ModelPresentImpl( t->model ))
	{
		ALERT( at_console, "TFNPC spawn skipped: %s is missing (run scripts\\import-dev-assets.bat)\n", t->model );
		return nullptr;
	}
	const tf_weapon_registry::WeaponEntry *w = nullptr;
	if( weaponCode && *weaponCode )
	{
		w = tf_weapon_registry::Resolve( weaponCode );
		if( !t->holdsWeapon )
		{
			ALERT( at_console, "TFNPC spawn refused: a %s never holds a weapon (%s)\n", t->code, weaponCode );
			return nullptr;
		}
		if( !w )
		{
			ALERT( at_console, "TFNPC spawn refused: %s is not a weapon\n", weaponCode );
			return nullptr;
		}
	}
	CBaseEntity *pEnt = CreateEntityByName( t->classname );
	CBaseNpcPlayer *npc = pEnt ? dynamic_cast<CBaseNpcPlayer *>( pEnt ) : nullptr;
	if( !npc )
		return nullptr;
	npc->SetAbsOrigin( feet + Vector( 0, 0, 36 ));		// a player-model NPC's origin is the centre of its hull
	npc->SetAbsAngles( Vector( 0, angles.y, 0 ));
	if( w )
		npc->GiveHandWeapon( w );
	if( team > -2 )
		npc->SetTeam( team );
	if( mission >= 0 )
		npc->SetMission( (tf_npc_mission::MissionMask)mission );
	if( DispatchSpawn( npc->edict()) < 0 )
		return nullptr;
	return npc;
}

CNpcHuman *SpawnOne( const char *typeCode, CBaseEntity *spot, const char *weaponCode )
{
	if( !spot )
		return nullptr;
	return SpawnAt( typeCode, FeetOf( spot->GetAbsOrigin()), spot->GetAbsAngles(), weaponCode );
}

void LevelInit( void )
{
	if( UTIL_FindEntityByClassname( nullptr, "tf_npc_manager" ))
		return;		// restored from a save: its "done" flag decides
	CBaseEntity *e = CreateEntityByName( "tf_npc_manager" );
	if( e )
		DispatchSpawn( e->edict());
}

void LevelShutdown( void )
{
}
}

#ifdef TF_DEV_TESTS
void TF_NpcPlayer_RegisterCommands( void );		// npc_dev_player.cpp (P14r)
namespace
{
// P14q: every living or dead NPC of any type, in entity order (a type is a CNpcBase; the test commands work on all of them)
CNpcBase *NextNpc( CBaseEntity *prev )
{
	for( int i = prev ? prev->entindex() + 1 : 1; i < gpGlobals->maxEntities; i++ )
	{
		edict_t *ed = INDEXENT( i );
		if( FNullEnt( ed ) || ed->free )
			continue;
		CBaseEntity *e = CBaseEntity::Instance( ed );
		CNpcBase *npc = e ? dynamic_cast<CNpcBase *>( e ) : nullptr;
		if( npc )
			return npc;
	}
	return nullptr;
}

edict_t *HostEdict( void )
{
	edict_t *e = INDEXENT( 1 );
	return ( !FNullEnt( e ) && ( e->v.flags & FL_CLIENT )) ? e : nullptr;
}

// tf_npc_spawn [count] [weapon-code] [side] [team=<n>] [min=<percent>] [max=<percent>] [reserve=<n>] [dist=<u>]: in front of the host (or on a spawn spot with no host)
void Spawn_f( void )
{
	int count = 1;
	bool side = false;		// "side": the NPC faces 90 degrees off the host, for a side view screenshot
	const char *code = nullptr;
	int team = -2, reserve = -2;		// -2 = the type row default
	float minAcc = -1.0f, maxAcc = -1.0f;
	int mission = -1;		// mission=<mask|names>: -1 = tf_npc_test_mission
	const char *type = "blackops";		// type=<blackops|zombie|devplayer> (P14r)
	const char *missionText = nullptr;
	float dist = -1.0f;		// dist=<u>: how far in front of the host (to the wall at most)
	for( int i = 1; i < CMD_ARGC(); i++ )
	{
		const char *a = CMD_ARGV( i );
		if( a && *a >= '0' && *a <= '9' ) count = atoi( a );
		else if( a && !strcmp( a, "side" )) side = true;
		else if( a && !strncmp( a, "team=", 5 )) team = atoi( a + 5 );
		else if( a && !strncmp( a, "min=", 4 )) minAcc = (float)atof( a + 4 );
		else if( a && !strncmp( a, "max=", 4 )) maxAcc = (float)atof( a + 4 );
		else if( a && !strncmp( a, "reserve=", 8 )) reserve = atoi( a + 8 );
		else if( a && !strncmp( a, "dist=", 5 )) dist = (float)atof( a + 5 );
		else if( a && !strncmp( a, "mission=", 8 )) missionText = a + 8;
		else if( a && !strncmp( a, "type=", 5 )) type = a + 5;
		else if( a && *a ) code = a;
	}
	const bool playerType = tf_npc_player::FindByCode( type ) != nullptr;
	if( missionText )
	{
		tf_npc_mission::MissionMask m = 0;
		if( tf_npc_mission::Parse( missionText, m, playerType && !strcmp( type, "zombie" ) ? tf_npc_mission::ZombieNames() : tf_npc_mission::DefaultNames())) mission = (int)m;
		else ALERT( at_console, "tf_npc_spawn: bad mission '%s'\n", missionText );
	}
	count = count < 1 ? 1 : ( count > kMaxNpcs ? kMaxNpcs : count );
	edict_t *host = HostEdict();
	for( int i = 0; i < count; i++ )
	{
		Vector feet, ang;
		if( host )
		{
			UTIL_MakeVectors( host->v.v_angle );
			const Vector eye = host->v.origin + host->v.view_ofs;
			TraceResult tr;
			UTIL_TraceLine( eye, eye + gpGlobals->v_forward * ( dist > 0.0f ? dist + 40.0f * i : 120.0f + 40.0f * i ), ignore_monsters, host, &tr );
			feet = tr.vecEndPos - gpGlobals->v_forward * 20.0f;
			feet.z = host->v.absmin.z + 1.0f;
			ang = Vector( 0, host->v.v_angle.y + ( side ? 90.0f : 180.0f ), 0 );
			// a wall nearer than dist ends every trace at the same point: never put an NPC inside another one (or inside the world), it
			// would be stuck there ("stuck in wall"), held up in the air. Step back toward the host and sideways until the hull fits.
			Vector flat = gpGlobals->v_forward;
			flat.z = 0.0f;
			flat = flat.Length() > 0.001f ? flat.Normalize() : Vector( 1, 0, 0 );
			const Vector right( flat.y, -flat.x, 0.0f );
			if( !FreeFeetNear( feet, flat, right, feet ))
			{
				ALERT( at_console, "TFNPC spawn skipped: no free spot near %.0f %.0f %.0f for NPC %d of %d\n", feet.x, feet.y, feet.z, i + 1, count );
				continue;
			}
		}
		else
		{
			PlayerSpawnSwapSource src;
			CBaseEntity *spots[kMaxSpots];
			const int n = src.Collect( spots, kMaxSpots );
			if( n == 0 ) { ALERT( at_console, "TFNPC spawn: no host and no spawn spot\n" ); return; }
			CBaseEntity *free[kMaxSpots];
			int nFree = 0;
			for( int s = 0; s < n; s++ )
				if( SpotFree( FeetOf( spots[s]->GetAbsOrigin())))
					free[nFree++] = spots[s];
			if( nFree == 0 ) { ALERT( at_console, "TFNPC spawn skipped: every spawn spot is taken\n" ); return; }
			CBaseEntity *spot = free[RANDOM_LONG( 0, nFree - 1 )];
			feet = FeetOf( spot->GetAbsOrigin());
			ang = spot->GetAbsAngles();
		}
		CBaseEntity *made = playerType ? (CBaseEntity *)tf_npc_spawner::SpawnPlayerNpcAt( type, feet, ang, code, team, mission )
			: (CBaseEntity *)tf_npc_spawner::SpawnAt( type, feet, ang, code, team, minAcc, maxAcc, reserve, mission );
		if( made )
			UTIL_SetOrigin( made, made->GetAbsOrigin());	// relink: Spawn linked it before it became solid, so the next NPC's SpotFree would not see it
	}
}

// tf_npc_setpos x y z: every living NPC is moved there (origin only: FL_ONGROUND stays, so the box hangs where a real one would)
void SetPos_f( void )
{
	if( CMD_ARGC() < 4 ) { ALERT( at_console, "usage: tf_npc_setpos x y z\n" ); return; }
	const Vector p( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )));
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
		if( e->pev->deadflag == DEAD_NO )
		{
			UTIL_SetOrigin( e, p - Vector( 0, 0, e->pev->mins.z ));		// P14r: the position is the feet
			e->pev->velocity = g_vecZero;
			if( CMD_ARGC() > 4 && !strcmp( CMD_ARGV( 4 ), "air" ))
				e->pev->flags &= ~FL_ONGROUND;
		}
}

// tf_npc_camside [dist]: puts the host (noclip) beside the nearest NPC (dead or alive) at floor height, looking at it side-on (evidence aid)
void CamSide_f( void )
{
	edict_t *host = HostEdict();
	if( !host ) return;
	const float dist = CMD_ARGC() > 1 ? (float)atof( CMD_ARGV( 1 )) : 90.0f;
	const float eyeUp = CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 8.0f;		// P14r: the eye height above the NPC feet (default 8)
	CNpcBase *best = nullptr;
	float bestDist = 1e9f;
	CNpcBase *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		const float d = ( e->GetAbsOrigin() - host->v.origin ).Length();
		if( d < bestDist ) { bestDist = d; best = e; }
	}
	if( !best ) return;
	const float yaw = best->GetAbsAngles().y * 3.14159265f / 180.0f;
	const Vector right( sinf( yaw ), -cosf( yaw ), 0.0f );
	const Vector at = best->GetAbsOrigin() - Vector( 0, 0, best->pev->deadflag != DEAD_NO ? best->TfFeetDepth() : -best->pev->mins.z );	// P14r: the floor under it (a player-model NPC's origin is its hull centre)
	const Vector pos = at + right * dist + Vector( 0, 0, eyeUp - 28.0f );	// the eye ends eyeUp (8) u above the NPC feet
	UTIL_SetOrigin( GetClassPtr((CBasePlayer *)&host->v ), pos );
	host->v.velocity = g_vecZero;
	host->v.angles = host->v.v_angle = Vector( 0.0f, tf_npc_goto::YawToward( -right.x, -right.y ), 0.0f );
	host->v.fixangle = 1;
	ALERT( at_console, "TFNPC camside npc=%.0f %.0f %.0f cam=%.0f %.0f %.0f\n", at.x, at.y, at.z, pos.x, pos.y, pos.z );
}

// tf_npc_place x y zhint yaw: every living NPC is put where its box rests on the highest floor under (x, y) (a hull trace down from zhint), facing yaw, FL_ONGROUND set (evidence aid)
void Place_f( void )
{
	if( CMD_ARGC() < 5 ) { ALERT( at_console, "usage: tf_npc_place x y zhint yaw\n" ); return; }
	const float x = (float)atof( CMD_ARGV( 1 )), y = (float)atof( CMD_ARGV( 2 )), zh = (float)atof( CMD_ARGV( 3 )), yaw = (float)atof( CMD_ARGV( 4 ));
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		if( e->pev->deadflag != DEAD_NO ) continue;
		TraceResult tr;
		UTIL_TraceHull( Vector( x, y, zh + 36.0f ), Vector( x, y, zh - 400.0f ), ignore_monsters, human_hull, nullptr, &tr );
		if( tr.fStartSolid || tr.fAllSolid ) { ALERT( at_console, "tf_npc_place: start solid\n" ); continue; }
		const Vector feet( x, y, tr.vecEndPos.z - 36.0f );
		UTIL_SetOrigin( e, feet - Vector( 0, 0, e->pev->mins.z ));		// P14r: a player-model NPC's origin is 36 u above its feet
		e->pev->angles.y = yaw;
		e->pev->ideal_yaw = yaw;
		e->pev->velocity = g_vecZero;
		e->pev->flags |= FL_ONGROUND;
		ALERT( at_console, "TFNPC place idx=%d feet=%.0f %.0f %.1f yaw=%.0f\n", e->entindex(), x, y, feet.z, yaw );
	}
}

// tf_npc_camcorpse lookYaw dist: the host (noclip) goes to the last settled corpse, dist u behind its look direction, eye 10 u above the corpse origin, looking along lookYaw (at the corpse)
void CamCorpse_f( void )
{
	edict_t *host = HostEdict();
	if( !host || !g_haveCorpse || CMD_ARGC() < 3 ) return;
	const float ly = (float)atof( CMD_ARGV( 1 )), dist = (float)atof( CMD_ARGV( 2 ));
	const float r = ly * 3.14159265f / 180.0f;
	const Vector fwd( cosf( r ), sinf( r ), 0.0f );
	const Vector pos = g_lastCorpse - fwd * dist + Vector( 0, 0, 10.0f - 28.0f );
	UTIL_SetOrigin( GetClassPtr((CBasePlayer *)&host->v ), pos );
	host->v.velocity = g_vecZero;
	host->v.angles = host->v.v_angle = Vector( 0.0f, ly, 0.0f );
	host->v.fixangle = 1;
	ALERT( at_console, "TFNPC camcorpse corpse=%.0f %.0f %.0f cam=%.0f %.0f %.0f\n", g_lastCorpse.x, g_lastCorpse.y, g_lastCorpse.z, pos.x, pos.y, pos.z );
}

void KillAll_f( void )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		if( e->pev->deadflag == DEAD_NO )
		{
			e->TakeDamage( e->pev, e->pev, 105.0f, DMG_BULLET );	// enough to kill 100 health without gibbing: the death animation plays
			n++;
		}
	}
	ALERT( at_console, "TFNPC killall: %d killed\n", n );
}

// tf_npc_anim <sequence name> [freeze]: every NPC plays that sequence (a screenshot aid; the next schedule change replaces it)
void Anim_f( void )
{
	const char *name = CMD_ARGV( 1 );
	if( !name || !*name )
	{
		ALERT( at_console, "usage: tf_npc_anim <sequence name> [freeze]\n" );
		return;
	}
	const bool loop = CMD_ARGC() > 2 && !strcmp( CMD_ARGV( 2 ), "loop" );		// loop [rate]: the sequence plays in place at that playback rate (default 1)
	const float rate = CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 1.0f;
	const bool freeze = CMD_ARGC() > 2 && !loop;
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		CNpcHuman *npc = dynamic_cast<CNpcHuman *>( e );
		if( !npc ) continue;
		npc->SetSequenceByName( (char *)name );
		npc->TfLegsForCurrentSequence();	// P14n: the legs layer as in play
		if( loop )
		{
			npc->pev->framerate = rate;
			npc->SetNextThink( 1000.0f );
		}
		if( freeze )
		{
			npc->pev->framerate = 0.0f;
			npc->SetNextThink( 1000.0f );	// the AI stops, so nothing replaces the pose
		}
	}
}

// tf_npc_goto [index|nearest]: puts the host on a free spot next to that NPC (behind or beside it, hull-checked, in its line of sight), looking at it.
// index = the entity index of the TFNPC info line; default nearest (the closest living NPC).
void Goto_f( void )
{
	edict_t *host = HostEdict();
	if( !host )
	{
		ALERT( at_console, "tf_npc_goto: no host player\n" );
		return;
	}
	const char *arg = CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "nearest";
	const bool nearest = !*arg || !strcmp( arg, "nearest" );
	const int wanted = nearest ? 0 : atoi( arg );
	CNpcBase *best = nullptr;
	float bestDist = 1e9f;
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		CNpcBase *npc = dynamic_cast<CNpcBase *>( e );
		if( !npc || npc->pev->deadflag != DEAD_NO ) continue;
		if( !nearest ) { if( npc->entindex() == wanted ) { best = npc; break; } continue; }
		const float d = ( npc->GetAbsOrigin() - host->v.origin ).Length();
		if( d < bestDist ) { bestDist = d; best = npc; }
	}
	if( !best )
	{
		ALERT( at_console, "tf_npc_goto: no living NPC%s (see tf_npc_info)\n", nearest ? "" : " with that index" );
		return;
	}
	const Vector at = best->FeetPos();		// P14r: the feet (a player-model NPC's origin is its hull centre)
	for( int i = 0; i < tf_npc_goto::CandidateCount(); i++ )
	{
		float dx, dy;
		tf_npc_goto::Candidate( i, best->GetAbsAngles().y, dx, dy );
		const Vector pos = at + Vector( dx, dy, 36.0f );	// an NPC origin is at its feet, a player origin 36 u above them
		TraceResult tr;
		UTIL_TraceHull( pos, pos, ignore_monsters, human_hull, host, &tr );
		if( tr.fStartSolid || tr.fAllSolid )
		{
			if( tf_npc_spawner::DebugLevel() >= 2 ) ALERT( at_console, "tf_npc_goto: candidate %d solid\n", i );
			continue;
		}
		UTIL_TraceLine( pos + Vector( 0, 0, 28 ), at + Vector( 0, 0, 36 ), ignore_monsters, host, &tr );	// the player's eye to the NPC chest
		if( tr.flFraction < 1.0f )
		{
			if( tf_npc_spawner::DebugLevel() >= 2 ) ALERT( at_console, "tf_npc_goto: candidate %d no line of sight (frac %.2f)\n", i, tr.flFraction );
			continue;
		}
		UTIL_SetOrigin( GetClassPtr((CBasePlayer *)&host->v ), pos );
		host->v.velocity = g_vecZero;
		host->v.angles = host->v.v_angle = Vector( 0.0f, tf_npc_goto::YawToward( -dx, -dy ), 0.0f );
		host->v.fixangle = 1;
		ALERT( at_console, "TFNPC goto idx=%d candidate=%d pos=%.0f %.0f %.0f npc=%.0f %.0f %.0f\n", best->entindex(), i, pos.x, pos.y, pos.z, at.x, at.y, at.z );
		return;
	}
	ALERT( at_console, "tf_npc_goto: no free spot next to NPC %d\n", best->entindex());
}

Vector HostFloor( edict_t *host )
{
	TraceResult tr;
	UTIL_TraceLine( host->v.origin, host->v.origin - Vector( 0, 0, 300 ), ignore_monsters, host, &tr );
	return tr.vecEndPos;
}

// tf_npc_mission <index|all|nearest> <mask|names> [radius=<u>] [after=<s>]: sets the mission (a number, or names like hunt|patrol|defend; several words are joined).
// The defend anchor becomes the spot where the NPC stands now, and the contact timer restarts.
void Mission_f( void )
{
	if( CMD_ARGC() < 3 )
	{
		ALERT( at_console, "usage: tf_npc_mission <index|all|nearest> <mask|names> [radius=<u>] [after=<s>] [anchor=host]   (hunt=1 patrol=2 defend=4 idle=32; 0 = guard)\n" );
		return;
	}
	const char *who = CMD_ARGV( 1 );
	char text[128] = "";
	float radius = -1.0f, after = -1.0f;
	bool anchorHost = false;		// anchor=host: the defend anchor is the floor under the host, not where the NPC stands
	for( int i = 2; i < CMD_ARGC(); i++ )
	{
		const char *a = CMD_ARGV( i );
		if( !strncmp( a, "radius=", 7 )) radius = (float)atof( a + 7 );
		else if( !strncmp( a, "after=", 6 )) after = (float)atof( a + 6 );
		else if( !strcmp( a, "anchor=host" )) anchorHost = true;
		else
		{
			if( *text ) strncat( text, "|", sizeof( text ) - strlen( text ) - 1 );
			strncat( text, a, sizeof( text ) - strlen( text ) - 1 );
		}
	}
	tf_npc_mission::MissionMask mask = 0;
	bool unknown = false;
	if( !tf_npc_mission::Parse( text, mask, &unknown ))
	{
		ALERT( at_console, "tf_npc_mission: '%s' is not a mission (numbers or hunt|patrol|defend|idle)\n", text );
		return;
	}
	if( unknown )
		ALERT( at_console, "tf_npc_mission: an unknown name was ignored\n" );
	const bool all = !strcmp( who, "all" ), nearestOnly = !strcmp( who, "nearest" );
	edict_t *host = HostEdict();
	CNpcBase *best = nullptr;
	float bestDist = 1e9f;
	int changed = 0;
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		CNpcBase *npc = dynamic_cast<CNpcBase *>( e );
		if( !npc || npc->pev->deadflag != DEAD_NO ) continue;
		if( all || ( !nearestOnly && npc->entindex() == atoi( who )))
		{
			if( radius > 0.0f ) npc->SetDefendRadius( radius );
			if( after >= 0.0f ) npc->SetHuntAfter( after );
			npc->ApplyMission( mask );
			if( anchorHost && host ) npc->SetAnchor( HostFloor( host ));
			changed++;
		}
		else if( nearestOnly )
		{
			const float d = host ? ( npc->GetAbsOrigin() - host->v.origin ).Length() : 0.0f;
			if( d < bestDist ) { bestDist = d; best = npc; }
		}
	}
	if( best )
	{
		if( radius > 0.0f ) best->SetDefendRadius( radius );
		if( after >= 0.0f ) best->SetHuntAfter( after );
		best->ApplyMission( mask );
		if( anchorHost && host ) best->SetAnchor( HostFloor( host ));
		changed++;
	}
	if( !changed )
		ALERT( at_console, "tf_npc_mission: no living NPC matches '%s' (see tf_npc_info)\n", who );
}

// P14g: tf_npc_break_trial <n> | stop. n trials of the shortcut decision: each spawns a Hunt NPC on the first info_player_deathmatch (with the host standing
// elsewhere), waits for its path planning to roll (TFNPC break ... roll), then removes it. Run with tf_npc_test_count 0 and tf_npc_debug 1. One summary line at the end.
int g_trialLeft = 0, g_trialTotal = 0, g_trialSeen = 0, g_trialTimeouts = 0;
EHANDLE g_trialNpc;
float g_trialNext = 0.0f, g_trialSpawned = 0.0f;

void Trial_f( void )
{
	if( CMD_ARGC() >= 2 && !strcmp( CMD_ARGV( 1 ), "stop" ))
	{
		g_trialLeft = 0;
		CBaseEntity *old = g_trialNpc;
		if( old )
			UTIL_Remove( old );
		g_trialNpc = nullptr;
		ALERT( at_console, "TFNPC breaktrial stopped\n" );
		return;
	}
	g_trialTotal = g_trialLeft = CMD_ARGC() >= 2 ? atoi( CMD_ARGV( 1 )) : 40;
	if( g_trialLeft < 1 )
		g_trialTotal = g_trialLeft = 1;
	tf_npc_break_server::ResetDecisions();
	g_trialSeen = 0;
	g_trialTimeouts = 0;
	g_trialNext = gpGlobals->time;
	ALERT( at_console, "TFNPC breaktrial start n=%d chance=%.0f\n", g_trialTotal, tf_npc_spawner::BreakChance());
}

void Info_f( void )
{
	int n = 0;
	CBaseEntity *e = nullptr;
	while(( e = NextNpc( e )) != nullptr )
	{
		CNpcBase *npc = dynamic_cast<CNpcBase *>( e );
		if( npc ) { npc->LogInfo(); n++; }
	}
	ALERT( at_console, "TFNPC info: %d NPCs (tf_npc=%d count=%d respawn=%g)\n", n, tf_npc_spawner::Enabled() ? 1 : 0, (int)tf_npc_test_count.value, tf_npc_test_respawn.value );
}
}
#endif

#ifdef TF_DEV_TESTS
void tf_npc_spawner::TrialFrame( void )
{
	if( g_trialLeft <= 0 && !g_trialNpc )
		return;
	const float now = gpGlobals->time;
	CBaseEntity *n = g_trialNpc;
	if( n )
	{
		const bool decided = tf_npc_break_server::Decisions() > g_trialSeen;
		if( decided || now - g_trialSpawned > 8.0f )
		{
			if( !decided )
				g_trialTimeouts++;
			g_trialSeen = tf_npc_break_server::Decisions();
			UTIL_Remove( n );
			g_trialNpc = nullptr;
			g_trialNext = now + 0.2f;
			if( g_trialLeft <= 0 )
				ALERT( at_console, "TFNPC breaktrial done n=%d decisions=%d breaks=%d share=%.1f timeouts=%d\n", g_trialTotal, tf_npc_break_server::Decisions(), tf_npc_break_server::DecisionBreaks(),
					tf_npc_break_server::Decisions() > 0 ? 100.0f * tf_npc_break_server::DecisionBreaks() / tf_npc_break_server::Decisions() : 0.0f, g_trialTimeouts );
		}
		return;
	}
	if( g_trialLeft <= 0 || now < g_trialNext )
		return;
	CBaseEntity *spot = UTIL_FindEntityByClassname( nullptr, "info_player_deathmatch" );
	if( !spot )
	{
		ALERT( at_console, "TFNPC breaktrial: no info_player_deathmatch\n" );
		g_trialLeft = 0;
		return;
	}
	CNpcHuman *npc = SpawnAt( "blackops", FeetOf( spot->GetAbsOrigin()), spot->GetAbsAngles(), "mp7", -2, -1.0f, -1.0f, -1, 1 );	// unlimited reserve, mission Hunt
	g_trialLeft--;
	g_trialNpc = npc;
	g_trialSpawned = now;
	if( !npc )
	{
		g_trialTimeouts++;
		g_trialNext = now + 1.0f;
	}
}

#endif

void tf_npc_spawner::RegisterCvars( void )
{
	CVAR_REGISTER( &tf_npc_cvar );
	CVAR_REGISTER( &tf_npc_test_count );
	CVAR_REGISTER( &tf_npc_test_respawn );
	CVAR_REGISTER( &tf_npc_reaction );
	CVAR_REGISTER( &tf_npc_test_mission );
	CVAR_REGISTER( &tf_npc_defend_radius );
	CVAR_REGISTER( &tf_npc_hunt_after );
	CVAR_REGISTER( &tf_npc_sniper_sight );
	CVAR_REGISTER( &tf_npc_break_cvar );
	CVAR_REGISTER( &tf_npc_break_chance );
	CVAR_REGISTER( &tf_npc_break_max_health );
	CVAR_REGISTER( &tf_npc_break_giveup );
	CVAR_REGISTER( &tf_npc_corpse_time );
#ifdef TF_DEV_TESTS
	CVAR_REGISTER( &tf_npc_debug );
	CVAR_REGISTER( &tf_npc_run_rate_min );
	CVAR_REGISTER( &tf_npc_fire_legs );
	CVAR_REGISTER( &tf_npc_force_pitch );
	CVAR_REGISTER( &tf_npc_corpse_ground );
	CVAR_REGISTER( &tf_npc_force_death );
	CVAR_REGISTER( &tf_npc_attack );
	CVAR_REGISTER( &tf_npc_patrol_run );
	CVAR_REGISTER( &tf_dev_npc_head );
	CVAR_REGISTER( &tf_npc_show_mission );
	g_engfuncs.pfnAddServerCommand( "tf_npc_spawn", Spawn_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_killall", KillAll_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_place", Place_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_camcorpse", CamCorpse_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_camside", CamSide_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_setpos", SetPos_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_info", Info_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_goto", Goto_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_mission", Mission_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_anim", Anim_f );
	g_engfuncs.pfnAddServerCommand( "tf_npc_break_trial", Trial_f );
	CVAR_REGISTER( &tf_npc_test_zombies );
	TF_NpcPlayer_RegisterCommands();
#endif
}
