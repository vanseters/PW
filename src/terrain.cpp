#include "terrain.h"

namespace terrain {
struct TileData { std::string name; i32 quad[85]; std::vector<float> h; Texture* tex = nullptr; GpuMesh* mesh = nullptr; bool flat = true; };
static std::vector<u8> g_db;
static u32 g_nTex = 0, g_nTiles = 0;
static size_t g_tileOfs = 0, g_texOfs = 0;
static std::unordered_map<std::string, std::unique_ptr<TileData>> g_tiles;
static std::string g_grid[13][13];
static std::string g_sea = "sea";

bool loadDatabase(const std::string& path) {
    if (!readFile(path, g_db) || g_db.size() < 8) { logf("terrain: cannot read %s", path.c_str()); return false; }
    memcpy(&g_nTex, &g_db[0], 4); memcpy(&g_nTiles, &g_db[4], 4);
    g_tileOfs = 8 + (size_t)g_nTex * 8; g_texOfs = g_tileOfs + (size_t)g_nTiles * 66920;
    if (g_texOfs + (size_t)g_nTex * 17152 != g_db.size()) logf("terrain: size mismatch");
    logf("terrain: %u tiles, %u textures", g_nTiles, g_nTex);
    return true;
}

static TileData* tile(const std::string& nameIn) {
    std::string name = lower(nameIn);
    auto it = g_tiles.find(name);
    if (it != g_tiles.end()) return it->second.get();
    for (u32 k = 0; k < g_nTiles; k++) {
        const u8* t = &g_db[g_tileOfs + (size_t)k * 66920];
        char n[17]; memcpy(n, t + 0x154, 16); n[16] = 0;
        if (lower(n) != name) continue;
        auto td = std::make_unique<TileData>(); td->name = name;
        memcpy(td->quad, t, 340);
        td->h.resize(129 * 129); memcpy(td->h.data(), t + 0x164, 129 * 129 * 4);
        for (float v : td->h) if (v != 0) { td->flat = false; break; }
        TileData* r = td.get(); g_tiles[name] = std::move(td); return r;
    }
    logf("unknown tile %s", nameIn.c_str());
    g_tiles[name] = nullptr; return nullptr;
}

static void decodeTex(u32 i, u8* dst, int stride) {
    if (i >= g_nTex) return;
    const u8* b = &g_db[g_texOfs + (size_t)i * 17152]; const u8* pal = b + 16384;
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        u8 p = b[y * 128 + x]; u8* q = dst + ((size_t)y * stride + x) * 4;
        q[0] = pal[p * 3]; q[1] = pal[p * 3 + 1]; q[2] = pal[p * 3 + 2]; q[3] = 255;
    }
}

static void buildGpu(TileData* t) {
    if (t->tex) return;
    Image img; img.w = img.h = 1024; img.rgba.resize(1024 * 1024 * 4);
    for (int r = 0; r < 8; r++) for (int c = 0; c < 8; c++) decodeTex((u32)t->quad[21 + r * 8 + c], &img.rgba[((size_t)r * 128 * 1024 + c * 128) * 4], 1024);
    t->tex = render::textureFromImage("$tile_" + t->name, img, true, true);
    std::vector<Vertex> v;
    auto H = [&](int r, int c) { return t->h[(size_t)r * 129 + c]; };
    auto mk = [&](int r, int c) {
        Vertex x; x.x = c * CELL; x.z = r * CELL; x.y = -H(r, c); x.u = c / 128.f; x.v = r / 128.f;
        int r0 = std::max(r - 1, 0), r1 = std::min(r + 1, 128), c0 = std::max(c - 1, 0), c1 = std::min(c + 1, 128);
        Vec3 n = normalize(Vec3(-(H(r, c0) - H(r, c1)) / ((c1 - c0) * CELL), -1.f, -(H(r0, c) - H(r1, c)) / ((r1 - r0) * CELL)));
        // n computed for y-down world: surface normal points up (negative y)
        x.nx = -n.x; x.ny = n.y; x.nz = -n.z; x.r = x.g = x.b = x.a = 255; return x;
    };
    if (t->flat) {
        Vertex a = mk(0, 0), b = mk(0, 128), c = mk(128, 128), d = mk(128, 0);
        v = {a, b, c, a, c, d};
    } else {
        v.reserve(128 * 128 * 6);
        for (int r = 0; r < 128; r++) for (int c = 0; c < 128; c++) {
            Vertex a = mk(r, c), b = mk(r, c + 1), cc = mk(r + 1, c + 1), d = mk(r + 1, c);
            v.push_back(a); v.push_back(b); v.push_back(cc); v.push_back(a); v.push_back(cc); v.push_back(d);
        }
    }
    GpuMesh::Part p; p.first = 0; p.count = (int)v.size(); p.tex = t->tex; p.r = p.g = p.b = 255;
    t->mesh = render::uploadMesh(v, {p});
}

