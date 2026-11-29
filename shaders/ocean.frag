#version 410 core

in vec3 vWorld;
in vec2 vX0;
out vec4 fragColor;

uniform int  uMode;          // 0 sine, 1 Gerstner, 2 FFT
uniform int  uView;          // 0 shaded, 1 normals, 2 fresnel, 3 foam mask
uniform vec3 uCamPos;
uniform samplerCube uSky;
uniform float uSkyMaxLod;

uniform sampler2D uFftDisp;
uniform sampler2D uFftSlope;
uniform float uFftPatch;
uniform float uFftChop;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uDeepColor;
uniform vec3  uScatterColor;
uniform float uSpecular;
uniform float uShininess;
uniform float uFoam;
uniform float uFoamThreshold;
uniform float uRipples;
uniform float uFogDensity;
uniform float uGridExtent;
uniform float uExposure;

#include "common.glsl"
#include "waves.glsl"

// Small ripples that only change the normal, not the geometry: the gradient of
// two layers of value noise drifting in different directions. (A sum of a few
// short sine waves was tried first but formed an obvious diamond pattern.)
float rippleHeight(vec2 p)
{
    float a = fbm(p * 0.9 + vec2(uTime * 0.35, uTime * 0.12), 3);
    float b = fbm(p * 1.7 * mat2(0.6, -0.8, 0.8, 0.6) - vec2(uTime * 0.21, -uTime * 0.31), 3);
    return a * 0.6 + b * 0.4;
}

vec2 rippleSlope(vec2 p, float footprint)
{
    float fade = clamp(1.0 - footprint * 2.5, 0.0, 1.0);
    if (fade <= 0.0) return vec2(0.0);
    const float e = 0.05;
    float h = rippleHeight(p);
    vec2 g = vec2(rippleHeight(p + vec2(e, 0.0)) - h, rippleHeight(p + vec2(0.0, e)) - h) / e;
    return g * 0.10 * fade;
}

void main()
{
    vec2 x0 = vX0;
    float footprint = max(max(length(dFdx(x0)), length(dFdy(x0))), 0.01);

    vec3 N;
    float J;
    if (uMode == 2) {
        vec2 uv = x0 / uFftPatch;
        vec4 s = texture(uFftSlope, uv);
        J = texture(uFftDisp, uv).w;
        float jx = max(1.0 + uFftChop * s.z, 0.2);
        float jz = max(1.0 + uFftChop * s.w, 0.2);
        N = normalize(vec3(-s.x / jx, 1.0, -s.y / jz));
    } else {
        vec3 disp, T, B;
        gerstner(x0, footprint, disp, T, B, J);
        N = normalize(cross(B, T));
    }

    vec2 rs = rippleSlope(x0, footprint) * uRipples;
    N = normalize(N + vec3(-rs.x, 0.0, -rs.y));

    vec3 toCam = uCamPos - vWorld;
    float dist = length(toCam);
    vec3 V = toCam / dist;

    // normals can face away from the eye at grazing angles; bend them back
    float nv = dot(N, V);
    if (nv < 0.02) N = normalize(N + V * (0.02 - nv));

    vec3 L = normalize(uLightDir);
    float cosTheta = clamp(dot(N, V), 0.0, 1.0);

    // Fresnel, Schlick's approximation with F0 = 0.02 (air -> water)
    float F = 0.02 + 0.98 * pow(1.0 - cosTheta, 5.0);

    // Reflection of the sky cube map. Never sample below the horizon.
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    float reflLod = clamp(log2(footprint * 6.0), 0.0, 5.0);
    vec3 reflection = textureLod(uSky, R, reflLod).rgb;

    // Light inside the water: dark body colour lit by the sky, plus a
    // forward-scattering term that makes wave crests glow when backlit.
    vec3 skyAmbient = textureLod(uSky, vec3(0.0, 1.0, 0.0), uSkyMaxLod - 1.0).rgb;
    float crest = clamp(vWorld.y * 0.18 + 0.45, 0.0, 1.2);
    float backlit = pow(clamp(dot(V, -L) * 0.5 + 0.5, 0.0, 1.0), 4.0);
    vec3 body = uDeepColor * (skyAmbient * 0.9 + uLightColor * max(dot(N, L), 0.0) * 0.12);
    body += uScatterColor * crest * (uLightColor * backlit * 0.5 + skyAmbient * 0.2);

    vec3 color = mix(body, reflection, F);

    // Blinn-Phong sun glint (energy-normalised lobe, Fresnel at the half vector)
    vec3 H = normalize(L + V);
    float nh = max(dot(N, H), 0.0);
    float lobe = pow(nh, uShininess) * (uShininess + 8.0) / (8.0 * PI);
    float Fh = 0.02 + 0.98 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    color += uLightColor * lobe * Fh * uSpecular * step(0.0, dot(N, L));

    // Foam where the surface folds (Jacobian drops), broken up with noise
    float foam = clamp((uFoamThreshold - J) / 0.35, 0.0, 1.0);
    float pattern = fbm(x0 * 0.45 + vec2(uTime * 0.04, -uTime * 0.03), 4);
    foam *= smoothstep(0.30, 0.70, pattern + foam * 0.45);
    foam *= uFoam;
    vec3 foamColor = vec3(0.85) * (skyAmbient * 1.2 + uLightColor * (max(dot(N, L), 0.0) * 0.6 + 0.2));
    color = mix(color, foamColor, clamp(foam, 0.0, 1.0));

    // Fog towards the horizon colour in the view direction
    vec3 fogDir = normalize(vec3(-V.x, 0.015, -V.z));
    vec3 fogColor = textureLod(uSky, fogDir, 2.0).rgb;
    float fd = dist * uFogDensity;
    float fog = 1.0 - exp(-fd * fd);
    float horiz = length(vWorld.xz - uCamPos.xz);
    fog = max(fog, smoothstep(0.55 * uGridExtent, 0.85 * uGridExtent, horiz));
    color = mix(color, fogColor, fog);

    if (uView == 1)      { fragColor = vec4(N * 0.5 + 0.5, 1.0); return; }
    else if (uView == 2) { fragColor = vec4(vec3(F), 1.0); return; }
    else if (uView == 3) { fragColor = vec4(vec3(clamp(foam, 0.0, 1.0)), 1.0); return; }

    // linear HDR; the film pass (film.frag) exposes and tone maps it
    fragColor = vec4(color * uExposure, 1.0);
}
