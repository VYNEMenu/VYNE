struct WorldMark { float at[3], radius, n[3], kind, t[3], grow, fade, heat, deep, ends; };
struct WorldPortal { float at[3], on, n[3], wide, r[3], high, u[3], age, colour[3], number; };
struct WorldWords {
    float camera[3], time, fill, shine; std::uint32_t keep, eye; float eye_at[3], unused, storm[3], storm_on, storm_turn, storm_high, storm_much, unused1, beam[3], beam_words[9], beam_colour[3], beam_on;
    WorldPortal portals[2];
};
struct WorldLook { std::uint32_t size, corners, marks, unused; const pedmesh::WorldVert* all; const WorldMark* all_marks; WorldWords words; };
static_assert(sizeof(WorldMark) == 64 && sizeof(WorldPortal) == 80 && sizeof(WorldWords) == 304 && sizeof(pedmesh::WorldVert) == 16);
using WorldFn = std::uint32_t (*)(const WorldLook*);
static WorldFn WorldCall() {
    static const WorldFn fn = [] {
        const HMODULE m = GetModuleHandleW(L"warp_game.dll");
        FARPROC f = m ? GetProcAddress(m, "vyne_world") : nullptr;
        return reinterpret_cast<WorldFn>(f ? f : EngineExport("vyne_world"));
    }();
    return fn;
}
#include "trainer_worldown.inc"
static bool WorldThere() { return WorldCall() != nullptr || WorldOwn() != nullptr; }
static Vec3 FinalCam() { static const bool there = shvi::native_exists("GET_FINAL_RENDERED_CAM_COORD"); return there ? A::GET_FINAL_RENDERED_CAM_COORD() : A::GET_GAMEPLAY_CAM_COORD(); }
bool wlSaid_ = false, wlOn_ = false;
void WorldNeeds() {
    if (WorldThere() || wlSaid_) return;
    wlSaid_ = true, WswSay("THIS GAME BUILD CANNOT DRAW THE GLOW, THE CRACKS AND THE PORTALS", 5000);
}
bool W8Surface(const Vec3& from, const Vec3& dir, Vec3* at, Vec3* n) {
    if (!AimHit(from, dir, at)) return false;
    *n = Mul(dir, -1.0f);
    const Vec3 side = W8Norm(W8Cross(dir, V(0, 0, 1)), V(1, 0, 0)), up = W8Cross(side, dir);
    Vec3 b{}, c{};
    if (!AimHit(from, W8Norm(Add(dir, Mul(side, 0.012f)), dir), &b) || !AimHit(from, W8Norm(Add(dir, Mul(up, 0.012f)), dir), &c)) return true;
    const Vec3 x = W8Cross(W8Sub(b, *at), W8Sub(c, *at));
    if (W8Len(x) > 1e-6f && W8Len(W8Sub(b, *at)) < 3.0f && W8Len(W8Sub(c, *at)) < 3.0f) { *n = W8Norm(x, *n); if (W8Dot(*n, dir) > 0) *n = Mul(*n, -1.0f); }
    return true;
}
static bool W8Floor(const Vec3& near_, float above, Vec3* at, Vec3* n) {
    alignas(16) float g[4] = {}; alignas(16) float q[4] = {};
    if (!A::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(V(near_.x, near_.y, near_.z + above), reinterpret_cast<std::uint64_t>(g), reinterpret_cast<std::uint64_t>(q))) return false;
    *at = V(near_.x, near_.y, g[0]);
    *n = W8Norm(V(q[0], q[1], q[2]), V(0, 0, 1));
    if (!std::isfinite(g[0]) || !(n->z > 0.2f)) *n = V(0, 0, 1);
    return std::isfinite(g[0]);
}
struct W8Shot { std::uint32_t asset, fx; Vec3 p; float scale; std::uint64_t at; };
std::vector<W8Shot> w8Shots_; int w8ShotSaid_ = 0;
static constexpr std::uint32_t kFxCore = 0xC27BFEA1u, kFxBang = 0x4F527C3Cu, kFxEnt = 0x48F634ADu;
void W8Shoot(std::uint32_t asset, const char* fx, const Vec3& p, float scale, std::uint64_t in = 0) { if (w8Shots_.size() < 90) w8Shots_.push_back({asset, vicat::Joaat(fx), p, scale, GetTickCount64() + in}); }
void W8ShotTick(std::uint64_t now) {
    std::erase_if(w8Shots_, [&](const W8Shot& s) { return now > s.at + 1500; });
    if (w8Shots_.empty() || !shvi::native_exists("_0xAEF262DAD70A4BA1") || !FxOwner()) return;
    int most = 8;
    for (std::size_t i = 0; i < w8Shots_.size() && most > 0;) {
        const W8Shot s = w8Shots_[i];
        if (now < s.at) { ++i; continue; }
        A::REQUEST_NAMED_PTFX_ASSET(static_cast<std::int32_t>(s.asset));
        if (!(RawNative("HAS_NAMED_PTFX_ASSET_LOADED", {s.asset})[0] & 0xFF)) { ++i; continue; }
        A::USE_PARTICLE_FX_ASSET(static_cast<std::int32_t>(s.asset));
        const auto got = RawNative("_0xAEF262DAD70A4BA1", {s.fx, PackXY(s.p), shvi_f2u(s.p.z), 0, 0, W8f(s.scale), 0, 0, 0, 0, 0})[0];
        if (w8ShotSaid_ < 6) { ++w8ShotSaid_; char b[90]; std::snprintf(b, sizeof(b), "trainer: effect %08X of %08X: %lld", s.fx, s.asset, static_cast<long long>(got)); Log(b); }
        w8Shots_.erase(w8Shots_.begin() + static_cast<std::ptrdiff_t>(i)), --most;
    }
}
struct Crack { Vec3 at, n, t; float r, deep, heat; int kind, ends; std::uint64_t from, till; float opens; float see = 1.0f; unsigned char bits = 7, turn = 0; };
std::vector<Crack> crk_;
struct CrackLine { Vec3 at, dir; int left, whole; float r, deep, heat; std::uint64_t next; };
std::vector<CrackLine> crkRun_; std::uint64_t crkWall_ = 0;
void CrackRun(const Vec3& at, const Vec3& dir, int pieces, float r, float deep, float heat, std::uint64_t in = 0) { if (crkRun_.size() < 12) crkRun_.push_back({at, W8Norm(V(dir.x, dir.y, 0), V(1, 0, 0)), pieces, pieces, r, deep, heat, GetTickCount64() + in}); }
void CrackWall(const Vec3& from, const Vec3& dir, float reach, float heat) {
    Vec3 at{}, n{};
    aimQuiet_ = true;
    bool ok = W8Surface(from, dir, &at, &n) && W8Len(W8Sub(at, from)) < reach && std::fabs(n.z) < 0.25f;
    const Vec3 r = W8Norm(W8Cross(V(0, 0, 1), n), V(1, 0, 0));
    for (const auto& [x, z] : {std::pair{-1.2f, 0.3f}, std::pair{1.2f, 0.3f}, std::pair{0.0f, 2.2f}}) {
        if (!ok) break;
        Vec3 h{};
        const Vec3 want = Add(at, Add(Mul(r, x), V(0, 0, z))), d = W8Norm(W8Sub(want, from), dir);
        ok = AimHit(from, d, &h) && std::fabs(W8Dot(W8Sub(h, at), n)) < 0.2f;
    }
    aimQuiet_ = false;
    if (!ok) return;
    const std::uint64_t now = GetTickCount64();
    const Vec3 t = W8Norm(Add(V(0, 0, 1), Mul(r, W8Rand(-0.45f, 0.45f))), V(0, 0, 1));
    const float size = W8Rand(2.0f, 3.4f);
    crk_.push_back({Add(at, Mul(t, size * 0.45f)), n, t, size, 0.25f, heat, std::rand() & 1, 3, now, now + 90000, 0.9f});
    W8Shoot(kFxEnt, "ent_dst_dust_gen", Add(at, Mul(n, 0.3f)), 1.0f);
}
void CrackTick(std::uint64_t now) {
    if (crk_.empty() && crkRun_.empty()) return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    std::erase_if(crk_, [&](const Crack& c) { return now > c.till || W8Len(W8Sub(c.at, me)) > 170.0f; });
    if (crk_.size() > 160) crk_.erase(crk_.begin(), crk_.begin() + static_cast<std::ptrdiff_t>(crk_.size() - 160));
    int most = 4;
    for (std::size_t i = crkRun_.size(); i-- > 0 && most > 0;) {
        CrackLine& l = crkRun_[i];
        if (now < l.next) continue;
        --most;
        Vec3 at{}, n{};
        const Vec3 mid = Add(l.at, Mul(l.dir, l.r));
        if (l.left <= 0 || !W8Floor(mid, 1.6f, &at, &n) || std::fabs(at.z - l.at.z) > l.r * 0.45f || n.z < 0.8f) { crkRun_.erase(crkRun_.begin() + static_cast<std::ptrdiff_t>(i)); continue; }
        const Vec3 t = W8Norm(W8Sub(l.dir, Mul(n, W8Dot(l.dir, n))), l.dir);
        const bool first = l.left == l.whole, last = l.left == 1;
        crk_.push_back({at, n, t, l.r, l.deep, l.heat, std::rand() & 1, (first ? 1 : 0) | (last ? 2 : 0), now, now + 90000, 0.32f});
        W8Shoot(kFxEnt, "ent_brk_dust_trail", V(at.x, at.y, at.z + 0.1f), 1.0f);
        l.at = Add(at, Mul(t, l.r)), --l.left, l.next = now + 200;
        const float turn = W8Rand(-0.22f, 0.22f), c = std::cos(turn), s = std::sin(turn);
        l.dir = V(l.dir.x * c - l.dir.y * s, l.dir.x * s + l.dir.y * c, 0);
        if (l.whole > 3 && l.left > 1 && std::rand() % 4 == 0) CrackRun(l.at, V(l.dir.x * 0.6f - l.dir.y * 0.8f, l.dir.y * 0.6f + l.dir.x * 0.8f, 0), 2, l.r * 0.75f, l.deep * 0.7f, l.heat, 120);
    }
}
std::vector<WorldMark> wlMarks_; float stormOn_ = 0;
void WorldSend() {
    const WorldFn fn = WorldCall(); const WorldOwnFn own = WorldOwn();
    if (!fn && !own) return;
    const auto nothing = [&] { if (fn) fn(nullptr); else own(nullptr); };
    if (const bool eye = !fn && poEye_.stage > 0 && poEye_.eye > 0; eye != woHud_) woHud_ = eye, hudhide::want.store(eye || W8On("leo.hidehud"));
    const std::uint64_t now = GetTickCount64();
    const bool hidden = StudioOn() || W8On("leo.hidehud");
    const float dt = std::clamp(ctx_.dt, 0.0f, 0.1f);
    stormOn_ = std::clamp(stormOn_ + (tor_.on ? dt : -dt) * 0.6f, 0.0f, 1.0f);
    const float ob = ObSince(now);
    const bool people = !olWorld_.empty() && !hidden, portals = po_[0].on || po_[1].on, beam = ob >= 0.0f && ob < 4.2f;
    if (!Valid(ctx_.ped) || (!people && !portals && !beam && crk_.empty() && stormOn_ <= 0.0f)) { if (wlOn_) wlOn_ = false, nothing(); return; }
    FcSteady();
    static WorldLook l;
    l = WorldLook{};
    l.size = sizeof(WorldLook);
    WorldWords& w = l.words;
    const Vec3 cam = FinalCam();
    const auto put = [](float* to, const Vec3& v) { to[0] = v.x, to[1] = v.y, to[2] = v.z; };
    put(w.camera, cam), w.time = static_cast<float>(now % 3600000) / 1000.0f;
    const Feature *fill = W8F("esp.fill"), *shine = W8F("esp.hlstyle");
    w.fill = fill && fill->i == 1 ? 0.0f : fill && fill->i == 2 ? 0.45f : 0.18f, w.shine = shine && shine->i == 1 ? 0.55f : shine && shine->i == 2 ? 1.6f : 1.0f;
    if (people) {
        const std::size_t most = std::min<std::size_t>(olWorld_.size() / 3, 150000) * 3;
        l.all = olWorld_.data() + (olWorld_.size() / 3 * 3 - most), l.corners = static_cast<std::uint32_t>(most);
    }
    wlMarks_.clear();
    if (!crk_.empty()) {
        // There is room for 48. Craters come first, then the cracks that are nearest; none behind the camera takes a place
        // from one that is seen, and the last ones fade, so that none pops up as you walk.
        std::vector<std::pair<float, const Crack*>> by;
        for (const Crack& c : crk_) if (now >= c.from) {
            const Vec3 d = W8Sub(c.at, cam);
            if (woCam_.there && W8Dot(d, woCam_.ahead) < -(c.r * 1.5f + 4.0f)) continue;
            by.push_back({W8Len(d) - (c.kind >= 2 ? 1000.0f : 0.0f), &c});
        }
        float last = 1e9f;
        if (by.size() > 48) std::nth_element(by.begin(), by.begin() + 48, by.end(), [](const auto& a, const auto& b) { return a.first < b.first; }), last = by[48].first, by.resize(48);
        for (const auto& [far_, c] : by) {
            const float room = std::clamp((last - far_) / 4.0f, 0.0f, 1.0f);
            WorldMark m{};
            const float age = static_cast<float>(now - c->from) / 1000.0f, left = static_cast<float>(c->till - now) / 1000.0f;
            put(m.at, c->at), put(m.n, c->n), put(m.t, c->t);
            const float open = std::clamp(age / c->opens, 0.0f, 1.0f);
            m.radius = c->r, m.kind = static_cast<float>(c->kind), m.grow = open * (2.0f - open), m.fade = std::clamp(left / 8.0f, 0.0f, 1.0f) * c->see * room, m.heat = c->heat * std::exp(-age / 9.0f), m.deep = c->deep, m.ends = static_cast<float>(c->ends);
            wlMarks_.push_back(m);
        }
        l.all_marks = wlMarks_.data(), l.marks = static_cast<std::uint32_t>(wlMarks_.size());
    }
    if (stormOn_ > 0.0f) {
        const Feature* s = W8F("w8.tornadopower");
        const float k = static_cast<float>(s ? s->i : 5) / 5.0f;
        put(w.storm, tor_.at), w.storm_on = stormOn_, w.storm_turn = tor_.turn, w.storm_high = 95.0f + 15.0f * k, w.storm_much = std::clamp(0.6f + 0.42f * k, 0.7f, 1.5f);
    }
    if (beam) {
        put(w.beam, obAt_), w.beam_on = 1.0f, w.beam_colour[0] = 0.45f, w.beam_colour[1] = 0.75f, w.beam_colour[2] = 1.0f;
        float* b = w.beam_words;
        if (ob < kObHit) {
            const float p = ob / kObHit;
            b[0] = 0.06f + 0.12f * p, b[1] = 0.25f + 0.5f * p, b[6] = 0.08f + 0.3f * p * p, b[7] = 10.0f * std::pow(1.0f - p, 1.3f), b[8] = ob * 2.5f + ob * ob * 3.0f;
        } else {
            const float q = ob - kObHit, thick = q < 0.08f ? q / 0.08f : std::max(0.0f, 1.0f - (q - 0.08f) / 1.1f);
            b[0] = 0.1f + 2.3f * thick, b[1] = thick, b[2] = 46.0f * (1.0f - std::exp(-2.0f * q)), b[3] = std::exp(-1.8f * q), b[4] = 19.0f * (1.0f - std::exp(-3.2f * q)), b[5] = std::exp(-2.6f * q), b[6] = 1.3f * std::exp(-1.6f * q), b[8] = ob * 2.5f + ob * ob * 3.0f;
        }
    }
    if (portals) for (int i = 0; i < 2; ++i) {
        const Portal& p = po_[i];
        if (!p.on) continue;
        WorldPortal& o = w.portals[i];
        const float age = static_cast<float>(now - p.from) / 1000.0f, g = std::clamp(age / 0.45f, 0.0f, 1.0f);
        put(o.at, p.at), put(o.n, p.n), put(o.r, p.r), put(o.u, p.u);
        o.on = g * g * (3.0f - 2.0f * g), o.wide = 0.9f, o.high = 1.25f, o.age = age, o.number = static_cast<float>(p.number);
        o.colour[0] = i ? 1.0f : 0.15f, o.colour[1] = i ? 0.45f : 0.5f, o.colour[2] = i ? 0.1f : 1.0f;
    }
    w.keep = poEye_.keep ? 1u : 0u, w.eye = static_cast<std::uint32_t>(poEye_.eye), put(w.eye_at, poEye_.at);
    const std::uint32_t took = fn ? fn(&l) : WorldOwnSend(l, cam, now, dt);
    if (!wlOn_) wlOn_ = true, Log(took ? fn ? "trainer: world drawing: on, by the engine" : "trainer: world drawing: on, by the menu" : "trainer: world drawing: the engine did not take it");
}
