#version 410 core

in vec2 vUV;
out vec4 fragColor;

uniform mat4 uInvViewProj;
uniform vec3 uCamPos;
uniform samplerCube uSky;
uniform float uExposure;

#include "common.glsl"

void main()
{
    // turn the pixel back into a world-space view ray
    vec4 far = uInvViewProj * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCamPos);
    vec3 col = texture(uSky, dir).rgb;
    fragColor = vec4(col * uExposure, 1.0);  // linear HDR, see film.frag
}
