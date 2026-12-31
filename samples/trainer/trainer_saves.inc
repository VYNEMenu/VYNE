enum { SV_CAR, SV_GUN, SV_SET, SV_BODY, SV_KINDS };
shvi::ui::Page* bodySaves_ = nullptr;
struct SvGun { std::uint32_t hash = 0; int known = 0;
               std::uint32_t kit = 0;
               std::vector<std::uint32_t> parts; };
struct SvVal { std::string id; char kind = 't'; double num = 0; std::string text; };
struct SvData {
    ModelKey model = 0; std::string title, plate;
    std::vector<std::pair<unsigned, unsigned>> parts;
    int neon = -1, neonCol = 0;
    std::vector<SvGun> guns; std::uint32_t hand = 0;
    std::vector<SvVal> vals;
};
static inline unsigned (*svRealPart_)(unsigned) = nullptr;
std::vector<std::string> svNames_[SV_KINDS];
bool svListed_ = false;
std::string svAuto_;
bool svAutoRead_ = false, svAutoDone_ = false;
std::uint64_t svAutoAt_ = 0;
std::string svLast_;
void SvSay(const std::string& s, int ms = 3500) { flash_ = s, svLast_ = s, ++listVersion; flashUntil_ = GetTickCount64() + static_cast<std::uint64_t>(ms); Log("trainer: saves: " + s); }
static std::string SvUp(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }
static std::string SvRoot() {
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return {};
    std::string d = path;
    d = d.substr(0, d.find_last_of('\\') + 1) + "vyne";
    CreateDirectoryA(d.c_str(), nullptr); d += "\\saves"; CreateDirectoryA(d.c_str(), nullptr);
    return d + "\\";
}
static std::string SvDir(int k) {
    static const char* const n[] = {"cars", "loadouts", "settings", "bodies"};
    const std::string r = SvRoot();
    if (r.empty()) return r;
    const std::string d = r + n[k];
    CreateDirectoryA(d.c_str(), nullptr);
    return d + "\\";
}
static std::string SvFile(int k, const std::string& name) { const std::string d = SvDir(k); return d.empty() ? d : d + "s_" + name + ".txt"; }
static std::string SvClean(const std::string& in) {
    std::string o;
    for (char c : in) if (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')') o += c;
    if (o.size() > 40) o.resize(40);
    while (!o.empty() && o.back() == ' ') o.pop_back();
    while (!o.empty() && o.front() == ' ') o.erase(0, 1);
    return o;
}
void SvList() {
    svListed_ = true;
    for (int k = 0; k < SV_KINDS; ++k) {
        svNames_[k].clear();
        const std::string d = SvDir(k);
        if (d.empty()) continue;
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA((d + "s_*.txt").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do { const std::string n = fd.cFileName; if (n.size() > 6) svNames_[k].push_back(n.substr(2, n.size() - 6)); } while (FindNextFileA(h, &fd));
        FindClose(h);
        std::sort(svNames_[k].begin(), svNames_[k].end(), [](const std::string& a, const std::string& b) { return SvUp(a) < SvUp(b); });
    }
}
bool SvHas(int k, const std::string& n) { return std::any_of(svNames_[k].begin(), svNames_[k].end(), [&](const std::string& x) { return SvUp(x) == SvUp(n); }); }
std::string SvFree(int k, const std::string& want) {
    std::string b = SvClean(want), n;
    if (b.empty()) b = "Save";
    SvList();
    n = b;
    for (int i = 2; SvHas(k, n); ++i) n = b.substr(0, 34) + " (" + std::to_string(i) + ")";
    return n;
}
static bool SvPut(const std::string& path, const std::string& text) {
    if (path.empty()) return false;
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    const bool closed = std::fclose(f) == 0;
    if (!ok || !closed) { DeleteFileA(tmp.c_str()); return false; }
    return MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
bool SvWrite(int k, const std::string& name, const SvData& d) {
    std::string o = "vyne 1\n";
    char b[160];
    if (k == SV_CAR) {
        std::snprintf(b, sizeof(b), "model %016llX\n", static_cast<unsigned long long>(d.model)); o += b;
        o += "title " + d.title + "\n";
        if (!d.plate.empty()) o += "plate " + d.plate + "\n";
        if (d.neon >= 0) { std::snprintf(b, sizeof(b), "neon %d %d\n", d.neon, d.neonCol); o += b; }
        for (const auto& p : d.parts) { std::snprintf(b, sizeof(b), "part %08X %08X\n", p.first, p.second); o += b; }
    } else if (k == SV_GUN) {
        for (const SvGun& g : d.guns) {
            std::snprintf(b, sizeof(b), "gun %08X %d\n", g.hash, g.known); o += b;
            if (g.kit) { std::snprintf(b, sizeof(b), "kit %08X\n", g.kit); o += b; }
            for (std::uint32_t p : g.parts) { std::snprintf(b, sizeof(b), "on %08X\n", p); o += b; }
        }
        std::snprintf(b, sizeof(b), "hand %08X\n", d.hand); o += b;
    } else
        for (const SvVal& v : d.vals) { std::snprintf(b, sizeof(b), "%c %s %.6g ", v.kind, v.id.c_str(), v.num); o += b; o += v.text + "\n"; }
    o += "end\n";
    const bool ok = SvPut(SvFile(k, name), o);
    if (!ok) Log("trainer: saves: could not write " + SvFile(k, name));
    SvList(); ++listVersion;
    return ok;
}
bool SvRead(int k, const std::string& name, SvData& d) {
    d = SvData{};
    FILE* f = std::fopen(SvFile(k, name).c_str(), "rb");
    if (!f) return false;
    char line[512];
    bool head = false, end = false;
    while (std::fgets(line, sizeof(line), f)) {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        const std::size_t sp = s.find(' ');
        const std::string key = s.substr(0, sp), rest = sp == std::string::npos ? std::string() : s.substr(sp + 1);
        unsigned a = 0, b = 0;
        if (key == "vyne") head = true;
        else if (key == "end") end = true;
        else if (k == SV_CAR) {
            if (key == "model") d.model = std::strtoull(rest.c_str(), nullptr, 16);
            else if (key == "title") d.title = rest;
            else if (key == "plate") d.plate = rest.substr(0, 8);
            else if (key == "neon") std::sscanf(rest.c_str(), "%d %d", &d.neon, &d.neonCol);
            else if (key == "part" && std::sscanf(rest.c_str(), "%x %x", &a, &b) == 2 && a && d.parts.size() < 1024) d.parts.push_back({a, b});
        } else if (k == SV_GUN) {
            int n = 0;
            if (key == "gun" && std::sscanf(rest.c_str(), "%x %d", &a, &n) >= 1 && a && d.guns.size() < 128) { SvGun g; g.hash = a; g.known = std::clamp(n, 0, 2); d.guns.push_back(g); }
            else if (key == "on" && !d.guns.empty() && std::sscanf(rest.c_str(), "%x", &a) == 1 && a) d.guns.back().parts.push_back(a);
            else if (key == "kit" && !d.guns.empty()) d.guns.back().kit = static_cast<std::uint32_t>(std::strtoul(rest.c_str(), nullptr, 16));
            else if (key == "hand") d.hand = static_cast<std::uint32_t>(std::strtoul(rest.c_str(), nullptr, 16));
        } else if (key.size() == 1) {
            const std::size_t p1 = rest.find(' ');
            if (p1 == std::string::npos) continue;
            const std::size_t p2 = rest.find(' ', p1 + 1);
            SvVal v; v.kind = key[0]; v.id = rest.substr(0, p1); v.num = std::strtod(rest.c_str() + p1 + 1, nullptr);
            if (p2 != std::string::npos) v.text = rest.substr(p2 + 1);
            if (std::isfinite(v.num)) d.vals.push_back(v);
        }
    }
    std::fclose(f);
    return head && end;
}
struct SvCarJob { int stage = 0; Ref car{}; SvData d; std::vector<unsigned> want; std::size_t at = 0; std::uint64_t next = 0; std::string name; int fails = 0; std::uint64_t from = 0; };
SvCarJob svCar_;
static bool SvPlateRead(mny::u64 veh, char out[9]) {
    std::memset(out, 0, 9);
    unsigned ecs; mny::u64 mod, owner, data;
    if (!mny::PlateParts(veh, &ecs, &mod, &owner, &data) || !mod) return false;
    __try { std::memcpy(out, reinterpret_cast<void*>(mod + mny_rva::veh_mod_comp_plate_text_off), 8); } __except (1) { std::memset(out, 0, 9); return false; }
    for (int i = 0; i < 8 && out[i]; ++i)
        if (!((out[i] >= 'A' && out[i] <= 'Z') || (out[i] >= '0' && out[i] <= '9') || out[i] == ' ')) { std::memset(out, 0, 9); return false; }
    return out[0] != 0;
}
std::string SvCarName(ModelKey m) {
    if (vehicleCount_ == 0) LoadGameVehicles(true);
    const Feature* s = Find("spawn.model");
    for (std::size_t i = 0; s && i < models_.size() && i < s->options.size(); ++i) {
        if (models_[i] != m) continue;
        std::string l = s->options[i];
        if (const std::size_t a = l.find("] "); a != std::string::npos) l = l.substr(a + 2);
        if (const std::size_t b = l.rfind(" ("); b != std::string::npos && b) l = l.substr(0, b);
        return l;
    }
    return "Car";
}
bool SvCarNow(SvData& d) {
    if (!ctx_.inVehicle || !Valid(ctx_.veh)) { SvSay("GET IN THE CAR YOU WANT TO SAVE FIRST"); return false; }
    if (svCar_.stage) { SvSay("WAIT, A SAVED CAR IS STILL BEING PUT TOGETHER"); return false; }
    const mny::u64 v = mny::Ptr(ctx_.veh);
    d.model = ModelOf(ctx_.veh);
    if (!v || !d.model) { SvSay("THIS CAR COULD NOT BE READ"); return false; }
    d.title = SvCarName(d.model);
    static unsigned cats[1024];
    const int n = mny::ModCategories(v, cats, 1024);
    int on = 0;
    for (int i = 0; i < n && i < 1024; ++i) {
        unsigned cur = mny::ModCurrent(v, cats[i]);
        if (cur && svRealPart_) cur = svRealPart_(cur);
        d.parts.push_back({cats[i], cur});
        on += cur != 0;
    }
    char p[9];
    if (SvPlateRead(v, p)) d.plate = p;
    if (const Feature* f = Find("mny.neon"); f && f->on) { d.neon = 1; if (const Feature* c = Find("mny.neoncol")) d.neonCol = c->i; }
    char b[160];
    std::snprintf(b, sizeof(b), "trainer: saves: car read: %d categories, %d parts on, plate \"%s\"", n, on, d.plate.c_str());
    Log(b);
    if (!on) Log("trainer: saves: this car has no parts the game lists; only the model, plate and neon are saved");
    return true;
}
void SvCarPut(const std::string& name, bool spawn) {
    SvData d;
    if (!SvRead(SV_CAR, name, d) || !d.model) { SvSay("THAT SAVED CAR COULD NOT BE READ"); return; }
    if (svCar_.stage) { SvSay("WAIT, THE LAST CAR IS STILL BEING PUT TOGETHER"); return; }
    Ref car{};
    if (!spawn) {
        if (!ctx_.inVehicle || !Valid(ctx_.veh)) { SvSay("GET IN THE CAR FIRST"); return; }
        if (ModelOf(ctx_.veh) != d.model) { SvSay("THIS SETUP IS FOR A " + SvUp(d.title) + ", YOU ARE IN ANOTHER CAR"); return; }
        car = ctx_.veh;
    } else {
        if (CarComing(d.model, [this, name] { SvCarPut(name, true); })) return;
        if (SpawnTooSoon()) return;
        SvSay("BRINGING " + SvUp(name) + "...", 6000);
        SnapshotPreSpawn(ctx_);
        if (!CheatSpawnVehicle(d.model, SpawnKeepPrevious())) { SvSay("THE GAME DID NOT SPAWN THIS CAR"); return; }
        VgArm(d.model);
        for (int i = 0; i < 200 && !Valid(car); ++i) {
            WaitDrawn();
            for (const Ref& v : Nearby(ctx_, SHVI_ENTITY_VEHICLE, 60.0f, true)) {
                if (!Valid(v) || ModelOf(v) != d.model) continue;
                if (std::none_of(preSpawnVeh_.begin(), preSpawnVeh_.end(), [&](const Ref& p) { return Same(p, v); })) { car = v; break; }
            }
        }
        if (!Valid(car) || !A::DOES_ENTITY_EXIST(car)) { SvSay("THE CAR CAME BUT I COULD NOT FIND IT. GET IN AND USE 'PUT THIS SETUP ON'", 5000); return; }
        if (FeatOn("veh.spawninside") && Valid(ctx_.ped)) { A::CLEAR_PED_TASKS_IMMEDIATELY(ctx_.ped, false, true); A::SET_PED_INTO_VEHICLE(ctx_.ped, car, -1); }
    }
    svCar_ = SvCarJob{}; svCar_.stage = 1; svCar_.car = car; svCar_.d = d; svCar_.name = name; svCar_.from = GetTickCount64();
}
void SvCarTick() {
    SvCarJob& j = svCar_;
    const std::uint64_t now = GetTickCount64();
    if (!j.stage || now < j.next) return;
    const mny::u64 v = Valid(j.car) && A::DOES_ENTITY_EXIST(j.car) && ModelOf(j.car) == j.d.model ? mny::Ptr(j.car) : 0;
    if (!v) { SvSay("THE CAR IS GONE, STOPPED"); j.stage = 0; return; }
    auto put = [&] {
        int n = 0;
        for (const auto& [cat, part] : j.d.parts) {
            const unsigned cur = mny::ModCurrent(v, cat);
            if (cur == part) continue;
            ++n;
            if (part) mny::ModAdd(v, part); else mny::ModRemove(v, cur);
        }
        return n;
    };
    if (j.stage == 1) {
        static unsigned cats[1024];
        if ((!j.d.parts.empty() || !j.want.empty()) && mny::ModCategories(v, cats, 1024) <= 0 && now - j.from < 2000) return;
        if (!j.want.empty()) {
            const int nc = mny::ModCategories(v, cats, 1024);
            const auto wanted = [&](unsigned part) { return std::find(j.want.begin(), j.want.end(), part) != j.want.end(); };
            int added = 0, extra = 0, off = 0;
            for (int go = 0; go < 2; ++go) {
                std::vector<unsigned> has;
                for (int i = 0; i < nc; ++i) if (const unsigned cur = mny::ModCurrent(v, cats[i])) has.push_back(cur);
                for (unsigned part : j.want) if (std::find(has.begin(), has.end(), part) == has.end()) added += mny::ModAdd(v, part) && go == 0;
            }
            std::vector<unsigned> more;
            for (int i = 0; i < nc; ++i) {
                const unsigned cur = mny::ModCurrent(v, cats[i]);
                if (cur && wanted(cur)) j.d.parts.emplace_back(cats[i], cur);
                else if (cur) more.push_back(cur);
            }
            extra = static_cast<int>(more.size());
            if (extra <= 12) for (unsigned part : more) off += mny::ModRemove(v, part);
            char t[160]; std::snprintf(t, sizeof(t), "trainer: your cars: look put on: %zu parts kept, %d put on, %zu sit, %d not on the list, %d of them off", j.want.size(), added, j.d.parts.size(), extra, off); Log(t);
            j.want.clear();
        }
        const int a = put(), b = put();
        if (!j.d.plate.empty()) mny::PlateText(v, j.d.plate.c_str());
        if (j.d.neon == 1) {
            Feature* col = Find("mny.neoncol"); Feature* ne = Find("mny.neon");
            if (col && ne && ctx_.inVehicle && Same(ctx_.veh, j.car)) {
                if (j.d.neonCol >= 0 && j.d.neonCol < static_cast<int>(col->options.size())) col->i = j.d.neonCol;
                ne->on = true; Activate(*ne);
            }
        }
        char t[140]; std::snprintf(t, sizeof(t), "trainer: saves: car: %d parts put on in one go, %d again, %llu ms (started %llu ms after the car was found)", a, b,
                                   static_cast<unsigned long long>(GetTickCount64() - now), static_cast<unsigned long long>(now - j.from)); Log(t);
        j.stage = 2; j.next = now + 250;
        return;
    }
    if (j.stage <= 3) {
        const int n = put();
        if (n) { char t[90]; std::snprintf(t, sizeof(t), "trainer: saves: car: look %d: %d parts put on again", j.stage - 1, n); Log(t); }
        if (n && j.stage == 2) { j.stage = 3; j.next = now + 500; return; }
        if (n) { j.stage = 4; j.next = now + 100; return; }
    }
    int want = 0, good = 0;
    for (const auto& [cat, part] : j.d.parts) {
        const unsigned cur = mny::ModCurrent(v, cat);
        if (part) ++want, good += cur == part;
        if (cur != part) { char b[120]; std::snprintf(b, sizeof(b), "trainer: saves: car part not the saved one: category %08X wanted %08X has %08X", cat, part, cur); Log(b); }
    }
    SvSay(SvUp(j.name) + " READY: " + std::to_string(good) + " OF " + std::to_string(want) + " PARTS ON", 5000);
    j.stage = 0; ++listVersion;
}
struct SvBody { unsigned gun; int place, n, na; unsigned part[96], slot[96], ask[48], askSlot[48]; };
static constexpr int kSvPlaces[6] = {0, 1, 2, 3, 9, 10};
static int SvGunObjects(unsigned char* base, SvBody* out, int max, int place, unsigned gun, int do_, const unsigned* ask, int asks) {
    static const unsigned char kGetEnt[16] = {0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x85,0xd2,0x48,0x89,0xce,0xc5,0xf8,0x57,0xc0};
    static const unsigned char kAsk[16]    = {0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x01,0x48,0x8b,0x49,0x08,0x48,0x89,0x44,0x24};
    static const unsigned char kWalk[16]   = {0x44,0x8b,0x41,0x1c,0x4d,0x85,0xc0,0x74,0x25,0x49,0xc1,0xe0,0x03,0x45,0x31,0xc9};
    static const unsigned char kAddComp[16] = {0x56,0x57,0x55,0x53,0x48,0x81,0xec,0xb8,0x02,0x00,0x00,0x48,0x85,0xd2,0x0f,0x84};
    static const unsigned char kRemComp[16] = {0x56,0x57,0x53,0x48,0x81,0xec,0xb0,0x02,0x00,0x00,0x48,0x8b,0x01,0x48,0x8b,0x49};
    static const unsigned char kLock[12]   = {0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28};
    static const unsigned char kUnlock[12] = {0x48,0x8b,0x01,0xff,0x49,0x10,0x75,0x2a,0x49,0xb8,0x00,0x00};
    if (!base || std::memcmp(base + 0x0213CE40u, kGetEnt, 16) || std::memcmp(base + 0x04AA68C0u, kAsk, 16) || std::memcmp(base + 0x0120E7F0u, kWalk, 16) ||
        std::memcmp(base + 0x04ABDAB0u, kAddComp, 16) || std::memcmp(base + 0x04AA4F10u, kRemComp, 16) ||
        std::memcmp(base + 0x00004B40u, kLock, 12) || std::memcmp(base + 0x04D9DAB0u, kUnlock, 12)) return -1;
    void* mutex = base + 0x0AAD44E0u;
    int rc = 0;
    __try {
        unsigned char* ped = *reinterpret_cast<unsigned char**>(base + 0x0AB56E38u);
        if (!ped) return 0;
        reinterpret_cast<void(__fastcall*)(void*)>(base + 0x00004B40u)(mutex);
        __try {
            for (int s = 0; s < 6; ++s) {
                if (do_ && s != place) continue;
                alignas(16) unsigned char guid[16] = {};
                reinterpret_cast<char(__fastcall*)(void*, unsigned char*, int)>(base + 0x0213CE40u)(guid, ped, kSvPlaces[s]);
                if (!*reinterpret_cast<unsigned long long*>(guid)) continue;
                alignas(16) unsigned char g2[16]; std::memcpy(g2, guid, 16);
                unsigned char* obj = reinterpret_cast<unsigned char*(__fastcall*)(void*)>(base + 0x0133BBD0u)(g2);
                if (!obj) continue;
                unsigned char* w = reinterpret_cast<unsigned char*(__fastcall*)(unsigned)>(base + 0x04EAA5A0u)(*reinterpret_cast<unsigned*>(obj + 0x9C));
                if (!w) continue;
                const unsigned h = *reinterpret_cast<unsigned*>(w + 0x10);
                if (do_) {
                    if (h != gun) continue;
                    if (!rc) rc = 1;
                    for (int i = 0; i < asks; ++i) {
                        alignas(16) unsigned char req[64] = {};
                        *reinterpret_cast<unsigned*>(req + 8) = 1; *reinterpret_cast<unsigned*>(req + 16) = 4; *reinterpret_cast<unsigned*>(req + 40) = ask[i];
                        std::memcpy(g2, guid, 16);
                        if (do_ == 1 ? reinterpret_cast<char(__fastcall*)(void*, void*)>(base + 0x04ABDAB0u)(g2, req)
                                     : reinterpret_cast<char(__fastcall*)(void*, unsigned)>(base + 0x04AA4F10u)(g2, ask[i])) ++rc;
                    }
                    break;
                }
                if (!h || rc >= max) continue;
                SvBody& o = out[rc++];
                o.gun = h; o.place = s; o.n = 0; o.na = 0;
                const unsigned cnt = *reinterpret_cast<unsigned*>(w + 0x28 + 0x1C);
                for (unsigned i = 0; i < cnt && i < 96; ++i) {
                    const unsigned char* part = *reinterpret_cast<unsigned char**>(w + 0x28 + 0x20 + i * 8ull);
                    if (part) if (const unsigned ph = *reinterpret_cast<const unsigned*>(part + 0x20)) {
                        const unsigned char* t = *reinterpret_cast<unsigned char* const*>(part + 0x10);
                        o.slot[o.n] = t ? *reinterpret_cast<const unsigned*>(t + 0xC) : 0; o.part[o.n++] = ph;
                    }
                }
                const unsigned asked = *reinterpret_cast<unsigned*>(w + 0x1C4);
                for (unsigned i = 0; i < asked && i < 40; ++i) {
                    const unsigned char* part = *reinterpret_cast<unsigned char**>(w + 0x1C8 + i * 8ull);
                    if (!part) continue;
                    const unsigned char* t = *reinterpret_cast<unsigned char* const*>(part + 0x10);
                    o.askSlot[o.na] = t ? *reinterpret_cast<const unsigned*>(t + 0xC) : 0; o.ask[o.na++] = *reinterpret_cast<const unsigned*>(part + 0x20);
                }
            }
        } __finally { reinterpret_cast<void(__fastcall*)(void*)>(base + 0x04D9DAB0u)(mutex); }
    } __except (1) { return -1; }
    return rc;
}
std::vector<std::uint32_t> SvPartsFor(std::uint32_t gun) {
    std::vector<std::uint32_t> v;
    for (int i = 0; i < wepfits::kSlotsN; ++i)
        if (wepfits::kSlots[i].weapon == gun)
            for (int c = 0; c < wepfits::kSlots[i].nCats; ++c) v.insert(v.end(), wepfits::kSlots[i].cats[c].comps, wepfits::kSlots[i].cats[c].comps + wepfits::kSlots[i].cats[c].n);
    for (const WepMod& m : kWepMods) v.push_back(m.hash);
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}
struct SvKid { unsigned item, slot, kids; int worn; unsigned char guid[16]; };
struct SvInst { std::uint32_t hash = 0; int place = 0; bool obj = false, own = false; unsigned char guid[16] = {}; std::vector<std::uint32_t> parts, slots, ask, askSlots; std::vector<SvKid> kits; };
static int SvPl(const SvInst& b) { return b.place < 0 ? -1 : kSvPlaces[b.place]; }
int SvKids(int inv, const unsigned char guid[16], unsigned slot, SvKid* out, int max) {
    __try {
        unsigned char r[128];
        if (!InvRecOf(inv, guid, r)) return -1;
        const unsigned kids = RecKids(r);
        int n = 0;
        for (unsigned i = 0; i < kids && i < 256 && n < max; ++i) {
            unsigned char c[128];
            if (!InvChildOf(inv, guid, static_cast<int>(i), c) || (slot && RecSlot(c) != slot)) continue;
            out[n].item = RecItem(c); out[n].slot = RecSlot(c); out[n].kids = RecKids(c); out[n].worn = RecWorn(c); std::memcpy(out[n].guid, c, 16); ++n;
        }
        return n;
    } __except (1) { return -1; }
}
bool SvPlaceGuid(int place, unsigned char out[16], int inv, unsigned* item) {
    __try {
        alignas(16) unsigned char g[32] = {};
        if ((RawNative("GET_PED_WEAPON_GUID_AT_ATTACH_POINT", {ctx_.ped.lo, ctx_.ped.hi, reinterpret_cast<std::uint64_t>(g), static_cast<std::uint64_t>(place), 0})[0] & 0xFF) == 0) return false;
        unsigned char r[128];
        if (!InvRecOf(inv, g, r)) return false;
        *item = RecItem(r); std::memcpy(out, g, 16);
        return *item != 0;
    } __except (1) { return false; }
}
bool SvParent(int inv, const unsigned char kid[16], unsigned char out[16]) { __try { return InvParentOf(inv, kid, out); } __except (1) { return false; } }
int SvOneIn(int inv, const unsigned char box[16], unsigned item, unsigned char out[16]) {
    __try {
        unsigned char r[128];
        if (!InvRecOf(inv, box, r)) return 0;
        const unsigned kids = RecKids(r);
        int n = 0;
        for (unsigned i = 0; i < kids && i < 256; ++i) {
            unsigned char c[128];
            if (InvChildOf(inv, box, static_cast<int>(i), c) && RecItem(c) == item) { std::memcpy(out, c, 16); ++n; }
        }
        return n;
    } __except (1) { return 0; }
}
void SvWear(int inv, const unsigned char guid[16], bool on) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        RawNative("_INVENTORY_EQUIP_ITEM_WITH_GUID", {InvArg(inv), reinterpret_cast<std::uint64_t>(g), on ? 1u : 0u, 0});
    } __except (1) {}
}
int SvTakeAway(const unsigned char guid[16]) {
    __try {
        alignas(16) unsigned char g[32] = {}; std::memcpy(g, guid, 16);
        return static_cast<int>(RawNative("_REMOVE_WEAPON_FROM_PED_BY_GUID", {ctx_.ped.lo, ctx_.ped.hi, reinterpret_cast<std::uint64_t>(g), 0xE4DF46D5u})[0]);
    } __except (1) { return -1; }
}
bool SvInvOk() {
    for (const char* n : {"GET_PED_WEAPON_GUID_AT_ATTACH_POINT", "INVENTORY_GET_INVENTORY_ITEM", "_INVENTORY_GET_INVENTORY_ITEM_CHILD", "_INVENTORY_EQUIP_ITEM_WITH_GUID", "_REMOVE_WEAPON_FROM_PED_BY_GUID", "_INVENTORY_GET_INVENTORY_ID_FROM_PED"})
        if (!exists_(n)) return false;
    return true;
}
static bool SvIsRare(std::uint32_t kit, std::uint32_t gun) { for (const auto& r : kRareWeapons) if (r.item == kit && (!gun || r.base == gun)) return true; return false; }
static const SvKid* SvKitOf(const SvInst& b, std::uint32_t kit) { for (const SvKid& k : b.kits) if (k.item == kit) return &k; return nullptr; }
std::uint32_t SvKitWorn(const SvInst& b) {
    for (std::uint32_t h : b.parts) if (SvIsRare(h, b.hash)) return h;
    for (const SvKid& k : b.kits) if (k.worn && SvIsRare(k.item, b.hash)) return k.item;
    for (const SvKid& k : b.kits) if (k.worn) return k.item;
    return 0;
}
int SvBodyNow(std::vector<SvInst>& v, int& inv) {
    static SvBody b[6];
    unsigned long long sz = 0;
    const int n = SvGunObjects(vicat::TitleBase(&sz), b, 6, 0, 0, 0, nullptr, 0);
    v.clear();
    inv = SvInvOk() ? InvInventoryId() : 0;
    alignas(16) unsigned char anyGuid[16] = {}; bool any = false;
    for (int p = 0; p < 6; ++p) {
        SvInst x; x.place = p;
        for (int i = 0; i < n; ++i) if (b[i].place == p) { x.obj = true; x.hash = b[i].gun; x.parts.assign(b[i].part, b[i].part + b[i].n); x.slots.assign(b[i].slot, b[i].slot + b[i].n); x.ask.assign(b[i].ask, b[i].ask + b[i].na); x.askSlots.assign(b[i].askSlot, b[i].askSlot + b[i].na); }
        unsigned item = 0;
        if (inv && inv != -1 && SvPlaceGuid(kSvPlaces[p], x.guid, inv, &item)) {
            if (!any) { std::memcpy(anyGuid, x.guid, 16); any = true; }
            if (!x.hash || x.hash == item) { x.own = true; x.hash = item; }
        }
        if (!x.hash || IsFists(ctx_.ped, x.hash)) continue;
        if (std::any_of(v.begin(), v.end(), [&](const SvInst& o) { return o.hash == x.hash && (!o.own || !x.own || !std::memcmp(o.guid, x.guid, 16)); })) continue;
        if (const unsigned slot = UniqueSlotForBase(x.hash); x.own && slot) { static SvKid k[32]; const int c = SvKids(inv, x.guid, slot, k, 32); if (c > 0) x.kits.assign(k, k + c); }
        v.push_back(std::move(x));
    }
    unsigned char box[16];
    if (any && SvParent(inv, anyGuid, box))
        for (const HashName& w : kAllWeapons) {
            const int c = vicat::WeaponClass(vicat::TitleBase(&sz), w.hash);
            if ((c != 1 && c != 4) || !WswCarried(w.hash) || std::any_of(v.begin(), v.end(), [&](const SvInst& o) { return o.hash == w.hash; })) continue;
            SvInst x; x.place = -1; x.hash = w.hash;
            if (SvOneIn(inv, box, w.hash, x.guid) != 1) continue;
            x.own = true;
            if (const unsigned slot = UniqueSlotForBase(x.hash)) { static SvKid k[32]; const int q = SvKids(inv, x.guid, slot, k, 32); if (q > 0) x.kits.assign(k, k + q); }
            v.push_back(std::move(x));
        }
    return n;
}
int SvBodyDo(const SvInst& b, int what, const std::vector<std::uint32_t>& parts) {
    if (parts.empty() || !b.obj) return 0;
    unsigned long long sz = 0;
    static_assert(sizeof(std::uint32_t) == sizeof(unsigned));
    return SvGunObjects(vicat::TitleBase(&sz), nullptr, 0, b.place, b.hash, what, reinterpret_cast<const unsigned*>(parts.data()), static_cast<int>(parts.size())) - 1;
}
std::uint32_t SvInHand() { std::uint32_t c = 0; if (exists_("GET_CURRENT_PED_WEAPON")) A::GET_CURRENT_PED_WEAPON(ctx_.ped, reinterpret_cast<std::uint64_t>(&c), 0, true); return c; }
struct SvGunJob { int stage = 0, tries = 0, parts = 0, taken = 0; std::uint64_t next = 0, until = 0, from = 0; SvData d; std::string name;
                  std::vector<SvInst> gone; std::vector<int> swaps; std::vector<char> asked; std::vector<std::array<unsigned char, 16>> id; };
