#version 460
#extension GL_EXT_samplerless_texture_functions : require
// The effects over the title's frame, in its own light. What is brighter than the effects' range keeps its light.
layout(set = 0, binding = 21) uniform texture2D effects;
layout(set = 0, binding = 22) uniform texture2D frame;
layout(location = 0) flat in float k;
layout(location = 0) out vec4 result;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 was = texelFetch(frame, p, 0), over = texelFetch(effects, p, 0);
    result = was;
    if (all(equal(over, vec4(0)))) return;
    vec3 light = mix(vec3(0), min(was.rgb, vec3(6e4)), greaterThan(was.rgb, vec3(0))) * k;
    vec3 seen = min(light / (1.0 + 0.9 * light), vec3(1)), beyond = max(light - seen / (1.0 - 0.9 * seen), vec3(0));
    float shows = 1.0 - clamp(over.a, 0.0, 1.0);
    vec3 drawn = clamp(over.rgb + seen * shows, 0.0, 1.0);
    result.rgb = min((drawn / (1.0 - 0.9 * drawn) + beyond * shows) / k, vec3(6e4));
}
