// Guerrilla's movement and camera for the player (the user, 2026-11-28: "i think we are still doing something wrong
// trying to fix the armagaddons linear always facing the camera and trying to match guerilla's camera and way mason
// moves"; choices: Guerrilla's rules for Mason and Darius everywhere, keep Armageddon's dodge roll, all of Guerrilla's
// camera with a switch for the slower turn while sprinting, and Armageddon's turn tuned first). Read in the
// Re-Mars-tered exe and PDB (RM addresses) and the publicbeta exe. The facing rule itself is in guerrilla_gear.cpp
// (PlayerFacing, from the heading step); here:
//
// - Combat ready, Guerrilla's timer (human_set_combat_ready RM 0xA2EAE0: the time asked + 1.5 s, unless the time left
//   is longer): firing a gun or throwing 15 s (human_weapons_firearm_pull_trigger 0xACCD10, process_common 0xABE486,
//   human_weapons_start_throw 0xACBA5C), a swing 5 s (human_combat_play_combat_move 0xA7EF01). A reload never starts
//   it, only extends one that runs (human_weapons_firearm_reload 0xA9DCB2, by the reload's length; here 2.5 s, as
//   Armageddon's reloads give no length to read). Sprinting ends it (player_move_set_anim_direct clears the
//   timestamps), and so does a vehicle. Armageddon's powers (Nano Forge, nano_use) count as firing (the user: "Yes,
//   like firing"). It is kept from the controls each frame: the fire buttons (a hammer in his hands: a swing), melee,
//   nano_use, reload. It decides the facing standing still and where his head and upper body look (guerrilla_gear.cpp).
// - Armageddon's dodge (0x8C0280, cdecl bool(human, const vector* direction or null); Space with A, D or S) picks its
//   clip against the camera: dot(direction, the camera's flattened forward / right) > 0.7071 forward, < -0.7071
//   backward, else right or left (0x8C06AB, a copy of the camera orientation 0x11B9C90), then turns him to fit it over
//   0.2 s. With Guerrilla's facing (running toward the camera he faces it) that spun him round 90-180 degrees before a
//   back or side roll. Its only two reads of the camera are the stick turned into the world (0x8C065C, the flattened
//   camera forward) and that copy. So for the player the mod turns the stick into the world itself, as the game does
//   (0x4E7DE0 axes 3 and 2, 0x4E9300, by the flattened camera forward), passes that direction, and for the call puts
//   his own flattened facing where the clip choice reads the camera: the roll goes the way the stick says, and the
//   clip is chosen against his body, so running he rolls forward and turns at most 45 degrees.
// - The camera in the Guerrilla worlds ([GuerrillaWorld] Worlds=): Guerrilla's views (camera_view_load_data and
//   camera_third_person_offset, RM 0x6CEAF0; x right, y up, z forward): normal 2.6 m (0.58, 1.6, 0.3), crouched (0.55,
//   1.2, 0.3), fine aim 1.5 m (0.5, 1.57, 0.3), crouched (0.5, 1.2, 0.3), sprint 1.8 m (0.52, 1.45, 0.3), field of view
//   at least 56; its scope (1.0 m) isn't Armageddon's first-person scope view and is left. Armageddon's views are its
//   camera.xtbl's (records of 0x6C: +4 change time, +0x14 fov_min, +0x3C distance, +0x40 offset), its table full (21 of
//   21); every view change goes through the apply (0x4D36D0, thiscall: the view manager 0x11BA354, the record, instant),
//   which the mod wraps to put its copy of a record in (the picker 0x4D3F50 only runs on changes). The turn speed
//   (0x4C4220, cdecl float(target, heading, mouse)): Guerrilla's fine aim 0.4, scope 0.225 with a mouse and 0.1125 with
//   a pad, sprinting 0.6 with a mouse and 0.3 with a pad, easing back over the 300 ms after (Armageddon's own sprint
//   timer, player +0x27CC; Armageddon: fine aim 0.3, scope 0.3, sprint 1), against each game's own normal turn.
//   [GuerrillaGear] SprintTurnSlower=0 keeps the sprint's full speed (the user's switch). Guerrilla's camera never swings
//   behind him by itself: Armageddon's sprint auto-centre (Camera_sprint_autocenter_enabled 0x11BC539) is held off and
//   its lock-behind (the camera process 0x4CF134 while 0x4E9550 says sprint sits on controller buttons 0-3) too.
// - His turn: Armageddon's movement step (0x89D0C0) turns the player at the frame time x 18.85 radians a second
//   (0xFC9F10, about 1080 degrees), all but a snap; Guerrilla's turn comes out of its run clips blended toward a turning
//   left or right run at 1.4 a second (human_animation_pre_process RM 0xACE840), no rate. Tuned first (the user's
//   choice): while he turns to where he moves, his turn this frame is held to [GuerrillaGear] TurnSpeed= degrees a
//   second, written back as the movement step writes a facing (+0x28, 0xC9D040, 0x65D630). That blend is driven by the
//   sideways part of where he wants to go, so straight back doesn't turn him: backing up (S and its diagonals) the
//   facing rule gives him Armageddon's own camera-facing, and he backpedals (guerrilla_gear.cpp PlayerFacing).
#define RFA_MOD_NAME "guerrilla_gear"
#include "rfa_mod.h"
#include "rfa_menu.h"
#include "rfa_guerrilla.h"
#include "gear_api.h"
#include "guerrilla_gear.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

