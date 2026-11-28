// Red Faction: Guerrilla's people's voices, for the world ported from Guerrilla: each person speaks as one of their
// character's personas, by Guerrilla's rules for each line; and Guerrilla's radio (step 12c): the activities' lines
// spoken over it, queued one at a time with its squelch, shown on the HUD with the speaker's name, the frequency and
// the line's subtitle.
//
// What it plays is the builder's (editor\GuerrillaBuilder.exe, when it builds the world): one bank of every persona
// (rfgv_voices: every free-roam and activity line of each, 3D at the speaker with the line's distances, or 2D for a
// radio line), which the game loads at boot (Armageddon's bank list holds 300 banks at most, so one bank for all;
// guerrilla_world gives Wwise's pool the room), mods\guerrilla_voices\voices.txt (the personas, their lines, the
// lines' rules and flags per persona type, the characters' personas, and each variation of the lines played one by
// one: its length and subtitle key) and mods\guerrilla_voices\subtitles.txt (the subtitles' English text). A bank
// loaded at boot is taken as in (the game's bank manager knows only those it loaded on demand: until 2026-11-27 every
// line waited on it, and nobody spoke); a persona bank loaded on demand is asked for when it is out.
//
// Guerrilla's way (human::play_voice_line, RM 0xA9A8F0, and human_voice_persona::can_play_line_internal, RM 0xA31AF0),
// a line doesn't play when:
// - the speaker's persona hasn't the line (status 3);
// - its Local_Cooldown runs: a timer of the persona's (7);
// - its Global_Cooldown runs: a timer of the line's for every persona of the speaker's type (8);
// - its Play_Chance says no;
// - the speaker is saying a line of the same or a higher priority (a higher one stops the line playing).
// It plays after a delay from its Default_Min_Delay to its Default_Max_Delay, on the speaker's own sound object
// (human +0x1158), so it follows them. Then, by the line's flags (persona_play_voice_line_internal RM 0xA584B0):
// - a radio line (Guerilla_Radio_Far, _Local, _PC_Radio) goes to the radio (mode 5): 2D, queued;
// - a subtitled line said in person (Subtitles, no radio flag) plays at the speaker with its subtitle in the HUD's
//   subtitle group (mode 6);
// - any other plays at the speaker, no text (mode 0).
// A line of a radio or subtitled kind is played one variation at a time (its own event each, RFGV_P_L_N), in turn,
// as Guerrilla's get_next_valid_variation, so the mod knows which plays.
//
// **The radio** (hud_ui_add_radio_message_common RM 0x8E9810, hud_ui_process_radio_messages 0x8F4360, the dialogue
// manager's dialogue_manager_add_line 0xB33290): 16 messages at most, first in first out, one at a time; each is its
// squelch in (HUD_RADIO_START, or SYS_PC_RADIO_START for Mason's own, Guerilla_PC_Radio), the line, its squelch out
// (HUD_RADIO_END; none for Mason's); a line may follow another one a delay after it ends (every activity: 500 ms). The
// squelches are the interface sounds' (RFG_HUD_RADIO_START, ...: step 12d, rfgw_system); without them the line plays
// alone. The header is the persona's name from Guerrilla's 19-row table (Radio_persona_lookup_crc): JORGE → JENKINS
// 374.7, RFC → RF COMMANDER 248.3, ...; OFFCAM's lines show another's name for some lines (DRIVER for area defense's
// starts, ...); ACTIVE, plain OFFCAM and the colonists show none, with a random frequency. Its time is the game's
// (it waits while the game is paused).
//
// For the other mods: GuerrillaVoices_Play, _PlayAs, _Prepare, _Stop, _Playing and _Persona (people); _Radio,
// _RadioAfter, _RadioPlaying and _RadioCancel (the campaign's activities); _RadioShown, _SubtitleShown (the HUD);
// _Frame (people's gameplay frame); _Subtitles, _SetSubtitles (see voices_api.h).
//
// [GuerrillaVoices] in rfa_mods.ini: Enabled= (1; 0 leaves the game alone), Subtitles= (1; 0 hides the lines' text, as
// Guerrilla's option; also in F7 > Guerrilla > Subtitles, guerrilla_hud's), Log= (0; 1 writes each line played or refused).
#define RFA_MOD_NAME "guerrilla_voices"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "voices_api.h"
#include "rfa_game.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace voices {
namespace {

// The game's sounds: 0xB846E0 plays an event on a sound object (with a delay) and gives the playing sound's handle;
// 0xB85110 stops a sound by its handle; 0xB84D20 is 0 once a sound has ended (on our sound engine too: the sizing
// session, 2026-11-27).
using PlaySoundEventFn = int(__cdecl*)(DWORD soundObject, DWORD eventId, DWORD* handle, int unused, int delayMs);
auto const PlaySoundEvent = reinterpret_cast<PlaySoundEventFn>(0xB846E0);
using StopSoundFn = int(__cdecl*)(DWORD* handle);
auto const StopSound = reinterpret_cast<StopSoundFn>(0xB85110);
using SoundGameObjectFn = DWORD(__cdecl*)(DWORD handle);
auto const SoundGameObject = reinterpret_cast<SoundGameObjectFn>(0xB84D20);

// The game's banks, by their Wwise id (audio_banks' wwise_id), as its own personas' are: 0x5396D0 loads one that is
// listed and not loaded; the bank manager (0x1303F48, thiscall 0xB8F3C0) says how one stands.
using BankFn = void(__cdecl*)(DWORD bankId);
auto const LoadBank = reinterpret_cast<BankFn>(0x5396D0);
using BankStateFn = int(__fastcall*)(void* manager, void* unused, DWORD bankId);
auto const BankState = reinterpret_cast<BankStateFn>(0xB8F3C0);
constexpr DWORD kBankManager = 0x1303F48;
constexpr int kBankNotLoaded = 0x64, kBankLoaded = 0x66;  // 0x65 while it loads
// A listed bank's record (0xB8FD80, by its id; null if not listed). Its +0x50 has 0x8000 for a bank loaded at boot
// (audio_banks' load_at_boot True: the table's reader 0xB90450 sets 0x8004). The bank manager knows only the banks it
// loaded on demand (its slots, +0x74), so a boot bank always reads 0x64 there, and 0x5396D0 won't load it
// (0xB92320 refuses 0x8000): it is in from boot, and is never asked for.
using BankRecordFn = const BYTE*(__cdecl*)(DWORD bankId);
auto const BankRecord = reinterpret_cast<BankRecordFn>(0xB8FD80);
constexpr DWORD kRecordFlags = 0x50;
constexpr WORD kLoadedAtBoot = 0x8000;

// A human: its handle (+0x68), its character (human_info +0x4FC, whose name is at +0x24), its sound object (+0x1158).
constexpr DWORD kObjectHandle = 0x68, kHumanInfo = 0x4FC, kInfoName = 0x24, kHumanSoundObject = 0x1158;
// The player (0x8B92D0, as guerrilla_people takes it): the radio's 2D lines play on their sound object.
auto const Player = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
// The game's clock in milliseconds (it stands while the game is paused).
int GameTime() { return *reinterpret_cast<const int*>(0x1121300); }

constexpr ULONGLONG kSpeakerRestMs = 300000;  // a speaker not heard of for this long is forgotten
constexpr size_t kRadioMost = 16;             // Guerrilla's object_pool<radio_message_info,16,1>

bool g_log = false;
bool g_subtitles = true;

std::string Lower(std::string text) {
    for (char& c : text) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return text;
}

// Wwise's id of a name: FNV-1 (32 bits) of its lower-case letters.
DWORD WwiseNameId(const std::string& name) {
    DWORD h = 2166136261u;
    for (char c : name) h = (h * 16777619u) ^ static_cast<BYTE>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return h;
}

// A line's flags (Guerrilla's names joined by ':' in rfg_voice_lines.xtbl).
struct Rule {
    int localMs = 0, globalMs = 0, chance = 100, minDelayMs = 0, maxDelayMs = 0, priority = 3;
    bool radio = false, pcRadio = false, subtitled = false;
};

struct Variation {
    int ms = 0;
    DWORD subtitle = 0;  // its key in subtitles.txt (0 none)
};

struct Persona {
    std::string name, type, bank;
    DWORD bankId = 0;
    bool asked = false;        // its bank asked for (one loaded on demand)
    int atBoot = -1;           // its bank is loaded at boot: 1, 0, or -1 not looked up yet
    ULONGLONG lastUsed = 0;
    std::unordered_map<std::string, int> lines;           // lower-case line → its variations
    std::unordered_set<std::string> byVariation;          // lower-case lines with an event per variation
    std::unordered_map<std::string, std::vector<Variation>> variations;  // of those lines
    std::unordered_map<std::string, int> nextVariation;   // the one to play next, in turn
    std::unordered_map<std::string, ULONGLONG> localUntil;  // lower-case line → when its Local_Cooldown ends
};

struct Speaker {
    int persona = -1;
    DWORD playing = 0;  // the line's sound handle
    int priority = -1;
    std::string line;
    ULONGLONG seen = 0;
};

std::vector<Persona> g_personas;
std::unordered_map<std::string, int> g_personaIndex;               // lower-case persona → index
std::unordered_map<std::string, Rule> g_rules;                     // lower-case "line|type" → rule
std::unordered_map<std::string, ULONGLONG> g_globalUntil;          // lower-case "line|type" → when its Global_Cooldown ends
std::unordered_map<std::string, std::vector<int>> g_characters;    // lower-case character → its personas
std::unordered_map<DWORD, Speaker> g_speakers;                     // by the human's handle
std::unordered_map<DWORD, std::string> g_subtitleText;             // subtitle key → its text (UTF-8)
ULONGLONG g_nextTidy = 0;

void ReadFlags(Rule& r, const std::string& flags) {
    const std::string f = Lower(flags);
    r.pcRadio = f.find("guerilla_pc_radio") != std::string::npos;
    r.radio = r.pcRadio || f.find("guerilla_radio_far") != std::string::npos || f.find("guerilla_radio_local") != std::string::npos;
    r.subtitled = f.find("subtitles") != std::string::npos;
}

bool ReadTable() {
    const std::wstring path = rfa::RootDir() + L"\\mods\\guerrilla_voices\\voices.txt";
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"r") != 0 || !file) return false;
    char text[2048];
    while (fgets(text, sizeof(text), file)) {
        std::vector<std::string> w;
        char* context = nullptr;
        for (char* p = strtok_s(text, " \t\r\n", &context); p; p = strtok_s(nullptr, " \t\r\n", &context)) w.emplace_back(p);
        if (w.empty()) continue;
        if (w[0] == "persona" && w.size() >= 5) {
            Persona p;
            p.name = w[1];
            p.type = w[2];
            p.bank = w[3];
            p.bankId = static_cast<DWORD>(strtoul(w[4].c_str(), nullptr, 10));
            g_personaIndex[Lower(p.name)] = static_cast<int>(g_personas.size());
            g_personas.push_back(std::move(p));
        } else if (w[0] == "has" && w.size() >= 4) {
            auto found = g_personaIndex.find(Lower(w[1]));
            if (found == g_personaIndex.end()) continue;
            Persona& p = g_personas[found->second];
            p.lines[Lower(w[2])] = atoi(w[3].c_str());
            if (w.size() >= 5 && w[4] == "each") p.byVariation.insert(Lower(w[2]));
        } else if (w[0] == "var" && w.size() >= 6) {
            auto found = g_personaIndex.find(Lower(w[1]));
            if (found == g_personaIndex.end()) continue;
            std::vector<Variation>& list = g_personas[found->second].variations[Lower(w[2])];
            const size_t index = static_cast<size_t>(atoi(w[3].c_str()));
            if (list.size() <= index) list.resize(index + 1);
            list[index].ms = atoi(w[4].c_str());
            list[index].subtitle = static_cast<DWORD>(strtoul(w[5].c_str(), nullptr, 16));
        } else if (w[0] == "rule" && w.size() >= 9) {
            Rule r;
            r.localMs = atoi(w[3].c_str());
            r.globalMs = atoi(w[4].c_str());
            r.chance = atoi(w[5].c_str());
            r.minDelayMs = atoi(w[6].c_str());
            r.maxDelayMs = atoi(w[7].c_str());
            r.priority = atoi(w[8].c_str());
            if (w.size() >= 10) ReadFlags(r, w[9]);
            g_rules[Lower(w[1] + "|" + w[2])] = r;
        } else if (w[0] == "character" && w.size() >= 3) {
            std::vector<int>& list = g_characters[Lower(w[1])];
            for (size_t i = 2; i < w.size(); ++i) {
                auto found = g_personaIndex.find(Lower(w[i]));
                if (found != g_personaIndex.end()) list.push_back(found->second);
            }
        }
    }
    fclose(file);
    return !g_personas.empty();
}

