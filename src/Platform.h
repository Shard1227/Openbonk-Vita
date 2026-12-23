#pragma once
#include <cstdint>
#include "Types.h"
#include "GameSim.h"

namespace ob {

class VitaPlatform {
public:
    bool init();
    void shutdown();
    void pollInput(InputState& out);
    float deltaSeconds();
    void limitFrameRate30();
    bool fourthCoreUnlocked() const { return fourthCoreUnlocked_; }
    int workerCpuMask() const { return workerCpuMask_; }
    void loadProfile(ProfileSave& profile);
    void saveProfile(const ProfileSave& profile);

private:
    uint64_t lastTick_ = 0;
    uint64_t frameStartTick_ = 0;
    uint32_t prevButtons_ = 0;
    bool fourthCoreUnlocked_ = false;
    int workerCpuMask_ = 0;
};

} // namespace ob
