#version 440

layout(location = 0) in vec2 qt_TexCoord0;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float weight1;
    float weight2;
    float weight3;
    float weight4;
    float weight5;
    float weight6;
};

layout(binding = 1) uniform sampler2D level1;
layout(binding = 2) uniform sampler2D level2;
layout(binding = 3) uniform sampler2D level3;
layout(binding = 4) uniform sampler2D level4;
layout(binding = 5) uniform sampler2D level5;
layout(binding = 6) uniform sampler2D level6;

void main()
{
    fragColor = (texture(level1, qt_TexCoord0) * weight1 + texture(level2, qt_TexCoord0) * weight2
        + texture(level3, qt_TexCoord0) * weight3 + texture(level4, qt_TexCoord0) * weight4
        + texture(level5, qt_TexCoord0) * weight5 + texture(level6, qt_TexCoord0) * weight6)
        * qt_Opacity;
}
