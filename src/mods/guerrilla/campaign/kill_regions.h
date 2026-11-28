// Guerrilla's kill regions (kill_regions.cpp): the bottoms of its pits and chasms, and its minefields,
// which kill the people who come into them.
#pragma once
#include "campaign.h"

namespace campaign::kill_regions {

void Init();                         // reads mods\guerrilla_campaign\kill_regions.txt
void Enter();                        // a world starts
void Frame(bool activityRunning);    // each frame of play (activityRunning: one of Guerrilla's activities is on)
// Whether a place is inside one of the enabled regions (Guerrilla's courier: its case lost there, check_for_end RM
// 0x7B74A0's TRIGGER_REGION_TYPE_KILL_HUMAN test).
bool InsideEnabled(const Vector& at);

}  // namespace campaign::kill_regions
