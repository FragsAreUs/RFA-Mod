// Guerrilla's cover nodes in our worlds (the cover part, N2 of the cover plan, 2026-11-28). [RM, A]
//
// Guerrilla's 23,237 Cover_Node objects (game-notes "Cover: research for the port"; cover-research-npc.md §1, §3, §4)
// are read from mods\guerrilla_world\cover_nodes.txt, which the world build writes (GuerrillaCover.cs): each node's
// handle, its building as placed, its place (already moved 0.17 m along its forward, as cover_node::serialize RM
// 0xAA6000), its heading (the node's matrix is make_ry(−heading): forward (sin h, 0, cos h) points through the cover
// towards the threat's side), its arcs and flags. Armageddon has no cover_node class, so they stay in the part's memory,
// in a grid of 16 m squares, with Guerrilla's run-time state:
// - enabled / disabled (RM 0x5DBA80, 0xA16D20, 0xA16DB0): a timer, or for good; a longer disable replaces a shorter one;
// - one holder (human_combat_cover_reserve_node RM 0xA9D190), and is_occupied (RM 0xA62540): someone else holds it or
//   stands within 1 m of it (or nearer it than the asker, when the asker is within 1 m);
// - deaths (increment_death_count RM 0xA16DD0): a holder dying there counts; 3 within 5 minutes switch it off for good,
//   else for 15 s; hits taken while stepped in (RM 0xA16E90): the 5th switches it off for 10 s;
// - destruction: a node whose building is destroyed is off for good (disable_all_cover_nodes_in_a_building RM
//   0xA3A8F0), and so is one inside a destroyed piece's box (cover_dyn_process_destruction_event RM 0xA62640: the box
//   grown by 0.75 m across, 0.25 m up and 0.75 m down; the node's place or 0.25 m along its forward inside it), which the
//   part hears from Armageddon's hole code (guerrilla_cover.cpp);
// - where it joins the people's walking mesh (locate_node RM 0xA3A4F0): the cell under it, or, on a building's floor
//   without cells (on_mover), its building's nearest path or stairs navpoint within 1.2 m in height and 4 m across
//   (find_closest_navpoint_to_cover_node RM 0x629560), worked out again when the loaded meshes change.
// check_cover_type (RM 0xA8FB10, object form 0xAB3D60), the stance and firing picks (RM 0x5E3870, 0x5E3770, 0x5E3600)
// and the firing point (RM 0xA16820) follow Guerrilla's numbers.
#define RFA_MOD_NAME "guerrilla_cover"
#include "nodes.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace cover {
namespace {

std::vector<Node> g_nodes;
std::unordered_map<long long, std::vector<int>> g_grid;  // 16 m squares → node indices
std::unordered_map<DWORD, int> g_reserved;               // a human's handle → its node
bool g_read = false;
int g_lastTime = INT_MIN;
std::string g_world;

constexpr float kGridSize = 16.0f;
constexpr int kDeathWindow = 300000, kDeathOff = 15000, kHitsOff = 10000;
constexpr int kMostDeaths = 3, kMostHits = 5;

long long GridKey(int gx, int gz) { return (static_cast<long long>(gx) << 32) ^ static_cast<unsigned>(gz); }
long long GridKeyAt(V3 p) { return GridKey(static_cast<int>(std::floor(p.x / kGridSize)), static_cast<int>(std::floor(p.z / kGridSize))); }

// The arcs' cosines (Guerrilla's table: cos for degrees up to 90, −cos(180 − d) above).
float CosDegrees(int degrees) { return std::cos(static_cast<float>(degrees) * 3.14159265f / 180.0f); }

void ReadNodes() {
    g_read = true;
    std::ifstream file(rfa::RootDir() + L"\\mods\\guerrilla_world\\cover_nodes.txt");
    if (!file) {
        rfa::Log("Cover: no mods\\guerrilla_world\\cover_nodes.txt (the world built before it had cover: build the world again); people take no cover");
        return;
    }
    int bad = 0;
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string kind, handle, parent;
        Node n;
        float heading = 0;
        int dl = 90, dr = 90, ol = 90, orr = 90, flags = 0;
        if (!(in >> kind >> handle >> parent >> n.at.x >> n.at.y >> n.at.z >> heading >> dl >> dr >> ol >> orr >> flags) || kind != "node") {
            ++bad;
            continue;
        }
        n.handle = std::stoul(handle, nullptr, 16);
        n.parent = parent == "-" ? kNone : std::stoul(parent, nullptr, 16);
        const float s = std::sin(heading), c = std::cos(heading);
        n.axes.f = {s, 0, c};
        n.axes.r = {c, 0, -s};
        n.axes.u = {0, 1, 0};
        n.defLeft = static_cast<BYTE>(std::clamp(dl, 0, 180));
        n.defRight = static_cast<BYTE>(std::clamp(dr, 0, 180));
        n.offLeft = static_cast<BYTE>(std::clamp(ol, 0, 180));
        n.offRight = static_cast<BYTE>(std::clamp(orr, 0, 180));
        n.flags = static_cast<BYTE>(flags);
        g_grid[GridKeyAt(n.at)].push_back(static_cast<int>(g_nodes.size()));
        g_nodes.push_back(n);
    }
    rfa::LogInfo("Cover: %u of Guerrilla's cover nodes read%s", static_cast<unsigned>(g_nodes.size()), bad ? " (some lines unreadable)" : "");
    if (bad) rfa::Log("Cover: %d lines of cover_nodes.txt unreadable", bad);
}

