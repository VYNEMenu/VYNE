// SPDX-License-Identifier: GPL-3.0-or-later
// VYNE's drawn effects (the glow of Focus vision, cracks, portals, beam, funnel) on PengVIn. On Windows
// ../../src/core/worldfx_d3d12.cpp paints them into the title's picture on the title's own device. Here
// src/worldfx.rs draws them on a small Vulkan device of the port's own, and PengVIn lays the pictures over the
// title's, under the menu. It works with every upscaler, as it needs nothing from the title's renderer.
//
// Such a picture is some milliseconds late, so it slides when the camera turns, and only people and vehicles hide it.
// Where PengVIn runs the upscaler itself, `InFrame` draws in the title's own frame instead, before it is scaled up.
//
// Four threads meet here, all through g_mu:
//   the script tick   Submit: what to draw, and where the camera is
//   Drawer            draws the newest of them and hands the card's work to Finisher, which waits for the picture
//   PengVIn's present Provide: shows the picture drawn for the tick this frame of the title was made in
//   Reader            the title's own picture, read back now and then: how bright it is, how many milliseconds it is
//                     behind the script, and what is seen out of a portal
#include <vyne_compat.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "core/log.h"
#include "core/worldfx.h"
#include "vyne.h"

// src/worldfx.rs
struct FxJob {
    std::uint32_t rect[4], corners, covers, storm, fresh;
    float near_;
};
extern "C" {
bool vyfx_probe(char *out, std::size_t cap);
void *vyfx_open(const std::uint16_t *shapes, std::size_t n, char *out, std::size_t cap);
void vyfx_close(void *);
void vyfx_rest(void *);
std::uint8_t *vyfx_memory(void *, std::uint32_t slot, std::uint32_t w, std::uint32_t h, std::uint32_t corners, char *out, std::size_t cap);
bool vyfx_draw(void *, std::uint32_t slot, const FxJob *, void **waiter, char *out, std::size_t cap);
const std::uint8_t *vyfx_wait(void *waiter);
// src/worldfx_frame.rs
void vyin_shapes(const std::uint16_t *shapes, std::size_t n);
std::uint8_t *vyin_memory(const pengvin_pre_upscale_frame_t *frame, std::uint32_t corners);
bool vyin_draw(const pengvin_pre_upscale_frame_t *frame, const FxJob *);
void vyin_stop();
void vhshim_image(std::uintptr_t *base, std::size_t *size);
}

namespace shvi::worldfx {
namespace {
constexpr std::uint32_t kMostVerts = 450000, kMostCovers = 300000, kMostMarks = 48;
constexpr int kStrips = 512, kSlots = 3;
constexpr double kStale = 350.0;            // a picture this old is not shown: the title is paused or loading
constexpr std::uint32_t kMostRows = 1080;   // an effect is drawn at most this high and scaled up
constexpr std::uint32_t kLeastRows = 480;   // and at least this high on a card that is slow or busy
constexpr double kOld = 900.0;              // a picture that came late is shown up to this age
// src/worldfx.rs
constexpr std::uint32_t kSceneW = 320, kSceneH = 180, kViewW = 1024, kViewH = 576;
constexpr std::size_t kMarksAt = 4096, kSceneAt = kMarksAt + 64 * 64, kViewAt = kSceneAt + kSceneW * kSceneH * 4,
                      kVertsAt = kViewAt + kViewW * kViewH * 4 * 2;

double NowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Camera { double t = 0; float at[3]{}, right[3]{}, up[3]{}, ahead[3]{}, scale[2]{1, 1}, near_ = 0; };
struct Picture {
    std::uint64_t number = 0;
    std::uint32_t w = 0, h = 0;
    float place[4]{0, 0, 1, 1};
    Camera cam;
    std::vector<std::uint8_t> bytes;
};
struct Entry {
    Camera cam; Look look{}; int eye_ticks = 0; std::uint64_t seq = 0;
    bool taken = false, nothing = false;
    std::shared_ptr<Picture> picture;
    std::vector<Vert> all, covers; std::vector<Mark> marks;
};
using EntryP = std::shared_ptr<Entry>;

struct Portal4 { float at[3], on, n[3], wide, r[3], high, u[3], age, colour[3], seen, eye[3], far_, cam[3][4], ground, see, unused[2]; };
struct Consts {
    float size[2], scale[2], right[3], time, up[3]; std::uint32_t marks; float back[3], people, map[4], fill, shine, white, linear;
    float storm[3], storm_on, storm_turn, storm_high, storm_much, unused1, storm_see[4], beam_see[4], beam[3], beam_words[9], beam_colour[3], beam_on;
    Portal4 portals[2];
    float grab[3][4];
};
static_assert(sizeof(Portal4) == 160 && offsetof(Consts, portals) == 224 && offsetof(Consts, grab) == 544 && sizeof(Consts) == 592);

// From worldfx_d3d12.cpp, for pictures read back further apart.
struct Delay {
    static constexpr int kMany = 48; static constexpr double kStep = 4.0;
    double now = 45.0, wrong[kMany]{}, much = 0;
    std::array<float, kStrips> last{}; double last_at = 0; bool have = false;

