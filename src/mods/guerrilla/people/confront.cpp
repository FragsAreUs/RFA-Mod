// Guerrilla's restricted-area warnings (step 12c P6, the voices session; the user's choice 2026-11-28: "Port the
// warnings"). [RM]
//
// In Guerrilla an EDF soldier who sees the undercover player in a restricted area (an EDF base) doesn't shoot at once
// (ai_perception::record_los_result_unfriendly RM 0x6A73F0 → the confront_civilian goal):
//   1. confront_civilian_first_warning_action (RM 0x6C01F0, and first_moving_action 0x6BFEB0 while he keeps moving):
//      ext_res_warn1;
//   2. confront_civilian_warning_shot_action (RM 0x6C0440 / 0x6C0560): a warning shot and ext_res_warn2;
//   3. confront_civilian_kill_action (RM 0x6BF710): hostile (threaten_go_hostile 0x6BF4A0: ext_res_intruder_hostile).
//   He leaves after a warning: drove_off_civilian_action (RM 0x683FB9): ext_res_intruder_retreat.
// A player in a vehicle is taken for hostile at once (ai_defense_is_human_in_restricted_area(h, 1)).
//
// Here, each 100 ms in our worlds while the alert is green: the player on foot inside a restricted area
// (guerrilla_campaign's GuerrillaCampaign_InRestrictedArea) with a living EDF soldier within 30 m is warned by the
// nearest one (warn1), then, still inside 5 s later, warned again (warn2), then, 4 s after that, taken for hostile
// (intruder_hostile). Out of the area before that: intruder_retreat, and it starts again next time. The waits are
// ours: Guerrilla's are in its actions' timers, not read yet. Guerrilla needs the soldier to see him: here 30 m alone.
//
// The warning shot (Guerrilla's confront_civilian_warning_shot_action: on its clip's Trigger_warning_shot it makes sure
// the gun has a round and raises fire_weapon_this_frame until one is out; the voices session's research 2026-11-28,
// shared notes warning-shot-research.md) with Armageddon's own pieces [A]:
//   - the soldier's gun: 0x8A1850 (cdecl: the human, the hand); its magazine refilled first if it needs it
//     (0x731530 thiscall(gun, mode -2) true when full; 0x7412C0 its size; 0x7310F0 thiscall(gun, count, mode) sets it),
//     as the game's scripted scene does;
//   - the AI asked to fire: ai_system::fire_weapon 0x432FC0 (thiscall: the AI, npc +0x174C; the target handle, -1 as
//     the scripted scenes pass), which holds the trigger for 7 frames; asked again until the shot, 1.5 s at most;
//   - the aim: an NPC shoots at its look-at point when npc +0x1558 has 4 (as Armageddon's cinematic code sets it,
//     0x43FB20); weapon::fire (0x73BB30, thiscall, no arguments, true when it fired; its one caller the weapons'
//     frame 0x8A6BA0) is wrapped: for the soldier's gun, the look-at (0x867920 cdecl: the human, the point, false,
//     -1 to keep its speed) goes to 3 m above the player and 1.5 m to his side just before it fires, 4 is set for
//     that one call; once it has fired the request is cleared (0x433020) and the trigger let go (0x8A82D0 cdecl: the
//     human, the hand, 0), so an automatic gun fires one round. Then ext_res_warn2.
// Nothing in it changes his team or beliefs: he isn't hostile for it. It is a real shot: people near hear it. Not
// played: Guerrilla's "guard warning shot" animation (Armageddon still names it, action 190; its clip not checked).
//
// What turns the EDF hostile is guerrilla_campaign's undercover rule (undercover.cpp), which asks
// GuerrillaPeople_IntruderHostile(): until it asks, the EDF take the player for hostile in a base at once, as before.
#define RFA_MOD_NAME "guerrilla_people"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "people_api.h"
#include "campaign/campaign_api.h"
#include "voices/voices_api.h"
#include "confront.h"

#include <cmath>
#include <cstring>

