#include "GameSim.h"
#include "Platform.h"
#include "Renderer.h"
#include "AudioSystem.h"
#include <atomic>
#include <cstdint>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#ifdef __vita__
// Ensure sufficient user heap for vitaGL + 28 mesh slots + 21 chars + SFX, and safe main stack.
int _newlib_heap_size_user = 192 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;
#endif

namespace {

static constexpr SceUInt32 EF_WORK_START_W0 = (1u << 0);
static constexpr SceUInt32 EF_WORK_START_W1 = (1u << 1);
static constexpr SceUInt32 EF_WORK_DONE_W0  = (1u << 2);
static constexpr SceUInt32 EF_WORK_DONE_W1  = (1u << 3);
static constexpr SceUInt32 EF_WORK_QUIT     = (1u << 4);

struct AudioWorkerState {
    ob::AudioSystem* audio = nullptr;
    std::atomic<bool> running{true};
    std::atomic<uint32_t> pendingEvents{0};
    std::atomic<uint32_t> pendingWeaponEvents{0};
    std::atomic<uint8_t> musicCtx{static_cast<uint8_t>(ob::MusicContext::Menu)};
};

struct PhysWorkerState {
    SceUID eventFlag = -1;
    ob::GameSim* sim = nullptr;
    std::atomic<float> dt{1.0f / 60.0f};
    std::atomic<bool> quit{false};
    bool hasW0 = false;
    bool hasW1 = false;
};

// Keep large fixed-size game simulation pools off the Vita main thread stack.
static ob::GameSim gSim;
static AudioWorkerState gAudioState;
static PhysWorkerState gPhysState;

static int audioWorkerThread(SceSize, void*) {
    while (gAudioState.running.load(std::memory_order_acquire)) {
        uint32_t ev = gAudioState.pendingEvents.exchange(0, std::memory_order_acq_rel);
        uint32_t wev = gAudioState.pendingWeaponEvents.exchange(0, std::memory_order_acq_rel);
        auto mctx = static_cast<ob::MusicContext>(gAudioState.musicCtx.load(std::memory_order_relaxed));
        if (!gAudioState.audio->processEventsEx(ev, mctx, wev)) {
            sceKernelDelayThread(2000);
        }
    }
    return 0;
}

static int physWorker0Thread(SceSize, void*) {
    constexpr int kSplit = ob::MAX_ENEMIES / 2;
    for (;;) {
        unsigned int bits = 0;
        int ret = sceKernelWaitEventFlag(
            gPhysState.eventFlag, EF_WORK_START_W0 | EF_WORK_QUIT,
            SCE_EVENT_WAITOR, &bits, nullptr);
        if (ret < 0 || gPhysState.quit.load(std::memory_order_acquire) || (bits & EF_WORK_QUIT) != 0) break;
        sceKernelClearEventFlag(gPhysState.eventFlag, ~EF_WORK_START_W0);
        if (gPhysState.sim) {
            float dt = gPhysState.dt.load(std::memory_order_relaxed);
            gPhysState.sim->stepEnemiesRange(dt, 0, kSplit, gPhysState.sim->reductionBuffer(0));
        }
        sceKernelSetEventFlag(gPhysState.eventFlag, EF_WORK_DONE_W0);
    }
    return 0;
}

static int physWorker1Thread(SceSize, void*) {
    constexpr int kSplit = ob::MAX_ENEMIES / 2;
    for (;;) {
        unsigned int bits = 0;
        int ret = sceKernelWaitEventFlag(
            gPhysState.eventFlag, EF_WORK_START_W1 | EF_WORK_QUIT,
            SCE_EVENT_WAITOR, &bits, nullptr);
        if (ret < 0 || gPhysState.quit.load(std::memory_order_acquire) || (bits & EF_WORK_QUIT) != 0) break;
        sceKernelClearEventFlag(gPhysState.eventFlag, ~EF_WORK_START_W1);
        if (gPhysState.sim) {
            float dt = gPhysState.dt.load(std::memory_order_relaxed);
            gPhysState.sim->stepEnemiesRange(dt, kSplit, ob::MAX_ENEMIES, gPhysState.sim->reductionBuffer(1));
        }
        sceKernelSetEventFlag(gPhysState.eventFlag, EF_WORK_DONE_W1);
    }
    return 0;
}

static void dispatchParallelEnemies(ob::GameSim* sim, float dt, void*) {
    constexpr int kSplit = ob::MAX_ENEMIES / 2;
    gPhysState.dt.store(dt, std::memory_order_release);

    if (gPhysState.hasW0 && gPhysState.hasW1) {
        // 4-Core CapUnlocker path: W0 on Core 1, W1 on Core 2, Audio on Core 3, Main/GL on Core 0
        sceKernelSetEventFlag(gPhysState.eventFlag, EF_WORK_START_W0 | EF_WORK_START_W1);
        unsigned int out = 0;
        int waitRet = sceKernelWaitEventFlag(
            gPhysState.eventFlag, EF_WORK_DONE_W0 | EF_WORK_DONE_W1,
            SCE_EVENT_WAITAND | SCE_EVENT_WAITCLEAR_PAT, &out, nullptr);
        if (waitRet < 0) return;
    } else if (gPhysState.hasW0) {
        // 3-Core fallback: W0 on Core 1, Core 0 executes slice 1 inline, Audio on Core 2
        sceKernelSetEventFlag(gPhysState.eventFlag, EF_WORK_START_W0);
        sim->stepEnemiesRange(dt, kSplit, ob::MAX_ENEMIES, sim->reductionBuffer(1));
        unsigned int out = 0;
        int waitRet = sceKernelWaitEventFlag(
            gPhysState.eventFlag, EF_WORK_DONE_W0,
            SCE_EVENT_WAITAND | SCE_EVENT_WAITCLEAR_PAT, &out, nullptr);
        if (waitRet < 0) return;
    } else {
        // Single-core safe fallback
        sim->stepEnemiesRange(dt, 0, kSplit, sim->reductionBuffer(0));
        sim->stepEnemiesRange(dt, kSplit, ob::MAX_ENEMIES, sim->reductionBuffer(1));
    }
}

} // namespace

