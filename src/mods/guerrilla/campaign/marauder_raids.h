// Guerrilla's Marauder night raids (marauder_raids.cpp): a Marauder squad driving one of the world's marauder_raid
// patrols at night, now and then; not an activity.
#pragma once
#include "campaign.h"

namespace campaign::marauder_raids {

void Init();       // the routes (marauder_raids.txt) and the chance (tweak_table.xtbl)
void LevelInit();  // a world starts: no raid
void Frame();      // each frame of play (marauder_raid_do_frame RM 0x7B49D0)

}  // namespace campaign::marauder_raids
