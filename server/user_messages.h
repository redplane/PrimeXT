#pragma once

extern int giPrecacheGrunt;
extern int gmsgShake;
extern int gmsgFade;
extern int gmsgSelAmmo;
extern int gmsgResetHUD;
extern int gmsgInitHUD;
extern int gmsgShowGameTitle;
extern int gmsgCurWeapon;
extern int gmsgWeapons;
extern int gmsgHealth;
extern int gmsgBattery;
extern int gmsgDamage;
extern int gmsgTrain;
extern int gmsgLogo;
extern int gmsgWeaponList;
extern int gmsgAmmoX;
extern int gmsgHudText;
extern int gmsgDeathMsg;
extern int gmsgScoreInfo;
extern int gmsgTeamInfo;
extern int gmsgTFRadar;
extern int gmsgTFAccuracy;
extern int gmsgTFTrigger;
extern int gmsgTeamScore;
extern int gmsgGameMode;
extern int gmsgTFMode;
extern int gmsgTFThunder;	// P15ck.7: one lightning strike, 2 bytes (a short seed, tf_weather_storm::EncodeStrike)
extern int gmsgTFWeather;	// P15ck.2: the weather plan, 10 bytes (tf_weather_rules::Encode)
extern int gmsgTFVip;	// P15ba.5
extern int gmsgTFFlash;
extern int gmsgTFBarTime;	// P15e: a progress bar (seconds, 0 = hide)
extern int gmsgTFBomb;	// P15e: the bomb state (no position)
extern int gmsgTFMapReset;	// P15j: the round restart cleaned the map
extern int gmsgTFMission;	// P15h: the mission-result image (0 clear, 1 success, 2 failed)
extern int gmsgTFSpec;	// P15ca.15: the spectator view: byte view (OBS_*), byte target, byte setting, byte target health
extern int gmsgTFMarks;	// P15ch.1: the player marks: byte n, then n x ( byte index, byte flags: team bits 0-1, alive bit 2 ), in place order
extern int gmsgTFTagPos;	// P15cg.2: the position of a hidden ghost teammate for his tag (Rebel clients only): byte n, then n x ( byte index, byte flags, short x, y, z )
extern int gmsgTFHostage;	// P15cm.5: the hostage counts and the hostage kill (see tf_hostage_server::SendCounts)
extern int gmsgTFZombie;	// P15ci.2: the zombie HUD state (see tf_zombie_server::SendState)
extern int gmsgTFHostHP;	// P15cu.1: the hostage health bar: byte n, then n x ( u16 entity index, byte health % ), to the leader's team only
extern int gmsgTFTags;	// P15ca.20: the overhead teammate names: byte n, then n x ( byte index, byte health %, byte armour % )
extern int gmsgTFKillcam;	// P15ca.14: the killcam replay stream (size -1)
extern int gmsgTFKillMark;	// P15ca.6: the kill mark image (byte tf_kill_mark::Mark)
extern int gmsgTFRound;	// P15f: the round phase, clock, number, winner and the team wins
extern int gmsgTFBombSnd;	// P15e: a bomb sound at a point, only for clients allowed by the team visibility rule
extern int gmsgMOTD;
extern int gmsgServerName;
extern int gmsgAmmoPickup;
extern int gmsgWeapPickup;
extern int gmsgItemPickup;
extern int gmsgHideWeapon;
extern int gmsgSetCurWeap;
extern int gmsgSayText;
extern int gmsgTextMsg;
extern int gmsgSetFOV;
extern int gmsgShowMenu;
extern int gmsgGeigerRange;
extern int gmsgTeamNames;

// g-cont. begin custom Xash messages
extern int gmsgParticle;
extern int gmsgKillPart;
extern int gmsgCustomDecal;
extern int gmsgStudioDecal;
extern int gmsgKillDecals;
extern int gmsgMusicFade;
extern int gmsgRainData;
extern int gmsgStatusIcon;
extern int gmsgSetupBones;
extern int gmsgPostFxSettings;
extern int gmsgTFLoadout;
extern int gmsgTFLoadProf;	// P15da.1
extern int gmsgTFLoadSet;	// P15da.1
extern int gmsgTFChat;	// P15co.1: a chat line or a server note (tf_chat::EncodeLine)
extern int gmsgTFChatRoster;	// P15co.1: the chat identity of the receiver (op 0)
extern int gmsgTFVote;	// P15ca.17: the end-of-match vote (tf_map_vote.h)

void LinkUserMessages();
