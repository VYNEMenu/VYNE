#include "trainer_mesh.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
namespace pedmesh {
namespace {
unsigned long long Ms() { return static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
using u64 = unsigned long long; using u32 = std::uint32_t; using u16 = std::uint16_t; using u8 = std::uint8_t;
std::atomic<ReadFn> g_read{nullptr};
bool Rd(void* d, u64 s, std::size_t n) { const ReadFn f = g_read.load(); return f && s > 0x10000 && s < 0x7FFFFFFFFFFFull && f(d, s, n); }
template <class T> T Get(u64 a) { T v{}; return Rd(&v, a, sizeof(T)) ? v : T{}; }
template <class T> T At(const u8* p, std::size_t o) { T v; std::memcpy(&v, p + o, sizeof(T)); return v; }
bool Ptr(u64 p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull && !(p & 7); }

struct Vert { float p[3]; u16 b[3]; float w[3]; };
struct Level { std::vector<Vert> v; std::vector<u16> t; };
struct Mesh { std::vector<u32> bones; Level lv[3]; };
struct Slot { u64 sign = 0; std::shared_ptr<const Mesh> mesh; bool busy = false; unsigned used = 0; int fails = 0; };
std::mutex g_mu; std::condition_variable g_cv;
std::unordered_map<u64, Slot> g_slots;
struct Job { u64 at, sign; std::shared_ptr<const ObjMesh> pic{}; float turn = 0; int size = 0, kind = 0; std::shared_ptr<ObjMesh> skin{}; u64 until = 0; };
std::deque<Job> g_jobs;
bool g_run = false, g_quit = false;
std::atomic<int> g_failed{0};
unsigned g_tick = 0;

std::string NameOf(u64 d) {
    char b[80] = {};
    const u64 p = Get<u64>(d + 168);
    if (!p) return {};
    for (int i = 0; i < 72; i += 8) { if (!Rd(b + i, p + i, 8)) return {}; if (std::memchr(b + i, 0, 8)) return b; }
    return {};
}
bool Drawable(u64 d) {
    u8 h[176]; if (!Ptr(d) || !Rd(h, d, sizeof(h))) return false;
    const float r = At<float>(h, 44);
    if (!(r > 0.001f && r < 20.0f) || !Ptr(At<u64>(h, 16)) || !Ptr(At<u64>(h, 80))) return false;
    for (int i = 0; i < 3; ++i) { const float a = At<float>(h, 48 + i * 4), b = At<float>(h, 64 + i * 4); if (!(std::fabs(a) < 50 && std::fabs(b) < 50 && a <= b)) return false; }
    return true;
}
u64 SignOf(u64 d, const std::string& n) { u64 h = 1469598103934665603ull; for (char c : n) h = (h ^ static_cast<u8>(c)) * 1099511628211ull; return h ^ (Get<u64>(d + 80) * 31) ^ Get<u64>(d + 16); }

struct Raw { std::vector<std::array<float, 3>> p; std::vector<std::array<u16, 8>> b; std::vector<std::array<u8, 8>> w; std::vector<u32> t; std::vector<std::array<float, 2>> uv; };
bool Geometry(u64 g, const std::vector<u16>& map, Raw& out, bool rigid = false) {
    const u64 vb = Get<u64>(g + 8); u8 f[320];
    if (!vb || !Rd(f, Get<u64>(vb + 64), sizeof(f))) return false;
    const u32 flags = At<u32>(f, 0x138), nv = flags >> 10;
    const u64 data = Get<u64>(vb + 24), len = static_cast<u64>(Get<u32>(vb + 8)) * Get<u16>(vb + 12);
    if (!(flags & 1) || !nv || nv > 200000 || !len || len > (64u << 20)) return false;
    struct Part { u32 at; int size, enc; };
    const auto part = [&](int s) { return Part{At<u32>(f, s * 4), f[0xD0 + s], f[0x104 + s]}; };
    const auto pull = [&](const Part& q, std::size_t each, std::vector<u8>& v) { if (q.at + static_cast<u64>(each) * nv > len) return false; v.resize(each * nv); return Rd(v.data(), data + q.at, v.size()); };
    const u32 base = static_cast<u32>(out.p.size());
    std::vector<u8> pos;
    if (const Part q = part(0); q.size == 12 && q.enc == 6) {
        if (!pull(q, 12, pos)) return false;
        for (u32 i = 0; i < nv; ++i) out.p.push_back({At<float>(pos.data(), i * 12), At<float>(pos.data(), i * 12 + 4), At<float>(pos.data(), i * 12 + 8)});
    } else if (q.size == 8 && q.enc == 16) {
        u8 h[128]; if (!Rd(h, data, sizeof(h)) || !pull(q, 8, pos)) return false;
        const u32 axes = At<u32>(h, 108);
        for (u32 i = 0; i < nv; ++i) {
            const u64 c = At<u64>(pos.data(), i * 8), n[3] = {c >> 8 & 0xFFFFFF, (c >> 32 & 0xFFFF) << 8 | (c & 0xFF), c >> 48};
            float p[3]; for (int k = 0; k < 3; ++k) p[k] = static_cast<float>(At<float>(h, 96 + k * 4) + static_cast<double>(At<float>(h, 112 + k * 4)) * static_cast<double>(n[k]));
            if (axes == 0) out.p.push_back({p[2], p[1], p[0]}); else if (axes == 1) out.p.push_back({p[1], p[2], p[0]}); else out.p.push_back({p[0], p[1], p[2]});
        }
    } else return false;
    for (u32 i = base; i < out.p.size(); ++i) for (float c : out.p[i]) if (!(std::fabs(c) < (rigid ? 600.0f : 20.0f))) return false;
    out.b.resize(base + nv, {}), out.w.resize(base + nv, {});
    if (rigid) {
        out.uv.resize(base + nv, {0.0f, 0.0f}); std::vector<u8> e;
        if (const Part q = part(3); q.size == 8 && q.enc == 0x10 && pull(q, 8, e)) for (u32 i = 0; i < nv; ++i) out.uv[base + i] = {At<float>(e.data(), i * 8), At<float>(e.data(), i * 8 + 4)};
        else if (q.size == 4 && q.enc == 0x26 && pull(q, 4, e)) for (u32 i = 0; i < nv; ++i) out.uv[base + i] = {At<short>(e.data(), i * 4) / 8192.0f, At<short>(e.data(), i * 4 + 2) / 8192.0f};
        for (u32 i = base; i < out.uv.size(); ++i) for (float& c : out.uv[i]) if (!(std::fabs(c) < 1e5f)) c = 0;
    }
    const auto bone = [&](u32 n) { return n < map.size() ? map[n] : u16(0); };
    std::vector<u8> a, c; bool skinned = rigid;
    if (rigid) {
    } else if (const Part q = part(20); q.size == 1 && q.enc == 62) {
        if (!pull(q, 1, a)) return false;
        for (u32 i = 0; i < nv; ++i) out.b[base + i][0] = bone(a[i]), out.w[base + i][0] = 255;
        skinned = true;
    } else for (int s = 0; s < 2; ++s) {
        const Part w = part(16 + s), n = part(20 + s);
        const bool wide = n.size == 16 && n.enc == 3;
        if (w.size != 4 || w.enc != 28 || !(wide || (n.size == 4 && n.enc == 30))) continue;
        if (!pull(w, 4, a) || !pull(n, wide ? 16 : 4, c)) return false;
        for (u32 i = 0; i < nv; ++i) for (int k = 0; k < 4; ++k)
            out.w[base + i][s * 4 + k] = a[i * 4 + k], out.b[base + i][s * 4 + k] = bone(wide ? At<u32>(c.data(), (i * 4 + k) * 4) & 0xFFFu : c[i * 4 + k]);
        skinned = true;
    }
    if (!skinned) return false;
    const u64 ib = Get<u64>(Get<u64>(g + 64)); const u64 il = static_cast<u64>(Get<u32>(ib + 8)) * Get<u16>(ib + 12);
    if (!ib || il < 12 || il > (16u << 20)) return false;
    std::vector<u8> x(il); if (!Rd(x.data(), Get<u64>(ib + 24), il)) return false;
    const u32 w0 = At<u32>(x.data(), 0), nc = w0 & (w0 & 0x40000000u ? 0xFFFFu : 0x7FFFFFFFu), nt = At<u32>(x.data(), 4), nr = At<u32>(x.data(), 8);
    const bool wide = !(w0 & 0x80000000u);
    if (!nc || nc > 4096 || !nt || nt > 65535 || !nr || nr > 65535) return false;
    const u64 ta = 12 + nc * 16ull, ra = ta + nt * 4ull;
    if (ra + static_cast<u64>(nr) * (wide ? 4 : 2) > il) return false;
    for (u32 k = 0; k < nc; ++k) {
        const u32 ct = At<u32>(x.data(), 12 + k * 16), st = At<u32>(x.data(), 16 + k * 16), own = (ct & 127) + 1, tris = (ct >> 7 & 255) + 1, r0 = st & 0xFFFF, t0 = st >> 16;
        if (r0 + own > nr || t0 + tris > nt) return false;
        for (u32 t = t0; t < t0 + tris; ++t) {
            const u32 w = At<u32>(x.data(), ta + t * 4);
            for (int q = 0; q < 3; ++q) {
                const u32 l = w >> (q * 7) & 127; if (l >= own) return false;
                const u32 v = wide ? At<u32>(x.data(), ra + (r0 + l) * 4) : At<u16>(x.data(), ra + (r0 + l) * 2);
                if (v >= nv) return false;
                out.t.push_back(base + v);
            }
        }
    }
    return true;
}
void Simplify(const Raw& r, float cell, Level& out) {
    struct Sum { double p[3] = {}; float n = 0; u16 b[10]; float w[10]; int c = 0; };
    std::unordered_map<u64, u32> at; std::vector<Sum> s; std::vector<u32> to(r.p.size());
    for (std::size_t i = 0; i < r.p.size(); ++i) {
        u64 k = 0; for (float c : r.p[i]) k = k << 21 | (static_cast<u64>(static_cast<long long>(std::floor(c / cell)) + 1000000) & 0x1FFFFF);
        const auto [it, fresh] = at.emplace(k, static_cast<u32>(s.size())); if (fresh) s.emplace_back();
        to[i] = it->second; Sum& q = s[it->second];
        for (int c = 0; c < 3; ++c) q.p[c] += r.p[i][c];
        q.n += 1;
        for (int c = 0; c < 8; ++c) if (r.w[i][c]) {
            int j = 0; while (j < q.c && q.b[j] != r.b[i][c]) ++j;
            if (j == q.c) { if (q.c == 10) continue; q.b[j] = r.b[i][c], q.w[j] = 0, ++q.c; }
            q.w[j] += r.w[i][c];
        }
    }
    if (s.empty() || s.size() > 60000) return;
    for (Sum& q : s) {
        Vert v{}; for (int c = 0; c < 3; ++c) v.p[c] = static_cast<float>(q.p[c] / q.n);
        float all = 0;
        for (int k = 0; k < 3; ++k) { int b = -1; for (int j = 0; j < q.c; ++j) if (q.w[j] > 0 && (b < 0 || q.w[j] > q.w[b])) b = j; if (b < 0) break; v.b[k] = q.b[b], v.w[k] = q.w[b], all += q.w[b], q.w[b] = 0; }
        if (all > 0) for (float& w : v.w) w /= all;
        out.v.push_back(v);
    }
    std::vector<std::array<u16, 3>> t;
    for (std::size_t i = 0; i + 2 < r.t.size(); i += 3) {
        std::array<u16, 3> q = {static_cast<u16>(to[r.t[i]]), static_cast<u16>(to[r.t[i + 1]]), static_cast<u16>(to[r.t[i + 2]])};
        if (q[0] == q[1] || q[1] == q[2] || q[0] == q[2]) continue;
        std::sort(q.begin(), q.end()); t.push_back(q);
    }
    std::sort(t.begin(), t.end()); t.erase(std::unique(t.begin(), t.end()), t.end());
    for (const auto& q : t) out.t.insert(out.t.end(), q.begin(), q.end());
}
std::shared_ptr<const Mesh> Load(u64 d) {
    u64 lod = 0; for (int o : {80, 88, 96, 104}) if (Ptr(lod = Get<u64>(d + o))) break;
    if (!Ptr(lod)) return nullptr;
    auto m = std::make_shared<Mesh>(); Raw raw;
    std::unordered_map<u32, u16> at;
    const u64 list = Get<u64>(lod); const int nm = Get<u16>(lod + 8);
    if (nm < 1 || nm > 64) return nullptr;
    for (int i = 0; i < nm; ++i) {
        const u64 mo = Get<u64>(list + 8ull * i), gl = Get<u64>(mo + 8), hp = Get<u64>(mo + 40); const int ng = Get<u16>(mo + 16), used = Get<u16>(mo + 20);
        if (ng < 1 || ng > 256 || used < 1 || used > 4096 || !hp) continue;
        std::vector<u32> h(used); if (!Rd(h.data(), hp, 4ull * used)) return nullptr;
        std::vector<u16> map(used);
        for (int k = 0; k < used; ++k) { const auto [it, fresh] = at.emplace(h[k], static_cast<u16>(m->bones.size())); if (fresh) m->bones.push_back(h[k]); map[k] = it->second; }
        for (int k = 0; k < ng; ++k) {
            const std::size_t np = raw.p.size(), nt = raw.t.size();
            if (!Geometry(Get<u64>(gl + 8ull * k), map, raw)) raw.p.resize(np), raw.b.resize(np), raw.w.resize(np), raw.t.resize(nt);
        }
    }
    if (raw.t.empty() || raw.p.size() > 400000) return nullptr;
    const float cell[3] = {0.022f, 0.04f, 0.075f};
    for (int i = 0; i < 3; ++i) Simplify(raw, cell[i], m->lv[i]);
    return m;
}
struct ObjSlot { u64 sign = 0; std::shared_ptr<const ObjMesh> mesh; bool busy = false, painted = false; int fails = 0; unsigned used = 0; };
std::unordered_map<u64, ObjSlot> g_objs; unsigned g_objTick = 0;
std::deque<std::pair<u64, std::vector<unsigned char>>> g_pics;
bool ObjDrawable(u64 d) {
    u8 h[176]; if (!Ptr(d) || !Rd(h, d, sizeof(h))) return false;
    const float r = At<float>(h, 44);
    if (!(r > 0.0005f && r < 900.0f)) return false;
    bool lod = false; for (int o : {80, 88, 96, 104}) lod = lod || Ptr(At<u64>(h, o));
    if (!lod) return false;
    for (int i = 0; i < 3; ++i) { const float a = At<float>(h, 48 + i * 4), b = At<float>(h, 64 + i * 4); if (!(std::fabs(a) < 900 && std::fabs(b) < 900 && a <= b)) return false; }
    return true;
}
void Weld(const std::vector<float>& p, const std::vector<u32>& t, const std::vector<u8>& tone, float cell, std::vector<float>& op, std::vector<u32>& ot, std::vector<u8>& otone, std::vector<u32>* src = nullptr) {
    if (src) src->clear();
    std::unordered_map<u64, u32> at; at.reserve(p.size() / 3); std::vector<u32> to(p.size() / 3); std::vector<float> sum, many;
    op.clear(), ot.clear(), otone.clear();
    for (std::size_t i = 0; i < to.size(); ++i) {
        u64 k = 0; for (int c = 0; c < 3; ++c) k = k << 21 | (static_cast<u64>(static_cast<long long>(std::floor(p[i * 3 + c] / cell + 0.5f)) + 1000000) & 0x1FFFFF);
        const auto [it, fresh] = at.emplace(k, static_cast<u32>(many.size())); if (fresh) sum.insert(sum.end(), 3, 0.0f), many.push_back(0);
        to[i] = it->second; for (int c = 0; c < 3; ++c) sum[to[i] * 3ull + c] += p[i * 3 + c]; many[to[i]] += 1;
    }
    op.resize(sum.size()); for (std::size_t i = 0; i < many.size(); ++i) for (int c = 0; c < 3; ++c) op[i * 3 + c] = sum[i * 3 + c] / many[i];
    for (std::size_t i = 0; i + 2 < t.size(); i += 3) { const u32 a = to[t[i]], b = to[t[i + 1]], c = to[t[i + 2]]; if (a != b && b != c && a != c) { ot.insert(ot.end(), {a, b, c}), otone.push_back(i / 3 < tone.size() ? tone[i / 3] : 0); if (src) src->push_back(static_cast<u32>(i / 3)); } }
}
void FaceNormal(const std::vector<float>& p, u32 a, u32 b, u32 c, float* n) {
    const float *A = &p[a * 3ull], *B = &p[b * 3ull], *C = &p[c * 3ull], u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]};
    n[0] = u[1] * v[2] - u[2] * v[1], n[1] = u[2] * v[0] - u[0] * v[2], n[2] = u[0] * v[1] - u[1] * v[0];
}
u64 g_skinSlots = 0; SkinFn g_skin = nullptr;
int MatOf(u64 d, int shader, ObjMesh& m, std::unordered_map<int, int>& known) {
    if (!g_skin || shader < 0) return -1;
    if (const auto it = known.find(shader); it != known.end()) return it->second;
    int& r = known[shader]; r = -1;
    const u64 group = Get<u64>(d + 16); if (!Ptr(group) || shader >= Get<u16>(group + 0x18) || m.mats.size() >= 64) return r;
    const u64 sh = Get<u64>(Get<u64>(group + 0x10) + 8ull * shader); if (!Ptr(sh)) return r;
    const u64 fx = Get<u64>(Get<u64>(sh)), names = Ptr(fx) ? Get<u64>(fx + 0x50) : 0, table = Get<u64>(sh + 0x10); if (!Ptr(names) || !Ptr(table)) return r;
    const int count = Get<u8>(fx + 1); int slot = -1;
    for (u32 want : {0xC8E8C282u, 0x346394EAu, 0xCE7B968Eu}) {
        for (int i = 0; i < 48 && slot < 0; ++i) { u8 e[16]; if (!Rd(e, names + 16ull * i, 16)) break; if (At<u32>(e, 0) == want && At<u16>(e, 8) < count) slot = At<u16>(e, 8); }
        if (slot >= 0) break;
    }
    if (slot < 0) return r;
    ObjMesh::Mat k; k.tex = Get<u64>(table + 8ull * slot); if (!k.tex) return r;
    const u32 pass = Get<u32>(sh + 0x3C) & 0xFF; k.cut = !(pass & 1) && (pass & 8), k.decal = !(pass & 1) && (pass & 4);
    m.mats.push_back(std::move(k)); return r = static_cast<int>(m.mats.size()) - 1;
}
u64 SkinHandle(u64 v) {
    u64 tex = v;
    if (v >> 63) { const u16 at = Get<u16>((v & 0x7FFFFFFFFFFFFFFFull) + 6); const u64 all = at ? Get<u64>(g_skinSlots) : 0; tex = Ptr(all) ? Get<u64>(all + 16ull * at) : 0; }
    return Ptr(tex) ? Get<u64>(tex + 0x18) : 0;
}
bool ObjSkins(ObjMesh& m) {
    bool all = true;
    for (auto& k : m.mats) {
        if (k.state) continue;
        const u64 h = SkinHandle(k.tex); if (!h) { all = false; continue; }
        constexpr int S = ObjMesh::kSkin; std::vector<u8> px(static_cast<std::size_t>(S) * S * 4);
        const unsigned r = g_skin(h, S, px.data());
        if (!r) { all = false; continue; }
        if (r != 1) { k.state = -1; continue; }
        std::size_t from = 0;
        for (int s = S; s > 1; s /= 2) {
            const std::size_t to = px.size(); px.resize(to + static_cast<std::size_t>(s / 2) * (s / 2) * 4);
            for (int y = 0; y < s / 2; ++y) for (int x = 0; x < s / 2; ++x) for (int c = 0; c < 4; ++c) { const std::size_t a = from + (static_cast<std::size_t>(y) * 2 * s + x * 2) * 4 + c; px[to + (static_cast<std::size_t>(y) * (s / 2) + x) * 4 + c] = static_cast<u8>((px[a] + px[a + 4] + px[a + s * 4ull] + px[a + s * 4ull + 4] + 2) / 4); }
            from = to;
        }
        k.px = std::move(px), k.state = 1;
    }
    return all;
}
void Texel(const ObjMesh::Mat& k, int level, float u, float v, float* o) {
    int s = ObjMesh::kSkin; std::size_t at = 0; for (int i = 0; i < level && s > 1; ++i) at += static_cast<std::size_t>(s) * s * 4, s /= 2;
    u = (u - std::floor(u)) * s - 0.5f, v = (v - std::floor(v)) * s - 0.5f; const int x = static_cast<int>(std::floor(u)), y = static_cast<int>(std::floor(v)); const float fx = u - x, fy = v - y;
    const auto px = [&](int a, int b) { return &k.px[at + (static_cast<std::size_t>((b + s) % s) * s + (a + s) % s) * 4]; }; const u8 *A = px(x, y), *B = px(x + 1, y), *C = px(x, y + 1), *D = px(x + 1, y + 1);
    for (int c = 0; c < 4; ++c) o[c] = ((A[c] * (1 - fx) + B[c] * fx) * (1 - fy) + (C[c] * (1 - fx) + D[c] * fx) * fy) / 255.0f;
}
std::shared_ptr<ObjMesh> ObjLoad(u64 d) {
    if (!ObjDrawable(d)) return nullptr;
    for (int o : {80, 88, 96, 104}) {
        const u64 lod = Get<u64>(d + o); if (!Ptr(lod)) continue;
        Raw raw; std::vector<u8> tone; const u64 list = Get<u64>(lod); const int nm = Get<u16>(lod + 8);
        if (nm < 1 || nm > 256) continue;
        auto m = std::make_shared<ObjMesh>(); std::unordered_map<int, int> known; std::vector<short> mat;
        for (int i = 0; i < nm; ++i) {
            const u64 mo = Get<u64>(list + 8ull * i), gl = Get<u64>(mo + 8), which = Get<u64>(mo + 0x20); const int ng = Get<u16>(mo + 16);
            if (!Ptr(mo) || ng < 1 || ng > 256) continue;
            for (int k = 0; k < ng; ++k) {
                const std::size_t np = raw.p.size(), nt = raw.t.size();
                if (!Geometry(Get<u64>(gl + 8ull * k), {}, raw, true)) raw.p.resize(np), raw.b.resize(np), raw.w.resize(np), raw.uv.resize(np), raw.t.resize(nt);
                mat.resize(raw.t.size() / 3, static_cast<short>(raw.t.size() > nt && Ptr(which & ~7ull) ? MatOf(d, Get<u16>(which + 2ull * k), *m, known) : -1));
                tone.resize(raw.t.size() / 3, static_cast<u8>((i * 5 + k) % 6));
                if (raw.p.size() > 600000) return nullptr;
            }
        }
        if (raw.t.empty()) continue;
        std::vector<float> p; p.reserve(raw.p.size() * 3);
        for (int c = 0; c < 3; ++c) m->mn[c] = 1e9f, m->mx[c] = -1e9f;
        for (u32 v : raw.t) for (int c = 0; c < 3; ++c) m->mn[c] = std::min(m->mn[c], raw.p[v][c]), m->mx[c] = std::max(m->mx[c], raw.p[v][c]);
        for (const auto& v : raw.p) p.insert(p.end(), v.begin(), v.end());
        const float big = std::max({m->mx[0] - m->mn[0], m->mx[1] - m->mn[1], m->mx[2] - m->mn[2], 0.001f});
        float cell = big / 4000.0f;
        std::vector<u32> src; do Weld(p, raw.t, tone, cell, m->p, m->t, m->tone, &src), cell *= 1.7f; while (m->t.size() > 70000 * 3 && cell < big);
        if (m->t.empty()) continue;
        if (!m->mats.empty()) {
            m->mat.reserve(src.size()), m->uv.reserve(src.size() * 6);
            for (u32 s : src) { m->mat.push_back(mat[s]); for (int k = 0; k < 3; ++k) { const auto& q = raw.uv[raw.t[s * 3ull + k]]; m->uv.push_back(q[0]), m->uv.push_back(q[1]); } }
        }
        m->n.assign(m->p.size(), 0.0f);
        for (std::size_t i = 0; i + 2 < m->t.size(); i += 3) { float n[3]; FaceNormal(m->p, m->t[i], m->t[i + 1], m->t[i + 2], n); for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) m->n[m->t[i + k] * 3ull + c] += n[c]; }
        for (std::size_t i = 0; i + 2 < m->n.size(); i += 3) { const float l = std::sqrt(m->n[i] * m->n[i] + m->n[i + 1] * m->n[i + 1] + m->n[i + 2] * m->n[i + 2]); if (l > 1e-12f) for (int c = 0; c < 3; ++c) m->n[i + c] /= l; }
        std::vector<u8> none; cell = big / 2000.0f;
        do Weld(m->p, m->t, m->tone, cell, m->wp, m->wt, none), cell *= 1.5f; while (m->wt.size() > 4500 * 3 && cell < big);
        double volume = 0; std::unordered_map<u64, std::size_t> at; std::size_t open = 0;
        for (std::size_t i = 0; i + 2 < m->wt.size(); i += 3) {
            float n[3]; FaceNormal(m->wp, m->wt[i], m->wt[i + 1], m->wt[i + 2], n);
            const float *q = &m->wp[m->wt[i] * 3ull]; volume += (double(q[0]) - m->mn[0]) * n[0] + (double(q[1]) - m->mn[1]) * n[1] + (double(q[2]) - m->mn[2]) * n[2];
            m->wn.insert(m->wn.end(), n, n + 3);
            for (int k = 0; k < 3; ++k) {
                const u32 a = m->wt[i + k], b = m->wt[i + (k + 1) % 3]; const u64 key = static_cast<u64>(std::min(a, b)) << 32 | std::max(a, b);
                const auto [it, fresh] = at.emplace(key, m->we.size()); if (fresh) m->we.push_back({a, b, static_cast<int>(i / 3), -1}); else if (m->we[it->second].g < 0) m->we[it->second].g = static_cast<int>(i / 3);
            }
        }
        for (const auto& e : m->we) open += e.g < 0;
        m->closed = open * 12 < m->we.size() && volume != 0;
        if (volume < 0) for (float& x : m->wn) x = -x;
        return m;
    }
    return nullptr;
}
void ObjDraw(const ObjMesh& m, float turn, int size, std::vector<unsigned char>& out) {
    const int S = size * 2; static std::vector<float> z, c; z.assign(static_cast<std::size_t>(S) * S, 1e30f), c.assign(static_cast<std::size_t>(S) * S * 3, -1.0f);
    const float cy = std::cos(turn), sy = std::sin(turn), cp = std::cos(0.42f), sp = std::sin(0.42f);
    const float mid[3] = {(m.mn[0] + m.mx[0]) * 0.5f, (m.mn[1] + m.mx[1]) * 0.5f, (m.mn[2] + m.mx[2]) * 0.5f};
    float round = 0.0f, high = (m.mx[2] - m.mn[2]) * 0.5f;
    for (std::size_t i = 0; i + 2 < m.p.size(); i += 3) { const float x = m.p[i] - mid[0], y = m.p[i + 1] - mid[1]; round = std::max(round, x * x + y * y); }
    round = std::sqrt(round); const float scale = 0.47f * static_cast<float>(S) / std::max({round, high * cp + round * sp, 0.0001f});
    struct P { float x, y, d, n[3]; }; static std::vector<P> v; v.resize(m.p.size() / 3);
    for (std::size_t i = 0; i < v.size(); ++i) {
        const float *q = &m.p[i * 3], *n = &m.n[i * 3], x = q[0] - mid[0], y = q[1] - mid[1], h = q[2] - mid[2], rx = x * cy - y * sy, ry = x * sy + y * cy;
        v[i] = {static_cast<float>(S) * 0.5f + rx * scale, static_cast<float>(S) * 0.5f - (h * cp + ry * sp) * scale, ry * cp - h * sp, {n[0] * cy - n[1] * sy, n[0] * sy + n[1] * cy, n[2]}};
    }
    for (std::size_t i = 0; i + 2 < m.t.size(); i += 3) {
        const P &A = v[m.t[i]], &B = v[m.t[i + 1]], &C = v[m.t[i + 2]];
        const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x); if (std::fabs(area) < 1e-6f) continue;
        float f[3]; FaceNormal(m.p, m.t[i], m.t[i + 1], m.t[i + 2], f); const float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); if (l < 1e-14f) continue;
        const float fn[3] = {(f[0] * cy - f[1] * sy) / l, (f[0] * sy + f[1] * cy) / l, f[2] / l};
        float light[3]; const std::size_t T = i / 3; const ObjMesh::Mat* skin = T < m.mat.size() && m.mat[T] >= 0 && m.mats[m.mat[T]].state == 1 ? &m.mats[m.mat[T]] : nullptr;
        const float* uv = skin ? &m.uv[T * 6] : nullptr; int level = 0;
        if (skin) { const float ua = std::fabs((uv[2] - uv[0]) * (uv[5] - uv[1]) - (uv[3] - uv[1]) * (uv[4] - uv[0])) * ObjMesh::kSkin * ObjMesh::kSkin; level = std::clamp(static_cast<int>(0.5f * std::log2(std::max(ua, 1e-6f) / std::fabs(area)) + 0.5f), 0, 7); }
        for (int k = 0; k < 3; ++k) {
            const P& q = v[m.t[i + k]]; float n[3]; const bool soft = q.n[0] * fn[0] + q.n[1] * fn[1] + q.n[2] * fn[2] > 0.72f;
            for (int a = 0; a < 3; ++a) n[a] = soft ? q.n[a] : fn[a];
            if (n[1] * cp - n[2] * sp > 0) for (float& a : n) a = -a;
            const float key = std::max(0.0f, n[0] * -0.46f + n[1] * -0.55f + n[2] * 0.70f), fill = std::max(0.0f, n[0] * 0.75f + n[1] * -0.60f + n[2] * 0.20f);
            light[k] = (0.20f + 0.14f * (n[2] * 0.5f + 0.5f) + 0.62f * key + 0.16f * fill + 0.20f * std::pow(key, 18.0f)) * (skin ? 1.12f : 1.0f - 0.055f * static_cast<float>(m.tone[i / 3]));
        }
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({A.x, B.x, C.x})))), x1 = std::min(S - 1, static_cast<int>(std::ceil(std::max({A.x, B.x, C.x})))), y0 = std::max(0, static_cast<int>(std::floor(std::min({A.y, B.y, C.y})))), y1 = std::min(S - 1, static_cast<int>(std::ceil(std::max({A.y, B.y, C.y}))));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float b = ((px - A.x) * (C.y - A.y) - (py - A.y) * (C.x - A.x)) / area, g = ((B.x - A.x) * (py - A.y) - (B.y - A.y) * (px - A.x)) / area, a = 1.0f - b - g;
            if (a < -0.0005f || b < -0.0005f || g < -0.0005f) continue;
            const float d = a * A.d + b * B.d + g * C.d - (skin && skin->decal ? 0.004f * round : 0.0f); const std::size_t at = static_cast<std::size_t>(y) * S + x;
            if (!(d < z[at])) continue;
            float k[4] = {246 / 255.0f, 240 / 255.0f, 232 / 255.0f, 1.0f};
            if (skin) { Texel(*skin, level, a * uv[0] + b * uv[2] + g * uv[4], a * uv[1] + b * uv[3] + g * uv[5], k); if ((skin->cut || skin->decal) && k[3] < 0.4f) continue; }
            const float li = a * light[0] + b * light[1] + g * light[2]; z[at] = d; for (int q = 0; q < 3; ++q) c[at * 3 + q] = std::min(1.0f, k[q] * li);
        }
    }
    out.assign(static_cast<std::size_t>(size) * size * 4, 0);
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
        float s[3] = {}; int n = 0;
        for (int k = 0; k < 4; ++k) { const float* q = &c[(static_cast<std::size_t>(y * 2 + (k >> 1)) * S + x * 2 + (k & 1)) * 3]; if (q[0] >= 0) s[0] += q[0], s[1] += q[1], s[2] += q[2], ++n; }
        if (!n) continue;
        unsigned char* o = &out[(static_cast<std::size_t>(y) * size + x) * 4]; for (int q = 0; q < 3; ++q) o[q] = static_cast<u8>(255.0f * std::min(1.0f, s[q] / static_cast<float>(n)));
        o[3] = static_cast<u8>(n * 255 / 4);
    }
}
void Work() {
    for (;;) {
        Job j;
        { std::unique_lock<std::mutex> l(g_mu); g_cv.wait(l, [] { return g_quit || !g_jobs.empty(); }); if (g_quit) { g_run = false; g_cv.notify_all(); return; } j = g_jobs.front(); g_jobs.pop_front(); }
        if (j.kind == 2) {
            std::vector<unsigned char> px;
            try { ObjDraw(*j.pic, j.turn, j.size, px); } catch (...) { px.clear(); }
            std::lock_guard<std::mutex> l(g_mu); g_pics.emplace_back(j.at, std::move(px)); if (g_pics.size() > 200) g_pics.pop_front();
            continue;
        }
        if (j.kind == 3) {
            bool all = false; try { all = ObjSkins(*j.skin); } catch (...) { all = true; }
            if (!all && Ms() < j.until && Get<u64>(j.at + 80) == j.sign) {
                bool alone; { std::lock_guard<std::mutex> l(g_mu); g_jobs.push_back(j); alone = std::all_of(g_jobs.begin(), g_jobs.end(), [](const Job& q) { return q.kind == 3; }); }
                if (alone) std::this_thread::sleep_for(std::chrono::milliseconds(8));
                continue;
            }
            std::lock_guard<std::mutex> l(g_mu);
            if (const auto it = g_objs.find(j.at); it != g_objs.end() && it->second.sign == j.sign) it->second.mesh = j.skin, it->second.painted = true, it->second.busy = false;
            continue;
        }
        if (j.kind == 1) {
            std::shared_ptr<ObjMesh> o;
            try { o = ObjLoad(j.at); } catch (...) {}
            if (o && Get<u64>(j.at + 80) != j.sign) o.reset();
            std::lock_guard<std::mutex> l(g_mu);
            if (const auto it = g_objs.find(j.at); it != g_objs.end() && it->second.sign == j.sign) { it->second.busy = false, it->second.mesh = o, it->second.painted = !o || o->mats.empty(); if (!o) ++it->second.fails; else if (!o->mats.empty()) it->second.busy = true, g_jobs.push_back(Job{j.at, j.sign, nullptr, 0, 0, 3, std::make_shared<ObjMesh>(*o), Ms() + 1500}); }
            continue;
        }
        std::shared_ptr<const Mesh> m;
        try { m = Load(j.at); } catch (...) {}
        if (m && SignOf(j.at, NameOf(j.at)) != j.sign) m.reset();
        std::lock_guard<std::mutex> l(g_mu);
        if (const auto it = g_slots.find(j.at); it != g_slots.end() && it->second.sign == j.sign) { it->second.busy = false, it->second.mesh = m; if (!m) ++it->second.fails, ++g_failed; }
    }
}
struct Mat { float m[12]; };
Mat Mul(const Mat& a, const Mat& b) {
    Mat r;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) r.m[i * 4 + j] = a.m[i * 4] * b.m[j] + a.m[i * 4 + 1] * b.m[4 + j] + a.m[i * 4 + 2] * b.m[8 + j] + (j == 3 ? a.m[i * 4 + 3] : 0.0f);
    return r;
}
Mat Of(const float* q, const float* p) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    return {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), p[0], 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), p[1], 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), p[2]}};
}
Mat Inv(const Mat& a) {
    Mat r;
    for (int i = 0; i < 3; ++i) { for (int j = 0; j < 3; ++j) r.m[i * 4 + j] = a.m[j * 4 + i]; r.m[i * 4 + 3] = -(a.m[i] * a.m[3] + a.m[4 + i] * a.m[7] + a.m[8 + i] * a.m[11]); }
    return r;
}
struct Rig { u64 sign = 0; int k = 0; std::vector<short> parent, slot; std::vector<Mat> local, inv; std::unordered_map<u32, int> at; };
struct Head { u64 base = 0, sign = 0; int groups = 0, first = 0, bones = 0, k = 0; u64 g[64] = {}; };
bool ReadHead(u64 S, Head& h) {
    u8 b[0x1E0]; if (!Rd(b, S, sizeof(b))) return false;
    h.base = At<u64>(b, 0), h.groups = At<int>(b, 0x14), h.first = At<int>(b, 0x1D0), h.bones = At<int>(b, 0x1D4), h.k = At<int>(b, 0x1D8);
    if (!Ptr(h.base) || h.groups < 1 || h.groups > 47 || h.bones < 1 || h.bones > 8192 || h.first < 1 || h.first > h.bones || h.k < 1 || h.k > 8192) return false;
    h.sign = h.base * 31 + static_cast<u64>(h.bones) * 1000003 + static_cast<u64>(h.k);
    for (int i = 0; i < h.groups; ++i) h.g[i] = At<u64>(b, 0x18 + 8 * i), h.sign = (h.sign ^ h.g[i]) * 1099511628211ull;
    return true;
}
bool BuildRig(u64 S, const Head& h, Rig& r) {
    r = Rig{}; r.k = h.k;
    r.parent.resize(h.bones), r.slot.resize(h.bones);
    if (!Rd(r.slot.data(), h.base + 96ull * h.k + 48, 2ull * h.bones) || !Rd(r.parent.data(), Get<u64>(h.g[0] + 64), 2ull * h.first)) return false;
    if (h.bones > h.first && !Rd(r.parent.data() + h.first, Get<u64>(S + 0x198), 2ull * (h.bones - h.first))) return false;
    std::vector<u8> defs(80ull * h.bones); int n = 0;
    for (int i = 0; i < h.groups; ++i) { const int c = Get<u16>(h.g[i] + 108); if (c < 1 || n + c > h.bones || !Rd(defs.data() + 80ull * n, Get<u64>(h.g[i] + 40), 80ull * c)) return false; n += c; }
    if (n != h.bones) return false;
    std::vector<Mat> bind(h.bones); r.local.resize(h.bones), r.inv.resize(h.bones);
    for (int b = 0; b < h.bones; ++b) {
        const float* d = reinterpret_cast<const float*>(defs.data() + 80ull * b);
        r.local[b] = Of(d, d + 4); const int p = r.parent[b];
        bind[b] = p >= 0 && p < b ? Mul(bind[p], r.local[b]) : r.local[b];
        r.inv[b] = Inv(bind[b]); r.at.emplace(At<u32>(defs.data(), 80ull * b + 28), b);
    }
    r.sign = h.sign;
    return true;
}
struct Person { std::vector<u64> parts; bool worn = false; Rig rig; unsigned used = 0; };
std::unordered_map<u64, Person> g_people;
std::vector<float> g_obj; std::vector<Mat> g_cur; std::vector<u8> g_have;
const Mat& Cur(const Rig& r, int b) {
    if (g_have[b]) return g_cur[b];
    const int j = r.slot[b], p = r.parent[b];
    if (j >= 0 && j < r.k) { const float* o = &g_obj[12ull * j]; g_cur[b] = Of(o, o + 4); }
    else g_cur[b] = p >= 0 && p < b ? Mul(Cur(r, p), r.local[b]) : r.local[b];
    g_have[b] = 1;
    return g_cur[b];
}
constexpr int kW = 1920, kH = 720, kStep = kW / 64;
std::vector<u64> g_bits(static_cast<std::size_t>(kStep) * kH); int g_lo = kH, g_hi = -1;
void Tri(const float* a, const float* b, const float* c) {
    const float top = std::min({a[1], b[1], c[1]}), bot = std::max({a[1], b[1], c[1]});
    const int y0 = std::max(0, static_cast<int>(std::ceil(top - 0.5f))), y1 = std::min(kH - 1, static_cast<int>(std::floor(bot - 0.5f)));
    if (y0 > y1) return;
    g_lo = std::min(g_lo, y0), g_hi = std::max(g_hi, y1);
    const float* e[4] = {a, b, c, a};
    for (int y = y0; y <= y1; ++y) {
        const float yc = static_cast<float>(y) + 0.5f; float l = 1e9f, r = -1e9f;
        for (int k = 0; k < 3; ++k) {
            const float *p = e[k], *q = e[k + 1];
            if ((p[1] > yc) == (q[1] > yc)) continue;
            const float x = p[0] + (q[0] - p[0]) * (yc - p[1]) / (q[1] - p[1]); l = std::min(l, x), r = std::max(r, x);
        }
        if (r < l || r < 0 || l >= kW) continue;
        const int i0 = std::max(0, static_cast<int>(l)), i1 = std::min(kW - 1, static_cast<int>(r));
        u64* w = &g_bits[static_cast<std::size_t>(y) * kStep]; const int a0 = i0 >> 6, a1 = i1 >> 6;
        const u64 m0 = ~0ull << (i0 & 63), m1 = ~0ull >> (63 - (i1 & 63));
        if (a0 == a1) w[a0] |= m0 & m1; else { w[a0] |= m0; for (int q = a0 + 1; q < a1; ++q) w[q] = ~0ull; w[a1] |= m1; }
    }
}
bool Skip(const std::string& n) {
    for (const char* s : {"teeth", "eyes", "eyecaps", "nipple", "invisible", "gore", "tattoo", "_fp."}) if (n.find(s) != std::string::npos) return true;
    return false;
}
}

