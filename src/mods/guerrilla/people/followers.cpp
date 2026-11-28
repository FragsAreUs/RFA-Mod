// Followers: Guerrilla's escort squad (player +0x24C8, escort_squad_add RM 0xA84EE0: at most 4), for the campaign's
// freed house arrest hostages and, later, the missions' people (step 9c, 2026-11-27; the user: a general follower
// system, followers walk to the vehicle and climb in). [RM, A]
//
// Guerrilla's escort squad followed the player with its squad AI (follow_leader_goal / follow_leader_action RM 0x6B6C10,
// keyed on DEFEND orders on a human), rode with him (passenger_action, ride_with_human_action, wait_for_passengers_goal)
// and, for a house arrest's hostage, walked into the safehouse he stood in (go_into_safehouse_goal RM 0x5F3320: while
// the player is in a safehouse and the hostage is on foot or in a vehicle doing 0.1 m/s or less; the walk at once to the
// safehouse, run, priority 2: go_into_safehouse_action::do_action RM 0x6AB2D0, which counts it rescued as it starts).
// Armageddon deleted all of that AI (and its player_squad_* actions are an empty function, A 0x6148A0), so here, once a
// frame in our worlds, each follower is run by this file:
// - on foot, with the player on foot: within 4 m it stands (stop_moving A 0x4325B0); farther it goes to him with the AI's
//   go-to (A 0x431C20: walk to 10 m, run beyond), again as he moves on; its AI sits out the frame (the walkers' yield
//   bit, AI +0x651 bit 2) unless it is in a fight (its combat target, A 0x880B70);
// - the player in a vehicle: a free passenger seat (A 0x4B0330 over 1 .. the seats - 1, A 0x6036A0; skipping the seats
//   other followers were sent to), walked to within 3 m, then Armageddon's own enter (vehicle_interaction_request_enter
//   A 0x656410: that seat SPECIFIED, run; its data made by A 0x4B13F0) walks it up and in; in (A 0x866AC0) it rides;
//   no longer entering (A 0x44DB80) and not in: tried again 3 s later (A's own cooldown); no free seat: it waits by the
//   vehicle (the HUD's "find a larger vehicle", GuerrillaPeople_FollowerSeatsShort);
// - the player out of his vehicle (or in another): it gets out (vehicle_interaction_request_exit A 0x656A20) and
//   follows on foot;
// - one that goes into a safehouse (a house arrest's hostage), with the player in a safehouse
//   (GuerrillaVehicles_PlayerInSafehouse): out of a vehicle doing 0.1 m/s or less, then the walk to the safehouse (its
//   marker, as the HUD's nearest safehouse has it: run, priority 2); it is then delivered (no longer a follower) and
//   given back to the game's AI 20 s later.
// A follower that dies or goes is dropped. The escort's blue star on each (GuerrillaPeople_SetPlayerSquadMember 2).
#define RFA_MOD_NAME "guerrilla_people"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "followers.h"
#include "hostages.h"
#include "people_api.h"
#include "hud/hud_api.h"
#include "vehicles/vehicles_api.h"
#include <cmath>
#include <vector>