// subtitles.txt: KEY (hex), a tab, the text (UTF-8).
void ReadSubtitles() {
    const std::wstring path = rfa::RootDir() + L"\\mods\\guerrilla_voices\\subtitles.txt";
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || !file) return;
    char text[2048];
    while (fgets(text, sizeof(text), file)) {
        char* tab = strchr(text, '\t');
        if (!tab) continue;
        *tab = 0;
        std::string line = tab + 1;
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
        g_subtitleText[static_cast<DWORD>(strtoul(text, nullptr, 16))] = line;
    }
    fclose(file);
}

int StateOf(const Persona& p) { return BankState(reinterpret_cast<void*>(kBankManager), nullptr, p.bankId); }

bool Playing(DWORD handle) { return handle != 0 && SoundGameObject(handle) != 0; }

// Forget the speakers not heard of for a while; at most once every 5 s, from whichever call comes.
void Tidy(ULONGLONG now) {
    if (now < g_nextTidy) return;
    g_nextTidy = now + 5000;
    for (auto it = g_speakers.begin(); it != g_speakers.end();)
        it = now - it->second.seen > kSpeakerRestMs && !Playing(it->second.playing) ? g_speakers.erase(it) : std::next(it);
}

// The speaker for a person (their persona taken once, from their character's list, as Guerrilla takes one at random),
// or null if they aren't one of Guerrilla's characters with a free-roam persona. A persona given (forced >= 0) is
// theirs for good: a story person speaking an activity's lines (Jorge riding shotgun).
Speaker* SpeakerOf(const BYTE* human, ULONGLONG now, int forced = -1) {
    if (!human) return nullptr;
    const DWORD handle = *reinterpret_cast<const DWORD*>(human + kObjectHandle);
    auto found = g_speakers.find(handle);
    if (found != g_speakers.end()) {
        found->second.seen = now;
        if (forced >= 0) found->second.persona = forced;
        return found->second.persona >= 0 ? &found->second : nullptr;
    }
    Speaker s;
    s.seen = now;
    s.persona = forced;
    const BYTE* info = *reinterpret_cast<const BYTE* const*>(human + kHumanInfo);
    const char* character = info ? *reinterpret_cast<const char* const*>(info + kInfoName) : nullptr;
    if (forced < 0 && character) {
        auto list = g_characters.find(Lower(character));
        if (list != g_characters.end() && !list->second.empty())
            s.persona = list->second[(handle * 2654435761u >> 16) % list->second.size()];
    }
    Speaker& kept = g_speakers[handle] = s;
    return kept.persona >= 0 ? &kept : nullptr;
}

