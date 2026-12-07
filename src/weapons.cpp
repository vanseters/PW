#include "game.h"
#include "terrain.h"
#include "audio.h"

// Bullet type ids follow the original weapon-name table @0x425f90
// 0 machinegun, 1 laserbullet, 2 glowbullet, 3 smallcannonbullet, 4 mediumcannonbullet, 5 revolver, 9 plasma bolt
struct Bullet : Entity {
    int type = 0, life = 45; Entity* owner = nullptr; Vec3 prev; float dmg = 1;
    void think(World& w) override {
        prev = pos; pos += vel;
        if (--life <= 0) { if (type == 3 || type == 4) w.explosion(pos, "tiny", nullptr, 0.4f); remove = true; return; }
        // flak bursts near the player
        if ((type == 3 || type == 4) && team == TEAM_ENEMY && w.player && !playerRespawning(w.player)) {
            float d = length(w.player->pos - pos);
            if (d < 35.f) { w.player->hit(w, dmg * 0.6f, owner, pos); w.explosion(pos, "tiny", nullptr, 0.5f); remove = true; return; }
        }
        if (pos.y > terrain::groundY(pos.x, pos.z)) {
            if (pos.y > -1.f && terrain::isWater(pos.x, pos.z)) spawnSplash(w, Vec3(pos.x, 0, pos.z));
            else spawnSprite(w, pos, "explosion1", 2.f, 6, BLEND_ADD);
            remove = true; return;
        }
        w.collideProjectile(this, dmg, team, prev, pos, type == 2 || type == 9 ? 2.f : 1.f, owner);
    }
    void draw(World&) override {
        switch (type) {
        case 0: render::drawLine3D(pos - normalize(vel) * 8.f, pos, 1.f, 0.85f, 0.4f, 1, BLEND_ADD); break;
        case 5: render::drawLine3D(pos - normalize(vel) * 14.f, pos, 1.f, 0.6f, 0.3f, 1, BLEND_ADD);
                render::drawBillboard(pos, 2.5f, render::texture(defs::bmpFile("bt_flar1")), BLEND_ADD); break;
        case 2: render::drawBillboard(pos, 3.5f, render::texture("bf_2"), BLEND_ADD, 0.9f, 1, 0.6f); break;
        case 9: render::drawBillboard(pos, 4.f, render::texture(defs::bmpFile("bt_plasm")), BLEND_ADD); break;
        case 1: render::drawLine3D(pos - normalize(vel) * 12.f, pos, 1.f, 0.2f, 0.2f, 1, BLEND_ADD); break;
        default: render::drawBillboard(pos, type == 4 ? 2.5f : 1.8f, render::texture(defs::bmpFile("bz_bul_s")), BLEND_ADD, 1, 0.8f, 0.5f); break;
        }
    }
    bool collides() const override { return false; }
};

void fireBullet(World& w, Entity* owner, const Vec3& p, const Vec3& dir, int type, float speedAdd, Team team) {
    auto* b = new Bullet(); b->kind = K_PROJECTILE; b->type = type; b->team = team; b->owner = owner;
    float spd = 30.f;
    switch (type) {
    case 0: spd = 32; b->dmg = team == TEAM_PLAYER ? 1.f : 1.5f; b->life = 45; break;
    case 1: spd = 36; b->dmg = 4; break;
    case 2: spd = 26; b->dmg = 2.5f; b->life = 50; break;
    case 3: spd = 22; b->dmg = 3; b->life = 120; break;
    case 4: spd = 22; b->dmg = 5; b->life = 130; break;
    case 5: spd = 40; b->dmg = 8; b->life = 40; break;
    case 9: spd = 18; b->dmg = 3; b->life = 40; break;
    }
    if (team == TEAM_ENEMY && (type == 3 || type == 4) && speedAdd > 0) spd = speedAdd;
    else if (speedAdd > 0) spd += speedAdd;
    b->pos = b->prev = p; b->vel = normalize(dir) * spd;
    if (team == TEAM_ENEMY && type <= 4) b->vel += Vec3(g_rng.range(-0.4f, 0.4f), g_rng.range(-0.4f, 0.4f), g_rng.range(-0.4f, 0.4f));
    w.add(b);
}

