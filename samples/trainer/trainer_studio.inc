NativeFn g_studioOrig = nullptr;
bool g_studioReady = false;
bool StudioIs(unsigned long long obj, unsigned long long prog) {
    unsigned char flags[2] = {9, 9};
    unsigned long long handle = 0;
    return GsIs(obj, vicat::VmType(prog, 0x76D)) && vicat::SnapRead(flags, obj + 0x38, 2) && flags[0] <= 1 && flags[1] <= 1 && vicat::SnapRead(&handle, obj + 0x28, 8) && vicat::Plausible(handle);
}
void StudioOpen() {
    static std::atomic<bool> busy{false};
    if (wardhook::phAsk.load() || busy.exchange(true)) return;
    std::thread([] {
        const unsigned long long prog = MechProgram(0x17CA1D94u), p08 = MechProgram(0x08D17348u);
        unsigned long long at = 0;
        int found = 0;
        if (prog && p08) for (const auto& h : vicat::VmScan({vicat::VmType(prog, 0x76D)}, p08 + 0xB44CE8ull)) if (StudioIs(h.first, prog)) at = h.first, ++found;
        char b[120]; std::snprintf(b, sizeof(b), "trainer: photo studio: %d opener(s) found", found); shvi::api()->log(b);
        if (at) wardhook::phObj.store(at), wardhook::phEnd.store(GetTickCount64() + 6000), wardhook::phAsk.store(1);
        else wardhook::phDone.store(-1);
        busy.store(false);
    }).detach();
}
void StudioAsk(void* ctx) {
    static std::atomic<unsigned long long> next{0};
    const unsigned long long now = GetTickCount64();
    if (now < next.load()) return;
    GsTurn turn;
    if (!turn.Begin(ctx)) { if (now > wardhook::phEnd.load() + 4000) wardhook::phAsk.store(0), wardhook::phDone.store(-3); return; }
    next.store(now + 150);
    const unsigned long long prog = MechProgram(0x17CA1D94u), obj = wardhook::phObj.load();
    int done = 0;
    if (!StudioIs(obj, prog)) done = -1;
    else {
        const std::uint64_t a[2] = {obj, 1};
        std::uint64_t out = 0;
        if (!GsCall(turn.base, turn.thr, prog, 0x07BC4Eu, 2, a, &out)) done = -3;
        else if (out & 0xFF) done = 1;
        else if (now > wardhook::phEnd.load()) done = -4;
    }
    if (done) {
        wardhook::phAsk.store(0), wardhook::phDone.store(done);
        if (done == 1) wardhook::phRun.store(now);
        char b[100]; std::snprintf(b, sizeof(b), "trainer: photo studio: %s (%d)", done == 1 ? "opening" : "not opened", done); shvi::api()->log(b);
    }
    turn.End();
}
void StudioNative(unsigned char* base, std::uint32_t at, std::uint64_t a, std::uint64_t b, std::uint64_t c, int n) {
    alignas(16) std::uint64_t in[4] = {a, b, c, 0}, out[4] = {};
    struct { std::uint64_t* args; std::uint64_t* ret; std::uint64_t argc; std::uint64_t more[32]; } k{};
    k.args = in, k.ret = out, k.argc = n;
    __try { reinterpret_cast<NativeFn>(base + at)(&k); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
bool StudioCodeOk(unsigned char* base) {
    static constexpr unsigned char kTell[13] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE};
    static const bool ok = std::memcmp(base + 0x044CC9A0u + 6, kTell + 6, 7) == 0 && (base[0x044CC9A0u] == 0xE9 || std::memcmp(base + 0x044CC9A0u, kTell, 6) == 0) && std::memcmp(base + 0x04BC94F0u, kTell, 13) == 0;
    return ok;
}
void StudioPanels(unsigned char* base, unsigned long long view, bool shown) {
    static constexpr unsigned kPart[] = {0xA7, 0xA1, 0xA6, 0x9E, 0x9F, 0xA0};
    static unsigned long long of = 0;
    static bool took[std::size(kPart)] = {};
    if (of != view) { of = view; for (bool& t : took) t = false; }
    for (std::size_t i = 0; i < std::size(kPart); ++i) {
        unsigned char v = 0;
        if (!vicat::SnapRead(&v, view + kPart[i], 1) || v > 1) continue;
        const bool off = !shown && v, back = shown && took[i] && !v && kPart[i] >= 0x9E && kPart[i] <= 0xA0;
        if (shown) took[i] = false;
        if (!off && !back) continue;
        const unsigned char to = back ? 1 : 0;
        if (vicat::SnapWrite(view + kPart[i], &to, 1)) StudioNative(base, 0x044CC9A0u, view + kPart[i], 0, 0, 1), took[i] = off;
    }
}
void StudioKeys(unsigned char* base, unsigned long long studio, bool shown, bool start) {
    static bool nav = true, down = false, reach = false;
    static unsigned char own = 0, wrote = 255;
    static unsigned long long of = 0;
    if (start || of != studio) of = studio, nav = true, own = 0, wrote = 255, reach = false;
    const bool n = trainer::mny::Key('N');
    if (n && !down && shown) nav = !nav, wardhook::phSay.store(nav ? 1 : 2);
    down = n;
    unsigned char mode = 0;
    if (!vicat::SnapRead(&mode, studio + 0x248, 1) || mode > 2) return;
    if (mode < 2 && mode != wrote) own = mode;
    const unsigned char want = !shown ? 0 : nav ? 2 : own;
    if (want != mode) vicat::SnapWrite(studio + 0x248, &want, 1);
    wrote = want;
    wardhook::phStill.store(shown && !nav && own == 1), wardhook::phNav.store(shown && nav);
    float far = 0;
    if (!reach && vicat::SnapRead(&far, studio + 0xF0, 4)) {
        reach = true;
        const float to = 1000.0f;
        if (far > 0.5f && far < 200.0f && vicat::SnapWrite(studio + 0xF0, &to, 4)) { char b[90]; std::snprintf(b, sizeof(b), "trainer: photo studio: lights may be moved %.0f m now (was %.1f)", to, far); shvi::api()->log(b); }
    }
    if (!shown) {
        const auto k = [](int v) { return trainer::mny::Key(v); };
        if (!(trainer::mny::ReadPad().buttons & 0xFu) && !k(VK_UP) && !k(VK_DOWN) && !k(VK_LEFT) && !k(VK_RIGHT)) return;
    } else if (nav) {
        const auto k = [](int v) { return trainer::mny::Key(v); };
        const bool fly = k('W') || k('A') || k('S') || k('D') || k(VK_SPACE) || k(VK_CONTROL), menu = k(VK_UP) || k(VK_DOWN) || k(VK_LEFT) || k(VK_RIGHT) || k(VK_RETURN);
        if (!fly || menu) return;
    }
    static const char* const kNav[] = {"INPUT_FRONTEND_NAV_UP", "INPUT_FRONTEND_NAV_DOWN", "INPUT_FRONTEND_NAV_LEFT", "INPUT_FRONTEND_NAV_RIGHT", "INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT",
                                       "INPUT_FRONTEND_RIGHT", "INPUT_FRONTEND_AXIS_X", "INPUT_FRONTEND_AXIS_Y", "INPUT_FRONTEND_ACCEPT", "INPUT_FRONTEND_SCROLL_AXIS_Y", "INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN",
                                       "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_UP_ALT", "INPUT_GAME_MENU_DOWN_ALT", "INPUT_GAME_MENU_LEFT_ALT", "INPUT_GAME_MENU_RIGHT_ALT",
                                       "INPUT_GAME_MENU_STICK_UP", "INPUT_GAME_MENU_STICK_DOWN", "INPUT_GAME_MENU_STICK_LEFT", "INPUT_GAME_MENU_STICK_RIGHT", "INPUT_GAME_MENU_LEFT_AXIS_X", "INPUT_GAME_MENU_LEFT_AXIS_Y",
                                       "INPUT_GAME_MENU_ACCEPT", "INPUT_GAME_MENU_SELECT", "INPUT_GAME_MENU_INCREASE_SLIDER", "INPUT_GAME_MENU_DECREASE_SLIDER", "INPUT_GAME_MENU_INCREASE_AMOUNT", "INPUT_GAME_MENU_DECREASE_AMOUNT"};
    static std::uint32_t hash[std::size(kNav)] = {};
    if (!hash[0]) for (std::size_t i = 0; i < std::size(kNav); ++i) hash[i] = trainer::HashName32(kNav[i]);
    for (const std::uint32_t h : hash) StudioNative(base, 0x04BC94F0u, 0, h, 0, 3), StudioNative(base, 0x04BC94F0u, 2, h, 0, 3);
}
void StudioLook(void* ctx) {
    static unsigned long long last = 0, seen = 0, ready = 0, run = 0, asked = 0, last2 = 0;
    static bool hidden = false, key = false;
    const unsigned long long now = GetTickCount64(), started = wardhook::phRun.load();
    if (now == last) return;
    last = now;
    const bool fresh = run != started;
    if (fresh) run = started, seen = now, ready = 0, asked = 0, hidden = false;
    if (now - seen > (ready ? 60000u : 20000u)) { wardhook::phRun.store(0); return; }
    GsTurn turn;
    if (!turn.Begin(ctx, 0xE1B6886Fu)) return;
    const unsigned long long prog = MechProgram(0x17CA1D94u), tStudio = vicat::VmType(prog, 0xEAA), tUi = vicat::VmType(prog, 0x264);
    unsigned long long fr = 0, fb = 0, studio = 0;
    if (vicat::SnapRead(&fr, turn.thr + 0x48, 8) && vicat::SnapRead(&fb, turn.thr + 0x40, 8))
        for (int i = 0; fr >= fb && i < 24 && !studio; fr -= 56, ++i) {
            unsigned long long q[4] = {}, a[2] = {};
            if (vicat::QuietRead(q, fr, 32) && vicat::Plausible(q[2]) && vicat::QuietRead(a, q[2], 16)) for (const unsigned long long x : a) if (GsIs(x, tStudio)) studio = x;
        }
    const unsigned long long ui = GsField(studio, 0x28, tUi);
    unsigned long long part = 0, view = 0;
    unsigned char shown = 0, up = 0;
    if (ui && vicat::SnapRead(&shown, ui + 0x10, 1) && vicat::SnapRead(&part, ui + 0x40, 8) && vicat::Plausible(part) && vicat::SnapRead(&view, part + 0x18, 8) && vicat::Plausible(view) && vicat::SnapRead(&up, view + 8, 1)) {
        seen = now;
        if (!ready && shown && up) ready = now;
        const bool h = trainer::mny::Key('H'), press = h && !key;
        key = h;
        wardhook::phSeen.store(now), wardhook::phShown.store(shown != 0);
        trainer::Trainer::StudioMouse(), wardhook::TellLook();
        if (trainer::mny::Key(VK_ESCAPE) || trainer::mny::Key(VK_BACK)) asked = 6;
        const bool first = ready && !press && asked < 6 && (hidden ? shown && now < ready + 3000 && now > last2 + 150 : now > ready + 30);
        if (first) ++asked, last2 = now;
        if (press) asked = 6;
        if (first || press) {
            const std::uint64_t a[3] = {ui, 0, 0x22924AA3u};
            const bool want = first && !shown;
            const bool ok = want || GsCall(turn.base, turn.thr, prog, 0x29482Cu, 3, a);
            hidden = true;
            static int said = 0;
            if (said < 30) ++said, shvi::api()->log(!ok ? "trainer: photo studio: its buttons did not switch over" : first ? "trainer: photo studio: open, its buttons are hidden (H)" : "trainer: photo studio: buttons switched over");
        }
    }
    if (view && ready && StudioCodeOk(turn.base)) {
        unsigned char on = 0;
        if (vicat::SnapRead(&on, ui + 0x10, 1)) {
            wardhook::phShown.store(on != 0);
            StudioPanels(turn.base, view, on != 0);
            StudioKeys(turn.base, studio, on != 0, fresh);
        }
    }
    if (wardhook::phClose.load() && studio) {
        const std::uint64_t a[2] = {studio, 69};
        const bool gone = GsCall(turn.base, turn.thr, prog, 0x25EBF7u, 2, a);
        wardhook::phClose.store(false);
        shvi::api()->log(gone ? "trainer: photo studio: closed" : "trainer: photo studio: did not close");
    }
    turn.End();
}
using StudioCamFn = unsigned long long (*)(void*);
StudioCamFn g_studioCam1 = nullptr, g_studioCam2 = nullptr;
struct StudioPlace {
    void* cam = nullptr;
    unsigned long long run = 0;
    alignas(16) float own[4] = {}, mine[4] = {};
    alignas(16) float ownAx[12] = {}, mineAx[12] = {};
    double yaw = 0, pitch = 0;
    unsigned long long gameTurn = 0;
    double at[3] = {}, was[3] = {};
    float fovOwn = 0.0f, fovMine = 0.0f;
    LARGE_INTEGER t{};
} g_studioAt;
void StudioWorld(const float* p, double* w) {
    std::int16_t q[2]; std::memcpy(q, p + 3, 4);
    w[0] = p[0] + q[0] * 32.0, w[1] = p[1] + q[1] * 32.0, w[2] = p[2];
}
void StudioTurn(const float* in, float* out, double yaw, double pitch) {
    const double cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    double v[3][3];
    for (int r = 0; r < 3; ++r) v[r][0] = in[r * 4] * cy - in[r * 4 + 1] * sy, v[r][1] = in[r * 4] * sy + in[r * 4 + 1] * cy, v[r][2] = in[r * 4 + 2];
    std::memcpy(out, in, 48);
    for (int i = 0; i < 3; ++i) out[i] = static_cast<float>(v[0][i]), out[4 + i] = static_cast<float>(v[1][i] * cp + v[2][i] * sp), out[8 + i] = static_cast<float>(v[2][i] * cp - v[1][i] * sp);
}
bool StudioFree() {
    const unsigned long long seen = wardhook::phSeen.load(std::memory_order_relaxed);
    return wardhook::phRun.load(std::memory_order_relaxed) && seen && GetTickCount64() - seen < 700;
}
void StudioBefore(void* cam) {
    StudioPlace& s = g_studioAt;
    float* p = reinterpret_cast<float*>(static_cast<unsigned char*>(cam) + 0x50);
    if (s.cam == cam && std::memcmp(p, s.mine, 16) == 0) std::memcpy(p, s.own, 16);
    if (s.cam == cam && std::memcmp(p - 12, s.mineAx, 48) == 0) std::memcpy(p - 12, s.ownAx, 48);
    if (s.cam == cam && s.fovMine != 0.0f && p[8] == s.fovMine) p[8] = s.fovOwn;
}
void StudioAfter(void* cam) {
    StudioPlace& s = g_studioAt;
    if (!StudioFree()) { s.cam = nullptr; return; }
    float* p = reinterpret_cast<float*>(static_cast<unsigned char*>(cam) + 0x50);
    float* side = p - 12; const float* ahead = p - 8;
    double game[3]; StudioWorld(p, game);
    LARGE_INTEGER now, f; QueryPerformanceCounter(&now), QueryPerformanceFrequency(&f);
    for (int i = 0; i < 3; ++i) if (!std::isfinite(game[i]) || std::fabs(game[i]) > 60000.0 || !(std::fabs(side[i]) <= 1.01f) || !(std::fabs(ahead[i]) <= 1.01f)) { s.cam = nullptr; return; }
    const unsigned long long run = wardhook::phRun.load();
    if (s.cam != cam || s.run != run) {
        const bool keep = s.run == run && s.cam;
        s.cam = cam, s.run = run, s.t = now;
        if (!keep) std::memcpy(s.at, game, sizeof(game)), s.yaw = s.pitch = 0, s.gameTurn = 0, wardhook::phZoom.store(1.0f);
        std::memcpy(s.ownAx, side, 48);
        wardhook::phMx.store(0), wardhook::phMy.store(0);
        std::memcpy(s.was, game, sizeof(game));
        s.fovMine = 0.0f;
    }
    const double dt = std::clamp(static_cast<double>(now.QuadPart - s.t.QuadPart) / static_cast<double>(f.QuadPart), 0.0, 0.1);
    s.t = now;
    {
        const unsigned long long ms = GetTickCount64();
        if (std::fabs(ahead[0] - s.ownAx[4]) + std::fabs(ahead[1] - s.ownAx[5]) + std::fabs(ahead[2] - s.ownAx[6]) > 0.0008f) s.gameTurn = ms + 250;
        std::memcpy(s.ownAx, side, 48);
        const long mx = wardhook::phMx.exchange(0), my = wardhook::phMy.exchange(0);
        const bool mine = !wardhook::phStill.load() && !wardhook::menuOpen.load() && trainer::mny::GameFocused();
        const double by = 0.0022 * wardhook::phTurn.load();
        if (mine && ms >= s.gameTurn) s.yaw -= mx * by, s.pitch -= my * by;
        if (mine && wardhook::phNav.load()) {
            const double x = wardhook::phPadX.load(), y = wardhook::phPadY.load();
            s.yaw -= x * std::fabs(x) * 2.6 * dt, s.pitch += y * std::fabs(y) * 1.9 * dt;
        }
        s.yaw = std::remainder(s.yaw, 6.283185307179586);
        const double up = std::asin(std::clamp(static_cast<double>(ahead[2]), -1.0, 1.0));
        s.pitch = std::clamp(s.pitch, std::min(0.0, -1.5 - up), std::max(0.0, 1.5 - up));
        StudioTurn(s.ownAx, s.mineAx, s.yaw, s.pitch);
        std::memcpy(side, s.mineAx, 48);
    }
    if (!wardhook::phStill.load(std::memory_order_relaxed)) {
        const auto key = [](int k) { return trainer::mny::Key(k) ? 1.0 : 0.0; };
        const double go = std::clamp(key('W') - key('S'), -1.0, 1.0), to = std::clamp(key('D') - key('A') + flypad::lx.load(), -1.0, 1.0),
                     rise = std::clamp(key(VK_SPACE) - key(VK_CONTROL) + flypad::up.load() - flypad::down.load(), -1.0, 1.0);
        const double fast = key(VK_SHIFT) > 0 || flypad::fast.load() ? 4.0 : key(VK_MENU) > 0 ? 0.2 : 1.0, step = wardhook::phSpeed.load() * fast * dt;
        const double ahead2 = std::clamp(go + wardhook::phStick.load(), -1.0, 1.0);
        for (int i = 0; i < 3; ++i) s.at[i] += (ahead[i] * ahead2 + side[i] * to) * step;
        s.at[2] += rise * step;
    }
    s.fovMine = 0.0f;
    if (const float zoom = wardhook::phZoom.load(), fov = p[8]; zoom != 1.0f && fov > 1.0f && fov < 130.0f)
        s.fovOwn = fov, p[8] = s.fovMine = std::clamp(2.0f * std::atan(std::tan(fov * 0.00872665f) * zoom) * 57.29578f, 3.0f, 120.0f);
    std::memcpy(s.was, game, sizeof(game));
    std::memcpy(s.own, p, 16);
    const std::int16_t q[2] = {static_cast<std::int16_t>(s.at[0] / 32.0), static_cast<std::int16_t>(s.at[1] / 32.0)};
    s.mine[0] = static_cast<float>(s.at[0] - q[0] * 32.0), s.mine[1] = static_cast<float>(s.at[1] - q[1] * 32.0), s.mine[2] = static_cast<float>(s.at[2]);
    std::memcpy(&s.mine[3], q, 4);
    std::memcpy(p, s.mine, 16);
    wardhook::phX.store(static_cast<float>(s.at[0])), wardhook::phY.store(static_cast<float>(s.at[1])), wardhook::phZ.store(static_cast<float>(s.at[2])), wardhook::phCamAt.store(GetTickCount64());
}
unsigned long long StudioCam1(void* cam) {
    StudioBefore(cam);
    const unsigned long long r = g_studioCam1(cam);
    StudioAfter(cam);
    if (g_studioAt.cam == cam) static_cast<unsigned char*>(cam)[0x6F70] = 0;
    return r;
}
unsigned long long StudioCam2(void* cam) {
    StudioBefore(cam);
    const unsigned long long r = g_studioCam2(cam);
    StudioAfter(cam);
    return r;
}
bool StudioHookCam2(unsigned char* at) {
#ifdef _MSC_VER
    unsigned char* page = nullptr;
    const auto near0 = reinterpret_cast<unsigned long long>(at) & ~0xFFFFull;
    for (unsigned long long d = 0x10000; d < 0x70000000ull && !page; d += 0x10000) {
        page = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(near0 - d), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!page) page = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(near0 + d), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    }
    if (!page) return false;
    const auto far = [](unsigned char* p, const void* to) { static constexpr unsigned char k[6] = {0xFF, 0x25, 0, 0, 0, 0}; std::memcpy(p, k, 6), std::memcpy(p + 6, &to, 8); };
    far(page, reinterpret_cast<const void*>(&StudioCam2));
    std::memcpy(page + 32, at, 9), far(page + 41, at + 9);
    DWORD old = 0;
    const long long rel = page - (at + 5);
    if (rel > 0x7FFFFFFFll || rel < -0x7FFFFFFFll || !VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) || !VirtualProtect(at, 9, PAGE_EXECUTE_READWRITE, &old)) return false;
    g_studioCam2 = reinterpret_cast<StudioCamFn>(page + 32);
    unsigned char jump[9] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
    const int r = static_cast<int>(rel);
    std::memcpy(jump + 1, &r, 4), std::memcpy(at, jump, 9);
    VirtualProtect(at, 9, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 9);
    return true;