void SetReader(ReadFn fn) { g_read = fn; }
static int PrepareAs(u64 ped, u64 S, bool animal) {
    ++g_tick;
    if (g_people.size() > 200) std::erase_if(g_people, [](const auto& p) { return g_tick - p.second.used > 2000; });
    Person& me = g_people[ped]; me.used = g_tick; me.parts.clear(); me.worn = false;
    const u64 wear = Get<u64>(Get<u64>(ped + 0x28) + 0x150); Head h;
    if (!Ptr(wear) || !Ptr(S) || !ReadHead(S, h) || h.bones < (animal ? 8 : 60)) return 0;
    if (me.rig.sign != h.sign && !BuildRig(S, h, me.rig)) return 0;
    std::vector<std::pair<u64, std::string>> want, plain;
    const u32 n = Get<u32>(wear + 0x28); const u64 list = Get<u64>(wear + 0x30);
    if (n && n <= 64 && Ptr(list)) for (u32 i = 0; i < n; ++i) for (int o : {0x30, 0x18, 0}) {
        const u64 d = Get<u64>(list + 0x50ull * i + o); if (!Drawable(d)) continue;
        std::string nm = NameOf(d); if (nm.size() < 5) continue;
        if (nm.find("_fp.") != std::string::npos) continue;
        want.emplace_back(d, std::move(nm)); break;
    }
    for (int o : {0x150, 0x158, 0x160}) if (const u64 d = Get<u64>(wear + o); Drawable(d)) plain.emplace_back(d, NameOf(d));
    std::lock_guard<std::mutex> l(g_mu);
    if (!g_run) { g_quit = false; g_run = true; std::thread(Work).detach(); }
    if (g_slots.size() > 900) std::erase_if(g_slots, [](const auto& s) { return !s.second.busy && g_tick - s.second.used > 3000; });
    const auto ask = [&](const std::vector<std::pair<u64, std::string>>& v, std::vector<u64>& ready) {
        bool all = true;
        for (const auto& [d, nm] : v) {
            if (Skip(nm)) continue;
            Slot& s = g_slots[d]; s.used = g_tick; const u64 sg = SignOf(d, nm);
            if (s.sign != sg) s = Slot{}, s.sign = sg, s.used = g_tick;
            if (s.mesh) { ready.push_back(d); continue; }
            if (s.fails >= 2) continue;
            all = false;
            if (!s.busy) { s.busy = true; g_jobs.push_back({d, sg}); }
        }
        return all && !ready.empty();
    };
    std::vector<u64> a, b;
    const auto has = [&](std::initializer_list<const char*> k) { return std::any_of(want.begin(), want.end(), [&](const auto& w) { return std::any_of(k.begin(), k.end(), [&](const char* s) { return w.second.find(s) != std::string::npos; }); }); };
    const bool whole = want.size() >= 5 && has({"head_"}) && has({"hand_", "glove"}) && has({"feet_", "shoes", "boots"});
    const bool wa = ask(want, a) && (whole || (animal && !want.empty())), wb = ask(plain, b);
    g_cv.notify_one();
    if (wa) { me.parts = std::move(a), me.worn = true; return 2; }
    if (wb) { me.parts = std::move(b); return 1; }
    return 0;
}
int Prepare(u64 ped, u64 S) { return PrepareAs(ped, S, false); }
int PrepareAnimal(u64 ped, u64 S) { return PrepareAs(ped, S, true); }
bool AddWorld(u64 ped, u64 S, const float ent[12], float dist, unsigned colour, std::vector<WorldVert>& out) {
    const auto it = g_people.find(ped); if (it == g_people.end() || it->second.parts.empty()) return false;
    Person& me = it->second; Head h;
    if (!ReadHead(S, h) || (h.sign != me.rig.sign && !BuildRig(S, h, me.rig))) return false;
    g_obj.resize(12ull * h.k), g_cur.resize(h.bones), g_have.assign(h.bones, 0);
    if (!Rd(g_obj.data(), h.base + 48ull * h.k + 48, 48ull * h.k)) return false;
    const Mat e = {{ent[0], ent[3], ent[6], 0, ent[1], ent[4], ent[7], 0, ent[2], ent[5], ent[8], 0}};
    std::vector<std::shared_ptr<const Mesh>> ms;
    { std::lock_guard<std::mutex> l(g_mu); for (u64 d : me.parts) if (const auto s = g_slots.find(d); s != g_slots.end() && s->second.mesh) ms.push_back(s->second.mesh); }
    static std::vector<Mat> sk; static std::vector<std::array<float, 3>> pt;
    for (const auto& m : ms) {
        sk.assign(m->bones.size(), e);
        for (std::size_t i = 0; i < m->bones.size(); ++i) if (const auto b = me.rig.at.find(m->bones[i]); b != me.rig.at.end()) sk[i] = Mul(e, Mul(Cur(me.rig, b->second), me.rig.inv[b->second]));
        const Level& L = m->lv[!me.worn || dist < 14 ? 0 : dist < 40 ? 1 : 2];
        pt.resize(L.v.size());
        for (std::size_t i = 0; i < L.v.size(); ++i) {
            const Vert& q = L.v[i]; float o[3] = {};
            for (int k = 0; k < 3 && q.w[k] > 0; ++k) { const float* a = sk[q.b[k]].m; for (int r = 0; r < 3; ++r) o[r] += q.w[k] * (a[r * 4] * q.p[0] + a[r * 4 + 1] * q.p[1] + a[r * 4 + 2] * q.p[2] + a[r * 4 + 3]); }
            pt[i] = {o[0], o[1], o[2]};
        }
        for (std::size_t i = 0; i + 2 < L.t.size(); i += 3) {
            bool ok = true;
            for (int k = 0; k < 3 && ok; ++k) { const auto &a = pt[L.t[i + k]], &b = pt[L.t[i + (k + 1) % 3]]; for (int r = 0; r < 3; ++r) ok = ok && std::fabs(a[r]) < 9.0f && std::fabs(a[r] - b[r]) < 0.9f; }
            if (ok) for (int k = 0; k < 3; ++k) { const auto& a = pt[L.t[i + k]]; out.push_back({{a[0] + ent[9], a[1] + ent[10], a[2] + ent[11]}, colour}); }
        }
    }
    return true;
}
void Tube(const float a[3], const float b[3], float thick, unsigned colour, std::vector<WorldVert>& out) {
    float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}; const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (n < 0.001f) d[0] = d[1] = 0, d[2] = 1; else for (float& x : d) x /= n;
    const float h[3] = {std::fabs(d[2]) < 0.8f ? 0.0f : 1.0f, 0.0f, std::fabs(d[2]) < 0.8f ? 1.0f : 0.0f};
    float s[3] = {d[1] * h[2] - d[2] * h[1], d[2] * h[0] - d[0] * h[2], d[0] * h[1] - d[1] * h[0]}; const float m = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]); for (float& x : s) x /= m;
    const float t[3] = {d[1] * s[2] - d[2] * s[1], d[2] * s[0] - d[0] * s[2], d[0] * s[1] - d[1] * s[0]};
    constexpr int kRound = 14, kCap = 5;
    const auto at = [&](int ring, int k) {
        const bool far_ = ring > kCap; const float up = (far_ ? ring - kCap - 1 : ring - kCap) * 1.5707963f / kCap, g = k * 6.2831853f / kRound, r = thick * std::cos(up), l = thick * std::sin(up);
        const float* c = far_ ? b : a; WorldVert v{{}, colour};
        for (int i = 0; i < 3; ++i) v.at[i] = c[i] + d[i] * l + (s[i] * std::cos(g) + t[i] * std::sin(g)) * r;
        return v;
    };
    for (int q = 0; q < 2 * kCap + 1; ++q) for (int k = 0; k < kRound; ++k) { const WorldVert w[4] = {at(q, k), at(q, k + 1), at(q + 1, k + 1), at(q + 1, k)}; for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(w[i]); }
}
void Begin() { if (g_hi >= g_lo) std::fill(g_bits.begin() + static_cast<std::ptrdiff_t>(g_lo) * kStep, g_bits.begin() + static_cast<std::ptrdiff_t>(g_hi + 1) * kStep, 0ull); g_lo = kH, g_hi = -1; }
bool Add(u64 ped, u64 S, const float ent[12], const View& v, float dist) {
    const auto it = g_people.find(ped); if (it == g_people.end() || it->second.parts.empty()) return false;
    Person& me = it->second; Head h;
    if (!ReadHead(S, h) || (h.sign != me.rig.sign && !BuildRig(S, h, me.rig))) return false;
    g_obj.resize(12ull * h.k), g_cur.resize(h.bones), g_have.assign(h.bones, 0);
    if (!Rd(g_obj.data(), h.base + 48ull * h.k + 48, 48ull * h.k)) return false;
    const Mat e = {{ent[0], ent[3], ent[6], ent[9], ent[1], ent[4], ent[7], ent[10], ent[2], ent[5], ent[8], ent[11]}};
    Mat scr; std::memcpy(scr.m, v.m, sizeof(scr.m));
    for (int c = 0; c < 4; ++c) scr.m[c] *= kW, scr.m[4 + c] *= kH;
    const Mat full = Mul(scr, e);
    std::vector<std::shared_ptr<const Mesh>> ms;
    { std::lock_guard<std::mutex> l(g_mu); for (u64 d : me.parts) if (const auto s = g_slots.find(d); s != g_slots.end() && s->second.mesh) ms.push_back(s->second.mesh); }
    static std::vector<Mat> sk; static std::vector<std::array<float, 3>> pt;
    for (const auto& m : ms) {
        sk.assign(m->bones.size(), full);
        for (std::size_t i = 0; i < m->bones.size(); ++i) if (const auto b = me.rig.at.find(m->bones[i]); b != me.rig.at.end()) sk[i] = Mul(full, Mul(Cur(me.rig, b->second), me.rig.inv[b->second]));
        const Level& L = m->lv[!me.worn || dist < 6 ? 0 : dist < 18 ? 1 : 2];
        pt.resize(L.v.size());
        for (std::size_t i = 0; i < L.v.size(); ++i) {
            const Vert& q = L.v[i]; float o[3] = {};
            for (int k = 0; k < 3 && q.w[k] > 0; ++k) { const float* a = sk[q.b[k]].m; for (int r = 0; r < 3; ++r) o[r] += q.w[k] * (a[r * 4] * q.p[0] + a[r * 4 + 1] * q.p[1] + a[r * 4 + 2] * q.p[2] + a[r * 4 + 3]); }
            pt[i] = o[2] > 0.05f ? std::array<float, 3>{o[0] / o[2], o[1] / o[2], 1.0f} : std::array<float, 3>{0, 0, 0};
        }
        for (std::size_t i = 0; i + 2 < L.t.size(); i += 3) { const auto &a = pt[L.t[i]], &b = pt[L.t[i + 1]], &c = pt[L.t[i + 2]]; if (a[2] > 0 && b[2] > 0 && c[2] > 0) Tri(a.data(), b.data(), c.data()); }
    }
    return true;
}
void End(std::vector<Span>& out) {
    for (int y = g_lo; y <= g_hi; ++y) {
        const u64* w = &g_bits[static_cast<std::size_t>(y) * kStep];
        const auto next = [&](int x, bool on) {
            while (x < kW) { const u64 b = (on ? w[x >> 6] : ~w[x >> 6]) >> (x & 63); if (b) return x + std::countr_zero(b); x = (x | 63) + 1; }
            return kW;
        };
        for (int x = next(0, true); x < kW;) {
            int e = next(x, false), n = next(e, true);
            while (n < kW && n - e <= 2) e = next(n, false), n = next(e, true);
            out.push_back({static_cast<float>(x) / kW, static_cast<float>(y) / kH, static_cast<float>(e - x) / kW, 1.0f / kH});
            x = n;
        }
    }
}
template <class F> static void Runs(const u64* w, F each) {
    const auto next = [&](int x, bool on) { while (x < kW) { const u64 b = (on ? w[x >> 6] : ~w[x >> 6]) >> (x & 63); if (b) return x + std::countr_zero(b); x = (x | 63) + 1; } return kW; };
    for (int x = next(0, true); x < kW;) { const int e = next(x, false); each(x, e); x = next(e, true); }
}
void EndGlow(std::vector<Glow>& out) {
    if (g_hi < g_lo) return;
    constexpr int kGrow = 11;
    const int lo = std::max(0, g_lo - kGrow), hi = std::min(kH - 1, g_hi + kGrow), rows = hi - lo + 1;
    static std::vector<u64> cur, next, was;
    cur.assign(g_bits.begin() + static_cast<std::ptrdiff_t>(lo) * kStep, g_bits.begin() + static_cast<std::ptrdiff_t>(hi + 1) * kStep);
    was = cur; next.resize(cur.size());
    const auto put = [&](const u64* w, int y, int h, int ring) { Runs(w, [&](int x, int e) { if (out.size() < 14000) out.push_back({{static_cast<float>(x) / kW, static_cast<float>(lo + y) / kH, static_cast<float>(e - x) / kW, static_cast<float>(h) / kH}, ring}); }); };
    for (int y = 0; y < rows; ++y) put(&cur[static_cast<std::size_t>(y) * kStep], y, 1, 0);
    for (int step = 1; step <= kGrow; ++step) {
        const bool wide = step % 2 == 0;
        for (int y = 0; y < rows; ++y) {
            const u64 *w = &cur[static_cast<std::size_t>(y) * kStep], *up = y ? w - kStep : nullptr, *dn = y + 1 < rows ? w + kStep : nullptr; u64* o = &next[static_cast<std::size_t>(y) * kStep];
            for (int i = 0; i < kStep; ++i) {
                const u64 c = w[i], l = i ? w[i - 1] : 0, r = i + 1 < kStep ? w[i + 1] : 0;
                u64 v = c | c << 1 | l >> 63 | c >> 1 | r << 63;
                if (wide) v |= c << 2 | l >> 62 | c >> 2 | r << 62;
                if (up) v |= up[i]; if (dn) v |= dn[i];
                o[i] = v;
            }
        }
        cur.swap(next);
        const int ring = step == 2 ? 1 : step == 6 ? 2 : step == 11 ? 3 : 0;
        if (!ring) continue;
        const int tall = ring == 1 ? 1 : 2;
        u64 band[kStep];
        for (int y = 0; y < rows; y += tall) {
            for (int i = 0; i < kStep; ++i) {
                const std::size_t at = static_cast<std::size_t>(y) * kStep + i;
                band[i] = cur[at] & ~was[at];
                if (tall == 2 && y + 1 < rows) band[i] = (cur[at] | cur[at + kStep]) & ~(was[at] | was[at + kStep]);
            }
            put(band, y, std::min(tall, rows - y), ring);
        }
        was = cur;
    }
}
void Shape(const View& v, const float (*world)[3], int n) {
    float in[9][3], out[18][3]; int m = 0;
    if (n < 3 || n > 8) return;
    for (int i = 0; i < n; ++i) for (int r = 0; r < 3; ++r) { const float* a = v.m + r * 4; in[i][r] = a[0] * world[i][0] + a[1] * world[i][1] + a[2] * world[i][2] + a[3]; }
    constexpr float kNear = 0.25f;
    for (int i = 0; i < n; ++i) {
        const float *a = in[i], *b = in[(i + 1) % n]; const bool x = a[2] >= kNear, y = b[2] >= kNear;
        if (x) std::memcpy(out[m++], a, 12);
        if (x != y) { const float t = (kNear - a[2]) / (b[2] - a[2]); for (int k = 0; k < 3; ++k) out[m][k] = a[k] + (b[k] - a[k]) * t; ++m; }
    }
    if (m < 3) return;
    for (int i = 0; i < m; ++i) { const float w = std::max(out[i][2], kNear); out[i][0] = std::clamp(out[i][0] / w * kW, -90000.0f, 90000.0f), out[i][1] = std::clamp(out[i][1] / w * kH, -90000.0f, 90000.0f); }
    for (int i = 1; i + 1 < m; ++i) Tri(out[0], out[i], out[i + 1]);
}
void Limb(const View& v, const float a[3], const float b[3], float thick) {
    float p[2][3]; const float* w[2] = {a, b};
    for (int i = 0; i < 2; ++i) { for (int r = 0; r < 3; ++r) { const float* m = v.m + r * 4; p[i][r] = m[0] * w[i][0] + m[1] * w[i][1] + m[2] * w[i][2] + m[3]; } if (p[i][2] < 0.3f) return; }
    const float zoom = std::sqrt(std::max(0.05f, v.m[4] * v.m[4] + v.m[5] * v.m[5] + v.m[6] * v.m[6] - 0.25f));
    constexpr float kWide = 1.5f;
    float q[2][2], R[2];
    for (int i = 0; i < 2; ++i) q[i][0] = p[i][0] / p[i][2] * kW, q[i][1] = p[i][1] / p[i][2] * kH, R[i] = std::min(200.0f, thick * zoom / p[i][2] * kH);
    const float dx = (q[1][0] - q[0][0]) / kWide, dy = q[1][1] - q[0][1], l = std::max(0.001f, std::sqrt(dx * dx + dy * dy)), nx = -dy / l, ny = dx / l;
    float c[4][2] = {{q[0][0] + nx * R[0] * kWide, q[0][1] + ny * R[0]}, {q[1][0] + nx * R[1] * kWide, q[1][1] + ny * R[1]}, {q[1][0] - nx * R[1] * kWide, q[1][1] - ny * R[1]}, {q[0][0] - nx * R[0] * kWide, q[0][1] - ny * R[0]}};
    Tri(c[0], c[1], c[2]), Tri(c[0], c[2], c[3]);
    for (int i = 0; i < 2; ++i) for (int k = 0; k < 10; ++k) {
        const float s = 0.62832f * static_cast<float>(k), t = s + 0.62832f, e[2] = {q[i][0] + std::cos(s) * R[i] * kWide, q[i][1] + std::sin(s) * R[i]}, f[2] = {q[i][0] + std::cos(t) * R[i] * kWide, q[i][1] + std::sin(t) * R[i]};
        Tri(q[i], e, f);
    }
}
static void Running() { if (!g_run) { g_quit = false; g_run = true; std::thread(Work).detach(); } }
bool ObjShows(u64 d) { return ObjDrawable(d); }
void SetSkins(u64 slots, SkinFn fn) { g_skinSlots = slots, g_skin = fn; }
int ObjAsk(u64 d, std::shared_ptr<const ObjMesh>& out, bool painted) {
    if (!ObjDrawable(d)) return 0;
    const u64 sign = Get<u64>(d + 80);
    std::lock_guard<std::mutex> l(g_mu);
    Running(), ++g_objTick;
    if (g_objs.size() > 60) std::erase_if(g_objs, [](const auto& s) { return !s.second.busy && g_objTick - s.second.used > 400; });
    ObjSlot& s = g_objs[d];
    if (s.sign != sign) s = ObjSlot{}, s.sign = sign;
    s.used = g_objTick;
    if (s.mesh && (s.painted || !painted)) { out = s.mesh; return 1; }
    if (s.mesh) return 0;
    if (s.fails >= 3) { s.fails = 0; return -1; }
    if (!s.busy) s.busy = true, g_jobs.push_back(Job{d, sign, nullptr, 0, 0, 1}), g_cv.notify_one();
    return 0;
}
void ObjPicture(u64 key, std::shared_ptr<const ObjMesh> m, float turn, int size) {
    if (!m || size < 16 || size > 1024) return;
    std::lock_guard<std::mutex> l(g_mu); Running();
    g_jobs.push_back(Job{key, 0, std::move(m), turn, size, 2}), g_cv.notify_one();
}
bool ObjPictureTake(u64& key, std::vector<unsigned char>& px) {
    std::lock_guard<std::mutex> l(g_mu); if (g_pics.empty()) return false;
    key = g_pics.front().first, px = std::move(g_pics.front().second), g_pics.pop_front(); return true;
}
void Stop() { std::unique_lock<std::mutex> l(g_mu); g_quit = true; g_cv.notify_all(); g_cv.wait(l, [] { return !g_run; }); }
Stats Now() { std::lock_guard<std::mutex> l(g_mu); int m = 0; for (const auto& s : g_slots) m += s.second.mesh != nullptr; return {m, static_cast<int>(g_jobs.size()), g_failed.load()}; }

