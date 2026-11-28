// Guerrilla's cover search (the cover part, N2 of the cover plan, 2026-11-28). [RM, A]
//
// cover_selection_do_search (RM 0x6BC8A0 → cover_search_object::do_search 0x6BC740; cover-research-npc.md §2), on
// Armageddon's people's walking mesh (the people part's layout: a cell's three neighbours at +0/+4/+8, its vertex
// numbers at +0x14, its flags at +0x1F; navpoints' cells and links):
// - at most 3 searches a frame (Ai_cover_search_limiter, ai_fixed_rate_limiter<3>); a 4th finds nothing this frame;
// - the threat's place (the target's, or the mean of up to 5 points), its distance; the asker's weapon's ranges (no gun:
//   10 and 50 m); avoid_dist the threat's own least range (a human with a gun), else 5 m; the search's reach the use's
//   distance × 1.0-1.5 (the threat 10-40 m away; Guerrilla's constructors read that distance before working it out, a
//   slip: here it is worked out first, as meant), the nodes collected within 0.6 × that;
// - nothing in range at all → no search;
// - candidates (get_candidate_cover_nodes RM 0x65A6F0): up to 150 nodes collected, 100 kept: enabled, streamed, not
//   the one ignored, facing the threat (forward · (threat − node) ≥ 0), within the reach, neither backing away out of
//   range nor walking into the threat (NODE_IN_TARGET_DIRECTION_DOT cos 80°), joined to the mesh (a cell, or on a
//   building's floor its navpoint), closer to the threat than the asker when asked;
// - a cheapest-first walk (do_astar_search RM 0x6B6470: 350 search nodes at most) from the asker's cell over cells
//   (entered at the middle of the edge they share), navpoints (their links, their cells) and the candidates on them;
//   a step costs its length, up to 5× near the threat (get_travel_cost RM 0x5E6A50: range_penalty 5 ^ ((1 − d /
//   avoid_dist) × the step's dot towards the threat)); nothing past the reach; the first cover node taken off the
//   queue is the answer;
// - a candidate reached is evaluated once (do_secondary_cover_evaluation RM 0x69B430): inside its defend orders' reach
//   (7 m of a human, 10 m of an object), free (is_occupied), nothing standing in it (an object_mover in 0.6 m by 1.8 m,
//   1.325 m for a crouch node without popup: cover_selection_node_is_obstructed_by_geometry RM 0x679390), and good
//   against the threat (check_cover_type with its line of fire and the weapon's range); a defense-only one only when
//   allowed, and then 5 m dearer for an armed asker.
// Not here: Guerrilla's string pulling between cells (get_navmesh_shortcut RM 0x6296C0: only makes a way shorter), and
// its smaller ranges inside a building (min range × 0.36, avoid_dist × 0.75).
#define RFA_MOD_NAME "guerrilla_cover"
#include "search.h"
#include <algorithm>
#include <climits>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace cover {
namespace {

constexpr int kMostSearchesPerFrame = 3, kMostCollected = 150, kMostCandidates = 100, kMostSearchNodes = 350;
constexpr float kRangePenalty = 5.0f, kDefenseOnlyCost = 5.0f, kTargetDirectionDot = 0.174f;

int g_frameTime = INT_MIN, g_searchesThisFrame = 0;

enum class Kind : BYTE { Cell, Navpoint, Cover };
struct SearchNode {
    Kind kind;
    const BYTE* object;  // the cell or navpoint
    int cover;           // the node's index (Kind::Cover)
    V3 at;
    float travel, total;
};
struct Candidate {
    int node;
    const BYTE* cell;
    const BYTE* navpoint;
    bool evaluated = false, failed = false;
    float firingCost = 0;
};
struct Order {
    bool operator()(const std::pair<float, int>& a, const std::pair<float, int>& b) const { return a.first > b.first; }
};

// The loaded people's layer holding a cell (for its vertices), or null.
const BYTE* LayerOf(const BYTE* cell) {
    const int zones = NavZoneCount();
    for (int z = 0; z < zones; ++z) {
        const BYTE* zone = NavZoneAt(z);
        const BYTE* layer = zone ? *reinterpret_cast<BYTE* const*>(zone + kZonePeopleLayer) : nullptr;
        if (!layer) continue;
        const BYTE* cells = *reinterpret_cast<BYTE* const*>(layer + kLayerCells);
        const int count = *reinterpret_cast<const WORD*>(layer + kLayerCellCount);
        if (cells && cell >= cells && cell < cells + count * kNavCellSize && (cell - cells) % kNavCellSize == 0) return layer;
    }
    return nullptr;
}

bool Vertices(const BYTE* cell, V3 (&out)[3]) {
    const BYTE* layer = LayerOf(cell);
    if (!layer) return false;
    const float* vertices = *reinterpret_cast<const float* const*>(layer + kLayerVertices);
    for (int k = 0; k < 3; ++k) {
        const float* v = vertices + 3 * *reinterpret_cast<const WORD*>(cell + kCellVertices + 2 * k);
        out[k] = {v[0], v[1], v[2]};
    }
    return true;
}

// Where a walk from one cell enters the next: the middle of the edge they share (or the next cell's middle).
V3 EntryPoint(const BYTE* from, const BYTE* to) {
    V3 a[3], b[3];
    const bool haveA = Vertices(from, a), haveB = Vertices(to, b);
    if (!haveB) return haveA ? (a[0] + a[1] + a[2]) * (1.0f / 3) : V3{};
    if (haveA) {
        V3 shared[2];
        int count = 0;
        for (const V3& va : a)
            for (const V3& vb : b)
                if (count < 2 && DistanceSq(va, vb) < 0.0004f) shared[count++] = va;
        if (count == 2) return (shared[0] + shared[1]) * 0.5f;
    }
    return (b[0] + b[1] + b[2]) * (1.0f / 3);
}

V3 Middle(const BYTE* cell) {
    V3 v[3];
    return Vertices(cell, v) ? (v[0] + v[1] + v[2]) * (1.0f / 3) : V3{};
}

bool IsCell(const BYTE* p) { return p && p != reinterpret_cast<const BYTE*>(-1); }

struct Search {
    const SearchParameters& p;
    V3 threat, threatDirection;
    float threatDistance = 0, leastFireSq = 100, mostFireSq = 2500, avoidDistance = 5, reach = 0;
    std::vector<Candidate> candidates;
    std::vector<SearchNode> nodes;
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, Order> open;
    std::unordered_map<const void*, float> best;  // cells and navpoints: their cheapest so far
    std::unordered_set<const void*> closed;
    std::unordered_map<int, int> candidateOf;     // a node's index → its candidate

