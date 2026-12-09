#include "game.h"
#include "terrain.h"
#include "audio.h"

static Model* M(const EntDef* d, const char* key) { return d && d->has(key) ? models::byName(d->str(key)) : nullptr; }

static void drawPropellers(const Entity& e, Model* prop, const std::vector<Vec3>& pts, float spin) {
    if (!prop || !prop->gpu) return;
    Mat3 r = e.rot * Mat3::rotZ(spin);
    for (auto& p : pts) render::drawMesh(*prop->gpu, r, e.toWorld(p));
}

static float angleTo(float from, float to) { return wrapAngle(to - from); }
static float approachAngle(float cur, float target, float rate) {
    float d = angleTo(cur, target);
    if (d > rate) d = rate; else if (d < -rate) d = -rate;
    return wrapAngle(cur + d);
}
static float yawOf(const Vec3& d) { return atan2f(d.x, d.z); }
static float pitchOf(const Vec3& d) { return atan2f(-d.y, sqrtf(d.x * d.x + d.z * d.z)); }

// advance waypoint script; returns current command or nullptr
static const AICmd* curCmd(Entity& e) {
    if (e.proc.cmds.empty()) return nullptr;
    if (e.procIndex >= (int)e.proc.cmds.size()) {
        if (e.proc.looping) e.procIndex = 0;
        else if (++e.procLoop < e.proc.loops) e.procIndex = 0;
        else return nullptr;
    }
    return &e.proc.cmds[e.procIndex];
}

// ======================================================================== Building
struct Building : Entity {
    Model* ruin = nullptr; bool ruined = false;
    std::vector<std::pair<Vec3, int>> chimneys;
    void think(World& w) override {
        if (ruined) return;
        for (auto& c : chimneys) if (age % 9 == 0 && g_rng.f() < 0.8f) spawnSmoke(w, toWorld(c.first), 4.f, 70);
    }
    void die(World& w, Entity* k) override {
        if (dead) return;
        Entity::die(w, k);
        if (ruin) { ruined = true; remove = false; model = ruin; registered = false; }
    }
    bool collides() const override { return !ruined && !dead; }
    void draw(World& w) override { if (ruined && model && model->gpu) { render::drawMesh(*model->gpu, rot, pos); return; } Entity::draw(w); }
};

