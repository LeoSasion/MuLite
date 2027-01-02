#pragma once
#include "platform/ITimer.h"

// Drive the real RenderProfile::InterpolationScope without a window.
// A counting clock makes both missing and double-charged scopes visible.
struct CaptureTimer final : Platform::ITimer {
    int starts=0, waits=0;
    int64_t CounterFrequency() override { return 1; }
    bool ReadCounter(int64_t&) override { return false; }
    Platform::LocalDateTime LocalTime() override { return {}; }
    uint32_t Ticks() override { return 0; }
    uint32_t MultimediaTicks() override { return 0; }
    void SleepMilliseconds(uint32_t) override {}
    Platform::TimerStart Start() override { ++starts; return {}; }
    double Wait(const Platform::TimerStart&,double) override { ++waits; return 1.; }
    void Shutdown() override {}
};
static CaptureTimer captureTimer;
Platform::ITimer& Platform::GetTimer() { return captureTimer; }

static void CheckCaptureScopes()
{
    const bool enabled = RenderProfile::active;
    OBJECT node{};
    vec34_t bones[2]{};
    node.BoneMatrices = bones;
    SceneObjects::Register(&node);
    SceneObjects::RegisterBones(&node,bones,sizeof(bones));
    for (auto& p : Particles) p.Live = 1;
    {
        RenderProfile::InterpolationScope measured(RenderProfile::InterpolationWork::Capture);
        RenderDerivedState_Begin();
    }
    assert(captureTimer.starts==int(enabled) && captureTimer.starts==captureTimer.waits);
    RenderDerivedState_SaveObject(&node);
    RenderDerivedState_SaveObject(&node);
    // Deferred capture charges the registered owner and bones once each.
    assert(captureTimer.starts==3*int(enabled) && captureTimer.starts==captureTimer.waits);
    RenderDerivedState_End();
    SceneObjects::Unregister(&node);
    for (auto& p : Particles) p.Live = 0;
}
