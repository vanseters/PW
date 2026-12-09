#include "audio.h"
#include "vfs.h"
#include "entdefs.h"
#include <SDL.h>
#include <mutex>

namespace audio {
struct Sample { std::vector<i16> pcm; int rate = 22050; int channels = 1; std::string name; };
struct Voice { Sample* s = nullptr; double pos = 0; float vol = 1, pitch = 1, pan = 0; bool loop = false; bool active = false; int channel = 0; bool paused = false; unsigned gen = 0; };
static const int NV = 48, MUSIC_RATE = 44100;
static const int MAX_LOOPS = NV - 16;            // always leave room for one-shot sounds (explosions, hits)
static unsigned g_gen = 0;
static SDL_AudioDeviceID g_dev = 0;
static int g_rate = 44100;
static Voice g_voices[NV];
static float g_chanVol[3] = {1, 1, 1};
static std::unordered_map<std::string, std::unique_ptr<Sample>> g_cache;
static Vec3 g_lpos, g_lright(1, 0, 0);
// music
static FILE* g_music = nullptr; static long g_musicData = 0, g_musicLen = 0, g_musicPos = 0; static bool g_musicLoop = true; static int g_track = 0;
static std::vector<i16> g_musicBuf; static size_t g_musicBufPos = 0;
// video stream
static std::vector<i16> g_stream; static int g_streamRate = 22050; static double g_streamPos = 0; static bool g_streamOn = false;
static bool g_paused = false;

static void lock() { if (g_dev) SDL_LockAudioDevice(g_dev); }
static void unlock() { if (g_dev) SDL_UnlockAudioDevice(g_dev); }

static bool parseWav(const std::vector<u8>& d, Sample& s) {
    if (d.size() < 44 || memcmp(d.data(), "RIFF", 4) || memcmp(&d[8], "WAVE", 4)) return false;
    size_t p = 12; int fmt = 1, ch = 1, bits = 16; u32 rate = 22050;
    while (p + 8 <= d.size()) {
        u32 sz; memcpy(&sz, &d[p + 4], 4);
        if (!memcmp(&d[p], "fmt ", 4)) { fmt = d[p + 8] | (d[p + 9] << 8); ch = d[p + 10] | (d[p + 11] << 8); memcpy(&rate, &d[p + 12], 4); bits = d[p + 22] | (d[p + 23] << 8); }
        else if (!memcmp(&d[p], "data", 4)) {
            if (fmt != 1) return false;
            size_t n = std::min<size_t>(sz, d.size() - p - 8);
            const u8* q = &d[p + 8];
            if (bits == 8) { s.pcm.resize(n); for (size_t i = 0; i < n; i++) s.pcm[i] = (i16)((q[i] - 128) * 256); }
            else { s.pcm.resize(n / 2); memcpy(s.pcm.data(), q, (n / 2) * 2); }
            s.rate = (int)rate; s.channels = ch; return true;
        }
        p += 8 + sz + (sz & 1);
    }
    return false;
}

static void fillMusic(size_t need) {
    while (g_musicBuf.size() - g_musicBufPos < need && g_music) {
        if (g_musicPos >= g_musicLen) {
            if (!g_musicLoop) { fclose(g_music); g_music = nullptr; break; }
            g_musicPos = 0; fseek(g_music, g_musicData, SEEK_SET);
        }
        i16 tmp[8192]; long want = std::min<long>(sizeof tmp, g_musicLen - g_musicPos);
        size_t got = fread(tmp, 1, want, g_music); if (!got) { g_musicPos = g_musicLen; continue; }
        g_musicPos += (long)got;
        if (g_musicBufPos > 0) { g_musicBuf.erase(g_musicBuf.begin(), g_musicBuf.begin() + g_musicBufPos); g_musicBufPos = 0; }
        g_musicBuf.insert(g_musicBuf.end(), tmp, tmp + got / 2);
    }
}

static void callback(void*, Uint8* stream, int len) {
    int frames = len / 4; i16* out = (i16*)stream;
    static std::vector<float> mix; mix.assign((size_t)frames * 2, 0.f);
    if (!g_paused) {
        for (auto& v : g_voices) {
            if (!v.active || !v.s || v.paused) continue;
            const Sample& s = *v.s; size_t n = s.pcm.size() / s.channels; if (!n) { v.active = false; continue; }
            double step = (double)s.rate * v.pitch / g_rate;
            float vol = v.vol * g_chanVol[v.channel];
            float lv = vol * std::min(1.f, 1.f - v.pan), rv = vol * std::min(1.f, 1.f + v.pan);
            for (int i = 0; i < frames; i++) {
                size_t ip = (size_t)v.pos;
                if (ip >= n) { if (v.loop) { v.pos -= (double)n; ip = (size_t)v.pos; } else { v.active = false; break; } }
                float a = s.pcm[ip * s.channels] / 32768.f, b = s.pcm[std::min(ip + 1, n - 1) * s.channels] / 32768.f;
                float f = (float)(v.pos - ip), smp = a + (b - a) * f;
                float smpR = smp;
                if (s.channels == 2) { float a2 = s.pcm[ip * 2 + 1] / 32768.f, b2 = s.pcm[std::min(ip + 1, n - 1) * 2 + 1] / 32768.f; smpR = a2 + (b2 - a2) * f; }
                mix[i * 2] += smp * lv; mix[i * 2 + 1] += smpR * rv;
                v.pos += step;
            }
        }
        if (g_music && g_chanVol[2] > 0) {
            // music files are 44.1 kHz stereo (CD-DA)
            double step = (double)MUSIC_RATE / g_rate;
            size_t needFrames = (size_t)(frames * step) + 4;
            fillMusic(needFrames * 2);
            static double frac = 0; double pos = frac;
            for (int i = 0; i < frames; i++) {
                size_t ip = (size_t)pos; if ((ip + 1) * 2 + 1 >= g_musicBuf.size() - g_musicBufPos) break;
                const i16* m = &g_musicBuf[g_musicBufPos + ip * 2];
                mix[i * 2] += m[0] / 32768.f * g_chanVol[2] * 0.8f; mix[i * 2 + 1] += m[1] / 32768.f * g_chanVol[2] * 0.8f;
                pos += step;
            }
            size_t used = (size_t)pos; frac = pos - used; g_musicBufPos += used * 2;
        }
        if (g_streamOn) {
            double step = (double)g_streamRate / g_rate;
            for (int i = 0; i < frames; i++) {
                size_t ip = (size_t)g_streamPos; if (ip >= g_stream.size()) break;
                float s = g_stream[ip] / 32768.f * g_chanVol[0];
                mix[i * 2] += s; mix[i * 2 + 1] += s; g_streamPos += step;
            }
        }
    }
    for (int i = 0; i < frames * 2; i++) {
        float x = mix[i] * 0.75f;                                   // master headroom
        float ax = fabsf(x); if (ax > 0.7f) x = (x > 0 ? 1.f : -1.f) * (0.7f + 0.3f * tanhf((ax - 0.7f) / 0.3f)); // soft limiter
        out[i] = (i16)(clampf(x, -1.f, 1.f) * 32767.f);
    }
}

bool init() {
    SDL_AudioSpec want; memset(&want, 0, sizeof want);
    want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = callback;
    SDL_AudioSpec have;
    g_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!g_dev) { logf("audio: %s", SDL_GetError()); return false; }
    g_rate = have.freq;
    SDL_PauseAudioDevice(g_dev, 0);
    return true;
}
void shutdown() { if (g_dev) SDL_CloseAudioDevice(g_dev); g_dev = 0; if (g_music) fclose(g_music); g_music = nullptr; }