    static bool At(const std::deque<Camera>& cams, double t, Camera& out);
    static bool Shift(const std::array<float, kStrips>& a, const std::array<float, kStrips>& b, float& by) {
        constexpr int kReach = 60; float cost[2 * kReach + 1]; int best = 0; double sum = 0;
        for (int s = -kReach; s <= kReach; ++s) {
            float c = 0, mean = 0; int n = 0;
            const auto each = [&](int from, int to, auto&& f) { for (int i = from; i < to; ++i) f(i); };
            const auto both = [&](auto&& f) { each(kReach, 200, f), each(312, kStrips - kReach, f); };
            both([&](int i) { mean += b[static_cast<std::size_t>(i + s)] - a[static_cast<std::size_t>(i)], ++n; });
            mean /= static_cast<float>(n);
            both([&](int i) { c += std::fabs(b[static_cast<std::size_t>(i + s)] - a[static_cast<std::size_t>(i)] - mean); });
            cost[s + kReach] = c, sum += c;
            if (c < cost[best]) best = s + kReach;
        }
        if (best == 0 || best == 2 * kReach || cost[best] > 0.45 * sum / (2 * kReach + 1)) return false;
        const float l = cost[best - 1], m = cost[best], r = cost[best + 1], bend = l - 2 * m + r;
        by = static_cast<float>(best - kReach) + (bend > 1e-6f ? std::clamp(0.5f * (l - r) / bend, -0.5f, 0.5f) : 0.0f);
        return true;
    }
    void Learn(const std::array<float, kStrips>& strip, double at, const std::deque<Camera>& cams) {
        float by = 0;
        if (have && at > last_at && at - last_at < 250.0 && Shift(last, strip, by)) {
            double said[kMany], most = std::fabs(by); bool all = true;
            for (int k = 0; k < kMany && all; ++k) {
                Camera o, n;
                all = At(cams, last_at - k * kStep, o) && At(cams, at - k * kStep, n);
                if (!all) break;
                const float x = o.ahead[0] * n.right[0] + o.ahead[1] * n.right[1] + o.ahead[2] * n.right[2], z = o.ahead[0] * n.ahead[0] + o.ahead[1] * n.ahead[1] + o.ahead[2] * n.ahead[2];
                said[k] = z > 0.5f ? x / z * n.scale[0] * kStrips / 2 : 1e3;
                most = std::max(most, std::min(60.0, std::fabs(said[k])));
            }
            if (all && most > 1.2) {
                for (int k = 0; k < kMany; ++k) wrong[k] = wrong[k] * 0.985 + std::min(400.0, (said[k] - by) * (said[k] - by));
                much = much * 0.985 + 1;
                int best = 0; double worst = 0;
                for (int k = 0; k < kMany; ++k) { if (wrong[k] < wrong[best]) best = k; worst = std::max(worst, wrong[k]); }
                if (much > 10 && best > 0 && best < kMany - 1 && wrong[best] < 0.5 * worst) {
                    const double l = wrong[best - 1], m = wrong[best], r = wrong[best + 1], bend = l - 2 * m + r;
                    now += (kStep * (best + (bend > 1e-9 ? std::clamp(0.5 * (l - r) / bend, -0.5, 0.5) : 0.0)) - now) * 0.12;
                }
            }
        }
        last = strip, last_at = at, have = true;
    }
} g_delay;

void Unit(float* v) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) v[0] /= l, v[1] /= l, v[2] /= l; }
float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
bool Delay::At(const std::deque<Camera>& cams, double t, Camera& out) {
    if (cams.empty() || t < cams.front().t) return false;
    if (t >= cams.back().t) { out = cams.back(); return true; }
    std::size_t i = cams.size() - 1;
    while (i > 0 && cams[i].t > t) --i;
    const Camera &a = cams[i], &b = cams[i + 1];
    const float f = static_cast<float>((t - a.t) / std::max(0.01, b.t - a.t)), dx = b.at[0] - a.at[0], dy = b.at[1] - a.at[1], dz = b.at[2] - a.at[2];
    if (dx * dx + dy * dy + dz * dz > 36.0f || Dot(a.ahead, b.ahead) < 0.7f) { out = a; return true; }
    const auto mix = [&](const float* p, const float* q, float* o, int n) { for (int k = 0; k < n; ++k) o[k] = p[k] + (q[k] - p[k]) * f; };
    out.t = t, mix(a.at, b.at, out.at, 3), mix(a.right, b.right, out.right, 3), mix(a.up, b.up, out.up, 3), mix(a.ahead, b.ahead, out.ahead, 3), mix(a.scale, b.scale, out.scale, 2);
    Unit(out.right), Unit(out.up), Unit(out.ahead);
    return true;
}


enum class Purpose { Scene, Keep, Eye };
struct Grab {
    bool asked = false; Purpose purpose = Purpose::Scene; std::uint32_t number = 0; int eye = 0; float portal = 0;
    double at = 0, served = 0; Camera cam;
};
struct Small { std::vector<std::uint8_t> bytes; Camera cam; bool have = false, fresh = false, fresh_inside = false; };
struct Eye { Small picture; float number = 0; };

// Never destroyed: the title may end without asking the threads to.
std::mutex &g_mu = *new std::mutex;
std::condition_variable &g_wake = *new std::condition_variable, &g_waiting = *new std::condition_variable, &g_reading = *new std::condition_variable;
std::deque<EntryP> g_entries;
std::deque<Camera> g_cams;
std::vector<EntryP> g_spare;
std::vector<std::shared_ptr<Picture>> g_pictures;   // to use again
std::uint64_t g_seq = 0, g_number = 0, g_shown = 0;
std::uint32_t g_screenW = 0, g_screenH = 0;
Grab g_grab;
std::uint32_t g_grabs = 0;
int g_failed = 0;
double g_scene_at = 0, g_said_at = 0;
bool g_ready = false;                               // a picture was read back
Small g_scene; Eye g_eye[2];
std::shared_ptr<Picture> g_kept; int g_hold = 0;
std::shared_ptr<Picture> g_last;                    // the newest finished
double g_took = 0; int g_since = 0;                 // how long a picture takes, in milliseconds
std::uint32_t g_rows = kMostRows;
std::shared_ptr<Picture> g_out;                     // PengVIn copies it after Provide returned
struct Drawn { int slot; void *waiter; EntryP entry; std::uint32_t rect[4], w, h; double from; };
std::deque<Drawn> g_drawn;
bool g_busy[kSlots]{};
bool g_running = false, g_provided = false;
std::uint64_t g_hook = 0;                           // PengVIn's, while there is something to draw; the script tick's
std::atomic<double> g_inside_at{-1e9};              // when the effects were last drawn in the title's own frame
std::atomic<bool> g_stop{false}, g_there{false};
std::thread *const g_threads = new std::thread[4];   // the last looks for a card

const pengvin_gpu_ext_api_t &gpu() { return vyneHost()->gpu_ext; }

void TurnOff(const char *why) {
    if (g_there.exchange(false))
        SHVI_LOG("world effects: off for this session: %s", why);
    g_stop = true;
    {
        std::lock_guard<std::mutex> l(g_mu);   // a thread between its look at g_stop and its wait
    }
    g_wake.notify_all(), g_waiting.notify_all(), g_reading.notify_all();
}
template <class F> void Guarded(F &&f) {
    try {
        f();
    } catch (const std::exception &e) {
        TurnOff(e.what());
    } catch (...) {
        TurnOff("an error");
    }
}

bool Inside(double now) { return now - g_inside_at < 250; }

// --- the title's own picture -------------------------------------------------------------------------------------

// With g_mu held.
void Ask(Purpose purpose, double now, int eye = 0, float portal = 0) {
    g_grab = {true, purpose, ++g_grabs ? g_grabs : ++g_grabs, eye, portal, now, 0, {}};
    gpu().card_grab_request_cropped(gpu().ctx, g_grab.number, false, nullptr);
}
bool Asking(double now) { return g_grab.asked && now - g_grab.at < 700; }

