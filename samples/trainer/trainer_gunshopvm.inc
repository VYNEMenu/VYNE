constexpr unsigned kGsScreen = 0x4B21, kGsHair = 0x2B93;
bool GsCall(unsigned char* base, unsigned long long thr, unsigned long long prog, std::uint32_t fn, std::uint32_t argc, const std::uint64_t* in, std::uint64_t* out = nullptr) {
    WardRef ref{fn, 0, prog};
    std::uint64_t a[16] = {}, r[4] = {};
    unsigned char st = 0;
    std::memcpy(a, in, argc * 8ull);
    const int rc = WardSehN(base, thr, &ref, argc, a, r);
    if (out) *out = r[0];
    return rc > 0 && vicat::SnapRead(&st, thr + 0x10, 1) && st == 2;
}
bool GsCodeOk(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kNew[12] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x5C, 0x24, 0x28};
    static constexpr unsigned char kYoung[7] = {0x48, 0x8B, 0x05, 0xC1, 0x0C, 0x40, 0x0A}, kHeap[7] = {0x48, 0x2B, 0x35, 0x0D, 0x0D, 0x40, 0x0A}, kCards[7] = {0x48, 0x8B, 0x05, 0x05, 0x0D, 0x40, 0x0A};
    return size > 0x0ABCE200u && !std::memcmp(base + 0x007CD470u, kNew, 12) && !std::memcmp(base + 0x007CD4B0u, kYoung, 7) && !std::memcmp(base + 0x007CD4D4u, kHeap, 7) &&
           !std::memcmp(base + 0x007CD4ECu, kCards, 7);
}
unsigned long long GsNew(unsigned char* base, unsigned long long type) {
    int kind = -1;
    unsigned long long out = 0, t = 0;
    if (!type || !vicat::SnapRead(&kind, type + 0x6C, 4) || kind < 0) return 0;
    __try { reinterpret_cast<void (*)(unsigned long long*, unsigned long long)>(base + 0x007CD470u)(&out, type); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return vicat::Plausible(out) && vicat::SnapRead(&t, out, 8) && t == type ? out : 0;
}
bool GsStore(unsigned char* base, unsigned long long slot, unsigned long long value) {
    unsigned long long young = 0, heap = 0, cards = 0;
    const auto at = reinterpret_cast<unsigned long long>(base);
    if (!vicat::SnapRead(&young, at + 0x0ABCE178u, 8) || !vicat::SnapRead(&heap, at + 0x0ABCE1E8u, 8) || !vicat::SnapRead(&cards, at + 0x0ABCE1F8u, 8) || !cards) return false;
    if (slot - heap >= 0x1000000ull || !vicat::SnapWrite(slot, &value, 8)) return false;
    const unsigned char one = 1;
    return value - young > 0x1FFFFFull || vicat::SnapWrite(cards + ((slot - heap) >> 9), &one, 1);
}
unsigned long long GsField(unsigned long long obj, unsigned at, unsigned long long type) {
    unsigned long long v = 0, t = 0;
    return obj && vicat::SnapRead(&v, obj + at, 8) && vicat::Plausible(v) && vicat::SnapRead(&t, v, 8) && type && t == type ? v : 0;
}
const char* GsMake(unsigned char* base, unsigned long long thr, unsigned long long prog, unsigned long long hair, unsigned long long list, unsigned long long owner) {
    const unsigned long long fw = MechProgram(0xE435BF6Cu), story = MechProgram(0x0E8E47D1u), wheel = MechProgram(0x17CA1D94u), cls = vicat::VmType(prog, kGsScreen);
    unsigned long long f[30] = {}, t = 0;
    unsigned was = 0, is = 0;
    if (!fw || !story || !wheel || !cls || cls != prog + 0xC51058u) return "a part of the game is not loaded";
    if (!vicat::SnapRead(f, hair, sizeof(f)) || f[0] != vicat::VmType(prog, kGsHair)) return "the hair screen moved";
    if (!vicat::SnapRead(&t, owner, 8) || t != vicat::VmType(fw, 0x751) || !vicat::SnapRead(&t, list, 8) || t != vicat::VmType(fw, 0x57D) || !vicat::SnapRead(&was, list + 0x10, 4) || !(was & 0xFF))
        return "the story's screen list changed";
    struct Want { unsigned at, type; };
    for (const Want w : {Want{0x98, 0x36C1}, Want{0xA0, 0x56A3}, Want{0xA8, 0x5DDA}, Want{0xB0, 0x5DDA}, Want{0xB8, 0x5E65}, Want{0xD0, 0x15D6}, Want{0xE0, 0x69CD}})
        if (!GsField(hair, w.at, vicat::VmType(prog, w.type))) return "a part of the hair screen is missing";
    const unsigned long long ammo = GsField(GsField(hair, 0xC8, vicat::VmType(wheel, 0x149)), 0x88, vicat::VmType(story, 0x4D1));
    if (!ammo) return "the story's ammo part is missing";
    const std::uint64_t a[15] = {owner, f[0x98 / 8], f[0xA0 / 8], f[0xA8 / 8], f[0xB0 / 8], 0, ammo, 0, f[0xD0 / 8], f[0xE0 / 8], ammo, 0, 0, f[0xB8 / 8], 0};
    std::uint64_t obj = 0;
    if (!GsCall(base, thr, prog, 0x7957D2u, 15, a, &obj) || !vicat::Plausible(obj) || !vicat::SnapRead(&t, obj, 8) || t != cls) return "the maker did not finish";
    const std::uint64_t a2[2] = {list, obj};
    if (!GsCall(base, thr, fw, 0x08CE2Du, 2, a2) || !vicat::SnapRead(&is, list + 0x10, 4) || is != was + 1) return "it could not be added";
    const std::uint64_t a3[1] = {vicat::ScreenIn(list, cls)};
    if (a3[0] && GsCall(base, thr, prog, 0x059D6Fu, 1, a3) && vicat::ScreenIn(list, cls)) return nullptr;
    if (vicat::SnapRead(&is, list + 0x10, 4) && is == was + 1) vicat::SnapWrite(list + 0x10, &was, 4);
    return "it did not start";
}
const char* GsOpen(unsigned char* base, unsigned long long thr, unsigned long long prog, unsigned long long list) {
    const unsigned long long cls = vicat::VmType(prog, kGsScreen), tSpot = vicat::VmType(prog, 0x462E), tPair = vicat::VmType(prog, 0x1550), tA = vicat::VmType(prog, 0x67A0), tB = vicat::VmType(prog, 0x27CD);
    const auto screen = [&] { return vicat::ScreenIn(list, cls); };
    const auto pair = [&] { return GsField(screen(), 0xF8, tPair); };
    if (!screen()) return "the screen is gone";
    unsigned long long o = GsNew(base, tSpot);
    if (!o) return "no spot";
    const unsigned pos[4] = {wardhook::gsX.load(), wardhook::gsY.load(), wardhook::gsZ.load(), 0}, head = wardhook::gsH.load(), place = 0xB33AC0DCu;
    if (!vicat::SnapWrite(o + 8, pos, 16) || !vicat::SnapWrite(o + 0x18, &head, 4) || !vicat::SnapWrite(o + 0x40, &place, 4) || !GsStore(base, screen() + 0x128, o)) return "the spot could not be set";
    if (!(o = GsNew(base, tPair)) || !GsStore(base, screen() + 0xF8, o)) return "no lists";
    if (!(o = GsNew(base, tA)) || !pair() || !GsStore(base, pair() + 8, o)) return "no first list";
    std::uint64_t a[16] = {GsField(pair(), 8, tA), 0};
    if (!a[0] || !GsCall(base, thr, prog, 0x566516u, 2, a)) return "the first list did not start";
    if (!(o = GsNew(base, tB)) || !pair() || !GsStore(base, pair() + 0x10, o)) return "no second list";
    a[0] = GsField(pair(), 0x10, tB), a[1] = 0;
    if (!a[0] || !GsCall(base, thr, prog, 0x1F12CCu, 2, a)) return "the second list did not start";
    std::uint32_t block[14] = {0x427FB3D8u, 0, 0x15812A9Bu, 0, 0x427FB3D8u};
    a[0] = screen(), a[8] = GsField(a[0], 0x128, tSpot), a[9] = pair();
    std::memcpy(&a[1], block, sizeof(block));
    if (!a[0] || !a[8] || !a[9]) return "its parts are gone";
    WardGates(a[0], prog);
    std::uint64_t ret = 0;
    unsigned why = 0;
    if (!GsCall(base, thr, prog, 0x704DF4u, 10, a, &ret)) return "the open call did not finish";
    if (vicat::Plausible(ret)) vicat::SnapRead(&why, ret + 8, 4);
    char b[160];
    std::snprintf(b, sizeof(b), "trainer: gun shop: the game answered %u (not while fighting: was %X, lifted)", why, wardhook::askMask.load());
    shvi::api()->log(b);
    return nullptr;
}
struct GsTurn {
    unsigned char* base = nullptr;
    unsigned long long thr = 0, c1 = 0, size = 0;
    std::uint64_t save[64] = {};
    unsigned char state = 0;
    bool Begin(void* ctx, unsigned want = 0x5B5EEFFEu) {
        unsigned long long c[2] = {};
        const std::vector<unsigned long long> ts = vicat::StackThreads();
        unsigned root = 0;
        if (ts.size() != 1) return false;
        vicat::ThreadCheck(ts[0], &root);
        if (root != want) return false;
        if (!(base = vicat::TitleBase(&size)) || !vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !c[1] || !vicat::SnapRead(save, c[1], sizeof(save))) return false;
        thr = ts[0], c1 = c[1];
        if (!vicat::SnapRead(&state, thr + 0x10, 1)) return false;
        t_wardBusy = true;
        return true;
    }
    void End() {
        t_wardBusy = false;
        vicat::SnapWrite(c1, save, sizeof(save));
        vicat::SnapWrite(thr + 0x10, &state, 1);
    }
};
void GsAsk(void* ctx) {
    static std::atomic<std::uint32_t> last{0};
    const std::uint32_t now = GetTickCount();
    if (last.exchange(now) == now) return;
    GsTurn turn;
    if (!turn.Begin(ctx)) return;
    if (wardhook::gsAsk.exchange(0)) {
        const unsigned long long prog = wardhook::gsProg.load(), list = wardhook::gsList.load();
        const char* why = !GsCodeOk(turn.base, turn.size) ? "this build of the game is different" : nullptr;
        const bool there = vicat::ScreenIn(list, vicat::VmType(prog, kGsScreen)) != 0;
        if (!why && !there) why = GsMake(turn.base, turn.thr, prog, wardhook::gsHair.load(), list, wardhook::gsOwner.load());
        if (!why) why = GsOpen(turn.base, turn.thr, prog, list);
        char b[160];
        std::snprintf(b, sizeof(b), "trainer: gun shop: %s%s", why ? "not opened: " : there ? "asked to open" : "made and asked to open", why ? why : "");
        shvi::api()->log(b);
        wardhook::gsDone.store(why ? -1 : 1);
    }
    turn.End();
}
void GsShowAgain(GsTurn& turn, unsigned long long prog) {
    const unsigned long long end = wardhook::gsShowEnd.load();
    if (!end) return;
    std::array<unsigned char, 16> id{}, on{};
    { std::lock_guard<std::mutex> l(wardhook::gsOwnMx); id = wardhook::gsShowId; }
    const unsigned long long page = wardhook::gsShowPage.load(), tPage = vicat::VmType(prog, 0x517F);
    unsigned long long t = 0;
    unsigned fl = 8, marked = 0;
    const unsigned byGun = wardhook::gsShowGun.load();
    const unsigned long long view = vicat::Plausible(page) && tPage && vicat::SnapRead(&t, page, 8) && t == tPage ? GsField(page, 0xE0, vicat::VmType(prog, 0x6429)) : 0;
    const unsigned long long gun = view ? GsField(page, 0x28, vicat::VmType(prog, 0x5DC5)) : 0;
    const unsigned long long back = gun ? GsField(page, 0x78, vicat::VmType(prog, 0x1F71)) : 0, tiles = gun ? GsField(page, 0x20, vicat::VmType(prog, 0x1451)) : 0;
    unsigned long long self = 0, young = 0;
    const bool live = back && tiles && vicat::SnapRead(&self, back + 0x18, 8) && self == page && vicat::SnapRead(&young, reinterpret_cast<unsigned long long>(turn.base) + 0x0ABCE178u, 8) && page - young > 0x1FFFFFull;
    if (!live || !vicat::SnapRead(&fl, page + 0xDC, 4) || (fl & 8) || !vicat::SnapRead(on.data(), view + 0x8C, 16) || (byGun ? !vicat::SnapRead(&marked, view + 0x88, 4) || marked != byGun : on != id)) {
        if (GetTickCount64() > end) { wardhook::gsShowEnd.store(0); shvi::api()->log(!t || t != tPage ? "trainer: gun shop: 3D gun not shown again, the list moved" : !gun ? "trainer: gun shop: 3D gun not shown again, it is another kind" : !live ? "trainer: gun shop: 3D gun not shown again, the list was not ready" : "trainer: gun shop: 3D gun not shown again, another tile is marked"); }
        return;
    }
    wardhook::gsShowEnd.store(0);
    std::uint64_t a[3] = {tiles}, at = 0;
    const unsigned long long none = 0;
    bool done = GsCall(turn.base, turn.thr, prog, 0x0FEEF1u, 1, a, &at) && (at & 0xFFFFFFFFull) < 4096 && vicat::SnapRead(&self, back + 0x18, 8) && self == page && vicat::SnapWrite(page + 0x130, &none, 8);
    if (done) a[0] = page, a[1] = at & 0xFFFFFFFFull, a[2] = 0, done = GsCall(turn.base, turn.thr, prog, 0x960D22u, 3, a);
    shvi::api()->log(done ? "trainer: gun shop: 3D gun shown again with the look it wears now" : "trainer: gun shop: the 3D gun call did not finish");
}
using GsId = std::array<unsigned char, 16>;
bool GsIs(unsigned long long o, unsigned long long type) { unsigned long long t = 0; return type && vicat::Plausible(o) && vicat::QuietRead(&t, o, 8) && t == type; }
bool GsStays(const GsTurn& turn, unsigned long long o) { unsigned long long young = 0; return vicat::SnapRead(&young, reinterpret_cast<unsigned long long>(turn.base) + 0x0ABCE178u, 8) && o - young > 0x1FFFFFull; }
bool GsIsCopy(unsigned long long o, const GsId& id) { GsId a{}; return vicat::Plausible(o) && vicat::SnapRead(a.data(), o + 0x10, 16) && a == id; }
bool GsHasCopy(unsigned long long o, const GsId& id, int depth) {
    unsigned long long f[5] = {};
    if (!vicat::Plausible(o) || !vicat::SnapRead(f, o, sizeof(f))) return false;
    const unsigned n = static_cast<unsigned>(f[1]);
    if (!vicat::Plausible(f[1]) && n && n <= 512) {
        for (unsigned i = 0; i < n; ++i) { unsigned long long e = 0; if (vicat::SnapRead(&e, o + 0x28 + 8ull * i, 8) && GsIsCopy(e, id)) return true; }
        return false;
    }
    if (depth) for (int i = 1; i < 5; ++i) if (vicat::Plausible(f[i]) && GsHasCopy(f[i], id, depth - 1)) return true;
    return false;
}
bool GsListLive(const GsTurn& turn, unsigned long long prog, unsigned long long page) {
    unsigned long long self = 0, back = 0, host = 0;
    unsigned fl = 8;
    unsigned char shut = 1;
    int state = 0;
    return GsIs(page, vicat::VmType(prog, 0x517F)) && GsStays(turn, page) && (back = GsField(page, 0x78, vicat::VmType(prog, 0x1F71))) && vicat::SnapRead(&self, back + 0x18, 8) && self == page &&
           vicat::SnapRead(&fl, page + 0xDC, 4) && !(fl & 8) && vicat::SnapRead(&host, page + 0x40, 8) && vicat::Plausible(host) && vicat::SnapRead(&shut, host + 8, 1) && !shut && vicat::SnapRead(&state, host + 0x3C, 4) && (state == 1 || state == 3);
}
bool GsOpenNow(GsTurn& turn, unsigned long long prog) {
    const unsigned long long end = wardhook::gsOpenEnd.load(), now = GetTickCount64();
    static unsigned long long next = 0;
    if (!end || now < next) return false;
    next = now + 120;
    GsId id{};
    { std::lock_guard<std::mutex> l(wardhook::gsOwnMx); id = wardhook::gsOpenId; }
    const unsigned long long page = wardhook::gsListPage.load(), none = 0;
    const char* why = nullptr;
    std::uint64_t a[4] = {page}, out = 0;
    if (!GsListLive(turn, prog, page)) why = "the gun list is not in front";
    else if (!vicat::SnapWrite(page + 0x130, &none, 8) || !GsCall(turn.base, turn.thr, prog, 0x7161F2u, 1, a, &out)) why = "the shop's list of your guns did not come";
    else if (!GsHasCopy(out, id, 3)) why = "the shop does not know this copy yet";
    if (why) {
        if (now > end) { wardhook::gsOpenEnd.store(0); char b[130]; std::snprintf(b, sizeof(b), "trainer: gun shop: MODIFY not opened by VYNE: %s", why); shvi::api()->log(b); }
        return false;
    }
    wardhook::gsOpenEnd.store(0);
    a[0] = page, std::memcpy(&a[1], id.data(), 16), a[3] = wardhook::gsOpenTo.load();
    const bool ok = GsCall(turn.base, turn.thr, prog, 0x71637Cu, 4, a);
    shvi::api()->log(ok ? "trainer: gun shop: MODIFY opened by VYNE" : "trainer: gun shop: the call for MODIFY did not finish");
    return true;
}
bool GsRenew(GsTurn& turn, unsigned long long prog) {
    const unsigned long long end = wardhook::gsRenewEnd.load();
    if (!end) return false;
    GsId id{}, on{};
    { std::lock_guard<std::mutex> l(wardhook::gsOwnMx); id = wardhook::gsRenewId; }
    const unsigned long long none = 0, page = wardhook::gsModPage.load(), list = wardhook::gsListPage.load(), tView = vicat::VmType(prog, 0x6429);
    unsigned long long gun = 0, seen = 0, view = 0;
    if (GsIs(list, vicat::VmType(prog, 0x517F)) && (view = GsField(list, 0xE0, tView)) && vicat::SnapRead(&seen, view + 0xA8, 8) && GsIsCopy(seen, id)) vicat::SnapWrite(seen + 0x28, &none, 8);
    const bool mod = GsIs(page, vicat::VmType(prog, 0x121)) && GsStays(turn, page) && vicat::SnapRead(on.data(), page + 0xE0, 16) && on == id;
    if (!mod) { if (GetTickCount64() > end) wardhook::gsRenewEnd.store(0); return false; }
    wardhook::gsRenewEnd.store(0);
    if (vicat::SnapRead(&gun, page + 0x60, 8) && GsIsCopy(gun, id)) vicat::SnapWrite(gun + 0x28, &none, 8);
    if ((view = GsField(page, 0xF8, tView)) && vicat::SnapRead(&seen, view + 0xA8, 8) && GsIsCopy(seen, id)) vicat::SnapWrite(seen + 0x28, &none, 8);
    const std::uint64_t a[4] = {page, 0, 0, 0};
    const bool ok = GsCall(turn.base, turn.thr, prog, 0x83EF47u, 4, a);
    static int said = 0;
    if (said < 60) ++said, shvi::api()->log(ok ? "trainer: gun shop: the MODIFY page draws the gun again" : "trainer: gun shop: the page's own redraw did not finish");
    return true;
}
void GsStats(GsTurn& turn, unsigned long long prog) {
    static unsigned long long next = 0, last = 0;
    static int said = 0, bad = 0;
    const unsigned long long now = GetTickCount64(), tView = vicat::VmType(prog, 0x6429), tList = vicat::VmType(prog, 0x6A8F);
    if (now < next || bad >= 3) return;
    next = now + 100;
    const unsigned long long mod = wardhook::gsModPage.load(), page = wardhook::gsListPage.load();
    const bool m = GsIs(mod, vicat::VmType(prog, 0x121));
    const auto view = [&] { return m ? GsField(mod, 0xF8, tView) : GsIs(page, vicat::VmType(prog, 0x517F)) ? GsField(page, 0xE0, tView) : 0ull; };
    const auto gun = [&] { unsigned long long g = 0, v = view(); return v && vicat::SnapRead(&g, v + 0xA8, 8) && vicat::Plausible(g) ? g : 0ull; };
    const auto list = [&] { return GsField(gun(), 0x28, tList); };
    GsId id{};
    const unsigned long long l0 = list();
    if (!l0 || l0 == last || !vicat::SnapRead(id.data(), gun() + 0x10, 16)) return;
    std::vector<unsigned> parts;
    { std::lock_guard<std::mutex> l(wardhook::gsOwnMx); for (const auto& k : wardhook::gsLooks) if (k.id == id) parts = k.parts; }
    if (parts.empty()) { last = l0; return; }
    std::uint64_t a[2] = {l0, parts[0]}, out = 0;
    if (!GsCall(turn.base, turn.thr, prog, 0x3D04E5u, 2, a, &out)) { ++bad; return; }
    if (out & 0xFF) { last = list(); return; }
    int in = 0;
    for (const unsigned p : parts) {
        if (!(a[0] = list())) return;
        a[1] = p;
        if (!GsCall(turn.base, turn.thr, prog, 0x3D0623u, 2, a)) { ++bad; break; }
        ++in;
    }
    if ((a[0] = view())) GsCall(turn.base, turn.thr, prog, 0x80B12Eu, 1, a);
    last = list();
    if (said < 30) { ++said; char b[120]; std::snprintf(b, sizeof(b), "trainer: gun shop: stats: %d of %zu parts of its unique counted in", in, parts.size()); shvi::api()->log(b); }
}
void GsStep(void* ctx) {
    static unsigned long long s_time = 0;
    unsigned long long c[2] = {}, t = 0;
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !c[1] || !vicat::SnapRead(&t, c[1], 8)) return;
    if ((t &= 0xFFFFFFFFull) == s_time) return;
    const unsigned long long prog = wardhook::gsProg.load(), obj = vicat::ScreenIn(wardhook::gsList.load(), vicat::VmType(prog, kGsScreen));
    GsTurn turn;
    if (!obj || !turn.Begin(ctx)) return;
    s_time = t;
    const std::uint64_t a[1] = {obj};
    const bool ok = GsCall(turn.base, turn.thr, prog, 0x05B0F7u, 1, a);
    if (ok && !GsOpenNow(turn, prog) && !GsRenew(turn, prog)) {
        GsShowAgain(turn, prog);
        GsStats(turn, prog);
    }
    turn.End();
    if (ok) return;
    wardhook::gsRun.store(0), wardhook::gsDone.store(-2);
    shvi::api()->log("trainer: gun shop: its frame call did not finish, stopped");
}
