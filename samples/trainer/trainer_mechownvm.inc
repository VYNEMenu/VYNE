namespace mechown {
using U = unsigned long long;
constexpr unsigned kCtl = 0x49EA, kBarber = 0x2B93;
constexpr U kCtlHash = 0xA5BEC3F8F6B65BA6ull, kBarberHash = 0x621F871517D46182ull, kScopeHash = 0xFE6A149559940832ull, kFlowHash = 0x9EEFDE7EF99DC8C8ull, kListHash = 0x2BCF501C40424374ull;
struct Parts { U shared = 0, barber = 0, scope = 0, scopeProg = 0, context = 0, list = 0, slot = 0; };
std::mutex g_mu;
Parts g_p;
std::atomic<int> g_find{0};
U R8(U at) { U v = 0; return vicat::SnapRead(&v, at, 8) ? v : 0; }
unsigned R4(U at) { unsigned v = 0; return vicat::SnapRead(&v, at, 4) ? v : 0; }
U TypeOf(U prog, unsigned index, U hash) { const U t = vicat::VmType(prog, index); return t && R8(t + 0x10) == hash ? t : 0; }
constexpr U kTypeBits = 0x00FFFFFFFFFFFFFFull;
bool Is(U obj, U type) { return type && vicat::Plausible(obj) && !(obj & 7) && (R8(obj) & kTypeBits) == type; }
U HashOf(U obj) { const U t = vicat::Plausible(obj) ? R8(obj) & kTypeBits : 0; return vicat::Plausible(t) ? R8(t + 0x10) : 0; }
std::vector<U> Row(U arr, unsigned most = 4096) {
    std::vector<U> v(arr ? std::min(R4(arr + 8), most) : 0u);
    if (!v.empty() && !vicat::SnapRead(v.data(), arr + 0x28, v.size() * 8)) v.clear();
    return v;
}
void Look() {
    char b[260];
    unsigned long long size = 0, progs[400];
    unsigned char* base = vicat::TitleBase(&size);
    const unsigned np = base ? vicat::LivePrograms(base, progs, nullptr) : 0;
    Parts p;
    std::vector<U> scopes, flows, types;
    for (unsigned i = 0; i < np; ++i) {
        if (vicat::ProgramHash(progs[i]) == 0x08D17348u && R4(progs[i] + 0xF8) == 0x009D2547u) p.shared = progs[i];
        const U tab = R8(progs[i] + 0x30);
        const unsigned n = R4(progs[i] + 0x28);
        if (!vicat::Plausible(tab) || !n || n > 40000) continue;
        std::vector<U> t(static_cast<std::size_t>(n) * 17);
        if (!vicat::SnapRead(t.data(), tab, t.size() * 8)) continue;
        for (unsigned k = 0; k < n; ++k) {
            const U h = t[k * 17ull + 2];
            if (h == kScopeHash) scopes.push_back(tab + 0x88ull * k);
            if (h == kFlowHash) flows.push_back(tab + 0x88ull * k);
        }
    }
    const U tb = TypeOf(p.shared, kBarber, kBarberHash), tc = TypeOf(p.shared, 0x2337, 0x4F2AAAA52122C01Full);
    int barbers = 0, places = 0, held = 0;
    if (tb && tc && TypeOf(p.shared, kCtl, kCtlHash) && !scopes.empty() && !flows.empty()) {
        types.push_back(tb), types.insert(types.end(), scopes.begin(), scopes.end()), types.insert(types.end(), flows.begin(), flows.end());
        const vicat::VmHits hits = vicat::VmScan(types, tb);
        const auto one = [](const std::vector<U>& v, U t) { return std::find(v.begin(), v.end(), t) != v.end(); };
        for (const auto& e : hits) {
            if (e.second == tb) ++barbers;
            if (!one(flows, e.second)) continue;
            const U arr = R8(e.first + 0x80);
            const std::vector<U> row = Row(arr);
            for (std::size_t k = 0; k < row.size(); ++k) if (Is(row[k], tb)) ++places, p.barber = row[k], p.slot = arr + 0x28 + 8 * k;
        }
        for (const auto& e : hits) {
            if (places != 1 || !one(scopes, e.second)) continue;
            const U list = R8(R8(e.first + 8) + 8);
            const std::vector<U> row = Row(R8(list + 8));
            if (!one(row, p.barber)) continue;
            ++held;
            p.scope = e.first, p.scopeProg = R8(e.second + 0x50), p.list = list;
            for (U c : row) for (const int at : {8, 0x10}) if (!p.context && vicat::Plausible(c) && Is(R8(c + at), tc)) p.context = R8(c + at);
        }
    }
    const bool ok = places == 1 && held == 1 && p.context && p.scopeProg && HashOf(p.list) == kListHash;
    std::snprintf(b, sizeof(b), "trainer: mechanic own: looked: %d barber screens, %d places, %d scopes, context %llX: %s", barbers, places, held, p.context, ok ? "ready" : "NOT ready");
    static std::atomic<int> said{-1};
    if (said.exchange(ok) != static_cast<int>(ok)) shvi::api()->log(b);
    std::lock_guard<std::mutex> l(g_mu);
    if (ok) g_p = p;
    g_find.store(ok ? 2 : -1);
}
U Ours(const Parts& p, U base, bool* settled) {
    const U type = TypeOf(p.shared, kCtl, kCtlHash), young = R8(base + 0x0ABCE178u);
    const std::vector<U> row = Row(R8(p.list + 8));
    for (std::size_t i = row.size(); i-- > 0;) if (Is(row[i], type)) { *settled = young && row[i] - young >= 0x200000ull; return row[i]; }
    return 0;
}
bool Good(const Parts& p) {
    return p.shared && Is(p.barber, TypeOf(p.shared, kBarber, kBarberHash)) && R8(p.slot) == p.barber && HashOf(p.list) == kListHash && HashOf(p.scope) == kScopeHash;
}
int CallSeh(unsigned char* base, U thr, WardRef* ref, unsigned argc, const std::uint64_t* a, std::uint64_t* ret, unsigned rets) {
    using Fn = std::int64_t (*)(void*, void*, std::uint32_t, const void*, void*, std::uint32_t);
    __try { reinterpret_cast<Fn>(base + 0x03DE1F10u)(reinterpret_cast<void*>(thr), ref, argc, a, ret, rets); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
bool g_bad = false;
struct Turn { unsigned char* base; U thr; };
bool Call(const Turn& t, U prog, unsigned at, unsigned argc, const std::uint64_t* in, unsigned rets = 0, U* out = nullptr) {
    U frame = 0, top = 0;
    unsigned depth = 0;
    unsigned char state = 0, now = 0;
    if (g_bad || !vicat::SnapRead(&frame, t.thr + 0x48, 8) || !vicat::SnapRead(&top, t.thr + 0x90, 8) || !vicat::SnapRead(&depth, t.thr + 0x60, 4) || !vicat::SnapRead(&state, t.thr + 0x10, 1)) return false;
    const unsigned char run = 1;
    WardRef ref{at, 0, prog};
    std::uint64_t a[16] = {}, ret[8] = {};
    std::copy(in, in + argc, a);
    vicat::SnapWrite(t.thr + 0x10, &run, 1);
    const bool ok = CallSeh(t.base, t.thr, &ref, argc, a, ret, rets) == 1 && vicat::SnapRead(&now, t.thr + 0x10, 1) && now == 2;
    if (!ok) vicat::SnapWrite(t.thr + 0x48, &frame, 8), vicat::SnapWrite(t.thr + 0x90, &top, 8), vicat::SnapWrite(t.thr + 0x60, &depth, 4);
    vicat::SnapWrite(t.thr + 0x10, &state, 1);
    if (!ok) {
        g_bad = true;
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: mechanic own: step %X did not end (state %u): this way is off until the game is restarted", at, now);
        shvi::api()->log(b);
    }
    if (out) *out = ret[0];
    return ok;
}
struct Service { unsigned index; U hash; unsigned a, b, begin; };
constexpr Service kServices[5] = {{0x1A8, 0x039383F4159C45F0ull, 8, 0x18, 0x5FEF74}, {0x3936, 0x8093B61158987181ull, 8, 0x18, 0x6D2001}, {0x5259, 0xB8762006EA4143F1ull, 8, 0x10, 0x42E738},
                                  {0x186C, 0x37294FB0C79A3A59ull, 8, 0x58, 0x6516B8}, {0x5811, 0xC4D57666847767D7ull, 8, 0x10, 0x72996C}};
const char* Make(const Turn& t, const Parts& p) {
    bool settled = false;
    const U base = reinterpret_cast<U>(t.base);
    if (Ours(p, base, &settled)) return nullptr;
    unsigned long long size = 0;
    vicat::TitleBase(&size);
    if (!GsCodeOk(t.base, size)) return "this build of the game is different";
    U type[5], made[5];
    for (int i = 0; i < 5; ++i) if (!(type[i] = TypeOf(p.shared, kServices[i].index, kServices[i].hash))) return "a service's kind is unknown";
    for (int i = 0; i < 5; ++i) {
        if (!(made[i] = GsNew(t.base, type[i]))) return "a service was not made";
        if (i && made[i] < made[i - 1]) return "the game tidied its memory just now";
    }
    for (int i = 0; i < 5; ++i) vicat::SnapWrite(made[i] + kServices[i].a, &p.context, 8), vicat::SnapWrite(made[i] + kServices[i].b, &p.context, 8);
    for (int i = 0; i < 5; ++i) if (!Call(t, p.shared, kServices[i].begin, 1, &made[i])) return "a service did not start";
    const U probe = GsNew(t.base, type[0]);
    if (probe < made[4]) return "the game tidied its memory just now";
    const std::uint64_t a[10] = {p.scope, R8(p.barber + 0x98), R8(p.barber + 0xA8), R8(p.barber + 0xB0), made[4], made[4], made[1], made[2], made[3], made[0]};
    for (int i = 1; i < 4; ++i) if (!vicat::Plausible(a[i])) return "the barber's parts are not there";
    U ctl = 0;
    if (!Call(t, p.shared, 0x78DC50u, 10, a, 1, &ctl) || !Is(ctl, TypeOf(p.shared, kCtl, kCtlHash))) return "the maker failed";
    const std::uint64_t two[2] = {p.list, ctl};
    if (!Call(t, p.scopeProg, 0x22047u, 2, two)) return "not added to the story's list";
    return Ours(p, base, &settled) ? nullptr : "not in the story's list";
}
struct Limit { unsigned at, own; bool byte; };
constexpr Limit kLimits[3] = {{0x5AA693u, 10u, true}, {0x99F183u, 350u, false}, {0x99F199u, 350u, false}};
unsigned Operand(unsigned v) { static constexpr unsigned char k[4] = {0x85, 0x94, 0xA7, 0xB6}; unsigned e = 0; for (int i = 0; i < 4; ++i) e |= static_cast<unsigned>(static_cast<unsigned char>(static_cast<unsigned char>(v >> 8 * i) * 0x65) ^ k[i]) << 8 * i; return e; }
unsigned g_now[3] = {10, 350, 350};
bool g_pace = false;
bool Pace(unsigned points) {
    unsigned long long code = 0;
    U shared = 0;
    { std::lock_guard<std::mutex> l(g_mu); shared = g_p.shared; }
    if ((!points && !g_pace) || !shared || !vicat::SnapRead(&code, shared + 232, 8) || !vicat::Plausible(code) || R4(shared + 0xF8) != 0x009D2547u) return false;
    const unsigned want[3] = {points ? std::clamp(points / 35u, 10u, 200u) : 10u, points ? points : 350u, points ? points : 350u};
    for (int i = 0; i < 3; ++i) {
        const unsigned here = R4(code + kLimits[i].at), mask = kLimits[i].byte ? 0xFFu : ~0u, now = here & mask;
        if (now != (Operand(g_now[i]) & mask) && now != (Operand(kLimits[i].own) & mask) && !(i && now == Operand(3500u))) return false;
    }
    for (int i = 0; i < 3; ++i) {
        const unsigned e = Operand(want[i]);
        vicat::SnapWrite(code + kLimits[i].at, &e, kLimits[i].byte ? 1 : 4);
        g_now[i] = want[i];
    }
    g_pace = points != 0;
    return true;
}
U g_view = 0;
U ViewOf(U from, U type, int depth) {
    for (unsigned at = 8; at < 0x190; at += 8) {
        const U o = R8(from + at);
        if (!vicat::Plausible(o) || (o & 7)) continue;
        if (R8(o) == type) return o;
        if (depth > 1) if (const U r = ViewOf(o, type, depth - 1)) return r;
    }
    return 0;
}
U View(U ctl) {
    U shared = 0;
    { std::lock_guard<std::mutex> l(g_mu); shared = g_p.shared; }
    const U type = TypeOf(shared, 0x4773, 0xA00706BD41F792ACull);
    if (!Is(g_view, type)) g_view = type ? ViewOf(R8(ctl + 0x148), type, 2) : 0;
    return g_view;
}
bool Tell(const Turn& t, const Parts& p, bool last) {
    const U v = g_view;
    if (!Is(v, TypeOf(p.shared, 0x4773, 0xA00706BD41F792ACull))) return true;
    const U values = R8(v + 0xD0), lo = R8(v + 0xA8), hi = R8(v + 0xB0);
    const unsigned timer = R4(v + 0x124);
    const std::uint64_t a[4] = {values, lo, hi, 0}, b[4] = {v, lo, hi, 0};
    bool ok = true;
    if (Is(values, TypeOf(p.shared, 0x1AA2, 0x3C07A8C8F4DE43FAull))) ok = Call(t, p.shared, 0x826488u, 4, a);
    if (ok && last && timer && R4(v + 0x124) == timer && Is(v, TypeOf(p.shared, 0x4773, 0xA00706BD41F792ACull))) ok = Call(t, p.shared, 0x935BAAu, 4, b);
    return ok;
}
void Ask(void* ctx) {
    {
        static std::atomic<long long> next{0};
        static const long long step = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart / 2500; }();
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        long long n = next.load(std::memory_order_relaxed);
        if (q.QuadPart < n || !next.compare_exchange_strong(n, q.QuadPart + step)) return;
    }
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    unsigned root = 0;
    if (ts.size() != 1 || !vicat::ThreadCheck(ts[0], &root) || root != 0x5B5EEFFEu) return;
    unsigned long long size = 0, c[2] = {};
    std::uint64_t save[64] = {};
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16)) return;
    const int job = wardhook::moJob.exchange(0);
    if (!job) return;
    const bool saved = c[1] && vicat::SnapRead(save, c[1], sizeof(save));
    const Turn t{vicat::TitleBase(&size), ts[0]};
    Parts p;
    { std::lock_guard<std::mutex> l(g_mu); p = g_p; }
    const U ctl = wardhook::moCtl.load();
    const char* why = nullptr;
    t_wardBusy = true;
    if (g_bad || !t.base) why = "switched off";
    else if (job == 1) why = Good(p) ? Make(t, p) : "the story changed";
    else if (job == 2) {
        bool settled = false;
        const U now = Ours(p, reinterpret_cast<U>(t.base), &settled);
        if (!Good(p) || !now || !settled) why = "the menu is not there yet";
        else {
            if (!R8(now + 0x60)) { const U ear = R8(p.barber + 0x60); vicat::SnapWrite(now + 0x60, &ear, 8); }
            vicat::SnapWrite(p.slot, &now, 8);
            wardhook::moCtl.store(now);
            std::uint64_t a[14], one[1] = {now};
            std::memcpy(a, wardhook::moArgs, sizeof(a));
            a[0] = now;
            U r = 0;
            if (!Call(t, p.shared, 0x3BD6B2u, 1, one, 1, &r) || !Call(t, p.shared, 0x943085u, 14, a, 1, &r)) why = "it did not start";
            if (why) vicat::SnapWrite(p.slot, &p.barber, 8);
        }
    }
    else if (!Is(ctl, TypeOf(p.shared, kCtl, kCtlHash))) why = "the menu is gone";
    else if (job == 3) { const std::uint64_t one[1] = {ctl}; if (!Call(t, p.shared, 0x3BD79Fu, 1, one)) why = "go failed"; }
    else if (job == 4) { const std::uint64_t one[1] = {ctl}; if (!Call(t, p.shared, 0x3BD839u, 1, one)) why = "done failed"; }
    else if (job == 5 || job == 6) { if (!Tell(t, p, job == 6)) why = "the figures were not told"; }
    t_wardBusy = false;
    if (saved) vicat::SnapWrite(c[1], save, sizeof(save));
    if (why) { char b[160]; std::snprintf(b, sizeof(b), "trainer: mechanic own: step %d: %s", job, why); shvi::api()->log(b); }
    wardhook::moDone.store(why ? -job : job);
}
U Op(int what, U arg) {
    unsigned long long size = 0;
    Parts p;
    { std::lock_guard<std::mutex> l(g_mu); p = g_p; }
    switch (what) {
    case 0: {
        if (g_find.load() == 1) return 1;
        if (g_find.load() == 2 && !arg && Good(p)) return 2;
        g_find.store(1);
        std::thread(Look).detach();
        return 1;
    }
    case 1: return static_cast<U>(g_find.load() + 1);
    case 2: { bool s = false; const U o = Ours(p, reinterpret_cast<U>(vicat::TitleBase(&size)), &s); return o && s ? o : 0; }
    case 3: { const U ctl = wardhook::moCtl.exchange(0); g_view = 0; if (ctl && R8(p.slot) == ctl && Is(p.barber, TypeOf(p.shared, kBarber, kBarberHash))) return vicat::SnapWrite(p.slot, &p.barber, 8); return 0; }
    case 4: return Pace(static_cast<unsigned>(arg));
    case 5: { const U v = View(arg); return v ? R4(v + 0x124) : 0; }
    case 6: return g_bad;
    case 7: return wardtabs::Prepare();
    case 8: {
        const unsigned car = static_cast<unsigned>(arg), tab = static_cast<unsigned>(arg >> 32);
        if (!car || tab >= static_cast<unsigned>(kForTabsN) || !g_mechCatOrig || !g_mechSizeBase || !R8(reinterpret_cast<U>(g_mechSizeBase) + 0x0AB83EB8u)) return 0;
        ForGet(car, static_cast<int>(tab));
        return tab + 1 < static_cast<unsigned>(kForTabsN);
    }
    default: return 0;
    }
}
}
