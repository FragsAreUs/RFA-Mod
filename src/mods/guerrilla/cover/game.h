// What the cover part uses of Armageddon's engine (A = Armageddon's publicbeta exe). Each address was found by the
// other parts first (named where it comes from) or for cover (cover-research-*.md in the shared notes, game-notes
// "Cover: research for the port").
#pragma once
#include "rfa_mod.h"
#include <cmath>

namespace cover {

// ---- Vectors
struct V3 {
    float x = 0, y = 0, z = 0;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Length(V3 a) { return std::sqrt(Dot(a, a)); }
inline float DistanceSq(V3 a, V3 b) { return Dot(a - b, a - b); }
inline V3 Flat(V3 a) { return {a.x, 0, a.z}; }
// Guerrilla's flatten_mag_and_normalize: the flat direction, and its length.
inline V3 FlatNormal(V3 a, float* length = nullptr) {
    V3 f = Flat(a);
    const float l = Length(f);
    if (length) *length = l;
    return l > 1e-5f ? f * (1.0f / l) : V3{};
}
inline V3 Normal(V3 a) {
    const float l = Length(a);
    return l > 1e-5f ? a * (1.0f / l) : V3{};
}
// An object's rows (+0x10 right, +0x1C up, +0x28 forward), as Guerrilla's matrix.
struct M3 {
    V3 r, u, f;
};

// ---- The world and its objects
inline void* World() { return reinterpret_cast<void*>(0x1870630); }
// The world's name (the people part's WorldName): "rfg" in our worlds.
inline const char* WorldName() { return reinterpret_cast<const char*>(0x1870630 + 0x29EA); }
// The game's clock, ms (the people part's GameTime; it stops while the game is paused).
inline int GameTime() { return *reinterpret_cast<const int*>(0x1121300); }
// The local player (0x8B92D0 returns it).
inline BYTE* LocalPlayer() { return *reinterpret_cast<BYTE**>(0x2271490); }

constexpr DWORD kPosition = 0x04, kOrientation = 0x10, kHandle = 0x68, kObjectType = 0x7A;
constexpr DWORD kNone = 0xFFFFFFFF;
inline V3 PositionOf(const BYTE* object) { return *reinterpret_cast<const V3*>(object + kPosition); }
inline M3 OrientationOf(const BYTE* object) { return *reinterpret_cast<const M3*>(object + kOrientation); }
inline DWORD HandleOf(const BYTE* object) { return object ? *reinterpret_cast<const DWORD*>(object + kHandle) : kNone; }

using WorldObjectFn = BYTE*(__fastcall*)(void* world, void*, DWORD handle);
inline BYTE* ObjectByHandle(DWORD handle) {
    return handle == kNone ? nullptr : reinterpret_cast<WorldObjectFn>(0x6CB9E0)(World(), nullptr, handle);
}
using CountFn = int(__fastcall*)(void* world, void*);
using AtFn = BYTE*(__fastcall*)(void* world, void*, int index);
inline int NpcCount() { return reinterpret_cast<CountFn>(0x424480)(World(), nullptr); }
inline BYTE* NpcAt(int i) { return reinterpret_cast<AtFn>(0x4244D0)(World(), nullptr, i); }
// world::object_cast<npc> (the people part's AsNpc): the object as an NPC, or null.
inline BYTE* AsNpc(BYTE* object) {
    return object ? reinterpret_cast<BYTE*(__fastcall*)(void*, void*, BYTE*)>(0x476ED0)(World(), nullptr, object) : nullptr;
}
inline bool GoneOrDead(BYTE* object) { return reinterpret_cast<bool(__cdecl*)(BYTE*)>(0x42ADC0)(object); }

// ---- Humans and their AI
constexpr DWORD kNpcAi = 0x174C, kAiYield = 0x651, kTeam = 0x13B4, kHumanAnimation = 0x760;
constexpr DWORD kHumanState = 0x720, kHumanMovement = 0x724, kHumanStance = 0x728, kStateOverride = 0x73C;
constexpr DWORD kHumanInventory = 0x1394;
constexpr int kTeamMarauders = 3;  // Guerrilla's and Armageddon's team numbers for the Marauders (as go_to_cover's test)
inline BYTE* AiOf(BYTE* npc) { return npc ? *reinterpret_cast<BYTE**>(npc + kNpcAi) : nullptr; }
// The human's combat target (the people part's CombatTarget), or null.
inline BYTE* CombatTarget(BYTE* human) { return reinterpret_cast<BYTE*(__cdecl*)(BYTE*)>(0x880B70)(human); }
// The weapon in a human's hands ([[human +0x1394] +8]; its table entry at +0x20), or null.
inline BYTE* WeaponInHand(const BYTE* human) {
    const BYTE* inventory = *reinterpret_cast<BYTE* const*>(human + kHumanInventory);
    return inventory ? *reinterpret_cast<BYTE* const*>(inventory + 8) : nullptr;
}
// A weapon's firing mode's info (0x42A190, thiscall weapon): +0x21C its farthest range, +0x230 its closest (the
// range bands 0x733900 tells apart: closer than +0x230 0, to +0x22C 1, to +0x21C 2, beyond 3, out of range). [?]
inline const BYTE* FireInfoOf(BYTE* weapon) {
    return weapon ? reinterpret_cast<const BYTE*(__fastcall*)(BYTE*, void*)>(0x42A190)(weapon, nullptr) : nullptr;
}
constexpr DWORD kFireMostRange = 0x21C, kFireLeastRange = 0x230;
inline int RangeBand(BYTE* weapon, float distance) {
    return reinterpret_cast<int(__fastcall*)(BYTE*, void*, float)>(0x733900)(weapon, nullptr, distance);
}
constexpr int kOutOfRange = 3;

// ---- The people's walking mesh (the people part: PeopleCellAt, LayerOfCell; the layout of its cells)
constexpr DWORD kZonePeopleLayer = 0x98, kLayerVertices = 0x0C, kLayerCellCount = 0x10, kLayerCells = 0x14, kNavCellSize = 36;
constexpr DWORD kCellVertices = 0x14, kCellFlags = 0x1F;
constexpr BYTE kCellClosed = 0x08;  // Guerrilla's nav_cell_is_disabled
inline int NavZoneCount() { return reinterpret_cast<CountFn>(0x5D23B0)(World(), nullptr); }
inline BYTE* NavZoneAt(int i) { return reinterpret_cast<AtFn>(0x5D2400)(World(), nullptr, i); }
inline BYTE* PeopleCellAt(V3 place) {
    alignas(16) BYTE query[0x30] = {};
    reinterpret_cast<void(__fastcall*)(BYTE*, void*, const float*, bool)>(0x42C1A0)(query, nullptr, &place.x, false);
    reinterpret_cast<void(__fastcall*)(BYTE*, void*, bool, bool)>(0x463190)(query, nullptr, true, true);
    return reinterpret_cast<BYTE*(__cdecl*)(BYTE*)>(0x5B9AA0)(query);
}

// ---- Navpoints (the people part's layout: type +0xF4, its cell +0x98, links +0x9C, their count a short at +0xE8)
constexpr DWORD kNavpointType = 0xF4, kNavpointCell = 0x98, kNavpointLinks = 0x9C, kNavpointLinkCount = 0xE8;
constexpr int kNavpointMostLinks = (kNavpointLinkCount - kNavpointLinks) / 4;
inline int NavpointCount() { return reinterpret_cast<CountFn>(0x43AC80)(World(), nullptr); }
inline BYTE* NavpointAt(int i) { return reinterpret_cast<AtFn>(0x43ACD0)(World(), nullptr, i); }

// ---- Rays (the gear part's backpacks: havok_spherecast 0x79A4A0 with the game's default collision)
struct Ray {
    float from[3], to[3];
    float radius;
    int passThrough;
    void* filterData;
    void* filter;
    DWORD collision, collector, flags;
};
static_assert(sizeof(Ray) == 0x34, "the game's ray");
struct RayHit {
    float at[3], centre[3], normal[3];
    float along;
    DWORD handle;
    DWORD rest[3];
};
static_assert(sizeof(RayHit) == 0x38, "the game's ray hit");
struct RayHits {
    RayHit* hits;
    int count;
    DWORD capacityAndFlags;
};
// The first thing a thin cast from `from` to `to` meets, or false. `skip` (a handle) is passed through.
bool CastRay(V3 from, V3 to, float radius, DWORD skip, RayHit* hit);

}  // namespace cover