auto const LocalPlayer = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
auto const ControlHeld = reinterpret_cast<bool(__cdecl*)(int control, int controller, int unused)>(0x4E4800);
const int* const kLocalController = reinterpret_cast<const int*>(0x11C0580);
const float* const kFrameTime = reinterpret_cast<const float*>(0x11217C8);
constexpr int kPrimaryAttack = 0x11, kAltAttack = 0x12, kMeleeAttack = 0x13, kReload = 0x1A, kNanoUse = 0x1B;  // controls 0xF7F0B8
constexpr DWORD kOnFootState = 0x720;        // human: 0 on foot
constexpr DWORD kPlayerStateFlags = 0x1830;  // player: 0x20 sprinting
constexpr DWORD kSprinting = 0x20;
constexpr DWORD kOrientation = 0x10;         // human: his orientation (right +0x10, up +0x1C, forward +0x28)
constexpr DWORD kForward = 0x28;
constexpr DWORD kUp = 0x1C;
constexpr DWORD kHeldByAction = 0x6F0;       // human: the action that holds him, {kind, value}; {1, -1} none

struct Vector3 {
    float x, y, z;
};

// ---- Settings ([GuerrillaGear], live)

bool g_guerrillaMovement = false; // GuerrillaMovement=: Guerrilla's rules (0: the earlier movement, Armageddon's camera)
bool g_sprintTurnSlower = true;  // SprintTurnSlower=: Guerrilla's slower camera turn while sprinting
float g_turnSpeed = 300.0f;      // TurnSpeed=: degrees a second he turns to where he moves; 0 the game's own
FILETIME g_iniWritten = {};
ULONGLONG g_nextIniCheck = 0;

void ReadSettings() {
    const bool guerrilla = rfa::IniInt(L"GuerrillaGear", L"GuerrillaMovement", 0) != 0;  // off by default until it's settled
    if (guerrilla != g_guerrillaMovement)
        rfa::Log(guerrilla ? "Movement: Guerrilla's rules (GuerrillaMovement=1)" : "Movement: the earlier movement (GuerrillaMovement=0)");
    g_guerrillaMovement = guerrilla;
    g_sprintTurnSlower = rfa::IniInt(L"GuerrillaGear", L"SprintTurnSlower", 1) != 0;
    const std::wstring speed = rfa::IniString(L"GuerrillaGear", L"TurnSpeed", L"300");
    g_turnSpeed = static_cast<float>(_wtof(speed.c_str()));
    if (g_turnSpeed < 0.0f) g_turnSpeed = 0.0f;
}

void ReadSettingsIfChanged(ULONGLONG now) {
    if (now < g_nextIniCheck) return;
    g_nextIniCheck = now + 1000;
    WIN32_FILE_ATTRIBUTE_DATA ini;
    if (!GetFileAttributesExW(rfa::IniPath().c_str(), GetFileExInfoStandard, &ini)) return;
    if (CompareFileTime(&ini.ftLastWriteTime, &g_iniWritten) == 0) return;
    g_iniWritten = ini.ftLastWriteTime;
    ReadSettings();
}

void WriteSetting(const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(L"GuerrillaGear", key, value.c_str(), rfa::IniPath().c_str());
}

// ---- Combat ready

