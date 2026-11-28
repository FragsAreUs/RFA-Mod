// What guerrilla_people gives the other parts of rfa_guerrilla.dll (they were its DLL's exports; each is described
// where it is made, too). While the people part isn't running (guerrilla_people=0 under [Mods]), each answers as its
// missing DLL did: nothing there (no markers, no squad, no nav cell, and the calls that tell it something do
// nothing).
#pragma once

// ---- Markers for Guerrilla's minimap (guerrilla_people.cpp, "Markers for Guerrilla's minimap")

// One marker: a picture on a person, or on the vehicle they are in. Markers only in our worlds; the dead and the gone
// are left out.
struct GuerrillaPeopleMarker {
    unsigned long handle;  // the person
    float x, y, z;         // where to draw it: the person, or the vehicle it is in
    const char* icon;      // the picture's name in Guerrilla's minimap_icon_info.xtbl
    int placement;         // 0 plain (inside the zoom radius), 1 sticky (pinned to the rim), 2 closest sticky (only the 3 nearest), 3 a convert's pop
    unsigned long color;   // 0xAARRGGBB, or 0 for the picture's own colour
    int ageMs;             // a convert's pop: ms since it began (0-500); -1 for the others
};

// A squad's map icon (Guerrilla's map_icon: the picture's name and its placement, 0 plain, 1 sticky, 2 closest sticky),
// drawn on each living member; a null or empty picture takes it off.
void GuerrillaPeople_SetSquadMapIcon(unsigned long squad, const char* icon, int placement);

// A person joins (1 ally, 2 escort) or leaves (0) the player's squads: Guerrilla's sticky blue star on them.
void GuerrillaPeople_SetPlayerSquadMember(unsigned long person, int kind);

// A civilian converted by morale: the gold head's pop on them, queued as Guerrilla's (5 at most, 250 ms apart).
void GuerrillaPeople_Converted(unsigned long person);

// The markers to draw now, up to `capacity`; how many were written. Squads' icons and the player's squads first, then
// the converts' pops.
int GuerrillaPeople_MapMarkers(GuerrillaPeopleMarker* out, int capacity);

// ---- Squads, walkers, nav meshes and the safehouses' VIPs

// The guerrilla squad of `size` (Guerrilla's guerilla_squad_1 to _6) for a place: the world build's version of it for
// the zone's district group there (rfg_<group code>_gsq_<n>), or null (no size 5; no group, as in the wastes). The
// name stays valid.
const char* GuerrillaPeople_GuerrillaSquadAt(int size, float x, float z);

// A walker another part takes over (a civilian turned guerrilla by morale): the walkers let it go to the game's AI.
void GuerrillaPeople_LeaveToGame(unsigned long person);

// For guerrilla_campaign's reinforcements (Guerrilla's build_cell_info): an open nav cell whose centroid is within
// `within` metres of (x, y, z), on the people's mesh or (vehicles 1) the vehicles'; 1 and its centroid in out[3], or 0.
int GuerrillaPeople_OpenNavCell(float x, float y, float z, float within, int vehicles, float* out);

// For guerrilla_campaign's reinforcements (Guerrilla's pick_desired_reinforcement_group): how far (x, y, z) is from the
// nearest border edge of the loaded people's nav mesh, in metres; -1 when none is loaded.
float GuerrillaPeople_NavMeshDistance(float x, float y, float z);

// Guerrilla's disable_safehouse_vip (its scripts' action): a VIP character (by its name: Carmen, Jorge, Kyle) left out
// of the safehouses' choice (disable non-zero) or let back in. For the campaign's scripts.
void GuerrillaPeople_DisableSafehouseVip(const char* character, int disable);

// A squad sent out from its post: its leash is taken off, and with it the refusal of ways out of a guard post's box.
void GuerrillaPeople_ReleaseLeash(unsigned long squadHandle);

// A guard post made at run time (a roadblock's): its guard nodes, 8 numbers each (x y z, the facing's x and z, the scan's
// left and right in degrees, the group), kept by the maker's key; a squad the maker made guards it (by its handle); the
// post taken away (its guards let go).
void GuerrillaPeople_AddGuardPost(unsigned long key, const float* nodes, int count);
void GuerrillaPeople_GuardPostSquad(unsigned long squad, unsigned long key);
void GuerrillaPeople_RemoveGuardPost(unsigned long key);

// ---- Squad levels (squad_levels.cpp)