    explicit Search(const SearchParameters& parameters) : p(parameters) {}

    // get_travel_cost (RM 0x5E6A50).
    float TravelCost(V3 from, V3 to) const {
        const float distance = Length(to - from);
        if (distance < 0.001f) return 0;
        const V3 step = (to - from) * (1.0f / distance);
        const float toward = Dot(step, Normal(threat - from));
        if (toward < 0) return distance;
        // The step's closest point to the threat.
        float t = Dot(threat - from, step);
        t = std::clamp(t, 0.0f, distance);
        const float d = Length(from + step * t - threat);
        if (d >= avoidDistance) return distance;
        return distance * std::pow(kRangePenalty, (1.0f - d / avoidDistance) * toward);
    }

    void Push(Kind kind, const BYTE* object, int cover, V3 at, float travel, float extra) {
        if (static_cast<int>(nodes.size()) >= kMostSearchNodes) return;  // full: new nodes are dropped
        const float total = travel + extra;
        if (total > reach) return;
        if (kind != Kind::Cover) {
            if (closed.count(object)) return;
            auto it = best.find(object);
            if (it != best.end() && it->second <= total) return;
            best[object] = total;
        }
        nodes.push_back({kind, object, cover, at, travel, total});
        open.push({total, static_cast<int>(nodes.size()) - 1});
    }

