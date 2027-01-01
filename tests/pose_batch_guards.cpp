// Exercise the private reuse decision without adding a hook to the renderer.
// This translation unit replaces ObjectPose.cpp in the batch test only.
#include "game/entity/ObjectPose.cpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>

// Reach the vertex budget with four actors well below the bone budget.
// Keep the last slot available to exercise a job beyond the cutoff.
static void CheckVertexBudget(CHARACTER* actors, BMD& model) {
    const auto saved=model;
    constexpr int count=1024;
    static std::array<unsigned char,16*count> vertices{};
    static std::array<unsigned char,20*count> normals{};
    auto* bones=reinterpret_cast<ModelAnimationBone*>(model.Bones);
    short first=0;
    while (first<model.NumBones && bones[first].Dummy) ++first;
    assert(first<model.NumBones);
    for (int i=0;i<count;++i) {
        std::memcpy(vertices.data()+16*i,&first,sizeof(first));
        std::memcpy(normals.data()+20*i,&first,sizeof(first));
    }
    ClothModelMesh meshes[2]{};
    for (auto& mesh:meshes) {
        mesh.Vertices=vertices.data();
        mesh.Normals=normals.data();
        mesh.VertexCount=mesh.NormalCount=count;
    }
    model.NumMeshs=2;
    model.Meshs=reinterpret_cast<unsigned char*>(meshes);
    for (int i=0;i<400;++i) actors[i].Object.Visible=i<4;
    --meshes[1].NormalCount;
    ObjectPose_BeginBatch();
    assert(!batchActive && !batchCount);
    ObjectPose_EndBatch();
    ++meshes[1].NormalCount;
    ObjectPose_BeginBatch();
    assert(batchActive && batchCount==4 && prepared[3].geometry);
    ObjectPose_EndBatch();
    actors[399].Object.Visible=1;
    ObjectPose_BeginBatch();
    assert(batchActive && batchCount==5 && prepared[399].geometry);
    ObjectPose_EndBatch();
    model=saved;
}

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
    changed(&bones[0].Parent);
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
    // Only run this on the candidate. The pinned reference treats zero
    // as both a valid epoch after wrap and the default for a new model.
    if (std::getenv("MULITE_TEST_EPOCH_WRAP")) {
        frozenModels.erase(&model);
        auto& absent=frozenModels[AsModel(Models)+389];
        absent.epoch=1;
        batchEpoch=std::size_t(-1);
        ObjectPose_BeginBatch();
        assert(batchActive && batchCount==400);
        assert(!frozenModels.at(&model).boneHeaders.empty());
        assert(absent.epoch!=batchEpoch);
        PrepareContext(&o,&model);
        assert(reuse());
        ObjectPose_EndBatch();
    }
    CheckVertexBudget(actors,model);
    CheckEnrollment(actors,model);
    std::fprintf(stderr,"PASS vertex and bone budgets, object and model invalidation, action normalization, parent repair"
                         " (%zu bytes per prepared slot)\n",sizeof(PreparedBones));
}