// On the game's clock (0x1121300, ms; it stops while the game is paused), as Guerrilla's timestamps and Armageddon's.
const int* const kGameClock = reinterpret_cast<const int*>(0x1121300);
constexpr int kFiredMs = 15000;   // a shot, a throw, a power
constexpr int kSwungMs = 5000;    // a swing
constexpr int kReloadMs = 2500;   // a reload, only while ready already
constexpr int kReadyPadMs = 1500; // Guerrilla's set adds this to each

int g_readyUntil = 0;  // the game clock when it ends (0: not ready)
volatile LONG g_readyNow = 0;  // the answer this frame, for other parts (one 32-bit word: whole from any thread)
bool g_reloadWasHeld = false;
int g_lastStepAt = 0;          // the heading step's last run, on the game clock
constexpr int kAwayMs = 500;   // longer without one (the game running): he wasn't on foot
bool g_wasReady = false;
int g_readyLogs = 0;

int g_readyStartLogs = 0;

void Ready(int now, int ms, const char* cause) {
    const int until = now + ms + kReadyPadMs;
    const bool starting = g_readyUntil == 0 || g_readyUntil - now <= 0;
    if (starting && g_readyStartLogs < 20) {
        ++g_readyStartLogs;
        rfa::Log("Combat ready: started by %s (%d ms)", cause, ms + kReadyPadMs);
    }
    if (until - g_readyUntil > 0 || g_readyUntil == 0) g_readyUntil = until;
}

// ---- The camera in the Guerrilla worlds

BYTE* const kViewManager = reinterpret_cast<BYTE*>(0x11BA354);
BYTE* const kAutocenterEnabled = reinterpret_cast<BYTE*>(0x11BC539);  // Camera_sprint_autocenter_enabled
constexpr size_t kViewSize = 0x6C;
constexpr DWORD kViewChangeTime = 0x4, kViewFovMin = 0x14, kViewDistance = 0x3C, kViewOffset = 0x40;

struct GuerrillaView {
    const char* name;         // Armageddon's view it stands for (camera.xtbl)
    float distance;           // Guerrilla's
    Vector3 offset;
    int changeMs;             // 0: Armageddon's
    float fovMin;             // 0: Armageddon's
    const BYTE* game = nullptr;  // Armageddon's record, once found
    BYTE ours[kViewSize] = {};   // its copy with Guerrilla's numbers (the view manager keeps a pointer to it)
};
GuerrillaView g_views[] = {
    {"normal", 2.6f, {0.58f, 1.6f, 0.3f}, 200, 0.0f},
    {"normal_crouch", 2.6f, {0.55f, 1.2f, 0.3f}, 200, 0.0f},
    {"fine_aim", 1.5f, {0.5f, 1.57f, 0.3f}, 150, 0.0f},
    {"fine_aim_crouch", 1.5f, {0.5f, 1.2f, 0.3f}, 150, 0.0f},
    {"sprint", 1.8f, {0.52f, 1.45f, 0.3f}, 500, 56.0f},
};
bool g_viewsReady = false;
bool g_inGuerrillaWorld = false;
int g_worldKnown = -1;           // last step's answer (-1 before the first)
BYTE g_autocenterWas = 0;

auto const ViewNamed = reinterpret_cast<const BYTE*(__cdecl*)(const char* name)>(0x4D4340);  // camera.xtbl's record, or null
const int* const kViewCount = reinterpret_cast<const int*>(0x11BC9C4);

void MakeViews() {
    if (g_viewsReady || *kViewCount <= 0) return;
    int made = 0;
    for (GuerrillaView& v : g_views) {
        v.game = ViewNamed(v.name);
        if (!v.game) continue;
        std::memcpy(v.ours, v.game, kViewSize);
        *reinterpret_cast<float*>(v.ours + kViewDistance) = v.distance;
        *reinterpret_cast<Vector3*>(v.ours + kViewOffset) = v.offset;
        if (v.changeMs > 0) *reinterpret_cast<int*>(v.ours + kViewChangeTime) = v.changeMs;
        if (v.fovMin > 0.0f) *reinterpret_cast<float*>(v.ours + kViewFovMin) = v.fovMin;
        ++made;
    }
    g_viewsReady = true;
    rfa::Log("Camera: Guerrilla's views ready (%d of %d of Armageddon's stand-ins found): normal 2.6 m, fine aim 1.5 m, sprint 1.8 m",
             made, static_cast<int>(sizeof(g_views) / sizeof(g_views[0])));
}

