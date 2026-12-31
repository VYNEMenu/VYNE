static constexpr char kHlslA[] = R"HLSL(
struct Vert { float3 at; uint colour; };
struct Mark { float3 at; float radius; float3 n; float kind; float3 t; float grow; float fade; float heat; float deep; float ends; };
struct Portal { float3 at; float on; float3 n; float wide; float3 r; float high; float3 u; float age; float3 colour; float seen; float3 eye; float far_; float4 cam[3]; float ground; float see; float2 unused; };
cbuffer Frame : register(b0)
{
    float2 size; float2 scale;
    float3 right; float time;
    float3 up; uint marks;
    float3 back; float people;
    float4 map;
    float fill; float shine; float white; float flat_light;
    float3 storm; float storm_on;
    float storm_turn; float storm_high; float storm_much; float unused1;
    float4 storm_see;
    float4 beam_see;
    float3 beam; float beam_wide;
    float beam_light; float beam_ring; float beam_ring_light; float beam_dome;
    float beam_dome_light; float beam_ground; float beam_gather; float beam_spin;
    float3 beam_colour; float beam_on;
    Portal portals[2];
};
cbuffer Run : register(b1) { float2 area; uint way; uint unused2; };
StructuredBuffer<Vert> verts : register(t0);
StructuredBuffer<Mark> all_marks : register(t1);
Texture2DMS<float, 4> cover : register(t2);
Texture2D<float4> scene : register(t3);
Texture2DMS<float4, 4> mask : register(t4);
Texture2D<float4> soft : register(t5);
Texture2D<float4> softer : register(t6);
Texture2DArray<float4> cracks : register(t7);
Texture3D<float4> noise : register(t8);
Texture2D<float4> view0 : register(t9);
Texture2D<float4> view1 : register(t10);
Texture2D<float4> stormy : register(t11);
Texture2D<float4> source : register(t12);
SamplerState clamped : register(s0);
SamplerState tiled : register(s1);

float3 light_of(float3 c)
{
    if (flat_light > 0.5) c = c / white; else c = c <= 0.04045 ? c / 12.92 : pow(abs((c + 0.055) / 1.055), 2.4);
    c = saturate(c);
    return c / (1.0 - 0.9 * c);
}
float3 picture_of(float3 s)
{
    s = max(s, 0.0);
    float top = max(s.x, max(s.y, s.z));
    s = lerp(s, top.xxx, saturate((top - 3.0) / 40.0));
    s = saturate(s / (1.0 + 0.9 * s));
    if (flat_light > 0.5) return s * white;
    return s <= 0.0031308 ? s * 12.92 : 1.055 * pow(abs(s), 1.0 / 2.4) - 0.055;
}
float3 seen_at(int2 p) { return light_of(scene.Load(int3(clamp(p, int2(0, 0), int2(size) - 1), 0)).xyz); }

