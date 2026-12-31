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
//			
//  hud.h
//
// class CHud declaration
//
// CHud handles the message, calculation, and drawing the HUD
//
#ifndef HUD_H
#define HUD_H

#define RGB_REDISH		0x00FF1010 // 255, 160, 0
#define RGB_GREENISH	0x0000A000 // 0, 160, 0

#include "wrect.h"
#include "port.h"
#include "mathlib.h"
#include "cdll_int.h"
#include "cdll_dll.h"
#include "render_api.h"
#include "enginecallback.h"
#include "randomrange.h"
#include "screenfade.h"
#include "r_view.h"
#include "hud_style.h"
#include "hud_panels.h"
#include "ammo.h"
#include "color24.h"

typedef struct cvar_s	cvar_t;

#define DHN_DRAWZERO 		1
#define DHN_2DIGITS  		2
#define DHN_3DIGITS  		4
#define MIN_ALPHA	 		100
#define FADE_TIME			100

#define MAX_PLAYERS			64
#define MAX_TEAMS			64
#define MAX_TEAM_NAME		16

#define HUD_ACTIVE			1
#define HUD_INTERMISSION		2

#define MAX_PLAYER_NAME_LENGTH	32
#define MAX_MOTD_LENGTH		1536

#define ROLL_CURVE_ZERO		20	// roll less than this is clamped to zero
#define ROLL_CURVE_LINEAR		90	// roll greater than this is copied out

#define PITCH_CURVE_ZERO		10	// pitch less than this is clamped to zero
#define PITCH_CURVE_LINEAR		45	// pitch greater than this is copied out
					// spline in between
									
//
//-----------------------------------------------------
//
class CHudBase
{
public:
	int m_iFlags; // active, moving,
	virtual ~CHudBase() {}
	virtual int Init( void ) { return 0; }
	virtual int VidInit( void ) { return 0; }
	virtual int Draw(float flTime) { return 0; }
	virtual void Think(void) {}
	virtual void Reset(void) {}
	virtual void InitHUDData( void ) {} // called every time a server is connected to

};

struct HUDLIST
{
	CHudBase	*p;
	HUDLIST	*pNext;
};

//
//-----------------------------------------------------
//

#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "cl_entity.h"

