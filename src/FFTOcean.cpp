#include "FFTOcean.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <random>
#include <thread>

using cfloat = std::complex<float>;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kG = 9.81f;

// Iterative radix-2 FFT with a positive exponent (inverse transform, no 1/N).
struct FFTPlan {
    int n = 0;
    std::vector<int> rev;
    std::vector<cfloat> twiddle;

    explicit FFTPlan(int size) : n(size), rev(size), twiddle(size / 2)
    {
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[i] = r;
        }
        for (int i = 0; i < n / 2; ++i) {
            float a = 2.0f * kPi * float(i) / float(n);
            twiddle[i] = cfloat(std::cos(a), std::sin(a));
        }
    }

    void run(cfloat* a) const
    {
        for (int i = 0; i < n; ++i)
            if (i < rev[i]) std::swap(a[i], a[rev[i]]);
        for (int len = 2; len <= n; len <<= 1) {
            int half = len >> 1;
            int step = n / len;
            for (int i = 0; i < n; i += len) {
                for (int j = 0; j < half; ++j) {
                    cfloat u = a[i + j];
                    cfloat v = a[i + j + half] * twiddle[j * step];
                    a[i + j] = u + v;
                    a[i + j + half] = u - v;
                }
            }
        }
    }
};

const FFTPlan& planFor(int n)
{
    static std::map<int, FFTPlan> plans;  // only touched from the main thread
    auto it = plans.find(n);
    if (it == plans.end()) it = plans.emplace(n, FFTPlan(n)).first;
    return it->second;
}

void ifft2d(std::vector<cfloat>& data, int n, const FFTPlan& plan)
{
    for (int row = 0; row < n; ++row)
        plan.run(&data[size_t(row) * n]);

    std::vector<cfloat> col(n);
    for (int c = 0; c < n; ++c) {
        for (int r = 0; r < n; ++r) col[r] = data[size_t(r) * n + c];
        plan.run(col.data());
        for (int r = 0; r < n; ++r) data[size_t(r) * n + c] = col[r];
    }
}

} // namespace

FFTOcean::~FFTOcean()
{
    if (m_texDisp) glDeleteTextures(1, &m_texDisp);
    if (m_texSlope) glDeleteTextures(1, &m_texSlope);
}

void FFTOcean::configure(const FFTParams& p)
{
    bool rebuild = !m_ready || !p.spectrumEquals(m_p);
    bool resize = !m_ready || p.N != m_p.N;
    m_p = p;
    if (resize) allocateTextures();
    if (rebuild) buildSpectrum();
    m_ready = true;
}

