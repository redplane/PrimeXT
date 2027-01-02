#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "shake.h"
#include "user_messages.h"

int giPrecacheGrunt = 0;
int gmsgShake = 0;
int gmsgFade = 0;
int gmsgSelAmmo = 0;
int gmsgResetHUD = 0;
int gmsgInitHUD = 0;
int gmsgShowGameTitle = 0;
int gmsgCurWeapon = 0;
int gmsgWeapons = 0;
int gmsgHealth = 0;
int gmsgBattery = 0;	// P15ba.7: the armour the HUD AC row shows
int gmsgDamage = 0;
int gmsgTrain = 0;
int gmsgLogo = 0;
int gmsgWeaponList = 0;
int gmsgAmmoX = 0;
int gmsgHudText = 0;
int gmsgDeathMsg = 0;
int gmsgScoreInfo = 0;
int gmsgTeamInfo = 0;
int gmsgTFRadar = 0;
int gmsgTFAccuracy = 0;
int gmsgTFTrigger = 0;
int gmsgTeamScore = 0;
int gmsgGameMode = 0;
int gmsgTFMode = 0;
int gmsgTFWeather = 0;
int gmsgTFThunder = 0;
int gmsgTFVip = 0;
int gmsgTFFlash = 0;
int gmsgTFHostHP = 0;
int gmsgTFTags = 0;
int gmsgTFHostage = 0;
int gmsgTFZombie = 0;
int gmsgTFMarks = 0;
int gmsgTFTagPos = 0;
int gmsgTFBarTime = 0;
int gmsgTFBomb = 0;
int gmsgTFBombSnd = 0;
int gmsgTFRound = 0;
int gmsgTFMission = 0;
int gmsgTFSpec = 0;	// P15ca.15
int gmsgTFKillcam = 0;	// P15ca.14
int gmsgTFKillMark = 0;	// P15ca.6
int gmsgTFMapReset = 0;
int gmsgMOTD = 0;
int gmsgServerName = 0;
int gmsgAmmoPickup = 0;
int gmsgWeapPickup = 0;
int gmsgItemPickup = 0;
int gmsgHideWeapon = 0;
int gmsgSetCurWeap = 0;
int gmsgSayText = 0;
int gmsgTextMsg = 0;
int gmsgSetFOV = 0;
int gmsgShowMenu = 0;
int gmsgGeigerRange = 0;
int gmsgTeamNames = 0;

// g-cont. begin custom Xash messages
int gmsgParticle = 0;
int gmsgKillPart = 0;
int gmsgCustomDecal = 0;
int gmsgStudioDecal = 0;
int gmsgKillDecals = 0;
int gmsgMusicFade = 0;
int gmsgRainData = 0;
int gmsgStatusIcon = 0;
int gmsgSetupBones = 0;
int gmsgPostFxSettings = 0;
int gmsgTFLoadout = 0;
int gmsgTFLoadProf = 0;
int gmsgTFLoadSet = 0;
int gmsgTFChat = 0;
int gmsgTFChatRoster = 0;
int gmsgTFVote = 0;

