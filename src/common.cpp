#include "common.h"
#include <cstdarg>
#include <cctype>
#include <sys/stat.h>

Rng g_rng;
static FILE* g_log = nullptr;
static std::string g_logPath = "pacific_warriors.log";
void setLogPath(const std::string& p) { g_logPath = p; }

void logf(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[2048]; vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    fprintf(stderr, "%s\n", buf);
    if (!g_log) g_log = fopen(g_logPath.c_str(), "w");
    if (g_log) { fprintf(g_log, "%s\n", buf); fflush(g_log); }
}

void fatal(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[2048]; vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    logf("FATAL: %s", buf);
    extern void platformFatal(const char*);
    platformFatal(buf);
    exit(1);
}

Mat4 viewMatrix(const Vec3& pos, const Mat3& rot) {
    // rows of the view = world axes of camera; game camera: x right, y down, z forward.
    // GL expects y up and looking down -z; we keep +z forward via the projection (m[11]=+1) and flip y here.
    Mat4 v = Mat4::identity();
    Vec3 r = rot.col(0), u = rot.col(1), f = rot.col(2);
    v.m[0] = r.x;  v.m[4] = r.y;  v.m[8] = r.z;
    v.m[1] = -u.x; v.m[5] = -u.y; v.m[9] = -u.z;
    v.m[2] = f.x;  v.m[6] = f.y;  v.m[10] = f.z;
    v.m[12] = -dot(r, pos); v.m[13] = dot(u, pos); v.m[14] = -dot(f, pos);
    return v;
}

std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}
bool iequals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}
std::vector<std::string> splitWS(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (isspace((unsigned char)c)) { if (!cur.empty()) out.push_back(cur), cur.clear(); } else cur += c; }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
bool readFile(const std::string& path, std::vector<u8>& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? n : 0);
    size_t r = n > 0 ? fread(out.data(), 1, n, f) : 0;
    fclose(f); return r == (size_t)n;
}
bool fileExists(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0; }
std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '/' || last == '\\') return a + b;
    return a + "/" + b;
}

bool Tokenizer::eof() {
    for (;;) {
        while (p < src.size() && isspace((unsigned char)src[p])) { if (src[p] == '\n') line++; p++; }
        if (p + 1 < src.size() && src[p] == '/' && src[p + 1] == '/') { while (p < src.size() && src[p] != '\n') p++; continue; }
        break;
    }
    return p >= src.size();
}
std::string Tokenizer::next() {
    lastWasQuoted = false;
    if (eof()) return "";
    std::string t;
    if (src[p] == '"') {
        p++; lastWasQuoted = true;
        while (p < src.size() && src[p] != '"') { if (src[p] == '\n') line++; if (src[p] != '\r') t += src[p]; p++; }
        if (p < src.size()) p++;
        return t;
    }
    if (src[p] == '(') { // vector "(x,y,z)" possibly with spaces
        while (p < src.size() && src[p] != ')') { if (!isspace((unsigned char)src[p])) t += src[p]; p++; }
        if (p < src.size()) { t += ')'; p++; }
        return t;
    }
    while (p < src.size() && !isspace((unsigned char)src[p])) t += src[p++];
    return t;
}
std::string Tokenizer::peek() { size_t sp = p; int sl = line; bool q = lastWasQuoted; std::string t = next(); p = sp; line = sl; lastWasQuoted = q; return t; }
std::string Tokenizer::restOfLine() {
    std::string t;
    while (p < src.size() && src[p] != '\n') { if (src[p] != '\r') t += src[p]; p++; }
    return trim(t);
}
Vec3 Tokenizer::nextVec() {
    std::string t = next(); Vec3 v;
    if (!t.empty() && t[0] == '(') sscanf(t.c_str(), "(%f,%f,%f)", &v.x, &v.y, &v.z);
    else { v.x = (float)atof(t.c_str()); v.y = nextFloat(); v.z = nextFloat(); }
    return v;
}