// Whether a persona's bank is in; asks for it if not. A bank loaded at boot (rfgv_voices) is in.
bool Ready(Persona& p, ULONGLONG now) {
    p.lastUsed = now;
    if (p.atBoot < 0) {
        const BYTE* record = BankRecord(p.bankId);
        p.atBoot = record && (*reinterpret_cast<const WORD*>(record + kRecordFlags) & kLoadedAtBoot) ? 1 : 0;
        if (!record) RFA_LOG_FIRST(3, "Voices: %s's bank %s isn't in the game's bank list", p.name.c_str(), p.bank.c_str());
        else if (g_log) rfa::LogDetail("Voices: %s's bank %s is %s", p.name.c_str(), p.bank.c_str(),
                                       p.atBoot ? "loaded at boot" : "loaded on demand");
    }
    if (p.atBoot == 1) return true;
    const int state = StateOf(p);
    if (state == kBankLoaded) return true;
    if (state == kBankNotLoaded) {
        LoadBank(p.bankId);
        if (g_log && !p.asked) rfa::LogDetail("Voices: loading %s's bank %s", p.name.c_str(), p.bank.c_str());
        p.asked = true;
    }
    return false;
}

Rule RuleOf(const Persona& p, const std::string& line) {
    const auto found = g_rules.find(Lower(line + "|" + p.type));
    return found != g_rules.end() ? found->second : Rule{};
}

