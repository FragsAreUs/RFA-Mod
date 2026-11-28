// Guerrilla's vehicle rails ("vrail"; RM addresses), step 10b. [RM, A]
//
// Guerrilla's:
// - The table (vrail_data_system_init 0x7A31D0, vehicle_rail_definition::load 0x78AA20): vehicle_rail_data.xtbl's
//   rows: Name, ChaseCount (0..12), spawn_front (default true) and spawn_behind (default false: spawn_both = both,
//   spawn_back = behind), chase_vehicle_list's chase_vehicle_data {squad_def, vehicle_group, respawn_delay s} (1 to 12),
//   player_vehicle (a vehicle group), driver_spawn_group (a squad_def). A row missing one of them is dropped.
// - A rail is an object_patrol with navpoints, each with its speed_limit (no path object of its own). The driver squad
//   (spawn_squad 0x7B31F0: at the first VRail Spawn dummy, PATROL orders on the patrol) carries activity_driver_vr,
//   invulnerable and disallow_vehicle_exit; its car no_ragdoll and m_invulnerable; the squad disallow_reassignment and
//   vehicle_infinite_mass. vrail_init (0x78A500): the squad's current node the patrol's first, its last node found, state
//   WAIT.
// - shared_vrail_patrol_data::do_frame (0x79B610): the patrol, the squad or the car gone or killed: FAILED. Its progress
//   (update_vrail_progress 0x75BC20): PATROL until the squad's current node was the last one and moved on (visited the
//   last node), then GOING_TO_DROP_OFF until the car is within 10 m of the last node's place (vrail_complete), then
//   COMPLETE_WAIT until the player is out of the car, then COMPLETE. Before it's complete the state is PATROL (or
//   GOING_TO_DROP_OFF) only while the player and every member of his squad sit in the car (player_squad_in_vehicle),
//   else WAIT. The driving is the AI's (drive_on_rail_goal and its rules: in WAIT he drives from the dummy to the route's
//   start and brakes there; in PATROL the patrol drive at each navpoint's speed; later, to the drop-off and brakes).
// - The chasers (shared_vrail_spawn_data; do_frame_spawn_new 0x7B44D0, while PATROL): each slot below ChaseCount whose
//   squad is gone and whose respawn_delay has run since: its chase_vehicle_data's squad and group at a flagged spawn
//   region (vrail_set_spawn_region; build_spawn_region_info 0x78A690 every 2 s: the regions within 100 m of the route,
//   passed or not), the one nearest the player 100 to 400 m from him (ahead, behind, or either for spawn_both), ATTACK
//   orders on the player (reinforcement_squad's: let go once the target is gone, 325 m off, or idle). Released at the
//   drop-off.
//
// Armageddon has none of it (no rail AI, no vrail words). Here, with Armageddon's own pieces:
// - the driver squad as the courier's (attack_squads, Armageddon's PATROL 5 on the layer's patrol at the dummy's place
//   and matrix): Armageddon's patrol driving (patrol_in_vehicle) drives the route at the navpoints' speeds (its 0x4338C0
//   reads them) and posts patrol_squad_reached_node for the scripts;
// - the driver's flags as Armageddon keeps them: invulnerable (+0xB0 bit 6), disallow_vehicle_exit (+0xB8 bit 31, which
//   vehicle_interaction_request_exit 0x656A20 honours), the activity's driver (npc +0x1554 bit 0, which player_use_vehicle
//   0x8B9680 and vehicle_is_usable 0x606F60 read: not hijacked, the car usable); the car's m_invulnerable (+0x4FB0 bit 23,
//   Guerrilla's vehicle_flags as Armageddon lays them out: I) with its hit points kept full while it is set;
// - the WAIT hold and the drop-off's stop (Guerrilla's "vrail wait": brakes each frame): the patrol paused
//   (object_patrol::set_paused 0x9200B0, +0xA4 bit 2), the driver's AI sat out (ai +0x651 bit 2, as convoys hold theirs)
//   and vehicle_set_controls_when_abandoned (0x610820) each frame;
// - the progress by the car's place along the route's points (riding_shotgun.txt's: the patrol walked from its start;
//   a later point reached first moves it on, for the branched patrols);
// - the player's gun seat and no seat change (guerrilla_vehicles' riders.cpp, GuerrillaVehicles_SetRailVehicle);
// - the chasers as the continuous attack sends its squads (attack_squads, the chase driver for cars).
// Not ported: the squad's vehicle_infinite_mass and disallow_reassignment, the car's no_ragdoll, the driver's damage
// and stop rules (Armageddon's driver reactions aren't known; its cars don't wait for traffic anyway), the members'
// limited_vehicle_exit each frame, activity_pursuit_vr on the chasers (Armageddon's fields not known).
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "vehicles/vehicles_api.h"
#include "people/people_api.h"
#include "vehicle_rails.h"
#include "tables.h"
#include "world_objects.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <unordered_set>