// Each level starts with every node on and free (Guerrilla's nodes are made afresh with their zones).
void ResetState() {
    for (Node& n : g_nodes) {
        if (n.dynamic) { n.used = false; continue; }
        n.permanent = false;
        n.disabledUntil = 0;
        n.reason = Disabled::None;
        n.deaths = n.hits = 0;
        n.deathWindowEnd = 0;
        n.reservedBy = kNone;
        n.meshEpoch = 0;
        n.cell = nullptr;
        n.navpoint = nullptr;
    }
    g_reserved.clear();
}

constexpr DWORD kMoverFlagsBuilding = 0x150, kGameDestroyed = 1u << 4;  // a building's flags, bit 4 game_destroyed (alert_sources.cpp)
constexpr int kMoverType = 2, kPersonType = 0;

bool __cdecl SolidFilter(BYTE* object, void* data) {
    if (!object) return true;  // the ground
    if (static_cast<signed char>(object[kObjectType]) == kPersonType) return false;
    return HandleOf(object) != *static_cast<DWORD*>(data);
}

}  // namespace

bool CastRay(V3 from, V3 to, float radius, DWORD skip, RayHit* hit) {
    Ray ray;
    reinterpret_cast<void(__fastcall*)(Ray*, void*)>(0x424AD0)(&ray, nullptr);
    ray.from[0] = from.x, ray.from[1] = from.y, ray.from[2] = from.z;
    ray.to[0] = to.x, ray.to[1] = to.y, ray.to[2] = to.z;
    ray.radius = radius;
    ray.filterData = &skip;
    ray.filter = reinterpret_cast<void*>(&SolidFilter);
    ray.collector = 0;  // the nearest
    ray.flags = 0;
    RayHits hits;
    reinterpret_cast<void(__fastcall*)(RayHits*, void*)>(0x424B40)(&hits, nullptr);
    const bool any = reinterpret_cast<bool(__cdecl*)(const Ray*, RayHits*)>(0x79A4A0)(&ray, &hits) && hits.count >= 1 && hits.hits;
    if (any && hit) *hit = hits.hits[0];
    reinterpret_cast<void(__fastcall*)(RayHits*, void*)>(0x424CD0)(&hits, nullptr);
    return any;
}

std::vector<Node>& Nodes() { return g_nodes; }
Node* NodeAt(int index) { return index >= 0 && index < static_cast<int>(g_nodes.size()) && g_nodes[index].used ? &g_nodes[index] : nullptr; }

void StartNodes() {
    if (!g_read) ReadNodes();
}

