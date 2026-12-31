#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace shvi::ui {

struct Color {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
    friend bool operator==(const Color& x, const Color& y) {
        return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a;
    }
    friend bool operator!=(const Color& x, const Color& y) { return !(x == y); }
};

enum class Align { Left, Center, Right };

struct DrawCmd {
    enum Kind { Rect, Text, RoundRect } kind = Rect;
    float x = 0, y = 0, w = 0, h = 0;
    Color color{};
    std::string text;
    float scale = 0.35f;
    int font = 0;
    Align align = Align::Left;
    Color color2{};
    float radius = 0, thickness = 0;
};
using DrawList = std::vector<DrawCmd>;

class Backend {
public:
    virtual ~Backend() = default;
    virtual void Draw(const DrawCmd& cmd) = 0;
};

inline void Submit(Backend& b, const DrawList& list) {
    for (const auto& c : list) b.Draw(c);
}

namespace font {
inline constexpr int Regular = 0, Bold = 1, Display = 2, Gta = 3;
}

namespace detail {
inline constexpr std::uint16_t kAdvance[3][95] = {
    {206,214,295,444,405,615,602,173,227,227,314,514,163,301,163,293,405,405,405,405,405,405,405,405,405,405,163,163,514,514,514,337,718,485,431,465,527,380,367,516,534,200,268,436,354,675,562,567,421,567,450,399,394,517,467,702,443,416,429,227,285,227,514,312,202,383,442,347,443,393,235,443,425,182,182,374,182,648,425,441,442,443,261,319,255,425,360,543,345,364,340,227,180,227,514},
    {207,246,371,445,432,652,639,220,278,278,342,532,204,304,204,333,432,432,432,432,432,432,432,432,432,432,204,204,532,532,532,329,717,529,482,469,554,400,391,535,576,238,335,488,384,720,594,570,462,570,491,421,441,544,501,756,493,456,456,278,328,278,532,312,236,405,466,361,465,407,288,465,453,214,214,420,214,689,455,460,466,465,299,331,293,455,407,599,415,405,360,278,245,278,532},
    {269,271,378,624,577,687,652,178,339,339,430,528,227,479,227,378,552,333,517,529,569,544,513,503,562,513,227,227,424,459,429,432,890,647,646,619,656,598,559,646,679,275,505,642,573,779,700,646,623,657,652,616,481,655,587,847,567,503,544,294,378,294,503,436,294,532,544,498,539,536,317,539,559,251,268,529,290,856,559,545,544,539,427,519,326,556,500,773,517,483,495,360,275,360,514},
};
}

struct Style {
    float x = 0.70f, y = 0.075f, width = 0.27f;
    float headerHeight = 0.074f, subHeight = 0.046f, itemHeight = 0.050f, footerHeight = 0.040f;
    float accentHeight = 0.003f;
    float padX = 0.010f;
    float radius = 0.022f;
    int maxVisible = 10;
    int font = font::Regular, boldFont = font::Bold, titleFont = font::Display;
    float titleScale = 0.50f, subScale = 0.24f, itemScale = 0.30f, descScale = 0.215f, tagScale = 0.19f, hintScale = 0.22f;
    float brandScale = 0.20f;
    float textHeight = 0.06f, aspect = 16.0f / 9.0f;
    std::string rootCaption = "MAIN MENU";
    std::string brand = "VYNE";
    bool glow = true, descriptions = true, chips = false;
    float bannerAspect = 0;
    Color accent{255, 62, 138, 255}, accent2{255, 138, 61, 255};
    Color panel{18, 10, 30, 225}, edge{255, 62, 138, 200}, edge2{255, 138, 61, 200}, glowColor{255, 62, 138, 255};
    Color header{0, 0, 0, 0}, sub{0, 0, 0, 0}, background{0, 0, 0, 0}, highlight{255, 62, 138, 235}, highlight2{255, 110, 90, 235};
    Color section{0, 0, 0, 0}, footer{0, 0, 0, 0}, scrollTrack{255, 255, 255, 26}, divider{255, 255, 255, 22};
    Color text{238, 232, 248, 255}, textDim{125, 115, 140, 255}, textSelected{255, 255, 255, 255}, title{255, 255, 255, 255};
    Color subText{185, 172, 205, 255}, sectionText{255, 138, 61, 255}, hint{170, 158, 190, 255}, desc{165, 152, 185, 255};
    Color descSelected{255, 225, 236, 255}, brandText{255, 138, 61, 255};
    Color chip{255, 255, 255, 20}, chipText{220, 210, 235, 255}, chipActive{255, 62, 138, 255}, chipActive2{255, 138, 61, 255};
    Color chipActiveText{255, 255, 255, 255}, keyChip{255, 255, 255, 26}, keyText{255, 220, 232, 255};
    Color tile{255, 255, 255, 18}, tileText{255, 110, 160, 255}, tileSelected{255, 255, 255, 60}, tileTextSelected{255, 255, 255, 255};
    Color switchOn{255, 62, 138, 255}, switchOn2{255, 138, 61, 255}, switchOff{255, 255, 255, 38}, knob{255, 255, 255, 255}, knobOff{235, 230, 245, 255};
    Color rowSel0{255, 255, 255, 34}, rowSel1{255, 255, 255, 14}, rowStrip{255, 255, 255, 8}, selBar{0, 0, 0, 0};
    Color bannerA{22, 22, 26, 255}, bannerB{14, 14, 17, 255}, titleBar{0, 0, 0, 70};
    Color selValue{0, 0, 0, 0};
    std::string footerExtra;
    std::string tip;
    std::string clock;
};

enum class Theme { Vice, Black };