namespace {

constexpr DWORD kPosition = 0x04, kHandle = 0x68, kTeam = 0x13B4, kInVehicle = 0x1160;
constexpr int kEdfTeam = 1;
constexpr float kSeen = 30.0f;             // an EDF soldier this near "sees" him
constexpr int kSecondWarningMs = 5000, kHostileMs = 4000;
void* const kWorld = reinterpret_cast<void*>(0x1870630);
using CountFn = int(__fastcall*)(void* world, void*);
using AtFn = BYTE*(__fastcall*)(void* world, void*, int index);
auto const NpcCount = reinterpret_cast<CountFn>(0x424480);
auto const NpcAt = reinterpret_cast<AtFn>(0x4244D0);
auto const GoneOrDead = reinterpret_cast<bool(__cdecl*)(BYTE* object)>(0x42ADC0);
auto const Player = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
int GameTime() { return *reinterpret_cast<const int*>(0x1121300); }

enum class Stage { None, Warned, WarnedAgain, Hostile };
Stage g_stage = Stage::None;
int g_stageAt = 0, g_next = 0, g_last = 0;
DWORD g_warner = 0;      // the soldier who warned (his handle)
bool g_inVehicle = false;

// The warning shot (see the top).
using HumanWeaponFn = BYTE*(__cdecl*)(BYTE* human, int hand);
auto const HumanWeapon = reinterpret_cast<HumanWeaponFn>(0x8A1850);
using AiFireFn = void(__fastcall*)(BYTE* ai, void* unused, DWORD target);
auto const AiFire = reinterpret_cast<AiFireFn>(0x432FC0);
using AiStopFiringFn = void(__fastcall*)(BYTE* ai, void* unused);
auto const AiStopFiring = reinterpret_cast<AiStopFiringFn>(0x433020);
auto const ReleaseTrigger = reinterpret_cast<void(__cdecl*)(BYTE* human, int hand, int unused)>(0x8A82D0);
auto const SetLookAt = reinterpret_cast<void(__cdecl*)(BYTE* human, const float* point, bool flag, float speed)>(0x867920);
using MagazineFullFn = bool(__fastcall*)(BYTE* gun, void* unused, int mode);
auto const MagazineFull = reinterpret_cast<MagazineFullFn>(0x731530);
using MagazineSizeFn = int(__fastcall*)(BYTE* gun, void* unused, int mode);
auto const MagazineSize = reinterpret_cast<MagazineSizeFn>(0x7412C0);
using SetRoundsFn = void(__fastcall*)(BYTE* gun, void* unused, int count, int mode);
auto const SetRounds = reinterpret_cast<SetRoundsFn>(0x7310F0);
constexpr DWORD kNpcAi = 0x174C, kAimFlags = 0x1558, kAimAtLookAt = 4;
constexpr DWORD kWeaponFire = 0x73BB30;
constexpr size_t kWeaponFirePrologue = 9;  // push ebp / mov ebp,esp / sub esp,124h
constexpr BYTE kWeaponFireStart[kWeaponFirePrologue] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x24, 0x01, 0x00, 0x00};
using WeaponFireFn = bool(__fastcall*)(BYTE* gun, void* unused);
WeaponFireFn g_weaponFire;
constexpr int kShotWaitMs = 1500;

struct Shot {
    BYTE* soldier = nullptr;
    BYTE* gun = nullptr;
    float point[3] = {};
    int until = 0;
    bool fired = false;
};
Shot g_shot;

float Away(const BYTE* a, const BYTE* b) {
    const float* p = reinterpret_cast<const float*>(a + kPosition);
    const float* q = reinterpret_cast<const float*>(b + kPosition);
    const float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// The warner if still near and alive, else the nearest living EDF soldier within kSeen; null if none.
BYTE* Soldier(BYTE* player) {
    BYTE* nearest = nullptr;
    float best = kSeen;
    const int people = NpcCount(kWorld, nullptr);
    for (int i = 0; i < people; ++i) {
        BYTE* human = NpcAt(kWorld, nullptr, i);
        if (!human || human == player || GoneOrDead(human) || *reinterpret_cast<const int*>(human + kTeam) != kEdfTeam) continue;
        const float d = Away(human, player);
        if (d > kSeen) continue;
        if (*reinterpret_cast<const DWORD*>(human + kHandle) == g_warner) return human;
        if (d < best) {
            best = d;
            nearest = human;
        }
    }
    return nearest;
}

void Say(BYTE* human, const char* line) {
    if (!human) return;
    const int status = GuerrillaVoices_Play(human, line, -1);
    RFA_LOG_DETAIL_FIRST(40, "Restricted area: %s (status %d)", line, status);
}

void Reset() {
    g_stage = Stage::None;
    g_warner = 0;
}

// weapon::fire, wrapped: the soldier's gun aims at the shot's point for this one call (see the top).
bool __fastcall WeaponFire(BYTE* gun, void* unused) {
    if (!g_shot.gun || gun != g_shot.gun || g_shot.fired || !g_shot.soldier) return g_weaponFire(gun, unused);
    BYTE* soldier = g_shot.soldier;
    DWORD& flags = *reinterpret_cast<DWORD*>(soldier + kAimFlags);
    const DWORD before = flags;
    flags |= kAimAtLookAt;
    SetLookAt(soldier, g_shot.point, false, -1.0f);
    const bool fired = g_weaponFire(gun, unused);
    flags = (flags & ~kAimAtLookAt) | (before & kAimAtLookAt);
    if (fired) {
        g_shot.fired = true;
        if (BYTE* ai = *reinterpret_cast<BYTE**>(soldier + kNpcAi)) AiStopFiring(ai, nullptr);
        ReleaseTrigger(soldier, 0, 0);
    }
    return fired;
}

// Starts the warning shot of a soldier at the player: false if he has no gun (or the wrap isn't in).
bool StartShot(BYTE* soldier, BYTE* player, int now) {
    g_shot = {};
    if (!g_weaponFire || !soldier || !*reinterpret_cast<BYTE**>(soldier + kNpcAi)) return false;
    BYTE* gun = HumanWeapon(soldier, 0);
    if (!gun) return false;
    if (!MagazineFull(gun, nullptr, -2)) SetRounds(gun, nullptr, MagazineSize(gun, nullptr, -2), -2);
    // 3 m over the player and 1.5 m to his side, across the soldier's line to him: high, into the sky.
    const float* p = reinterpret_cast<const float*>(player + kPosition);
    const float* q = reinterpret_cast<const float*>(soldier + kPosition);
    float dx = p[0] - q[0], dz = p[2] - q[2];
    const float length = std::sqrt(dx * dx + dz * dz);
    if (length > 0.01f) {
        dx /= length;
        dz /= length;
    }
    g_shot.point[0] = p[0] - dz * 1.5f;
    g_shot.point[1] = p[1] + 3.0f;
    g_shot.point[2] = p[2] + dx * 1.5f;
    g_shot.soldier = soldier;
    g_shot.gun = gun;
    g_shot.until = now + kShotWaitMs;
    return true;
}

}  // namespace

