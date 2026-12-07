#pragma once
#include "common.h"

struct Weather {
    std::string name;
    float lightning = 0, rain = 0, sun = 1;
    Vec3 ambient{255, 255, 255}, direct{255, 255, 255}; float ambientPart = 0.8f;
    Vec3 fogColor{192, 192, 192}; float fogStart = 6000, fogEnd = 10000;
    std::string heavenTexture = "sky_day"; Vec3 heavenFogColor{192, 192, 192}; float heavenFogStart = 5000, heavenScale = 5000;
    std::string sunTexture = "sun_day"; std::string seaTile = "sea";
    bool lensFlare = false;
    bool stars = false;
    std::vector<std::pair<std::string, std::string>> extra; // unknown keys preserved
};

struct LevelDef {
    std::string file, name, scriptFile, startWeather, briefing, mapName;
    std::vector<std::string> objectives;
    int par = 0;
    struct Tile { std::string name; int x, z; };
    std::vector<Tile> tiles;
};

namespace level {
bool loadWeatherList();
const Weather* weather(const std::string& name);
bool loadLevel(const std::string& path, LevelDef& out);
// Ordered campaign table from the original executable (@0x4969xx): 5 themes, each 5 levels + boss
const std::vector<std::string>& campaign();
}
