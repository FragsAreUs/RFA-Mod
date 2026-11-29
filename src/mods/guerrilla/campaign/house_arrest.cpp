// Guerrilla's house arrest (activity_house_arrest, mode HouseArrest; RM addresses), step 9b.
//
// Guerrilla's:
// - The table (house_arrest_system_init 0xAA7420, house_arrest_level_data::load 0xA905E0): activity_house_arrest.xtbl's
//   rows: the activity.xtbl row, the informant's intro line and animation, the reinforcements (squad, vehicle group,
//   delay), Hostage_Kill_Time (missing or 0: 8 h), the rewards. The nodes (object_house_arrest_node: house_arrest_type,
//   disabled until a mission enables it, completed in the save) and their start objects (object_activity_spawn), where
//   the informant stands.
// - WAIT (do_frame_start_up 0x7B2350), while no activity runs, the alert is green or yellow and house arrest can
//   initialize: the nearest start object whose node can spawn (not disabled or completed, its district not liberated);
//   with the player 80-200 m from it an informant is made there (informant_spawn 0x7B20B0: one person, WAIT orders,
//   civilian_squad_1, guerilla_squad_1 within 35 m of a safehouse), taken away beyond 200 m or when another start is
//   nearer. Within 5 m, on foot, the use key talks to him (player_start_house_arrest 0xA345B0): every other activity
//   killed, the run offered (start_activity_spawn 0x7A1C60: LOADING), his intro (the row's line and animation:
//   ai_scripting_trigger_behavior_on_character, AI_SB_ACTIVITY_INTRO), his squad let go, a GPS marker on the house.
// - initialize (0x798840): the layers' objects made ("At Init" for every row), its hostage points (the layer's npc spawn
//   nodes of the Hostages group; none: the run ends), its guards' squad nodes, its restricted areas enabled
//   (enable_restricted_areas 0x798330), the reinforcements listed; READY.
// - READY (activity_do_frame_ready 0x798430): each hostage made within 80 m (across) of its point and taken away beyond
//   100 m (do_frame_hostage_spawn 0x76E150: tied up, kneeling, the civilian team, hit points x 2.5); dropped after 60 s
//   with the player more than 100 m (across) from the house unless it's his GPS target; every 250 ms: every hostage dead
//   (the run starts without its panel), or none alive more than 75 m away and an EDF of the house fighting the player
//   (or killed by him): the run starts 1 s later.
// - Freeing (report_action_node_end 0x76DCA0, report_recruitment 0x7A1B70): the player's use at a hostage ("free
//   prisoner"): untied, the player's team, his escort (follows him, rides with him; at most 4); the first freeing starts
//   the run, the reinforcements' clock and the layer's roadblocks.
// - activity_start (0x7AD800): every hostage made, the tip House_Arrest, the kill timer (Hostage_Kill_Time).
// - RUNNING (activity_do_frame_active 0x7B60E0), once one is freed: a hostage more than 100 m (across) from the player
//   dies; beyond 75 m, ACT_HA_LEAVING_HOSTAGE (4 s, 15 s apart). The reinforcements at their delays at the layer's spawn
//   regions, ATTACK orders on the player (do_frame_reinforcements 0x7B25C0). The kill timer out: the hostages turned to
//   the player's team, so the EDF shoot them (check_hostage_execution_timer 0x76D620).
// - Delivery (go_into_safehouse, notify_npc_at_safehouse 0x76DB10): with the player inside a safehouse, a hostage on
//   foot (or in a stopped vehicle) leaves him and walks in: rescued.
// - The end (process_results 0x758B30, every 250 ms: every hostage rescued or dead): one rescued is a win (the tip
//   Guerrilla_Action_Complete; EDF control down, morale = Morale_Increase - 5 a hostage not rescued - 5 a hostage the
//   player killed; the node completed); none rescued, a loss (the results screen: THE HOSTAGES DIED / YOU DIED; its exit:
//   -5 morale a hostage the player killed). The player's death: the same check (a death after a rescue is a win).
// - clean_house (0x7A9070): the reinforcements and guards let go, tied hostages taken away, freed ones left to the world,
//   the restricted areas disabled, the GPS marker off, the informant gone.
//
// - The HUD (9d): render_icons 0x783220 (READY, STARTING, RUNNING; until every hostage is freed): the sticky
//   MAP_ELEMENT_HOUSE_ICON_ALWAYS_SHOW at the house; the start objects' icons are the world build's map icons (the
//   minimap's "housearrest" rule: alert yellow at most, 80 m and more away). Each tied hostage's ground marker, the
//   effect gp_marker_target_a (enable_objective_highlights 0x76E3F0), a freed one's highlight. The corner panel
//   (hud_ui_missions_get_activity_house_arrest_info 0x8C5A60): HOUSE ARREST, get_subtitle 0x76D540 (FREE THE HOSTAGES;
//   FIND A LARGER VEHICLE, the player's seats fewer than the living hostages and him; TAKE THE HOSTAGES TO A SAFEHOUSE),
//   each hostage's state (activity_house_arrest_hostage_status 0x783410: 0 tied or not made, 1 freed, 2 rescued, 3
//   dead, 4 in the player's vehicle, 5 hurt since the last look); a win's COMPLETE stamp (6 s).
//
// Here: all of the above, with guerrilla_people's hostages (made by character, tied up) and followers (Guerrilla's
// escort: on foot and into the player's vehicle, into a safehouse), and roadblocks.cpp's roadblocks (je_ha_04, 05).
// Not yet: the voice lines (logged), the hostages' chat, the replay's RETRY (the results screen's EXIT only for now), the 7 rows
// a mission enables (activity_enable_specific: with the missions).
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "activity_base.h"
#include "attack_squads.h"
#include "handle_kinds.h"
#include "hud/hud_api.h"
#include "people/people_api.h"
#include "campaign_api.h"
#include "liberation.h"
#include "marker_looks.h"
#include "messages.h"
#include "restricted_areas.h"
#include "roadblocks.h"
#include "save.h"
#include "script_engine.h"
#include "tables.h"
#include "world_objects.h"
#include "voices/voices_api.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace campaign::activities {
namespace {

constexpr unsigned kNone = 0xFFFFFFFF;
// Guerrilla's: the informant made 80-200 m from his start (3D, do_frame_start_up), talked to within 5 m (3D); a hostage
// made within 80 m (across) of its point and taken away beyond 100 m; Hostage_death_distance 100 (across: a freed one
// farther dies; the warning at 0.75 of it; READY's start check at 0.75 of it); an offer dropped after 60 s with the
// player 100 m (across) from the house; 250 ms between looks; the start 1 s after the fight began; the warning 4 s, 15 s
// apart; hit points x 2.5; 5 morale a hostage; at most 3 hostages; Hostage_Kill_Time's default 8 h.
constexpr float kInformantMost = 200.0f, kInformantLeast = 80.0f, kTalkReach = 5.0f;
constexpr float kHostageIn = 80.0f, kHostageOut = 100.0f, kHostageDeath = 100.0f, kWarnShare = 0.75f;
constexpr float kDropDistance = 100.0f;
constexpr int kDropMs = 60000, kPollMs = 250, kStartDelayMs = 1000, kLeavingEveryMs = 15000;
constexpr float kHostageHealth = 2.5f, kKillPenalty = 5.0f;
constexpr size_t kMostHostages = 3;
constexpr int kDefaultKillTimeMs = 8 * 60 * 60 * 1000;
// Ours: the use key frees a hostage within this (Guerrilla's action node offered its use within 15 m and then put the
// player on its spot; here the player walks up to the hostage himself).
constexpr float kFreeReach = 2.5f;
// Armageddon's orders (0x110212C): Attack 3, Wait 10.
constexpr int kAttackOrders = 3, kWaitOrders = 10;
// Objects: a human's vehicle (+0x1160), its team (+0x13B4); the teams (both games' numbers).
constexpr DWORD kInVehicle = 0x1160, kTeam = 0x13B4, kHandle = 0x68;
constexpr int kCivilians = 2, kMarauders = 3;
// Ours: the informant stays for his intro (custom_activity_intro_action: up to 10 s to reach the player, the turn, the
// animation and 10 s more), then his squad is let go; at most this long.
constexpr int kIntroMostMs = 25000, kIntroLeastMs = 1000;
// The objective highlights (convoy.cpp's): Guerrilla's NEUTRAL and ACTIVITY purposes as Armageddon's waypoint.
auto const HighlightAdd = reinterpret_cast<void(__cdecl*)(unsigned handle, int purpose, int style)>(0x914C30);
auto const HighlightRemove = reinterpret_cast<void(__cdecl*)(unsigned handle)>(0x914D20);
constexpr int kHighlightWaypoint = 0, kHighlightDefaultStyle = -1;
// The use key, as the game reads it (area_defense.cpp's).
auto const UseAction = reinterpret_cast<int(__cdecl*)(int player)>(0x4E1B70);
auto const ButtonHeld = reinterpret_cast<bool(__cdecl*)(int action, int player)>(0x4E4800);
auto& g_localPlayer = *reinterpret_cast<const int*>(0x11C0580);
// Effects (delivery.cpp's): the number by name, played at a place, stopped. A tied hostage's ground marker
// (Hostage_effect_info: gp_marker_target_a, the world build's rfg_ copy), at its knees.
auto const EffectNumber = reinterpret_cast<int(__cdecl*)(const char* name)>(0x4EF370);
using EffectsPlayFn = int(__cdecl*)(int effect, const float* where, const float* turn, bool looping, DWORD host, int hostTag, DWORD source,
                                    bool onCamera, DWORD unused1, DWORD unused2);
auto const EffectsPlay = reinterpret_cast<EffectsPlayFn>(0x4EB460);
auto const EffectObject = reinterpret_cast<BYTE*(__fastcall*)(void* world, void* unused, int handle)>(0x4D4360);
auto const StopEffect = reinterpret_cast<void(__fastcall*)(BYTE* effect, void* unused, int style)>(0x4F7AA0);
void* const kWorld = reinterpret_cast<void*>(0x1870630);
const char* const kMarkerEffect = "rfg_gp_marker_target_a";
constexpr float kMarkerUp = 0.02f;
// The map's icons (MAP_ELEMENT_HOUSE_ICON_ALWAYS_SHOW: ui_map_icon_house_arrest, on the world map too; the courier's colour).
const char* const kHousePicture = "ui_map_icon_house_arrest";
constexpr unsigned long kIconColour = 0xFFFFFFFF;
constexpr DWORD kHitPoints = 0xF24;  // a human's now (a float)
// A human killed outright (kill_regions.cpp's: a damage record, 0x42E960, given to the human damage 0x85E0C0 with -1).
auto const DamageInfoInit = reinterpret_cast<void(__thiscall*)(void* info)>(0x42E960);
auto const HumanDamage = reinterpret_cast<float(__cdecl*)(void* info)>(0x85E0C0);
// The console's commands (the courier's).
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
    return reinterpret_cast<IsDeadFn>((*reinterpret_cast<void***>(object))[4])(object);  // is_killed
}
bool OnFoot(const void* human) { return *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(human) + kInVehicle) == kNone; }
int TeamOf(const void* human) { return *reinterpret_cast<const int*>(static_cast<const BYTE*>(human) + kTeam); }