// ======================================================================== Cannon (AA guns, light guns, missile guns)
struct Cannon : Entity {
    Model* base = nullptr; Model* tower = nullptr; Model* barrel = nullptr;
    float towerY = 0, barrelY = 0, yawSpeed = 0.03f, pitchSpeed = 0.03f, pitchMin = 0, pitchMax = 80;
    float tyaw = 0, tpitch = 0.3f; int fireRate = 50, cooldown = 0, gunIdx = 0; float range = 5000; bool oneAtATime = false;
    struct Gun { Vec3 p; int type; float speed; };
    std::vector<Gun> guns; std::string snd; audio::GunSound gunSnd;
    ~Cannon() { audio::gunStop(gunSnd); }
    void think(World& w) override {
        if (cooldown > 0) cooldown--;
        { Vec3 p = pos; audio::gunUpdate(gunSnd, &p, age); }
        Entity* t = w.player; if (!t || t->dead || playerRespawning(t)) return;
        Vec3 piv = pos + Vec3(0, towerY + barrelY, 0);
        Vec3 d = t->pos + t->vel * 10.f - piv; float dist = length(d);
        if (dist > range) return;
        float wantYaw = yawOf(d), wantPitch = clampf(pitchOf(d), pitchMin * PI / 180, pitchMax * PI / 180);
        tyaw = approachAngle(tyaw, wantYaw - ori.y, yawSpeed);
        tpitch += clampf(wantPitch - tpitch, -pitchSpeed, pitchSpeed);
        float err = fabsf(angleTo(tyaw + ori.y, wantYaw)) + fabsf(wantPitch - tpitch);
        int rate = std::max(1, (int)(fireRate * (w.difficulty == 0 ? 1.4f : w.difficulty == 2 ? 0.75f : 1.f)));
        if (cooldown <= 0 && err < 0.25f) {
            cooldown = oneAtATime ? std::max(1, rate / (int)std::max<size_t>(1, guns.size())) : rate;
            Mat3 br = Mat3::fromEuler(Vec3(tpitch, tyaw + ori.y, 0));
            auto fireOne = [&](const Gun& g) {
                Vec3 mp = piv + br * g.p;
                if (g.type >= 6) fireMissile(w, this, mp, br, g.type, t, TEAM_ENEMY, g.speed > 0 ? g.speed : 8.f);
                else fireBullet(w, this, mp, br.col(2), g.type, g.speed > 0 ? g.speed : 25.f, TEAM_ENEMY);
            };
            if (oneAtATime && !guns.empty()) { fireOne(guns[gunIdx % guns.size()]); gunIdx++; }
            else for (auto& g : guns) fireOne(g);
            if (!snd.empty()) { Vec3 p = pos; audio::gunShot(gunSnd, snd, &p, age, fireRate + 6, true); }
        }
    }
    void draw(World& w) override {
        float f = flash > 0 ? 1 + flash : 1;
        if (base && base->gpu) render::drawMesh(*base->gpu, rot, pos, 1, BLEND_OPAQUE, f, f, f);
        Mat3 ty = Mat3::rotY(tyaw + ori.y);
        if (model && model->gpu) render::drawMesh(*model->gpu, ty, pos + Vec3(0, towerY, 0), 1, BLEND_OPAQUE, f, f, f);
        Mat3 tb = Mat3::fromEuler(Vec3(tpitch, tyaw + ori.y, 0));
        if (barrel && barrel->gpu) render::drawMesh(*barrel->gpu, tb, pos + Vec3(0, towerY + barrelY, 0), 1, BLEND_OPAQUE, f, f, f);
        (void)w;
    }
};

// ======================================================================== Car (ground vehicles)
struct Car : Entity {
    float speed = 0.6f, turn = 0.1f;
    void think(World& w) override {
        const AICmd* c = curCmd(*this);
        if (c && (c->op == "move" || c->op == "patrol")) {
            Vec3 d = c->p - pos; d.y = 0;
            if (length(d) < 20.f) procIndex++;
            else ori.y = approachAngle(ori.y, yawOf(d), turn);
            Vec3 f(sinf(ori.y), 0, cosf(ori.y));
            pos += f * speed;
        }
        pos.y = terrain::groundY(pos.x, pos.z);
        Vec3 n = terrain::normalAt(pos.x, pos.z);
        Vec3 f(sinf(ori.y), 0, cosf(ori.y));
        ori.x = -asinf(clampf(dot(n * -1.f, f) * -1.f, -0.5f, 0.5f)) * 0.f; // keep upright like the original (no slope tilt)
        syncRot(); (void)w;
    }
};