void LinkUserMessages()
{
	// Already taken care of?
	if (gmsgSelAmmo)
	{
		return;
	}

	gmsgSelAmmo = REG_USER_MSG("SelAmmo", sizeof(SelAmmo));
	gmsgCurWeapon = REG_USER_MSG("CurWeapon", 3);
	gmsgWeapons = REG_USER_MSG("Weapons", MAX_WEAPON_BYTES);
	gmsgGeigerRange = REG_USER_MSG("Geiger", 1);
	gmsgHealth = REG_USER_MSG("Health", 1);
	gmsgBattery = REG_USER_MSG("Battery", 2);
	gmsgDamage = REG_USER_MSG("Damage", 12);
	gmsgTrain = REG_USER_MSG("Train", 1);
	gmsgHudText = REG_USER_MSG("HudText", -1);
	gmsgSayText = REG_USER_MSG("SayText", -1);
	gmsgTextMsg = REG_USER_MSG("TextMsg", -1);
	gmsgWeaponList = REG_USER_MSG("WeaponList", -1);
	gmsgResetHUD = REG_USER_MSG("ResetHUD", 1);		// called every respawn
	gmsgInitHUD = REG_USER_MSG("InitHUD", 0);		// called every time a new player joins the server
	gmsgShowGameTitle = REG_USER_MSG("GameTitle", 1);
	gmsgDeathMsg = REG_USER_MSG("DeathMsg", -1);
	gmsgScoreInfo = REG_USER_MSG("ScoreInfo", 9);
	gmsgTeamInfo = REG_USER_MSG("TeamInfo", -1);  // sets the name of a player's team
	gmsgTeamScore = REG_USER_MSG("TeamScore", -1);  // sets the score of a team on the scoreboard
	gmsgGameMode = REG_USER_MSG("GameMode", 1);
	gmsgTFFlash = REG_USER_MSG("TFFlash", -1);	// P15ag: byte afterimage, byte tinnitus, short effect time (cs), coord x3 blast point
	gmsgTFHostage = REG_USER_MSG("TFHostage", -1);	// P15cm.5: byte kind (0 counts: byte alive, byte rescued, byte dead; 1 hostage killed: byte killer index); an older client has no hook and skips it by size
	gmsgTFZombie = REG_USER_MSG("TFZombie", -1);	// P15ci.2: byte kind (0 state), byte phase, byte countdown, short health (-1 not a zombie), byte skill state, byte skill tenths
	gmsgTFHostHP = REG_USER_MSG("TFHostHP", -1);	// P15cu.1: byte n, n x ( u16 entity index, byte health % ): health only, never the trait, never a position
	gmsgTFTags = REG_USER_MSG("TFTags", -1);	// P15ca.20: byte n, n x ( byte index, byte health %, byte armour % )
	gmsgTFMarks = REG_USER_MSG("TFMarks", -1);	// P15ch.1: byte n, n x ( byte index, byte flags: team bits 0-1, alive bit 2 ), in place order
	gmsgTFTagPos = REG_USER_MSG("TFTagPos", -1);	// P15cg.2: byte n, n x ( byte index, byte flags (bit 0 ducking), short x, short y, short z ): hidden ghost teammates, Rebel clients only
	gmsgTFMode = REG_USER_MSG("TFMode", 1);	// P15b: byte = tf_game_mode::Mode
	gmsgTFWeather = REG_USER_MSG("TFWeather", 10);	// P15ck.2: the weather plan (tf_weather_rules::Encode): byte version, time, precip, fog, flags, short seed, char wind x y, byte family
	gmsgTFThunder = REG_USER_MSG("TFThunder", 2);	// P15ck.7: short seed of one lightning strike (tf_weather_storm)
	gmsgTFVip = REG_USER_MSG("TFVip", 1);	// P15ba.5: byte = the VIP's player index (0 = none)
	gmsgTFBarTime = REG_USER_MSG("TFBarTime", 2);	// P15e: short seconds (0 = hide)
	gmsgTFBomb = REG_USER_MSG("TFBomb", 4);	// P15e: byte state, short tenths since the plant, byte timer seconds
	gmsgTFBombSnd = REG_USER_MSG("TFBombSnd", 15);	// P15e: byte sound, long x y z, byte volume, byte attenuation x 64
	gmsgTFRound = REG_USER_MSG("TFRound", 8);	// P15f: byte phase, short seconds left in the phase, byte round number, byte winner, byte Rebel wins, byte Special Force wins; P15s: + byte kill limit (0 in bomb defuse), the wins are the team kills in team deathmatch
	gmsgTFMapReset = REG_USER_MSG( "TFMapReset", 0 );	// P15j: the round restart cleaned the map: clear decals and temporary entities
	gmsgTFMission = REG_USER_MSG("TFMission", 1);	// P15h: byte 0 clear, 1 mission success, 2 mission failed
	gmsgTFSpec = REG_USER_MSG("TFSpec", 4);	// P15ca.15: byte view (tf_spectate_rules::View), byte target (0 none), byte setting (0 team, 1 all, 2 free), byte target health
	gmsgTFKillcam = REG_USER_MSG("TFKillcam", -1);	// P15ca.14: byte MsgType, then the body of game_shared/tf_killcam.h
	gmsgTFKillMark = REG_USER_MSG("TFKillMark", 1);	// P15ca.6: byte tf_kill_mark::Mark (the kill mark image of the killer, the planter or the defuser)
	gmsgTFLoadProf = REG_USER_MSG("TFLoadProf", 6);	// P15da.1: byte changes left, byte event (tf_loadout_lock::ProfileEvent), byte refusal (Refusal), byte flags (1 Gun game, 2 a set is registered, 4 applied now, 8 kept for the next spawn), short tag of the registered set
	gmsgTFLoadSet = REG_USER_MSG("TFLoadSet", -1);	// P15da.1: byte index 0..2, byte selected 0..2, string wire (one of the three registered loadouts)
	gmsgTFLoadout = REG_USER_MSG("TFLoadout", 4);	// P15aq.3: byte verdict (tf_loadout_choice::Verdict), byte event (Status, Applied, Refused), short tag of the wire in use (0 = none)
	gmsgTFVote = REG_USER_MSG("TFVote", -1);	// P15ca.17: see game_shared/tf_map_vote.h (byte stage, byte seconds x 4, byte my vote, byte winner, byte N, N counts, [strings])
	gmsgTFChat = REG_USER_MSG("TFChat", -1);	// P15co.1: see game_shared/tf_chat.h (byte kind, byte flags, byte slot, long chat id, byte team, string name, string text)
	gmsgTFChatRoster = REG_USER_MSG("TFChatRoster", -1);	// P15co.1: byte op (0 full), long session, byte your slot, long your chat id
	gmsgMOTD = REG_USER_MSG("MOTD", -1);
	gmsgServerName = REG_USER_MSG("ServerName", -1);
	gmsgAmmoPickup = REG_USER_MSG("AmmoPickup", 2);
	gmsgWeapPickup = REG_USER_MSG("WeapPickup", 1);
	gmsgItemPickup = REG_USER_MSG("ItemPickup", -1);
	gmsgHideWeapon = REG_USER_MSG("HideWeapon", 1);
	gmsgSetFOV = REG_USER_MSG("SetFOV", 1);
	gmsgShowMenu = REG_USER_MSG("ShowMenu", -1);
	gmsgShake = REG_USER_MSG("ScreenShake", sizeof(ScreenShake));
	gmsgFade = REG_USER_MSG("ScreenFade", sizeof(ScreenFade));
	gmsgAmmoX = REG_USER_MSG("AmmoX", 3);
	gmsgTeamNames = REG_USER_MSG("TeamNames", -1);

	gmsgParticle = REG_USER_MSG("Particle", -1);
	gmsgKillPart = REG_USER_MSG("KillPart", 2);
	gmsgKillDecals = REG_USER_MSG("KillDecals", 2);
	gmsgCustomDecal = REG_USER_MSG("CustomDecal", -1);
	gmsgStudioDecal = REG_USER_MSG("StudioDecal", -1);
	gmsgRainData = REG_USER_MSG("RainData", 16);
	gmsgMusicFade = REG_USER_MSG("MusicFade", 2);
	gmsgStatusIcon = REG_USER_MSG("StatusIcon", -1);
	gmsgSetupBones = REG_USER_MSG("SetupBones", -1);
	gmsgPostFxSettings = REG_USER_MSG("PostFxSettings", -1);
	gmsgTFRadar = REG_USER_MSG("TFRadar", -1);
	gmsgTFAccuracy = REG_USER_MSG("TFAccuracy", 12);
	gmsgTFTrigger = REG_USER_MSG("TFTrigger", 3);	// P12o: weapon id, firing mode, supported mask
}