#if defined(CORNER)
void main(uint n : SV_VertexID, out float4 at : SV_Position, out nointerpolation float4 colour : COLOUR, out float away : AWAY)
{
    Vert v = verts[n];
    float w = -dot(v.at, back);
    at = float4(dot(v.at, right) * scale.x, dot(v.at, up) * scale.y, 0.04, w);
    colour = float4(v.colour & 255, v.colour >> 8 & 255, v.colour >> 16 & 255, 255) / 255.0;
    away = w;
}
#elif defined(PAINT)
float4 main(float4 at : SV_Position, nointerpolation float4 colour : COLOUR, float away : AWAY) : SV_Target { return colour; }
#elif defined(DISTANCE)
float main(float4 at : SV_Position, nointerpolation float4 colour : COLOUR, float away : AWAY) : SV_Target { return away; }
#elif defined(WHOLE)
void main(uint id : SV_VertexID, out float4 at : SV_Position, out nointerpolation float3 mean : MEAN)
{
    at = float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1);
    float3 sum = 0;
    if (way == 7) for (uint i = 0; i < 256; ++i) sum += log(seen_at(int2((float2(i & 15, i >> 4) + 0.5) / 16.0 * size)) + 1e-4);
    mean = exp(sum / 256.0);
}
#elif defined(SHRINK)
float4 main(float4 at : SV_Position) : SV_Target
{
    float4 sum = 0; int2 p = int2(at.xy) * 2;
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) sum += mask.Load(min(p + int2(i & 1, i >> 1), int2(size) - 1), k);
    return sum / 16.0;
}
#elif defined(BLUR)
float4 main(float4 at : SV_Position) : SV_Target
{
    float2 step = (way == 1 ? float2(0, 1) : float2(1, 0)) / area, uv = at.xy / area;
    float wide = max(1.0, size.y / 1440.0) * 3.2;
    float4 sum = 0; float much = 0;
    for (int i = -9; i <= 9; ++i) { float w = exp(-float(i * i) / (2.0 * 3.6 * 3.6)); sum += source.SampleLevel(clamped, uv + step * float(i) * wide / 3.0, 0) * w; much += w; }
    return sum / much;
}
#elif defined(PROFILE)
float4 main(float4 at : SV_Position) : SV_Target
{
    float sum = 0;
    for (int i = 0; i < 40; ++i) sum += dot(scene.SampleLevel(clamped, float2(at.x / area.x, 0.26 + 0.0085 * i), 0).xyz, float3(0.3, 0.6, 0.1));
    return sum / 40.0;
}
#else
float3 ray_of(float2 at) { float2 flat = at / size * float2(2.0, -2.0) + float2(-1.0, 1.0); return right * (flat.x / scale.x) + up * (flat.y / scale.y) - back; }
float between(float4 s, float k) { k = clamp(k, 0.0, 2.999); uint i = uint(k); float f = k - i; return lerp(s[i], s[i + 1], f * f * (3.0 - 2.0 * f)); }
)HLSL";
static constexpr char kHlslB[] = R"HLSL(
#if defined(STORM)
float2 middle_of(float h) { return storm.xy + float2(sin(h * 0.034 + time * 0.55), cos(h * 0.027 + time * 0.41)) * h * 0.075; }
float dense(float3 p, out float pale)
{
    float h = p.z - storm.z, k = saturate(h / storm_high);
    pale = 0;
    if (h < -1.5 || h > storm_high) return 0;
    float2 q = p.xy - middle_of(max(h, 0.0));
    float r = length(q), wide = storm_much * (2.4 + 30.0 * pow(k, 1.75)), x = r / wide;
    float turned = atan2(q.y, q.x) + storm_turn * (1.0 - 0.35 * k) + h * 0.10;
    float2 way_ = float2(cos(turned), sin(turned));
    float n = noise.SampleLevel(tiled, float3(way_ * (0.35 + 0.12 * x), h * 0.021 - storm_turn * 0.012), 0).x;
    float fine = noise.SampleLevel(tiled, float3(way_ * (1.1 + 0.4 * x), h * 0.075 - storm_turn * 0.05), 0).y;

    float rope = noise.SampleLevel(tiled, float3(way_ * 0.85, h * 0.008 + storm_turn * 0.006), 0).x, thread = noise.SampleLevel(tiled, float3(way_ * 2.3, h * 0.022 - storm_turn * 0.03), 0).y;
    float wound = smoothstep(0.34, 0.66, rope * 0.65 + thread * 0.35);
    float body = smoothstep(1.16, 0.82, x + (n - 0.5) * 0.50 + (0.5 - wound) * 0.28) * (0.35 + 0.65 * smoothstep(0.15, 0.85, x));
    body *= saturate(0.25 + 1.6 * wound * (0.45 + fine)) * smoothstep(1.0, 0.80, k + (n - 0.5) * 0.2) * 1.9;

    float spread = storm_much * 15.0, low = saturate(1.0 - r / spread);
    float2 cloud = float2(cos(turned + r * 0.12), sin(turned + r * 0.12)) * r * 0.045;
    float dust = noise.SampleLevel(tiled, float3(cloud, h * 0.06 - storm_turn * 0.02), 0).x;
    float skirt = pow(low, 1.3) * smoothstep(3.0 + 9.0 * low, 0.0, h) * smoothstep(0.36, 0.66, dust * 0.8 + fine * 0.2 + low * 0.18);
    pale = saturate(0.10 + wound * 0.75 + (fine - 0.5) * 0.5);
    return body * lerp(1.0, 0.55, k) + skirt * 1.6;
}
float4 main(float4 at_ : SV_Position, nointerpolation float3 mean : MEAN) : SV_Target
{
    float2 at = at_.xy * size / area;
    float3 d = ray_of(at); float unit = length(d); d /= unit;
    float far_off = cover.Load(min(int2(at), int2(size) - 1), 0) * unit, reach = 48.0 * storm_much + storm_high * 0.08;
    float aa = max(dot(d.xy, d.xy), 1e-6), bb = -dot(d.xy, storm.xy), cc = dot(storm.xy, storm.xy) - reach * reach, root = bb * bb - aa * cc;
    if (root <= 0) return 0;
    root = sqrt(root);
    float from = max((-bb - root) / aa, 0.3), till = min((-bb + root) / aa, far_off);
    if (abs(d.z) > 1e-4) { float2 z = (float2(0.0, storm_high) + storm.z) / d.z; from = max(from, min(z.x, z.y)); till = min(till, max(z.x, z.y)); }
    if (till <= from) return 0;
    float grey = dot(mean, float3(0.2126, 0.7152, 0.0722));
    float3 light = lerp(grey.xxx, mean, 0.5) * 2.2;
    const int STEPS = 72;
    float step = (till - from) / STEPS, rest = 1.0; float3 colour = 0;
    float start = frac(52.9829189 * frac(dot(floor(at_.xy), float2(0.06711056, 0.00583715))));
    [loop] for (int k = 0; k < STEPS && rest > 0.015; ++k) {
        float3 at_here = d * (from + step * (k + start)); float pale;
        float much = dense(at_here, pale);
        if (much <= 0.002) continue;
        float h = saturate((at_here.z - storm.z) / storm_high), kept = exp(-much * step * 0.42);
        kept = lerp(1.0, kept, between(storm_see, h * 3.0));
        float2 side = at_here.xy - middle_of(max(at_here.z - storm.z, 0.0));
        float lit = 0.38 + 0.42 * pale + 0.28 * dot(side / max(length(side), 0.1), float2(0.6, -0.8)) + 0.15 * h;
        float3 earth = lerp(float3(0.62, 0.50, 0.38), float3(0.60, 0.62, 0.66), saturate(h * 2.2));
        if (much > 0.03) { float other; lit *= 0.35 + 0.65 * exp(-1.4 * dense(at_here + float3(1.6, -2.1, 1.6), other)); }
        colour += rest * (1.0 - kept) * light * earth * max(lit, 0.08);
        rest *= kept;
    }
    return float4(colour, 1.0 - rest) * storm_on;
}
#else
static float g_ahead[4];
float open_at(float w) { float s = 0; for (int i = 0; i < 4; ++i) s += g_ahead[i] > w - 0.03 ? 0.25 : 0.0; return s; }