inline void ApplyTheme(Style& st, Theme t, float opacity = 0.88f) {
    opacity = std::clamp(opacity, 0.3f, 1.0f);
    auto a = [&](int v) { return static_cast<std::uint8_t>(std::clamp(static_cast<int>(v * opacity + 0.5f), 0, 255)); };
    if (t == Theme::Vice) {
        st.accent = {172, 66, 245, 255}; st.accent2 = {124, 52, 222, 255};
        st.panel = {9, 9, 11, a(255)}; st.edge = {172, 66, 245, 210};
        st.highlight = {172, 66, 245, 238}; st.highlight2 = {140, 60, 230, 238};
        st.scrollTrack = {255, 255, 255, 26}; st.divider = {255, 255, 255, 22};
        st.text = {238, 232, 248, 255}; st.textDim = {125, 115, 140, 255}; st.textSelected = {255, 255, 255, 255}; st.title = {255, 255, 255, 255};
        st.subText = {185, 172, 205, 255}; st.sectionText = {124, 52, 222, 255}; st.hint = {170, 158, 190, 255}; st.desc = {165, 152, 185, 255};
        st.descSelected = {230, 225, 240, 255}; st.brandText = {124, 52, 222, 255};
        st.chip = {255, 255, 255, 20}; st.chipText = {220, 210, 235, 255}; st.chipActive = {172, 66, 245, 255}; st.chipActive2 = {124, 52, 222, 255};
        st.chipActiveText = {255, 255, 255, 255}; st.keyChip = {255, 255, 255, 26}; st.keyText = {232, 225, 248, 255};
        st.tile = {255, 255, 255, 18}; st.tileText = {190, 120, 250, 255}; st.tileSelected = {255, 255, 255, 64}; st.tileTextSelected = {255, 255, 255, 255};
        st.switchOn = {172, 66, 245, 255}; st.switchOn2 = {124, 52, 222, 255}; st.switchOff = {255, 255, 255, 38};
        st.knob = {255, 255, 255, 255}; st.knobOff = {235, 230, 245, 255};
    } else {
        st.accent = {245, 245, 248, 255}; st.accent2 = {245, 245, 248, 255};
        st.panel = {6, 6, 8, a(250)}; st.edge = {255, 255, 255, 46}; st.edge2 = {255, 255, 255, 46}; st.glowColor = {255, 255, 255, 255};
        st.highlight = {255, 255, 255, 34}; st.highlight2 = {255, 255, 255, 34};
        st.scrollTrack = {255, 255, 255, 22}; st.divider = {255, 255, 255, 20};
        st.text = {236, 236, 240, 255}; st.textDim = {110, 110, 118, 255}; st.textSelected = {255, 255, 255, 255}; st.title = {255, 255, 255, 255};
        st.subText = {170, 170, 178, 255}; st.sectionText = {150, 150, 158, 255}; st.hint = {150, 150, 158, 255}; st.desc = {140, 140, 148, 255};
        st.descSelected = {200, 200, 208, 255}; st.brandText = {150, 150, 158, 255};
        st.chip = {255, 255, 255, 26}; st.chipText = {225, 225, 230, 255}; st.chipActive = {245, 245, 248, 255}; st.chipActive2 = {245, 245, 248, 255};
        st.chipActiveText = {12, 12, 14, 255}; st.keyChip = {255, 255, 255, 28}; st.keyText = {235, 235, 240, 255};
        st.tile = {255, 255, 255, 22}; st.tileText = {225, 225, 230, 255}; st.tileSelected = {255, 255, 255, 50}; st.tileTextSelected = {255, 255, 255, 255};
        st.switchOn = {240, 240, 244, 255}; st.switchOn2 = {240, 240, 244, 255}; st.switchOff = {255, 255, 255, 40};
        st.knob = {18, 18, 22, 255}; st.knobOff = {240, 240, 244, 255};
    }
}

namespace shape {
inline Color Mix(Color a, Color b, float t) {
    auto m = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(x + (static_cast<float>(y) - x) * t + 0.5f); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}
inline void Rect(DrawList& out, float x, float y, float w, float h, Color c) {
    if (w <= 0 || h <= 0 || c.a == 0) return;
    DrawCmd d;
    d.kind = DrawCmd::Rect;
    d.x = x; d.y = y; d.w = w; d.h = h; d.color = c;
    out.push_back(std::move(d));
}
inline void Round(DrawList& out, float x, float y, float w, float h, float r, Color c0, Color c1, float aspect = 0, int corner = 0, int middle = 0) {
    (void)aspect; (void)corner; (void)middle;
    if (w <= 0 || h <= 0 || (c0.a == 0 && c1.a == 0)) return;
    DrawCmd d;
    d.kind = DrawCmd::RoundRect;
    d.x = x; d.y = y; d.w = w; d.h = h; d.color = c0; d.color2 = c1; d.radius = r;
    out.push_back(std::move(d));
}
inline void Ring(DrawList& out, float x, float y, float w, float h, float r, float t, Color c0, Color c1, float aspect, int corner = 0) {
    (void)corner;
    if (w <= 0 || h <= 0 || t <= 0) return;
    const float tx = t * 0.5f / aspect, ty = t * 0.5f;
    DrawCmd d;
    d.kind = DrawCmd::RoundRect;
    d.x = x + tx; d.y = y + ty; d.w = w - 2 * tx; d.h = h - 2 * ty; d.color = c0; d.color2 = c1;
    d.radius = std::max(r - ty, 0.0f); d.thickness = t;
    out.push_back(std::move(d));
}
inline void Glow(DrawList& out, float x, float y, float w, float h, float r, Color c, float aspect, int layers = 4, float step = 0.0028f, int a0 = 46) {
    for (int k = layers; k >= 1; --k) {
        float e = step * static_cast<float>(k);
        Color g = c;
        g.a = static_cast<std::uint8_t>(std::clamp(a0 * (layers - k + 1) / (layers + 1), 0, 255));
        Ring(out, x - e / aspect, y - e, w + 2 * e / aspect, h + 2 * e, r + e, step * 1.6f, g, g, aspect);
    }
}
inline void Star(DrawList& out, float cx, float cy, float r, Color c, float aspect) {
    static const std::vector<std::pair<float, float>> p = [] {
        std::vector<std::pair<float, float>> v;
        for (int k = 0; k < 10; ++k) {
            const float a = 3.14159265f * (static_cast<float>(k) / 5.0f - 0.5f), q = k % 2 ? 0.44f : 1.0f;
            v.push_back({std::cos(a) * q, std::sin(a) * q});
        }
        return v;
    }();
    constexpr int kRows = 16;
    for (int k = 0; k < kRows; ++k) {
        const float y = -1.0f + 1.82f * (static_cast<float>(k) + 0.5f) / kRows;
        float x[10];
        int n = 0;
        for (std::size_t i = 0; i < p.size(); ++i) {
            const auto& a = p[i];
            const auto& b = p[(i + 1) % p.size()];
            if ((a.second <= y) != (b.second <= y)) x[n++] = a.first + (y - a.second) * (b.first - a.first) / (b.second - a.second);
        }
        std::sort(x, x + n);
        for (int i = 0; i + 1 < n; i += 2)
            Rect(out, cx + x[i] * r / aspect, cy + (y - 0.91f / kRows) * r, (x[i + 1] - x[i]) * r / aspect, 1.82f / kRows * r, c);
    }
}
inline float Enter(DrawList& out, float right, float y, float h, Color c, float aspect) {
    const float t = h * 0.17f, w = h * 1.35f / aspect, x = right - w, bar = y + h * 0.66f, headW = h * 0.52f / aspect, half = h * 0.34f;
    Round(out, right - t / aspect, y, t / aspect, bar - y + t * 0.5f, t * 0.2f, c, c);
    Round(out, x + headW * 0.8f, bar - t * 0.5f, w - headW * 0.8f, t, t * 0.2f, c, c);
    constexpr int kSteps = 12;
    for (int k = 1; k <= kSteps; ++k) {
        const float in = headW * static_cast<float>(k - 1) / kSteps, up = half * static_cast<float>(k) / kSteps;
        Round(out, x + in, bar - up, headW - in, up * 2.0f, 0.0f, c, c);
    }
    return w;
}
}

