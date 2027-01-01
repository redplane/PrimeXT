//=======================================================================
//			Copyright (C) XashXT Group 2007
//=======================================================================

#include "hud.h"
#include "tf_chat_client.h"	// P15co.1
#include "tf_killcam_client.h"
#include "tf_zombie_hud.h"
#include "tf_weather_client.h"
#include "utils.h"
#include "parsemsg.h"
#include "minimap_markers.h"
#include "hud_panels.h"
#include "hud_firemode.h"
#include "tf_loadout_client.h"
#include "tf_map_vote_client.h"
#include "tf_version_client.h"

#ifdef TF_DEV_TESTS
extern void TF_HudStyle_RegisterSelfTest( void );
extern void TF_HudTexture_RegisterSelfTest( void );	// P15ca.19
extern void TF_Occlusion_RegisterSelfTest( void );	// P13q
extern void TF_Killcam_RegisterSelfTest( void );	// P15ca.14
extern void TF_Nav_RegisterSelfTest( void );	// P14b
extern void TF_Climb_RegisterSelfTest( void );	// P15ci.5d
extern void TF_NavMesh_RegisterSelfTest( void );	// P15cb.1
extern void TF_NavDanger_RegisterSelfTest( void );	// P15cb.5
extern void TF_Bot_RegisterSelfTest( void );	// P15o
extern void TF_Grenade_RegisterSelfTest( void );	// P15ac
extern void TF_Corpse_RegisterSelfTest( void );	// P15o B
extern void TF_Gore_RegisterSelfTest( void );	// P15bp.1
extern void TF_Npc_RegisterSelfTest( void );	// P14c
extern void TF_Loadout_RegisterSelfTest( void );	// P15aq.1
extern void TF_Attach_RegisterSelfTest( void );	// P15db.1
extern void TF_Armour_RegisterSelfTest( void );	// P15bv.3
extern void TF_Hitbox_RegisterSelfTest( void );	// P15ct.9
extern void TF_DamageKind_RegisterSelfTest( void );	// P15cd.2 / P15cd.3
extern void TF_Melee_RegisterSelfTest( void );	// P15as
extern void TF_Shield_RegisterSelfTest( void );	// P15az.5
#endif
#include "tf_flash_effect.h"	// P15ag
#include "tf_hitbox_drawn.h"	// P15ct.9
#include "tf_name_tags_client.h"	// P15ca.20
#include "tf_hostage_hp_client.h"	// P15cu.1
#include "tf_sprint_fx_client.h"	// P15cr.1

// Tactical Force P12o: one-time bind migration. T becomes switch_fire_mode; if T was the spray logo (impulse 201, the HL default),
// the spray moves to J. config.cfg runs after the first VidInit, so the migration runs on the first redraw (CHud::Redraw); the engine writes config.cfg on quit.
static cvar_t *tf_binds_version = NULL;

void TF_MigrateBinds( void )
{
	static bool checked = false;
	if( checked || !tf_binds_version )
		return;
	checked = true;

	// P15t: the drop key needs a release to tell a tap from a hold, so a key bound to the plain drop command moves once to +tfdrop (the server
	// still has the drop command, the tap variant). tf_binds_version is archived: a later re-bind of drop by the player is kept.
	const float oldVersion = tf_binds_version->value;

	// P15aq.3: B opens the loadout screen (tf_loadout_menu). A new install gets it here (and from kb_def.lst on "Use defaults"); a player who already has a key
	// on that command keeps his key. Done once (tf_binds_version 3), so a later re-bind or unbind is kept.
	if( oldVersion < 3.0f )
	{
		const char *loadoutKey = gEngfuncs.Key_LookupBinding( "tf_loadout_menu" );
		if( !loadoutKey || !*loadoutKey )
		{
			gEngfuncs.pfnClientCmd( "bind b tf_loadout_menu\n" );
			gEngfuncs.Con_DPrintf( "TFBINDS key b bound to tf_loadout_menu\n" );
		}
		if( oldVersion >= 2.0f )
		{
			gEngfuncs.pfnClientCmd( "tf_binds_version 3\n" );	// nothing else to migrate for a version-2 config
			return;
		}
	}
	if( oldVersion < 2.0f )
	{
		const char *dropKey = gEngfuncs.Key_LookupBinding( "drop" );
		if( dropKey && *dropKey )
		{
			char cmd[64];
			Q_snprintf( cmd, sizeof( cmd ), "bind \"%s\" +tfdrop\n", dropKey );
			gEngfuncs.pfnClientCmd( cmd );
			gEngfuncs.Con_DPrintf( "TFBINDS key %s moved from drop to +tfdrop\n", dropKey );
		}
		gEngfuncs.pfnClientCmd( "tf_binds_version 3\n" );
		if( oldVersion >= 1.0f )
			return;
	}
	if( oldVersion >= 1.0f )
		return;

	const char *spray = gEngfuncs.Key_LookupBinding( "impulse 201" );
	const bool sprayOnT = spray && !Q_stricmp( spray, "t" );
	gEngfuncs.pfnClientCmd( "bind t switch_fire_mode\n" );
	if( sprayOnT )
		gEngfuncs.pfnClientCmd( "bind j \"impulse 201\"\n" );
	gEngfuncs.pfnClientCmd( "tf_binds_version 3\n" );
	gEngfuncs.Con_DPrintf( "TFBINDS migrated t=switch_fire_mode spray=%s\n", sprayOnT ? "j" : "unchanged" );
}

