#include "render.h"
#include "vfs.h"

namespace pwgl {
#define GL_DEF(ret, name, args) PFN_##name name = nullptr;
GL_FUNCS(GL_DEF)
#undef GL_DEF
}

bool glLoadAll(void* (*getProc)(const char*)) {
    bool ok = true;
#define GL_LOAD(ret, name, args) pwgl::name = (PFN_##name)getProc(#name); if (!name) { logf("GL: missing %s", #name); ok = false; }
    GL_FUNCS(GL_LOAD)
#undef GL_LOAD
    return ok;
}

namespace render {
static int g_w = 640, g_h = 480;          // drawable size
static int vpX, vpY, vpW, vpH;             // 4:3 game viewport inside drawable
static GLuint g_prog, g_vao, g_vbo;
static GLint uMVP, uMV, uNrm, uLit, uLightDir, uAmb, uDir, uColMul, uFog, uFogOn, uFogCol, uTex;
static Mat4 g_proj, g_view, g_vp;
static Vec3 g_camPos; static Mat3 g_camRot;
static FogParams g_fog; static LightParams g_light;
static std::unordered_map<std::string, std::unique_ptr<Texture>> g_tex;
static Texture* g_white = nullptr;
static bool g_in2D = false;
static float g_fovx = 60.f;

static const char* VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol; layout(location=3) in vec3 aNrm;
uniform mat4 uMVP; uniform mat4 uMV; uniform mat3 uNrm; uniform int uLit; uniform vec3 uLightDir; uniform vec3 uAmb; uniform vec3 uDir;
uniform vec4 uColMul; uniform vec2 uFog; uniform int uFogOn;
out vec2 vUV; out vec4 vCol; out float vFog;
void main(){
  gl_Position = uMVP*vec4(aPos,1.0); vUV=aUV; vec4 c=aCol*uColMul;
  if(uLit==1){ vec3 n=normalize(uNrm*aNrm); float d=max(0.0,dot(n,-uLightDir)); c.rgb*=clamp(uAmb+uDir*d,0.0,1.0); }
  vCol=c; float z=(uMV*vec4(aPos,1.0)).z;
  vFog = (uFogOn==1) ? clamp((uFog.y-z)/max(1.0,uFog.y-uFog.x),0.0,1.0) : 1.0;
})";
static const char* FS = R"(#version 330 core
in vec2 vUV; in vec4 vCol; in float vFog; uniform sampler2D uTex; uniform vec3 uFogCol; out vec4 frag;
void main(){ vec4 t=texture(uTex,vUV)*vCol; t.rgb=mix(uFogCol,t.rgb,vFog); frag=t; })";

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, 2048, nullptr, log); fatal("shader: %s", log); }
    return s;
}

void resize(int w, int h) {
    g_w = w; g_h = h;
    // 4:3 pillar/letterbox to preserve the original 640x480 composition
    if (w * 3 > h * 4) { vpH = h; vpW = h * 4 / 3; vpX = (w - vpW) / 2; vpY = 0; }
    else { vpW = w; vpH = w * 3 / 4; vpX = 0; vpY = (h - vpH) / 2; }
}

bool init(int w, int h) {
    resize(w, h);
    g_prog = glCreateProgram();
    glAttachShader(g_prog, compile(GL_VERTEX_SHADER, VS)); glAttachShader(g_prog, compile(GL_FRAGMENT_SHADER, FS));
    glLinkProgram(g_prog);
    GLint ok; glGetProgramiv(g_prog, GL_LINK_STATUS, &ok); if (!ok) fatal("program link failed");
    glUseProgram(g_prog);
#define U(n) n = glGetUniformLocation(g_prog, #n)
    U(uMVP); U(uMV); U(uNrm); U(uLit); U(uLightDir); U(uAmb); U(uDir); U(uColMul); U(uFog); U(uFogOn); U(uFogCol); U(uTex);
#undef U
    glUniform1i(uTex, 0);
    glGenVertexArrays(1, &g_vao); glGenBuffers(1, &g_vbo);
    glBindVertexArray(g_vao); glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, 1 << 20, nullptr, GL_STREAM_DRAW);
    auto attribs = []() {
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)20);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)24);
    };
    attribs();
    Image wi; wi.w = wi.h = 4; wi.rgba.assign(64, 255);
    g_white = textureFromImage("$white", wi, false);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    logf("GL: %s / %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    return true;
}
int width() { return g_w; } int height() { return g_h; }

