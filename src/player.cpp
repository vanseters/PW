#include "game.h"
#include "terrain.h"
#include "audio.h"

// Player flight model. Structure follows player::think @0x41b3d0:
//  - orientation is kept as yaw/pitch/roll (+0xe4/+0xe0/+0xe8). Stick input feeds turn and pitch *rates*
//    (+0x14c += turn*steering*0.1*dt, +0x148 += pitch*steering*0.14*dt) which are applied as rotations in the
//    plane's own frame each tick (M = M * RotY(rate) * RotX(rate)), then decay x0.9/tick (momentum).
//    Yaw/pitch/roll are read back out of the matrix; the true roll decays x0.99/tick (self-levelling).
//  - visual bank (+0x150) += turn*steering*2.6*dt, decays x0.9/tick; drawn roll = roll + bank
//  - speed (+0x16c) steps +-0.1 per tick between entlist "speed min max"; dive boost (+0x28c) +0.07/tick up to 3
//    while the nose points down (forward.y > 0.35), else x0.96
//  - energy (+0xcc) decays by one every 32 ticks while above the nominal maximum
struct Player : Entity {
    float heading = 0, pitchA = 0, rollBase = 0, rollOff = 0, speed = 4, boost = 0, spdMin = 3.7f, spdMax = 9;
    float yawRate = 0, pitchRate = 0;   // +0x14c / +0x148
    float steerPitch = 1, steerTurn = 1;
    float energy = 100;
    int respawn = 0;              // ticks until respawn (0 = alive)
    int fireCool[3] = {0, 0, 0}, specCool = 0;
    std::vector<Vec3> weaponPos, wingSpots, windTrails, props;
    Model* prop = nullptr; float spin = 0;
    int engineVoice = -1; audio::GunSound gunSnd; std::string esnd, wsnd;
    // input
    float inPitch = 0, inTurn = 0; bool inFire = false, inSpecial = false, inUp = false, inDown = false, inCyclePri = false, inCycleSec = false; int inSel = -1;
    // carrier take-off / landing
    int takeoffT = -1; Entity* carrier = nullptr; Vec3 deckLocal;
    int lightningVoice = -1; int landPhase = 0;
    int beamTargetId = 0;
    struct TP { Vec3 p; float a; }; std::vector<std::vector<TP>> trails; bool trailOn = false;

    void place(const Vec3& p, float yaw) { pos = p; heading = yaw; pitchA = 0; rollBase = 0; rollOff = 0; yawRate = pitchRate = 0; speed = std::max(spdMin, 4.f); boost = 0; updateRot(); }
    void updateRot() {
        Mat3 m = Mat3::rotY(heading) * Mat3::rotX(pitchA);
        rot = m * Mat3::rotZ(rollBase + rollOff);   // positive roll = right wing down
        Vec3 f = m.col(2); ori = Vec3(asinf(clampf(-f.y, -1, 1)), heading, rollBase + rollOff);
    }

    void startTakeoff(World& w, Entity* carr) {
        carrier = carr; carrierId = carr->id; takeoffT = 0;
        Model* cm = carr->model;
        float deckY = cm ? cm->bbmin.y : -15.f; float back = cm ? cm->bbmin.z * 0.55f : -60.f;
        deckLocal = Vec3(0, deckY - 1.5f, back);
        place(carr->toWorld(deckLocal), carr->ori.y); speed = 0;
        (void)w;
    }