void KillHuman(BYTE* human) {
    alignas(8) BYTE damage[0x30];
    DamageInfoInit(damage);
    *reinterpret_cast<BYTE**>(damage + 0x0) = human;
    *reinterpret_cast<void**>(damage + 0x4) = nullptr;
    *reinterpret_cast<float*>(damage + 0x8) = -1.0f;  // dies whatever its health
    *reinterpret_cast<int*>(damage + 0xC) = 0;
    HumanDamage(damage);
}

// ---- The data

// One reinforcement_data: its squad, vehicle group ("" on foot), delay from the first freeing.
struct Reinforcement {
    std::string squad, group;
    int delayMs = 0;
};

// One activity_house_arrest.xtbl row.
struct Row {
    std::string name, baseData;
    int level = 0;
    std::string introLine, introAnimation;  // intro_info: intro_voice_line, into_anim_action
    std::vector<Reinforcement> reinforcements;
    int killTimeMs = kDefaultKillTimeMs;
    Rewards rewards;
};

// A place from house_arrest.txt: op (x y z, then right, up, forward).
struct Place {
    float op[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1};
    Vector At() const { return Vector{op[0], op[1], op[2]}; }
};

// A hostage point (or a body's): its npc spawn node, its parent (the house), its human group, its chance.
struct Point {
    unsigned node = kNone, parent = kNone;
    std::string group;
    float chance = 1.0f;
    Place place;
};

// A house: its node and start object (the campaign's markers), its row, and its layers' objects.
struct House {
    const world::Object* node = nullptr;
    const world::Object* start = nullptr;
    Row* row = nullptr;
    const BaseData* base = nullptr;
    std::vector<Point> hostages, bodies;
    std::vector<unsigned> guardNodes, areas, roadblockNodes;
    bool hasInformant = false;
    std::string civilian, guerrilla, marauder;  // the informant's squads ("-": none)
    Place informantPlace;
    std::string action;                          // the first action node under the start ("-": none)
    Place actionPlace;
    bool disabled = false, completed = false;
};

std::vector<Row> g_rows;
std::vector<House> g_houses;
bool g_loaded = false, g_haveTable = false;
// The human groups the points name (house_arrest.txt's group lines: spawn_group_human.xtbl's), with their characters.
std::vector<std::pair<std::string, std::vector<std::string>>> g_groups;

// srm_pick_loaded_human_info (RM 0xB583E0): one of the group's characters the game has loaded, at random; "" for none.
std::string PickLoaded(const std::string& group) {
    for (const auto& [name, characters] : g_groups) {
        if (_stricmp(name.c_str(), group.c_str()) != 0) continue;
        std::vector<const std::string*> loaded;
        for (const std::string& character : characters)
            if (GuerrillaPeople_CharacterLoaded(character.c_str())) loaded.push_back(&character);
        return loaded.empty() ? std::string() : *loaded[static_cast<size_t>(rand()) % loaded.size()];
    }
    return std::string();
}

Row* FindRow(const std::string& name) {
    for (Row& row : g_rows)
        if (_stricmp(row.name.c_str(), name.c_str()) == 0) return &row;
    return nullptr;
}
House* FindHouse(const std::string& set) {
    for (House& house : g_houses)
        if (house.row && _stricmp(house.row->name.c_str(), set.c_str()) == 0) return &house;
    return nullptr;
}
House* HouseAt(unsigned node) {
    for (House& house : g_houses)
        if (house.node && house.node->handle == node) return &house;
    return nullptr;
}

std::string SaveSection(unsigned handle) { return save::ForObject("house_arrest", handle); }

bool ReadPlace(std::istringstream& in, Place& place) {
    for (float& f : place.op)
        if (!(in >> f)) return false;
    return true;
}

bool True(const std::string& text) { return text == "1" || _stricmp(text.c_str(), "true") == 0 || _stricmp(text.c_str(), "yes") == 0; }

