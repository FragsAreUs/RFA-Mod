// Guerrilla's restricted-area warnings (confront.cpp).
#pragma once

// At start-up: wraps weapon::fire for the warning shot.
void ConfrontInit();

// Each frame on the game's thread: the warnings to an undercover player on foot in an EDF base.
void ConfrontFrame(bool ours);
