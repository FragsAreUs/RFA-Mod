// People the campaign makes or asks about one at a time (step 9b, 2026-11-27): a house arrest's hostages, its dead body
// and its guards. [RM, A]
//
// Guerrilla's hostage is an object_npc_spawn_node's child (spawn_child_object RM 0xA94340): one of its human group's
// characters the game has loaded, at random (srm_pick_loaded_human_info RM 0xB583E0; none loaded, none made), with no
// squad. Here the same with Armageddon's own calls, as the walkers are made (ambient.cpp): the character's info by name
// (A 0x88D170), whether it is loaded (A 0x762230), the human made at a place and turn with no squad (A 0x762D50), its
// team (A 0x8AB200), taken away (A 0x6D56A0). Its hit points: human +0xF20 the most (an int), +0xF24 now (a float).
// A house's guards are the people its layer's squad nodes made (human +0x1590: the node; AI +0x7D4: the squad), as
// guards.cpp finds a post's.
//
// Tied up (Guerrilla's tied_up_goal RM 0x5EA5B0 / tied_up_action RM 0x69E320, deleted in Armageddon; its Trapped orders
// make a person cower standing and kill him when anything breaks it): held as actions.cpp holds a person under an
// action node. Once: npc +0x1554 tied_up (0x20) and prevent_weapon_draw (0x10), which Armageddon still reads; the
// stance standing (A 0x854B90); the state "crouch hands tied" (A 0x97EAE0) as the override (A 0x86D0F0) and set (A
// 0x9691D0: {state, -1}, {-1, -1}, 0.3, as A's own custom_trapped_action). Each frame: the AI sits out (AI +0x651 bit 2)
// and the override is set again if something changed it. Let up: the override off, "crouch to stand hands tied" played
// (A 0x969500: alias -1, 1.0, flags 0x40, -1.0, as A's sf_char_play_action), held until it ends (A 0x9694A0) or 3 s,
// then tied_up and prevent_weapon_draw off, freed_from_bonds (0x40) on, as release_mission_hostage (A 0x91E140).
//
// The informant's intro (Guerrilla's ai_scripting_trigger_behavior_on_character(AI_SB_ACTIVITY_INTRO 10, the player,
// the line, the animation) from start_activity_spawn RM 0x7A1C60): Armageddon kept it and its custom_activity_intro_action
// (goal fitness 60000), though none of its scripts can start it (its custom-behaviour word refuses 10): A 0x42AE50(npc,
// 10, the player, -1, the animation action). He walks to the player (10 s at most), turns, plays the animation and holds
// 10 s; the line must be -1 (Armageddon's plays none, and with 0 it never ends). The AI's first word is 10 while it runs.
//
// The player's one-off action ("free prisoner": Guerrilla's action node type Player Free Hostage, hide_player_weapon), as
// A's own player action node plays and ends one (player_action_node::play 0x7FB4F0, end 0x7FBCF0): the weapon hidden (A
// 0x8B5980), the controls off (A 0x4E1CF0), the state override "stand" (1), the action played (A 0x969500 on *(player
// +0x760)); once it ends (A 0x9694A0, or 4 s): the override off, the weapon shown (A 0x8B5A60), the controls on.
#define RFA_MOD_NAME "guerrilla_people"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "people_api.h"
#include "hostages.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr DWORD kHandle = 0x68, kNpcAi = 0x174C, kAiSquad = 0x7D4, kHumanSpawnNode = 0x1590, kMaxHitPoints = 0xF20, kHitPoints = 0xF24;
constexpr DWORD kNone = 0xFFFFFFFF;
void* const kWorld = reinterpret_cast<void*>(0x1870630);
using ByHandleFn = BYTE*(__fastcall*)(void* world, void*, DWORD handle);
using CountFn = int(__fastcall*)(void* world, void*);
using AtFn = BYTE*(__fastcall*)(void* world, void*, int index);
auto const ObjectByHandle = reinterpret_cast<ByHandleFn>(0x6CB9E0);
auto const NpcCount = reinterpret_cast<CountFn>(0x424480);  // world::get_num_objects<npc>
auto const NpcAt = reinterpret_cast<AtFn>(0x4244D0);
auto const GoneOrDead = reinterpret_cast<bool(__cdecl*)(BYTE* object)>(0x42ADC0);  // true for null or a dead one
auto const RemoveObject = reinterpret_cast<int(__fastcall*)(void* world, void*, DWORD handle, int flag)>(0x6D56A0);
auto const HumanInfo = reinterpret_cast<BYTE*(__cdecl*)(const char* name)>(0x88D170);
auto const CharacterLoaded = reinterpret_cast<bool(__cdecl*)(BYTE* info)>(0x762230);
auto const MakeHuman = reinterpret_cast<BYTE*(__cdecl*)(BYTE* info, const float* where, const float* orientation, void* variant)>(0x762D50);
auto const SetTeam = reinterpret_cast<bool(__fastcall*)(BYTE* npc, void*, int team)>(0x8AB200);  // the NPC's set_team (it tells the AI too)
auto const CombatTarget = reinterpret_cast<BYTE*(__cdecl*)(BYTE* human)>(0x880B70);
auto const Player = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
// The animation: states and actions by name, the state override, set_state, play_action, whether an action plays.
struct IndexAlias { int index, alias; };
auto const FindState = reinterpret_cast<int(__cdecl*)(const char* name)>(0x97EAE0);
auto const FindAction = reinterpret_cast<int(__cdecl*)(const char* name)>(0x97EB90);
auto const SetStateOverride = reinterpret_cast<void(__cdecl*)(BYTE* human, int state)>(0x86D0F0);
using SetAnimStateFn = void(__fastcall*)(BYTE* animation, void*, IndexAlias state, IndexAlias action, float blend, bool flag);
auto const SetAnimState = reinterpret_cast<SetAnimStateFn>(0x9691D0);
using PlayActionFn = int(__fastcall*)(BYTE* animation, void*, int action, int alias, float speed, int flags, float time);
auto const PlayAction = reinterpret_cast<PlayActionFn>(0x969500);
using ActionPlayingFn = bool(__fastcall*)(BYTE* animation, void*, IndexAlias action);
auto const ActionPlaying = reinterpret_cast<ActionPlayingFn>(0x9694A0);
auto const SetStance = reinterpret_cast<void(__cdecl*)(BYTE* human, int stance)>(0x854B90);
using TriggerBehaviourFn = bool(__cdecl*)(BYTE* npc, int behaviour, unsigned target, int voiceLine, int animAction);
auto const TriggerBehaviour = reinterpret_cast<TriggerBehaviourFn>(0x42AE50);
auto const HideWeapon = reinterpret_cast<void(__fastcall*)(BYTE* player, void*)>(0x8B5980);
auto const UnhideWeapon = reinterpret_cast<void(__fastcall*)(BYTE* player, void*)>(0x8B5A60);
auto const ControlsOn = reinterpret_cast<void(__cdecl*)(bool on)>(0x4E1CF0);
constexpr DWORD kHumanAnimation = 0x760, kStateOverride = 0x73C, kNpcFlags = 0x1554, kYield = 0x651;
constexpr DWORD kTiedUp = 0x20, kNoWeaponDraw = 0x10, kFreedFromBonds = 0x40;
constexpr int kNoAlias = -1, kStandingStance = 0, kIntroBehaviour = 10, kNoBehaviour = 0, kStandState = 1;
constexpr float kTieBlend = 0.3f;
constexpr int kPlayFlags = 0x40;
constexpr DWORD kGetUpMostMs = 3000, kPlayerActionMostMs = 4000;

