// Compare both revisions of the 400-slot picker, SAT and real party links.
#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/party/Party.h"
#include "game/entity/EntityView.h"
#include "game/entity/ObjectBounds.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <limits>
#include <random>
#include <string>

int __cdecl Before_Entity_SelectNearest(int);
bool __cdecl Before_Collision_SegmentToOBB(float*, float*, const float*);

alignas(16) static CHARACTER actors[EntityView::Capacity]{};
std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(actors);
char* Hero = reinterpret_cast<char*>(actors);
int PartyNumber;
PartyMember Party[MaxPartyMembers];
DWORD CameraRayOriginX_arr[3], DAT_083a4110_arr[3];
DWORD& CameraRayOriginX = CameraRayOriginX_arr[0];
DWORD& DAT_083a4110 = DAT_083a4110_arr[0];
float CameraPosition[3];
float& _DAT_083a42d4 = CameraPosition[0];
float& _DAT_083a42d8 = CameraPosition[1];
float& _DAT_083a42dc = CameraPosition[2];

static std::mt19937 rng(817252);
static int selections, intersections;
static float start[3] = {19473.f, 4863.5f, 550.f};
static float end[3] = {20907.f, 6236.5f, -200.f};

static void aim(int dx = 0) {
    float target[3] = {end[0] + dx, end[1], end[2]};
    std::memcpy(CameraRayOriginX_arr, start, sizeof(start));
    std::memcpy(DAT_083a4110_arr, target, sizeof(end));
    std::memcpy(CameraPosition, start, sizeof(start));
}

static void place(int i, BYTE kind, float t, float offset = 0) {
    auto& c = actors[i];
    c = {};
    auto& o = c.Object;
    std::snprintf(c.ID, sizeof(c.ID), "A%03d", i);
    c.Level = i % 7;
    c.PK = i % 8;
    o.Live = o.Visible = 1;
    o.Alpha = .8f;
    o.Kind = kind;
    o.Type = kind == 1 ? 390 : 22;
    o.Light[0] = o.Light[1] = o.Light[2] = .125f;
    const float lo[3] = {-40, -40, -80}, hi[3] = {40, 40, 80};
    for (int j = 0; j < 3; ++j) o.Position[j] = start[j] + t * (end[j] - start[j]);
    o.Position[1] += offset;
    ObjectBounds_Build(lo, hi, o.Position, o.OBB);
}

static void members(int count) {
    PartyNumber = count;
    const int slots[] = {0, 1, 22, 399, 407};
    for (int i = 0; i < MaxPartyMembers; ++i) {
        Party[i] = {};
        Party[i].Number = MaxPartyMembers - i - 1;
        std::snprintf(Party[i].Name, sizeof(Party[i].Name), "A%03d", slots[i]);
    }
}

static void compare(int mask, int known = -2) {
    static CHARACTER input[EntityView::Capacity], expected[EntityView::Capacity];
    PartyMember initial[MaxPartyMembers], linked[MaxPartyMembers];
    std::memcpy(input, actors, sizeof(input));
    std::memcpy(initial, Party, sizeof(initial));
    const int previous = Before_Entity_SelectNearest(mask);
    std::memcpy(expected, actors, sizeof(expected));
    std::memcpy(linked, Party, sizeof(linked));
    std::memcpy(actors, input, sizeof(input));
    std::memcpy(Party, initial, sizeof(initial));
    const int current = Entity_SelectNearest(mask);
    if (current != previous || (known != -2 && current != known) ||
        std::memcmp(expected, actors, sizeof(expected)) || std::memcmp(linked, Party, sizeof(linked))) {
        std::fprintf(stderr, "Selection %d mask %x: baseline %d current %d expected %d\n",
                     selections, mask, previous, current, known);
        std::abort();
    }
    ++selections;
}

static void fixedCases() {
    aim();
    compare(0x22, -1);
    place(0, 1, .1f);
    place(1, 1, .4f);
    place(22, 1, .3f);
    place(23, 1, .3f);
    place(399, 1, .2f);
    actors[399].Dead = 1;
    members(5);
    compare(0x22, -1);
    assert(Party[0].EntityIndex == 0 && Party[1].EntityIndex == 1 && Party[2].EntityIndex == 22);
    assert(Party[3].EntityIndex == -1 && Party[4].EntityIndex == -1);
    compare(1, 22);
    assert(actors[399].Object.LightEnable && actors[0].Object.LightEnable);
    actors[22].Object.Alpha = std::numeric_limits<float>::quiet_NaN();
    compare(1, 23);
    actors[23].Object.Visible = 0;
    compare(1, 1);
    actors[1].Object.Live = 0;
    compare(1, -1);
    actors[399].Dead = 0;
    members(5);
    compare(1, 399);
    assert(Party[3].EntityIndex == 399);
    place(5, 0x22, .9f);
    place(6, 2, .1f, 650);
    place(7, 4, .4f);
    compare(0x22, 5);
    compare(4, 7);
    place(6, 2, .1f);
    compare(0x22, 6);
    actors[0].Dead = 1;
    members(5);
    compare(1, 399);
    assert(Party[0].EntityIndex == PartyMember::LocalHero);
}