namespace {

constexpr DWORD kPosition = 0x04, kHandle = 0x68, kNpcAi = 0x174C, kYield = 0x651, kInVehicle = 0x1160;
constexpr DWORD kNone = 0xFFFFFFFF;
void* const kWorld = reinterpret_cast<void*>(0x1870630);
using ByHandleFn = BYTE*(__fastcall*)(void* world, void*, DWORD handle);
auto const ObjectByHandle = reinterpret_cast<ByHandleFn>(0x6CB9E0);
auto const VehicleByHandle = reinterpret_cast<ByHandleFn>(0x42AF10);
auto const GoneOrDead = reinterpret_cast<bool(__cdecl*)(BYTE* object)>(0x42ADC0);  // true for null or a dead one
auto const Player = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
using GoToFn = int(__fastcall*)(BYTE* ai, void* unused, const float* place, int movement, int stance, int priority, DWORD cellLow, DWORD cellHigh,
                                bool flag);
auto const GoTo = reinterpret_cast<GoToFn>(0x431C20);
auto const StopMoving = reinterpret_cast<void(__fastcall*)(BYTE* ai, void* unused)>(0x4325B0);
auto const CombatTarget = reinterpret_cast<BYTE*(__cdecl*)(BYTE* human)>(0x880B70);
// The vehicle interaction: the enter request and its data, a free seat, in, entering, the seats, the exit.
auto const EnterRequest = reinterpret_cast<bool(__cdecl*)(BYTE* human, BYTE* vehicle, BYTE* data)>(0x656410);
auto const EnterData = reinterpret_cast<void(__fastcall*)(BYTE* data)>(0x4B13F0);
auto const SeatFree = reinterpret_cast<bool(__cdecl*)(BYTE* vehicle, BYTE* npc, int seat)>(0x4B0330);
auto const InVehicle = reinterpret_cast<bool(__cdecl*)(BYTE* human, BYTE* vehicle)>(0x866AC0);
auto const Entering = reinterpret_cast<bool(__cdecl*)(BYTE* human, BYTE* vehicle)>(0x44DB80);
auto const Seats = reinterpret_cast<int(__cdecl*)(BYTE* vehicle)>(0x6036A0);
auto const RequestExit = reinterpret_cast<bool(__cdecl*)(BYTE* human, BYTE* exit)>(0x656A20);
// vi_enter_data: +0 the seat, +4 the method (0 SPECIFIED), +8 the destination seat, +12 the flags (0: run up).
constexpr DWORD kEnterSeat = 0x0, kEnterMethod = 0x4, kEnterFlags = 0xC;
constexpr int kSpecified = 0;
constexpr int kWalk = 1, kRun = 2, kStanding = 0, kFollowPriority = 0, kSafehousePriority = 2;

constexpr size_t kMostFollowers = 4;      // the escort squad's
constexpr float kStandWithin = 4.0f;      // within this it stands
constexpr float kRunBeyond = 10.0f;       // beyond this it runs
constexpr float kGoAgain = 2.0f;          // a new go-to once the player has moved this far from the last one's place
constexpr float kBoardFrom = 3.0f;        // walked to within this of the vehicle before the enter request
constexpr float kStoppedSpeed = 0.1f;     // go_into_safehouse: a vehicle doing at most this (m/s)
constexpr DWORD kRetryMs = 3000, kGiveBackMs = 20000, kGoToEveryMs = 1000;

struct V3 {
    float x, y, z;
};
V3 Pos(const BYTE* object) { return *reinterpret_cast<const V3*>(object + kPosition); }
float Distance(const V3& a, const V3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
DWORD HandleOf(const BYTE* object) { return *reinterpret_cast<const DWORD*>(object + kHandle); }
DWORD VehicleOf(const BYTE* human) { return *reinterpret_cast<const DWORD*>(human + kInVehicle); }
BYTE* Ai(BYTE* human) { return *reinterpret_cast<BYTE**>(human + kNpcAi); }
void SitOut(BYTE* human) {
    if (BYTE* ai = Ai(human)) ai[kYield] |= 2;
}

enum class State { OnFoot, ToVehicle, Boarding, Riding, GettingOut, ToSafehouse };

struct Follower {
    DWORD person = kNone;
    bool intoSafehouse = false;
    State state = State::OnFoot;
    V3 goal{};                // the last go-to's place
    bool going = false;
    DWORD lastGoTo = 0;
    DWORD vehicle = kNone;    // the vehicle it is boarding or riding
    int seat = -1;
    DWORD retryAt = 0;
};

struct Delivered {
    DWORD person = kNone;
    DWORD at = 0;             // when its walk into the safehouse began
};

std::vector<Follower> g_followers;
std::vector<Delivered> g_delivered;
V3 g_lastVehiclePlace{};
DWORD g_lastVehicleAt = 0, g_lastVehicle = kNone;
float g_vehicleSpeed = 0.0f;

Follower* Find(DWORD person) {
    for (Follower& f : g_followers)
        if (f.person == person) return &f;
    return nullptr;
}

// The AI's go-to, again only once the place has moved on (or a second has passed).
void GoNear(Follower& f, BYTE* human, const V3& place, int movement, int priority, DWORD now) {
    if (f.going && Distance(f.goal, place) < kGoAgain && now - f.lastGoTo < kGoToEveryMs) return;
    BYTE* ai = Ai(human);
    if (!ai) return;
    GoTo(ai, nullptr, &place.x, movement, kStanding, priority, kNone, kNone, false);
    f.goal = place;
    f.going = true;
    f.lastGoTo = now;
}

void Stand(Follower& f, BYTE* human) {
    if (!f.going) return;
    if (BYTE* ai = Ai(human)) StopMoving(ai, nullptr);
    f.going = false;
}

// A seat no one holds or was sent to (1 .. the seats - 1: the passengers'), or -1.
int FreeSeat(BYTE* vehicle, BYTE* human, DWORD vehicleHandle) {
    const int seats = Seats(vehicle);
    for (int seat = 1; seat < seats; ++seat) {
        bool sent = false;
        for (const Follower& other : g_followers)
            if (other.person != HandleOf(human) && other.vehicle == vehicleHandle && other.seat == seat) sent = true;
        if (!sent && SeatFree(vehicle, human, seat)) return seat;
    }
    return -1;
}

void GetOut(Follower& f, BYTE* human) {
    BYTE exit[4] = {};
    RequestExit(human, exit);
    f.state = State::GettingOut;
    f.vehicle = kNone;
    f.seat = -1;
    f.going = false;
}

void Drop(size_t i, const char* why) {
    rfa::LogDetail("Followers: 0x%08X %s; %u follow", g_followers[i].person, why, static_cast<unsigned>(g_followers.size() - 1));
    GuerrillaPeople_SetPlayerSquadMember(g_followers[i].person, 0);
    g_followers.erase(g_followers.begin() + static_cast<long>(i));
}

void Run(Follower& f, BYTE* human, BYTE* player, DWORD now) {
    if (HostageHeld(f.person)) return;  // still getting up from being tied (hostages.cpp holds it)
    const DWORD playerVehicle = VehicleOf(player);
    BYTE* vehicle = playerVehicle != kNone ? VehicleByHandle(kWorld, nullptr, playerVehicle) : nullptr;
    const DWORD own = VehicleOf(human);
    // Into the safehouse the player is in (go_into_safehouse): out of a stopped vehicle first.
    if (f.intoSafehouse && GuerrillaVehicles_PlayerInSafehouse()) {
        if (own != kNone) {
            if (f.state != State::GettingOut && (own != g_lastVehicle || g_vehicleSpeed <= kStoppedSpeed)) GetOut(f, human);
            return;
        }
        float safehouse[3];
        const V3 at = Pos(human);
        if (GuerrillaHud_NearestSafehouse(at.x, at.z, safehouse)) {
            const V3 door{safehouse[0], safehouse[1], safehouse[2]};
            if (BYTE* ai = Ai(human)) GoTo(ai, nullptr, &door.x, kRun, kStanding, kSafehousePriority, kNone, kNone, false);
            f.state = State::ToSafehouse;
        }
        return;
    }
    switch (f.state) {
    case State::GettingOut:
        if (own == kNone) f.state = State::OnFoot;
        return;
    case State::Riding:
        // Out once the player is out of this vehicle (or in another).
        if (own == kNone) f.state = State::OnFoot;
        else if (playerVehicle != own) GetOut(f, human);
        return;
    case State::Boarding: {
        BYTE* target = f.vehicle != kNone ? VehicleByHandle(kWorld, nullptr, f.vehicle) : nullptr;
        if (target && InVehicle(human, target)) {
            f.state = State::Riding;
            rfa::LogDetail("Followers: 0x%08X rides in seat %d", f.person, f.seat);
            return;
        }
        if (target && Entering(human, target) && playerVehicle == f.vehicle) {
            SitOut(human);
            return;
        }
        // Dropped by the interaction, or the player left: on foot, tried again later.
        if (own != kNone && target && !InVehicle(human, target)) {
            GetOut(f, human);
            return;
        }
        f.state = State::OnFoot;
        f.vehicle = kNone;
        f.seat = -1;
        f.retryAt = now + kRetryMs;
        return;
    }
    case State::ToSafehouse:
        return;
    case State::OnFoot:
    case State::ToVehicle:
        break;
    }
    if (own != kNone) {  // seated by something else (a script, the game): out, unless it's the player's
        if (own == playerVehicle) f.state = State::Riding;
        else GetOut(f, human);
        return;
    }
    // A fight: the game's AI fights it out.
    if (CombatTarget(human)) {
        f.going = false;
        return;
    }
    SitOut(human);
    const V3 at = Pos(human);
    if (vehicle) {
        // The player drives (or rides): to a free seat of his.
        f.state = State::ToVehicle;
        const float d = Distance(at, Pos(vehicle));
        if (d > kBoardFrom) {
            GoNear(f, human, Pos(vehicle), d > kRunBeyond ? kRun : kWalk, kFollowPriority, now);
            return;
        }
        Stand(f, human);
        if (now < f.retryAt) return;
        const int seat = FreeSeat(vehicle, human, playerVehicle);
        if (seat < 0) return;  // no room: it waits by the vehicle
        alignas(4) BYTE data[16] = {};
        EnterData(data);
        *reinterpret_cast<int*>(data + kEnterSeat) = seat;
        *reinterpret_cast<int*>(data + kEnterMethod) = kSpecified;
        data[kEnterFlags] = 0;  // run up (Armageddon's for an NPC not of the ambient)
        if (!EnterRequest(human, vehicle, data)) {
            f.retryAt = now + kRetryMs;
            RFA_LOG_DETAIL_FIRST(16, "Followers: 0x%08X: the vehicle didn't take it in seat %d; again in 3 s", f.person, seat);
            return;
        }
        f.state = State::Boarding;
        f.vehicle = playerVehicle;
        f.seat = seat;
        rfa::LogDetail("Followers: 0x%08X gets into the player's vehicle, seat %d", f.person, seat);
        return;
    }
    f.state = State::OnFoot;
    const float d = Distance(at, Pos(player));
    if (d <= kStandWithin) {
        Stand(f, human);
        return;
    }
    GoNear(f, human, Pos(player), d > kRunBeyond ? kRun : kWalk, kFollowPriority, now);
}

}  // namespace

void FollowersFrame(bool ours) {
    if (!ours) {
        g_followers.clear();
        g_delivered.clear();
        return;
    }
    if (g_followers.empty() && g_delivered.empty()) return;
    BYTE* player = Player();
    const DWORD now = GetTickCount();
    // The player's vehicle's speed (for a stop at a safehouse).
    if (player) {
        const DWORD vehicleHandle = VehicleOf(player);
        BYTE* vehicle = vehicleHandle != kNone ? VehicleByHandle(kWorld, nullptr, vehicleHandle) : nullptr;
        if (vehicle) {
            const V3 place = Pos(vehicle);
            if (vehicleHandle == g_lastVehicle && now > g_lastVehicleAt) g_vehicleSpeed = Distance(place, g_lastVehiclePlace) * 1000.0f / static_cast<float>(now - g_lastVehicleAt);
            else g_vehicleSpeed = 0.0f;
            g_lastVehiclePlace = place;
            g_lastVehicleAt = now;
        }
        g_lastVehicle = vehicleHandle;
    }
    for (size_t i = 0; i < g_followers.size();) {
        Follower& f = g_followers[i];
        BYTE* human = ObjectByHandle(kWorld, nullptr, f.person);
        if (!human || GoneOrDead(human)) {
            Drop(i, "is dead or gone");
            continue;
        }
        if (player) Run(f, human, player, now);
        if (f.state == State::ToSafehouse) {
            g_delivered.push_back({f.person, now});
            Drop(i, "walks into the safehouse: delivered");
            continue;
        }
        ++i;
    }
    // A delivered one's walk in: given back to the game's AI after 20 s (as a hostage turned ambient, Guerrilla's).
    for (size_t i = 0; i < g_delivered.size();) {
        if (now - g_delivered[i].at < kGiveBackMs) {
            if (BYTE* human = ObjectByHandle(kWorld, nullptr, g_delivered[i].person); human && !GoneOrDead(human)) SitOut(human);
            ++i;
            continue;
        }
        g_delivered.erase(g_delivered.begin() + static_cast<long>(i));
    }
}

// ---- For the other parts (people_api.h)

int GuerrillaPeople_FollowerAdd(unsigned long person, int intoSafehouse) {
    if (!guerrilla_people::Running() || Find(person)) return Find(person) ? 1 : 0;
    if (g_followers.size() >= kMostFollowers) return 0;
    BYTE* human = ObjectByHandle(kWorld, nullptr, person);
    if (!human || GoneOrDead(human)) return 0;
    Follower f;
    f.person = person;
    f.intoSafehouse = intoSafehouse != 0;
    f.state = VehicleOf(human) != kNone ? State::Riding : State::OnFoot;
    g_followers.push_back(f);
    GuerrillaPeople_SetPlayerSquadMember(person, 2);
    rfa::LogDetail("Followers: 0x%08X follows the player (%u follow)%s", person, static_cast<unsigned>(g_followers.size()),
                   f.intoSafehouse ? "; it goes into a safehouse he stands in" : "");
    return 1;
}

void GuerrillaPeople_FollowerRemove(unsigned long person) {
    for (size_t i = 0; i < g_followers.size(); ++i)
        if (g_followers[i].person == person) {
            Drop(i, "follows no more");
            return;
        }
}

int GuerrillaPeople_FollowerState(unsigned long person) {
    if (const Follower* f = Find(person)) return f->state == State::Riding || f->state == State::Boarding ? kFollowerRiding : kFollowerOnFoot;
    for (const Delivered& d : g_delivered)
        if (d.person == person) return kFollowerDelivered;
    return kFollowerNone;
}

int GuerrillaPeople_FollowerSeatsShort() {
    if (!guerrilla_people::Running() || g_followers.empty()) return 0;
    BYTE* player = Player();
    const DWORD handle = player ? VehicleOf(player) : kNone;
    BYTE* vehicle = handle != kNone ? VehicleByHandle(kWorld, nullptr, handle) : nullptr;
    if (!vehicle) return 0;
    int living = 0;
    for (const Follower& f : g_followers)
        if (BYTE* human = ObjectByHandle(kWorld, nullptr, f.person); human && !GoneOrDead(human)) ++living;
    return Seats(vehicle) < living + 1 ? 1 : 0;  // get_subtitle RM 0x76D540: seats < living hostages + 1
}

// For guerrilla_campaign's vehicle rails (player_squad_in_vehicle RM: the rail waits for the player's whole squad): 1
// when every living follower sits in that vehicle (or none follow).
int GuerrillaPeople_FollowersAboard(unsigned long vehicleHandle) {
    if (!guerrilla_people::Running()) return 1;
    for (const Follower& f : g_followers) {
        BYTE* human = ObjectByHandle(kWorld, nullptr, f.person);
        if (!human || GoneOrDead(human)) continue;
        if (VehicleOf(human) != vehicleHandle) return 0;
    }
    return 1;
}