void ConfrontInit() {
    if (memcmp(reinterpret_cast<const void*>(kWeaponFire), kWeaponFireStart, kWeaponFirePrologue) != 0) {
        rfa::Log("Restricted area: weapon::fire isn't as expected; the EDF's warning shot is left out (the warnings stay)");
        return;
    }
    g_weaponFire = reinterpret_cast<WeaponFireFn>(rfa::HookFunction(kWeaponFire, kWeaponFirePrologue, reinterpret_cast<void*>(&WeaponFire)));
    if (!g_weaponFire) rfa::Log("Restricted area: could not wrap weapon::fire; the EDF's warning shot is left out");
}

void ConfrontFrame(bool ours) {
    const int now = GameTime();
    if (!ours || now < g_last) {
        g_shot = {};
        Reset();
        g_last = now;
        return;
    }
    g_last = now;
    if (now < g_next) return;
    g_next = now + 100;
    BYTE* player = Player();
    if (!player) return;
    const DWORD vehicle = *reinterpret_cast<const DWORD*>(player + kInVehicle);
    g_inVehicle = vehicle != 0 && vehicle != 0xFFFFFFFF;
    const float* at = reinterpret_cast<const float*>(player + kPosition);
    const bool inside = GuerrillaCampaign_InRestrictedArea(at[0], at[2], false);
    const bool green = GuerrillaCampaign_Alert(nullptr) <= 0;
    if (!inside || !green) {
        if (inside == false && (g_stage == Stage::Warned || g_stage == Stage::WarnedAgain)) Say(Soldier(player), "ext_res_intruder_retreat");
        g_shot = {};
        Reset();
        return;
    }
    if (g_inVehicle) return;  // hostile at once (GuerrillaPeople_IntruderHostile)
    switch (g_stage) {
    case Stage::None:
        if (BYTE* soldier = Soldier(player)) {
            g_warner = *reinterpret_cast<const DWORD*>(soldier + kHandle);
            Say(soldier, "ext_res_warn1");
            g_stage = Stage::Warned;
            g_stageAt = now;
            rfa::LogDetail("Restricted area: the player warned (on foot in an EDF base at green)");
        }
        break;
    case Stage::Warned: {
        if (now - g_stageAt < kSecondWarningMs) break;
        BYTE* soldier = Soldier(player);
        if (!g_shot.soldier) {
            // The warning shot: the soldier's AI asked to fire, again each look until the round is out (1.5 s at most).
            if (!StartShot(soldier, player, now)) {
                RFA_LOG_DETAIL_FIRST(5, "Restricted area: no warning shot (the soldier has no gun, or weapon::fire isn't wrapped)");
                g_shot.fired = true;  // the second warning alone
                g_shot.until = now;
                g_shot.soldier = soldier;
            }
        }
        if (!g_shot.fired && now < g_shot.until) {
            if (GoneOrDead(g_shot.soldier)) g_shot.until = now;
            else if (BYTE* ai = *reinterpret_cast<BYTE**>(g_shot.soldier + kNpcAi)) AiFire(ai, nullptr, 0xFFFFFFFF);
            break;
        }
        RFA_LOG_DETAIL_FIRST(10, "Restricted area: the warning shot %s", g_shot.fired ? "fired" : "didn't come in 1.5 s (the second warning alone)");
        Say(g_shot.soldier && !GoneOrDead(g_shot.soldier) ? g_shot.soldier : soldier, "ext_res_warn2");
        g_shot = {};
        g_stage = Stage::WarnedAgain;
        g_stageAt = now;
        break;
    }
    case Stage::WarnedAgain:
        if (now - g_stageAt < kHostileMs) break;
        Say(Soldier(player), "ext_res_intruder_hostile");
        g_stage = Stage::Hostile;
        rfa::LogDetail("Restricted area: the warnings ran out; the EDF take the player for hostile");
        break;
    case Stage::Hostile:
        break;
    }
}

// For guerrilla_campaign's undercover rule: whether the EDF take the player inside a restricted area for hostile now:
// in a vehicle at once, on foot once the warnings have run out; true while this part isn't running (as before).
bool GuerrillaPeople_IntruderHostile() {
    if (!guerrilla_people::Running()) return true;
    return g_inVehicle || g_stage == Stage::Hostile;
}
