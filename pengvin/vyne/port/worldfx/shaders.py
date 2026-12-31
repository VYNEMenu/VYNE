#!/usr/bin/env python3
"""Makes the .spv files in this folder from VYNE's own effect shaders (src/core/worldfx_shaders.inl).

  shaders.py check       are the .spv files made from the shaders as they are now?
  shaders.py make DXC    makes them again; DXC is Microsoft's shader compiler
                         (https://github.com/microsoft/DirectXShaderCompiler/releases)
  shaders.py frame G     makes frame_storm.spv and frame_main.spv, for drawing in the title's own frame, from the
                         same shaders; G is Khronos' glslangValidator (package glslang)

On Windows an effect is painted into the title's picture. Here it is a picture of its own that PengVIn
lays over the title's, so the shader keeps count of how much of the picture below still shows (`kept`)
and gives colour and cover apart. The picture below is known small and a few frames old (`grab`): it
decides how bright an effect is, never what is seen beside one.
"""
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, *[".."] * 4, "src", "core", "worldfx_shaders.inl")
PROGRAMS = {"CORNER": "vs", "WHOLE": "vs", "PAINT": "ps", "DISTANCE": "ps", "SHRINK": "ps", "BLUR": "ps",
            "STORM": "ps", "MAIN": "ps"}

CHANGES = [
    ("    Portal portals[2];\n};", "    Portal portals[2];\n    float4 grab[3];\n};"),
    ("cbuffer Run : register(b1) { float2 area; uint way; uint unused2; };",
     "struct RunWords { float2 area; uint way; uint unused2; };\n[[vk::push_constant]] RunWords run_words;\n"
     "#define area run_words.area\n#define way run_words.way"),
    ("float3 seen_at(int2 p) { return light_of(scene.Load(int3(clamp(p, int2(0, 0), int2(size) - 1), 0)).xyz); }",
     """float3 seen_at(int2 p)
{
    float2 at = (float2(clamp(p, int2(0, 0), int2(size) - 1)) + 0.5) / size, flat = at * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float3 d = right * (flat.x / scale.x) + up * (flat.y / scale.y) - back;
    float away = dot(d, grab[2].xyz);
    if (away > 0.05) at = float2(0.5 + 0.5 * dot(d, grab[0].xyz) * grab[0].w / away, 0.5 - 0.5 * dot(d, grab[1].xyz) * grab[1].w / away);
    return light_of(scene.SampleLevel(clamped, saturate(at), 0).xyz);
}"""),
    ("float4 cracked(Mark m, float3 old, float2 at,", "float4 cracked(Mark m, float3 old, inout float3 kept, float2 at,"),
    ("        colour *= 1.0 - lip * (0.10 + 0.45 * smoothstep(0.42, 0.62, speck)) + lip * 0.25 * smoothstep(0.60, 0.75, speck);",
     "        float worn = 1.0 - lip * (0.10 + 0.45 * smoothstep(0.42, 0.62, speck)) + lip * 0.25 * smoothstep(0.60, 0.75, speck);\n"
     "        colour *= worn; kept *= worn;"),
    ("        colour = lerp(colour, places ? lerp(sum / 4.0, whole, thin) : whole, inside);",
     "        colour = lerp(colour, places ? lerp(sum / 4.0, whole, thin) : whole, inside); kept *= 1.0 - inside;"),
    ("        colour = lerp(colour, colour * 0.16, burnt * 0.85 * (1.0 - inside));",
     "        burnt *= 0.84 * 0.85 * (1.0 - inside); colour *= 1.0 - burnt; kept *= 1.0 - burnt;"),
    ("    float4 was = scene.Load(int3(pixel, 0));\n    float3 first = light_of(was.xyz), colour = first;",
     "    float3 first = seen_at(pixel), colour = first, kept = 1.0;"),
    ("        float4 x = cracked(k, colour, at, ray, away, grey);\n"
     "        colour = lerp(colour, x.xyz, x.w * free * smoothstep(0.004, 0.03, -down / unit));",
     "        float3 under = kept; float4 x = cracked(k, colour, under, at, ray, away, grey);\n"
     "        x.w *= free * smoothstep(0.004, 0.03, -down / unit); colour = lerp(colour, x.xyz, x.w); kept = lerp(kept, under, x.w);"),
    ("        colour += colour * beam_colour * beam_ground * 26.0 / (1.0 + flat * flat * 0.05) * seen_ground;",
     "        float3 lit = 1.0 + beam_colour * beam_ground * 26.0 / (1.0 + flat * flat * 0.05) * seen_ground; colour *= lit; kept *= lit;"),
    ("        colour = colour * (1.0 - all.w) + all.xyz;", "        colour = colour * (1.0 - all.w) + all.xyz; kept *= 1.0 - all.w;"),
    ("        colour = lerp(colour, with, free);", "        colour = lerp(colour, with, free); kept *= 1.0 - inside * free;"),
    ("            colour = lerp(colour, own * bright * 2.6, saturate(body));",
     "            colour = lerp(colour, own * bright * 2.6, saturate(body)); kept *= 1.0 - saturate(body);"),
    ("    if (map.z > map.x) colour = lerp(first, colour, smoothstep(0.0, size.y * 0.012, length(by)));\n"
     "    if (all(abs(colour - first) < 1e-4)) discard;\n    return float4(picture_of(colour), was.w);",
     """    if (map.z > map.x) { float open = smoothstep(0.0, size.y * 0.012, length(by)); colour = lerp(first, colour, open); kept = lerp(1.0, kept, open); }
    if (all(abs(colour - first) < 1e-4) && all(abs(kept - 1.0) < 1e-4)) return 0;
    // The picture below, `s`, comes out as `drawn`, and changes with it as steeply as `drawn` does.
    float3 s = picture_of(first), drawn = picture_of(colour), next = s + 0.02;
    float3 steep = (picture_of(colour + kept * (light_of(next) - first)) - drawn) / 0.02;
    steep = min(steep, drawn / max(s, 1e-3));
    float shows = saturate(min(steep.x, min(steep.y, steep.z)));
    return float4(saturate(drawn - s * shows), 1.0 - shows);"""),
]

