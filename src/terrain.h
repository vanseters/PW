#pragma once
#include "common.h"
#include "render.h"

// PW.Q terrain database — layout recovered from loader @0x4778a0:
//  u32 nTex; u32 nTiles; nTex x {u32 hash, u32 info};
//  nTiles x 66920 bytes { i32 quadTex[85] (1 + 2x2 + 4x4 + 8x8 row-major levels); char name[16]; float h[129][129] (row = z, col = x) }
//  nTex x { u8 pix[128*128]; u8 pal[768] }
// World: tile (tx,tz) covers x in [tx*8192, (tx+1)*8192), z likewise; cell = 64 units; world y = -h (y points down).
namespace terrain {
static const float TILE = 8192.f, CELL = 64.f;
bool loadDatabase(const std::string& path);
void clearMap();
void setTile(int tx, int tz, const std::string& name); // grid -6..6
void setSeaTile(const std::string& name);
float groundY(float x, float z);  // world y of terrain surface (0 = sea level, negative = up)
bool isWater(float x, float z);
Vec3 normalAt(float x, float z);
void draw();
// Texture for a briefing map / tile previews
Texture* tileTexture(const std::string& name);
}