void Shrink(const std::uint8_t *from, std::uint32_t w, std::uint32_t h, std::uint32_t tw, std::uint32_t th, std::vector<std::uint8_t> &to) {
    to.resize(std::size_t(tw) * th * 4);
    std::uint32_t xs[kViewW * 4];
    for (std::uint32_t i = 0; i < tw * 4; ++i)
        xs[i] = std::min(w - 1, std::uint32_t((i + 0.5f) * float(w) / float(tw * 4))) * 4;
    for (std::uint32_t y = 0; y < th; ++y) {
        const std::uint8_t *row[4];
        for (std::uint32_t k = 0; k < 4; ++k)
            row[k] = from + std::size_t(std::min(h - 1, std::uint32_t((y * 4 + k + 0.5f) * float(h) / float(th * 4)))) * w * 4;
        std::uint8_t *o = to.data() + std::size_t(y) * tw * 4;
        for (std::uint32_t x = 0; x < tw; ++x, o += 4) {
            std::uint32_t sum[3]{};
            for (const std::uint8_t *r : row)
                for (std::uint32_t k = 0; k < 4; ++k)
                    for (int c = 0; c < 3; ++c)
                        sum[c] += r[xs[x * 4 + k] + std::uint32_t(c)];
            for (int c = 0; c < 3; ++c)
                o[c] = std::uint8_t((sum[c] + 8) / 16);
            o[3] = 255;
        }
    }
}
// The mean of 40 rows across the middle of the picture, as the Windows version's shader takes it.
void Profile(const std::uint8_t *from, std::uint32_t w, std::uint32_t h, std::array<float, kStrips> &to) {
    to.fill(0);
    for (int i = 0; i < 40; ++i) {
        const std::uint8_t *row = from + std::size_t(std::min(h - 1, std::uint32_t((0.26f + 0.0085f * float(i)) * float(h)))) * w * 4;
        for (int k = 0; k < kStrips; ++k) {
            const float x = std::clamp((float(k) + 0.5f) * float(w) / kStrips - 0.5f, 0.0f, float(w - 1));
            const std::uint32_t a = std::uint32_t(x), b = std::min(a + 1, w - 1);
            const float f = x - float(a);
            const auto grey = [&](std::uint32_t p) { return 0.3f * float(row[p * 4]) + 0.6f * float(row[p * 4 + 1]) + 0.1f * float(row[p * 4 + 2]); };
            to[std::size_t(k)] += grey(a) * (1 - f) + grey(b) * f;
        }
    }
    for (float &v : to)
        v /= 40 * 255;
}
// Lays a drawn picture over a whole one.
void Lay(const Picture &over, Picture &under) {
    const float x0 = over.place[0] * float(under.w), y0 = over.place[1] * float(under.h);
    const float wide = (over.place[2] - over.place[0]) * float(under.w), high = (over.place[3] - over.place[1]) * float(under.h);
    if (!over.w || !over.h || wide < 1 || high < 1)
        return;
    for (std::uint32_t y = std::uint32_t(y0); y < std::min(under.h, std::uint32_t(y0 + high)); ++y) {
        const float v = std::clamp((float(y) + 0.5f - y0) / high * float(over.h) - 0.5f, 0.0f, float(over.h - 1));
        const std::uint32_t va = std::uint32_t(v), vb = std::min(va + 1, over.h - 1);
        for (std::uint32_t x = std::uint32_t(x0); x < std::min(under.w, std::uint32_t(x0 + wide)); ++x) {
            const float u = std::clamp((float(x) + 0.5f - x0) / wide * float(over.w) - 0.5f, 0.0f, float(over.w - 1));
            const std::uint32_t ua = std::uint32_t(u), ub = std::min(ua + 1, over.w - 1);
            const auto at = [&](std::uint32_t a, std::uint32_t b, int c) { return float(over.bytes[(std::size_t(b) * over.w + a) * 4 + std::size_t(c)]); };
            const auto mix = [&](int c) {
                const float fu = u - float(ua), fv = v - float(va);
                return (at(ua, va, c) * (1 - fu) + at(ub, va, c) * fu) * (1 - fv) + (at(ua, vb, c) * (1 - fu) + at(ub, vb, c) * fu) * fv;
            };
            const float shows = 1 - mix(3) / 255;
            std::uint8_t *o = under.bytes.data() + (std::size_t(y) * under.w + x) * 4;
            for (int c = 0; c < 3; ++c)
                o[c] = std::uint8_t(std::clamp(mix(c) + float(o[c]) * shows + 0.5f, 0.0f, 255.0f));
        }
    }
}

EntryP Nearest(double t) {
    EntryP best;
    for (const EntryP &e : g_entries)
        if (!best || std::fabs(e->cam.t - t) < std::fabs(best->cam.t - t))
            best = e;
    return best;
}

void Took(std::uintptr_t, std::uint32_t seq, std::uint32_t w, std::uint32_t h, bool has_rect, const std::uint32_t (*)[4],
          const std::uint8_t *rgba, std::size_t n) {
    Grab g;
    std::deque<Camera> cams;
    std::shared_ptr<Picture> over;
    double delay;
    {
        std::lock_guard<std::mutex> l(g_mu);
        if (!g_grab.asked || g_grab.number != seq)
            return;
        g = g_grab, g_grab.asked = false, cams = g_cams, delay = g_delay.now;
        if (!rgba || !w || !h || has_rect || n < std::size_t(w) * h * 4 || g.served <= 0) {
            ++g_failed;
            return;
        }
        g_failed = 0;
        if (g.purpose == Purpose::Keep)
            if (const EntryP e = Nearest(g.served - delay))
                over = e->picture;
    }
    if (g.purpose == Purpose::Keep) {
        auto kept = std::make_shared<Picture>();
        kept->w = w, kept->h = h, kept->bytes.assign(rgba, rgba + std::size_t(w) * h * 4);
        for (std::size_t i = 3; i < kept->bytes.size(); i += 4)
            kept->bytes[i] = 255;
        if (over)
            Lay(*over, *kept);
        std::lock_guard<std::mutex> l(g_mu);
        kept->number = ++g_number, g_kept = std::move(kept), g_hold = 0;
        return;
    }
    Small s;
    s.cam = g.cam, s.have = s.fresh = s.fresh_inside = true;
    if (g.purpose == Purpose::Eye) {
        Shrink(rgba, w, h, kViewW, kViewH, s.bytes);
        std::lock_guard<std::mutex> l(g_mu);
        g_eye[g.eye] = {std::move(s), g.portal};
        return;
    }
    Shrink(rgba, w, h, kSceneW, kSceneH, s.bytes);
    std::array<float, kStrips> strip;
    Profile(rgba, w, h, strip);
    std::lock_guard<std::mutex> l(g_mu);
    g_scene = std::move(s);
    g_delay.Learn(strip, g.served, cams);
    if (g_delay.much > 10 && g.served - g_said_at > 60000)
        g_said_at = g.served, SHVI_LOG("world effects: the picture is %.0f ms behind", g_delay.now);
}
void Notify(std::uintptr_t) {
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_ready = true;
    }
    g_reading.notify_one();
}
void Reader() {
    std::unique_lock<std::mutex> l(g_mu);
    while (!g_stop) {
        g_reading.wait(l, [] { return g_stop || g_ready; });
        if (g_stop)
            return;
        g_ready = false;
        l.unlock();
        gpu().card_grab_take_cropped(gpu().ctx, Took, 0);
        l.lock();
    }
}

// --- showing -----------------------------------------------------------------------------------------------------

