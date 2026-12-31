static std::uint64_t W8f(float v) { return shvi_f2u(v); }
std::unordered_map<const void*, std::size_t> w8Find_;
Feature* W8F(const char* id) {
    std::size_t& at = w8Find_[id];
    if (at < features_.size() && features_[at].id == id) return &features_[at];
    Feature* f = Find(id);
    if (f) at = static_cast<std::size_t>(f - features_.data());
    return f;
}
bool W8On(const char* id) { const Feature* f = W8F(id); return f && f->on; }
bool W8Menu() const { return hkMenu_ && hkMenu_->IsOpen(); }
bool W8Here() { return Valid(ctx_.ped) && A::DOES_ENTITY_EXIST(ctx_.ped) && !A::IS_ENTITY_DEAD(ctx_.ped); }
static bool W8Tap(bool& was, bool down) { const bool t = down && !was; was = down; return t; }
std::unordered_map<unsigned, std::uint64_t> w8Clips_;
bool W8Clips(unsigned dict) {
    std::uint64_t& until = w8Clips_[dict]; const std::uint64_t now = GetTickCount64();
    if (now < until) return true;
    if (!mny::ClipDictReady(dict)) { until = 0; return false; }
    until = now + 3000;
    return true;
}
static float W8Len(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
static Vec3 W8Sub(const Vec3& a, const Vec3& b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
static float W8Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 W8Cross(const Vec3& a, const Vec3& b) { return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static Vec3 W8Norm(const Vec3& a, const Vec3& other) { const float n = W8Len(a); return n > 0.0001f ? V(a.x / n, a.y / n, a.z / n) : other; }
static float W8Rand(float a, float b) { return a + (b - a) * static_cast<float>(std::rand() % 10001) / 10000.0f; }
Vec3 W8Vel(const Ref& r) {
    const float* f = reinterpret_cast<const float*>(RawNative("VI_GET_ENTITY_BONE_POSITION_PACKED", {r.lo, r.hi, 0xFFFFFFFFull}));
    const Vec3 v = V(f[0], f[1], f[2]);
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && W8Len(v) < 500.0f ? v : V(0, 0, 0);
}
struct W8Push { Ref r; Vec3 v; std::uint64_t until; };
std::vector<W8Push> w8Push_;
void W8Fall(const Ref& p) {
    alignas(16) std::uint32_t b[32] = {0xE7A8CDF1u, 1000u, 0xFFFFFFFFu, 0xAEF795DBu};
    if (shvi::native_exists("_0x54B629567F80CD9A")) RawNative("_0x54B629567F80CD9A", {p.lo, p.hi, reinterpret_cast<std::uint64_t>(b)});
}
void W8Knock(const Ref& p, const Vec3& v) { W8Fall(p); if (w8Push_.size() < 60) w8Push_.push_back({p, v, GetTickCount64() + 140}); }
void W8PushTick(std::uint64_t now) {
    for (std::size_t i = w8Push_.size(); i-- > 0;) {
        if (now > w8Push_[i].until || !A::DOES_ENTITY_EXIST(w8Push_[i].r)) { w8Push_.erase(w8Push_.begin() + static_cast<std::ptrdiff_t>(i)); continue; }
        A::SET_ENTITY_VELOCITY(w8Push_[i].r, w8Push_[i].v);
    }
}
bool W8Mine(const Ref& r) {
    if (Same(r, ctx_.ped) || IsGuard(r)) return true;
    for (const auto& p : w8Pets_) if (Same(p.r, r)) return true;
    return false;
}
struct W8Gone { Ref r; int kind; std::uint64_t next, end; int tries; };
std::vector<W8Gone> w8Gone_;
void W8Away(const Ref& r, int kind) {
    if (!Valid(r) || !A::DOES_ENTITY_EXIST(r) || Same(r, ctx_.ped)) return;
    A::SET_ENTITY_VISIBLE(r, false), A::SET_ENTITY_COLLISION(r, false, false, false);
    w8Gone_.push_back({r, kind, 0, GetTickCount64() + 20000, 0});
}
void W8GoneTick(std::uint64_t now) {
    for (std::size_t i = w8Gone_.size(); i-- > 0;) {
        W8Gone& g = w8Gone_[i];
        const bool there = A::DOES_ENTITY_EXIST(g.r);
        if (!there || now > g.end) {
            Log(std::string("trainer: ") + (g.kind ? "object" : "pet") + (there ? " could not be removed, it stays unseen, tries " : " removed, tries ") + std::to_string(g.tries));
            w8Gone_.erase(w8Gone_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (now < g.next || !FxOwner()) continue;
        g.next = now + 300, ++g.tries;
        A::SET_ENTITY_AS_MISSION_ENTITY(g.r, true, true);
        alignas(16) Ref v = g.r;
        if (g.kind) A::DETACH_ENTITY(g.r, true, false), A::DELETE_OBJECT(shvi_p2u(&v)); else A::DELETE_PED(shvi_p2u(&v));
    }
}
bool W8Behind(const Ref& lead, float back, Vec3* at, float* head) {
    const Vec3 p = A::GET_ENTITY_COORDS(lead, true), f = A::GET_ENTITY_FORWARD_VECTOR(lead);
    const float n = std::max(0.01f, std::sqrt(f.x * f.x + f.y * f.y));
    *at = V(p.x - f.x / n * back, p.y - f.y / n * back, p.z);
    *head = A::GET_ENTITY_HEADING(lead);
    float z = 0;
    if (!VgGround(at->x, at->y, p.z + 3.0f, &z) || std::fabs(z - p.z) > 12.0f) return false;
    at->z = z + 0.9f;
    return true;
}
static constexpr std::uint32_t kW8Calm = 786603u, kW8Skip = 0xC0000u | 2u | 4u | 8u | 16u | 32u, kW8Pass = kW8Skip | 512u;
bool GpsLine(const Vec3& me, float metres, float each, std::vector<Vec3>* out) {
    out->clear();
    if (!A::IS_WAYPOINT_ACTIVE() || !shvi::native_exists("_0xD60E129B40A3CD50") || !shvi::native_exists("_0x5A9D873E78161EBA")) return false;
    const int n = static_cast<int>(RawNative("_0x5A9D873E78161EBA", {0})[0]);
    if (n < 2 || n > 20000) return false;
    const auto point = [&](int i, Vec3* p) {
        alignas(16) int at[4] = {i, 0, 0, 0};
        alignas(16) float q[4] = {};
        if (!(RawNative("_0xD60E129B40A3CD50", {0, reinterpret_cast<std::uint64_t>(at), reinterpret_cast<std::uint64_t>(q)})[0] & 0xFF)) return false;
        *p = V(q[0], q[1], q[2]);
        return std::isfinite(q[0]) && std::isfinite(q[1]) && std::isfinite(q[2]) && std::fabs(q[0]) < 40000.0f && std::fabs(q[1]) < 40000.0f;
    };
    const Vec3 goal = A::_GET_WAYPOINT_COORDS();
    Vec3 a{}, z{};
    const bool back = point(0, &a) && point(n - 1, &z) && Dist2(a, goal) < Dist2(z, goal);
    std::vector<Vec3> all;
    for (int i = 0; i < std::min(n, 300); ++i) { Vec3 p{}; if (point(back ? n - 1 - i : i, &p)) all.push_back(p); }
    std::size_t from = 0; float best = 1e18f, t0 = 0;
    for (std::size_t i = 0; i + 1 < all.size(); ++i) {
        const float dx = all[i + 1].x - all[i].x, dy = all[i + 1].y - all[i].y, l = std::max(0.01f, dx * dx + dy * dy), t = std::clamp(((me.x - all[i].x) * dx + (me.y - all[i].y) * dy) / l, 0.0f, 1.0f);
        const float ex = all[i].x + dx * t - me.x, ey = all[i].y + dy * t - me.y, d = ex * ex + ey * ey;
        if (d < best) best = d, from = i, t0 = t;
    }
    if (all.size() < 2 || best > 70.0f * 70.0f) return false;
    Vec3 at = Add(all[from], Mul(W8Sub(all[from + 1], all[from]), t0));
    out->push_back(at);
    float need = each;
    const std::size_t most = static_cast<std::size_t>(metres / each) + 1;
    for (std::size_t i = from + 1; i < all.size() && out->size() < most;) {
        const Vec3 d = W8Sub(all[i], at);
        const float l = std::sqrt(d.x * d.x + d.y * d.y);
        if (l < need) { need -= l, at = all[i++]; continue; }
        at = Add(at, Mul(d, need / l)), need = each, out->push_back(at);
    }
    return out->size() > 1;
}
int autoOn_ = 0; float autoWas_ = 0, autoV_ = 0; bool autoSkip_ = false, autoLast_ = false; std::uint64_t autoAt_ = 0, autoPass_ = 0, autoTold_ = 0, autoSay_ = 0; Vec3 autoTo_{}, autoGoal_{}; std::uint32_t autoStyle_ = 0; int autoPassed_ = 0;
void AutoGo(int kind) {
    if (!ctx_.inVehicle || (kind == 1 && !A::IS_WAYPOINT_ACTIVE())) { autoOn_ = 0; WswSay(kind == 1 ? "GET IN A CAR AND SET A WAYPOINT FIRST" : "GET IN A CAR FIRST", 3000); return; }
    const Feature* s = W8F("auto.speed");
    autoWas_ = static_cast<float>(s ? s->i : 80), autoSkip_ = W8On("auto.skip"), autoOn_ = kind, autoV_ = autoWas_ / 3.6f, autoStyle_ = autoSkip_ ? kW8Skip : kW8Calm, autoAt_ = 0, autoPass_ = 0, autoTold_ = 0, autoLast_ = false;
    A::SET_DRIVER_ABILITY(ctx_.ped, 1.0f), A::SET_DRIVER_AGGRESSIVENESS(ctx_.ped, autoSkip_ ? 1.0f : 0.0f);
    if (kind == 1) autoGoal_ = autoTo_ = A::_GET_WAYPOINT_COORDS();
    else A::TASK_VEHICLE_DRIVE_WANDER(ctx_.ped, ctx_.veh, autoV_, autoStyle_, false);
}
void AutoTick(std::uint64_t now) {
    if (!autoOn_ || now < autoAt_) return;
    autoAt_ = now + 200;
    if (!ctx_.inVehicle) { autoOn_ = 0; return; }
    const Feature* s = W8F("auto.speed");
    if (s && (static_cast<float>(s->i) != autoWas_ || W8On("auto.skip") != autoSkip_)) { AutoGo(autoOn_); return; }
    if (autoOn_ != 1) return;
    const Vec3 p = A::GET_ENTITY_COORDS(ctx_.veh, true), f0 = A::GET_ENTITY_FORWARD_VECTOR(ctx_.veh), f = W8Norm(V(f0.x, f0.y, 0), V(0, 1, 0)), r = V(f.y, -f.x, 0);
    if (A::IS_WAYPOINT_ACTIVE()) { const Vec3 g = A::_GET_WAYPOINT_COORDS(); if (Dist2(g, autoGoal_) > 25.0f) autoGoal_ = g, autoTold_ = 0; }
    if (Dist2(p, autoGoal_) < 14.0f * 14.0f) { autoOn_ = 0, A::CLEAR_PED_TASKS(ctx_.ped, false, false); return; }
    const float mine = A::GET_ENTITY_SPEED(ctx_.veh);
    float want = autoWas_ / 3.6f;
    std::vector<Vec3> line;
    const bool led = GpsLine(p, 260.0f, 8.0f, &line);
    const bool last = !led || line.size() < 24;
    const Vec3 to = last ? autoGoal_ : line[22];
    const float left = std::sqrt(Dist2(p, autoTo_));
    const bool off = led && autoTold_ && Dist2(p, line[0]) > 22.0f * 22.0f;
    if (!autoTold_ || (last && !autoLast_) || (!last && left < 95.0f) || (off && now > autoTold_ + 4000)) {
        autoTo_ = to, autoLast_ = last, autoTold_ = now;
        A::TASK_VEHICLE_DRIVE_TO_COORD(ctx_.ped, ctx_.veh, to, std::max(6.0f, autoV_), 0, 0u, static_cast<std::int32_t>(autoStyle_), last ? 10.0f : 4.0f, -1.0f);
    }
    bool straight = led;
    if (led) for (std::size_t i = 2; i + 2 < line.size(); ++i) {
        const Vec3 a = W8Sub(line[i], line[i - 2]), b = W8Sub(line[i + 2], line[i]);
        const float turn = std::fabs(std::remainder(std::atan2(b.y, b.x) - std::atan2(a.y, a.x), 6.2831853f)), far_ = static_cast<float>(i) * 8.0f;
        if (turn > 0.35f && far_ < 110.0f) straight = false;
        if (turn < 0.12f) continue;
        const float hold = std::max(5.5f, std::sqrt(7.0f * 16.0f / turn));
        want = std::min(want, std::sqrt(hold * hold + 2.0f * 5.5f * std::max(0.0f, far_ - 10.0f)));
    }
    if (last) want = std::min(want, std::max(6.0f, std::sqrt(2.0f * 4.0f * std::max(1.0f, std::sqrt(Dist2(p, autoGoal_)) - 8.0f)) + 3.0f));
    std::uint32_t style = autoSkip_ ? kW8Skip : kW8Calm;
    if (autoSkip_) {
        bool slow = false, free = straight; float near_ = 1e9f, its = 0;
        for (const Ref& v : Nearby(ctx_, SHVI_ENTITY_VEHICLE, 120.0f, false, 80)) {
            if (Same(v, ctx_.veh)) continue;
            const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(v, true), p), w = W8Vel(v);
            const float ahead = W8Dot(q, f), side = W8Dot(q, r), way = W8Dot(w, f);
            if (std::fabs(q.z) > 6.0f) continue;
            if (ahead > 2.0f && ahead < 14.0f + mine * 2.2f && std::fabs(side) < 1.9f && way > -1.0f && way < want - 2.5f && ahead < near_) slow = true, near_ = ahead, its = std::max(0.0f, way);
            if (side < -1.6f && side > -7.5f && ahead > -8.0f && ahead < (way < -1.0f ? 40.0f + (mine - way) * 3.5f : 30.0f)) free = false;
        }
        if (slow && free && now >= autoPass_) autoPass_ = now + 3500, ++autoPassed_;
        if (now < autoPass_) style = kW8Pass;
        else if (slow && near_ < 7.0f + mine * 1.1f) want = std::min(want, std::max(its + 1.0f, 3.0f));
    }
    if (style != autoStyle_) autoStyle_ = style, A::SET_DRIVE_TASK_DRIVING_STYLE(ctx_.ped, style);
    if (std::fabs(want - autoV_) > 0.8f) autoV_ = want, A::SET_DRIVE_TASK_CRUISE_SPEED(ctx_.ped, want);
    if (now > autoSay_) { autoSay_ = now + 30000; char b[150]; std::snprintf(b, sizeof(b), "trainer: autopilot: %s, %.0f m left, %.0f km/h of %.0f, passed %d", led ? "on the map's line" : "NO LINE, own way", std::sqrt(Dist2(p, autoGoal_)), mine * 3.6f, want * 3.6f, autoPassed_); Log(b); }
}
static int SizeWrite(unsigned long long e, float extra) {
    __try {
        const float* m = reinterpret_cast<const float*>(e + 0x40);
        for (int r = 0; r < 3; ++r) { const float n = m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]; if (!(n > 0.9f && n < 1.1f)) return 0; }
        float *a = reinterpret_cast<float*>(e + 0x5C), *b = reinterpret_cast<float*>(e + 0x6C);
        if (!(*a > -0.95f && *a < 1.05f && *b > -0.95f && *b < 1.05f)) return 0;
        *a = extra, *b = extra;
        return 1;
    } __except (1) { return 0; }
}
struct SzHit { Ref r; std::uint64_t until; };
std::vector<SzHit> szHits_; int szPeople_ = 0, szCars_ = 0, szWalls_ = 0;
void SizeSolid(float s, std::uint64_t now) {
    if (s < 1.04f) return;
    const Ref car = ctx_.veh;
    Vec3 mn = V(-1, -2.3f, -0.7f), mx = V(1, 2.3f, 0.8f);
    ModelDims(ModelOf(car), &mn, &mx);
    const Vec3 f = W8Norm(A::GET_ENTITY_FORWARD_VECTOR(car), V(0, 1, 0)), r = W8Norm(W8Cross(f, V(0, 0, 1)), V(1, 0, 0)), at = A::GET_ENTITY_COORDS(car, true);
    const Vec3 was = W8Vel(car);
    Vec3 v = was;
    const float hx = (mx.x - mn.x) * 0.5f * s, hy = (mx.y - mn.y) * 0.5f * s, top = mx.z * s, mid = (mn.z + mx.z) * 0.5f * s;
    const Vec3 c = Add(at, Add(Mul(f, (mn.y + mx.y) * 0.5f * s), Mul(r, (mn.x + mx.x) * 0.5f * s)));
    const float reach = std::sqrt(hx * hx + hy * hy) + 7.0f;
    for (std::size_t i = szHits_.size(); i-- > 0;) if (now > szHits_[i].until) szHits_.erase(szHits_.begin() + static_cast<std::ptrdiff_t>(i));
    for (const Ref& p : Nearby(ctx_, SHVI_ENTITY_PED, reach, true, 40)) {
        if (W8Mine(p) || A::IS_PED_IN_ANY_VEHICLE(p, true, false, false)) continue;
        const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(p, false), c);
        const float x = W8Dot(q, r), y = W8Dot(q, f);
        if (std::fabs(x) > hx + 0.3f || std::fabs(y) > hy + 0.3f || q.z > top + 0.8f || q.z < mn.z * s - 1.0f) continue;
        bool done = false;
        for (const SzHit& h : szHits_) done = done || Same(h.r, p);
        const float fast = W8Len(v);
        if (done || fast < 1.0f) continue;
        szHits_.push_back({p, now + 700}), ++szPeople_;
        const bool side = hx - std::fabs(x) < hy - std::fabs(y);
        const Vec3 out = side ? Mul(r, x < 0 ? -1.0f : 1.0f) : Mul(f, y < 0 ? -1.0f : 1.0f);
        W8Knock(p, Add(Add(Mul(v, 0.9f), Mul(out, 2.0f)), V(0, 0, std::min(5.0f, 1.0f + fast * 0.15f))));
        if (fast > 5.0f && !A::IS_ENTITY_DEAD(p)) A::APPLY_DAMAGE_TO_PED(p, static_cast<int>(std::min(150.0f, fast * 5.0f)), 0, ctx_.ped, false, 0x5595784Fu);
    }
    std::vector<Vec3> cars;
    for (const Ref& o : Nearby(ctx_, SHVI_ENTITY_VEHICLE, reach + 14.0f, true, 30)) {
        const Vec3 oc = A::GET_ENTITY_COORDS(o, true), q = W8Sub(oc, c);
        cars.push_back(oc);
        Vec3 on = V(-1, -2.3f, -0.7f), ox = V(1, 2.3f, 0.8f);
        ModelDims(ModelOf(o), &on, &ox);
        const Vec3 of = W8Norm(A::GET_ENTITY_FORWARD_VECTOR(o), V(0, 1, 0));
        const float a = std::fabs(W8Dot(of, f)), d = std::fabs(W8Dot(of, r)), x = W8Dot(q, r), y = W8Dot(q, f);
        const float inX = hx + ox.x * a + ox.y * d - std::fabs(x), inY = hy + ox.y * a + ox.x * d - std::fabs(y);
        if (inX <= 0 || inY <= 0 || q.z > top + 1.0f || q.z < mn.z * s - 2.0f) continue;
        if (A::IS_ENTITY_ATTACHED_TO_ENTITY(o, car)) continue;
        const bool side = inX < inY;
        const Vec3 out = side ? Mul(r, x < 0 ? -1.0f : 1.0f) : Mul(f, y < 0 ? -1.0f : 1.0f);
        const Vec3 ov = W8Vel(o);
        const float want = std::max(0.0f, W8Dot(v, out)) + std::min(5.0f, (side ? inX : inY) * 4.0f), has = W8Dot(ov, out);
        if (has >= want) continue;
        A::SET_ENTITY_VELOCITY(o, Add(ov, Mul(out, want - has)));
        const float into = W8Dot(v, out);
        if (into > 1.0f) v = W8Sub(v, Mul(out, into * 0.06f));
        ++szCars_;
    }
    const float ahead = W8Dot(v, f), aside = W8Dot(v, r);
    aimQuiet_ = true;
    auto wall = [&](const Vec3& dir, float body, float more, float speed, const Vec3& off) {
        const float far_ = more + speed * 0.08f;
        const Vec3 from = Add(Add(at, off), Add(Mul(dir, body), V(0, 0, std::max(0.5f, mid))));
        Vec3 h{}, n{};
        if (!AimHit(from, dir, &h) || W8Len(W8Sub(h, from)) > far_) return;
        for (const Vec3& o : cars) if (W8Len(W8Sub(o, h)) < 4.5f) return;
        if (!W8Surface(from, dir, &h, &n) || std::fabs(n.z) > 0.5f) return;
        n = W8Norm(V(n.x, n.y, 0), Mul(dir, -1.0f));
        const float in = W8Dot(v, n), back = std::clamp((more - W8Len(W8Sub(h, from))) * 3.0f, 0.0f, 3.0f);
        if (in < back) v = Add(v, Mul(n, back - in)), ++szWalls_;
    };
    if (std::fabs(ahead) > 0.3f) {
        const Vec3 dir = Mul(f, ahead < 0 ? -1.0f : 1.0f);
        const float edge = ahead < 0 ? -mn.y : mx.y;
        for (const float k : {-0.85f, 0.0f, 0.85f}) wall(dir, edge, edge * (s - 1.0f), std::fabs(ahead), Mul(r, hx * k));
    }
    if (W8Len(v) > 0.3f) for (const float k : {-1.0f, 1.0f}) wall(Mul(r, k), mx.x, mx.x * (s - 1.0f), std::max(0.0f, aside * k), Mul(f, ahead < 0 ? -hy * 0.5f : hy * 0.5f));
    aimQuiet_ = false;
    if (W8Len(W8Sub(v, was)) > 0.05f) A::SET_ENTITY_VELOCITY(car, v);
}
Ref szCar_{}; bool szSaid_ = false; std::uint64_t szLog_ = 0;
void SizeTick() {
    const Feature* f = W8F("w8.vsize");
    const bool on = f && f->i != 100 && ctx_.inVehicle && W8Here();
    if (Valid(szCar_) && (!on || !Same(szCar_, ctx_.veh))) {
        if (A::DOES_ENTITY_EXIST(szCar_)) if (void* e = shvi::entity_ptr(szCar_)) SizeWrite(reinterpret_cast<unsigned long long>(e), 0.0f);
        szCar_ = Ref{};
    }
    if (!on) placehook::car.store(0, std::memory_order_relaxed);
    if (!on) return;
    void* e = shvi::entity_ptr(ctx_.veh);
    if (!e) return;
    const int ok = SizeWrite(reinterpret_cast<unsigned long long>(e), static_cast<float>(f->i) / 100.0f - 1.0f);
    if (ok) szCar_ = ctx_.veh, placehook::extra.store(static_cast<float>(f->i) / 100.0f - 1.0f, std::memory_order_relaxed);
    placehook::car.store(ok ? reinterpret_cast<std::uint64_t>(e) : 0, std::memory_order_relaxed);
    if (ok) SizeSolid(static_cast<float>(f->i) / 100.0f, GetTickCount64());
    if (const std::uint64_t now = GetTickCount64(); now > szLog_) { if (szLog_) Log("trainer: vehicle size: kept at " + std::to_string(placehook::carHits.load()) + " placings; hit people " + std::to_string(szPeople_) + ", cars " + std::to_string(szCars_) + ", walls " + std::to_string(szWalls_)); szLog_ = now + 30000; }
    if (!szSaid_) szSaid_ = true, Log(ok ? "trainer: vehicle size: written" : "trainer: vehicle size: this car's numbers look different, left alone");
}
int dvCam_ = 0, dvKind_ = 0; Vec3 dvPos_{}; Ref dvCar_{}; std::uint64_t dvAsk_ = 0, idleAt_ = 0;
void DriveCamEnd() {
    { std::lock_guard<std::mutex> l(wardhook::dvStep.mu); wardhook::dvStep.cam = nullptr; }
    if (dvCam_ > 0) {
        A::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
        if (A::DOES_CAM_EXIST(dvCam_)) A::SET_CAM_ACTIVE(dvCam_, false), A::DESTROY_CAM(dvCam_, false);
    }
    dvCam_ = 0, dvKind_ = 0;
}
void DriveCamTick(std::uint64_t now) {
    if (now >= idleAt_) {
        idleAt_ = now + 200;
        if (W8On("w8.noidle") && A::IS_CINEMATIC_IDLE_CAM_RENDERING() && shvi::native_exists("_0x2C3F3E766539A5C9")) RawNative("_0x2C3F3E766539A5C9", {});
    }
    struct Way { float side, back, up, ahead, look, fov, ease; };
    static constexpr Way k[] = {{}, {0, 5.2f, 1.1f, 6, 0.7f, 62, 9}, {0, 11.5f, 4.2f, 5, 0.5f, 55, 5}, {5, 24, 21, 4, 0, 42, 1.6f}, {0, 9, 8.5f, 7, 0, 58, 3.2f}, {0, 0, 30, 0.01f, 0, 50, 6},
                                {0, -0.6f, 1.05f, 30, 0.6f, 68, 0}, {-1.25f, 1.7f, 0.2f, 12, 0.3f, 66, 0}, {0, -4.6f, 1.0f, -8, 0.6f, 55, 0}, {4.6f, 0, 0.7f, 0, 0.3f, 60, 0}, {-0.7f, 3.4f, 1.9f, 9, 0.7f, 60, 12}};
    const Feature* f = W8F("w8.drivecam");
    const int kind = f && f->i > 0 && f->i < static_cast<int>(std::size(k)) && ctx_.inVehicle && W8Here() && !leoCam_ && !fc_.on && !StudioOn() && mechCam_ <= 0 && !(wardhook::mechMine.load() && wardhook::menuUp.load()) && !poEye_.stage ? f->i : 0;
    if (!kind) { if (dvCam_) DriveCamEnd(); return; }
    FcSteady();
    const Way& w = k[kind];
    static int said = 0;
    if (said != kind) said = kind, Log("trainer: driving camera " + std::to_string(kind) + " asked for");
    const Vec3 c = A::GET_ENTITY_COORDS(ctx_.veh, true), d = A::GET_ENTITY_FORWARD_VECTOR(ctx_.veh);
    Vec3 mn = V(-1, -2.3f, -0.7f), mx = V(1, 2.3f, 0.8f);
    ModelDims(ModelOf(ctx_.veh), &mn, &mx);
    const float extraY = std::clamp(mx.y - 2.4f, 0.0f, 9.0f), extraZ = std::clamp(mx.z - 0.9f, 0.0f, 5.0f), extraX = std::clamp(mx.x - 1.0f, 0.0f, 3.0f);
    const float n = std::max(0.01f, std::sqrt(d.x * d.x + d.y * d.y));
    const Vec3 fw = V(d.x / n, d.y / n, 0), rt = V(fw.y, -fw.x, 0);
    const float back = w.back + (w.back > 1 ? extraY : w.back < -1 ? -extraY : 0), up = w.up + extraZ * (w.ease > 0 ? 1.0f : 0.8f), side = w.side + (w.side > 0 ? extraX : w.side < 0 ? -extraX : 0);
    const Vec3 at = V(c.x - fw.x * back + rt.x * side, c.y - fw.y * back + rt.y * side, c.z + up);
    const Vec3 to = V(c.x + fw.x * w.ahead, c.y + fw.y * w.ahead, c.z + w.look + (w.ease > 0 ? extraZ * 0.5f : 0));
    if (dvCam_ <= 0 || dvKind_ != kind || !Same(dvCar_, ctx_.veh) || !A::DOES_CAM_EXIST(dvCam_)) {
        if (now < dvAsk_ || !FxOwner()) return;
        dvAsk_ = now + 500;
        if (dvCam_ > 0 && A::DOES_CAM_EXIST(dvCam_)) A::SET_CAM_ACTIVE(dvCam_, false), A::DESTROY_CAM(dvCam_, false);
        dvCam_ = A::CREATE_CAMERA(0x019286A9u, false);
        if (dvCam_ <= 0) { dvCam_ = 0; Log("trainer: driving camera: the game made none"); return; }
        dvKind_ = kind, dvCar_ = ctx_.veh, dvPos_ = W8Sub(at, c);
        A::SET_CAM_COORD(dvCam_, at, false), A::SET_CAM_FOV(dvCam_, w.fov);
        const bool every = DvJoin(at);
        if (w.ease <= 0 && !every) {
            A::ATTACH_CAM_TO_ENTITY(dvCam_, ctx_.veh, V(side, -back, up), true);
            A::POINT_CAM_AT_ENTITY(dvCam_, ctx_.veh, V(kind == 7 ? side : 0.0f, w.ahead, w.look), true);
        }
        A::SET_CAM_ACTIVE(dvCam_, true);
        A::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
        Log(every ? "trainer: driving camera: moves with every picture" : "trainer: driving camera: moved by the menu's ticks");
    }
    float z = 0;
    const float floor_ = w.ease > 0 && VgGround(at.x, at.y, c.z + 4.0f, &z) ? z + 0.4f : -1000.0f;
    {
        auto& q = wardhook::dvStep;
        std::lock_guard<std::mutex> l(q.mu);
        q.car = reinterpret_cast<std::uint64_t>(shvi::entity_ptr(ctx_.veh)), q.until = now + 600;
        q.side = side, q.back = back, q.up = up, q.ahead = w.ahead, q.look = w.look + (w.ease > 0 ? extraZ * 0.5f : 0), q.lookSide = kind == 7 ? side : 0.0f, q.ease = w.ease, q.floor = floor_, q.above = kind == 5;
        if (q.cam.load() && now < q.seen.load() + 400) return;
    }
    if (w.ease <= 0 || now < dvAsk_) return;
    const float a = 1.0f - std::exp(-w.ease * std::clamp(ctx_.dt, 0.001f, 0.1f));
    dvPos_ = Add(dvPos_, Mul(W8Sub(W8Sub(at, c), dvPos_), a));
    Vec3 pos = Add(c, dvPos_);
    pos.z = std::max(pos.z, floor_);
    const Vec3 l = W8Norm(W8Sub(to, pos), fw);
    A::SET_CAM_COORD(dvCam_, pos, false);
    A::SET_CAM_ROT(dvCam_, V(std::asin(std::clamp(l.z, -1.0f, 1.0f)), 0.0f, kind == 5 ? std::atan2(-fw.x, fw.y) : std::atan2(-l.x, l.y)), 2, false);
}
bool DvJoin(const Vec3& at) {
    auto& s = wardhook::fcStep; auto& q = wardhook::dvStep;
    std::lock_guard<std::mutex> l(q.mu);
    q.cam = nullptr, q.fresh = true, q.seen = 0;
    if (!s.ready.load() || !s.resolve) return false;
    void* cam = s.resolve(static_cast<unsigned>(dvCam_));
    const auto p = reinterpret_cast<unsigned long long>(cam);
    unsigned long long vt = 0, step = 0;
    if (!cam || !vicat::SnapRead(&vt, p, 8) || !vicat::SnapRead(&step, vt + 0xF0, 8) || (step != s.base + 0x0157B8D0u && step != s.base + 0x041622E0u)) return false;
    float place[4] = {}; std::int16_t tile[2] = {};
    if (!vicat::SnapRead(place, p + 0x50, 16)) return false;
    std::memcpy(tile, place + 3, 4);
    if (std::fabs(place[0] + tile[0] * 32.0f - at.x) + std::fabs(place[1] + tile[1] * 32.0f - at.y) + std::fabs(place[2] - at.z) > 0.2f) return false;
    q.handle = static_cast<unsigned>(dvCam_), q.cam = cam;
    return true;
}
struct Tornado { bool on = false; Vec3 at{}; float turn = 0, head = 0, low = 0; std::uint64_t next = 0, fxAt = 0; int fx[10] = {}; } tor_;
struct TorThrown { Ref r; std::uint64_t until; };
std::uint64_t torWind_ = 0;
std::vector<TorThrown> torOut_; std::vector<Ref> torPeds_, torCars_; std::uint64_t torList_ = 0;
static constexpr std::uint32_t kCoreFx = 0xC27BFEA1u;
void TornadoFx(std::uint64_t now, bool off) {
    if (!FxOwner()) return;
    if (off) { for (int& h : tor_.fx) if (h > 0) A::REMOVE_PARTICLE_FX(h, true), h = 0; return; }
    if (now < tor_.fxAt || !shvi::native_exists("_0x98DF1D7AC33CD18C")) return;
    tor_.fxAt = now + 45;
    A::REQUEST_NAMED_PTFX_ASSET(static_cast<std::int32_t>(kCoreFx));
    if (!(RawNative("HAS_NAMED_PTFX_ASSET_LOADED", {kCoreFx})[0] & 0xFF)) return;
    const bool drawn = WorldThere();
    if (drawn && now > torWind_) {
        torWind_ = now + 900;
        const float a = W8Rand(0, 6.28f);
        W8Shoot(kFxCore, std::rand() & 1 ? "sp_region_debris_dust_swirl" : "region_debris_generic", V(tor_.at.x + std::cos(a) * 7.0f, tor_.at.y + std::sin(a) * 7.0f, tor_.at.z + 0.6f), 2.0f);
    }
    static const std::uint32_t kSmoke = vicat::Joaat("veh_engine_smoke_plane"), kDirt = vicat::Joaat("veh_air_downwash_dirt");
    for (int i = 0; i < (drawn ? 2 : 10); ++i) {
        const float h = i < 2 ? 0.4f : 2.0f + static_cast<float>(i - 2) * 5.0f, r = i < 2 ? 2.5f : 1.2f + h * 0.26f, a = tor_.turn * (1.0f - 0.03f * static_cast<float>(i)) + static_cast<float>(i) * 2.4f;
        const Vec3 p = V(tor_.at.x + std::cos(a) * r, tor_.at.y + std::sin(a) * r, tor_.at.z + h);
        if (tor_.fx[i] > 0) { A::SET_PARTICLE_FX_LOOPED_OFFSETS(tor_.fx[i], p, V(0, 0, 0)); continue; }
        A::USE_PARTICLE_FX_ASSET(static_cast<std::int32_t>(kCoreFx));
        const int got = static_cast<int>(RawNative("_0x98DF1D7AC33CD18C", {i < 2 ? kDirt : kSmoke, PackXY(p), shvi_f2u(p.z), 0, 0, W8f(i < 2 ? 3.0f : 3.0f + 0.35f * static_cast<float>(i)), 0, 0, 0, 0, 0})[0]);
        if (got > 0) tor_.fx[i] = got;
    }
}
// The ground near the height the tornado has: not a roof or a truck above it. Only without that, higher up.
float TornadoLow(const Vec3& at, float none) {
    float z = 0;
    if (VgGround(at.x, at.y, at.z + 1.5f, &z) && z > at.z - 12.0f) return z;
    return VgGround(at.x, at.y, at.z + 6.0f, &z) ? z : none;
}
void TornadoTick(std::uint64_t now) {
    const bool on = W8On("w8.tornado") && Valid(ctx_.ped);
    if (!on) {
        if (tor_.on) tor_.on = false, torOut_.clear();
        if (std::any_of(std::begin(tor_.fx), std::end(tor_.fx), [](int h) { return h > 0; })) TornadoFx(now, true);
        return;
    }
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    if (!tor_.on || W8Len(W8Sub(tor_.at, me)) > 220.0f) {
        const Vec3 f = A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped);
        WorldNeeds();
        tor_.on = true, tor_.at = V(me.x + f.x * 45.0f, me.y + f.y * 45.0f, me.z - 1.0f), tor_.head = W8Rand(0, 6.28f);
        tor_.low = tor_.at.z = TornadoLow(tor_.at, me.z - 1.0f);
    }
    const Feature* s = W8F("w8.tornadopower");
    const float k = static_cast<float>(s ? s->i : 5) / 5.0f, dt = std::clamp(ctx_.dt, 0.0f, 0.1f), reach = 14.0f + 8.0f * k;
    tor_.turn += dt * 5.5f, tor_.head += W8Rand(-1.0f, 1.0f) * dt * 1.5f;
    const Vec3 home = W8Sub(me, tor_.at);
    if (W8Len(home) > 70.0f) tor_.head = std::atan2(home.y, home.x) + 0.6f;
    tor_.at.x += std::cos(tor_.head) * 6.0f * dt, tor_.at.y += std::sin(tor_.head) * 6.0f * dt;
    if (now >= tor_.next) { tor_.next = now + 200, tor_.low = TornadoLow(tor_.at, me.z - 1.0f); }
    tor_.at.z += std::clamp(tor_.low - tor_.at.z, -10.0f * dt, 10.0f * dt);
    TornadoFx(now, false);
    if (now >= torList_) { torList_ = now + 250; torPeds_ = Nearby(ctx_, SHVI_ENTITY_PED, 120.0f, true, 160), torCars_ = Nearby(ctx_, SHVI_ENTITY_VEHICLE, 120.0f, true, 120); }
    std::erase_if(torOut_, [&](const TorThrown& t) { return now > t.until; });
    int most = 46;
    for (int part = 0; part < 2; ++part) for (const Ref& r : part ? torCars_ : torPeds_) {
        if (most <= 0) return;
        if (!A::DOES_ENTITY_EXIST(r) || W8Mine(r) || Same(r, ctx_.veh) || std::any_of(torOut_.begin(), torOut_.end(), [&](const TorThrown& t) { return Same(t.r, r); })) continue;
        const Vec3 p = A::GET_ENTITY_COORDS(r, true);
        const float dx = p.x - tor_.at.x, dy = p.y - tor_.at.y, h = p.z - tor_.at.z, d = std::sqrt(dx * dx + dy * dy);
        if (d > reach || h < -4.0f || h > 48.0f) continue;
        --most;
        if (!part && !A::IS_PED_RAGDOLL(r)) W8Fall(r);
        const float x = d > 0.1f ? dx / d : 1.0f, y = d > 0.1f ? dy / d : 0.0f;
        if (h > 34.0f) {
            A::SET_ENTITY_VELOCITY(r, V((x - y) * 22.0f * k, (y + x) * 22.0f * k, 6.0f));
            torOut_.push_back({r, now + 5000});
            continue;
        }
        const float in = std::clamp((d - (3.0f + h * 0.2f)) * 1.4f, -8.0f, 12.0f), spin = (12.0f + 13.0f * (1.0f - d / reach)) * std::min(1.6f, k + 0.2f);
        A::SET_ENTITY_VELOCITY(r, V(-y * spin - x * in, x * spin - y * in, (part ? 7.0f : 10.0f) * std::min(1.8f, k + 0.1f) * (1.0f - 0.5f * d / reach)));
    }
}
std::uint64_t qkEnd_ = 0, qkNext_ = 0, qkLine_ = 0, qkWall_ = 0;
void QuakeStart() {
    const Feature* t = W8F("w8.quaketime");
    const std::uint64_t now = GetTickCount64();
    qkEnd_ = now + 1000ull * static_cast<std::uint64_t>(t ? t->i : 15), qkNext_ = 0, qkLine_ = now + 500, qkWall_ = now + 1200;
    WorldNeeds();
}
void QuakeCracks(std::uint64_t now, float k) {
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    if (now >= qkLine_) {
        const bool first = qkLine_ && crk_.empty() && crkRun_.empty();
        qkLine_ = now + static_cast<std::uint64_t>(W8Rand(700, 1300) / std::max(0.5f, k));
        const Vec3 f = A::GET_ENTITY_FORWARD_VECTOR(ctx_.ped);
        const float r = W8Rand(2.6f, 3.6f) + 0.7f * k, ahead = std::atan2(f.y, f.x);
        const int n = first ? 7 : 3 + std::rand() % 4;
        // A house, a wall or a drop may be where a crack should begin: then it is tried closer by, or somewhere else.
        // Most of them open in front of the player, where they are seen.
        for (int again = 0; again < 6; ++again) {
            const float back = first ? std::max(0.0f, 6.0f - 1.5f * again) : 1.0f;
            const float a = first ? ahead : W8Rand(0, 1) < 0.65f ? ahead + W8Rand(-1.1f, 1.1f) : W8Rand(0, 6.283f);
            const float d = first ? 12.0f - 1.2f * again : W8Rand(5.0f, 30.0f), w = first ? a + (again % 2 ? -1.35f : 1.35f) : W8Rand(0, 6.283f);
            const Vec3 dir = V(std::cos(w), std::sin(w), 0), mid = V(me.x + std::cos(a) * d, me.y + std::sin(a) * d, me.z);
            Vec3 at{}, up{}, next{}, nup{};
            if (!W8Floor(V(mid.x - dir.x * r * back, mid.y - dir.y * r * back, me.z), 2.5f, &at, &up) || std::fabs(at.z - me.z) > 7.0f) continue;
            // The first two pieces find ground too, so that it does not end where it began.
            if (!W8Floor(Add(at, Mul(dir, r)), 1.6f, &next, &nup) || std::fabs(next.z - at.z) > r * 0.45f || nup.z < 0.8f) continue;
            if (!W8Floor(Add(at, Mul(dir, r * 3.0f)), 1.6f, &next, &nup) || std::fabs(next.z - at.z) > r * 0.9f || nup.z < 0.8f) continue;
            CrackRun(at, dir, n, r, std::clamp(0.45f + 0.35f * k, 0.5f, 1.2f), 0.0f);
            break;
        }
    }
    if (now >= qkWall_) {
        qkWall_ = now + 650;
        const float a = W8Rand(0, 6.283f);
        CrackWall(V(me.x, me.y, me.z + 0.9f), V(std::cos(a), std::sin(a), 0.03f), 38.0f, 0.0f);
    }
}
void QuakeTick(std::uint64_t now) {
    CrackTick(now);
    if (qkEnd_ && W8Here()) { const Feature* p = W8F("w8.quakepower"); QuakeCracks(now, static_cast<float>(p ? p->i : 5) / 5.0f); }
    if (!qkEnd_ || now < qkNext_) return;
    if (now > qkEnd_ || !W8Here()) { qkEnd_ = 0; A::STOP_GAMEPLAY_CAM_SHAKING(true); return; }
    qkNext_ = now + static_cast<std::uint64_t>(W8Rand(300, 600));
    const Feature* s = W8F("w8.quakepower");
    const float k = static_cast<float>(s ? s->i : 5) / 5.0f;
    A::SHAKE_GAMEPLAY_CAM(static_cast<std::int32_t>(vicat::Joaat("JOLT_SHAKE")), 0.55f * k);
    for (const Ref& v : Nearby(ctx_, SHVI_ENTITY_VEHICLE, 70.0f, false, 70)) {
        const Vec3 w = W8Vel(v);
        A::SET_ENTITY_VELOCITY(v, V(w.x + W8Rand(-2.2f, 2.2f) * k, w.y + W8Rand(-2.2f, 2.2f) * k, w.z + W8Rand(0.6f, 3.0f) * k));
    }
    int n = 0;
    for (const Ref& p : Nearby(ctx_, SHVI_ENTITY_PED, 60.0f, true, 90)) {
        if (W8Mine(p) || A::IS_ENTITY_DEAD(p) || A::IS_PED_IN_ANY_VEHICLE(p, false, false, false) || W8Rand(0, 1) > 0.25f * k) continue;
        W8Knock(p, V(W8Rand(-2, 2) * k, W8Rand(-2, 2) * k, 1.5f * k));
        if (++n >= 12) break;
    }
}
static constexpr float kObHit = 1.4f;
Vec3 obAt_{}, obN_{}; std::uint64_t obFrom_ = 0; bool obHit_ = false;
float ObSince(std::uint64_t now) const { return obFrom_ ? static_cast<float>(now - obFrom_) / 1000.0f : -1.0f; }
// Where a crater or a portal goes: on the ground, or on a wall `wide` metres to each side that stays. A car, a lamp
// post, a branch or anything else that is thin or can be thrown away takes none; the ground below it does.
void ObSettle(const Vec3& from, float wide, Vec3* at, Vec3* n) {
    static const bool can = exists_("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE") && exists_("GET_SHAPE_TEST_RESULT");
    const auto stays = [&](const Vec3& p) {
        const Vec3 d = W8Norm(W8Sub(p, from), Mul(*n, -1.0f));
        Vec3 h{}, hn{}; Ref what{};
        return FtLook(from, Add(p, Mul(d, 1.5f)), ctx_.ped, &h, &hn, &what) && !Valid(what) && std::fabs(W8Dot(W8Sub(h, *at), *n)) < 0.35f;
    };
    const bool level = n->z > 0.75f;
    bool ok = !can || stays(*at);
    if (can && ok && !level) {
        const Vec3 r = W8Norm(W8Cross(V(0, 0, 1), *n), V(1, 0, 0)), u = W8Cross(*n, r);
        for (const auto& [x, y] : {std::pair{-wide, 0.0f}, std::pair{wide, 0.0f}, std::pair{0.0f, wide}}) ok = ok && stays(Add(*at, Add(Mul(r, x), Mul(u, y))));
    }
    Vec3 g{}, up{};
    if (!ok && W8Floor(*at, 0.5f, &g, &up)) *at = g, *n = up;
}
void OrbitalStrike() {
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir();
    Vec3 at{}, n{};
    if (obFrom_ && ObSince(GetTickCount64()) < 2.5f) return;
    if (!W8Surface(cam, d, &at, &n)) { WswSay("ORBITAL STRIKE: AIM AT SOMETHING CLOSER", 2500); return; }
    ObSettle(cam, 1.5f, &at, &n);
    if (W8Len(W8Sub(at, A::GET_ENTITY_COORDS(ctx_.ped, true))) < 9.0f) { WswSay("ORBITAL STRIKE: THAT IS TOO CLOSE TO YOU", 2500); return; }
    WorldNeeds();
    obAt_ = at, obN_ = n, obFrom_ = GetTickCount64(), obHit_ = false;
    for (int i = 0; i < 5; ++i) { const float a = W8Rand(0, 6.28f); W8Shoot(kFxCore, "mtl_debris_gravel_heavy", V(at.x + std::cos(a) * 2.5f, at.y + std::sin(a) * 2.5f, at.z + 0.2f), 1.5f, 250 + 220ull * i); }
}
void OrbitalTick(std::uint64_t now) {
    if (!obFrom_) return;
    const float t = ObSince(now);
    if (t > 6.0f) { obFrom_ = 0; return; }
    if (obHit_ || t < kObHit) return;
    obHit_ = true;
    const Vec3 at = obAt_, me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    int i = 0;
    for (const float h : {0.5f, 5.0f, 12.0f}) fxBooms_.push_back({now + static_cast<std::uint64_t>(i++) * 70, V(at.x, at.y, at.z + h), 1, 2.0f, 1.2f});
    for (int r = 0; r < 6; ++r) fxBooms_.push_back({now + 180 + static_cast<std::uint64_t>(r) * 30, V(at.x + std::cos(r * 1.047f) * 6.0f, at.y + std::sin(r * 1.047f) * 6.0f, at.z + 0.4f), 1, 1.5f, 0.6f});
    const Vec3 low = V(at.x, at.y, at.z + 0.3f);
    W8Shoot(kFxBang, "exp_grd_breach", low, 2.5f), W8Shoot(kFxBang, "exp_grd_generic_lrg", low, 2.0f), W8Shoot(kFxBang, "sp_exp_smoke_spears", low, 2.5f), W8Shoot(kFxBang, "sp_exp_spark_trails", low, 2.5f), W8Shoot(kFxBang, "mtl_exp_concrete", low, 2.5f);
    W8Shoot(kFxBang, "sp_exp_spark_trails", V(at.x, at.y, at.z + 4.0f), 2.0f, 150), W8Shoot(kFxBang, "exp_post_generic_lrg", low, 2.0f, 500), W8Shoot(kFxCore, "region_embers", V(at.x, at.y, at.z + 2.0f), 2.0f, 700);
    for (int ring = 0; ring < 3; ++ring) for (int k = 0; k < 8; ++k) {
        const float a = k * 0.785f + ring * 0.4f, r = 8.0f + ring * 9.0f;
        W8Shoot(ring ? kFxEnt : kFxBang, ring ? "ent_dst_dust_gen" : "sp_mtl_exp_concrete_collision_dust", V(at.x + std::cos(a) * r, at.y + std::sin(a) * r, at.z + 0.4f), 2.0f, 90ull + 210ull * ring);
    }
    if (shvi::native_exists("FORCE_LIGHTNING_FLASH")) A::FORCE_LIGHTNING_FLASH();
    A::SHAKE_GAMEPLAY_CAM(static_cast<std::int32_t>(vicat::Joaat("JOLT_SHAKE")), std::clamp(60.0f / std::max(12.0f, W8Len(W8Sub(at, me))), 0.4f, 3.0f));
    if (obN_.z > 0.75f) {
        crk_.push_back({at, obN_, W8Norm(W8Sub(V(1, 0, 0), Mul(obN_, obN_.x)), V(1, 0, 0)), 9.0f, 1.2f, 1.0f, 2 + (std::rand() & 1), 0, now, now + 100000, 0.22f});
        for (int k = 0; k < 6; ++k) { const float a = k * 1.047f + W8Rand(-0.3f, 0.3f); CrackRun(V(at.x + std::cos(a) * 6.5f, at.y + std::sin(a) * 6.5f, at.z), V(std::cos(a), std::sin(a), 0), 3 + std::rand() % 3, W8Rand(2.4f, 3.3f), 0.7f, 0.6f, 150); }
        for (int k = 0; k < 6; ++k) { const float a = k * 1.047f + 0.5f; CrackWall(V(at.x, at.y, at.z + 1.4f), V(std::cos(a), std::sin(a), 0), 26.0f, 0.5f); }
    } else crk_.push_back({at, obN_, W8Norm(W8Cross(obN_, V(0.0f, 0.0f, 1.0f)), V(1, 0, 0)), 5.0f, 0.6f, 1.0f, 2, 0, now, now + 100000, 0.22f});
    for (const Ref& p : Nearby(ctx_, SHVI_ENTITY_PED, 120.0f, true, 120)) {
        const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(p, true), at); const float far_ = W8Len(q);
        if (far_ > 26.0f || W8Mine(p)) continue;
        const Vec3 o = W8Norm(V(q.x, q.y, 0), V(1, 0, 0)); const float k = 1.0f - far_ / 30.0f;
        W8Knock(p, V(o.x * 20.0f * k, o.y * 20.0f * k, 9.0f * k));
    }
    for (const Ref& c : Nearby(ctx_, SHVI_ENTITY_VEHICLE, 120.0f, true, 80)) {
        const Vec3 q = W8Sub(A::GET_ENTITY_COORDS(c, true), at); const float far_ = W8Len(q);
        if (far_ > 28.0f || (ctx_.inVehicle && Same(c, ctx_.veh))) continue;
        const Vec3 o = W8Norm(V(q.x, q.y, 0), V(1, 0, 0)); const float k = 1.0f - far_ / 32.0f;
        A::SET_ENTITY_VELOCITY(c, V(o.x * 17.0f * k, o.y * 17.0f * k, 8.0f * k));
    }
}
static constexpr struct { unsigned rva; unsigned char b[16]; } kVaultFn[6] = {
    {0x04FBBE70u, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x08, 0x00, 0x75, 0x23, 0x81, 0xE1}}, {0x01360120u, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
    {0x03AE8940u, {0x48, 0x83, 0xEC, 0x48, 0x48, 0x8B, 0x05, 0xED, 0xE4, 0x06, 0x07, 0x48, 0x85, 0xC0, 0x74, 0x39}}, {0x005E8200u, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x30, 0xC5, 0xF8}},
    {0x03AE9520u, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x89, 0xCE, 0x48}}, {0x04E929D0u, {0x81, 0xE1, 0xFF, 0xFF, 0x3F, 0x00, 0x81, 0xF9, 0xFF, 0xFF, 0x3F, 0x00, 0x74, 0x3B, 0x48, 0x8B}}};