void beginFrame(float r, float g, float b) {
    glViewport(0, 0, g_w, g_h); glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glViewport(vpX, vpY, vpW, vpH); glEnable(GL_SCISSOR_TEST); glScissor(vpX, vpY, vpW, vpH);
    glClearColor(r, g, b, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDisable(GL_CULL_FACE);
    glUseProgram(g_prog); glBindVertexArray(g_vao); glActiveTexture(GL_TEXTURE0);
}
void endFrame() { glDisable(GL_SCISSOR_TEST); }
void clearDepth() { glDepthMask(GL_TRUE); glClear(GL_DEPTH_BUFFER_BIT); }

Texture* textureFromImage(const std::string& key, const Image& img, bool mip, bool clamp) {
    auto t = std::make_unique<Texture>();
    t->w = img.w; t->h = img.h; t->name = key;
    glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    if (mip) glGenerateMipmap(GL_TEXTURE_2D);
    Texture* r = t.get(); g_tex[key] = std::move(t); return r;
}
void updateTexture(Texture* t, const Image& img) {
    glBindTexture(GL_TEXTURE_2D, t->id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, img.w, img.h, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
}
Texture* whiteTexture() { return g_white; }

Texture* texture(const std::string& nameIn) {
    std::string name = lower(nameIn);
    auto it = g_tex.find(name);
    if (it != g_tex.end()) return it->second.get();
    std::string base = name; size_t dot = base.rfind('.'); if (dot != std::string::npos) base = base.substr(0, dot);
    size_t sl = base.find_last_of("\\/"); std::string file = sl == std::string::npos ? base : base.substr(sl + 1);
    const char* tries[] = {"textures\\%s.pcx", "textures\\%s.bmp", "%s.pcx", "%s.bmp", "bitmaps\\%s.bmp"};
    std::vector<u8> d; Image img;
    for (auto fmt : tries) {
        char p[300]; snprintf(p, sizeof p, fmt, file.c_str());
        if (vfs::read(p, d) && decodeImage(p, d, img)) return textureFromImage(name, img, true);
    }
    if (vfs::read(nameIn, d) && decodeImage(nameIn, d, img)) return textureFromImage(name, img, true);
    logf("texture not found: %s", nameIn.c_str());
    g_tex[name] = nullptr; return nullptr;
}

void setCamera(const Vec3& pos, const Mat3& rot, float fovx, float zn, float zf) {
    g_camPos = pos; g_camRot = rot; g_fovx = fovx;
    g_proj = Mat4::perspective(fovx * PI / 180.f, 4.f / 3.f, zn, zf);
    g_view = viewMatrix(pos, rot); g_vp = g_proj * g_view;
}
const Vec3& cameraPos() { return g_camPos; }
const Mat3& cameraRot() { return g_camRot; }
void setFog(const FogParams& f) { g_fog = f; glUniform3f(uFogCol, f.r, f.g, f.b); }
const FogParams& fog() { return g_fog; }
void setLight(const LightParams& l) { g_light = l; }
const LightParams& light() { return g_light; }

void setBlend(BlendMode m) {
    switch (m) {
    case BLEND_OPAQUE: glDisable(GL_BLEND); glDepthMask(GL_TRUE); break;
    case BLEND_SOFTADD: glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); glDepthMask(GL_FALSE); break;
    case BLEND_NEGATIVE: glEnable(GL_BLEND); glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR); glDepthMask(GL_FALSE); break;
    case BLEND_ADD: glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glDepthMask(GL_FALSE); break;
    case BLEND_ALPHA: glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); break;
    }
}
void setDepthTest(bool on) { if (on) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST); }