// The event to post for a persona's line, and (for a line played by variation) which variation, in turn.
DWORD EventOf(Persona& p, const std::string& lowerLine, const char* lineName, const Variation** variation) {
    *variation = nullptr;
    if (!p.byVariation.count(lowerLine)) return WwiseNameId("RFGV_" + p.name + "_" + lineName);
    const int count = std::max(1, p.lines[lowerLine]);
    int& next = p.nextVariation[lowerLine];
    const int k = next % count;
    next = (k + 1) % count;
    const std::vector<Variation>& list = p.variations[lowerLine];
    if (static_cast<size_t>(k) < list.size()) *variation = &list[k];
    return WwiseNameId("RFGV_" + p.name + "_" + lineName + "_" + std::to_string(k));
}

const char* SubtitleOf(const Variation* v) {
    if (!v || !v->subtitle) return nullptr;
    auto found = g_subtitleText.find(v->subtitle);
    return found != g_subtitleText.end() ? found->second.c_str() : nullptr;
}

// ---- The radio

// Guerrilla's radio persona table (Radio_persona_lookup_crc, 0x106E790's keys; the names localized by
// ui_hud_fix_up_persona_names): the header shown and the frequency. A persona not here shows no name and a random
// frequency (ACTIVE, plain OFFCAM, the colonists).
struct RadioName { const char* persona; const char* header; int hi, lo; };
constexpr RadioName kRadioNames[] = {
    {"VASHA", "VASHA", 641, 1},   {"CARMEN", "CARMEN", 327, 5},   {"COOT", "COOT", 999, 9},
    {"DAN", "DAN", 145, 7},       {"GALLO", "GALLO", 354, 3},     {"JORGE", "JENKINS", 374, 7},
    {"RFC", "RF COMMANDER", 248, 3}, {"GENERAL", "GENERAL ROTH", 678, 3}, {"ADMIRAL", "ADMIRAL KOBEL", 783, 3},
    {"TECH", "SAMANYA", 269, 1},  {"SAFE", "SAMANYA", 269, 1},    {"TIMED", "SAMANYA", 269, 1},
    {"OFFICER", "OFFICER", 974, 3}, {"BROGA", "BROGA", 741, 9},   {"DRIVER", "KEPLER", 432, 7},
    {"GUNNAR", "GUNNARSEN", 634, 7}, {"COMLINK", "COMLINK", 374, 1}, {"PCM01", "MASON", 427, 5},
};

bool EndsWith(const std::string& text, const char* end) {
    const size_t n = strlen(end);
    return text.size() >= n && text.compare(text.size() - n, n, end) == 0;
}

// Who an OFFCAM line is shown as (persona_play_voice_line_internal's override): area defense's starts as DRIVER,
// riding shotgun's call and intro as JORGE, the capstone and mission lines as RFC, TECH or VASHA.
std::string ShownAs(const std::string& persona, const std::string& line) {
    if (Lower(persona) != "offcam") return persona;
    if ((line.rfind("act_ad_", 0) == 0 && EndsWith(line, "_start")) || line == "mis_agn_leave_warning_driver") return "DRIVER";
    if (line == "act_rs_00a_jorge_call_res" || line == "act_rs_01a_jorge_intro" || line == "act_rs_00a_jorge_start") return "JORGE";
    if (line.find("_rfc") != std::string::npos) return "RFC";
    if (EndsWith(line, "_tech") || line.find("_tech_") != std::string::npos) return "TECH";
    if (EndsWith(line, "_vasha")) return "VASHA";
    return persona;
}

enum class RadioState { Waiting, Intro, Line, Outro, Done };

