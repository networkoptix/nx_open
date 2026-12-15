#version 440

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 texCoord0;
layout(location = 1) out vec2 texCoord1;
layout(location = 2) out vec2 texCoord2;
layout(location = 3) out vec2 texCoord3;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float xStep; //< One pixel of the result, in texture coordinates.
    float yStep;
};

void main()
{
    // Four taps on a rotated grid, as Qt5Compat's FastBlur placed them.
    const float kShear = 0.36;
    vec2 tex = qt_MultiTexCoord0;
    texCoord0 = tex + vec2(xStep, yStep * kShear);
    texCoord1 = tex + vec2(xStep * kShear, -yStep);
    texCoord2 = tex + vec2(-xStep * kShear, yStep);
    texCoord3 = tex + vec2(-xStep, -yStep * kShear);
    gl_Position = qt_Matrix * qt_Vertex;
}