namespace campaign::rails {
namespace {

constexpr DWORD kNone = 0xFFFFFFFF;
// Guerrilla's: 12 chase slots at most, the drop-off within 10 m (3D), the regions within 100 m of the route and 100 to
// 400 m from the player, looked at every 2 s.
constexpr int kMostChasers = 12;
constexpr float kDropOff = 10.0f, kRouteReach = 100.0f, kChaseLeast = 100.0f, kChaseMost = 400.0f;
constexpr int kRegionsEveryMs = 2000;
// Ours: a route point counts as reached within this (across) of the car; the final leg is "going to the drop-off"
// within this of it; members on foot sent at the player again every 4 s; a flyer starts 30 m up (the continuous
// attack's); the chase given up beyond reinforcement_squad's 325 m leash.
constexpr float kPointReach = 12.0f, kFinalLeg = 25.0f, kFlyerHeight = 30.0f;
constexpr int kChaseAgainMs = 4000, kHandAgainMs = 5000;
// Armageddon's orders (0x110212C): Attack 3, Patrol 5.
constexpr int kAttackOrders = 3, kPatrolOrders = 5;

void* const kWorld = reinterpret_cast<void*>(0x1870630);
constexpr DWORD kHandle = 0x68, kObjectType = 0x7A;
constexpr int kVehicleType = 3;
// A human's: invulnerable (+0xB0 bit 6), disallow_vehicle_exit (+0xB8 bit 31), the activity's driver (npc +0x1554 bit 0),
// its vehicle (+0x1160), its AI (+0x174C; sat out: +0x651 bit 2).
constexpr DWORD kHumanFlags = 0xB0, kHumanFlags2 = 0xB8, kNpcFlags = 0x1554, kHumanVehicle = 0x1160, kHumanAi = 0x174C, kAiYield = 0x651;
constexpr DWORD kInvulnerable = 1u << 6, kNoExit = 1u << 31, kActivityDriver = 1u << 0;
// A vehicle's hit points (+0x4D14 most, +0x4D18 now), flags (+0x4FB0: bit 10 a wreck, bit 23 m_invulnerable: I).
constexpr DWORD kMostHitPoints = 0x4D14, kHitPoints = 0x4D18, kVehicleFlags = 0x4FB0, kWreck = 1u << 10, kVehicleInvulnerable = 1u << 23;
auto const SetMostHitPoints = reinterpret_cast<void(__cdecl*)(int most, DWORD vehicle)>(0x609C40);
auto const SetHitPoints = reinterpret_cast<void(__cdecl*)(DWORD vehicle, int hitPoints)>(0x609680);
auto const StopCar = reinterpret_cast<void(__cdecl*)(BYTE* vehicle)>(0x610820);
auto const SeatOccupant = reinterpret_cast<BYTE*(__cdecl*)(BYTE* vehicle, int seat)>(0x603AE0);
auto const VehicleSubtype = reinterpret_cast<int(__fastcall*)(BYTE* vehicle, void* unused)>(0x423530);
constexpr int kAutomobile = 5;
// object_patrol by handle (0x436670: the script word patrol_pause's) and its set_paused (0x9200B0, thiscall, a bool).
auto const PatrolByHandle = reinterpret_cast<BYTE*(__fastcall*)(void* world, void* unused, DWORD handle)>(0x436670);
auto const SetPatrolPaused = reinterpret_cast<void(__fastcall*)(BYTE* patrol, void* unused, bool paused)>(0x9200B0);

std::vector<Definition> g_definitions;
std::unordered_set<unsigned> g_flagged;  // the spawn regions vrail_set_spawn_region flagged

float Distance2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}
float Across2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz;
}
DWORD HandleOf(const BYTE* object) { return object ? *reinterpret_cast<const DWORD*>(object + kHandle) : kNone; }
bool IsDead(BYTE* object) {
    using IsDeadFn = bool(__thiscall*)(void* object);
    return reinterpret_cast<IsDeadFn>((*reinterpret_cast<void***>(object))[4])(object);
}
BYTE* VehicleNamed(DWORD handle) {
    BYTE* object = handle != kNone ? static_cast<BYTE*>(ObjectFromHandle(handle)) : nullptr;
    return object && object[kObjectType] == kVehicleType ? object : nullptr;
}
DWORD& Word(BYTE* object, DWORD offset) { return *reinterpret_cast<DWORD*>(object + offset); }
void SitOut(BYTE* human, bool out) {
    BYTE* ai = human ? *reinterpret_cast<BYTE**>(human + kHumanAi) : nullptr;
    if (!ai) return;
    if (out) ai[kAiYield] |= 2;
    else ai[kAiYield] &= static_cast<BYTE>(~2);
}

}  // namespace