// The entry this frame of the title was made in. The clock alone would now and then take a neighbour, which shakes:
// frames and ticks come in step, so the one after the last shown is right while the clock does not say otherwise.
EntryP Choose(double now) {
    if (g_entries.empty() || now - g_entries.back()->cam.t > kStale)
        return nullptr;
    const double t = now - g_delay.now;
    EntryP best = Nearest(t);
    const double tick = g_entries.size() > 1 ? (g_entries.back()->cam.t - g_entries.front()->cam.t) / double(g_entries.size() - 1) : 16;
    for (const EntryP &e : g_entries)
        if (e->seq == g_shown + 1 && std::fabs(e->cam.t - t) < 0.9 * tick)
            best = e;
    g_shown = best->seq;
    return best;
}
bool Give(const std::shared_ptr<Picture> &p, pengvin_external_overlay_frame_t *out) {
    g_out = p;
    out->width = p->w, out->height = p->h, out->generation = p->number, out->rgba_ptr = p->bytes.data(), out->rgba_len = std::size_t(p->w) * p->h * 4;
    std::copy_n(p->place, 4, out->placement);
    return true;
}
// A picture drawn for another tick, moved to where its middle is seen from `cam`.
bool GiveMoved(const std::shared_ptr<Picture> &p, const Camera &cam, pengvin_external_overlay_frame_t *out) {
    const float z = Dot(p->cam.ahead, cam.ahead);
    if (z < 0.5f)
        return false;
    const float x = 0.5f * cam.scale[0] * Dot(p->cam.ahead, cam.right) / z, y = -0.5f * cam.scale[1] * Dot(p->cam.ahead, cam.up) / z;
    Give(p, out);
    out->placement[0] += x, out->placement[2] += x, out->placement[1] += y, out->placement[3] += y;
    return true;
}
bool Show(std::uint32_t w, std::uint32_t h, pengvin_external_overlay_frame_t *out) {
    const double now = NowMs();
    std::lock_guard<std::mutex> l(g_mu);
    if (g_stop || g_entries.empty())
        return false;
    if (w != g_screenW || h != g_screenH) {
        g_screenW = w, g_screenH = h, g_delay.have = false, g_kept = g_last = nullptr;
        g_wake.notify_one();
    }
    const EntryP e = Choose(now);
    // PengVIn takes the title's picture for a request just before it asks for ours.
    if (g_grab.asked && g_grab.served <= 0) {
        g_grab.served = now;
        if (!Delay::At(g_cams, now - g_delay.now, g_grab.cam) && e)
            g_grab.cam = e->cam;
        if (g_grab.purpose == Purpose::Eye && e)
            g_grab.cam = e->cam;
    }
    if (!e)
        return false;
    const Words &words = e->look.words, &last = g_entries.back()->look.words;
    const bool keep = words.keep != 0;
    if (g_kept && !keep && !last.keep && g_hold <= 0)
        g_kept = nullptr;
    const int eye = int(words.eye) - 1;
    if (!Asking(now)) {
        const bool out_of = (eye == 0 || eye == 1) && e->eye_ticks >= 6 && words.portals[eye].on > 0;
        if (out_of && (!g_eye[eye].picture.have || g_eye[eye].number != words.portals[eye].number))
            Ask(Purpose::Eye, now, eye, words.portals[eye].number);
        else if (!last.keep && !keep && !Inside(now)) {
            const double pace = (g_delay.much > 10 ? 160 : 80) * (h > 1600 ? 1.5 : 1) * (g_failed > 20 ? 20 : 1);
            if (now - g_scene_at > pace)
                g_scene_at = now, Ask(Purpose::Scene, now);
        }
    }
    if (g_kept && keep)
        g_hold = 4;
    if (g_kept && g_hold > 0) {
        if (!keep)
            --g_hold;
        return Give(g_kept, out);
    }
    if (eye >= 0 || e->nothing || Inside(now))
        return false;
    // Not drawn in time: the one before it is nearest to it.
    if (e->picture)
        return Give(e->picture, out);
    std::shared_ptr<Picture> p;
    for (auto i = g_entries.rbegin(); !p && i != g_entries.rend(); ++i)
        if ((*i)->seq < e->seq && e->seq - (*i)->seq <= 4 && !(*i)->look.words.eye)
            p = (*i)->picture;
    // A card with much to do is later than that. A late picture is better than none.
    if (!p && g_last && now - g_last->cam.t < kOld)
        p = g_last;
    return p && GiveMoved(p, e->cam, out);
}
bool Provide(std::uintptr_t, std::uint32_t w, std::uint32_t h, pengvin_external_overlay_frame_t *out) {
    try {
        return out && w >= 64 && h >= 64 && Show(w, h, out);
    } catch (...) {
        return false;
    }
}

// --- drawing -----------------------------------------------------------------------------------------------------

// The part of the picture the effects can reach, in shares of it.
struct Reach {
    const Camera &cam;
    float x0 = 2, y0 = 2, x1 = -1, y1 = -1;
    void All() { x0 = y0 = 0, x1 = y1 = 1; }
    void Add(const float *p, float r) {
        const float d[3] = {p[0] - cam.at[0], p[1] - cam.at[1], p[2] - cam.at[2]};
        const float x = Dot(d, cam.right), y = Dot(d, cam.up), z = Dot(d, cam.ahead);
        if (z < -r)
            return;
        if (z < r + 0.3f)
            return All();
        const float sx = 0.5f * cam.scale[0] / z, sy = 0.5f * cam.scale[1] / z, grow = 1.25f * r * z / (z - r);
        x0 = std::min(x0, 0.5f + (x - grow) * sx), x1 = std::max(x1, 0.5f + (x + grow) * sx);
        y0 = std::min(y0, 0.5f - (y + grow) * sy), y1 = std::max(y1, 0.5f - (y - grow) * sy);
    }
};
bool Part(const Entry &e, const Camera &cam, std::uint32_t w, std::uint32_t h, std::uint32_t rect[4]) {
    const Words &k = e.look.words;
    Reach r{cam};
    if (k.storm_on > 0 || k.beam_on > 0)
        r.All();
    for (std::size_t i = 0; i < e.all.size(); i += 5)
        r.Add(e.all[i].at, 0.12f);
    // The glow around people.
    const float halo = 80.0f / float(kMostRows);
    if (!e.all.empty())
        r.x0 -= halo * float(h) / float(w), r.x1 += halo * float(h) / float(w), r.y0 -= halo, r.y1 += halo;
    for (const Mark &m : e.marks)
        r.Add(m.at, m.radius * 1.5f);
    for (const Portal &p : k.portals)
        if (p.on > 0)
            r.Add(p.at, std::max(p.wide, p.high) * 1.8f);
    const auto low = [](float v, std::uint32_t n) { return std::uint32_t(std::clamp(v, 0.0f, 1.0f) * float(n)) / 8 * 8; };
    const auto high = [](float v, std::uint32_t n) { return std::min(n, (std::uint32_t(std::ceil(std::clamp(v, 0.0f, 1.0f) * float(n))) + 7) / 8 * 8); };
    const std::uint32_t x0 = low(r.x0, w), y0 = low(r.y0, h), x1 = high(r.x1, w), y1 = high(r.y1, h);
    if (r.x1 <= r.x0 || x1 <= x0 || y1 <= y0)
        return false;
    rect[0] = x0, rect[1] = y0, rect[2] = x1 - x0, rect[3] = y1 - y0;
    return true;
}

