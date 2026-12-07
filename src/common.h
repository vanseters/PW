// Common utilities: math, logging, strings.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <unordered_map>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t i32; typedef int16_t i16; typedef uint64_t u64;

void logf(const char* fmt, ...);
void setLogPath(const std::string& path);   // default: pacific_warriors.log in the working folder
[[noreturn]] void fatal(const char* fmt, ...);

static const float PI = 3.14159265358979f;
static const float TWO_PI = 6.28318530717958f;

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() {}
    Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }
};
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const Vec3& a) { return std::sqrt(dot(a, a)); }
inline float length2(const Vec3& a) { return dot(a, a); }
inline Vec3 normalize(const Vec3& a) { float l = length(a); return l > 1e-12f ? a / l : Vec3(0, 0, 0); }
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float wrapAngle(float a) { while (a > PI) a -= TWO_PI; while (a < -PI) a += TWO_PI; return a; }

// Row-major 3x3 rotation (columns = right, up, forward in world space)
struct Mat3 {
    float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    Vec3 col(int c) const { return {m[c], m[3 + c], m[6 + c]}; }
    void setCol(int c, const Vec3& v) { m[c] = v.x; m[3 + c] = v.y; m[6 + c] = v.z; }
    Vec3 operator*(const Vec3& v) const { return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z, m[6] * v.x + m[7] * v.y + m[8] * v.z}; }
    Mat3 operator*(const Mat3& o) const {
        Mat3 r;
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i * 3 + j] = m[i * 3] * o.m[j] + m[i * 3 + 1] * o.m[3 + j] + m[i * 3 + 2] * o.m[6 + j];
        return r;
    }
    Mat3 transposed() const { Mat3 r; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i * 3 + j] = m[j * 3 + i]; return r; }
    static Mat3 rotX(float a) { Mat3 r; float c = cosf(a), s = sinf(a); r.m[4] = c; r.m[5] = -s; r.m[7] = s; r.m[8] = c; return r; }
    static Mat3 rotY(float a) { Mat3 r; float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[2] = s; r.m[6] = -s; r.m[8] = c; return r; }
    static Mat3 rotZ(float a) { Mat3 r; float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[1] = -s; r.m[3] = s; r.m[4] = c; return r; }
    // Original game convention: orientation (pitch=x, yaw=y, roll=z) applied as Y * X * Z
    static Mat3 fromEuler(const Vec3& e) { return rotY(e.y) * rotX(e.x) * rotZ(e.z); }
    void orthonormalize() {
        Vec3 f = normalize(col(2)); Vec3 u = col(1);
        Vec3 r = normalize(cross(u, f)); u = cross(f, r);
        setCol(0, r); setCol(1, u); setCol(2, f);
    }
};

struct Mat4 {
    float m[16]; // column-major (OpenGL)
    static Mat4 identity() { Mat4 r; memset(r.m, 0, sizeof r.m); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) {
            float s = 0; for (int k = 0; k < 4; k++) s += m[k * 4 + rr] * o.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
        return r;
    }
    static Mat4 fromRT(const Mat3& R, const Vec3& t, float scale = 1.f) {
        Mat4 r = identity();
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[j * 4 + i] = R.m[i * 3 + j] * scale;
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r;
    }
    static Mat4 perspective(float fovxRad, float aspect, float zn, float zf) {
        // Game uses a horizontal field of view; build GL clip matrix. World is left-handed (+z forward) with y down.
        Mat4 r; memset(r.m, 0, sizeof r.m);
        float fx = 1.f / tanf(fovxRad * 0.5f), fy = fx * aspect;
        r.m[0] = fx; r.m[5] = fy; r.m[10] = (zf + zn) / (zf - zn); r.m[11] = 1; r.m[14] = -2 * zf * zn / (zf - zn);
        return r;
    }
    static Mat4 ortho(float l, float r_, float b, float t, float n, float f) {
        Mat4 r = identity();
        r.m[0] = 2 / (r_ - l); r.m[5] = 2 / (t - b); r.m[10] = -2 / (f - n);
        r.m[12] = -(r_ + l) / (r_ - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(f + n) / (f - n); return r;
    }
};

// Camera view matrix: world -> camera (x right, y down, z forward), then flip y for GL.
Mat4 viewMatrix(const Vec3& pos, const Mat3& rot);

struct Rng {
    u32 s = 12345;
    u32 next() { s = s * 1103515245u + 12345u; return (s >> 16) & 0x7fff; }
    float f() { return next() / 32767.f; }
    float range(float a, float b) { return a + (b - a) * f(); }
};
extern Rng g_rng;

std::string lower(std::string s);
std::string trim(const std::string& s);
bool iequals(const std::string& a, const std::string& b);
std::vector<std::string> splitWS(const std::string& s);
bool readFile(const std::string& path, std::vector<u8>& out);
bool fileExists(const std::string& path);
std::string joinPath(const std::string& a, const std::string& b);

// Tokenizer for the game's text formats (lists, levels, scripts). Handles quoted
// strings spanning lines, "(x,y,z)" vectors and // comments.
struct Tokenizer {
    std::string src; size_t p = 0; int line = 1;
    explicit Tokenizer(std::string s) : src(std::move(s)) {}
    bool eof();
    std::string next();          // returns next token ("" at eof); quoted tokens returned without quotes
    std::string peek();
    bool lastWasQuoted = false;
    std::string restOfLine();
    float nextFloat() { return (float)atof(next().c_str()); }
    int nextInt() { return atoi(next().c_str()); }
    Vec3 nextVec();
};