unsigned MeshEpoch() {
    static int computedAt = INT_MIN;
    static unsigned epoch = 1;
    const int now = GameTime();
    if (now == computedAt) return epoch;
    computedAt = now;
    unsigned sum = 2166136261u;
    const int zones = NavZoneCount();
    for (int z = 0; z < zones; ++z) {
        const BYTE* zone = NavZoneAt(z);
        const BYTE* layer = zone ? *reinterpret_cast<BYTE* const*>(zone + kZonePeopleLayer) : nullptr;
        sum = (sum ^ reinterpret_cast<DWORD>(layer)) * 16777619u;
        if (layer) sum = (sum ^ *reinterpret_cast<const DWORD*>(layer + kLayerCells)) * 16777619u;
    }
    epoch = sum ? sum : 1;
    return epoch;
}

int NodesNear(V3 place, float radius, int* out, int most) {
    int count = 0;
    const int x0 = static_cast<int>(std::floor((place.x - radius) / kGridSize)), x1 = static_cast<int>(std::floor((place.x + radius) / kGridSize));
    const int z0 = static_cast<int>(std::floor((place.z - radius) / kGridSize)), z1 = static_cast<int>(std::floor((place.z + radius) / kGridSize));
    const float r2 = radius * radius;
    for (int gx = x0; gx <= x1; ++gx)
        for (int gz = z0; gz <= z1; ++gz) {
            auto it = g_grid.find(GridKey(gx, gz));
            if (it == g_grid.end()) continue;
            for (int i : it->second) {
                if (!g_nodes[i].used || DistanceSq(g_nodes[i].at, place) > r2) continue;
                if (count >= most) return count;
                out[count++] = i;
            }
        }
    return count;
}

bool Enabled(const Node& node) { return node.used && !node.permanent && GameTime() - node.disabledUntil >= 0; }

void Disable(Node& node, Disabled reason, int ms) {
    if (reason == Disabled::None || node.permanent) return;
    if (ms < 0) {
        node.permanent = true;
        node.reason = reason;
        return;
    }
    const int until = GameTime() + ms;
    if (Enabled(node) || until - node.disabledUntil > 0) {
        node.disabledUntil = until;
        node.reason = reason;
    }
}

bool Streamed(Node& node) {
    if (node.parent == kNone) return true;  // its ground (Locate finds its cell only while the zone's mesh is in)
    BYTE* parent = ObjectByHandle(node.parent);
    if (!parent) return false;
    if (static_cast<signed char>(parent[kObjectType]) == kMoverType && (*reinterpret_cast<const DWORD*>(parent + kMoverFlagsBuilding) & kGameDestroyed)) {
        Disable(node, Disabled::Destruction, -1);  // disable_all_cover_nodes_in_a_building
        return false;
    }
    return true;
}

namespace {
// The loaded navpoints, by 16 m square and by their cell, made again when the loaded meshes change.
unsigned g_navEpoch = 0;
std::unordered_map<long long, std::vector<BYTE*>> g_navGrid;
std::unordered_map<const BYTE*, std::vector<BYTE*>> g_navByCell;
std::vector<BYTE*> g_navFound;
void IndexNavpoints() {
    const unsigned epoch = MeshEpoch();
    if (epoch == g_navEpoch) return;
    g_navEpoch = epoch;
    g_navGrid.clear();
    g_navByCell.clear();
    const int count = NavpointCount();
    for (int i = 0; i < count; ++i) {
        BYTE* np = NavpointAt(i);
        if (!np) continue;
        g_navGrid[GridKeyAt(PositionOf(np))].push_back(np);
        if (const BYTE* cell = *reinterpret_cast<BYTE* const*>(np + kNavpointCell)) g_navByCell[cell].push_back(np);
    }
}
}  // namespace

const std::vector<BYTE*>& NavpointsNear(V3 place, float radius) {
    IndexNavpoints();
    g_navFound.clear();
    const int x0 = static_cast<int>(std::floor((place.x - radius) / kGridSize)), x1 = static_cast<int>(std::floor((place.x + radius) / kGridSize));
    const int z0 = static_cast<int>(std::floor((place.z - radius) / kGridSize)), z1 = static_cast<int>(std::floor((place.z + radius) / kGridSize));
    for (int gx = x0; gx <= x1; ++gx)
        for (int gz = z0; gz <= z1; ++gz)
            if (auto it = g_navGrid.find(GridKey(gx, gz)); it != g_navGrid.end())
                for (BYTE* np : it->second)
                    if (DistanceSq(PositionOf(np), place) <= radius * radius) g_navFound.push_back(np);
    return g_navFound;
}

