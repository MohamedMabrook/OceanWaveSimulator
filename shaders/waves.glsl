// Gerstner / sine wave sum shared by ocean.vert and ocean.frag.
// Matches WaveSet::displacement / WaveSet::normal on the CPU.

#define MAX_WAVES 16

uniform int  uWaveCount;
uniform vec4 uWaveA[MAX_WAVES];  // dir.x, dir.y, amplitude, k
uniform vec4 uWaveB[MAX_WAVES];  // omega, phase, Q, wavelength
uniform float uTime;

// x0        rest position of the water particle (world XZ)
// footprint size of one grid cell / pixel in metres; waves shorter than about
//           two footprints are faded out so they don't alias into noise
// disp      displacement to add to (x0.x, 0, x0.y)
// T, B      dP/dx0 and dP/dz0, the surface normal is cross(B, T)
// J         Jacobian of the horizontal mapping; < 1 where crests pinch (foam)
void gerstner(vec2 x0, float footprint, out vec3 disp, out vec3 T, out vec3 B, out float J)
{
    disp = vec3(0.0);
    float jxx = 1.0, jzz = 1.0, jxz = 0.0;
    float dydx = 0.0, dydz = 0.0;

    for (int i = 0; i < MAX_WAVES; ++i) {
        if (i >= uWaveCount) break;
        vec4 a = uWaveA[i];
        vec4 b = uWaveB[i];
        vec2 D = a.xy;
        float k = a.w;
        float fade = clamp((b.w / footprint - 2.0) * 0.5, 0.0, 1.0);
        float A = a.z * fade;
        if (A <= 0.0) continue;
        float Q = b.z;

        float th = k * dot(D, x0) - b.x * uTime + b.y;
        float s = sin(th), c = cos(th);

        disp.x += Q * A * D.x * c;
        disp.z += Q * A * D.y * c;
        disp.y += A * s;

        float WA = k * A;
        jxx -= Q * WA * D.x * D.x * s;
        jzz -= Q * WA * D.y * D.y * s;
        jxz -= Q * WA * D.x * D.y * s;
        dydx += WA * D.x * c;
        dydz += WA * D.y * c;
    }

    T = vec3(jxx, dydx, jxz);
    B = vec3(jxz, dydz, jzz);
    J = jxx * jzz - jxz * jxz;
}
