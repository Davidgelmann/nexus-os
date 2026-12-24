#version 440

// One direction of a Gaussian blur. Samples stay inside the picture, so its
// borders do not fade out.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 texelStep;
};

layout(binding = 1) uniform sampler2D source;

const int radius = 12;
const float sigma = 5.0;

void main()
{
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = -radius; i <= radius; ++i) {
        float weight = exp(-float(i * i) / (2.0 * sigma * sigma));
        vec2 uv = clamp(qt_TexCoord0 + float(i) * texelStep, 0.0, 1.0);
        sum += weight * texture(source, uv).rgb;
        total += weight;
    }
    fragColor = vec4(sum / total, 1.0) * qt_Opacity;
}
