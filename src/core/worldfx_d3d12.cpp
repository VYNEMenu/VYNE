#include "worldfx.h"

#include "log.h"

#include <d3d12.h>
#include <d3dcompiler.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "worldfx_shaders.inl"

namespace shvi::worldfx {
namespace {
constexpr std::uint32_t kMostVerts = 450000, kMostCovers = 300000, kMostMarks = 48;
constexpr int kTable = 11, kSets = 10, kStrips = 512;
constexpr double kStale = 350.0;

double NowMs() {
    static const double per = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / static_cast<double>(f.QuadPart); }();
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * per;
}
template <class T> void Drop(T*& p) { if (p) p->Release(), p = nullptr; }

struct Camera { double t = 0; float at[3]{}, right[3]{}, up[3]{}, ahead[3]{}, scale[2]{1, 1}; };
struct Entry {
    Camera cam; Look look{}; int eye_ticks = 0;
    std::vector<Vert> all, covers; std::vector<Mark> marks;
};

std::mutex g_mu;
std::deque<std::shared_ptr<Entry>> g_entries;
std::deque<Camera> g_cams;
std::vector<std::shared_ptr<Entry>> g_spare;
std::atomic<bool> g_any{false}, g_off{false};
struct WireEntry { double t; std::vector<Piece> all; };
std::deque<std::shared_ptr<const WireEntry>> g_wires;

struct Portal4 { float at[3], on, n[3], wide, r[3], high, u[3], age, colour[3], seen, eye[3], far_, cam[3][4], ground, see, unused[2]; };
struct Consts {
    float size[2], scale[2], right[3], time, up[3]; std::uint32_t marks; float back[3], people, map[4], fill, shine, white, linear;
    float storm[3], storm_on, storm_turn, storm_high, storm_much, unused1, storm_see[4], beam_see[4], beam[3], beam_words[9], beam_colour[3], beam_on;
    Portal4 portals[2];
};
static_assert(sizeof(Portal4) == 160 && offsetof(Consts, portals) == 224 && sizeof(Consts) == 544);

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
        if (have && at > last_at && at - last_at < 100.0 && Shift(last, strip, by)) {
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

enum Program { kCover, kPeople, kShrink, kBlur, kProfile, kStorm, kMain, kPrograms };
struct Made {
    ID3D12Device* device = nullptr; DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    ID3D12RootSignature* root = nullptr; ID3D12PipelineState* pso[kPrograms]{}; std::vector<std::uint16_t> shapes;
};
std::vector<std::uint8_t> Compile(const char* name, const char* target) {
    static const std::string text = std::string(kHlslA) + kHlslB + kHlslC + kHlslD;
    const D3D_SHADER_MACRO say[] = {{name, "1"}, {nullptr, nullptr}};
    ID3DBlob *code = nullptr, *errors = nullptr;
    const HRESULT hr = D3DCompile(text.data(), text.size(), nullptr, say, nullptr, "main", target, D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, &code, &errors);
    if (FAILED(hr)) SHVI_LOG("world effects: %s: %s", name, errors ? static_cast<const char*>(errors->GetBufferPointer()) : "not compiled");
    Drop(errors);
    std::vector<std::uint8_t> out;
    if (code) { const auto* p = static_cast<const std::uint8_t*>(code->GetBufferPointer()); if (SUCCEEDED(hr)) out.assign(p, p + code->GetBufferSize()); Drop(code); }
    return out;
}
bool Make(Made& m) {
    static std::vector<std::uint8_t> corner, whole, code[kPrograms];
    if (corner.empty()) {
        std::thread main_([] { code[kMain] = Compile("MAIN", "ps_5_0"); }), storm_([] { code[kStorm] = Compile("STORM", "ps_5_0"); }), shapes_([&m] { MakeShapes(m.shapes); });
        corner = Compile("CORNER", "vs_5_0"), whole = Compile("WHOLE", "vs_5_0");
        code[kCover] = Compile("DISTANCE", "ps_5_0"), code[kPeople] = Compile("PAINT", "ps_5_0"), code[kShrink] = Compile("SHRINK", "ps_5_0"), code[kBlur] = Compile("BLUR", "ps_5_0"), code[kProfile] = Compile("PROFILE", "ps_5_0");
        main_.join(), storm_.join(), shapes_.join();
    } else MakeShapes(m.shapes);
    if (corner.empty() || whole.empty()) return false;
    for (const auto& c : code) if (c.empty()) return false;

    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, kTable, 2, 0, 0};
    D3D12_ROOT_PARAMETER par[5]{};
    par[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    par[1].ParameterType = par[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV, par[2].Descriptor.ShaderRegister = 1;
    par[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, par[3].DescriptorTable = {1, &range};
    par[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS, par[4].Constants = {1, 0, 4};
    D3D12_STATIC_SAMPLER_DESC sam[2]{};
    for (int i = 0; i < 2; ++i) {
        sam[i].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR, sam[i].AddressU = sam[i].AddressV = sam[i].AddressW = i ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sam[i].MaxLOD = D3D12_FLOAT32_MAX, sam[i].MaxAnisotropy = 1, sam[i].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER, sam[i].ShaderRegister = static_cast<UINT>(i);
    }
    const D3D12_ROOT_SIGNATURE_DESC rd{5, par, 2, sam, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *blob = nullptr, *errors = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors);
    if (SUCCEEDED(hr)) hr = m.device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&m.root));
    Drop(blob), Drop(errors);
    if (FAILED(hr)) return false;
    for (int k = 0; k < kPrograms; ++k) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        const bool shapes = k == kCover || k == kPeople; const auto& vs = shapes ? corner : whole;
        p.pRootSignature = m.root, p.VS = {vs.data(), vs.size()}, p.PS = {code[k].data(), code[k].size()};
        p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL, p.SampleMask = UINT_MAX;
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID, p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE, p.RasterizerState.DepthClipEnable = TRUE;
        p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE, p.NumRenderTargets = 1, p.SampleDesc.Count = shapes ? 4 : 1;
        p.RTVFormats[0] = k == kCover ? DXGI_FORMAT_R32_FLOAT : k == kPeople ? DXGI_FORMAT_R8G8B8A8_UNORM : k == kProfile ? DXGI_FORMAT_R32_FLOAT : k == kMain ? m.format : DXGI_FORMAT_R16G16B16A16_FLOAT;
        if (k == kCover) p.DSVFormat = DXGI_FORMAT_D32_FLOAT, p.DepthStencilState.DepthEnable = TRUE, p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL, p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
        hr = m.device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&m.pso[k]));
        if (FAILED(hr)) { SHVI_LOG("world effects: program %d not made (0x%08lX)", k, static_cast<unsigned long>(hr)); return false; }
    }
    return true;
}

