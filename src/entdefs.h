#pragma once
#include "common.h"

// lists\entlist.txt — "entity <name> <class> <a> <b>" followed by key/arg lines until "endentity".
struct EntDef {
    std::string name, cls;
    float a = 0, b = 0;
    struct KV { std::string key; std::vector<std::string> args; };
    std::vector<KV> kv;
    const KV* find(const std::string& k) const { for (auto& x : kv) if (x.key == k) return &x; return nullptr; }
    std::vector<const KV*> all(const std::string& k) const { std::vector<const KV*> r; for (auto& x : kv) if (x.key == k) r.push_back(&x); return r; }
    bool has(const std::string& k) const { return find(k) != nullptr; }
    std::string str(const std::string& k, const std::string& def = "") const { auto x = find(k); return x && !x->args.empty() ? x->args[0] : def; }
    float num(const std::string& k, float def = 0, int i = 0) const { auto x = find(k); return x && (int)x->args.size() > i ? (float)atof(x->args[i].c_str()) : def; }
    Vec3 vec(const std::string& k, Vec3 def = Vec3(), int i = 0) const;
    bool flag(const std::string& k, const std::string& v) const { for (auto& x : kv) if (x.key == k && !x.args.empty() && lower(x.args[0]) == v) return true; return false; }
};
Vec3 parseVec(const std::string& s);

struct CollShape { std::string name; struct Sphere { Vec3 c; float r; }; std::vector<Sphere> spheres; };

struct SoundDef { std::string name, file; float dist = 500, vol = 1; int loop = 0; int freq = 22000; };

namespace defs {
bool load();
const EntDef* entity(const std::string& name);
const CollShape* coll(const std::string& name);
const SoundDef* sound(const std::string& name);
const std::vector<SoundDef>& sounds();
std::string bmpFile(const std::string& name);  // lists\bmplist.txt alias -> file
const std::vector<std::pair<std::string, std::string>>& bmpList();
}
