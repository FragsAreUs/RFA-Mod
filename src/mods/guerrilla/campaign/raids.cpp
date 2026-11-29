// Guerrilla's raids (activity_raid_data with defensive_raid_data, mode RaidDefend "EDF ASSAULT", and offensive_raid_data,
// mode RaidAttack "GUERRILLA RAID"; RM addresses), steps 11a and 11b.
//
// Guerrilla's (V; the research: step11-research-raids-guerrilla.md in the shared notes):
// - The table (load_raid_data 0x79B140): raid_data.xtbl's rows (base_raid_definition_data::load 0x789BA0): the
//   activity.xtbl row, raid_start_delay, DefendingTeamName (Guerilla: an EDF Assault), disable_grenades, the radio lines,
//   RaidRadius, safe_demolition_distance, explosive_type / explosive_delay, SquadList {SquadType, SpawnDelay,
//   VehicleType, required_spawn}, attacker_ai_props / defender_ai_props standard_min / max, the rewards, intro_lines.
// - The nodes (object_raid_node: raid_type; completed in the save), most in pairs ~2 m apart: the level_2 row on the
//   parent, level_1 on its child. Easy/Normal and the campaign not done: level_1; else level_2. The targets: the zone
//   scripts' raid_register_object(node, [building]) (All_raid_targets; a node's raid children get them too).
// - EDF Assault: offered by the natural spawner (activity_spawn.xtbl's Raid Defend entries) at a defensive node 150-400 m
//   away whose district isn't liberated (alert below orange, not completed); the StartRadioLine at initialize. 120 s to
//   step inside RaidRadius (the GPS target keeps it alive), else killed with no loss. NPC damage is off while it waits.
// - Guerrilla Raid: an informant squad of 1-3 guerrillas (by morale) at the nearest of the 11 activity spawns when the
//   player is 80 m or more off; within 10 m his intro; the use key (action 16) on the spot starts it. The squad follows
//   the player and rides along (its vehicle lines). 120 s to reach the circle.
// - initialize (0x7B66B0): the node's targets (none: fail), the layer's largest box (none: fail), the table's squads and
//   the layer's, the demolition points; the layer's people made with no damage; the start line.
// - start (0x7AE870): the tip, the player-arrives line, the clock, damage on, the alert held.
// - RUNNING (0x7B82E0): the squads at their delays (a wave pulled in once no hostile is alive) with DEFEND on their side's
//   box; the count every 250-750 ms (both sides' states from the defenders alive: WITHDRAW below the side's min, ATTACK
//   above its max, else STANDARD; the script's set_raid_regions boxes); one squad of a side re-ordered every 5 s; the last
//   1-2 hostiles sent at the player; stragglers 30 s outside the circle without 20 m of progress die; leaving the circle
//   10 s while enemies remain: a loss; the referee: the target(s) destroyed (an attacker's win), or the other side dead
//   once every required squad has come.
// - The demolition (an offensive win with the building standing and more than one ally alive): a 10 s fuse, the
//   DemolitionRadioLine, people within safe_demolition_distance walk out, friendlies watch; the charges at the layer's
//   Demolition dummies, nearest the node first, explosive_delay apart; a cheer; 2 s after the last, the win.
// - The end (declare_winner 0x759390): a win: the tip, EDF control -30 and morale +15 (defensive) / +10 (offensive), the
//   node and its relatives and the layer's raid nodes completed, the district's Raid Defend entry completed; a loss: the
//   mission-complete screen (AC 1 / 9), replay = reload. The clean-up: every raid squad let go, the alert yellow after a
//   loss at green, green after a win.
//
// Here (Armageddon has none of it), with: attack_squads (DEFEND 2 on the boxes, ATTACK 3, Reorder for the side's box),
// the layer's people as Armageddon makes them from its squad spawn nodes (found by node, GuerrillaPeople_SquadsFromNodes),
// raids.txt (the world build's boxes, spawn regions with their teams, squad nodes, demolition dummies), the voices part's
// radio, followers for the informant's squad. Ours (I): NPC damage off while offered is the people's invulnerable flag
// (+0xB0 bit 6), so the player can't hurt them either until it starts; the walk-out goes to points on a ring at the safe
// distance + 10 m (Armageddon's nav cells aren't read: no exit-cell gate); the watch and cheer are our own (they stop, a
// cheer line call point), no planner actions (the user's choice). Not yet (11c): the scripts' extras; 11d: cover.
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "activity_base.h"
#include "attack_squads.h"
#include "campaign_api.h"
#include "difficulty.h"
#include "handle_kinds.h"
#include "hud/hud_api.h"
#include "liberation.h"
#include "marker_looks.h"
#include "messages.h"
#include "people/people_api.h"
#include "save.h"
#include "script_engine.h"
#include "script_words.h"
#include "tables.h"
#include "voices/voices_api.h"
#include "world_objects.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace campaign::activities {
namespace {

constexpr unsigned kNone = 0xFFFFFFFF;
// Guerrilla's numbers.
constexpr float kOfferLeast = 150.0f, kOfferMost = 400.0f;            // collect_spawn_objects
constexpr float kInformantLeast = 80.0f, kIntroReach = 10.0f;          // wait_do_frame_inactive / _active
// Ours: Guerrilla takes the nearest start that is streamed in (its object exists only then); here a start this near
// the player (inside the 3 x 3 zones round him), so the informant and his flare are made in a loaded zone.
constexpr float kInformantMost = 400.0f;
constexpr float kUseSquared = 1.5f;                                    // player_is_near_offensive_raid_start
constexpr int kGpsKeepMs = 5000;                                       // do_frame_player_wait: never under 5 s while the GPS target
constexpr int kOrdersEveryMs = 5000, kNpcEveryMs = 500, kFuseMs = 10000, kCelebrationMs = 2000, kLeaveMs = 10000;
constexpr int kStragglerMs = 30000;
constexpr float kStragglerProgress = 20.0f, kWatchBeyond = 100.0f;
constexpr int kPullInWaitMs = 2000;
constexpr size_t kMostStragglers = 5;
// Ours: the walk-out's ring (Guerrilla's exit cells just outside the safe distance; approach_raid_area_action adds 10 m).
constexpr float kExitBeyond = 10.0f;
constexpr int kExitPoints = 8;
// Armageddon's orders (0x110212C): Defend 2, Attack 3, Wait 10.
constexpr int kDefendOrders = 2, kAttackOrders = 3, kWaitOrders = 10;
// Teams (both games' numbers) and human_team_dispositions.
constexpr int kGuerrillas = 0, kEdf = 1, kCivilians = 2;
constexpr int kHostile = 0, kFriendly = 3;
// Objects.
void* const kWorld = reinterpret_cast<void*>(0x1870630);
constexpr DWORD kHandle = 0x68, kTeam = 0x13B4, kInVehicle = 0x1160, kHumanFlags = 0xB0, kNpcAi = 0x174C, kPerception = 0x14;
constexpr DWORD kInvulnerable = 1u << 6;
using CountFn = int(__fastcall*)(void* world, void* unused);
using AtFn = BYTE*(__fastcall*)(void* world, void* unused, int index);
auto const HumanCount = reinterpret_cast<CountFn>(0x43A860);
auto const HumanAt = reinterpret_cast<AtFn>(0x43A8B0);
auto const Disposition = reinterpret_cast<int(__cdecl*)(int team, int other)>(0x8A0460);
using GoHostileFn = void*(__fastcall*)(BYTE* perception, void*, BYTE* target, bool alert);
auto const GoHostile = reinterpret_cast<GoHostileFn>(0x46DB30);
using GoToFn = int(__fastcall*)(BYTE* ai, void*, const float* place, int movement, int stance, int priority, DWORD cellLow, DWORD cellHigh, bool flag);
auto const GoTo = reinterpret_cast<GoToFn>(0x431C20);
auto const StopMoving = reinterpret_cast<void(__fastcall*)(BYTE* ai, void* unused)>(0x4325B0);
constexpr int kRun = 2, kStanding = 0, kLowPriority = 0;
// A human killed outright (kill_regions.cpp's: a damage record, 0x42E960, given to the human damage 0x85E0C0 with -1).
auto const DamageInfoInit = reinterpret_cast<void(__thiscall*)(void* info)>(0x42E960);
auto const HumanDamage = reinterpret_cast<float(__cdecl*)(void* info)>(0x85E0C0);
// Explosions by name (kill_regions.cpp's).
using ExplosionLookupFn = const void*(__cdecl*)(const char* name);
using ExplosionCreateFn = void(__cdecl*)(const void* explosion, void* owner, void* hit, const Vector* at, const float* turn, const Vector* direction,
                                         const void* weapon, int a8, int a9);
auto const ExplosionLookup = reinterpret_cast<ExplosionLookupFn>(0x6EAE30);
auto const ExplosionCreate = reinterpret_cast<ExplosionCreateFn>(0x6E6930);
// The informant's flare (the activity marker, as riding shotgun's) and the use key.
auto const EffectNumber = reinterpret_cast<int(__cdecl*)(const char* name)>(0x4EF370);
using EffectsPlayFn = int(__cdecl*)(int effect, const float* where, const float* turn, bool looping, DWORD host, int hostTag, DWORD source,
                                    bool onCamera, DWORD unused1, DWORD unused2);
auto const EffectsPlay = reinterpret_cast<EffectsPlayFn>(0x4EB460);
auto const EffectObject = reinterpret_cast<BYTE*(__fastcall*)(void* world, void* unused, int handle)>(0x4D4360);
auto const StopEffect = reinterpret_cast<void(__fastcall*)(BYTE* effect, void* unused, int style)>(0x4F7AA0);
const char* const kFlareEffect = "rfg_gp_marker_target_a";
auto const UseAction = reinterpret_cast<int(__cdecl*)(int player)>(0x4E1B70);
auto const ButtonHeld = reinterpret_cast<bool(__cdecl*)(int action, int player)>(0x4E4800);
auto& g_localPlayer = *reinterpret_cast<const int*>(0x11C0580);
const float kIdentity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
// The map (get_icon_image_name: bitmaps 20 / 21).
const char* const kRaidPicture = "ui_map_icon_raid";
const char* const kDefendPicture = "ui_map_icon_raid_d";
// The console's commands (the other kinds').
using RegisterCommandFn = void*(__fastcall*)(void* command, void* unused, const char* name, const char* description, int type, void (*handler)());
auto const RegisterCommand = reinterpret_cast<RegisterCommandFn>(0xC7BD70);
using ParseArgumentsFn = void(__cdecl*)(int kinds, int flags);
auto const ParseArguments = reinterpret_cast<ParseArgumentsFn>(0xC7D570);
auto& g_commandRunning = *reinterpret_cast<int*>(0x28FF1C0);
auto const g_commandWord = reinterpret_cast<const char*>(0x28FF0B8);
using ConsolePrintFn = void(__cdecl*)(const char* format, ...);
auto const ConsolePrint = reinterpret_cast<ConsolePrintFn>(0xC7C440);
BYTE g_startCommand[32];
void StartCommand();

float Distance2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}
float Across2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz;
}
bool IsDead(void* object) {
    using IsDeadFn = bool(__thiscall*)(void* object);
    return reinterpret_cast<IsDeadFn>((*reinterpret_cast<void***>(object))[4])(object);
}
DWORD HandleOf(const void* object) { return object ? *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(object) + kHandle) : kNone; }
int TeamOf(const void* human) { return *reinterpret_cast<const int*>(static_cast<const BYTE*>(human) + kTeam); }
bool OnFoot(const void* human) { return *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(human) + kInVehicle) == kNone; }
BYTE* AiOf(BYTE* human) { return *reinterpret_cast<BYTE**>(human + kNpcAi); }
void SetNoDamage(BYTE* human, bool on) {
    DWORD& flags = *reinterpret_cast<DWORD*>(human + kHumanFlags);
    flags = on ? (flags | kInvulnerable) : (flags & ~kInvulnerable);
}
void KillHuman(BYTE* human) {
    alignas(8) BYTE damage[0x30];
    DamageInfoInit(damage);
    *reinterpret_cast<BYTE**>(damage + 0x0) = human;
    *reinterpret_cast<void**>(damage + 0x4) = nullptr;
    *reinterpret_cast<float*>(damage + 0x8) = -1.0f;
    *reinterpret_cast<int*>(damage + 0xC) = 0;
    HumanDamage(damage);
}
int TeamNamed(const std::string& name) {
    if (_stricmp(name.c_str(), "EDF") == 0) return kEdf;
    if (_stricmp(name.c_str(), "Guerilla") == 0 || _stricmp(name.c_str(), "Guerrilla") == 0) return kGuerrillas;
    if (_stricmp(name.c_str(), "Civilian") == 0) return kCivilians;
    if (_stricmp(name.c_str(), "Marauder") == 0) return 3;
    return -1;
}