const char* StateName(State state) {
    switch (state) {
    case State::Wait: return "WAIT";
    case State::Patrol: return "PATROL";
    case State::GoingToDropOff: return "GOING_TO_DROP_OFF";
    case State::CompleteWait: return "COMPLETE_WAIT";
    case State::Complete: return "COMPLETE";
    case State::Failed: return "FAILED";
    default: return "none";
    }
}

void Init() {
    g_definitions.clear();
    std::vector<tables::Element> rows;
    if (!tables::Load("vehicle_rail_data", rows)) {
        rfa::Log("Vehicle rails: no vehicle_rail_data.xtbl in mods\\guerrilla_campaign\\tables (build the world again with GuerrillaBuilder.exe); no rail runs");
        return;
    }
    int dropped = 0;
    for (const tables::Element& row : rows) {
        Definition d;
        d.name = row.Text("Name");
        d.chaseCount = (std::max)(0, (std::min)(kMostChasers, row.Int("ChaseCount", 0)));
        const bool front = row.Flag("spawn_front", true), behind = row.Flag("spawn_behind", false);
        d.spawnBoth = front && behind;
        d.spawnBack = behind;
        if (const tables::Element* list = row.Child("chase_vehicle_list"))
            for (const tables::Element* data : list->Children("chase_vehicle_data")) {
                ChaseVehicle c;
                c.squad = data->Text("squad_def");
                c.group = data->Text("vehicle_group");
                c.respawnMs = (std::max)(0, static_cast<int>(data->Number("respawn_delay", 0.0f) * 1000.0f));
                if (!c.squad.empty() && !c.group.empty() && d.chase.size() < kMostChasers) d.chase.push_back(c);
            }
        d.playerVehicle = row.Text("player_vehicle");
        d.driverSquad = row.Text("driver_spawn_group");
        // vehicle_rail_definition::load: each of these required, else the row is freed.
        if (d.name.empty() || d.chase.empty() || d.playerVehicle.empty() || d.driverSquad.empty() || (!front && !behind)) {
            ++dropped;
            continue;
        }
        g_definitions.push_back(d);
    }
    rfa::LogDetail("Vehicle rails: %u vehicle_rail_data.xtbl rows (%d dropped: a field missing)", static_cast<unsigned>(g_definitions.size()), dropped);
}

void LevelInit() { g_flagged.clear(); }

const Definition* FindDefinition(const std::string& name) {
    for (const Definition& d : g_definitions)
        if (_stricmp(d.name.c_str(), name.c_str()) == 0) return &d;
    return nullptr;
}

void SetSpawnRegion(unsigned region, bool on) {
    if (on) g_flagged.insert(region);
    else g_flagged.erase(region);
}

