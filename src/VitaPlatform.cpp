#include "Platform.h"
#include <algorithm>
#include <cmath>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

namespace ob {

static constexpr const char* kDataDir = "ux0:/data/openbonk";
static constexpr const char* kSavePath = "ux0:/data/openbonk/profile.bin";
static constexpr uint64_t kTargetFrameUs = 33333; // Stable 30 FPS (1,000,000 / 30)

static void applyStickCurve(uint8_t rawX, uint8_t rawY, float& outX, float& outY, float deadzone = 0.16f) {
    float x = (static_cast<float>(rawX) - 128.0f) / 128.0f;
    float y = (static_cast<float>(rawY) - 128.0f) / 128.0f;
    float mag = std::sqrt(x * x + y * y);
    if (mag < deadzone) {
        outX = 0.0f;
        outY = 0.0f;
        return;
    }
    float scaled = std::min(1.0f, (mag - deadzone) / (1.0f - deadzone));
    // Smooth quadratic response curve tailored for PS Vita's short analog sticks
    float curved = scaled * (0.45f + 0.55f * scaled);
    float inv = curved / mag;
    outX = x * inv;
    outY = y * inv;
}

static int dummyProbeThread(SceSize, void*) {
    return 0;
}

bool VitaPlatform::init() {
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceIoMkdir(kDataDir, 0777);

    // Probe whether GrapheneCt's CapUnlocker (*KERNEL plugin) unlocked the 4th CPU core.
    // Falls back gracefully to Core 2 if CapUnlocker is not installed.
    SceUID probe = sceKernelCreateThread(
        "ob_core3_probe", dummyProbeThread, 0x10000100, 0x1000, 0,
        SCE_KERNEL_CPU_MASK_SYSTEM, nullptr);
    if (probe >= 0) {
        fourthCoreUnlocked_ = true;
        workerCpuMask_ = SCE_KERNEL_CPU_MASK_SYSTEM;
        sceKernelDeleteThread(probe);
    } else {
        fourthCoreUnlocked_ = false;
        workerCpuMask_ = SCE_KERNEL_CPU_MASK_USER_2;
    }

    lastTick_ = sceKernelGetProcessTimeWide();
    frameStartTick_ = lastTick_;
    return true;
}

void VitaPlatform::shutdown() {
    scePowerSetArmClockFrequency(333);
}

float VitaPlatform::deltaSeconds() {
    uint64_t now = sceKernelGetProcessTimeWide();
    float dt = static_cast<float>(now - lastTick_) * 1e-6f;
    lastTick_ = now;
    frameStartTick_ = now;
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.05f) dt = 0.05f;
    return dt;
}

void VitaPlatform::limitFrameRate30() {
    uint64_t now = sceKernelGetProcessTimeWide();
    uint64_t elapsed = (now >= frameStartTick_) ? (now - frameStartTick_) : 0;
    if (elapsed + 1500 < kTargetFrameUs) {
        sceKernelDelayThread(static_cast<SceUInt>(kTargetFrameUs - elapsed - 1500));
    }
}