static void fuzz() {
    const BYTE kinds[] = {0, 1, 1, 2, 2, 4, 0x20, 0x22, 0x80, 0xff};
    const float alphas[] = {.5f, 1.f, -0.f, -.2f, std::numeric_limits<float>::quiet_NaN()};
    for (int s = 0; s < 192; ++s) {
        aim(int(rng()%401) - 200);
        members(s % 6);
        Hero = s%11 == 0 ? nullptr : reinterpret_cast<char*>(actors + rng()%400);
        for (int i = 0; i < 400; ++i) {
            const BYTE kind = kinds[rng()%10];
            const float t = .01f * (rng()%140);
            place(i, kind, t, float(int(rng()%1601) - 800));
            auto& c = actors[i];
            auto& o = c.Object;
            o.Live = rng()%100 < unsigned(s%4 == 0 ? 4 : 98);
            o.Visible = rng()%4 != 0;
            o.Alpha = alphas[rng()%5];
            c.Dead = rng()%9 == 0;
            c.Level = rng()%7 ? rng()%6 : 65535;
            c.PK = rng()%8;
            if (rng()%5 == 0) o.OBB[4] = 16.f;
            if (rng()%7 == 0) std::strcpy(c.ID, "A399");
        }
        if (s%7 == 0) Party[0].EntityIndex = 308;
        for (int mask : {0x22, 1, 4, 0, 0x80, 255, int(rng()%1024)}) compare(mask);
    }
}

static void axes() {
    auto same = [](float* a, float* b, const float* box) {
        const bool old = Before_Collision_SegmentToOBB(a, b, box);
        const bool now = Collision_SegmentToOBB(a, b, box);
        assert(old == now);
        ++intersections;
    };
    float box[12] = {};
    same(nullptr, end, box);
    same(start, nullptr, box);
    same(start, end, nullptr);
    same(start, end, box);
    for (int i = 0; i < 32768; ++i) {
        const float t = float(rng()%201) / 200;
        place(0, 2, t, float(int(rng()%401)-200));
        std::memcpy(box, actors[0].Object.OBB, sizeof(box));
        if (i % 3 == 0) for (int j = 3; j < 12; ++j) box[j] = float(int(rng()%251)-125);
        if (i % 17 == 0) box[i%12] = -0.f;
        if (i % 71 == 0) box[i%12] = std::numeric_limits<float>::quiet_NaN();
        if (i % 113 == 0) box[i%12] = std::numeric_limits<float>::infinity();
        same(start, i%37 == 0 ? start : end, box);
        same(end, start, box);
        // Segments exactly at and within one ULP of a face.
        const int j = i%3;
        box[j] = start[j];
        same(start, end, box);
        box[j] = std::nextafter(box[j], end[j]);
        same(start, end, box);
    }
}

static void benchmark() {
    const char* scenes[] = {"empty", "sparse", "dense", "early", "hit", "party"};
    std::puts("Median CPU microbenchmark wall us/query, before and current, paired change, wins");
    for (int mode = 0; mode < 6; ++mode) {
        Hero = reinterpret_cast<char*>(actors);
        members(mode == 5 ? 5 : 0);
        const BYTE mixed[] = {1, 2, 4, 0x22, 1, 2};
        for (int i = 0; i < 400; ++i) {
            const BYTE kind = mode == 2 ? mixed[i%6] : mode == 5 ? 1 : 2;
            const float offset = mode == 4 ? 0.f : mode == 3 ? 900.f : float((i*233)%1601-800);
            place(i, kind, .1f + float(i%83)*.009f, offset);
            actors[i].Object.Live = mode == 0 ? 0 : mode == 1 ? i%25 == 0 : 1;
        }
        const int mask = mode == 5 ? 1 : 0x22;
        aim();
        compare(mask);
        constexpr int rounds = 301;
        const int repeat = mode < 2 ? 16 : 2;
        std::array<double, rounds> samples[2]{}, diff{};
        int wins = 0;
        for (int round = -1; round < rounds; ++round) {
            unsigned sum[2]{};
            for (int k = 0; k < 2; ++k) {
                int run = k ^ (round & 1);
                auto pick = run ? Entity_SelectNearest : Before_Entity_SelectNearest;
                auto then = std::chrono::steady_clock::now();
                for (int n = 0; n < repeat; ++n) {
                    aim((n+round+1)%15 - 7);
                    for (int p = 0; p < PartyNumber; ++p) Party[p].EntityIndex = PartyMember::Pending;
                    sum[run] += unsigned(pick(mask)+1);
                }
                auto elapsed = std::chrono::steady_clock::now() - then;
                if (round >= 0) samples[run][round] = std::chrono::duration<double, std::micro>(elapsed).count() / repeat;
            }
            assert(sum[0] == sum[1]);
            if (round >= 0) {
                diff[round] = (samples[1][round]/samples[0][round]-1)*100;
                wins += diff[round] < 0;
            }
        }
        auto median = [](auto& v) { std::sort(v.begin(), v.end()); return v[rounds/2]; };
        std::printf("%-8s %9.3f %9.3f %+6.2f%% %2d/%d\n", scenes[mode],
                    median(samples[0]), median(samples[1]), median(diff), wins, rounds);
        std::fflush(stdout);
    }
}

int main(int argc, char** argv) {
    fixedCases();
    fuzz();
    axes();
    std::printf("Matched %d complete selections and %d direct segment tests\n", selections, intersections);
    if (argc == 2 && std::string(argv[1]) == "--bench") benchmark();
}
