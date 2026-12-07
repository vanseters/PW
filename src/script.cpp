#include "game.h"
#include "vfs.h"
#include "terrain.h"
#include "audio.h"

void playerTakeoff(World& w, Entity* carrier);
Entity* spawnBoss(World& w, int theme);
bool bossAlive(World& w);

namespace script { struct VM; }

namespace script {
struct CreateSpec {
    std::string name; Vec3 pos, ori; int score = -1; float hp = -1; bool reg = false, grounded = false;
    std::string powerup; int number = 1, delay = 0; AIProc proc;
};
struct Cmd { std::string op; std::string s; float f = 0, f2 = 0; int i = 0; std::shared_ptr<CreateSpec> cs; };
struct Zone { std::string name; std::vector<Cmd> cmds; size_t pc = 0; int wait = 0; bool done = false; };
struct Pending { std::shared_ptr<CreateSpec> cs; int left, timer; };
struct VM { std::vector<Zone> zones; std::vector<Pending> pending; };

static void parseProc(Tokenizer& tk, AIProc& p) {
    while (!tk.eof()) {
        std::string k = lower(tk.next());
        if (k == "endscript") break;
        if (k == "procedure" || k == "endprocedure") continue;
        if (k == "looping") { p.looping = true; continue; }
        if (k == "noloop") { p.looping = false; continue; }
        if (k == "loop") { p.loops = tk.nextInt(); continue; }
        AICmd c; c.op = k;
        if (k == "patrol" || k == "move" || k == "scout") {
            c.p = tk.nextVec();
            // optional numeric args on the same line
            for (int n = 0; n < 2; n++) {
                std::string pk = tk.peek(); if (pk.empty()) break;
                char* end; strtod(pk.c_str(), &end);
                if (*end != 0 || pk[0] == '(') break;
                float v = tk.nextFloat(); if (n == 0) c.a = v; else c.b = v;
            }
        }
        p.cmds.push_back(c);
    }
}

static std::shared_ptr<CreateSpec> parseCreate(Tokenizer& tk) {
    auto cs = std::make_shared<CreateSpec>(); cs->name = lower(tk.next());
    while (!tk.eof()) {
        std::string k = lower(tk.next());
        if (k == "endcreate") break;
        if (k == "score") cs->score = tk.nextInt();
        else if (k == "hitpoints") cs->hp = tk.nextFloat();
        else if (k == "position") cs->pos = tk.nextVec();
        else if (k == "orientation") cs->ori = tk.nextVec();
        else if (k == "register") cs->reg = true;
        else if (k == "grounded") cs->grounded = true;
        else if (k == "powerup") cs->powerup = lower(tk.next());
        else if (k == "number") cs->number = tk.nextInt();
        else if (k == "delay") cs->delay = tk.nextInt();
        else if (k == "script") parseProc(tk, cs->proc);
    }
    return cs;
}

bool load(World& w, const std::string& file) {
    std::string t; if (!vfs::readText(file, t)) { logf("script missing: %s", file.c_str()); return false; }
    w.vm = std::make_unique<VM>();
    Tokenizer tk(t);
    Zone* z = nullptr;
    while (!tk.eof()) {
        std::string k = lower(tk.next());
        if (k == "playerentity") w.playerEntity = lower(tk.next());
        else if (k == "playerpos") w.playerStart = tk.nextVec();
        else if (k == "playerori") w.playerStartOri = tk.nextVec();
        else if (k == "zone") { w.vm->zones.emplace_back(); z = &w.vm->zones.back(); }
        else if (k == "endzone") z = nullptr;
        else if (!z) continue;
        else if (k == "zonename") z->name = tk.next();
        else if (k == "create") { Cmd c; c.op = "create"; c.cs = parseCreate(tk); z->cmds.push_back(c); }
        else if (k == "wait" || k == "enemylessthan" || k == "completeobjective" || k == "setflag" || k == "flagset") { Cmd c; c.op = k; c.i = tk.nextInt(); z->cmds.push_back(c); }
        else if (k == "message") { Cmd c; c.op = k; c.f = tk.nextFloat(); c.s = tk.next(); z->cmds.push_back(c); }
        else if (k == "herosay") { Cmd c; c.op = k; c.s = tk.next(); z->cmds.push_back(c); }
        else if (k == "changeweather") { Cmd c; c.op = k; c.s = tk.next(); c.f = tk.nextFloat(); z->cmds.push_back(c); }
        else if (k == "clearflags" || k == "levelok" || k == "takeoff" || k == "landing" || k == "waitlanding" || k == "setboss" || k == "bossclear") { Cmd c; c.op = k; z->cmds.push_back(c); }
        else logf("script: unknown token '%s' line %d", k.c_str(), tk.line);
    }
    logf("script %s: %zu zones", file.c_str(), w.vm->zones.size());
    return true;
}

static Entity* spawn(World& w, const CreateSpec& cs) {
    Vec3 p = cs.pos;
    Entity* e = createEntity(w, cs.name, p, cs.ori);
    if (!e) return nullptr;
    if (cs.score >= 0) e->score = cs.score;
    if (cs.hp >= 0) e->hp = e->maxHp = cs.hp;
    e->registered = cs.reg; e->grounded = cs.grounded; e->dropPowerup = cs.powerup; e->proc = cs.proc;
    e->syncRot();
    return e;
}

static bool step(World& w, Zone& z) {
    // returns false when the zone is blocked this tick
    if (z.pc >= z.cmds.size()) { z.done = true; return false; }
    Cmd& c = z.cmds[z.pc];
    VM& vm = *w.vm;
    if (c.op == "create") {
        Entity* e = spawn(w, *c.cs);
        if (c.cs->number > 1) vm.pending.push_back({c.cs, c.cs->number - 1, std::max(1, c.cs->delay)});
        if (e && c.cs->name.find("carrier") != std::string::npos && defs::entity(c.cs->name) && defs::entity(c.cs->name)->has("playercarrier")) w.startOnCarrier = true;
    } else if (c.op == "wait") {
        if (z.wait == 0) z.wait = c.i;
        if (--z.wait > 0) return false;
        z.wait = 0;
    } else if (c.op == "enemylessthan") {
        int pend = 0; for (auto& p : vm.pending) if (p.cs->reg) pend += p.left;
        if (w.registeredAlive() + pend >= c.i) return false;
    } else if (c.op == "message") w.message(c.s, c.f);
    else if (c.op == "herosay") audio::speech(c.s);
    else if (c.op == "completeobjective") { if (std::find(w.objectivesDone.begin(), w.objectivesDone.end(), c.i) == w.objectivesDone.end()) w.objectivesDone.push_back(c.i); }
    else if (c.op == "setflag") { if (c.i >= 0 && c.i < 16) w.flags[c.i] = 1; }
    else if (c.op == "flagset") { if (c.i >= 0 && c.i < 16 && !w.flags[c.i]) return false; }
    else if (c.op == "clearflags") { for (auto& f : w.flags) f = 0; }
    else if (c.op == "levelok") { w.levelOk = true; }
    else if (c.op == "changeweather") w.changeWeather(c.s, c.f / 30.f * 3.f);
    else if (c.op == "takeoff") {
        Entity* carrier = nullptr;
        for (auto& e : w.ents) if (e->def && e->def->has("playercarrier")) carrier = e.get();
        for (auto& e : w.spawnQueue) if (e->def && e->def->has("playercarrier")) carrier = e.get();
        if (carrier) playerTakeoff(w, carrier);
    } else if (c.op == "landing") { w.landingRequested = true; }
    else if (c.op == "waitlanding") { if (!w.landed) return false; }
    else if (c.op == "setboss") { spawnBoss(w, w.levelIndex / 6 + 1); w.bossActive = true; }
    else if (c.op == "bossclear") { if (bossAlive(w)) return false; w.bossCleared = true; }
    z.pc++;
    return true;
}

void update(World& w) {
    if (!w.vm) return;
    VM& vm = *w.vm;
    for (auto& p : vm.pending) {
        if (p.left <= 0) continue;
        if (--p.timer <= 0) { spawn(w, *p.cs); p.left--; p.timer = std::max(1, p.cs->delay); }
    }
    vm.pending.erase(std::remove_if(vm.pending.begin(), vm.pending.end(), [](const Pending& p) { return p.left <= 0; }), vm.pending.end());
    for (auto& z : vm.zones) {
        int guard = 0;
        while (!z.done && guard++ < 500 && step(w, z)) {}
    }
}
}

World::World() {}
World::~World() {}