# In the title's own frame every pixel's distance is known (`cover`, in metres). A crack lies on the surface that is
# seen there, and nothing is drawn on what only stands in front of or behind it.
FRAME_CHANGES = [
    # glslang would read a pushed struct from the frame's own words.
    ("struct RunWords { float2 area; uint way; uint unused2; };\n[[vk::push_constant]] RunWords run_words;\n"
     "#define area run_words.area\n#define way run_words.way",
     "[[vk::push_constant]] cbuffer Run { float2 area; uint way; uint unused2; };"),
    ("static float g_ahead[4];\nfloat open_at(float w) { float s = 0; for (int i = 0; i < 4; ++i) s += g_ahead[i] > w - 0.03 ? 0.25 : 0.0; return s; }",
     """static float g_ahead[4];
static float3 g_point, g_facing;
float open_at(float w) { float a = g_ahead[0]; return a * 1.02 + 0.08 + min(a * a * 0.0015, 3.0) > w ? 1.0 : 0.0; }
void look_at(int2 pixel, float2 at, float3 ray)
{
    float z = g_ahead[0], l = cover.Load(pixel - int2(1, 0), 0), r = cover.Load(pixel + int2(1, 0), 0), u = cover.Load(pixel - int2(0, 1), 0), d = cover.Load(pixel + int2(0, 1), 0);
    g_point = ray * z;
    float3 x = abs(l - z) < abs(r - z) ? g_point - ray_of(at - float2(1, 0)) * l : ray_of(at + float2(1, 0)) * r - g_point;
    float3 y = abs(u - z) < abs(d - z) ? g_point - ray_of(at - float2(0, 1)) * u : ray_of(at + float2(0, 1)) * d - g_point;
    g_facing = cross(x, y); g_facing /= max(length(g_facing), 1e-12);
    if (dot(g_facing, ray) > 0.0) g_facing = -g_facing;
}
// Is what is seen here the surface at `at` that faces `n`? Ground is not quite flat: farther from `at` it may be off by more.
float on_it(float3 at, float3 n)
{
    float3 q = g_point - at; float high = dot(q, n), far_ = length(q - n * high);
    float over = lerp(0.04, 0.12 + 0.03 * far_, smoothstep(0.5, 0.8, dot(g_facing, n))), under = 0.5 + 0.05 * far_;
    return (1.0 - smoothstep(over, over * 1.4, high)) * smoothstep(-under * 1.4, -under, high);
}
// A portal may reach past the edge of its wall: only what stands in front of it hides it.
float before(float3 at, float3 n)
{
    float3 q = g_point - at; float high = dot(q, n), far_ = length(q - n * high);
    float over = lerp(0.04, 0.12 + 0.03 * far_, smoothstep(0.5, 0.8, dot(g_facing, n)));
    // Where a wall or a post goes through it, its rim fades out instead of ending in a line.
    return 1.0 - smoothstep(over, over * 1.4 + 0.30 * smoothstep(0.45, 0.85, far_), high);
}"""),
    ("    float3 ray = ray_of(at); float unit = length(ray); float3 d = ray / unit;\n\n    [loop] for (i = 0; i < marks; ++i) {",
     "    float3 ray = ray_of(at); float unit = length(ray); float3 d = ray / unit;\n    look_at(pixel, at, ray);\n\n    [loop] for (i = 0; i < marks; ++i) {"),
    ("        float away = dot(k.at, k.n) / down;\n", "        float away = g_ahead[0];\n"),
    ("        float free = open_at(away);\n", "        float free = on_it(k.at, k.n);\n"),
    ("        float free = open_at(t / unit) * o.see;\n", "        float free = before(o.at, o.n) * o.see;\n"),
    ("""        float2 step = 2.0 / size, uv = at / size;
        float4 all = stormy.SampleLevel(clamped, uv, 0) * 0.4;
        for (i = 0; i < 4; ++i) all += stormy.SampleLevel(clamped, uv + float2(i & 1 ? 0.75 : -0.75, i >> 1 ? 0.75 : -0.75) * step, 0) * 0.15;
""", """        // Half as large: of the pixels around only those as far away as this one, so that leaves and hair keep their edges.
        float2 half_ = at * 0.5 - 0.5; int2 from = int2(floor(half_)), most = int2(size) / 2 - 1;
        float past = length(storm.xy) + 60.0, mine = min(g_ahead[0], past), sum = 0; float4 all = 0;
        [loop] for (int n = 0; n < 16; ++n) {
            int2 c = clamp(from + int2(n & 3, n >> 2) - 1, int2(0, 0), most); float2 off = float2(c) - half_;
            float its = min(cover.Load(min(c * 2 + 1, int2(size) - 1), 0), past);
            float w = exp(-dot(off, off) * 0.9) * (exp(-abs(its - mine) / (0.05 * min(its, mine) + 0.05)) + 1e-5);
            all += stormy.Load(int3(c, 0)) * w; sum += w;
        }
        all /= sum;
"""),
    # Where the ground lies lower than the foot of the funnel, the dust reaches down to it.
    ("    if (h < -1.5 || h > storm_high) return 0;", "    if (h < -6.0 || h > storm_high) return 0;"),
    ("float2 z = (float2(0.0, storm_high) + storm.z) / d.z;", "float2 z = (float2(-6.0, storm_high) + storm.z) / d.z;"),
    # A portal on a wall stands just above the ground: its flames die out before they reach it.
    ("        with += (float3(1, 1, 1) * line_ * 1.3",
     "        tongues *= 1.0 - smoothstep(0.75, 1.32, -dot(q, o.u)) * step(rim, r) * step(0.8, o.u.z);\n        with += (float3(1, 1, 1) * line_ * 1.3"),
    # The title's own tone curve comes after this and lifts what is dark beside a bright road: walls darker than on a
    # finished picture look the same as there.
    ("            rock = lerp(float3(0.95, 0.94, 0.92), rock, smoothstep(0.02, 0.09, deep));",
     "            rock = lerp(float3(0.80, 0.78, 0.76), rock, smoothstep(0.0, 0.05, deep)) * (0.72 + 0.56 * noise.SampleLevel(tiled, float3(there * m.radius * 4.0, deep * 9.0), 0).x);"),
    ("            float3 c = light * rock * shade * (0.05 + 0.95 * exp(-deep * 2.6 / max(0.12, m.deep)));",
     "            float3 c = light * pow(max(rock * shade * (0.03 + 0.97 * exp(-deep * 3.4 / max(0.12, m.deep))), 1e-5), 1.5);"),
    ("glow * grey * 14.0 + float3(1.0, 0.75, 0.3) * glow * glow * grey * 9.0;", "glow * grey * 26.0 + float3(1.0, 0.62, 0.2) * glow * glow * grey * 12.0;"),
    ("        float3 whole = light * float3(0.20, 0.175, 0.15) +", "        float3 whole = light * float3(0.09, 0.075, 0.06) +"),
    # The funnel as light and grey behind the title's own tone curve as it is on a finished picture.
    ("    float3 light = lerp(grey.xxx, mean, 0.5) * 2.2;", "    float3 light = lerp(grey.xxx, mean, 0.35) * 2.6;"),
    ("lerp(float3(0.62, 0.50, 0.38), float3(0.60, 0.62, 0.66), saturate(h * 2.2))", "lerp(float3(0.62, 0.55, 0.47), float3(0.61, 0.62, 0.64), saturate(h * 4.0))"),
    # `unused1` counts the frames: the grain of the steps changes from one to the next, and the upscaler evens it out.
    ("    float start = frac(52.9829189 * frac(dot(floor(at_.xy), float2(0.06711056, 0.00583715))));",
     "    float start = frac(52.9829189 * frac(dot(floor(at_.xy), float2(0.06711056, 0.00583715))) + unused1 * 0.61803399);"),
    ("        float3 at_here = d * (from + step * (k + start)); float pale;\n        float much = dense(at_here, pale);",
     "        float3 at_here = d * (from + step * (k + start)); float pale;\n"
     "        float much = dense(at_here, pale) * saturate((far_off - from - step * (k + start)) / 1.5);"),
]


