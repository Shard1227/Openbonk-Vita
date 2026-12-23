#include "AudioSystem.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef __vita__
#include <psp2/audioout.h>
#endif

namespace ob {

static constexpr const char* kAudioRoot = "ux0:/data/openbonk/assets/audio";

struct WavClip {
    std::vector<int16_t> samples; // interleaved stereo 16-bit PCM
    bool loaded = false;
};

static bool loadWav16(const char* path, WavClip& out) {
    out = WavClip{};
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;

    char riff[4] = {};
    uint32_t fileSize = 0;
    char wave[4] = {};
    if (std::fread(riff, 1, 4, f) != 4 || std::memcmp(riff, "RIFF", 4) != 0 ||
        std::fread(&fileSize, 4, 1, f) != 1 ||
        std::fread(wave, 1, 4, f) != 4 || std::memcmp(wave, "WAVE", 4) != 0) {
        std::fclose(f);
        return false;
    }

    uint16_t channels = 0, bits = 0;
    bool fmtSeen = false;
    while (!std::feof(f)) {
        char chunkId[4] = {};
        uint32_t chunkSize = 0;
        if (std::fread(chunkId, 1, 4, f) != 4 || std::fread(&chunkSize, 4, 1, f) != 1) break;

        if (std::memcmp(chunkId, "fmt ", 4) == 0 && chunkSize >= 16) {
            uint16_t fmt = 0;
            uint32_t sampleRate = 0, byteRate = 0;
            uint16_t blockAlign = 0;
            if (std::fread(&fmt, 2, 1, f) != 1 ||
                std::fread(&channels, 2, 1, f) != 1 ||
                std::fread(&sampleRate, 4, 1, f) != 1 ||
                std::fread(&byteRate, 4, 1, f) != 1 ||
                std::fread(&blockAlign, 2, 1, f) != 1 ||
                std::fread(&bits, 2, 1, f) != 1) {
                std::fclose(f);
                return false;
            }
            if (chunkSize > 16) std::fseek(f, (chunkSize - 16) + (chunkSize & 1u), SEEK_CUR);
            if (fmt != 1 || bits != 16 || sampleRate != 44100 || (channels != 1 && channels != 2)) {
                std::fclose(f);
                return false;
            }
            fmtSeen = true;
        } else if (std::memcmp(chunkId, "data", 4) == 0 && fmtSeen) {
            // Cap single clip to 8 MB to protect Vita RAM
            size_t maxRaw = (channels == 1) ? (4u * 1024u * 1024u) : (8u * 1024u * 1024u);
            if (chunkSize > maxRaw) {
                std::fclose(f);
                return false;
            }
            std::vector<int16_t> raw(chunkSize / 2);
            size_t readCnt = std::fread(raw.data(), 2, raw.size(), f);
            raw.resize(readCnt);
            if (channels == 1) {
                out.samples.resize(raw.size() * 2);
                for (size_t i = 0; i < raw.size(); ++i) {
                    out.samples[i * 2] = raw[i];
                    out.samples[i * 2 + 1] = raw[i];
                }
            } else {
                out.samples.swap(raw);
            }
            out.loaded = !out.samples.empty();
            break;
        } else {
            std::fseek(f, chunkSize + (chunkSize & 1u), SEEK_CUR);
        }
    }
    std::fclose(f);
    return out.loaded;
}

static WavClip gSfx[10];
static WavClip gMusicStage;
static WavClip gMusicBoss;

#ifdef __vita__
static constexpr int kMixFrames = 2048;
static constexpr int kMixSamples = kMixFrames * 2; // 4096 int16_t stereo samples (~46.4 ms)
static constexpr int kMaxVoices = 4;

struct SfxVoice {
    int clipIdx = -1;
    size_t cursor = 0;
};

static int gMixPort = -1;
static size_t gBgmCursor = 0;
static bool gLastBossActive = false;
static SfxVoice gVoices[kMaxVoices];
static int16_t gMixBuf[kMixSamples];
#endif

bool AudioSystem::init() {
    static const char* kNames[10] = {
        "sfx_hit.wav", "sfx_kill.wav", "sfx_levelup.wav", "sfx_shrine.wav",
        "sfx_powerup.wav", "sfx_boss.wav", "sfx_player_hurt.wav", "sfx_nuke.wav",
        "sfx_chest_open.wav", "sfx_chest_tick.wav"
    };
    char path[160];
    for (int i = 0; i < 10; ++i) {
        std::snprintf(path, sizeof(path), "%s/%s", kAudioRoot, kNames[i]);
        loadWav16(path, gSfx[i]);
    }
    std::snprintf(path, sizeof(path), "%s/music_stage.wav", kAudioRoot);
    loadWav16(path, gMusicStage);
    std::snprintf(path, sizeof(path), "%s/music_boss.wav", kAudioRoot);
    loadWav16(path, gMusicBoss);

#ifdef __vita__
    gBgmCursor = 0;
    gLastBossActive = false;
    for (auto& v : gVoices) v = SfxVoice{};
    int vol[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
    gMixPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, kMixFrames, 44100, SCE_AUDIO_OUT_MODE_STEREO);
    if (gMixPort >= 0) sceAudioOutSetVolume(gMixPort, static_cast<SceAudioOutChannelFlag>(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
#endif
    return true;
}

void AudioSystem::shutdown() {
#ifdef __vita__
    if (gMixPort >= 0) { sceAudioOutReleasePort(gMixPort); gMixPort = -1; }
    gBgmCursor = 0;
    gLastBossActive = false;
    for (auto& v : gVoices) v = SfxVoice{};
#endif
    for (auto& c : gSfx) c = WavClip{};
    gMusicStage = WavClip{};
    gMusicBoss = WavClip{};
}

void AudioSystem::processEvents(uint32_t eventMask, bool bossActive) {
#ifdef __vita__
    if (gMixPort < 0) return;

    // 1. Trigger new SFX voices without dropping concurrent events or truncating clips
    for (int i = 9; i >= 0; --i) {
        if (!(eventMask & (1u << i))) continue;
        int playIdx = i;
        if (!gSfx[playIdx].loaded) {
            if (i == 8) playIdx = 3; // ChestOpen -> Shrine fallback
            if (i == 9) playIdx = 0; // ChestTick -> Hit fallback
        }
        if (!gSfx[playIdx].loaded || gSfx[playIdx].samples.empty()) continue;

        int slot = -1;
        for (int v = 0; v < kMaxVoices; ++v) {
            if (gVoices[v].clipIdx < 0) { slot = v; break; }
        }
        if (slot < 0) slot = 0; // steal oldest voice slot
        gVoices[slot].clipIdx = playIdx;
        gVoices[slot].cursor = 0;
    }

    // 2. Fill seamless looping BGM into staging buffer
    bool wantBoss = (bossActive && gMusicBoss.loaded);
    if (wantBoss != gLastBossActive) {
        gLastBossActive = wantBoss;
        gBgmCursor = 0;
    }
    const WavClip& bgm = wantBoss ? gMusicBoss : gMusicStage;
    if (bgm.loaded && !bgm.samples.empty()) {
        size_t total = bgm.samples.size();
        for (int s = 0; s < kMixSamples; ++s) {
            gMixBuf[s] = bgm.samples[gBgmCursor];
            gBgmCursor++;
            if (gBgmCursor >= total) gBgmCursor = 0;
        }
    } else {
        std::memset(gMixBuf, 0, sizeof(gMixBuf));
    }

    // 3. Mix up to 4 active SFX voices with saturation clamping
    for (int v = 0; v < kMaxVoices; ++v) {
        if (gVoices[v].clipIdx < 0) continue;
        const WavClip& clip = gSfx[gVoices[v].clipIdx];
        size_t cur = gVoices[v].cursor;
        size_t len = clip.samples.size();
        for (int s = 0; s < kMixSamples && cur < len; ++s, ++cur) {
            int mixed = static_cast<int>(gMixBuf[s]) + static_cast<int>(clip.samples[cur]);
            if (mixed > 32767) mixed = 32767;
            else if (mixed < -32768) mixed = -32768;
            gMixBuf[s] = static_cast<int16_t>(mixed);
        }
        if (cur >= len) gVoices[v].clipIdx = -1;
        else gVoices[v].cursor = cur;
    }

    // Single blocking output call paces the audio thread cleanly with zero stutter
    sceAudioOutOutput(gMixPort, gMixBuf);
#else
    (void)eventMask;
    (void)bossActive;
#endif
}

} // namespace ob
