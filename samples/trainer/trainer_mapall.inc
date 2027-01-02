static constexpr std::uint32_t kMapSecret = 0x5E4465CBu, kMapHiddenMod = 0xB946AEF0u, kMapTips = 0x98448C8Du, kMapLandmark = 0xBFBB2F30u, kMapPlain = 0xC8A4C90Eu;
struct MapMark { std::uint32_t style, icon, name; Vec3 at; };
struct MapPool { unsigned long long data = 0, gens = 0; std::uint32_t stride = 0, count = 0, mask = 0; };
std::vector<MapMark> maTodo_;
std::vector<std::uint32_t> maOurs_;
std::vector<std::pair<std::uint32_t, std::uint32_t>> maPlain_;
std::size_t maNext_ = 0;
std::uint64_t maLook_ = 0;
bool maOn_ = false, maSay_ = false;

static bool MapPoolRead(MapPool& p) {
    const unsigned long long base = reinterpret_cast<unsigned long long>(mny::Base());
    unsigned long long at = 0;
    struct { unsigned long long data; std::uint32_t stride, count; } h{};
    if (!base || !vicat::QuietRead(&at, base + 0x7BC6828u, 8) || !mny::Ok(at) || !vicat::QuietRead(&h, at, 16) || !vicat::QuietRead(&p.gens, at + 0x28, 8) || !vicat::QuietRead(&p.mask, at + 0x30, 4)) return false;
    p.data = h.data, p.stride = h.stride, p.count = h.count;
    return mny::Ok(p.data) && mny::Ok(p.gens) && p.stride == 336 && p.count && p.count <= 8192 && p.mask;
}
static bool MapAlive(const MapPool& p, std::uint32_t blip) {
    std::uint32_t g = 0;
    const std::uint32_t i = blip >> 8;
    return i < p.count && vicat::QuietRead(&g, p.gens + 4ull * i, 4) && !(p.mask & ~g) && ((g >> 24) & 0x7Fu) == (blip & 0x7Fu);
}
std::uint32_t MapAdd(const MapMark& m) {
    const std::uint32_t b = static_cast<std::uint32_t>(RawNative("BLIP_ADD_FOR_COORDS", {m.style, PackXY(m.at), shvi_f2u(m.at.z)})[0]);
    if (!b) return 0;
    if (m.icon) RawNative("SET_BLIP_SPRITE", {b, m.icon, 1});
    if (m.name && exists_("_BLIP_SET_TEXT_BY_HASH")) RawNative("_BLIP_SET_TEXT_BY_HASH", {b, m.name});
    return b;
}
static void MapDrop(std::uint32_t blip) {
    alignas(16) std::uint32_t b[4] = {blip, 0, 0, 0};
    RawNative("REMOVE_BLIP", {reinterpret_cast<std::uint64_t>(&b[0])});
}
bool MapGather() {
    MapPool p;
    if (!MapPoolRead(p)) return false;
    maTodo_.clear(), maNext_ = 0;
    std::vector<std::pair<Vec3, std::uint32_t>> have;
    std::vector<unsigned char> row(p.stride);
    std::vector<std::uint32_t> gen(p.count);
    if (!vicat::QuietRead(gen.data(), p.gens, gen.size() * 4)) return false;
    int plain = 0;
    for (std::uint32_t i = 0; i < p.count; ++i) {
        if (p.mask & ~gen[i] || !vicat::QuietRead(row.data(), p.data + static_cast<unsigned long long>(i) * p.stride, row.size())) continue;
        const auto u = [&](std::size_t o) { std::uint32_t v = 0; std::memcpy(&v, row.data() + o, 4); return v; };
        unsigned long long list = 0;
        std::memcpy(&list, row.data() + 0x48, 8);
        std::uint32_t mod[16]{};
        const std::uint32_t n = u(0x44), style = u(0x88), blip = (i << 8) | ((gen[i] >> 24) & 0x7Fu);
        bool secret = false, hidden = false;
        if (n && n <= 64 && mny::Ok(list) && vicat::QuietRead(mod, list, (std::min)(n, 16u) * 4)) for (const std::uint32_t x : mod) secret |= x == kMapSecret, hidden |= x == kMapHiddenMod;
        if (secret && style != kMapTips && exists_("BLIP_REMOVE_MODIFIER")) RawNative("BLIP_REMOVE_MODIFIER", {blip, kMapSecret}), maPlain_.push_back({blip, style}), ++plain;
        float at[3]{};
        std::memcpy(at, row.data() + 0xD0, 12);
        if (!hidden && std::isfinite(at[0] + at[1] + at[2])) have.push_back({V(at[0], at[1], at[2]), u(0x100)});
    }
    const auto there = [&](const Vec3& at, std::uint32_t icon, float any) {
        for (const auto& h : have) { const float x = h.first.x - at.x, y = h.first.y - at.y, d = x * x + y * y; if (d < any * any || (h.second == icon && d < 60.0f * 60.0f)) return true; }
        return false;
    };
    const unsigned long long base = reinterpret_cast<unsigned long long>(mny::Base());
    std::uint32_t groups = 0;
    unsigned long long tab = 0;
    int places = 0;
    if (vicat::QuietRead(&groups, base + 0x9E25070u, 4) && vicat::QuietRead(&tab, base + 0x9E25078u, 8) && groups && groups <= 4096 && !(groups & (groups - 1)) && mny::Ok(tab)) {
        std::vector<unsigned char> g(3344);
        for (std::uint32_t i = 0; i < groups; ++i) {
            if (!vicat::QuietRead(g.data(), tab + 3344ull * i, g.size())) continue;
            for (int k = 0; k < 16; ++k) {
                if (g[static_cast<std::size_t>(k)] & 0x80) continue;
                const unsigned char* e = g.data() + 16 + 208 * k;
                std::uint32_t id = 0, slots = 0, kind = 0, name = 0;
                unsigned long long def = 0, type = 0, slot = 0;
                std::memcpy(&id, e, 4), std::memcpy(&def, e + 8, 8), std::memcpy(&type, e + 16, 8), std::memcpy(&slots, e + 0x54, 4), std::memcpy(&slot, e + 0x58, 8);
                struct { std::uint32_t id; unsigned char a[40]; std::uint32_t n; unsigned long long at; } d{};
                static_assert(sizeof(d) == 56);
                if (!mny::Ok(def) || !mny::Ok(type) || !vicat::QuietRead(&d, def, sizeof(d)) || d.id != id || !vicat::QuietRead(&kind, type, 4)) continue;
                std::uint32_t count = 0;
                std::memcpy(&count, reinterpret_cast<const unsigned char*>(&d) + 44, 4);
                float at[3]{};
                const auto* m = std::lower_bound(std::begin(kMapKinds), std::end(kMapKinds), kind, [](const MapKind& a, std::uint32_t t) { return a.type < t; });
                if (m == std::end(kMapKinds) || m->type != kind || !count || count > 64 || !mny::Ok(d.at) || !vicat::QuietRead(at, d.at, 12)) continue;
                const Vec3 w = V(at[0], at[1], at[2]);
                if (!std::isfinite(w.x + w.y + w.z) || (std::fabs(w.x) < 1.0f && std::fabs(w.y) < 1.0f) || std::fabs(w.x) > 12000.0f || std::fabs(w.y) > 12000.0f) continue;
                ++places;
                if (slots && slots <= 64 && mny::Ok(slot)) vicat::QuietRead(&name, slot + 56, 4);
                if (there(w, m->icon, 4.0f)) continue;
                maTodo_.push_back({m->style, m->icon, name ? name : m->name, w});
                have.push_back({w, m->icon});
            }
        }
    }
    static_assert(std::size(kPlaceNames) == std::size(menyoo_names::kPlaces));
    for (std::size_t i = 0; i < std::size(kPlaceNames); ++i) {
        const auto& e = menyoo_names::kPlaces[i];
        if (kPlaceNames[i] && !there(V(e.x, e.y, e.z), kMapLandmark, 40.0f)) maTodo_.push_back({kMapPlain, kMapLandmark, kPlaceNames[i], V(e.x, e.y, e.z)});
    }
    const std::size_t room = have.size() < 2400 ? 2400 - have.size() : 0;
    if (maTodo_.size() > room) maTodo_.resize(room);
    Log("trainer: map: " + std::to_string(have.size()) + " markers there, " + std::to_string(places) + " places of the kinds that stay off the map, " + std::to_string(maTodo_.size()) + " to add, " + std::to_string(plain) + " no longer secret");
    return true;
}
void MapForget(bool take) {
    MapPool p;
    if (take && MapPoolRead(p)) {
        for (const std::uint32_t b : maOurs_) if (MapAlive(p, b)) MapDrop(b);
        for (const auto& b : maPlain_) {
            std::uint32_t style = 0;
            if (MapAlive(p, b.first) && vicat::QuietRead(&style, p.data + static_cast<unsigned long long>(b.first >> 8) * p.stride + 0x88, 4) && style == b.second) RawNative("BLIP_ADD_MODIFIER", {b.first, kMapSecret});
        }
    }
    maOurs_.clear(), maPlain_.clear(), maTodo_.clear(), maNext_ = 0;
}
void MapAllTick(bool on, std::uint64_t now) {
    if (!on) { if (maOn_) MapForget(true), maOn_ = false, maLook_ = 0; return; }
    if (maNext_ < maTodo_.size()) {
        for (int k = 0; k < 6 && maNext_ < maTodo_.size(); ++k) if (const std::uint32_t b = MapAdd(maTodo_[maNext_++])) maOurs_.push_back(b);
        if (maNext_ >= maTodo_.size()) {
            Log("trainer: map: " + std::to_string(maOurs_.size()) + " markers added");
            if (maSay_) FogSay(std::to_string(maOurs_.size()) + " PLACES ADDED TO THE MAP"), maSay_ = false;
            maLook_ = now + 10000;
        }
        return;
    }
    if (now < maLook_) return;
    maLook_ = now + 10000;
    if (!Valid(ctx_.ped)) return;
    MapPool p;
    if (!MapPoolRead(p)) return;
    if (maOn_) {
        std::size_t left = 0;
        for (const std::uint32_t b : maOurs_) left += MapAlive(p, b);
        if (left * 2 >= maOurs_.size()) return;
        MapForget(true);
    }
    maOn_ = MapGather();
}
