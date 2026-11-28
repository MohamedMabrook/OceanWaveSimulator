#pragma once

#include <glm/glm.hpp>

#include <vector>

class Shader;

constexpr int kMaxWaves = 16;
constexpr float kGravity = 9.81f;

struct WaveParams {
    int   count      = 12;     // number of waves summed
    float windSpeed  = 9.0f;   // m/s, sets the dominant wavelength
    float windDir    = 35.0f;  // degrees, 0 = +X, 90 = +Z
    float height     = 1.0f;   // amplitude multiplier
    float choppiness = 0.7f;   // Gerstner Q in [0, 1]; 0 gives plain sine waves
    float spread     = 40.0f;  // max angle (deg) between a wave and the wind
    unsigned seed    = 7;
};

struct GerstnerWave {
    glm::vec2 dir;     // unit travel direction in XZ
    float amplitude;   // metres
    float k;           // wave number 2*pi / wavelength
    float omega;       // angular frequency, deep-water dispersion sqrt(g*k)
    float phase;
    float q;           // per-wave steepness, already divided by (k * A * count)
    float wavelength;
};

// A set of Gerstner (or sine) waves generated from wind parameters.
// The same maths runs on the GPU (shaders/waves.glsl); the CPU copy is used to
// float the buoys and keep the camera above the water.
class WaveSet {
public:
    void generate(const WaveParams& p, bool sineOnly);
    void upload(Shader& s) const;

    // Offset of the water particle that rests at x0 (horizontal x/z + height y).
    glm::vec3 displacement(glm::vec2 x0, float t) const;
    // Surface normal at the displaced position of x0 (analytic derivatives).
    glm::vec3 normal(glm::vec2 x0, float t) const;

    const std::vector<GerstnerWave>& waves() const { return m_waves; }

private:
    std::vector<GerstnerWave> m_waves;
};