inline float TextWidth(const std::string& s, float scale, int face, const Style& st) {
    const auto& adv = detail::kAdvance[face >= 0 && face <= 2 ? face : 0];
    std::uint32_t sum = 0;
    for (unsigned char ch : s) {
        if (ch >= 32 && ch <= 126) sum += adv[ch - 32];
        else if (ch >= 0xC0 || ch < 0x80) sum += 450;
    }
    return static_cast<float>(sum) / 1000.0f * scale * st.textHeight / st.aspect;
}
inline std::string FitText(const std::string& s, float maxW, float scale, int face, const Style& st) {
    if (maxW <= 0.0f) return {};
    if (TextWidth(s, scale, face, st) <= maxW) return s;
    const float dots = TextWidth("...", scale, face, st);
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        std::size_t len = 1;
        unsigned char ch = static_cast<unsigned char>(s[i]);
        if (ch >= 0xF0) len = 4;
        else if (ch >= 0xE0) len = 3;
        else if (ch >= 0xC0) len = 2;
        std::string next = out + s.substr(i, len);
        if (TextWidth(next, scale, face, st) + dots > maxW) break;
        out = std::move(next);
        i += len;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + "...";
}

enum class Action { None, Open, Up, Down, Left, Right, Select, Back, TabPrev, TabNext };

inline const char* StarWord(int kind) { return kind == 1 ? "Standout" : "Unique"; }
inline float StarWidth(float h, const Style& st) { return h * 0.80f / st.aspect; }
inline float BadgeWidth(int kind, float h, float scale, const Style& st) { return StarWidth(h, st) + 0.002f + TextWidth(StarWord(kind), scale, st.boldFont, st); }
inline float BadgeMark(DrawList& out, int kind, float x, float y, float h, float scale, const Style& st) {
    const Color gold{255, 196, 46, 255};
    const float w = StarWidth(h, st);
    shape::Star(out, x + w * 0.5f, y + h * 0.53f, h * 0.40f, gold, st.aspect);
    DrawCmd d;
    d.kind = DrawCmd::Text;
    d.text = StarWord(kind);
    d.x = x + w + 0.002f, d.y = y + (h - scale * st.textHeight) * 0.5f, d.scale = scale, d.font = st.boldFont, d.color = gold, d.align = Align::Left;
    out.push_back(std::move(d));
    return BadgeWidth(kind, h, scale, st);
}

class Page;

struct Names { std::vector<std::string> text; std::vector<unsigned char> star; };

struct Item {
    enum Kind { Button, Toggle, Int, Float, Choice, Submenu, Section } kind = Button;
    std::string label;
    std::function<void()> onSelect;
    std::function<void()> onHover;
    bool* flag = nullptr;
    int* ival = nullptr;
    int imin = 0, imax = 0, istep = 1;
    float* fval = nullptr;
    float fmin = 0, fmax = 0, fstep = 0.1f;
    int precision = 2;
    std::vector<std::string> options;
    std::shared_ptr<const Names> names;
    int star = 0;
    std::string id;
    int StarNow() const {
        if (kind != Choice || !names || !ival || names->star.empty()) return star;
        return names->star[static_cast<std::size_t>(std::clamp(*ival, 0, static_cast<int>(names->star.size()) - 1))];
    }
    Page* page = nullptr;
    std::string tag;
    Color tagColor{90, 90, 100, 230};
    std::string hint;
    bool dim = false;
    bool enterOnly = false;
    bool amount = false;
    const std::string* live = nullptr;
    const char* lowest = nullptr;
    bool Selectable() const { return kind != Section; }
};

class Page {
public:
    explicit Page(std::string title) : title_(std::move(title)) {}
    const std::string& Title() const { return title_; }
    const std::vector<Item>& Items() const { return items_; }
    void Clear() { items_.clear(); }

    void Put(const std::string& label, std::size_t at) {
        for (std::size_t i = 0; i < items_.size(); ++i)
            if (items_[i].label == label && at < items_.size()) {
                Item it = std::move(items_[i]);
                items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(i));
                items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(at), std::move(it));
                return;
            }
    }
    Page& Section(std::string title) {
        Item i;
        i.kind = Item::Section;
        i.label = std::move(title);
        items_.push_back(std::move(i));
        return *this;
    }
    Page& Tag(std::string text, Color c) {
        if (!items_.empty()) { items_.back().tag = std::move(text); items_.back().tagColor = c; }
        return *this;
    }
    Page& Id(std::string s) {
        if (!items_.empty()) items_.back().id = std::move(s);
        return *this;
    }
    Page& Star(int s) {
        if (!items_.empty()) items_.back().star = s;
        return *this;
    }
    Page& Shown(std::shared_ptr<const Names> n) {
        if (!items_.empty() && n && n->text.size() == items_.back().options.size()) items_.back().names = std::move(n);
        return *this;
    }
    Page& Hint(std::string text) {
        if (!items_.empty()) items_.back().hint = std::move(text);
        return *this;
    }
    Page& Amount() { if (!items_.empty()) items_.back().amount = true; return *this; }
    Page& Live(const std::string* text) { if (!items_.empty()) items_.back().live = text; return *this; }
    Page& Lowest(const char* text) { if (!items_.empty()) items_.back().lowest = text; return *this; }
    Page& EnterOnly() { if (!items_.empty()) items_.back().enterOnly = true; return *this; }
    Page& Dim(bool d = true) {
        if (!items_.empty()) items_.back().dim = d;
        return *this;
    }
    Page& OnHover(std::function<void()> fn) {
        if (!items_.empty()) items_.back().onHover = std::move(fn);
        return *this;
    }

    Page& Button(std::string label, std::function<void()> fn) {
        Item i;
        i.kind = Item::Button;
        i.label = std::move(label);
        i.onSelect = std::move(fn);
        items_.push_back(std::move(i));
        return *this;
    }
    Page& Toggle(std::string label, bool* v, std::function<void()> changed = nullptr) {
        Item i;
        i.kind = Item::Toggle;
        i.label = std::move(label);
        i.flag = v;
        i.onSelect = std::move(changed);
        items_.push_back(std::move(i));
        return *this;
    }
    Page& Int(std::string label, int* v, int mn, int mx, int step = 1, std::function<void()> changed = nullptr) {
        Item i;
        i.kind = Item::Int;
        i.label = std::move(label);
        i.ival = v;
        i.imin = mn;
        i.imax = mx;
        i.istep = step;
        i.onSelect = std::move(changed);
        items_.push_back(std::move(i));
        return *this;
    }
    Page& Float(std::string label, float* v, float mn, float mx, float step = 0.1f, int precision = 2,
                std::function<void()> changed = nullptr) {
        Item i;
        i.kind = Item::Float;
        i.label = std::move(label);
        i.fval = v;
        i.fmin = mn;
        i.fmax = mx;
        i.fstep = step;
        i.precision = precision;
        i.onSelect = std::move(changed);
        items_.push_back(std::move(i));
        return *this;
    }
    Page& Choice(std::string label, int* index, std::vector<std::string> options,
                 std::function<void()> changed = nullptr) {
        Item i;
        i.kind = Item::Choice;
        i.label = std::move(label);
        i.ival = index;
        i.options = std::move(options);
        i.onSelect = std::move(changed);
        items_.push_back(std::move(i));
        return *this;
    }
    Page& Submenu(std::string label, Page& target) {
        Item i;
        i.kind = Item::Submenu;
        i.label = std::move(label);
        i.page = &target;
        items_.push_back(std::move(i));
        return *this;
    }

private:
    std::string title_;
public:
    bool live = false;
    int* category = nullptr;
    bool shelf = false;
private:
    std::vector<Item> items_;
};