Sample* load(const std::string& path) {
    std::string k = lower(path);
    auto it = g_cache.find(k); if (it != g_cache.end()) return it->second.get();
    std::vector<u8> d; auto s = std::make_unique<Sample>(); s->name = k;
    if (!vfs::read(path, d) || !parseWav(d, *s)) { logf("Couldn't load the sound: %s", path.c_str()); g_cache[k] = nullptr; return nullptr; }
    Sample* r = s.get(); g_cache[k] = std::move(s); return r;
}

// handle = generation * 64 + slot
static int slotOf(int h) {
    if (h < 0) return -1;
    int slot = h % 64; unsigned gen = (unsigned)(h / 64);
    if (slot >= NV || g_voices[slot].gen != gen || !g_voices[slot].active) return -1;
    return slot;
}
int play(Sample* s, float vol, float pitch, float pan, bool loop, int channel) {
    if (!s || !g_dev) return -1;
    lock();
    if (loop) {
        int loops = 0; for (auto& v : g_voices) if (v.active && v.loop) loops++;
        if (loops >= MAX_LOOPS) { unlock(); return -1; }
    }
    int best = -1;
    for (int i = 0; i < NV; i++) if (!g_voices[i].active) { best = i; break; }
    if (best < 0) { float mv = 1e9f; for (int i = 0; i < NV; i++) if (!g_voices[i].loop && g_voices[i].vol < mv) { mv = g_voices[i].vol; best = i; } }
    int h = -1;
    if (best >= 0) {
        Voice& v = g_voices[best]; v.s = s; v.pos = 0; v.vol = vol; v.pitch = pitch; v.pan = pan; v.loop = loop; v.active = true; v.channel = channel; v.paused = false;
        g_gen = g_gen % 0xFFFFFFu + 1; v.gen = g_gen; h = (int)(g_gen * 64 + best);
    }
    unlock(); return h;
}
void setVoice(int h, float vol, float pitch, float pan) { lock(); int i = slotOf(h); if (i >= 0) { g_voices[i].vol = vol; g_voices[i].pitch = pitch; g_voices[i].pan = pan; } unlock(); }
void stop(int h) { lock(); int i = slotOf(h); if (i >= 0) g_voices[i].active = false; unlock(); }
bool playing(int h) { lock(); bool r = slotOf(h) >= 0; unlock(); return r; }
void stopAll() { lock(); for (auto& v : g_voices) v.active = false; unlock(); }
void setVolume(int c, float v) { if (c >= 0 && c < 3) g_chanVol[c] = clampf(v, 0, 1); }
float volume(int c) { return c >= 0 && c < 3 ? g_chanVol[c] : 0; }
void setListener(const Vec3& p, const Vec3& r) { g_lpos = p; g_lright = r; }
void pauseAll(bool p) { lock(); g_paused = p; unlock(); }

