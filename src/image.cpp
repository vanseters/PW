#include "image.h"

static u16 rd16(const u8* p) { return (u16)(p[0] | (p[1] << 8)); }
static u32 rd32(const u8* p) { return (u32)(p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24)); }

bool decodePCX(const std::vector<u8>& d, Image& img) {
    if (d.size() < 128 || d[0] != 0x0A) return false;
    int bpp = d[3], planes = d[65], bpl = rd16(&d[66]);
    int xmin = rd16(&d[4]), ymin = rd16(&d[6]), xmax = rd16(&d[8]), ymax = rd16(&d[10]);
    int w = xmax - xmin + 1, h = ymax - ymin + 1;
    if (w <= 0 || h <= 0 || bpp != 8) return false;
    int lineBytes = bpl * planes;
    std::vector<u8> raw((size_t)lineBytes * h);
    size_t p = 128, o = 0;
    while (o < raw.size() && p < d.size()) {
        u8 c = d[p++];
        if ((c & 0xC0) == 0xC0) { int n = c & 0x3F; u8 v = p < d.size() ? d[p++] : 0; while (n-- && o < raw.size()) raw[o++] = v; }
        else raw[o++] = c;
    }
    img.w = w; img.h = h; img.rgba.resize((size_t)w * h * 4);
    if (planes == 1) {
        img.paletted = true;
        if (d.size() >= 769 && d[d.size() - 769] == 0x0C) memcpy(img.palette, &d[d.size() - 768], 768);
        else for (int i = 0; i < 256; i++) img.palette[i * 3] = img.palette[i * 3 + 1] = img.palette[i * 3 + 2] = (u8)i;
        img.index.resize((size_t)w * h);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            u8 i = raw[(size_t)y * lineBytes + x]; img.index[(size_t)y * w + x] = i;
            u8* q = &img.rgba[((size_t)y * w + x) * 4];
            q[0] = img.palette[i * 3]; q[1] = img.palette[i * 3 + 1]; q[2] = img.palette[i * 3 + 2]; q[3] = 255;
        }
    } else if (planes >= 3) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            u8* q = &img.rgba[((size_t)y * w + x) * 4];
            q[0] = raw[(size_t)y * lineBytes + x]; q[1] = raw[(size_t)y * lineBytes + bpl + x]; q[2] = raw[(size_t)y * lineBytes + 2 * bpl + x];
            q[3] = planes == 4 ? raw[(size_t)y * lineBytes + 3 * bpl + x] : 255;
        }
    } else return false;
    return true;
}

bool decodeBMP(const std::vector<u8>& d, Image& img) {
    if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') return false;
    u32 off = rd32(&d[10]), hs = rd32(&d[14]);
    int w = (int)rd32(&d[18]), h = (int)rd32(&d[22]); int bpp = rd16(&d[28]); u32 comp = rd32(&d[30]);
    bool flip = h > 0; if (h < 0) h = -h;
    if (comp != 0 || w <= 0 || h <= 0) return false;
    img.w = w; img.h = h; img.rgba.assign((size_t)w * h * 4, 255);
    int stride = ((w * bpp + 31) / 32) * 4;
    if (bpp == 8) {
        u32 ncol = rd32(&d[46]); if (!ncol) ncol = 256;
        const u8* pal = &d[14 + hs];
        img.paletted = true; img.index.resize((size_t)w * h);
        for (u32 i = 0; i < 256; i++) {
            if (i < ncol) { img.palette[i * 3] = pal[i * 4 + 2]; img.palette[i * 3 + 1] = pal[i * 4 + 1]; img.palette[i * 3 + 2] = pal[i * 4]; }
        }
        for (int y = 0; y < h; y++) {
            const u8* row = &d[off + (size_t)(flip ? h - 1 - y : y) * stride];
            for (int x = 0; x < w; x++) {
                u8 i = row[x]; img.index[(size_t)y * w + x] = i; u8* q = &img.rgba[((size_t)y * w + x) * 4];
                q[0] = img.palette[i * 3]; q[1] = img.palette[i * 3 + 1]; q[2] = img.palette[i * 3 + 2];
            }
        }
    } else if (bpp == 24 || bpp == 32) {
        int bp = bpp / 8;
        for (int y = 0; y < h; y++) {
            const u8* row = &d[off + (size_t)(flip ? h - 1 - y : y) * stride];
            for (int x = 0; x < w; x++) { u8* q = &img.rgba[((size_t)y * w + x) * 4]; q[0] = row[x * bp + 2]; q[1] = row[x * bp + 1]; q[2] = row[x * bp]; }
        }
    } else if (bpp == 4) {
        const u8* pal = &d[14 + hs];
        for (int y = 0; y < h; y++) {
            const u8* row = &d[off + (size_t)(flip ? h - 1 - y : y) * stride];
            for (int x = 0; x < w; x++) { int i = (row[x / 2] >> ((x & 1) ? 0 : 4)) & 15; u8* q = &img.rgba[((size_t)y * w + x) * 4]; q[0] = pal[i * 4 + 2]; q[1] = pal[i * 4 + 1]; q[2] = pal[i * 4]; }
        }
    } else return false;
    return true;
}