struct Tex { ID3D12Resource* r = nullptr; D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON; };
enum Rtv { rCover, rMask, rHalf0, rHalf1, rQuarter0, rQuarter1, rStormy, rProfile, kRtvs };
struct Slot { ID3D12Resource *up = nullptr, *back = nullptr; std::size_t size = 0; double profiled = 0; };
struct Eye { bool seen = false; float number = 0, at[3]{}, cam[3][4]{}; };
struct State {
    Made made; std::thread run; std::atomic<int> stage{0};
    ID3D12Resource* shapes_up = nullptr; int shapes_wait = 0; bool shapes_there = false;
    Tex cracks, noise, scene, cover, mask, half[2], quarter[2], stormy, kept, view[2], profile; ID3D12Resource* depth = nullptr;
    ID3D12DescriptorHeap *srv = nullptr, *rtv = nullptr, *dsv = nullptr; UINT srv_step = 0, rtv_step = 0;
    std::vector<Slot> slots; UINT w = 0, h = 0; DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN, raw = DXGI_FORMAT_UNKNOWN;
    Eye eye[2]; bool have_kept = false; int hold = 0; bool said = false; double learned = 0;
};
State* S() { static State* s = new State; return s; }

ID3D12Resource* Buffer(ID3D12Device* d, D3D12_HEAP_TYPE type, std::size_t size) {
    const D3D12_HEAP_PROPERTIES hp{type};
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, rd.Width = size, rd.Height = 1, rd.DepthOrArraySize = 1, rd.MipLevels = 1, rd.SampleDesc.Count = 1, rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* r = nullptr;
    d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, type == D3D12_HEAP_TYPE_READBACK ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&r));
    return r;
}
bool Picture(ID3D12Device* d, Tex& t, UINT w, UINT h, DXGI_FORMAT f, bool drawn, UINT samples = 1, float clear = 0) {
    if (t.r) return true;
    const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = w, rd.Height = h, rd.DepthOrArraySize = 1, rd.MipLevels = 1, rd.Format = f, rd.SampleDesc.Count = samples;
    if (drawn) rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    const D3D12_CLEAR_VALUE cv{f, {clear, clear, clear, clear}};
    t.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    return SUCCEEDED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, t.state, drawn ? &cv : nullptr, IID_PPV_ARGS(&t.r)));
}
constexpr D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
void Turn(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    if (from == to) return;
    D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION, b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    l->ResourceBarrier(1, &b);
}
void Turn(ID3D12GraphicsCommandList* l, Tex& t, D3D12_RESOURCE_STATES to) { Turn(l, t.r, t.state, to), t.state = to; }