inline std::string ValueText(const Item& i, bool selected = false) {
    char buf[64];
    std::string v;
    switch (i.kind) {
    case Item::Toggle: return i.flag && *i.flag ? "ON" : "OFF";
    case Item::Int:
        if (i.amount) return "";
        std::snprintf(buf, sizeof(buf), "%d", i.ival ? *i.ival : 0);
        v = i.lowest && i.ival && *i.ival <= i.imin ? i.lowest : buf;
        break;
    case Item::Float:
        std::snprintf(buf, sizeof(buf), "%.*f", i.precision, i.fval ? static_cast<double>(*i.fval) : 0.0);
        v = buf;
        break;
    case Item::Choice:
        if (!i.ival || i.options.empty()) return "";
        v = (i.names ? i.names->text : i.options)[static_cast<std::size_t>(std::clamp(*i.ival, 0, int(i.options.size()) - 1))];
        break;
    case Item::Submenu: return ">";
    default: return "";
    }
    return selected ? "<  " + v + "  >" : v;
}

class Menu {
public:
    explicit Menu(std::string title) {
        pages_.push_back(std::make_unique<Page>(std::move(title)));
        stack_.push_back({pages_.front().get(), 0});
    }
    static std::uint32_t RowHash(const std::string& page, const std::string& label) {
        std::uint32_t h = 2166136261u;
        for (const char c : page + "|" + label) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        return h;
    }
    const Item* FindRow(std::uint32_t hash) const {
        for (const auto& p : pages_) for (const Item& i : p->Items()) if (i.kind == Item::Button && i.id.empty() && !i.dim && i.onSelect && RowHash(p->Title(), i.label) == hash) return &i;
        return nullptr;
    }
    Page& Root() { return *pages_.front(); }
    Page& AddPage(std::string title) {
        pages_.push_back(std::make_unique<Page>(std::move(title)));
        return *pages_.back();
    }

