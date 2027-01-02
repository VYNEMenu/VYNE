namespace hairfit {
#include "trainer_hairfit_data.inc"
constexpr int kTry = 64;
static std::atomic<unsigned> tried[kTry];
static std::atomic<unsigned> triedAt{0};
static std::atomic<unsigned> worn[2] = {};
static std::atomic<unsigned char> want[std::size(kPieces)];
static std::atomic<int> wanted{0}, moved{0}, sex{0};
static std::vector<unsigned short> slotOf;
static std::mutex mu;
static unsigned char* base = nullptr;
using PlaceFn = void*(__fastcall*)(void* store, unsigned slot, void** info);
static PlaceFn placeOrig = nullptr;
static bool Rd(void* to, unsigned long long at, std::size_t n) { return at > 0x10000ull && vicat::SnapRead(to, at, n); }
static bool MapSlots() {
    std::lock_guard<std::mutex> l(mu);
    if (!slotOf.empty()) return true;
    unsigned long long mod = 0, names = 0;
    unsigned cap = 0, type = 0;
    if (!Rd(&mod, reinterpret_cast<unsigned long long>(base) + 0x0764AA10ull + 0x58 * 8, 8) || !Rd(&cap, mod + 0x10, 4) || !Rd(&type, mod + 0x30, 4) || !Rd(&names, mod + 0x80, 8) ||
        type != 0x58 || !cap || cap > 400000u) return false;
    struct Name { unsigned long long id; unsigned slot, next; };
    std::vector<Name> all(cap);
    if (!Rd(all.data(), names, all.size() * sizeof(Name))) return false;
    std::vector<unsigned short> s(cap, 0);
    int k = 0;
    for (const Name& n : all) {
        const auto* const p = std::lower_bound(std::begin(kPieces), std::end(kPieces), n.id);
        if (p != std::end(kPieces) && *p == n.id && n.slot < cap) s[n.slot] = static_cast<unsigned short>(p - kPieces + 1), ++k;
    }
    if (k < 1000) return false;
    slotOf = std::move(s);
    shvi::api()->log(("trainer: hair fit: " + std::to_string(k) + " of " + std::to_string(std::size(kPieces)) + " strand files known to the game").c_str());
    return true;
}
static unsigned long long Mapped(unsigned long long map, unsigned long long p) {
    unsigned char n[2] = {};
    if (!Rd(n, map, 2)) return 0;
    for (int i = 0; i < n[0] + n[1]; ++i) {
        unsigned long long e[3] = {};
        if (!Rd(e, map + 0x10 + i * 24ull, 24)) return 0;
        if (p >= e[0] && p < e[0] + e[2]) return p - e[0] + e[1];
    }
    return 0;
}
static float F(unsigned short h) { return _mm_cvtss_f32(_mm_cvtph_ps(_mm_cvtsi32_si128(h))); }
static unsigned short H(float f) { return static_cast<unsigned short>(_mm_cvtsi128_si32(_mm_cvtps_ph(_mm_set_ss(f), 0))); }
static void Move(unsigned piece, int target, void** info) {
    unsigned long long map = 0, sys = 0, desc = 0, gfx = 0;
    unsigned char s0[0x140], h[0xC0];
    unsigned tag = 0, K = 0, at = 0;
    unsigned short S = 0;
    if (!Rd(&map, reinterpret_cast<unsigned long long>(info), 8) || !Rd(&sys, map + 8, 8) || !Rd(s0, sys, sizeof(s0))) return;
    std::memcpy(&tag, s0 + 0x1C, 4), std::memcpy(&desc, s0 + 0x70, 8);
    if (tag != 0x7D8F3DB3u || s0[0x1A] != 3 || !(desc = Mapped(map, desc)) || !Rd(&gfx, desc + 0x18, 8) || !(gfx = Mapped(map, gfx)) || !Rd(h, gfx, sizeof(h))) return;
    std::memcpy(&S, h + 0x58, 2), std::memcpy(&K, h + 0x5C, 4), std::memcpy(&at, h + 0x44, 4);
    if (!S || K < 2 || K > 256 || at < 0xC0 || at == ~0u || at > (32u << 20) || !Mapped(map, 0x60000000ull)) return;
    std::vector<unsigned short> p(static_cast<std::size_t>(S) * K * 4);
    if (!Rd(p.data(), gfx + at, p.size() * 2)) return;
    constexpr int N = static_cast<int>(std::size(kHeads));
    constexpr float kU = 1.0f / 20000.0f;
    float off[2] = {};
    int seen = 0;
    for (unsigned i = 0; i < S; i += std::max(1u, S / 24u)) {
        const float x = F(p[i * K * 4ull]), y = F(p[i * K * 4ull + 1]), z = F(p[i * K * 4ull + 2]);
        if (!(std::fabs(x) < 2.0f && std::fabs(y) < 2.0f && std::fabs(z) < 2.0f)) return;
        float d[2] = {9.0f, 9.0f};
        for (int j = 0; j < N; ++j) for (int q = 0; q < 2; ++q) {
            const float a = (kHeads[j][0] + q * kHeads[j][3]) * kU - x, b = (kHeads[j][1] + q * kHeads[j][4]) * kU - y, c = (kHeads[j][2] + q * kHeads[j][5]) * kU - z;
            d[q] = std::min(d[q], a * a + b * b + c * c);
        }
        off[0] += std::sqrt(d[0]), off[1] += std::sqrt(d[1]), ++seen;
    }
    off[0] /= seen, off[1] /= seen;
    const int own = off[1] < off[0] ? 1 : 0, from = target == 1 ? 0 : 1;
    if (own != from || off[own] > 0.02f || off[1 - own] < off[own] * 2.0f) return;
    const float sg = from == 0 ? 1.0f : -1.0f;
    float mn[3] = {9, 9, 9}, mx[3] = {-9, -9, -9};
    for (unsigned i = 0; i < S; ++i) {
        unsigned short* const r = p.data() + i * K * 4ull;
        const float x = F(r[0]), y = F(r[1]), z = F(r[2]);
        float best[6] = {9, 9, 9, 9, 9, 9}, sum = 0, mv[3] = {};
        int ix[6] = {};
        for (int j = 0; j < N; ++j) {
            const float a = (kHeads[j][0] + from * kHeads[j][3]) * kU - x, b = (kHeads[j][1] + from * kHeads[j][4]) * kU - y, c = (kHeads[j][2] + from * kHeads[j][5]) * kU - z;
            const float d = a * a + b * b + c * c;
            if (!(d < best[5])) continue;
            int q = 5;
            for (; q > 0 && best[q - 1] > d; --q) best[q] = best[q - 1], ix[q] = ix[q - 1];
            best[q] = d, ix[q] = j;
        }
        for (int q = 0; q < 6; ++q) {
            const float e = std::sqrt(best[q]) + 0.002f, w = 1.0f / (e * e);
            sum += w;
            for (int c = 0; c < 3; ++c) mv[c] += w * kHeads[ix[q]][3 + c] * kU * sg;
        }
        for (unsigned k = 0; k < K; ++k) for (int c = 0; c < 3; ++c) {
            const float v = F(r[k * 4 + c]) + mv[c] / sum;
            if (!(std::fabs(v) < 4.0f)) return;
            r[k * 4 + c] = H(v), mn[c] = std::min(mn[c], v), mx[c] = std::max(mx[c], v);
        }
    }
    float box[16];
    std::memcpy(box, s0 + 0x30, sizeof(box));
    for (int c = 0; c < 3; ++c) {
        static constexpr float kMid[3] = {0.0f, 0.0102f, 0.0986f};
        for (int q = 0; q < 2; ++q) box[q * 8 + c] = std::min(box[q * 8 + c] + sg * kMid[c] - 0.006f, q ? mn[c] : 9.0f), box[q * 8 + 4 + c] = std::max(box[q * 8 + 4 + c] + sg * kMid[c] + 0.006f, q ? mx[c] : -9.0f);
    }
    if (!vicat::SnapWrite(gfx + at, p.data(), p.size() * 2)) return;
    vicat::SnapWrite(sys + 0x30, box, sizeof(box));
    if (moved.fetch_add(1) < 40) {
        char b[200];
        std::snprintf(b, sizeof(b), "trainer: hair fit: %016llX moved onto %s head (%u strands, was %.1f mm off the %s's)", kPieces[piece], target == 1 ? "the man's" : "the woman's", S,
                      off[own] * 1000.0f, own ? "man" : "woman");
        shvi::api()->log(b);
    }
}
static void* __fastcall PlaceHook(void* store, unsigned slot, void** info) {
    if (wanted.load(std::memory_order_acquire) > 0) {
        unsigned k = 0;
        slot &= 0x3FFFFFu;
        { std::lock_guard<std::mutex> l(mu); if (slot < slotOf.size()) k = slotOf[slot]; }
        if (k) if (const int t = want[k - 1].load(std::memory_order_relaxed)) Move(k - 1, t, info);
    }
    return placeOrig(store, slot, info);
}
static void Models(unsigned id, unsigned long long* out, int& n, int max) {
    for (int up = 0; id && up < 4; ++up) {
        const unsigned long long r = nailfit::Record(id);
        unsigned head[3] = {};
        unsigned long long parts = 0;
        if (!r || !vicat::QuietRead(head, r, 12) || head[0] != id) return;
        if (head[2] && head[2] <= 16 && vicat::QuietRead(&parts, r + 0x10, 8) && parts)
            for (unsigned i = 0; i < head[2] && n < max; ++i) { unsigned long long m = 0; if (vicat::QuietRead(&m, parts + 184ull * i + 8, 8) && m) out[n++] = m; }
        if (n) return;
        id = head[1];
    }
}
static int Mark(unsigned id, int target) {
    unsigned long long m[16] = {};
    int n = 0, k = 0;
    Models(id, m, n, 16);
    for (int i = 0; i < n; ++i) {
        const auto* const s = std::lower_bound(std::begin(kStyles), std::end(kStyles), m[i], [](const Style& a, unsigned long long b) { return a.model < b; });
        if (s == std::end(kStyles) || s->model != m[i]) continue;
        for (int j = 0; j < s->n; ++j) want[kList[s->at + j]].store(static_cast<unsigned char>(target)), ++k;
    }
    if (k && MapSlots()) wanted.store(1, std::memory_order_release);
    return k;
}
static void Note(unsigned id) {
    for (const auto& t : tried) if (t.load(std::memory_order_relaxed) == id) return;
    tried[triedAt.fetch_add(1) % kTry].store(id);
}
static void OnAdd(unsigned id) {
    if (!id) return;
    for (int q = 0; q < 2; ++q) if (worn[q].load(std::memory_order_relaxed) == id) Mark(id, q + 1);
    if (const int s = sex.load(); s) for (const auto& t : tried) if (t.load(std::memory_order_relaxed) == id) { Mark(id, s); break; }
}
static std::string File() {
    std::string f = nailfit::File();
    return f.substr(0, f.find_last_of(char(92)) + 1) + "trainer_hair.txt";
}
static void Save() { if (FILE* f = std::fopen(File().c_str(), "w")) std::fprintf(f, "%08X %08X\n", worn[0].load(), worn[1].load()), std::fclose(f); }
static void Load() {
    unsigned a = 0, b = 0;
    if (FILE* f = std::fopen(File().c_str(), "r")) { if (std::fscanf(f, "%x %x", &a, &b) == 2) worn[0].store(a), worn[1].store(b); std::fclose(f); }
}
static void Tick(bool man, unsigned long long lo, unsigned long long hi) {
    if (!base) return;
    const int s = man ? 1 : 2;
    static bool wasOpen = false;
    const bool open = wardhook::shopScreen.load();
    if (sex.exchange(s) != s) { for (auto& t : tried) t.store(0); }
    if (open && !wasOpen) MapSlots();
    if (!open) {
        static unsigned long long next = 0;
        const unsigned long long now = GetTickCount64();
        if (wasOpen) next = now + 2500;
        if (next && now > next) {
            next = 0;
            unsigned on = 0;
            for (const auto& t : tried) if (const unsigned id = t.load(); id && PedWearsKitOn(id, lo, hi)) { unsigned long long m[16]; int n = 0; Models(id, m, n, 16); for (int i = 0; i < n; ++i) { const auto* const k = std::lower_bound(std::begin(kStyles), std::end(kStyles), m[i], [](const Style& a, unsigned long long b) { return a.model < b; }); if (k != std::end(kStyles) && k->model == m[i]) on = id; } }
            const unsigned was = worn[s - 1].load();
            if (on ? on != was : was && !PedWearsKitOn(was, lo, hi)) worn[s - 1].store(on), Save();
            for (auto& w : want) w.store(0);
            wanted.store(0);
            for (int q = 0; q < 2; ++q) if (const unsigned id = worn[q].load()) Mark(id, q + 1);
            for (auto& t : tried) t.store(0);
        }
    }
    wasOpen = open;
}
static void Install(unsigned char* b) {
    static constexpr unsigned char kHead[16] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x49, 0x8B, 0x10, 0x4C, 0x89, 0xC6, 0x45, 0x8B, 0x48};
    unsigned char* const p = b + 0x02BAEC50u;
    Load();
    const bool ok = nailfit::base && std::memcmp(p, kHead, sizeof(kHead)) == 0 && MH_CreateHook(p, reinterpret_cast<void*>(&PlaceHook), reinterpret_cast<void**>(&placeOrig)) == MH_OK && vyhook::On(p) == MH_OK;
    if (ok) base = b;
    shvi::api()->log(ok ? "trainer: hair of the other head: ok" : "trainer: hair of the other head: FAILED (other game build)");
}
}
