#version 440

// A pane of glass with a rounded, convex edge. Built twice: with a backdrop to
// refract, and with WITHOUT_BACKDROP for windows whose backdrop only the
// compositor can see. Colours arrive with premultiplied alpha.

layout(location = 0) in vec2 itemCoord;
layout(location = 1) in vec2 sceneCoord;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    vec2 paneSize;
    vec2 sceneSize;
    vec2 pointer;
    float pointerGlow;
    float padding;
    float shadowBlur;
    float shadowOffset;
    float bezel;
    float refraction;
    vec4 tintColor;
    vec4 rimColor;
    vec4 shadowColor;
};

#ifndef WITHOUT_BACKDROP
layout(binding = 1) uniform sampler2D sharpBackdrop;
layout(binding = 2) uniform sampler2D softBackdrop;
#endif

const vec2 lightDirection = vec2(-0.5547, -0.8321);

// Distance to the edge of the pane, negative inside.
float edgeDistance(vec2 p, vec2 halfSize, float r)
{
    vec2 q = abs(p) - halfSize + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

// Direction from the inside to the nearest edge.
vec2 edgeNormal(vec2 p, vec2 halfSize, float r)
{
    vec2 q = abs(p) - halfSize + r;
    vec2 n = max(q, 0.0);
    if (n.x + n.y <= 0.0)
        n = q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    return normalize(n) * mix(vec2(-1.0), vec2(1.0), step(0.0, p));
}

#ifndef WITHOUT_BACKDROP
vec3 backdrop(vec2 offset, float clarity)
{
    vec2 uv = clamp(sceneCoord + offset / sceneSize, 0.0, 1.0);
    return mix(texture(softBackdrop, uv).rgb, texture(sharpBackdrop, uv).rgb, clarity);
}
#endif

void main()
{
    vec2 halfSize = 0.5 * paneSize;
    float r = min(radius, min(halfSize.x, halfSize.y));
    float d = edgeDistance(itemCoord, halfSize, r);
    float pixel = max(fwidth(d), 0.0001);
    float coverage = clamp(0.5 - d / pixel, 0.0, 1.0);

    float shadowDistance = edgeDistance(itemCoord - vec2(0.0, shadowOffset), halfSize, r);
    float shade = shadowBlur > 0.0 ? 1.0 - smoothstep(-shadowBlur, shadowBlur, shadowDistance) : 0.0;
    vec4 outside = shadowColor * shade * shade;

    vec2 normal = edgeNormal(itemCoord, halfSize, r);
    float edge = clamp(1.0 + d / max(min(bezel, min(halfSize.x, halfSize.y)), 1.0), 0.0, 1.0);

#ifdef WITHOUT_BACKDROP
    vec4 pane = tintColor;
#else
    // The bezel bends like a lens: strongest at the rim, flat further in.
    float bend = edge * edge * edge * refraction;
    float clarity = 0.9 * edge * edge;
    vec3 behind = vec3(backdrop(-normal * bend * 1.12, clarity).r,
                       backdrop(-normal * bend, clarity).g,
                       backdrop(-normal * bend * 0.88, clarity).b);
    behind = max(mix(vec3(dot(behind, vec3(0.2126, 0.7152, 0.0722))), behind, 1.35), 0.0);
    // The tint thins out towards the rim, where no text is. A strong tint is a
    // coloured marker and keeps its colour up to the rim.
    float thinning = 0.55 * edge * edge * (1.0 - smoothstep(0.6, 0.95, tintColor.a));
    vec4 tint = tintColor * (1.0 - thinning);
    vec4 pane = vec4(behind * (1.0 - tint.a) + tint.rgb, 1.0);
#endif

    // Light from the upper left catches the rim, and leaves again opposite.
    float facing = dot(normal, lightDirection);
    float lit = 0.25 + 0.75 * pow(max(facing, 0.0), 1.5) + 0.45 * pow(max(-facing, 0.0), 2.0);
    float line = smoothstep(-1.8 * max(pixel, 0.75), -0.2 * pixel, d);
    float sheen = 0.10 * edge * edge * max(facing, 0.0);
    float spot = pointerGlow * exp(-dot(itemCoord - pointer, itemCoord - pointer) / 9000.0);
    float light = clamp(line * lit + sheen + spot * (0.10 + 0.5 * line), 0.0, 1.0);
    vec4 glint = rimColor * light;
    pane = glint + pane * (1.0 - glint.a);

    fragColor = mix(outside, pane, coverage) * qt_Opacity;
}