struct RadioMessage {
    int id = 0;
    int persona = -1;
    std::string line;          // as given
    std::string icon;
    std::string header;
    int freqHi = 0, freqLo = 0;
    int after = 0;             // the message it follows (0 none)
    int delayMs = 0;           // after the one before it ends
    bool pc = false;           // Mason's own (Guerilla_PC_Radio): SYS_PC_RADIO_START in, no squelch out
    RadioState state = RadioState::Waiting;
    int readyAt = 0;           // game time it may start (Waiting)
    int stateUntil = 0;        // game time past which a state ends regardless (its length + 3 s)
    int lineEndsAt = 0;        // game time the line is expected to end (for the time left)
    int lineMs = 0;
    DWORD handle = 0;
    std::string text;
};

std::deque<RadioMessage> g_radio;
int g_nextRadioId = 1;
int g_lastRadioEnd = 0;      // game time the last message ended
int g_lastFrame = -1000000;  // game time of the last Frame
std::unordered_set<int> g_radioEnded;  // ids of messages that ended (for _RadioAfter), kept a while
std::deque<int> g_radioEndedOrder;

// The in-person subtitle (mode 6): its text until a game time.
struct InPerson { std::string text; int until = 0; int id = 0; };
InPerson g_inPerson;

DWORD PostOnPlayer(const std::string& eventName) {
    BYTE* player = Player();
    const DWORD object = player ? *reinterpret_cast<const DWORD*>(player + kHumanSoundObject) : 0;
    if (!object) return 0;
    DWORD handle = 0;
    PlaySoundEvent(object, WwiseNameId(eventName), &handle, 0, 0);
    return handle;
}

void EndRadio(RadioMessage& m, int now) {
    m.state = RadioState::Done;
    g_lastRadioEnd = now;
    g_radioEnded.insert(m.id);
    g_radioEndedOrder.push_back(m.id);
    while (g_radioEndedOrder.size() > 64) {
        g_radioEnded.erase(g_radioEndedOrder.front());
        g_radioEndedOrder.pop_front();
    }
}

int QueueRadio(int persona, const char* lineName, const char* icon, int after, int delayMs) {
    if (persona < 0 || !lineName) return 0;
    Persona& p = g_personas[persona];
    const std::string line = Lower(lineName);
    if (!p.lines.count(line)) {
        RFA_LOG_FIRST(20, "Voices: the radio: %s hasn't the line %s", p.name.c_str(), lineName);
        return 0;
    }
    if (g_radio.size() >= kRadioMost) {
        RFA_LOG_FIRST(10, "Voices: the radio's 16 messages are all in use: %s's %s left out", p.name.c_str(), lineName);
        return 0;
    }
    RadioMessage m;
    m.id = g_nextRadioId++;
    m.persona = persona;
    m.line = lineName;
    m.icon = icon ? icon : "";
    m.after = after;
    m.delayMs = std::max(0, delayMs);
    m.pc = RuleOf(p, lineName).pcRadio;
    const std::string shown = ShownAs(p.name, line);
    m.freqHi = 100 + rand() % 900;  // the Lua's rfg_rand(100,999).rfg_rand(0,9) for a persona without one
    m.freqLo = rand() % 10;
    for (const RadioName& n : kRadioNames)
        if (_stricmp(n.persona, shown.c_str()) == 0) {
            m.header = n.header;
            m.freqHi = n.hi;
            m.freqLo = n.lo;
        }
    // A message following another goes right after it in the queue (Guerrilla's dialogue manager chains it).
    auto at = g_radio.end();
    if (after)
        for (auto it = g_radio.begin(); it != g_radio.end(); ++it)
            if (it->id == after) {
                at = std::next(it);
                while (at != g_radio.end() && at->after == after) ++at;
                break;
            }
    g_radio.insert(at, m);
    if (g_log) rfa::LogDetail("Voices: the radio queues %s's %s (message %d%s)", p.name.c_str(), lineName, m.id,
                              after ? (", after " + std::to_string(after)).c_str() : "");
    return m.id;
}

void RadioFrame(int now) {
    if (g_radio.empty()) return;
    RadioMessage& m = g_radio.front();
    Persona& p = g_personas[m.persona];
    switch (m.state) {
    case RadioState::Waiting:
        if (m.readyAt == 0) m.readyAt = std::max(now, m.after && m.delayMs ? g_lastRadioEnd + m.delayMs : now);
        if (now < m.readyAt) return;
        m.handle = PostOnPlayer(m.pc ? "RFG_SYS_PC_RADIO_START" : "RFG_HUD_RADIO_START");
        m.state = RadioState::Intro;
        m.stateUntil = now + 3000;
        [[fallthrough]];
    case RadioState::Intro: {
        if (Playing(m.handle) && now < m.stateUntil) return;
        const Variation* v = nullptr;
        const std::string line = Lower(m.line);
        const DWORD eventId = EventOf(p, line, m.line.c_str(), &v);
        BYTE* player = Player();
        const DWORD object = player ? *reinterpret_cast<const DWORD*>(player + kHumanSoundObject) : 0;
        m.handle = 0;
        if (object) PlaySoundEvent(object, eventId, &m.handle, 0, 0);
        m.lineMs = v ? v->ms : 3000;
        m.lineEndsAt = now + m.lineMs;
        m.stateUntil = now + m.lineMs + 3000;
        const char* subtitle = SubtitleOf(v);
        m.text = subtitle ? subtitle : "";
        m.state = RadioState::Line;
        if (!m.handle) RFA_LOG_FIRST(10, "Voices: the radio: %s's %s didn't play (the game gave no handle)", p.name.c_str(), m.line.c_str());
        else if (g_log) rfa::LogDetail("Voices: the radio: %s says %s (%d ms%s)", p.name.c_str(), m.line.c_str(), m.lineMs,
                                       m.text.empty() ? ", no subtitle" : "");
        return;
    }
    case RadioState::Line:
        if (Playing(m.handle) && now < m.stateUntil) return;
        m.handle = m.pc ? 0 : PostOnPlayer("RFG_HUD_RADIO_END");
        m.state = RadioState::Outro;
        m.stateUntil = now + 3000;
        m.lineEndsAt = now;
        return;
    case RadioState::Outro:
        if (Playing(m.handle) && now < m.stateUntil) return;
        EndRadio(m, now);
        g_radio.pop_front();
        return;
    case RadioState::Done:
        g_radio.pop_front();
        return;
    }
}

