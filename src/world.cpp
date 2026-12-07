#include "game.h"
#include "terrain.h"
#include "audio.h"
#include "platform.h"

// ---------------------------------------------------------------- Entity base
void Entity::draw(World&) {
    if (!model || !model->gpu) return;
    float f = flash > 0 ? 1.f + flash : 1.f;
    render::drawMesh(*model->gpu, rot, pos, 1.f, BLEND_OPAQUE, f, f, f, 1, true);
}

bool Entity::sphereHit(const Vec3& p, float r, Vec3* where) const {
    if (coll && !coll->spheres.empty()) {
        for (auto& s : coll->spheres) {
            Vec3 c = toWorld(s.c);
            if (length2(p - c) < (s.r + r) * (s.r + r)) { if (where) *where = c; return true; }
        }
        return false;
    }
    if (length2(p - pos) < (radius + r) * (radius + r)) { if (where) *where = pos; return true; }
    return false;
}

void Entity::hit(World& w, float dmg, Entity* src, const Vec3& at) {
    if (dead) return;
    hp -= dmg; flash = 0.6f;
    if (hp <= 0) {
        bool byPlayer = src && src->team == TEAM_PLAYER;
        destroyedByPlayer = byPlayer;
        die(w, src);
    }
}

// Pilot chatter: the original loads a_pp\<language>\NN_M.wav for the current level (@0x438d70);
// lines are played on combat events with a cooldown.
void chatter(World& w, int chancePercent) {
    static int lastTick = -10000;
    if (w.tick - lastTick < 250 || (int)(g_rng.next() % 100) >= chancePercent) return;
    int lv = w.levelIndex - w.levelIndex / 6 + 1;   // levelN numbering excludes boss stages
    if (w.levelIndex % 6 == 5) return;
    char base[16]; snprintf(base, sizeof base, "%02d_", lv);
    std::vector<int> have;
    for (int i = 1; i <= 10; i++) { char f[64]; snprintf(f, sizeof f, "a_pp\\english\\%s%d.wav", base, i); if (audio::load(f)) have.push_back(i); }
    if (have.empty()) return;
    char f[64]; snprintf(f, sizeof f, "%s%d", base, have[g_rng.next() % have.size()]);
    audio::speech(f); lastTick = w.tick;
}

void Entity::die(World& w, Entity* killer) {
    if (dead) return;
    dead = true; remove = true;
    if (destroyedByPlayer && score > 0) w.addScore(score);
    if (destroyedByPlayer && registered) chatter(w, 25);
    if (explosionPoints.empty()) w.explosion(pos, "small", this);
    for (auto& e : explosionPoints) w.explosion(toWorld(e.off), e.size, this);
    if (!dropPowerup.empty()) w.spawnPowerup(dropPowerup, pos);
    (void)killer;
}

// ---------------------------------------------------------------- World
Entity* World::add(Entity* e) { e->id = nextId++; e->syncRot(); spawnQueue.emplace_back(e); return e; }

int World::registeredAlive() const {
    int n = 0;
    for (auto& e : ents) if (e->isTarget()) n++;
    for (auto& e : spawnQueue) if (e->isTarget()) n++;
    return n;
}

void World::message(const std::string& t, float seconds) {
    messages.push_back({t, seconds});
    if (messages.size() > 3) messages.erase(messages.begin());
}
void World::addScore(int s) { ps.score += s; }

Entity* World::findNearestTarget(const Vec3& p, Team enemyOf, float maxDist, Entity* except) {
    Entity* best = nullptr; float bd = maxDist * maxDist;
    for (auto& e : ents) {
        if (e.get() == except || e->dead || e->kind != K_OBJECT) continue;
        bool hostile = enemyOf == TEAM_PLAYER ? (e->team == TEAM_ENEMY && e->registered) : (e->team == TEAM_PLAYER);
        if (!hostile) continue;
        float d = length2(e->pos - p);
        if (d < bd) { bd = d; best = e.get(); }
    }
    return best;
}

void World::damageSphere(const Vec3& p, float radius_, float dmg, Entity* src, Team srcTeam) {
    for (auto& e : ents) {
        if (e->dead || e->kind != K_OBJECT || e->team == srcTeam) continue;
        if (e->team == TEAM_NONE) continue;
        float d = length(e->pos - p);
        float r = radius_ + e->radius;
        if (d < r) e->hit(*this, dmg * (1.f - 0.5f * d / r), src, p);
    }
}

