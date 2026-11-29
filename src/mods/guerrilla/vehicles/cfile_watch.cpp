// A diagnostic for the rfg world's failed loads (2026-11-28 18:32 and 20:17): who opens one of the game's files
// synchronously while the game has them locked. A part of guerrilla_vehicles.
//
// The game's cf_open (0xC91470, cdecl: the name, the mode, a third, whether asynchronous, the priority) stops at
// "Someone is accessing cfile synchronously, but it is locked!" and "0" and a breakpoint (int 3, which ends the game)
// when its "no reading now" flag (0x290A67D) is set and the open isn't asynchronous; the game sets that flag while it
// streams a level in. Both failed loads ended so, right after post_load, with nothing else in the log. This logs each
// such open (the first 20): the file's name and the call stack as module + offset (CaptureStackBackTrace; the game and
// our DLLs keep frame pointers), so the map files name the caller. It changes nothing: the game's open runs as it
// would, stop included. [GuerrillaVehicles] FileLockWatch=0 turns it off.
#define RFA_MOD_NAME "guerrilla_vehicles"
#include "rfa_mod.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace gv {

namespace {

constexpr DWORD kCfOpen = 0xC91470;
const BYTE kCfOpenPrologue[] = {0x55, 0x8B, 0xEC, 0x0F, 0xB6, 0x05, 0x7D, 0xA6, 0x90, 0x02};  // push ebp / mov ebp,esp / movzx eax,byte ptr [290A67Dh]
using CfOpenFn = void*(__cdecl*)(const char* name, int mode, int third, int asynchronous, int priority);
CfOpenFn g_cfOpen;
const volatile BYTE& g_filesLocked = *reinterpret_cast<const volatile BYTE*>(0x290A67D);
int g_logged = 0;
constexpr int kMostLogged = 20;

// "module+offset" for an address (the exe or one of our DLLs), or the address.
std::string Where(void* address) {
    HMODULE module = nullptr;
    char text[160];
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(address), &module) && module) {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(module, path, MAX_PATH);
        const wchar_t* name = wcsrchr(path, L'\\');
        snprintf(text, sizeof(text), "%ls+%lX", name ? name + 1 : path,
                 static_cast<unsigned long>(reinterpret_cast<BYTE*>(address) - reinterpret_cast<BYTE*>(module)));
    } else {
        snprintf(text, sizeof(text), "%p", address);
    }
    return text;
}

void* __cdecl CfOpen(const char* name, int mode, int third, int asynchronous, int priority) {
    if (g_filesLocked && !(asynchronous & 0xFF) && g_logged < kMostLogged) {
        ++g_logged;
        void* frames[14] = {};
        const USHORT count = CaptureStackBackTrace(1, 14, frames, nullptr);
        std::string stack;
        for (USHORT i = 0; i < count; ++i) stack += (i ? ", " : "") + Where(frames[i]);
        rfa::Log("Files: \"%s\" opened synchronously while the game's files are locked (the game stops on it); called from %s",
                 name ? name : "(no name)", stack.c_str());
    }
    return g_cfOpen(name, mode, third, asynchronous, priority);
}

}  // namespace

void StartFileLockWatch() {
    if (!rfa::IniInt(L"GuerrillaVehicles", L"FileLockWatch", 1)) return;
    if (memcmp(reinterpret_cast<const void*>(kCfOpen), kCfOpenPrologue, sizeof(kCfOpenPrologue)) != 0) {
        rfa::Log("Files: the game's cf_open (0x%08lX) isn't as expected; a locked read isn't logged", kCfOpen);
        return;
    }
    g_cfOpen = reinterpret_cast<CfOpenFn>(rfa::HookFunction(kCfOpen, sizeof(kCfOpenPrologue), reinterpret_cast<void*>(&CfOpen)));
    if (g_cfOpen) rfa::LogDetail("Files: a synchronous read while the game's files are locked is logged with its caller");
}

}  // namespace gv