// ======================================================================== Ship / speedboat / submarine
struct Ship : Entity {
    float speed = 0.3f, turn = 0.005f; bool carrier = false, sub = false;
    std::vector<std::pair<Vec3, int>> chimneys; std::vector<Vec3> gunPts; int gunCool = 0;
    float sink = 0; Model* turretBody = nullptr; Model* turretHead = nullptr; Vec3 tbPos, thPos; float tyaw = 0, tpitch = 0.2f;
    float bob = 0;
    void think(World& w) override {
        if (dead) {
            sink += 0.12f; pos.y += 0.12f; ori.z += 0.002f; ori.x += 0.001f; syncRot();
            if (age % 6 == 0) spawnSmoke(w, pos + Vec3(g_rng.range(-20, 20), -10, g_rng.range(-30, 30)), 10, 80);
            if (sink > 60) remove = true;
            return;
        }
        const AICmd* c = curCmd(*this);
        if (c && (c->op == "move" || c->op == "patrol")) {
            Vec3 d = c->p - pos; d.y = 0;
            if (length(d) < 60.f) procIndex++;
            else ori.y = approachAngle(ori.y, yawOf(d), turn);
            pos += Vec3(sinf(ori.y), 0, cosf(ori.y)) * speed;
        } else if (!proc.cmds.empty() || carrier) {
            pos += Vec3(sinf(ori.y), 0, cosf(ori.y)) * (carrier ? speed : 0.f);
        }
        bob += 0.03f;
        if (sub) { float s = sinf(age * 0.004f); pos.y = s > 0.3f ? 6.f : 0.f; } else pos.y = 0;
        for (auto& ch : chimneys) if (age % 8 == 0) spawnSmoke(w, toWorld(ch.first), 7.f, 90);
        // ship flak guns
        Entity* t = w.player;
        if (t && !gunPts.empty() && !playerRespawning(t) && --gunCool <= 0) {
            Vec3 gp = toWorld(gunPts[g_rng.next() % gunPts.size()]);
            if (length(t->pos - gp) < 3000.f) {
                Vec3 d = normalize(t->pos + t->vel * 12.f - gp);
                fireBullet(w, this, gp, d, 3, 25.f, TEAM_ENEMY);
                gunCool = w.difficulty == 0 ? 40 : w.difficulty == 2 ? 18 : 28;
            }
        }
        if (turretHead && t && !playerRespawning(t)) {
            Vec3 tp = toWorld(tbPos + thPos); Vec3 d = t->pos - tp;
            tyaw = approachAngle(tyaw, yawOf(d) - ori.y, 0.04f); tpitch = clampf(pitchOf(d), 0.05f, 1.3f);
            if (length(d) < 2500.f && --gunCool <= 0) { fireBullet(w, this, tp, Mat3::fromEuler(Vec3(tpitch, tyaw + ori.y, 0)).col(2), 3, 25.f, TEAM_ENEMY); gunCool = 30; }
        }
        rot = Mat3::fromEuler(Vec3(sinf(bob) * 0.01f, ori.y, sinf(bob * 0.7f) * 0.015f));
        if (!sub && age % 15 == 0 && speed > 0.2f) spawnSplash(w, toWorld(Vec3(0, 0, radius * 0.8f)));
    }
    void draw(World& w) override {
        if (sub && pos.y > 3) { return; }
        Entity::draw(w);
        if (turretBody && turretBody->gpu) {
            Mat3 ty = rot * Mat3::rotY(tyaw);
            render::drawMesh(*turretBody->gpu, ty, toWorld(tbPos));
            if (turretHead && turretHead->gpu) render::drawMesh(*turretHead->gpu, ty * Mat3::rotX(tpitch), toWorld(tbPos) + ty * thPos);
        }
    }
    void die(World& w, Entity* k) override {
        if (dead) return;
        dead = true; if (destroyedByPlayer) w.addScore(score);
        for (auto& e : explosionPoints) w.explosion(toWorld(e.off), e.size, this, 1.5f);
        if (!dropPowerup.empty()) w.spawnPowerup(dropPowerup, pos + Vec3(0, -30, 0));
        (void)k;
    }
    bool isTarget() const override { return registered && !dead; }
};

// ======================================================================== Floater (crates, buoys)
struct Floater : Entity {
    Vec3 blinkPos; std::string blinkTex; int blinkRate = 0; float phase = 0;
    void think(World&) override {
        phase += 0.05f;
        pos.y = std::max(terrain::groundY(pos.x, pos.z), 0.f) + sinf(phase) * 0.6f;
        rot = Mat3::fromEuler(Vec3(sinf(phase * 0.8f) * 0.08f, ori.y, cosf(phase * 0.6f) * 0.08f));
    }
    void draw(World& w) override {
        Entity::draw(w);
        if (blinkRate > 0 && (age / std::max(1, blinkRate / 2)) % 2 == 0)
            render::drawBillboard(toWorld(blinkPos), 3.f, render::texture(defs::bmpFile(blinkTex)), BLEND_ADD, 1, 0.3f, 0.2f, 1);
    }
};