// P15t: +tfdrop / -tfdrop tell the server the drop key went down / up; the server decides tap (no reserve) or hold of 1 s (with the reserve)
static bool s_tfDropHeld = false;	// P15co.1: the drop key is held (the chat box releases it when it opens)
static void TfDropDown_f( void ) { s_tfDropHeld = true; gEngfuncs.pfnServerCmd( "tf_dropdown" ); }
static void TfDropUp_f( void ) { s_tfDropHeld = false; gEngfuncs.pfnServerCmd( "tf_dropup" ); }
void TF_DropRelease( void ) { if( s_tfDropHeld ) TfDropUp_f(); }

void CHud :: Init( void )
{
	InitHUDMessages();
	TF_Loadout_Init();	// P15aq.1: the profile file, the _tfl userinfo key
	TF_MapVote_Init();	// P15ca.17
	tf_chat_client::Init();	// P15co.1
	TF_Version_Init();	// P15ax.1: TFVERSION client log line, tf_version command
	gEngfuncs.pfnAddCommand( "+tfdrop", TfDropDown_f );
	gEngfuncs.pfnAddCommand( "-tfdrop", TfDropUp_f );
#ifdef TF_DEV_TESTS
	TF_HudStyle_RegisterSelfTest();
	TF_HudTexture_RegisterSelfTest();	// P15ca.19
	TF_Occlusion_RegisterSelfTest();	// P13q
	TF_Killcam_RegisterSelfTest();	// P15ca.14
	TF_Nav_RegisterSelfTest();	// P14b
	TF_Climb_RegisterSelfTest();	// P15ci.5d
	TF_NavMesh_RegisterSelfTest();	// P15cb.1
	TF_NavDanger_RegisterSelfTest();	// P15cb.5
	TF_Bot_RegisterSelfTest();	// P15o
	TF_Grenade_RegisterSelfTest();	// P15ac
	TF_Corpse_RegisterSelfTest();	// P15o B
	TF_Gore_RegisterSelfTest();	// P15bp.1
	TF_Npc_RegisterSelfTest();	// P14c
	TF_Loadout_RegisterSelfTest();	// P15aq.1
	TF_Attach_RegisterSelfTest();	// P15db.1
	TF_Armour_RegisterSelfTest();	// P15bv.3
	TF_Hitbox_RegisterSelfTest();	// P15ct.9
	tf_hitbox_drawn::Register();	// P15ct.9: tf_dev_hitbox_shotlog, tf_dev_hitbox_drawncheck
	TF_DamageKind_RegisterSelfTest();	// P15cd.2 / P15cd.3
	TF_Melee_RegisterSelfTest();	// P15as
	TF_Shield_RegisterSelfTest();	// P15az.5
#endif

	m_Ammo.Init();
	m_Health.Init();
	m_Geiger.Init();
	m_Train.Init();
	m_Minimap.Init();
	m_SpreadDebug.Init();
	m_ProgressBar.Init();	// P15e
	m_RoundClock.Init();	// P15f
	m_PlayerMarks.Init();	// P15ch.1
	m_Hostage.Init();	// P15cm.5
	m_Spectate.Init();	// P15ca.15
	m_BombNotify.Init();	// P15g
	m_MissionResult.Init();	// P15h
	m_KillMark.Init();	// P15ca.6
	tf_killcam_client::Init();	// P15ca.14
#ifdef TF_DEV_TESTS
	m_TestBuildTag.Init();	// P14e
#endif
	m_Crosshair.Init();
	HUD_FireModeInit();	// P12o
	tf_binds_version = CVAR_REGISTER( "tf_binds_version", "0", FCVAR_ARCHIVE | FCVAR_CLIENTDLL );
	m_SniperScope.Init();
#ifdef TF_DEV_TESTS
	m_Meter.Init();	// P15ae: after the scope overlay: its readout is drawn on top of it
#endif
	m_Message.Init();
	m_Scoreboard.Init();
	m_DeathNotice.Init();
	m_AmmoSecondary.Init();
	m_TextMessage.Init();
	m_StatusIcons.Init();
 	m_SayText.Init();
	m_Chat.Init();	// P15co.1
	m_Menu.Init();
	m_MOTD.Init();
		
	MsgFunc_ResetHUD( 0, 0, NULL );
}

