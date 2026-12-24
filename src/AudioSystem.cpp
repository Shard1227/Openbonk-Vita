#include "AudioSystem.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef __vita__
#include <psp2/audioout.h>
#endif

namespace ob {

static constexpr const char* kAudioRoot = "ux0:/data/openbonk/assets/audio";
static constexpr uint32_t kTargetRate = 44100u;
static constexpr int kMaxWeaponSfx = 32;

// SFX remain resident in RAM (~26 MB worst-case cap).
// BGM music tracks are streamed directly from ux0: disk with ZERO length cap!
static constexpr size_t kMaxSfxBytes       =  1u * 1024u * 1024u;
static constexpr size_t kMaxWeaponSfxBytes = 512u * 1024u;

struct WavClip {
    std::vector<int16_t> samples; // interleaved stereo 16-bit PCM @ 44100 Hz
    bool loaded = false;
};

struct WavStream {
    char path[192] = {};
    uint32_t dataOffset = 0;
    uint32_t dataSize   = 0;
    uint16_t fmtTag     = 0; // 1 = PCM, 3 = IEEE float32
    uint16_t channels   = 0;
    uint32_t sampleRate = 0;
    uint16_t bits       = 0;
    uint16_t frameBytes = 0;
    bool valid          = false;
};

static void slugifyAudio(const char* src, char* dst, size_t dstLen) {
    size_t n = 0;
    bool prevUnder = false;
    for (size_t i = 0; src && src[i] && n + 1 < dstLen; ++i) {
        char c = src[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            dst[n++] = c;
            prevUnder = false;
        } else if ((c == ' ' || c == '-' || c == '_') && n > 0 && !prevUnder) {
            dst[n++] = '_';
            prevUnder = true;
        }
    }
    if (n > 0 && dst[n - 1] == '_') --n;
    dst[n] = '\0';
}

static inline int16_t clampS16(float v) {
    if (!std::isfinite(v)) return 0;
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return static_cast<int16_t>(v);
}

static inline int16_t readSampleAsS16(const uint8_t* ptr, uint16_t fmtTag, uint16_t bits) {
    if (fmtTag == 3 && bits == 32) {
        float f = 0.0f;
        std::memcpy(&f, ptr, 4);
        return clampS16(f * 32767.0f);
    }
    if (bits == 8) return static_cast<int16_t>((static_cast<int>(ptr[0]) - 128) * 256);
    if (bits == 16) {
        int16_t s = 0;
        std::memcpy(&s, ptr, 2);
        return s;
    }
    if (bits == 24) {
        uint32_t u = (static_cast<uint32_t>(ptr[0]) << 8) |
                     (static_cast<uint32_t>(ptr[1]) << 16) |
                     (static_cast<uint32_t>(ptr[2]) << 24);
        int32_t v = static_cast<int32_t>(u);
        return static_cast<int16_t>(v >> 16);
    }
    if (bits == 32) {
        int32_t v = 0;
        std::memcpy(&v, ptr, 4);
        return static_cast<int16_t>(v >> 16);
    }
    return 0;
}

static bool parseWavHeader(FILE* f, const char* path, WavStream& out, FILE* logFile) {
    out = WavStream{};
    std::snprintf(out.path, sizeof(out.path), "%s", path);

    if (std::fseek(f, 0, SEEK_END) != 0) return false;
    long fileLenLong = std::ftell(f);
    if (fileLenLong < 44) {
        if (logFile) std::fprintf(logFile, "[AUDIO SKIP] %s (file too small)\n", path);
        return false;
    }
    uint32_t fileLen = static_cast<uint32_t>(fileLenLong);
    std::fseek(f, 0, SEEK_SET);

    char riff[4] = {};
    uint32_t riffSize = 0;
    char wave[4] = {};
    if (std::fread(riff, 1, 4, f) != 4 || std::memcmp(riff, "RIFF", 4) != 0 ||
        std::fread(&riffSize, 4, 1, f) != 1 ||
        std::fread(wave, 1, 4, f) != 4 || std::memcmp(wave, "WAVE", 4) != 0) {
        if (logFile) std::fprintf(logFile, "[AUDIO SKIP] %s (not RIFF/WAVE)\n", path);
        return false;
    }

    uint16_t fmtTag = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bits = 0;
    bool fmtSeen = false;
    bool dataSeen = false;
    uint32_t dataOffset = 0;
    uint32_t dataChunkSize = 0;

    while (!std::feof(f)) {
        char chunkId[4] = {};
        uint32_t chunkSize = 0;
        if (std::fread(chunkId, 1, 4, f) != 4 || std::fread(&chunkSize, 4, 1, f) != 1) break;
        if (chunkSize > 0x7FFFFFFEu) break;

        if (std::memcmp(chunkId, "fmt ", 4) == 0 && chunkSize >= 16) {
            uint32_t byteRate = 0;
            uint16_t blockAlign = 0;
            if (std::fread(&fmtTag, 2, 1, f) != 1 ||
                std::fread(&channels, 2, 1, f) != 1 ||
                std::fread(&sampleRate, 4, 1, f) != 1 ||
                std::fread(&byteRate, 4, 1, f) != 1 ||
                std::fread(&blockAlign, 2, 1, f) != 1 ||
                std::fread(&bits, 2, 1, f) != 1) {
                return false;
            }
            uint32_t remaining = chunkSize - 16;
            if (fmtTag == 0xFFFE && remaining >= 24) {
                uint16_t cbSize = 0, validBits = 0;
                uint32_t chMask = 0;
                uint8_t subFmt[16] = {};
                if (std::fread(&cbSize, 2, 1, f) == 1 &&
                    std::fread(&validBits, 2, 1, f) == 1 &&
                    std::fread(&chMask, 4, 1, f) == 1 &&
                    std::fread(subFmt, 1, 16, f) == 1) {
                    uint16_t subTag = 0;
                    std::memcpy(&subTag, subFmt, 2);
                    fmtTag = subTag;
                    remaining -= 24;
                } else {
                    return false;
                }
            }
            std::fseek(f, static_cast<long>(remaining + (chunkSize & 1u)), SEEK_CUR);
            fmtSeen = true;
            if (dataSeen) break;
        } else if (std::memcmp(chunkId, "data", 4) == 0) {
            long pos = std::ftell(f);
            if (pos < 0) break;
            dataOffset = static_cast<uint32_t>(pos);
            dataChunkSize = chunkSize;
            dataSeen = true;
            if (fmtSeen || chunkSize == 0) break;
            std::fseek(f, static_cast<long>(chunkSize + (chunkSize & 1u)), SEEK_CUR);
        } else {
            std::fseek(f, static_cast<long>(chunkSize + (chunkSize & 1u)), SEEK_CUR);
        }
    }

    if (!fmtSeen || !dataSeen) {
        if (logFile) std::fprintf(logFile, "[AUDIO SKIP] %s (missing fmt/data chunk)\n", path);
        return false;
    }

    bool validFmt = ((fmtTag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) ||
                     (fmtTag == 3 && bits == 32));
    if (!validFmt || channels == 0 || channels > 8u || sampleRate < 4000u || sampleRate > 192000u) {
        if (logFile) std::fprintf(logFile, "[AUDIO SKIP] %s (unsupported fmt=%u ch=%u rate=%u bits=%u)\n",
                                  path, fmtTag, channels, sampleRate, bits);
        return false;
    }

    uint16_t frameBytes = static_cast<uint16_t>(channels * (bits / 8u));
    if (frameBytes == 0 || dataOffset >= fileLen) return false;
    uint32_t availBytes = fileLen - dataOffset;
    uint32_t usableBytes = (dataChunkSize == 0 || dataChunkSize > availBytes) ? availBytes : dataChunkSize;
    usableBytes = (usableBytes / frameBytes) * frameBytes;
    if (usableBytes == 0) return false;

    out.dataOffset = dataOffset;
    out.dataSize   = usableBytes;
    out.fmtTag     = fmtTag;
    out.channels   = channels;
    out.sampleRate = sampleRate;
    out.bits       = bits;
    out.frameBytes = frameBytes;
    out.valid      = true;
    return true;
}

static bool openWavStream(const char* path, WavStream& out, FILE* logFile) {
    out = WavStream{};
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        if (logFile) std::fprintf(logFile, "[AUDIO MISS] %s\n", path);
        return false;
    }
    bool ok = parseWavHeader(f, path, out, logFile);
    std::fclose(f);
    if (ok && logFile) {
        double secs = static_cast<double>(out.dataSize) /
                      (static_cast<double>(out.frameBytes) * static_cast<double>(out.sampleRate));
        std::fprintf(logFile, "[AUDIO STRM] %s (%.1fs, %uHz %uch %ub, %.2f MB disk)\n",
                     path, secs, out.sampleRate, out.channels, out.bits,
                     static_cast<double>(out.dataSize) / (1024.0 * 1024.0));
    }
    return ok;
}

