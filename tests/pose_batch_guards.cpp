// Exercise the private reuse decision without adding a hook to the renderer.
// This translation unit replaces ObjectPose.cpp in the batch test only.
#include "game/entity/ObjectPose.cpp"
#include <cassert>
#include <cstdio>

// Isolate the bone-work threshold from the independent vertex budget.
// Run last because these synthetic actors are no longer used afterwards.
static void CheckEnrollment(CHARACTER* actors, BMD& model) {
    const int minimum=(1024+model.NumBones-1)/model.NumBones;
    assert(minimum>4 && 2*minimum<400);
    const auto meshes=model.NumMeshs;
    model.NumMeshs=0;
    auto& other=AsModel(Models)[389];
    const auto saved=other;
    other=model;
    for (int i=0;i<400;++i) {
        auto& o=actors[i].Object;
        o.Type=i%2 ? 389 : 390;
        o.Visible=0;
    }
    // Hidden hero still counts. Scatter the other actors at the far end.
    for (int n : {minimum-1,minimum,minimum+1}) {
        for (int i=1;i<400;++i) actors[i].Object.Visible=i>400-n;
        ObjectPose_BeginBatch();
        assert(batchActive==(n>=minimum));
        assert(batchCount==(n>=minimum ? std::size_t(n) : 0));
        if (batchActive) assert(prepared[0].valid && prepared[399].valid);
        ObjectPose_EndBatch();
    }
    // The estimate may be sufficient even though half the actors have no
    // bones. The second pass must still count only the valid jobs.
    other.Bones=nullptr;
    for (int i=1;i<400;++i) actors[i].Object.Visible=i<minimum;
    ObjectPose_BeginBatch();
    assert(!batchActive && batchCount==std::size_t((minimum+1)/2));
    ObjectPose_EndBatch();
    for (int i=1;i<400;++i) actors[i].Object.Visible=1;
    ObjectPose_BeginBatch();
    assert(batchActive && batchCount==200 && !prepared[399].valid && prepared[398].valid);
    ObjectPose_EndBatch();
    other=saved;
    model.NumMeshs=meshes;
}

void CheckPoseBatchGuards(CHARACTER* actors, BMD& model) {
    auto& actor=actors[0];
    auto& o=actor.Object;
    std::array<float,200*12> matrices{};
    model.BodyHeight=0.f;
    o.Angle[0]=0.f;
    assert(IsPaladin(&actor) && !model.HasAction(255));
    ObjectPose_BeginBatch();
    assert(batchActive && batchCount==400);
    PrepareContext(&o,&model);
    auto reuse=[&] {
        return ReuseBones(&o,&model,matrices.data(),1);
    };
    assert(reuse());
    assert(!ReuseBones(&o,&model,matrices.data(),0));

    // Even a signed-zero change must invalidate the corresponding bytes.
    auto changed=[&](void* field) {
        auto* byte=static_cast<unsigned char*>(field);
        *byte^=1;
        assert(!reuse());
        *byte^=1;
        assert(reuse());
    };
    o.Angle[0]=-0.f;
    assert(!reuse());
    o.Angle[0]=0.f;
    assert(reuse());
    changed(&o.AnimationFrame);
    changed(&o.PriorAnimationFrame);
    changed(&o.PriorAction);
    for (int i=0;i<3;++i) {
        changed(o.Angle+i);
        changed(o.HeadAngle+i);
        changed(model.BodyOrigin+i);
    }
    changed(&model.BodyScale);
    changed(&model.BodyHeight);
    changed(&model.BoneHead);
    changed(&model.NumBones);
    changed(&model.NumActions);
    changed(&model.CurrentAction);
    changed(&actor.Appearance);
    auto* bones=reinterpret_cast<ModelAnimationBone*>(model.Bones);
    changed(&bones[0].Dummy);
    changed(&model.Actions[0].LockPositions);
    auto* originalBones=model.Bones;
    model.Bones=nullptr;
    assert(!reuse());
    model.Bones=originalBones;
    auto* originalActions=model.Actions;
    model.Actions=nullptr;
    assert(!reuse());
    model.Actions=originalActions;
    assert(reuse());
    ObjectPose_EndBatch();
    assert(!reuse());

    // An invalid input action is normalized to zero by animation. It must
    // still match its original input and reject an actual change to zero.
    const auto saved=o.CurrentAction;
    o.CurrentAction=255;
    ObjectPose_BeginBatch();
    PrepareContext(&o,&model);
    assert(model.CurrentAction==255 && reuse() && model.CurrentAction==0);
    assert(!reuse());
    ObjectPose_EndBatch();
    o.CurrentAction=saved;

    // All actors share this model. A self-parent must reject the complete
    // group. The repaired model must be checked again on the very next batch.
    int first=0;
    while (first<model.NumBones && bones[first].Dummy) ++first;
    assert(first<model.NumBones);
    const auto parent=bones[first].Parent;
    bones[first].Parent=first;
    ObjectPose_BeginBatch();
    assert(!batchActive && !batchCount);
    ObjectPose_EndBatch();
    bones[first].Parent=parent;
    ObjectPose_BeginBatch();
    PrepareContext(&o,&model);
    assert(batchCount==400 && reuse());
    ObjectPose_EndBatch();
    CheckEnrollment(actors,model);
    std::fprintf(stderr,"PASS enrollment, object and model invalidation, action normalization, parent repair"
                         " (%zu bytes per prepared slot)\n",sizeof(PreparedBones));
}
