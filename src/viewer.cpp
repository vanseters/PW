// Development viewer: renders a level from a fixed camera and writes a screenshot.
#include "common.h"
#include "platform.h"
#include "render.h"
#include "vfs.h"
#include "terrain.h"
#include "mesh.h"
#include "level.h"
#include "entdefs.h"

int viewerMain(const std::string& gameDir, const std::string& levelPath, const std::string& shot, Vec3 camPos, float yaw, float pitch) {
    platform::init(640, 480, false, true);
    if (!vfs::init(gameDir)) fatal("game data not found");
    terrain::loadDatabase(vfs::resolveLoose("pw.q"));
    models::loadMeshList(); defs::load(); level::loadWeatherList();
    LevelDef L; level::loadLevel(levelPath, L);
    terrain::clearMap(); for (auto& t : L.tiles) terrain::setTile(t.x, t.z, t.name);
    const Weather* w = level::weather(L.startWeather);
    FogParams f; f.start = w->fogStart; f.end = w->fogEnd; f.r = w->fogColor.x / 255; f.g = w->fogColor.y / 255; f.b = w->fogColor.z / 255; render::setFog(f);
    LightParams lp; lp.ambient = w->ambientPart; render::setLight(lp);
    struct Obj { Model* m; Model* m2; Model* base; Vec3 p; Vec3 o; };
    std::vector<Obj> objs;
    std::string scr; vfs::readText(L.scriptFile, scr);
    Tokenizer tk(scr);
    while (!tk.eof()) {
        std::string t = lower(tk.next());
        if (t != "create") continue;
        std::string name = tk.next(); Vec3 p, o;
        while (!tk.eof()) { std::string k = lower(tk.next()); if (k == "endcreate") break; if (k == "position") p = tk.nextVec(); if (k == "orientation") o = tk.nextVec(); }
        const EntDef* d = defs::entity(name); if (!d) continue;
        Obj ob{models::byName(d->str("mesh")), d->has("mesh2") ? models::byName(d->str("mesh2")) : nullptr, d->has("basemesh") ? models::byName(d->str("basemesh")) : nullptr, p, o};
        objs.push_back(ob);
    }
    logf("viewer: %zu objects", objs.size());
    for (int frame = 0; frame < 3; frame++) {
        platform::pumpEvents();
        render::beginFrame(f.r, f.g, f.b);
        Mat3 cr = Mat3::rotY(yaw) * Mat3::rotX(pitch);
        render::setCamera(camPos, cr);
        terrain::draw();
        for (auto& o : objs) {
            Mat3 r = Mat3::fromEuler(o.o);
            if (o.base) render::drawMesh(*o.base->gpu, r, o.p);
            if (o.m) render::drawMesh(*o.m->gpu, r, o.p);
            if (o.m2) render::drawMesh(*o.m2->gpu, r, o.p);
        }
        render::endFrame();
        if (frame == 2) render::screenshot(shot);
        platform::swap();
    }
    platform::shutdown();
    return 0;
}
