int gsStage_ = 0;
std::uint64_t gsUntil_ = 0, gsCloseAt_ = 0;
bool gsSeen_ = false;
unsigned gsLast_ = 0xFFFFFFFFu;
std::shared_ptr<std::atomic<int>> gsScan_;
std::shared_ptr<std::array<unsigned long long, 3>> gsFound_;
void GunShopSay(const std::string& s) { flash_ = s, flashUntil_ = GetTickCount64() + 6000; Log("trainer: gun shop: " + s); }
bool GunShopUp() const { return gsStage_ == 2 || gsStage_ == 3; }
static std::string GsMark(const std::string& name) { return "~COLOR_YELLOW~" + name + "~s~ ~BLIP_EMOJI_STAR~ Unique"; }
void GunShopOpen() {
    if (!wardhook::gsSafe.load()) { GunShopSay("THE GUN SHOP DOES NOT WORK WITH THIS GAME BUILD"); return; }
    if (gsAfterAt_) { GunShopSay("ONE MOMENT, YOUR GUNS ARE STILL BEING SORTED"); return; }
    if (gsStage_ && gsStage_ != 4) { GunShopSay("THE GUN SHOP IS ALREADY OPENING"); return; }
    if (!Valid(ctx_.ped) || ctx_.inVehicle) { GunShopSay("GUN SHOP: GET OUT OF THE VEHICLE FIRST"); return; }
    const bool ward = wardhook::unlockOn.load() >= 0 && GetTickCount() < wardhook::unlockUntil.load();
    if (shopOpenKind_ >= 0 || soStage_ || wardhook::shopScreen.load() || wardhook::menuUp.load() || ward) {
        GunShopSay(wardhook::menuUp.load() ? "GUN SHOP: CLOSE THE MECHANIC FIRST" : ward ? "GUN SHOP: CLOSE THE WARDROBE FIRST" : wardhook::shopScreen.load() ? "GUN SHOP: CLOSE THE HAIR OR TATTOO SCREEN FIRST" : "GUN SHOP: ANOTHER SHOP IS STILL OPENING");
        return;
    }
    if (!wardhook::askReady.load() || !wardhook::gunShopLists) { GunShopSay("GUN SHOP: NOT POSSIBLE ON THIS BUILD (see shvi.log)"); return; }
    const unsigned long long prog = ShopProg08(), fw = ShopProgOf(0xE435BF6Cu);
    if (!prog || !fw) { GunShopSay("GUN SHOP: THE STORY IS NOT READY YET, TRY AGAIN"); return; }
    auto flag = std::make_shared<std::atomic<int>>(-1);
    auto got = std::make_shared<std::array<unsigned long long, 3>>();
    gsScan_ = flag, gsFound_ = got, gsStage_ = 1, gsUntil_ = GetTickCount64() + 15000;
    wardhook::gsProg.store(prog);
    GsWatchReset();
    const unsigned long long tHair = prog + kShopKinds[0].cls, tList = vicat::VmType(fw, 0x57D), tOwner = vicat::VmType(fw, 0x751);
    std::thread([flag, got, tHair, tList, tOwner] {
        const vicat::VmHits hits = vicat::VmScan({tHair, tList, tOwner}, tHair);
        for (const auto& l : hits) {
            const unsigned long long hair = l.second == tList ? vicat::ScreenIn(l.first, tHair) : 0;
            if (!hair) continue;
            for (const auto& o : hits) {
                unsigned long long to = 0;
                if (o.second == tOwner && vicat::SnapRead(&to, o.first + 8, 8) && to == l.first) *got = {hair, l.first, o.first};
            }
        }
        flag->store((*got)[2] ? 1 : 0);
    }).detach();
}
void GsScript(bool on) {
    const int rc = vicat::GunShopScript(on);
    if (rc) Log(std::string("trainer: gun shop: ") + (rc == 1 ? on ? "your changes stay on when you go back" : "the shop's own way again" : rc == -1 ? "its script is not there" : "its script is different, changes may not stay"));
}
void GunShopBack(const char* why) {
    if (wardhook::gunShopLists) wardhook::gunShopLists(nullptr);
    if (wardhook::gunShop.exchange(0)) {
        char o[150]; std::snprintf(o, sizeof(o), "trainer: gun shop: your own copies recognised %u times, limits of one lifted %u times (%u for parts)", wardhook::gsOwnUsed.exchange(0), wardhook::gsLimitUsed.exchange(0), wardhook::gsPartLimit.exchange(0)); Log(o);
        std::string sold;
        int n = 0;
        for (auto& s : wardhook::gsSold) if (const unsigned id = s.exchange(0)) { ++n; if (n <= 24) { char h[12]; std::snprintf(h, sizeof(h), " %08X", id); sold += h; } }
        if (n) Log("trainer: gun shop: " + std::to_string(n) + " things the game does not sell were let through:" + sold);
        if (wardhook::waitBack) wardhook::waitBack();
        if (wardhook::shopClosed) wardhook::shopClosed();
    }
    Log(std::string("trainer: gun shop: ") + why);
    if (gsSeen_) GunShopAfterStart(GetTickCount64());
    gsStage_ = 4, gsUntil_ = GetTickCount64() + 3000;
}
void GunShopTick() {
    const std::uint64_t now = GetTickCount64();
    GunShopAfter(now);
    if (!gsStage_) return;
    if (gsStage_ == 4) {
        if (now >= gsUntil_) { gsStage_ = 0, wardhook::gsRun.store(0); GsScript(false); }
        return;
    }
    if (gsStage_ == 1) {
        if (gsScan_->load() < 0 && now < gsUntil_) return;
        const std::array<unsigned long long, 3> p = *gsFound_;
        if (gsScan_->load() != 1) { gsStage_ = 0; GunShopSay("GUN SHOP: THE STORY IS NOT READY YET, TRY AGAIN"); return; }
        std::vector<GcGun> all;
        std::vector<wardhook::GsGun> mine;
        int inv = 0;
        GcRead(all, inv, true);
        std::vector<std::string> names(all.size());
        for (std::size_t i = 0; i < all.size(); ++i) {
            const GcGun& g = all[i];
            if (g.place < 0) continue;
            const bool rare = g.kit && SvIsRare(g.kit, g.hash);
            if (rare) names[i] = GsMark(GsGunName(g.hash, g.kit));
            char b[160]; std::snprintf(b, sizeof(b), "trainer: gun shop: you carry %08X %s, place %d, wears %08X%s", g.hash, GcName(g).c_str(), g.place, g.kit, rare ? " (unique)" : ""); Log(b);
            mine.push_back({g.hash, g.cls, rare && !names[i].empty() ? names[i].c_str() : nullptr});
        }
        std::vector<std::string> all2;
        all2.reserve(std::size(kRareWeapons));
        for (const auto& r : kRareWeapons) if (r.item && r.base && r.name) all2.push_back(GsMark(GsGunName(r.base, r.item))), mine.push_back({r.item, -1, all2.back().c_str()});
        wardhook::gunShop.store(1);
        if (wardhook::gunShopLists(&mine) < 0) { GunShopBack("the lists could not be made"); gsStage_ = 0; GunShopSay("GUN SHOP: NOT POSSIBLE ON THIS BUILD (see shvi.log)"); return; }
        if (wardhook::waitLonger) wardhook::waitLonger(wardhook::gsProg.load());
        const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
        const float deg = A::GET_ENTITY_HEADING(ctx_.ped), h = deg * 3.14159265f / 180.0f;
        const float v[4] = {me.x - std::sin(h) * 0.9f, me.y + std::cos(h) * 0.9f, me.z + 0.35f, h > 3.14159265f ? h - 6.2831853f : h};
        std::uint32_t w[4];
        std::memcpy(w, v, sizeof(w));
        wardhook::gsX.store(w[0]), wardhook::gsY.store(w[1]), wardhook::gsZ.store(w[2]), wardhook::gsH.store(w[3]);
        wardhook::gsHair.store(p[0]), wardhook::gsList.store(p[1]), wardhook::gsOwner.store(p[2]);
        GsScript(true);
        gsSeen_ = false, gsLast_ = 0xFFFFFFFFu, gsStage_ = 2, gsUntil_ = now + 20000;
        wardhook::gsDone.store(0), wardhook::gsRun.store(1), wardhook::gsAsk.store(1);
        wardhook::menuClose.store(true);
        return;
    }
    const int done = wardhook::gsDone.load();
    if (done < 0 || (!done && now >= gsUntil_)) {
        wardhook::gsAsk.store(0);
        GunShopBack("not opened");
        GunShopSay(done ? "GUN SHOP: THE GAME COULD NOT OPEN IT (see shvi.log)" : "GUN SHOP: THE STORY SCRIPT DID NOT ANSWER, TRY AGAIN");
        return;
    }
    if (!done) return;
    if (gsStage_ == 2) gsStage_ = 3, gsUntil_ = now + 70000;
    unsigned fl = 0;
    const unsigned long long scr = vicat::ScreenIn(wardhook::gsList.load(), vicat::VmType(wardhook::gsProg.load(), 0x4B21));
    if (!scr || !vicat::SnapRead(&fl, scr + 0x20, 4)) { GunShopBack("the screen is gone"); return; }
    fl &= 0xFFFF;
    if (fl != gsLast_) {
        char b[110];
        std::snprintf(b, sizeof(b), "trainer: gun shop: screen state %X (1 = asked, 4 = open, 2 = closing)", fl);
        Log(b), gsLast_ = fl;
    }
    if (fl & 4) gsSeen_ = true, GunShopWatch(now);
    if (gsSeen_ && !(fl & 5)) { GunShopBack("closed"); return; }
    if (!(fl & 2)) gsCloseAt_ = 0;
    else if (!gsCloseAt_) gsCloseAt_ = now;
    else if (gsSeen_ && now > gsCloseAt_ + 3000) { GunShopBack("closed"); return; }
    if (!gsSeen_ && (now >= gsUntil_ || (!(fl & 5) && now >= gsUntil_ - 66000))) {
        if (fl & 1) { unsigned raw = 0; if (vicat::SnapRead(&raw, scr + 0x20, 4)) raw &= ~1u, vicat::SnapWrite(scr + 0x20, &raw, 4); }
        GunShopBack("it did not open");
        GunShopSay("GUN SHOP: THE GAME SAID NO (see shvi.log)");
    }
}