// `inside`: for the title's own frame, whose depth hides what is behind something, and which has no radar yet.
void Fill(const Entry &e, const Camera &cam, bool inside, std::uint32_t w, std::uint32_t h, const Small &scene, const Eye *eyes, std::uint8_t *to) {
    const Look &k = e.look;
    const Words &words = k.words;
    const auto from_cam = [&](const float *p, float *o) { for (int a = 0; a < 3; ++a) o[a] = p[a] - cam.at[a]; };
    Consts f{};
    f.size[0] = float(w), f.size[1] = float(h), std::copy_n(cam.scale, 2, f.scale);
    std::copy_n(cam.right, 3, f.right), std::copy_n(cam.up, 3, f.up);
    for (int a = 0; a < 3; ++a)
        f.back[a] = -cam.ahead[a];
    f.time = words.time, f.marks = std::uint32_t(e.marks.size()), f.people = e.all.empty() ? 0.0f : 1.0f, f.fill = words.fill, f.shine = words.shine, f.white = 1;
    f.map[0] = k.map[0] * f.size[0], f.map[1] = k.map[1] * f.size[1], f.map[2] = k.map[2] * f.size[0], f.map[3] = k.map[3] * f.size[1];
    if (words.beam_on > 0)
        f.map[2] = f.map[0];
    from_cam(words.storm, f.storm), f.storm_on = words.storm_on, f.storm_turn = words.storm_turn, f.storm_high = words.storm_high, f.storm_much = words.storm_much;
    std::copy_n(k.storm_see, 4, f.storm_see), std::copy_n(k.beam_see, 4, f.beam_see);
    from_cam(words.beam, f.beam), std::copy_n(words.beam_words, 9, f.beam_words), std::copy_n(words.beam_colour, 3, f.beam_colour), f.beam_on = words.beam_on;
    for (int i = 0; i < 2; ++i) {
        const Portal &p = words.portals[i];
        const Eye &y = eyes[i];
        const Camera &c = y.picture.cam;
        Portal4 &o = f.portals[i];
        from_cam(p.at, o.at), o.on = p.on, std::copy_n(p.n, 3, o.n), o.wide = p.wide, std::copy_n(p.r, 3, o.r), o.high = p.high, std::copy_n(p.u, 3, o.u);
        o.age = p.age, std::copy_n(p.colour, 3, o.colour), o.seen = y.picture.have && y.number == p.number ? 1.0f : 0.0f, from_cam(c.at, o.eye);
        for (int a = 0; a < 3; ++a)
            o.cam[0][a] = c.right[a], o.cam[1][a] = c.up[a], o.cam[2][a] = -c.ahead[a];
        o.cam[0][3] = c.scale[0], o.cam[1][3] = c.scale[1];
        o.far_ = std::max(0.5f, k.portal_far[i]), o.ground = k.portal_ground[i], o.see = k.portal_see[i];
    }
    if (scene.have) {
        std::copy_n(scene.cam.right, 3, f.grab[0]), std::copy_n(scene.cam.up, 3, f.grab[1]), std::copy_n(scene.cam.ahead, 3, f.grab[2]);
        f.grab[0][3] = scene.cam.scale[0], f.grab[1][3] = scene.cam.scale[1];
    }
    if (inside) {
        static std::uint32_t drawn = 0;
        f.linear = 1, f.unused1 = float(++drawn % 64);
        std::fill_n(f.map, 4, 0.0f), std::fill_n(f.storm_see, 4, 1.0f), std::fill_n(f.beam_see, 4, 1.0f);
        for (Portal4 &o : f.portals)
            o.see = 1;
    }
    std::memcpy(to, &f, sizeof f);
    std::uint8_t *m = to + kMarksAt;
    for (Mark q : e.marks)
        from_cam(Mark(q).at, q.at), std::memcpy(m, &q, sizeof q), m += sizeof q;
    std::uint8_t *v = to + kVertsAt;
    for (const auto *from : {&e.all, &e.covers})
        for (const Vert &q : *from) {
            if (inside && from == &e.covers)
                break;
            const Vert r{{q.at[0] - cam.at[0], q.at[1] - cam.at[1], q.at[2] - cam.at[2]}, q.colour};
            std::memcpy(v, &r, sizeof r), v += sizeof r;
        }
}