const std::vector<BYTE*>* NavpointsOnCell(const BYTE* cell) {
    IndexNavpoints();
    auto it = g_navByCell.find(cell);
    return it == g_navByCell.end() ? nullptr : &it->second;
}

bool Locate(Node& node) {
    const unsigned epoch = MeshEpoch();
    if (node.meshEpoch == epoch) return node.cell || node.navpoint;
    node.meshEpoch = epoch;
    node.cell = PeopleCellAt(node.at);
    node.navpoint = nullptr;
    if (node.cell || node.parent == kNone) return node.cell != nullptr;
    // on_mover: its building's nearest path (10) or stairs (14) navpoint, within 1.2 m in height, 4 m across.
    float best = 16.0f;
    for (BYTE* np : NavpointsNear(node.at, 4.0f)) {
        const int type = static_cast<signed char>(np[kNavpointType]);
        if (type != 10 && type != 14) continue;
        const V3 at = PositionOf(np);
        if (std::fabs(at.y - node.at.y) > 1.2f) continue;
        const float d = DistanceSq(Flat(at), Flat(node.at));
        if (d < best) {
            best = d;
            node.navpoint = np;
        }
    }
    return node.navpoint != nullptr;
}

void Reserve(BYTE* human, int index) {
    Abandon(human);
    Node* node = NodeAt(index);
    if (!human || !node) return;
    node->reservedBy = HandleOf(human);
    g_reserved[node->reservedBy] = index;
}

void Abandon(BYTE* human) {
    if (!human) return;
    auto it = g_reserved.find(HandleOf(human));
    if (it == g_reserved.end()) return;
    if (Node* node = NodeAt(it->second); node && node->reservedBy == it->first) node->reservedBy = kNone;
    g_reserved.erase(it);
}

int ReservedNode(DWORD human) {
    auto it = g_reserved.find(human);
    return it == g_reserved.end() ? -1 : it->second;
}

bool Occupied(const Node& node, BYTE* asker) {
    const DWORD me = HandleOf(asker);
    if (node.reservedBy != kNone && node.reservedBy != me) {
        BYTE* holder = ObjectByHandle(node.reservedBy);
        if (holder && !GoneOrDead(holder)) return true;
    }
    float radius2 = 1.0f;
    if (asker) radius2 = std::min(radius2, DistanceSq(PositionOf(asker), node.at));
    auto standsNear = [&](BYTE* h) { return h && h != asker && !GoneOrDead(h) && DistanceSq(PositionOf(h), node.at) < radius2; };
    if (standsNear(LocalPlayer())) return true;
    const int npcs = NpcCount();
    for (int i = 0; i < npcs; ++i)
        if (standsNear(NpcAt(i))) return true;
    return false;
}

bool ShieldsFrom(const Node& node, V3 threatAt) {
    const V3 d = FlatNormal(threatAt - node.at);
    const float f = Dot(d, node.axes.f), r = Dot(d, node.axes.r);
    return f >= CosDegrees(r >= 0 ? node.defRight : node.defLeft);
}

V3 FiringPoint(const Node& node, Stance stance, Firing firing) {
    if (firing == kPopUp) return node.at + V3{0, 1.32f, 0};
    const float up = Crouching(stance) ? 0.9f : 1.2f;
    return node.at + V3{0, up, 0} + node.axes.r * (RightSide(stance) ? 0.7f : -0.7f);
}

void WeaponRanges(BYTE* human, float* least, float* most) {
    *least = 10.0f;
    *most = 50.0f;
    if (const BYTE* info = FireInfoOf(human ? WeaponInHand(human) : nullptr)) {
        const float farthest = *reinterpret_cast<const float*>(info + kFireMostRange), closest = *reinterpret_cast<const float*>(info + kFireLeastRange);
        if (farthest > 1.0f && farthest < 2000.0f) *most = farthest;
        if (closest >= 0.0f && closest < *most) *least = closest;
    }
}