// The view apply (thiscall: the view manager, the record, instant): Guerrilla's copy in the Guerrilla worlds. The paused
// cover plan puts its cover views in here too (cover-handover.md, shared notes).
constexpr DWORD kApplyView = 0x4D36D0;
constexpr size_t kApplyViewPrologue = 6;  // push ebp / mov ebp,esp / sub esp,20h
using ApplyViewFn = void(__fastcall*)(BYTE* manager, void* unused, const BYTE* view, bool instant);
ApplyViewFn g_applyView;

void __fastcall ApplyView(BYTE* manager, void* unused, const BYTE* view, bool instant) {
    if (g_guerrillaMovement && g_inGuerrillaWorld && g_viewsReady && manager == kViewManager && view)
        for (const GuerrillaView& v : g_views)
            if (v.game == view) {
                view = v.ours;
                break;
            }
    g_applyView(manager, unused, view, instant);
}

// Puts the view in again (the game's picker, 0x4D3F50 cdecl(instant)): on entering or leaving a Guerrilla world.
auto const PickView = reinterpret_cast<void(__cdecl*)(bool instant)>(0x4D3F50);

// The camera's turn speed (cdecl: the camera's target handle, heading or pitch, mouse or pad).
constexpr DWORD kTurnScale = 0x4C4220;
constexpr size_t kTurnScalePrologue = 6;  // push ebp / mov ebp,esp / sub esp,18h
using TurnScaleFn = float(__cdecl*)(DWORD target, bool heading, bool mouse);
TurnScaleFn g_turnScale;
auto const IsScoped = reinterpret_cast<bool(__cdecl*)(const BYTE* player)>(0x8BB2D0);
auto const IsFineAimed = reinterpret_cast<bool(__cdecl*)(const BYTE* player)>(0x8BB2F0);
auto const OnTurret = reinterpret_cast<bool(__cdecl*)(const BYTE* human)>(0x42C4E0);
auto const TimerElapsed = reinterpret_cast<bool(__fastcall*)(const BYTE* timer, void* unused)>(0xC8B120);
auto const TimerLeftMs = reinterpret_cast<int(__fastcall*)(const BYTE* timer, void* unused)>(0xC8B190);
constexpr DWORD kSprintTurnTimer = 0x27CC;   // player: set to 300 ms each frame he sprints
constexpr float kSprintTurnEaseMs = 300.0f;
const float* const kPadPitchScale = reinterpret_cast<const float*>(0x10F6F48);    // Armageddon's pad look sensitivity
const float* const kPadHeadingScale = reinterpret_cast<const float*>(0x10F6F4C);

float __cdecl TurnScale(DWORD target, bool heading, bool mouse) {
    const float scale = g_turnScale(target, heading, mouse);
    BYTE* player = g_guerrillaMovement && g_inGuerrillaWorld ? LocalPlayer() : nullptr;
    if (!player || scale == 0.0f || *reinterpret_cast<const int*>(player + kOnFootState) != 0 || OnTurret(player)) return scale;
    const float normal = mouse ? 1.0f : (heading ? *kPadHeadingScale : *kPadPitchScale);  // the game's own, not slowed
    if (IsScoped(player)) return normal * (mouse ? 0.225f : 0.1125f);
    if (IsFineAimed(player)) return normal * 0.4f;
    const BYTE* timer = player + kSprintTurnTimer;
    if (g_sprintTurnSlower && !TimerElapsed(timer, nullptr)) {
        const float t = static_cast<float>(TimerLeftMs(timer, nullptr)) / kSprintTurnEaseMs;
        const float slower = mouse ? 0.6f : 0.3f;
        return normal * (slower * t + (1.0f - t));
    }
    return scale;
}

// Whether sprint sits on controller buttons 0-3 (cdecl, none): then the camera locks behind him while he sprints and
// the stick steers the sprint. Guerrilla's camera never does: false in the Guerrilla worlds.
constexpr DWORD kSprintLock = 0x4E9550;
constexpr size_t kSprintLockPrologue = 9;  // push ebp / mov ebp,esp / push ecx / mov eax,[11C0580h]
using SprintLockFn = bool(__cdecl*)();
SprintLockFn g_sprintLock;

bool __cdecl SprintLock() { return g_guerrillaMovement && g_inGuerrillaWorld ? false : g_sprintLock(); }

// ---- The dodge