    int carrierId = 0;
    ~Player() { if (engineVoice >= 0) audio::stop(engineVoice); audio::gunStop(gunSnd); }
    void think(World& w) override {
        spin += 1.1f;
        audio::gunUpdate(gunSnd, nullptr, age);      // stops the gun loop shortly after the last shot, whatever else happens
        carrier = w.byId(carrierId); if (!carrier) carrierId = 0;
        if (w.levelFailed) return;
        if (respawn > 0) {
            if (--respawn == 0) {
                if (w.ps.lives < 0) { respawn = 0; w.levelFailed = true; return; }
                // respawn where we died, lifted 100 units above the ground (@0x41b7af)
                float gy = std::min(terrain::groundY(pos.x, pos.z), 0.f);
                if (pos.y > gy - 100.f) pos.y = gy - 100.f;
                energy = 100; dead = false; remove = false; pitchA = 0; rollBase = rollOff = 0; yawRate = pitchRate = 0; boost = 0; speed = std::max(spdMin, 4.f);
                updateRot();
            }
            return;
        }
        // --- take-off run along the carrier deck
        if (takeoffT >= 0 && carrier) {
            takeoffT++;
            speed = std::min(spdMin + 0.5f, speed + 0.06f);
            deckLocal.z += speed;
            Model* cm = carrier->model; float front = cm ? cm->bbmax.z : 80.f;
            yawRate = pitchRate = 0;
            if (deckLocal.z < front) { pos = carrier->toWorld(deckLocal); heading = carrier->ori.y; pitchA = 0; }
            else { pitchA += 0.004f; pos += fwd() * speed; if (takeoffT > 40 && deckLocal.z > front + 60) takeoffT = -1; deckLocal.z += 0; }
            updateRot(); vel = fwd() * speed;
            engineSound(w);
            return;
        }
        // --- automatic carrier landing ("landing" script command; original state +0x460)
        if (w.landingRequested && !w.landed) {
            Entity* c = carrier;
            if (!c) for (auto& e : w.ents) if (e->def && e->def->has("playercarrier") && !e->dead) c = e.get();
            if (c) {
                carrier = c; carrierId = c->id;
                Model* cm = c->model; float deckY = cm ? cm->bbmin.y - 1.5f : -16.f, back = cm ? cm->bbmin.z * 0.6f : -60.f;
                Vec3 touch = c->toWorld(Vec3(0, deckY, back)), approach = c->toWorld(Vec3(0, deckY - 40.f, back - 700.f));
                Vec3 tgt = landPhase == 0 ? approach : touch;
                if (landPhase == 0 && length(approach - pos) < 120.f) landPhase = 1;
                Vec3 d = tgt - pos; float want = atan2f(d.x, d.z), wantP = atan2f(-d.y, sqrtf(d.x * d.x + d.z * d.z));
                yawRate = pitchRate = 0; rollBase *= 0.95f; rollOff *= 0.9f;
                heading += clampf(wrapAngle(want - heading), -0.03f, 0.03f);
                pitchA += clampf(wantP - pitchA, -0.02f, 0.02f);
                speed = std::max(spdMin, speed - 0.02f); boost = 0;
                updateRot(); vel = fwd() * speed; pos += vel;
                if (landPhase == 1 && length(touch - pos) < 18.f) {
                    w.landed = true; takeoffT = -1; deckLocal = Vec3(0, deckY, back); landPhase = 2;
                }
                engineSound(w);
                return;
            }
        }
        if (landPhase == 2 && carrier) {   // rolling out on the deck
            speed = std::max(0.f, speed - 0.08f); deckLocal.z += speed;
            pos = carrier->toWorld(deckLocal); heading = carrier->ori.y; pitchA = 0; rollOff *= 0.8f; rollBase = 0; yawRate = pitchRate = 0; updateRot(); vel = Vec3();
            return;
        }
        // --- weapons selection
        PlayerState& s = w.ps;
        if (inCyclePri) { for (int i = 1; i <= PRI_COUNT; i++) { int n = (s.primary + i) % PRI_COUNT; if (s.primaryLevel[n] > 0) { s.primary = n; break; } } }
        if (inCycleSec) { for (int i = 1; i <= SEC_COUNT; i++) { int n = (s.secondary + i + SEC_COUNT) % SEC_COUNT; if (s.secondaryLevel[n] > 0) { s.secondary = n; break; } } }
        if (inSel >= 0 && inSel < SPC_COUNT) s.special = inSel;
        // --- speed
        if (inUp && speed < spdMax) speed = std::min(spdMax, speed + 0.1f);
        if (inDown && speed > spdMin) speed = std::max(spdMin, speed - 0.1f);
        // --- steering (@0x41c291): stick input builds up turn/pitch rates, which act in the plane's own frame
        yawRate += inTurn * steerTurn * 0.1f * THINK_DT;
        rollOff += inTurn * steerTurn * 2.6f * THINK_DT;        // visual bank: into the turn
        pitchRate += inPitch * steerPitch * 0.14f * THINK_DT;
        {
            Mat3 M = Mat3::rotY(heading) * Mat3::rotX(pitchA) * Mat3::rotZ(rollBase) * Mat3::rotY(yawRate) * Mat3::rotX(pitchRate);
            // read yaw / pitch / roll back out of the matrix (@0x41c3ac)
            Vec3 fw = M.col(2);
            float horiz = sqrtf(fw.x * fw.x + fw.z * fw.z);
            if (horiz > 1e-6f) heading = atan2f(fw.x, fw.z);
            pitchA = atan2f(-fw.y, horiz);
            Mat3 R = Mat3::rotX(-pitchA) * Mat3::rotY(-heading) * M;   // = RotZ(roll)
            rollBase = atan2f(R.m[3], R.m[0]);
        }
        // stall: nose falls when flying slowly straight up (@0x41c742)
        Mat3 m = Mat3::rotY(heading) * Mat3::rotX(pitchA);
        Vec3 f = m.col(2);
        if (f.y < -0.75f && speed < spdMin + 0.6f) { pitchRate -= 0.171f * THINK_DT; pitchA -= 0.02f * THINK_DT; }
        rollBase *= 0.99f; rollOff *= 0.9f;
        yawRate *= 0.9f; pitchRate *= 0.9f;                      // momentum fades (@0x41cbea)
        // altitude ceiling
        if (pos.y < -1800.f && f.y < 0) pitchA -= 0.01f;
        // dive boost
        if (f.y > 0.35f) boost = std::min(3.f, boost + 0.07f); else boost *= 0.96f;
        updateRot();
        vel = fwd() * (speed + boost);
        pos += vel;
        // --- ground / water contact
        float gy = terrain::groundY(pos.x, pos.z);
        for (auto& ws : wingSpots) {
            Vec3 wp = toWorld(ws);
            if (wp.y > terrain::groundY(wp.x, wp.z) - 0.5f && pos.y < gy - 1.f) {
                // wing scrapes: push up and level out, sparks
                pitchA += 0.03f; rollOff *= 0.15f; energy -= 1.f;
                spawnSprite(w, wp, "sigtekorn", 3.f, 6, BLEND_ADD);
            }
        }
        if (pos.y > gy - 1.f) {
            if (gy > -0.5f) spawnSplash(w, pos);
            energy = 0;
        }
        // collisions with solid objects
        for (auto& e : w.ents) {
            if (e.get() == this || e->kind != K_OBJECT || !e->collides() || e->team == TEAM_NONE) continue;
            if (e.get() == carrier || e->dead) continue;
            if (length2(e->pos - pos) > (e->radius + 20) * (e->radius + 20)) continue;
            if (e->sphereHit(pos, 3.f)) { e->hit(w, 50.f, this, pos); energy -= 40.f; }
        }
        // --- energy
        if (energy > 100 && (age & 31) == 0) energy -= 1;
        if (energy < 50 && age % 4 == 0) spawnSmoke(w, toWorld(Vec3(0, 0, -3)), 2.f, 30);
        if (energy <= 0) { crash(w); return; }
        // --- weapons
        for (auto& c : fireCool) if (c > 0) c--;
        if (specCool > 0) specCool--;
        if (inFire) firePrimary(w), fireSecondary(w);
        else audio::gunStop(gunSnd);
        if (!inFire || s.secondary != SEC_LIGHTNING) beamTargetId = 0;
        if (inSpecial && specCool <= 0) fireSpecial(w);
        // wing-tip wind trails (ribbons) while turning hard
        trailOn = fabsf(rollOff) > 0.5f || fabsf(inPitch) > 0.7f;
        for (size_t i = 0; i < windTrails.size(); i++) {
            if (trails.size() < windTrails.size()) trails.resize(windTrails.size());
            auto& tr = trails[i];
            tr.push_back({toWorld(windTrails[i]), trailOn ? 1.f : 0.f});
            if (tr.size() > 14) tr.erase(tr.begin());
        }
        engineSound(w);
    }

