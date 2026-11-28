// Guerrilla's roadblocks (object_roadblock_node; RM addresses), step 9e. [RM, A]
//
// Guerrilla's (roadblock_spawn 0xABA9A0 → spawn_roadblock_dynamic 0xABA590):
// - the road: the closest within 60 m of the node (object_road_get_closest_road 0xA68E00): its point C, the distance
//   along it d, its tangent F (flat, unit), R = (F.z, 0, -F.x), its width (build_road_data 0xA6ADE0). The block stands
//   at C. With the node's use_object_orient its R and F are the node's own; else the road's, turned so that F faces the
//   player (reverse: dot(player - C, F) < 0).
// - each piece at C + R x + F z of its roadblock_formation.xtbl / roadblock_types.xtbl offsets, on the ground, turned
//   about up by its offset_rotation: the formation's barricades (place_barricades 0xAB4360 → create_barricade 0xA633D0:
//   a mover of edfbarricade_vehicle_a.rfgchunkx, destroy_on_stream and no_save; its two cover nodes Armageddon has no
//   class for), its turrets (place_turrets 0xA3DFC0: turret spawn nodes, rotation_limit 90), a guard node 1.5 m behind
//   each barricade (place_guard_nodes 0xA3DAA0), the row's squads (place_single_squad_spawn 0xA6AF60: ROADBLOCK orders
//   for one that stays in its vehicle, else DEFEND, on the block); the road blocked at round(d) for traffic (4 at most a
//   road).
// - do_frame (0xA92EF0): the player within 50 m and past the block (dot(player - C, F) <= 0): release_squads 0xA6A7B0,
//   ATTACK orders on the player for those that may pursue.
// - cleanup_roadblock (0xA6AAB0): the pieces taken away, a barricade only once the player is 20 m off and either 100 m
//   off or not looking at it (else tried again 1-3 s later), the road unblocked.
// Armageddon has no roadblock code left but the AI's roadblock_goal (whose planner rules are gone) and its roads' block
// fields (+0xBD count, +0xBE indices, read by traffic's destination pick 0x4B2BD0 and the route stage 0x5C87B0, written
// by nothing). So here, with Armageddon's own calls: the closest road (0x7F6E50), its tangent (0x7F5960) and width
// (0x7F5C10); the ground (0x7748E0); a mover from a chunk (object_mover_create_from_chunk 0x8DAB30, the chunk by name
// 0x6AC740: the world build loads it with the node's zone), marked as a spawn makes it (0x6193E0) and no_save; a turret as
// a turret spawn node makes one (0x801460's steps: turret_info 0x83A6D0, props 0x831CF0, rotation_limit 0x4ED070,
// world::create<turret> 0x610F40, 0x6193E0, the props freed 0x694580); the guard nodes as a run-time post of
// guerrilla_people's guards (GuerrillaPeople_AddGuardPost); the squads as the campaign sends its own (attack_squads:
// DEFEND on the centre barricade for every one, Armageddon's ROADBLOCK orders planning nothing); the road's block fields
// written as Guerrilla's road_block_road did. The release: each member that may pursue told the player is its enemy and
// sent at him (as the alert orders are), its vehicle chased at him (GuerrillaVehicles_ChaseWithin).
// break_or_rejoin_road: the trigger region's place from road_regions.txt (the world build doesn't place them), then
// Armageddon's own break / rejoin at a point (0x7F6830 / 0x7F68A0: the closest road within 30 m, both ways).
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "roadblocks.h"
#include "attack_squads.h"
#include "tables.h"
#include "people/people_api.h"
#include "vehicles/vehicles_api.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace campaign::roadblocks {
namespace {

constexpr unsigned kNone = 0xFFFFFFFF;
// Guerrilla's: the road within 60 m, released within 50 m, a guard node 1.5 m behind its barricade, turrets turning 90°;
// a barricade taken away once the player is 20 m off and 100 m off or not looking (1-3 s between tries).
constexpr float kRoadReach = 60.0f, kReleaseReach = 50.0f, kGuardBack = 1.5f, kTurretTurn = 90.0f;
constexpr float kCleanLeast = 20.0f, kCleanSure = 100.0f;
constexpr int kMostBlocks = 4;  // a road's road_blocks
constexpr float kDegrees = 0.0174533f;
const char* const kBarricadeChunks[] = {"EDFbarricade_vehicle_a", "EDFbarricade_vehicle_a.rfgchunkx", "edfbarricade_vehicle_a.rfgchunkx"};
// Armageddon's orders (0x110212C): Defend 2.
constexpr int kDefendOrders = 2;
// objective_highlight_remove (0x914D20).
auto const HighlightRemove = reinterpret_cast<void(__cdecl*)(unsigned handle)>(0x914D20);

void* const kWorld = reinterpret_cast<void*>(0x1870630);
// The roads: the closest (as hud\gps.cpp's), its tangent and width at a distance along it, its block fields.
using ClosestRoadLongFn = BYTE*(__cdecl*)(const float* where, bool special, float* point, float* distance, float within, bool unknown,
                                          DWORD a, DWORD b, bool other);
auto const ClosestRoadLong = reinterpret_cast<ClosestRoadLongFn>(0x7F6E50);
auto const RoadTangent = reinterpret_cast<void(__fastcall*)(BYTE* road, void*, float* out, float distance)>(0x7F5960);
auto const RoadBlockedAt = reinterpret_cast<bool(__fastcall*)(BYTE* road, void*, int index)>(0x7F6600);
constexpr DWORD kRoadBlocks = 0xBD, kRoadBlockList = 0xBE;
auto const BreakRoadAt = reinterpret_cast<void(__cdecl*)(const float* where)>(0x7F6830);
auto const RejoinRoadAt = reinterpret_cast<void(__cdecl*)(const float* where)>(0x7F68A0);
// The ground's height under (x, z), from the top (hud\gps.cpp's).
using GroundHeightFn = bool(__cdecl*)(float* height, float x, float z, float* normal, bool upward);
auto const GroundHeight = reinterpret_cast<GroundHeightFn>(0x7748E0);
// A mover from a chunk: the chunk by name (null while it isn't loaded), the mover, marked as a spawn's.
struct MoverParams {
    const char* props;
    const char* gameplayProps;
    DWORD parent;
};
auto const ChunkByName = reinterpret_cast<void*(__cdecl*)(const char* name)>(0x6AC740);
auto const MoverFromChunk = reinterpret_cast<BYTE*(__cdecl*)(const float* where, const float* orientation, void* chunk, const MoverParams* params)>(0x8DAB30);
auto const MarkSpawned = reinterpret_cast<void(__fastcall*)(BYTE* object, void*)>(0x6193E0);
constexpr DWORD kObjectFlags = 0x54, kNoSave = 0x20;
// A turret, as a turret spawn node makes one (0x801460).
auto const TurretInfo = reinterpret_cast<void*(__cdecl*)(const char* name)>(0x83A6D0);
using TurretPropsFn = void(__fastcall*)(BYTE* props, void*, void* info, const float* where, const float* orientation, int a, int b);
auto const TurretProps = reinterpret_cast<TurretPropsFn>(0x831CF0);
auto const SetFloatProp = reinterpret_cast<void(__fastcall*)(BYTE* props, void*, void* prop, const float* value)>(0x4ED070);
void* const kRotationLimitProp = reinterpret_cast<void*>(0x2107628);
auto const CreateTurret = reinterpret_cast<BYTE*(__fastcall*)(void* world, void*, BYTE* props, DWORD parent)>(0x610F40);
auto const FreeProps = reinterpret_cast<void(__fastcall*)(BYTE* props, void*)>(0x694580);
auto const DestroyObject = reinterpret_cast<bool(__fastcall*)(void* world, void*, BYTE* object, bool flag)>(0x6D5450);
auto const InView = reinterpret_cast<bool(__cdecl*)(const float* centre, float radius)>(0x768400);
// The alert orders' way to send a member at the player: its perception told he's the enemy, the AI's go-to.
using GoHostileFn = void*(__fastcall*)(BYTE* perception, void*, BYTE* target, bool alert);
auto const GoHostile = reinterpret_cast<GoHostileFn>(0x46DB30);
using GoToFn = int(__fastcall*)(BYTE* ai, void*, const float* place, int movement, int stance, int priority, DWORD cellLow, DWORD cellHigh, bool flag);
auto const GoTo = reinterpret_cast<GoToFn>(0x431C20);
constexpr DWORD kHandle = 0x68, kNpcAi = 0x174C, kPerception = 0x14;
constexpr int kRun = 2, kStanding = 0, kLowPriority = 0;
constexpr float kChaseGiveUp = 325.0f;  // attack_squads::kTooFar: as the continuous attacks' cars chase

float Dot2(float ax, float az, float bx, float bz) { return ax * bx + az * bz; }

// ---- The tables

struct Piece {
    float x = 0, z = 0, rotation = 0;  // offsets (metres, the road's R and F) and the turn (radians)
    std::string type;                  // a turret's turret_type
};
struct SquadData {
    std::string squad, group;          // squad_def, vehicle_type ("" on foot)
    float x = 0, z = 0, rotation = 0;
    bool stayInVehicle = false, allowPursuit = false;
};
struct Formation {
    std::string name;
    std::vector<Piece> barricades, turrets;
};
struct Type {
    std::string name, pattern;
    std::vector<SquadData> squads;
};
std::vector<Formation> g_formations;
std::vector<Type> g_types;
std::unordered_map<unsigned, Vector> g_regions;  // road_regions.txt: a trigger region's place

const Formation* FindFormation(const std::string& name) {
    for (const Formation& f : g_formations)
        if (_stricmp(f.name.c_str(), name.c_str()) == 0) return &f;
    return nullptr;
}
const Type* FindType(const std::string& name) {
    for (const Type& t : g_types)
        if (_stricmp(t.name.c_str(), name.c_str()) == 0) return &t;
    return nullptr;
}

// ---- The nodes and their blocks

struct Node {
    unsigned handle = kNone;
    std::string type;
    bool ownOrient = false;
    float op[12] = {};
};

struct Block {
    unsigned node = kNone;
    bool active = false, released = false;
    Vector centre{};
    float rx = 1, rz = 0, fx = 0, fz = 1;  // its frame (F faces the player at the spawn)
    float reachFx = 0, reachFz = 1;        // the road's F (with the reverse) for the release's test
    std::vector<unsigned> barricades, turrets;
    std::vector<attack_squads::Squad> squads;
    std::vector<bool> pursue;
    BYTE* road = nullptr;                  // the road blocked, and where
    int roadIndex = -1;
};

std::vector<Node> g_nodes;
std::vector<Block> g_blocks;
// Barricades waiting to be taken away (cleanup_roadblock's Roadblock_clean_up_list): their handle and next try.
struct Leaving {
    unsigned handle;
    int nextTry;
};
std::vector<Leaving> g_leaving;

Node* FindNode(unsigned handle) {
    for (Node& n : g_nodes)
        if (n.handle == handle) return &n;
    return nullptr;
}
Block* FindBlock(unsigned node) {
    for (Block& b : g_blocks)
        if (b.node == node) return &b;
    return nullptr;
}

DWORD HandleOf(const BYTE* object) { return object ? *reinterpret_cast<const DWORD*>(object + kHandle) : kNone; }

// A place on the ground (the ground under it from 50 m up; as it is where there's none).
Vector OnGround(float x, float y, float z) {
    float height = y + 50.0f;
    float normal[3];
    if (GroundHeight(&height, x, z, normal, false) && fabsf(height - y) < 50.0f) return Vector{x, height, z};
    return Vector{x, y, z};
}

// The frame turned about up by a: rows right, up, forward.
void Turned(float rx, float rz, float fx, float fz, float a, float* m) {
    const float c = cosf(a), s = sinf(a);
    const float nfx = fx * c + rx * s, nfz = fz * c + rz * s;
    const float nrx = rx * c - fx * s, nrz = rz * c - fz * s;
    const float values[9] = {nrx, 0, nrz, 0, 1, 0, nfx, 0, nfz};
    memcpy(m, values, sizeof(values));
}

void* BarricadeChunk() {
    for (const char* name : kBarricadeChunks)
        if (void* chunk = ChunkByName(name)) return chunk;
    return nullptr;
}

unsigned MakeBarricade(const Vector& at, const float* m) {
    void* chunk = BarricadeChunk();
    if (!chunk) {
        RFA_LOG_FIRST(4, "Roadblocks: the barricade's chunk (EDFbarricade_vehicle_a) isn't loaded here: no barricade (build the world again)");
        return kNone;
    }
    const MoverParams params{nullptr, nullptr, kNone};
    BYTE* mover = MoverFromChunk(&at.x, m, chunk, &params);
    if (!mover) return kNone;
    MarkSpawned(mover, nullptr);
    mover[kObjectFlags] |= kNoSave;
    return HandleOf(mover);
}

unsigned MakeTurret(const std::string& type, const Vector& at, const float* m) {
    void* info = TurretInfo(("rfg_" + type).c_str());
    if (!info) info = TurretInfo(type.c_str());
    if (!info) {
        RFA_LOG_FIRST(4, "Roadblocks: no turret %s in the game's turrets.xtbl (build the vehicles again)", type.c_str());
        return kNone;
    }
    alignas(16) BYTE props[256] = {};
    TurretProps(props, nullptr, info, &at.x, m, -1, -1);
    SetFloatProp(props, nullptr, kRotationLimitProp, &kTurretTurn);
    BYTE* turret = CreateTurret(kWorld, nullptr, props, kNone);
    FreeProps(props, nullptr);
    if (!turret) return kNone;
    MarkSpawned(turret, nullptr);
    return HandleOf(turret);
}

void RemoveObjectNow(unsigned handle) {
    if (BYTE* object = static_cast<BYTE*>(ObjectFromHandle(handle))) DestroyObject(kWorld, nullptr, object, false);
}

// Blocked for traffic at round(d), as road_block_road did (4 a road at most).
void BlockRoad(Block& b, BYTE* road, float distance) {
    const int index = static_cast<int>(floorf(distance + 0.5f));
    BYTE& count = road[kRoadBlocks];
    if (count >= kMostBlocks || RoadBlockedAt(road, nullptr, index)) return;
    road[kRoadBlockList + count] = static_cast<BYTE>(index);
    ++count;
    b.road = road;
    b.roadIndex = index;
}

void UnblockRoad(Block& b) {
    if (!b.road || b.roadIndex < 0) return;
    BYTE& count = b.road[kRoadBlocks];
    for (int i = 0; i < count && i < kMostBlocks; ++i)
        if (b.road[kRoadBlockList + i] == static_cast<BYTE>(b.roadIndex)) {
            for (int j = i; j + 1 < count && j + 1 < kMostBlocks; ++j) b.road[kRoadBlockList + j] = b.road[kRoadBlockList + j + 1];
            --count;
            break;
        }
    b.road = nullptr;
    b.roadIndex = -1;
}

// release_squads (0xA6A7B0): those that may pursue sent at the player.
void Release(Block& b, BYTE* player) {
    b.released = true;
    const Vector at = PositionOf(player);
    for (size_t i = 0; i < b.squads.size(); ++i) {
        if (!b.pursue[i]) continue;
        attack_squads::Squad& squad = b.squads[i];
        const std::vector<BYTE*> members = attack_squads::Members(squad.squad);
        for (BYTE* member : members) {
            BYTE* ai = *reinterpret_cast<BYTE**>(member + kNpcAi);
            if (!ai) continue;
            GoHostile(ai + kPerception, nullptr, player, true);
            GoTo(ai, nullptr, &at.x, kRun, kStanding, kLowPriority, kNone, kNone, false);
        }
        squad.target = HandleOf(player);
        const DWORD vehicle = attack_squads::VehicleOf(squad, members);
        if (vehicle != kNone) GuerrillaVehicles_ChaseWithin(vehicle, HandleOf(player), kChaseGiveUp);
    }
    rfa::LogDetail("Roadblocks: node %08X: the player is past it: its pursuing squads sent at him", b.node);
}

}  // namespace