struct Tied {
    DWORD person = kNone;
    int state = -1;          // "crouch hands tied"
    bool gettingUp = false;
    int action = -1;         // "crouch to stand hands tied"
    DWORD since = 0;
};
std::vector<Tied> g_tied;

struct PlayerAct {
    bool on = false;
    int action = -1;
    DWORD since = 0;
};
PlayerAct g_playerAct;

void SitOut(BYTE* human) {
    if (BYTE* ai = *reinterpret_cast<BYTE**>(human + kNpcAi)) ai[kYield] |= 2;
}

BYTE* Living(DWORD handle) {
    BYTE* human = handle != kNone ? ObjectByHandle(kWorld, nullptr, handle) : nullptr;
    return human && !GoneOrDead(human) ? human : nullptr;
}

bool FromOne(const BYTE* human, const unsigned* nodes, int count) {
    const DWORD node = *reinterpret_cast<const DWORD*>(human + kHumanSpawnNode);
    for (int i = 0; i < count; ++i)
        if (nodes[i] == node) return true;
    return false;
}

}  // namespace

int GuerrillaPeople_CharacterLoaded(const char* character) {
    if (!character || !*character || !guerrilla_people::Running()) return 0;
    BYTE* info = HumanInfo(character);
    return info && CharacterLoaded(info) ? 1 : 0;
}