static bool loadWavUniversal(const char* path, WavClip& out, size_t maxOutBytes, FILE* logFile) {
    out = WavClip{};
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        if (logFile) std::fprintf(logFile, "[AUDIO MISS] %s\n", path);
        return false;
    }

    WavStream hdr;
    if (!parseWavHeader(f, path, hdr, logFile)) {
        std::fclose(f);
        return false;
    }

    size_t maxSrcFrames = static_cast<size_t>(
        std::ceil(static_cast<double>(maxOutBytes / 4u) *
                  (static_cast<double>(hdr.sampleRate) / static_cast<double>(kTargetRate)))) + 4u;
    size_t inFramesTotal = hdr.dataSize / hdr.frameBytes;
    size_t framesToRead = std::min(inFramesTotal, maxSrcFrames);
    if (framesToRead == 0) { std::fclose(f); return false; }

    size_t readBytes = framesToRead * hdr.frameBytes;
    std::vector<uint8_t> raw(readBytes);
    std::fseek(f, static_cast<long>(hdr.dataOffset), SEEK_SET);
    size_t got = std::fread(raw.data(), 1, readBytes, f);
    std::fclose(f);

    size_t inFrames = got / hdr.frameBytes;
    if (inFrames == 0) return false;

    std::vector<int16_t> stereo(inFrames * 2u);
    uint16_t bps = hdr.bits / 8u;
    for (size_t i = 0; i < inFrames; ++i) {
        const uint8_t* frame = raw.data() + i * hdr.frameBytes;
        int16_t l = readSampleAsS16(frame, hdr.fmtTag, hdr.bits);
        int16_t r = (hdr.channels >= 2) ? readSampleAsS16(frame + bps, hdr.fmtTag, hdr.bits) : l;
        stereo[i * 2u]      = l;
        stereo[i * 2u + 1u] = r;
    }
    {
        std::vector<uint8_t>().swap(raw);
    }

    if (hdr.sampleRate == kTargetRate) {
        size_t maxSamples = (maxOutBytes / 4u) * 2u;
        if (stereo.size() > maxSamples) stereo.resize(maxSamples);
        out.samples = std::move(stereo);
    } else {
        size_t maxOutFrames = maxOutBytes / 4u;
        size_t outFrames = static_cast<size_t>(
            std::llround(static_cast<double>(inFrames) * (static_cast<double>(kTargetRate) / static_cast<double>(hdr.sampleRate))));
        if (outFrames < 1) outFrames = 1;
        if (outFrames > maxOutFrames) outFrames = maxOutFrames;

        out.samples.resize(outFrames * 2u);
        double ratio = static_cast<double>(hdr.sampleRate) / static_cast<double>(kTargetRate);
        for (size_t i = 0; i < outFrames; ++i) {
            double pos = static_cast<double>(i) * ratio;
            size_t i0 = std::min(inFrames - 1, static_cast<size_t>(pos));
            size_t i1 = std::min(inFrames - 1, i0 + 1);
            float frac = static_cast<float>(pos - static_cast<double>(i0));
            float l0 = static_cast<float>(stereo[i0 * 2u]);
            float r0 = static_cast<float>(stereo[i0 * 2u + 1u]);
            float l1 = static_cast<float>(stereo[i1 * 2u]);
            float r1 = static_cast<float>(stereo[i1 * 2u + 1u]);
            out.samples[i * 2u]      = clampS16(l0 + (l1 - l0) * frac);
            out.samples[i * 2u + 1u] = clampS16(r0 + (r1 - r0) * frac);
        }
    }

    out.loaded = !out.samples.empty();
    if (out.loaded && logFile) {
        std::fprintf(logFile, "[AUDIO OK  ] %s (%uHz %uch %ub -> %lu KB)\n",
                     path, hdr.sampleRate, hdr.channels, hdr.bits,
                     static_cast<unsigned long>((out.samples.size() * 2u) / 1024u));
    }
    return out.loaded;
}