    void engineSound(World&) {
        float pitch = (speed - 4.f) * 0.1f + 1.f;
        if (energy < 40 && g_rng.next() % 100 < 5) pitch *= 0.3f + g_rng.f() * 0.2f;
        if (engineVoice < 0 || !audio::playing(engineVoice)) engineVoice = audio::playNamed(esnd.empty() ? "engine1" : esnd, nullptr, pitch);
        else audio::updateNamed(engineVoice, esnd.empty() ? "engine1" : esnd, render::cameraPos(), pitch);
    }

    void crash(World& w) {
        w.explosion(pos, "big", this);
        spawnDebris(w, pos, 10, 1.f);
        dead = true; respawn = 200; w.ps.lives--;
        if (engineVoice >= 0) audio::stop(engineVoice), engineVoice = -1;
        audio::gunStop(gunSnd);
        // lose weapon power on death
        for (int i = 0; i < PRI_COUNT; i++) w.ps.primaryLevel[i] = std::max(i == 0 ? 1 : 0, w.ps.primaryLevel[i] - 1);
        if (w.ps.primaryLevel[w.ps.primary] == 0) w.ps.primary = PRI_MGUN;
        for (int i = 0; i < SEC_COUNT; i++) w.ps.secondaryLevel[i] = std::max(0, w.ps.secondaryLevel[i] - 1);
        if (w.ps.secondary >= 0 && w.ps.secondaryLevel[w.ps.secondary] == 0) w.ps.secondary = SEC_NONE;
    }