// ======================================================================== Barrage balloon
struct Balloon : Entity {
    float phase = 0; Vec3 base;
    void think(World&) override { if (age == 1) base = pos; phase += 0.02f; pos = base + Vec3(0, sinf(phase) * 3.f, 0); syncRot(); }
    void draw(World& w) override {
        Entity::draw(w);
        float gy = terrain::groundY(pos.x, pos.z);
        render::drawLine3D(pos, Vec3(pos.x, gy, pos.z), 0.3f, 0.3f, 0.3f, 0.8f, BLEND_ALPHA);
    }
};

// ======================================================================== Searchlight / lighthouse / lamp
struct LightTower : Entity {
    Vec3 beamPos; float beamRot = 0, beamSpeed = 0.8f, beamRange = 500; std::string beamTex; Model* head = nullptr; Vec3 headPos;
    float rotx = 0, rotxSpeed = 0, roty = 0, rotySpeed = 0; int lookType = 0;
    Vec3 haloPos; float haloSize = 0, haloInt = 0;
    void think(World&) override { beamRot += beamSpeed * THINK_DT; roty += rotySpeed; rotx += rotxSpeed; }
    void draw(World& w) override {
        Entity::draw(w);
        if (head && head->gpu) render::drawMesh(*head->gpu, rot * Mat3::rotY(roty), toWorld(headPos));
        if (beamRange > 0 && !beamTex.empty()) {
            float a = beamRot + roty;
            Vec3 o = toWorld(beamPos), d = Vec3(sinf(a), lookType == 2 ? -0.3f - 0.3f * sinf(rotx) : 0.f, cosf(a));
            d = normalize(d);
            render::drawLine3D(o, o + d * beamRange, 0.35f, 0.35f, 0.3f, 1, BLEND_ADD);
        }
        if (haloSize > 0) render::drawBillboard(toWorld(haloPos), haloSize, render::texture(defs::bmpFile("powerglow")), BLEND_ADD, haloInt, haloInt, haloInt * 0.8f, 1);
        (void)w;
    }
};

// ======================================================================== Power-up
struct Powerup : Entity {
    std::string weapon; float spin = 0; Model* box = nullptr; std::string icon;
    void think(World& w) override {
        spin += 0.05f;
        rot = Mat3::rotY(spin);
        Entity* p = w.player;
        if (p && !p->dead && !playerRespawning(p) && length(p->pos - pos) < 12.f + radius) {
            PlayerState& s = w.ps; std::string t = weapon;
            auto bumpPri = [&](int i) { s.primaryLevel[i] = std::min(3, s.primaryLevel[i] + 1); s.primary = i; };
            auto bumpSec = [&](int i) { s.secondaryLevel[i] = std::min(3, s.secondaryLevel[i] + 1); s.secondary = i; };
            if (t == "p_mgun") bumpPri(PRI_MGUN); else if (t == "p_glow") bumpPri(PRI_GLOW); else if (t == "p_revolver") bumpPri(PRI_REVOLVER);
            else if (t == "s_lightning") bumpSec(SEC_LIGHTNING); else if (t == "s_crazyjacks") bumpSec(SEC_CRAZY);
            else if (t == "s_missile") bumpSec(SEC_MISSILE); else if (t == "s_plasmablast") bumpSec(SEC_PLASMA);
            else if (t == "rocket") { s.specialCount[SPC_ROCKET] += 5; s.special = SPC_ROCKET; }
            else if (t == "torpedo") { s.specialCount[SPC_TORPEDO] += 3; s.special = SPC_TORPEDO; }
            else if (t == "bomb") { s.specialCount[SPC_PULSE] += 1; s.special = SPC_PULSE; }
            else if (t == "clusterbomb") { s.specialCount[SPC_CLUSTER] += 3; s.special = SPC_CLUSTER; }
            else if (t == "health") { extern void playerHeal(Entity*, float); playerHeal(p, 25.f); }
            else if (t == "life") s.lives++;
            Vec3 pp = pos; audio::playNamed("powerup_1", &pp);
            if (destroyedByPlayer == false && score > 0) w.addScore(score);
            spawnSprite(w, pos, "powerring", 14.f, 12, BLEND_ADD, Vec3(), 2.f);
            remove = true; dead = true;
        }
    }
    void draw(World& w) override {
        if (box && box->gpu) render::drawMesh(*box->gpu, rot, pos, 1.f, BLEND_OPAQUE, 1, 1, 1, 1, false);
        Texture* t = render::texture(defs::bmpFile(icon));
        if (t) render::drawBillboard(pos, 5.f, t, BLEND_ADD, 1, 1, 1, 1);
        render::drawBillboard(pos, 11.f + sinf(spin * 3) * 1.5f, render::texture(defs::bmpFile("powerglow")), BLEND_ADD, 0.6f, 0.6f, 0.6f, 1);
        (void)w;
    }
    bool collides() const override { return false; }
    void hit(World&, float, Entity*, const Vec3&) override {}
};

