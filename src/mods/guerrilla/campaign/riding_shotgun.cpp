// Guerrilla's riding shotgun ("Collateral Damage": activity_vehicle_rail_data, mode VehicleRail; RM addresses), step 10c.
//
// Guerrilla's:
// - The tables (system_init 0x7B90A0): activity_riding_shotgun.xtbl's rows (load_riding_shotgun_table 0x799E60: Name,
//   Caption, Base_Data, Vrail_data (a vehicle_rail_data.xtbl row: vehicle_rails.cpp), Target_Score and Par_Score,
//   Max_Civ_Penalty (a percentage) and Max_Civilians, Vehicle_hit_points, Activity_Start_Radio_Message,
//   Standard_Rewards, Extra_reward); riding_shotgun_story.xtbl's chapters (load_riding_shotgun_story_table 0x7B8E00:
//   their sections of Jorge's lines). The nodes (object_riding_shotgun_node: riding_shotgun_type, completed in the save);
//   the story's chapter (1 at the start, saved; it moves on with each win, whichever row).
// - The offer (activity_do_frame_inactive 0x7A9960, can_be_started 0x7A2750: no activity running, no mission, its own
//   state WAIT, the cooldown over, the alert green or yellow): a flare and a map icon at each node that can spawn (not
//   completed, its district not liberated). No informant: within 20 m of the nearest such node Jorge's radio line
//   (act_rs_01A_jorge_intro before any node is completed, else the row's start line; once each approach, again past
//   30 m); within 5 m on foot the use key (action 14) starts it (activity_riding_shotgun_start 0x7A2710:
//   start_activity_spawn at the node).
// - initialize (0x79A1A0), READY (0x770EE0: the player on foot within 5 m of the node: begin_start_up), start (0x7AEB70:
//   the layers "At Start", the script group running, the rail the node's patrol (its last point the drop-off), every
//   mover's importance ignored, Mason's call).
// - RUNNING's sub-states (0x7B8BD0): PRE_SPAWN (Jorge answers), DO_SPAWN (his squad and car at the layer's VRail Spawn
//   dummy, PATROL on the rail; 30 s to make them), WAIT_JORGE (his car within 15 m (across) of the rail's start: his
//   "go" line, 30 s to get in), WAIT_PLAYER (15 s left: bored; 30 s up with the player 5 m from Jorge, or the player
//   hurt Jorge: he leaves, the run ends; the player in his car: the car no longer invulnerable, the diversions
//   suspended, temporary morale on at 0, the tip Riding_Shotgun (3 s), the building-damaged listener on: RUNNING),
//   RUNNING (0x7B8440: the car alive and the player out of it: the end, "you left the area"; else the rail; at the
//   drop-off (COMPLETE_WAIT) at 2 m/s or less the player asked out; COMPLETE: the end; FAILED ignored), WAIT_SPLASH.
// - The score (the listeners, only while RUNNING before the drop-off): the player's damage, in millions of credits
//   (activity_register_damage_get_cost, importance left out): EDF soldiers killed, structures (damage to hostile
//   buildings, their rest at once when destroyed), vehicles (hostile ones' damage, their hit points from 750 down at
//   once); colonists and guerrillas killed add Max_Civ_Penalty / Max_Civilians to a penalty (at most Max_Civ_Penalty),
//   taken off as that share of the base score (each to the hundredth). The player's own car: Jorge's 30 %, 60 % and
//   on-fire lines; an EDF building destroyed: his line.
// - The end (determine_reward_and_end 0x7B3340): to the drop-off and the score at Target_Score: the tip
//   Guerrilla_Action_Complete, EDF control -40 and morale +10 (+ Extra_reward if the score beat Par_Score), the next
//   story chapter, the node completed, the victory; else a loss (YOU FAILED TO CAUSE ENOUGH DAMAGE at the drop-off; else
//   YOU LEFT THE AREA, or YOU DIED). The results screen (AC 5, Collateral Damage), then the end (0x7AEE80: Jorge's bye
//   after a win, Mason's after a loss; 0x7AEC50: every roadblock taken away, the temporary morale off, the rail
//   released, Jorge gone, importance back, every building damaged during the ride rebuilt, no modal cooldown).
// - While the ride runs (activity_vrail_is_riding_shotgun_running 0x75AB00): no seat change, a destroyed building
//   counts for nothing (no propaganda, no destroyed table, no salvage).
//
// Here: all of the above, with vehicle_rails.cpp's rail (Armageddon's patrol driving), guerrilla_vehicles' riders.cpp
// (the gun seat, no seat change), roadblocks.cpp (CleanupAll), mayhem.cpp's DamageCost (importance left out while
// SetIgnoreImportance), district_sources' skip while it runs. je_rs_06's script turns traffic off and its "traffic back
// on" names je_rs_07's node (a Guerrilla data bug): here je_rs_06's own end turns it back on (the user's choice).
// The voices (guerrilla_voices, step 12c): the start, intro and Jorge's answer over the radio (OFFCAM, the HUD's
// JENKINS), Mason's two (PCM01), the rest and the story by Jorge in person (JORGE).
// The HUD (10d): the start flares, Jorge's map icon, the corner panel, the exit question (riders.cpp's, with
// Armageddon's popup). Not yet: Jorge's yell and taunt animations, the
// replay's RETRY (taken as EXIT), the stats, the backpack hidden while riding, the car ignoring vehicles' explosions.
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "activity_base.h"
#include "alert_sources.h"
#include "attack_squads.h"
#include "handle_kinds.h"
#include "hud/hud_api.h"
#include "people/people_api.h"
#include "vehicles/vehicles_api.h"
#include "campaign_api.h"
#include "liberation.h"
#include "marker_looks.h"
#include "messages.h"
#include "roadblocks.h"
#include "save.h"
#include "script_engine.h"
#include "tables.h"
#include "vehicle_rails.h"
#include "world_objects.h"
#include "voices/voices_api.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <deque>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace campaign::activities {
namespace {

constexpr unsigned kNone = 0xFFFFFFFF;
// Guerrilla's: the start line within 20 m (armed again past 30 m), the use within 5 m, READY's start within 5 m; 30 s
// to make Jorge; his car within 15 m (across) of the rail's start; 30 s to get in (the bored line at 15 s left), the
// player 5 m from Jorge; the exit asked at 2 m/s; a vehicle's last 750 hit points counted at once; the tips' times.
constexpr float kStartLine = 20.0f, kStartLineAgain = 30.0f, kUseReach = 5.0f, kJorgeArrived = 15.0f, kNearJorge = 5.0f, kExitSpeed = 2.0f;
constexpr int kSpawnMs = 30000, kBoardMs = 30000, kBoredMs = 15000;
constexpr int kPreSpawnMostMs = 20000;  // ours: PRE_SPAWN waits for Mason's call at most this long
constexpr int kVehicleFloor = 750;
constexpr int kRidingTipMs = 3000, kCompleteTipMs = 2000;
constexpr float kScoreScale = 1.0f;  // 0x1651384
// Objects: a human's vehicle (+0x1160), team (+0x13B4); an object's handle, type, subtype, parent; a mover's team; a
// vehicle's hit points and flags (+0x4FB0 bit 30 on fire, Guerrilla's layout).
constexpr DWORD kHumanVehicle = 0x1160, kTeam = 0x13B4, kHandle = 0x68, kParent = 0x6C, kObjectType = 0x7A, kObjectSubtype = 0x7B, kMoverTeam = 0x12E;
constexpr DWORD kMostHitPoints = 0x4D14, kHitPoints = 0x4D18, kVehicleFlags = 0x4FB0, kOnFire = 1u << 30;
constexpr int kHuman = 0, kMover = 2, kVehicle = 3;
constexpr int kGeneralMover = 0, kRfgMover = 1;
constexpr int kGuerrillas = 0, kEdf = 1, kCivilians = 2;  // the teams (both games' numbers)
constexpr int kHostile = 0, kNoDisposition = 2, kFriendly = 3;  // human_team_dispositions
auto const Disposition = reinterpret_cast<int(__cdecl*)(int team, int other)>(0x8A0460);
auto const RequestExit = reinterpret_cast<bool(__cdecl*)(BYTE* human, BYTE* exit)>(0x656A20);
// world::restore_object (0x6CF800, thiscall: the world, the handle, false): a building rebuilt (demolitions master's).
auto const RestoreObject = reinterpret_cast<bool(__fastcall*)(void* world, void* unused, DWORD handle, bool flag)>(0x6CF800);
void* const kWorld = reinterpret_cast<void*>(0x1870630);
// The use key, as the game reads it (area_defense.cpp's).
auto const UseAction = reinterpret_cast<int(__cdecl*)(int player)>(0x4E1B70);
auto const ButtonHeld = reinterpret_cast<bool(__cdecl*)(int action, int player)>(0x4E4800);
auto& g_localPlayer = *reinterpret_cast<const int*>(0x11C0580);
// The console's commands (the house arrest's).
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
// The start flares (start_flare RM 0xA3D790: objective_highlight_activity_marker_add 0xB2E120 plays Guerrilla's
// gp_marker_target_a at the node, its effect kept at the node's +0xA0; stop_all_flares 0x785E80): the world build's
// rfg_ copy, as house arrest's hostage markers (effects as delivery.cpp plays them).
auto const EffectNumber = reinterpret_cast<int(__cdecl*)(const char* name)>(0x4EF370);
using EffectsPlayFn = int(__cdecl*)(int effect, const float* where, const float* turn, bool looping, DWORD host, int hostTag, DWORD source,
                                    bool onCamera, DWORD unused1, DWORD unused2);
auto const EffectsPlay = reinterpret_cast<EffectsPlayFn>(0x4EB460);
auto const EffectObject = reinterpret_cast<BYTE*(__fastcall*)(void* world, void* unused, int handle)>(0x4D4360);
auto const StopEffect = reinterpret_cast<void(__fastcall*)(BYTE* effect, void* unused, int style)>(0x4F7AA0);
const char* const kFlareEffect = "rfg_gp_marker_target_a";
constexpr float kFlareUp = 0.02f;
constexpr int kFlareAgainMs = 5000;  // ours: a flare tried again (its effect gone or never made) no sooner than this
// Ours: a flare only at a node this near the player. Guerrilla's flares go on its nodes, which are objects only while
// their zone is streamed in; a looping effect is an object of the zone at its place (world::create looks the zone up,
// 0x6DDB30, and takes a slot of it, 0x6D44E0), so one at a node in a zone that isn't loaded can't be made ("Ran out of
// slots for object type (object_effect), zone (...)"). 400 m is inside the 3 x 3 zones (500 m) round the player.
constexpr float kFlareReach = 400.0f;
// Ours: a looping flare doesn't end by itself, so one gone while its node stayed within reach is made again at most this
// many times until the node leaves reach (the world lookup 0x4D4360 -> 0x6CB9E0 gives none for an object being
// destroyed, +0x55 bit 7, so a flare the game is taking away isn't made again every frame).
constexpr int kFlareMostLost = 2;
// The map icon (MAP_ELEMENT_RIDING_SHOTGUN 16, ui_map_icon_shotgun; the HUD adds the world build's rfg_): white, grey
// once the node is completed (Completed_map_item_color, the courier's grey).
const char* const kShotgunPicture = "ui_map_icon_shotgun";
constexpr unsigned long kIconColour = 0xFFFFFFFF, kCompletedIconColour = 0xFF828282;

float Distance2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}
const BYTE* Bytes(const void* object) { return static_cast<const BYTE*>(object); }
DWORD HandleOfObject(const void* object) { return object ? *reinterpret_cast<const DWORD*>(Bytes(object) + kHandle) : kNone; }
int TypeOf(const void* object) { return static_cast<signed char>(Bytes(object)[kObjectType]); }
int SubtypeOf(const void* object) { return static_cast<signed char>(Bytes(object)[kObjectSubtype]); }
bool IsBuilding(const void* object) { return TypeOf(object) == kMover && SubtypeOf(object) == kRfgMover; }
bool IsProp(const void* object) { return TypeOf(object) == kMover && SubtypeOf(object) == kGeneralMover; }
bool OnFoot(const void* human) { return *reinterpret_cast<const DWORD*>(Bytes(human) + kHumanVehicle) == kNone; }
float Round2(float value) { return roundf(value * 100.0f) / 100.0f; }