unsigned char* vaFn_[6] = {}; int vaState_ = 0; unsigned vaSlot_ = 0; std::uint64_t vaNext_ = 0;
static std::uint64_t VaultHash(unsigned char* info, unsigned id) {
    __try { const auto i = reinterpret_cast<unsigned long long (*)(unsigned)>(info)(id); return i > 0x10000 ? *reinterpret_cast<unsigned long long*>(i + 0x60) : 0; } __except (1) { return ~0ull; }
}
static int VaultOpen(unsigned char* const* fn, unsigned id) {
    static const unsigned kFree[3] = {0, 0, 1}, kOver[3] = {1, 0, 0};
    __try {
        const auto comp = reinterpret_cast<unsigned long long (*)(unsigned)>(fn[0])(id);
        if (comp < 0x10000 || *reinterpret_cast<unsigned char*>(comp + 0x7E) != 3) return 0;
        const auto lock = *reinterpret_cast<unsigned long long*>(comp + 0x40);
        if (lock < 0x10000) return 0;
        float r = reinterpret_cast<float (*)(unsigned long long)>(fn[4])(comp);
        if (!(r > -2.0f && r < 2.0f)) r = 0;
        if (r >= 0.97f || r <= -0.97f) return 0;
        const auto layer = reinterpret_cast<void (*)(unsigned long long, unsigned, const unsigned*, unsigned)>(fn[1]);
        for (unsigned i = 0; i <= 10; ++i) layer(lock, i, kFree, 0);
        layer(lock, 11, kOver, 0);
        const auto ratio = reinterpret_cast<void (*)(unsigned long long, float, unsigned, unsigned)>(fn[3]);
        if (r > -0.05f && r < 0.05f) reinterpret_cast<void (*)(unsigned long long, float, unsigned, unsigned)>(fn[2])(comp, 1.0f, 1, 7), ratio(lock, 1.0f, 0, 7);
        else ratio(lock, r < 0 ? -1.0f : 1.0f, 0, 7);
        return 1;
    } __except (1) { return -1; }
}
void VaultTick(std::uint64_t now) {
    quietbank::on.store(W8On("w8.vaultquiet"), std::memory_order_relaxed);
    if (!W8On("w8.vault") || vaState_ < 0 || now < vaNext_ || !W8Here()) return;
    vaNext_ = now + 60;
    if (!vaState_) {
        vaState_ = 1;
        for (int i = 0; i < 6; ++i) if (!(vaFn_[i] = vicat::GameAt(kVaultFn[i].rva, kVaultFn[i].b, 16))) vaState_ = -1;
        if (vaState_ < 0) { Log("trainer: vaults: the game's door code looks different, off"); WswSay("BANK VAULTS: NOT POSSIBLE ON THIS BUILD", 3500); return; }
    }
    struct Pool { std::uint64_t data; std::uint32_t size, count; std::uint8_t pad[24]; std::uint64_t flags; std::uint32_t mask, pad2; } p{};
    std::uint64_t at = 0;
    if (!vicat::QuietRead(&at, reinterpret_cast<std::uint64_t>(mny::Base()) + 0x0ABBE2E8ull, 8) || !at || !vicat::QuietRead(&p, at, sizeof(p))) return;
    if (p.data < 0x10000 || p.flags < 0x10000 || p.size < 0xA0 || p.size > 0x4000 || p.count < 0x40 || p.count > 0x8000) return;
    const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    for (int n = 0; n < 500; ++n, ++vaSlot_) {
        if (vaSlot_ >= p.count) { vaSlot_ = 0; break; }
        std::uint32_t fl = 0;
        if (!vicat::QuietRead(&fl, p.flags + vaSlot_ * 4ull, 4) || (~fl & p.mask)) continue;
        unsigned char o[0xA0];
        if (!vicat::QuietRead(o, p.data + std::uint64_t(vaSlot_) * p.size, sizeof(o))) continue;
        float q[3]; std::int16_t far[2]; std::uint64_t model = 0; std::uint32_t id = 0, mid = 0;
        std::memcpy(q, o + 0x70, 12), std::memcpy(far, o + 0x7C, 4), std::memcpy(&model, o + 0x20, 8), std::memcpy(&id, o + 0x9C, 4);
        const float dx = q[0] + far[0] * 32.0f - me.x, dy = q[1] + far[1] * 32.0f - me.y, dz = q[2] - me.z;
        if (!(dx * dx + dy * dy + dz * dz < 81.0f) || model < 0x10000 || !vicat::QuietRead(&mid, model + 0x5C, 4)) continue;
        const std::uint64_t h = VaultHash(vaFn_[5], mid);
        if (h == ~0ull) { vaState_ = -1; return; }
        if (h != 0x88F8E77793317CE0ull && h != 0xEE9320A659DC5F42ull) continue;
        const int r = VaultOpen(vaFn_, id);
        if (r < 0) { vaState_ = -1; Log("trainer: vaults: the game's door code failed, off until the next start"); return; }
        if (r > 0) Log("trainer: vaults: one opened"), vaNext_ = now + 1500;
    }
}
#include "trainer_wave08b.inc"