bool Shapes(State& s, ID3D12GraphicsCommandList* l) {
    if (s.shapes_there) { if (s.shapes_up && --s.shapes_wait < 0) Drop(s.shapes_up); return true; }
    ID3D12Device* d = s.made.device;
    const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = kSide, rd.Height = kSide, rd.DepthOrArraySize = kSlices, rd.MipLevels = kMips, rd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT, rd.SampleDesc.Count = 1;
    if (FAILED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.cracks.r)))) return false;
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D, rd.Width = rd.Height = kCube, rd.DepthOrArraySize = kCube, rd.MipLevels = 1;
    if (FAILED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.noise.r)))) return false;
    s.cracks.state = s.noise.state = D3D12_RESOURCE_STATE_COPY_DEST;
    std::size_t size = 0; std::vector<std::size_t> at;
    const auto pitch = [](std::uint32_t side) { return (static_cast<std::size_t>(side) * 8 + 255) & ~std::size_t{255}; };
    const auto next = [&](std::uint32_t side, std::size_t rows) { at.push_back(size), size = (size + pitch(side) * rows + 511) & ~std::size_t{511}; };
    for (std::uint32_t m = 0; m < kMips; ++m) for (std::uint32_t k = 0; k < kSlices; ++k) next(kSide >> m, kSide >> m);
    next(kCube, kCube * kCube);
    s.shapes_up = Buffer(d, D3D12_HEAP_TYPE_UPLOAD, size);
    std::uint8_t* to = nullptr;
    if (!s.shapes_up || FAILED(s.shapes_up->Map(0, nullptr, reinterpret_cast<void**>(&to)))) return false;
    const std::uint16_t* from = s.made.shapes.data(); std::size_t n = 0;
    const auto put = [&](ID3D12Resource* r, UINT sub, std::uint32_t side, std::uint32_t deep) {
        for (std::size_t y = 0; y < static_cast<std::size_t>(side) * deep; ++y, from += side * 4) std::memcpy(to + at[n] + y * pitch(side), from, side * 8);
        D3D12_TEXTURE_COPY_LOCATION a{r, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX}, b{s.shapes_up, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        a.SubresourceIndex = sub, b.PlacedFootprint = {at[n], {DXGI_FORMAT_R16G16B16A16_FLOAT, side, side, deep, static_cast<UINT>(pitch(side))}};
        l->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr), ++n;
    };
    for (std::uint32_t m = 0; m < kMips; ++m) for (std::uint32_t k = 0; k < kSlices; ++k) put(s.cracks.r, m + k * kMips, kSide >> m, 1);
    put(s.noise.r, 0, kCube, kCube);
    s.shapes_up->Unmap(0, nullptr);
    Turn(l, s.cracks, kRead), Turn(l, s.noise, kRead);
    std::vector<std::uint16_t>().swap(s.made.shapes);
    s.shapes_there = true, s.shapes_wait = 16;
    return true;
}

bool Sized(State& s, const Target& t, DXGI_FORMAT raw) {
    ID3D12Device* d = t.device;
    if (s.w != t.width || s.h != t.height || s.format != static_cast<DXGI_FORMAT>(t.format) || s.raw != raw || s.slots.size() != t.slots) ReleaseSized();
    if (!s.srv) {
        s.w = t.width, s.h = t.height, s.format = static_cast<DXGI_FORMAT>(t.format), s.raw = raw, s.slots.assign(t.slots, Slot{});
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, t.slots * kSets * kTable, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
        if (FAILED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.srv)))) return false;
        hd = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kRtvs};
        if (FAILED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.rtv)))) return false;
        hd = {D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1};
        if (FAILED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.dsv)))) return false;
        s.srv_step = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV), s.rtv_step = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = s.w, rd.Height = s.h, rd.DepthOrArraySize = 1, rd.MipLevels = 1, rd.Format = DXGI_FORMAT_D32_FLOAT, rd.SampleDesc.Count = 4;
        rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
        D3D12_CLEAR_VALUE cv{}; cv.Format = DXGI_FORMAT_D32_FLOAT;
        if (FAILED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_DEPTH_WRITE, &cv, IID_PPV_ARGS(&s.depth)))) return false;
        d->CreateDepthStencilView(s.depth, nullptr, s.dsv->GetCPUDescriptorHandleForHeapStart());
        if (!Picture(d, s.scene, s.w, s.h, raw, false) || !Picture(d, s.cover, s.w, s.h, DXGI_FORMAT_R32_FLOAT, true, 4, 60000.0f) || !Picture(d, s.profile, kStrips, 1, DXGI_FORMAT_R32_FLOAT, true)) return false;
        for (Slot& k : s.slots) if (!(k.back = Buffer(d, D3D12_HEAP_TYPE_READBACK, kStrips * 4))) return false;
    }
    return true;
}
D3D12_CPU_DESCRIPTOR_HANDLE RtvAt(State& s, int i) { auto h = s.rtv->GetCPUDescriptorHandleForHeapStart(); h.ptr += static_cast<SIZE_T>(i) * s.rtv_step; return h; }

