#include "frontend.h"
#include "game.h"
#include "platform.h"
#include "vfs.h"
#include "audio.h"
#include "terrain.h"

Settings g_settings;
bool inflateData(const u8* src, size_t n, std::vector<u8>& out);

// ------------------------------------------------------------------ settings (KEYS.DAT is kept byte-compatible)
void Settings::load() {
    std::vector<u8> d;
    std::string up = platform::prefPath();
    if (readFile(joinPath(up, "KEYS.DAT"), d) || vfs::read("configs\\keys.dat", d)) for (size_t i = 0; i < 14 && i < d.size(); i++) keys[i] = d[i];
    if (readFile(joinPath(up, "GameState.DAT"), d) || vfs::read("configs\\gamestate.dat", d)) {
        if (d.size() >= 60) {
            float f[4]; i32 v[11]; memcpy(f, d.data(), 16); memcpy(v, d.data() + 16, 44);
            musicVol = clampf(f[0], 0, 1); sfxVol = clampf(f[1], 0, 1); speechVol = clampf(f[2], 0, 1);
            difficulty = std::max(0, std::min(2, v[0])); themesUnlocked = std::max(1, std::min(5, v[1])); detail = std::max(0, std::min(7, v[2]));
            for (int i = 0; i < 5; i++) hiscores[i] = v[4 + i];
        }
    }
    std::string t; FILE* fp = fopen(joinPath(up, "port.cfg").c_str(), "r");
    if (fp) { char line[256]; while (fgets(line, sizeof line, fp)) { int v; if (sscanf(line, "fullscreen=%d", &v) == 1) fullscreen = v != 0; if (sscanf(line, "invertmouse=%d", &v) == 1) invertMouse = v != 0; } fclose(fp); }
}
void Settings::save() {
    std::string up = platform::prefPath();
    FILE* f = fopen(joinPath(up, "KEYS.DAT").c_str(), "wb");
    if (f) { u8 k[14]; for (int i = 0; i < 14; i++) k[i] = (u8)keys[i]; fwrite(k, 1, 14, f); fclose(f); }
    f = fopen(joinPath(up, "GameState.DAT").c_str(), "wb");
    if (f) {
        float fl[4] = {musicVol, sfxVol, speechVol, 0.666667f};
        i32 v[11] = {difficulty, themesUnlocked, detail, 1, hiscores[0], hiscores[1], hiscores[2], hiscores[3], hiscores[4], 5, 1};
        fwrite(fl, 4, 4, f); fwrite(v, 4, 11, f); fclose(f);
    }
    f = fopen(joinPath(up, "port.cfg").c_str(), "w");
    if (f) { fprintf(f, "fullscreen=%d\ninvertmouse=%d\n", fullscreen ? 1 : 0, invertMouse ? 1 : 0); fclose(f); }
}

