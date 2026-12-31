#version 460
// How far away the title's picture is, in metres along the view. `way` has where the picture starts.
layout(set = 0, binding = 10, std430) readonly buffer Depth { float depth[]; };
layout(push_constant) uniform Run { vec2 area; uint way; uint unused; };
layout(location = 0) out float away;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = clamp(depth[p.y * int(area.x) + p.x], 0.0, 1.0);
    float start = max(uintBitsToFloat(way), 0.001);
    away = min(start / max(d, 1e-9), 10000.0);
}