    // do_secondary_cover_evaluation (RM 0x69B430).
    bool Evaluate(Candidate& c) {
        Node& node = *NodeAt(c.node);
        if (p.defendObject) {
            const V3 at = PositionOf(p.defendObject);
            const bool human = static_cast<signed char>(p.defendObject[kObjectType]) == 0;
            if (DistanceSq(node.at, at) > (human ? 49.0f : 100.0f)) return false;
        }
        if (Occupied(node, p.npc)) return false;
        // Nothing standing in it: a mover other than its own building.
        const float height = (node.flags & kCrouch) && !(node.flags & kFirePopup) ? 1.325f : 1.8f;
        RayHit hit{};
        if (CastRay(node.at + V3{0, 0.3f, 0}, node.at + V3{0, height, 0}, 0.25f, node.parent, &hit)) {
            const BYTE* object = ObjectByHandle(hit.handle);
            if (object && static_cast<signed char>(object[kObjectType]) == 2) return false;
        }
        CoverType type = CoverType::None;
        if (p.target) type = CheckCoverTypeAgainst(c.node, p.npc, p.target, false, true, true);
        else
            for (int k = 0; k < p.pointCount && type != CoverType::Offensive; ++k)
                type = std::max(type, CheckCoverType(c.node, p.npc, p.points[k], false, true, true, nullptr));
        if (type == CoverType::None) return false;
        if (type == CoverType::DefensiveOnly) {
            if (!p.allowDefensive) return false;
            if (WeaponInHand(p.npc)) c.firingCost = kDefenseOnlyCost;
        }
        return true;
    }

    void Reach(int candidate, V3 from, float travel) {
        Candidate& c = candidates[candidate];
        if (c.failed) return;
        if (!c.evaluated) {
            c.evaluated = true;
            if (!Evaluate(c)) {
                c.failed = true;
                return;
            }
        }
        const Node& node = *NodeAt(c.node);
        Push(Kind::Cover, nullptr, c.node, node.at, travel + TravelCost(from, node.at), c.firingCost);
    }

    void ExpandCell(const SearchNode& s) {
        const BYTE* cell = s.object;
        for (int k = 0; k < 3; ++k) {
            const BYTE* next = *reinterpret_cast<BYTE* const*>(cell + 4 * k);
            if (!IsCell(next) || (next[kCellFlags] & kCellClosed)) continue;
            const V3 at = EntryPoint(cell, next);
            Push(Kind::Cell, next, -1, at, s.travel + TravelCost(s.at, at), 0);
        }
        if (const auto* on = NavpointsOnCell(cell))
            for (BYTE* np : *on) {
                const V3 at = PositionOf(np);
                Push(Kind::Navpoint, np, -1, at, s.travel + TravelCost(s.at, at), 0);
            }
        for (size_t i = 0; i < candidates.size(); ++i)
            if (candidates[i].cell == cell && !candidates[i].navpoint) Reach(static_cast<int>(i), s.at, s.travel);
    }

    void ExpandNavpoint(const SearchNode& s) {
        const BYTE* np = s.object;
        if (const BYTE* cell = *reinterpret_cast<BYTE* const*>(np + kNavpointCell); IsCell(cell) && !(cell[kCellFlags] & kCellClosed)) {
            const V3 at = Middle(cell);
            Push(Kind::Cell, cell, -1, at, s.travel + TravelCost(s.at, at), 0);
        }
        const int links = std::clamp(static_cast<int>(*reinterpret_cast<const short*>(np + kNavpointLinkCount)), 0, kNavpointMostLinks);
        BYTE* const* list = reinterpret_cast<BYTE* const*>(np + kNavpointLinks);
        for (int k = 0; k < links; ++k)
            if (list[k]) {
                const V3 at = PositionOf(list[k]);
                Push(Kind::Navpoint, list[k], -1, at, s.travel + TravelCost(s.at, at), 0);
            }
        for (size_t i = 0; i < candidates.size(); ++i)
            if (candidates[i].navpoint == np) Reach(static_cast<int>(i), s.at, s.travel);
    }

