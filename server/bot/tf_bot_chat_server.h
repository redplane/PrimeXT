/*
tf_bot_chat_server.h - Tactical Force P15co.5: the server side of the bot chat (multiplayer only; bots exist only there)
The bots react and joke to Everyone now and then (a kill, being killed, a round won / lost, "gg", a greeting, a joke while waiting, a weather remark; a zombie-side bot only short taunts),
from the lines of data/bots/chat.json, rationed by tf_bot_chat (1 in 4, at most 2 a minute for the whole server, never in the first 5 s after a spawn) and under the host setting
tf_bot_chat (on / plans / off). The line goes out through tf_chat_server::BotSay (the BOT tag). Log lines: TFBOTCHAT setting / file / line / skip. Pure rules: game_shared/bot/tf_bot_chat.h.

Timing and event model after SyPB (CCNHsK-Dev), chatlib.cpp / basecode.cpp / control.cpp @4c364fb; SyPB is GPL-3.0: see licenses/NOTICE.txt.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "bot/tf_bot_chat.h"

class CBasePlayer;

namespace tf_bot_chat_server
{
void RegisterCvars( void );	// GameDLLInit: tf_bot_chat (the test build adds tf_dev_bot_chat and tf_dev_bot_chat_chance)
void LevelStart( void );	// every level start: loads data/bots/chat.json, forgets every bot and its queue
void Frame( void );		// StartFrame: spawn tracking, the scheduled greeting / weather / taunt, the Waiting checks, the typing queue
void OnKilled( CBasePlayer *victim, CBasePlayer *killerOrNull );	// PlayerKilled: Kill / LuckyKill for a bot killer, Killed for a bot victim (a suicide and the world say nothing)
void OnInfected( CBasePlayer *attacker, CBasePlayer *victim );	// a zombie infected a human: a zombie-bot taunt
void OnRoundResult( int winnerTeam );	// a round was won by this team (tf_teams::Team as int): every bot is offered RoundWon / RoundLost
void OnMatchEnd( void );		// the intermission starts: every bot is offered "gg"
void OnBotGone( int slot );	// the bot of this slot left: its queue and state dropped
tf_bot_chat::Setting CurrentSetting( void );	// the host setting, read now
// P15co.6: a plan line: true when it was queued (the same rationing is not applied to plan lines; they have their own gates in the plan code); false when the setting, the file or the group does not allow it
bool CanSay( tf_bot_chat::Event e );		// the setting allows this event and its group has lines
}