//
//-----------------------------------------------------
//
class CHudAmmo: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	void Think( void );
	void Reset( void );
	int MsgFunc_CurWeapon( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_WeaponList( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_AmmoPickup( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_WeapPickup( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_ItemPickup( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_HideWeapon( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_AmmoX( const char *pszName, int iSize, void *pbuf );

	void SlotInput( int iSlot );
	void _cdecl UserCmd_Slot1( void );
	void _cdecl UserCmd_Slot2( void );
	void _cdecl UserCmd_Slot3( void );
	void _cdecl UserCmd_Slot4( void );
	void _cdecl UserCmd_Slot5( void );
	void _cdecl UserCmd_Slot6( void );
	void _cdecl UserCmd_Slot7( void );
	void _cdecl UserCmd_Slot8( void );
	void _cdecl UserCmd_Slot9( void );
	void _cdecl UserCmd_Slot10( void );
	void _cdecl UserCmd_Close( void );
	void _cdecl UserCmd_NextWeapon( void );
	void _cdecl UserCmd_PrevWeapon( void );
	const WEAPON *WeaponInHand( void ) const { return m_pWeapon; }	// P14p: the slot key rule needs the weapon in hand
private:
	float	m_fFade;
	WEAPON	*m_pWeapon;
	int	m_HUD_bucket0;
	int	m_HUD_selection;

};

//
//-----------------------------------------------------
//

class CHudAmmoSecondary: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	void Reset( void );
	int Draw( float flTime );

	int MsgFunc_SecAmmoVal( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_SecAmmoIcon( const char *pszName, int iSize, void *pbuf );

private:
	enum {
		MAX_SEC_AMMO_VALUES = 4
	};

	int m_HUD_ammoicon; // sprite indices
	int m_iAmmoAmounts[MAX_SEC_AMMO_VALUES];
	float m_fFade;
};


#include "health.h"

//
//-----------------------------------------------------
//
class CHudGeiger: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_Geiger( const char *pszName, int iSize, void *pbuf );
private:
	int m_iGeigerRange;

};

//
//-----------------------------------------------------
//
class CHudTrain: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_Train( const char *pszName, int iSize, void *pbuf );
private:
	SpriteHandle m_hSprite;
	int m_iPos;

};

class CHudMOTD : public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	void Reset( void );

	int MsgFunc_MOTD( const char *pszName, int iSize, void *pbuf );

protected:
	char m_szMOTD[MAX_MOTD_LENGTH];
	int MOTD_DISPLAY_TIME;
	float m_flActiveTill;
	int m_iLines;
};

//
//-----------------------------------------------------
//
class CHudScoreboard: public CHudBase
{
public:
	int Init( void );
	void InitHUDData( void );
	int VidInit( void );
	int Draw( float flTime );
	int DrawPlayers( int xoffset, float listslot, int nameoffset = 0, char *team = NULL ); // returns the ypos where it finishes drawing
	void UserCmd_ShowScores( void );
	void UserCmd_HideScores( void );
	int MsgFunc_ScoreInfo( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_TeamInfo( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_TeamScore( const char *pszName, int iSize, void *pbuf );
	void DeathMsg( int killer, int victim );
	bool IsVisible() const;

	int m_iNumTeams;

	int m_iLastKilledBy;
	int m_fLastKillTime;
	int m_iPlayerNum;
	int m_iShowscoresHeld;

	void GetAllPlayersInfo( void );
};

struct extra_player_info_t
{
	short frags;
	short deaths;
	short playerclass;
	short teamnumber;
	char teamname[MAX_TEAM_NAME];
};

struct team_info_t
{
	char name[MAX_TEAM_NAME];
	short frags;
	short deaths;
	short ping;
	short packetloss;
	short ownteam;
	short players;
	int already_drawn;
	int scores_overriden;
	int teamnumber;
};

//
//-----------------------------------------------------
//
class CHudDeathNotice : public CHudBase
{
public:
	int Init( void );
	void InitHUDData( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_DeathMsg( const char *pszName, int iSize, void *pbuf );
	void AddHostageKill( int killer );	// P15cm.5 (H28): the kill-feed row "<killer> -> a hostage" (the skull icon), the lifetime of a kill row

private:
	int m_HUD_d_skull;  // sprite index of skull icon
};

//
//-----------------------------------------------------
//
class CHudMenu : public CHudBase
{
public:
	int Init( void );
	void InitHUDData( void );
	int VidInit( void );
	void Reset( void );
	int Draw( float flTime );
	int MsgFunc_ShowMenu( const char *pszName, int iSize, void *pbuf );

	void SelectMenuItem( int menu_item );

	int m_fMenuDisplayed;
	int m_bitsValidSlots;
	float m_flShutoffTime;
	int m_fWaitingForMore;
};

//
//-----------------------------------------------------
//
class CHudSayText : public CHudBase
{
public:
	int Init( void );
	void InitHUDData( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_SayText( const char *pszName, int iSize, void *pbuf );
	void SayTextPrint( const char *pszBuf, int iBufSize, int clientIndex = -1 );
	void EnsureTextFitsInOneLineAndWrapIfHaveTo( int line );
private:

	struct cvar_s *m_HUD_saytext;
	struct cvar_s *m_HUD_saytext_time;
};
//
//-----------------------------------------------------
//
// Tactical Force P15co.1: the floating chat lines (hud_chat.cpp), multiplayer only
class CHudChat : public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
};
//
//-----------------------------------------------------
//

//
//-----------------------------------------------------
//
// Tactical Force P9: circular minimap (hud_minimap.cpp)
class CHudMinimap: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	void Reset( void );
	int MsgFunc_TFRadar( const char *pszName, int iSize, void *pbuf );
};

//
//-----------------------------------------------------
//
// Tactical Force P10a: tester readout of the current bullet spread (hud_spread_debug.cpp)
class CHudSpreadDebug: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFAccuracy( const char *pszName, int iSize, void *pbuf );
};

//
//-----------------------------------------------------
//
// Tactical Force P15e: the arming / defusing progress bar, the bomb state and the bomb sounds (hud_progress_bar.cpp)
class CHudProgressBar: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFBarTime( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_TFBomb( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_TFBombSnd( const char *pszName, int iSize, void *pbuf );
private:
	double m_flStart;
	double m_flEnd;
};

//
//-----------------------------------------------------
//
// Tactical Force P15g: the bomb-planted notification, top centre (hud_bomb_notify.cpp)
class CHudBombNotify: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
private:
	bool m_active;	// a planted bomb is being shown
	double m_plantAt;	// client time of the plant
	float m_hiddenAt;	// seconds since the plant at which it stopped (-1 = not hiding)
	float m_hideTimer;	// the bomb timer of that plant
	int m_lastPulse;
};

//
//-----------------------------------------------------
//
// Tactical Force P15ca.15: the spectator bar and the TFSpec message (hud_spectate.cpp)
class CHudSpectate: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFSpec( const char *pszName, int iSize, void *pbuf );
};

//
//-----------------------------------------------------
//
// Tactical Force P15f: the round clock (bottom centre) and the TFRound message (hud_round_clock.cpp)
class CHudRoundClock: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFRound( const char *pszName, int iSize, void *pbuf );
	int MsgFunc_TFMapReset( const char *pszName, int iSize, void *pbuf );	// P15j
};

// Tactical Force P15cm.5: the hostage counts of a hostage rescue round (hud_hostage.cpp): the TFHostage message (kind 0 the counts, kind 1 a hostage killed by a player)
class CHudHostage: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFHostage( const char *pszName, int iSize, void *pbuf );
	int m_alive = 0, m_rescued = 0, m_dead = 0, m_target = 0;	// the last counts the server sent (0 until then); P15cv.3: the target (0 = unknown, drawn without "/ n")
	int m_lastTeam = -2;	// the local team seen last frame: a switch to Rebel clears the counts at once
	static int LocalTeam( void );	// the local player's team number (0 none / spectator, 1 Rebel, 2 Special Force)
};