constexpr DWORD kDodge = 0x8C0280;
constexpr size_t kDodgePrologue = 9;  // push ebp / mov ebp,esp / sub esp,140h
using DodgeFn = bool(__cdecl*)(BYTE* human, const float* direction);
DodgeFn g_dodge;
float* const kCameraOrientation = reinterpret_cast<float*>(0x11B9C90);  // right, up, forward (9 floats)
auto const StickAxis = reinterpret_cast<float(__cdecl*)(int axis, int controller, int unused)>(0x4E7DE0);
auto const ShapeStick = reinterpret_cast<void(__cdecl*)(float* x, float* y, float rawX, float rawY)>(0x4E9300);
constexpr float kStickNone = 0.1f;  // the dodge's own (0xFAC99C)
int g_dodgeLogs = 0;

bool Flatten(float x, float z, Vector3& out) {
    const float length = std::sqrt(x * x + z * z);
    if (length < 1e-4f) return false;
    out = {x / length, 0.0f, z / length};
    return true;
}

// Where the movement stick (or the keys) points, in the world: turned by the flattened camera forward, as the game's
// dodge does (0x4E7DE0 axes 3 and 2, shaped by 0x4E9300). False with the stick at rest.
bool StickInWorld(Vector3& out) {
    const int controller = *kLocalController;
    float x = StickAxis(3, controller, 0), y = StickAxis(2, controller, 0);
    ShapeStick(&x, &y, x, y);
    Vector3 cameraForward;
    if ((std::fabs(x) < kStickNone && std::fabs(y) < kStickNone) || !Flatten(kCameraOrientation[6], kCameraOrientation[8], cameraForward))
        return false;
    const Vector3 cameraRight = {cameraForward.z, 0.0f, -cameraForward.x};
    return Flatten(x * cameraRight.x + y * cameraForward.x, x * cameraRight.z + y * cameraForward.z, out);
}

bool __cdecl Dodge(BYTE* human, const float* direction) {
    if (!g_guerrillaMovement || !human || human != LocalPlayer() || *reinterpret_cast<const int*>(human + kOnFootState) != 0)
        return g_dodge(human, direction);
    Vector3 way = {};
    const float* use = direction;
    if (!use && StickInWorld(way)) use = &way.x;  // while the camera is still the camera
    Vector3 forward;
    const float* his = reinterpret_cast<const float*>(human + kForward);
    if (!Flatten(his[0], his[2], forward)) return g_dodge(human, use);
    float camera[9];
    std::memcpy(camera, kCameraOrientation, sizeof(camera));
    const float body[9] = {forward.z, 0.0f, -forward.x, 0.0f, 1.0f, 0.0f, forward.x, 0.0f, forward.z};
    std::memcpy(kCameraOrientation, body, sizeof(body));
    const bool dodged = g_dodge(human, use);
    std::memcpy(kCameraOrientation, camera, sizeof(camera));
    if (dodged && g_dodgeLogs < 8) {
        ++g_dodgeLogs;
        rfa::LogDetail("Dodge: chosen against his own facing (%s); the roll goes the way the stick says", use ? "the stick's way" : "no stick");
    }
    return dodged;
}

// ---- His turn to where he moves

constexpr DWORD kMovementStep = 0x89D0C0;
constexpr size_t kMovementStepPrologue = 9;  // push ebp / mov ebp,esp / sub esp,260h
using MovementStepFn = void(__cdecl*)(BYTE* human);
MovementStepFn g_movementStep;
auto const RebuildOrientation = reinterpret_cast<void(__fastcall*)(BYTE* orientation, void* unused)>(0xC9D040);
auto const KeepOrientationUp = reinterpret_cast<void(__cdecl*)(BYTE* orientation, Vector3 up)>(0x65D630);
bool g_turningFree = false;  // the heading step found him turning to where he moves this frame
// (Backing up, S and its diagonals, never turns him here: the facing rule gives him Armageddon's own camera-facing then,
// guerrilla_gear.cpp PlayerFacing, so he backpedals facing the camera's way.)
constexpr float kDegreesToRadians = 0.0174532925f;
int g_turnLogs = 0;

float Wrapped(float angle) {
    while (angle > 3.14159265f) angle -= 6.28318531f;
    while (angle < -3.14159265f) angle += 6.28318531f;
    return angle;
}

