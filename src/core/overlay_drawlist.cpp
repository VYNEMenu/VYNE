#include "overlay_drawlist.h"

namespace shvi::overlay {

DrawList::DrawList() : front_(std::make_shared<const Frame>()) {}

void DrawList::AddRect(float x, float y, float w, float h, std::uint32_t rgba) {
    DrawItem it;
    it.kind = DrawItem::Kind::Rect;
    it.x = x, it.y = y, it.w = w, it.h = h;
    it.rgba = rgba;
    back_.push_back(std::move(it));
}

ImageStore& Images() {
    static ImageStore s;
    return s;
}

void SetImage(int slot, int w, int h, const void* rgba) {
    if (slot < 0 || slot >= kImageSlots || w < 0 || h < 0 || w > 4096 || h > 4096) return;
    ImageStore& s = Images();
    std::lock_guard<std::mutex> g(s.mu);
    s.w[slot] = rgba ? w : 0, s.h[slot] = rgba ? h : 0;
    s.px[slot].assign(static_cast<const std::uint8_t*>(rgba), static_cast<const std::uint8_t*>(rgba) + (rgba ? std::size_t(w) * h * 4 : 0));
    ++s.ver[slot];
}

void DrawList::AddImage(int slot, const float* q, std::uint32_t rgba) {
    if (slot < 0 || slot >= kImageSlots || !q) return;
    DrawItem it;
    it.kind = DrawItem::Kind::Image;
    it.image = slot;
    it.rgba = rgba;
    for (int i = 0; i < 4; ++i) it.qx[i] = q[i * 2], it.qy[i] = q[i * 2 + 1];
    back_.push_back(std::move(it));
}
void DrawList::AddMesh(const MeshCorner* tri, std::size_t corners, const MeshLine* line, std::size_t lines) {
    corners = tri ? corners / 3 * 3 : 0, lines = line ? lines : 0;
    if ((!corners && !lines) || corners > 300000 || lines > 60000) return;
    auto m = std::make_shared<MeshItem>();
    m->tri.assign(tri, tri + corners), m->line.assign(line, line + lines);
    DrawItem it;
    it.kind = DrawItem::Kind::Mesh;
    it.mesh = std::move(m);
    back_.push_back(std::move(it));
}

void DrawList::AddRoundRect(float x, float y, float w, float h, std::uint32_t rgba, std::uint32_t rgba2, float radius, float thickness) {
    DrawItem it;
    it.kind = DrawItem::Kind::RoundRect;
    it.x = x, it.y = y, it.w = w, it.h = h;
    it.rgba = rgba;
    it.rgba2 = rgba2;
    it.radius = radius;
    it.thickness = thickness;
    back_.push_back(std::move(it));
}

void DrawList::AddText(std::string_view text, float x, float y, float scale, std::uint32_t rgba, int align, int font) {
    DrawItem it;
    it.kind = DrawItem::Kind::Text;
    it.x = x, it.y = y;
    it.rgba = rgba;
    it.scale = scale;
    it.align = align;
    it.font = font >= 0 && font < kFontCount ? font : kFontRegular;
    it.text.assign(text);
    back_.push_back(std::move(it));
}

void DrawList::Swap(Frame next) {
    auto f = std::make_shared<const Frame>(std::move(next));
    std::shared_ptr<const Frame> old;
    {
        std::lock_guard<std::mutex> lock(mu_);
        old = std::move(front_);
        front_ = std::move(f);
        ++gen_;
    }
}

void DrawList::Publish() {
    Frame next;
    next.swap(back_);
    Swap(std::move(next));
}

void DrawList::Clear() {
    back_.clear();
    Swap(Frame{});
}

std::shared_ptr<const Frame> DrawList::Front() const {
    std::lock_guard<std::mutex> lock(mu_);
    return front_;
}

std::uint64_t DrawList::Generation() const {
    std::lock_guard<std::mutex> lock(mu_);
    return gen_;
}

DrawList& GlobalDrawList() {
    static DrawList d;
    return d;
}

void FinishTickDrawList(bool pluginsRan) {
    if (pluginsRan) GlobalDrawList().Publish();
    else GlobalDrawList().Clear();
}

}