void Drawer() {
    struct Close {
        void *at = nullptr;
        ~Close() {
            // The finisher may still wait for a picture of it.
            std::unique_lock<std::mutex> l(g_mu);
            g_waiting.notify_all();
            g_wake.wait_for(l, std::chrono::seconds(5), [] { return std::none_of(g_busy, g_busy + kSlots, [](bool b) { return b; }); });
            const bool free = std::none_of(g_busy, g_busy + kSlots, [](bool b) { return b; });
            l.unlock();
            if (free)
                vyfx_close(at);
        }
    } r;
    char said[256] = "";
    {
        const double from = NowMs();
        std::vector<std::uint16_t> shapes;
        MakeShapes(shapes);
        vyin_shapes(shapes.data(), shapes.size());
        r.at = vyfx_open(shapes.data(), shapes.size(), said, sizeof said);
        if (!r.at)
            return TurnOff(said);
        SHVI_LOG("world effects: ready after %.1f s, on %s", (NowMs() - from) / 1000, said);
    }
    std::uint32_t w = 0, h = 0;
    bool resting = true, told = false;
    std::unique_lock<std::mutex> l(g_mu);
    const auto none_busy = [] { return std::none_of(g_busy, g_busy + kSlots, [](bool b) { return b; }); };
    while (!g_stop) {
        EntryP e;
        int slot = -1;
        const auto next = [&] {
            // One at a time on a slow card: more would only make each of them later.
            const int many = g_took > 40 ? 1 : g_took > 20 ? 2 : kSlots;
            slot = std::count(g_busy, g_busy + kSlots, true) < many ? int(std::find(g_busy, g_busy + kSlots, false) - g_busy) : kSlots;
            e = !g_entries.empty() && !g_entries.back()->taken && g_screenW ? g_entries.back() : nullptr;
            return g_stop || (e && slot < kSlots);
        };
        if (!g_wake.wait_for(l, std::chrono::seconds(20), next)) {
            if (!resting && none_busy() && g_entries.empty())
                resting = true, vyfx_rest(r.at);
            continue;
        }
        if (g_stop)
            break;
        e->taken = true;
        if (e->look.words.eye)
            continue;
        const std::uint32_t th = std::min(g_screenH, g_rows), tw = std::max(1u, std::uint32_t(std::lround(double(g_screenW) * th / g_screenH)));
        std::uint32_t rect[4];
        if (Inside(NowMs()) || !Part(*e, e->cam, tw, th, rect)) {
            e->nothing = true;
            continue;
        }
        if (tw != w || th != h) {
            g_wake.wait(l, [&] { return g_stop || none_busy(); });
            if (g_stop)
                break;
            w = tw, h = th;
        }
        const bool fresh_scene = g_scene.fresh, fresh_eye[2] = {g_eye[0].picture.fresh, g_eye[1].picture.fresh};
        const Small scene = fresh_scene ? g_scene : Small{{}, g_scene.cam, g_scene.have, false};
        Eye eyes[2];
        for (int i = 0; i < 2; ++i)
            eyes[i] = fresh_eye[i] ? g_eye[i] : Eye{{{}, g_eye[i].picture.cam, g_eye[i].picture.have, false}, g_eye[i].number}, g_eye[i].picture.fresh = false;
        g_scene.fresh = false, g_busy[slot] = true, resting = false;
        l.unlock();
        const double from = NowMs();
        void *waiter = nullptr;
        const std::uint32_t corners = std::uint32_t(e->all.size()), covers = std::uint32_t(e->covers.size());
        std::uint8_t *to = vyfx_memory(r.at, std::uint32_t(slot), w, h, corners + covers, said, sizeof said);
        bool ok = to != nullptr;
        if (ok) {
            Fill(*e, e->cam, false, w, h, scene, eyes, to);
            if (fresh_scene)
                std::memcpy(to + kSceneAt, scene.bytes.data(), scene.bytes.size());
            for (int i = 0; i < 2; ++i)
                if (fresh_eye[i])
                    std::memcpy(to + kViewAt + std::size_t(i) * kViewW * kViewH * 4, eyes[i].picture.bytes.data(), eyes[i].picture.bytes.size());
            const FxJob job{{rect[0], rect[1], rect[2], rect[3]}, corners, covers, e->look.words.storm_on > 0,
                            std::uint32_t(fresh_scene) | std::uint32_t(fresh_eye[0]) << 1 | std::uint32_t(fresh_eye[1]) << 2};
            ok = vyfx_draw(r.at, std::uint32_t(slot), &job, &waiter, said, sizeof said);
        }
        if (ok && !told)
            told = true, SHVI_LOG("world effects: drawn at %u x %u: %u triangles in the light, %u in front, %zu marks", w, h, corners / 3, covers / 3, e->marks.size());
        l.lock();
        if (!ok) {
            g_busy[slot] = false;
            l.unlock();
            TurnOff(said);
            l.lock();
            break;
        }
        g_drawn.push_back({slot, waiter, e, {rect[0], rect[1], rect[2], rect[3]}, w, h, from});
        g_waiting.notify_one();
    }
    l.unlock();
}
void Finisher() {
    std::unique_lock<std::mutex> l(g_mu);
    while (true) {
        g_waiting.wait(l, [] { return g_stop || !g_drawn.empty(); });
        if (g_drawn.empty())
            return;
        const Drawn d = g_drawn.front();
        g_drawn.pop_front();
        std::shared_ptr<Picture> p;
        for (auto &old : g_pictures)
            if (old.use_count() == 1) {
                p = old;
                break;
            }
        if (!p) {
            p = std::make_shared<Picture>();
            if (g_pictures.size() < 32)
                g_pictures.push_back(p);
        }
        l.unlock();
        const std::uint8_t *from = vyfx_wait(d.waiter);
        if (from) {
            p->w = d.rect[2], p->h = d.rect[3];
            p->place[0] = float(d.rect[0]) / float(d.w), p->place[1] = float(d.rect[1]) / float(d.h);
            p->place[2] = float(d.rect[0] + d.rect[2]) / float(d.w), p->place[3] = float(d.rect[1] + d.rect[3]) / float(d.h);
            p->bytes.assign(from, from + std::size_t(p->w) * p->h * 4);
        }
        l.lock();
        if (from)
            p->number = ++g_number, p->cam = d.entry->cam, g_last = p, d.entry->picture = std::move(p);
        // The first ones wait for the card to get ready.
        if (from && ++g_since > 4) {
            g_took = g_since == 5 ? NowMs() - d.from : g_took + (NowMs() - d.from - g_took) * 0.15;
            const std::uint32_t rows = g_since > 12 && g_took > 30    ? std::max(kLeastRows, std::min(g_rows, g_screenH) * 3 / 4)
                                       : g_since > 240 && g_took < 7 ? std::min(kMostRows, g_rows * 4 / 3)
                                                                     : g_rows;
            if (rows != g_rows && (rows > g_rows || rows < g_screenH)) {
                static int said = 0;
                if (++said <= 6)
                    SHVI_LOG("world effects: a picture takes %.0f ms, so they are drawn %u rows high", g_took, rows);
                g_rows = rows, g_since = 0;
            }
        }
        g_busy[d.slot] = false;
        g_wake.notify_all();
        if (!from) {
            l.unlock();
            TurnOff("the card did not finish a picture");
            l.lock();
        }
    }
}

// --- in the title's own frame ------------------------------------------------------------------------------------

// The title tells a script only which camera the last frame was drawn with. While it records a frame, that frame's own
// camera is already in its data. Where, differs from build to build, so it is looked for: places that have the camera
// just told. Of those, one is right that has, while a frame is recorded, the camera that is told after it.
struct Place {
    const float *at;      // the camera's `ahead`: three floats together, or one below the other in rows of four
    int step, right, up, where;
    const float *first, *end; // the data it lies in
    Camera held;
    bool taken = false;
    int good = 0, bad = 0;
};
std::mutex &g_places_mu = *new std::mutex;
std::vector<Place> g_places;
int g_looks = 0;
double g_looked = 0;
bool g_found_said = false;