// Missiles: 6 lightmissile, 7 normalmissile, 8 seekingmissile, 10 crazy jack, 11 rocket, 12 torpedo, 13 pulse bomb, 14 cluster missile
struct Missile : Entity {
    int type = 7, life = 150; Entity* owner = nullptr; Entity* target = nullptr; int targetId = 0; Vec3 prev; float speed = 8, dmg = 10, turn = 0.05f;
    bool underwater = false;
    void think(World& w) override {
        prev = pos;
        target = w.byId(targetId); if (target && target->dead) target = nullptr;
        switch (type) {
        case 12: // torpedo: fall, then run just under the surface
            if (!underwater) { vel.y += 0.15f; pos += vel; if (pos.y >= 0) { if (!terrain::isWater(pos.x, pos.z)) { w.explosion(pos, "small", owner); remove = true; return; } underwater = true; pos.y = 2.f; spawnSplash(w, pos); Vec3 f = normalize(Vec3(vel.x, 0, vel.z)); vel = f * 5.f; } }
            else { pos += vel; pos.y = 2.f; if (age % 3 == 0) spawnSprite(w, Vec3(pos.x, 0, pos.z), "white_ring", 3.f, 20, BLEND_ADD, Vec3(), 0.3f); if (!terrain::isWater(pos.x, pos.z)) { w.explosion(pos, "small", owner); remove = true; return; } }
            break;
        case 13: // pulse bomb: falls, explodes only on solid ground
            vel.y += 0.15f; vel *= 0.995f; pos += vel;
            if (pos.y > terrain::groundY(pos.x, pos.z)) {
                if (terrain::isWater(pos.x, pos.z)) { spawnSplash(w, pos); remove = true; return; }
                for (int i = 0; i < 6; i++) w.explosion(pos + Vec3(g_rng.range(-60, 60), -10, g_rng.range(-60, 60)), "big", owner);
                spawnSprite(w, pos, "white_ring", 40.f, 25, BLEND_ADD, Vec3(), 14.f);
                w.damageSphere(pos, 350.f, 80.f, this, team); Vec3 pp = pos; audio::playNamed("pulseex", &pp);
                remove = true; return;
            }
            break;
        default: {
            Vec3 f = normalize(vel);
            if (type == 10) { f = normalize(f + Vec3(g_rng.range(-0.15f, 0.15f), g_rng.range(-0.15f, 0.15f), g_rng.range(-0.15f, 0.15f))); }
            if (target && (type == 8 || type == 6)) { Vec3 to = normalize(target->pos - pos); f = normalize(f + (to - f) * turn); }
            speed = std::min(speed + 0.3f, type == 11 ? 22.f : 18.f);
            vel = f * speed; pos += vel;
            if (age % 2 == 0) spawnSprite(w, pos - f * 2.f, "smoketrail", 1.5f, 16, BLEND_ADD, Vec3(0, -0.05f, 0), 0.08f);
        } }
        rot.setCol(2, normalize(vel)); rot.setCol(1, Vec3(0, 1, 0)); rot.orthonormalize();
        if (--life <= 0) { w.explosion(pos, "tiny", owner, 0.6f); remove = true; return; }
        if (type != 12 && pos.y > terrain::groundY(pos.x, pos.z)) {
            if (pos.y > -1 && terrain::isWater(pos.x, pos.z)) spawnSplash(w, pos); else w.explosion(pos, "small", owner, 0.8f);
            if (type == 11 || type == 14) w.damageSphere(pos, 40.f, dmg * 0.6f, this, team);
            remove = true; return;
        }
        if (type == 12 && underwater) {
            for (auto& e : w.ents) if (!e->dead && e->kind == K_OBJECT && e->team != team && e->team != TEAM_NONE && e->collides() && e->sphereHit(pos, 4.f)) { e->hit(w, dmg, this, pos); w.explosion(pos, "big", nullptr); remove = true; return; }
            return;
        }
        Vec3 before = pos; w.collideProjectile(this, dmg, team, prev, pos, 2.f, owner);
        if (remove) { w.explosion(before, type == 11 ? "big" : "small", nullptr, 0.7f); if (type == 11 || type == 14) w.damageSphere(before, 40.f, dmg * 0.5f, this, team); }
    }
    void draw(World&) override {
        if (model && model->gpu) render::drawMesh(*model->gpu, rot, pos, 1.f, BLEND_OPAQUE, 1, 1, 1, 1, true);
        if (type != 12 && type != 13) render::drawBillboard(pos - normalize(vel) * 2.5f, 2.5f, render::texture(defs::bmpFile("bt_flar1")), BLEND_ADD, 1, 0.8f, 0.5f);
    }
    bool collides() const override { return false; }
};

