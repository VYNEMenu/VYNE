namespace figure {
struct Corner { float at[3], before[3], normal[3], colour[3], uv[2]; };
static_assert(sizeof(Corner) == 56);
struct Shown { double t = 0; std::vector<Corner> corners; std::vector<std::uint32_t> index; std::uint32_t solid = 0; float eye[3]{}, right[3]{}, up[3]{}, ahead[3]{}, tan_half = 0.5f, middle[3]{}, shadow[4]{}, hidden[48]{}; };
struct Page { std::vector<std::uint32_t> texels; std::uint32_t w = 0, h = 0; };
struct Words { float right[3], scale_x, up[3], scale_y, ahead[3], linear_, middle[3], white, shadow[4], size[2], spot[2], hidden[48]; };
static_assert(sizeof(Words) == 288);
std::mutex mu; std::deque<std::shared_ptr<const Shown>> shown; std::shared_ptr<const Page> page; std::atomic<bool> there{false}, off{false}; float soft[48]{}; double soft_at = 0;
constexpr char kHlsl[] = R"(
cbuffer W : register(b0) { float3 right; float scale_x; float3 up; float scale_y; float3 ahead; float linear_; float3 middle; float white; float4 shadow; float2 size; float2 spot; float4 hidden[12]; };
struct Corner { float3 at; float3 normal; float3 colour; float2 uv; };
StructuredBuffer<Corner> corners : register(t0); StructuredBuffer<uint> index : register(t1);
Texture2D<float4> page : register(t2); Texture2D<float4> behind : register(t3); Texture2D<float4> drawn : register(t4);
SamplerState lin : register(s0);
struct V { float4 at : SV_Position; float3 p : P; float3 n : N; float3 c : C; float2 uv : UV; nointerpolation float3 light : L; };
float3 seen(float3 c) { c = max(c, 0); return linear_ > 0.5 ? pow(saturate(c / max(white, 0.01)), 1 / 2.2) : saturate(c); }
float cell(int x, int y) { int i = clamp(y, 0, 7) * 6 + clamp(x, 0, 5); return hidden[i / 4][i % 4]; }
float open_at(float2 px) {   // how much of this place is not behind something: between the 48 places it goes over softly
    float3 m = middle; float w = max(dot(m, ahead), 0.05);
    float2 f = float2(px.x / size.x * 2 - 1, 1 - px.y / size.y * 2) * w / float2(scale_x, scale_y) - float2(dot(m, right), dot(m, up));
    float2 g = float2((f.x + 1) * 3, (1 - f.y) * 4) - 0.5; int2 i = int2(floor(g)); float2 k = smoothstep(0, 1, frac(g));
    return 1 - lerp(lerp(cell(i.x, i.y), cell(i.x + 1, i.y), k.x), lerp(cell(i.x, i.y + 1), cell(i.x + 1, i.y + 1), k.x), k.y);
}
float4 clip_of(float3 p) { float w = dot(p, ahead); return float4(dot(p, right) * scale_x, dot(p, up) * scale_y, 0.04, w); }
#if defined(BODY)
V main(uint n : SV_VertexID) {
    Corner c = corners[index[n]]; V o; o.at = clip_of(c.at), o.p = c.at, o.n = c.normal, o.c = c.colour, o.uv = c.uv;
    float3 sum = 0;   // the light where it stands: 32 places round it by their logarithms, so that a lamp does not outshine all else
    [unroll] for (int i = 0; i < 32; ++i) { float a = i * 2.39996, r = sqrt((i + 0.5) / 32.0); float2 q = spot + float2(cos(a), sin(a)) * r * float2(size.y / size.x, 1) * 0.22; sum += log(seen(behind.Load(int3(clamp(q, 0.0, 0.999) * size, 0)).rgb) + 0.02); }
    o.light = exp(sum / 32); return o;
}
#elif defined(SHADOW_V)
V main(uint n : SV_VertexID) { float2 q = float2((n == 1 || n == 2 || n == 4) ? 1 : -1, (n == 2 || n == 4 || n == 5) ? 1 : -1); V o = (V)0; o.p = shadow.xyz + float3(q * shadow.w, 0.03), o.uv = q, o.at = clip_of(o.p); return o; }
#elif defined(SHADOW_P)
float4 main(V v) : SV_Target { return float4(0, 0, 0, 0.45 * (1 - smoothstep(0.45, 1.0, length(v.uv))) * open_at(v.at.xy)); }
#elif defined(WHOLE)
float4 main(uint n : SV_VertexID) : SV_Position { return float4(n == 1 ? 3 : -1, n == 2 ? -3 : 1, 0, 1); }
#elif defined(SOLID)
float4 main(V v) : SV_Target {
    float4 paint = page.Sample(lin, v.uv); float3 n = normalize(v.n + 1e-6), c = lerp(v.c, paint.rgb, paint.a);
    float grey = dot(v.light, float3(0.2126, 0.7152, 0.0722)); float3 tint = lerp(float3(1, 1, 1), v.light / max(grey, 0.02), 0.25);
    float shade = 0.62 + 0.20 * n.z + 0.34 * saturate(dot(n, normalize(float3(0.5, -0.4, 0.75))));
    float a = open_at(v.at.xy); return float4(saturate(c * shade * tint * clamp(0.30 + 1.25 * grey, 0.30, 1.05)) * a, a);
}
#elif defined(GLOW)
float4 main(V v) : SV_Target { float4 paint = page.Sample(lin, v.uv); float3 c = v.c * lerp(float3(1, 1, 1), paint.rgb, paint.a); c = c / (1 + 0.35 * max(c.r, max(c.g, c.b))); return float4(saturate(c) * open_at(v.at.xy) * 0.85, 0); }
#else
float4 main(float4 at : SV_Position) : SV_Target {
    float4 d = drawn.Load(int3(at.xy, 0)); if (!any(d > 0)) discard;
    float3 under = behind.Load(int3(at.xy, 0)).rgb; if (linear_ < 0.5) return float4(under * (1 - d.a) + d.rgb, 1);
    float3 o = seen(under) * (1 - d.a) + d.rgb; return float4(d.a > 0 || any(d.rgb > 0.004) ? pow(saturate(o), 2.2) * white : under, 1);
}
#endif
)";
enum Pso { pShadow, pSolid, pGlow, pLay, kPsos };
struct Old { ID3D12Resource* r; int wait; };
struct GpuCorner { float at[3], normal[3], colour[3], uv[2]; };
struct Card {
    ID3D12Device* device = nullptr; DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN; ID3D12RootSignature* root = nullptr; ID3D12PipelineState* pso[kPsos]{}; std::thread run; std::atomic<int> stage{0};
    ID3D12DescriptorHeap *srv = nullptr, *rtv = nullptr, *dsv = nullptr; ID3D12Resource* depth = nullptr; Tex many, one, behind, paint; std::shared_ptr<const Page> painted; std::vector<Old> old;
    std::vector<Slot> slots; UINT w = 0, h = 0, step = 0; DXGI_FORMAT raw = DXGI_FORMAT_UNKNOWN; bool said = false;
};
Card* C() { static Card* c = new Card; return c; }
bool Programs(Card& c) {
    const auto make = [](const char* name, const char* target) {
        const D3D_SHADER_MACRO say[] = {{name, "1"}, {nullptr, nullptr}}; ID3DBlob *code = nullptr, *errors = nullptr;
        if (FAILED(D3DCompile(kHlsl, sizeof(kHlsl) - 1, nullptr, say, nullptr, "main", target, D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, &code, &errors))) SHVI_LOG("figure: %s: %s", name, errors ? static_cast<const char*>(errors->GetBufferPointer()) : "not compiled");
        Drop(errors); return code;
    };
    ID3DBlob *vs[kPsos] = {make("SHADOW_V", "vs_5_0"), make("BODY", "vs_5_0"), nullptr, make("WHOLE", "vs_5_0")}, *ps[kPsos] = {make("SHADOW_P", "ps_5_0"), make("SOLID", "ps_5_0"), make("GLOW", "ps_5_0"), make("LAY", "ps_5_0")};
    bool ok = vs[0] && vs[1] && vs[3] && ps[0] && ps[1] && ps[2] && ps[3];
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 2, 0, 0};
    D3D12_ROOT_PARAMETER par[4]{};
    par[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV, par[1].ParameterType = par[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV, par[2].Descriptor.ShaderRegister = 1, par[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, par[3].DescriptorTable = {1, &range};
    D3D12_STATIC_SAMPLER_DESC sam{}; sam.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR, sam.AddressU = sam.AddressV = sam.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP, sam.MaxLOD = D3D12_FLOAT32_MAX, sam.MaxAnisotropy = 1, sam.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    const D3D12_ROOT_SIGNATURE_DESC rd{4, par, 1, &sam, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *blob = nullptr, *errors = nullptr;
    ok = ok && SUCCEEDED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors)) && SUCCEEDED(c.device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.root)));
    Drop(blob), Drop(errors);
    for (int k = 0; ok && k < kPsos; ++k) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{}; ID3DBlob* v = vs[k == pGlow ? pSolid : k];
        p.pRootSignature = c.root, p.VS = {v->GetBufferPointer(), v->GetBufferSize()}, p.PS = {ps[k]->GetBufferPointer(), ps[k]->GetBufferSize()}, p.SampleMask = UINT_MAX;
        auto& b = p.BlendState.RenderTarget[0]; b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (k != pLay) b.BlendEnable = TRUE, b.SrcBlend = D3D12_BLEND_ONE, b.DestBlend = k == pGlow ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA, b.BlendOp = b.BlendOpAlpha = D3D12_BLEND_OP_ADD, b.SrcBlendAlpha = D3D12_BLEND_ONE, b.DestBlendAlpha = b.DestBlend;
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID, p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE, p.RasterizerState.DepthClipEnable = TRUE, p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets = 1, p.RTVFormats[0] = k == pLay ? c.format : DXGI_FORMAT_R8G8B8A8_UNORM, p.SampleDesc.Count = k == pLay ? 1 : 4;
        if (k != pLay) p.DSVFormat = DXGI_FORMAT_D32_FLOAT, p.DepthStencilState.DepthEnable = k != pShadow, p.DepthStencilState.DepthWriteMask = k == pSolid ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO, p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
        const HRESULT hr = c.device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&c.pso[k])); ok = SUCCEEDED(hr);
        if (!ok) SHVI_LOG("figure: program %d not made (0x%08lX)", k, static_cast<unsigned long>(hr));
    }
    for (auto* b : vs) Drop(b); for (auto* b : ps) Drop(b);
    return ok;
}
void Sized() {
    Card& c = *C();
    for (Tex* t : {&c.many, &c.one, &c.behind}) Drop(t->r);
    Drop(c.depth), Drop(c.srv), Drop(c.rtv), Drop(c.dsv);
    for (Slot& s : c.slots) Drop(s.up); c.slots.clear();
    for (Old& o : c.old) Drop(o.r); c.old.clear();
}
void All() {
    Card& c = *C(); if (c.run.joinable()) c.run.join();
    Sized(), Drop(c.paint.r), c.painted = nullptr; for (auto& p : c.pso) Drop(p); Drop(c.root), Drop(c.device), c.stage = 0;
}
void Stop(const char* why) { if (!off.exchange(true)) SHVI_LOG("figure: off for this session: %s", why); }
std::uint32_t TakePage(const std::uint32_t* texels, std::uint32_t w, std::uint32_t h) {
    if (!texels || !w || !h || w > 8192 || h > 8192) return 0;
    auto p = std::make_shared<Page>(); p->texels.assign(texels, texels + static_cast<std::size_t>(w) * h), p->w = w, p->h = h;
    std::lock_guard<std::mutex> l(mu); page = std::move(p); return 1;
}
std::uint32_t Take(const Body* b) {
    if (off) return 0;
    if (!b) { std::lock_guard<std::mutex> l(mu); shown.clear(), there = false; return 1; }
    if (b->size != sizeof(Body) || !b->all || !b->index || !(b->tan_half > 0.02f) || b->corners > 65536 || b->indexes > 98304 * 3) return 0;
    auto s = std::make_shared<Shown>(); s->t = NowMs();
    const auto* q = reinterpret_cast<const Corner*>(b->all); s->corners.assign(q, q + b->corners);
    std::vector<std::uint32_t> shines;
    for (std::uint32_t i = 0; i + 2 < b->indexes; i += 3) {
        const std::uint32_t* t = b->index + i; if (t[0] >= b->corners || t[1] >= b->corners || t[2] >= b->corners) continue;
        bool light = false, flat = true, good = true;
        for (int k = 0; k < 3; ++k) { const Corner& c = q[t[k]]; for (int a = 0; a < 3; ++a) light |= c.colour[a] > 1.01f, flat &= c.normal[a] == 0, good &= std::isfinite(c.at[a]) && std::isfinite(c.before[a]); }
        if (good) { auto& to = light || flat ? shines : s->index; to.insert(to.end(), t, t + 3); }
    }
    s->solid = static_cast<std::uint32_t>(s->index.size()), s->index.insert(s->index.end(), shines.begin(), shines.end());
    std::copy_n(b->eye, 3, s->eye), std::copy_n(b->right, 3, s->right), std::copy_n(b->up, 3, s->up), std::copy_n(b->ahead, 3, s->ahead), std::copy_n(b->middle, 3, s->middle), std::copy_n(b->shadow, 4, s->shadow), s->tan_half = b->tan_half;
    std::lock_guard<std::mutex> l(mu);
    const float go = s->t - soft_at > 300 ? 1.0f : 1.0f - std::exp(-static_cast<float>(s->t - soft_at) / 70.0f); soft_at = s->t;
    for (int i = 0; i < 48; ++i) soft[i] += ((b->hidden[i] ? 1.0f : 0.0f) - soft[i]) * go, s->hidden[i] = soft[i];
    shown.push_back(std::move(s)); while (shown.size() > 16 || (shown.size() > 2 && shown.back()->t - shown.front()->t > 220.0)) shown.pop_front();
    there = true; return 1;
}
bool Want() { return there.load(std::memory_order_relaxed) && !off.load(std::memory_order_relaxed); }
void Draw(const Target& t) {
    if (!Want() || !t.width || !t.height) return;
    Card& c = *C(); const double now = NowMs(), at = now - g_delay.now;
    std::shared_ptr<const Shown> a, b; std::shared_ptr<const Page> pg;
    {
        std::lock_guard<std::mutex> l(mu); pg = page;
        if (shown.empty() || now - shown.back()->t > kStale) return;
        b = shown.back(); for (std::size_t i = 0; i < shown.size(); ++i) if (shown[i]->t >= at) { b = shown[i]; if (i) a = shown[i - 1]; break; }
    }
    if (!pg) return;
    if (c.stage == 3 && (c.device != t.device || c.format != static_cast<DXGI_FORMAT>(t.format))) All();
    if (c.stage == 0) { c.device = t.device, t.device->AddRef(), c.format = static_cast<DXGI_FORMAT>(t.format), c.stage = 1, c.run = std::thread([&c] { if (Programs(c)) c.stage = 2; else Stop("the programs could not be made"); }); return; }
    if (c.stage == 1) return;
    if (c.stage == 2) c.run.join(), c.stage = 3;
    ID3D12Device* d = t.device; ID3D12GraphicsCommandList* l = t.list; const D3D12_RESOURCE_DESC pd = t.picture->GetDesc();
    if (pd.SampleDesc.Count != 1) { Stop("a picture of an unknown kind"); return; }
    if (c.w != t.width || c.h != t.height || c.raw != pd.Format || c.slots.size() != t.slots) Sized();
    if (!c.srv) {
        c.w = t.width, c.h = t.height, c.raw = pd.Format, c.slots.assign(t.slots, Slot{});
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, t.slots * 3, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE}; bool ok = SUCCEEDED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.srv)));
        hd = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1}, ok = ok && SUCCEEDED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv))); hd = {D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1}, ok = ok && SUCCEEDED(d->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.dsv)));
        c.step = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT}; D3D12_RESOURCE_DESC rd{}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = c.w, rd.Height = c.h, rd.DepthOrArraySize = 1, rd.MipLevels = 1, rd.Format = DXGI_FORMAT_D32_FLOAT, rd.SampleDesc.Count = 4, rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
        D3D12_CLEAR_VALUE cv{}; cv.Format = DXGI_FORMAT_D32_FLOAT;
        ok = ok && SUCCEEDED(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_DEPTH_WRITE, &cv, IID_PPV_ARGS(&c.depth))) && Picture(d, c.many, c.w, c.h, DXGI_FORMAT_R8G8B8A8_UNORM, true, 4) && Picture(d, c.one, c.w, c.h, DXGI_FORMAT_R8G8B8A8_UNORM, false) && Picture(d, c.behind, c.w, c.h, pd.Format, false);
        if (!ok) { Stop("not enough of the card's memory"); return; }
        d->CreateDepthStencilView(c.depth, nullptr, c.dsv->GetCPUDescriptorHandleForHeapStart());
        D3D12_RENDER_TARGET_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_R8G8B8A8_UNORM, vd.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS; d->CreateRenderTargetView(c.many.r, &vd, c.rtv->GetCPUDescriptorHandleForHeapStart());
    }
    for (Old& o : c.old) if (--o.wait < 0) Drop(o.r);
    std::erase_if(c.old, [](const Old& o) { return !o.r; });
    const D3D12_RANGE none{0, 0};
    if (c.painted != pg) {
        if (c.paint.r) c.old.push_back({c.paint.r, static_cast<int>(t.slots) * 2 + 2}), c.paint.r = nullptr;
        const std::size_t row = (static_cast<std::size_t>(pg->w) * 4 + 255) & ~std::size_t{255}; ID3D12Resource* up = Buffer(d, D3D12_HEAP_TYPE_UPLOAD, row * pg->h); std::uint8_t* to = nullptr;
        if (!up || !Picture(d, c.paint, pg->w, pg->h, DXGI_FORMAT_R8G8B8A8_UNORM, false) || FAILED(up->Map(0, &none, reinterpret_cast<void**>(&to)))) { Drop(up), Stop("not enough memory for its skin"); return; }
        for (std::uint32_t y = 0; y < pg->h; ++y) std::memcpy(to + row * y, pg->texels.data() + static_cast<std::size_t>(pg->w) * y, static_cast<std::size_t>(pg->w) * 4);
        up->Unmap(0, nullptr);
        D3D12_TEXTURE_COPY_LOCATION x{c.paint.r, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX}, y{up, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT}; y.PlacedFootprint = {0, {DXGI_FORMAT_R8G8B8A8_UNORM, pg->w, pg->h, 1, static_cast<UINT>(row)}};
        Turn(l, c.paint, D3D12_RESOURCE_STATE_COPY_DEST), l->CopyTextureRegion(&x, 0, 0, 0, &y, nullptr), Turn(l, c.paint, kRead);
        c.old.push_back({up, static_cast<int>(t.slots) * 2 + 2}), c.painted = pg;
    }
    float f = 1; if (a && b->t > a->t && at < b->t) f = std::clamp(static_cast<float>((at - a->t) / (b->t - a->t)), 0.0f, 1.0f);
    float eye[3], right[3], up[3], ahead[3], middle[3], moved = 0;
    if (a) for (int i = 0; i < 3; ++i) moved += (a->eye[i] - b->eye[i]) * (a->eye[i] - b->eye[i]);
    if (!a || moved > 36.0f || Dot(a->ahead, b->ahead) < 0.7f) f = 1;
    const auto mix = [&](const float* p, const float* q, float* o) { for (int i = 0; i < 3; ++i) o[i] = f < 1 ? p[i] + (q[i] - p[i]) * f : q[i]; };
    const Shown& was = a ? *a : *b; mix(was.eye, b->eye, eye), mix(was.right, b->right, right), mix(was.up, b->up, up), mix(was.ahead, b->ahead, ahead), mix(was.middle, b->middle, middle); Unit(right), Unit(up), Unit(ahead);
    Slot& slot = c.slots[t.slot % c.slots.size()];
    const std::size_t corners_at = 512, index_at = corners_at + b->corners.size() * sizeof(GpuCorner), bytes = index_at + b->index.size() * 4 + 16;
    if (b->index.empty() || b->corners.empty()) return;
    if (slot.size < bytes) { Drop(slot.up); slot.size = bytes + bytes / 2; slot.up = Buffer(d, D3D12_HEAP_TYPE_UPLOAD, slot.size); if (!slot.up) { slot.size = 0; return; } }
    std::uint8_t* to = nullptr; if (FAILED(slot.up->Map(0, &none, reinterpret_cast<void**>(&to)))) return;
    Words w{}; const float tan_x = b->tan_half * static_cast<float>(c.w) / static_cast<float>(c.h);
    std::copy_n(right, 3, w.right), std::copy_n(up, 3, w.up), std::copy_n(ahead, 3, w.ahead), w.scale_x = 1.0f / tan_x, w.scale_y = 1.0f / b->tan_half, w.linear_ = t.linear ? 1.0f : 0.0f, w.white = t.white, w.size[0] = static_cast<float>(c.w), w.size[1] = static_cast<float>(c.h);
    for (int i = 0; i < 3; ++i) w.middle[i] = middle[i] - eye[i], w.shadow[i] = b->shadow[i] - eye[i];
    w.shadow[3] = b->shadow[3], std::copy_n(b->hidden, 48, w.hidden);
    { const float z = std::max(0.05f, Dot(w.middle, ahead)); w.spot[0] = std::clamp(0.5f + 0.5f * Dot(w.middle, right) * w.scale_x / z, 0.0f, 1.0f), w.spot[1] = std::clamp(0.5f - 0.5f * Dot(w.middle, up) * w.scale_y / z, 0.0f, 1.0f); }
    std::memcpy(to, &w, sizeof(w));
    auto* o = reinterpret_cast<GpuCorner*>(to + corners_at);
    for (const Corner& q : b->corners) {
        GpuCorner g; float far_ = 0; for (int i = 0; i < 3; ++i) far_ = std::max(far_, std::fabs(q.at[i] - q.before[i]));
        for (int i = 0; i < 3; ++i) g.at[i] = (f < 1 && far_ < 5.0f ? q.before[i] + (q.at[i] - q.before[i]) * f : q.at[i]) - eye[i], g.normal[i] = q.normal[i], g.colour[i] = q.colour[i];
        g.uv[0] = q.uv[0], g.uv[1] = q.uv[1], std::memcpy(o++, &g, sizeof(g));
    }
    std::memcpy(to + index_at, b->index.data(), b->index.size() * 4), slot.up->Unmap(0, nullptr);
    Copy(l, t.picture, c.behind, false);
    auto cpu = c.srv->GetCPUDescriptorHandleForHeapStart(); auto gpu = c.srv->GetGPUDescriptorHandleForHeapStart(); cpu.ptr += static_cast<SIZE_T>(t.slot % c.slots.size()) * 3 * c.step, gpu.ptr += static_cast<UINT64>(t.slot % c.slots.size()) * 3 * c.step;
    const auto view = [&](ID3D12Resource* r, DXGI_FORMAT ff) { D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = ff, v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D, v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING, v.Texture2D.MipLevels = 1; d->CreateShaderResourceView(r, &v, cpu); cpu.ptr += c.step; };
    view(c.paint.r, DXGI_FORMAT_R8G8B8A8_UNORM), view(c.behind.r, static_cast<DXGI_FORMAT>(t.format)), view(c.one.r, DXGI_FORMAT_R8G8B8A8_UNORM);
    const D3D12_GPU_VIRTUAL_ADDRESS base = slot.up->GetGPUVirtualAddress(); const auto r = c.rtv->GetCPUDescriptorHandleForHeapStart(), z = c.dsv->GetCPUDescriptorHandleForHeapStart(); const float clear[4] = {};
    Turn(l, c.many, D3D12_RESOURCE_STATE_RENDER_TARGET), l->ClearRenderTargetView(r, clear, 0, nullptr), l->ClearDepthStencilView(z, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr), l->OMSetRenderTargets(1, &r, FALSE, &z);
    const D3D12_VIEWPORT vp{0, 0, static_cast<float>(c.w), static_cast<float>(c.h), 0, 1}; const D3D12_RECT sr{0, 0, static_cast<LONG>(c.w), static_cast<LONG>(c.h)}; l->RSSetViewports(1, &vp), l->RSSetScissorRects(1, &sr);
    l->SetDescriptorHeaps(1, &c.srv), l->SetGraphicsRootSignature(c.root), l->SetGraphicsRootConstantBufferView(0, base), l->SetGraphicsRootShaderResourceView(1, base + corners_at), l->SetGraphicsRootShaderResourceView(2, base + index_at), l->SetGraphicsRootDescriptorTable(3, gpu), l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (w.shadow[3] > 0.01f) l->SetPipelineState(c.pso[pShadow]), l->DrawInstanced(6, 1, 0, 0);
    if (b->solid) l->SetPipelineState(c.pso[pSolid]), l->DrawInstanced(b->solid, 1, 0, 0);
    if (b->index.size() > b->solid) l->SetGraphicsRootShaderResourceView(2, base + index_at + 4ull * b->solid), l->SetPipelineState(c.pso[pGlow]), l->DrawInstanced(static_cast<UINT>(b->index.size() - b->solid), 1, 0, 0);
    Turn(l, c.many, D3D12_RESOURCE_STATE_RESOLVE_SOURCE), Turn(l, c.one, D3D12_RESOURCE_STATE_RESOLVE_DEST), l->ResolveSubresource(c.one.r, 0, c.many.r, 0, DXGI_FORMAT_R8G8B8A8_UNORM), Turn(l, c.one, kRead), Turn(l, c.many, kRead);
    const D3D12_CPU_DESCRIPTOR_HANDLE pic{static_cast<SIZE_T>(t.rtv)}; l->OMSetRenderTargets(1, &pic, FALSE, nullptr), l->SetPipelineState(c.pso[pLay]), l->DrawInstanced(3, 1, 0, 0);
    if (!c.said) c.said = true, SHVI_LOG("figure: drawn by the menu: %u triangles, %u of them shine", static_cast<unsigned>(b->index.size() / 3), static_cast<unsigned>((b->index.size() - b->solid) / 3));
}
}