    bool IsOpen() const { return open_; }
    void BannerRect(float& x, float& y, float& w, float& h) const { x = banner_.x, y = banner_.y, w = banner_.w, h = banner_.h; }
    void PanelRect(float& x, float& y, float& w, float& h, float& r) const { x = panel_.x, y = panel_.y, w = panel_.w, h = panel_.h, r = panelR_; }
    void SetHeaderExtra(float h) { headerExtra_ = h < 0.0f ? 0.0f : h; }
    void HeaderBandRect(float& x, float& y, float& w, float& h) const { x = headerBand_.x, y = headerBand_.y, w = headerBand_.w, h = headerBand_.h; }
    std::string Section() const { return stack_.size() > 1 ? stack_[1].page->Title() : std::string(); }
    void SetOpen(bool open) { open_ = open; }
    const Page& Current() const { return *stack_.back().page; }
    int Cursor() const { return stack_.back().cursor; }
    std::function<void()> onNoHover;
    void FireHover() {
        const Page* pg = (open_ && !stack_.empty()) ? stack_.back().page : nullptr;
        const int idx = pg ? stack_.back().cursor : -1;
        if (pg == hoverPage_ && idx == hoverIdx_) return;
        hoverPage_ = pg; hoverIdx_ = idx;
        if (pg && idx >= 0 && idx < static_cast<int>(pg->Items().size())) {
            const Item& it = pg->Items()[static_cast<std::size_t>(idx)];
            if (it.onHover) { it.onHover(); return; }
        }
        if (onNoHover) onNoHover();
    }
    void SetCursor(int c) {
        Frame& f = stack_.back();
        const int n = static_cast<int>(f.page->Items().size());
        f.cursor = n > 0 ? Settle(*f.page, std::clamp(c, 0, n - 1), +1) : 0;
        f.top = 0;
    }
    int ScrollTop(const Style& st) const {
        const Frame& f = stack_.back();
        int n = static_cast<int>(f.page->Items().size());
        int vis = std::max(1, st.maxVisible);
        int top = std::clamp(f.top, 0, std::max(0, n - vis));
        int want = f.cursor;
        if (want > 0 && !f.page->Items()[static_cast<std::size_t>(want - 1)].Selectable()) --want;
        if (want < top) top = want;
        if (f.cursor >= top + vis) top = f.cursor - vis + 1;
        f.top = top;
        return top;
    }
    std::pair<int, int> Position() const {
        const auto& items = Current().Items();
        int k = 0, n = 0;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            if (!items[static_cast<std::size_t>(i)].Selectable()) continue;
            ++n;
            if (i <= Cursor()) k = n;
        }
        return {n ? k : 0, n};
    }
    std::vector<int> Path() const {
        std::vector<int> p;
        for (const Frame& f : stack_) p.push_back(f.cursor);
        return p;
    }
    void RestorePath(const std::vector<int>& p) {
        stack_.resize(1);
        for (std::size_t i = 0; i < p.size(); ++i) {
            Frame& f = stack_.back();
            const auto& items = f.page->Items();
            if (items.empty()) break;
            f.cursor = Settle(*f.page, std::clamp(p[i], 0, static_cast<int>(items.size()) - 1), +1);
            const Item& it = items[static_cast<std::size_t>(f.cursor)];
            if (i + 1 < p.size() && it.kind == Item::Submenu && it.page) stack_.push_back({it.page, 0});
            else break;
        }
    }
    // The rows that lead to where the player is. Unlike Path, it survives rows that come, go or get another name.
    struct Mark { Item::Kind kind = Item::Button; std::string id, label; bool twin = false; int cursor = 0, top = 0; };
    std::vector<Mark> Place() const {
        std::vector<Mark> p;
        for (const Frame& f : stack_) {
            Mark m;
            m.cursor = f.cursor, m.top = f.top;
            const auto& items = f.page->Items();
            if (f.cursor >= 0 && f.cursor < static_cast<int>(items.size())) {
                const Item& it = items[static_cast<std::size_t>(f.cursor)];
                m.kind = it.kind, m.id = it.id, m.label = it.label;
                m.twin = Find(*f.page, m).second;
            }
            p.push_back(std::move(m));
        }
        return p;
    }
    // A submenu that is gone, or can't be told from another one, is not opened: its list is shown instead.
    void RestorePlace(const std::vector<Mark>& p) {
        stack_.resize(1);
        for (std::size_t i = 0; i < p.size(); ++i) {
            Frame& f = stack_.back();
            const auto& items = f.page->Items();
            if (items.empty()) break;
            const auto [at, twin] = Find(*f.page, p[i]);
            f.cursor = at >= 0 ? at : Settle(*f.page, std::clamp(p[i].cursor, 0, static_cast<int>(items.size()) - 1), +1);
            f.top = p[i].top + (at >= 0 ? at - p[i].cursor : 0);
            if (at < 0 || twin || p[i].twin || i + 1 == p.size()) break;
            const Item& it = items[static_cast<std::size_t>(at)];
            if (it.kind != Item::Submenu || !it.page) break;
            stack_.push_back({it.page, 0});
        }
    }
    std::string Breadcrumb(const char* sep = "  /  ") const {
        std::string s;
        for (const Frame& f : stack_) s += (s.empty() ? "" : sep) + f.page->Title();
        return s;
    }

    int ItemAt(float x, float y) const {
        for (const Hit& h : hits_)
            if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return h.idx;
        return -1;
    }
    bool OverPanel(float x, float y) const {
        return open_ && x >= panel_.x && x < panel_.x + panel_.w && y >= panel_.y && y < panel_.y + panel_.h;
    }
    void Hover(int idx) {
        if (!open_ || idx < 0) return;
        Frame& f = stack_.back();
        const auto& items = f.page->Items();
        if (idx < static_cast<int>(items.size()) && items[static_cast<std::size_t>(idx)].Selectable()) f.cursor = idx;
    }
    void Click(int idx, float x) {
        if (!open_ || idx < 0) return;
        Hover(idx);
        if (Cursor() != idx) return;
        const Item& it = Current().Items()[static_cast<std::size_t>(idx)];
        if (it.kind == Item::Int || it.kind == Item::Float || it.kind == Item::Choice) {
            float midX = 0;
            for (const Hit& h : hits_) if (h.idx == idx) midX = h.x + h.w * 0.5f;
            Adjust(it, x < midX ? -1 : +1);
            return;
        }
        Activate(it);
    }

    void Handle(Action a) {
        if (a == Action::Open) {
            open_ = !open_;
            return;
        }
        if (!open_ || a == Action::None) return;
        Frame& f = stack_.back();
        const auto& items = f.page->Items();
        int n = static_cast<int>(items.size());
        if (a == Action::Back) {
            if (stack_.size() > 1) stack_.pop_back();
            else open_ = false;
            return;
        }
        if (a == Action::TabPrev || a == Action::TabNext) {
            Tab(a == Action::TabNext ? +1 : -1);
            return;
        }
        if (n == 0) return;
        f.cursor = Settle(*f.page, std::clamp(f.cursor, 0, n - 1), +1);
        const Item& it = items[static_cast<std::size_t>(f.cursor)];
        switch (a) {
        case Action::Up: f.cursor = Settle(*f.page, (f.cursor + n - 1) % n, -1); break;
        case Action::Down: f.cursor = Settle(*f.page, (f.cursor + 1) % n, +1); break;
        case Action::Left:
        case Action::Right: {
            const int dir = (a == Action::Right) ? +1 : -1;
            if (it.kind == Item::Int || it.kind == Item::Float || it.kind == Item::Choice) { Adjust(it, dir); break; }
            if (f.page->category) {
                for (const Item& c : items) if (c.kind == Item::Choice && c.ival == f.page->category) { Adjust(c, dir); break; }
            } else if (f.page->shelf && stack_.size() > 1) Shelf(dir);
            break;
        }
        case Action::Select: Activate(it); break;
        default: break;
        }
    }

    DrawList Layout(const Style& st) const {
        DrawList out;
        hits_.clear();
        panel_ = {};
        if (!open_) return out;
        const Page& p = Current();
        const auto& items = p.Items();
        const int n = static_cast<int>(items.size());
        const int vis = std::max(1, st.maxVisible);
        const int top = ScrollTop(st);
        const int shown = std::min(vis, n - top);
        const float A = st.aspect, W = st.width, X = st.x, Y = st.y, pad = st.padX;
        const bool vice = st.highlight != st.highlight2 || st.accent != st.accent2;
        (void)vice;

        auto text = [&](std::string s, float x, float y, float scale, int face, Color c, Align al) {
            DrawCmd d;
            d.kind = DrawCmd::Text;
            d.text = std::move(s);
            d.x = x; d.y = y; d.scale = scale; d.font = face; d.color = c; d.align = al;
            out.push_back(std::move(d));
        };
        auto mid = [&](float y, float h, float scale) { return y + (h - scale * st.textHeight) * 0.5f; };
        auto pill = [&](float x, float y, float w, float h, Color c0, Color c1, int middle = 1) {
            shape::Round(out, x, y, w, h, h * 0.5f, c0, c1, A, 5, middle);
        };

        auto mix = [](Color a, Color b, float t, int alpha) {
            auto m = [&](int x, int y) { return static_cast<std::uint8_t>(std::clamp(static_cast<int>(x + (y - x) * t + 0.5f), 0, 255)); };
            return Color{m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), static_cast<std::uint8_t>(std::clamp(alpha, 0, 255))};
        };
        auto upper = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; };
        auto wrap = [&](const std::string& s, float w, float scale, int face, int lines) {
            std::vector<std::string> outL;
            std::string cur;
            std::size_t i = 0;
            while (i < s.size()) {
                std::size_t j = s.find(' ', i);
                if (j == std::string::npos) j = s.size();
                const std::string word = s.substr(i, j - i);
                const std::string tryL = cur.empty() ? word : cur + " " + word;
                if (!cur.empty() && TextWidth(tryL, scale, face, st) > w) {
                    if (static_cast<int>(outL.size()) + 1 == lines) { cur = tryL + (j < s.size() ? " " + s.substr(j + 1) : ""); break; }
                    outL.push_back(cur), cur = word;
                } else cur = tryL;
                i = j + 1;
            }
            if (!cur.empty()) outL.push_back(FitText(cur, w, scale, face, st));
            return outL;
        };
        const float r0 = std::min(st.radius, 0.007f);
        const float bannerH = st.bannerAspect > 0.0f ? W * A / st.bannerAspect : st.headerHeight * 1.35f, barH = st.subHeight * 0.90f, crumbH = st.subHeight * 0.62f;
        const float rowH = st.itemHeight * 0.80f;
        const float gapR = 0.0003f;
        const float hx = headerExtra_;
        const float listTop = Y + bannerH + hx + barH + crumbH;
        const float listH = static_cast<float>(shown) * rowH;
        const float descLine = st.descScale * st.textHeight;
        const float tipH = st.descriptions && !st.tip.empty() ? descLine * 2.0f + 0.010f : 0.0f;
        const float descH = st.descriptions ? descLine * 2.0f + 0.016f + tipH : 0.0f;
        const float hintLine = st.hintScale * st.textHeight;
        const float footH = hintLine * 2.0f + 0.016f;
        const float H = bannerH + hx + barH + crumbH + listH + 0.006f + descH + footH;
        panel_ = {X, Y, W, H, -1};

        if (st.glow) shape::Glow(out, X, Y, W, H, r0, Color{0, 0, 0, 255}, A, 3, 0.0022f, 60);
        shape::Round(out, X, Y, W, H, r0, st.panel, st.panel, A, 10, 1);

        const Color b0 = Color{st.bannerA.r, st.bannerA.g, st.bannerA.b, st.panel.a}, b1 = Color{st.bannerB.r, st.bannerB.g, st.bannerB.b, st.panel.a};
        shape::Round(out, X, Y, W, bannerH, r0, b0, b1, A, 3, 12);
        const float nameScale = st.titleScale * 1.45f;
        banner_ = {X, Y, W, bannerH, -1};
        panelR_ = r0;
        if (st.bannerAspect <= 0.0f)
            text(FitText(st.brand, W - pad * 4.0f, nameScale, st.titleFont, st), X + W * 0.5f, mid(Y, bannerH, nameScale), nameScale, st.titleFont,
                 st.title, Align::Center);
        shape::Round(out, X, Y + bannerH - 0.0022f, W, 0.0022f, 0.0f, st.accent, st.accent2, A, 0, 12);
        headerBand_ = {X, Y + bannerH, W, hx, -1};

        const float ty = Y + bannerH + hx;
        shape::Rect(out, X, ty, W, barH, st.titleBar);
        auto [k, total] = Position();
        const std::string count = (st.clock.empty() ? std::string() : st.clock + "      ") + std::to_string(k) + " / " + std::to_string(total);
        const float cntW = TextWidth(count, st.subScale, st.boldFont, st);
        text(count, X + W - pad * 1.5f, mid(ty, barH, st.subScale), st.subScale, st.boldFont, st.subText, Align::Right);
        const std::string title = p.shelf && stack_.size() > 1 ? "<  " + upper(p.Title()) + "  >" : upper(stack_.size() > 1 ? p.Title() : st.rootCaption);
        text(FitText(title, W - pad * 4.5f - cntW, st.itemScale * 1.08f, st.titleFont, st), X + pad * 1.5f, mid(ty, barH, st.itemScale * 1.08f),
             st.itemScale * 1.08f, st.titleFont, st.title, Align::Left);

        std::string path = "HOME";
        for (std::size_t s2 = 1; s2 < stack_.size(); ++s2) path += "  >  " + upper(stack_[s2].page->Title());
        const float sigW = TextWidth("MADE BY ANH", st.brandScale, st.boldFont, st);
        text("MADE BY ANH", X + W - pad * 1.5f, mid(ty + barH, crumbH, st.brandScale), st.brandScale, st.boldFont, st.accent, Align::Right);
        text(FitText(path, W - pad * 4.5f - sigW, st.brandScale, st.boldFont, st), X + pad * 1.5f, mid(ty + barH, crumbH, st.brandScale), st.brandScale,
             st.boldFont, st.textDim, Align::Left);

        const bool scroll = n > vis;
        const float scrollW = scroll ? 0.0016f : 0.0f;
        const float rowX = X + pad * 0.6f, rowW = W - pad * 1.2f - (scroll ? scrollW + 0.003f : 0.0f);
        const Color strip = st.rowStrip;
        const Color sel0 = st.rowSel0, sel1 = st.rowSel1;
        for (int row = 0; row < shown; ++row) {
            const int idx = top + row;
            const Item& it = items[static_cast<std::size_t>(idx)];
            const float ry = listTop + static_cast<float>(row) * rowH;
            const float hy = ry + gapR * 0.5f, hh = rowH - gapR;
            if (it.kind == Item::Section) {
                text(FitText(upper(it.label), rowW - 2 * pad, st.brandScale, st.boldFont, st), rowX + pad * 0.9f, ry + rowH - st.brandScale * st.textHeight - rowH * 0.18f,
                     st.brandScale, st.boldFont, st.sectionText, Align::Left);
                continue;
            }
            const bool sel = idx == Cursor();
            hits_.push_back({rowX, ry, rowW, rowH, idx});
            if (sel) {
                shape::Round(out, rowX, hy, rowW, hh, 0.003f, sel0, sel1, A, 3, 12);
                shape::Rect(out, rowX, hy, 0.0022f, hh, st.selBar.a ? st.selBar : st.accent);
            } else {
                shape::Round(out, rowX, hy, rowW, hh, 0.003f, strip, strip, A, 3, 1);
            }
            Color tc = sel ? st.textSelected : (it.dim ? st.textDim : st.text);
            float right = rowX + rowW - pad * 0.9f;
            const bool star = it.StarNow() != 0, starValue = star && it.kind == Item::Choice && it.names;
            const float starH = hh * 0.60f, starScale = st.itemScale * 0.82f, starW = star ? BadgeWidth(it.StarNow(), starH, starScale, st) + pad * 0.6f : 0.0f;
            if (it.kind == Item::Toggle) {
                const float th = hh * 0.50f, swW = th * 1.85f / A, sx = right - swW, sy = hy + (hh - th) * 0.5f;
                const bool on = it.flag && *it.flag;
                if (on) pill(sx, sy, swW, th, st.switchOn, st.switchOn2, 4);
                else pill(sx, sy, swW, th, sel ? Color{255, 255, 255, 70} : st.switchOff, sel ? Color{255, 255, 255, 70} : st.switchOff);
                const float kh = th * 0.74f, kw = kh / A, ky = sy + (th - kh) * 0.5f;
                const float kx = on ? sx + swW - kw - (th - kh) * 0.5f / A : sx + (th - kh) * 0.5f / A;
                shape::Round(out, kx, ky, kw, kh, kh * 0.5f, on ? st.knob : st.knobOff, on ? st.knob : st.knobOff, A, 5, 1);
                right = sx - pad * 0.8f;
            } else if (it.kind == Item::Button) {
                if (!it.dim) {
                    Color ec = sel ? (st.selValue.a ? st.selValue : st.accent) : st.textDim;
                    if (ec.a > 0 && ec.a < 255) { const std::uint8_t a = ec.a; ec = shape::Mix(st.panel, ec, static_cast<float>(a) / 255.0f), ec.a = 255; }
                    const float eh = hh * 0.23f;
                    right -= shape::Enter(out, right, hy + (hh - eh) * 0.5f, eh, ec, A) + pad * 0.8f;
                }
            } else {
                std::string v = it.kind == Item::Submenu ? std::string(">") : ValueText(it, sel);
                const float labelNeed = TextWidth(it.label, st.itemScale, st.boldFont, st) + pad * 2.6f;
                const float valueMax = std::max(rowW * 0.42f, (right - rowX) - labelNeed) - (starValue ? starW : 0.0f);
                if (unapplied_ && !it.amount && (unapplied_ == static_cast<const void*>(it.ival) || unapplied_ == static_cast<const void*>(it.fval))) {
                    for (const char* hint : {"ENTER to apply  ", "ENTER  "}) {
                        const std::string with = hint + v;
                        if (TextWidth(with, st.itemScale, st.font, st) <= valueMax) { v = with; break; }
                    }
                }
                if (!v.empty()) {
                    v = FitText(v, valueMax, st.itemScale, st.font, st);
                    const float vw = TextWidth(v, st.itemScale, st.font, st);
                    const Color sv = st.selValue.a ? st.selValue : st.textSelected;
                    Color vc = it.kind == Item::Submenu ? (sel ? (st.selValue.a ? sv : st.accent) : st.textDim) : (sel ? sv : st.subText);
                    if (starValue) {
                        const std::string tail = v.size() > 3 && v.compare(v.size() - 3, 3, "  >") == 0 ? "  >" : "";
                        const float edge = right - TextWidth(tail, st.itemScale, st.font, st);
                        if (!tail.empty()) text(tail, right, mid(hy, hh, st.itemScale), st.itemScale, st.font, vc, Align::Right);
                        BadgeMark(out, it.StarNow(), edge - starW + pad * 0.6f, hy + (hh - starH) * 0.5f, starH, starScale, st);
                        text(v.substr(0, v.size() - tail.size()), edge - starW, mid(hy, hh, st.itemScale), st.itemScale, st.font, vc, Align::Right);
                        right -= starW;
                    } else text(v, right, mid(hy, hh, st.itemScale), st.itemScale, it.kind == Item::Submenu ? st.boldFont : st.font, vc, Align::Right);
                    const bool slider = !it.amount && ((it.kind == Item::Int && it.ival && it.imax > it.imin) || (it.kind == Item::Float && it.fval && it.fmax > it.fmin));
                    right -= (slider ? std::max(vw, TextWidth("<  0000  >", st.itemScale, st.font, st)) : vw) + pad * 0.8f;
                    const float barW = rowW * 0.24f;
                    if (slider && !(unapplied_ && (unapplied_ == static_cast<const void*>(it.ival) || unapplied_ == static_cast<const void*>(it.fval))) && right - rowX - barW > labelNeed) {
                        const float part = std::clamp(it.kind == Item::Int ? static_cast<float>(*it.ival - it.imin) / static_cast<float>(it.imax - it.imin) : (*it.fval - it.fmin) / (it.fmax - it.fmin), 0.0f, 1.0f);
                        const float bh = hh * 0.20f, by = hy + (hh - bh) * 0.5f, bx = right - barW, nh = hh * 0.5f, nw = nh * 0.32f / A;
                        pill(bx, by, barW, bh, sel ? Color{255, 255, 255, 80} : st.switchOff, sel ? Color{255, 255, 255, 80} : st.switchOff);
                        if (part > 0.02f) pill(bx, by, barW * part, bh, sel ? st.knob : st.switchOn, sel ? st.knob : st.switchOn2, 4);
                        shape::Round(out, bx + (barW - nw) * part, hy + (hh - nh) * 0.5f, nw, nh, nw * 0.4f, st.knob, st.knob, A, 4, 1);
                        right = bx - pad * 0.8f;
                    }
                }
            }

            const std::string& tag = it.live && !it.live->empty() ? *it.live : it.tag;
            if (!tag.empty()) {
                const float tgw = TextWidth(tag, st.tagScale, st.boldFont, st) + 0.010f, tgh = hh * 0.46f;
                const float bx = right - tgw, by = hy + (hh - tgh) * 0.5f;
                shape::Round(out, bx, by, tgw, tgh, 0.002f, it.live ? Color{255, 255, 255, 34} : it.tagColor, it.live ? Color{255, 255, 255, 34} : it.tagColor, A, 3, 1);
                text(tag, bx + tgw * 0.5f, mid(by, tgh, st.tagScale), st.tagScale, st.boldFont, st.textSelected, Align::Center);
                right = bx - pad * 0.7f;
            }
            const float labelX = rowX + pad * (sel ? 1.3f : 0.9f);
            const std::string shown = FitText(it.label, right - labelX - (starValue ? 0.0f : starW), st.itemScale, st.boldFont, st);
            text(shown, labelX, mid(hy, hh, st.itemScale), st.itemScale, st.boldFont, tc, Align::Left);
            if (star && !starValue) BadgeMark(out, it.StarNow(), labelX + TextWidth(shown, st.itemScale, st.boldFont, st) + pad * 0.6f, hy + (hh - starH) * 0.5f, starH, starScale, st);
        }
        if (scroll) {
            const float sx = X + W - pad * 0.6f - scrollW, trackH = listH - 0.004f, sy = listTop + 0.002f;
            shape::Rect(out, sx, sy, scrollW, trackH, st.scrollTrack);
            const float thumbH = std::max(trackH * static_cast<float>(vis) / static_cast<float>(n), rowH * 0.6f);
            const float thumbY = sy + (trackH - thumbH) * static_cast<float>(top) / static_cast<float>(std::max(1, n - vis));
            shape::Round(out, sx, thumbY, scrollW, thumbH, 0.0f, st.accent, st.accent2, A, 0, 6);
        }

        float fy = listTop + listH + 0.006f;
        if (descH > 0.0f) {
            shape::Rect(out, X, fy, W, 0.0012f, st.divider);
            shape::Rect(out, X, fy + 0.0012f, W, descH - 0.0012f, Color{0, 0, 0, 60});
            const int c = Cursor();
            if (c >= 0 && c < n) {
                const Item& it = items[static_cast<std::size_t>(c)];
                const auto lines = wrap(it.amount && it.ival ? "Enter gives you " + std::to_string(*it.ival) + ". Left / Right: more or less. " + it.hint : it.hint, W - pad * 3.0f, st.descScale, st.font, 2);
                for (std::size_t l = 0; l < lines.size(); ++l)
                    text(lines[l], X + pad * 1.5f, fy + 0.008f + static_cast<float>(l) * descLine, st.descScale, st.font, st.descSelected, Align::Left);
            }
            if (tipH > 0.0f) {
                const float ty0 = fy + descH - tipH, x0 = X + pad * 1.5f;
                const std::string word = "Tip:  ";
                const auto lines = wrap(word + st.tip, W - pad * 3.0f, st.descScale, st.font, 2);
                shape::Rect(out, x0, ty0, W - pad * 3.0f, 0.0008f, st.divider);
                for (std::size_t l = 0; l < lines.size(); ++l) {
                    const bool first = l == 0 && lines[l].size() > word.size();
                    if (first) text("Tip:", x0, ty0 + 0.005f, st.descScale, st.boldFont, st.accent, Align::Left);
                    text(first ? lines[l].substr(word.size()) : lines[l], first ? x0 + TextWidth("Tip:", st.descScale, st.boldFont, st) + pad * 0.5f : x0, ty0 + 0.005f + static_cast<float>(l) * descLine,
                         st.descScale, st.font, st.hint, Align::Left);
                }
            }
            fy += descH;
        }

        shape::Rect(out, X, fy, W, 0.0012f, st.divider);
        const float c1 = X + pad * 1.8f, c2 = X + W * 0.52f, l1 = fy + 0.007f, l2 = l1 + hintLine + 0.002f;
        text(st.footerExtra.empty() ? "Up/Down: Navigate" : "Arrows: Move, change", c1, l1, st.hintScale, st.font, st.hint, Align::Left);
        if (st.footerExtra.empty()) text("Left/Right: Change", c2, l1, st.hintScale, st.font, st.hint, Align::Left);
        text("Enter: Select", c1, l2, st.hintScale, st.font, st.hint, Align::Left);
        text("Back: Backspace", c2, l2, st.hintScale, st.font, st.hint, Align::Left);
        if (!st.footerExtra.empty())
            text(st.footerExtra, X + W - pad * 1.8f, l1, st.hintScale, st.font, st.accent, Align::Right);
        return out;
    }

