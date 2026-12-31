std::vector<char> olSee_, olGot_;
bool hlSaid_ = false;
static bool OlRead(void* d, unsigned long long s, std::size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(s), d, n, &got) && got == n;
}
std::vector<pedmesh::WorldVert> olWorld_;
void OlBones(const Ref& r, const Vec3& at, unsigned colour) {
    static constexpr int kId[] = {21030, 14283, 56200, 37873, 53675, 34606, 46065, 54187, 22798, 65478, 55120, 45454, 6884, 43312, 33646};
    float p[15][3]; bool ok = true;
    for (int i = 0; i < 15 && ok; ++i) {
        const int b = A::GET_PED_BONE_INDEX(r, kId[i]);
        if (b <= 0) { ok = false; break; }
        const Vec3 q = A::GET_WORLD_POSITION_OF_ENTITY_BONE(r, b);
        p[i][0] = q.x, p[i][1] = q.y, p[i][2] = q.z;
        ok = std::fabs(q.x - at.x) < 2.5f && std::fabs(q.y - at.y) < 2.5f && std::fabs(q.z - at.z) < 2.5f;
        }
    if (!ok) return;
    static constexpr struct { int a, b; float w; } kBar[] = {{0, 0, 0.13f}, {0, 1, 0.07f}, {1, 2, 0.17f}, {1, 3, 0.09f}, {1, 6, 0.09f}, {3, 4, 0.065f}, {4, 5, 0.055f}, {6, 7, 0.065f}, {7, 8, 0.055f}, {2, 9, 0.12f}, {2, 12, 0.12f}, {9, 10, 0.095f}, {10, 11, 0.07f}, {12, 13, 0.095f}, {13, 14, 0.07f}};
    for (const auto& k : kBar) pedmesh::Tube(p[k.a], p[k.b], k.w, colour, olWorld_);
}
void OutlineTick() {
    const Feature* f = Find("radar.outline");
    const bool all = f && f->on, lockOn = Valid(olLock_) && A::DOES_ENTITY_EXIST(olLock_);
    if ((!all && !lockOn) || !Valid(ctx_.ped)) { olPeds_.clear(); olSee_.clear(); olGot_.clear(); olWorld_.clear(); return; }
    const unsigned long long now = GetTickCount64();
    const Feature* rf = Find("leo9.esprange"); const Feature* who = Find("radar.outlinewho"); const Feature* show = Find("radar.pulse");
    const Feature* col = Find("esp.hlcolour");
    const float range = rf ? static_cast<float>(std::max(20, rf->i)) : 60.0f;
    const int when = show ? show->i : 0;
    if (now >= olListAt_) {
        olListAt_ = now + 250;
        pedmesh::SetReader(&OlRead);
        olPeds_.clear(); olSee_.clear(); olGot_.clear();
        const Vec3 me = A::GET_ENTITY_COORDS(ctx_.ped, true);
        const auto add = [&](const Ref& r) {
            const Vec3 p = A::GET_ENTITY_COORDS(r, true);
            const float dx = p.x - me.x, dy = p.y - me.y, dz = p.z - me.z;
            const int kind = EspKind(r);
            if (who && who->i == 1 && kind == 0 && !(lockOn && Same(r, olLock_))) return;
            olPeds_.push_back({r, std::sqrt(dx * dx + dy * dy + dz * dz), kind});
        };
        if (all) for (const Ref& r : Nearby(ctx_, SHVI_ENTITY_PED, range, false)) if (Valid(r) && !Same(r, ctx_.ped) && !A::IS_ENTITY_DEAD(r)) add(r);
        if (lockOn && std::none_of(olPeds_.begin(), olPeds_.end(), [&](const OlPed& o) { return Same(o.r, olLock_); })) add(olLock_);
        std::sort(olPeds_.begin(), olPeds_.end(), [](const OlPed& a, const OlPed& b) { return a.dist < b.dist; });
        if (olPeds_.size() > 24) olPeds_.resize(24);
        int full = 0, light = 0;
        for (const OlPed& o : olPeds_) {
            olSee_.push_back(when == 0 || A::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(ctx_.ped, o.r, true, false));
            void* e = shvi::entity_ptr(o.r); void* s = e ? posesync::SkeletonOf(e) : nullptr;
            const bool person = A::IS_PED_HUMAN(o.r);
            const int got = !s ? 0 : person ? pedmesh::Prepare(reinterpret_cast<unsigned long long>(e), reinterpret_cast<unsigned long long>(s)) : pedmesh::PrepareAnimal(reinterpret_cast<unsigned long long>(e), reinterpret_cast<unsigned long long>(s));
            olGot_.push_back(static_cast<char>(got)); full += got == 2; light += got == 1;
        }
        static std::uint64_t sayAt = 0;
        if (!olPeds_.empty() && now > sayAt) {
            sayAt = now + (hlSaid_ ? 60000 : 3000); hlSaid_ = true;
            const pedmesh::Stats st = pedmesh::Now();
            char b[190]; std::snprintf(b, sizeof(b), "trainer: esp: %zu people: %d by what they wear, %d by the far-away body, %d models read, %d waiting, %d not readable, engine %s, %zu triangles, %.2f ms",
                                       olPeds_.size(), full, light, st.models, st.waiting, st.failed, WorldThere() ? "ok" : "HAS NO SMOOTH DRAWING", olWorld_.size() / 3, olMs_); Log(b);
        }
    }
    olWorld_.clear();
    if (!olPeds_.empty()) WorldNeeds();
    if (olPeds_.empty() || !WorldThere()) return;
    LARGE_INTEGER t0, t1, hz; QueryPerformanceCounter(&t0);
    static constexpr const char* kKindCol[4] = {nullptr, "esp.colpolice", "esp.colenemy", "esp.colplayer"};
    const int most = static_cast<int>(std::size(kGlowCol)) - 1, plain = std::clamp(col ? col->i : 0, 0, most);
    int own[4] = {plain, plain, plain, plain};
    for (int k = 1; k < 4; ++k) if (const Feature* q = Find(kKindCol[k]); q && q->i > 0) own[k] = std::min(q->i - 1, most);
    for (std::size_t n = std::min(olPeds_.size(), olGot_.size()); n-- > 0;) {
        const OlPed& o = olPeds_[n];
        if ((when == 1 && !olSee_[n]) || (when == 2 && olSee_[n]) || !A::DOES_ENTITY_EXIST(o.r)) continue;
        const std::uint32_t rgb = kGlowCol[own[o.kind & 3]].rgb, colour = rgb >> 16 | (rgb & 0xFF00u) | (rgb & 0xFFu) << 16;
        void* e = shvi::entity_ptr(o.r); void* s = e ? posesync::SkeletonOf(e) : nullptr;
        const Vec3 at = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(o.r, V(0, 0, 0));
        if (olGot_[n] && s) {
        float m[12];
            for (int a = 0; a < 3; ++a) {
                const Vec3 q = A::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(o.r, V(a == 0 ? 8.0f : 0.0f, a == 1 ? 8.0f : 0.0f, a == 2 ? 8.0f : 0.0f));
                m[a * 3] = (q.x - at.x) / 8, m[a * 3 + 1] = (q.y - at.y) / 8, m[a * 3 + 2] = (q.z - at.z) / 8;
        }
        m[9] = at.x, m[10] = at.y, m[11] = at.z;
            if (pedmesh::AddWorld(reinterpret_cast<unsigned long long>(e), reinterpret_cast<unsigned long long>(s), m, o.dist, colour, olWorld_)) continue;
    }
        OlBones(o.r, at, colour);
    }
    QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&hz);
    olMs_ = olMs_ * 0.95 + 0.05 * 1000.0 * static_cast<double>(t1.QuadPart - t0.QuadPart) / static_cast<double>(hz.QuadPart);
}
double olMs_ = 0;
int EspKind(const Ref& r) {
    if (A::IS_PED_A_PLAYER(r)) return 3;
    if (A::IS_PED_IN_COMBAT(r, ctx_.ped)) return 2;
    const char* nm = PedName(ModelOf(r)); const std::string n = nm ? nm : "";
    for (const char* k : {"cop", "sheriff", "police", "swat", "trooper"}) if (n.find(k) != std::string::npos) return 1;
    return 0;
}
static std::string EspName(const char* model, int kind) {
    if (kind == 3) return "Player";
    const std::string n = model ? model : "";
    const auto has = [&](const char* p) { return n.rfind(p, 0) == 0; };
    if (!has("player_") && !has("cs_") && !has("csb_") && !has("ig_")) {
        if (kind == 1) return "Police";
        if (has("g_")) return "Gang member";
        if (has("s_")) return "Worker";
        return kind == 2 ? "Hostile" : "Civilian";
    }
    std::string out; std::size_t at = n.find('_') + 1;
    while (at < n.size()) {
        std::size_t e = n.find('_', at); if (e == std::string::npos) e = n.size();
        std::string w = n.substr(at, e - at); at = e + 1;
        if (w.empty() || w.find_first_not_of("0123456789") == std::string::npos) continue;
        w[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
        out += (out.empty() ? "" : " ") + w;
    }
    return out.empty() ? "Character" : out;
}
