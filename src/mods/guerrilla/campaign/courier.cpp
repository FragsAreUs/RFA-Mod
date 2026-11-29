// Guerrilla's courier chase ("Interception": activity_courier_chase_data, mode Courier; RM addresses), step 8c-1b.
//
// Guerrilla's:
// - The table (courier_definitions_init 0xA8F280): activity_courier_chase.xtbl's rows, their speeds clamped to 1-30
//   (an Escape_Speed of 40 runs at 30), Start_Delay in seconds, the car's mass and health multipliers. The end points
//   (object_courier_end_point: courier_type, end_game_only; completed in the save).
// - The pick (collect_spawn_objects 0x7819B0, can_spawn 0xA3A400): an end point 130-450 m from the player, not
//   completed, not end-game only, its district not liberated; none once all are completed (the campaign's end isn't
//   ported).
// - activity_initialize 0x7B1E00: the courier's squad and car made at his route's patrol (its own place and matrix),
//   PATROL orders on it; the Start line. His destination's guard post comes with the row's managed layers (the world
//   build's: couriers.txt has each row's patrol, squad and route).
// - READY (do_frame_ready 0x7B5D10, check_for_start 0x7B5AD0 every 250 ms): he drives his route at Normal_Speed. Within
//   15 m of its last node: the offer ends quietly. The run starts if the player hits his car or him (the damage hook
//   in vehicle_apply_damage 0xBBFE67), or is in a vehicle within 50 m of him for Start_Delay; killed while offered:
//   the run starts and the case drops. Once his car is his: its hit points × Vehicle_Health_Multiplier and its extra
//   mass × Vehicle_Mass_Multiplier (apply_vehicle_health_and_mass_attributes 0x76C340), the car highlighted.
// - activity_start 0x7AD560: chased (Evade_Speed), the Spotted line, the tip Courier.
// - RUNNING (do_frame_active 0x7B7AE0, check_for_end 0x7B74A0): stuck 3 s within 5 m: forced out of his car. More than
//   100 m (across) from the player: 10 s at Catch_Up_Speed, then he's escaped (a loss: ESCAPED). Within 15 m of the
//   last node, or out of his car: at his destination (he's highlighted; out of his car before it: the alert red).
//   Dead (or gone): his car blown up (unless he's at his destination), the alert red, the courier_case where he was
//   (create_courier_case 0x7B1C10, 0.5 m up). The case: lost (FAILED) beyond 300 m of the player or in an enabled kill
//   region; picked up within 2.5 m (the alert yellow if green; the Captured line). Then the alert green: the Transmit
//   line, and the win (activity_end_victory 0x7B5D70: the tip Guerrilla_Action_Complete; EDF control -20 and morale
//   +20 in the end point's district; the end point completed).
// - Speeds (get_move_speed 0x757DD0): escaping Escape, catching up Catch_Up, chased Evade, else Normal.
// - The HUD (8c-2): render_icons 0x7817C0 (while his squad is there and he isn't escaping: the dropped case's
//   objective icon 40 with a dark 300 m ring shading the outside, and his courier icon 18 while his place is known);
//   render_regions 0x7818A0 (while he's the current activity and not escaping: a 100 m ring at him, green shading the
//   outside, red and plain while the 10 s run); the corner panel (hud_ui_missions_get_activity_courier_chase_info
//   0x896630: INTERCEPTION, get_subtitle 0x757D60's line, the metres to him "%i", the seconds left "%0.2f" while he's
//   out of range); the stamp after the run (hud_ui_missions_process_activity_status 0x895C40: COMPLETE, or ESCAPED /
//   FAILED, for 6 s).
//
// Here, not yet: his AI tweaks (Guerrilla's courier never stops for traffic or waits at intersections:
// patrol_path_goal 70000 and the vehicle AI's checks); his radio lines (logged); the handbook's Catch the Courier
// entry, opened at the offer (no activity opens its handbook entry yet). Ours: an offered
// courier the player never comes near is withdrawn once 600 m away (Guerrilla's squad simulates on its patrol out of
// view; the outcome is the same, an offer ended with no loss); the squad's attack orders when he's out of his car
// (Guerrilla's reassign_orders) are left to his own AI.
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "activity_base.h"
#include "attack_squads.h"
#include "hud/hud_api.h"
#include "campaign_api.h"
#include "kill_regions.h"
#include "liberation.h"
#include "messages.h"
#include "save.h"
#include "script_engine.h"
#include "tables.h"
#include "world_objects.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "voices/voices_api.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace campaign::activities {
namespace {

constexpr unsigned kNone = 0xFFFFFFFF;
// Guerrilla's tunables: start (Courier_chase_start_distance 50), end (Courier_chase_end_distance 100), out of bounds
// 10000 ms, victory control 20 and morale 20, the destination's 15 m (across), the case lost beyond 300 m (3D), picked
// up within 2.5 m (3D), stuck 3000 ms within 5 m, the end points 130-450 m from the player (3D), 250 ms between looks.
constexpr float kStartDistance = 50.0f, kEndDistance = 100.0f, kDestination = 15.0f, kCaseLost = 300.0f, kPickUp = 2.5f, kStuckMove = 5.0f;
constexpr float kSpawnLeast = 130.0f, kSpawnMost = 450.0f;
constexpr int kOutOfBoundsMs = 10000, kStuckMs = 3000, kPollMs = 250;
constexpr float kVictoryControl = 20.0f, kVictoryMorale = 20.0f;
constexpr float kLeastSpeed = 1.0f, kMostSpeed = 30.0f;  // courier_definitions_init's clamp
// Ours: an offer the player never comes near is withdrawn this far away (see the head); the squad and car given this
// long to be made (the car's model may stream in first).
constexpr float kWithdrawDistance = 600.0f;
constexpr int kMakeMs = 20000;
// Armageddon's orders (0x110212C): Patrol 5 on an object_patrol.
constexpr int kPatrolOrders = 5;
// Objects: the position +0x04, the orientation +0x10 (9 floats); a human's vehicle +0x1160; a vehicle's hit points
// (+0x4D14 most, +0x4D18 now: 0x609C40 keeps the share when the most changes).
constexpr DWORD kOrientation = 0x10, kHumanVehicle = 0x1160, kMostHitPoints = 0x4D14;
auto const SetMostHitPoints = reinterpret_cast<void(__cdecl*)(int most, DWORD vehicle)>(0x609C40);
// vehicle::set_extra_mass (thiscall, a bool) and set_extra_mass_value (thiscall, a float): the script action
// set_extra_mass's (0x922460), as Guerrilla's courier sets its car's extra_mass / extra_mass_value.
auto const SetExtraMass = reinterpret_cast<void(__thiscall*)(BYTE* vehicle, bool on)>(0x6031E0);
auto const SetExtraMassValue = reinterpret_cast<void(__thiscall*)(BYTE* vehicle, float value)>(0x5F3070);
// ai_vehicle_override_speed (cdecl: the vehicle, m/s; 0 clears it), as the convoys drive theirs.
auto const OverrideSpeed = reinterpret_cast<void(__cdecl*)(BYTE* vehicle, float speed)>(0x4B1760);
// vehicle_interaction_request_exit (a vi_exit_data of nothing asked), as the convoys' crews get out.
auto const RequestExit = reinterpret_cast<bool(__cdecl*)(BYTE* human, BYTE* exit)>(0x656A20);
// The AI's go-to (thiscall on a human's AI, the pointer at +0x174C: the place, run 2, standing 0, low priority 0, no
// cell), as attack_squads sends its people.
auto const GoTo = reinterpret_cast<int(__fastcall*)(BYTE* ai, void* unused, const float* place, int movement, int stance, int priority, DWORD cellLow,
                                                    DWORD cellHigh, bool flag)>(0x431C20);
constexpr DWORD kHumanAi = 0x174C;
// vehicle_blow_up (cdecl: the vehicle, the killer, a flag, the weapon, exploding), as damage_feeds wraps it.
auto const BlowUp = reinterpret_cast<void(__cdecl*)(BYTE* vehicle, BYTE* killer, DWORD flag, void* weapon, DWORD exploding)>(0x5FD1F0);
auto const VehicleByHandle = reinterpret_cast<BYTE*(__fastcall*)(void* world, void* unused, DWORD handle)>(0x42AF10);
void* const kWorld = reinterpret_cast<void*>(0x1870630);
// The case, made as car_bomb.cpp makes the M.O.A.B.: its item, its props, the world's object.
auto const ItemInfoNamed = reinterpret_cast<BYTE*(__cdecl*)(const char* name)>(0x7CF440);
auto const InitFlags = reinterpret_cast<void(__thiscall*)(DWORD* flags)>(0x465320);
auto const InitWord = reinterpret_cast<void(__thiscall*)(DWORD* word)>(0x9195A0);
auto const MakeProps = reinterpret_cast<void(__thiscall*)(BYTE* props, BYTE* item, const float* position, const float* orientation,
                                                          DWORD* flags, DWORD* word, DWORD collide, float unknown, int none)>(0x7CCF00);
auto const CreateObject = reinterpret_cast<BYTE*(__thiscall*)(void* world, BYTE* props, DWORD owner)>(0x611000);
auto const FreeProps = reinterpret_cast<void(__thiscall*)(BYTE* props)>(0x694580);
auto const DestroyObject = reinterpret_cast<void(__thiscall*)(void* world, BYTE* object, bool now)>(0x6D5450);
const DWORD* const kCollisionSetting = reinterpret_cast<const DWORD*>(0x1975E94);
// create_courier_case's item flags: simulate, cast_shadows, cast_drop_shadows (obj_item_flags bits 2, 13, 14), the
// rest cleared but the high bits the item's own.
constexpr DWORD kItemFlagsKept = 0xFFFC0000, kCaseFlags = 0x6004;
const float kIdentity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
const char* const kCaseItem = "courier_case";
// The objective highlights (convoy.cpp's): Guerrilla's NEUTRAL is Armageddon's waypoint.
auto const HighlightAdd = reinterpret_cast<void(__cdecl*)(unsigned handle, int purpose, int style)>(0x914C30);
auto const HighlightRemove = reinterpret_cast<void(__cdecl*)(unsigned handle)>(0x914D20);
constexpr int kHighlightWaypoint = 0, kHighlightDefaultStyle = -1;
// The map icons (convoy.cpp's colours and placement): MAP_ELEMENT_COURIER_ICON 18, MAP_ELEMENT_MISSION_OBJECTIVE 40.
constexpr unsigned long kIconColour = 0xFFFFFFFF, kCompletedIconColour = 0xFF828282;
constexpr int kSticky = 1;
const char* const kCourierPicture = "ui_map_icon_courier";
const char* const kCasePicture = "ui_map_icon_objective";
// The minimap's rings (add_decal of CIRCLE_FILLED_OUTLINE): the case's (render_icons: rgba 0, 0, 0, 170, shading the
// outside, kCaseLost across) and the chase's (render_regions: kEndDistance across, green 100, 230, 100, 100 shading
// the outside; red 230, 100, 100, 100 while the out-of-range seconds run).
constexpr unsigned char kCaseRing[4] = {0, 0, 0, 170}, kChaseRing[4] = {100, 230, 100, 100}, kOutOfRangeRing[4] = {230, 100, 100, 100};

float Distance2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}
float Across2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz;
}
DWORD HandleOf(const void* object) { return object ? *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(object) + 0x68) : kNone; }
bool IsDead(void* object) {
    using IsDeadFn = bool(__thiscall*)(void* object);
    return reinterpret_cast<IsDeadFn>((*reinterpret_cast<void***>(object))[4])(object);  // is_killed
}
DWORD VehicleOfHuman(const void* human) { return human ? *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(human) + kHumanVehicle) : kNone; }