static WavClip gSfx[10];
static WavClip gWeaponSfx[kMaxWeaponSfx];
static WavStream gMusicStage;
static WavStream gMusicBoss;
static WavStream gMusicChest;
static WavStream gMusicMenu;
static WavStream gMusicVictory;

#ifdef __vita__
static constexpr int kMixFrames = 1024; // ~23.2 ms latency (< 1 frame @ 30 FPS)
static constexpr int kMixSamples = kMixFrames * 2;
static constexpr int kMaxVoices = 12;
static constexpr size_t kStreamChunkFrames = 8192u; // ~185.8 ms stereo runway (32 KiB)
static constexpr size_t kStreamChunkBytes  = kStreamChunkFrames * 4u;

struct SfxVoice {
    const WavClip* clip = nullptr;
    size_t cursor = 0;
    bool priority = false;
};

static int gMixPort = -1;
static int16_t gMixBuf[kMixSamples];
static int32_t gAccumBuf[kMixSamples];
static SfxVoice gVoices[kMaxVoices];
static int gNextStealSlot = 0;
static uint32_t gMixTick = 10;
static uint32_t gLastEventTick[10] = {};
static uint32_t gLastWeaponTick[kMaxWeaponSfx] = {};

// Single active disk-streaming BGM handle owned exclusively by ob_audio_worker.
static MusicContext gLastMusicCtx = static_cast<MusicContext>(0xFF);
static WavStream* gActiveTrack = nullptr;
static FILE* gBgmFile = nullptr;
static uint32_t gBgmBytePos = 0;
static uint32_t gSavedStageBytePos = 0;
static uint8_t gStreamRaw[kStreamChunkBytes];
static int16_t gStreamPcm[kStreamChunkFrames * 2u];
static size_t gStreamFramesAvail = 0;
static size_t gStreamFramesRead  = 0;
static size_t gStreamRawFrames   = 0;
static int gFadeInFramesLeft = 0;
static double gResamplePhase = 0.0;
static int16_t gPrevSrcL = 0;
static int16_t gPrevSrcR = 0;

