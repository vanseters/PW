#pragma once
#include "common.h"
#include "gl.h"
#include "image.h"

// Blend modes recovered from the original renderer (SetRenderState sequences @0x45ad90)
enum BlendMode {
    BLEND_OPAQUE = 0,     // no blend, z-write, fog
    BLEND_SOFTADD = 1,    // ONE, INVSRCCOLOR, no z-write, no fog
    BLEND_NEGATIVE = 2,   // ZERO, INVSRCCOLOR, no z-write
    BLEND_ADD = 3,        // ONE, ONE
    BLEND_ALPHA = 4,      // SRCALPHA, INVSRCALPHA
};

struct Texture { GLuint id = 0; int w = 0, h = 0; std::string name; };

struct Vertex { float x, y, z; float u, v; u8 r, g, b, a; float nx, ny, nz; };

struct GpuMesh {
    GLuint vao = 0, vbo = 0; int count = 0;
    struct Part { int first, count; Texture* tex; u8 r, g, b; };
    std::vector<Part> parts;
};

struct FogParams { bool enabled = true; float start = 6000, end = 10000; float r = 0.75f, g = 0.75f, b = 0.75f; };
struct LightParams { Vec3 dir = normalize(Vec3(0.3f, 1.f, 0.5f)); float ambient = 0.8f; float ar = 1, ag = 1, ab = 1; float dr = 1, dg = 1, db = 1; };

namespace render {
bool init(int w, int h);
void resize(int w, int h);
void beginFrame(float r, float g, float b);
void endFrame();
void clearDepth();
int width(); int height();

Texture* texture(const std::string& name);              // loads "textures\\name.pcx" via VFS (cached); nullptr if missing
Texture* textureFromImage(const std::string& key, const Image& img, bool mip = true, bool clamp = false);
Texture* whiteTexture();
void updateTexture(Texture* t, const Image& img);

// 3D
void setCamera(const Vec3& pos, const Mat3& rot, float fovxDeg = 60.f, float zn = 1.f, float zf = 10000.f);
const Vec3& cameraPos(); const Mat3& cameraRot();
void setFog(const FogParams& f);
const FogParams& fog();
void setLight(const LightParams& l);
const LightParams& light();
void setBlend(BlendMode m);
void setDepthTest(bool on);
void drawMesh(const GpuMesh& m, const Mat3& rot, const Vec3& pos, float scale = 1.f, BlendMode mode = BLEND_OPAQUE,
              float cr = 1, float cg = 1, float cb = 1, float ca = 1, bool lit = true);
void drawTriangles(const Vertex* v, int n, Texture* tex, BlendMode mode, bool fog, bool lit = false, bool depthWrite = true);
void drawBillboard(const Vec3& pos, float size, Texture* tex, BlendMode mode, float r = 1, float g = 1, float b = 1, float a = 1, float rot = 0, bool fog = false);
void drawQuad3D(const Vec3 c[4], Texture* tex, BlendMode mode, float r, float g, float b, float a, bool fog);
void drawLine3D(const Vec3& a, const Vec3& b, float r, float g, float b_, float al, BlendMode mode = BLEND_ADD);
bool project(const Vec3& world, float& sx, float& sy, float& depth); // to 640x480 virtual screen

GpuMesh* uploadMesh(const std::vector<Vertex>& verts, const std::vector<GpuMesh::Part>& parts);

// 2D (virtual 640x480 screen space, origin top-left)
void begin2D();
void quad2D(float x, float y, float w, float h, Texture* tex, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1,
            float r = 1, float g = 1, float b = 1, float a = 1, BlendMode mode = BLEND_ALPHA);
void fill2D(float x, float y, float w, float h, float r, float g, float b, float a);
void end2D();

bool screenshot(const std::string& path);
}