void Init() {
    std::vector<tables::Element> rows;
    if (tables::Load("roadblock_formation", rows))
        for (const tables::Element& row : rows) {
            Formation f;
            f.name = row.Text("Name");
            if (const tables::Element* grid = row.Child("barricade_pos_grid"))
                for (const tables::Element* p : grid->Children("barricade_pos_info"))
                    f.barricades.push_back({p->Number("offset_x", 0.0f), p->Number("offset_z", 0.0f), p->Number("offset_rotation", 0.0f) * kDegrees, ""});
            if (const tables::Element* grid = row.Child("turret_pos_grid"))
                for (const tables::Element* p : grid->Children("turret_pos_info"))
                    f.turrets.push_back({p->Number("offset_x", 0.0f), p->Number("offset_z", 0.0f), p->Number("offset_rotation", 0.0f) * kDegrees, p->Text("turret_type")});
            g_formations.push_back(f);
        }
    rows.clear();
    if (tables::Load("roadblock_types", rows))
        for (const tables::Element& row : rows) {
            Type t;
            t.name = row.Text("Name");
            t.pattern = row.Text("barrier_pattern");
            if (const tables::Element* grid = row.Child("squad_grid"))
                for (const tables::Element* s : grid->Children("squad_data")) {
                    SquadData d;
                    d.squad = s->Text("squad_def");
                    d.group = s->Text("vehicle_type");
                    d.x = s->Number("offset_x", 0.0f);
                    d.z = s->Number("offset_z", 0.0f);
                    d.rotation = s->Number("offset_rotation", 0.0f) * kDegrees;
                    d.stayInVehicle = s->Flag("stay_in_vehicle");
                    d.allowPursuit = s->Flag("allow_pursuit");
                    if (!d.squad.empty()) t.squads.push_back(d);
                }
            g_types.push_back(t);
        }
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\road_regions.txt");
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string word, handle;
        Vector at{};
        if (!(in >> word) || word != "region" || !(in >> handle >> at.x >> at.y >> at.z)) continue;
        g_regions[static_cast<unsigned>(strtoul(handle.c_str(), nullptr, 16))] = at;
    }
    // roadblocks.txt (the world build's, format 17): every activity layer's roadblock nodes, "roadblock <set> <node>
    // <roadblock_type, spaces as _> <use_object_orient 0/1> <op>" (riding shotgun's je_rs_03 and je_rs_06 spawn theirs
    // by script; house arrest's are also in house_arrest.txt).
    std::ifstream nodes(rfa::RootDir() + L"\\mods\\guerrilla_world\\roadblocks.txt");
    for (std::string line; std::getline(nodes, line);) {
        std::istringstream in(line);
        std::string word, set, handle, type;
        int own = 0;
        float op[12];
        if (!(in >> word) || word != "roadblock" || !(in >> set >> handle >> type >> own)) continue;
        bool read = true;
        for (float& f : op) read = read && static_cast<bool>(in >> f);
        if (!read) continue;
        for (char& c : type)
            if (c == '_') c = ' ';
        AddNode(static_cast<unsigned>(strtoul(handle.c_str(), nullptr, 16)), type, own != 0, op);
    }
    rfa::LogDetail("Roadblocks: %u roadblock_types.xtbl rows, %u formations, %u road regions, %u roadblock nodes", static_cast<unsigned>(g_types.size()),
                   static_cast<unsigned>(g_formations.size()), static_cast<unsigned>(g_regions.size()), static_cast<unsigned>(g_nodes.size()));
}