V3 ShootingPointOf(BYTE* human, V3 toward) {
    const int held = ReservedNode(HandleOf(human));
    if (const Node* node = NodeAt(held)) {
        if (DefenseOnly(*node)) return node->at + V3{0, 1.6f, 0};
        const Stance s = PickStance(*node, toward);
        return FiringPoint(*node, s, PickFiring(s, *node, toward));
    }
    return PositionOf(human) + V3{0, 1.6f, 0};
}

CoverType CheckCoverType(int index, BYTE* asker, V3 threatAt, bool checkOccupied, bool checkLineOfFire, bool checkRange, BYTE* threat) {
    Node* node = NodeAt(index);
    if (!node || !Enabled(*node)) return CoverType::None;
    if (checkOccupied && Occupied(*node, asker)) return CoverType::None;
    float flatDistance = 0;
    const V3 d = FlatNormal(threatAt - node->at, &flatDistance);
    const float f = Dot(d, node->axes.f), r = Dot(d, node->axes.r);
    if (f < CosDegrees(r >= 0 ? node->defRight : node->defLeft)) return CoverType::None;  // the defensive arc
    if (DefenseOnly(*node)) return CoverType::DefensiveOnly;
    // A threat just above or below: 2 m apart across at least (RM 0xA8FCBB).
    if (threat && std::fabs(node->at.y - PositionOf(threat).y) > 1.0f && flatDistance < 2.0f) return CoverType::DefensiveOnly;
    float range = 75.0f;
    if (checkRange) {
        if (!asker || !WeaponInHand(asker)) return CoverType::DefensiveOnly;
        float least = 0;
        WeaponRanges(asker, &least, &range);
    }
    if (flatDistance > range) return CoverType::DefensiveOnly;
    if (f < CosDegrees(r >= 0 ? node->offRight : node->offLeft)) return CoverType::DefensiveOnly;  // the offensive arc
    if (checkLineOfFire) {
        const Stance s = PickStance(*node, threatAt);
        const V3 from = FiringPoint(*node, s, PickFiring(s, *node, threatAt));
        RayHit hit{};
        if (CastRay(from, threatAt, 0.0f, node->parent, &hit) && DistanceSq({hit.at[0], hit.at[1], hit.at[2]}, threatAt) > 0.25f)
            return CoverType::DefensiveOnly;
    }
    return CoverType::Offensive;
}

CoverType CheckCoverTypeAgainst(int index, BYTE* asker, BYTE* threat, bool checkOccupied, bool checkLineOfFire, bool checkRange) {
    const Node* node = NodeAt(index);
    if (!node || !threat) return CoverType::None;
    return CheckCoverType(index, asker, ShootingPointOf(threat, node->at), checkOccupied, checkLineOfFire, checkRange, threat);
}

Stance PickStance(const Node& node, V3 threatAt) {
    const bool right = Dot(Normal(threatAt - node.at), node.axes.r) > 0;
    const bool crouch = (node.flags & kCrouch) != 0;
    auto stance = [&](bool r) { return crouch ? (r ? kCrouchRight : kCrouchLeft) : (r ? kStandRight : kStandLeft); };
    if (DefenseOnly(node)) return stance(right);
    if ((node.flags & kFireRight) && (!(node.flags & kFireLeft) || right)) return stance(true);
    if (node.flags & kFireLeft) return stance(false);
    if ((node.flags & kFirePopup) && crouch) return right ? kCrouchRight : kCrouchLeft;
    return kNoStance;
}

Firing PickFiring(Stance stance, const Node& node, V3 threatAt) {
    if (stance == kNoStance || DefenseOnly(node)) return kNoFiring;
    if (!Crouching(stance)) return (node.flags & (kFireLeft | kFireRight)) ? kLeanOut : kNoFiring;
    const bool popup = (node.flags & kFirePopup) != 0, side = (node.flags & (kFireLeft | kFireRight)) != 0;
    if (popup && !side) return kPopUp;
    if (!popup) return side ? kLeanOut : kNoFiring;
    const float r = Dot(FlatNormal(threatAt - node.at), node.axes.r);
    if (stance == kCrouchLeft) return r < -0.342f ? kLeanOut : kPopUp;  // CHOOSE_STANCE_CENTER_LEFT_CUTOFF cos 110°
    return r > 0.342f ? kLeanOut : kPopUp;                              // ..._RIGHT_CUTOFF cos 70°
}

