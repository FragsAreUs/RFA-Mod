// Guerrilla's Marauder night raids (marauder_raid_do_frame RM 0x7B49D0; not an activity), step 11e.
//
// Guerrilla's (V; step11-research-raids-guerrilla.md §10): each frame, with the alert at orange or below and no mission
// (else cancel_current_raid 0x79D630): at night (game_clock_get_time_of_day == 1), once a time-of-day partition,
// fl_rand() <= Marauder_raid_prob (tweak_table.xtbl, 0.5) picks a raid route (find_nearest_raid_route 0x78DC00: a
// streamed object_patrol flagged marauder_raid, its nearest node within 100 m) 70 m or more from the player
// (do_frame_spawn_selected_raid 0x7B4830): a marauder_squad_4 (4 Marauders) in the default Marauder vehicle group with
// PATROL orders on it. At its last node (marauder_raid_report_patrol 0x79D6B0), or at red alert or a mission, it's
// taken away. A howl (AMB_MARAUDER_HOWL) once a night (marauder_raid_set_howl_delay).
//
// Here: the routes from the world build's marauder_raids.txt (each patrol as placed, its navpoints' places), the squad
// made with attack_squads (Armageddon's PATROL 5 on the route), its last node reached within 15 m of the route's last
// navpoint. Ours (I): night is 20:00 to 5:59 on the game clock and a partition two hours of it (Guerrilla's
// time-of-day functions weren't read); the howl isn't played (AMB_MARAUDER_HOWL isn't among our sounds).
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "attack_squads.h"
#include "handle_kinds.h"
#include "liberation.h"
#include "tables.h"
#include <math.h>
#include <stdlib.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace campaign::marauder_raids {
namespace {

constexpr unsigned kNone = 0xFFFFFFFF;
constexpr float kRouteReach = 100.0f, kLeast = 70.0f, kLastNode = 15.0f;
constexpr int kPatrolOrders = 5;
const char* const kSquad = "marauder_squad_4";
const char* const kGroup = "Default Marauder";
float g_probability = 0.5f;  // Marauder_raid_prob

struct Route {
    unsigned patrol = kNone;
    std::vector<Vector> nodes;
};
std::vector<Route> g_routes;
attack_squads::Squad g_squad{};
const Route* g_route = nullptr;
int g_partition = -1;  // the night partition last rolled (-1 none)
int g_nextLook = 0;

int GameHour() { return *reinterpret_cast<const BYTE*>(0x12F76D4); }
bool Night(int hour) { return hour >= 20 || hour < 6; }
// The night's two-hour partitions: 20-21 is 0, ..., 4-5 is 4.
int Partition(int hour) { return ((hour + 4) % 24) / 2; }

float Distance2(const Vector& a, const Vector& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

void Cancel(const char* why) {
    if (g_squad.squad == kNone) return;
    attack_squads::LetGo(g_squad);
    g_squad = attack_squads::Squad{};
    g_route = nullptr;
    rfa::LogDetail("Marauder raids: the raid ends (%s)", why);
}

}  // namespace

void Init() {
    std::vector<tables::Element> rows;
    if (tables::Load("tweak_table", rows))
        for (const tables::Element& row : rows)
            if (_stricmp(row.Text("Name").c_str(), "Marauder_raid_prob") == 0) g_probability = row.Number("Value", g_probability);
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\marauder_raids.txt");
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string word;
        if (!(in >> word) || word[0] == ';') continue;
        if (word == "route") {
            std::string handle;
            if (!(in >> handle)) continue;
            Route r;
            r.patrol = static_cast<unsigned>(strtoul(handle.c_str(), nullptr, 16));
            g_routes.push_back(r);
        } else if (word == "node" && !g_routes.empty()) {
            Vector at{};
            if (in >> at.x >> at.y >> at.z) g_routes.back().nodes.push_back(at);
        }
    }
    rfa::LogDetail("Marauder raids: %u routes (marauder_raids.txt), chance %.2f a night partition", static_cast<unsigned>(g_routes.size()), g_probability);
}

void LevelInit() {
    g_squad = attack_squads::Squad{};  // went with the old level
    g_route = nullptr;
    g_partition = -1;
}

void Frame() {
    if (g_routes.empty()) return;
    const int now = GameTime();
    if (now < g_nextLook) return;
    g_nextLook = now + 1000;
    void* player = Player();
    if (!player) return;
    // marauder_raid_do_frame: the alert at orange or below (and no mission: none yet), else the raid ends.
    if (liberation::AlertLevel() > handles::AlertOrange) {
        Cancel("the alert is red");
        return;
    }
    const Vector at = PositionOf(player);
    if (g_squad.squad != kNone) {
        // marauder_raid_report_patrol: at its last node, taken away.
        const std::vector<BYTE*> members = attack_squads::Members(g_squad.squad);
        if (!members.empty()) g_squad.hadMembers = true;
        if (const char* gone = attack_squads::Gone(g_squad, members, now)) {
            Cancel(gone);
            return;
        }
        if (g_route && !g_route->nodes.empty() && !members.empty()) {
            const DWORD car = attack_squads::VehicleOf(g_squad, members);
            const void* lead = car != kNone ? ObjectFromHandle(car) : members[0];
            if (lead && Distance2(PositionOf(lead), g_route->nodes.back()) < kLastNode * kLastNode) Cancel("at its route's last node");
        }
        return;
    }
    const int hour = GameHour();
    if (!Night(hour)) {
        g_partition = -1;
        return;
    }
    const int partition = Partition(hour);
    if (partition == g_partition) return;
    g_partition = partition;  // once a partition, whether it comes or not
    if (static_cast<float>(rand()) / RAND_MAX > g_probability) {
        rfa::LogDetail("Marauder raids: no raid this night partition (the chance said no)");
        return;
    }
    // find_nearest_raid_route: the route whose nearest node is nearest the player, within 100 m and 70 m or more off.
    const Route* pick = nullptr;
    float best = 1e30f;
    for (const Route& r : g_routes) {
        if (!ObjectFromHandle(r.patrol)) continue;  // not streamed
        float nearest = 1e30f;
        for (const Vector& n : r.nodes) nearest = (std::min)(nearest, Distance2(n, at));
        if (nearest > kRouteReach * kRouteReach || nearest < kLeast * kLeast || nearest >= best) continue;
        best = nearest;
        pick = &r;
    }
    if (!pick) {
        rfa::LogDetail("Marauder raids: no route 70-100 m from the player this night partition");
        return;
    }
    attack_squads::Order order;
    order.squad = kSquad;
    order.group = kGroup;
    order.place = pick->nodes.empty() ? PositionOf(ObjectFromHandle(pick->patrol)) : pick->nodes.front();
    order.target = pick->patrol;
    order.orders = kPatrolOrders;
    order.ownTeam = true;
    order.forceSpawn = true;
    order.who = "a Marauder raid";
    std::string why;
    if (attack_squads::Make(order, g_squad, why) == attack_squads::Made::Made) {
        g_route = pick;
        rfa::LogDetail("Marauder raids: %s on route %08X, %.0f m from the player (the howl isn't played: AMB_MARAUDER_HOWL isn't among our sounds)",
                       g_squad.what.c_str(), pick->patrol, sqrtf(best));
    } else {
        rfa::LogDetail("Marauder raids: no raid made (%s)", why.empty() ? "the game made none" : why.c_str());
    }
}

}  // namespace campaign::marauder_raids