unsigned long GuerrillaPeople_MakePerson(const char* character, const float* op, int team) {
    if (!character || !op || !guerrilla_people::Running()) return kNone;
    BYTE* info = HumanInfo(character);
    if (!info || !CharacterLoaded(info)) return kNone;
    BYTE* human = MakeHuman(info, op, op + 3, nullptr);
    if (!human) return kNone;
    if (team >= 0) SetTeam(human, nullptr, team);
    return *reinterpret_cast<const DWORD*>(human + kHandle);
}

void GuerrillaPeople_RemovePerson(unsigned long person) {
    if (!guerrilla_people::Running() || person == kNone) return;
    if (ObjectByHandle(kWorld, nullptr, person)) RemoveObject(kWorld, nullptr, person, 0);
}

void GuerrillaPeople_SetTeam(unsigned long person, int team) {
    if (!guerrilla_people::Running()) return;
    if (BYTE* human = Living(person)) SetTeam(human, nullptr, team);
}

void GuerrillaPeople_SetHealthShare(unsigned long person, float factor) {
    if (!guerrilla_people::Running() || factor <= 0.0f) return;
    BYTE* human = Living(person);
    if (!human) return;
    int& most = *reinterpret_cast<int*>(human + kMaxHitPoints);
    most = (std::max)(1, static_cast<int>(static_cast<float>(most) * factor));
    *reinterpret_cast<float*>(human + kHitPoints) = static_cast<float>(most);
}

int GuerrillaPeople_FromNodes(unsigned long person, const unsigned* nodes, int count) {
    if (!guerrilla_people::Running() || !nodes || count <= 0 || person == kNone) return 0;
    const BYTE* human = ObjectByHandle(kWorld, nullptr, person);
    return human && FromOne(human, nodes, count) ? 1 : 0;
}

int GuerrillaPeople_FromNodesFighting(const unsigned* nodes, int count, unsigned long target) {
    if (!guerrilla_people::Running() || !nodes || count <= 0 || target == kNone) return 0;
    const BYTE* targetObject = ObjectByHandle(kWorld, nullptr, target);
    if (!targetObject) return 0;
    const int people = NpcCount(kWorld, nullptr);
    for (int i = 0; i < people; ++i) {
        BYTE* human = NpcAt(kWorld, nullptr, i);
        if (!human || GoneOrDead(human) || !FromOne(human, nodes, count)) continue;
        if (CombatTarget(human) == targetObject) return 1;
    }
    return 0;
}

int GuerrillaPeople_SquadsFromNodes(const unsigned* nodes, int count, unsigned* squads, int most) {
    if (!guerrilla_people::Running() || !nodes || count <= 0 || !squads || most <= 0) return 0;
    int found = 0;
    const int people = NpcCount(kWorld, nullptr);
    for (int i = 0; i < people && found < most; ++i) {
        BYTE* human = NpcAt(kWorld, nullptr, i);
        if (!human || GoneOrDead(human) || !FromOne(human, nodes, count)) continue;
        const BYTE* ai = *reinterpret_cast<BYTE* const*>(human + kNpcAi);
        const DWORD squad = ai ? *reinterpret_cast<const DWORD*>(ai + kAiSquad) : kNone;
        if (squad == kNone) continue;
        bool seen = false;
        for (int j = 0; j < found; ++j) seen = seen || squads[j] == squad;
        if (!seen) squads[found++] = squad;
    }
    return found;
}

// ---- Tied up, the intro, the player's action

void GuerrillaPeople_TieUp(unsigned long person, int tied) {
    if (!guerrilla_people::Running()) return;
    BYTE* human = Living(person);
    if (!human) return;
    Tied* held = nullptr;
    for (Tied& one : g_tied)
        if (one.person == person) held = &one;
    BYTE* animation = *reinterpret_cast<BYTE**>(human + kHumanAnimation);
    if (tied) {
        const int state = FindState("crouch hands tied");
        if (state < 0) {
            RFA_LOG_FIRST(4, "Hostages: the game has no state \"crouch hands tied\"; 0x%08lX isn't tied up", person);
            return;
        }
        *reinterpret_cast<DWORD*>(human + kNpcFlags) |= kTiedUp | kNoWeaponDraw;
        SetStance(human, kStandingStance);
        SetStateOverride(human, state);
        if (animation) SetAnimState(animation, nullptr, {state, kNoAlias}, {-1, kNoAlias}, kTieBlend, false);
        SitOut(human);
        const Tied now{person, state, false, -1, GetTickCount()};
        if (held) *held = now;
        else g_tied.push_back(now);
        return;
    }
    if (!held || held->gettingUp) return;
    SetStateOverride(human, -1);
    held->gettingUp = true;
    held->since = GetTickCount();
    held->action = FindAction("crouch to stand hands tied");
    if (animation && held->action >= 0) PlayAction(animation, nullptr, held->action, kNoAlias, 1.0f, kPlayFlags, -1.0f);
}

