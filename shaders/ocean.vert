#version 410 core

layout(location = 0) in vec3 aGrid;   // local x, local z, cell spacing

uniform mat4 uViewProj;
uniform vec2 uGridOrigin;   // camera XZ snapped to the grid step
uniform int  uMode;         // 0 sine, 1 Gerstner, 2 FFT

uniform sampler2D uFftDisp;
uniform float uFftPatch;
uniform float uFftTexel;    // metres per FFT texel
uniform float uFftChop;

#include "waves.glsl"

out vec3 vWorld;
out vec2 vX0;

void main()
{
    vec2 x0 = aGrid.xy + uGridOrigin;
    float spacing = aGrid.z;
    vec3 disp;

    if (uMode == 2) {
        // pick a mip level that matches the vertex spacing to avoid aliasing far away
        float lod = max(log2(spacing / uFftTexel), 0.0);
        vec4 d = textureLod(uFftDisp, x0 / uFftPatch, lod);
        disp = vec3(d.x * uFftChop, d.y, d.z * uFftChop);
    } else {
        vec3 T, B;
        float J;
        gerstner(x0, spacing, disp, T, B, J);
    }

    vec3 world = vec3(x0.x, 0.0, x0.y) + disp;
    vWorld = world;
    vX0 = x0;
    gl_Position = uViewProj * vec4(world, 1.0);
}
