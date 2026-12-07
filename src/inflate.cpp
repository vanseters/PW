// Small RFC1951 inflater (zlib wrapper accepted) used for the intro video container.
#include "common.h"

namespace {
struct In { const u8* p; size_t n, i = 0; u32 bb = 0; int bk = 0; };
static bool need(In& s, int n) { while (s.bk < n) { if (s.i >= s.n) return false; s.bb |= (u32)s.p[s.i++] << s.bk; s.bk += 8; } return true; }
static u32 bits(In& s, int n) { if (!n) return 0; need(s, n); u32 v = s.bb & ((1u << n) - 1); s.bb >>= n; s.bk -= n; return v; }
struct Huff { i16 count[16]; i16 sym[320]; };
static void build(Huff& h, const u8* len, int n) {
    int offs[16]; memset(h.count, 0, sizeof h.count);
    for (int i = 0; i < n; i++) h.count[len[i]]++;
    h.count[0] = 0; offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h.count[i];
    for (int i = 0; i < n; i++) if (len[i]) h.sym[offs[len[i]]++] = (i16)i;
}
static int decode(In& s, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) {
        code |= (int)bits(s, 1); int c = h.count[l];
        if (code - c < first) return h.sym[index + (code - first)];
        index += c; first += c; first <<= 1; code <<= 1;
    }
    return -1;
}
static const short LB[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const short LE[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const short DB[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const short DE[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
}

// variant=true selects the InterActive Vision installer's modified Deflate (SETUP.EXE @0x408c98..0x4094fd):
// 4-bit block header (bit3 = final, type 5 fixed / 6 dynamic / 7 stored), stored blocks carry LEN without NLEN,
// and the code-length alphabet order is 18,17,16,0..15.
bool inflateVariant(const u8* src, size_t n, std::vector<u8>& out, bool variant, size_t* consumed) {
    In s{src, n};
    if (!variant && n >= 2 && (src[0] & 0x0f) == 8 && ((src[0] << 8) | src[1]) % 31 == 0) s.i = 2; // zlib header
    static const u8 ordStd[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    static const u8 ordVar[19] = {18, 17, 16, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    const u8* ord = variant ? ordVar : ordStd;
    int last;
    do {
        int type;
        if (variant) { u32 h = bits(s, 4); last = (h >> 3) & 1; int t = h & 7; type = t == 5 ? 1 : t == 6 ? 2 : t == 7 ? 0 : 3; }
        else { last = (int)bits(s, 1); type = (int)bits(s, 2); }
        if (type == 0 && variant) {
            int drop = s.bk & 7; s.bb >>= drop; s.bk -= drop;
            u32 len = bits(s, 16);
            for (u32 k = 0; k < len; k++) out.push_back((u8)bits(s, 8));
            continue;
        }
        if (type == 0) {
            s.bb = 0; s.bk = 0; if (s.i + 4 > s.n) return false;
            u16 len = (u16)(s.p[s.i] | (s.p[s.i + 1] << 8)); s.i += 4;
            if (s.i + len > s.n) return false;
            out.insert(out.end(), s.p + s.i, s.p + s.i + len); s.i += len;
            continue;
        }
        Huff lc, dc; u8 l[320];
        if (type == 1) {
            int i = 0; for (; i < 144; i++) l[i] = 8; for (; i < 256; i++) l[i] = 9; for (; i < 280; i++) l[i] = 7; for (; i < 288; i++) l[i] = 8;
            build(lc, l, 288); for (i = 0; i < 30; i++) l[i] = 5; build(dc, l, 30);
        } else if (type == 2) {
            int nl = (int)bits(s, 5) + 257, nd = (int)bits(s, 5) + 1, nc = (int)bits(s, 4) + 4;
            u8 cl[19] = {0}; for (int i = 0; i < nc; i++) cl[ord[i]] = (u8)bits(s, 3);
            Huff ch; build(ch, cl, 19); memset(l, 0, sizeof l);
            int i = 0;
            while (i < nl + nd) {
                int sym = decode(s, ch); if (sym < 0) return false;
                if (sym < 16) l[i++] = (u8)sym;
                else { int r, v = 0; if (sym == 16) { if (!i) return false; v = l[i - 1]; r = 3 + (int)bits(s, 2); } else if (sym == 17) r = 3 + (int)bits(s, 3); else r = 11 + (int)bits(s, 7);
                       if (i + r > nl + nd) return false; while (r--) l[i++] = (u8)v; }
            }
            build(lc, l, nl); build(dc, l + nl, nd);
        } else return false;
        for (;;) {
            int sym = decode(s, lc); if (sym < 0) return false;
            if (sym < 256) out.push_back((u8)sym);
            else if (sym == 256) break;
            else {
                sym -= 257; if (sym >= 29) return false;
                int L = LB[sym] + (int)bits(s, LE[sym]); int ds = decode(s, dc); if (ds < 0 || ds >= 30) return false;
                size_t D = (size_t)(DB[ds] + (int)bits(s, DE[ds])); if (D > out.size()) return false;
                size_t st = out.size() - D; for (int k = 0; k < L; k++) out.push_back(out[st + k]);
            }
        }
    } while (!last);
    if (consumed) *consumed = s.i;
    return true;
}
bool inflateData(const u8* src, size_t n, std::vector<u8>& out) { return inflateVariant(src, n, out, false, nullptr); }
