// SPDX-License-Identifier: GPL-3.0-or-later
// VYNE's drawing (../../src/core/overlay_drawlist.h) on PengVIn's overlay. The measures are
// those of DrawItems in ../../src/core/overlay_d3d12.cpp, which drew the same list with Dear
// ImGui: positions in shares of the screen, a corner's radius and a line's width in shares of its
// height. Every text is in PengVIn's one font, at the width the menu was laid out for.
#include <vyne_compat.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#include "core/overlay_drawlist.h"
#include "vyne.h"

namespace {
using shvi::overlay::DrawItem;
using Vertex = pengvin_mesh_vertex_t;
constexpr float kTextScale = 0.06f;   // overlay_d3d12.h
constexpr int kStaleMs = 500;         // overlay_d3d12.h
// Dear ImGui's size is a font's whole line. For Segoe UI, which the menu is laid out in, that is
// 1.33 em, with the baseline 1.079 em below its top.
constexpr float kLineEm = 1.33f, kBaselineEm = 1.079f;
constexpr char kSample[] = "The quick brown fox jumps over the lazy dog";
constexpr float kSampleEm = 20.764f;  // its width in Segoe UI
constexpr float kAscentShare = 0.78f; // of PengVIn's measured line, above the baseline

struct Colour {
    float r, g, b, a;
};
Colour colour(uint32_t c) {
    return {float(c >> 24) / 255, float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255};
}

pengvin_utf8_t utf8(const char *s, size_t n) {
    return {reinterpret_cast<const uint8_t *>(s), n};
}

struct TextSize {
    float px, scale, drop;
};
// By size in pixels; emptied when the screen's size changes.
std::vector<TextSize> g_sizes;
float g_sizesFor = 0;

TextSize textSize(const pengvin_overlay_t &o, float px) {
    for (const TextSize &t : g_sizes)
        if (t.px == px)
            return t;
    const float em = px / kLineEm, want = kSampleEm * em;
    float scale = std::clamp(em / 16, 0.25f, 16.0f), best = INFINITY, line = 0;
    TextSize t{px, scale, 0};
    for (int i = 0; i < 4; ++i) {
        float w = 0, h = 0;
        o.measure(o.ctx, utf8(kSample, sizeof kSample - 1), scale, &w, &h);
        if (!(w > 0) || !std::isfinite(w))
            break;
        if (std::fabs(w - want) < best)
            best = std::fabs(w - want), t.scale = scale, line = h;
        scale = std::clamp(scale * want / w, 0.25f, 16.0f);
    }
    t.drop = kBaselineEm * em - kAscentShare * (std::isfinite(line) ? line : 0);
    if (g_sizes.size() < 256)
        g_sizes.push_back(t);
    return t;
}

void drawText(const pengvin_overlay_t &o, const DrawItem &it, float W, float H) {
    const float px = it.scale * H * kTextScale;
    if (!(px >= 1) || it.text.empty())
        return;
    char text[1024];
    const size_t n = vhshim_fold_text(it.text.data(), it.text.size(), text, sizeof text);
    if (!n)
        return;
    const TextSize t = textSize(o, px);
    const Colour c = colour(it.rgba);
    o.text(o.ctx, it.x * W, it.y * H + t.drop, utf8(text, n), t.scale, c.r, c.g, c.b, c.a, it.align);
}

// The corners of a rounded rectangle, clockwise from the end of its left side.
void roundedPath(float x0, float y0, float x1, float y1, float r, std::vector<std::pair<float, float>> &out) {
    out.clear();
    const int steps = r < 0.5f ? 0 : std::clamp(int(std::sqrt(r) * 2.5f), 2, 16);
    const float cx[4] = {x0 + r, x1 - r, x1 - r, x0 + r}, cy[4] = {y0 + r, y0 + r, y1 - r, y1 - r};
    for (int corner = 0; corner < 4; ++corner)
        for (int i = 0; i <= steps; ++i) {
            const float a = float(M_PI) * (1 + (corner + (steps ? float(i) / steps : 0)) / 2);
            out.push_back({cx[corner] + r * std::cos(a), cy[corner] + r * std::sin(a)});
        }
}

// A rounded rectangle, or its outline, shaded from `a` on the left to `b` on the right.
void drawShaded(const pengvin_overlay_t &o, float x0, float y0, float x1, float y1, float r, float thickness, Colour a,
                Colour b) {
    static std::vector<std::pair<float, float>> outer, inner;
    static std::vector<Vertex> v;
    static std::vector<uint32_t> ix;
    v.clear(), ix.clear();
    const auto add = [&](std::pair<float, float> p) {
        const float t = std::clamp((p.first - x0) / (x1 - x0), 0.0f, 1.0f);
        v.push_back({p.first, p.second, 0, 0, a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a});
    };
    if (thickness > 0) {
        const float h = thickness / 2;
        roundedPath(x0 - h, y0 - h, x1 + h, y1 + h, r > 0 ? r + h : 0, outer);
        roundedPath(x0 + h, y0 + h, x1 - h, y1 - h, std::max(r - h, 0.0f), inner);
        // The two paths must have as many points: the inner one may have fewer steps.
        const size_t n = outer.size();
        for (size_t i = 0; i < n; ++i)
            add(outer[i]), add(inner[i / (n / 4) * (inner.size() / 4) + i % (n / 4) * (inner.size() / 4) / (n / 4)]);
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t p = 2 * i, q = 2 * ((i + 1) % uint32_t(n));
            for (const uint32_t k : {p, q, q + 1, p, q + 1, p + 1})
                ix.push_back(k);
        }
    } else {
        roundedPath(x0, y0, x1, y1, r, outer);
        for (const auto &p : outer)
            add(p);
        for (uint32_t i = 1; i + 1 < outer.size(); ++i)
            for (const uint32_t k : {0u, i, i + 1})
                ix.push_back(k);
    }
    o.draw_mesh(o.ctx, 0, v.data(), v.size(), ix.data(), ix.size());
}