bool HostageHeld(unsigned long person) {
    for (const Tied& one : g_tied)
        if (one.person == person) return true;
    return false;
}

int GuerrillaPeople_ActivityIntro(unsigned long person, unsigned long target, const char* animation) {
    if (!guerrilla_people::Running() || !animation) return 0;
    BYTE* human = Living(person);
    if (!human || !*reinterpret_cast<BYTE**>(human + kNpcAi)) return 0;
    const int action = FindAction(animation);
    if (action < 0) {
        RFA_LOG_FIRST(4, "Hostages: no animation action \"%s\" for the informant's intro", animation);
        return 0;
    }
    return TriggerBehaviour(human, kIntroBehaviour, target, -1, action) ? 1 : 0;
}

int GuerrillaPeople_ActivityIntroRunning(unsigned long person) {
    if (!guerrilla_people::Running()) return 0;
    BYTE* human = Living(person);
    const BYTE* ai = human ? *reinterpret_cast<BYTE* const*>(human + kNpcAi) : nullptr;
    return ai && *reinterpret_cast<const int*>(ai) == kIntroBehaviour ? 1 : 0;
}

void GuerrillaPeople_ActivityIntroStop(unsigned long person) {
    if (!guerrilla_people::Running()) return;
    if (BYTE* human = Living(person); human && GuerrillaPeople_ActivityIntroRunning(person)) TriggerBehaviour(human, kNoBehaviour, kNone, -1, -1);
}

void GuerrillaPeople_PlayerAction(const char* name) {
    if (!guerrilla_people::Running() || !name || g_playerAct.on) return;
    BYTE* player = Player();
    BYTE* animation = player ? *reinterpret_cast<BYTE**>(player + kHumanAnimation) : nullptr;
    if (!animation) return;
    const int action = FindAction(name);
    if (action < 0) {
        RFA_LOG_FIRST(4, "Hostages: the game has no action \"%s\"", name);
        return;
    }
    HideWeapon(player, nullptr);
    ControlsOn(false);
    SetStateOverride(player, kStandState);
    if (PlayAction(animation, nullptr, action, kNoAlias, 1.0f, kPlayFlags, -1.0f) == -1) {
        RFA_LOG_FIRST(4, "Hostages: the player's animations have no \"%s\" (built before it: build the weapons again)", name);
        SetStateOverride(player, -1);
        UnhideWeapon(player, nullptr);
        ControlsOn(true);
        return;
    }
    g_playerAct = {true, action, GetTickCount()};
}

void HostagesFrame(bool ours) {
    const DWORD now = GetTickCount();
    if (g_playerAct.on) {
        BYTE* player = Player();
        BYTE* animation = player ? *reinterpret_cast<BYTE**>(player + kHumanAnimation) : nullptr;
        if (!animation || !ActionPlaying(animation, nullptr, {1, g_playerAct.action}) || now - g_playerAct.since > kPlayerActionMostMs) {
            if (player) {
                SetStateOverride(player, -1);
                UnhideWeapon(player, nullptr);
            }
            ControlsOn(true);
            g_playerAct.on = false;
        }
    }
    if (!ours) {
        g_tied.clear();
        return;
    }
    for (size_t i = 0; i < g_tied.size();) {
        Tied& one = g_tied[i];
        BYTE* human = Living(one.person);
        if (!human) {
            g_tied.erase(g_tied.begin() + static_cast<long>(i));
            continue;
        }
        SitOut(human);
        if (!one.gettingUp) {
            if (*reinterpret_cast<const int*>(human + kStateOverride) != one.state) SetStateOverride(human, one.state);
            ++i;
            continue;
        }
        BYTE* animation = *reinterpret_cast<BYTE**>(human + kHumanAnimation);
        const bool playing = animation && one.action >= 0 && ActionPlaying(animation, nullptr, {1, one.action});
        if (playing && now - one.since < kGetUpMostMs) {
            ++i;
            continue;
        }
        DWORD& flags = *reinterpret_cast<DWORD*>(human + kNpcFlags);
        flags = (flags & ~(kTiedUp | kNoWeaponDraw)) | kFreedFromBonds;
        g_tied.erase(g_tied.begin() + static_cast<long>(i));
    }
}
