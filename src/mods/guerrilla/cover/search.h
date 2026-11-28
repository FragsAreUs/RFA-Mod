// Guerrilla's cover search (search.cpp): the nearest good cover node for a person against a threat, over the people's
// walking mesh. [RM]
#pragma once
#include "nodes.h"

namespace cover {

// cover_search_parameters (RM, 148 bytes; its two constructors 0x678EE0 object target, 0x679120 point targets).
struct SearchParameters {
    BYTE* npc = nullptr;
    BYTE* target = nullptr;            // the threat (a human or other object), or null with points
    V3 points[5];                      // up to 5 places to take cover from, when there is no target object
    int pointCount = 0;
    int ignoreNode = -1;               // usually the asker's own node (never returned)
    bool allowDefensive = false;       // accept defense-only nodes
    bool findCloser = false;           // only nodes no farther from the threat than the asker
    BYTE* defendObject = nullptr;      // DEFEND / ROADBLOCK orders' target (step 3 of the evaluation)
    float distance = 20.0f;            // the use's Ai_cover_dist_*
};

// The tweaks' distances (tweak_table.xtbl, AI:Cover).
constexpr float kCoverDistCombat = 20.0f, kCoverDistDodgeReload = 15.0f, kCoverDistAcquireVisual = 20.0f, kCoverDistHoldPosition = 12.5f,
                kCoverDistMelee = 15.0f, kCoverDistMeleeNoNpcDamage = 20.0f, kCoverDistCombatSupport = 17.5f;

// cover_selection_do_search (RM 0x6BC8A0): the node found, or −1 (none, or the frame's 3 searches already made).
int FindCover(const SearchParameters& parameters);
// Searches this frame (the limiter: 3 a frame).
bool SearchAllowedNow();

}  // namespace cover