std::shared_ptr<Entry> Pick(double t, Camera& cam, std::deque<Camera>& cams) {
    std::lock_guard<std::mutex> l(g_mu);
    cams = g_cams;
    if (g_entries.empty() || NowMs() - g_entries.back()->cam.t > kStale) return nullptr;
    std::shared_ptr<Entry> best = g_entries.front();
    for (const auto& e : g_entries) if (std::fabs(e->cam.t - t) < std::fabs(best->cam.t - t)) best = e;
    if (!Delay::At(g_cams, t, cam)) cam = best->cam;
    const float dx = cam.at[0] - best->cam.at[0], dy = cam.at[1] - best->cam.at[1], dz = cam.at[2] - best->cam.at[2];
    if (dx * dx + dy * dy + dz * dz > 36.0f) cam = best->cam;
    return best;
}

struct Pass {
    State& s; const Target& t; ID3D12GraphicsCommandList* l; int slot, set = 0; D3D12_GPU_VIRTUAL_ADDRESS consts, marks;
    void Srv(D3D12_CPU_DESCRIPTOR_HANDLE to, ID3D12Resource* r, DXGI_FORMAT f, D3D12_SRV_DIMENSION dim) const {
        D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = f, v.ViewDimension = dim, v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (dim == D3D12_SRV_DIMENSION_TEXTURE2D) v.Texture2D.MipLevels = 1;
        else if (dim == D3D12_SRV_DIMENSION_TEXTURE3D) v.Texture3D.MipLevels = 1;
        else if (dim == D3D12_SRV_DIMENSION_TEXTURE2DARRAY) v.Texture2DArray.MipLevels = kMips, v.Texture2DArray.ArraySize = kSlices;
        t.device->CreateShaderResourceView(r, &v, to);
    }
    void Whole(Program p, D3D12_CPU_DESCRIPTOR_HANDLE to, UINT w, UINT h, UINT way = 0, ID3D12Resource* source = nullptr) {
        const auto light = DXGI_FORMAT_R16G16B16A16_FLOAT; const auto two = D3D12_SRV_DIMENSION_TEXTURE2D;
        const SIZE_T first = static_cast<SIZE_T>(slot * kSets + set++) * kTable * s.srv_step;
        D3D12_CPU_DESCRIPTOR_HANDLE c = s.srv->GetCPUDescriptorHandleForHeapStart(); c.ptr += first;
        const auto put = [&](ID3D12Resource* r, DXGI_FORMAT f, D3D12_SRV_DIMENSION dim) { Srv(c, r, f, dim), c.ptr += s.srv_step; };
        put(s.cover.r, DXGI_FORMAT_R32_FLOAT, D3D12_SRV_DIMENSION_TEXTURE2DMS), put(s.scene.r, s.format, two), put(s.mask.r, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_SRV_DIMENSION_TEXTURE2DMS);
        put(s.half[0].r, light, two), put(s.quarter[0].r, light, two), put(s.cracks.r, light, D3D12_SRV_DIMENSION_TEXTURE2DARRAY), put(s.noise.r, light, D3D12_SRV_DIMENSION_TEXTURE3D);
        put(s.view[0].r, s.format, two), put(s.view[1].r, s.format, two), put(s.stormy.r, light, two), put(source, light, two);
        D3D12_GPU_DESCRIPTOR_HANDLE g = s.srv->GetGPUDescriptorHandleForHeapStart(); g.ptr += first;
        const float area[2] = {static_cast<float>(w), static_cast<float>(h)}; std::uint32_t run[4] = {0, 0, way, 0}; std::memcpy(run, area, 8);
        l->SetPipelineState(s.made.pso[p]);
        l->SetGraphicsRootDescriptorTable(3, g), l->SetGraphicsRoot32BitConstants(4, 4, run, 0);
        View(w, h), l->OMSetRenderTargets(1, &to, FALSE, nullptr), l->DrawInstanced(3, 1, 0, 0);
    }
    void View(UINT w, UINT h) const {
        const D3D12_VIEWPORT vp{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1}; const D3D12_RECT sr{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        l->RSSetViewports(1, &vp), l->RSSetScissorRects(1, &sr);
    }
};
void Copy(ID3D12GraphicsCommandList* l, ID3D12Resource* picture, Tex& other, bool to_picture) {
    Turn(l, picture, D3D12_RESOURCE_STATE_RENDER_TARGET, to_picture ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE), Turn(l, other, to_picture ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COPY_DEST);
    if (to_picture) l->CopyResource(picture, other.r); else l->CopyResource(other.r, picture);
    Turn(l, picture, to_picture ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET), Turn(l, other, kRead);
}
#include "worldfx_figure.inl"
}
std::uint32_t SubmitFigure(const Body* b) { return figure::Take(b); }
std::uint32_t FigurePage(const std::uint32_t* x, std::uint32_t w, std::uint32_t h) { return figure::TakePage(x, w, h); }
void FigureOff(const char* why) { figure::Stop(why); }
void DrawFigure(const Target& t) { figure::Draw(t); }
bool WantsFigure() { return figure::Want(); }

