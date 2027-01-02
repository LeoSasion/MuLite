#pragma once
// Native CPU comparison. Stream four successive frames after each pause.
// Compare the whole palette and a rotating sample of the transformed gear.
#include "game/physics/ClothTypes.h"

static void profileGear(BMD& player, int seed, int gap) {
    using Poses = std::array<std::array<float,200*12>,400>;
    static Poses serial{},batch{};
    const char* parts[]={"Boot","Pant","Armor","Glove","Helm"};
    BMD gear[4][5]{};
    int elements[4]{};
    for (int group=0;group<4;++group) {
        for (int part=0;part<5;++part) {
            auto& m=gear[group][part];
            char file[128];
            std::snprintf(file,sizeof(file),"Content/player/base/%sClass%02d.bmd",parts[part],group+1);
            BMD__Open(&m,"",file,0);
            assert(m.NumBones>0 && m.NumBones<=player.NumBones && m.NumMeshs==1);
            auto& mesh=*reinterpret_cast<ClothModelMesh*>(m.Meshs);
            assert(mesh.VertexCount>0 && mesh.NormalCount>0);
            elements[group]+=mesh.VertexCount*3+mesh.NormalCount*4;
        }
    }
    const auto now=[] {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    };
    std::vector<float> sample[2];
    for (auto& a:sample) a.reserve(*std::max_element(elements,elements+4));
    constexpr int counts[]={17,18,48,100,400};
    const auto saved=player;
    _DAT_005597c8=1.f;
    for (int n=0;n<int(std::size(counts));++n) {
        const int live=counts[(n+seed)%std::size(counts)];
        for (int k=0;k<4;++k) {
            const int tick=1234+seed*53+k;
            const int check=(seed*17+k*37)%live;
            for (int order=0;order<2;++order) {
                const bool team=(order+k+n+seed)%2;
                const int groupOfSample=(seed+check)%4;
                player=saved;
                player.BodyHeight=0;
                update(player,tick-1);
                update(player,tick);
                for (int i=live;i<400;++i) actors[i].Object.Live=0;
                auto& capture=sample[order];
                capture.clear();
                auto& poses=team ? batch:serial;
                const auto c0=processNs();
                const auto start=now();
                if (team) ObjectPose_BeginBatch();
                const auto ready=now();
                for (int i=0;i<live;++i) {
                    auto& o=actors[i].Object;
                    ObjectPose_PrepareBones(&o,&player,poses[i].data(),1);
                }
                const auto dressed=now();
                for (int i=0;i<live;++i) {
                    auto& o=actors[i].Object;
                    for (auto& m:gear[(seed+i)%4]) {
                        m.BodyScale=o.Scale;
                        std::memcpy(m.BodyOrigin,o.Position,12);
                        m.LightEnable=1;
                        m.ShadowAngle[2]=o.Angle[2];
                        float lo[]={-25,-45,-78},hi[]={21,66,154},bounds[12]{};
                        Skeleton_Transform(&m,poses[i].data(),lo,hi,bounds,1);
                        if (i==check) {
                            const auto& mesh=*reinterpret_cast<const ClothModelMesh*>(m.Meshs);
                            auto append=[&](const void* data,int size) {
                                const auto* p=static_cast<const float*>(data);
                                capture.insert(capture.end(),p,p+size);
                            };
                            append(g_BoneVertexBuf,mesh.VertexCount*3);
                            append(g_BoneChromeNormalBuf,mesh.NormalCount*3);
                            append(g_BoneNormalBuf,mesh.NormalCount);
                        }
                    }
                }
                if (team) ObjectPose_EndBatch();
                const auto end=now();
                const auto cpu=processNs()-c0;
                assert(int(capture.size())==elements[groupOfSample]);
                std::printf("%d,%d,%d,%d,%d,%lld,%lld,%lld,%lld,%zu\n",seed,live,k,order,
                            int(team),cpu,ready-start,dressed-ready,end-dressed,capture.size());
            }
            for (int i=0;i<live;++i)
                assert(!std::memcmp(batch[i].data(),serial[i].data(),player.NumBones*48));
            assert(sample[0].size()==sample[1].size());
            assert(!std::memcmp(sample[0].data(),sample[1].data(),sample[0].size()*sizeof(float)));
        }
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(gap));
    }
    for (auto& row:gear) for (auto& m:row) BMD__Release(&m);
}
