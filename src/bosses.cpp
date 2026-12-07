// Theme bosses. The original builds each boss from its "b?_" part meshes (constructors @0x402e70 bc_, @0x4044b0 bf_,
// @0x406fa0 bs_, @0x4097c0 bt_, @0x40ce50 bz_). Parts listed here use the meshes' own coordinates where the art is
// authored in body space; gun turrets are mounted on the hull.
#include "game.h"
#include "terrain.h"
#include "audio.h"

struct Boss;
struct BossTurret : Entity {
    Boss* boss = nullptr; Model* barrel = nullptr; Vec3 local; float yaw = 0, pitch = 0.2f; int cool = 0, rate = 40; int bullet = 3; float range = 2500;
    void think(World& w) override;
    void draw(World& w) override;
    // turrets stay in the world as wrecks so the boss can keep referring to them
    void die(World& w, Entity* k) override { if (dead) return; dead = true; registered = false; if (destroyedByPlayer) w.addScore(score); w.explosion(pos, "small", this); (void)k; }
    bool collides() const override { return !dead; }
};

struct Boss : Entity {
    int theme = 1; std::vector<Model*> parts; std::vector<BossTurret*> turrets; float t = 0; Vec3 home; bool flying = false, sub = false, ground = false;
    float spin = 0; Model* prop = nullptr; int dying = 0;
    void think(World& w) override {
        t += THINK_DT;
        if (dying > 0) {
            if (dying % 6 == 0) w.explosion(toWorld(Vec3(g_rng.range(-1, 1) * radius * 0.6f, -g_rng.range(0, 30), g_rng.range(-1, 1) * radius * 0.6f)), "big", this);
            if (sub || theme == 4) { pos.y += 0.3f; }
            if (flying) { pos.y += 1.2f; ori.z += 0.01f; }
            syncRot();
            if (++dying > 160) { remove = true; for (auto* tt : turrets) { tt->remove = true; tt->dead = true; } }
            return;
        }
        Entity* p = w.player;
        if (flying) {
            // circle the arena around the player
            Vec3 c = p ? p->pos : home; float r = 700.f;
            Vec3 want = c + Vec3(sinf(t * 0.15f) * r, -250.f + sinf(t * 0.4f) * 60.f, cosf(t * 0.15f) * r);
            Vec3 d = want - pos; float dl = length(d);
            if (dl > 1) { Vec3 mv = d / dl * std::min(dl, 3.2f); pos += mv; ori.y = atan2f(mv.x, mv.z); }
            spin += 0.8f;
        } else if (sub) {
            float s = sinf(t * 0.2f); pos.y = s > -0.3f ? 0.f : 30.f;
            ori.y += 0.0015f; pos += Vec3(sinf(ori.y), 0, cosf(ori.y)) * 0.6f;
        } else if (theme == 4) {
            ori.y += 0.001f; pos += Vec3(sinf(ori.y), 0, cosf(ori.y)) * 0.4f; pos.y = 0;
        } else if (ground && p) {
            Vec3 d = p->pos - pos; d.y = 0;
            if (length(d) > 600.f) { float want = atan2f(d.x, d.z); float dd = wrapAngle(want - ori.y); ori.y += clampf(dd, -0.004f, 0.004f); pos += Vec3(sinf(ori.y), 0, cosf(ori.y)) * 0.5f; }
            pos.y = terrain::groundY(pos.x, pos.z);
        }
        syncRot();
        // body becomes vulnerable once all turrets are gone
        bool armed = false; for (auto* tt : turrets) if (!tt->dead) armed = true;
        if (!armed && age % 40 == 0 && p && !playerRespawning(p)) fireMissile(w, this, toWorld(Vec3(0, -radius * 0.2f, 0)), Mat3::fromEuler(Vec3(0.3f, atan2f(p->pos.x - pos.x, p->pos.z - pos.z), 0)), 8, p, TEAM_ENEMY, 6.f);
    }
    void hit(World& w, float dmg, Entity* src, const Vec3& at) override {
        bool armed = false; for (auto* tt : turrets) if (!tt->dead) armed = true;
        Entity::hit(w, armed ? dmg * 0.15f : dmg, src, at);
    }
    void die(World& w, Entity* k) override {
        if (dead) return; dead = true; registered = false; dying = 1;
        if (destroyedByPlayer) w.addScore(score);
        (void)k;
    }
    void draw(World& w) override {
        if (sub && pos.y > 20) return;
        Entity::draw(w);
        for (auto* m : parts) if (m && m->gpu) render::drawMesh(*m->gpu, rot, pos);
        (void)spin;
    }
    bool isTarget() const override { return registered && !dead; }
};

