/*
tf_create_server_menu.cpp - Tactical Force P15ax.4: the Create server form

P15bs.1: the game play comes first (P15bs.2: Default, Team Deathmatch or Free For All; Default = the round play, the mission found from the map prefix). Rows (label on the left, control on the right): Room name, Game play, Map (only the maps of the game play, by name),
Team (Default and Team Deathmatch; P15ca.16), Round time + Rounds (Default) or Kill limit + Time limit (Team Deathmatch, Free For All), Fill with bots, Auto kick bot when real player joins (only with Fill with bots; P15ca.21), Bot difficulty, Players, Password; buttons OK, Cancel
(P15bg.1: Loadouts moved to the Multiplayer screen).
OK starts a listen server like the stock create-game screen did: exec the listen server config, then the form's values win over the config.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "keydefs.h"
#include "Framework.h"
#include "Action.h"
#include "Field.h"
#include "CheckBox.h"
#include "DropDown.h"
#include "Switch.h"
#include "PicButton.h"
#include "YesNoMessageBox.h"
#include "tf_create_server.h"
#include "tf_weather_choice.h"
#include "tf_zombie_type.h"
#include "tf_create_server_menu.h"
#include "tf_vip_rules.h"
#include "tf_menu_dropdown.h"
#include "tf_team_choice.h"
#include "tf_map_capacity.h"
#include "tf_spawn_file.h"
#include <map>

void UI_TFLoadout_Create( void );	// tf_loadout_menu.cpp (command menu_tfloadout_create)
#include <algorithm>
#include <deque>
#include <string>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tf_loadout_gate.h"

namespace cs = tf_create_server;

namespace
{
const int kRowX = 290, kCtlX = 500, kCtlW = 500, kPlayersW = 270;
int g_rowH = 37, g_firstY = 168, g_ctlH = 36;	// P15dc.2: g_ctlH is the control height, g_firstY the first row: both follow the rows under Game play (see LayoutRows)	// P15cr.5: the row pitch is 36 while the Zombie type row is shown (16 rows), 37 otherwise
// P15dc.2 (D2.2, corrected on screenshots): mainui does not draw a text field whose top is below ScreenHeight - height - 40 (CMenuField::Draw), that is virtual y 696 at 1024x768 for a 32 high control, so the Password row (the last one) must start at y 696 or above.
// The pitch, control height and first row follow the rows under Game play: 0: 37 / 36 / 168 (Password at most at 686), 1 (Zombie type, or Sub game play): 35 / 33 / 164 (up to 16 rows, at most 689), 2 (Sub game play and Weapon order): 33 / 31 / 160 (17 rows, Password at 688).
const int kRowHNormal = 37, kRowHOne = 35, kRowHOrder = 33, kCtlHNormal = 36, kCtlHOne = 33, kCtlHOrder = 31, kFirstYNormal = 168, kFirstYOne = 164, kFirstYOrder = 160;

bool IEqual( const std::string &a, const std::string &b )
{
	if( a.size() != b.size()) return false;
	for( size_t i = 0; i < a.size(); i++ )
		if( tolower( (unsigned char)a[i] ) != tolower( (unsigned char)b[i] )) return false;
	return true;
}
bool ILess( const std::string &a, const std::string &b )
{
	return _stricmp( a.c_str(), b.c_str()) < 0;
}
std::string tolower_name( const char *s )
{
	std::string r = s ? s : "";
	for( char &ch : r ) ch = (char)tolower( (unsigned char)ch );
	return r;
}
}

class CTFCreateServerMenu : public CMenuFramework
{
public:
	CTFCreateServerMenu() : CMenuFramework( "CTFCreateServerMenu" ) { }
	void Show() override;
	void Hide() override;
	bool KeyDown( int key ) override;	// P15bt.1: a click outside the open list or Escape closes it first
	bool KeyUp( int key ) override;

	// handlers: the widgets and tf_dev_createserver call exactly these. true = done, false = refused (reason in m_reason)
	void OnGamePlay( void );
	void OnBots( void );
	void Draw() override;	// P15ce.9: the Players row hides while another list is open (it is the topmost control, its list opens upward)
	void ApplyPlayers( void );	// P15ce.9: the Players list for the chosen map and game play (every even count up to the capacity, the capacity when odd); keeps the wanted count when offered
	int CurrentPlayers( void );
	int CurrentCapacity( void );	// what the chosen map holds for the chosen game play, 2 to 32
	void OnPlayers( void );
	void ApplyRoundTimeDefault( void );	// P15ci.1
	void ApplyZombieRow( void );	// P15cr.5: the Zombie type row shows only for the Zombie game play (P15cz.3: the Sub game play row in the same slot for Team Deathmatch and Free For All); the rows below move down by one
	void LayoutRows( void );	// P15cr.5: every row at its place (the Zombie type row after Game play, when shown)
	void ApplyBotRows( void );	// P15ca.21: show / hide the auto-kick box and place Bot difficulty, Players, Password below it
	void ApplyTeamRow( void );	// P15ca.16: the Team row is active for Default and Team Deathmatch, greyed for Free For All
	bool Start( bool confirmed );
	bool SetGamePlay( const char *name );
	bool SetMap( const char *name );
	bool SetTarget( int t );
	bool SetPlayers( int p );
	bool SetRoundTime( const char *text );
	bool SetKills( int k );
	bool SetMatchMinutes( int m );
	void SetBots( bool on );
	void SetBotKick( bool on );	// P15ca.21: test build hook and LoadSaved; works while the box is hidden
	bool SetBotDifficulty( const char *name );
	bool SetSpectate( const char *name );	// P15ca.15
	bool SetGunGameOrder( const char *name );	// P15dc.2: sequential, random or a label; refused while the Weapon order row is hidden
	void OnSubPlay( void ) { ApplyZombieRow(); }	// P15dc.2: the Sub game play decides whether the Weapon order row shows
	bool SetDeathmatchType( const char *name );	// P15cz.3: default, gungame, random or a label; refused while the game play is not Team Deathmatch or Free For All (the row is hidden)
	bool SetZombieType( const char *name );	// P15cr.5: classic, survivor, mix or a label; refused while the game play is not Zombie (the row is hidden)
	bool SetBotChat( const char *name );	// P15co.5: on, plans, off or a label (On, Team plans only, Off)
	bool SetWeather( const char *word );	// P15ck.8: a setting word (random, off, clear, rain, snow, fog, storm) or a label; refused when the game play does not offer it
	bool SetWeatherTime( const char *word );	// P15ck.8: random, original, dawn, dusk, night; refused when the game play does not offer it
	void OnWeather( void );	// P15ck.8: Time of day is greyed while Weather is Off
	bool SetTeam( const char *name );	// P15ca.16: a Name, 0, 1 or 2
	void OpenLoadouts( bool now = false );	// P15bg.1: no button any more (Loadouts is on the Multiplayer screen); the test build's tf_dev_createserver loadouts and the menu_tfloadout_create command still open the screen with this form's map context
	void DevNoMaps( void );	// test build: the form as on an install without a map
	std::string DevClick( const char *target );	// test build (P15bt.1): a left click at the centre of a control, through KeyDown / KeyUp
	std::string State( void );
	const char *BotKickName( void ) { return !bots.bChecked ? "hidden" : ( botKick.bChecked ? "on" : "off" ); }

	std::string m_reason;
#ifdef TF_DEV_TESTS
	std::string m_startExec;	// P15ca.16: tf_dev_createserver okexec <cfg> runs this config right after the map command, so an evidence script continues once the map has started
#endif

	CMenuAction title, lblRoom, lblPlay, lblMap, lblTeam, lblA, lblB, lblSpectate, lblWeather, lblWeatherTime, lblBots, lblDiff, lblBotChat, lblPlayers, lblPassword, lblCap, lblZombieType, lblSubPlay, lblGunOrder;
	CMenuField room, password, roundTime;
	CTFDropDownStr play, map, botDiff, team, spectate, weather, weatherTime;	// P15ck.8: weather, weatherTime
	CTFDropDownGroup m_drops;	// P15bt.1: at most one of the three lists is open
	CMenuCheckBox bots, botKick;	// botKick: P15ca.21, hidden while bots is off
	CMenuSwitch target, tdmKills, ffaKills, matchTime;
	CMenuSwitch zombieType;	// P15cr.5: Classic | Survivor | Mix (segments in the item order of tf_zombie_type::ZombieType), shown only when the game play is Zombie
	CMenuSwitch gunOrder;	// P15dc.2: Sequential | Random (segments in the item order of tf_gungame_order::Order), under the Sub game play row, shown only with Gun game or Random there
	CMenuSwitch subPlay;	// P15cz.3: Default | Gun game | Random (segments in the item order of tf_deathmatch_type::DeathmatchType), shown only for Team Deathmatch and Free For All, in the Zombie type row's slot
	int m_subRows = 0;	// the rows under Game play that are shown: 0, 1 (the Zombie type row, or the Sub game play row) or 2 (Sub game play and Weapon order; P15dc.2)
	CMenuSwitch botChat;	// P15co.5: On | Team plans only | Off (segments in the item order of cs::BotChat; a drop-down's list would run off the screen under Bot difficulty)
	CTFDropDownStr players;	// P15ce.9: a drop-down of 2 to 32, up (it sits low on the screen)
	CMenuPicButton *ok;
	CMenuYesNoMessageBox confirm;

private:
	void _Init() override;
	void _VidInit() override;

	void RefreshMaps( const char *selectMap );
	void ApplyRows( void );
	void LoadSaved( void );
	void SaveChoices( void );
	cs::GamePlay CurrentPlay( void ) { cs::GamePlay g; cs::GamePlayFromSaved( play.GetItem(), g ); return g; }
	const char *CurrentMap( void ) { const char *m = map.GetItem(); return m ? m : ""; }
	int CurrentKills( void );
	tf_team_choice::Choice CurrentTeam( void ) { tf_team_choice::Choice c; tf_team_choice::FromSaved( team.GetItem(), c ); return c; }
	tf_deathmatch_type::DeathmatchType CurrentDeathmatchType( void ) { const int s = subPlay.GetState(); return s >= 0 && s < (int)tf_deathmatch_type::DeathmatchType::Count ? (tf_deathmatch_type::DeathmatchType)s : tf_deathmatch_type::kDefaultType; }	// P15cz.3
	tf_gungame_order::Order CurrentGunGameOrder( void ) { const int s = gunOrder.GetState(); return s >= 0 && s < (int)tf_gungame_order::Order::Count ? (tf_gungame_order::Order)s : tf_gungame_order::kDefaultOrder; }	// P15dc.2
	tf_zombie_type::ZombieType CurrentZombieType( void ) { const int s = zombieType.GetState(); return s >= 0 && s < (int)tf_zombie_type::ZombieType::Count ? (tf_zombie_type::ZombieType)s : tf_zombie_type::kDefaultType; }	// P15cr.5
	cs::BotChat CurrentBotChat( void ) { const int s = botChat.GetState(); return s >= 0 && s < (int)cs::BotChat::Count ? (cs::BotChat)s : cs::kDefaultBotChat; }	// P15co.5
	int CurrentBotDiff( void ) { const char *s = botDiff.GetItem(); for( int d = 0; d < cs::kBotDifficultyCount; d++ ) if( s && !strcmp( s, cs::BotDifficultyName( d ))) return d; return cs::kDefaultBotDifficulty; }
	cs::Spectate CurrentSpectate( void ) { return cs::SpectateFromSaved( spectate.GetItem()); }
	tf_weather_choice::HostKind CurrentWeather( void ) { return cs::WeatherKindFromSaved( weather.GetItem()); }	// P15ck.8: the item value is the setting word
	tf_weather_choice::HostTime CurrentWeatherTime( void ) { return cs::WeatherTimeFromSaved( weatherTime.GetItem()); }
	void FillWeatherRows( tf_weather_choice::HostKind k, tf_weather_choice::HostTime t );	// P15ck.8: the lists of the chosen game play, k and t selected (Random when not offered), the greying applied
	bool MapInstalled( const std::string &m );

	std::deque<std::string> m_names;	// the drop-down keeps pointers to its texts: a deque never moves its strings
	std::vector<std::string> m_maps;	// the installed maps, sorted
	std::vector<std::string> m_shown;	// the maps of the chosen game play (the Map list)
	// P15ce.9: what each map holds, read once per visit of the screen
	struct MapFacts { tf_map_capacity::SpawnCounts counts; int filePoints; };
	std::map<std::string, MapFacts> m_facts;
	const MapFacts &FactsFor( const std::string &mapName );
	std::string m_countNames[tf_map_capacity::kMaxPlayers + 1];	// "2" .. "32": the list keeps pointers to its texts
	int m_playersWanted = 8;	// what the human chose or the saved value: kept while the map or the game play changes the offer
	int m_capacity = tf_map_capacity::kMaxPlayers;
	cs::GamePlay m_lastPlay = cs::kDefaultGamePlay;	// P15ci.1: the game play the round-time field was last set for (Zombie defaults to 3:00)
	std::string m_lastMap;	// P15cm.7 (H45): and the map (hostage rescue on a cs_ map defaults to 5:00)
};

static CTFCreateServerMenu *Me( CMenuBaseItem *item ) { return static_cast<CTFCreateServerMenu *>( item->Parent()); }
static void CbOk( CMenuBaseItem *s, void * ) { Me( s )->Start( false ); }
static void CbPlay( CMenuBaseItem *s, void * ) { Me( s )->OnGamePlay(); }
static void CbSubPlay( CMenuBaseItem *s, void * ) { Me( s )->OnSubPlay(); }	// P15dc.2
static void CbBots( CMenuBaseItem *s, void * ) { Me( s )->OnBots(); }
static void CbConfirmed( CMenuBaseItem *s, void * ) { Me( s )->Start( true ); }
static void CbMap( CMenuBaseItem *s, void * ) { Me( s )->ApplyRoundTimeDefault(); Me( s )->ApplyPlayers(); }	// P15ce.9: another map holds another number of players
static void CbPlayers( CMenuBaseItem *s, void * ) { Me( s )->OnPlayers(); }
static void CbWeather( CMenuBaseItem *s, void * ) { Me( s )->OnWeather(); }

void CTFCreateServerMenu::_Init( void )
{
	// the title is text, not the stock "Create game" picture
	title.szName = "Create server";
	title.iFlags |= QMF_INACTIVE;
	title.eTextAlignment = QM_LEFT;
	title.SetCharSize( QM_BIGFONT );
	AddItem( title );

	EngFuncs::CvarRegister( "ui_tf_cs_room", cs::kDefaultRoomName, FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_mode", cs::ModeName( cs::Mode::Default ), FCVAR_ARCHIVE );	// P15ax.4, read only to translate an old choice
	EngFuncs::CvarRegister( "ui_tf_cs_play", "", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_map", "", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_target", "9", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_players", "8", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_roundtime", "2:30", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_tdm_kills", "100", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_ffa_kills", "30", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_time", "10", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_bots", "0", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_botkick", "1", FCVAR_ARCHIVE );	// P15ca.21
	EngFuncs::CvarRegister( "ui_tf_cs_botdiff", "1", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_tf_cs_bot_chat", cs::BotChatWord( cs::kDefaultBotChat ), FCVAR_ARCHIVE );	// P15co.5: setting words (on, plans, off); an older menu saved none: On
	EngFuncs::CvarRegister( "ui_tf_cs_zombie_type", tf_zombie_type::Word( tf_zombie_type::kDefaultType ), FCVAR_ARCHIVE );	// P15cr.5: the setting word (classic, survivor, mix); an older menu saved none: Classic
	EngFuncs::CvarRegister( "ui_tf_cs_deathmatch_type", tf_deathmatch_type::Word( tf_deathmatch_type::kDefaultType ), FCVAR_ARCHIVE );	// P15cz.3: the setting word (default, gungame, random); missing or unknown: Default
	EngFuncs::CvarRegister( "ui_tf_cs_gungame_order", tf_gungame_order::Word( tf_gungame_order::kDefaultOrder ), FCVAR_ARCHIVE );	// P15dc.2: the setting word (sequential, random); missing or unknown: Random
	EngFuncs::CvarRegister( "ui_tf_cs_spectate", cs::SpectateName( cs::kDefaultSpectate ), FCVAR_ARCHIVE );	// P15ca.15
	EngFuncs::CvarRegister( "ui_tf_cs_weather", tf_weather_choice::SettingWord( tf_weather_choice::HostKind::Random ), FCVAR_ARCHIVE );	// P15ck.8: setting words; an older menu has none: Random
	EngFuncs::CvarRegister( "ui_tf_cs_weather_time", tf_weather_choice::SettingWord( tf_weather_choice::HostTime::Random ), FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( tf_team_choice::kSavedCvar, "0", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( tf_team_choice::kUserInfoKey, "0", FCVAR_USERINFO );	// P15ca.16: the remembered team (hidden user-info key, shared with Join server)

	ok = AddButton( "OK", "Start the server", PC_OK, CbOk );
	AddButton( "Cancel", "Back to Multiplayer", PC_CANCEL, VoidCb( &CTFCreateServerMenu::Hide ));

	CMenuAction *labels[] = { &lblRoom, &lblPlay, &lblMap, &lblTeam, &lblA, &lblB, &lblSpectate, &lblWeather, &lblWeatherTime, &lblBots, &lblDiff, &lblBotChat, &lblPlayers, &lblPassword };
	static const char *const names[] = { "Room name", "Game play", "Map", "Team", "Round time", "Rounds", "Spectate", "Weather", "Time of day", "Bots", "Bot difficulty", "Bot chat", "Players", "Password" };
	for( int i = 0; i < 14; i++ )
	{
		labels[i]->szName = names[i];
		labels[i]->iFlags |= QMF_INACTIVE;
		labels[i]->eTextAlignment = QM_LEFT;
		AddItem( labels[i] );
	}
	lblZombieType.szName = "Zombie type";	// P15cr.5
	lblZombieType.iFlags |= QMF_INACTIVE;
	lblZombieType.eTextAlignment = QM_LEFT;
	AddItem( lblZombieType );
	lblSubPlay.szName = "Sub game play";	// P15cz.3
	lblSubPlay.iFlags |= QMF_INACTIVE;
	lblSubPlay.eTextAlignment = QM_LEFT;
	AddItem( lblSubPlay );
	lblGunOrder.szName = "Weapon order";	// P15dc.2
	lblGunOrder.iFlags |= QMF_INACTIVE;
	lblGunOrder.eTextAlignment = QM_LEFT;
	AddItem( lblGunOrder );
	lblCap.szName = "";	// P15ce.9: "max N on this map" right of the Players row
	lblCap.iFlags |= QMF_INACTIVE;
	lblCap.eTextAlignment = QM_LEFT;
	lblCap.SetCharSize( QM_SMALLFONT );
	AddItem( lblCap );
	for( int n = tf_map_capacity::kMinPlayers; n <= tf_map_capacity::kMaxPlayers; n++ )
		m_countNames[n] = std::to_string( n );

	room.szName = "";
	room.iMaxLength = cs::kNameMaxBytes;
	password.szName = "";
	password.iMaxLength = cs::kPasswordMaxChars;
	password.bHideInput = true;
	roundTime.szName = "";
	roundTime.iMaxLength = 5;

	for( int i = 0; i < (int)cs::GamePlay::Count; i++ )
		play.AddItem( cs::GamePlayName( (cs::GamePlay)i ), cs::GamePlayName( (cs::GamePlay)i ));
	play.onChanged = CbPlay;
	for( int d = 0; d < cs::kBotDifficultyCount; d++ )
		botDiff.AddItem( cs::BotDifficultyName( d ), cs::BotDifficultyName( d ));
	for( int i = 0; i < (int)tf_zombie_type::ZombieType::Count; i++ )	// P15cr.5: one segment per type, in the order of tf_zombie_type::ZombieType
		zombieType.AddSwitch( tf_zombie_type::Label( (tf_zombie_type::ZombieType)i ));
	for( int i = 0; i < (int)tf_deathmatch_type::DeathmatchType::Count; i++ )	// P15cz.3: one segment per kind, in the order of tf_deathmatch_type::DeathmatchType
		subPlay.AddSwitch( tf_deathmatch_type::Label( (tf_deathmatch_type::DeathmatchType)i ));
	for( int i = 0; i < (int)tf_gungame_order::Order::Count; i++ )	// P15dc.2: one segment per order, in the order of tf_gungame_order::Order
		gunOrder.AddSwitch( tf_gungame_order::Label( (tf_gungame_order::Order)i ));
	subPlay.onChanged = CbSubPlay;	// P15dc.2
	for( int i = 0; i < (int)cs::BotChat::Count; i++ )	// P15co.5: one segment per value, in the order of cs::BotChat
		botChat.AddSwitch( cs::BotChatLabel( (cs::BotChat)i ));
	for( int i = 0; i < (int)cs::Spectate::Count; i++ )
		spectate.AddItem( cs::SpectateName( (cs::Spectate)i ), cs::SpectateName( (cs::Spectate)i ));	// P15ca.15
	weather.onChanged = CbWeather;	// P15ck.8: the lists are filled per game play (FillWeatherRows)
	FillWeatherRows( tf_weather_choice::HostKind::Random, tf_weather_choice::HostTime::Random );

	for( int c = 0; c < (int)tf_team_choice::Choice::Count; c++ )
		team.AddItem( tf_team_choice::Name( (tf_team_choice::Choice)c ), tf_team_choice::Name( (tf_team_choice::Choice)c ));

	bots.szName = "Fill with bots";
	bots.bChecked = false;
	bots.onChanged = CbBots;
	botKick.szName = "Auto kick bot when real player joins";	// P15ca.21
	botKick.bChecked = true;

	for( int t : cs::kTargets )
	{
		m_names.push_back( std::to_string( t ));
		target.AddSwitch( m_names.back().c_str());
	}
	for( int k : cs::kTdmKills )
	{
		m_names.push_back( std::to_string( k ));
		tdmKills.AddSwitch( m_names.back().c_str());
	}
	for( int k : cs::kFfaKills )
	{
		m_names.push_back( std::to_string( k ));
		ffaKills.AddSwitch( m_names.back().c_str());
	}
	for( int m : cs::kMatchMinutes )
	{
		m_names.push_back( std::to_string( m ) + " min" );
		matchTime.AddSwitch( m_names.back().c_str());
	}
	players.bDropUp = true;	// P15ce.9
	players.onChanged = CbPlayers;
	map.onChanged = CbMap;

	// P15ce.8: a click on a value selects that value (mainui's default cycles to the next value on any click on the row); equal segments, so the short labels are as easy to hit
	CMenuSwitch *const segmented[] = { &target, &tdmKills, &ffaKills, &matchTime, &zombieType, &subPlay, &gunOrder };	// P15cr.5: three short words, equal segments
	for( CMenuSwitch *sw : segmented )
	{
		sw->bMouseToggle = false;
		sw->bKeepToggleWidth = true;
	}

	botChat.bMouseToggle = false;	// P15co.5: a click selects the segment under the cursor; the widths follow the texts ("Team plans only" is long), so it is not in the equal-width list above
	botChat.bKeepToggleWidth = false;

	confirm.onPositive = CbConfirmed;
	confirm.SetMessage( "Starting a new game will exit any current game, OK to exit?" );
	confirm.Link( this );

	// mainui draws the items in the order they were added, so a drop-down's open list is drawn over
	// only the controls added BEFORE it. Visual rows top to bottom: room, game play, map, round time / kills,
	// rounds / time, bots, bot difficulty, players, password. So: the plain controls first, then bot difficulty,
	// then map, then game play (last, topmost).
	AddItem( room );
	AddItem( roundTime );
	AddItem( tdmKills );
	AddItem( ffaKills );
	AddItem( target );
	AddItem( matchTime );
	AddItem( bots );
	AddItem( botKick );	// P15ca.21: after bots, so the Spectate list (row 6) draws over it
	AddItem( password );
	AddItem( botChat );	// P15co.5
	AddItem( zombieType );	// P15cr.5
	AddItem( subPlay );	// P15cz.3
	AddItem( gunOrder );	// P15dc.2
	AddItem( botDiff );
	AddItem( weatherTime );	// P15ck.8: the lists open downward, over the rows below; the upper row is added later so it draws on top
	AddItem( weather );
	AddItem( spectate );	// P15ca.15: its list opens over Bots and Bot difficulty
	AddItem( team );
	AddItem( map );
	AddItem( play );
	AddItem( players );	// P15ce.9: the last control, so its list (it opens upward over the rows above) is drawn and clicked first; Draw hides the closed row while another list is open
	m_drops.Add( play, "play" );
	m_drops.Add( players, "players" );
	m_drops.Add( team, "team" );
	m_drops.Add( map, "map" );
	m_drops.Add( botDiff, "botdiff" );
	m_drops.Add( spectate, "spectate" );
	m_drops.Add( weather, "weather" );	// P15ck.8: P15ce.8 first-click handling
	m_drops.Add( weatherTime, "weathertime" );
}

void CTFCreateServerMenu::_VidInit( void )
{
	LayoutRows();
	title.SetRect( 72, 90, 700, 70 );
}

// P15cr.5: the rows from the top; with the Zombie type row shown it sits under Game play and every row after it moves down by one (the pitch drops to 36 so 16 rows still end above y 744)
void CTFCreateServerMenu::LayoutRows( void )
{
	const int z = m_subRows;
	g_rowH = m_subRows >= 2 ? kRowHOrder : ( m_subRows == 1 ? kRowHOne : kRowHNormal );
	g_ctlH = m_subRows >= 2 ? kCtlHOrder : ( m_subRows == 1 ? kCtlHOne : kCtlHNormal );
	g_firstY = m_subRows >= 2 ? kFirstYOrder : ( m_subRows == 1 ? kFirstYOne : kFirstYNormal );
	CMenuAction *labels[] = { &lblRoom, &lblPlay, &lblMap, &lblTeam, &lblA, &lblB, &lblSpectate, &lblWeather, &lblWeatherTime, &lblBots, &lblDiff, &lblBotChat, &lblPlayers, &lblPassword };
	for( int i = 0; i < 10; i++ )
		labels[i]->SetRect( kRowX, g_firstY + ( i + ( i >= 2 ? z : 0 )) * g_rowH, 200, g_ctlH );
	lblZombieType.SetRect( kRowX, g_firstY + 2 * g_rowH, 200, g_ctlH );
	lblSubPlay.SetRect( kRowX, g_firstY + 2 * g_rowH, 200, g_ctlH );	// P15cz.3: the same slot, never shown together
	lblGunOrder.SetRect( kRowX, g_firstY + 3 * g_rowH, 200, g_ctlH );	// P15dc.2: directly under the Sub game play row
	auto at = [&]( CMenuBaseItem &it, int row ) { it.SetRect( kCtlX, g_firstY + ( row + ( row >= 2 ? z : 0 )) * g_rowH, kCtlW, g_ctlH ); };
	at( room, 0 ); at( play, 1 ); at( map, 2 );
	at( team, 3 );
	at( roundTime, 4 ); at( tdmKills, 4 ); at( ffaKills, 4 );	// shared slot A
	at( target, 5 ); at( matchTime, 5 );	// shared slot B
	at( spectate, 6 );	// P15ca.15
	at( weather, 7 ); at( weatherTime, 8 );	// P15ck.8
	zombieType.SetRect( kCtlX, g_firstY + 2 * g_rowH, kCtlW, g_ctlH );	// P15cr.5
	subPlay.SetRect( kCtlX, g_firstY + 2 * g_rowH, kCtlW, g_ctlH );	// P15cz.3
	gunOrder.SetRect( kCtlX, g_firstY + 3 * g_rowH, kCtlW, g_ctlH );	// P15dc.2
	bots.SetRect( kCtlX, g_firstY + ( 9 + z ) * g_rowH, g_ctlH, g_ctlH );	// the box is square; its text "Fill with bots" follows it
	botKick.SetRect( kCtlX, g_firstY + ( 10 + z ) * g_rowH, g_ctlH, g_ctlH );	// P15ca.21: row 10, hidden while Fill is off
	ApplyBotRows();	// Bot difficulty, Players, Password and their labels: rows 11-13, or 10-12 with the box hidden (one lower with the Zombie type row)
	for( CMenuBaseItem *it : { (CMenuBaseItem *)&room, (CMenuBaseItem *)&play, (CMenuBaseItem *)&map, (CMenuBaseItem *)&team, (CMenuBaseItem *)&roundTime, (CMenuBaseItem *)&tdmKills, (CMenuBaseItem *)&ffaKills, (CMenuBaseItem *)&target, (CMenuBaseItem *)&matchTime, (CMenuBaseItem *)&spectate, (CMenuBaseItem *)&weather, (CMenuBaseItem *)&weatherTime, (CMenuBaseItem *)&zombieType, (CMenuBaseItem *)&subPlay, (CMenuBaseItem *)&gunOrder, (CMenuBaseItem *)&bots, (CMenuBaseItem *)&botKick } )
		it->VidInit();
	for( CMenuAction *l : labels ) l->VidInit();
	lblZombieType.VidInit();
	lblSubPlay.VidInit();
	lblGunOrder.VidInit();
}

// P15cr.5: the Zombie type row shows only when the game play is Zombie
void CTFCreateServerMenu::ApplyZombieRow( void )
{
	const bool zombie = cs::ZombieTypeRowShown( CurrentPlay()), sub = cs::DeathmatchTypeRowShown( CurrentPlay());
	const bool order = cs::GunGameOrderRowShown( CurrentPlay(), CurrentDeathmatchType());	// P15dc.2: only with Gun game or Random in the Sub game play row
	const int rows = zombie ? 1 : ( sub ? ( order ? 2 : 1 ) : 0 );
	if( order ) { gunOrder.iFlags &= ~QMF_HIDDEN; lblGunOrder.iFlags &= ~QMF_HIDDEN; }
	else { gunOrder.iFlags |= QMF_HIDDEN; lblGunOrder.iFlags |= QMF_HIDDEN; }
	if( zombie ) { zombieType.iFlags &= ~QMF_HIDDEN; lblZombieType.iFlags &= ~QMF_HIDDEN; }
	else { zombieType.iFlags |= QMF_HIDDEN; lblZombieType.iFlags |= QMF_HIDDEN; }
	if( sub ) { subPlay.iFlags &= ~QMF_HIDDEN; lblSubPlay.iFlags &= ~QMF_HIDDEN; }	// P15cz.3
	else { subPlay.iFlags |= QMF_HIDDEN; lblSubPlay.iFlags |= QMF_HIDDEN; }
	if( rows != m_subRows )
	{
		m_subRows = rows;
		LayoutRows();
	}
}

bool CTFCreateServerMenu::MapInstalled( const std::string &m )
{
	for( const std::string &x : m_maps )
		if( IEqual( x, m ))
			return true;
	return false;
}

// the Map list: the installed maps of the chosen game play, by name; the chosen map stays when it fits, else the first one
void CTFCreateServerMenu::RefreshMaps( const char *selectMapIn )
{
	const std::string selectMap = selectMapIn ? selectMapIn : "";	// a copy: the pointer may point into m_shown, which is rebuilt below
	if( m_maps.empty())
	{
		uiStatic.needMapListUpdate = true;
		char *afile = nullptr;
		if( EngFuncs::CreateMapsList( true ) && ( afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL )) != NULL )
		{
			char *pfile = afile;
			char token[1024];
			while(( pfile = EngFuncs::COM_ParseFile( pfile, token, sizeof( token ))) != NULL )
			{
				m_maps.push_back( token );
				if(( pfile = EngFuncs::COM_ParseFile( pfile, token, sizeof( token ))) == NULL )
					break;	// the title is not shown
			}
			EngFuncs::COM_FreeFile( afile );
		}
		std::sort( m_maps.begin(), m_maps.end(), ILess );
		m_maps.erase( std::unique( m_maps.begin(), m_maps.end(), IEqual ), m_maps.end());
	}

	const cs::GamePlay g = CurrentPlay();
	m_shown.clear();
	for( const std::string &x : m_maps )
		if( cs::MapFits( g, x.c_str()))
			m_shown.push_back( x );

	map.Clear();
	if( m_shown.empty())
	{
		m_names.push_back( m_maps.empty() ? "No map installed" : "No map for this game play" );
		map.AddItem( m_names.back().c_str(), "" );
		map.SelectItem( 0, false );
		return;
	}
	int sel = 0;
	for( size_t i = 0; i < m_shown.size(); i++ )
	{
		map.AddItem( m_shown[i].c_str(), m_shown[i].c_str());	// the name only
		if( IEqual( m_shown[i], selectMap ))
			sel = (int)i;
	}
	map.SelectItem( sel, false );
}

// P15ce.9: what a map holds: the spawn classes of its entity lump and the points of its CSDM spawn file, read once per visit of the screen
const CTFCreateServerMenu::MapFacts &CTFCreateServerMenu::FactsFor( const std::string &mapName )
{
	const std::string key = tolower_name( mapName.c_str());
	auto it = m_facts.find( key );
	if( it != m_facts.end())
		return it->second;
	MapFacts facts = { { 0, 0, 0, false }, 0 };
	if( !key.empty())
	{
		int len = 0;
		byte *bsp = EngFuncs::COM_LoadFile( ( "maps/" + mapName + ".bsp" ).c_str(), &len );
		if( bsp )
		{
			tf_map_capacity::CountSpawns( (const unsigned char *)bsp, len, facts.counts );
			EngFuncs::COM_FreeFile( bsp );
		}
		char file[tf_spawn_file::kMaxMapName + 32];
		if( tf_spawn_file::FileName( mapName.c_str(), file, sizeof( file )))
		{
			byte *text = EngFuncs::COM_LoadFile( file, &len );
			if( text )
			{
				if( len > 0 && len <= tf_spawn_file::kMaxFileBytes )
				{
					tf_spawn_file::Point pts[tf_spawn_file::kMaxPoints];
					tf_spawn_file::ParseStats st;
					facts.filePoints = tf_spawn_file::Parse( (const char *)text, len, pts, tf_spawn_file::kMaxPoints, st );
				}
				EngFuncs::COM_FreeFile( text );
			}
		}
		Con_DPrintf( "TFCREATE mapfacts map=%s read=%d rebel=%d sf=%d vip=%d filepoints=%d\n", mapName.c_str(), facts.counts.read ? 1 : 0, facts.counts.rebel, facts.counts.sf, facts.counts.vip, facts.filePoints );
	}
	return m_facts.insert( std::make_pair( key, facts )).first->second;
}

int CTFCreateServerMenu::CurrentCapacity( void )
{
	const std::string m = CurrentMap();
	if( m.empty() || m_shown.empty())
		return tf_map_capacity::kMaxPlayers;
	const MapFacts &f = FactsFor( m );
	return tf_map_capacity::Capacity( CurrentPlay(), f.counts, f.filePoints );
}

int CTFCreateServerMenu::CurrentPlayers( void )
{
	const char *s = players.GetItem();
	const int n = s ? atoi( s ) : 0;
	return n >= tf_map_capacity::kMinPlayers && n <= tf_map_capacity::kMaxPlayers ? n : cs::kDefaultPlayers;
}

// the offered counts: every even number from 2 up to the capacity, and the capacity itself when it is odd; the wanted count stays when offered, else the largest offered below it
// (above the capacity: the capacity, the map's maximum)
void CTFCreateServerMenu::ApplyPlayers( void )
{
	m_capacity = CurrentCapacity();
	players.MenuClose();
	players.Clear();
	int sel = 0, count = 0;
	auto offer = [&]( int n )
	{
		players.AddItem( m_countNames[n].c_str(), m_countNames[n].c_str());
		if( n <= m_playersWanted )
			sel = count;
		count++;
	};
	for( int n = tf_map_capacity::kMinPlayers; n <= m_capacity; n += 2 )
		offer( n );
	if(( m_capacity & 1 ) != 0 )
		offer( m_capacity );
	if( m_playersWanted > m_capacity )
		sel = count - 1;
	players.SelectItem( sel, false );
	lblCap.szName = m_capacity < tf_map_capacity::kMaxPlayers ? ( m_names.push_back( "max " + std::to_string( m_capacity ) + " on this map" ), m_names.back().c_str()) : "";
	lblCap.VidInit();
	Con_DPrintf( "TFCREATE players offered=%d cap=%d wanted=%d shown=%d\n", count, m_capacity, m_playersWanted, CurrentPlayers());
}

// the human picked a count: it is what he wants from now on, whatever map he looks at
void CTFCreateServerMenu::OnPlayers( void )
{
	m_playersWanted = CurrentPlayers();
}

// the Players row is the topmost control; while another list is open it must not cover that list (and take its clicks)
void CTFCreateServerMenu::Draw()
{
	const CTFDropDownStr *open = m_drops.OpenList();
	if( open && open != &players ) players.iFlags |= QMF_HIDDEN; else players.iFlags &= ~QMF_HIDDEN;
	CMenuFramework::Draw();
}

// slot A / B: round game plays show Round time + Rounds; Team Deathmatch Kill limit + Time limit; Free For All Kill limit + Time limit
void CTFCreateServerMenu::ApplyRows( void )
{
	const cs::GamePlay g = CurrentPlay();
	const bool rounds = cs::IsRoundBased( g );
	ApplyZombieRow();	// P15cr.5
	lblTeam.szName = g == cs::GamePlay::Zombie ? "Look" : "Team";	// P15ci.1: in a Zombie match the choice is the look (Rebel or Special Force)
	roundTime.iFlags &= ~QMF_HIDDEN; target.iFlags &= ~QMF_HIDDEN; tdmKills.iFlags &= ~QMF_HIDDEN; ffaKills.iFlags &= ~QMF_HIDDEN; matchTime.iFlags &= ~QMF_HIDDEN;
	if( rounds )
	{
		tdmKills.Hide(); ffaKills.Hide(); matchTime.Hide();
		lblA.szName = "Round time";
		lblB.szName = "Rounds";
	}
	else
	{
		roundTime.Hide(); target.Hide();
		if( g == cs::GamePlay::TeamDeathmatch ) ffaKills.Hide(); else tdmKills.Hide();
		lblA.szName = "Kill limit";
		lblB.szName = "Time limit";
	}
}

// P15ca.21: the auto-kick box sits under Fill with bots; with Fill off it is hidden and the three rows below move up one
void CTFCreateServerMenu::ApplyBotRows( void )
{
	const bool on = bots.bChecked;
	if( on ) botKick.iFlags &= ~QMF_HIDDEN; else botKick.iFlags |= QMF_HIDDEN;
	const int below = ( on ? 11 : 10 ) + m_subRows;	// P15cr.5: one lower with the Zombie type row; P15dc.2: two lower with the Sub game play and Weapon order rows	// P15ck.8: two rows lower than before the weather rows
	botDiff.MenuClose();	// a list open while the row moves would stay at the old place
	players.MenuClose();
	auto place = [&]( CMenuBaseItem &it, int row, int w ) { it.SetRect( kCtlX, g_firstY + row * g_rowH, w, g_ctlH ); it.VidInit(); };
	place( botDiff, below, kCtlW ); place( botChat, below + 1, kCtlW ); place( password, below + 3, kCtlW );	// P15co.5: Bot chat sits under Bot difficulty
	players.SetRect( kCtlX, g_firstY + ( below + 2 ) * g_rowH + ( g_ctlH > 32 ? 2 : 0 ), kPlayersW, g_ctlH > 32 ? 32 : g_ctlH );	// P15ce.9: 32 high so that 17 rows fit above it at 1024x768; room on the right for the hint
	players.VidInit();
	lblCap.SetRect( kCtlX + kPlayersW + 12, g_firstY + ( below + 2 ) * g_rowH, kCtlW - kPlayersW - 12, g_ctlH );
	lblCap.VidInit();
	CMenuAction *labels[] = { &lblDiff, &lblBotChat, &lblPlayers, &lblPassword };
	for( int i = 0; i < 4; i++ )
	{
		labels[i]->SetRect( kRowX, g_firstY + ( below + i ) * g_rowH, 200, g_ctlH );
		labels[i]->VidInit();
	}
	botKick.VidInit();
}

// P15ck.8: the Weather and Time of day lists of the chosen game play (Ghost and Zombie never offer Snow, Original, Dawn); k and t are selected, Random when the game play does not offer them
// (the row shows the fall-back). Time of day is greyed while Weather is Off and keeps its value.
void CTFCreateServerMenu::FillWeatherRows( tf_weather_choice::HostKind k, tf_weather_choice::HostTime t )
{
	const cs::GamePlay g = CurrentPlay();
	cs::FitWeatherToPlay( g, k, t );
	weather.MenuClose();
	weatherTime.MenuClose();
	weather.Clear();
	weatherTime.Clear();
	int selK = 0, selT = 0, n = 0;
	for( tf_weather_choice::HostKind x : cs::WeatherKindsFor( g ))
	{
		weather.AddItem( tf_weather_choice::Label( x ), tf_weather_choice::SettingWord( x ));
		if( x == k ) selK = n;
		n++;
	}
	n = 0;
	for( tf_weather_choice::HostTime x : cs::WeatherTimesFor( g ))
	{
		weatherTime.AddItem( tf_weather_choice::Label( x ), tf_weather_choice::SettingWord( x ));
		if( x == t ) selT = n;
		n++;
	}
	weather.SelectItem( selK, false );
	weatherTime.SelectItem( selT, false );
	OnWeather();
}

// greyed like Bot difficulty with the box off: a drop-down draws no grey of its own, so the text turns grey and the list cannot be opened
void CTFCreateServerMenu::OnWeather( void )
{
	const bool on = cs::WeatherTimeActive( CurrentWeather());
	weatherTime.SetGrayed( !on );
	if( on ) weatherTime.iFlags &= ~QMF_INACTIVE; else { weatherTime.MenuClose(); weatherTime.iFlags |= QMF_INACTIVE; }
	weatherTime.iBgTextColor = on ? uiPromptTextColor : 0xFF707070u;
	weatherTime.iFgTextColor = on ? uiInputFgColor : 0xFF707070u;
}

void CTFCreateServerMenu::OnBots( void )
{
	// greyed while the box is off: a drop-down draws no grey of its own, so the text turns grey and the list cannot be opened (inactive)
	const bool on = bots.bChecked;
	botDiff.SetGrayed( !on );
	if( on ) botDiff.iFlags &= ~QMF_INACTIVE; else { botDiff.MenuClose(); botDiff.iFlags |= QMF_INACTIVE; }
	botDiff.iBgTextColor = on ? uiPromptTextColor : 0xFF707070u;
	botDiff.iFgTextColor = on ? uiInputFgColor : 0xFF707070u;
	ApplyBotRows();
}

// P15ca.16: greyed like Bot difficulty with the box off: a drop-down draws no grey of its own, so the text turns grey and the list cannot be opened
void CTFCreateServerMenu::ApplyTeamRow( void )
{
	const bool on = tf_team_choice::RowActiveForCreate( CurrentPlay());
	team.SetGrayed( !on );
	if( on ) team.iFlags &= ~QMF_INACTIVE; else { team.MenuClose(); team.iFlags |= QMF_INACTIVE; }
	team.iBgTextColor = on ? uiPromptTextColor : 0xFF707070u;
	team.iFgTextColor = on ? uiInputFgColor : 0xFF707070u;
}

int CTFCreateServerMenu::CurrentKills( void )
{
	const cs::GamePlay g = CurrentPlay();
	if( g == cs::GamePlay::TeamDeathmatch ) return cs::kTdmKills[tdmKills.GetState()];
	if( g == cs::GamePlay::FreeForAll ) return cs::kFfaKills[ffaKills.GetState()];
	return 0;
}

void CTFCreateServerMenu::LoadSaved( void )
{
	room.SetBuffer( EngFuncs::GetCvarString( "ui_tf_cs_room" ));
	cs::GamePlay g;
	if( !cs::GamePlayFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_play" ), g ))
		g = cs::GamePlayFromOld( EngFuncs::GetCvarString( "ui_tf_cs_mode" ));	// a host of the P15ax.4 form
	play.SelectItem( (int)g, false );
	m_lastPlay = g;
	m_maps.clear();
	RefreshMaps( EngFuncs::GetCvarString( "ui_tf_cs_map" ));
	const int t = cs::TargetFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_target" ));
	for( int i = 0; i < cs::kTargetCount; i++ )
		if( cs::kTargets[i] == t ) target.SetState( i );
	m_playersWanted = cs::PlayersWanted( EngFuncs::GetCvarString( "ui_tf_cs_players" ));	// P15ce.9: shown once the map's capacity is known (ApplyPlayers below)
	int secs;
	const char *rt = EngFuncs::GetCvarString( "ui_tf_cs_roundtime" );
	// P15ci.1: nothing saved: the game play's own default (Zombie 3:00); P15cm.7 (H45): hostage rescue 5:00. A saved 2:30 or 5:00 is the old default, not a typed time
	const int defSecs = cs::DefaultRoundSecondsFor( g, CurrentMap());
	const bool typed = rt && rt[0] && cs::ParseRoundTime( rt, secs ) == cs::RoundTimeCheck::Ok && secs != cs::kDefaultRoundSeconds && secs != cs::kDefaultHostageRoundSeconds;
	roundTime.SetBuffer( typed ? rt : cs::FormatRoundTime( defSecs ).c_str());
	m_lastMap = CurrentMap();
	const int tk = cs::TdmKillsFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_tdm_kills" ));
	for( int i = 0; i < cs::kKillChoiceCount; i++ )
		if( cs::kTdmKills[i] == tk ) tdmKills.SetState( i );
	const int fk = cs::FfaKillsFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_ffa_kills" ));
	for( int i = 0; i < cs::kKillChoiceCount; i++ )
		if( cs::kFfaKills[i] == fk ) ffaKills.SetState( i );
	const int mm = cs::MatchMinutesFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_time" ));
	for( int i = 0; i < cs::kTimeChoiceCount; i++ )
		if( cs::kMatchMinutes[i] == mm ) matchTime.SetState( i );
	bots.bChecked = atoi( EngFuncs::GetCvarString( "ui_tf_cs_bots" )) != 0;
	botKick.bChecked = atoi( EngFuncs::GetCvarString( "ui_tf_cs_botkick" )) != 0;	// P15ca.21
	botDiff.SelectItem( cs::BotDifficultyFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_botdiff" )), false );
	zombieType.SetState( (int)tf_zombie_type::FromSaved( EngFuncs::GetCvarString( "ui_tf_cs_zombie_type" )));	// P15cr.5: an older menu saved none: Classic
	subPlay.SetState( (int)tf_deathmatch_type::FromSaved( EngFuncs::GetCvarString( "ui_tf_cs_deathmatch_type" )));	// P15cz.3: missing or unknown: Default
	gunOrder.SetState( (int)tf_gungame_order::FromSaved( EngFuncs::GetCvarString( "ui_tf_cs_gungame_order" )));	// P15dc.2: missing or unknown: Random
	botChat.SetState( (int)cs::BotChatFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_bot_chat" )));	// P15co.5: an older menu saved none: On
	spectate.SelectItem( (int)cs::SpectateFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_spectate" )), false );	// P15ca.15
	tf_team_choice::Choice tc;
	tf_team_choice::FromSaved( EngFuncs::GetCvarString( tf_team_choice::kSavedCvar ), tc );	// P15ca.16: a bad value is Auto
	team.SelectItem( (int)tc, false );
	FillWeatherRows( cs::WeatherKindFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_weather" )), cs::WeatherTimeFromSaved( EngFuncs::GetCvarString( "ui_tf_cs_weather_time" )));	// P15ck.8: an older menu saved none: Random
	ApplyPlayers();	// P15ce.9
}

void CTFCreateServerMenu::SaveChoices( void )
{
	EngFuncs::CvarSetString( "ui_tf_cs_room", room.GetBuffer());
	EngFuncs::CvarSetString( "ui_tf_cs_play", cs::GamePlayName( CurrentPlay()));
	EngFuncs::CvarSetString( "ui_tf_cs_map", CurrentMap());
	EngFuncs::CvarSetString( "ui_tf_cs_target", std::to_string( cs::kTargets[target.GetState()] ).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_players", std::to_string( CurrentPlayers()).c_str());
	int secs;
	if( cs::ParseRoundTime( roundTime.GetBuffer(), secs ) == cs::RoundTimeCheck::Ok )
		EngFuncs::CvarSetString( "ui_tf_cs_roundtime", cs::FormatRoundTime( secs ).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_tdm_kills", std::to_string( cs::kTdmKills[tdmKills.GetState()] ).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_ffa_kills", std::to_string( cs::kFfaKills[ffaKills.GetState()] ).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_time", std::to_string( cs::kMatchMinutes[matchTime.GetState()] ).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_bots", bots.bChecked ? "1" : "0" );
	EngFuncs::CvarSetString( "ui_tf_cs_botkick", botKick.bChecked ? "1" : "0" );	// P15ca.21
	EngFuncs::CvarSetString( "ui_tf_cs_botdiff", std::to_string( CurrentBotDiff()).c_str());
	EngFuncs::CvarSetString( "ui_tf_cs_zombie_type", tf_zombie_type::Word( CurrentZombieType()));	// P15cr.5: kept while the row is hidden
	EngFuncs::CvarSetString( "ui_tf_cs_deathmatch_type", tf_deathmatch_type::Word( CurrentDeathmatchType()));	// P15cz.3: kept while the row is hidden
	EngFuncs::CvarSetString( "ui_tf_cs_gungame_order", tf_gungame_order::Word( CurrentGunGameOrder()));	// P15dc.2: kept while the row is hidden
	EngFuncs::CvarSetString( "ui_tf_cs_bot_chat", cs::BotChatWord( CurrentBotChat()));	// P15co.5
	EngFuncs::CvarSetString( "ui_tf_cs_spectate", cs::SpectateName( CurrentSpectate()));	// P15ca.15
	EngFuncs::CvarSetString( "ui_tf_cs_weather", tf_weather_choice::SettingWord( CurrentWeather()));	// P15ck.8
	EngFuncs::CvarSetString( "ui_tf_cs_weather_time", tf_weather_choice::SettingWord( CurrentWeatherTime()));
	// P15ca.16: the team the host spawns on (Auto when the row is greyed: Free For All has no teams)
	const tf_team_choice::Choice tc = tf_team_choice::RowActiveForCreate( CurrentPlay()) ? CurrentTeam() : tf_team_choice::Choice::Auto;
	EngFuncs::CvarSetString( tf_team_choice::kSavedCvar, tf_team_choice::UserInfoValue( CurrentTeam()));
	EngFuncs::CvarSetString( tf_team_choice::kUserInfoKey, tf_team_choice::UserInfoValue( tc ));
}

void CTFCreateServerMenu::Show( void )
{
	CMenuFramework::Show();	// the first Show builds the widgets (_Init); the saved values go in after it
	m_drops.CloseAll();	// P15bt.1: never a list left open
	LoadSaved();
	password.SetBuffer( "" );	// the password is not remembered
	ApplyRows();
	OnBots();
	ApplyTeamRow();
}

void CTFCreateServerMenu::Hide( void )
{
	m_drops.CloseAll();	// P15bt.1
	CMenuFramework::Hide();
}

bool CTFCreateServerMenu::KeyDown( int key )
{
	if( m_drops.KeyDown( key ))
		return true;
	m_drops.BeforeKey();
	const bool r = CMenuFramework::KeyDown( key );
	m_drops.AfterKey();
	return r;
}

bool CTFCreateServerMenu::KeyUp( int key )
{
	if( m_drops.KeyUp( key ))
		return true;
	m_drops.BeforeKey();
	const bool r = CMenuFramework::KeyUp( key );
	m_drops.AfterKey();
	return r;
}

// P15ci.1 (Z5): picking Zombie puts 3:00 in the round-time field, and leaving it puts the usual time back, unless the host typed another time (a typed time wins); P15cm.7: a map change too (a cs_ map under Default or Ghost: 5:00)
void CTFCreateServerMenu::ApplyRoundTimeDefault( void )
{
	const cs::GamePlay g = CurrentPlay();
	const std::string map = CurrentMap();
	if( g == m_lastPlay && map == m_lastMap )
		return;
	int secs = 0;
	const bool untouched = cs::ParseRoundTime( roundTime.GetBuffer(), secs ) == cs::RoundTimeCheck::Ok && ( !roundTime.GetBuffer()[0] || secs == cs::DefaultRoundSecondsFor( m_lastPlay, m_lastMap.c_str()));
	if( untouched )
		roundTime.SetBuffer( cs::FormatRoundTime( cs::DefaultRoundSecondsFor( g, map.c_str())).c_str());	// P15cm.7 (H45): the field shows 5:00 for hostage rescue
	m_lastPlay = g;
	m_lastMap = map;
}

// the game play changed: the Map list is rebuilt (the chosen map stays when it fits), the rows are swapped
void CTFCreateServerMenu::OnGamePlay( void )
{
	RefreshMaps( CurrentMap());
	ApplyRoundTimeDefault();
	ApplyRows();
	ApplyTeamRow();
	FillWeatherRows( CurrentWeather(), CurrentWeatherTime());	// P15ck.8: a choice the game play does not offer becomes Random
	ApplyPlayers();	// P15ce.9: the capacity depends on the game play (the spawn file counts for Team Deathmatch and Free For All)
}

bool CTFCreateServerMenu::SetGamePlay( const char *name )
{
	cs::GamePlay g;
	if( !cs::GamePlayFromSaved( name, g ))
		return false;
	play.SelectItem( (int)g, false );
	OnGamePlay();
	return true;
}

bool CTFCreateServerMenu::SetMap( const char *name )
{
	for( size_t i = 0; i < m_shown.size(); i++ )
		if( IEqual( m_shown[i], name ? name : "" ))
		{
			map.SelectItem( (int)i, false );
			ApplyRoundTimeDefault();	// P15cm.9: as the widget's CbMap does (a map change holds the per-mode round time default)
			ApplyPlayers();
			return true;
		}
	return false;
}

bool CTFCreateServerMenu::SetTarget( int t )
{
	for( int i = 0; i < cs::kTargetCount; i++ )
		if( cs::kTargets[i] == t ) { target.SetState( i ); return true; }
	return false;
}

bool CTFCreateServerMenu::SetPlayers( int p )
{
	if( p > m_capacity && p >= tf_map_capacity::kMinPlayers && p <= tf_map_capacity::kMaxPlayers )
	{
		m_reason = "over-capacity";
		return false;
	}
	for( int i = 0; i < players.GetCount(); i++ )
	{
		const char *s = players.GetItem( i );
		if( s && atoi( s ) == p )
		{
			players.SelectItem( i, false );
			m_playersWanted = p;
			return true;
		}
	}
	m_reason = "bad-players";
	return false;
}

bool CTFCreateServerMenu::SetRoundTime( const char *text )
{
	roundTime.SetBuffer( text ? text : "" );
	return true;	// the check happens at OK, as for a typed text
}

bool CTFCreateServerMenu::SetKills( int k )
{
	const cs::GamePlay g = CurrentPlay();
	if( g == cs::GamePlay::TeamDeathmatch )
	{
		for( int i = 0; i < cs::kKillChoiceCount; i++ ) if( cs::kTdmKills[i] == k ) { tdmKills.SetState( i ); return true; }
	}
	else if( g == cs::GamePlay::FreeForAll )
	{
		for( int i = 0; i < cs::kKillChoiceCount; i++ ) if( cs::kFfaKills[i] == k ) { ffaKills.SetState( i ); return true; }
	}
	return false;
}

bool CTFCreateServerMenu::SetMatchMinutes( int m )
{
	for( int i = 0; i < cs::kTimeChoiceCount; i++ )
		if( cs::kMatchMinutes[i] == m ) { matchTime.SetState( i ); return true; }
	return false;
}

void CTFCreateServerMenu::SetBots( bool on )
{
	bots.bChecked = on;
	OnBots();
}

void CTFCreateServerMenu::SetBotKick( bool on )
{
	botKick.bChecked = on;
}

bool CTFCreateServerMenu::SetSpectate( const char *name )
{
	for( int i = 0; i < (int)cs::Spectate::Count; i++ )
		if( IEqual( cs::SpectateName( (cs::Spectate)i ), name ? name : "" ) || IEqual( cs::SpectateSetting( (cs::Spectate)i ), name ? name : "" ))
		{
			spectate.SelectItem( i, false );
			return true;
		}
	return false;
}

bool CTFCreateServerMenu::SetWeather( const char *word )
{
	tf_weather_choice::HostKind k;
	for( int i = 0; i < weather.GetCount(); i++ )
		if( tf_weather_choice::FromSetting( weather.GetItem( i ), k ) && ( IEqual( weather.GetItem( i ), word ? word : "" ) || IEqual( tf_weather_choice::Label( k ), word ? word : "" )))
		{
			weather.SelectItem( i, false );
			OnWeather();
			return true;
		}
	return false;
}

bool CTFCreateServerMenu::SetWeatherTime( const char *word )
{
	tf_weather_choice::HostTime t;
	for( int i = 0; i < weatherTime.GetCount(); i++ )
		if( tf_weather_choice::FromSetting( weatherTime.GetItem( i ), t ) && ( IEqual( weatherTime.GetItem( i ), word ? word : "" ) || IEqual( tf_weather_choice::Label( t ), word ? word : "" )))
		{
			weatherTime.SelectItem( i, false );
			return true;
		}
	return false;
}

bool CTFCreateServerMenu::SetDeathmatchType( const char *name )
{
	tf_deathmatch_type::DeathmatchType t;
	if( !cs::DeathmatchTypeRowShown( CurrentPlay()))
	{
		m_reason = "row-hidden";
		return false;
	}
	if( !tf_deathmatch_type::FromWord( name, t ))
	{
		m_reason = "bad-deathmatchtype";
		return false;
	}
	subPlay.SetState( (int)t );
	ApplyZombieRow();	// P15dc.2: the Weapon order row follows the kind (SetState does not call onChanged)
	return true;
}

bool CTFCreateServerMenu::SetGunGameOrder( const char *name )
{
	tf_gungame_order::Order o;
	if( !cs::GunGameOrderRowShown( CurrentPlay(), CurrentDeathmatchType()))
	{
		m_reason = "row-hidden";
		return false;
	}
	if( !tf_gungame_order::FromWord( name, o ))
	{
		m_reason = "bad-gungameorder";
		return false;
	}
	gunOrder.SetState( (int)o );
	return true;
}

bool CTFCreateServerMenu::SetZombieType( const char *name )
{
	tf_zombie_type::ZombieType t;
	if( !cs::ZombieTypeRowShown( CurrentPlay()))
	{
		m_reason = "row-hidden";
		return false;
	}
	if( !tf_zombie_type::FromWord( name, t ))
	{
		m_reason = "bad-zombietype";
		return false;
	}
	zombieType.SetState( (int)t );
	return true;
}

bool CTFCreateServerMenu::SetBotChat( const char *name )
{
	for( int i = 0; i < (int)cs::BotChat::Count; i++ )
		if( IEqual( cs::BotChatWord( (cs::BotChat)i ), name ? name : "" ) || IEqual( cs::BotChatLabel( (cs::BotChat)i ), name ? name : "" ))
		{
			botChat.SetState( i );
			return true;
		}
	return false;
}

bool CTFCreateServerMenu::SetBotDifficulty( const char *name )
{
	for( int d = 0; d < cs::kBotDifficultyCount; d++ )
	{
		char digit[2] = { (char)( '0' + d ), 0 };
		if( IEqual( cs::BotDifficultyName( d ), name ? name : "" ) || !strcmp( digit, name ? name : "" ))
		{
			botDiff.SelectItem( d, false );
			return true;
		}
	}
	return false;
}

bool CTFCreateServerMenu::SetTeam( const char *name )
{
	tf_team_choice::Choice c;
	if( !tf_team_choice::FromSaved( name, c ))
		return false;
	team.SelectItem( (int)c, false );
	return true;
}

void CTFCreateServerMenu::DevNoMaps( void )
{
	m_maps.clear();
	m_shown.clear();
	map.Clear();
	m_names.push_back( "No map installed" );
	map.AddItem( m_names.back().c_str(), "" );
	map.SelectItem( 0, false );
}

void CTFCreateServerMenu::OpenLoadouts( bool now )
{
	const char *ctx = cs::ModeFor( CurrentPlay()) == cs::Mode::Zombie ? tf_vip_rules::kBanZombie : tf_vip_rules::BanContextForCreate( cs::ModeFor( CurrentPlay()) == cs::Mode::Default || cs::ModeFor( CurrentPlay()) == cs::Mode::Ghost, CurrentMap());	// P15ci.1: Zombie bans the shield only	// P15cf.2: Ghost plays the Default missions	// P15ba.4: banned weapons are marked for an as_ map
	EngFuncs::CvarSetString( tf_vip_rules::kBanCvar, ctx );
	Con_DPrintf( "TFCREATE loadouts ban=%s\n", ctx[0] ? ctx : "none" );
	if( now )
		UI_TFLoadout_Create();	// the test build's tf_dev_createserver loadouts: at once (a queued command would run after the rest of the script)
	else
		EngFuncs::ClientCmd( false, "menu_tfloadout_create\n" );
}

#ifdef TF_DEV_TESTS
// click <play|map|team|spectate|weather|weathertime|botdiff|room|bots|empty|mapitem N>: the cursor goes to the centre of the control's closed button (empty: a point right of the form, no control; mapitem N: row N of the open Map list)
// P15ce.8: click <players|target|tdmkills|ffakills|time>:<value>: the cursor goes to the centre of that value's segment of the row (refused unknown-value / hidden row)
std::string CTFCreateServerMenu::DevClick( const char *target )
{
	const std::string t = target ? target : "";
	const size_t colon = t.find( ':' );
	if( colon != std::string::npos )
	{
		const std::string row = t.substr( 0, colon );
		const int value = atoi( t.c_str() + colon + 1 );
		CMenuSwitch *sw = nullptr;
		const int *values = nullptr;
		int count = 0;
		if( row == "players" )
		{
			// P15ce.9: the drop-down: open it with a click on its closed button, then click the row of that value (the list opens upward: the rows start at the control's top)
			int at = -1;
			for( int i = 0; i < players.GetCount(); i++ ) { const char *s = players.GetItem( i ); if( s && atoi( s ) == value ) at = i; }
			if( at < 0 ) return "refused unknown-value";
			if( !players.IsOpen())
			{
				Point p0 = players.GetRenderPosition(); Size s0 = players.GetRenderSize();
				UI_MouseMove( p0.x + s0.w / 3, p0.y + s0.h / 2 );
				KeyDown( K_MOUSE1 );
				KeyUp( K_MOUSE1 );
				if( !players.IsOpen()) return "refused not-opened";
			}
			Point p = players.GetRenderPosition(); Size sz = players.GetRenderSize();
			const int rowH = sz.h / ( players.GetCount() + 1 );
			UI_MouseMove( p.x + sz.w / 3, p.y + rowH * at + rowH / 2 );
			KeyDown( K_MOUSE1 );
			KeyUp( K_MOUSE1 );
			return "ok";
		}
		else if( row == "target" ) { sw = &this->target; values = cs::kTargets; count = cs::kTargetCount; }
		else if( row == "tdmkills" ) { sw = &tdmKills; values = cs::kTdmKills; count = cs::kKillChoiceCount; }
		else if( row == "ffakills" ) { sw = &ffaKills; values = cs::kFfaKills; count = cs::kKillChoiceCount; }
		else if( row == "time" ) { sw = &matchTime; values = cs::kMatchMinutes; count = cs::kTimeChoiceCount; }
		else if( row == "zombietype" )	// P15cr.5: click zombietype:<0 Classic | 1 Survivor | 2 Nemesis | 3 Mix>
		{
			if( value < 0 || value >= (int)tf_zombie_type::ZombieType::Count ) return "refused unknown-value";
			if( zombieType.iFlags & QMF_HIDDEN ) return "refused hidden";
			Point p = zombieType.GetRenderPosition(); Size sz = zombieType.GetRenderSize();
			UI_MouseMove( p.x + (int)( sz.w * ( value + 0.5f ) / (int)tf_zombie_type::ZombieType::Count ), p.y + sz.h / 2 );
			KeyDown( K_MOUSE1 );
			KeyUp( K_MOUSE1 );
			return "ok";
		}
		else if( row == "gungameorder" )	// P15dc.2: click gungameorder:<0 Sequential | 1 Random>
		{
			if( value < 0 || value >= (int)tf_gungame_order::Order::Count ) return "refused unknown-value";
			if( gunOrder.iFlags & QMF_HIDDEN ) return "refused hidden";
			Point p = gunOrder.GetRenderPosition(); Size sz = gunOrder.GetRenderSize();
			UI_MouseMove( p.x + (int)( sz.w * ( value + 0.5f ) / (int)tf_gungame_order::Order::Count ), p.y + sz.h / 2 );
			KeyDown( K_MOUSE1 );
			KeyUp( K_MOUSE1 );
			return "ok";
		}
		else if( row == "deathmatchtype" )	// P15cz.3: click deathmatchtype:<0 Default | 1 Gun game | 2 Random>
		{
			if( value < 0 || value >= (int)tf_deathmatch_type::DeathmatchType::Count ) return "refused unknown-value";
			if( subPlay.iFlags & QMF_HIDDEN ) return "refused hidden";
			Point p = subPlay.GetRenderPosition(); Size sz = subPlay.GetRenderSize();
			UI_MouseMove( p.x + (int)( sz.w * ( value + 0.5f ) / (int)tf_deathmatch_type::DeathmatchType::Count ), p.y + sz.h / 2 );
			KeyDown( K_MOUSE1 );
			KeyUp( K_MOUSE1 );
			return "ok";
		}
		else if( row == "botchat" )	// P15co.5: click botchat:<0 On | 1 Team plans only | 2 Off>: the segments are as wide as their texts, so the cursor goes to the middle of the text part
		{
			static const float kAt[3] = { 0.07f, 0.47f, 0.90f };
			if( value < 0 || value > 2 ) return "refused unknown-value";
			Point p = botChat.GetRenderPosition(); Size sz = botChat.GetRenderSize();
			UI_MouseMove( p.x + (int)( sz.w * kAt[value] ), p.y + sz.h / 2 );
			KeyDown( K_MOUSE1 );
			KeyUp( K_MOUSE1 );
			return "ok";
		}
		else return "refused unknown-target";
		int at = -1;
		for( int i = 0; i < count; i++ ) if( values[i] == value ) at = i;
		if( at < 0 ) return "refused unknown-value";
		if( sw->iFlags & QMF_HIDDEN ) return "refused hidden";
		Point p = sw->GetRenderPosition(); Size sz = sw->GetRenderSize();
		UI_MouseMove( p.x + (int)( sz.w * ( at + 0.5f ) / count ), p.y + sz.h / 2 );
		KeyDown( K_MOUSE1 );
		KeyUp( K_MOUSE1 );
		return "ok";
	}
	CMenuBaseItem *item = nullptr;
	int x = 0, y = 0;
	if( t == "play" ) item = &play; else if( t == "map" ) item = &map; else if( t == "botdiff" ) item = &botDiff; else if( t == "team" ) item = &team; else if( t == "spectate" ) item = &spectate; else if( t == "weather" ) item = &weather; else if( t == "weathertime" ) item = &weatherTime;
	else if( t == "room" ) item = &room; else if( t == "bots" ) item = &bots; else if( t == "players" ) item = &players;	// P15ce.9: the closed button; playersitem<k>: row k of the open list
	else if( t == "botkick" ) { if( !bots.bChecked ) return "refused hidden"; item = &botKick; }	// P15ca.21: a hidden box cannot be reached by a click
	if( item )
	{
		Point p = item->GetRenderPosition(); Size sz = item->GetRenderSize();
		x = p.x + ( ( t == "bots" || t == "botkick" ) ? sz.w / 2 : sz.w / 3 ); y = p.y + sz.h / 2;	// a drop-down is clicked on its text part
	}
	else if( t == "empty" ) { x = (int)ScreenWidth - 40; y = (int)ScreenHeight - 40; }
	else if( t.compare( 0, 11, "playersitem" ) == 0 )
	{
		const int row = atoi( t.c_str() + 11 );
		const int rows = players.GetCount();
		if( !players.IsOpen() || row < 0 || row >= rows ) return "refused no-open-list";
		Point p = players.GetRenderPosition(); Size sz = players.GetRenderSize();
		const int rowH = sz.h / ( rows + 1 );
		x = p.x + sz.w / 3; y = p.y + rowH * row + rowH / 2;
	}
	else if( t.compare( 0, 11, "weatheritem" ) == 0 || t.compare( 0, 15, "weathertimeitem" ) == 0 )	// P15ck.8: row N of the open Weather or Time of day list (the lists open downward)
	{
		CTFDropDownStr &dd = t[7] == 't' ? weatherTime : weather;
		const int row = atoi( t.c_str() + ( t[7] == 't' ? 15 : 11 ));
		const int rows = dd.GetCount();
		if( !dd.IsOpen() || row < 0 || row >= rows ) return "refused no-open-list";
		Point p = dd.GetRenderPosition(); Size sz = dd.GetRenderSize();
		const int rowH = sz.h / ( rows + 1 );
		x = p.x + sz.w / 3; y = p.y + rowH * ( row + 1 ) + rowH / 2;
	}
	else if( t.compare( 0, 7, "mapitem" ) == 0 )
	{
		const int row = atoi( t.c_str() + 7 );
		const int rows = map.GetCount();
		if( !map.IsOpen() || row < 0 || row >= rows ) return "refused no-open-list";
		Point p = map.GetRenderPosition(); Size sz = map.GetRenderSize();
		const int rowH = sz.h / ( rows + 1 );
		x = p.x + sz.w / 3; y = p.y + rowH * ( row + 1 ) + rowH / 2;
	}
	else return "refused unknown-target";
	UI_MouseMove( x, y );
	KeyDown( K_MOUSE1 );
	KeyUp( K_MOUSE1 );
	return "ok";
}
#endif

std::string CTFCreateServerMenu::State( void )
{
	char buf[1400];
	const cs::GamePlay g = CurrentPlay();
	const bool rounds = cs::IsRoundBased( g );
	const char *setting = cs::ModeSetting( cs::ModeFor( g ));
	snprintf( buf, sizeof( buf ), "TFCREATESTATE room=\"%s\" play=\"%s\" mode=%s map=%s maps=%d rows=%s roundtime=%s target=%s kills=%s time=%s bots=%s botkick=%s botdiffrow=%d botdiff=%s botchat=%s botchatrow=%d zombietype=%s zombierow=%d subplay=%s subplayrow=%d spectate=%s players=%d password=%s team=%s weather=%s weathertime=%s weathertimegrey=%d open=%s openCount=%d cap=%d order=%s orderrow=%d",
		room.GetBuffer(), cs::GamePlayName( g ), setting[0] ? setting : "default", CurrentMap(), (int)m_shown.size(), rounds ? "round" : ( g == cs::GamePlay::TeamDeathmatch ? "tdm" : "ffa" ),
		rounds ? roundTime.GetBuffer() : "-", rounds ? std::to_string( cs::kTargets[target.GetState()] ).c_str() : "-",
		rounds ? "-" : std::to_string( CurrentKills()).c_str(), rounds ? "-" : std::to_string( cs::kMatchMinutes[matchTime.GetState()] ).c_str(),
		bots.bChecked ? "fill" : "off", BotKickName(), ( botDiff.pos.y - g_firstY ) / g_rowH, bots.bChecked ? cs::BotDifficultyName( CurrentBotDiff()) : "grey", cs::BotChatWord( CurrentBotChat()), ( botChat.pos.y - g_firstY ) / g_rowH, tf_zombie_type::Word( CurrentZombieType()), cs::ZombieTypeRowShown( g ) ? ( zombieType.pos.y - g_firstY ) / g_rowH : -1, tf_deathmatch_type::Word( CurrentDeathmatchType()), cs::DeathmatchTypeRowShown( g ) ? ( subPlay.pos.y - g_firstY ) / g_rowH : -1, cs::SpectateSetting( CurrentSpectate()),
		CurrentPlayers(), password.GetBuffer()[0] ? "set" : "empty", tf_team_choice::RowActiveForCreate( g ) ? tf_team_choice::LogName( CurrentTeam()) : "grey", tf_weather_choice::SettingWord( CurrentWeather()), tf_weather_choice::SettingWord( CurrentWeatherTime()), cs::WeatherTimeActive( CurrentWeather()) ? 0 : 1, m_drops.OpenName(), m_drops.OpenCount(), m_capacity, tf_gungame_order::Word( CurrentGunGameOrder()), cs::GunGameOrderRowShown( g, CurrentDeathmatchType()) ? ( gunOrder.pos.y - g_firstY ) / g_rowH : -1 );
	return buf;
}

bool CTFCreateServerMenu::Start( bool confirmed )
{
	cs::GameForm f;
	f.room = room.GetBuffer();
	f.play = CurrentPlay();
	f.map = CurrentMap();
	f.target = cs::kTargets[target.GetState()];
	f.players = CurrentPlayers();
	f.capacity = m_capacity;	// P15ce.9
	f.password = password.GetBuffer();
	f.roundTime = roundTime.GetBuffer();
	f.kills = CurrentKills();
	f.matchMinutes = cs::kMatchMinutes[matchTime.GetState()];
	f.fillBots = bots.bChecked;
	f.autoKickBots = botKick.bChecked;	// P15ca.21: the remembered tick (PlanGame sends 1 when Fill is off)
	f.botDifficulty = CurrentBotDiff();
	f.spectate = CurrentSpectate();	// P15ca.15
	f.weather = CurrentWeather();	// P15ck.8
	f.weatherTime = CurrentWeatherTime();
	f.botChat = CurrentBotChat();	// P15co.5
	f.zombieType = CurrentZombieType();	// P15cr.5 (PlanGame sends classic for another game play)
	f.gungameOrder = CurrentGunGameOrder();	// P15dc.2 (PlanGame sends random while the row is hidden)
	f.deathmatchType = CurrentDeathmatchType();	// P15cz.3 (PlanGame sends default for another game play)
	cs::GamePlan plan;
	const cs::StartCheck check = cs::PlanGame( f, !m_shown.empty() && MapInstalled( f.map ), plan );
	if( check == cs::StartCheck::NoMap || check == cs::StartCheck::MapNotForPlay )
	{
		m_reason = "no-map";
		Con_DPrintf( "TFCREATE start refused %s\n", check == cs::StartCheck::NoMap ? "no-map" : "map-not-for-play" );
		UI_ShowMessageBox( m_maps.empty() ? "No map installed: add a map to tactical-force/maps." : "No map for this game play: choose another game play or install a map." );
		return false;
	}
	if( check == cs::StartCheck::BadPassword )
	{
		m_reason = "bad-password";
		Con_DPrintf( "TFCREATE start refused bad-password\n" );
		UI_ShowMessageBox( "The password may use up to 32 letters, digits and symbols, without spaces, \\, \" or ;." );
		return false;
	}
	if( check == cs::StartCheck::BadRoundTime )
	{
		m_reason = "bad-round-time";
		Con_DPrintf( "TFCREATE start refused bad-round-time\n" );
		UI_ShowMessageBox( "Round time: type minutes:seconds from 1:00 to 9:00, for example 2:30." );
		return false;
	}
	{
		// P15bv.5: a profile with an invalid loadout (over the 10-point budget, ...) cannot start a game
		char why[300];
		if( !LoadoutGateOk( why, sizeof( why )))
		{
			m_reason = "loadout";
			Con_DPrintf( "TFCREATE start refused loadout %s\n", why );
			UI_ShowMessageBox( why );
			return false;
		}
	}
	if( CL_IsActive() && !confirmed )
	{
		m_reason = "confirm";
		confirm.Show();
		return false;
	}

	SaveChoices();
	if( EngFuncs::GetCvarFloat( "host_serverstate" ))
		EngFuncs::HostEndGame( EngFuncs::GetCvarFloat( "maxplayers" ) == 1.0f ? "end of the game" : "starting new server" );

	EngFuncs::CvarSetValue( "deathmatch", 1.0f );
	EngFuncs::PlayBackgroundTrack( NULL, NULL );

	char cmd[1024];
	snprintf( cmd, sizeof( cmd ), "exec %s\n", EngFuncs::GetCvarString( "lservercfgfile" ));
	EngFuncs::ClientCmd( true, cmd );

	// the form wins over a config file: set after the exec
	EngFuncs::CvarSetString( "hostname", plan.base.hostname.c_str());
	EngFuncs::CvarSetString( "sv_password", plan.base.password.c_str());
	for( const cs::Setting &s : plan.settings )	// what is set is decided by the tested rules module (tf_create_server.cpp)
		EngFuncs::CvarSetString( s.name.c_str(), s.value.c_str());
	for( const cs::Setting &s : plan.weather )	// P15ck.8: tf_weather and tf_weather_time, for every map reached without a vote (P15ck.2 reads them at each map load)
		EngFuncs::CvarSetString( s.name.c_str(), s.value.c_str());
	EngFuncs::CvarSetString( plan.botChat.name.c_str(), plan.botChat.value.c_str());	// P15co.5: tf_bot_chat, read at every bot line
	EngFuncs::CvarSetString( plan.zombieType.name.c_str(), plan.zombieType.value.c_str());	// P15cr.5: tf_zombie_type, read at every map load (a vote's type applies to its map only)
	EngFuncs::CvarSetString( plan.gungameOrder.name.c_str(), plan.gungameOrder.value.c_str());	// P15dc.2: tf_gungame_order, read at every map load (a vote's order applies to its map only)
	EngFuncs::CvarSetString( plan.deathmatchType.name.c_str(), plan.deathmatchType.value.c_str());	// P15cz.3: tf_deathmatch_type, read at every map load (a vote's kind applies to its map only)
	EngFuncs::CvarSetValue( "public", 1.0f );	// listed on the LAN and the Internet; no private option
	EngFuncs::CvarSetValue( "sv_nat", 0.0f );
	EngFuncs::CvarSetValue( "maxplayers", (float)plan.base.players );

	const bool rounds = cs::IsRoundBased( plan.play );
	Con_DPrintf( "TFCREATE start team=%s map=%s play=\"%s\" mode=%s target=%s roundtime=%s kills=%s time=%s bots=%s botkick=%s botdiff=%s spectate=%s weather=%s weathertime=%s botchat=%s zombietype=%s deathmatchtype=%s gungameorder=%s players=%d cap=%d room=\"%s\" password=%s\n", tf_team_choice::LogName( tf_team_choice::RowActiveForCreate( plan.play ) ? CurrentTeam() : tf_team_choice::Choice::Auto ), plan.base.map.c_str(),
		cs::GamePlayName( plan.play ), plan.base.modeSetting.empty() ? "default" : plan.base.modeSetting.c_str(),
		rounds ? std::to_string( plan.base.target ).c_str() : "-", rounds ? cs::FormatRoundTime( plan.roundSeconds ).c_str() : "-",
		plan.kills ? std::to_string( plan.kills ).c_str() : "-", rounds ? "-" : std::to_string( plan.matchMinutes ).c_str(),
		plan.fillBots ? "fill" : "off", plan.fillBots ? ( plan.autoKickBots ? "on" : "off" ) : "hidden", tolower_name( cs::BotDifficultyName( plan.botDifficulty )).c_str(), cs::SpectateSetting( plan.spectate ), plan.weather[0].value.c_str(), plan.weather[1].value.c_str(), plan.botChat.value.c_str(), plan.zombieType.value.c_str(), plan.deathmatchType.value.c_str(), plan.gungameOrder.value.c_str(), plan.base.players, m_capacity, plan.base.hostname.c_str(), plan.base.password.empty() ? "empty" : "set" );

	// hack as the stock screen: wait three frames so the old server shuts down, reapply maxplayers and start the map
	char mapEsc[256];
	Com_EscapeCommand( mapEsc, plan.base.map.c_str(), sizeof( mapEsc ));
	snprintf( cmd, sizeof( cmd ), "disconnect;menu_connectionprogress localserver;wait;wait;wait;maxplayers %i;latch;map %s\n", plan.base.players, mapEsc );
#ifdef TF_DEV_TESTS
	if( !m_startExec.empty())
	{
		const size_t n = strlen( cmd );
		if( n > 0 && cmd[n - 1] == '\n' ) cmd[n - 1] = 0;
		snprintf( cmd + strlen( cmd ), sizeof( cmd ) - strlen( cmd ), ";exec %s\n", m_startExec.c_str());
	}
	EngFuncs::ClientCmd( false, cmd );
#else
	EngFuncs::ClientCmd( false, cmd );
#endif
	m_reason = "started";
	return true;
}

ADD_MENU( menu_tfcreateserverform, CTFCreateServerMenu, UI_TFCreateServer_Menu );

#ifdef TF_DEV_TESTS
std::string tf_create_server_menu::Dev( const char *action, const char *value )
{
	CTFCreateServerMenu *m = menu_tfcreateserverform;
	if( !m )
		return "refused no-menu";
	const std::string a = action ? action : "";
	const std::string v = value ? value : "";
	if( a == "open" ) { UI_TFCreateServer_Menu(); return "ok"; }
	if( a == "state" ) return "ok " + m->State();
	if( a == "room" ) { m->room.SetBuffer( v.c_str()); return "ok"; }
	if( a == "password" ) { m->password.SetBuffer( v.c_str()); return "ok"; }
	if( a == "play" ) return m->SetGamePlay( v.c_str()) ? "ok" : "refused unknown-play";
	if( a == "mode" )	// the P15ax.4 action, kept for old scripts: Default is Bomb Defuse
	{
		const cs::GamePlay g = cs::GamePlayFromOld( v.c_str());
		return m->SetGamePlay( cs::GamePlayName( g )) ? "ok" : "refused unknown-mode";
	}
	if( a == "map" ) return m->SetMap( v.c_str()) ? "ok" : "refused unknown-map";
	if( a == "target" ) return m->SetTarget( atoi( v.c_str())) ? "ok" : "refused bad-target";
	if( a == "players" ) return m->SetPlayers( atoi( v.c_str())) ? "ok" : "refused " + m->m_reason;	// P15ce.9: over-capacity or bad-players
	if( a == "roundtime" ) return m->SetRoundTime( v.c_str()) ? "ok" : "refused bad-roundtime";
	if( a == "kills" ) return m->SetKills( atoi( v.c_str())) ? "ok" : "refused bad-kills";
	if( a == "time" ) return m->SetMatchMinutes( atoi( v.c_str())) ? "ok" : "refused bad-time";
	if( a == "bots" ) { m->SetBots( atoi( v.c_str()) != 0 ); return "ok"; }
	if( a == "botkick" ) { m->SetBotKick( atoi( v.c_str()) != 0 ); return "ok"; }	// P15ca.21: also while hidden
	if( a == "spectate" ) return m->SetSpectate( v.c_str()) ? "ok" : "refused bad-spectate";
	if( a == "weather" ) return m->SetWeather( v.c_str()) ? "ok" : "refused bad-weather";	// P15ck.8
	if( a == "weathertime" ) return m->SetWeatherTime( v.c_str()) ? "ok" : "refused bad-weathertime";
	if( a == "team" ) return m->SetTeam( v.c_str()) ? "ok" : "refused bad-team";
	if( a == "botdiff" ) return m->SetBotDifficulty( v.c_str()) ? "ok" : "refused bad-botdiff";
	if( a == "gungameorder" ) return m->SetGunGameOrder( v.c_str()) ? "ok" : "refused " + m->m_reason;	// P15dc.2
	if( a == "deathmatchtype" ) return m->SetDeathmatchType( v.c_str()) ? "ok" : "refused " + m->m_reason;	// P15cz.3
	if( a == "zombietype" ) return m->SetZombieType( v.c_str()) ? "ok" : "refused " + m->m_reason;	// P15cr.5
	if( a == "botchat" ) return m->SetBotChat( v.c_str()) ? "ok" : "refused bad-botchat";	// P15co.5
	if( a == "loadouts" ) { m->OpenLoadouts( true ); return "ok"; }
	if( a == "opendrop" ) { if( v == "play" || v == "mode" ) m->play.MenuOpen(); else if( v == "botdiff" ) m->botDiff.MenuOpen(); else if( v == "team" ) m->team.MenuOpen(); else if( v == "spectate" ) m->spectate.MenuOpen(); else if( v == "weather" ) m->weather.MenuOpen(); else if( v == "weathertime" ) m->weatherTime.MenuOpen(); else m->map.MenuOpen(); return "ok"; }	// opendrop play|map|botdiff (default map; mode is an alias of play)
	if( a == "closedrop" ) { m->play.MenuClose(); m->map.MenuClose(); m->botDiff.MenuClose(); m->team.MenuClose(); m->spectate.MenuClose(); m->weather.MenuClose(); m->weatherTime.MenuClose(); return "ok"; }
	if( a == "click" ) return m->DevClick( v.c_str());	// P15bt.1: the real dispatch path (cursor move, KeyDown, KeyUp of the left mouse button)
	if( a == "escape" ) { m->KeyDown( K_ESCAPE ); m->KeyUp( K_ESCAPE ); return "ok"; }
	if( a == "nomap" ) { m->DevNoMaps(); return "ok"; }
	if( a == "cancel" ) { m->Hide(); return "ok"; }
	if( a == "okexec" ) { m->m_startExec = v; const bool r = m->Start( true ); m->m_startExec.clear(); return r ? "ok started" : "refused " + m->m_reason; }
	if( a == "ok" ) { const bool r = m->Start( true ); return r ? "ok started" : "refused " + m->m_reason; }
	return "refused unknown-action";
}
#endif
