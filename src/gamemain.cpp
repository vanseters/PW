#include "game.h"
#include "frontend.h"
#include "platform.h"
#include "vfs.h"
#include "terrain.h"
#include "audio.h"
#include "image.h"

static std::string findGameDir(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--data") return argv[i + 1];
    std::vector<std::string> cands = {joinPath(platform::prefPath(), "data"), platform::basePath() + "data", platform::basePath() + "../Resources/data", platform::basePath() + "../data", "data", "."};
    for (auto& c : cands) if (fileExists(joinPath(c, "Pw.dat")) || fileExists(joinPath(c, "PW.DAT")) || fileExists(joinPath(c, "pw.dat"))) return c;
    return "";
}

enum State { S_INTRO, S_MENU, S_LOADING, S_BRIEFING, S_PLAY, S_PAUSE, S_GAMEOVER, S_LEVELDONE, S_FINISHED };

struct Game {
    State st = S_INTRO;
    std::unique_ptr<World> world;
    int levelIndex = 0, theme = 1;
    PlayerState carry; bool haveCarry = false;
    double acc = 0, last = 0;
    int doneTimer = 0;
    int shotNo = 0;
    std::string autoShot; int autoFrames = 0; int frameNo = 0;

    void startLevel(int idx) {
        levelIndex = idx;
        theme = idx / 6 + 1;
        frontend::drawLoading(0.05f); platform::swap();
        world = std::make_unique<World>();
        World& w = *world;
        w.levelIndex = idx; w.difficulty = g_settings.difficulty;
        if (haveCarry) { w.ps = carry; }
        const auto& camp = level::campaign();
        level::loadLevel(camp[idx], w.level);
        terrain::clearMap();
        for (auto& t : w.level.tiles) terrain::setTile(t.x, t.z, t.name);
        const Weather* we = level::weather(w.level.startWeather);
        w.weather = we; if (we) { w.curWeather = *we; w.targetWeather = *we; terrain::setSeaTile(we->seaTile); w.applyWeather(*we); }
        frontend::drawLoading(0.3f); platform::swap();
        script::load(w, w.level.scriptFile);
        createPlayer(w, w.playerEntity, w.playerStart, w.playerStartOri);
        // run the first tick of the script so initial objects exist (and the carrier take-off is set up)
        w.update();
        frontend::drawLoading(0.7f); platform::swap();
        // warm up GPU resources for the first frame
        for (auto& e : w.ents) (void)e;
        frontend::drawLoading(1.f); platform::swap();
        audio::playTrack(theme + 1);
        st = S_BRIEFING;
    }