void drawRound(const pengvin_overlay_t &o, const DrawItem &it, float W, float H) {
    const float x0 = it.x * W, y0 = it.y * H, w = it.w * W, h = it.h * H;
    if (!(w > 0) || !(h > 0))
        return;
    const float r = std::clamp(it.radius * H, 0.0f, std::min(w, h) / 2), thickness = it.thickness * H;
    const Colour a = colour(it.rgba), b = colour(it.rgba2);
    if (it.rgba2 != it.rgba)
        drawShaded(o, x0, y0, x0 + w, y0 + h, r, thickness, a, b);
    else if (thickness > 0)
        o.outline(o.ctx, x0, y0, w, h, a.r, a.g, a.b, a.a, r, std::max(thickness, 1.0f));
    else
        o.rect(o.ctx, x0, y0, w, h, a.r, a.g, a.b, a.a, r);
}

struct Canvas {
    uint32_t id = 0;
    int w = 0, h = 0;
    uint64_t version = 0;
};
Canvas g_canvas[shvi::overlay::kImageSlots];

void updateImages(const pengvin_overlay_t &o) {
    auto &store = shvi::overlay::Images();
    std::lock_guard<std::mutex> l(store.mu);
    for (int i = 0; i < shvi::overlay::kImageSlots; ++i) {
        Canvas &c = g_canvas[i];
        if (c.version == store.ver[i])
            continue;
        c.version = store.ver[i];
        const int w = store.w[i], h = store.h[i];
        if (c.id && (w != c.w || h != c.h))
            o.canvas_destroy(o.ctx, c.id), c.id = 0;
        if (w <= 0 || h <= 0)
            continue;
        if (!c.id)
            c.id = o.canvas_create(o.ctx, uint32_t(w), uint32_t(h)), c.w = w, c.h = h;
        if (c.id)
            o.canvas_update(o.ctx, c.id, store.px[i].data(), store.px[i].size(), uint32_t(w) * 4);
    }
}

void drawImage(const pengvin_overlay_t &o, const DrawItem &it, float W, float H) {
    if (it.image < 0 || it.image >= shvi::overlay::kImageSlots || !g_canvas[it.image].id)
        return;
    const Colour c = colour(it.rgba);
    Vertex v[4];
    for (int i = 0; i < 4; ++i)
        v[i] = {it.qx[i] * W, it.qy[i] * H, i == 1 || i == 2 ? 1.0f : 0.0f, i >= 2 ? 1.0f : 0.0f, c.r, c.g, c.b, c.a};
    static const uint32_t ix[] = {0, 1, 2, 0, 2, 3};
    o.draw_mesh(o.ctx, g_canvas[it.image].id, v, 4, ix, 6);
}