// human_teams_get_team as mayhem reads it: a person's, a building's, a vehicle's; a prop has none.
int TeamOf(const void* object) {
    switch (TypeOf(object)) {
    case kHuman: return *reinterpret_cast<const int*>(Bytes(object) + kTeam);
    case kMover: return IsBuilding(object) ? static_cast<signed char>(Bytes(object)[kMoverTeam]) : -1;
    case kVehicle: return alert_sources::VehicleTeam(object);
    default: return -1;
    }
}
// How the guerrillas take its team (TEAM_DISPOSITION_NONE for none).
int DispositionOf(const void* object) {
    const int team = TeamOf(object);
    return team >= 0 && team <= 3 ? Disposition(kGuerrillas, team) : kNoDisposition;
}

// ---- The voice and radio lines (play_radio_line RM 0x786290: the row's radio_lines; OFFCAM / PCM01 on the radio,
// JORGE spoken by the driver). VOICE: every call below is a call point for the voices session; logged until then.
enum RadioLine {
    kActivityStart,          // the row's Activity_Start_Radio_Message (act_rs_00A_jorge_start), OFFCAM
    kOneTimeIntro,           // act_rs_01A_jorge_intro, OFFCAM
    kVehiclePreExplode,      // act_rs_00A_jorge_blow, JORGE
    kJorgeBored,             // act_rs_00A_jorge_bored, JORGE
    kJorgeSaysBye,           // act_rs_00A_jorge_bye, JORGE
    kMasonArrivalJorgeRes,   // act_rs_00A_jorge_call_res, OFFCAM
    kVehHealth30,            // act_rs_00A_jorge_dam30, JORGE
    kVehHealth60,            // act_rs_00A_jorge_dam60, JORGE
    kTargetDestroyed,        // act_rs_00A_jorge_destroy_target, JORGE
    kJorgeArrival,           // act_rs_00A_jorge_go, JORGE
    kJorgeLeavesBeforeStart, // act_rs_00A_jorge_leave, JORGE
    kMasonSaysBye,           // act_rs_00A_pc_bail, PCM01
    kMasonArrival,           // act_rs_00A_pc_call, PCM01
    kRadioLines
};
const char* const kRadioLineNames[kRadioLines] = {
    "act_rs_00A_jorge_start", "act_rs_01A_jorge_intro", "act_rs_00A_jorge_blow", "act_rs_00A_jorge_bored", "act_rs_00A_jorge_bye",
    "act_rs_00A_jorge_call_res", "act_rs_00A_jorge_dam30", "act_rs_00A_jorge_dam60", "act_rs_00A_jorge_destroy_target", "act_rs_00A_jorge_go",
    "act_rs_00A_jorge_leave", "act_rs_00A_pc_bail", "act_rs_00A_pc_call"};

// ---- The data

// One activity_riding_shotgun.xtbl row.
struct Row {
    std::string name, caption, baseData, vrail, startLine;
    float target = 0.0f, par = 0.0f;
    float maxPenalty = 0.0f;  // Max_Civ_Penalty / 100
    int maxCivilians = 0;
    int vehicleHitPoints = 0;
    Rewards rewards;
    float extra = 0.0f;       // Extra_reward: morale when the score beat Par_Score
};