FRAME_FILES = ("frame.vert", "frame_near.frag", "frame_small.frag", "frame_blend.frag")


def text():
    with open(SOURCE, encoding="utf-8") as f:
        source = f.read().replace("\r\n", "\n")
    out = "".join(re.findall(r'R"HLSL\((.*?)\)HLSL"', source, re.S))
    for old, new in CHANGES:
        if out.count(old) != 1:
            sys.exit("worldfx_shaders.inl changed: this is not in it exactly once:\n" + old)
        out = out.replace(old, new)
    return out


def frame_text():
    hlsl = text()
    for old, new in FRAME_CHANGES:
        if hlsl.count(old) != 1:
            sys.exit("worldfx_shaders.inl changed: this is not in it exactly once:\n" + old)
        hlsl = hlsl.replace(old, new)
    return hlsl


def frame_made():
    all_ = frame_text().encode()
    for name in FRAME_FILES:
        with open(os.path.join(HERE, name), "rb") as f:
            all_ += f.read().replace(b"\r\n", b"\n")
    return hashlib.sha256(all_).hexdigest()


def frame(compiler):
    hlsl = frame_text()
    for name in FRAME_FILES:
        subprocess.run([compiler, "-V", "--quiet", "-o", os.path.join(HERE, name.split(".")[0] + ".spv"), os.path.join(HERE, name)], check=True)
    path = os.path.join(HERE, "all.hlsl")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(hlsl)
    try:
        for name in ("STORM", "MAIN"):
            subprocess.run([compiler, "-D", "-V", "--quiet", "--target-env", "vulkan1.3", "-S", "frag", "-e", "main", "-D" + name + "=1",
                            "--hlsl-offsets", "--shift-texture-binding", "10", "--shift-ssbo-binding", "10", "--shift-sampler-binding", "40",
                            "-o", os.path.join(HERE, "frame_" + name.lower() + ".spv"), path], check=True)
    finally:
        os.remove(path)
    with open(os.path.join(HERE, "frame-made-from.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(frame_made() + "\n")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "frame":
        frame(sys.argv[2])
        return
    hlsl = text()
    made = hashlib.sha256(hlsl.encode()).hexdigest()
    note = os.path.join(HERE, "made-from.txt")
    if len(sys.argv) == 2 and sys.argv[1] == "check":
        with open(note, encoding="utf-8") as f:
            if f.read().strip() != made:
                sys.exit("The effect shaders changed: run shaders.py make.")
        with open(os.path.join(HERE, "frame-made-from.txt"), encoding="utf-8") as f:
            if f.read().strip() != frame_made():
                sys.exit("The shaders for the title's own frame changed: run shaders.py frame.")
        print("The .spv files are up to date.")
        return
    if len(sys.argv) != 3 or sys.argv[1] != "make":
        sys.exit(__doc__)
    path = os.path.join(HERE, "all.hlsl")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(hlsl)
    try:
        for name, stage in PROGRAMS.items():
            subprocess.run([sys.argv[2], "-spirv", "-T", stage + "_6_0", "-E", "main", "-D", name + "=1", "-O3",
                            "-fspv-target-env=vulkan1.3", "-fvk-use-dx-layout", "-fvk-t-shift", "10", "0", "-fvk-s-shift", "40", "0",
                            "-HV", "2018", "-Wno-conversion", "-Fo", os.path.join(HERE, name.lower() + ".spv"), path], check=True)
    finally:
        os.remove(path)
    with open(note, "w", encoding="utf-8", newline="\n") as f:
        f.write(made + "\n")


main()
