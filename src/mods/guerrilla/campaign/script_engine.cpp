// Armageddon's action-script engine, and how the mod adds Guerrilla's words to it.
//
// Armageddon still has Guerrilla's script engine (.\scripting\action_script\*.cpp,
// managed_script_group.cpp): each zone it loads reads the zone's scripts, "<zone>*.scriptx" from the
// world's zonescript_<world>.vpp_pc (0x6CC3B0, each file by 0x9164C0). A script names its words
// (actions, events, functions), and the reader looks each up by name in one of three dictionaries:
// singly linked lists of entries {next, definition, word}, one list each, whose heads the game gets
// from 0x9194C0 (actions), 0x919560 (events) and 0x919520 (functions). Every word's entry is a
// static object the game links in at start-up with the entry's constructor (thiscall: entry, word,
// definition): 0x9198C0 for actions, 0x9196A0 for events, 0x919640 for functions. The definition
// gives the callback and the argument list ({five types, count}); when the script is read, each
// argument is checked against the list (0x927B10: the same type, a flag where a number is wanted,
// or a variable where an object or a timer is wanted).
//
// The mod adds a word the same way: its own entry and definition, linked in with the game's own
// constructor, before the first script is read (the mod starts before the game's static objects
// are made, so it waits for the first script). A word Armageddon kept as an empty function (49
// actions, 4 functions), or whose arguments it changed (4 actions and 2 events that take a string
// where Guerrilla's scripts give a voice line), keeps its entry and gets Guerrilla's callback and
// argument list put back into its definition.
//
// Arguments are read through the node's own conversions, its virtual functions: in Armageddon's
// table one slot earlier than in Guerrilla's (Guerrilla's script_node has one more function before
// them). Found in Armageddon's own callbacks: set_vehicle_hitpoints (0x91DE90: object +0x24, number
// as int +0x20), add_time_to_timer (0x91DC80: number +0x1C), debug_console_command (0x91C5A0:
// string +0x14), effect_spawn_at_script_point (0x91D1F0: point +0x30 by hidden result, game
// handle +0x2C, flag +0x18), objective_highlight_remove_list (0x91CB90: object list +0x28, ending
// with 0xFFFFFFFF).
//
// Game handles: the reader (script_node_parse, 0x926750) turns each argument element into a node
// by its tag: a number, a string (also <message>, <tool_tip>, <district>), a flag, an object, ...,
// and game handles of known kinds (<voice_line>, <team>, <vehicle_type>, <mission_objective>, ...),
// each looked up by its system. Guerrilla's reader knows more kinds than Armageddon's, for systems
// Armageddon dropped: <alert_level>, <air_bomb>, <convoy>, <raid_state>, <activity_state>,
// <pa_group>, <music_threshold>, <upgrades>, <vrail_type>, <cont_atttack_type>, <despawn_type>, and
// <destroyed_message> (a string). For a tag it doesn't know Armageddon's reader gives no node, and
// the script fails to load. The mod wraps the reader: tags of kinds the mod knows become game-handle
// nodes it makes itself, as the reader makes its own (from the node pool at 0x253E5BC, 0x928110,
// and the node's constructor for a game handle, 0x927930, which marks it type 23); a
// <destroyed_message> is read as the <message> it is.
//
// Events: the game's event manager (gem_post_event 0x918720, gem_register_for_event 0x9184F0) keeps
// its listeners in a pool with one list per event type: 92 lists (the pool at 0x2527C30; its lists
// at 0x2527C50 + 4 × type run to the pool's items at 0x2527DC0). An <event> in a script listens
// (script_event_evaluate, 0x923E30) for its definition's event type and asks the definition's
// callback whether an event matches the script's arguments. The game's own event types run to 89
// (each event class gives its type from a small function; none gives 90 or 91), so the mod's
// events use 91, and say which of Guerrilla's they are inside.
//
// An action's result (spawn_squad's squad, an air strike's handle, ...) goes to the script's
// <variable> through the game's action result, set with 0x927F10 (Guerrilla's
// scripting_set_action_return_value).
#define RFA_MOD_NAME "guerrilla_campaign"
#include "rfa_mod.h"
#include "script_engine.h"
#include <stdlib.h>
#include <string.h>
#include <array>
#include <bitset>
#include <deque>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace campaign {
bool Playing();  // campaign.h: one of our worlds is being played, the player in it
}