void fireMissile(World& w, Entity* owner, const Vec3& p, const Mat3& r, int type, Entity* target, Team team, float speed) {
    auto* m = new Missile(); m->kind = K_PROJECTILE; m->type = type; m->owner = owner; m->target = target; m->targetId = target ? target->id : 0; m->team = team;
    m->pos = m->prev = p; m->rot = r; m->speed = speed; m->vel = r.col(2) * speed;
    switch (type) {
    case 6: m->dmg = 8; m->turn = 0.05f; m->life = 160; m->model = models::byName("raket_1"); break;
    case 7: m->dmg = team == TEAM_PLAYER ? 7 : 12; m->life = 140; m->model = models::byName("raket_1"); break;
    case 8: m->dmg = team == TEAM_PLAYER ? 9 : 12; m->turn = 0.12f; m->life = 170; m->model = models::byName("raket_1"); break;
    case 10: m->dmg = 3; m->life = 60; break;
    case 11: m->dmg = 25; m->life = 160; m->model = models::byName("raket_1"); break;
    case 12: m->dmg = 60; m->life = 400; m->model = models::byName("bombe_1"); m->vel = r.col(2) * speed + Vec3(0, 1, 0); break;
    case 13: m->dmg = 80; m->life = 600; m->model = models::byName("pulsbomb"); m->vel = r.col(2) * speed + Vec3(0, 1, 0); break;
    case 14: m->dmg = 8; m->life = 120; m->model = models::byName("raket_1"); break;
    }
    w.add(m);
    m->rot = r;
}