// ---- The rail

attack_squads::Made Rail::SpawnDriver(const Definition& def, unsigned patrol, const float* op, const std::vector<Point>& route, const char* who,
                                      std::string& why) {
    if (route.size() < 2) {
        why = "its route has fewer than 2 points";
        return attack_squads::Made::Failed;
    }
    if (!ObjectFromHandle(patrol)) {
        why = "its patrol (the row's managed layers) isn't there";
        return attack_squads::Made::Wait;
    }
    attack_squads::Order order;
    order.squad = def.driverSquad;
    order.group = def.playerVehicle;
    order.place = Vector{op[0], op[1], op[2]};
    order.orientation = op + 3;
    order.target = patrol;
    order.orders = kPatrolOrders;
    order.ownTeam = true;
    order.forceSpawn = true;
    order.who = who;
    Clear();
    const attack_squads::Made made = attack_squads::Make(order, squad_, why);
    if (made != attack_squads::Made::Made) return made;
    def_ = &def;
    who_ = who;
    patrol_ = patrol;
    route_ = route;
    chaseCount_ = def.chaseCount;
    slots_.assign(kMostChasers, Slot{});
    state_ = State::Wait;
    rfa::LogDetail("Vehicle rails: %s: %s made at (%.0f, %.0f, %.0f), PATROL on patrol %08X (%u points, the drop-off at %.0f, %.0f, %.0f)", who, squad_.what.c_str(),
                   op[0], op[1], op[2], patrol, static_cast<unsigned>(route.size()), route.back().at.x, route.back().at.y, route.back().at.z);
    return made;
}

bool Rail::Setup(int vehicleHitPoints) {
    if (!def_) return false;
    if (setUp_) return true;
    const std::vector<BYTE*> members = attack_squads::Members(squad_.squad);
    if (members.empty()) return false;
    squad_.hadMembers = true;
    const DWORD car = attack_squads::VehicleOf(squad_, members);
    BYTE* vehicle = VehicleNamed(car);
    BYTE* driver = vehicle ? SeatOccupant(vehicle, 0) : nullptr;
    if (!vehicle || !driver) return false;  // his car not made yet, or he isn't in its seat yet
    car_ = car;
    driver_ = HandleOf(driver);
    Word(driver, kHumanFlags) |= kInvulnerable;
    Word(driver, kHumanFlags2) |= kNoExit;
    Word(driver, kNpcFlags) |= kActivityDriver;
    if (vehicleHitPoints > 0) SetMostHitPoints(vehicleHitPoints, car_);
    GuerrillaVehicles_SetRailVehicle(car_);
    setUp_ = true;
    lastCarAt_ = -1;
    rfa::LogDetail("Vehicle rails: %s: the driver %08X in car %08X (hit points %d, the player's gun seat %d): set up, WAIT", who_.c_str(), driver_, car_,
                   *reinterpret_cast<const int*>(vehicle + kMostHitPoints), GuerrillaVehicles_GunSeat(car_));
    return true;
}

bool Rail::CarNearStart(float within) const {
    BYTE* vehicle = VehicleNamed(car_);
    return vehicle && !route_.empty() && Across2(PositionOf(vehicle), route_.front().at) < within * within;
}

bool Rail::PlayerAboard() const {
    const BYTE* player = static_cast<const BYTE*>(Player());
    return player && car_ != kNone && *reinterpret_cast<const DWORD*>(player + kHumanVehicle) == car_;
}

void Rail::SetCarInvulnerable(bool on) {
    carInvulnerable_ = on;
    if (BYTE* vehicle = VehicleNamed(car_)) {
        if (on) Word(vehicle, kVehicleFlags) |= kVehicleInvulnerable;
        else Word(vehicle, kVehicleFlags) &= ~kVehicleInvulnerable;
    }
}

void Rail::SetChaseCount(int count) {
    chaseCount_ = (std::max)(0, (std::min)(kMostChasers, count));
    rfa::LogDetail("Vehicle rails: %s: chase slots %d (a script's vrail_chase_vehicle_count)", who_.c_str(), chaseCount_);
}