void LoadTable() {
    std::vector<tables::Element> rows;
    if (!tables::Load("activity_house_arrest", rows)) {
        rfa::Log("House arrest: no activity_house_arrest.xtbl in mods\\guerrilla_campaign\\tables (build the people again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    for (const tables::Element& element : rows) {
        Row row;
        row.name = element.Text("Name");
        if (row.name.empty()) continue;
        row.baseData = element.Text("base_activity_data");
        row.level = (std::max)(0, element.Int("Level", 0));
        if (const tables::Element* intro = element.Child("intro_info")) {
            row.introLine = intro->Text("intro_voice_line");
            row.introAnimation = intro->Text("into_anim_action");
        }
        const tables::Element* list = element.Child("reinforcement_list");
        if (!list) continue;  // house_arrest_level_data::load: required, else the row is dropped
        for (const tables::Element* data : list->Children("reinforcement_data")) {
            Reinforcement r;
            r.squad = data->Text("squad_def");
            r.group = data->Text("vehicle_group");
            r.delayMs = (std::max)(0, static_cast<int>(data->Number("spawn_delay", 0.0f) * 1000.0f));
            if (!r.squad.empty()) row.reinforcements.push_back(r);
        }
        const float killTime = element.Number("Hostage_Kill_Time", 0.0f);
        row.killTimeMs = killTime > 0.0f ? static_cast<int>(killTime * 1000.0f) : kDefaultKillTimeMs;
        if (const tables::Element* rewards = element.Child("Standard_Rewards")) {
            row.rewards.control = rewards->Number("EDF_Control_Reduction", 0.0f);
            row.rewards.morale = rewards->Number("Morale_Increase", 0.0f);
            row.rewards.salvage = rewards->Int("Salvage_Reward", 0);
        }
        g_rows.push_back(row);
    }
}

// house_arrest.txt (the world build's: GuerrillaHouseArrest).
void LoadHouses() {
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\house_arrest.txt");
    if (!file) {
        rfa::Log("House arrest: no mods\\guerrilla_world\\house_arrest.txt (the world built before house arrests: build the world again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    int hostages = 0, informants = 0;
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string kind, set;
        if (!(in >> kind) || kind[0] == ';' || !(in >> set)) continue;
        if (kind == "group") {
            for (char& c : set)
                if (c == '_') c = ' ';
            std::vector<std::string> characters;
            for (std::string character; in >> character;) characters.push_back(character);
            g_groups.emplace_back(set, characters);
            continue;
        }
        House* house = FindHouse(set);
        if (!house) continue;
        if (kind == "hostage" || kind == "body") {
            Point point;
            std::string node, parent;
            if (!(in >> node >> parent >> point.group >> point.chance) || !ReadPlace(in, point.place)) continue;
            point.node = static_cast<unsigned>(strtoul(node.c_str(), nullptr, 16));
            point.parent = static_cast<unsigned>(strtoul(parent.c_str(), nullptr, 16));
            for (char& c : point.group)
                if (c == '_') c = ' ';
            if (kind == "body") {
                house->bodies.push_back(point);
            } else if (house->hostages.size() < kMostHostages) {  // load_single_hostage_node: 3 at most
                house->hostages.push_back(point);
                ++hostages;
            }
        } else if (kind == "guards") {
            std::string node;
            if (in >> node) house->guardNodes.push_back(static_cast<unsigned>(strtoul(node.c_str(), nullptr, 16)));
        } else if (kind == "area") {
            std::string area;
            if (in >> area) house->areas.push_back(static_cast<unsigned>(strtoul(area.c_str(), nullptr, 16)));
        } else if (kind == "roadblock") {
            std::string node, type;
            int ownOrient = 0;
            Place place;
            if (!(in >> node >> type >> ownOrient) || !ReadPlace(in, place)) continue;
            for (char& c : type)
                if (c == '_') c = ' ';
            const unsigned handle = static_cast<unsigned>(strtoul(node.c_str(), nullptr, 16));
            roadblocks::AddNode(handle, type, ownOrient != 0, place.op);
            house->roadblockNodes.push_back(handle);
        } else if (kind == "informant") {
            std::string start;
            if (!(in >> start >> house->civilian >> house->guerrilla >> house->marauder) || !ReadPlace(in, house->informantPlace)) continue;
            if (!(in >> house->action) || !ReadPlace(in, house->actionPlace)) house->action = "-";
            house->hasInformant = true;
            ++informants;
        }
    }
    rfa::LogDetail("House arrest: house_arrest.txt: %d hostage points, %d informants' start objects", hostages, informants);
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    LoadTable();
    // The nodes and their start objects (the campaign's markers), by their row.
    for (const world::Object* node : world::OfClass("object_house_arrest_node")) {
        House house;
        house.node = node;
        house.row = FindRow(node->Property("house_arrest_type"));
        house.disabled = True(node->Property("disabled"));
        if (house.row) house.base = FindBaseData(house.row->baseData);
        g_houses.push_back(house);
    }
    for (const world::Object* start : world::OfClass("object_activity_spawn")) {
        const std::string type = start->Property("activity_type");
        for (House& house : g_houses)
            if (house.row && _stricmp(house.row->name.c_str(), type.c_str()) == 0) house.start = start;
    }
    LoadHouses();
    int ready = 0;
    for (const House& house : g_houses)
        if (house.row && house.base && house.start && house.hasInformant && !house.hostages.empty()) ++ready;
    g_haveTable = ready > 0;
    rfa::LogDetail("House arrest: %u activity_house_arrest.xtbl rows, %u nodes (%d with their row, start object, informant and hostages; %d disabled until a mission)",
                   static_cast<unsigned>(g_rows.size()), static_cast<unsigned>(g_houses.size()), ready,
                   static_cast<int>(std::count_if(g_houses.begin(), g_houses.end(), [](const House& h) { return h.disabled; })));
}

void ReadProgress() {
    for (House& house : g_houses)
        if (house.node) house.completed = save::Int(SaveSection(house.node->handle).c_str(), "complete", 0) != 0;
}

bool Liberated(int district) {
    const liberation::District* d = liberation::GetDistrict(district);
    return d && d->liberated;
}

// object_house_arrest_node::can_spawn (0xA18230): not disabled, not completed, its district not liberated (the final
// mission isn't ported).
bool CanSpawn(const House& house) {
    if (!house.node || !house.row || !house.base || !house.start || !house.hasInformant || house.hostages.empty()) return false;
    if (house.disabled || house.completed) return false;
    return !Liberated(liberation::DistrictAt(house.node->pos));
}

// The voice lines in person (guerrilla_voices, step 12c): a person's own persona says one of Guerrilla's lines. The
// persona lines' names (0x1695040): HA_HOSTAGE_FREED act_ha_00A_safehouse, HA_HOSTAGE_THANK act_ha_00A_thanks; the
// informant's from the row (intro_voice_line). The tied-up calls (help, help_to_pc, the EDF's help_res), the chat
// (follow_pc) and the vehicle complaint (veh_complain) aren't played yet (their timers aren't ported).
void Line(const char* what, const char* line, unsigned person) {
    if (!line || !*line) return;
    const void* human = person != 0xFFFFFFFF ? ObjectFromHandle(person) : nullptr;
    const int status = human ? GuerrillaVoices_Play(human, line, -1) : -1;
    rfa::LogDetail("House arrest: voice line %s %s%s", what, line, status == 0 ? "" : status < 0 ? ": nobody to say it" : ": not played (the voices part's answer)");
}

// ---- The run

// A hostage (house_arrest_hostage_info): its point, its person once made, its flags.
struct Hostage {
    const Point* point = nullptr;
    unsigned person = kNone;
    std::string character;  // the group's character it was made as
    bool spawned = false, freed = false, rescued = false, killed = false, highlighted = false;
    bool noneLoaded = false;  // its group had no character loaded at its last try
    int marker = -1;          // its ground marker effect while tied (-1 none)
    float health = -1.0f;     // its hit points at the last look
    bool hurt = false;        // it lost some since the last look (the panel's 5)
};

class HouseArrestActivity : public Activity {
public:
    HouseArrestActivity() : Activity(HouseArrest, true, false) {}

    void Reset() override {
        Activity::Reset();
        ResetRun();
    }

    // level_init (0x7824B0): no run, no informant (its squad went with the old level).
    void LevelInit() override {
        static bool commandAdded = false;
        if (!commandAdded) {
            commandAdded = true;
            RegisterCommand(g_startCommand, nullptr, "rfg_ha_start", "Starts one of Guerrilla's house arrests from its node now (je_ha_01, je_ha_04, ...)", 3,
                            &StartCommand);
        }
        Activity::LevelInit();
        Load();
        ReadProgress();
        ResetRun();
        stampEndsAt_ = -1;
        informant_ = leaving_ = attack_squads::Squad{};
        informantHouse_ = nullptr;
        informantHighlighted_ = false;
        useDown_ = true;
    }

    // Every death (activity_register_death): a hostage the player killed counts against the morale.
    bool Listens() const override { return house_ != nullptr; }
    void RegisterDeath(void* victim, void* killer) override {
        if (!house_ || !victim) return;
        const unsigned handle = *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(victim) + kHandle);
        if (!guardKilled_ && killer && PlayerControlled(killer) && !house_->guardNodes.empty() &&
            GuerrillaPeople_FromNodes(handle, house_->guardNodes.data(), static_cast<int>(house_->guardNodes.size())))
            guardKilled_ = true;
        for (Hostage& h : hostages_)
            if (h.person == handle && !h.killed) {
                h.killed = true;
                if (killer && PlayerControlled(killer)) {
                    ++killedByPlayer_;
                    rfa::LogDetail("House arrest %s: the player killed a hostage (%s)", Name(), h.character.c_str());
                }
            }
    }

    // The use prompt (Guerrilla's icon 1, the default hand): at the informant, or at a tied hostage.
    int UsePrompt() const { return talkTo_ || freeAt_ >= 0 ? 1 : 0; }

    // The results screen's answer: EXIT (activity_house_arrest_exit 0x7AD940): -5 morale a hostage the player killed,
    // then the end and the clean-up. (RETRY is taken as EXIT until the replay is ported.)
    void Choose(int choice) {
        if (!awaitingResults_) return;
        awaitingResults_ = false;
        rfa::LogDetail("House arrest %s: the results screen's %s%s", Name(), choice == 1 ? "first hint" : "second hint",
                       choice == 1 ? " (RETRY: not ported, taken as EXIT)" : "");
        ExitPenalty();
        End();
    }

    // The player's death timer ran out while a run is offered or running (activity_house_arrest_process_player_death
    // 0x758C10): the results as they are (a death after a rescue is a win). True when it took the death.
    bool TakePlayerDeath() {
        if (!house_ || (state_ != State::Ready && state_ != State::Running)) return false;
        rfa::LogDetail("House arrest %s: the player died", Name());
        ProcessResults(PlayerDied);
        return awaitingResults_;
    }

    // render_icons (0x783220): until every hostage is freed, the house's sticky icon.
    int MapIcons(GuerrillaCampaignIcon* icons, int most) const override {
        if (!house_ || most <= 0) return 0;
        bool allFreed = true;
        for (const Hostage& h : hostages_) allFreed = allFreed && (h.freed || h.killed || h.rescued);
        if (allFreed) return 0;
        GuerrillaCampaignIcon& icon = icons[0];
        icon.x = house_->node->pos.x;
        icon.y = house_->node->pos.y;
        icon.z = house_->node->pos.z;
        icon.picture = kHousePicture;
        icon.placement = 1;  // sticky
        icon.color = kIconColour;
        icon.onWorldMap = 1;
        return 1;
    }

    // get_icon_image_name: the minimap's bitmap 23.
    const char* IconImageName() const override { return kHousePicture; }

    // For guerrilla_hud: the corner panel while it runs (unless it started with every hostage dead: no panel), and the
    // COMPLETE stamp for 6 s after a win, over the panel as it was at the end.
    bool Fill(Screen& screen) const {
        if (house_ && state_ == State::Running && !noPanel_) {
            Panel(screen);
            return true;
        }
        const int now = GameTime();
        if (stampEndsAt_ <= now || stampEndsAt_ - now > kResultStampMs) return false;
        screen = stampPanel_;
        screen.success = true;
        screen.result = "MISS_COMPLETE_MALE";
        screen.elapsedMs = stampEndsAt_ - now;
        return true;
    }

    void Console(const char* row) {
        House* house = FindHouse(row);
        if (!house) {
            ConsolePrint("rfg_ha_start: no house arrest %s (je_ha_01 .. je_ha_15)\n", row);
            return;
        }
        if (!CanBuild(*house)) {
            ConsolePrint("rfg_ha_start: %s has no hostages, start object or informant in the world build (build the world again)\n", row);
            return;
        }
        // A test word: the activities' cooldown is skipped when nothing else stops the start (as rfg_cu_start).
        if (CooldownLeft() > 0.0f && !AnyRunning() && liberation::AlertLevel() < handles::AlertRed) {
            rfa::Log("rfg_ha_start: the activities' cooldown (%.0f s more) skipped for %s", CooldownLeft(), row);
            ClearCooldown();
        }
        if (StartAt(*house, "the console")) ConsolePrint("House arrest %s: offered (go to the house)\n", row);
        else ConsolePrint("House arrest %s: not offered now (another activity, the cooldown or the alert)\n", row);
    }

protected:
    // activity_initialize (0x798840): its layers' objects are made (Activity::Initialize, "At Init"); its points, its
    // guards, its restricted areas, its reinforcements.
    bool Initialize() override {
        House* house = HouseAt(node_);
        if (!house || house->hostages.empty()) return false;  // no hostage: the run ends
        if (!Activity::Initialize()) return false;
        ResetRun();
        house_ = house;
        for (const Point& point : house->hostages) {
            Hostage h;
            h.point = &point;
            hostages_.push_back(h);
        }
        for (unsigned area : house->areas)
            if (!restricted_areas::SetDisabled(area, false)) rfa::Log("House arrest %s: its restricted area %08X isn't in restricted_areas.txt", Name(), area);
        reinforcementsLeft_ = house->row->reinforcements.size();
        reinforcementMade_.assign(house->row->reinforcements.size(), false);
        allReinforcements_ = reinforcementsLeft_ == 0;
        if (house->row && house->base) LoadScripts();
        rfa::LogDetail("House arrest %s: offered: %u hostages, %u guard squads, %u restricted areas, %u reinforcements", Name(),
                       static_cast<unsigned>(hostages_.size()), static_cast<unsigned>(house->guardNodes.size()), static_cast<unsigned>(house->areas.size()),
                       static_cast<unsigned>(house->row->reinforcements.size()));
        return true;
    }

    // WAIT: the informant (do_frame_start_up).
    void FrameInactive(float) override {
        LeavingFrame();
        StartUpFrame(false);
    }

    // READY (activity_do_frame_ready 0x798430).
    void FrameReady(float) override {
        LeavingFrame();
        if (!house_) return;
        const int now = GameTime();
        void* player = Player();
        if (!player) return;
        const Vector at = PositionOf(player);
        HostagesFrame(false, at);
        BodiesFrame(at);
        FreeingFrame(at);
        if (state_ != State::Ready) return;
        // Not the GPS's target, 60 s offered and the player 100 m (across) from the house: dropped.
        if (stateTime_ * 1000.0f > kDropMs && Across2(at, house_->node->pos) > kDropDistance * kDropDistance && !GpsOnHouse()) {
            rfa::LogDetail("House arrest %s: offered 60 s, the player %.0f m away: dropped", Name(), sqrtf(Across2(at, house_->node->pos)));
            Kill();
            return;
        }
        if (now < nextLook_) return;
        nextLook_ = now + kPollMs;
        int alive = 0, dead = 0;
        for (const Hostage& h : hostages_) (h.killed ? dead : alive)++;
        if (alive == 0) {
            // count_prisoners: all dead before the start: it starts without its panel (and ends at its first look).
            if (dead > 0) {
                noPanel_ = true;
                if (!BeginStartUp()) Kill();
            } else {
                Kill();
            }
            return;
        }
        if (startAt_ >= 0) {
            if (now >= startAt_ && !BeginStartUp()) Kill();
            return;
        }
        // Every living hostage within 75 m (across) and an EDF of the house fighting the player: the start in 1 s.
        for (const Hostage& h : hostages_) {
            if (h.killed) continue;
            const Vector where = h.spawned ? HostagePlace(h) : h.point->place.At();
            if (Across2(where, at) > kHostageDeath * kWarnShare * kHostageDeath * kWarnShare) return;
        }
        if (GuardsFighting(player)) {
            startAt_ = now + kStartDelayMs;
            rfa::LogDetail("House arrest %s: the house's EDF are fighting the player: the run starts in 1 s", Name());
        }
    }

    // activity_start (0x7AD800): every hostage made, the tip, the kill timer.
    bool Start() override {
        if (!Activity::Start()) return false;
        startedAt_ = GameTime();
        killAt_ = startedAt_ + house_->row->killTimeMs;
        warnAt_ = 0;
        if (house_->row) ActivateScripts();
        void* player = Player();
        for (Hostage& h : hostages_)
            if (!h.spawned && !h.killed) MakeHostage(h);
        messages::Tip("House_Arrest", 2000);
        rfa::LogDetail("House arrest %s: the run starts (kill timer %d s)%s", Name(), house_->row->killTimeMs / 1000, player ? "" : " with no player");
        return true;
    }

    // RUNNING (activity_do_frame_active 0x7B60E0).
    void FrameActive(float) override {
        LeavingFrame();
        if (!house_ || awaitingResults_) return;
        const int now = GameTime();
        void* player = Player();
        if (!player) return;
        const Vector at = PositionOf(player);
        HostagesFrame(true, at);
        FreeingFrame(at);
        if (state_ != State::Running) return;
        DeliveryFrame();
        ReinforcementsFrame(now, player);
        // check_hostage_execution_timer: the kill timer out, the hostages are the EDF's to shoot.
        if (!executed_ && now >= killAt_) {
            executed_ = true;
            bool anyUnmade = false;
            for (Hostage& h : hostages_) {
                if (!h.spawned && !h.killed && !h.rescued) anyUnmade = true;
                if (BYTE* person = Person(h); person && !h.killed && !h.rescued) GuerrillaPeople_SetTeam(h.person, TeamOf(player));
            }
            rfa::LogDetail("House arrest %s: the kill timer is out: the hostages are turned to the player's team (the EDF shoot them)", Name());
            if (anyUnmade) {
                ProcessResults(Failed);
                return;
            }
        }
        if (now < nextLook_) return;
        nextLook_ = now + kPollMs;
        int done = 0, rescued = 0, dead = 0;
        for (const Hostage& h : hostages_) {
            if (h.rescued) ++rescued;
            if (h.killed) ++dead;
            if (h.spawned && (h.rescued || h.killed)) ++done;
        }
        // all_hostages_dead / all_hostages_saved: every one made and rescued or dead.
        if (dead == static_cast<int>(hostages_.size()) || done == static_cast<int>(hostages_.size()))
            ProcessResults(rescued > 0 ? Success : HostagesKilled);
    }

    void RecordVictory(const Rewards&) override {
        if (victoryRecorded_ || !house_) return;
        Panel(stampPanel_);
        stampEndsAt_ = GameTime() + kResultStampMs;
        messages::Tip("Guerrilla_Action_Complete", 2000);
        int rescued = 0;
        for (const Hostage& h : hostages_) rescued += h.rescued ? 1 : 0;
        // record_victory (0x7B6240): morale less 5 a hostage not rescued and 5 a hostage the player killed, in whole points.
        Rewards rewards = house_->row->rewards;
        rewards.morale = truncf(rewards.morale - kKillPenalty * static_cast<float>(hostages_.size() - rescued) - kKillPenalty * static_cast<float>(killedByPlayer_));
        house_->completed = true;
        save::SetInt(SaveSection(house_->node->handle).c_str(), "complete", 1);
        const int district = district_;
        district_ = liberation::DistrictAt(house_->node->pos);
        Activity::RecordVictory(rewards);
        district_ = district;
        rfa::LogDetail("House arrest %s: won, %d of %u rescued (EDF control -%.0f, morale %+.0f)", Name(), rescued, static_cast<unsigned>(hostages_.size()),
                       rewards.control, rewards.morale);
    }

    // activity_end (0x7AD880): end_common and clean_house.
    void End() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        CleanHouse(false);
        Activity::End();
        ResetRun();
    }

    // activity_kill (0x7AD8A0): the same, the hostages taken away too.
    void Kill() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        CleanHouse(true);
        Activity::End();
        ResetRun();
    }