void VitaPlatform::pollInput(InputState& out) {
    out = InputState{};
    SceCtrlData pad{};
    if (sceCtrlPeekBufferPositive(0, &pad, 1) < 0) return;

    uint32_t pressed = pad.buttons & ~prevButtons_;
    prevButtons_ = pad.buttons;

    // Left stick (radial deadzone + quadratic curve) + D-pad fallback
    float lx = 0.0f, ly = 0.0f;
    applyStickCurve(pad.lx, pad.ly, lx, ly, 0.16f);
    out.moveX = lx;
    out.moveY = -ly;
    if (pad.buttons & SCE_CTRL_LEFT)  out.moveX = -1.0f;
    if (pad.buttons & SCE_CTRL_RIGHT) out.moveX =  1.0f;
    if (pad.buttons & SCE_CTRL_UP)    out.moveY =  1.0f;
    if (pad.buttons & SCE_CTRL_DOWN)  out.moveY = -1.0f;
    float mLen = std::sqrt(out.moveX * out.moveX + out.moveY * out.moveY);
    if (mLen > 1.0f) { out.moveX /= mLen; out.moveY /= mLen; }

    // Right stick camera (Vita-tuned deadzone + smooth quadratic curve)
    float rx = 0.0f, ry = 0.0f;
    applyStickCurve(pad.rx, pad.ry, rx, ry, 0.16f);
    out.lookX = rx * 1.25f;
    out.lookY = ry * 1.05f;

    // Megabonk-style "Bumper Jumper" bindings for PS Vita:
    //   Jump  = R Trigger OR Cross (aim + bhop simultaneously with zero thumb travel)
    //   Slide = L Trigger OR Circle
    //   Interact = Square, Map+Stats = Select, Pause = Start, Banish (in modal) = Triangle
    out.jumpHeld         = (pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_RTRIGGER)) != 0;
    out.jumpPressed      = (pressed & (SCE_CTRL_CROSS | SCE_CTRL_RTRIGGER)) != 0;
    out.slideHeld        = (pad.buttons & (SCE_CTRL_LTRIGGER | SCE_CTRL_CIRCLE)) != 0;
    out.interactPressed  = (pressed & SCE_CTRL_SQUARE) != 0;
    out.pausePressed     = (pressed & SCE_CTRL_START) != 0;
    out.mapTogglePressed = (pressed & SCE_CTRL_SELECT) != 0;
    out.perfModeToggle   = (pressed & SCE_CTRL_TRIANGLE) != 0;

    // Edge-triggered Left Stick navigation helper for menus (re-armed when returning to neutral)
    static bool sStickLeft = false, sStickRight = false, sStickUp = false, sStickDown = false;
    bool curL = (lx < -0.55f), curR = (lx > 0.55f), curU = (ly < -0.55f), curD = (ly > 0.55f);
    bool stickLP = curL && !sStickLeft;
    bool stickRP = curR && !sStickRight;
    bool stickUP = curU && !sStickUp;
    bool stickDP = curD && !sStickDown;
    sStickLeft = curL; sStickRight = curR; sStickUp = curU; sStickDown = curD;

    out.confirmPressed = (pressed & SCE_CTRL_CROSS) != 0;
    out.cancelPressed  = (pressed & SCE_CTRL_CIRCLE) != 0;
    out.upPressed      = ((pressed & SCE_CTRL_UP) != 0) || stickUP;
    out.downPressed    = ((pressed & SCE_CTRL_DOWN) != 0) || stickDP;
    out.leftPressed    = ((pressed & SCE_CTRL_LEFT) != 0) || stickLP;
    out.rightPressed   = ((pressed & SCE_CTRL_RIGHT) != 0) || stickRP;
}

void VitaPlatform::loadProfile(ProfileSave& profile) {
    SceUID fd = sceIoOpen(kSavePath, SCE_O_RDONLY, 0777);
    if (fd >= 0) {
        ProfileSave tmp;
        int readBytes = sceIoRead(fd, &tmp, sizeof(tmp));
        sceIoClose(fd);
        if (readBytes == sizeof(tmp) && tmp.magic == 0x4F425654 && (tmp.version == 2 || tmp.version == 1)) {
            tmp.version = 2;
            tmp.unlockedCharMask |= 0x03u;
            tmp.lowPerfMode = tmp.lowPerfMode ? 1u : 0u;
            profile = tmp;
        }
    }
}

void VitaPlatform::saveProfile(const ProfileSave& profile) {
    static constexpr const char* kTmpSave = "ux0:/data/openbonk/profile.tmp";
    static constexpr const char* kBakSave = "ux0:/data/openbonk/profile.bak";
    SceUID fd = sceIoOpen(kTmpSave, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) {
        int written = sceIoWrite(fd, &profile, sizeof(profile));
        sceIoClose(fd);
        if (written == static_cast<int>(sizeof(profile))) {
            sceIoRemove(kBakSave);
            sceIoRename(kSavePath, kBakSave);
            if (sceIoRename(kTmpSave, kSavePath) < 0) {
                sceIoRename(kBakSave, kSavePath);
            } else {
                sceIoRemove(kBakSave);
            }
        } else {
            sceIoRemove(kTmpSave);
        }
    }
}

} // namespace ob