bool Same(const float *a, const float *b, float by) { return std::fabs(a[0] - b[0]) < by && std::fabs(a[1] - b[1]) < by && std::fabs(a[2] - b[2]) < by; }
// The camera at a place, or false. Its sides may be stored the other way round: `like` says which way they point.
bool Read(const Place &p, const Camera &like, Camera &out) {
    const auto three = [&](int from, float *o) { for (int k = 0; k < 3; ++k) o[k] = p.at[from + k * p.step]; };
    float r[3], u[3], a[3], w[3];
    three(0, a), three(p.right, r), three(p.up, u);
    if (p.step == 1)
        three(p.where, w);
    else
        for (int k = 0; k < 3; ++k)
            w[k] = -(r[k] * p.at[p.right + 12] + u[k] * p.at[p.up + 12] + a[k] * p.at[12]);
    for (float *v : {r, u, a})
        if (!(std::fabs(Dot(v, v) - 1) < 0.01f))
            return false;
    if (!(std::fabs(Dot(r, u)) < 0.01f && std::fabs(Dot(r, a)) < 0.01f && std::fabs(Dot(u, a)) < 0.01f) || !std::isfinite(w[0] + w[1] + w[2]))
        return false;
    const auto turned = [](float *v, const float *by) { if (Dot(v, by) < 0) for (int k = 0; k < 3; ++k) v[k] = -v[k]; };
    turned(r, like.right), turned(u, like.up), turned(a, like.ahead);
    out = like;
    std::copy_n(r, 3, out.right), std::copy_n(u, 3, out.up), std::copy_n(a, 3, out.ahead), std::copy_n(w, 3, out.at);
    return true;
}
// With g_places_mu held.
void LookFor(const Camera &c) {
    std::uintptr_t base = 0;
    std::size_t size = 0;
    vhshim_image(&base, &size);
    if (!base || size < 0x1000)
        return;
    const auto u32 = [](std::uintptr_t a) { return *reinterpret_cast<const std::uint32_t *>(a); };
    const auto u16 = [](std::uintptr_t a) { return *reinterpret_cast<const std::uint16_t *>(a); };
    const std::uintptr_t pe = base + u32(base + 0x3C);
    std::uintptr_t s = pe + 24 + u16(pe + 20);
    for (int k = u16(pe + 6); k-- > 0; s += 40) {
        const std::uint32_t flags = u32(s + 36), rva = u32(s + 12);
        std::size_t bytes = std::max(u32(s + 8), u32(s + 16));
        // Data that is written, never code.
        if (!(flags & 0x80000000u) || (flags & 0x20000000u) || rva >= size)
            continue;
        bytes = std::min(bytes, size - rva);
        if (bytes < 256)
            continue;
        const float *first = reinterpret_cast<const float *>(base + rva), *end = first + bytes / 4 - 32;
        for (const float *f = first + 16; f < end && g_places.size() < 64; ++f) {
            if (std::fabs(std::fabs(f[0]) - std::fabs(c.ahead[0])) > 2e-4f)
                continue;
            for (const int step : {1, 4}) {
                const float a[3] = {f[0], f[step], f[2 * step]}, back[3] = {-a[0], -a[1], -a[2]};
                if (!Same(a, c.ahead, 2e-4f) && !Same(back, c.ahead, 2e-4f))
                    continue;
                static constexpr int kRows[6] = {-12, -8, -4, 4, 8, 12}, kColumns[4] = {-2, -1, 1, 2};
                const int *sides = step == 1 ? kRows : kColumns, many = step == 1 ? 6 : 4;
                const auto side = [&](const float *of) {
                    for (int i = 0; i < many; ++i) {
                        const float v[3] = {f[sides[i]], f[sides[i] + step], f[sides[i] + 2 * step]}, o[3] = {-v[0], -v[1], -v[2]};
                        if (Same(v, of, 2e-3f) || Same(o, of, 2e-3f))
                            return sides[i];
                    }
                    return 0;
                };
                Place p{f, step, side(c.right), side(c.up), 0, first, end, {}};
                if (!p.right || !p.up)
                    continue;
                if (step == 1)
                    for (int i = 0; i < 6 && !p.where; ++i)
                        if (const float v[3] = {f[kRows[i]], f[kRows[i] + 1], f[kRows[i] + 2]}; Same(v, c.at, 0.02f))
                            p.where = kRows[i];
                Camera got;
                if ((step == 1 && !p.where) || !Read(p, c, got) || !Same(got.at, c.at, 0.05f))
                    continue;
                if (std::none_of(g_places.begin(), g_places.end(), [&](const Place &q) { return q.at == f && q.step == step; }))
                    g_places.push_back(p);
            }
        }
    }
}
const Place *Best() {
    const Place *best = nullptr;
    for (const Place &p : g_places)
        if (p.good >= 4 && p.good > 8 * p.bad && (!best || p.good - 8 * p.bad > best->good - 8 * best->bad))
            best = &p;
    return best;
}
// On the script tick, with the camera just told.
void Told(const Camera &c) {
    static Camera before;
    std::lock_guard<std::mutex> l(g_places_mu);
    const bool moved = !Same(c.ahead, before.ahead, 2e-3f) || !Same(c.at, before.at, 0.02f);
    if (moved) {
        for (Place &p : g_places)
            if (p.taken)
                p.taken = false, ++(Same(p.held.ahead, c.ahead, 1e-3f) && Same(p.held.at, c.at, 0.03f) ? p.good : p.bad);
        // Old mistakes count less and less.
        for (Place &p : g_places)
            if (p.good + p.bad > 200)
                p.good /= 2, p.bad /= 2;
    }
    before = c;
    const Place *best = Best();
    if (best && !g_found_said) {
        std::uintptr_t base = 0;
        std::size_t size = 0;
        vhshim_image(&base, &size);
        g_found_said = true, SHVI_LOG("world effects: the title's own camera is at +%llX (%zu places, right %d times, wrong %d)",
                                      static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(best->at) - base), g_places.size(), best->good, best->bad);
    }
    // A direction with a plain number in it is found everywhere.
    const bool plain = std::fabs(c.ahead[0]) < 0.02f || std::fabs(c.ahead[1]) < 0.02f || std::fabs(c.ahead[2]) < 1e-3f;
    if (!best && !plain && c.t - g_looked > (g_looks < 6 ? 500 : 5000)) {
        g_looked = c.t, ++g_looks;
        std::erase_if(g_places, [](const Place &p) { return p.bad > 3 && p.good <= 8 * p.bad; });
        LookFor(c);
    }
}
// The projection kept beside the camera: how far in front of it the picture starts, which depth is counted from, and how
// wide it sees. A script's camera starts at 0.15 m and the player's at 0.05 m. Beside it is one that starts at 0.01 m,
// which the title's depth is not drawn with, so of those there the farthest start is the one.
bool Projection(const Place &p, Camera &c) {
    const float *f = p.at - std::min<std::ptrdiff_t>(160, p.at - p.first), *end = p.at + std::min<std::ptrdiff_t>(256, p.end - p.at);
    float near_ = 0, scale[2]{};
    for (; f < end; ++f) {
        if (f[11] != -1 || f[1] != 0 || f[2] != 0 || f[3] != 0 || f[4] != 0 || f[6] != 0 || f[7] != 0 || f[12] != 0 || f[13] != 0 || f[15] != 0)
            continue;
        if (!(std::fabs(f[10] + 1) < 0.01f && f[14] < -0.002f && f[14] > -2 && -f[14] > near_))
            continue;
        if (!(std::fabs(f[0] / c.scale[0] - 1) < 0.25f && std::fabs(f[5] / c.scale[1] - 1) < 0.25f))
            continue;
        near_ = -f[14], scale[0] = f[0], scale[1] = f[5];
    }
    if (near_ > 0)
        c.near_ = near_, std::copy_n(scale, 2, c.scale);
    return near_ > 0;
}
// While a frame is recorded: its camera, or the one last told.
Camera Now(const Camera &told) {
    std::lock_guard<std::mutex> l(g_places_mu);
    for (Place &p : g_places)
        p.taken = Read(p, told, p.held);
    const Place *best = Best();
    Camera c = best && best->taken && Same(best->held.at, told.at, 30.0f) ? best->held : told;
    static float near_ = 0.05f;
    bool there = best && best->taken && Projection(*best, c);
    for (const Place &p : g_places)
        there = there || (p.taken && Same(p.held.ahead, c.ahead, 1e-3f) && Same(p.held.at, c.at, 0.03f) && Projection(p, c));
    if (there && std::fabs(c.near_ - near_) > 1e-4f) {
        static int said = 0;
        if (said++ < 8)
            SHVI_LOG("world effects: the title's picture starts %.3f m from the camera", c.near_);
    }
    near_ = there ? c.near_ : near_, c.near_ = near_;
    return c;
}
void InFrame(std::uintptr_t, const pengvin_pre_upscale_frame_t *frame) {
    try {
        const double now = NowMs();
        EntryP e;
        {
            std::lock_guard<std::mutex> l(g_mu);
            if (g_stop || !frame || g_entries.empty() || now - g_entries.back()->cam.t > kStale)
                return;
            e = g_entries.back();
            if (e->look.words.eye || e->look.words.keep || g_kept)
                return;
        }
        const Camera cam = Now(e->cam);
        const std::uint32_t w = frame->color_width, h = frame->color_height;
        std::uint32_t rect[4];
        if (!Part(*e, cam, w, h, rect))
            return;
        const std::uint32_t corners = std::uint32_t(e->all.size());
        std::uint8_t *to = vyin_memory(frame, corners);
        if (!to)
            return;
        Eye eyes[2];
        std::uint32_t fresh = 0;
        {
            std::lock_guard<std::mutex> l(g_mu);
            for (int i = 0; i < 2; ++i) {
                Small &s = g_eye[i].picture;
                eyes[i] = Eye{{{}, s.cam, s.have, false}, g_eye[i].number};
                if (s.fresh_inside)
                    s.fresh_inside = false, fresh |= 2u << i, std::memcpy(to + kViewAt + std::size_t(i) * kViewW * kViewH * 4, s.bytes.data(), s.bytes.size());
            }
        }
        const Small scene{{}, cam, true};
        Fill(*e, cam, true, w, h, scene, eyes, to);
        const FxJob job{{rect[0], rect[1], rect[2], rect[3]}, corners, 0, e->look.words.storm_on > 0, fresh, cam.near_};
        if (!vyin_draw(frame, &job))
            return;
        if (!Inside(now)) {
            static int said = 0;
            if (said++ < 3)
                SHVI_LOG("world effects: drawn in the title's own frame, %u x %u", w, h);
        }
        g_inside_at = now;
    } catch (...) {
        // The pictures laid over the title's go on.
    }
}