// One activity_courier_chase.xtbl row, with its route (couriers.txt).
struct Definition {
    std::string name;
    float normal = 8, evade = 25, catchUp = 15, escape = 30;
    int startDelaySeconds = 3;
    float massMultiplier = 1, healthMultiplier = 1;
    BaseData baseData;
    bool hasBaseData = false;
    unsigned patrol = kNone;     // the route's object_patrol (in the row's managed layers)
    std::string squad, group;    // ours: the squad's district version, the vehicle group as the vehicles build names it
    std::vector<Vector> route;   // its navpoints from patrol_start
    bool hasRoute = false;
    // Radio_Messages: each field (Courier_Start_Male, Out_Of_Range_Response_Female, ...) and its voice line.
    std::vector<std::pair<std::string, std::string>> radio;
};
std::vector<Definition> g_definitions;

struct EndPoint {
    const world::Object* node = nullptr;
    Definition* def = nullptr;
    bool endGameOnly = false;
    bool completed = false;
};
std::vector<EndPoint> g_ends;
bool g_loaded = false, g_haveTable = false;

Definition* FindDefinition(const std::string& name) {
    for (Definition& def : g_definitions)
        if (_stricmp(def.name.c_str(), name.c_str()) == 0) return &def;
    return nullptr;
}

EndPoint* FindEnd(unsigned handle) {
    for (EndPoint& end : g_ends)
        if (end.node->handle == handle) return &end;
    return nullptr;
}

std::string SaveSection(unsigned handle) { return save::ForObject("courier", handle); }

float Clamped(float speed) { return (std::min)(kMostSpeed, (std::max)(kLeastSpeed, speed)); }

bool True(const std::string& text) { return text == "1" || _stricmp(text.c_str(), "true") == 0 || _stricmp(text.c_str(), "yes") == 0; }