static void spatial(const SoundDef* d, const Vec3* pos, float& vol, float& pan) {
    vol = d->vol; pan = 0;
    if (!pos) return;
    Vec3 dv = *pos - g_lpos; float dist = length(dv);
    // sndlist distance = audible range in world units (falls off linearly with distance)
    float range = std::max(1.f, d->dist * 4.f);
    vol *= clampf(1.f - dist / range, 0.f, 1.f);
    if (dist > 1) pan = clampf(dot(dv / dist, g_lright), -1, 1) * 0.6f;
}
int playNamed(const std::string& name, const Vec3* pos, float pitch) {
    const SoundDef* d = defs::sound(name); if (!d) return -1;
    float vol, pan; spatial(d, pos, vol, pan);
    if (vol <= 0.01f && !d->loop) return -1;
    Sample* s = load(d->file); if (!s) return -1;
    return play(s, vol, pitch * (float)d->freq / (float)std::max(1, s->rate), pan, d->loop != 0, 0);
}
void updateNamed(int voice, const std::string& name, const Vec3& pos, float pitch) {
    const SoundDef* d = defs::sound(name); if (!d || voice < 0) return;
    float vol, pan; spatial(d, &pos, vol, pan);
    lock(); int i = slotOf(voice); Sample* s = i >= 0 ? g_voices[i].s : nullptr; unlock();
    if (i < 0) return;
    setVoice(voice, vol, pitch * (float)d->freq / (float)std::max(1, s ? s->rate : 22050), pan);
}
void gunShot(GunSound& g, const std::string& name, const Vec3* pos, int tick, int gap, bool overlap) {
    const SoundDef* d = defs::sound(name); if (!d) return;
    g.lastShot = tick; g.gap = gap;
    if (d->loop) {
        if (g.name == name && playing(g.voice)) { if (pos) updateNamed(g.voice, name, *pos, 1.f); return; }
        stop(g.voice); g.voice = playNamed(name, pos); g.name = name;
    } else {
        if (g.name != name || overlap || !playing(g.voice)) {
            if (g.name != name) stop(g.voice);
            g.voice = playNamed(name, pos); g.name = name;
        }
    }
}
void gunUpdate(GunSound& g, const Vec3* pos, int tick) {
    if (g.voice < 0) return;
    const SoundDef* d = defs::sound(g.name);
    if (!d || !d->loop) return;                                   // one-shots end by themselves
    if (tick - g.lastShot > g.gap || !playing(g.voice)) { gunStop(g); return; }
    if (pos) updateNamed(g.voice, g.name, *pos, 1.f);
}
void gunStop(GunSound& g) {
    const SoundDef* d = defs::sound(g.name);
    if (d && d->loop) stop(g.voice);                              // let one-shots finish naturally
    g.voice = -1; g.lastShot = -1000000;
}

int speech(const std::string& file) {
    std::string f = file; if (f.find('.') == std::string::npos) f += ".wav";
    Sample* s = load("a_pp\\english\\" + f); if (!s) return -1;
    return play(s, 1.f, 1.f, 0, false, 1);
}

void playTrack(int track, bool loop) {
    if (track == g_track && g_music) return;
    stopMusic();
    char name[64]; snprintf(name, sizeof name, "music\\track%02d.wav", track);
    std::string p = vfs::resolveLoose(name);
    if (p.empty()) { logf("music: %s missing (CD audio not imported)", name); return; }
    FILE* f = fopen(p.c_str(), "rb"); if (!f) return;
    u8 hdr[12]; if (fread(hdr, 1, 12, f) != 12) { fclose(f); return; }
    long data = 0, len = 0;
    for (;;) { u8 ch[8]; if (fread(ch, 1, 8, f) != 8) break; u32 sz; memcpy(&sz, ch + 4, 4);
        if (!memcmp(ch, "data", 4)) { data = ftell(f); len = sz; break; }
        fseek(f, sz + (sz & 1), SEEK_CUR); }
    if (!data) { fclose(f); return; }
    lock(); g_music = f; g_musicData = data; g_musicLen = len; g_musicPos = 0; g_musicLoop = loop; g_track = track; g_musicBuf.clear(); g_musicBufPos = 0; unlock();
}
void stopMusic() { lock(); if (g_music) fclose(g_music); g_music = nullptr; g_track = 0; g_musicBuf.clear(); g_musicBufPos = 0; unlock(); }
int currentTrack() { return g_music ? g_track : 0; }

void streamPCM(const i16* data, size_t n, int rate) { lock(); g_stream.assign(data, data + n); g_streamRate = rate; g_streamPos = 0; g_streamOn = true; unlock(); }
void stopStream() { lock(); g_streamOn = false; g_stream.clear(); unlock(); }
double streamTime() { return g_streamOn ? g_streamPos / g_streamRate : 0; }
}
