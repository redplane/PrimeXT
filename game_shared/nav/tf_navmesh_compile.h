/*
tf_navmesh_compile.h - Tactical Force P15cb.1: navigation mesh -> waypoint graph compiler (engine-free)
Original Tactical Force code.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
#pragma once
#include "tf_navmesh_types.h"
#include "tf_nav_graph.h"
#include "tf_nav_follow.h"

namespace tf_navmesh_compile
{
// spotNodes (P15cb.3): each cover or sniper spot of the mesh becomes its own leaf node at the spot, flagged camp / sniper, linked both ways to its area's node
// (the area node is not flagged); false (the default): the flags go on the area's node, as before.
struct CompileParams { int maxNodes = tf_nav::kMaxNodes; float minRadius = 16.0f, maxRadius = 96.0f; bool spotNodes = false; };

struct CompileReport
{
	int nodes = 0, links = 0, portals = 0, anchors = 0, anchorsSkipped = 0, portalsSkipped = 0, nodesSkipped = 0, wanted = 0, droppedLinks = 0, coarsened = 0, ladderNodes = 0;
	int goalNodes = 0, rescueNodes = 0, campNodes = 0, sniperNodes = 0, spotNodes = 0, spotNodesSkipped = 0;
	std::vector<int> areaOfNode;		// per node: the surviving area index; -1 for portal, ladder, take-off and spot nodes
	std::vector<int> nodeOfArea;		// per original area: the node that stands for it (its merge target's node)
};

// probe may be null (pure tests): no portal insertion. The probe is asked about node floor points (feet), like tf_nav::IReachProbe elsewhere. Returns false (graph cleared) for an empty mesh.
// A jump (and a drop the reach probe says is not a straight walk) whose connection carries its crossing points gets a take-off node on the lower floor
// next to the edge: area node -> take-off node (walk) -> target area node (jump / drop), so an agent leaves from the real edge and not from far away.
// A Connection of kind Ladder adds nothing: ladders come from Mesh::ladders (bottom / top floors; node origin = floor + kStandOffset).
bool Compile( const tf_navmesh::Mesh &m, const CompileParams &p, const tf_nav::IReachProbe *probe, tf_nav::Graph &out, CompileReport &rep );
}
