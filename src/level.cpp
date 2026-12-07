#include "level.h"
#include "vfs.h"

namespace level {
static std::vector<Weather> g_weathers;

bool loadWeatherList() {
    std::string t; if (!vfs::readText("lists\\weather.txt", t)) return false;
    Tokenizer tk(t);
    while (!tk.eof()) {
        std::string k = lower(tk.next());
        if (k != "weather") continue;
        Weather w; w.name = lower(tk.next());
        while (!tk.eof()) {
            std::string key = lower(tk.next());
            if (key == "weatherend") break;
            if (key == "lightningstrength") w.lightning = tk.nextFloat();
            else if (key == "rainstrength") w.rain = tk.nextFloat();
            else if (key == "sunstrength") w.sun = tk.nextFloat();
            else if (key == "ambientcolor") w.ambient = tk.nextVec();
            else if (key == "directcolor") w.direct = tk.nextVec();
            else if (key == "ambientpart") w.ambientPart = tk.nextFloat();
            else if (key == "fogcolor") w.fogColor = tk.nextVec();
            else if (key == "fogstartdistance") w.fogStart = tk.nextFloat();
            else if (key == "fogenddistance") w.fogEnd = tk.nextFloat();
            else if (key == "heaventexture") w.heavenTexture = lower(tk.next());
            else if (key == "heavenfogcolor") w.heavenFogColor = tk.nextVec();
            else if (key == "heavenfogstartdistance") w.heavenFogStart = tk.nextFloat();
            else if (key == "heavenscale") w.heavenScale = tk.nextFloat();
            else if (key == "suntexture") w.sunTexture = lower(tk.next());
            else if (key == "seatile") w.seaTile = lower(tk.next());
            else if (key == "lensflare") w.lensFlare = true;
            else if (key == "stars") w.stars = true;
            else w.extra.push_back({key, tk.restOfLine()});
        }
        g_weathers.push_back(w);
    }
    logf("weather: %zu presets", g_weathers.size());
    return true;
}
const Weather* weather(const std::string& name) {
    for (auto& w : g_weathers) if (w.name == lower(name)) return &w;
    return g_weathers.empty() ? nullptr : &g_weathers[0];
}

bool loadLevel(const std::string& path, LevelDef& L) {
    std::string t; if (!vfs::readText(path, t)) { logf("Couldn't load level %s", path.c_str()); return false; }
    L = LevelDef(); L.file = path;
    Tokenizer tk(t);
    while (!tk.eof()) {
        std::string k = lower(tk.next());
        if (k == "levelname") L.name = tk.next();
        else if (k == "scriptfile") L.scriptFile = tk.next();
        else if (k == "startweather") L.startWeather = tk.next();
        else if (k == "briefing") L.briefing = tk.next();
        else if (k == "objective") L.objectives.push_back(tk.next());
        else if (k == "mapname") L.mapName = tk.next();
        else if (k == "levelpar") L.par = tk.nextInt();
        else if (k == "tile") { LevelDef::Tile ti; ti.name = tk.next(); ti.x = tk.nextInt(); ti.z = tk.nextInt(); L.tiles.push_back(ti); }
        else if (k == "detailtexture") { tk.next(); tk.next(); tk.next(); tk.next(); }
    }
    return true;
}

const std::vector<std::string>& campaign() {
    static std::vector<std::string> c;
    if (c.empty()) {
        int lv = 1;
        for (int theme = 1; theme <= 5; theme++) {
            for (int i = 0; i < 5; i++) c.push_back("levels\\level" + std::to_string(lv++) + ".lev");
            c.push_back("levels\\boss" + std::to_string(theme) + ".lev");
        }
    }
    return c;
}
}
