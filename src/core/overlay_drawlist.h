#pragma once
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace shvi::overlay {

struct DrawItem {
    enum class Kind : std::uint8_t { Rect, Text, RoundRect, Image, Mesh } kind = Kind::Rect;
    float x = 0, y = 0, w = 0, h = 0;
    std::uint32_t rgba = 0;
    float scale = 0.35f;
    int align = 0;
    int font = 0;
    std::string text;
    std::uint32_t rgba2 = 0;
    float radius = 0, thickness = 0;
    int image = -1;
    float qx[4] = {}, qy[4] = {};
    std::shared_ptr<const struct MeshItem> mesh;
};
struct MeshCorner { float x, y; std::uint32_t rgba; };
struct MeshLine { float x0, y0, x1, y1; std::uint32_t rgba; float thick; };
struct MeshItem { std::vector<MeshCorner> tri; std::vector<MeshLine> line; };
inline constexpr int kImageSlots = 6;
struct ImageStore {
    std::mutex mu;
    std::vector<std::uint8_t> px[kImageSlots];
    int w[kImageSlots] = {}, h[kImageSlots] = {};
    std::uint64_t ver[kImageSlots] = {};
};
ImageStore& Images();
void SetImage(int slot, int w, int h, const void* rgba);

inline constexpr int kFontRegular = 0, kFontBold = 1, kFontDisplay = 2, kFontGta = 3, kFontCount = 16;
using Frame = std::vector<DrawItem>;

class DrawList {
public:
    DrawList();
    void AddRect(float x, float y, float w, float h, std::uint32_t rgba);
    void AddRoundRect(float x, float y, float w, float h, std::uint32_t rgba, std::uint32_t rgba2, float radius, float thickness);
    void AddImage(int slot, const float* corners8, std::uint32_t rgba);
    void AddText(std::string_view text, float x, float y, float scale, std::uint32_t rgba, int align, int font = kFontRegular);
    void AddMesh(const MeshCorner* tri, std::size_t corners, const MeshLine* line, std::size_t lines);
    void Publish();
    void Clear();
    std::shared_ptr<const Frame> Front() const;
    std::uint64_t Generation() const;

private:
    void Swap(Frame next);
    Frame back_;
    mutable std::mutex mu_;
    std::shared_ptr<const Frame> front_;
    std::uint64_t gen_ = 0;
};

DrawList& GlobalDrawList();

void FinishTickDrawList(bool pluginsRan);

}
