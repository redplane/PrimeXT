/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
// Robin, 4-22-98: Moved set_suicide_frame() here from player.cpp to allow us to 
//				   have one without a hardcoded player.mdl in tf_client.cpp

/*

===== client.cpp ========================================================

  client/server game specific stuff

*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "tf_spectate.h"	// P15ca.15
#include "saverestore.h"
#include "player.h"
#include "tf_dropped_items_server.h"
#include "spectator.h"
#include "client.h"
#include "weapons/tf_attach_net.h"
#include "soundent.h"
#include "gamerules.h"
#include "game.h"
#include "tf_locked_server.h"
#include "tf_handshake_server.h"
#include "tf_kill_mark_server.h"
#include "tf_variant_pool_server.h"	// P15db.5
#include "tf_radar.h"
#include "tf_spawn_file_server.h"
#include "tf_item_push_server.h"
#include "tf_occlusion.h"
#include "tf_weather_server.h"	// P15ck.6
#include "nav/tf_nav_world.h"
#include "tf_shield_server.h"
#include "tf_hitbox_pose.h"	// P15ct.9
#ifdef TF_DEV_TESTS
namespace tf_hitbox_debug { void Frame( void ); }	// server/tf_hitbox_debug.cpp (P15ct.2)
#endif
#include "customentity.h"
#include "weapons.h"
#include "weaponinfo.h"
#include "usercmd.h"
#include "netadr.h"
#include "user_messages.h"
#include "tf_killcam_server.h"
#include "tf_name_tags_server.h"	// P15ca.20
#include "tf_hostage_hp_server.h"	// P15cu.1
#include "tf_player_marks_server.h"	// P15ch.1
#include "tf_killcam_gate.h"
#include "tf_radar.h"
#include "weapons/tf_map_filter.h"
#include "gamerules/tf_mode.h"
#include "weapons/tf_armoury.h"
#include "npc/tf_npc_spawner.h"
#include "bot/tf_bot_manager.h"
#include "weapons/tf_weapon_registry.h"
#include "weapons/tf_scope.h"
#include "weapons/awp.h"
#include "weapons/m3.h"
#include "weapons/famas_g2.h"
#include "weapons/aug_a3.h"
#include "weapons/ar10.h"
#include "weapons/mp7.h"
#include "weapons/p90.h"
#include "weapons/dragunov.h"
#include "beam.h"
#include "tf_bomb.h"
#include "tf_bomb_vis.h"
#include "entities/tf_planted_c4.h"
#include <algorithm>
#include "weapons/tf_player_anim.h"
#include "tf_eye_server.h"
#include "tf_vip_server.h"
#include "tf_gungame_server.h"
#include "tf_ghost_server.h"
#include "tf_zombie_server.h"
#include "tf_viewmodel_opacity.h"
#include "tf_intermission_server.h"
#include "tf_map_vote_server.h"
#include "tf_team_vote_server.h"
#include "tf_weather_server.h"	// P15ck.7: the thunderstorm frame
#include "tf_chat_server.h"	// P15co.1
#include "tf_loadout_lock_server.h"	// P15da.1
#include "weapons/tf_weapon_pose.h"
#include <locale>

extern DLL_GLOBAL ULONG		g_ulModelIndexPlayer;
extern DLL_GLOBAL BOOL		g_fGameOver;
extern DLL_GLOBAL int		g_iSkillLevel;
extern DLL_GLOBAL ULONG		g_ulFrameCount;

extern void CopyToBodyQue( CBaseEntity *pCorpse );

void LinkUserMessages();

const char *g_pszTfPlayerModel = "models/player.mdl";	// P12z: set by ClientPrecache()

/*
 * used by kill command and disconnect command
 * ROBIN: Moved here from player.cpp, to allow multiple player models
 */
void set_suicide_frame(entvars_t* pev)
{       
	if (!FStrEq(STRING(pev->model), g_pszTfPlayerModel) && !FStrEq(STRING(pev->model), "models/player.mdl") && !FStrEq(STRING(pev->model), "models/player/sas/sas.mdl") && !FStrEq(STRING(pev->model), "models/player/vip/vip.mdl"))
		return; // allready gibbed

//	pev->frame		= $deatha11;
	pev->solid		= SOLID_NOT;
	pev->movetype	= MOVETYPE_TOSS;
	pev->deadflag	= DEAD_DEAD;
	pev->nextthink	= -1;
}


/*
===========
ClientConnect

called when a player connects to a server
============
*/
BOOL ClientConnect( edict_t *pEntity, const char *pszName, const char *pszAddress, char szRejectReason[ 128 ]  )
{	
	if( !tf_handshake_server::CheckConnect( pEntity, szRejectReason ))	// P15ax.5: a client outside the accepted Tactical Force versions is refused, however it connects
		return FALSE;
	tf_hitbox_pose::ClientConnected( ENTINDEX( pEntity ));	// P15ct.9: a new client in this slot has received nothing yet
	if( !tf_loadout_server::CheckConnect( pEntity, szRejectReason ))	// P15bv.5: an invalid loadout (over the 10-point budget, a bad item or count, a damaged value) is refused with the reason; bots pass
		return FALSE;
	tf_loadout_server::OnDisconnect( pEntity );	// P15db.1: a new connection starts with no variant names
	tf_loadout_lock_server::OnConnect( pEntity, pszAddress );	// P15da.1: the address of this slot for his profile entry
#ifdef TF_DEV_TESTS
	tf_intermission_server::OnClientConnect( pEntity );	// P15bi.2: tf_dev_intermission_on_connect
	tf_map_vote_server::DevOnConnect( pEntity );	// P15ca.17: tf_test_mapvote on_connect
#endif
	if( !g_pGameRules->ClientConnected( pEntity, pszName, pszAddress, szRejectReason ))
		return FALSE;
	tf_bot_manager::OnClientConnect( pEntity );	// P15ca.21: a connecting human counts for the bot quota (a bot is ignored)
	return TRUE;
}


/*
===========
ClientDisconnect

called when a player disconnects from a server

GLOBALS ASSUMED SET:  g_fGameOver
============
*/
void ClientDisconnect( edict_t *pEdict )
{
	tf_loadout_server::OnDisconnect( pEdict );	// P15db.1: the variant names of the slot go
	tf_loadout_lock_server::OnDisconnect( pEdict );	// P15da.1: his profile entry stays for a reconnect
	{ CBaseEntity *pCh = CBaseEntity::Instance( pEdict ); if( pCh && pCh->IsPlayer()) tf_chat_server::OnDisconnect( (CBasePlayer *)pCh ); }	// P15co.3, P15co.4: the chat roster and the "left the game" note; before the bot's controller goes (tf_bot_manager::Kicking)
	tf_ghost_server::OnDisconnect( ENTINDEX( pEdict ));	// P15cu.4: his sniper-ban note flag goes
	tf_bot_manager::OnDisconnect( pEdict );	// P15o: the controller of a bot goes first
	tf_spectate::OnDisconnect( dynamic_cast<CBasePlayer *>( CBaseEntity::Instance( pEdict )));	// P15ca.15
	TFRadar_OnPlayerDisconnect( pEdict );	// P15by.1: the reveal records of this player (as hearer and as shooter)
	{ CBaseEntity *pDc = CBaseEntity::Instance( pEdict ); if( pDc && pDc->IsPlayer()) tf_killcam_server::OnDisconnect( (CBasePlayer *)pDc ); }	// P15ca.14
	tf_player_marks_server::OnDisconnect( ENTINDEX( pEdict ));	// P15ch.1
	tf_hostage_hp_server::OnDisconnect( ENTINDEX( pEdict ));	// P15cu.1
	tf_name_tags_server::OnDisconnect( ENTINDEX( pEdict ));	// P15ca.20: his tag leaves every list at once
	tf_team_vote_server::OnDisconnect( pEdict && pEdict->pvPrivateData ? GetClassPtr((CBasePlayer *)&pEdict->v ) : nullptr );	// P15cn.2: his planned place is not reserved any more
	tf_map_vote_server::OnDisconnect( pEdict && pEdict->pvPrivateData ? GetClassPtr((CBasePlayer *)&pEdict->v ) : nullptr );	// P15ca.17: his vote goes (before the game-over return below)
	if (g_fGameOver)
		return;

	CBaseEntity *pEntity = (CBaseEntity *)CBaseEntity::Instance( pEdict );

	if( !g_pGameRules->IsMultiplayer())	// P15co.4: in multiplayer the chat note "<name> left the game." replaces this line
	{
		char text[256];
		Q_snprintf( text, sizeof( text ), "- %s has left the game\n", STRING( pEntity->pev->netname ));

		MESSAGE_BEGIN( MSG_ALL, gmsgSayText, NULL );
			WRITE_BYTE( pEntity->entindex() );
			WRITE_STRING( text );
		MESSAGE_END();
	}

	CSound *pSound;
	pSound = CSoundEnt::SoundPointerForIndex( CSoundEnt::ClientSoundIndex( pEdict ));
	{
		// since this client isn't around to think anymore, reset their sound. 
		if ( pSound )
		{
			pSound->Reset();
		}
	}

	// since the edict doesn't get deleted, fix it so it doesn't interfere.
	pEntity->pev->takedamage = DAMAGE_NO;// don't attract autoaim
	pEntity->pev->solid = SOLID_NOT;// nonsolid
	pEntity->pev->effects = 0;// clear any effects (dlight)
	// the engine does not clear flags before ClientConnect, so the next client in this slot would inherit them
	pEntity->pev->flags = 0;
	pEntity->RelinkEntity( TRUE );


	g_pGameRules->ClientDisconnected( pEdict );
}


// called by ClientKill and DeadThink
void respawn( CBaseEntity *pClient, BOOL fCopyCorpse)
{
	if (gpGlobals->coop || gpGlobals->deathmatch)
	{
		if ( fCopyCorpse )
		{
			// make a copy of the dead body for appearances sake
			CopyToBodyQue( pClient );
		}

		// respawn player
		pClient->Spawn( );
	}
	else
	{       // restart the entire server
		SERVER_COMMAND("reload\n");
	}
}

/*
============
ClientKill

Player entered the suicide command

GLOBALS ASSUMED SET:  g_ulModelIndexPlayer
============
*/
void ClientKill( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;

	CBasePlayer *pl = (CBasePlayer*) CBasePlayer::Instance( pev );

	if ( pl->m_fNextSuicideTime > gpGlobals->time )
		return;  // prevent suiciding too ofter

	pl->m_fNextSuicideTime = gpGlobals->time + 1;  // don't let them suicide for 5 seconds after suiciding

	// have the player kill themself
	pev->health = 0;
	pl->Killed( pev, GIB_NEVER );
}

/*
===========
ClientPutInServer

called each time a player is spawned
============
*/
void ClientPutInServer( edict_t *pEntity )
{
	CBasePlayer *pPlayer;

	tf_bot_manager::OnPutInServer( pEntity );	// P15ca.21

	entvars_t *pev = &pEntity->v;

	pPlayer = GetClassPtr((CBasePlayer *)pev);
	pPlayer->SetCustomDecalFrames(-1); // Assume none;

	// Allocate a CBasePlayer for pev, and call spawn
	pPlayer->Spawn() ;
	TF_ForcePlayerModelKey( pPlayer );	// P12z

	// Reset interpolation during first frame
	pPlayer->pev->effects |= EF_NOINTERP;
	tf_player_marks_server::OnPutInServer( ENTINDEX( pEntity ));	// P15ch.1
	tf_hostage_hp_server::OnPutInServer( ENTINDEX( pEntity ));	// P15cu.1
	tf_name_tags_server::OnPutInServer( ENTINDEX( pEntity ));	// P15ca.20: a full TFTags send
	pPlayer->m_tfChatFlood.Reset();	// P15co.1
	tf_chat_server::OnPutInServer( pPlayer );	// P15co.3: the chat roster: everybody else learns his chat id
}

