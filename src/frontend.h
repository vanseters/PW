#pragma once
#include "common.h"

struct Settings {
    int keys[14] = {38, 40, 37, 39, 65, 90, 16, 18, 81, 87, 49, 50, 51, 52}; // CONFIGS\KEYS.DAT order
    float musicVol = 1, sfxVol = 1, speechVol = 1;
    int difficulty = 1, detail = 6, themesUnlocked = 1;
    int hiscores[5] = {100, 200, 300, 400, 500};
    bool fullscreen = false; bool invertMouse = false;
    void load(); void save();
};
extern Settings g_settings;

// key slot indices into Settings::keys
enum { KEY_UP = 0, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_SPEEDUP, KEY_SPEEDDOWN, KEY_FIRE, KEY_SPECIAL, KEY_CYCLEPRI, KEY_CYCLESEC, KEY_SEL1, KEY_SEL2, KEY_SEL3, KEY_SEL4 };

struct LevelDef;
namespace frontend {
void init();
// Each returns an action code when finished; called once per frame.
enum Action { NONE, START_THEME, QUIT, CONTINUE_GAME, END_GAME, RESUME, ABORT_LEVEL };
Action mainMenu(int& themeOut);
Action pauseMenu();     // in-game ESC menu ("Exit Game Menu")
Action gameOverMenu();
void drawBackground(const std::string& bmp);
void drawLoading(float progress);
bool briefing(const LevelDef& L, bool first);  // returns true when the player pressed ENTER
bool intro();          // plays the intro video; returns true when finished
void resetMenus();
}