float broken(Mark m, float2 uv, float level, out float from_middle, out float half_wide, out float most)
{
    float4 c = cracks.SampleLevel(clamped, float3(uv, m.kind), level);
    float open = saturate((m.grow * 1.25 - c.z) * 5.0);
    if (m.kind < 1.5) {
        if (fmod(m.ends, 2.0) >= 1.0) open *= smoothstep(0.02, 0.30, uv.x);
        if (m.ends >= 2.0) open *= smoothstep(0.02, 0.30, 1.0 - uv.x);
    }
    from_middle = c.x; half_wide = c.y * open;
    most = min(m.deep, half_wide * 2.0 * m.radius * 5.0);
    float past = c.x - half_wide;
    if (half_wide <= 0.0002 || past >= 0) return 0;
    float in_it = saturate(-past / half_wide);
    return most * (0.55 * smoothstep(0.0, 0.10, in_it) + 0.45 * smoothstep(0.05, 0.8, in_it)) * (0.86 + 0.28 * c.w);
}
float broken(Mark m, float2 uv, float level) { float x, y, z; return broken(m, uv, level, x, y, z); }

float entered(Mark m, float2 uv, float2 slide, float level)
{
    float fast = max(length(slide), 1e-4), least = exp2(level) / 1024.0;
    float x, wide, most, ground = broken(m, uv, level, x, wide, most);
    if (ground <= 0.0) return 0;
    float low = 0, high = 0, at = 0;
    [loop] for (int i = 0; i < 72; ++i) {
        float wall = wide * (at < most * 0.5 ? 0.10 : 0.75);
        float go = max((wide - x - wall) * 0.7, max(least, wide * 0.06)) / fast;
        at += min(go, m.deep / 20.0);
        ground = broken(m, uv + slide * at, level, x, wide, most);
        high = at;
        if (ground <= at) break;
        low = at;
    }
    [loop] for (int k = 0; k < 7; ++k) { float mid = (low + high) * 0.5; if (broken(m, uv + slide * mid, level) <= mid) high = mid; else low = mid; }
    return high;
}
)HLSL";
static constexpr char kHlslC[] = R"HLSL(
float4 cracked(Mark m, float3 old, float2 at, float3 ray, float away, float grey)
{
    float down = dot(ray, m.n);
    float3 p = ray * away, bt = cross(m.n, m.t);
    float2 uv = float2(dot(p - m.at, m.t), dot(p - m.at, bt)) / (2.0 * m.radius) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0)) return 0;

    float pixel = away * 2.0 / (scale.y * size.y), flat_ = max(-down / length(ray), 0.02);
    float2 slide = float2(dot(ray, m.t), dot(ray, bt)) / -down / (2.0 * m.radius);
    float2 along = slide / max(length(slide), 1e-5), across = float2(-along.y, along.x);
    float narrow = pixel / (2.0 * m.radius), long_ = narrow / flat_;
    float level = clamp(log2(max(narrow * 1024.0 * min(1.0 / sqrt(flat_), 3.0), 1.0)), 0.0, 7.0);
    float from_middle, half_wide, most, x, y, z;
    broken(m, uv, level, from_middle, half_wide, most);
    float beyond = (from_middle - half_wide) * 2.0 * m.radius;

    float e = max(1.5 * exp2(level) / 1024.0, 0.0012), one, two;
    broken(m, uv + along * e, level, one, y, z); broken(m, uv - along * e, level, two, y, z);
    float lean = max(abs(one - from_middle), abs(two - from_middle)) / e;
    broken(m, uv + across * e, level, one, y, z); broken(m, uv - across * e, level, two, y, z);
    float side = max(abs(one - from_middle), abs(two - from_middle)) / e;
    float foot = max(length(float2(min(lean, 1.0) * long_, min(side, 1.0) * narrow)), narrow) * 1.25;
    float inside = saturate((min(from_middle + foot * 0.5, half_wide) - max(from_middle - foot * 0.5, -half_wide)) / foot) * smoothstep(0.0002, 0.0008, half_wide);
    float fade = m.fade * smoothstep(0.0, 0.03, min(min(uv.y, 1.0 - uv.y), m.kind < 1.5 ? 1.0 : min(uv.x, 1.0 - uv.x)));

    float3 colour = old;
    float lip = exp(-max(beyond, 0.0) / (0.05 + 0.02 * m.radius)), fine = saturate(1.6 - pixel / sqrt(flat_) * 26.0);
    if (m.grow > 0.02) {
        float speck = lerp(0.5, noise.SampleLevel(tiled, float3(uv * m.radius * 2.2, 0.3), 0).y, fine);
        colour *= 1.0 - lip * (0.10 + 0.45 * smoothstep(0.42, 0.62, speck)) + lip * 0.25 * smoothstep(0.60, 0.75, speck);
        colour += float3(1.0, 0.33, 0.07) * lip * m.heat * grey * 1.6;
    }
    if (inside > 0.0) {

        float all = 0;
        [loop] for (int j = 0; j < 12; ++j) {
            float2 o; sincos(j * 2.399963, o.y, o.x);
            float3 c = seen_at(int2(at + o * sqrt(j + 1.0) * size.y * 0.014));
            all += log(clamp(dot(c, float3(0.2126, 0.7152, 0.0722)), grey * 0.03, grey * 8.0) + 1e-6);
        }
        float light = max(exp(all / 12.0), grey * 0.06);
        float thin = saturate(foot / max(half_wide, 1e-5) - 0.5);
        float3 sum = 0;
        int places = thin >= 1.0 ? 0 : 4;
        [loop] for (int i = 0; i < places; ++i) {
            float2 off = float2((i & 1) ? 0.25 : -0.25, (i >> 1) ? 0.25 : -0.25);
            float2 in_ = uv + along * long_ * (off.x + off.y * 0.5) + across * narrow * (off.y - off.x * 0.5);
            float deep = entered(m, in_, slide, level);
            float2 there = in_ + slide * deep;
            float metres = 2.0 * m.radius * e * 2.0;
            float dx = broken(m, there + float2(e, 0), level) - broken(m, there - float2(e, 0), level);
            float dy = broken(m, there + float2(0, e), level) - broken(m, there - float2(0, e), level);
            float3 n = normalize(m.n + (m.t * dx + bt * dy) / metres);
            float shade = 0.45 + 0.75 * saturate(dot(n, normalize(m.n + float3(0.55, -0.35, 0.2))));
            float grain = lerp(0.5, noise.SampleLevel(tiled, float3(there * m.radius * 1.3, deep * 1.5), 0).y, fine), layer = noise.SampleLevel(tiled, float3(there * m.radius * 0.25, deep * 2.6), 0).x;
            float3 rock = lerp(float3(0.62, 0.52, 0.42), float3(0.40, 0.36, 0.33), layer) * (0.55 + 0.9 * grain);
            rock = lerp(float3(0.95, 0.94, 0.92), rock, smoothstep(0.02, 0.09, deep));
            float3 c = light * rock * shade * (0.05 + 0.95 * exp(-deep * 2.6 / max(0.12, m.deep)));
            float glow = m.heat * smoothstep(0.20, 1.0, deep / max(m.deep, 0.05)) * (0.45 + 1.1 * grain);
            sum += c + float3(1.0, 0.28, 0.05) * glow * grey * 14.0 + float3(1.0, 0.75, 0.3) * glow * glow * grey * 9.0;
        }
        float3 whole = light * float3(0.20, 0.175, 0.15) + float3(1.0, 0.30, 0.06) * m.heat * grey * 0.7;
        colour = lerp(colour, places ? lerp(sum / 4.0, whole, thin) : whole, inside);
    }
    if (m.kind > 1.5 && m.grow > 0.02) {
        float r = length(uv - 0.5) * 2.0, speck = lerp(0.5, noise.SampleLevel(tiled, float3(uv * m.radius * 2.2, 0.3), 0).y, fine);
        float burnt = smoothstep(0.62, 0.05, r + (speck - 0.5) * 0.25) * saturate(m.grow * 3.0);
        colour = lerp(colour, colour * 0.16, burnt * 0.85 * (1.0 - inside));
        colour += float3(1.0, 0.30, 0.05) * m.heat * grey * 5.0 * smoothstep(0.30, 0.0, r) * (0.3 + speck);
    }
    return float4(colour, fade);
}