private:
    struct Frame {
        const Page* page;
        int cursor;
        mutable int top = 0;
    };
    static int Settle(const Page& p, int i, int dir) {
        const auto& items = p.Items();
        int n = static_cast<int>(items.size());
        for (int k = 0; k < n; ++k) {
            int j = ((i + dir * k) % n + n) % n;
            if (items[static_cast<std::size_t>(j)].Selectable()) return j;
        }
        return i;
    }
    // The marked row (-1: gone) and whether others look the same; then it is the one nearest to its old number.
    static std::pair<int, bool> Find(const Page& p, const Mark& m) {
        const auto& items = p.Items();
        int at = -1, n = 0;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const Item& it = items[static_cast<std::size_t>(i)];
            if (it.kind != m.kind || it.id != m.id || (m.id.empty() && it.label != m.label)) continue;
            if (!n++ || std::abs(i - m.cursor) < std::abs(at - m.cursor)) at = i;
        }
        return {at, n > 1};
    }
    void Shelf(int dir) {
        Frame& up = stack_[stack_.size() - 2];
        const auto& items = up.page->Items();
        std::vector<int> all;
        int at = -1;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const Item& it = items[static_cast<std::size_t>(i)];
            if (it.kind != Item::Submenu || !it.page || !it.page->shelf || it.page->Items().empty()) continue;
            if (it.page == stack_.back().page) at = static_cast<int>(all.size());
            all.push_back(i);
        }
        const int n = static_cast<int>(all.size());
        if (at < 0 || n < 2) return;
        up.cursor = all[static_cast<std::size_t>(((at + dir) % n + n) % n)];
        Page* const to = items[static_cast<std::size_t>(up.cursor)].page;
        unapplied_ = nullptr;
        stack_.back() = {to, Settle(*to, 0, +1)};
    }

    void Tab(int dir) {
        const auto& root = stack_.front().page->Items();
        std::vector<int> subs;
        for (int i = 0; i < static_cast<int>(root.size()); ++i)
            if (root[static_cast<std::size_t>(i)].kind == Item::Submenu && root[static_cast<std::size_t>(i)].page) subs.push_back(i);
        if (subs.empty()) return;
        int at = stack_.front().cursor;
        int k = static_cast<int>(std::find(subs.begin(), subs.end(), at) - subs.begin());
        int m = static_cast<int>(subs.size());
        if (k == m) k = dir > 0 ? -1 : 0;
        else if (stack_.size() == 1) k -= dir;
        k = ((k + dir) % m + m) % m;
        stack_.resize(1);
        stack_.front().cursor = subs[static_cast<std::size_t>(k)];
        const Item& it = root[static_cast<std::size_t>(subs[static_cast<std::size_t>(k)])];
        stack_.push_back({it.page, it.page->Items().empty() ? 0 : Settle(*it.page, 0, +1)});
    }

    static void Changed(const Item& it) {
        if (it.onSelect) it.onSelect();
    }
    void Adjust(const Item& it, int dir) {
        const bool live = !stack_.empty() && stack_.back().page && stack_.back().page->live && !it.enterOnly;
        if (live) unapplied_ = nullptr;
        else if (it.kind == Item::Int || it.kind == Item::Choice) unapplied_ = it.ival;
        else if (it.kind == Item::Float) unapplied_ = it.fval;
        switch (it.kind) {
        case Item::Int:
            if (it.ival && it.amount) {
                const int v = *it.ival - (dir < 0 ? 1 : 0), step = v < 20 ? 1 : v < 100 ? 5 : v < 1000 ? 50 : 500;
                *it.ival = std::clamp(step == 1 ? *it.ival + dir : dir > 0 ? (*it.ival / step + 1) * step : (v / step) * step, it.imin, it.imax);
            } else if (it.ival) *it.ival = std::clamp(*it.ival + dir * it.istep, it.imin, it.imax);
            break;
        case Item::Float:
            if (it.fval) *it.fval = std::clamp(*it.fval + static_cast<float>(dir) * it.fstep, it.fmin, it.fmax);
            break;
        case Item::Choice:
            if (it.ival && !it.options.empty()) {
                int m = static_cast<int>(it.options.size());
                *it.ival = ((*it.ival + dir) % m + m) % m;
            }
            break;
        default: break;
        }
        if (live && (it.kind == Item::Int || it.kind == Item::Float || it.kind == Item::Choice)) Changed(it);
    }
    void Activate(const Item& it) {
        unapplied_ = nullptr;
        switch (it.kind) {
        case Item::Button: Changed(it); break;
        case Item::Toggle:
            if (it.flag) { *it.flag = !*it.flag; Changed(it); }
            break;
        case Item::Int:
        case Item::Float:
        case Item::Choice: Changed(it); break;
        case Item::Submenu:
            if (it.page) stack_.push_back({it.page, it.page->Items().empty() ? 0 : Settle(*it.page, 0, +1)});
            break;
        default: break;
        }
    }

    struct Hit { float x, y, w, h; int idx; };
    mutable std::vector<Hit> hits_;
    mutable Hit panel_{};
    mutable Hit banner_{};
    float headerExtra_ = 0;
    mutable Hit headerBand_{};
    mutable float panelR_ = 0;
    std::vector<std::unique_ptr<Page>> pages_;
    std::vector<Frame> stack_;
    bool open_ = false;
    const void* unapplied_ = nullptr;
    const Page* hoverPage_ = nullptr;
    int hoverIdx_ = -1;
};