private:
    const char* Name() const { return house_ && house_->row ? house_->row->name.c_str() : "?"; }

    // get_subtitle (0x76D540): not all freed, FREE THE HOSTAGES; all freed and the player in a vehicle with fewer seats
    // than the living hostages and him, FIND A LARGER VEHICLE; else TAKE THE HOSTAGES TO A SAFEHOUSE.
    const char* Subtitle() const {
        for (const Hostage& h : hostages_)
            if (!h.freed && !h.killed && !h.rescued) return "ACT_HA_FREE";
        return GuerrillaPeople_FollowerSeatsShort() ? "ACT_HA_LARGER_VEHICLE" : "ACT_HA_RESCUE";
    }

    // activity_house_arrest_hostage_status (0x783410): 0 tied (or not made), 1 freed, 2 rescued, 3 dead, 4 in the
    // player's vehicle, 5 hurt since the last look; -1 none.
    int HostageStatus(size_t i) const {
        if (i >= hostages_.size()) return -1;
        const Hostage& h = hostages_[i];
        if (h.killed) return 3;
        if (h.rescued) return 2;
        if (h.hurt) return 5;
        if (!h.freed) return 0;
        return GuerrillaPeople_FollowerState(h.person) == kFollowerRiding ? 4 : 1;
    }

    // hud_ui_missions_get_activity_house_arrest_info (0x8C5A60).
    void Panel(Screen& screen) const {
        screen = {};
        screen.mode = HouseArrest;
        screen.screen = 2;
        screen.title = "ACT_HA_NAME";
        screen.objective = Subtitle();
        for (size_t i = 0; i < 3; ++i) screen.hostage[i] = std::to_string(HostageStatus(i));
    }

    void ResetRun() {
        house_ = nullptr;
        hostages_.clear();
        reinforcements_.clear();
        reinforcementMade_.clear();
        reinforcementsLeft_ = 0;
        allReinforcements_ = false;
        killedByPlayer_ = 0;
        nextLook_ = 0;
        startAt_ = -1;
        startedAt_ = firstFreedAt_ = -1;
        killAt_ = -1;
        warnAt_ = 0;
        executed_ = false;
        guardKilled_ = false;
        noPanel_ = false;
        awaitingResults_ = false;
        freeAt_ = -1;
        scriptsLoaded_ = false;
        safehouseMarked_ = false;
        bodiesMade_ = false;
        bodies_.clear();
    }

    bool CanBuild(const House& house) const {
        return house.node && house.row && house.base && house.start && house.hasInformant && !house.hostages.empty();
    }

    // activity_house_arrest_start (0x7AD8C0): every other activity killed, the run offered at the node.
    bool StartAt(House& house, const char* how) {
        if (!CanBuild(house) || state_ != State::Wait || !CanInitialize()) return false;
        for (int mode = 1; mode < kModes; ++mode)
            if (Activity* other = Get(static_cast<Mode>(mode)); other && other != this && other->GetState() != State::Wait) other->KillNow();
        int district = liberation::DistrictAt(house.node->pos);
        if (district < 0) district = liberation::PlayerDistrict();
        if (!StartSpawn(house.node->handle, house.base, district)) return false;
        rfa::LogDetail("House arrest %s: offered (%s) at node %08X", house.row->name.c_str(), how, house.node->handle);
        // The informant's intro, then his squad let go (after the intro's time); the GPS on the house.
        if (informantHouse_ == &house && Intro()) {
            if (informantHighlighted_ && informantPerson_ != kNone) HighlightRemove(informantPerson_);
            informantHighlighted_ = false;
            leaving_ = informant_;
            leavingPerson_ = informantPerson_ != kNone ? informantPerson_ : IntroPerson();
            leavingAt_ = GameTime() + kIntroMostMs;
            leavingFrom_ = GameTime();
            informant_ = attack_squads::Squad{};
            informantHouse_ = nullptr;
            informantPerson_ = kNone;
            talkTo_ = false;
        } else {
            ReleaseInformant();
        }
        GuerrillaHud_AddPlayerMarker(house.node->pos.x, house.node->pos.y, house.node->pos.z, 0);
        return true;
    }

    // ---- The informant (do_frame_start_up 0x7B2350)

    void StartUpFrame(bool force) {
        talkTo_ = false;
        void* player = Player();
        const bool can = g_haveTable && player && NoneActive() && state_ == State::Wait && CanInitialize() && liberation::AlertLevel() <= handles::AlertYellow;
        if (!can) {
            ReleaseInformant();
            useDown_ = true;
            return;
        }
        const Vector at = PositionOf(player);
        // get_nearest_activity: the nearest start object (3D) whose node can spawn.
        House* nearest = nullptr;
        float best = 0.0f;
        for (House& house : g_houses) {
            if (!CanSpawn(house)) continue;
            const float d2 = Distance2(house.start->pos, at);
            if (!nearest || d2 < best) {
                nearest = &house;
                best = d2;
            }
        }
        if (informant_.squad == kNone) {
            if (!nearest || best > kInformantMost * kInformantMost || (best < kInformantLeast * kInformantLeast && !force)) return;
            SpawnInformant(*nearest, player);
            return;
        }
        // do_frame_start_up_active: the same start, within 200 m, else he goes.
        if (nearest != informantHouse_ || best > kInformantMost * kInformantMost) {
            ReleaseInformant();
            return;
        }
        const std::vector<BYTE*> members = attack_squads::Members(informant_.squad);
        BYTE* informant = members.empty() ? nullptr : members[0];
        if (informant && !informantHighlighted_) {
            informantPerson_ = *reinterpret_cast<const DWORD*>(informant + kHandle);
            HighlightAdd(informantPerson_, kHighlightWaypoint, kHighlightDefaultStyle);
            informantHighlighted_ = true;
        }
        // player_is_near_house_arrest_node: within 5 m (3D), on foot.
        talkTo_ = informant && !IsDead(informant) && OnFoot(player) && Distance2(PositionOf(informant), at) < kTalkReach * kTalkReach;
        const bool use = ButtonHeld(UseAction(g_localPlayer), g_localPlayer);
        if (use && !useDown_ && talkTo_) {
            talkTo_ = false;
            StartAt(*informantHouse_, "the player talked to its informant");
        }
        useDown_ = use;
    }

    // informant_spawn (0x7B20B0): civilian_squad_1, or guerilla_squad_1 by a safehouse; WAIT at the start (Guerrilla's
    // AMBIENT_ACTION at the start's first action node: Armageddon has no action nodes, so WAIT there, facing its way).
    void SpawnInformant(House& house, void* player) {
        const bool marauder = player && TeamOf(player) == kMarauders;
        const std::string& squad = marauder ? house.marauder : house.guerrilla != "-" ? house.guerrilla : house.civilian;
        const Place& place = house.action != "-" ? house.actionPlace : house.informantPlace;
        attack_squads::Order order;
        order.squad = squad;
        order.place = place.At();
        order.orders = kWaitOrders;
        order.atPlace = true;
        order.ownTeam = true;
        order.orientation = place.op + 3;
        order.who = "a house arrest's informant";
        std::string why;
        switch (attack_squads::Make(order, informant_, why)) {
        case attack_squads::Made::Made:
            informantHouse_ = &house;
            informantHighlighted_ = false;
            informantPerson_ = kNone;
            rfa::LogDetail("House arrest %s: its informant (%s) at its start object, %.0f m from the player", house.row->name.c_str(), squad.c_str(),
                           player ? sqrtf(Distance2(PositionOf(player), place.At())) : 0.0f);
            return;
        case attack_squads::Made::Failed:
            RFA_LOG_FIRST(8, "House arrest %s: no informant (%s)", house.row->name.c_str(), why.c_str());
            return;
        case attack_squads::Made::Wait:
            return;
        }
    }

    // release_and_reset_squad (0x76DAA0): his highlight off, his squad let go (it goes once unseen).
    void ReleaseInformant() {
        if (informantHighlighted_ && informantPerson_ != kNone) HighlightRemove(informantPerson_);
        informantHighlighted_ = false;
        informantPerson_ = kNone;
        if (informant_.squad != kNone) attack_squads::LetGo(informant_);
        informant_ = attack_squads::Squad{};
        informantHouse_ = nullptr;
        talkTo_ = false;
    }

    // start_activity_spawn (0x7A1C60): the row's intro line and animation on the informant, at the player
    // (ai_scripting_trigger_behavior_on_character, AI_SB_ACTIVITY_INTRO: Armageddon's custom_activity_intro_action).
    // True when it runs (the informant is kept for it).
    bool Intro() {
        const std::vector<BYTE*> members = attack_squads::Members(informant_.squad);
        if (members.empty() || !informantHouse_) return false;
        const Row& row = *informantHouse_->row;
        if (row.introLine.empty() || row.introAnimation.empty()) return false;
        const unsigned person = *reinterpret_cast<const DWORD*>(members[0] + kHandle);
        Line("intro", row.introLine.c_str(), person);  // custom_activity_intro_action's play_voice_line (Armageddon's has none)
        void* player = Player();
        const unsigned target = player ? *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(player) + kHandle) : kNone;
        if (!GuerrillaPeople_ActivityIntro(person, target, row.introAnimation.c_str())) {
            rfa::Log("House arrest %s: the informant's intro (%s) didn't run", row.name.c_str(), row.introAnimation.c_str());
            return false;
        }
        rfa::LogDetail("House arrest %s: the informant's intro (%s)", row.name.c_str(), row.introAnimation.c_str());
        return true;
    }

    // The informant after his intro: let go once it has ended (his AI's behaviour no longer the intro's) or its time is
    // up (in any state).
    void LeavingFrame() {
        if (leaving_.squad == kNone) return;
        const int now = GameTime();
        if (now < leavingAt_ && (now - leavingFrom_ < kIntroLeastMs || GuerrillaPeople_ActivityIntroRunning(leavingPerson_))) return;
        GuerrillaPeople_ActivityIntroStop(leavingPerson_);
        attack_squads::LetGo(leaving_);
        leaving_ = attack_squads::Squad{};
        leavingPerson_ = kNone;
    }

    unsigned IntroPerson() const {
        const std::vector<BYTE*> members = attack_squads::Members(informant_.squad);
        return members.empty() ? kNone : *reinterpret_cast<const DWORD*>(members[0] + kHandle);
    }

    // ---- The hostages

    BYTE* Person(const Hostage& h) const {
        if (h.person == kNone) return nullptr;
        BYTE* person = static_cast<BYTE*>(ObjectFromHandle(h.person));
        return person;
    }
    Vector HostagePlace(const Hostage& h) const {
        BYTE* person = Person(h);
        return person ? PositionOf(person) : h.point->place.At();
    }

    // do_spawn_hostage (0x76DD30, object_npc_spawn_node::spawn_child_object 0xA94340): one of its group's characters
    // that the game has loaded, at random (srm_pick_loaded_human_info 0xB583E0; none loaded: none made), tied up, the
    // civilian team, hit points x 2.5. False when none was made.
    bool MakeHostage(Hostage& h) {
        if (h.noneLoaded) return false;
        h.character = PickLoaded(h.point->group);
        if (h.character.empty()) {
            // READY tries again once the player has been beyond 100 m; RUNNING counts it killed (do_frame_hostages).
            h.noneLoaded = true;
            RFA_LOG_FIRST(8, "House arrest %s: none of the human group %s is loaded: no hostage at %08X", Name(), h.point->group.c_str(), h.point->node);
            return false;
        }
        const unsigned person = GuerrillaPeople_MakePerson(h.character.c_str(), h.point->place.op, kCivilians);
        if (person == kNone) {
            RFA_LOG_FIRST(8, "House arrest %s: the game made no hostage %s", Name(), h.character.c_str());
            return false;
        }
        h.person = person;
        h.spawned = true;
        GuerrillaPeople_SetHealthShare(person, kHostageHealth);
        GuerrillaPeople_TieUp(person, 1);
        ShowMarker(h);
        rfa::LogDetail("House arrest %s: hostage %s made at its point %08X, tied up", Name(), h.character.c_str(), h.point->node);
        return true;
    }

    // The layer's other npc spawn nodes (dead_body: je_ha_14's dead civilian): one of its group's loaded characters,
    // made dead, once, as the player comes within the hostages' reach.
    void BodiesFrame(const Vector& player) {
        if (bodiesMade_ || house_->bodies.empty()) return;
        if (Across2(house_->node->pos, player) > kHostageIn * kHostageIn) return;
        bodiesMade_ = true;
        for (const Point& body : house_->bodies) {
            const std::string character = PickLoaded(body.group);
            if (character.empty()) continue;
            const unsigned person = GuerrillaPeople_MakePerson(character.c_str(), body.place.op, kCivilians);
            if (BYTE* human = person != kNone ? static_cast<BYTE*>(ObjectFromHandle(person)) : nullptr) {
                KillHuman(human);
                bodies_.push_back(person);
            }
        }
    }

    void ShowMarker(Hostage& h) {
        if (h.marker >= 0) return;
        const int number = EffectNumber(kMarkerEffect);
        if (number < 0) {
            RFA_LOG_FIRST(2, "House arrest: the effect %s isn't built (editor\\GuerrillaBuilder.exe build world makes it); no hostage markers", kMarkerEffect);
            return;
        }
        const float turn[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        const Vector at{h.point->place.op[0], h.point->place.op[1] + kMarkerUp, h.point->place.op[2]};
        h.marker = EffectsPlay(number, &at.x, turn, true, kNone, -1, kNone, false, 0, 0);
        markers::TintedMarkerLook(h.marker, markers::kOrange);  // enable_objective_highlights: Highlight_colors[1]
    }
    void HideMarker(Hostage& h) {
        if (h.marker >= 0)
            if (BYTE* effect = EffectObject(kWorld, nullptr, h.marker)) StopEffect(effect, nullptr, 1);
        h.marker = -1;
    }

    void RemoveHostage(Hostage& h) {
        HideMarker(h);
        if (h.highlighted && h.person != kNone) HighlightRemove(h.person);
        h.highlighted = false;
        if (h.person != kNone) GuerrillaPeople_RemovePerson(h.person);
        h.person = kNone;
        h.spawned = false;
    }

    // do_frame_hostages (READY and RUNNING): READY makes and takes them away by the player's distance; RUNNING, once one
    // is freed, kills one left behind and warns before; a dead one is marked.
    void HostagesFrame(bool running, const Vector& player) {
        const int now = GameTime();
        bool warned = false;
        for (Hostage& h : hostages_) {
            if (h.killed || h.rescued) continue;
            BYTE* person = Person(h);
            if (h.spawned && !person) {  // gone (not rescued): killed
                h.killed = true;
                HideMarker(h);
                if (h.highlighted) HighlightRemove(h.person);
                h.highlighted = false;
                rfa::LogDetail("House arrest %s: hostage %s is gone", Name(), h.character.c_str());
                continue;
            }
            if (person && IsDead(person)) {
                h.killed = true;
                HideMarker(h);
                if (h.highlighted) HighlightRemove(h.person);
                h.highlighted = false;
                GuerrillaPeople_FollowerRemove(h.person);
                rfa::LogDetail("House arrest %s: hostage %s died", Name(), h.character.c_str());
                continue;
            }
            if (person) {
                const float health = *reinterpret_cast<const float*>(person + kHitPoints);
                h.hurt = h.health >= 0.0f && health < h.health;
                h.health = health;
            }
            if (!running && !h.freed) {
                // do_frame_hostage_spawn: made within 80 m (across), taken away beyond 100 m.
                const float d2 = Across2(h.point->place.At(), player);
                if (!h.spawned && d2 > kHostageOut * kHostageOut) h.noneLoaded = false;  // tried again from here on
                if (!h.spawned && d2 < kHostageIn * kHostageIn) MakeHostage(h);
                else if (h.spawned && d2 > kHostageOut * kHostageOut) {
                    rfa::LogDetail("House arrest %s: hostage %s taken away (the player %.0f m off)", Name(), h.character.c_str(), sqrtf(d2));
                    RemoveHostage(h);
                }
                continue;
            }
            if (running && !h.spawned) {
                // spawn_all_hostages at the start; one of a group with none loaded counts as killed.
                if (!MakeHostage(h) && h.noneLoaded) {
                    h.killed = true;
                    rfa::LogDetail("House arrest %s: a hostage never made (none of %s loaded): counted dead", Name(), h.point->group.c_str());
                }
                continue;
            }
            if (!running || firstFreedAt_ < 0 || !person) continue;
            // Left behind: beyond 100 m (across) killed; beyond 75 m the warning, 15 s apart.
            const float d2 = Across2(PositionOf(person), player);
            if (d2 > kHostageDeath * kHostageDeath) {
                rfa::LogDetail("House arrest %s: hostage %s left %.0f m behind: killed", Name(), h.character.c_str(), sqrtf(d2));
                KillHuman(person);
            } else if (d2 > kHostageDeath * kWarnShare * kHostageDeath * kWarnShare && now >= warnAt_ && !warned) {
                warned = true;
                warnAt_ = now + kLeavingEveryMs;
                messages::Primary("ACT_HA_LEAVING_HOSTAGE");  // (hud_message_add, 4 s: the HUD's own time for a primary message)
            }
        }
    }

    // The player's use at a tied hostage (report_action_node_end 0x76DCA0, report_recruitment 0x7A1B70): untied, the
    // player's team, his follower; the first freeing starts the run (and its reinforcements' clock).
    void FreeingFrame(const Vector& at) {
        freeAt_ = -1;
        void* player = Player();
        if (!player || !OnFoot(player)) {
            useDown_ = true;
            return;
        }
        float best = kFreeReach * kFreeReach;
        for (size_t i = 0; i < hostages_.size(); ++i) {
            const Hostage& h = hostages_[i];
            BYTE* person = Person(h);
            if (h.freed || h.killed || !person) continue;
            const float d2 = Distance2(PositionOf(person), at);
            if (d2 < best) {
                best = d2;
                freeAt_ = static_cast<int>(i);
            }
        }
        const bool use = ButtonHeld(UseAction(g_localPlayer), g_localPlayer);
        if (use && !useDown_ && freeAt_ >= 0) Free(hostages_[static_cast<size_t>(freeAt_)], player);
        useDown_ = use;
    }

    void Free(Hostage& h, void* player) {
        h.freed = true;
        HideMarker(h);
        if (!h.highlighted) {
            HighlightAdd(h.person, kHighlightWaypoint, kHighlightDefaultStyle);  // report_recruitment: NEUTRAL / ARROW
            h.highlighted = true;
        }
        GuerrillaPeople_PlayerAction("free prisoner");
        GuerrillaPeople_TieUp(h.person, 0);
        GuerrillaPeople_SetTeam(h.person, TeamOf(player));
        if (!GuerrillaPeople_FollowerAdd(h.person, 1)) rfa::Log("House arrest %s: hostage %s couldn't follow the player (four follow him already)", Name(), h.character.c_str());
        rfa::LogDetail("House arrest %s: hostage %s freed", Name(), h.character.c_str());
        if (firstFreedAt_ < 0) {
            firstFreedAt_ = GameTime();
            if (state_ == State::Ready && !BeginStartUp()) Kill();
            // do_spawn_post (0x7987D0): the layer's roadblocks (roadblocks.cpp).
            for (unsigned node : house_->roadblockNodes) roadblocks::Spawn(node);
        }
        // All freed: the GPS on the nearest safehouse (render_icons, once, unless a mission's marker is up).
        bool allFreed = true;
        for (const Hostage& other : hostages_) allFreed = allFreed && (other.freed || other.killed);
        if (allFreed && !safehouseMarked_) {
            safehouseMarked_ = true;
            for (const Hostage& other : hostages_)  // play_house_arrest_line: the first living hostage
                if (!other.killed && other.person != kNone) {
                    Line("freed", "act_ha_00A_safehouse", other.person);
                    break;
                }
            const Vector at = PositionOf(player);
            float safehouse[3];
            if (GuerrillaHud_NearestSafehouse(at.x, at.z, safehouse)) GuerrillaHud_AddPlayerMarker(safehouse[0], safehouse[1], safehouse[2], 0);
        }
    }

    // Delivery (notify_npc_at_safehouse 0x76DB10): a follower who walked into the safehouse the player is in.
    void DeliveryFrame() {
        for (Hostage& h : hostages_) {
            if (!h.freed || h.rescued || h.killed || h.person == kNone) continue;
            if (GuerrillaPeople_FollowerState(h.person) != kFollowerDelivered) continue;
            h.rescued = true;
            if (h.highlighted) HighlightRemove(h.person);
            h.highlighted = false;
            Line("thanks", "act_ha_00A_thanks", h.person);
            rfa::LogDetail("House arrest %s: hostage %s walked into the safehouse: rescued", Name(), h.character.c_str());
        }
    }

    // A guard of the house fighting the player (READY's start check: is_ha_npc, the activity_ha flag on the members of
    // the squads of its squad_node_list, whose combat target is the player, or who the player killed): the people the
    // layer's guard nodes made.
    bool GuardsFighting(void* player) const {
        if (guardKilled_) return true;
        if (house_->guardNodes.empty()) return false;
        const unsigned playerHandle = *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(player) + kHandle);
        return GuerrillaPeople_FromNodesFighting(house_->guardNodes.data(), static_cast<int>(house_->guardNodes.size()), playerHandle) != 0;
    }

    // ---- The reinforcements (do_frame_reinforcements 0x7B25C0)

    void ReinforcementsFrame(int now, void* player) {
        if (firstFreedAt_ < 0 || allReinforcements_) return;
        const std::vector<Reinforcement>& list = house_->row->reinforcements;
        for (size_t i = 0; i < list.size(); ++i) {
            if (reinforcementMade_[i] || now - firstFreedAt_ < list[i].delayMs) continue;
            reinforcementMade_[i] = true;  // once, made or not (Guerrilla nulls the entry after its one try)
            --reinforcementsLeft_;
            SpawnReinforcement(list[i], player);
        }
        allReinforcements_ = reinforcementsLeft_ == 0;
        for (attack_squads::Squad& squad : reinforcements_) {
            const std::vector<BYTE*> members = attack_squads::Members(squad.squad);
            if (!members.empty()) attack_squads::Chase(squad, static_cast<BYTE*>(player));
        }
    }

    // spawn_reinforcement (0x7B2470): at one of the house's layer's spawn regions (find_spawn_region: a loaded one, at
    // random), ATTACK orders on the player.
    void SpawnReinforcement(const Reinforcement& r, void* player) {
        std::vector<const world::Object*> regions;
        for (const world::Object* region : world::OfClass("object_spawn_region"))
            if (_stricmp(region->Property("layer").c_str(), house_->row->name.c_str()) == 0) regions.push_back(region);
        if (regions.empty()) {
            rfa::LogDetail("House arrest %s: no spawn region in its layers: %s not sent", Name(), r.squad.c_str());
            return;
        }
        const world::Object* region = regions[static_cast<size_t>(rand()) % regions.size()];
        attack_squads::Order order;
        order.squad = r.squad;
        order.group = r.group;
        order.place = region->pos;
        order.target = *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(player) + kHandle);
        order.orders = kAttackOrders;
        order.forceSpawn = true;
        order.who = "a house arrest's reinforcement";
        attack_squads::Squad squad;
        std::string why;
        if (attack_squads::Make(order, squad, why) == attack_squads::Made::Made) {
            reinforcements_.push_back(squad);
            rfa::LogDetail("House arrest %s: reinforcement %s sent from its spawn region %08X", Name(), squad.what.c_str(), region->handle);
        } else {
            rfa::LogDetail("House arrest %s: reinforcement %s not sent (%s)", Name(), r.squad.c_str(), why.empty() ? "the game made none" : why.c_str());
        }
    }

    // ---- The end

    // process_results (0x758B30): one rescued is a win; else a loss and the results screen.
    void ProcessResults(EndReason reason) {
        int rescued = 0;
        for (const Hostage& h : hostages_) rescued += h.rescued ? 1 : 0;
        if (rescued > 0) {
            RecordVictory(Rewards{});
            End();
            return;
        }
        RecordLoss();
        rfa::LogDetail("House arrest %s: lost (%s)", Name(), reason == PlayerDied ? "the player died" : "no hostage rescued");
        GuerrillaHudActivityResults results{};
        results.size = sizeof(results);
        results.mode = HouseArrest;
        results.success = 0;
        results.reason = reason == PlayerDied ? static_cast<int>(PlayerDied) : static_cast<int>(HostagesKilled);
        awaitingResults_ = GuerrillaHud_ActivityComplete(&results) != 0;
        if (!awaitingResults_) {
            ExitPenalty();
            End();
        }
    }

    // activity_house_arrest_exit: only when nothing was rescued, -5 morale a hostage the player killed (the player's
    // district).
    void ExitPenalty() {
        if (killedByPlayer_ > 0) liberation::ChangeMorale(-kKillPenalty * static_cast<float>(killedByPlayer_), liberation::PlayerDistrict());
    }

    // clean_house (0x7A9070).
    void CleanHouse(bool killing) {
        if (!house_) return;
        for (attack_squads::Squad& squad : reinforcements_)
            if (squad.squad != kNone) attack_squads::LetGo(squad);
        reinforcements_.clear();
        // The guards' squads despawned (MEDIUM: as a let-go squad, once unseen).
        if (!house_->guardNodes.empty()) {
            unsigned squads[16];
            const int count = GuerrillaPeople_SquadsFromNodes(house_->guardNodes.data(), static_cast<int>(house_->guardNodes.size()), squads, 16);
            for (int i = 0; i < count; ++i) {
                attack_squads::Squad guards;
                guards.squad = squads[i];
                guards.hadMembers = true;
                attack_squads::LetGo(guards);
            }
        }
        for (Hostage& h : hostages_) {
            HideMarker(h);
            if (h.person == kNone) continue;
            if (h.highlighted) HighlightRemove(h.person);
            h.highlighted = false;
            BYTE* person = Person(h);
            GuerrillaPeople_FollowerRemove(h.person);
            // Tied up and alive (or the kill's: every live one): taken away; the others are left to the world.
            if (person && !IsDead(person) && (killing || !h.freed)) GuerrillaPeople_RemovePerson(h.person);
            else if (person && !IsDead(person)) GuerrillaPeople_LeaveToGame(h.person);
        }
        for (unsigned node : house_->roadblockNodes) roadblocks::Cleanup(node);  // clean_house: cleanup_roadblock
        for (unsigned body : bodies_) GuerrillaPeople_RemovePerson(body);
        bodies_.clear();
        for (unsigned area : house_->areas) restricted_areas::SetDisabled(area, true);
        if (GuerrillaHud_HasPlayerMarker()) GuerrillaHud_RemovePlayerMarker();
        UnloadScripts();
        ReleaseInformant();
    }

    // ---- The scripts: the row's file (terr01_<row>.scriptx, the world build's): its house's restore runs as it's read
    // (as the offer loads: restoration At Init), its managed group (je_ha_05's) set running at the start.
    void LoadScripts() {
        if (scriptsLoaded_ || !house_) return;
        const std::string file = "terr01_" + house_->row->name + ".scriptx";
        if (!script::LoadFile(file.c_str())) {
            RFA_LOG_FIRST(4, "House arrest %s: its script %s %s", Name(), file.c_str(), script::WhyNotRead());
            return;
        }
        scriptsLoaded_ = true;
        rfa::LogDetail("House arrest %s: script %s read", Name(), file.c_str());
    }
    void ActivateScripts() {
        if (!scriptsLoaded_ || !house_ || !house_->base) return;
        for (const std::string& group : house_->base->scriptGroups) {
            const int running = script::ActivateGroup(group.c_str());
            rfa::LogDetail("House arrest %s: its script group %s: %d scripts running", Name(), group.c_str(), running);
        }
    }
    void UnloadScripts() {
        if (!scriptsLoaded_ || !house_ || !house_->base) return;
        scriptsLoaded_ = false;
        for (const std::string& group : house_->base->scriptGroups) script::TerminateGroup(group.c_str());
    }

    // Whether the GPS points at the house (the offer isn't dropped while it does).
    bool GpsOnHouse() const { return GuerrillaHud_HasPlayerMarker() != 0; }

    House* house_ = nullptr;
    std::vector<Hostage> hostages_;
    std::vector<attack_squads::Squad> reinforcements_;
    std::vector<bool> reinforcementMade_;
    size_t reinforcementsLeft_ = 0;
    bool allReinforcements_ = false;
    int killedByPlayer_ = 0;
    int nextLook_ = 0;            // do_frame_polling_period
    int startAt_ = -1;            // the start timer (1 s after the fight began)
    int startedAt_ = -1, firstFreedAt_ = -1;  // post_spawn_duration: the first freeing
    int killAt_ = -1;             // hostage_kill_timer
    int warnAt_ = 0;              // leaving_hostage_message_timer
    bool executed_ = false;
    bool guardKilled_ = false;    // the player killed one of the house's guards
    bool noPanel_ = false;        // does_not_have_interface
    bool awaitingResults_ = false;
    int freeAt_ = -1;             // the tied hostage the use key frees now, -1 none
    bool scriptsLoaded_ = false;
    bool safehouseMarked_ = false;
    bool bodiesMade_ = false;
    std::vector<unsigned> bodies_;
    // The informant (start_up_squad_handle) and the house he stands for.
    attack_squads::Squad informant_{};
    attack_squads::Squad leaving_{};  // the informant after his intro, let go once it ends (or at leavingAt_)
    int leavingAt_ = 0, leavingFrom_ = 0;
    unsigned leavingPerson_ = kNone;
    House* informantHouse_ = nullptr;
    unsigned informantPerson_ = kNone;
    bool informantHighlighted_ = false;
    bool talkTo_ = false;
    bool useDown_ = true;
    // A win's stamp (kept past the run's end, not by ResetRun): the panel at the end, until when.
    Screen stampPanel_{};
    int stampEndsAt_ = -1;
};