void World::collideProjectile(Entity* proj, float dmg, Team srcTeam, const Vec3& from, const Vec3& to, float r, Entity* owner) {
    Vec3 d = to - from; float len = length(d); if (len < 1e-4f) len = 1e-4f;
    int steps = std::max(1, (int)(len / 4.f));
    for (auto& e : ents) {
        if (e.get() == owner || e->dead || e->kind != K_OBJECT || e->team == srcTeam || e->team == TEAM_NONE || !e->collides()) continue;
        if (srcTeam == TEAM_ENEMY && e->team != TEAM_PLAYER) continue; // enemy fire only hurts the player
        float br = e->radius + len + r + 60.f;
        if (length2(e->pos - from) > br * br) continue;
        for (int i = 0; i <= steps; i++) {
            Vec3 p = from + d * ((float)i / steps); Vec3 at;
            if (e->sphereHit(p, r, &at)) {
                e->hit(*this, dmg, proj, p);   // the projectile carries the team; its owner may no longer exist
                proj->remove = true; proj->dead = true;
                spawnSprite(*this, p, "muzzleflash", 3.f, 3, BLEND_ADD);
                return;
            }
        }
    }
}

void World::update() {
    tick++;
    for (auto& m : messages) m.time -= (float)TICK_SECONDS;
    messages.erase(std::remove_if(messages.begin(), messages.end(), [](const Message& m) { return m.time <= 0; }), messages.end());
    if (weatherBlend < 1) {
        weatherBlend = std::min(1.f, weatherBlend + weatherRate);
        Weather w = targetWeather; float t = weatherBlend;
        auto L = [&](float a, float b) { return a + (b - a) * t; };
        auto LV = [&](const Vec3& a, const Vec3& b) { return lerp(a, b, t); };
        w.fogStart = L(curWeather.fogStart, targetWeather.fogStart); w.fogEnd = L(curWeather.fogEnd, targetWeather.fogEnd);
        w.fogColor = LV(curWeather.fogColor, targetWeather.fogColor); w.ambient = LV(curWeather.ambient, targetWeather.ambient);
        w.direct = LV(curWeather.direct, targetWeather.direct); w.ambientPart = L(curWeather.ambientPart, targetWeather.ambientPart);
        w.heavenFogColor = LV(curWeather.heavenFogColor, targetWeather.heavenFogColor); w.sun = L(curWeather.sun, targetWeather.sun);
        applyWeather(w);
        if (weatherBlend >= 1) curWeather = targetWeather;
    }
    script::update(*this);
    for (size_t i = 0; i < ents.size(); i++) {
        Entity* e = ents[i].get();
        if (e->remove) continue;
        e->age++;
        if (e->flash > 0) e->flash -= 0.15f;
        e->think(*this);
    }
    for (auto& e : spawnQueue) ents.push_back(std::move(e));
    spawnQueue.clear();
    ents.erase(std::remove_if(ents.begin(), ents.end(), [&](const std::unique_ptr<Entity>& e) {
        if (!e->remove) return false;
        if (e.get() == player) return false;
        return true; }), ents.end());
    if (lightningFlash > 0) lightningFlash -= 0.1f;
    if (weather && weather->lightning > 0 && g_rng.f() < weather->lightning * 0.004f) {
        lightningFlash = 1.f; audio::playNamed("thunder");
    }
    updateCamera();
}

void World::applyWeather(const Weather& w) {
    FogParams f; f.start = w.fogStart; f.end = w.fogEnd; f.r = w.fogColor.x / 255.f; f.g = w.fogColor.y / 255.f; f.b = w.fogColor.z / 255.f;
    render::setFog(f);
    LightParams l = render::light();
    l.ambient = w.ambientPart;
    l.ar = w.ambient.x / 255.f; l.ag = w.ambient.y / 255.f; l.ab = w.ambient.z / 255.f;
    l.dr = w.direct.x / 255.f * w.sun + (1 - w.sun) * 0.3f; l.dg = w.direct.y / 255.f * w.sun + (1 - w.sun) * 0.3f; l.db = w.direct.z / 255.f * w.sun + (1 - w.sun) * 0.3f;
    l.dir = normalize(Vec3(-0.45f, 0.75f, -0.5f));
    render::setLight(l);
    if (&w != &curWeather && weatherBlend >= 1) curWeather = w;
}
void World::changeWeather(const std::string& name, float seconds) {
    const Weather* w = level::weather(name); if (!w) return;
    targetWeather = *w; weather = w;
    weatherBlend = 0; weatherRate = (float)(TICK_SECONDS / std::max(0.1f, seconds));
}

