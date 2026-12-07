// Imports the original CD (BIN/CUE) into a data folder the engine can run from:
//   1. ISO9660 on the MODE2/2352 data track -> SETUP.EXE
//   2. SETUP.EXE overlay: chain of blocks {u32 type, u32 size, ...}; type 0x1123a = compressed file table,
//      type 0x7f7f = file data area. Files use the installer's modified Deflate.
//   3. CD-DA tracks -> music\trackNN.wav (44.1 kHz stereo)
#include "common.h"
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

bool inflateVariant(const u8* src, size_t n, std::vector<u8>& out, bool variant, size_t* consumed);

static void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); i++) {
        char c = path[i]; cur += c;
        if ((c == '/' || c == '\\') && cur.size() > 1) {
#ifdef _WIN32
            _mkdir(cur.c_str());
#else
            mkdir(cur.c_str(), 0755);
#endif
        }
    }
#ifdef _WIN32
    _mkdir(path.c_str());
#else
    mkdir(path.c_str(), 0755);
#endif
}
static u32 rd32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u16 rd16(const u8* p) { return (u16)(p[0] | (p[1] << 8)); }

struct Track { int num; bool audio; long startSector; long pregap; };

static bool writeFile(const std::string& path, const u8* d, size_t n) {
    size_t sl = path.find_last_of("/\\"); if (sl != std::string::npos) mkdirs(path.substr(0, sl));
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
    fwrite(d, 1, n, f); fclose(f); return true;
}

void (*g_importProgress)(float) = nullptr;   // optional UI callback, 0..1
static void progress(float f) { if (g_importProgress) g_importProgress(f); }

