struct GsNow { int page = 0; std::uint32_t gun = 0, item = 0; GcGuid copy{}; bool shown = false; std::uint32_t raw = 0, kind = 0, to = 0; } gsNow_;
std::map<GcGuid, std::uint32_t> gsGunOf_;
std::string gsRaw_;
int gsRawSaid_ = 0;
std::string gsMarkRaw_;
std::uint64_t gsOwnNext_ = 0, gsOwnNewEnd_ = 0;
struct GsLent { GcGun g; bool used = false; int tries = 0; std::uint64_t at = 0; bool seen = false; std::vector<std::uint32_t> had; };
struct GsWant { std::uint32_t gun = 0, kit = 0; int tries = 0; std::uint64_t next = 0; bool show = false; };
std::uint64_t gsQuick_ = 0;
unsigned long long gsListAt_ = 0;
struct GsPress { std::uint64_t at = 0, until = 0; std::uint32_t gun = 0, item = 0; GcGuid copy{}; bool worn = false, again = false; int step = 0, gave = 0; bool plain = false, mouse = false; } gsPress_;
std::vector<GsLent> gsLent_;
std::vector<GcGuid> gsModded_;
std::map<GcGuid, GsWant> gsWant_;
std::vector<std::pair<std::uint32_t, std::uint32_t>> gsTake_;
std::vector<GcGuid> gsBack_;
bool gsWasRead_ = false;
std::vector<GcGuid> gsWas_;
std::uint64_t gsPageNext_ = 0, gsAfterAt_ = 0, gsAfterEnd_ = 0;
bool gsDown_ = false;
struct GsEdit { GcGuid copy{}; std::uint32_t gun = 0; std::vector<std::uint32_t> in, last; std::uint64_t next = 0, check = 0; } gsEdit_;
struct GsTap { std::uint64_t at = 0; std::uint32_t gun = 0; GcGuid copy{}; std::vector<std::uint32_t> had; } gsTap_;
struct GsWrap { std::uint64_t at = 0; std::uint32_t gun = 0, item = 0, kit = 0; GcGuid copy{}; int step = 0, tries = 0; bool full = false, mouse = false; std::vector<std::uint32_t> want, pick, was; } gsWrap_;
struct GsGo { std::uint64_t at = 0, end = 0; std::uint32_t gun = 0, to = 0; GcGuid copy{}; std::vector<GcGuid> had; std::vector<std::uint32_t> set; bool asked = false, mouse = false; } gsGo_;
struct GsSet { std::uint32_t rare = 0, plain = 0; std::vector<std::uint32_t> parts; int slots = 0; bool gun = false; };
bool gsMouse_ = false;
std::uint64_t gsDownAt_ = 0, gsUpAt_ = 0;
std::uint32_t gsFreshGun_ = 0;
int gsFresh_ = 0, gsInv_ = 0;
std::uint64_t gsInvAt_ = 0;
std::uint64_t gsFreshAt_ = 0;
int gsPageSaid_ = 0;
using GsHits = std::vector<std::pair<unsigned long long, unsigned long long>>;
struct GsScan { std::atomic<bool> done{false}; GsHits hits; };
std::shared_ptr<GsScan> gsPageScan_;
GsHits gsPages_;
std::string GsGunName(std::uint32_t gun, std::uint32_t kit) { GcGun g; g.hash = gun; g.kit = kit; std::string s = GcName(g); s.erase(0, std::min(s.size(), s.find_first_not_of("* "))); return s; }
void GsWatchReset() {
    gsNow_ = GsNow{}, gsPress_ = GsPress{}, gsWrap_ = GsWrap{};
    gsLent_.clear(), gsModded_.clear(), gsWant_.clear(), gsTake_.clear(), gsPages_.clear();
    gsGo_ = GsGo{}, wardhook::gsOpenEnd.store(0), wardhook::gsRenewEnd.store(0), wardhook::gsListPage.store(0), wardhook::gsModPage.store(0);
    gsWasRead_ = false, gsWas_.clear(), gsPageNext_ = 0, gsAfterAt_ = 0, gsPageSaid_ = 0, gsPageScan_.reset();
    gsEdit_ = GsEdit{}, gsTap_ = GsTap{}, gsFreshGun_ = 0, gsFresh_ = 0, gsFreshAt_ = 0, gsInvAt_ = 0, wardhook::gsShowGun.store(0);
    gsQuick_ = 0, gsListAt_ = 0, wardhook::gsShowEnd.store(0);
    gsGunOf_.clear(), gsRaw_.clear(), gsRawSaid_ = 0, gsMarkRaw_.clear(), gsOwnNext_ = gsOwnNewEnd_ = 0;
    wardhook::gsOwnNew.store(false);
    { std::lock_guard<std::mutex> l(wardhook::gsOwnMx); wardhook::gsOwn.clear(), wardhook::gsLooks.clear(); }
}
void GsFindPages(std::uint64_t now) {
    if (gsPageScan_) {
        if (!gsPageScan_->done.load()) return;
        gsPages_ = std::move(gsPageScan_->hits), gsPageScan_.reset();
        gsPageNext_ = std::max(gsPageNext_, now + 1500);
        return;
    }
    if (now < gsPageNext_) return;
    const unsigned long long prog = wardhook::gsProg.load(), tHair = prog + kShopKinds[0].cls, tGuns = vicat::VmType(prog, 0x517F), tMod = vicat::VmType(prog, 0x121);
    if (!tGuns || !tMod) return;
    auto job = std::make_shared<GsScan>();
    gsPageScan_ = job, gsPageNext_ = now + 500;
    std::thread([job, tHair, tGuns, tMod] {
        for (const auto& h : vicat::VmScan({tGuns, tMod}, tHair)) if (h.second != tHair) job->hits.push_back(h);
        job->done.store(true);
    }).detach();
}
static constexpr std::uint32_t kUniqueColours = 0x0EE68BD5u;
std::vector<SvKid> GsAllOn(int inv, const GcGuid& copy) {
    static SvKid k[256];
    std::vector<SvKid> v;
    const int n = SvKids(inv, copy.data(), 0, k, 256);
    if (n > 0) v.assign(k, k + n);
    for (int i = 0; i < n; ++i) if (v[i].kids) { const int m = SvKids(inv, v[i].guid, 0, k, 256); if (m > 0) v.insert(v.end(), k, k + m); }
    return v;
}
static const SvKid* GsRegular(const GcGun& g) {
    const SvKid* best = nullptr;
    for (const SvKid& o : g.kits) if (!SvIsRare(o.item, g.hash) && (!best || o.kids > best->kids || (o.kids == best->kids && o.worn && !best->worn))) best = &o;
    return best;
}
static bool GsWearsRare(const GcGun& g) { for (const SvKid& o : g.kits) if (o.worn && SvIsRare(o.item, g.hash)) return true; return false; }
void GsRenewSoon(std::uint64_t now, const GcGuid& copy) {
    std::lock_guard<std::mutex> l(wardhook::gsOwnMx);
    wardhook::gsRenewId = copy, wardhook::gsRenewEnd.store(now + 2500);
}
bool GsDragged() { return gsMouse_ && (gsUpAt_ < gsDownAt_ || gsUpAt_ - gsDownAt_ > 350); }
static const GcGun* GsCopy(const std::vector<GcGun>& all, const GcGuid& id) { for (const GcGun& g : all) if (g.guid == id) return &g; return nullptr; }
std::uint32_t GsMarked(unsigned long long page, unsigned long long prog, unsigned at0, GsNow& out) {
    unsigned long long list = 0, t = 0, node = 0, kids = 0, rows = 0;
    int at = -1, sub = -1;
    std::uint32_t seen = 0, got = 0;
    if (at0 == 0x18) vicat::SnapRead(&seen, page + 0x144, 4);
    const auto good = [](std::uint32_t id) { return id && wardhook::gsItem && wardhook::gsItem(id); };
    int how = 0;
    if (vicat::SnapRead(&list, page + at0, 8) && vicat::Plausible(list) && vicat::SnapRead(&t, list, 8) && t == vicat::VmType(prog, 0x1451) && vicat::SnapRead(&at, list + 0x24, 4) &&
        vicat::SnapRead(&sub, list + 0x20, 4) && at >= 0 && at < 2000 && vicat::SnapRead(&node, list + 0x18, 8) && vicat::Plausible(node)) {
        const unsigned long long tNode = vicat::VmType(prog, 0x2E1C);
        for (int i = 0; i < 2 && !how; ++i) {
            if (i) {
                if (!vicat::SnapRead(&kids, node + 0x18, 8) || !vicat::Plausible(kids) || !vicat::SnapRead(&node, kids + 0x28 + 8ull * (sub >= 0 && sub < 64 ? sub : 0), 8) || !vicat::Plausible(node)) break;
            }
            if (!vicat::SnapRead(&t, node, 8) || t != tNode) break;
            int n = 0;
            std::uint32_t r[6] = {};
            if (!vicat::SnapRead(&rows, node + 0x20, 8) || !vicat::Plausible(rows) || !vicat::SnapRead(&n, rows + 8, 4) || at >= n || !vicat::SnapRead(r, rows + 0x28 + 24ull * at, 24) || !r[0]) continue;
            out.raw = r[0], out.kind = r[1], out.to = r[5], how = 1 + i;
            if (good(r[0])) got = r[0];
        }
    }
    if (!got && !out.raw && good(seen)) got = out.raw = seen, how = 3;
    if (at0 == 0x18) { char b[140]; std::snprintf(b, sizeof(b), "row %d, list %d, way %d, %08X kind %u", at, sub, how, out.raw, out.kind); gsMarkRaw_ = b; }
    return got;
}
bool GsMineToUse(int inv, const GcGun& g) {
    if (g.place >= 0) return true;
    const std::uint32_t h = GhHolder(inv, g.guid.data());
    return h == static_cast<std::uint32_t>(inv) || h - 0xC0000001u > 5u;
}
void GsOwnTell(std::uint64_t now) {
    if (gsOwnNewEnd_ && now > gsOwnNewEnd_) gsOwnNewEnd_ = 0, wardhook::gsOwnNew.store(false);
    if (now < gsOwnNext_) return;
    gsOwnNext_ = now + 250;
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv, true)) return;
    std::map<std::uint32_t, const GcGun*> best;
    for (const GcGun& g : all) {
        if (!GsMineToUse(inv, g)) continue;
        const GcGun*& b = best[g.hash];
        const bool lent = std::any_of(gsModded_.begin(), gsModded_.end(), [&](const GcGuid& m) { return m == g.guid; });
        if (!b || (b->place < 0 && (g.place >= 0 || lent))) b = &g;
    }
    std::vector<wardhook::GsOwn> own;
    for (const GcGun& g : all) { const auto it = best.find(g.hash); if (it != best.end()) own.push_back({g.guid, it->second == &g}); }
    std::vector<wardhook::GsLooks> looks;
    for (const GcGun& g : all) for (const SvKid& k : g.kits) if (k.worn && SvIsRare(k.item, g.hash)) {
        wardhook::GsLooks one{g.guid, {}};
        for (const UniqueSet& u : kUniqueSets) if (u.item == k.item) for (int i = 0; i < u.count; ++i) if (const UniquePart& p = kUniqueParts[u.first + i]; p.hash && p.slot != kUniqueColours) one.parts.push_back(p.hash);
        if (!one.parts.empty()) looks.push_back(std::move(one));
        break;
    }
    std::lock_guard<std::mutex> l(wardhook::gsOwnMx);
    wardhook::gsOwn = std::move(own), wardhook::gsLooks = std::move(looks);
}
GsNow GsLook() {
    const unsigned long long prog = wardhook::gsProg.load(), tGuns = vicat::VmType(prog, 0x517F), tMod = vicat::VmType(prog, 0x121), tGun = vicat::VmType(prog, 0x6429);
    GsNow best;
    std::string raw;
    int mods = 0;
    for (const auto& h : gsPages_) {
        if (h.second == tMod) {
            unsigned long long type = 0, host = 0, view = 0, t2 = 0;
            GcGuid id{};
            unsigned char shut = 1;
            int state = 0;
            if (!vicat::SnapRead(&type, h.first, 8) || type != h.second || !vicat::SnapRead(id.data(), h.first + 0xE0, 16)) continue;
            ++mods;
            if (id == GcGuid{}) continue;
            if (vicat::SnapRead(&host, h.first + 0x48, 8) && vicat::Plausible(host)) vicat::SnapRead(&shut, host + 8, 1), vicat::SnapRead(&state, host + 0x3C, 4);
            const bool gun3d = vicat::SnapRead(&view, h.first + 0xF8, 8) && vicat::Plausible(view) && vicat::SnapRead(&t2, view, 8) && t2 == tGun;
            const bool live = !shut && (state == 1 || state == 3);
            auto of = gsGunOf_.find(id);
            if (of == gsGunOf_.end()) {
                std::vector<GcGun> all; int inv = 0;
                if (!GcRead(all, inv, true)) continue;
                const GcGun* g = GsCopy(all, id);
                of = gsGunOf_.emplace(id, g ? g->hash : 0).first;
            }
            GsNow n;
            n.page = 2, n.gun = of->second, n.copy = id, n.shown = true;
            n.item = GsMarked(h.first, prog, 0x18, n);
            char b[100]; std::snprintf(b, sizeof(b), " [%08X shut %d state %d 3D %d]", n.gun, shut, state, gun3d ? 1 : 0); raw += b;
            if (live && n.gun && best.page != 2) best = n, wardhook::gsModPage.store(h.first);
            continue;
        }
        unsigned long long type = 0, view = 0, t2 = 0;
        if (h.second != tGuns || !vicat::SnapRead(&type, h.first, 8) || type != h.second || !vicat::SnapRead(&view, h.first + 0xE0, 8) || !vicat::Plausible(view) ||
            !vicat::SnapRead(&t2, view, 8) || t2 != tGun) continue;
        GsNow n;
        n.page = 1;
        if (!vicat::SnapRead(&n.gun, view + 0x88, 4) || !n.gun || !vicat::SnapRead(n.copy.data(), view + 0x8C, 16)) continue;
        n.shown = n.copy != GcGuid{};
        if (n.page > best.page || (n.page == best.page && n.gun != gsNow_.gun)) best = n, gsListAt_ = h.first;
    }
    raw = std::to_string(mods) + " modify page objects" + raw;
    if (best.page != 2) wardhook::gsModPage.store(0);
    if (best.page == 1) GsMarked(gsListAt_, prog, 0x20, best);
    wardhook::gsListPage.store(gsListAt_);
    if (raw != gsRaw_ && gsRawSaid_ < 200) ++gsRawSaid_, Log("trainer: gun shop: " + raw);
    gsRaw_ = raw;
    return best;
}
void GsWore(const GcGuid& copy, std::uint32_t gun, std::uint32_t kit) { gsWant_[copy] = GsWant{gun, kit, 0, 0, true}; gcRare_[copy] = kit; }
void GsPressStep(std::uint64_t now) {
    GsPress& p = gsPress_;
    if (!p.at || now < p.at) return;
    std::vector<GcGun> all; int inv = 0;
    const GcGun* g = GcRead(all, inv, true) ? GsCopy(all, p.copy) : nullptr;
    if (!g) { p.at = 0; return; }
    char b[190];
    const auto say = [&](const char* what) { std::snprintf(b, sizeof(b), "trainer: gun shop: %08X unique %08X %s: %s", p.gun, p.item, GsGunName(p.gun, p.item).c_str(), what); Log(b); };
    if (!p.item) {
        const auto w = gsWant_.find(p.copy);
        if (w != gsWant_.end()) { const SvKid* k = GcKit(*g, w->second.kit); if (!k || !k->worn) gsWant_.erase(w), gcRare_.erase(p.copy); }
        p.at = 0;
        return;
    }
    const SvKid* k = GcKit(*g, p.item);
    if (!p.step && p.mouse && GsDragged() && !(k && k->worn)) { p.at = 0; return; }
    if (p.plain) {
        if (!k) { say("is not on this copy"); p.at = 0; return; }
        if (k->worn) { gsWant_.erase(p.copy), gcRare_.erase(p.copy), gkForce_.erase(p.copy); say(p.step ? "(regular) on, by VYNE" : "(regular) on"); GsRenewSoon(now, p.copy), gsOwnNext_ = 0; p.at = 0; return; }
        if (p.step >= 8) { say("(regular) DOES NOT STAY ON"); p.at = 0; return; }
        gsWant_.erase(p.copy), gcRare_.erase(p.copy), gkForce_.erase(p.copy);
        GkWear(inv, *g, *k);
        ++p.step, p.at = now + 250;
        return;
    }
    if (k && k->worn && !p.worn) { GsWore(p.copy, p.gun, p.item); say(p.step ? "on, by VYNE" : "on, by the shop"); GsRenewSoon(now, p.copy), gsOwnNext_ = 0; p.at = 0; return; }
    if (p.worn) {
        if (!k || !k->worn) gsWant_.erase(p.copy), gcRare_.erase(p.copy), say("taken off by you");
        p.at = 0;
        return;
    }
    if (k) {
        if (p.step >= 8) { say("DOES NOT STAY ON"); p.at = 0; return; }
        GkWear(inv, *g, *k);
        ++p.step, p.at = now + 250;
        return;
    }
    const bool other = std::any_of(all.begin(), all.end(), [&](const GcGun& o) { return o.hash == p.gun && GcKit(o, p.item); });
    if (other && p.gave < 4) {
        unsigned long long sz = 0;
        const int rc = vicat::GiveItem(vicat::TitleBase(&sz), p.item, 1);
        std::snprintf(b, sizeof(b), "trainer: gun shop: %08X unique %08X is on another copy, one more asked for -> %d", p.gun, p.item, rc); Log(b);
        p.gave = rc > 0 ? p.gave + 1 : 4, p.step = 1, p.at = now + 600;
        return;
    }
    if (other) {
        say("only on another copy: that one is taken out after closing");
        std::erase_if(gsTake_, [&](const auto& t) { return t.first == p.gun; });
        gsTake_.push_back({p.gun, p.item});
        WswSay(SvUp(GsGunName(p.gun, p.item)) + ": YOU GET IT WHEN YOU CLOSE THE SHOP", 4000);
        p.at = 0;
        return;
    }
    if (p.step == 0 && now > p.until - 13000) {
        unsigned long long sz = 0;
        const int rc = vicat::GiveItem(vicat::TitleBase(&sz), p.item, 1);
        say(rc > 0 ? "the shop did nothing, given by VYNE" : "the shop did nothing and it could not be given");
        ++p.gave, p.step = 1, p.at = now + 600;
        return;
    }
    if (now > p.until) p.at = 0;
    else p.at = now + 200;
}
static bool GsIsWrap(std::uint32_t item) { for (const WepMod& m : kWepMods) if (m.hash == item) return m.cat >= 7 && m.cat <= 11; return false; }
GsSet GsInside(std::uint32_t id, const GcGun& g) {
    GsSet s;
    std::vector<std::uint32_t> all{id};
    static unsigned in[512];
    const int n = wardhook::gsBundle ? wardhook::gsBundle(id, in, 512) : 0;
    all.insert(all.end(), in, in + n);
    std::unordered_set<std::uint32_t> slots;
    const bool index = GfIndex();
    for (const std::uint32_t h : all) {
        if (h == g.hash) { s.gun = true; continue; }
        if (SvIsRare(h, g.hash)) { s.rare = h; continue; }
        if (GcKit(g, h)) { s.plain = h; continue; }
        const std::uint32_t slot = index ? GfSlotOf(h) : 0u;
        if (!slot && !GsIsWrap(h)) continue;
        if (std::find(s.parts.begin(), s.parts.end(), h) == s.parts.end()) s.parts.push_back(h), slots.insert(slot);
    }
    s.slots = static_cast<int>(slots.size());
    return s;
}
void GsPartPress(std::uint64_t now, int inv, const GcGun& g, const GsSet& s, bool mouse, std::uint64_t wait) {
    if (s.parts.empty()) return;
    GsWrap w;
    w.at = now + wait, w.gun = g.hash, w.item = s.parts[0], w.copy = g.guid, w.pick = s.parts, w.want = s.parts, w.mouse = mouse, w.full = s.slots >= 4;
    w.was = GsWorn(inv, g.guid);
    for (const SvKid& k : g.kits) if (k.worn && SvIsRare(k.item, g.hash)) w.kit = k.item;
    if (!w.kit && std::all_of(w.pick.begin(), w.pick.end(), [&](std::uint32_t p) { return std::binary_search(w.was.begin(), w.was.end(), p); })) return;
    const bool wrap = std::any_of(w.pick.begin(), w.pick.end(), [](std::uint32_t p) { return GsIsWrap(p); });
    std::unordered_set<std::uint32_t> slots;
    for (const std::uint32_t p : w.pick) slots.insert(GfSlotOf(p));
    if (w.kit && !w.full) for (const UniqueSet& u : kUniqueSets) if (u.item == w.kit) for (int i = 0; i < u.count; ++i) {
        const UniquePart& p = kUniqueParts[u.first + i];
        if (!p.hash || slots.count(p.slot) || (wrap && (GsIsWrap(p.hash) || p.slot == kUniqueColours)) || std::find(w.want.begin(), w.want.end(), p.hash) != w.want.end()) continue;
        w.want.push_back(p.hash);
    }
    gsWrap_ = w;
}
void GsWrapStep(std::uint64_t now) {
    GsWrap& w = gsWrap_;
    if (!w.at || now < w.at) return;
    std::vector<GcGun> all; int inv = 0;
    const GcGun* g = GcRead(all, inv, true) ? GsCopy(all, w.copy) : nullptr;
    if (!g) { w.at = 0; return; }
    const std::vector<SvKid> k = GsAllOn(inv, w.copy);
    const auto kid = [&](std::uint32_t item) -> const SvKid* { for (const SvKid& o : k) if (o.item == item) return &o; return nullptr; };
    const SvKid* plain = GsRegular(*g);
    char b[260];
    if (w.step == 0) {
        if (!w.tries && w.mouse && GsDragged() && GsWorn(inv, w.copy) == w.was) { w.at = 0; return; }
        if (!plain) { std::snprintf(b, sizeof(b), "trainer: gun shop: %08X has no regular look of its own, %08X can't go on", w.gun, w.item); Log(b); w.at = 0; return; }
        unsigned long long sz = 0;
        unsigned char* base = vicat::TitleBase(&sz);
        int asked = 0;
        for (const std::uint32_t p : w.want) {
            if (kid(p) || w.tries >= 4) continue;
            const std::uint32_t slot = GfSlotOf(p);
                unsigned long long under[2];
                std::memcpy(under, plain->guid, 16);
            const bool named = w.tries < 2 && slot;
            const int rc = named ? vicat::InvAddAt(base, inv, p, under, slot, 1) : vicat::GiveItem(base, p, 1);
            static int said = 0;
            if (said < 150) { ++said; char t[140]; std::snprintf(t, sizeof(t), "trainer: gun shop: %08X part %08X for place %08X: %s -> %d", w.gun, p, slot, named ? "put under this gun" : "given", rc); Log(t); }
            ++asked;
        }
        if (asked) { ++w.tries, w.at = now + 400; return; }
        w.step = 1;
    }
    if (w.step == 1) for (const std::uint32_t p : w.want) if (!kid(p)) { char t[120]; std::snprintf(t, sizeof(t), "trainer: gun shop: %08X did not take part %08X (place %08X)", w.gun, p, GfSlotOf(p)); Log(t); }
    if (std::none_of(w.pick.begin(), w.pick.end(), [&](std::uint32_t p) { return kid(p) != nullptr; })) {
        std::snprintf(b, sizeof(b), "trainer: gun shop: %08X does not come onto %08X", w.item, w.gun); Log(b); WswSay("THIS DOES NOT FIT THIS GUN", 3000); w.at = 0; return;
    }
    if (w.step <= 3) {
        gsWant_.erase(w.copy), gcRare_.erase(w.copy), gkForce_.erase(w.copy);
        if (gsPress_.copy == w.copy) gsPress_.at = 0;
        if (!plain) { w.at = 0; return; }
        if (GsWearsRare(*g) || !plain->worn) GkWear(inv, *g, *plain);
        int left = 0;
        for (const std::uint32_t p : w.want) {
            const SvKid* it = kid(p);
            if (!it || it->worn) continue;
            ++left;
            for (const SvKid& o : k) if (o.worn && o.item != p && GfSlotOf(p) && GfSlotOf(o.item) == GfSlotOf(p)) SvWear(inv, o.guid, false);
            SvWear(inv, it->guid, true);
        }
        if (left || w.step == 1) { ++w.step, w.at = now + 250; return; }
    }
    int on = 0, missing = 0;
    for (const std::uint32_t p : w.want) { const SvKid* it = kid(p); on += it && it->worn; missing += !it; }
    std::snprintf(b, sizeof(b), "trainer: gun shop: %08X on %08X (%s, unique before %08X): %d of %zu parts on, %d not possible, unique now %s", w.item, w.gun, w.full ? "a whole regular look" : "one thing", w.kit, on, w.want.size(), missing, GsWearsRare(*g) ? "STILL ON" : "off"); Log(b);
    gsOwnNext_ = 0;
    GsRenewSoon(now, w.copy), GsShowSoon(now, 0, w.copy);
    w.at = 0;
}
void GsGoPress(std::uint64_t now, const GsNow& n) {
    gsGo_ = GsGo{};
    const int cls = SvClass(n.gun);
    if (n.kind || !n.raw || cls < 1 || cls > 4 || SvTool(n.gun) || IsFists(ctx_.ped, n.gun)) return;
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv, true) || static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) return;
    GcGun g;
    g.hash = n.gun;
    const GsSet s = GsInside(n.raw, g);
    if (!s.gun && !s.rare) return;
    GsGo go;
    go.gun = n.gun, go.copy = n.copy, go.mouse = gsMouse_;
    go.to = n.to ? n.to : cls == 2 ? 0xF7B7206Au : cls == 3 ? 0xB840E53Du : 0x7F727EC5u;
    if (n.raw != n.gun) go.set.push_back(n.raw);
    for (const GcGun& o : all) go.had.push_back(o.guid);
    go.at = now + (n.shown ? 800 : 1600), go.end = now + 7000;
    gsGo_ = std::move(go);
}
void GsGoStep(std::uint64_t now) {
    GsGo& o = gsGo_;
    if (!o.at || now < o.at) return;
    if (gsNow_.page != 1 && gsNow_.gun != o.gun) { o.at = 0; return; }
    if (gsNow_.page == 1 && gsNow_.gun != o.gun) { o.at = 0; return; }
    if (o.mouse && !o.asked && GsDragged()) { o.at = 0; return; }
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv, true)) { o.at = 0; return; }
    const GcGun* g = nullptr;
    if (gsNow_.page == 2) g = GsCopy(all, gsNow_.copy);
    for (const GcGun& x : all) if (!g && x.hash == o.gun && std::find(o.had.begin(), o.had.end(), x.guid) == o.had.end()) g = &x;
    if (!g && o.copy != GcGuid{}) g = GsCopy(all, o.copy);
    for (const GcGun& x : all) if (!g && x.hash == o.gun && x.place >= 0) g = &x;
    for (const GcGun& x : all) if (!g && x.hash == o.gun && GsMineToUse(inv, x)) g = &x;
    char b[200];
    if (!g) {
        if (!o.asked) {
            o.asked = true, o.end = now + 4000, o.at = now + 100;
            wardhook::gsOwnNew.store(true), gsOwnNewEnd_ = now + 4200;
            const int rc = WswGive(o.gun, 3);
            OgLend(o.gun);
            std::snprintf(b, sizeof(b), "trainer: gun shop: %08X %s: the shop did not hand it over, given by VYNE -> %d", o.gun, GsGunName(o.gun, 0).c_str(), rc); Log(b);
            if (rc != 1) o.at = 0, gsOwnNewEnd_ = now;
            return;
        }
        if (now > o.end) { std::snprintf(b, sizeof(b), "trainer: gun shop: no copy of %08X came", o.gun); Log(b); o.at = 0; WswSay("GUN SHOP: THE GAME DID NOT GIVE THIS GUN", 3000); return; }
        o.at = now + 100;
        return;
    }
    const GcGun copy = *g;
    if (o.asked && std::none_of(gsLent_.begin(), gsLent_.end(), [&](const GsLent& l) { return l.g.guid == copy.guid; })) gsLent_.push_back({copy}), gsLent_.back().at = now, gsOwnNewEnd_ = now + 400;
    if (!o.set.empty()) {
        const GsSet s = GsInside(o.set[0], copy);
        if (s.rare) {
            const SvKid* k = GcKit(copy, s.rare);
            if (!k || !k->worn) { GsPress p; p.at = now, p.until = now + 12900, p.gun = o.gun, p.item = s.rare, p.copy = copy.guid; gsPress_ = p; }
        } else GsPartPress(now, inv, copy, s, false, 0);
    }
    if (gsNow_.page == 2) { o.at = 0; return; }
    std::snprintf(b, sizeof(b), "trainer: gun shop: %08X %s: MODIFY asked for (page %08X, %s)", o.gun, GsGunName(o.gun, 0).c_str(), o.to, o.set.empty() ? "the gun" : "a bundle"); Log(b);
    { std::lock_guard<std::mutex> l(wardhook::gsOwnMx); wardhook::gsOpenId = copy.guid; }
    wardhook::gsOpenTo.store(o.to), wardhook::gsOpenEnd.store(now + 3000);
    gsOwnNext_ = 0, gsPageNext_ = std::min(gsPageNext_, now + 200);
    o.at = 0;
}
std::vector<std::uint32_t> GsWorn(int inv, const GcGuid& copy) {
    std::vector<std::uint32_t> v;
    for (const SvKid& k : GsAllOn(inv, copy)) if (k.worn) v.push_back(k.item);
    std::sort(v.begin(), v.end());
    return v;
}
static std::string GsDiff(const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b) {
    std::string s;
    for (const std::uint32_t h : a) if (!std::binary_search(b.begin(), b.end(), h)) { char x[12]; std::snprintf(x, sizeof(x), " %08X", h); s += x; }
    return s;
}
void GsShowSoon(std::uint64_t now, std::uint32_t gun, const GcGuid& copy) {
    std::lock_guard<std::mutex> l(wardhook::gsOwnMx);
    wardhook::gsShowId = copy, wardhook::gsShowGun.store(gun), wardhook::gsShowPage.store(gsListAt_), wardhook::gsShowEnd.store(now + 2500);
}
void GsFollow(std::uint64_t now, const GsNow& n, bool press) {
    if (now >= gsInvAt_) { std::vector<SvInst> body; gsInvAt_ = now + 500, gsInv_ = 0, SvBodyNow(body, gsInv_); }
    const int inv = gsInv_;
    if (!inv || inv == -1) return;
    char b[260];
    for (GsLent& l : gsLent_) if (!l.seen && now > l.at + 300) l.seen = true, l.had = GsWorn(inv, l.g.guid);
    if (n.page == 2 && n.shown) {
        if (gsEdit_.copy != n.copy || gsEdit_.check) gsEdit_ = GsEdit{}, gsEdit_.copy = n.copy, gsEdit_.gun = n.gun, gsEdit_.in = gsEdit_.last = GsWorn(inv, n.copy);
        if (now >= gsEdit_.next) gsEdit_.next = now + 150, gsEdit_.last = GsWorn(inv, n.copy);
    } else if (gsEdit_.gun && !gsEdit_.check) gsEdit_.check = now + 900;
    if (gsEdit_.check && now >= gsEdit_.check && n.page == 1) {
        const std::vector<std::uint32_t> is = GsWorn(inv, gsEdit_.copy);
        const std::string lost = GsDiff(gsEdit_.last, is), more = GsDiff(is, gsEdit_.last);
        std::snprintf(b, sizeof(b), "trainer: gun shop: %08X after MODIFY: %zu things on it%s%s%s%s", gsEdit_.gun, is.size(), lost.empty() ? ", nothing lost" : ", lost", lost.c_str(), more.empty() ? "" : ", new", more.c_str()); Log(b);
        if (is != gsEdit_.in) {
            std::uint32_t kit = 0;
            std::vector<GcGun> all; int i2 = 0;
            if (GcRead(all, i2, true)) if (const GcGun* g = GsCopy(all, gsEdit_.copy)) kit = g->kit && SvIsRare(g->kit, g->hash) ? g->kit : 0;
            if (wardhook::gsRename) wardhook::gsRename(gsEdit_.gun, kit ? GsMark(GsGunName(gsEdit_.gun, kit)).c_str() : nullptr);
            if (n.gun == gsEdit_.gun && n.shown && gsListAt_) GsShowSoon(now, 0, gsEdit_.copy);
        }
        gsEdit_ = GsEdit{};
    }
    if (n.page != 1 || n.gun != gsFreshGun_) gsFreshGun_ = n.page == 1 ? n.gun : 0, gsFresh_ = 0, gsFreshAt_ = now + 300;
    else if (!n.shown && n.gun && gsListAt_ && gsFresh_ < 4 && now >= gsFreshAt_ && !gsGo_.at && !wardhook::gsShowEnd.load()) {
        gsFreshAt_ = now + 600;
        std::vector<GcGun> all; int i2 = 0;
        if (GcRead(all, i2, true))
            for (const GcGun& g : all)
                if (g.hash == n.gun && GsMineToUse(i2, g)) { ++gsFresh_; GsShowSoon(now, n.gun, g.guid); break; }
    }
    if (press && n.page == 1 && n.gun) gsTap_ = GsTap{now + 1500, n.gun, n.copy, n.shown ? GsWorn(inv, n.copy) : std::vector<std::uint32_t>{}};
    if (gsTap_.at && now >= gsTap_.at) {
        const bool own = gsTap_.copy != GcGuid{};
        const std::vector<std::uint32_t> is = own ? GsWorn(inv, gsTap_.copy) : std::vector<std::uint32_t>{};
        const std::string more = GsDiff(is, gsTap_.had);
        if (!own) {
            std::vector<GcGun> all; int i2 = 0, copies = 0;
            std::string on;
            if (GcRead(all, i2, true)) for (const GcGun& g : all) if (g.hash == gsTap_.gun && GsMineToUse(i2, g)) ++copies, on += " [" + std::to_string(GsWorn(inv, g.guid).size()) + " things on it, place " + std::to_string(g.place) + "]";
            std::snprintf(b, sizeof(b), "trainer: gun shop: %08X pressed as a new gun: %d of yours now%s", gsTap_.gun, copies, on.substr(0, 150).c_str()); Log(b);
        }
        if (gsRawSaid_ < 200) { ++gsRawSaid_; std::snprintf(b, sizeof(b), "trainer: gun shop: pressed in the list on %08X (%s), now page %d%s%s", gsTap_.gun, own ? "your own copy" : "the plain gun", n.page, more.empty() ? "" : ", new on it:", more.c_str()); Log(b); }
        gsTap_.at = 0;
    }
}
void GsKeepOn(std::uint64_t now) {
    if (gsWant_.empty() || gsPress_.at) return;
    static std::uint64_t next = 0;
    if (now < next) return;
    next = now + (now < gsQuick_ ? 60 : 250);
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv, true)) return;
    for (auto& w : gsWant_) {
        const GcGun* g = GsCopy(all, w.first);
        const SvKid* k = g ? GcKit(*g, w.second.kit) : nullptr;
        if (k && k->worn && w.second.show && gsNow_.page == 1 && gsNow_.copy == w.first && gsListAt_) {
            std::lock_guard<std::mutex> l(wardhook::gsOwnMx);
            w.second.show = false, wardhook::gsShowId = w.first, wardhook::gsShowGun.store(0), wardhook::gsShowPage.store(gsListAt_), wardhook::gsShowEnd.store(now + 3000);
        }
        if (!k || k->worn || w.second.tries >= 8 || now < w.second.next) continue;
        ++w.second.tries, w.second.next = now + 250, w.second.show = true;
        GkWear(inv, *g, *k);
        char b[150]; std::snprintf(b, sizeof(b), "trainer: gun shop: %08X lost its unique %08X when the page closed, put on again (%d)", w.second.gun, w.second.kit, w.second.tries); Log(b);
    }
}
void GunShopWatch(std::uint64_t now) {
    GsFindPages(now);
    GsOwnTell(now);
    if (!gsWasRead_) {
        std::vector<GcGun> all; int inv = 0;
        if (GcRead(all, inv, true)) { gsWasRead_ = true; for (const GcGun& g : all) if (g.place >= 0 && (g.cls == 2 || g.cls == 3)) gsWas_.push_back(g.guid); }
    }
    const GsNow n = GsLook();
    if (n.page != gsNow_.page || n.gun != gsNow_.gun || n.copy != gsNow_.copy) {
        if (gsPageSaid_++ < 60) {
            char b[150]; std::snprintf(b, sizeof(b), "trainer: gun shop: page %d (1 = guns, 2 = modify), %08X %s, %s", n.page, n.gun, n.gun ? GsGunName(n.gun, 0).c_str() : "-", n.shown ? "your own copy" : "the plain gun"); Log(b);
        }
        if (n.page != gsNow_.page) {
            gsPageNext_ = std::min(gsPageNext_, now + 150);
            if (gsNow_.page == 2) { gsQuick_ = now + 2000; for (auto& w : gsWant_) w.second.show = true, w.second.tries = 0; }
            std::vector<GcGun> all; int inv = 0;
            if (n.page == 2 && !gsWant_.count(n.copy) && GcRead(all, inv, true))
                if (const GcGun* g = GsCopy(all, n.copy)) if (g->kit && SvIsRare(g->kit, g->hash)) GsWore(g->guid, g->hash, g->kit);
        }
    }
    gsNow_ = n;
    if (gsListAt_ && n.page == 1 && wardhook::gsShowEnd.load()) wardhook::gsShowPage.store(gsListAt_);
    const bool down = mny::Key(VK_RETURN) || mny::Key(VK_LBUTTON) || (mny::ReadPad().buttons & mny::kPadA), press = down && !gsDown_;
    if (press) gsDownAt_ = now, gsMouse_ = !mny::Key(VK_RETURN) && !(mny::ReadPad().buttons & mny::kPadA);
    if (!down && gsDown_) gsUpAt_ = now;
    gsDown_ = down;
    if (press && n.page == 1) {
        gsPageNext_ = std::min(gsPageNext_, now + 400);
        GsGoPress(now, n);
    }
    if (n.page == 2) {
        if (gsModded_.empty() || gsModded_.back() != n.copy) std::erase(gsModded_, n.copy), gsModded_.push_back(n.copy);
        for (GsLent& l : gsLent_) if (l.g.guid == n.copy) l.used = true;
        if (press) {
            GsPress p;
            p.at = now + 600, p.until = now + 15000, p.gun = n.gun, p.copy = n.copy;
            p.mouse = gsMouse_;
            std::vector<GcGun> all; int inv = 0;
            const GcGun* g = n.raw && GcRead(all, inv, true) ? GsCopy(all, n.copy) : nullptr;
            GsSet s;
            if (g) s = GsInside(n.raw, *g);
            if (s.rare) { const SvKid* k = GcKit(*g, s.rare); p.item = s.rare, p.worn = k && k->worn != 0; }
            else if (g && s.plain && s.parts.empty()) { const SvKid* k = GcKit(*g, s.plain); p.item = s.plain, p.plain = true, p.worn = k && k->worn != 0; }
            else if (g && (!n.kind || (n.kind != 1 && GsWearsRare(*g)))) GsPartPress(now, inv, *g, s, gsMouse_, 900);
            char in[90]; std::snprintf(in, sizeof(in), "; in it: unique %08X, look %08X, %zu parts", s.rare, s.plain, s.parts.size()); gsMarkRaw_ += in;
            char b[330]; std::snprintf(b, sizeof(b), "trainer: gun shop: pressed on %08X for %08X%s (%s)", n.raw, n.gun, p.plain ? ", a regular look" : p.item ? p.worn ? ", a unique it already wears" : ", a unique" : "", gsMarkRaw_.c_str()); if (gsRawSaid_ < 200) ++gsRawSaid_, Log(b);
            if (gsPress_.at && gsPress_.item && gsPress_.item == p.item && gsPress_.copy == p.copy) gsPress_.again = true;
            else if (p.item || gsWant_.count(p.copy)) gsPress_ = p;
        }
    } else GsKeepOn(now);
    GsFollow(now, n, press);
    GsPressStep(now);
    GsWrapStep(now);
    GsGoStep(now);
}
void GunShopAfterStart(std::uint64_t now) { gsAfterAt_ = now + 900, gsAfterEnd_ = now + 20000; for (const auto& w : gsWant_) gkForce_[w.first] = w.second.kit; }
void GunShopAfter(std::uint64_t now) {
    if (!gsAfterAt_ || now < gsAfterAt_) return;
    gsAfterAt_ = now + 120;
    if (gc_.stage || svGun_.stage || gr_.stage || vf_.phase || wsw_.stage || gkStage_ >= 2 || ctx_.inVehicle || A::IS_ENTITY_DEAD(ctx_.ped)) {
        if (now > gsAfterEnd_) gsAfterAt_ = 0, Log("trainer: gun shop: afterwards: something else kept going, your guns stay in the stash");
        return;
    }
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv, true)) { if (now > gsAfterEnd_) gsAfterAt_ = 0; return; }
    char b[150];
    int left = 0, gone = 0;
    for (GsLent& l : gsLent_) {
        if (l.used || l.tries > 8) continue;
        const GcGun* g = GsCopy(all, l.g.guid);
        if (g && !l.tries && l.seen) {
            const std::string more = GsDiff(GsWorn(inv, l.g.guid), l.had);
            if (!more.empty()) {
                l.used = true, std::erase(gsModded_, l.g.guid), gsModded_.push_back(l.g.guid);
                Log("trainer: gun shop: a free copy stays, you bought for it:" + more);
                continue;
            }
        }
        if (!g || g->place >= 0) { ++gone, l.tries = 99; continue; }
        GrDelete(g->guid.data(), kGrWhy[l.tries++ % 4]), ++left;
    }
    if (gone) { std::snprintf(b, sizeof(b), "trainer: gun shop: %d unused free copies taken back", gone); Log(b); }
    if (left) return;
    const Feature* to = Find("weapon.gunshopto");
    const bool stash = to && to->i == 1;
    int kept = 0;
    while (!gsModded_.empty()) {
        const GcGuid id = gsModded_.front();
        gsModded_.erase(gsModded_.begin());
        const GcGun* g = GsCopy(all, id);
        if (!g || g->place >= 0) continue;
        if (stash) { ++kept; continue; }
        const int later = static_cast<int>(std::count_if(gsModded_.begin(), gsModded_.end(), [&](const GcGuid& o) { const GcGun* x = GsCopy(all, o); return x && x->place < 0 && x->cls == g->cls; }));
        if (later >= 2) continue;
        std::snprintf(b, sizeof(b), "trainer: gun shop: %08X %s goes into your loadout", g->hash, GcName(*g).c_str()); Log(b);
        if (g->cls == 2 || g->cls == 3) { if (exists_("_0xFC28595CA0088AF6")) GcSwap(all, inv, *g); }
        else WswEquip(g->hash);
        gsAfterEnd_ = now + 20000;
        return;
    }
    while (stash && !gsWas_.empty()) {
        const GcGuid id = gsWas_.back();
        const GcGun* g = GsCopy(all, id);
        const GcGun* off = nullptr;
        if (g && g->place < 0) for (const GcGun& x : all) if (x.place >= 0 && x.cls == g->cls && std::find(gsWas_.begin(), gsWas_.end(), x.guid) == gsWas_.end() && !std::count(gsBack_.begin(), gsBack_.end(), x.guid)) { off = &x; break; }
        gsWas_.pop_back(), gsBack_.push_back(id);
        if (!off || !exists_("_0xFC28595CA0088AF6")) continue;
        GbArm();
        const int rc = GcMove(inv, off->guid.data(), g->guid.data());
        std::snprintf(b, sizeof(b), "trainer: gun shop: %08X to the stash, %08X back on you -> %d", off->hash, g->hash, rc); Log(b);
        if (rc == 1) GhSoon(300), GbLook(900);
        gsAfterAt_ = now + 600, gsAfterEnd_ = now + 20000;
        return;
    }
    gsBack_.clear();
    if (kept) WswSay(std::to_string(kept) + (kept == 1 ? " GUN" : " GUNS") + " IN YOUR STASH: SWAP AT A CAR TRUNK OR ON THE WEAPON WHEEL", 5000);
    if (!gsTake_.empty()) {
        const auto t = gsTake_.back();
        gsTake_.pop_back();
        if (stash) for (const GcGun& g : all) if (g.hash == t.first && GcKit(g, t.second)) { gkForce_[g.guid] = t.second; break; }
        if (!stash) GcTakeOwned(t.first, t.second, GsGunName(t.first, t.second));
        gsAfterEnd_ = now + 20000;
        return;
    }
    for (const auto& w : gsWant_) gkForce_[w.first] = w.second.kit;
    gsAfterAt_ = 0;
    GkSoon(200);
}
