#pragma once
#include "common.h"

namespace audio {
bool init();
void shutdown();
struct Sample;
Sample* load(const std::string& vfsPath);                 // WAV from VFS (cached)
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
int speech(const std::string& file);                     // a_pp\english\NN_M.wav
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