// ---- The data

struct SquadRow {
    std::string squad, group;  // SquadType, VehicleType ("" on foot)
    int delayMs = 0;
    bool required = false;
};

// One raid_data.xtbl row.
struct Row {
    std::string name, baseData, startLine, demolitionLine, explosive;
    std::string introLine, vehicleLine, travelLine, introAnim;
    int startDelayMs = 120000;
    bool defensive = false, disableGrenades = false;
    float radius = 50.0f, safeDistance = 30.0f;
    int explosiveDelayMs = 250;
    std::vector<SquadRow> squads;
    int attackerMin = 0, attackerMax = 256, defenderMin = 0, defenderMax = 256;
    Rewards rewards;
};

struct Box {
    unsigned handle = kNone;
    Vector at{}, half{};
    float Volume() const { return half.x * half.y * half.z; }
};
struct Region {
    unsigned handle = kNone;
    int team = -1;
    bool vehicleOnly = false, npcOnly = false;
    Vector at{};
};
struct LayerSquad {
    unsigned node = kNone, parent = kNone;
    bool raidSpawn = false, handsOff = false;
    float prob = 1.0f;
    std::string squad;
};
struct Demolition {
    unsigned handle = kNone;
    float op[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1};
};
struct Layout {
    std::string set;
    std::vector<Box> boxes;
    std::vector<Region> regions;
    std::vector<LayerSquad> squads;
    std::vector<Demolition> demolitions;
};

struct RaidNode {
    const world::Object* node = nullptr;
    Row* row = nullptr;
    const BaseData* base = nullptr;
    const Layout* layout = nullptr;
    bool completed = false;
};

// An offensive raid's start (object_activity_spawn of a je_ro row).
struct StartSpot {
    const world::Object* spawn = nullptr;
    std::string row;  // its activity_type (the activity.xtbl row je_ro_NN)
};

std::vector<Row> g_rows;
std::vector<Layout> g_layouts;
std::vector<RaidNode> g_nodes;
std::vector<StartSpot> g_starts;
std::map<unsigned, std::vector<unsigned>> g_targets;  // All_raid_targets: a node's target buildings
bool g_loaded = false;
bool g_scriptsRead = false;

Row* FindRow(const std::string& name) {
    for (Row& row : g_rows)
        if (_stricmp(row.name.c_str(), name.c_str()) == 0) return &row;
    return nullptr;
}
const Layout* FindLayout(const std::string& set) {
    for (const Layout& l : g_layouts)
        if (_stricmp(l.set.c_str(), set.c_str()) == 0) return &l;
    return nullptr;
}
RaidNode* NodeAt(unsigned handle) {
    for (RaidNode& n : g_nodes)
        if (n.node && n.node->handle == handle) return &n;
    return nullptr;
}
// activity_raid_nodes_are_relatives: the same node, or one the other's parent or child.
bool Relatives(unsigned a, unsigned b) {
    if (a == b) return true;
    const RaidNode* na = NodeAt(a);
    const RaidNode* nb = NodeAt(b);
    return na && nb && (na->node->parent == b || nb->node->parent == a);
}

std::string SaveSection(unsigned handle) { return save::ForObject("raid", handle); }

