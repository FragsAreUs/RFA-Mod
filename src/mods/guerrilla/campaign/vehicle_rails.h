// Guerrilla's vehicle rails ("vrail": shared_vrail_patrol_data and shared_vrail_spawn_data; RM addresses), step 10b:
// a driver squad in its car on PATROL orders along an object_patrol (Armageddon's own patrol driving), held at the
// route's start until the player and his followers are aboard, stopped at the drop-off (the route's last point) until
// he is out, with EDF chasers sent from the flagged spawn regions along the way. Riding shotgun's (riding_shotgun.cpp);
// general, so that the missions' rails (Walker, Martian Ranger; Highway To Hell) can use it later.
#pragma once
#include "campaign.h"
#include "attack_squads.h"
#include <windows.h>
#include <string>
#include <vector>

namespace campaign::rails {

// One chase_vehicle_data of a row: its squad, its vehicle group, its respawn delay.
struct ChaseVehicle {
    std::string squad, group;
    int respawnMs = 0;
};

// vehicle_rail_data.xtbl's row (vehicle_rail_definition::load RM 0x78AA20).
struct Definition {
    std::string name;
    int chaseCount = 0;               // ChaseCount, held to 0..12
    bool spawnBoth = false, spawnBack = false;  // spawn_front (default on) and spawn_behind (default off)
    std::vector<ChaseVehicle> chase;  // chase_vehicle_list: 1 to 12
    std::string playerVehicle;        // player_vehicle: the car's vehicle group
    std::string driverSquad;          // driver_spawn_group: the driver's squad_def
};

void Init();       // the table (vrail_data_system_init RM 0x7A31D0)
void LevelInit();  // no spawn region flagged
const Definition* FindDefinition(const std::string& name);

// The script words vrail_set_spawn_region / vrail_clear_spawn_region (RM 0xB27C20 / 0xB27C70): a spawn region's vrail
// flag (Guerrilla's object_spawn_region +0xE8 bit 4), which the chasers come from.
void SetSpawnRegion(unsigned region, bool on);

// A point of a rail: its navpoint, where it is, its speed limit (0 none; Armageddon's patrol driving reads it itself).
struct Point {
    unsigned navpoint = 0xFFFFFFFF;
    Vector at{};
    float speed = 0.0f;
};

// shared_vrail_patrol_data's states (vrail_get_patrol_state RM 0x75BE00).
enum class State { None = -1, Wait = 0, Patrol, GoingToDropOff, CompleteWait, Complete, Failed };
const char* StateName(State state);

// One rail (riding shotgun's; a mission's later).
class Rail {
public:
    // spawn_squad (RM 0x7B31F0): the definition's driver squad and car (its player_vehicle group) at a place (the layer's
    // VRail Spawn dummy: op x y z, then right, up, forward), PATROL orders on the patrol. Made, Wait (try again next
    // frame) or Failed (why says).
    attack_squads::Made SpawnDriver(const Definition& def, unsigned patrol, const float* op, const std::vector<Point>& route, const char* who,
                                    std::string& why);
    // object_setup's rest (RM 0x7B6D20): once the driver sits in his car, the rail set up (vrail_init 0x78A500 and the
    // chasers' 0x79B920): his flags, the car's hit points (Vehicle_hit_points, 0 none), the player's gun seat. False
    // while not yet.
    bool Setup(int vehicleHitPoints);
    // shared_vrail_patrol_data::do_frame (RM 0x79B610) and the chasers' (do_frame_spawn_new 0x7B44D0, each slot's
    // reinforcement_squad::do_frame): the state now.
    State Frame();
    // The end (activity_end_common RM 0x7AEC50): the hold let go, the chasers let go, the driver's flags cleared and his
    // squad let go with its car (npc::start_active_despawn MEDIUM).
    void Release();

    bool Running() const { return def_ != nullptr; }
    State GetState() const { return state_; }
    DWORD Squad() const { return squad_.squad; }
    DWORD Car() const { return car_; }
    DWORD Driver() const { return driver_; }
    const std::vector<Point>& Route() const { return route_; }
    Vector DropOff() const { return route_.empty() ? Vector{} : route_.back().at; }
    // The car within this (across) of the route's start: the driver has come (riding shotgun's WAIT_JORGE: 15 m).
    bool CarNearStart(float within) const;
    // The car's speed (m/s, from its moves between frames).
    float CarSpeed() const { return carSpeed_; }
    // The player sits in the car.
    bool PlayerAboard() const;
    // Riding shotgun's car invulnerable until the player boards (spawn_squad's m_invulnerable; vehicle_set_invulnerable).
    void SetCarInvulnerable(bool on);
    // vrail_chase_vehicle_count (RM 0xB21920 → 0x78ADB0): the chase slots, 0..12.
    void SetChaseCount(int count);

private:
    struct Slot {
        attack_squads::Squad squad{};
        bool live = false;
        int goneAt = -1;  // when its last squad was done (-1: never sent: it may come at once)
    };
    void Hold(bool hold);
    void ChaseFrame(int now, BYTE* player);
    void SpawnChaser(size_t slot, int now, BYTE* player);
    void HandToChaseDriver(attack_squads::Squad& squad, const std::vector<BYTE*>& members, BYTE* player);
    void ReleaseChasers(const char* why);
    void Clear();

    const Definition* def_ = nullptr;
    std::string who_;
    unsigned patrol_ = 0xFFFFFFFF;
    std::vector<Point> route_;
    attack_squads::Squad squad_{};
    DWORD driver_ = 0xFFFFFFFF, car_ = 0xFFFFFFFF;
    bool setUp_ = false;
    State state_ = State::None;
    size_t next_ = 0;            // the route point the car drives to next (its progress)
    bool arrived_ = false;       // the car came to the route's start (WAIT holds it there)
    bool complete_ = false;      // vrail_complete: at the drop-off
    bool holding_ = false;
    bool carInvulnerable_ = false;
    Vector lastCar_{};
    int lastCarAt_ = -1;
    float carSpeed_ = 0.0f;
    int chaseCount_ = 0;
    std::vector<Slot> slots_;
    bool chasersReleased_ = false;
    int regionsAt_ = 0;          // build_spawn_region_info's 2 s
    int noRegionTold_ = 0;
    int nextChase_ = 0;          // ours: members on foot sent at the player again
    std::vector<std::pair<unsigned, size_t>> regions_;  // the flagged regions within reach of the route, and their nearest point
};

}  // namespace campaign::rails
