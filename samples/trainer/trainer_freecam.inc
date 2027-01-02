struct FreeCam { bool on = false, hid = false, focus = false; std::uint64_t asked = 0, focusAt = 0; Vec3 pos{}, rot{}, seen{}; float tilt = 0.0f; bool said = false, hDown = false, tDown = false; Ref held{}, who{}; std::uint64_t task = 0; long counts = 0; Vec3 from{}; } fc_;
std::uint64_t fcRest_ = 0;
Ref fcRestWho_{}, fcRestPed_{};
std::uint64_t fcFreeEnd_ = 0;
inline static std::atomic<long> fcMx_{0}, fcMy_{0}, fcWheel_{0};
inline static std::atomic<bool> fcListen_{false}, fcHeard_{false};
#ifdef _MSC_VER
inline static std::atomic<int> fcSinceRaw_{1000};
inline static std::atomic<std::uint64_t> fcMovedAt_{0};
static void FcCount(long x, long y) { if (!x && !y) return; fcMx_.fetch_add(x), fcMy_.fetch_add(y); if (std::labs(x) + std::labs(y) > 1) fcMovedAt_ = GetTickCount64(); }
static void FcRaw(LPARAM l) {
    alignas(8) unsigned char b[128]; UINT n = sizeof(b);
    const UINT got = GetRawInputData(reinterpret_cast<HRAWINPUT>(l), RID_INPUT, b, &n, sizeof(RAWINPUTHEADER));
    const RAWINPUT* r = reinterpret_cast<const RAWINPUT*>(b);
    if (got == UINT(-1) || got < sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) || r->header.dwType != RIM_TYPEMOUSE || (r->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    if (!r->data.mouse.lLastX && !r->data.mouse.lLastY) return;
    fcSinceRaw_ = 0, FcCount(r->data.mouse.lLastX, r->data.mouse.lLastY);
}
static LRESULT CALLBACK FcMsgProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && w == PM_REMOVE && l && reinterpret_cast<const MSG*>(l)->message == WM_INPUT && fcListen_.load()) FcRaw(reinterpret_cast<const MSG*>(l)->lParam);
    return CallNextHookEx(nullptr, code, w, l);
}
static LRESULT CALLBACK FcMouseProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && w == WM_MOUSEWHEEL && l) fcWheel_.fetch_add(static_cast<short>(HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(l)->mouseData)));
    if (code == HC_ACTION && w == WM_MOUSEMOVE) {
        const MSLLHOOKSTRUCT* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(l);
        POINT at{};
        if (m && !(m->flags & LLMHF_INJECTED) && GetPhysicalCursorPos(&at)) {
            static POINT was{}, said{}; static long b[2] = {}, e[2] = {}; static int n[2] = {};
            const long cur[2] = {at.x, at.y}, old[2] = {was.x, was.y}, told[2] = {said.x, said.y}, to[2] = {m->pt.x, m->pt.y};
            long d[2];
            for (int i = 0; i < 2; ++i) {
                if (cur[i] != old[i]) { const long off = told[i] - cur[i]; n[i] = std::labs(off - e[i]) < 2 ? n[i] + 1 : 0, e[i] = off; if (n[i] >= 4) b[i] = off; }
                d[i] = to[i] - cur[i] - b[i];
            }
            was = at, said = m->pt;
            static long lx = 0, ly = 0; static int same = 0;
            const bool far = std::labs(d[0]) + std::labs(d[1]) > 90;
            same = far && std::labs(d[0] - lx) < 7 && std::labs(d[1] - ly) < 7 ? same + 1 : 0;
            lx = d[0], ly = d[1];
            if (fcSinceRaw_.fetch_add(1) < 40) {}
            else if (same >= 6) b[0] += d[0], b[1] += d[1], same = 0;
            else if (same < 2 && std::labs(d[0]) < 300 && std::labs(d[1]) < 300) FcCount(d[0], d[1]);
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
static HWND FcRawOwner(bool* any) {
    RAWINPUTDEVICE d[32]; UINT n = 32;
    const UINT got = GetRegisteredRawInputDevices(d, &n, sizeof(d[0]));
    *any = false;
    if (got == UINT(-1)) { *any = true; return nullptr; }
    for (UINT i = 0; i < got; ++i) if (d[i].usUsagePage == 1 && d[i].usUsage == 2) { *any = true; return d[i].hwndTarget; }
    return nullptr;
}
static void FcListen(bool on) {
    static std::atomic<int> gen{0};
    if (fcListen_.exchange(on) == on) return;
    const int mine = ++gen;
    if (!on) return;
    fcMx_ = fcMy_ = 0, fcSinceRaw_ = 1000;
    std::thread([mine] {
        using Aware = void*(WINAPI*)(void*);
        if (const auto aware = reinterpret_cast<Aware>(GetProcAddress(GetModuleHandleA("user32.dll"), "SetThreadDpiAwarenessContext"))) aware(reinterpret_cast<void*>(-4));
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        const HHOOK h = SetWindowsHookExW(WH_MOUSE_LL, &FcMouseProc, GetModuleHandleW(nullptr), 0);
        HWND own = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
        HHOOK beside = nullptr; DWORD thread = 0; std::uint64_t look = 0; int told = 0;
        fcHeard_ = h != nullptr;
        while (h && fcListen_.load() && gen.load() == mine) {
            if (GetTickCount64() >= look) {
                look = GetTickCount64() + 250;
                bool any = false; HWND who = FcRawOwner(&any);
                DWORD want = 0;
                if (!any && own) { const RAWINPUTDEVICE d{1, 2, RIDEV_INPUTSINK, own}; RegisterRawInputDevices(&d, 1, sizeof(d)); }
                else if (any && who != own) { DWORD pid = 0; if (!who) who = GetForegroundWindow(); want = who ? GetWindowThreadProcessId(who, &pid) : 0; if (pid != GetCurrentProcessId() || want == GetCurrentThreadId()) want = 0; }
                if (want != thread) { if (beside) UnhookWindowsHookEx(beside); beside = want ? SetWindowsHookExW(WH_GETMESSAGE, &FcMsgProc, nullptr, want) : nullptr, thread = want; }
                if (!told && fcSinceRaw_.load() < 40) told = 1, Log(std::string("trainer: free camera: the mouse's own counts are heard, ") + (beside ? "beside the engine" : "read here"));
            }
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 200, QS_ALLINPUT);
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_INPUT) FcRaw(m.lParam); DispatchMessageW(&m); }
        }
        if (beside) UnhookWindowsHookEx(beside);
        bool any = false;
        if (own && FcRawOwner(&any) == own && any) { const RAWINPUTDEVICE d{1, 2, RIDEV_REMOVE, nullptr}; RegisterRawInputDevices(&d, 1, sizeof(d)); }
        if (own) DestroyWindow(own);
        if (h) UnhookWindowsHookEx(h);
    }).detach();
}
static bool FcMouseMoved(unsigned ms) { return GetTickCount64() < fcMovedAt_.load() + ms; }
#else
static void FcListen(bool on) { fcListen_ = on; }
static bool FcMouseMoved(unsigned) { return false; }
#endif
public:
static void StudioMouse() {
    FcListen(true);
    wardhook::phMx.fetch_add(fcMx_.exchange(0)), wardhook::phMy.fetch_add(fcMy_.exchange(0));
}
static void FcMouse(long* x, long* y) { *x = fcMx_.exchange(0), *y = fcMy_.exchange(0); }
private:
inline static std::atomic<std::uint64_t> fcIce_{0};
bool FcFrozen() { const Feature* f = Find("leo.freezecam"); return fc_.on && f && f->on; }
static void FcGuard() {
    static std::atomic<bool> up{false};
    if (up.exchange(true)) return;
    std::thread([] {
        for (std::uint64_t at; (at = fcIce_.load()) != 0; Sleep(200)) {
            if (GetTickCount64() < at + 2000) continue;
            if (vicat::VpTimeFast(false), vicat::VpTimeScale(1.0f) > 0) Log("trainer: free camera: the menu stood still, time runs again");
            fcIce_.compare_exchange_strong(at, 0);
        }
        up = false;
    }).detach();
}
float fcLieX_ = 0.0f, fcLieY_ = 0.0f;
void FcStickRest() { const float x = flypad::rx.load(), y = flypad::ry.load(); fcLieX_ = std::fabs(x) < 0.5f ? x : 0.0f, fcLieY_ = std::fabs(y) < 0.5f ? y : 0.0f; }
void FcStick(float* x, float* y) {
    const float a = flypad::rx.load(), b = flypad::ry.load();
    if (a == 0.0f) fcLieX_ = 0.0f;
    if (b == 0.0f) fcLieY_ = 0.0f;
    const bool mouse = FcMouseMoved(350);
    *x = mouse ? 0.0f : std::clamp(a - fcLieX_, -1.0f, 1.0f), *y = mouse ? 0.0f : std::clamp(b - fcLieY_, -1.0f, 1.0f);
}
std::uint64_t fcPadAt_ = 0, fcWheelAt_ = 0;
int fcPadWas_ = 0;
void FcSpeed(std::uint64_t now, bool menu) {
    static long rest = 0;
    const long turned = fcWheel_.exchange(0);
    if (menu || !mny::GameFocused()) { rest = 0, fcPadWas_ = 0; return; }
    DpadOff();
    rest += turned;
    int go = static_cast<int>(rest / 120);
    rest -= go * 120L;
    if (turned) fcWheelAt_ = now;
    const unsigned b = mny::ReadPad().buttons;
    int pad = (((b & 1u) || mny::Key(VK_UP)) ? 1 : 0) - (((b & 2u) || mny::Key(VK_DOWN)) ? 1 : 0);
    if ((b & 0x0300u) || dpHeld_ || now < hkPadAt_ + 100 || now < fcWheelAt_ + 250) pad = 0;
    if (pad && (pad != fcPadWas_ || now >= fcPadAt_)) go += pad, fcPadAt_ = now + (pad != fcPadWas_ ? 400 : 120);
    fcPadWas_ = pad;
    FcPace(go);
}
void FcPace(int go) {
    static constexpr float kStep[] = {1, 2, 3, 5, 8, 12, 15, 20, 30, 45, 60, 90, 120};
    Feature* s = Find("leo.freespeed");
    if (!go || !s) return;
    for (; go > 0; --go) for (float k : kStep) if (k > s->f + 0.01f) { s->f = k; break; }
    for (; go < 0; ++go) for (int i = static_cast<int>(std::size(kStep)) - 1; i >= 0; --i) if (kStep[i] < s->f - 0.01f) { s->f = kStep[i]; break; }
}
unsigned fcBtn_ = 0xFFFFu;
bool fcOut_ = false;
struct FcButtons { float tilt = 0.0f, pace = 1.0f; bool flat = false, ice = false, hud = false, leave = false; };
FcButtons FcPad(std::uint64_t now, bool menu) {
    FcButtons r;
    const mny::Pad pad = mny::ReadPad();
    const unsigned b = pad.ok ? pad.buttons : 0u, hit = b & ~fcBtn_, off = fcBtn_ & ~b;
    fcBtn_ = b;
    const bool slow = pad.ok && pad.lt > 100, combo = slow || (b & 0x0300u) || dpHeld_ || now < hkPadAt_ + 100;
    if (menu) { fcOut_ = false; return r; }
    r.pace = pad.ok && pad.rt > 100 ? 4.0f : slow ? 0.2f : 1.0f;
    if (!combo) r.tilt = (b & 8u ? 1.0f : 0.0f) - (b & 4u ? 1.0f : 0.0f), r.ice = (hit & 0x4000u) != 0, r.hud = (hit & 0x8000u) != 0;
    r.flat = (hit & 0x0080u) != 0;
    if (hit & 0x2000u) fcOut_ = !combo;
    if (off & 0x2000u) r.leave = fcOut_, fcOut_ = false;
    return r;
}
float FcVal(const char* id, float other) { const Feature* f = Find(id); return f ? f->f : other; }
void FcLetGo(std::uint64_t now) {
    if (!fcRest_ && !fcFreeEnd_) return;
    const bool there = A::DOES_ENTITY_EXIST(fcRestWho_);
    if (fcRest_) {
        const bool ground = !there || !exists_("HAS_COLLISION_LOADED_AROUND_ENTITY") || A::HAS_COLLISION_LOADED_AROUND_ENTITY(fcRestWho_);
        if (now < fcRest_ || (!ground && now < fcRest_ + 2500)) return;
        if (A::DOES_ENTITY_EXIST(fcRestPed_) && !ctx_.inVehicle && exists_("CLEAR_PED_TASKS")) A::CLEAR_PED_TASKS(fcRestPed_, false, false);
        FcBlock(true);
        fcRest_ = 0, fcFreeEnd_ = now + 1000;
        fcWalkEnd_ = now + 20000, fcWalkTry_ = 0, fcWalkAt_ = 0;
        if (there) FrzSet(fcRestWho_, false);
        Log("trainer: free camera: you can move again, held by " + (there ? FrzWho(fcRestWho_) : std::string("nobody")));
    }
    if (there) FrzSet(fcRestWho_, false);
    if (now >= fcFreeEnd_) fcFreeEnd_ = 0, fcRestWho_ = fcRestPed_ = Ref{};
}
void FcEnd() {
    if (!fc_.on && !fc_.asked) return;
    OeLeave(), DropShut();
    if (Feature* oe = Find("obj.editor")) oe->on = false;
    FcListen(false);
    FcPart();
    if (leoCam_ > 0) {
        A::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
        if (A::DOES_CAM_EXIST(leoCam_)) A::SET_CAM_ACTIVE(leoCam_, false), A::DESTROY_CAM(leoCam_, false);
    }
    if (fc_.focus) A::CLEAR_FOCUS();
    if (fc_.hid && A::DOES_ENTITY_EXIST(fc_.held)) A::SET_ENTITY_VISIBLE(fc_.held, true);
    if (fc_.on) fcRestWho_ = fc_.held, fcRestPed_ = fc_.task ? fc_.who : Ref{}, fcRest_ = fc_.focus ? GetTickCount64() + 500 : 1, Log("trainer: free camera: off");
    leoCam_ = 0, fc_ = FreeCam{};
}
void FcPart() {
    std::lock_guard<std::mutex> l(wardhook::fcStep.mu);
    wardhook::fcStep.cam = nullptr, wardhook::fcStep.seen = 0;
}
bool FcLive(std::uint64_t now) { return wardhook::fcStep.cam.load() && now < wardhook::fcStep.seen.load() + 250; }
void FcJoin() {
    auto& s = wardhook::fcStep;
    FcPart();
    if (!s.ready.load() || !s.resolve || leoCam_ <= 0) return;
    void* cam = s.resolve(static_cast<unsigned>(leoCam_));
    const auto at = reinterpret_cast<unsigned long long>(cam);
    unsigned long long vt = 0, step = 0;
    char b[200];
    if (!cam || !vicat::SnapRead(&vt, at, 8) || !vicat::SnapRead(&step, vt + 0xF0, 8)) return;
    if (step != s.base + 0x0157B8D0u && step != s.base + 0x041622E0u) {
        std::snprintf(b, sizeof(b), "trainer: free camera: another kind of camera (%llX, step %llX), moved by the menu's ticks", vt - s.base, step - s.base); Log(b);
        return;
    }
    float worst = 0.0f;
    for (const Vec3& r : {V(0.3f, 0.4f, 1.0f), V(-0.5f, -0.2f, -2.2f), fc_.rot}) {
        A::SET_CAM_ROT(leoCam_, r, 2, false);
        float is[12] = {}, my[12] = {};
        if (!vicat::SnapRead(is, at + 0x20, 48)) return;
        wardhook::FcAxes(r.x, r.y, r.z, my);
        for (int i = 0; i < 12; ++i) if (i % 4 != 3) worst = std::max(worst, std::fabs(is[i] - my[i]));
    }
    float p[4] = {}; std::int16_t q[2] = {};
    A::SET_CAM_COORD(leoCam_, fc_.pos, false);
    if (!vicat::SnapRead(p, at + 0x50, 16)) return;
    std::memcpy(q, p + 3, 4);
    const float off = static_cast<float>(std::fabs(p[0] + q[0] * 32.0 - fc_.pos.x) + std::fabs(p[1] + q[1] * 32.0 - fc_.pos.y) + std::fabs(p[2] - fc_.pos.z));
    const bool good = worst < 0.01f && off < 0.05f;
    std::snprintf(b, sizeof(b), "trainer: free camera: %s (kind %llX, turn off by %.4f, place by %.4f)", good ? "moves with every picture" : "its numbers differ, moved by the menu's ticks", vt - s.base, worst, off); Log(b);
    if (!good) return;
    std::lock_guard<std::mutex> l(s.mu);
    s.at[0] = fc_.pos.x, s.at[1] = fc_.pos.y, s.at[2] = fc_.pos.z, s.pitch = fc_.rot.x, s.roll = s.rollTo = fc_.rot.y, s.yaw = fc_.rot.z;
    for (int i = 0; i < 3; ++i) s.go[i] = s.was[i] = 0;
    s.turn[0] = s.turn[1] = s.mouse = 0, s.last = 0, s.mean = s.rest = 0, s.steps = 0, s.counts = 0;
    s.handle = static_cast<unsigned>(leoCam_), s.seen = GetTickCount64(), s.cam = cam;
}
bool FcMake() {
    leoCam_ = A::CREATE_CAMERA(0x019286A9u, false);
    if (leoCam_ <= 0) { leoCam_ = 0; return false; }
    A::SET_CAM_COORD(leoCam_, fc_.pos, false);
    A::SET_CAM_ROT(leoCam_, fc_.rot, 2, false);
    FcJoin();
    A::SET_CAM_ACTIVE(leoCam_, true);
    A::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
    return true;
}
void FcSteady() {
    using WantFn = void(__cdecl*)(unsigned);
    static const HMODULE core = GetModuleHandleA("shvi_core.dll");
    static const auto steady = core ? reinterpret_cast<WantFn>(GetProcAddress(core, "shvi_want_steady_tick")) : nullptr;
    if (steady) steady(1500);
}
static float FcWrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
void FcTick(Ctx& c, Feature& f) {
    const std::uint64_t now = GetTickCount64();
    if (!f.on) { FcEnd(); return; }
    if (!fc_.on) {
        if (StudioOn()) { wardhook::phClose.store(true), fc_.asked = 0; return; }
        if (!fc_.asked) fc_.asked = now;
        FcSteady();
        if (!FxOwner()) {
            if (now > fc_.asked + 6000) f.on = false, fc_ = FreeCam{}, Log("trainer: free camera: no script of the game was running"), WswSay("FREECAM2: NOT POSSIBLE RIGHT NOW, TRY AGAIN IN A MOMENT", 3500);
            return;
        }
        if (fcRest_) fcRest_ = 1, FcLetGo(now);
        fc_.pos = A::GET_GAMEPLAY_CAM_COORD(), fc_.rot = fc_.seen = A::GET_GAMEPLAY_CAM_ROT(2), fc_.rot.y = 0.0f;
        if (!FcMake()) {
            if (now > fc_.asked + 6000) f.on = false, fc_ = FreeCam{}, Log("trainer: free camera: the game gave no camera"), WswSay("FREECAM2: THE GAME GAVE NO CAMERA, TRY AGAIN", 3500);
            return;
        }
        fc_.on = true, fc_.held = c.Target();
        fc_.who = c.ped, fc_.from = fc_.pos, fcFreeEnd_ = 0;
        FrzSet(fc_.held, true);
        FcStand(c, now), FcStickRest(), FcListen(true), fcWheel_ = 0, fcPadWas_ = 0, fcBtn_ = 0xFFFFu, fcOut_ = false;
        char b[90]; std::snprintf(b, sizeof(b), "trainer: free camera: on, handle %d, after %llu ms", leoCam_, static_cast<unsigned long long>(now - fc_.asked)); Log(b);
        fc_.asked = now;
        return;
    }
    FcBlock(), FcStand(c, now);
    if (leoCam_ <= 0 || !A::DOES_CAM_EXIST(leoCam_)) {
        FcPart(), leoCam_ = 0, FcSteady();
        if (!FxOwner() || !FcMake()) return;
    } else if (now > fc_.asked + 500 && !A::IS_CAM_RENDERING(leoCam_)) {
        fc_.asked = now, FcSteady();
        if (FxOwner()) A::SET_CAM_ACTIVE(leoCam_, true), A::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
    }
    const bool typed = DropTyping();
    const auto key = [typed, oe = OeOn()](int k) { return oe ? !typed && OeKey(k) : mny::Key(k); };
    const bool menu = hkMenu_ && hkMenu_->IsOpen();
    const float dt = c.dt > 0.0f && c.dt < 0.2f ? c.dt : 0.016f;
    const float turn = FcVal("leo.freeturn", 1.0f), near = std::clamp(FcVal("leo.freefov", 50.0f) / 50.0f, 0.2f, 1.5f);
    const Vec3 g = A::GET_GAMEPLAY_CAM_ROT(2);
    float dz = 0.0f, dx = 0.0f;
    const bool live = FcLive(now) && fcHeard_.load();
    if (live) {
        std::lock_guard<std::mutex> l(wardhook::fcStep.mu);
        const auto& s = wardhook::fcStep;
        fc_.pos = V(static_cast<float>(s.at[0]), static_cast<float>(s.at[1]), static_cast<float>(s.at[2])), fc_.rot.x = static_cast<float>(s.pitch), fc_.rot.z = static_cast<float>(s.yaw), fc_.counts = s.counts;
    } else FcSteady();
    const long mx = live ? 0 : fcMx_.exchange(0), my = live ? 0 : fcMy_.exchange(0);
    if (live) {
    } else if (fcHeard_.load()) {
        if (mny::GameFocused() && !menu && (!OeOn() || oe_.look)) dz = -static_cast<float>(mx) * 0.0022f * near, dx = -static_cast<float>(my) * 0.0022f * near, fc_.counts += std::labs(mx) + std::labs(my);
    } else {
        dz = FcWrap(g.z - fc_.seen.z), dx = g.x - fc_.seen.x;
        if (!std::isfinite(dz) || !std::isfinite(dx)) dz = dx = 0.0f;
    }
    fc_.seen = g;
    FcButtons pad = FcPad(now, menu);
    const bool oeKeys = OeStep(now, menu, &pad, dt);
    if (!fc_.on) return;
    {
        const bool esc = mny::Key(VK_ESCAPE), hit = esc && !fcEsc_; fcEsc_ = esc;
        if (hit && !oeKeys && !menu) { fcEscAt_ = now + 500, f.on = false, FcEnd(); return; }
    }
    fcEscAt_ = now + 500;
    if (pad.leave) { f.on = false, FcEnd(); return; }
    float turnZ = 0.0f, turnX = 0.0f;
    {
        float sx = 0.0f, sy = 0.0f; FcStick(&sx, &sy);
        turnZ = -sx * std::fabs(sx) * 2.6f * near, turnX = sy * std::fabs(sy) * 1.9f * near;
        if (!live) dz += turnZ * dt, dx += turnX * dt;
    }
    if (!fc_.said && now > fc_.asked + 4000) {
        fc_.said = true;
        const Vec3 r = A::GET_FINAL_RENDERED_CAM_COORD();
        char b[270]; std::snprintf(b, sizeof(b), "trainer: free camera: after 4 s: moved with %u pictures; mouse %s, %ld steps; flown to %.1f %.1f %.1f from %.1f %.1f %.1f; the screen is at %.1f %.1f %.1f", wardhook::fcStep.steps.load(), fcHeard_.load() ? "heard" : "not heard", fc_.counts,
                                   fc_.pos.x, fc_.pos.y, fc_.pos.z, fc_.from.x, fc_.from.y, fc_.from.z, r.x, r.y, r.z); Log(b);
    }
    fc_.rot.z = FcWrap(fc_.rot.z + dz * turn), fc_.rot.x = std::clamp(fc_.rot.x + dx * turn, -1.55f, 1.55f);
    if (!oeKeys) FcSpeed(now, menu); else DpadOff();
    const float roll = (key('E') ? 1.0f : 0.0f) - (key('Q') ? 1.0f : 0.0f) + pad.tilt;
    fc_.tilt = std::clamp(fc_.tilt + roll * dt * 0.8f, -1.57f, 1.57f);
    if (key('R') || pad.flat) fc_.tilt = 0.0f;
    fc_.rot.y = fc_.tilt + FcVal("leo.freetilt", 0.0f) * 0.01745329f;
    const float fwd = std::clamp(noclipInput_ + (key('W') ? 1.0f : 0.0f) - (key('S') ? 1.0f : 0.0f), -1.0f, 1.0f), side = std::clamp((key('D') ? 1.0f : 0.0f) - (key('A') ? 1.0f : 0.0f) + flypad::lx.load(), -1.0f, 1.0f);
    const float rise = (key(VK_SPACE) || (!menu && flypad::up.load()) ? 1.0f : 0.0f) - ((key(VK_CONTROL) && !OeHoldsCtrl()) || (!menu && flypad::down.load()) ? 1.0f : 0.0f);
    const float speed = FcVal("leo.freespeed", 15.0f) * (key(VK_SHIFT) || (!menu && flypad::fast.load()) ? 4.0f : key(VK_MENU) ? 0.2f : pad.pace);
    const float cp = std::cos(fc_.rot.x), sp = std::sin(fc_.rot.x), cy = std::cos(fc_.rot.z), sy = std::sin(fc_.rot.z);
    if (live) {
        std::lock_guard<std::mutex> l(wardhook::fcStep.mu);
        auto& s = wardhook::fcStep;
        s.go[0] = fwd * speed, s.go[1] = side * speed, s.go[2] = rise * speed, s.rollTo = fc_.rot.y, s.turn[0] = turnX * turn, s.turn[1] = turnZ * turn;
        s.mouse = mny::GameFocused() && !menu && (!OeOn() || oe_.look) ? 0.0022 * near * turn : 0.0;
    } else {
        const float far = speed * dt;
        fc_.pos = V(fc_.pos.x + (-sy * cp * fwd + cy * side) * far, fc_.pos.y + (cy * cp * fwd + sy * side) * far, fc_.pos.z + (sp * fwd + rise) * far);
        if (wardhook::fcStep.cam.load()) { std::lock_guard<std::mutex> l(wardhook::fcStep.mu); auto& s = wardhook::fcStep; s.at[0] = fc_.pos.x, s.at[1] = fc_.pos.y, s.at[2] = fc_.pos.z, s.pitch = fc_.rot.x, s.yaw = fc_.rot.z, s.roll = s.rollTo = fc_.rot.y; }
        A::SET_CAM_COORD(leoCam_, fc_.pos, false);
        A::SET_CAM_ROT(leoCam_, fc_.rot, 2, false);
    }
    if (exists_("SET_CAM_FOV")) A::SET_CAM_FOV(leoCam_, FcVal("leo.freefov", 50.0f));
    const bool h = key('H');
    if ((h && !fc_.hDown) || pad.hud) if (Feature* hud = Find("leo.hidehud")) hud->on = !hud->on, hud->run(c, *hud);
    fc_.hDown = h;
    const bool t = key('T') && !menu;
    if ((t && !fc_.tDown) || pad.ice) if (Feature* ice = Find("leo.freezecam")) ice->on = !ice->on;
    fc_.tDown = t;
    const Feature* me = Find("leo.freehide");
    const bool hide = me && me->on;
    if (hide != fc_.hid && exists_("SET_ENTITY_VISIBLE") && A::DOES_ENTITY_EXIST(fc_.held)) A::SET_ENTITY_VISIBLE(fc_.held, !hide), fc_.hid = hide;
    if (now >= fc_.focusAt && exists_("SET_FOCUS_POS_AND_VEL") && exists_("CLEAR_FOCUS") && A::DOES_ENTITY_EXIST(fc_.held)) {
        fc_.focusAt = now + 500;
        const Vec3 p = A::GET_ENTITY_COORDS(fc_.held, false);
        const float x = p.x - fc_.pos.x, y = p.y - fc_.pos.y, z = p.z - fc_.pos.z, d2 = x * x + y * y + z * z;
        if (d2 > 60.0f * 60.0f) A::SET_FOCUS_POS_AND_VEL(fc_.pos, V(0.0f, 0.0f, 0.0f)), fc_.focus = true;
        else if (fc_.focus && d2 < 45.0f * 45.0f) A::CLEAR_FOCUS(), fc_.focus = false;
    }
}
void FcStand(Ctx& c, std::uint64_t now) {
    if (Valid(c.ped) && !Same(c.ped, fc_.who)) {
        if (A::DOES_ENTITY_EXIST(fc_.held)) FrzSet(fc_.held, false);
        fc_.who = c.ped, fc_.held = c.Target(), fc_.task = 0;
        FrzSet(fc_.held, true);
    }
    if (fc_.task > 1 && now < fc_.task) return;
    if (c.inVehicle || !Valid(c.ped) || !exists_("TASK_STAND_STILL") || !exists_("CLEAR_PED_TASKS") || (exists_("IS_PED_SWIMMING") && A::IS_PED_SWIMMING(c.ped)) || (exists_("IS_ENTITY_IN_AIR") && A::IS_ENTITY_IN_AIR(c.ped))) return;
    if (fc_.task == 1) return;
    A::TASK_STAND_STILL(c.ped, -1);
    fc_.task = fc_.task ? 1 : now + 700;
}
void FcBlock(bool back = false) {
    static std::vector<std::uint32_t> off;
    if (off.empty())
        for (const char* n : kAllInputNames) if (!std::strstr(n, "LOOK") && std::strncmp(n, "INPUT_FRONTEND", 14) && std::strncmp(n, "INPUT_CURSOR", 12)) off.push_back(HashName32(n));
    if (back) { if (exists_("ENABLE_CONTROL_ACTION")) for (const char* n : {"INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_SPRINT", "INPUT_JUMP", "INPUT_AIM", "INPUT_ATTACK", "INPUT_ENTER"}) A::ENABLE_CONTROL_ACTION(0, HashName32(n), false); return; }
    for (const std::uint32_t k : off) A::DISABLE_CONTROL_ACTION(0, k, false);
}
bool phFocus_ = false;
std::uint64_t phNext_ = 0, fcWalkEnd_ = 0, fcWalkAt_ = 0;
int fcWalkTry_ = 0;
std::uint64_t fcEscAt_ = 0; bool fcEsc_ = true;
bool phWas_ = false;
Vec3 fcWalkPos_{};
void FcAfter(std::uint64_t now) {
    if (now < fcEscAt_) for (const char* n : {"INPUT_FRONTEND_PAUSE", "INPUT_FRONTEND_PAUSE_ALTERNATE"}) A::DISABLE_CONTROL_ACTION(0, HashName32(n), false);
    const bool studio = StudioOn();
    if (phNext_ && ((!fcRest_ && !fcFreeEnd_ && !fc_.on) || now > phNext_)) phNext_ = 0, wardhook::studioOpen();
    if (phWas_ && !studio) fcWalkEnd_ = now + 20000, fcWalkTry_ = 0, fcWalkAt_ = 0;
    phWas_ = studio;
    if (!fcWalkEnd_) return;
    if (now > fcWalkEnd_ || fcWalkTry_ > 1) { fcWalkEnd_ = 0; return; }
    const bool keys = mny::Key('W') || mny::Key('A') || mny::Key('S') || mny::Key('D') || std::fabs(flypad::lx.load()) > 0.6f || std::fabs(flypad::ly.load()) > 0.6f;
    if (!keys || studio || fc_.on || fc_.asked || fcRest_ || wardhook::menuOpen.load() || wardhook::menuUp.load() || wardhook::shopScreen.load() || ctx_.inVehicle || !Valid(ctx_.ped)) { fcWalkAt_ = 0; return; }
    const Vec3 p = A::GET_ENTITY_COORDS(ctx_.ped, false);
    if (!fcWalkAt_ || std::fabs(p.x - fcWalkPos_.x) + std::fabs(p.y - fcWalkPos_.y) > 0.15f) { fcWalkAt_ = now, fcWalkPos_ = p; return; }
    if (now < fcWalkAt_ + 1000) return;
    fcWalkAt_ = 0, ++fcWalkTry_;
    const float lr = exists_("GET_CONTROL_NORMAL") ? A::GET_CONTROL_NORMAL(0, HashName32("INPUT_MOVE_LR")) : 9.0f, ud = exists_("GET_CONTROL_NORMAL") ? A::GET_CONTROL_NORMAL(0, HashName32("INPUT_MOVE_UD")) : 9.0f;
    char b[260]; std::snprintf(b, sizeof(b), "trainer: free camera: you do not walk (try %d): frozen %d (by %s), the game reads the keys as %.2f %.2f, stood still by %s", fcWalkTry_,
                               exists_("_IS_ENTITY_FROZEN") ? static_cast<int>(A::_IS_ENTITY_FROZEN(ctx_.ped)) : -1, FrzWho(ctx_.ped).c_str(), lr, ud, fcWalkTry_ == 1 ? "a job? ended again" : "something else: all jobs ended"); Log(b);
    FrzSet(ctx_.ped, false);
    if (fcWalkTry_ == 1 && exists_("CLEAR_PED_TASKS")) A::CLEAR_PED_TASKS(ctx_.ped, true, false);
    if (fcWalkTry_ == 2 && exists_("CLEAR_PED_TASKS_IMMEDIATELY")) A::CLEAR_PED_TASKS_IMMEDIATELY(ctx_.ped, false, true);
    FcBlock(true);
}
struct StudioIceState { bool key = false, hold = false, ran = false, ours = false; Ref held{}, who{}; std::uint64_t task = 0; int said = -1, people = -1; } si_;
bool StudioPause(bool stop, bool again) {
    static unsigned char* base = nullptr;
    static int ok = 0;
    if (!ok) {
        unsigned long long size = 0;
        base = vicat::TitleBase(&size);
        static constexpr unsigned char kSet[7] = {0x08, 0x0D, 0xE2, 0xF8, 0x21, 0x05, 0xC3}, kOff[9] = {0xF6, 0xD1, 0x20, 0x0D, 0xD0, 0xF8, 0x21, 0x05, 0xC3}, kLock[8] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53}, kFree[8] = {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A},
                                       kRead[7] = {0x80, 0x3D, 0xD1, 0xAB, 0x4C, 0x02, 0x00},
                                       kStop[15] = {0xC6, 0x05, 0x23, 0xF8, 0x21, 0x05, 0x01, 0xC6, 0x05, 0x1D, 0xF8, 0x21, 0x05, 0x00, 0xC3}, kGo[15] = {0xC6, 0x05, 0x13, 0xF8, 0x21, 0x05, 0x00, 0xC6, 0x05, 0x0D, 0xF8, 0x21, 0x05, 0x01, 0xC3};
        ok = base && size > 0x0ABBE300u && !std::memcmp(base + 0x02226A50u, kStop, 15) && !std::memcmp(base + 0x02226A60u, kGo, 15) && !std::memcmp(base + 0x02226990u, kSet, 7) && !std::memcmp(base + 0x022269A0u, kOff, 9) && !std::memcmp(base + 0x4B40u, kLock, 8) && !std::memcmp(base + 0x04D9DAB0u, kFree, 8) &&
             !std::memcmp(base + 0x04F7B6A0u, kRead, 7) ? 1 : -1;
        if (ok < 0) Log("trainer: photo studio: another build of the game, its time can't be let go");
    }
    if (ok < 0) return false;
    void* lock = base + 0x07446280u;
    reinterpret_cast<void (*)(void*)>(base + 0x4B40u)(lock);
    const int asked = *reinterpret_cast<volatile int*>(base + 0x074462F0u);
    const bool is = (*reinterpret_cast<volatile unsigned char*>(base + 0x07446278u) & 1) != 0, can = asked > 0;
    if (can && is != stop) reinterpret_cast<void (*)(unsigned char)>(base + (stop ? 0x02226990u : 0x022269A0u))(1);
    reinterpret_cast<void (*)(void*)>(base + 0x04D9DAB0u)(lock);
    const bool menu = *reinterpret_cast<volatile unsigned char*>(base + 0x0ABBE2E0u) != 0;
    if (!stop && menu) reinterpret_cast<void (*)()>(base + 0x02226A60u)(), si_.ours = false;
    if (stop && again && !menu && !can) reinterpret_cast<void (*)()>(base + 0x02226A50u)(), si_.ours = true;
    return true;
}
void StudioIce(std::uint64_t now) {
    StudioIceState& s = si_;
    Feature* f = Find("leo.freezestudio");
    const bool open = StudioOn() && wardhook::phCamAt.load() && now - wardhook::phCamAt.load() < 1000;
    const bool key = open && !(hkMenu_ && hkMenu_->IsOpen()) && mny::Key('T');
    if (key && !s.key && f) f->on = !f->on;
    s.key = key;
    if (!open) {
        s.said = s.people = -1;
        skyhook::liveUntil.store(0);
        if (s.ours && !StudioOn()) StudioPause(false, false);
        if (s.hold && !StudioOn()) {
            fcRestWho_ = s.held, fcRestPed_ = s.task ? s.who : Ref{}, fcRest_ = phFocus_ ? now + 500 : 1;
            s = StudioIceState{};
        }
        return;
    }
    const bool run = f && !f->on;
    if (const Feature* rain = Find("leo.studiorain"); !run && rain && rain->on) skyhook::rainUntil.store(now + 700);
    const bool did = StudioPause(!run, s.ran && !wardhook::phClose.load());
    s.ran = run;
    skyhook::liveUntil.store(run && did ? now + 700 : 0);
    if (skyhook::liveReady.load() && skyhook::peopleForStudio && !wardhook::phClose.load() && s.people != static_cast<int>(run)) {
        if (run || s.people >= 0) skyhook::peopleForStudio(!run), Log(run ? "trainer: photo studio: people move as in normal play" : "trainer: photo studio: people as the studio has them");
        s.people = run;
    }
    if (s.said != static_cast<int>(run)) {
        s.said = run;
        Log(!did ? "trainer: photo studio: the game's time could not be changed" : run ? "trainer: photo studio: time runs" : "trainer: photo studio: time stands still");
        if (!did && run) WswSay("PHOTO STUDIO: TIME CAN'T RUN RIGHT NOW", 3000);
    }
    if (!run && !s.hold) return;
    if (!Valid(ctx_.ped)) return;
    if (!s.hold || !Same(s.who, ctx_.ped)) {
        if (s.hold && A::DOES_ENTITY_EXIST(s.held)) FrzSet(s.held, false);
        s.hold = true, s.who = ctx_.ped, s.held = ctx_.Target(), s.task = 0;
        FrzSet(s.held, true);
    }
    if (run && !s.task && !ctx_.inVehicle && exists_("TASK_STAND_STILL") && exists_("CLEAR_PED_TASKS") && !(exists_("IS_PED_SWIMMING") && A::IS_PED_SWIMMING(ctx_.ped)) && !(exists_("IS_ENTITY_IN_AIR") && A::IS_ENTITY_IN_AIR(ctx_.ped)))
        A::TASK_STAND_STILL(ctx_.ped, -1), s.task = now;
    if (!run) return;
    static std::vector<std::uint32_t> off, act;
    if (off.empty())
        for (const char* n : kAllInputNames) {
            bool keep = false, does = false;
            for (const char* k : {"LOOK", "FRONTEND", "CURSOR", "GAME_MENU", "CAMERA", "PHOTO"}) keep = keep || std::strstr(n, k);
            for (const char* k : {"ATTACK", "MELEE", "JUMP", "SPRINT", "COVER", "RELOAD", "DUCK", "WEAPON", "_VEH_", "INPUT_ENTER", "PHONE", "INPUT_AIM"}) does = does || std::strstr(n, k);
            if (!keep) off.push_back(HashName32(n));
            if (!keep && does) act.push_back(HashName32(n));
        }
    for (const std::uint32_t k : wardhook::phShown.load() ? act : off) A::DISABLE_CONTROL_ACTION(0, k, false);
}
std::uint64_t spAt_ = 0, spNext_ = 0;
int spWas_ = 0;
void StudioPad(std::uint64_t now) {
    const float dt = spAt_ && now - spAt_ < 200 ? static_cast<float>(now - spAt_) * 0.001f : 0.0f;
    spAt_ = now;
    const unsigned b = mny::ReadPad().buttons;
    const bool on = StudioOn() && !wardhook::phShown.load() && !(hkMenu_ && hkMenu_->IsOpen()) && mny::GameFocused() && !(b & 0x0300u) && !dpHeld_ && now >= hkPadAt_ + 100;
    if (!on) { spWas_ = 0; return; }
    const auto held = [b](unsigned bit, int key) { return (b & bit) || mny::Key(key) ? 1 : 0; };
    const int zoom = held(1u, VK_UP) - held(2u, VK_DOWN), pace = held(8u, VK_RIGHT) - held(4u, VK_LEFT);
    if (zoom) wardhook::phZoom.store(std::clamp(wardhook::phZoom.load() * std::exp(-0.9f * dt * static_cast<float>(zoom)), 0.06f, 2.5f));
    if (pace && (pace != spWas_ || now >= spNext_)) FcPace(pace), spNext_ = now + (pace != spWas_ ? 400 : 120);
    spWas_ = pace;
}
std::uint64_t phFocusAt_ = 0;
void StudioTick() {
    {
        const std::uint64_t now = GetTickCount64();
        MechBayTick(now);
        const bool live = wardhook::phCamAt.load() && now - wardhook::phCamAt.load() < 1000;
        if (exists_("GET_CLOCK_HOURS") && exists_("GET_CLOCK_MINUTES")) skyhook::hour.store(static_cast<float>(A::GET_CLOCK_HOURS()) + static_cast<float>(A::GET_CLOCK_MINUTES()) / 60.0f);
        if (const Feature* b = Find("mech.bright")) skyhook::mechAdd.store(b->f);
        if (const Feature* l = Find("mech.lamps")) skyhook::mechLight.store(l->on);
        wardhook::phStick.store(noclipInput_), wardhook::phSpeed.store(FcVal("leo.freespeed", 15.0f)), wardhook::phTurn.store(FcVal("leo.freeturn", 1.0f)), wardhook::phPadX.store(flypad::rx.load()), wardhook::phPadY.store(flypad::ry.load());
        if (!fc_.on && !fc_.asked && !wardhook::StudioLive()) FcListen(false);
        if ((live || phFocus_) && now >= phFocusAt_ && exists_("SET_FOCUS_POS_AND_VEL") && exists_("CLEAR_FOCUS") && Valid(ctx_.ped)) {
            phFocusAt_ = now + 500;
            const Vec3 p = A::GET_ENTITY_COORDS(ctx_.ped, false), at = V(wardhook::phX.load(), wardhook::phY.load(), wardhook::phZ.load());
            const float x = p.x - at.x, y = p.y - at.y, z = p.z - at.z, d2 = x * x + y * y + z * z;
            if (live && d2 > 60.0f * 60.0f) A::SET_FOCUS_POS_AND_VEL(at, V(0.0f, 0.0f, 0.0f)), phFocus_ = true;
            else if (phFocus_ && (!live || d2 < 45.0f * 45.0f)) A::CLEAR_FOCUS(), phFocus_ = false;
        }
    }
    StudioPad(GetTickCount64());
    StudioIce(GetTickCount64());
    FcAfter(GetTickCount64());
    if (!StudioOn()) wardhook::phClose.store(false);
    if (const int s = wardhook::phSay.exchange(0)) WswSay(s == 1 ? "ARROWS AND ENTER = MENU, W A S D AND THE MOUSE = CAMERA. N = MOVE THE LIGHTS" : "LIGHTS: W A S D AND THE MOUSE MOVE THEM. N = BACK TO THE MENU AND THE CAMERA", 3500);
    const int r = wardhook::phDone.exchange(0);
    if (!r) return;
    if (r == 1) WswSay("FREE CAMERA: W A S D AND THE MOUSE FLY, D-PAD OR ARROWS = ZOOM AND SPEED, T = FREEZE OR RUN, H = MENU", 5000);
    else WswSay(r == -4 ? "FREE CAMERA: THE GAME DOES NOT ALLOW THE PHOTO STUDIO RIGHT NOW" : r == -1 ? "FREE CAMERA: THE STORY IS NOT READY YET, TRY AGAIN" : "FREE CAMERA: THE PHOTO STUDIO DID NOT OPEN (see shvi.log)", 4000);
}
static bool StudioOn() { const std::uint64_t seen = wardhook::phSeen.load(); return wardhook::phRun.load() && seen && GetTickCount64() - seen < 1000; }
void FcFeatures() {
    using C = Category;
    Action(C::Misc, "leo.studio", "Free camera", {}, [this](Ctx&, Feature&) {
        if (StudioOn()) { wardhook::phClose.store(true); WswSay("FREE CAMERA: CLOSED", 2000); return; }
        if (wardhook::phAsk.load()) return;
        if (!wardhook::studioOpen || !wardhook::askReady.load()) { WswSay("FREE CAMERA: NOT POSSIBLE ON THIS BUILD (see shvi.log)"); return; }
        if (gsStage_ || wardhook::menuUp.load() || wardhook::shopScreen.load()) { WswSay("FREE CAMERA: CLOSE THE OTHER SCREEN FIRST"); return; }
        if (Feature* f = Find("leo.freecam"); f && f->on) f->on = false, FcEnd();
        wardhook::menuClose.store(true);
        phNext_ = GetTickCount64() + 6000;
    });
    Toggle(C::Misc, "leo.freezestudio", "Freeze time in the Photo Studio", {"FREEZE_ENTITY_POSITION"}, Hold::None, [](Ctx&, Feature&) {}).on = true;
    Toggle(C::Misc, "leo.studiorain", "Rain keeps falling while time is frozen", {"FREEZE_ENTITY_POSITION"}, Hold::None, [](Ctx&, Feature&) {}).on = true;
    Toggle(C::Misc, "leo.freecam", "Freecam2", {"CREATE_CAMERA", "SET_CAM_ACTIVE", "SET_CAM_COORD", "SET_CAM_ROT", "RENDER_SCRIPT_CAMS", "DESTROY_CAM", "DOES_CAM_EXIST", "FREEZE_ENTITY_POSITION"}, Hold::Frame,
           [this](Ctx& c, Feature& f) { FcTick(c, f); }).guess = true;
    Toggle(C::Misc, "leo.freezecam", "Freeze time in Freecam2", {"SET_TIME_SCALE"}, Hold::None, [](Ctx&, Feature&) {});
    Toggle(C::Misc, "leo.hidehud", "Hide the HUD", {}, Hold::None, [](Ctx&, Feature& f) { hudhide::want.store(f.on); });
    Toggle(C::Misc, "leo.freehide", "Hide my character in Freecam2", {"SET_ENTITY_VISIBLE"}, Hold::None, [](Ctx&, Feature&) {});
    OeFeatures();
    Float(C::Misc, "leo.freespeed", "Camera speed (m/s)", {}, 15.0f, 1.0f, 120.0f, 1.0f, [](Ctx&, Feature&) {});
    Float(C::Misc, "leo.freeturn", "Camera mouse speed", {}, 1.0f, 0.2f, 3.0f, 0.1f, [](Ctx&, Feature&) {});
    Float(C::Misc, "leo.freefov", "Camera zoom (50 = normal)", {}, 50.0f, 10.0f, 110.0f, 5.0f, [](Ctx&, Feature&) {});
    Float(C::Misc, "leo.freetilt", "Camera tilt", {}, 0.0f, -90.0f, 90.0f, 5.0f, [](Ctx&, Feature&) {});
    Action(C::Misc, "leo.freego", "Bring me to Freecam2", {"SET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
        if (!fc_.on) { WswSay("SWITCH FREECAM2 ON FIRST"); return; }
        const Vec3 to = fc_.pos;
        if (Feature* f = Find("leo.freecam")) f->on = false;
        FcEnd(), fcRest_ = 1, FcLetGo(GetTickCount64() + 60000);
        StartSafeTeleport(c, "free camera", to);
    });
}