void BossTurret::think(World& w) {
    pos = boss->toWorld(local); rot = boss->rot;
    if (boss->dead) { dead = true; registered = false; }
    if (dead) { if (age % 5 == 0 && !boss->remove) spawnSmoke(w, pos, 4.f, 50); return; }
    Entity* p = w.player; if (!p || playerRespawning(p)) return;
    Vec3 d = p->pos + p->vel * 12.f - pos; float dist = length(d);
    float wantYaw = atan2f(d.x, d.z) - boss->ori.y, wantPitch = clampf(atan2f(-d.y, sqrtf(d.x * d.x + d.z * d.z)), -0.1f, 1.3f);
    yaw += clampf(wrapAngle(wantYaw - yaw), -0.04f, 0.04f); pitch += clampf(wantPitch - pitch, -0.03f, 0.03f);
    if (--cool <= 0 && dist < range) {
        cool = (int)(rate * (w.difficulty == 0 ? 1.4f : w.difficulty == 2 ? 0.75f : 1.f));
        Mat3 r = Mat3::fromEuler(Vec3(pitch, yaw + boss->ori.y, 0));
        if (bullet >= 6) fireMissile(w, this, pos + r.col(2) * 6.f, r, bullet, p, TEAM_ENEMY, 6.f);
        else fireBullet(w, this, pos + r.col(2) * 6.f, r.col(2), bullet, 24.f, TEAM_ENEMY);
        Vec3 pp = pos; audio::playNamed(bullet >= 6 ? "missile" : "aagun1", &pp);
    }
}
void BossTurret::draw(World&) {
    if (boss->sub && boss->pos.y > 20) return;
    float f = dead ? 0.35f : (flash > 0 ? 1 + flash : 1);
    Mat3 ry = boss->rot * Mat3::rotY(yaw);
    if (model && model->gpu) render::drawMesh(*model->gpu, ry, pos, 1, BLEND_OPAQUE, f, f, f);
    if (barrel && barrel->gpu) render::drawMesh(*barrel->gpu, Mat3::fromEuler(Vec3(pitch, yaw + boss->ori.y, 0)), pos + ry * Vec3(0, -3, 0), 1, BLEND_OPAQUE, f, f, f);
}

static BossTurret* turret(World& w, Boss* b, const char* base, const char* barrel, Vec3 local, int bullet, int rate, float hp, int score) {
    auto* t = new BossTurret(); t->boss = b; t->model = models::byName(base); t->barrel = *barrel ? models::byName(barrel) : nullptr;
    t->local = local; t->bullet = bullet; t->rate = rate; t->hp = t->maxHp = hp; t->score = score; t->registered = true; t->team = TEAM_ENEMY;
    t->radius = t->model ? std::max(4.f, t->model->radius) : 6.f; t->pos = b->toWorld(local);
    w.add(t); b->turrets.push_back(t); return t;
}

