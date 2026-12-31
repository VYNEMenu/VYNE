#version 460
// The title's frame, small, as the effect shaders read it (`light_of`, with flat_light).
layout(set = 0, binding = 22) uniform texture2D frame;
layout(set = 0, binding = 40) uniform sampler clamped;
layout(push_constant) uniform Run { vec2 area; uint way; uint unused; };
layout(location = 0) flat in float k;
layout(location = 0) out vec4 picture;
void main() {
    vec3 sum = vec3(0);
    for (int i = 0; i < 16; ++i) {
        vec3 c = textureLod(sampler2D(frame, clamped), (gl_FragCoord.xy - 0.5 + (vec2(i & 3, i >> 2) + 0.5) / 4.0) / area, 0).rgb * k;
        c = mix(vec3(0), min(c, vec3(1e4)), greaterThan(c, vec3(0)));
        sum += c / (1.0 + 0.9 * c);
    }
    picture = vec4(clamp(sum / 16.0, 0.0, 1.0), 1);
}