void LoadTable() {
    std::vector<tables::Element> rows;
    if (!tables::Load("raid_data", rows)) {
        rfa::Log("Raids: no raid_data.xtbl in mods\\guerrilla_campaign\\tables (build the world again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    int dropped = 0;
    for (const tables::Element& e : rows) {
        Row row;
        row.name = e.Text("Name");
        row.baseData = e.Text("base_activity_data");
        row.startDelayMs = static_cast<int>(e.Number("raid_start_delay", 120.0f) * 1000.0f);
        const int defending = TeamNamed(e.Text("DefendingTeamName"));
        row.defensive = defending == kGuerrillas;
        row.disableGrenades = e.Flag("disable_grenades", false);
        row.startLine = e.Text("StartRadioLine");
        row.demolitionLine = e.Text("DemolitionRadioLine");
        row.radius = e.Number("RaidRadius", 50.0f);
        row.safeDistance = e.Number("safe_demolition_distance", 30.0f);
        row.explosive = e.Text("explosive_type");
        row.explosiveDelayMs = e.Int("explosive_delay", 250);
        if (const tables::Element* list = e.Child("SquadList"))
            for (const tables::Element& s : list->children) {
                SquadRow r;
                r.squad = s.Text("SquadType");
                r.group = s.Text("VehicleType");
                r.delayMs = static_cast<int>(s.Number("SpawnDelay", 0.0f) * 1000.0f);
                r.required = s.Flag("required_spawn", false);
                if (!r.squad.empty() && row.squads.size() < 16) row.squads.push_back(r);
            }
        if (const tables::Element* ai = e.Child("attacker_ai_props")) {
            row.attackerMin = ai->Int("standard_min", 0);
            row.attackerMax = ai->Int("standard_max", 256);
        }
        if (const tables::Element* ai = e.Child("defender_ai_props")) {
            row.defenderMin = ai->Int("standard_min", 0);
            row.defenderMax = ai->Int("standard_max", 256);
        }
        if (const tables::Element* rewards = e.Child("Standard_Rewards")) {
            row.rewards.control = rewards->Number("EDF_Control_Reduction", 0.0f);
            row.rewards.morale = rewards->Number("Morale_Increase", 0.0f);
            row.rewards.salvage = rewards->Int("Salvage_Reward", 0);
        }
        if (const tables::Element* intro = e.Child("intro_lines")) {
            row.introLine = intro->Text("raid_intro_line");
            row.vehicleLine = intro->Text("vehicle_entry_line");
            row.travelLine = intro->Text("travel_line");
            row.introAnim = intro->Text("into_anim", "talk yell");
            if (row.introLine.empty()) {  // load: intro_lines without raid_intro_line drops the row
                ++dropped;
                continue;
            }
        }
        if (row.name.empty() || defending < 0) {
            ++dropped;
            continue;
        }
        g_rows.push_back(row);
    }
    rfa::LogDetail("Raids: %u raid_data.xtbl rows (%d dropped)", static_cast<unsigned>(g_rows.size()), dropped);
}

bool ReadOp(std::istringstream& in, float* op) {
    for (int i = 0; i < 12; ++i)
        if (!(in >> op[i])) return false;
    return true;
}

// raids.txt (the world build's: GuerrillaRaids).
void LoadLayouts() {
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\raids.txt");
    if (!file) {
        rfa::Log("Raids: no mods\\guerrilla_world\\raids.txt (the world built before raids: build the world again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    auto layoutOf = [](const std::string& set) -> Layout* {
        for (Layout& l : g_layouts)
            if (l.set == set) return &l;
        g_layouts.push_back(Layout{set});
        return &g_layouts.back();
    };
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string kind, set, handle;
        if (!(in >> kind) || kind[0] == ';' || !(in >> set)) continue;
        Layout* l = layoutOf(set);
        if (kind == "raid") continue;
        if (!(in >> handle)) continue;
        const unsigned h = static_cast<unsigned>(strtoul(handle.c_str(), nullptr, 16));
        if (kind == "box") {
            Box b;
            b.handle = h;
            if (in >> b.at.x >> b.at.y >> b.at.z >> b.half.x >> b.half.y >> b.half.z) l->boxes.push_back(b);
        } else if (kind == "region") {
            Region r;
            std::string team;
            int vehicleOnly = 0, npcOnly = 0;
            r.handle = h;
            if (in >> team >> vehicleOnly >> npcOnly >> r.at.x >> r.at.y >> r.at.z) {
                r.team = TeamNamed(team);
                r.vehicleOnly = vehicleOnly != 0;
                r.npcOnly = npcOnly != 0;
                l->regions.push_back(r);
            }
        } else if (kind == "squad") {
            LayerSquad s;
            std::string parent;
            int raidSpawn = 0, handsOff = 0;
            s.node = h;
            if (in >> parent >> raidSpawn >> handsOff >> s.prob >> s.squad) {
                s.parent = static_cast<unsigned>(strtoul(parent.c_str(), nullptr, 16));
                s.raidSpawn = raidSpawn != 0;
                s.handsOff = handsOff != 0;
                for (char& c : s.squad)
                    if (c == '_') c = ' ';
                l->squads.push_back(s);
            }
        } else if (kind == "demolition") {
            Demolition d;
            d.handle = h;
            if (ReadOp(in, d.op)) l->demolitions.push_back(d);
        }
    }
    rfa::LogDetail("Raids: raids.txt: %u layer sets", static_cast<unsigned>(g_layouts.size()));
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    LoadTable();
    LoadLayouts();
    for (const world::Object* object : world::OfClass("object_raid_node")) {
        RaidNode n;
        n.node = object;
        n.row = FindRow(object->Property("raid_type"));
        if (n.row) {
            n.base = FindBaseData(n.row->baseData);
            n.layout = FindLayout(n.row->baseData);
        }
        g_nodes.push_back(n);
    }
    for (const world::Object* spawn : world::OfClass("object_activity_spawn")) {
        const std::string type = spawn->Property("activity_type");
        if (_strnicmp(type.c_str(), "je_ro_", 6) == 0) g_starts.push_back(StartSpot{spawn, type});
    }
    int ready = 0;
    for (const RaidNode& n : g_nodes)
        if (n.row && n.base && n.layout) ++ready;
    rfa::LogDetail("Raids: %u raid nodes (%d with their row, activity.xtbl row and layer), %u offensive raid starts", static_cast<unsigned>(g_nodes.size()), ready,
                   static_cast<unsigned>(g_starts.size()));
}

void ReadProgress() {
    for (RaidNode& n : g_nodes)
        if (n.node) n.completed = save::Int(SaveSection(n.node->handle).c_str(), "complete", 0) != 0;
}

// Every raid's script (terr01_<row>.scriptx): its zone part (assign_buildings: raid_register_object, the restore list)
// runs as it's read, as Guerrilla's zone scripts run when their zones load; read once a level. Ours: not in level_init
// (the level is still streaming in then and the game's files are locked: a script read there stopped the game,
// 2026-11-28 20:26) but once it's in, one file a frame while the files are free (RaidScriptsFrame).
size_t g_nextScript = 0;
int g_scriptsReadCount = 0;
void ReadScriptsWhenFree() {
    if (g_scriptsRead || !Player() || !Playing()) return;  // (LoadFile reads in play even while the files are locked)
    if (g_nextScript < g_layouts.size()) {
        if (script::LoadFile(("terr01_" + g_layouts[g_nextScript].set + ".scriptx").c_str())) ++g_scriptsReadCount;
        ++g_nextScript;
        if (g_nextScript < g_layouts.size()) return;
    }
    g_scriptsRead = true;
    rfa::LogDetail("Raids: %d of %u raid scripts read (their targets registered as they run)", g_scriptsReadCount, static_cast<unsigned>(g_layouts.size()));
    if (g_scriptsReadCount == 0 && !g_layouts.empty())
        RFA_LOG_FIRST(2, "Raids: none of the %u raid scripts read, so no raid has targets: %s", static_cast<unsigned>(g_layouts.size()), script::WhyNotRead());
}

bool Liberated(int district) {
    const liberation::District* d = liberation::GetDistrict(district);
    return d && d->liberated;
}

bool CanBuild(const RaidNode& n) { return n.node && n.row && n.base && n.layout; }

// object_raid_node::can_spawn (0xA1B070): alert below orange; not completed, its district not liberated (the final
// mission isn't ported).
bool CanSpawn(const RaidNode& n) {
    return CanBuild(n) && liberation::AlertLevel() < handles::AlertOrange && !n.completed && !Liberated(liberation::DistrictAt(n.node->pos));
}

// The level that runs (select_activity_spawn_object / object_activity_spawn::get_activity_node): Easy/Normal and the
// campaign not done, the level_1 child; else the level_2 parent.
RaidNode* LevelOf(RaidNode* n) {
    if (!n) return nullptr;
    if (difficulty::Level() < 2) {
        for (RaidNode& child : g_nodes)
            if (child.node && child.node->parent == n->node->handle && child.row) return &child;
        return n;
    }
    if (RaidNode* parent = NodeAt(n->node->parent); parent && parent->row) return parent;
    return n;
}

// ---- The run

enum Side { kAttackers, kDefenders };
constexpr int kStates = 5;  // raid_team_states: WAIT 0, WITHDRAW 1, STANDARD 2, ATTACK 3, ANY 4

struct RaidSquad {
    attack_squads::Squad s{};
    std::string squad, group;
    int team = -1;
    int delayMs = 0;
    bool required = false, spawned = false, initial = false, layer = false;
    unsigned node = kNone;     // a layer squad's spawn node
    unsigned region = kNone;   // a table squad's spawn region
    Vector spawnAt{};
    int ordersState = -1;
};

struct Straggler {
    unsigned person = kNone;
    int since = 0;
    Vector from{};
};

class RaidActivity : public Activity {
public:
    explicit RaidActivity(Mode mode) : Activity(mode, true, false), offensive_(mode == RaidAttack) {}

    void Reset() override {
        Activity::Reset();
        ResetRun();
    }

    // level_init (0x76EE70): no run; All_raid_targets emptied (the scripts register them again as they're read).
    void LevelInit() override {
        static bool commandAdded = false;
        if (!commandAdded) {
            commandAdded = true;
            RegisterCommand(g_startCommand, nullptr, "rfg_raid_start", "Starts one of Guerrilla's raids from its node now (je_rd_02_level_1, je_ro_05_level_2, ...)", 3,
                            &StartCommand);
        }
        Activity::LevelInit();
        if (!offensive_) {  // once for both kinds
            Load();
            g_targets.clear();
            g_scriptsRead = false;  // read once the level is in (RaidScriptsFrame)
            g_nextScript = 0;
            g_scriptsReadCount = 0;
        }
        ReadProgress();
        ResetRun();
        DropInformant();
        useDown_ = true;
    }

    bool LockAlertLevel() const override { return IsActive(); }

    // ---- The defensive offer (collect_spawn_objects 0x785750: defensive nodes 150-400 m from the player that can spawn).
    bool CollectSpawnObjects(const Vector& player, std::vector<const world::Object*>& nodes) const override {
        if (offensive_) return false;
        for (const RaidNode& n : g_nodes) {
            if (!n.row || !n.row->defensive || !CanSpawn(n)) continue;
            const float d2 = Distance2(n.node->pos, player);
            if (d2 > kOfferLeast * kOfferLeast && d2 < kOfferMost * kOfferMost) nodes.push_back(n.node);
        }
        return !nodes.empty();
    }
    const BaseData* NodeBaseData(const world::Object& node) const override {
        const RaidNode* n = NodeAt(node.handle);
        return n ? n->base : nullptr;
    }
    const char* IconImageName() const override { return offensive_ ? kRaidPicture : kDefendPicture; }
    bool SpawnedIcon(unsigned node, Vector& at) const override {
        const RaidNode* n = NodeAt(node);
        if (!n) return false;
        at = n->node->pos;
        return true;
    }

    // ---- The listeners: a raid guerrilla the player killed (gfm_control_morale_human_killed: -3 while a raid runs) is
    // district_sources' (its own rule); here the kill that starts a waiting defensive raid.
    bool Listens() const override { return n_ != nullptr && state_ == State::Ready; }
    void RegisterDeath(void* victim, void* killer) override {
        if (!n_ || state_ != State::Ready || !victim || !killer || !PlayerControlled(killer)) return;
        if (Across2(PositionOf(victim), n_->node->pos) <= row_->radius * row_->radius && DispositionToPlayer(victim) == kHostile) killedInside_ = true;
    }

    // The use prompt at an offensive start (action 16).
    int UsePrompt() const { return useHere_ ? 1 : 0; }

    // The loss screen's answer (activity_raid_exit 0x7B2AB0: the end; activity_raid_replay: a reload, which the player's
    // death screen does: RETRY taken as EXIT, as the other kinds').
    void Choose(int choice) {
        if (!awaitingResults_) return;
        awaitingResults_ = false;
        rfa::LogDetail("Raid %s: the results screen's %s", Name(), choice == 1 ? "first hint (RETRY: taken as EXIT)" : "second hint");
        End();
    }

    // activity_raid_process_player_death (0x759BA0): a defensive raid running, or an offensive one running or offered:
    // YOU DIED.
    bool TakePlayerDeath() {
        if (!n_ || ended_) return false;
        if (!(IsActive() || (offensive_ && state_ == State::Ready))) return false;
        rfa::LogDetail("Raid %s: the player died", Name());
        DeclareWinner(kEdf, PlayerDied);
        return awaitingResults_;
    }

    // The corner panel (hud_ui_missions_get_activity_raid_info 0x8963B0): the title, the subtitle, the allies and the
    // enemies alive, 'T' while running, allies / (allies + enemies) x 100; the leave timer.
    bool Fill(Screen& screen) const {
        if (!n_ || (state_ != State::Running && state_ != State::Ready)) return false;
        screen = {};
        screen.mode = GetMode();
        screen.screen = 2;
        screen.title = offensive_ ? "ACT_RAID_OFFENSE" : "ACT_RAID_DEFENSE";
        screen.objective = state_ == State::Ready ? "ACT_RAID_GOTO" : offensive_ ? "ACT_RAID_DESTROY" : "ACT_RAID_PROTECT";
        const int allies = AlliesAlive(), enemies = EnemiesAlive();
        screen.count = std::to_string(allies);
        screen.strength = std::to_string(enemies);
        screen.success = state_ == State::Running;
        const int total = allies + enemies;
        screen.status = total > 0 ? (std::min)(100, (std::max)(0, allies * 100 / total)) : 0;
        if (leaveEndsAt_ >= 0) {
            const int left = (std::max)(0, leaveEndsAt_ - GameTime());
            char text[16];
            sprintf_s(text, "%d:%02d", left / 60000, (left / 1000) % 60);
            screen.timer = text;
            screen.outOfRange = true;
        }
        screen.center = n_->node->pos;
        screen.range = row_->radius;
        return true;
    }

    // render_regions (0x76EED0): RaidRadius at the node, grey while it waits, green while it runs.
    int Rings(GuerrillaCampaignMapRing* rings, int most) const {
        if (!n_ || most <= 0 || (state_ != State::Ready && state_ != State::Running)) return 0;
        const bool running = state_ == State::Running;
        rings[0] = {n_->node->pos.x, n_->node->pos.z, row_->radius, static_cast<unsigned char>(running ? 50 : 128),
                    static_cast<unsigned char>(running ? 200 : 128), static_cast<unsigned char>(running ? 50 : 128), 150, 0};
        return 1;
    }

    // render_icons (0x76F000 / offensive 0x770370): a sticky icon on each standing target building (an offensive raid's
    // READY: one at the node).
    int MapIcons(GuerrillaCampaignIcon* icons, int most) const override {
        if (!n_ || most <= 0) return 0;
        int count = 0;
        auto add = [&](const Vector& at) {
            if (count >= most) return;
            GuerrillaCampaignIcon& icon = icons[count++];
            icon.x = at.x;
            icon.y = at.y;
            icon.z = at.z;
            icon.picture = offensive_ ? kRaidPicture : kDefendPicture;
            icon.placement = 1;
            icon.color = 0xFFFFFFFF;
            icon.onWorldMap = 1;
        };
        if (offensive_ && state_ == State::Ready) {
            add(n_->node->pos);
            return count;
        }
        for (unsigned target : targets_)
            if (void* building = ObjectFromHandle(target); building && !IsDead(building)) add(PositionOf(building));
        return count;
    }

    // ---- The script words

    // set_raid_regions (activity_raid_set_regions 0x76FE80): the side's WITHDRAW, STANDARD and ATTACK boxes, for this
    // run's node or its relatives.
    void SetRegions(unsigned node, bool attackers, unsigned withdraw, unsigned standard, unsigned attack) {
        if (!n_ || !Relatives(node, n_->node->handle)) return;
        unsigned* boxes = attackers ? attackerBoxes_ : defenderBoxes_;
        boxes[1] = withdraw;
        boxes[2] = standard;
        boxes[3] = attack;
        rfa::LogDetail("Raid %s: the %s' boxes %08X / %08X / %08X (set_raid_regions)", Name(), attackers ? "attackers" : "defenders", withdraw, standard, attack);
    }
    // accept_new_squad (release_squad_to_manager): a squad handed to the raid joins it.
    bool AcceptSquad(unsigned squad) {
        if (!n_ || state_ < State::Ready || state_ > State::Running || squad == kNone) return false;
        for (const RaidSquad& r : squads_)
            if (r.s.squad == squad) return true;
        const std::vector<BYTE*> members = attack_squads::Members(squad);
        if (members.empty()) return false;
        RaidSquad r;
        r.s.squad = squad;
        r.s.hadMembers = true;
        r.team = TeamOf(members[0]);
        r.spawned = true;
        r.required = false;
        r.layer = true;
        squads_.push_back(r);
        rfa::LogDetail("Raid %s: squad %08X joins it (release_squad_to_manager)", Name(), squad);
        return true;
    }
    bool StartAtNode(unsigned handle, const char* how) {
        RaidNode* n = NodeAt(handle);
        if (!n || !CanBuild(*n) || n->row->defensive == offensive_) return false;
        if (state_ != State::Wait || !CanInitialize()) return false;
        if (offensive_)
            for (int mode = 1; mode < kModes; ++mode)  // start_new_raid: activity_kill_all_except(9)
                if (Activity* other = Get(static_cast<Mode>(mode)); other && other != this && other->GetState() != State::Wait) other->KillNow();
        int district = liberation::DistrictAt(n->node->pos);
        if (district < 0) district = liberation::PlayerDistrict();
        if (!StartSpawn(n->node->handle, n->base, district)) return false;
        rfa::LogDetail("Raid %s: offered (%s) at node %08X", n->row->name.c_str(), how, n->node->handle);
        return true;
    }
    bool Owns(const RaidNode& n) const { return n.row && n.row->defensive != offensive_; }
    const RaidNode* Current() const { return n_; }

    void Console(const char* rowName) {
        RaidNode* n = nullptr;
        for (RaidNode& candidate : g_nodes)
            if (candidate.row && _stricmp(candidate.row->name.c_str(), rowName) == 0) n = &candidate;
        if (!n) {
            ConsolePrint("rfg_raid_start: no raid node of row %s\n", rowName);
            return;
        }
        if (CooldownLeft() > 0.0f && !AnyRunning() && liberation::AlertLevel() < handles::AlertRed) ClearCooldown();
        if (StartAtNode(n->node->handle, "the console")) ConsolePrint("Raid %s: offered (go to it)\n", rowName);
        else ConsolePrint("Raid %s: not offered now (another activity, the cooldown, the alert, or no targets/layer)\n", rowName);
    }

protected:
    // activity_initialize (0x7B66B0; offensive 0x7B6AC0).
    bool Initialize() override {
        RaidNode* n = NodeAt(node_);
        if (!n || !CanBuild(*n)) return false;
        // Its targets (All_raid_targets for this node; none: fail).
        const auto targets = g_targets.find(n->node->handle);
        if (targets == g_targets.end() || targets->second.empty()) {
            rfa::Log("Raid %s: no target building registered for node %08X (its script's raid_register_object); the offer ends", n->row->name.c_str(),
                     n->node->handle);
            return false;
        }
        // The layer's largest box (none: fail).
        const Box* largest = nullptr;
        for (const Box& b : n->layout->boxes)
            if (!largest || b.Volume() > largest->Volume()) largest = &b;
        if (!largest) {
            rfa::Log("Raid %s: its layer has no bounding box; the offer ends", n->row->name.c_str());
            return false;
        }
        if (!Activity::Initialize()) return false;
        ResetRun();
        n_ = n;
        row_ = n->row;
        targets_ = targets->second;
        for (int i = 0; i < kStates; ++i) attackerBoxes_[i] = defenderBoxes_[i] = largest->handle;
        // The table's squads (add_squad_to_list: a spawn region of its team that takes it, round robin).
        for (const SquadRow& s : row_->squads) {
            RaidSquad r;
            r.squad = s.squad;
            r.group = s.group;
            r.delayMs = s.delayMs;
            r.required = s.required;
            r.team = attack_squads::TeamOfSquad(s.squad);
            const Region* region = PickRegion(r.team, !s.group.empty());
            if (!region) {
                rfa::Log("Raid %s: no spawn region for %s (team %d); it doesn't come", Name(), s.squad.c_str(), r.team);
                continue;
            }
            r.region = region->handle;
            r.spawnAt = region->at;
            squads_.push_back(r);
        }
        // The layer's squads (supliment_squad_list): spawn_prob > 0, no parent, not hands-off: raid squads (made by the
        // layer); the rest the raid leaves alone.
        for (const LayerSquad& s : n->layout->squads) {
            if (s.prob <= 0.0f || s.parent != kNone || s.handsOff) continue;
            RaidSquad r;
            r.squad = s.squad;
            r.node = s.node;
            r.required = true;
            r.initial = true;
            r.layer = true;
            squads_.push_back(r);
        }
        // The demolition points (0x7838C0): the layer's Demolition dummies, nearest the node first.
        demolitions_ = n->layout->demolitions;
        std::sort(demolitions_.begin(), demolitions_.end(), [&](const Demolition& a, const Demolition& b) {
            return Distance2(Vector{a.op[0], a.op[1], a.op[2]}, n->node->pos) < Distance2(Vector{b.op[0], b.op[1], b.op[2]}, n->node->pos);
        });
        // The script group (Define raid regions: set_raid_regions), read again if an earlier run let it go.
        ActivateScripts();
        termination_ = GameTime() + row_->startDelayMs;
        // The start radio line (persona of the player's team, with the activity's icon).
        startLine_ = row_->startLine.empty() ? 0 : GuerrillaVoices_Radio(row_->startLine.c_str(), "OFFCAM", IconImageName());
        rfa::LogDetail("Raid %s: initialized: %u targets, %u squads (%u of the layer), %u demolition points, radius %.0f m, %d s to arrive", Name(),
                       static_cast<unsigned>(targets_.size()), static_cast<unsigned>(squads_.size()),
                       static_cast<unsigned>(std::count_if(squads_.begin(), squads_.end(), [](const RaidSquad& r) { return r.layer; })),
                       static_cast<unsigned>(demolitions_.size()), row_->radius, row_->startDelayMs / 1000);
        if (offensive_) {
            // offensive activity_initialize: the informant's squad follows the player; the flare goes; a GPS marker.
            for (BYTE* member : attack_squads::Members(informant_.squad)) GuerrillaPeople_FollowerAdd(HandleOf(member), 0);
            StopFlare();
            GuerrillaHud_AddPlayerMarker(n_->node->pos.x, n_->node->pos.y, n_->node->pos.z, 0);
        }
        return true;
    }

    // WAIT: an offensive raid's informant (activity_do_frame_inactive 0x7B6CF0).
    void FrameInactive(float) override {
        useHere_ = false;
        if (!offensive_) return;
        InformantFrame();
    }

    // READY (0x783CC0 / offensive 0x799A80).
    void FrameReady(float) override {
        useHere_ = false;
        if (!n_) return;
        const int now = GameTime();
        BYTE* player = static_cast<BYTE*>(Player());
        if (!player) return;
        AdoptLayerSquads();
        if (now >= nextNpc_) {
            nextNpc_ = now + kNpcEveryMs;
            NoDamageFrame(true);
        }
        // do_frame_player_wait: inside the circle (across), or a hostile killed inside: the start.
        const bool inside = Across2(PositionOf(player), n_->node->pos) <= row_->radius * row_->radius;
        if (inside || killedInside_) {
            if (!BeginStartUp()) Kill();
            return;
        }
        if (offensive_) {
            // The 120 s from READY, the GPS or not; the informant's vehicle lines.
            if (stateTime_ * 1000.0f > static_cast<float>(row_->startDelayMs)) {
                rfa::LogDetail("Raid %s: %d s and the player didn't reach it; the offer ends", Name(), row_->startDelayMs / 1000);
                Kill();
                return;
            }
            VehicleLinesFrame(player, now);
            return;
        }
        if (GuerrillaHud_HasPlayerMarker() && termination_ - now < kGpsKeepMs) termination_ = now + kGpsKeepMs;  // the GPS target keeps it
        if (now >= termination_) {
            rfa::LogDetail("Raid %s: the player didn't come in %d s; the offer ends (no loss)", Name(), row_->startDelayMs / 1000);
            Kill();
        }
    }

    // activity_start (0x7AE870).
    bool Start() override {
        if (!Activity::Start()) return false;
        startedAt_ = GameTime();
        messages::Tip(offensive_ ? "Offensive_Raid" : "Defensive_Raid", 500);
        RaidLine("PLAYER_ARRIVES");
        if (GuerrillaHud_HasPlayerMarker()) GuerrillaHud_RemovePlayerMarker();
        NoDamageFrame(false);
        if (liberation::AlertLevel() < handles::AlertYellow) liberation::SetAlertLevel(handles::AlertYellow);
        // Every civilian inside the circle goes (start_active_despawn).
        for (int i = 0, count = HumanCount(kWorld, nullptr); i < count; ++i) {
            BYTE* human = HumanAt(kWorld, nullptr, i);
            if (human && human != Player() && !IsDead(human) && TeamOf(human) == kCivilians && Across2(PositionOf(human), n_->node->pos) <= row_->radius * row_->radius)
                GuerrillaPeople_LeaveToGame(HandleOf(human));
        }
        rfa::LogDetail("Raid %s: started", Name());
        return true;
    }

    // RUNNING (0x7B82E0).
    void FrameActive(float) override {
        if (!n_ || ended_ || awaitingResults_) return;
        const int now = GameTime();
        BYTE* player = static_cast<BYTE*>(Player());
        if (!player) return;
        AdoptLayerSquads();
        if (LeaveFrame(player, now)) return;
        OrdersFrame(player, now);
        if (now >= nextNpc_) {
            nextNpc_ = now + kNpcEveryMs;
            ParticipantsFrame(player, now);
        }
        if (now >= nextStat_) {
            nextStat_ = now + 250 + rand() % 500;
            CountFrame();
        }
        SpawnFrame(now);
        if (now >= nextBelief_) {
            nextBelief_ = now + 1000 + rand() % 1000;
            BeliefsFrame();
        }
        if (demolishing_) DemolishFrame(now);
        else if (now >= nextReferee_) {
            nextReferee_ = now + 250 + rand() % 500;
            RefereeFrame();
        }
    }

    void RecordVictory(const Rewards&) override {
        if (victoryRecorded_ || !n_) return;
        messages::Tip("Guerrilla_Action_Complete", 2000);
        // The node, its relatives and every raid node of its layer completed (both levels).
        for (RaidNode& other : g_nodes) {
            if (!other.node) continue;
            const bool related = Relatives(other.node->handle, n_->node->handle) || (other.layout && other.layout == n_->layout);
            if (!related) continue;
            other.completed = true;
            save::SetInt(SaveSection(other.node->handle).c_str(), "complete", 1);
        }
        if (!offensive_) SpawnEntryCompleted(liberation::DistrictAt(n_->node->pos), RaidDefend);
        const int district = district_;
        district_ = liberation::PlayerDistrict();  // apply_standard_rewards(…, null)
        Activity::RecordVictory(row_->rewards);
        district_ = district;
        rfa::LogDetail("Raid %s: won (EDF control -%.0f, morale %+.0f)", Name(), row_->rewards.control, row_->rewards.morale);
    }

    // activity_end (0x7AE720; offensive 0x7AEAC0): clean_raid, the informant gone.
    void End() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        CleanRaid();
        Activity::End();
        ResetRun();
        DropInformant();
    }
    void Kill() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        if (startLine_) GuerrillaVoices_RadioCancel(startLine_);  // the start line cancelled
        CleanRaid();
        Activity::End();
        ResetRun();
        DropInformant();
    }

private:
    const char* Name() const { return row_ ? row_->name.c_str() : "?"; }

    // Which side a team is on (vslots 56/57): an offensive raid's defenders are hostile to the player, its attackers
    // allied; a defensive raid the other way round.
    bool HostileTeam(int team) const {
        const BYTE* player = static_cast<const BYTE*>(Player());
        return player && team >= 0 && team <= 3 && Disposition(team, TeamOf(player)) == kHostile;
    }
    bool AlliedTeam(int team) const {
        const BYTE* player = static_cast<const BYTE*>(Player());
        return player && team >= 0 && team <= 3 && Disposition(team, TeamOf(player)) >= kFriendly;
    }
    bool DefendingTeam(int team) const { return offensive_ ? HostileTeam(team) : AlliedTeam(team); }
    bool AttackingTeam(int team) const { return offensive_ ? AlliedTeam(team) : HostileTeam(team); }
    int AlliesAlive() const { return offensive_ ? attackersAlive_ : defendersAlive_; }
    int EnemiesAlive() const { return offensive_ ? defendersAlive_ : attackersAlive_; }

    // find_spawn_region (0x798CE0): the layer's regions that let the team (and its vehicle, or on foot) in, round robin.
    const Region* PickRegion(int team, bool vehicle) {
        std::vector<const Region*> fit;
        if (!n_) return nullptr;
        for (const Region& r : n_->layout->regions) {
            if (r.team != team) continue;
            if (vehicle && r.npcOnly) continue;
            if (!vehicle && r.vehicleOnly) continue;
            fit.push_back(&r);
        }
        if (fit.empty()) return nullptr;
        return fit[static_cast<size_t>(regionTurn_++) % fit.size()];
    }

    // The layer's squads, as Armageddon's squad spawn nodes made them (they come with the layer and as the player nears).
    void AdoptLayerSquads() {
        for (RaidSquad& r : squads_) {
            if (!r.layer || r.spawned || r.node == kNone) continue;
            unsigned squad = kNone;
            if (GuerrillaPeople_SquadsFromNodes(&r.node, 1, &squad, 1) <= 0 || squad == kNone) continue;
            const std::vector<BYTE*> members = attack_squads::Members(squad);
            if (members.empty()) continue;
            r.s.squad = squad;
            r.s.hadMembers = true;
            r.team = TeamOf(members[0]);
            r.spawned = true;
            r.ordersState = -1;
        }
    }

    // do_frame_ready_npc_participants: no damage on the raid's people and everyone inside the circle while it waits;
    // off at the start.
    void NoDamageFrame(bool on) {
        for (const RaidSquad& r : squads_)
            if (r.spawned)
                for (BYTE* m : attack_squads::Members(r.s.squad)) SetNoDamage(m, on);
        if (!on) {
            for (int i = 0, count = HumanCount(kWorld, nullptr); i < count; ++i)
                if (BYTE* human = HumanAt(kWorld, nullptr, i); human && human != Player() && noDamaged_.count(HandleOf(human))) SetNoDamage(human, false);
            noDamaged_.clear();
            return;
        }
        for (int i = 0, count = HumanCount(kWorld, nullptr); i < count; ++i) {
            BYTE* human = HumanAt(kWorld, nullptr, i);
            if (!human || human == Player() || IsDead(human)) continue;
            if (Across2(PositionOf(human), n_->node->pos) > row_->radius * row_->radius) continue;
            SetNoDamage(human, true);
            noDamaged_.insert(HandleOf(human));
        }
    }

    // The offensive informant's vehicle lines (play_vehicle_lines 0x785360): a member riding with the player says the
    // entry line once, then the travel line every 4-12 s.
    void VehicleLinesFrame(BYTE* player, int now) {
        if (OnFoot(player) || now < vehicleLineAt_) return;
        const DWORD vehicle = *reinterpret_cast<const DWORD*>(player + kInVehicle);
        for (BYTE* m : attack_squads::Members(informant_.squad)) {
            if (IsDead(m) || *reinterpret_cast<const DWORD*>(m + kInVehicle) != vehicle) continue;
            const std::string& line = playedVehicleEntry_ ? row_->travelLine : row_->vehicleLine;
            if (!line.empty()) GuerrillaVoices_Play(m, line.c_str(), 6);
            playedVehicleEntry_ = true;
            vehicleLineAt_ = now + 4000 + rand() % 8000;
            return;
        }
    }

    // do_frame_player_active (0x783F10): outside the circle while a hostile lives or a required squad is to come: a
    // 10 s timer on the HUD (and the leaves line), then a loss. True when it ended the run.
    bool LeaveFrame(BYTE* player, int now) {
        const bool inside = Across2(PositionOf(player), n_->node->pos) <= row_->radius * row_->radius;
        if (inside) {
            leaveEndsAt_ = -1;
            return false;
        }
        bool toCome = false;
        for (const RaidSquad& r : squads_) toCome = toCome || (r.required && !r.spawned);
        if (EnemiesAlive() <= 0 && !toCome) return false;
        if (leaveEndsAt_ < 0) {
            leaveEndsAt_ = now + kLeaveMs;
            if (AlliesAlive() > 1) RaidLine("RAID_PLAYER_LEAVES");
            rfa::LogDetail("Raid %s: the player left the circle: 10 s", Name());
            return false;
        }
        if (now < leaveEndsAt_) return false;
        DeclareWinner(-1, OutOfRange);  // gamelog 8; HUMAN_TEAM_NONE: a loss
        return true;
    }

    // do_frame_spawning (0x7B6400) with the wave pull-in.
    void SpawnFrame(int now) {
        const int t = now - startedAt_;
        bool spawnedNow = false;
        for (RaidSquad& r : squads_) {
            if (r.spawned || r.layer) continue;
            if (!r.initial && t <= r.delayMs) continue;
            if (SpawnSquad(r)) spawnedNow = true;
        }
        // Once no hostile is alive (and nothing spawned this frame, every 2 s), the waiting squads' delays come down by
        // the shortest hostile's still to wait.
        if (t > 1000 && !spawnedNow && now >= pullInAt_ && HostilesAlive() == 0) {
            pullInAt_ = now + kPullInWaitMs;
            int shortest = -1;
            for (const RaidSquad& r : squads_)
                if (!r.spawned && !r.layer && HostileTeam(r.team) && (shortest < 0 || r.delayMs - t < shortest)) shortest = r.delayMs - t;
            if (shortest > 0) {
                for (RaidSquad& r : squads_)
                    if (!r.spawned && !r.layer) r.delayMs -= shortest;
                rfa::LogDetail("Raid %s: no hostile left: the next wave pulled in %d s early", Name(), shortest / 1000);
            }
        }
    }

    // spawn_raid_squad (0x7B2870): DEFEND on its side's box for the side's state (at the spawn region before the start).
    bool SpawnSquad(RaidSquad& r) {
        const unsigned box = BoxFor(r.team);
        attack_squads::Order order;
        order.squad = r.squad;
        order.group = r.group;
        order.place = r.spawnAt;
        order.target = box;
        order.orders = kDefendOrders;
        order.ownTeam = true;
        order.forceSpawn = true;
        order.who = Name();
        std::string why;
        switch (attack_squads::Make(order, r.s, why)) {
        case attack_squads::Made::Made:
            r.spawned = true;
            r.ordersState = SideState(r.team);
            if (state_ == State::Running) RaidLine(HostileTeam(r.team) ? "EDF_REINFORCEMENTS" : "GUERRILLA_REINFORCEMENTS");
            rfa::LogDetail("Raid %s: %s from spawn region %08X, DEFEND on box %08X", Name(), r.s.what.c_str(), r.region, box);
            return true;
        case attack_squads::Made::Wait:
            return false;
        case attack_squads::Made::Failed:
            r.spawned = true;  // never comes
            r.required = false;
            rfa::Log("Raid %s: %s not made (%s)", Name(), r.squad.c_str(), why.c_str());
            return false;
        }
        return false;
    }

    int SideState(int team) const { return DefendingTeam(team) ? defenderState_ : attackerState_; }
    unsigned BoxFor(int team) const {
        const bool defending = DefendingTeam(team);
        const int state = defending ? defenderState_ : attackerState_;
        return (defending ? defenderBoxes_ : attackerBoxes_)[state >= 0 && state < kStates ? state : 0];
    }

    int HostilesAlive() const {
        int alive = 0;
        for (const RaidSquad& r : squads_)
            if (r.spawned && HostileTeam(r.team))
                for (BYTE* m : attack_squads::Members(r.s.squad)) alive += IsDead(m) ? 0 : 1;
        return alive;
    }

    // do_frame_stat_tracking (0x7A22C0): the people alive inside the circle (or of the raid's squads), by side; both
    // states from the defenders alive.
    void CountFrame() {
        std::vector<DWORD> raid;
        for (const RaidSquad& r : squads_)
            if (r.spawned)
                for (BYTE* m : attack_squads::Members(r.s.squad)) raid.push_back(HandleOf(m));
        int attackers = 0, defenders = 0;
        BYTE* player = static_cast<BYTE*>(Player());
        for (int i = 0, count = HumanCount(kWorld, nullptr); i < count; ++i) {
            BYTE* human = HumanAt(kWorld, nullptr, i);
            if (!human || IsDead(human)) continue;
            const bool counts = human == player || std::find(raid.begin(), raid.end(), HandleOf(human)) != raid.end() ||
                                Across2(PositionOf(human), n_->node->pos) <= row_->radius * row_->radius;
            if (!counts) continue;
            const int team = TeamOf(human);
            if (DefendingTeam(team)) ++defenders;
            else if (AttackingTeam(team)) ++attackers;
        }
        attackersAlive_ = attackers;
        defendersAlive_ = defenders;
        const int attacker = defenders < row_->attackerMin ? 1 : defenders > row_->attackerMax ? 3 : 2;
        const int defender = defenders < row_->defenderMin ? 1 : defenders > row_->defenderMax ? 3 : 2;
        SetState(kAttackers, attacker);
        SetState(kDefenders, defender);
    }

    // set_attacker_state / set_defender_state (0x7A20E0 / 0x7A21D0): stored, that side's orders now, raid_status_change
    // posted, and (not the first change) a line.
    void SetState(Side side, int state) {
        int& current = side == kAttackers ? attackerState_ : defenderState_;
        if (current == state) return;
        const bool first = current == 0;
        current = state;
        nextOrders_[side] = 0;
        const int team = side == kAttackers ? (offensive_ ? kGuerrillas : kEdf) : (offensive_ ? kEdf : kGuerrillas);
        words::PostRaidStatusChange(n_->node->handle, static_cast<unsigned>(team), state);
        if (!first) {
            if (side == kDefenders) RaidLine(state == 1 ? "FALL_BACK" : state == 3 ? "PUSH_FORWARD" : nullptr);
            else RaidLine(state == 1 ? "PUSH_FORWARD" : state == 3 ? "FALL_BACK" : nullptr);
        }
        rfa::LogDetail("Raid %s: the %s %s (%d attackers, %d defenders alive)", Name(), side == kAttackers ? "attackers" : "defenders",
                       state == 1 ? "WITHDRAW" : state == 3 ? "ATTACK" : "STANDARD", attackersAlive_, defendersAlive_);
    }

    // do_frame_orders (0x799480): every 5 s a side, the squad farthest from the player whose orders aren't the side's
    // state gets DEFEND on the side's box.
    void OrdersFrame(BYTE* player, int now) {
        if (attackOrdersGiven_) return;
        const Vector at = PositionOf(player);
        for (int side = 0; side < 2; ++side) {
            if (now < nextOrders_[side]) continue;
            nextOrders_[side] = now + kOrdersEveryMs;
            RaidSquad* farthest = nullptr;
            float best = -1.0f;
            for (RaidSquad& r : squads_) {
                if (!r.spawned || (side == kDefenders) != DefendingTeam(r.team) || r.ordersState == SideState(r.team)) continue;
                const std::vector<BYTE*> members = attack_squads::Members(r.s.squad);
                if (members.empty()) continue;
                const float d2 = Distance2(PositionOf(members[0]), at);
                if (d2 > best) {
                    best = d2;
                    farthest = &r;
                }
            }
            if (!farthest) continue;
            const unsigned box = BoxFor(farthest->team);
            if (attack_squads::Reorder(farthest->s.squad, kDefendOrders, farthest->team, box)) farthest->ordersState = SideState(farthest->team);
        }
    }

    // do_frame_npc_participants (0x7AE740): stragglers; the last 1-2 hostiles sent at the player.
    void ParticipantsFrame(BYTE* player, int now) {
        // Stragglers (do_straggler_tracking 0x783630): hostile raid people outside the circle, up to 5; 30 s without
        // 20 m of progress, killed.
        for (const RaidSquad& r : squads_) {
            if (!r.spawned || !r.required || !HostileTeam(r.team)) continue;
            for (BYTE* m : attack_squads::Members(r.s.squad)) {
                if (IsDead(m)) continue;
                const DWORD handle = HandleOf(m);
                const bool outside = Across2(PositionOf(m), n_->node->pos) > row_->radius * row_->radius;
                auto tracked = std::find_if(stragglers_.begin(), stragglers_.end(), [&](const Straggler& s) { return s.person == handle; });
                if (!outside) {
                    if (tracked != stragglers_.end()) stragglers_.erase(tracked);
                    continue;
                }
                if (tracked == stragglers_.end()) {
                    if (stragglers_.size() < kMostStragglers) stragglers_.push_back(Straggler{handle, now, PositionOf(m)});
                    continue;
                }
                if (Distance2(PositionOf(m), tracked->from) > kStragglerProgress * kStragglerProgress) {
                    tracked->since = now;
                    tracked->from = PositionOf(m);
                } else if (now - tracked->since > kStragglerMs) {
                    rfa::LogDetail("Raid %s: a straggler 30 s outside the circle: killed", Name());
                    KillHuman(m);
                    stragglers_.erase(tracked);
                }
            }
        }
        // should_give_edf_attack_orders (0x7837F0): every squad come, 1-2 hostiles left: ATTACK on the player.
        if (attackOrdersGiven_) return;
        bool allCome = true;
        for (const RaidSquad& r : squads_) allCome = allCome && (r.spawned || !r.required);
        const int hostiles = HostilesAlive();
        if (!allCome || hostiles < 1 || hostiles > 2) return;
        attackOrdersGiven_ = true;
        for (const RaidSquad& r : squads_)
            if (r.spawned && HostileTeam(r.team) && !attack_squads::Members(r.s.squad).empty())
                attack_squads::Reorder(r.s.squad, kAttackOrders, r.team, HandleOf(player));
        rfa::LogDetail("Raid %s: %d hostiles left: sent at the player", Name(), hostiles);
    }

    // check_npc_beliefs (0x7990D0): every raid person without a target knows of the nearest enemy raid person.
    void BeliefsFrame() {
        std::vector<BYTE*> people;
        for (const RaidSquad& r : squads_)
            if (r.spawned)
                for (BYTE* m : attack_squads::Members(r.s.squad))
                    if (!IsDead(m)) people.push_back(m);
        if (BYTE* player = static_cast<BYTE*>(Player())) people.push_back(player);
        for (BYTE* m : people) {
            if (m == Player()) continue;
            BYTE* ai = AiOf(m);
            if (!ai) continue;
            BYTE* nearest = nullptr;
            float best = 1e30f;
            for (BYTE* other : people) {
                if (other == m || Disposition(TeamOf(m), TeamOf(other)) != kHostile) continue;
                const float d2 = Distance2(PositionOf(m), PositionOf(other));
                if (d2 < best) {
                    best = d2;
                    nearest = other;
                }
            }
            if (nearest) GoHostile(ai + kPerception, nullptr, nearest, false);
        }
    }

    // do_frame_referee (0x7A2580).
    void RefereeFrame() {
        if (complete_) return;
        // refree_check_building: every registered target down: the attackers' win (no demolition).
        bool allDown = !targets_.empty();
        for (unsigned target : targets_) {
            void* building = ObjectFromHandle(target);
            allDown = allDown && (!building || IsDead(building));
        }
        if (allDown) {
            attackerVictory_ = true;
            skipDemolition_ = true;
        }
        bool allCome = true;
        for (const RaidSquad& r : squads_) allCome = allCome && (r.spawned || !r.required);
        if (allCome) {
            // refree_check_humans: the player attacking, the defenders gone; defending, the attackers gone.
            if (offensive_) attackerVictory_ = attackerVictory_ || defendersAlive_ <= 0;
            else defenderVictory_ = defenderVictory_ || attackersAlive_ <= 0;
        }
        if (!attackerVictory_ && !defenderVictory_) return;
        complete_ = true;
        const bool playerWon = offensive_ ? attackerVictory_ : defenderVictory_;
        if (playerWon) {
            RaidLine("WIN");
            // should_demolish_target_building: an explosive, demolition points, not skipped, more than one ally alive.
            if (offensive_ && !row_->explosive.empty() && !demolitions_.empty() && !skipDemolition_ && AlliesAlive() > 1) {
                StartDemolition();
                return;
            }
            DeclareWinner(TeamOf(Player()), Success);
        } else {
            RaidLine("WIN");  // the EDF's side's
            DeclareWinner(kEdf, allDown ? BuildingDestroyed : Failed);
        }
    }

    // start_demolish_building (0x7845E0) and queue_raid_watch (0x784A60).
    void StartDemolition() {
        demolishing_ = true;
        fuseEndsAt_ = GameTime() + kFuseMs;
        nextBlastAt_ = fuseEndsAt_;
        lastBlastAt_ = fuseEndsAt_;
        if (!row_->demolitionLine.empty()) GuerrillaVoices_Radio(row_->demolitionLine.c_str(), "OFFCAM", IconImageName());
        const Vector centre = n_->node->pos;
        const float safe = row_->safeDistance;
        for (int i = 0, count = HumanCount(kWorld, nullptr); i < count; ++i) {
            BYTE* human = HumanAt(kWorld, nullptr, i);
            if (!human || human == Player() || IsDead(human)) continue;
            BYTE* ai = AiOf(human);
            if (!ai) continue;
            const Vector at = PositionOf(human);
            const float d2 = Across2(at, centre);
            if (d2 <= safe * safe) {
                // Walk out (approach_raid_area_action: an exit point outside the safe distance, 10 m more): ours, the
                // nearest of 8 points on that ring.
                const float dx = at.x - centre.x, dz = at.z - centre.z;
                const float angle = atan2f(dz, dx);
                const int k = static_cast<int>(floorf(angle / (6.2831853f / kExitPoints) + 0.5f));
                const float a = static_cast<float>(k) * 6.2831853f / kExitPoints;
                const Vector out{centre.x + cosf(a) * (safe + kExitBeyond), at.y, centre.z + sinf(a) * (safe + kExitBeyond)};
                GoTo(ai, nullptr, &out.x, kRun, kStanding, kLowPriority, kNone, kNone, false);
            } else if (d2 <= (row_->radius + kWatchBeyond) * (row_->radius + kWatchBeyond) && DispositionToPlayer(human) >= kFriendly) {
                StopMoving(ai, nullptr);  // watch_raid_end_action (ours: they stop; each watcher, the user's fix)
                watchers_.push_back(HandleOf(human));
            }
        }
        rfa::LogDetail("Raid %s: the demolition: 10 s fuse, %u charges, %u watching", Name(), static_cast<unsigned>(demolitions_.size()),
                       static_cast<unsigned>(watchers_.size()));
    }

    // do_frame_demolish_building (0x7994E0): after the fuse (unless one ally or none is left: no blast), the cheer, the
    // charges one explosive_delay apart, nearest the node first; 2 s after the last, the win.
    void DemolishFrame(int now) {
        if (AlliesAlive() <= 1) demolitions_.clear();
        if (now < fuseEndsAt_ && !demolitions_.empty()) return;
        if (!cheered_) {
            cheered_ = true;  // queue_raid_celebration: ours, the cheer line (celebrate_raid_end_action's animation isn't ported)
            RaidLine("RAID_WIN_CHEER");
        }
        if (!demolitions_.empty()) {
            if (now < nextBlastAt_) return;
            if (!explosion_ && !row_->explosive.empty()) explosion_ = ExplosionLookup(row_->explosive.c_str());
            const Demolition d = demolitions_.front();
            demolitions_.erase(demolitions_.begin());
            const Vector at{d.op[0], d.op[1], d.op[2]};
            if (explosion_) ExplosionCreate(explosion_, nullptr, nullptr, &at, d.op + 3, nullptr, nullptr, 0, 0);
            else RFA_LOG_FIRST(2, "Raids: no explosion %s in explosions.xtbl", row_->explosive.c_str());
            lastBlastAt_ = now;
            nextBlastAt_ = now + row_->explosiveDelayMs;
            return;
        }
        if (now - lastBlastAt_ >= kCelebrationMs) {
            demolishing_ = false;
            DeclareWinner(TeamOf(Player()), Success);
        }
    }

    // declare_winner (0x759390).
    void DeclareWinner(int team, EndReason reason) {
        if (ended_) return;
        ended_ = true;
        const BYTE* player = static_cast<const BYTE*>(Player());
        const bool won = player && team >= 0 && team <= 3 && Disposition(team, TeamOf(player)) >= kFriendly;
        words::PostRaidComplete(n_->node->handle, team >= 0 ? static_cast<unsigned>(team) : kNone);  // raid_complete_event
        if (won) {
            RecordVictory(Rewards{});
            End();
            return;
        }
        RecordLoss();
        lost_ = true;
        rfa::LogDetail("Raid %s: lost (%s)", Name(), reason == PlayerDied ? "the player died" : reason == OutOfRange ? "the player left the area" : "the building was destroyed");
        GuerrillaHudActivityResults results{};
        results.size = sizeof(results);
        results.mode = GetMode();
        results.success = 0;
        results.reason = static_cast<int>(reason);
        awaitingResults_ = GuerrillaHud_ActivityComplete(&results) != 0;
        if (!awaitingResults_) End();
    }

    // clean_raid (0x7AE4A0).
    void CleanRaid() {
        if (!n_) return;
        NoDamageFrame(false);
        for (RaidSquad& r : squads_)
            if (r.spawned && r.s.squad != kNone) {
                for (BYTE* m : attack_squads::Members(r.s.squad)) SetNoDamage(m, false);
                attack_squads::LetGo(r.s);
            }
        if (GuerrillaHud_HasPlayerMarker()) GuerrillaHud_RemovePlayerMarker();
        // The alert: a loss at green, yellow; a win, green (maybe_set_alert_level_green).
        if (lost_ && liberation::AlertLevel() == handles::AlertGreen && Player()) liberation::SetAlertLevel(handles::AlertYellow);
        if (victoryRecorded_) liberation::SetAlertLevel(handles::AlertGreen);
        TerminateScripts();
    }

    void ActivateScripts() {
        if (!n_ || !n_->base) return;
        if (scriptsUsed_.count(n_->base->name)) script::LoadFile(("terr01_" + n_->base->name + ".scriptx").c_str());  // its group was let go before
        for (const std::string& group : n_->base->scriptGroups)
            rfa::LogDetail("Raid %s: its script group %s: %d scripts running", Name(), group.c_str(), script::ActivateGroup(group.c_str()));
        scriptsUsed_.insert(n_->base->name);
        scriptsRunning_ = true;
    }
    void TerminateScripts() {
        if (!scriptsRunning_ || !n_ || !n_->base) return;
        scriptsRunning_ = false;
        for (const std::string& group : n_->base->scriptGroups) script::TerminateGroup(group.c_str());
    }

    // play_raid_line (0x7A1DD0): the raid's persona lines (RAID_FALL_BACK, RAID_PUSH_FORWARD, ...) by the nearest raid
    // person of the team: VOICE call points, logged until the voices session names them.
    void RaidLine(const char* type) const {
        if (!type) return;
        rfa::LogDetail("Raid %s: VOICE raid line %s (not played yet: the voices session's)", Name(), type);
    }

    // ---- The informant (offensive WAIT: wait_do_frame_inactive 0x7B6C40 / _active 0x7850D0)

    bool CanStartInformant() const {
        // can_start_raid: not disabled, alert green or yellow, no other activity (activity_none) or this one.
        return !Disabled() && liberation::AlertLevel() <= handles::AlertYellow && NoneActive() && CanInitialize();
    }

    void InformantFrame() {
        BYTE* player = static_cast<BYTE*>(Player());
        if (!player || !CanStartInformant()) {
            DropInformant();
            useDown_ = true;
            return;
        }
        const Vector at = PositionOf(player);
        // The nearest start whose raid node can spawn (the level that runs).
        const StartSpot* nearest = nullptr;
        RaidNode* nearestNode = nullptr;
        float best = 1e30f;
        for (const StartSpot& s : g_starts) {
            RaidNode* node = nullptr;
            for (RaidNode& n : g_nodes)
                if (n.row && n.base && _stricmp(n.base->name.c_str(), s.row.c_str()) == 0 && !NodeAt(n.node->parent)) node = &n;  // the top node of the row
            node = LevelOf(node);
            if (!node || !CanSpawn(*node)) continue;
            const float d2 = Distance2(s.spawn->pos, at);
            if (d2 > kInformantMost * kInformantMost) continue;  // not streamed in (ours: by distance)
            if (d2 < best) {
                best = d2;
                nearest = &s;
                nearestNode = node;
            }
        }
        if (!nearest) {
            DropInformant();
            return;
        }
        if (informant_.squad == kNone) {
            if (best < kInformantLeast * kInformantLeast) return;  // only once the player is 80 m or more off
            SpawnInformant(*nearest, *nearestNode);
            return;
        }
        if (nearest != informantStart_) {
            DropInformant();
            return;
        }
        // wait_do_frame_active: his intro within 10 m on foot; a member fighting the player: dropped.
        const std::vector<BYTE*> members = attack_squads::Members(informant_.squad);
        if (members.empty()) {
            if (informant_.hadMembers) DropInformant();
            return;
        }
        informant_.hadMembers = true;
        for (BYTE* m : members)
            if (DispositionToPlayer(m) == kHostile) {
                DropInformant();
                return;
            }
        if (!introPlayed_ && OnFoot(player)) {
            BYTE* closest = nullptr;
            float d = kIntroReach * kIntroReach;
            for (BYTE* m : members)
                if (const float d2 = Distance2(PositionOf(m), at); d2 < d) {
                    d = d2;
                    closest = m;
                }
            if (closest && informantRow_) {
                introPlayed_ = true;
                GuerrillaPeople_ActivityIntro(HandleOf(closest), HandleOf(player), informantRow_->introAnim.c_str());
                if (!informantRow_->introLine.empty()) GuerrillaVoices_Play(closest, informantRow_->introLine.c_str(), -1);
            }
        }
        // The use (action 16) on the spot (player_is_near_offensive_raid_start: dist² <= 1.5), on foot.
        useHere_ = OnFoot(player) && Distance2(at, informantStart_->spawn->pos) <= kUseSquared;
        const bool use = ButtonHeld(UseAction(g_localPlayer), g_localPlayer);
        if (use && !useDown_ && useHere_) {
            useHere_ = false;
            StartAtNode(informantNode_->node->handle, "the player at its start");
        }
        useDown_ = use;
    }

    // spawn_new_raid_squad (0x7B2BC0): guerilla_squad_1/2/3 by the effective morale, WAIT at the spot; the flare.
    void SpawnInformant(const StartSpot& start, RaidNode& node) {
        const float morale = liberation::EffectiveMoralePercent(liberation::DistrictAt(start.spawn->pos));
        attack_squads::Order order;
        order.squad = morale >= 0.66f ? "guerilla_squad_3" : morale >= 0.33f ? "guerilla_squad_2" : "guerilla_squad_1";
        order.place = start.spawn->pos;
        order.orders = kWaitOrders;
        order.ownTeam = true;
        order.forceSpawn = true;
        order.atPlace = true;
        order.who = "a raid's informant";
        std::string why;
        if (attack_squads::Make(order, informant_, why) != attack_squads::Made::Made) return;
        informantStart_ = &start;
        informantNode_ = &node;
        informantRow_ = node.row;
        introPlayed_ = false;
        StartFlare(start.spawn->pos);
        rfa::LogDetail("Raid %s: the informant (%s) waits at %08X", node.row->name.c_str(), order.squad.c_str(), start.spawn->handle);
    }

    void DropInformant() {
        if (informant_.squad != kNone) {
            for (BYTE* m : attack_squads::Members(informant_.squad)) GuerrillaPeople_FollowerRemove(HandleOf(m));
            attack_squads::LetGo(informant_);  // request_despawn_all_members
        }
        informant_ = attack_squads::Squad{};
        informantStart_ = nullptr;
        informantNode_ = nullptr;
        informantRow_ = nullptr;
        introPlayed_ = false;
        StopFlare();
    }

    void StartFlare(const Vector& at) {
        StopFlare();
        const int number = EffectNumber(kFlareEffect);
        if (number < 0) return;
        const Vector where{at.x, at.y + 0.02f, at.z};
        flare_ = EffectsPlay(number, &where.x, kIdentity, true, kNone, -1, kNone, false, 0, 0);
        markers::TintedMarkerLook(flare_, markers::kGreen);  // the activity marker's colour (marker_looks.h)
    }
    void StopFlare() {
        if (flare_ >= 0)
            if (BYTE* effect = EffectObject(kWorld, nullptr, flare_)) StopEffect(effect, nullptr, 1);
        flare_ = -1;
    }

    void ResetRun() {
        n_ = nullptr;
        row_ = nullptr;
        targets_.clear();
        squads_.clear();
        demolitions_.clear();
        stragglers_.clear();
        watchers_.clear();
        noDamaged_.clear();
        for (int i = 0; i < kStates; ++i) attackerBoxes_[i] = defenderBoxes_[i] = kNone;
        attackerState_ = defenderState_ = 0;
        attackersAlive_ = defendersAlive_ = 0;
        startedAt_ = termination_ = 0;
        nextStat_ = nextReferee_ = nextBelief_ = nextNpc_ = pullInAt_ = 0;
        nextOrders_[0] = nextOrders_[1] = 0;
        leaveEndsAt_ = -1;
        fuseEndsAt_ = lastBlastAt_ = nextBlastAt_ = 0;
        explosion_ = nullptr;
        regionTurn_ = 0;
        startLine_ = 0;
        complete_ = attackerVictory_ = defenderVictory_ = skipDemolition_ = demolishing_ = cheered_ = false;
        attackOrdersGiven_ = killedInside_ = ended_ = awaitingResults_ = lost_ = false;
        playedVehicleEntry_ = false;
        vehicleLineAt_ = 0;
        scriptsRunning_ = false;
    }

    const bool offensive_;
    RaidNode* n_ = nullptr;
    const Row* row_ = nullptr;
    std::vector<unsigned> targets_;
    std::vector<RaidSquad> squads_;
    std::vector<Demolition> demolitions_;
    std::vector<Straggler> stragglers_;
    std::vector<DWORD> watchers_;
    std::set<DWORD> noDamaged_;
    unsigned attackerBoxes_[kStates] = {}, defenderBoxes_[kStates] = {};
    int attackerState_ = 0, defenderState_ = 0;
    int attackersAlive_ = 0, defendersAlive_ = 0;
    int startedAt_ = 0, termination_ = 0;
    int nextStat_ = 0, nextReferee_ = 0, nextBelief_ = 0, nextNpc_ = 0, pullInAt_ = 0;
    int nextOrders_[2] = {};
    int leaveEndsAt_ = -1;
    int fuseEndsAt_ = 0, lastBlastAt_ = 0, nextBlastAt_ = 0;
    const void* explosion_ = nullptr;
    int regionTurn_ = 0;
    int startLine_ = 0;
    bool complete_ = false, attackerVictory_ = false, defenderVictory_ = false, skipDemolition_ = false, demolishing_ = false, cheered_ = false;
    bool attackOrdersGiven_ = false, killedInside_ = false, ended_ = false, awaitingResults_ = false, lost_ = false;
    bool playedVehicleEntry_ = false;
    int vehicleLineAt_ = 0;
    bool scriptsRunning_ = false;
    std::set<std::string> scriptsUsed_;
    // The informant (kept between runs).
    attack_squads::Squad informant_{};
    const StartSpot* informantStart_ = nullptr;
    RaidNode* informantNode_ = nullptr;
    const Row* informantRow_ = nullptr;
    bool introPlayed_ = false;
    int flare_ = -1;
    bool useHere_ = false, useDown_ = true;
};

