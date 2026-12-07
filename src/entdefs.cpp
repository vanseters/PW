#include "entdefs.h"
#include "vfs.h"
#include <sstream>

Vec3 parseVec(const std::string& s) { Vec3 v; if (sscanf(s.c_str(), "(%f,%f,%f)", &v.x, &v.y, &v.z) != 3) v.x = (float)atof(s.c_str()); return v; }
Vec3 EntDef::vec(const std::string& k, Vec3 def, int i) const { auto x = find(k); return x && (int)x->args.size() > i ? parseVec(x->args[i]) : def; }

namespace defs {
static std::unordered_map<std::string, EntDef> g_ents;
static std::unordered_map<std::string, CollShape> g_coll;
static std::vector<SoundDef> g_snd;
static std::vector<std::pair<std::string, std::string>> g_bmp;

static std::vector<std::string> lines(const std::string& t) {
    std::vector<std::string> r; std::string cur;
    for (char c : t) { if (c == '\n') { r.push_back(cur); cur.clear(); } else if (c != '\r') cur += c; }
    if (!cur.empty()) r.push_back(cur);
    return r;
}
// split a line into tokens, keeping "(a, b, c)" as one token
static std::vector<std::string> toks(const std::string& l) {
    std::vector<std::string> r; std::string cur; int depth = 0;
    for (char c : l) {
        if (c == '(') depth++;
        if (c == ')') depth--;
        if ((c == ' ' || c == '\t') && depth == 0) { if (!cur.empty()) r.push_back(cur), cur.clear(); }
        else if (!(depth > 0 && (c == ' ' || c == '\t'))) cur += c;
    }
    if (!cur.empty()) r.push_back(cur);
    return r;
}

bool load() {
    std::string t;
    if (vfs::readText("lists\\entlist.txt", t)) {
        EntDef* cur = nullptr;
        for (auto& l : lines(t)) {
            std::string s = trim(l); if (s.empty() || s.rfind("//", 0) == 0) continue;
            auto tk = toks(s); std::string k = lower(tk[0]);
            if (k == "entity" && tk.size() >= 3) {
                EntDef d; d.name = lower(tk[1]); d.cls = lower(tk[2]);
                if (tk.size() > 3) d.a = (float)atof(tk[3].c_str());
                if (tk.size() > 4) d.b = (float)atof(tk[4].c_str());
                g_ents[d.name] = d; cur = &g_ents[d.name];
            } else if (k == "endentity") cur = nullptr;
            else if (cur) { EntDef::KV kv; kv.key = k; kv.args.assign(tk.begin() + 1, tk.end()); cur->kv.push_back(kv); }
        }
    }
    if (vfs::readText("lists\\colllist.txt", t)) {
        auto ls = lines(t);
        for (size_t i = 0; i < ls.size(); i++) {
            auto tk = toks(trim(ls[i])); if (tk.size() < 2 || tk[0][0] == '(') continue;
            CollShape c; c.name = lower(tk[0]); int n = atoi(tk[1].c_str());
            for (int j = 0; j < n && i + 1 < ls.size(); j++) {
                auto s = toks(trim(ls[++i])); if (s.size() < 2) continue;
                c.spheres.push_back({parseVec(s[0]), (float)atof(s[1].c_str())});
            }
            g_coll[c.name] = c;
        }
    }
    if (vfs::readText("lists\\sndlist.txt", t)) {
        for (auto& l : lines(t)) {
            auto tk = toks(trim(l)); if (tk.size() < 2) continue;
            SoundDef s; s.name = lower(tk[0]); s.file = tk[1];
            if (tk.size() > 2) s.dist = (float)atof(tk[2].c_str());
            if (tk.size() > 3) s.vol = (float)atof(tk[3].c_str());
            if (tk.size() > 4) s.loop = atoi(tk[4].c_str());
            if (tk.size() > 5) s.freq = atoi(tk[5].c_str());
            g_snd.push_back(s);
        }
    }
    if (vfs::readText("lists\\bmplist.txt", t)) {
        for (auto& l : lines(t)) { auto tk = toks(trim(l)); if (tk.size() >= 2) g_bmp.push_back({lower(tk[0]), lower(tk[1])}); }
    }
    logf("defs: %zu entities, %zu collision shapes, %zu sounds, %zu bitmaps", g_ents.size(), g_coll.size(), g_snd.size(), g_bmp.size());
    return !g_ents.empty();
}
const EntDef* entity(const std::string& n) { auto it = g_ents.find(lower(n)); return it == g_ents.end() ? nullptr : &it->second; }
const CollShape* coll(const std::string& n) { auto it = g_coll.find(lower(n)); return it == g_coll.end() ? nullptr : &it->second; }
const SoundDef* sound(const std::string& n) { for (auto& s : g_snd) if (s.name == lower(n)) return &s; return nullptr; }
const std::vector<SoundDef>& sounds() { return g_snd; }
std::string bmpFile(const std::string& n) { for (auto& b : g_bmp) if (b.first == lower(n)) return b.second; return ""; }
const std::vector<std::pair<std::string, std::string>>& bmpList() { return g_bmp; }
}