static void closeActiveBgm() {
    if (gBgmFile) {
        if (gLastMusicCtx == MusicContext::Stage && gActiveTrack && gActiveTrack->frameBytes > 0) {
            size_t unreadOut = (gStreamFramesAvail > gStreamFramesRead) ? (gStreamFramesAvail - gStreamFramesRead) : 0u;
            size_t unreadSrc = (gActiveTrack->sampleRate != kTargetRate)
                             ? static_cast<size_t>(static_cast<double>(unreadOut) * (static_cast<double>(gActiveTrack->sampleRate) / static_cast<double>(kTargetRate)))
                             : unreadOut;
            uint32_t unreadBytes = static_cast<uint32_t>(unreadSrc * gActiveTrack->frameBytes);
            uint32_t accuratePos = (gBgmBytePos > unreadBytes) ? (gBgmBytePos - unreadBytes) : 0u;
            gSavedStageBytePos = (accuratePos / gActiveTrack->frameBytes) * gActiveTrack->frameBytes;
        }
        std::fclose(gBgmFile);
        gBgmFile = nullptr;
    }
    gActiveTrack = nullptr;
    gBgmBytePos = 0;
    gStreamFramesAvail = 0;
    gStreamFramesRead = 0;
    gStreamRawFrames = 0;
}

static void openActiveBgm(WavStream* track, MusicContext ctx) {
    closeActiveBgm();
    if (!track || !track->valid) return;
    FILE* f = std::fopen(track->path, "rb");
    if (!f) {
        return;
    }
    std::setvbuf(f, nullptr, _IONBF, 0);
    uint32_t resumePos = 0;
    if (ctx == MusicContext::Stage && gSavedStageBytePos < track->dataSize) {
        resumePos = (gSavedStageBytePos / track->frameBytes) * track->frameBytes;
    }
    std::fseek(f, static_cast<long>(track->dataOffset + resumePos), SEEK_SET);
    gBgmFile = f;
    gActiveTrack = track;
    gBgmBytePos = resumePos;
    gStreamFramesAvail = 0;
    gStreamFramesRead = 0;
    gStreamRawFrames = 0;
    gFadeInFramesLeft = 128; // ~2.9 ms ramp prevents click on track switch
    gResamplePhase = 0.0;
    gPrevSrcL = 0;
    gPrevSrcR = 0;
}