float3 through(uint k, float3 p, float3 d, float3 none)
{
    Portal here = portals[k], there = portals[k ^ 1];
    if (there.seen < 0.5) return none;
    float3 q = p - here.at;
    float3 o = there.at - there.r * dot(q, here.r) + there.u * dot(q, here.u) - there.eye;
    float3 w = -there.r * dot(d, here.r) + there.u * dot(d, here.u) - there.n * dot(d, here.n);
    float3 R = there.cam[0].xyz, U = there.cam[1].xyz, B = there.cam[2].xyz; float2 s = float2(there.cam[0].w, there.cam[1].w);
    float3 oc = float3(dot(o, R), dot(o, U), -dot(o, B)), wc = float3(dot(w, R), dot(w, U), -dot(w, B));
    float t = wc.z > 1e-3 ? (there.far_ - oc.z) / wc.z : 1000.0;
    if (w.z < -1e-3) t = min(t, (there.ground - o.z) / w.z);
    float3 c = oc + wc * clamp(t, 0.1, 1000.0);
    c.z = max(c.z, 0.05);
    float2 at = float2(0.5 + 0.5 * c.x * s.x / c.z, 0.5 - 0.5 * c.y * s.y / c.z), out_by = max(abs(at - 0.5) - 0.5, 0.0);
    float3 v = light_of((k ? view0.SampleLevel(clamped, saturate(at), 0) : view1.SampleLevel(clamped, saturate(at), 0)).xyz);
    return lerp(v, none, saturate(max(out_by.x, out_by.y) * 2.5));
}
)HLSL";
static constexpr char kHlslD[] = R"HLSL(
float4 main(float4 at_ : SV_Position, nointerpolation float3 mean : MEAN) : SV_Target
{
    int2 pixel = int2(at_.xy);
    float4 was = scene.Load(int3(pixel, 0));
    float3 first = light_of(was.xyz), colour = first;
    uint i;
    for (i = 0; i < 4; ++i) g_ahead[i] = cover.Load(pixel, i);
    float grey = max(dot(mean, float3(0.2126, 0.7152, 0.0722)), 2e-3);
    float2 at = float2(pixel) + 0.5;
    float3 ray = ray_of(at); float unit = length(ray); float3 d = ray / unit;

    [loop] for (i = 0; i < marks; ++i) {
        Mark k = all_marks[i];
        float down = dot(ray, k.n);
        if (down > -0.004) continue;
        float away = dot(k.at, k.n) / down;
        if (away < 0.05 || away > 220.0) continue;
        float3 q = ray * away - k.at;
        if (dot(q, q) > k.radius * k.radius * 2.1) continue;
        float free = open_at(away);
        if (free <= 0.0) continue;
        float4 x = cracked(k, colour, at, ray, away, grey);
        colour = lerp(colour, x.xyz, x.w * free * smoothstep(0.004, 0.03, -down / unit));
    }

    if (beam_on > 0.0) {
        float away = d.z < -1e-4 ? beam.z / d.z : 1e6;
        float3 q = d * away - beam;
        float flat = length(q.xy), seen_ground = away > 0.0 && away < 3000.0 ? open_at(away / unit) * beam_see.x * smoothstep(0.0, 0.03, -d.z) : 0.0;
        colour += colour * beam_colour * beam_ground * 26.0 / (1.0 + flat * flat * 0.05) * seen_ground;
        float ring = exp(-pow((flat - beam_ring) / (0.5 + beam_ring * 0.06), 2.0)) * seen_ground;
        float speck = noise.SampleLevel(tiled, float3(q.xy * 0.09, time * 0.3), 0).x;
        colour += beam_colour * ring * beam_ring_light * grey * 9.0 * (0.4 + 1.2 * speck);
        if (beam_dome_light > 0.0) {
            float bb = dot(d, beam), cc = dot(beam, beam) - beam_dome * beam_dome, root = bb * bb - cc;
            if (root > 0.0) for (i = 0; i < 2; ++i) {
                float t = bb + (i ? sqrt(root) : -sqrt(root));
                if (t < 0.1) continue;
                float3 n = (d * t - beam) / beam_dome;
                if (n.z < -0.02) continue;
                colour += beam_colour * pow(1.0 - abs(dot(n, d)), 3.0) * beam_dome_light * grey * 10.0 * (0.6 + 0.8 * noise.SampleLevel(tiled, n * 0.8 + time * 0.05, 0).x) * open_at(t / unit) * beam_see.y;
            }
        }
        [loop] for (i = 0; i < 7; ++i) {
            float2 foot = beam.xy; float wide = beam_wide, much = beam_light;
            if (i > 0) { if (beam_gather <= 0.01) break; float g = beam_spin + i * 1.0472; foot += float2(cos(g), sin(g)) * beam_gather; wide = 0.10; much = 0.55 * saturate(beam_gather); }
            float xy = max(dot(d.xy, d.xy), 1e-5), t = dot(foot, d.xy) / xy;
            float z = d.z * t - beam.z;
            if (t < 0.2 || much <= 0.0) continue;
            float off = length(d.xy * t - foot), open = open_at(t / unit) * smoothstep(-0.3, 0.6, z) * between(beam_see, log2(max(z, 0.0) / 4.0 + 1.0) * 0.6);
            float wave = 0.80 + 0.4 * noise.SampleLevel(tiled, float3(off * 0.2, z * 0.02 + time * 2.5, i * 0.31), 0).x;
            float core = exp(-pow(off / wide, 4.0)), round_it = exp(-off / (wide * 2.2)) * 0.45 + exp(-off / (wide * 9.0)) * 0.08;
            colour += (float3(1, 1, 1) * core * 2.4 + beam_colour * round_it * wave * 1.6) * much * open * grey * 12.0;
        }
    }

    if (storm_on > 0.0) {
        float2 step = 2.0 / size, uv = at / size;
        float4 all = stormy.SampleLevel(clamped, uv, 0) * 0.4;
        for (i = 0; i < 4; ++i) all += stormy.SampleLevel(clamped, uv + float2(i & 1 ? 0.75 : -0.75, i >> 1 ? 0.75 : -0.75) * step, 0) * 0.15;
        colour = colour * (1.0 - all.w) + all.xyz;
    }

    [loop] for (i = 0; i < 2; ++i) {
        Portal o = portals[i];
        float down = dot(d, o.n);
        if (o.on <= 0.0 || o.see <= 0.0 || abs(down) < 1e-4) continue;
        float t = dot(o.at, o.n) / down;
        if (t < 0.02) continue;
        float free = open_at(t / unit) * o.see;
        float3 q = d * t - o.at;
        float2 v = float2(dot(q, o.r) / o.wide, dot(q, o.u) / o.high);
        float r = length(v), g = atan2(v.y, v.x);
        if (r > 1.7 || free <= 0.0) continue;
        float grow = saturate(o.on), wave = noise.SampleLevel(tiled, float3(cos(g) * 0.45, sin(g) * 0.45, time * 0.22 + i * 0.5), 0).x, tongue = noise.SampleLevel(tiled, float3(cos(g + time * 0.7) * 1.2, sin(g + time * 0.7) * 1.2, r * 0.7 - time * 0.5), 0).y;
        float rim = grow * (0.90 + 0.10 * wave), thin = max(t * 2.0 / (scale.y * size.y) / o.wide, 0.004);
        float inside = 1.0 - smoothstep(rim - thin * 1.5, rim + thin * 1.5, r);
        float swirl = noise.SampleLevel(tiled, float3(float2(cos(g + r * 4.0 - time * 1.3), sin(g + r * 4.0 - time * 1.3)) * r * 0.6, time * 0.08), 0).x;
        float3 none = o.colour * grey * (0.35 + 2.6 * pow(swirl, 3.0) + 0.6 * r * r);
        float3 behind = down < 0.0 ? through(i, d * t, d, none) : o.colour * grey * 0.4;
        behind = lerp(none, behind, saturate(o.age));
        float3 with = lerp(colour, behind, inside);
        float line_ = exp(-pow((r - rim) / 0.045, 2.0)), tongues = exp(-max(r - rim, 0.0) / (0.05 + 0.20 * tongue * tongue)) * step(rim, r) + exp(-max(rim - r, 0.0) / 0.10) * step(r, rim) * 0.5;
        with += (float3(1, 1, 1) * line_ * 1.3 + o.colour * (line_ * 2.5 + tongues * (0.5 + 1.5 * tongue))) * grey * 7.0 * grow;
        colour = lerp(colour, with, free);
    }

    if (people > 0.0) {
        float4 m = 0;
        for (i = 0; i < 4; ++i) m += mask.Load(pixel, i) * 0.25;
        float2 uv = at / size;
        float4 near_by = soft.SampleLevel(clamped, uv, 0), wide = softer.SampleLevel(clamped, uv, 0);
        if (m.w > 0.0 || near_by.w > 0.002 || wide.w > 0.002) {
            float3 own = m.w > 0.01 ? m.xyz / m.w : (near_by.xyz + wide.xyz) / max(near_by.w + wide.w, 1e-4);
            float rim = m.w * smoothstep(0.98, 0.45, near_by.w), body = m.w * (fill + 0.30 * saturate(1.0 - wide.w) * shine);
            float halo = (1.0 - m.w) * (near_by.w * 0.75 + wide.w * 0.65) * shine;
            float bright = max(grey, dot(colour, float3(0.2126, 0.7152, 0.0722)) * 0.55);
            colour = lerp(colour, own * bright * 2.6, saturate(body));
            colour += (own * 3.2 + 0.35) * rim * (0.55 + 0.75 * shine) * bright * 1.5 + own * halo * bright * 2.6;
        }
    }
    float2 by = max(max(map.xy - at, at - map.zw), 0.0);
    if (map.z > map.x) colour = lerp(first, colour, smoothstep(0.0, size.y * 0.012, length(by)));
    if (all(abs(colour - first) < 1e-4)) discard;
    return float4(picture_of(colour), was.w);
}
#endif
#endif
)HLSL";