namespace frontend {
static std::unordered_map<std::string, Texture*> g_bg;
Texture* bgTex(const std::string& path) {
    auto it = g_bg.find(path); if (it != g_bg.end()) return it->second;
    std::vector<u8> d; Image img; Texture* t = nullptr;
    if (vfs::read(path, d) && decodeImage(path, d, img)) t = render::textureFromImage("$bg:" + path, img, false, true);
    g_bg[path] = t; return t;
}
void drawBackground(const std::string& bmp) {
    Texture* t = bgTex(bmp);
    render::beginFrame(0, 0, 0);
    render::begin2D();
    if (t) render::quad2D(0, 0, 640, 480, t, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_OPAQUE);
    render::end2D();
}

// ------------------------------------------------------------------ menu model (struct @menu+0x824: item count, +0x83c meshes, +0x87c pop)
struct Item { std::string mesh, help; int kind = 0; int* ivalue = nullptr; float* fvalue = nullptr; int key = -1; int target = -1; };
struct Menu { std::string title; std::vector<Item> items; int sel = 0; float pop[16] = {0}; int parent = -1; };
enum { M_MAIN, M_THEME, M_OPTIONS, M_CONTROL, M_PLANE, M_MAINW, M_SPECW, M_GAMEPLAY, M_GRAPHICS, M_SOUND, M_EXIT, M_PAUSE, M_GAMEOVER, M_CREDITS, M_COUNT };
enum { K_SUB = 0, K_ACTION = 1, K_INT = 2, K_VOL = 3, K_KEY = 4 };
static Menu g_menus[M_COUNT];
static int g_cur = M_MAIN;
static bool g_waitKey = false;
static float g_creditsY = 0;

static Item sub(const char* m, const char* help, int target) { Item i; i.mesh = m; i.help = help; i.kind = K_SUB; i.target = target; return i; }
static Item act(const char* m, const char* help, int code) { Item i; i.mesh = m; i.help = help; i.kind = K_ACTION; i.target = code; return i; }

void init() {
    Menu& mm = g_menus[M_MAIN]; mm.title = "Main Menu";
    mm.items = {sub("fe_startg", "Start a new game or continue an old", M_THEME), act("fe_multipla", "Multiplayer game", 100),
                sub("fe_options", "Configure gameplay, graphics, or sound", M_OPTIONS), sub("fe_credits", "See the people involved in the making of Pacific Warriors", M_CREDITS),
                sub("fe_exitga", "Exit the game", M_EXIT)};
    Menu& th = g_menus[M_THEME]; th.title = "Choose theme"; th.parent = M_MAIN;
    for (int i = 1; i <= 5; i++) { Item it = act(("fe_t" + std::to_string(i)).c_str(), ("Theme " + std::to_string(i)).c_str(), 10 + i); th.items.push_back(it); }
    Menu& op = g_menus[M_OPTIONS]; op.title = "Options Menu"; op.parent = M_MAIN;
    op.items = {sub("fe_control", "Control options", M_CONTROL), sub("fe_gameplay", "Gameplay options", M_GAMEPLAY), sub("fe_graphics", "Graphics options", M_GRAPHICS), sub("fe_sound", "Sound options", M_SOUND)};
    Menu& co = g_menus[M_CONTROL]; co.title = "Control Options Menu"; co.parent = M_OPTIONS;
    co.items = {sub("fe_control", "Plane Controls", M_PLANE), sub("fe_mainweap", "Main Weapons", M_MAINW), sub("fe_specweap", "Special Weapons", M_SPECW)};
    auto key = [](const char* m, const char* h, int slot) { Item i; i.mesh = m; i.help = h; i.kind = K_KEY; i.key = slot; return i; };
    Menu& pc = g_menus[M_PLANE]; pc.title = "Plane Controls"; pc.parent = M_CONTROL;
    pc.items = {key("fe_up", "Move up", KEY_DOWN), key("fe_down", "Move down", KEY_UP), key("fe_left", "Move left", KEY_LEFT), key("fe_right", "Move right", KEY_RIGHT),
                key("fe_speedup", "Speed up", KEY_SPEEDUP), key("fe_speeddown", "Speed down", KEY_SPEEDDOWN)};
    Menu& mw = g_menus[M_MAINW]; mw.title = "Main Weapons Control Options Menu"; mw.parent = M_CONTROL;
    mw.items = {key("fe_fire", "Fire", KEY_FIRE), key("fe_cyclepri", "Cycle Primary Weapons", KEY_CYCLEPRI), key("fe_cyclesec", "Cycle Secondary Weapons", KEY_CYCLESEC)};
    Menu& sw = g_menus[M_SPECW]; sw.title = "Special Weapons"; sw.parent = M_CONTROL;
    sw.items = {key("fe_fire", "Fire special weapons", KEY_SPECIAL), key("fe_selrock", "Select rocket", KEY_SEL1), key("fe_seltorp", "Select torpedo", KEY_SEL2),
                key("fe_selbomb", "Select pulse bomb", KEY_SEL3), key("fe_selclus", "Select cluster missiles", KEY_SEL4)};
    Menu& gp = g_menus[M_GAMEPLAY]; gp.title = "Gameplay Options Menu"; gp.parent = M_OPTIONS;
    { Item i; i.mesh = "fe_diffic"; i.help = "Difficulty"; i.kind = K_INT; i.ivalue = &g_settings.difficulty; gp.items = {i}; }
    Menu& gr = g_menus[M_GRAPHICS]; gr.title = "Graphics Options Menu"; gr.parent = M_OPTIONS;
    { Item i; i.mesh = "fe_detlevel"; i.help = "Detail Level"; i.kind = K_INT; i.ivalue = &g_settings.detail; gr.items = {i}; }
    Menu& so = g_menus[M_SOUND]; so.title = "Sound Options Menu"; so.parent = M_OPTIONS;
    auto vol = [](const char* m, const char* h, float* v) { Item i; i.mesh = m; i.help = h; i.kind = K_VOL; i.fvalue = v; return i; };
    so.items = {vol("fe_efxvol", "Effects volume", &g_settings.sfxVol), vol("fe_musvol", "Music volume", &g_settings.musicVol), vol("fe_speechv", "Speech volume", &g_settings.speechVol)};
    Menu& ex = g_menus[M_EXIT]; ex.title = "Exit Game Menu"; ex.parent = M_MAIN;
    ex.items = {act("fe_exit", "Exit Pacific Warriors", 1), act("fe_cancel", "Return to the main menu", 2)};
    Menu& pa = g_menus[M_PAUSE]; pa.title = "Exit Game Menu"; pa.parent = -1;
    pa.items = {act("fe_continue", "Continue", 20), act("fe_endgame", "End Game", 21)};
    Menu& go = g_menus[M_GAMEOVER]; go.title = "Game Over Menu"; go.parent = -1;
    go.items = {act("fe_continue", "Continue", 30), act("fe_endgame", "End Game", 31)};
}
void resetMenus() { g_cur = M_MAIN; for (auto& m : g_menus) { m.sel = 0; memset(m.pop, 0, sizeof m.pop); } }

static void applyVolumes() { audio::setVolume(0, g_settings.sfxVol); audio::setVolume(1, g_settings.speechVol); audio::setVolume(2, g_settings.musicVol); }

static void drawMenu3D(Menu& m) {
    render::clearDepth();
    render::setCamera(Vec3(0, 0, 0), Mat3(), 60.f, 1.f, 100.f);
    LightParams lp; lp.ambient = 0.75f; lp.dir = normalize(Vec3(0.3f, 0.5f, 1.f)); render::setLight(lp);
    FogParams fp; fp.enabled = false; render::setFog(fp);
    int n = (int)m.items.size();
    static const float adj[6] = {3.f, 2.25f, 1.5f, 0.75f, 0.f, -1.2f};
    for (int i = 0; i < n; i++) {
        float y = i * 1.5f - 3.f + (n >= 1 && n <= 6 ? adj[n - 1] : 0.f);
        if (i == m.sel) m.pop[i] = std::min(4.f, m.pop[i] + 0.8f); else m.pop[i] *= 0.8f;
        Model* md = models::byName(m.items[i].mesh);
        if (!md || !md->gpu) continue;
        float b = i == m.sel ? 1.f : 0.75f;
        render::drawMesh(*md->gpu, Mat3(), Vec3(0, y, 20.f - m.pop[i]), 1.f, BLEND_OPAQUE, b, b, b, 1, true);
    }
}

static std::string valueText(const Item& it) {
    static const char* diff[3] = {"Rookie", "Veteran", "Ace"};
    if (it.kind == K_INT && it.ivalue == &g_settings.difficulty) return diff[std::max(0, std::min(2, *it.ivalue))];
    if (it.kind == K_INT) return std::to_string(*it.ivalue);
    if (it.kind == K_VOL) { int v = (int)roundf(*it.fvalue * 15.f); return std::string(v, '|') + std::string(15 - v, '.'); }
    if (it.kind == K_KEY) return g_waitKey ? "?" : platform::vkName(g_settings.keys[it.key]);
    return "";
}

static int runMenu(int& themeOut) {
    Menu& m = g_menus[g_cur];
    int n = (int)m.items.size(); int result = 0;
    if (g_waitKey) {
        int k = platform::lastKeyPressed();
        if (k && k != VK_ESCAPE) { g_settings.keys[m.items[m.sel].key] = k; g_waitKey = false; g_settings.save(); audio::playNamed("menu_select"); }
        else if (k == VK_ESCAPE) g_waitKey = false;
    } else {
        if (platform::keyPressed(VK_UP)) { m.sel = (m.sel + n - 1) % n; audio::playNamed("menu_move"); }
        if (platform::keyPressed(VK_DOWN)) { m.sel = (m.sel + 1) % n; audio::playNamed("menu_move"); }
        Item& it = m.items[m.sel];
        int dl = platform::keyPressed(VK_LEFT) ? -1 : platform::keyPressed(VK_RIGHT) ? 1 : 0;
        if (dl && it.kind == K_INT) { int mx = it.ivalue == &g_settings.difficulty ? 2 : 7; *it.ivalue = std::max(0, std::min(mx, *it.ivalue + dl)); g_settings.save(); audio::playNamed("menu_move"); }
        if (dl && it.kind == K_VOL) { *it.fvalue = clampf(*it.fvalue + dl / 15.f, 0, 1); applyVolumes(); g_settings.save(); audio::playNamed("menu_move"); }
        if (platform::keyPressed(VK_RETURN)) {
            audio::playNamed("menu_select");
            if (it.kind == K_SUB) {
                if (it.target == M_CREDITS) { g_creditsY = 480; }
                g_menus[it.target].sel = 0; g_cur = it.target;
            } else if (it.kind == K_KEY) g_waitKey = true;
            else if (it.kind == K_ACTION) {
                if (it.target >= 11 && it.target <= 15) {
                    int t = it.target - 10;
                    if (t <= g_settings.themesUnlocked) { themeOut = t; result = START_THEME; }
                } else if (it.target == 1) result = QUIT;
                else if (it.target == 2) g_cur = M_MAIN;
                else if (it.target == 100) { /* multiplayer (TCP/IP) is not part of this port */ }
                else result = it.target;
            }
        }
        if (platform::keyPressed(VK_ESCAPE) && m.parent >= 0) { g_cur = m.parent; audio::playNamed("menu_move"); }
    }
    return result;
}

static void drawMenuOverlay(Menu& m) {
    render::begin2D();
    Item& it = m.items[m.sel];
    hud::drawTextCentered(320, 463, it.help, 0.85f, 0.85f, 0.85f, 1);
    std::string v = valueText(it);
    if (!v.empty()) hud::drawTextCentered(320, 352, v, 1, 0.85f, 0.4f, 1, 1.5f);
    if (&m == &g_menus[M_THEME]) {
        int t = m.sel + 1;
        Texture* prev = bgTex("bitmaps\\themes\\" + std::to_string(t) + ".bmp");
        if (prev) render::quad2D(420, 165, 200, 150, prev, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_OPAQUE);
        if (t > g_settings.themesUnlocked) hud::drawTextCentered(520, 322, "Still locked!", 1, 0.4f, 0.3f, 1);
    }
    render::end2D();
}

static const char* CREDITS =
    "BEYOND PEARL HARBOR\nPACIFIC WARRIORS\n\n\nProducer\nAllan Kirkeby\n\nGame and level Design\nRune Vendler - Allan Kirkeby\n\nLead programmer\nRune Vendler\n\n"
    "Programmers\nMikkel Stensgaard - Thomas Gjorup\n\nGraphics\nMarek Sikorsky - Jaroslaw Gluszczynski\nWojciech Duras - Marcin Zdrojewski\nAllan Kirkeby - Thorsten Orts\n"
    "Thomas Suurland - Simon Jensen\n\nIntro animation\nThomas Suurland\n\nSound Effects\nAllan Kirkeby\n\nMusic\nThomas Pedersen\n\nManagement\nSven Christensen\n\n"
    "Special Thanks to\nMarc Hartsuiker - Anders N. Jensen\nPeder Herborg - #dk-scene\n\nThanks to\nHenrik Breiner - Lasse Cleveland - Kirsten Frausing\nMikkel Fredborg - Thomas Rued\n\n\n"
    "Copyright 2000 InterActive Vision A/S\nPublished by ValuSoft, Inc.";

Action mainMenu(int& themeOut) {
    applyVolumes();
    if (g_cur == M_CREDITS) {
        drawBackground("bitmaps\\frontend\\credits.bmp");
        render::begin2D(); hud::drawTextCentered(320, g_creditsY, CREDITS, 1, 1, 1, 1); render::end2D();
        g_creditsY -= 0.6f;
        if (platform::keyPressed(VK_ESCAPE) || platform::keyPressed(VK_RETURN) || g_creditsY < -900) g_cur = M_MAIN;
        return NONE;
    }
    drawBackground("bitmaps\\frontend\\newmain.bmp");
    Menu& m = g_menus[g_cur];
    drawMenu3D(m);
    drawMenuOverlay(m);
    int r = runMenu(themeOut);
    if (r == START_THEME) return START_THEME;
    if (r == QUIT) return QUIT;
    return NONE;
}

static Action overlayMenu(int which) {
    Menu& m = g_menus[which];
    drawMenu3D(m); drawMenuOverlay(m);
    int dummy = 0; int saved = g_cur; g_cur = which; int r = runMenu(dummy); g_cur = saved;
    if (r == 20) return RESUME; if (r == 21) return ABORT_LEVEL;
    if (r == 30) return CONTINUE_GAME; if (r == 31) return END_GAME;
    if (which == M_PAUSE && platform::keyPressed(VK_ESCAPE)) return RESUME;
    return NONE;
}
Action pauseMenu() { return overlayMenu(M_PAUSE); }
Action gameOverMenu() { drawBackground("bitmaps\\frontend\\gameover.bmp"); return overlayMenu(M_GAMEOVER); }

void drawLoading(float p) {
    drawBackground("bitmaps\\frontend\\loading.bmp");
    render::begin2D();
    Texture* e = bgTex("bitmaps\\frontend\\barempty.bmp"); Texture* f = bgTex("bitmaps\\frontend\\barfill.bmp");
    float x = 206, y = 400;
    if (e) render::quad2D(x, y, 228, 28, e, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_OPAQUE);
    if (f) render::quad2D(x, y, 228 * clampf(p, 0, 1), 28, f, 0, 0, clampf(p, 0, 1), 1, 1, 1, 1, 1, BLEND_OPAQUE);
    render::end2D();
}

bool briefing(const LevelDef& L, bool) {
    drawBackground("bitmaps\\frontend\\loading.bmp");
    render::begin2D();
    render::fill2D(30, 40, 580, 400, 0.02f, 0.05f, 0.15f, 0.75f);
    Texture* map = L.mapName.empty() ? nullptr : render::texture(L.mapName);
    if (map) render::quad2D(400, 70, 190, 190, map, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_OPAQUE);
    hud::drawText(50, 60, L.briefing, 1, 1, 1, 1);
    float y = 300;
    hud::drawText(50, y, "Objectives:", 1, 0.85f, 0.4f, 1); y += 16;
    for (auto& o : L.objectives) { hud::drawText(60, y, "- " + o, 1, 1, 1, 1); y += 14; }
    hud::drawTextCentered(320, 420, "Press ENTER to start", 1, 1, 1, 0.6f + 0.4f * sinf((float)platform::time() * 4));
    render::end2D();
    return platform::keyPressed(VK_RETURN) || platform::keyPressed(VK_SPACE);
}

// ------------------------------------------------------------------ intro video (intro.pwv produced by the importer from pw.avi)
struct Video {
    FILE* f = nullptr; int w = 0, h = 0, fps = 15, frames = 0, cur = -1; std::vector<long> offs; std::vector<u8> plane, prev;
    Texture* tex = nullptr; double start = 0; std::vector<i16> audio; int arate = 22050;
    bool open(const std::string& path) {
        f = fopen(path.c_str(), "rb"); if (!f) return false;
        char mg[4]; u32 hd[5]; if (fread(mg, 1, 4, f) != 4 || memcmp(mg, "PWV1", 4) || fread(hd, 4, 5, f) != 5) return false;
        w = hd[0]; h = hd[1]; fps = hd[2]; frames = hd[3]; arate = hd[4];
        u32 an; if (fread(&an, 4, 1, f) != 1) return false;
        std::vector<u8> az(an); if (fread(az.data(), 1, an, f) != an) return false;
        std::vector<u8> ar; if (!inflateData(az.data(), az.size(), ar)) return false;
        audio.resize(ar.size() / 2); memcpy(audio.data(), ar.data(), audio.size() * 2);
        for (int i = 0; i < frames; i++) { u32 sz; long o = ftell(f); if (fread(&sz, 4, 1, f) != 1) break; offs.push_back(o); fseek(f, sz, SEEK_CUR); }
        frames = (int)offs.size();
        size_t fs = (size_t)w * h + 2 * (w / 4) * (h / 4); plane.assign(fs, 0); prev.assign(fs, 0);
        Image img; img.w = w; img.h = h; img.rgba.assign((size_t)w * h * 4, 255); tex = render::textureFromImage("$video", img, false, true);
        return true;
    }
    void decode(int i) {
        fseek(f, offs[i], SEEK_SET); u32 sz; if (fread(&sz, 4, 1, f) != 1) return;
        std::vector<u8> z(sz); if (fread(z.data(), 1, sz, f) != sz) return;
        std::vector<u8> raw; if (!inflateData(z.data() + 1, sz - 1, raw) || raw.size() != plane.size()) return;
        bool key = z[0] == 1;
        for (size_t k = 0; k < plane.size(); k++) plane[k] = key ? raw[k] : (u8)(prev[k] + raw[k]);
        prev = plane;
        Image img; img.w = w; img.h = h; img.rgba.resize((size_t)w * h * 4);
        const u8* Y = plane.data(); const u8* U = Y + w * h; const u8* V = U + (w / 4) * (h / 4);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            float yy = (Y[y * w + x] << 1) - 16.f, u = (U[(y / 4) * (w / 4) + x / 4] << 1) - 128.f, v = (V[(y / 4) * (w / 4) + x / 4] << 1) - 128.f;
            u8* q = &img.rgba[((size_t)y * w + x) * 4];
            q[0] = (u8)clampf(1.164f * yy + 1.596f * v, 0, 255); q[1] = (u8)clampf(1.164f * yy - 0.392f * u - 0.813f * v, 0, 255); q[2] = (u8)clampf(1.164f * yy + 2.017f * u, 0, 255); q[3] = 255;
        }
        render::updateTexture(tex, img);
    }
};
static Video* g_video = nullptr; static bool g_videoTried = false;

bool intro() {
    if (!g_videoTried) {
        g_videoTried = true; g_video = new Video();
        std::string p = vfs::resolveLoose("intro.pwv");
        if (p.empty() || !g_video->open(p)) { delete g_video; g_video = nullptr; return true; }
        audio::streamPCM(g_video->audio.data(), g_video->audio.size(), g_video->arate);
        g_video->start = platform::time();
    }
    if (!g_video) return true;
    double t = platform::time() - g_video->start;
    int fr = (int)(t * g_video->fps);
    if (fr >= g_video->frames || platform::keyPressed(VK_ESCAPE) || platform::keyPressed(VK_RETURN) || platform::keyPressed(VK_SPACE)) {
        audio::stopStream(); fclose(g_video->f); delete g_video; g_video = nullptr; return true;
    }
    while (g_video->cur < fr) g_video->decode(++g_video->cur);
    render::beginFrame(0, 0, 0); render::begin2D();
    render::quad2D(0, 0, 640, 480, g_video->tex, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_OPAQUE);
    render::end2D(); render::endFrame();
    return false;
}
}