// ---------------------------------------------------------------- camera
void World::updateCamera() {
    if (!player) return;
    Entity* p = player;
    for (int k : {VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD4, VK_NUMPAD8, VK_NUMPAD0}) {
        if (platform::keyPressed(k)) cam.mode = (k == VK_NUMPAD5) ? 0 : (k == VK_NUMPAD6) ? 1 : (k == VK_NUMPAD4) ? 2 : (k == VK_NUMPAD8) ? 3 : 4;
    }
    Vec3 f = p->rot.col(2), u = p->rot.col(1);
    Vec3 flat = normalize(Vec3(f.x, 0, f.z)); if (length2(flat) < 0.01f) flat = Vec3(0, 0, 1);
    Vec3 want, look = p->pos + f * 20.f;
    float lagPos = 0.35f;
    switch (cam.mode) {
    case 0: want = p->pos - f * 21.f + u * -2.f + Vec3(0, -3.5f, 0); look = want + f * 200.f + Vec3(0, 4.f, 0); lagPos = 0.45f; break;   // rear
    case 1: want = p->pos - f * 60.f + Vec3(0, -14, 0); lagPos = 0.25f; break;             // far rear 1
    case 2: want = p->pos - flat * 90.f + Vec3(0, -30, 0); lagPos = 0.15f; look = p->pos; break; // far rear 2
    case 3: want = p->pos + Vec3(0, -160, 0) - flat * 20.f; look = p->pos; lagPos = 0.3f; break; // top
    case 4: if (!cam.init || length(cam.pos - p->pos) > 600.f) cam.pos = p->pos + f * 200.f + Vec3(30, -40, 0);
            want = cam.pos; look = p->pos; lagPos = 0; break;                               // trace (fixed point)
    }
    if (playerRespawning(p)) { look = p->pos; }
    if (!cam.init) { cam.pos = want; cam.init = true; }
    cam.pos = lerp(cam.pos, want, lagPos > 0 ? lagPos : 0.f);
    // keep camera above ground
    float gy = terrain::groundY(cam.pos.x, cam.pos.z) - 5.f;
    if (cam.pos.y > gy) cam.pos.y = gy;
    cam.lookAt = look;
    Vec3 fw = normalize(look - cam.pos);
    Vec3 upHint = (cam.mode == 0 || cam.mode == 1) ? u * 0.35f + Vec3(0, 0.65f, 0) : Vec3(0, 1, 0);
    if (cam.mode == 3) upHint = flat;
    Vec3 right = normalize(cross(upHint, fw));
    if (length2(right) < 1e-6f) right = Vec3(1, 0, 0);
    Vec3 down = cross(fw, right);
    cam.rot.setCol(0, right); cam.rot.setCol(1, down); cam.rot.setCol(2, fw);
}

// ---------------------------------------------------------------- explosions
void World::explosion(const Vec3& p, const std::string& size, Entity* owner, float scale) {
    float s = scale;
    if (size == "big") s *= 2.f; else if (size == "tiny") s *= 0.5f;
    spawnSprite(*this, p, "explosion1", 10.f * s, 18, BLEND_ADD, Vec3(0, -0.2f, 0), 0.6f * s);
    spawnSprite(*this, p + Vec3(g_rng.range(-3, 3), g_rng.range(-3, 0), g_rng.range(-3, 3)) * s, "explosion1", 7.f * s, 14, BLEND_ADD, Vec3(0, -0.3f, 0), 0.5f * s);
    spawnSmoke(*this, p, 6.f * s, 60);
    spawnDebris(*this, p, (int)(3 * s), s);
    Vec3 pp = p; audio::playNamed("explo_1", &pp);
    (void)owner;
}

Entity* World::spawnPowerup(const std::string& type, const Vec3& p) {
    std::string n = "pu_" + lower(type);
    if (!defs::entity(n)) { if (lower(type) == "health") n = "pu_health"; else return nullptr; }
    return createEntity(*this, n, p, Vec3());
}

// ---------------------------------------------------------------- sky / sun / lens flares
static void drawSky(World& w) {
    const Weather* we = w.weather; if (!we) return;
    const Vec3& c = render::cameraPos();
    Texture* sky = render::texture(defs::bmpFile(we->heavenTexture).empty() ? we->heavenTexture : defs::bmpFile(we->heavenTexture));
    float H = -2500.f, S = 26000.f, sc = std::max(100.f, we->heavenScale);
    FogParams saved = render::fog(), sf = saved;
    sf.start = we->heavenFogStart; sf.end = std::max(we->heavenFogStart + 1.f, saved.end * 2.2f);
    sf.r = we->heavenFogColor.x / 255.f; sf.g = we->heavenFogColor.y / 255.f; sf.b = we->heavenFogColor.z / 255.f;
    render::setFog(sf);
    const int N = 8; std::vector<Vertex> v;
    auto mk = [&](float x, float z) { Vertex q; q.x = c.x + x; q.y = H + c.y * 0.05f; q.z = c.z + z; q.u = (c.x + x) / sc; q.v = (c.z + z) / sc; q.r = q.g = q.b = q.a = 255; q.nx = 0; q.ny = 1; q.nz = 0; return q; };
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) {
        float x0 = -S + 2 * S * i / N, x1 = -S + 2 * S * (i + 1) / N, z0 = -S + 2 * S * j / N, z1 = -S + 2 * S * (j + 1) / N;
        Vertex a = mk(x0, z0), b = mk(x1, z0), cc = mk(x1, z1), d = mk(x0, z1);
        v.insert(v.end(), {a, b, cc, a, cc, d});
    }
    render::drawTriangles(v.data(), (int)v.size(), sky, BLEND_OPAQUE, true, false, false);
    render::setFog(saved);
}

