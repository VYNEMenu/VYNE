#version 460
// The whole picture, and how much light the title's frame is brought to: its middle becomes a daylight grey.
layout(set = 0, binding = 22) uniform texture2D frame;
layout(set = 0, binding = 40) uniform sampler clamped;
layout(location = 0) flat out float k;
void main() {
    gl_Position = vec4(vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * vec2(2, -2) + vec2(-1, 1), 0, 1);
    float sum = 0;
    for (int i = 0; i < 256; ++i) {
        float l = dot(textureLod(sampler2D(frame, clamped), (vec2(i & 15, i >> 4) + 0.5) / 16.0, 0).rgb, vec3(0.2126, 0.7152, 0.0722));
        sum += log(l > 1e-5 ? min(l, 1e4) : 1e-5);
    }
    k = 0.18 / exp(sum / 256.0);
}
