#pragma once
// Linux-only timing fixture for the production worker team. Both runs of
// a pair consume exactly the same actors, prior actions and player model.
static void profileDispatch(BMD& model, int seed, int gap)
{
    using Poses = std::array<std::array<float,200*12>,400>;
    static Poses serial{}, batch{};
    model.BodyHeight = 0.f;
    const auto saved = model;
    constexpr int counts[] = {8,17,18,24,32,48,100,200,400};
    const auto now = [] {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    for (int p=0; p<int(std::size(counts)); ++p) {
        const int n = counts[(seed+p)%std::size(counts)];
        const int tick = 1234+seed*37+n;
        model = saved;
        update(model,tick-1);
        update(model,tick);
        for (int i=n; i<400; ++i) actors[i].Object.Live = 0;
        const auto frozen = actors;
        for (int k=0; k<2; ++k) {
            const bool team = (seed+p+k)%2;
            auto& poses = team ? batch:serial;
            actors = frozen;
            model = saved;
#ifdef POSE_DISPATCH_TRACE
            DispatchTrace::reset();
#endif
            const auto c0 = processNs();
            const auto start = now();
            if (team) ObjectPose_BeginBatch();
            const auto ready = now();
            for (int i=0; i<n; ++i)
                ObjectPose_PrepareBones(&actors[i].Object,&model,poses[i].data(),1);
            if (team) ObjectPose_EndBatch();
            const auto end = now();
            const auto cpu = processNs()-c0;
            long long launch=0, work=0, wait=0, latest=0, longest=0;
#ifdef POSE_DISPATCH_TRACE
            const auto& trace = DispatchTrace::sample;
            if (trace.dispatch) {
                assert(team && trace.dispatch>=start && trace.join<=ready);
                launch = trace.dispatch-start;
                work = trace.mainDone-trace.dispatch;
                wait = trace.join-trace.mainDone;
                for (unsigned i=0; i<TransformWorkers::SharedTeam().Workers(); ++i) {
                    const auto& item = trace.workers[i];
                    assert(item.begin>=trace.dispatch && item.end>=item.begin && item.end<=trace.join);
                    latest = std::max(latest,item.begin-trace.dispatch);
                    longest = std::max(longest,item.end-item.begin);
                }
            }
#endif
            std::printf("%d,%d,%d,%d,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld\n",
                seed,n,k,int(team),cpu,static_cast<long long>(ready-start),
                static_cast<long long>(end-ready),launch,work,wait,latest,longest);
        }
        for (int i=0; i<n; ++i)
            assert(!std::memcmp(batch[i].data(),serial[i].data(),saved.NumBones*48));
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(gap));
    }
}
