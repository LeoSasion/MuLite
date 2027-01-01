// Exercise the private reuse decision without adding a hook to the renderer.
// This translation unit replaces ObjectPose.cpp in the batch test only.
#include "game/entity/ObjectPose.cpp"
#include <cassert>
#include <cstdio>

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
    std::fprintf(stderr,"PASS object and model invalidation, action normalization, parent repair"
                         " (%zu bytes per prepared slot)\n",sizeof(PreparedBones));
}