//// HOST_SAY
// String comes in as
// say blah blah blah
// or as
// blah blah blah
//
static void Host_SayStock( edict_t *pEntity, int teamonly )	// P15co.1: the single-player path; multiplayer goes through tf_chat_server::Say
{
	CBasePlayer *client;
	int		j;
	char	*p, *pc;
	char	text[128];
	char    szTemp[256];
	const char *cpSay = "say";
	const char *cpSayTeam = "say_team";
	const char *pcmd = CMD_ARGV(0);

	// We can get a raw string now, without the "say " prepended
	if ( CMD_ARGC() == 0 )
		return;

	entvars_t *pev = &pEntity->v;
	CBasePlayer* player = GetClassPtr((CBasePlayer *)pev);

	// Not yet.
	if ( player->m_flNextChatTime > gpGlobals->time )
		 return;

	if ( !stricmp( pcmd, cpSay) || !stricmp( pcmd, cpSayTeam ) )
	{
		if ( CMD_ARGC() >= 2 )
		{
			p = (char *)CMD_ARGS();
		}
		else
		{
			// say with a blank message, nothing to do
			return;
		}
	}
	else  // Raw text, need to prepend argv[0]
	{
		if ( CMD_ARGC() >= 2 )
		{
			sprintf( szTemp, "%s %s", ( char * )pcmd, (char *)CMD_ARGS() );
		}
		else
		{
			// Just a one word command, use the first word...sigh
			sprintf( szTemp, "%s", ( char * )pcmd );
		}
		p = szTemp;
	}

	// remove quotes if present
	if (*p == '"')
	{
		p++;
		p[strlen(p)-1] = 0;
	}

	// make sure the text has content
	for (pc = p; pc != NULL && *pc != 0; pc++)
	{
		if (!std::isspace(*pc, std::locale("en_US.UTF8")))
		{
			pc = NULL;	// we've found an alphanumeric character,  so text is valid
			break;
		}
	}
	if (pc != NULL)
		return;  // no character found, so say nothing

	// turn on color set 2  (color on,  no sound)
	if ( teamonly )
		sprintf( text, "%c(TEAM) %s: ", 2, STRING( pEntity->v.netname ) );
	else
		sprintf( text, "%c%s: ", 2, STRING( pEntity->v.netname ) );

	j = sizeof(text) - 2 - strlen(text);  // -2 for /n and null terminator
	if ( (int)strlen(p) > j )
		p[j] = 0;

	strcat( text, p );
	strcat( text, "\n" );


	player->m_flNextChatTime = gpGlobals->time + CHAT_INTERVAL;

	// loop through all players
	// Start with the first player.
	// This may return the world in single player if the client types something between levels or during spawn
	// so check it, or it will infinite loop

	client = NULL;
	while ( ((client = (CBasePlayer*)UTIL_FindEntityByClassname( client, "player" )) != NULL) && (!FNullEnt(client->edict())) ) 
	{
		if ( !client->pev )
			continue;
		
		if ( client->edict() == pEntity )
			continue;

		if ( !(client->IsNetClient()) )	// Not a client ? (should never be true)
			continue;

		if ( teamonly && g_pGameRules->PlayerRelationship(client, CBaseEntity::Instance(pEntity)) != GR_TEAMMATE )
			continue;

		MESSAGE_BEGIN( MSG_ONE, gmsgSayText, NULL, client->pev );
			WRITE_BYTE( ENTINDEX(pEntity) );
			WRITE_STRING( text );
		MESSAGE_END();

	}

	// print to the sending client
	MESSAGE_BEGIN( MSG_ONE, gmsgSayText, NULL, &pEntity->v );
		WRITE_BYTE( ENTINDEX(pEntity) );
		WRITE_STRING( text );
	MESSAGE_END();

	// echo to server console
	g_engfuncs.pfnServerPrint( text );

	char * temp;
	if ( teamonly )
		temp = "say_team";
	else
		temp = "say";
	
	UTIL_LogPrintf( "\"%s<%i><%s><%i>\" %s \"%s\"\n", 
		STRING( pEntity->v.netname ), 
		GETPLAYERUSERID( pEntity ),
		GETPLAYERAUTHID( pEntity ),
		GETPLAYERUSERID( pEntity ),
		temp,
		p );
}


/*
===========
ClientCommand
called each time a player uses a "cmd" command
============
*/
extern float g_flWeaponCheat;

// P11j: give reads sv_cheats live, so turning it on or off takes effect at once (impulse 101 and fov still read it at map load)
static bool TF_CheatsAllowed( void )
{
	return g_flWeaponCheat != 0.0f || CVAR_GET_FLOAT( "sv_cheats" ) != 0.0f;
}

// Use CMD_ARGV,  CMD_ARGV, and CMD_ARGC to get pointers the character string command.
void ClientCommand( edict_t *pEntity )
{
	static int requestID = 0;
	const char *pcmd = CMD_ARGV(0);
	const char *pstr;

	// Is the client spawned yet?
	if ( !pEntity->pvPrivateData )
		return;

	entvars_t *pev = &pEntity->v;

	if ( FStrEq(pcmd, "say" ) || FStrEq(pcmd, "say_team" ) )
	{
		// P15co.1: multiplayer chat (channels, flood gate, receivers chosen by the server); single-player keeps the stock path
		if ( g_pGameRules && g_pGameRules->IsMultiplayer() )
			tf_chat_server::Say( GetClassPtr((CBasePlayer *)pev), FStrEq(pcmd, "say_team" ) ? tf_chat::Channel::Team : tf_chat::Channel::Everyone, CMD_ARGS(), "client" );
		else
			Host_SayStock( pEntity, FStrEq(pcmd, "say_team" ) ? 1 : 0 );
	}
	else if ( tf_loadout_server::ClientCommand( GetClassPtr((CBasePlayer *)pev), pcmd ) )
	{
		// P15aq.3: tf_loadout_apply <wire> / tf_loadout_status (handled in tf_loadout_server)
	}
	else if ( FStrEq(pcmd, "tf_killcam_over" ) )
	{
		tf_killcam_server::ClientOver( GetClassPtr((CBasePlayer *)pev) );	// P15ca.18.4: the replay ended on his client: the live game may return
	}
	else if ( FStrEq(pcmd, "tf_killcam_ready" ) )
	{
		tf_killcam_server::ClientReady( GetClassPtr((CBasePlayer *)pev) );	// P15ca.14
	}
	else if ( tf_map_vote_server::ClientCommand( GetClassPtr((CBasePlayer *)pev), pcmd ) )
	{
		// P15ca.17: tf_vote <n> (the end-of-match vote)
	}
	else if ( FStrEq(pcmd, "fullupdate" ) )
	{
		GetClassPtr((CBasePlayer *)pev)->ForceClientDllUpdate(); 
	}
/*
	else if ( FStrEq(pcmd, "querycvar" ) )
	{
		QUERY_CLIENT_CVAR_VALUE( pEntity, CMD_ARGV(1));
	}
	else if ( FStrEq(pcmd, "querycvar2" ) )
	{
		QUERY_CLIENT_CVAR_VALUE2( pEntity, CMD_ARGV(1), requestID++ );
	}
*/
	else if ( FStrEq(pcmd, "give" ) )
	{
		// P11j: give needs sv_cheats 1, read live (no map reload), for any player. A TF weapon code or classname replaces the
		// weapon in that slot; any other argument keeps the old behaviour.
		if ( TF_CheatsAllowed() )
		{
			CBasePlayer *pPlayer = GetClassPtr((CBasePlayer *)pev);
			const bool bGunGameRefused = tf_gungame_server::RefusesGive( pPlayer );	// P15cz.2 (D2.6): the real game refuses give in a Gun game match
#ifdef TF_DEV_TESTS
			tf_gungame_server::DevGiveScope devGive;	// P15cz.2 (D2.6): the test build's give passes the Gun game refusals
			tf_ghost_server::DevGrantScope devGrant;	// P15cf.6 (D6.6): an evidence run may give a Ghost Rebel anything (test build only)
#endif
			if ( bGunGameRefused )
			{
				ClientPrint( pev, HUD_PRINTCONSOLE, "give: not allowed in Gun game\n" );
			}
			else if ( CMD_ARGC() < 2 )
			{
				ClientPrint( pev, HUD_PRINTCONSOLE, "usage: give <weapon-code or classname>\n" );
				for ( int i = 0; i < tf_weapon_registry::Count(); i++ )
					ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "TF weapons: %s\n", tf_weapon_registry::At( i ).code ));
			}
			else if ( const tf_weapon_registry::WeaponEntry *entry = tf_weapon_registry::Resolve( CMD_ARGV(1) ) )
			{
				pPlayer->TF_GiveWeapon( *entry );
			}
			else
			{
				int iszItem = ALLOC_STRING( CMD_ARGV(1) );	// Make a copy of the classname
				pPlayer->GiveNamedItem( STRING(iszItem) );
			}
		}
		else
		{
			ClientPrint( pev, HUD_PRINTCONSOLE, "give: requires sv_cheats 1\n" );
		}
	}