void Frame() {
    const int now = GameTime();
    if (now < g_lastFrame) {  // the clock went back: a new game or a load
        g_radio.clear();
        g_inPerson = {};
        g_lastRadioEnd = 0;
    }
    g_lastFrame = now;
    RadioFrame(now);
}

void SaveSubtitles() {
    WritePrivateProfileStringW(L"GuerrillaVoices", L"Subtitles", g_subtitles ? L"1" : L"0", rfa::IniPath().c_str());
}

}  // namespace

// The statuses of GuerrillaVoices_Play (Guerrilla's play_voice_status where it has one).
enum Status {
    kPlayed = 0,
    kLoading = 1,      // the persona's bank is being loaded (asked for): try again in a moment
    kNoLine = 3,       // the persona hasn't the line
    kLocalCooldown = 7,
    kGlobalCooldown = 8,
    kChance = 9,       // Play_Chance said no
    kBusy = 10,        // saying a line of the same or a higher priority
    kNoPersona = 11,   // not one of Guerrilla's characters with a free-roam persona
    kNoSoundObject = 12,
    kNotPlayed = 13,   // the game didn't play the event
};

int Play(const BYTE* human, const char* lineName, int priority, int forcedPersona = -1) {
    const ULONGLONG now = GetTickCount64();
    Tidy(now);
    Speaker* speaker = SpeakerOf(human, now, forcedPersona);
    if (!speaker || !lineName) return kNoPersona;
    Persona& p = g_personas[speaker->persona];
    const std::string line = Lower(lineName);
    auto has = p.lines.find(line);
    if (has == p.lines.end()) return kNoLine;
    if (!Ready(p, now)) return kLoading;
    const std::string ruleKey = Lower(line + "|" + p.type);
    const auto ruleFound = g_rules.find(ruleKey);
    const Rule rule = ruleFound != g_rules.end() ? ruleFound->second : Rule{};
    const int wanted = priority >= 0 ? priority : rule.priority;
    if (p.localUntil[line] > now) return kLocalCooldown;
    if (g_globalUntil[ruleKey] > now) return kGlobalCooldown;
    if (rule.chance < 100 && rand() % 100 >= rule.chance) return kChance;
    if (rule.radio) {
        // Mode 5: a radio line, though a person "says" it: the radio box, 2D (the line's bank node is 2D).
        if (!QueueRadio(speaker->persona, lineName, nullptr, 0, 0)) return kNotPlayed;
        p.localUntil[line] = now + rule.localMs;
        g_globalUntil[ruleKey] = now + rule.globalMs;
        return kPlayed;
    }
    if (Playing(speaker->playing)) {
        if (wanted <= speaker->priority) return kBusy;
        StopSound(&speaker->playing);  // Guerrilla's human::stop_voice for a line of a higher priority
    }
    const DWORD soundObject = *reinterpret_cast<const DWORD*>(human + kHumanSoundObject);
    if (!soundObject) return kNoSoundObject;
    const int delay = rule.minDelayMs + (rule.maxDelayMs > rule.minDelayMs ? rand() % (rule.maxDelayMs - rule.minDelayMs + 1) : 0);
    const Variation* variation = nullptr;
    const DWORD eventId = EventOf(p, line, lineName, &variation);
    DWORD handle = 0;
    PlaySoundEvent(soundObject, eventId, &handle, 0, delay);
    if (!handle) {
        RFA_LOG_FIRST(5, "Voices: %s's line %s didn't play (the game gave no handle)", p.name.c_str(), lineName);
        return kNotPlayed;
    }
    p.localUntil[line] = now + delay + rule.localMs;
    g_globalUntil[ruleKey] = now + delay + rule.globalMs;
    speaker->playing = handle;
    speaker->priority = wanted;
    speaker->line = line;
    // Mode 6: a subtitled line said in person: its text in the HUD's subtitle group for its length (+0.5 s).
    if (rule.subtitled && g_subtitles)
        if (const char* text = SubtitleOf(variation)) {
            g_inPerson.text = text;
            g_inPerson.until = GameTime() + delay + (variation ? variation->ms : 3000) + 500;
            g_inPerson.id++;
        }
    if (g_log) rfa::LogDetail("Voices: %s says %s (priority %d, in %d ms)", p.name.c_str(), lineName, wanted, delay);
    return kPlayed;
}