    void playerControls() {
        World& w = *world;
        auto K = [&](int slot) { return platform::keyDown(g_settings.keys[slot]); };
        auto KP = [&](int slot) { return platform::keyPressed(g_settings.keys[slot]); };
        float pitch = (K(KEY_DOWN) ? 1.f : 0.f) - (K(KEY_UP) ? 1.f : 0.f);
        float turn = (K(KEY_RIGHT) ? 1.f : 0.f) - (K(KEY_LEFT) ? 1.f : 0.f);
        float mx, my; platform::mouseDelta(mx, my);
        if (mx != 0 || my != 0) { turn += clampf(mx * 0.08f, -1, 1); pitch += clampf((g_settings.invertMouse ? -my : my) * 0.08f, -1, 1); }
        float jx, jy, jt; bool j1, j2; platform::joystick(jx, jy, jt, j1, j2);
        turn += jx; pitch += jy;
        bool fire = K(KEY_FIRE) || j1 || platform::mouseButton(1);
        bool special = K(KEY_SPECIAL) || j2 || platform::mouseButton(3);
        int sel = KP(KEY_SEL1) ? 0 : KP(KEY_SEL2) ? 1 : KP(KEY_SEL3) ? 2 : KP(KEY_SEL4) ? 3 : -1;
        if (getenv("PW_AUTOPILOT") && w.player) {   // development aid: fly at the nearest target and shoot
            Entity* p = w.player; Entity* t = w.findNearestTarget(p->pos, TEAM_PLAYER, 1e6f);
            Vec3 aim = t ? t->pos : p->pos + p->fwd() * 100.f;
            float gy = terrain::groundY(p->pos.x, p->pos.z), dist = t ? length(t->pos - p->pos) : 0;
            if (dist > 900) aim.y = std::min(aim.y - 150, gy - 250);
            if (p->pos.y > gy - 60) aim.y = p->pos.y - 200;
            Vec3 d = aim - p->pos; float wantYaw = atan2f(d.x, d.z), wantPitch = atan2f(-d.y, sqrtf(d.x * d.x + d.z * d.z));
            turn = clampf(wrapAngle(wantYaw - p->ori.y) * 3.f, -1, 1); pitch = clampf((wantPitch - p->ori.x) * 3.f, -1, 1);
            fire = t && dot(normalize(t->pos - p->pos), p->fwd()) > 0.9f && length(t->pos - p->pos) < 1500;
        }
        playerInput(w.player, pitch, turn, fire, special, K(KEY_SPEEDUP) || jt > 0.3f, K(KEY_SPEEDDOWN) || jt < -0.3f, sel, KP(KEY_CYCLEPRI), KP(KEY_CYCLESEC));
    }

    void frame() {
        double now = platform::time(); double dt = std::min(0.25, now - last); last = now;
        frameNo++;
        switch (st) {
        case S_INTRO:
            if (frontend::intro()) { st = S_MENU; audio::playTrack(7); frontend::resetMenus(); }
            break;
        case S_MENU: {
            int th = 1;
            frontend::Action a = frontend::mainMenu(th);
            if (a == frontend::QUIT) { quit = true; break; }
            if (a == frontend::START_THEME) { haveCarry = false; startLevel((th - 1) * 6); }
            break; }
        case S_BRIEFING:
            if (frontend::briefing(world->level, true) || getenv("PW_AUTOPILOT")) { st = S_PLAY; acc = 0; platform::endFrameInput(); }
            break;
        case S_PLAY: case S_PAUSE: {
            World& w = *world;
            if (st == S_PLAY) {
                if (platform::keyPressed(VK_ESCAPE)) { st = S_PAUSE; audio::pauseAll(true); }
                if (platform::keyPressed(VK_F12)) w.paused = !w.paused;
                if (platform::keyPressed(VK_F10)) { st = S_BRIEFING; break; }
                acc += dt;
                int steps = 0;
                while (acc >= TICK_SECONDS && steps < 8) {
                    acc -= TICK_SECONDS; steps++;
                    if (!w.paused) { playerControls(); w.update(); }
                    platform::endFrameInput();
                }
            }
            w.draw(0);
            hud::draw(w);
            if (st == S_PAUSE) {
                frontend::Action a = frontend::pauseMenu();
                if (a == frontend::RESUME) { st = S_PLAY; audio::pauseAll(false); last = platform::time(); }
                if (a == frontend::ABORT_LEVEL) { audio::pauseAll(false); audio::stopAll(); st = S_MENU; audio::playTrack(7); frontend::resetMenus(); }
            }
            if (platform::keyPressed(VK_F4)) { char n[64]; snprintf(n, sizeof n, "DUMP%04d.BMP", shotNo++); render::screenshot(joinPath(platform::prefPath(), n)); }
            if (st == S_PLAY && w.levelOk) { st = S_LEVELDONE; doneTimer = 0; }
            if (st == S_PLAY && w.levelFailed) { st = S_GAMEOVER; audio::stopAll(); audio::playTrack(8, false); }
            break; }
        case S_LEVELDONE: {
            World& w = *world;
            bool lastLevel = levelIndex + 1 >= (int)level::campaign().size();
            bool themeDone = (levelIndex % 6) == 5;
            if (themeDone) g_settings.themesUnlocked = std::max(g_settings.themesUnlocked, std::min(5, theme + 1));
            for (int i = 0; i < 5; i++) if (w.ps.score > g_settings.hiscores[i]) { for (int j = 4; j > i; j--) g_settings.hiscores[j] = g_settings.hiscores[j - 1]; g_settings.hiscores[i] = w.ps.score; break; }
            g_settings.save();
            if (lastLevel) { st = S_FINISHED; doneTimer = 0; audio::playTrack(8, false); break; }
            carry = w.ps; haveCarry = true;
            startLevel(levelIndex + 1);
            break; }
        case S_GAMEOVER: {
            frontend::Action a = frontend::gameOverMenu();
            if (a == frontend::CONTINUE_GAME) { carry = PlayerState(); haveCarry = true; startLevel(levelIndex); }
            if (a == frontend::END_GAME) { st = S_MENU; audio::playTrack(7); frontend::resetMenus(); }
            break; }
        case S_FINISHED:
            frontend::drawBackground("bitmaps\\frontend\\complete.bmp");
            if (++doneTimer > 60 && (platform::keyPressed(VK_RETURN) || platform::keyPressed(VK_ESCAPE))) { st = S_MENU; audio::playTrack(7); frontend::resetMenus(); }
            break;
        default: break;
        }
        if (!autoShot.empty()) {
            if (getenv("PW_SHOTEVERY") && frameNo % atoi(getenv("PW_SHOTEVERY")) == 0) { char n[512]; snprintf(n, sizeof n, "%s_%05d.png", autoShot.c_str(), frameNo); render::screenshot(n); }
            if (frameNo == autoFrames) { render::screenshot(autoShot); quit = true; if (world) logf("autotest: score=%d lives=%d energy=%.0f targets=%d", world->ps.score, world->ps.lives, playerEnergy(world->player), world->registeredAlive()); }
        }
        platform::setRelativeMouse(st == S_PLAY);
        if (st != S_PLAY) platform::endFrameInput();
    }
    bool quit = false;
};

