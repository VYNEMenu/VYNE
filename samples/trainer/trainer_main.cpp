#include <windows.h>
#include <wincodec.h>
#include <map>
#include <cmath>
#include "trainer_bodycam.h"
#include "trainer.hpp"
namespace vyneknown = trainer::vyneknown;
namespace { unsigned MechRealPart(unsigned id); }
#include "trainer_vi_cosall.inc"
#include "trainer_cos_extra.inc"

#include <MinHook.h>
#include "trainer_hookbatch.hpp"
#include <intrin.h>
#include <utility>

#include <shvi/platform.h>
#include <shvi/vi_ui.hpp>

#include <atomic>
#include <mutex>
#include <unordered_set>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::uint32_t NowMs() {
    using namespace std::chrono;
    return static_cast<std::uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

shvi::ui::InputQueue g_input;
std::string HkRow(const shvi::ui::Menu& m) {
    const auto& v = m.Current().Items();
    const int c = m.Cursor();
    if (!m.IsOpen() || c < 0 || c >= static_cast<int>(v.size())) return {};
    const auto& it = v[static_cast<std::size_t>(c)];
    if (!it.id.empty() || it.kind != shvi::ui::Item::Button || it.dim || it.label.rfind("Search", 0) == 0) return it.id;
    const std::string page = m.Current().Title();
    if (page == "Hotkeys" || page == "Hotkey" || page == "Keys of this menu" || page == "Add a hotkey" || page == "Favourites") return {};
    char b[24];
    std::snprintf(b, sizeof(b), "row:%x", shvi::ui::Menu::RowHash(page, it.label));
    return b;
}
std::atomic<int> g_forward{0}, g_back{0};

std::atomic<bool> g_searching{false};
std::atomic<bool> g_rootFilter{false};
std::mutex g_typedLock;
std::string g_typed;
std::atomic<bool> g_keyUsed{false};
bool WardSearchStep(unsigned long long scr, bool mayType, std::string& chars);
bool g_wardTyping = false;
std::string g_wardChars;
void OnKey(std::uint32_t vk, int isDown, void* user) {
    if (isDown) g_keyUsed = true;
    if (g_searching.load()) {
        char ch = 0;
        if (vk == 0x08 || vk == 0x0D || vk == 0x1B || vk == 0x09) ch = static_cast<char>(vk);
        else if (vk == 0x26) ch = 1;
        else if (vk == 0x28) ch = 2;
        else if (vk == 0x25) ch = 3;
        else if (vk == 0x27) ch = 4;
        else if (vk == 0x21) ch = 5;
        else if (vk == 0x22) ch = 6;
        else if (vk >= 0x60 && vk <= 0x69) {
            static const char kPad[10] = {0x1B, 0, 2, 6, 3, 0x0D, 4, 0, 1, 5};
            ch = kPad[vk - 0x60];
            if (!ch) return;
        }
        else if ((vk == 'V' && (GetAsyncKeyState(VK_CONTROL) & 0x8000)) || (vk == 0x2D && (GetAsyncKeyState(VK_SHIFT) & 0x8000))) ch = 0x16;
        else if (vk != 0x10 && vk != 0x11 && vk != 0x12 && vk != 0x14) {
            BYTE ks[256] = {};
            if (GetAsyncKeyState(VK_SHIFT) & 0x8000) ks[VK_SHIFT] = 0x80;
            if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 1;
            wchar_t w[4] = {};
            const int n = ToUnicode(vk, MapVirtualKeyW(vk, MAPVK_VK_TO_VSC), ks, w, 4, 0);
            if (n == 1 && w[0] >= 0x20 && w[0] < 0x7F) ch = static_cast<char>(w[0]);
        }
        if (ch) {
            if (isDown) { std::lock_guard<std::mutex> g(g_typedLock); g_typed += ch; }
            return;
        }
    } else if (g_rootFilter.load()) {
        char ch = 0;
        if (vk == 0x08) ch = 0x08;
        else if (vk == 0x1B || vk == 0x60) ch = 0x1B;
        else if (!(vk >= 0x61 && vk <= 0x69) && vk != 0x10 && vk != 0x11 && vk != 0x12 && vk != 0x14 && vk != 0x0D && vk != 0x09 &&
                 vk != 0x26 && vk != 0x28 && vk != 0x25 && vk != 0x27 && vk != 0x21 && vk != 0x22) {
            BYTE ks[256] = {};
            if (GetAsyncKeyState(VK_SHIFT) & 0x8000) ks[VK_SHIFT] = 0x80;
            if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 1;
            wchar_t w[4] = {};
            const int n = ToUnicode(vk, MapVirtualKeyW(vk, MAPVK_VK_TO_VSC), ks, w, 4, 0);
            if (n == 1 && w[0] >= 0x20 && w[0] < 0x7F) ch = static_cast<char>(w[0]);
        }
        if (ch) {
            if (isDown) { std::lock_guard<std::mutex> g(g_typedLock); g_typed += ch; }
            return;
        }
    }
    if (vk == 'W' || vk == shvi::ui::vk::Numpad9) g_forward = isDown ? 1 : 0;
    if (vk == 'S' || vk == shvi::ui::vk::Numpad3) g_back = isDown ? 1 : 0;
    shvi::ui::InputQueue::OnKey(vk, isDown, user);
}

struct Pad {
#ifdef _WIN32
    struct State { unsigned long packet; unsigned short buttons; unsigned char lt, rt; short lx, ly, rx, ry; };
    struct EnginePad { unsigned short buttons; unsigned char lt, rt; short lx, ly, rx, ry; };
    using GetStateFn = unsigned long(__stdcall*)(unsigned long, State*);
    GetStateFn get = nullptr;
    bool tried = false;
#endif
    enum : unsigned { Up = 0x0001, Down = 0x0002, Left = 0x0004, Right = 0x0008, View = 0x0020, LB = 0x0100, RB = 0x0200, LT = 0x0400, RT = 0x0800, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
    enum Mode { Walk, Bar, Box, Browser };
    unsigned last = 0, tabs = 0;
    bool mute = false, recent = false;
    int heldDir = 0;
    int letter = -1;
    Mode mode = Walk;
    std::uint32_t nextRepeat = 0;

    static void Type(char c) { std::lock_guard<std::mutex> g(g_typedLock); g_typed += c; }
    void Letter(int step) {
        static constexpr char k[] = "abcdefghijklmnopqrstuvwxyz0123456789 ";
        constexpr int n = static_cast<int>(sizeof(k)) - 1;
        if (letter >= 0) Type(0x08), letter = (letter + step + n) % n; else letter = step < 0 ? n - 1 : 0;
        Type(k[letter]);
    }
    void Poll(std::uint32_t now, bool menuOpen, Mode m, unsigned open, std::vector<shvi::ui::Action>& out) {
#ifdef _WIN32
        if (!tried) {
            tried = true;
            for (const char* dll : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"}) {
                if (HMODULE mod = LoadLibraryA(dll)) {
                    get = reinterpret_cast<GetStateFn>(GetProcAddress(mod, "XInputGetState"));
                    if (get) break;
                }
            }
        }
        State s{};
        bool have = false;
        for (unsigned long i = 0; get && i < 4 && !have; ++i) have = get(i, &s) == 0;
        if (!have) s = State{};
        using EngineFn = unsigned(__cdecl*)(EnginePad*);
        static const EngineFn engine = reinterpret_cast<EngineFn>(EngineExport("vyne_pad_state"));
        EnginePad e{};
        if (engine && engine(&e)) {
            s.buttons |= e.buttons, s.lt = std::max(s.lt, e.lt), s.rt = std::max(s.rt, e.rt);
            if (!s.lx && !s.ly) s.lx = e.lx, s.ly = e.ly;
            if (!s.rx && !s.ry) s.rx = e.rx, s.ry = e.ry;
            have = true;
        }
        const unsigned b = have ? (s.buttons & 0xF3FFu) | (s.lt > 0x60 ? LT : 0u) | (s.rt > 0x60 ? RT : 0u) : 0u;
        {
            namespace fp = flypad;
            const auto axis = [](short v) { const float f = static_cast<float>(v) / 32767.0f; return std::fabs(f) < 0.2f ? 0.0f : std::clamp((f - (f > 0 ? 0.2f : -0.2f)) / 0.8f, -1.0f, 1.0f); };
            const bool game = have && !menuOpen && !mute;
            fp::lx = have ? axis(s.lx) : 0.0f, fp::ly = have ? axis(s.ly) : 0.0f;
            fp::up = game && (b & RB) ? 1 : 0, fp::down = game && (b & LB) ? 1 : 0;
            fp::fast = have && (b & 0x0040) ? 1 : 0;
            fp::ry = have ? axis(s.ry) : 0.0f, fp::rx = have ? axis(s.rx) : 0.0f;
            fp::btnA = game && (b & A) ? 1 : 0, fp::btnB = game && (b & B) ? 1 : 0;
        }
        if (g_keyUsed.exchange(false)) recent = false;
        if (b) recent = true;
        if (m != mode) mode = m, letter = -1;
        using shvi::ui::Action;
        const unsigned before = last;
        last = b;
        if (mute) { heldDir = 0, tabs = 0; if (!b) mute = false; return; }
        if (open && (b & open) == open && (before & open) != open && m != Box && m != Browser) {
            out.push_back(Action::Open);
            mute = true, heldDir = 0, tabs = 0;
            return;
        }
        if (m == Walk && !menuOpen) { heldDir = 0, tabs = 0; return; }
        const auto pressed = [&](unsigned k) { return (b & k) && !(before & k); };
        const bool typing = m == Bar || m == Box;
        if (m == Walk || m == Bar) {
            if (pressed(A)) out.push_back(Action::Select), letter = -1;
            if (pressed(B)) { if (m == Bar) Type(0x1B); else out.push_back(Action::Back); }
            for (const unsigned k : {static_cast<unsigned>(LB), static_cast<unsigned>(RB)}) {
                if (pressed(k)) tabs |= k;
                if ((tabs & k) && !(b & k)) tabs &= ~k, out.push_back(k == LB ? Action::TabPrev : Action::TabNext);
            }
        } else {
            if (pressed(A)) Type(0x0D);
            if (pressed(B)) Type(0x1B);
            if (pressed(LB)) Type(5);
            if (pressed(RB)) Type(6);
            if (pressed(m == Browser ? static_cast<unsigned>(Y) : static_cast<unsigned>(View))) Type(0x09);
            if (m == Browser && pressed(X)) Type(0x08);
        }
        if (typing) {
            if (pressed(X)) Type(0x08), letter = -1;
            if (pressed(Y)) letter = -1, Letter(1);
        }
        const int dir = (b & (LT | RT)) ? 0 : (b & Up) ? 1 : (b & Down) ? 2 : (b & Left) ? 3 : (b & Right) ? 4 : 0;
        if (dir) tabs = 0;
        const auto move = [&] {
            static const Action kDir[] = {Action::None, Action::Up, Action::Down, Action::Left, Action::Right};
            if (typing && dir > 2) { Letter(dir == 3 ? -1 : 1); return; }
            if (typing) letter = -1;
            if (m == Box || m == Browser) Type(static_cast<char>(dir)); else out.push_back(kDir[dir]);
        };
        if (dir != heldDir) {
            heldDir = dir;
            if (dir) move(), nextRepeat = now + 380;
        } else if (dir && now >= nextRepeat) {
            move();
            nextRepeat = now + (dir <= 2 ? 85 : 120);
        }
#else
        (void)now; (void)menuOpen; (void)m; (void)open; (void)out;
#endif
    }
};
Pad g_pad;

namespace ui = shvi::ui;
struct Mouse {
    float x = -1, y = -1, lastX = -1, lastY = -1;
    bool inside = false, lHeld = false, rHeld = false;
    bool Read() {
        HWND w = GetForegroundWindow();
        DWORD pid = 0;
        if (!w || (GetWindowThreadProcessId(w, &pid), pid != GetCurrentProcessId())) { inside = false; return false; }
        POINT pt; RECT rc;
        if (!GetCursorPos(&pt) || !ScreenToClient(w, &pt) || !GetClientRect(w, &rc) || rc.right <= 0 || rc.bottom <= 0) { inside = false; return false; }
        x = static_cast<float>(pt.x) / static_cast<float>(rc.right);
        y = static_cast<float>(pt.y) / static_cast<float>(rc.bottom);
        inside = x >= 0 && x <= 1 && y >= 0 && y <= 1;
        return inside;
    }
    void Step(ui::Menu& m, std::vector<ui::Action>& actions) {
        const bool l = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0, r = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        const bool lDown = l && !lHeld, rDown = r && !rHeld;
        lHeld = l; rHeld = r;
        if (!m.IsOpen() || !Read()) return;
        const bool moved = std::abs(x - lastX) > 0.0005f || std::abs(y - lastY) > 0.0005f;
        lastX = x; lastY = y;
        const int idx = m.ItemAt(x, y);
        if (moved && idx >= 0) m.Hover(idx);
        if (lDown && idx >= 0) m.Click(idx, x);
        if (rDown && m.OverPanel(x, y)) actions.push_back(ui::Action::Back);
    }
    void Draw(ui::DrawList& out, const ui::Style& st) const {
        if (!inside) return;
        const float h = 0.012f, w = h / st.aspect;
        ui::shape::Round(out, x - w * 0.5f, y - h * 0.5f, w, h, h * 0.5f, ui::Color{255, 255, 255, 235}, ui::Color{255, 255, 255, 235});
        ui::shape::Ring(out, x - w * 0.5f, y - h * 0.5f, w, h, h * 0.5f, 0.002f, st.accent, st.accent2, st.aspect);
    }
};
Mouse g_mouse;

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#include "trainer_shots.inc"
static const bool g_eyeSet = (skyhook::eye = &shots::Eye, true);
static std::atomic<unsigned long long> g_hush{0};
extern "C" __declspec(dllexport) void vyne_hush(unsigned ms) { g_hush.store(GetTickCount64() + std::min(ms, 1000u)); }
namespace vynebanner {
struct Img { int w = 0, h = 0; std::vector<std::uint8_t> px; };
inline std::map<std::string, Img> g_imgs;
inline float g_aspect = 0.0f;
inline bool LoadPng(const std::wstring& path, Img& out) {
    IWICImagingFactory* f = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return false;
    bool ok = false;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* cv = nullptr;
    UINT w = 0, h = 0;
    if (SUCCEEDED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(f->CreateFormatConverter(&cv)) &&
        SUCCEEDED(cv->Initialize(fr, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(cv->GetSize(&w, &h)) && w > 0 && h > 0 && w <= 4096 && h <= 4096) {
        out.w = static_cast<int>(w), out.h = static_cast<int>(h);
        out.px.resize(std::size_t(w) * h * 4);
        ok = SUCCEEDED(cv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.px.size()), out.px.data()));
    }
    if (cv) cv->Release();
    if (fr) fr->Release();
    if (dec) dec->Release();
    f->Release();
    return ok;
}
inline void LoadAll(const std::string& shviDir) {
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    static const char* const kKeys[] = {"home", "player", "story", "weapons", "vehicle", "spawn", "teleport", "time", "weather", "world", "misc",
                                        "settings", "lighting_info", "appearance"};
    int n = 0;
    for (const char* k : kKeys) {
        const std::string p = shviDir + "vyne\\banners\\" + k + ".png";
        Img im;
        if (LoadPng(std::wstring(p.begin(), p.end()), im)) g_imgs[k] = std::move(im), ++n;
    }
    if (SUCCEEDED(co)) CoUninitialize();
    auto it = g_imgs.find("home");
    if (it == g_imgs.end() && !g_imgs.empty()) it = g_imgs.begin();
    if (it != g_imgs.end()) g_aspect = static_cast<float>(it->second.w) / static_cast<float>(it->second.h);
    const std::string msg = "trainer: VYNE banners: " + std::to_string(n) + " of 14 loaded from " + shviDir + "vyne\\banners";
    if (shvi::api() && shvi::api()->log) shvi::api()->log(msg.c_str());
}
inline std::string Key(std::string title) {
    for (auto& c : title) c = c == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return title.empty() ? "home" : title;
}
inline void Draw(const shvi::ui::Menu& m) {
    static std::string shown;
    if (!m.IsOpen() || g_aspect <= 0.0f) return;
    std::string k = Key(m.Section());
    auto it = g_imgs.find(k);
    if (it == g_imgs.end()) it = g_imgs.find("home"), k = "home";
    if (it == g_imgs.end()) return;
    if (k != shown) {
        shvi::invoke<void>(shvi::sdk::EngineHash("UI_IMAGE_SET"), 3, it->second.w, it->second.h, reinterpret_cast<std::uint64_t>(it->second.px.data()));
        shown = k;
    }
    float x = 0, y = 0, w = 0, h = 0;
    m.BannerRect(x, y, w, h);
    if (w <= 0.0f) return;
    shvi::invoke<void>(shvi::sdk::EngineHash("UI_DRAW_IMAGE"), 3, x, y, x + w, y, x + w, y + h, x, y + h, 0xFFFFFFFFu);
}
}

namespace vynevspawner {
struct Cat { bool standout = false; std::string file; std::string slug; };
inline std::map<std::string, Cat> g_cat;
inline std::map<std::string, Cat> g_byName;
inline std::string g_dir;
inline std::string g_photoSlug;
inline vynebanner::Img g_cur;
inline bool g_curStandout = false;

struct Stats {
    bool valid = false;
    float speed = -1, accel = -1, asphalt = -1, offroad = -1, strength = -1;
    int rating = -1, rating2 = -1;
    std::string cls, era, seats, storage, specialist, maker, standoutSet, base;
};
inline std::map<std::string, Stats> g_stats;

inline const char* ClassName(int c) {
    static const char* const k[] = {"Compact", "Sedan", "SUV", "Coupe", "Muscle", "Sports Classic", "Sports", "Super",
                                     "Motorcycle", "Off-Road", "Industrial", "Utility", "Van", "Cycle", "Boat",
                                     "Helicopter", "Plane", "Service", "Emergency", "Military", "Commercial", "Train", "Open Wheel"};
    return (c >= 0 && c < static_cast<int>(sizeof(k) / sizeof(k[0]))) ? k[c] : "Unknown";
}
inline std::string Slug(const std::string& make, const std::string& name) {
    std::string s = make;
    if (!s.empty() && !name.empty()) s += ' ';
    s += name;
    std::string out;
    bool pendingDash = false;
    for (char ch : s) {
        unsigned char u = static_cast<unsigned char>(ch);
        if (u >= 'A' && u <= 'Z') u = static_cast<unsigned char>(u - 'A' + 'a');
        if ((u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')) {
            if (pendingDash && !out.empty()) out += '-';
            out += static_cast<char>(u);
            pendingDash = false;
        } else if (ch == '\'' || ch == '.') {
        } else {
            pendingDash = true;
        }
    }
    return out;
}
inline void LoadCatalogue(const std::string& shviDir) {
    g_dir = shviDir + "vyne\\vehicles\\";
    std::ifstream in(g_dir + "catalogue.json");
    std::string j;
    for (std::string line; std::getline(in, line);) { j += line; j += '\n'; }
    for (const vyneknown::Car& c : vyneknown::kCars) {
        const Cat cat{c.standout, std::string(c.slug) + ".jpg", c.slug};
        g_cat[c.slug] = cat;
        if (const std::string nk = Slug(std::string(), c.name); !nk.empty()) g_byName.emplace(nk, cat);
    }
    std::size_t p = 0;
    const auto NPOS = std::string::npos;
    while ((p = j.find("\"slug\"", p)) != NPOS) {
        std::size_t c1 = j.find(':', p);
        std::size_t q = (c1 == NPOS) ? NPOS : j.find('"', c1 + 1);
        std::size_t q2 = (q == NPOS) ? NPOS : j.find('"', q + 1);
        if (q2 == NPOS) break;
        const std::string slug = j.substr(q + 1, q2 - q - 1);
        const std::size_t nxt = j.find("\"slug\"", q2);
        Cat cat;
        const std::size_t fp = j.find("\"file\"", q2);
        if (fp != NPOS && (nxt == NPOS || fp < nxt)) {
            std::size_t fc = j.find(':', fp), f1 = (fc == NPOS) ? NPOS : j.find('"', fc + 1), f2 = (f1 == NPOS) ? NPOS : j.find('"', f1 + 1);
            if (f2 != NPOS) cat.file = j.substr(f1 + 1, f2 - f1 - 1);
        }
        const std::size_t sp = j.find("\"standout\"", q2);
        if (sp != NPOS && (nxt == NPOS || sp < nxt)) {
            std::size_t sc = j.find(':', sp), end = (sc == NPOS) ? NPOS : j.find_first_of(",}", sc);
            std::size_t tr = (sc == NPOS) ? NPOS : j.find("true", sc);
            cat.standout = (tr != NPOS && (end == NPOS || tr < end));
        }
        std::string disp;
        const std::size_t np = j.find("\"name\"", q2);
        if (np != NPOS && (nxt == NPOS || np < nxt)) {
            std::size_t nc = j.find(':', np), n1 = (nc == NPOS) ? NPOS : j.find('"', nc + 1), n2 = (n1 == NPOS) ? NPOS : j.find('"', n1 + 1);
            if (n2 != NPOS) disp = j.substr(n1 + 1, n2 - n1 - 1);
        }
        if (cat.file.empty()) cat.file = slug + ".jpg";
        cat.slug = slug;
        if (!slug.empty()) {
            g_cat[slug] = cat;
            const std::string nk = Slug(std::string(), disp);
            if (!nk.empty() && g_byName.find(nk) == g_byName.end()) g_byName[nk] = cat;
        }
        p = q2;
    }
    const std::string msg = "trainer: VYNE vehicle photos: catalogue " + std::to_string(g_cat.size()) +
                            " (by-name " + std::to_string(g_byName.size()) + ") from " + g_dir;
    if (shvi::api() && shvi::api()->log) shvi::api()->log(msg.c_str());
}
inline void LoadStats(const std::string& shviDir) {
    std::ifstream in(g_dir + "stats.tsv");
    if (!in) { in.open(shviDir + "vyne\\vehicles\\stats.tsv"); }
    int n = 0;
    std::string all;
    for (const char* l : vyneknown::kCarStats) all += l, all += '\n';
    for (std::string line; std::getline(in, line);) all += line, all += '\n';
    std::istringstream rows(all);
    for (std::string line; std::getline(rows, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f;
        std::size_t start = 0;
        for (;;) {
            std::size_t t = line.find('\t', start);
            f.push_back(line.substr(start, t == std::string::npos ? std::string::npos : t - start));
            if (t == std::string::npos) break;
            start = t + 1;
        }
        if (f.size() < 8 || f[0].empty()) continue;
        auto fnum = [](const std::string& s) -> float { try { return s.empty() ? -1.0f : std::stof(s); } catch (...) { return -1.0f; } };
        auto inum = [](const std::string& s) -> int { try { return s.empty() ? -1 : std::stoi(s); } catch (...) { return -1; } };
        Stats s;
        s.speed = fnum(f[1]); s.accel = fnum(f[2]); s.asphalt = fnum(f[3]); s.offroad = fnum(f[4]); s.strength = fnum(f[5]);
        s.rating = inum(f[6]); s.rating2 = inum(f[7]);
        if (f.size() > 8)  s.cls = f[8];
        if (f.size() > 9)  s.era = f[9];
        if (f.size() > 10) s.seats = f[10];
        if (f.size() > 11) s.storage = f[11];
        if (f.size() > 12) s.specialist = f[12];
        if (f.size() > 13) s.maker = f[13];
        if (f.size() > 14) s.standoutSet = f[14];
        if (f.size() > 15) s.base = f[15];
        s.valid = true;
        g_stats[f[0]] = s;
        ++n;
    }
    const std::string msg = "trainer: VYNE vehicle stats: " + std::to_string(n) + " from stats.tsv";
    if (shvi::api() && shvi::api()->log) shvi::api()->log(msg.c_str());
}
inline std::string StripYear(const std::string& norm) {
    std::size_t d = norm.rfind('-');
    if (d != std::string::npos && d + 1 < norm.size()) {
        bool allDigit = true;
        for (std::size_t i = d + 1; i < norm.size(); ++i) if (norm[i] < '0' || norm[i] > '9') { allDigit = false; break; }
        if (allDigit) return norm.substr(0, d);
    }
    return norm;
}
inline const Cat* Lookup(const std::string& make, const std::string& name, const std::string& spawnname, std::string& slugOut) {
    const std::string nName = Slug(std::string(), name);
    const std::string nSpawn = Slug(std::string(), spawnname);
    for (const auto* idx : {&g_byName, &g_cat}) {
        if (nName.empty()) break;
        auto it = idx->find(nName);
        if (it != idx->end()) { slugOut = it->second.slug.empty() ? nName : it->second.slug; return &it->second; }
    }
    for (const auto* idx : {&g_cat, &g_byName}) {
        if (nSpawn.empty()) break;
        auto it = idx->find(nSpawn);
        if (it != idx->end()) { slugOut = it->second.slug.empty() ? nSpawn : it->second.slug; return &it->second; }
    }
    const std::string nY = StripYear(nName);
    if (!nY.empty() && nY != nName) {
        for (const auto* idx : {&g_byName, &g_cat}) {
            auto it = idx->find(nY);
            if (it != idx->end()) { slugOut = it->second.slug.empty() ? nY : it->second.slug; return &it->second; }
        }
    }
    const std::string nMk = Slug(make, name);
    if (!nMk.empty()) {
        auto it = g_cat.find(nMk);
        if (it != g_cat.end()) { slugOut = nMk; return &it->second; }
    }
    return nullptr;
}
inline const char* ClassFromLabel(const char* labelC) {
    static std::string out;
    out.clear();
    std::string s = labelC ? labelC : "";
    if (!s.empty() && s[0] == '[') { const auto e = s.find("] "); if (e != std::string::npos) s.erase(0, e + 2); }
    std::string spawn;
    const auto op = s.rfind('(');
    if (op != std::string::npos) { const auto cp = s.find(')', op); if (cp != std::string::npos) spawn = s.substr(op + 1, cp - op - 1); s.erase(op); }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    std::string slug;
    const Cat* cat = Lookup(std::string(), s, spawn, slug);
    if (cat && !slug.empty()) { auto it = g_stats.find(slug); if (it != g_stats.end() && it->second.valid) out = it->second.cls; }
    return out.c_str();
}
inline bool StandoutLabel(const char* labelC) {
    std::string s = labelC ? labelC : "", spawn, slug;
    if (!s.empty() && s[0] == '[') { const auto e = s.find("] "); if (e != std::string::npos) s.erase(0, e + 2); }
    const auto op = s.rfind('(');
    if (op != std::string::npos) { const auto cp = s.find(')', op); if (cp != std::string::npos) spawn = s.substr(op + 1, cp - op - 1); s.erase(op); }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    const Cat* cat = Lookup(std::string(), s, spawn, slug);
    return cat && cat->standout;
}
inline void EnsureImage(const std::string& slug, const Cat& cat) {
    if (slug == g_photoSlug) return;
    g_photoSlug = slug;
    g_curStandout = cat.standout;
    g_cur = vynebanner::Img{};
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const std::string path = g_dir + cat.file;
    const bool ok = vynebanner::LoadPng(std::wstring(path.begin(), path.end()), g_cur);
    if (SUCCEEDED(co)) CoUninitialize();
    if (ok && g_cur.w > 0 && g_cur.h > 0)
        shvi::invoke<void>(shvi::sdk::EngineHash("UI_IMAGE_SET"), 2, g_cur.w, g_cur.h, reinterpret_cast<std::uint64_t>(g_cur.px.data()));
    else
        g_cur.w = 0;
}
inline constexpr float kBandH = 0.212f;

inline void Draw(const shvi::ui::Menu& m, shvi::ui::Backend& backend, const shvi::ui::Style& st,
                 const std::string& make, const std::string& name, const std::string& spawnname,
                 int cls, int seats, int value, bool preview = false) {
    using shvi::ui::Color;
    if (!preview && !m.IsOpen()) return;

    std::string slug;
    const Cat* cat = Lookup(make, name, spawnname, slug);
    if (cat) EnsureImage(slug, *cat);
    else { g_photoSlug.clear(); g_cur.w = 0; g_curStandout = false; }

    const Stats* sd = nullptr;
    if (cat && !slug.empty()) { auto it = g_stats.find(slug); if (it != g_stats.end() && it->second.valid) sd = &it->second; }

    {
        static std::string lastKey;
        const std::string key = make + "|" + name + "|" + spawnname;
        if (key != lastKey) {
            lastKey = key;
            const std::string msg = "trainer: vspawner: name=\"" + name + "\" spawn=\"" + spawnname + "\" (make \"" + make + "\") " +
                                    (cat ? ("-> MATCH " + slug + (sd ? " (stats)" : " (no stats)"))
                                         : "-> NO MATCH (tried name='" + Slug(std::string(), name) + "' spawn='" + Slug(std::string(), spawnname) + "')");
            if (shvi::api() && shvi::api()->log) shvi::api()->log(msg.c_str());
        }
    }

    auto text = [&](const std::string& s, float tx, float ty, float sc, Color c, bool bold) {
        shvi::ui::DrawCmd d;
        d.kind = shvi::ui::DrawCmd::Text;
        d.text = s;
        d.scale = sc;
        if (bold) d.font = shvi::ui::font::Bold;
        d.color = c;
        d.x = tx;
        d.y = ty;
        backend.Draw(d);
    };

    auto pick = [](const std::string& a, const std::string& b) { return !a.empty() ? a : b; };
    const Color kAccent{st.accent.r, st.accent.g, st.accent.b, 255};
    const Color kDim{150, 155, 168, 255}, kText{228, 231, 238, 255}, kFaint{120, 125, 140, 255};

    float mpx = 0, mpy = 0, mpw = 0, mph = 0, mpr = 0;
    m.PanelRect(mpx, mpy, mpw, mph, mpr);
    if (!preview && mpw <= 0.0f) return;

    const float pad = 0.013f, gap = 0.010f;
    const float sW = 0.330f;
    const bool menuLeft = (mpx + mpw * 0.5f) < 0.5f;
    float sX = menuLeft ? (mpx + mpw + gap) : (mpx - gap - sW);
    if (preview) sX = 0.020f;
    if (sX < 0.006f) sX = 0.006f;
    if (sX + sW > 0.994f) sX = 0.994f - sW;
    const float sY = preview ? 0.085f : mpy;

    const float innerW = sW - pad * 2.0f;
    const float imgH = preview ? 0.0f : innerW * (9.0f / 16.0f) * st.aspect;
    const float titleBlock = 0.022f + 0.040f + 0.007f;
    const float statRowH = 0.040f, statsBlock = 0.024f + statRowH * 5.0f;
    const float infoRowH = 0.024f;
    const int infoN = 1   + 1   + (sd ? 3 : 0) + (sd && sd->rating >= 0 ? 1 : 0);
    const float infoBlock = 0.006f + infoRowH * infoN;
    const float sH = pad + imgH + 0.010f + titleBlock + statsBlock + 0.008f + infoBlock + pad;

    shvi::ui::DrawList bg;
    shvi::ui::shape::Round(bg, sX, sY, sW, sH, 0.008f, Color{12, 13, 19, 236}, Color{8, 9, 14, 244}, st.aspect, 10, 1);
    shvi::ui::shape::Ring(bg, sX, sY, sW, sH, 0.008f, 0.0012f, Color{st.accent.r, st.accent.g, st.accent.b, 120},
                          Color{st.accent.r, st.accent.g, st.accent.b, 120}, st.aspect, 10);
    shvi::ui::Submit(backend, bg);

    const float ix = sX + pad;
    float cy = sY + pad;

    if (!preview) {
        shvi::ui::DrawList pbg;
        shvi::ui::shape::Round(pbg, ix, cy, innerW, imgH, 0.006f, Color{18, 20, 28, 255}, Color{13, 14, 20, 255}, st.aspect, 6, 1);
        shvi::ui::Submit(backend, pbg);
        if (g_cur.w > 0 && g_cur.h > 0) {
            const float imgA = static_cast<float>(g_cur.w) / static_cast<float>(g_cur.h);
            float dw = imgH * imgA / st.aspect, dh = imgH;
            if (dw > innerW) { dw = innerW; dh = innerW * st.aspect / imgA; }
            const float ox = ix + (innerW - dw) * 0.5f, oy = cy + (imgH - dh) * 0.5f;
            shvi::invoke<void>(shvi::sdk::EngineHash("UI_DRAW_IMAGE"), 2, ox, oy, ox + dw, oy, ox + dw, oy + dh, ox, oy + dh, 0xFFFFFFFFu);
        } else {
            text(cat ? "(loading image)" : "(no image)", ix + 0.010f, cy + imgH * 0.5f - 0.008f, 0.15f, kFaint, false);
        }
        if (g_curStandout)
            text("STANDOUT", ix + 0.006f, cy + 0.006f, 0.13f, Color{255, 196, 70, 255}, true);
        cy += imgH + 0.010f;
    } else {
        text("LIVE 3D PREVIEW", ix, cy, 0.17f, kAccent, true);
        cy += 0.030f;
    }

    std::string MK = (sd && !sd->maker.empty()) ? sd->maker : make;
    for (auto& ch : MK) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    std::string NM = name.empty() ? spawnname : name;
    for (auto& ch : NM) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    if (!MK.empty()) { text(MK, ix, cy, 0.17f, kDim, false); cy += 0.022f; }
    text(shvi::ui::FitText(NM, innerW, 0.36f, shvi::ui::font::Bold, st), ix, cy, 0.36f, kAccent, true);
    cy += 0.040f + 0.007f;

    text("STATISTICS", ix, cy, 0.165f, kDim, true);
    cy += 0.024f;
    static const char* const kBar[] = {"Speed", "Acceleration", "Asphalt Handling", "Off-Road Handling", "Strength"};
    const float val[5] = { sd ? sd->speed : -1, sd ? sd->accel : -1, sd ? sd->asphalt : -1, sd ? sd->offroad : -1, sd ? sd->strength : -1 };
    const float numW = 0.030f;
    for (int i = 0; i < 5; ++i) {
        const float rowY = cy + i * statRowH;
        text(kBar[i], ix, rowY, 0.20f, Color{214, 218, 228, 255}, false);
        const float barY = rowY + 0.0215f, thb = 0.011f;
        const float tw = innerW - numW;
        shvi::ui::DrawList bar;
        shvi::ui::shape::Round(bar, ix, barY, tw, thb, thb * 0.5f, Color{40, 43, 56, 235}, Color{30, 32, 42, 235}, st.aspect, 6, 1);
        if (val[i] >= 0.0f) {
            const float frac = std::min(1.0f, std::max(0.03f, val[i] / 10.0f));
            shvi::ui::shape::Round(bar, ix, barY, tw * frac, thb, thb * 0.5f,
                                   Color{236, 72, 153, 255}, Color{147, 77, 240, 255}, st.aspect, 6, 1);
        }
        shvi::ui::Submit(backend, bar);
        char num[8];
        if (val[i] >= 0.0f) std::snprintf(num, sizeof(num), "%.1f", static_cast<double>(val[i]));
        else { num[0] = '-'; num[1] = '-'; num[2] = 0; }
        text(num, ix + innerW - shvi::ui::TextWidth(num, 0.225f, shvi::ui::font::Bold, st), rowY - 0.001f, 0.225f,
             val[i] >= 0.0f ? kText : kFaint, true);
    }
    cy += statRowH * 5.0f + 0.012f;

    auto infoPair = [&](const std::string& k, const std::string& v, bool strong) {
        text(k, ix, cy, 0.175f, kDim, false);
        const std::string vv = shvi::ui::FitText(v, innerW * 0.58f, 0.19f, shvi::ui::font::Bold, st);
        text(vv, ix + innerW - shvi::ui::TextWidth(vv, 0.19f, shvi::ui::font::Bold, st), cy, 0.19f, strong ? kAccent : kText, true);
        cy += infoRowH;
    };
    infoPair("Type", sd && !sd->cls.empty() ? sd->cls : ClassName(cls), true);
    infoPair("Seats", sd && !sd->seats.empty() ? sd->seats : (seats >= 0 ? std::to_string(seats) : "--"), false);
    if (sd) {
        infoPair("Era", pick(sd->era, "--"), false);
        infoPair("Storage", pick(sd->storage, "--"), false);
        infoPair("Specialist", pick(sd->specialist, "--"), false);
        if (sd->rating >= 0) infoPair("Rating", std::to_string(sd->rating), false);
    }
}
}
namespace vynetheme {
using shvi::ui::Color;
enum Decor { None, Vines, Sakura, Waves, Stars, Slashes, Gold, Grid, Aurora };
struct Def {
    const char* name;
    const char* title;
    int font;
    float spacing, scale;
    Color text, shadow;
    Color bg0, bg1;
    Color border;
    float glow;
    Decor decor;
    Color d1, d2, d3;
    Color accent, accent2, panel, rowSel0, rowSel1, textSelected, selBar, section;
    const char* hint;
};
inline const Def kThemes[] = {
    {"VYNE", "VYNE", 12, 0.55f, 0.95f, {246, 240, 255, 255}, {0, 0, 0, 170}, {40, 14, 72, 255}, {10, 4, 22, 255}, {172, 66, 245, 255}, 0.8f, Aurora,
     {172, 66, 245, 255}, {214, 150, 255, 255}, {124, 52, 222, 255},
     {172, 66, 245, 255}, {124, 52, 222, 255}, {9, 9, 11, 255}, {172, 66, 245, 150}, {124, 52, 222, 70}, {255, 255, 255, 255}, {0, 0, 0, 0}, {172, 66, 245, 255},
     "VYNE purple, glowing edge"},
    {"Sakura", "SAKURA", 12, 0.16f, 0.90f, {150, 40, 90, 255}, {255, 255, 255, 220}, {255, 255, 255, 255}, {250, 245, 247, 255}, {0, 0, 0, 0}, 0.0f, Sakura,
     {242, 140, 178, 255}, {255, 212, 226, 255}, {62, 36, 34, 255},
     {255, 130, 195, 255}, {215, 80, 150, 255}, {13, 8, 12, 255}, {255, 130, 195, 46}, {255, 130, 195, 10}, {255, 255, 255, 255}, {0, 0, 0, 0}, {255, 130, 195, 255},
     "White, with cherry blossom branches"},
    {"Menyoo", "VYNE", 5, 0.08f, 1.05f, {18, 18, 22, 255}, {0, 0, 0, 0}, {252, 252, 253, 255}, {226, 226, 232, 255}, {0, 0, 0, 0}, 0.0f, None,
     {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},
     {245, 245, 248, 255}, {245, 245, 248, 255}, {14, 16, 22, 255}, {250, 250, 252, 245}, {250, 250, 252, 245}, {16, 16, 20, 255}, {250, 250, 252, 255}, {200, 200, 210, 255},
     "White banner, white highlight, hand-written title"},
    {"Black", "VYNE", 2, 0.60f, 1.00f, {245, 245, 248, 255}, {0, 0, 0, 0}, {22, 22, 26, 255}, {14, 14, 17, 255}, {255, 255, 255, 50}, 0.0f, None,
     {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},
     {245, 245, 248, 255}, {245, 245, 248, 255}, {6, 6, 8, 255}, {245, 245, 248, 235}, {220, 220, 226, 235}, {12, 12, 14, 255}, {245, 245, 248, 255}, {150, 150, 158, 255},
     "Plain black and white"},
    {"Ocean", "VYNE", 13, 0.45f, 0.92f, {235, 248, 255, 255}, {0, 0, 0, 160}, {6, 30, 52, 255}, {2, 10, 22, 255}, {80, 200, 255, 255}, 0.8f, Waves,
     {70, 190, 255, 255}, {150, 230, 255, 255}, {30, 110, 190, 255},
     {80, 200, 255, 255}, {40, 140, 230, 255}, {6, 10, 16, 255}, {80, 200, 255, 44}, {80, 200, 255, 10}, {255, 255, 255, 255}, {0, 0, 0, 0}, {80, 200, 255, 255},
     "Deep blue with glowing waves"},
    {"Crimson", "VYNE", 7, 0.30f, 1.10f, {255, 240, 240, 255}, {0, 0, 0, 190}, {60, 8, 12, 255}, {16, 2, 4, 255}, {240, 50, 60, 255}, 0.8f, Slashes,
     {240, 50, 60, 255}, {255, 120, 120, 255}, {120, 10, 20, 255},
     {240, 55, 65, 255}, {180, 25, 35, 255}, {10, 6, 7, 255}, {240, 55, 65, 44}, {240, 55, 65, 10}, {255, 255, 255, 255}, {0, 0, 0, 0}, {240, 55, 65, 255},
     "Blood red, heavy title"},
    {"Gold", "VYNE", 9, 0.40f, 1.00f, {255, 226, 150, 255}, {0, 0, 0, 180}, {34, 26, 10, 255}, {10, 8, 3, 255}, {235, 190, 90, 255}, 0.5f, Gold,
     {235, 190, 90, 255}, {255, 225, 150, 255}, {140, 100, 30, 255},
     {240, 195, 90, 255}, {200, 150, 60, 255}, {10, 9, 7, 255}, {240, 195, 90, 44}, {240, 195, 90, 10}, {255, 255, 255, 255}, {0, 0, 0, 0}, {240, 195, 90, 255},
     "Black and gold, serif title"},
    {"Neon", "VYNE", 13, 0.55f, 0.92f, {240, 255, 255, 255}, {0, 0, 0, 160}, {16, 6, 34, 255}, {3, 2, 10, 255}, {0, 240, 255, 255}, 1.0f, Grid,
     {0, 240, 255, 255}, {255, 0, 200, 255}, {120, 0, 255, 255},
     {0, 235, 255, 255}, {255, 0, 200, 255}, {6, 5, 12, 255}, {0, 235, 255, 40}, {255, 0, 200, 14}, {255, 255, 255, 255}, {0, 0, 0, 0}, {255, 0, 200, 255},
     "Cyan and magenta retro grid"},
    {"Royal", "Vyne", 14, 0.04f, 1.55f, {245, 235, 255, 255}, {0, 0, 0, 170}, {26, 14, 44, 255}, {8, 4, 16, 255}, {200, 160, 255, 255}, 0.6f, Gold,
     {200, 160, 255, 255}, {240, 220, 255, 255}, {110, 70, 170, 255},
     {200, 160, 255, 255}, {150, 110, 230, 255}, {10, 8, 14, 255}, {200, 160, 255, 44}, {200, 160, 255, 10}, {255, 255, 255, 255}, {0, 0, 0, 0}, {200, 160, 255, 255},
     "Lavender with a script title"},
};
inline constexpr int kCount = static_cast<int>(sizeof(kThemes) / sizeof(kThemes[0]));
inline constexpr float kBannerAspect = 4.5f;

struct Canvas {
    int w, h;
    std::vector<float> c;
    Canvas(int W, int H) : w(W), h(H), c(std::size_t(W) * H * 4, 0.0f) {}
    void Blend(int x, int y, Color col, float a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f) return;
        a = std::min(a * col.a / 255.0f, 1.0f);
        float* p = &c[(std::size_t(y) * w + x) * 4];
        const float oa = p[3], na = a + oa * (1.0f - a);
        if (na <= 0.0f) return;
        const float s[3] = {col.r / 255.0f, col.g / 255.0f, col.b / 255.0f};
        for (int k = 0; k < 3; ++k) p[k] = (s[k] * a + p[k] * oa * (1.0f - a)) / na;
        p[3] = na;
    }
    void Add(int x, int y, Color col, float a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f) return;
        float* p = &c[(std::size_t(y) * w + x) * 4];
        p[0] = std::min(1.0f, p[0] + col.r / 255.0f * a), p[1] = std::min(1.0f, p[1] + col.g / 255.0f * a), p[2] = std::min(1.0f, p[2] + col.b / 255.0f * a);
    }
    void Ellipse(float cx, float cy, float rx, float ry, float ang, Color col, float a = 1.0f, bool add = false) {
        const float R = std::max(rx, ry) + 1.5f, cs = std::cos(ang), sn = std::sin(ang);
        for (int y = int(cy - R); y <= int(cy + R); ++y)
            for (int x = int(cx - R); x <= int(cx + R); ++x) {
                const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, u = (dx * cs + dy * sn) / rx, v = (-dx * sn + dy * cs) / ry;
                const float d = std::sqrt(u * u + v * v), edge = (1.0f - d) * std::min(rx, ry);
                const float cov = std::clamp(edge + 0.5f, 0.0f, 1.0f);
                if (cov > 0.0f) add ? Add(x, y, col, a * cov) : Blend(x, y, col, a * cov);
            }
    }
    void Disc(float cx, float cy, float r, Color col, float a = 1.0f, bool add = false) { Ellipse(cx, cy, r, r, 0, col, a, add); }
    void Spot(float cx, float cy, float r, Color col, float a) {
        for (int y = int(cy - r); y <= int(cy + r); ++y)
            for (int x = int(cx - r); x <= int(cx + r); ++x) {
                const float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy) / r;
                if (d < 1.0f) Add(x, y, col, a * (1.0f - d) * (1.0f - d));
            }
    }
};
struct Pt { float x, y; };
inline Pt Bez(Pt a, Pt b, Pt c, Pt d, float t) {
    const float u = 1 - t;
    return {u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x, u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y};
}
inline void Stroke(Canvas& cv, Pt a, Pt b, Pt c, Pt d, float w0, float w1, Color col, Color glow, float glowA) {
    const int n = 220;
    if (glowA > 0)
        for (int i = 0; i <= n; i += 3) { const Pt p = Bez(a, b, c, d, i / float(n)); cv.Spot(p.x, p.y, (w0 + (w1 - w0) * i / float(n)) * 4.0f, glow, glowA * 0.10f); }
    for (int i = 0; i <= n; ++i) { const Pt p = Bez(a, b, c, d, i / float(n)); cv.Disc(p.x, p.y, (w0 + (w1 - w0) * i / float(n)) * 0.5f, col); }
}
inline float Tangent(Pt a, Pt b, Pt c, Pt d, float t) {
    const Pt p = Bez(a, b, c, d, std::max(0.0f, t - 0.01f)), q = Bez(a, b, c, d, std::min(1.0f, t + 0.01f));
    return std::atan2(q.y - p.y, q.x - p.x);
}
inline void Leaf(Canvas& cv, float x, float y, float ang, float len, const Def& t) {
    const float cx = x + std::cos(ang) * len * 0.5f, cy = y + std::sin(ang) * len * 0.5f;
    cv.Spot(cx, cy, len * 0.9f, t.d2, 0.06f);
    cv.Ellipse(cx, cy, len * 0.5f, len * 0.22f, ang, t.d3);
    cv.Ellipse(cx - std::sin(ang) * len * 0.03f, cy + std::cos(ang) * len * 0.03f, len * 0.44f, len * 0.15f, ang, t.d1);
    for (int i = 0; i < 14; ++i) { const float f = i / 14.0f - 0.45f; cv.Disc(cx + std::cos(ang) * len * f, cy + std::sin(ang) * len * f, 0.6f, t.d2, 0.7f); }
}
inline void Flower(Canvas& cv, float x, float y, float r, float rot, const Def& t) {
    cv.Spot(x, y, r * 2.4f, t.d1, 0.08f);
    for (int k = 0; k < 5; ++k) {
        const float a = rot + k * 6.2831853f / 5.0f;
        cv.Ellipse(x + std::cos(a) * r * 0.62f, y + std::sin(a) * r * 0.62f, r * 0.62f, r * 0.42f, a, t.d1);
        cv.Ellipse(x + std::cos(a) * r * 0.48f, y + std::sin(a) * r * 0.48f, r * 0.30f, r * 0.18f, a, t.d2, 0.7f);
    }
    cv.Disc(x, y, r * 0.22f, Color{210, 70, 130, 255});
    for (int k = 0; k < 6; ++k) { const float a = rot + k * 1.047f; cv.Disc(x + std::cos(a) * r * 0.28f, y + std::sin(a) * r * 0.28f, r * 0.07f, Color{255, 235, 150, 255}); }
}
inline std::uint32_t g_seed = 1;
inline float Rnd() { g_seed = g_seed * 1664525u + 1013904223u; return (g_seed >> 8) / 16777216.0f; }

inline void Build(const Def& t, int W, int H, std::vector<std::uint8_t>& px) {
    Canvas cv(W, H);
    g_seed = 0x5EED1234u;
    for (int y = 0; y < H; ++y) {
        const float f = y / float(H - 1);
        for (int x = 0; x < W; ++x) {
            const float m = t.bg0.r + t.bg0.g + t.bg0.b > 600 ? 1.0f : 1.0f - std::abs(x / float(W - 1) - 0.5f) * 0.5f;
            Color c{static_cast<std::uint8_t>(std::clamp((t.bg0.r + (t.bg1.r - t.bg0.r) * f) * m, 0.0f, 255.0f)),
                    static_cast<std::uint8_t>(std::clamp((t.bg0.g + (t.bg1.g - t.bg0.g) * f) * m, 0.0f, 255.0f)),
                    static_cast<std::uint8_t>(std::clamp((t.bg0.b + (t.bg1.b - t.bg0.b) * f) * m, 0.0f, 255.0f)), 255};
            cv.Blend(x, y, c, 1.0f);
        }
    }
    const float w = float(W), h = float(H);
    switch (t.decor) {
    case Vines:
        for (int side = 0; side < 2; ++side) {
            auto X = [&](float x) { return side ? w - x : x; };
            struct V { Pt a, b, c, d; };
            const V vs[3] = {{{X(-10), h * 0.82f}, {X(w * 0.10f), h * 0.20f}, {X(w * 0.20f), h * 1.05f}, {X(w * 0.33f), h * 0.18f}},
                             {{X(-10), h * 0.10f}, {X(w * 0.08f), h * 0.55f}, {X(w * 0.16f), h * -0.20f}, {X(w * 0.27f), h * 0.42f}},
                             {{X(w * 0.12f), h * 1.05f}, {X(w * 0.18f), h * 0.60f}, {X(w * 0.24f), h * 0.95f}, {X(w * 0.30f), h * 0.78f}}};
            for (int v = 0; v < 3; ++v) {
                const V& c = vs[v];
                Stroke(cv, c.a, c.b, c.c, c.d, v == 2 ? 3.0f : 5.0f, 1.6f, t.d3, t.d2, 0.6f);
                Stroke(cv, c.a, c.b, c.c, c.d, v == 2 ? 1.6f : 2.6f, 0.9f, t.d1, t.d2, 0.0f);
                for (int k = 1; k < 7; ++k) {
                    const float tt = k / 7.0f + (Rnd() - 0.5f) * 0.05f;
                    const Pt p = Bez(c.a, c.b, c.c, c.d, tt);
                    const float ang = Tangent(c.a, c.b, c.c, c.d, tt) + ((k & 1) ? 0.9f : -0.9f);
                    Leaf(cv, p.x, p.y, ang, h * (0.15f + Rnd() * 0.07f), t);
                }
                const Pt e = c.d;
                for (int i = 0; i < 60; ++i) {
                    const float a = i * 0.16f, r = 9.0f * (1.0f - i / 60.0f);
                    cv.Disc(e.x + std::cos(a) * r * (side ? -1 : 1), e.y + std::sin(a) * r, 0.9f, t.d1);
                }
            }
        }
        break;
    case Sakura: {
        struct Br { static void Grow(Canvas& cv, const Def& t, Pt a, float ang, float len, float wid, int depth, float H) {
            const Pt d{a.x + std::cos(ang) * len, a.y + std::sin(ang) * len};
            const float bend = (Rnd() - 0.5f) * 0.5f;
            const Pt b{a.x + std::cos(ang + bend) * len * 0.35f, a.y + std::sin(ang + bend) * len * 0.35f};
            const Pt c{a.x + std::cos(ang - bend) * len * 0.70f, a.y + std::sin(ang - bend) * len * 0.70f};
            Stroke(cv, a, b, c, d, wid, std::max(wid * 0.55f, 0.9f), t.d3, t.d3, 0.0f);
            if (depth == 0 || len < H * 0.10f) {
                if (Rnd() < 0.55f) Flower(cv, d.x, d.y, H * (0.035f + Rnd() * 0.025f), Rnd() * 6.28f, t);
                else cv.Disc(d.x, d.y, H * 0.022f, Color{232, 110, 150, 255}), cv.Disc(d.x - 1, d.y - 1, H * 0.010f, t.d2);
                return;
            }
            const int kids = 1 + static_cast<int>(Rnd() * 2.5f);
            for (int k = 0; k < kids; ++k) {
                const float f = 0.35f + Rnd() * 0.6f;
                const Pt p = Bez(a, b, c, d, f);
                const float side = (k & 1) ? 1.0f : -1.0f;
                Grow(cv, t, p, ang + side * (0.45f + Rnd() * 0.6f), len * (0.35f + Rnd() * 0.25f), wid * 0.45f, depth - 1, H);
                if (Rnd() < 0.35f) Flower(cv, p.x + (Rnd() - 0.5f) * H * 0.05f, p.y + (Rnd() - 0.5f) * H * 0.05f, H * (0.03f + Rnd() * 0.025f), Rnd() * 6.28f, t);
            }
            Grow(cv, t, d, ang + (Rnd() - 0.5f) * 0.5f, len * 0.6f, wid * 0.7f, depth - 1, H);
        } };
        Br::Grow(cv, t, {-6.0f, h * 0.02f}, 0.50f, w * 0.15f, 7.0f, 3, h);
        Br::Grow(cv, t, {w + 8.0f, h * 0.05f}, 2.85f, w * 0.21f, 14.0f, 4, h);
        for (int k = 0; k < 22; ++k) {
            const float x = Rnd() * w, y = h * (0.35f + Rnd() * 0.6f);
            cv.Ellipse(x, y, h * 0.030f, h * 0.016f, Rnd() * 6.28f, t.d1, 0.8f);
        }
        break;
    }
    case Aurora:
        cv.Spot(w * 0.5f, h * 0.55f, h * 1.6f, t.d1, 0.22f);
        cv.Spot(w * 0.12f, h * 0.0f, h * 1.3f, t.d3, 0.20f), cv.Spot(w * 0.88f, h * 1.0f, h * 1.3f, t.d3, 0.20f);
        for (int k = 0; k < 3; ++k)
            for (int x = 0; x < W; ++x) {
                const float y = h * (0.30f + k * 0.22f) + std::sin(x * 0.006f + k * 2.1f) * h * 0.10f;
                const float fade = std::sin(3.14159f * x / w);
                cv.Spot(float(x), y, h * 0.10f, t.d2, 0.004f * fade);
            }
        for (int k = 0; k < 40; ++k) { const float r = Rnd(); cv.Disc(Rnd() * w, Rnd() * h, 0.5f + r * 0.9f, t.d2, 0.25f + r * 0.5f); }
        break;
    case Waves:
        for (int k = 0; k < 6; ++k) {
            const float base = h * (0.45f + k * 0.10f), amp = h * (0.05f + k * 0.012f), ph = k * 1.3f, fr = 0.010f + k * 0.0015f;
            for (int x = 0; x < W; ++x) {
                const float y = base + std::sin(x * fr + ph) * amp;
                const float fade = 0.35f + 0.65f * std::abs(x / w - 0.5f) * 2.0f;
                cv.Spot(float(x), y, 6.0f, t.d1, 0.025f * fade);
                cv.Disc(float(x), y, 0.9f, k & 1 ? t.d2 : t.d1, 0.55f * fade);
            }
        }
        break;
    case Stars:
        for (int k = 0; k < 140; ++k) {
            const float x = Rnd() * w, y = Rnd() * h, r = Rnd();
            cv.Disc(x, y, 0.6f + r * 1.1f, t.d1, 0.35f + r * 0.6f);
            if (r > 0.9f) cv.Spot(x, y, 10.0f, t.d2, 0.25f);
        }
        cv.Spot(w * 0.15f, h * 0.2f, h * 0.9f, t.d3, 0.10f), cv.Spot(w * 0.85f, h * 0.8f, h * 0.9f, t.d3, 0.10f);
        break;
    case Slashes:
        for (int k = 0; k < 18; ++k) {
            const float x0 = (k < 9 ? Rnd() * w * 0.28f : w - Rnd() * w * 0.28f), len = h * (0.5f + Rnd() * 0.6f), th = 1.0f + Rnd() * 2.5f;
            const Pt a{x0, h * 0.5f + len * 0.5f}, d{x0 + len * 0.6f, h * 0.5f - len * 0.5f};
            Stroke(cv, a, {a.x + (d.x - a.x) * 0.33f, a.y + (d.y - a.y) * 0.33f}, {a.x + (d.x - a.x) * 0.66f, a.y + (d.y - a.y) * 0.66f}, d, th, 0.3f,
                   k % 3 ? t.d1 : t.d2, t.d1, 0.4f);
        }
        break;
    case Gold: {
        const Color c = t.d1;
        for (int x = 14; x < W - 14; ++x) cv.Disc(float(x), 14.0f, 0.7f, c, 0.8f), cv.Disc(float(x), h - 14.0f, 0.7f, c, 0.8f);
        for (int y = 14; y < H - 14; ++y) cv.Disc(14.0f, float(y), 0.7f, c, 0.8f), cv.Disc(w - 14.0f, float(y), 0.7f, c, 0.8f);
        for (const Pt p : {Pt{14, 14}, Pt{w - 14, 14}, Pt{14, h - 14}, Pt{w - 14, h - 14}}) cv.Ellipse(p.x, p.y, 7, 7, 0.785f, t.d2), cv.Spot(p.x, p.y, 18, t.d2, 0.2f);
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < 160; ++i) {
                const float f = i / 159.0f, x = side ? w * (0.62f + f * 0.25f) : w * (0.38f - f * 0.25f);
                cv.Disc(x, h * 0.5f + std::sin(f * 9.42f) * h * 0.08f * (1 - f), 0.9f, c, 0.8f * (1 - f * 0.6f));
            }
        break;
    }
    case Grid:
        for (int k = 0; k < 9; ++k) {
            const float y = h * 0.55f + h * 0.45f * (k / 8.0f) * (k / 8.0f);
            for (int x = 0; x < W; ++x) cv.Disc(float(x), y, 0.7f, t.d2, 0.45f);
        }
        for (int k = -12; k <= 12; ++k)
            for (int i = 0; i < 120; ++i) {
                const float f = i / 119.0f, y = h * 0.55f + h * 0.45f * f;
                cv.Disc(w * 0.5f + k * w * 0.012f + k * w * 0.05f * f, y, 0.7f, t.d1, 0.45f);
            }
        cv.Spot(w * 0.5f, h * 0.55f, h * 1.2f, t.d3, 0.18f);
        break;
    default: break;
    }
    if (t.border.a) {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const float d = float(std::min(std::min(x, W - 1 - x), std::min(y, H - 1 - y)));
                if (d < 2.0f) cv.Blend(x, y, t.border, 1.0f);
                else if (t.glow > 0 && d < 16.0f) cv.Add(x, y, t.border, t.glow * 0.22f * std::exp(-(d - 2.0f) / 4.0f));
            }
    }
    px.resize(std::size_t(W) * H * 4);
    for (std::size_t i = 0; i < std::size_t(W) * H * 4; ++i) px[i] = static_cast<std::uint8_t>(std::clamp(cv.c[i] * 255.0f + 0.5f, 0.0f, 255.0f));
}

inline int g_built = -1, g_builtR = -1;
inline std::vector<std::uint8_t> g_px;
inline constexpr int kW = 1024, kH = static_cast<int>(1024 / kBannerAspect);
inline void Draw(const shvi::ui::Menu& m, shvi::ui::Backend& backend, const shvi::ui::Style& st, int theme) {
    if (!m.IsOpen() || theme < 0 || theme >= kCount) return;
    const Def& t = kThemes[theme];
    float x = 0, y = 0, w = 0, h = 0;
    m.BannerRect(x, y, w, h);
    if (w <= 0.0f) return;
    float px0 = 0, py0 = 0, pw = 0, ph = 0, pr = 0;
    m.PanelRect(px0, py0, pw, ph, pr);
    const int rpx = static_cast<int>(pr / h * kH + 0.5f);
    if (g_built != theme || g_builtR != rpx) {
        Build(t, kW, kH, g_px);
        const float rx = pr / st.aspect / w * kW, ry = pr / h * kH;
        for (int yy = 0; yy < static_cast<int>(ry) + 1 && yy < kH; ++yy)
            for (int xx = 0; xx < static_cast<int>(rx) + 1 && xx < kW; ++xx) {
                const float dx = (rx - (xx + 0.5f)) / rx, dy = (ry - (yy + 0.5f)) / ry;
                if (dx <= 0 || dy <= 0) continue;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float keep = std::clamp((1.0f - d) * std::min(rx, ry) + 0.5f, 0.0f, 1.0f);
                for (int side = 0; side < 2; ++side) {
                    const int X = side ? kW - 1 - xx : xx;
                    std::uint8_t& al = g_px[(std::size_t(yy) * kW + X) * 4 + 3];
                    al = static_cast<std::uint8_t>(al * keep);
                }
            }
        g_built = theme, g_builtR = rpx;
        shvi::invoke<void>(shvi::sdk::EngineHash("UI_IMAGE_SET"), 3, kW, kH, reinterpret_cast<std::uint64_t>(g_px.data()));
    }
    shvi::invoke<void>(shvi::sdk::EngineHash("UI_DRAW_IMAGE"), 3, x, y, x + w, y, x + w, y + h, x, y + h, 0xFFFFFFFFu);
    {
        const Color bc = t.border.a ? Color{t.border.r, t.border.g, t.border.b, 200} : Color{t.accent.r, t.accent.g, t.accent.b, 170};
        shvi::ui::DrawList L;
        shvi::ui::shape::Ring(L, px0, py0, pw, ph, pr, 1.0f / 1080.0f, bc, bc, st.aspect);
        shvi::ui::Submit(backend, L);
    }
    const std::string s = "VYNE";
    const float scale = st.titleScale * 1.30f * (t.font == 14 ? 1.45f : 1.0f);
    const float em = scale * st.textHeight / st.aspect;
    const float base = t.font == 12 ? 1.02f : t.font == 13 ? 0.86f : 0.74f;
    const float cell = em * (base + t.spacing);
    const float total = cell * static_cast<float>(s.size()) - em * t.spacing;
    const bool cursive = t.spacing < 0.1f;
    const float ty = y + (h - scale * st.textHeight) * 0.5f - (t.font == 14 ? h * 0.06f : 0.0f);
    auto put = [&](const std::string& str, float cx, float yy, shvi::ui::Color c) {
        shvi::ui::DrawCmd d;
        d.kind = shvi::ui::DrawCmd::Text, d.text = str, d.x = cx, d.y = yy, d.scale = scale, d.font = t.font, d.color = c, d.align = shvi::ui::Align::Center;
        backend.Draw(d);
    };
    const float off = 0.0016f;
    if (cursive) {
        if (t.shadow.a) put(s, x + w * 0.5f + off / st.aspect, ty + off, t.shadow);
        put(s, x + w * 0.5f, ty, t.text);
        return;
    }
    float cx = x + w * 0.5f - total * 0.5f + em * base * 0.5f;
    for (char ch : s) {
        const std::string one(1, ch);
        if (t.shadow.a) put(one, cx + off / st.aspect, ty + off, t.shadow);
        put(one, cx, ty, t.text);
        cx += cell;
    }
}
inline void Apply(shvi::ui::Style& st, int i, float opacity) {
    shvi::ui::ApplyTheme(st, shvi::ui::Theme::Black, opacity);
    if (i < 0 || i >= kCount) return;
    const Def& t = kThemes[i];
    using shvi::ui::shape::Mix;
    auto al = [](Color c, int a) { return Color{c.r, c.g, c.b, static_cast<std::uint8_t>(a)}; };
    const auto a = static_cast<std::uint8_t>(std::clamp(static_cast<int>(255 * std::clamp(opacity, 0.3f, 1.0f) + 0.5f), 0, 255));
    const Color white{255, 255, 255, 255}, grey{128, 128, 136, 255};
    const bool lightSel = t.textSelected.r < 100;
    st.accent = t.accent, st.accent2 = t.accent2;
    st.panel = {t.panel.r, t.panel.g, t.panel.b, a};
    st.edge = al(t.accent, 170), st.edge2 = al(t.accent2, 170), st.glowColor = t.accent;
    st.rowSel0 = t.rowSel0, st.rowSel1 = t.rowSel1, st.highlight = t.rowSel0, st.highlight2 = t.rowSel1;
    st.textSelected = t.textSelected, st.selBar = t.selBar.a ? t.selBar : (lightSel ? t.textSelected : t.accent2);
    st.selValue = lightSel ? t.textSelected : Color{0, 0, 0, 0};
    st.rowStrip = al(t.accent, 9);
    st.text = Mix(white, t.accent, 0.07f), st.title = white;
    st.textDim = Mix(grey, t.accent, 0.30f), st.subText = Mix(Color{190, 190, 198, 255}, t.accent, 0.22f);
    st.hint = Mix(Color{165, 165, 172, 255}, t.accent, 0.25f), st.desc = st.hint, st.descSelected = Mix(white, t.accent, 0.12f);
    st.sectionText = t.section, st.brandText = t.section;
    st.divider = al(t.accent, 40), st.scrollTrack = al(t.accent, 30), st.titleBar = al(Mix(Color{0, 0, 0, 255}, t.accent, 0.18f), 120);
    st.switchOn = t.accent, st.switchOn2 = t.accent2, st.switchOff = al(Mix(white, t.accent, 0.5f), 45);
    st.knob = lightSel && t.accent.r > 200 && t.accent.g > 200 ? Color{18, 18, 22, 255} : white;
    st.knobOff = Mix(white, t.accent, 0.12f);
    st.chip = al(t.accent, 28), st.chipText = Mix(white, t.accent, 0.15f), st.chipActive = t.accent, st.chipActive2 = t.accent2;
    st.chipActiveText = t.accent.r + t.accent.g + t.accent.b > 600 ? Color{14, 14, 18, 255} : white;
    st.keyChip = al(t.accent, 36), st.keyText = Mix(white, t.accent, 0.18f);
    st.tile = al(t.accent, 22), st.tileText = Mix(white, t.accent, 0.6f), st.tileSelected = al(t.accent, 80), st.tileTextSelected = white;
    st.bannerA = t.bg0, st.bannerB = t.bg1;
    st.bannerAspect = kBannerAspect;
    st.brand = "VYNE";
}
}
struct UiPrefs {
    int theme = 0;
    int opacity = 88;
    bool glow = true, descriptions = true, chips = false;
    int position = 1;
    int size = 100, width = 100;
    std::string path;
    void Load(const std::string& dir) {
        path = dir + "trainer_ui.txt";
        std::ifstream in(path);
        for (std::string k; in >> k;) {
            int v = 0;
            if (!(in >> v)) break;
            if (k == "look") theme = std::clamp(v, 0, vynetheme::kCount - 1);
            else if (k == "opacity") opacity = std::clamp(v, 30, 100);
            else if (k == "glow") glow = v != 0;
            else if (k == "descriptions") descriptions = v != 0;
            else if (k == "chips") chips = false;
            else if (k == "position") position = std::clamp(v, 0, 1);
            else if (k == "size") size = std::clamp(v, 70, 150);
            else if (k == "width") width = std::clamp(v, 80, 180);
        }
    }
    void Save() const {
        std::ofstream o(path);
        o << "look " << theme << "\nopacity " << opacity << "\nglow " << glow << "\ndescriptions " << descriptions << "\nchips " << chips
          << "\nposition " << position << "\nsize " << size << "\nwidth " << width << "\n";
    }
    void Apply(shvi::ui::Style& st) const {
        vynetheme::Apply(st, theme, opacity / 100.0f);
        st.glow = glow;
        st.descriptions = descriptions;
        st.chips = chips;
        st.maxVisible = 15;
        st.width = 0.20f;
        st.headerHeight = 0.058f, st.subHeight = 0.030f, st.itemHeight = 0.034f, st.footerHeight = 0.028f;
        st.padX = 0.007f, st.radius = 0.014f;
        st.titleScale = 0.36f, st.subScale = 0.19f, st.itemScale = 0.24f, st.descScale = 0.18f, st.tagScale = 0.15f, st.hintScale = 0.18f;
        st.brandScale = 0.16f;
        const float z = static_cast<float>(size) / 100.0f;
        for (float* v : {&st.headerHeight, &st.subHeight, &st.itemHeight, &st.footerHeight, &st.padX, &st.radius, &st.titleScale, &st.subScale, &st.itemScale, &st.descScale, &st.tagScale, &st.hintScale, &st.brandScale}) *v *= z;
        st.width = std::min(0.94f, st.width * z * static_cast<float>(width) / 100.0f);
        st.y = position == 0 ? 0.05f : 0.135f;
        st.maxVisible = std::clamp(static_cast<int>((0.965f - st.y - (0.058f + 0.030f + 0.028f + 0.075f) * z) / st.itemHeight), 5, 15);
        st.x = position == 0 ? 0.02f : 0.98f - st.width;
    }
};
UiPrefs g_ui;
std::vector<std::string> g_themeNames = [] { std::vector<std::string> v; for (const auto& t : vynetheme::kThemes) v.push_back(t.name); return v; }(), g_positionNames{"Left", "Right"};

struct AutoStep {
    float at = 0;
    std::string id, arg;
    bool done = false;
};
std::vector<AutoStep> LoadAutorun(const std::string& shviDir) {
    std::vector<AutoStep> steps;
    std::ifstream in(shviDir + "trainer_autorun.txt");
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        AutoStep st;
        char id[96] = {}, arg[64] = {};
        if (std::sscanf(line.c_str(), "%f %95s %63s", &st.at, id, arg) >= 2) {
            st.id = id;
            st.arg = arg;
            steps.push_back(st);
        }
    }
    return steps;
}

void PhoneTilePump(trainer::Trainer& t);
void RunStep(trainer::Trainer& t, const std::string& id, const std::string& arg, const char* when) {
    char b[320];
    if (id == "settings.experimental") {
        t.settings.allowExperimental = arg != "off";
        t.Refresh();
        std::snprintf(b, sizeof(b), "trainer: %s experimental features %s", when, t.settings.allowExperimental ? "allowed" : "locked");
        shvi::api()->log(b);
        return;
    }
    if (id == "settings.pintask") { t.settings.pinTask = arg != "off"; return; }
    if (id == "settings.runblocked") {
        t.settings.runBlocked = arg != "off";
        t.Refresh();
        std::snprintf(b, sizeof(b), "trainer: %s blocked features %s", when, t.settings.runBlocked ? "allowed" : "off");
        shvi::api()->log(b);
        return;
    }
    trainer::Feature* f = t.Find(id);
    if (!f) {
        std::snprintf(b, sizeof(b), "trainer: %s %s: no such feature", when, id.c_str());
        shvi::api()->log(b);
        return;
    }
    if (f->kind == trainer::Kind::Toggle) f->on = arg != "off";
    else if ((f->kind == trainer::Kind::Int || f->kind == trainer::Kind::Choice) && !arg.empty()) f->i = std::atoi(arg.c_str());
    else if (f->kind == trainer::Kind::Float && !arg.empty()) f->f = static_cast<float>(std::atof(arg.c_str()));
    bool ok = t.Activate(*f);
    std::snprintf(b, sizeof(b), "trainer: %s %s %s -> %s%s%s", when, id.c_str(), arg.c_str(), ok ? "called" : "refused",
                  f->available ? "" : " missing ", f->available ? "" : f->missing.c_str());
    shvi::api()->log(b);
}

void CallNative(trainer::Trainer& t, const std::string& line) {
    char name[96] = {};
    int used = 0;
    if (std::sscanf(line.c_str(), "call %95s%n", name, &used) < 1) return;
    const shvi_api* a = shvi::api();
    std::uint64_t hash = shvi_engine_hash(name);
    char b[320];
    if (!a->native_exists || !a->native_exists(hash)) {
        std::snprintf(b, sizeof(b), "trainer: call %s: not bound", name);
        a->log(b);
        return;
    }
    a->native_init(hash);
    const char* p = line.c_str() + used;
    for (char tok[64]; std::sscanf(p, "%63s%n", tok, &used) == 1; p += used) {
        std::string s = tok;
        const auto& c = t.Context();
        if (s == "ped" || s == "veh") {
            const trainer::Ref& r = s == "ped" ? c.ped : c.veh;
            a->native_push64(r.lo);
            a->native_push64(r.hi);
        } else if (s.rfind("i:", 0) == 0) a->native_push64(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::atoll(s.c_str() + 2))));
        else if (s.rfind("u:", 0) == 0) a->native_push64(std::strtoull(s.c_str() + 2, nullptr, 16));
        else if (s.rfind("f:", 0) == 0) a->native_push64(shvi_f2u(static_cast<float>(std::atof(s.c_str() + 2))));
        else if (s.rfind("b:", 0) == 0) a->native_push64(std::atoi(s.c_str() + 2) ? 1 : 0);
    }
    const std::uint64_t* r = a->native_call();
    std::snprintf(b, sizeof(b), "trainer: call %s -> 0x%llX 0x%llX (as float %.3f, as int %d)", line.c_str() + 5, (unsigned long long)r[0],
                  (unsigned long long)r[1], shvi_u2f(r[0]), static_cast<int>(static_cast<std::int32_t>(r[0])));
    a->log(b);
}

struct CommandFile {
    std::string path;
    std::vector<std::pair<std::string, std::string>> queue;
    std::uint32_t lastPoll = 0, resumeAt = 0;
    void Step(trainer::Trainer& t, std::uint32_t now) {
        if (queue.empty() && now - lastPoll > 500) {
            lastPoll = now;
            std::ifstream in(path);
            if (!in) return;
            for (std::string line; std::getline(in, line);) {
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                if (line.empty() || line[0] == '#') continue;
                char id[96] = {}, arg[64] = {};
                if (line.rfind("call ", 0) == 0) queue.emplace_back("call", line);
                else if (std::sscanf(line.c_str(), "%95s %63s", id, arg) >= 1) queue.emplace_back(id, arg);
            }
            in.close();
            std::remove(path.c_str());
        }
        while (!queue.empty() && now >= resumeAt) {
            auto [id, arg] = queue.front();
            queue.erase(queue.begin());
            if (id == "wait") { resumeAt = now + static_cast<std::uint32_t>(std::atoi(arg.c_str())); return; }
            if (id == "call") { CallNative(t, arg); continue; }
            RunStep(t, id, arg, "cmd");
        }
    }
};

void InstallWardHooks();
void ScriptMain(void*) {
    using namespace shvi;
    {
        const unsigned long long from = GetTickCount64();
        vyhook::Begin();
        InstallWardHooks();
        const int asked = static_cast<int>(vyhook::noted.size()), on = vyhook::End();
        char hb[120];
        std::snprintf(hb, sizeof(hb), "trainer: %d of %d hooks switched on at once, start took %llu ms", on, asked, GetTickCount64() - from);
        shvi::api()->log(hb);
    }
    trainer::Trainer t;
    t.settings.allowExperimental = true;
    t.settings.runBlocked = true;
    ui::Style style;
    vi::EngineBackend backend;

    std::string shviDir;
    {
        char dir[1024] = {};
        shvi_mod_data_dir(dir, sizeof(dir));
        shviDir = dir;
    }
    vynevspawner::LoadCatalogue(shviDir);
    vynevspawner::LoadStats(shviDir);
    vsclass::classOf = &vynevspawner::ClassFromLabel;
    vsclass::standoutOf = &vynevspawner::StandoutLabel;
    g_ui.Load(shviDir);
    g_ui.Apply(style);
    auto addAppearance = [&style, &t](ui::Menu& m) {
        ui::Page& ap = m.AddPage("Appearance");
        ap.live = true;
        auto changed = [&style] { g_ui.Apply(style); g_ui.Save(); };
        ap.Choice("Appearance", &g_ui.theme, g_themeNames, changed).Hint("The whole look: banner, colours, title font (VYNE, Sakura, Menyoo white...)");
        ap.Int("Menu size (%)", &g_ui.size, 70, 150, 5, changed).Hint("How big the whole menu is: rows, letters and all");
        ap.Int("Menu width (%)", &g_ui.width, 80, 180, 5, changed).Hint("Only how wide it is, for long names");
        ap.Int("Opacity (%)", &g_ui.opacity, 30, 100, 5, changed).Hint("How see-through the menu is");
        ap.Toggle("Glow", &g_ui.glow, changed).Hint("Soft glow around the menu and the selected row");
        ap.Toggle("Descriptions", &g_ui.descriptions, changed).Hint("A second line under each item");
        ap.Choice("Position", &g_ui.position, g_positionNames, changed).Hint("Which side of the screen");
        t.RegisterRootEntry("Appearance", &ap, "Theme, opacity, glow and layout");
    };
    {
        std::ifstream in(shviDir + "trainer_models.txt");
        std::vector<std::string> models;
        for (std::string line; std::getline(in, line);) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
            if (!line.empty()) models.push_back(line);
        }
        t.SetModelList(models);
        t.SetModelFile(shviDir + "trainer_models.txt");
    }

    std::vector<AutoStep> autorun = LoadAutorun(shviDir);
    CommandFile commands;
    commands.path = shviDir + "trainer_cmd.txt";
    std::uint32_t worldSince = 0, lastStatusLog = 0;
    if (!autorun.empty()) {
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: autorun with %zu step(s)", autorun.size());
        api()->log(b);
    }

    trainer::Trainer::SvSetRealPart(&MechRealPart);
    auto menu = std::make_unique<ui::Menu>("VYNE");
    std::uint32_t lastRefresh = 0;
    bool built = false, lastExperimental = t.settings.allowExperimental;
    int lastUsable = -1, keyLog = 0, lastListVersion = 0;

    api()->log("trainer: started, F4 opens the menu");
    const auto drawMenu = [&] {
        const bool onSpawnerPage = menu->IsOpen() && menu->Current().Title() == "Vehicle Spawner";
        const std::string star = menu->IsOpen() && !HkRow(*menu).empty() ? t.HkFooter() : std::string();
        style.footerExtra = menu->IsOpen() && t.VsTyping() ? std::string(g_pad.recent ? "Left/Right: Letter   Y: Next letter   X: Delete   B: Stop" : "Type a word    Esc: Stop typing") : onSpawnerPage ? std::string("Enter: Open") : star;
        style.clock = menu->IsOpen() ? t.MenuClock() : std::string();
        style.tip = menu->IsOpen() && style.descriptions ? t.TipNow(GetTickCount64()) : std::string();
        const auto seeThrough = style.panel.a;
        const bool glow = style.glow;
        if (shots::Busy()) style.panel.a = 255, style.glow = false;
        ui::DrawList list = menu->Layout(style);
        shots::Solid(list, style.panel);
        shots::Seen(list);
        if (menu->IsOpen()) g_mouse.Draw(list, style);
        ui::Submit(backend, list);
        vynetheme::Draw(*menu, backend, style, g_ui.theme);
        style.panel.a = seeThrough, style.glow = glow;
    };
    trainer::Trainer::keepDrawn_ = [&] {
        if (!built || !menu || !menu->IsOpen()) return;
        vi::DisableMenuControls();
        t.MenuDpad(true);
        drawMenu();
    };
    for (;;) {
        std::uint32_t now = NowMs();
        if (!built || now - lastRefresh > 2000 || t.TakeMenuNow() || lastExperimental != t.settings.allowExperimental) {
            lastRefresh = now;
            t.Refresh();
            int usable = 0;
            for (auto& f : t.Features()) usable += t.Usable(f) ? 1 : 0;
            if (!built || usable != lastUsable || lastExperimental != t.settings.allowExperimental || t.listVersion != lastListVersion) {
                lastListVersion = t.listVersion;
                bool wasOpen = built && menu->IsOpen();
                const std::vector<ui::Menu::Mark> place = built ? menu->Place() : std::vector<ui::Menu::Mark>{};
                menu = std::make_unique<ui::Menu>("VYNE");
                t.BuildMenu(*menu);
                addAppearance(*menu);
                t.RebuildRoot(*menu);
                menu->onNoHover = [&t] { t.PreviewRevert(); };
                menu->RestorePlace(place);
                menu->SetOpen(wasOpen);
                if (usable != lastUsable) t.LogAvailability();
                lastUsable = usable;
                lastExperimental = t.settings.allowExperimental;
                built = true;
            }
        }

        t.SetNoclipInput(std::clamp(static_cast<float>(g_forward.load() - g_back.load()) + flypad::ly.load(), -1.0f, 1.0f));
        t.CostBegin();
        t.Tick();
        PhoneTilePump(t);

        if (!autorun.empty() && trainer::Valid(t.Context().ped)) {
            if (!worldSince) {
                worldSince = now;
                api()->log("trainer: autorun clock started (player ped exists)");
            }
            float secs = (now - worldSince) / 1000.0f;
            if (now - lastStatusLog > 10000) {
                lastStatusLog = now;
                api()->log(("trainer: status " + t.Status()).c_str());
            }
            for (auto& st : autorun) {
                if (st.done || secs < st.at) continue;
                st.done = true;
                char when[32];
                std::snprintf(when, sizeof(when), "autorun t=%.0fs", secs);
                RunStep(t, st.id, st.arg, when);
            }
        }
        if (trainer::Valid(t.Context().ped)) commands.Step(t, now);

        {
            std::string typed;
            { std::lock_guard<std::mutex> g(g_typedLock); typed.swap(g_typed); }
            for (char ch : typed) {
                if (t.Browsing()) {
                    if (ch == 0x08) t.BrowseBack();
                    else if (ch == 0x0D) t.BrowseAccept();
                    else if (ch == 0x09) t.BrowseNextKind();
                    else if (ch == 0x1B) t.BrowseCancel();
                    else if (ch == 1) t.BrowseMove(-1);
                    else if (ch == 2) t.BrowseMove(1);
                    else if (ch == 3) t.BrowseCategory(-1);
                    else if (ch == 4) t.BrowseCategory(1);
                    else if (ch == 5) t.BrowseMove(-10);
                    else if (ch == 6) t.BrowseMove(10);
                    else if (ch == 0x16) {}
                    else t.BrowseChar(ch);
                    continue;
                }
                if (g_wardTyping && !t.Searching() && !t.Browsing()) { g_wardChars += static_cast<char>(ch); continue; }
                if (!t.Searching() && !t.Browsing() && t.VsTyping()) {
                    if (ch == 0x1B) t.VsType(false);
                    else if (ch == 0x08) t.VsBack();
                    else if (ch >= 0x20 && ch < 0x7f) t.VsChar(static_cast<char>(ch));
                    continue;
                }
                if (!t.Searching() && !t.Browsing() && t.RootSearchActive()) {
                    bool changed = false;
                    if (ch == 0x1B) { t.RootSearchSetActive(false); changed = true; }
                    else if (ch == 0x08) changed = t.RootFilterBack();
                    else if (ch >= 0x20 && ch < 0x7f) changed = t.RootFilterChar(static_cast<char>(ch));
                    else continue;
                    if (changed) t.RebuildRoot(*menu, true);
                    continue;
                }
                if (!t.Searching()) break;
                if (ch == 5 || ch == 6) { t.SearchMove(ch == 5 ? -14 : 14); continue; }
                if (ch >= 3 && ch <= 6) continue;
                if (ch == 0x16) { t.SearchPaste(); continue; }
                if (ch == 0x08) t.SearchBack();
                else if (ch == 0x0D) t.SearchAccept();
                else if (ch == 0x09) t.SearchComplete();
                else if (ch == 1) t.SearchMove(-1);
                else if (ch == 2) t.SearchMove(1);
                else if (ch == 0x1B) t.SearchEnd();
                else t.SearchChar(ch);
            }
            g_searching = t.Searching() || t.Browsing();
        }
        std::vector<ui::Action> actions;
        for (ui::Action a; (a = g_input.Pop()) != ui::Action::None;) actions.push_back(a);
        g_input.SetOpenKey(static_cast<std::uint32_t>(t.HkMenuKey()));
        const bool capturing = t.HkCapturing();
        const unsigned ownKeys = t.HkTick(g_wardTyping || t.Searching() || t.DropOn() || t.Browsing() || t.RootSearchActive() || GetTickCount64() < g_hush.load(), menu->IsOpen(), HkRow(*menu));
        if (ownKeys & 1u) actions.push_back(ui::Action::Open);
        g_pad.Poll(now, menu->IsOpen(), t.Browsing() ? Pad::Browser : t.Searching() ? Pad::Box : t.RootSearchActive() ? Pad::Bar : Pad::Walk, static_cast<unsigned>(t.HkMenuPad()), actions);
        if (capturing || t.HkCapturing()) g_pad.mute = true;
        t.HkPadLast(g_pad.recent);
        g_mouse.Step(*menu, actions);
        wardhook::menuOpen.store(menu->IsOpen()), wardhook::menuOver.store(menu->IsOpen() && g_mouse.inside && menu->OverPanel(g_mouse.x, g_mouse.y));
        t.LookKey(menu->IsOpen());
        wardhook::menuLook.store(t.settings.mouseLook);
        wardhook::TellLook();
        shots::Keys(actions);
        if (capturing || t.HkCapturing()) actions.clear();
        if (t.DropOn()) {
            const bool leave = std::find(actions.begin(), actions.end(), ui::Action::Open) != actions.end();
            actions.clear();
            if (leave) t.DropMenuKey(); else if (menu->IsOpen()) menu->SetOpen(false);
        }
        const bool spawnerPage = menu->IsOpen() && menu->Current().Title() == "Vehicle Spawner";
        (void)spawnerPage;
        for (ui::Action a : actions) {
            menu->Handle(a);
            if (keyLog < 60) {
                ++keyLog;
                static const char* const kNames[] = {"none", "open", "up", "down", "left", "right", "select", "back", "tab-", "tab+"};
                const auto& items = menu->Current().Items();
                int cur = menu->Cursor();
                char b[256];
                std::snprintf(b, sizeof(b), "trainer: key %s -> menu %s, page '%s', item %d of %zu '%s'", kNames[static_cast<int>(a)],
                              menu->IsOpen() ? "open" : "closed", menu->Current().Title().c_str(), cur, items.size(),
                              cur >= 0 && cur < static_cast<int>(items.size()) ? items[static_cast<std::size_t>(cur)].label.c_str() : "");
                api()->log(b);
            }
        }
        shots::Step(t, *menu);
        t.VsLive(*menu);
        menu->FireHover();
        if (t.RootSearchActive() && !t.OnRoot(*menu)) t.RootSearchSetActive(false);
        if (t.ConsumeInlineDirty()) t.RebuildRoot(*menu);
        if (t.TakeJump(*menu)) api()->log("trainer: feature search: jumped to the option");
        g_wardTyping = WardSearchStep(t.WardScreen(), !menu->IsOpen() && !t.Searching() && !t.Browsing() && !g_pad.recent, g_wardChars);
        g_rootFilter = t.RootSearchActive() || g_wardTyping;
        {
            static bool f5 = false;
            const bool down = (ownKeys & 2u) != 0;
            if (down && !f5 && !t.Searching() && !t.RootSearchActive()) t.StartFind();
            f5 = down;
        }
        {
            static bool f6 = false, was = false;
            const bool down = (ownKeys & 4u) != 0;
            if (down && !f6 && !t.Searching() && !t.RootSearchActive()) t.BrowseToggle();
            f6 = down;
            if (t.Browsing() && !was && menu->IsOpen()) menu->SetOpen(false);
            was = t.Browsing();
            if (wardhook::menuClose.exchange(false) && menu->IsOpen()) menu->SetOpen(false);
            g_searching = t.Searching() || t.Browsing();
        }
        t.SetOwnMenu(menu->IsOpen() || t.Searching() || t.Browsing() || t.RootSearchActive());
        if (menu->IsOpen() || t.Searching() || t.Browsing()) vi::DisableMenuControls();
        t.MenuDpad(menu->IsOpen() || t.Searching() || t.Browsing() || t.RootSearchActive());
        if (menu->IsOpen()) t.BlockButtonA();
        if (menu->IsOpen() && !t.RootSearchActive()) t.BlockMenuNavKeys();
        static std::uint64_t typedAt = 0;
        const bool typing = t.Searching() || t.DropOn() || t.Browsing() || t.RootSearchActive() || g_wardTyping || t.HkCapturing() || now < g_hush.load();
        if (typing) typedAt = now, g_forward = 0, g_back = 0;
        else if (typedAt) {
            bool held = false;
            for (int vk = 1; vk < 0xF0 && !held; ++vk) held = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (!held || now > typedAt + 3000) typedAt = 0;
        }
        if (typing || typedAt) t.BlockGameInput();
        t.SetTyping(typing);
        {
            static bool f9 = false;
            bool down = (ownKeys & 8u) != 0;
            if (down && !f9 && !t.RootSearchActive()) t.WriteLightingReport();
            f9 = down;
        }
        t.DropDraw(backend, style);

        if (t.Cover() > 0.0f) {
            ui::DrawList coverList;
            ui::shape::Rect(coverList, 0.0f, 0.0f, 1.0f, 1.0f, ui::Color{0, 0, 0, static_cast<std::uint8_t>(t.Cover() * 255.0f)});
            ui::Submit(backend, coverList);
        }
        float pillY = 0.004f;
        const auto pill = [&](const std::string& s) {
            if (s.empty()) return;
            ui::DrawCmd d;
            d.kind = ui::DrawCmd::Text;
            d.text = s;
            d.scale = 0.25f;
            d.font = ui::font::Bold;
            d.color = {235, 235, 240, 255};
            const float padX = 0.006f, h = 0.026f;
            float tw = ui::TextWidth(d.text, d.scale, d.font, style);
            if (tw > 0.94f) d.scale *= 0.94f / tw, tw = 0.94f;
            const float w = tw + 2 * padX, x = 1.0f - w - 0.008f;
            d.x = x + padX;
            d.y = pillY + (h - d.scale * style.textHeight) * 0.5f;
            ui::DrawList pillList;
            ui::shape::Round(pillList, x, pillY, w, h, h * 0.5f, ui::Color{style.panel.r, style.panel.g, style.panel.b, 200},
                             ui::Color{style.panel.r, style.panel.g, style.panel.b, 200}, style.aspect, 5, 1);
            ui::shape::Ring(pillList, x, pillY, w, h, h * 0.5f, 0.0015f, style.edge, style.edge2, style.aspect, 5);
            ui::Submit(backend, pillList);
            backend.Draw(d);
            pillY += h + 0.004f;
        };
        pill(t.Status());
        pill(t.Notice());
        if (t.settings.featureDebug) {
            float y = pillY + 0.002f;
            const auto& lines = t.DebugLines();
            if (lines.empty()) {
                ui::DrawCmd d;
                d.kind = ui::DrawCmd::Text;
                d.text = "FEATURE DEBUG ON: use any mod menu feature to see what it did";
                d.scale = 0.24f;
                d.color = {200, 200, 210, 255};
                d.x = 1.0f - ui::TextWidth(d.text, d.scale, d.font, style) - 0.014f;
                d.y = y + 0.004f;
                backend.Draw(d);
            }
            for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
                ui::DrawCmd d;
                d.kind = ui::DrawCmd::Text;
                d.text = it->text;
                d.scale = 0.24f;
                d.color = it->level == 0 ? ui::Color{130, 235, 150, 255} : it->level == 1 ? ui::Color{250, 210, 90, 255}
                        : it->level == 2 ? ui::Color{255, 115, 105, 255} : ui::Color{220, 220, 228, 255};
                const float w = ui::TextWidth(d.text, d.scale, d.font, style) + 0.012f, h = 0.024f;
                ui::DrawList bgList;
                ui::shape::Round(bgList, 1.0f - w - 0.008f, y, w, h, h * 0.5f, ui::Color{0, 0, 0, 175}, ui::Color{0, 0, 0, 175}, style.aspect, 5, 1);
                ui::Submit(backend, bgList);
                d.x = 1.0f - w - 0.008f + 0.006f;
                d.y = y + (h - d.scale * style.textHeight) * 0.5f;
                backend.Draw(d);
                y += h + 0.004f;
            }
        }
        if (!t.OverlayRects().empty()) {
            ui::DrawList rl;
            for (const auto& q : t.OverlayRects())
                ui::shape::Rect(rl, q.x, q.y, q.w, q.h, ui::Color{static_cast<std::uint8_t>(q.rgba >> 24), static_cast<std::uint8_t>(q.rgba >> 16),
                                                               static_cast<std::uint8_t>(q.rgba >> 8), static_cast<std::uint8_t>(q.rgba)});
            ui::Submit(backend, rl);
        }
        for (const auto& l : t.EspLabels()) {
            static const ui::Color kMark[6] = {{190, 196, 206, 255}, {93, 182, 229, 255}, {120, 124, 132, 255}, {255, 205, 90, 255}, {80, 140, 255, 255}, {255, 84, 76, 255}};
            const float near1 = std::clamp(1.0f - (l.dist - 8.0f) / 70.0f, 0.0f, 1.0f);
            const float z = 0.72f + 0.28f * near1;
            const auto fade = [&](ui::Color c) { c.a = static_cast<std::uint8_t>(static_cast<float>(c.a) * (0.62f + 0.38f * near1)); return c; };
            const float s1 = 0.20f * z, s2 = 0.155f * z, px = 0.0060f * z, py = 0.0055f * z, gap = 0.0070f * z;
            const float wn = ui::TextWidth(l.name, s1, ui::font::Bold, style), wi = ui::TextWidth(l.info, s2, ui::font::Regular, style);
            const float we = l.extra.empty() ? 0.0f : ui::TextWidth(l.extra, s2, ui::font::Regular, style);
            const float mark = 0.0016f * z, lead = mark + 0.0040f * z, inner = std::max({wn + gap + wi, we, 0.040f * z}), w = inner + lead + px * 2.0f;
            const float h1 = s1 * style.textHeight, h2 = l.extra.empty() ? 0.0f : s2 * style.textHeight, bar = l.hp >= 0.0f ? 0.0034f * z : 0.0f;
            const float h = py * 2.0f + h1 + h2 + (bar > 0.0f ? bar + 0.0035f * z : 0.0f);
            const float bx = l.x - w * 0.5f, by = l.y - h - 0.006f, tx = bx + px + lead;
            const ui::Color m = fade(kMark[l.kind >= 0 && l.kind < 6 ? l.kind : 0]);
            ui::DrawList L;
            ui::shape::Round(L, bx, by, w, h, 0.0070f * z, fade({9, 10, 13, 205}), fade({9, 10, 13, 205}), style.aspect, 5, 1);
            ui::shape::Rect(L, bx + px, by + py, mark, h - py * 2.0f, m);
            if (bar > 0.0f) {
                const float y = by + h - py - bar;
                ui::shape::Rect(L, tx, y, inner, bar, fade({255, 255, 255, 38}));
                ui::shape::Rect(L, tx, y, inner * l.hp, bar, fade(l.hp > 0.6f ? ui::Color{86, 220, 128, 255} : l.hp > 0.3f ? ui::Color{245, 196, 72, 255} : ui::Color{255, 84, 76, 255}));
            }
            ui::Submit(backend, L);
            ui::DrawCmd d;
            d.kind = ui::DrawCmd::Text;
            d.text = l.name, d.scale = s1, d.font = ui::font::Bold, d.color = fade({246, 248, 252, 255}), d.x = tx, d.y = by + py;
            backend.Draw(d);
            d.text = l.info, d.scale = s2, d.font = ui::font::Regular, d.color = fade({160, 167, 180, 255}), d.x = tx + inner - wi, d.y = by + py + (s1 - s2) * style.textHeight * 0.6f;
            backend.Draw(d);
            if (!l.extra.empty()) { d.text = l.extra, d.x = tx, d.y = by + py + h1; backend.Draw(d); }
        }
        if (const auto& sc = t.Street(); sc.show > 0.01f && !sc.street.empty()) {
            const float e = sc.show * sc.show * (3.0f - 2.0f * sc.show);
            const auto fade = [&](ui::Color c) { c.a = static_cast<std::uint8_t>(static_cast<float>(c.a) * e); return c; };
            const float s1 = 0.30f, s2 = 0.185f, px = 0.0110f, py = 0.0090f, mark = 0.0018f, lead = mark + 0.0065f;
            const float w1 = ui::TextWidth(sc.street, s1, ui::font::Bold, style), w2 = sc.under.empty() ? 0.0f : ui::TextWidth(sc.under, s2, ui::font::Regular, style);
            const float h1 = s1 * style.textHeight, h2 = sc.under.empty() ? 0.0f : s2 * style.textHeight + 0.0035f;
            const float w = std::max({w1, w2, 0.06f}) + lead + px * 2.0f, h = h1 + h2 + py * 2.0f;
            const float x = sc.place == 2 ? 0.018f : 0.5f - w * 0.5f, y = (sc.place == 1 ? 0.030f : sc.place == 2 ? 0.690f - h : 0.945f - h) + (1.0f - e) * 0.008f;
            ui::DrawList L;
            const ui::Color back = fade({style.panel.r, style.panel.g, style.panel.b, 205});
            ui::shape::Round(L, x, y, w, h, 0.0100f, back, back, style.aspect, 6, 1);
            ui::shape::Ring(L, x, y, w, h, 0.0100f, 0.0010f, fade({255, 255, 255, 30}), fade({255, 255, 255, 30}), style.aspect, 6);
            ui::shape::Round(L, x + px, y + py + 0.001f, mark, h - py * 2.0f - 0.002f, mark * 0.5f, fade(style.edge), fade(style.edge2), style.aspect, 4, 1);
            ui::Submit(backend, L);
            ui::DrawCmd d;
            d.kind = ui::DrawCmd::Text;
            d.text = sc.street, d.scale = s1, d.font = ui::font::Bold, d.color = fade({248, 249, 252, 255}), d.x = x + px + lead, d.y = y + py;
            backend.Draw(d);
            if (!sc.under.empty()) { d.text = sc.under, d.scale = s2, d.font = ui::font::Regular, d.color = fade({178, 184, 196, 255}), d.y = y + py + h1 + 0.0035f; backend.Draw(d); }
        }
        drawMenu();
        if (t.Searching()) {
            const float w = 0.46f, rowH = 0.029f, x = 0.5f - w * 0.5f, y = 0.22f;
            auto results = t.SearchRows();
            const float h = 0.075f + rowH * static_cast<float>(std::max<std::size_t>(results.size(), 1)) + 0.035f;
            ui::DrawList box;
            ui::shape::Round(box, x, y, w, h, 0.014f, ui::Color{style.panel.r, style.panel.g, style.panel.b, 240},
                             ui::Color{style.panel.r, style.panel.g, style.panel.b, 240}, style.aspect, 6, 1);
            ui::shape::Ring(box, x, y, w, h, 0.014f, 0.0018f, style.edge, style.edge2, style.aspect, 6);
            ui::Submit(backend, box);
            auto text = [&](const std::string& str, float tx, float ty, float scale, ui::Color c, bool bold) {
                ui::DrawCmd d;
                d.kind = ui::DrawCmd::Text;
                d.text = str;
                d.scale = scale;
                if (bold) d.font = ui::font::Bold;
                d.color = c;
                d.x = tx;
                d.y = ty;
                backend.Draw(d);
                return ui::TextWidth(str, scale, d.font, style);
            };
            const float px = x + 0.016f;
            text(t.SearchTitle(), px, y + 0.010f, 0.22f, style.accent, true);
            const std::string& typed = t.SearchText();
            if (typed.empty()) {
                text(t.SearchingFeatures() ? "type a feature or command (settime 6pm, spawnveh...)  -  Up/Down: recent" : "type a name...", px, y + 0.034f,
                     0.32f, ui::Color{150, 150, 160, 255}, true);
            } else {
                float tw = text(typed, px, y + 0.034f, 0.32f, ui::Color{245, 245, 250, 255}, true);
                text(t.SearchCompletion(), px + tw, y + 0.034f, 0.32f, ui::Color{125, 125, 135, 255}, true);
            }
            float ry = y + 0.078f;
            if (results.empty()) text(typed.empty() ? "nothing recent yet" : "no match", px, ry, 0.26f, ui::Color{170, 170, 180, 255}, false);
            for (std::size_t k = 0; k < results.size(); ++k, ry += rowH) {
                const auto& r = results[k];
                const bool sel = static_cast<int>(k) == t.SearchSel();
                ui::DrawList hl;
                if (sel) ui::shape::Round(hl, x + 0.008f, ry - 0.004f, w - 0.016f, rowH - 0.002f, 0.006f, style.rowSel0.a > 200 ? style.rowSel0 : style.accent,
                                          style.rowSel0.a > 200 ? style.rowSel0 : style.accent2, style.aspect, 4, 1);
                const float sc = 0.24f, tagSc = 0.17f;
                const ui::Color nameC = sel ? (style.rowSel0.a > 200 ? style.textSelected : ui::Color{255, 255, 255, 255}) : ui::Color{225, 225, 232, 255};
                const ui::Color dimC = sel ? ui::Color{nameC.r, nameC.g, nameC.b, 170} : ui::Color{140, 140, 152, 255};
                float right = x + w - 0.016f;
                std::string where = r.where;
                for (std::size_t p = where.find(" > "); p != std::string::npos; p = where.find(" > ", p + 3)) where.replace(p, 3, "  >  ");
                if (!where.empty()) {
                    where = ui::FitText(where, w * 0.40f, tagSc, ui::font::Regular, style);
                    const float tw = ui::TextWidth(where, tagSc, ui::font::Regular, style);
                    right -= tw;
                }
                if (r.state >= 0) {
                    const float cw = 0.026f, ch = rowH * 0.56f, cx0 = right - cw - 0.008f, cy0 = ry + (rowH - 0.004f - ch) * 0.5f - 0.002f;
                    const ui::Color on = sel && style.rowSel0.a > 200 ? style.textSelected : style.accent;
                    ui::shape::Round(hl, cx0, cy0, cw, ch, ch * 0.5f, r.state ? on : ui::Color{255, 255, 255, 40}, r.state ? on : ui::Color{255, 255, 255, 40},
                                     style.aspect, 4, 1);
                }
                ui::Submit(backend, hl);
                if (!where.empty()) text(where, right, ry + 0.003f, tagSc, dimC, false);
                float nameMax = right - px - 0.012f;
                if (r.state >= 0) {
                    const float cw = 0.026f, cx0 = right - cw - 0.008f;
                    const ui::Color onTxt = sel && style.rowSel0.a > 200 ? style.rowSel0 : ui::Color{255, 255, 255, 255};
                    ui::DrawCmd d;
                    d.kind = ui::DrawCmd::Text, d.text = r.state ? "ON" : "OFF", d.scale = 0.15f, d.font = ui::font::Bold;
                    d.color = r.state ? onTxt : ui::Color{200, 200, 210, 255}, d.x = cx0 + cw * 0.5f, d.y = ry + 0.0035f, d.align = ui::Align::Center;
                    backend.Draw(d);
                    nameMax = cx0 - px - 0.008f;
                }
                const float starH = rowH * 0.56f;
                const std::string nm = ui::FitText(r.command ? "> " + r.name : r.name, nameMax - (r.star ? ui::BadgeWidth(r.star, starH, sc * 0.82f, style) + 0.005f : 0.0f), sc, ui::font::Bold, style);
                text(nm, px, ry, sc, nameC, true);
                if (r.star) {
                    ui::DrawList sb;
                    ui::BadgeMark(sb, r.star, px + ui::TextWidth(nm, sc, ui::font::Bold, style) + 0.005f, ry + (rowH - 0.004f - starH) * 0.5f - 0.002f, starH, sc * 0.82f, style);
                    ui::Submit(backend, sb);
                }
            }
            char foot[160];
            std::snprintf(foot, sizeof(foot), "%d of %d    Up/Down pick (wraps)    PgUp/PgDn page    Tab complete    Enter %s    Esc close",
                          results.empty() ? 0 : t.SearchPos() + 1, t.SearchTotal(), t.SearchEnterHint().c_str());
            if (g_pad.recent) std::snprintf(foot, sizeof(foot), "%d of %d    Up/Down pick    Left/Right letter    Y next letter    X delete    A %s    B close",
                          results.empty() ? 0 : t.SearchPos() + 1, t.SearchTotal(), t.SearchEnterHint().c_str());
            text(foot, px, y + h - 0.028f, 0.19f, ui::Color{160, 160, 170, 255}, false);
        }
        if (t.Browsing()) {
            const float w = 0.40f, rowH = 0.030f, x = t.BrowseKind() == 0 ? 0.30f : 0.03f, y = 0.18f;
            const int rows = 16;
            const float h = 0.095f + rowH * rows + 0.040f;
            ui::DrawList box;
            ui::shape::Round(box, x, y, w, h, 0.014f, ui::Color{style.panel.r, style.panel.g, style.panel.b, 235},
                             ui::Color{style.panel.r, style.panel.g, style.panel.b, 235}, style.aspect, 6, 1);
            ui::shape::Ring(box, x, y, w, h, 0.014f, 0.0018f, style.edge, style.edge2, style.aspect, 6);
            ui::Submit(backend, box);
            auto text = [&](const std::string& str, float tx, float ty, float scale, ui::Color c, bool bold) {
                ui::DrawCmd d;
                d.kind = ui::DrawCmd::Text;
                d.text = str;
                d.scale = scale;
                if (bold) d.font = ui::font::Bold;
                d.color = c;
                d.x = tx;
                d.y = ty;
                backend.Draw(d);
                return ui::TextWidth(str, scale, d.font, style);
            };
            if (t.BrowseKind() != 0 && t.BrowseCount() > 0) {
                const float cx = 0.52f, cw = 0.44f, cy = 0.80f, ch = 0.085f;
                ui::DrawList card;
                ui::shape::Round(card, cx, cy, cw, ch, 0.014f, ui::Color{style.panel.r, style.panel.g, style.panel.b, 225},
                                 ui::Color{style.panel.r, style.panel.g, style.panel.b, 225}, style.aspect, 6, 1);
                ui::shape::Ring(card, cx, cy, cw, ch, 0.014f, 0.0018f, style.edge, style.edge2, style.aspect, 6);
                ui::Submit(backend, card);
                std::string nm = t.BrowseRow(t.BrowseSel());
                if (nm.size() > 48) nm = nm.substr(0, 45) + "...";
                text(nm, cx + 0.016f, cy + 0.014f, 0.32f, ui::Color{255, 255, 255, 255}, true);
                text(t.BrowseRowShown(t.BrowseSel()) ? "Live preview    Enter keep    Esc remove" : "Loading the preview...", cx + 0.016f, cy + 0.053f, 0.21f,
                     ui::Color{170, 170, 180, 255}, false);
            }
            const float px = x + 0.016f;
            static const char* const kTabs[3] = {"CLOTHES", "VEHICLES", "PEDS"};
            float tx = px;
            for (int k = 0; k < 3; ++k)
                tx += text(kTabs[k], tx, y + 0.010f, 0.20f, k == t.BrowseKind() ? style.accent : ui::Color{120, 120, 130, 255}, true) + 0.016f;
            std::string title = t.BrowseTitle();
            if (t.BrowseKind() == 0) title = "<  " + title + "  >";
            text(title, px, y + 0.034f, 0.27f, ui::Color{245, 245, 250, 255}, true);
            const std::string& typed = t.BrowseText();
            text(typed.empty() ? "type to filter..." : "filter: " + typed, px, y + 0.064f, 0.21f,
                 typed.empty() ? ui::Color{140, 140, 150, 255} : ui::Color{235, 235, 240, 255}, false);
            const int n = t.BrowseCount(), sel = t.BrowseSel();
            const int first = std::clamp(sel - rows / 2, 0, std::max(0, n - rows));
            float ry = y + 0.095f;
            if (n == 0)
                text(t.BrowseLoading() ? "loading the list... (clothes: the first time takes a minute)" : "nothing matches", px, ry, 0.24f,
                     ui::Color{170, 170, 180, 255}, false);
            for (int k = first; k < std::min(n, first + rows); ++k, ry += rowH) {
                const bool on = k == sel;
                if (on) {
                    ui::DrawList hl;
                    ui::shape::Round(hl, x + 0.008f, ry - 0.004f, w - 0.016f, rowH - 0.002f, 0.008f, style.accent, style.accent, style.aspect, 4, 1);
                    ui::Submit(backend, hl);
                }
                std::string r = t.BrowseRow(k);
                if (r.size() > 52) r = r.substr(0, 49) + "...";
                if (t.BrowseRowShown(k)) r += "   [showing]";
                if (t.BrowseStar(k)) {
                    ui::DrawList sb;
                    ui::BadgeMark(sb, t.BrowseStar(k), px + ui::TextWidth(r, 0.24f, on ? ui::font::Bold : ui::font::Regular, style) + 0.005f, ry, rowH * 0.56f, 0.20f, style);
                    ui::Submit(backend, sb);
                }
                text(r, px, ry, 0.24f, on ? ui::Color{255, 255, 255, 255} : ui::Color{215, 215, 225, 255}, on);
            }
            char foot[160];
            std::snprintf(foot, sizeof(foot), "%d of %d   Up/Down/PgUp/PgDn pick   %sTab clothes/vehicles/peds   Enter keep   Esc undo",
                          n ? sel + 1 : 0, n, t.BrowseKind() == 0 ? "Left/Right category   " : "");
            if (g_pad.recent) std::snprintf(foot, sizeof(foot), "%d of %d   D-pad and LB/RB pick   %sY clothes/vehicles/peds   A keep   B undo",
                          n ? sel + 1 : 0, n, t.BrowseKind() == 0 ? "Left/Right category   " : "");
            text(foot, px, y + h - 0.030f, 0.17f, ui::Color{160, 160, 170, 255}, false);
        }
        t.CostEnd();
        wait(0);
    }
}

}

namespace {
using OpenFn = bool(__fastcall*)(std::uint32_t);
using NativeFn = void (*)(void*);
OpenFn g_openOrig = nullptr;
NativeFn g_promptOrig = nullptr;
void WardHex(FILE* f, const char* what, unsigned long long at, unsigned bytes) {
    unsigned long long v[64] = {};
    const unsigned n = bytes / 8 > 64 ? 64 : bytes / 8;
    if (!vicat::SnapRead(v, at, n * 8ull)) return;
    std::fprintf(f, "  %s %llX:", what, at);
    for (unsigned i = 0; i < n; ++i) std::fprintf(f, " %llX", v[i]);
    std::fprintf(f, "\n");
}
void WardCapture() {
    static std::atomic<std::uint32_t> last{0};
    static std::atomic<int> done{0};
    const std::uint32_t now = GetTickCount();
    const std::uint32_t before = last.exchange(now);
    const bool rec = wardhook::recordAll.load();
    if (rec) { char lb[120]; std::snprintf(lb, sizeof(lb), "trainer: wardcap diag: enter rec=1 done=%d gap=%u", done.load(), now - before); shvi::api()->log(lb); }
    if (done.load() >= (rec ? 20 : 4)) { if (rec) shvi::api()->log("trainer: wardcap diag: return at done-cap"); return; }
    if (!rec && before && now - before < 3000) return;
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    if (!base) { if (wardhook::recordAll.load()) shvi::api()->log("trainer: wardcap diag: return no base"); return; }
    unsigned long long prog08 = 0;
    { unsigned long long progs[400]; const unsigned np = vicat::LivePrograms(base, progs, nullptr);
      for (unsigned i = 0; i < np; ++i) if (vicat::ProgramHash(progs[i]) == 0x08D17348u) { prog08 = progs[i]; break; } }
    unsigned n = 0;
    unsigned long long items = 0;
    const unsigned long long list = reinterpret_cast<unsigned long long>(base) + 0x098FADC8u;
    if (!vicat::SnapRead(&n, list + 4, 4) || !vicat::SnapRead(&items, list + 8, 8) || n > 4096) n = 0, items = 0;
    char path[MAX_PATH] = {};
    GetModuleFileNameA(GetModuleHandleW(L"shvi_core.dll"), path, MAX_PATH - 20);
    char* slash = std::strrchr(path, '\\');
    if (!slash) { if (wardhook::recordAll.load()) shvi::api()->log("trainer: wardcap diag: return no slash (module path empty)"); return; }
    std::strcpy(slash + 1, "wardcapture.txt");
    FILE* f = wardhook::recordAll.load() ? std::fopen(path, done.fetch_add(1) ? "a" : "w") : nullptr;
    if (wardhook::recordAll.load()) { char lb[320]; std::snprintf(lb, sizeof(lb), "trainer: wardcap diag: fopen %s -> %s", path, f ? "OK" : "FAILED"); shvi::api()->log(lb); }
    if (f) std::fprintf(f, "OPEN tick %u, screen %08X, %u instances\n", now, wardhook::lastApp.load(), n);
    (void)items;
    int threads = 0, frames = 0;
    for (unsigned long long thr : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        unsigned rootHash = 0;
        if (!vicat::ThreadCheck(thr, &rootHash) || !vicat::SnapRead(&fr, thr + 0x48, 8) || !vicat::SnapRead(&fb, thr + 0x40, 8)) continue;
        ++threads;
        if (f) std::fprintf(f, "thread %llX root %08X\n", thr, rootHash);
        for (; fr >= fb; fr -= 56) {
            unsigned long long q[7] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 56)) break;
            vicat::SnapRead(&h, q[1] + 0x10, 4);
            vicat::SnapRead(&code, q[1] + 0xE8, 8);
            if (f) std::fprintf(f, " frame %08X:%llX args %llX locals %llX delegate %llX\n", h, q[0] - code, q[2], q[3], q[6]);
            ++frames;
            if (h == 0x08D17348u && q[0] - code == 0x5AAA7ull) {
                unsigned long long self = 0;
                if (vicat::SnapRead(&self, q[2], 8)) wardhook::seenThis.store(self);
            }
            if (f && h == 0x08D17348u && prog08) {
                unsigned long long selfp = 0;
                if (vicat::SnapRead(&selfp, q[2], 8)) {
                    unsigned long long cptr = 0;
                    vicat::SnapRead(&cptr, selfp, 8);
                    std::fprintf(f, "  SHOPMENU frame_fn=%llX screenobj=%llX class=%llX cls=%llX (screen %08X)\n",
                                 q[0] - code, selfp, cptr, cptr - prog08, wardhook::lastApp.load());
                    unsigned long long mt[64] = {};
                    if (cptr && vicat::SnapRead(mt, cptr, sizeof(mt))) {
                        std::fprintf(f, "    classslots:");
                        for (int s = 0; s < 64; ++s)
                            if (mt[s] > prog08 && mt[s] < prog08 + 0x8000000ull) std::fprintf(f, " [%d]=%llX", s, mt[s] - prog08);
                        std::fprintf(f, "\n");
                    }
                }
            }
            if (!f) continue;
            WardHex(f, "args", q[2], 48 * 8);
            WardHex(f, "locals", q[3], 24 * 8);
            unsigned long long a[3] = {};
            if (vicat::SnapRead(a, q[2], sizeof(a)))
                for (int k = 0; k < 3; ++k)
                    if (a[k] > 0x10000 && a[k] < 0x7FFFFFFFFFFFull) WardHex(f, k == 0 ? "arg0->" : k == 1 ? "arg1->" : "arg2->", a[k] - 0x20, 0x1E0);
        }
    }
    if (!f) return;
    std::fclose(f);
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: wardrobe capture: %d threads, %d frames written to wardcapture.txt", threads, frames);
    shvi::api()->log(b);
}
void ReadySay();
bool __fastcall WardOpen(std::uint32_t app) {
    ReadySay();
    {
        static std::atomic<std::uint32_t> lastApp{0}, lastMs{0};
        const std::uint32_t now = GetTickCount();
        if (lastApp.exchange(app) != app || now - lastMs.load() > 3000) {
            char b[64];
            std::snprintf(b, sizeof(b), "trainer: screen opened %08X", app);
            shvi::api()->log(b);
        }
        lastMs.store(now);
    }
    wardhook::lastApp.store(app);
    if (app == 0x4CE02008u || wardhook::recordAll.load()) WardCapture();
    if (app == 0x4CE02008u) {
        wardhook::opens.fetch_add(1);
        if (wardhook::Active()) {
            wardhook::openedMs.store(GetTickCount());
            wardhook::activeUntil.store(GetTickCount() + 1500);
        }
    }
    return g_openOrig(app);
}
void WardPrompt(void* ctx) {
    __try {
        auto* args = *static_cast<std::uint64_t**>(ctx);
        if (args) {
            wardhook::promptLo.store(args[0]), wardhook::promptHi.store(args[1]);
            wardhook::promptMs.store(GetTickCount());
            const std::uint64_t cl = wardhook::copyLo.load();
            if (cl && args[0] == cl && args[1] == wardhook::copyHi.load()) {
                const std::uint32_t until = GetTickCount() + 4000;
                if (wardhook::activeUntil.load() < until) wardhook::activeUntil.store(until);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_promptOrig(ctx);
}
struct SceneHook {
    std::uint32_t rva;
    unsigned char bytes[10];
    int slot, mode;
};
constexpr SceneHook kScene[] = {
    {0x03C13640u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x58, 0x83, 0x79, 0x10, 0x00}, 2, 1},
    {0x03C135B0u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x58, 0x83, 0x79, 0x10, 0x00}, 2, 1},
    {0x03C13760u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x68, 0x83, 0x79, 0x10, 0x00}, 2, 1},
    {0x03C136D0u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x58, 0x83, 0x79, 0x10, 0x00}, 2, 1},
    {0x04C139B0u, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x50, 0x83, 0x79, 0x10}, 0, 1},
    {0x03C096B0u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10, 0x00}, 0, 1},
    {0x03C19FE0u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10, 0x00}, 1, 2},
    {0x03CCFEE0u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x58, 0x83, 0x79, 0x10, 0x00}, 1, 1},
    {0x03CD6540u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10, 0x00}, 1, 1},
    {0x03CD6730u, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x78, 0x83, 0x79}, 1, 1},
    {0x03CD5500u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10, 0x00}, 1, 1},
};
constexpr int kSceneCount = static_cast<int>(sizeof(kScene) / sizeof(kScene[0]));
NativeFn g_sceneOrig[kSceneCount] = {};
void SceneMove(void* ctx, int i) {
    __try {
        auto* args = *static_cast<std::uint64_t**>(ctx);
        if (args) wardhook::MovePoint(args, kScene[i].slot, kScene[i].mode, i);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
template <int I>
void SceneDetour(void* ctx) {
    SceneMove(ctx, I);
    g_sceneOrig[I](ctx);
}
template <int... I>
void* SceneDetourAt(int i, std::integer_sequence<int, I...>) {
    void* table[] = {reinterpret_cast<void*>(&SceneDetour<I>)...};
    return table[i];
}
int InstallSceneHooks(unsigned char* base, unsigned long long size) {
    int got = 0;
    for (int i = 0; i < kSceneCount; ++i) {
        const SceneHook& h = kScene[i];
        if (size < h.rva + 16 || std::memcmp(base + h.rva, h.bytes, sizeof(h.bytes)) != 0) continue;
        void* det = SceneDetourAt(i, std::make_integer_sequence<int, kSceneCount>{});
        if (MH_CreateHook(base + h.rva, det, reinterpret_cast<void**>(&g_sceneOrig[i])) == MH_OK && vyhook::On(base + h.rva) == MH_OK)
            ++got;
    }
    return got;
}

namespace moviehook {
using CreateInstFn = long long(__fastcall*)(void* def, long long a2, unsigned a3, long long a4, long long a5);
inline CreateInstFn g_orig = nullptr;
inline std::atomic<unsigned long long> g_phoneImpl{0}, g_phoneRoot{0}, g_phoneDef{0};
inline std::atomic<int> g_seen{0};
inline std::atomic<unsigned long long> g_phoneAdvance{0};
inline std::atomic<unsigned> g_phoneGen{0};
inline const char* UrlOf(void* def) {
    __try {
        using UrlFn = const char*(__fastcall*)(void*);
        return (*reinterpret_cast<UrlFn**>(def))[12](def);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
long long __fastcall Detour(void* def, long long a2, unsigned a3, long long a4, long long a5) {
    const long long impl = g_orig(def, a2, a3, a4, a5);
    const char* url = UrlOf(def);
    char name[200] = {};
    if (url) vicat::SnapRead(name, reinterpret_cast<unsigned long long>(url), sizeof(name) - 1);
    unsigned long long root = 0;
    if (impl) vicat::SnapRead(&root, static_cast<unsigned long long>(impl) + 24, 8);
    const bool phone = std::strstr(name, ",1379793,") != nullptr;
    if (phone) g_phoneImpl = static_cast<unsigned long long>(impl), g_phoneRoot = root, g_phoneDef = reinterpret_cast<unsigned long long>(def), ++g_phoneGen;
    else if (impl && static_cast<unsigned long long>(impl) == g_phoneImpl.load()) {
        g_phoneImpl = 0, g_phoneRoot = 0, ++g_phoneGen;
        shvi::api()->log("moviehook: the phone movie's memory went to another movie: phone apps wait for the next phone");
    }
    if (impl && std::strstr(name, ",314641,")) hudhide::movie = static_cast<unsigned long long>(impl), ++hudhide::gen;
    else if (impl && static_cast<unsigned long long>(impl) == hudhide::movie.load()) hudhide::movie = 0, ++hudhide::gen;
    if (phone && impl) {
        unsigned long long vt = 0, adv = 0;
        if (vicat::SnapRead(&vt, static_cast<unsigned long long>(impl), 8) && vicat::SnapRead(&adv, vt + 176, 8) && vicat::Plausible(adv)) g_phoneAdvance = adv;
    }
    if (g_seen.fetch_add(1) < 400 || phone) {
        char b[320];
        std::snprintf(b, sizeof(b), "moviehook: %smovie \"%.150s\" def %llX impl %llX root %llX", phone ? "PHONE " : "", name,
                      reinterpret_cast<unsigned long long>(def), static_cast<unsigned long long>(impl), root);
        shvi::api()->log(b);
    }
    return impl;
}
inline bool Install(unsigned char* base, unsigned long long size) {
    static const unsigned char kBytes[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x01};
    const unsigned long long rva = 0x1723320;
    if (size < rva + 16 || std::memcmp(base + rva, kBytes, sizeof(kBytes)) != 0) { shvi::api()->log("trainer: movie hook: bytes differ (other game build): off"); return false; }
    const bool ok = MH_CreateHook(base + rva, reinterpret_cast<void*>(&Detour), reinterpret_cast<void**>(&g_orig)) == MH_OK && vyhook::On(base + rva) == MH_OK;
    shvi::api()->log(ok ? "trainer: movie hook: on (logs every movie the game makes)" : "trainer: movie hook: could not hook");
    return ok;
}
}

namespace phonetile {
struct GValue { unsigned long long link[2]; unsigned long long oi; unsigned type, pad; unsigned long long data, aux; };
static_assert(sizeof(GValue) == 48, "GFx::Value is 48 bytes here");
inline GValue Blank() { GValue v{}; v.link[0] = v.link[1] = ~0ull; return v; }
inline GValue Str(const char* s) { GValue v = Blank(); v.type = 6; v.data = reinterpret_cast<unsigned long long>(s); return v; }
inline GValue Num(double d) { GValue v = Blank(); v.type = 5; std::memcpy(&v.data, &d, 8); return v; }
inline GValue Bool(bool on) { GValue v = Blank(); v.type = 2; v.data = on ? 1 : 0; return v; }
inline bool IsObj(const GValue& v) { return (v.type & 0x0F) == 0x0A || (v.type & 0x0F) == 0x08 || (v.type & 0x0F) == 0x09; }
using AdvanceFn = float(__fastcall*)(void* self, float dt, unsigned n, bool cap);
inline AdvanceFn g_advOrig = nullptr;
inline std::atomic<unsigned long long> g_advTarget{0};
inline std::atomic<bool> g_on{false}, g_hooked{false};
inline unsigned char* g_base = nullptr;
inline unsigned long long g_size = 0;
inline unsigned long long g_root = 0;
inline bool g_broken = false;
inline const char* g_lastCall = "";
inline void Log(const char* m) { if (shvi::api() && shvi::api()->log) shvi::api()->log(m); }
inline unsigned long long g_fRip = 0, g_fAddr = 0, g_fStack[12] = {};
inline int g_fN = 0;
inline int FaultNote(EXCEPTION_POINTERS* ep) {
    g_fN = 0;
    g_fRip = ep && ep->ContextRecord ? ep->ContextRecord->Rip : 0;
    g_fAddr = ep && ep->ExceptionRecord && ep->ExceptionRecord->NumberParameters > 1 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
    const unsigned long long lo = reinterpret_cast<unsigned long long>(g_base), hi = lo + g_size;
    if (ep && ep->ContextRecord && lo) {
        const unsigned long long sp = ep->ContextRecord->Rsp;
        for (int i = 0; i < 400 && g_fN < 12; ++i) {
            unsigned long long v = 0;
            if (!vicat::SnapRead(&v, sp + i * 8ull, 8)) break;
            if (v > lo && v < hi) g_fStack[g_fN++] = v - lo;
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
inline bool P_New(const char* cls, GValue* out) {
    using Fn = void(__fastcall*)(unsigned long long, GValue*, const char*, GValue*, unsigned long long);
    if (g_broken) return false;
    g_lastCall = cls;
    __try { reinterpret_cast<Fn>(g_base + 0x14C4C60)(g_root, out, cls, nullptr, 0); return IsObj(*out); }
    __except (FaultNote(GetExceptionInformation())) { g_broken = true; return false; }
}
inline bool P_NewArgs(const char* cls, GValue* args, unsigned long long n, GValue* out) {
    using Fn = void(__fastcall*)(unsigned long long, GValue*, const char*, GValue*, unsigned long long);
    if (g_broken) return false;
    g_lastCall = cls;
    __try { reinterpret_cast<Fn>(g_base + 0x14C4C60)(g_root, out, cls, args, n); return IsObj(*out); }
    __except (FaultNote(GetExceptionInformation())) { g_broken = true; return false; }
}
inline bool P_Root(GValue* out) {
    using Fn = bool(__fastcall*)(unsigned long long, GValue*, const char*);
    if (g_broken) return false;
    g_lastCall = "root";
    __try { return reinterpret_cast<Fn>(g_base + 0x124A7B0)(g_root, out, "root") && (out->type & 0x0F) == 0x0A && out->oi; }
    __except (FaultNote(GetExceptionInformation())) { g_broken = true; return false; }
}
inline bool P_Get(const GValue* o, const char* name, GValue* out) {
    using Fn = bool(__fastcall*)(unsigned long long, unsigned long long, const char*, GValue*);
    if (g_broken || !IsObj(*o)) return false;
    g_lastCall = name;
    __try { return reinterpret_cast<Fn>(g_base + 0x595C10)(g_root, o->data, name, out); }
    __except (FaultNote(GetExceptionInformation())) { g_broken = true; return false; }
}
inline bool P_Set(const GValue* o, const char* name, const GValue* v) {
    using Fn = bool(__fastcall*)(unsigned long long, unsigned long long, const char*, const GValue*);
    if (g_broken || !IsObj(*o)) return false;
    g_lastCall = name;
    __try { return reinterpret_cast<Fn>(g_base + 0xEA9050)(g_root, o->data, name, v); }
    __except (FaultNote(GetExceptionInformation())) { g_broken = true; return false; }
}
inline bool P_Inv(const GValue* o, const char* name, GValue* args, unsigned long long n, GValue* res) {
    using Fn = bool(__fastcall*)(unsigned long long, unsigned long long, GValue*, const char*, GValue*, unsigned long long);
    if (g_broken || !IsObj(*o)) return false;
    g_lastCall = name;
    __try { return reinterpret_cast<Fn>(g_base + 0xEAD860)(g_root, o->data, res, name, args, n); }
    __except (FaultNote(GetExceptionInformation())) { g_broken = true; return false; }
}
inline void P_Rel(GValue* v) {
    using Fn = void(__fastcall*)(GValue*, unsigned long long);
    if (!(v->type & 0x40)) return;
    __try { reinterpret_cast<Fn>(g_base + 0xEAEC00)(v, v->data); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    v->type = 0, v->oi = 0, v->data = 0;
}
inline double NumOf(const GValue& v) {
    switch (v.type & 0x0F) {
        case 5: { double d; std::memcpy(&d, &v.data, 8); return d; }
        case 3: return static_cast<double>(static_cast<int>(v.data & 0xFFFFFFFFu));
        case 4: return static_cast<double>(static_cast<unsigned>(v.data & 0xFFFFFFFFu));
        default: return -1e9;
    }
}
inline double GetNum(const GValue& o, const char* name) { GValue r = Blank(); if (!P_Get(&o, name, &r)) return -1e9; const double d = NumOf(r); P_Rel(&r); return d; }
inline void SetNum(const GValue& o, const char* name, double d) { const GValue v = Num(d); P_Set(&o, name, &v); }
inline void SetBool(const GValue& o, const char* name, bool on) { const GValue v = Bool(on); P_Set(&o, name, &v); }
inline void SetStr(const GValue& o, const char* name, const char* t) { const GValue v = Str(t); P_Set(&o, name, &v); }
inline bool AddTo(const GValue& parent, GValue& child) { return P_Inv(&parent, "addChild", &child, 1, nullptr); }
inline bool NewIn(const GValue& parent, const char* cls, GValue& out) { out = Blank(); return P_New(cls, &out) && AddTo(parent, out); }
inline void Gfx(const GValue& sprite, const char* fn, std::initializer_list<double> nums) {
    GValue g = Blank();
    if (!P_Get(&sprite, "graphics", &g)) return;
    GValue a[8];
    int n = 0;
    for (double d : nums) if (n < 8) a[n++] = Num(d);
    P_Inv(&g, fn, n ? a : nullptr, static_cast<unsigned long long>(n), nullptr);
    P_Rel(&g);
}
inline bool NewText(const GValue& parent, GValue& tf, double x, double y, double w, double h) {
    if (!NewIn(parent, "flash.text.TextField", tf)) return false;
    SetBool(tf, "embedFonts", true);
    SetBool(tf, "selectable", false);
    SetBool(tf, "multiline", true);
    SetBool(tf, "wordWrap", true);
    SetNum(tf, "x", x), SetNum(tf, "y", y), SetNum(tf, "width", w), SetNum(tf, "height", h);
    return true;
}
inline void Html(const GValue& tf, const std::string& html) { SetStr(tf, "htmlText", html.c_str()); }
inline std::string Font(int size, const char* color, const std::string& text, const char* align = nullptr) {
    char b[160];
    std::snprintf(b, sizeof(b), "<font face=\"$font15\" size=\"%d\" color=\"%s\">", size, color);
    std::string r = b;
    for (char ch : text) { if (ch == '<') r += "&lt;"; else if (ch == '>') r += "&gt;"; else if (ch == '&') r += "&amp;"; else r += ch; }
    r += "</font>";
    if (align) r = std::string("<p align=\"") + align + "\">" + r + "</p>";
    return r;
}

struct Box { double x, y, w, h; };
struct Grid { bool ok = false; int count = 0, cols = 4; double x0 = 0, y0 = 0, dx = 0, dy = 0, w = 0, h = 0; };
inline int g_nodes = 0;
inline bool g_dump = false;
inline int g_dumpLines = 0;
inline void Judge(const std::vector<Box>& kids, Grid& best) {
    std::vector<Box> sq;
    for (const Box& k : kids) if (k.w >= 16 && k.h >= 16 && k.w / k.h > 0.75 && k.w / k.h < 1.33) sq.push_back(k);
    if (sq.size() < 6) return;
    std::vector<double> ws;
    for (const Box& k : sq) ws.push_back(k.w);
    std::sort(ws.begin(), ws.end());
    const double med = ws[ws.size() / 2];
    std::vector<Box> ic;
    for (const Box& k : sq) if (std::fabs(k.w - med) < med * 0.25) ic.push_back(k);
    if (static_cast<int>(ic.size()) < 6 || static_cast<int>(ic.size()) <= best.count) return;
    std::vector<double> xs, ys;
    const auto add = [&](std::vector<double>& v, double d) { for (double e : v) if (std::fabs(e - d) < med * 0.4) return; v.push_back(d); };
    for (const Box& k : ic) add(xs, k.x), add(ys, k.y);
    if (xs.size() < 3 || ys.size() < 2) return;
    std::sort(xs.begin(), xs.end()), std::sort(ys.begin(), ys.end());
    best.ok = true, best.count = static_cast<int>(ic.size()), best.cols = static_cast<int>(xs.size());
    best.x0 = xs.front(), best.y0 = ys.front(), best.w = med, best.h = med;
    best.dx = (xs.back() - xs.front()) / (xs.size() - 1), best.dy = (ys.back() - ys.front()) / (ys.size() - 1);
}
inline void TextOf(const GValue& v, char* out, size_t n) {
    out[0] = 0;
    if ((v.type & 0x0F) != 6 || !v.data || n < 2) return;
    unsigned long long p = v.data;
    if (v.type & 0x40) { unsigned long long q = 0; if (!vicat::SnapRead(&q, v.data, 8)) return; p = q; }
    for (size_t i = 0; i + 1 < n; ++i) { char c = 0; if (!vicat::SnapRead(&c, p + i, 1) || !c) { out[i] = 0; return; } out[i] = (c >= 32 && c < 127) ? c : '?'; out[i + 1] = 0; }
}
inline void Walk(const GValue& node, GValue& root, int depth, Grid& best, double ox = 0, double oy = 0, double sx = 1, double sy = 1) {
    (void)root;
    if (g_broken || ++g_nodes > 600) return;
    const double nd = GetNum(node, "numChildren");
    if (nd <= 0 || nd > 400) return;
    const int n = std::min(static_cast<int>(nd), 80);
    std::vector<Box> kids;
    for (int i = 0; i < n && !g_broken; ++i) {
        GValue idx = Num(i), ch = Blank();
        if (!P_Inv(&node, "getChildAt", &idx, 1, &ch) || (ch.type & 0x0F) != 0x0A) { P_Rel(&ch); continue; }
        const double lx = GetNum(ch, "x"), ly = GetNum(ch, "y"), lw = GetNum(ch, "width"), lh = GetNum(ch, "height");
        double lsx = GetNum(ch, "scaleX"), lsy = GetNum(ch, "scaleY");
        if (lsx < -1e8) lsx = 1;
        if (lsy < -1e8) lsy = 1;
        const double gx = ox + (lx > -1e8 ? lx : 0) * sx, gy = oy + (ly > -1e8 ? ly : 0) * sy;
        const Box bx{gx, gy, lw > -1e8 ? lw * sx : -1, lh > -1e8 ? lh * sy : -1};
        GValue vis = Blank();
        const bool visOk = P_Get(&ch, "visible", &vis);
        const bool shown = !visOk || (vis.type & 0x0F) != 2 || (vis.data & 0xFF) != 0;
        P_Rel(&vis);
        if (shown && bx.w > 0) kids.push_back(bx);
        if (g_dump && g_dumpLines < 400) {
            ++g_dumpLines;
            GValue nm = Blank();
            char name[48];
            P_Get(&ch, "name", &nm);
            TextOf(nm, name, sizeof(name));
            P_Rel(&nm);
            char lb[260];
            std::snprintf(lb, sizeof(lb), "phoneapp: tree d%d #%d '%s' kids %.0f at %.1f,%.1f size %.1fx%.1f scale %.3f,%.3f alpha %.2f frame %.0f%s",
                          depth, i, name, GetNum(ch, "numChildren"), bx.x, bx.y, bx.w, bx.h, lsx, lsy, GetNum(ch, "alpha"), GetNum(ch, "currentFrame"), shown ? "" : " HIDDEN");
            Log(lb);
        }
        if (depth < 7) Walk(ch, root, depth + 1, best, gx, gy, sx * lsx, sy * lsy);
        P_Rel(&ch);
    }
    Judge(kids, best);
}

struct Ui {
    unsigned gen = 0;
    bool built = false, failed = false, guessed = false;
    int frames = 0, rescans = 0, postDumps = 0;
    int tries = 0;
    unsigned seen = ~0u;
    Grid grid;
    GValue root, layer, ring, hint, page, bar, title, info, foot;
    GValue tile[2], tileText[2];
    GValue lab[8], val[8];
    double tx[2] = {}, ty[2] = {}, rowY0 = 0, rowH = 0, pw = 0;
    double L = 0, T = 0, SW = 720, SH = 1280;
    GValue canvas, bmd, bmp;
    GValue tf[80];
    std::string tfKey[80];
    int tfN = 0;
    unsigned sceneSeen = ~0u, imgModel = 0;
    bool imgMade = false;
    std::vector<unsigned char> pix;
    int pixAt = -1, pixW = 0, pixH = 0;
};
inline Ui g_ui;

inline bool Build(Ui& u) {
    {
        const unsigned long long bb = reinterpret_cast<unsigned long long>(g_base);
        unsigned long long vt = 0, e46 = 0, e50 = 0;
        if (!vicat::SnapRead(&vt, g_root, 8) || !vicat::SnapRead(&e46, vt + 46 * 8, 8) || !vicat::SnapRead(&e50, vt + 50 * 8, 8) ||
            e46 != bb + 0x14C4C60 || e50 != bb + 0x124A7B0) { g_lastCall = "vtable check (different game build?)"; return false; }
    }
    u.root = Blank();
    if (!P_Root(&u.root)) return false;
    {
        GValue rect = Blank();
        if (!P_New("flash.geom.Rectangle", &rect)) return false;
        P_Rel(&rect);
    }
    g_nodes = 0;
    Grid gd;
    g_dump = true, g_dumpLines = 0;
    Log("phoneapp: --- phone layout at build ---");
    Walk(u.root, u.root, 0, gd);
    g_dump = false;
    if (g_broken) return false;
    char lb[220];
    if (!gd.ok) {
        std::snprintf(lb, sizeof(lb), "phoneapp: no app grid found (%d nodes looked at); using a guess", g_nodes);
        Log(lb);
        u.guessed = true;
        gd.ok = true, gd.count = 10, gd.cols = 4, gd.x0 = 60, gd.y0 = 500, gd.dx = 170, gd.dy = 170, gd.w = 130, gd.h = 130;
    } else {
        std::snprintf(lb, sizeof(lb), "phoneapp: app grid %d icons, %d columns, first %.0f,%.0f, step %.0f,%.0f, icon %.0f (%d nodes)",
                      gd.count, gd.cols, gd.x0, gd.y0, gd.dx, gd.dy, gd.w, g_nodes);
        Log(lb);
    }
    u.grid = gd;
    double w = gd.w; const double r = w * 0.5;
    if (!NewIn(u.root, "flash.display.Sprite", u.layer)) return false;
    static const unsigned kCol[2] = {0x12B886, 0xE8452C};
    static const char* kName[2] = {"RADAR+", "AUTOVY"};
    for (int k = 0; k < 2; ++k) {
        const int slot = gd.count + k, col = slot % gd.cols, row = slot / gd.cols;
        u.tx[k] = gd.x0 + col * gd.dx + r, u.ty[k] = gd.y0 + row * gd.dy + r;
        if (!NewIn(u.layer, "flash.display.Sprite", u.tile[k])) return false;
        Gfx(u.tile[k], "beginFill", {static_cast<double>(kCol[k]), 1.0});
        Gfx(u.tile[k], "drawCircle", {u.tx[k], u.ty[k], r * 0.92});
        Gfx(u.tile[k], "endFill", {});
        Gfx(u.tile[k], "beginFill", {0xFFFFFF, 0.18});
        Gfx(u.tile[k], "drawCircle", {u.tx[k], u.ty[k] - r * 0.25, r * 0.55});
        Gfx(u.tile[k], "endFill", {});
        if (!NewText(u.layer, u.tileText[k], u.tx[k] - r, u.ty[k] - w * 0.13, w, w * 0.4)) return false;
        Html(u.tileText[k], Font(static_cast<int>(w * 0.17), "#FFFFFF", kName[k], "center"));
    }
    if (!NewIn(u.layer, "flash.display.Sprite", u.ring)) return false;
    Gfx(u.ring, "lineStyle", {w * 0.06, 0xFFFFFF, 1.0});
    Gfx(u.ring, "drawCircle", {0, 0, r * 1.05});
    SetBool(u.ring, "visible", false);
    if (!NewText(u.layer, u.hint, u.tx[0] - r, u.ty[0] + r * 1.08, gd.dx * 2.2, w * 0.4)) return false;
    Html(u.hint, Font(static_cast<int>(w * 0.15), "#FFFFFF", "R3: VYNE apps"));
    double L = 0, T = 0, R = 720, B = 1280;
    {
        GValue stage = Blank();
        double sw = -1, sh = -1;
        if (P_Get(&u.root, "stage", &stage) && IsObj(stage)) sw = GetNum(stage, "stageWidth"), sh = GetNum(stage, "stageHeight");
        P_Rel(&stage);
        double rx = GetNum(u.root, "x"), ry = GetNum(u.root, "y");
        if (!(rx > -5000 && rx < 5000)) rx = 0;
        if (!(ry > -5000 && ry < 5000)) ry = 0;
        double rsx = GetNum(u.root, "scaleX"), rsy = GetNum(u.root, "scaleY");
        if (!(rsx > 0.01 && rsx < 100)) rsx = 1;
        if (!(rsy > 0.01 && rsy < 100)) rsy = 1;
        double c[4] = {(0 - rx) / rsx, (0 - ry) / rsy, (sw - rx) / rsx, (sh - ry) / rsy};
        bool ok = sw > 50 && sh > 50 && sw < 10000 && sh < 10000 && c[2] - c[0] > 20 && c[3] - c[1] > 20 && c[2] - c[0] < 20000;
        if (ok && (c[2] - c[0]) * 1.4 > (c[3] - c[1])) {
            const double w = (c[3] - c[1]) / 1.78, mid = (c[0] + c[2]) / 2;
            c[0] = mid - w / 2, c[2] = mid + w / 2;
        }
        if (ok) L = c[0], T = c[1], R = c[2], B = c[3];
        {
            char rb[200];
            std::snprintf(rb, sizeof(rb), "phoneapp: root at %.1f,%.1f scale %.3f,%.3f", rx, ry, rsx, rsy);
            Log(rb);
        }
        if (g_broken) return false;
        char sb[200];
        std::snprintf(sb, sizeof(sb), "phoneapp: screen stage %.0fx%.0f -> page area %.0f,%.0f to %.0f,%.0f%s", sw, sh, L, T, R, B, ok ? "" : " (fallback)");
        Log(sb);
    }
    const double SW = R - L, SH = B - T, S = SW / 720.0;
    u.L = L, u.T = T, u.SW = SW, u.SH = SH;
    phoneapp::aspect = static_cast<float>(SH / SW);
    const double fw = 130.0 * S;
    u.grid.w = fw;
    const double pad = 22.0 * S;
    u.pw = SW - 24.0 * S;
    const double px = L + 12.0 * S, py = T + SH * 0.07, ph = B - py - SH * 0.025;
    if (!NewIn(u.layer, "flash.display.Sprite", u.page)) return false;
    Gfx(u.page, "beginFill", {0x0A0A0D, 0.97});
    Gfx(u.page, "drawRoundRect", {px, py, u.pw, ph, fw * 0.3, fw * 0.3});
    Gfx(u.page, "endFill", {});
    Gfx(u.page, "beginFill", {0x9B4DF0, 1.0});
    Gfx(u.page, "drawRect", {px + pad, py + pad * 0.6 + fw * 0.62, fw * 0.9, fw * 0.05});
    Gfx(u.page, "endFill", {});
    u.rowY0 = py + pad + fw * 1.95;
    u.rowH = std::min(fw * 0.52, (py + ph - fw * 0.6 - u.rowY0) / 8.0);
    w = fw;
    if (!NewIn(u.page, "flash.display.Sprite", u.bar)) return false;
    Gfx(u.bar, "beginFill", {0x7C34DE, 0.9});
    Gfx(u.bar, "drawRoundRect", {px + pad * 0.5, 0, u.pw - pad, u.rowH * 0.92, w * 0.18, w * 0.18});
    Gfx(u.bar, "endFill", {});
    if (!NewText(u.page, u.title, px + pad, py + pad * 0.5, u.pw - 2 * pad, w * 0.75)) return false;
    if (!NewText(u.page, u.info, px + pad, py + pad + w * 0.75, u.pw - 2 * pad, w * 1.15)) return false;
    for (int i = 0; i < 8; ++i) {
        const double y = u.rowY0 + i * u.rowH + u.rowH * 0.14;
        if (!NewText(u.page, u.lab[i], px + pad, y, u.pw * 0.58, u.rowH)) return false;
        if (!NewText(u.page, u.val[i], px + u.pw * 0.45, y, u.pw * 0.55 - pad, u.rowH)) return false;
    }
    if (!NewText(u.page, u.foot, px + pad, py + ph - pad - w * 0.35, u.pw - 2 * pad, w * 0.4)) return false;
    SetBool(u.page, "visible", false);
    if (!NewIn(u.layer, "flash.display.Sprite", u.canvas)) return false;
    SetBool(u.canvas, "visible", false);
    return !g_broken;
}
inline void GCall(const GValue& g, const char* fn, std::initializer_list<double> nums) {
    GValue a[8];
    int n = 0;
    for (double d : nums) if (n < 8) a[n++] = Num(d);
    P_Inv(&g, fn, n ? a : nullptr, static_cast<unsigned long long>(n), nullptr);
}
inline std::string Hex6(unsigned c) { char b[12]; std::snprintf(b, sizeof(b), "#%06X", c & 0xFFFFFFu); return b; }
inline void RenderScene(Ui& u, const phoneapp::Scene& sc) {
    const double k = u.SW / 1000.0;
    const auto X = [&](double x) { return u.L + x * k; };
    const auto Y = [&](double y) { return u.T + y * k; };
    GValue g = Blank();
    if (!P_Get(&u.canvas, "graphics", &g)) return;
    GCall(g, "clear", {});
    for (const phoneapp::Prim& p : sc.p) {
        const double col = static_cast<double>(p.col & 0xFFFFFFu), al = p.alpha;
        switch (p.k) {
            case 0:
                GCall(g, "beginFill", {col, al});
                if (p.e > 0) GCall(g, "drawRoundRect", {X(p.a), Y(p.b), p.c * k, p.d * k, 2 * p.e * k, 2 * p.e * k});
                else GCall(g, "drawRect", {X(p.a), Y(p.b), p.c * k, p.d * k});
                GCall(g, "endFill", {});
                break;
            case 1:
                GCall(g, "beginFill", {col, al}), GCall(g, "drawCircle", {X(p.a), Y(p.b), p.c * k}), GCall(g, "endFill", {});
                break;
            case 2:
                GCall(g, "lineStyle", {std::max(1.0, p.d * k), col, al}), GCall(g, "drawCircle", {X(p.a), Y(p.b), p.c * k}), GCall(g, "lineStyle", {});
                break;
            case 3:
                GCall(g, "lineStyle", {std::max(1.0, p.e * k), col, al}), GCall(g, "moveTo", {X(p.a), Y(p.b)}), GCall(g, "lineTo", {X(p.c), Y(p.d)}), GCall(g, "lineStyle", {});
                break;
            case 4: {
                GCall(g, "lineStyle", {std::max(1.0, p.f * k), col, al});
                const int n = std::max(2, static_cast<int>(std::fabs(p.e - p.d) * 10));
                for (int i = 0; i <= n; ++i) {
                    const double a = p.d + (p.e - p.d) * i / n;
                    const double x = X(p.a + std::sin(a) * p.c), y = Y(p.b - std::cos(a) * p.c);
                    GCall(g, i ? "lineTo" : "moveTo", {x, y});
                }
                GCall(g, "lineStyle", {});
                break;
            }
            case 5:
                GCall(g, "beginFill", {col, al}), GCall(g, "moveTo", {X(p.a), Y(p.b)}), GCall(g, "lineTo", {X(p.c), Y(p.d)}),
                    GCall(g, "lineTo", {X(p.e), Y(p.f)}), GCall(g, "lineTo", {X(p.a), Y(p.b)}), GCall(g, "endFill", {});
                break;
            case 6:
                GCall(g, "lineStyle", {std::max(1.0, p.f * k), col, al});
                GCall(g, "drawRoundRect", {X(p.a), Y(p.b), p.c * k, p.d * k, 2 * p.e * k, 2 * p.e * k});
                GCall(g, "lineStyle", {});
                break;
        }
        if (g_broken) break;
    }
    P_Rel(&g);
    int i = 0;
    for (; i < static_cast<int>(sc.t.size()) && i < 80 && !g_broken; ++i) {
        const phoneapp::Txt& t = sc.t[static_cast<std::size_t>(i)];
        if (i >= u.tfN) {
            if (!NewText(u.canvas, u.tf[i], 0, 0, 10, 10)) return;
            SetBool(u.tf[i], "wordWrap", false);
            u.tfN = i + 1;
        }
        char geo[96];
        std::snprintf(geo, sizeof(geo), "%.1f|%.1f|%.1f|%.1f|", t.x, t.y, t.w, t.size);
        std::string html = Font(static_cast<int>(t.size * k + 0.5), Hex6(t.col).c_str(), t.s, t.align == 1 ? "center" : t.align == 2 ? "right" : nullptr);
        if (t.bold) html = "<b>" + html + "</b>";
        const std::string key = geo + html;
        if (u.tfKey[i] == key) continue;
        const bool wasHidden = u.tfKey[i].empty();
        u.tfKey[i] = key;
        SetNum(u.tf[i], "x", X(t.x)), SetNum(u.tf[i], "y", Y(t.y)), SetNum(u.tf[i], "width", t.w * k), SetNum(u.tf[i], "height", t.size * 1.6 * k);
        Html(u.tf[i], html);
        if (wasHidden) SetBool(u.tf[i], "visible", true);
    }
    for (int j = i; j < u.tfN; ++j)
        if (!u.tfKey[j].empty()) u.tfKey[j].clear(), SetBool(u.tf[j], "visible", false);
    if (sc.img && sc.model) {
        if (sc.model != u.imgModel) {
            u.imgModel = sc.model, u.pixAt = -1, u.pix.clear();
            const phoneapp::CarInfo* ci = phoneapp::Car(sc.model);
            if (ci && ci->len && phoneapp::CarPixels(*ci, u.pix)) {
                u.pixW = ci->w, u.pixH = ci->h, u.pixAt = 0;
                if (!u.imgMade) {
                    GValue a[4] = {Num(ci->w), Num(ci->h), Bool(true), Num(0)};
                    u.bmd = Blank(), u.bmp = Blank();
                    if (P_NewArgs("flash.display.BitmapData", a, 4, &u.bmd) && P_NewArgs("flash.display.Bitmap", &u.bmd, 1, &u.bmp) && AddTo(u.canvas, u.bmp)) {
                        SetBool(u.bmp, "smoothing", true);
                        u.imgMade = true;
                    }
                    Log(u.imgMade ? "phoneapp: car picture ready" : "phoneapp: car picture could not be made");
                } else {
                    GValue rect = Blank();
                    GValue ra[4] = {Num(0), Num(0), Num(ci->w), Num(ci->h)};
                    if (P_NewArgs("flash.geom.Rectangle", ra, 4, &rect)) {
                        GValue fa[2] = {rect, Num(0)};
                        P_Inv(&u.bmd, "fillRect", fa, 2, nullptr);
                    }
                    P_Rel(&rect);
                }
            }
        }
        if (u.imgMade) {
            SetBool(u.bmp, "visible", u.pixAt >= 0);
            SetNum(u.bmp, "x", X(sc.ix)), SetNum(u.bmp, "y", Y(sc.iy)), SetNum(u.bmp, "width", sc.iw * k), SetNum(u.bmp, "height", sc.ih * k);
        }
    } else if (u.imgMade) {
        SetBool(u.bmp, "visible", false);
    }
}
inline void PixPump(Ui& u) {
    if (!u.imgMade || u.pixAt < 0 || u.pix.empty()) return;
    const int total = u.pixW * u.pixH;
    int done = 0;
    while (u.pixAt < total && done < 1200 && !g_broken) {
        const unsigned char* q = &u.pix[static_cast<std::size_t>(u.pixAt) * 4];
        if (q[3] > 8) {
            const double argb = static_cast<double>((static_cast<unsigned>(q[3]) << 24) | (static_cast<unsigned>(q[0]) << 16) | (static_cast<unsigned>(q[1]) << 8) | q[2]);
            GValue a[3] = {Num(u.pixAt % u.pixW), Num(u.pixAt / u.pixW), Num(argb)};
            P_Inv(&u.bmd, "setPixel32", a, 3, nullptr);
            ++done;
        }
        ++u.pixAt;
    }
    if (u.pixAt >= total) u.pixAt = total;
}

inline void Show(Ui& u, const phoneapp::View& v) {
    const double w = u.grid.w;
    SetBool(u.layer, "visible", v.enabled);
    if (!v.enabled) return;
    const bool home = v.screen == 0;
    SetBool(u.ring, "visible", home && v.focus >= 0);
    if (home && v.focus >= 0) SetNum(u.ring, "x", u.tx[v.focus]), SetNum(u.ring, "y", u.ty[v.focus]);
    SetBool(u.hint, "visible", home && v.focus == -1);
    SetBool(u.page, "visible", false);
    SetBool(u.canvas, "visible", !home);
    if (home) return;
    Html(u.title, Font(static_cast<int>(w * 0.5), "#FFFFFF", v.title));
    std::string info;
    size_t a = 0;
    while (a <= v.info.size()) {
        const size_t e = v.info.find('\n', a);
        const std::string line = v.info.substr(a, e == std::string::npos ? std::string::npos : e - a);
        info += Font(static_cast<int>(w * (info.empty() ? 0.26 : 0.19)), info.empty() ? "#FFFFFF" : "#A0A0AA", line) + "<br>";
        if (e == std::string::npos) break;
        a = e + 1;
    }
    Html(u.info, info);
    for (int i = 0; i < 8; ++i) {
        const int k = v.first + i;
        const bool has = k < static_cast<int>(v.rows.size());
        SetBool(u.lab[i], "visible", has), SetBool(u.val[i], "visible", has);
        if (!has) continue;
        const phoneapp::Row& r = v.rows[k];
        Html(u.lab[i], Font(static_cast<int>(w * 0.21), "#FFFFFF", r.label));
        const char* vc = r.value == "ON" ? "#5CE0A0" : r.value == "OFF" ? "#8A8A94" : "#D6C2FF";
        Html(u.val[i], Font(static_cast<int>(w * 0.21), vc, r.value, "right"));
    }
    const int vis = v.sel - v.first;
    SetBool(u.bar, "visible", vis >= 0 && vis < 8 && !v.rows.empty());
    SetNum(u.bar, "y", u.rowY0 + vis * u.rowH);
    Html(u.foot, Font(static_cast<int>(w * 0.17), "#8A8A94", v.foot, "center"));
}

float __fastcall AdvDetour(void* self, float dt, unsigned n, bool cap) {
    const float r = g_advOrig(self, dt, n, cap);
    const unsigned long long me = reinterpret_cast<unsigned long long>(self);
    if (!g_on || me != moviehook::g_phoneImpl.load()) return r;
    phoneapp::lastAdvMs = GetTickCount64();
    Ui& u = g_ui;
    const unsigned gen = moviehook::g_phoneGen.load();
    if (u.gen != gen) { u = Ui{}; u.gen = gen; g_broken = false; }
    if (u.failed) return r;
    unsigned long long root = 0;
    if (!vicat::SnapRead(&root, me + 24, 8) || !vicat::Plausible(root)) return r;
    if (const unsigned long long want = moviehook::g_phoneRoot.load(); want && root != want) return r;
    g_root = root;
    if (!u.built) {
        unsigned long long p16 = 0, p88 = 0;
        if (!vicat::SnapRead(&p16, root + 16, 8) || !vicat::Plausible(p16) || !vicat::SnapRead(&p88, p16 + 88, 8) || !vicat::Plausible(p88)) return r;
        if (++u.tries % 6 != 0) return r;
        if (u.tries < 30) return r;
        u.built = Build(u);
        if (!u.built) {
            u.failed = true;
            char b2[400];
            const unsigned long long lo = reinterpret_cast<unsigned long long>(g_base);
            int k = std::snprintf(b2, sizeof(b2), "phoneapp: build stopped at '%s'%s", g_lastCall, g_broken ? " (fault)" : "");
            if (g_broken) {
                k += std::snprintf(b2 + k, sizeof(b2) - k, " at rva %llX reading %llX; stack:", g_fRip - lo, g_fAddr);
                for (int i = 0; i < g_fN && k > 0 && k < 380; ++i) k += std::snprintf(b2 + k, sizeof(b2) - k, " %llX", g_fStack[i]);
            }
            Log(b2);
            return r;
        }
        Log("phoneapp: RADAR+ and AUTOVY are on the phone");
    }
    if (u.guessed && phoneapp::nativeTiles.load() != 1 && ++u.frames % 45 == 0 && u.rescans < 40) {
        g_dump = u.rescans < 2, g_dumpLines = 0, g_nodes = 0;
        ++u.rescans;
        Grid gd;
        Walk(u.root, u.root, 0, gd);
        g_dump = false;
        char lb[160];
        std::snprintf(lb, sizeof(lb), "phoneapp: look %d: %s (%d nodes)", u.rescans, gd.ok ? "app grid found, moving the apps there" : "no grid yet", g_nodes);
        Log(lb);
        if (gd.ok && !g_broken) {
            SetBool(u.layer, "visible", false);
            const unsigned gen2 = u.gen;
            u = Ui{};
            u.gen = gen2, u.tries = 1000;
            return r;
        }
    }
    if (!u.guessed && ++u.frames % 120 == 0 && u.postDumps < 4) {
        ++u.postDumps;
        char lb[96];
        std::snprintf(lb, sizeof(lb), "phoneapp: --- phone layout %d (move the selection between apps) ---", u.postDumps);
        Log(lb);
        g_dump = true, g_dumpLines = 0, g_nodes = 0;
        Grid gd;
        Walk(u.root, u.root, 0, gd);
        g_dump = false;
    }
    {
        const unsigned sv = phoneapp::sceneVer.load();
        if (sv != u.sceneSeen) {
            phoneapp::Scene sc;
            std::unique_lock<std::mutex> g(phoneapp::m, std::try_to_lock);
            if (g.owns_lock()) {
                sc = phoneapp::scene;
                g.unlock();
                u.sceneSeen = sv;
                RenderScene(u, sc);
            }
        }
        PixPump(u);
    }
    const unsigned ver = phoneapp::ver.load();
    if (ver == u.seen) return r;
    phoneapp::View v;
    {
        std::unique_lock<std::mutex> g(phoneapp::m, std::try_to_lock);
        if (!g.owns_lock()) return r;
        v = phoneapp::view;
    }
    u.seen = ver;
    Show(u, v);
    if (g_broken) {
        u.failed = true;
        char b2[200];
        std::snprintf(b2, sizeof(b2), "phoneapp: drawing stopped at '%s' (fault at rva %llX)", g_lastCall, g_fRip - reinterpret_cast<unsigned long long>(g_base));
        Log(b2);
    }
    return r;
}
inline void Pump(bool on, unsigned char* base, unsigned long long size) {
    g_on = on, g_base = base, g_size = size;
    const unsigned long long t = g_advTarget.load();
    if (!on || !t || g_hooked) return;
    g_hooked = true;
    const bool ok = MH_CreateHook(reinterpret_cast<void*>(t), reinterpret_cast<void*>(&AdvDetour), reinterpret_cast<void**>(&g_advOrig)) == MH_OK &&
                    vyhook::On(reinterpret_cast<void*>(t)) == MH_OK;
    char b[160];
    std::snprintf(b, sizeof(b), "phonetile: movie Advance (rva %llX) hook %s", t - reinterpret_cast<unsigned long long>(base), ok ? "on" : "FAILED");
    Log(b);
}
}
#include "trainer_hudhide.inc"
#include "trainer_phonenative.inc"
#include "trainer_shootany.inc"
#include "trainer_mapfix.inc"
#include "trainer_wardtabs.inc"
#include "trainer_seadepth.inc"
#include "trainer_mechforce.inc"
void PhoneTilePump(trainer::Trainer& t) {
    unsigned long long sz = 0;
    unsigned char* tb = vicat::TitleBase(&sz);
    if (moviehook::g_phoneAdvance.load()) phonetile::g_advTarget = moviehook::g_phoneAdvance.load();
    const trainer::Feature* pt = t.Find("phone.tile");
    (void)pt;
    if (tb) phonetile::Pump(false, tb, sz), hudmovie::Pump(tb, sz);
}
NativeFn g_timerOrig = nullptr;
thread_local bool t_wardBusy = false;
struct WardRef { std::uint32_t offset, pad; std::uint64_t program; };
int WardSeh(unsigned char* base, unsigned long long thr, WardRef* ref, std::uint64_t* a, std::uint64_t* ret) {
    using Fn = std::int64_t (*)(void*, void*, std::uint32_t, const void*, void*, std::uint32_t);
    __try {
        reinterpret_cast<Fn>(base + 0x03DE1F10u)(reinterpret_cast<void*>(thr), ref, 9, a, ret, 1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
thread_local std::int64_t t_vmRc = 0;
int WardSehN(unsigned char* base, unsigned long long thr, WardRef* ref, std::uint32_t argc, std::uint64_t* a, std::uint64_t* ret) {
    using Fn = std::int64_t (*)(void*, void*, std::uint32_t, const void*, void*, std::uint32_t);
    __try {
        volatile unsigned char* state = reinterpret_cast<volatile unsigned char*>(thr + 0x10);
        if (*state == 2) *state = 1;
        if (*state != 1) return 0;
        t_vmRc = reinterpret_cast<Fn>(base + 0x03DE1F10u)(reinterpret_cast<void*>(thr), ref, argc, a, ret, 1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void WardGates(unsigned long long obj, unsigned long long prog) {
    unsigned long long list = 0, inner = 0, items = 0, e[12] = {};
    unsigned masks = 0xFFFFFFFFu, gate = 0xFF;
    if (vicat::SnapRead(&list, obj + 0x10, 8) && vicat::SnapRead(&inner, list + 8, 8) && vicat::SnapRead(&items, inner + 8, 8) &&
        vicat::SnapRead(e, items, sizeof(e)))
        for (unsigned long long p : e) {
            unsigned long long h = 0, g = 0, in = 0;
            if (!vicat::Plausible(p) || !vicat::SnapRead(&h, p, 8)) continue;
            if (h == prog + 0xC44F80) {
                unsigned zero = 0;
                if (vicat::SnapRead(&masks, p + 0x2C, 4) && masks <= 0x3F) vicat::SnapRead(reinterpret_cast<void*>(p + 0x2C), reinterpret_cast<unsigned long long>(&zero), 4);
            }
            if (h == prog + 0xBD0A88 && vicat::SnapRead(&g, p + 0x18, 8) && vicat::Plausible(g) && vicat::SnapRead(&in, g + 0x18, 8)) {
                unsigned char v = 0;
                gate = vicat::Plausible(in) && vicat::SnapRead(&v, in + 0x10, 1) ? v : 0;
            }
        }
    wardhook::askMask.store(masks), wardhook::askGate.store(gate);
}
bool ScriptLook(std::atomic<long long>& next) {
    static const long long step = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart / 2500; }();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    long long n = next.load(std::memory_order_relaxed);
    return q.QuadPart >= n && next.compare_exchange_strong(n, q.QuadPart + step);
}
void ScriptRuns(unsigned long long thr) {
    unsigned char s = 0;
    const unsigned char run = 1;
    if (vicat::SnapRead(&s, thr + 0x10, 1) && s == 2) vicat::SnapWrite(thr + 0x10, &run, 1);
}
void WardAsk(void* ctx) {
    static std::atomic<long long> next{0};
    if (!ScriptLook(next)) return;
    wardhook::askLooks.fetch_add(1);
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    unsigned root = 0;
    if (ts.empty()) return;
    vicat::ThreadCheck(ts[0], &root);
    wardhook::askRoot.store(root);
    if (ts.size() != 1) { wardhook::askMany.fetch_add(1); return; }
    if (root != 0x5B5EEFFEu) return;
    const unsigned long long obj = wardhook::askObj.load();
    unsigned long long head = 0, c[2] = {};
    std::uint64_t save[64] = {};
    if (!vicat::WardIs(obj) || !vicat::SnapRead(&head, obj, 8)) { wardhook::askObj.store(0), wardhook::askDone.store(-2); return; }
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16)) return;
    if (!wardhook::askObj.exchange(0)) return;
    const bool saved = c[1] && vicat::SnapRead(save, c[1], sizeof(save));
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    WardRef ref{0x167C57u, 0, head - 0xAC0648};
    std::uint32_t place[12] = {0, 0, 0, 0, 0, 0xD2u, 0xD058819Fu, 0x8F70060Cu, 0x2E2FE61Du, 0x3FEDD2F2u, 0xBE8624DDu, 0};
    if (const std::uint32_t who = wardhook::askChar.load()) place[6] = who;
    place[0] = place[3] = wardhook::askX.load(), place[1] = wardhook::askY.load(), place[2] = wardhook::askZ.load(), place[4] = wardhook::askH.load();
    std::uint64_t a[9] = {obj, 2}, ret = 0;
    std::memcpy(&a[2], place, sizeof(place));
    WardGates(obj, head - 0xAC0648);
    t_wardBusy = true;
    const int rc = WardSeh(base, ts[0], &ref, a, &ret);
    ScriptRuns(ts[0]);
    t_wardBusy = false;
    if (saved) vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(save), sizeof(save));
    unsigned why = 0, st = 0;
    if (vicat::Plausible(ret)) vicat::SnapRead(&why, ret + 8, 4);
    vicat::SnapRead(&st, obj + 8 + 0x18, 4);
    wardhook::askWhy.store(why), wardhook::askState.store(st), wardhook::askDone.store(rc);
}
bool MechPoke(unsigned long long at, const void* src, size_t n) {
    __try {
        std::memcpy(reinterpret_cast<void*>(at), src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int MechSeh(unsigned char* base, unsigned long long thr, WardRef* ref, std::uint64_t* a, std::uint64_t* ret) {
    using Fn = std::int64_t (*)(void*, void*, std::uint32_t, const void*, void*, std::uint32_t);
    __try {
        reinterpret_cast<Fn>(base + 0x03DE1F10u)(reinterpret_cast<void*>(thr), ref, 14, a, ret, 1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
std::mutex g_mechOwnMu;
std::vector<std::pair<unsigned long long, bool>> g_mechOwn;
std::atomic<unsigned> g_mechOther{0};
bool MechOwns(unsigned long long thr, unsigned long long obj) {
    {
        std::lock_guard<std::mutex> l(g_mechOwnMu);
        for (const auto& p : g_mechOwn) if (p.first == thr) return p.second;
    }
    unsigned long long st = 0, prog = 0;
    unsigned len = 0;
    bool own = false;
    if (vicat::SnapRead(&st, thr + 704, 8) && vicat::SnapRead(&prog, thr + 0x20, 8) && vicat::SnapRead(&len, prog + 280, 4) && vicat::Plausible(st)) {
        len = std::min(len, 0x10000u) & ~7u;
        std::vector<unsigned long long> q(len / 8);
        if (!q.empty() && vicat::SnapRead(q.data(), st, len))
            for (unsigned long long v : q) {
                if (v == obj) { own = true; break; }
                unsigned long long in[24] = {};
                if (vicat::Plausible(v) && (v & 7) == 0 && vicat::SnapRead(in, v, sizeof(in)))
                    for (unsigned long long w : in) if (w == obj) { own = true; break; }
                if (own) break;
            }
    }
    std::lock_guard<std::mutex> l(g_mechOwnMu);
    g_mechOwn.emplace_back(thr, own);
    return own;
}
std::atomic<std::uint32_t> g_mechArmUntil{0};
std::atomic<int> g_mechVehCount{0};
LONG CALLBACK MechVeh(EXCEPTION_POINTERS* ep) {
    const std::uint32_t now = GetTickCount();
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (now > g_mechArmUntil.load() || code == 0x406D1388u || code == DBG_PRINTEXCEPTION_C || code == 0x4001000Au) return EXCEPTION_CONTINUE_SEARCH;
    if (g_mechVehCount.fetch_add(1) >= 8) return EXCEPTION_CONTINUE_SEARCH;
    unsigned long long size = 0;
    const auto base = reinterpret_cast<unsigned long long>(vicat::TitleBase(&size));
    const auto at = reinterpret_cast<unsigned long long>(ep->ExceptionRecord->ExceptionAddress);
    char mod[64] = "?";
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(at), &hm) && hm) {
        char p[MAX_PATH] = {};
        GetModuleFileNameA(hm, p, MAX_PATH);
        const char* n = std::strrchr(p, char(92));
        std::snprintf(mod, sizeof(mod), "%s+%llX", n ? n + 1 : p, at - reinterpret_cast<unsigned long long>(hm));
    } else if (at >= base && at < base + size) {
        std::snprintf(mod, sizeof(mod), "game+%llX", at - base);
    }
    const auto* c = ep->ContextRecord;
    char b[300];
    std::snprintf(b, sizeof(b), "trainer: mechanic crash watch: code %08lX at %s, info %llX %llX, rax %llX rcx %llX rdx %llX r8 %llX",
                  code, mod, ep->ExceptionRecord->NumberParameters > 0 ? static_cast<unsigned long long>(ep->ExceptionRecord->ExceptionInformation[0]) : 0ull,
                  ep->ExceptionRecord->NumberParameters > 1 ? static_cast<unsigned long long>(ep->ExceptionRecord->ExceptionInformation[1]) : 0ull,
                  c->Rax, c->Rcx, c->Rdx, c->R8);
    shvi::api()->log(b);
    unsigned long long st[16] = {};
    if (vicat::SnapRead(st, c->Rsp, sizeof(st))) {
        std::string t = "trainer: mechanic crash watch: stack";
        for (unsigned long long v : st)
            if (v >= base && v < base + size) { std::snprintf(b, sizeof(b), " game+%llX", v - base); t += b; }
        shvi::api()->log(t.c_str());
    }
    {
        unsigned char pc[40] = {};
        unsigned long long sp = 0, vs[16] = {}, fr[16] = {};
        std::string t = "trainer: mechanic crash watch: vm code";
        if (vicat::SnapRead(pc, c->Rsi - 16, sizeof(pc)))
            for (unsigned char x : pc) std::snprintf(b, sizeof(b), " %02X", x), t += b;
        std::snprintf(b, sizeof(b), " (rsi %llX rbp %llX r13 %llX)", c->Rsi, c->Rbp, c->R13);
        t += b;
        shvi::api()->log(t.c_str());
        t = "trainer: mechanic crash watch: vm stack (top last)";
        if (vicat::SnapRead(&sp, c->R13, 8) && vicat::SnapRead(vs, sp - 15 * 8, sizeof(vs)))
            for (unsigned long long v : vs) std::snprintf(b, sizeof(b), " %llX", v), t += b;
        shvi::api()->log(t.c_str());
        t = "trainer: mechanic crash watch: vm frame";
        if (vicat::SnapRead(fr, c->Rbp, sizeof(fr)))
            for (unsigned long long v : fr) std::snprintf(b, sizeof(b), " %llX", v), t += b;
        shvi::api()->log(t.c_str());
    }
    unsigned long long tls = 0, thr = 0;
    tls = __readgsqword(0x58);
    if (vicat::SnapRead(&tls, tls, 8) && vicat::SnapRead(&thr, tls + 0x1478, 8) && thr) {
        unsigned long long fr = 0, fb = 0;
        vicat::SnapRead(&fr, thr + 0x48, 8), vicat::SnapRead(&fb, thr + 0x40, 8);
        for (int k = 0; k < 4 && fr >= fb && fr; ++k, fr -= 56) {
            unsigned long long q[4] = {}, code = 0, ar[8] = {}, lo[24] = {};
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 32)) break;
            vicat::SnapRead(&h, q[1] + 0x10, 4), vicat::SnapRead(&code, q[1] + 0xE8, 8);
            vicat::SnapRead(ar, q[2], sizeof(ar)), vicat::SnapRead(lo, q[3], sizeof(lo));
            std::string t;
            std::snprintf(b, sizeof(b), "trainer: mechanic crash watch: frame %d %08X:%llX args", k, h, q[0] - code);
            t = b;
            for (unsigned long long v : ar) std::snprintf(b, sizeof(b), " %llX", v), t += b;
            t += " locals";
            for (unsigned long long v : lo) std::snprintf(b, sizeof(b), " %llX", v), t += b;
            shvi::api()->log(t.c_str());
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
unsigned long long MechProgram(unsigned hash) {
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    unsigned long long progs[400];
    const unsigned np = base ? vicat::LivePrograms(base, progs, nullptr) : 0;
    for (unsigned i = 0; i < np; ++i)
        if (vicat::ProgramHash(progs[i]) == hash) return progs[i];
    return 0;
}
unsigned long long MechFindEvent(unsigned long long thr, unsigned long long menu, unsigned shopId) {
    const unsigned long long shops = MechProgram(0xE47A9882u);
    if (!shops) return 0;
    const unsigned long long evType = shops + 0xC65C8ull;
    unsigned long long st = 0, prog = 0;
    unsigned len = 0;
    if (!thr || !vicat::SnapRead(&st, thr + 704, 8) || !vicat::SnapRead(&prog, thr + 0x20, 8) || !vicat::SnapRead(&len, prog + 280, 4) || !vicat::Plausible(st)) len = 0;
    len = std::min(len, 0x20000u) & ~7u;
    auto isEvent = [&](unsigned long long o) -> bool {
        unsigned long long h[8] = {};
        if (!vicat::Plausible(o) || (o & 7) || !vicat::QuietRead(h, o, sizeof(h))) return false;
        return h[0] == evType && static_cast<unsigned>(h[1]) == shopId && (h[7] == menu || h[7] == 0);
    };
    std::vector<unsigned long long> lvl(len / 8), next;
    if (lvl.empty() || !vicat::SnapRead(lvl.data(), st, len)) lvl.clear();
    std::unordered_set<unsigned long long> seen;
    for (int depth = 0; depth < 3 && !lvl.empty(); ++depth) {
        next.clear();
        for (unsigned long long v : lvl) {
            if (!vicat::Plausible(v) || (v & 7) || !seen.insert(v).second) continue;
            if (isEvent(v)) return v;
            if (depth < 2 && seen.size() < 60000) {
                unsigned long long in[64] = {};
                if (vicat::QuietRead(in, v, sizeof(in))) next.insert(next.end(), in, in + 64);
            }
        }
        lvl.swap(next);
    }
    std::vector<unsigned long long> chunk(0x10000 / 8);
    unsigned long long exact = 0, sameShop = 0, any = 0;
    int types = 0, readable = 0;
    char note[200] = "";
    static std::atomic<unsigned> misses{0};
    const unsigned long long began = GetTickCount64();
    for (int pass = 0; pass < 2 && !exact; ++pass) {
    if (pass == 1 && misses.fetch_add(1) % 24 != 23) break;
    const unsigned long long reach = pass ? 0x10000000ull : 0x400000ull, from = (menu & ~0xFFFFull) - reach, to = (menu & ~0xFFFFull) + reach;
    sameShop = any = 0, types = readable = 0, note[0] = 0;
    for (unsigned long long at = from; at < to; at += 0x10000) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(at), &mi, sizeof(mi))) break;
        if (mi.State != MEM_COMMIT || (mi.Protect & 0xFF) != PAGE_READWRITE || (mi.Protect & (PAGE_GUARD | PAGE_WRITECOMBINE | PAGE_NOCACHE))) {
            const unsigned long long end = reinterpret_cast<unsigned long long>(mi.BaseAddress) + mi.RegionSize;
            at = std::max(at, (end & ~0xFFFFull) - 0x10000);
            continue;
        }
        if (!vicat::SnapRead(chunk.data(), at, 0x10000)) continue;
        ++readable;
        for (size_t i = 0; i + 0x1B <= chunk.size(); ++i) {
            if (chunk[i] != evType) continue;
            ++types;
            const unsigned long long o = at + i * 8;
            if (types <= 3) {
                const size_t k = std::strlen(note);
                std::snprintf(note + k, sizeof(note) - k, " [%llX id %08X menu %llX list %llX]", o, static_cast<unsigned>(chunk[i + 1]), chunk[i + 7], chunk[i + 0x1A]);
            }
            if (!vicat::Plausible(chunk[i + 0x1A])) continue;
            if (!any) any = o;
            if (static_cast<unsigned>(chunk[i + 1]) != shopId) continue;
            if (chunk[i + 7] == menu && !exact) exact = o;
            if (!sameShop) sameShop = o;
        }
    }
    }
    if (exact) misses.store(0);
    char b[360];
    std::snprintf(b, sizeof(b), "trainer: mechanic search: %d event objects in %d MB read, %llu ms (menu %llX):%s", types, readable / 16, GetTickCount64() - began, menu, note);
    shvi::api()->log(b);
    if (exact) return exact;
    if (sameShop) return sameShop;
    return types == 1 ? any : 0;
}
void MechFastList();
void MechAsk(void* ctx) {
    static std::atomic<long long> next{0};
    static const long long step = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart / 2500; }();
    LARGE_INTEGER qt; QueryPerformanceCounter(&qt);
    long long due = next.load(std::memory_order_relaxed);
    if (qt.QuadPart < due || !next.compare_exchange_strong(due, qt.QuadPart + step)) return;
    static std::atomic<int> said{0};
    if (said.exchange(1) == 0) shvi::api()->log("trainer: mechanic step 1: a hooked native ran, looking at the script threads");
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    {
        static unsigned long long forObj = 0; static ULONGLONG since = 0; static int told = 0;
        if (const unsigned long long o = wardhook::mechObj.load(); o != forObj || GetTickCount64() > since + 60000) forObj = o, since = GetTickCount64(), told = 0;
        for (size_t i = 0; i < ts.size() && told < 3; ++i) {
            unsigned h = 0;
            if (!vicat::ThreadCheck(ts[i], &h) || h != 0x9866AF61u) continue;
            ++told;
            char tb[130]; std::snprintf(tb, sizeof(tb), "trainer: mechanic wait: the shop's script seen %llu ms after the ask (%zu of %zu scripts on the stack)", GetTickCount64() - since, i + 1, ts.size());
            shvi::api()->log(tb);
        }
    }
    if (ts.size() != 1) return;
    unsigned root = 0;
    vicat::ThreadCheck(ts[0], &root);
    wardhook::mechSeen.store(root);
    const bool shop = root == 0x9866AF61u;
    if (!shop) {
        static unsigned long long forObj = 0; static ULONGLONG since = 0, tried = 0;
        const ULONGLONG t = GetTickCount64();
        if (const unsigned long long o = wardhook::mechObj.load(); o != forObj || t > since + 60000) {
            forObj = o, since = t;
            shvi::api()->log("trainer: mechanic wait: also looked for from the other scripts' turns");
        }
        if (t < since + 300 || t < tried + 200) return;
        tried = t;
    }
    const unsigned long long obj = wardhook::mechObj.load();
    if (obj && false && !MechOwns(ts[0], obj)) {
        if (g_mechOther.fetch_add(1) < 40) {
            char b[96];
            std::snprintf(b, sizeof(b), "trainer: mechanic: shop script copy %llX is another shop's, skipped", ts[0]);
            shvi::api()->log(b);
        }
        return;
    }
    unsigned long long head = 0, c[2] = {};
    std::uint64_t save[64] = {}, a[14], ret = 0;
    if (!obj || !vicat::MechIs(obj) || !vicat::SnapRead(&head, obj, 8)) { wardhook::mechObj.store(0), wardhook::mechDone.store(-2); return; }
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16)) return;
    if (!wardhook::mechObj.exchange(0)) return;
    const bool saved = c[1] && vicat::SnapRead(save, c[1], sizeof(save));
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    WardRef ref{0x943085u, 0, head - 0xC46B20};
    std::memcpy(a, wardhook::mechArgs, sizeof(a));
    {
        const unsigned shopId = static_cast<unsigned>(a[5]);
        const unsigned long long ev = MechFindEvent(shop ? ts[0] : 0, obj, shopId);
        unsigned long long d = 0;
        if (ev) vicat::SnapRead(&d, ev + 0x158, 8);
        char b[200];
        std::snprintf(b, sizeof(b), "trainer: mechanic step 1b: shop %08X event %llX, open value %llX, shops code %llX", shopId, ev, d, MechProgram(0xE47A9882u));
        shvi::api()->log(b);
        if (!ev) {
            shvi::api()->log("trainer: mechanic: the shop's world event is not ready, nothing called (safe)");
            wardhook::mechObj.store(0), wardhook::mechDone.store(-3);
            return;
        }
        a[13] = d;
        unsigned long long m = 0;
        unsigned char cur = 0xFF, pend = 0xFF, veh0[16] = {};
        vicat::SnapRead(&m, ev + 0xD0, 8);
        unsigned long long mt = 0;
        if (!vicat::Plausible(m) || !vicat::SnapRead(&mt, m, 8) || mt != MechProgram(0xE435BF6Cu) + 0x157F68ull || !vicat::SnapRead(&cur, m + 0x28, 1) ||
            !vicat::SnapRead(&pend, m + 0x21, 1)) {
            std::snprintf(b, sizeof(b), "trainer: mechanic: shop step list not found (%llX type %llX), nothing done (safe)", m, mt);
            shvi::api()->log(b);
            wardhook::mechObj.store(0), wardhook::mechDone.store(-3);
            return;
        }
        vicat::SnapRead(veh0, ev + 0x170, 16);
        unsigned char veh[16] = {};
        std::memcpy(veh, reinterpret_cast<const unsigned char*>(&a[1]) + 0xC, 16);
        std::snprintf(b, sizeof(b), "trainer: mechanic step 1c: shop step %d (request %d), event vehicle %llX %llX -> %llX %llX", cur == 0xFF ? -1 : cur,
                      pend == 0xFF ? -1 : pend, *reinterpret_cast<unsigned long long*>(veh0), *reinterpret_cast<unsigned long long*>(veh0 + 8),
                      *reinterpret_cast<unsigned long long*>(veh), *reinterpret_cast<unsigned long long*>(veh + 8));
        shvi::api()->log(b);
        const unsigned char two = 2, three = 3;
        MechFastList();
        bool ok = MechPoke(ev + 0x170, veh, 16);
        ok = ok && MechPoke(m + 0x28, &two, 1) && MechPoke(m + 0x21, &three, 1);
        wardhook::mechEv.store(ev), wardhook::mechHoldSince.store(GetTickCount64()), wardhook::mechBlockPlace.store(1);
        wardhook::mechList.store(m), wardhook::mechStuckAt.store(GetTickCount64() + 8000);
        wardhook::mechCamUntil.store(GetTickCount64() + 120000), wardhook::mechMenu.store(obj);
        wardhook::mechWatchUntil.store(GetTickCount64() + 40000);
        {
            unsigned long long code = 0;
            const unsigned long long prog = head - 0xC46B20ull;
            unsigned char was[4] = {}, ret1[4] = {};
            if (vicat::SnapRead(&code, prog + 232, 8) && vicat::Plausible(code) && vicat::SnapRead(was, code + 0x3BB80Full, 4) &&
                vicat::SnapRead(ret1, code + 0x3BB822ull, 4) && !wardhook::readyAt.load() && false) {
                std::memcpy(wardhook::readyWas, was, 4);
                if (MechPoke(code + 0x3BB80Full, ret1, 4)) {
                    wardhook::readyAt.store(code + 0x3BB80Full);
                    std::snprintf(b, sizeof(b), "trainer: mechanic: player-ready check answers yes (was %02X %02X %02X %02X)", was[0], was[1], was[2], was[3]);
                    shvi::api()->log(b);
                }
            }
        }
        shvi::api()->log(ok ? "trainer: mechanic step 2: shop asked for step 3, car held still (test)" : "trainer: mechanic step 2: write failed");
        wardhook::mechObj.store(0), wardhook::mechDone.store(ok ? 1 : -2);
        return;
    }
    {
        char b[160];
        std::snprintf(b, sizeof(b), "trainer: mechanic step 2: in the shop script, calling the open with car %llX %llX at program %llX",
                      static_cast<unsigned long long>(a[2]), static_cast<unsigned long long>(a[3]), head - 0xC46B20);
        shvi::api()->log(b);
    }
    said.store(0);
    {
        static std::atomic<int> veh{0};
        if (!veh.exchange(1)) AddVectoredExceptionHandler(1, MechVeh);
        g_mechVehCount.store(0), g_mechArmUntil.store(GetTickCount() + 30000);
    }
    t_wardBusy = true;
    const int rc = MechSeh(base, ts[0], &ref, a, &ret);
    shvi::api()->log(rc == 1 ? "trainer: mechanic step 3: the open call returned" : "trainer: mechanic step 3: the open call faulted");
    t_wardBusy = false;
    if (saved) vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(save), sizeof(save));
    wardhook::mechDone.store(rc);
}
struct MechHook { std::uint32_t rva; unsigned char bytes[9]; };
constexpr MechHook kMechHooks[] = {
    {0x04504480u, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x30, 0x83, 0x79}},
    {0x03C07510u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10}},
    {0x03E85810u, {0x56, 0x48, 0x83, 0xec, 0x20, 0x83, 0x79, 0x10, 0x00}},
    {0x04BF5050u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10}},
    {0x04A8A360u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10}},
};
NativeFn g_mechOrig[5] = {};
void MechRecord() {
    static const bool on = [] { char v[8] = {}; return GetEnvironmentVariableA("SHVI_MECH_RECORD", v, sizeof(v)) && v[0] == '1'; }();
    if (!on) return;
    static std::atomic<std::uint32_t> last{0};
    static std::atomic<int> done{0};
    const unsigned long long stuck = wardhook::mechStuckAt.load();
    const bool snap = stuck && GetTickCount64() >= stuck;
    if (t_wardBusy || (done.load() >= 3 && !snap)) return;
    const std::uint32_t now = GetTickCount();
    if (!snap && now - last.load() < 4000) return;
    for (unsigned long long thr : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, thr + 0x48, 8) || !vicat::SnapRead(&fb, thr + 0x40, 8)) continue;
        bool hit = false;
        for (unsigned long long p = fr; p >= fb && !hit; p -= 56) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, p, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            hit = h == 0x08D17348u && q[0] - code >= 0x943085ull && q[0] - code < 0x943160ull;
            if (hit) {
                unsigned long long frame[3] = {}, menu = 0;
                if (vicat::SnapRead(frame, p, 24) && vicat::SnapRead(&menu, frame[2], 8) && vicat::Plausible(menu))
                    wardhook::mechMenu.store(menu), wardhook::mechWatchUntil.store(GetTickCount64() + 40000);
            }
        }
        unsigned rootHash = 0;
        if (!hit && snap && vicat::ThreadCheck(thr, &rootHash) && rootHash == 0x9866AF61u) hit = true;
        if (!hit) continue;
        if (snap) wardhook::mechStuckAt.store(0);
        else wardhook::mechStuckAt.store(GetTickCount64() + 6000);
        last.store(now);
        char path[MAX_PATH] = {};
        GetModuleFileNameA(GetModuleHandleW(L"shvi_core.dll"), path, MAX_PATH - 20);
        char* slash = std::strrchr(path, char(92));
        if (!slash) return;
        std::strcpy(slash + 1, "mechcapture.txt");
        FILE* f = std::fopen(path, done.fetch_add(1) ? "a" : "w");
        if (!f) return;
        unsigned root = 0;
        vicat::ThreadCheck(thr, &root);
        std::fprintf(f, "%s tick %u thread %llX root %08X\n", snap ? "SHOP THREAD SNAPSHOT (8 s after the button, or 6 s after a real open)" : "REAL MECHANIC OPEN", now, thr, root);
        if (snap) {
            if (wardhook::mechList.load()) WardHex(f, "step list", wardhook::mechList.load() - 0x20, 0x80);
            const unsigned long long menu = wardhook::mechMenu.load();
            unsigned long long top[48] = {};
            if (menu && vicat::SnapRead(top, menu, sizeof(top))) {
                WardHex(f, "menu", menu, sizeof(top));
                for (int i = 0; i < 48; ++i) {
                    if (!vicat::Plausible(top[i]) || top[i] < 0x100000000ull) continue;
                    char what[32];
                    std::snprintf(what, sizeof(what), "menu+%X ->", i * 8);
                    WardHex(f, what, top[i], 0x100);
                    unsigned long long in[32] = {};
                    if (!vicat::SnapRead(in, top[i], sizeof(in))) continue;
                    for (int k = 0; k < 32; ++k) {
                        if (!vicat::Plausible(in[k]) || in[k] < 0x100000000ull || in[k] == menu) continue;
                        std::snprintf(what, sizeof(what), "  menu+%X+%X ->", i * 8, k * 8);
                        WardHex(f, what, in[k], 0x80);
                    }
                }
            }
        }
        int frames = 0;
        for (unsigned long long p = fr; p >= fb; p -= 56) {
            unsigned long long q[7] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, p, 56)) break;
            vicat::SnapRead(&h, q[1] + 0x10, 4), vicat::SnapRead(&code, q[1] + 0xE8, 8);
            std::fprintf(f, " frame %08X:%llX args %llX locals %llX delegate %llX\n", h, q[0] - code, q[2], q[3], q[6]);
            WardHex(f, "args", q[2], 48 * 8);
            WardHex(f, "locals", q[3], 32 * 8);
            unsigned long long a[3] = {};
            if (vicat::SnapRead(a, q[2], sizeof(a)))
                for (int k = 0; k < 3; ++k)
                    if (a[k] > 0x10000 && a[k] < 0x7FFFFFFFFFFFull) WardHex(f, k == 0 ? "arg0->" : k == 1 ? "arg1->" : "arg2->", a[k] - 0x20, 0x200);
            ++frames;
        }
        std::fclose(f);
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: mechanic recorder: real open seen, %d frames written to mechcapture.txt", frames);
        shvi::api()->log(b);
        return;
    }
}
void ShopAsk(void* ctx);
void GsAsk(void* ctx);
template <int I>
void MechDetour(void* ctx) {
    if (wardhook::mechStuckAt.load(std::memory_order_relaxed) && !t_wardBusy) MechRecord();
    if (I >= 4) {
        if (!t_wardBusy) MechRecord();
    } else {
        if (wardhook::mechObj.load(std::memory_order_relaxed) && !t_wardBusy) MechAsk(ctx);
        if (wardhook::shopFn.load(std::memory_order_relaxed) && !t_wardBusy) ShopAsk(ctx);
        if (wardhook::gsAsk.load(std::memory_order_relaxed) && !t_wardBusy) GsAsk(ctx);
    }
    g_mechOrig[I](ctx);
}
NativeFn g_camOrig = nullptr;
NativeFn g_drawGuidOrig = nullptr, g_drawHashOrig = nullptr;
bool DrawMine(const std::uint64_t* a) { return a && !wardhook::drawOurs && a[0] && a[0] == wardhook::drawPedLo.load() && a[1] == wardhook::drawPedHi.load(); }
void DrawGuidDetour(void* ctx) {
    std::uint64_t* a = nullptr; unsigned long long g[2] = {};
    if (vicat::SnapRead(&a, reinterpret_cast<unsigned long long>(ctx), 8) && DrawMine(a) && vicat::SnapRead(g, a[2], 16) && (g[0] || g[1]))
        wardhook::drawLo.store(g[0]), wardhook::drawHi.store(g[1]), wardhook::drawAt.store(GetTickCount64());
    g_drawGuidOrig(ctx);
}
void DrawHashDetour(void* ctx) {
    std::uint64_t* a = nullptr;
    if (vicat::SnapRead(&a, reinterpret_cast<unsigned long long>(ctx), 8) && DrawMine(a) && static_cast<std::uint32_t>(a[2]) == 0x5595784Fu)
        wardhook::drawLo.store(0), wardhook::drawHi.store(0), wardhook::drawAt.store(GetTickCount64());
    g_drawHashOrig(ctx);
}
struct ReadyNat { std::uint32_t rva; const char* name; };
constexpr ReadyNat kReady[] = {
    {0x04469400u, "anim dict"}, {0x04BD14F0u, "ped ready to render"}, {0x03E89020u, "outfit request"}, {0x03CD4F50u, "data file"}, {0x044CB350u, "text block"},
    {0x044CB3B0u, "text streamed"}, {0x04BF1EC0u, "sound bank"}, {0x04BF1360u, "audio asset"}, {0x03CD3C60u, "camera data"}, {0x044BFB00u, "textures"},
    {0x044695E0u, "model"}, {0x044694C0u, "clip set"}, {0x03C0CE60u, "collision"}, {0x03E8BDF0u, "interior"}, {0x0445FA60u, "load scene"}, {0x044CC4B0u, "ui location"}};
constexpr int kReadyN = static_cast<int>(sizeof(kReady) / sizeof(kReady[0]));
NativeFn g_readyOrig[kReadyN] = {};
struct ReadyCount { std::atomic<unsigned> no{0}, yes{0}; std::atomic<unsigned long long> lastNo{0}, arg{0}; };
ReadyCount g_ready[kReadyN];
template <int I>
void ReadyDetour(void* ctx) {
    if (!wardhook::readyRec.load(std::memory_order_relaxed)) { g_readyOrig[I](ctx); return; }
    unsigned long long c[2] = {}, a = 0;
    const bool ok = vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && c[1];
    if (ok && c[0]) vicat::SnapRead(&a, c[0], 8);
    g_readyOrig[I](ctx);
    unsigned v = 0;
    if (!ok || !vicat::SnapRead(&v, c[1], 4)) return;
    if (v & 0xFF) g_ready[I].yes.fetch_add(1);
    else g_ready[I].no.fetch_add(1), g_ready[I].lastNo.store(GetTickCount64()), g_ready[I].arg.store(a);
}
template <int... I>
int ReadyHookAll(unsigned char* base, std::integer_sequence<int, I...>) {
    static const unsigned char kHead[] = {0x56, 0x57, 0x48, 0x83, 0xEC};
    int n = 0;
    ((n += !std::memcmp(base + kReady[I].rva, kHead, sizeof(kHead)) &&
               MH_CreateHook(base + kReady[I].rva, reinterpret_cast<void*>(&ReadyDetour<I>), reinterpret_cast<void**>(&g_readyOrig[I])) == MH_OK &&
               vyhook::On(base + kReady[I].rva) == MH_OK ? 1 : 0), ...);
    return n;
}
void ReadySay() {
    const unsigned long long since = wardhook::readyRec.exchange(0), now = GetTickCount64();
    if (!since) return;
    if (now - since < 60000) {
        std::string s = "trainer: screen wait: opened " + std::to_string(now - since) + " ms after the ask; answered no:";
        for (int i = 0; i < kReadyN; ++i)
            if (g_ready[i].no.load()) {
                char b[120]; std::snprintf(b, sizeof(b), " [%s %u no / %u yes, last no %llu ms before, %llX]", kReady[i].name, g_ready[i].no.load(), g_ready[i].yes.load(), now - g_ready[i].lastNo.load(), g_ready[i].arg.load());
                s += b;
            }
        for (std::size_t i = 0; i < s.size(); i += 480) shvi::api()->log(s.substr(i, 480).c_str());
    }
    for (auto& r : g_ready) r.no.store(0), r.yes.store(0), r.lastNo.store(0);
}
using KeyFn = SHORT(WINAPI*)(int);
KeyFn g_keyOrig = nullptr;
unsigned long long g_ownLo = 0, g_ownHi = 0;
__declspec(noinline) SHORT WINAPI KeyDetour(int vk) {
    if (vk == VK_LBUTTON && wardhook::fireUp.load(std::memory_order_relaxed) > GetTickCount64()) {
        const unsigned long long from = reinterpret_cast<unsigned long long>(_ReturnAddress());
        if (from < g_ownLo || from >= g_ownHi) return 0;
    }
    return g_keyOrig(vk);
}
void KeyHook() {
    HMODULE own = nullptr;
    void* fn = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState"));
    if (fn && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&KeyHook), &own) && own) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(own);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const unsigned char*>(own) + dos->e_lfanew);
        g_ownLo = reinterpret_cast<unsigned long long>(own), g_ownHi = g_ownLo + nt->OptionalHeader.SizeOfImage;
        if (MH_CreateHook(fn, reinterpret_cast<void*>(&KeyDetour), reinterpret_cast<void**>(&g_keyOrig)) == MH_OK && vyhook::On(fn) == MH_OK) wardhook::fireHook.store(true);
    }
    shvi::api()->log(wardhook::fireHook.load() ? "trainer: full auto: mouse button hook on" : "trainer: full auto: mouse button hook OFF");
}
void DrawHooks(unsigned char* base) {
    KeyHook();
    {
        char b[90]; std::snprintf(b, sizeof(b), "trainer: screen wait: listening to %d of %d loading answers", ReadyHookAll(base, std::make_integer_sequence<int, kReadyN>{}), kReadyN);
        shvi::api()->log(b);
    }
    static const unsigned char kHead[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x83, 0x79, 0x10, 0x00};
    int n = 0;
    if (!std::memcmp(base + 0x4A8EBE0, kHead, sizeof(kHead)) && MH_CreateHook(base + 0x4A8EBE0, reinterpret_cast<void*>(&DrawGuidDetour), reinterpret_cast<void**>(&g_drawGuidOrig)) == MH_OK &&
        vyhook::On(base + 0x4A8EBE0) == MH_OK) ++n;
    if (!std::memcmp(base + 0x4A8ECA0, kHead, sizeof(kHead)) && MH_CreateHook(base + 0x4A8ECA0, reinterpret_cast<void*>(&DrawHashDetour), reinterpret_cast<void**>(&g_drawHashOrig)) == MH_OK &&
        vyhook::On(base + 0x4A8ECA0) == MH_OK) ++n;
    shvi::api()->log(n == 2 ? "trainer: gun screen: listening to what the wheel puts in the hand" : "trainer: gun screen: could not listen to the wheel's draw");
}
bool MechFromShop() {
    unsigned long long t = __readgsqword(0x58), c = 0, thr = 0;
    unsigned root = 0;
    return vicat::SnapRead(&t, t, 8) && vicat::SnapRead(&c, t + 0x1478, 8) && c && vicat::SnapRead(&thr, c + 8, 8) && vicat::ThreadCheck(thr, &root) &&
           root == 0x9866AF61u;
}
void GunHoldCall(unsigned long long fn, unsigned key) {
    __try { reinterpret_cast<void(*)(int, std::uint32_t, int)>(fn)(0, key, 0); } __except (1) { wardhook::gunHoldFn.store(0); }
}
inline void GunHold() {
    const unsigned long long until = wardhook::gunHoldUntil.load(std::memory_order_relaxed);
    if (!until || GetTickCount64() >= until) return;
    static std::atomic<long long> next{0};
    static const long long step = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart / 1000; }();
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    long long n = next.load(std::memory_order_relaxed);
    if (t.QuadPart < n || !next.compare_exchange_strong(n, t.QuadPart + step)) return;
    const unsigned long long fn = wardhook::gunHoldFn.load();
    if (!fn) return;
    wardhook::gunHolds.fetch_add(1, std::memory_order_relaxed);
    GunHoldCall(fn, wardhook::gunHoldKey.load());
}
void CamDetour(void* ctx) {
    GunHold();
    if (GetTickCount64() < wardhook::mechCamUntil.load(std::memory_order_relaxed) && MechFromShop()) {
        static std::atomic<int> said{0};
        if (!said.exchange(1)) shvi::api()->log("trainer: mechanic: told the shop the gameplay camera is off");
        auto* c = static_cast<std::uint64_t**>(ctx);
        if (c[1]) *reinterpret_cast<int*>(c[1]) = 0;
        return;
    }
    g_camOrig(ctx);
}
NativeFn g_placeOrig[8] = {};
std::atomic<int> g_placeCount{0};
template <int I>
void PlaceDetour(void* ctx) {
    const auto* c = *static_cast<const std::uint64_t* const*>(ctx);
    const bool mine = wardhook::mechHoldSince.load(std::memory_order_relaxed) && c && c[0] == wardhook::carLo.load() && c[1] == wardhook::carHi.load();
    if (mine) {
        g_placeCount.fetch_add(1);
        if ((I == 0 || I == 3 || I == 7) && !wardhook::bayGot.load()) {
            const auto* c = *static_cast<const std::uint64_t* const*>(ctx);
            float v[4] = {};
            std::memcpy(&v[0], &c[2], 8), std::memcpy(&v[2], &c[3], 4), std::memcpy(&v[3], &c[4], 4);
            wardhook::bayX.store(v[0]), wardhook::bayY.store(v[1]), wardhook::bayZ.store(v[2]), wardhook::bayH.store(v[3]), wardhook::bayGot.store(1);
            char b[128];
            std::snprintf(b, sizeof(b), "trainer: mechanic camera: bay at %.1f %.1f %.1f heading %.1f", v[0], v[1], v[2], v[3]);
            shvi::api()->log(b);
        }
        return;
    }
    g_placeOrig[I](ctx);
}
bool XfOn() { return wardhook::bayGot.load(std::memory_order_relaxed) && wardhook::carGot.load(std::memory_order_relaxed); }
void XfPos(std::uint64_t* c, bool back) {
    float p[3];
    std::memcpy(p, c, 8), std::memcpy(&p[2], c + 1, 4);
    const float d = (wardhook::carH.load() - wardhook::bayH.load()) * 0.0174532925f * (back ? -1.0f : 1.0f);
    const float fx = back ? wardhook::carX.load() : wardhook::bayX.load(), fy = back ? wardhook::carY.load() : wardhook::bayY.load();
    const float fz = back ? wardhook::carZ.load() : wardhook::bayZ.load();
    const float tx = back ? wardhook::bayX.load() : wardhook::carX.load(), ty = back ? wardhook::bayY.load() : wardhook::carY.load();
    const float tz = back ? wardhook::bayZ.load() : wardhook::carZ.load();
    const float dx = p[0] - fx, dy = p[1] - fy;
    p[0] = tx + dx * std::cos(d) - dy * std::sin(d), p[1] = ty + dx * std::sin(d) + dy * std::cos(d), p[2] = tz + (p[2] - fz);
    std::memcpy(c, p, 8), std::memcpy(c + 1, &p[2], 4);
}
void XfYaw(std::uint64_t* c, bool back) {
    float z;
    std::memcpy(&z, c, 4);
    z += (wardhook::carH.load() - wardhook::bayH.load()) * (back ? -1.0f : 1.0f);
    std::memcpy(c, &z, 4);
}
std::mutex g_anchorMu;
std::vector<std::pair<unsigned long long, std::uint64_t>> g_anchorUndo;
void MechUndoAnchors() {
    std::lock_guard<std::mutex> l(g_anchorMu);
    for (const auto& u : g_anchorUndo) vicat::SnapWrite(u.first, &u.second, 8);
    if (!g_anchorUndo.empty()) {
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: mechanic camera: put %zu bay spots back", g_anchorUndo.size());
        shvi::api()->log(b);
    }
    g_anchorUndo.clear();
}
int MechMoveAnchors(unsigned long long menu, unsigned long long ev) {
    if (!XfOn()) return 0;
    std::lock_guard<std::mutex> l(g_anchorMu);
    const float bx = wardhook::bayX.load(), by = wardhook::bayY.load(), bz = wardhook::bayZ.load();
    std::vector<unsigned long long> todo{menu}, seen;
    if (ev) todo.push_back(ev);
    int moved = 0;
    for (size_t at = 0, depthEnd = 1, depth = 0; at < todo.size() && todo.size() < 3000; ++at) {
        if (at >= depthEnd) ++depth, depthEnd = todo.size();
        const unsigned long long o = todo[at];
        if (std::find(seen.begin(), seen.end(), o) != seen.end()) continue;
        seen.push_back(o);
        std::uint64_t q[256] = {};
        if (!vicat::SnapRead(q, o, sizeof(q)) && !vicat::SnapRead(q, o, 1024)) continue;
        const auto* f = reinterpret_cast<const float*>(q);
        for (int i = 0; i + 2 < 512; ++i) {
            bool done = false;
            for (const auto& u : g_anchorUndo) done = done || u.first == o + i * 4ull;
            if (!done && std::fabs(f[i] - bx) < 14.0f && std::fabs(f[i + 1] - by) < 14.0f && std::fabs(f[i + 2] - bz) < 10.0f &&
                (std::fabs(f[i] - bx) > 0.01f || std::fabs(f[i + 1] - by) > 0.01f || true)) {
                std::uint64_t old = 0;
                std::memcpy(&old, &f[i], 8);
                g_anchorUndo.push_back({o + i * 4ull, old});
                std::uint64_t cell[2] = {};
                std::memcpy(cell, &f[i], 8), std::memcpy(&cell[1], &f[i + 2], 4);
                XfPos(cell, false);
                if (vicat::SnapWrite(o + i * 4ull, cell, 8)) {
                    ++moved;
                    char b[128];
                    std::snprintf(b, sizeof(b), "trainer: mechanic camera: bay spot in %llX +%X (depth %zu)", o, i * 4, depth);
                    shvi::api()->log(b);
                }
            }
        }
        if (depth < 4)
            for (int k = 0; k < 256; ++k)
                if (vicat::Plausible(q[k]) && q[k] >= 0x100000000ull && q[k] < 0x7FF000000000ull) todo.push_back(q[k]);
    }
    return moved;
}
std::unordered_map<unsigned long long, std::uint64_t> g_camSnap[4];
std::unordered_map<unsigned long long, unsigned long long> g_camSnapObj;
std::unordered_map<unsigned long long, int> g_camSnapDepth;
std::unordered_map<unsigned long long, std::pair<unsigned long long, unsigned>> g_camParent;
unsigned long long g_camRoot[2] = {};
std::string CamShviPath(const char* name) {
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return {};
    std::string dir = path;
    return dir.substr(0, dir.find_last_of('\\') + 1) + name;
}
std::string CamPathOf(unsigned long long obj, unsigned long long word) {
    std::vector<unsigned> offs;
    unsigned long long o = obj;
    for (int guard = 0; guard < 8; ++guard) {
        if (o == g_camRoot[0] || o == g_camRoot[1]) {
            std::string r = o == g_camRoot[0] ? "0" : "1";
            for (auto it = offs.rbegin(); it != offs.rend(); ++it) { char t[16]; std::snprintf(t, sizeof(t), " %X", *it); r += t; }
            char t[16];
            std::snprintf(t, sizeof(t), " / %llX", word - obj);
            return r + t;
        }
        auto p = g_camParent.find(o);
        if (p == g_camParent.end()) return {};
        offs.push_back(p->second.second), o = p->second.first;
    }
    return {};
}
void CamSnapTake(int slot, unsigned long long menu, unsigned long long ev) {
    if (slot < 0 || slot > 3 || !menu) return;
    auto& m = g_camSnap[slot];
    m.clear();
    if (slot == 0) g_camSnapObj.clear(), g_camSnapDepth.clear(), g_camParent.clear(), g_camRoot[0] = menu, g_camRoot[1] = ev;
    std::vector<unsigned long long> todo{menu}, seen;
    if (ev) todo.push_back(ev);
    for (size_t at = 0, depthEnd = todo.size(), depth = 0; at < todo.size() && seen.size() < 2500; ++at) {
        if (at >= depthEnd) ++depth, depthEnd = todo.size();
        const unsigned long long o = todo[at];
        if (std::find(seen.begin(), seen.end(), o) != seen.end()) continue;
        seen.push_back(o);
        std::uint64_t q[64] = {};
        if (!vicat::SnapRead(q, o, sizeof(q))) continue;
        for (int k = 0; k < 64; ++k) {
            const unsigned long long a = o + k * 8ull;
            m[a] = q[k];
            if (slot == 0 && !g_camSnapObj.count(a)) g_camSnapObj[a] = o, g_camSnapDepth[a] = static_cast<int>(depth);
            if (depth < 4 && vicat::Plausible(q[k]) && q[k] >= 0x100000000ull && q[k] < 0x7FF000000000ull) {
                todo.push_back(q[k]);
                if (slot == 0 && !g_camParent.count(q[k]) && q[k] != menu && q[k] != ev) g_camParent[q[k]] = {o, static_cast<unsigned>(k * 8)};
            }
        }
    }
    char b[96];
    std::snprintf(b, sizeof(b), "trainer: mechanic camera snapshot %d: %zu objects", slot, seen.size());
    shvi::api()->log(b);
    if (slot != 3) return;
    std::string out, paths;
    int n = 0, noisy = 0, kept = 0;
    for (const auto& [a, garage] : g_camSnap[0]) {
        auto c = m.find(a);
        if (c == m.end() || c->second == garage) continue;
        auto g2 = g_camSnap[1].find(a);
        if (g2 != g_camSnap[1].end() && g2->second != garage) { ++noisy; continue; }
        auto e = g_camSnap[2].find(a);
        char line[200];
        std::snprintf(line, sizeof(line), "%llX obj %llX +%llX depth %d: garage %016llX engine %016llX orbit %016llX\n", a, g_camSnapObj[a], a - g_camSnapObj[a],
                      g_camSnapDepth[a], static_cast<unsigned long long>(garage), e == g_camSnap[2].end() ? 0ull : static_cast<unsigned long long>(e->second),
                      static_cast<unsigned long long>(c->second));
        if (n < 3000) out += line;
        ++n;
        const std::uint64_t ov = c->second;
        if (garage < 64 && ov < 64 && e != g_camSnap[2].end() && e->second == ov && g_camSnapDepth[a] <= 3) {
            const std::string pth = CamPathOf(g_camSnapObj[a], a);
            if (!pth.empty() && kept < 24) {
                char t[64];
                std::snprintf(t, sizeof(t), " = %llX -> %llX\n", static_cast<unsigned long long>(garage), static_cast<unsigned long long>(ov));
                paths += pth + t, ++kept;
            }
        }
    }
    if (FILE* f = std::fopen(CamShviPath("mechcamdiff.txt").c_str(), "w")) std::fputs(out.c_str(), f), std::fclose(f);
    if (kept)
        if (FILE* f = std::fopen(CamShviPath("mechcampath.txt").c_str(), "w")) std::fputs(paths.c_str(), f), std::fclose(f);
    std::snprintf(b, sizeof(b), "trainer: mechanic camera diff: %d words differ (garage shot vs orbit), %d changed by themselves, %d mode values saved", n, noisy, kept);
    shvi::api()->log(b);
}
int CamFixApply(unsigned long long menu, unsigned long long ev) {
    FILE* f = std::fopen(CamShviPath("mechcampath.txt").c_str(), "r");
    if (!f) return 0;
    int wrote = 0, seen = 0;
    std::string said;
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
        ++seen;
        std::vector<unsigned long long> nums;
        unsigned long long word = 0, from = 0, to = 0;
        const char* slash = std::strchr(line, '/');
        const char* eq = std::strchr(line, '=');
        const char* arrow = std::strstr(line, "->");
        if (!slash || !eq || !arrow) continue;
        for (const char* q = line; q < slash;) {
            char* end = nullptr;
            const unsigned long long v = std::strtoull(q, &end, 16);
            if (end == q) { ++q; continue; }
            nums.push_back(v), q = end;
        }
        word = std::strtoull(slash + 1, nullptr, 16), from = std::strtoull(eq + 1, nullptr, 16), to = std::strtoull(arrow + 2, nullptr, 16);
        if (nums.empty()) continue;
        unsigned long long o = nums[0] == 0 ? menu : ev;
        bool ok = o != 0;
        for (size_t i = 1; ok && i < nums.size(); ++i) {
            unsigned long long nx = 0;
            ok = vicat::SnapRead(&nx, o + nums[i], 8) && vicat::Plausible(nx) && nx >= 0x100000000ull;
            o = nx;
        }
        std::uint64_t cur = 0;
        if (!ok || !vicat::SnapRead(&cur, o + word, 8)) { said += " miss"; continue; }
        if (cur != from) { char t[40]; std::snprintf(t, sizeof(t), " is%llX", static_cast<unsigned long long>(cur)); said += t; continue; }
        if (vicat::SnapWrite(o + word, &to, 8)) { ++wrote; char t[40]; std::snprintf(t, sizeof(t), " %llX>%llX", static_cast<unsigned long long>(from), static_cast<unsigned long long>(to)); said += t; }
    }
    std::fclose(f);
    char b[400];
    std::snprintf(b, sizeof(b), "trainer: mechanic camera fix: %d of %d saved mode values set:%s", wrote, seen, said.substr(0, 300).c_str());
    shvi::api()->log(b);
    return wrote;
}
void TraceLog(const char* name, const std::uint64_t* a, int n, long long ret);
NativeFn g_cjpOrig = nullptr, g_cjrOrig = nullptr;
NativeFn g_crStartOrig = nullptr, g_crUpdateOrig = nullptr;
constexpr size_t kCrLen = 168;
std::mutex g_crMu;
unsigned char g_crLast[kCrLen] = {};
bool g_crHaveLast = false;
unsigned char g_crGarage[kCrLen] = {}, g_crOrbit[kCrLen] = {};
bool g_crHaveSaved = false, g_crLoaded = false;
std::uint64_t g_crCar[2] = {};
unsigned g_crLogged = 0;
void CrLoad() {
    if (g_crLoaded) return;
    g_crLoaded = true;
    if (FILE* f = std::fopen(CamShviPath("mechcamreq.bin").c_str(), "rb")) {
        g_crHaveSaved = std::fread(g_crGarage, 1, kCrLen, f) == kCrLen && std::fread(g_crOrbit, 1, kCrLen, f) == kCrLen && std::fread(g_crCar, 8, 2, f) == 2;
        std::fclose(f);
    }
}
void CrHex(std::string& o, const unsigned char* p) {
    char t[4];
    for (size_t i = 0; i < kCrLen; ++i) std::snprintf(t, sizeof(t), "%02X", p[i]), o += t, o += (i % 8 == 7 ? " " : "");
}
bool MechRearTab(std::string& why);
struct WheelShot { bool on = false, rear = false; std::uint64_t key = 0; float off[2][3] = {}, at[3] = {}, last[3] = {}; unsigned long long since = 0; int said = 0; alignas(16) unsigned char set[kCrLen] = {}; };
WheelShot g_wheelShot;
void WheelNow(bool rear, float* p) {
    for (int i = 0; i < 3; ++i) p[i] = rear ? wardhook::wheelNowR[i].load() : wardhook::wheelNowF[i].load();
}
void WheelFollow(unsigned long long now) {
    alignas(16) static unsigned char set[kCrLen + 8];
    alignas(16) static std::uint64_t self[4], key[2];
    float p[3], moved = 0.0f;
    {
        std::lock_guard<std::mutex> lk(g_crMu);
        WheelShot& w = g_wheelShot;
        if (!w.on || !g_crUpdateOrig || !w.key) return;
        WheelNow(w.rear, p);
        float step = 0.0f;
        for (int i = 0; i < 3; ++i) step += std::fabs(p[i] - w.last[i]), moved += (p[i] - w.at[i]) * (p[i] - w.at[i]), w.last[i] = p[i];
        if (step > 0.002f) w.since = now;
        if (moved < 0.000225f || moved > 9.0f || now - w.since < 120) return;
        for (int i = 0; i < 3; ++i) w.at[i] = p[i];
        for (int c = 0; c < 2; ++c) {
            float a[3];
            for (int i = 0; i < 3; ++i) a[i] = p[i] + w.off[c][i];
            std::memcpy(w.set + 16 * c, a, 12);
        }
        std::memcpy(set, w.set, kCrLen);
        self[0] = self[1] = self[3] = 0, self[2] = w.key, key[0] = w.key, key[1] = 0;
        if (w.said++ < 12) {
            char b[120];
            std::snprintf(b, sizeof(b), "trainer: mechanic wheel camera: %s wheel moved %.1f cm, camera goes with it", w.rear ? "rear" : "front", std::sqrt(moved) * 100.0f);
            shvi::api()->log(b);
        }
    }
    std::uint64_t* args[3] = {self, key, reinterpret_cast<std::uint64_t*>(set)};
    void* ctx[4] = {args, nullptr, nullptr, nullptr};
    g_crUpdateOrig(ctx);
}
void PlateShot(unsigned char* buf) {
    static float seen[3] = {};
    static unsigned long long seenVisit = 0;
    float w[29];
    std::memcpy(w, buf, sizeof(w));
    const unsigned long long hold = wardhook::mechHoldSince.load(), visit = hold ? hold : wardhook::mechOwn.load();
    const float cx = wardhook::carX.load(), cy = wardhook::carY.load(), fx = -std::sin(w[16]), fy = std::cos(w[16]);
    const bool plain = std::isfinite(w[16]) && std::fabs(w[16]) <= 7.0f && w[18] > 0.3f && w[18] < 12.0f;
    if (!plain) return;
    const float along = (w[0] - cx) * fx + (w[1] - cy) * fy;
    if (std::fabs(w[15] - w[16]) < 0.01f && std::fabs(w[18] - 2.0f) < 0.01f && std::fabs(w[11] - 1.0472f) < 0.01f && along < -0.5f) {
        seen[0] = w[0] - cx, seen[1] = w[1] - cy, seen[2] = w[2], seenVisit = visit;
        return;
    }
    const float turned = std::fabs(std::remainder(w[15] - w[16], 6.2831853f));
    const bool front = turned > 3.0f && std::fabs(w[18] - 3.0f) < 0.05f && std::fabs(w[11] - 0.2618f) < 0.01f;
    const unsigned long long t = GetTickCount64();
    if (t - wardhook::plateLookAt.load() > 250 && !(front && t - wardhook::plateListAt.load() < 600)) return;
    float back = wardhook::carBack.load();
    if (back <= 0.0f && wardhook::wheelsGot.load()) back = 0.9f - ((wardhook::wheelR[0].load() - cx) * fx + (wardhook::wheelR[1].load() - cy) * fy);
    const bool own = visit && seenVisit == visit;
    if (!own && !(back > 0.5f && back < 15.0f)) return;
    w[0] = own ? cx + seen[0] : cx - fx * back, w[1] = own ? cy + seen[1] : cy - fy * back, w[2] = own ? seen[2] : w[2] + 0.05f;
    std::memcpy(w + 4, w, 12);
    w[10] = -1.0471976f, w[11] = 1.0471976f, w[12] = -0.3490659f, w[13] = 0.0872665f, w[14] = -0.1783540f, w[15] = w[16];
    w[18] = w[23] = w[24] = 2.0f, w[26] = 41.5f;
    std::memcpy(buf, w, sizeof(w));
    char l[120];
    std::snprintf(l, sizeof(l), "trainer: mechanic plate camera: rear plate, %s, %.2f m behind the middle", own ? "the game's own place" : "from the car's size", own ? std::sqrt(seen[0] * seen[0] + seen[1] * seen[1]) : back);
    shvi::api()->log(l);
}
struct PlateLast { bool on = false; std::uint64_t key = 0; unsigned long long at = 0; alignas(16) unsigned char set[kCrLen] = {}; };
PlateLast g_plateLast;
void PlateFollow(unsigned long long now) {
    alignas(16) static unsigned char set[kCrLen + 8];
    alignas(16) static std::uint64_t self[4], key[2];
    {
        std::lock_guard<std::mutex> lk(g_crMu);
        PlateLast& p = g_plateLast;
        if (!p.on || !p.key || !g_crUpdateOrig || now - p.at < 300 || now - wardhook::plateLookAt.load() > 200) return;
        p.on = false;
        std::memcpy(set, p.set, kCrLen);
        PlateShot(set);
        if (std::memcmp(set, p.set, kCrLen) == 0) return;
        self[0] = self[1] = self[3] = 0, self[2] = p.key, key[0] = p.key, key[1] = 0;
    }
    shvi::api()->log("trainer: mechanic plate camera: the shot that was up is turned to the back");
    std::uint64_t* args[3] = {self, key, reinterpret_cast<std::uint64_t*>(set)};
    void* ctx[4] = {args, nullptr, nullptr, nullptr};
    g_crUpdateOrig(ctx);
}
void CrCall(NativeFn orig, void* ctx, const char* name) {
    auto** args = *static_cast<std::uint64_t***>(ctx);
    unsigned char now[kCrLen];
    std::uint64_t* setPtr = nullptr;
    const bool ok = args && args[2] && vicat::SnapRead(now, reinterpret_cast<unsigned long long>(args[2]), kCrLen);
    static unsigned char swapBuf[kCrLen];
    bool swapped = false;
    if (ok) { std::lock_guard<std::mutex> lk(g_crMu); g_wheelShot.on = false, g_plateLast.on = false; }
    if (ok) {
        std::lock_guard<std::mutex> lk(g_crMu);
        CrLoad();
        std::memcpy(g_crLast, now, kCrLen), g_crHaveLast = true;
        float f[4];
        std::memcpy(f, now, 16);
        unsigned w12 = 0;
        std::memcpy(&w12, now + 12, 4);
        if (wardhook::carGot.load() && w12 == 0 && wardhook::mechHoldSince.load()) {
            const float ex = f[0] - wardhook::carX.load(), ey = f[1] - wardhook::carY.load();
            static unsigned long long visit = 0;
            const unsigned long long hold = wardhook::mechHoldSince.load();
            const bool first = visit != hold, none = !wardhook::bayGot.load();
            const float away = ex * ex + ey * ey;
            if ((f[0] != 0.0f || f[1] != 0.0f) && (away > 3600.0f || (away > 36.0f && (first || none)))) {
                const float bdx = f[0] - wardhook::bayX.load(), bdy = f[1] - wardhook::bayY.load();
                visit = hold;
                if (first || none || bdx * bdx + bdy * bdy >= 900.0f) {
                    if (first) { char l[150]; std::snprintf(l, sizeof(l), "trainer: mechanic camera: bay from the first aim %.1f %.1f %.1f (%.1f m from the one before)", f[0], f[1], f[2], none ? 0.0f : std::sqrt(bdx * bdx + bdy * bdy)); shvi::api()->log(l); }
                    wardhook::bayX.store(f[0]), wardhook::bayY.store(f[1]), wardhook::bayZ.store(f[2] - 0.7f), wardhook::bayGot.store(1);
                }
            }
        }
        if (wardhook::bayGot.load() && wardhook::carGot.load() && (w12 == 0 || wardhook::mechOwn.load())) {
            const float bx = wardhook::bayX.load(), by = wardhook::bayY.load(), bz = wardhook::bayZ.load();
            const float cx = wardhook::carX.load(), cy = wardhook::carY.load(), cz = wardhook::carZ.load();
            const float dx = f[0] - bx, dy = f[1] - by;
            if (dx * dx + dy * dy < 900.0f && std::fabs(f[2] - bz) < 12.0f && (wardhook::mechOwn.load() || (cx - bx) * (cx - bx) + (cy - by) * (cy - by) > 0.25f)) {
                std::memcpy(swapBuf, now, kCrLen);
                const float tdx = cx - bx, tdy = cy - by, tdz = cz - bz;
                const unsigned carWord = 0xFF32FFA0u;
                for (int c = 0; c < 2; ++c) {
                    float p[3];
                    std::memcpy(p, now + 16 * c, 12);
                    unsigned wc = 0;
                    std::memcpy(&wc, now + 16 * c + 12, 4);
                    if (wc == 0 && (p[0] != 0.0f || p[1] != 0.0f)) {
                        p[0] += tdx, p[1] += tdy, p[2] += tdz;
                        if (wardhook::mechOwn.load() && p[2] > cz + 0.45f) {
                            if (c == 0) { char l[120]; std::snprintf(l, sizeof(l), "trainer: mechanic camera: the first shot lowered by %.2f m", p[2] - cz - 0.05f); shvi::api()->log(l); }
                            p[2] = cz + 0.05f;
                        }
                        std::memcpy(swapBuf + 16 * c, p, 12);
                        std::memcpy(swapBuf + 16 * c + 12, &carWord, 4);
                    }
                }
                PlateShot(swapBuf);
                g_plateLast.key = 0, g_plateLast.at = GetTickCount64();
                vicat::SnapRead(&g_plateLast.key, reinterpret_cast<unsigned long long>(args[1]), 8);
                std::memcpy(g_plateLast.set, swapBuf, kCrLen), g_plateLast.on = true;
                if (wardhook::wheelsGot.load()) {
                    float p[3];
                    std::memcpy(p, swapBuf, 12);
                    const float wx = p[0] - wardhook::wheelF[0].load(), wy = p[1] - wardhook::wheelF[1].load();
                    std::string why;
                    const bool wheel = wx * wx + wy * wy < 0.5f, rear = wheel && MechRearTab(why);
                    if (rear) for (int c = 0; c < 2; ++c) {
                        std::memcpy(p, swapBuf + 16 * c, 12);
                        for (int i = 0; i < 3; ++i) p[i] += wardhook::wheelR[i].load() - wardhook::wheelF[i].load();
                        std::memcpy(swapBuf + 16 * c, p, 12);
                    }
                    if (wheel) {
                        WheelShot& w = g_wheelShot;
                        w.rear = rear, w.said = 0, w.since = GetTickCount64();
                        w.key = 0;
                        vicat::SnapRead(&w.key, reinterpret_cast<unsigned long long>(args[1]), 8);
                        WheelNow(rear, w.at);
                        std::memcpy(p, swapBuf, 12);
                        const float high = wardhook::wheelRad.load(), low = p[2] - (rear ? wardhook::wheelR[2].load() : wardhook::wheelF[2].load());
                        const bool big = high > 0.55f || std::fabs(low) > 0.6f;
                        for (int c = 0; c < 2; ++c) {
                            float q[3];
                            std::memcpy(q, swapBuf + 16 * c, 12);
                            for (int i = 0; i < 3; ++i) {
                                w.off[c][i] = q[i] - (rear ? wardhook::wheelR[i].load() : wardhook::wheelF[i].load());
                                if (i == 2 && big) w.off[c][i] = 0.0f;
                                w.last[i] = w.at[i], q[i] = w.at[i] + w.off[c][i];
                            }
                            std::memcpy(swapBuf + 16 * c, q, 12);
                        }
                        if (big) {
                            const float times = std::clamp(high > 0.0f ? high / 0.38f : 2.2f, 1.0f, 3.2f);
                            float was = 0.0f;
                            for (const int at : {72, 92, 96}) {
                                float d = 0.0f;
                                std::memcpy(&d, swapBuf + at, 4);
                                if (!(d > 0.3f && d < 8.0f)) continue;
                                was = d, d *= times;
                                std::memcpy(swapBuf + at, &d, 4);
                            }
                            static std::atomic<int> told{0};
                            if (told.fetch_add(1) < 20) {
                                char l[170];
                                std::snprintf(l, sizeof(l), "trainer: mechanic wheel camera: big wheel (%.2f m), the shot was %.2f m off its middle: on the middle now, %.1f m away instead of %.1f", high, low, was * times, was);
                                shvi::api()->log(l);
                            }
                        }
                        std::memcpy(w.set, swapBuf, kCrLen);
                        w.on = true;
                    }
                    static std::atomic<int> said{0};
                    if (said.fetch_add(1) < 80) {
                        char rb[200];
                        std::snprintf(rb, sizeof(rb), "trainer: mechanic rear camera: %s, %.2f m from the front wheel, asked:%s", rear ? "REAR wheel" : wheel ? "front wheel" : "not a wheel shot", std::sqrt(wx * wx + wy * wy), why.c_str());
                        shvi::api()->log(rb);
                    }
                }
                setPtr = args[2], args[2] = reinterpret_cast<std::uint64_t*>(swapBuf), swapped = true;
                wardhook::camSwapped.fetch_add(1);
            }
        }
        if ((wardhook::bayGot.load() || wardhook::mechHoldSince.load()) && g_crLogged < 60) {
            ++g_crLogged;
            char why[240];
            std::snprintf(why, sizeof(why), " [car %d bay %d w12 %X aim %.1f %.1f %.1f bay %.1f %.1f %.1f car %.1f %.1f]", wardhook::carGot.load(), wardhook::bayGot.load(), w12,
                          f[0], f[1], f[2], wardhook::bayX.load(), wardhook::bayY.load(), wardhook::bayZ.load(), wardhook::carX.load(), wardhook::carY.load());
            std::string l = std::string("trainer: mechanic camera request ") + name + (swapped ? " (SWAPPED to your car)" : "") + why + ": ";
            CrHex(l, now);
            shvi::api()->log(l.c_str());
        }
    }
    orig(ctx);
    if (swapped) args[2] = setPtr;
}
void CrStartDetour(void* ctx) { CrCall(g_crStartOrig, ctx, "start"); }
using BrainCheckFn = unsigned char(__fastcall*)(void*, void*, void*, unsigned long long);
static BrainCheckFn g_brainOrig[3] = {};
template <int K>
static unsigned char __fastcall BrainCheckDetour(void* e, void* a, void* b, unsigned long long c) {
    const unsigned want = wardhook::brainForce.load(std::memory_order_relaxed);
    if (want && e && *reinterpret_cast<const unsigned*>(static_cast<const unsigned char*>(e) + 0x1C) == want) {
        wardhook::brainYes.fetch_add(1, std::memory_order_relaxed);
        return 1;
    }
    return g_brainOrig[K](e, a, b, c);
}
struct ScriptStartReq { unsigned kind; unsigned pad; unsigned long long stack; unsigned long long* args; unsigned long long argc; };
using ScriptStartFn = unsigned(__fastcall*)(unsigned, ScriptStartReq*);
static ScriptStartFn g_ssOrig = nullptr;
static std::atomic<int> g_ssLogged{0};
static std::mutex g_ssMu;
static bool g_ssHave = false, g_ssLoaded = false;
static unsigned g_ssKind = 0, g_ssBy = 0;
static unsigned long long g_ssStack = 0, g_ssArgc = 0, g_ssArgs[16] = {};
static unsigned SsCallerHash() {
    __try {
        auto** tls = *reinterpret_cast<unsigned char***>(reinterpret_cast<unsigned char*>(NtCurrentTeb()) + 0x58);
        unsigned char* blk = tls ? tls[0] : nullptr;
        unsigned char* ctx = blk ? *reinterpret_cast<unsigned char**>(blk + 0x1478) : nullptr;
        unsigned char* thr = reinterpret_cast<unsigned long long>(ctx) > 0x10000 ? *reinterpret_cast<unsigned char**>(ctx + 8) : nullptr;
        return reinterpret_cast<unsigned long long>(thr) > 0x10000 ? *reinterpret_cast<unsigned*>(thr + 0x2B8) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static bool SsCopyArgs(const ScriptStartReq* r, unsigned long long* out, unsigned long long n) {
    __try {
        for (unsigned long long i = 0; i < n; ++i) out[i] = r->args[i];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void SsSave() {
    if (FILE* f = std::fopen(CamShviPath("trainer_shopstart2.txt").c_str(), "w")) {
        std::fprintf(f, "%u %llu %llu %X", g_ssKind, g_ssStack, g_ssArgc, g_ssBy);
        for (unsigned long long i = 0; i < g_ssArgc; ++i) std::fprintf(f, " %llX", g_ssArgs[i]);
        std::fprintf(f, "\n");
        std::fclose(f);
    }
}
static void SsLoad() {
    if (g_ssLoaded) return;
    g_ssLoaded = true;
    if (FILE* f = std::fopen(CamShviPath("trainer_shopstart2.txt").c_str(), "r")) {
        if (std::fscanf(f, "%u %llu %llu %X", &g_ssKind, &g_ssStack, &g_ssArgc, &g_ssBy) == 4 && g_ssArgc <= 16) {
            g_ssHave = true;
            for (unsigned long long i = 0; i < g_ssArgc; ++i)
                if (std::fscanf(f, " %llX", &g_ssArgs[i]) != 1) g_ssHave = false;
        }
        std::fclose(f);
    }
}
unsigned SafeCurTid();
static unsigned __fastcall ScriptStartDetour(unsigned hash, ScriptStartReq* r) {
    unsigned long long a[16] = {};
    const unsigned long long n = r ? (r->argc > 16 ? 16 : r->argc) : 0;
    const bool argsOk = r && r->args && n ? SsCopyArgs(r, a, n) : true;
    const unsigned tid = g_ssOrig(hash, r);
    if (tid && hash && (hash == wardhook::encScript.load() || hash == wardhook::encScript2.load())) wardhook::encStartedAt.store(GetTickCount64()), wardhook::encStarts.fetch_add(1);
    const unsigned by = SsCallerHash();
    if (hash == 0x9866AF61u && tid) wardhook::shopStartedAt.store(GetTickCount64());
    if (hash == 0x9866AF61u && tid) wardhook::worldshopsTid.store(tid);
    if (hash == 0x9866AF61u && r && argsOk) {
        std::lock_guard<std::mutex> lk(g_ssMu);
        SsLoad();
        g_ssKind = r->kind, g_ssStack = r->stack, g_ssArgc = n, g_ssBy = by;
        std::memcpy(g_ssArgs, a, sizeof(a));
        g_ssHave = true;
        SsSave();
    }
    if (hash == 0x9866AF61u || hash == 0xE47A9882u) {
        static std::atomic<int> said{0};
        if (said.fetch_add(1) < 6) {
            void* fr[24] = {};
            const USHORT got = RtlCaptureStackBackTrace(0, 24, fr, nullptr);
            char hb[96];
            std::snprintf(hb, sizeof(hb), "trainer: script %08X started (kind %u, entry %llX, %llu args, thread %u) from:", hash, r ? r->kind : 0u,
                          r ? static_cast<unsigned long long>(r->stack) : 0ull, r ? static_cast<unsigned long long>(r->argc) : 0ull, SafeCurTid());
            std::string m = hb;
            unsigned long long tsz = 0; const unsigned long long b0 = reinterpret_cast<unsigned long long>(vicat::TitleBase(&tsz));
            for (USHORT i = 0; i < got; ++i) {
                const unsigned long long v = reinterpret_cast<unsigned long long>(fr[i]);
                char h[32];
                if (b0 && v >= b0 && v < b0 + 0x0C000000ull) std::snprintf(h, sizeof(h), " rva%llX", v - b0);
                else std::snprintf(h, sizeof(h), " .");
                m += h;
            }
            shvi::api()->log(m.c_str());
        }
    }
    if (hash == 0x9866AF61u && n >= 1 && a[0] > 0x10000ull) {
        wardhook::shopArg.store(a[0]);
        if (wardhook::dumpShopArg) wardhook::dumpShopArg("at start");
    }
    if (hash == 0x9866AF61u || (r && !r->stack && !r->kind) || g_ssLogged.fetch_add(1) < 60) {
        char b[400];
        int k = std::snprintf(b, sizeof(b), "trainer: script start %08X by %08X kind %u stack %llX args %llu -> thread %u:", hash, by,
                              r ? r->kind : 0u, r ? r->stack : 0ull, n, tid);
        for (unsigned long long i = 0; i < n && k > 0 && k < 360; ++i) k += std::snprintf(b + k, sizeof(b) - k, " %llX", a[i]);
        shvi::api()->log(b);
    }
    return tid;
}
static unsigned char* g_ssBase = nullptr;
static void DumpShopArg(const char* when) {
    const unsigned long long p = wardhook::shopArg.load();
    unsigned long long q[40] = {};
    if (!p || !vicat::SnapRead(q, p, sizeof(q))) { shvi::api()->log("trainer: shop arg: not readable"); return; }
    std::string s = std::string("trainer: shop arg ") + when + ":";
    char b[48];
    std::snprintf(b, sizeof(b), " @%llX", p), s += b;
    for (int i = 0; i < 40; ++i) {
        const unsigned long long v = q[i];
        if (g_ssBase && v >= reinterpret_cast<unsigned long long>(g_ssBase) && v < reinterpret_cast<unsigned long long>(g_ssBase) + 0x0C000000ull)
            std::snprintf(b, sizeof(b), " +%X=rva%llX", i * 8, v - reinterpret_cast<unsigned long long>(g_ssBase));
        else std::snprintf(b, sizeof(b), " +%X=%llX", i * 8, v);
        s += b;
    }
    float f[8];
    std::memcpy(f, q, sizeof(f));
    for (std::size_t i = 0; i < s.size(); i += 480) shvi::api()->log(s.substr(i, 480).c_str());
}
static volatile long g_shopLoadHandle = 0;
static int ShopScriptRequest(char* said, unsigned n, unsigned hash = 0x9866AF61u, volatile long* handle = &g_shopLoadHandle) {
    unsigned char* b = g_ssBase;
    if (!b) { std::snprintf(said, n, "no game base"); return 0; }
    static constexpr unsigned char kIdx[7] = {0x41, 0x81, 0xe0, 0xff, 0xff, 0x3f, 0x00};
    static constexpr unsigned char kReq[10] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x30};
    if (std::memcmp(b + 0x04D9EDB0u, kIdx, 7) != 0 || std::memcmp(b + 0x04FEFC40u, kReq, 10) != 0) { std::snprintf(said, n, "script loader bytes differ (game build?)"); return 0; }
    __try {
        const unsigned cnt = *reinterpret_cast<unsigned*>(b + 0x09DD7C60u);
        auto* buckets = *reinterpret_cast<unsigned**>(b + 0x09DD7C58u);
        auto* ents = *reinterpret_cast<unsigned char**>(b + 0x09DD7C48u);
        if (!cnt || !buckets || !ents) { std::snprintf(said, n, "script table empty"); return 0; }
        unsigned i = buckets[hash % cnt], slot = 0x3FFFFF;
        for (int guard = 0; i != 0xFFFFFFFFu && guard < 100000; ++guard) {
            const unsigned* e = reinterpret_cast<const unsigned*>(ents + 12ull * i);
            if (e[0] == hash) { if (e[1] != 0xFFFFFFFFu) slot = e[1] & 0x3FFFFF; break; }
            i = e[2];
        }
        if (slot == 0x3FFFFF) { std::snprintf(said, n, "script %08X isn't in the game's script list", hash); return 0; }
        const unsigned v = slot | ((*reinterpret_cast<unsigned*>(b + 0x09DD7BD4u) & 0x3F) << 22);
        unsigned idx = 0;
        using IdxFn = unsigned long long(__fastcall*)(int, unsigned*, int);
        reinterpret_cast<IdxFn>(b + 0x04D9EDB0u)(*reinterpret_cast<int*>(b + 0x09DD7BD0u), &idx, static_cast<int>(v));
        using ReqFn = char(__fastcall*)(volatile long*, int, int);
        reinterpret_cast<ReqFn>(b + 0x04FEFC40u)(handle, static_cast<int>(idx), 40);
        std::snprintf(said, n, "asked the game to load script %08X (slot %X, index %X)", hash, slot, idx);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { std::snprintf(said, n, "script load request crashed (caught)"); return 0; }
}
static volatile long g_keepHeld[2] = {};
static std::atomic<bool> g_everKept{false};
static int ShopKeep(int slot, unsigned hash, char* said, unsigned n) {
    if (slot < 0 || slot > 1) return 0;
    g_everKept.store(true);
    return ShopScriptRequest(said, n, hash, &g_keepHeld[slot]);
}
static int ShopDrop() {
    unsigned char* b = g_ssBase;
    static constexpr unsigned char kReq[10] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x30};
    if (!b || std::memcmp(b + 0x04FEFC40u, kReq, 10) != 0) return 0;
    int n = 0;
    for (volatile long* h : {&g_keepHeld[0], &g_keepHeld[1], &g_shopLoadHandle}) {
        if (!(*h & 0x10000000)) continue;
        __try { reinterpret_cast<char(__fastcall*)(volatile long*, int, int)>(b + 0x04FEFC40u)(h, -1, 40), ++n; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return n;
}
static unsigned ScriptFile(unsigned hash) {
    unsigned char* b = g_ssBase;
    __try {
        const unsigned cnt = *reinterpret_cast<unsigned*>(b + 0x09DD7C60u);
        auto* buckets = *reinterpret_cast<unsigned**>(b + 0x09DD7C58u);
        auto* ents = *reinterpret_cast<unsigned char**>(b + 0x09DD7C48u);
        if (!cnt || !buckets || !ents) return 0;
        unsigned i = buckets[hash % cnt];
        for (int guard = 0; i != 0xFFFFFFFFu && guard < 100000; ++guard) {
            const unsigned* e = reinterpret_cast<const unsigned*>(ents + 12ull * i);
            if (e[0] == hash) {
                if ((e[1] & 0x3FFFFF) == 0x3FFFFF) return 0;
                unsigned idx = 0;
                reinterpret_cast<unsigned long long(__fastcall*)(int, unsigned*, int)>(b + 0x04D9EDB0u)(
                    *reinterpret_cast<int*>(b + 0x09DD7BD0u), &idx, static_cast<int>((e[1] & 0x3FFFFF) | ((*reinterpret_cast<unsigned*>(b + 0x09DD7BD4u) & 0x3F) << 22)));
                return idx;
            }
            i = e[2];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
static void (*g_packsOutOrig)(void*, unsigned) = nullptr;
static int PacksOutFiles(unsigned* stuck) {
    static constexpr unsigned kAll[11] = {0x9866AF61u, 0xE47A9882u, 0x5B5EEFFEu, 0x0E8E47D1u, 0x17CA1D94u, 0xC3607FD5u, 0x08D17348u, 0xE435BF6Cu, 0xB407AF85u, 0xB6CB0CEBu, 0x48391B87u};
    int out = 0;
    *stuck = 0;
    for (int i = 0; i < 2; ++i) {
        const unsigned f = ScriptFile(kAll[i]);
        if (!f) continue;
        bool gone = false;
        __try { gone = (reinterpret_cast<unsigned long long(__fastcall*)(unsigned)>(g_ssBase + 0x04F665E0u)(f) & 0xFF) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        gone ? ++out : *stuck |= 1u << i;
    }
    if (*stuck) return out;
    for (int round = 0; round < 9; ++round) {
        unsigned left = 0;
        for (int i = 2; i < 11; ++i) {
            const unsigned f = ScriptFile(kAll[i]);
            if (!f) continue;
            __try { if (!(reinterpret_cast<unsigned long long(__fastcall*)(unsigned)>(g_ssBase + 0x04F665E0u)(f) & 0xFF)) left |= 1u << i; } __except (EXCEPTION_EXECUTE_HANDLER) { left |= 1u << i; }
        }
        if (left == *stuck && round) break;
        *stuck = left;
        if (!left) break;
    }
    return out;
}
static void PacksOutDetour(void* a, unsigned b) {
    if (g_everKept.load()) {
        const int n = ShopDrop();
        unsigned stuck = 0;
        const int out = PacksOutFiles(&stuck);
        static std::atomic<int> said{0};
        if (said.fetch_add(1) < 40) {
            char m[150];
            std::snprintf(m, sizeof(m), "trainer: story packs change: %d holds given back, %d shop scripts out, still needed by the game %03X", n, out, stuck);
            shvi::api()->log(m);
        }
    }
    g_packsOutOrig(a, b);
}
static void PacksOutInstall(unsigned char* base) {
    static constexpr unsigned char kPo[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x68}, kUn[10] = {0x56, 0x48, 0x83, 0xec, 0x20, 0x89, 0xce, 0xe8, 0xa4, 0x87};
    unsigned char* p = base + 0x02755160u;
    const bool ok = std::memcmp(p, kPo, 16) == 0 && base[0x04F665E0u] == 0xE9 && std::memcmp(base + 0x04F665F0u, kUn, 10) == 0 &&
                    MH_CreateHook(p, reinterpret_cast<void*>(&PacksOutDetour), reinterpret_cast<void**>(&g_packsOutOrig)) == MH_OK && vyhook::On(p) == MH_OK;
    wardhook::shopDrop = &ShopDrop;
    shvi::api()->log(ok ? "trainer: save loading: kept scripts are given back first" : "trainer: save loading: hook FAILED (bytes differ)");
}
static int ShopStartHere(char* said, unsigned n) {
    if (!g_ssOrig) { std::snprintf(said, n, "start hook not on"); return 0; }
    if (const unsigned long long at = wardhook::shopStartedAt.load()) {
        std::snprintf(said, n, "the shop script is already running (the game started it %llu s ago); it only opens the mechanic at a shop", (GetTickCount64() - at) / 1000);
        return 3;
    }
    ScriptStartReq r = {};
    unsigned long long args[16] = {};
    {
        std::lock_guard<std::mutex> lk(g_ssMu);
        SsLoad();
        if (!g_ssHave) {
            const int ok = ShopScriptRequest(said, n);
            (void)ok;
            std::snprintf(said, n, "not learned yet: the game has to start the shop script once (drive past a mechanic, or load a save) so VYNE can copy its start");
            return 0;
        }
        if (false) {
            r.kind = 0, r.stack = 0, r.args = nullptr, r.argc = 0;
            const unsigned t = g_ssOrig(0x9866AF61u, &r);
            if (t) wardhook::shopStartedAt.store(GetTickCount64()), wardhook::worldshopsTid.store(t);
            if (!t) {
                char why[160];
                const int ok = ShopScriptRequest(why, sizeof(why));
                std::snprintf(said, n, "%s; plain start refused: %s", ok ? "LOADING" : "load failed", why);
                return ok ? 2 : 0;
            }
            std::snprintf(said, n, "nothing learned yet: started worldshops the plain way (no args), thread %u", t);
            return 1;
        }
        if (g_ssKind != 0) { std::snprintf(said, n, "the game starts it for a map object (kind %u, by %08X): can't copy that far away yet", g_ssKind, g_ssBy); return 0; }
        for (unsigned long long i = 0; i < g_ssArgc; ++i)
            if (g_ssArgs[i] >= 0x100000ull && g_ssArgs[i] != wardhook::shopArg.load()) {
                std::snprintf(said, n, "arg %llu is an object of another game run (%llX): drive past a mechanic once this run", i, g_ssArgs[i]);
                return 0;
            }
        std::memcpy(args, g_ssArgs, sizeof(args));
        r.kind = 0, r.stack = g_ssStack, r.args = nullptr, r.argc = g_ssArgc;
    }
    using AllocFn = void* (*)(unsigned long long);
    using FreeFn = void (*)(void*, unsigned long long);
    if (r.argc) {
        static constexpr unsigned char kAlloc[5] = {0xBA, 0x10, 0x00, 0x00, 0x00};
        if (!g_ssBase || std::memcmp(g_ssBase + 0x04F97130u, kAlloc, 5) != 0) { std::snprintf(said, n, "game allocator bytes differ"); return 0; }
        void* buf = reinterpret_cast<AllocFn>(g_ssBase + 0x04F97130u)(r.argc * 8 < 16 ? 16 : r.argc * 8);
        if (!buf) { std::snprintf(said, n, "no memory for the args"); return 0; }
        std::memcpy(buf, args, r.argc * 8);
        r.args = static_cast<unsigned long long*>(buf);
    }
    const unsigned tid = g_ssOrig(0x9866AF61u, &r);
    if (r.args) reinterpret_cast<FreeFn>(g_ssBase + 0x04D9C130u)(r.args, r.argc * 8 < 16 ? 16 : r.argc * 8), r.args = nullptr;
    if (!tid) {
        char why[160];
        const int ok = ShopScriptRequest(why, sizeof(why));
        std::snprintf(said, n, "%s; learned start refused: %s", ok ? "LOADING" : "load failed", why);
        return ok ? 2 : 0;
    }
    wardhook::shopStartedAt.store(GetTickCount64());
    wardhook::worldshopsTid.store(tid);
    std::snprintf(said, n, "started worldshops, thread %u (stack %llX, %llu args)", tid, r.stack, r.argc);
    return 1;
}
void CrUpdateDetour(void* ctx) { CrCall(g_crUpdateOrig, ctx, "update"); }
void CrMark(int which) {
    std::lock_guard<std::mutex> lk(g_crMu);
    CrLoad();
    if (!g_crHaveLast) { shvi::api()->log("trainer: mechanic camera request: none seen yet"); return; }
    static unsigned char garage[kCrLen];
    static bool haveGarage = false;
    if (which == 0) {
        if (wardhook::camSwapped.load() > 0) return;
        std::memcpy(garage, g_crLast, kCrLen), haveGarage = true;
        return;
    }
    if (!haveGarage || std::memcmp(garage, g_crLast, kCrLen) == 0) {
        shvi::api()->log("trainer: mechanic camera request: look-around not saved (no garage shot, or the same settings)");
        return;
    }
    std::memcpy(g_crGarage, garage, kCrLen), std::memcpy(g_crOrbit, g_crLast, kCrLen);
    g_crCar[0] = wardhook::carLo.load(), g_crCar[1] = wardhook::carHi.load(), g_crHaveSaved = true;
    if (FILE* f = std::fopen(CamShviPath("mechcamreq.bin").c_str(), "wb"))
        std::fwrite(g_crGarage, 1, kCrLen, f), std::fwrite(g_crOrbit, 1, kCrLen, f), std::fwrite(g_crCar, 8, 2, f), std::fclose(f);
    shvi::api()->log("trainer: mechanic camera request: look-around camera SAVED (next visits start with it)");
}
void CtlPressLog(const char* what, void* ctx) {
    if (!wardhook::menuUp.load(std::memory_order_relaxed)) return;
    const auto* a = *static_cast<std::uint64_t* const*>(ctx);
    const auto* r = static_cast<std::uint64_t* const*>(ctx)[1];
    if (!a || !r || !(*r & 0xFF)) return;
    static std::mutex mu;
    static std::vector<std::uint64_t> said;
    const std::uint64_t key = (static_cast<std::uint64_t>(a[1] & 0xFFFFFFFFu) << 8) | (a[0] & 0xFF) | (what[0] == 'R' ? 0x80 : 0);
    std::lock_guard<std::mutex> l(mu);
    if (std::find(said.begin(), said.end(), key) != said.end() || said.size() > 120) return;
    said.push_back(key);
    char b[140];
    std::snprintf(b, sizeof(b), "trainer: mechanic menu control %s: type %u hash %08X (root %08X)", what, static_cast<unsigned>(a[0] & 0xFFFFFFFFu),
                  static_cast<unsigned>(a[1]), vicat::StackRoot());
    shvi::api()->log(b);
}
NativeFn g_slotItemsOrig = nullptr;
unsigned char* g_mechSizeBase = nullptr;
#include "trainer_mechsize.inc"
#include "trainer_mechbuy.inc"
#include "trainer_carwheel.inc"
#include "trainer_mechplace.inc"
std::atomic<unsigned> g_mechVis[65536];
bool MechVisHas(unsigned id) {
    if (!id) return false;
    for (unsigned i = id * 2654435761u >> 16, k = 0; k < 64; ++k, i = (i + 1) & 65535) {
        const unsigned v = g_mechVis[i].load(std::memory_order_relaxed);
        if (v == id) return true;
        if (!v) return false;
    }
    return false;
}
void MechVisAdd(unsigned id) {
    if (!id || id == 0xFFFFFFFFu) return;
    for (unsigned i = id * 2654435761u >> 16, k = 0; k < 64; ++k, i = (i + 1) & 65535) {
        unsigned v = 0;
        if (g_mechVis[i].compare_exchange_strong(v, id) || v == id) return;
    }
}
unsigned char* MechCatBase() {
    static unsigned char* const base = [] {
        static constexpr unsigned char kCat[9] = {0x56, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xCA, 0x48, 0x8B};
        unsigned long long size = 0;
        unsigned char* p = vicat::TitleBase(&size);
        return p && size > 0x05E8C020u && std::memcmp(p + 0x05E8C010u, kCat, sizeof(kCat)) == 0 ? p : static_cast<unsigned char*>(nullptr);
    }();
    return base;
}
int MechCatSeh(unsigned char* base, unsigned item, unsigned* cat, int* valid) {
    __try {
        *cat = reinterpret_cast<unsigned (*)(unsigned)>(base + 0x05E8C010u)(item);
        *valid = (reinterpret_cast<unsigned (*)(unsigned, unsigned)>(base + 0x020A0480u)(*cat, 0) & 0xFF) ? 1 : 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
}
void MechNewItems(unsigned slot, const std::vector<unsigned>& items, unsigned sum, unsigned cnt);
void MechNewParts(unsigned slot, unsigned long long arr, unsigned cnt) {
    unsigned stride = 0;
    unsigned char* const base = MechCatBase();
    if (!base || cnt > 4096 || !vicat::SnapRead(&stride, arr + 0x10, 4) || (stride != 4 && stride != 8)) return;
    std::vector<unsigned> items;
    unsigned sum = cnt * 0x01000193u;
    for (unsigned i = 0; i < cnt; ++i) {
        unsigned item = 0;
        if (vicat::SnapRead(&item, arr + 0x28 + static_cast<unsigned long long>(stride) * i, 4) && item) items.push_back(item), sum += item * 2654435761u;
    }
    MechNewItems(slot, items, sum, cnt);
}
void MechNewItems(unsigned slot, const std::vector<unsigned>& items, unsigned sum, unsigned cnt) {
    unsigned char* const base = MechCatBase();
    if (!base) return;
    static std::mutex mu;
    static std::unordered_map<unsigned, unsigned> said;
    {
        std::lock_guard<std::mutex> l(mu);
        unsigned& s = said[slot];
        if (s == sum) return;
        s = sum;
    }
    int entry = 0, valid = 0, made = 0;
    unsigned first = 0, firstCat = 0, donor = 0;
    std::vector<unsigned> bare;
    std::unordered_map<unsigned, int> place;
    for (unsigned item : items) {
        if (MechIsMax(item)) continue;
        unsigned cat = 0;
        int v = 0;
        place.emplace(item, static_cast<int>(place.size()) + 1);
        if (MechCatSeh(base, item, &cat, &v) != 1) continue;
        if (!cat || cat == 0xFFFFFFFFu || !v) bare.push_back(item);
        else if (!donor && (cat >> 24) != 0x5Du) donor = cat;
        if (!first) first = item, firstCat = cat;
        if (cat && cat != 0xFFFFFFFFu) ++entry;
        if (v) ++valid, MechVisAdd(cat);
    }
    if (slot == kMaxSlot) MechBtnMake();
    if (slot == kMaxSlot) bare.erase(std::remove_if(bare.begin(), bare.end(), [](unsigned p) { return MechIsMax(p); }), bare.end());
    if (const char* label = slot == kMaxSlot ? "Plate" : wardtabs::MechStanceLabel(slot); label && !bare.empty() && g_mechSizeBase) made = MechSynAdd(base, bare, donor ? donor : kMechSynDonor, label, place);
    char b[230];
    std::snprintf(b, sizeof(b), "trainer: mechanic new tabs: slot %08X: %u parts, %d with a shop entry, %d entries known to the game, %d entries made (first %08X -> %08X)", slot, cnt, entry, valid, made, first, firstCat);
    shvi::api()->log(b);
}
NativeFn g_modListOrig = nullptr;
int MechAllSeh(unsigned char* base, unsigned ent, unsigned slot, unsigned* out, int max) {
    struct { unsigned cap, count; unsigned* data; } all{};
    void* mutex = base + 0x0AAD44E0u;
    int n = 0;
    __try {
        reinterpret_cast<void (__fastcall*)(void*)>(base + 0x00004B40u)(mutex);
        __try {
            reinterpret_cast<void (__fastcall*)(unsigned, unsigned, void*)>(base + 0x03817190u)(ent, slot, &all);
            const void* tbl = *reinterpret_cast<void**>(base + 0x0AB83EB8u);
            for (unsigned i = 0; all.data && tbl && i < all.count && n < max; ++i) {
                const auto* it = static_cast<const unsigned char*>(reinterpret_cast<void* (__fastcall*)(const void*, unsigned)>(base + 0x01A1FCE0u)(tbl, all.data[i]));
                if (it && it[0x19] == 1) out[n++] = all.data[i];
            }
            if (all.data) reinterpret_cast<void (__fastcall*)(void*)>(base + 0x04D9C130u)(all.data);
        } __finally { reinterpret_cast<void (__fastcall*)(void*)>(base + 0x04D9DAB0u)(mutex); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return n;
}
const char* MechEntryName(unsigned id) {
    const auto* b = trainer::itemnames::kItemDispNames;
    const auto* e = b + trainer::itemnames::kItemDispNamesN;
    const auto* it = std::lower_bound(b, e, id, [](const auto& x, unsigned h) { return x.hash < h; });
    return it != e && it->hash == id ? it->name : "";
}
const std::vector<unsigned>* MechSectList(unsigned id) {
    struct Tab { unsigned ent = 0; std::uint64_t at = 0; std::vector<const std::vector<unsigned>*> lists; };
    static std::mutex mu;
    static std::unordered_map<unsigned, Tab> tabs;
    static const std::vector<unsigned> none;
    const unsigned t = (id >> 8) & 0xFFu, s = id & 0xFFu, ent = g_mechEnt.load(std::memory_order_relaxed);
    unsigned char* const base = MechCatBase();
    if (!base || !g_mechSizeBase || !ent || t >= static_cast<unsigned>(wardtabs::kMechSectsN) || s >= static_cast<unsigned>(wardtabs::kMechSects[t].n)) return &none;
    const auto& def = wardtabs::kMechSects[t];
    std::lock_guard<std::mutex> l(mu);
    Tab& tab = tabs[t];
    const std::uint64_t now = GetTickCount64();
    if (tab.lists.empty() || tab.ent != ent || now - tab.at > 5000) {
        static unsigned all[4096];
        const int n = MechAllSeh(base, ent, def.slot, all, 4096);
        if (n < 0) { shvi::api()->log("trainer: mechanic sections: the car's own list could not be read"); return tab.lists.empty() ? &none : tab.lists[s]; }
        std::vector<unsigned> items(all, all + n);
        unsigned sum = static_cast<unsigned>(n) * 0x01000193u;
        for (unsigned p : items) sum += p * 2654435761u;
        MechNewItems(def.slot, items, sum, static_cast<unsigned>(n));
        std::vector<std::vector<std::pair<const char*, unsigned>>> by(static_cast<std::size_t>(def.n));
        const int step = def.names == wardtabs::kMechSectNum ? 50 : def.names == wardtabs::kMechSectNum20 ? 20 : 0;
        const bool byNumber = step != 0;
        int shown = 0;
        for (int i = 0; i < n; ++i) {
            unsigned cat = 0;
            int v = 0;
            if (MechIsMax(items[static_cast<std::size_t>(i)])) continue;
            if (MechCatSeh(base, items[static_cast<std::size_t>(i)], &cat, &v) != 1 || !cat || cat == 0xFFFFFFFFu || (!v && !MechSynGet(cat))) continue;
            int k = def.n - 1;
            const char* called = nullptr;
            if (def.names == wardtabs::kPlateSects) {
                const auto* pe = std::end(wardtabs::kPlateLooks);
                const auto* p = std::lower_bound(std::begin(wardtabs::kPlateLooks), pe, items[static_cast<std::size_t>(i)], [](const auto& x, unsigned h) { return x.part < h; });
                if (p != pe && p->part == items[static_cast<std::size_t>(i)]) k = p->sect, called = p->name;
            } else if (byNumber) k = std::min(i / step, def.n - 1);
            else {
                const auto* e = std::end(wardtabs::kMechSectOf);
                const auto* it = std::lower_bound(std::begin(wardtabs::kMechSectOf), e, cat, [](const auto& x, unsigned h) { return x.entry < h; });
                if (it != e && it->entry == cat && it->sect < def.n) k = it->sect;
            }
            by[static_cast<std::size_t>(k)].push_back({called ? called : byNumber ? "" : MechEntryName(cat), items[static_cast<std::size_t>(i)]}), ++shown;
        }
        const std::vector<const std::vector<unsigned>*> old = tab.lists;
        tab.lists.clear();
        std::string said;
        for (std::size_t k = 0; k < by.size(); ++k) {
            std::stable_sort(by[k].begin(), by[k].end(), [](const auto& a, const auto& b) {
                const std::size_t la = std::strlen(a.first), lb = std::strlen(b.first);
                const bool num = la && lb && std::strstr(a.first, " Plate ") && std::strstr(b.first, " Plate ") && std::isdigit(static_cast<unsigned char>(a.first[la - 1])) && std::isdigit(static_cast<unsigned char>(b.first[lb - 1]));
                return num && la != lb ? la < lb : std::strcmp(a.first, b.first) < 0;
            });
            std::vector<unsigned> v;
            for (const auto& p : by[k]) v.push_back(p.second);
            tab.lists.push_back(k < old.size() && *old[k] == v ? old[k] : new std::vector<unsigned>(std::move(v)));
            said += std::string(k ? ", " : "") + def.names[k] + " " + std::to_string(by[k].size());
        }
        if (tab.lists != old) {
            char b[120];
            std::snprintf(b, sizeof(b), "trainer: mechanic sections: slot %08X: %d of %d parts: ", def.slot, shown, n);
            shvi::api()->log((b + said).c_str());
        }
        tab.ent = ent, tab.at = now;
    }
    MechAsked(def.slot);
    return tab.lists[s];
}
void ModListDetour(void* ctx) {
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    auto* r = static_cast<std::uint64_t* const*>(ctx)[1];
    const unsigned id = a ? static_cast<unsigned>(a[0]) : 0u;
    if (*reinterpret_cast<const int*>(static_cast<const unsigned char*>(ctx) + 0x10) < 0 || !r || ((id >> 16) != (wardtabs::kMechList >> 16) && (id >> 16) != (wardtabs::kForList >> 16))) { g_modListOrig(ctx); return; }
    const std::vector<unsigned>* v = (id >> 16) == (wardtabs::kForList >> 16) ? ForList(id) : (id & 0xFFFFFF00u) == kMaxList ? MechMaxList(id & 0xFFu) : MechSectList(id);
    r[0] = v->empty() ? 0 : reinterpret_cast<std::uint64_t>(v->data());
    r[1] = static_cast<std::uint64_t>(v->size()) | (4ull << 32);
}
std::atomic<unsigned> g_slotItemsCalls{0};
void SlotItemsDetour(void* ctx) {
    ForAsk(*reinterpret_cast<const int*>(static_cast<const unsigned char*>(ctx) + 0x10) < 0 ? nullptr : *static_cast<const std::uint64_t* const*>(ctx));
    g_slotItemsOrig(ctx);
    g_forSkip = 0, g_forOnly = 0;
    const unsigned n = g_slotItemsCalls.fetch_add(1) + 1;
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    if (a) MechAsked(static_cast<unsigned>(a[2]));
    const bool mech = wardtabs::MechOpened();
    if (n > 200 && !mech) return;
    unsigned long long arr = 0;
    unsigned cnt = 0xFFFFFFFFu;
    if (a && a[4] && vicat::SnapRead(&arr, a[4], 8) && arr) vicat::SnapRead(&cnt, arr + 8, 4);
    if (a && arr && cnt && cnt != 0xFFFFFFFFu && mech) MechNewParts(static_cast<unsigned>(a[2]), arr, cnt);
    if (n > 200) return;
    char b[140];
    std::snprintf(b, sizeof(b), "trainer: mechanic parts: slot %08X lists %d parts (call %u)", a ? static_cast<unsigned>(a[2]) : 0u,
                  cnt == 0xFFFFFFFFu ? -1 : static_cast<int>(cnt), n);
    shvi::api()->log(b);
}
void CjpDetour(void* ctx) { g_cjpOrig(ctx); CtlPressLog("PRESSED", ctx); }
NativeFn g_shopTypesOrig = nullptr;
std::atomic<unsigned> g_shopTypesCalls{0};
void ShopTypesDetour(void* ctx) {
    g_shopTypesOrig(ctx);
    const unsigned n = g_shopTypesCalls.fetch_add(1) + 1;
    if (n > 6 && n % 250) return;
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    unsigned long long list = 0;
    unsigned cnt = 0xFFFFFFFFu;
    if (a && a[1] && vicat::SnapRead(&list, a[1], 8) && list) vicat::SnapRead(&cnt, list + 8, 4);
    char b[140];
    std::snprintf(b, sizeof(b), "trainer: mechanic parts: shop types asked %u times (part %08X -> %d shop types)", n, a ? static_cast<unsigned>(a[0]) : 0u,
                  cnt == 0xFFFFFFFFu ? -1 : static_cast<int>(cnt));
    shvi::api()->log(b);
}
void CjrDetour(void* ctx) { g_cjrOrig(ctx); CtlPressLog("RELEASED", ctx); }
int (*g_curTid)() = nullptr;
void (*g_reqExitNative)(void*) = nullptr;
unsigned SafeCurTid() {
    __try { return static_cast<unsigned>(g_curTid()); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
NativeFn g_lampLight = nullptr;
const unsigned* g_lampFrame = nullptr;
std::atomic<unsigned> g_lampLast{0}, g_lampDrawn{0}, g_lampFirst{0};
void LampDraw() {
    if (GetTickCount64() >= skyhook::lampUntil.load(std::memory_order_relaxed) || !g_lampLight) return;
    const unsigned f = *g_lampFrame;
    if (g_lampLast.load(std::memory_order_relaxed) == f || g_lampLast.exchange(f) == f) return;
    AcquireSRWLockShared(&skyhook::lampLock);
    const skyhook::LampSet s = skyhook::lampSet;
    ReleaseSRWLockShared(&skyhook::lampLock);
    for (int i = 0; i < s.n && i < 9; ++i) {
        alignas(16) std::uint64_t a[8] = {}, ret[4] = {};
        std::memcpy(a, s.at[i], 12);
        a[2] = 255, a[3] = 244, a[4] = 229;
        std::memcpy(&a[5], &s.reach, 4), std::memcpy(&a[6], &s.power[i], 4);
        struct { std::uint64_t* args; std::uint64_t* ret; std::uint64_t argc; std::uint64_t rest[29]; } k{a, ret, 7, {}};
        g_lampLight(&k);
    }
    const unsigned n = g_lampDrawn.fetch_add(1) + 1;
    if (n == 1) g_lampFirst.store(f);
    if (n == 600) {
        char b[110];
        std::snprintf(b, sizeof(b), "trainer: mechanic lamps: drawn in 600 of %u pictures", f - g_lampFirst.load() + 1);
        shvi::api()->log(b);
    }
}
void LampInstall(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kLight[20] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x53, 0x48, 0x8D, 0x3D, 0x3A, 0xCA};
    static constexpr unsigned char kFrame[7] = {0x8B, 0x05, 0x4E, 0xD0, 0xD0, 0x06, 0xC3};
    if (size > 0x0ABBEF48u && !std::memcmp(base + 0x03C07A90u, kLight, sizeof(kLight)) && !std::memcmp(base + 0x03EB1EF0u, kFrame, sizeof(kFrame))) {
        g_lampLight = reinterpret_cast<NativeFn>(base + 0x03C07A90u), g_lampFrame = reinterpret_cast<const unsigned*>(base + 0x0ABBEF44u);
        skyhook::lampDraw = &LampDraw;
    }
    shvi::api()->log(g_lampLight ? "trainer: mechanic lamps: in every picture" : "trainer: mechanic lamps: the old way, the game's code differs");
}
NativeFn g_coordsOrig = nullptr;
std::mutex g_askMu;
std::vector<std::pair<unsigned, unsigned>> g_askRoots;
void AskRootsLog() {
    std::lock_guard<std::mutex> l(g_askMu);
    std::string m = "trainer: mechanic here: scripts that asked where you are:";
    for (auto& e : g_askRoots) { char b[40]; std::snprintf(b, sizeof(b), " %08X x%u", e.first, e.second); m += b; }
    g_askRoots.clear();
    shvi::api()->log(m.c_str());
}
void CoordsDetour(void* ctx) {
    GunHold();
    g_coordsOrig(ctx);
    LampDraw();
    if (wardhook::noSpoof || GetTickCount64() >= wardhook::spoofUntil.load(std::memory_order_relaxed)) return;
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    auto* r = static_cast<std::uint64_t* const*>(ctx)[1];
    if (!a || !r) return;
    const bool ped = a[0] == wardhook::spoofPedLo.load() && a[1] == wardhook::spoofPedHi.load();
    const bool veh = (a[0] || a[1]) && a[0] == wardhook::spoofVehLo.load() && a[1] == wardhook::spoofVehHi.load();
    if (!ped && !veh) return;
    const unsigned tid = g_curTid ? SafeCurTid() : 0;
    unsigned ws = wardhook::worldshopsTid.load();
    static thread_local std::unordered_map<unsigned, unsigned> roots;
    unsigned root = 0;
    if (tid) {
        const auto it = roots.find(tid);
        if (it != roots.end()) root = it->second;
        else if ((root = vicat::StackRoot()) != 0) { if (roots.size() > 1024) roots.clear(); roots[tid] = root; }
    }
    if (!ws && tid && root == 0x9866AF61u) ws = tid, wardhook::worldshopsTid.store(tid);
    {
        std::lock_guard<std::mutex> l(g_askMu);
        bool hit = false;
        for (auto& e : g_askRoots) if (e.first == root) { ++e.second; hit = true; break; }
        if (!hit && g_askRoots.size() < 16) g_askRoots.push_back({root, 1u});
    }
    const bool shopSide = (tid && tid == ws) || root == 0xE47A9882u || root == 0xBAB1B2FBu;
    if (!tid || !shopSide) { wardhook::spoofOther.fetch_add(1, std::memory_order_relaxed); return; }
    const float v[4] = {wardhook::spoofX.load(), wardhook::spoofY.load(), wardhook::spoofZ.load(), 0.0f};
    std::memcpy(r, v, 16);
    if (wardhook::spoofHits.fetch_add(1) == 0) {
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: mechanic here: script %08X asked where you are - told it the mechanic", root);
        shvi::api()->log(b);
    }
}
bool SafeEndThreadCall(void* k) {
    __try { g_reqExitNative(k); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
struct ExitCtx { std::uint64_t* args; std::uint64_t* ret; std::uint64_t argc; std::uint64_t rest[29]; };
bool EndShopThread(unsigned id) {
    if (!g_reqExitNative || !id) return false;
    std::uint64_t args[4] = {id, 0, 0, 0}, ret[4] = {};
    ExitCtx k{};
    k.args = args, k.ret = ret, k.argc = 1;
    return SafeEndThreadCall(&k);
}
NativeFn g_ctlOrig = nullptr;
void CtlDetour(void* ctx) {
    g_ctlOrig(ctx);
    {
        const auto* rr = static_cast<std::uint64_t* const*>(ctx)[1];
        TraceLog("ADD_CONTROL_REQUEST", *static_cast<std::uint64_t* const*>(ctx), 3, rr ? static_cast<long long>(*rr) : 0);
    }
    if (wardhook::mechOwn.load(std::memory_order_relaxed)) {
        const auto* q = static_cast<std::uint64_t* const*>(ctx)[1];
        const auto* w = *static_cast<std::uint64_t* const*>(ctx);
        std::lock_guard<std::mutex> l(wardhook::ctlMu);
        if (q && *q && w && static_cast<unsigned>(w[0]) == 0x7685CCABu && wardhook::ctlKill.size() < 16) wardhook::ctlKill.push_back(*q);
    }
    if (!wardhook::mechHoldSince.load(std::memory_order_relaxed)) return;
    if (g_curTid && vicat::StackRoot() == 0x9866AF61u) {
        const unsigned tid = SafeCurTid();
        if (tid) wardhook::shopTid.store(tid);
    }
    const auto* r = static_cast<std::uint64_t* const*>(ctx)[1];
    const auto* a = *static_cast<std::uint64_t* const*>(ctx);
    if (!r || !*r) return;
    std::lock_guard<std::mutex> l(wardhook::ctlMu);
    if (wardhook::ctlReqs.size() < 64) wardhook::ctlReqs.push_back(*r);
    if (a && static_cast<unsigned>(a[0]) == 0x7685CCABu && wardhook::ctlKill.size() < 16) wardhook::ctlKill.push_back(*r);
    char b[96];
    std::snprintf(b, sizeof(b), "trainer: mechanic: input lock made, preset %08X", a ? static_cast<unsigned>(a[0]) : 0u);
    shvi::api()->log(b);
}
NativeFn g_pctlOrig = nullptr, g_renderOrig = nullptr;
std::atomic<int> g_traceLines{0};
void TraceLog(const char* name, const std::uint64_t* a, int n, long long ret) {
    if (g_traceLines.fetch_add(1) >= 800) return;
    char b[200];
    int k = std::snprintf(b, sizeof(b), "trainer: TRACE %s", name);
    for (int i = 0; a && i < n && k < 170; ++i) k += std::snprintf(b + k, sizeof(b) - k, " %llX", static_cast<unsigned long long>(a[i]));
    if (ret != -1) std::snprintf(b + k, sizeof(b) - k, " -> %llX", static_cast<unsigned long long>(ret));
    shvi::api()->log(b);
}
NativeFn g_traceOrig[9] = {};
NativeFn g_wayOrig = nullptr;
void WayDetour(void* ctx) {
    const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
    const std::uint64_t lo = wardhook::carLo.load(), hi = wardhook::carHi.load();
    if (a && wardhook::mechHoldSince.load(std::memory_order_relaxed) && lo && a[2] == lo && a[3] == hi) {
        shvi::api()->log("trainer: mechanic: stopped the shop giving you its drive-in/out job");
        return;
    }
    g_wayOrig(ctx);
}
std::mutex g_goalMu;
std::vector<std::uint32_t> g_goalOn;
void GoalCall(NativeFn fn, void* ctx) {
    __try { fn(ctx); } __except (1) {}
}
void GoalCleanup(void* ctx, NativeFn deact) {
    std::vector<std::uint32_t> left;
    {
        std::lock_guard<std::mutex> l(g_goalMu);
        left.swap(g_goalOn);
    }
    for (std::uint32_t h : left) {
        std::uint64_t args[2] = {h, 0}, ret[4] = {};
        std::uint64_t fake[16] = {};
        std::memcpy(fake, ctx, sizeof(fake));
        fake[0] = reinterpret_cast<std::uint64_t>(args), fake[1] = reinterpret_cast<std::uint64_t>(ret);
        GoalCall(deact, fake);
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: mechanic: turned off leftover goal context %08X", h);
        shvi::api()->log(b);
    }
}
template <int I>
void TraceDetour(void* ctx) {
    static const char* names[9] = {"DEACTIVATE_CONTROL_REQUEST", "CAMERA_SET_SCRIPT_CONTROLLED_VIEW", "CAM_SET_SCRIPTED_SCENE_MODE",
                                   "STOP_RENDERING_SCRIPT_CAMS_USING_CATCH_UP", "STOP_RENDERING_SCRIPT_CAMS_USING_BLEND", "ACTIVATE_GOAL_CONTEXT",
                                   "DEACTIVATE_GOAL_CONTEXT", "CLEAR_PED_TASKS", "CLEAR_PED_TASKS_IMMEDIATELY"};
    static const int cells[9] = {1, 1, 1, 4, 5, 1, 1, 4, 4};
    if ((I == 5 || I == 6) && !wardhook::mechHoldSince.load(std::memory_order_relaxed) && !wardhook::mechList.load()) { g_traceOrig[I](ctx); return; }
    if ((I == 5 || I == 6) && wardhook::mechHoldSince.load(std::memory_order_relaxed)) {
        const auto* a = *static_cast<const std::uint64_t* const*>(ctx);
        const std::uint32_t h = a ? static_cast<std::uint32_t>(a[0]) : 0;
        {
            std::lock_guard<std::mutex> l(g_goalMu);
            auto it = std::find(g_goalOn.begin(), g_goalOn.end(), h);
            if (I == 5 && it == g_goalOn.end() && g_goalOn.size() < 32) g_goalOn.push_back(h);
            if (I == 6 && it != g_goalOn.end()) g_goalOn.erase(it);
        }
        if (I == 6 && h == 0x5C8BC9A8u) {
            g_traceOrig[I](ctx);
            TraceLog(names[I], a, cells[I], -1);
            GoalCleanup(ctx, g_traceOrig[6]);
            return;
        }
    }
    if ((I == 3 || I == 4) && g_renderOrig && GetTickCount64() < wardhook::exitCamUntil.load(std::memory_order_relaxed)) {
        std::uint64_t args[6] = {0, 0, 0, 1, 0, 0}, ret[4] = {};
        std::uint64_t fake[16] = {};
        std::memcpy(fake, ctx, sizeof(fake));
        fake[0] = reinterpret_cast<std::uint64_t>(args), fake[1] = reinterpret_cast<std::uint64_t>(ret);
        g_renderOrig(fake);
        TraceLog(names[I], *static_cast<std::uint64_t* const*>(ctx), cells[I], -1);
        shvi::api()->log("trainer: mechanic: exit camera made instant (no catch-up)");
        return;
    }
    g_traceOrig[I](ctx);
    TraceLog(names[I], *static_cast<std::uint64_t* const*>(ctx), cells[I], -1);
}
void PctlDetour(void* ctx) {
    g_pctlOrig(ctx);
    TraceLog("SET_PLAYER_CONTROL", *static_cast<std::uint64_t* const*>(ctx), 3, -1);
    if (!wardhook::mechHoldSince.load(std::memory_order_relaxed)) return;
    const auto* a = *static_cast<std::uint64_t* const*>(ctx);
    if (!a) return;
    std::lock_guard<std::mutex> l(wardhook::ctlMu);
    bool known = false;
    for (const auto& o : wardhook::ctlOff) known = known || (o.second & 0xFFFFFFFFull) == (a[2] & 0xFFFFFFFFull);
    if (!known && wardhook::ctlOff.size() < 32) wardhook::ctlOff.push_back({a[0], a[2]});
    char b[96];
    std::snprintf(b, sizeof(b), "trainer: mechanic: player control mode %u reason %08X", static_cast<unsigned>(a[1]), static_cast<unsigned>(a[2]));
    shvi::api()->log(b);
}
void RenderDetour(void* ctx) {
    const auto* a = *static_cast<std::uint64_t* const*>(ctx);
    TraceLog("RENDER_SCRIPT_CAMS", a, 3, -1);
    if (a && (a[0] & 0xFF) && wardhook::mechHoldSince.load(std::memory_order_relaxed) && !wardhook::menuUp.load(std::memory_order_relaxed)) {
        static std::atomic<unsigned> n{0};
        if (n.fetch_add(1) < 3) shvi::api()->log("trainer: mechanic: blocked the drive-in/out camera");
        return;
    }
    g_renderOrig(ctx);
}
NativeFn g_camXfOrig[7] = {};
std::atomic<int> g_camXfSeen[7] = {};
template <int I>
void CamXfDetour(void* ctx) {
    const bool on = XfOn();
    auto* c = *static_cast<std::uint64_t**>(ctx);
    if (on) {
        if (!g_camXfSeen[I].exchange(1)) {
            static const char* names[7] = {"SET_CAM_COORD", "SET_CAM_ROT", "SET_CAM_PARAMS", "POINT_CAM_AT_COORD", "CREATE_CAMERA_WITH_PARAMS", "GET_CAM_COORD", "GET_CAM_ROT"};
            char b[96];
            std::snprintf(b, sizeof(b), "trainer: mechanic camera: moved %s to your car", names[I]);
            shvi::api()->log(b);
        }
        if (I == 0 || I == 3) XfPos(c + 1, false);
        if (I == 1) XfYaw(c + 2, false);
        if (I == 2 || I == 4) XfPos(c + 1, false), XfYaw(c + 4, false);
    }
    g_camXfOrig[I](ctx);
    if (on && (I == 5 || I == 6)) {
        auto* r = static_cast<std::uint64_t**>(ctx)[1];
        if (r) I == 5 ? XfPos(r, true) : XfYaw(r + 1, true);
    }
}
int InstallMechAskHooks(unsigned char* base, unsigned long long size) {
    {
        const unsigned rvas[7] = {0x03CD6540u, 0x03CD67E0u, 0x03CD6730u, 0x03CD5500u, 0x03CCFEE0u, 0x03CD0B80u, 0x03CD0CA0u};
        void* dets[7] = {reinterpret_cast<void*>(&CamXfDetour<0>), reinterpret_cast<void*>(&CamXfDetour<1>), reinterpret_cast<void*>(&CamXfDetour<2>),
                         reinterpret_cast<void*>(&CamXfDetour<3>), reinterpret_cast<void*>(&CamXfDetour<4>), reinterpret_cast<void*>(&CamXfDetour<5>),
                         reinterpret_cast<void*>(&CamXfDetour<6>)};
        int got = 0;
        for (int i = 0; i < 7; ++i) {
            const unsigned char* p = base + rvas[i];
            bool looks = false;
            for (int k = 0; size > rvas[i] + 32 && k < 16 && !looks; ++k) looks = p[k] == 0x83 && p[k + 1] == 0x79 && p[k + 2] == 0x10;
            if (!looks && p[0] == 0xE9) looks = true;
            if (looks && MH_CreateHook(base + rvas[i], dets[i], reinterpret_cast<void**>(&g_camXfOrig[i])) == MH_OK && vyhook::On(base + rvas[i]) == MH_OK) ++got;
        }
        const auto hookOne = [&](unsigned rva, void* det, NativeFn* orig) {
            const unsigned char* p = base + rva;
            bool looks = size > rva + 32 && p[0] == 0xE9;
            for (int k = 0; size > rva + 32 && k < 16 && !looks; ++k) looks = p[k] == 0x83 && p[k + 1] == 0x79 && p[k + 2] == 0x10;
            if (looks && MH_CreateHook(base + rva, det, reinterpret_cast<void**>(orig)) == MH_OK && vyhook::On(base + rva) == MH_OK) ++got;
        };
        hookOne(0x04507D60u, reinterpret_cast<void*>(&PctlDetour), &g_pctlOrig);
        hookOne(0x04BC9180u, reinterpret_cast<void*>(&TraceDetour<0>), &g_traceOrig[0]);
        hookOne(0x03CCDCE0u, reinterpret_cast<void*>(&TraceDetour<1>), &g_traceOrig[1]);
        hookOne(0x03CCDC90u, reinterpret_cast<void*>(&TraceDetour<2>), &g_traceOrig[2]);
        hookOne(0x03CD9430u, reinterpret_cast<void*>(&TraceDetour<3>), &g_traceOrig[3]);
        hookOne(0x03CD93D0u, reinterpret_cast<void*>(&TraceDetour<4>), &g_traceOrig[4]);
        hookOne(0x03C04220u, reinterpret_cast<void*>(&TraceDetour<5>), &g_traceOrig[5]);
        hookOne(0x03C06EA0u, reinterpret_cast<void*>(&TraceDetour<6>), &g_traceOrig[6]);
        hookOne(0x044BD630u, reinterpret_cast<void*>(&TraceDetour<7>), &g_traceOrig[7]);
        hookOne(0x044BD5C0u, reinterpret_cast<void*>(&TraceDetour<8>), &g_traceOrig[8]);
        hookOne(0x04A95DE0u, reinterpret_cast<void*>(&WayDetour), &g_wayOrig);
        hookOne(0x03CD5EE0u, reinterpret_cast<void*>(&RenderDetour), &g_renderOrig);
        {
            const unsigned rva = 0x04BC6130u;
            const unsigned char* p = base + rva;
            bool looks = p[0] == 0xE9;
            for (int k = 0; size > rva + 32 && k < 16 && !looks; ++k) looks = p[k] == 0x83 && p[k + 1] == 0x79 && p[k + 2] == 0x10;
            if (looks && MH_CreateHook(base + rva, reinterpret_cast<void*>(&CtlDetour), reinterpret_cast<void**>(&g_ctlOrig)) == MH_OK && vyhook::On(base + rva) == MH_OK) ++got;
        }
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: mechanic camera move hooks: %d of 20", got);
        shvi::api()->log(b);
    }
    {
        const unsigned rvas[8] = {0x03C135B0u, 0x03C0FBB0u, 0x03CD7220u, 0x03CD7190u, 0x03C13B80u, 0x03C136D0u, 0x03C13760u, 0x03C13640u};
        void* dets[8] = {reinterpret_cast<void*>(&PlaceDetour<0>), reinterpret_cast<void*>(&PlaceDetour<1>), reinterpret_cast<void*>(&PlaceDetour<2>),
                         reinterpret_cast<void*>(&PlaceDetour<3>), reinterpret_cast<void*>(&PlaceDetour<4>), reinterpret_cast<void*>(&PlaceDetour<5>),
                         reinterpret_cast<void*>(&PlaceDetour<6>), reinterpret_cast<void*>(&PlaceDetour<7>)};
        for (int i = 0; i < 8; ++i) {
            const unsigned char* p = base + rvas[i];
            bool looks = false;
            for (int k = 0; size > rvas[i] + 32 && k < 16 && !looks; ++k) looks = p[k] == 0x83 && p[k + 1] == 0x79 && p[k + 2] == 0x10;
            if (!looks && size > rvas[i] + 32 && p[0] == 0xE9) looks = true;
            const bool on = looks && MH_CreateHook(base + rvas[i], dets[i], reinterpret_cast<void**>(&g_placeOrig[i])) == MH_OK && vyhook::On(base + rvas[i]) == MH_OK;
            char b[160];
            std::snprintf(b, sizeof(b), "trainer: mechanic place hook %d: %s (bytes %02X %02X %02X %02X %02X %02X)", i, on ? "on" : "OFF", p[0], p[1], p[2], p[3], p[4], p[5]);
            shvi::api()->log(b);
        }
    }
    {
        const unsigned rva = 0x03C09D00u;
        const unsigned char* p = base + rva;
        bool looks = false;
        for (int k = 0; size > rva + 32 && k < 16 && !looks; ++k) looks = p[k] == 0x83 && p[k + 1] == 0x79 && p[k + 2] == 0x10;
        if (!looks && size > rva + 32 && p[0] == 0xE9) looks = true;
        const bool on = looks && MH_CreateHook(base + rva, reinterpret_cast<void*>(&CoordsDetour), reinterpret_cast<void**>(&g_coordsOrig)) == MH_OK && vyhook::On(base + rva) == MH_OK;
        shvi::api()->log(on ? "trainer: mechanic anywhere: position hook on" : "trainer: mechanic anywhere: position hook OFF (bytes differ)");
    }
    {
        static const unsigned char cam[9] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x83, 0x79, 0x10};
        const unsigned rva = 0x03CD4260u;
        if (size > rva + 16 && !std::memcmp(base + rva, cam, sizeof(cam)) &&
            MH_CreateHook(base + rva, reinterpret_cast<void*>(&CamDetour), reinterpret_cast<void**>(&g_camOrig)) == MH_OK && vyhook::On(base + rva) == MH_OK)
            shvi::api()->log("trainer: mechanic camera hook on");
    }
    if (size > 0x4A8ECC0) DrawHooks(base);
    void* det[5] = {reinterpret_cast<void*>(&MechDetour<0>), reinterpret_cast<void*>(&MechDetour<1>), reinterpret_cast<void*>(&MechDetour<2>),
                    reinterpret_cast<void*>(&MechDetour<3>), reinterpret_cast<void*>(&MechDetour<4>)};
    int got = 0;
    for (int i = 0; i < 5; ++i) {
        const MechHook& h = kMechHooks[i];
        if (size < h.rva + 16 || std::memcmp(base + h.rva, h.bytes, sizeof(h.bytes)) != 0) continue;
        if (MH_CreateHook(base + h.rva, det[i], reinterpret_cast<void**>(&g_mechOrig[i])) == MH_OK && vyhook::On(base + h.rva) == MH_OK) ++got;
    }
    return got;
}
bool ShopOwnsRead(unsigned long long thr, unsigned long long obj);
bool ShopOwns(unsigned long long thr, unsigned long long obj) {
    static std::mutex mu;
    static std::unordered_map<unsigned long long, std::pair<unsigned long long, bool>> seen;
    {
        std::lock_guard<std::mutex> l(mu);
        const auto it = seen.find(thr);
        if (it != seen.end() && it->second.first == obj) return it->second.second;
    }
    const bool own = ShopOwnsRead(thr, obj);
    std::lock_guard<std::mutex> l(mu);
    if (seen.size() > 512) seen.clear();
    seen[thr] = {obj, own};
    return own;
}
bool ShopOwnsRead(unsigned long long thr, unsigned long long obj) {
    unsigned long long st = 0, prog = 0;
    unsigned len = 0;
    if (!vicat::SnapRead(&st, thr + 704, 8) || !vicat::SnapRead(&prog, thr + 0x20, 8) || !vicat::SnapRead(&len, prog + 280, 4) || !vicat::Plausible(st)) return false;
    len = std::min(len, 0x10000u) & ~7u;
    std::vector<unsigned long long> q(len / 8);
    if (q.empty() || !vicat::SnapRead(q.data(), st, len)) return false;
    for (unsigned long long v : q) {
        if (v == obj || v == obj + 8) return true;
        unsigned long long in[24] = {};
        if (vicat::Plausible(v) && vicat::SnapRead(in, v, sizeof(in)))
            for (unsigned long long w : in) if (w == obj || w == obj + 8) return true;
    }
    return false;
}
unsigned long long ShopMake(unsigned long long thr, unsigned long long prog, unsigned long long hair, unsigned long long list, unsigned long long owner) {
    unsigned long long size = 0, f[30] = {}, sl = 0, il = 0, arr = 0, e[16] = {}, t = 0, p5 = 0, p10 = 0;
    unsigned n = 0, was = 0, is = 0;
    unsigned char* base = vicat::TitleBase(&size);
    const unsigned long long fw = MechProgram(0xE435BF6Cu);
    char b[260];
    const auto no = [&](const char* why) { std::snprintf(b, sizeof(b), "trainer: shop open: tattoo screen not made: %s", why); shvi::api()->log(b); return 0ull; };
    if (!base || !fw || !vicat::SnapRead(f, hair, sizeof(f)) || f[0] != prog + 0xB44CE8) return no("the hair screen changed");
    if (!vicat::SnapRead(&t, owner, 8) || t != vicat::VmType(fw, 0x751) || !vicat::SnapRead(&t, list, 8) || t != vicat::VmType(fw, 0x57D) ||
        !vicat::SnapRead(&was, list + 0x10, 4) || !(was & 0xFF)) return no("the story's screen list changed");
    if (!vicat::SnapRead(&sl, f[2] + 8, 8) || !vicat::SnapRead(&il, sl + 8, 8) || !vicat::SnapRead(&n, sl + 0x10, 4) || !n || n > 16 || !vicat::SnapRead(e, il + 0x28, 8ull * n))
        return no("the hair screen's parts are not readable");
    (void)arr;
    for (unsigned i = 0; i < n; ++i) {
        if (!vicat::SnapRead(&t, e[i], 8)) continue;
        if (t == vicat::VmType(prog, 0x51AF)) vicat::SnapRead(&p5, e[i] + 8, 8);
        if (t == vicat::VmType(prog, 0x3C07)) vicat::SnapRead(&p10, e[i] + 0x18, 8);
    }
    for (int i : {0x98, 0xA0, 0xA8, 0xB0, 0xB8, 0xC8, 0xD0, 0xD8, 0xE0}) if (!vicat::Plausible(f[i / 8])) return no("the hair screen has no parts yet");
    if (!vicat::Plausible(p10)) return no("a part is missing");
    std::uint64_t a[16] = {owner, f[0x98 / 8], f[0xA0 / 8], f[0xA8 / 8], f[0xB0 / 8], 0, f[0xD8 / 8], f[0xE0 / 8], f[0xC8 / 8], f[0xD0 / 8], 0, f[0xC0 / 8], f[0xB8 / 8]}, ret[4] = {};
    WardRef make{0x7AE724u, 0, prog}, start{0x059D6Fu, 0, prog}, add{0x08CE2Du, 0, fw};
    t_wardBusy = true;
    const int r1 = WardSehN(base, thr, &make, 13, a, ret);
    const unsigned long long obj = ret[0];
    int r2 = 0, r3 = 0;
    unsigned char st1 = 0, st2 = 0, st3 = 0;
    vicat::SnapRead(&st1, thr + 0x10, 1);
    const std::int64_t rc1 = t_vmRc;
    std::int64_t rc2 = 0, rc3 = 0;
    const bool good = r1 > 0 && st1 == 2 && vicat::Plausible(obj) && vicat::SnapRead(&t, obj, 8) && t == prog + 0xCB1AD0;
    unsigned long long live = 0;
    if (good) {
        std::uint64_t a2[4] = {}, a3[4] = {list, obj}, r[4] = {};
        r3 = WardSehN(base, thr, &add, 2, a3, r);
        rc3 = t_vmRc;
        vicat::SnapRead(&st3, thr + 0x10, 1);
        live = vicat::ScreenIn(list, prog + 0xCB1AD0);
        if (r3 > 0 && st3 == 2 && live) {
            a2[0] = live;
            r2 = WardSehN(base, thr, &start, 1, a2, r);
            rc2 = t_vmRc;
            vicat::SnapRead(&st2, thr + 0x10, 1);
            if (r2 > 0 && st2 == 2) live = vicat::ScreenIn(list, prog + 0xCB1AD0);
            else {
                if (vicat::SnapRead(&is, list + 0x10, 4) && is == was + 1) vicat::SnapWrite(list + 0x10, &was, 4);
                live = 0;
            }
        }
    }
    t_wardBusy = false;
    vicat::SnapRead(&is, list + 0x10, 4);
    std::snprintf(b, sizeof(b), "trainer: shop open: tattoo screen calls ended with state %u/%u/%u (2 = finished)", st1, st2, st3);
    shvi::api()->log(b);
    {
        unsigned long long lw[8] = {}, ow[4] = {}, inner = 0;
        vicat::SnapRead(lw, list, sizeof(lw));
        vicat::SnapRead(ow, owner, sizeof(ow));
        if (vicat::Plausible(ow[1])) vicat::SnapRead(&inner, ow[1] + 0x10, 8);
        char d[400];
        std::snprintf(d, sizeof(d), "trainer: shop open: tattoo list %llX words %llX %llX %llX %llX %llX %llX; owner %llX words %llX %llX %llX, owner+8 is the list %d, its +0x10 %llX",
                      list, lw[0], lw[1], lw[2], lw[3], lw[4], lw[5], owner, ow[0], ow[1], ow[2], ow[1] == list ? 1 : 0, inner);
        shvi::api()->log(d);
    }
    std::snprintf(b, sizeof(b), "trainer: shop open: tattoo screen made by the story script: maker %d/%lld, object %llX, start %d/%lld, added %d/%lld (screens %u -> %u)", r1, static_cast<long long>(rc1), obj, r2, static_cast<long long>(rc2), r3, static_cast<long long>(rc3), was, is);
    shvi::api()->log(b);
    return good && r2 > 0 && r3 > 0 && is == was + 1 ? live : 0;
}
void ShopAsk(void* ctx) {
    static std::atomic<long long> next{0};
    if (!ScriptLook(next)) return;
    wardhook::shopLooks.fetch_add(1);
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    if (ts.size() != 1) { wardhook::shopMany.fetch_add(1); return; }
    unsigned root = 0;
    vicat::ThreadCheck(ts[0], &root);
    for (auto& r : wardhook::shopRoots) {
        std::uint32_t was = r.load();
        if (was == root) break;
        if (!was && r.compare_exchange_strong(was, root)) break;
    }
    unsigned long long obj = wardhook::shopObj.load();
    const unsigned long long type = wardhook::shopType.load(), prog = wardhook::shopProg.load();
    if (wardhook::makeHair.load() && root != 0x5B5EEFFEu) return;
    if (root != 0x5B5EEFFEu && root != 0x9866AF61u && !ShopOwns(ts[0], obj)) return;
    const std::uint32_t fn = wardhook::shopFn.load();
    unsigned long long head = 0, c[2] = {};
    if (const unsigned long long hair = wardhook::makeHair.exchange(0); hair && fn) {
        std::uint64_t keepRet[64] = {};
        const bool kept = vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && c[1] && vicat::SnapRead(keepRet, c[1], sizeof(keepRet));
        obj = ShopMake(ts[0], prog, hair, wardhook::makeList.load(), wardhook::makeOwner.load());
        if (kept) vicat::SnapWrite(c[1], keepRet, sizeof(keepRet));
        if (!obj) { wardhook::shopFn.store(0), wardhook::shopDone.store(-6); return; }
        wardhook::shopObj.store(obj);
    }
    else if (const unsigned long long live = vicat::ScreenIn(wardhook::makeList.load(), type)) obj = live, wardhook::shopObj.store(live);
    if (!obj || !fn || !vicat::SnapRead(&head, obj, 8) || head != type) { wardhook::shopFn.store(0), wardhook::shopDone.store(-2); return; }
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16)) return;
    if (!wardhook::shopFn.exchange(0)) return;
    std::uint64_t save[64] = {};
    const bool saved = c[1] && vicat::SnapRead(save, c[1], sizeof(save));
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    WardRef ref{fn, 0, prog};
    const int kind = wardhook::shopKind.load() & 1;
    const unsigned long long fKey = kind ? 0x100 : 0x168, fPlace = kind ? 0xD0 : 0x110, fCtx = kind ? 0x148 : 0xE0;
    const unsigned slots = kind ? 6u : 10u, argc = kind ? 10u : 14u;
    std::uint64_t a[16] = {obj}, ret[4] = {};
    std::uint32_t place[20] = {};
    unsigned long long ctxObj = 0, probe = 0;
    const bool readOk = vicat::SnapRead(&a[1], obj + 8 + fKey, 16) && vicat::SnapRead(place, obj + 8 + fPlace, slots * 8) && vicat::SnapRead(&ctxObj, obj + 8 + fCtx, 8);
    if (!vicat::Plausible(ctxObj)) ctxObj = wardhook::shopCtxUse.load();
    if (!a[1] && !a[2]) {
        const int sex = wardhook::askChar.load() == 0x072B3FF4u ? 0 : 1;
        a[1] = wardhook::shopKey[kind][sex][0].load(), a[2] = wardhook::shopKey[kind][sex][1].load();
    }
    if (!a[1] && !a[2]) {
        a[1] = kind ? 0x1BA20ABA7B0DEB83ull : 0x404A504B9ED57A0Dull;
        a[2] = kind ? 0x07D340973ADC9E6Aull : 0xBD23931600000008ull;
    }
    if (kind && !place[9]) place[9] = 2;
    if (!kind && !place[14]) place[14] = 0x20;
    if (!vicat::Plausible(ctxObj) || !vicat::SnapRead(&probe, ctxObj, 8)) ctxObj = 0;
    if (!readOk) {
        wardhook::shopFn.store(0), wardhook::shopCtx.store(ctxObj), wardhook::shopDone.store(-5);
        return;
    }
    const std::uint32_t x = wardhook::askX.load(), y = wardhook::askY.load(), z = wardhook::askZ.load(), h = wardhook::askH.load(), who = wardhook::askChar.load();
    const unsigned long long rlo = wardhook::askRefLo.load(), rhi = wardhook::askRefHi.load();
    if (kind) {
        place[0] = x, place[1] = y, place[2] = z, place[4] = h;
        std::memcpy(&place[5], &rlo, 8), std::memcpy(&place[7], &rhi, 8);
        if (who) place[10] = who;
    } else {
        place[0] = h, place[4] = x, place[5] = y, place[6] = z;
        std::memcpy(&place[8], &rlo, 8), std::memcpy(&place[10], &rhi, 8);
        if (who) place[12] = who;
    }
    std::memcpy(&a[3], place, slots * 8);
    a[3 + slots] = ctxObj;
    if (wardhook::shopScreen.load()) WardGates(obj, prog);
    t_wardBusy = true;
    const int rc = WardSehN(base, ts[0], &ref, argc, a, ret);
    ScriptRuns(ts[0]);
    t_wardBusy = false;
    if (saved) vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(save), sizeof(save));
    unsigned why = 0, st = 0;
    if (vicat::Plausible(ret[0])) vicat::SnapRead(&why, ret[0] + 8, 4);
    if (const unsigned long long live = vicat::ScreenIn(wardhook::makeList.load(), type)) obj = live, wardhook::shopObj.store(live);
    vicat::SnapRead(&st, obj + 8 + 0x18, 4);
    {
        char g[140];
        std::snprintf(g, sizeof(g), "trainer: shop open: its checks: player mask %X (FFFFFFFF = part not seen), gate %X (FF = none)", wardhook::askMask.load(), wardhook::askGate.load());
        shvi::api()->log(g);
    }
    wardhook::shopWhy.store(why), wardhook::shopState.store(st), wardhook::shopDone.store(rc);
}
void TatStep(void* ctx) {
    static unsigned long long s_lastTime = 0;
    static int s_after = 0, s_shown = 0;
    static bool s_bad = false;
    static unsigned s_was = 0xFFFFFFFFu;
    if (s_bad) return;
    unsigned long long c[2] = {}, list = wardhook::makeList.load(), lt = 0, sm = 0;
    const unsigned long long prog = wardhook::shopProg.load();
    std::uint64_t save[64] = {};
    if (!list || !prog || !vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !c[1] || !vicat::SnapRead(save, c[1], sizeof(save))) return;
    const unsigned long long time = save[0] & 0xFFFFFFFFull;
    if (time == s_lastTime) return;
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    unsigned root = 0;
    if (ts.size() != 1) return;
    vicat::ThreadCheck(ts[0], &root);
    if (root != 0x5B5EEFFEu) return;
    s_lastTime = time;
    const unsigned long long fw = MechProgram(0xE435BF6Cu);
    if (!fw || !vicat::SnapRead(&lt, list, 8) || lt != vicat::VmType(fw, 0x57D)) return;
    const unsigned long long obj = vicat::ScreenIn(list, prog + 0xCB1AD0);
    unsigned flags = 0;
    unsigned char state = 0xFF;
    if (!obj || !vicat::SnapRead(&flags, obj + 0x20, 4) || !vicat::SnapRead(&sm, obj + 0x18, 8) || !vicat::Plausible(sm) || !vicat::SnapRead(&state, sm + 0x10, 1)) return;
    if ((flags & 7) || (state != 0 && state != 0xFF)) s_after = 60;
    else if (s_after <= 0) return;
    else --s_after;
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    unsigned char thrWas = 0, thrNow = 0;
    if (!base || !vicat::SnapRead(&thrWas, ts[0] + 0x10, 1)) return;
    WardRef ref{0x05B0F7u, 0, prog};
    std::uint64_t a[4] = {obj}, ret[4] = {};
    t_wardBusy = true;
    const int rc = WardSehN(base, ts[0], &ref, 1, a, ret);
    t_wardBusy = false;
    vicat::SnapRead(&thrNow, ts[0] + 0x10, 1);
    vicat::SnapWrite(c[1], save, sizeof(save));
    char b[200];
    if (rc <= 0 || thrNow != 2) {
        s_bad = true;
        std::snprintf(b, sizeof(b), "trainer: tattoo step: stopped, the call ended with %d, thread state %u", rc, thrNow);
        shvi::api()->log(b);
    }
    else vicat::SnapWrite(ts[0] + 0x10, &thrWas, 1);
    const unsigned mark = (flags & 0xFFFFu) | (static_cast<unsigned>(state) << 16);
    if (mark != s_was && s_shown < 200) {
        s_was = mark, ++s_shown;
        std::snprintf(b, sizeof(b), "trainer: tattoo step: flags %X (1 = asked, 4 = open, 2 = closing), state %u", flags, state);
        shvi::api()->log(b);
    }
}
unsigned ScriptRootNow() {
    unsigned long long t = __readgsqword(0x58), c = 0, thr = 0;
    unsigned root = 0;
    return vicat::SnapRead(&t, t, 8) && vicat::SnapRead(&c, t + 0x1478, 8) && c && vicat::SnapRead(&thr, c + 8, 8) && vicat::ThreadCheck(thr, &root) ? root : 0u;
}
#include "trainer_gunshopvm.inc"
#include "trainer_wardsearchvm.inc"
#include "trainer_mechownvm.inc"
void ShopShow(void* ctx) {
    static std::atomic<long long> next{0};
    if (!ScriptLook(next)) return;
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    unsigned root = 0;
    if (ts.size() != 1 || !vicat::ThreadCheck(ts[0], &root) || root != 0x5B5EEFFEu) return;
    unsigned long long size = 0, c[2] = {};
    std::uint64_t save[64] = {};
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16)) return;
    const int kind = wardhook::soShow.exchange(0) - 1;
    if (kind < 0 || kind > 1) return;
    const unsigned long long prog = wardhook::shopProg.load(), type = wardhook::shopType.load(), scr = vicat::ScreenIn(wardhook::makeList.load(), type);
    const char* why = nullptr;
    unsigned char* base = vicat::TitleBase(&size);
    const unsigned long long scene = scr ? mechown::R8(scr + (kind ? 0x128 : 0x108)) : 0;
    const unsigned state = scene ? mechown::R4(scene + (kind ? 0x60 : 0x80)) : 0, effect = scr ? mechown::R4(scr + (kind ? 0x15C : 0x190)) & (kind ? 2u : 1u) : 1u;
    if (!base || !prog || type != prog + (kind ? 0xCB1AD0ull : 0xB44CE8ull) || mechown::R4(prog + 0xF8) != 0x009D2547u) why = "another build";
    else if (!scr || (state & 0x38) != 8) why = "not needed";
    else if (effect) why = "the game does it itself";
    else {
        const bool saved = c[1] && vicat::SnapRead(save, c[1], sizeof(save));
        const std::uint64_t a[1] = {scr};
        t_wardBusy = true;
        if (!mechown::Call(mechown::Turn{base, ts[0]}, prog, kind ? 0x725ED3u : 0x697F10u, 1, a)) why = "FAILED";
        t_wardBusy = false;
        if (saved) vicat::SnapWrite(c[1], save, sizeof(save));
    }
    char b[120];
    std::snprintf(b, sizeof(b), "trainer: shops own: show step: %s (scene was %X)", why ? why : "run", state);
    shvi::api()->log(b);
}
#include "trainer_studio.inc"
void (*g_skyOrig)() = nullptr;
void MechLight(float* v, unsigned char* base) {
    constexpr int kVars = 1230;
    static float before[kVars];
    static bool have = false;
    static unsigned long long took = 0, up = 0;
    static bool said = false;
    static float mix = 0.0f;
    const unsigned long long now = GetTickCount64();
    const int shop = wardhook::soUp.load(std::memory_order_relaxed);
    const bool menu = wardhook::menuUp.load(std::memory_order_relaxed) != 0 || shop == 2;
    if (!menu && !shop && !wardhook::mechHoldSince.load(std::memory_order_relaxed)) {
        up = 0, said = false, mix = 0.0f;
        if (now - took > 1000) took = now, std::memcpy(before, v, sizeof(before)), have = true;
        return;
    }
    if (!menu || !have) return;
    if (!up) up = now;
    const float h = skyhook::hour.load(std::memory_order_relaxed);
    if (!said && now > up + 1500) {
        said = true;
        char b[420];
        int n = std::snprintf(b, sizeof(b), "trainer: %s light: %.1f h, look %d x %.2f, exposure %.2f %.2f (%.2f..%.2f), before %.2f %.2f (%.2f..%.2f); changed:", shop ? "shop" : "mechanic", h,
                              *reinterpret_cast<int*>(base + 0x0AB4BB04u), *reinterpret_cast<float*>(base + 0x0AB4BB08u), v[794], v[795], v[796], v[797], before[794], before[795], before[796], before[797]);
        for (int i = 0; i < kVars && n > 0 && n < 390; ++i) if (std::fabs(v[i] - before[i]) > 0.02f + 0.1f * std::fabs(before[i])) n += std::snprintf(b + n, sizeof(b) - static_cast<std::size_t>(n), " %d", i);
        shvi::api()->log(b);
    }
    mix = std::min(1.0f, mix + 0.04f);
    const auto back = [&](int from, int to) { for (int i = from; i <= to; ++i) if (std::isfinite(before[i])) v[i] += (before[i] - v[i]) * mix; };
    back(753, 797), back(805, 813);
    for (int i : {5, 75, 76, 286, 391, 648, 699, 700, 701, 1075, 1097, 1098, 1100, 1101, 1136, 1137, 1139, 1141}) back(i, i);
    if (!shop) v[795] += skyhook::mechAdd.load(std::memory_order_relaxed) * mix;
}
void (*g_rainOrig)(unsigned char*) = nullptr;
volatile float* g_rainSpeed = nullptr;
volatile float* g_rainPace = nullptr;
void RainDraw(unsigned char* job) {
    static LARGE_INTEGER last{}, freq{};
    const bool on = skyhook::rainUntil.load(std::memory_order_relaxed) > GetTickCount64();
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq), last = t;
    const float real = static_cast<float>(static_cast<double>(t.QuadPart - last.QuadPart) / static_cast<double>(freq.QuadPart));
    last = t;
    *g_rainSpeed = on ? 1.0f : 0.0f;
    if (float* dt = reinterpret_cast<float*>(job + 0xEB0); on && !(*dt > 0.0001f)) *dt = real > 0.05f ? 0.05f : real > 0.0f ? real : 0.0f;
    const float pace = *g_rainPace;
    const bool fall = !(pace > 0.0001f) && (on || skyhook::liveUntil.load(std::memory_order_relaxed) > GetTickCount64());
    if (fall) *g_rainPace = 1.0f;
    g_rainOrig(job);
    if (fall && *g_rainPace == 1.0f) *g_rainPace = pace;
}
bool RainHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kDraw[7] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20}, kTime[8] = {0xC5, 0xFA, 0x10, 0x86, 0xB0, 0x0E, 0x00, 0x00}, kZero[9] = {0xC5, 0xF8, 0x57, 0xC0, 0xE9, 0x71, 0xFE, 0xFF, 0xFF},
                                   kBack[9] = {0xC5, 0xFA, 0x11, 0x84, 0x24, 0xC0, 0x00, 0x00, 0x00}, kPace[8] = {0xC5, 0xFA, 0x10, 0x3D, 0xC4, 0x73, 0xCC, 0x08};
    if (size < 0x011A9500u || std::memcmp(base + 0x011A8B30u, kDraw, 7) || std::memcmp(base + 0x011A8BA6u, kTime, 8) || std::memcmp(base + 0x011A9401u, kZero, 9) || std::memcmp(base + 0x011A927Bu, kBack, 9) || std::memcmp(base + 0x011A8C10u, kPace, 8)) return false;
    g_rainPace = reinterpret_cast<volatile float*>(base + 0x09E6FFDCu);
    unsigned char* cave = nullptr;
    for (unsigned long long off = (size + 0xFFFF) & ~0xFFFFull; off < 0x60000000ull && !cave; off += 0x10000)
        cave = static_cast<unsigned char*>(VirtualAlloc(base + off, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!cave) return false;
    unsigned char c[13] = {0xC5, 0xFA, 0x10, 0x05, 0x38, 0, 0, 0, 0xE9};
    int r = static_cast<int>(base + 0x011A927Bu - (cave + 13));
    std::memcpy(c + 9, &r, 4), std::memcpy(cave, c, 13);
    FlushInstructionCache(GetCurrentProcess(), cave, 13);
    g_rainSpeed = reinterpret_cast<volatile float*>(cave + 0x40), *g_rainSpeed = 0.0f;
    if (MH_CreateHook(base + 0x011A8B30u, reinterpret_cast<void*>(&RainDraw), reinterpret_cast<void**>(&g_rainOrig)) != MH_OK) return false;
    unsigned char* site = base + 0x011A9400u;
    DWORD old = 0;
    if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    unsigned char q[8];
    std::memcpy(q, site, 8), q[1] = 0xE9, r = static_cast<int>(cave - (site + 6)), std::memcpy(q + 2, &r, 4);
    long long v;
    std::memcpy(&v, q, 8);
    InterlockedExchange64(reinterpret_cast<volatile long long*>(site), v);
    VirtualProtect(site, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 8);
    return vyhook::On(base + 0x011A8B30u) == MH_OK;
}
bool (*g_studioAskOrig)(int) = nullptr;
unsigned char* g_studioAskBase = nullptr;
bool StudioOpenAsk(int state) {
    if (state == 2) {
        const auto from = static_cast<unsigned long long>(reinterpret_cast<unsigned char*>(_ReturnAddress()) - g_studioAskBase);
        if (from == 0x00E5F8D0u || from == 0x00321C9Du || from == 0x019A9A0Eu || from == 0x04F7B5D5u || from == 0x03AE41D4u) {
            const unsigned long long now = GetTickCount64();
            if (skyhook::liveUntil.load(std::memory_order_relaxed) > now || (from == 0x00E5F8D0u && skyhook::rainUntil.load(std::memory_order_relaxed) > now)) return false;
        }
    }
    return state == 2;
}
bool LiveHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kAsk[7] = {0x83, 0xF9, 0x02, 0x0F, 0x94, 0xC0, 0xC3}, kPeople[12] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8A, 0x05, 0x6C, 0x4C, 0xC7, 0x07};
    if (size < 0x04F7B700u || std::memcmp(base + 0x04EEC1E0u, kAsk, 7) || std::memcmp(base + 0x023619A0u, kPeople, 12)) return false;
    for (const unsigned at : {0x00E5F8CBu, 0x00321C98u, 0x019A9A09u, 0x04F7B5D0u, 0x03AE41CFu}) {
        int r = 0;
        std::memcpy(&r, base + at + 1, 4);
        if (base[at] != 0xE8 || at + 5 + r != 0x04EEC1E0u) return false;
    }
    g_studioAskBase = base;
    if (MH_CreateHook(base + 0x04EEC1E0u, reinterpret_cast<void*>(&StudioOpenAsk), reinterpret_cast<void**>(&g_studioAskOrig)) != MH_OK || vyhook::On(base + 0x04EEC1E0u) != MH_OK) return false;
    skyhook::peopleForStudio = reinterpret_cast<void (*)(bool)>(base + 0x023619A0u);
    return true;
}
void (*g_pictureOrig)(float*) = nullptr;
void PictureCam(float* f) {
    float kept[12];
    const bool turned = bodycam::g_any.load(std::memory_order_relaxed) && f && bodycam::Picture(f, kept);
    g_pictureOrig(f);
    if (turned) std::memcpy(f, kept, sizeof(kept));
}
bool PictureHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kHead[9] = {0x56, 0x57, 0x48, 0x81, 0xEC, 0xF8, 0, 0, 0}, kCall[8] = {0x48, 0x8D, 0x8C, 0x24, 0xD0, 0x01, 0, 0};
    if (size < 0x099FF000u || std::memcmp(base + 0x00F51CB0u, kHead, 9) || std::memcmp(base + 0x00C6CB18u, kCall, 8)) return false;
    bodycam::g_base = base;
    unsigned char* cave = nullptr;
    for (unsigned long long off = (size + 0xFFFF) & ~0xFFFFull; off < 0x60000000ull && !cave; off += 0x10000)
        cave = static_cast<unsigned char*>(VirtualAlloc(base + off, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!cave) return false;
    static constexpr unsigned char kIn[8] = {0x5F, 0x5E, 0xFF, 0x25, 0, 0, 0, 0}, kGo[6] = {0xFF, 0x25, 0, 0, 0, 0};
    void* to = reinterpret_cast<void*>(&PictureCam);
    std::memcpy(cave, kIn, 8), std::memcpy(cave + 8, &to, 8);
    to = base + 0x00F51CB9u;
    std::memcpy(cave + 0x20, kHead, 9), std::memcpy(cave + 0x29, kGo, 6), std::memcpy(cave + 0x2F, &to, 8);
    FlushInstructionCache(GetCurrentProcess(), cave, 0x40);
    g_pictureOrig = reinterpret_cast<void (*)(float*)>(cave + 0x20);
    unsigned char *site = base + 0x00F51CB0u, q[8];
    DWORD was = 0;
    if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &was)) return false;
    const int r = static_cast<int>(cave - (site + 7));
    std::memcpy(q, site, 8), q[2] = 0xE9, std::memcpy(q + 3, &r, 4);
    long long v;
    std::memcpy(&v, q, 8);
    InterlockedExchange64(reinterpret_cast<volatile long long*>(site), v);
    VirtualProtect(site, 8, was, &was);
    FlushInstructionCache(GetCurrentProcess(), site, 8);
    return true;
}
void SkyFrame() {
    g_skyOrig();
    if (unsigned char* at = trainer::mny::Base()) MechLight(reinterpret_cast<float*>(at + 0x0AB48D40u), at);
    static bool level[3] = {};
    if (!skyhook::any.load(std::memory_order_acquire) && !level[0] && !level[1] && !level[2]) return;
    unsigned char* base = trainer::mny::Base();
    if (!base) return;
    float* v = reinterpret_cast<float*>(base + 0x0AB48D40u);
    for (std::size_t i = 0; i < std::size(skyhook::kVar); ++i) {
        const std::uint64_t w = skyhook::want[i].load(std::memory_order_relaxed);
        if (!(w >> 32)) continue;
        const std::uint32_t bits = static_cast<std::uint32_t>(w);
        float x; std::memcpy(&x, &bits, 4);
        float& t = v[skyhook::kVar[i]];
        switch (w >> 32) {
            case skyhook::kSet: t = x; break;
            case skyhook::kTimes: t *= x; break;
            case skyhook::kLeast: if (t < x) t = x; break;
            default: break;
        }
    }
    const float up = skyhook::cloudUp.load(std::memory_order_relaxed), thick = skyhook::cloudThick.load(std::memory_order_relaxed);
    if (up != 0.0f || thick != 1.0f) {
        const float low = v[532] + up, deep = (v[533] - v[532]) * thick;
        v[532] = low, v[533] = low + deep;
    }
    static constexpr unsigned kLevel[3] = {0x0AB46408u, 0x0AB46410u, 0x0AB46414u};
    for (int i = 0; i < 3; ++i) {
        const float x = skyhook::level[i].load(std::memory_order_relaxed);
        if (x >= 0) *reinterpret_cast<float*>(base + kLevel[i]) = x, level[i] = true;
        else if (level[i]) *reinterpret_cast<float*>(base + kLevel[i]) = -0.01f, level[i] = false;
    }
}
void GunAsk(void* ctx) {
    static std::atomic<unsigned long long> asks0{0}, time0{0};
    {
        static std::atomic<long long> next{0};
        static const long long step = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart / 2500; }();
        LARGE_INTEGER q; QueryPerformanceCounter(&q);
        long long n = next.load(std::memory_order_relaxed);
        if (q.QuadPart < n || !next.compare_exchange_strong(n, q.QuadPart + step)) return;
    }
    const std::vector<unsigned long long> ts = vicat::StackThreads();
    unsigned root = 0, fl = 0;
    wardhook::gunLooks.fetch_add(1, std::memory_order_relaxed);
    if (ts.size() != 1) { (ts.empty() ? wardhook::gunNone : wardhook::gunMany).fetch_add(1, std::memory_order_relaxed); return; }
    vicat::ThreadCheck(ts[0], &root);
    wardhook::gunLast.store(root, std::memory_order_relaxed);
    if (root != 0x5B5EEFFEu) return;
    const unsigned long long obj = wardhook::gunObj.exchange(0), prog = wardhook::gunProg.load();
    if (!obj) return;
    unsigned long long head = 0, c[2] = {}, size = 0;
    std::uint64_t save[64] = {};
    unsigned char thrWas = 0, thrNow = 0;
    unsigned char* base = vicat::TitleBase(&size);
    if (!base || !prog || !vicat::SnapRead(&head, obj, 8) || head != wardhook::gunType.load() || !vicat::SnapRead(&fl, obj + 0x20, 4)) { wardhook::gunDone.store(-2); return; }
    if (wardhook::gunTabs.exchange(false)) {
        unsigned long long view = 0, vh = 0; unsigned char m182 = 0, m184 = 0;
        if (!(fl & 4) || (fl & 2) || !vicat::SnapRead(&view, obj + 0xC0, 8) || !vicat::Plausible(view) || !vicat::SnapRead(&vh, view, 8) || !vicat::Plausible(vh) ||
            !vicat::SnapRead(&m182, view + 0x182, 1) || !vicat::SnapRead(&m184, view + 0x184, 1) || m182 != 1 || m184 != 1 ||
            !vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !c[1] || !vicat::SnapRead(save, c[1], sizeof(save)) || !vicat::SnapRead(&thrWas, ts[0] + 0x10, 1)) {
            shvi::api()->log("trainer: gun screen: items tab not switched on (the wheel's data was not as expected)"); return;
        }
        int done = 0;
        for (const std::uint32_t at : {0x51F79Du, 0x520104u}) {
            WardRef r{at, 0, prog};
            std::uint64_t in[4] = {view, 1}, out[4] = {};
            t_wardBusy = true;
            if (WardSehN(base, ts[0], &r, 2, in, out) > 0) ++done;
            t_wardBusy = false;
            vicat::SnapRead(&thrNow, ts[0] + 0x10, 1);
            vicat::SnapWrite(c[1], save, sizeof(save));
            if (thrNow == 2) vicat::SnapWrite(ts[0] + 0x10, &thrWas, 1);
        }
        char tb[90]; std::snprintf(tb, sizeof(tb), "trainer: gun screen: items tab switched on (%d of 2)", done); shvi::api()->log(tb);
        return;
    }
    const bool close = wardhook::gunClose.load();
    if (close ? !(fl & 4) || (fl & 2) : (fl & 5) != 0) { wardhook::gunDone.store(-3); return; }
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !c[1] || !vicat::SnapRead(save, c[1], sizeof(save)) || !vicat::SnapRead(&thrWas, ts[0] + 0x10, 1)) { wardhook::gunDone.store(-4); return; }
    const std::uint32_t none[5] = {3, 0, 0, 0, 0};
    if (!close && !vicat::SnapWrite(obj + 0x118, none, sizeof(none))) { wardhook::gunDone.store(-5); return; }
    WardRef ref{close ? 0x05AE04u : 0x05AD52u, 0, prog};
    std::uint64_t a[4] = {obj}, ret[4] = {};
    t_wardBusy = true;
    const int rc = WardSehN(base, ts[0], &ref, 1, a, ret);
    t_wardBusy = false;
    vicat::SnapRead(&thrNow, ts[0] + 0x10, 1);
    vicat::SnapWrite(c[1], save, sizeof(save));
    if (rc > 0 && thrNow == 2) vicat::SnapWrite(ts[0] + 0x10, &thrWas, 1);
    vicat::SnapRead(&fl, obj + 0x20, 4);
    char b[220];
    LARGE_INTEGER qf; QueryPerformanceFrequency(&qf);
    const unsigned long long an = vicat::stackAsks.load(), tn = vicat::stackTime.load(), aw = asks0.exchange(an), tw = time0.exchange(tn);
    std::snprintf(b, sizeof(b), "trainer: gun screen: asked the game to %s it: call %d, thread %u, state %X (1 = asked, 4 = open, 2 = closing); stack searches since the last: %llu, %.1f ms", close ? "close" : "open", rc, thrNow, fl, an - aw, (tn - tw) * 1000.0 / qf.QuadPart);
    shvi::api()->log(b);
    wardhook::gunDone.store(rc > 0 && (close || (fl & 5)) ? 1 : -6);
}
void GunSort() {
    static std::atomic<std::uint32_t> last{0};
    static std::atomic_flag busy = ATOMIC_FLAG_INIT;
    static std::vector<std::array<unsigned char, 16>> order;
    static int said = 0;
    const std::uint32_t now = GetTickCount();
    if (last.exchange(now) == now || busy.test_and_set()) return;
    struct Done { std::atomic_flag& f; ~Done() { f.clear(); } } done{busy};
    const unsigned long long o = wardhook::gunList.load();
    unsigned long long head = 0, list = 0, own = 0, arr = 0, ent = 0, fre = 0;
    int slot = -1, n = 0, cnt = 0; unsigned al[5] = {}, el[5] = {};
    if (!o || !vicat::SnapRead(&head, o, 8) || head != wardhook::gunListType.load() || !vicat::SnapRead(&slot, o + 0x48, 4) || slot < 0 || slot > 3) return;
    if (!vicat::SnapRead(&list, o + 0x50, 8) || !vicat::Plausible(list) || !vicat::SnapRead(&own, o + 0x58, 8) || !vicat::Plausible(own)) return;
    if (!vicat::SnapRead(&n, list + 0x10, 4) || n < 3 || n > 256 || !vicat::SnapRead(&arr, list + 8, 8) || !vicat::Plausible(arr) || !vicat::SnapRead(al, arr, sizeof(al))) return;
    if (al[4] != 4 || al[2] < static_cast<unsigned>(n) || al[2] > 4096) return;
    if (!vicat::SnapRead(&ent, own + 0x10, 8) || !vicat::Plausible(ent) || !vicat::SnapRead(&cnt, own + 0x18, 4) || cnt < 1 || cnt > 4096 ||
        !vicat::SnapRead(&fre, own + 0x20, 8) || fre != 0xFFFFFFFFull || !vicat::SnapRead(el, ent, sizeof(el)) || el[4] != 0x28 || el[2] < static_cast<unsigned>(cnt)) return;
    std::vector<int> v(n);
    if (!vicat::SnapRead(v.data(), arr + 0x28, n * 4ull)) return;
    std::vector<int> s = v;
    std::sort(s.begin(), s.end());
    if (s.front() < -1 || s.back() >= cnt || std::adjacent_find(s.begin(), s.end()) != s.end()) return;
    if (order.size() > 4096) order.clear();
    std::vector<std::pair<int, int>> k;
    for (int i : s) {
        if (i < 0) { k.emplace_back(0x7FFFFFFF, i); continue; }
        std::array<unsigned char, 16> g{};
        if (!vicat::SnapRead(g.data(), ent + 0x28 + i * 0x28ull + 0x10, 16)) return;
        auto it = std::find(order.begin(), order.end(), g);
        if (it == order.end()) it = order.insert(order.end(), g);
        k.emplace_back(static_cast<int>(it - order.begin()), i);
    }
    std::sort(k.begin(), k.end());
    for (int i = 0; i < n; ++i) s[i] = k[i].second;
    if (s == v) return;
    int again = 0;
    if (!vicat::SnapRead(&again, list + 0x10, 4) || again != n) return;
    const bool ok = vicat::SnapWrite(arr + 0x28, s.data(), n * 4ull);
    if (said < 40) { ++said; char b[120]; std::snprintf(b, sizeof(b), "trainer: gun screen: slot %d: %d guns kept in their order (%s)", slot, n - (k.back().second < 0), ok ? "ok" : "not written"); shvi::api()->log(b); }
}
void GunWorn() {
    static std::uint32_t last = 0;
    static int said = 0;
    static const char* why = nullptr;
    const std::uint32_t now = GetTickCount();
    if (now - last < 15) return;
    last = now;
    const unsigned long long o = wardhook::gunWorn.load(), tMake = wardhook::gunWornT[0].load(), tData = wardhook::gunWornT[1].load(), tList = wardhook::gunWornT[2].load();
    unsigned long long h = 0, reg = 0, dict = 0, ent = 0, mk = 0, data = 0, list = 0;
    unsigned fl = 0, el[5] = {}, key = 0; int cnt = 0, kind = 9, mode = 9; unsigned char up = 0, car = 0;
    if (!o || !tMake || !tData || !tList || !vicat::SnapRead(&h, o, 8) || h != wardhook::gunType.load() || !vicat::SnapRead(&fl, o + 0x20, 4) || !(fl & 5) || (fl & 2)) return;
    auto no = [&](const char* w) { if (w != why && said < 20) { why = w, ++said; char b[120]; std::snprintf(b, sizeof(b), "trainer: gun screen: worn things not on the items page (%s)", w); shvi::api()->log(b); } };
    if (!vicat::SnapRead(&kind, o + 0x118, 4) || kind != 3) return;
    if (!vicat::SnapRead(&reg, o + 0xE0, 8) || !vicat::Plausible(reg) || !vicat::SnapRead(&dict, reg + 8, 8) || !vicat::Plausible(dict)) return;
    if (!vicat::SnapRead(&ent, dict + 0x10, 8) || !vicat::Plausible(ent) || !vicat::SnapRead(&cnt, dict + 0x18, 4) || cnt < 1 || cnt > 64 ||
        !vicat::SnapRead(el, ent, sizeof(el)) || el[4] != 0x18 || el[2] < static_cast<unsigned>(cnt)) return no("the table is not as expected");
    for (int i = 0; i < cnt && !data; ++i) {
        if (!vicat::SnapRead(&mk, ent + 0x28 + i * 0x18ull + 0x10, 8) || !vicat::Plausible(mk) || !vicat::SnapRead(&h, mk, 8) || h != tMake ||
            !vicat::SnapRead(&key, mk + 8, 4) || key != 0xE88B2E48u) continue;
        if (!vicat::SnapRead(&data, mk + 0x18, 8) || !vicat::Plausible(data)) return;
    }
    if (!data) return no("its data is not in the table");
    if (!vicat::SnapRead(&h, data, 8) || h != tData) return no("its data has another type");
    if (!vicat::SnapRead(&up, data + 0x58, 1) || up != 1 || !vicat::SnapRead(&car, data + 0x78, 1) || car != 1 || !vicat::SnapRead(&list, data + 0x68, 8) || !vicat::Plausible(list)) return;
    if (!vicat::SnapRead(&h, list, 8) || h != tList) return no("the list has another type");
    if (!vicat::SnapRead(&mode, list + 0x10, 4) || mode != 0) return;
    const int one = 1; const unsigned char yes = 1;
    const bool ok = vicat::SnapWrite(list + 0x10, &one, 4) && vicat::SnapWrite(data + 0x60, &yes, 1);
    if (said < 20) ++said, shvi::api()->log(ok ? "trainer: gun screen: the items page lists what you wear" : "trainer: gun screen: worn things: not written");
}
void WardTimer(void* ctx) {
    if (g_seAsk.load(std::memory_order_relaxed) && !t_wardBusy) SearchAsk(ctx);
    GunHold();
    if (wardhook::gunWorn.load(std::memory_order_relaxed) && !t_wardBusy) GunWorn();
    if (wardhook::gunList.load(std::memory_order_relaxed) && !t_wardBusy) GunSort();
    if (wardhook::gunObj.load(std::memory_order_relaxed) && !t_wardBusy) GunAsk(ctx);
    if (wardhook::shopFn.load(std::memory_order_relaxed) && !t_wardBusy) ShopAsk(ctx);
    if (wardhook::gsAsk.load(std::memory_order_relaxed) && !t_wardBusy) GsAsk(ctx);
    if (wardhook::mechObj.load(std::memory_order_relaxed) && !t_wardBusy) MechAsk(ctx);
    if (wardhook::askObj.load(std::memory_order_relaxed) && !t_wardBusy) WardAsk(ctx);
    if (wardhook::phAsk.load(std::memory_order_relaxed) && !t_wardBusy) StudioAsk(ctx);
    if (wardhook::ownAsk.load(std::memory_order_relaxed) && !t_wardBusy) OwnAsk(ctx);
    if (wardhook::moJob.load(std::memory_order_relaxed) && !t_wardBusy) mechown::Ask(ctx);
    if (wardhook::soShow.load(std::memory_order_relaxed) && !t_wardBusy) ShopShow(ctx);
    g_timerOrig(ctx);
    if (wardhook::makeList.load(std::memory_order_relaxed) && !t_wardBusy) TatStep(ctx);
    if (wardhook::gsRun.load(std::memory_order_relaxed) && !t_wardBusy) GsStep(ctx);
}
NativeFn g_collOrig = nullptr, g_itemOrig = nullptr;
std::mutex g_fakeMu;
int g_fakeHandle = -1;
std::atomic<unsigned> g_fakeServed{0};
std::vector<std::atomic<unsigned char>> g_servedIdx(30000);
unsigned g_fakeReal = 0;
std::vector<unsigned> g_fakeIds;
alignas(16) unsigned char g_fakeTpl[0x40];
struct WardCtx { std::uint64_t* args; std::uint64_t* ret; std::uint64_t argc; std::uint64_t rest[29]; };
bool FromWardrobeList() {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        for (int left = 6; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (h == 0x08D17348u && q[0] - code >= 0x5E9D90ull && q[0] - code < 0x5E9FF2ull) return true;
        }
    }
    return false;
}
NativeFn g_visOrig = nullptr;
std::atomic<unsigned long long> g_ownCode{0};
std::mutex g_ownMu;
struct OwnSpot { unsigned at, from; };
constexpr OwnSpot kOwn[1] = {{0x605BD8u, 0x605CF1u}};
constexpr unsigned char kOwnOld[4] = {0xb7, 0x8c, 0x68, 0x40}, kOwnNew[4] = {0x1a, 0x90, 0x8d, 0xe6};
bool OwnPatch(unsigned long long code) {
    std::lock_guard<std::mutex> lock(g_ownMu);
    if (g_ownCode.load()) return true;
    for (const OwnSpot& s : kOwn) {
        unsigned char a[4] = {}, b[4] = {};
        if (!vicat::SnapRead(a, code + s.at, 4) || !vicat::SnapRead(b, code + s.from, 4) || std::memcmp(a, kOwnOld, 4) || std::memcmp(b, kOwnNew, 4)) {
            shvi::api()->log("trainer: UNLOCKED WARDROBE patch: bytes differ, nothing changed");
            return false;
        }
    }
    for (const OwnSpot& s : kOwn) vicat::SnapRead(reinterpret_cast<void*>(code + s.at), reinterpret_cast<unsigned long long>(kOwnNew), 4);
    g_ownCode.store(code);
    shvi::api()->log("trainer: UNLOCKED WARDROBE patch: owned on (light)");
    return true;
}
struct WaitSpot { unsigned at; unsigned char was[6], now[6]; };
constexpr WaitSpot kWait[3] = {{0x5A875u, {0xf6, 0xc2, 0x3d, 0x33, 0xa7, 0xb6}, {0xf6, 0xc2, 0x65, 0xc6, 0xa7, 0xb6}},
                               {0x5E9E73u, {0xf6, 0xc2, 0x55, 0xf1, 0xa7, 0xb6}, {0xf6, 0xc2, 0x59, 0xb5, 0xa7, 0xb6}},
                               {0x6B1BE7u, {0xf6, 0xc2, 0x55, 0xf1, 0xa7, 0xb6}, {0xf6, 0xc2, 0x59, 0xb5, 0xa7, 0xb6}}};
constexpr WaitSpot kCamSpot[4] = {{0x58203u, {0xf6, 0xc2, 0x14, 0x63, 0x45, 0xc1}, {0xf6, 0xc2, 0x52, 0xe9, 0xaa, 0xeb}},
                              {0x57E89u, {0xf6, 0xc2, 0xc1, 0x0e, 0x37, 0x91}, {0xf6, 0xc2, 0x30, 0x28, 0x64, 0x91}},
                              {0x5802Bu, {0xf6, 0xc2, 0xa2, 0xfa, 0x14, 0xd3}, {0xf6, 0xc2, 0xa7, 0x54, 0xbf, 0x14}},
                              {0x57F0Bu, {0xf6, 0xc2, 0x3e, 0x62, 0xca, 0x59}, {0xf6, 0xc2, 0xcf, 0xcd, 0xe2, 0x71}}};
bool g_camSpots = false;
std::atomic<unsigned long long> g_waitCode{0};
unsigned g_waitPts = 3500;
void WaitBytes(const WaitSpot& s, unsigned char out[6]) {
    std::memcpy(out, s.now, 6);
    if (&s == &kWait[0]) return;
    const unsigned e = mechown::Operand(g_waitPts);
    std::memcpy(out + 2, &e, 4);
}
bool WaitPace(int points) {
    std::lock_guard<std::mutex> lock(g_ownMu);
    const unsigned long long code = g_waitCode.load();
    if (!code || points < 400 || points > 20000) return false;
    if (static_cast<unsigned>(points) == g_waitPts) return true;
    unsigned char a[6] = {}, w[6] = {};
    for (int i = 1; i < 3; ++i) { WaitBytes(kWait[i], w); if (!vicat::SnapRead(a, code + kWait[i].at, 6) || std::memcmp(a, w, 6)) return false; }
    g_waitPts = static_cast<unsigned>(points);
    const unsigned e = mechown::Operand(g_waitPts);
    for (int i = 1; i < 3; ++i) vicat::SnapWrite(code + kWait[i].at + 2, &e, 4);
    return true;
}
bool WaitPatch(unsigned long long prog) {
    std::lock_guard<std::mutex> lock(g_ownMu);
    if (g_waitCode.load()) return true;
    unsigned h = 0;
    unsigned long long code = 0;
    bool ok = prog && vicat::SnapRead(&h, prog + 0x10, 4) && h == 0x08D17348u && vicat::SnapRead(&code, prog + 0xE8, 8) && code;
    for (const WaitSpot& s : kWait) {
        unsigned char a[6] = {};
        ok = ok && vicat::SnapRead(a, code + s.at, 6) && !std::memcmp(a, s.was, 6);
    }
    if (ok) {
        g_waitCode.store(code), g_waitPts = 3500;
        for (const WaitSpot& s : kWait) ok = vicat::SnapWrite(code + s.at, s.now, 6) && ok;
        g_camSpots = true;
        for (const WaitSpot& s : kCamSpot) { unsigned char a[6] = {}; g_camSpots = g_camSpots && vicat::SnapRead(a, code + s.at, 6) && !std::memcmp(a, s.was, 6); }
        if (g_camSpots) for (const WaitSpot& s : kCamSpot) vicat::SnapWrite(code + s.at, s.now, 6);
        shvi::api()->log(g_camSpots ? "trainer: wardrobe camera: gloves on the hand, our tabs on the whole body" : "trainer: wardrobe camera: the script differs, not changed");
    }
    shvi::api()->log(ok ? "trainer: screen wait: 60 s to load instead of 7, 9 times the work per frame" : "trainer: screen wait: the script differs, not changed");
    return ok;
}
void KeepOutfits() {
    static unsigned long long next = 0, at = 0;
    static int said = 0;
    static constexpr unsigned char kHead[10] = {0xd6, 0x96, 0xaa, 0x49, 0xa7, 0xb6, 0xb7, 0x8c, 0xb8, 0x65};
    const unsigned long long now = GetTickCount64();
    if (now < next) return;
    next = now + 3000;
    unsigned char a[10] = {}, r[4] = {};
    if (at && vicat::QuietRead(a, at + 0x606EBDu, 10) && !std::memcmp(a, kHead, 6) && !std::memcmp(a + 6, kOwnNew, 4)) return;
    at = 0;
    const unsigned long long prog = MechProgram(0x08D17348u);
    unsigned long long code = 0;
    unsigned len = 0;
    if (!prog || !vicat::QuietRead(&code, prog + 0xE8, 8) || !vicat::Plausible(code) || !vicat::QuietRead(&len, prog + 0xF8, 4)) return;
    const bool known = len == 0x9D2547u && vicat::QuietRead(a, code + 0x606EBDu, 10) && !std::memcmp(a, kHead, 6) && vicat::QuietRead(r, code + 0x60707Au, 4) && !std::memcmp(r, kOwnNew, 4);
    const bool was = known && !std::memcmp(a + 6, kOwnNew, 4);
    const bool ok = was || (known && !std::memcmp(a + 6, kHead + 6, 4) && vicat::SnapWrite(code + 0x606EC3u, kOwnNew, 4));
    if (ok) at = code; else next = now + 60000;
    if (said < 6) ++said, shvi::api()->log(ok ? "trainer: saved outfits: kept as you saved them" : "trainer: saved outfits: the script differs, not changed");
}
void WaitRestore() {
    std::lock_guard<std::mutex> lock(g_ownMu);
    const unsigned long long code = g_waitCode.exchange(0);
    if (!code) return;
    for (const WaitSpot& s : kWait) {
        unsigned char a[6] = {}, w[6] = {};
        WaitBytes(s, w);
        if (vicat::SnapRead(a, code + s.at, 6) && !std::memcmp(a, w, 6)) vicat::SnapWrite(code + s.at, s.was, 6);
    }
    if (g_camSpots) for (const WaitSpot& s : kCamSpot) {
        unsigned char a[6] = {};
        if (vicat::SnapRead(a, code + s.at, 6) && !std::memcmp(a, s.now, 6)) vicat::SnapWrite(code + s.at, s.was, 6);
    }
    g_camSpots = false;
    shvi::api()->log("trainer: screen wait: the game's own again");
}
void OwnRestore() {
    if (g_waitCode.load(std::memory_order_relaxed) && !wardhook::shopScreen.load() && !wardhook::gunShop.load()) WaitRestore();
    std::lock_guard<std::mutex> lock(g_ownMu);
    const unsigned long long code = g_ownCode.load();
    if (!code) return;
    for (const OwnSpot& s : kOwn) {
        unsigned char a[4] = {};
        if (vicat::SnapRead(a, code + s.at, 4) && !std::memcmp(a, kOwnNew, 4))
            vicat::SnapRead(reinterpret_cast<void*>(code + s.at), reinterpret_cast<unsigned long long>(kOwnOld), 4);
    }
    g_ownCode.store(0);
    shvi::api()->log("trainer: UNLOCKED WARDROBE patch: off");
}
bool OwnFrames(unsigned lo, unsigned hi, unsigned long long* codeOut) {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        for (int left = 6; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (h == 0x08D17348u && q[0] - code >= lo && q[0] - code < hi) { if (codeOut) *codeOut = code; return true; }
        }
    }
    return false;
}
NativeFn g_curItemOrig = nullptr;
using ShopFillFn = void (*)(std::uint32_t, void**);
using ShopBitsFn = unsigned char* (*)(unsigned char*);
ShopFillFn g_vehFillOrig = nullptr, g_modFillOrig = nullptr;
ShopBitsFn g_shopBitsOrig = nullptr;
thread_local bool t_allShops = false;
std::atomic<std::uint32_t> g_goodItem{0};
std::atomic<unsigned long long> g_mechCode{0};
constexpr unsigned kMechAt = 0x279D2u;
constexpr unsigned char kMechOld[4] = {0xe8, 0x21, 0xe0, 0x5e}, kMechNew[4] = {0x1a, 0x90, 0x8d, 0xe6};
std::atomic<unsigned long long> g_mech2Code{0};
constexpr unsigned kMech2At = 0x63077Du;
constexpr unsigned char kMech2Old[4] = {0xf6, 0xc2, 0x10, 0xe3};
void MechPatch() {
    static std::mutex mu;
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, q[2] = {}, code = 0;
        unsigned hash = 0;
        unsigned char head[7] = {}, a[4] = {}, yes[4] = {};
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&hash, q[1] + 0x10, 4) || hash != 0xC3607FD5u ||
            !vicat::SnapRead(&code, q[1] + 0xE8, 8) || q[0] - code < 0x279CFull || q[0] - code >= 0x27B0Bull)
            continue;
        std::lock_guard<std::mutex> lock(mu);
        static constexpr unsigned char kHead[7] = {0x37, 0xab, 0x51, 0xe8, 0x21, 0xe0, 0x5e};
        if (!vicat::SnapRead(head, code + 0x279CFu, 7) || std::memcmp(head, kHead, 7) || !vicat::SnapRead(a, code + 0x27A09u, 2) || a[0] != 0x8d || a[1] != 0xe6) {
            if (vicat::SnapRead(a, code + kMechAt, 4) && !std::memcmp(a, kMechNew, 4)) return;
            shvi::api()->log("trainer: any mechanic: bytes differ, nothing changed");
            mechhook::on.store(false);
            return;
        }
        std::memcpy(yes, kMechNew, 4);
        vicat::SnapRead(reinterpret_cast<void*>(code + kMechAt), reinterpret_cast<unsigned long long>(yes), 4);
        g_mechCode.store(code);
        mechhook::patched.store(1);
        shvi::api()->log("trainer: any mechanic: on, the shop check now says yes");
        return;
    }
}
void MechOff() {
    const unsigned long long code = g_mechCode.exchange(0);
    unsigned char a[4] = {}, old[4];
    std::memcpy(old, kMechOld, 4);
    if (code && vicat::SnapRead(a, code + kMechAt, 4) && !std::memcmp(a, kMechNew, 4))
        vicat::SnapRead(reinterpret_cast<void*>(code + kMechAt), reinterpret_cast<unsigned long long>(old), 4);
    const unsigned long long code2 = g_mech2Code.exchange(0);
    std::memcpy(old, kMech2Old, 4);
    if (code2 && vicat::SnapRead(a, code2 + kMech2At, 4) && !std::memcmp(a, kMechNew, 4))
        vicat::SnapRead(reinterpret_cast<void*>(code2 + kMech2At), reinterpret_cast<unsigned long long>(old), 4);
    mechhook::patched.store(0);
    shvi::api()->log("trainer: any mechanic: off");
}
std::atomic<unsigned long long> g_pnsCode{0};
constexpr unsigned kPnsAt[2] = {0x61ED5u, 0x62196u};
constexpr unsigned char kPnsNew[2][6] = {{0x2c, 0x95, 0x48, 0x5e, 0xa7, 0xb6}, {0x2c, 0x95, 0x28, 0x00, 0xa7, 0xb6}};
unsigned char g_pnsOld[2][6] = {};
std::mutex g_pnsMu;
void PnsPatch() {
    static std::atomic<unsigned long long> next{0};
    static std::atomic<bool> bad{false};
    const unsigned long long now = GetTickCount64();
    if (bad.load() || now < next.load()) return;
    next.store(now + 1500);
    unsigned long long code = 0;
    const unsigned long long prog = MechProgram(0xE47A9882u);
    if (!prog || !vicat::SnapRead(&code, prog + 0xE8, 8) || !code || !vicat::Plausible(code)) return;
    std::lock_guard<std::mutex> lock(g_pnsMu);
    unsigned char a[2][6] = {}, head[8] = {};
    if (!vicat::SnapRead(head, code + 0x61E0Fu, 8) || !vicat::SnapRead(a[0], code + kPnsAt[0], 6) || !vicat::SnapRead(a[1], code + kPnsAt[1], 6)) return;
    if (!std::memcmp(a[0], kPnsNew[0], 6) && !std::memcmp(a[1], kPnsNew[1], 6)) { g_pnsCode.store(code); return; }
    static constexpr unsigned char kHead[8] = {0xd6, 0x96, 0xe0, 0xd4, 0xa7, 0xb6, 0x7a, 0x08}, kOld0[6] = {0x7a, 0x08, 0x38, 0xc1, 0x3d, 0xf1};
    if (std::memcmp(head, kHead, 8) || std::memcmp(a[0], kOld0, 6) || a[1][0] != 0x1f || a[1][1] != 0xcd) {
        bad.store(true);
        shvi::api()->log("trainer: pay 'n' spray: bytes differ, nothing changed");
        return;
    }
    std::memcpy(g_pnsOld, a, sizeof(a));
    unsigned char put[2][6];
    std::memcpy(put, kPnsNew, sizeof(put));
    for (int i = 1; i >= 0; --i) vicat::SnapRead(reinterpret_cast<void*>(code + kPnsAt[i]), reinterpret_cast<unsigned long long>(put[i]), 6);
    g_pnsCode.store(code);
    shvi::api()->log("trainer: pay 'n' spray: on, the shop doors take any vehicle");
}
void PnsOff() {
    std::lock_guard<std::mutex> lock(g_pnsMu);
    const unsigned long long code = g_pnsCode.exchange(0);
    unsigned char a[6] = {};
    if (code) for (int i = 0; i < 2; ++i)
        if (vicat::SnapRead(a, code + kPnsAt[i], 6) && !std::memcmp(a, kPnsNew[i], 6)) vicat::SnapRead(reinterpret_cast<void*>(code + kPnsAt[i]), reinterpret_cast<unsigned long long>(g_pnsOld[i]), 6);
    shvi::api()->log("trainer: pay 'n' spray: off");
}
NativeFn g_equipOrig = nullptr;
bool MechDoorAsks() {
    static constexpr struct { unsigned script, lo, hi; } kAt[] = {{0x48391B87u, 0x2FBAu, 0x3011u}, {0xE47A9882u, 0x61E0Fu, 0x6291Bu}, {0xE47A9882u, 0x9B14Cu, 0x9B3D0u}, {0x08D17348u, 0x63076Au, 0x630955u}};
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0, q[2] = {}, code = 0;
        unsigned h = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8) || !fr || fr < fb) continue;
        if (!vicat::SnapRead(q, fr, 16) || !q[1] || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8) || q[0] < code) continue;
        for (const auto& k : kAt) if (h == k.script && q[0] - code >= k.lo && q[0] - code <= k.hi) return true;
    }
    return false;
}
void MechEquip(void* ctx) {
    g_equipOrig(ctx);
    if (!mechhook::on.load(std::memory_order_relaxed) && !mechhook::pns.load(std::memory_order_relaxed)) return;
    unsigned long long c[2] = {}, a[3] = {};
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !vicat::SnapRead(a, c[0], 24) || static_cast<unsigned>(a[2]) != 0x8C570222u || !c[1]) return;
    static std::atomic<unsigned> seen{0};
    const unsigned was = static_cast<unsigned>(*reinterpret_cast<unsigned long long*>(c[1]));
    if (!was || was == 0xFFFFFFFFu || !MechDoorAsks()) return;
    if (was && was != 0xFFFFFFFFu && seen.exchange(was) != was) {
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: any mechanic: tracker %08X hidden from the shop", was);
        shvi::api()->log(b);
    }
    const std::uint64_t none = 0;
    if (was != 0xFFFFFFFFu) vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(&none), 8);
}
NativeFn g_starsOrig = nullptr, g_crimesOrig = nullptr;
bool MechLawAsks() {
    static constexpr struct { unsigned script, lo, hi; bool door; } kAt[] = {{0xE47A9882u, 0x43627u, 0x438FBu, true}, {0xC3607FD5u, 0x1F4EFu, 0x1F78Cu, false}};
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0, q[2] = {}, code = 0;
        unsigned h = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8) || !fr || fr < fb) continue;
        if (!vicat::SnapRead(q, fr, 16) || !q[1] || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8) || q[0] < code) continue;
        for (const auto& k : kAt)
            if (h == k.script && q[0] - code >= k.lo && q[0] - code <= k.hi && (k.door || mechhook::byCar.load(std::memory_order_relaxed))) return true;
    }
    return false;
}
void MechLawNo(void* ctx, const char* what) {
    if (!mechhook::on.load(std::memory_order_relaxed) && !mechhook::pns.load(std::memory_order_relaxed)) return;
    unsigned long long c[2] = {}, v = 0;
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !c[1] || !vicat::SnapRead(&v, c[1], 8) || static_cast<int>(v) <= 0 || !MechLawAsks()) return;
    const std::uint64_t none = 0;
    vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(&none), 8);
    static std::atomic<unsigned long long> next{0};
    const unsigned long long now = GetTickCount64();
    if (now < next.load()) return;
    next.store(now + 20000);
    char b[96];
    std::snprintf(b, sizeof(b), "trainer: any mechanic: %s (%d) hidden from the shop", what, static_cast<int>(v));
    shvi::api()->log(b);
}
void MechStars(void* ctx) { g_starsOrig(ctx); MechLawNo(ctx, "stars"); }
void MechCrimes(void* ctx) { g_crimesOrig(ctx); MechLawNo(ctx, "crimes"); }
void MechCurItem(void* ctx) {
    g_curItemOrig(ctx);
    if (!t_wardBusy) MechRecord();
    if (mechhook::pns.load(std::memory_order_relaxed)) PnsPatch();
    if (!mechhook::on.load(std::memory_order_relaxed)) return;
    static std::atomic<std::uint32_t> last{0};
    const std::uint32_t now = GetTickCount();
    if (now - last.load() < 50) return;
    last.store(now);
    MechPatch();
}
unsigned char* MechBits(unsigned char* info) {
    static unsigned char all[8] = {0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0, 0};
    return t_allShops ? all : g_shopBitsOrig(info);
}
int ShopList(void* arr, int* out) {
    int n = 0, step = 0;
    if (!arr || !vicat::SnapRead(&n, reinterpret_cast<unsigned long long>(arr) + 8, 4) || !vicat::SnapRead(&step, reinterpret_cast<unsigned long long>(arr) + 0x10, 4) || step != 4 || n < 0 || n > 44) return -1;
    return vicat::SnapRead(out, reinterpret_cast<unsigned long long>(arr) + 0x28, n * 4ull) ? n : -1;
}
void MechWiden(std::uint32_t item, void** arr) {
    int own[44] = {}, all[44] = {}, n = *arr ? ShopList(*arr, own) : 0;
    if (n < 0) return;
    t_allShops = true;
    g_vehFillOrig(item, arr);
    t_allShops = false;
    const int got = *arr ? ShopList(*arr, all) : 0;
    if (got != 44) return;
    int out[44], k = 0;
    for (int i = 0; i < n; ++i) out[k++] = own[i];
    for (int i = 0; i < got && k < 44; ++i)
        if (std::find(own, own + n, all[i]) == own + n) out[k++] = all[i];
    if (k == 44) vicat::SnapRead(static_cast<unsigned char*>(*arr) + 0x28, reinterpret_cast<unsigned long long>(out), sizeof(out));
}
void MechVehFill(std::uint32_t item, void** arr) {
    g_vehFillOrig(item, arr);
    if (!mechhook::on.load(std::memory_order_relaxed) || !arr) return;
    MechPatch();
    int own[44] = {};
    if (*arr && ShopList(*arr, own) > 0) g_goodItem.store(item);
    MechWiden(item, arr);
}
void MechModFill(std::uint32_t item, void** arr) {
    g_modFillOrig(item, arr);
    const std::uint32_t good = g_goodItem.load();
    if (!mechhook::on.load(std::memory_order_relaxed) || !arr || !good) return;
    int own[44] = {};
    if (*arr == nullptr || ShopList(*arr, own) == 0) MechWiden(good, arr);
}
void MechHooks(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kHead[7] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83}, kBits[8] = {0x48, 0x8d, 0x81, 0xb8, 0, 0, 0, 0xc3}, kNat[4] = {0x56, 0x57, 0x48, 0x83};
    bool ok = size > 0x04AACC40u && !std::memcmp(base + 0x04AACA30u, kHead, 7) && !std::memcmp(base + 0x04AACC20u, kHead, 7) &&
              !std::memcmp(base + 0x02A60F90u, kBits, 8) && !std::memcmp(base + 0x04A829C0u, kNat, 4) && !std::memcmp(base + 0x04A82780u, kNat, 4);
    const auto hook = [&](unsigned at, void* fn, void** orig) {
        if (ok) ok = MH_CreateHook(base + at, fn, orig) == MH_OK && vyhook::On(base + at) == MH_OK;
    };
    hook(0x02A60F90u, reinterpret_cast<void*>(&MechBits), reinterpret_cast<void**>(&g_shopBitsOrig));
    hook(0x04AACA30u, reinterpret_cast<void*>(&MechVehFill), reinterpret_cast<void**>(&g_vehFillOrig));
    hook(0x04AACC20u, reinterpret_cast<void*>(&MechModFill), reinterpret_cast<void**>(&g_modFillOrig));
    hook(0x04A829C0u, reinterpret_cast<void*>(&MechCurItem), reinterpret_cast<void**>(&g_curItemOrig));
    hook(0x04A82780u, reinterpret_cast<void*>(&MechEquip), reinterpret_cast<void**>(&g_equipOrig));
    {
        static constexpr unsigned char kStars[5] = {0x56, 0x48, 0x83, 0xec, 0x30}, kCrimes[6] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x38};
        const bool fits = size > 0x03E88620u && !std::memcmp(base + 0x03E885A0u, kStars, 5) && !std::memcmp(base + 0x03C0D3C0u, kCrimes, 6);
        const auto law = [&](unsigned at, void* fn, void** orig) { return MH_CreateHook(base + at, fn, orig) == MH_OK && vyhook::On(base + at) == MH_OK; };
        const bool a = fits && law(0x03E885A0u, reinterpret_cast<void*>(&MechStars), reinterpret_cast<void**>(&g_starsOrig));
        const bool b = fits && law(0x03C0D3C0u, reinterpret_cast<void*>(&MechCrimes), reinterpret_cast<void**>(&g_crimesOrig));
        shvi::api()->log(a && b ? "trainer: any mechanic, also when wanted: ok" : "trainer: any mechanic, also when wanted: FAILED");
    }
    mechhook::off = &MechOff;
    mechhook::pnsOff = &PnsOff;
    wardhook::moveAnchors = &MechMoveAnchors;
    wardhook::undoAnchors = &MechUndoAnchors;
    mechhook::ready.store(ok ? 1 : 0);
    shvi::api()->log(ok ? "trainer: any mechanic hooks: ok" : "trainer: any mechanic hooks: FAILED");
}
NativeFn g_condOrig = nullptr;
void CondSettings(void* ctx) {
    g_condOrig(ctx);
    condhook::calls.fetch_add(1);
    const std::uint32_t until = condhook::armUntil.load(), now = GetTickCount();
    if (!until || static_cast<std::int32_t>(until - now) <= 0) return;
    static std::atomic<std::uint32_t> last{0};
    if (last.exchange(now) == now) return;
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        for (int left = 4; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[3] = {}, code = 0, self = 0;
            unsigned hash = 0;
            if (!vicat::SnapRead(q, fr, 24) || !vicat::SnapRead(&hash, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (hash != 0x17CA1D94u) continue;
            const unsigned long long at = q[0] - code;
            const bool mine = (at >= 0x1F9369 && at < 0x1F97DD) || (at >= 0x22454C && at < 0x2249C0) || (at >= 0x255C96 && at < 0x256D04) || (at >= 0x263EC7 && at < 0x264F35);
            if (!mine || !vicat::SnapRead(&self, q[2], 8) || !vicat::Plausible(self)) continue;
            for (auto& o : condhook::obj) {
                std::uint64_t none = 0;
                if (o.load() == self) return;
                if (o.compare_exchange_strong(none, self)) return;
            }
        }
    }
}
std::atomic<const std::vector<unsigned>*> g_wardIds{nullptr};
std::atomic<unsigned> g_visForced{0}, g_tunForced{0};
bool WardIdLive(unsigned id) {
    if (wardtabs::ShopItem(id)) return true;
    if (wardhook::unlockOn.load(std::memory_order_relaxed) < 0 || GetTickCount() >= wardhook::unlockUntil.load(std::memory_order_relaxed)) return false;
    if (const auto* pk = wardhook::packIds.load(std::memory_order_acquire); pk && std::binary_search(pk->begin(), pk->end(), id)) return true;
    const auto* v = g_wardIds.load(std::memory_order_acquire);
    return v && std::binary_search(v->begin(), v->end(), id);
}
#include "trainer_wardworn.inc"
void WardVisible(void* ctx) {
    GunHold();
    unsigned long long vc[2] = {}, va = 0;
    const bool vok = vicat::SnapRead(vc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(&va, vc[0], 8);
    g_visOrig(ctx);
    if (vok && MechLockOpen(static_cast<unsigned>(va))) {
        const std::uint64_t yes = 1;
        vicat::SnapWrite(vc[1], &yes, 8);
        return;
    }
    if (vok && WardIdLive(static_cast<unsigned>(va))) {
        unsigned vr = 0;
        if (vicat::SnapRead(&vr, vc[1], 4) && !(vr & 0xFF)) {
            const std::uint64_t yes = 1;
            vicat::SnapRead(reinterpret_cast<void*>(vc[1]), reinterpret_cast<unsigned long long>(&yes), 8);
            g_visForced.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    if (!g_ownCode.load(std::memory_order_relaxed)) return;
    unsigned long long c[2] = {};
    unsigned r = 0;
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !vicat::SnapRead(&r, c[1], 4) || (r & 0xFF)) return;
    static std::atomic<unsigned long long> known{0};
    static std::atomic<std::uint32_t> searched{0};
    const auto asks = [](unsigned long long th) {
        unsigned long long fr = 0, q[2] = {}, code = 0;
        unsigned h = 0;
        return th && vicat::SnapRead(&fr, th + 0x48, 8) && vicat::SnapRead(q, fr, 16) && vicat::SnapRead(&h, q[1] + 0x10, 4) &&
               h == 0x08D17348u && vicat::SnapRead(&code, q[1] + 0xE8, 8) && q[0] - code >= 0x519B6Cull && q[0] - code < 0x519B86ull;
    };
    const auto inRow = [](unsigned long long th) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, th + 0x48, 8) || !vicat::SnapRead(&fb, th + 0x40, 8)) return false;
        for (int left = 6; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) return false;
            if (h == 0x08D17348u && q[0] - code >= 0x62448Dull && q[0] - code < 0x6245CCull) return true;
        }
        return false;
    };
    if (!asks(known.load())) {
        const std::uint32_t nowMs = GetTickCount(), was = searched.load();
        if (was && nowMs - was < 250) return;
        searched.store(nowMs);
        for (unsigned long long th : vicat::StackThreads()) if (asks(th)) { known.store(th); break; }
        if (!asks(known.load())) return;
    }
    if (!inRow(known.load())) return;
    const std::uint64_t yes = 1;
    vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(&yes), 8);
}
struct WardChk { const char* name; std::uint32_t rva; NativeFn orig; };
WardChk g_chk[7] = {{"known", 0x03E8E030u}, {"tunable", 0x04C17EA0u}, {"kit", 0x03E83CF0u}, {"outfit", 0x03E83D50u},
                    {"filter", 0x03E8E090u}, {"category", 0x03E862D0u}, {"props", 0x03E86390u}};
struct WardRow { int ans[7] = {-1, -1, -1, -1, -1, -1, -1}; unsigned cat = 0; int seen = 0; };
std::mutex g_chkMu;
std::unordered_map<unsigned, WardRow> g_chkRows;
std::vector<unsigned> g_chkIds;
std::atomic<std::uint32_t> g_chkUntil{0};
constexpr bool kItemWatch = false;
thread_local unsigned t_chkId = 0;
unsigned char ShopKindOf(unsigned id);
std::atomic<unsigned> g_gateAsk[7][43] = {}, g_gateNo[7][43] = {};
thread_local unsigned t_shopKit = 0;
std::atomic<unsigned> g_appOther{0}, g_appZero{0}, g_appWorn{0}, g_appLeft{0};
template <int N> bool ShopGate(void* ctx) {
    if (N != 1 && N != 2 && N != 4) return false;
    if (N == 2) t_shopKit = 0;
    if (!wardhook::shopScreen.load(std::memory_order_relaxed) && !wardhook::gunShop.load(std::memory_order_relaxed)) return false;
    unsigned long long c[2] = {}, a[2] = {};
    if (!vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) || !vicat::Plausible(c[1]) || !vicat::SnapRead(a, c[0], 16)) return false;
    const unsigned id = static_cast<unsigned>(N == 2 ? a[1] : a[0]);
    if (!wardtabs::ShopItem(id) && (N == 2 || !wardtabs::GunShopItem(id))) return false;
    g_chk[N].orig(ctx);
    unsigned r = 0;
    if (!vicat::SnapRead(&r, c[1], 4)) return true;
    const unsigned k = ShopKindOf(id) < 43 ? ShopKindOf(id) : 0;
    g_gateAsk[N][k].fetch_add(1, std::memory_order_relaxed);
    if (N == 2 && (r & 0xFF)) t_shopKit = id;
    if (r & 0xFF) return true;
    g_gateNo[N][k].fetch_add(1, std::memory_order_relaxed);
    if (N == 2) return true;
    const std::uint64_t yes = 1;
    vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(&yes), 8);
    return true;
}
void ShopGateLog() {
    if (const unsigned n = wardhook::makeupSkipped.exchange(0)) {
        char mb[120];
        std::snprintf(mb, sizeof(mb), "trainer: Jason makeup: %u automatic try-ons left out", n);
        shvi::api()->log(mb);
    }
    if (g_appOther.load() || g_appZero.load() || g_appWorn.load() || g_appLeft.load()) {
        char ab[200];
        std::snprintf(ab, sizeof(ab), "trainer: shop applied: kits found on the other character %u, plain kits answered %u, really equipped %u, no kits anywhere %u",
                      g_appOther.exchange(0), g_appZero.exchange(0), g_appWorn.exchange(0), g_appLeft.exchange(0));
        shvi::api()->log(ab);
    }
    static const char* const kN[7] = {"", "tunable", "kit", "", "stock", "", ""};
    for (int g : {1, 2, 4})
        for (int k = 0; k < 43; ++k) {
            const unsigned n = g_gateAsk[g][k].exchange(0), no = g_gateNo[g][k].exchange(0);
            if (!n) continue;
            char b[160];
            std::snprintf(b, sizeof(b), "trainer: shop gates: %s, kind %d: asked %u, game said no %u%s", kN[g], k, n, no, g == 2 ? " (left)" : " (answered yes)");
            shvi::api()->log(b);
        }
}
template <int N> void WardCheck(void* ctx) {
    if (ShopGate<N>(ctx)) return;
    unsigned long long c[2] = {}, a[2] = {};
    if (N == 1) {
        unsigned long long tc[2] = {}, ta = 0;
        unsigned tr = 0;
        const bool ok = vicat::SnapRead(tc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(&ta, tc[0], 8) && WardIdLive(static_cast<unsigned>(ta));
        g_chk[N].orig(ctx);
        if (ok && vicat::SnapRead(&tr, tc[1], 4) && !(tr & 0xFF)) {
            const std::uint64_t yes = 1;
            vicat::SnapRead(reinterpret_cast<void*>(tc[1]), reinterpret_cast<unsigned long long>(&yes), 8);
            g_tunForced.fetch_add(1, std::memory_order_relaxed);
        }
        if (GetTickCount() < g_chkUntil.load(std::memory_order_acquire) && t_chkId && tc[1] && vicat::SnapRead(&tr, tc[1], 4)) {
            std::lock_guard<std::mutex> l(g_chkMu);
            g_chkRows[t_chkId].ans[1] = (tr & 0xFF) != 0;
        }
        return;
    }
    const bool live = GetTickCount() < g_chkUntil.load(std::memory_order_acquire) && vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) &&
                      vicat::SnapRead(a, c[0], 16);
    g_chk[N].orig(ctx);
    if (N == 0) MechTileMarked(ctx);
    if (N == 6) KitPropsAnswer(ctx, g_chk[N].orig);
    if (!live) return;
    if (N == 0) {
        std::lock_guard<std::mutex> l(g_chkMu);
        t_chkId = std::binary_search(g_chkIds.begin(), g_chkIds.end(), static_cast<unsigned>(a[0])) ? static_cast<unsigned>(a[0]) : 0;
        if (t_chkId) ++g_chkRows[t_chkId].seen;
    }
    if (!t_chkId) return;
    unsigned r = 0;
    if (!vicat::SnapRead(&r, c[1], 4)) return;
    std::lock_guard<std::mutex> l(g_chkMu);
    WardRow& w = g_chkRows[t_chkId];
    w.ans[N] = N == 5 ? (r != 0) : ((r & 0xFF) != 0);
    if (N == 5) w.cat = r;
}
struct TraceNat { const char* name; std::uint32_t rva; int cells; };
#include "ward32_table.inc"
constexpr int kTraceN = static_cast<int>(sizeof(g_tn) / sizeof(g_tn[0]));
NativeFn g_tnOrig[kTraceN] = {};
std::atomic<int> g_tnHits[kTraceN] = {};
std::mutex g_trMu;
std::map<unsigned, std::string> g_infoDump;
std::unordered_map<unsigned, std::vector<std::pair<std::uint16_t, unsigned>>> g_trRows;
std::atomic<int> g_shopRecLeft{3000};
std::atomic<unsigned> g_shopRecGen{0};
bool ShopRecPlace(unsigned* h, unsigned long long* off) {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        unsigned long long q[2] = {}, code = 0;
        if (fr < fb || !vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) continue;
        *off = q[0] - code;
        return true;
    }
    return false;
}
void SetDump(const char* name, const unsigned long long* a, int n, const unsigned long long* ret) {
    static std::mutex mu;
    static unsigned gen = ~0u;
    static int left = 0;
    static FILE* f = nullptr;
    std::lock_guard<std::mutex> l(mu);
    if (gen != wardhook::shopRecGen.load()) {
        gen = wardhook::shopRecGen.load(), left = 400000;
        if (f) std::fclose(f), f = nullptr;
        char path[MAX_PATH] = {};
        HMODULE core = GetModuleHandleW(L"shvi_core.dll");
        if (core && GetModuleFileNameA(core, path, MAX_PATH)) {
            std::string pth = path;
            pth = pth.substr(0, pth.find_last_of(char(92)) + 1) + "setdump.txt";
            f = std::fopen(pth.c_str(), "w");
        }
    }
    if (!f || left <= 0) return;
    std::fprintf(f, "L %s", name);
    for (int i = 0; i < n && i < 5; ++i) std::fprintf(f, " %llX", a[i]);
    std::fprintf(f, " -> %llX %llX\n", ret[0], ret[1]);
    const unsigned long long at = ret[0];
    unsigned long long cnt = vicat::Plausible(at) ? (ret[1] & 0xFFFFFFFFull) : 0;
    if (cnt > 20000) cnt = 0;
    for (unsigned long long k = 0; k < cnt && left > 0; ++k, --left) {
        unsigned e[6] = {};
        if (!vicat::SnapRead(e, at + k * 0x18, sizeof(e))) break;
        std::fprintf(f, "E %08x %08x %08x %08x %08x %08x\n", e[0], e[1], e[2], e[3], e[4], e[5]);
    }
    std::fflush(f);
}
void ShopRecLog(int N, const unsigned long long* a, int n, unsigned long long r) {
    static std::mutex mu;
    static std::unordered_map<unsigned long long, int> seen;
    static unsigned gen = 0;
    unsigned h = 0;
    unsigned long long off = 0;
    if (!ShopRecPlace(&h, &off)) return;
    std::lock_guard<std::mutex> l(mu);
    if (gen != g_shopRecGen.load()) gen = g_shopRecGen.load(), seen.clear();
    int& k = seen[(static_cast<unsigned long long>(N) << 40) ^ (static_cast<unsigned long long>(h) << 20) ^ off];
    if (k >= 4) return;
    ++k;
    char b[700];
    int w = std::snprintf(b, sizeof(b), "trainer: SHOP REC %s from %08X:%llX args", g_tn[N].name, h, off);
    for (int i = 0; i < n && i < 5 && w < 250; ++i) w += std::snprintf(b + w, sizeof(b) - w, " %llX", a[i]);
    w += std::snprintf(b + w, sizeof(b) - w, " -> %llX", r);
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        w += std::snprintf(b + w, sizeof(b) - w, " stack");
        for (int left = 10; fr >= fb && left && w < 600; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned hh = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&hh, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            w += std::snprintf(b + w, sizeof(b) - w, hh == h ? " %llX" : " %08X:%llX", hh == h ? q[0] - code : static_cast<unsigned long long>(hh), q[0] - code);
        }
        break;
    }
    shvi::api()->log(b);
}

void ItemTraceWrite(FILE* f);
static unsigned long long WardFindRootSafe(unsigned long long fn, unsigned long long arr, unsigned cnt, unsigned h) {
    __try { return reinterpret_cast<unsigned long long(*)(unsigned long long, unsigned, unsigned)>(fn)(arr, cnt, h); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void WardTreeNode(FILE* f, unsigned long long n, int depth, int* budget) {
    if (depth > 6 || --*budget < 0) return;
    unsigned char b[0x38] = {};
    if (!vicat::SnapRead(b, n, sizeof(b))) { std::fprintf(f, "%*s(unreadable %llX)\n", depth * 2, "", n); return; }
    unsigned h = 0; unsigned long long kids = 0, items = 0; unsigned short nk = 0, ni = 0;
    std::memcpy(&h, b, 4), std::memcpy(&kids, b + 0x18, 8), std::memcpy(&nk, b + 0x20, 2), std::memcpy(&items, b + 0x28, 8), std::memcpy(&ni, b + 0x30, 2);
    std::fprintf(f, "%*snode %08X kids %u items %u meta", depth * 2, "", h, nk, ni);
    for (int i = 4; i < 17; ++i) std::fprintf(f, " %02X", b[i]);
    std::fprintf(f, "\n");
    if (ni && vicat::Plausible(items)) {
        std::vector<unsigned char> it(static_cast<size_t>(ni) * 0x18);
        if (vicat::SnapRead(it.data(), items, it.size()))
            for (unsigned i = 0; i < ni; ++i) {
                std::fprintf(f, "%*s  item", depth * 2, "");
                for (int k = 0; k < 0x18; k += 4) { unsigned v; std::memcpy(&v, &it[i * 0x18 + k], 4); std::fprintf(f, " %08X", v); }
                std::fprintf(f, "\n");
            }
    }
    if (nk && nk < 512 && vicat::Plausible(kids)) {
        std::vector<unsigned long long> k(nk);
        if (vicat::SnapRead(k.data(), kids, nk * 8ull))
            for (unsigned long long c : k) WardTreeNode(f, c, depth + 1, budget);
    }
}
void WardTreeDump() {
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    if (!base) return;
    static const unsigned char kFind[8] = {0x56, 0x31, 0xc0, 0x45, 0x85, 0xc0, 0x74, 0x3e};
    if (std::memcmp(base + 0x05EBBD30u, kFind, 8) != 0) { shvi::api()->log("trainer: wardrobe tree: game build differs, not read"); return; }
    unsigned long long tree = 0, arr = 0; unsigned short cnt = 0;
    if (!vicat::SnapRead(&tree, reinterpret_cast<unsigned long long>(base) + 0x0ABB8E50u, 8) || !vicat::Plausible(tree) ||
        !vicat::SnapRead(&arr, tree + 0x10, 8) || !vicat::SnapRead(&cnt, tree + 0x18, 2)) { shvi::api()->log("trainer: wardrobe tree: catalogue not loaded"); return; }
    FILE* f = std::fopen(CamShviPath("wardtree.txt").c_str(), "w");
    if (!f) return;
    std::fprintf(f, "catalogue tree %llX, %u catalogues\n", tree, cnt);
    for (unsigned h : {0xD1F7F979u, 0x9D28EA9Cu, 0x39C5D33Fu, 0x584369CBu}) {
        const unsigned long long root = WardFindRootSafe(reinterpret_cast<unsigned long long>(base) + 0x05EBBD30u, arr, cnt, h);
        std::fprintf(f, "catalogue %08X root %llX\n", h, root);
        if (!vicat::Plausible(root)) continue;
        unsigned long long rk = 0; unsigned short rn = 0;
        vicat::SnapRead(&rk, root + 8, 8), vicat::SnapRead(&rn, root + 0x10, 2);
        std::fprintf(f, "root children %u\n", rn);
        int budget = 20000;
        if (rn && rn < 256 && vicat::Plausible(rk)) {
            std::vector<unsigned long long> k(rn);
            if (vicat::SnapRead(k.data(), rk, rn * 8ull)) for (unsigned long long c : k) WardTreeNode(f, c, 1, &budget);
        }
    }
    std::fclose(f);
    shvi::api()->log("trainer: wardrobe tree written to wardtree.txt");
}
void InfoDumpWrite(FILE* f);
namespace cosall {
std::vector<unsigned> watchAdded, watchOwn;
std::atomic<std::uint32_t> watchStarted{0};
std::mutex addMu;
std::vector<unsigned> addedIds;
bool IsAdded(unsigned v) {
    if (!v) return false;
    std::lock_guard<std::mutex> l(addMu);
    return std::binary_search(addedIds.begin(), addedIds.end(), v);
}
void WatchWrite() {
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return;
    std::string fp = path;
    fp = fp.substr(0, fp.find_last_of(char(92)) + 1) + "barbercheck.txt";
    FILE* f = nullptr;
    if (fopen_s(&f, fp.c_str(), "w") || !f) return;
    std::fprintf(f, "# barber/tattoo list check: %zu added ids, %zu of the game's own for comparison\n", watchAdded.size(), watchOwn.size());
    std::fprintf(f, "# own:");
    for (unsigned id : watchOwn) std::fprintf(f, " %08x", id);
    std::fprintf(f, "\n");
    ItemTraceWrite(f);
    InfoDumpWrite(f);
    std::fclose(f);
    shvi::api()->log("trainer: cosall: barbercheck.txt written");
}
std::atomic<int> subLeft{300};
void SubDump(const char* name, const unsigned long long* a, unsigned long long retAt) {
    if (!vicat::Plausible(retAt)) return;
    static std::mutex m;
    std::lock_guard<std::mutex> l(m);
    static std::map<unsigned, int> perRoot;
    if (++perRoot[static_cast<unsigned>(a[0])] > 60 || subLeft.fetch_sub(1) <= -3000) return;
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return;
    std::string fp = path;
    fp = fp.substr(0, fp.find_last_of(char(92)) + 1) + "subdump.txt";
    static bool first = true;
    FILE* f = nullptr;
    if (fopen_s(&f, fp.c_str(), first ? "w" : "a") || !f) return;
    first = false;
    unsigned long long r[2] = {};
    vicat::SnapRead(r, retAt, 16);
    std::fprintf(f, "L %s %llX %llX %llX -> %llX %llX\n", name, a[0], a[1], a[2], r[0], r[1]);
    for (unsigned long long at : {a[1], a[2], r[0], r[1]}) {
        if (!vicat::Plausible(at)) continue;
        unsigned long long q[32] = {};
        if (!vicat::SnapRead(q, at, sizeof(q))) continue;
        std::fprintf(f, "  @%llX:", at);
        for (unsigned long long v : q) std::fprintf(f, " %llX", v);
        std::fprintf(f, "\n");
    }
    std::fclose(f);
}
struct Chosen { unsigned long long root = 0, key = 0; unsigned count = 0; std::uint32_t at = 0; };
std::mutex mu;
std::map<unsigned, Chosen> chosen;
std::map<std::pair<unsigned long long, unsigned long long>, std::vector<unsigned char>*> built;
std::atomic<unsigned> added{0};
unsigned SubOf(unsigned id) {
    const auto* b = std::begin(vi_cos::kCos);
    const auto* e = std::end(vi_cos::kCos);
    const auto* it = std::lower_bound(b, e, id, [](const vi_cos::Cos& c, unsigned v) { return c.id < v; });
    return it != e && it->id == id ? it->sub : 0;
}
unsigned char GroomCatOf(unsigned id) {
    static const std::unordered_map<unsigned, unsigned char> m = [] {
        std::unordered_map<unsigned, unsigned char> mm;
        for (const auto& g : trainer::groom_catalog::kItems) mm.emplace(g.hash, g.cat);
        return mm;
    }();
    const auto it = m.find(id);
    return it != m.end() ? it->second : 0;
}
}
unsigned char ShopKindOf(unsigned id) { return cosall::GroomCatOf(id); }
namespace cosall {
void NoteAdded(const std::vector<unsigned>& ids) {
    std::lock_guard<std::mutex> l(addMu);
    addedIds.insert(addedIds.end(), ids.begin(), ids.end());
    std::sort(addedIds.begin(), addedIds.end());
    addedIds.erase(std::unique(addedIds.begin(), addedIds.end()), addedIds.end());
}
void After(const unsigned long long* a, int n, unsigned long long retAt) {
    if (!wardhook::shopScreen.load(std::memory_order_relaxed)) return;
    const bool merged = wardtabs::g_shopsMerged.load(std::memory_order_relaxed);
    if (n < 2 || !vicat::Plausible(retAt)) return;
    unsigned long long r[2] = {};
    if (!vicat::SnapRead(r, retAt, 16)) return;
    const unsigned count = static_cast<unsigned>(r[1]), stride = static_cast<unsigned>(r[1] >> 32);
    if (stride != 0x18 || count < 20 || count > 4000 || !vicat::Plausible(r[0])) return;
    std::vector<unsigned char> orig(std::size_t(count) * 0x18);
    if (!vicat::SnapRead(orig.data(), r[0], orig.size())) return;
    std::map<unsigned, unsigned> subs;
    std::map<unsigned, unsigned> gcats;
    std::vector<unsigned> have;
    have.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        unsigned id = 0;
        std::memcpy(&id, &orig[std::size_t(i) * 0x18], 4);
        have.push_back(id);
        if (const unsigned sb = SubOf(id)) ++subs[sb];
        if (const unsigned gc = GroomCatOf(id)) ++gcats[gc];
    }
    unsigned sub = 0, best = 0;
    for (auto& [k, v] : subs) if (v > best) sub = k, best = v;
    unsigned gcat = 0, gbest = 0;
    for (auto& [k, v] : gcats) if (v > gbest) gcat = static_cast<unsigned>(k), gbest = v;
    const bool useGroom = gcat && gcat != 38 && !(merged && gcat == 31) && gbest * 5 >= count * 4;
    if (!useGroom) {
        if (merged) return;
        if (!sub || best * 5 < count * 4) return;
    }
    const unsigned kindKey = useGroom ? (0x67000000u | gcat) : sub;
    std::sort(have.begin(), have.end());
    const unsigned long long root = a[0], key = a[1];
    const std::uint32_t now = GetTickCount();
    std::lock_guard<std::mutex> l(mu);
    Chosen& c = chosen[kindKey];
    const bool same = c.root == root && c.key == key;
    if (!same) {
        if (c.at && now - c.at < 60000 && c.count >= count) return;
        c.root = root, c.key = key, c.count = count;
    }
    c.at = now;
    auto& slot = built[{root, key}];
    unsigned type = 0;
    std::memcpy(&type, &orig[4], 4);
    if (slot) {
        if (slot->size() >= orig.size() && std::memcmp(slot->data(), orig.data(), orig.size()) == 0) {
            const unsigned long long nr[2] = {reinterpret_cast<unsigned long long>(slot->data()), (0x18ull << 32) | (slot->size() / 0x18)};
            vicat::SnapRead(reinterpret_cast<void*>(retAt), reinterpret_cast<unsigned long long>(nr), 16);
            return;
        }
    }
    auto* v = new std::vector<unsigned char>(orig);
    unsigned extra = 0;
    constexpr unsigned kMaxExtra = 150;
    if (useGroom) {
        for (const auto& gi : trainer::groom_catalog::kItems) {
            if (gi.cat != gcat || std::binary_search(have.begin(), have.end(), gi.hash)) continue;
            if (extra >= kMaxExtra) break;
            unsigned char e[0x18] = {};
            std::memcpy(e, &gi.hash, 4);
            std::memcpy(e + 4, &type, 4);
            v->insert(v->end(), e, e + 0x18);
            ++extra;
        }
    } else {
        for (const auto& cs : vi_cos::kCos) {
            if (cs.sub != sub || std::binary_search(have.begin(), have.end(), cs.id)) continue;
            if (extra >= kMaxExtra) break;
            unsigned char e[0x18] = {};
            std::memcpy(e, &cs.id, 4);
            std::memcpy(e + 4, &type, 4);
            v->insert(v->end(), e, e + 0x18);
            ++extra;
        }
    }
    slot = v;
    if (!extra) return;
    const unsigned long long nr[2] = {reinterpret_cast<unsigned long long>(v->data()), (0x18ull << 32) | (v->size() / 0x18)};
    vicat::SnapRead(reinterpret_cast<void*>(retAt), reinterpret_cast<unsigned long long>(nr), 16);
    added.fetch_add(extra);
    {
        std::lock_guard<std::mutex> la(addMu);
        for (std::size_t k = orig.size(); k + 0x18 <= v->size(); k += 0x18) { unsigned id = 0; std::memcpy(&id, v->data() + k, 4); addedIds.push_back(id); }
        std::sort(addedIds.begin(), addedIds.end());
        addedIds.erase(std::unique(addedIds.begin(), addedIds.end()), addedIds.end());
    }
    if (kItemWatch && now - watchStarted.load() > 60000) {
        watchStarted.store(now);
        std::vector<unsigned> ids;
        for (std::size_t k = orig.size(); k + 0x18 <= v->size(); k += 0x18) { unsigned id = 0; std::memcpy(&id, v->data() + k, 4); ids.push_back(id); }
        watchAdded = ids;
        watchOwn.assign(have.begin(), have.begin() + (have.size() < 12 ? have.size() : 12));
        ids.insert(ids.end(), watchOwn.begin(), watchOwn.end());
        std::sort(ids.begin(), ids.end());
        {
            std::lock_guard<std::mutex> lc(g_chkMu);
            g_chkIds = ids;
            g_chkRows.clear();
        }
        {
            std::lock_guard<std::mutex> lt(g_trMu);
            g_trRows.clear();
            g_infoDump.clear();
        }
        for (int i = 0; i < kTraceN; ++i) g_tnHits[i].store(0);
        g_chkUntil.store(now + 20000, std::memory_order_release);
        wardhook::checkWrite = &WatchWrite;
        wardhook::checkAt.store(now + 22000);
    }
    char b[160];
    std::snprintf(b, sizeof(b), "trainer: cosall: list %08X/%08X kind %08X%s: %u from the game + %u added", unsigned(root), unsigned(key), kindKey, useGroom ? " (catalog)" : "", count, extra);
    shvi::api()->log(b);
}
}
bool GunShopAnswer(int which, void (*orig)(void*), void* ctx) {
    if (!which || !wardhook::gunShop.load(std::memory_order_relaxed)) return false;
    unsigned long long c[2] = {}, a[3] = {}, r = 0;
    const bool ok = vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::Plausible(c[0]) && vicat::Plausible(c[1]) && vicat::SnapRead(a, c[0], which == 1 ? 16 : 24);
    std::array<unsigned char, 16> id{};
    const bool idOk = ok && which == 1 && vicat::Plausible(a[1]) && vicat::SnapRead(id.data(), a[1], 16);
    orig(ctx);
    if (!ok || !vicat::SnapRead(&r, c[1], 8)) return true;
    if (which == 2) {
        const int n = static_cast<int>(r);
        const bool gun = wardhook::gsGunOk && wardhook::gsGunOk(static_cast<unsigned>(a[1]));
        if (n < 1 || n > 3 || (!gun && !(wardhook::gsItem && wardhook::gsItem(static_cast<unsigned>(a[1]))))) return true;
        if (!gun) wardhook::gsPartLimit.fetch_add(1, std::memory_order_relaxed);
        const unsigned long long many = 99;
        vicat::SnapWrite(c[1], &many, 8);
        wardhook::gsLimitUsed.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    if (!idOk || id == std::array<unsigned char, 16>{}) return true;
    int want = wardhook::gsOwnNew.load() ? 1 : -1;
    {
        std::lock_guard<std::mutex> l(wardhook::gsOwnMx);
        for (const auto& o : wardhook::gsOwn) if (o.id == id) { want = o.yes ? 1 : 0; break; }
    }
    if (want < 0 || want == static_cast<int>((r & 0xFF) != 0)) return true;
    const unsigned long long v = static_cast<unsigned long long>(want);
    vicat::SnapWrite(c[1], &v, 8);
    wardhook::gsOwnUsed.fetch_add(1, std::memory_order_relaxed);
    return true;
}
template <int N> void ItemTrace(void* ctx) {
    static const int gsAsks = g_tn[N].rva == 0x03E8AD50u ? 1 : g_tn[N].rva == 0x03E8A700u ? 2 : 0;
    if (gsAsks && GunShopAnswer(gsAsks, g_tnOrig[N], ctx)) return;
    {
        static const bool isSet = std::strcmp(g_tn[N].name, "_ITEMDATABASE_GET_ITEM_SET_ENTRIES") == 0 ||
                                  std::strcmp(g_tn[N].name, "_ITEMDATABASE_GET_ITEM_SUBSET_ENTRIES") == 0;
        static const int force = std::strcmp(g_tn[N].name, "_ITEMDATABASE_IS_SOURCE_LIST_ITEM") == 0 ? 1
                               : std::strcmp(g_tn[N].name, "_ITEMDATABASE_IS_ITEM_BLOCKED") == 0  ? 0
                                                                                                    : -1;
        const bool guns = force >= 0 && wardhook::gunShop.load(std::memory_order_relaxed);
        if (force >= 0 && !guns && !wardhook::shopScreen.load(std::memory_order_relaxed)) { g_tnOrig[N](ctx); return; }
        if (force >= 0) {
            unsigned long long fc[2] = {}, fa[6] = {};
            const int fn = g_tn[N].cells < 6 ? g_tn[N].cells : 6;
            const bool ok = fn > 0 && vicat::SnapRead(fc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(fa, fc[0], 8ull * fn);
            g_tnOrig[N](ctx);
            if (!ok || !vicat::Plausible(fc[1])) return;
            unsigned hit = 0;
            for (int i = 0; i < fn && !hit; ++i)
                for (unsigned v : {static_cast<unsigned>(fa[i]), static_cast<unsigned>(fa[i] >> 32)})
                    if (!hit && v && (guns ? wardtabs::GunShopItem(v) : cosall::IsAdded(v))) hit = v;
            if (!hit) return;
            unsigned r = 0;
            vicat::SnapRead(&r, fc[1], 4);
            if (GetTickCount() < g_chkUntil.load(std::memory_order_acquire)) {
                g_tnHits[N].fetch_add(1, std::memory_order_relaxed);
                std::lock_guard<std::mutex> l(g_trMu);
                auto& rows = g_trRows[hit];
                bool dup = false;
                for (auto& e : rows) dup |= e.first == N && e.second == r;
                if (!dup && rows.size() < 24) rows.push_back({static_cast<std::uint16_t>(N), r});
            }
            const unsigned long long want = static_cast<unsigned long long>(force);
            vicat::SnapRead(reinterpret_cast<void*>(fc[1]), reinterpret_cast<unsigned long long>(&want), 8);
            return;
        }
        static const bool isSub = std::strcmp(g_tn[N].name, "_ITEMDATABASE_GET_ITEM_SUBSETS") == 0 ||
                                  std::strcmp(g_tn[N].name, "_ITEMDATABASE_GET_ITEM_SUBSET_ENTRIES") == 0;
        if (isSet || isSub) {
            unsigned long long sc[2] = {}, sa[3] = {};
            const bool ok = vicat::SnapRead(sc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(sa, sc[0], 24);
            g_tnOrig[N](ctx);
            if (kItemWatch && ok && isSub) cosall::SubDump(g_tn[N].name, sa, sc[1]);
            if (ok && isSet) cosall::After(sa, 2, sc[1]);
            return;
        }
    }
    static const bool isSale = std::strcmp(g_tn[N].name, "_INVENTORY_VALIDATE_ITEM_LIST") == 0;
    if (isSale && wardhook::gunShop.load(std::memory_order_relaxed)) {
        static std::atomic<int> left{120}, fine{6};
        g_tnOrig[N](ctx);
        unsigned long long sc[2] = {}, sr = 0;
        if (vicat::SnapRead(sc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(&sr, sc[1], 8) && (static_cast<unsigned>(sr) ? left : fine).fetch_sub(1) > 0) {
            char sb[110]; std::snprintf(sb, sizeof(sb), "trainer: gun shop: purchase checked by the game, answer %08X%s", static_cast<unsigned>(sr), static_cast<unsigned>(sr) ? " = refused" : " = fine");
            shvi::api()->log(sb);
        }
        return;
    }
    {
        static std::atomic<unsigned> was{0};
        const unsigned g = wardhook::shopRecGen.load(std::memory_order_relaxed);
        if (was.exchange(g) != g) g_shopRecLeft.store(3000), g_shopRecGen.store(g);
    }
    const bool rec = GetTickCount() < wardhook::wardRecUntil.load(std::memory_order_relaxed) &&
                     g_shopRecLeft.fetch_sub(1, std::memory_order_relaxed) > 0;
    unsigned long long rc[2] = {}, ra[6] = {};
    const int rn = g_tn[N].cells;
    const bool rok = rec && rn > 0 && vicat::SnapRead(rc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(ra, rc[0], 8ull * (rn < 6 ? rn : 6));
    static const bool isMore = std::strcmp(g_tn[N].name, "UNLOCK_IS_VISIBLE") == 0 || std::strcmp(g_tn[N].name, "UNLOCK_IS_UNLOCK_FLAG_SET") == 0 ||
                               std::strcmp(g_tn[N].name, "_UNLOCK_IS_LOOTABLE") == 0;
    static const bool isUnl = std::strcmp(g_tn[N].name, "UNLOCK_IS_UNLOCKED") == 0 || isMore;
    bool mechOpen = false;
    if (isUnl) {
        unsigned long long oc = 0, oa = 0;
        mechOpen = vicat::SnapRead(&oc, reinterpret_cast<unsigned long long>(ctx), 8) && vicat::SnapRead(&oa, oc, 8) && (MechLockOpen(static_cast<unsigned>(oa)) || (wardhook::toolsOpen.load(std::memory_order_relaxed) && wardhook::StoryTool(static_cast<unsigned>(oa))));
    }
    static const bool isPlain = std::strcmp(g_tn[N].name, "UNLOCK_IS_UNLOCKED") == 0;
    if (isPlain && wardhook::wardFull.load(std::memory_order_relaxed)) {
        unsigned long long fc[2] = {}, fa = 0, was = 0;
        if (vicat::SnapRead(fc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(&fa, fc[0], 8) && static_cast<unsigned>(fa) == 0xFB488E67u) {
            g_tnOrig[N](ctx);
            if (!vicat::Plausible(fc[1]) || !vicat::SnapRead(&was, fc[1], 8) || !(was & 0xFF)) return;
            const unsigned long long no = 0;
            vicat::SnapRead(reinterpret_cast<void*>(fc[1]), reinterpret_cast<unsigned long long>(&no), 8);
            static std::atomic<int> said{0};
            if (said.fetch_add(1) < 6) shvi::api()->log("trainer: wardrobe: this chapter has the small wardrobe, VYNE opens the full one");
            return;
        }
    }
    if (isMore) {
        unsigned long long mc[2] = {}, ma = 0;
        g_tnOrig[N](ctx);
        if (!mechOpen && wardhook::gunShop.load(std::memory_order_relaxed)) {
            static const bool flag = std::strcmp(g_tn[N].name, "UNLOCK_IS_UNLOCK_FLAG_SET") == 0;
            static std::atomic<unsigned> said[48] = {};
            unsigned long long sc[2] = {}, sa = 0, sr = 1;
            if (flag && vicat::SnapRead(sc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(&sa, sc[0], 8) && vicat::SnapRead(&sr, sc[1], 8) && !(sr & 0xFF))
                for (auto& s : said) {
                    unsigned none = 0;
                    if (s.load() == static_cast<unsigned>(sa)) break;
                    if (!s.compare_exchange_strong(none, static_cast<unsigned>(sa))) continue;
                    char sb[110]; std::snprintf(sb, sizeof(sb), "trainer: gun shop: %08X is locked, the shop will not sell anything with it", static_cast<unsigned>(sa));
                    shvi::api()->log(sb);
                    break;
                }
        }
        if (!(mechOpen || wardhook::shopScreen.load(std::memory_order_relaxed)) || !vicat::SnapRead(mc, reinterpret_cast<unsigned long long>(ctx), 16) ||
            !vicat::SnapRead(&ma, mc[0], 8) || !vicat::Plausible(mc[1]) || !(wardtabs::ShopItem(static_cast<unsigned>(ma)) || mechOpen))
            return;
        const unsigned long long one = 1;
        vicat::SnapRead(reinterpret_cast<void*>(mc[1]), reinterpret_cast<unsigned long long>(&one), 8);
        return;
    }
    const bool yes = mechOpen || (isUnl && wardhook::gunShop.load(std::memory_order_relaxed)) || isUnl && wardhook::shopScreen.load(std::memory_order_relaxed) && wardhook::shopRec.load(std::memory_order_relaxed) && GetTickCount() < wardhook::shopRecUntil.load(std::memory_order_relaxed);
    if (rok) {
        g_tnOrig[N](ctx);
        unsigned long long r = 0;
        vicat::SnapRead(&r, rc[1], 8);
        ShopRecLog(N, ra, rn, r);
        if (std::strstr(g_tn[N].name, "SET_ENTRIES") || std::strstr(g_tn[N].name, "SUBSET") || std::strstr(g_tn[N].name, "PATHSET_DEEP")) {
            unsigned long long rr[2] = {};
            vicat::SnapRead(rr, rc[1], 16);
            SetDump(g_tn[N].name, ra, rn, rr);
        }
        if (yes) { const unsigned long long one = 1; vicat::SnapRead(reinterpret_cast<void*>(rc[1]), reinterpret_cast<unsigned long long>(&one), 8); }
        return;
    }
    bool wardYes = false;
    if (isUnl && !yes && wardhook::unlockOn.load(std::memory_order_relaxed) >= 0) {
        unsigned long long uc = 0, ua = 0;
        wardYes = vicat::SnapRead(&uc, reinterpret_cast<unsigned long long>(ctx), 8) && vicat::SnapRead(&ua, uc, 8) && WardIdLive(static_cast<unsigned>(ua));
    }
    if (yes || wardYes) {
        unsigned long long yc[2] = {};
        g_tnOrig[N](ctx);
        if (vicat::SnapRead(yc, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::Plausible(yc[1])) {
            const unsigned long long one = 1;
            vicat::SnapRead(reinterpret_cast<void*>(yc[1]), reinterpret_cast<unsigned long long>(&one), 8);
        }
        return;
    }
    unsigned long long c[2] = {}, a[6] = {};
    const int n = g_tn[N].cells;
    const bool live = n > 0 && GetTickCount() < g_chkUntil.load(std::memory_order_acquire) &&
                      vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(a, c[0], 8ull * n);
    g_tnOrig[N](ctx);
    if (!live) return;
    unsigned id = 0;
    {
        std::lock_guard<std::mutex> l(g_chkMu);
        for (int i = 0; i < n && !id; ++i)
            for (unsigned v : {static_cast<unsigned>(a[i]), static_cast<unsigned>(a[i] >> 32)})
                if (!id && v && std::binary_search(g_chkIds.begin(), g_chkIds.end(), v)) id = v;
        for (int i = 0; i < n && !id; ++i) {
            if (!vicat::Plausible(a[i])) continue;
            unsigned blk[16] = {};
            if (!vicat::SnapRead(blk, a[i], sizeof(blk))) continue;
            for (unsigned v : blk)
                if (!id && v && std::binary_search(g_chkIds.begin(), g_chkIds.end(), v)) id = v;
        }
    }
    if (!id) return;
    unsigned r = 0;
    vicat::SnapRead(&r, c[1], 4);
    {
        static const bool isInfo = std::strstr(g_tn[N].name, "FILLOUT_ITEM_INFO") || std::strstr(g_tn[N].name, "FILLOUT_UI_DATA");
        if (isInfo) {
            std::lock_guard<std::mutex> l(g_trMu);
            std::string& out = g_infoDump[id];
            if (out.size() < 4000)
                for (int i = 0; i < n; ++i) {
                    if (!vicat::Plausible(a[i])) continue;
                    unsigned long long q[48] = {};
                    if (!vicat::SnapRead(q, a[i], sizeof(q))) continue;
                    char h[40];
                    std::snprintf(h, sizeof(h), " [%s arg%d]", g_tn[N].name[0] == '_' ? "ui" : "info", i);
                    out += h;
                    for (unsigned long long v : q) { std::snprintf(h, sizeof(h), " %llX", v); out += h; }
                }
        }
    }
    g_tnHits[N].fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> l(g_trMu);
    auto& v = g_trRows[id];
    for (auto& e : v)
        if (e.first == N && e.second == r) return;
    if (v.size() < 24) v.push_back({static_cast<std::uint16_t>(N), r});
}
template <int... I> void HookItemTrace(unsigned char* base, std::integer_sequence<int, I...>) {
    static void (*const fns[])(void*) = {&ItemTrace<I>...};
    int ok = 0;
    for (int i = 0; i < kTraceN; ++i) {
        unsigned char* at = base + g_tn[i].rva;
        bool shape = false;
        for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
        if (shape && MH_CreateHook(at, reinterpret_cast<void*>(fns[i]), reinterpret_cast<void**>(&g_tnOrig[i])) == MH_OK && vyhook::On(at) == MH_OK) ++ok;
        else g_tnOrig[i] = nullptr;
    }
    char b[96];
    std::snprintf(b, sizeof(b), "trainer: wardrobe item trace: %d of %d lookups watched", ok, kTraceN);
    shvi::api()->log(b);
}
void InfoDumpWrite(FILE* f) {
    std::lock_guard<std::mutex> l(g_trMu);
    std::fprintf(f, "\n# item info blocks (I id ...)\n");
    for (auto& [id, txt] : g_infoDump) std::fprintf(f, "I %08x%s\n", id, txt.c_str());
}
void ItemTraceWrite(FILE* f) {
    std::fprintf(f, "\n# lookups that mentioned an added item: name hits\n");
    for (int i = 0; i < kTraceN; ++i)
        if (g_tnHits[i].load()) std::fprintf(f, "# %s %d\n", g_tn[i].name, g_tnHits[i].load());
    std::fprintf(f, "# per item: id then name=answer\n");
    std::lock_guard<std::mutex> l(g_trMu);
    for (unsigned id : g_chkIds) {
        auto it = g_trRows.find(id);
        std::fprintf(f, "T %08x", id);
        if (it != g_trRows.end())
            for (auto& e : it->second) std::fprintf(f, " %s=%X", g_tn[e.first].name, e.second);
        std::fprintf(f, "\n");
    }
}
NativeFn g_kitsOrig = nullptr;
std::mutex g_kitsMu;
std::vector<unsigned> g_kitsModels;
std::atomic<int> g_kitsTried{0}, g_kitsSaved{0};
std::atomic<unsigned> g_kitsAll{0}, g_kitsInWard{0}, g_kitsRawN{0}, g_kitsAddedAsked{0}, g_kitsAddedYes{0}, g_kitsNoN{0};
unsigned g_kitsNo[48] = {};
#include "trainer_kitmodels.inc"
std::unordered_map<unsigned, unsigned long long> g_kitsFit;
std::unordered_map<unsigned, unsigned> g_kitsNext;
std::vector<unsigned long long> g_kitsHot;
std::atomic<bool> g_kitsLogged{false};
std::atomic<unsigned> g_appStand{0};
constexpr unsigned kStandBeard = 0x24CDC4D4u;
bool ShopWornCheck() {
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, q[2] = {}, code = 0;
        unsigned h = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) continue;
        const unsigned long long at = q[0] - code;
        if (h == 0x08D17348u && ((at >= 0x605A5B && at < 0x605BBF) || (at >= 0x9BB300 && at < 0x9BC86F))) return true;
        if (h == 0x48391B87u && at >= 0x50A0 && at < 0x5190) return true;
    }
    return false;
}
void KitsHook(void* ctx) {
    unsigned long long c[2] = {}, a[3] = {};
    const bool rd = vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(a, c[0], 24);
    g_kitsOrig(ctx);
    g_kitsAll.fetch_add(1, std::memory_order_relaxed);
    if (!rd) return;
    if (wardhook::shopScreen.load(std::memory_order_relaxed)) {
        unsigned long long sr = 0;
        const unsigned asked = static_cast<unsigned>(a[0]), key = asked ? asked : t_shopKit;
        if (key && wardtabs::ShopItem(key) && vicat::SnapRead(&sr, c[1], 8) && !(sr & 0xFF)) {
            if (ShopEquipped(key)) { g_appWorn.fetch_add(1, std::memory_order_relaxed); return; }
            if (!asked) {
                const unsigned long long one = 1;
                vicat::SnapWrite(c[1], &one, 8);
                g_appZero.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            bool got = false;
            for (int m = 0; m < 2 && !got; ++m) {
                if (kKitModels[m] == a[1]) continue;
                vicat::SnapWrite(c[0] + 8, &kKitModels[m], 8);
                g_kitsOrig(ctx);
                got = vicat::SnapRead(&sr, c[1], 8) && (sr & 0xFF);
            }
            vicat::SnapWrite(c[0] + 8, &a[1], 8);
            const unsigned stand = wardhook::shopMale.load(std::memory_order_relaxed) ? 0x6F7E211Cu : kStandBeard;
            if (!got && asked != stand && ShopWornCheck()) {
                const unsigned long long sid = stand;
                vicat::SnapWrite(c[0], &sid, 8);
                g_kitsOrig(ctx);
                vicat::SnapWrite(c[0], &a[0], 8);
                if (vicat::SnapRead(&sr, c[1], 8) && (sr & 0xFF)) {
                    if (g_appStand.fetch_add(1, std::memory_order_relaxed) < 12) {
                        char sb[120];
                        std::snprintf(sb, sizeof(sb), "trainer: shop applied: style %08X has no parts of its own, counted as not worn", asked);
                        shvi::api()->log(sb);
                    }
                    return;
                }
            }
            (got ? g_appOther : g_appLeft).fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    {
        unsigned long long rr = 0;
        vicat::SnapRead(&rr, c[1], 8);
        const bool inWard = GetTickCount() < g_chkUntil.load(std::memory_order_acquire);
        if (inWard) g_kitsInWard.fetch_add(1, std::memory_order_relaxed);
        if (inWard && g_kitsRawN.load() < 12) {
            const unsigned k = g_kitsRawN.fetch_add(1);
            if (k < 12) { char b[160]; std::snprintf(b, sizeof(b), "trainer: wardrobe scan: body check %u: item %llX model %llX -> %llX", k, a[0], a[1], rr); shvi::api()->log(b); }
        }
        if (inWard) {
            std::lock_guard<std::mutex> l(g_chkMu);
            if (std::binary_search(g_chkIds.begin(), g_chkIds.end(), static_cast<unsigned>(a[0]))) {
                g_kitsAddedAsked.fetch_add(1, std::memory_order_relaxed);
                if (rr & 0xFF) g_kitsAddedYes.fetch_add(1, std::memory_order_relaxed);
                else if (g_kitsNoN.load() < 40) g_kitsNo[g_kitsNoN.fetch_add(1)] = static_cast<unsigned>(a[0]);
            }
        }
    }
    const unsigned model = static_cast<unsigned>(a[1]);
    std::vector<unsigned> others;
    {
        std::lock_guard<std::mutex> l(g_kitsMu);
        if (model && std::find(g_kitsModels.begin(), g_kitsModels.end(), model) == g_kitsModels.end() && g_kitsModels.size() < 48) g_kitsModels.push_back(model);
        for (unsigned m : g_kitsModels)
            if (m != model) others.push_back(m);
    }
    if (wardhook::unlockOn.load(std::memory_order_relaxed) < 0 || GetTickCount() >= wardhook::unlockUntil.load(std::memory_order_relaxed)) return;
    unsigned long long r = 0;
    if (!vicat::SnapRead(&r, c[1], 8) || (r & 0xFF)) return;
    {
        std::lock_guard<std::mutex> l(g_chkMu);
        if (!std::binary_search(g_chkIds.begin(), g_chkIds.end(), static_cast<unsigned>(a[0]))) return;
    }
    g_kitsTried.fetch_add(1, std::memory_order_relaxed);
    for (unsigned m : others) {
        const unsigned long long mm = m;
        vicat::SnapRead(reinterpret_cast<void*>(c[0] + 8), reinterpret_cast<unsigned long long>(&mm), 8);
        g_kitsOrig(ctx);
        if (vicat::SnapRead(&r, c[1], 8) && (r & 0xFF)) { g_kitsSaved.fetch_add(1, std::memory_order_relaxed); break; }
    }
    vicat::SnapRead(reinterpret_cast<void*>(c[0] + 8), reinterpret_cast<unsigned long long>(&a[1]), 8);
}

using ItemFindFn = void* (__fastcall*)(void* db, unsigned id);
static ItemFindFn g_itemFindOrig = nullptr;
static std::atomic<const std::unordered_map<unsigned, unsigned char*>*> g_synthRows{nullptr};
static std::atomic<unsigned> g_synthServed{0};
static void* __fastcall ItemFindHook(void* db, unsigned id) {
    void* r = g_itemFindOrig(db, id);
    if (r && !((id == 0xAFFEB862u || id == 0x4A19048Du) && WardIdLive(id))) return r;
    if (const MechSynId* s = MechSynGet(id)) return const_cast<unsigned char*>(s->row) + 8;
    const auto* mp = g_synthRows.load(std::memory_order_acquire);
    if (!mp) return r;
    const auto it = mp->find(id);
    if (it == mp->end()) return r;
    g_synthServed.fetch_add(1, std::memory_order_relaxed);
    return it->second + 8;
}
using KitFindFn = void* (__fastcall*)(unsigned store, unsigned id);
using GsNativeFn = void (*)(void*);
using LimAFn = long long(__fastcall*)(void*, const unsigned char*, void*, unsigned char*);
using LimBFn = long long(__fastcall*)(const unsigned char*, void*, unsigned char*, long long*);
static LimAFn g_limA = nullptr;
static LimBFn g_limB = nullptr, g_limC = nullptr;
static constexpr long long kLimPlenty = 1000000, kLimMost = 9999;
static unsigned char* g_limBase = nullptr;
static bool LimAsked(unsigned id) {
    const unsigned long long end = wardhook::limEnd.load(std::memory_order_relaxed);
    if (!id || !end) return false;
    if (GetTickCount64() > end) { wardhook::limEnd.store(0); return false; }
    return id == wardhook::limItem[0].load(std::memory_order_relaxed) || id == wardhook::limItem[1].load(std::memory_order_relaxed);
}
static bool LimOurs(const unsigned char* item) {
    const unsigned id = item ? *reinterpret_cast<const unsigned*>(item + 0x10) : 0;
    if (!id) return false;
    if (const auto* set = wardhook::limSet.load(std::memory_order_acquire); set && std::binary_search(set->begin(), set->end(), id)) return true;
    return LimAsked(id);
}


static bool LimCounts(const unsigned char* item) {
    void* db = *reinterpret_cast<void**>(g_limBase + 0x0ABB75A0u);
    const auto* row = db ? static_cast<const unsigned char*>(reinterpret_cast<void*(__fastcall*)(void*, unsigned)>(g_limBase + 0x00B1ED80u)(db, *reinterpret_cast<const unsigned*>(item + 0x10))) : nullptr;
    const auto* def = row ? *reinterpret_cast<const unsigned char* const*>(row) : nullptr;
    return def && *reinterpret_cast<const unsigned short*>(def + 0x30) != 0;
}

static bool LimNone(const unsigned char* item, void* inv) {
    unsigned char any = 0;
    long long most = 0;
    if (!item || !LimAsked(*reinterpret_cast<const unsigned*>(item + 0x10)) || !LimCounts(item)) return false;
    return g_limB(item, inv, &any, &most) == 0 && !any && most == 0;
}
static bool LimStacks(const unsigned char* item, void* inv) {
    unsigned char any = 0;
    long long most = 0;
    if (!LimCounts(item)) return false;
    g_limB(item, inv, &any, &most);
    return any || most > 1;
}
static void LimSay(char which, const unsigned char* item, long long game, long long ours, const unsigned char* any, const long long* most, void* from) {
    static std::atomic<unsigned long long> window{0};
    static std::atomic<int> said{0};
    const unsigned id = item ? *reinterpret_cast<const unsigned*>(item + 0x10) : 0;
    const unsigned long long end = wardhook::limEnd.load(std::memory_order_relaxed);
    if (!end || !LimAsked(id)) return;
    if (window.exchange(end) != end) said.store(0);
    if (said.fetch_add(1) >= 9) return;
    char b[200];
    std::snprintf(b, sizeof(b), "trainer: limit %c %08X pocket %08X: game %lld, ours %lld, free %d, most %lld, counts %d, asked by %llX", which, id, *reinterpret_cast<const unsigned*>(item + 0x14), game, ours,
                  any ? *any : -1, most ? *most : -9, LimCounts(item), static_cast<unsigned long long>(reinterpret_cast<unsigned char*>(from) - g_limBase));
    shvi::api()->log(b);
}
static long long LimADetour(void* self, const unsigned char* item, void* inv, unsigned char* any) {
    const long long r = g_limA(self, item, inv, any);
    const long long o = r >= kLimPlenty || (any && *any) ? r : LimOurs(item) && LimStacks(item, inv) ? kLimPlenty : r <= 0 && LimNone(item, inv) ? 1 : r;
    LimSay('A', item, r, o, any, nullptr, _ReturnAddress());
    return o;
}
static long long LimBDetour(const unsigned char* item, void* inv, unsigned char* any, long long* most) {
    const long long r = g_limB(item, inv, any, most);
    long long o = r;
    if (most && !(any && *any) && *most == 0 && r == 0 && LimNone(item, inv)) o = 1;
    else if (!(!most || (any && *any) || *most <= 1 || *most >= kLimMost || !LimOurs(item) || !LimCounts(item))) o = std::max(r, kLimMost - std::max(0ll, *most - r));
    LimSay('B', item, r, o, any, most, _ReturnAddress());
    return o;
}
static long long LimCDetour(const unsigned char* item, void* inv, unsigned char* any, long long* most) {
    const long long r = g_limC(item, inv, any, most);
    const long long o = r >= kLimPlenty || (any && *any) ? r : LimOurs(item) && LimStacks(item, inv) ? kLimPlenty : r <= 0 && LimNone(item, inv) ? 1 : r;
    LimSay('C', item, r, o, any, most, _ReturnAddress());
    return o;
}
using LimMostFn = long long(__fastcall*)(unsigned, void*, unsigned, const void*, unsigned);
static LimMostFn g_limMost = nullptr;
static bool LimFits(unsigned id, unsigned slot) { return slot == 0xD7E2D44Au || (reinterpret_cast<unsigned long long(__fastcall*)(void*, unsigned, unsigned, void*)>(g_limBase + 0x0333A220u)(g_limBase + 0x0ABB6920u, id, slot, nullptr) & 0xFF) != 0; }
static long long LimMostDetour(unsigned n, void* list, unsigned id, const void* guid, unsigned slot) {
    const long long r = g_limMost(n, list, id, guid, slot);
    if (r < 0 || r == 1 || r >= kLimMost || !id) return r;
    alignas(16) unsigned char item[32] = {};
    *reinterpret_cast<unsigned*>(item + 0x10) = id, *reinterpret_cast<unsigned*>(item + 0x14) = slot;
    long long o = r;
    if (r > 1) { if (LimOurs(item) && LimCounts(item)) o = kLimMost; }
    else if (LimAsked(id) && LimCounts(item) && LimFits(id, slot)) o = 1;
    LimSay('M', item, r, o, nullptr, nullptr, _ReturnAddress());
    return o;
}
using BiteFn = bool(__fastcall*)(unsigned char*);
static BiteFn g_bite = nullptr;
static bool FoodWaits(unsigned char* task, unsigned& step, unsigned& first) {
    unsigned char* s = *reinterpret_cast<unsigned char**>(task + 0x3F0);
    unsigned char* w = s ? *reinterpret_cast<unsigned char**>(s + 0x158) : nullptr;
    if (!w || !*reinterpret_cast<unsigned*>(w + 4) || !*reinterpret_cast<unsigned short*>(w + 0x10)) return false;
    step = *reinterpret_cast<unsigned*>(s + 8), first = **reinterpret_cast<unsigned**>(w + 8);
    return true;
}
static bool BiteDetour(unsigned char* task) {
    const unsigned long long who = foodhook::ped.load(std::memory_order_relaxed);
    unsigned step = 0, first = 0;
    if (!who || *reinterpret_cast<unsigned long long*>(task + 0x10) != who || !FoodWaits(task, step, first)) return g_bite(task);
    foodhook::next.store(first), foodhook::step.store(step);
    if (foodhook::bite.load() <= 0) return false;
    *reinterpret_cast<unsigned*>(task + 0x1AC) = 0;
    const bool took = g_bite(task);
    if (took) foodhook::bite.store(0), foodhook::bites.fetch_add(1);
    return took;
}
static void FoodHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kB[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x58, 0x02, 0x00, 0x00};
    static constexpr unsigned char kWait[6] = {0x3B, 0x86, 0xAC, 0x01, 0x00, 0x00};
    unsigned char* at = base + 0x0149FCD0u;
    const bool ok = size > 0x014A0000u && !std::memcmp(at, kB, 19) && !std::memcmp(base + 0x0149FD5Eu, kWait, 6) && MH_CreateHook(at, reinterpret_cast<void*>(&BiteDetour), reinterpret_cast<void**>(&g_bite)) == MH_OK && vyhook::On(at) == MH_OK;
    foodhook::ready.store(ok);
    shvi::api()->log(ok ? "trainer: food in the hand: ok" : "trainer: food in the hand: OFF (game build differs)");
}
using HandFn = void*(__fastcall*)(void*, void*);
using CameFn = void(__fastcall*)(unsigned char*, void*, void*, void*);
static HandFn g_handThrow = nullptr;
static unsigned char* g_throwBase = nullptr;
static CameFn g_throwCame = nullptr;
static void* __fastcall HandThrowDetour(void* weapon, void* shot) {
    const unsigned t = throwhook::now.load(std::memory_order_relaxed);
    return t && t == GetCurrentThreadId() ? nullptr : g_handThrow(weapon, shot);
}
using OrderFn = void*(__fastcall*)(unsigned char*, unsigned char*, unsigned);
using FillFn = void(__fastcall*)(unsigned char*, unsigned char*);
using LiveFn = void(__fastcall*)(void**, unsigned, unsigned, unsigned, void*, float, float, unsigned, bool);
static OrderFn g_throwOrder = nullptr;
static FillFn g_throwFill = nullptr;
static LiveFn g_makeLive = nullptr;
static void*(__fastcall* g_liveOf)(unsigned) = nullptr;
static unsigned char*(__fastcall* g_ammoOf)(unsigned char*) = nullptr;
static bool ThrowOurs() { const unsigned t = throwhook::now.load(std::memory_order_relaxed); return t && t == GetCurrentThreadId(); }
static void* __fastcall ThrowOrderDetour(unsigned char* weapon, unsigned char* shot, unsigned kind) {
    if (!ThrowOurs() || shot[0x105] != 1 || *reinterpret_cast<unsigned*>(weapon + 0xCD4) != 0x1FFFFu) return g_throwOrder(weapon, shot, kind);
    alignas(16) static float place[16];
    const float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, throwhook::at[0], throwhook::at[1], throwhook::at[2], 0};
    std::memcpy(place, m, sizeof(m));
    auto& where = *reinterpret_cast<void**>(shot + 0x68);
    void* const was = where;
    if (!was) where = place;
    void* const r = g_throwOrder(weapon, shot, kind);
    where = was;
    if (!r && *reinterpret_cast<unsigned*>(weapon + 0xCD0) == 0xFFFFFFFFu) throwhook::refused.fetch_add(1);
    return r;
}
static void __fastcall ThrowFillDetour(unsigned char* order, unsigned char* weapon) {
    g_throwFill(order, weapon);
    const unsigned long long model = throwhook::model.load(std::memory_order_relaxed);
    if (ThrowOurs() && model && !*reinterpret_cast<unsigned long long*>(order + 0x50) && (*reinterpret_cast<unsigned*>(order + 0x4C) & 0x3FFFFFu) == 0x3FFFFFu)
        *reinterpret_cast<unsigned long long*>(order + 0x50) = model;
}
static bool ThrowLive(unsigned char* object, unsigned weaponId, unsigned char* shot) {
    const auto part = [&] { return g_liveOf(*reinterpret_cast<unsigned*>(object + 0x9C)); };
    if (part()) return true;
    unsigned char* pool = *reinterpret_cast<unsigned char**>(g_throwBase + 0x0ABBE940u);
    if (!pool || (weaponId & 0x1FFFFu) == 0x1FFFFu) return false;
    unsigned char* w = *reinterpret_cast<unsigned char**>(pool) + static_cast<unsigned long long>(*reinterpret_cast<unsigned*>(pool + 8)) * (weaponId & 0x1FFFFu);
    unsigned char *ammo = g_ammoOf(w), *info = *reinterpret_cast<unsigned char**>(w + 0x28), *kept = *reinterpret_cast<unsigned char**>(w + 0x18);
    if (!ammo || !info) return false;
    unsigned effect = 0;
    unsigned char* data = *reinterpret_cast<unsigned char**>(info + 0x28);
    if (data && *reinterpret_cast<unsigned short*>(data + 0x118))
        if (unsigned char* mode = **reinterpret_cast<unsigned char***>(data + 0x110)) effect = *reinterpret_cast<unsigned*>(*reinterpret_cast<unsigned char**>(mode + 0x10) + 0x1C);
    void* o = object;
    g_makeLive(&o, *reinterpret_cast<unsigned*>(ammo + 0x20), *reinterpret_cast<unsigned*>(info + 0x20), kept ? *reinterpret_cast<unsigned*>(kept + 0x20) : 0, *reinterpret_cast<void**>(shot + 0x50),
               *reinterpret_cast<float*>(shot + 0x130), *reinterpret_cast<float*>(shot + 0x134), effect, shot[0x107] != 0);
    return o && part();
}
static void __fastcall ThrowCameDetour(unsigned char* ctx, void* a, void* object, void* b) {
    if (ctx[8] == 1) throwhook::came.fetch_add(1);
    const unsigned long long who = throwhook::ped.load(std::memory_order_relaxed);
    const unsigned char* shot = who && ctx[8] == 1 ? *reinterpret_cast<unsigned char**>(ctx + 0x10) : nullptr;
    if (!shot || shot[0x105] != 1 || *reinterpret_cast<const unsigned long long*>(shot + 0x50) != who) { g_throwCame(ctx, a, object, b); return; }
    if (object && !ThrowLive(static_cast<unsigned char*>(object), *reinterpret_cast<unsigned*>(ctx), const_cast<unsigned char*>(shot))) {
        throwhook::dud.fetch_add(1);
        *reinterpret_cast<unsigned*>(ctx) = 0x1FFFFu;
        g_throwCame(ctx, a, object, b);
        return;
    }
    throwhook::now.store(GetCurrentThreadId());
    g_throwCame(ctx, a, object, b);
    throwhook::now.store(0);
    if (object) {
        const int n = throwhook::head.load(std::memory_order_relaxed);
        throwhook::items[n & 63] = {reinterpret_cast<unsigned long long>(object), *reinterpret_cast<unsigned*>(static_cast<unsigned char*>(object) + 0x9C), throwhook::gun.load(), {throwhook::at[0], throwhook::at[1], throwhook::at[2]}};
        throwhook::head.store(n + 1, std::memory_order_release);
        throwhook::made.fetch_add(1);
    }
}
using LostFn = void(__fastcall*)(unsigned char*);
static LostFn g_throwLost = nullptr;
static void __fastcall ThrowLostDetour(unsigned char* ctx) {
    if (ctx[0x10] == 1) throwhook::lost.fetch_add(1);
    g_throwLost(ctx);
}
static void ThrowHooks(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kH[23] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x4A, 0x50, 0x48, 0x89, 0xD7};
    static constexpr unsigned char kC[27] = {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x8B, 0x11, 0x48, 0x89, 0xCE, 0x48, 0x81, 0xFA, 0xFF, 0xFF, 0x01, 0x00, 0x75, 0x75, 0x4C, 0x89, 0xC1};
    static constexpr unsigned char kO[13] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x08, 0x02};
    static constexpr unsigned char kF[8] = {0x56, 0x57, 0x53, 0xB8, 0xD0, 0x20, 0x00, 0x00};
    static constexpr unsigned char kV[15] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58, 0x4C, 0x8B, 0x31};
    static constexpr unsigned char kA[10] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x8B, 0x41, 0x18};
    unsigned char *h = base + 0x019C5DB0u, *c = base + 0x025261C0u, *o = base + 0x00694D10u, *f = base + 0x00695240u;
    g_throwBase = base, g_makeLive = reinterpret_cast<LiveFn>(base + 0x02523F50u);
    g_liveOf = reinterpret_cast<decltype(g_liveOf)>(base + 0x0504F500u), g_ammoOf = reinterpret_cast<decltype(g_ammoOf)>(base + 0x006BC060u);
    const bool ok = size > 0x0ABBE948u && !std::memcmp(o, kO, sizeof(kO)) && !std::memcmp(f, kF, sizeof(kF)) && !std::memcmp(base + 0x02523F50u, kV, sizeof(kV)) && !std::memcmp(base + 0x006BC060u, kA, sizeof(kA)) &&
                    MH_CreateHook(o, reinterpret_cast<void*>(&ThrowOrderDetour), reinterpret_cast<void**>(&g_throwOrder)) == MH_OK && vyhook::On(o) == MH_OK &&
                    MH_CreateHook(f, reinterpret_cast<void*>(&ThrowFillDetour), reinterpret_cast<void**>(&g_throwFill)) == MH_OK && vyhook::On(f) == MH_OK &&
                    !std::memcmp(h, kH, sizeof(kH)) && !std::memcmp(c, kC, sizeof(kC)) &&
                    MH_CreateHook(h, reinterpret_cast<void*>(&HandThrowDetour), reinterpret_cast<void**>(&g_handThrow)) == MH_OK && vyhook::On(h) == MH_OK &&
                    MH_CreateHook(c, reinterpret_cast<void*>(&ThrowCameDetour), reinterpret_cast<void**>(&g_throwCame)) == MH_OK && vyhook::On(c) == MH_OK;
    static constexpr unsigned char kL[15] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x8B, 0x01, 0x49, 0x81, 0xF8, 0xFF, 0xFF, 0x01, 0x00};
    unsigned char* l = base + 0x02526100u;
    if (ok && !std::memcmp(l, kL, sizeof(kL)) && MH_CreateHook(l, reinterpret_cast<void*>(&ThrowLostDetour), reinterpret_cast<void**>(&g_throwLost)) == MH_OK) vyhook::On(l);
    throwhook::ready.store(ok);
    shvi::api()->log(ok ? "trainer: instant throwing: ok" : "trainer: instant throwing: OFF (game build differs)");
}
using BankAlarmFn = void(__fastcall*)(void*);
static BankAlarmFn g_bankAlarm = nullptr;
static void __fastcall BankAlarmDetour(void* call) {
    if (quietbank::on.load(std::memory_order_relaxed)) return;
    g_bankAlarm(call);
}
static void BankHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kSig[17] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x35, 0x48, 0x8D};
    unsigned char* at = base + 0x0446A810u;
    const bool ok = size > 0x0446B000u && !std::memcmp(at, kSig, sizeof(kSig)) && MH_CreateHook(at, reinterpret_cast<void*>(&BankAlarmDetour), reinterpret_cast<void**>(&g_bankAlarm)) == MH_OK && vyhook::On(at) == MH_OK;
    shvi::api()->log(ok ? "trainer: bank alarm switch: ok" : "trainer: bank alarm switch: OFF (game build differs)");
}
using EntPlaceFn = unsigned long long(__fastcall*)(void*, const float*, unsigned long long, unsigned long long, unsigned long long);
static EntPlaceFn g_entPlace = nullptr;
static unsigned long long __fastcall EntPlaceDetour(void* e, const float* m, unsigned long long a, unsigned long long b, unsigned long long c) {
    const auto who = reinterpret_cast<std::uint64_t>(e);
    if (who && m) {
        if (who == placehook::car.load(std::memory_order_relaxed)) {
            alignas(32) float n[16];
            std::memcpy(n, m, 64);
            n[7] = n[11] = placehook::extra.load(std::memory_order_relaxed);
            placehook::carHits.fetch_add(1, std::memory_order_relaxed);
            return g_entPlace(e, n, a, b, c);
        }
        for (int i = 0, k = placehook::thingsN.load(std::memory_order_acquire); i < k; ++i) {
            const auto& t = placehook::things[i];
            if (t.who.load(std::memory_order_relaxed) != who) continue;
            alignas(32) float n[16];
            std::memcpy(n, m, 64);
            n[7] = t.wide.load(std::memory_order_relaxed), n[11] = t.high.load(std::memory_order_relaxed);
            return g_entPlace(e, n, a, b, c);
        }
        if (who == placehook::gun.load(std::memory_order_relaxed)) {
            alignas(32) float n[16];
            std::memcpy(n, m, 64);
            float p[3], turn = 0; bool fly = false;
            {
                std::lock_guard<std::mutex> l(placehook::mu);
                if (GetTickCount64() < placehook::flight.until) fly = true, placehook::Where(placehook::flight, p, &turn);
            }
            if (fly) {
                const float x = std::cos(turn), y = std::sin(turn);
                const float rows[3][3] = {{x, y, 0}, {0, 0, 1}, {y, -x, 0}};
                for (int r = 0; r < 3; ++r) std::memcpy(n + r * 4, rows[r], 12);
                std::int16_t tile[2]; std::memcpy(tile, n + 15, 4);
                n[12] = p[0] - tile[0] * 32.0f, n[13] = p[1] - tile[1] * 32.0f, n[14] = p[2];
                placehook::gunHits.fetch_add(1, std::memory_order_relaxed);
                return g_entPlace(e, n, a, b, c);
            }
        }
    }
    return g_entPlace(e, m, a, b, c);
}
static void EntPlaceHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kSig[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x38, 0x01, 0x00, 0x00};
    unsigned char* at = base + 0x001A5F20u;
    const bool ok = size > 0x001A7000u && !std::memcmp(at, kSig, sizeof(kSig)) && MH_CreateHook(at, reinterpret_cast<void*>(&EntPlaceDetour), reinterpret_cast<void**>(&g_entPlace)) == MH_OK && vyhook::On(at) == MH_OK;
    placehook::ready.store(ok);
    shvi::api()->log(ok ? "trainer: placing hook (car size, thrown gun): ok" : "trainer: placing hook (car size, thrown gun): OFF (game build differs)");
}
static void LimitHooks(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kM[13] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68, 0xC5};
    static constexpr unsigned char kF[13] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x89, 0xCF, 0x44};
    static constexpr unsigned char kA[26] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xD8, 0x01, 0x00, 0x00, 0x41, 0xC6, 0x01, 0x00, 0x4D, 0x89, 0xCE};
    static constexpr unsigned char kB[26] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00, 0x00, 0x41, 0xC6, 0x00, 0x00, 0x48, 0x89, 0xCB};
    static constexpr unsigned char kC[26] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x00, 0x00, 0x00, 0x41, 0xC6, 0x00, 0x00, 0x4C, 0x89, 0xC6};
    g_limBase = base;
    unsigned char *a = base + 0x008F7C00u, *b = base + 0x008F79A0u, *c = base + 0x008F8140u;

    const bool lookup = size > 0x0ABB75A8u && (base[0x00B1ED80u] == 0xE9 || !std::memcmp(base + 0x00B1ED80u, "\x56\x57\x48\x83\xEC", 5)) && !std::memcmp(base + 0x00B1ED85u, "\x28\x89\xD6\x48\x89\xCF", 6);
    const bool ok = lookup && !std::memcmp(a, kA, 26) && !std::memcmp(b, kB, 26) && !std::memcmp(c, kC, 26) &&
                    MH_CreateHook(c, reinterpret_cast<void*>(&LimCDetour), reinterpret_cast<void**>(&g_limC)) == MH_OK && vyhook::On(c) == MH_OK &&
                    MH_CreateHook(b, reinterpret_cast<void*>(&LimBDetour), reinterpret_cast<void**>(&g_limB)) == MH_OK && vyhook::On(b) == MH_OK &&
                    MH_CreateHook(a, reinterpret_cast<void*>(&LimADetour), reinterpret_cast<void**>(&g_limA)) == MH_OK && vyhook::On(a) == MH_OK;
    unsigned char* m = base + 0x02EB6BB0u;
    const bool number = ok && !std::memcmp(m, kM, 13) && !std::memcmp(base + 0x0333A220u, kF, 13) && MH_CreateHook(m, reinterpret_cast<void*>(&LimMostDetour), reinterpret_cast<void**>(&g_limMost)) == MH_OK && vyhook::On(m) == MH_OK;
    shvi::api()->log(number ? "trainer: item limits: the number itself ok" : "trainer: item limits: the number itself OFF");
    shvi::api()->log(ok ? "trainer: item limits: ok" : "trainer: item limits: OFF (game build differs), the game's own limits stay");
}
static GsNativeFn g_gsStoreOrig = nullptr, g_gsReportOrig = nullptr;
static constexpr std::uint64_t kGsMark[2] = {0x454E5956504F4853ull, 0x4755u};
static void GsStoreDetour(void* ctx) {
    unsigned long long c[2] = {}, r[2] = {1, 1};
    unsigned key = 0;
    const bool ours = wardhook::gunShop.load(std::memory_order_relaxed) && vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::Plausible(c[0]) && vicat::Plausible(c[1]) &&
                      vicat::SnapRead(&key, c[0], 4) && key == 0x427FB3D8u;
    g_gsStoreOrig(ctx);
    if (ours && vicat::SnapRead(r, c[1], 16) && !r[0] && !r[1]) vicat::SnapWrite(c[1], kGsMark, 16);
}
static void GsReportDetour(void* ctx) {
    unsigned long long a = 0, g[2] = {};
    if (vicat::SnapRead(&a, reinterpret_cast<unsigned long long>(ctx), 8) && vicat::Plausible(a) && vicat::SnapRead(g, a, 16) && g[0] == kGsMark[0] && g[1] == kGsMark[1]) {
        static std::atomic<int> told{0};
        if (told.fetch_add(1) < 20) shvi::api()->log("trainer: gun shop: a sale went through (the report that crashed the game was left out)");
        return;
    }
    g_gsReportOrig(ctx);
}
using GsPartsFn = bool(__fastcall*)(void*, void**);
static GsPartsFn g_gsPartsOrig = nullptr;
static unsigned char* g_gsPartsBase = nullptr;
static bool __fastcall GsPartsDetour(void* ref, void** out) {
    const bool r = g_gsPartsOrig(ref, out);
    if (r || !out) return r;
    bool made = false;
    __try {
        if (!*out) {
            void* list = reinterpret_cast<void*(__fastcall*)(int, int, void*)>(g_gsPartsBase + 0x00AEB590u)(0, 0, g_gsPartsBase + 0x0ABC4288u);
            if (list) reinterpret_cast<void(__fastcall*)(void**, void*)>(g_gsPartsBase + 0x014A2360u)(out, list), made = true;
        }
    } __except (1) {}
    static std::atomic<int> told{0};
    if (made && told.fetch_add(1) < 10) shvi::api()->log("trainer: gun shop: a preview without parts got an empty list (this crashed the game)");
    return r;
}
static void GsPartsHook(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kHead[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xE8, 0x01, 0x00, 0x00};
    static constexpr unsigned char kMake[] = {0x4C, 0x8D, 0x05, 0xDA, 0x4E, 0x11, 0x06, 0x44, 0x89, 0xF1, 0x44, 0x89, 0xF2, 0xE8, 0xD7, 0xC1, 0x03, 0xFC, 0x48, 0x89, 0xF1, 0x48, 0x89, 0xC2, 0xE8, 0x9C, 0x2F, 0x9F, 0xFC};
    unsigned char* f = base + 0x04AAF1D0u;
    g_gsPartsBase = base;
    const bool ok = size > 0x0ABC4298u && !std::memcmp(f, kHead, sizeof(kHead)) && !std::memcmp(base + 0x04AAF3A7u, kMake, sizeof(kMake)) &&
                    MH_CreateHook(f, reinterpret_cast<void*>(&GsPartsDetour), reinterpret_cast<void**>(&g_gsPartsOrig)) == MH_OK && vyhook::On(f) == MH_OK;
    shvi::api()->log(ok ? "trainer: gun shop parts list: ok" : "trainer: gun shop parts list: OFF (game build differs)");
}
static void GsSaleHooks(unsigned char* base, unsigned long long size) {
    static constexpr unsigned char kHead[14] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78};
    unsigned char *store = base + 0x04A83450u, *report = base + 0x044CB060u;
    const bool ok = size > 0x04A83500u && !std::memcmp(store, kHead, 14) && !std::memcmp(report, kHead, 14) &&
                    MH_CreateHook(report, reinterpret_cast<void*>(&GsReportDetour), reinterpret_cast<void**>(&g_gsReportOrig)) == MH_OK && vyhook::On(report) == MH_OK &&
                    MH_CreateHook(store, reinterpret_cast<void*>(&GsStoreDetour), reinterpret_cast<void**>(&g_gsStoreOrig)) == MH_OK && vyhook::On(store) == MH_OK;
    wardhook::gsSafe.store(ok);
    shvi::api()->log(ok ? "trainer: gun shop sale hooks: ok" : "trainer: gun shop sale hooks: FAILED (game build differs), the gun shop stays closed");
}
static KitFindFn g_kitFindOrig = nullptr;
static std::atomic<const std::unordered_map<unsigned, unsigned>*> g_synthTmpl{nullptr};
static std::mutex g_kitSynMu;
static std::unordered_map<unsigned, unsigned char*> g_kitSyn;
static std::atomic<unsigned> g_kitServed{0}, g_kitMade{0};
static std::atomic<unsigned> g_kitCalls{0}, g_kitMiss{0}, g_kitMissN{0}, g_kitOurs{0}, g_kitNoTmpl{0};
static unsigned g_kitMissIds[32] = {};
static unsigned g_kitStores[8] = {};
static void* __fastcall KitFindHook(unsigned store, unsigned id) {
    void* r = g_kitFindOrig(store, id);
    g_kitCalls.fetch_add(1, std::memory_order_relaxed);
    if (!r) {
        g_kitStores[store & 7]++;
        if ((store & 0xFF) == 0) {
            g_kitMiss.fetch_add(1, std::memory_order_relaxed);
            const unsigned k = g_kitMissN.load(std::memory_order_relaxed);
            if (k < 32) { bool dup = false; for (unsigned i = 0; i < k; ++i) dup = dup || g_kitMissIds[i] == id; if (!dup) g_kitMissIds[k] = id, g_kitMissN.store(k + 1); }
        }
    }
    if (r || (store & 0xFF) != 0) return r;
    const auto* tm = g_synthTmpl.load(std::memory_order_acquire);
    if (!tm) return r;
    const auto it = tm->find(id);
    if (it == tm->end()) return r;
    g_kitOurs.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> l(g_kitSynMu);
    if (auto k = g_kitSyn.find(id); k != g_kitSyn.end()) { g_kitServed.fetch_add(1, std::memory_order_relaxed); return k->second; }
    const unsigned tid = it->second;
    auto* src = static_cast<unsigned char*>(g_kitFindOrig(0, tid));
    if (!src) { g_kitSyn.emplace(id, nullptr); g_kitNoTmpl.fetch_add(1, std::memory_order_relaxed); return nullptr; }
    unsigned char rec[80] = {};
    if (!vicat::SnapRead(rec, reinterpret_cast<unsigned long long>(src), 80)) return nullptr;
    unsigned n = 0; unsigned long long parts = 0;
    std::memcpy(&n, rec + 60, 4), std::memcpy(&parts, rec + 64, 8);
    if (n > 64) n = 0;
    auto* c = static_cast<unsigned char*>(VirtualAlloc(nullptr, 80 + 8 * 64, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!c) return nullptr;
    auto swapIds = [&](unsigned char* b, unsigned len) {
        for (unsigned i = 0; i + 4 <= len; i += 4) { unsigned v; std::memcpy(&v, b + i, 4); if (v == tid) std::memcpy(b + i, &id, 4); }
    };
    std::memcpy(c, rec, 80);
    if (n && parts && vicat::SnapRead(c + 80, parts, 8ull * n)) {
        swapIds(c + 80, 8 * n);
        const unsigned long long np = reinterpret_cast<unsigned long long>(c + 80);
        std::memcpy(c + 64, &np, 8);
    }
    swapIds(c, 60);
    g_kitSyn.emplace(id, c);
    g_kitMade.fetch_add(1, std::memory_order_relaxed);
    g_kitServed.fetch_add(1, std::memory_order_relaxed);
    return c;
}
static int ItemSynthBuild(const std::vector<std::pair<unsigned, std::string>>& gs, const std::vector<std::vector<unsigned>>& like) {
    static std::mutex mu;
    std::lock_guard<std::mutex> l(mu);
    unsigned long long sz = 0;
    unsigned char* tb = vicat::TitleBase(&sz);
    unsigned long long db = 0, aPtr = 0;
    unsigned short aN = 0;
    if (!tb || !vicat::SnapRead(&db, reinterpret_cast<unsigned long long>(tb) + 0xABB75A0ull, 8) || !db ||
        !vicat::SnapRead(&aPtr, db + 88, 8) || !vicat::SnapRead(&aN, db + 96, 2) || !aPtr || !aN) {
        shvi::api()->log("trainer: wardrobe copies: item list not found, none made");
        return 0;
    }
    auto find = [&](unsigned id) -> unsigned long long {
        int lo = 0, hi = static_cast<int>(aN) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            unsigned v = 0;
            if (!vicat::SnapRead(&v, aPtr + static_cast<unsigned long long>(mid) * 104, 4)) return 0;
            if (v == id) return aPtr + static_cast<unsigned long long>(mid) * 104;
            if (v < id) lo = mid + 1; else hi = mid - 1;
        }
        return 0;
    };
    std::unordered_map<std::string, unsigned long long> tmpl, tmplType;
    std::vector<std::pair<unsigned, std::string>> missing;
    for (const auto& g : gs) {
        if (const unsigned long long row = find(g.first)) {
            tmpl.emplace(g.second, row);
            tmplType.emplace(g.second.substr(0, g.second.find(' ')), row);
            if (g.first == 0xAFFEB862u || g.first == 0x4A19048Du) missing.push_back(g);
        } else missing.push_back(g);
    }
    const auto camera = [](const std::string& t) -> unsigned {
        static const std::pair<const char*, unsigned> k[] = {{"belt", 0x53215604u}, {"holsters", 0x53215604u}, {"gunstraps", 0x6F58734Fu}, {"bag", 0x6F58734Fu}, {"backpack", 0x6F58734Fu},
            {"armor", 0x1D2C5001u}, {"helmet", 0x47D7C9DAu}, {"hairaccs", 0x851EBBD3u}, {"headphones", 0x851EBBD3u}, {"tagname", 0xD6F7C02Eu}, {"lights", 0x6F58734Fu}, {"towel", 0x857A36BBu}};
        for (const auto& e : k) if (t.compare(0, std::strlen(e.first), e.first) == 0) return e.second;
        return 0;
    };
    auto* mp = g_synthRows.load() ? new std::unordered_map<unsigned, unsigned char*>(*g_synthRows.load()) : new std::unordered_map<unsigned, unsigned char*>();
    auto* tmap = g_synthTmpl.load() ? new std::unordered_map<unsigned, unsigned>(*g_synthTmpl.load()) : new std::unordered_map<unsigned, unsigned>();
    int noTmpl = 0, masks = 0;
    std::unordered_map<unsigned, const std::vector<unsigned>*> likeOf;
    for (std::size_t i = 0; i < gs.size() && i < like.size(); ++i) likeOf.emplace(gs[i].first, &like[i]);
    for (const auto& g : missing) {
        if (mp->count(g.first)) continue;
        unsigned long long row = 0;
        if (auto k = likeOf.find(g.first); k != likeOf.end()) for (unsigned id : *k->second) if ((row = find(id)) != 0) break;
        auto t = tmpl.find(g.second);
        if (!row) row = t != tmpl.end() ? t->second : 0;
        if (!row) { auto u = tmplType.find(g.second.substr(0, g.second.find(' '))); row = u != tmplType.end() ? u->second : 0; }
        if (!row) { ++noTmpl; continue; }
        auto* c = static_cast<unsigned char*>(VirtualAlloc(nullptr, 104, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!c) break;
        if (!vicat::SnapRead(c, row, 104)) { VirtualFree(c, 0, MEM_RELEASE); continue; }
        std::memcpy(c + 0, &g.first, 4), std::memcpy(c + 16, &g.first, 4), std::memcpy(c + 48, &g.first, 4);
        if (const unsigned cam = camera(g.second)) std::memcpy(c + 20, &cam, 4);
        const unsigned long long key = (static_cast<unsigned long long>(g.first) << 32) | (g.first * 0x9E3779B1u);
        std::memcpy(c + 40, &key, 8);
        mp->emplace(g.first, c);
        { unsigned tid = 0; vicat::SnapRead(&tid, row, 4); tmap->emplace(g.first, tid); }
        masks += g.second.compare(0, 4, "mask") == 0;
    }
    g_synthTmpl.store(tmap, std::memory_order_release);
    g_synthRows.store(mp, std::memory_order_release);
    char b[200];
    std::snprintf(b, sizeof(b), "trainer: wardrobe copies: %zu garments, %zu without an item, %zu copies made (%d masks), %d with no same-type item to copy",
                  gs.size(), missing.size(), mp->size(), masks, noTmpl);
    shvi::api()->log(b);
    return static_cast<int>(mp->size());
}
void ItemDumpWrite() {
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return;
    std::string dir = path;
    dir = dir.substr(0, dir.find_last_of(char(92)) + 1);
    std::vector<std::pair<unsigned, std::string>> want;
    if (FILE* g = std::fopen((dir + "garments.txt").c_str(), "r")) {
        char line[256];
        while (std::fgets(line, sizeof(line), g)) {
            unsigned id = 0; char type[96] = {}, rig[16] = {};
            if (std::sscanf(line, "%x %95s %15s", &id, type, rig) == 3 && !std::strncmp(type, "mask", 4)) want.push_back({id, std::string(type) + " " + rig});
        }
        std::fclose(g);
    }
    FILE* f = std::fopen((dir + "itemdump.txt").c_str(), "w");
    if (!f) return;
    unsigned long long sz = 0;
    unsigned char* tb = vicat::TitleBase(&sz);
    unsigned long long db = 0;
    if (!tb || sz < 0xABB75A8ull || !vicat::SnapRead(&db, reinterpret_cast<unsigned long long>(tb) + 0xABB75A0ull, 8) || !db) { std::fprintf(f, "item database not found\n"); std::fclose(f); return; }
    unsigned char hdr[0x80] = {};
    vicat::SnapRead(hdr, db, sizeof(hdr));
    std::fprintf(f, "db %llX header:", db);
    for (int i = 0; i < 0x80; i += 8) { unsigned long long q; std::memcpy(&q, hdr + i, 8); std::fprintf(f, "%s+%02X=%llX", i % 32 ? " " : "\n  ", i, q); }
    unsigned long long aPtr = 0, bPtr = 0; unsigned short aN = 0, bN = 0;
    std::memcpy(&aPtr, hdr + 88, 8), std::memcpy(&aN, hdr + 96, 2), std::memcpy(&bPtr, hdr + 8, 8), std::memcpy(&bN, hdr + 16, 2);
    std::fprintf(f, "\ntable A %llX x %u (104 B)   table B %llX x %u (56 B)\n", aPtr, aN, bPtr, bN);
    auto find = [](unsigned long long base, unsigned n, unsigned stride, unsigned id) -> unsigned long long {
        int lo = 0, hi = static_cast<int>(n) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            unsigned v = 0;
            if (!vicat::SnapRead(&v, base + static_cast<unsigned long long>(mid) * stride, 4)) return 0;
            if (v == id) return base + static_cast<unsigned long long>(mid) * stride;
            if (v < id) lo = mid + 1; else hi = mid - 1;
        }
        return 0;
    };
    auto hex = [&](const char* tag, unsigned long long p, unsigned n) {
        std::vector<unsigned char> b(n);
        if (!vicat::SnapRead(b.data(), p, n)) { std::fprintf(f, "  %s %llX unreadable\n", tag, p); return; }
        std::fprintf(f, "  %s %llX:", tag, p);
        for (unsigned i = 0; i < n; i += 4) { unsigned d; std::memcpy(&d, b.data() + i, 4); std::fprintf(f, "%s%08X", i % 32 ? " " : "\n    ", d); }
        std::fprintf(f, "\n");
    };
    int items = 0, garmentsOnly = 0, shownNot = 0;
    for (auto& [id, what] : want) {
        const unsigned long long a = find(aPtr, aN, 104, id), b = find(bPtr, bN, 56, id);
        if (!a && !b) { ++garmentsOnly; if (shownNot++ < 6) std::fprintf(f, "%08X %s: NOT an item (no row in A or B)\n", id, what.c_str()); continue; }
        ++items;
        std::fprintf(f, "%08X %s: A %llX B %llX\n", id, what.c_str(), a, b);
        if (g_kitFindOrig) {
            if (void* k = g_kitFindOrig(0, id)) {
                hex("kit (80 B)", reinterpret_cast<unsigned long long>(k), 80);
                unsigned kn = 0; unsigned long long kp = 0;
                vicat::SnapRead(&kn, reinterpret_cast<unsigned long long>(k) + 60, 4), vicat::SnapRead(&kp, reinterpret_cast<unsigned long long>(k) + 64, 8);
                if (kp && kn && kn < 64) hex("kit parts (8 B each)", kp, kn * 8u);
            } else std::fprintf(f, "  no kit\n");
        }
        if (a) {
            hex("A row", a, 104);
            unsigned long long def = 0;
            if (vicat::SnapRead(&def, a + 8, 8) && def) {
                hex("A->def", def, 64);
                unsigned long long parts = 0; unsigned short pn = 0;
                vicat::SnapRead(&parts, def + 24, 8), vicat::SnapRead(&pn, def + 32, 2);
                if (parts && pn && pn < 64) hex("def parts (12 B each)", parts, pn * 12u);
            }
        }
        if (b) {
            hex("B row", b, 56);
            unsigned long long parts = 0; unsigned short pn = 0;
            vicat::SnapRead(&parts, b + 24, 8), vicat::SnapRead(&pn, b + 32, 2);
            if (parts && pn && pn < 64) hex("B parts (12 B each)", parts, pn * 12u);
        }
    }
    std::fprintf(f, "# mask garments: %zu, items %d, garment only %d\n", want.size(), items, garmentsOnly);
    std::fclose(f);
}
void WardCheckWrite() {
    char path[MAX_PATH] = {};
    HMODULE core = GetModuleHandleW(L"shvi_core.dll");
    if (!core || !GetModuleFileNameA(core, path, MAX_PATH)) return;
    std::string p = path;
    p = p.substr(0, p.find_last_of(char(92)) + 1) + (wardhook::askChar.load() == 0xD058819Fu ? "wardcheck-lucia.txt" : "wardcheck.txt");
    FILE* f = nullptr;
    if (fopen_s(&f, p.c_str(), "w") || !f) return;
    {
    std::lock_guard<std::mutex> l(g_chkMu);
    std::fprintf(f, "id\tseen\tknown\ttunable\tkit\toutfit\tfilter\tcategory\tprops\tcategoryhash\n");
    for (unsigned id : g_chkIds) {
        auto it = g_chkRows.find(id);
        WardRow w = it == g_chkRows.end() ? WardRow{} : it->second;
        std::fprintf(f, "%08x\t%d", id, w.seen);
        for (int a : w.ans) std::fprintf(f, "\t%d", a);
        std::fprintf(f, "\t%08X\n", w.cat);
    }
    }
    std::fprintf(f, "\n# wardpics: names / pictures given %u times, shown as worn %u times, kit property answered %u times\n", wardtabs::g_uiServed.load(), g_wornYes.load(), g_propForced.load());
    std::fprintf(f, "\n# added entries handed to the game: %u\n# wardvis: made visible %u times, tunable answered %u times\n", g_fakeServed.load(), g_visForced.load(), g_tunForced.load());
    {
        std::lock_guard<std::mutex> lf(g_fakeMu);
        unsigned distinct = 0;
        for (std::size_t k = 0; k < g_fakeIds.size() && k < g_servedIdx.size(); ++k) distinct += g_servedIdx[k].load() != 0;
        std::fprintf(f, "# served distinct %u of %zu\n", distinct, g_fakeIds.size());
        for (std::size_t k = 0; k < g_fakeIds.size() && k < g_servedIdx.size(); ++k) std::fprintf(f, "S %zu %08x %u\n", k, g_fakeIds[k], unsigned(g_servedIdx[k].load()));
    }
    {
        std::lock_guard<std::mutex> l(g_kitsMu);
        std::fprintf(f, "\n# wardscan body check: %u calls this run, %u while the wardrobe was checked, added items asked %u (yes %u); first refused:",
                     g_kitsAll.load(), g_kitsInWard.load(), g_kitsAddedAsked.load(), g_kitsAddedYes.load());
        for (unsigned k = 0; k < g_kitsNoN.load() && k < 40; ++k) std::fprintf(f, " %08x", g_kitsNo[k]);
        std::fprintf(f, "\n# anybody: items refused for your body %d, made fit with another model %d (models known %zu)\n",
                     g_kitsTried.load(), g_kitsSaved.load(), g_kitsHot.size());
    }
    ItemTraceWrite(f);
    std::fclose(f);
}
bool FromMenuLibrary() {
    static std::mutex mu;
    static std::vector<unsigned long long> said;
    for (unsigned long long t : vicat::StackThreads()) {
        unsigned long long fr = 0, fb = 0;
        if (!vicat::SnapRead(&fr, t + 0x48, 8) || !vicat::SnapRead(&fb, t + 0x40, 8)) continue;
        for (int left = 6; fr >= fb && left; fr -= 56, --left) {
            unsigned long long q[2] = {}, code = 0;
            unsigned h = 0;
            if (!vicat::SnapRead(q, fr, 16) || !vicat::SnapRead(&h, q[1] + 0x10, 4) || !vicat::SnapRead(&code, q[1] + 0xE8, 8)) break;
            if (h != 0x08D17348u) continue;
            const unsigned long long off = q[0] - code;
            std::lock_guard<std::mutex> l(mu);
            if (std::find(said.begin(), said.end(), off) == said.end() && said.size() < 40) {
                said.push_back(off);
                char b[120];
                std::snprintf(b, sizeof(b), "trainer: shop open: a list of the open screen is built at 08D17348:%llX", off);
                shvi::api()->log(b);
            }
            return true;
        }
    }
    return false;
}
void WardColl(void* ctx) {
    unsigned long long c[2] = {}, a[3] = {};
    const bool on = GetTickCount() < wardhook::unlockUntil.load() && vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) &&
                    vicat::SnapRead(a, c[0], 24) && (FromWardrobeList() || (wardhook::unlockShop.load() && FromMenuLibrary()));
    g_collOrig(ctx);
    if (!on) return;
    unsigned long long code = 0;
    if (OwnFrames(0x5E9D90u, 0x5E9FF2u, &code)) OwnPatch(code);
    int handle = -1, count = 0;
    if (!vicat::SnapRead(&handle, c[1], 4) || handle < 0 || !vicat::SnapRead(&count, a[2], 4) || count < 0 || count > 20000) return;
    std::vector<unsigned> real;
    for (int i = 0; i < count; ++i) {
        alignas(16) unsigned char out[0x80] = {};
        std::uint64_t args[4] = {static_cast<std::uint64_t>(handle), static_cast<std::uint64_t>(i), reinterpret_cast<std::uint64_t>(out), 0}, ret[4] = {};
        WardCtx k{};
        k.args = args, k.ret = ret, k.argc = 3;
        g_itemOrig(&k);
        if (ret[0] & 0xFF) {
            real.push_back(*reinterpret_cast<unsigned*>(out + 0x10));
            if (real.size() == 1) std::memcpy(g_fakeTpl, out, 0x40);
        }
    }
    std::sort(real.begin(), real.end());
    std::lock_guard<std::mutex> lock(g_fakeMu);
    g_fakeIds.clear();
    {
        std::lock_guard<std::mutex> l2(wardhook::unlockMu);
        for (unsigned id : wardhook::unlockIds)
            if (!std::binary_search(real.begin(), real.end(), id)) g_fakeIds.push_back(id);
    }
    {
        std::lock_guard<std::mutex> l(g_chkMu);
        g_chkIds = g_fakeIds;
        std::sort(g_chkIds.begin(), g_chkIds.end());
        g_wardIds.store(new std::vector<unsigned>(g_chkIds), std::memory_order_release);
        g_chkRows.clear();
    }
    if (kItemWatch) g_chkUntil.store(GetTickCount() + 90000, std::memory_order_release);
    static std::atomic<bool> wroteOnce[2] = {};
    if (kItemWatch && !wroteOnce[wardhook::askChar.load() == 0xD058819Fu].exchange(true)) {
        WardTreeDump();
        std::thread([] { Sleep(95000); WardCheckWrite(); ItemDumpWrite(); { char sb[96]; std::snprintf(sb, sizeof(sb), "trainer: wardrobe copies: the game asked for a copy %u times; made visible %u times, tunables %u", g_synthServed.load(), g_visForced.load(), g_tunForced.load()); shvi::api()->log(sb); }
            { std::string m = "trainer: kit lookups: " + std::to_string(g_kitCalls.load()) + " calls, " + std::to_string(g_kitMiss.load()) + " store-0 misses, " + std::to_string(g_kitOurs.load()) + " of them ours, " +
                std::to_string(g_kitNoTmpl.load()) + " ours with no template kit (misses per store";
              for (unsigned v : g_kitStores) m += " " + std::to_string(v);
              m += "); first missed ids:";
              const auto* tm = g_synthTmpl.load();
              for (unsigned i = 0; i < g_kitMissN.load(); ++i) { char b[24]; std::snprintf(b, sizeof(b), " %08X%s", g_kitMissIds[i], tm && tm->count(g_kitMissIds[i]) ? "*" : ""); m += b; }
              shvi::api()->log(m.c_str()); } shvi::api()->log("trainer: wardrobe check written to wardcheck.txt + itemdump.txt (once per run)"); }).detach();
    }
    g_fakeHandle = handle, g_fakeReal = static_cast<unsigned>(count);
    for (auto& sb : g_servedIdx) sb.store(0);
    const int total = count + static_cast<int>(g_fakeIds.size());
    vicat::SnapRead(reinterpret_cast<void*>(a[2]), reinterpret_cast<unsigned long long>(&total), 4);
    wardhook::unlockOn.store(g_fakeHandle);
    char b[140];
    std::snprintf(b, sizeof(b), "trainer: UNLOCKED WARDROBE list: %d owned, %zu added (collection %d)", count, g_fakeIds.size(), handle);
    shvi::api()->log(b);
}
void WardItem(void* ctx) {
    if (wardhook::unlockOn.load(std::memory_order_relaxed) >= 0 && GetTickCount() < wardhook::unlockUntil.load(std::memory_order_relaxed)) {
        unsigned long long c[2] = {}, a[3] = {};
        if (vicat::SnapRead(c, reinterpret_cast<unsigned long long>(ctx), 16) && vicat::SnapRead(a, c[0], 24)) {
            std::lock_guard<std::mutex> lock(g_fakeMu);
            const unsigned i = static_cast<unsigned>(a[1]);
            if (static_cast<int>(a[0]) == g_fakeHandle && i >= g_fakeReal && i - g_fakeReal < g_fakeIds.size()) {
                unsigned char out[0x40] = {};
                const unsigned id = g_fakeIds[i - g_fakeReal];
                std::memcpy(out + 0x14, g_fakeTpl + 0x14, 0x40 - 0x14);
                std::memcpy(out + 0x10, &id, 4);
                out[0x28] = 0;
                const std::uint64_t yes = 1;
                vicat::SnapRead(reinterpret_cast<void*>(a[2]), reinterpret_cast<unsigned long long>(out), sizeof(out));
                vicat::SnapRead(reinterpret_cast<void*>(c[1]), reinterpret_cast<unsigned long long>(&yes), 8);
                g_fakeServed.fetch_add(1, std::memory_order_relaxed);
                if (i - g_fakeReal < g_servedIdx.size()) { auto& sb = g_servedIdx[i - g_fakeReal]; if (sb.load() < 250) sb.fetch_add(1); }
                return;
            }
        }
    }
    g_itemOrig(ctx);
}
void InstallWardHooks() {
    static constexpr std::uint32_t kOpen = 0x044D0BF0u, kPrompt = 0x03E909E0u;
    static constexpr unsigned char kOpenBytes[16] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x89, 0xce,
                                                     0xe8, 0xa3, 0x77, 0xa4, 0x01, 0x48, 0x85, 0xc0};
    static constexpr unsigned char kPromptBytes[16] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79,
                                                       0x10, 0x00, 0x48, 0x89, 0xce, 0x78, 0x36, 0x48};
    unsigned long long size = 0;
    unsigned char* base = vicat::TitleBase(&size);
    if (!base || size < kOpen + 16 || std::memcmp(base + kOpen, kOpenBytes, 16) != 0) {
        wardhook::installed.store(-1);
        shvi::api()->log("trainer: wardrobe hooks: game build differs, not hooked");
        return;
    }
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) { wardhook::installed.store(-1); return; }
    static constexpr unsigned char kTimer[16] = {0x56, 0x48, 0x83, 0xec, 0x20, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xce, 0x78, 0x14, 0xe8, 0xed};
    {
        char mb[80];
        std::snprintf(mb, sizeof(mb), "trainer: mechanic open hooks: %d of 5", InstallMechAskHooks(base, size));
        shvi::api()->log(mb);
    }
    if (size > 0x03E857E0u && std::memcmp(base + 0x03E857D0u, kTimer, 14) == 0 &&
        MH_CreateHook(base + 0x03E857D0u, reinterpret_cast<void*>(&WardTimer), reinterpret_cast<void**>(&g_timerOrig)) == MH_OK &&
        vyhook::On(base + 0x03E857D0u) == MH_OK)
        wardhook::askReady.store(1);
    static constexpr unsigned char kStep[14] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x1E};
    if (size > 0x03E87E10u && std::memcmp(base + 0x03E87DD0u, kStep, 14) == 0 &&
        MH_CreateHook(base + 0x03E87DD0u, reinterpret_cast<void*>(&StudioFrame), reinterpret_cast<void**>(&g_studioOrig)) == MH_OK && vyhook::On(base + 0x03E87DD0u) == MH_OK)
        g_studioReady = true;
    {
        static constexpr unsigned char kCam1[20] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x30, 0x01, 0x00, 0x00, 0xC5, 0x78, 0x29};
        static constexpr unsigned char kCam2[20] = {0x56, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x00, 0x00, 0x00, 0xC5, 0x78, 0x29, 0xB4, 0x24, 0xA0, 0x00, 0x00, 0x00, 0xC5, 0x78};
        static constexpr unsigned char kTile[8] = {0x00, 0x00, 0x00, 0x42, 0x00, 0x00, 0x00, 0x42};
        if (g_studioReady && std::memcmp(base + 0x03222D50u, kCam1, 20) == 0 && std::memcmp(base + 0x03220C70u, kCam2, 20) == 0 && std::memcmp(base + 0x06159C90u, kTile, 8) == 0 &&
            MH_CreateHook(base + 0x03222D50u, reinterpret_cast<void*>(&StudioCam1), reinterpret_cast<void**>(&g_studioCam1)) == MH_OK && vyhook::On(base + 0x03222D50u) == MH_OK && StudioHookCam2(base + 0x03220C70u))
            wardhook::phCam.store(true);
        shvi::api()->log(wardhook::phCam.load() ? "trainer: photo studio: its camera is free" : "trainer: photo studio: its camera stays limited (hook FAILED)");
    }
    {
        static constexpr unsigned char kStep2[20] = {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x7C, 0x24, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x89, 0xF9};
        static constexpr unsigned char kFind[14] = {0x85, 0xC9, 0x78, 0x2F, 0x48, 0x8B, 0x15, 0x05, 0x88, 0xF2, 0x07, 0x89, 0xC8, 0xC1};
        wardhook::fcStep.base = reinterpret_cast<unsigned long long>(base);
        wardhook::fcStep.resolve = reinterpret_cast<void* (*)(unsigned)>(base + 0x01B3A9E0u);
        if (size > 0x061D0000u && std::memcmp(base + 0x0157B8D0u, kStep2, 20) == 0 && std::memcmp(base + 0x01B3A9E0u, kFind, 14) == 0 &&
            MH_CreateHook(base + 0x0157B8D0u, reinterpret_cast<void*>(&FcCamStep), reinterpret_cast<void**>(&g_fcStepOrig)) == MH_OK && vyhook::On(base + 0x0157B8D0u) == MH_OK)
            wardhook::fcStep.ready = true;
        shvi::api()->log(wardhook::fcStep.ready.load() ? "trainer: free camera step: ok" : "trainer: free camera step: hook FAILED, it moves with the menu's ticks");
    }
    {
        static constexpr unsigned char kJob[34] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x71, 0x10, 0x65, 0x48, 0x8B, 0x14, 0x25, 0x58, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x86, 0xA0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x3A, 0x48, 0x89, 0x87, 0x98, 0x10};
        if (size > 0x02571000u && std::memcmp(base + 0x025705C0u, kJob, sizeof(kJob)) == 0 &&
            MH_CreateHook(base + 0x025705C0u, reinterpret_cast<void*>(&BodyJob), reinterpret_cast<void**>(&g_bodyJob)) == MH_OK && vyhook::On(base + 0x025705C0u) == MH_OK)
            bodygate::ready.store(true);
        shvi::api()->log(bodygate::ready.load() ? "trainer: character switch gate: ok" : "trainer: character switch gate: FAILED");
    }
    {
        static constexpr unsigned char kZoom[34] = {0xC7, 0x81, 0x54, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC5, 0xFA, 0x10, 0x0D, 0x26, 0x7A, 0xF4, 0x01, 0xC5, 0xE8, 0x57, 0xD2, 0xC5, 0xF8, 0x28, 0x81, 0xA0, 0x49, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0x81};
        if (size > 0x04213000u && std::memcmp(base + 0x04212220u, kZoom, sizeof(kZoom)) == 0) {
            auto* slot = reinterpret_cast<void* volatile*>(base + 0x065B61A0u);
            DWORD old = 0;
            if (*slot == base + 0x04212220u && VirtualProtect(const_cast<void**>(slot), 8, PAGE_READWRITE, &old)) {
                g_zoomOrig = reinterpret_cast<StudioCamFn>(base + 0x04212220u);
                InterlockedExchangePointer(slot, reinterpret_cast<void*>(&ZoomStep));
                VirtualProtect(const_cast<void**>(slot), 8, old, &old);
                zoomhook::ready.store(true);
            }
        }
        shvi::api()->log(zoomhook::ready.load() ? "trainer: aiming zoom hook: ok" : "trainer: aiming zoom hook: FAILED");
    }
    static constexpr unsigned char kSky[18] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x74, 0x24};
    static constexpr unsigned char kSnow[16] = {0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x10, 0x05, 0xDC, 0x93, 0xBD, 0x08, 0xC5, 0xF0, 0x57, 0xC9};
    static constexpr unsigned char kTable[7] = {0x48, 0x8D, 0x15, 0x54, 0xF1, 0x89, 0x05}, kWet[8] = {0xC5, 0xFA, 0x11, 0x05, 0x28, 0x13, 0xCB, 0x06}, kPud[8] = {0xC5, 0xFA, 0x11, 0x05, 0xCC, 0x0A, 0xCB, 0x06};
    if (size > 0x0AB4A340u && std::memcmp(base + 0x052A9590u + 6, kSky + 6, 12) == 0 && (base[0x052A9590u] == 0xE9 || std::memcmp(base + 0x052A9590u, kSky, 6) == 0) && std::memcmp(base + 0x01F6D020u, kSnow, 16) == 0 && std::memcmp(base + 0x052A9BE5u, kTable, 7) == 0 &&
        std::memcmp(base + 0x03E950E0u, kWet, 8) == 0 && std::memcmp(base + 0x03E95940u, kPud, 8) == 0 &&
        MH_CreateHook(base + 0x052A9590u, reinterpret_cast<void*>(&SkyFrame), reinterpret_cast<void**>(&g_skyOrig)) == MH_OK && vyhook::On(base + 0x052A9590u) == MH_OK)
        skyhook::ready.store(true);
    shvi::api()->log(skyhook::ready.load() ? "trainer: weather sliders hook: ok" : "trainer: weather sliders hook: FAILED");
    bodycam::g_ready.store(PictureHook(base, size));
    shvi::api()->log(bodycam::g_ready.load() ? "trainer: bodycam: ok" : "trainer: bodycam: FAILED, the view does not move");
    skyhook::rainReady.store(RainHook(base, size));
    shvi::api()->log(skyhook::rainReady.load() ? "trainer: photo studio rain: ok" : "trainer: photo studio rain: FAILED, the rain stands still with the time");
    skyhook::liveReady.store(LiveHook(base, size));
    shvi::api()->log(skyhook::liveReady.load() ? "trainer: photo studio rain and hair: ok" : "trainer: photo studio rain and hair: FAILED, no rain while time runs");
    shvi::api()->log(g_studioReady ? "trainer: photo studio hook: ok" : "trainer: photo studio hook: FAILED, its buttons can't be hidden");
    shvi::api()->log(wardhook::askReady.load() ? "trainer: wardrobe timer hook: ok" : "trainer: wardrobe timer hook: FAILED");
    static constexpr unsigned char kColl[14] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xce, 0x78};
    if (std::memcmp(base + 0x03E89D00u, kColl, 14) == 0 && std::memcmp(base + 0x03E8A640u, kColl, 14) == 0 &&
        MH_CreateHook(base + 0x03E8A640u, reinterpret_cast<void*>(&WardItem), reinterpret_cast<void**>(&g_itemOrig)) == MH_OK &&
        MH_CreateHook(base + 0x03E89D00u, reinterpret_cast<void*>(&WardColl), reinterpret_cast<void**>(&g_collOrig)) == MH_OK &&
        vyhook::On(base + 0x03E8A640u) == MH_OK && vyhook::On(base + 0x03E89D00u) == MH_OK)
        wardhook::unlockReady.store(1);
    shvi::api()->log(wardhook::unlockReady.load() ? "trainer: wardrobe list hooks: ok" : "trainer: wardrobe list hooks: FAILED");
    {
        static constexpr unsigned char kTid[10] = {0x56, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8d, 0x74, 0x24, 0x2c};
        static constexpr unsigned char kExit[13] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xce};
        if (size > 0x04461300u && std::memcmp(base + 0x011712A0u, kTid, 10) == 0 && std::memcmp(base + 0x04461290u, kExit, 13) == 0) {
            g_curTid = reinterpret_cast<int (*)()>(base + 0x011712A0u);
            g_reqExitNative = reinterpret_cast<void (*)(void*)>(base + 0x04461290u);
            wardhook::endThread = &EndShopThread;
        }
        shvi::api()->log(g_curTid ? "trainer: mechanic end-shop calls: ok" : "trainer: mechanic end-shop calls: FAILED (game build differs)");
    }
    {
        int got = 0;
        const std::pair<unsigned, std::pair<void*, NativeFn*>> hs[2] = {{0x04BCF540u, {reinterpret_cast<void*>(&CjpDetour), &g_cjpOrig}},
                                                                         {0x04BCF5A0u, {reinterpret_cast<void*>(&CjrDetour), &g_cjrOrig}}};
        for (const auto& hk : hs) {
            unsigned char* at = base + hk.first;
            bool shape = false;
            for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
            if (shape && MH_CreateHook(at, hk.second.first, reinterpret_cast<void**>(hk.second.second)) == MH_OK && vyhook::On(at) == MH_OK) ++got;
        }
        char tb[80];
        std::snprintf(tb, sizeof(tb), "trainer: mechanic tab recorder: %d of 2", got);
        shvi::api()->log(tb);
        unsigned char* at = base + 0x04A85CC0u;
        bool shape = false;
        for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
        const bool st = shape && MH_CreateHook(at, reinterpret_cast<void*>(&ShopTypesDetour), reinterpret_cast<void**>(&g_shopTypesOrig)) == MH_OK && vyhook::On(at) == MH_OK;
        shvi::api()->log(st ? "trainer: mechanic parts counter: on" : "trainer: mechanic parts counter: FAILED");
        at = base + 0x04A84430u, shape = false;
        for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
        const bool sc = shape && MH_CreateHook(at, reinterpret_cast<void*>(&SlotItemsDetour), reinterpret_cast<void**>(&g_slotItemsOrig)) == MH_OK && vyhook::On(at) == MH_OK;
        shvi::api()->log(sc ? "trainer: mechanic slot counter: on" : "trainer: mechanic slot counter: FAILED");
        int crGot = 0;
        const std::pair<unsigned, std::pair<void*, NativeFn*>> crs[2] = {{0x03216F20u, {reinterpret_cast<void*>(&CrStartDetour), &g_crStartOrig}},
                                                                          {0x03217170u, {reinterpret_cast<void*>(&CrUpdateDetour), &g_crUpdateOrig}}};
        static constexpr unsigned char kCrHead[9] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec};
        for (const auto& hk : crs) {
            unsigned char* p = base + hk.first;
            if (std::memcmp(p, kCrHead, sizeof(kCrHead)) == 0 && MH_CreateHook(p, hk.second.first, reinterpret_cast<void**>(hk.second.second)) == MH_OK && vyhook::On(p) == MH_OK) ++crGot;
        }
        wardhook::camMark = &CrMark;
        wardhook::wheelFollow = &WheelFollow;
        wardhook::plateFollow = &PlateFollow;
        {
            static const struct { unsigned rva; unsigned char head[9]; void* fn; } kB[3] = {
                {0x02F5A3D0u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0xf6, 0x41, 0x2c}, reinterpret_cast<void*>(&BrainCheckDetour<0>)},
                {0x02F5A390u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xd7}, reinterpret_cast<void*>(&BrainCheckDetour<1>)},
                {0x02F59F80u, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x4c, 0x89, 0xc6}, reinterpret_cast<void*>(&BrainCheckDetour<2>)}};
            int got = 0;
            for (int k = 0; k < 3; ++k) {
                unsigned char* p = base + kB[k].rva;
                if (std::memcmp(p, kB[k].head, 9) == 0 && MH_CreateHook(p, kB[k].fn, reinterpret_cast<void**>(&g_brainOrig[k])) == MH_OK && vyhook::On(p) == MH_OK) ++got;
            }
            wardhook::brainHooks.store(got);
            char bb[80];
            std::snprintf(bb, sizeof(bb), "trainer: map script check hooks: %d of 3", got);
            shvi::api()->log(bb);
            static constexpr unsigned char kSs[8] = {0x56, 0x48, 0x83, 0xec, 0x20, 0x4c, 0x8b, 0x05};
            unsigned char* ps = base + 0x029DE990u;
            const bool ss = std::memcmp(ps, kSs, sizeof(kSs)) == 0 && MH_CreateHook(ps, reinterpret_cast<void*>(&ScriptStartDetour), reinterpret_cast<void**>(&g_ssOrig)) == MH_OK &&
                            vyhook::On(ps) == MH_OK;
            wardhook::mechOp = &mechown::Op;
            if (ss) wardhook::shopKeep = &ShopKeep, wardhook::shopStart = &ShopStartHere, g_ssBase = base, wardhook::dumpShopArg = &DumpShopArg;
            if (ss) PacksOutInstall(base);
            wardhook::askRootsLog = &AskRootsLog;
            wardhook::shootAny = &shootany::Set, wardhook::noCombatTag = &shootany::WeaponsAnywhere, wardhook::zoneNow = &shootany::ZoneNow, wardhook::detonateNote = &shootany::DetonateNote;
            wardtabs::Install(base);
            wardhook::shopClosed = &ShopGateLog;
            WornInstall(base);
            mechforce::Install(base);
            shvi::api()->log(ss ? "trainer: script start hook: on" : "trainer: script start hook: FAILED (bytes differ)");
        }
        char cb[80];
        std::snprintf(cb, sizeof(cb), "trainer: mechanic camera request hooks: %d of 2", crGot);
        shvi::api()->log(cb);
    }
    if (true) {
        static constexpr unsigned char kFind[11] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x89, 0xd6, 0x48, 0x89, 0xcf};
        unsigned char* at = base + 0x00B1ED80u;
        const bool ok = size > 0x00B1EE00u && std::memcmp(at, kFind, 11) == 0 &&
                        MH_CreateHook(at, reinterpret_cast<void*>(&ItemFindHook), reinterpret_cast<void**>(&g_itemFindOrig)) == MH_OK && vyhook::On(at) == MH_OK;
        shvi::api()->log(ok ? "trainer: wardrobe item copies hook: ok" : "trainer: wardrobe item copies hook: FAILED (game build differs)");
    }
    if (false) {
        static constexpr unsigned char kKit[10] = {0x0f, 0xb6, 0xc1, 0x48, 0x8d, 0x0c, 0x40, 0xc1, 0xe1, 0x04};
        unsigned char* at = base + 0x03E479A0u;
        const bool ok = size > 0x03E479C0u && std::memcmp(at, kKit, 10) == 0 &&
                        MH_CreateHook(at, reinterpret_cast<void*>(&KitFindHook), reinterpret_cast<void**>(&g_kitFindOrig)) == MH_OK && vyhook::On(at) == MH_OK;
        if (!ok) g_kitFindOrig = nullptr;
        shvi::api()->log(ok ? "trainer: wardrobe kit copies hook: ok" : "trainer: wardrobe kit copies hook: FAILED (game build differs)");
    }
    GsSaleHooks(base, size); GsPartsHook(base, size);
    LimitHooks(base, size);
    FoodHook(base, size);
    ThrowHooks(base, size);
    BankHook(base, size);
    EntPlaceHook(base, size);
    mapfix::Install(base, size);
    {
        unsigned char* at = base + 0x03E85BC0u;
        bool shape = false;
        for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
        const bool ok = shape && MH_CreateHook(at, reinterpret_cast<void*>(&KitsHook), reinterpret_cast<void**>(&g_kitsOrig)) == MH_OK && vyhook::On(at) == MH_OK;
        shvi::api()->log(ok ? "trainer: wardrobe any-body hook: ok" : "trainer: wardrobe any-body hook: FAILED (game build differs)");
    }
    {
        unsigned char* at = base + 0x044CB930u;
        bool shape = false;
        for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
        if (!shape || MH_CreateHook(at, reinterpret_cast<void*>(&WardVisible), reinterpret_cast<void**>(&g_visOrig)) != MH_OK || vyhook::On(at) != MH_OK)
            shvi::api()->log("trainer: wardrobe visible hook: FAILED");
        wardhook::report = &OwnRestore;
        wardhook::waitLonger = &WaitPatch, wardhook::waitPace = &WaitPace;
        wardhook::waitBack = &WaitRestore;
        wardhook::keepOutfits = &KeepOutfits;
        wardhook::gunShopLists = &wardtabs::GunShopLists;
        wardhook::gsItem = &wardtabs::GunShopItem, wardhook::gsGunOk = &wardtabs::GunShopGun, wardhook::gsRename = &wardtabs::GunShopRename, wardhook::gsBundle = &wardtabs::GunShopBundle;
        wardhook::studioOpen = &StudioOpen;
        wardhook::ownFind = &OwnFind, wardhook::ownLookOf = &OwnLookOf, wardhook::ownLookGet = &OwnLookGet;
    }
    MechHooks(base, size);
    MechSizeInstall(base, size);
    FittedInstall(base, size);
    LinkedInstall(base, size);
    CarWheelInstall(base, size);
    LampInstall(base, size);
    mechplace::Install(base, size);
    wardhook::seaDepthInstall = &seadepth::Install;
    wardhook::seaClearInstall = &seadepth::InstallColour;
    {
        static constexpr unsigned char kHead[16] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x3C};
        unsigned char* at = base + 0x04A84790u;
        const bool on = g_mechSizeBase && size > 0x04A847A0u && !std::memcmp(at, kHead, sizeof(kHead)) &&
                        MH_CreateHook(at, reinterpret_cast<void*>(&ModListDetour), reinterpret_cast<void**>(&g_modListOrig)) == MH_OK && vyhook::On(at) == MH_OK;
        wardtabs::g_mechSectOn.store(on);
        shvi::api()->log(on ? "trainer: mechanic sections: on" : "trainer: mechanic sections: OFF, the tabs stay one long list");
    }
    static constexpr unsigned char kCond[24] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xce, 0x78, 0x2f, 0x48, 0x8d, 0x3d, 0x8a, 0x37, 0x5d, 0x06, 0x48, 0x89};
    if (size > 0x04500D60u && std::memcmp(base + 0x04500D40u, kCond, 24) == 0 &&
        MH_CreateHook(base + 0x04500D40u, reinterpret_cast<void*>(&CondSettings), reinterpret_cast<void**>(&g_condOrig)) == MH_OK &&
        vyhook::On(base + 0x04500D40u) == MH_OK)
        condhook::ready.store(1);
    shvi::api()->log(condhook::ready.load() ? "trainer: player stats hook: ok" : "trainer: player stats hook: FAILED");
    {
        static void (*const kFn[7])(void*) = {&WardCheck<0>, &WardCheck<1>, &WardCheck<2>, &WardCheck<3>, &WardCheck<4>, &WardCheck<5>, &WardCheck<6>};
        int hooked = 0;
        for (int i = 0; i < 7; ++i) {
            unsigned char* at = base + g_chk[i].rva;
            bool shape = false;
            for (int j = 0; j < 14; ++j) shape |= at[j] == 0x83 && at[j + 1] == 0x79 && at[j + 2] == 0x10;
            shape |= at[0] == 0xE9;
            if (!shape || MH_CreateHook(at, reinterpret_cast<void*>(kFn[i]), reinterpret_cast<void**>(&g_chk[i].orig)) != MH_OK || vyhook::On(at) != MH_OK) g_chk[i].orig = nullptr, ++hooked;
        }
        char hb[96];
        std::snprintf(hb, sizeof(hb), "trainer: wardrobe check log: %d of 7 checks watched", 7 - hooked);
        shvi::api()->log(hb);
        HookItemTrace(base, std::make_integer_sequence<int, kTraceN>{});
    }
    int got = 0;
    if (MH_CreateHook(base + kOpen, reinterpret_cast<void*>(&WardOpen), reinterpret_cast<void**>(&g_openOrig)) == MH_OK &&
        vyhook::On(base + kOpen) == MH_OK)
        got = 1;
    if (got && size >= kPrompt + 16 && std::memcmp(base + kPrompt, kPromptBytes, 16) == 0 &&
        MH_CreateHook(base + kPrompt, reinterpret_cast<void*>(&WardPrompt), reinterpret_cast<void**>(&g_promptOrig)) == MH_OK &&
        vyhook::On(base + kPrompt) == MH_OK)
        got = 2;
    moviehook::Install(base, size);
    if (got == 2) {
        const int scene = InstallSceneHooks(base, size);
        char b[120];
        std::snprintf(b, sizeof(b), "trainer: wardrobe scene hooks: %d of %d", scene, kSceneCount);
        shvi::api()->log(b);
        if (scene >= 1) got = 3;
    }
    wardhook::installed.store(got ? got : -1);
    shvi::api()->log(got >= 2 ? "trainer: wardrobe hooks: open + prompt hooked" : got == 1 ? "trainer: wardrobe hooks: open hooked (prompt not)"
                       : "trainer: wardrobe hooks: FAILED");
}
}

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* a) {
    if (!shvi_api_compatible(a)) return SHVI_E_ABI_MISMATCH;
    shvi::api() = a;
    int rc = a->keyboard_register(&OnKey, &g_input);
    if (rc != SHVI_OK) return rc;
    vyaddons::Start(a);
    return a->script_register(SHVI_THIS_MODULE, ScriptMain, nullptr);
}
