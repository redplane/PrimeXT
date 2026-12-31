/*
tf_hostage_control.h - Tactical Force P15cq.3, P15cv.2: who controls a hostage (H57, H125)
One control state per hostage and one transition table; pure, compiled into the client, server and menu DLL (no engine calls), so the client self-test checks every pair.
Held: it stands at its hold spot (its round-start spot). Led by Special Force: a Special Force player leads it (exactly "being rescued", H57). Lost: its Special Force leader died or left;
it waits for Special Force. Escaping alone: it runs to a rescue zone (P15cq.6). Rescued and Dead end the round for it. P15cv.2 (H125): the Rebels have no control, so Going home and Led by a Rebel are gone.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once

namespace tf_hostage_control
{
enum class Control : unsigned char { Held = 0, LedBySf, Lost, EscapingAlone, Rescued, Dead, Count };
enum class Event : unsigned char { RoundStart = 0, SfFollow, LeaderDied, LeaderLeft, StoppedBySf, ZoneRunStart, ZoneRunEnd, Rescued, Killed, RunAhead, Count };

// leader: the player entity index (0 = none); beforeRun: the state a zone run returns to (D3.3)
// runAheadLeader (P15cx.1, H146): the leader a Led by Special Force hostage left when it ran ahead to a zone it saw (0 = none)
struct ControlState { Control now = Control::Held; Control beforeRun = Control::Held; int leader = 0; float since = 0.0f; int runAheadLeader = 0; };

Control Transition( Control from, Event e );		// the whole table; a pair that is not listed keeps `from`
void Apply( ControlState &s, Event e, int leader, float now );	// Transition + the leader (kept only by LedBySf) + the run memory + `since`; a changed state only moves `since`
bool BeingRescued( Control c );				// H57: LedBySf only
bool RescuableInZone( Control c );			// LedBySf or EscapingAlone
const char *ControlName( Control c );			// "held" "led-sf" "lost" "escaping" "rescued" "dead"; "" out of range
const char *EventName( Event e );			// "round-start" "sf-follow" "leader-died" "leader-left" "stopped-sf" "zone-run-start" "zone-run-end" "rescued" "killed" "run-ahead"; "" out of range
}
