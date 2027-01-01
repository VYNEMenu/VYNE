#include "trainer_pose.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace posesync {
void* SkeletonOf(void* entity) {
    if (!entity) return nullptr;
    using Fn = void* (*)(void*);
    __try {
        auto vt = *reinterpret_cast<Fn**>(entity);
        return vt[0xA8 / 8](entity);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

namespace {
constexpr unsigned kWriterRva = 0x04DA5740u;

constexpr int kMax = 1024;

struct Spin {
    std::atomic_flag f = ATOMIC_FLAG_INIT;
    bool try_lock() { return !f.test_and_set(std::memory_order_acquire); }
    void lock() { while (f.test_and_set(std::memory_order_acquire)) YieldProcessor(); }
    void unlock() { f.clear(std::memory_order_release); }
};

using WriterFn = long long(__fastcall*)(long long*, long long, long long);

struct Fix { short j, pj; };

std::uint32_t Joaat(const char* s) {
    std::uint32_t h = 0;
    for (; *s; ++s) {
        h += static_cast<unsigned char>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10, h ^= h >> 6;
    }
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}

int Parents(unsigned char* S, const short* matched, Fix* out, int* skipped, Fix* all, int* allN) {
    __try {
        const int k = *reinterpret_cast<int*>(S + 0x1D8);
        const int bones = *reinterpret_cast<int*>(S + 0x1D4);
        const int first = *reinterpret_cast<int*>(S + 0x1D0);
        unsigned char* base = *reinterpret_cast<unsigned char**>(S);
        unsigned char* g0 = *reinterpret_cast<unsigned char**>(S + 24);
        if (!base || !g0 || k <= 0 || k > kMax || bones <= 0 || bones > 8192 || first < 0 || first > bones) return 0;
        const short* t0 = *reinterpret_cast<short**>(g0 + 64);
        const short* t1 = *reinterpret_cast<short**>(S + 0x198);
        const short* slots = reinterpret_cast<const short*>(base + 96 * static_cast<std::size_t>(k) + 48);
        int n = 0, na = 0;
        for (int b = 0; b < bones; ++b) {
            const int j = slots[b];
            if (j < 0 || j >= k) continue;
            const int pb = b < first ? (t0 ? t0[b] : -1) : (t1 ? t1[b - first] : -1);
            const int pj = pb >= 0 && pb < bones ? slots[pb] : -1;

            if (pb < 0) all[na].j = static_cast<short>(j), all[na].pj = -2, ++na;
            else if (pj >= 0 && pj < k && pb < b) all[na].j = static_cast<short>(j), all[na].pj = static_cast<short>(pj), ++na;
            if (matched[j] >= 0) continue;
            if (pj < 0 || pj >= k || pb >= b) { ++*skipped; continue; }
            out[n].j = static_cast<short>(j), out[n].pj = static_cast<short>(pj), ++n;
        }
        *allN = na;
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int BoneRecords(void* skel, const unsigned* names, int n, int* out) {
    unsigned char* S = static_cast<unsigned char*>(skel);
    if (!S) return -1;
    __try {
        const int k = *reinterpret_cast<int*>(S + 0x1D8);
        unsigned char* base = *reinterpret_cast<unsigned char**>(S);
        unsigned char* g0 = *reinterpret_cast<unsigned char**>(S + 24);
        if (!base || !g0 || k <= 0 || k > kMax) return -1;
        const int n0 = *reinterpret_cast<unsigned short*>(g0 + 108);
        unsigned char* defs = *reinterpret_cast<unsigned char**>(g0 + 40);
        if (!defs || n0 <= 0 || n0 > 4096) return -1;
        const short* slots = reinterpret_cast<const short*>(base + 96 * static_cast<std::size_t>(k) + 48);
        int found = 0;
        for (int i = 0; i < n; ++i) {
            out[i] = -1;
            for (int b = 0; b < n0; ++b)
                if (*reinterpret_cast<std::uint32_t*>(defs + 80 * static_cast<std::size_t>(b) + 28) == names[i]) {
                    const int j = slots[b];
                    if (j >= 0 && j < k) out[i] = j, ++found;
                    break;
                }
        }
        return found;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

SRWLOCK g_armsLock = SRWLOCK_INIT;
Spin g_armsUse;
struct ArmsAsk { float move[3]; float q[4]; unsigned long long until; } g_armsAsk{};
std::atomic<unsigned char*> g_armsSkel{nullptr};
std::atomic<unsigned> g_armsMoved{0};
WriterFn g_armsWriter = nullptr;
struct ArmsList { unsigned char* s = nullptr; unsigned char* g0 = nullptr; int k = 0, bones = 0, n = 0, hand = -1, top[2] = {-1, -1}, up[2] = {-1, -1}; short rec[kMax]; } g_armsList;

void Turned(const float* q, const float* v, float* o) {
    const float cx = q[1] * v[2] - q[2] * v[1], cy = q[2] * v[0] - q[0] * v[2], cz = q[0] * v[1] - q[1] * v[0];
    const float dx = q[1] * cz - q[2] * cy, dy = q[2] * cx - q[0] * cz, dz = q[0] * cy - q[1] * cx;
    o[0] = v[0] + 2 * (q[3] * cx + dx), o[1] = v[1] + 2 * (q[3] * cy + dy), o[2] = v[2] + 2 * (q[3] * cz + dz);
}
void Times(const float* a, const float* b, float* o) {
    const float q[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                        a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    o[0] = q[0], o[1] = q[1], o[2] = q[2], o[3] = q[3];
}
bool ArmsFind(unsigned char* S, unsigned char* g0, int k, int bones) {
    static Fix own[kMax * 8], all[kMax * 8];
    static short none[kMax];
    static bool mark[kMax];
    ArmsList& a = g_armsList;
    a.s = S, a.g0 = g0, a.k = k, a.bones = bones, a.n = 0, a.hand = -1;
    if (bones > kMax * 8) return false;
    static const unsigned names[3] = {Joaat("SKEL_L_Clavicle"), Joaat("SKEL_R_Clavicle"), Joaat("SKEL_R_Hand")};
    int found[3] = {-1, -1, -1};
    if (BoneRecords(S, names, 3, found) != 3) return false;
    for (int i = 0; i < kMax; ++i) none[i] = -1, mark[i] = false;
    int skipped = 0, n = 0;
    Parents(S, none, own, &skipped, all, &n);
    a.top[0] = found[0], a.top[1] = found[1], a.up[0] = a.up[1] = -1;
    mark[found[0]] = mark[found[1]] = true;
    for (int i = 0; i < n; ++i) {
        const int j = all[i].j, p = all[i].pj;
        if (j == found[0]) a.up[0] = p;
        else if (j == found[1]) a.up[1] = p;
        else if (p >= 0 && mark[p]) mark[j] = true;
    }
    if (a.up[0] < 0 || a.up[1] < 0 || !mark[found[2]]) return false;
    for (int j = 0; j < k; ++j) if (mark[j]) a.rec[a.n++] = static_cast<short>(j);
    a.hand = found[2];
    return true;
}
void ArmsApply(unsigned char* S) {
    AcquireSRWLockShared(&g_armsLock);
    const ArmsAsk w = g_armsAsk;
    ReleaseSRWLockShared(&g_armsLock);
    if (w.until <= GetTickCount64() || !g_armsUse.try_lock()) return;
    __try {
        const int k = *reinterpret_cast<int*>(S + 0x1D8), bones = *reinterpret_cast<int*>(S + 0x1D4);
        unsigned char *base = *reinterpret_cast<unsigned char**>(S), *g0 = *reinterpret_cast<unsigned char**>(S + 24);
        ArmsList& a = g_armsList;
        if (base && g0 && k > 0 && k <= kMax) {
            if (a.s != S || a.g0 != g0 || a.k != k || a.bones != bones) ArmsFind(S, g0, k, bones);
            if (a.hand >= 0) {
                unsigned char* obj = base + 48 * static_cast<std::size_t>(k) + 48;
                float pivot[3];
                std::memcpy(pivot, obj + 48 * static_cast<std::size_t>(a.hand) + 16, 12);
                for (int i = 0; i < a.n; ++i) {
                    float* o = reinterpret_cast<float*>(obj + 48 * static_cast<std::size_t>(a.rec[i]));
                    const float d[3] = {o[4] - pivot[0], o[5] - pivot[1], o[6] - pivot[2]};
                    float e[3];
                    Turned(w.q, d, e), Times(w.q, o, o);
                    o[4] = pivot[0] + e[0] + w.move[0], o[5] = pivot[1] + e[1] + w.move[1], o[6] = pivot[2] + e[2] + w.move[2];
                }
                for (int i = 0; i < 2; ++i) {
                    const float* o = reinterpret_cast<const float*>(obj + 48 * static_cast<std::size_t>(a.top[i]));
                    const float* p = reinterpret_cast<const float*>(obj + 48 * static_cast<std::size_t>(a.up[i]));
                    float* l = reinterpret_cast<float*>(base + 48 * static_cast<std::size_t>(a.top[i]));
                    const float back[4] = {-p[0], -p[1], -p[2], p[3]}, d[3] = {o[4] - p[4], o[5] - p[5], o[6] - p[6]};
                    float e[3];
                    if (!(p[8] > 0.01f && p[9] > 0.01f && p[10] > 0.01f)) continue;
                    Turned(back, d, e), Times(back, o, l);
                    l[4] = e[0] / p[8], l[5] = e[1] / p[9], l[6] = e[2] / p[10];
                }
                g_armsMoved.fetch_add(1, std::memory_order_relaxed);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_armsSkel = nullptr;
    }
    g_armsUse.unlock();
}
long long __fastcall ArmsPass(long long* a1, long long a2, long long a3) {
    const long long r = g_armsWriter(a1, a2, a3);
    unsigned char* S = reinterpret_cast<unsigned char*>(a1);
    if (S && S == g_armsSkel.load(std::memory_order_relaxed)) ArmsApply(S);
    return r;
}
}
bool ArmsInstall(unsigned char* base, unsigned long long size) {
    static int state = 0;
    if (state) return state > 0;
    state = -1;
    static constexpr unsigned kCalls[4] = {0x00329761u, 0x02BB4564u, 0x048AB436u, 0x04DA56C3u};
    if (!base || size < kWriterRva + 32u) return false;
    for (const unsigned at : kCalls) {
        int r = 0;
        std::memcpy(&r, base + at + 1, 4);
        if (base[at] != 0xE8 || at + 5u + static_cast<unsigned>(r) != kWriterRva || (at + 1) % 64 > 60) return false;
    }
    unsigned char* cave = nullptr;
    for (unsigned long long off = (size + 0xFFFF) & ~0xFFFFull; off < 0x60000000ull && !cave; off += 0x10000)
        cave = static_cast<unsigned char*>(VirtualAlloc(base + off, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!cave) return false;
    static constexpr unsigned char kJump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    const auto to = reinterpret_cast<unsigned long long>(&ArmsPass);
    std::memcpy(cave, kJump, 6), std::memcpy(cave + 6, &to, 8);
    DWORD old = 0;
    if (!VirtualProtect(cave, 0x1000, PAGE_EXECUTE_READ, &old)) return false;
    FlushInstructionCache(GetCurrentProcess(), cave, 16);
    g_armsWriter = reinterpret_cast<WriterFn>(base + kWriterRva);
    for (const unsigned at : kCalls) {
        unsigned char* site = base + at + 1;
        if (!VirtualProtect(site, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
        *reinterpret_cast<volatile int*>(site) = static_cast<int>(cave - (site + 4));
        VirtualProtect(site, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site - 1, 5);
    }
    state = 1;
    return true;
}
void ArmsSet(void* skel, const float* move, const float* turn, unsigned long long until) {
    if (!skel || !until) { g_armsSkel = nullptr; return; }
    const float n = std::sqrt(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2]), s = n > 1e-6f ? std::sin(n * 0.5f) / n : 0.5f;
    AcquireSRWLockExclusive(&g_armsLock);
    g_armsAsk = {{move[0], move[1], move[2]}, {turn[0] * s, turn[1] * s, turn[2] * s, std::cos(n * 0.5f)}, until};
    ReleaseSRWLockExclusive(&g_armsLock);
    g_armsSkel = static_cast<unsigned char*>(skel);
}
unsigned ArmsMoved() { return g_armsMoved.load(); }
}