int Prepare(const BYTE* human) {
    const ULONGLONG now = GetTickCount64();
    Tidy(now);
    Speaker* speaker = SpeakerOf(human, now);
    if (!speaker) return kNoPersona;
    return Ready(g_personas[speaker->persona], now) ? kPlayed : kLoading;
}

Speaker* Known(const BYTE* human) {
    if (!human) return nullptr;
    auto found = g_speakers.find(*reinterpret_cast<const DWORD*>(human + kObjectHandle));
    return found != g_speakers.end() && found->second.persona >= 0 ? &found->second : nullptr;
}

int PersonaIndex(const char* name) {
    if (!name) return -1;
    auto found = g_personaIndex.find(Lower(name));
    return found != g_personaIndex.end() ? found->second : -1;
}

void Fill(GuerrillaVoicesRadio* out, const char* header, const char* icon, const std::string& text, float left, float whole, int hi, int lo,
          int id, int asRadio) {
    memset(out, 0, sizeof(*out));
    out->shown = 1;
    out->id = id;
    out->asRadio = asRadio;
    out->textOn = g_subtitles ? 1 : 0;
    out->secondsLeft = left;
    out->seconds = whole;
    out->freqHi = hi;
    out->freqLo = lo;
    strncpy_s(out->header, header ? header : "", _TRUNCATE);
    strncpy_s(out->icon, icon ? icon : "", _TRUNCATE);
    if (g_subtitles) strncpy_s(out->text, text.c_str(), _TRUNCATE);
}

}  // namespace voices

void guerrilla_voices::Init() {
    using namespace voices;
    if (!rfa::game::IsSupportedBuild()) {
        rfa::Log("Not the publicbeta build; nothing to do");
        return;
    }
    if (rfa::IniInt(L"GuerrillaVoices", L"Enabled", 1) == 0) {
        rfa::LogDetail("Off (Enabled=0 in [GuerrillaVoices])");
        return;
    }
    g_log = rfa::ReadLogSwitch(L"GuerrillaVoices");
    g_subtitles = rfa::IniInt(L"GuerrillaVoices", L"Subtitles", 1) != 0;
    srand(static_cast<unsigned>(time(nullptr)));
    if (!ReadTable()) {
        rfa::Log("No mods\\guerrilla_voices\\voices.txt (build the world with editor\\GuerrillaBuilder.exe): no voices");
        return;
    }
    ReadSubtitles();
    size_t lines = 0, byVariation = 0;
    for (const Persona& p : g_personas) {
        lines += p.lines.size();
        byVariation += p.byVariation.size();
    }
    rfa::LogDetail("%u personas (%u lines between them, %u played by variation), %u characters, %u rules from voices.txt, %u subtitles "
                   "(%s); their bank loads with the game's at boot",
                   static_cast<unsigned>(g_personas.size()), static_cast<unsigned>(lines), static_cast<unsigned>(byVariation),
                   static_cast<unsigned>(g_characters.size()), static_cast<unsigned>(g_rules.size()),
                   static_cast<unsigned>(g_subtitleText.size()), g_subtitles ? "shown" : "hidden: Subtitles=0");
}

// ---- For the other mods (human: the person's object, as the game's object_from_handle gives it). See voices_api.h.

int GuerrillaVoices_Play(const void* human, const char* line, int priority) {
    if (!guerrilla_voices::Running()) return voices::kNoPersona;
    return voices::Play(static_cast<const BYTE*>(human), line, priority);
}

int GuerrillaVoices_PlayAs(const void* human, const char* persona, const char* line, int priority) {
    if (!guerrilla_voices::Running()) return voices::kNoPersona;
    const int index = voices::PersonaIndex(persona);
    if (index < 0) return voices::kNoPersona;
    return voices::Play(static_cast<const BYTE*>(human), line, priority, index);
}

int GuerrillaVoices_Prepare(const void* human) {
    if (!guerrilla_voices::Running()) return voices::kNoPersona;
    return voices::Prepare(static_cast<const BYTE*>(human));
}

int GuerrillaVoices_Stop(const void* human) {
    if (!guerrilla_voices::Running()) return 0;
    voices::Speaker* s = voices::Known(static_cast<const BYTE*>(human));
    if (!s || !voices::Playing(s->playing)) return 0;
    voices::StopSound(&s->playing);
    s->playing = 0;
    return 1;
}

int GuerrillaVoices_Playing(const void* human) {
    if (!guerrilla_voices::Running()) return 0;
    voices::Speaker* s = voices::Known(static_cast<const BYTE*>(human));
    return s && voices::Playing(s->playing) ? 1 : 0;
}

const char* GuerrillaVoices_Persona(const void* human) {
    if (!guerrilla_voices::Running()) return nullptr;
    voices::Speaker* s = voices::Known(static_cast<const BYTE*>(human));
    return s ? voices::g_personas[s->persona].name.c_str() : nullptr;
}

