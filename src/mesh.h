#pragma once
#include "common.h"
#include "render.h"

// BSP model file (meshes\*.bsp) — layout recovered from loader @0x458020:
//  u32 nMat;   nMat  x 32 bytes  { u8 colors[9]; char texname[23]; }
//  u32 nVert;  nVert x 60 bytes  { float x,y,z; runtime[12] }
//  u32 nCorner;nCorner x 16 bytes{ i32 vert; i32 next; float u,v; }   (polygon corner linked lists)
//  u32 nFace;  nFace x 12 bytes  { i32 mat; i32 firstCorner; runtime }
//  u32 nNode;  nNode x 56 bytes  { float bbmin[3], bbmax[3]; float plane[4]; i32 face; i32 front; i32 back; i32 leafList; }
//  u32 nLeaf;  nLeaf x 8 bytes   { i32 face; i32 next; }
struct BspNode { Vec3 bbmin, bbmax; float plane[4]; int face, front, back, leaf; };
struct Model {
    std::string name;
    struct Poly { std::vector<Vec3> pts; Vec3 normal; int mat; };
    std::vector<Poly> polys;
    std::vector<BspNode> nodes;
    std::vector<std::string> matNames;
    Vec3 bbmin, bbmax; float radius = 0;
    GpuMesh* gpu = nullptr;
};

namespace models {
Model* get(const std::string& file);   // by file name, e.g. "aag1_b.bsp"
Model* byName(const std::string& meshlistName); // name from lists\meshlist.txt
bool loadMeshList();
}
