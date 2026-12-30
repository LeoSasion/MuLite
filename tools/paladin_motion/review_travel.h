#pragma once
#include "game/entity/PaladinTravel.h"

namespace PaladinReview {
struct Cue {
    int id;
    float phase, lift, dx, dy, yaw, elapsed;
    int cast; // Nonzero for a driven move. Unrelated casts never share progress.
};
struct Driver {
    float x=21450.f, y=835.f, z=0.f;
    int cast=0;
    PaladinTravel::Motion move;
    void step(const Cue& r,float scale) {
        const float unit=PaladinSword::Unit*scale;
        if (r.cast!=cast) {
            move.begin(r.id,1000.f,z/unit);
            cast=r.cast;
        }
        if (r.cast) {
            const auto delta=move.advance(r.elapsed>=0.f ? r.elapsed : r.phase*PaladinTravel::duration(r.id));
            const float a=r.yaw*PaladinSword::Radians;
            x+=unit*(delta.forward*std::sin(a)+delta.left*std::cos(a));
            y+=unit*(-delta.forward*std::cos(a)+delta.left*std::sin(a));
            z=unit*delta.height;
        } else {
            x+=r.dx;
            y+=r.dy;
            z=scale*r.lift;
        }
    }
};
}