// couriers.txt (the world build: GuerrillaActivityLayers.CourierList).
void LoadRoutes() {
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\couriers.txt");
    if (!file) {
        rfa::Log("Couriers: no mods\\guerrilla_world\\couriers.txt (the world built before couriers: build the world again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    Definition* def = nullptr;
    std::string line;
    int routes = 0;
    while (std::getline(file, line)) {
        std::istringstream in(line);
        std::string kind;
        if (!(in >> kind) || kind[0] == ';') continue;
        if (kind == "courier") {
            std::string name, patrol, squad, group;
            if (!(in >> name >> patrol >> squad >> group)) continue;
            def = FindDefinition(name);
            if (!def) continue;
            def->patrol = std::stoul(patrol, nullptr, 16);
            def->squad = squad;
            def->group = group;
            def->route.clear();
            ++routes;
        } else if (kind == "point" && def) {
            std::string handle;
            Vector at{};
            if (in >> handle >> at.x >> at.y >> at.z) def->route.push_back(at);
        }
    }
    for (Definition& d : g_definitions) d.hasRoute = d.patrol != kNone && d.route.size() >= 2;
    rfa::LogDetail("Couriers: %d routes in couriers.txt", routes);
}

void Load() {
    if (g_loaded) return;
    g_loaded = true;
    std::vector<tables::Element> rows;
    if (!tables::Load("activity_courier_chase", rows)) {
        rfa::Log("Couriers: no activity_courier_chase.xtbl in mods\\guerrilla_campaign\\tables (build the people again with GuerrillaBuilder.exe); none is offered");
        return;
    }
    for (const tables::Element& row : rows) {
        Definition def;
        def.name = row.Text("Name");
        if (const tables::Element* radio = row.Child("Radio_Messages"))
            for (const tables::Element& field : radio->children)
                if (!field.text.empty()) def.radio.emplace_back(field.name, field.text);
        def.normal = Clamped(row.Number("Normal_Speed", 8.0f));
        def.evade = Clamped(row.Number("Evade_Speed", 25.0f));
        def.catchUp = Clamped(row.Number("Catch_Up_Speed", 15.0f));
        def.escape = Clamped(row.Number("Escape_Speed", 30.0f));
        def.startDelaySeconds = row.Int("Start_Delay", 3);
        def.massMultiplier = row.Number("Vehicle_Mass_Multiplier", 1.0f);
        def.healthMultiplier = row.Number("Vehicle_Health_Multiplier", 1.0f);
        if (const BaseData* data = FindBaseData(row.Text("base_activity_data"))) {
            def.baseData = *data;
            def.hasBaseData = true;
        }
        g_definitions.push_back(def);
    }
    LoadRoutes();
    g_haveTable = !g_definitions.empty();
    int without = 0;
    for (const world::Object* node : world::OfClass("object_courier_end_point")) {
        EndPoint end;
        end.node = node;
        end.def = FindDefinition(node->Property("courier_type"));
        end.endGameOnly = True(node->Property("end_game_only"));
        if (!end.def || !end.def->hasBaseData || !end.def->hasRoute) ++without;
        g_ends.push_back(end);
    }
    rfa::LogDetail("Couriers: %u activity_courier_chase.xtbl rows, %u end points%s", static_cast<unsigned>(g_definitions.size()),
                   static_cast<unsigned>(g_ends.size()), without ? " (some without their row, activity.xtbl row or route: not offered)" : "");
}

void ReadProgress() {
    for (EndPoint& end : g_ends) end.completed = save::Int(SaveSection(end.node->handle).c_str(), "complete", 0) != 0;
}

bool Liberated(int district) {
    const liberation::District* d = liberation::GetDistrict(district);
    return d && d->liberated;
}

// courier_chase_radio_lines (play_radio_line 0x757CB0), through guerrilla_voices' radio (step 12c): the start by OFFCAM
// with the courier's icon (_Male or _Female at random); Mason's (PCM01) spotted, out of range, captured and transmit
// lines, each but the first with ACTIVE's reply (_Response_Male/_Female) 500 ms after it.
enum Line { kStartLine, kSpottedLine, kOutOfRangeLine, kCapturedLine, kTransmitLine, kLines };
const char* const kLineTags[kLines] = {"Courier_Start", "Courier_Spotted", "Out_Of_Range", "Captured_Data", "Transmit_Data"};

using RegisterCommandFn = void*(__fastcall*)(void* command, void* unused, const char* name, const char* description, int type, void (*handler)());
auto const RegisterCommand = reinterpret_cast<RegisterCommandFn>(0xC7BD70);
BYTE g_startCommand[32];
void StartCommand();

class CourierActivity : public Activity {
public:
    CourierActivity() : Activity(Courier, true, true) {}

    // collect_spawn_objects (0x7819B0) with collect_nodes_incomplete (0x781590) and can_spawn (0xA3A400).
    bool CollectSpawnObjects(const Vector& player, std::vector<const world::Object*>& nodes) const override {
        if (!g_haveTable) return false;
        bool allDone = true;
        for (const EndPoint& end : g_ends) allDone = allDone && end.completed;
        if (allDone) return false;  // collect_nodes_complete: only after the last mission (not ported)
        for (const EndPoint& end : g_ends) {
            if (!end.def || !end.def->hasBaseData || !end.def->hasRoute || end.completed || end.endGameOnly) continue;
            if (Liberated(liberation::DistrictAt(end.node->pos))) continue;
            const float d2 = Distance2(end.node->pos, player);
            if (d2 <= kSpawnLeast * kSpawnLeast || d2 >= kSpawnMost * kSpawnMost) continue;
            nodes.push_back(end.node);
        }
        return !nodes.empty();
    }

    const BaseData* NodeBaseData(const world::Object& node) const override {
        const EndPoint* end = FindEnd(node.handle);
        return end && end->def && end->def->hasBaseData ? &end->def->baseData : nullptr;
    }

    // For the console: a run from an end point now, whatever its distance.
    bool StartAt(EndPoint& end, const char* how) {
        if (!end.def || !end.def->hasBaseData || !end.def->hasRoute) return false;
        int district = liberation::DistrictAt(end.node->pos);
        if (district < 0) district = liberation::PlayerDistrict();
        if (!StartSpawn(end.node->handle, &end.def->baseData, district)) return false;
        rfa::LogDetail("Courier %s: started (%s) at its end point %08X", end.def->name.c_str(), how, end.node->handle);
        return true;
    }

    void Reset() override {
        Activity::Reset();
        ResetCourier();
    }

    // level_init (0x797040).
    void LevelInit() override {
        static bool commandAdded = false;
        if (!commandAdded) {
            commandAdded = true;
            RegisterCommand(g_startCommand, nullptr, "rfg_cu_start", "Starts one of Guerrilla's couriers from its end point now (je_cu_01, je_cu_02, ...)", 3,
                            &StartCommand);
        }
        Activity::LevelInit();
        Load();
        ReadProgress();
        ResetCourier();
        stampEndsAt_ = -1;
        stampEscaped_ = false;
    }

    // The damage hook (vehicle_apply_damage 0xBBFE67, activity_cc_courier_damaged_start 0x757E50): the player hits his
    // car (or him) while he's offered.
    bool Listens() const override { return true; }
    void RegisterDamage(void* victim, void* attacker, float) override {
        if (state_ != State::Ready || !victim) return;
        const DWORD handle = HandleOf(victim);
        if ((handle == car_ || (handle == leader_ && leader_ != kNone)) && PlayerControlled(attacker)) {
            if (!damageStart_) rfa::LogDetail("Courier %s: the player hit him", Name());
            damageStart_ = true;
            nextLook_ = 0;
        }
    }

    // render_icons (0x7817C0), while his squad is there and he isn't escaping: the dropped case's objective icon
    // (sticky, the default colour; its ring is in Rings), then his own while his place is known (the completed colour
    // once the data is transmitted).
    int MapIcons(GuerrillaCampaignIcon* icons, int most) const override {
        if (!end_ || most <= 0 || squad_.squad == kNone || escaping_) return 0;
        int count = 0;
        auto add = [&](const Vector& at, const char* picture, unsigned long colour) {
            if (count >= most) return;
            GuerrillaCampaignIcon& icon = icons[count++];
            icon.x = at.x;
            icon.y = at.y;
            icon.z = at.z;
            icon.picture = picture;
            icon.placement = kSticky;
            icon.color = colour;
            icon.onWorldMap = 1;
        };
        if (CaseShown()) add(casePlace_, kCasePicture, kIconColour);
        if (PlaceKnown()) add(last_, kCourierPicture, completed_ ? kCompletedIconColour : kIconColour);
        return count;
    }

    // get_icon_image_name (0x757DC0): the minimap's bitmap 18.
    const char* IconImageName() const override { return end_ ? kCourierPicture : nullptr; }

    // The GPS key's target: the first icon render_icons gives (the case once it's dropped, else him).
    bool SpawnedIcon(unsigned node, Vector& at) const override {
        if (node != node_) return false;
        GuerrillaCampaignIcon icon{};
        icon.size = sizeof(icon);
        if (MapIcons(&icon, 1) != 1) return false;
        at = Vector{icon.x, icon.y, icon.z};
        return true;
    }

    // The minimap's rings now: the dropped case's (render_icons' decal), then the chase's (render_regions, only while
    // he's the current activity). How many were written.
    int Rings(GuerrillaCampaignMapRing* rings, int most) const {
        if (!end_ || squad_.squad == kNone || escaping_ || most <= 0) return 0;
        int count = 0;
        auto add = [&](const Vector& at, float radius, const unsigned char* colour, bool inverted) {
            if (count >= most) return;
            rings[count++] = {at.x, at.z, radius, colour[0], colour[1], colour[2], colour[3], inverted ? 1 : 0};
        };
        if (CaseShown()) add(casePlace_, kCaseLost, kCaseRing, true);
        if (IsActive() && PlaceKnown()) {
            const bool counting = outOfBoundsAt_ >= 0;
            add(last_, kEndDistance, counting ? kOutOfRangeRing : kChaseRing, !counting);
        }
        return count;
    }

    // For guerrilla_hud: the corner panel while the chase runs (MissionInfo, LUA_ACTIVITY_CATCH_THE_COURIER), and the
    // stamp for 6 s after it (MissionStatus: COMPLETE, or ESCAPED if he got away, else FAILED), over the panel as it
    // was at the end.
    bool Fill(Screen& screen) const {
        if (end_ && state_ == State::Running) {
            Panel(screen);
            return true;
        }
        const int now = GameTime();
        if (stampEndsAt_ <= now || stampEndsAt_ - now > kResultStampMs) return false;
        screen = stampPanel_;
        if (stampWon_) {
            screen.success = true;
            screen.result = "MISS_COMPLETE_MALE";
        } else {
            screen.failure = stampEscaped_ ? "MISS_ESCAPED" : "MISS_FAILED";
        }
        screen.elapsedMs = stampEndsAt_ - now;  // the stamp's time left
        return true;
    }

    // The scripts' words (8c-1c). get_active_courier_squad_handle (0x757FC0): his squad, offered or running.
    unsigned SquadHandle() const { return end_ ? squad_.squad : kNone; }
    // courier_escape (0x757D40): if he isn't chased yet, the offer ends next frame (quietly).
    void Escape() {
        if (!end_ || chased_) return;
        endNextFrame_ = true;
        rfa::LogDetail("Courier %s: his script's courier_escape: the offer ends", Name());
    }
    // courier_exit_and_defend (RM 0xB29BA0): he's made to get out of his car and stand by the object (Guerrilla's DEFEND
    // orders at it; Armageddon has no orders for a squad that no node made: he's sent there, as the alert orders send
    // theirs).
    void ExitAndDefend(unsigned object) {
        if (!end_ || leader_ == kNone) return;
        defendAt_ = object;
        sentToDefend_ = false;
        if (BYTE* leader = static_cast<BYTE*>(ObjectFromHandle(leader_)); leader && VehicleOfHuman(leader) != kNone) {
            BYTE exit[4] = {};
            RequestExit(leader, exit);
        }
        stuckAt_ = -1;
        rfa::LogDetail("Courier %s: his script's courier_exit_and_defend %08X", Name(), object);
    }

protected:
    // activity_initialize (0x7B1E00): the squad is made in the frames that follow (its car's model may stream in).
    bool Initialize() override {
        EndPoint* end = FindEnd(node_);
        if (!end || !end->def || !end->def->hasRoute) return false;
        if (!Activity::Initialize()) return false;
        ResetCourier();
        end_ = end;
        stampEscaped_ = false;  // activity_cc_most_recent_courier_escaped
        madeBy_ = GameTime() + kMakeMs;
        male_ = rand() % 100 < 50;
        Play(kStartLine);
        rfa::LogDetail("Courier %s: offered (%s in %s, his route %u points)", Name(), end->def->squad.c_str(), end->def->group.c_str(),
                       static_cast<unsigned>(end->def->route.size()));
        return true;
    }

    void FrameReady(float) override {
        if (!end_) return;
        const int now = GameTime();
        if (endNextFrame_) {  // do_frame_ready: end_activity_next_frame
            End();
            return;
        }
        if (squad_.squad == kNone) {
            TrySpawn(now);
            return;
        }
        Look();
        if (!squad_.hadMembers && now - squad_.madeAt > attack_squads::kMakeVehicleMs) {
            rfa::Log("Courier %s: the game never made his people (%d s); the offer ends", Name(), attack_squads::kMakeVehicleMs / 1000);
            Kill();
            return;
        }
        // do_frame_ready: within 15 m of his route's end, the offer ends quietly.
        if (known_ && Across2(last_, Destination()) < kDestination * kDestination) {
            rfa::LogDetail("Courier %s: reached his destination unchased; the offer ends", Name());
            End();
            return;
        }
        if (void* player = Player(); player && known_ && Distance2(PositionOf(player), last_) > kWithdrawDistance * kWithdrawDistance) {
            rfa::LogDetail("Courier %s: %.0f m from the player, never chased; the offer is withdrawn", Name(), sqrtf(Distance2(PositionOf(player), last_)));
            End();
            return;
        }
        ApplyAttributes();
        ApplySpeed();
        CheckForStart(now);
    }

    bool Start() override {
        if (!Activity::Start()) return false;
        chased_ = true;
        outOfBoundsAt_ = -1;
        Play(kSpottedLine);
        messages::Tip("Courier", 4000);
        rfa::LogDetail("Courier %s: the chase starts", Name());
        return true;
    }

    void FrameActive(float) override {
        if (!end_) return;
        const int now = GameTime();
        if (endNextFrame_) {
            End();
            return;
        }
        Look();
        SendToDefend();
        // do_frame_active: stuck 3 s within 5 m of a place, he's made to get out.
        if (BYTE* car = Car(); car && leader_ != kNone && !dropped_) {
            if (stuckAt_ >= 0 && Distance2(stuckPlace_, last_) > kStuckMove * kStuckMove) stuckAt_ = -1;
            else if (stuckAt_ >= 0 && now >= stuckAt_) {
                if (BYTE* leader = static_cast<BYTE*>(ObjectFromHandle(leader_)); leader && VehicleOfHuman(leader) == car_) {
                    BYTE exit[4] = {};
                    RequestExit(leader, exit);
                    RFA_LOG_DETAIL_FIRST(10, "Courier %s: stuck for 3 s; he gets out", Name());
                }
            } else if (stuckAt_ < 0 && carSpeed_ < 0.5f && chased_) {
                stuckAt_ = now + kStuckMs;
                stuckPlace_ = last_;
            }
        }
        if (escaping_) {
            Escaped();
            return;
        }
        if (outOfBoundsAt_ >= 0) {
            if (now >= outOfBoundsAt_) {
                escaping_ = true;
                catchUp_ = false;
                Escaped();
                return;
            }
            catchUp_ = true;
        } else {
            catchUp_ = false;
        }
        if (!atDestination_ && known_ && leader_ != kNone && Across2(last_, Destination()) < kDestination * kDestination) ReachedDestination(false);
        CheckForEnd(now);
        if (state_ == State::Running) ApplySpeed();
    }

    void RecordVictory(const Rewards&) override {
        if (victoryRecorded_) return;
        KeepStamp(true);
        messages::Tip("Guerrilla_Action_Complete", 4000);
        if (end_) {
            end_->completed = true;
            save::SetInt(SaveSection(end_->node->handle).c_str(), "complete", 1);
        }
        // apply_standard_rewards in the end point's district.
        const int district = district_;
        district_ = end_ ? liberation::DistrictAt(end_->node->pos) : -1;
        Activity::RecordVictory(Rewards{kVictoryControl, kVictoryMorale, 0});
        district_ = district;
        rfa::LogDetail("Courier %s: won (EDF control -%.0f, morale +%.0f)", Name(), kVictoryControl, kVictoryMorale);
    }

    // activity_end_common (0x7A8EC0): his squad let go, the highlights off, the case taken away.
    void End() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        UnloadScripts();
        ClearHighlights();
        if (squad_.squad != kNone) {
            if (BYTE* car = Car()) OverrideSpeed(car, 0.0f);
            attack_squads::LetGo(squad_);
        }
        RemoveCase();
        Activity::End();
        ResetCourier();
    }

    // activity_kill (0x7A8DF0): his squad and car taken away at once.
    void Kill() override {
        if (state_ == State::Wait || state_ == State::Shutdown) return;
        UnloadScripts();
        ClearHighlights();
        if (squad_.squad != kNone) attack_squads::RemoveNow(squad_);
        RemoveCase();
        Activity::End();
        ResetCourier();
    }

private:
    void ResetCourier() {
        end_ = nullptr;
        squad_ = attack_squads::Squad{};
        car_ = leader_ = caseItem_ = lastLeader_ = kNone;
        simulated_ = killed_ = false;
        highlightedCar_ = highlightedLeader_ = highlightedCase_ = false;
        known_ = false;
        last_ = casePlace_ = Vector{};
        carSpeed_ = 0.0f;
        lastSeenAt_ = -1;
        madeBy_ = -1;
        nextLook_ = 0;
        startDelayAt_ = -1;
        outOfBoundsAt_ = -1;
        stuckAt_ = -1;
        stuckPlace_ = Vector{};
        attributesApplied_ = false;
        damageStart_ = chased_ = escaping_ = catchUp_ = atDestination_ = dropped_ = retrieved_ = completed_ = false;
        played_ = 0;
        male_ = false;
        endNextFrame_ = false;
        defendAt_ = kNone;
        sentToDefend_ = false;
        scriptsLoaded_ = false;
    }

    // The row's managed script groups (activity_base::load_managed_script_group RM 0x77F1A0; here once his squad is
    // made, as Guerrilla's activity_initialize makes it before: the scripts find it by get_active_courier_squad_handle):
    // each group's file (terr01_<group>.scriptx, the world build's) read and its scripts set running. Its own scripts
    // outside the group (the destination's building restored) run as the file is read.
    void LoadScripts() {
        if (scriptsLoaded_ || !end_) return;
        scriptsLoaded_ = true;
        for (const std::string& group : end_->def->baseData.scriptGroups) {
            const std::string file = "terr01_" + group + ".scriptx";
            if (!script::LoadFile(file.c_str())) {
                RFA_LOG_FIRST(4, "Courier %s: his script %s %s; he runs without it", Name(), file.c_str(), script::WhyNotRead());
                continue;
            }
            const int running = script::ActivateGroup(group.c_str());
            rfa::LogDetail("Courier %s: script %s read, its group %s: %d scripts running", Name(), file.c_str(), group.c_str(), running);
        }
    }

    // activity_base::unload_managed_script_group (RM 0x7696A0): the groups' scripts ended.
    void UnloadScripts() {
        if (!scriptsLoaded_ || !end_) return;
        scriptsLoaded_ = false;
        for (const std::string& group : end_->def->baseData.scriptGroups) {
            const int freed = script::TerminateGroup(group.c_str());
            rfa::LogDetail("Courier %s: script group %s ended (%d scripts)", Name(), group.c_str(), freed);
        }
    }

    // Once out of his car after courier_exit_and_defend, he runs to the object.
    void SendToDefend() {
        if (defendAt_ == kNone || sentToDefend_ || leader_ == kNone) return;
        BYTE* leader = static_cast<BYTE*>(ObjectFromHandle(leader_));
        const void* object = ObjectFromHandle(defendAt_);
        if (!leader || !object || VehicleOfHuman(leader) != kNone) return;
        BYTE* ai = *reinterpret_cast<BYTE**>(leader + kHumanAi);
        if (!ai) return;
        sentToDefend_ = true;
        const Vector at = PositionOf(object);
        GoTo(ai, nullptr, &at.x, 2, 0, 0, kNone, kNone, false);
        rfa::LogDetail("Courier %s: out of his car; he runs to %08X (%.0f, %.0f, %.0f)", Name(), defendAt_, at.x, at.y, at.z);
    }

    // The case is on the maps while it lies dropped, not picked up; his place while his squad is alive and seen.
    bool CaseShown() const { return dropped_ && !retrieved_ && caseItem_ != kNone; }
    bool PlaceKnown() const { return known_; }  // his, or (simulated) his squad's (get_courier_position)

    // get_subtitle (0x757D60), the first of his flags that's set: catching up, escaping, the data picked up, dropped,
    // at his destination, chased.
    const char* Subtitle() const {
        if (catchUp_) return "ACT_COURIER_CATCH";
        if (escaping_) return "ACT_COURIER_ESCAPING";
        if (retrieved_) return "ACT_COURIER_LOSE_ALERT";
        if (dropped_) return "ACT_COURIER_GET_DATA";
        if (atDestination_) return "ACT_COURIER_KILL";
        if (chased_) return "ACT_COURIER_FOLLOW_COURIER";
        return "";
    }

    // hud_ui_missions_get_activity_courier_chase_info (0x896630): the title, the subtitle, the metres across to him
    // ("%i", while his squad is there) and, while he's out of range, the seconds left ("%0.2f", at least 0).
    void Panel(Screen& screen) const {
        screen = {};
        screen.mode = Courier;
        screen.screen = 2;
        screen.title = "MISS_CTC";
        screen.objective = Subtitle();
        char text[32];
        if (void* player = Player(); player && PlaceKnown()) {
            sprintf_s(text, "%i", static_cast<int>(sqrtf(Across2(PositionOf(player), last_))));
            screen.distance = text;
        }
        if (outOfBoundsAt_ >= 0) {
            const int left = (std::max)(0, outOfBoundsAt_ - GameTime());
            sprintf_s(text, "%0.2f", static_cast<double>(left) / 1000.0);
            screen.timer = text;
            screen.outOfRange = true;
        }
    }

    // The run's end (victory or loss): the panel as it is now, kept under the stamp.
    void KeepStamp(bool won) {
        Panel(stampPanel_);
        stampWon_ = won;
        stampEndsAt_ = GameTime() + kResultStampMs;
    }

    const char* Name() const { return end_ && end_->def ? end_->def->name.c_str() : "?"; }
    Vector Destination() const { return end_ && end_->def && !end_->def->route.empty() ? end_->def->route.back() : Vector{}; }
    BYTE* Car() const { return car_ != kNone ? VehicleByHandle(kWorld, nullptr, car_) : nullptr; }

    // The squad and car at the route's patrol, PATROL orders on it.
    void TrySpawn(int now) {
        const Definition& def = *end_->def;
        BYTE* patrol = static_cast<BYTE*>(ObjectFromHandle(def.patrol));
        if (patrol) {
            attack_squads::Order order;
            order.squad = def.squad;
            order.group = def.group;
            order.place = PositionOf(patrol);
            order.target = def.patrol;
            order.orders = kPatrolOrders;
            order.ownTeam = true;
            order.orientation = reinterpret_cast<const float*>(patrol + kOrientation);
            order.forceSpawn = true;
            order.who = "a courier";
            std::string why;
            switch (attack_squads::Make(order, squad_, why)) {
            case attack_squads::Made::Made:
                rfa::LogDetail("Courier %s: %s made at his patrol %08X (%.0f, %.0f, %.0f), PATROL orders on it", Name(), squad_.what.c_str(), def.patrol,
                               order.place.x, order.place.y, order.place.z);
                LoadScripts();
                return;
            case attack_squads::Made::Failed:
                rfa::Log("Courier %s: no courier made (%s); the offer ends", Name(), why.c_str());
                Kill();
                return;
            case attack_squads::Made::Wait:
                break;
            }
        }
        if (now >= madeBy_) {
            rfa::Log("Courier %s: %s after %d s; the offer ends", Name(),
                     patrol ? "the game made no squad and car" : "his patrol (the row's managed layers) isn't there", kMakeMs / 1000);
            Kill();
        }
    }

    // His squad now: its leader, its car, where he is (the car's place while he's in it), the car's speed.
    // get_courier_position (0x76BFE0): a squad simulated (no one of it made, as when it is far from the player) is where
    // its squad object is; else where its leader is. Ours: a squad with no living member is simulated unless its last
    // leader lies dead (Armageddon's squads have no simulated flag read here); before, one whose people the game took
    // away out of view counted as killed, and the run started with the case dropped far off.
    void Look() {
        const std::vector<BYTE*> members = attack_squads::Members(squad_.squad);
        if (!members.empty()) {
            squad_.hadMembers = true;
            leader_ = HandleOf(members[0]);
            lastLeader_ = leader_;
            simulated_ = false;
            const DWORD car = attack_squads::VehicleOf(squad_, members);
            if (car != kNone) car_ = car;
        } else {
            leader_ = kNone;
            BYTE* body = lastLeader_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(lastLeader_)) : nullptr;
            if (body && IsDead(body) && !killed_) {
                killed_ = true;
                rfa::LogDetail("Courier %s: killed", Name());
            }
            if (!killed_ && !simulated_) rfa::LogDetail("Courier %s: no one of his squad is in the world (simulated): where his squad is", Name());
            simulated_ = !killed_;
        }
        BYTE* leader = leader_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(leader_)) : nullptr;
        BYTE* car = Car();
        const bool inCar = leader && car && VehicleOfHuman(leader) == car_;
        const void* squadObject = simulated_ && squad_.squad != kNone ? ObjectFromHandle(squad_.squad) : nullptr;
        if (leader || squadObject) {
            const Vector now = leader ? (inCar ? PositionOf(car) : PositionOf(leader)) : PositionOf(squadObject);
            const int time = GameTime();
            if (known_ && lastSeenAt_ >= 0 && time > lastSeenAt_) carSpeed_ = sqrtf(Distance2(now, last_)) * 1000.0f / static_cast<float>(time - lastSeenAt_);
            last_ = now;
            lastSeenAt_ = time;
            known_ = true;
        }
    }

    // His squad is there: its object, and (once made) a living leader or no one of it made (simulated); not once killed.
    bool SquadAlive() const {
        if (squad_.squad == kNone || !ObjectFromHandle(squad_.squad)) return false;
        if (!squad_.hadMembers) return true;  // not made yet
        return leader_ != kNone || (simulated_ && !killed_);
    }

    // apply_vehicle_health_and_mass_attributes (0x76C340): once his car is his.
    void ApplyAttributes() {
        if (attributesApplied_ || leader_ == kNone) return;
        BYTE* car = Car();
        BYTE* leader = static_cast<BYTE*>(ObjectFromHandle(leader_));
        if (!car || !leader || VehicleOfHuman(leader) != car_) return;
        attributesApplied_ = true;
        const Definition& def = *end_->def;
        const int most = *reinterpret_cast<const int*>(car + kMostHitPoints);
        const int scaled = (std::max)(1, static_cast<int>(static_cast<float>(most) * def.healthMultiplier));
        SetMostHitPoints(scaled, car_);
        SetExtraMass(car, true);
        SetExtraMassValue(car, (std::max)(def.massMultiplier, 1.0f));
        HighlightAdd(car_, kHighlightWaypoint, kHighlightDefaultStyle);
        highlightedCar_ = true;
        rfa::LogDetail("Courier %s: his car %08X, hit points %d -> %d (x %.1f), extra mass x %.1f", Name(), car_, most, scaled, def.healthMultiplier,
                       (std::max)(def.massMultiplier, 1.0f));
    }

    // get_move_speed (0x757DD0), applied each frame (Guerrilla's at each patrol node and replan).
    void ApplySpeed() {
        if (dropped_ || atDestination_) return;
        BYTE* car = Car();
        BYTE* leader = leader_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(leader_)) : nullptr;
        if (!car || !leader || VehicleOfHuman(leader) != car_) return;
        const Definition& def = *end_->def;
        OverrideSpeed(car, escaping_ ? def.escape : catchUp_ ? def.catchUp : chased_ ? def.evade : def.normal);
    }

    // check_for_start (0x7B5AD0), every 250 ms.
    void CheckForStart(int now) {
        if (now < nextLook_) return;
        nextLook_ = now + kPollMs;
        if (!SquadAlive()) {
            // Killed while offered: the run starts and the case drops where he was (never made, or gone while
            // simulated: activity_kill, the offer ends).
            if (!squad_.hadMembers || (simulated_ && !killed_)) {
                rfa::LogDetail("Courier %s: his squad went %s; the offer ends", Name(), squad_.hadMembers ? "while no one of it was in the world" : "before it was made");
                Kill();
                return;
            }
            startDelayAt_ = -1;
            if (BeginStartUp()) {
                rfa::LogDetail("Courier %s: killed before the chase; the run starts", Name());
                CreateCase(last_);
            } else {
                Kill();
            }
            return;
        }
        if (damageStart_) {
            if (!BeginStartUp()) Kill();
            return;
        }
        void* player = Player();
        if (!player || !known_ || Distance2(PositionOf(player), last_) > kStartDistance * kStartDistance) {
            startDelayAt_ = -1;  // (Guerrilla's: kept while he's farther; armed again from the player's next approach)
            return;
        }
        if (VehicleOfHuman(player) == kNone) {
            startDelayAt_ = -1;
            return;
        }
        if (startDelayAt_ < 0) {
            startDelayAt_ = now + end_->def->startDelaySeconds * 1000;
            return;
        }
        if (now >= startDelayAt_) {
            rfa::LogDetail("Courier %s: followed in a vehicle within %.0f m for %d s", Name(), kStartDistance, end_->def->startDelaySeconds);
            if (!BeginStartUp()) Kill();
        }
    }

    // check_for_end (0x7B74A0).
    void CheckForEnd(int now) {
        void* player = Player();
        if (!player) return;
        const Vector at = PositionOf(player);
        if (retrieved_) {
            if (liberation::AlertLevel() == 0 && !completed_) {
                completed_ = true;
                Play(kTransmitLine);
            }
            // (Guerrilla waits for the dialogue to end: the lines aren't played yet.)
            if (completed_) {
                RecordVictory(Rewards{});
                End();
            }
            return;
        }
        if (dropped_) {
            if (BYTE* item = caseItem_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(caseItem_)) : nullptr) casePlace_ = PositionOf(item);
            if (Distance2(at, casePlace_) > kCaseLost * kCaseLost) {
                Lose("the data case was left more than 300 m behind");
                return;
            }
            if (kill_regions::InsideEnabled(casePlace_)) {
                Lose("the data case lies in a kill region");
                return;
            }
            if (Distance2(at, casePlace_) <= kPickUp * kPickUp) {
                retrieved_ = true;
                dropped_ = false;
                RemoveCase();
                Play(kCapturedLine);
                if (liberation::AlertLevel() == 0) liberation::SetAlertLevel(1);
                rfa::LogDetail("Courier %s: the data case picked up; lose the alert", Name());
            }
            return;
        }
        if (SquadAlive()) {
            // Beyond 100 m across from the player for 10 s: escaped.
            if (known_ && Across2(at, last_) > kEndDistance * kEndDistance) {
                if (outOfBoundsAt_ < 0) {
                    outOfBoundsAt_ = now + kOutOfBoundsMs;
                    rfa::LogDetail("Courier %s: more than %.0f m away; 10 s to catch up", Name(), kEndDistance);
                }
            } else {
                outOfBoundsAt_ = -1;
            }
            BYTE* leader = leader_ != kNone ? static_cast<BYTE*>(ObjectFromHandle(leader_)) : nullptr;
            if (!atDestination_ && leader && VehicleOfHuman(leader) == kNone) ReachedDestination(true);
            return;
        }
        // Dead or gone: his car blown up (unless at his destination), the case where he was.
        if (BYTE* car = Car(); car && !atDestination_ && !IsDead(car)) BlowUp(car, nullptr, 0, nullptr, 1);
        CreateCase(last_);
    }

    // At his destination (within 15 m of his route's end), or out of his car before it (onFoot: the alert red).
    void ReachedDestination(bool onFoot) {
        atDestination_ = true;
        if (BYTE* car = Car()) {
            SetExtraMass(car, false);
            OverrideSpeed(car, 0.0f);
        }
        if (highlightedCar_) HighlightRemove(car_);
        highlightedCar_ = false;
        if (leader_ != kNone) {
            HighlightAdd(leader_, kHighlightWaypoint, kHighlightDefaultStyle);
            highlightedLeader_ = true;
        }
        stuckAt_ = -1;
        if (onFoot) liberation::SetAlertLevel(3);
        rfa::LogDetail("Courier %s: %s", Name(), onFoot ? "out of his car before his destination: the alert red" : "at his destination");
    }

    // create_courier_case (0x7B1C10): one case, 0.5 m over where he was.
    void CreateCase(const Vector& where) {
        if (caseItem_ != kNone || dropped_ || retrieved_) return;
        BYTE* info = ItemInfoNamed(kCaseItem);
        if (!info) info = ItemInfoNamed((std::string("rfg_") + kCaseItem).c_str());
        if (!info) {
            Lose("the courier_case item isn't built (GuerrillaBuilder.exe build weapons)");
            return;
        }
        if (!atDestination_) liberation::SetAlertLevel(3);
        DWORD flags = 0, word = 0;
        InitFlags(&flags);
        flags = (flags & kItemFlagsKept) | kCaseFlags;
        InitWord(&word);
        const Vector at{where.x, where.y + 0.5f, where.z};
        alignas(16) BYTE props[64] = {};
        MakeProps(props, info, &at.x, kIdentity, &flags, &word, *kCollisionSetting, -1.0f, -1);
        BYTE* object = CreateObject(kWorld, props, kNone);
        FreeProps(props);
        if (!object) {
            Lose("the data case couldn't be made");
            return;
        }
        caseItem_ = HandleOf(object);
        casePlace_ = at;
        if (highlightedCar_) HighlightRemove(car_);
        if (highlightedLeader_) HighlightRemove(leader_);
        highlightedCar_ = highlightedLeader_ = false;
        HighlightAdd(caseItem_, kHighlightWaypoint, kHighlightDefaultStyle);
        highlightedCase_ = true;
        dropped_ = true;
        outOfBoundsAt_ = -1;
        rfa::LogDetail("Courier %s: dead; his data case at (%.0f, %.0f, %.0f)", Name(), at.x, at.y, at.z);
    }

    void RemoveCase() {
        if (caseItem_ == kNone) return;
        if (highlightedCase_) HighlightRemove(caseItem_);
        highlightedCase_ = false;
        if (BYTE* item = static_cast<BYTE*>(ObjectFromHandle(caseItem_))) DestroyObject(kWorld, item, true);
        caseItem_ = kNone;
    }

    void ClearHighlights() {
        if (highlightedCar_) HighlightRemove(car_);
        if (highlightedLeader_) HighlightRemove(leader_);
        if (highlightedCase_) HighlightRemove(caseItem_);
        highlightedCar_ = highlightedLeader_ = highlightedCase_ = false;
    }

    // The escape: a loss (ESCAPED), the Out_Of_Range lines.
    void Escaped() {
        Play(kOutOfRangeLine);
        rfa::LogDetail("Courier %s: escaped (ESCAPED)", Name());
        stampEscaped_ = true;
        KeepStamp(false);
        RecordLoss();
        End();
    }

    void Lose(const char* why) {
        rfa::LogDetail("Courier %s: lost (%s: FAILED)", Name(), why);
        KeepStamp(false);
        RecordLoss();
        End();
    }

    // The row's line for a field name, "" none.
    std::string RowLine(const std::string& field) const {
        if (!end_ || !end_->def) return std::string();
        for (const auto& [name, voice] : end_->def->radio)
            if (_stricmp(name.c_str(), field.c_str()) == 0) return voice;
        return std::string();
    }

    void Play(Line line) {
        if (played_ & (1u << line)) return;
        played_ |= 1u << line;
        const char* gender = male_ ? "_Male" : "_Female";
        const std::string tag = kLineTags[line];
        const std::string voice = RowLine(line == kStartLine ? tag + gender : tag);
        if (voice.empty()) {
            rfa::LogDetail("Courier %s: radio line %s: none in its row", Name(), kLineTags[line]);
            return;
        }
        const int id = line == kStartLine ? GuerrillaVoices_Radio(voice.c_str(), "OFFCAM", kCourierPicture) : GuerrillaVoices_Radio(voice.c_str(), "PCM01", nullptr);
        const std::string reply = line == kStartLine ? std::string() : RowLine(tag + "_Response" + gender);
        const int replyId = !reply.empty() && id ? GuerrillaVoices_RadioAfter(reply.c_str(), "ACTIVE", id, 500) : 0;
        rfa::LogDetail("Courier %s: radio line %s (%s)%s%s", Name(), kLineTags[line], voice.c_str(), reply.empty() ? "" : ", its reply",
                       id ? (reply.empty() || replyId ? "" : ": the reply not queued") : ": not queued (the voices part off or the line unknown)");
    }

    EndPoint* end_ = nullptr;
    attack_squads::Squad squad_{};
    DWORD car_ = kNone, leader_ = kNone, caseItem_ = kNone;
    DWORD lastLeader_ = kNone;    // the last leader seen alive (his body tells killed from taken away)
    bool simulated_ = false;      // no one of his squad in the world (Guerrilla's object_squad::simulated)
    bool killed_ = false;         // his last leader lies dead
    bool highlightedCar_ = false, highlightedLeader_ = false, highlightedCase_ = false;
    bool known_ = false;          // where he is, at least once
    Vector last_{};               // his place (his car's while he's in it)
    Vector casePlace_{};          // data_debug_location once the case is dropped
    float carSpeed_ = 0.0f;
    int lastSeenAt_ = -1;
    int madeBy_ = -1;             // the squad and car made by then, else the offer ends
    int nextLook_ = 0;            // polling_period
    int startDelayAt_ = -1;       // start_delay_timestamp
    int outOfBoundsAt_ = -1;      // out_of_bounds_timestamp (its end)
    int stuckAt_ = -1;            // courier_stuck_timestamp (its end)
    Vector stuckPlace_{};
    bool attributesApplied_ = false;
    bool damageStart_ = false;    // damage_causes_start
    // courier_flags: chased, escaping, allow_catch_up, at_destination, data_dropped, data_retrieved, completed.
    bool chased_ = false, escaping_ = false, catchUp_ = false, atDestination_ = false, dropped_ = false, retrieved_ = false, completed_ = false;
    unsigned played_ = 0;
    bool male_ = false;           // radio_gender_male
    bool endNextFrame_ = false;   // end_activity_next_frame (courier_escape)
    DWORD defendAt_ = kNone;      // courier_exit_and_defend's object
    bool sentToDefend_ = false;
    bool scriptsLoaded_ = false;  // the row's script groups read and running
    // The stamp after a run (kept past its end, not by ResetCourier): the panel at the end, won or lost, whether he
    // escaped (activity_cc_most_recent_courier_escaped), until when.
    Screen stampPanel_{};
    bool stampWon_ = false, stampEscaped_ = false;
    int stampEndsAt_ = -1;
};

