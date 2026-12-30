#pragma once

// Only include in the local replay scene after stdafx.h. No live-game
// tick registers this adapter. Capture and camera are owned by the host.
#if defined(MU_BENCHMARK)
#include "game/entity/EntityTypes.h"
#include "game/terrain/TowerGrid.h"
#include "review_travel.h"

namespace PaladinReview {
struct Playback {
    Driver driver;
    int tick=-6;

    template<std::size_t N>
    bool update(CHARACTER* h,const Cue (&sequence)[N]) {
        if (!h || !IsPaladin(h) || tick>=int(N)) {
            PaladinSword::preview={};
            return false;
        }
        const Cue& r=sequence[(std::max)(0,tick)];
        auto& o=h->Object;
        if (tick>=0) driver.step(r,o.Scale);
        PaladinSword::preview={r.id,r.phase,0.f};
        o.Angle[2]=std::fmod(r.yaw,360.f);
        o.Position[0]=driver.x;
        o.Position[1]=driver.y;
        o.Position[2]=RequestTerrainHeight(driver.x,driver.y)+driver.z;
        h->PositionX=h->TargetX=int(driver.x/100);
        h->PositionY=h->TargetY=int(driver.y/100);
        if (PaladinSword::locomotion(r.id)) {
            h->Run=r.id<31 ? 0 : 40;
            SetPlayerWalk(h);
        } else {
            SetPlayerStop(h);
        }
        ++tick;
        return true;
    }
};
}
#endif
