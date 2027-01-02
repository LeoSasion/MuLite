// Included by the Linux pose batch driver only for paired CPU sampling.
// Keep the live addresses, animation inputs and worker team identical.
void Before_BeginBatch();
void Before_EndBatch();
void Before_PrepareBones(OBJECT*,void*,float*,char);

static void profileFramePairs(BMD& model, int seed) {
    struct Methods {
        void (*begin)();
        void (*read)(OBJECT*,void*,float*,char);
        void (*end)();
    };
    static const Methods versions[]={
        {Before_BeginBatch,Before_PrepareBones,Before_EndBatch},
        {ObjectPose_BeginBatch,ObjectPose_PrepareBones,ObjectPose_EndBatch}
    };
    static std::array<std::array<float,200*12>,400> poses[2]{};
    const auto stamp=[] {
        timespec t{};
        if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t)) std::abort();
        return static_cast<long long>(t.tv_sec)*1000000000+t.tv_nsec;
    };
    model.BodyHeight=0.f;
    const auto saved=model;
    constexpr int counts[]={17,18,100,400};
    for (int p=0;p<4;++p) {
        const int live=counts[(p+seed)%4];
        for (int k=-4;k<16;++k) {
            model=saved;
            update(model,1000+53*seed+k);
            for (int i=live;i<400;++i) actors[i].Object.Live=0;
            // Balance cache exposure: A/B plus either A/A or B/B. Each
            // four-tick group covers both group orders and both side orders.
            // The control column is 0 for A/B, 1 for A/A and 2 for B/B.
            for (int group=0;group<2;++group) {
                const bool same=(seed+k+4+group)%2;
                const int control=same ? 1+(seed+(k+4)/4)%2 : 0;
                const int first=(seed+(k+4)/2)%2;
                long long prep[2],read[2],whole[2];
                for (int pass=0;pass<2;++pass) {
                    const int side=first^pass;
                    const auto& methods=versions[control ? control-1 : side];
                    model=saved;
                    const auto start=stamp();
                    methods.begin();
                    const auto ready=stamp();
                    for (int i=0;i<live;++i)
                        methods.read(&actors[i].Object,&model,poses[side][i].data(),1);
                    const auto done=stamp();
                    methods.end();
                    prep[side]=ready-start;
                    read[side]=done-ready;
                    whole[side]=stamp()-start;
                }
                for (int i=0;i<live;++i)
                    assert(!std::memcmp(poses[0][i].data(),poses[1][i].data(),model.NumBones*48));
                if (k>=0)
                    std::printf("%d,%d,%d,%d,%d,%lld,%lld,%lld,%lld,%lld,%lld\n",seed,live,k,
                                control,first,prep[0],prep[1],read[0],read[1],whole[0],whole[1]);
            }
        }
    }
    model=saved;
}
