#version 410 core

// One direction of a separable Gaussian blur (used for halation bounces).

out vec4 fragColor;

uniform sampler2D uSource;
uniform vec2 uDir;     // (1,0) or (0,1)
uniform float uSigma;  // pixels

void main()
{
    ivec2 size = textureSize(uSource, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    int radius = min(int(ceil(3.0 * uSigma)), 64);
    ivec2 step = ivec2(uDir);

    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int i = -radius; i <= radius; ++i) {
        float w = exp(-0.5 * float(i * i) / (uSigma * uSigma));
        ivec2 q = clamp(p + step * i, ivec2(0), size - 1);
        sum += texelFetch(uSource, q, 0).rgb * w;
        wsum += w;
    }
    fragColor = vec4(sum / wsum, 1.0);
}