int importDisc(const std::string& pickedPath, const std::string& outDir, std::string& err) {
    // accept either file of the pair: if the .bin was chosen, use the .cue beside it
    std::string cuePath = pickedPath;
    if (cuePath.size() > 4 && lower(cuePath.substr(cuePath.size() - 4)) == ".bin") {
        std::string base = cuePath.substr(0, cuePath.size() - 4);
        cuePath = fileExists(base + ".cue") ? base + ".cue" : fileExists(base + ".CUE") ? base + ".CUE" : base + ".cue";
    }
    progress(0);
    std::vector<u8> cue;
    if (!readFile(cuePath, cue)) { err = "Could not find the .cue file (" + cuePath + "). Keep Pw.cue and Pw.bin together in the same folder."; return 1; }
    std::string cs((const char*)cue.data(), cue.size()), binName;
    std::vector<Track> tracks;
    Tokenizer tk(cs);
    while (!tk.eof()) {
        std::string k = lower(tk.next());
        if (k == "file") binName = tk.next();
        else if (k == "track") { Track t; t.num = tk.nextInt(); t.audio = lower(tk.next()) == "audio"; t.startSector = 0; t.pregap = 0; tracks.push_back(t); }
        else if (k == "index") { int idx = tk.nextInt(); int mm, ss, ff; std::string tm = tk.next(); if (sscanf(tm.c_str(), "%d:%d:%d", &mm, &ss, &ff) == 3 && idx == 1 && !tracks.empty()) tracks.back().startSector = (mm * 60 + ss) * 75 + ff; }
    }
    size_t sl = cuePath.find_last_of("/\\");
    std::string binPath = (sl == std::string::npos ? "" : cuePath.substr(0, sl + 1)) + binName;
    FILE* bin = fopen(binPath.c_str(), "rb");
    if (!bin) { // tolerate renamed .bin next to the .cue
        binPath = cuePath.substr(0, cuePath.size() - 4) + ".bin"; bin = fopen(binPath.c_str(), "rb");
    }
    if (!bin) { err = "Could not open " + binName + ". Keep Pw.cue and Pw.bin together in the same folder."; return 1; }
    fseek(bin, 0, SEEK_END); long binSize = ftell(bin);
    const int S = 2352;
    auto sector = [&](long n, u8* out2048) { fseek(bin, n * S + 24, SEEK_SET); return fread(out2048, 1, 2048, bin) == 2048; };
    // ---- ISO9660: find SETUP.EXE in the root directory
    u8 pvd[2048]; if (!sector(16, pvd) || memcmp(pvd + 1, "CD001", 5)) { err = "data track is not ISO9660"; fclose(bin); return 1; }
    u32 rootLba = rd32(pvd + 156 + 2), rootSize = rd32(pvd + 156 + 10);
    std::vector<u8> dir(((rootSize + 2047) / 2048) * 2048);
    for (u32 i = 0; i < dir.size() / 2048; i++) sector(rootLba + i, &dir[i * 2048]);
    u32 setLba = 0, setSize = 0;
    for (size_t i = 0; i < dir.size();) {
        u8 l = dir[i]; if (!l) { i = (i / 2048 + 1) * 2048; continue; }
        std::string n((const char*)&dir[i + 33], dir[i + 32]);
        if (lower(n).rfind("setup.exe", 0) == 0) { setLba = rd32(&dir[i + 2]); setSize = rd32(&dir[i + 10]); }
        i += l;
    }
    if (!setLba) { err = "SETUP.EXE not found on the disc"; fclose(bin); return 1; }
    logf("import: SETUP.EXE %u bytes", setSize);
    std::vector<u8> ex(((setSize + 2047) / 2048) * 2048);
    for (u32 i = 0; i < ex.size() / 2048; i++) sector(setLba + i, &ex[i * 2048]);
    ex.resize(setSize);
    // ---- installer overlay
    u32 pe = rd32(&ex[0x3c]); u16 ns = rd16(&ex[pe + 6]), oh = rd16(&ex[pe + 20]);
    size_t end = 0;
    for (int i = 0; i < ns; i++) { const u8* sh = &ex[pe + 24 + oh + 40 * i]; end = std::max<size_t>(end, (size_t)rd32(sh + 20) + rd32(sh + 16)); }
    size_t p = end, tableAt = 0, dataBase = 0;
    while (p + 8 <= ex.size()) {
        u32 type = rd32(&ex[p]), size = rd32(&ex[p + 4]);
        if (type == 0x1123a) tableAt = p;
        if (type == 0x7f7f) { dataBase = p + 8; break; }
        p += 8 + size;
    }
    if (!tableAt || !dataBase) { err = "unrecognised installer layout"; fclose(bin); return 1; }
    std::vector<u8> table; u32 tsz = rd32(&ex[tableAt + 4]);
    if (!inflateVariant(&ex[tableAt + 12], tsz - 4, table, true, nullptr)) { err = "file table decompression failed"; fclose(bin); return 1; }
    int count = 0;
    std::vector<u32> seen;
    for (size_t q = 0; q + 60 < table.size(); q++) {
        if ((q & 1023) == 0) progress(0.05f + 0.45f * q / table.size());
        if (rd32(&table[q + 16]) != 8 || rd32(&table[q + 20]) != 1) continue;
        const char* nm = (const char*)&table[q + 52]; size_t nl = strnlen(nm, table.size() - q - 52);
        if (nl < 3 || nl > 80) continue;
        bool ok = true; for (size_t c = 0; c < nl; c++) if ((u8)nm[c] < 32 || (u8)nm[c] > 126) ok = false;
        std::string name(nm, nl); if (!ok || name.find('.') == std::string::npos) continue;
        u32 off = rd32(&table[q]), csz = rd32(&table[q + 4]), usz = rd32(&table[q + 8]);
        if (std::find(seen.begin(), seen.end(), off) != seen.end() || dataBase + off + 4 + csz > ex.size() + 8) continue;
        if (lower(name) == "uninstal.exe") continue;
        seen.push_back(off);
        std::vector<u8> out; out.reserve(usz);
        if (!inflateVariant(&ex[dataBase + off + 4], std::min<size_t>(csz, ex.size() - dataBase - off - 4), out, true, nullptr) || out.size() != usz) {
            logf("import: failed %s", name.c_str()); continue;
        }
        for (auto& c : name) if (c == '\\') c = '/';
        writeFile(joinPath(outDir, name), out.data(), out.size());
        logf("import: %s (%u bytes)", name.c_str(), usz);
        count++;
    }
    // ---- CD audio
    long totalSectors = binSize / S;
    for (size_t i = 0; i < tracks.size(); i++) {
        if (!tracks[i].audio) continue;
        long st = tracks[i].startSector, en = i + 1 < tracks.size() ? tracks[i + 1].startSector : totalSectors;
        if (en <= st) continue;
        size_t bytes = (size_t)(en - st) * S;
        char nm[64]; snprintf(nm, sizeof nm, "music/track%02d.wav", tracks[i].num);
        std::string path = joinPath(outDir, nm); mkdirs(joinPath(outDir, "music"));
        FILE* f = fopen(path.c_str(), "wb"); if (!f) continue;
        u8 h[44] = {'R', 'I', 'F', 'F'}; u32 v = (u32)(36 + bytes); memcpy(h + 4, &v, 4); memcpy(h + 8, "WAVEfmt ", 8);
        v = 16; memcpy(h + 16, &v, 4); u16 s16 = 1; memcpy(h + 20, &s16, 2); s16 = 2; memcpy(h + 22, &s16, 2);
        v = 44100; memcpy(h + 24, &v, 4); v = 44100 * 4; memcpy(h + 28, &v, 4); s16 = 4; memcpy(h + 32, &s16, 2); s16 = 16; memcpy(h + 34, &s16, 2);
        memcpy(h + 36, "data", 4); v = (u32)bytes; memcpy(h + 40, &v, 4); fwrite(h, 1, 44, f);
        std::vector<u8> buf((size_t)S * 256);
        fseek(bin, st * S, SEEK_SET);
        for (long s = st; s < en; s += 256) {
            if (((s - st) & 4095) == 0) progress(0.5f + 0.5f * s / std::max<long>(1, totalSectors));
            long nsec = std::min<long>(256, en - s);
            size_t got = fread(buf.data(), 1, (size_t)nsec * S, bin); fwrite(buf.data(), 1, got, f);
        }
        fclose(f); logf("import: %s (%.1f min)", nm, (en - st) / 75.0 / 60.0);
    }
    fclose(bin);
    // intro video (pre-converted from pw.avi; Indeo 5 cannot be decoded here)
    std::string pv = (sl == std::string::npos ? "" : cuePath.substr(0, sl + 1)) + "intro.pwv";
    std::vector<u8> iv; if (readFile(pv, iv)) writeFile(joinPath(outDir, "intro.pwv"), iv.data(), iv.size());
    progress(1);
    logf("import: %d files written to %s", count, outDir.c_str());
    if (count < 50) { err = "only " + std::to_string(count) + " files could be extracted"; return 1; }
    return 0;
}
