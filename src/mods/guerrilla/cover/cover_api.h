// What guerrilla_cover gives the other parts of rfa_guerrilla.dll and its own files. While the part isn't running
// (guerrilla_cover=0 under [Mods]) each answers as if there were no cover.
#pragma once

// Whether the game is in one of the part's worlds ([GuerrillaCover] Worlds=) and the part is running.
bool GuerrillaCover_InOurWorld();
// The part's frame work (a level's start, the dead who held nodes), at most once a game frame; every entry calls it.
void GuerrillaCover_Frame();
