// People the campaign makes or asks about one at a time (hostages.cpp), run by guerrilla_people.cpp.
#pragma once

// Each frame on the game's thread (from the gameplay update): the tied-up held, the freed let up, the player's action
// ended; `ours` is whether the level is one of our worlds.
void HostagesFrame(bool ours);
// Whether a person is held tied up, or is still getting up from it (the followers wait for it).
bool HostageHeld(unsigned long person);