#else
    return MH_CreateHook(at, reinterpret_cast<void*>(&StudioCam2), reinterpret_cast<void**>(&g_studioCam2)) == MH_OK && vyhook::On(at) == MH_OK;
#endif
}
void StudioFrame(void* ctx) {
    g_studioOrig(ctx);
    if (wardhook::phRun.load(std::memory_order_relaxed) && !t_wardBusy) StudioLook(ctx);
}
StudioCamFn g_fcStepOrig = nullptr;
void FcMove(void* cam) {
    auto& s = wardhook::fcStep;
    std::unique_lock<std::mutex> l(s.mu, std::try_to_lock);
    if (!l.owns_lock() || s.cam.load() != cam || !s.resolve || s.resolve(s.handle.load()) != cam) return;
    LARGE_INTEGER now, f; QueryPerformanceCounter(&now), QueryPerformanceFrequency(&f);
    const double real = s.last ? std::clamp(static_cast<double>(now.QuadPart - s.last) / static_cast<double>(f.QuadPart), 0.0, 0.1) : 0.0;
    s.last = now.QuadPart;
    if (real > 0.0) s.mean = s.mean > 0.0 ? s.mean * 0.9 + real * 0.1 : real;
    s.rest += real;
    double dt = std::min(s.rest, s.mean * 0.85 + s.rest * 0.15);
    if (s.rest > 0.15) dt = s.rest;
    s.rest -= dt;
    long mx = 0, my = 0;
    trainer::Trainer::FcMouse(&mx, &my);
    if (s.mouse > 0.0) s.counts += std::labs(mx) + std::labs(my);
    s.yaw = std::remainder(s.yaw - mx * s.mouse + s.turn[1] * dt, 6.283185307179586);
    s.pitch = std::clamp(s.pitch - my * s.mouse + s.turn[0] * dt, -1.55, 1.55);
    const double soft = 1.0 - std::exp(-dt / 0.05);
    s.roll += (s.rollTo - s.roll) * soft;
    for (int i = 0; i < 3; ++i) s.was[i] += (s.go[i] - s.was[i]) * soft;
    float* side = reinterpret_cast<float*>(static_cast<unsigned char*>(cam) + 0x20);
    float ax[12]; std::memcpy(ax, side, 48);
    wardhook::FcAxes(s.pitch, s.roll, s.yaw, ax);
    const double cy = std::cos(s.yaw), sy = std::sin(s.yaw);
    s.at[0] += (ax[4] * s.was[0] + cy * s.was[1]) * dt, s.at[1] += (ax[5] * s.was[0] + sy * s.was[1]) * dt, s.at[2] += (ax[6] * s.was[0] + s.was[2]) * dt;
    for (double& v : s.at) if (!std::isfinite(v) || std::fabs(v) > 60000.0) { s.cam = nullptr; return; }
    const std::int16_t q[2] = {static_cast<std::int16_t>(s.at[0] / 32.0), static_cast<std::int16_t>(s.at[1] / 32.0)};
    alignas(16) float p[4] = {static_cast<float>(s.at[0] - q[0] * 32.0), static_cast<float>(s.at[1] - q[1] * 32.0), static_cast<float>(s.at[2]), 0.0f};
    std::memcpy(p + 3, q, 4);
    std::memcpy(side, ax, 48), std::memcpy(side + 12, p, 16);
    s.seen = GetTickCount64(), s.steps.fetch_add(1);
}
using BodyJobFn = unsigned long long (*)(void*, void*, void*, void*);
BodyJobFn g_bodyJob = nullptr;
unsigned long long BodyJob(void* a, void* b, void* c, void* d) {
    using namespace bodygate;
    running.fetch_add(1);
    if (shut.load() && mine == 0) {
        running.fetch_sub(1), held.fetch_add(1);
        const unsigned long long from = GetTickCount64();
        while (shut.load() && GetTickCount64() - from < 40) SwitchToThread();
        running.fetch_add(1);
    }
    ++mine;
    const unsigned long long r = g_bodyJob(a, b, c, d);
    --mine;
    running.fetch_sub(1);
    return r;
}
StudioCamFn g_zoomOrig = nullptr;
unsigned long long ZoomStep(void* cam) {
    const unsigned long long r = g_zoomOrig(cam);
    static float now = 1.0f, last = 0.0f, base = 0.0f;
    static void* who = nullptr;
    const float want = zoomhook::want.load(std::memory_order_relaxed);
    if (want >= 0.999f && now >= 0.999f && last == 0.0f) return r;
    now += (want - now) * 0.22f;
    if (std::fabs(want - now) < 0.004f) now = want;
    float* fov = reinterpret_cast<float*>(static_cast<unsigned char*>(cam) + 0x120);
    if (who != cam) who = cam, last = 0.0f;
    if (last == 0.0f || *fov != last) base = *fov;
    if (!(base > 5.0f && base < 130.0f)) { last = 0.0f; return r; }
    if (now >= 0.999f) { if (*fov == last) *fov = base; last = 0.0f; return r; }
    *fov = last = 2.0f * std::atan(std::tan(base * 0.00872665f) * now) * 57.29578f;
    zoomhook::steps.fetch_add(1);
    return r;
}
void DvMove(void* cam) {
    auto& s = wardhook::dvStep;
    std::unique_lock<std::mutex> l(s.mu, std::try_to_lock);
    const auto resolve = wardhook::fcStep.resolve;
    if (!l.owns_lock() || s.cam.load() != cam || !s.car || GetTickCount64() > s.until || !resolve || resolve(s.handle.load()) != cam) return;
    float m[16];
    if (!vicat::QuietRead(m, s.car + 0x40, sizeof(m))) return;
    for (int r = 0; r < 3; ++r) { const float n = m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]; if (!(n > 0.9f && n < 1.1f)) return; }
    std::int16_t tile[2]; std::memcpy(tile, m + 15, 4);
    const double at[3] = {m[12] + tile[0] * 32.0, m[13] + tile[1] * 32.0, m[14]};
    LARGE_INTEGER now, hz; QueryPerformanceCounter(&now), QueryPerformanceFrequency(&hz);
    const double dt = s.last ? std::clamp(static_cast<double>(now.QuadPart - s.last) / static_cast<double>(hz.QuadPart), 0.0, 0.1) : 0.0;
    s.last = now.QuadPart;
    double pos[3], to[3];
    float ax[12];
    std::memcpy(ax, static_cast<unsigned char*>(cam) + 0x20, 48);
    const auto norm = [](double* v) { const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (n < 1e-5) return false; for (int i = 0; i < 3; ++i) v[i] /= n; return true; };
    if (s.ease <= 0.0f) {
        for (int i = 0; i < 3; ++i) pos[i] = at[i] + m[i] * s.side - m[4 + i] * s.back + m[8 + i] * s.up, to[i] = at[i] + m[i] * s.lookSide + m[4 + i] * s.ahead + m[8 + i] * s.look;
        double d[3] = {to[0] - pos[0], to[1] - pos[1], to[2] - pos[2]};
        if (!norm(d)) return;
        double r[3] = {d[1] * m[10] - d[2] * m[9], d[2] * m[8] - d[0] * m[10], d[0] * m[9] - d[1] * m[8]};
        if (!norm(r)) return;
        const double u[3] = {r[1] * d[2] - r[2] * d[1], r[2] * d[0] - r[0] * d[2], r[0] * d[1] - r[1] * d[0]};
        for (int i = 0; i < 3; ++i) ax[i] = static_cast<float>(r[i]), ax[4 + i] = static_cast<float>(d[i]), ax[8 + i] = static_cast<float>(u[i]);
    } else {
        const double n = std::max(0.01, std::sqrt(static_cast<double>(m[4]) * m[4] + static_cast<double>(m[5]) * m[5])), fx = m[4] / n, fy = m[5] / n;
        const double want[3] = {-fx * s.back + fy * s.side, -fy * s.back - fx * s.side, s.up}, a = s.fresh ? 1.0 : 1.0 - std::exp(-static_cast<double>(s.ease) * dt);
        s.fresh = false;
        for (int i = 0; i < 3; ++i) s.off[i] += (want[i] - s.off[i]) * a, pos[i] = at[i] + s.off[i];
        pos[2] = std::max(pos[2], static_cast<double>(s.floor));
        to[0] = at[0] + fx * s.ahead, to[1] = at[1] + fy * s.ahead, to[2] = at[2] + s.look;
        double d[3] = {to[0] - pos[0], to[1] - pos[1], to[2] - pos[2]};
        if (!norm(d)) return;
        wardhook::FcAxes(std::asin(std::clamp(d[2], -1.0, 1.0)), 0.0, s.above ? std::atan2(-fx, fy) : std::atan2(-d[0], d[1]), ax);
    }
    for (int i = 0; i < 3; ++i) if (!std::isfinite(pos[i]) || std::fabs(pos[i]) > 60000.0 || !std::isfinite(ax[i] + ax[4 + i] + ax[8 + i])) return;
    const std::int16_t q[2] = {static_cast<std::int16_t>(pos[0] / 32.0), static_cast<std::int16_t>(pos[1] / 32.0)};
    alignas(16) float p[4] = {static_cast<float>(pos[0] - q[0] * 32.0), static_cast<float>(pos[1] - q[1] * 32.0), static_cast<float>(pos[2]), 0.0f};
    std::memcpy(p + 3, q, 4);
    float* side = reinterpret_cast<float*>(static_cast<unsigned char*>(cam) + 0x20);
    std::memcpy(side, ax, 48), std::memcpy(side + 12, p, 16);
    s.seen = GetTickCount64(), s.steps.fetch_add(1);
}
unsigned long long FcCamStep(void* cam) {
    if (cam && cam == wardhook::dvStep.cam.load(std::memory_order_relaxed)) DvMove(cam);
    if (cam && cam == wardhook::fcStep.cam.load(std::memory_order_relaxed)) FcMove(cam);
    return g_fcStepOrig(cam);
}
void OwnFind() {
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) return;
    std::thread([] {
        const unsigned long long story = MechProgram(0x0E8E47D1u), p08 = MechProgram(0x08D17348u), wheel = MechProgram(0x17CA1D94u);
        unsigned nStory = 0, n08 = 0;
        unsigned long long at = 0;
        int seen = 0;
        if (story && p08 && wheel && vicat::SnapRead(&nStory, story + 0x28, 4) && vicat::SnapRead(&n08, p08 + 0x28, 4) && nStory == 6957 && n08 == 29308) {
            const unsigned long long tHair = vicat::VmType(p08, kGsHair), tKeep = vicat::VmType(story, 0x4D1);
            for (const auto& h : vicat::VmScan({tHair}, tHair)) {
                if (h.second != tHair) continue;
                const unsigned long long k = GsField(GsField(h.first, 0xC8, vicat::VmType(wheel, 0x149)), 0x88, tKeep);
                if (k && k != at) at = k, ++seen;
            }
        }
        char b[150]; std::snprintf(b, sizeof(b), "trainer: own car: keeper found %d (tables %u, %u)", seen, nStory, n08); shvi::api()->log(b);
        if (seen == 1) wardhook::ownObj.store(at), wardhook::ownEnd.store(GetTickCount64() + 5000), wardhook::ownAsk.store(1);
        else wardhook::ownDone.store(-1);
        busy.store(false);
    }).detach();
}
int OwnListRows(unsigned long long list, std::vector<std::array<unsigned char, 16>>& out) {
    unsigned long long rows = 0;
    std::uint32_t n = 0, len = 0, each = 0;
    if (!vicat::Plausible(list) || !vicat::SnapRead(&rows, list + 8, 8) || !vicat::SnapRead(&n, list + 0x10, 4) || !n) return 0;
    if (n > 500 || !vicat::Plausible(rows) || !vicat::SnapRead(&len, rows + 8, 4) || !vicat::SnapRead(&each, rows + 0x10, 4) || each != 64 || len < n) return -1;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::array<unsigned char, 16> g{};
        if (!vicat::SnapRead(g.data(), rows + 0x28 + 64ull * i, 16)) return -1;
        if (g != std::array<unsigned char, 16>{} && std::find(out.begin(), out.end(), g) == out.end()) out.push_back(g);
    }
    return static_cast<int>(n);
}
int OwnListNow(GsTurn& turn, unsigned long long story, unsigned long long p08, unsigned long long keep, unsigned long long type) {
    alignas(16) static std::uint64_t cell[4];
    std::vector<std::array<unsigned char, 16>> all;
    int got[2] = {};
    unsigned who = 0;
    if (!p08 || !GsIs(keep, type) || !vicat::SnapRead(&who, keep + 0x124, 4) || !who) return -3;
    for (int k = 0; k < 2; ++k) {
        std::memset(cell, 0, sizeof(cell));
        std::uint64_t out = 0;
        const std::uint64_t a[4] = {keep, who, reinterpret_cast<std::uint64_t>(&cell[0]), 0};
        if (!GsCall(turn.base, turn.thr, story, 0x04C5B7u, 4, a, &out) || !(out & 0xFF) || !vicat::Plausible(cell[0])) return -4;
        const std::uint64_t f[2] = {cell[0], reinterpret_cast<std::uint64_t>(&cell[2])};
        if (!GsCall(turn.base, turn.thr, p08, k ? 0x06E7FEu : 0x612FC3u, 2, f, &out)) return -4;
        got[k] = OwnListRows(cell[2], all);
    }
    char b[120]; std::snprintf(b, sizeof(b), "trainer: your cars: the game lists %d and %d, %zu different", got[0], got[1], all.size()); shvi::api()->log(b);
    if (got[0] < 0 || got[1] < 0) return -5;
    { std::lock_guard<std::mutex> l(wardhook::ownMu); wardhook::ownCars = std::move(all); }
    return 2;
}
std::uint32_t OwnLookOf(std::uint32_t look) {
    unsigned long long size = 0, list = 0, p = 0;
    unsigned char* base = vicat::TitleBase(&size);
    std::uint32_t n = 0, v[3] = {};
    const auto at = reinterpret_cast<unsigned long long>(base);
    if (!base || size < 0xA4B9C38u || !vicat::QuietRead(&n, at + 0xA4B9C2Cu, 4) || !n || n > 4000 || !vicat::QuietRead(&list, at + 0xA4B9C30u, 8) || !vicat::Plausible(list)) return 0;
    for (std::uint32_t i = 0; i < n; ++i)
        if (vicat::QuietRead(&p, list + 8ull * i, 8) && vicat::Plausible(p) && vicat::QuietRead(v, p + 0x10, 12) && v[0] == look) return v[2];
    return 0;
}
bool OwnLookGet(std::uint32_t look, std::uint32_t& car, std::vector<unsigned>& parts, char plate[9]) {
    unsigned long long size = 0, list = 0, p = 0, data = 0;
    unsigned char* base = vicat::TitleBase(&size);
    std::uint32_t n = 0, v[7] = {};
    const auto at = reinterpret_cast<unsigned long long>(base);
    if (!look || !base || size < 0xA4B9C38u || !vicat::QuietRead(&n, at + 0xA4B9C2Cu, 4) || !n || n > 4000 || !vicat::QuietRead(&list, at + 0xA4B9C30u, 8) || !vicat::Plausible(list)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        if (!vicat::QuietRead(&p, list + 8ull * i, 8) || !vicat::Plausible(p) || !vicat::QuietRead(v, p + 0x10, 24) || v[0] != look) continue;
        car = v[3];
        if (v[5] && v[5] <= 600 && v[5] <= v[4] && vicat::QuietRead(&data, p + 0x28, 8) && vicat::Plausible(data)) {
            parts.resize(v[5]);
            if (!vicat::QuietRead(parts.data(), data, 4ull * v[5])) parts.clear();
        }
        std::memset(plate, 0, 9);
        if (!vicat::QuietRead(plate, p + 0x60, 8)) plate[0] = 0;
        for (int k = 0; k < 8; ++k) if (plate[k] && !((plate[k] >= 'A' && plate[k] <= 'Z') || (plate[k] >= '0' && plate[k] <= '9') || plate[k] == ' ')) { plate[0] = 0; break; }
        return true;
    }
    return false;
}
void OwnAsk(void* ctx) {
    static std::atomic<std::uint32_t> last{0};
    if (last.exchange(GetTickCount()) == GetTickCount()) return;
    if (GetTickCount64() > wardhook::ownEnd.load()) { if (wardhook::ownAsk.exchange(0)) wardhook::ownDone.store(-2); return; }
    GsTurn turn;
    if (!turn.Begin(ctx)) return;
    if (!wardhook::ownAsk.exchange(0)) { turn.End(); return; }
    static constexpr std::uint32_t kHomes[] = {0x03A8C82Au, 0x242F09FBu, 0x6A1E2FA5u, 0xBAAAE931u, 0xD6B5E984u, 0xDF585731u, 0xE1C83441u, 0xEB56E815u, 0x007845B8u, 0x0190D798u, 0x5C495342u, 0x5CB1C6EBu, 0xA59CC17Fu};
    alignas(16) static std::uint64_t cell[8];
    const unsigned long long story = MechProgram(0x0E8E47D1u), p08 = MechProgram(0x08D17348u), keep = wardhook::ownObj.load(), type = vicat::VmType(story, 0x4D1);
    if (wardhook::ownList.load()) {
        const int rc = OwnListNow(turn, story, p08, keep, type);
        turn.End();
        wardhook::ownDone.store(rc);
        return;
    }
    unsigned who = 0;
    int homes = 0, full = 0, done = 0;
    char b[170];
    for (const std::uint32_t home : kHomes) {
        if (!p08 || !GsIs(keep, type) || !vicat::SnapRead(&who, keep + 0x124, 4) || !who) { done = -3; break; }
        std::memset(cell, 0, sizeof(cell));
        std::uint64_t out = 0;
        const std::uint64_t a[4] = {keep, who, home, reinterpret_cast<std::uint64_t>(&cell[0])};
        if (!GsCall(turn.base, turn.thr, story, 0x04E7D0u, 4, a, &out)) { done = -4; break; }
        if (!(out & 0xFF) || !vicat::Plausible(cell[0])) continue;
        ++homes;
        const std::uint64_t f[4] = {cell[0], reinterpret_cast<std::uint64_t>(&cell[2]), reinterpret_cast<std::uint64_t>(&cell[4]), 0};
        out = 0;
        if (!GsCall(turn.base, turn.thr, p08, 0x097D8Cu, 4, f, &out)) { done = -4; break; }
        const bool room = (out & 0xFF) && static_cast<std::uint32_t>(cell[2]);
        std::snprintf(b, sizeof(b), "trainer: own car: home %08X is yours, %s (spot %08X)", home, room ? "a spot is free" : "no free spot", static_cast<unsigned>(cell[2])); shvi::api()->log(b);
        if (!room) { ++full; continue; }
        const std::uint64_t g[7] = {keep, wardhook::ownLo.load(), wardhook::ownHi.load(), home, 1, 1, 0};
        out = 0;
        if (!GsCall(turn.base, turn.thr, story, 0x3AEE31u, 7, g, &out)) { done = -4; break; }
        std::snprintf(b, sizeof(b), "trainer: own car: asked for home %08X as %08X, the game said %d", home, who, static_cast<int>(out & 0xFF)); shvi::api()->log(b);
        if (out & 0xFF) { done = 1; break; }
        done = -5;
        break;
    }
    if (!done) done = homes ? -6 : -7;
    std::snprintf(b, sizeof(b), "trainer: own car: %d (homes %d, full %d)", done, homes, full); shvi::api()->log(b);
    turn.End();
    wardhook::ownDone.store(done);
}