RaidActivity* g_defend = nullptr;
RaidActivity* g_attack = nullptr;

RaidActivity* OwnerOf(unsigned node) {
    const RaidNode* n = NodeAt(node);
    if (!n || !n->row) return nullptr;
    return n->row->defensive ? g_defend : g_attack;
}

void StartCommand() {
    if (!g_commandRunning) return;
    ParseArguments(2, 0);
    const std::string row = g_commandWord;
    if (row.empty()) {
        ConsolePrint("rfg_raid_start <row>: je_rd_02_level_1 .. je_rd_11_level_2, je_ro_01_level_1 .. je_ro_11_level_2\n");
        return;
    }
    const RaidNode* n = nullptr;
    for (const RaidNode& candidate : g_nodes)
        if (candidate.row && _stricmp(candidate.row->name.c_str(), row.c_str()) == 0) n = &candidate;
    RaidActivity* owner = n ? (n->row->defensive ? g_defend : g_attack) : nullptr;
    if (!owner) {
        ConsolePrint("rfg_raid_start: no raid row %s\n", row.c_str());
        return;
    }
    owner->Console(row.c_str());
}

}  // namespace

Activity* MakeRaidDefend() {
    static RaidActivity activity(RaidDefend);
    g_defend = &activity;
    return &activity;
}
Activity* MakeRaidAttack() {
    static RaidActivity activity(RaidAttack);
    g_attack = &activity;
    return &activity;
}