// Triangles and lines of the object editor and the 3D pictures. Corners are shares of the screen; a
// line's width is in pixels of a screen 1080 high.
void drawMesh(const pengvin_overlay_t &o, const DrawItem &it, float W, float H) {
    if (!it.mesh)
        return;
    constexpr size_t kBatch = 3000;  // whole triangles
    static std::vector<Vertex> v;
    static std::vector<uint32_t> ix;
    v.clear();
    const auto flush = [&] {
        if (v.empty())
            return;
        while (ix.size() < v.size())
            ix.push_back(uint32_t(ix.size()));
        o.draw_mesh(o.ctx, 0, v.data(), v.size(), ix.data(), v.size());
        v.clear();
    };
    const auto corner = [&](float x, float y, const Colour &c) {
        v.push_back({x, y, 0, 0, c.r, c.g, c.b, c.a});
    };
    const auto &tri = it.mesh->tri;
    for (size_t i = 0; i + 2 < tri.size(); i += 3) {
        bool good = true;
        for (size_t k = i; k < i + 3; ++k)
            good = good && std::isfinite(tri[k].x) && std::isfinite(tri[k].y);
        if (!good)
            continue;
        for (size_t k = i; k < i + 3; ++k)
            corner(tri[k].x * W, tri[k].y * H, colour(tri[k].rgba));
        if (v.size() >= kBatch)
            flush();
    }
    flush();
    for (const auto &l : it.mesh->line) {
        const float x0 = l.x0 * W, y0 = l.y0 * H, x1 = l.x1 * W, y1 = l.y1 * H, n = std::hypot(x1 - x0, y1 - y0);
        if (!(n > 0.01f) || !std::isfinite(n))
            continue;
        const float half = std::max(l.thick * H / 1080, 1.0f) / 2, ox = (y0 - y1) / n * half, oy = (x1 - x0) / n * half;
        const Colour c = colour(l.rgba);
        corner(x0 + ox, y0 + oy, c), corner(x1 + ox, y1 + oy, c), corner(x1 - ox, y1 - oy, c);
        corner(x0 + ox, y0 + oy, c), corner(x1 - ox, y1 - oy, c), corner(x0 - ox, y0 - oy, c);
        if (v.size() >= kBatch)
            flush();
    }
    flush();
}
}  // namespace

extern "C" void vyne_overlay(const void *surface) {
    const auto &o = *static_cast<const pengvin_overlay_t *>(surface);
    const float W = o.width, H = o.height;
    if (!(W > 0) || !(H > 0) || !std::isfinite(W) || !std::isfinite(H))
        return;
    // A frame the script has not renewed is not shown, as when the title is paused.
    static uint64_t generation = 0;
    static std::chrono::steady_clock::time_point since;
    auto &list = shvi::overlay::GlobalDrawList();
    const auto now = std::chrono::steady_clock::now();
    if (list.Generation() != generation)
        generation = list.Generation(), since = now;
    const auto frame = list.Front();
    updateImages(o);
    if (!frame || frame->empty() || now - since > std::chrono::milliseconds(kStaleMs))
        return;
    if (g_sizesFor != H)
        g_sizes.clear(), g_sizesFor = H;
    for (const DrawItem &it : *frame) {
        switch (it.kind) {
        case DrawItem::Kind::Rect: {
            const Colour c = colour(it.rgba);
            if (it.w > 0 && it.h > 0)
                o.rect(o.ctx, it.x * W, it.y * H, it.w * W, it.h * H, c.r, c.g, c.b, c.a, 0);
            break;
        }
        case DrawItem::Kind::Text:
            drawText(o, it, W, H);
            break;
        case DrawItem::Kind::RoundRect:
            drawRound(o, it, W, H);
            break;
        case DrawItem::Kind::Image:
            drawImage(o, it, W, H);
            break;
        case DrawItem::Kind::Mesh:
            drawMesh(o, it, W, H);
            break;
        }
    }
}