#ifdef TF_DEV_TESTS
	else if ( FStrEq( pcmd, "tf_dev_armoury" ))
	{
		// P12e (dev builds only): tf_dev_armoury <item> [count] [distance] spawns an armoury (default 64 units) in front of the player, so items 25, 29 and 101,
		// counts other than 1 and unmapped numbers can be tried on a map that has none. Needs sv_cheats 1.
		if ( !TF_CheatsAllowed() )
		{
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_armoury: requires sv_cheats 1\n" );
		}
		else if ( CMD_ARGC() < 2 )
		{
			ClientPrint( pev, HUD_PRINTCONSOLE, "usage: tf_dev_armoury <item> [count] [distance]\n" );
		}
		else
		{
			CBasePlayer *pPlayer = GetClassPtr((CBasePlayer *)pev);
			UTIL_MakeVectors( Vector( 0.0f, pev->v_angle.y, 0.0f ));	// P13p: level (yaw only), so a row of armouries stays level whatever the view pitch
			Vector vecStart = pev->origin + gpGlobals->v_forward * ( CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 64.0f ) + gpGlobals->v_right * ( CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.0f );	// P13p: [right] offset
			Vector vecEnd = vecStart - Vector( 0, 0, 256 );
			TraceResult tr;
			UTIL_TraceLine( vecStart, vecEnd, ignore_monsters, pPlayer->edict(), &tr );

			CBaseEntity *pEnt = CreateEntityByName( "armoury_entity" );
			if ( pEnt )
			{
				pEnt->SetAbsOrigin( tr.vecEndPos );
				pEnt->pev->targetname = ALLOC_STRING( "tf_dev_armoury" );	// P13p: tf_dev_itemview prefers these
				KeyValueData kv;
				char szKey[] = "item";
				kv.szClassName = (char *)"armoury_entity";
				kv.szKeyName = szKey;
				kv.szValue = (char *)CMD_ARGV( 1 );
				kv.fHandled = FALSE;
				pEnt->KeyValue( &kv );
				if ( CMD_ARGC() > 2 )
				{
					char szCount[] = "count";
					kv.szKeyName = szCount;
					kv.szValue = (char *)CMD_ARGV( 2 );
					kv.fHandled = FALSE;
					pEnt->KeyValue( &kv );
				}
				const int iNew = atoi( CMD_ARGV( 1 ));
				ALERT( at_aiconsole, "tf_dev_armoury: player at (%g %g %g) angles (%g %g) ground=%d\n", pev->origin.x, pev->origin.y, pev->origin.z,
					pev->v_angle.x, pev->v_angle.y, ( pev->flags & FL_ONGROUND ) ? 1 : 0 );
				const bool bKept = tf_armoury::Find( iNew ) != NULL;
				DispatchSpawn( pEnt->edict());
				ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "tf_dev_armoury: item %d count %s -> %s\n", iNew,
					CMD_ARGC() > 2 ? CMD_ARGV( 2 ) : "-", bKept ? "kept" : "removed" ));
			}
		}
	}
	else if ( FStrEq( pcmd, "tf_dev_trigger" ))
	{
		// P12i (dev builds only): prints the firing mode state of every weapon the calling player owns. A test aid only: there is no set (P12i A14).
		CBasePlayer *pPlayer = GetClassPtr( (CBasePlayer *)pev );
		for ( int i = 0; i < MAX_ITEM_TYPES; i++ )
		{
			for ( CBasePlayerItem *item = pPlayer->m_rgpPlayerItems[i]; item; item = item->m_pNext )
			{
				CBasePlayerWeapon *weapon = dynamic_cast<CBasePlayerWeapon *>( item->GetWeaponPtr() );
				if ( !weapon || !weapon->m_pWeaponContext )
					continue;
				CBaseWeaponContext *ctx = weapon->m_pWeaponContext.get();
				const tf_weapon_registry::WeaponEntry *row = tf_weapon_registry::FindById( ctx->m_iId );
				ALERT( at_aiconsole, "TFTRIGGER state w=%s mode=%s mask=%d default=%s queued=%d\n", row ? row->code : ( ctx->WeaponLogName()), tf_trigger::ModeName( ctx->GetTriggerMode()),
					(int)ctx->SupportedTriggerModes(), tf_trigger::ModeName( ctx->DefaultTriggerMode()), ctx->AsGun() ? ctx->AsGun()->m_fReloadQueued : 0 );
			}
		}
	}
	else if ( FStrEq( pcmd, "tf_dev_itemaim" ))
	{
		// P13o (dev builds only): look at the nearest weapon lying within 256 u in front of you, so a test shot hits it. Needs sv_cheats 1.
		if ( !TF_CheatsAllowed() )
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_itemaim: requires sv_cheats 1\n" );
		else if ( !tf_item_push_server::DevAim( GetClassPtr((CBasePlayer *)pev )))
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_itemaim: no weapon within 256 units in front of you\n" );
	}
	else if ( FStrEq( pcmd, "tf_dev_setpos" ))
	{
		// P13p (dev builds only): tf_dev_setpos <x> <y> <z> [yaw] [pitch] puts you (the origin, level view) at a fixed place so a scripted screenshot run starts from the same spot. Needs sv_cheats 1.
		if ( !TF_CheatsAllowed() || CMD_ARGC() < 4 )
			ClientPrint( pev, HUD_PRINTCONSOLE, "usage (sv_cheats 1): tf_dev_setpos <x> <y> <z> [yaw] [pitch]\n" );
		else
		{
			UTIL_SetOrigin( GetClassPtr((CBasePlayer *)pev ), Vector( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 ))));
			pev->velocity = g_vecZero;
			pev->angles = pev->v_angle = Vector( CMD_ARGC() > 5 ? (float)atof( CMD_ARGV( 5 )) : 0.0f, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.0f, 0.0f );	// P15e: an optional pitch (positive looks down)
			pev->fixangle = 1;
		}
	}
	else if ( FStrEq( pcmd, "tf_dev_itemview" ))
	{
		// P13p (dev builds only): tf_dev_itemview <weaponId> [distance] [elevationDeg] [yawDeg] puts you (use noclip) at that distance from the weapon lying in the world with that
		// weapon id (the newest one) and looks at it; yaw 0 = you are east of it. Needs sv_cheats 1. For the ground screenshots of every weapon.
		if ( !TF_CheatsAllowed() )
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_itemview: requires sv_cheats 1\n" );
		else if ( CMD_ARGC() < 2 || !tf_item_push_server::DevView( GetClassPtr((CBasePlayer *)pev ), atoi( CMD_ARGV( 1 )), CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : 60.0f,
			CMD_ARGC() > 3 ? (float)atof( CMD_ARGV( 3 )) : 35.0f, CMD_ARGC() > 4 ? (float)atof( CMD_ARGV( 4 )) : 0.0f ))
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_itemview <weaponId> [distance] [elevationDeg] [yawDeg]: no such weapon lying in the world\n" );
	}
	else if ( FStrEq( pcmd, "tf_dev_itempush" ))
	{
		// P13o (dev builds only): tf_dev_itempush <speed> [yawDeg] pushes the nearest weapon lying within 256 u in front of you along your
		// horizontal view (or yawDeg), so the slide distance can be measured without aiming. Needs sv_cheats 1.
		if ( !TF_CheatsAllowed() )
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_itempush: requires sv_cheats 1\n" );
		else if ( CMD_ARGC() < 2 )
			ClientPrint( pev, HUD_PRINTCONSOLE, "usage: tf_dev_itempush <speed> [yawDeg]\n" );
		else
		{
			CBasePlayer *pPlayer = GetClassPtr((CBasePlayer *)pev);
			if ( !tf_item_push_server::DevPush( pPlayer, (float)atof( CMD_ARGV( 1 )), CMD_ARGC() > 2 ? (float)atof( CMD_ARGV( 2 )) : -1000.0f ))
				ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_itempush: no weapon within 256 units in front of you\n" );
		}
	}
	else if ( FStrEq( pcmd, "tf_dev_mark" ))
	{
		// P15e (dev builds only): tf_dev_mark <text> logs the server time and the caller, so two scripted clients can be lined up in the log
		ALERT( at_console, "TFMARK t=%.2f player=%d %s at=(%.0f %.0f %.0f) yaw=%.0f pitch=%.0f\n", gpGlobals->time, ENTINDEX( pEntity ), CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "", pev->origin.x, pev->origin.y, pev->origin.z, pev->v_angle.y, pev->v_angle.x );
	}
	else if ( FStrEq( pcmd, "tf_dev_los" ))
	{
		// P15e (dev builds only): tf_dev_los <x> <y> <z> logs whether an eye at that point (+28 up) has a clear line to the planted bomb, to pick a hiding place behind a wall
		CPlantedC4 *b = tf_bomb::Planted();
		if ( b && CMD_ARGC() > 3 )
		{
			const Vector eye( (float)atof( CMD_ARGV( 1 )), (float)atof( CMD_ARGV( 2 )), (float)atof( CMD_ARGV( 3 )) + 28.0f );
			TraceResult tr;
			UTIL_TraceLine( eye, b->Center(), ignore_monsters, NULL, &tr );
			ALERT( at_console, "TFLOS (%s %s %s) clear=%d dist=%.0f\n", CMD_ARGV( 1 ), CMD_ARGV( 2 ), CMD_ARGV( 3 ), tr.flFraction == 1.0f ? 1 : 0, ( b->Center() - eye ).Length());
		}
	}
	else if ( FStrEq( pcmd, "tf_dev_sethealth" ))
	{
		// P15e (dev builds only): tf_dev_sethealth <n> sets your health and maximum (a bomb blast test needs players that survive). Needs sv_cheats 1.
		if ( TF_CheatsAllowed() && CMD_ARGC() > 1 )
			pev->health = pev->max_health = (float)atof( CMD_ARGV( 1 ));
	}
	else if ( FStrEq( pcmd, "tf_dev_bomb_plant" ))
	{
		// P15e (dev builds only): tf_dev_bomb_plant [a|b|here] plants an owner-less bomb at a site's centre or at your feet, as if a Rebel planted it. Bomb defuse only. Needs sv_cheats 1.
		if ( !TF_CheatsAllowed() )
			ClientPrint( pev, HUD_PRINTCONSOLE, "tf_dev_bomb_plant: requires sv_cheats 1\n" );
		else
			tf_bomb::DevPlant( GetClassPtr((CBasePlayer *)pev ), CMD_ARGC() > 1 ? CMD_ARGV( 1 ) : "here" );
	}
#endif // TF_DEV_TESTS
	else if ( FStrEq(pcmd, "fire") )
	{
		if ( g_flWeaponCheat != 0.0)
		{
			CBaseEntity *pPlayer = CBaseEntity::Instance(pEntity);
			if (CMD_ARGC() > 1)
			{
				UTIL_FireTargets(CMD_ARGV(1), pPlayer, pPlayer, USE_TOGGLE, 0);
			}
			else
			{
				TraceResult tr;
				UTIL_MakeVectors(pev->v_angle);
				UTIL_TraceLine(
					pPlayer->EyePosition(),
					pPlayer->EyePosition() + gpGlobals->v_forward * 1024,
					dont_ignore_monsters, pEntity, &tr
				);

				if (tr.pHit)
				{
					CBaseEntity *pHitEnt = CBaseEntity::Instance(tr.pHit);
					if (pHitEnt)
					{
						pHitEnt->Use(pPlayer, pPlayer, USE_TOGGLE, 0);
						ClientPrint( pev, HUD_PRINTCONSOLE, UTIL_VarArgs( "Fired %s \"%s\"\n", STRING(pHitEnt->pev->classname), STRING(pHitEnt->pev->targetname) ) );
					}
				}
			}
		}
	}
	else if ( FStrEq(pcmd, "drop" ) )
	{
		// player is dropping an item. 
		GetClassPtr((CBasePlayer *)pev)->DropPlayerItem((char *)CMD_ARGV(1));	// P15t: the tap variant (the magazine only), at once
	}
	else if ( FStrEq(pcmd, "dropreserve" ) )
	{
		// P15t: the hold variant at once (for scripts and tests): the weapon drops with the whole reserve of its ammo type
		GetClassPtr((CBasePlayer *)pev)->DropPlayerItem((char *)CMD_ARGV(1), true );
	}
	else if ( FStrEq(pcmd, "tf_dropdown" ) )
	{
		GetClassPtr((CBasePlayer *)pev)->TF_DropKeyDown();	// P15t: +tfdrop
	}
	else if ( FStrEq(pcmd, "tf_dropup" ) )
	{
		GetClassPtr((CBasePlayer *)pev)->TF_DropKeyUp();	// P15t: -tfdrop
	}
	else if ( FStrEq(pcmd, "fov" ) )
	{
		if ( g_flWeaponCheat && CMD_ARGC() > 1)
		{
			GetClassPtr((CBasePlayer *)pev)->m_iFOV = atoi( CMD_ARGV(1) );
		}
		else
		{
			CLIENT_PRINTF( pEntity, print_console, UTIL_VarArgs( "\"fov\" is \"%d\"\n", (int)GetClassPtr((CBasePlayer *)pev)->m_iFOV ) );
		}
	}
	else if ( FStrEq(pcmd, "use" ) )
	{
		GetClassPtr((CBasePlayer *)pev)->SelectItem((char *)CMD_ARGV(1));
	}
	else if (((pstr = strstr(pcmd, "weapon_")) != NULL)  && (pstr == pcmd))
	{
		GetClassPtr((CBasePlayer *)pev)->SelectItem(pcmd);
	}
	else if (FStrEq(pcmd, "lastinv" ))
	{
		GetClassPtr((CBasePlayer *)pev)->SelectLastItem();
	}
	else if ( FStrEq( pcmd, "spectate" ) && (pev->flags & FL_PROXY) )	// added for proxy support
	{
		CBasePlayer * pPlayer = GetClassPtr((CBasePlayer *)pev);

		edict_t *pentSpawnSpot = g_pGameRules->GetPlayerSpawnSpot( pPlayer );
		CBaseEntity *pSpawnSpot = CBaseEntity::Instance( pentSpawnSpot );
		pPlayer->StartObserver( pSpawnSpot->GetAbsOrigin(), pSpawnSpot->GetAbsAngles());
	}
	else if ( g_pGameRules->ClientCommand( GetClassPtr((CBasePlayer *)pev), pcmd ) )
	{
		// MenuSelect returns true only if the command is properly handled,  so don't print a warning
	}
	else if ( FStrEq(pcmd, "VModEnable") )
	{
		// clear 'Unknown command: VModEnable' in singleplayer
		return;
	}
	else
	{
		// tell the user they entered an unknown command
		char command[128];

		// check the length of the command (prevents crash)
		// max total length is 192 ...and we're adding a string below ("Unknown command: %s\n")
		strncpy( command, pcmd, 127 );
		command[127] = '\0';

		// the text is echoed to the client and used there as a printf format string: neutralise '%'
		for( char *pPercent = command; *pPercent; pPercent++ )
		{
			if( *pPercent == '%' )
				*pPercent = ' ';
		}

		// tell the user they entered an unknown command
		ClientPrint( &pEntity->v, HUD_PRINTCONSOLE, UTIL_VarArgs( "Unknown command: %s\n", command ) );
	}
}


/*
========================
ClientUserInfoChanged

called after the player changes
userinfo - gives dll a chance to modify it before
it gets sent into the rest of the engine.
========================
*/
void ClientUserInfoChanged( edict_t *pEntity, char *infobuffer )
{
	// Is the client spawned yet?
	if ( !pEntity->pvPrivateData )
		return;

	// msg everyone if someone changes their name,  and it isn't the first time (changing no name to current name)
	if ( pEntity->v.netname && STRING(pEntity->v.netname)[0] != 0 && !FStrEq( STRING(pEntity->v.netname), g_engfuncs.pfnInfoKeyValue( infobuffer, "name" )) )
	{
		char sName[256];
		char *pName = g_engfuncs.pfnInfoKeyValue( infobuffer, "name" );
		strncpy( sName, pName, sizeof(sName) - 1 );
		sName[ sizeof(sName) - 1 ] = '\0';

		// First parse the name and remove any %'s
		for ( char *pApersand = sName; pApersand != NULL && *pApersand != 0; pApersand++ )
		{
			// Replace it with a space
			if ( *pApersand == '%' )
				*pApersand = ' ';
		}

		// Set the name
		g_engfuncs.pfnSetClientKeyValue( ENTINDEX(pEntity), infobuffer, "name", sName );

		char text[256];
		sprintf( text, "* %s changed name to %s\n", STRING(pEntity->v.netname), g_engfuncs.pfnInfoKeyValue( infobuffer, "name" ) );
		MESSAGE_BEGIN( MSG_ALL, gmsgSayText, NULL );
			WRITE_BYTE( ENTINDEX(pEntity) );
			WRITE_STRING( text );
		MESSAGE_END();

		UTIL_LogPrintf( "\"%s<%i><%s><%i>\" changed name to \"%s\"\n", 
			STRING( pEntity->v.netname ), 
			GETPLAYERUSERID( pEntity ), 
			GETPLAYERAUTHID( pEntity ),
			GETPLAYERUSERID( pEntity ), 
			g_engfuncs.pfnInfoKeyValue( infobuffer, "name" ) );
	}

	tf_loadout_server::OnUserInfo( GetClassPtr((CBasePlayer *)&pEntity->v), g_engfuncs.pfnInfoKeyValue( infobuffer, tf_loadout_choice::kUserInfoKey ), "userinfo" );	// P15aq.1
	g_pGameRules->ClientUserInfoChanged( GetClassPtr((CBasePlayer *)&pEntity->v), infobuffer );
	TF_ForcePlayerModelKey( GetClassPtr((CBasePlayer *)&pEntity->v) );	// P12z
}