void __cdecl MovementStep(BYTE* human) {
    // Only on foot and not held by an action (a swing's, a throw's, a dodge's own facing): the heading step that sets
    // g_turningFree doesn't run in a vehicle, so a seated player is never held back by a stale answer.
    const int* heldBy = human ? reinterpret_cast<const int*>(human + kHeldByAction) : nullptr;
    if (!g_guerrillaMovement || !g_turningFree || !human || human != LocalPlayer() || *reinterpret_cast<const int*>(human + kOnFootState) != 0 ||
        !(heldBy[0] == 1 && heldBy[1] == -1)) {
        g_movementStep(human);
        return;
    }
    const float* forward = reinterpret_cast<const float*>(human + kForward);
    const float before = std::atan2(forward[0], forward[2]);
    g_movementStep(human);
    const float turned = Wrapped(std::atan2(forward[0], forward[2]) - before);
    const float most = g_turnSpeed > 0.0f ? g_turnSpeed * kDegreesToRadians * *kFrameTime : -1.0f;  // 0: the game's own
    if (most < 0.0f || std::fabs(turned) <= most) return;
    const float yaw = before + (turned > 0.0f ? most : -most);
    float* writable = reinterpret_cast<float*>(human + kForward);
    writable[0] = std::sin(yaw);
    writable[1] = 0.0f;
    writable[2] = std::cos(yaw);
    RebuildOrientation(human + kOrientation, nullptr);
    KeepOrientationUp(human + kOrientation, *reinterpret_cast<const Vector3*>(human + kUp));
    if (g_turnLogs < 20) {
        ++g_turnLogs;
        rfa::Log("Turn: the movement step turned him %.0f degrees this frame (facing %.0f); held to %.0f, now facing %.0f (TurnSpeed=%.0f)",
                 turned / kDegreesToRadians, before / kDegreesToRadians, most / kDegreesToRadians,
                 std::atan2(forward[0], forward[2]) / kDegreesToRadians, g_turnSpeed);
    }
}

// ---- The world switch

void FollowWorld(BYTE* player) {
    const bool ours = gear::InGuerrillaWorld();
    if (ours) MakeViews();
    if (static_cast<int>(ours) != g_worldKnown) {
        if (ours) {
            g_autocenterWas = *kAutocenterEnabled;
        } else if (g_worldKnown == 1) {
            *kAutocenterEnabled = g_autocenterWas;
        }
        g_inGuerrillaWorld = ours;
        g_worldKnown = ours;
        if (player && g_applyView) PickView(false);  // the view again, as this world has it
        rfa::Log(ours ? "Camera: Guerrilla's camera in this world (its views and turn speeds; it never swings behind him)"
                      : "Camera: Armageddon's camera in this world");
    }
    if (ours && g_guerrillaMovement) *kAutocenterEnabled = 0;
}

}  // namespace

void movement::Init() {
    ReadSettings();
    g_applyView = reinterpret_cast<ApplyViewFn>(rfa::HookFunction(kApplyView, kApplyViewPrologue, reinterpret_cast<void*>(&ApplyView)));
    g_turnScale = reinterpret_cast<TurnScaleFn>(rfa::HookFunction(kTurnScale, kTurnScalePrologue, reinterpret_cast<void*>(&TurnScale)));
    g_sprintLock = reinterpret_cast<SprintLockFn>(rfa::HookFunction(kSprintLock, kSprintLockPrologue, reinterpret_cast<void*>(&SprintLock)));
    g_dodge = reinterpret_cast<DodgeFn>(rfa::HookFunction(kDodge, kDodgePrologue, reinterpret_cast<void*>(&Dodge)));
    g_movementStep = reinterpret_cast<MovementStepFn>(
        rfa::HookFunction(kMovementStep, kMovementStepPrologue, reinterpret_cast<void*>(&MovementStep)));
    if (!g_applyView || !g_turnScale || !g_sprintLock)
        rfa::Log("Camera: could not wrap the camera's %s; Armageddon's camera everywhere",
                 !g_applyView ? "views" : !g_turnScale ? "turn speed" : "sprint lock");
    else
        rfa::Log("Camera: Guerrilla's views and turn speeds in the Guerrilla worlds (the slower turn while sprinting %s, SprintTurnSlower=)",
                 g_sprintTurnSlower ? "on" : "off");
    if (!g_dodge) rfa::Log("Dodge: could not wrap the dodge; it picks its roll against the camera, Armageddon's way");
    else rfa::Log("Dodge: Armageddon's dodge, its roll chosen against his own facing (running, a forward roll)");
    if (!g_movementStep) rfa::Log("Turn: could not wrap the movement step; he turns at Armageddon's speed");
    else rfa::Log("Turn: turning to where he moves, at most %.0f degrees a second (TurnSpeed=, 0 the game's own)", g_turnSpeed);
    rfa::Log("Combat ready: Guerrilla's timer (fire, throw, powers 15 s; a swing 5 s; a reload only extends it; sprinting ends it)");
}

