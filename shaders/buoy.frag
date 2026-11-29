#version 410 core

in vec3 vWorld;
in vec3 vNormal;
in vec3 vColor;
in float vEmissive;
out vec4 fragColor;

uniform vec3 uCamPos;
uniform samplerCube uSky;
uniform float uSkyMaxLod;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform float uNight;
uniform float uBlink;
uniform float uFogDensity;
uniform float uExposure;

#include "common.glsl"

void main()
{
    vec3 N = normalize(vNormal);
    vec3 toCam = uCamPos - vWorld;
    float dist = length(toCam);
    vec3 V = toCam / dist;
    if (dot(N, V) < 0.0) N = -N;
    vec3 L = normalize(uLightDir);

    // diffuse sky light from the blurred cube map in the normal direction
    vec3 ambient = textureLod(uSky, N, uSkyMaxLod - 2.0).rgb;
    float ndl = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 48.0) * 0.25;

    vec3 color = vColor * (ambient * 0.9 + uLightColor * ndl) + uLightColor * spec * step(0.0, dot(N, L));

    // the lamp flashes at night and is a dull lens during the day
    float lampOn = uBlink * smoothstep(0.2, 0.7, uNight);
    color = mix(color, vColor * (0.15 + 22.0 * lampOn), vEmissive);

    vec3 fogDir = normalize(vec3(-V.x, 0.015, -V.z));
    vec3 fogColor = textureLod(uSky, fogDir, 2.0).rgb;
    float fd = dist * uFogDensity;
    color = mix(color, fogColor, 1.0 - exp(-fd * fd));

    fragColor = vec4(color * uExposure, 1.0);  // linear HDR, see film.frag
}