void LevelInit() {
    // Their objects went with the old level; the roads were made again.
    g_blocks.clear();
    g_leaving.clear();
}

void AddNode(unsigned node, const std::string& type, bool ownOrient, const float* op) {
    if (FindNode(node)) return;
    Node n;
    n.handle = node;
    n.type = type;
    n.ownOrient = ownOrient;
    memcpy(n.op, op, sizeof(n.op));
    g_nodes.push_back(n);
}

bool Spawn(unsigned handle) {
    if (Block* up = FindBlock(handle); up && up->active) return true;  // roadblock_spawn: already active
    const Node* node = FindNode(handle);
    const Type* type = node ? FindType(node->type) : nullptr;
    const Formation* formation = type ? FindFormation(type->pattern) : nullptr;
    if (!node || !type) {
        rfa::Log("Roadblocks: no roadblock node %08X (or its roadblock_types.xtbl row) known", handle);
        return false;
    }
    void* player = Player();
    // build_road_data: the closest road within 60 m.
    float point[3] = {}, distance = 0.0f;
    BYTE* road = ClosestRoadLong(node->op, false, point, &distance, kRoadReach, false, 0, 0, false);
    if (!road) {
        rfa::Log("Roadblocks: node %08X has no road within %.0f m", handle, kRoadReach);
        return false;
    }
    float tangent[3] = {0, 0, 1};
    RoadTangent(road, nullptr, tangent, distance);
    float length = sqrtf(tangent[0] * tangent[0] + tangent[2] * tangent[2]);
    float fx = length > 0.001f ? tangent[0] / length : 0.0f, fz = length > 0.001f ? tangent[2] / length : 1.0f;
    float rx = fz, rz = -fx;
    Block b;
    b.node = handle;
    b.centre = Vector{point[0], point[1], point[2]};
    if (player) {
        const Vector at = PositionOf(player);
        if (Dot2(at.x - b.centre.x, at.z - b.centre.z, fx, fz) < 0.0f) {  // reverse: F faces the player
            fx = -fx, fz = -fz, rx = -rx, rz = -rz;
        }
    }
    b.reachFx = fx, b.reachFz = fz;
    if (node->ownOrient) {  // use_object_orient: the node's own rows
        rx = node->op[3], rz = node->op[5];
        fx = node->op[9], fz = node->op[11];
    }
    b.rx = rx, b.rz = rz, b.fx = fx, b.fz = fz;
    auto placeAt = [&](float ox, float oz) { return OnGround(b.centre.x + rx * ox + fx * oz, b.centre.y, b.centre.z + rz * ox + fz * oz); };
    float m[9];
    // The barricades, and a guard node 1.5 m behind each.
    std::vector<float> guards;
    if (formation) {
        for (const Piece& p : formation->barricades) {
            const Vector at = placeAt(p.x, p.z);
            Turned(rx, rz, fx, fz, p.rotation, m);
            const unsigned barricade = MakeBarricade(at, m);
            if (barricade != kNone) b.barricades.push_back(barricade);
            const Vector guard = OnGround(at.x - m[6] * kGuardBack, at.y, at.z - m[8] * kGuardBack);
            guards.insert(guards.end(), {guard.x, guard.y, guard.z, m[6], m[8], 0.0f, 0.0f, 0.0f});
        }
        for (const Piece& p : formation->turrets) {
            const Vector at = placeAt(p.x, p.z);
            Turned(rx, rz, fx, fz, p.rotation, m);
            const unsigned turret = MakeTurret(p.type, at, m);
            if (turret != kNone) b.turrets.push_back(turret);
        }
    } else {
        rfa::Log("Roadblocks: %s's barrier pattern %s isn't in roadblock_formation.xtbl: no barricades or turrets", type->name.c_str(), type->pattern.c_str());
    }
    if (!guards.empty()) GuerrillaPeople_AddGuardPost(handle, guards.data(), static_cast<int>(guards.size() / 8));
    // The squads: DEFEND on the block's centre barricade (Guerrilla's on its box).
    const unsigned centre = b.barricades.empty() ? kNone : b.barricades.front();
    for (const SquadData& s : type->squads) {
        attack_squads::Order order;
        order.squad = s.squad;
        order.group = s.group;
        order.place = placeAt(s.x, s.z);
        Turned(rx, rz, fx, fz, s.rotation, m);
        order.orientation = m;
        order.orders = kDefendOrders;
        order.target = centre;
        order.atPlace = centre == kNone;
        // Guerrilla's roadblock squads are ordinary squads (place_single_squad_spawn: no force_spawn): their people come
        // once the player is near (Armageddon's squads within 120-150 m) and those on foot go again past 150 m; the
        // squads, barricades and turrets are all up at once.
        order.forceSpawn = false;
        order.who = "a roadblock";
        attack_squads::Squad squad;
        std::string why;
        if (attack_squads::Make(order, squad, why) != attack_squads::Made::Made) {
            rfa::LogDetail("Roadblocks: node %08X: %s not made (%s)", handle, s.squad.c_str(), why.empty() ? "the game made none" : why.c_str());
            continue;
        }
        if (s.group.empty() && !guards.empty()) GuerrillaPeople_GuardPostSquad(squad.squad, handle);
        b.squads.push_back(squad);
        b.pursue.push_back(s.allowPursuit);
    }
    BlockRoad(b, road, distance);
    b.active = true;
    rfa::LogDetail("Roadblocks: node %08X (%s, %s) up at (%.0f, %.0f, %.0f): %u barricades, %u turrets, %u squads, the road blocked at point %d",
                   handle, type->name.c_str(), type->pattern.c_str(), b.centre.x, b.centre.y, b.centre.z, static_cast<unsigned>(b.barricades.size()),
                   static_cast<unsigned>(b.turrets.size()), static_cast<unsigned>(b.squads.size()), b.roadIndex);
    if (Block* old = FindBlock(handle)) *old = b;
    else g_blocks.push_back(b);
    return true;
}