Entity* spawnBoss(World& w, int theme) {
    auto* b = new Boss(); b->theme = theme; b->team = TEAM_ENEMY; b->registered = true; b->score = 5000 * theme;
    Vec3 start = w.playerStart; float yaw = w.playerStartOri.y;
    Vec3 ahead = start + Vec3(sinf(yaw), 0, cosf(yaw)) * 1800.f;
    switch (theme) {
    case 1: // bt: armoured land fortress with turret, twin heavy guns and plasma
        b->model = models::byName("bt_body"); b->ground = true; b->hp = b->maxHp = 400; b->coll = nullptr;
        b->pos = Vec3(ahead.x, terrain::groundY(ahead.x, ahead.z), ahead.z);
        b->parts = {models::byName("bt_tow1"), models::byName("bt_tow2")};
        b->ori.y = yaw + PI; b->syncRot(); w.add(b);
        turret(w, b, "bt_lgun", "", Vec3(-22, -20, 10), 9, 30, 60, 500);
        turret(w, b, "bt_rgun", "", Vec3(22, -20, 10), 9, 30, 60, 500);
        turret(w, b, "bt_mgun", "", Vec3(0, -30, 0), 4, 15, 40, 400);
        break;
    case 2: // bz: armed airship-fortress circling the player
        b->model = models::byName("bz_body"); b->flying = true; b->hp = b->maxHp = 300; b->coll = defs::coll("bz_body");
        b->pos = ahead + Vec3(0, -300, 0);
        b->parts = {models::byName("bz_tower"), models::byName("bz_t_l"), models::byName("bz_t_r"), models::byName("bz_c_f"), models::byName("bz_c_l"), models::byName("bz_c_r")};
        b->syncRot(); w.add(b);
        turret(w, b, "bz_g_d", "bz_g_f", Vec3(0, 2, 18), 3, 20, 40, 400);
        turret(w, b, "bz_g_s", "bz_g_sm", Vec3(-9, -10, -8), 4, 26, 40, 400);
        turret(w, b, "bz_g_s", "bz_g_sm", Vec3(9, -10, -8), 4, 26, 40, 400);
        break;
    case 3: // bs: U-boat that surfaces to fire
        b->model = models::byName("bs_body"); b->sub = true; b->hp = b->maxHp = 500; b->coll = nullptr;
        b->pos = Vec3(ahead.x, 0, ahead.z); b->parts = {models::byName("bs_tow")}; b->syncRot(); w.add(b);
        turret(w, b, "bs_gun", "", Vec3(0, -24, 110), 4, 24, 70, 600);
        turret(w, b, "bs_gun", "", Vec3(0, -24, -110), 4, 24, 70, 600);
        turret(w, b, "bs_gun", "", Vec3(0, -40, 20), 7, 70, 70, 600);
        break;
    case 4: // bc: battleship with heavy, medium and light gun mounts
        b->model = models::byName("bc_body"); b->hp = b->maxHp = 800; b->coll = defs::coll("bc_body");
        b->pos = Vec3(ahead.x, 0, ahead.z);
        b->parts = {models::byName("bc_tower"), models::byName("bc_horn1"), models::byName("bc_horn2"), models::byName("bc_low1"), models::byName("bc_low2")};
        b->ori.y = yaw + PI * 0.5f; b->syncRot(); w.add(b);
        turret(w, b, "bc_b_g", "bc_b_b", Vec3(0, -53, 250), 4, 30, 80, 700);
        turret(w, b, "bc_b_g", "bc_b_b", Vec3(0, -53, -80), 4, 30, 80, 700);
        turret(w, b, "bc_m_g", "bc_m_b", Vec3(-60, -45, 100), 3, 18, 50, 500);
        turret(w, b, "bc_m_g", "bc_m_b", Vec3(60, -45, 100), 3, 18, 50, 500);
        turret(w, b, "bc_b1_g", "bc_b1_b", Vec3(-50, -40, 20), 7, 80, 40, 400);
        turret(w, b, "bc_b2_g", "bc_b2_b", Vec3(50, -40, 20), 7, 80, 40, 400);
        break;
    default: // bf: island fortress with four arms and a radar tower
        b->model = models::byName("bf_body"); b->hp = b->maxHp = 1200; b->coll = nullptr;
        b->pos = Vec3(ahead.x, terrain::groundY(ahead.x, ahead.z), ahead.z);
        b->parts = {models::byName("bf_tower"), models::byName("bf_arm_1"), models::byName("bf_arm_2"), models::byName("bf_arm_3"), models::byName("bf_arm_4")};
        b->syncRot(); w.add(b);
        turret(w, b, "bf_b_g", "bf_b_b", Vec3(-55, -72, 140), 4, 26, 90, 800);
        turret(w, b, "bf_b_g", "bf_b_b", Vec3(-90, -62, -100), 4, 26, 90, 800);
        turret(w, b, "bf_m_g", "bf_m_b", Vec3(60, -55, -160), 3, 16, 60, 600);
        turret(w, b, "bf_m_g", "bf_m_b", Vec3(105, -82, 10), 7, 60, 60, 600);
        turret(w, b, "bf_s_g", "bf_s_b", Vec3(-40, -200, -55), 6, 50, 40, 500);
        break;
    }
    b->radius = b->model ? b->model->radius : 60.f;
    b->explosionPoints = {{Vec3(0, -10, 0), "big"}};
    return b;
}

bool bossAlive(World& w) {
    for (auto& e : w.ents) if (dynamic_cast<Boss*>(e.get()) && !e->remove) return true;
    for (auto& e : w.spawnQueue) if (dynamic_cast<Boss*>(e.get())) return true;
    return false;
}