CourierActivity* g_courier = nullptr;

using ParseArgumentsFn = void(__cdecl*)(int kinds, int flags);
auto const ParseArguments = reinterpret_cast<ParseArgumentsFn>(0xC7D570);
auto& g_commandRunning = *reinterpret_cast<int*>(0x28FF1C0);
auto const g_commandWord = reinterpret_cast<const char*>(0x28FF0B8);
using ConsolePrintFn = void(__cdecl*)(const char* format, ...);
auto const ConsolePrint = reinterpret_cast<ConsolePrintFn>(0xC7C440);
// rfg_cu_start <row>: a courier from its end point now (je_cu_01, je_cu_02, ...).
void StartCommand() {
    if (!g_commandRunning || !g_courier) return;
    ParseArguments(2, 0);
    const std::string name = g_commandWord;
    for (EndPoint& end : g_ends)
        if (end.def && _stricmp(end.def->name.c_str(), name.c_str()) == 0) {
            // A test word: the activities' cooldown is skipped when nothing else stops the start.
            if (CooldownLeft() > 0.0f && !AnyRunning() && RestrictedGroupAllows(Courier) && liberation::AlertLevel() < 3) {
                rfa::Log("rfg_cu_start: the activities' cooldown (%.0f s more) skipped for %s", CooldownLeft(), end.def->name.c_str());
                ConsolePrint("rfg_cu_start: the activities' cooldown (%.0f s more) skipped\n", CooldownLeft());
                ClearCooldown();
            }
            if (g_courier->StartAt(end, "the console")) {
                ConsolePrint("rfg_cu_start: %s sets off\n", end.def->name.c_str());
                return;
            }
            char why[160];
            if (!end.def->hasRoute) sprintf_s(why, "it has no route (build the world again)");
            else if (AnyRunning()) sprintf_s(why, "an activity is running");
            else if (!RestrictedGroupAllows(Courier)) sprintf_s(why, "a convoy, courier or raid is offered or running");
            else if (CooldownLeft() > 0.0f) sprintf_s(why, "the activities' cooldown, %.0f s more", CooldownLeft());
            else if (liberation::AlertLevel() >= 3) sprintf_s(why, "the alert is red");
            else sprintf_s(why, "see logs\\rfa_mods.log");
            rfa::Log("rfg_cu_start: couldn't start %s: %s", name.c_str(), why);
            ConsolePrint("rfg_cu_start: couldn't start %s: %s\n", name.c_str(), why);
            return;
        }
    rfa::Log("rfg_cu_start: no courier end point sends \"%s\" (je_cu_01, 02, 04, 05, 06, 07, 09, 10)", name.c_str());
    ConsolePrint("rfg_cu_start: no courier end point sends \"%s\"\n", name.c_str());
}

}  // namespace

Activity* MakeCourier() {
    static CourierActivity activity;
    g_courier = &activity;
    return &activity;
}

bool CourierNodeDone(unsigned node) {
    const EndPoint* end = FindEnd(node);
    return end && end->completed;
}

void CourierReloadProgress() { ReadProgress(); }

unsigned CourierSquadHandle() { return g_courier ? g_courier->SquadHandle() : kNone; }
bool CourierScreen(Screen& screen) { return g_courier && g_courier->Fill(screen); }
int CourierRings(GuerrillaCampaignMapRing* rings, int most) { return g_courier ? g_courier->Rings(rings, most) : 0; }
void CourierEscape() {
    if (g_courier) g_courier->Escape();
}
void CourierExitAndDefend(unsigned object) {
    if (g_courier) g_courier->ExitAndDefend(object);
}

}  // namespace campaign::activities