// Tactical Force P15ch.1: the player marks under the top-centre team score display (hud_player_marks.cpp)
class CHudPlayerMarks: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFMarks( const char *pszName, int iSize, void *pbuf );
	const tf_player_marks::List &Marks( void ) const { return m_list; }	// what the server sent (the Tab scoreboard DEAD tag reads it)
	const tf_player_marks::List &Effective( void );	// Marks(), or the test build's tf_dev_playermarks_fake list
	void Size( float &sideOfFrame, float &gapOfSide );	// 0.50 / 0.18, or the test build's tf_dev_playermarks_size
	bool ShownNow( void );	// the marks are drawn this frame: not hidden and the score display is the team frames
private:
	tf_player_marks::List m_list;
	tf_player_marks::List m_fake;
};

//
//-----------------------------------------------------
//
// Tactical Force P15h: the mission-result image at the end of a bomb-defuse round (hud_mission_result.cpp)
class CHudMissionResult: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFMission( const char *pszName, int iSize, void *pbuf );
	void Show( int result );	// 0 clears; 1 success, 2 failed (also the test build's tf_dev_mission)
private:
	TextureHandle m_tex[5];	// [1] mission_success, [2] mission_failed, [3] zombie_win, [4] human_win (P15ci.3)
	bool m_missingLogged[5];
	int m_result;
	double m_shownAt;
	bool m_shotPending;
};

//
//-----------------------------------------------------
//
// Tactical Force P15ca.6: the kill mark image (hud_kill_mark.cpp). TFKillMark (one byte, tf_kill_mark::Mark) comes from the server, which decides it for the acting human only.
class CHudKillMark: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	int MsgFunc_TFKillMark( const char *pszName, int iSize, void *pbuf );
	void Show( int mark );	// 0 clears; 1..16 a tf_kill_mark::Mark (also the test build's tf_dev_killmark)
private:
	static const int kCount = 17;	// tf_kill_mark::Mark::Count
	TextureHandle m_tex[kCount];
	bool m_missingLogged[kCount];
	int m_minCol[kCount], m_maxCol[kCount];	// the visible columns of each image (-1 = not measured: the canvas centre is used)
	int m_mark;
	double m_shownAt;
	bool m_shotPending;
};

//
//-----------------------------------------------------
//
// Tactical Force P14e: "TEST BUILD" tag, test build only (hud_test_build_tag.cpp)
#ifdef TF_DEV_TESTS
class CHudTestBuildTag: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
};