void Off(const char* why) { if (!g_off.exchange(true)) SHVI_LOG("world effects: off for this session: %s", why); }
bool Wants() { return g_any.load(std::memory_order_relaxed) && !g_off.load(std::memory_order_relaxed); }

std::uint32_t Submit(const Look* look) {
    if (g_off) return 0;
    if (!look) { std::lock_guard<std::mutex> l(g_mu); g_entries.clear(), g_cams.clear(), g_wires.clear(), g_any = false; return 1; }
    if (look->size != sizeof(Look) || !(look->scale[0] > 0.05f) || !(look->scale[1] > 0.05f)) return 0;
    for (const float v : {look->words.camera[0], look->words.camera[1], look->words.camera[2], look->right[0], look->up[0], look->ahead[0], look->scale[0], look->scale[1]}) if (!std::isfinite(v)) return 0;
    std::shared_ptr<Entry> e;
    { std::lock_guard<std::mutex> l(g_mu); for (auto& p : g_spare) if (p && p.use_count() == 1) { e = std::move(p), p = nullptr; break; } std::erase(g_spare, nullptr); }
    if (!e) e = std::make_shared<Entry>();
    e->look = *look;
    const auto take = [](auto& to, const auto* from, std::uint32_t n, std::uint32_t most) { if (from && n) to.assign(from, from + std::min(n, most)); else to.clear(); };
    take(e->all, look->all, look->corners / 3 * 3, kMostVerts), take(e->covers, look->all_covers, look->covers / 3 * 3, kMostCovers), take(e->marks, look->all_marks, look->marks, kMostMarks);
    Camera& c = e->cam;
    c.t = NowMs(), std::copy_n(look->words.camera, 3, c.at), std::copy_n(look->right, 3, c.right), std::copy_n(look->up, 3, c.up), std::copy_n(look->ahead, 3, c.ahead), std::copy_n(look->scale, 2, c.scale);
    std::lock_guard<std::mutex> l(g_mu);
    e->eye_ticks = !g_entries.empty() && g_entries.back()->look.words.eye == look->words.eye ? g_entries.back()->eye_ticks + 1 : 0;
    g_entries.push_back(std::move(e)), g_cams.push_back(c);
    while (g_entries.size() > 24 || (g_entries.size() > 2 && c.t - g_entries.front()->cam.t > 220.0)) { if (g_spare.size() < 4) g_spare.push_back(std::move(g_entries.front())); g_entries.pop_front(); }
    while (g_cams.size() > 200 || (g_cams.size() > 2 && c.t - g_cams.front().t > 600.0)) g_cams.pop_front();
    g_any = true;
    return 1;
}
std::uint32_t SubmitWires(const Piece* pieces, std::uint32_t many) {
    if (g_off || !g_any) return 0;
    auto e = std::make_shared<WireEntry>();
    e->t = NowMs();
    if (pieces && many) e->all.assign(pieces, pieces + std::min(many, 60000u));
    std::lock_guard<std::mutex> l(g_mu);
    g_wires.push_back(std::move(e));
    while (g_wires.size() > 32 || (g_wires.size() > 2 && g_wires.back()->t - g_wires.front()->t > 250.0)) g_wires.pop_front();
    return 1;
}
void Wires(std::vector<WireCorner>& tri, std::vector<WireLine>& line) {
    tri.clear(), line.clear();
    std::shared_ptr<const WireEntry> e; Camera cam;
    {
        std::lock_guard<std::mutex> l(g_mu);
        const double now = NowMs(), t = now - g_delay.now;
        if (g_wires.empty() || g_cams.empty() || now - g_wires.back()->t > kStale) { g_wires.clear(); return; }
        e = g_wires.front();
        for (const auto& w : g_wires) if (std::fabs(w->t - t) < std::fabs(e->t - t)) e = w;
        if (!Delay::At(g_cams, t, cam)) cam = g_cams.front();
    }
    const auto spot = [&](const float* p, float& x, float& y) {
        const float d[3] = {p[0] - cam.at[0], p[1] - cam.at[1], p[2] - cam.at[2]}, w = Dot(d, cam.ahead);
        if (!(w > 0.03f)) return false;
        x = (Dot(d, cam.right) * cam.scale[0] / w + 1) * 0.5f, y = (1 - Dot(d, cam.up) * cam.scale[1] / w) * 0.5f;
        return std::fabs(x) < 20.0f && std::fabs(y) < 20.0f;
    };
    for (const Piece& p : e->all) {
        float x[3], y[3];
        if (!spot(p.a, x[0], y[0]) || !spot(p.b, x[1], y[1])) continue;
        if (p.thick > 0) line.push_back({x[0], y[0], x[1], y[1], p.colour, p.thick});
        else if (spot(p.c, x[2], y[2])) for (int i = 0; i < 3; ++i) tri.push_back({x[i], y[i], p.colour});
    }
}