void Rail::Hold(bool hold) {
    BYTE* vehicle = VehicleNamed(car_);
    BYTE* driver = driver_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(driver_)) : nullptr;
    if (hold != holding_) {
        holding_ = hold;
        if (BYTE* patrol = PatrolByHandle(kWorld, nullptr, patrol_)) SetPatrolPaused(patrol, nullptr, hold);
        SitOut(driver, hold);
    }
    if (hold && vehicle) StopCar(vehicle);  // the "vrail wait" action's brakes, each frame
}

State Rail::Frame() {
    if (!def_) return State::None;
    if (!setUp_) return state_;
    const int now = GameTime();
    BYTE* vehicle = VehicleNamed(car_);
    BYTE* driver = driver_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(driver_)) : nullptr;
    BYTE* player = static_cast<BYTE*>(Player());
    // get_frame_data (RM 0x772290): the patrol, the squad or the car gone or killed.
    const bool carGone = !vehicle || IsDead(vehicle) || (Word(vehicle, kVehicleFlags) & kWreck);
    const bool squadGone = !ObjectFromHandle(squad_.squad) || !driver || IsDead(driver);
    if (state_ != State::Failed && state_ != State::Complete && (carGone || squadGone || !ObjectFromHandle(patrol_))) {
        rfa::LogDetail("Vehicle rails: %s: FAILED (%s gone)", who_.c_str(), carGone ? "the car" : squadGone ? "the driver" : "the patrol");
        state_ = State::Failed;
        Hold(false);
        ReleaseChasers("the rail failed");
    }
    if (state_ == State::Failed || state_ == State::Complete) return state_;
    // Invulnerable (riding shotgun's car until the player boards): its hit points kept full.
    if (carInvulnerable_) {
        const int most = *reinterpret_cast<const int*>(vehicle + kMostHitPoints);
        if (*reinterpret_cast<const int*>(vehicle + kHitPoints) < most) SetHitPoints(car_, most);
    }
    const Vector at = PositionOf(vehicle);
    if (lastCarAt_ >= 0 && now > lastCarAt_) carSpeed_ = sqrtf(Distance2(at, lastCar_)) * 1000.0f / static_cast<float>(now - lastCarAt_);
    lastCar_ = at;
    lastCarAt_ = now;
    // update_vrail_progress, by the car's place: the next point reached (or a later one first: a branch).
    if (!arrived_ && Across2(at, route_.front().at) < kPointReach * kPointReach) {
        arrived_ = true;
        if (next_ == 0) next_ = 1;
    }
    if (arrived_ && !complete_ && state_ != State::Wait) {
        for (size_t i = next_; i < route_.size(); ++i)
            if (Across2(at, route_[i].at) < kPointReach * kPointReach) {
                if (i + 1 > next_) next_ = i + 1;
                break;
            }
        const size_t last = route_.size() - 1;
        if (next_ >= last && Distance2(at, route_.back().at) < kDropOff * kDropOff) {
            complete_ = true;
            rfa::LogDetail("Vehicle rails: %s: at the drop-off (vrail_complete)", who_.c_str());
        } else if (next_ > last) {
            complete_ = true;  // passed the last point within reach across but not 10 m: there all the same
            rfa::LogDetail("Vehicle rails: %s: past the last point: at the drop-off (vrail_complete)", who_.c_str());
        }
    }
    // get_patrol_status (RM 0x7723A0).
    State state;
    const bool aboard = PlayerAboard();
    if (complete_) state = aboard ? State::CompleteWait : State::Complete;
    else if (aboard && GuerrillaPeople_FollowersAboard(car_)) state = next_ >= route_.size() - 1 && Distance2(at, route_.back().at) < kFinalLeg * kFinalLeg ? State::GoingToDropOff : State::Patrol;
    else state = State::Wait;
    if (state != state_) {
        rfa::LogDetail("Vehicle rails: %s: %s -> %s (point %u of %u)", who_.c_str(), StateName(state_), StateName(state), static_cast<unsigned>(next_),
                       static_cast<unsigned>(route_.size()));
        state_ = state;
    }
    // The driving: held at the route's start (once there) until the player and his squad are aboard, held at the
    // drop-off; else the patrol drive.
    Hold((state_ == State::Wait && arrived_) || state_ == State::CompleteWait || state_ == State::Complete);
    // The chasers.
    if (state_ == State::Patrol) ChaseFrame(now, player);
    else if (state_ == State::GoingToDropOff || state_ == State::CompleteWait || state_ == State::Complete) ReleaseChasers("the car is at the drop-off");
    return state_;
}

