#!/usr/bin/env python3
"""Makes the .spv files in this folder from VYNE's own effect shaders (src/core/worldfx_shaders.inl).

  shaders.py check       are the .spv files made from the shaders as they are now?
  shaders.py make DXC    makes them again; DXC is Microsoft's shader compiler
                         (https://github.com/microsoft/DirectXShaderCompiler/releases)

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


def text():
    with open(SOURCE, encoding="utf-8") as f:
        source = f.read().replace("\r\n", "\n")
    out = "".join(re.findall(r'R"HLSL\((.*?)\)HLSL"', source, re.S))
    for old, new in CHANGES:
        if out.count(old) != 1:
            sys.exit("worldfx_shaders.inl changed: this is not in it exactly once:\n" + old)
        out = out.replace(old, new)
    return out


def main():
    hlsl = text()
    made = hashlib.sha256(hlsl.encode()).hexdigest()
    note = os.path.join(HERE, "made-from.txt")
    if len(sys.argv) == 2 and sys.argv[1] == "check":
        with open(note, encoding="utf-8") as f:
            if f.read().strip() != made:
                sys.exit("The effect shaders changed: run shaders.py make.")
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