    bool CollectCandidates(V3 asker) {
        int found[kMostCollected];
        const int count = NodesNear(asker, reach * 0.6f, found, kMostCollected);
        const V3 toThreat = Normal(threat - asker);
        const float askerToThreatSq = DistanceSq(asker, threat);
        for (int k = 0; k < count && static_cast<int>(candidates.size()) < kMostCandidates; ++k) {
            const int index = found[k];
            Node& node = *NodeAt(index);
            if (index == p.ignoreNode || !Enabled(node) || !Streamed(node)) continue;
            if (p.findCloser && DistanceSq(node.at, threat) > askerToThreatSq) continue;
            if (Dot(node.axes.f, threat - node.at) < 0) continue;  // faces the threat
            if (DistanceSq(node.at, asker) > reach * reach) continue;
            const V3 offset = node.at - asker;
            const float along = Dot(offset, toThreat), cosine = Dot(Normal(offset), toThreat);
            const float nodeToThreatSq = DistanceSq(node.at, threat);
            if (nodeToThreatSq > mostFireSq && along <= -0.5f && cosine <= -kTargetDirectionDot) continue;  // backs away out of range
            if (nodeToThreatSq < leastFireSq && along >= 0.5f && cosine >= kTargetDirectionDot) continue;   // walks into the threat
            if (!Locate(node)) continue;
            candidateOf[index] = static_cast<int>(candidates.size());
            candidates.push_back({index, node.cell, node.cell ? nullptr : node.navpoint});
        }
        return !candidates.empty();
    }

    int Run() {
        const V3 asker = PositionOf(p.npc);
        // preprocess (RM 0x629770), first.
        if (p.target) threat = PositionOf(p.target);
        else if (p.pointCount > 0) {
            for (int k = 0; k < p.pointCount; ++k) threat = threat + p.points[k];
            threat = threat * (1.0f / p.pointCount);
        } else
            return -1;
        threatDistance = Length(asker - threat);
        float least = 10, most = 50;
        WeaponRanges(p.npc, &least, &most);
        leastFireSq = least * least;
        mostFireSq = most * most;
        if (p.target && static_cast<signed char>(p.target[kObjectType]) == 0 && WeaponInHand(p.target)) {
            float theirLeast = 5, theirMost = 50;
            WeaponRanges(p.target, &theirLeast, &theirMost);
            avoidDistance = std::max(theirLeast, 0.5f);
        }
        const float t = std::clamp((threatDistance - 10.0f) / 30.0f, 0.0f, 1.0f);  // fl_parameter(d, 10, 40, 1, 1.5)
        reach = p.distance * (1.0f + 0.5f * t);
        const float closest = std::max(0.0f, threatDistance - reach);
        if (closest * closest > mostFireSq) return -1;  // nothing reachable is in range
        if (!CollectCandidates(asker)) return -1;
        // The start: the asker's cell, else its nearest navpoint within 2 m.
        if (BYTE* cell = PeopleCellAt(asker)) Push(Kind::Cell, cell, -1, asker, 0, 0);
        else {
            float bestSq = 4.0f;
            BYTE* start = nullptr;
            for (BYTE* np : NavpointsNear(asker, 2.0f))
                if (const float d = DistanceSq(PositionOf(np), asker); d < bestSq) bestSq = d, start = np;
            if (!start) return -1;
            Push(Kind::Navpoint, start, -1, PositionOf(start), 0, 0);
        }
        while (!open.empty()) {
            const int at = open.top().second;
            open.pop();
            const SearchNode s = nodes[at];
            if (s.kind == Kind::Cover) return s.cover;
            if (closed.count(s.object)) continue;
            closed.insert(s.object);
            if (s.kind == Kind::Cell) ExpandCell(s);
            else ExpandNavpoint(s);
        }
        return -1;
    }
};

}  // namespace

bool SearchAllowedNow() {
    const int now = GameTime();
    if (now != g_frameTime) {
        g_frameTime = now;
        g_searchesThisFrame = 0;
    }
    return g_searchesThisFrame < kMostSearchesPerFrame;
}

int FindCover(const SearchParameters& parameters) {
    if (!parameters.npc || !SearchAllowedNow()) return -1;
    ++g_searchesThisFrame;
    Search search(parameters);
    const int found = search.Run();
    RFA_LOG_DETAIL_FIRST(64, "Cover: a search for NPC 0x%08X (%.0f m) found %s (%u candidates, %u search nodes)", HandleOf(parameters.npc),
                         parameters.distance, found >= 0 ? "a node" : "none", static_cast<unsigned>(search.candidates.size()),
                         static_cast<unsigned>(search.nodes.size()));
    return found;
}

}  // namespace cover