int GuerrillaVoices_Radio(const char* line, const char* persona, const char* icon) {
    if (!guerrilla_voices::Running()) return 0;
    return voices::QueueRadio(voices::PersonaIndex(persona), line, icon, 0, 0);
}

// 0xB82F00 (cdecl: the event, a place or null, two more): plays an event in 2D on an object of its own (released when
// it ends); 0 when it played.
using PlayEvent2DFn = int(__cdecl*)(DWORD eventId, const void* place, int, int);
auto const PlayEvent2D = reinterpret_cast<PlayEvent2DFn>(0xB82F00);

int GuerrillaVoices_Interface(const char* cue) {
    if (!guerrilla_voices::Running() || !cue || !*cue) return 0;
    const int failed = PlayEvent2D(voices::WwiseNameId(std::string("RFG_") + cue), nullptr, 0, 0);
    if (failed) RFA_LOG_FIRST(10, "Interface sounds: RFG_%s didn't play (its event isn't in a loaded bank?)", cue);
    else if (voices::g_log) rfa::LogDetail("Interface sounds: RFG_%s", cue);
    return failed ? 0 : 1;
}

int GuerrillaVoices_Say(const char* line, const char* persona) {
    if (!guerrilla_voices::Running() || !line) return 0;
    const int index = voices::PersonaIndex(persona);
    if (index < 0) return 0;
    voices::Persona& p = voices::g_personas[index];
    const std::string lower = voices::Lower(line);
    if (!p.lines.count(lower)) {
        RFA_LOG_FIRST(20, "Voices: %s hasn't the line %s", p.name.c_str(), line);
        return 0;
    }
    const voices::Variation* v = nullptr;
    BYTE* player = voices::Player();
    const DWORD object = player ? *reinterpret_cast<const DWORD*>(player + voices::kHumanSoundObject) : 0;
    DWORD handle = 0;
    const DWORD eventId = voices::EventOf(p, lower, line, &v);
    if (object) voices::PlaySoundEvent(object, eventId, &handle, 0, 0);
    if (!handle) RFA_LOG_FIRST(10, "Voices: %s's %s didn't play (the game gave no handle)", p.name.c_str(), line);
    else if (voices::g_log) rfa::LogDetail("Voices: %s says %s at the player", p.name.c_str(), line);
    return handle ? 1 : 0;
}

int GuerrillaVoices_RadioAfter(const char* line, const char* persona, int after, int delayMs) {
    if (!guerrilla_voices::Running()) return 0;
    bool queued = false;
    for (const voices::RadioMessage& m : voices::g_radio) queued = queued || m.id == after;
    // The one it follows has ended (or never was): it follows the queue as it stands, after the delay.
    return voices::QueueRadio(voices::PersonaIndex(persona), line, nullptr, queued || voices::g_radioEnded.count(after) ? after : 0,
                              delayMs);
}

int GuerrillaVoices_RadioPlaying(int id) {
    if (!guerrilla_voices::Running()) return 0;
    for (const voices::RadioMessage& m : voices::g_radio)
        if (id == 0 || m.id == id) return 1;
    return 0;
}

void GuerrillaVoices_RadioCancel(int id) {
    if (!guerrilla_voices::Running()) return;
    const int now = voices::GameTime();
    for (auto it = voices::g_radio.begin(); it != voices::g_radio.end();) {
        if (id != 0 && it->id != id) {
            ++it;
            continue;
        }
        if (voices::Playing(it->handle)) voices::StopSound(&it->handle);
        voices::EndRadio(*it, now);
        it = voices::g_radio.erase(it);
    }
}

int GuerrillaVoices_RadioShown(GuerrillaVoicesRadio* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!guerrilla_voices::Running()) return 0;
    const int now = voices::GameTime();
    if (now - voices::g_lastFrame > 200 || now < voices::g_lastFrame) voices::Frame();  // guerrilla_people's frame isn't running
    if (voices::g_radio.empty()) return 0;
    const voices::RadioMessage& m = voices::g_radio.front();
    if (m.state == voices::RadioState::Waiting || m.state == voices::RadioState::Done) return 0;
    const float left = std::max(0, m.state == voices::RadioState::Line ? m.lineEndsAt - now : 0) / 1000.0f;
    voices::Fill(out, m.header.c_str(), m.icon.c_str(), m.text, left, m.lineMs / 1000.0f, m.freqHi, m.freqLo, m.id, 1);
    return 1;
}

int GuerrillaVoices_SubtitleShown(GuerrillaVoicesRadio* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!guerrilla_voices::Running() || !voices::g_subtitles) return 0;
    const int now = voices::GameTime();
    if (voices::g_inPerson.text.empty() || now >= voices::g_inPerson.until) return 0;
    voices::Fill(out, "", "", voices::g_inPerson.text, (voices::g_inPerson.until - now) / 1000.0f, 0, 0, 0, voices::g_inPerson.id, 0);
    return 1;
}

void GuerrillaVoices_Frame() {
    if (guerrilla_voices::Running()) voices::Frame();
}

int GuerrillaVoices_Subtitles() { return guerrilla_voices::Running() && voices::g_subtitles ? 1 : 0; }

void GuerrillaVoices_SetSubtitles(int on) {
    voices::g_subtitles = on != 0;
    voices::SaveSubtitles();
}
