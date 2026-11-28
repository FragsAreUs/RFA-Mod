// Guerrilla's roadblocks (roadblocks.cpp): a block of barricades, turrets, guard nodes and squads across a road,
// spawned by an activity (house arrest's first freeing, a script's spawn_roadblock), released as the player passes,
// cleaned up after; and the scripts' break_or_rejoin_road.
#pragma once
#include "campaign.h"
#include <string>

namespace campaign::roadblocks {

void Init();       // the tables (roadblock_types.xtbl, roadblock_formation.xtbl) and road_regions.txt
void LevelInit();  // a world starts: none up
void Frame();      // each frame of play (roadblock_do_frame RM 0xA93130)

// A roadblock node (Guerrilla's object_roadblock_node, of an activity's layer: house_arrest.txt): its handle, its
// roadblock_types.xtbl row, use_object_orient, its op (x y z, then right, up, forward).
void AddNode(unsigned node, const std::string& type, bool ownOrient, const float* op);
// roadblock_spawn (RM 0xABA9A0): the node's block made now (true; also when it's up already), false for no such node or
// no road near it.
bool Spawn(unsigned node);
// cleanup_roadblock (RM 0xA6AAB0): its barricades, turrets, guard post and squads taken away, the road unblocked.
void Cleanup(unsigned node);
// roadblock_destroy_all (RM 0xA6B370) and its created objects: every block up taken away (riding shotgun's end).
void CleanupAll();
// What a script's objective highlight of a handle highlights: for a roadblock node that's up, its block's centre
// barricade (the node is an object in Guerrilla's world, at the block, but not in ours); else the handle itself.
unsigned HighlightObject(unsigned handle);
// break_or_rejoin_road (RM 0xB2C5D0): the road nearest a trigger region (road_regions.txt) broken (true) or rejoined.
// False when the region isn't known.
bool BreakOrRejoinRoad(unsigned region, bool breakIt);

}  // namespace campaign::roadblocks