int importDisc(const std::string& cuePath, const std::string& outDir, std::string& err);
extern void (*g_importProgress)(float);

// progress bar (and percentage in the title bar) while the CD image is unpacked; game fonts aren't available yet
static void importProgressUI(float f) {
    static double lastDraw = -1; double t = platform::time();
    if (f > 0 && f < 1 && t - lastDraw < 0.05) return;
    lastDraw = t;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    platform::pumpEvents();
    platform::setTitle("Pacific Warriors - setting up... " + std::to_string((int)(f * 100)) + "%");
    render::beginFrame(0.02f, 0.03f, 0.08f);
    render::begin2D();
    render::fill2D(158, 228, 324, 24, 0.30f, 0.33f, 0.40f, 1);
    render::fill2D(160, 230, 320, 20, 0.08f, 0.09f, 0.12f, 1);
    render::fill2D(160, 230, 320 * f, 20, 0.85f, 0.68f, 0.18f, 1);
    render::end2D();
    render::endFrame(); platform::swap();
}

// First launch: ask for the original CD image and unpack it into the user's app-data folder.
// Returns the data folder, or "quit".
static std::string firstTimeSetup(std::string pick) {
    std::string out = joinPath(platform::prefPath(), "data");
    g_importProgress = importProgressUI;
    // launched by double-clicking Pw.cue / dropping it on the app icon?
    for (int i = 0; i < 5 && pick.empty(); i++) { platform::pumpEvents(); pick = platform::takeDroppedFile(); platform::sleepMs(10); }
    std::string dir;
    while (dir.empty()) {
        if (pick.empty()) {
            importProgressUI(0);
            int c = platform::ask("Pacific Warriors - first-time setup",
                "Welcome!\n\nTo finish setting up, the game needs your copy of the original "
                "\"Beyond Pearl Harbor: Pacific Warriors\" CD image: the files Pw.cue and Pw.bin, kept together in one folder.\n\n"
                "Click \"Choose CD image\" and select Pw.cue. This is only needed once.\n\n"
                "(If intro.pwv is in the same folder, the intro movie is included too.)",
                {"Choose CD image...", "Quit"});
            if (c != 0) { dir = "quit"; break; }
            pick = platform::openFileDialog("Choose Pw.cue from your Pacific Warriors CD image");
            platform::raiseWindow();
            if (pick.empty()) continue;
        }
        std::string err;
        importProgressUI(0);
        if (importDisc(pick, out, err) == 0) dir = out;
        else platform::message("Pacific Warriors - that didn't work",
                               err + "\n\nPlease choose the Pw.cue file from the Pacific Warriors CD image.");
        platform::setTitle("Pacific Warriors");
        pick.clear();
        std::string dropped = platform::takeDroppedFile();   // a file dropped on the window meanwhile
        if (dir.empty() && !dropped.empty()) pick = dropped;
    }
    g_importProgress = nullptr;
    return dir;
}

