#version 410 core

// One triangle that covers the whole screen; no vertex buffer needed.
out vec2 vUV;

void main()
{
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = p * 0.5 + 0.5;
    // z = w puts it on the far plane, so the background only fills empty pixels
    gl_Position = vec4(p, 1.0, 1.0);
}