// do_frame_spawn_new (RM 0x7B44D0) and each slot's reinforcement_squad::do_frame.
void Rail::ChaseFrame(int now, BYTE* player) {
    if (!player) return;
    chasersReleased_ = false;
    for (size_t i = 0; i < slots_.size(); ++i) {
        Slot& slot = slots_[i];
        if (slot.live) {
            const std::vector<BYTE*> members = attack_squads::Members(slot.squad.squad);
            const char* why = attack_squads::Gone(slot.squad, members, now);
            if (!why && !members.empty()) why = attack_squads::Follow(slot.squad, members, now);
            if (why) {
                RFA_LOG_DETAIL_FIRST(40, "Vehicle rails: %s: chaser %s let go (%s)", who_.c_str(), slot.squad.what.c_str(), why);
                attack_squads::LetGo(slot.squad);
                slot.live = false;
                slot.goneAt = now;
                continue;
            }
            if (!members.empty()) HandToChaseDriver(slot.squad, members, player);
            continue;
        }
        if (static_cast<int>(i) >= chaseCount_ || i >= def_->chase.size()) continue;  // slots past the list never come
        if (slot.goneAt >= 0 && now - slot.goneAt <= def_->chase[i].respawnMs) continue;
        SpawnChaser(i, now, player);
    }
    if (now >= nextChase_) {
        nextChase_ = now + kChaseAgainMs;
        for (const Slot& slot : slots_)
            if (slot.live) attack_squads::Chase(slot.squad, player);
    }
}

// do_spawn (RM 0x7B4300), find_vehicle_spawn_region (0x78A950).
void Rail::SpawnChaser(size_t i, int now, BYTE* player) {
    // build_spawn_region_info: every 2 s, the flagged regions' nearest route points, those within 100 m of the route.
    if (now >= regionsAt_) {
        regionsAt_ = now + kRegionsEveryMs;
        regions_.clear();
        for (unsigned handle : g_flagged) {
            const world::Object* region = world::Find(handle);
            if (!region) continue;
            size_t nearest = 0;
            float best = 1e30f;
            for (size_t p = 0; p < route_.size(); ++p) {
                const float d2 = Distance2(region->pos, route_[p].at);
                if (d2 < best) {
                    best = d2;
                    nearest = p;
                }
            }
            if (best <= kRouteReach * kRouteReach) regions_.emplace_back(handle, nearest);
        }
    }
    const Vector from = PositionOf(player);
    const world::Object* pick = nullptr;
    float best = 1e30f;
    for (const auto& [handle, nearest] : regions_) {
        const world::Object* region = world::Find(handle);
        if (!region) continue;
        const bool past = nearest < next_;
        if (!def_->spawnBoth && past != def_->spawnBack) continue;  // _dir: ahead, or behind
        const float d2 = Distance2(region->pos, from);
        if (d2 < kChaseLeast * kChaseLeast || d2 > kChaseMost * kChaseMost || d2 >= best) continue;
        best = d2;
        pick = region;
    }
    Slot& slot = slots_[i];
    if (!pick) {
        if (now >= noRegionTold_) {
            noRegionTold_ = now + 10000;
            rfa::LogDetail("Vehicle rails: %s: no flagged spawn region 100-400 m from the player (%u flagged, %u by the route); chasers wait", who_.c_str(),
                           static_cast<unsigned>(g_flagged.size()), static_cast<unsigned>(regions_.size()));
        }
        return;
    }
    const ChaseVehicle& entry = def_->chase[i];
    attack_squads::Order order;
    order.squad = entry.squad;
    order.group = entry.group;
    order.place = pick->pos;
    if (attack_squads::IsFlyerGroup(entry.group)) order.place.y += kFlyerHeight;
    order.target = HandleOf(player);
    order.orders = kAttackOrders;
    order.forceSpawn = true;
    order.who = who_.c_str();
    std::string why;
    switch (attack_squads::Make(order, slot.squad, why)) {
    case attack_squads::Made::Made:
        slot.live = true;
        rfa::LogDetail("Vehicle rails: %s: chaser %u (%s) from spawn region %08X, %.0f m from the player", who_.c_str(), static_cast<unsigned>(i),
                       slot.squad.what.c_str(), pick->handle, sqrtf(best));
        break;
    case attack_squads::Made::Wait:
        break;  // tried again next frame
    case attack_squads::Made::Failed:
        slot.goneAt = now;  // tried again after its respawn delay
        RFA_LOG_DETAIL_FIRST(20, "Vehicle rails: %s: chaser %u not made (%s)", who_.c_str(), static_cast<unsigned>(i), why.c_str());
        break;
    }
}