static void setUniforms(const Mat4& model, const Mat3& rot, bool lit, bool fogOn, float cr, float cg, float cb, float ca) {
    Mat4 mvp = g_vp * model, mv = g_view * model;
    glUniformMatrix4fv(uMVP, 1, GL_FALSE, mvp.m); glUniformMatrix4fv(uMV, 1, GL_FALSE, mv.m);
    float n[9]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) n[j * 3 + i] = rot.m[i * 3 + j];
    glUniformMatrix3fv(uNrm, 1, GL_FALSE, n);
    glUniform1i(uLit, lit ? 1 : 0);
    glUniform3f(uLightDir, g_light.dir.x, g_light.dir.y, g_light.dir.z);
    float a = g_light.ambient;
    glUniform3f(uAmb, g_light.ar * a, g_light.ag * a, g_light.ab * a);
    glUniform3f(uDir, g_light.dr * (1 - a), g_light.dg * (1 - a), g_light.db * (1 - a));
    glUniform4f(uColMul, cr, cg, cb, ca);
    glUniform2f(uFog, g_fog.start, g_fog.end); glUniform1i(uFogOn, (fogOn && g_fog.enabled) ? 1 : 0);
}

GpuMesh* uploadMesh(const std::vector<Vertex>& verts, const std::vector<GpuMesh::Part>& parts) {
    GpuMesh* m = new GpuMesh();
    glGenVertexArrays(1, &m->vao); glBindVertexArray(m->vao);
    glGenBuffers(1, &m->vbo); glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)20);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)24);
    m->count = (int)verts.size(); m->parts = parts;
    glBindVertexArray(g_vao); glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    return m;
}

void drawMesh(const GpuMesh& m, const Mat3& rot, const Vec3& pos, float scale, BlendMode mode, float cr, float cg, float cb, float ca, bool lit) {
    setBlend(mode);
    setUniforms(Mat4::fromRT(rot, pos, scale), rot, lit, mode == BLEND_OPAQUE, cr, cg, cb, ca);
    glBindVertexArray(m.vao);
    for (auto& p : m.parts) {
        glBindTexture(GL_TEXTURE_2D, p.tex ? p.tex->id : g_white->id);
        glDrawArrays(GL_TRIANGLES, p.first, p.count);
    }
    glBindVertexArray(g_vao); glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
}

void drawTriangles(const Vertex* v, int n, Texture* tex, BlendMode mode, bool fogOn, bool lit, bool depthWrite) {
    if (n <= 0) return;
    setBlend(mode); if (!depthWrite) glDepthMask(GL_FALSE);
    setUniforms(Mat4::identity(), Mat3(), lit, fogOn, 1, 1, 1, 1);
    glBindTexture(GL_TEXTURE_2D, tex ? tex->id : g_white->id);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    size_t bytes = (size_t)n * sizeof(Vertex);
    glBufferData(GL_ARRAY_BUFFER, std::max<size_t>(bytes, 1 << 16), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, v);
    glDrawArrays(GL_TRIANGLES, 0, n);
}

static Vertex mkv(const Vec3& p, float u, float v, float r, float g, float b, float a) {
    Vertex x; x.x = p.x; x.y = p.y; x.z = p.z; x.u = u; x.v = v;
    x.r = (u8)clampf(r * 255, 0, 255); x.g = (u8)clampf(g * 255, 0, 255); x.b = (u8)clampf(b * 255, 0, 255); x.a = (u8)clampf(a * 255, 0, 255);
    x.nx = 0; x.ny = -1; x.nz = 0; return x;
}

void drawQuad3D(const Vec3 c[4], Texture* tex, BlendMode mode, float r, float g, float b, float a, bool fogOn) {
    Vertex v[6] = {mkv(c[0], 0, 0, r, g, b, a), mkv(c[1], 1, 0, r, g, b, a), mkv(c[2], 1, 1, r, g, b, a),
                   mkv(c[0], 0, 0, r, g, b, a), mkv(c[2], 1, 1, r, g, b, a), mkv(c[3], 0, 1, r, g, b, a)};
    drawTriangles(v, 6, tex, mode, fogOn, false, mode == BLEND_OPAQUE);
}

