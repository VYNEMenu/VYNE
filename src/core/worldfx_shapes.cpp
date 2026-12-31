#include "worldfx.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <thread>

namespace shvi::worldfx {
namespace {
constexpr float kFar = 0.09f, kTau = 6.2831853f, kPi = 3.1415927f;
using P2 = std::array<float, 2>;
using P3 = std::array<float, 3>;
using P4 = std::array<float, 4>;

struct Dice {
    std::uint32_t v;
    float next() { v ^= v << 13, v ^= v >> 17, v ^= v << 5; return static_cast<float>(v >> 8) / 16777216.0f; }
    float between(float a, float b) { return a + (b - a) * next(); }
};
float AtCorner(int x, int y, int z, int many, std::uint32_t seed) {
    const auto in = [&](int v) { const int m = v % many; return static_cast<std::uint32_t>(m < 0 ? m + many : m); };
    std::uint32_t h = in(x) * 0x8da6b343u ^ in(y) * 0xd8163841u ^ in(z) * 0xcb1ab31fu ^ seed * 0x165667b1u;
    h = (h ^ h >> 15) * 0x2c1b3c6du, h = (h ^ h >> 12) * 0x297a2d39u;
    return static_cast<float>((h ^ h >> 15) >> 8) / 16777216.0f;
}
float Hills(const P3& p, int many, std::uint32_t seed) {
    int i[3]; float f[3];
    for (int k = 0; k < 3; ++k) { const float q = p[k] * static_cast<float>(many), w = std::floor(q); i[k] = static_cast<int>(w); const float v = q - w; f[k] = v * v * (3.0f - 2.0f * v); }
    const auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    const auto line = [&](int y, int z) { return mix(AtCorner(i[0], i[1] + y, i[2] + z, many, seed), AtCorner(i[0] + 1, i[1] + y, i[2] + z, many, seed), f[0]); };
    return mix(mix(line(0, 0), line(1, 0), f[1]), mix(line(0, 1), line(1, 1), f[1]), f[2]);
}
float Hilly(const P3& p, int many, std::uint32_t seed) {
    float v = 0, much = 1;
    for (int k = 0; k < 3; ++k, much *= 0.5f) v += Hills(p, many << k, seed + static_cast<std::uint32_t>(k)) * much;
    return std::clamp((v / 1.75f - 0.5f) * 1.7f + 0.5f, 0.0f, 1.0f);
}
struct Bit { P2 a, b, wide, order; };

void Branch(std::vector<Bit>& bits, Dice& d, P2 from, float way, float length, float wide, float order, float pace, int deep) {
    const int pieces = std::max(3, static_cast<int>(std::ceil(length / 0.012f)));
    P2 at = from; const float home = way;
    for (int k = 0; k < pieces; ++k) {
        const float t0 = static_cast<float>(k) / static_cast<float>(pieces), t1 = static_cast<float>(k + 1) / static_cast<float>(pieces);
        way += d.between(-0.55f, 0.55f), way += (home - way) * 0.35f;
        const float step = length / static_cast<float>(pieces) * d.between(0.7f, 1.3f);
        const P2 to{at[0] + std::cos(way) * step, at[1] + std::sin(way) * step};
        bits.push_back({at, to, {wide * std::pow(1.0f - t0, 0.7f), wide * std::pow(1.0f - t1, 0.7f)}, {std::min(1.0f, order + t0 * length * pace), std::min(1.0f, order + t1 * length * pace)}});
        if (deep > 0 && d.next() < 0.13f) {
            const float side = d.next() < 0.5f ? -1.0f : 1.0f, turn = d.between(0.5f, 1.15f), part = d.between(0.3f, 0.7f);
            Branch(bits, d, to, home + side * turn, length * (1.0f - t1) * part, wide * std::pow(1.0f - t1, 0.7f) * 0.6f, order + t1 * length * pace, pace, deep - 1);
        }
        at = to;
    }
}
std::vector<Bit> Along(std::uint32_t seed) {
    Dice d{seed}; std::vector<Bit> bits;
    constexpr int N = 96;
    const auto u_ = [](int k) { return static_cast<float>(k) / static_cast<float>(N); };
    const auto p = [&](int k) {
        const float u = u_(k), hold = std::pow(std::max(0.0f, std::sin(kPi * u)), 0.6f);
        const float off = (Hills({u, 0.3f, 0.7f}, 5, seed) - 0.5f) * 0.20f + (Hills({u, 0.1f, 0.2f}, 17, seed) - 0.5f) * 0.055f + (Hills({u, 0.6f, 0.9f}, 48, seed) - 0.5f) * 0.020f;
        return P2{u, 0.5f + off * hold};
    };
    const auto w = [&](int k) { const float u = u_(k); return 0.016f + (Hills({u, 0.8f, 0.1f}, 9, seed) - 0.45f) * 0.020f * std::sin(kPi * u); };
    for (int k = 0; k < N; ++k) {
        const float t0 = u_(k), t1 = u_(k + 1);
        bits.push_back({p(k), p(k + 1), {w(k), w(k + 1)}, {t0 * 0.8f, t1 * 0.8f}});
        if (k > 4 && k + 4 < N && d.next() < 0.24f) {
            const float side = d.next() < 0.5f ? -1.0f : 1.0f, turn = d.between(0.45f, 1.25f), length = d.between(0.07f, 0.30f), wide = w(k) * d.between(0.35f, 0.65f);
            Branch(bits, d, p(k), side * turn, length, wide, t0 * 0.8f, 0.8f, 2);
        }
    }
    return bits;
}
std::vector<Bit> Struck(std::uint32_t seed) {
    Dice d{seed}; std::vector<Bit> bits;
    constexpr int kRays = 13; float ways[kRays];
    for (int k = 0; k < kRays; ++k) ways[k] = (static_cast<float>(k) + d.between(-0.32f, 0.32f)) / static_cast<float>(kRays) * kTau;
    for (const float way : ways) {
        const float length = d.between(0.30f, 0.47f), wide = d.between(0.009f, 0.017f);
        Branch(bits, d, {0.5f + std::cos(way) * 0.01f, 0.5f + std::sin(way) * 0.01f}, way, length, wide, 0.0f, 1.9f, 3);
    }
    constexpr float kRing[4][2] = {{0.085f, 0.85f}, {0.16f, 0.65f}, {0.25f, 0.45f}, {0.34f, 0.25f}};
    for (const auto& ring : kRing) for (int k = 0; k < kRays; ++k) {
        if (d.next() > ring[1]) continue;
        const float radius = ring[0], from = ways[k], to = ways[(k + 1) % kRays] + (k + 1 == kRays ? kTau : 0.0f), r0 = radius * d.between(0.85f, 1.15f), r1 = radius * d.between(0.85f, 1.15f);
        P2 last{};
        for (int i = 0; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8.0f, g = from + (to - from) * t, r = r0 + (r1 - r0) * t + d.between(-0.006f, 0.006f);
            const P2 q{0.5f + std::cos(g) * r, 0.5f + std::sin(g) * r};
            const float wide = 0.006f * (1.2f - radius * 2.0f), order = radius * 1.9f;
            if (i) bits.push_back({last, q, {wide, wide}, {order, order}});
            last = q;
        }
    }
    return bits;
}
std::vector<P4> Painted(const std::vector<Bit>& bits, std::uint32_t seed) {
    constexpr int side = static_cast<int>(kSide); constexpr float fs = static_cast<float>(kSide);
    std::vector<P4> out(static_cast<std::size_t>(side) * side, P4{kFar, 0.0f, 1.0f, 0.0f});
    std::vector<float> best(out.size(), kFar);
    for (const Bit& s : bits) {
        const auto edge = [&](float v, float by) { return static_cast<int>(std::clamp((v + by) * fs, 0.0f, fs - 1.0f)); };
        const int x0 = edge(std::min(s.a[0], s.b[0]), -kFar), x1 = edge(std::max(s.a[0], s.b[0]), kFar), y0 = edge(std::min(s.a[1], s.b[1]), -kFar), y1 = edge(std::max(s.a[1], s.b[1]), kFar);
        const float dx = s.b[0] - s.a[0], dy = s.b[1] - s.a[1], all = std::max(dx * dx + dy * dy, 1e-12f);
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const float px = (static_cast<float>(x) + 0.5f) / fs - s.a[0], py = (static_cast<float>(y) + 0.5f) / fs - s.a[1];
            const float t = std::clamp((px * dx + py * dy) / all, 0.0f, 1.0f), ex = px - dx * t, ey = py - dy * t, away = std::sqrt(ex * ex + ey * ey), wide = s.wide[0] + (s.wide[1] - s.wide[0]) * t;
            const std::size_t i = static_cast<std::size_t>(y) * side + static_cast<std::size_t>(x);
            if (away - wide < best[i]) best[i] = away - wide, out[i] = {away, wide, s.order[0] + (s.order[1] - s.order[0]) * t, 0.0f};
        }
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        const P3 p{static_cast<float>(i % side) / fs, static_cast<float>(i / side) / fs, 0.37f};
        const float coarse = Hills(p, 60, seed), fine = Hills(p, 170, seed + 9);
        out[i][0] = std::max(0.0f, out[i][0] + ((coarse - 0.5f) * 0.9f + (fine - 0.5f) * 0.45f) * std::min(out[i][1], 0.012f));
        out[i][3] = coarse * 0.6f + fine * 0.4f;
    }
    return out;
}
std::uint16_t Half(float v) {
    std::uint32_t u; std::memcpy(&u, &v, 4);
    const int e = static_cast<int>(u >> 23 & 255) - 112;
    if (v <= 0.0f || e < -10) return 0;
    const std::uint32_t m = (u & 0x7FFFFFu) | 0x800000u;
    if (e <= 0) return static_cast<std::uint16_t>((m + (1u << (13 - e))) >> (14 - e));
    return static_cast<std::uint16_t>((static_cast<std::uint32_t>(e) << 10) + (((u & 0x7FFFFFu) + 0x1000u) >> 13));
}
}

