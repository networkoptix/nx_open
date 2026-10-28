#version 440

layout(location = 0) in vec2 qt_TexCoord0;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 tapStep; //< From one tap to the next, in texture coordinates.
    float deviation;
    int kernelRadius; //< Taps on each side of the center one.
    int shadowMode; //< Non-zero: the result is color, with the blurred alpha.
    vec4 color;
    float thickness; //< In shadow mode, the blurred alpha reaching it gives the full color.
};

layout(binding = 1) uniform sampler2D source;

const int kMaxKernelRadius = 32;

void main()
{
    // One direction of a Gaussian kernel.
    vec4 sum = texture(source, qt_TexCoord0);
    float weightSum = 1.0;
    for (int i = 1; i <= kMaxKernelRadius; ++i)
    {
        if (i > kernelRadius)
            break;

        float weight = exp(-float(i * i) / (2.0 * deviation * deviation));
        vec2 offset = float(i) * tapStep;
        sum += weight
            * (texture(source, qt_TexCoord0 + offset) + texture(source, qt_TexCoord0 - offset));
        weightSum += 2.0 * weight;
    }

    if (shadowMode != 0)
        fragColor = color * clamp(sum.a / weightSum / thickness, 0.0, 1.0) * qt_Opacity;
    else
        fragColor = sum / weightSum * qt_Opacity;
}