// ======================================================================== Enemy plane
struct Plane : Entity {
    float speed = 5, turnRate = 0.013f, diveRate = 0.004f; int fireRate = 6, cool = 0, burst = 0;
    std::vector<Vec3> guns; std::vector<Vec3> props; Model* prop = nullptr; float spin = 0;
    std::string wsnd, esnd; int engineVoice = -1; bool stealth = false; audio::GunSound gunSnd;
    int mode = 0; int modeTimer = 0;  // 0 patrol, 1 attack, 2 break-off
    float roll = 0; bool crashing = false; int crashT = 0; Vec3 scoutCenter; float scoutAngle = 0;
    void think(World& w) override {
        spin += 0.9f;
        if (crashing) {
            crashT++; ori.x = std::max(-1.2f, ori.x - 0.02f); ori.z += 0.08f; syncRot();
            vel = fwd() * speed; vel.y += crashT * 0.06f; pos += vel;
            if (age % 2 == 0) spawnSmoke(w, pos, 3.f, 40);
            if (pos.y > terrain::groundY(pos.x, pos.z) - 2 || crashT > 150) { w.explosion(pos, "big", this); if (pos.y > -1) spawnSplash(w, pos); remove = true; }
            if (engineVoice >= 0) audio::stop(engineVoice), engineVoice = -1;
            audio::gunStop(gunSnd);
            return;
        }
        Entity* p = w.player; bool pAlive = p && !p->dead && !playerRespawning(p);
        const AICmd* c = curCmd(*this);
        Vec3 target = pos + fwd() * 100.f;
        float engage = c ? c->a : 3000.f, aggro = c ? c->b : 0.02f;
        if (c && c->op == "scout") engage = std::max(engage, 1500.f);
        if (pAlive) {
            float dp = length(p->pos - pos);
            if (mode == 0 && dp < engage && g_rng.f() < std::max(aggro, 0.002f) * (w.difficulty == 2 ? 2.f : 1.f)) { mode = 1; modeTimer = 200 + (int)g_rng.range(0, 150); }
            if (mode == 0 && !c && dp < 4000.f) { mode = 1; modeTimer = 300; }
        } else if (mode == 1) mode = 0;
        if (mode == 1) {
            target = p->pos + p->vel * std::min(40.f, length(p->pos - pos) / 30.f);
            if (--modeTimer <= 0 || length(p->pos - pos) < 60.f) { mode = 2; modeTimer = 60; }
        } else if (mode == 2) {
            target = pos + Vec3(fwd().x, -0.2f, fwd().z) * 300.f;
            if (--modeTimer <= 0) mode = 0;
        } else if (c) {
            if (c->op == "scout") {
                if (scoutCenter.x == 0 && scoutCenter.z == 0) scoutCenter = c->p;
                scoutAngle += speed / std::max(100.f, c->a);
                target = c->p + Vec3(sinf(scoutAngle) * c->a, 0, cosf(scoutAngle) * c->a);
            } else {
                target = c->p;
                if (length(Vec3(c->p.x - pos.x, 0, c->p.z - pos.z)) < 150.f) procIndex++;
            }
        }
        // steering
        Vec3 d = target - pos;
        float wantYaw = yawOf(d), wantPitch = clampf(pitchOf(d), -0.7f, 0.7f);
        float gy = terrain::groundY(pos.x, pos.z);
        float ahead = terrain::groundY(pos.x + fwd().x * 150.f, pos.z + fwd().z * 150.f);
        if (pos.y > std::min(gy, ahead) - 70.f) wantPitch = 0.5f;            // pull up near ground
        float dyaw = angleTo(ori.y, wantYaw);
        float tr = turnRate * (mode == 1 ? 1.3f : 1.f);
        ori.y = approachAngle(ori.y, wantYaw, tr);
        ori.x += clampf(wantPitch - ori.x, -diveRate * 3.f, diveRate * 3.f);
        roll += (clampf(-dyaw * 2.5f, -1.1f, 1.1f) - roll) * 0.08f;
        ori.z = roll; syncRot();
        vel = fwd() * speed; pos += vel;
        // guns
        if (cool > 0) cool--;
        if (mode == 1 && pAlive && cool <= 0) {
            Vec3 tp = p->pos - pos; float dist = length(tp);
            if (dist < 1400.f && dot(normalize(tp), fwd()) > 0.97f) {
                int rate = (int)(fireRate * (w.difficulty == 0 ? 1.6f : w.difficulty == 2 ? 0.8f : 1.f));
                cool = std::max(2, rate);
                for (auto& g : guns) fireBullet(w, this, toWorld(g), fwd(), 0, speed, TEAM_ENEMY);
                if (!wsnd.empty()) { Vec3 pp = pos; audio::gunShot(gunSnd, wsnd, &pp, age, cool + 6, true); }
            }
        }
        { Vec3 pp = pos; audio::gunUpdate(gunSnd, &pp, age); }
        if (!esnd.empty()) {
            float camDist = length(pos - render::cameraPos());
            if (engineVoice < 0 || !audio::playing(engineVoice)) { Vec3 pp = pos; if (camDist < 1500) engineVoice = audio::playNamed(esnd, &pp); }
            else if (camDist > 1800) { audio::stop(engineVoice); engineVoice = -1; }   // out of earshot: free the voice
            else audio::updateNamed(engineVoice, esnd, pos, 1.f);
        }
        if (hp < maxHp * 0.4f && age % 3 == 0) spawnSmoke(w, pos, 2.f, 30);
    }
    void die(World& w, Entity* k) override {
        if (dead) return;
        dead = true; crashing = true; registered = false;
        if (destroyedByPlayer) w.addScore(score);
        w.explosion(pos, "small", this);
        if (!dropPowerup.empty()) w.spawnPowerup(dropPowerup, pos);
        (void)k;
    }
    bool isTarget() const override { return registered && !dead; }
    void draw(World& w) override {
        if (stealth) {
            if (model && model->gpu) render::drawMesh(*model->gpu, rot, pos, 1, BLEND_SOFTADD, 0.35f, 0.35f, 0.4f, 1, false);
            return;
        }
        Entity::draw(w);
        if (prop) drawPropellers(*this, prop, props, spin);
        else for (auto& pp : props) drawPropDisc(*this, pp, spin, 2.2f);
    }
    ~Plane() { if (engineVoice >= 0) audio::stop(engineVoice); audio::gunStop(gunSnd); }
};