// A rail from riding_shotgun.txt (the world build's: GuerrillaRidingShotgun): its layer set, patrol, VRail Spawn dummy
// and points.
struct RailLayout {
    std::string set;
    unsigned patrol = kNone, dummy = kNone;
    float op[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::vector<rails::Point> points;
};

// A node (the campaign's object_riding_shotgun_node markers), its row and its rail.
struct RideNode {
    const world::Object* node = nullptr;
    Row* row = nullptr;
    const BaseData* base = nullptr;
    const rails::Definition* def = nullptr;
    const RailLayout* rail = nullptr;
    bool completed = false;
    int flare = -1;        // its flare effect (flare_effect_handle; -1 none)
    int flareTriedAt = 0;  // when it was last played
    int flareLost = 0;     // its flares gone on their own (not stopped by us) since it came within reach
};

// The story (riding_shotgun_story.xtbl): a chapter's sections of lines.
struct StoryLine {
    std::string voice;
    int delay = 0;
    bool player = false;
};
struct Chapter {
    int number = 0;
    std::vector<std::vector<StoryLine>> sections;
};

std::vector<Row> g_rows;
std::vector<RailLayout> g_rails;
std::vector<RideNode> g_nodes;
std::vector<Chapter> g_chapters;
bool g_loaded = false;
int g_chapter = 1;  // 0x1651390: the story's current chapter (1 at the start, saved)

Row* FindRow(const std::string& name) {
    for (Row& row : g_rows)
        if (_stricmp(row.name.c_str(), name.c_str()) == 0) return &row;
    return nullptr;
}
const RailLayout* FindRail(const std::string& set) {
    for (const RailLayout& rail : g_rails)
        if (_stricmp(rail.set.c_str(), set.c_str()) == 0) return &rail;
    return nullptr;
}
RideNode* NodeAt(unsigned handle) {
    for (RideNode& n : g_nodes)
        if (n.node && n.node->handle == handle) return &n;
    return nullptr;
}
RideNode* NodeOfRow(const std::string& row) {
    for (RideNode& n : g_nodes)
        if (n.row && _stricmp(n.row->name.c_str(), row.c_str()) == 0) return &n;
    return nullptr;
}
const Chapter* CurrentChapter() {
    for (const Chapter& c : g_chapters)
        if (c.number == g_chapter) return &c;
    return nullptr;
}

std::string SaveSection(unsigned handle) { return save::ForObject("riding_shotgun", handle); }
const char* const kStorySection = "riding_shotgun story";

void LoadTable() {
    std::vector<tables::Element> rows;
    if (!tables::Load("activity_riding_shotgun", rows)) {
        rfa::Log("Riding shotgun: no activity_riding_shotgun.xtbl in mods\\guerrilla_campaign\\tables (build the world again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    for (const tables::Element& element : rows) {
        Row row;
        row.name = element.Text("Name");
        row.vrail = element.Text("Vrail_data");
        if (row.name.empty() || row.vrail.empty()) continue;  // load_riding_shotgun_table: Vrail_data required
        row.caption = element.Text("Caption");
        row.baseData = element.Text("Base_Data");
        row.startLine = element.Text("Activity_Start_Radio_Message", kRadioLineNames[kActivityStart]);
        row.target = element.Number("Target_Score", 0.0f) * kScoreScale;
        row.par = element.Number("Par_Score", 0.0f) * kScoreScale;
        row.maxPenalty = element.Number("Max_Civ_Penalty", 0.0f) / 100.0f;
        row.maxCivilians = element.Int("Max_Civilians", 0);
        row.vehicleHitPoints = (std::max)(0, element.Int("Vehicle_hit_points", 0));
        row.extra = element.Number("Extra_reward", 0.0f);
        if (const tables::Element* rewards = element.Child("Standard_Rewards")) {
            row.rewards.control = rewards->Number("EDF_Control_Reduction", 0.0f);
            row.rewards.morale = rewards->Number("Morale_Increase", 0.0f);
            row.rewards.salvage = rewards->Int("Salvage_Reward", 0);
        }
        g_rows.push_back(row);
    }
}

// riding_shotgun_story.xtbl (load_riding_shotgun_story_table 0x7B8E00): each chapter (Chapter_Num), its sections, their
// Dialogue_Lines (Voice_Line, Player_Line, Delay). Read as the table nests them, whichever of its two section names.
void LoadStory() {
    std::vector<tables::Element> rows;
    if (!tables::Load("riding_shotgun_story", rows)) {
        rfa::Log("Riding shotgun: no riding_shotgun_story.xtbl in mods\\guerrilla_campaign\\tables (build the world again); its story sections are none");
        return;
    }
    std::vector<const tables::Element*> chapters;
    for (const tables::Element& row : rows) {
        if (row.Child("Chapter_Num")) chapters.push_back(&row);
        for (const tables::Element& inner : row.children)
            if (inner.Child("Chapter_Num")) chapters.push_back(&inner);
    }
    for (const tables::Element* element : chapters) {
        Chapter chapter;
        chapter.number = element->Int("Chapter_Num", 0);
        std::vector<const tables::Element*> sections;
        for (const char* name : {"Story_Sec", "Section", "Story_Section"})
            for (const tables::Element* holder : element->Children(name)) {
                // A section is the element holding Dialogue_Lines (itself, or its children).
                if (holder->Child("Dialogue_Lines")) sections.push_back(holder);
                else
                    for (const tables::Element& inner : holder->children)
                        if (inner.Child("Dialogue_Lines")) sections.push_back(&inner);
            }
        for (const tables::Element* section : sections) {
            std::vector<StoryLine> lines;
            if (const tables::Element* list = section->Child("Dialogue_Lines"))
                for (const tables::Element* line : list->Children("Dialogue_Line")) {
                    StoryLine l;
                    l.voice = line->Text("Voice_Line");
                    l.delay = line->Int("Delay", 0);
                    l.player = line->Flag("Player_Line", false);
                    if (!l.voice.empty()) lines.push_back(l);
                }
            if (!lines.empty()) chapter.sections.push_back(lines);
        }
        if (chapter.number > 0) g_chapters.push_back(chapter);
    }
    size_t sections = 0;
    for (const Chapter& c : g_chapters) sections += c.sections.size();
    rfa::LogDetail("Riding shotgun: riding_shotgun_story.xtbl: %u chapters, %u sections", static_cast<unsigned>(g_chapters.size()), static_cast<unsigned>(sections));
}

bool ReadPlace(std::istringstream& in, float* op) {
    for (int i = 0; i < 12; ++i)
        if (!(in >> op[i])) return false;
    return true;
}

// riding_shotgun.txt (the world build's): "rail <set> <patrol> <dummy> <op>", then its "point" lines.
void LoadRails() {
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\riding_shotgun.txt");
    if (!file) {
        rfa::Log("Riding shotgun: no mods\\guerrilla_world\\riding_shotgun.txt (the world built before riding shotgun: build the world again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    RailLayout* rail = nullptr;
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string kind;
        if (!(in >> kind) || kind[0] == ';') continue;
        if (kind == "rail") {
            RailLayout r;
            std::string patrol, dummy;
            if (!(in >> r.set >> patrol >> dummy) || !ReadPlace(in, r.op)) {
                rail = nullptr;
                continue;
            }
            r.patrol = static_cast<unsigned>(strtoul(patrol.c_str(), nullptr, 16));
            r.dummy = static_cast<unsigned>(strtoul(dummy.c_str(), nullptr, 16));
            g_rails.push_back(r);
            rail = &g_rails.back();
        } else if (kind == "point" && rail) {
            rails::Point p;
            std::string navpoint;
            if (!(in >> navpoint >> p.at.x >> p.at.y >> p.at.z)) continue;
            in >> p.speed;
            p.navpoint = static_cast<unsigned>(strtoul(navpoint.c_str(), nullptr, 16));
            rail->points.push_back(p);
        }
    }
    rfa::LogDetail("Riding shotgun: riding_shotgun.txt: %u rails", static_cast<unsigned>(g_rails.size()));
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    LoadTable();
    LoadStory();
    LoadRails();
    for (const world::Object* object : world::OfClass("object_riding_shotgun_node")) {
        RideNode n;
        n.node = object;
        n.row = FindRow(object->Property("riding_shotgun_type"));
        if (n.row) {
            n.base = FindBaseData(n.row->baseData);
            n.def = rails::FindDefinition(n.row->vrail);
            n.rail = FindRail(n.row->baseData.empty() ? n.row->name : n.row->baseData);
            if (!n.rail) n.rail = FindRail(n.row->name);
        }
        g_nodes.push_back(n);
    }
    int ready = 0;
    for (const RideNode& n : g_nodes)
        if (n.row && n.base && n.def && n.rail && n.rail->points.size() >= 2) ++ready;
    rfa::LogDetail("Riding shotgun: %u activity_riding_shotgun.xtbl rows, %u nodes (%d with their row, activity.xtbl row, rail definition and rail)",
                   static_cast<unsigned>(g_rows.size()), static_cast<unsigned>(g_nodes.size()), ready);
}

void ReadProgress() {
    for (RideNode& n : g_nodes)
        if (n.node) n.completed = save::Int(SaveSection(n.node->handle).c_str(), "complete", 0) != 0;
    g_chapter = (std::max)(1, save::Int(kStorySection, "chapter", 1));
}

bool Liberated(int district) {
    const liberation::District* d = liberation::GetDistrict(district);
    return d && d->liberated;
}

bool CanBuild(const RideNode& n) { return n.node && n.row && n.base && n.def && n.rail && n.rail->points.size() >= 2; }

// object_riding_shotgun_node::can_spawn (0xA1BD40): not completed, its district not liberated (the final mission isn't
// ported).
bool CanSpawn(const RideNode& n) { return CanBuild(n) && !n.completed && !Liberated(liberation::DistrictAt(n.node->pos)); }

void StartFlare(RideNode& n) {
    const int now = GameTime();
    if (n.flare >= 0) {
        if (EffectObject(kWorld, nullptr, n.flare)) return;
        n.flare = -1;  // gone on its own
        if (++n.flareLost > kFlareMostLost) {
            RFA_LOG_FIRST(4, "Riding shotgun: the start flare at node %08X went %d times; not made again until you leave and come back", n.node->handle, n.flareLost);
            return;
        }
    }
    if (n.flareLost > kFlareMostLost) return;
    if (n.flareTriedAt != 0 && now - n.flareTriedAt < kFlareAgainMs) return;  // made or not, one try every 5 s at most
    n.flareTriedAt = now;
    const int number = EffectNumber(kFlareEffect);
    if (number < 0) {
        RFA_LOG_FIRST(2, "Riding shotgun: the effect %s isn't built (editor\\GuerrillaBuilder.exe build world makes it); no start flares", kFlareEffect);
        return;
    }
    const float turn[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const Vector at{n.node->pos.x, n.node->pos.y + kFlareUp, n.node->pos.z};
    n.flare = EffectsPlay(number, &at.x, turn, true, kNone, -1, kNone, false, 0, 0);
    markers::TintedMarkerLook(n.flare, markers::kGreen);  // the activity marker's colour (marker_looks.h)
    if (n.flare < 0) RFA_LOG_FIRST(4, "Riding shotgun: the start flare at node %08X couldn't be made (tried again in 5 s)", n.node->handle);
}
void StopFlare(RideNode& n) {
    if (n.flare >= 0)
        if (BYTE* effect = EffectObject(kWorld, nullptr, n.flare)) StopEffect(effect, nullptr, 1);
    n.flare = -1;
}
void StopAllFlares() {
    for (RideNode& n : g_nodes) StopFlare(n);
}

bool AnyCompleted() {
    for (const RideNode& n : g_nodes)
        if (n.completed) return true;
    return false;
}

// ---- The run

enum class Sub { Invalid = -1, PreSpawn, DoSpawn, WaitJorge, WaitPlayer, Running, WaitSplash };
const char* SubName(Sub sub) {
    switch (sub) {
    case Sub::PreSpawn: return "PRE_SPAWN";
    case Sub::DoSpawn: return "DO_SPAWN";
    case Sub::WaitJorge: return "WAIT_JORGE";
    case Sub::WaitPlayer: return "WAIT_PLAYER";
    case Sub::Running: return "RUNNING";
    case Sub::WaitSplash: return "WAIT_SPLASH_SCREEN";
    default: return "INVALID";
    }
}

// riding_shotgun_data (current_score).
struct Score {
    int soldiers = 0;
    float soldierDamage = 0.0f, buildingDamage = 0.0f, vehicleDamage = 0.0f;
    int civilians = 0;
    float civilianDamage = 0.0f, neutralDamage = 0.0f;
    float penalty = 0.0f;  // a fraction of the base score
};

class RidingShotgunActivity : public Activity {
public:
    RidingShotgunActivity() : Activity(VehicleRail, true, false) {}

    void Reset() override {
        Activity::Reset();
        ResetRun();
    }

    // level_init (0x7B3170): no run; the chapter as saved.
    void LevelInit() override {
        static bool commandAdded = false;
        if (!commandAdded) {
            commandAdded = true;
            RegisterCommand(g_startCommand, nullptr, "rfg_rs_start", "Starts one of Guerrilla's riding shotguns from its node now (je_rs_01 .. je_rs_07)", 3, &StartCommand);
        }
        Activity::LevelInit();
        rails::LevelInit();
        Load();
        for (RideNode& n : g_nodes) n.flare = -1;  // the old level's effects went with it
        ReadProgress();
        ResetRun();
        lineArmed_ = true;
        useDown_ = true;
    }

    // ---- The listeners (activity_register_damage etc.; told while not disabled): the score while RUNNING before the
    // drop-off; the damaged buildings (riding_shotgun_damaged_callback 0x770E00) from boarding to the end.
    bool Listens() const override { return node_ != kNone && IsActive(); }

    bool Scoring() const {
        if (!boarded_ || sub_ != Sub::Running || !IsActive()) return false;
        const rails::State s = rail_.GetState();
        return s != rails::State::CompleteWait && s != rails::State::Complete;
    }

    // register_damage (0x79A240): a vehicle hit, by the player or hitting him.
    void RegisterDamage(void* victim, void* attacker, float damage) override {
        if (!victim) return;
        if (sub_ == Sub::WaitPlayer && attacker && PlayerControlled(attacker) && HandleOfObject(victim) == rail_.Driver()) jorgeHurt_ = true;
        if (!Scoring() || TypeOf(victim) != kVehicle) return;
        if (!PlayerControlled(victim) && !(attacker && PlayerControlled(attacker))) return;
        const BYTE* vehicle = Bytes(victim);
        const int now = *reinterpret_cast<const int*>(vehicle + kHitPoints), most = *reinterpret_cast<const int*>(vehicle + kMostHitPoints);
        if (HandleOfObject(victim) == rail_.Car()) {
            // The player's own car: Jorge's lines (no score).
            const float fraction = most > 0 ? 1.0f - static_cast<float>(now) / static_cast<float>(most) : 0.0f;
            if (!playedFire_ && (*reinterpret_cast<const DWORD*>(vehicle + kVehicleFlags) & kOnFire)) {
                playedFire_ = played60_ = played30_ = true;
                Voice(kVehiclePreExplode);
            } else if (!played60_ && fraction >= 0.6f) {
                played60_ = played30_ = true;
                Voice(kVehHealth60);
            } else if (!played30_ && fraction >= 0.3f) {
                played30_ = true;
                Voice(kVehHealth30);
            }
            return;
        }
        // Another vehicle: its damage from its hit points before (now + the damage), the last 750 at once.
        const int before = now + static_cast<int>(damage);
        if (before < kVehicleFloor || most <= 0) return;
        const int counted = now > kVehicleFloor ? before - now : before;
        const float value = static_cast<float>(counted) / static_cast<float>(most) * DamageCost(victim) * kScoreScale;
        if (DispositionOf(victim) == kHostile) score_.vehicleDamage += value;
        else score_.civilianDamage += value;
    }

    // register_death (0x785EF0): the player's kills.
    void RegisterDeath(void* victim, void* killer) override {
        if (!Scoring() || !victim || !killer || !PlayerControlled(killer)) return;
        const float cost = DamageCost(victim) * kScoreScale;
        if (TypeOf(victim) == kHuman) {
            const int team = TeamOf(victim);
            if (team == kGuerrillas || team == kCivilians) {
                ++score_.civilians;
                if (row_->maxCivilians > 0) score_.penalty = (std::min)(row_->maxPenalty, (std::max)(0.0f, score_.penalty + row_->maxPenalty / static_cast<float>(row_->maxCivilians)));
                rfa::LogDetail("Riding shotgun %s: a colonist killed (%d; the penalty %.0f %%)", Name(), score_.civilians, score_.penalty * 100.0f);
            } else if (team == kEdf) {
                ++score_.soldiers;
                score_.soldierDamage += cost;
            }
            return;
        }
        if (!IsProp(victim)) return;  // vehicles score by their damage, buildings by theirs
        const int disposition = DispositionOf(victim);
        if (disposition >= kFriendly) score_.civilianDamage += cost;
        else if (disposition == kHostile) score_.buildingDamage += cost;
        else score_.neutralDamage += cost;
    }

    // register_building_damage (0x786100), and the damaged-buildings mark for the rebuild.
    void RegisterBuildingDamage(void* building, float damage, float) override {
        if (!building || !IsBuilding(building)) return;
        const DWORD handle = HandleOfObject(building);
        if (*reinterpret_cast<const DWORD*>(Bytes(building) + kParent) != kNone) return;  // a piece of a building
        if (boarded_) damaged_.insert(handle);
        if (!Scoring() || damage < 0.0f || !PlayerControlled(building)) return;
        float& counted = counted_[handle];
        const float share = (std::min)(damage, 1.0f - counted);
        if (share <= 0.0f) return;
        counted += share;
        AddBuildingValue(building, share);
    }

    // register_building_destroyed (0x79A490): an EDF building's line; the rest of its value at once (Guerrilla's damage
    // reaching game_destroyed_pct).
    void RegisterBuildingDestroyed(void* building) override {
        if (!building || !IsBuilding(building)) return;
        const DWORD handle = HandleOfObject(building);
        if (*reinterpret_cast<const DWORD*>(Bytes(building) + kParent) != kNone) return;
        if (boarded_) damaged_.insert(handle);
        if (!Scoring() || !PlayerControlled(building)) return;
        float& counted = counted_[handle];
        if (counted < 1.0f) {
            AddBuildingValue(building, 1.0f - counted);
            counted = 1.0f;
        }
        if (TeamOf(building) == kEdf && !(Jorge() && GuerrillaVoices_Playing(Jorge())) && story_.empty()) Voice(kTargetDestroyed);  // "no dialogue"
    }

    // render_icons (0x79A500) shows no chaser icons (Render_reinforcement_icon is false); WAIT_PLAYER's own
    // add_temporary_icon (do_frame_active_wait_player 0x786610): a sticky icon on Jorge's squad.
    int MapIcons(GuerrillaCampaignIcon* icons, int most) const override {
        if (most <= 0 || sub_ != Sub::WaitPlayer || !n_) return 0;
        const void* car = rail_.Car() != kNone ? ObjectFromHandle(rail_.Car()) : nullptr;
        const void* driver = rail_.Driver() != kNone ? ObjectFromHandle(rail_.Driver()) : nullptr;
        const void* at = car ? car : driver;
        if (!at) return 0;
        const Vector where = PositionOf(at);
        GuerrillaCampaignIcon& icon = icons[0];
        icon.x = where.x;
        icon.y = where.y;
        icon.z = where.z;
        icon.picture = kShotgunPicture;
        icon.placement = 1;  // sticky
        icon.color = n_->completed ? kCompletedIconColour : kIconColour;
        icon.onWorldMap = 0;
        return 1;
    }
    const char* IconImageName() const override { return kShotgunPicture; }

    // The use prompt (Guerrilla's action 14; the default hand) at a node that can start now.
    int UsePrompt() const { return useHere_ ? 1 : 0; }

    // The results screen's answer: CONTINUE after a win, RETRY (not ported: taken as EXIT) or EXIT after a loss
    // (activity_riding_shotgun_exit 0x7AF010: the end).
    void Choose(int choice) {
        if (!awaitingResults_) return;
        awaitingResults_ = false;
        rfa::LogDetail("Riding shotgun %s: the results screen's %s%s", Name(), choice == 1 ? "first hint" : "second hint",
                       choice == 1 && !won_ ? " (RETRY: not ported, taken as EXIT)" : "");
        End();
    }

    // The player's death timer ran out while the run is the current one (activity_riding_shotgun_process_player_death
    // 0x7B3500): YOU DIED, the results as they are (a death at the drop-off with the score is a win). True when it took
    // the death.
    bool TakePlayerDeath() {
        if (!IsActive() || state_ != State::Running || ended_) return false;
        rfa::LogDetail("Riding shotgun %s: the player died", Name());
        DetermineRewardAndEnd(PlayerDied);
        return awaitingResults_;
    }

    // For the HUD (10d): the corner panel (hud_ui_missions_get_activity_riding_shotgun_info 0x896A70, while RUNNING):
    // COLLATERAL DAMAGE, the row's caption until the target is reached (then PROTECT THE VEHICLE), the score shown and
    // the target ("%.2f": count and strength), status 1 when the score just dropped (a colonist killed).
    bool Fill(Screen& screen) const {
        if (node_ == kNone || state_ != State::Running || sub_ != Sub::Running || !row_) return false;
        screen = {};
        screen.mode = VehicleRail;
        screen.screen = 2;
        screen.title = "ACT_SHOTGUN_NAME";
        screen.objective = CurrentScore() >= row_->target ? "MISS_H2H_PART_4" : (row_->caption.empty() ? "MISS_RIDIN_SHOTGUN_INFO" : row_->caption);
        char text[32];
        sprintf_s(text, "%.2f", displayScore_);
        screen.count = text;
        sprintf_s(text, "%.2f", row_->target);
        screen.strength = text;
        screen.status = scoreDropped_ ? 1 : 0;
        screen.success = CurrentScore() >= row_->target;
        return true;
    }

    // ---- The script words

    void PlayNextStorySection() {
        // play_story_section (0x786380): running, not at the drop-off, the chapter there, a section left, the car there.
        const rails::State s = rail_.GetState();
        const Chapter* chapter = CurrentChapter();
        if (sub_ != Sub::Running || !chapter || s == rails::State::CompleteWait || s == rails::State::Complete || rail_.Car() == kNone) return;
        if (storySection_ >= static_cast<int>(chapter->sections.size())) return;
        const std::vector<StoryLine>& lines = chapter->sections[static_cast<size_t>(storySection_)];
        // dialogue_manager_start_dialogue(the first line, its speaker, HIGH), the rest dialogue_manager_add_line(line,
        // speaker, the previous, delay): queued, played in turn (StoryFrame).
        rfa::LogDetail("Riding shotgun %s: story chapter %d section %d (%u lines)", Name(), chapter->number, storySection_ + 1, static_cast<unsigned>(lines.size()));
        for (const StoryLine& line : lines) story_.push_back(line);
        ++storySection_;
    }
    unsigned Car() const { return rail_.Car(); }
    unsigned PatrolSquad() const { return state_ == State::Ready || IsActive() ? rail_.Squad() : kNone; }
    void SetChaseCount(int count) { rail_.SetChaseCount(count); }
    bool Riding() const { return node_ != kNone && IsActive() && sub_ == Sub::Running && row_ != nullptr; }

    // riding_shotgun_start (0xB27E20) and the console's: the run offered at the node (as the use key does).
    bool StartAt(unsigned handle, const char* how) {
        RideNode* n = NodeAt(handle);
        if (!n || !CanBuild(*n) || !CanBeStarted()) return false;
        int district = liberation::DistrictAt(n->node->pos);
        if (district < 0) district = liberation::PlayerDistrict();
        if (!StartSpawn(n->node->handle, n->base, district)) return false;
        rfa::LogDetail("Riding shotgun %s: offered (%s) at node %08X", n->row->name.c_str(), how, n->node->handle);
        return true;
    }

    void Console(const char* row) {
        RideNode* n = NodeOfRow(row);
        if (!n) {
            ConsolePrint("rfg_rs_start: no riding shotgun %s (je_rs_01 .. je_rs_07)\n", row);
            return;
        }
        if (!CanBuild(*n)) {
            ConsolePrint("rfg_rs_start: %s has no rail, rail definition or activity.xtbl row in the world build (build the world again)\n", row);
            return;
        }
        if (CooldownLeft() > 0.0f && !AnyRunning() && liberation::AlertLevel() < handles::AlertRed) {
            rfa::Log("rfg_rs_start: the activities' cooldown (%.0f s more) skipped for %s", CooldownLeft(), row);
            ClearCooldown();
        }
        if (StartAt(n->node->handle, "the console")) ConsolePrint("Riding shotgun %s: offered (go to its node)\n", row);
        else ConsolePrint("Riding shotgun %s: not offered now (another activity, the cooldown or the alert)\n", row);
    }

protected:
    // activity_initialize (0x79A1A0): the node's row and rail definition; the chapter.
    bool Initialize() override {
        RideNode* n = NodeAt(node_);
        if (!n || !CanBuild(*n)) return false;
        if (!Activity::Initialize()) return false;
        StopAllFlares();
        ResetRun();
        n_ = n;
        row_ = n->row;
        rfa::LogDetail("Riding shotgun %s: initialized (rail %s, %u points; story chapter %d)", Name(), n->def->name.c_str(),
                       static_cast<unsigned>(n->rail->points.size()), g_chapter);
        return true;
    }

    // WAIT (activity_do_frame_inactive 0x7A9960, player_is_near_riding_shotgun_node 0xA5C2E0).
    void FrameInactive(float) override {
        useHere_ = false;
        // activity_do_frame_inactive: while it can be started, a flare at each node that can spawn (here: within reach,
        // see kFlareReach); else none.
        const bool can = CanBeStarted();
        void* player = Player();
        for (RideNode& n : g_nodes) {
            const bool inReach = player && Distance2(n.node->pos, PositionOf(player)) < kFlareReach * kFlareReach;
            if (can && inReach && CanSpawn(n)) {
                StartFlare(n);
            } else {
                StopFlare(n);
                if (!inReach) n.flareLost = 0;
            }
        }
        if (!player || !can) {
            useDown_ = true;
            return;
        }
        const Vector at = PositionOf(player);
        RideNode* nearest = nullptr;
        float best = 0.0f;
        for (RideNode& n : g_nodes) {
            if (!CanSpawn(n)) continue;
            const float d2 = Distance2(n.node->pos, at);
            if (!nearest || d2 < best) {
                nearest = &n;
                best = d2;
            }
        }
        if (!nearest) {
            useDown_ = true;
            return;
        }
        // Within 20 m: Jorge's start line (the intro before any node was completed), once each approach.
        if (best < kStartLine * kStartLine && lineArmed_) {
            lineArmed_ = false;
            Voice(AnyCompleted() ? kActivityStart : kOneTimeIntro, nearest->row);
        } else if (best > kStartLineAgain * kStartLineAgain) {
            lineArmed_ = true;
        }
        useHere_ = best < kUseReach * kUseReach && OnFoot(player);
        const bool use = ButtonHeld(UseAction(g_localPlayer), g_localPlayer);
        if (use && !useDown_ && useHere_) {
            useHere_ = false;
            StartAt(nearest->node->handle, "the player used its node");
        }
        useDown_ = use;
    }

    // READY (activity_do_frame_ready 0x770EE0): the player on foot within 5 m of the node: the start.
    void FrameReady(float) override {
        useHere_ = false;
        void* player = Player();
        if (!player || !n_) return;
        if (OnFoot(player) && Distance2(PositionOf(player), n_->node->pos) < kUseReach * kUseReach && !BeginStartUp()) Kill();
    }

    // activity_start (0x7AEB70): the layers, the scripts, every mover's importance ignored, Mason's call: PRE_SPAWN.
    bool Start() override {
        if (!Activity::Start()) return false;
        started_ = true;
        LoadScripts();
        SetIgnoreImportance(true);
        masonCall_ = Voice(kMasonArrival);
        preSpawnBy_ = GameTime() + kPreSpawnMostMs;
        ChangeSub(Sub::PreSpawn);
        rfa::LogDetail("Riding shotgun %s: started", Name());
        return true;
    }

    // RUNNING (activity_do_frame_active 0x7B8BD0).
    void FrameActive(float seconds) override {
        if (!n_ || ended_) return;
        const int now = GameTime();
        BYTE* player = static_cast<BYTE*>(Player());
        switch (sub_) {
        case Sub::PreSpawn:  // do_frame_active_pre_spawn 0x7864F0: once Mason's call is over, Jorge's answer
            if (masonCall_ && GuerrillaVoices_RadioPlaying(masonCall_) && now < preSpawnBy_) break;
            Voice(kMasonArrivalJorgeRes);
            spawnBy_ = now + kSpawnMs;
            ChangeSub(Sub::DoSpawn);
            break;
        case Sub::DoSpawn:  // do_frame_active_do_spawn 0x7B8390, object_setup 0x7B6D20
            DoSpawnFrame(now);
            break;
        case Sub::WaitJorge:  // do_frame_active_wait_jorge 0x786520
            rail_.Frame();
            if (rail_.Car() == kNone || rail_.GetState() == rails::State::Failed) {
                rfa::Log("Riding shotgun %s: Jorge's car is gone before he came; the run ends", Name());
                Kill();
                return;
            }
            if (rail_.CarNearStart(kJorgeArrived)) {
                Voice(kJorgeArrival);  // VOICE: with vehicle_interaction_play_custom_anim(Jorge, TALK_YELL) (not ported)
                boardBy_ = now + kBoardMs;
                ChangeSub(Sub::WaitPlayer);
            }
            break;
        case Sub::WaitPlayer:
            WaitPlayerFrame(now, player);
            break;
        case Sub::Running:
            RunningFrame(player, seconds);
            break;
        default:
            break;
        }
    }

    void RecordVictory(const Rewards&) override {
        if (victoryRecorded_ || !row_) return;
        won_ = true;
        messages::Tip("Guerrilla_Action_Complete", kCompleteTipMs);
        const float score = CurrentScore();
        Rewards rewards = row_->rewards;
        if (score >= row_->par) rewards.morale += row_->extra;
        // The story's next chapter, the node completed.
        if (g_chapter < static_cast<int>(g_chapters.size())) {
            ++g_chapter;
            save::SetInt(kStorySection, "chapter", g_chapter);
        }
        n_->completed = true;
        save::SetInt(SaveSection(n_->node->handle).c_str(), "complete", 1);
        // apply_standard_rewards(…, null): the player's district.
        const int district = district_;
        district_ = liberation::PlayerDistrict();
        Activity::RecordVictory(rewards);
        district_ = district;
        rfa::LogDetail("Riding shotgun %s: won with %.2f of %.2f (par %.2f): EDF control -%.0f, morale %+.0f; story chapter %d", Name(), score, row_->target, row_->par,
                       rewards.control, rewards.morale, g_chapter);
    }

    // activity_end (0x7AEE80): Jorge's bye after a win, Mason's after a loss; the end.
    void End() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        if (IsActive()) Voice(won_ ? kJorgeSaysBye : kMasonSaysBye);  // VOICE: with Jorge's TAUNT after a win (not ported)
        EndCommon();
        Activity::End();
        ClearCooldown();  // activity_end_common: no modal cooldown (the timestamp set to 0)
        ResetRun();
    }

    // activity_kill (0x7AEEE0): the same, no line.
    void Kill() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        EndCommon();
        Activity::End();
        ClearCooldown();
        ResetRun();
    }

private:
    const char* Name() const { return row_ ? row_->name.c_str() : "?"; }

    // can_be_started (0x7A2750): no activity running, its own state WAIT, the cooldown over (can_initialize), the alert
    // green or yellow.
    bool CanBeStarted() const {
        return state_ == State::Wait && NoneActive() && CanInitialize() && liberation::AlertLevel() <= handles::AlertYellow;
    }

    void ChangeSub(Sub sub) {
        if (sub == sub_) return;
        rfa::LogDetail("Riding shotgun %s: %s -> %s", Name(), SubName(sub_), SubName(sub));
        sub_ = sub;
    }

    // play_radio_line (0x786290), by its persona (0x12DB2B0): ACTIVITY_START, ONE_TIME_INTRO and MASON_ARRIVAL_JORGE_RES
    // over the radio by OFFCAM (with the activity's icon); Mason's (MASON_ARRIVAL, MASON_SAYS_BYE) by PCM01; the rest by
    // Jorge, the driver, in person (dialogue_manager_start_dialogue(line, Jorge, HIGH)). The radio message's id (or 1 for
    // Jorge's played), 0 none.
    int Voice(RadioLine line, const Row* row = nullptr) const {
        const Row* r = row ? row : row_;
        const char* name = line == kActivityStart && r && !r->startLine.empty() ? r->startLine.c_str() : kRadioLineNames[line];
        int id = 0;
        switch (line) {
        case kActivityStart:
        case kOneTimeIntro:
        case kMasonArrivalJorgeRes:
            id = GuerrillaVoices_Radio(name, "OFFCAM", kShotgunPicture);
            break;
        case kMasonArrival:
        case kMasonSaysBye:
            id = GuerrillaVoices_Radio(name, "PCM01", nullptr);
            break;
        default:
            if (const void* jorge = Jorge()) id = GuerrillaVoices_PlayAs(jorge, "JORGE", name, -1) == 0 ? 1 : 0;
            break;
        }
        rfa::LogDetail("Riding shotgun %s: voice line %s%s", r ? r->name.c_str() : "?", name, id ? "" : ": not played (the voices part's answer, or no Jorge)");
        return id;
    }
    const void* Jorge() const { return rail_.Driver() != kNone ? ObjectFromHandle(rail_.Driver()) : nullptr; }

    // The story's lines in turn (dialogue_manager_add_line: each after the one before ends, its delay later), Jorge's
    // in person; a Player_Line (no riding shotgun line is one) by the player.
    void StoryFrame(int now) {
        if (story_.empty()) return;
        const void* jorge = Jorge();
        if (jorge && GuerrillaVoices_Playing(jorge)) {
            storyNextAt_ = now + story_.front().delay;
            return;
        }
        if (now < storyNextAt_) return;
        const StoryLine line = story_.front();
        story_.pop_front();
        const void* speaker = line.player ? Player() : jorge;
        const int status = !speaker ? -1 : line.player ? GuerrillaVoices_Play(speaker, line.voice.c_str(), -1) : GuerrillaVoices_PlayAs(speaker, "JORGE", line.voice.c_str(), -1);
        rfa::LogDetail("Riding shotgun %s: story line %s%s", Name(), line.voice.c_str(), status == 0 ? "" : ": not played (the voices part's answer, or nobody to say it)");
    }

    // get_current_score (0x75A810): the base (soldiers, structures, vehicles), less the penalty's share of it.
    float BaseScore() const { return Round2(score_.soldierDamage + score_.buildingDamage + score_.vehicleDamage); }
    float PenaltyValue() const { return Round2(score_.penalty * BaseScore()); }
    float CurrentScore() const { return BaseScore() - PenaltyValue(); }

    void AddBuildingValue(void* building, float share) {
        const float value = DamageCost(building) * share * kScoreScale;
        const int disposition = DispositionOf(building);
        if (disposition >= kFriendly) score_.civilianDamage += value;
        else if (disposition == kHostile) score_.buildingDamage += value;
        else score_.neutralDamage += value;
    }

    void DoSpawnFrame(int now) {
        const RailLayout& layout = *n_->rail;
        if (!rail_.Running()) {
            std::string why;
            switch (rail_.SpawnDriver(*n_->def, layout.patrol, layout.op, layout.points, Name(), why)) {
            case attack_squads::Made::Made:
                break;
            case attack_squads::Made::Wait:
                if (now >= spawnBy_) {
                    rfa::Log("Riding shotgun %s: Jorge not made in %d s (%s); the run ends", Name(), kSpawnMs / 1000, why.empty() ? "the game made none" : why.c_str());
                    Kill();
                }
                return;
            case attack_squads::Made::Failed:
                rfa::Log("Riding shotgun %s: Jorge not made (%s); the run ends", Name(), why.c_str());
                Kill();
                return;
            }
        }
        if (!rail_.Setup(row_->vehicleHitPoints)) {
            if (now >= spawnBy_) {
                rfa::Log("Riding shotgun %s: Jorge and his car not there in %d s; the run ends", Name(), kSpawnMs / 1000);
                Kill();
            }
            return;
        }
        rail_.SetCarInvulnerable(true);  // spawn_squad's m_invulnerable, until the player boards
        ChangeSub(Sub::WaitJorge);
    }

    // do_frame_active_wait_player (0x786610).
    void WaitPlayerFrame(int now, BYTE* player) {
        rail_.Frame();
        BYTE* driver = rail_.Driver() != kNone ? static_cast<BYTE*>(ObjectFromHandle(rail_.Driver())) : nullptr;
        if (!driver || rail_.GetState() == rails::State::Failed) {
            rfa::LogDetail("Riding shotgun %s: Jorge is gone before the player got in; the run ends", Name());
            End();
            return;
        }
        if (!player) return;
        if (rail_.PlayerAboard()) {
            rail_.SetCarInvulnerable(false);
            SuspendDiversions(true);
            liberation::UseTemporaryMorale(true);
            liberation::ChangeTemporaryMorale(0.0f, true);
            messages::Tip("Riding_Shotgun", kRidingTipMs);
            boarded_ = true;
            // activity_vrail_is_riding_shotgun_running: the exit key asks first (MENU_RS_CANCEL_MESSAGE).
            char question[256] = "EXITING THE VEHICLE WILL END THE GUERRILLA ACTION";
            GuerrillaHud_Text("MENU_RS_CANCEL_MESSAGE", question, sizeof(question)) || strcpy_s(question, "EXITING THE VEHICLE WILL END THE GUERRILLA ACTION");
            GuerrillaVehicles_SetRailExitQuestion(question);
            ChangeSub(Sub::Running);
            rfa::LogDetail("Riding shotgun %s: the player is in Jorge's car: the ride starts (target %.2f)", Name(), row_->target);
            return;
        }
        if (now >= boardBy_ && Distance2(PositionOf(player), PositionOf(driver)) > kNearJorge * kNearJorge) {
            GuerrillaVoices_Stop(driver);  // stop_voice(9)
            Voice(kJorgeLeavesBeforeStart);
            rfa::LogDetail("Riding shotgun %s: 30 s and the player didn't get in: Jorge leaves", Name());
            End();
            return;
        }
        if (!warnedBored_ && boardBy_ - now <= kBoredMs) {
            warnedBored_ = true;
            Voice(kJorgeBored);
        }
        if (jorgeHurt_) {
            GuerrillaVoices_Stop(driver);
            Voice(kJorgeLeavesBeforeStart);
            rfa::LogDetail("Riding shotgun %s: the player hurt Jorge: he leaves (a loss)", Name());
            RecordLoss();
            End();
        }
    }

    // do_frame_active_running (0x7B8440).
    void RunningFrame(BYTE* player, float seconds) {
        StoryFrame(GameTime());
        // update_display_score (0x75A9C0): the shown score counts toward the score, twice its gap a second.
        const float score = CurrentScore();
        scoreDropped_ = score < lastScore_;
        lastScore_ = score;
        displayScore_ = (std::max)(0.0f, (std::min)(score, displayScore_ + (score - displayScore_) * seconds * 2.0f));
        BYTE* car = rail_.Car() != kNone ? static_cast<BYTE*>(ObjectFromHandle(rail_.Car())) : nullptr;
        const bool carAlive = car && *reinterpret_cast<const int*>(car + kHitPoints) != 0;
        if (carAlive && player && !rail_.PlayerAboard()) {
            DetermineRewardAndEnd(OutOfRange);  // gamelog_set_activity_failed_reason(8): out of the car (also the normal end)
            return;
        }
        const rails::State state = rail_.Frame();
        switch (state) {
        case rails::State::CompleteWait:
            if (!playedEnd_ && rail_.CarSpeed() <= kExitSpeed && player) {
                playedEnd_ = true;
                BYTE exit[4] = {};
                RequestExit(player, exit);
                rfa::LogDetail("Riding shotgun %s: at the drop-off: the player asked out (score %.2f of %.2f)", Name(), CurrentScore(), row_->target);
            }
            break;
        case rails::State::Complete:
            DetermineRewardAndEnd(OutOfRange);
            break;
        case rails::State::Failed:
            // Guerrilla's RUNNING ignores a failed rail (the car destroyed: its riders die with it, and the player's death
            // ends the run). Told once, in case he lived.
            if (!toldFailed_) {
                toldFailed_ = true;
                rfa::LogDetail("Riding shotgun %s: the rail failed (the car or Jorge gone) with the player %s; as Guerrilla's, the run waits for his death or his getting out",
                               Name(), player && !OnFoot(player) ? "in a vehicle" : "alive");
            }
            break;
        default:
            break;
        }
    }

    // determine_reward_and_end (0x7B3340): once.
    void DetermineRewardAndEnd(EndReason reason) {
        if (ended_) return;
        ended_ = true;
        GuerrillaVehicles_SetRailExitQuestion(nullptr);  // no longer running
        // dialogue_manager_cancel_all: the story and every radio line stopped.
        story_.clear();
        GuerrillaVoices_RadioCancel(0);
        if (const void* jorge = Jorge()) GuerrillaVoices_Stop(jorge);
        const rails::State s = rail_.GetState();
        const bool completed = s == rails::State::Complete || s == rails::State::CompleteWait;
        const float score = CurrentScore();
        const bool reached = score >= row_->target;
        if (completed && reached) {
            RecordVictory(Rewards{});
        } else {
            if (completed) reason = GoalNotReached;  // YOU FAILED TO CAUSE ENOUGH DAMAGE
            RecordLoss();
            rfa::LogDetail("Riding shotgun %s: lost (%s; score %.2f of %.2f)", Name(),
                           reason == GoalNotReached ? "not enough damage" : reason == PlayerDied ? "the player died" : "the player left the car", score, row_->target);
        }
        // hud_ui_activity_complete_start(VEHICLE_RAIL, won): AC 5 with riding_shotgun_load_info's numbers
        // (activity_riding_shotgun_get_score_results 0x75AC10).
        GuerrillaHudActivityResults results{};
        results.size = sizeof(results);
        results.mode = VehicleRail;
        results.success = completed && reached ? 1 : 0;
        results.reason = results.success ? 0 : static_cast<int>(reason);
        results.numbers[0] = row_->target;
        results.numbers[1] = score_.soldierDamage;
        results.numbers[2] = score_.buildingDamage;
        results.numbers[3] = score_.vehicleDamage;
        results.numbers[4] = BaseScore();
        results.numbers[5] = PenaltyValue();
        results.numbers[6] = score;
        awaitingResults_ = GuerrillaHud_ActivityComplete(&results) != 0;
        ChangeSub(Sub::WaitSplash);
        if (!awaitingResults_) End();
    }

    // activity_end_common (0x7AEC50).
    void EndCommon() {
        if (!n_) return;
        GuerrillaVehicles_SetRailExitQuestion(nullptr);
        SuspendDiversions(false);
        if (boarded_) liberation::UseTemporaryMorale(false);
        rail_.Release();
        if (!started_) return;  // offered only: nothing of the ride to undo
        roadblocks::CleanupAll();  // roadblock_destroy_all and its created objects
        SetIgnoreImportance(false);
        // activity_riding_shotgun_damage_cleanup (0x785D10): every building damaged during the ride rebuilt.
        int rebuilt = 0;
        for (DWORD handle : damaged_)
            if (RestoreObject(kWorld, nullptr, handle, false)) ++rebuilt;
        if (!damaged_.empty()) rfa::LogDetail("Riding shotgun %s: %d of %u buildings damaged during the ride rebuilt", Name(), rebuilt, static_cast<unsigned>(damaged_.size()));
        // je_rs_06's script turned traffic off and its "back on" waits for je_rs_07's node (Guerrilla's data bug): back on
        // at its own end.
        if (_stricmp(Name(), "je_rs_06") == 0) GuerrillaVehicles_SetAmbientVehiclesDisabled(false);
        UnloadScripts();
    }

    // activity_suspend_diversions / reinstate (area defense's).
    void SuspendDiversions(bool suspend) {
        if (suspended_ == suspend) return;
        suspended_ = suspend;
        for (int mode = 1; mode < kModes; ++mode) {
            Activity* other = Get(static_cast<Mode>(mode));
            if (!other || other->Modal() || other->GetMode() == ContinuousAttack || other->GetMode() == MissionVrail) continue;
            if (suspend) other->Disable(ByActivity);
            else other->Enable(ByActivity);
        }
    }

    // ---- The scripts: the row's file (terr01_<row>.scriptx, the world build's): its zone part runs as it's read (the
    // restore of its targets), its managed group set running.
    void LoadScripts() {
        if (scriptsLoaded_ || !row_) return;
        const std::string file = "terr01_" + row_->name + ".scriptx";
        if (!script::LoadFile(file.c_str())) {
            RFA_LOG_FIRST(4, "Riding shotgun %s: its script %s %s", Name(), file.c_str(), script::WhyNotRead());
            return;
        }
        scriptsLoaded_ = true;
        if (n_ && n_->base)
            for (const std::string& group : n_->base->scriptGroups)
                rfa::LogDetail("Riding shotgun %s: its script group %s: %d scripts running", Name(), group.c_str(), script::ActivateGroup(group.c_str()));
    }
    void UnloadScripts() {
        if (!scriptsLoaded_ || !n_ || !n_->base) return;
        scriptsLoaded_ = false;
        for (const std::string& group : n_->base->scriptGroups) script::TerminateGroup(group.c_str());
    }

    void ResetRun() {
        n_ = nullptr;
        row_ = nullptr;
        sub_ = Sub::Invalid;
        score_ = Score{};
        counted_.clear();
        damaged_.clear();
        displayScore_ = lastScore_ = 0.0f;
        scoreDropped_ = false;
        spawnBy_ = boardBy_ = 0;
        warnedBored_ = jorgeHurt_ = boarded_ = false;
        playedFire_ = played60_ = played30_ = playedEnd_ = false;
        won_ = ended_ = awaitingResults_ = toldFailed_ = false;
        storySection_ = 0;
        story_.clear();
        storyNextAt_ = 0;
        masonCall_ = 0;
        preSpawnBy_ = 0;
        suspended_ = false;
        scriptsLoaded_ = false;
        started_ = false;
    }

    RideNode* n_ = nullptr;
    const Row* row_ = nullptr;
    rails::Rail rail_;
    Sub sub_ = Sub::Invalid;
    Score score_{};
    std::unordered_map<DWORD, float> counted_;  // each building's share of its value counted so far
    std::unordered_set<DWORD> damaged_;         // the buildings damaged since boarding (the rebuild)
    float displayScore_ = 0.0f, lastScore_ = 0.0f;
    bool scoreDropped_ = false;
    int spawnBy_ = 0, boardBy_ = 0;
    bool warnedBored_ = false, jorgeHurt_ = false, boarded_ = false;
    bool playedFire_ = false, played60_ = false, played30_ = false, playedEnd_ = false;
    bool won_ = false, ended_ = false, awaitingResults_ = false, toldFailed_ = false;
    int storySection_ = 0;
    std::deque<StoryLine> story_;  // the story section's lines still to say
    int storyNextAt_ = 0;
    int masonCall_ = 0;            // Mason's call's radio message (PRE_SPAWN waits for it)
    int preSpawnBy_ = 0;
    bool suspended_ = false;
    bool scriptsLoaded_ = false;
    bool started_ = false;       // activity_start ran (the ride's world changes to undo at the end)
    // The offer's (kept past a run): the start line armed, the use prompt, the use key's last state.
    bool lineArmed_ = true, useHere_ = false, useDown_ = true;
};

RidingShotgunActivity* g_ridingShotgun = nullptr;

void StartCommand() {
    if (!g_commandRunning) return;
    ParseArguments(2, 0);
    const std::string row = g_commandWord;
    if (row.empty()) {
        ConsolePrint("rfg_rs_start <row>: je_rs_01 .. je_rs_07\n");
        return;
    }
    if (g_ridingShotgun) g_ridingShotgun->Console(row.c_str());
}

}  // namespace

Activity* MakeRidingShotgun() {
    static RidingShotgunActivity activity;
    g_ridingShotgun = &activity;
    return &activity;
}

bool RidingShotgunRunning() { return g_ridingShotgun && g_ridingShotgun->Riding(); }
bool RidingShotgunNodeDone(unsigned node) {
    for (const RideNode& n : g_nodes)
        if (n.node && n.node->handle == node) return n.completed;
    return false;
}
void RidingShotgunReloadProgress() { ReadProgress(); }
int RidingShotgunUsePrompt() { return g_ridingShotgun ? g_ridingShotgun->UsePrompt() : 0; }
void RidingShotgunChoose(int choice) {
    if (g_ridingShotgun) g_ridingShotgun->Choose(choice);
}
bool RidingShotgunTakePlayerDeath() { return g_ridingShotgun && g_ridingShotgun->TakePlayerDeath(); }
bool RidingShotgunScreen(Screen& screen) { return g_ridingShotgun && g_ridingShotgun->Fill(screen); }
void RidingShotgunStart(unsigned node) {
    if (g_ridingShotgun) g_ridingShotgun->StartAt(node, "a script's riding_shotgun_start");
}
void RidingShotgunPlayNextStorySection() {
    if (g_ridingShotgun) g_ridingShotgun->PlayNextStorySection();
}
unsigned VrailVehicle() { return g_ridingShotgun ? g_ridingShotgun->Car() : kNone; }
unsigned VrailPatrolSquad() { return g_ridingShotgun ? g_ridingShotgun->PatrolSquad() : kNone; }
void VrailChaseVehicleCount(int count) {
    if (g_ridingShotgun) g_ridingShotgun->SetChaseCount(count);
}

}  // namespace campaign::activities
