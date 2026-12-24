#version 440

// Calm silk ribbons over a plain ground. The picture depends only on the size
// and the colours, so it is drawn once and then reused as a texture.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 sceneSize;
    vec4 baseColor;
    vec4 primaryColor;
    vec4 secondaryColor;
    vec4 highlightColor;
};

// Interleaved gradient noise. It hides the steps between 8-bit colours.
float noise(vec2 pixel)
{
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

// Coverage of a ribbon whose upper edge follows `edge`: a soft fold at the top
// and a long fade below it.
float ribbon(float y, float edge, float fold, float fade)
{
    float depth = y - edge;
    return smoothstep(-fold, fold, depth) * exp(-max(depth, 0.0) / fade);
}

void main()
{
    vec2 p = qt_TexCoord0;
    p.x *= sceneSize.x / max(sceneSize.y, 1.0) / 1.5;

    vec3 color = baseColor.rgb;

    // Broad light from the upper right.
    float glow = exp(-dot(p - vec2(1.0, 0.05), p - vec2(1.0, 0.05)) * 2.2);
    color = mix(color, secondaryColor.rgb, 0.75 * glow);

    float back = 0.62 - 0.36 * p.x + 0.11 * sin(3.1 * p.x + 0.4);
    color = mix(color, secondaryColor.rgb, 0.85 * ribbon(p.y, back, 0.05, 0.42));

    float middle = 0.86 - 0.52 * p.x + 0.12 * sin(4.0 * p.x + 2.1);
    color = mix(color, primaryColor.rgb, 0.9 * ribbon(p.y, middle, 0.022, 0.30));

    float front = 1.06 - 0.50 * p.x + 0.10 * sin(4.6 * p.x + 3.6);
    color = mix(color, highlightColor.rgb, 0.8 * ribbon(p.y, front, 0.012, 0.16));

    // The ground returns at the bottom, so the ribbons seem to hang above it.
    float low = 1.34 - 0.42 * p.x + 0.09 * sin(3.6 * p.x + 5.0);
    color = mix(color, baseColor.rgb, 0.8 * smoothstep(-0.16, 0.30, p.y - low));

    color += (noise(gl_FragCoord.xy) - 0.5) / 255.0;
    fragColor = vec4(color, 1.0) * qt_Opacity;
}
