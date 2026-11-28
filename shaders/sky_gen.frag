#version 410 core

// Renders one face of the sky cube map. Values are linear HDR.

out vec4 fragColor;

uniform int   uFace;
uniform float uSize;
uniform vec3  uSunDir;
uniform vec3  uMoonDir;
uniform vec3  uSunColor;
uniform float uNight;
uniform float uCloudCover;
uniform float uCloudTime;

#include "common.glsl"

// direction for a texel of cube face f (OpenGL face order and orientation)
vec3 faceDirection(int f, vec2 uv)
{
    vec2 p = uv * 2.0 - 1.0;
    if (f == 0) return normalize(vec3( 1.0, -p.y, -p.x));
    if (f == 1) return normalize(vec3(-1.0, -p.y,  p.x));
    if (f == 2) return normalize(vec3( p.x,  1.0,  p.y));
    if (f == 3) return normalize(vec3( p.x, -1.0, -p.y));
    if (f == 4) return normalize(vec3( p.x, -p.y,  1.0));
    return normalize(vec3(-p.x, -p.y, -1.0));
}

vec3 atmosphere(vec3 d)
{
    float sunH = uSunDir.y;
    float day  = smoothstep(-0.12, 0.15, sunH);
    float dusk = 1.0 - smoothstep(0.0, 0.32, abs(sunH + 0.02));

    // clamps matter: pow() of a tiny negative number is NaN, and one NaN texel
    // spreads through every mip level and blacks out the whole ocean
    float y = clamp(d.y, 0.0, 1.0);
    vec3 zenith  = mix(vec3(0.0025, 0.0045, 0.011), vec3(0.075, 0.20, 0.52), day);
    vec3 horizon = mix(vec3(0.012, 0.018, 0.032), vec3(0.50, 0.64, 0.80), day);
    float t = pow(1.0 - y, 4.5);
    vec3 col = mix(zenith, horizon, t);

    // warm band near the horizon on the sun's side at sunrise / sunset
    vec2 dh = normalize(d.xz + vec2(1e-5));
    vec2 sh = normalize(uSunDir.xz + vec2(1e-5));
    float toward = clamp(dot(dh, sh) * 0.5 + 0.5, 0.0, 1.0);
    vec3 duskColor = vec3(1.0, 0.38, 0.12) * (0.35 + 0.9 * toward);
    col = mix(col, duskColor, dusk * t * pow(toward, 1.6) * 0.85);

    // glow around the sun (cheap Mie-like lobes)
    float mu = clamp(dot(d, uSunDir), 0.0, 1.0);
    float sunVis = smoothstep(-0.12, 0.02, sunH);
    col += uSunColor * (pow(mu, 10.0) * 0.10 + pow(mu, 250.0) * 0.5) * sunVis;

    // below the horizon: slightly darker haze, this is what fog blends into
    if (d.y < 0.0) col *= 1.0 - 0.35 * clamp(-d.y * 3.0, 0.0, 1.0);
    return col;
}

void main()
{
    vec3 d = faceDirection(uFace, gl_FragCoord.xy / uSize);
    vec3 col = atmosphere(d);
    float mu = dot(d, uSunDir);

    if (d.y > 0.0) {
        // stars
        if (uNight > 0.01) {
            vec3 p = d * 300.0;
            float h = hash13(floor(p));
            if (h > 0.997) {
                float s = smoothstep(0.45, 0.0, length(fract(p) - 0.5));
                float twinkle = 0.7 + 0.3 * sin(uCloudTime * 3.0 + h * 400.0);
                col += vec3(0.85, 0.9, 1.0) * s * uNight * twinkle * ((h - 0.997) / 0.003) * 1.5;
            }
        }

        // moon
        float mm = dot(d, normalize(uMoonDir));
        float moonVis = smoothstep(-0.02, 0.08, uMoonDir.y) * uNight;
        col += vec3(0.85, 0.88, 0.95) * smoothstep(0.99970, 0.99982, mm) * 1.6 * moonVis;
        col += vec3(0.25, 0.30, 0.45) * pow(max(mm, 0.0), 120.0) * 0.12 * moonVis;
    }

    // sun disk
    float sunVis = smoothstep(-0.03, 0.02, uSunDir.y);
    col += uSunColor * smoothstep(0.99990, 0.99995, mu) * 30.0 * sunVis;

    // clouds: fbm on a virtual plane above the camera
    if (d.y > 0.0 && uCloudCover > 0.0) {
        vec2 p = d.xz / (d.y + 0.06) * 0.9 + vec2(uCloudTime * 0.015, uCloudTime * 0.006);
        float n = fbm(p, 6);
        float edge = 1.0 - uCloudCover;
        float c = smoothstep(edge - 0.05, edge + 0.25, n);
        c *= smoothstep(0.0, 0.10, d.y);

        vec3 zenithLight = atmosphere(vec3(0.0, 1.0, 0.0));
        float day = smoothstep(-0.1, 0.1, uSunDir.y);
        float thick = smoothstep(edge, edge + 0.45, n);
        vec3 lit = uSunColor * day * (0.22 + 0.25 * pow(max(mu, 0.0), 6.0));
        vec3 cloudCol = (lit + zenithLight * 1.4 + atmosphere(vec3(d.x, 0.0, d.z)) * 0.4) * mix(1.0, 0.45, thick);
        col = mix(col, cloudCol, c * 0.92);
    }

    fragColor = vec4(col, 1.0);
}