static bool refillBgmChunk() {
    if (!gBgmFile || !gActiveTrack || !gActiveTrack->valid) return false;
    const WavStream& t = *gActiveTrack;
    gStreamFramesRead = 0;
    gStreamFramesAvail = 0;

    // Fast path: 44.1 kHz, 16-bit stereo PCM (exact builder output)
    if (t.fmtTag == 1 && t.bits == 16 && t.channels == 2 && t.sampleRate == kTargetRate) {
        size_t filled = 0;
        int retries = 0;
        uint8_t* dst = reinterpret_cast<uint8_t*>(gStreamPcm);
        while (filled < kStreamChunkBytes && retries < 2) {
            uint32_t remain = (gBgmBytePos < t.dataSize) ? (t.dataSize - gBgmBytePos) : 0;
            if (remain == 0) {
                std::fseek(gBgmFile, static_cast<long>(t.dataOffset), SEEK_SET);
                gBgmBytePos = 0;
                ++retries;
                continue;
            }
            size_t want = std::min(kStreamChunkBytes - filled, static_cast<size_t>(remain));
            size_t got = std::fread(dst + filled, 1, want, gBgmFile);
            if (got == 0) {
                std::fseek(gBgmFile, static_cast<long>(t.dataOffset), SEEK_SET);
                gBgmBytePos = 0;
                ++retries;
                continue;
            }
            filled += got;
            gBgmBytePos += static_cast<uint32_t>(got);
        }
        gStreamFramesAvail = filled / 4u;
        return gStreamFramesAvail > 0;
    }

    // Fallback streaming conversion for mono/8/24/32-bit/float/other-rate WAVs (retains tail frames)
    size_t maxInFrames = std::min(kStreamChunkFrames, kStreamChunkBytes / t.frameBytes);
    if (maxInFrames == 0) return false;
    size_t keepBytes = gStreamRawFrames * t.frameBytes;
    if (keepBytes >= maxInFrames * t.frameBytes) {
        keepBytes = 0;
        gStreamRawFrames = 0;
    }
    size_t gotBytes = keepBytes;
    int retries = 0;
    size_t targetInBytes = maxInFrames * t.frameBytes;
    while (gotBytes < targetInBytes && retries < 2) {
        uint32_t remain = (gBgmBytePos < t.dataSize) ? (t.dataSize - gBgmBytePos) : 0;
        if (remain == 0) {
            std::fseek(gBgmFile, static_cast<long>(t.dataOffset), SEEK_SET);
            gBgmBytePos = 0;
            ++retries;
            continue;
        }
        size_t want = std::min(targetInBytes - gotBytes, static_cast<size_t>(remain));
        size_t got = std::fread(gStreamRaw + gotBytes, 1, want, gBgmFile);
        if (got == 0) {
            std::fseek(gBgmFile, static_cast<long>(t.dataOffset), SEEK_SET);
            gBgmBytePos = 0;
            ++retries;
            continue;
        }
        gotBytes += got;
        gBgmBytePos += static_cast<uint32_t>(got);
    }

    size_t inFrames = gotBytes / t.frameBytes;
    if (inFrames == 0) return false;
    uint16_t bps = t.bits / 8u;

    if (t.sampleRate == kTargetRate) {
        size_t copyFrames = std::min(inFrames, kStreamChunkFrames);
        for (size_t i = 0; i < copyFrames; ++i) {
            const uint8_t* fr = gStreamRaw + i * t.frameBytes;
            int16_t l = readSampleAsS16(fr, t.fmtTag, t.bits);
            int16_t r = (t.channels >= 2) ? readSampleAsS16(fr + bps, t.fmtTag, t.bits) : l;
            gStreamPcm[i * 2u]      = l;
            gStreamPcm[i * 2u + 1u] = r;
        }
        gStreamFramesAvail = copyFrames;
        gStreamRawFrames = 0;
    } else {
        double step = static_cast<double>(t.sampleRate) / static_cast<double>(kTargetRate);
        size_t outIdx = 0;
        size_t consumed = 0;
        while (outIdx < kStreamChunkFrames) {
            size_t i0 = static_cast<size_t>(std::floor(gResamplePhase));
            if (i0 + 1u >= inFrames) {
                // Retain last unconsumed tail frames for seamless next-chunk interpolation
                consumed = std::min(i0, inFrames);
                break;
            }
            float frac = static_cast<float>(gResamplePhase - static_cast<double>(i0));
            const uint8_t* f0 = gStreamRaw + i0 * t.frameBytes;
            const uint8_t* f1 = gStreamRaw + (i0 + 1u) * t.frameBytes;
            int16_t l0 = readSampleAsS16(f0, t.fmtTag, t.bits);
            int16_t r0 = (t.channels >= 2) ? readSampleAsS16(f0 + bps, t.fmtTag, t.bits) : l0;
            int16_t l1 = readSampleAsS16(f1, t.fmtTag, t.bits);
            int16_t r1 = (t.channels >= 2) ? readSampleAsS16(f1 + bps, t.fmtTag, t.bits) : l1;
            gStreamPcm[outIdx * 2u]      = clampS16(static_cast<float>(l0) + (static_cast<float>(l1 - l0) * frac));
            gStreamPcm[outIdx * 2u + 1u] = clampS16(static_cast<float>(r0) + (static_cast<float>(r1 - r0) * frac));
            gPrevSrcL = l0; gPrevSrcR = r0;
            ++outIdx;
            gResamplePhase += step;
        }
        size_t tail = (inFrames > consumed) ? (inFrames - consumed) : 0u;
        if (tail > 0 && consumed > 0) {
            std::memmove(gStreamRaw, gStreamRaw + consumed * t.frameBytes, tail * t.frameBytes);
            gResamplePhase -= static_cast<double>(consumed);
            if (gResamplePhase < 0.0) gResamplePhase = 0.0;
        } else if (consumed >= inFrames) {
            gResamplePhase -= static_cast<double>(inFrames);
            if (gResamplePhase < 0.0) gResamplePhase = 0.0;
        }
        gStreamRawFrames = tail;
        gStreamFramesAvail = outIdx;
    }
    return gStreamFramesAvail > 0;
}
#endif

