static const PropUse* PuFind(ModelKey k) {
    const auto* const e = std::end(kPropUses); const auto* const p = std::lower_bound(std::begin(kPropUses), e, k, [](const PropUse& a, ModelKey b) { return a.model < b; });
    if (p != e && p->model == k) return p;
    for (const PropUse& q : puMore_) if (q.model == k) return &q;
    return nullptr;
}
static inline std::vector<PropUse> puMore_;
static std::string PuText(const PropUse& u) { return std::string(u.kind == 1 ? "Scripts: you can lie down" : u.kind == 2 ? "Scripts: you can lean on it" : "Scripts: you can sit down") + (u.seats > 1 ? ", " + std::to_string(u.seats) + " places" : ""); }
struct PuWait { Ref r; std::uint64_t at; int tries; };
std::vector<PuWait> puWait_;
struct PuPlace { unsigned type; float x, y, z, way; };
template <class T> static T PuRd(unsigned long long at) { T v{}; if (at < 0x10000ull || !vicat::QuietRead(&v, at, sizeof(v))) return T{}; return v; }
static bool PuOwn(unsigned long long e, ModelKey model, std::vector<PuPlace>& out) {
    const unsigned long long def = PuRd<unsigned long long>(e + 0x20);
    if (!def || PuRd<unsigned long long>(def + 0x60) != model) return false;
    unsigned long long size = 0; const auto base = reinterpret_cast<unsigned long long>(vicat::TitleBase(&size));
    unsigned long long n = PuRd<unsigned long long>(def + 0x10);
    for (int i = 0; n && i < 12; ++i) {
        const unsigned long long x = PuRd<unsigned long long>(n); n = PuRd<unsigned long long>(n + 8);
        if (!x || PuRd<unsigned long long>(x) != base + 0x0659DA70ull) continue;
        const unsigned many = PuRd<unsigned>(x + 0x10); const unsigned long long list = PuRd<unsigned long long>(x + 0x18);
        for (unsigned k = 0; k < many && many < 64; ++k) {
            const unsigned long long p = list + 0x50ull * k; const unsigned type = PuRd<unsigned>(p + 8);
            if (std::find(std::begin(kPlayerUses), std::end(kPlayerUses), type) == std::end(kPlayerUses)) continue;
            out.push_back({type, PuRd<float>(p + 0x30), PuRd<float>(p + 0x34), PuRd<float>(p + 0x38), PuRd<float>(p + 0x3C)});
        }
    }
    return true;
}
static int PuThere(unsigned long long e) {
    unsigned long long size = 0; const auto base = reinterpret_cast<unsigned long long>(vicat::TitleBase(&size));
    const unsigned long long pool = PuRd<unsigned long long>(base + 0x0AB7F648ull), at = PuRd<unsigned long long>(pool), used = PuRd<unsigned long long>(pool + 40);
    const unsigned cap = PuRd<unsigned>(pool + 12), free = PuRd<unsigned>(pool + 48);
    if (!at || !used || PuRd<unsigned>(pool + 8) != 128 || !cap || cap > 60000) return -1;
    int n = 0;
    for (unsigned i = 0; i < cap; ++i) if (PuRd<unsigned long long>(at + 128ull * i + 32) == e && (PuRd<unsigned>(used + 4ull * i) & free) == free) ++n;
    return n;
}
void PuPlaced(const Ref& r, std::uint64_t now) { puWait_.push_back({r, now + 1000, 0}); }
void PuTick(std::uint64_t now) {
    for (std::size_t i = 0; i < puWait_.size();) {
        PuWait& w = puWait_[i];
        if (now < w.at) { ++i; continue; }
        const Ref r = w.r; const int tries = w.tries++; bool done = true;
        if (A::DOES_ENTITY_EXIST(r)) {
            const auto e = reinterpret_cast<unsigned long long>(shvi::entity_ptr(r)); const ModelKey k = ModelOf(r);
            std::vector<PuPlace> own;
            if (!PuOwn(e, k, own)) { if (!puBlind_) puBlind_ = true, Log("trainer: object: what you can do at it cannot be read on this build"); }
            else if (!own.empty()) {
                if (!PuFind(k)) puMore_.push_back({k, static_cast<unsigned char>(own.size()), 0});
                const int there = PuThere(e); int made = 0;
                if (there == 0 && tries < 3) done = false, w.at = now + 1000;
                else if (there == 0 && exists_("CREATE_SCENARIO_POINT_HASH_ATTACHED_TO_ENTITY")) for (const PuPlace& p : own) {
                    if (!(std::fabs(p.x) < 30 && std::fabs(p.y) < 30 && std::fabs(p.z) < 30 && std::fabs(p.way) < 7)) continue;
                    const Vec3 at = V(p.x, p.y, p.z);
                    RawNative("CREATE_SCENARIO_POINT_HASH_ATTACHED_TO_ENTITY", {r.lo, r.hi, 0, 0, p.type, PackXY(at), shvi_f2u(at.z), shvi_f2u(p.way), 0, 0, 0}), ++made;
                }
                if (done) Log("trainer: object: " + OeName(k) + ": " + std::to_string(own.size()) + " things to do at it; hung on it by the game " + std::to_string(there) + ", by the menu " + std::to_string(made));
            }
        }
        if (done) puWait_.erase(puWait_.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
}
bool puBlind_ = false;