void drawBillboard(const Vec3& pos, float size, Texture* tex, BlendMode mode, float r, float g, float b, float a, float rot, bool fogOn) {
    Vec3 right = g_camRot.col(0), down = g_camRot.col(1);
    float cs = cosf(rot), sn = sinf(rot);
    Vec3 rx = (right * cs + down * sn) * size, dy = (down * cs - right * sn) * size;
    Vec3 c[4] = {pos - rx - dy, pos + rx - dy, pos + rx + dy, pos - rx + dy};
    drawQuad3D(c, tex, mode, r, g, b, a, fogOn);
}

void drawLine3D(const Vec3& a, const Vec3& b, float r, float g, float b_, float al, BlendMode mode) {
    // thin camera-facing quad
    Vec3 d = b - a, toCam = g_camPos - a;
    Vec3 side = normalize(cross(d, toCam)) * std::max(0.6f, length(toCam) * 0.0025f);
    Vec3 c[4] = {a - side, a + side, b + side, b - side};
    drawQuad3D(c, g_white, mode, r, g, b_, al, false);
}

bool project(const Vec3& w, float& sx, float& sy, float& depth) {
    float x = w.x, y = w.y, z = w.z;
    float cx = g_vp.m[0] * x + g_vp.m[4] * y + g_vp.m[8] * z + g_vp.m[12];
    float cy = g_vp.m[1] * x + g_vp.m[5] * y + g_vp.m[9] * z + g_vp.m[13];
    float cw = g_vp.m[3] * x + g_vp.m[7] * y + g_vp.m[11] * z + g_vp.m[15];
    depth = cw;
    if (cw <= 0.01f) return false;
    sx = (cx / cw * 0.5f + 0.5f) * 640.f; sy = (1.f - (cy / cw * 0.5f + 0.5f)) * 480.f;
    return true;
}

void begin2D() {
    g_in2D = true;
    glDisable(GL_DEPTH_TEST);
    Mat4 o = Mat4::ortho(0, 640, 480, 0, -1, 1);
    glUniformMatrix4fv(uMVP, 1, GL_FALSE, o.m);
    Mat4 id = Mat4::identity(); glUniformMatrix4fv(uMV, 1, GL_FALSE, id.m);
    glUniform1i(uLit, 0); glUniform1i(uFogOn, 0); glUniform4f(uColMul, 1, 1, 1, 1);
}
void quad2D(float x, float y, float w, float h, Texture* tex, float u0, float v0, float u1, float v1, float r, float g, float b, float a, BlendMode mode) {
    Vertex v[6] = {mkv({x, y, 0}, u0, v0, r, g, b, a), mkv({x + w, y, 0}, u1, v0, r, g, b, a), mkv({x + w, y + h, 0}, u1, v1, r, g, b, a),
                   mkv({x, y, 0}, u0, v0, r, g, b, a), mkv({x + w, y + h, 0}, u1, v1, r, g, b, a), mkv({x, y + h, 0}, u0, v1, r, g, b, a)};
    setBlend(mode == BLEND_OPAQUE ? BLEND_ALPHA : mode);
    if (mode == BLEND_OPAQUE) glDisable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D, tex ? tex->id : g_white->id);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, 1 << 16, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof v, v);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}
void fill2D(float x, float y, float w, float h, float r, float g, float b, float a) { quad2D(x, y, w, h, g_white, 0, 0, 1, 1, r, g, b, a, BLEND_ALPHA); }
void end2D() { g_in2D = false; glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); }

bool screenshot(const std::string& path) {
    std::vector<u8> px((size_t)vpW * vpH * 4), fl(px.size());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(vpX, vpY, vpW, vpH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < vpH; y++) memcpy(&fl[(size_t)y * vpW * 4], &px[(size_t)(vpH - 1 - y) * vpW * 4], (size_t)vpW * 4);
    if (path.size() > 4 && path.substr(path.size() - 4) == ".bmp") return saveBMP(path, vpW, vpH, fl.data());
    return savePNG(path, vpW, vpH, fl.data());
}
}

void* (*g_glGetProc)(const char*) = nullptr;
