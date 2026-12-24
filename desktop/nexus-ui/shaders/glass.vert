#version 440

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 itemCoord;
layout(location = 1) out vec2 sceneCoord;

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

void main()
{
    gl_Position = qt_Matrix * qt_Vertex;
    // Relative to the centre of the pane, in item pixels.
    itemCoord = (qt_MultiTexCoord0 - 0.5) * (paneSize + 2.0 * padding);

    // The position in the window comes from the matrix, so it stays right while
    // the pane scrolls or moves. Graphics APIs disagree on which way Y points;
    // the sign of the matrix tells.
    vec2 ndc = gl_Position.xy / gl_Position.w;
    ndc.y = qt_Matrix[1][1] < 0.0 ? -ndc.y : ndc.y;
    sceneCoord = 0.5 * ndc + 0.5;
}