CHud :: CHud() : 
	m_iSpriteCount(0), 
	m_pHudList(nullptr),
	m_pSpriteList(nullptr),
	m_pCvarDraw(nullptr),
	m_iObserverMode(0),
	m_iCurWeaponId(0),
	m_iLocalFlags(0),
	m_pCvarColorRed(nullptr),
	m_pCvarColorGreen(nullptr),
	m_pCvarColorBlue(nullptr),
	m_pCvarColorRev(nullptr),
	default_fov(nullptr),
	m_rghSprites(nullptr),
	m_rgrcRects(nullptr),
	m_rgszSpriteNames(nullptr)
{
}

CHud :: ~CHud()
{
	delete [] m_rghSprites;
	delete [] m_rgrcRects;
	delete [] m_rgszSpriteNames;

	if( m_pHudList )
	{
		HUDLIST *pList;
		while( m_pHudList )
		{
			pList = m_pHudList;
			m_pHudList = m_pHudList->pNext;
			free( pList );
		}
		m_pHudList = NULL;
	}
}

// GetSpriteIndex()
// searches through the sprite list loaded from hud.txt for a name matching SpriteName
// returns an index into the gHUD.m_rghSprites[] array
// returns -1 if sprite not found
int CHud :: GetSpriteIndex( const char *SpriteName )
{
	// look through the loaded sprite name list for SpriteName
	for( int i = 0; i < m_iSpriteCount; i++ )
	{
		if( !Q_strncmp( SpriteName, m_rgszSpriteNames + ( i * MAX_SPRITE_NAME_LENGTH ), MAX_SPRITE_NAME_LENGTH ))
			return i;
	}
	return -1; // invalid sprite
}

const client_sprite_t *CHud :: FindListSprite( const char *name, int res ) const
{
	if( !m_pSpriteList || !name ) return nullptr;
	for( int i = 0; i < m_iSpriteCountAllRes; i++ )
	{
		const client_sprite_t *p = &m_pSpriteList[i];
		if( p->iRes == res && !Q_strncmp( name, p->szName, MAX_SPRITE_NAME_LENGTH ))
			return p;
	}
	return nullptr;
}

