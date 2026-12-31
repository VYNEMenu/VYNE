shvi::ui::Page* gunCat_[kWCatN] = {};
int gunCount_[kWCatN] = {};
std::map<unsigned, int> gunMany_;
struct GunOwed { unsigned gun = 0, type = 0; int want = 0; std::uint64_t at = 0, look = 0; } gunOwed_;
struct GunAgain { std::string name; unsigned gun = 0; int n = 0; std::uint64_t at = 0; } gunAgain_;
void GunMany(const std::string& name, unsigned gun, int n, bool again = false) {
    if (lpNow_ != LP_NONE) LpType(LP_NONE);
    gunOwed_ = GunOwed{};
    if (!again && Valid(ctx_.ped) && ItemCount(gun) > 0 && !A::HAS_PED_GOT_WEAPON(ctx_.ped, gun, 0, false)) {
        Log("trainer: thrown: " + name + " is there without being usable, taken away first");
        RmItem(gun, ItemCount(gun), name);
        gunAgain_ = {name, gun, n, GetTickCount64() + 900};
        return;
    }
    if (Valid(ctx_.ped) && exists_("GET_PED_AMMO_TYPE_FROM_WEAPON"))
        if (const unsigned type = A::GET_PED_AMMO_TYPE_FROM_WEAPON(ctx_.ped, gun)) gunOwed_ = {gun, type, std::min(9999, A::GET_PED_AMMO_BY_TYPE(ctx_.ped, type) + n), GetTickCount64() + 700, 0};
    LimitLift(gun, gunOwed_.type, 3000);
    GivePicked(name + " x" + std::to_string(n), gun, 0, n);
}
void GunOwedTick(std::uint64_t now) {
    if (gunAgain_.gun && now >= gunAgain_.at && rmQ_.empty()) { const GunAgain a = gunAgain_; gunAgain_ = GunAgain{}; GunMany(a.name, a.gun, a.n, true); return; }
    if (!gunOwed_.gun || now < gunOwed_.at) return;
    const GunOwed o = gunOwed_;
    gunOwed_ = GunOwed{};
    if (o.look) {
        const int left = Valid(ctx_.ped) ? A::GET_PED_AMMO_BY_TYPE(ctx_.ped, o.type) : -1;
        Log("trainer: thrown: 5 s later " + std::to_string(left) + " of " + std::to_string(o.want));
        if (left >= 0 && left < o.want && ThrownCount(o.gun) == left) WswSay("THE GAME ONLY KEEPS " + std::to_string(left) + " OF THESE", 3000);
        return;
    }
    if (!Valid(ctx_.ped) || !A::HAS_PED_GOT_WEAPON(ctx_.ped, o.gun, 0, false)) return;
    const int have = A::GET_PED_AMMO_BY_TYPE(ctx_.ped, o.type);
    LimitLift(o.gun, o.type, 3000);
    if (have != o.want) A::SET_PED_AMMO_BY_TYPE(ctx_.ped, o.type, o.want, 0);
    if (const int now2 = A::GET_PED_AMMO_BY_TYPE(ctx_.ped, o.type); now2 < o.want) {
        unsigned long long size = 0;
        unsigned char* base = vicat::TitleBase(&size);
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: thrown: %08X still %d, asked for %d more as an item (%d)", o.type, now2, o.want - now2, base ? vicat::GiveItem(base, o.type, o.want - now2) : -1);
        Log(b);
    }
    Log("trainer: thrown: had " + std::to_string(have) + " after the give, wanted " + std::to_string(o.want) + ", now " + std::to_string(A::GET_PED_AMMO_BY_TYPE(ctx_.ped, o.type)));
    gunOwed_ = o, gunOwed_.at = now + 5000, gunOwed_.look = now;
}
void GunRow(shvi::ui::Page& p, const std::string& name, unsigned give, unsigned rare, int star) {
    if (!rare && WCatOf(give) == kWCatThrown) {
        int& n = gunMany_.try_emplace(give, 5).first->second;
        p.Int(name, &n, 1, 9999, 1, [this, name, give, &n] { GunMany(name, give, n); }).EnterOnly().Amount().Live(Have(2, give)).Id(PkGun(give, 0));
        return;
    }
    p.Button(name, [this, name, give, rare] { if (lpNow_ != LP_NONE) LpType(LP_NONE); GivePicked(name, give, rare); }).Hint("Enter gives it to you now").Id(PkGun(give, rare)).Live(Have(1, rare ? rare : give));
    if (star) p.Star(star);
}
void GunCats(shvi::ui::Menu& menu) {
    struct Row { std::string name; unsigned give, rare; int star; };
    rmPage_[0] = &menu.AddPage("Remove weapons and throwables");
    std::vector<Row> rows[kWCatN];
    EachGun([&](const std::string& name, unsigned give, unsigned rare) {
        int star = 0;
        const std::string nice = NiceName(name, false, &star);
        rows[WCatOf(give)].push_back({nice, give, rare, star});
    });
    for (int c = 0; c < kWCatN; ++c) {
        gunCount_[c] = static_cast<int>(rows[c].size()), gunCat_[c] = nullptr;
        if (rows[c].empty() || c == kWCatN - 1) continue;
        std::stable_sort(rows[c].begin(), rows[c].end(), [](const Row& a, const Row& b) { return (a.rare != 0) != (b.rare != 0) ? !a.rare : a.name < b.name; });
        shvi::ui::Page& p = menu.AddPage(kWCats[c]);
        gunCat_[c] = &p, p.shelf = true;
        for (const Row& r : rows[c]) GunRow(p, r.name, r.give, r.rare, r.star);
    }
}