static void drawSunAndFlares(World& w) {
    const Weather* we = w.weather; if (!we || we->sun <= 0.05f) return;
    Vec3 sunDir = -render::light().dir;            // towards the sun
    Vec3 sp = render::cameraPos() + sunDir * 6000.f;
    Texture* sun = render::texture(defs::bmpFile(we->sunTexture).empty() ? we->sunTexture : defs::bmpFile(we->sunTexture));
    render::setDepthTest(false);
    render::drawBillboard(sp, 600.f, sun, BLEND_ADD, we->sun, we->sun, we->sun, 1);
    if (we->lensFlare) {
        float sx, sy, d;
        if (render::project(sp, sx, sy, d) && sx > -50 && sx < 690 && sy > -50 && sy < 530) {
            // occlusion by terrain: sample along the ray
            bool occluded = false;
            for (int i = 1; i < 20 && !occluded; i++) { Vec3 q = render::cameraPos() + sunDir * (i * 300.f); if (terrain::groundY(q.x, q.z) < q.y) occluded = true; }
            if (!occluded) {
                const char* names[4] = {"lens1_day", "lens2_day", "lens3_day", "lens4_day"};
                float pos[4] = {0.3f, 0.55f, 0.8f, 1.25f}, size[4] = {40, 24, 60, 32};
                render::begin2D();
                for (int i = 0; i < 4; i++) {
                    float fx = 320 + (sx - 320) * (1 - pos[i] * 2), fy = 240 + (sy - 240) * (1 - pos[i] * 2);
                    Texture* t = render::texture(defs::bmpFile(names[i]));
                    render::quad2D(fx - size[i], fy - size[i], size[i] * 2, size[i] * 2, t, 0, 0, 1, 1, 0.7f, 0.7f, 0.7f, 1, BLEND_ADD);
                }
                render::end2D();
            }
        }
    }
    render::setDepthTest(true);
}

void World::draw(float) {
    float fr = render::fog().r, fg = render::fog().g, fb = render::fog().b;
    if (lightningFlash > 0) { fr += lightningFlash * 0.5f; fg += lightningFlash * 0.5f; fb += lightningFlash * 0.5f; }
    render::beginFrame(fr, fg, fb);
    render::setCamera(cam.pos, cam.rot, 60.f, 1.f, 10000.f + 20000.f);
    audio::setListener(cam.pos, cam.rot.col(0));
    drawSky(*this);
    drawSunAndFlares(*this);
    terrain::draw();
    // opaque first, then blended effects sorted back-to-front
    std::vector<Entity*> fx;
    float far2 = (render::fog().end + 500.f) * (render::fog().end + 500.f);
    for (auto& e : ents) {
        if (e->remove && e.get() != player) continue;
        if (length2(e->pos - cam.pos) > far2 && e->kind != K_EFFECT) continue;
        if (e->kind == K_EFFECT) fx.push_back(e.get()); else e->draw(*this);
    }
    std::sort(fx.begin(), fx.end(), [&](Entity* a, Entity* b) { return length2(a->pos - cam.pos) > length2(b->pos - cam.pos); });
    for (auto* e : fx) e->draw(*this);
    if (weather && weather->rain > 0) {   // rain streaks around the camera
        static Vec3 drops[300]; static bool init = false;
        if (!init) { for (auto& d : drops) d = Vec3(g_rng.range(-150, 150), g_rng.range(-150, 150), g_rng.range(-150, 150)); init = true; }
        int n = (int)(300 * std::min(1.f, weather->rain));
        for (int i = 0; i < n; i++) {
            Vec3& d = drops[i]; d.y += 9.f; if (d.y > 150) d.y -= 300;
            Vec3 p = cam.pos + d;
            render::drawLine3D(p, p + Vec3(0.5f, 7.f, 0.2f), 0.35f, 0.38f, 0.42f, 1, BLEND_ADD);
        }
    }
    render::endFrame();
}

Entity* World::byId(int id) {
    if (id <= 0) return nullptr;
    for (auto& e : ents) if (e->id == id && !e->remove) return e.get();
    for (auto& e : spawnQueue) if (e->id == id) return e.get();
    return nullptr;
}