// Tactical Force P15ae: the client side of weapon_meter, test build only (hud_meter.cpp): tf_dev_meter_print, tf_dev_meter_clear (replaces the P15ad aim-distance tool)
class CHudMeter: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
};
#endif

//
//-----------------------------------------------------
//
// Tactical Force P10b: dynamic crosshair (hud_crosshair.cpp)
class CHudCrosshair: public CHudBase
{
public:
	struct Impl;
	int Init( void );
	int VidInit( void );
	int Draw( float flTime );
	void SetStockSprites( const WEAPON *weapon, bool onTarget );	// called by CHudAmmo instead of SetCrosshair
	void UpdateStock( void );	// CHud::Redraw, once per frame before the element loop: owns the stock crosshair
	int LastOuterExtentPx( void ) const;	// P15ad: the half-size in pixels of what Draw drew last frame (0 when nothing was drawn): the aim-distance readout sits below it
private:
	int DrawBody( float flTime );
	Impl *P( void );
	Impl *m_p = nullptr;
};

//
//-----------------------------------------------------
//
// Tactical Force P11o: the scope overlay and the mandatory movement blur state (hud_sniper_scope.cpp)
class CHudSniperScope: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw( float flTime ) { return 0; }	// the overlay is drawn by DrawOverlay (before the hud_draw check in CHud::Redraw)
	void Think( void );
	void DrawOverlay( float flTime );
};
bool HUD_SniperScopeActive( void );	// P15ca.20: the scope overlay is up (the overhead names hide)

//
//-----------------------------------------------------
//
const int maxHUDMessages = 16;

struct message_parms_t
{
	client_textmessage_t *pMessage;
	float time;
	int x, y;
	int totalWidth, totalHeight;
	int width;
	int lines;
	int lineLength;
	int length;
	int r, g, b;
	int text;
	int fadeBlend;
	float charTime;
	float fadeTime;
};

//
//-----------------------------------------------------
//
class CHudTextMessage: public CHudBase
{
public:
	int Init( void );
	static char *LocaliseTextString( const char *msg, char *dst_buffer, int buffer_size );
	static char *BufferedLocaliseTextString( const char *msg );
	char *LookupString( const char *msg_name, int *msg_dest = NULL );
	int MsgFunc_TextMsg(const char *pszName, int iSize, void *pbuf);
};

//
//-----------------------------------------------------
//
class CHudMessage: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	int Draw(float flTime);
	int MsgFunc_HudText(const char *pszName, int iSize, void *pbuf);
	int MsgFunc_GameTitle(const char *pszName, int iSize, void *pbuf);

	float FadeBlend( float fadein, float fadeout, float hold, float localTime );
	int XPosition( float x, int width, int lineWidth );
	int YPosition( float y, int height );

	void MessageAdd( const char *pName, float time );
	void MessageAdd(client_textmessage_t * newMessage );
	void MessageDrawScan( client_textmessage_t *pMessage, float time );
	void MessageScanStart( void );
	void MessageScanNextChar( void );
	void Reset( void );

private:
	client_textmessage_t *m_pMessages[maxHUDMessages];
	float m_startTime[maxHUDMessages];
	message_parms_t m_parms;
	float m_gameTitleTime;
	client_textmessage_t *m_pGameTitle;
	int m_HUD_title_life;
	int m_HUD_title_half;
};

//
//-----------------------------------------------------
//
#define MAX_SPRITE_NAME_LENGTH	32

class CHudStatusIcons: public CHudBase
{
public:
	int Init( void );
	int VidInit( void );
	void Reset( void );
	int Draw(float flTime);
	int MsgFunc_StatusIcon( const char *pszName, int iSize, void *pbuf );

	enum {
		MAX_ICONSPRITENAME_LENGTH = MAX_SPRITE_NAME_LENGTH,
		MAX_ICONSPRITES = 4,
	};


	// had to make these public so CHud could access them (to enable concussion icon)
	// could use a friend declaration instead...
	void EnableIcon( char *pszIconName, unsigned char red, unsigned char green, unsigned char blue );
	void DisableIcon( char *pszIconName );

private:
	typedef struct
	{
		char szSpriteName[MAX_ICONSPRITENAME_LENGTH];
		SpriteHandle spr;
		wrect_t rc;
		unsigned char r, g, b;
	} icon_sprite_t;

	icon_sprite_t m_IconList[MAX_ICONSPRITES];
};

