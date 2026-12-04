#pragma once

// [graphics] crowd and crowd.fps: how many characters the game gives a model at once (graphics.cpp reads the settings,
// crowd.cpp writes the game's limit).
namespace vanacore::crowd {

struct Settings {
    int limit = 50; // crowd: the most characters with a model at once outside the Mog House; 50 is the game's own
    int fps = 0;    // crowd.fps: a frame rate to hold by showing fewer of them (never over `limit`); 0 off
};

// Each frame, on the game's thread: the game's limit found the first time it's wanted (once FFXiMain.dll is there), and
// kept as `settings` says.
void apply(const Settings& settings);

} // namespace vanacore::crowd
