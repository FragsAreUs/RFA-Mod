// Guerrilla's cover nodes in our worlds (nodes.cpp): read from mods\guerrilla_world\cover_nodes.txt (the world build,
// GuerrillaCover.cs), kept in the part's own memory (Guerrilla kept them as objects in a pool of 5,120; Armageddon has
// no such class), with Guerrilla's rules for using them. [RM]
#pragma once
#include "game.h"
#include <vector>

namespace cover {

// Guerrilla's cover_node_disabled_reason.
enum class Disabled : BYTE { None, Temporary, Unreachable, Hits, Deaths, NoStances, NoStepouts, Destruction };
// cover_node_stances and cover_node_firing_positions.
enum Stance : int { kNoStance = -1, kStandRight = 0, kStandLeft = 1, kCrouchRight = 2, kCrouchLeft = 3 };
enum Firing : int { kNoFiring = -1, kLeanOut = 0, kPopUp = 1 };
// check_cover_type's answers.
enum class CoverType { None, DefensiveOnly, Offensive };

constexpr BYTE kCrouch = 1, kFireLeft = 2, kFireRight = 4, kFirePopup = 8;

struct Node {
    // From the world build.
    DWORD handle = kNone;  // Guerrilla's
    DWORD parent = kNone;  // its building or other mover as placed, or none
    V3 at;                 // moved 0.17 m along its forward, as Guerrilla's loader
    M3 axes;               // make_ry(−heading): forward towards the threat's side, through the cover
    BYTE defLeft = 90, defRight = 90, offLeft = 90, offRight = 90;  // degrees
    BYTE flags = 0;
    // Guerrilla's run-time state.
    bool permanent = false;      // disabled for good
    int disabledUntil = 0;       // game ms
    Disabled reason = Disabled::None;
    BYTE deaths = 0, hits = 0;
    int deathWindowEnd = 0;      // death_count_timer (5 minutes from the last death)
    DWORD reservedBy = kNone;    // the human holding it (human_combat_cover_reserve_node)
    // Where it joins the people's walking mesh (locate_node), worked out while its zone's mesh is in.
    unsigned meshEpoch = 0;      // the loaded meshes it was worked out for (0: not yet)
    BYTE* cell = nullptr;        // the cell under it, or null
    BYTE* navpoint = nullptr;    // on_mover: reached through its building's navpoint instead
    bool dynamic = false;        // made at run time (a parked vehicle's: vehicle_cover.cpp)
    bool used = true;            // false: a free slot (dynamic nodes taken away)
};

// Reads the list (once), and starts each level's state afresh.
void StartNodes();
// Each frame in our worlds: the levels' changes, the dead who held nodes (their deaths count), the destroyed buildings.
void NodesFrame();
// The loaded meshes' fingerprint (changes when a zone's mesh streams in or out), worked out at most once a game frame.
unsigned MeshEpoch();

std::vector<Node>& Nodes();
Node* NodeAt(int index);
// The nodes within `radius` of a place (their indices), at most `most`.
int NodesNear(V3 place, float radius, int* out, int most);

// is_disabled / disable / reenable (cover_node: RM 0x5DBA80, 0xA16D20, 0xA16DB0); ms −1 = for good.
bool Enabled(const Node& node);
void Disable(Node& node, Disabled reason, int ms);
// Whether the node's zone is in (its building placed and standing, or its ground loaded).
bool Streamed(Node& node);
// The loaded navpoints within `radius` of a place (the list is reused by the next call), and those on a cell.
const std::vector<BYTE*>& NavpointsNear(V3 place, float radius);
const std::vector<BYTE*>* NavpointsOnCell(const BYTE* cell);
// locate_node (RM 0xA3A4F0) for the meshes in now; false when it joins neither a cell nor a navpoint.
bool Locate(Node& node);
// Its firing flags: none = defense only (is_defense_only, RM 0x5DBA00).
inline bool DefenseOnly(const Node& node) { return (node.flags & (kFireLeft | kFireRight | kFirePopup)) == 0; }

// human_combat_cover_reserve_node / abandon (RM 0xA9D190, 0xA9D060): one human, one node.
void Reserve(BYTE* human, int node);
void Abandon(BYTE* human);
int ReservedNode(DWORD human);
// is_occupied (RM 0xA62540): someone else holds it or stands within 1 m of it (or nearer it than the asker).
bool Occupied(const Node& node, BYTE* asker);

// check_cover_type (RM 0xA8FB10 / 0xAB3D60) against a point; `threat` (or null) the human at it.
CoverType CheckCoverType(int node, BYTE* asker, V3 threatAt, bool checkOccupied, bool checkLineOfFire, bool checkRange, BYTE* threat);
// The object form: a human threat is taken where it will shoot from (its own cover's firing point, or 1.6 m up).
CoverType CheckCoverTypeAgainst(int node, BYTE* asker, BYTE* threat, bool checkOccupied, bool checkLineOfFire, bool checkRange);
// The point a human will shoot from (the object form's threat point).
V3 ShootingPointOf(BYTE* human, V3 toward);
// The defensive arc alone (will_provide_defensive_cover, RM 0xA8FE00).
bool ShieldsFrom(const Node& node, V3 threatAt);

// cover_pick_stance (RM 0x5E3870), cover_pick_firing_position (RM 0x5E3770), cover_get_new_stance (RM 0x5E3600).
Stance PickStance(const Node& node, V3 threatAt);
Firing PickFiring(Stance stance, const Node& node, V3 threatAt);
Stance NewStance(const Node& node, Stance now, Firing firingNow, V3 threatAt);
// The firing point (get_approximate_firing_position, RM 0xA16820): popup 1.32 m up; lean 1.2 m (standing) or 0.9 m
// (crouching) up and 0.7 m to the side.
V3 FiringPoint(const Node& node, Stance stance, Firing firing);
inline bool Crouching(Stance s) { return s == kCrouchRight || s == kCrouchLeft; }
inline bool RightSide(Stance s) { return s == kStandRight || s == kCrouchRight; }

// The NPC's weapon's ranges (min engagement and most, m), or Guerrilla's 10 and 50 without a gun.
void WeaponRanges(BYTE* human, float* least, float* most);

// cover_node::increment_death_count (RM 0xA16DD0) and the hits a node takes while its holder is stepped in (RM 0xA16E90):
// true at the 5th hit (the node is off for 10 s; the holder replans).
void CountDeath(Node& node);
bool CountHit(Node& node);

// The destroyed piece's box (cover_dyn_process_destruction_event RM 0xA62640): nodes in it are off for good.
void DestructionAt(V3 boxMin, V3 boxMax, const M3& axes, V3 at);

// For the console's rfg_show_cover: how many nodes, how many in use, off, and near the player.
void DescribeNodes(char* text, size_t size);

}  // namespace cover