void Draw(const Target& t) {
    if (!Wants() || !t.width || !t.height) return;
    State& s = *S();
    const DXGI_FORMAT format = static_cast<DXGI_FORMAT>(t.format);
    if (s.stage == 3 && (s.made.device != t.device || s.made.format != format)) ReleaseAll();
    if (s.stage == 0) {
        if (s.run.joinable()) s.run.join();
        s.made.device = t.device, t.device->AddRef(), s.made.format = format, s.stage = 1;
        s.run = std::thread([&s] {
            const double from = NowMs();
            if (Make(s.made)) { SHVI_LOG("world effects: ready after %.1f s", (NowMs() - from) / 1000.0); s.stage = 2; }
            else Off("the programs could not be made");
        });
        return;
    }
    if (s.stage == 1) return;
    if (s.stage == 2) s.run.join(), s.stage = 3;

    const D3D12_RESOURCE_DESC pd = t.picture->GetDesc();
    if (pd.SampleDesc.Count != 1 || !Sized(s, t, pd.Format) || !Shapes(s, t.list)) { Off("not enough of the card's memory, or a picture of an unknown kind"); return; }
    ID3D12GraphicsCommandList* l = t.list;
    Slot& slot = s.slots[t.slot % s.slots.size()];
    const double now = NowMs();
    Camera cam; std::deque<Camera> cams;
    const std::shared_ptr<Entry> e = Pick(now - g_delay.now, cam, cams);
    if (slot.profiled > 0) {
        void* p = nullptr; const D3D12_RANGE read{0, kStrips * 4}, none{0, 0};
        if (SUCCEEDED(slot.back->Map(0, &read, &p))) { std::array<float, kStrips> strip; std::memcpy(strip.data(), p, sizeof(strip)); slot.back->Unmap(0, &none); g_delay.Learn(strip, slot.profiled, cams); }
        slot.profiled = 0;
        if (now - s.learned > 60000.0 && g_delay.much > 10) s.learned = now, SHVI_LOG("world effects: the picture is %.0f ms behind", g_delay.now);
    }
    if (!e) { s.have_kept = false, s.hold = 0; return; }
    const Look& k = e->look; const Words& w = k.words;

    Copy(l, t.picture, s.scene, false);
    ID3D12DescriptorHeap* heaps[] = {s.srv};
    const int eye = static_cast<int>(w.eye) - 1;
    if ((eye == 0 || eye == 1) && e->eye_ticks >= 6 && w.portals[eye].on > 0 && (!s.eye[eye].seen || s.eye[eye].number != w.portals[eye].number)) {
        if (Picture(t.device, s.view[eye], s.w, s.h, pd.Format, false)) {
            Copy(l, t.picture, s.view[eye], false);
            Eye& y = s.eye[eye]; y.seen = true, y.number = w.portals[eye].number; std::copy_n(e->cam.at, 3, y.at);
            for (int a = 0; a < 3; ++a) y.cam[0][a] = e->cam.right[a], y.cam[1][a] = e->cam.up[a], y.cam[2][a] = -e->cam.ahead[a];
            y.cam[0][3] = e->cam.scale[0], y.cam[1][3] = e->cam.scale[1];
        }
    }
    const bool keep = w.keep != 0 || g_entries.empty();
    if (keep && s.have_kept) s.hold = 4;
    if (s.have_kept && s.hold > 0) { if (!keep) --s.hold; Copy(l, t.picture, s.kept, true); return; }
    s.have_kept = false;

    const std::size_t bytes = 4096 + sizeof(Mark) * kMostMarks + (e->all.size() + e->covers.size()) * sizeof(Vert);
    if (slot.size < bytes) { Drop(slot.up); slot.size = bytes + bytes / 2; slot.up = Buffer(t.device, D3D12_HEAP_TYPE_UPLOAD, slot.size); if (!slot.up) { slot.size = 0; return; } }
    std::uint8_t* to = nullptr; const D3D12_RANGE none{0, 0};
    if (FAILED(slot.up->Map(0, &none, reinterpret_cast<void**>(&to)))) return;
    const auto from_cam = [&](const float* p, float* o) { for (int a = 0; a < 3; ++a) o[a] = p[a] - cam.at[a]; };
    Consts f{};
    f.size[0] = static_cast<float>(s.w), f.size[1] = static_cast<float>(s.h), f.scale[0] = cam.scale[0], f.scale[1] = cam.scale[1];
    std::copy_n(cam.right, 3, f.right), std::copy_n(cam.up, 3, f.up); for (int a = 0; a < 3; ++a) f.back[a] = -cam.ahead[a];
    f.time = w.time, f.marks = static_cast<std::uint32_t>(e->marks.size()), f.people = e->all.empty() ? 0.0f : 1.0f, f.fill = w.fill, f.shine = w.shine, f.white = t.white, f.linear = t.linear ? 1.0f : 0.0f;
    f.map[0] = k.map[0] * f.size[0], f.map[1] = k.map[1] * f.size[1], f.map[2] = k.map[2] * f.size[0], f.map[3] = k.map[3] * f.size[1];
    if (w.beam_on > 0) f.map[2] = f.map[0];
    from_cam(w.storm, f.storm), f.storm_on = w.storm_on, f.storm_turn = w.storm_turn, f.storm_high = w.storm_high, f.storm_much = w.storm_much, std::copy_n(k.storm_see, 4, f.storm_see), std::copy_n(k.beam_see, 4, f.beam_see);
    from_cam(w.beam, f.beam), std::copy_n(w.beam_words, 9, f.beam_words), std::copy_n(w.beam_colour, 3, f.beam_colour), f.beam_on = w.beam_on;
    bool portals = false;
    for (int i = 0; i < 2; ++i) {
        const Portal& p = w.portals[i]; Portal4& o = f.portals[i]; const Eye& y = s.eye[i];
        from_cam(p.at, o.at), o.on = p.on, std::copy_n(p.n, 3, o.n), o.wide = p.wide, std::copy_n(p.r, 3, o.r), o.high = p.high, std::copy_n(p.u, 3, o.u), o.age = p.age, std::copy_n(p.colour, 3, o.colour);
        o.seen = y.seen && y.number == p.number ? 1.0f : 0.0f, from_cam(y.at, o.eye), std::memcpy(o.cam, y.cam, sizeof(o.cam)), o.far_ = std::max(0.5f, k.portal_far[i]), o.ground = k.portal_ground[i], o.see = k.portal_see[i];
        portals |= p.on > 0;
    }
    std::memcpy(to, &f, sizeof(f));
    Mark* m = reinterpret_cast<Mark*>(to + 4096);
    for (const Mark& q : e->marks) { Mark r = q; from_cam(q.at, r.at); std::memcpy(m++, &r, sizeof(r)); }
    const std::size_t verts_at = 4096 + sizeof(Mark) * kMostMarks, covers_at = verts_at + e->all.size() * sizeof(Vert);
    Vert* v = reinterpret_cast<Vert*>(to + verts_at);
    for (const auto* from : {&e->all, &e->covers}) for (const Vert& q : *from) { const Vert r{{q.at[0] - cam.at[0], q.at[1] - cam.at[1], q.at[2] - cam.at[2]}, q.colour}; std::memcpy(v++, &r, sizeof(r)); }
    slot.up->Unmap(0, nullptr);

    const D3D12_GPU_VIRTUAL_ADDRESS base = slot.up->GetGPUVirtualAddress();
    Pass pass{s, t, l, static_cast<int>(t.slot % s.slots.size()), 0, base, base + 4096};
    l->SetDescriptorHeaps(1, heaps);
    l->SetGraphicsRootSignature(s.made.root);
    l->SetGraphicsRootConstantBufferView(0, base), l->SetGraphicsRootShaderResourceView(1, base + verts_at), l->SetGraphicsRootShaderResourceView(2, base + 4096);
    l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const auto rtv = [&](int i, Tex& x, DXGI_FORMAT ff, bool ms = false) {
        D3D12_RENDER_TARGET_VIEW_DESC vd{}; vd.Format = ff, vd.ViewDimension = ms ? D3D12_RTV_DIMENSION_TEXTURE2DMS : D3D12_RTV_DIMENSION_TEXTURE2D;
        t.device->CreateRenderTargetView(x.r, &vd, RtvAt(s, i)); return RtvAt(s, i);
    };
    const bool things = !e->marks.empty() || portals || w.beam_on > 0 || w.storm_on > 0;
    {
        const auto r = rtv(rCover, s.cover, DXGI_FORMAT_R32_FLOAT, true); const auto d = s.dsv->GetCPUDescriptorHandleForHeapStart();
        const float far_[4] = {60000.0f, 60000.0f, 60000.0f, 60000.0f};
        Turn(l, s.cover, D3D12_RESOURCE_STATE_RENDER_TARGET);
        l->ClearRenderTargetView(r, far_, 0, nullptr);
        if (things && !e->covers.empty()) {
            l->ClearDepthStencilView(d, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr), l->OMSetRenderTargets(1, &r, FALSE, &d), pass.View(s.w, s.h);
            l->SetGraphicsRootShaderResourceView(1, base + covers_at), l->SetPipelineState(s.made.pso[kCover]), l->DrawInstanced(static_cast<UINT>(e->covers.size()), 1, 0, 0);
            l->SetGraphicsRootShaderResourceView(1, base + verts_at);
        }
        Turn(l, s.cover, kRead);
    }
    const auto light = DXGI_FORMAT_R16G16B16A16_FLOAT; const UINT hw = (s.w + 1) / 2, hh = (s.h + 1) / 2, qw = (s.w + 3) / 4, qh = (s.h + 3) / 4;
    bool ok = Picture(t.device, s.mask, s.w, s.h, DXGI_FORMAT_R8G8B8A8_UNORM, true, 4);
    if (!e->all.empty()) {
        for (int i = 0; i < 2; ++i) ok = ok && Picture(t.device, s.half[i], hw, hh, light, true) && Picture(t.device, s.quarter[i], qw, qh, light, true);
        if (!ok) { Off("not enough of the card's memory"); return; }
        const auto r = rtv(rMask, s.mask, DXGI_FORMAT_R8G8B8A8_UNORM, true); const float clear[4] = {};
        Turn(l, s.mask, D3D12_RESOURCE_STATE_RENDER_TARGET);
        l->ClearRenderTargetView(r, clear, 0, nullptr), l->OMSetRenderTargets(1, &r, FALSE, nullptr), pass.View(s.w, s.h), l->SetPipelineState(s.made.pso[kPeople]), l->DrawInstanced(static_cast<UINT>(e->all.size()), 1, 0, 0);
        Turn(l, s.mask, kRead);
        const auto step = [&](Program p, Tex& x, int i, UINT aw, UINT ah, UINT way, Tex* from) { Turn(l, x, D3D12_RESOURCE_STATE_RENDER_TARGET), pass.Whole(p, rtv(i, x, light), aw, ah, way, from ? from->r : nullptr), Turn(l, x, kRead); };
        step(kShrink, s.half[0], rHalf0, hw, hh, 0, nullptr);
        step(kBlur, s.half[1], rHalf1, hw, hh, 0, &s.half[0]), step(kBlur, s.half[0], rHalf0, hw, hh, 1, &s.half[1]);
        step(kBlur, s.quarter[1], rQuarter1, qw, qh, 0, &s.half[0]), step(kBlur, s.quarter[0], rQuarter0, qw, qh, 1, &s.quarter[1]);
    }
    if (w.storm_on > 0 && Picture(t.device, s.stormy, hw, hh, light, true)) Turn(l, s.stormy, D3D12_RESOURCE_STATE_RENDER_TARGET), pass.Whole(kStorm, rtv(rStormy, s.stormy, light), hw, hh, 7), Turn(l, s.stormy, kRead);
    if (ok && (things || !e->all.empty() || keep)) pass.Whole(kMain, D3D12_CPU_DESCRIPTOR_HANDLE{static_cast<SIZE_T>(t.rtv)}, s.w, s.h, 7);
    {
        Turn(l, s.profile, D3D12_RESOURCE_STATE_RENDER_TARGET), pass.Whole(kProfile, rtv(rProfile, s.profile, DXGI_FORMAT_R32_FLOAT), kStrips, 1), Turn(l, s.profile, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION a{slot.back, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT}, b{s.profile.r, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        a.PlacedFootprint = {0, {DXGI_FORMAT_R32_FLOAT, kStrips, 1, 1, kStrips * 4}};
        l->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr), Turn(l, s.profile, kRead), slot.profiled = now;
    }
    if (keep && Picture(t.device, s.kept, s.w, s.h, pd.Format, false)) Copy(l, t.picture, s.kept, false), s.have_kept = true, s.hold = 4;
    if (!s.said) s.said = true, SHVI_LOG("world effects: drawn by the menu itself: %zu triangles in the light, %zu in front, %zu marks", e->all.size() / 3, e->covers.size() / 3, e->marks.size());
}

void ReleaseSized() {
    figure::Sized();
    State& s = *S();
    for (Tex* t : {&s.scene, &s.cover, &s.mask, &s.half[0], &s.half[1], &s.quarter[0], &s.quarter[1], &s.stormy, &s.kept, &s.view[0], &s.view[1], &s.profile}) Drop(t->r);
    Drop(s.depth), Drop(s.srv), Drop(s.rtv), Drop(s.dsv);
    for (Slot& k : s.slots) Drop(k.up), Drop(k.back);
    s.slots.clear(), s.have_kept = false, s.hold = 0, s.eye[0] = s.eye[1] = Eye{}, g_delay.have = false;
}
void ReleaseAll() {
    State& s = *S();
    if (s.run.joinable()) s.run.join();
    ReleaseSized();
    Drop(s.cracks.r), Drop(s.noise.r), Drop(s.shapes_up), s.shapes_there = false;
    for (auto& p : s.made.pso) Drop(p);
    Drop(s.made.root), Drop(s.made.device), s.stage = 0;
}
namespace testing {
bool Ready() { return S()->stage >= 2; }
float Delay() { return static_cast<float>(g_delay.now); }
}
}
