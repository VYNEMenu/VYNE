struct OeThing { Ref r{}; float wide = 1.0f, high = 1.0f; bool loose = false, ghost = false, mine = false, car = false, was = false, moved = false; int alpha = 255; };
std::vector<OeThing> oeThings_;
OeThing oeNext_;
enum { OH_NONE = -1, OH_MOVE = 0, OH_TURN = 3, OH_SIZE = 6, OH_ALL = 9, OH_BODY = 10 };
struct ObjEdit {
    Ref sel{}, hover{}, before{};
    ModelKey want = 0, last = 0, dims = 0;
    Vec3 mn{}, mx{}, dropAt{}, dropN{}; bool drop = false, keep = false, pick = false;
    Vec3 at{}, ax[3]{}; float wide = 1.0f, high = 1.0f;
    Vec3 wasAt{}, wasAx[3]{}; float wasWide = 1.0f, wasHigh = 1.0f; bool back = false;
    int hot = OH_NONE, pull = OH_NONE; float from = 0, spin = 0; Vec3 grab{}; float gx = 0, gy = 0, px0 = 0, py0 = 0; bool moved = false;
    std::uint64_t end = 0, hoverAt = 0, out = 0;
    unsigned keys = 0, pad = 0xFFFFu; bool lmb = false, look = false, rmb = false, began = false; std::uint64_t rAt = 0; POINT lookFrom{};
    int mode = 0;
    std::string note;
};
ObjEdit oe_;
bool oeEnter_ = false;
struct OeGone { Ref r; std::uint64_t from, next; int tries; bool car; };
std::vector<OeGone> oeGone_;
bool OeWanted() { const Feature* f = Find("obj.editor"); return f && f->on; }
static bool OeKey(int vk) { return mny::GameFocused() && (GetAsyncKeyState(vk) & 0x8000); }
bool OeOn() { return fc_.on && OeWanted(); }
bool OeLeft(const Ref& r) { return Valid(r) && A::DOES_ENTITY_EXIST(r); }
std::map<ModelKey, const char*> oeNames_;
std::string OeName(ModelKey m) {
    auto& all = oeNames_;
    if (all.empty()) EnsurePedNames();
    if (all.empty() && hashNs_ >= 0) for (const auto& q : kPropsAll) all.emplace(PedKey(q.name), q.name);
    const auto it = all.find(m);
    return it == all.end() ? std::string("Object") : DrPretty(it->second);
}
static std::string DrPretty(std::string s) {
    for (const char* p : {"prop_am_", "prop_", "mint_"}) if (s.rfind(p, 0) == 0) { s.erase(0, std::strlen(p)); break; }
    for (char& c : s) if (c == '_') c = ' ';
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}
static unsigned long long DrArchetype(ModelKey k) {
    return DrKnown() ? DrFind(k) : 0;
}
static bool DrKnown() {
    static int ok = 0;
    unsigned char* b = reinterpret_cast<unsigned char*>(mny::Base());
    static constexpr unsigned char kM[16] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x85, 0xC9, 0x74, 0x4B, 0x44, 0x8B, 0x15}, kD[13] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x0F, 0xB6, 0x81, 0x84, 0x00, 0x00, 0x00, 0xA8};
    if (!b) return false;
    if (!ok) { ok = !std::memcmp(b + 0xBF810, kM, 12) && !std::memcmp(b + 0x4E91330, kD, 13) ? 1 : -1; if (ok < 0) Log("trainer: object browser: another build of the game, no pictures of objects"); }
    return ok > 0;
}
static unsigned long long DrFind(ModelKey k) {
    unsigned char* b = reinterpret_cast<unsigned char*>(mny::Base());
    __try { return reinterpret_cast<unsigned long long (*)(unsigned long long, unsigned*, unsigned char)>(b + 0xBF810)(k, nullptr, 0); } __except (1) { return 0; }
}
static unsigned long long DrShape(unsigned long long archetype) {
    unsigned char* b = reinterpret_cast<unsigned char*>(mny::Base());
    if (!b || archetype < 0x10000) return 0;
    __try { return reinterpret_cast<unsigned long long (*)(unsigned long long)>(b + 0x4E91330)(archetype); } __except (1) { return 0; }
}
static unsigned long long DrModelShape(ModelKey k) {
    unsigned char* b = reinterpret_cast<unsigned char*>(mny::Base());
    if (!b || !k) return 0;
    void* lock = b + 0xAAD44E0;
    reinterpret_cast<void (*)(void*)>(b + 0x4B40)(lock);
    const unsigned long long d = DrShape(DrArchetype(k));
    reinterpret_cast<void (*)(void*)>(b + 0x4D9DAB0)(lock);
    return d;
}
bool OeReal(const Ref& r) {
    if (!OeLeft(r)) return false;
    const bool car = A::IS_ENTITY_A_VEHICLE(r);
    if (!car && !A::IS_ENTITY_AN_OBJECT(r)) return false;
    if (car && ctx_.inVehicle && Same(r, ctx_.veh)) return false;
    for (const OeGone& g : oeGone_) if (Same(g.r, r)) return false;
    if (exists_("IS_ENTITY_VISIBLE") && !A::IS_ENTITY_VISIBLE(r)) return false;
    bool mine = false; for (const OeThing& t : oeThings_) mine = mine || (t.mine && Same(t.r, r));
    if (!mine && exists_("GET_ENTITY_ALPHA") && A::GET_ENTITY_ALPHA(r) < 25) return false;
    unsigned long long hand = 0; const auto e = reinterpret_cast<unsigned long long>(shvi::entity_ptr(r));
    if (!e || !vicat::SnapRead(&hand, e + 0x28, 8) || hand < 0x10000) return false;
    return car || pedmesh::ObjShows(DrModelShape(ModelOf(r)));
}
bool OeAxes(const Ref& r, Vec3* at, Vec3 ax[3]) {
    *at = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r, V(0, 0, 0));
    for (int a = 0; a < 3; ++a) ax[a] = W8Norm(W8Sub(A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(r, V(a == 0 ? 8.0f : 0.0f, a == 1 ? 8.0f : 0.0f, a == 2 ? 8.0f : 0.0f)), *at), V(a == 0, a == 1, a == 2));
    return std::isfinite(at->x + ax[0].x + ax[1].y + ax[2].z);
}
void OeDims(ModelKey m) {
    if (oe_.dims == m) return;
    oe_.dims = m, oe_.mn = V(-0.25f, -0.25f, -0.25f), oe_.mx = V(0.25f, 0.25f, 0.25f);
    Vec3 a{}, b{};
    ModelDims(m, &a, &b);
    if (std::isfinite(a.x + a.y + a.z + b.x + b.y + b.z) && b.x > a.x && b.y > a.y && b.z > a.z && b.x - a.x < 400.0f && b.y - a.y < 400.0f && b.z - a.z < 400.0f) oe_.mn = a, oe_.mx = b;
}
Vec3 OeLocal(float x, float y, float z) const { return Add(Add(Mul(oe_.ax[0], x * oe_.wide), Mul(oe_.ax[1], y * oe_.wide)), Mul(oe_.ax[2], z * oe_.high)); }
Vec3 OeCorner(int i) const { return OeLocal(i & 1 ? oe_.mx.x : oe_.mn.x, i & 2 ? oe_.mx.y : oe_.mn.y, i & 4 ? oe_.mx.z : oe_.mn.z); }
Vec3 OeMid() const { return OeLocal((oe_.mn.x + oe_.mx.x) * 0.5f, (oe_.mn.y + oe_.mx.y) * 0.5f, (oe_.mn.z + oe_.mx.z) * 0.5f); }
OeThing* OeKnown(const Ref& r) { for (OeThing& t : oeThings_) if (Same(t.r, r)) return &t; return nullptr; }
static int OeOwnDrawing(unsigned long long e) {
    static constexpr unsigned char kSig[17] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x3D, 0x36, 0xC6, 0x55, 0x08};
    unsigned char* b = reinterpret_cast<unsigned char*>(mny::Base());
    if (!b || e < 0x10000) return -1;
    unsigned long long hand = 0; short mark = 0;
    if (!vicat::SnapRead(&hand, e + 0x28, 8)) return -1;
    if (hand < 0x10000) return 0;
    if (!vicat::SnapRead(&mark, hand + 0x14, 2)) return -1;
    if (mark >= 0) return 0;
    if (std::memcmp(b + 0x143EAB0, kSig, sizeof(kSig))) return -1;
    void* lock = b + 0xAAD44E0;
    reinterpret_cast<void (*)(void*)>(b + 0x4B40)(lock);
    int ok = 1;
    __try { reinterpret_cast<void (*)(unsigned long long)>(b + 0x143EAB0)(e); } __except (1) { ok = -1; }
    reinterpret_cast<void (*)(void*)>(b + 0x4D9DAB0)(lock);
    return ok;
}
bool OeFree(const Ref& r) {
    if (!OeLeft(r) || A::IS_ENTITY_A_VEHICLE(r)) return OeLeft(r);
    const int k = OeOwnDrawing(reinterpret_cast<unsigned long long>(shvi::entity_ptr(r)));
    if (k) Log(std::string("trainer: object: ") + (k > 0 ? "it was drawn together with others, now on its own" : "it can't be drawn on its own, left where it is"));
    return k >= 0;
}
static bool OeSizeWrite(unsigned long long e, float wide, float high) {
    __try {
        const float* m = reinterpret_cast<const float*>(e + 0x40);
        for (int r = 0; r < 3; ++r) { const float n = m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]; if (!(n > 0.9f && n < 1.1f)) return false; }
        float *a = reinterpret_cast<float*>(e + 0x5C), *b = reinterpret_cast<float*>(e + 0x6C);
        if (!(*a > -0.999f && *a < 60.0f && *b > -0.999f && *b < 60.0f)) return false;
        if (*a != wide - 1.0f) *a = wide - 1.0f;
        if (*b != high - 1.0f) *b = high - 1.0f;
        return true;
    } __except (1) { return false; }
}
void OeSizes() {
    int n = 0;
    for (const OeThing& t : oeThings_) {
        if (n >= placehook::kMost || (t.wide == 1.0f && t.high == 1.0f) || !OeLeft(t.r)) continue;
        const auto e = reinterpret_cast<unsigned long long>(shvi::entity_ptr(t.r));
        if (!e || !OeSizeWrite(e, t.wide, t.high)) continue;
        placehook::things[n].wide.store(t.wide - 1.0f, std::memory_order_relaxed), placehook::things[n].high.store(t.high - 1.0f, std::memory_order_relaxed), placehook::things[n].who.store(e, std::memory_order_relaxed), ++n;
    }
    placehook::thingsN.store(n, std::memory_order_release);
}
static Vec3 OeAngles(const Vec3 ax[3]) {
    const float sp = std::clamp(ax[1].z, -1.0f, 1.0f), pitch = std::asin(sp);
    if (std::fabs(sp) > 0.9999f) return V(pitch, 0.0f, std::atan2(ax[0].y, ax[0].x));
    return V(pitch, std::atan2(-ax[0].z, ax[2].z), std::atan2(-ax[1].x, ax[1].y));
}
void OeWrite() {
    if (!OeFree(oe_.sel) || !std::isfinite(oe_.at.x + oe_.at.y + oe_.at.z)) return;
    A::SET_ENTITY_ROTATION(oe_.sel, OeAngles(oe_.ax), 2, true);
    A::SET_ENTITY_COORDS_NO_OFFSET(oe_.sel, oe_.at, false, false, false, -1.0f);
    if (OeThing* t = OeKnown(oe_.sel)) t->wide = oe_.wide, t->high = oe_.high, t->moved = true;
    OeSizes();
}
void OeOn2(const Vec3& at, const Vec3& n) {
    float out = -1e9f;
    for (int i = 0; i < 8; ++i) out = std::max(out, -W8Dot(OeCorner(i), n));
    const Vec3 mid = OeMid();
    oe_.at = Add(W8Sub(at, W8Sub(mid, Mul(n, W8Dot(mid, n)))), Mul(n, out));
}
void OeRead() {
    Vec3 at{}, ax[3]; if (!OeAxes(oe_.sel, &at, ax)) return;
    oe_.at = at; for (int i = 0; i < 3; ++i) oe_.ax[i] = ax[i];
}
void OeSwitches(const OeThing& t) {
    if (Feature* f = Find("obj.loose")) f->on = t.loose;
    if (Feature* f = Find("obj.solid")) f->on = t.ghost;
    if (Feature* f = Find("obj.alpha")) f->i = t.alpha;
}
void OeSelect(const Ref& r, bool fresh) {
    if (Same(r, oe_.sel) && Valid(oe_.sel)) return;
    OeLeave();
    if (!OeLeft(r)) return;
    if (!OeFree(r)) { oe_.note = "That one is part of the map", oe_.out = GetTickCount64() + 2500; return; }
    TakeIt(r, true, true);
    OeThing* t = OeKnown(r);
    if (!t) {
        if (oeThings_.size() > 2500) oeThings_.erase(oeThings_.begin());
        OeThing n; n.r = r, n.mine = fresh, n.car = A::IS_ENTITY_A_VEHICLE(r);
        n.was = !n.car && exists_("_IS_ENTITY_FROZEN") && A::_IS_ENTITY_FROZEN(r), n.loose = !fresh && !n.was;
        oeThings_.push_back(n), t = &oeThings_.back();
    }
    oe_.sel = grab_ = r, oe_.last = ModelOf(r), oe_.wide = t->wide, oe_.high = t->high, oe_.back = false;
    OeDims(oe_.last), OeRead();
    FrzSet(r, true);
    if (!fresh) OeSwitches(*t);
}
void OeApply() {
    OeThing* t = OeLeft(oe_.sel) ? OeKnown(oe_.sel) : nullptr;
    if (!t) {
        const Feature *l = Find("obj.loose"), *g = Find("obj.solid"), *a = Find("obj.alpha");
        oeNext_.loose = l && l->on, oeNext_.ghost = g && g->on, oeNext_.alpha = a ? a->i : 255;
        return;
    }
    const Feature *loose = Find("obj.loose"), *ghost = Find("obj.solid"), *alpha = Find("obj.alpha");
    t->loose = loose && loose->on, t->ghost = ghost && ghost->on;
    if (alpha && alpha->i != t->alpha) t->alpha = alpha->i, A::SET_ENTITY_ALPHA(t->r, t->alpha, false);
    A::SET_ENTITY_COLLISION(t->r, !t->ghost, false, false);
}
void OeLeave() {
    const Ref r = oe_.sel;
    OeThing* const k = OeLeft(r) ? OeKnown(r) : nullptr;
    const bool fall = k && k->loose && !k->ghost && (k->moved || k->mine);
    if (fall) OeLift(*k);
    const Vec3 mid = Add(oe_.at, OeMid());
    float half = 0; for (int i = 0; i < 8; ++i) half = std::max(half, std::fabs(W8Sub(OeCorner(i), OeMid()).z));
    oe_.sel = Ref{}, oe_.pull = oe_.hot = OH_NONE, oe_.back = false;
    OeSwitches(oeNext_);
    if (!OeLeft(r)) return;
    const OeThing* t = OeKnown(r);
    A::SET_ENTITY_COLLISION(r, !(t && t->ghost), false, false);
    if (!t || !t->loose) return;
    if (!fall) { if (!t->ghost) FrzSet(r, false); return; }
    std::erase_if(oeFall_, [&](const OeFallen& f) { return Same(f.r, r); });
    oeFall_.push_back({r, mid, half, GetTickCount64(), 0, 0, false, t->car});
}
struct OeFallen { Ref r; Vec3 from; float half; std::uint64_t at, next; int tries; bool free, car; };
std::vector<OeFallen> oeFall_;
void OeLift(const OeThing& t) {
    Vec3 at{}, n{}; Ref what{}; const Vec3 mid = Add(oe_.at, OeMid());
    float low = 0; for (int i = 0; i < 8; ++i) low = std::max(low, std::fabs(W8Sub(OeCorner(i), OeMid()).z));
    if (!OeTrace(Add(mid, V(0, 0, 0.2f)), V(0, 0, -1), low + 1.5f, oe_.sel, &at, &n, &what)) return;
    const float gap = mid.z - low - at.z, want = t.car ? 0.45f : 0.06f;
    if (gap < want) oe_.at.z += want - gap, OeWrite();
}
void OeFree2(const Ref& r) {
    FrzSet(r, false);
    if (exists_("SET_ENTITY_DYNAMIC")) A::SET_ENTITY_DYNAMIC(r, true);
    if (exists_("ACTIVATE_PHYSICS")) A::ACTIVATE_PHYSICS(r);
}
void OeRemove(Ref r) {
    if (!OeLeft(r)) return;
    if (Same(r, oe_.sel)) oe_.sel = Ref{}, oe_.pull = OH_NONE, OeSwitches(oeNext_);
    if (Same(r, grab_)) grab_ = Ref{};
    if (Same(r, oe_.hover)) oe_.hover = Ref{};
    const bool car = A::IS_ENTITY_A_VEHICLE(r);
    std::erase_if(oeThings_, [&](const OeThing& t) { return Same(t.r, r); });
    A::SET_ENTITY_COLLISION(r, false, false, false);
    if (exists_("SET_ENTITY_VISIBLE")) A::SET_ENTITY_VISIBLE(r, false);
    oeGone_.push_back({r, GetTickCount64(), 0, 0, car});
}
static bool OeDeleteNow(void* e) {
    static constexpr unsigned char kSig[13] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0xE8, 0x63, 0x0F, 0x48, 0x03};
    unsigned char* b = reinterpret_cast<unsigned char*>(mny::Base());
    if (!b || !e || std::memcmp(b + 0x19BB030, kSig, 9)) return false;
    void* lock = b + 0xAAD44E0;
    reinterpret_cast<void (*)(void*)>(b + 0x4B40)(lock);
    bool ok = true;
    __try { reinterpret_cast<void (*)(void*)>(b + 0x19BB030)(e); } __except (1) { ok = false; }
    reinterpret_cast<void (*)(void*)>(b + 0x4D9DAB0)(lock);
    return ok;
}
void OeGoneTick(std::uint64_t now) {
    if (oeGone_.empty()) return;
    FcSteady();
    const bool owner = FxOwner();
    for (std::size_t i = oeGone_.size(); i-- > 0;) {
        OeGone& g = oeGone_[i];
        if (!OeLeft(g.r)) {
            if (g.tries != 1) Log("trainer: object: removed after " + std::to_string(g.tries) + " tries");
            oeGone_.erase(oeGone_.begin() + static_cast<std::ptrdiff_t>(i)); continue;
        }
        if (now < g.next) continue;
        if (owner) {
            ++g.tries, g.next = now + 60;
            TakeIt(g.r, true, true);
            Ref v = g.r;
            if (g.car) A::DELETE_VEHICLE(shvi_p2u(&v)); else A::DELETE_OBJECT(shvi_p2u(&v));
        }
        if (now > g.from + 1500 && !g.car && OeLeft(g.r)) {
            const bool did = OeDeleteNow(shvi::entity_ptr(g.r));
            Log(std::string("trainer: object: the game would not remove it (") + (owner ? "a script was running" : "no script was running") + "), removed directly: " + (did ? "asked" : "no"));
            g.next = now + 1500, ++g.tries;
        }
        if (now > g.from + 9000) Log("trainer: object: could not be removed, it stays out of sight and not solid"), oeGone_.erase(oeGone_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}
void OeBack() {
    if (!OeLeft(oe_.sel) || !oe_.back) return;
    std::swap(oe_.at, oe_.wasAt), std::swap(oe_.wide, oe_.wasWide), std::swap(oe_.high, oe_.wasHigh);
    for (int i = 0; i < 3; ++i) std::swap(oe_.ax[i], oe_.wasAx[i]);
    OeWrite();
}
bool OeBusy() { return oe_.want || propWait_ || retry_.active; }
void OeExpect(ModelKey m, bool hands) { oe_.want = m, oe_.before = lastSpawned_, oe_.pick = hands, oe_.end = GetTickCount64() + 60000; }
void OeDrop(ModelKey m, const Vec3& at, const Vec3& n, bool keepTurn) {
    if (!m || OeBusy()) return;
    oe_.dropAt = at, oe_.dropN = n, oe_.drop = true, oe_.keep = keepTurn;
    spawnAt_ = 0;
    PropSpawnKey(m, OeName(m).c_str());
    if (!oe_.want) oe_.drop = false;
}
void OeCopy() {
    if (!OeLeft(oe_.sel)) return;
    if (A::IS_ENTITY_A_VEHICLE(oe_.sel)) { oe_.note = "Cars come from the Vehicle Spawner", oe_.out = GetTickCount64() + 2500; return; }
    const Vec3 mid = Add(oe_.at, OeMid());
    const float side = std::max({(oe_.mx.x - oe_.mn.x) * oe_.wide, (oe_.mx.y - oe_.mn.y) * oe_.wide, 0.1f}) * 1.05f;
    Vec3 to = Add(mid, Mul(woCam_.right, side)); to.z -= W8Dot(OeMid(), V(0, 0, 1)) * 0.0f;
    oe_.wasWide = oe_.wide, oe_.wasHigh = oe_.high;
    OeDrop(ModelOf(oe_.sel), to, V(0, 0, 0), true);
}
void OeGround() {
    if (!OeLeft(oe_.sel)) return;
    Vec3 at{}, n{}; Ref what{};
    const Vec3 mid = Add(oe_.at, OeMid());
    if (!OeTrace(Add(mid, V(0, 0, 0.3f)), V(0, 0, -1), 200.0f, oe_.sel, &at, &n, &what)) return;
    OeKeep(), OeOn2(V(mid.x, mid.y, at.z), V(0, 0, 1)), OeWrite();
}
void OeStraight() {
    if (!OeLeft(oe_.sel)) return;
    OeKeep();
    const float yaw = std::atan2(-oe_.ax[1].x, oe_.ax[1].y);
    oe_.ax[0] = V(std::cos(yaw), std::sin(yaw), 0), oe_.ax[1] = V(-std::sin(yaw), std::cos(yaw), 0), oe_.ax[2] = V(0, 0, 1), oe_.wide = oe_.high = 1.0f;
    OeWrite();
}
void OeKeep() { oe_.wasAt = oe_.at, oe_.wasWide = oe_.wide, oe_.wasHigh = oe_.high, oe_.back = true; for (int i = 0; i < 3; ++i) oe_.wasAx[i] = oe_.ax[i]; }
struct OePoint { bool in = false; float x = 0.5f, y = 0.5f; } op_;
static OePoint OePointer() {
    OePoint p; HWND w = GetForegroundWindow(); DWORD pid = 0; POINT q; RECT rc;
    if (!w || (GetWindowThreadProcessId(w, &pid), pid != GetCurrentProcessId()) || !GetCursorPos(&q) || !ScreenToClient(w, &q) || !GetClientRect(w, &rc) || rc.right <= 0 || rc.bottom <= 0) return p;
    p.x = static_cast<float>(q.x) / static_cast<float>(rc.right), p.y = static_cast<float>(q.y) / static_cast<float>(rc.bottom), p.in = p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1;
    return p;
}
Vec3 OeRay(float x, float y) const { return W8Norm(Add(woCam_.ahead, Add(Mul(woCam_.right, (x * 2 - 1) / woCam_.sx), Mul(woCam_.up, (1 - y * 2) / woCam_.sy))), woCam_.ahead); }
bool OeSpot(const Vec3& p, float* x, float* y) const {
    const Vec3 d = W8Sub(p, oeCam_); const float w = W8Dot(d, woCam_.ahead);
    if (w < 0.03f) return false;
    *x = (W8Dot(d, woCam_.right) * woCam_.sx / w + 1) * 0.5f, *y = (1 - W8Dot(d, woCam_.up) * woCam_.sy / w) * 0.5f;
    return true;
}
Vec3 oeCam_{};
float OeDeep(const Vec3& p) const { return W8Dot(W8Sub(p, oeCam_), woCam_.ahead); }
bool oeSteps_ = false;
bool OeStepped() { const bool on = oe_.pull != OH_NONE && OeKey(VK_CONTROL); if (on) oeSteps_ = true; return on; }
bool OeHoldsCtrl() { if (!OeKey(VK_CONTROL)) oeSteps_ = false; return oeSteps_ || (OeOn() && oe_.pull != OH_NONE); }
static float OeRound(float v, float step) { return std::round(v / step) * step; }
bool OeTrace(Vec3 from, const Vec3& dir, float far, const Ref& skip, Vec3* at, Vec3* n, Ref* what) {
    Ref no = skip;
    for (int i = 0; i < 5; ++i) {
        *what = Ref{};
        if (!FtLook(from, Add(from, Mul(dir, far)), no, at, n, what)) return false;
        if (!Valid(*what) || (!A::IS_ENTITY_AN_OBJECT(*what) && !A::IS_ENTITY_A_VEHICLE(*what)) || (!Same(*what, skip) && OeReal(*what))) return true;
        const float gone = W8Len(W8Sub(*at, from)) + 0.05f;
        no = *what, from = Add(from, Mul(dir, gone)), far -= gone;
        if (far < 0.1f) return false;
    }
    return false;
}
Ref OeUnder(const Vec3& dir) {
    Vec3 at{}, n{}; Ref what{};
    const bool hit = OeTrace(oeCam_, dir, 250.0f, Ref{}, &at, &n, &what);
    float near_ = hit ? W8Len(W8Sub(at, oeCam_)) : 250.0f;
    Ref best = hit && OeReal(what) ? what : Ref{};
    for (const OeThing& t : oeThings_) {
        if (!t.ghost || !t.mine || !OeLeft(t.r)) continue;
        Vec3 o{}, ax[3]; if (!OeAxes(t.r, &o, ax)) continue;
        Vec3 mn{}, mx{}; ModelDims(ModelOf(t.r), &mn, &mx);
        const Vec3 d = W8Sub(oeCam_, o); float lo = 0.0f, hi = near_;
        for (int a = 0; a < 3 && lo <= hi; ++a) {
            const float s = W8Dot(d, ax[a]), v = W8Dot(dir, ax[a]), k = a == 2 ? t.high : t.wide, l = (a == 0 ? mn.x : a == 1 ? mn.y : mn.z) * k, h = (a == 0 ? mx.x : a == 1 ? mx.y : mx.z) * k;
            if (std::fabs(v) < 1e-5f) { if (s < l || s > h) hi = -1; continue; }
            const float p = (l - s) / v, q = (h - s) / v; lo = std::max(lo, std::min(p, q)), hi = std::min(hi, std::max(p, q));
        }
        if (lo <= hi && lo > 0.0f) near_ = lo, best = t.r;
    }
    return best;
}
Vec3 OeCentre() const { return Add(oe_.at, OeMid()); }
float OeReach() const { return std::max(0.05f, W8Dot(W8Sub(OeCentre(), oeCam_), woCam_.ahead)) * 0.26f / woCam_.sy; }
bool OeHas(int part) const { return oe_.mode == 0 || (part < OH_TURN ? oe_.mode == 1 : part < OH_SIZE ? oe_.mode == 2 : oe_.mode == 3); }
Vec3 OeRingAt(int a, float t, float r) const { const Vec3 &u = oe_.ax[(a + 1) % 3], &v = oe_.ax[(a + 2) % 3]; return Add(OeCentre(), Add(Mul(u, std::cos(t) * r), Mul(v, std::sin(t) * r))); }
static float OeSeg(float px, float py, float ax, float ay, float bx, float by, float asp) {
    const float x = (bx - ax) * asp, y = by - ay, qx = (px - ax) * asp, qy = py - ay, l = x * x + y * y, k = l > 1e-9f ? std::clamp((qx * x + qy * y) / l, 0.0f, 1.0f) : 0.0f;
    return std::hypot(qx - k * x, qy - k * y);
}
int OeHandle(float px, float py) const {
    const Vec3 c = OeCentre(); const float R = OeReach(), asp = oeAspect_; float cx = 0, cy = 0, x = 0, y = 0;
    if (!OeSpot(c, &cx, &cy)) return OH_NONE;
    int best = OH_NONE; float least = 0.016f;
    const auto see = [&](int part, float d) { if (OeHas(part) && d < least) least = d, best = part; };
    if (std::hypot((px - cx) * asp, py - cy) < 0.014f && OeHas(OH_ALL)) return OH_ALL;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(W8Dot(oe_.ax[a], W8Norm(W8Sub(c, oeCam_), woCam_.ahead))) > 0.985f) continue;
        float bx = 0, by = 0;
        if (OeSpot(Add(c, Mul(oe_.ax[a], R * 1.34f)), &x, &y)) see(OH_SIZE + a, std::hypot((px - x) * asp, py - y) - 0.004f);
        if (OeSpot(Add(c, Mul(oe_.ax[a], R * 0.22f)), &bx, &by) && OeSpot(Add(c, Mul(oe_.ax[a], R * 1.16f)), &x, &y)) see(OH_MOVE + a, OeSeg(px, py, bx, by, x, y, asp));
    }
    for (int a = 0; a < 3; ++a) for (int i = 0; i < 48; ++i) { float bx = 0, by = 0; if (OeSpot(OeRingAt(a, i * 0.1308997f, R * 0.8f), &x, &y) && OeSpot(OeRingAt(a, (i + 1) * 0.1308997f, R * 0.8f), &bx, &by)) see(OH_TURN + a, OeSeg(px, py, x, y, bx, by, asp) + 0.003f); }
    return best;
}
float oeAspect_ = 16.0f / 9.0f;
static bool OeAlong(const Vec3& o, const Vec3& axis, const Vec3& eye, const Vec3& dir, float* t) {
    const Vec3 w = W8Sub(o, eye); const float b = W8Dot(axis, dir), d = W8Dot(axis, w), e = W8Dot(dir, w), k = 1 - b * b;
    if (k < 1e-4f) return false;
    *t = (b * e - d) / k; return std::isfinite(*t);
}
bool OeAngle(int a, const Vec3& dir, float* t) const {
    const Vec3 c = OeCentre(); const float k = W8Dot(dir, oe_.wasAx[a]);
    if (std::fabs(k) < 0.08f) return false;
    const Vec3 p = W8Sub(Add(oeCam_, Mul(dir, W8Dot(W8Sub(c, oeCam_), oe_.wasAx[a]) / k)), c);
    *t = std::atan2(W8Dot(p, oe_.wasAx[(a + 2) % 3]), W8Dot(p, oe_.wasAx[(a + 1) % 3])); return true;
}
void OeGrab(int part, const Vec3& dir, float px, float py) {
    OeKeep();
    oe_.pull = part, oe_.moved = false, oe_.gx = oe_.px0 = px, oe_.gy = oe_.py0 = py, oe_.spin = 0, oe_.from = 0;
    oe_.grab = OeCentre();
    if (part < OH_TURN) { if (!OeAlong(oe_.grab, oe_.ax[part], oeCam_, dir, &oe_.from)) oe_.pull = OH_NONE; }
    else if (part < OH_SIZE) { if (!OeAngle(part - OH_TURN, dir, &oe_.from)) oe_.from = 99.0f; }
    else if (part < OH_ALL) { if (!OeAlong(oe_.grab, oe_.ax[part - OH_SIZE], oeCam_, dir, &oe_.from) || std::fabs(oe_.from) < 1e-3f) oe_.pull = OH_NONE; }
    else if (part == OH_BODY) { float x = 0, y = 0; const Vec3 low = Add(oe_.grab, Mul(V(0, 0, 1), -(oe_.mx.z - oe_.mn.z) * 0.5f * oe_.high)); if (OeSpot(low, &x, &y)) oe_.gx = px - x, oe_.gy = py - y; else oe_.gx = oe_.gy = 0; }
}
void OePull(const Vec3& dir, float px, float py) {
    const int part = oe_.pull; char b[60] = {}; float t = 0;
    if (!oe_.moved && std::hypot((px - oe_.px0) * oeAspect_, py - oe_.py0) < 0.006f) return;
    if (!oe_.moved) oe_.moved = true, A::SET_ENTITY_COLLISION(oe_.sel, false, false, false);
    if (part < OH_TURN) {
        if (!OeAlong(oe_.grab, oe_.wasAx[part], oeCam_, dir, &t)) return;
        t = std::clamp(t - oe_.from, -400.0f, 400.0f); if (OeStepped()) t = OeRound(t, 0.25f);
        oe_.at = Add(oe_.wasAt, Mul(oe_.wasAx[part], t));
        std::snprintf(b, sizeof(b), "%+.2f m", t);
    } else if (part < OH_SIZE) {
        const int a = part - OH_TURN; float add = 0;
        if (oe_.from < 90.0f && OeAngle(a, dir, &t)) add = FcWrap(t - oe_.from), oe_.from = t;
        else { float cx = 0, cy = 0; if (!OeSpot(oe_.grab, &cx, &cy)) return; add = ((px - oe_.px0) * oeAspect_ - (py - oe_.py0)) * 6.0f * (W8Dot(oe_.wasAx[a], woCam_.up) >= 0 ? 1.0f : -1.0f), oe_.px0 = px, oe_.py0 = py; }
        oe_.spin += add;
        const float turn = OeStepped() ? OeRound(oe_.spin, 0.26179939f) : oe_.spin, c = std::cos(turn), s = std::sin(turn); const int u = (a + 1) % 3, v = (a + 2) % 3;
        oe_.ax[a] = oe_.wasAx[a], oe_.ax[u] = Add(Mul(oe_.wasAx[u], c), Mul(oe_.wasAx[v], s)), oe_.ax[v] = Add(Mul(oe_.wasAx[v], c), Mul(oe_.wasAx[u], -s));
        oe_.at = W8Sub(oe_.grab, OeMid());
        std::snprintf(b, sizeof(b), "%+.0f\xC2\xB0", turn * kRadToDeg);
    } else if (part <= OH_ALL) {
        float k = 1.0f;
        if (part == OH_ALL) k = std::exp(((px - oe_.px0) * oeAspect_ - (py - oe_.py0)) * 3.0f);
        else { if (!OeAlong(oe_.grab, oe_.wasAx[part - OH_SIZE], oeCam_, dir, &t)) return; k = t / oe_.from; }
        k = std::clamp(k, 0.02f, 50.0f);
        const bool steps = OeStepped(); const auto sized = [&](float was) { return std::clamp(steps ? std::max(0.1f, OeRound(was * k, 0.1f)) : was * k, 0.05f, 20.0f); };
        if (part != OH_SIZE + 2) oe_.wide = sized(oe_.wasWide);
        if (part >= OH_SIZE + 2) oe_.high = sized(oe_.wasHigh);
        const float low = oe_.mn.z;
        oe_.at = Add(oe_.wasAt, Mul(oe_.ax[2], low * (oe_.wasHigh - oe_.high)));
        if (part == OH_ALL) std::snprintf(b, sizeof(b), "%.2f x", oe_.wide); else std::snprintf(b, sizeof(b), "%.2f x wide, %.2f x high", oe_.wide, oe_.high);
    } else {
        Vec3 at{}, n{}; Ref what{}; const Vec3 d = OeRay(px - oe_.gx, py - oe_.gy);
        if (OeTrace(oeCam_, d, 250.0f, oe_.sel, &at, &n, &what)) { if (OeStepped()) at.x = OeRound(at.x, 0.25f), at.y = OeRound(at.y, 0.25f); OeOn2(at, n); }
        else { const float far = std::clamp(W8Len(W8Sub(oe_.grab, oeCam_)), 1.0f, 150.0f); oe_.at = W8Sub(Add(oeCam_, Mul(d, far)), OeMid()); }
    }
    oe_.note = b, oe_.out = GetTickCount64() + 700;
    OeWrite();
}
bool OeStep(std::uint64_t now, bool menu, FcButtons* pad, float dt) {
    (void)dt;
    wardhook::dropOn.store(OeOn());
    if (!OeOn()) { if (Valid(oe_.sel)) OeLeave(); oe_.hover = Ref{}, oe_.look = oe_.rmb = false, wardhook::dropLook.store(false); return false; }
    FcSteady();
    if (Valid(oe_.sel) && !A::DOES_ENTITY_EXIST(oe_.sel)) oe_.sel = Ref{}, oe_.pull = OH_NONE;
    oeCam_ = FinalCam();
    const bool cam = WoCamera(oeCam_, woCam_);
    op_ = OePointer();
    const mny::Pad p = mny::ReadPad();
    const unsigned b = p.ok ? p.buttons : 0u, was = oe_.pad;
    const bool combo = (b & 0x0300u) || (p.ok && p.lt > 100), typing = DropTyping(), focus = mny::GameFocused() && !menu && !Searching();
    oe_.pad = b;
    const unsigned padHit = combo || !focus ? 0u : b & ~was;
    const bool rt = focus && p.ok && p.rt > 110;
    float sx = 0.0f, sy = 0.0f; FcStick(&sx, &sy);
    const bool mouse = FcMouseMoved(350), keys = OeKey('W') || OeKey('A') || OeKey('S') || OeKey('D');
    if (p.ok && !mouse && !keys && (rt || std::fabs(flypad::lx.load()) + std::fabs(flypad::ly.load()) + std::fabs(sx) + std::fabs(sy) > 0.3f)) drPad_ = true;
    if (OeKey(VK_LBUTTON) || OeKey(VK_RBUTTON) || mouse) drPad_ = false;
    const bool r = focus && OeKey(VK_RBUTTON), busy = oe_.pull != OH_NONE || drDrag_;
    if (oeEnter_) {
        oeEnter_ = false, oe_.look = true, oe_.began = false, oe_.keys = ~0u, oe_.lmb = oe_.rmb = true, GetCursorPos(&oe_.lookFrom);
        if (HWND w = GetForegroundWindow(); w && mny::GameFocused()) { RECT rc; POINT q; if (GetClientRect(w, &rc)) { q.x = rc.right / 2, q.y = static_cast<LONG>(rc.bottom * 0.80f); if (ClientToScreen(w, &q)) oe_.lookFrom = q; } }
    }
    const auto point = [&] { oe_.look = oe_.began = false, wardhook::dropLook.store(false), SetCursorPos(oe_.lookFrom.x, oe_.lookFrom.y); op_ = OePointer(); };
    if (r && !oe_.rmb && !busy) {
        if (oe_.look) point(); else oe_.look = oe_.began = true, oe_.rAt = now, GetCursorPos(&oe_.lookFrom), DropType(false);
        oe_.rmb = true;
    } else if (!r && !busy) {
        if (oe_.began && oe_.look && now > oe_.rAt + 260) point();
        oe_.began = oe_.rmb = false;
    }
    wardhook::dropLook.store(oe_.look);
    if (oe_.look) op_ = {true, 0.5f, 0.5f};
    if (drPad_) op_ = {true, 0.5f, 0.36f};
    if (pad->leave) { pad->leave = false; if (Valid(oe_.sel)) OeLeave(); else DropLeave(); return true; }
    pad->tilt = 0.0f, pad->flat = pad->ice = pad->hud = false; if (rt) pad->pace = 1.0f;
    const bool over = DropOver(op_.x, op_.y);
    static constexpr int kKey[] = {'C', VK_DELETE, 'Z', VK_ESCAPE, 'G', '1', '2', '3', '4', VK_RETURN};
    unsigned down = 0;
    if (focus) for (int i = 0; i < 10; ++i) down |= OeKey(kKey[i]) ? 1u << i : 0u;
    const unsigned hit = typing ? 0u : down & ~oe_.keys;
    oe_.keys = down;
    if (!typing) {
        if ((hit & 2u) || (padHit & 0x4000u)) OeRemove(Valid(oe_.sel) ? oe_.sel : oe_.hover);
        else if ((hit & 1u) || (padHit & 0x8000u)) OeCopy();
        else if (hit & 4u) OeBack();
        else if (hit & 16u) OeGround();
        else if (hit & 8u) { DropLeave(); return true; }
        for (int i = 0; i < 4; ++i) if (hit & (32u << i)) oe_.mode = i;
        if ((hit & 512u) && oe_.look) DrDropAt(drPick_ >= 0 ? drPick_ : drTiles_.empty() ? -1 : drTiles_[0], 0.5f, 0.5f);
        if (padHit & 0x1000u) DrDropAt(drPick_ >= 0 ? drPick_ : drTiles_.empty() ? -1 : drTiles_[0], 0.5f, 0.36f);
        if (drPad_ && (padHit & 0x000Fu)) DropStep((padHit & 1u ? -drCols_ : 0) + (padHit & 2u ? drCols_ : 0) - (padHit & 4u ? 1 : 0) + (padHit & 8u ? 1 : 0));
        if (padHit & 0x0080u) oe_.mode = (oe_.mode + 1) % 4;
    }
    const Vec3 dir = cam ? OeRay(op_.x, op_.y) : V(0, 1, 0);
    const bool l = focus && (drPad_ ? rt : OeKey(VK_LBUTTON)), press = l && !oe_.lmb, free = cam && op_.in && !over && !drDrag_;
    oe_.lmb = l;
    if (oe_.pull != OH_NONE) {
        if (!OeLeft(oe_.sel)) oe_.pull = OH_NONE;
        else if (!l) { if (oe_.moved) OeApply(); else oe_.back = false; oe_.pull = OH_NONE; }
        else if (cam) OePull(dir, op_.x, op_.y);
    } else if (OeLeft(oe_.sel)) {
        oe_.hot = free ? OeHandle(op_.x, op_.y) : OH_NONE;
        if (now >= oe_.hoverAt) OeRead();
    }
    if (oe_.pull == OH_NONE) {
        if (!free) oe_.hover = Ref{};
        else if (press || now >= oe_.hoverAt) oe_.hoverAt = now + 60, oe_.hover = oe_.hot == OH_NONE ? OeUnder(dir) : Ref{};
        if (press && free) {
            if (typing) DropType(false);
            if (OeLeft(oe_.sel) && oe_.hot != OH_NONE) OeGrab(oe_.hot, dir, op_.x, op_.y);
            else if (OeLeft(oe_.hover)) { OeSelect(oe_.hover, false); if (Valid(oe_.sel)) OeGrab(OH_BODY, dir, op_.x, op_.y); }
            else OeLeave();
        }
    }
    return true;
}
bool OeLooking() const { return oe_.look || drPad_; }
void OeFallTick(std::uint64_t now) {
    for (std::size_t i = oeFall_.size(); i-- > 0;) {
        OeFallen& f = oeFall_[i];
        if (!OeLeft(f.r) || Same(f.r, oe_.sel) || now > f.at + 20000) { oeFall_.erase(oeFall_.begin() + static_cast<std::ptrdiff_t>(i)); continue; }
        if (now < f.next) continue;
        f.next = now + 80;
        if (!f.free) {
            A::SET_ENTITY_LOAD_COLLISION_FLAG(f.r, true), A::REQUEST_COLLISION_AT_COORD(f.from);
            Vec3 at{}, n{}; Ref what{};
            const bool solid = A::HAS_COLLISION_LOADED_AROUND_ENTITY(f.r) && OeTrace(Add(f.from, V(0, 0, 0.2f)), V(0, 0, -1), 400.0f, f.r, &at, &n, &what);
            if (solid) f.free = true, f.at = now, OeFree2(f.r);
            else if (now > f.at + 8000) { Log("trainer: object: no solid ground is loaded there, it stays put"); if (OeThing* t = OeKnown(f.r)) t->loose = false; f.at = 0; }
            continue;
        }
        const Vec3 mid = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(f.r, V(0, 0, 0));
        if (mid.z > f.from.z - 0.3f) continue;
        Vec3 at{}, n{}; Ref what{};
        if (!OeTrace(V(mid.x, mid.y, f.from.z + 0.3f), V(0, 0, -1), f.from.z + 0.3f - mid.z, f.r, &at, &n, &what) || Valid(what) || at.z < mid.z + 0.15f + f.half * 0.5f) continue;
        ++f.tries;
        Log("trainer: object: it fell through the ground (" + std::to_string(f.from.z - mid.z) + " m), " + (f.tries < 2 ? "put back on top" : "put back and kept still"));
        if (f.tries >= 2) { FrzSet(f.r, true); if (OeThing* t = OeKnown(f.r)) t->loose = false; }
        A::SET_ENTITY_COORDS_NO_OFFSET(f.r, V(mid.x, mid.y, at.z + f.half + (f.car ? 0.6f : 0.3f)), false, false, false, -1.0f);
        A::SET_ENTITY_VELOCITY(f.r, V(0, 0, 0));
        if (f.tries >= 2) f.at = 0;
    }
}
void OeTick(std::uint64_t now) {
    OeFallTick(now);
    PuTick(now);
    OeGoneTick(now);
    if (!oeThings_.empty()) OeSizes(); else if (placehook::thingsN.load()) placehook::thingsN.store(0);
    if (now > oeSweep_) { oeSweep_ = now + 5000; std::erase_if(oeThings_, [&](const OeThing& t) { return !OeLeft(t.r); }); }
    BrowseTick(now);
    if (!oe_.want) return;
    if (hold_.stage == 1 && hold_.model == oe_.want) { oe_.want = 0; return; }
    if (OeLeft(lastSpawned_) && !Same(lastSpawned_, oe_.before) && ModelOf(lastSpawned_) == oe_.want) {
        const Ref r = lastSpawned_;
        CarHold(oe_.want, true);
        oe_.want = 0, grab_ = r;
        PuPlaced(r, now);
        TakeIt(r, true, true);
        if (!oe_.drop) return;
        oe_.drop = false;
        const Vec3 wasAx[3] = {oe_.ax[0], oe_.ax[1], oe_.ax[2]}; const float wide = oe_.wide, high = oe_.high; const bool keep = oe_.keep;
        oe_.keep = false;
        OeSelect(r, true);
        if (keep) { for (int i = 0; i < 3; ++i) oe_.ax[i] = wasAx[i]; oe_.wide = wide, oe_.high = high; }
        else { const float yaw = fc_.on ? fc_.rot.z + 3.14159265f : 0.0f; oe_.ax[0] = V(std::cos(yaw), std::sin(yaw), 0), oe_.ax[1] = V(-std::sin(yaw), std::cos(yaw), 0), oe_.ax[2] = V(0, 0, 1); }
        if (W8Len(oe_.dropN) > 0.5f) OeOn2(oe_.dropAt, oe_.dropN); else oe_.at = W8Sub(oe_.dropAt, OeMid());
        OeWrite(), OeApply();
        if (!OeOn()) OeLeave();
        return;
    }
    if (now > oe_.end || (!propWait_ && !retry_.active && !watch_.active)) {
        if (now > oe_.end || now > oe_.end - 57000) Log("trainer: object: nothing came"), CarHold(oe_.want, true), oe_.want = 0, oe_.drop = false, oe_.note = "That object did not load", oe_.out = now + 3000;
    }
}
std::uint64_t oeSweep_ = 0;
void OeFeatures() {
    using C = Category;
    Toggle(C::Spawn, "obj.editor", "Object Dropper mode", {"SET_ENTITY_COORDS_NO_OFFSET", "SET_ENTITY_ROTATION", "SET_ENTITY_COLLISION", "DELETE_OBJECT", "SET_ENTITY_AS_MISSION_ENTITY", "REQUEST_MODEL"}, Hold::None, [this](Ctx& c, Feature& f) {
        if (f.on) { if (Feature* cam = Find("leo.freecam"); cam && !cam->on) cam->on = true, cam->run(c, *cam); wardhook::menuClose.store(true); DropOpen(); }
        else OeLeave(), DropShut();
    }).guess = true;
    Action(C::Misc, "leo.objects", "Object Dropper mode", {}, [this](Ctx& c, Feature&) { if (Feature* f = Find("obj.editor")) f->on = !f->on, f->run(c, *f); });
    Toggle(C::Spawn, "obj.loose", "Physics", {"SET_ENTITY_COLLISION"}, Hold::None, [this](Ctx&, Feature&) { OeApply(); }).guess = true;
    Toggle(C::Spawn, "obj.solid", "No collision", {"SET_ENTITY_COLLISION"}, Hold::None, [this](Ctx&, Feature&) { OeApply(); }).guess = true;
    Int(C::Spawn, "obj.alpha", "See-through (255 = solid)", {"SET_ENTITY_ALPHA"}, 255, 30, 255, 15, [this](Ctx&, Feature&) { OeApply(); }).guess = true;
    Action(C::Spawn, "obj.clearmine", "Remove every object I placed", {"DELETE_OBJECT"}, [this](Ctx&, Feature&) { OeClear(); }).guess = true;
}
void OeClear() {
    int n = 0;
    for (const std::vector<OeThing> all = oeThings_; const OeThing& t : all) if (t.mine && OeLeft(t.r)) OeRemove(t.r), ++n;
    const std::string s = n ? std::to_string(n) + " objects removed" : std::string("You have not placed any object");
    if (OeOn()) oe_.note = s, oe_.out = GetTickCount64() + 2500; else WswSay(SvUp(s), 2500);
}
