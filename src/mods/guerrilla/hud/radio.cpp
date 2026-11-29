// Guerrilla's radio box and subtitles on the HUD (step 12c, the voices session).
//
// Guerrilla's hud_ui_process_radio_messages (RM 0x8F4360) fills the data item RadioUpdate each frame with the radio
// message playing (11 values), which its rfg_ui_hud.lua's radio_show takes. Here the same values come from
// guerrilla_voices (GuerrillaVoices_RadioShown: the radio's queue; _SubtitleShown: a subtitled line said in person),
// and our rfg_ui_hud.lua asks for them each frame:
//   rfg_radio() -> visible, header, body, duration, icon, show_msg_txt, show_as_radio, frequency, id
//     (the radio box radio_main; show_as_radio false for a line said in person: radio_subtitle_group). The body is
//     the line's subtitle in plain text (Guerrilla's body_crc looked it up in its string table; ours are in
//     mods\guerrilla_voices\subtitles.txt). Nothing (no values) when there's none to show.
// As Guerrilla: the text shows only with subtitles on, there is no portrait, and a hidden HUD shows no radio box.
// F7 > Guerrilla > Subtitles is Guerrilla's option ([GuerrillaVoices] Subtitles=).
#define RFA_MOD_NAME "guerrilla_hud"
#include "rfa_mod.h"
#include "rfa_guerrilla.h"
#include "rfa_game.h"
#include "imgui.h"
#include "voices/voices_api.h"
#include "campaign/campaign_api.h"
#include "radio.h"

#include <cstdio>

namespace {

using rfa::game::lua_State;

int PushRadio(lua_State* L, const GuerrillaVoicesRadio& r) {
    using namespace rfa::game;
    char frequency[16];
    sprintf_s(frequency, "%d.%d", r.freqHi, r.freqLo);
    // The activity's icon by its picture's name in our documents: the builder packs Guerrilla's pictures as rfg_ + their
    // name (rfg_ui_map_icon_convoy); the campaign gives Guerrilla's (ui_map_icon_convoy). Otherwise radio_header_icon
    // kept its document's own picture (an alert triangle: the user's run, 2026-11-28).
    char icon[80] = {};
    if (r.icon[0]) sprintf_s(icon, "%s%s", _strnicmp(r.icon, "rfg_", 4) == 0 ? "" : "rfg_", r.icon);
    lua_pushboolean(L, 1);
    // No name to show (ACTIVE, plain OFFCAM: Guerrilla shows none): a space, as an empty text_tag leaves the document's
    // own "RADIO" in place.
    lua_pushstring(L, r.header[0] ? r.header : " ");
    lua_pushstring(L, r.text);
    lua_pushnumber(L, r.secondsLeft);
    lua_pushstring(L, icon);
    lua_pushboolean(L, r.textOn && r.text[0] ? 1 : 0);
    lua_pushboolean(L, r.asRadio);
    lua_pushstring(L, frequency);
    lua_pushnumber(L, r.id);
    return 9;
}

// rfg_radio() -> visible, header, body, duration, icon, show_msg_txt, show_as_radio, frequency, id; nothing when none.
// The radio box first; else a subtitle said in person.
int __cdecl LuaRadio(lua_State* L) {
    GuerrillaVoicesRadio r{};
    if (GuerrillaVoices_RadioShown(&r)) return PushRadio(L, r);
    if (GuerrillaVoices_SubtitleShown(&r)) {
        r.id += 1000000;  // a different number from the radio's
        return PushRadio(L, r);
    }
    return 0;
}

}  // namespace

void radio::RegisterLua(lua_State* L) {
    rfa::game::lua_register(L, "rfg_radio", LuaRadio);
}

// Guerrilla's C++ interface cues that come from a change rather than a screen (step 12d): the alert level changed
// (change_alert_level RM 0x7A4352 / 0x7A435B: Alert_changed, or Alert_changed_to_red at red) and the player's death
// (local_player_is_killed RM 0xA34680: Player_dies). Each HUD update in our world.
void radio::InterfaceFrame() {
    static int lastAlert = -2;
    static bool wasDead = false;
    const int alert = GuerrillaCampaign_Alert(nullptr);
    if (alert >= 0 && lastAlert >= 0 && alert != lastAlert) GuerrillaVoices_Interface(alert >= 3 ? "HUD_ALERT_RED" : "HUD_ALERT_CHANGE");
    lastAlert = alert;
    auto const Player = reinterpret_cast<BYTE*(__cdecl*)()>(0x8B92D0);
    auto const GoneOrDead = reinterpret_cast<bool(__cdecl*)(BYTE* object)>(0x42ADC0);
    BYTE* player = Player();
    const bool dead = player && GoneOrDead(player);
    if (dead && !wasDead) GuerrillaVoices_Interface("HUD_DEATH");
    wasDead = dead;
}

void radio::MenuItem() {
    if (!guerrilla_voices::Running()) return;
    bool on = GuerrillaVoices_Subtitles() != 0;
    if (ImGui::MenuItem("Subtitles", nullptr, &on)) GuerrillaVoices_SetSubtitles(on ? 1 : 0);
}