bool decodeImage(const std::string& name, const std::vector<u8>& d, Image& img) {
    if (d.size() > 2 && d[0] == 'B' && d[1] == 'M') return decodeBMP(d, img);
    if (!d.empty() && d[0] == 0x0A) return decodePCX(d, img);
    (void)name; return false;
}

static u32 crcTable[256];
static void crcInit() { for (u32 n = 0; n < 256; n++) { u32 c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crcTable[n] = c; } }
static u32 crc(const u8* b, size_t n, u32 c = 0xffffffffu) { for (size_t i = 0; i < n; i++) c = crcTable[(c ^ b[i]) & 0xff] ^ (c >> 8); return c; }

bool savePNG(const std::string& path, int w, int h, const u8* rgba) {
    crcInit();
    std::vector<u8> raw; raw.reserve((size_t)(w * 3 + 1) * h);
    for (int y = 0; y < h; y++) { raw.push_back(0); for (int x = 0; x < w; x++) { const u8* p = rgba + ((size_t)y * w + x) * 4; raw.push_back(p[0]); raw.push_back(p[1]); raw.push_back(p[2]); } }
    std::vector<u8> z = {0x78, 0x01};
    size_t pos = 0; u32 a = 1, b = 0;
    for (u8 c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    while (pos < raw.size()) {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0); z.push_back(n & 0xff); z.push_back(n >> 8); z.push_back(~n & 0xff); z.push_back((~n >> 8) & 0xff);
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n); pos += n;
    }
    u32 ad = (b << 16) | a; z.push_back(ad >> 24); z.push_back(ad >> 16); z.push_back(ad >> 8); z.push_back(ad);
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
    auto be = [&](u32 v) { u8 t[4] = {(u8)(v >> 24), (u8)(v >> 16), (u8)(v >> 8), (u8)v}; fwrite(t, 1, 4, f); };
    auto chunk = [&](const char* ty, const std::vector<u8>& data) {
        be((u32)data.size()); std::vector<u8> t(ty, ty + 4); t.insert(t.end(), data.begin(), data.end());
        fwrite(t.data(), 1, t.size(), f); be(crc(t.data(), t.size()) ^ 0xffffffffu);
    };
    static const u8 sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; fwrite(sig, 1, 8, f);
    std::vector<u8> ihdr = {(u8)(w >> 24), (u8)(w >> 16), (u8)(w >> 8), (u8)w, (u8)(h >> 24), (u8)(h >> 16), (u8)(h >> 8), (u8)h, 8, 2, 0, 0, 0};
    chunk("IHDR", ihdr); chunk("IDAT", z); chunk("IEND", {});
    fclose(f); return true;
}

bool saveBMP(const std::string& path, int w, int h, const u8* rgba) {
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
    int stride = (w * 3 + 3) & ~3; u32 size = 54 + stride * h;
    u8 hd[54] = {'B', 'M'}; memcpy(hd + 2, &size, 4); u32 off = 54; memcpy(hd + 10, &off, 4); u32 hs = 40; memcpy(hd + 14, &hs, 4);
    memcpy(hd + 18, &w, 4); memcpy(hd + 22, &h, 4); hd[26] = 1; hd[28] = 24; fwrite(hd, 1, 54, f);
    std::vector<u8> row(stride);
    for (int y = h - 1; y >= 0; y--) { for (int x = 0; x < w; x++) { const u8* p = rgba + ((size_t)y * w + x) * 4; row[x * 3] = p[2]; row[x * 3 + 1] = p[1]; row[x * 3 + 2] = p[0]; } fwrite(row.data(), 1, stride, f); }
    fclose(f); return true;
}
