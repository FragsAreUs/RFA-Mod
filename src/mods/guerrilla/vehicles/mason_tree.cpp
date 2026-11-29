// The player's "ready mode" answer from Guerrilla's combat-ready timer, for Mason's own blend tree (GuerrillaBuilder.exe's
// "rfg mason": Armageddon's player tree with a "non-ready" branch of Guerrilla's lowered gun). A part of guerrilla_vehicles.
//
// A character's blend tree asks its character for each state it branches on, through a callback the game gives every
// human (0x871250, cdecl: the question; its +4 the human's handle, its +0x10 the state's name, its +0x14 where the
// answer goes; put in the human's animation at +0x26C by 0x8605AB). Armageddon's answer to "ready mode" (0x872104):
// "aim" while the human's aim timer runs (+0x101C, 0x44B500), "ready" while its combat-ready timer runs (+0x1018,
// 0x433B50), else "non-ready"; its player tree plays the same for "ready" and "non-ready". Guerrilla lowers Mason's gun
// once its combat-ready timer runs out (human_set_combat_ready RM 0xA2EAE0: fire, throw or a power 15 s, a swing 5 s,
// each + 1.5 s; sprinting and vehicles end it), which guerrilla_gear's movement part keeps for the player
// (GuerrillaGear_PlayerCombatReady). So for the local player the mod answers "ready mode" from that timer, "ready" or
// "non-ready", and leaves the game's "aim" only while the timer runs (the game's aim timer also starts on drawing a
// gun). Darius's tree plays the same either way, so it shows on Mason only.
// [GuerrillaVehicles] PlayerReadyAsGuerrilla=0 keeps the game's answer.
#define RFA_MOD_NAME "guerrilla_vehicles"
#include "rfa_mod.h"
#include "gear/gear_api.h"
#include <cstring>

namespace gv {

namespace {

constexpr DWORD kBlendInput = 0x871250;  // cdecl void (the question)
const BYTE kBlendInputPrologue[] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xEC, 0x00, 0x00, 0x00};  // push ebp / mov ebp,esp / sub esp,0ECh
using BlendInputFn = void(__cdecl*)(BYTE* question);
BlendInputFn g_blendInput;

constexpr DWORD kQuestionHuman = 4, kQuestionState = 0x10, kQuestionAnswer = 0x14;
// Whether the question is about a state (thiscall: the question's +0x10; the state's name handle).
auto const AsksFor = reinterpret_cast<bool(__fastcall*)(BYTE* state, void* unused, const void* name)>(0xB7B010);
// Puts the answer (thiscall: the question's +0x14 → the answer; a value's name handle).
auto const Answer = reinterpret_cast<void(__fastcall*)(BYTE* answer, void* unused, const void* value)>(0x465920);
// A name handle made from text, the first time it's needed (thiscall: the handle; the text, 0, -1), as the game makes its own.
auto const MakeName = reinterpret_cast<void(__fastcall*)(void* handle, void* unused, const char* text, int zero, int minusOne)>(0xC8BEB0);
auto const HumanByHandle = reinterpret_cast<BYTE*(__fastcall*)(void* world, void* unused, DWORD handle)>(0x436120);
auto const Player = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
auto const Aiming = reinterpret_cast<bool(__cdecl*)(BYTE* human)>(0x44B500);  // the aim timer runs (the game's "aim")
void* const kWorld = reinterpret_cast<void*>(0x1870630);

// The game's own handles: the state's name (made at start-up), and the values "ready" and "non-ready", each made the
// first time the game answers with it (its flags word, bit 0x10000 for "ready", 0x4000 for "non-ready").
void* const kReadyModeName = reinterpret_cast<void*>(0x21AFAC8);
void* const kReady = reinterpret_cast<void*>(0x21AFC4C);
void* const kNonReady = reinterpret_cast<void*>(0x21AFC54);
DWORD& g_madeNames = *reinterpret_cast<DWORD*>(0x21AFC90);
const char* const kReadyText = reinterpret_cast<const char*>(0xFC6E40);     // "ready"
const char* const kNonReadyText = reinterpret_cast<const char*>(0xFC6E4C);  // "non-ready"
constexpr DWORD kReadyMade = 0x10000, kNonReadyMade = 0x4000;

void* Value(bool ready) {
    const DWORD made = ready ? kReadyMade : kNonReadyMade;
    void* handle = ready ? kReady : kNonReady;
    if (!(g_madeNames & made)) {
        g_madeNames |= made;
        MakeName(handle, nullptr, ready ? kReadyText : kNonReadyText, 0, -1);
    }
    return handle;
}

bool g_lastReady = true;

void __cdecl BlendInput(BYTE* question) {
    g_blendInput(question);
    if (!question || !AsksFor(question + kQuestionState, nullptr, kReadyModeName)) return;
    BYTE* player = Player();
    if (!player || HumanByHandle(kWorld, nullptr, *reinterpret_cast<const DWORD*>(question + kQuestionHuman)) != player) return;
    // The game's "aim" only while combat ready: its aim timer also starts for 2 s when a gun is drawn or swapped (the
    // equips 0x712F50 and 0x717A30 set it with the animation group, as do 0x7186C0 and 0x8B7930), which Guerrilla
    // doesn't hold up; fine aim is a branch of its own ("is fine aim"), not this answer.
    const bool ready = GuerrillaGear_PlayerCombatReady() != 0;
    if (ready && Aiming(player)) return;
    Answer(*reinterpret_cast<BYTE**>(question + kQuestionAnswer), nullptr, Value(ready));
    if (ready != g_lastReady) {
        g_lastReady = ready;
        RFA_LOG_DETAIL_FIRST(40, "Player's ready mode: %s (Guerrilla's combat-ready timer)", ready ? "ready" : "non-ready, the gun lowered");
    }
}

}  // namespace

void StartMasonTree() {
    if (!rfa::IniInt(L"GuerrillaVehicles", L"PlayerReadyAsGuerrilla", 1)) {
        rfa::LogDetail("Player's ready mode: the game's own ([GuerrillaVehicles] PlayerReadyAsGuerrilla=0)");
        return;
    }
    if (memcmp(reinterpret_cast<const void*>(kBlendInput), kBlendInputPrologue, sizeof(kBlendInputPrologue)) != 0) {
        rfa::Log("Player's ready mode: the game's blend input (0x%08lX) isn't as expected; Mason keeps his gun up", kBlendInput);
        return;
    }
    g_blendInput = reinterpret_cast<BlendInputFn>(rfa::HookFunction(kBlendInput, sizeof(kBlendInputPrologue), reinterpret_cast<void*>(&BlendInput)));
    if (g_blendInput) rfa::LogDetail("Player's ready mode: from Guerrilla's combat-ready timer (Mason lowers his gun when it runs out)");
}

}  // namespace gv