namespace vk {
inline constexpr std::uint32_t Back = 0x08, Return = 0x0D, Left = 0x25, Up = 0x26, Right = 0x27, Down = 0x28;
inline constexpr std::uint32_t Numpad0 = 0x60, Numpad2 = 0x62, Numpad3 = 0x63, Numpad4 = 0x64, Numpad5 = 0x65,
                               Numpad6 = 0x66, Numpad8 = 0x68, Numpad9 = 0x69, F4 = 0x73;
}

struct KeyMap {
    std::vector<std::uint32_t> open{vk::F4};
    std::vector<std::uint32_t> up{vk::Numpad8, vk::Up}, down{vk::Numpad2, vk::Down};
    std::vector<std::uint32_t> left{vk::Numpad4, vk::Left}, right{vk::Numpad6, vk::Right};
    std::vector<std::uint32_t> select{vk::Numpad5, vk::Return}, back{vk::Numpad0, vk::Back};
    std::vector<std::uint32_t> tabPrev{0x21  }, tabNext{0x22  };

    Action Map(std::uint32_t key) const {
        auto has = [key](const std::vector<std::uint32_t>& v) { return std::find(v.begin(), v.end(), key) != v.end(); };
        if (has(open)) return Action::Open;
        if (has(up)) return Action::Up;
        if (has(down)) return Action::Down;
        if (has(left)) return Action::Left;
        if (has(right)) return Action::Right;
        if (has(select)) return Action::Select;
        if (has(back)) return Action::Back;
        if (has(tabPrev)) return Action::TabPrev;
        if (has(tabNext)) return Action::TabNext;
        return Action::None;
    }
};

class InputQueue {
public:
    explicit InputQueue(KeyMap map = {}) : map_(std::move(map)) {}

    static void OnKey(std::uint32_t key, int isDown, void* user) {
        auto* q = static_cast<InputQueue*>(user);
        if (!q || !isDown) return;
        Action a = q->map_.Map(key);
        if (const std::uint32_t o = q->open_.load()) a = key == o ? Action::Open : a == Action::Open ? Action::None : a;
        if (a == Action::None) return;
        std::lock_guard lock(q->mu_);
        if (q->pending_.size() < 64) q->pending_.push_back(a);
    }

    Action Pop() {
        std::lock_guard lock(mu_);
        if (pending_.empty()) return Action::None;
        Action a = pending_.front();
        pending_.pop_front();
        return a;
    }

    void SetOpenKey(std::uint32_t key) { open_.store(key); }

private:
    KeyMap map_;
    std::atomic<std::uint32_t> open_{0};
    std::mutex mu_;
    std::deque<Action> pending_;
};

}