Stance NewStance(const Node& node, Stance now, Firing firingNow, V3 threatAt) {
    if (!(node.flags & kFireLeft) || !(node.flags & kFireRight) || now == kNoStance) return now;
    const float r = Dot(FlatNormal(threatAt - node.at), node.axes.r);
    const bool popping = firingNow == kPopUp;
    if (!RightSide(now) && r > (popping ? 0.5f : 0.174f)) return Crouching(now) ? kCrouchRight : kStandRight;
    if (RightSide(now) && r < (popping ? -0.5f : -0.174f)) return Crouching(now) ? kCrouchLeft : kStandLeft;
    return now;
}

void CountDeath(Node& node) {
    const int now = GameTime();
    node.deaths = now - node.deathWindowEnd >= 0 ? 1 : static_cast<BYTE>(node.deaths + 1);
    node.deathWindowEnd = now + kDeathWindow;
    Disable(node, Disabled::Deaths, node.deaths >= kMostDeaths ? -1 : kDeathOff);
}

bool CountHit(Node& node) {
    if (node.hits < kMostHits) ++node.hits;
    if (node.hits < kMostHits) return false;
    node.hits = 0;
    Disable(node, Disabled::Hits, kHitsOff);
    return true;
}

void DestructionAt(V3 boxMin, V3 boxMax, const M3& axes, V3 at) {
    const V3 lo = boxMin - V3{0.75f, 0.75f, 0.75f}, hi = boxMax + V3{0.75f, 0.25f, 0.75f};
    auto inside = [&](V3 p) {
        const V3 d = p - at;
        const V3 local{Dot(d, axes.r), Dot(d, axes.u), Dot(d, axes.f)};
        return local.x >= lo.x && local.x <= hi.x && local.y >= lo.y && local.y <= hi.y && local.z >= lo.z && local.z <= hi.z;
    };
    // Up to 64 nodes in the box's reach (Guerrilla's collect), each tested at its place and 0.25 m along its forward.
    const float reach = Length(hi - lo) * 0.5f + Length(lo + (hi - lo) * 0.5f);
    int found[64];
    const int count = NodesNear(at, reach, found, 64);
    int off = 0;
    for (int k = 0; k < count; ++k) {
        Node& n = g_nodes[found[k]];
        if (!Enabled(n)) continue;
        if (inside(n.at) || inside(n.at + n.axes.f * 0.25f)) {
            Disable(n, Disabled::Destruction, -1);
            ++off;
        }
    }
    if (off) rfa::LogDetail("Cover: %d nodes off for good, in a destroyed piece at (%.1f, %.1f, %.1f)", off, at.x, at.y, at.z);
}

void NodesFrame() {
    const int now = GameTime();
    const std::string world = WorldName();
    if (now < g_lastTime || world != g_world) ResetState();  // a new level, or a load
    g_lastTime = now;
    g_world = world;
    // Holders gone or dead: a death counts for the node (human_switch_to_dead_state), and the node is free again.
    for (auto it = g_reserved.begin(); it != g_reserved.end();) {
        BYTE* holder = ObjectByHandle(it->first);
        if (holder && !GoneOrDead(holder)) {
            ++it;
            continue;
        }
        if (Node* node = NodeAt(it->second)) {
            if (holder) CountDeath(*node);
            if (node->reservedBy == it->first) node->reservedBy = kNone;
        }
        it = g_reserved.erase(it);
    }
}

void DescribeNodes(char* text, size_t size) {
    int used = 0, off = 0, permanent = 0, held = 0, nearby = 0;
    const BYTE* player = LocalPlayer();
    const V3 at = player ? PositionOf(player) : V3{};
    for (const Node& n : g_nodes) {
        if (!n.used) continue;
        ++used;
        if (n.permanent) ++permanent;
        else if (!Enabled(n)) ++off;
        if (n.reservedBy != kNone) ++held;
        if (player && DistanceSq(n.at, at) < 50.0f * 50.0f) ++nearby;
    }
    snprintf(text, size, "Cover: %d nodes, %d held, %d off for now, %d off for good, %d within 50 m of the player", used, held, off, permanent, nearby);
}

}  // namespace cover