void Cleanup(unsigned handle) {
    Block* b = FindBlock(handle);
    if (!b || !b->active) return;
    if (!b->barricades.empty()) HighlightRemove(b->barricades.front());  // a script's highlight of the node (HighlightObject)
    for (attack_squads::Squad& squad : b->squads)
        if (squad.squad != kNone) attack_squads::LetGo(squad);
    for (unsigned turret : b->turrets) RemoveObjectNow(turret);
    for (unsigned barricade : b->barricades) g_leaving.push_back({barricade, 0});
    GuerrillaPeople_RemoveGuardPost(handle);
    UnblockRoad(*b);
    rfa::LogDetail("Roadblocks: node %08X cleaned up", handle);
    *b = Block{};
}

unsigned HighlightObject(unsigned handle) {
    const Block* b = FindBlock(handle);
    return b && b->active && !b->barricades.empty() ? b->barricades.front() : handle;
}

void CleanupAll() {
    std::vector<unsigned> up;
    for (const Block& b : g_blocks)
        if (b.active) up.push_back(b.node);
    for (unsigned node : up) Cleanup(node);
}

bool BreakOrRejoinRoad(unsigned region, bool breakIt) {
    const auto found = g_regions.find(region);
    if (found == g_regions.end()) {
        rfa::Log("Roadblocks: break_or_rejoin_road: no trigger region %08X in road_regions.txt (build the world again)", region);
        return false;
    }
    if (breakIt) BreakRoadAt(&found->second.x);
    else RejoinRoadAt(&found->second.x);
    rfa::LogDetail("Roadblocks: the road at trigger region %08X %s", region, breakIt ? "broken" : "rejoined");
    return true;
}

