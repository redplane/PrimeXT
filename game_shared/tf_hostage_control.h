/*
tf_hostage_control.h - Tactical Force P15cq.3: who controls a hostage (H57, H75 to H77)
One control state per hostage and one transition table; pure, compiled into the client, server and menu DLL (no engine calls), so the client self-test checks every pair.
Held: it stands at its hold spot (its round-start spot). Going home: it walks back to the hold spot alone. Led by a Rebel / Led by Special Force: a player leads it (the Special Force
state is exactly "being rescued", H57). Lost: its Special Force leader died or left. Escaping alone: it runs to a rescue zone it saw (P15cq.6). Rescued and Dead end the round for it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hostage_control
{
enum class Control : unsigned char { Held = 0, GoingHome, LedByRebel, LedBySf, Lost, EscapingAlone, Rescued, Dead, Count };
enum class Event : unsigned char { RoundStart = 0, SfFollow, RebelFollow, LeaderDied, LeaderLeft, SentHome, ArrivedHome, StoppedByRebel,
	StoppedBySf, ZoneRunStart, ZoneRunEnd, Rescued, Killed, Count };
enum class RadarTeam : unsigned char { Nobody = 0, Rebels, SpecialForce };

constexpr float kHomeRadius = 3.0f * 39.37f;	// H77: within 3 m of its hold spot a Rebel-led or going-home hostage is Held again

// leader: the player entity index (0 = none); beforeRun: the state a zone run returns to (D3.3)
struct ControlState { Control now = Control::Held; Control beforeRun = Control::Held; int leader = 0; float since = 0.0f; };

Control Transition( Control from, Event e );		// the whole table; a pair that is not listed keeps `from`
void Apply( ControlState &s, Event e, int leader, float now );	// Transition + the leader (kept only by LedByRebel / LedBySf) + the run memory + `since`; a changed state only moves `since`
bool BeingRescued( Control c );				// H57: LedBySf only
RadarTeam RadarTeamFor( Control c );			// H75: Held, GoingHome, LedByRebel -> Rebels; LedBySf -> SpecialForce; else Nobody
bool RescuableInZone( Control c );			// LedBySf or EscapingAlone
bool CountsAsHeld( Control c );				// Held, GoingHome, LedByRebel
const char *ControlName( Control c );			// "held" "going-home" "led-rebel" "led-sf" "lost" "escaping" "rescued" "dead"; "" out of range
const char *EventName( Event e );			// "round-start" "sf-follow" "rebel-follow" "leader-died" "leader-left" "sent-home" "arrived-home" "stopped-rebel" "stopped-sf" "zone-run-start" "zone-run-end" "rescued" "killed"; "" out of range
}
