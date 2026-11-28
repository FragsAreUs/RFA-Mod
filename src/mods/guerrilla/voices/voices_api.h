// What guerrilla_voices gives the other parts of rfa_guerrilla.dll (they were its DLL's exports; each is described
// where it is made, too). human: the person's object, as the game's object_from_handle gives it. While the voices part
// isn't running (guerrilla_voices=0 under [Mods]), each answers as its missing DLL did: nobody speaks (Play and
// Prepare give 11, no persona; Stop, Playing 0; Persona null; the radio queues nothing and shows nothing).
#pragma once

// ---- People's lines

// Plays one of Guerrilla's lines (rfg_voice_lines.xtbl's name: voc_pain, voc_panic, com_ally_combat_flee, ...) on a
// person, by Guerrilla's rules for it; priority -1 takes the line's own (0-9). Returns voices::Status: 0 played, 1 the
// persona's bank is loading (asked for; try again shortly), 3 the persona hasn't the line, 7 / 8 its local / global
// cooldown runs, 9 its chance said no, 10 the person is saying a line of the same or a higher priority, 11 not one of
// Guerrilla's characters with a free-roam persona, 12 no sound object, 13 the game didn't play it.
// A radio line (flags Guerilla_Radio_*) goes to the radio instead (2D, queued); a subtitled one shows its subtitle.
int GuerrillaVoices_Play(const void* human, const char* line, int priority);

// The same, by a persona given (JORGE riding shotgun, a hostage's colonist persona): the person keeps it from then on.
int GuerrillaVoices_PlayAs(const void* human, const char* persona, const char* line, int priority);

// Gets a person's persona ready (its bank loading), e.g. as they come near: 0 ready, 1 loading, 11 no persona.
int GuerrillaVoices_Prepare(const void* human);

// Stops the line a person is saying: 1 if one was playing.
int GuerrillaVoices_Stop(const void* human);

// Whether a person is saying a line: 1 or 0.
int GuerrillaVoices_Playing(const void* human);

// A person's persona (GMM01, ETM03, ...), or null if they have none (yet: it is taken at their first call).
const char* GuerrillaVoices_Persona(const void* human);

// ---- The radio (Guerrilla's dialogue_manager_start_dialogue / _add_line with RADIO priority, step 12c)

// Queues a radio line spoken by a persona (OFFCAM, ACTIVE, PCM01, DRIVER, TIMED, JORGE, DAN: case doesn't matter),
// with the HUD's icon for it (the activity's minimap picture, e.g. "ui_map_icon_convoy"; null for none): played after
// those queued before it, with its squelch. Returns its id (1 and up), or 0 if the persona hasn't the line or the
// radio's 16 messages are in use. Each activity line plays once: the caller says each once.
int GuerrillaVoices_Radio(const char* line, const char* persona, const char* icon);

// Queues a line to follow another (an id from _Radio or _RadioAfter) delayMs after it ends: a reply (every activity
// uses 500 ms). If that one has ended, it plays after what is queued, after the delay. Returns its id, or 0.
int GuerrillaVoices_RadioAfter(const char* line, const char* persona, int after, int delayMs);

// Plays a persona's line at the player with no radio box (demolitions master's DAN line on its briefing screen, as
// Guerrilla's hud_ui_activity_briefing_process plays it): 1 played, 0 not.
int GuerrillaVoices_Say(const char* line, const char* persona);

// Whether a radio message is queued or playing: 1 or 0 (id 0: any).
int GuerrillaVoices_RadioPlaying(int id);

// Takes a queued or playing radio message away, its sound stopped (id 0: all; an activity that ends early).
void GuerrillaVoices_RadioCancel(int id);

// ---- Interface sounds (step 12d)

// Plays one of Guerrilla's interface cues in 2D, its event RFG_<cue> (rfgw_system: HUD_MAP_FULL_OPEN,
// HUD_SAFE_CABINET_OPEN, HUD_POPUP_TOOLTIP, ...; names from Guerrilla's game_audio.xtbl): 1 played, 0 not.
int GuerrillaVoices_Interface(const char* cue);

// ---- For the HUD

// What the HUD shows (Guerrilla's RadioUpdate: radio_show's values), copied out.
struct GuerrillaVoicesRadio {
    int shown;          // 1 while there is one to show
    int id;             // the message's id (a new one: a new message)
    int asRadio;        // 1 the radio box (radio_main), 0 a subtitle said in person (radio_subtitle_group)
    int textOn;         // subtitles on: show the text
    float secondsLeft;  // of the line
    float seconds;      // the line's whole length (0 if not known)
    int freqHi, freqLo; // the frequency, e.g. 248 and 3 for 248.3
    char header[64];    // the speaker's name ("RF COMMANDER"; empty for none)
    char icon[64];      // the activity's icon picture, or empty (the four meters show then)
    char text[1024];    // the line's subtitle, UTF-8 (empty if it has none, or with subtitles off)
};

// The radio message playing now: 1 and out filled, or 0.
int GuerrillaVoices_RadioShown(GuerrillaVoicesRadio* out);

// The subtitle of a line said in person (mode 6: house arrest's hostages, ...): 1 and out filled, or 0.
int GuerrillaVoices_SubtitleShown(GuerrillaVoicesRadio* out);

// ---- Running it

// Each gameplay frame (guerrilla_people's): the radio's queue. The HUD's read runs it if this stops coming.
void GuerrillaVoices_Frame();

// Guerrilla's Subtitles option ([GuerrillaVoices] Subtitles=, F7 > Guerrilla > Subtitles): 1 on.
int GuerrillaVoices_Subtitles();
void GuerrillaVoices_SetSubtitles(int on);