    void firePrimary(World& w) {
        PlayerState& s = w.ps; int lvl = std::max(1, s.primaryLevel[s.primary]);
        static const int rate[PRI_COUNT] = {3, 6, 14};
        if (fireCool[0] > 0) return;
        fireCool[0] = std::max(1, rate[s.primary] - (s.primary == PRI_REVOLVER ? (lvl - 1) * 4 : (lvl - 1)));
        int type = s.primary == PRI_MGUN ? 0 : s.primary == PRI_GLOW ? 2 : 5;
        int pairs = std::min((int)weaponPos.size(), lvl);
        if (pairs == 0) pairs = 1;
        for (int i = 0; i < pairs; i++) {
            Vec3 wp = i < (int)weaponPos.size() ? weaponPos[i] : Vec3(-2, 0, 0);
            for (float sx : {-1.f, 1.f}) {
                Vec3 lp(fabsf(wp.x) * sx, wp.y, wp.z + 2.f);
                fireBullet(w, this, toWorld(lp), fwd(), type, speed + boost, TEAM_PLAYER);
            }
        }
        spawnSprite(w, toWorld(Vec3(0, 0, 5)), "muzzleflash", 2.5f, 2, BLEND_ADD);
        audio::gunShot(gunSnd, s.primary == PRI_MGUN ? (wsnd.empty() ? "mgun_1" : wsnd) : s.primary == PRI_GLOW ? "mgun_2" : "revo", nullptr, age, 8, false);
    }
    void fireSecondary(World& w) {
        PlayerState& s = w.ps; if (s.secondary < 0) return; int lvl = std::max(1, s.secondaryLevel[s.secondary]);
        if (fireCool[1] > 0) return;
        switch (s.secondary) {
        case SEC_LIGHTNING: {
            fireCool[1] = 2;
            Entity* t = w.findNearestTarget(pos + fwd() * 200.f, TEAM_PLAYER, 300.f + 100.f * lvl);
            if (t && dot(normalize(t->pos - pos), fwd()) > 0.7f) { beamTargetId = t->id; t->hit(w, 0.35f * lvl, this, t->pos); }
            else beamTargetId = 0;
            if (lightningVoice < 0 || !audio::playing(lightningVoice)) lightningVoice = audio::playNamed("zap");
            break; }
        case SEC_CRAZY: {
            fireCool[1] = 22;
            for (int i = 0; i < 2 + lvl * 2; i++) {
                Mat3 r = rot * Mat3::rotY(g_rng.range(-0.25f, 0.25f)) * Mat3::rotX(g_rng.range(-0.25f, 0.25f));
                fireMissile(w, this, toWorld(Vec3(0, 1, 3)), r, 10, nullptr, TEAM_PLAYER, speed + 6.f);
            }
            audio::playNamed("crazy"); break; }
        case SEC_MISSILE: {
            fireCool[1] = 28 - lvl * 4;
            Entity* t = lvl >= 3 ? w.findNearestTarget(pos + fwd() * 600.f, TEAM_PLAYER, 1500.f) : nullptr;
            fireMissile(w, this, toWorld(Vec3(0, 1.5f, 3)), rot, lvl >= 3 ? 8 : 7, t, TEAM_PLAYER, speed + 4.f);
            if (lvl >= 2) fireMissile(w, this, toWorld(Vec3(0, 1.5f, 3)), rot * Mat3::rotY(0.05f), lvl >= 3 ? 8 : 7, t, TEAM_PLAYER, speed + 4.f);
            audio::playNamed("lillemis"); break; }
        case SEC_PLASMA: {
            fireCool[1] = 34;
            int n = 4 + lvl * 4;
            for (int i = 0; i < n; i++) {
                float a = TWO_PI * i / n;
                Vec3 dir = normalize(fwd() * 3.f + rot.col(0) * cosf(a) + rot.col(1) * sinf(a));
                fireBullet(w, this, pos + fwd() * 4.f, dir, 9, speed, TEAM_PLAYER);
            }
            audio::playNamed("plasma"); break; }
        }
    }
    void fireSpecial(World& w) {
        PlayerState& s = w.ps; int& n = s.specialCount[s.special];
        if (n <= 0) return;
        n--; specCool = 20;
        switch (s.special) {
        case SPC_ROCKET: fireMissile(w, this, toWorld(Vec3(0, 2, 0)), rot, 11, nullptr, TEAM_PLAYER, speed + 3.f); audio::playNamed("missile"); break;
        case SPC_TORPEDO: fireMissile(w, this, toWorld(Vec3(0, 2.5f, 0)), Mat3::rotY(heading), 12, nullptr, TEAM_PLAYER, speed); audio::playNamed("dropbomb"); break;
        case SPC_PULSE: fireMissile(w, this, toWorld(Vec3(0, 2.5f, 0)), rot, 13, nullptr, TEAM_PLAYER, speed); audio::playNamed("dropbomb"); break;
        case SPC_CLUSTER:
            for (int i = 0; i < 5; i++) fireMissile(w, this, toWorld(Vec3((i - 2) * 1.5f, 2, 0)), rot * Mat3::rotY((i - 2) * 0.06f), 14, nullptr, TEAM_PLAYER, speed + 3.f);
            audio::playNamed("cluster"); break;
        }
    }