static int g_serveractive = 0;

void ServerDeactivate( void )
{
//	ALERT( at_console, "ServerDeactivate()\n" );

	// It's possible that the engine will call this function more times than is necessary
	//  Therefore, only run it one time for each call to ServerActivate 
	if ( g_serveractive != 1 )
	{
		return;
	}

	g_serveractive = 0;

	// Peform any shutdown operations here...
	tf_chat_server::LevelEnd();	// P15co.4: the players of this level are carried, not announced again
	tf_variant_pool_server::EndMap();	// P15db.5: the pool is removed at map change
	tf_bot_manager::LevelEnd();	// P15o
	tf_nav_world::LevelShutdown();	// P14b
	WorldPhysic->FreeWorld();

	// purge all strings
	g_GameStringPool.FreeAll();
	g_GameStringPool.MakeEmptyString();
}

void ServerActivate( edict_t *pEdictList, int edictCount, int clientMax )
{
	int				i;
	CBaseEntity		*pClass;

	g_TFRadar.Reset();
	TF_Occlusion_Reset( clientMax, gpGlobals->maxEntities );	// P13q
	tf_killcam_server::Reset();	// P15ca.14
	tf_hitbox_pose::MapStart();	// P15ct.9
	tf_player_marks_server::Reset();	// P15ch.1
	tf_hostage_hp_server::Reset();	// P15cu.1
	tf_name_tags_server::Reset();	// P15ca.20

	// Every call to ServerActivate should be matched by a call to ServerDeactivate
	g_serveractive = 1;

	LinkUserMessages();

	// Clients have not been initialized yet
	for ( i = 0; i < edictCount; i++ )
	{
		if ( pEdictList[i].free )
			continue;
		
		// Clients aren't necessarily initialized until ClientPutInServer()
		if (( i > 0 && i <= clientMax ) || !pEdictList[i].pvPrivateData )
			continue;

		pClass = CBaseEntity::Instance( &pEdictList[i] );
		// Activate this entity if it's got a class & isn't dormant
		if ( pClass && !(pClass->pev->flags & FL_DORMANT) )
		{
			pClass->Activate();
		}
		else
		{
			ALERT( at_console, "Can't instance %s\n", STRING(pEdictList[i].v.classname) );
		}
	}

#ifdef TF_DEV_TESTS
	tf_intermission_server::OnServerActivate();	// P15be.1: the autospots of the dev cvar
#endif
	tf_nav_world::LevelInit();	// P14b: load maps/<map>.pwf (one TFNAV line)
	tf_chat_server::LevelStart();	// P15co.4
	tf_loadout_server::LevelStart();	// P15db.1: the variant names of every player go
	tf_variant_pool_server::BeginMap();	// P15db.5: the pool of random variants of this map load (multiplayer)
	tf_loadout_lock_server::LevelStart();	// P15da.1: every map load: 2 profile changes for everyone, the joining profile free
	tf_bot_manager::LevelStart();	// P15o: forget the controllers, load the names, re-add the quota in 2 s

	// P11a: one line per map, developer 1 and up (the per-entity lines are at developer 2)
	ALERT( at_console, "TF map filter: removed %d Half-Life entities (%d weapons, %d ammo, %d HEV items, %d NPCs, %d items, %d grenades, %d voice)\n",
		tf_map_filter::RemovedTotal(), tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HLWeapon ),
		tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HLAmmo ),
		tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HEVItem ),
		tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HLNpc ),
		tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HLItem ),
		tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HLGrenade ),
		tf_map_filter::RemovedCount( tf_map_filter::RemovedKind::HLVoice ));
	// P15b (design 3.5): one line per map, developer 1 and up
	if ( g_pGameRules )
	{
		ALERT( at_console, "TF map filter: removed bomb sites mode=%s func_bomb_target=%d info_bomb_target=%d weapon_c4=%d\n",
			tf_game_mode::Name( g_pGameRules->Mode()->Kind()), tf_map_filter::BombSiteRemoved( tf_map_filter::BombSiteKind::FuncBombTarget ),
			tf_map_filter::BombSiteRemoved( tf_map_filter::BombSiteKind::InfoBombTarget ), tf_map_filter::BombSiteRemoved( tf_map_filter::BombSiteKind::WeaponC4 ));
	}
	tf_map_filter::ResetCounters();
	tf_map_filter::SetLoadingMapEntities( false );	// run-time creation (give c4) is not a map entity
	if ( g_pGameRules )
		g_pGameRules->Mode()->OnLevelStart();	// P15b: P15e finds the bomb targets, P15f resets the rounds
	tf_kill_mark_server::OnLevelStart();	// P15ca.6: the first-kill flag and the test counters start again
	if ( g_pGameRules )
		tf_spawn_file_server::OnLevelStart( g_pGameRules->Mode()->Kind(), g_pGameRules->IsMultiplayer() != FALSE );	// P15bk.1: the CSDM spawn file of TDM and FFA

	// P12e: one armoury summary line per map (nothing on a map without armouries)
	if ( tf_armoury::MapTally().kept + tf_armoury::MapTally().removed > 0 )
	{
		char szArmoury[ 512 ];
		tf_armoury::Format( tf_armoury::MapTally(), szArmoury, sizeof( szArmoury ));
		ALERT( at_console, "TF armoury: %s\n", szArmoury );
		tf_armoury::Reset( tf_armoury::MapTally());
	}
}


