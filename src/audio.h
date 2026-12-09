#pragma once
#include "common.h"

namespace audio {
bool init();
void shutdown();
struct Sample;
Sample* load(const std::string& vfsPath);                 // WAV from VFS (cached)
// Voices are referred to by handles (-1 = none). A handle goes stale once its sound ends or is replaced,
// so an old handle can never stop or retune a different sound that later reuses the same mixer slot.
int play(Sample* s, float vol = 1.f, float pitch = 1.f, float pan = 0.f, bool loop = false, int channel = 0);
void setVoice(int voice, float vol, float pitch, float pan);
void stop(int voice);
bool playing(int voice);
void stopAll();
// channel volumes: 0 = effects, 1 = speech, 2 = music
void setVolume(int channel, float v);
float volume(int channel);
void setListener(const Vec3& pos, const Vec3& right);
// named game sounds from lists\sndlist.txt with 3D attenuation
int playNamed(const std::string& name, const Vec3* pos = nullptr, float pitch = 1.f);
void updateNamed(int voice, const std::string& name, const Vec3& pos, float pitch);
int speech(const std::string& file);
// Weapon sound for something that fires repeatedly. Looping sounds (sndlist loop flag, e.g. mgun_1, jmgun_1)
// run continuously while the owner keeps firing and stop `gap` ticks after the last shot (or on gunStop);
// one-shot sounds play per shot (overlap = true) or only when the previous one has finished.
struct GunSound { int voice = -1; int lastShot = -1000000; int gap = 8; std::string name; };
void gunShot(GunSound& g, const std::string& name, const Vec3* pos, int tick, int gap, bool overlap);
void gunUpdate(GunSound& g, const Vec3* pos, int tick);   // call every tick; stops a loop after the gap
void gunStop(GunSound& g);                     // a_pp\english\NN_M.wav
// CD audio replacement: music\trackNN.wav in the game folder (extracted from the original disc)
void playTrack(int track, bool loop = true);
void stopMusic();
int currentTrack();
void pauseAll(bool p);
// raw PCM stream for video playback (mono s16)
void streamPCM(const i16* data, size_t n, int rate);
void stopStream();
double streamTime();
}