void Frame() {
    BYTE* player = static_cast<BYTE*>(Player());
    if (!player) return;
    const Vector at = PositionOf(player);
    const int now = GameTime();
    // do_frame: released once the player is within 50 m and past the block.
    for (Block& b : g_blocks) {
        if (!b.active || b.released) continue;
        const float dx = at.x - b.centre.x, dz = at.z - b.centre.z;
        if (dx * dx + dz * dz + (at.y - b.centre.y) * (at.y - b.centre.y) >= kReleaseReach * kReleaseReach) continue;
        const float length = sqrtf(dx * dx + dz * dz);
        if (length > 0.001f && Dot2(dx / length, dz / length, b.reachFx, b.reachFz) <= 0.0f) Release(b, player);
    }
    // cleanup_roadblock's barricades: once the player is 20 m off and 100 m off or not looking.
    for (size_t i = 0; i < g_leaving.size();) {
        Leaving& l = g_leaving[i];
        BYTE* barricade = static_cast<BYTE*>(ObjectFromHandle(l.handle));
        if (!barricade) {
            g_leaving.erase(g_leaving.begin() + static_cast<long>(i));
            continue;
        }
        if (now < l.nextTry) {
            ++i;
            continue;
        }
        const Vector where = PositionOf(barricade);
        const float dx = at.x - where.x, dy = at.y - where.y, dz = at.z - where.z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 >= kCleanLeast * kCleanLeast && (d2 >= kCleanSure * kCleanSure || !InView(&where.x, 3.0f))) {
            DestroyObject(kWorld, nullptr, barricade, false);
            g_leaving.erase(g_leaving.begin() + static_cast<long>(i));
            continue;
        }
        l.nextTry = now + 1000 + rand() % 2001;
        ++i;
    }
}

}  // namespace campaign::roadblocks