    void hit(World& w, float dmg, Entity* src, const Vec3& at) override {
        if (respawn > 0 || takeoffT >= 0) return;
        float k = w.difficulty == 0 ? 0.6f : w.difficulty == 2 ? 1.4f : 1.f;
        energy -= dmg * k; flash = 0.5f;
        extern void chatter(World&, int); if (dmg >= 4.f) chatter(w, 5);
        (void)src; (void)at;
    }
    void draw(World& w) override {
        if (respawn > 0) return;
        Entity::draw(w);
        for (auto& pp : props) drawPropDisc(*this, pp, spin, 2.4f);
        static Texture* trailTex = render::texture(defs::bmpFile("smoketrail"));
        for (auto& tr : trails) {
            for (size_t i = 1; i < tr.size(); i++) {
                float a0 = tr[i - 1].a * (float)(i - 1) / tr.size(), a1 = tr[i].a * (float)i / tr.size();
                if (a0 + a1 <= 0.01f) continue;
                Vec3 d = tr[i].p - tr[i - 1].p, side = normalize(cross(d, render::cameraPos() - tr[i].p)) * 0.35f;
                Vec3 q[4] = {tr[i - 1].p - side, tr[i].p - side, tr[i].p + side, tr[i - 1].p + side}; // u along the ribbon, v across
                float a = (a0 + a1) * 0.5f * 0.6f;
                render::drawQuad3D(q, trailTex, BLEND_ADD, a, a, a, 1, false);
            }
        }
        Entity* beamTarget = w.byId(beamTargetId);
        if (beamTarget && !beamTarget->dead) {
            Vec3 a = toWorld(Vec3(0, 0, 5)), b = beamTarget->pos;
            Vec3 prev = a;
            for (int i = 1; i <= 8; i++) {
                Vec3 p = lerp(a, b, i / 8.f) + (i < 8 ? Vec3(g_rng.range(-3, 3), g_rng.range(-3, 3), g_rng.range(-3, 3)) : Vec3());
                render::drawLine3D(prev, p, 0.5f, 0.6f, 1.f, 1, BLEND_ADD); prev = p;
            }
        }
    }
    bool isTarget() const override { return false; }
};