// ======================================================================== factory
static std::vector<ExplosionPoint> parseExplosions(const EntDef* d) {
    std::vector<ExplosionPoint> r;
    for (auto* kv : d->all("explosionpoint")) {
        ExplosionPoint e; if (!kv->args.empty()) e.off = parseVec(kv->args[0]);
        e.size = kv->args.size() > 1 ? lower(kv->args[1]) : "small";
        if (kv->args.size() > 2) e.a = atoi(kv->args[2].c_str());
        if (kv->args.size() > 3) e.b = atoi(kv->args[3].c_str());
        if (kv->args.size() > 4) e.c = atoi(kv->args[4].c_str());
        r.push_back(e);
    }
    return r;
}
static int bulletType(const std::string& s) {
    std::string t = lower(s);
    if (t == "machinegun") return 0; if (t == "laserbullet") return 1; if (t == "glowbullet") return 2;
    if (t == "smallcannonbullet") return 3; if (t == "mediumcannonbullet") return 4; if (t == "lightmissile") return 6;
    if (t == "normalmissile") return 7; if (t == "seekingmissile") return 8; return 0;
}

Entity* createEntity(World& w, const std::string& nameIn, const Vec3& pos, const Vec3& ori) {
    std::string name = lower(nameIn);
    const EntDef* d = defs::entity(name);
    if (!d) { logf("unknown entity %s", name.c_str()); return nullptr; }
    if (d->cls == "player") return createPlayer(w, name, pos, ori);
    Entity* e = nullptr; const std::string& c = d->cls;
    if (c == "building" || c == "powergenerator") {
        auto* b = new Building(); b->ruin = M(d, "ruinmesh");
        for (auto* kv : d->all("chimney")) if (!kv->args.empty()) b->chimneys.push_back({parseVec(kv->args[0]), kv->args.size() > 1 ? atoi(kv->args[1].c_str()) : 3000});
        e = b;
    } else if (c == "cannon") {
        auto* k = new Cannon(); k->base = M(d, "basemesh"); k->barrel = M(d, "mesh2");
        k->towerY = d->num("towery"); k->barrelY = d->num("barrely");
        k->yawSpeed = d->num("yspeed", 0.03f); k->pitchSpeed = d->num("xspeed", 0.03f);
        k->pitchMin = d->num("barrelpitchrange", 0, 0); k->pitchMax = d->num("barrelpitchrange", 80, 1);
        k->range = d->num("firerange", 5000); k->fireRate = (int)d->num("firerate", 50);
        k->oneAtATime = d->str("firetype") == "oneatatime"; k->snd = d->str("weaponsound");
        for (auto* kv : d->all("gunpoint")) if (kv->args.size() >= 2) k->guns.push_back({parseVec(kv->args[0]), bulletType(kv->args[1]), kv->args.size() > 2 ? (float)atof(kv->args[2].c_str()) : -1.f});
        k->tyaw = 0; e = k;
    } else if (c == "car") {
        auto* k = new Car(); k->speed = d->num("speed", 0.6f); k->turn = d->num("turningrate", 0.1f); e = k;
    } else if (c == "ship" || c == "speedboat") {
        auto* s = new Ship(); s->speed = d->num("speed", 0.3f); s->turn = d->num("turningrate", 0.005f);
        s->carrier = d->has("playercarrier"); if (s->carrier) s->team = TEAM_NONE; s->sub = name.rfind("sub", 0) == 0;
        for (auto* kv : d->all("chimney")) if (!kv->args.empty()) s->chimneys.push_back({parseVec(kv->args[0]), 0});
        for (auto* kv : d->all("gun")) if (!kv->args.empty()) s->gunPts.push_back(parseVec(kv->args[0]));
        s->turretBody = M(d, "cannonbody"); s->turretHead = M(d, "cannonhead");
        s->tbPos = d->vec("cannonbodyposition"); s->thPos = d->vec("cannonheadposition");
        e = s;
    } else if (c == "floater") {
        auto* f = new Floater(); f->blinkPos = d->vec("blinkposition"); f->blinkTex = d->str("blinktexture"); f->blinkRate = (int)d->num("blinkrate"); e = f;
    } else if (c == "balloon") { e = new Balloon(); }
    else if (c == "lighttower" || c == "looker" || c == "lamppost" || c == "lightglobe") {
        auto* l = new LightTower(); l->beamPos = d->vec("beamposition"); l->beamSpeed = d->num("beamrotyspeed", 0);
        l->beamRange = d->num("beamrange", 0); l->beamTex = d->str("beamtexture");
        l->head = M(d, "headmesh"); l->headPos = d->vec("headposition"); l->rotySpeed = d->num("rotyspeed"); l->rotxSpeed = d->num("rotxspeed");
        l->lookType = (int)d->num("looktype"); l->haloPos = d->vec("halopos"); l->haloSize = d->num("halosize"); l->haloInt = d->num("halointensity");
        if (!d->has("mesh") && d->has("bodymesh")) l->model = M(d, "bodymesh");
        e = l;
    } else if (c == "powerup") {
        auto* p = new Powerup(); p->box = models::byName("powerup"); p->team = TEAM_NONE;
        for (auto& kv : d->kv) if (kv.key != "mesh") { p->weapon = kv.key; break; }
        static const std::pair<const char*, const char*> icons[] = {{"p_mgun", "pup_mgun"}, {"p_glow", "pup_glow"}, {"p_revolver", "pup_revo"},
            {"s_lightning", "pus_ligh"}, {"s_missile", "pus_miss"}, {"s_plasmablast", "pus_plas"}, {"s_crazyjacks", "pus_craz"}, {"health", "pu_heal"},
            {"life", "pu_life"}, {"rocket", "pu_rock"}, {"torpedo", "pu_torp"}, {"bomb", "pu_puls"}, {"clusterbomb", "pu_clus"}};
        for (auto& i : icons) if (p->weapon == i.first) p->icon = i.second;
        e = p;
    } else if (c == "plane") {
        auto* p = new Plane(); p->speed = d->num("speed", 5); p->turnRate = d->num("turningrate", 0.013f); p->diveRate = d->num("divingrate", 0.004f);
        p->fireRate = (int)d->num("firerate", 6); p->prop = nullptr; p->wsnd = d->str("weaponsound"); p->esnd = d->str("enginesound");
        p->stealth = d->has("stealth");
        for (int i = 1; i <= 4; i++) { std::string k = "propeller" + std::to_string(i); if (d->has(k)) p->props.push_back(d->vec(k)); }
        for (auto* kv : d->all("weapon")) if (!kv->args.empty()) p->guns.push_back(parseVec(kv->args[0]));
        e = p;
    } else if (c == "watervortex") {
        auto* b = new Building(); b->team = TEAM_NONE; e = b;
    } else {
        e = new Building();
    }
    e->def = d; e->name = name; e->pos = pos; e->ori = ori;
    e->hp = e->maxHp = d->a; e->score = (int)d->b;
    if (!e->model) e->model = M(d, "mesh");
    e->coll = defs::coll(d->str("collname"));
    e->collGround = d->flag("collflag", "ground");
    e->explosionPoints = parseExplosions(d);
    float r = 10;
    if (e->coll) { r = 0; for (auto& s : e->coll->spheres) r = std::max(r, length(s.c) + s.r); }
    else if (e->model) r = e->model->radius;
    e->radius = std::max(2.f, r);
    if (c == "plane") e->maxHp = e->hp;
    w.add(e);
    return e;
}
