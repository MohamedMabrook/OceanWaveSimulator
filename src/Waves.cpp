#include "Waves.h"
#include "Shader.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr float kPi = 3.14159265358979f;
}

void WaveSet::generate(const WaveParams& p, bool sineOnly)
{
    m_waves.clear();
    const int n = std::clamp(p.count, 1, kMaxWaves);

    // Peak wavelength of a fully developed sea (Pierson-Moskowitz):
    // omega_p = 0.855 g / U  ->  lambda_p = 2*pi*g / omega_p^2 ~= 0.88 * U^2 metres
    const float U = std::max(p.windSpeed, 0.5f);
    const float omegaPeak = 0.855f * kGravity / U;
    const float lambdaPeak = std::max(2.0f * kPi * kGravity / (omegaPeak * omegaPeak), 3.0f);

    const float lambdaMax = lambdaPeak * 1.3f;
    const float lambdaMin = std::max(lambdaPeak * 0.035f, 0.8f);

    std::mt19937 rng(p.seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);
    std::uniform_real_distribution<float> phase(0.0f, 2.0f * kPi);

    const float windRad = p.windDir * kPi / 180.0f;
    const float spreadRad = p.spread * kPi / 180.0f;

    for (int i = 0; i < n; ++i) {
        float t = (n == 1) ? 0.0f : float(i) / float(n - 1);
        // geometric spacing between the longest and shortest wave
        float lambda = lambdaMax * std::pow(lambdaMin / lambdaMax, t);
        lambda *= 1.0f + 0.12f * uni(rng);

        // short waves are allowed to wander further from the wind direction
        float ang = windRad + uni(rng) * spreadRad * (0.35f + 0.65f * t);

        GerstnerWave w{};
        w.wavelength = lambda;
        w.k = 2.0f * kPi / lambda;
        w.omega = std::sqrt(kGravity * w.k);
        w.dir = glm::vec2(std::cos(ang), std::sin(ang));
        // steepness k*A ~ 0.1 for each component, scaled by the user
        w.amplitude = p.height * 0.10f / w.k * (0.8f + 0.2f * uni(rng));
        w.phase = phase(rng);
        float qTotal = sineOnly ? 0.0f : std::clamp(p.choppiness, 0.0f, 1.0f);
        w.q = qTotal / (w.k * w.amplitude * float(n));
        m_waves.push_back(w);
    }
}

void WaveSet::upload(Shader& s) const
{
    glm::vec4 a[kMaxWaves]{}, b[kMaxWaves]{};
    const int n = int(m_waves.size());
    for (int i = 0; i < n; ++i) {
        const auto& w = m_waves[i];
        a[i] = glm::vec4(w.dir, w.amplitude, w.k);
        b[i] = glm::vec4(w.omega, w.phase, w.q, w.wavelength);
    }
    s.set("uWaveCount", n);
    s.setArray("uWaveA", a, kMaxWaves);
    s.setArray("uWaveB", b, kMaxWaves);
}

glm::vec3 WaveSet::displacement(glm::vec2 x0, float t) const
{
    glm::vec3 d(0.0f);
    for (const auto& w : m_waves) {
        float th = w.k * glm::dot(w.dir, x0) - w.omega * t + w.phase;
        float c = std::cos(th), s = std::sin(th);
        float qa = w.q * w.amplitude;
        d.x += qa * w.dir.x * c;
        d.z += qa * w.dir.y * c;
        d.y += w.amplitude * s;
    }
    return d;
}

glm::vec3 WaveSet::normal(glm::vec2 x0, float t) const
{
    float jxx = 1.0f, jzz = 1.0f, jxz = 0.0f, dydx = 0.0f, dydz = 0.0f;
    for (const auto& w : m_waves) {
        float th = w.k * glm::dot(w.dir, x0) - w.omega * t + w.phase;
        float c = std::cos(th), s = std::sin(th);
        float wa = w.k * w.amplitude;
        jxx -= w.q * wa * w.dir.x * w.dir.x * s;
        jzz -= w.q * wa * w.dir.y * w.dir.y * s;
        jxz -= w.q * wa * w.dir.x * w.dir.y * s;
        dydx += wa * w.dir.x * c;
        dydz += wa * w.dir.y * c;
    }
    glm::vec3 T(jxx, dydx, jxz);   // dP/dx0
    glm::vec3 B(jxz, dydz, jzz);   // dP/dz0
    return glm::normalize(glm::cross(B, T));
}
