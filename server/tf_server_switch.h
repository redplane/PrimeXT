/*
tf_server_switch.h - the server-made switch scope (Tactical Force P15ca.2)

A weapon switch the server makes on its own (the last grenade retired, a drop's auto-select, a pick-up into an empty hand, a loadout change) is never
predicted by the owner's client, and the client's desync corrector replays the server's animation only when its sequence index differs from the last one
played (throw 2 -> draw 2 plays nothing). While a scope is open for a player, CBaseWeaponContext::SendWeaponAnim sends the animation to that player even
when he predicts. A switch the client asked for never opens a scope, so it is never played twice.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

#include "player.h"

class CTfServerSwitchScope
{
public:
	CTfServerSwitchScope( CBasePlayer *pl, const char *why ) : m_pl( pl )
	{
		if( m_pl )
		{
			m_pl->m_iTfServerSwitch++;
			ALERT( at_aiconsole, "TFSWITCH open player=%d why=%s depth=%d\n", m_pl->entindex(), why ? why : "?", m_pl->m_iTfServerSwitch );
		}
	}
	~CTfServerSwitchScope()
	{
		if( m_pl && m_pl->m_iTfServerSwitch > 0 )
			m_pl->m_iTfServerSwitch--;
	}
	CTfServerSwitchScope( const CTfServerSwitchScope & ) = delete;
	CTfServerSwitchScope &operator=( const CTfServerSwitchScope & ) = delete;

private:
	CBasePlayer *m_pl;
};