std::uint64_t svGunSwapAt_ = 0;
SvGunJob svGun_;
int SvClass(std::uint32_t h) { unsigned long long sz = 0; return vicat::WeaponClass(vicat::TitleBase(&sz), h); }
bool SvReal(std::uint32_t h) { const int c = SvClass(h); return c == 2 || c == 3; }
static bool SvTool(std::uint32_t h) {
    static constexpr std::uint32_t t[] = {0x9B1C613Cu, 0xA120AF7Bu, 0xA6023444u, 0xCCCA787Du, 0xEBA4BBDEu, 0xD17E2826u, 0xA2FB1CAEu, 0x665A20B5u, 0x300AEA9Fu, 0x9BFBEA47u, 0xC35C9BF1u, 0x48281305u, 0xB77A8708u};
    return std::find(std::begin(t), std::end(t), h) != std::end(t);
}
int SvGunsRead(SvData& d, int& unread, int& uniques) {
    std::vector<SvInst> body;
    int inv = 0; unread = uniques = 0;
    const int rc = SvBodyNow(body, inv);
    for (const SvInst& b : body) {
        SvGun g; g.hash = b.hash; g.kit = SvKitWorn(b); g.parts = b.parts;
        const bool real = SvReal(b.hash);
        g.known = b.obj && (!b.parts.empty() || !real) ? 2 : 0;
        if (!g.known && real)
            for (const SvKid& k : b.kits) if (k.kids && (k.item == g.kit || !SvIsRare(k.item, b.hash))) {
                static SvKid c[64]; const int n = SvKids(inv, k.guid, 0, c, 64);
                for (int i = 0; i < n; ++i) if (c[i].worn) g.parts.push_back(c[i].item);
                if (n > 0) g.known = 1;
                break;
            }
        if (g.kit) {
            g.parts.erase(std::remove_if(g.parts.begin(), g.parts.end(), [&](std::uint32_t h) { return h != g.kit && (SvIsRare(h, b.hash) || SvKitOf(b, h)); }), g.parts.end());
            if (std::find(g.parts.begin(), g.parts.end(), g.kit) == g.parts.end()) g.parts.push_back(g.kit);
        }
        if (SvIsRare(g.kit, b.hash)) ++uniques;
        if (!g.known && real) ++unread;
        char t[170]; std::snprintf(t, sizeof(t), "trainer: saves: place %d: %08X, kit %08X %s, %zu parts, %s%s", SvPl(b), b.hash, g.kit, NameForHash(g.kit), g.parts.size(),
                                   g.known == 2 ? "read from the gun" : g.known ? "read from the inventory" : "NOT READ", b.own ? "" : ", no inventory id"); Log(t);
        d.guns.push_back(std::move(g));
    }
    for (const HashName& w : kAllWeapons)
        if (WswCarried(w.hash) && !IsFists(ctx_.ped, w.hash) && std::none_of(d.guns.begin(), d.guns.end(), [&](const SvGun& g) { return g.hash == w.hash; })) {
            SvGun g; g.hash = w.hash; d.guns.push_back(g);
            const bool real = SvReal(w.hash) && !SvTool(w.hash);
            if (real) ++unread;
            char t[110]; std::snprintf(t, sizeof(t), "trainer: saves: carried %08X %s, class %d%s", w.hash, w.name, SvClass(w.hash), real ? ", NOT ON A PLACE" : ""); Log(t);
        }
    const std::uint32_t cur = SvInHand();
    d.hand = IsFists(ctx_.ped, cur) ? 0 : cur;
    return rc;
}
void SvGunSave(const std::string& name) {
    if (svGun_.stage || vf_.phase) { SvSay("WAIT, A GUN IS STILL BEING PUT ON"); return; }
    SvData d;
    int unread = 0, uniq = 0;
    const int rc = SvGunsRead(d, unread, uniq);
    if (d.guns.empty()) { SvSay("YOU CARRY NO WEAPONS TO SAVE"); return; }
    if (unread && ctx_.inVehicle) { SvSay("GET OUT OF THE CAR FIRST, THE PARTS ON YOUR GUNS CAN'T BE READ IN HERE"); return; }
    const bool ok = SvWrite(SV_GUN, name, d);
    SvSay(!ok ? std::string("COULD NOT WRITE THE FILE") : "SAVED " + SvUp(name) + ": " + std::to_string(d.guns.size()) + " WEAPONS" + (uniq ? ", " + std::to_string(uniq) + " UNIQUE" : "") +
          (rc < 0 ? " (PARTS CAN'T BE READ IN THIS GAME VERSION)" : unread ? " (" + std::to_string(unread) + " GUN(S) WITHOUT THEIR PARTS)" : ""), 5000);
}
std::vector<int> SvMatch(const SvGunJob& j, const std::vector<SvInst>& body, bool sticky) {
    std::vector<int> at(j.d.guns.size(), -1);
    std::vector<char> used(body.size(), 0);
    for (int pass = sticky ? 0 : 1; pass < 4; ++pass)
        for (std::size_t i = 0; i < at.size(); ++i) {
            if (at[i] >= 0) continue;
            const SvGun& g = j.d.guns[i];
            for (std::size_t b = 0; b < body.size(); ++b) {
                if (used[b] || body[b].hash != g.hash) continue;
                if (pass == 0 && !(body[b].own && !std::memcmp(body[b].guid, j.id[i].data(), 16))) continue;
                if (pass == 1 && (!g.kit || SvKitWorn(body[b]) != g.kit)) continue;
                if (pass == 2 && (!g.kit || !SvKitOf(body[b], g.kit))) continue;
                at[i] = static_cast<int>(b); used[b] = 1; break;
            }
        }
    return at;
}
bool SvHave(const SvGunJob& j, const std::vector<int>& at, std::size_t i) {
    if (at[i] >= 0) return true;
    const std::uint32_t h = j.d.guns[i].hash;
    if (!WswCarried(h)) return false;
    for (std::size_t k = 0; k < at.size(); ++k) if (k != i && at[k] >= 0 && j.d.guns[k].hash == h) return false;
    return true;
}
bool SvSettled(const SvGunJob& j, const std::vector<int>& at, const std::vector<SvInst>& body, std::size_t i) {
    const SvGun& g = j.d.guns[i];
    if (!SvReal(g.hash) && !(g.kit && UniqueSlotForBase(g.hash))) return true;
    return at[i] >= 0 && body[at[i]].own && (!UniqueSlotForBase(g.hash) || !body[at[i]].kits.empty());
}
void SvGunLoad(const std::string& name) {
    static const char* const kBack = "Before last load";
    if (svGun_.stage || vf_.phase) { SvSay("WAIT, A GUN IS STILL BEING PUT ON"); return; }
    if (ctx_.inVehicle) { SvSay("GET OUT OF THE CAR FIRST"); return; }
    SvGunJob j; j.name = name;
    if (!SvRead(SV_GUN, name, j.d) || j.d.guns.empty()) { SvSay("THAT LOADOUT COULD NOT BE READ"); return; }
    if (SvUp(name) != SvUp(kBack)) {
        SvData d; int a = 0, b = 0;
        SvGunsRead(d, a, b);
        if (!d.guns.empty() && !SvWrite(SV_GUN, kBack, d)) { SvSay("COULD NOT KEEP A COPY OF YOUR GUNS NOW, NOTHING CHANGED"); return; }
    }
    j.swaps.assign(j.d.guns.size(), 0); j.asked.assign(j.d.guns.size(), 0); j.id.assign(j.d.guns.size(), {});
    std::vector<SvInst> body;
    int inv = 0;
    SvBodyNow(body, inv);
    const std::vector<int> at = SvMatch(j, body, false);
    for (std::size_t b = 0; b < body.size(); ++b) {
        if (SvTool(body[b].hash) || std::find(at.begin(), at.end(), static_cast<int>(b)) != at.end()) continue;
        const int rc = body[b].own ? SvTakeAway(body[b].guid) : -2;
        char t[140]; std::snprintf(t, sizeof(t), "trainer: saves: extra gun %08X at place %d taken away -> %d", body[b].hash, SvPl(body[b]), rc); Log(t);
        if (rc != -2) { j.gone.push_back(body[b]); ++j.taken; }
    }
    j.stage = 1; j.from = GetTickCount64(); j.until = j.from + 1500;
    svGun_ = std::move(j);
    SvGunTick();
}
int SvGunFix(const SvGunJob& j, const std::vector<SvInst>& body, const std::vector<int>& at) {
    int n = 0;
    auto in = [](const std::vector<std::uint32_t>& v, std::uint32_t h) { return std::find(v.begin(), v.end(), h) != v.end(); };
    for (std::size_t i = 0; i < at.size(); ++i) {
        const SvGun& g = j.d.guns[i];
        if (at[i] < 0 || (!g.known && !g.kit)) continue;
        const SvInst& b = body[at[i]];
        if (!b.obj) continue;
        std::vector<std::uint32_t> off, on, mine;
        if (g.known == 1) mine = SvPartsFor(g.hash);
        for (std::uint32_t h : b.parts) {
            if (in(g.parts, h) || h == g.kit) continue;
            const bool kit = SvIsRare(h, g.hash) || SvKitOf(b, h);
            if (kit ? g.kit != 0 : g.known == 2 || (g.known == 1 && in(mine, h))) off.push_back(h);
        }
        if (g.kit && !SvIsRare(g.kit, g.hash) && !in(b.parts, g.kit)) on.push_back(g.kit);
        for (std::uint32_t h : g.parts) if (h != g.kit && !in(b.parts, h)) on.push_back(h);
        if (off.empty() && on.empty()) continue;
        const int a = SvBodyDo(b, 2, off), c = SvBodyDo(b, 1, on);
        n += static_cast<int>(off.size() + on.size());
        std::string t = "trainer: saves: ";
        char x[90]; std::snprintf(x, sizeof(x), "%08X at place %d: %d of %zu off, %d of %zu on;", g.hash, SvPl(b), a, off.size(), c, on.size()); t += x;
        for (std::uint32_t h : off) { std::snprintf(x, sizeof(x), " -%08X", h); t += x; }
        for (std::uint32_t h : on) { std::snprintf(x, sizeof(x), " +%08X", h); t += x; }
        Log(t);
    }
    return n;
}
void SvGunTick() {
    SvGunJob& j = svGun_;
    const std::uint64_t now = GetTickCount64();
    if (!j.stage || now < j.next) return;
    if (!Valid(ctx_.ped) || ctx_.inVehicle) { SvSay("LOADOUT STOPPED (STAY ON FOOT UNTIL IT IS DONE)"); j.stage = 0; return; }
    std::vector<SvInst> body;
    int inv = 0;
    SvBodyNow(body, inv);
    if (j.stage == 1) {
        if (now < j.until && std::any_of(j.gone.begin(), j.gone.end(), [&](const SvInst& g) { return std::any_of(body.begin(), body.end(), [&](const SvInst& b) { return b.own && !std::memcmp(b.guid, g.guid, 16); }); })) return;
        const std::vector<int> at = SvMatch(j, body, false);
        int asked = 0;
        for (std::size_t i = 0; i < at.size(); ++i) if (!SvHave(j, at, i)) { WswGive(j.d.guns[i].hash, 1); OgLend(j.d.guns[i].hash); ++asked; }
        j.stage = 2; j.until = now + 6000; j.tries = 0;
        if (asked) { svGunSwapAt_ = now + 700; j.next = now + 50; return; }
        svGunSwapAt_ = now;
    }
    if (j.stage == 2) {
        const std::vector<int> at = SvMatch(j, body, false);
        bool any = false;
        for (std::size_t i = 0; i < at.size(); ++i) {
            if (SvHave(j, at, i)) continue;
            any = true;
            if (now < svGunSwapAt_ || j.swaps[i] >= 2) continue;
            ++j.swaps[i]; OgLend(j.d.guns[i].hash); WswGive(j.d.guns[i].hash, 2);
            svGunSwapAt_ = now + 700;
        }
        if (any && now < j.until && now < svGunSwapAt_) return;
        if (!any && now < j.until) for (std::size_t i = 0; i < at.size(); ++i) if (!SvSettled(j, at, body, i)) return;
        for (std::size_t i = 0; i < at.size(); ++i) if (!SvSettled(j, at, body, i)) { char t[130]; std::snprintf(t, sizeof(t), "trainer: saves: %08X is not in the inventory yet (place %d)", j.d.guns[i].hash, at[i] < 0 ? -9 : SvPl(body[at[i]])); Log(t); }
        j.stage = 3; j.until = now + 3000; svGunSwapAt_ = 0;
    }
    if (j.stage == 3) {
        const std::vector<int> at = SvMatch(j, body, false);
        bool wait = false;
        for (std::size_t i = 0; i < at.size(); ++i) {
            const SvGun& g = j.d.guns[i];
            if (at[i] < 0 || !SvIsRare(g.kit, g.hash) || !body[at[i]].own || SvKitOf(body[at[i]], g.kit)) continue;
            wait = true;
            bool other = false;
            for (std::size_t q = 0; q < i; ++q) other |= at[q] >= 0 && j.d.guns[q].hash == g.hash && SvIsRare(j.d.guns[q].kit, g.hash) && j.asked[q] < 3 && !SvKitOf(body[at[q]], j.d.guns[q].kit);
            if (other || j.asked[i] >= 3 || now < svGunSwapAt_) continue;
            ++j.asked[i]; svGunSwapAt_ = now + 350;
            unsigned long long sz = 0; const int rc = vicat::GiveItem(vicat::TitleBase(&sz), g.kit, 1);
            char t[130]; std::snprintf(t, sizeof(t), "trainer: saves: unique %08X %s for %08X, try %d -> %d", g.kit, NameForHash(g.kit), g.hash, j.asked[i], rc); Log(t);
            break;
        }
        if (wait && now < j.until) return;
        bool change = false;
        for (std::size_t i = 0; i < at.size(); ++i) {
            const SvGun& g = j.d.guns[i];
            if (at[i] < 0) continue;
            const SvInst& b = body[at[i]];
            std::memcpy(j.id[i].data(), b.guid, 16);
            const SvKid* k = g.kit ? SvKitOf(b, g.kit) : nullptr;
            if (!k || k->worn) continue;
            change = true;
            if (SvIsRare(g.kit, g.hash)) for (const SvKid& o : b.kits) if (!SvIsRare(o.item, g.hash)) { SvWear(inv, o.guid, true); break; }
        }
        j.stage = change ? 4 : 6; j.tries = 0;
        if (change) { j.next = now + 150; return; }
    }
    const std::vector<int> at = SvMatch(j, body, true);
    if (j.stage == 4) {
        for (std::size_t i = 0; i < at.size(); ++i) {
            const SvKid* k = at[i] >= 0 && j.d.guns[i].kit ? SvKitOf(body[at[i]], j.d.guns[i].kit) : nullptr;
            if (!k) continue;
            SvWear(inv, k->guid, true);
            for (const SvKid& o : body[at[i]].kits) if (o.worn && std::memcmp(o.guid, k->guid, 16)) SvWear(inv, o.guid, false);
        }
        j.stage = 5; j.next = now + 200;
        return;
    }
    if (j.stage == 5) {
        bool off = false;
        for (std::size_t i = 0; i < at.size(); ++i) { const SvKid* k = at[i] >= 0 && j.d.guns[i].kit ? SvKitOf(body[at[i]], j.d.guns[i].kit) : nullptr; off |= k && !k->worn; }
        if (off && ++j.tries < 5) { j.stage = 4; return; }
        j.stage = 6; j.tries = 0;
    }
    const int n = SvGunFix(j, body, at);
    if (!j.tries) {
        j.parts = n;
        if (j.d.hand && WswCarried(j.d.hand) && SvInHand() != j.d.hand) WswEquip(j.d.hand);
    }
    if ((n || !j.tries) && j.tries < 3) { ++j.tries; j.next = now + 250; return; }
    int got = 0, uniq = 0, miss = 0, bare = 0;
    for (std::size_t i = 0; i < at.size(); ++i) {
        const SvGun& g = j.d.guns[i];
        char b[150];
        if (SvHave(j, at, i)) ++got; else { std::snprintf(b, sizeof(b), "trainer: saves: loadout: %08X never reached the body", g.hash); Log(b); continue; }
        if (at[i] < 0) continue;
        if (!body[at[i]].obj && SvReal(g.hash)) ++bare;
        if (!SvIsRare(g.kit, g.hash)) continue;
        const SvKid* k = SvKitOf(body[at[i]], g.kit);
        const bool seen = std::find(body[at[i]].parts.begin(), body[at[i]].parts.end(), g.kit) != body[at[i]].parts.end(), worn = k && k->worn;
        if (worn) ++uniq; else ++miss;
        std::snprintf(b, sizeof(b), "trainer: saves: unique %08X %s: on the gun %d, worn in the inventory %d", g.kit, NameForHash(g.kit), seen, worn); Log(b);
    }
    char t[150]; std::snprintf(t, sizeof(t), "trainer: saves: loadout done in %llu ms: %d extra guns taken away, %d parts changed, %d not staying, %d guns without a model", static_cast<unsigned long long>(now - j.from), j.taken, j.parts, n, bare); Log(t);
    SvSay(SvUp(j.name) + ": " + std::to_string(got) + " OF " + std::to_string(j.d.guns.size()) + " WEAPONS" + (uniq ? ", " + std::to_string(uniq) + " UNIQUE" : "") + (miss ? ", " + std::to_string(miss) + " UNIQUE(S) DID NOT GO ON" : "") +
          (j.taken ? ", " + std::to_string(j.taken) + " EXTRA TAKEN AWAY" : ""), 6000);
    j.stage = 0;
}
static bool SvKeep(const Feature& f) {
    if (f.blocked || f.kind == Kind::Action) return false;
    const std::string& s = f.id;
    auto is = [&](std::initializer_list<const char*> l) { for (const char* k : l) if (s == k) return true; return false; };
    if (f.kind == Kind::Toggle) {
        for (const char* p : {"phone.", "shop.", "cz.", "veh.door", "leo17.", "leo16.", "obj.", "body.", "fx.", "mny.anim", "guard."}) if (s.rfind(p, 0) == 0) return false;
        return !is({"mech.anywhere", "mech.offparts", "mech.allparts", "story.skipto", "w8.tornado", "w8.portal", "world.pause", "tp.noclip", "leo.freecam", "leo.hidehud", "leo.freehide", "leo.superman", "player.freeze", "player.autowalk",
                    "player.nocollision", "veh.handbrake", "veh.burnout", "veh.alarm", "leo.vfreeze", "mny.lock", "mny.siren", "mny.morphnpc", "weapon.fitvariant", "mny.neon",
                    "leo.indl", "leo.indr", "veh.hazards", "veh.interiorlight"});
    }
    if (s.rfind("sky.", 0) == 0) return true;
    if (s.rfind("w8.", 0) == 0) return s != "w8.vsize";
    if (is({"auto.speed", "esp.colpolice", "esp.colenemy", "esp.colplayer", "esp.fill"})) return true;
    return is({"player.maxhealth", "player.regen", "player.maxwanted", "player.alpha", "player.moverate", "player.vprun", "mny.scale", "mny.height", "mny.walk", "leo.flyspeed", "tp.flyspeed", "tp.flyrun", "tp.flylift",
               "veh.boostkmh", "veh.nitropower", "veh.hornpower", "veh.jumppower", "veh.accel", "veh.brakes", "veh.power", "veh.toppower", "veh.maxkmh", "veh.steerbias", "mny.grip", "mny.vgravity", "mny.lights", "mny.neoncol",
               "leo.rainbowspeed", "leo10.lift", "mny.dmgmult", "weapon.impact", "weapon.ammosize", "weapon.rapidspeed", "world.streetpos",
               "leo11.power", "leo11.reach", "world.traffic", "world.peds", "world.vpslowmo", "time.scale", "time.dayspeed", "time.hour", "time.minute", "weather.type",
               "mny.weatherint", "mny.seastate", "sea.level", "sea.speed", "mny.gravity", "leo.waves", "leo9.esprange", "leo9.espmax", "leo9.espsnap", "radar.pulse", "esp.hlcolour", "esp.hlstyle", "radar.outlinewho", "leo9.cross",
               "leo9.crosscol", "misc.camshake", "misc.tcstrength", "leo8.tunit", "leo8.pedgodwho", "leo.freespeed", "leo.freefov", "leo.freeturn", "spawn.distance", "tp.step"});
}
static double SvNum(const Feature& f) { return f.kind == Kind::Toggle ? f.on : f.kind == Kind::Float ? static_cast<double>(f.f) : static_cast<double>(f.i); }
std::unordered_map<std::string, double> svStart_;
static constexpr const char* kSvAutoName = "Auto save";
bool svAutoSave_ = true, svAutoHold_ = false;
std::uint64_t svAutoNext_ = 0, svMarkUntil_ = 0;
std::string svAutoLast_;
void SvSetData(SvData& d, int& on, bool all) {
    for (const Feature& f : features_) {
        if (!SvKeep(f) || (all && (f.id == "time.hour" || f.id == "time.minute"))) continue;
        SvVal v; v.id = f.id; v.num = all ? DvGeneral(f) : SvNum(f);
        v.kind = f.kind == Kind::Toggle ? 't' : f.kind == Kind::Float ? 'f' : f.kind == Kind::Int ? 'i' : 'c';
        if (v.kind != 't') { auto it = svStart_.find(f.id); if (it != svStart_.end() && std::fabs(it->second - v.num) < 1e-4) continue; }
        if (v.kind == 'c' && f.i >= 0 && f.i < static_cast<int>(f.options.size())) v.text = f.options[static_cast<std::size_t>(f.i)];
        on += v.kind == 't' && f.on;
        d.vals.push_back(v);
    }
}
static std::string SvSetText(const SvData& d) {
    std::string o;
    char b[160];
    for (const SvVal& v : d.vals) { std::snprintf(b, sizeof(b), "%c %s %.6g ", v.kind, v.id.c_str(), v.num); o += b; o += v.text + "\n"; }
    return o;
}
void SvAutoTick(std::uint64_t now) {
    if (svMarkUntil_ && now > svMarkUntil_ && svQueue_.empty()) svMarkUntil_ = 0, DeleteFileA((SvRoot() + "loading.txt").c_str());
    if (!svAutoSave_ || !svAutoDone_ || !svQueue_.empty() || !offJobs_.empty() || now < svAutoNext_) return;
    svAutoNext_ = now + 3000;
    SvData d;
    int on = 0;
    SvSetData(d, on, true);
    const std::string text = SvSetText(d);
    if (svAutoHold_) { svAutoHold_ = false, svAutoLast_ = text; return; }
    if (text == svAutoLast_) return;
    const std::string file = SvFile(SV_SET, kSvAutoName);
    if (!SvPut(file, "vyne 1\n" + text + "end\n")) { svAutoNext_ = now + 60000; SvSay("COULD NOT SAVE YOUR SETTINGS, IS THE FOLDER WRITE PROTECTED?"); return; }
    svAutoLast_ = text;
    if (!SvHas(SV_SET, kSvAutoName)) SvList(), ++listVersion;
}
void SvAutoStart(std::uint64_t now) {
    const std::string mark = SvRoot() + "loading.txt", file = SvFile(SV_SET, kSvAutoName);
    if (!SvHas(SV_SET, kSvAutoName)) return;
    if (GetFileAttributesA(mark.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileA(mark.c_str());
        CopyFileA(file.c_str(), SvFile(SV_SET, "Auto save (not loaded)").c_str(), FALSE);
        svAutoHold_ = true;
        SvList(), ++listVersion;
        SvSay("THE GAME STOPPED WHILE LOADING YOUR SETTINGS LAST TIME, SO THEY ARE NOT LOADED NOW. THEY ARE IN MISC > SAVE & LOAD", 12000);
        return;
    }
    SvPut(mark, "1\n");
    svMarkUntil_ = now + 20000, svAutoHold_ = true;
    SvSetLoad(kSvAutoName);
}
void SvAutoSwitch() {
    const std::string r = SvRoot();
    if (r.empty() || !SvPut(r + "autosave.txt", svAutoSave_ ? "1\n" : "0\n")) { SvSay("COULD NOT WRITE THE FILE"); return; }
    svAutoLast_.clear(), svAutoNext_ = 0;
    SvSay(svAutoSave_ ? "YOUR SETTINGS NOW SAVE BY THEMSELVES AND COME BACK WHEN YOU START THE GAME" : "SETTINGS NO LONGER SAVE BY THEMSELVES");
}
void PrefSave() {
    char b[200];
    std::snprintf(b, sizeof(b), "notify %d\ncoords %d\nsun %d\nexperimental %d\ninterval %d\n", settings.notify, settings.showCoords, settings.showLighting, settings.allowExperimental, settings.reapplyMs);
    const std::string r = SvRoot();
    if (r.empty() || !SvPut(r + "menu.txt", b)) SvSay("COULD NOT WRITE THE FILE");
}
void PrefLoad() {
    const std::string r = SvRoot();
    char k[32] = {};
    int v = 0;
    if (FILE* f = r.empty() ? nullptr : std::fopen((r + "autosave.txt").c_str(), "rb")) { if (std::fscanf(f, "%d", &v) == 1) svAutoSave_ = v != 0; std::fclose(f); }
    if (FILE* f = r.empty() ? nullptr : std::fopen((r + "menu.txt").c_str(), "rb")) {
        while (std::fscanf(f, "%31s %d", k, &v) == 2) {
            const std::string s = k;
            if (s == "notify") settings.notify = std::clamp(v, 0, 2);
            else if (s == "coords") settings.showCoords = v != 0;
            else if (s == "sun") settings.showLighting = v != 0;
            else if (s == "experimental") settings.allowExperimental = v != 0;
            else if (s == "interval") settings.reapplyMs = std::clamp(v, 100, 5000);
        }
        std::fclose(f);
    }
}
void SvSetSave(const std::string& name) {
    SvData d;
    int on = 0;
    SvSetData(d, on, false);
    SvSay(SvWrite(SV_SET, name, d) ? "SAVED " + SvUp(name) + ": " + std::to_string(on) + " THINGS SWITCHED ON" : std::string("COULD NOT WRITE THE FILE"));
}
std::vector<SvVal> svQueue_;
std::size_t svQAt_ = 0; int svQDone_ = 0, svQMiss_ = 0; std::string svQName_;
void SvSetLoad(const std::string& name) {
    SvData d;
    if (!SvRead(SV_SET, name, d)) { SvSay("THOSE SETTINGS COULD NOT BE READ"); return; }
    for (const auto& [id, val] : svStart_) {
        const Feature* f = Find(id);
        if (f && f->kind != Kind::Toggle && std::none_of(d.vals.begin(), d.vals.end(), [&](const SvVal& v) { return v.id == id; })) { SvVal v; v.id = id; v.num = val; v.kind = 'd'; d.vals.push_back(v); }
    }
    auto rank = [](const SvVal& v) { return v.kind != 't' ? 1 : v.num != 0 ? 2 : 0; };
    std::stable_sort(d.vals.begin(), d.vals.end(), [&](const SvVal& a, const SvVal& b) { return rank(a) < rank(b); });
    svQueue_ = std::move(d.vals); svQAt_ = 0; svQDone_ = svQMiss_ = 0; svQName_ = name;
}
void SvSetTick() {
    if (svQueue_.empty()) return;
    for (int n = 0; n < 2 && svQAt_ < svQueue_.size();) {
        const SvVal v = svQueue_[svQAt_++];
        Feature* f = Find(v.id);
        if (!f || !SvKeep(*f)) { ++svQMiss_; continue; }
        if ((f->kind == Kind::Toggle) != (v.kind == 't')) continue;
        double want = v.num;
        if (f->kind == Kind::Choice) {
            if (!v.text.empty()) { const auto it = std::find(f->options.begin(), f->options.end(), v.text); if (it == f->options.end()) { ++svQMiss_; continue; } want = static_cast<double>(it - f->options.begin()); }
            if (want < 0 || want >= static_cast<double>(f->options.size())) continue;
        } else if (f->kind == Kind::Int) want = std::clamp(want, static_cast<double>(f->imin), static_cast<double>(f->imax));
        else if (f->kind == Kind::Float) want = std::clamp(want, static_cast<double>(f->fmin), static_cast<double>(f->fmax));
        if (std::fabs(SvNum(*f) - want) < 1e-4) continue;
        if (f->kind == Kind::Toggle) f->on = want != 0; else if (f->kind == Kind::Float) f->f = static_cast<float>(want); else f->i = static_cast<int>(want);
        Log("trainer: saves: setting " + f->id + " -> " + std::to_string(want));
        if (Activate(*f)) ++svQDone_; else ++svQMiss_;
        ++n;
    }
    if (svQAt_ < svQueue_.size()) return;
    svQueue_.clear();
    SvSay("LOADED " + SvUp(svQName_) + ": " + std::to_string(svQDone_) + " THINGS CHANGED" + (svQMiss_ ? ", " + std::to_string(svQMiss_) + " NOT POSSIBLE NOW" : ""), 5000);
}
void SvAutoSet(const std::string& n) {
    svAuto_ = SvUp(svAuto_) == SvUp(n) ? "" : n;
    const std::string r = SvRoot();
    const bool ok = !r.empty() && SvPut(r + "autoload.txt", svAuto_ + "\n");
    SvSay(!ok ? "COULD NOT WRITE THE FILE" : svAuto_.empty() ? "NOTHING LOADS BY ITSELF ANY MORE" : SvUp(n) + " NOW LOADS EVERY TIME YOU START THE GAME");
    ++listVersion;
}
void SavesTick() {
    if (svStart_.empty()) for (const Feature& f : features_) if (SvKeep(f)) svStart_[f.id] = SvNum(f);
    if (!svListed_) { SvList(); ++listVersion; }
    if (!svAutoRead_) {
        svAutoRead_ = true;
        PrefLoad();
        const std::string r = SvRoot();
        if (FILE* f = r.empty() ? nullptr : std::fopen((r + "autoload.txt").c_str(), "rb")) { char b[128] = {}; if (std::fgets(b, sizeof(b), f)) svAuto_ = SvClean(b); std::fclose(f); }
        ++listVersion;
    }
    if (!svAutoDone_) {
        const std::uint64_t now = GetTickCount64();
        if (!svAutoAt_) svAutoAt_ = now + 15000;
        else if (now >= svAutoAt_) { svAutoDone_ = true; if (!svAuto_.empty() && SvHas(SV_SET, svAuto_)) SvSetLoad(svAuto_); else if (svAutoSave_) SvAutoStart(now); }
    }
    SvCarTick(); SvGunTick(); SvSetTick(); SvAutoTick(GetTickCount64());
}
void SvBodySave(const std::string& name) {
    SvData d;
    for (const ShapeCtl& k : kShape) if (const Feature* f = Find(k.id); f && std::fabs(f->f) > 1e-4f) { SvVal v; v.id = k.id, v.kind = 'f', v.num = f->f; d.vals.push_back(v); }
    if (d.vals.empty()) { SvSay("EVERY BODY SLIDER IS AT 0, NOTHING TO SAVE"); return; }
    SvSay(SvWrite(SV_BODY, name, d) ? "SAVED " + SvUp(name) : std::string("COULD NOT WRITE THE FILE"));
}
void SvBodyLoad(const std::string& name) {
    SvData d;
    if (!SvRead(SV_BODY, name, d)) { SvSay("THAT BODY SHAPE COULD NOT BE READ"); return; }
    for (const char* id : {"shape.fat", "shape.muscle"}) if (Feature* f = Find(id)) f->f = 0.0f;
    for (const ShapeCtl& k : kShape) {
        Feature* f = Find(k.id);
        if (!f) continue;
        const auto it = std::find_if(d.vals.begin(), d.vals.end(), [&](const SvVal& v) { return v.id == k.id; });
        f->f = it == d.vals.end() ? 0.0f : std::clamp(static_cast<float>(it->num), f->fmin, f->fmax);
    }
    ShapeApply(false);
    SvSay("LOADED " + SvUp(name));
}
int svAskKind_ = 0; std::string svAskOld_;
std::string svSure_; std::uint64_t svSureUntil_ = 0;
bool SvSure(const std::string& what, const char* text) {
    if (svSure_ == what && GetTickCount64() < svSureUntil_) { svSure_.clear(); return true; }
    svSure_ = what; svSureUntil_ = GetTickCount64() + 5000;
    flash_ = svLast_ = text, flashUntil_ = svSureUntil_; Log(std::string("trainer: saves: ") + text);
    return false;
}
void SvAsk(int k, const std::string& old) { svAskKind_ = k; svAskOld_ = old; SearchStart("@text:mny.svname"); }
void SvNew(int k, const std::string& typed) {
    if (k == SV_CAR) { SvData d; if (!SvCarNow(d)) return; const std::string n = SvFree(k, typed.empty() ? d.title : typed); SvSay(SvWrite(k, n, d) ? "SAVED " + SvUp(n) : std::string("COULD NOT WRITE THE FILE")); }
    else if (k == SV_GUN) SvGunSave(SvFree(k, typed.empty() ? "Loadout" : typed));
    else if (k == SV_BODY) SvBodySave(SvFree(k, typed.empty() ? "Body" : typed));
    else SvSetSave(SvFree(k, typed.empty() ? "My settings" : typed));
}
void SvNamed(const std::string& text) {
    const std::string t = SvClean(text);
    if (t.empty()) { SvSay("NO NAME TYPED, NOTHING DONE"); return; }
    if (svAskOld_.empty()) { SvNew(svAskKind_, t); return; }
    const std::string n = SvFree(svAskKind_, t);
    const bool ok = MoveFileExA(SvFile(svAskKind_, svAskOld_).c_str(), SvFile(svAskKind_, n).c_str(), 0) != 0;
    if (ok && svAskKind_ == SV_SET && SvUp(svAuto_) == SvUp(svAskOld_)) { svAuto_.clear(); SvAutoSet(n); }
    SvSay(ok ? "NOW CALLED " + SvUp(n) : std::string("COULD NOT RENAME IT"));
    SvList(); ++listVersion;
}
void SvPage(shvi::ui::Menu& menu, shvi::ui::Page& pg, int k) {
    static const char* const now[] = {"Save the car I'm in", "Save the weapons I carry", "Save what I have on now", "Save my body shape"};
    static const char* const hint[] = {"Every part, paint, wheel, stance and livery on it, and the plate", "Every weapon on you with its unique look and every part, at once", "Every switch and slider you changed in this menu", "Every slider on the Body shape page"};
    pg.Button(now[k], [this, k] { SvNew(k, ""); }).Hint(std::string(hint[k]) + ". The name is made for you");
    pg.Button("Save with a name I type", [this, k] { SvAsk(k, ""); }).Hint("Type a name, then Enter");
    if (!svLast_.empty()) pg.Button(svLast_, [] {}).Dim(true).Hint("What the last save or load did");
    pg.Section(svNames_[k].empty() ? "Nothing saved yet" : "Saved");
    for (const std::string& n : svNames_[k]) {
        shvi::ui::Page& s = menu.AddPage(n);
        const bool aut = k == SV_SET && SvUp(svAuto_) == SvUp(n);
        pg.Submenu(aut ? n + "  [at start]" : n, s).Hint("Load, save over, rename or delete").Id(k == SV_BODY ? std::string() : PkSave(k, n));
        if (k == SV_CAR) {
            s.Button("Spawn this car", [this, n] { SvCarPut(n, true); }).Hint("Brings the car and puts every saved part on it").Id(PkSave(SV_CAR, n));
            s.Button("Put this setup on the car I'm in", [this, n] { SvCarPut(n, false); }).Hint("Only when you are in the same kind of car");
        } else if (k == SV_GUN) s.Button("Get this loadout", [this, n] { SvGunLoad(n); }).Hint("You get exactly these guns: any other gun on you is taken away. Your guns now are kept as 'Before last load'").Id(PkSave(SV_GUN, n));
        else if (k == SV_BODY) s.Button("Use this body shape", [this, n] { SvBodyLoad(n); }).Hint("Sets every slider of the Body shape page to how it was in this save");
        else {
            s.Button("Load these settings", [this, n] { SvSetLoad(n); }).Hint("Switches everything to how it was in this save").Id(PkSave(SV_SET, n));
            s.Button(aut ? "Load at every start: ON" : "Load at every start: OFF", [this, n] { SvAutoSet(n); }).Hint("Loads by itself about 15 seconds after you are in the game");
        }
        s.Button("Save over this one", [this, n, k] {
            if (!SvSure("o" + std::to_string(k) + n, "PRESS AGAIN TO SAVE OVER IT")) return;
            if (k == SV_CAR) { SvData d; if (SvCarNow(d)) SvSay(SvWrite(k, n, d) ? "SAVED " + SvUp(n) : std::string("COULD NOT WRITE THE FILE")); }
            else if (k == SV_GUN) SvGunSave(n); else if (k == SV_BODY) SvBodySave(n); else SvSetSave(n);
        }).Hint("Replaces it with what you have now. Press twice");
        s.Button("Rename", [this, n, k] { SvAsk(k, n); });
        s.Button("Delete", [this, n, k] {
            if (!SvSure("d" + std::to_string(k) + n, "PRESS AGAIN TO DELETE IT")) return;
            const bool ok = DeleteFileA(SvFile(k, n).c_str()) != 0;
            if (ok && k == SV_SET && SvUp(svAuto_) == SvUp(n)) SvAutoSet(n);
            SvSay(ok ? "DELETED " + SvUp(n) : std::string("COULD NOT DELETE IT"));
            SvList(); ++listVersion;
        }).Hint("Press twice");
        if (!svLast_.empty()) s.Button(svLast_, [] {}).Dim(true).Hint("What the last save or load did");
    }
}
