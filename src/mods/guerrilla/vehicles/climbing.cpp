// Climbing over a shut door, as Guerrilla's people climb up the back of its EDF APC to the turret. A part of
// guerrilla_vehicles.
//
// Guerrilla's APC is got into at the back: its rear door (Hatch_Back) opens onto the seats inside, and a person
// going to the turret climbs up over the back of the shut door instead (EDF_APC-A_1's transition WP_PsLRearSt ->
// WP_PsTrrtHtch and EDF_APC_noturret's WP_PsTrrtStrt -> WP_PsTrrtHtch: one step, "Transition Closed Door", the climb
// vehicle enter pass 1, with the door Hatch_Back). The climb goes over the door shut, so Guerrilla shuts it first
// (vi_door_close_for_climb, RM 0xBA17D0): the door's record among the vehicle's doors (the interaction's six,
// vi_door: when, the door part, its state, the waypoint) is made to say "closed climbing" (1), its time 2 s on; a
// door recorded otherwise (open) is shut first (vi_door_close_action, here 0x657AD0); and the person notes the
// record (its door_idx). While a record says "closed climbing" the door's open action won't open it (whoever asks
// waits 0.4 s and asks again), and the interaction's frame forgets the record once its time is up and nobody
// stands at its waypoint, 4 s on at most (vehicle_interaction_process): Armageddon kept both as Guerrilla had them
// (0x654AA0, 0x657500). Guerrilla shuts the door from two places, both only for an APC (vehicle_is_apc, RM
// 0xB99190: the vehicle's variant family that of the first vehicle whose display name has "APC" in it) and a
// transition with a step "Transition Closed Door" (vehicle_interaction_actions 7):
//   - a transition's start (set_shared_open_door, RM 0xBA2B00): after the checks that let a person go on at once
//     and before the door's own (its opening, the Open Door step, a door-start trigger on the transition's
//     animation), the climb shuts the door, 0.1 s: the person climbs (VI_STATE_SHARED_TRANSITION, 4) once the
//     record says "closed climbing", else waits (VI_STATE_SHARED_WAIT_WAYPOINT_CLEAR, 2) and comes back to it;
//   - the paths' registration (vi_register_paths, RM 0xBA2390): each node an entering person's path reserves
//     past the one it is going to, whose way in is such a climb, shuts the door ahead of him, 0.33 s.
// Armageddon (no APCs) dropped the function and both calls. Its transition start (0x654590) knows only an Open Door
// step or a door-start trigger for a shut door, found neither on the climb, and reported it every frame ("Vehicle
// interaction anim missing open 'Hatch_Back' anim or trigger from 'WP_PsLRearSt' to 'WP_PsTrrtHtch' on the
// 'EDF_APC-A_1'") while it opened the door under the climber. The climb itself Armageddon plays as Guerrilla does
// (a transition's "Transition Closed Door" step first, then "Transition", then "Skip to Next Node", 0x654DB0).
//
// The mod puts both calls back: it wraps the transition start (0x654590), and the node registration (0x64E830)
// where the paths' registration (0x6523A0) reserves an entering person's next nodes (the call at 0x6529AF; its
// others reserve the nodes a person stands on or is going to, and an exiting person's, which Guerrilla doesn't
// check). Armageddon keeps no vehicle families (vehicles.xtbl's vehicle_family isn't read), so the APC test is the
// step itself: in Guerrilla's tables only the APC family's two interactions have a "Transition Closed Door" step,
// and Armageddon's have none.
#define RFA_MOD_NAME "guerrilla_vehicles"
#include "rfa_mod.h"
#include <intrin.h>
#include <cstring>

#pragma intrinsic(_ReturnAddress)