/*
================
PlayerPreThink

Called every frame before physics are run
================
*/
void PlayerPreThink( edict_t *pEntity )
{
//	ALERT( at_console, "PreThink( %g, frametime %g )\n", gpGlobals->time, gpGlobals->frametime );

	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = (CBasePlayer *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->PreThink( );
}

/*
================
PlayerPostThink

Called every frame after physics are run
================
*/
void PlayerPostThink( edict_t *pEntity )
{
//	ALERT( at_console, "PostThink( %g, frametime %g )\n", gpGlobals->time, gpGlobals->frametime );

	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = (CBasePlayer *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->PostThink( );
}



void ParmsNewLevel( void )
{
}


void ParmsChangeLevel( void )
{
	// retrieve the pointer to the save data
	SAVERESTOREDATA *pSaveData = (SAVERESTOREDATA *)gpGlobals->pSaveData;

	if ( pSaveData )
		pSaveData->connectionCount = BuildChangeList( pSaveData->levelList, MAX_LEVEL_CONNECTIONS );
}


//
// GLOBALS ASSUMED SET:  g_ulFrameCount
//
#ifdef TF_DEV_TESTS
void TF_PlayerPitch_Frame( void );	// server/tf_player_pitch_test.cpp (P15cc.6)
#endif
void StartFrame( void )
{
	tf_hitbox_pose::Frame();	// P15ct.9: the stamp of this frame's packets (before the bots run their commands)
	tf_handshake_server::Reassert();	// P15ax.5
	tf_locked_server::Enforce( "frame" );	// P15ax.3: a console command, rcon or a config line never changes a locked rule
//	ALERT( at_console, "SV_Physics( %g, frametime %g )\n", gpGlobals->time, gpGlobals->frametime );

	if ( g_pGameRules )
		g_pGameRules->Think();

	tf_dropped_server::StartFrame();	// P15bd.1: the low-edict backstop, the census (test build)

	tf_bot_manager::Frame();	// P15o: the bots decide and run their user commands (the round phase is fresh)

	// P13h: the one frame of EF_NOINTERP after a duck / unduck (see CBasePlayer::TF_NetSnapFrame)
	for( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( i );
		if( pPlayer && pPlayer->IsPlayer())
			pPlayer->TF_NetSnapFrame();
	}

	// Tactical Force: minimap radar data (teammates and spotted enemies)
	g_TFRadar.Think();
	TF_Occlusion_StartFrame();	// P13q: the per frame trace budget and the TFVIS summary
	tf_ghost_server::Frame();	// P15cf.7: the still tracking of every ghost (before the kill cam records)
	tf_zombie_server::Frame();	// P15ci.2: the healing of every zombie, sv_maxspeed, the TFZombie message
	tf_killcam_server::Frame();	// P15ca.14: record every player, advance the killcam builds and streams
	tf_player_marks_server::Frame();	// P15ch.1: the TFMarks message (the player marks and the DEAD tag)
	tf_hostage_hp_server::Frame();	// P15cu.1: the TFHostHP message (the hostage health bar)
	tf_name_tags_server::Frame();	// P15ca.20: the TFTags message (the overhead teammate names)
	tf_nav_world::StartFrame();	// P14b: the search budget (test build: the debug drawing)
	tf_weather_server::Frame( gpGlobals->time );	// P15ck.7: the thunderstorm strikes (the TFThunder message)
#ifdef TF_DEV_TESTS
	TF_PlayerPitch_Frame();	// P15cc.6: tf_test_pitch
	tf_shield_server::StartFrame();	// P15az.6: tf_dev_shield_draw
	tf_hitbox_debug::Frame();	// P15ct.2: tf_dev_hitboxes
	tf_intermission_server::DevFrame();	// P15bi.2: tf_test_intermission_join
	tf_map_vote_server::DevFrame();	// P15ca.17
#endif

	if ( g_fGameOver )
		return;

	gpGlobals->teamplay = 0;
	g_ulFrameCount++;
}

void EndFrame( void )
{
	if ( g_fGameOver )
		return;

	// update physic step
	WorldPhysic->Update( gpGlobals->frametime );
}

void ClientPrecache( void )
{
	// setup precaches always needed
	
	// PRECACHE_SOUND("player/pl_jumpland2.wav");		// UNDONE: play 2x step sound
	
	PRECACHE_SOUND("player/pl_fallpain2.wav");		
	PRECACHE_SOUND("player/pl_fallpain3.wav");		
	
	PRECACHE_SOUND("player/pl_step1.wav");		// walk on concrete
	PRECACHE_SOUND("player/pl_step2.wav");
	PRECACHE_SOUND("player/pl_step3.wav");
	PRECACHE_SOUND("player/pl_step4.wav");

	PRECACHE_SOUND("common/npc_step1.wav");		// NPC walk on concrete
	PRECACHE_SOUND("common/npc_step2.wav");
	PRECACHE_SOUND("common/npc_step3.wav");
	PRECACHE_SOUND("common/npc_step4.wav");

	PRECACHE_SOUND("player/pl_metal1.wav");		// walk on metal
	PRECACHE_SOUND("player/pl_metal2.wav");
	PRECACHE_SOUND("player/pl_metal3.wav");
	PRECACHE_SOUND("player/pl_metal4.wav");

	PRECACHE_SOUND("player/pl_dirt1.wav");		// walk on dirt
	PRECACHE_SOUND("player/pl_dirt2.wav");
	PRECACHE_SOUND("player/pl_dirt3.wav");
	PRECACHE_SOUND("player/pl_dirt4.wav");

	PRECACHE_SOUND("player/pl_duct1.wav");		// walk in duct
	PRECACHE_SOUND("player/pl_duct2.wav");
	PRECACHE_SOUND("player/pl_duct3.wav");
	PRECACHE_SOUND("player/pl_duct4.wav");

	PRECACHE_SOUND("player/pl_grate1.wav");		// walk on grate
	PRECACHE_SOUND("player/pl_grate2.wav");
	PRECACHE_SOUND("player/pl_grate3.wav");
	PRECACHE_SOUND("player/pl_grate4.wav");

	PRECACHE_SOUND("player/pl_slosh1.wav");		// walk in shallow water
	PRECACHE_SOUND("player/pl_slosh2.wav");
	PRECACHE_SOUND("player/pl_slosh3.wav");
	PRECACHE_SOUND("player/pl_slosh4.wav");

	PRECACHE_SOUND("player/pl_tile1.wav");		// walk on tile
	PRECACHE_SOUND("player/pl_tile2.wav");
	PRECACHE_SOUND("player/pl_tile3.wav");
	PRECACHE_SOUND("player/pl_tile4.wav");
	PRECACHE_SOUND("player/pl_tile5.wav");

	PRECACHE_SOUND("player/pl_swim1.wav");		// breathe bubbles
	PRECACHE_SOUND("player/pl_swim2.wav");
	PRECACHE_SOUND("player/pl_swim3.wav");
	PRECACHE_SOUND("player/pl_swim4.wav");

	PRECACHE_SOUND("player/pl_ladder1.wav");	// climb ladder rung
	PRECACHE_SOUND("player/pl_ladder2.wav");
	PRECACHE_SOUND("player/pl_ladder3.wav");
	PRECACHE_SOUND("player/pl_ladder4.wav");

	PRECACHE_SOUND("player/pl_wade1.wav");		// wade in water
	PRECACHE_SOUND("player/pl_wade2.wav");
	PRECACHE_SOUND("player/pl_wade3.wav");
	PRECACHE_SOUND("player/pl_wade4.wav");

	PRECACHE_SOUND("debris/wood1.wav");			// hit wood texture
	PRECACHE_SOUND("debris/wood2.wav");
	PRECACHE_SOUND("debris/wood3.wav");

	PRECACHE_SOUND("plats/train_use1.wav");		// use a train

	PRECACHE_SOUND("buttons/spark5.wav");		// hit computer texture
	PRECACHE_SOUND("buttons/spark6.wav");
	PRECACHE_SOUND("debris/glass1.wav");
	PRECACHE_SOUND("debris/glass2.wav");
	PRECACHE_SOUND("debris/glass3.wav");


// player gib sounds
	PRECACHE_SOUND("common/bodysplat.wav");		               

// player pain sounds
	PRECACHE_SOUND("player/pl_pain2.wav");
	PRECACHE_SOUND("player/pl_pain4.wav");
	PRECACHE_SOUND("player/pl_pain5.wav");
	PRECACHE_SOUND("player/pl_pain6.wav");
	PRECACHE_SOUND("player/pl_pain7.wav");

	tf_eye_server::ResetForMap();	// P15z: the per-model eye heights are computed once per precached player model
	tf_eye_server::PrecachePlayerModel( "models/player.mdl" );	// the fallback, and the HL corpse/monster model

	// P12z: the Counter-Strike player model (a dev asset: installed by scripts\import-dev-assets.bat, never committed)
	if( g_engfuncs.pfnGetFileSize( tf_player_anim::kPlayerModelPath ) > 0 )
	{
		tf_eye_server::PrecachePlayerModel( tf_player_anim::kPlayerModelPath );
		g_pszTfPlayerModel = tf_player_anim::kPlayerModelPath;
	}
	else
	{
		g_pszTfPlayerModel = "models/player.mdl";
		ALERT( at_console, "TFPLAYERMODEL missing path=%s fallback=models/player.mdl\n", tf_player_anim::kPlayerModelPath );
	}

	// P15c: the Special Force model (a dev asset, like terror); without it Special Force uses terror (one log line per map)
	if( g_engfuncs.pfnGetFileSize( "models/player/sas/sas.mdl" ) > 0 )
	{
		tf_eye_server::PrecachePlayerModel( "models/player/sas/sas.mdl" );
		tf_mode::NoteSpecialForceModel( true );
	}
	else
		tf_mode::NoteSpecialForceModel( false );

	// P15ba.2: the VIP model (a dev asset, imported with as_oilrig); without it the VIP wears the Special Force model (one log line per map)
	if( g_engfuncs.pfnGetFileSize( tf_vip_server::kModelPath ) > 0 )
	{
		tf_eye_server::PrecachePlayerModel( tf_vip_server::kModelPath );
		tf_vip_server::NoteModel( true );
	}
	else
		tf_vip_server::NoteModel( false );

	tf_zombie_server::Precache();	// P15ci.2: the zombie player model, the class hand model and sounds (a Zombie match only)

	// hud sounds

	PRECACHE_SOUND("common/wpn_hudoff.wav");
	PRECACHE_SOUND("common/wpn_hudon.wav");
	PRECACHE_SOUND("common/wpn_moveselect.wav");
	PRECACHE_SOUND("common/wpn_select.wav");
	PRECACHE_SOUND("common/wpn_denyselect.wav");


	// geiger sounds

	PRECACHE_SOUND("player/geiger6.wav");
	PRECACHE_SOUND("player/geiger5.wav");
	PRECACHE_SOUND("player/geiger4.wav");
	PRECACHE_SOUND("player/geiger3.wav");
	PRECACHE_SOUND("player/geiger2.wav");
	PRECACHE_SOUND("player/geiger1.wav");

	if (giPrecacheGrunt)
		UTIL_PrecacheOther("monster_human_grunt");
}

/*
===============
GetGameDescription

Returns the descriptive name of this .dll.  E.g., Half-Life, or Team Fortress 2
===============
*/
const char *GetGameDescription()
{
	char		token[256];
	char		game[128];
	char		version[32];
	static char	text[128];
	
	char *afile = (char *)LOAD_FILE( "gameinfo.txt", NULL );
	char *pfile = afile;

	if( pfile )
	{
		Q_strncpy( game, "Xash", sizeof( game ));
		version[0] = '\0';

		while ( pfile )
		{
			pfile = COM_ParseFile( pfile, token );

			if( !Q_stricmp( token, "title" )) 
			{                                          
				pfile = COM_ParseFile( pfile, token );
				Q_strncpy( game, token, sizeof( game ));
			}
			else if( !Q_stricmp( token, "version" )) 
			{                                          
				pfile = COM_ParseFile(pfile, token);
				Q_strncpy( version, token, sizeof( version ));
			}
		}

		Q_snprintf( text, sizeof( text ), "%s %s", game, version );
		FREE_FILE( afile );
		return text;
	}

	return "Xash";
}

/*
================
Sys_Error

Engine is going to shut down, allows setting a breakpoint in game .dll to catch that occasion
================
*/
void Sys_Error( const char *error_string )
{
	// Default case, do nothing.  MOD AUTHORS:  Add code ( e.g., _asm { int 3 }; here to cause a breakpoint for debugging your game .dlls
}

/*
================
PlayerCustomization

A new player customization has been registered on the server
UNDONE:  This only sets the # of frames of the spray can logo
animation right now.
================
*/
void PlayerCustomization( edict_t *pEntity, customization_t *pCust )
{
	entvars_t *pev = &pEntity->v;
	CBasePlayer *pPlayer = (CBasePlayer *)GET_PRIVATE(pEntity);

	if (!pPlayer)
	{
		ALERT(at_console, "PlayerCustomization:  Couldn't get player!\n");
		return;
	}

	if (!pCust)
	{
		ALERT(at_console, "PlayerCustomization:  NULL customization!\n");
		return;
	}

	switch (pCust->resource.type)
	{
	case t_decal:
		// P15bj.1: sprays are not supported: an uploaded logo is never used (the player keeps no custom decal frames)
		ALERT( at_aiconsole, "TFSPRAY custom logo ignored player=%d\n", pPlayer->entindex( ));
		break;
	case t_sound:
	case t_skin:
	case t_model:
		// Ignore for now.
		break;
	default:
		ALERT(at_console, "PlayerCustomization:  Unknown customization type!\n");
		break;
	}
}

/*
================
SpectatorConnect

A spectator has joined the game
================
*/
void SpectatorConnect( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBaseSpectator *pPlayer = (CBaseSpectator *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->SpectatorConnect( );
}

/*
================
SpectatorConnect

A spectator has left the game
================
*/
void SpectatorDisconnect( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBaseSpectator *pPlayer = (CBaseSpectator *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->SpectatorDisconnect( );
}

/*
================
SpectatorConnect

A spectator has sent a usercmd
================
*/
void SpectatorThink( edict_t *pEntity )
{
	entvars_t *pev = &pEntity->v;
	CBaseSpectator *pPlayer = (CBaseSpectator *)GET_PRIVATE(pEntity);

	if (pPlayer)
		pPlayer->SpectatorThink( );
}

////////////////////////////////////////////////////////
// PAS and PVS routines for client messaging
//

/*
================
SetupVisibility

A client can have a separate "view entity" indicating that his/her view should depend on the origin of that
view entity.  If that's the case, then pViewEntity will be non-NULL and will be used.  Otherwise, the current
entity's origin is used.  Either is offset by the view_ofs to get the eye position.

From the eye position, we set up the PAS and PVS to use for filtering network messages to the client.  At this point, we could
 override the actual PAS or PVS values, or use a different origin.

NOTE:  Do not cache the values of pas and pvs, as they depend on reusable memory in the engine, they are only good for this one frame
================
*/
void SetupVisibility( edict_t *pViewEntity, edict_t *pClient, unsigned char **pvs, unsigned char **pas )
{
	Vector org;
	edict_t *pView = pClient;

	// Find the client's PVS
	if ( pViewEntity )
	{
		pView = pViewEntity;
	}

	if ( pClient->v.flags & FL_PROXY )
	{
		*pvs = NULL;	// the spectator proxy sees
		*pas = NULL;	// and hears everything
		return;
	}

	if( pView->v.effects & EF_MERGE_VISIBILITY )
	{
		org = pView->v.origin;
	}
	else
	{
		org = pView->v.origin + pView->v.view_ofs;
		if ( pView->v.flags & FL_DUCKING )
		{
			org = org + ( VEC_HULL_MIN - VEC_DUCK_HULL_MIN );
		}
	}

	*pas = ENGINE_SET_PAS ( (float *)&org );	// P15ca.14: the sound stays at the victim's own position
	{
		Vector cam;
		if( tf_killcam_server::CameraOrigin( pClient, cam ))
			org = cam;	// P15ca.14: a killcam sends what lies near the replay eye
	}
	*pvs = ENGINE_SET_PVS ( (float *)&org );

	if( !( pView->v.effects & EF_MERGE_VISIBILITY ))
		TF_Occlusion_SetView( pClient, pViewEntity, org );	// P13q: the view of this packet (the portal pass does not overwrite it)
}

#include "entity_state.h"

/*
AddToFullPack

Return 1 if the entity state has been filled in for the ent and the entity will be propagated to the client, 0 otherwise

state is the server maintained copy of the state info that is transmitted to the client
a MOD could alter values copied into state to send the "host" a different look for a particular entity update, etc.
e and ent are the entity that is being added to the update, if 1 is returned
host is the player's edict of the player whom we are sending the update to
player is 1 if the ent/e is a player and 0 otherwise
pSet is either the PAS or PVS that we previous set up.  We can use it to ask the engine to filter the entity against the PAS or PVS.
we could also use the pas/ pvs that we set in SetupVisibility, if we wanted to.  Caching the value is valid in that case, but still only for the current frame
*/
int AddToFullPack( struct entity_state_s *state, int e, edict_t *ent, edict_t *host, int hostflags, int player, unsigned char *pSet )
{
	int	i;

	// P15be.1 (D5, D7): an info_intermission is sent to every client, invisibly, whatever the PVS; only that class takes this branch, every other decision below is unchanged
	if ( tf_intermission_server::IsSpot( ent ))
		return tf_intermission_server::FillSpotState( state, e, ent );

	// don't send if flagged for NODRAW and it's not the host getting the message
	if ( ( ent->v.effects == EF_NODRAW ) && ( ent != host ) )
		return 0;

	// Ignore ents without valid / visible models
	// P15ca.15: a spectator has no model (his body is in the body queue) but his own entity must still reach him: the packet carries his observer fields to the client (HUD_TxferLocalOverrides)
	if ( ( !ent->v.modelindex || !STRING( ent->v.model ) ) && !( ent == host && tf_spectate::IsSpectating( dynamic_cast<CBasePlayer *>( CBaseEntity::Instance( ent )))))
		return 0;

	// Don't send spectators to other players
	if ( ( ent->v.flags & FL_SPECTATOR ) && ( ent != host ) )
	{
		return 0;
	}

	CBaseEntity *pEntity = CBaseEntity::Instance( ent );

	if( !pEntity )
	{
		return 0;
	}

	// P15e (design 3.9): the position of the bomb (the planted bomb, a dropped C4) is only sent to the clients allowed to know it, whatever tf_anti_wallhack says
	if ( ent != host && pEntity->TF_BombKind() != 0 )
	{
		if ( !tf_bomb_vis::AllowsEntity( pEntity, (CBasePlayer *)CBaseEntity::Instance( host )))
			return 0;
	}

	// Ignore if not the host and not touching a PVS/PAS leaf
	// If pSet is NULL, then the test will always succeed and the entity will be added to the update
	if ( ent != host )
	{
		if ( !ENGINE_CHECK_VISIBILITY( (const struct edict_s *)ent, pSet ) )
		{
			if( FBitSet( ent->v.effects, EF_PROJECTED_LIGHT ))
			{
				// projected light have second PVS point so we must check her too
				if ( !ENGINE_CHECK_VISIBILITY( (const struct edict_s *)ent->v.enemy, pSet ) )
					return 0;				
			}
			else
			{
				return 0;
			}
		}
	}

	// Don't send entity to local client if the client says it's predicting the entity itself.
	if ( ent->v.flags & FL_SKIPLOCALHOST )
	{
		if ( ( hostflags & 1 ) && ( ent->v.owner == host ) )
			return 0;
	}
	
	// P15ca.14: while a killcam streams or plays no live player, item or bomb is sent to this client (the replay carries only what the killer saw)
	if ( ent != host && pEntity->TF_OcclusionClass() != 0 && tf_killcam_server::InKillcam( host ))
		return 0;
	const bool tfNotePlayer = ent != host && player != 0;	// P15cc.2: the hold log and the hold test
	// P15ca.18.3: a killcam shows only the past: no live NPC, grenade, projectile or effect entity either
	if ( ent != host && tf_killcam_gate::DropsEntity( ent, host ))
		return 0;

	// P13q: a player or an item lying in the world that the client cannot see is not sent (anti-wallhack); a hidden player whose shadow falls in sight is sent shadow-only
	const tf_occlusion::Decision occlusion = TF_Occlusion_Decide( ent, pEntity, host, hostflags, pSet );
	// P15cf.7 (D7.4): a still ghost is not sent to a Special Force (or no-team) client at all; a moving one is sent faded (the shadow-only send is dropped: a ghost has no shadow)
	// P15cg.2 (D2.1, D2.2): a ghost is never sent to a Rebel client, except as the camera-only entity of the spectator who watches him (sent whatever the occlusion says)
	int tfGhostAmt = 0;
	const tf_ghost_server::SendDecision tfGhost = ent != host && player != 0 ? tf_ghost_server::Decide( host, ent, tfGhostAmt ) : tf_ghost_server::SendDecision::NotGhost;
	if ( occlusion == tf_occlusion::Decision::Culled && tfGhost != tf_ghost_server::SendDecision::CameraOnly )
	{
		if ( tfNotePlayer ) tf_killcam_server::NotePlayer( host, ent, tf_killcam_server::PlayerNote::Culled );
		return 0;
	}
	if ( tfGhost == tf_ghost_server::SendDecision::NotSent || ( tfGhost == tf_ghost_server::SendDecision::Faded && occlusion == tf_occlusion::Decision::ShadowOnly ))
	{
		if ( tfNotePlayer ) tf_killcam_server::NotePlayer( host, ent, tf_killcam_server::PlayerNote::Culled );
		return 0;
	}
	// P15ck.6 (D6.4): in weather fog a player or NPC beyond the fog's almost-opaque distance is not sent to a human viewer (anti-wallhack: the fog hides him from everyone equally; a bot is exempt,
	// its sight is capped in tf_bot_perception::Sees). Applied last: it only turns a sent entity into a culled one; the ghost camera-only send for a spectator keeps its own rule.
	if ( tfGhost != tf_ghost_server::SendDecision::CameraOnly && ent != host && tf_weather_server::FogCulls( host, ent, player, hostflags, pSet != NULL ))
	{
		if ( tfNotePlayer ) tf_killcam_server::NotePlayer( host, ent, tf_killcam_server::PlayerNote::Culled );
		return 0;
	}
	if ( tfNotePlayer )
		tf_killcam_server::NotePlayer( host, ent, occlusion == tf_occlusion::Decision::ShadowOnly ? tf_killcam_server::PlayerNote::ShadowOnly : tf_killcam_server::PlayerNote::Sent );
	if ( ent != host && pEntity->TF_BombKind() == 2 )
		tf_bomb_vis::NoteSent( ENTINDEX( host ), gpGlobals->time );	// P15e B4: the blink goes only to clients that were sent the planted bomb

	if ( host->v.groupinfo )
	{
		UTIL_SetGroupTrace( host->v.groupinfo, GROUP_OP_AND );

		// Should always be set, of course
		if ( ent->v.groupinfo )
		{
			if ( g_groupop == GROUP_OP_AND )
			{
				if ( !(ent->v.groupinfo & host->v.groupinfo ) )
					return 0;
			}
			else if ( g_groupop == GROUP_OP_NAND )
			{
				if ( ent->v.groupinfo & host->v.groupinfo )
					return 0;
			}
		}

		UTIL_UnsetGroupTrace();
	}

	memset( state, 0, sizeof( *state ) );

	// Assign index so we can track this entity from frame to frame and
	//  delta from it.
	state->number	  = e;
	state->entityType = ENTITY_NORMAL;
	
	// Flag custom entities.
	if ( ent->v.flags & FL_CUSTOMENTITY )
	{
		state->entityType = ENTITY_BEAM;
	}

	// 
	// Copy state data
	//

	// Round animtime to nearest millisecond
	state->animtime   = (int)(1000.0 * ent->v.animtime ) / 1000.0;

	if( state->entityType == ENTITY_BEAM )
	{
		CBeam *pBeam = (CBeam *)pEntity;
		state->origin = pBeam->GetAbsStartPos();
		state->angles = pBeam->GetAbsEndPos();
	}
	else
	{
		state->origin = pEntity->GetAbsOrigin();
		state->angles = pEntity->GetAbsAngles();
	}

	memcpy( state->mins, ent->v.mins, 3 * sizeof( float ) );
	memcpy( state->maxs, ent->v.maxs, 3 * sizeof( float ) );

	state->startpos = ent->v.startpos;
	state->endpos = ent->v.endpos;

	state->impacttime = ent->v.impacttime;
	state->starttime = ent->v.starttime;

	state->modelindex = ent->v.modelindex;
		
	state->frame      = ent->v.frame;

	state->skin       = ent->v.skin;
	state->effects    = ent->v.effects;

	// This non-player entity is being moved by the game .dll and not the physics simulation system
	//  make sure that we interpolate it's position on the client if it moves
	if( !player && ent->v.animtime && ent->v.velocity == g_vecZero && pEntity->m_hParent == NULL )
	{
		state->eflags |= EFLAG_SLERP;
	}

	state->scale	  = ent->v.scale;
	state->solid	  = ent->v.solid;
	state->colormap   = ent->v.colormap;

	state->movetype   = ent->v.movetype;
	state->sequence   = ent->v.sequence;
	state->framerate  = ent->v.framerate;
	state->body       = ent->v.body;

	for (i = 0; i < 4; i++)
	{
		state->controller[i] = ent->v.controller[i];
	}

	for (i = 0; i < 2; i++)
	{
		state->blending[i]   = ent->v.blending[i];
	}

	state->rendermode    = ent->v.rendermode;
	state->renderamt     = ent->v.renderamt; 
	state->renderfx      = ent->v.renderfx;
	state->rendercolor.r = ent->v.rendercolor.x;
	state->rendercolor.g = ent->v.rendercolor.y;
	state->rendercolor.b = ent->v.rendercolor.z;
	state->fuser1	= ent->v.fuser1;	// gaitframe
	state->fuser2	 = ent->v.fuser2; // FOV
	state->iuser1	 = ent->v.iuser1; // flags
	state->iuser2	 = ent->v.iuser2; // flags
	state->iuser3	 = ent->v.iuser3; // vertexlight cachenum
	state->iuser4	 = ent->v.iuser4; 

	// copy poseparams across network
	state->vuser1.x	= pEntity->m_flPoseParameter[0];
	state->vuser1.y	= pEntity->m_flPoseParameter[1];
	state->vuser1.z	= pEntity->m_flPoseParameter[2];
	state->vuser2.x	= pEntity->m_flPoseParameter[3];
	state->vuser2.y	= pEntity->m_flPoseParameter[4];
	state->vuser2.z	= pEntity->m_flPoseParameter[5];
	state->vuser3.x	= pEntity->m_flPoseParameter[6];
	state->vuser3.y	= pEntity->m_flPoseParameter[7];
	state->vuser3.z	= pEntity->m_flPoseParameter[8];
	state->vuser4.x	= pEntity->m_flPoseParameter[9];
	state->vuser4.y	= pEntity->m_flPoseParameter[10];
	state->vuser4.z	= pEntity->m_flPoseParameter[11];

	state->aiment = 0;
	if ( ent->v.aiment )
	{
		state->aiment = ENTINDEX( ent->v.aiment );
	}

	state->owner = 0;
	if ( ent->v.owner )
	{
		int owner = ENTINDEX( ent->v.owner );
		
		// Only care if owned by a player
		if ( owner >= 1 && owner <= gpGlobals->maxClients )
		{
			state->owner = owner;	
		}
	}

	state->onground = -1;
	if ( FBitSet( ent->v.flags, FL_ONGROUND ) && ent->v.groundentity != NULL )
	{
		state->onground = ENTINDEX( ent->v.groundentity );
	}

	// HACK:  Somewhat...
	// Class is overridden for non-players to signify a breakable glass object ( sort of a class? )
	if ( !player )
	{
		state->playerclass  = ent->v.playerclass;
		state->gaitsequence = ent->v.gaitsequence;	// P14n: an NPC firing standing plays a legs sequence (0 for every other entity)
	}

	// Special stuff for players only
	if ( player )
	{
		state->effects &= ~EF_DIMLIGHT;	// P13r: no player flashlight, whatever sets the bit (the engine and the renderer never draw one)
		memcpy( state->basevelocity, ent->v.basevelocity, 3 * sizeof( float ) );

		state->weaponmodel  = MODEL_INDEX( STRING( ent->v.weaponmodel ) );
		state->gaitsequence = ent->v.gaitsequence;
		state->spectator = ent->v.flags & FL_SPECTATOR;
		state->friction     = ent->v.friction;
		state->gravity      = ent->v.gravity;
//		state->team			= ent->v.team;
//		
		state->usehull      = ( ent->v.flags & FL_DUCKING ) ? 1 : 0;
		state->health		= ent->v.health;

		// P13e: the weapon shown on this player's back travels in playerclass (P15q: 6 bits of the 8 in delta.lst; unused for players otherwise)
		CBasePlayer *pBackPlayer = (CBasePlayer *)pEntity;
		// P13m: ... and its p_ model travels as the server's own precache index in weaponanim (12 bits); no resolvable model sends id 0 too
		int iBackId = pBackPlayer->IsPlayer() ? pBackPlayer->TF_BackWeaponId() : 0;
		const int iBackModel = iBackId ? pBackPlayer->TF_BackWeaponModelIndex( iBackId ) : 0;
		if ( !iBackModel )
			iBackId = 0;
		state->playerclass = tf_weapon_pose::PackPlayerClass( iBackId, pBackPlayer->IsPlayer() ? pBackPlayer->TF_WeaponPoseBits() : 0 );	// P15p B / P15q: id in bits 0-5, pose bits 6-7 (8 bits in delta.lst)
		state->weaponanim = iBackModel;
		state->iuser4 = pBackPlayer->IsPlayer() ? pBackPlayer->TF_AttachPacked() : 0;	// P15db.4: the Scope item of the gun in hand (bits 0-1) and of the gun on the back (bits 2-3)
		if ( pBackPlayer->IsPlayer() && ( iBackId != pBackPlayer->m_iTfBackWeaponLogged || iBackModel != pBackPlayer->m_iTfBackModelLogged ))
		{
			const tf_weapon_registry::WeaponEntry *pBackEntry = tf_weapon_registry::FindById( iBackId );
			ALERT( at_aiconsole, "TFBACK player=%d id=%d->%d model=%d %s\n", ENTINDEX( ent ), pBackPlayer->m_iTfBackWeaponLogged, iBackId, iBackModel, pBackEntry && pBackEntry->playerModel ? pBackEntry->playerModel : "-" );
			pBackPlayer->m_iTfBackWeaponLogged = iBackId;
			pBackPlayer->m_iTfBackModelLogged = iBackModel;
		}
	}

	state->weaponmodel  = MODEL_INDEX( STRING( ent->v.weaponmodel ) );
	state->team	= ent->v.team;

	if ( player && ent != host && tfGhost != tf_ghost_server::SendDecision::CameraOnly && occlusion != tf_occlusion::Decision::ShadowOnly )
		tf_hitbox_pose::NoteSent( ENTINDEX( host ), ENTINDEX( ent ), *state );	// P15ct.9: this client received this player state (the lag compensation of the pose)

	if ( tfGhost == tf_ghost_server::SendDecision::CameraOnly )
	{
		// P15cg.2 (D2.2): the entity of a hidden ghost for the camera of the Rebel spectator who watches him: nothing of him can be drawn (no weapon in hand, no back weapon, renderamt 0)
		state->renderfx = tf_occlusion::kRenderFxTfCameraOnly;
		state->rendermode = kRenderTransTexture;
		state->renderamt = 0;
		state->effects |= EF_NOSHADOW;
		state->weaponmodel = 0;
		state->weaponanim = 0;
		state->playerclass = tf_weapon_pose::PackPlayerClass( 0, tf_weapon_pose::PoseBitsOf( state->playerclass ));
		state->iuser4 = 0;	// P15db.4: no ACOG of a hidden ghost
		return 1;
	}

	if ( occlusion == tf_occlusion::Decision::ShadowOnly )
		state->renderfx = tf_occlusion::kRenderFxTfShadowOnly;	// P13q: the client draws only his shadow
	else if ( player && ent != host && tf_zombie_server::LowHealthFor( (CBasePlayer *)pEntity, (CBasePlayer *)CBaseEntity::Instance( host )))
		state->renderfx = tf_occlusion::kRenderFxTfLowHealth;	// P15ci.8: a visible zombie below 20 %: one bit for a human or side-less viewer, no health number

	// P15cf.7 (D7.4, D7.5): a living ghost casts no shadow for anybody; to an enemy he is faded to 5 - 10 %, to a Rebel 40 %
	if ( player && tf_ghost_server::NoShadow( ent ))
	{
		state->effects |= EF_NOSHADOW;
		if ( tfGhost == tf_ghost_server::SendDecision::Faded )
		{
			state->rendermode = kRenderTransTexture;
			state->renderamt = tfGhostAmt;
		}
	}

	return 1;
}

// defaults for clientinfo messages
#define	DEFAULT_VIEWHEIGHT	28

/*
===================
CreateBaseline

Creates baselines used for network encoding, especially for player data since players are not spawned until connect time.
===================
*/
void CreateBaseline( int player, int eindex, struct entity_state_s *baseline, struct edict_s *entity, int playermodelindex, vec3_t player_mins, vec3_t player_maxs )
{
	CBaseEntity *pEntity = CBaseEntity::Instance( entity );

	baseline->origin		= entity->v.origin;
	baseline->angles		= entity->v.angles;
	baseline->frame		= entity->v.frame;
	baseline->skin		= (short)entity->v.skin;
	baseline->body		= entity->v.body;

	// render information
	baseline->rendermode	= (byte)entity->v.rendermode;
	baseline->renderamt		= (byte)entity->v.renderamt;
	baseline->rendercolor.r	= (byte)entity->v.rendercolor.x;
	baseline->rendercolor.g	= (byte)entity->v.rendercolor.y;
	baseline->rendercolor.b	= (byte)entity->v.rendercolor.z;
	baseline->renderfx		= (byte)entity->v.renderfx;

	if ( player )
	{
		baseline->mins		= player_mins;
		baseline->maxs		= player_maxs;

		baseline->colormap		= eindex;
		baseline->modelindex	= playermodelindex;
		baseline->friction		= 1.0;
		baseline->movetype		= MOVETYPE_WALK;

		baseline->scale		= entity->v.scale;
		baseline->solid		= SOLID_SLIDEBOX;
		baseline->framerate		= 1.0;
		baseline->gravity		= 1.0;

	}
	else
	{
		baseline->mins		= entity->v.mins;
		baseline->maxs		= entity->v.maxs;

		baseline->sequence		= entity->v.sequence;
		baseline->colormap		= entity->v.colormap;
		baseline->modelindex	= entity->v.modelindex;//SV_ModelIndex(pr_strings + entity->v.model);
		baseline->movetype		= entity->v.movetype;

		// for correct handling EF_NOSHADOW flag for env_static
		// do this ONLY for env_static, we shouldn't place effects value
		// to baseline, otherwise it will cause bugs
		if (FBitSet(entity->v.iuser1, CF_STATIC_ENTITY)) {
			baseline->effects = entity->v.effects; 
		}

		baseline->scale		= entity->v.scale;
		baseline->solid		= entity->v.solid;
		baseline->framerate		= entity->v.framerate;
		baseline->gravity		= entity->v.gravity;
		baseline->startpos		= entity->v.startpos; // xform
		baseline->endpos		= entity->v.endpos; // misc
		baseline->iuser1		= entity->v.iuser1;	// flags
		baseline->iuser2		= entity->v.iuser2;	// flags
		baseline->iuser3		= entity->v.iuser3;	// vertexlight cachenum

		if( pEntity )
		{
			baseline->vuser1.x	= pEntity->m_flPoseParameter[0];
			baseline->vuser1.y	= pEntity->m_flPoseParameter[1];
			baseline->vuser1.z	= pEntity->m_flPoseParameter[2];
			baseline->vuser2.x	= pEntity->m_flPoseParameter[3];
			baseline->vuser2.y	= pEntity->m_flPoseParameter[4];
			baseline->vuser2.z	= pEntity->m_flPoseParameter[5];
			baseline->vuser3.x	= pEntity->m_flPoseParameter[6];
			baseline->vuser3.y	= pEntity->m_flPoseParameter[7];
			baseline->vuser3.z	= pEntity->m_flPoseParameter[8];
			baseline->vuser4.x	= pEntity->m_flPoseParameter[9];
			baseline->vuser4.y	= pEntity->m_flPoseParameter[10];
			baseline->vuser4.z	= pEntity->m_flPoseParameter[11];
		}
	}
}

typedef struct
{
	char name[32];
	int	 field;
} entity_field_alias_t;

#define FIELD_ORIGIN0			0
#define FIELD_ORIGIN1			1
#define FIELD_ORIGIN2			2
#define FIELD_ANGLES0			3
#define FIELD_ANGLES1			4
#define FIELD_ANGLES2			5

static entity_field_alias_t entity_field_alias[]=
{
	{ "origin[0]",			0 },
	{ "origin[1]",			0 },
	{ "origin[2]",			0 },
	{ "angles[0]",			0 },
	{ "angles[1]",			0 },
	{ "angles[2]",			0 },
};

void Entity_FieldInit( struct delta_s *pFields )
{
	entity_field_alias[ FIELD_ORIGIN0 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ORIGIN0 ].name );
	entity_field_alias[ FIELD_ORIGIN1 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ORIGIN1 ].name );
	entity_field_alias[ FIELD_ORIGIN2 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ORIGIN2 ].name );
	entity_field_alias[ FIELD_ANGLES0 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ANGLES0 ].name );
	entity_field_alias[ FIELD_ANGLES1 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ANGLES1 ].name );
	entity_field_alias[ FIELD_ANGLES2 ].field		= DELTA_FINDFIELD( pFields, entity_field_alias[ FIELD_ANGLES2 ].name );
}