int gameMain(int argc, char** argv) {
    setLogPath(joinPath(platform::prefPath(), "pacific_warriors.log"));   // keep the log out of Downloads/Desktop
    for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--import") {
        std::string out = (i + 2 < argc) ? argv[i + 2] : joinPath(platform::basePath(), "data"), err;
        int r = importDisc(argv[i + 1], out, err);
        if (r) logf("import failed: %s", err.c_str()); else logf("import complete -> %s", out.c_str());
        return r;
    }
    std::string dir = findGameDir(argc, argv);
    // a disc image placed next to the game is picked up automatically on first run
    std::string autoCue;
    if (dir.empty())
        for (auto& c : {platform::basePath() + "Pw.cue", platform::basePath() + "../Pw.cue", platform::basePath() + "../../../Pw.cue", std::string("Pw.cue")})
            if (fileExists(c)) { autoCue = c; break; }
    bool hidden = false; std::string shot; int shotFrames = 0, startLevel = -1, autoState = -1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--shot" && i + 2 < argc) { shot = argv[i + 1]; shotFrames = atoi(argv[i + 2]); hidden = true; }
        if (a == "--level" && i + 1 < argc) startLevel = atoi(argv[i + 1]);
        if (a == "--menu") autoState = 1;
    }
    if (dir.empty() && hidden && !autoCue.empty()) {   // headless (tests): import without UI
        std::string err, out = joinPath(platform::prefPath(), "data");
        if (importDisc(autoCue, out, err) == 0) dir = out; else logf("auto-import failed: %s", err.c_str());
    }
    g_settings.load();
    for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--fullscreen") g_settings.fullscreen = true;
    platform::init(1280, 960, g_settings.fullscreen && !hidden, hidden);
    if (dir.empty() && !hidden) dir = firstTimeSetup(autoCue);
    if (dir == "quit") { platform::shutdown(); return 0; }
    if (dir.empty() || !vfs::init(dir)) fatal("Pacific Warriors game data not found.\n\nRun the import tool on your original CD image, then place the 'data' folder next to the game (or pass --data <folder>).");
    std::string pq = vfs::resolveLoose("pw.q");
    if (pq.empty() || !terrain::loadDatabase(pq)) fatal("PW.Q terrain database missing from the game data folder.");
    g_settings.load();
    audio::init();
    models::loadMeshList(); defs::load(); level::loadWeatherList(); hud::init(); frontend::init();
    Game g; g.last = platform::time();
    g.autoShot = shot; g.autoFrames = shotFrames;
    if (startLevel >= 0) { g.st = S_MENU; g.startLevel(startLevel); }
    else if (autoState == 1) { g.st = S_MENU; audio::playTrack(7); }
    while (!g.quit) {
        if (!platform::pumpEvents()) break;
        g.frame();
        platform::swap();
    }
    g_settings.save();
    audio::shutdown();
    platform::shutdown();
    return 0;
}