// The continuous attack's: a car's driver to guerrilla_vehicles' chase driver (Armageddon's attack orders would have the
// crew get out); flyers and walkers keep their own AI.
void Rail::HandToChaseDriver(attack_squads::Squad& squad, const std::vector<BYTE*>& members, BYTE* player) {
    if (squad.ownAi || !guerrilla_vehicles::Running()) return;
    if (squad.vehicle == kNone) squad.vehicle = attack_squads::VehicleOf(squad, members);
    BYTE* vehicle = VehicleNamed(squad.vehicle);
    if (!vehicle) return;
    const int now = GameTime();
    if (squad.chased) {
        if (GuerrillaVehicles_Chasing(squad.vehicle)) return;
        squad.chased = false;
        squad.handAgainAt = now + kHandAgainMs;
    }
    if (now < squad.handAgainAt) return;
    if (VehicleSubtype(vehicle, nullptr) != kAutomobile) {
        squad.ownAi = true;
        return;
    }
    if (Across2(PositionOf(vehicle), PositionOf(player)) > attack_squads::kTooFar * attack_squads::kTooFar) return;
    squad.chased = GuerrillaVehicles_ChaseWithin(squad.vehicle, HandleOf(player), attack_squads::kTooFar);
}

void Rail::ReleaseChasers(const char* why) {
    if (chasersReleased_) return;
    chasersReleased_ = true;
    int count = 0;
    for (Slot& slot : slots_)
        if (slot.live) {
            attack_squads::LetGo(slot.squad);
            slot.live = false;
            ++count;
        }
    if (count > 0) rfa::LogDetail("Vehicle rails: %s: %d chasers let go (%s)", who_.c_str(), count, why);
}

void Rail::Release() {
    if (!def_) return;
    Hold(false);
    ReleaseChasers("the rail ended");
    if (BYTE* driver = driver_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(driver_)) : nullptr) {
        Word(driver, kHumanFlags) &= ~kInvulnerable;
        Word(driver, kHumanFlags2) &= ~kNoExit;
        Word(driver, kNpcFlags) &= ~kActivityDriver;
    }
    GuerrillaVehicles_SetRailVehicle(kNone);
    if (squad_.squad != kNone) attack_squads::LetGo(squad_);  // npc::start_active_despawn(MEDIUM): goes once unseen, with his car
    rfa::LogDetail("Vehicle rails: %s: released (%s)", who_.c_str(), StateName(state_));
    Clear();
}

void Rail::Clear() {
    def_ = nullptr;
    who_.clear();
    patrol_ = kNone;
    route_.clear();
    squad_ = attack_squads::Squad{};
    driver_ = car_ = kNone;
    setUp_ = false;
    state_ = State::None;
    next_ = 0;
    arrived_ = complete_ = holding_ = carInvulnerable_ = false;
    lastCarAt_ = -1;
    carSpeed_ = 0.0f;
    chaseCount_ = 0;
    slots_.clear();
    chasersReleased_ = false;
    regionsAt_ = noRegionTold_ = nextChase_ = 0;
    regions_.clear();
}

}  // namespace campaign::rails