namespace gv {

namespace {

// ---- The game

// A transition's start (cdecl: the interaction, the person's number); Guerrilla's set_shared_open_door.
constexpr DWORD kTransitionStart = 0x654590;
const BYTE kTransitionStartPrologue[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x48};  // push ebp / mov ebp,esp / sub esp,48h
using TransitionStartFn = void(__cdecl*)(BYTE* interaction, int person);
TransitionStartFn g_transitionStart;

// A node's registration (cdecl: the interaction, the person's number, the node, the nodes' owners, the interaction's
// info, whether to make the person its owner); Guerrilla's vi_register_node. The paths' registration (0x6523A0) calls
// it at 0x6529AF for an entering person's next nodes, returning to 0x6529B4.
constexpr DWORD kRegisterNode = 0x64E830;
const BYTE kRegisterNodePrologue[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10};  // push ebp / mov ebp,esp / sub esp,10h
constexpr DWORD kAfterEnteringReservation = 0x6529B4;
using RegisterNodeFn = void(__cdecl*)(BYTE* interaction, int person, int node, void* owners, BYTE* info, int makeOwner);
RegisterNodeFn g_registerNode;

// The person's animation state (cdecl: the interaction, the person's number, the state; vi_set_anim_state).
auto const SetAnimState = reinterpret_cast<void(__cdecl*)(BYTE* interaction, int person, int state)>(0x654160);
constexpr int kStateWait = 2, kStateOpenDoor = 3, kStateTransition = 4;  // VI_STATE_SHARED_WAIT_WAYPOINT_CLEAR, _OPEN_DOOR, _TRANSITION
// Shutting a door the interaction has a record of (cdecl: the interaction, the record, seconds); vi_door_close_action.
auto const CloseDoor = reinterpret_cast<void(__cdecl*)(BYTE* interaction, int record, float seconds)>(0x657AD0);
// The transition between two waypoints (thiscall: the interaction's info; its number out, from, to), null for none;
// and whether a person goes on between them without one (thiscall: the info; from, to), the start's second check.
auto const GetTransition = reinterpret_cast<BYTE*(__fastcall*)(BYTE* info, void* unused, signed char* number, int from, int to)>(0x660D90);
auto const GoesOnAtOnce = reinterpret_cast<bool(__fastcall*)(BYTE* info, void* unused, int from, int to)>(0x660790);
// A timestamp set so many milliseconds on (thiscall: the timestamp; ms).
auto const SetTimestamp = reinterpret_cast<void(__fastcall*)(BYTE* timestamp, void* unused, int ms)>(0xC8B030);
// A vehicle part's kind (thiscall: the part), against the door's (VCT_DOOR, a word the game fills at start-up); its
// flags (thiscall: the part), 4 a hinged door.
auto const PartKind = reinterpret_cast<DWORD(__fastcall*)(BYTE* part, void* unused)>(0x6113B0);
auto const PartFlags = reinterpret_cast<DWORD(__fastcall*)(BYTE* part, void* unused)>(0x76A5F0);
constexpr DWORD kDoorKind = 0x142AC64;
constexpr DWORD kHinged = 4;

// The interaction (vi_instance): +0 its vehicle, +4 its door records, +0xAC its people (0x130 bytes each), +0xA3C
// flags (bit 1 process_state_again). The vehicle: +0x3DA8 → +0x3C the interaction's info (vehicle_interaction_info:
// +0 its name, +0x10 its waypoints, 0x24 bytes each: +0 the name, +0x20 flags, the low four its kind); +0x1C4 its
// parts (+8 + 0xB8 each, how many at +4; ready while +0x3BDC is 1). A person: +4 what it's doing (2 entering), +0x1C
// its path (6 nodes, -1 past the end), +0x30 its transition's number, +0x31 where on its path it is, +0x3B its first
// door's record (Guerrilla's door_idx), +0x40 its animation state, +0x45 the node it is going to, +0x12D bit 4 (the
// start's first check). A transition: +0 from, +1 to, +8 its doors' parts (a byte each, 8 apart), +0x1C how many
// doors, +0x28 how many steps, +0x2C its steps (12 bytes each: +0 the action). A door record (16 bytes): +0 when,
// +4 the door part (-1 none), +8 its state.
constexpr DWORD kVehicle = 0, kDoorRecords = 4, kPeople = 0xAC, kInteractionFlags = 0xA3C;
constexpr BYTE kProcessStateAgain = 2;
constexpr DWORD kInteractionInfo = 0x3DA8, kInfo = 0x3C, kWaypoints = 0x10, kWaypointSize = 0x24, kWaypointFlags = 0x20;
constexpr DWORD kParts = 0x1C4, kPartsReady = 0x3BDC, kPartSize = 0xB8;
constexpr DWORD kPersonSize = 0x130, kDoing = 4, kPath = 0x1C, kTransitionNumber = 0x30, kAtOnPath = 0x31, kFirstDoorRecord = 0x3B,
                kAnimState = 0x40, kGoingTo = 0x45, kPersonFlags = 0x12D;
constexpr int kEntering = 2, kPathNodes = 6;
constexpr DWORD kDoorParts = 8, kDoorCount = 0x1C, kStepCount = 0x28, kSteps = 0x2C, kStepSize = 12;
constexpr int kTransitionClosedDoor = 7;
constexpr int kRecords = 6, kRecordSize = 16, kClosedClimbing = 1;

// Guerrilla's times: the door shut in 0.1 s at the climb's start, 0.33 s ahead of an entering person; the record
// "closed climbing" 2 s on.
constexpr float kShutAtStart = 0.1f, kShutAhead = 0.33f;
constexpr int kClimbingMs = 2000;

BYTE* Person(BYTE* interaction, int person) { return *reinterpret_cast<BYTE**>(interaction + kPeople) + person * kPersonSize; }

int PathNode(const BYTE* person, int i) {
    if (i < 0 || i >= kPathNodes) return -1;
    return static_cast<signed char>((*reinterpret_cast<BYTE* const*>(person + kPath))[i]);
}

BYTE* Info(BYTE* vehicle) {
    BYTE* interaction = *reinterpret_cast<BYTE**>(vehicle + kInteractionInfo);
    return interaction ? *reinterpret_cast<BYTE**>(interaction + kInfo) : nullptr;
}

const BYTE* Waypoint(BYTE* info, int i) { return *reinterpret_cast<BYTE* const*>(info + kWaypoints) + i * kWaypointSize; }
const char* WaypointName(BYTE* info, int i) {
    const char* name = i >= 0 ? *reinterpret_cast<const char* const*>(Waypoint(info, i)) : nullptr;
    return name ? name : "?";
}

BYTE* Part(BYTE* vehicle, int i) {
    if (i < 0 || vehicle[kParts + kPartsReady] != 1 || i >= *reinterpret_cast<const int*>(vehicle + kParts + 4)) return nullptr;
    return vehicle + kParts + 8 + i * kPartSize;
}

BYTE* DoorRecord(BYTE* interaction, int i) { return *reinterpret_cast<BYTE**>(interaction + kDoorRecords) + i * kRecordSize; }
int& RecordPart(BYTE* record) { return *reinterpret_cast<int*>(record + 4); }
int& RecordState(BYTE* record) { return *reinterpret_cast<int*>(record + 8); }

int FirstDoorPart(const BYTE* transition) { return static_cast<signed char>(transition[kDoorParts]); }

bool HasClimbStep(const BYTE* transition) {
    const int steps = static_cast<signed char>(transition[kStepCount]);
    const BYTE* step = *reinterpret_cast<const BYTE* const*>(transition + kSteps);
    for (int i = 0; i < steps && step; ++i)
        if (*reinterpret_cast<const int*>(step + i * kStepSize) == kTransitionClosedDoor) return true;
    return false;
}

// ---- Guerrilla's vi_door_close_for_climb (RM 0xBA17D0)

// The transition's door made "closed climbing" for the person: true if its record said so already (its time set
// 2 s on again), else false once it says so (the door shut first if it was recorded open), or true if the
// vehicle's six records are all taken.
bool ShutForClimb(BYTE* interaction, BYTE* person, const BYTE* transition, float seconds) {
    const int part = FirstDoorPart(transition);
    int record = 0;
    while (record < kRecords && RecordPart(DoorRecord(interaction, record)) != part) ++record;
    if (record < kRecords) {
        BYTE* found = DoorRecord(interaction, record);
        if (RecordState(found) == kClosedClimbing) {
            SetTimestamp(found, nullptr, kClimbingMs);
            return true;
        }
        CloseDoor(interaction, record, seconds);
    } else {
        record = 0;
        while (record < kRecords && RecordPart(DoorRecord(interaction, record)) != -1) ++record;
        if (record == kRecords) return true;
    }
    BYTE* made = DoorRecord(interaction, record);
    RecordPart(made) = part;
    RecordState(made) = kClosedClimbing;
    SetTimestamp(made, nullptr, kClimbingMs);
    person[kFirstDoorRecord] = static_cast<BYTE>(record);
    return false;
}

// ---- A transition's start (set_shared_open_door's APC climb)

void __cdecl TransitionStart(BYTE* interaction, int number) {
    BYTE* vehicle = *reinterpret_cast<BYTE**>(interaction + kVehicle);
    BYTE* info = vehicle ? Info(vehicle) : nullptr;
    if (!info) return g_transitionStart(interaction, number);
    BYTE* person = Person(interaction, number);
    const int at = static_cast<signed char>(person[kAtOnPath]);
    const int from = PathNode(person, at), to = PathNode(person, at + 1);
    if (from < 0 || to < 0) return g_transitionStart(interaction, number);
    // The checks before Guerrilla's climb, that let the person go on at once: the game's own, as they are.
    if (((person[kPersonFlags] >> 4) & 1) && (Waypoint(info, to)[kWaypointFlags] & 0x0F) == 2) return g_transitionStart(interaction, number);
    if (GoesOnAtOnce(info, nullptr, from, to)) return g_transitionStart(interaction, number);
    BYTE* transition = GetTransition(info, nullptr, reinterpret_cast<signed char*>(person + kTransitionNumber), from, to);
    if (!transition || *reinterpret_cast<const int*>(transition + kDoorCount) == 0 || !HasClimbStep(transition))
        return g_transitionStart(interaction, number);
    BYTE* door = Part(vehicle, FirstDoorPart(transition));
    if (!door || PartKind(door, nullptr) != *reinterpret_cast<const DWORD*>(kDoorKind) || !(PartFlags(door, nullptr) & kHinged))
        return g_transitionStart(interaction, number);
    *reinterpret_cast<int*>(person + kAnimState) = kStateOpenDoor;
    if (ShutForClimb(interaction, person, transition, kShutAtStart)) {
        RFA_LOG_DETAIL_FIRST(20, "Doors: %s, person %d climbs over the shut door (part %d) from %s to %s, as Guerrilla's",
                             *reinterpret_cast<const char* const*>(info), number, FirstDoorPart(transition), WaypointName(info, from),
                             WaypointName(info, to));
        SetAnimState(interaction, number, kStateTransition);
    } else {
        interaction[kInteractionFlags] &= static_cast<BYTE>(~kProcessStateAgain);
        SetAnimState(interaction, number, kStateWait);
    }
}

// ---- The paths' registration (vi_register_paths' APC climb)

void __cdecl RegisterNode(BYTE* interaction, int number, int node, void* owners, BYTE* info, int makeOwner) {
    const DWORD from = reinterpret_cast<DWORD>(_ReturnAddress());
    g_registerNode(interaction, number, node, owners, info, makeOwner);
    if (from != kAfterEnteringReservation || !info || node < 0) return;
    BYTE* person = Person(interaction, number);
    if (*reinterpret_cast<const int*>(person + kDoing) != kEntering) return;
    int on = kPathNodes - 1;
    while (on >= 0 && PathNode(person, on) != node) --on;
    const int before = on > 0 ? PathNode(person, on - 1) : -1;
    if (before < 0) return;
    signed char unused = -1;
    const BYTE* transition = GetTransition(info, nullptr, &unused, before, node);
    if (!transition || !HasClimbStep(transition) || FirstDoorPart(transition) < 0) return;
    ShutForClimb(interaction, person, transition, kShutAhead);
}

bool PrologueIs(DWORD address, const BYTE* expected, size_t size) { return memcmp(reinterpret_cast<const void*>(address), expected, size) == 0; }

}  // namespace

void StartClimbing() {
    if (!PrologueIs(kTransitionStart, kTransitionStartPrologue, sizeof(kTransitionStartPrologue)) ||
        !PrologueIs(kRegisterNode, kRegisterNodePrologue, sizeof(kRegisterNodePrologue))) {
        rfa::Log("Doors: the game's transition start (0x%08lX) or node registration (0x%08lX) isn't as expected; the APC's climb to "
                 "its turret opens the rear door", kTransitionStart, kRegisterNode);
        return;
    }
    g_transitionStart = reinterpret_cast<TransitionStartFn>(rfa::HookFunction(kTransitionStart, sizeof(kTransitionStartPrologue),
                                                                                reinterpret_cast<void*>(&TransitionStart)));
    if (!g_transitionStart) {
        rfa::Log("Doors: could not wrap the transition start; the APC's climb to its turret opens the rear door");
        return;
    }
    g_registerNode = reinterpret_cast<RegisterNodeFn>(rfa::HookFunction(kRegisterNode, sizeof(kRegisterNodePrologue), reinterpret_cast<void*>(&RegisterNode)));
    if (!g_registerNode) rfa::Log("Doors: could not wrap the node registration; the APC's rear door shuts only when the climb starts");
    rfa::LogDetail("Doors: a climb over a shut door (\"Transition Closed Door\", the APC's way to its turret) shuts the door first, as Guerrilla's");
}

}  // namespace gv