bool FitView(const float (*world)[3], const float (*screen)[2], int n, const float cam[3], const float right[3], const float fwd[3], const float up[3], View& out) {
    double A[11][12] = {};
    if (n < 6) return false;
    std::vector<std::array<double, 3>> c(n);
    for (int i = 0; i < n; ++i) {
        const double d[3] = {double(world[i][0]) - cam[0], double(world[i][1]) - cam[1], double(world[i][2]) - cam[2]};
        c[i] = {d[0] * right[0] + d[1] * right[1] + d[2] * right[2], d[0] * up[0] + d[1] * up[1] + d[2] * up[2], d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]};
        for (int r = 0; r < 2; ++r) {
            const double s = double(screen[i][r]) - 0.5, X[4] = {c[i][0], c[i][1], c[i][2], 1.0}; double k[12] = {};
            for (int j = 0; j < 4; ++j) k[r * 4 + j] = X[j];
            k[8] = -s * X[0], k[9] = -s * X[1], k[10] = -s; k[11] = s * X[2];
            const double wt = 1.0 / std::max(1.0, X[2]);
            for (int a = 0; a < 11; ++a) for (int b = 0; b < 12; ++b) A[a][b] += k[a] * k[b] * wt * wt;
        }
    }
    for (int i = 0; i < 11; ++i) {
        int p = i; for (int r = i + 1; r < 11; ++r) if (std::fabs(A[r][i]) > std::fabs(A[p][i])) p = r;
        if (std::fabs(A[p][i]) < 1e-14) return false;
        if (p != i) for (int k = 0; k < 12; ++k) std::swap(A[p][k], A[i][k]);
        for (int r = 0; r < 11; ++r) if (r != i) { const double f = A[r][i] / A[i][i]; for (int k = i; k < 12; ++k) A[r][k] -= f * A[i][k]; }
    }
    double P[3][4]; for (int i = 0; i < 8; ++i) P[i / 4][i % 4] = A[i][11] / A[i][i];
    P[2][0] = A[8][11] / A[8][8], P[2][1] = A[9][11] / A[9][9], P[2][2] = 1.0, P[2][3] = A[10][11] / A[10][10];
    for (int j = 0; j < 4; ++j) P[0][j] += 0.5 * P[2][j], P[1][j] += 0.5 * P[2][j];
    for (int i = 0; i < n; ++i) {
        double v[3]; for (int r = 0; r < 3; ++r) v[r] = P[r][0] * c[i][0] + P[r][1] * c[i][1] + P[r][2] * c[i][2] + P[r][3];
        if (v[2] <= 0 || std::fabs(v[0] / v[2] - screen[i][0]) > 0.003 || std::fabs(v[1] / v[2] - screen[i][1]) > 0.003) return false;
    }
    for (int r = 0; r < 3; ++r) {
        double t = P[r][3];
        for (int k = 0; k < 3; ++k) { const double x = P[r][0] * right[k] + P[r][1] * up[k] + P[r][2] * fwd[k]; out.m[r * 4 + k] = static_cast<float>(x); t -= x * cam[k]; }
        out.m[r * 4 + 3] = static_cast<float>(t);
    }
    return true;
}
}