namespace campaign::script {
namespace {

// ---- The game

// The three dictionaries: each function gives the dictionary, whose first field is the head of its
// list of entries.
struct Entry {
    Entry* next;
    void* definition;
    const char* word;
};
using DictionaryFn = Entry** (__cdecl*)();
auto const ActionDictionary = reinterpret_cast<DictionaryFn>(0x9194C0);
auto const EventDictionary = reinterpret_cast<DictionaryFn>(0x919560);
auto const FunctionDictionary = reinterpret_cast<DictionaryFn>(0x919520);

// An entry's constructor (thiscall: the entry, its word, its definition) fills it in and links it
// at the head of its dictionary.
using EntryConstructorFn = Entry*(__fastcall*)(Entry* entry, void* unused, const char* word, void* definition);
auto const MakeActionEntry = reinterpret_cast<EntryConstructorFn>(0x9198C0);
auto const MakeEventEntry = reinterpret_cast<EntryConstructorFn>(0x9196A0);
auto const MakeFunctionEntry = reinterpret_cast<EntryConstructorFn>(0x919640);

// The node's conversions: byte offsets into its table of virtual functions.
constexpr int kAsString = 0x14, kAsBool = 0x18, kAsNumber = 0x1C, kAsInt = 0x20, kAsObject = 0x24,
              kAsObjectList = 0x28, kAsHandle = 0x2C, kAsPoint = 0x30;
template <typename Fn>
Fn Conversion(Node* node, int offset) {
    return reinterpret_cast<Fn>(node->vtable[offset / 4]);
}

// The action result: 0x927F10(value).
using SetResultFn = void(__cdecl*)(unsigned value);
auto const SetResult = reinterpret_cast<SetResultFn>(0x927F10);

// The event manager: gem_post_event(event) tells every listener of the event's type;
// gem_register_for_event(notify) adds a listener (a copy of the notify, which it gives back),
// gem_unregister_for_event(that copy) takes it away.
using PostEventFn = void(__cdecl*)(EventData* event);
auto const PostEvent = reinterpret_cast<PostEventFn>(0x918720);
struct Notify {
    int eventType;
    ListenerFn callback;
    void* data;
};
using RegisterFn = Notify*(__cdecl*)(const Notify* notify);
using UnregisterFn = void(__cdecl*)(Notify* notify);
auto const Register = reinterpret_cast<RegisterFn>(0x9184F0);
auto const Unregister = reinterpret_cast<UnregisterFn>(0x9185C0);

// The script reader: one argument element of a script into a node (cdecl: the element, the script
// being read), null if it can't.
struct XmlElement {
    const char* name;  // its tag
    const void* links[2];
    const char* text;  // what it holds, or null (as the game's xml_get_string, 0xC8F940, reads it)
};
constexpr DWORD kParseNode = 0x926750;
constexpr size_t kParseNodePrologue = 9;  // push ebp / mov ebp,esp / sub esp,148h
using ParseNodeFn = Node*(__cdecl*)(XmlElement* element, void* script);
ParseNodeFn g_parseNode;

// Reading one .scriptx file (cdecl: its name): the mod puts its words in before the first.
constexpr DWORD kLoadScript = 0x9164C0;
constexpr size_t kLoadScriptPrologue = 6;  // push ebp / mov ebp,esp / sub esp,3Ch
using LoadScriptFn = int(__cdecl*)(const char* file);
LoadScriptFn g_loadScript;

// Making a game-handle node as the reader does: a node from its pool (the pool's alloc, thiscall,
// gives the memory), then the game handle's constructor (thiscall: the node, the value).
auto const g_nodePool = reinterpret_cast<void*>(0x253E5BC);
using PoolAllocFn = void*(__fastcall*)(void* pool, void* unused, int category);
using HandleNodeFn = Node*(__fastcall*)(void* memory, void* unused, unsigned value);
auto const AllocNode = reinterpret_cast<PoolAllocFn>(0x928110);
auto const MakeHandleNode = reinterpret_cast<HandleNodeFn>(0x927930);

// ---- The mod

struct HandleKind {
    std::string tag;
    HandleLookup lookup;
};
std::vector<HandleKind> g_handleKinds;

// The words waiting to go in, and the mod's own entries and definitions (they must stay put: the
// game keeps pointers to them).
const Word* g_words;
size_t g_wordCount;
std::once_flag g_installed;  // (zones, and so scripts, may load on a streaming thread)
std::deque<Entry> g_entries;
std::deque<ActionDefinition> g_actions;
std::deque<EventDefinition> g_events;
std::deque<FunctionDefinition> g_functions;
std::deque<ArgList> g_argLists;

// Ours: each of Armageddon's definitions the mod takes over, with Armageddon's and Guerrilla's callback, result (an
// event's: its event type) and argument list, to be swapped by world (ApplyWords). The definitions are the game's and
// stay put; only these fields change.
struct TakenOver {
    void* definition;
    Kind kind;
    void* armageddonCallback;
    void* guerrillaCallback;
    int armageddonResult;
    int guerrillaResult;
    const ArgList* armageddonArgs;
    const ArgList* guerrillaArgs;
};
std::vector<TakenOver> g_takenOver;
bool (*g_guerrillaWorld)() = nullptr;
std::mutex g_applyLock;
int g_applied = -1;  // whose words the taken-over definitions hold: -1 none yet, 0 Armageddon's, 1 Guerrilla's

bool GuerrillaWorld() { return !g_guerrillaWorld || g_guerrillaWorld(); }

Entry* Find(Entry* head, const char* word) {
    for (Entry* entry = head; entry; entry = entry->next)
        if (entry->word && _stricmp(entry->word, word) == 0) return entry;
    return nullptr;
}

// A word the mod doesn't do yet still has to be there, or every script naming it fails to load.
// Its callback says once, in the log, that a script asked for it; one small function per word, so
// the log can name it.
constexpr size_t kMaxWords = 256;
std::bitset<kMaxWords> g_reported;
void ReportNotPorted(size_t index) {
    if (index >= g_wordCount || g_reported[index]) return;
    g_reported[index] = true;
    rfa::Log("A script used %s, which isn't ported yet", g_words[index].name);
}
template <size_t Index>
void __cdecl NotPortedAction(Args) {
    ReportNotPorted(Index);
    if (Index < g_wordCount && g_words[Index].result != Void) SetResult(kNoObject);
}
template <size_t Index>
void __cdecl NotPortedFunction(Variant& value, Variant&, Args) {
    ReportNotPorted(Index);
    value = {};
    if (Index < g_wordCount && (g_words[Index].result == Object || g_words[Index].result == Handle)) value.object = kNoObject;
}
int __cdecl NotPortedEvent(const EventData*, Args) { return kEventIgnored; }
template <size_t... Index>
constexpr auto NotPortedActions(std::index_sequence<Index...>) {
    return std::array<ActionFn, sizeof...(Index)>{&NotPortedAction<Index>...};
}
template <size_t... Index>
constexpr auto NotPortedFunctions(std::index_sequence<Index...>) {
    return std::array<FunctionFn, sizeof...(Index)>{&NotPortedFunction<Index>...};
}
const auto kNotPortedActions = NotPortedActions(std::make_index_sequence<kMaxWords>());
const auto kNotPortedFunctions = NotPortedFunctions(std::make_index_sequence<kMaxWords>());

const ArgList* KeepArgs(const ArgList& args) {
    g_argLists.push_back(args);
    return &g_argLists.back();
}

bool SameArgs(const ArgList* a, const ArgList& b) {
    if (!a || a->count != b.count) return false;
    for (int i = 0; i < abs(b.count) && i < 5; ++i)
        if (a->types[i] != b.types[i]) return false;
    return true;
}

void InstallWords() {
    int added = 0, restored = 0, argsFixed = 0;
    for (size_t i = 0; i < g_wordCount; ++i) {
        const Word& word = g_words[i];
        if (word.kind == Kind::Action) {
            auto callback = word.callback ? reinterpret_cast<ActionFn>(word.callback) : kNotPortedActions[i];
            if (Entry* entry = Find(*ActionDictionary(), word.name)) {
                auto definition = static_cast<ActionDefinition*>(entry->definition);
                TakenOver taken{definition, Kind::Action, reinterpret_cast<void*>(definition->callback), reinterpret_cast<void*>(callback),
                                definition->result, word.result, definition->args, nullptr};
                definition->callback = callback;
                definition->result = word.result;
                if (!SameArgs(definition->args, word.args)) {
                    definition->args = KeepArgs(word.args);
                    ++argsFixed;
                }
                taken.guerrillaArgs = definition->args;
                g_takenOver.push_back(taken);
                ++restored;
            } else {
                g_actions.push_back({callback, KeepArgs(word.args), word.name, "guerrilla", word.result});
                g_entries.push_back({});
                MakeActionEntry(&g_entries.back(), nullptr, word.name, &g_actions.back());
                ++added;
            }
        } else if (word.kind == Kind::Function) {
            auto callback = word.callback ? reinterpret_cast<FunctionFn>(word.callback) : kNotPortedFunctions[i];
            if (Entry* entry = Find(*FunctionDictionary(), word.name)) {
                auto definition = static_cast<FunctionDefinition*>(entry->definition);
                TakenOver taken{definition, Kind::Function, reinterpret_cast<void*>(definition->callback), reinterpret_cast<void*>(callback),
                                definition->result, word.result, definition->args, nullptr};
                definition->callback = callback;
                definition->result = word.result;
                if (!SameArgs(definition->args, word.args)) {
                    definition->args = KeepArgs(word.args);
                    ++argsFixed;
                }
                taken.guerrillaArgs = definition->args;
                g_takenOver.push_back(taken);
                ++restored;
            } else {
                g_functions.push_back({callback, word.result, KeepArgs(word.args), word.name, "guerrilla"});
                g_entries.push_back({});
                MakeFunctionEntry(&g_entries.back(), nullptr, word.name, &g_functions.back());
                ++added;
            }
        } else {
            auto callback = word.callback ? reinterpret_cast<EventFn>(word.callback) : &NotPortedEvent;
            if (Entry* entry = Find(*EventDictionary(), word.name)) {
                // One Armageddon changed (the dialogue events take a string where Guerrilla's
                // scripts give a voice line): it becomes the mod's, told only of the mod's events.
                auto definition = static_cast<EventDefinition*>(entry->definition);
                TakenOver taken{definition, Kind::Event, reinterpret_cast<void*>(definition->callback), reinterpret_cast<void*>(callback),
                                definition->eventType, kModEventType, definition->args, nullptr};
                definition->callback = callback;
                definition->eventType = kModEventType;
                definition->args = KeepArgs(word.args);
                taken.guerrillaArgs = definition->args;
                g_takenOver.push_back(taken);
                ++restored;
                ++argsFixed;
                continue;
            }
            g_events.push_back({callback, kModEventType, KeepArgs(word.args), word.name});
            g_entries.push_back({});
            MakeEventEntry(&g_entries.back(), nullptr, word.name, &g_events.back());
            ++added;
        }
    }
    rfa::LogDetail("Guerrilla's script words: %d added, %d put back to Guerrilla's (%d with Guerrilla's arguments)", added,
             restored, argsFixed);
    // g_applied stays -1: the first ApplyWords puts the set for the world in and says which.
}

// The taken-over definitions to Guerrilla's words (true) or back to Armageddon's (false). The words Guerrilla adds stay
// in the dictionaries either way: Armageddon's scripts don't name them.
void ApplyWords(bool guerrilla) {
    std::lock_guard<std::mutex> lock(g_applyLock);
    const int want = guerrilla ? 1 : 0;
    if (g_applied == want) return;
    for (const TakenOver& taken : g_takenOver) {
        void* callback = guerrilla ? taken.guerrillaCallback : taken.armageddonCallback;
        const int result = guerrilla ? taken.guerrillaResult : taken.armageddonResult;
        const ArgList* args = guerrilla ? taken.guerrillaArgs : taken.armageddonArgs;
        if (taken.kind == Kind::Action) {
            auto definition = static_cast<ActionDefinition*>(taken.definition);
            definition->callback = reinterpret_cast<ActionFn>(callback);
            definition->result = result;
            definition->args = args;
        } else if (taken.kind == Kind::Function) {
            auto definition = static_cast<FunctionDefinition*>(taken.definition);
            definition->callback = reinterpret_cast<FunctionFn>(callback);
            definition->result = result;
            definition->args = args;
        } else {
            auto definition = static_cast<EventDefinition*>(taken.definition);
            definition->callback = reinterpret_cast<EventFn>(callback);
            definition->eventType = result;
            definition->args = args;
        }
    }
    g_applied = want;
    rfa::Log("Script words: %s (%u of Armageddon's words %s)", guerrilla ? "Guerrilla's in this world" : "Armageddon's own in this world",
             static_cast<unsigned>(g_takenOver.size()), guerrilla ? "taken over" : "as Armageddon has them");
}

int __cdecl LoadScript(const char* file) {
    std::call_once(g_installed, &InstallWords);
    ApplyWords(GuerrillaWorld());  // before the file is read: its words' arguments are read with it
    return g_loadScript(file);
}

Node* __cdecl ParseNode(XmlElement* element, void* script) {
    if (element && element->name && GuerrillaWorld()) {
        for (const HandleKind& kind : g_handleKinds) {
            if (_stricmp(element->name, kind.tag.c_str()) != 0) continue;
            const char* name = element->text ? element->text : "";
            const unsigned value = kind.lookup(name);
            if (value == kNoHandle) rfa::LogDetail("Script: no %s named \"%s\"", kind.tag.c_str(), name);
            void* memory = AllocNode(g_nodePool, nullptr, 0);
            return memory ? MakeHandleNode(memory, nullptr, value) : nullptr;
        }
        // Guerrilla's <destroyed_message> is a string, as <message> is: the game's reader makes it
        // one when it is called that for the moment.
        if (_stricmp(element->name, "destroyed_message") == 0) {
            const char* tag = element->name;
            element->name = "message";
            Node* node = g_parseNode(element, script);
            element->name = tag;
            return node;
        }
    }
    return g_parseNode(element, script);
}

}  // namespace

const char* AsString(Node* node) { return Conversion<const char*(__thiscall*)(Node*)>(node, kAsString)(node); }
bool AsBool(Node* node) { return Conversion<bool(__thiscall*)(Node*)>(node, kAsBool)(node); }
float AsNumber(Node* node) { return Conversion<float(__thiscall*)(Node*)>(node, kAsNumber)(node); }
int AsInt(Node* node) { return Conversion<int(__thiscall*)(Node*)>(node, kAsInt)(node); }
unsigned AsObject(Node* node) { return Conversion<unsigned(__thiscall*)(Node*)>(node, kAsObject)(node); }
const unsigned* AsObjectList(Node* node) { return Conversion<const unsigned*(__thiscall*)(Node*)>(node, kAsObjectList)(node); }
unsigned AsHandle(Node* node) { return Conversion<unsigned(__thiscall*)(Node*)>(node, kAsHandle)(node); }
ScriptPoint AsPoint(Node* node) {
    // Returned through a hidden result pointer, after `this`.
    ScriptPoint point{kNoObject, 0};
    Conversion<ScriptPoint*(__thiscall*)(Node*, ScriptPoint*)>(node, kAsPoint)(node, &point);
    return point;
}

void SetActionResult(unsigned value) { SetResult(value); }

void Post(EventData& event) {
    if (!g_words) return;  // the words aren't in ([GuerrillaCampaign] Scripts=0): nothing listens
    event.type = kModEventType;
    event.mark = kModEventMark;
    PostEvent(&event);
}

void* Listen(int eventType, ListenerFn callback, void* data) {
    const Notify notify{eventType, callback, data};
    return Register(&notify);
}

void StopListening(void* listener) {
    if (listener) Unregister(static_cast<Notify*>(listener));
}

void AddHandleKind(const char* tag, HandleLookup lookup) { g_handleKinds.push_back({tag, lookup}); }

void Install(const Word* words, size_t count) {
    if (count > kMaxWords) {
        rfa::Log("Too many script words (%u); only the first %u go in", static_cast<unsigned>(count),
                 static_cast<unsigned>(kMaxWords));
        count = kMaxWords;
    }
    g_words = words;
    g_wordCount = count;
}

// ---- Managed groups (script_engine.h). The script pool (0x25274FC, an object pool with lists): its first in a list
// (0x917780, thiscall: the list), the one after (0x7ACE50, thiscall: a script), a script moved to a list (0x9176D0,
// thiscall: the script, the list; it holds the pool's lock itself, and gives the one after the script in its old
// list). The pool's lock is its first word, held as the game's own loops hold it (0x916000: a guard made by 0x427E50,
// thiscall: the lock, lock now; left by 0x427EB0); script_free_script (0x915990, cdecl) holds it too (it can be
// entered again by the same thread). A script's group handle is its +0x20 (-1 for none).
namespace {
void* const kScriptPool = reinterpret_cast<void*>(0x25274FC);

// The pool's room (2026-11-28 22:03, v0.8.0-beta: the first raid script read stopped the game with "Too many action
// scripts executing at the same time!", action_script.cpp line 699 = 0x2BB in 0x916360, the reader's <script>: the pool
// gave none). Its server is the pool's first word; its free count the word at the server's +0x0E (0x917AC0 takes one
// while it's above 0). A file takes one for each <script> in it, so it's read only when they fit.
int ScriptsFree() {
    const BYTE* server = *reinterpret_cast<BYTE* const*>(kScriptPool);
    return server ? *reinterpret_cast<const WORD*>(server + 0x0E) : 0;
}

// How many <script> a file of ours holds (the world build's, in overrides\build\pc\cache\guerrilla\world\, or at
// the top of the cache from a build before the part folders); -1 if it isn't there.
int ScriptsIn(const char* file) {
    const std::wstring cache = rfa::RootDir() + L"\\overrides\\build\\pc\\cache\\";
    std::wstring name;
    for (const char* c = file; *c; ++c) name += static_cast<wchar_t>(static_cast<unsigned char>(*c));
    for (const wchar_t* folder : {L"guerrilla\\world\\", L""}) {
        std::ifstream in(cache + folder + name, std::ios::binary);
        if (!in) continue;
        std::stringstream text;
        text << in.rdbuf();
        const std::string all = text.str();
        int count = 0;
        for (size_t at = all.find("<script>"); at != std::string::npos; at = all.find("<script>", at + 1)) ++count;
        return count;
    }
    return -1;
}
constexpr int kScriptsUnknown = 16;  // the room asked for a file that isn't ours (its count not known)
constexpr int kRunningList = 0, kFiredList = 1, kGroupList = 2;
constexpr DWORD kScriptGroup = 0x20;
using PoolFirstFn = BYTE*(__fastcall*)(void* pool, void* unused, int list);
using PoolNextFn = BYTE*(__fastcall*)(void* pool, void* unused, BYTE* script);
using PoolMoveFn = BYTE*(__fastcall*)(void* pool, void* unused, BYTE* script, int list);
auto const PoolFirst = reinterpret_cast<PoolFirstFn>(0x917780);
auto const PoolNext = reinterpret_cast<PoolNextFn>(0x7ACE50);
auto const PoolMove = reinterpret_cast<PoolMoveFn>(0x9176D0);
auto const FreeScript = reinterpret_cast<void(__cdecl*)(BYTE* script)>(0x915990);
auto const GroupHandle = reinterpret_cast<int(__cdecl*)(const char* name)>(0x913830);
struct PoolGuard {
    BYTE locked;
    void* lock;
};
using GuardEnterFn = void(__fastcall*)(PoolGuard* guard, void* unused, void* lock, bool now);
using GuardLeaveFn = void(__fastcall*)(PoolGuard* guard, void* unused);
auto const GuardEnter = reinterpret_cast<GuardEnterFn>(0x427E50);
auto const GuardLeave = reinterpret_cast<GuardLeaveFn>(0x427EB0);

// The scripts of a group in a list, gathered under the pool's lock.
std::vector<BYTE*> OfGroup(int list, int group) {
    std::vector<BYTE*> found;
    PoolGuard guard{};
    GuardEnter(&guard, nullptr, *reinterpret_cast<void**>(kScriptPool), true);
    for (BYTE* script = PoolFirst(kScriptPool, nullptr, list); script; script = PoolNext(kScriptPool, nullptr, script))
        if (*reinterpret_cast<const int*>(script + kScriptGroup) == group) found.push_back(script);
    GuardLeave(&guard, nullptr);
    return found;
}
}  // namespace

bool ReaderOn() { return g_loadScript != nullptr; }

// ---- Room for Guerrilla's scripts (the user's standing OK for needed raises; 2026-11-28 22:12 the script pool had 1
// free at the first read, and no raid script fitted)
//
// Armageddon makes its script system's pools for ONE item each (it keeps the system, its missions don't use it), each
// from its static initializer, as the patrols' and squad members' pools are made (guerrilla_people.cpp): the pool set
// up, a memory pool on the buffer inside the pool object (+0x30, 1 x (item + 5) + 5 bytes), its fill for the count, the
// memory pool ended. A <script> past the first stops the game ("Too many action scripts executing at the same time!",
// 0x916360), and so would a node, an event, a function or an action past theirs. The mod makes each on a buffer of its
// own with Guerrilla's count (RM PDB: object_pool<action_script,2048,4>, <script_atom,15360,1>, <script_event,4096,1>,
// <script_function,7168,1>, <script_action,6144,1>; matched by item size: Guerrilla's atom 20, event 32, function 36
// and action 16 bytes are these pools' items), after checking every constructor is the game's. The timers' (64) and
// variables' (512) pools are Guerrilla's counts already.
namespace {
struct ScriptPool {
    DWORD constructor;  // thiscall: the pool (from its static initializer)
    DWORD setUp;        // its first call: the pool set up (thiscall: the pool)
    DWORD fill;         // its fill (thiscall: the pool, the memory pool, the count)
    DWORD itemBytes;
    int ours;           // Guerrilla's count (the game's is 1)
    const char* name;
    BYTE* buffer;
    DWORD bufferBytes;
};
constexpr DWORD ScriptPoolBytes(int count, DWORD item) { return count * (item + 5) + 64; }  // as guerrilla_people's PoolBytes
alignas(16) BYTE g_scriptsBuffer[ScriptPoolBytes(2048, 0x24)];
alignas(16) BYTE g_atomsBuffer[ScriptPoolBytes(15360, 0x14)];
alignas(16) BYTE g_eventsBuffer[ScriptPoolBytes(4096, 0x20)];
alignas(16) BYTE g_functionsBuffer[ScriptPoolBytes(7168, 0x24)];
alignas(16) BYTE g_actionsBuffer[ScriptPoolBytes(6144, 0x10)];
ScriptPool g_scriptPools[] = {
    {0x917FD0, 0x918020, 0x47F530, 0x24, 2048, "scripts", g_scriptsBuffer, sizeof(g_scriptsBuffer)},
    {0x9286D0, 0x71C5D0, 0x9A87B0, 0x14, 15360, "atoms (nodes)", g_atomsBuffer, sizeof(g_atomsBuffer)},
    {0x924290, 0x71C5D0, 0x758220, 0x20, 4096, "events", g_eventsBuffer, sizeof(g_eventsBuffer)},
    {0x924C70, 0x71C5D0, 0x47F530, 0x24, 7168, "functions", g_functionsBuffer, sizeof(g_functionsBuffer)},
    {0x9287B0, 0x71C5D0, 0xA34760, 0x10, 6144, "actions", g_actionsBuffer, sizeof(g_actionsBuffer)},
};
using PoolStepFn = void(__fastcall*)(void* pool, void* unused);
using PoolFillFn = void(__fastcall*)(void* pool, void* unused, void* mempool, int count);
using MempoolMakeFn = void*(__fastcall*)(void* mempool, void* unused, void* buffer, DWORD size, const char* name, int one, int zero);
using MempoolEndFn = void(__fastcall*)(void* mempool, void* unused);
auto const MempoolMake = reinterpret_cast<MempoolMakeFn>(0x428240);
auto const MempoolEnd = reinterpret_cast<MempoolEndFn>(0x427F40);
const char* const kPoolName = reinterpret_cast<const char*>(0xF7101C);  // "object pool", as the game's constructors name it

// Where a call instruction (E8) goes, or 0 if it isn't one.
DWORD CallTarget(DWORD at) {
    if (*reinterpret_cast<const BYTE*>(at) != 0xE8) return 0;
    return at + 5 + static_cast<DWORD>(*reinterpret_cast<const int*>(at + 1));
}

// The constructor as the game's: its set-up call (+0x0C), the memory pool's (+0x26) on (item + 5) + 5 bytes (the push
// at +0x1A), the count 1 (the push at +0x2B), its fill call (+0x34), the memory pool's end (+0x3C).
bool ScriptPoolAsExpected(const ScriptPool& p) {
    const auto byteAt = [](DWORD at) { return *reinterpret_cast<const BYTE*>(at); };
    return CallTarget(p.constructor + 0x0C) == p.setUp && CallTarget(p.constructor + 0x26) == 0x428240 && byteAt(p.constructor + 0x1A) == 0x6A &&
           byteAt(p.constructor + 0x1B) == p.itemBytes + 10 && byteAt(p.constructor + 0x2B) == 0x6A && byteAt(p.constructor + 0x2C) == 1 &&
           CallTarget(p.constructor + 0x34) == p.fill && CallTarget(p.constructor + 0x3C) == 0x427F40;
}

// What the game's constructor does, on the mod's buffer and with Guerrilla's count.
template <size_t I>
void* __fastcall MakeScriptPool(void* pool, void*) {
    const ScriptPool& p = g_scriptPools[I];
    reinterpret_cast<PoolStepFn>(p.setUp)(pool, nullptr);
    alignas(16) BYTE mempool[0x60];  // the game's is 0x58 bytes on its stack
    MempoolMake(mempool, nullptr, p.buffer, p.bufferBytes, kPoolName, 1, 0);
    reinterpret_cast<PoolFillFn>(p.fill)(pool, nullptr, mempool, p.ours);
    MempoolEnd(mempool, nullptr);
    return pool;
}
template <size_t... I>
constexpr std::array<void*, sizeof...(I)> ScriptPoolMakers(std::index_sequence<I...>) {
    return {reinterpret_cast<void*>(&MakeScriptPool<I>)...};
}
}  // namespace

void MakeRoomForScripts() {
    const auto makers = ScriptPoolMakers(std::make_index_sequence<sizeof(g_scriptPools) / sizeof(g_scriptPools[0])>());
    // All or none: a pool of scripts made bigger without its nodes' would only move the stop.
    for (const ScriptPool& p : g_scriptPools)
        if (!ScriptPoolAsExpected(p)) {
            rfa::Log("Scripts: the %s pool's constructor (0x%06lX) isn't as expected; the script pools keep the game's 1 each (a script file may not fit)",
                     p.name, p.constructor);
            return;
        }
    for (size_t i = 0; i < makers.size(); ++i) {
        const ScriptPool& p = g_scriptPools[i];
        if (rfa::ReplaceFunction(p.constructor, makers[i])) rfa::LogDetail("Scripts: the game holds %d %s (its own 1)", p.ours, p.name);
        else rfa::Log("Scripts: couldn't replace the %s pool's constructor; it keeps the game's 1", p.name);
    }
}

bool FilesLocked() { return *reinterpret_cast<const volatile BYTE*>(0x290A67D) != 0; }

// The game's own synchronous read while its files are locked (0x540840, reading gamestart_lvl.txt in play): the lock's
// state (cf_get_lock 0xC96460); if set, off (cf_set_lock 0xC96450, cdecl, a byte); 0xA44EA0 (a counted pause: it tells
// the file system, 0xC91200(0, .., 1)); the open; 0xA44EF0 (its end); the lock back on.
auto const SetFilesLocked = reinterpret_cast<void(__cdecl*)(bool locked)>(0xC96450);
auto const BeginLockedRead = reinterpret_cast<void(__cdecl*)()>(0xA44EA0);
auto const EndLockedRead = reinterpret_cast<void(__cdecl*)()>(0xA44EF0);

bool g_lastLocked = false;  // the last LoadFile read nothing because the files were locked
bool g_lastFull = false;    // ... because the game's script pool hadn't room for its scripts

void SetWorldTest(bool (*guerrillaWorld)()) { g_guerrillaWorld = guerrillaWorld; }

const char* WhyNotRead() {
    if (g_lastLocked) return "not read now: the game's files are locked (a level streaming in)";
    if (g_lastFull) return "not read: the game's script pool has no room for its scripts";
    return ReaderOn() ? "not found or not read (build the world again with GuerrillaBuilder.exe)"
                      : "not read: Guerrilla's script words are off (Scripts=0 under [GuerrillaCampaign] in rfa_mods.ini)";
}

bool LoadFile(const char* file) {
    g_lastLocked = false;
    g_lastFull = false;
    if (!g_loadScript) return false;
    {
        const int free = ScriptsFree(), scripts = ScriptsIn(file);
        RFA_LOG_FIRST(1, "Scripts: the game's script pool has %d free at the first read (%s: %d scripts)", free, file, scripts);
        if (free < (scripts < 0 ? kScriptsUnknown : scripts)) {
            g_lastFull = true;
            RFA_LOG_FIRST(8, "Scripts: %s not read: the game's script pool has %d free, the file %d scripts (a read would stop the game)", file, free,
                          scripts);
            return false;
        }
    }
    if (FilesLocked()) {
        if (!Playing()) {  // a level loading (or none in): no read now
            g_lastLocked = true;
            RFA_LOG_FIRST(8, "Scripts: %s not read now: the game's files are locked while the level loads (a read now would stop the game)", file);
            return false;
        }
        // In play (our frame, on the game's thread): as 0x540840 reads.
        SetFilesLocked(false);
        BeginLockedRead();
        const bool read = LoadScript(file) != 0;
        EndLockedRead();
        SetFilesLocked(true);
        RFA_LOG_DETAIL_FIRST(20, "Scripts: %s %s with the game's files let go for it (as its own read in play, 0x540840)", file, read ? "read" : "not read");
        return read;
    }
    return LoadScript(file) != 0;  // as the game reads it (the words installed first)
}

int ActivateGroup(const char* group) {
    const int handle = GroupHandle(group);
    if (handle == -1) return -1;
    const std::vector<BYTE*> waiting = OfGroup(kGroupList, handle);
    for (BYTE* script : waiting) PoolMove(kScriptPool, nullptr, script, kRunningList);
    return static_cast<int>(waiting.size());
}

int TerminateGroup(const char* group) {
    const int handle = GroupHandle(group);
    if (handle == -1) return -1;
    int freed = 0;
    for (int list : {kRunningList, kFiredList, kGroupList})
        for (BYTE* script : OfGroup(list, handle)) {
            FreeScript(script);
            ++freed;
        }
    return freed;
}

bool HookScriptReader() {
    g_loadScript = reinterpret_cast<LoadScriptFn>(rfa::HookFunction(kLoadScript, kLoadScriptPrologue, reinterpret_cast<void*>(&LoadScript)));
    if (!g_loadScript) return false;
    g_parseNode = reinterpret_cast<ParseNodeFn>(rfa::HookFunction(kParseNode, kParseNodePrologue, reinterpret_cast<void*>(&ParseNode)));
    return g_parseNode != nullptr;
}

}  // namespace campaign::script