// For guerrilla_campaign: a squad it made (by its handle) follows that progression set ("Reinforcement EDF" for the
// EDF's reinforcements), whatever its squad definition; null or "" takes it off.
void GuerrillaPeople_SquadSet(unsigned squad, const char* set);

// The same for every squad made until it's called again with null or "" (for a squad whose members are made before
// its maker has its handle).
void GuerrillaPeople_NextSquadsSet(const char* set);

// ---- One person at a time, for the campaign's activities (hostages.cpp): a house arrest's hostages, its body, its guards

// Whether a character (its name in the game's characters: Torvald) is loaded, so a person of it can be made now.
int GuerrillaPeople_CharacterLoaded(const char* character);
// A person of a loaded character with no squad, at op (x y z, then the turn: right, up, forward), on a team (-1: its
// own); its handle, or 0xFFFFFFFF when none was made (not loaded, not a character).
unsigned long GuerrillaPeople_MakePerson(const char* character, const float* op, int team);
// A person taken away now.
void GuerrillaPeople_RemovePerson(unsigned long person);
// A living person's team (Armageddon's set_team: the AI is told too).
void GuerrillaPeople_SetTeam(unsigned long person, int team);
// A living person's most hit points times factor, and full (a hostage's x 2.5).
void GuerrillaPeople_SetHealthShare(unsigned long person, float factor);
// A person tied up (1: kneeling, hands tied, held there) or let up (0).
void GuerrillaPeople_TieUp(unsigned long person, int tied);
// The informant's intro (Guerrilla's AI_SB_ACTIVITY_INTRO: custom_activity_intro_action): the person turns to target
// and plays the animation action (by its name); 1 when it runs.
int GuerrillaPeople_ActivityIntro(unsigned long person, unsigned long target, const char* animation);
// Whether the intro still runs (the AI's behaviour is the intro's), and the intro stopped.
int GuerrillaPeople_ActivityIntroRunning(unsigned long person);
void GuerrillaPeople_ActivityIntroStop(unsigned long person);
// The player's own one-off action by its name (Guerrilla's "free prisoner"), his weapon away while it plays.
void GuerrillaPeople_PlayerAction(const char* action);
// Whether a person was made by one of these squad nodes (human +0x1590), any of their living people fights target (its
// combat target), and the squads their living people are in (up to most; how many written).
int GuerrillaPeople_FromNodes(unsigned long person, const unsigned* nodes, int count);
int GuerrillaPeople_FromNodesFighting(const unsigned* nodes, int count, unsigned long target);
int GuerrillaPeople_SquadsFromNodes(const unsigned* nodes, int count, unsigned* squads, int most);

// ---- Followers (followers.cpp): Guerrilla's escort squad, at most 4

// A person follows the player (on foot, into free seats of his vehicle); intoSafehouse: it walks into a safehouse he
// stands in and is then delivered. 1 added (or following already), 0 not (four follow, or it's dead or gone).
int GuerrillaPeople_FollowerAdd(unsigned long person, int intoSafehouse);
void GuerrillaPeople_FollowerRemove(unsigned long person);
// A person's state as a follower: not one, on foot, riding (or getting in), delivered (walked into a safehouse; it
// stays so for 20 s).
enum { kFollowerNone = 0, kFollowerOnFoot = 1, kFollowerRiding = 2, kFollowerDelivered = 3 };
int GuerrillaPeople_FollowerState(unsigned long person);
// 1 when the player's vehicle has fewer seats than his living followers and him (Guerrilla's FIND A LARGER VEHICLE).
int GuerrillaPeople_FollowerSeatsShort();
// For guerrilla_campaign's vehicle rails: 1 when every living follower sits in that vehicle (or none follow).
int GuerrillaPeople_FollowersAboard(unsigned long vehicleHandle);

// ---- Step 12c (the voices session): restricted-area warnings and friendly fire's lines

// For guerrilla_campaign's undercover rule (confront.cpp): whether the EDF take the player inside a restricted area for
// hostile now: in a vehicle at once, on foot once Guerrilla's warnings (ext_res_warn1, then ext_res_warn2) have run
// out; true while guerrilla_people isn't running, so the rule stays as it was.
bool GuerrillaPeople_IntruderHostile();

// For guerrilla_campaign's damage feed (voices.cpp): a person hit by another (any team; the player counts), so that
// Guerrilla's friendly-fire lines (com_ally_fire_take_hit, _make_hit, _spot) and its congratulations know who did it.
void GuerrillaPeople_HumanHit(const void* victim, const void* attacker);
