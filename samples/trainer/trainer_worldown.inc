struct WorldOwnLook {
    std::uint32_t size, corners, marks, covers; const pedmesh::WorldVert* all; const WorldMark* all_marks; const pedmesh::WorldVert* all_covers;
    float right[3], up[3], ahead[3], scale[2], portal_far[2], portal_ground[2], portal_see[2], storm_see[4], beam_see[4], map[4]; WorldWords words;
};
using WorldOwnFn = std::uint32_t (*)(const WorldOwnLook*);
static WorldOwnFn WorldOwn() {
    static const WorldOwnFn fn = [] { const HMODULE m = GetModuleHandleW(L"shvi_core.dll"); return reinterpret_cast<WorldOwnFn>(m ? GetProcAddress(m, "shvi_world") : nullptr); }();
    return fn;
}
struct WoCam { bool there = false; Vec3 right{}, up{}, ahead{}; float sx = 1, sy = 1; } woCam_;
static bool WoSpot(const Vec3& p, float* x, float* y) {
    alignas(16) float a[4] = {}, b[4] = {};
    if (!A::GET_SCREEN_COORD_FROM_WORLD_COORD(p, reinterpret_cast<std::uint64_t>(a), reinterpret_cast<std::uint64_t>(b))) return false;
    *x = a[0] * 2.0f - 1.0f, *y = 1.0f - b[0] * 2.0f;
    return std::isfinite(*x) && std::isfinite(*y) && std::fabs(*x) <= 1.0f && std::fabs(*y) <= 1.0f;
}
bool WoCamera(const Vec3& cam, WoCam& out) {
    struct Hit { Vec3 d; float x, y; }; Hit h[24]; int n = 0;
    const auto look = [&](const Vec3& d) { if (n < 24) { Hit& q = h[n]; q.d = d; if (WoSpot(Add(cam, Mul(d, 60.0f)), &q.x, &q.y)) ++n; } };
    if (out.there) for (float y : {-0.8f, 0.0f, 0.8f}) for (float x : {-0.8f, 0.0f, 0.8f}) look(W8Norm(Add(out.ahead, Add(Mul(out.right, x / out.sx), Mul(out.up, y / out.sy))), out.ahead));
    if (n < 6) {
        n = 0;
        for (int i = 0; i < 260 && n < 24; ++i) { const float z = 1.0f - (static_cast<float>(i) + 0.5f) / 130.0f, r = std::sqrt(std::max(0.0f, 1.0f - z * z)), a = static_cast<float>(i) * 2.3999632f; look(V(r * std::cos(a), r * std::sin(a), z)); }
        if (n < 5) return out.there = false;
    }
    Vec3 mid{}; for (int i = 0; i < n; ++i) mid = Add(mid, h[i].d);
    mid = W8Norm(mid, V(0, 1, 0));
    const Vec3 e1 = W8Norm(W8Cross(mid, std::fabs(mid.z) > 0.9f ? V(1, 0, 0) : V(0, 0, 1)), V(1, 0, 0)), e2 = W8Cross(e1, mid);
    double m[8][9] = {};
    for (int i = 0; i < n; ++i) {
        const double p[3] = {W8Dot(h[i].d, e1), W8Dot(h[i].d, e2), W8Dot(h[i].d, mid)};
        for (int r = 0; r < 2; ++r) {
            const double s = r ? h[i].y : h[i].x; double k[9] = {};
            for (int j = 0; j < 3; ++j) k[r * 3 + j] = p[j];
            k[6] = -s * p[0], k[7] = -s * p[1], k[8] = s * p[2];
            for (int a = 0; a < 8; ++a) for (int b = 0; b < 9; ++b) m[a][b] += k[a] * k[b];
        }
    }
    for (int i = 0; i < 8; ++i) {
        int p = i; for (int r = i + 1; r < 8; ++r) if (std::fabs(m[r][i]) > std::fabs(m[p][i])) p = r;
        if (std::fabs(m[p][i]) < 1e-12) return out.there = false;
        if (p != i) for (int k = 0; k < 9; ++k) std::swap(m[p][k], m[i][k]);
        for (int r = 0; r < 8; ++r) if (r != i) { const double f = m[r][i] / m[i][i]; for (int k = i; k < 9; ++k) m[r][k] -= f * m[i][k]; }
    }
    double q[8]; for (int i = 0; i < 8; ++i) q[i] = m[i][8] / m[i][i];
    const auto back = [&](double a, double b, double c) { return V(static_cast<float>(a * e1.x + b * e2.x + c * mid.x), static_cast<float>(a * e1.y + b * e2.y + c * mid.y), static_cast<float>(a * e1.z + b * e2.z + c * mid.z)); };
    Vec3 x = back(q[0], q[1], q[2]), y = back(q[3], q[4], q[5]), g = back(q[6], q[7], 1.0);
    const float l = W8Len(g);
    if (!std::isfinite(l) || l < 0.5f) return out.there = false;
    WoCam c; c.ahead = Mul(g, 1.0f / l), x = Mul(x, 1.0f / l), y = Mul(y, 1.0f / l);
    x = W8Sub(x, Mul(c.ahead, W8Dot(x, c.ahead))), y = W8Sub(y, Mul(c.ahead, W8Dot(y, c.ahead)));
    c.sx = W8Len(x), c.sy = W8Len(y);
    if (!(c.sx > 0.1f && c.sx < 60.0f && c.sy > 0.1f && c.sy < 60.0f)) return out.there = false;
    c.right = Mul(x, 1.0f / c.sx), c.up = Mul(y, 1.0f / c.sy), c.there = std::fabs(W8Dot(c.right, c.up)) < 0.05f && W8Dot(W8Cross(c.right, c.ahead), c.up) > 0.9f;
    for (int i = 0; i < n && c.there; ++i) { const float w = W8Dot(h[i].d, c.ahead); c.there = w > 0 && std::fabs(W8Dot(h[i].d, c.right) * c.sx / w - h[i].x) < 0.02f && std::fabs(W8Dot(h[i].d, c.up) * c.sy / w - h[i].y) < 0.02f; }
    out = c;
    return c.there;
}
std::vector<pedmesh::WorldVert> woCov_; std::vector<Ref> woPeds_, woCars_; std::vector<char> woGot_; std::uint64_t woList_ = 0;
std::unordered_map<ModelKey, std::pair<Vec3, Vec3>> woDims_;
static bool WoPlace(const Ref& r, float* m) {
    const Vec3 at = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r, V(0, 0, 0));
    for (int a = 0; a < 3; ++a) { const Vec3 q = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r, V(a == 0 ? 8.0f : 0.0f, a == 1 ? 8.0f : 0.0f, a == 2 ? 8.0f : 0.0f)); m[a * 3] = (q.x - at.x) / 8, m[a * 3 + 1] = (q.y - at.y) / 8, m[a * 3 + 2] = (q.z - at.z) / 8; }
    m[9] = at.x, m[10] = at.y, m[11] = at.z;
    return std::isfinite(at.x + m[0] + m[4] + m[8]);
}
void WoBox(const float* m, const Vec3& lo, const Vec3& hi, float in_x, float in_y) {
    pedmesh::WorldVert c[8];
    for (int i = 0; i < 8; ++i) {
        const bool top = i & 4; const float x = i & 1 ? hi.x - (top ? in_x : 0) : lo.x + (top ? in_x : 0), y = i & 2 ? hi.y - (top ? in_y : 0) : lo.y + (top ? in_y : 0), z = top ? hi.z : lo.z;
        c[i] = {{m[9] + m[0] * x + m[3] * y + m[6] * z, m[10] + m[1] * x + m[4] * y + m[7] * z, m[11] + m[2] * x + m[5] * y + m[8] * z}, 0};
    }
    static constexpr unsigned char kFace[36] = {0, 1, 2, 2, 1, 3, 4, 6, 5, 5, 6, 7, 0, 4, 1, 1, 4, 5, 2, 3, 6, 6, 3, 7, 0, 2, 4, 4, 2, 6, 1, 5, 3, 3, 5, 7};
    for (const unsigned char i : kFace) woCov_.push_back(c[i]);
}
void WoCovers(std::uint64_t now, const Vec3& cam) {
    if (now >= woList_) {
        woList_ = now + 250;
        pedmesh::SetReader(&OlRead);
        woPeds_ = Nearby(ctx_, SHVI_ENTITY_PED, 28.0f, true, 60), woCars_ = Nearby(ctx_, SHVI_ENTITY_VEHICLE, 45.0f, false, 24);
        std::erase_if(woPeds_, [&](const Ref& r) { return !Valid(r) || Same(r, ctx_.ped); });
        std::vector<std::pair<float, Ref>> by; for (const Ref& r : woPeds_) by.push_back({W8Len(W8Sub(A::GET_ENTITY_COORDS(r, true), cam)), r});
        std::sort(by.begin(), by.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        woPeds_.assign(1, ctx_.ped); for (std::size_t i = 0; i < by.size() && i < 9; ++i) woPeds_.push_back(by[i].second);
        woGot_.clear();
        for (const Ref& r : woPeds_) {
            void* e = shvi::entity_ptr(r); void* s = e ? posesync::SkeletonOf(e) : nullptr; const auto a = reinterpret_cast<unsigned long long>(e), b = reinterpret_cast<unsigned long long>(s);
            woGot_.push_back(static_cast<char>(!s ? 0 : A::IS_PED_HUMAN(r) ? pedmesh::Prepare(a, b) : pedmesh::PrepareAnimal(a, b)));
        }
    }
    woCov_.clear();
    float m[12];
    for (std::size_t i = 0; i < woPeds_.size() && i < woGot_.size(); ++i) {
        const Ref& r = woPeds_[i];
        if (!A::DOES_ENTITY_EXIST(r) || !WoPlace(r, m)) continue;
        void* e = shvi::entity_ptr(r); void* s = e ? posesync::SkeletonOf(e) : nullptr;
        if (woGot_[i] && s && pedmesh::AddWorld(reinterpret_cast<unsigned long long>(e), reinterpret_cast<unsigned long long>(s), m, 15.0f, 0, woCov_)) continue;
        if (A::IS_PED_HUMAN(r)) olWorld_.swap(woCov_), OlBones(r, V(m[9], m[10], m[11]), 0), olWorld_.swap(woCov_);
    }
    for (const Ref& r : woCars_) {
        if (!A::DOES_ENTITY_EXIST(r) || !WoPlace(r, m)) continue;
        const ModelKey k = ModelOf(r); auto it = woDims_.find(k);
        if (it == woDims_.end()) { Vec3 a{}, b{}; ModelDims(k, &a, &b); it = woDims_.emplace(k, std::make_pair(a, b)).first; }
        const Vec3 a = it->second.first, b = it->second.second; const float wide = b.x - a.x, length = b.y - a.y, high = b.z - a.z;
        if (!(wide > 0.2f && wide < 12.0f && length > 0.5f && length < 40.0f && high > 0.3f && high < 14.0f)) continue;
        if (wide < 1.25f || length < 2.6f) { WoBox(m, V(-0.14f, a.y * 0.9f, a.z), V(0.14f, b.y * 0.9f, a.z + high * 0.72f), 0.02f, length * 0.12f); continue; }
        const bool tall = high > 2.05f;
        WoBox(m, V(a.x * 0.90f, a.y * 0.80f, a.z), V(b.x * 0.90f, b.y * 0.80f, a.z + high * 0.24f), 0, 0);
        WoBox(m, V(a.x * 0.95f, a.y * 0.96f, a.z + high * 0.20f), V(b.x * 0.95f, b.y * 0.96f, a.z + high * (tall ? 0.80f : 0.60f)), 0.05f, 0.05f);
        if (tall) WoBox(m, V(a.x * 0.92f, a.y * 0.94f, a.z + high * 0.78f), V(b.x * 0.92f, b.y * 0.55f, a.z + high * 0.98f), 0.05f, 0.1f);
        else WoBox(m, V(a.x * 0.84f, a.y * 0.72f, a.z + high * 0.58f), V(b.x * 0.84f, b.y * 0.40f, a.z + high * 0.97f), wide * 0.09f, length * 0.10f);
    }
}
unsigned woTurn_ = 0; float woPortal_[2] = {1, 1}, woStorm_[4] = {1, 1, 1, 1}, woBeam_[4] = {1, 1, 1, 1}, woFar_[2] = {30, 30}, woGround_[2] = {-1.25f, -1.25f}; unsigned char woPortalBits_[2] = {7, 7}, woStormBits_ = 15, woBeamBits_ = 15; int woPortalNo_[2] = {};
bool WoFree(const Vec3& from, const Vec3& to) {
    const Vec3 d = W8Sub(to, from); const float l = W8Len(d);
    if (l < 1.0f) return true;
    Vec3 at{}, n{}; Ref what{};
    return !FtLook(from, Add(from, Mul(d, std::max(0.1f, (l - 0.35f) / l))), ctx_.ped, &at, &n, &what) || Valid(what);
}
void WoSee(const Vec3& cam, const WorldWords& w, float dt) {
    static const bool can = exists_("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && exists_("GET_SHAPE_TEST_RESULT");
    if (!can) return;
    ++woTurn_;
    const float a = std::min(1.0f, dt * 7.0f);
    const auto bit = [](unsigned char& b, unsigned i, bool on) { b = static_cast<unsigned char>(on ? b | 1u << i : b & ~(1u << i)); };
    if (!crk_.empty()) for (int k = 0; k < 4; ++k) {
        Crack& c = crk_[woSeen_++ % crk_.size()]; const unsigned i = c.turn++ % 3u;
        bit(c.bits, i, WoFree(cam, Add(c.at, Add(Mul(c.n, 0.2f), Mul(c.t, (static_cast<float>(i) - 1.0f) * 0.55f * c.r)))));
    }
    for (Crack& c : crk_) c.see += (static_cast<float>((c.bits & 1) + (c.bits >> 1 & 1) + (c.bits >> 2 & 1)) / 3.0f - c.see) * a;
    const unsigned j = woTurn_ & 3u;
    const auto four = [&](unsigned char& bits, float* see, const float* at, float high) { bit(bits, j, WoFree(cam, V(at[0], at[1], at[2] + high))); for (int i = 0; i < 4; ++i) see[i] += ((bits >> i & 1 ? 1.0f : 0.0f) - see[i]) * a; };
    static constexpr float kStorm[4] = {1.5f, 0.33f, 0.66f, 0.99f}, kBeam[4] = {0.6f, 8.7f, 36.0f, 124.0f};
    if (w.storm_on > 0) four(woStormBits_, woStorm_, w.storm, j ? kStorm[j] * w.storm_high : kStorm[0]); else woStormBits_ = 15, std::fill_n(woStorm_, 4, 1.0f);
    if (w.beam_on > 0) four(woBeamBits_, woBeam_, w.beam, kBeam[j]); else woBeamBits_ = 15, std::fill_n(woBeam_, 4, 1.0f);
    for (int i = 0; i < 2; ++i) {
        const Portal& p = po_[i];
        if (!p.on) { woPortalNo_[i] = 0; continue; }
        if (woPortalNo_[i] != p.number) {
            woPortalNo_[i] = p.number, woPortalBits_[i] = 7, woPortal_[i] = 1;
            const Vec3 e = Add(p.at, Mul(p.n, 0.35f)); Vec3 at{}, n{}; Ref what{}; float z = 0;
            woFar_[i] = FtLook(e, Add(e, Mul(p.n, 90.0f)), ctx_.ped, &at, &n, &what) ? std::max(0.8f, W8Len(W8Sub(at, e))) : 90.0f;
            woGround_[i] = std::fabs(p.n.z) < 0.8f && VgGround(e.x + p.n.x, e.y + p.n.y, e.z, &z) && z < e.z ? z - e.z : -1.25f;
        }
        const unsigned k = woTurn_ % 3u;
        bit(woPortalBits_[i], k, WoFree(cam, Add(p.at, Add(Mul(p.n, 0.12f), Mul(p.r, (static_cast<float>(k) - 1.0f) * 0.6f)))));
        woPortal_[i] += (static_cast<float>((woPortalBits_[i] & 1) + (woPortalBits_[i] >> 1 & 1) + (woPortalBits_[i] >> 2 & 1)) / 3.0f - woPortal_[i]) * a;
    }
}
unsigned woSeen_ = 0; bool woSaid_ = false, woHud_ = false;
std::uint32_t WorldOwnSend(const WorldLook& l, const Vec3& cam, std::uint64_t now, float dt) {
    if (BusyScreen() || Paused263() || !WoCamera(cam, woCam_)) {
        if (!woSaid_ && !BusyScreen() && !Paused263()) woSaid_ = true, Log("trainer: world drawing: the camera is not known");
        return WorldOwn()(nullptr);
    }
    const bool things = l.marks || l.words.storm_on > 0 || l.words.beam_on > 0 || po_[0].on || po_[1].on;
    if (things) WoCovers(now, cam), WoSee(cam, l.words, dt); else woCov_.clear();
    static WorldOwnLook o;
    o = WorldOwnLook{}, o.size = sizeof(o), o.corners = l.corners, o.all = l.all, o.marks = l.marks, o.all_marks = l.all_marks, o.words = l.words;
    o.covers = static_cast<std::uint32_t>(woCov_.size()), o.all_covers = woCov_.data();
    const auto put = [](float* to, const Vec3& v) { to[0] = v.x, to[1] = v.y, to[2] = v.z; };
    put(o.right, woCam_.right), put(o.up, woCam_.up), put(o.ahead, woCam_.ahead), o.scale[0] = woCam_.sx, o.scale[1] = woCam_.sy;
    std::copy_n(woFar_, 2, o.portal_far), std::copy_n(woGround_, 2, o.portal_ground), std::copy_n(woPortal_, 2, o.portal_see), std::copy_n(woStorm_, 4, o.storm_see), std::copy_n(woBeam_, 4, o.beam_see);
    const float k = 1.7778f * woCam_.sx / woCam_.sy;
    if (!On263("leo.hidehud")) o.map[0] = 0.012f * k, o.map[1] = 0.70f, o.map[2] = 0.165f * k, o.map[3] = 0.98f;
    return WorldOwn()(&o);
}
