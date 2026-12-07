#include "game.h"
#include "vfs.h"
#include "terrain.h"
#include "platform.h"

// In-game HUD. Coordinates and texture sub-rectangles are taken from the original HUD routines
// (@0x430440 energy, @0x430610 score, @0x4308b0 weapons) which blit 1:1 from 128x128 atlases:
//   if2 (if2ny3) = translucent panels + labels, if6 (if6ny) = panel frames, if4 (if4ny4) = digits.
namespace hud {
struct Glyph { int x, y, w, h; };
static std::unordered_map<int, Glyph> g_font;
static Texture* g_fontTex = nullptr;
static int g_lineH = 13, g_space = 4;
static Texture *if2, *if4, *if6, *tgt, *lives, *reticle;
static const Glyph DIG[10] = {{1, 1, 13, 24}, {15, 1, 10, 24}, {26, 1, 12, 24}, {39, 1, 13, 24}, {53, 1, 15, 24}, {69, 1, 12, 24}, {82, 1, 13, 24}, {96, 1, 13, 24}, {110, 1, 13, 24}, {1, 26, 13, 24}};

static Texture* keyed(const std::string& file, const std::string& key) {
    std::vector<u8> d; Image img;
    if (!vfs::read(file, d) || !decodeImage(file, d, img)) return nullptr;
    // black (index 0) is transparent in font / HUD frames
    for (size_t i = 0; i < img.rgba.size(); i += 4) if (img.rgba[i] < 8 && img.rgba[i + 1] < 8 && img.rgba[i + 2] < 8) img.rgba[i + 3] = 0;
    return render::textureFromImage(key, img, false, true);
}

void init() {
    std::string t;
    if (vfs::readText("fonts\\font1.fnt", t)) {
        std::vector<std::string> ls; std::string cur;
        for (char c : t) { if (c == '\n') { ls.push_back(cur); cur.clear(); } else if (c != '\r') cur += c; }
        if (!cur.empty()) ls.push_back(cur);
        if (ls.size() > 3) { g_lineH = atoi(ls[1].c_str()); g_space = atoi(ls[2].c_str()); }
        for (size_t i = 4; i < ls.size(); i++) {
            const std::string& l = ls[i]; if (l.size() < 3) continue;
            Glyph g; if (sscanf(l.c_str() + 2, "%d,%d %d,%d", &g.x, &g.y, &g.w, &g.h) == 4) g_font[(u8)l[0]] = g;
        }
        g_fontTex = keyed("fonts\\font1.bmp", "$font1");
    }
    if2 = keyed("textures\\if2ny3.pcx", "$if2"); if4 = keyed("textures\\if4ny4.pcx", "$if4"); if6 = keyed("textures\\if6ny.pcx", "$if6");
    tgt = keyed("textures\\tgtbox.pcx", "$tgt"); reticle = keyed("textures\\sigtek1.pcx", "$sigtek");
    lives = keyed("bitmaps\\lives.bmp", "$lives");
    if (!if2) if2 = render::texture("if2nv3");
}

static void blit(Texture* t, float x, float y, float sx, float sy, float w, float h, BlendMode m = BLEND_ALPHA, float a = 1.f) {
    if (!t) return;
    float c = a < 1.f ? 0.4f : 1.f; // panels: vertex colour 0.4 (@0x45b060)
    render::quad2D(x, y, w, h, t, sx / t->w, sy / t->h, (sx + w) / t->w, (sy + h) / t->h, c, c, c, a < 1.f ? 0.85f : a, m);
}

float textWidth(const std::string& s, float sc) {
    float w = 0;
    for (unsigned char c : s) { if (c == ' ') { w += g_space * sc; continue; } auto it = g_font.find(c); if (it != g_font.end()) w += (it->second.w + 1) * sc; }
    return w;
}
void drawText(float x, float y, const std::string& s, float r, float g, float b, float a, float sc) {
    if (!g_fontTex) return;
    float cx = x;
    for (unsigned char c : s) {
        if (c == '\n') { cx = x; y += g_lineH * sc; continue; }
        if (c == ' ') { cx += g_space * sc; continue; }
        auto it = g_font.find(c); if (it == g_font.end()) continue;
        const Glyph& gl = it->second;
        render::quad2D(cx, y, gl.w * sc, gl.h * sc, g_fontTex, gl.x / 128.f, gl.y / 128.f, (gl.x + gl.w) / 128.f, (gl.y + gl.h) / 128.f, r, g, b, a, BLEND_ALPHA);
        cx += (gl.w + 1) * sc;
    }
}
void drawTextCentered(float cx, float y, const std::string& s, float r, float g, float b, float a, float sc) {
    // multi-line centred
    size_t st = 0;
    while (st <= s.size()) {
        size_t e = s.find('\n', st); if (e == std::string::npos) e = s.size();
        std::string line = s.substr(st, e - st);
        drawText(cx - textWidth(line, sc) * 0.5f, y, line, r, g, b, a, sc);
        y += g_lineH * sc; st = e + 1;
    }
}

static float numWidth(const std::string& s) { float w = 0; for (char c : s) if (c >= '0' && c <= '9') w += DIG[c - '0'].w + 1; return w; }
static void drawNumber(float x, float y, int v, int align) { // align: 0 centre, 1 right
    std::string s = std::to_string(std::max(0, v));
    float w = numWidth(s);
    float cx = align == 0 ? x - w * 0.5f : x - w;
    for (char c : s) { const Glyph& g = DIG[c - '0']; blit(if4, cx, y, g.x, g.y, g.w, g.h, BLEND_ALPHA); cx += g.w + 1; }
}

static void panelEnergy(World& w) {
    blit(if2, 10, 440, 1, 8, 60, 31, BLEND_ALPHA, 0.6f);
    blit(if2, 19, 426, 1.5f, 107.5f, 41, 7);
    blit(if6, 7, 436, 1.5f, 1.5f, 67, 39);
    drawNumber(40, 444, (int)ceilf(playerEnergy(w.player)), 0);
    for (int i = 0; i < std::min(w.ps.lives, 6); i++) if (lives) render::quad2D(80 + i * 18.f, 452, 16, 16, lives, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_ALPHA);
}
static void panelScore(World& w) {
    blit(if2, 530, 10, 1, 8, 100, 31, BLEND_ALPHA, 0.6f);
    blit(if2, 548, 49, 1.5f, 98.5f, 62, 7);
    blit(if6, 527, 6, 1.5f, 42.5f, 107, 39);
    drawNumber(625, 14, w.ps.score, 1);
}
static Texture* icon(const char* bmp) { std::string f = defs::bmpFile(bmp); return render::texture(f.empty() ? bmp : f); }
static void panelWeapons(World& w) {
    // main weapons (primary + secondary)
    blit(if2, 382, 440, 1, 8, 111, 31, BLEND_ALPHA, 0.6f);
    blit(if2, 379, 426, 1.5f, 80.5f, 110, 7);
    blit(if6, 379, 436, 1.5f, 83.5f, 117, 39);
    static const char* pri[PRI_COUNT] = {"pup_mgun", "pup_glow", "pup_revo"};
    static const char* sec[SEC_COUNT] = {"pus_ligh", "pus_craz", "pus_miss", "pus_plas"};
    const PlayerState& s = w.ps;
    render::quad2D(400 - 12, 455 - 12, 24, 24, icon(pri[s.primary]), 0, 0, 1, 1, 1, 1, 1, 1, BLEND_SOFTADD);
    for (int i = 0; i < s.primaryLevel[s.primary]; i++) blit(if6, 427, 465 - i * 6.f, 1.5f, 1.5f, 6, 4);
    if (s.secondary >= 0) {
        render::quad2D(448 - 12, 455 - 12, 24, 24, icon(sec[s.secondary]), 0, 0, 1, 1, 1, 1, 1, 1, BLEND_SOFTADD);
        for (int i = 0; i < s.secondaryLevel[s.secondary]; i++) blit(if6, 475, 465 - i * 6.f, 1.5f, 1.5f, 6, 4);
    }
    // special weapon
    blit(if2, 520, 440, 1, 8, 111, 31, BLEND_ALPHA, 0.6f);
    blit(if2, 524, 426, 1.5f, 89.5f, 100, 7);
    blit(if6, 517, 436, 1.5f, 83.5f, 117, 39);
    static const char* spc[SPC_COUNT] = {"pu_rock", "pu_torp", "pu_puls", "pu_clus"};
    render::quad2D(538 - 12, 455 - 12, 24, 24, icon(spc[s.special]), 0, 0, 1, 1, 1, 1, 1, 1, BLEND_SOFTADD);
    drawNumber(625, 444, s.specialCount[s.special], 1);
}

static void arrowAndTargets(World& w) {
    Entity* p = w.player; if (!p) return;
    // target boxes on registered enemies
    Entity* nearest = nullptr; float nd = 1e12f;
    for (auto& e : w.ents) {
        if (!e->isTarget()) continue;
        float d = length2(e->pos - p->pos);
        if (d < nd) { nd = d; nearest = e.get(); }
        float sx, sy, z;
        if (d < 4000.f * 4000.f && render::project(e->pos, sx, sy, z) && sx > 0 && sx < 640 && sy > 0 && sy < 480)
            if (tgt) {
                const float c = 6.f, h = 9.f; // four flipped corner glyphs form the target box
                render::quad2D(sx - h, sy - h, c, c, tgt, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_ALPHA);
                render::quad2D(sx + h - c, sy - h, c, c, tgt, 1, 0, 0, 1, 1, 1, 1, 1, BLEND_ALPHA);
                render::quad2D(sx - h, sy + h - c, c, c, tgt, 0, 1, 1, 0, 1, 1, 1, 1, BLEND_ALPHA);
                render::quad2D(sx + h - c, sy + h - c, c, c, tgt, 1, 1, 0, 0, 1, 1, 1, 1, BLEND_ALPHA);
            }
    }
    // reticle: projected point ahead of the plane
    float sx, sy, z;
    if (!playerRespawning(p) && render::project(p->pos + p->fwd() * 300.f, sx, sy, z) && reticle)
        render::quad2D(sx - 16, sy - 16, 32, 32, reticle, 0, 0, 1, 1, 1, 1, 1, 1, BLEND_SOFTADD);
    // 3D arrow (arrow_r mesh) at top centre pointing to the nearest enemy
    if (nearest) {
        static Model* arrow = models::byName("arrow_r");
        if (arrow && arrow->gpu) {
            render::end2D();
            const Mat3& cr = render::cameraRot(); const Vec3& cp = render::cameraPos();
            Vec3 ap = cp + cr.col(2) * 3.2f + cr.col(1) * -1.22f; // top centre of view
            Vec3 dir = normalize(nearest->pos - p->pos);
            Mat3 r; r.setCol(2, dir); r.setCol(1, cr.col(1)); r.orthonormalize();
            render::setDepthTest(false);
            render::drawMesh(*arrow->gpu, r, ap - dir * 0.12f, 1.f, BLEND_OPAQUE, 1, 1, 1, 1, false);
            render::setDepthTest(true);
            render::begin2D();
        }
    }
}

void draw(World& w) {
    render::begin2D();
    arrowAndTargets(w);
    panelEnergy(w); panelScore(w); panelWeapons(w);
    // script messages: centred near the top, as in the original message panel
    float y = 110;
    for (auto& m : w.messages) {
        float a = std::min(1.f, m.time * 2.f);
        drawTextCentered(320, y, m.text, 1, 1, 1, a);
        y += 14.f * (1 + (float)std::count(m.text.begin(), m.text.end(), '\n')) + 8;
    }
    if (w.paused) drawTextCentered(320, 230, "PAUSED", 1, 1, 1, 1, 2.f);
    render::end2D();
}
}