//
//-----------------------------------------------------
//
class CHud
{
private:
	HUDLIST *m_pHudList;
	client_sprite_t *m_pSpriteList;
	int m_iSpriteCount;
	int m_iSpriteCountAllRes;
	float m_flMouseSensitivity;
	int m_iConcussionEffect;
	SpriteHandle m_hsprLogo;
	int m_iLogo;
public:
	float m_flTime;	 // the current client time
	float m_fOldTime;	 // the time at which the HUD was last redrawn
	double m_flTimeDelta;// the difference between flTime and fOldTime
	Vector m_vecOrigin;
	Vector m_vecAngles;
	int m_iKeyBits;
	int m_iHideHUDDisplay;
	bool m_zoomMode;
	int m_iFOV;
	int m_Teamplay;
	int m_tfBombState;	// P15e: the TFBomb state (0 none, 1 planted, 2 defused, 3 exploded); no position (design 3.6)
	float m_tfBombElapsed;	// seconds since the plant at m_tfBombStamp
	int m_tfBombTimer;	// the bomb timer in seconds
	double m_tfBombStamp;	// client time of the last TFBomb message
	int m_tfRoundPhase;	// P15f: the TFRound phase (0 idle, 1 freeze, 2 live, 3 ended)
	int m_tfRoundNumber;	// the round that runs, or ran last
	int m_tfRoundWinner;	// 0 none, 1 Rebel, 2 Special Force, 3 draw, 4 a player won (P15y free-for-all)
	int m_tfWins[3];	// round wins by team: [1] Rebel, [2] Special Force (P15s team deathmatch: the team kills)
	int m_tfKillLimit;	// P15s: the 8th byte of TFRound, the team deathmatch kill limit (0 in bomb defuse); P15y: the free-for-all frag limit
	int m_tfTopScore;	// P15y: free-for-all (m_tfMode 3): the leader's frags, TFRound byte 5
	int m_tfTopSlot;	// P15y: the leader's player index (the winner on the end screen), 0 = nobody has scored, TFRound byte 6
	double m_tfRoundEndAt;	// client time at which the phase ends (the clock)
	int m_tfVipIndex;	// P15ba.5: the TFVip message: the VIP's player index (0 = none; cleared by TFMode and VidInit)
	int m_tfMode;	// P15b: tf_game_mode::Mode from the TFMode message (0 = classic, also until the message arrives)
	int m_iRes;
	cvar_t *m_pCvarDraw;
	cvar_t *m_pCvarColorRed;
	cvar_t *m_pCvarColorGreen;
	cvar_t *m_pCvarColorBlue;
	cvar_t *m_pCvarColorRev;
	cvar_t *default_fov;
	int	m_iViewModelIndex;
	int m_iCameraMode;
	int m_iFontHeight;
	color24 m_color;

	int DrawHudNumber( int x, int y, int iFlags, int iNumber, int r, int g, int b );
	int DrawHudString( int x, int y, int iMaxX, char *szString, int r, int g, int b );
	int DrawHudStringReverse( int xpos, int ypos, int iMinX, char *szString, int r, int g, int b );
	int DrawHudNumberString( int xpos, int ypos, int iMinX, int iNumber, int r, int g, int b );
	int GetNumWidth( int iNumber, int iFlags );

private:
	// the memory for these arrays are allocated in the first call to CHud::VidInit()
	// when the hud.txt and associated sprites are loaded. freed in ~CHud()
	SpriteHandle *m_rghSprites; // the sprites loaded from hud.txt
	wrect_t *m_rgrcRects;
	char *m_rgszSpriteNames;

public:
	SpriteHandle GetSprite( int index ) { return (index < 0) ? 0 : m_rghSprites[index]; }
	wrect_t& GetSpriteRect( int index ) { return m_rgrcRects[index]; }
    int InitHUDMessages( void ); // init hud messages
	int GetSpriteIndex( const char *SpriteName ); // gets a sprite index, for use in the m_rghSprites[] array
	const client_sprite_t *FindListSprite( const char *name, int res ) const;	// P12f: hud.txt entry of any resolution; nullptr if absent