bool AudioSystem::init() {
    static const char* kNames[10] = {
        "sfx_hit.wav", "sfx_kill.wav", "sfx_levelup.wav", "sfx_shrine.wav",
        "sfx_powerup.wav", "sfx_boss.wav", "sfx_player_hurt.wav", "sfx_nuke.wav",
        "sfx_chest_open.wav", "sfx_chest_tick.wav"
    };
#ifdef __vita__
    FILE* logFile = std::fopen("ux0:/data/openbonk/audio_log.txt", "w");
#else
    FILE* logFile = nullptr;
#endif
    char path[192];

    for (int i = 0; i < 10; ++i) {
        std::snprintf(path, sizeof(path), "%s/%s", kAudioRoot, kNames[i]);
        loadWavUniversal(path, gSfx[i], kMaxSfxBytes, logFile);
        if (logFile) std::fflush(logFile);
    }
    // Parse & validate music headers only (zero heap RAM; streamed full-length from disk)
    std::snprintf(path, sizeof(path), "%s/music_stage.wav", kAudioRoot);
    openWavStream(path, gMusicStage, logFile);
    std::snprintf(path, sizeof(path), "%s/music_boss.wav", kAudioRoot);
    openWavStream(path, gMusicBoss, logFile);
    std::snprintf(path, sizeof(path), "%s/music_chest.wav", kAudioRoot);
    openWavStream(path, gMusicChest, logFile);
    std::snprintf(path, sizeof(path), "%s/music_menu.wav", kAudioRoot);
    openWavStream(path, gMusicMenu, logFile);
    std::snprintf(path, sizeof(path), "%s/music_victory.wav", kAudioRoot);
    openWavStream(path, gMusicVictory, logFile);

    if (logFile) std::fclose(logFile);

#ifdef __vita__
    gLastMusicCtx = static_cast<MusicContext>(0xFF);
    gSavedStageBytePos = 0;
    gNextStealSlot = 0;
    for (auto& v : gVoices) v = SfxVoice{};
    int vol[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
    gMixPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, kMixFrames, 44100, SCE_AUDIO_OUT_MODE_STEREO);
    if (gMixPort >= 0) sceAudioOutSetVolume(gMixPort, static_cast<SceAudioOutChannelFlag>(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
#endif
    return true;
}

void AudioSystem::loadWeaponSfx(int weaponCount, const char* const* weaponNames) {
    if (!weaponNames || weaponCount <= 0) return;
    int count = std::min(weaponCount, kMaxWeaponSfx);
#ifdef __vita__
    FILE* logFile = std::fopen("ux0:/data/openbonk/audio_log.txt", "a");
#else
    FILE* logFile = nullptr;
#endif
    char slug[64];
    char path[192];

    for (int i = 0; i < count; ++i) {
        slugifyAudio(weaponNames[i], slug, sizeof(slug));
        std::snprintf(path, sizeof(path), "%s/sfx_w_%s.wav", kAudioRoot, slug);
        loadWavUniversal(path, gWeaponSfx[i], kMaxWeaponSfxBytes, logFile);
        if (logFile) std::fflush(logFile);
    }
    if (logFile) std::fclose(logFile);
}

void AudioSystem::shutdown() {
#ifdef __vita__
    closeActiveBgm();
    if (gMixPort >= 0) { sceAudioOutReleasePort(gMixPort); gMixPort = -1; }
    gLastMusicCtx = static_cast<MusicContext>(0xFF);
    gSavedStageBytePos = 0;
    gNextStealSlot = 0;
    for (auto& v : gVoices) v = SfxVoice{};
#endif
    for (auto& c : gSfx) c = WavClip{};
    for (auto& c : gWeaponSfx) c = WavClip{};
    gMusicStage = WavStream{};
    gMusicBoss = WavStream{};
    gMusicChest = WavStream{};
    gMusicMenu = WavStream{};
    gMusicVictory = WavStream{};
}

void AudioSystem::processEvents(uint32_t eventMask, bool bossActive) {
    (void)processEventsEx(eventMask, bossActive ? MusicContext::Boss : MusicContext::Stage, 0u);
}

bool AudioSystem::processEventsEx(uint32_t eventMask, MusicContext musicCtx, uint32_t weaponFireMask) {
#ifdef __vita__
    if (gMixPort < 0) return false;

    auto triggerClip = [](const WavClip* clip, bool isPriority) {
        if (!clip || !clip->loaded || clip->samples.empty()) return;
        int slot = -1;
        for (int v = 0; v < kMaxVoices; ++v) {
            if (!gVoices[v].clip) { slot = v; break; }
        }
        if (slot < 0) {
            for (int tries = 0; tries < kMaxVoices; ++tries) {
                int cand = (gNextStealSlot + tries) % kMaxVoices;
                if (!gVoices[cand].priority || isPriority) {
                    slot = cand;
                    gNextStealSlot = (cand + 1) % kMaxVoices;
                    break;
                }
            }
        }
        if (slot < 0) return;
        gVoices[slot].clip = clip;
        gVoices[slot].cursor = 0;
        gVoices[slot].priority = isPriority;
    };

    ++gMixTick;
    // 1. Trigger generic event SFX (priority-protected for major cues; 2-chunk ~46ms cooldown stops flood clipping)
    for (int i = 9; i >= 0; --i) {
        if (!(eventMask & (1u << i))) continue;
        if ((i == 0 || i == 1 || i == 7) && (gMixTick - gLastEventTick[i]) < 2u) continue;
        gLastEventTick[i] = gMixTick;
        int playIdx = i;
        if (!gSfx[playIdx].loaded) {
            if (i == 8) playIdx = 3; // ChestOpen -> Shrine fallback
            if (i == 9) playIdx = 0; // ChestTick -> Hit fallback
        }
        bool isPrio = (i == 2 || i == 3 || i == 4 || i == 5 || i == 6 || i == 8);
        triggerClip(&gSfx[playIdx], isPrio);
    }

    // 2. Trigger per-weapon SFX (cooldown prevents stacked rapid-fire distortion)
    bool fallbackHitTriggered = false;
    for (int w = 0; w < kMaxWeaponSfx; ++w) {
        if (!(weaponFireMask & (1u << w))) continue;
        if ((gMixTick - gLastWeaponTick[w]) < 2u) continue;
        gLastWeaponTick[w] = gMixTick;
        if (gWeaponSfx[w].loaded) {
            triggerClip(&gWeaponSfx[w], false);
        } else if (!fallbackHitTriggered && gSfx[0].loaded && (gMixTick - gLastEventTick[0]) >= 2u) {
            gLastEventTick[0] = gMixTick;
            triggerClip(&gSfx[0], false);
            fallbackHitTriggered = true;
        }
    }

    // 3. Stream full-length looping BGM directly from disk with Stage fallback
    WavStream* wantTrack = &gMusicStage;
    MusicContext resolved = MusicContext::Stage;
    if (musicCtx == MusicContext::Menu && gMusicMenu.valid) {
        wantTrack = &gMusicMenu; resolved = MusicContext::Menu;
    } else if (musicCtx == MusicContext::Victory && gMusicVictory.valid) {
        wantTrack = &gMusicVictory; resolved = MusicContext::Victory;
    } else if (musicCtx == MusicContext::Chest && gMusicChest.valid) {
        wantTrack = &gMusicChest; resolved = MusicContext::Chest;
    } else if (musicCtx == MusicContext::Boss && gMusicBoss.valid) {
        wantTrack = &gMusicBoss; resolved = MusicContext::Boss;
    }
    if (resolved != gLastMusicCtx) {
        openActiveBgm(wantTrack, resolved);
        gLastMusicCtx = resolved;
    }

    if (gBgmFile && gActiveTrack && gActiveTrack->valid) {
        for (int f = 0; f < kMixFrames; ++f) {
            if (gStreamFramesRead >= gStreamFramesAvail) {
                if (!refillBgmChunk()) {
                    gAccumBuf[f * 2] = 0;
                    gAccumBuf[f * 2 + 1] = 0;
                    continue;
                }
            }
            int gain = 148; // ~0.58x headroom for clean SFX layering
            if (gFadeInFramesLeft > 0) {
                gain = (gain * (128 - gFadeInFramesLeft)) / 128;
                --gFadeInFramesLeft;
            }
            int l = gStreamPcm[gStreamFramesRead * 2u];
            int r = gStreamPcm[gStreamFramesRead * 2u + 1u];
            gAccumBuf[f * 2]     = (l * gain) >> 8;
            gAccumBuf[f * 2 + 1] = (r * gain) >> 8;
            ++gStreamFramesRead;
        }
    } else {
        std::memset(gAccumBuf, 0, sizeof(gAccumBuf));
    }

    // 4. Mix active SFX voices into 32-bit accumulator with soft headroom scaling
    int activeVoices = 0;
    for (int v = 0; v < kMaxVoices; ++v) {
        if (gVoices[v].clip) ++activeVoices;
    }
    int voiceGain = (activeVoices <= 2) ? 128 : (activeVoices <= 5 ? 104 : 84);
    for (int v = 0; v < kMaxVoices; ++v) {
        const WavClip* clip = gVoices[v].clip;
        if (!clip) continue;
        size_t cur = gVoices[v].cursor;
        size_t len = clip->samples.size();
        for (int s = 0; s < kMixSamples && cur < len; ++s, ++cur) {
            gAccumBuf[s] += (static_cast<int32_t>(clip->samples[cur]) * voiceGain) >> 8;
        }
        if (cur >= len) {
            gVoices[v].clip = nullptr;
            gVoices[v].cursor = 0;
            gVoices[v].priority = false;
        } else {
            gVoices[v].cursor = cur;
        }
    }

    // Single final clamp into output PCM buffer
    for (int s = 0; s < kMixSamples; ++s) {
        int32_t v = gAccumBuf[s];
        if (v > 32767) v = 32767;
        else if (v < -32768) v = -32768;
        gMixBuf[s] = static_cast<int16_t>(v);
    }

    // Blocks until hardware DMA consumes this chunk (paces audio thread cleanly).
    return sceAudioOutOutput(gMixPort, gMixBuf) >= 0;
#else
    (void)eventMask;
    (void)musicCtx;
    (void)weaponFireMask;
    return false;
#endif
}

} // namespace ob