HouseArrestActivity* g_houseArrest = nullptr;

void StartCommand() {
    if (!g_commandRunning) return;
    ParseArguments(2, 0);
    const std::string row = g_commandWord;
    if (row.empty()) {
        ConsolePrint("rfg_ha_start <row>: je_ha_01 .. je_ha_15\n");
        return;
    }
    if (g_houseArrest) g_houseArrest->Console(row.c_str());
}

}  // namespace

Activity* MakeHouseArrest() {
    static HouseArrestActivity activity;
    g_houseArrest = &activity;
    return &activity;
}

bool HouseArrestNodeDone(unsigned node) {
    for (const House& house : g_houses)
        if ((house.node && house.node->handle == node) || (house.start && house.start->handle == node)) return house.completed;
    return false;
}
bool HouseArrestScreen(Screen& screen) { return g_houseArrest && g_houseArrest->Fill(screen); }
void HouseArrestReloadProgress() { ReadProgress(); }
int HouseArrestUsePrompt() { return g_houseArrest ? g_houseArrest->UsePrompt() : 0; }
void HouseArrestChoose(int choice) {
    if (g_houseArrest) g_houseArrest->Choose(choice);
}
bool HouseArrestTakePlayerDeath() { return g_houseArrest && g_houseArrest->TakePlayerDeath(); }

}  // namespace campaign::activities