void CHud :: VidInit( void )
{
	TF_Loadout_VidInit();	// P15aq.3
	tf_sprint_fx_client::Reset();	// P15cr.1: a new map starts with no sprint effect
	TF_MapVote_VidInit();	// P15ca.17
	TF_FlashEffect_Reset();	// P15ag
	tf_hostage_hp_client::Reset();	// P15cu.1
	tf_name_tags_client::Reset();	// P15ca.20: a new map shows no name from before
	tf_zombie_hud::Reset();	// P15ci.2
	tf_weather_client::Reset();	// P15ck.2: a new map has no plan until the server sends one
	m_tfBombState = 0;	// P15e
	m_tfBombElapsed = 0.0f;
	m_tfBombTimer = 0;
	m_tfBombStamp = 0.0;
	m_tfVipIndex = 0;	// P15ba.5
	m_tfMode = 0;	// P15b: "not bomb defuse" until the server says otherwise (bomb sites stay off the radar)
	g_MinimapMarkers.SetModeObjectives( 0 );
	int j;
	m_scrinfo.iSize = sizeof( m_scrinfo );
	GetScreenInfo( &m_scrinfo );

	// ----------
	// Load Sprites
	// ---------
	m_hHudError = 0;
	
	if( ScreenWidth < 640 )
		m_iRes = 320;
	else m_iRes = 640;
	
	// Only load this once
	if( !m_pSpriteList )
	{
		// we need to load the hud.txt, and all sprites within
		m_pSpriteList = SPR_GetList( "sprites/hud.txt", &m_iSpriteCountAllRes );

		if( m_pSpriteList )
		{
			// count the number of sprites of the appropriate res
			client_sprite_t *p = m_pSpriteList;
			m_iSpriteCount = 0;

			for( j = 0; j < m_iSpriteCountAllRes; j++ )
			{
				if( p->iRes == m_iRes )
					m_iSpriteCount++;
				p++;
			}

			// allocated memory for sprite handle arrays
 			m_rghSprites = new SpriteHandle[m_iSpriteCount];
			m_rgrcRects = new wrect_t[m_iSpriteCount];
			m_rgszSpriteNames = new char[m_iSpriteCount * MAX_SPRITE_NAME_LENGTH];

			p = m_pSpriteList;
			int index = 0;

			for( j = 0; j < m_iSpriteCountAllRes; j++ )
			{
				if( p->iRes == m_iRes )
				{
					char sz[256];
					Q_snprintf( sz, sizeof( sz ), "sprites/%s.spr", p->szSprite );
					m_rghSprites[index] = SPR_Load( sz );
					m_rgrcRects[index] = p->rc;
					Q_strncpy( &m_rgszSpriteNames[index * MAX_SPRITE_NAME_LENGTH], p->szName, MAX_SPRITE_NAME_LENGTH );

					index++;
				}
				p++;
			}
		}
		else
		{
			ALERT( at_warning, "hud.txt couldn't load\n");
			m_pCvarDraw->value = 0;
			return;
		}
	}
	else
	{
		// we have already have loaded the sprite reference from hud.txt, but
		// we need to make sure all the sprites have been loaded (we've gone through a transition, or loaded a save game)
		client_sprite_t *p = m_pSpriteList;

		for( int j = 0, index = 0; j < m_iSpriteCountAllRes; j++ )
		{
			if( p->iRes == m_iRes )
			{
				char sz[256];
				Q_snprintf( sz, sizeof( sz ), "sprites/%s.spr", p->szSprite );
				m_rghSprites[index] = SPR_Load( sz );
				index++;
			}
			p++;
		}
	}

	// assumption: number_1, number_2, etc, are all listed and loaded sequentially
	m_HUD_number_0 = GetSpriteIndex( "number_0" );
	m_iFontHeight = m_rgrcRects[m_HUD_number_0].bottom - m_rgrcRects[m_HUD_number_0].top;
	HUD_PanelsVidInit();	// P12f: small digits for the corner panels
	m_zoomMode = false;

	// loading error sprite
	m_HUD_error = GetSpriteIndex( "error" );
	m_hHudError = GetSprite( m_HUD_error );
	
	m_Ammo.VidInit();
	m_Health.VidInit();
	m_Geiger.VidInit();
	m_Train.VidInit();
	m_Minimap.VidInit();
	m_SpreadDebug.VidInit();
	m_ProgressBar.VidInit();
	m_RoundClock.VidInit();
	m_PlayerMarks.VidInit();	// P15ch.1
	m_Hostage.VidInit();	// P15cm.5
	m_Spectate.VidInit();	// P15ca.15
	m_BombNotify.VidInit();
	m_MissionResult.VidInit();	// P15h
	m_KillMark.VidInit();	// P15ca.6
	tf_killcam_client::Reset();	// P15ca.14
#ifdef TF_DEV_TESTS
	m_TestBuildTag.VidInit();
	m_Meter.VidInit();	// P15ae
#endif
	m_Crosshair.VidInit();
	m_SniperScope.VidInit();
	m_MOTD.VidInit();
	m_Message.VidInit();
	m_Scoreboard.VidInit();
	m_DeathNotice.VidInit();
	m_SayText.VidInit();
	m_Chat.VidInit();	// P15co.1
	tf_chat_client::VidInit();
	m_Menu.VidInit();
	m_AmmoSecondary.VidInit();
	m_TextMessage.VidInit();
	m_StatusIcons.VidInit();
}

void CHud::AddHudElem( CHudBase *phudelem )
{
	HUDLIST *pdl, *ptemp;

	if( !phudelem ) return;

	pdl = (HUDLIST *)malloc( sizeof( HUDLIST ));
	if( !pdl ) return;

	memset( pdl, 0, sizeof( HUDLIST ));
	pdl->p = phudelem;

	if( !m_pHudList )
	{
		m_pHudList = pdl;
		return;
	}

	ptemp = m_pHudList;

	while( ptemp->pNext )
		ptemp = ptemp->pNext;

	ptemp->pNext = pdl;
}
