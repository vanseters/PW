#include "mesh.h"
#include "vfs.h"

namespace models {
static std::unordered_map<std::string, std::unique_ptr<Model>> g_models;
static std::unordered_map<std::string, std::string> g_meshList; // name -> file

static bool parse(const std::vector<u8>& d, Model& m) {
    size_t o = 0;
    auto need = [&](size_t n) { return o + n <= d.size(); };
    auto u32v = [&]() { u32 v = 0; if (need(4)) memcpy(&v, &d[o], 4); o += 4; return v; };
    u32 nm = u32v(); if (!need((size_t)nm * 32)) return false;
    struct Mat { u8 col[9]; std::string tex; };
    std::vector<Mat> mats(nm);
    for (u32 i = 0; i < nm; i++) {
        memcpy(mats[i].col, &d[o], 9);
        char n[24]; memcpy(n, &d[o + 9], 23); n[23] = 0; mats[i].tex = n; o += 32;
        m.matNames.push_back(mats[i].tex);
    }
    u32 nv = u32v(); if (!need((size_t)nv * 60)) return false;
    std::vector<Vec3> verts(nv);
    for (u32 i = 0; i < nv; i++) memcpy(&verts[i], &d[o + i * 60], 12);
    o += (size_t)nv * 60;
    u32 nc = u32v(); if (!need((size_t)nc * 16)) return false;
    struct Corner { i32 v, next; float u, t; };
    std::vector<Corner> corners(nc); memcpy(corners.data(), &d[o], (size_t)nc * 16); o += (size_t)nc * 16;
    u32 nf = u32v(); if (!need((size_t)nf * 12)) return false;
    struct Face { i32 mat, first, rt; };
    std::vector<Face> faces(nf); memcpy(faces.data(), &d[o], (size_t)nf * 12); o += (size_t)nf * 12;
    u32 nn = u32v(); if (!need((size_t)nn * 56)) return false;
    for (u32 i = 0; i < nn; i++) {
        BspNode b; float f[10]; i32 n4[4];
        memcpy(f, &d[o + i * 56], 40); memcpy(n4, &d[o + i * 56 + 40], 16);
        b.bbmin = {f[0], f[1], f[2]}; b.bbmax = {f[3], f[4], f[5]}; memcpy(b.plane, f + 6, 16);
        b.face = n4[0]; b.front = n4[1]; b.back = n4[2]; b.leaf = n4[3]; m.nodes.push_back(b);
    }
    o += (size_t)nn * 56;

    // Build render geometry grouped by material
    std::vector<std::vector<Vertex>> byMat(nm ? nm : 1);
    m.bbmin = Vec3(1e9f, 1e9f, 1e9f); m.bbmax = Vec3(-1e9f, -1e9f, -1e9f);
    for (auto& v : verts) { for (int k = 0; k < 3; k++) { m.bbmin[k] = std::min(m.bbmin[k], v[k]); m.bbmax[k] = std::max(m.bbmax[k], v[k]); } m.radius = std::max(m.radius, length(v)); }
    for (auto& f : faces) {
        Model::Poly poly; poly.mat = f.mat;
        std::vector<std::pair<int, std::pair<float, float>>> cs;
        int c = f.first, guard = 0;
        while (c >= 0 && c < (int)nc && guard++ < 256) { cs.push_back({corners[c].v, {corners[c].u, corners[c].t}}); c = corners[c].next; }
        if (cs.size() < 3) continue;
        Vec3 n(0, 0, 0);
        for (size_t i = 0; i < cs.size(); i++) {
            const Vec3& a = verts[cs[i].first]; const Vec3& b = verts[cs[(i + 1) % cs.size()].first];
            n.x += (a.y - b.y) * (a.z + b.z); n.y += (a.z - b.z) * (a.x + b.x); n.z += (a.x - b.x) * (a.y + b.y);
            poly.pts.push_back(a);
        }
        n = normalize(n); poly.normal = n;
        int mi = (f.mat >= 0 && f.mat < (int)nm) ? f.mat : 0;
        u8 cr = 255, cg = 255, cb = 255;
        if (nm && mats[mi].tex.empty()) { cr = mats[mi].col[3]; cg = mats[mi].col[4]; cb = mats[mi].col[5]; }
        for (size_t i = 1; i + 1 < cs.size(); i++) {
            int idx[3] = {0, (int)i, (int)i + 1};
            for (int k : idx) {
                Vertex v; const Vec3& p = verts[cs[k].first];
                v.x = p.x; v.y = p.y; v.z = p.z; v.u = cs[k].second.first; v.v = cs[k].second.second;
                v.r = cr; v.g = cg; v.b = cb; v.a = 255; v.nx = n.x; v.ny = n.y; v.nz = n.z;
                byMat[mi].push_back(v);
            }
        }
        m.polys.push_back(std::move(poly));
    }
    std::vector<Vertex> all; std::vector<GpuMesh::Part> parts;
    for (u32 i = 0; i < byMat.size(); i++) {
        if (byMat[i].empty()) continue;
        GpuMesh::Part p; p.first = (int)all.size(); p.count = (int)byMat[i].size();
        p.tex = (i < nm && !mats[i].tex.empty()) ? render::texture(mats[i].tex) : nullptr;
        p.r = p.g = p.b = 255;
        all.insert(all.end(), byMat[i].begin(), byMat[i].end()); parts.push_back(p);
    }
    m.gpu = render::uploadMesh(all, parts);
    return true;
}

Model* get(const std::string& fileIn) {
    std::string file = lower(fileIn);
    auto it = g_models.find(file);
    if (it != g_models.end()) return it->second.get();
    std::vector<u8> d;
    std::string path = file.find('\\') == std::string::npos && file.find('/') == std::string::npos ? "meshes\\" + file : file;
    auto m = std::make_unique<Model>(); m->name = file;
    if (!vfs::read(path, d) || !parse(d, *m)) { logf("model load failed: %s", path.c_str()); g_models[file] = nullptr; return nullptr; }
    Model* r = m.get(); g_models[file] = std::move(m); return r;
}

bool loadMeshList() {
    std::string t; if (!vfs::readText("lists\\meshlist.txt", t)) return false;
    Tokenizer tk(t);
    while (!tk.eof()) { std::string n = tk.next(), f = tk.next(); if (n.empty() || f.empty()) break; g_meshList[lower(n)] = lower(f); }
    logf("meshlist: %zu entries", g_meshList.size());
    return true;
}
Model* byName(const std::string& n) {
    auto it = g_meshList.find(lower(n));
    if (it == g_meshList.end()) { logf("name not found in meshlist: %s", n.c_str()); return nullptr; }
    return get(it->second);
}
}