	CHudAmmo		m_Ammo;
	CHudHealth	m_Health;
	CHudGeiger	m_Geiger;
	CHudTrain		m_Train;
	CHudMinimap	m_Minimap;
	CHudSpreadDebug	m_SpreadDebug;
	CHudProgressBar	m_ProgressBar;	// P15e
	CHudRoundClock	m_RoundClock;	// P15f
	CHudPlayerMarks	m_PlayerMarks;	// P15ch.1
	CHudHostage	m_Hostage;	// P15cm.5
	CHudSpectate	m_Spectate;	// P15ca.15
	CHudBombNotify	m_BombNotify;	// P15g
	CHudMissionResult	m_MissionResult;	// P15h
	CHudKillMark	m_KillMark;	// P15ca.6
#ifdef TF_DEV_TESTS
	CHudTestBuildTag	m_TestBuildTag;	// P14e
	CHudMeter	m_Meter;	// P15ae
#endif
	CHudCrosshair	m_Crosshair;
	CHudSniperScope	m_SniperScope;	// P11o
	int m_iCurWeaponId;	// P11o: the id of the current weapon (CurWeapon message), 0 = none
	int m_iObserverMode;	// iuser1 of the local clientdata (P10b)
	int m_iLocalFlags;	// flags of the local clientdata (P10b)
	CHudMessage	m_Message;
	CHudScoreboard	m_Scoreboard;
	CHudDeathNotice	m_DeathNotice;
	CHudSayText	m_SayText;
	CHudChat	m_Chat;	// P15co.1
	CHudMenu		m_Menu;
	CHudAmmoSecondary	m_AmmoSecondary;
	CHudTextMessage	m_TextMessage;
	CHudStatusIcons	m_StatusIcons;
	CHudMOTD		m_MOTD;

	ViewSmoothingData_t	m_ViewSmoothingData;
	
	void Init( void );
	void VidInit( void );
	void Think(void);
	int Redraw( float flTime, int intermission );
	int UpdateClientData( client_data_t *cdata, float time );

	CHud();
	~CHud();	// destructor, frees allocated memory

	// user messages
	int _cdecl MsgFunc_Damage( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_GameMode( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_TFMode( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_TFVip( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_Logo( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_ResetHUD( const char *pszName,  int iSize, void *pbuf );
	int _cdecl MsgFunc_InitHUD( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_ViewMode( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_SetFOV(const char *pszName,  int iSize, void *pbuf);
	int _cdecl MsgFunc_Concuss( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_RainData( const char *pszName, int iSize, void *pbuf ); 
	int _cdecl MsgFunc_SetBody( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_SetSkin( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_Particle( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_KillPart( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_KillDecals( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_WeaponAnim( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_MusicFade( const char *pszName, int iSize, void *pbuf );
	int _cdecl MsgFunc_Weapons( const char *pszName, int iSize, void *pbuf );
	int  _cdecl MsgFunc_CustomDecal(const char *pszName, int iSize, void *pbuf);
	int  _cdecl MsgFunc_StudioDecal( const char *pszName, int iSize, void *pbuf );
	int  _cdecl MsgFunc_SetupBones( const char *pszName, int iSize, void *pbuf );
	int  _cdecl MsgFunc_PostFxSettings( const char *pszName, int iSize, void *pbuf );

	// Screen information
	SCREENINFO m_scrinfo;

	byte m_iWeaponBits[MAX_WEAPON_BYTES];
	int m_fPlayerDead;
	int m_iIntermission;

	// sprite indexes
	int m_HUD_number_0;
	
	// error sprite
	int m_HUD_error;
	SpriteHandle m_hHudError;
	
	void AddHudElem( CHudBase *p );
	float GetSensitivity() { return m_flMouseSensitivity; }
	BOOL HasWeapon( int weaponnum ) { return FBitSet( m_iWeaponBits[weaponnum >> 3], BIT( weaponnum & 7 )); }
	void AddWeapon( int weaponnum ) { SetBits( m_iWeaponBits[weaponnum >> 3], BIT( weaponnum & 7 )); }
};

extern CHud		gHUD;
extern hud_player_info_t	g_PlayerInfoList[MAX_PLAYERS+1];	// player info from the engine
extern extra_player_info_t	g_PlayerExtraInfo[MAX_PLAYERS+1];	// additional player info sent directly to the client dll
extern team_info_t		g_TeamInfo[MAX_TEAMS+1];

#endif