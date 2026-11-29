#version 410 core

// Film camera: exposure -> halation -> grain -> spektrafilm LUT.
// Follows the order of spektrafilm's FilmingStage.expose()/develop():
// scene light * 2^EV, halation in linear exposure, then grain in density.

in vec2 vUV;
out vec4 fragColor;

uniform int uMode;              // 0 film, 1 plain ACES tone map, 2 pass through

uniform sampler2D uScene;       // linear HDR, Rec.709 primaries
uniform float uSceneMaxLod;
uniform int   uAutoExposure;
uniform float uExposureEV;

uniform sampler2D uHalo0, uHalo1, uHalo2;  // scene blurred by sigma, sigma*sqrt2, sigma*sqrt3
uniform int  uHalation;
uniform vec3 uHalationStrength;

uniform sampler3D uLut;         // spektrafilm: ACEScct in, sRGB out
uniform sampler2D uCurve;       // density of R/G/B layers vs log10 exposure
uniform vec2 uCurveRange;       // log10 exposure at first / last texel
uniform vec3 uDmax;

uniform sampler2D uNoise;       // unit Gaussian per layer, pre-blurred 0.65 px
uniform vec2  uNoiseOffset;
uniform int   uGrain;
uniform float uGrainAmount;
uniform float uPixelUM;         // size of one screen pixel on the film

#include "common.glsl"

// spektrafilm GrainParams defaults
const float kParticleArea = 0.2;                 // um^2
const vec3  kParticleScale = vec3(1.6, 1.6, 3.2);
const vec3  kUniformity = vec3(0.97, 0.99, 0.97);
const float kDensityMin = 0.03;

// linear Rec.709 (D65) -> ACES AP1 (D60, Bradford)
const mat3 kRec709ToAP1 = mat3(
    0.6130974024, 0.0701937225, 0.0206155929,
    0.3395231462, 0.9163538791, 0.1095697729,
    0.0473794514, 0.0134523985, 0.8698146342);

vec3 acescct(vec3 x)
{
    vec3 lin = 10.5402377416545 * x + 0.0729055341958355;
    vec3 lg = (log2(max(x, vec3(1e-10))) + 9.72) / 17.52;
    return mix(lg, lin, lessThanEqual(x, vec3(0.0078125)));
}

float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// density of one layer and its slope dD/dlog10E at a given log exposure
vec2 densityAndSlope(float logE, int ch)
{
    float n = float(textureSize(uCurve, 0).x);
    float t = (logE - uCurveRange.x) / (uCurveRange.y - uCurveRange.x);
    float u = (clamp(t, 0.0, 1.0) * (n - 1.0) + 0.5) / n;
    float du = 1.0 / n;
    float d  = texture(uCurve, vec2(u, 0.5))[ch];
    float d0 = texture(uCurve, vec2(u - du, 0.5))[ch];
    float d1 = texture(uCurve, vec2(u + du, 0.5))[ch];
    float dLogE = 2.0 * (uCurveRange.y - uCurveRange.x) / (n - 1.0);
    return vec2(d, (d1 - d0) / dLogE);
}

void main()
{
    vec3 E = textureLod(uScene, vUV, 0.0).rgb;
    if (uMode == 2) { fragColor = vec4(E, 1.0); return; }

    // --- camera exposure: auto (scene average -> 18% grey) + compensation
    float ev = uExposureEV;
    if (uAutoExposure == 1) {
        float avg = luminance(textureLod(uScene, vec2(0.5), uSceneMaxLod).rgb);
        // allowed to brighten by at most 1.5 stops so night still reads as night
        ev += clamp(log2(0.18 / max(avg, 1e-4)), -6.0, 1.5);
    }
    float gain = exp2(ev);
    E *= gain;

    if (uMode == 1) { fragColor = vec4(toDisplay(E), 1.0); return; }

    // --- halation: three back-reflection bounces, weights 1 : 0.5 : 0.25
    if (uHalation == 1) {
        vec3 halo = (textureLod(uHalo0, vUV, 0.0).rgb
                   + 0.5 * textureLod(uHalo1, vUV, 0.0).rgb
                   + 0.25 * textureLod(uHalo2, vUV, 0.0).rgb) / 1.75 * gain;
        E = (E + uHalationStrength * halo) / (1.0 + uHalationStrength);
    }

    // --- grain: silver-halide particles per pixel per layer. The number of
    // grains that develop is binomial, so the density noise is
    // Dmax * sqrt(p * (1 - p*uniformity) / n). It is turned back into an
    // exposure change through the slope of the stock's own curve.
    if (uGrain == 1) {
        vec3 z = texelFetch(uNoise, ivec2(mod(gl_FragCoord.xy + uNoiseOffset, 512.0)), 0).rgb;
        float pixelArea = uPixelUM * uPixelUM;
        for (int c = 0; c < 3; ++c) {
            float logE = log2(max(E[c], 1e-10)) * 0.30103;
            vec2 ds = densityAndSlope(logE, c);
            float dmax = uDmax[c] + kDensityMin;
            float p = clamp((ds.x + kDensityMin) / dmax, 1e-3, 1.0 - 1e-3);
            float n = pixelArea / (kParticleArea * kParticleScale[c]);
            float sat = 1.0 - p * kUniformity[c];
            float sigmaD = dmax * sqrt(p * sat / n) * uGrainAmount;
            float dLogE = clamp(sigmaD * z[c] / max(abs(ds.y), 0.15), -0.5, 0.5);
            E[c] *= exp2(dLogE * 3.321928);
        }
    }

    // --- spektrafilm negative -> print -> scan, baked into a 3D LUT
    vec3 cct = clamp(acescct(max(kRec709ToAP1 * E, vec3(0.0))), 0.0, 1.0);
    float size = float(textureSize(uLut, 0).x);
    vec3 uvw = cct * ((size - 1.0) / size) + 0.5 / size;
    fragColor = vec4(texture(uLut, uvw).rgb, 1.0);
}
