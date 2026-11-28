// Guerrilla's radio box and subtitles on the HUD (radio.cpp, step 12c): what guerrilla_voices plays, handed to our
// rfg_ui_hud.lua as Guerrilla's RadioUpdate data item gave it to its radio_show.
#pragma once

namespace rfa::game { struct lua_State; }

namespace radio {

// Registers rfg_radio() for the HUD's scripts.
void RegisterLua(rfa::game::lua_State* L);

// Each HUD update in our world: the sounds of the alert's changes and the player's death (Guerrilla's C++ cues).
void InterfaceFrame();

// F7 > Guerrilla > Subtitles (Guerrilla's option): an item inside the "Guerrilla" menu, already begun.
void MenuItem();

}  // namespace radio