bool RaidNodeDone(unsigned node) {
    for (const RaidNode& n : g_nodes)
        if (n.node && n.node->handle == node) return n.completed;
    return false;
}
void RaidReloadProgress() { ReadProgress(); }
int RaidUsePrompt() { return g_attack ? g_attack->UsePrompt() : 0; }
void RaidChoose(int choice) {
    if (g_defend) g_defend->Choose(choice);
    if (g_attack) g_attack->Choose(choice);
}
bool RaidTakePlayerDeath() { return (g_defend && g_defend->TakePlayerDeath()) || (g_attack && g_attack->TakePlayerDeath()); }
bool RaidScreen(Screen& screen) { return (g_defend && g_defend->Fill(screen)) || (g_attack && g_attack->Fill(screen)); }
int RaidRings(GuerrillaCampaignMapRing* rings, int most) {
    int count = g_defend ? g_defend->Rings(rings, most) : 0;
    if (count == 0 && g_attack) count = g_attack->Rings(rings, most);
    return count;
}

// raid_register_object (activity_raid_register_target 0x784E60): each object a target of the node (no repeats), and of
// its raid-node children.
void RaidRegisterObject(unsigned node, const unsigned* objects) {
    if (!objects) return;
    std::vector<unsigned> nodes{node};
    for (const RaidNode& n : g_nodes)
        if (n.node && n.node->parent == node) nodes.push_back(n.node->handle);
    for (unsigned target : nodes) {
        std::vector<unsigned>& list = g_targets[target];
        for (const unsigned* o = objects; *o != kNone && list.size() < 128; ++o)
            if (std::find(list.begin(), list.end(), *o) == list.end()) list.push_back(*o);
    }
}
void RaidSetRegions(unsigned node, bool attackers, unsigned withdraw, unsigned standard, unsigned attack) {
    if (g_defend) g_defend->SetRegions(node, attackers, withdraw, standard, attack);
    if (g_attack) g_attack->SetRegions(node, attackers, withdraw, standard, attack);
}
// start_raid (activity_raid_start_raid 0x7998F0).
void RaidStart(unsigned node) {
    if (RaidActivity* owner = OwnerOf(node)) owner->StartAtNode(node, "a script's start_raid");
}
bool RaidAcceptSquad(unsigned squad) { return (g_defend && g_defend->AcceptSquad(squad)) || (g_attack && g_attack->AcceptSquad(squad)); }
bool RaidRunning() { return (g_defend && g_defend->IsActive()) || (g_attack && g_attack->IsActive()); }

// guerrilla_campaign's frame (the level in, the clock running): the raid scripts, a file a frame while the game's files
// are free.
void RaidScriptsFrame() { ReadScriptsWhenFree(); }

}  // namespace campaign::activities
