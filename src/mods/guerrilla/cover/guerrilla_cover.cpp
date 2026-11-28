// guerrilla_cover: Red Faction: Guerrilla's cover in its world (the cover plan, 2026-11-28; the user's choices: Guerrilla's
// own cover actions in Armageddon's planner, the node list from the world build, Mason's cover with Guerrilla's key).
// [RM, A]
//
// Armageddon deleted Guerrilla's cover: the cover_node class, the cover search and its 26 cover actions (game-notes
// "Cover: research for the port"). This part brings them back in our worlds ([GuerrillaCover] Worlds=):
//   nodes.cpp    the 23,237 nodes from mods\guerrilla_world\cover_nodes.txt, their rules (on/off, holders, deaths,
//                hits, destruction, check_cover_type, stances, firing points)
//   search.cpp   Guerrilla's cover search over the people's walking mesh
// Armageddon's hole code tells it what a blast destroyed: its per-request step (0x5D2EB0, cdecl, the request; +0 its
// rfg_destruction_event: +8 the piece's box from, +0x14 to, +0x20 its axes, +0x44 its place, +0x50 its flags, bit 3
// glass) is Guerrilla's dynamic_hole_request_process_destruction_event, after which Guerrilla's dynamic_hole_requests_
// do_frame (RM 0xB11B4A) called cover_dyn_process_destruction_event; Armageddon dropped that call. Here the part hooks
// the step and gives the event to the nodes first.
// The console's rfg_show_cover says how many nodes there are, held, off, and near the player.
#define RFA_MOD_NAME "guerrilla_cover"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "cover_api.h"
#include "nodes.h"
#include "search.h"
#include <climits>
#include <cstring>
#include <string>
#include <vector>

namespace {

std::vector<std::string> g_worlds;  // [GuerrillaCover] Worlds=

std::vector<std::string> SplitList(const std::wstring& text) {
    std::vector<std::string> names;
    std::string current;
    for (wchar_t c : text) {
        if (c == L',' || c == L' ' || c == L'\t') {
            if (!current.empty()) names.push_back(current);
            current.clear();
        } else {
            current += static_cast<char>(c);
        }
    }
    if (!current.empty()) names.push_back(current);
    return names;
}

// ---- The console's rfg_show_cover (as the campaign's rfg_dm_start: a type-3 command object, 0xC7BD70)
using RegisterCommandFn = void*(__fastcall*)(void* command, void* unused, const char* name, const char* description, int type, void (*handler)());
auto const RegisterCommand = reinterpret_cast<RegisterCommandFn>(0xC7BD70);
auto& g_commandRunning = *reinterpret_cast<int*>(0x28FF1C0);
using ConsolePrintFn = void(__cdecl*)(const char* format, ...);
auto const ConsolePrint = reinterpret_cast<ConsolePrintFn>(0xC7C440);
BYTE g_showCommand[32];
bool g_commandAdded = false;

void ShowCommand() {
    if (!g_commandRunning) return;
    char text[256];
    cover::DescribeNodes(text, sizeof(text));
    ConsolePrint("%s\n", text);
    rfa::LogDetail("%s", text);
}

// ---- The hole code's step (0x5D2EB0): a destroyed piece's box for the nodes first
constexpr DWORD kHoleStep = 0x5D2EB0;
constexpr size_t kHoleStepPrologue = 9;  // push ebp / mov ebp,esp / sub esp,528h
constexpr DWORD kEventBoxFrom = 0x08, kEventBoxTo = 0x14, kEventAxes = 0x20, kEventPlace = 0x44, kEventFlags = 0x50;
constexpr DWORD kEventGlass = 1u << 3;
using HoleStepFn = void(__cdecl*)(BYTE* request);
HoleStepFn g_holeStep = nullptr;

void __cdecl HoleStep(BYTE* request) {
    if (request && GuerrillaCover_InOurWorld()) {
        const BYTE* event = *reinterpret_cast<BYTE* const*>(request);
        if (event && !(*reinterpret_cast<const DWORD*>(event + kEventFlags) & kEventGlass)) {
            cover::DestructionAt(*reinterpret_cast<const cover::V3*>(event + kEventBoxFrom), *reinterpret_cast<const cover::V3*>(event + kEventBoxTo),
                                 *reinterpret_cast<const cover::M3*>(event + kEventAxes), *reinterpret_cast<const cover::V3*>(event + kEventPlace));
        }
    }
    g_holeStep(request);
}

int g_frameTime = INT_MIN;

}  // namespace

bool GuerrillaCover_InOurWorld() {
    if (!guerrilla_cover::Running()) return false;
    const char* world = cover::WorldName();
    for (const std::string& name : g_worlds)
        if (_stricmp(world, name.c_str()) == 0) return true;
    return false;
}

void GuerrillaCover_Frame() {
    if (!GuerrillaCover_InOurWorld()) return;
    const int now = cover::GameTime();
    if (now == g_frameTime) return;
    g_frameTime = now;
    if (!g_commandAdded) {
        g_commandAdded = true;
        RegisterCommand(g_showCommand, nullptr, "rfg_show_cover", "Says how many of Guerrilla's cover nodes there are, held, off, and near you", 3, &ShowCommand);
    }
    cover::NodesFrame();
}

void guerrilla_cover::Init() {
    rfa::ReadLogSwitch(L"GuerrillaCover");
    g_worlds = SplitList(rfa::IniString(L"GuerrillaCover", L"Worlds", L"rfg"));
    cover::StartNodes();
    g_holeStep = reinterpret_cast<HoleStepFn>(rfa::HookFunction(kHoleStep, kHoleStepPrologue, reinterpret_cast<void*>(&HoleStep)));
    if (!g_holeStep) rfa::Log("Cover: couldn't hook the hole code's step (0x%08lX); destroyed pieces leave their cover nodes on", kHoleStep);
}
