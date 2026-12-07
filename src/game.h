// Gameplay layer: entities, weapons, effects, level script VM, HUD.
// Simulation runs at the original's fixed tick (32 ms, 31.25 Hz); entity think() receives dt = 1/30 like the original.
#pragma once
#include "common.h"
#include "render.h"
#include "mesh.h"
#include "entdefs.h"
#include "level.h"

static const double TICK_SECONDS = 0.032;
static const float THINK_DT = 1.f / 30.f;

struct World;
struct Entity;

enum Team { TEAM_NONE = 0, TEAM_PLAYER = 1, TEAM_ENEMY = 2 };
enum Kind { K_OBJECT, K_PROJECTILE, K_EFFECT };

// Waypoint script attached to an entity ("script / procedure ... endprocedure / endscript")
struct AICmd { std::string op; Vec3 p; float a = 0, b = 0; int n = 0; };
struct AIProc { std::vector<AICmd> cmds; bool looping = false; int loops = 1; };

struct ExplosionPoint { Vec3 off; std::string size; int a = 0, b = 0, c = 0; };

struct Entity {
    virtual ~Entity() {}
    int id = 0;
    Kind kind = K_OBJECT;
    std::string name;            // entlist name
    const EntDef* def = nullptr;
    Vec3 pos, vel, ori;          // ori = (pitch, yaw, roll) as in the original (+0xE0)
    Mat3 rot;
    float hp = 10, maxHp = 10;
    int score = 0;
    Team team = TEAM_ENEMY;
    bool registered = false, grounded = false, dead = false, remove = false, passive = true, collGround = false;
    bool destroyedByPlayer = false;
    std::string dropPowerup;
    const CollShape* coll = nullptr;
    float radius = 10;
    Model* model = nullptr;
    AIProc proc; int procIndex = 0, procLoop = 0;
    int age = 0;
    float flash = 0;                         // hit flash
    std::vector<ExplosionPoint> explosionPoints;

    void syncRot() { rot = Mat3::fromEuler(ori); }
    Vec3 fwd() const { return rot.col(2); }
    Vec3 toWorld(const Vec3& local) const { return pos + rot * local; }
    virtual void think(World& w) {}
    virtual void draw(World& w);
    virtual void hit(World& w, float dmg, Entity* src, const Vec3& at);
    virtual void die(World& w, Entity* killer);
    virtual bool isTarget() const { return registered && !dead; }
    virtual bool collides() const { return !dead && kind == K_OBJECT; }
    bool sphereHit(const Vec3& p, float r, Vec3* where = nullptr) const;
};

// Player weapons (manual: primary / secondary / special)
enum Primary { PRI_MGUN = 0, PRI_GLOW, PRI_REVOLVER, PRI_COUNT };
enum Secondary { SEC_NONE = -1, SEC_LIGHTNING = 0, SEC_CRAZY, SEC_MISSILE, SEC_PLASMA, SEC_COUNT };
enum Special { SPC_ROCKET = 0, SPC_TORPEDO, SPC_PULSE, SPC_CLUSTER, SPC_COUNT };

struct PlayerState {
    int lives = 3;
    int score = 0;
    int primaryLevel[PRI_COUNT] = {1, 0, 0};
    int secondaryLevel[SEC_COUNT] = {0, 0, 0, 0};
    int primary = PRI_MGUN, secondary = SEC_NONE;
    int specialCount[SPC_COUNT] = {0, 0, 0, 0};
    int special = SPC_ROCKET;
};

struct Camera { int mode = 0; Vec3 pos; Mat3 rot; Vec3 lookAt; bool init = false; };

struct Message { std::string text; float time = 0; };

namespace script { struct VM; }

struct World {
    std::vector<std::unique_ptr<Entity>> ents;
    std::vector<std::unique_ptr<Entity>> spawnQueue;
    int nextId = 1;
    int tick = 0;
    Entity* player = nullptr;
    PlayerState ps;
    LevelDef level;
    const Weather* weather = nullptr;
    Weather curWeather, targetWeather; float weatherBlend = 1, weatherRate = 0;
    Camera cam;
    std::vector<Message> messages;
    std::vector<int> objectivesDone;
    bool levelOk = false, levelFailed = false, bossActive = false, bossCleared = false;
    bool startOnCarrier = false, landingRequested = false, landed = false;
    std::string playerEntity = "player_1";
    Vec3 playerStart, playerStartOri;
    int flags[16] = {0};
    std::unique_ptr<script::VM> vm;
    int difficulty = 1;   // 0 rookie, 1 veteran, 2 ace
    float lightningFlash = 0;
    int levelIndex = 0;   // campaign index 0..29
    int startTick = 0;
    bool paused = false;

    World(); ~World();
    Entity* add(Entity* e);                  // spawn (queued until end of tick)
    Entity* byId(int id);
    void update();
    void draw(float alpha);
    Entity* findNearestTarget(const Vec3& p, Team enemyOf, float maxDist, Entity* except = nullptr);
    int registeredAlive() const;
    void message(const std::string& t, float seconds);
    void addScore(int s);
    void applyWeather(const Weather& w);
    void changeWeather(const std::string& name, float seconds);
    void explosion(const Vec3& p, const std::string& size, Entity* owner = nullptr, float scale = 1.f);
    void damageSphere(const Vec3& p, float radius, float dmg, Entity* src, Team srcTeam);
    void collideProjectile(Entity* proj, float dmg, Team srcTeam, const Vec3& from, const Vec3& to, float r, Entity* owner);
    Entity* spawnPowerup(const std::string& type, const Vec3& p);
    void updateCamera();
};

// factory
Entity* createEntity(World& w, const std::string& name, const Vec3& pos, const Vec3& ori);
Entity* createPlayer(World& w, const std::string& name, const Vec3& pos, const Vec3& ori);
void playerInput(Entity* player, float pitch, float turn, bool fire, bool special, bool speedUp, bool speedDown, int selSpecial, bool cyclePri, bool cycleSec);
float playerEnergy(Entity* p);
float playerSpeed(Entity* p);
bool playerRespawning(Entity* p);

// weapons / effects
void fireBullet(World& w, Entity* owner, const Vec3& p, const Vec3& dir, int type, float speedAdd, Team team);
void fireMissile(World& w, Entity* owner, const Vec3& p, const Mat3& r, int type, Entity* target, Team team, float speed);
void spawnDebris(World& w, const Vec3& p, int count, float scale);
void spawnSmoke(World& w, const Vec3& p, float size, int life);
void spawnSprite(World& w, const Vec3& p, const std::string& tex, float size, int life, BlendMode mode, const Vec3& vel = Vec3(), float grow = 0);
void spawnSplash(World& w, const Vec3& p);
void drawPropDisc(const Entity& e, const Vec3& local, float spin, float radius);

namespace script {
struct VM;
bool load(World& w, const std::string& file);
void update(World& w);
}

namespace hud {
void init();
void draw(World& w);
void drawText(float x, float y, const std::string& s, float r = 1, float g = 1, float b = 1, float a = 1, float scale = 1);
float textWidth(const std::string& s, float scale = 1);
void drawTextCentered(float cx, float y, const std::string& s, float r = 1, float g = 1, float b = 1, float a = 1, float scale = 1);
}
