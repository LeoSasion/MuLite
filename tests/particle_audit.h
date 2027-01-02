#pragma once
// Only used by the diagnostic combat suite. The mixed schedule is synthetic.
// Use the same creators and hit counts as the magic hits in Character_Motion.
#include <cstddef>
#include <cstdint>

static bool rebuilt[kParticlePoolSize];
static int created;
void RenderFxSnapshots_New(const void*) { ++created; }

// Only Particle_Move.cpp is compiled with the function rename.
void __cdecl AuditRotation(float* angle,float* matrix) {
    const auto offset=reinterpret_cast<std::uintptr_t>(angle)-
        reinterpret_cast<std::uintptr_t>(&Particles[0].Angle[0]);
    assert(offset<sizeof(Particles) && offset%sizeof(PARTICLE)==0);
    const auto slot=offset/sizeof(PARTICLE);
    assert(angle==Particles[slot].Angle && !rebuilt[slot]);
    rebuilt[slot]=true;
    Matrix_BuildFromEuler(angle,matrix);
}

static void prepareCombat(int mode,int tick,std::mt19937& random,float* point,float* angle,float* light) {
    created=0;
    std::fill(std::begin(rebuilt),std::end(rebuilt),false);
    if (mode==21 && tick%113==0) std::memset(Particles,0,sizeof(Particles));
    int impacts=0;
    switch (mode) {
        case 17: impacts=tick%50==0; break;
        case 18: impacts=1; break;
        case 19: impacts=4; break;
        case 20: impacts=24; break;
        case 21: impacts=tick%113<41 ? 12 : 0; break;
        default: std::abort();
    }
    for (int hit=0;hit<impacts;++hit) {
        angle[2]=float(random()%360);
        for (int n=0;n<10;++n) {
            float pos[]={point[0]+float(std::rand()%64-32),point[1]+float(std::rand()%64-32),
                         point[2]+float(std::rand()%64+90)};
            Particle_Spawn(BITMAP_BLOOD,pos,angle,light,0,1.f,0);
        }
        Effect_SkillImpactBurst(0,0,point,angle);
    }
    if (mode==21 && tick%113<60)
        for (int i=0;i<36;++i) Particle_Spawn(BITMAP_SMOKE,point,angle,light,3,1.f,0);
}

static void reportCombat(int seed,int mode,int tick,int live,const PARTICLE* input) {
    int count[4]{},builds[4]{},high=0;
    for (int i=0;i<kParticlePoolSize;++i) {
        const auto& slot=input[i];
        if (!slot.Live) {
            assert(!rebuilt[i]);
            continue;
        }
        high=i+1;
        int kind=0;
        switch (slot.Type) {
            case BITMAP_SPARK: break;
            case BITMAP_SPARK+1: kind=1; break;
            case BITMAP_BLOOD: kind=2; break;
            case BITMAP_SMOKE: kind=3; break;
            default: std::abort();
        }
        ++count[kind];
        builds[kind]+=rebuilt[i];
    }
    assert(live==count[0]+count[1]+count[2]+count[3]);
    std::printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",seed,mode,tick,live,high,created,
                count[0],count[1],count[2],count[3],builds[0],builds[1],builds[2],builds[3]);
}
