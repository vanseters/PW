#pragma once
#include "common.h"

struct Image {
    int w = 0, h = 0;
    std::vector<u8> rgba;           // w*h*4
    std::vector<u8> index;          // palettized source indices (optional)
    u8 palette[768] = {0};
    bool paletted = false;
    bool ok() const { return w > 0 && h > 0; }
};

bool decodePCX(const std::vector<u8>& d, Image& img);
bool decodeBMP(const std::vector<u8>& d, Image& img);
bool decodeImage(const std::string& name, const std::vector<u8>& d, Image& img);
bool savePNG(const std::string& path, int w, int h, const u8* rgba); // uncompressed-deflate PNG writer (debug/screenshots)
bool saveBMP(const std::string& path, int w, int h, const u8* rgba);