void clearMap() { for (auto& r : g_grid) for (auto& c : r) c.clear(); }
void setTile(int tx, int tz, const std::string& name) { if (tx < -6 || tx > 6 || tz < -6 || tz > 6) return; g_grid[tz + 6][tx + 6] = lower(name); }
void setSeaTile(const std::string& name) { g_sea = lower(name); }

static TileData* tileAt(int tx, int tz) {
    if (tx < -6 || tx > 6 || tz < -6 || tz > 6) return tile(g_sea);
    const std::string& n = g_grid[tz + 6][tx + 6];
    return tile(n.empty() ? g_sea : n);
}

float groundY(float x, float z) {
    int tx = (int)floorf(x / TILE), tz = (int)floorf(z / TILE);
    TileData* t = tileAt(tx, tz); if (!t || t->flat) return 0;
    float cx = (x - tx * TILE) / CELL, cz = (z - tz * TILE) / CELL;
    int c = std::min(127, std::max(0, (int)cx)), r = std::min(127, std::max(0, (int)cz));
    float fx = cx - c, fz = cz - r;
    auto H = [&](int rr, int cc) { return t->h[(size_t)rr * 129 + cc]; };
    // same triangle split as the render mesh (a-b-c / a-c-d)
    float h;
    if (fx >= fz) h = H(r, c) + (H(r, c + 1) - H(r, c)) * fx + (H(r + 1, c + 1) - H(r, c + 1)) * fz;
    else h = H(r, c) + (H(r + 1, c) - H(r, c)) * fz + (H(r + 1, c + 1) - H(r + 1, c)) * fx;
    return -h;
}
bool isWater(float x, float z) { return groundY(x, z) > -0.5f; }
Vec3 normalAt(float x, float z) {
    float e = CELL * 0.5f;
    float hx = groundY(x + e, z) - groundY(x - e, z), hz = groundY(x, z + e) - groundY(x, z - e);
    return normalize(Vec3(-hx, -2 * e, -hz));
}

void draw() {
    const Vec3& cam = render::cameraPos();
    float range = render::fog().enabled ? render::fog().end + TILE * 0.75f : 30000.f;
    int t0x = (int)floorf((cam.x - range) / TILE), t1x = (int)floorf((cam.x + range) / TILE);
    int t0z = (int)floorf((cam.z - range) / TILE), t1z = (int)floorf((cam.z + range) / TILE);
    Vec3 fwd = render::cameraRot().col(2);
    for (int tz = t0z; tz <= t1z; tz++) for (int tx = t0x; tx <= t1x; tx++) {
        TileData* t = tileAt(tx, tz); if (!t) continue;
        Vec3 c((tx + 0.5f) * TILE, 0, (tz + 0.5f) * TILE);
        Vec3 d = c - cam; d.y = 0;
        if (length(d) > TILE * 0.75f && dot(normalize(d), Vec3(fwd.x, 0, fwd.z)) < -0.5f) continue;
        buildGpu(t);
        render::drawMesh(*t->mesh, Mat3(), Vec3(tx * TILE, 0, tz * TILE), 1.f, BLEND_OPAQUE, 1, 1, 1, 1, true);
    }
}

Texture* tileTexture(const std::string& name) { TileData* t = tile(name); if (!t) return nullptr; buildGpu(t); return t->tex; }
}