int main() {
    ob::VitaPlatform platform;
    ob::RendererGL renderer;
    ob::AudioSystem audio;

    platform.init();
    platform.loadProfile(gSim.profile());
    renderer.init();
    audio.init();
    {
        const char* wNames[static_cast<int>(ob::WeaponId::COUNT)];
        for (int i = 0; i < static_cast<int>(ob::WeaponId::COUNT); ++i) {
            wNames[i] = ob::kWeapons[i].name;
        }
        audio.loadWeaponSfx(static_cast<int>(ob::WeaponId::COUNT), wNames);
    }

    // Detect whether CapUnlocker unlocked Core 3 (USER_3).
    bool hasCore3 = platform.fourthCoreUnlocked();

    // 1. Audio Worker: Core 3 (CapUnlocker) or Core 2 fallback.
    gAudioState.audio = &audio;
    gAudioState.running.store(true, std::memory_order_relaxed);
    SceUID audioTh = sceKernelCreateThread(
        "ob_audio_worker", audioWorkerThread, 0x100000FF, 0x10000, 0,
        hasCore3 ? SCE_KERNEL_CPU_MASK_SYSTEM : SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    bool threadedAudio = (audioTh >= 0 && sceKernelStartThread(audioTh, 0, nullptr) >= 0);
    if (!threadedAudio && hasCore3) {
        if (audioTh >= 0) sceKernelDeleteThread(audioTh);
        hasCore3 = false;
        audioTh = sceKernelCreateThread(
            "ob_audio_worker", audioWorkerThread, 0x100000FF, 0x10000, 0,
            SCE_KERNEL_CPU_MASK_USER_2, nullptr);
        threadedAudio = (audioTh >= 0 && sceKernelStartThread(audioTh, 0, nullptr) >= 0);
    }

    // 2. Parallel Enemy Physics Workers (event-flag barrier, zero hot-loop mutexes).
    gPhysState.sim = &gSim;
    gPhysState.eventFlag = sceKernelCreateEventFlag("ob_phys_ef", SCE_EVENT_WAITMULTIPLE, 0, nullptr);
    SceUID physTh0 = -1;
    SceUID physTh1 = -1;
    if (gPhysState.eventFlag >= 0) {
        physTh0 = sceKernelCreateThread(
            "ob_phys_w0", physWorker0Thread, 0x10000100, 0x10000, 0,
            SCE_KERNEL_CPU_MASK_USER_1, nullptr);
        gPhysState.hasW0 = (physTh0 >= 0 && sceKernelStartThread(physTh0, 0, nullptr) >= 0);
        if (!gPhysState.hasW0 && physTh0 >= 0) { sceKernelDeleteThread(physTh0); physTh0 = -1; }

        if (hasCore3) {
            physTh1 = sceKernelCreateThread(
                "ob_phys_w1", physWorker1Thread, 0x10000100, 0x10000, 0,
                SCE_KERNEL_CPU_MASK_USER_2, nullptr);
            gPhysState.hasW1 = (physTh1 >= 0 && sceKernelStartThread(physTh1, 0, nullptr) >= 0);
            if (!gPhysState.hasW1 && physTh1 >= 0) { sceKernelDeleteThread(physTh1); physTh1 = -1; }
        }

        if (gPhysState.hasW0) {
            gSim.setParallelEnemyDispatcher(dispatchParallelEnemies, nullptr);
        }
    }

    bool running = true;
    ob::InputState input;

    while (running) {
        float dt = platform.deltaSeconds();
        platform.pollInput(input);
        gSim.step(dt, input);

        uint32_t ev = gSim.consumeAudioEvents();
        uint32_t wev = gSim.consumeWeaponAudioEvents();
        ob::MusicContext mctx = ob::MusicContext::Stage;
        if (gSim.mode() == ob::GameMode::Title || gSim.mode() == ob::GameMode::CharSelect) {
            mctx = ob::MusicContext::Menu;
        } else if (gSim.mode() == ob::GameMode::Victory) {
            mctx = ob::MusicContext::Victory;
        } else if (gSim.mode() == ob::GameMode::ChestRoll) {
            mctx = ob::MusicContext::Chest;
        } else if (gSim.activeBossCount() > 0) {
            mctx = ob::MusicContext::Boss;
        }
        if (threadedAudio) {
            if (ev != 0) gAudioState.pendingEvents.fetch_or(ev, std::memory_order_release);
            if (wev != 0) gAudioState.pendingWeaponEvents.fetch_or(wev, std::memory_order_release);
            gAudioState.musicCtx.store(static_cast<uint8_t>(mctx), std::memory_order_relaxed);
        } else {
            audio.processEventsEx(ev, mctx, wev);
        }

        renderer.render(gSim);

        if (gSim.profileDirty()) {
            platform.saveProfile(gSim.profile());
            gSim.clearProfileDirty();
        }

        platform.limitFrameRate30();
    }

    gSim.setParallelEnemyDispatcher(nullptr, nullptr);
    if (gPhysState.eventFlag >= 0) {
        gPhysState.quit.store(true, std::memory_order_release);
        sceKernelSetEventFlag(gPhysState.eventFlag, EF_WORK_QUIT);
        bool ok0 = true, ok1 = true;
        if (gPhysState.hasW0 && physTh0 >= 0) {
            SceUInt waitUs0 = 500000;
            ok0 = (sceKernelWaitThreadEnd(physTh0, nullptr, &waitUs0) >= 0);
            if (ok0) sceKernelDeleteThread(physTh0);
        }
        if (gPhysState.hasW1 && physTh1 >= 0) {
            SceUInt waitUs1 = 500000;
            ok1 = (sceKernelWaitThreadEnd(physTh1, nullptr, &waitUs1) >= 0);
            if (ok1) sceKernelDeleteThread(physTh1);
        }
        if (ok0 && ok1) sceKernelDeleteEventFlag(gPhysState.eventFlag);
    }

    bool audioJoined = true;
    if (threadedAudio) {
        gAudioState.running.store(false, std::memory_order_release);
        SceUInt waitUsA = 500000;
        if (sceKernelWaitThreadEnd(audioTh, nullptr, &waitUsA) >= 0) {
            sceKernelDeleteThread(audioTh);
        } else {
            audioJoined = false;
        }
    }

    if (audioJoined) audio.shutdown();
    renderer.shutdown();
    platform.shutdown();
    sceKernelExitProcess(0);
    return 0;
}