// ------------------------------------------------------------------ effects
struct Sprite : Entity {
    Texture* tex = nullptr; float size = 1, grow = 0; int life = 10, maxLife = 10; BlendMode mode = BLEND_ADD; float spin = 0; bool smoke = false;
    void think(World&) override { pos += vel; size += grow; if (--life <= 0) remove = true; }
    void draw(World&) override {
        float t = (float)life / std::max(1, maxLife);
        float a = smoke ? t * 0.55f : t;
        if (mode == BLEND_ADD || mode == BLEND_SOFTADD || mode == BLEND_NEGATIVE) render::drawBillboard(pos, size, tex, mode, a, a, a, 1, spin);
        else render::drawBillboard(pos, size, tex, mode, 1, 1, 1, a, spin);
    }
    bool collides() const override { return false; }
};
void spawnSprite(World& w, const Vec3& p, const std::string& texName, float size, int life, BlendMode mode, const Vec3& vel, float grow) {
    auto* s = new Sprite(); s->kind = K_EFFECT; s->team = TEAM_NONE; s->pos = p; s->vel = vel; s->size = size; s->grow = grow;
    s->life = s->maxLife = life; s->mode = mode; s->spin = g_rng.range(0, TWO_PI);
    std::string f = defs::bmpFile(texName); s->tex = render::texture(f.empty() ? texName : f);
    w.add(s);
}
void spawnSmoke(World& w, const Vec3& p, float size, int life) {
    auto* s = new Sprite(); s->kind = K_EFFECT; s->team = TEAM_NONE; s->pos = p; s->vel = Vec3(g_rng.range(-0.1f, 0.1f), -0.25f, g_rng.range(-0.1f, 0.1f));
    s->size = size; s->grow = size * 0.025f; s->life = s->maxLife = life; s->mode = BLEND_NEGATIVE; s->smoke = true; s->spin = g_rng.range(0, TWO_PI);
    s->tex = render::texture(defs::bmpFile("smoke_1"));
    w.add(s);
}
void spawnSplash(World& w, const Vec3& p) {
    spawnSprite(w, Vec3(p.x, -2, p.z), "white_ring", 3.f, 18, BLEND_ADD, Vec3(), 0.5f);
    for (int i = 0; i < 4; i++) spawnSprite(w, Vec3(p.x, -2, p.z), "smoke_1", 2.f, 14, BLEND_ADD, Vec3(g_rng.range(-0.5f, 0.5f), -g_rng.range(0.5f, 1.5f), g_rng.range(-0.5f, 0.5f)), 0.2f);
    Vec3 pp = p; audio::playNamed("splash_1", &pp);
}

struct Debris : Entity {
    Vec3 spinAxis; float spinRate = 0, ang = 0; float scale = 1;
    void think(World& w) override {
        vel.y += 0.12f; vel *= 0.99f; pos += vel; ang += spinRate;
        rot = Mat3::rotX(ang * spinAxis.x) * Mat3::rotY(ang * spinAxis.y) * Mat3::rotZ(ang * spinAxis.z);
        if (age % 3 == 0) spawnSmoke(w, pos, 1.5f * scale, 18);
        if (pos.y > terrain::groundY(pos.x, pos.z) || age > 120) { if (pos.y > -1) spawnSplash(w, pos); remove = true; }
    }
    void draw(World&) override { if (model && model->gpu) render::drawMesh(*model->gpu, rot, pos, scale); }
    bool collides() const override { return false; }
};
void spawnDebris(World& w, const Vec3& p, int count, float scale) {
    for (int i = 0; i < count; i++) {
        auto* d = new Debris(); d->kind = K_EFFECT; d->team = TEAM_NONE; d->pos = p; d->scale = scale;
        int set = scale >= 1.9f ? 2 : 1;   // debris1_* small .. debris3_* large
        char n[32]; snprintf(n, sizeof n, "debris%d_%d", set, 1 + (int)(g_rng.next() % 5));
        d->model = models::byName(n); d->scale = 1.f;
        d->vel = Vec3(g_rng.range(-2.5f, 2.5f), -g_rng.range(1.5f, 4.5f), g_rng.range(-2.5f, 2.5f)) * std::max(0.6f, scale);
        d->spinAxis = normalize(Vec3(g_rng.f(), g_rng.f(), g_rng.f())); d->spinRate = g_rng.range(0.1f, 0.4f);
        w.add(d);
    }
}

// Propellers: entlist "propellermesh propel" names the propel.pcx bitmap, drawn as a spinning disc facing forward.
void drawPropDisc(const Entity& e, const Vec3& local, float spin, float radius) {
    static Texture* t = render::texture("propel");
    Vec3 c = e.toWorld(local);
    Vec3 r = e.rot.col(0), u = e.rot.col(1);
    float cs = cosf(spin), sn = sinf(spin);
    Vec3 a = (r * cs + u * sn) * radius, b = (u * cs - r * sn) * radius;
    Vec3 q[4] = {c - a - b, c + a - b, c + a + b, c - a + b};
    render::drawQuad3D(q, t, BLEND_SOFTADD, 0.8f, 0.8f, 0.8f, 1, false);
}