/*
==================
Entity_Encode

Callback for sending entity_state_t info over network. 
==================
*/
void Entity_Encode( struct delta_s *pFields, const unsigned char *from, const unsigned char *to )
{
	entity_state_t *f, *t;
	int localplayer = 0;
	static int initialized = 0;

	if ( !initialized )
	{
		Entity_FieldInit( pFields );
		initialized = 1;
	}

	f = (entity_state_t *)from;
	t = (entity_state_t *)to;

	// Never send origin to local player, it's sent with more resolution in clientdata_t structure
	localplayer =  ( t->number - 1 ) == ENGINE_CURRENT_PLAYER();
	if ( localplayer )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}

	if ( ( t->impacttime != 0 ) && ( t->starttime != 0 ) )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );

		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ANGLES0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ANGLES1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ANGLES2 ].field );
	}

	if ( ( t->movetype == MOVETYPE_FOLLOW ) &&
		 ( t->aiment != 0 ) )
	{
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}
	else if ( t->aiment != f->aiment )
	{
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_SETBYINDEX( pFields, entity_field_alias[ FIELD_ORIGIN2 ].field );
	}
}

static entity_field_alias_t player_field_alias[]=
{
	{ "origin[0]",			0 },
	{ "origin[1]",			0 },
	{ "origin[2]",			0 },
};

