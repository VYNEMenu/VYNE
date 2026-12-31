struct GcGun { std::uint32_t hash = 0; int cls = 0; int place = -1; std::array<unsigned char, 16> guid{}; std::uint32_t kit = 0; std::vector<SvKid> kits; };
std::map<std::string, std::array<unsigned char, 16>> gcBox_;
struct GcJob { int stage = 0; std::uint64_t until = 0, next = 0; GcGun to; std::uint32_t rare = 0; std::string name; std::vector<std::array<unsigned char, 16>> had; } gc_;
bool GcSwapOn() { const Feature* f = Find("weapon.wheelswap"); return f && f->on && !(ctx_.inVehicle && wardhook::cwN.load(std::memory_order_relaxed)); }
bool GcOn() { const Feature* f = Find("weapon.carryall"); return f && f->on; }
std::string GcName(const GcGun& g) {
    if (g.kit && SvIsRare(g.kit, g.hash)) for (const auto& r : kRareWeapons) if (r.item == g.kit && r.name) return r.name;
    for (const auto& w : kAllWeapons) if (w.hash == g.hash && w.name) return w.name;
    return "GUN";
}
bool GcBoxOf(int inv, unsigned char out[16]) { __try { return InvFindGun(inv, 0x7A2BBA25u, 0, out); } __except (1) { return false; } }
bool GcRead(std::vector<GcGun>& out, int& inv, bool melee = false) {
    out.clear();
    std::vector<SvInst> body;
    SvBodyNow(body, inv);
    if (!inv || inv == -1) return false;
    const std::string who = PlayerRig();
    for (const SvInst& b : body) {
        if (!b.own) continue;
        std::array<unsigned char, 16> box{};
        if (SvParent(inv, b.guid, box.data())) { gcBox_[who] = box; break; }
    }
    auto it = gcBox_.find(who);
    if (it == gcBox_.end()) {
        std::array<unsigned char, 16> box{};
        if (!GcBoxOf(inv, box.data())) return false;
        it = gcBox_.emplace(who, box).first;
    }
    static SvKid kid[256];
    const int n = SvKids(inv, it->second.data(), 0, kid, 256);
    for (int i = 0; i < n; ++i) {
        GcGun g; g.hash = kid[i].item; g.cls = SvClass(g.hash);
        const bool blade = melee && (g.cls == 1 || g.cls == 4) && g.hash != 0x5595784Fu && !IsFists(ctx_.ped, g.hash);
        if ((g.cls != 2 && g.cls != 3 && !blade) || SvTool(g.hash)) continue;
        std::memcpy(g.guid.data(), kid[i].guid, 16);
        if (blade) {
            const std::uint32_t h = GhHolder(inv, kid[i].guid);
            if (h == static_cast<std::uint32_t>(inv) || h == 0xFFFFFFFFu) g.place = 99;
        }
        for (const SvInst& b : body) if (b.own && !std::memcmp(b.guid, g.guid.data(), 16)) g.place = SvPl(b);
        if (const unsigned slot = UniqueSlotForBase(g.hash)) {
            SvKid k[32]; const int c = SvKids(inv, g.guid.data(), slot, k, 32);
            for (int q = 0; q < c; ++q) if (k[q].worn) { g.kit = k[q].item; if (SvIsRare(g.kit, g.hash)) break; }
            if (c > 0) g.kits.assign(k, k + c);
        }
        out.push_back(g);
    }
    std::sort(out.begin(), out.end(), [](const GcGun& a, const GcGun& b) { return a.cls != b.cls ? a.cls > b.cls : a.hash != b.hash ? a.hash < b.hash : a.guid < b.guid; });
    return n >= 0;
}
int GcMove(int inv, const unsigned char* off, const unsigned char* on) {
    __try {
        struct alignas(16) Entry { unsigned char b[0x40]; };
        alignas(16) Entry e[2] = {};
        alignas(16) unsigned char list[0x50] = {};
        int n = 0;
        auto add = [&](const unsigned char* g, int what) {
            *reinterpret_cast<int*>(e[n].b + 8) = inv; std::memcpy(e[n].b + 0xC, g, 16);
            *reinterpret_cast<int*>(e[n].b + 0x1C) = what; *reinterpret_cast<int*>(e[n].b + 0x24) = 1;
            *reinterpret_cast<unsigned char**>(list + 0x28 + n * 8) = e[n].b; ++n;
        };
        if (off) add(off, 1);
        if (on) add(on, 2);
        *reinterpret_cast<int*>(list + 8) = n; *reinterpret_cast<int*>(list + 0x10) = 8;
        return static_cast<int>(RawNative("_0xFC28595CA0088AF6", {ctx_.ped.lo, ctx_.ped.hi, 0, 0, reinterpret_cast<std::uint64_t>(list)})[0] & 0xFF);
    } __except (1) { return -1; }
}
void GcHold(const unsigned char* guid, bool now = false) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        wardhook::drawOurs = true;
        RawNative("SET_CURRENT_PED_WEAPON_BY_GUID", {ctx_.ped.lo, ctx_.ped.hi, reinterpret_cast<std::uint64_t>(g), now ? 1u : 0u, 0, 0, 0, 4});
    } __except (1) {}
    wardhook::drawOurs = false;
}
bool GcFull(int cls) {
    std::vector<SvInst> body; int inv = 0;
    SvBodyNow(body, inv);
    return std::count_if(body.begin(), body.end(), [&](const SvInst& b) { return b.own && SvClass(b.hash) == cls; }) >= 2;
}
void GcSwap(const std::vector<GcGun>& all, int inv, GcGun to) {
    const GcGun* off = nullptr; int same = 0;
    for (const GcGun& g : all) if (g.place >= 0 && g.cls == to.cls) { ++same; if (!off || g.place == 0 || (off->place != 0 && g.hash == SvInHand())) off = &g; }
    if (off && off->place != 0 && off->hash != SvInHand() && same < 2) off = nullptr;
    if (off) GbArm();
    const int rc = GcMove(inv, off ? off->guid.data() : nullptr, to.guid.data());
    char b[170]; std::snprintf(b, sizeof(b), "trainer: gun wheel: %08X put away (place %d), %08X taken -> %d", off ? off->hash : 0, off ? off->place : -1, to.hash, rc); Log(b);
    if (rc != 1) { WswSay("THE GAME DID NOT SWAP THAT GUN (NOTHING LOST)"); gc_ = GcJob{}; return; }
    if (off) GhSoon(300), GbLook(900);
    gc_.stage = 3; gc_.to = to; gc_.until = GetTickCount64() + 2500; gc_.next = GetTickCount64() + 60;
}
std::array<unsigned char, 16> ghFirst_{}; std::uint32_t ghFirstGun_ = 0;
int ghProof_ = 0, ghLeft_ = 0;
std::uint64_t ghAt_ = 0;
void GhSoon(std::uint64_t ms) { ghAt_ = GetTickCount64() + ms; ghLeft_ = 6; }
std::uint32_t GhHolder(int inv, const unsigned char* guid) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        const unsigned long long o = RawNative("_INVENTORY_GET_ITEM_DATA_WITH_GUID", {InvArg(inv), reinterpret_cast<std::uint64_t>(g)})[0];
        std::uint32_t h = 0;
        return o && vicat::SnapRead(&h, o + 0x10, 4) ? h : 0xFFFFFFFFu;
    } __except (1) { return 0xFFFFFFFFu; }
}
int GhFile(int inv, const unsigned char* guid) {
    __try {
        unsigned char r[128];
        if (!InvRecOf(inv, guid, r) || RecSlot(r) != 0xB0D77466u) return -2;
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        return static_cast<int>(RawNative("_0x3785B81DE362C478", {InvArg(inv), reinterpret_cast<std::uint64_t>(g)})[0]);
    } __except (1) { return -1; }
}
void GhTick(std::uint64_t now) {
    if (!ghAt_ || now < ghAt_) return;
    if (gr_.stage || svGun_.stage || gcUp_ || gcAskedAt_ || A::IS_ENTITY_DEAD(ctx_.ped)) { ghAt_ = now + 200; return; }
    ghAt_ = 0;
    if (ghProof_ < 0 || !GcSwapOn() || !SvInvOk() || !exists_("_0x3785B81DE362C478") || !exists_("_INVENTORY_GET_ITEM_DATA_WITH_GUID")) return;
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv) || static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) return;
    static SvKid kid[256];
    const int n = SvKids(inv, gcBox_[PlayerRig()].data(), 0, kid, 256);
    char b[190];
    if (ghProof_ == 1) {
        bool there = false;
        for (int i = 0; i < n; ++i) there = there || !std::memcmp(kid[i].guid, ghFirst_.data(), 16);
        const std::uint32_t h = there ? GhHolder(inv, ghFirst_.data()) : 0;
        if (there && h && ghLeft_-- > 0) { ghAt_ = now + 200; return; }
        ghProof_ = there && !h ? 2 : -1;
        std::snprintf(b, sizeof(b), "trainer: gun shelf: the first one (%08X) %s, holder %08X", ghFirstGun_, there ? "is still yours" : "IS GONE, giving it back", h); Log(b);
        if (!there) WswGive(ghFirstGun_, 3);
        if (ghProof_ < 0) return;
        ghLeft_ = 6;
    }
    int hidden = 0, did = 0, other = 0;
    for (int i = 0; i < n; ++i) {
        const int cls = SvClass(kid[i].item);
        if (kid[i].slot != 0xB0D77466u || (cls != 2 && cls != 3) || SvTool(kid[i].item)) continue;
        if (std::any_of(all.begin(), all.end(), [&](const GcGun& g) { return g.place >= 0 && !std::memcmp(g.guid.data(), kid[i].guid, 16); })) continue;
        const std::uint32_t h = GhHolder(inv, kid[i].guid);
        if (h != (static_cast<std::uint32_t>(inv) | 0x100u)) { other += h != 0; continue; }
        ++hidden;
        if (did >= 12 || (ghProof_ == 0 && did)) continue;
        const int rc = GhFile(inv, kid[i].guid);
        ++did;
        if (ghProof_ == 0) { std::memcpy(ghFirst_.data(), kid[i].guid, 16); ghFirstGun_ = kid[i].item; std::snprintf(b, sizeof(b), "trainer: gun shelf: trying one first: %08X -> %d", kid[i].item, rc); Log(b); }
    }
    if (did && ghProof_ == 0) { ghProof_ = 1; ghLeft_ = 8; ghAt_ = now + 200; return; }
    if (hidden) { std::snprintf(b, sizeof(b), "trainer: gun shelf: %d swapped out guns were hidden, %d back in the wheel's list (%zu owned, %d elsewhere)", hidden, did, all.size(), other); Log(b); }
    if (ghLeft_-- > 0) ghAt_ = now + (did ? 150 : 350);
}
bool GcGive(std::uint32_t hash, std::uint32_t rare, const std::string& name) {
    const int cls = SvClass(hash);
    if (!GcOn() || (cls != 2 && cls != 3) || SvTool(hash) || gc_.stage || svGun_.stage || ctx_.inVehicle || !SvInvOk() || !exists_("_0xFC28595CA0088AF6") || !GcFull(cls)) return false;
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv)) return false;
    GcJob j;
    for (const GcGun& g : all) j.had.push_back(g.guid);
    if (WswGive(hash, 3) != 1) return false;
    j.stage = 1; j.to.hash = hash; j.to.cls = cls; j.rare = rare; j.name = name; j.until = GetTickCount64() + 3000; j.next = GetTickCount64() + 60;
    gc_ = std::move(j);
    WswSay("GETTING " + name + "...", 1500);
    return true;
}
using GcGuid = std::array<unsigned char, 16>;
std::map<GcGuid, std::uint32_t> gcRare_, gkForce_;
std::vector<GcGuid> gkBody_;
struct GkSet { GcGuid gun{}; std::uint32_t hash = 0, kit = 0; };
std::vector<GkSet> gkSet_;
std::uint64_t gkAt_ = 0; int gkStage_ = 0, gkTry_ = 0; std::string gkWho_;
static const SvKid* GcKit(const GcGun& g, std::uint32_t kit) { for (const SvKid& k : g.kits) if (k.item == kit) return &k; return nullptr; }
static bool GcHasRare(const GcGun& g) { return std::any_of(g.kits.begin(), g.kits.end(), [&](const SvKid& k) { return SvIsRare(k.item, g.hash); }); }
void GkSoon(std::uint64_t ms) { gkAt_ = GetTickCount64() + ms; gkTry_ = 0; if (gkStage_ == 0) gkStage_ = 1; }
void GkWear(int inv, const GcGun& g, const SvKid& k) {
    SvWear(inv, k.guid, true);
    for (const SvKid& o : g.kits) if (o.worn && std::memcmp(o.guid, k.guid, 16)) SvWear(inv, o.guid, false);
}
void GkTick(std::uint64_t now) {
    const std::string who = PlayerRig();
    if (who != gkWho_) { gkWho_ = who; gkBody_.clear(); gkSet_.clear(); gkStage_ = 1; gkTry_ = 0; gkAt_ = now + 6000; GhSoon(6500); }
    if (!gkStage_ || now < gkAt_) return;
    if (gc_.stage || svGun_.stage || vf_.phase || wsw_.stage || gr_.stage || gcUp_ || gcAskedAt_ || gcTurnAt_ || gcTakeUntil_ || ctx_.inVehicle || A::IS_ENTITY_DEAD(ctx_.ped) || !SvInvOk()) { gkAt_ = now + 250; return; }
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv)) { gkStage_ = 0; return; }
    char b[170];
    if (gkStage_ == 1) {
        gkSet_.clear();
        int stored = 0;
        for (const GcGun& g : all) {
            if (!GcHasRare(g)) continue;
            std::uint32_t want = 0;
            if (const auto f = gkForce_.find(g.guid); f != gkForce_.end() && GcKit(g, f->second)) want = f->second;
            else if (SvIsRare(g.kit, g.hash)) want = g.kit;
            else if (const auto r = gcRare_.find(g.guid); r != gcRare_.end() && GcKit(g, r->second)) want = r->second;
            if (!want) continue;
            gcRare_[g.guid] = want;
            const SvKid* k = GcKit(g, want);
            const bool extra = std::any_of(g.kits.begin(), g.kits.end(), [&](const SvKid& o) { return o.worn && o.item != want; });
            if (g.place < 0) {
                if (!k->worn || extra) GkWear(inv, g, *k), ++stored;
                continue;
            }
            const bool fresh = std::find(gkBody_.begin(), gkBody_.end(), g.guid) == gkBody_.end();
            if (k->worn && !extra && !fresh) continue;
            for (const SvKid& o : g.kits) if (!SvIsRare(o.item, g.hash)) { SvWear(inv, o.guid, true); break; }
            std::snprintf(b, sizeof(b), "trainer: gun keep: %08X at place %d: unique %08X %s (it wore %08X)", g.hash, g.place, want, NameForHash(want), g.kit); Log(b);
            gkSet_.push_back({g.guid, g.hash, want});
        }
        gkForce_.clear();
        gkBody_.clear();
        for (const GcGun& g : all) if (g.place >= 0) gkBody_.push_back(g.guid);
        if (stored) { std::snprintf(b, sizeof(b), "trainer: gun keep: %d stored guns wear their unique again (%zu owned)", stored, all.size()); Log(b); }
        gkStage_ = gkSet_.empty() ? 0 : 2; gkAt_ = now + 150;
        return;
    }
    int off = 0;
    for (const GkSet& s : gkSet_) for (const GcGun& g : all) if (g.guid == s.gun) if (const SvKid* k = GcKit(g, s.kit)) {
        if (gkStage_ == 2 || !k->worn) GkWear(inv, g, *k);
        off += !k->worn;
    }
    if (gkStage_ == 2) { gkStage_ = 3; gkAt_ = now + 200; return; }
    if (off && ++gkTry_ < 5) { gkAt_ = now + 200; return; }
    std::snprintf(b, sizeof(b), "trainer: gun keep: %zu unique(s) on your body, %d not worn", gkSet_.size(), off); Log(b);
    gkStage_ = 0; gkSet_.clear();
}
bool GcTakeOwned(std::uint32_t hash, std::uint32_t rare, const std::string& name, bool any = false) {
    std::vector<GcGun> all; int inv = 0;
    if (!SvInvOk() || !exists_("_0xFC28595CA0088AF6") || !GcRead(all, inv)) return false;
    const GcGun* pick = nullptr; int best = 0;
    for (const GcGun& g : all) {
        if (g.hash != hash) continue;
        int s = 0;
        if (rare) s = g.kit == rare ? 4 : GcKit(g, rare) ? 2 : 0;
        else if (!GcHasRare(g)) s = g.place >= 0 ? (any ? 2 : 0) : 4;
        else if (any) s = 1;
        if (s && rare && g.place >= 0) ++s;
        if (s > best) best = s, pick = &g;
    }
    if (!pick) return false;
    const GcGun g = *pick;
    if (rare) gkForce_[g.guid] = rare;
    char b[150]; std::snprintf(b, sizeof(b), "trainer: gun keep: %08X %s is already yours (place %d), taking it out", hash, name.c_str(), g.place); Log(b);
    if (g.place >= 0) {
        heldWeapon_ = g.hash; GcHold(g.guid.data());
        WswSay(name + " (YOU ALREADY HAVE IT ON YOU)", 2500); GkSoon(100);
        return true;
    }
    gc_ = GcJob{}; gc_.name = name;
    GcSwap(all, inv, g);
    return true;
}
void GcAwaitRare(std::uint32_t hash, std::uint32_t rare, const std::string& name) {
    gc_ = GcJob{}; gc_.stage = 4; gc_.to.hash = hash; gc_.to.cls = SvClass(hash); gc_.rare = rare; gc_.name = name;
    gc_.until = GetTickCount64() + 3000; gc_.next = GetTickCount64() + 60;
}
bool GcRefused(std::uint32_t hash, std::uint32_t rare, const std::string& name) {
    const int cls = SvClass(hash);
    if (!GcOn() || (cls != 2 && cls != 3) || SvTool(hash) || gc_.stage || svGun_.stage || ctx_.inVehicle) return false;
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv)) return false;
    const bool own = std::any_of(all.begin(), all.end(), [&](const GcGun& g) { return g.hash == hash; });
    char b[150]; std::snprintf(b, sizeof(b), "trainer: gun keep: the game refused %08X %s; you own %zu guns, this one %s", hash, name.c_str(), all.size(), own ? "too" : "not"); Log(b);
    if (own && !rare) return GcTakeOwned(hash, 0, name, true);
    unsigned long long sz = 0;
    if (own) {
        if (vicat::GiveItem(vicat::TitleBase(&sz), rare, 1) != 1) return false;
        GcAwaitRare(hash, rare, name);
        return true;
    }
    GcJob j;
    for (const GcGun& g : all) j.had.push_back(g.guid);
    if (WswGive(hash, 3) != 1) return false;
    if (rare) vicat::GiveItem(vicat::TitleBase(&sz), rare, 1);
    j.stage = 1; j.to.hash = hash; j.to.cls = cls; j.rare = rare; j.name = name; j.until = GetTickCount64() + 3000; j.next = GetTickCount64() + 60;
    gc_ = std::move(j);
    return true;
}
struct GrJob { GcGuid one{}; std::string what; bool stored = false; int stage = 0, start = 0; std::uint64_t next = 0, until = 0; std::map<GcGuid, int> tries; } gr_;
std::uint64_t grAsk_ = 0; bool grAskStored_ = false;
int GrDelete(const unsigned char* guid, std::uint32_t why) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        return static_cast<int>(RawNative("_REMOVE_WEAPON_FROM_PED_BY_GUID", {ctx_.ped.lo, ctx_.ped.hi, reinterpret_cast<std::uint64_t>(g), why})[0]);
    } __except (1) { return -1; }
}
static constexpr std::uint32_t kGrWhy[] = {0xE4DF46D5u, 0x518E61DCu, 0xBA153268u, 0x1FD3F26Bu};
static constexpr int kGrTries = 8;
int GrDrop(int inv, const unsigned char* guid) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        return static_cast<int>(RawNative("_0x3785B81DE362C478", {InvArg(inv), reinterpret_cast<std::uint64_t>(g)})[0]);
    } __except (1) { return -1; }
}
int GrCount(int inv, const unsigned char* guid) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        return static_cast<int>(RawNative("_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID", {InvArg(inv), reinterpret_cast<std::uint64_t>(g), 0})[0]);
    } __except (1) { return 1; }
}
static void GrOnly(std::vector<GcGun>& v, bool stored) { if (stored) std::erase_if(v, [](const GcGun& g) { return g.place >= 0; }); }
void GrStart(bool stored = false) {
    static const char* const kBack = "Before remove all";
    const std::uint64_t now = GetTickCount64();
    if (gr_.stage) { WswSay("STILL REMOVING YOUR GUNS..."); return; }
    if (gc_.stage || svGun_.stage || vf_.phase || gcUp_) { Log("trainer: remove guns: not now, a gun is still being put on"); WswSay("WAIT, A GUN IS STILL BEING PUT ON"); return; }
    std::vector<GcGun> all; int inv = 0;
    if (!SvInvOk() || !GcRead(all, inv, true)) { Log("trainer: remove guns: the inventory could not be read"); WswSay("YOUR WEAPON INVENTORY COULD NOT BE READ, NOTHING REMOVED", 4000); return; }
    if (static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) { WswSay("NOT DURING A MISSION", 4000); return; }
    GrOnly(all, stored);
    if (all.empty()) { WswSay(stored ? "YOU HAVE NO STORED WEAPONS" : "YOU OWN NO WEAPONS"); return; }
    if (now > grAsk_ || grAskStored_ != stored) {
        grAsk_ = now + 15000; grAskStored_ = stored;
        char q[90]; std::snprintf(q, sizeof(q), "trainer: remove guns: asked (%s, %zu), waiting for the second press", stored ? "stored" : "all", all.size()); Log(q);
        WswSay(stored ? "THIS DELETES " + std::to_string(all.size()) + " STORED WEAPONS, THE ONES ON YOU STAY. PRESS AGAIN TO DO IT" : "THIS REMOVES ALL " + std::to_string(all.size()) + " WEAPONS YOU OWN. PRESS AGAIN TO DO IT", 15000);
        return;
    }
    grAsk_ = 0;
    SvData d; int a = 0, u = 0;
    SvGunsRead(d, a, u);
    if (!d.guns.empty() && !SvWrite(SV_GUN, kBack, d)) { WswSay("COULD NOT KEEP A COPY OF YOUR LOADOUT, NOTHING REMOVED", 4000); return; }
    if (!stored) { A::SET_CURRENT_PED_WEAPON(ctx_.ped, 0x5595784Fu, true, 0, false, false, 0); heldWeapon_ = 0; kwList_.clear(); kwCur_ = 0; }
    ghAt_ = 0; ghLeft_ = 0;
    gr_ = GrJob{}; gr_.stored = stored; gr_.stage = 1; gr_.start = static_cast<int>(all.size()); gr_.next = now + 100; gr_.until = now + 40000;
    char b[90]; std::snprintf(b, sizeof(b), "trainer: remove %s guns: %zu, starting", stored ? "stored" : "all", all.size()); Log(b);
}
void GrTick(std::uint64_t now) {
    if (!gr_.stage || now < gr_.next) return;
    gr_.next = now + 120;
    std::vector<GcGun> all; int inv = 0;
    const bool ok = GcRead(all, inv, true);
    GrOnly(all, gr_.stored);
    if (gr_.one != GcGuid{}) std::erase_if(all, [&](const GcGun& g) { return g.guid != gr_.one; });
    const bool stuck = std::all_of(all.begin(), all.end(), [&](const GcGun& g) { return gr_.tries[g.guid] >= kGrTries; });
    if (gr_.one != GcGuid{} && ((ok && all.empty()) || stuck || now > gr_.until)) {
        const bool gone = ok && all.empty();
        Log("trainer: remove: " + gr_.what + (gone ? " is gone" : " DOES NOT GO"));
        WswSay(gone ? "REMOVED " + SvUp(gr_.what) : SvUp(gr_.what) + ": COULD NOT BE REMOVED, THE GAME KEEPS IT", 2500);
        gcRare_.erase(gr_.one), gkForce_.erase(gr_.one);
        gr_ = GrJob{}, ownAt_ = 0;
        return;
    }
    if (gr_.one != GcGuid{} && !ok) return;
    if (!ok || all.empty() || stuck || now > gr_.until) {
        const int left = ok ? static_cast<int>(all.size()) : -1;
        char b[130]; std::snprintf(b, sizeof(b), "trainer: remove all guns: done, %d of %d removed, %d left", gr_.start - left, gr_.start, left); Log(b);
        int n = 0;
        for (const GcGun& g : all) if (n++ < 12) { std::snprintf(b, sizeof(b), "trainer: remove all guns: still there: %08X %s, place %d", g.hash, NameForHash(g.hash), g.place); Log(b); }
        WswSay(left == 0 ? (gr_.stored ? "ALL " + std::to_string(gr_.start) + " STORED WEAPONS DELETED" : "ALL " + std::to_string(gr_.start) + " WEAPONS REMOVED") : left < 0 ? std::string("STOPPED: YOUR INVENTORY COULD NOT BE READ") : std::to_string(gr_.start - left) + " WEAPONS REMOVED, THE GAME KEPT " + std::to_string(left), 5000);
        gr_ = GrJob{}; gcRare_.clear(); gkForce_.clear(); gkBody_.clear();
        return;
    }
    int did = 0;
    for (const GcGun& g : all) {
        int& t = gr_.tries[g.guid];
        if (t >= kGrTries) continue;
        const int many = t < 2 ? 1 : std::clamp(GrCount(inv, g.guid.data()), 1, 50);
        int rc = 0;
        unsigned char rec[128];
        const bool filed = InvRecOf(inv, g.guid.data(), rec) && RecSlot(rec) == kWeaponLockerSlot;
        if (filed && (t == 0 || t == 1 || t == 5)) rc = GrDrop(inv, g.guid.data());
        else if (filed && t >= 2) { alignas(16) unsigned char box[16] = {}; std::memcpy(box, rec + 0x14, 16); rc = OgMove(inv, g.guid.data(), box, t & 1 ? 0x2AE8F328u : 0x1D2757A5u); }
        else for (int q = 0; q < many; ++q) rc = GrDelete(g.guid.data(), kGrWhy[t % std::size(kGrWhy)]);
        if (t == 2) { unsigned char r[128]; char l[150]; std::snprintf(l, sizeof(l), "trainer: remove all guns: %08X %s does not go, filed under %08X, %d of it", g.hash, NameForHash(g.hash), InvRecOf(inv, g.guid.data(), r) ? RecSlot(r) : 0u, many); Log(l); }
        if (did == 0 || t >= 2) { char b[120]; std::snprintf(b, sizeof(b), "trainer: remove all guns: %08X place %d, way %d%s -> %d (%zu left)", g.hash, g.place, t + 1, filed ? " (your own)" : "", rc, all.size()); Log(b); }
        ++t;
        if (++did >= 12) break;
    }
}
std::vector<GcGun> gbWas_; std::map<GcGuid, SvGun> gbHad_; std::string gbWho_;
struct GbBack { SvGun g; std::string name; };
std::vector<GbBack> gbQ_; std::vector<GcGuid> gbOld_; std::vector<std::pair<GcGuid, SvGun>> gbPend_;
GcGuid gbNew_{}; std::string gbSaid_;
int gbStage_ = 0; std::uint64_t gbAt_ = 0, gbNext_ = 0, gbUntil_ = 0, gbPendAt_ = 0;
void GbArm() {
    std::vector<SvInst> body; int inv = 0;
    const std::string who = PlayerRig();
    if (!gbAt_ || who != gbWho_) {
        gbWas_.clear(); gbHad_.clear(); gbWho_ = who; gbAt_ = 0;
        if (!GcRead(gbWas_, inv) || static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) { gbWas_.clear(); gcBodyOpen_ = GcGunsOn(); return; }
    }
    SvBodyNow(body, inv);
    gcBodyOpen_.clear();
    for (const SvInst& b : body) if (b.own && SvReal(b.hash)) gcBodyOpen_.push_back(b);
    for (const SvInst& b : body) {
        if (!b.own || !SvReal(b.hash)) continue;
        SvGun g; g.hash = b.hash; g.kit = SvKitWorn(b); g.parts = b.parts; g.known = b.obj && !b.parts.empty() ? 2 : 0;
        if (g.kit) {
            std::erase_if(g.parts, [&](std::uint32_t h) { return h != g.kit && (SvIsRare(h, b.hash) || SvKitOf(b, h)); });
            if (std::find(g.parts.begin(), g.parts.end(), g.kit) == g.parts.end()) g.parts.push_back(g.kit);
        }
        GcGuid id{}; std::memcpy(id.data(), b.guid, 16);
        gbHad_[id] = std::move(g);
    }
}
void GbLook(std::uint64_t ms) { if (!gbWas_.empty()) gbAt_ = GetTickCount64() + ms; }
void GbTick(std::uint64_t now) {
    if (now < gbNext_ || (!gbAt_ && gbQ_.empty() && gbPend_.empty())) return;
    gbNext_ = now + 80;
    if (gcUp_ || gcAskedAt_ || gcTurnAt_ || gc_.stage || svGun_.stage || gr_.stage || vf_.phase || wsw_.stage || gkStage_ >= 2 || A::IS_ENTITY_DEAD(ctx_.ped)) return;
    if (PlayerRig() != gbWho_) { gbAt_ = 0; gbQ_.clear(); gbPend_.clear(); gbWas_.clear(); gbStage_ = 0; return; }
    char b[200]; int inv = 0;
    if (gbAt_ && now >= gbAt_) {
        std::vector<GcGun> all;
        if (!GcRead(all, inv)) { gbAt_ = 0; return; }
        gbAt_ = 0;
        std::map<std::uint32_t, int> less;
        for (const GcGun& g : gbWas_) ++less[g.hash];
        for (const GcGun& g : all) --less[g.hash];
        std::vector<GbBack> gone;
        for (const GcGun& g : gbWas_) {
            if (less[g.hash] <= 0 || std::any_of(all.begin(), all.end(), [&](const GcGun& o) { return o.guid == g.guid; })) continue;
            --less[g.hash];
            GbBack k; k.name = GcName(g);
            if (const auto f = gbHad_.find(g.guid); f != gbHad_.end()) k.g = f->second; else k.g.hash = g.hash;
            if (SvIsRare(g.kit, g.hash)) k.g.kit = g.kit;
            else if (const auto r = gcRare_.find(g.guid); r != gcRare_.end()) k.g.kit = r->second;
            gone.push_back(std::move(k));
        }
        if (!gone.empty()) { std::snprintf(b, sizeof(b), "trainer: gun back: the wheel threw away %zu gun(s) (%zu before, %zu now), first %08X %s", gone.size(), gbWas_.size(), all.size(), gone[0].g.hash, gone[0].name.c_str()); Log(b); }
        if (gone.size() <= 6) for (GbBack& k : gone) gbQ_.push_back(std::move(k));
        gbWas_.clear(); gbHad_.clear(); gbSaid_.clear();
        return;
    }
    if (gbQ_.empty()) {
        if (gbPend_.empty() || now < gbPendAt_ || ctx_.inVehicle) return;
        gbPendAt_ = now + 600;
        if (std::none_of(gbPend_.begin(), gbPend_.end(), [&](const auto& p) { return p.second.hash == SvInHand(); })) return;
        std::vector<SvInst> body;
        SvBodyNow(body, inv);
        for (std::size_t i = 0; i < gbPend_.size(); ++i)
            for (std::size_t k = 0; k < body.size(); ++k) {
                if (!body[k].own || !body[k].obj || body[k].parts.empty() || std::memcmp(body[k].guid, gbPend_[i].first.data(), 16)) continue;
                SvGunJob j; j.d.guns.push_back(gbPend_[i].second);
                const int n = SvGunFix(j, body, {static_cast<int>(k)});
                std::snprintf(b, sizeof(b), "trainer: gun back: %08X is in your hand, %d parts put back", body[k].hash, n); Log(b);
                gbPend_.erase(gbPend_.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
        return;
    }
    GbBack& k = gbQ_.front();
    std::vector<GcGun> all;
    if (!GcRead(all, inv)) return;
    auto done = [&](bool ok) {
        if (ok) {
            if (k.g.known == 2) gbPend_.push_back({gbNew_, k.g});
            if (gbPend_.size() > 40) gbPend_.erase(gbPend_.begin());
            gbSaid_ += (gbSaid_.empty() ? "" : ", ") + k.name;
        }
        std::snprintf(b, sizeof(b), "trainer: gun back: %08X %s %s", k.g.hash, k.name.c_str(), ok ? "is yours again, stored" : "DID NOT COME BACK"); Log(b);
        gbQ_.erase(gbQ_.begin()); gbStage_ = 0;
        if (gbQ_.empty() && !gbSaid_.empty()) { WswSay("KEPT: " + gbSaid_, 2500); GkSoon(200); }
    };
    if (gbStage_ == 0) {
        gbOld_.clear();
        for (const GcGun& g : all) gbOld_.push_back(g.guid);
        if (WswGive(k.g.hash, 3) != 1) { done(false); return; }
        gbStage_ = 1; gbUntil_ = now + 3000;
        return;
    }
    if (gbStage_ == 1) {
        for (const GcGun& g : all) if (g.hash == k.g.hash && std::find(gbOld_.begin(), gbOld_.end(), g.guid) == gbOld_.end()) {
            gbNew_ = g.guid;
            if (!SvIsRare(k.g.kit, k.g.hash)) { done(true); return; }
            unsigned long long sz = 0; vicat::GiveItem(vicat::TitleBase(&sz), k.g.kit, 1);
            gbStage_ = 2; gbUntil_ = now + 2500;
            return;
        }
        if (now > gbUntil_) done(false);
        return;
    }
    for (const GcGun& g : all) if (g.hash == k.g.hash && g.place < 0) if (const SvKid* s = GcKit(g, k.g.kit)) {
        if (g.guid != gbNew_ && now < gbUntil_ - 1500) continue;
        gbNew_ = g.guid; gcRare_[g.guid] = k.g.kit; GkWear(inv, g, *s); done(true);
        return;
    }
    if (now > gbUntil_) { Log("trainer: gun back: its unique look did not come along"); done(true); }
}
unsigned long long gcList_ = 0, gcListType_ = 0;
std::uint64_t gcListAt_ = 0;
unsigned long long gcScreen_ = 0, gcType_ = 0, gcPlain_ = 0, gcPlainType_ = 0;
std::shared_ptr<std::atomic<int>> gcScan_;
std::shared_ptr<std::atomic<unsigned long long>> gcFound_, gcFoundPlain_, gcFoundList_;
std::uint64_t gcScanAt_ = 0, gcAskedAt_ = 0, gcCloseAt_ = 0, gcHeldAt_ = 0, gcRestUntil_ = 0, gcTapUntil_ = 0;
int gcBad_[2] = {}, gcScans_ = 0;
bool gcUp_ = false, gcTried_ = false, gcArmed_ = false, gcReady_ = false, gcBoth_ = false;
unsigned GcPlainState() { unsigned long long h = 0; unsigned f = 0; return gcPlain_ && vicat::SnapRead(&h, gcPlain_, 8) && h == gcPlainType_ && vicat::SnapRead(&f, gcPlain_ + 0x20, 4) ? f : 0u; }
bool GcPlainUp() {
    const unsigned f = GcPlainState();
    if (f & 4) return true;
    if (f & 1) {
        const unsigned clr = f & ~1u;
        vicat::SnapWrite(gcPlain_ + 0x20, &clr, 4);
        static int said = 0;
        if (said < 10) { ++said; char b[90]; std::snprintf(b, sizeof(b), "trainer: gun screen: an old request of the plain wheel taken back (state %X)", f); Log(b); }
    }
    return false;
}
unsigned GcScreenState() { unsigned long long h = 0; unsigned f = 0; return gcScreen_ && vicat::SnapRead(&h, gcScreen_, 8) && h == gcType_ && vicat::SnapRead(&f, gcScreen_ + 0x20, 4) ? f : 0x80000000u; }
void GcFind() {
    if (gcScan_) {
        if (gcScan_->load() < 0) return;
        gcScreen_ = gcFound_->load(), gcPlain_ = gcFoundPlain_->load();
        if (gcFoundList_->load()) wardhook::gunListType.store(gcListType_), gcList_ = gcFoundList_->load();
        { char l[80]; std::snprintf(l, sizeof(l), "trainer: gun screen: the slot list is at %llX", gcList_); Log(l); }
        char b[120]; std::snprintf(b, sizeof(b), "trainer: gun screen: found at %llX (%d seen), plain wheel at %llX", gcScreen_, gcScan_->load(), gcPlain_); Log(b);
        gcScan_.reset();
        return;
    }
    if (GetTickCount64() < gcScanAt_) return;
    gcScanAt_ = GetTickCount64() + (++gcScans_ < 12 ? 5000 : 60000);
    const unsigned long long p08 = ShopProg08(), p17 = ShopProgOf(0x17CA1D94u), fw = ShopProgOf(0xE435BF6Cu);
    gcType_ = p17 ? vicat::VmType(p17, 0x16BB) : 0;
    gcPlainType_ = p17 ? vicat::VmType(p17, 0x31D) : 0;
    gcListType_ = p17 ? vicat::VmType(p17, 0x17B2) : 0;
    if (!p08 || !gcType_ || !gcPlainType_ || !fw) { Log("trainer: gun screen: the game's script is not there yet"); return; }
    auto flag = std::make_shared<std::atomic<int>>(-1);
    auto found = std::make_shared<std::atomic<unsigned long long>>(0ull);
    auto plain = std::make_shared<std::atomic<unsigned long long>>(0ull);
    gcScan_ = flag, gcFound_ = found, gcFoundPlain_ = plain;
    auto list = std::make_shared<std::atomic<unsigned long long>>(0ull);
    gcFoundList_ = list;
    const unsigned long long tSlots = gcListType_;
    const unsigned long long tGun = gcType_, tPlain = gcPlainType_, tHair = p08 + kShopKinds[0].cls, tList = vicat::VmType(fw, 0x57D);
    std::thread([flag, found, plain, list, tSlots, tGun, tPlain, tHair, tList] {
        const vicat::VmHits hits = vicat::VmScan({tGun, tPlain, tSlots, tHair, tList}, tHair);
        std::vector<unsigned long long> guns, plains, listed;
        for (const auto& h : hits) {
            if (h.second == tGun) {
                int kind = 99; unsigned long long sm = 0;
                if (vicat::SnapRead(&kind, h.first + 0x118, 4) && kind >= -1 && kind <= 3 && vicat::SnapRead(&sm, h.first + 0x18, 8) && vicat::Plausible(sm)) guns.push_back(h.first);
            } else if (h.second == tSlots && tSlots) {
                int slot = 99; unsigned long long l = 0, it = 0;
                if (vicat::SnapRead(&slot, h.first + 0x48, 4) && slot >= -1 && slot <= 7 && vicat::SnapRead(&l, h.first + 0x50, 8) && vicat::Plausible(l) &&
                    vicat::SnapRead(&it, h.first + 0x58, 8) && vicat::Plausible(it)) list->store(h.first);
            } else if (h.second == tPlain) {
                unsigned long long sm = 0;
                if (vicat::SnapRead(&sm, h.first + 0x18, 8) && vicat::Plausible(sm)) plains.push_back(h.first);
            } else if (h.second == tList && tList) {
                unsigned long long arr = 0; unsigned n = 0;
                if (!vicat::SnapRead(&arr, h.first + 8, 8) || !vicat::SnapRead(&n, h.first + 0x10, 4) || !n || n > 512 || !vicat::Plausible(arr)) continue;
                std::vector<unsigned long long> e(n);
                if (vicat::SnapRead(e.data(), arr + 0x28, n * 8ull)) listed.insert(listed.end(), e.begin(), e.end());
            }
        }
        unsigned long long pick = guns.size() == 1 ? guns[0] : 0;
        for (unsigned long long g : guns) if (std::find(listed.begin(), listed.end(), g) != listed.end()) pick = g;
        unsigned long long pl = plains.size() == 1 ? plains[0] : 0;
        for (unsigned long long g : plains) if (std::find(listed.begin(), listed.end(), g) != listed.end()) pl = g;
        found->store(pick), plain->store(pl);
        flag->store(static_cast<int>(guns.size()));
    }).detach();
}
bool GcHoldBackRaw(std::uint32_t input) {
    __try {
        static const unsigned char kHead[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x44, 0x89, 0xC3, 0x89, 0xD7, 0x89, 0xCD};
        unsigned long long size = 0;
        unsigned char* base = vicat::TitleBase(&size);
        if (!base || size < 0x4BED400 || std::memcmp(base + 0x4BED290, kHead, sizeof(kHead))) return false;
        reinterpret_cast<void(*)(int, std::uint32_t, int)>(base + 0x4BED290)(0, input, 0);
        wardhook::gunHoldKey.store(input), wardhook::gunHoldFn.store(reinterpret_cast<unsigned long long>(base) + 0x4BED290), wardhook::gunHoldUntil.store(GetTickCount64() + 100);
        return true;
    } __except (1) { return false; }
}
bool gcHolding_ = false;
std::uint64_t gcHandAt_ = 0;
void GcHoldBack(std::uint32_t input) { gcHolding_ = true; if (!GcHoldBackRaw(input)) A::DISABLE_CONTROL_ACTION(0, input, false); }
unsigned long long gcGateAt_ = 0;
int gcGateSaid_ = 0;
bool GcGateIs(unsigned long long part) {
    unsigned long long t = 0, id = 0; std::uint32_t name = 0;
    return part && vicat::SnapRead(&t, part, 8) && vicat::Plausible(t) && vicat::SnapRead(&id, t + 0x10, 8) && id == 0xC5B2901E2C151A0Dull &&
           vicat::SnapRead(&name, part + 8, 4) && name == 0x3CF23439u;
}
void GcGate(bool shut) {
    unsigned char v = 0;
    if (!shut) {
        if (gcGateAt_ && GcGateIs(gcGateAt_) && vicat::SnapRead(&v, gcGateAt_ + 0x10, 1) && v == 1) { v = 0; vicat::SnapWrite(gcGateAt_ + 0x10, &v, 1); }
        gcGateAt_ = 0;
        return;
    }
    if (gcGateAt_ && GcGateIs(gcGateAt_)) {
        if (vicat::SnapRead(&v, gcGateAt_ + 0x10, 1) && v == 0) { v = 1; vicat::SnapWrite(gcGateAt_ + 0x10, &v, 1); }
        return;
    }
    gcGateAt_ = 0;
    unsigned long long h = 0, set = 0, list = 0, arr = 0, part = 0; int n = 0;
    if (!gcPlain_ || !vicat::SnapRead(&h, gcPlain_, 8) || h != gcPlainType_ || !vicat::SnapRead(&set, gcPlain_ + 0x10, 8) || !vicat::Plausible(set) ||
        !vicat::SnapRead(&list, set + 8, 8) || !vicat::Plausible(list) || !vicat::SnapRead(&arr, list + 8, 8) || !vicat::Plausible(arr) ||
        !vicat::SnapRead(&n, list + 0x10, 4) || n < 1 || n > 32) return;
    for (int i = 0; i < n; ++i) {
        if (!vicat::SnapRead(&part, arr + 0x28 + i * 8ull, 8) || !vicat::Plausible(part) || !GcGateIs(part)) continue;
        if (!vicat::SnapRead(&v, part + 0x10, 1) || v != 0) return;
        v = 1;
        if (vicat::SnapWrite(part + 0x10, &v, 1)) gcGateAt_ = part;
        if (gcGateSaid_ < 5) { ++gcGateSaid_; char b[100]; std::snprintf(b, sizeof(b), "trainer: gun screen: the plain wheel is kept shut (part %llX, %s)", part, gcGateAt_ ? "ok" : "not written"); Log(b); }
        return;
    }
    if (gcGateSaid_ < 5) { ++gcGateSaid_; Log("trainer: gun screen: the plain wheel's gate was not found, only its button is held back"); }
}
bool GcPageOk() { return gcScreen_ && gcPlain_ && !(GcScreenState() & 0x80000000u); }
std::vector<SvInst> gcBodyOpen_, gcBodyShut_;
std::uint64_t gcTakeUntil_ = 0, gcTakeNext_ = 0;
int gcTakeTries_ = 0;
std::vector<SvInst> GcGunsOn() {
    std::vector<SvInst> body; int inv = 0;
    SvBodyNow(body, inv);
    body.erase(std::remove_if(body.begin(), body.end(), [&](const SvInst& b) { const int k = SvClass(b.hash); return !b.own || (k != 2 && k != 3); }), body.end());
    return body;
}
std::uint64_t gcShutAt_ = 0, gcDrawNext_ = 0;
int gcDrawTries_ = 0;
unsigned long long gcPick_[2] = {}; int gcPickSlot_ = -1; bool gcPickUsed_ = true; std::uint32_t gcPickGun_ = 0;
int GcHoverSlot() {
    static constexpr int kSlot[8] = {0, 1, 6, 7, 3, 5, 2, 4};
    unsigned long long view = 0; unsigned char m182 = 0, m184 = 0; int a = -1, c = -2;
    if (!gcScreen_ || !vicat::SnapRead(&view, gcScreen_ + 0xC0, 8) || !vicat::Plausible(view) || !vicat::SnapRead(&m182, view + 0x182, 1) || !vicat::SnapRead(&m184, view + 0x184, 1) || m182 != 1 || m184 != 1 ||
        !vicat::SnapRead(&a, view + 0xFC, 4) || !vicat::SnapRead(&c, view + 0xFC, 4) || a != c || a < 0 || a > 7) return -1;
    return kSlot[a];
}
void GcHover() {
    unsigned long long h = 0, map = 0, own = 0, me = 0, oe = 0; int slot = -1, n = 0, cnt = 0, at = -1; unsigned mh[2] = {}, oh[2] = {};
    if (!gcList_ || !vicat::SnapRead(&h, gcList_, 8) || h != gcListType_) return;
    if ((slot = GcHoverSlot()) < 0 && (!vicat::SnapRead(&slot, gcList_ + 0x48, 4) || slot < 0 || slot > 7)) return;
    gcPickSlot_ = slot, gcPick_[0] = gcPick_[1] = 0, gcPickGun_ = 0;
    if (!vicat::SnapRead(&map, gcList_ + 0x40, 8) || !vicat::Plausible(map) || !vicat::SnapRead(&own, gcList_ + 0x58, 8) || !vicat::Plausible(own)) return;
    if (!vicat::SnapRead(&me, map + 0x10, 8) || !vicat::Plausible(me) || !vicat::SnapRead(&n, map + 0x18, 4) || n < 1 || n > 32 || !vicat::SnapRead(mh, me + 0xC, 8) || mh[1] != 16) return;
    if (!vicat::SnapRead(&oe, own + 0x10, 8) || !vicat::Plausible(oe) || !vicat::SnapRead(&cnt, own + 0x18, 4) || cnt < 1 || cnt > 4096 || !vicat::SnapRead(oh, oe + 0xC, 8) || oh[1] != 0x28) return;
    for (int i = 0; i < n; ++i) { int e[4] = {}; if (vicat::SnapRead(e, me + 0x28 + i * 16ull, 16) && e[2] == slot) at = e[3]; }
    if (at < 0 || at >= cnt) return;
    vicat::SnapRead(gcPick_, oe + 0x28 + at * 0x28ull + 8, 16);
    vicat::SnapRead(&gcPickGun_, oe + 0x28 + at * 0x28ull + 0x1C, 4);
}
std::uint64_t gcClosedAt_ = 0;
bool gcSeen_ = false, gcLate_ = false, gcFromLate_ = false;
bool GcMayForce() { const Feature* sa = Find("player.safearms"); return (sa && sa->on) || !IsFists(ctx_.ped, SvInHand()); }
void GcLateRead() {
    unsigned long long h = 0, l = 0, arr = 0, own = 0, oe = 0; int slot = -1, n = 0, cnt = 0, found = -1, many = 0; unsigned oh[2] = {};
    if (!gcList_ || !vicat::SnapRead(&h, gcList_, 8) || h != gcListType_) return;
    gcLate_ = false;
    if (const int real = GcHoverSlot(); real >= 0 && real != (vicat::SnapRead(&slot, gcList_ + 0x48, 4) ? slot : -1)) return;
    if (!vicat::SnapRead(&slot, gcList_ + 0x48, 4) || slot < 0 || slot > 3 || !vicat::SnapRead(&l, gcList_ + 0x50, 8) || !vicat::Plausible(l) || !vicat::SnapRead(&arr, l + 8, 8) || !vicat::Plausible(arr) ||
        !vicat::SnapRead(&n, l + 0x10, 4) || n < 1 || n > 64 || !vicat::SnapRead(&own, gcList_ + 0x58, 8) || !vicat::Plausible(own) || !vicat::SnapRead(&oe, own + 0x10, 8) || !vicat::Plausible(oe) ||
        !vicat::SnapRead(&cnt, own + 0x18, 4) || cnt < 1 || cnt > 4096 || !vicat::SnapRead(oh, oe + 0xC, 8) || oh[1] != 0x28) return;
    for (int i = 0; i < n; ++i) {
        int v = -1; unsigned holder = 0;
        if (vicat::SnapRead(&v, arr + 0x28 + i * 4ull, 4) && v >= 0 && v < cnt && vicat::SnapRead(&holder, oe + 0x28 + v * 0x28ull + 0x20, 4) && holder == 0xC0000003u) found = v, ++many;
    }
    if (many != 1) return;
    vicat::SnapRead(gcPick_, oe + 0x28 + found * 0x28ull + 8, 16), vicat::SnapRead(&gcPickGun_, oe + 0x28 + found * 0x28ull + 0x1C, 4);
    gcPickSlot_ = slot, gcPickUsed_ = false, gcFromLate_ = true;
    Log("trainer: gun draw: first wheel, its slot was read after closing");
}
bool GcPull(const unsigned long long id[2], std::uint64_t now) {
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv) || static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) return false;
    for (const GcGun& g : all) if (!std::memcmp(g.guid.data(), id, 16)) {
        char b[110]; std::snprintf(b, sizeof(b), "trainer: gun draw: taking out %08X (place %d)", g.hash, g.place); Log(b);
        gc_ = GcJob{}; gc_.name = GcName(g); gc_.to = g; gc_.until = now + 2500; gc_.next = now + 30; gcTakeUntil_ = 0;
        if (g.place >= 0) gc_.stage = 3; else GcSwap(all, inv, g);
        return true;
    }
    if (gcPickGun_) for (const GcGun& g : all) if (g.hash == gcPickGun_) {
        char b[110]; std::snprintf(b, sizeof(b), "trainer: gun draw: taking out %08X by its name (place %d)", g.hash, g.place); Log(b);
        gc_ = GcJob{}; gc_.name = GcName(g); gc_.to = g; gc_.until = now + 2500; gc_.next = now + 30; gcTakeUntil_ = 0;
        if (g.place >= 0) gc_.stage = 3; else GcSwap(all, inv, g);
        return true;
    }
    Log("trainer: gun draw: that gun is not in what you own");
    return false;
}
bool GcDraw(std::uint64_t now) {
    const std::uint64_t at = wardhook::drawAt.load();
    if (gcLate_ && gcShutAt_ && at + 30 < gcShutAt_) { GcLateRead(); if (gcLate_ && now < gcClosedAt_ + 3500) return true; }
    if (gcShutAt_ && at + 30 < gcShutAt_ && !gcPickUsed_ && now >= gcClosedAt_ + 100 && !gc_.stage) {
        const bool none = !(gcPick_[0] || gcPick_[1]);
        std::vector<SvInst> on; int in = 0;
        if (!none) SvBodyNow(on, in);
        const SvInst* me = nullptr;
        for (const SvInst& x : on) if (!std::memcmp(x.guid, gcPick_, 16)) me = &x;
        if (!none && !me && now < gcClosedAt_ + 800) return true;
        gcPickUsed_ = true;
        char l[170]; std::snprintf(l, sizeof(l), "trainer: gun draw: the game asked for nothing; you were on slot %d (%08X): %s", gcPickSlot_, static_cast<unsigned>(gcPickGun_), none ? "empty" : !me ? "its gun is not on you" : SvPl(*me) == 0 ? "its gun is in the hand already" : "drawing its gun"); Log(l);
        if (me && SvPl(*me) != 0) wardhook::drawLo.store(gcPick_[0]), wardhook::drawHi.store(gcPick_[1]), wardhook::drawAt.store(gcShutAt_);
        else if (!none && !me && !gcFromLate_ && GcPull(gcPick_, now)) return true;
        else if (!none && !me && !gcFromLate_ && !IsFists(ctx_.ped, gcPickGun_)) {
            GcHold(reinterpret_cast<const unsigned char*>(gcPick_), false); gcTakeUntil_ = 0;
            std::snprintf(l, sizeof(l), "trainer: gun draw: asked the game for %08X by its number", static_cast<unsigned>(gcPickGun_)); Log(l);
            return true;
        }
        if (me && SvPl(*me) != 0) { ++gcDrawTries_, gcDrawNext_ = now + 400, gcTakeUntil_ = now + 1500; GcHold(reinterpret_cast<const unsigned char*>(gcPick_), BeastName(ctx_.ped) != nullptr); return true; }
    }
    if (!gcShutAt_ || at + 30 < gcShutAt_) return false;
    unsigned long long g[2] = {wardhook::drawLo.load(), wardhook::drawHi.load()};
    char b[150];
    if (gcSeen_ && !gcPickUsed_ && (gcPick_[0] || gcPick_[1]) && (g[0] != gcPick_[0] || g[1] != gcPick_[1])) {
        gcPickUsed_ = true;
        std::vector<GcGun> all; int in = 0;
        if (GcRead(all, in) && std::any_of(all.begin(), all.end(), [&](const GcGun& x) { return !std::memcmp(x.guid.data(), gcPick_, 16); })) {
            std::snprintf(b, sizeof(b), "trainer: gun draw: the game named another gun, you let go on slot %d (%08X)", gcPickSlot_, static_cast<unsigned>(gcPickGun_)); Log(b);
            g[0] = gcPick_[0], g[1] = gcPick_[1];
            wardhook::drawLo.store(g[0]), wardhook::drawHi.store(g[1]), wardhook::drawAt.store(gcShutAt_);
            gcDrawNext_ = 0;
        }
    }
    if (!g[0] && !g[1]) return false;
    if (now < at + 350 || now < gcDrawNext_) return true;
    std::vector<SvInst> body; int inv = 0;
    SvBodyNow(body, inv);
    const SvInst* to = nullptr;
    for (const SvInst& x : body) if (!std::memcmp(x.guid, g, 16)) to = &x;
    const std::uint32_t hand = SvInHand();
    if (to && (SvPl(*to) == 0 || (SvPl(*to) < 0 && hand == to->hash))) {
        std::snprintf(b, sizeof(b), "trainer: gun draw: %08X is in the hand (asked again %d times)", to->hash, gcDrawTries_); Log(b);
        heldWeapon_ = to->hash, gcTakeUntil_ = 0;
        return true;
    }
    if (!to && gcDrawTries_ >= 2 && !gc_.stage && GcPull(g, now)) { gcDrawTries_ = 6, gcShutAt_ = 0; return true; }
    if (gcDrawTries_ >= 6) {
        std::snprintf(b, sizeof(b), "trainer: gun draw: %08X did not come out (%s, hand %08X)", to ? to->hash : 0u, to ? "it is on you" : "it is not on you", hand); Log(b);
        gcTakeUntil_ = 0;
        return true;
    }
    ++gcDrawTries_, gcDrawNext_ = now + 400, gcTakeUntil_ = now + 1000;
    GcHold(reinterpret_cast<const unsigned char*>(g), (gcDrawTries_ > 2 && GcMayForce()) || BeastName(ctx_.ped));
    return true;
}
void GcTake(std::uint64_t now) {
    if (!gcTakeUntil_ || now < gcTakeNext_) return;
    gcTakeNext_ = now + 120;
    if (ctx_.inVehicle || gcUp_ || gcAskedAt_ || A::IS_ENTITY_DEAD(ctx_.ped)) { gcTakeUntil_ = 0; return; }
    if (GcDraw(now)) return;
    const std::vector<SvInst> body = GcGunsOn();
    auto in = [](const std::vector<SvInst>& v, const SvInst& g) { return std::any_of(v.begin(), v.end(), [&](const SvInst& b) { return !std::memcmp(b.guid, g.guid, 16); }); };
    const SvInst* late = nullptr; const SvInst* fresh = nullptr; int nFresh = 0;
    for (const SvInst& g : body) {
        if (!in(gcBodyShut_, g)) late = &g;
        if (!in(gcBodyOpen_, g)) fresh = &g, ++nFresh;
    }
    const std::uint32_t hand = SvInHand();
    const bool empty = IsFists(ctx_.ped, hand) || std::none_of(body.begin(), body.end(), [&](const SvInst& b) { return b.hash == hand; });
    const SvInst* to = late ? late : (nFresh == 1 && empty && body.size() >= gcBodyOpen_.size()) ? fresh : nullptr;
    char b[150];
    if (to && SvPl(*to) == 0) {
        std::snprintf(b, sizeof(b), "trainer: gun screen: %08X is in the hand (asked %d times)", to->hash, gcTakeTries_); Log(b);
        heldWeapon_ = to->hash, gcTakeUntil_ = 0;
        return;
    }
    if (now >= gcTakeUntil_) {
        std::snprintf(b, sizeof(b), "trainer: gun screen: %s (asked %d times, %zu guns on you, hand %08X)", to ? "the picked gun did not go into the hand" : "no new gun came", gcTakeTries_, body.size(), hand);
        Log(b); gcTakeUntil_ = 0;
        return;
    }
    if (to) heldWeapon_ = to->hash, GcHold(to->guid, (++gcTakeTries_ > 3 && GcMayForce()) || BeastName(ctx_.ped));
}
void GcWorn(bool on) {
    const Feature* keep = Find("mask.keep");
    if (!on || !keep || !keep->on || !gcScreen_) { wardhook::gunWorn.store(0); return; }
    const unsigned long long p08 = ShopProg08(), p17 = ShopProgOf(0x17CA1D94u);
    if (!p08 || !p17) return;
    wardhook::gunWornT[0].store(vicat::VmType(p08, 0x75F0)), wardhook::gunWornT[1].store(vicat::VmType(p17, 0x1401)), wardhook::gunWornT[2].store(vicat::VmType(p17, 0x6DE));
    wardhook::gunWorn.store(gcScreen_);
}
struct GcCost {
    const char* what; LARGE_INTEGER a;
    explicit GcCost(const char* w) : what(w) { QueryPerformanceCounter(&a); }
    ~GcCost() {
        LARGE_INTEGER b, f; QueryPerformanceCounter(&b), QueryPerformanceFrequency(&f);
        const double ms = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
        static int said = 0;
        if (ms > 3.0 && said < 80) { ++said; char l[110]; std::snprintf(l, sizeof(l), "trainer: gun screen: slow: %s took %.1f ms", what, ms); Log(l); }
    }
};
void GcEmptySlot(bool on) {
    static bool was = false;
    static int said = 0;
    if (!on && !was) return;
    const int rc = vicat::GunEmptySlot(on);
    was = on;
    if (rc != 0 && said < 8) { ++said; Log(std::string("trainer: gun screen: empty slot for the last long gun: ") + (rc == 1 ? on ? "on" : "off" : rc == -1 ? "the game's script is not there" : "not changed, the script's code differs")); }
}
std::uint64_t gcPressAt_ = 0;
void GcAsk(bool close, std::uint64_t now) {
    if (!close) GcEmptySlot(true);
    if (!close) gcTakeUntil_ = 0;
    else { GcCost cost("reading your guns (closing)"); gcBodyShut_ = GcGunsOn(); }
    if (!close) gcShutAt_ = 0; else if (!gcShutAt_) gcShutAt_ = now, gcDrawTries_ = 0, gcDrawNext_ = 0;
    wardhook::gunTabs.store(false), wardhook::gunClose.store(close), wardhook::gunDone.store(0), wardhook::gunType.store(gcType_), wardhook::gunProg.store(ShopProg08());
    wardhook::gunObj.store(gcScreen_);
    GcWorn(!close);
    (close ? gcCloseAt_ : gcAskedAt_) = close ? now + 300 : now;
}
std::uint64_t gcDownAt_ = 0;
std::uint64_t gcTurnAt_ = 0, gcTurnNext_ = 0, gcGoneAt_ = 0;
int gcTurns_ = 0, gcShuts_ = 0, gcAgain_ = 0;
int gcMiss_ = 0, gcTapLeft_ = 0;
unsigned gcHolds0_ = 0;
std::uint64_t gcHoldsAt_ = 0;
int gpGuns_ = 0, gpAtPress_ = 0, gpSeen_ = 0;
std::uint64_t gpNext_ = 0;
static constexpr std::uint64_t kGcHold = 110;
bool gpPress_ = false, gpWait_ = false;
static int GpNearGuns(const float* me, float reach, unsigned long long* out, int max, int* seen) {
    static const unsigned char kIsGun[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x08, 0x00};
    int n = 0; *seen = 0;
    __try {
        if (!mny::Base() || std::memcmp(mny::Base() + 0x4F40610, kIsGun, sizeof(kIsGun))) return 0;
        const auto isGun = mny::Fn<unsigned char(*)(unsigned)>(0x4F40610);
        const unsigned long long pool = *reinterpret_cast<unsigned long long*>(mny::Base() + mny_rva::object_pool);
        if (!mny::Ok(pool)) return 0;
        const unsigned long long base = *reinterpret_cast<unsigned long long*>(pool), info = *reinterpret_cast<unsigned long long*>(pool + 0x28);
        const unsigned stride = *reinterpret_cast<unsigned*>(pool + 8), cap = *reinterpret_cast<unsigned*>(pool + 0xC), need = *reinterpret_cast<unsigned*>(pool + 0x30);
        if (!mny::Ok(base) || !mny::Ok(info) || !stride || cap > 0x1FFFF) return 0;
        for (unsigned i = 0; i < cap && n < max; ++i) {
            if (need & ~reinterpret_cast<const unsigned*>(info)[i]) continue;
            ++*seen;
            const unsigned long long obj = base + static_cast<unsigned long long>(stride) * i;
            float p[3] = {};
            if (!mny::EntPos(obj, p)) continue;
            const float x = p[0] - me[0], y = p[1] - me[1], z = p[2] - me[2];
            if (!(x * x + y * y + z * z <= reach * reach)) continue;
            if (isGun(*reinterpret_cast<const unsigned*>(obj + 0x9C))) out[n++] = obj;
        }
    } __except (1) { return 0; }
    return n;
}
void GpTick(std::uint64_t now, bool down) {
    static bool was = false;
    static const bool have = exists_("IS_ENTITY_ATTACHED") && exists_("GET_ENTITY_COORDS");
    gpWait_ = false;
    if (!have || ctx_.inVehicle || !GcSwapOn()) { gpGuns_ = 0, gpPress_ = false, was = down; return; }
    if (now >= gpNext_) {
        gpNext_ = now + 100, gpGuns_ = 0;
        const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
        const float at[3] = {me.x, me.y, me.z};
        unsigned long long guns[16];
        const int n = GpNearGuns(at, 4.0f, guns, 16, &gpSeen_);
        for (int i = 0; i < n; ++i) { Ref r{}; if (mny::Handle(guns[i], &r) && !A::IS_ENTITY_ATTACHED(r)) ++gpGuns_; }
    }
    if (down && !was) {
        gpAtPress_ = gpGuns_, gpPress_ = gpAtPress_ > 0;
        static int said = 0;
        if (said < 60) { ++said; char b[120]; std::snprintf(b, sizeof(b), "trainer: gun pickup: wheel button pressed, %d loose guns in reach (%d objects)", gpAtPress_, gpSeen_); Log(b); }
    }
    was = down;
    if (gcUp_ || gcAskedAt_ || gcTurnAt_) return;
    if (!down) { gpPress_ = false; gpWait_ = gpGuns_ > 0; return; }
    if (!gpPress_) return;
    if (gpGuns_ < gpAtPress_) gcTried_ = true;
    gpWait_ = gcTried_ || now < gcPressAt_ + kGcHold;
}
bool ncOn_ = false;
bool gcOwnMenu_ = false;
std::uint32_t gcOpens_ = 0;
std::uint64_t gcOpensAt_ = 0, gcWheelAt_ = 0;
int gcOpensRun_ = 0;
const char* GcMenuUp(std::uint64_t now) {
    const std::uint32_t o = wardhook::opens.load();
    if (gcUp_ || gcAskedAt_ || gcTurnAt_) { gcWheelAt_ = now, gcOpens_ = o, gcOpensRun_ = 0; return nullptr; }
    if (now < gcWheelAt_ + 300) gcOpens_ = o, gcOpensRun_ = 0;
    else if (o != gcOpens_) gcOpens_ = o, gcOpensAt_ = now, ++gcOpensRun_;
    else if (now > gcOpensAt_ + 300) gcOpensRun_ = 0;
    if (gcOwnMenu_) return "VYNE menu";
    if (wardhook::gunShop.load()) return "gun shop";
    if (ncOn_ && (mny::ReadPad().buttons & 0x100)) return "fly mode";
    if (gcOpensRun_ >= 2) return "shop screen";
    if (Valid(ShownCopy())) return "wardrobe or barber";
    static const bool hPause = exists_("_0x720E1FEEB8C2F549"), hPhone = exists_("IS_PED_RUNNING_MOBILE_PHONE_TASK");
    if (hPause && (RawNative("_0x720E1FEEB8C2F549", {})[0] & 3)) return "pause menu";
    if (hPhone && A::IS_PED_RUNNING_MOBILE_PHONE_TASK(ctx_.ped, false)) return "phone";
    return nullptr;
}
void GcScreenTick(std::uint64_t now, bool wheel, bool can) {
    if (!GcSwapOn()) GcEmptySlot(false);
    static const std::uint32_t kWheel = HashName32("INPUT_OPEN_WHEEL_MENU");
    if (gcScan_ || (GcSwapOn() && (!gcScreen_ || !gcPlain_ || (GcScreenState() & 0x80000000u)))) GcFind();
    const unsigned st = GcScreenState();
    if (wheel) gcDownAt_ = now;
    if (gcUp_) {
        GcGate(true);
        GcHoldBack(kWheel);
        unsigned long long lh = 0;
        if (gcList_ && vicat::SnapRead(&lh, gcList_, 8) && lh == gcListType_) wardhook::gunList.store(gcList_);
        else if (!gcScan_ && now >= gcListAt_) gcListAt_ = now + 20000, gcList_ = 0, gcScanAt_ = 0, GcFind();
        if ((st & 0x80000000u) || !(st & 7)) { gcUp_ = false; const bool both = gcBoth_; gcBoth_ = false; GcWorn(false); wardhook::gunObj.store(0); wardhook::gunList.store(0); Log("trainer: gun screen: closed"); if (gcPressAt_ && gcDownAt_ < gcPressAt_ + 180) gcTapUntil_ = now + 60;
            GbLook(500); gcHandAt_ = now + 3000; GkSoon(300); GhSoon(150); gcClosedAt_ = now, gcLate_ = !gcSeen_, gcTakeUntil_ = now + (gcLate_ ? 4000 : 2500), gcTakeNext_ = now + 60, gcTakeTries_ = 0; if (both && wheel) gcRestUntil_ = now + 1000; return; }
        const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
        const float at[3] = {me.x, me.y, me.z};
        vicat::SnapWrite(gcScreen_ + 0x108, at, sizeof(at));
        if (!gcBoth_ && GcPlainUp()) {
            gcBoth_ = true, gcCloseAt_ = 0, ++gcBad_[ctx_.inVehicle ? 1 : 0];
            Log("trainer: gun screen: the plain wheel came up on top, closing the swap wheel");
        }
        if (wheel && (st & 4) && !(st & 2)) { GcHover(), gcPickUsed_ = false, gcFromLate_ = false; if (gcPickSlot_ >= 0) gcSeen_ = true; }
        const bool letGo = !wheel && now >= gcDownAt_ + 100;
        const bool dead = A::IS_ENTITY_DEAD(ctx_.ped);
        if ((letGo || gcBoth_ || dead) && now >= gcCloseAt_ && !(st & 2)) {
            char b[110]; std::snprintf(b, sizeof(b), "trainer: gun screen: closing it because %s", gcBoth_ ? "both wheels were up" : dead ? "the player died" : "the button was let go"); Log(b);
            GcAsk(true, now);
        }
        return;
    }
    if (gcAskedAt_) {
        GcGate(true);
        GcHoldBack(kWheel);
        const int d = wardhook::gunDone.load();
        if (!(st & 0x80000000u) && (st & 4)) { gcAskedAt_ = 0, gcUp_ = true, gcCloseAt_ = 0, gcSeen_ = false, gcPickSlot_ = -1, gcPick_[0] = gcPick_[1] = 0, gcPickGun_ = 0, gcPickUsed_ = true; gcMiss_ = 0; wardhook::gunTabs.store(true), wardhook::gunObj.store(gcScreen_); { char b[90]; std::snprintf(b, sizeof(b), "trainer: gun screen: open, %llu ms after the press", gcPressAt_ ? now - gcPressAt_ : 0ull); Log(b); } { GcCost cost("remembering your guns (opening)"); GbArm(); } return; }
        const bool plain = GcPlainUp();
        if (!plain && d >= 0 && now < gcAskedAt_ + (d == 0 ? 600u : 900u) && !(d == 1 && now > gcAskedAt_ + 400 && !(st & 5))) return;
        wardhook::gunObj.store(0), gcAskedAt_ = 0;
        if (!(st & 0x80000000u) && (st & 1) && !(st & 4)) { const unsigned clr = st & ~1u; vicat::SnapWrite(gcScreen_ + 0x20, &clr, 4); }
        if (!plain && d == 1 && wheel && can && !gcAgain_) {
            ++gcAgain_;
            Log("trainer: gun screen: did not open the first time, asking once more");
            GcAsk(false, now);
            return;
        }
        if (plain) ++gcBad_[ctx_.inVehicle ? 1 : 0];
        if (!plain) ++gcMiss_;
        gcRestUntil_ = now + (plain ? 1000 : gcMiss_ >= 3 ? 60000 : 1500);
        char b[260]; std::snprintf(b, sizeof(b), "trainer: gun screen: did not open (answer %d, state %X, plain wheel up %d), missed %d in a row; looked at %u script calls: %u with no script, %u with more than one, last script %08X", d, st, plain, gcMiss_, wardhook::gunLooks.exchange(0), wardhook::gunNone.exchange(0), wardhook::gunMany.exchange(0), wardhook::gunLast.load()); Log(b);
        if (gcMiss_ == 3) flash_ = "SWAP WHEEL DOES NOT ANSWER: THE GAME'S OWN WHEEL FOR A MINUTE", flashUntil_ = now + 5000;
        return;
    }
    if (!wheel) {
        if (gcHeldAt_ && !gcTried_ && can) gcTapUntil_ = now + 60, gcTapLeft_ = 3;
        gcTried_ = false, gcHeldAt_ = 0, gcTurns_ = 0, gcAgain_ = 0;
    }
    if (const char* up = GcMenuUp(now)) {
        static bool was = false;
        static int said = 0;
        if (wheel && !was && said < 40) { ++said; char b[110]; std::snprintf(b, sizeof(b), "trainer: gun screen: not opened, a menu is up (%s)", up); Log(b); }
        was = wheel;
        if (wheel) gcTried_ = true;
        gcReady_ = false, gcTapUntil_ = 0;
        if (GcSwapOn() && GcPageOk() && !gcArmed_) { GcGate(true); GcHoldBack(kWheel); } else wardhook::gunHoldUntil.store(0), GcGate(false);
        return;
    }
    if (wheel && GcSwapOn() && GcPlainUp()) {
        static std::uint64_t said = 0;
        if (now > said + 2000) Log("trainer: gun screen: the game's own wheel was first, it keeps this hold");
        said = now;
        gcTried_ = true, gcReady_ = false, gcTapUntil_ = 0, gcRestUntil_ = now + 500;
        wardhook::gunHoldUntil.store(0); GcGate(false);
        return;
    }
    if (gpWait_ && can && GcPageOk()) {
        gcReady_ = false, gcTapUntil_ = 0; wardhook::gunHoldUntil.store(0); GcGate(true); return;
    }
    if (!can || !GcPageOk() || now < gcRestUntil_) { gcReady_ = false; wardhook::gunHoldUntil.store(0); GcGate(false); return; }
    if (wheel || now > gcTapUntil_ + 200) gcTapLeft_ = 0;
    if (!wheel && gcTapUntil_ && (now < gcTapUntil_ || gcTapLeft_ > 0)) { if (gcTapLeft_ > 0) --gcTapLeft_; gcReady_ = false; wardhook::gunHoldUntil.store(0); GcGate(true); A::SET_CONTROL_VALUE_NEXT_FRAME(0, kWheel, 1.0f); return; }
    GcGate(true);
    if (!GcPlainUp()) GcHoldBack(kWheel);
    if (!wheel) gcReady_ = !GcPlainUp();
    if (!wheel && now >= gcHoldsAt_ + 1000) gcHolds0_ = wardhook::gunHolds.load(), gcHoldsAt_ = now;
    if (!wheel || gcTried_) return;
    if (!gcHeldAt_) gcHeldAt_ = now;
    if (now < gcPressAt_ + kGcHold) return;
    gcTried_ = true;
    { char b[140]; std::snprintf(b, sizeof(b), "trainer: gun screen: opening (held back %u times in %llu ms, buttons %04X, Tab %d)", wardhook::gunHolds.load() - gcHolds0_, now - gcHoldsAt_, mny::ReadPad().buttons, mny::Key(VK_TAB) ? 1 : 0); Log(b); }
    GcAsk(false, now);
}
std::unordered_map<std::uint32_t, int> faKind_;
std::uint64_t faFirst_ = 0, faLast_ = 0, faHeld_ = 0;
int faShots_ = 0;
bool faUp_ = false, faWorks_ = false, faPosted_ = false;
int faLen_ = 2, faSteps_ = 0;
std::uint64_t faPressAt_ = 0;
void FaTick() {
    const std::uint64_t now = GetTickCount64();
    const Feature* f = Find("weapon.fullauto");
    const bool mouse = mny::Key(VK_LBUTTON);
    const bool held = f && f->on && !flameGun_ && Valid(ctx_.ped) && !gcUp_ && (mouse || mny::FireHeld(mny::ReadPad())) && !GcMenuUp(now) && HoldingGun();
    std::uint32_t gun = 0;
    if (held) A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&gun), 0, true);
    if (!held || !gun) {
        static int said = 0;
        if (faHeld_ && faShots_ && now - faHeld_ > 700 && said < 40) {
            ++said;
            Log("trainer: full auto: held " + std::to_string(now - faHeld_) + " ms, shots seen on " + std::to_string(faShots_) + " frames");
        }
        if (faHeld_) wardhook::fireUp.store(0);
        faHeld_ = faFirst_ = faLast_ = faPressAt_ = 0, faShots_ = 0, faUp_ = faPosted_ = false;
        return;
    }
    if (!faHeld_) faHeld_ = now;
    const bool shot = A::IS_PED_SHOOTING(ctx_.ped);
    if (shot) ++faShots_, faLast_ = now;
    int& kind = faKind_[gun];
    if (!kind) {
        if (exists_("IS_PED_RELOADING") && A::IS_PED_RELOADING(ctx_.ped)) { faFirst_ = 0; return; }
        if (shot && !faFirst_) faFirst_ = now;
        if (!faFirst_) return;
        if (shot && now - faFirst_ > 220) kind = 1;
        else if (now - faLast_ > 170) kind = 2;
        if (!kind) return;
        char b[110]; std::snprintf(b, sizeof(b), "trainer: full auto: gun %08X %s", gun, kind == 1 ? "fires on its own, left alone" : "is one shot a press, pressed for you"); Log(b);
    }
    if (kind != 2) return;
    if (!faPressAt_) faPressAt_ = now, faSteps_ = 0;
    if (shot && faLast_ > faPressAt_ + 60) {
        if (!faWorks_) { char b[110]; std::snprintf(b, sizeof(b), "trainer: full auto: it keeps firing now (%d frames up, %d down)", faLen_, faLen_); Log(b); }
        faWorks_ = true;
    } else if (!faWorks_ && now > faPressAt_ + 700 && faLen_ < 4) { ++faLen_, faPressAt_ = now; char b[90]; std::snprintf(b, sizeof(b), "trainer: full auto: no shot came, trying %d frames each", faLen_); Log(b); }
    if (++faSteps_ >= faLen_) faSteps_ = 0, faUp_ = !faUp_;
    if (mouse && wardhook::fireHook.load()) {
        if (!faPosted_) faPosted_ = true, PostMessageW(GetForegroundWindow(), WM_LBUTTONUP, 0, 0);
        wardhook::fireUp.store(faUp_ ? now + 250 : 0);
        return;
    }
    static const std::uint32_t kFire[] = {HashName32("INPUT_ATTACK"), HashName32("INPUT_VEH_ATTACK"), HashName32("INPUT_VEH_PASSENGER_ATTACK"), HashName32("INPUT_VEH_CAR_ATTACK")};
    for (int k = 0; k < (ctx_.inVehicle ? 4 : 1); ++k) A::SET_CONTROL_VALUE_NEXT_FRAME(0, kFire[k], faUp_ ? 0.0f : 1.0f);
}
std::uint64_t ftHeld_ = 0, ftThrow_ = 0, ftNext_ = 0, ftLast_ = 0;
int ftOut_ = 0, ftAmmo_ = -1, ftN_ = 0, ftMs_ = 0, ftAsked_ = 0, ftWait_ = 0, ftSeen_ = 0;
bool ftPosted_ = false, ftShot_ = false, ftBlock_ = false, ftQuick_ = false;
std::uint64_t ftBadAt_ = 0;
std::vector<std::uint32_t> ftBad_;
int ftMade0_ = 0, ftCame0_ = 0, ftLost0_ = 0; std::uint32_t ftGun_ = 0;
static bool FtUp(std::uint64_t held) { return held >= 250 && (held - 250) % 200 < 100; }   // a short press stays one normal throw
static int FtGap(float slider) { return std::clamp(static_cast<int>(300.0f / mny::FastTimes(slider)), 50, 300); }
void FtInstant(std::uint64_t now, std::uint32_t gun, std::uint32_t type, int have, bool freeAmmo) {
    if (gun != ftGun_) ftGun_ = gun, ftWait_ = 0, ftMade0_ = ftSeen_ = throwhook::made.load(), ftCame0_ = throwhook::came.load(), ftLost0_ = throwhook::lost.load();
    const int made = throwhook::made.load();
    if (made != ftSeen_) {
        if (!freeAmmo) have = std::max(0, have - (made - ftSeen_)), A::SET_PED_AMMO_BY_TYPE(ctx_.ped, type, have, 0);
        ftWait_ = std::max(0, ftWait_ - (made - ftSeen_)), ftSeen_ = made;
    }
    if (ftWait_ >= 6) {
        if (now < ftLast_ + 1500) return;
        if (made == ftMade0_) {
            ftBad_.push_back(gun), ftBadAt_ = now;
            char b[230]; std::snprintf(b, sizeof(b), "trainer: instant throwing: %08X: none of 6 arrived (the game answered %d, dropped %d, refused %d, not live %d), this one goes back to throwing by hand", gun, throwhook::came.load() - ftCame0_, throwhook::lost.load() - ftLost0_, throwhook::refused.load(), throwhook::dud.load()); Log(b);
            ftWait_ = 0;
            return;
        }
        ftWait_ = 0, ftMade0_ = made;
    }
    if (now < ftNext_ || have - ftWait_ < 1) return;
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir(), me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    const float ahead = std::max(0.0f, (me.x - cam.x) * d.x + (me.y - cam.y) * d.y + (me.z - cam.z) * d.z) + 1.0f;   // clear of you
    const Vec3 from = V(cam.x + d.x * ahead, cam.y + d.y * ahead, cam.z + d.z * ahead), to = V(cam.x + d.x * 120.0f, cam.y + d.y * 120.0f, cam.z + d.z * 120.0f + 6.0f);
    static std::unordered_map<std::uint32_t, ModelKey> looks;
    if (const Ref in = A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ctx_.ped, 0); Valid(in) && A::DOES_ENTITY_EXIST(in)) if (const ModelKey m = ModelOf(in)) looks[gun] = m;
    const auto look = looks.find(gun);
    if (look == looks.end()) return;
    static std::uint32_t saidGun = 0;
    if (saidGun != gun) { saidGun = gun; char b[120]; std::snprintf(b, sizeof(b), "trainer: instant throwing: %08X looks like 0x%llX", gun, static_cast<unsigned long long>(look->second)); static int said = 0; if (said++ < 12) Log(b); }
    throwhook::model.store(look->second), throwhook::at[0] = from.x, throwhook::at[1] = from.y, throwhook::at[2] = from.z;
    throwhook::ped.store(reinterpret_cast<unsigned long long>(shvi::entity_ptr(ctx_.ped)));
    throwhook::gun.store(gun);
    throwhook::now.store(GetCurrentThreadId());
    A::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, 35, true, gun, ctx_.ped, false, -1.0f, true);
    throwhook::now.store(0);
    ++ftAsked_, ++ftWait_, ftLast_ = now, ftNext_ = now + FtGap(Find("weapon.rapidspeed")->f);
}
void FtTick() {
    const std::uint64_t now = GetTickCount64();
    if (!ftBad_.empty() && now > ftBadAt_ + 20000) ftBad_.clear();
    const bool fast = FeatOnId("weapon.rapid"), full = FeatOnId("weapon.fullauto");
    const bool mouse = mny::Key(VK_LBUTTON), button = mouse || mny::FireHeld(mny::ReadPad());
    std::uint32_t gun = 0;
    bool can = (fast || full) && Valid(ctx_.ped) && !ctx_.inVehicle && !gcUp_ && !food_.on && !GcMenuUp(now) && !A::IS_ENTITY_DEAD(ctx_.ped) && exists_("GET_WEAPONTYPE_GROUP");
    if (can) {
        A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&gun), 0, true);
        can = gun && A::GET_WEAPONTYPE_GROUP(gun) == 0x5C4C5883u;
    }
    const std::uint32_t type = can ? A::GET_PED_AMMO_TYPE_FROM_WEAPON(ctx_.ped, gun) : 0;
    const int have = type ? A::GET_PED_AMMO_BY_TYPE(ctx_.ped, type) : 0;
    const bool freeAmmo = FeatOnId("weapon.infclip") || FeatOnId("weapon.autorefill");
    const bool quick = can && fast && std::find(ftBad_.begin(), ftBad_.end(), gun) == ftBad_.end() && have > 1 && throwhook::ready.load() && exists_("SHOOT_SINGLE_BULLET_BETWEEN_COORDS") && exists_("GET_CURRENT_PED_WEAPON_ENTITY_INDEX") && !A::IS_PED_RAGDOLL(ctx_.ped);
    ModelKey twin = 0;
    if (quick) if (const Ref in = A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ctx_.ped, 0); Valid(in) && A::DOES_ENTITY_EXIST(in)) twin = ModelOf(in);
    if (Valid(ctx_.ped)) FtTwinTick(now, twin);
    static const std::uint32_t kFire = HashName32("INPUT_ATTACK");
    if (quick) {   // the game does not see the button, so the arm never starts
        A::DISABLE_CONTROL_ACTION(0, kFire, true);
        if (wardhook::fireHook.load()) wardhook::fireUp.store(now + 150);
        ftBlock_ = true;
    } else if (ftBlock_) ftBlock_ = false, wardhook::fireUp.store(0);
    if (!can || !button) {
        if (ftHeld_) {
            if (!ftBlock_) wardhook::fireUp.store(0);
            char b[150];
            if (ftAsked_) std::snprintf(b, sizeof(b), "trainer: instant throwing: %d asked in %d ms, %d arrived since the start", ftAsked_, static_cast<int>(now - ftHeld_), throwhook::made.load()), Log(b);
            else if (now - ftHeld_ > 700) std::snprintf(b, sizeof(b), "trainer: throwing by hand: %d throws in %d ms; between throws %d ms (%d)", ftOut_, static_cast<int>(now - ftHeld_), ftN_ ? ftMs_ / ftN_ : 0, ftN_), Log(b);
        }
        ftHeld_ = ftThrow_ = 0, ftOut_ = ftAsked_ = 0, ftAmmo_ = -1, ftPosted_ = ftShot_ = false;
        return;
    }
    if (quick) {
        if (!ftHeld_ || !ftQuick_) { ftHeld_ = ftHeld_ ? ftHeld_ : now, ftQuick_ = true; if (mouse && wardhook::fireHook.load()) PostMessageW(GetForegroundWindow(), WM_LBUTTONUP, 0, 0); }
        FtInstant(now, gun, type, have, freeAmmo);
        return;
    }
    if (ftQuick_ || !ftHeld_) ftQuick_ = false, ftHeld_ = now;
    const bool shot = A::IS_PED_SHOOTING(ctx_.ped);
    if (((ftAmmo_ >= 0 && have < ftAmmo_) || (shot && !ftShot_)) && now > ftThrow_ + 200) {
        if (ftThrow_ && now - ftThrow_ < 3000) ++ftN_, ftMs_ += static_cast<int>(now - ftThrow_);
        ++ftOut_, ftThrow_ = now;
    }
    ftAmmo_ = have, ftShot_ = shot;
    if (now - ftHeld_ < 250) return;
    const bool up = FtUp(now - ftHeld_);
    if (mouse && wardhook::fireHook.load()) {
        if (!ftPosted_) ftPosted_ = true, PostMessageW(GetForegroundWindow(), WM_LBUTTONUP, 0, 0);
        wardhook::fireUp.store(up ? now + 150 : 0);
        return;
    }
    A::SET_CONTROL_VALUE_NEXT_FRAME(0, kFire, up ? 0.0f : 1.0f);
}
std::unordered_map<ModelKey, std::pair<Vec3, Vec3>> fbSize_;
Vec3 BarrelEnd(const Vec3& d) {
    const Vec3 h = A::GET_PED_BONE_COORDS(ctx_.ped, 22798, V(0, 0, 0)), me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    const Vec3 hand = Dist2(h, me) < 9.0f ? h : V(me.x, me.y, me.z + 0.4f), plain = Add(hand, Mul(d, 0.35f));
    static const bool can = exists_("GET_CURRENT_PED_WEAPON_ENTITY_INDEX") && exists_("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS") && exists_("GET_MODEL_DIMENSIONS");
    const Ref gun = can ? A::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ctx_.ped, 0) : Ref{};
    if (!Valid(gun) || !A::DOES_ENTITY_EXIST(gun)) return plain;
    const ModelKey model = ModelOf(gun);
    if (!model) return plain;
    auto it = fbSize_.find(model);
    const bool fresh = it == fbSize_.end();
    if (fresh) { Vec3 lo{}, hi{}; ModelDims(model, &lo, &hi); it = fbSize_.emplace(model, std::make_pair(lo, hi)).first; }
    const float lo[3] = {it->second.first.x, it->second.first.y, it->second.first.z}, hi[3] = {it->second.second.x, it->second.second.y, it->second.second.z};
    const Vec3 o = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(gun, V(0, 0, 0));
    float best = 0.0f, bestUp = 0.0f; int axis = -1, up = -1; bool front = true, upper = true;
    for (int k = 0; k < 3; ++k) {
        const Vec3 p = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(gun, V(k == 0, k == 1, k == 2)), a = V(p.x - o.x, p.y - o.y, p.z - o.z);
        const float along = a.x * d.x + a.y * d.y + a.z * d.z;
        if (std::fabs(along) > best) best = std::fabs(along), axis = k, front = along > 0.0f;
    }
    for (int k = 0; k < 3; ++k) if (k != axis) {
        const Vec3 p = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(gun, V(k == 0, k == 1, k == 2));
        if (std::fabs(p.z - o.z) > bestUp) bestUp = std::fabs(p.z - o.z), up = k, upper = p.z > o.z;
    }
    Vec3 end = plain;
    bool good = axis >= 0 && best > 0.8f;
    if (good) {
        float at[3];
        for (int k = 0; k < 3; ++k) {
            good &= std::isfinite(lo[k]) && std::isfinite(hi[k]) && hi[k] >= lo[k] && hi[k] - lo[k] < 2.5f;
            at[k] = k == axis ? (front ? hi[k] : lo[k]) : k == up ? lo[k] + (hi[k] - lo[k]) * (upper ? 0.7f : 0.3f) : (lo[k] + hi[k]) * 0.5f;
        }
        end = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(gun, V(at[0], at[1], at[2]));
        const float far2 = Dist2(end, hand);
        good &= std::isfinite(far2) && far2 < 1.5f * 1.5f && (end.x - hand.x) * d.x + (end.y - hand.y) * d.y + (end.z - hand.z) * d.z > 0.02f;
    }
    if (fresh) { char b[200]; std::snprintf(b, sizeof(b), "trainer: fast shooting: end of the barrel: %s, %.2f m from the hand (size %.2f %.2f %.2f, side %d, fits %.2f)", good ? "from the gun" : "not found, in front of the hand", good ? std::sqrt(Dist2(end, hand)) : 0.35f, hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], axis, best); Log(b); }
    return good ? end : plain;
}
float fbDue_ = 0.0f; std::uint64_t fbLast_ = 0, fbHeld_ = 0; bool fbShot_ = false; int fbReal_ = 0, fbExtra_ = 0;
void FbTick() {
    const std::uint64_t now = GetTickCount64();
    const Feature* on = Find("weapon.rapid");
    const bool held = on && on->on && !flameGun_ && Valid(ctx_.ped) && !ctx_.inVehicle && !gcUp_ && (mny::Key(VK_LBUTTON) || mny::FireHeld(mny::ReadPad())) && !GcMenuUp(now) && HoldingGun() && !A::IS_ENTITY_DEAD(ctx_.ped);
    if (!held) {
        static int said = 0;
        if (fbHeld_ && now - fbHeld_ > 700 && fbReal_ && said < 40) { ++said; char b[130]; std::snprintf(b, sizeof(b), "trainer: fast shooting: held %d ms, the hand fired %d, extra bullets %d", static_cast<int>(now - fbHeld_), fbReal_, fbExtra_); Log(b); }
        fbHeld_ = 0, fbShot_ = false, fbDue_ = 0.0f, fbReal_ = fbExtra_ = 0, fbLast_ = now;
        return;
    }
    if (!fbHeld_) fbHeld_ = now;
    const float dt = std::min(0.1f, (now - fbLast_) / 1000.0f);
    fbLast_ = now;
    const bool shot = A::IS_PED_SHOOTING(ctx_.ped);
    if (shot) fbShot_ = true, ++fbReal_, fbDue_ -= 1.0f;
    if (!fbShot_ || (exists_("IS_PED_RELOADING") && A::IS_PED_RELOADING(ctx_.ped))) { fbDue_ = 0.0f; return; }
    const float times = mny::FastTimes(Find("weapon.rapidspeed")->f);
    if (times <= 1.01f || !exists_("SHOOT_SINGLE_BULLET_BETWEEN_COORDS")) return;
    const float base = mny::gFastBase >= 0.02f ? mny::gFastBase : 0.26f;
    fbDue_ = std::clamp(fbDue_ + dt * times / base, -1.0f, 5.0f);
    int n = std::min(4, static_cast<int>(fbDue_));
    if (n < 1) return;
    std::uint32_t gun = 0;
    A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&gun), 0, true);
    int clip = 0, max = 0;
    if (!gun || !mny::ClipCount(mny::Ptr(ctx_.ped), &clip, &max)) return;
    const bool freeAmmo = FeatOnId("weapon.infclip") || FeatOnId("weapon.autorefill");
    if (!freeAmmo) n = std::min(n, clip - 1);
    if (n < 1) { fbDue_ = 0.0f; return; }
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), d = AimDir(), me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    const float ahead = std::max(0.0f, (me.x - cam.x) * d.x + (me.y - cam.y) * d.y + (me.z - cam.z) * d.z) + 0.9f;
    const Vec3 past = V(cam.x + d.x * ahead, cam.y + d.y * ahead, cam.z + d.z * ahead);
    Vec3 from = BarrelEnd(d), to = V(cam.x + d.x * 250.0f, cam.y + d.y * 250.0f, cam.z + d.z * 250.0f), hit{};
    if (AimHit(past, d, &hit)) {
        const float gap = (hit.x - from.x) * d.x + (hit.y - from.y) * d.y + (hit.z - from.z) * d.z;
        if (gap > 0.6f) to = Add(hit, Mul(Unit(V(hit.x - from.x, hit.y - from.y, hit.z - from.z), d), 0.5f));
        else from = past;
    }
    for (int k = 0; k < n; ++k) A::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, 35, true, gun, ctx_.ped, false, -1.0f, true);
    fbDue_ -= n, fbExtra_ += n;
    if (!freeAmmo) SetClip(clip - n);
}
Ref tkHeld_{}, tkPop_{}; std::uint64_t tkLook_ = 0, tkLimp_ = 0, tkGrab_ = 0, tkRest_ = 0, tkPopAt_ = 0; float tkDist_ = 6.0f; bool tkFire_ = false, tkArmSaid_ = false; int tkSaid_ = 0, tkMore_ = 0;
float* TkRange(std::string& why) {
    struct Row { float upTo, chance; std::int32_t dmg; };
    unsigned long long size = 0;
    const unsigned long long base = reinterpret_cast<unsigned long long>(vicat::TitleBase(&size));
    unsigned long long list = 0, heap = 0, offs = 0;
    if (!base || size < 0xAB83EC8ull) { why = "game image not found"; return nullptr; }
    if (!vicat::QuietRead(&list, base + 0xA922FC0, 8) || !vicat::QuietRead(&heap, base + 0xAB83EC0, 8) || !mny::Ok(list) || !mny::Ok(heap)) { why = "gun list not found"; return nullptr; }
    std::uint32_t n = 0;
    if (!vicat::QuietRead(&n, list + 0x14, 4) || !n || n > 2000 || !vicat::QuietRead(&offs, list + 0x18, 8) || !mny::Ok(offs)) { why = "gun list not as expected"; return nullptr; }
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t off = 0, hash = 0, rows = 0; std::uint16_t ammo = 0;
        unsigned long long gun = 0, p = 0, t = 0; Row row{};
        if (!vicat::QuietRead(&off, offs + 4ull * i, 4) || !off || !vicat::QuietRead(&hash, heap + off + 0x20, 4) || hash != 0xF6F083A9u) continue;
        if (!vicat::QuietRead(&gun, heap + off + 0x28, 8) || !mny::Ok(gun) || !vicat::QuietRead(&ammo, gun + 0x118, 2) || !ammo) { why = "the gun has no ammo"; return nullptr; }
        for (const unsigned at : {0x110u, 0x0u, 0x68u, 0x10u}) {
            if (!vicat::QuietRead(&p, (at == 0x110u ? gun : t) + at, 8) || !mny::Ok(p)) { why = "no head-off table"; return nullptr; }
            t = p;
        }
        if (!vicat::QuietRead(&rows, t + 0x1C, 4) || rows != 1 || !vicat::QuietRead(&p, t + 0x20, 8) || !mny::Ok(p) || !vicat::QuietRead(&row, p, sizeof(row))) { why = "head-off table not as expected"; return nullptr; }
        if (row.upTo != 200.0f || row.chance != 1.0f || row.dmg != 100) { why = "head-off numbers not as expected"; return nullptr; }
        MEMORY_BASIC_INFORMATION m{};
        if (!VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof(m)) || m.State != MEM_COMMIT || !(m.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY)) || (m.Protect & PAGE_GUARD)) { why = "the table cannot be changed"; return nullptr; }
        return reinterpret_cast<float*>(p);
    }
    why = "the gun is not in the list";
    return nullptr;
}
struct TkScared { Ref who{}; std::uint64_t at = 0; bool run = false; int tries = 0, screams = 0; };
std::vector<TkScared> tkScared_; std::uint64_t tkCry_ = 0, tkFlee_ = 0; unsigned tkCries_ = 0; int tkVoiceSaid_ = 0;
void TkScream(const Ref& who, unsigned turn) {
    static const char* const kLine[] = {"SCREAM", "GENERIC_SCREAM", "SCREAM_TERROR", "SCREAM_PANIC", "SCREAM_SCARED", "PANIC_SCREAM", "GENERIC_FRIGHTENED_HIGH", "GENERIC_SHOCKED_HIGH", "PANIC", "SCARED", "HELP_ME",
                                        "CALL_FOR_HELP", "GENERIC_FRIGHTENED_MED", "GENERIC_SHOCKED_MED", "FLEE", "COWER", "SHOCKED", "GUN_BEG"};
    std::vector<const char*> has;
    for (const char* l : kLine) if (A::DOES_CONTEXT_EXIST_FOR_THIS_PED(who, HashName32(l), false)) has.push_back(l);
    const char* said = nullptr;
    for (std::size_t i = 0; i < has.size() && i < 3 && !said; ++i) {
        const char* l = has[(turn + i) % std::min<std::size_t>(has.size(), 3)];
        alignas(16) static std::uint8_t p[0x60];
        std::memset(p, 0, sizeof(p));
        const auto put = [&](int at, std::uint32_t v) { std::memcpy(p + at, &v, 4); };
        put(0x10, HashName32(l)), put(0x18, 0xFFFFFFFFu), put(0x1C, 0xF85DD899u), put(0x24, 1), put(0x28, 2), put(0x3C, 2), put(0x40, 2), put(0x48, 1);
        p[0x44] = p[0x45] = p[0x46] = 1;
        if (A::PLAY_PED_AMBIENT_SPEECH_NATIVE(who, reinterpret_cast<std::uint64_t>(p))) said = l;
    }
    static const int kPain[] = {8, 6, 2, 4};
    const int pain = kPain[turn % 4];
    if (!said) A::PLAY_PAIN(who, pain, 0.0f, false, false);
    if (tkVoiceSaid_ < 30) {
        ++tkVoiceSaid_;
        std::string t = "trainer: telekinesis: scream: " + (said ? "line " + std::string(said) : "no line played, pain sound " + std::to_string(pain)) + "; this voice has:";
        for (const char* l : has) t += std::string(" ") + l;
        if (has.empty()) t += " none of them";
        Log(t.c_str());
    }
}
std::vector<Ref> tkMade_;
bool TkIsMade(const Ref& e) const { return std::any_of(tkMade_.begin(), tkMade_.end(), [&](const Ref& q) { return Same(q, e); }); }
bool TkFearless(const Ref& e) const {
    for (const auto& z : risen_) if (Same(z.r, e)) return true;
    for (const Ref& z : mnyZombies_) if (Same(z, e)) return true;
    return false;
}
void TkPanic(const Ref& victim, bool run) {
    if (FeatOnId("weapon.tkcalm")) return;
    const std::uint64_t now = GetTickCount64();
    const Vec3 at = A::GET_ENTITY_COORDS(victim, true);
    int n = 0, seen = 0, dead = 0, story = 0, car = 0, other = 0, far_ = 0;
    if (run) tkFlee_ = now + 6000;
    for (const Ref& e : Nearby(ctx_, SHVI_ENTITY_PED, 50.0f, true)) {
        if (n >= 24) break;
        if (e.lo == victim.lo && e.hi == victim.hi) continue;
        ++seen;
        if (A::IS_ENTITY_DEAD(e)) { ++dead; continue; }
        if (!A::IS_PED_HUMAN(e) || A::IS_PED_A_PLAYER(e) || IsGuard(e) || TkFearless(e) || A::IS_PED_RAGDOLL(e)) { ++other; continue; }
        if (A::IS_PED_IN_ANY_VEHICLE(e, false, false, false)) { ++car; continue; }
        const bool made = TkIsMade(e);
        if (!made && A::IS_ENTITY_A_MISSION_ENTITY(e)) { ++story; continue; }
        const float d2 = Dist2(A::GET_ENTITY_COORDS(e, true), at);
        if (d2 > 40.0f * 40.0f) { ++far_; continue; }
        const auto it = std::find_if(tkScared_.begin(), tkScared_.end(), [&](const TkScared& t) { return t.who.lo == e.lo && t.who.hi == e.hi; });
        if (it != tkScared_.end() && (it->run || !run)) continue;
        if (!run && A::IS_PED_FLEEING(e)) continue;
        TkScared t; t.who = e, t.run = run, t.screams = n < (run ? 10 : 3) ? 1 : 0;
        t.at = now + 120 + static_cast<std::uint64_t>(std::sqrt(d2) * 15.0f) + (n * 137u) % 380u;
        if (it != tkScared_.end()) *it = t; else tkScared_.push_back(t);
        ++n;
    }
    if (tkSaid_ < 90) { ++tkSaid_; char b[200]; std::snprintf(b, sizeof(b), "trainer: telekinesis: %d people %s (%d near you: %d dead, %d story, %d in cars, %d too far, %d other)", n, run ? "run" : "get scared", seen, dead, story, car, far_, other); Log(b); }
}
void TkScaredTick(std::uint64_t now) {
    for (std::size_t i = 0; i < tkScared_.size();) {
        TkScared& t = tkScared_[i];
        if (now < t.at) { ++i; continue; }
        bool done = !Valid(t.who) || !Valid(ctx_.ped) || !A::DOES_ENTITY_EXIST(t.who) || A::IS_ENTITY_DEAD(t.who) || (Valid(tkHeld_) && t.who.lo == tkHeld_.lo && t.who.hi == tkHeld_.hi);
        if (!done) {
            const bool going = t.run && t.tries > 0 && A::IS_PED_FLEEING(t.who);
            if (t.run && t.tries == 1 && tkSaid_ < 90) ++tkSaid_, Log(going ? "trainer: telekinesis: someone nearby is running" : "trainer: telekinesis: someone nearby did NOT run, asked again");
            if (t.screams > 0) --t.screams, TkScream(t.who, static_cast<unsigned>(i));
            if (t.tries == 0 && TkIsMade(t.who)) A::FREEZE_ENTITY_POSITION(t.who, false), A::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(t.who, false);
            if (!t.run) A::TASK_COWER(t.who, 8000, ctx_.ped, 0), done = true;
            else if (!going && t.tries < 4) A::TASK_FLEE_PED(t.who, ctx_.ped, 5, 0);
            t.at = now + 900, done = done || ++t.tries > 4;
        }
        if (done) tkScared_.erase(tkScared_.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    }
}
void TkBurst(const Ref& who) {
    std::string why;
    float* upTo = TkRange(why);
    if (upTo) *upTo = std::numeric_limits<float>::infinity();
    A::EXPLODE_PED_HEAD(who, 0xF6F083A9u);
    if (upTo) *upTo = 200.0f;
    else if (tkSaid_ < 60) ++tkSaid_, Log("trainer: telekinesis: head call without the endless range: " + why);
}
static constexpr const char* kNcCars[] = {"prop_am_orange_01a", "prop_am_apple_01a", "prop_am_cannon_ball_01a"};
Ref ncCar_{}, ncCarBefore_{}; ModelKey ncCarKey_ = 0; int ncCarStage_ = 0, ncCarTry_ = 0;
std::uint64_t ncCarAt_ = 0, ncCarAsk_ = 0, ncCarPush_ = 0, ncWarmAt_ = 0, ncWarmFrom_ = 0; unsigned ncCarBad_ = 0; bool ncWarmSaid_ = false; Vec3 ncCarFrom_{}; bool ncCarGood_ = false;
Ref ncCarOld_{}; std::uint64_t ncCarOldAt_ = 0, ncBack_ = 0, ncBackAt_ = 0, ncFaceBad_ = 0, ncFaceAt_ = 0; bool ncFaceSet_ = false; std::uint64_t ncWetAt_ = 0; int ncWetSaid_ = 0; std::uint64_t ncTilt_ = 0; float ncLow_ = 1.0f; int ncHolds_ = 0;
bool NcRiding() const { return Valid(ncCar_) && (RawNative("IS_ENTITY_ATTACHED_TO_ENTITY", {ctx_.ped.lo, ctx_.ped.hi, ncCar_.lo, ncCar_.hi})[0] & 0xFF) != 0; }
void NcOldGone(std::uint64_t now) {
    if (!Valid(ncCarOld_) || (now && now < ncCarOldAt_)) return;
    if (A::DOES_ENTITY_EXIST(ncCarOld_)) { Ref r = ncCarOld_; A::DELETE_OBJECT(shvi_p2u(&r)); }
    ncCarOld_ = Ref{};
}
struct NcTurn { float m[3][3]; };
NcTurn NcAxes(const Ref& e) {
    const Vec3 o = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, V(0, 0, 0));
    NcTurn r{};
    for (int i = 0; i < 3; ++i) {
        const Vec3 a = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, V(i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f));
        r.m[0][i] = a.x - o.x, r.m[1][i] = a.y - o.y, r.m[2][i] = a.z - o.z;
    }
    return r;
}
float NcLevel(const Ref& e, float turn, float dt) {
    const NcTurn a = NcAxes(e);
    const float ux = a.m[0][2], uy = a.m[1][2], uz = a.m[2][2], l = std::sqrt(ux * ux + uy * uy), k = std::min(15.0f, 0.6f / std::max(dt, 0.005f));
    float x = uy, y = -ux;
    if (uz < 0.0f) { if (l > 0.02f) x /= l, y /= l; else x = 1.0f, y = 0.0f; }
    if (exists_("_0x6C024422F1CAC1EA")) RawNative("_0x6C024422F1CAC1EA", {e.lo, e.hi, PackXY(V(x * k, y * k, 0)), shvi_f2u(turn)});
    return uz;
}
void NcHold(float want) {
    const float c = std::cos(want), s = std::sin(want);
    const NcTurn p = NcAxes(ncCar_), f{{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
    NcTurn r{};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) r.m[i][j] += p.m[k][i] * f.m[k][j];
    const Vec3 e = V(std::asin(std::clamp(r.m[2][1], -1.0f, 1.0f)), std::atan2(-r.m[2][0], r.m[2][2]), std::atan2(-r.m[0][1], r.m[1][1]));
    A::ATTACH_ENTITY_TO_ENTITY(ctx_.ped, ncCar_, 0, V(0, 0, 0), e, false, false, false, false, 2);
}
void NcCarDrop() {
    if (Valid(ncCar_) && A::DOES_ENTITY_EXIST(ncCar_)) {
        if (Valid(ctx_.ped) && NcRiding()) A::DETACH_ENTITY(ctx_.ped, true, true);
        A::SET_ENTITY_VELOCITY(ncCar_, V(0, 0, 0));
        NcOldGone(0);
        ncCarOld_ = ncCar_, ncCarOldAt_ = GetTickCount64() + 700;
    }
    ncCar_ = Ref{};
    if (ncCarStage_ != 2) ncCarStage_ = ncCarStage_ == 9 ? 9 : 0;
}
void NcCarFail(const char* why) {
    char b[170]; std::snprintf(b, sizeof(b), "trainer: fly mode: prop %d (%s): %s", ncCarTry_, kNcCars[ncCarTry_], why);
    Log(b);
    if (ncCarStage_ == 2) retry_.active = false;
    ncCarStage_ = 0, NcCarDrop(), ncCarGood_ = false;
    ncCarBad_ |= 1u << ncCarTry_;
    if (ncCarBad_ + 1 >= (1u << std::size(kNcCars))) ncCarStage_ = 9, Log("trainer: fly mode: no prop works here, flying limp");
}
int NcCarReady() {
    if (hashNs_ < 0) return -1;
    for (int i = 0; i < static_cast<int>(std::size(kNcCars)); ++i)
        if (const ModelKey k = PedKey(kNcCars[i]); !(ncCarBad_ >> i & 1) && k && ModelQuery("HAS_MODEL_LOADED", k)) return i;
    return -1;
}
void NcCarAsk() {
    EnsurePedNames(), EncAddRows();
    if (hashNs_ < 0) return;
    for (int i = 0; i < static_cast<int>(std::size(kNcCars)); ++i)
        if (const ModelKey k = PedKey(kNcCars[i]); !(ncCarBad_ >> i & 1) && k && ModelQuery("IS_MODEL_VALID", k)) shvi::invoke<void>(shvi::sdk::EngineHash("REQUEST_MODEL"), k, false);
}
void NcWarm(std::uint64_t now) {
    if (now < ncWarmAt_) return;
    ncWarmAt_ = now + 1000;
    if (!ncWarmFrom_) ncWarmFrom_ = now;
    if (now - ncWarmFrom_ < 15000) return;
    if (NcCarReady() < 0) { NcCarAsk(); return; }
    ncWarmAt_ = now + 5000;
    if (!ncWarmSaid_) ncWarmSaid_ = true, Log("trainer: fly mode: the hidden prop is loaded, ready to fly");
}
void NcCarTick(std::uint64_t now, bool foot) {
    if (ncCarStage_ == 2 && Valid(lastSpawned_) && !Same(lastSpawned_, ncCarBefore_) && ModelOf(lastSpawned_) == ncCarKey_) {
        ncCar_ = lastSpawned_, lastSpawned_ = ncCarBefore_, ncCarStage_ = 3, ncCarAt_ = now;
        if (!foot) { ncCarStage_ = 0, NcCarDrop(); return; }
        A::SET_ENTITY_VISIBLE(ncCar_, false);
        A::SET_ENTITY_COLLISION(ncCar_, false, true, false);
        A::SET_ENTITY_HAS_GRAVITY(ncCar_, false);
        if (exists_("ACTIVATE_PHYSICS")) A::ACTIVATE_PHYSICS(ncCar_);
        A::SET_ENTITY_COLLISION(ctx_.ped, true, false, false);
        ncFaceBad_ = 0, ncFaceSet_ = false;
        NcHold(A::GET_ENTITY_HEADING(ctx_.ped));
        return;
    }
    if (!foot) { if (ncCarStage_ == 2 && now > ncCarAt_ + 15000) ncCarStage_ = 0; return; }
    if (ncCarStage_ == 0) {
        ncCarStage_ = 1, ncCarAt_ = now, ncCarAsk_ = 0;
    }
    if (ncCarStage_ == 1) {
        if (const int got = NcCarReady(); got >= 0) {
            ncCarTry_ = got, ncCarKey_ = PedKey(kNcCars[got]);
            if (retry_.active) return;
            Vec3 at = A::GET_ENTITY_COORDS(ctx_.ped, true); at.z += 1.0f;
            ncCarBefore_ = lastSpawned_, ncCarStage_ = 2, ncCarAt_ = now;
            SpawnObject(ctx_, ncCarKey_, &at);
        } else if (now >= ncCarAsk_ + 400) {
            if (now > ncCarAt_ + 25000) { ncCarStage_ = 9, Log("trainer: fly mode: no prop loaded in 25 s, flying limp"); return; }
            ncCarAsk_ = now, NcCarAsk();
        }
        return;
    }
    if (ncCarStage_ == 2) { if (now > ncCarAt_ + 6000) NcCarFail("did not appear in 6 s"); return; }
    if (ncCarStage_ == 3) {
        if (NcRiding()) ncCarStage_ = 4, ncCarPush_ = 0, Log("trainer: fly mode: standing on the hidden prop, made and attached");
        else if (now > ncCarAt_ + 1500) NcCarFail("you could not be attached to it");
        return;
    }
    if (ncCarStage_ == 4) {
        if (!A::DOES_ENTITY_EXIST(ncCar_) || !NcRiding()) { Log("trainer: fly mode: the prop was lost, making another"); ncCarStage_ = 0, NcCarDrop(); return; }
        const float v = std::sqrt(ncVel_.x * ncVel_.x + ncVel_.y * ncVel_.y + ncVel_.z * ncVel_.z);
        if (ncCarGood_) return;
        if (v < 3.0f) { ncCarPush_ = 0; return; }
        const Vec3 is = A::GET_ENTITY_COORDS(ncCar_, true);
        if (!ncCarPush_) { ncCarPush_ = now, ncCarFrom_ = is; return; }
        if (Dist2(is, ncCarFrom_) > 1.0f) ncCarGood_ = true, Log("trainer: fly mode: the prop moves when pushed");
        else if (now > ncCarPush_ + 900) NcCarFail("it does not move when pushed");
    }
}
Ref ncWho_{}; Vec3 ncVel_{}, ncFrom_{}; std::uint64_t ncLimp_ = 0, ncAt_ = 0, ncLand_ = 0, ncSince_ = 0, ncSolid_ = 0, ncLandAsk_ = 0; bool ncTold_ = false;
void NcBody(const Ref& who, bool fly) {
    const Feature* solid = Find("player.nocollision"); const Feature* light = Find("player.entitygravity");
    const bool me = Same(who, ctx_.ped);
    if (!(fly && me && ncCarStage_ != 9)) {
        A::SET_ENTITY_COLLISION(who, !fly && !(me && solid && solid->on), false, false);
        A::SET_ENTITY_HAS_GRAVITY(who, !fly && !(me && light && light->on));
    }
    if (me) {
        const Feature* limp = Find("player.noragdoll");
        if (!(limp && limp->on) || !fly || ncCarStage_ == 9) A::SET_PED_CAN_ARM_IK(who, fly ? ncCarStage_ == 9 : !(limp && limp->on));
    }
}
void NcFall(bool soft) {
    const Feature* p = Find("player.prooffall");
    if (exists_("_0x3E81CFC1C0233E07")) shvi::nativedb::PED::_0x3E81CFC1C0233E07(ctx_.ped, 10, soft || (p && p->on) ? 0.0f : 1.0f);
}
void NcTick() {
    const std::uint64_t now = GetTickCount64();
    Feature* f = Find("tp.noclip");
    if (!f || !Valid(ctx_.ped)) return;
    const Ref who = ctx_.Target();
    const bool on = (f->on || birdFly_) && Valid(who) && !A::IS_ENTITY_DEAD(ctx_.ped) && !(stp_.phase == 1 || stp_.phase == 2);
    wardhook::flyPed.store(on && !ctx_.inVehicle ? static_cast<unsigned long long>(mny::Ptr(ctx_.ped)) : 0ull);
    if (ncOn_ && (!on || !Same(who, ncWho_))) {
        if (const unsigned dry = wardhook::flyDry.exchange(0)) Log("trainer: fly mode: kept from swimming " + std::to_string(dry) + " times");
        ncOn_ = false, wardhook::camFree = false;
        NcCarDrop();
        if (A::DOES_ENTITY_EXIST(ncWho_)) NcBody(ncWho_, false), A::SET_ENTITY_VELOCITY(ncWho_, V(0, 0, 0));
        ncBack_ = now + 3000, ncBackAt_ = now + 100;
        if (!on) ncLand_ = now + 30000, NcFall(true), Log("trainer: fly mode: off");
    }
    if (!on) {
        if (ncCarStage_ == 2) NcCarTick(now, false);
        NcWarm(now);
        NcOldGone(now);
        if (ncBack_ && now >= ncBackAt_) {
            ncBackAt_ = now + 300;
            if (Valid(who) && Same(who, ctx_.ped) && A::DOES_ENTITY_EXIST(who)) NcBody(who, false);
            if (now >= ncBack_) ncBack_ = 0, Log(A::GET_ENTITY_COLLISION_DISABLED(ctx_.ped) ? "trainer: fly mode: the game says you are STILL not solid" : "trainer: fly mode: you are solid again");
        }
        if (ncLand_ && (now >= ncLand_ || (now + 29000 > ncLand_ && !A::IS_ENTITY_IN_AIR(who)))) ncLand_ = 0, NcFall(false);
        return;
    }
    if (!ncOn_) {
        if (Feature* s = Find("leo.superman"); s && s->on) s->on = false;
        ncOn_ = true, ncWho_ = who, ncVel_ = V(0, 0, 3.0f), ncFrom_ = A::GET_ENTITY_COORDS(who, true), ncLimp_ = 0, ncAt_ = now, ncLand_ = 0, ncSince_ = now, ncSolid_ = 0, ncTold_ = false;
        flash_ = f->on ? "FLY MODE: MOVE, SPACE UP, CTRL DOWN, HOLD RUN = FASTER" : "FLYING: MOVE, SPACE UP, CTRL DOWN AND LAND, SHIFT FASTER", flashUntil_ = now + 4000;
        Log(wardhook::camFreeOk ? "trainer: fly mode: on" : "trainer: fly mode: on, camera hook missing");
        if (ncCarStage_ == 9) ncCarStage_ = 0, ncCarBad_ = 0;
        wardhook::camFreeSeen = false, wardhook::camFree = true;
    }
    if (Same(who, ctx_.ped) && (ncCarStage_ < 3 && ncCarStage_ != 9)) {
        NcCarTick(now, true);
        ncAt_ = ncSince_ = now, ncFrom_ = A::GET_ENTITY_COORDS(who, true);
        if (now - ncLandAsk_ > 1500) ncLandAsk_ = now, flash_ = f->on ? "FLY MODE: GETTING READY..." : "GETTING READY TO FLY...", flashUntil_ = now + 1800;
        if (ncCarStage_ < 3) return;
    }
    static const std::uint32_t kOff[] = {HashName32("INPUT_JUMP"), HashName32("INPUT_DIVE"), HashName32("INPUT_DUCK"), HashName32("INPUT_COVER"), HashName32("INPUT_MOVE_LR"), HashName32("INPUT_MOVE_UD"), HashName32("INPUT_SPRINT")};
    for (std::uint32_t k : kOff) A::DISABLE_CONTROL_ACTION(0, k, false);
    const mny::Pad pad = mny::ReadPad();
    const bool typing = Searching();
    const auto key = [&](int k) { return !typing && mny::Key(k) ? 1.0f : 0.0f; };
    const auto stick = [](short v) { const float x = v / 32767.0f; return std::fabs(x) < 0.2f ? 0.0f : (x - (x > 0 ? 0.2f : -0.2f)) / 0.8f; };
    const auto btn = [&](int b) { return !gcOwnMenu_ && (pad.buttons & b) != 0; };
    const float fwd = std::clamp(key('W') - key('S') + stick(pad.ly), -1.0f, 1.0f), side = std::clamp(key('D') - key('A') + stick(pad.lx), -1.0f, 1.0f);
    const float rise = std::clamp(key(VK_SPACE) - key(VK_CONTROL) + (btn(0x200) ? 1.0f : 0.0f) - (btn(0x100) ? 1.0f : 0.0f), -1.0f, 1.0f);
    const bool quick = key(VK_SHIFT) > 0 || btn(0x1000) || btn(0x40), bird = !f->on;
    const float speed = bird ? quick ? 32.0f : 14.0f : Find("tp.flyspeed")->f * (quick ? Find("tp.flyrun")->f : 1.0f);
    const Vec3 dir = AimDir();
    const float flat = std::max(0.001f, std::sqrt(dir.x * dir.x + dir.y * dir.y));
    const Vec3 right = V(dir.y / flat, -dir.x / flat, 0), ahead = Find("tp.flylevel")->on ? V(dir.x / flat, dir.y / flat, 0) : dir;
    Vec3 want = Add(Mul(ahead, fwd), Mul(right, side));
    if (const float len = std::sqrt(want.x * want.x + want.y * want.y + want.z * want.z); len > 1.0f) want = Mul(want, 1.0f / len);
    want = Mul(want, speed), want.z += rise * (bird ? 9.0f : speed * Find("tp.flylift")->f);
    const float dt = std::clamp(static_cast<float>(now - ncAt_) / 1000.0f, 0.0f, 0.1f), ease = std::min(1.0f, dt * 12.0f);
    if (dt <= 0.0f) return;
    ncAt_ = now;
    ncVel_ = V(ncVel_.x + (want.x - ncVel_.x) * ease, ncVel_.y + (want.y - ncVel_.y) * ease, ncVel_.z + (want.z - ncVel_.z) * ease);
    if (const float len = std::sqrt(ncVel_.x * ncVel_.x + ncVel_.y * ncVel_.y + ncVel_.z * ncVel_.z); len > 500.0f) ncVel_ = Mul(ncVel_, 500.0f / len);
    const Vec3 is = A::GET_ENTITY_COORDS(who, true);
    if ((is.z > 3000.0f && ncVel_.z > 0.0f) || (is.z < -300.0f && ncVel_.z < 0.0f)) ncVel_.z = 0.0f;
    if (bird && Same(who, ctx_.ped)) BirdFloor(is, now);
    if (now >= ncSolid_) ncSolid_ = now + 500, NcBody(who, true);
    const bool foot = Same(who, ctx_.ped);
    if (foot || ncCarStage_ == 2) NcCarTick(now, foot);
    const bool ride = foot && ncCarStage_ == 4;
    if (foot && ncCarStage_ == 9 && now >= ncLimp_) {
        if (!ncLimp_) A::SET_PED_CAN_ARM_IK(who, true);
        ncLimp_ = now + 1200, mny::Ragdoll(mny::Ptr(who), 1800, 2200);
    }
    if (ride) {
        A::SET_ENTITY_VELOCITY(ncCar_, ncVel_);
        const float want = std::atan2(-dir.x, dir.y), off = std::remainder(want - A::GET_ENTITY_HEADING(ctx_.ped), 6.2831853f);
        const bool wet = A::IS_ENTITY_IN_WATER(ncCar_) || A::IS_ENTITY_IN_WATER(ctx_.ped);
        const float upright = NcLevel(ncCar_, std::fabs(off) < 0.02f || ncFaceSet_ ? 0.0f : std::clamp(off * 8.0f, -10.0f, 10.0f), dt), mine = NcAxes(ctx_.ped).m[2][2];
        if (wet && now >= ncWetAt_) {
            ncWetAt_ = now + 4000;
            char b[190]; std::snprintf(b, sizeof(b), "trainer: fly mode: in water: prop upright %.2f (lowest %.2f), you upright %.2f, you face %.2f, wanted %.2f, attached again %d times", upright, ncLow_, mine, A::GET_ENTITY_HEADING(ctx_.ped), want, ncHolds_);
            if (ncWetSaid_ < 12) ++ncWetSaid_, Log(b);
            ncLow_ = 1.0f;
        }
        ncLow_ = std::min(ncLow_, upright);
        if (mine > 0.97f) ncTilt_ = 0; else if (!ncTilt_) ncTilt_ = now;
        if (ncTilt_ && now >= ncFaceAt_ && now > ncTilt_ + (upright > 0.99f ? 200u : 1000u)) ncFaceAt_ = now + 250, ++ncHolds_, NcHold(want);
        if (std::fabs(off) < 0.5f) ncFaceBad_ = 0;
        else if (!ncFaceBad_) ncFaceBad_ = now;
        else if (!ncFaceSet_ && now > ncFaceBad_ + 1200) {
            ncFaceSet_ = true;
            char b[170]; std::snprintf(b, sizeof(b), "trainer: fly mode: turning the prop does not turn you (you %.2f, prop %.2f, wanted %.2f): turned by the attachment", A::GET_ENTITY_HEADING(ctx_.ped), A::GET_ENTITY_HEADING(ncCar_), want);
            Log(b);
        }
        if (ncFaceSet_ && std::fabs(off) > 0.06f && now >= ncFaceAt_) ncFaceAt_ = now + 60, NcHold(want);
    } else if (!foot || ncCarStage_ == 9) A::SET_ENTITY_VELOCITY(who, ncVel_);
    else A::SET_ENTITY_VELOCITY(who, V(0, 0, 0)), ncVel_ = V(0, 0, 0);
    if (!foot) {
        const bool go = fwd != 0.0f || side != 0.0f;
        const float off = std::remainder(std::atan2(-dir.x, dir.y) - A::GET_ENTITY_HEADING(who), 6.2831853f);
        NcLevel(who, go && std::fabs(off) > 0.02f ? std::clamp(off * 6.0f, -5.0f, 5.0f) : 0.0f, dt);
    }
    if (ncSince_ && !ncTold_ && (fwd != 0.0f || side != 0.0f) && now - ncSince_ > 2000) {
        ncTold_ = true;
        char b[240]; std::snprintf(b, sizeof(b), "trainer: fly mode: moved %.1f m sideways and %.1f m up so far, limp %d, on the prop %d, camera free %d, facing %.2f (looking %.2f), pushing %.1f m/s", std::sqrt((is.x - ncFrom_.x) * (is.x - ncFrom_.x) + (is.y - ncFrom_.y) * (is.y - ncFrom_.y)), is.z - ncFrom_.z,
                                   A::IS_PED_RAGDOLL(ctx_.ped) ? 1 : 0, ncCarStage_, wardhook::camFreeSeen ? 1 : 0, A::GET_ENTITY_HEADING(who), std::atan2(-dir.x, dir.y), std::sqrt(ncVel_.x * ncVel_.x + ncVel_.y * ncVel_.y));
        Log(b);
    }
    if (ncSince_ && now - ncSince_ > 3000) ncSince_ = ncTold_ ? 0 : now, Log("trainer: fly mode: 3 seconds in the air without trouble");
}
Ref tkLaunch_{}; std::uint64_t tkQuiet_ = 0, tkLaunchTo_ = 0, tkCalm_ = 0; Vec3 tkLaunchDir_{};
int TkHelmetOff(const Ref& who, bool say) {
    static const unsigned char kComp[] = {0x89, 0xc8, 0x25, 0x00, 0x00, 0x3e, 0x00, 0x3d, 0x00, 0x00, 0x06, 0x00, 0x75, 0x34, 0x81, 0xe1, 0xff, 0xff, 0x01, 0x00, 0x0f, 0xaf};
    static const auto comp = reinterpret_cast<unsigned long long (*)(unsigned)>(vicat::GameAt(0x050A16E0, kComp, sizeof(kComp)));
    static const bool can = exists_("_0xD91AA37E72B91618") && exists_("_GET_PERSCHAR_PED_INDEX");
    if (!comp || !can || !Valid(who) || !A::DOES_ENTITY_EXIST(who)) return 0;
    for (const std::uint32_t name : {0x072B3FF4u, 0xD058819Fu}) {
        const std::uint64_t* r = RawNative("_0xCFF4391AEED220A9", {name});
        const Ref pc{r[0], r[1]};
        if (Valid(pc) && Same(A::_GET_PERSCHAR_PED_INDEX(pc), who)) return 0;
    }
    unsigned id = 0, count = 0;
    const unsigned long long ped = mny::Ptr(who);
    if (!ped || !vicat::QuietRead(&id, ped + 0x9C, 4)) return 0;
    const unsigned long long worn = comp(id);
    if (!worn || !vicat::QuietRead(&count, worn + 0x160, 4) || count > 96) return 0;
    std::vector<unsigned> off;
    std::string kinds;
    for (unsigned i = 0; i < count; ++i) {
        unsigned long long page = 0, at = 0;
        unsigned piece[4] = {};
        if (!vicat::QuietRead(&page, worn + 0x168 + i / 3 * 8ull, 8) || !page || !vicat::QuietRead(&at, page + i % 3 * 40ull + 8, 8) || !at || !vicat::QuietRead(piece, at, 16)) continue;
        if (piece[3] == 0x119F1244u || piece[3] == 0xC2670CD3u) off.push_back(piece[0]);
        char k[12];
        std::snprintf(k, sizeof(k), " %08X", piece[3]);
        if (kinds.size() < 300) kinds += k;
    }
    for (unsigned item : off) RawNative("_0xD91AA37E72B91618", {who.lo, who.hi, item});
    if (tkSaid_ < 60 && (say || !off.empty())) ++tkSaid_, Log("trainer: telekinesis: helmets taken off: " + std::to_string(off.size()) + ", wearing" + kinds);
    return static_cast<int>(off.size());
}
void TkTick() {
    const std::uint64_t now = GetTickCount64();
    if (Valid(tkLaunch_)) {
        if (now < tkLaunchTo_ && A::DOES_ENTITY_EXIST(tkLaunch_)) A::SET_ENTITY_VELOCITY(tkLaunch_, tkLaunchDir_); else tkLaunch_ = Ref{};
    }
    if (FeatOnId("weapon.tkcalm")) {
        tkFlee_ = 0, tkScared_.clear();
        if (Valid(tkHeld_)) tkCalm_ = now + 6000;
        if (now < tkCalm_ && exists_("SUPPRESS_SHOCKING_EVENTS_NEXT_FRAME")) A::SUPPRESS_SHOCKING_EVENTS_NEXT_FRAME();
    }
    if (Valid(lastSpawned_) && (tkMade_.empty() || !Same(tkMade_.back(), lastSpawned_)) && !TkIsMade(lastSpawned_)) {
        if (tkMade_.size() >= 128) tkMade_.erase(tkMade_.begin());
        tkMade_.push_back(lastSpawned_);
    }
    if (!tkScared_.empty()) TkScaredTick(now);
    if (now < tkFlee_ && Valid(ctx_.ped)) A::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(ctx_.ped);
    if (tkMore_ > 0) {
        --tkMore_;
        if (Valid(tkPop_) && A::DOES_ENTITY_EXIST(tkPop_)) TkBurst(tkPop_);
    }
    if (tkPopAt_ && now >= tkPopAt_) {
        tkPopAt_ = 0;
        const bool there = Valid(tkPop_) && A::DOES_ENTITY_EXIST(tkPop_), dead = !there || A::IS_ENTITY_DEAD(tkPop_);
        if (tkSaid_ < 60) ++tkSaid_, Log(dead ? (there && A::_PED_WAS_KILLED_BY_HEADSHOT(tkPop_) ? "trainer: telekinesis: head call: dead, the game says headshot" : "trainer: telekinesis: head call: dead, NOT counted as a headshot") : "trainer: telekinesis: still alive after the head burst, finished off");
        if (!dead) A::SET_ENTITY_HEALTH(tkPop_, 0, Ref{}, false, false);
        tkPop_ = Ref{};
    }
    const Feature* f = Find("weapon.telekinesis");
    const mny::Pad pad = mny::ReadPad();
    std::uint32_t hand = 0;
    bool on = f && f->on && Valid(ctx_.ped) && !ctx_.inVehicle && !gcUp_ && !GcMenuUp(now) && !A::IS_ENTITY_DEAD(ctx_.ped) && !A::IS_PED_RAGDOLL(ctx_.ped);
    if (on) A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&hand), 0, true), on = IsFists(ctx_.ped, hand);
    if (!on && hand && !IsFists(ctx_.ped, hand) && mny::AimHeld(pad) && ((Valid(tkHeld_) && mny::FireHeld(pad)) || now < tkQuiet_)) {
        A::SET_CURRENT_PED_WEAPON(ctx_.ped, 0x5595784Fu, true, 0, false, false, 0);
        heldWeapon_ = 0, on = true;
        if (tkSaid_ < 60) ++tkSaid_, Log("trainer: telekinesis: the game drew a gun on the click, put away");
    }
    tkBare_ = on;
    if (on) {
        static const std::uint32_t kLock[] = {HashName32("INPUT_AIM"), HashName32("INPUT_ACCURATE_AIM"), HashName32("INPUT_INTERACT_LOCKON"), HashName32("INPUT_INTERACT_LOCKON_A"), HashName32("INPUT_INTERACT_LOCKON_Y"),
                                              HashName32("INPUT_INTERACT_LOCKON_POS"), HashName32("INPUT_INTERACT_LOCKON_NEG"), HashName32("INPUT_INTERACT_LOCKON_ROB"), HashName32("INPUT_FOCUS_CAM"), HashName32("INPUT_EMOTE_GREET")};
        for (std::uint32_t k : kLock) A::DISABLE_CONTROL_ACTION(0, k, false);
        on = mny::AimHeld(pad);
    }
    if (!on) { tkHeld_ = Ref{}, tkFire_ = true, tkArmSaid_ = false; return; }
    static const std::uint32_t kHit[] = {HashName32("INPUT_ATTACK"), HashName32("INPUT_ATTACK2"), HashName32("INPUT_MELEE_ATTACK"), HashName32("INPUT_MELEE_ATTACK_LIGHT"), HashName32("INPUT_MELEE_ATTACK_HEAVY"), HashName32("INPUT_MELEE_ATTACK_ALTERNATE"), HashName32("INPUT_MELEE_GRAPPLE"), HashName32("INPUT_MELEE_GRAPPLE_ATTACK")};
    for (std::uint32_t k : kHit) A::DISABLE_CONTROL_ACTION(0, k, true);
    const bool down = mny::FireHeld(pad), fire = down && !tkFire_;
    tkFire_ = down;
    const Vec3 cam = A::GET_GAMEPLAY_CAM_COORD(), dir = AimDir(), me = A::GET_ENTITY_COORDS(ctx_.ped, true);
    float turn = std::atan2(-dir.x, dir.y) - A::GET_ENTITY_HEADING(ctx_.ped);
    while (turn > 3.14159f) turn -= 6.28319f;
    while (turn < -3.14159f) turn += 6.28319f;
    if (std::fabs(turn) > 0.5f && A::GET_ENTITY_SPEED(ctx_.ped) < 0.4f) A::SET_PED_DESIRED_HEADING(ctx_.ped, std::atan2(-dir.x, dir.y));
    if (Valid(tkHeld_) && !A::DOES_ENTITY_EXIST(tkHeld_)) tkHeld_ = Ref{};
    if (!Valid(tkHeld_) && now >= tkLook_ && now >= tkRest_) {
        tkLook_ = now + 100;
        Ref best{}; float bestD = 1e9f;
        for (const Ref& e : Nearby(ctx_, SHVI_ENTITY_PED, 35.0f, true)) {
            if (A::IS_ENTITY_DEAD(e) || !A::IS_PED_HUMAN(e) || A::IS_PED_A_PLAYER(e) || IsGuard(e) || A::IS_PED_IN_ANY_VEHICLE(e, false, false, false)) continue;
            const Vec3 p = A::GET_ENTITY_COORDS(e, true), v = V(p.x - cam.x, p.y - cam.y, p.z - cam.z);
            const float t = v.x * dir.x + v.y * dir.y + v.z * dir.z;
            if (t < 1.0f || t > 35.0f) continue;
            const Vec3 o = V(v.x - dir.x * t, v.y - dir.y * t, v.z - dir.z * t);
            const float off = std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z);
            if (off > 1.1f + t * 0.03f || off >= bestD) continue;
            bestD = off, best = e;
        }
        if (Valid(best)) {
            tkHeld_ = best, tkGrab_ = now, tkCry_ = now + 150, tkCries_ = 0, tkLimp_ = 0, tkArmSaid_ = false;
            tkDist_ = std::clamp(std::sqrt(Dist2(A::GET_ENTITY_COORDS(best, true), me)), 3.0f, 14.0f);
            if (tkSaid_ < 60) { ++tkSaid_; char b[100]; std::snprintf(b, sizeof(b), "trainer: telekinesis: picked up a person %.1f m away", tkDist_); Log(b); }
            TkHelmetOff(best, true);
            TkPanic(best, false);
        }
    }
    if (!Valid(tkHeld_)) {
        A::SET_IK_TARGET(ctx_.ped, 4, ctx_.ped, 0, V(0.2f, 4.0f * std::sqrt(std::max(0.0f, 1.0f - dir.z * dir.z)), 0.5f + 4.0f * dir.z), 0, 200, 250);
        return;
    }
    A::SET_IK_TARGET(ctx_.ped, 4, tkHeld_, 0, V(0.0f, 0.0f, 0.3f), 0, 200, 250);
    const Vec3 p = A::GET_ENTITY_COORDS(tkHeld_, true);
    if (!tkArmSaid_ && now > tkGrab_ + 800) {
        tkArmSaid_ = true;
        const Vec3 h = A::GET_PED_BONE_COORDS(ctx_.ped, 22798, V(0.0f, 0.0f, 0.0f));
        const float l = std::max(0.1f, std::sqrt((p.x - me.x) * (p.x - me.x) + (p.y - me.y) * (p.y - me.y)));
        char b[170]; std::snprintf(b, sizeof(b), "trainer: telekinesis: right hand %.2f m forward and %.2f m up from the middle of you; the person is %.1f m up, limp %d", ((h.x - me.x) * (p.x - me.x) + (h.y - me.y) * (p.y - me.y)) / l, h.z - me.z, p.z - me.z, A::IS_PED_RAGDOLL(tkHeld_) ? 1 : 0);
        if (tkSaid_ < 60) ++tkSaid_, Log(b);
    }
    if (fire) {
        tkQuiet_ = now + 1200;
        if (FeatOnId("weapon.tklaunch")) {
            tkLaunch_ = tkHeld_, tkLaunchTo_ = now + 160, tkLaunchDir_ = V(dir.x * 45.0f, dir.y * 45.0f, dir.z * 45.0f + 6.0f), tkHeld_ = Ref{}, tkRest_ = now + 800;
            mny::Ragdoll(mny::Ptr(tkLaunch_), 4000, 6000);
            TkScream(tkLaunch_, tkCries_);
            TkPanic(tkLaunch_, true);
            return;
        }
        tkPop_ = tkHeld_, tkPopAt_ = now + 600, tkHeld_ = Ref{}, tkRest_ = now + 800;
        TkHelmetOff(tkPop_, false);
        TkBurst(tkPop_), tkMore_ = 2;
        TkPanic(tkPop_, true);
        return;
    }
    if (now >= tkCry_) {
        TkScream(tkHeld_, tkCries_);
        tkCry_ = now + 1900 + (tkCries_++ * 270u) % 800u;
    }
    if (now >= tkLimp_) tkLimp_ = now + 1500, mny::Ragdoll(mny::Ptr(tkHeld_), 2500, 4000);
    const float bob = std::sin(now * 0.003f) * 0.12f;
    const float reach = std::max(0.0f, (me.x - cam.x) * dir.x + (me.y - cam.y) * dir.y + (me.z - cam.z) * dir.z) + tkDist_;
    Vec3 to = V(cam.x + dir.x * reach, cam.y + dir.y * reach, cam.z + dir.z * reach + bob);
    to.z = std::max(to.z, me.z + 0.7f + bob);
    const float gain = now < tkGrab_ + 600 ? 2.5f : 7.0f;
    Vec3 v = V((to.x - p.x) * gain, (to.y - p.y) * gain, (to.z - p.z) * gain);
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (l > 20.0f) v = Mul(v, 20.0f / l);
    A::SET_ENTITY_VELOCITY(tkHeld_, v);
}
struct OgJob { bool on = false; GcGuid guid{}; std::uint32_t hash = 0, kit = 0; std::uint64_t until = 0; } og_;
std::set<GcGuid> ogNo_; std::uint64_t ogNext_ = 0; int ogBad_ = 0, ogGot_ = 0; bool ogWas_ = false;
int OgMove(int inv, const unsigned char* guid, const unsigned char* box, std::uint32_t to = kWeaponLockerSlot) {
    __try {
        alignas(16) unsigned char kind[0x20] = {}, o[0x50] = {};
        *reinterpret_cast<unsigned long long*>(kind + 0x10) = 0x9D558BEDBAF47087ull;
        *reinterpret_cast<unsigned long long*>(o) = reinterpret_cast<unsigned long long>(kind);
        std::memcpy(o + 0x14, guid, 16), std::memcpy(o + 0x24, box, 16);
        *reinterpret_cast<std::uint32_t*>(o + 0x34) = to;
        *reinterpret_cast<std::uint64_t*>(o + 0x38) = 1;
        return static_cast<int>(RawNative("_0x6B17F62D4AAF7658", {InvArg(inv), reinterpret_cast<std::uint64_t>(o)})[0]);
    } __except (1) { return -1; }
}
std::set<std::uint32_t> ogLent_; bool ogLentRead_ = false, ogFirst_ = false; std::uint32_t ogWant_ = 0; std::uint64_t ogWantTo_ = 0;
std::string OgFile() { const std::string r = SvRoot(); return r.empty() ? r : r + "givenguns.txt"; }
void OgLentWrite() {
    std::string t; char b[12];
    for (std::uint32_t h : ogLent_) std::snprintf(b, sizeof(b), "%08X\n", h), t += b;
    if (const std::string p = OgFile(); !p.empty()) SvPut(p, t);
}
void OgLentRead() {
    if (ogLentRead_) return;
    const std::string p = OgFile();
    if (p.empty()) return;
    ogLentRead_ = true;
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) { ogFirst_ = true; return; }
    unsigned h = 0;
    while (ogLent_.size() < 2000 && std::fscanf(f, "%x", &h) == 1) ogLent_.insert(h);
    std::fclose(f);
}
void OgLend(std::uint32_t hash) {
    OgLentRead();
    if (hash && ogLent_.insert(hash).second) OgLentWrite();
}
void OgMine() {
    const std::uint32_t h = SvInHand();
    if (!SvReal(h)) { WswSay("TAKE A GUN IN YOUR HAND FIRST", 3000); return; }
    ogWant_ = h, ogWantTo_ = GetTickCount64() + 8000, ogNext_ = 0, ogNo_.clear();
    if (ogBad_ >= 3) ogBad_ = 0;
}
void OgTick(std::uint64_t now) {
    OgLentRead();
    const Feature* f = Find("weapon.ownguns");
    const bool all1 = f && f->on;
    if (ogWant_ && now > ogWantTo_ && !og_.on) ogWant_ = 0, WswSay("THE GAME DID NOT TAKE IT AS YOUR OWN GUN", 4000);
    if (!all1 && !ogWant_ && !og_.on && !ogFirst_) { if (ogWas_) ogWas_ = false, og_ = OgJob{}, ogNo_.clear(), ogBad_ = 0; return; }
    if (!ogWas_) ogWas_ = true, ogGot_ = 0;
    if (now < ogNext_ || ogBad_ >= 3) return;
    ogNext_ = now + (og_.on ? 120 : 900);
    if (gcUp_ || gcAskedAt_ || gcTurnAt_ || gbAt_ || !gbQ_.empty() || gc_.stage || svGun_.stage || gr_.stage || vf_.phase || wsw_.stage || gkStage_ >= 2 || A::IS_ENTITY_DEAD(ctx_.ped)) return;
    std::vector<GcGun> all; int inv = 0;
    if (!GcRead(all, inv) || static_cast<std::uint32_t>(inv) - 0xC0000006u < 3u) return;
    char b[170];
    unsigned char r[128];
    const auto place = [&](const GcGun& g) { return InvRecOf(inv, g.guid.data(), r) ? RecSlot(r) : 0u; };
    if (og_.on) {
        const GcGun* mine = nullptr; bool there = false;
        for (const GcGun& g : all) {
            if (g.guid == og_.guid) there = true;
            if (g.hash == og_.hash && place(g) == kWeaponLockerSlot) mine = &g;
        }
        if (!mine && now < og_.until) return;
        std::snprintf(b, sizeof(b), "trainer: own gun: %08X %s", og_.hash, mine ? "is your own now" : there ? "the game left it as it was" : "IS GONE, giving it back"); Log(b);
        if (mine) ++ogGot_, ogBad_ = 0;
        else {
            ogNo_.insert(og_.guid), ++ogBad_;
            if (!there) { GbBack k; k.g.hash = og_.hash; k.name = GcName(GcGun{og_.hash}); if (SvIsRare(og_.kit, og_.hash)) k.g.kit = og_.kit; gbWho_ = PlayerRig(); gbQ_.push_back(std::move(k)); ogBad_ = 3; }
            if (ogBad_ >= 3) WswSay("KEEP YOUR GUNS: THE GAME DID NOT TAKE THEM, STOPPED", 5000);
        }
        if (og_.hash == ogWant_) WswSay(mine ? "THIS GUN IS YOUR OWN NOW" : "THE GAME DID NOT TAKE IT AS YOUR OWN GUN", 4000), ogWant_ = 0;
        og_ = OgJob{};
        return;
    }
    std::set<std::uint32_t> own;
    for (const GcGun& g : all) if (place(g) == kWeaponLockerSlot) own.insert(g.hash);
    if (ogFirst_) {
        ogFirst_ = false;
        for (const GcGun& g : all) if (!own.count(g.hash)) ogLent_.insert(g.hash);
        OgLentWrite();
        std::snprintf(b, sizeof(b), "trainer: own gun: %zu kinds you carry count as given by the menu", ogLent_.size()); Log(b);
    }
    if (std::erase_if(ogLent_, [&](std::uint32_t h) { return own.count(h) != 0; })) OgLentWrite();
    if (ogWant_ && own.count(ogWant_)) WswSay("THIS GUN IS YOUR OWN ALREADY", 3000), ogWant_ = 0;
    if (!all1 && !ogWant_) return;
    for (const GcGun& g : all) {
        if (own.count(g.hash) || ogNo_.count(g.guid) || (ogWant_ ? g.hash != ogWant_ : ogLent_.count(g.hash) != 0)) continue;
        const unsigned s = place(g);
        if (s != 0x1D2757A5u && s != 0x2AE8F328u) continue;
        alignas(16) unsigned char box[16] = {};
        std::memcpy(box, r + 0x14, 16);
        og_.on = true, og_.guid = g.guid, og_.hash = g.hash, og_.kit = g.kit, og_.until = now + 2500;
        const int rc = OgMove(inv, g.guid.data(), box);
        std::snprintf(b, sizeof(b), "trainer: own gun: %08X %s from %08X, asked (%d)", g.hash, GcName(g).c_str(), s, rc); Log(b);
        ogNext_ = now + 200;
        return;
    }
}
void GcTick() {
    gcHolding_ = false;
    if (!Valid(ctx_.ped)) return;
    wardhook::drawPedLo.store(ctx_.ped.lo), wardhook::drawPedHi.store(ctx_.ped.hi);
    const std::uint64_t now = GetTickCount64();
    { GcCost cost("putting the gun in your hand"); GcTake(now); }
    GrTick(now);
    { GcCost cost("uniques after a swap"); GkTick(now); }
    { GcCost cost("filing the old gun"); GhTick(now); }
    { GcCost cost("looking for lost guns"); GbTick(now); }
    { GcCost cost("keeping your guns"); OgTick(now); }
    if (gcHandAt_ && now >= gcHandAt_) {
        gcHandAt_ = 0;
        const std::uint32_t hand = SvInHand();
        const Feature* any = Find("player.safearms");
        const char* nm = WeaponLabel(hand);
        char b[160]; std::snprintf(b, sizeof(b), "trainer: gun screen: in the hand after it: %08X %s (weapons anywhere %s)", hand, IsFists(ctx_.ped, hand) ? "fists" : nm ? nm : "?", any && any->on ? "on" : "off"); Log(b);
    }
    if (gc_.stage && now >= gc_.next) {
        gc_.next = now + 60;
        std::vector<GcGun> all; int inv = 0;
        GcRead(all, inv);
        if (gc_.stage == 4) {
            const std::uint32_t h = gc_.to.hash, r = gc_.rare; const std::string nm = gc_.name;
            if (std::any_of(all.begin(), all.end(), [&](const GcGun& g) { return g.hash == h && GcKit(g, r); })) { gc_ = GcJob{}; GcTakeOwned(h, r, nm); return; }
            if (now > gc_.until) { Log("trainer: gun keep: the unique never showed up under the gun"); WswSay("THE GAME DID NOT ADD " + nm); gc_ = GcJob{}; }
            return;
        }
        if (gc_.stage == 1) {
            for (const GcGun& g : all) if (g.hash == gc_.to.hash && std::find(gc_.had.begin(), gc_.had.end(), g.guid) == gc_.had.end()) {
                gc_.to = g;
                if (g.place >= 0) gc_.stage = 3; else GcSwap(all, inv, g);
                return;
            }
            if (now > gc_.until) { Log("trainer: gun wheel: the new gun never showed up in what you own"); WswSay("COULD NOT GIVE " + gc_.name); gc_ = GcJob{}; }
        } else {
            for (const GcGun& g : all) if (g.guid == gc_.to.guid && g.place >= 0) {
                heldWeapon_ = g.hash;
                GcHold(g.guid.data());
                char b[120]; std::snprintf(b, sizeof(b), "trainer: gun wheel: %08X is on you (place %d), %zu guns owned", g.hash, g.place, all.size()); Log(b);
                WswSay(GcName(g) + " (" + std::to_string(all.size()) + " GUNS CARRIED)", 2000);
                GkSoon(150);
                if (gc_.rare) { const std::uint32_t h = g.hash, r = gc_.rare; const std::string nm = gc_.name; GcAwaitRare(h, r, nm); return; }
                gc_ = GcJob{};
                return;
            }
            if (now > gc_.until) { Log("trainer: gun wheel: the gun did not reach the body"); WswSay("THAT GUN DID NOT COME OUT, TRY AGAIN"); gc_ = GcJob{}; }
        }
        return;
    }
    const bool base = GcSwapOn() && !gc_.stage && !gr_.stage && !(gkStage_ >= 2) && !svGun_.stage && !vf_.phase && !wsw_.stage && !Valid(ShownCopy()) && !A::IS_ENTITY_DEAD(ctx_.ped);
    const mny::Pad pad = mny::ReadPad();
    if (!ctx_.inVehicle) gcArmed_ = false;
    else if (!gcArmed_ && exists_("GET_CURRENT_PED_VEHICLE_WEAPON")) { alignas(16) std::uint32_t vw[4] = {}; gcArmed_ = A::GET_CURRENT_PED_VEHICLE_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(vw)) && vw[0]; }
    const bool wheel = mny::Key(VK_TAB) || (pad.buttons & 0x0100);
    { static bool was = false; if (wheel && !was && now >= gcDownAt_ + 100) gcPressAt_ = now; was = wheel; }
    {
        static bool up = false; static int said = 0;
        const bool is = (GcPlainState() & 5) != 0;
        if (is && !up && wheel && !GcSwapOn() && !ctx_.inVehicle && said < 20) { ++said; char b[110]; std::snprintf(b, sizeof(b), "trainer: gun screen: the game's own wheel opened %llu ms after the press", now - gcPressAt_); Log(b); }
        up = is;
    }
    const bool aiming = !gcUp_ && !gcAskedAt_ && !gcTurnAt_ && (mny::AimHeld(pad) || A::IS_PLAYER_FREE_AIMING(A::GET_PLAYER_INDEX()));
    if (aiming && wheel) gcTried_ = true;
    static std::uint64_t dpadAt = 0;
    if (pad.buttons & 0x000F) dpadAt = now;
    const bool dpad = !gcUp_ && !gcAskedAt_ && !gcTurnAt_ && dpadAt && now < dpadAt + 250;
    if (dpad && wheel) {
        gcTried_ = true;
        static int said = 0; static bool was = false;
        if (!was && said < 20) { ++said; char b[110]; std::snprintf(b, sizeof(b), "trainer: gun screen: not opened, the d-pad is held (buttons %04X, Tab %d)", pad.buttons, mny::Key(VK_TAB) ? 1 : 0); Log(b); }
        was = true;
        if (now >= dpadAt + 200) was = false;
    }
    { static int saw = 0; const int bit = (pad.buttons & 0x0100) ? 1 : 0; if (bit && !saw) saw = 1, Log("trainer: gun screen: left bumper seen on the pad"); }
    { GcCost cost("looking for guns to pick up"); GpTick(now, wheel); }
    GcScreenTick(now, wheel, base && !gcArmed_ && !aiming && !dpad);
}