// On the script tick.
void Run() {
    if (g_running)
        return;
    g_running = true;
    g_threads[0] = std::thread([] { Guarded(Drawer); });
    g_threads[1] = std::thread([] { Guarded(Finisher); });
    g_threads[2] = std::thread([] { Guarded(Reader); });
    g_provided = true;
    gpu().card_grab_set_notify(gpu().ctx, Notify, 0);
    gpu().set_external_overlay(gpu().ctx, Provide, 0);
}
}  // namespace

// PengVIn does more work before its upscaler while a hook is there: only while there is something to draw.
static void Hook(bool on) {
    const pengvin_world_api_t &world = vyneHost()->world;
    if (on && !g_hook && world.register_pre_upscale)
        g_hook = world.register_pre_upscale(world.ctx, InFrame, 0);
    else if (!on && g_hook)
        world.unregister_pre_upscale(world.ctx, g_hook), g_hook = 0;
}

std::uint32_t Submit(const Look *look) {
    if (!g_there)
        return 0;
    if (!look) {
        Hook(false);
        std::lock_guard<std::mutex> l(g_mu);
        g_entries.clear(), g_cams.clear(), g_kept = g_last = nullptr, g_hold = 0, g_grab.asked = false;
        return 1;
    }
    if (look->size != sizeof(Look) || !(look->scale[0] > 0.05f) || !(look->scale[1] > 0.05f))
        return 0;
    for (const float v : {look->words.camera[0], look->words.camera[1], look->words.camera[2], look->right[0], look->up[0], look->ahead[0], look->scale[0], look->scale[1]})
        if (!std::isfinite(v))
            return 0;
    Run();
    EntryP e;
    {
        std::lock_guard<std::mutex> l(g_mu);
        for (EntryP &p : g_spare)
            if (p && p.use_count() == 1) {
                e = std::move(p);
                break;
            }
        std::erase(g_spare, nullptr);
    }
    if (!e)
        e = std::make_shared<Entry>();
    e->look = *look, e->taken = e->nothing = false, e->picture = nullptr;
    const auto take = [](auto &to, const auto *from, std::uint32_t n, std::uint32_t most) { if (from && n) to.assign(from, from + std::min(n, most)); else to.clear(); };
    take(e->all, look->all, look->corners / 3 * 3, kMostVerts), take(e->covers, look->all_covers, look->covers / 3 * 3, kMostCovers), take(e->marks, look->all_marks, look->marks, kMostMarks);
    if (e->marks.empty() && !(look->words.portals[0].on > 0) && !(look->words.portals[1].on > 0) && !(look->words.storm_on > 0) && !(look->words.beam_on > 0))
        e->covers.clear();
    Hook(true);
    e->look.all = nullptr, e->look.all_marks = nullptr, e->look.all_covers = nullptr;
    Camera &c = e->cam;
    c.t = NowMs(), std::copy_n(look->words.camera, 3, c.at), std::copy_n(look->right, 3, c.right), std::copy_n(look->up, 3, c.up), std::copy_n(look->ahead, 3, c.ahead), std::copy_n(look->scale, 2, c.scale);
    if (!look->words.eye)
        Told(c);
    {
        std::lock_guard<std::mutex> l(g_mu);
        const Entry *before = g_entries.empty() ? nullptr : g_entries.back().get();
        e->eye_ticks = before && before->look.words.eye == look->words.eye ? before->eye_ticks + 1 : 0;
        e->seq = ++g_seq;
        // A portal is about to look out of the other one: the picture as it is now hides that.
        if (look->words.keep && !(before && before->look.words.keep))
            Ask(Purpose::Keep, c.t);
        g_entries.push_back(std::move(e)), g_cams.push_back(c);
        while (g_entries.size() > 24 || (g_entries.size() > 2 && c.t - g_entries.front()->cam.t > 220.0)) {
            if (g_spare.size() < 4)
                g_spare.push_back(std::move(g_entries.front()));
            g_entries.pop_front();
        }
        while (g_cams.size() > 200 || (g_cams.size() > 2 && c.t - g_cams.front().t > 800.0))
            g_cams.pop_front();
    }
    g_wake.notify_one();
    return 1;
}
namespace testing {
float Delay() { return float(g_delay.now); }
std::uint64_t Shown() { return g_shown; }
}
}  // namespace shvi::worldfx

using namespace shvi::worldfx;

extern "C" __attribute__((ms_abi)) std::uint32_t vyne_world(const void *look) {
    std::uint32_t took = 0;
    Guarded([&] { took = Submit(static_cast<const Look *>(look)); });
    return took;
}
extern "C" bool vyne_world_there() { return g_there; }
// Whether the card has been asked for a picture for a portal, and it has come.
extern "C" bool vyne_world_kept() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_kept != nullptr;
}
// Whether the effects are drawn in the title's own frame, where its depth hides what is behind something.
extern "C" bool vyne_world_inside() { return Inside(NowMs()); }
// From Load: looks for a card that can draw, beside the title's start.
extern "C" void vyne_world_start() {
    const pengvin_host_api_t *host = vyneHost();
    if (!host || !host->gpu_ext.set_external_overlay || !host->gpu_ext.card_grab_request_cropped)
        return;
    g_threads[3] = std::thread([] {
        char said[256] = "";
        if (vyfx_probe(said, sizeof said))
            g_there = true;
        else
            SHVI_LOG("world effects: not on this computer: %s", said);
    });
}
extern "C" void vyne_world_stop() {
    g_there = false, g_stop = true;
    if (g_hook)
        vyneHost()->world.unregister_pre_upscale(vyneHost()->world.ctx, g_hook), g_hook = 0;
    vyin_stop();
    if (g_provided)
        g_provided = false, gpu().set_external_overlay(gpu().ctx, nullptr, 0), gpu().card_grab_set_notify(gpu().ctx, nullptr, 0);
    {
        std::lock_guard<std::mutex> l(g_mu);
    }
    g_wake.notify_all(), g_waiting.notify_all(), g_reading.notify_all();
    for (int i = 0; i < 4; ++i)
        if (g_threads[i].joinable())
            g_threads[i].join();
}