void FFTOcean::allocateTextures()
{
    const int n = m_p.N;
    for (GLuint* tex : {&m_texDisp, &m_texSlope}) {
        if (*tex) glDeleteTextures(1, tex);
        glGenTextures(1, tex);
        glBindTexture(GL_TEXTURE_2D, *tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, n, n, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameterf(GL_TEXTURE_2D, 0x84FE /* MAX_ANISOTROPY */, 8.0f);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    while (glGetError() != GL_NO_ERROR) {}  // anisotropy may be unsupported; ignore

    size_t count = size_t(n) * n;
    for (auto& w : m_work) w.assign(count, cfloat(0.0f));
    m_disp.assign(count, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    m_slope.assign(count, glm::vec4(0.0f));
}

void FFTOcean::buildSpectrum()
{
    const int n = m_p.N;
    const float L = m_p.patch;
    const float U = std::max(m_p.windSpeed, 0.5f);
    const float Lw = U * U / kG;           // largest wave from a continuous wind
    const float small = Lw * 0.001f;       // suppress very short waves
    const float wr = m_p.windDir * kPi / 180.0f;
    const glm::vec2 wind(std::cos(wr), std::sin(wr));

    std::mt19937 rng(m_p.seed);
    std::normal_distribution<float> gauss(0.0f, 1.0f);

    size_t count = size_t(n) * n;
    m_h0.assign(count, cfloat(0.0f));
    m_h0MinusConj.assign(count, cfloat(0.0f));
    m_omega.assign(count, 0.0f);

    for (int m = 0; m < n; ++m) {
        for (int i = 0; i < n; ++i) {
            size_t idx = size_t(m) * n + i;
            float g1 = gauss(rng), g2 = gauss(rng);  // always draw to keep the seed stable
            // index 0 is the Nyquist frequency; drop it so the field stays exactly real
            if (i == 0 || m == 0) continue;
            glm::vec2 k(2.0f * kPi * float(i - n / 2) / L, 2.0f * kPi * float(m - n / 2) / L);
            float kl = glm::length(k);
            m_omega[idx] = std::sqrt(kG * kl);
            if (kl < 1e-6f) continue;

            float kw = glm::dot(k / kl, wind);
            float phillips = std::exp(-1.0f / (kl * Lw * kl * Lw)) / (kl * kl * kl * kl) * kw * kw;
            phillips *= std::exp(-kl * kl * small * small);
            if (kw < 0.0f) phillips *= 0.07f;  // waves running against the wind are weak

            m_h0[idx] = cfloat(g1, g2) * std::sqrt(phillips * 0.5f);
        }
    }

    for (int m = 1; m < n; ++m)
        for (int i = 1; i < n; ++i)
            m_h0MinusConj[size_t(m) * n + i] = std::conj(m_h0[size_t(n - m) * n + (n - i)]);

    // Scale so the significant wave height matches the wind: Hs ~= 0.21 U^2 / g.
    // Mean square height of the field is sum(|h0(k)|^2 + |h0(-k)|^2) (Parseval).
    double var = 0.0;
    for (size_t i = 0; i < count; ++i)
        var += std::norm(m_h0[i]) + std::norm(m_h0MinusConj[i]);
    if (var > 0.0) {
        float hs = 0.21f * U * U / kG * m_p.height;
        float scale = hs / (4.0f * float(std::sqrt(var)));
        for (size_t i = 0; i < count; ++i) {
            m_h0[i] *= scale;
            m_h0MinusConj[i] *= scale;
        }
    }
}

void FFTOcean::update(float time)
{
    if (!m_ready) return;
    auto t0 = std::chrono::high_resolution_clock::now();

    const int n = m_p.N;
    const float L = m_p.patch;
    const cfloat I(0.0f, 1.0f);

    for (int m = 0; m < n; ++m) {
        float kz = 2.0f * kPi * float(m - n / 2) / L;
        for (int i = 0; i < n; ++i) {
            size_t idx = size_t(m) * n + i;
            float kx = 2.0f * kPi * float(i - n / 2) / L;
            float kl = std::sqrt(kx * kx + kz * kz);
            if (kl < 1e-6f || i == 0 || m == 0) {
                for (auto& w : m_work) w[idx] = cfloat(0.0f);
                continue;
            }
            float wt = m_omega[idx] * time;
            cfloat e(std::cos(wt), std::sin(wt));
            cfloat h = m_h0[idx] * e + m_h0MinusConj[idx] * std::conj(e);

            cfloat dx = I * (kx / kl) * h;   // horizontal displacement (crests pinch inward)
            cfloat dz = I * (kz / kl) * h;
            cfloat sx = I * kx * h;          // height slope
            cfloat sz = I * kz * h;
            cfloat dxx = -(kx * kx / kl) * h;  // derivatives of displacement (for the Jacobian)
            cfloat dzz = -(kz * kz / kl) * h;
            cfloat dxz = -(kx * kz / kl) * h;

            // two real fields per complex transform
            m_work[0][idx] = h + I * dx;
            m_work[1][idx] = dz + I * sx;
            m_work[2][idx] = sz + I * dxx;
            m_work[3][idx] = dzz + I * dxz;
        }
    }

    const FFTPlan& plan = planFor(n);
    std::thread workers[3];
    for (int w = 0; w < 3; ++w)
        workers[w] = std::thread([this, w, n, &plan] { ifft2d(m_work[w + 1], n, plan); });
    ifft2d(m_work[0], n, plan);
    for (auto& t : workers) t.join();

    const float lam = m_p.choppiness;
    double sumSq = 0.0;
    float minJ = 1e9f;
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            size_t idx = size_t(z) * n + x;
            float s = ((x + z) & 1) ? -1.0f : 1.0f;  // undo the centred-k shift
            float h = m_work[0][idx].real() * s;
            float Dx = m_work[0][idx].imag() * s;
            float Dz = m_work[1][idx].real() * s;
            float Sx = m_work[1][idx].imag() * s;
            float Sz = m_work[2][idx].real() * s;
            float Dxx = m_work[2][idx].imag() * s;
            float Dzz = m_work[3][idx].real() * s;
            float Dxz = m_work[3][idx].imag() * s;
            float J = (1.0f + lam * Dxx) * (1.0f + lam * Dzz) - lam * lam * Dxz * Dxz;
            m_disp[idx] = glm::vec4(Dx, h, Dz, J);
            m_slope[idx] = glm::vec4(Sx, Sz, Dxx, Dzz);
            sumSq += double(h) * h;
            minJ = std::min(minJ, J);
        }
    }
    m_rms = float(std::sqrt(sumSq / double(n * n)));
    m_minJ = minJ;

    glBindTexture(GL_TEXTURE_2D, m_texDisp);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RGBA, GL_FLOAT, m_disp.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, m_texSlope);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RGBA, GL_FLOAT, m_slope.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);

    auto t1 = std::chrono::high_resolution_clock::now();
    m_lastMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
}

glm::vec4 FFTOcean::sample(const std::vector<glm::vec4>& f, glm::vec2 x0) const
{
    const int n = m_p.N;
    if (f.empty()) return glm::vec4(0.0f);
    glm::vec2 p = x0 / m_p.patch * float(n);
    float fx = std::floor(p.x), fz = std::floor(p.y);
    float tx = p.x - fx, tz = p.y - fz;
    auto wrap = [n](int v) { return ((v % n) + n) % n; };
    int x0i = wrap(int(fx)), z0i = wrap(int(fz));
    int x1i = (x0i + 1) % n, z1i = (z0i + 1) % n;
    glm::vec4 a = glm::mix(f[size_t(z0i) * n + x0i], f[size_t(z0i) * n + x1i], tx);
    glm::vec4 b = glm::mix(f[size_t(z1i) * n + x0i], f[size_t(z1i) * n + x1i], tx);
    return glm::mix(a, b, tz);
}

glm::vec3 FFTOcean::displacement(glm::vec2 x0) const
{
    glm::vec4 d = sample(m_disp, x0);
    return glm::vec3(d.x * m_p.choppiness, d.y, d.z * m_p.choppiness);
}

glm::vec3 FFTOcean::normal(glm::vec2 x0) const
{
    glm::vec4 s = sample(m_slope, x0);
    float jx = std::max(1.0f + m_p.choppiness * s.z, 0.2f);
    float jz = std::max(1.0f + m_p.choppiness * s.w, 0.2f);
    return glm::normalize(glm::vec3(-s.x / jx, 1.0f, -s.y / jz));
}