void movement::Step(BYTE* player, bool hammer) {
    const ULONGLONG now = GetTickCount64();
    ReadSettingsIfChanged(now);
    FollowWorld(player);
    const bool onFoot = *reinterpret_cast<const int*>(player + kOnFootState) == 0;
    const bool sprinting = (*reinterpret_cast<const DWORD*>(player + kPlayerStateFlags) & kSprinting) != 0;
    const int controller = *kLocalController;
    // The heading step runs only while he is on foot: a gap means he was in a vehicle (or a cutscene), which ends it.
    const int clock = *kGameClock;
    const bool wasAway = g_lastStepAt != 0 && clock - g_lastStepAt > kAwayMs;
    g_lastStepAt = clock;
    if (!onFoot || sprinting || wasAway) {
        g_readyUntil = 0;
    } else {
        if (ControlHeld(kPrimaryAttack, controller, 0))
            Ready(clock, hammer ? kSwungMs : kFiredMs, hammer ? "the fire button (primary_attack, a hammer: a swing)" : "the fire button (primary_attack)");
        if (ControlHeld(kAltAttack, controller, 0))
            Ready(clock, hammer ? kSwungMs : kFiredMs, hammer ? "the alternate fire (alt_attack, a hammer: a swing)" : "the alternate fire (alt_attack)");
        if (ControlHeld(kMeleeAttack, controller, 0)) Ready(clock, kSwungMs, "melee (melee_attack)");
        if (ControlHeld(kNanoUse, controller, 0)) Ready(clock, kFiredMs, "a power (nano_use)");
        const bool reload = ControlHeld(kReload, controller, 0);
        if (reload && !g_reloadWasHeld && movement::CombatReady()) Ready(clock, kReloadMs, "a reload");
        g_reloadWasHeld = reload;
    }
    const bool ready = movement::CombatReady();
    InterlockedExchange(&g_readyNow, ready ? 1 : 0);
    if (ready != g_wasReady) {
        g_wasReady = ready;
        if (g_readyLogs < 60) {
            ++g_readyLogs;
            if (ready) rfa::Log("Combat ready: on (%d ms)", g_readyUntil - clock);
            else rfa::Log("Combat ready: off%s", sprinting ? " (sprinting)" : !onFoot || wasAway ? " (not on foot)" : " (its time ran out)");
        }
    }
}

bool movement::CombatReady() { return g_readyUntil != 0 && g_readyUntil - *kGameClock > 0; }

bool movement::GuerrillaRules() { return g_guerrillaMovement; }

void movement::SetTurningFree(bool free) { g_turningFree = free; }

void movement::Menu(const RFAMenu* menu) {
    if (!rfa::menu::Use(menu) || menu->stage != RFA_MENU_BAR) return;
    if (!ImGui::BeginMenu("Guerrilla")) return;
    if (ImGui::BeginMenu("Movement")) {
        bool guerrilla = g_guerrillaMovement;
        if (ImGui::MenuItem("Guerrilla's movement and camera", nullptr, &guerrilla)) {
            g_guerrillaMovement = guerrilla;
            WriteSetting(L"GuerrillaMovement", guerrilla ? L"1" : L"0");
        }
        bool slower = g_sprintTurnSlower;
        if (ImGui::MenuItem("Slower camera turn while sprinting", nullptr, &slower)) {
            g_sprintTurnSlower = slower;
            WriteSetting(L"SprintTurnSlower", slower ? L"1" : L"0");
        }
        float speed = g_turnSpeed;
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::SliderFloat("Turn speed (degrees/s, 0 the game's)", &speed, 0.0f, 1080.0f, "%.0f")) g_turnSpeed = speed;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            wchar_t text[32];
            swprintf_s(text, L"%.0f", g_turnSpeed);
            WriteSetting(L"TurnSpeed", text);
        }
        ImGui::EndMenu();
    }
    ImGui::EndMenu();
}

int GuerrillaGear_PlayerCombatReady() { return guerrilla_gear::Running() && g_readyNow ? 1 : 0; }