void Player_FieldInit( struct delta_s *pFields )
{
	player_field_alias[ FIELD_ORIGIN0 ].field		= DELTA_FINDFIELD( pFields, player_field_alias[ FIELD_ORIGIN0 ].name );
	player_field_alias[ FIELD_ORIGIN1 ].field		= DELTA_FINDFIELD( pFields, player_field_alias[ FIELD_ORIGIN1 ].name );
	player_field_alias[ FIELD_ORIGIN2 ].field		= DELTA_FINDFIELD( pFields, player_field_alias[ FIELD_ORIGIN2 ].name );
}

/*
==================
Player_Encode

Callback for sending entity_state_t for players info over network. 
==================
*/
void Player_Encode( struct delta_s *pFields, const unsigned char *from, const unsigned char *to )
{
	entity_state_t *f, *t;
	int localplayer = 0;
	static int initialized = 0;

	if ( !initialized )
	{
		Player_FieldInit( pFields );
		initialized = 1;
	}

	f = (entity_state_t *)from;
	t = (entity_state_t *)to;

	// Never send origin to local player, it's sent with more resolution in clientdata_t structure
	localplayer =  ( t->number - 1 ) == ENGINE_CURRENT_PLAYER();
	if ( localplayer )
	{
		DELTA_UNSETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN2 ].field );
	}

	if ( ( t->movetype == MOVETYPE_FOLLOW ) &&
		 ( t->aiment != 0 ) )
	{
		DELTA_UNSETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN2 ].field );
	}
	else if ( t->aiment != f->aiment )
	{
		DELTA_SETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN0 ].field );
		DELTA_SETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN1 ].field );
		DELTA_SETBYINDEX( pFields, player_field_alias[ FIELD_ORIGIN2 ].field );
	}
}

#define CUSTOMFIELD_ORIGIN0			0
#define CUSTOMFIELD_ORIGIN1			1
#define CUSTOMFIELD_ORIGIN2			2
#define CUSTOMFIELD_ANGLES0			3
#define CUSTOMFIELD_ANGLES1			4
#define CUSTOMFIELD_ANGLES2			5
#define CUSTOMFIELD_SKIN			6
#define CUSTOMFIELD_SEQUENCE		7
#define CUSTOMFIELD_ANIMTIME		8

entity_field_alias_t custom_entity_field_alias[]=
{
	{ "origin[0]",			0 },
	{ "origin[1]",			0 },
	{ "origin[2]",			0 },
	{ "angles[0]",			0 },
	{ "angles[1]",			0 },
	{ "angles[2]",			0 },
	{ "skin",				0 },
	{ "sequence",			0 },
	{ "animtime",			0 },
};

void Custom_Entity_FieldInit( struct delta_s *pFields )
{
	custom_entity_field_alias[ CUSTOMFIELD_ORIGIN0 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN0 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ORIGIN1 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN1 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ORIGIN2 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN2 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANGLES0 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES0 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANGLES1 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES1 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANGLES2 ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES2 ].name );
	custom_entity_field_alias[ CUSTOMFIELD_SKIN ].field	= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_SKIN ].name );
	custom_entity_field_alias[ CUSTOMFIELD_SEQUENCE ].field= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_SEQUENCE ].name );
	custom_entity_field_alias[ CUSTOMFIELD_ANIMTIME ].field= DELTA_FINDFIELD( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANIMTIME ].name );
}

/*
==================
Custom_Encode

Callback for sending entity_state_t info ( for custom entities ) over network. 
==================
*/
void Custom_Encode( struct delta_s *pFields, const unsigned char *from, const unsigned char *to )
{
	entity_state_t *f, *t;
	int beamType;
	static int initialized = 0;

	if ( !initialized )
	{
		Custom_Entity_FieldInit( pFields );
		initialized = 1;
	}

	f = (entity_state_t *)from;
	t = (entity_state_t *)to;

	beamType = t->rendermode & 0x0f;
		
	if ( beamType != BEAM_POINTS && beamType != BEAM_ENTPOINT )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN0 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN1 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ORIGIN2 ].field );
	}

	if ( beamType != BEAM_POINTS )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES0 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES1 ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANGLES2 ].field );
	}

	if ( beamType != BEAM_ENTS && beamType != BEAM_ENTPOINT )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_SKIN ].field );
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_SEQUENCE ].field );
	}

	// animtime is compared by rounding first
	// see if we really shouldn't actually send it
	if ( (int)f->animtime == (int)t->animtime )
	{
		DELTA_UNSETBYINDEX( pFields, custom_entity_field_alias[ CUSTOMFIELD_ANIMTIME ].field );
	}
}

/*
=================
RegisterEncoders

Allows game .dll to override network encoding of certain types of entities and tweak values, etc.
=================
*/
void RegisterEncoders( void )
{
	DELTA_ADDENCODER( "Entity_Encode", Entity_Encode );
	DELTA_ADDENCODER( "Custom_Encode", Custom_Encode );
	DELTA_ADDENCODER( "Player_Encode", Player_Encode );
}