Entity* createPlayer(World& w, const std::string& name, const Vec3& pos, const Vec3& ori) {
    const EntDef* d = defs::entity(name);
    auto* p = new Player(); p->def = d; p->name = name; p->team = TEAM_PLAYER; p->kind = K_OBJECT;
    if (d) {
        p->model = models::byName(d->str("mesh")); p->prop = nullptr;
        for (int i = 1; i <= 4; i++) { std::string k = "propeller" + std::to_string(i); if (d->has(k)) p->props.push_back(d->vec(k)); }
        p->steerPitch = d->num("steering", 1, 0); p->steerTurn = d->num("steering", 1, 1);
        p->spdMin = d->num("speed", 3.7f, 0); p->spdMax = d->num("speed", 9.f, 1);
        for (auto* kv : d->all("wingspot")) p->wingSpots.push_back(parseVec(kv->args[0]));
        for (auto* kv : d->all("windtrail")) p->windTrails.push_back(parseVec(kv->args[0]));
        if (auto* kv = d->find("weaponpos")) for (auto& a : kv->args) p->weaponPos.push_back(parseVec(a));
        p->coll = defs::coll(d->str("collname")); p->esnd = d->str("enginesound"); p->wsnd = d->str("weaponsound");
    }
    p->radius = 6; p->hp = p->maxHp = 100;
    p->place(pos, ori.y);
    w.add(p); w.player = p;
    return p;
}

void playerInput(Entity* e, float pitch, float turn, bool fire, bool special, bool up, bool down, int sel, bool cp, bool cs) {
    Player* p = dynamic_cast<Player*>(e); if (!p) return;
    p->inPitch = clampf(pitch, -1, 1); p->inTurn = clampf(turn, -1, 1); p->inFire = fire; p->inSpecial = special;
    p->inUp = up; p->inDown = down; p->inSel = sel; p->inCyclePri = cp; p->inCycleSec = cs;
    if (p->takeoffT >= 0) { p->inPitch = 0; p->inTurn = 0; }
}
float playerEnergy(Entity* e) { Player* p = dynamic_cast<Player*>(e); return p ? std::max(0.f, p->energy) : 0; }
float playerSpeed(Entity* e) { Player* p = dynamic_cast<Player*>(e); return p ? p->speed + p->boost : 0; }
bool playerRespawning(Entity* e) { Player* p = dynamic_cast<Player*>(e); return p && p->respawn > 0; }
void playerHeal(Entity* e, float v) { Player* p = dynamic_cast<Player*>(e); if (p) p->energy += v; }
void playerTakeoff(World& w, Entity* carrier) { Player* p = dynamic_cast<Player*>(w.player); if (p && carrier) p->startTakeoff(w, carrier); }
bool playerOnDeck(Entity* e) { Player* p = dynamic_cast<Player*>(e); return p && p->takeoffT >= 0; }
