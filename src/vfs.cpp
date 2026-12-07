#include "vfs.h"
#include <map>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

namespace vfs {
static std::string g_dir;
struct Entry { u32 start, end; };
static std::map<std::string, Entry> g_pak;   // normalized name -> range in Pw.dat
static std::vector<u8> g_pakData;
static std::map<std::string, std::string> g_loose; // normalized relative path -> real path
std::string g_userDir;

static std::string norm(std::string p) {
    for (auto& c : p) { if (c == '\\') c = '/'; c = (char)tolower((unsigned char)c); }
    while (p.rfind("./", 0) == 0) p = p.substr(2);
    return p;
}

static void scanDir(const std::string& real, const std::string& rel, int depth) {
    if (depth > 4) return;
#ifdef _WIN32
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA((real + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::string n = fd.cFileName; if (n == "." || n == "..") continue;
        std::string r = rel.empty() ? n : rel + "/" + n;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) scanDir(real + "\\" + n, r, depth + 1);
        else g_loose[norm(r)] = real + "\\" + n;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* d = opendir(real.c_str()); if (!d) return;
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name; if (n == "." || n == "..") continue;
        std::string full = real + "/" + n, r = rel.empty() ? n : rel + "/" + n;
        DIR* sub = opendir(full.c_str());
        if (sub) { closedir(sub); scanDir(full, r, depth + 1); }
        else g_loose[norm(r)] = full;
    }
    closedir(d);
#endif
}

bool init(const std::string& dir) {
    g_dir = dir;
    scanDir(dir, "", 0);
    auto it = g_loose.find("pw.dat");
    if (it == g_loose.end()) { logf("vfs: pw.dat not found in %s", dir.c_str()); return false; }
    if (!readFile(it->second, g_pakData)) return false;
    u32 n; memcpy(&n, g_pakData.data(), 4);
    for (u32 i = 0; i < n; i++) {
        const u8* r = g_pakData.data() + 4 + i * 256;
        char name[249]; memcpy(name, r, 248); name[248] = 0;
        Entry e; memcpy(&e.start, r + 248, 4); memcpy(&e.end, r + 252, 4);
        g_pak[norm(name)] = e;
    }
    logf("vfs: %s  (%u packed files, %zu loose files)", dir.c_str(), n, g_loose.size());
    return true;
}
const std::string& gameDir() { return g_dir; }

bool read(const std::string& path, std::vector<u8>& out) {
    std::string k = norm(path);
    auto l = g_loose.find(k);
    if (l != g_loose.end()) return readFile(l->second, out);
    auto p = g_pak.find(k);
    if (p != g_pak.end()) { out.assign(g_pakData.begin() + p->second.start, g_pakData.begin() + p->second.end); return true; }
    return false;
}
bool readText(const std::string& path, std::string& out) {
    std::vector<u8> d; if (!read(path, d)) return false;
    out.assign((const char*)d.data(), d.size()); return true;
}
bool exists(const std::string& path) { std::string k = norm(path); return g_loose.count(k) || g_pak.count(k); }
std::string resolveLoose(const std::string& path) { auto l = g_loose.find(norm(path)); return l == g_loose.end() ? "" : l->second; }
std::string userDir() { return g_userDir.empty() ? g_dir : g_userDir; }
}