int GetWeaponData( struct edict_s *player, struct weapon_data_s *info )
{
	entvars_t *pev = &player->v;
	CBasePlayer *playerEntity = dynamic_cast<CBasePlayer*>(CBasePlayer::Instance(&player->v));
	
	memset(info, 0, MAX_LOCAL_WEAPONS * sizeof(weapon_data_t));

	if (!player)
		return 1;

	for (int i = 0; i < MAX_ITEM_TYPES; i++)
	{
		CBasePlayerItem *item = playerEntity->m_rgpPlayerItems[i];
		if (item)
		{
			while (item)
			{
				CBasePlayerWeapon *weapon = dynamic_cast<CBasePlayerWeapon*>(item->GetWeaponPtr());
				CBaseWeaponContext *ctx = weapon->m_pWeaponContext.get();
				if (weapon && ctx->UsePredicting())
				{
					ItemInfo itemInfo;
					memset(&itemInfo, 0, sizeof(itemInfo));
					weapon->GetItemInfo(&itemInfo);

					if (itemInfo.iId >= 0 && itemInfo.iId < MAX_LOCAL_WEAPONS)
					{
						weapon_data_t *data = &info[itemInfo.iId];

						data->m_iId = itemInfo.iId;
						data->m_iClip = ctx->m_iClip;
						data->m_flTimeWeaponIdle = std::max(ctx->m_flTimeWeaponIdle, -0.001f);
						data->m_flNextPrimaryAttack = std::max(ctx->m_flNextPrimaryAttack, -0.001f);
						data->m_flNextSecondaryAttack = std::max(ctx->m_flNextSecondaryAttack, -0.001f);
						data->m_fInReload = ctx->m_fInReload;
						data->m_fInSpecialReload = ctx->m_fInSpecialReload;
						data->m_fAimedDamage = ctx->AsGun() ? tf_attach_net::WeaponDataValue( ctx->AsGun()->ScopeItem()) : 0.0f;	// P15db.4: the instance's Scope item (this field was unused): the owner's prediction and view model

						const CBasePlayerGun *gun = ctx->AsGun();	// P15az.4: a non-gun sends the neutral values (the same bytes as before)
						if (gun && tf_accuracy::AccuracyFor(itemInfo.iId))
						{
							// P10a / P15dg.2: accuracy state for client prediction (no delta.lst change: the field meanings changed)
							// the engine delta encoder truncates float * 1000, so bias by 0.4 of a step to make it round
							data->fuser1 = gun->m_accuracy.crouchIdle + 0.0004f;	// s crouched, still and not firing
							data->iuser1 = gun->m_accuracy.shots;
							data->fuser4 = gun->m_accuracy.age + 0.0004f;
							data->m_fReloadTime = gun->m_accuracy.deficit + 0.004f;	// points below the cap, delta scale x100 (truncates), so bias 0.4 of a step; 0 = never sent = rested
						}
						data->iuser2 = ctx->m_fTriggerLatched;	// P11c: the trigger latch (prediction); P12i: every weapon
						data->iuser4 = gun ? gun->m_iRateOfFire : tf_rate_of_fire::kUndefined;	// P15x: the picked rate of fire (RPM), 0 = none
						data->m_flNextReload = std::max(gun ? gun->m_flShootAnimEnd : -0.001f, -0.001f);	// P12i: the end of the shoot animation (prediction)
						data->m_fInZoom = gun ? gun->m_fReloadQueued : 0;	// P12i: a reload is queued
						data->m_iWeaponState = tf_weapon_anim::PackDrawn( tf_trigger::PackNetState( ctx->GetTriggerMode(), ctx->m_fSwitchLatched, gun ? gun->m_iBurstLeft : 0 ), ctx->m_fDrawnBefore != 0 );	// P12i / P12o: mode, switch latch, burst rounds left; P15p: bit 6 = drawn before
						data->m_flPumpTime = std::max(gun ? gun->m_flBurstNext : -0.001f, -0.001f);	// P12o: the burst timer
						data->m_fNextAimBonus = 0.0f;	// P15dg.2: the old burst spread, written 0 and no longer read
						{
							// P12q: the weapon-owned part (AWP resume flag and kick, M3 reload interrupt, FAMAS kick direction) through the virtual hook
							WeaponNetExtra extra;
							ctx->WriteNetExtra(extra);
							data->iuser3 = extra.iuser3;
							data->fuser2 = extra.fuser2;
							data->fuser3 = extra.fuser3;
						}

					}
				}
				item = item->m_pNext;
			}
		}
	}
	return 1;
}

/*
=================
UpdateClientData

Data sent to current client only
engine sets cd to 0 before calling.
=================
*/
void UpdateClientData ( const struct edict_s *ent, int sendweapons, struct clientdata_s *cd )
{
	if (!ent || !ent->pvPrivateData)
		return;

	entvars_t *pev		= const_cast<entvars_t *>(&ent->v);
	CBasePlayer *player	= dynamic_cast<CBasePlayer *>(CBasePlayer::Instance(pev));

	cd->flags			= pev->flags;
	cd->health			= pev->health;
	cd->viewmodel		= MODEL_INDEX(STRING(pev->viewmodel));

	// P13n: the model indices this player is sent (weaponmodel is in its entity_state_player_t, viewmodel in clientdata_t): `tf_netmodel_debug 1` logs the client's copy, compare them
	if( player && ( (int)pev->weaponmodel != player->m_iTfNetWeaponModelLogged || cd->viewmodel != player->m_iTfNetViewModelLogged ))
	{
		player->m_iTfNetWeaponModelLogged = (int)pev->weaponmodel;
		player->m_iTfNetViewModelLogged = cd->viewmodel;
		ALERT( at_aiconsole, "TFNET server player=%d weaponmodel=%d %s viewmodel=%d %s\n", ENTINDEX( const_cast<edict_t *>( ent )), pev->weaponmodel ? MODEL_INDEX( STRING( pev->weaponmodel )) : 0, pev->weaponmodel ? STRING( pev->weaponmodel ) : "-", cd->viewmodel, pev->viewmodel ? STRING( pev->viewmodel ) : "-" );
	}
	cd->waterlevel		= pev->waterlevel;
	cd->watertype		= pev->watertype;
	cd->weapons			= 0; // not used

	// Vectors
	cd->origin			= pev->origin;
	cd->velocity		= pev->velocity;
	cd->view_ofs		= pev->view_ofs;
	cd->punchangle		= pev->punchangle;

	cd->bInDuck			= pev->bInDuck;
	cd->flTimeStepSound = pev->flTimeStepSound;
	cd->flDuckTime		= pev->flDuckTime;
	cd->flSwimTime		= pev->flSwimTime;
	cd->waterjumptime	= pev->teleport_time;

	strncpy(cd->physinfo, ENGINE_GETPHYSINFO(ent), sizeof(cd->physinfo));

	cd->maxspeed		= pev->maxspeed;
	cd->fov				= pev->fov;
	cd->weaponanim		= pev->weaponanim;
	cd->pushmsec		= pev->pushmsec;
	cd->vuser2.x = player ? (float)tf_viewmodel_opacity::EncodeCode( tf_viewmodel_opacity::SelfAmt( tf_ghost_server::ViewModelAmt( player ), pev->rendermode, pev->renderamt )) : 0.0f;	// P15cg.3: the view model takes the player's own opacity (0 = opaque)
	cd->vuser2.y = ( player && tf_zombie_server::SkillActive( player )) ? 1.0f : 0.0f;	// P15cr.1: this zombie's sprint is running (the client widens his view)
	cd->vuser2.z = player ? (float)(int)player->TF_HandScopeItem() : 0.0f;	// P15db.4: the Scope item of the gun in the hand (the view model draws the ACOG); a spectator in the in-eye view takes the watched player's below
	tf_spectate::FillClientData( player, cd );	// P15ca.15: the spectator's iuser1 / iuser2 and, in first person, the watched player's view model

	if (sendweapons && player)
	{
		cd->m_flNextAttack = player->m_flNextAttack;
		cd->vuser3.x = player->TF_PendingSwitchId();	// P15p: the weapon being switched to during a holster (0 = none); written whether or not a weapon is in hand

		CBasePlayerItem *item = player->m_pActiveItem;
		if (item)
		{
			CBasePlayerWeapon *weapon = static_cast<CBasePlayerWeapon*>(item->GetWeaponPtr());
			if (weapon && weapon->m_pWeaponContext->UsePredicting())
			{
				ItemInfo itemInfo;
				memset(&itemInfo, 0, sizeof(itemInfo));
				weapon->GetItemInfo(&itemInfo);

				cd->m_iId = itemInfo.iId;
				cd->vuser3.z = weapon->m_pWeaponContext->m_iSecondaryAmmoType;
				cd->vuser4.x = weapon->m_pWeaponContext->m_iPrimaryAmmoType;
				cd->vuser4.y = player->m_rgAmmo[weapon->m_pWeaponContext->m_iPrimaryAmmoType];
				cd->vuser4.z = player->m_rgAmmo[weapon->m_pWeaponContext->m_iSecondaryAmmoType];

			}
		}
	}
}

/*
=================
CmdStart

We're about to run this usercmd for the specified player.  We can set up groupinfo and masking here, etc.
This is the time to examine the usercmd for anything extra.  This call happens even if think does not.
=================
*/
void CmdStart( const edict_t *player, const struct usercmd_s *cmd, unsigned int random_seed )
{
	entvars_t *pev = (entvars_t *)&player->v;
	CBasePlayer *pl = ( CBasePlayer *) CBasePlayer::Instance( pev );

	if( !pl )
		return;

	if ( pl->pev->groupinfo != 0 )
	{
		UTIL_SetGroupTrace( pl->pev->groupinfo, GROUP_OP_AND );
	}

	pl->random_seed = random_seed;
	TF_Occlusion_StoreLerp( pl->edict(), cmd->lerp_msec );	// P13q: the look-ahead includes the interpolation
	tf_hitbox_pose::BeginCommand( pl, cmd );	// P15ct.9: the target poses of this command's shots are the ones this shooter's client drew
#ifdef TF_DEV_TESTS
	tf_hitbox_debug::ShotLog( pl, cmd, random_seed );
#endif
}

/*
=================
CmdEnd

Each cmdstart is exactly matched with a cmd end, clean up any group trace flags, etc. here
=================
*/
void CmdEnd ( const edict_t *player )
{
	entvars_t *pev = (entvars_t *)&player->v;
	CBasePlayer *pl = ( CBasePlayer *) CBasePlayer::Instance( pev );

	if( !pl )
		return;
	tf_hitbox_pose::EndCommand( pl );	// P15ct.9
	if ( pl->pev->groupinfo != 0 )
	{
		UTIL_UnsetGroupTrace();
	}
}

/*
================================
ConnectionlessPacket

 Return 1 if the packet is valid.  Set response_buffer_size if you want to send a response packet.  Incoming, it holds the max
  size of the response_buffer, so you must zero it out if you choose not to respond.
================================
*/
int	ConnectionlessPacket( const struct netadr_s *net_from, const char *args, char *response_buffer, int *response_buffer_size )
{
	// Parse stuff from args
	int max_buffer_size = *response_buffer_size;

	// Zero it out since we aren't going to respond.
	// If we wanted to response, we'd write data into response_buffer
	*response_buffer_size = 0;

	// Since we don't listen for anything here, just respond that it's a bogus message
	// If we didn't reject the message, we'd return 1 for success instead.
	return 0;
}

/*
================================
GetHullBounds

  Engine calls this to enumerate player collision hulls, for prediction.  Return 0 if the hullnumber doesn't exist.
================================
*/
int GetHullBounds( int hullnumber, float *mins, float *maxs )
{
	int iret = 0;

	switch ( hullnumber )
	{
	case 0:				// Normal player
		VEC_HULL_MIN.CopyToArray( mins );
		VEC_HULL_MAX.CopyToArray( maxs );
		iret = 1;
		break;
	case 1:				// Crouched player
		VEC_DUCK_HULL_MIN.CopyToArray( mins );
		VEC_DUCK_HULL_MAX.CopyToArray( maxs );
		iret = 1;
		break;
	case 2:				// Point based hull
		g_vecZero.CopyToArray( mins );
		g_vecZero.CopyToArray( maxs );
		iret = 1;
		break;
	}

	return iret;
}

/*
================================
CreateInstancedBaselines

Create pseudo-baselines for items that aren't placed in the map at spawn time, but which are likely
to be created during play ( e.g., grenades, ammo packs, projectiles, corpses, etc. )
================================
*/
void CreateInstancedBaselines ( void )
{
	int iret = 0;
	entity_state_t state;

	memset( &state, 0, sizeof( state ) );

	// Create any additional baselines here for things like grendates, etc.
	// iret = ENGINE_INSTANCE_BASELINE( pc->pev->classname, &state );

	// Destroy objects.
	//UTIL_Remove( pc );
}

/*
================================
InconsistentFile

One of the ENGINE_FORCE_UNMODIFIED files failed the consistency check for the specified player
 Return 0 to allow the client to continue, 1 to force immediate disconnection ( with an optional disconnect message of up to 256 characters )
================================
*/
int	InconsistentFile( const edict_t *player, const char *filename, char *disconnect_message )
{
	// Server doesn't care?
	if ( CVAR_GET_FLOAT( "mp_consistency" ) != 1 )
		return 0;

	// Default behavior is to kick the player
	sprintf( disconnect_message, "Server is enforcing file consistency for %s\n", filename );

	// Kick now with specified disconnect message.
	return 1;
}

/*
================================
AllowLagCompensation

 The game .dll should return 1 if lag compensation should be allowed ( could also just set
  the sv_unlag cvar.
 Most games right now should return 0, until client-side weapon prediction code is written
  and tested for them ( note you can predict weapons, but not do lag compensation, too, 
  if you want.
================================
*/
int AllowLagCompensation( void )
{
	return 1;
}

/*
================================
ShouldCollide

  Called when the engine believes two entities are about to collide. Return 0 if you
  want the two entities to just pass through each other without colliding or calling the
  touch function.
================================
*/
int ShouldCollide( edict_t *pentTouched, edict_t *pentOther )
{
	CBaseEntity *pTouch = CBaseEntity::Instance( pentTouched );
	CBaseEntity *pOther = CBaseEntity::Instance( pentOther );

	if( pTouch && pOther )
		return pOther->ShouldCollide( pTouch );

	return 1;
}