void MakeShapes(std::vector<std::uint16_t>& out) {
    std::vector<P4> level[kSlices];
    {
        std::thread run[kSlices];
        for (std::uint32_t k = 0; k < kSlices; ++k) run[k] = std::thread([&level, k] {
            constexpr std::uint32_t kSeed[4] = {0x51ab3c1du, 0x9e3779b9u, 0x12345677u, 0x0badf00du};
            level[k] = Painted(k < 2 ? Along(kSeed[k]) : Struck(kSeed[k]), 40 + k);
        });
        for (auto& t : run) t.join();
    }
    out.clear(), out.reserve(static_cast<std::size_t>(kSide) * kSide * kSlices * 6 + static_cast<std::size_t>(kCube) * kCube * kCube * 4);
    std::size_t side = kSide;
    for (std::uint32_t mip = 0; mip < kMips; ++mip, side /= 2) for (auto& s : level) {
        for (const P4& t : s) for (const float v : t) out.push_back(Half(v));
        std::vector<P4> next(side / 2 * (side / 2));
        for (std::size_t y = 0; y < side / 2; ++y) for (std::size_t x = 0; x < side / 2; ++x) for (int c = 0; c < 4; ++c)
            next[y * (side / 2) + x][c] = (s[y * 2 * side + x * 2][c] + s[y * 2 * side + x * 2 + 1][c] + s[(y * 2 + 1) * side + x * 2][c] + s[(y * 2 + 1) * side + x * 2 + 1][c]) / 4.0f;
        s.swap(next);
    }
    for (std::uint32_t z = 0; z < kCube; ++z) for (std::uint32_t y = 0; y < kCube; ++y) for (std::uint32_t x = 0; x < kCube; ++x) {
        const P3 p{static_cast<float>(x) / kCube, static_cast<float>(y) / kCube, static_cast<float>(z) / kCube};
        out.push_back(Half(Hilly(p, 4, 3))), out.push_back(Half(Hilly(p, 8, 71))), out.push_back(0), out.push_back(0);
    }
}
}
