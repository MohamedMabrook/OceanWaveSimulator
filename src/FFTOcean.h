#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <complex>
#include <vector>

struct FFTParams {
    int   N          = 128;     // grid resolution (power of two)
    float patch      = 250.0f;  // metres covered by one tile
    float windSpeed  = 9.0f;
    float windDir    = 35.0f;   // degrees
    float height     = 1.0f;    // multiplier on the wind-derived wave height
    float choppiness = 1.2f;    // horizontal displacement scale (lambda in Tessendorf)
    unsigned seed    = 7;

    bool spectrumEquals(const FFTParams& o) const
    {
        return N == o.N && patch == o.patch && windSpeed == o.windSpeed &&
               windDir == o.windDir && height == o.height && seed == o.seed;
    }
};

// Tessendorf-style statistical ocean. A Phillips spectrum is sampled once,
// then every frame it is advanced in time and brought back to the spatial
// domain with inverse FFTs (done on the CPU, 4 transforms in parallel).
// Results are uploaded into two tiling RGBA32F textures:
//   displacement: (Dx, height, Dz, jacobian)
//   slope:        (dh/dx, dh/dz, dDx/dx, dDz/dz)
class FFTOcean {
public:
    ~FFTOcean();

    void configure(const FFTParams& p);
    void update(float time);

    GLuint displacementTexture() const { return m_texDisp; }
    GLuint slopeTexture() const { return m_texSlope; }
    float patchSize() const { return m_p.patch; }
    int size() const { return m_p.N; }
    float choppiness() const { return m_p.choppiness; }
    float lastUpdateMs() const { return m_lastMs; }
    float rmsHeight() const { return m_rms; }
    float minJacobian() const { return m_minJ; }

    // CPU sampling (bilinear, tiled) of the last update, chop already applied.
    glm::vec3 displacement(glm::vec2 x0) const;
    glm::vec3 normal(glm::vec2 x0) const;

private:
    void buildSpectrum();
    void allocateTextures();
    glm::vec4 sample(const std::vector<glm::vec4>& f, glm::vec2 x0) const;

    FFTParams m_p;
    bool m_ready = false;

    std::vector<std::complex<float>> m_h0, m_h0MinusConj;
    std::vector<float> m_omega;
    std::vector<std::complex<float>> m_work[4];
    std::vector<glm::vec4> m_disp, m_slope;

    GLuint m_texDisp = 0, m_texSlope = 0;
    float m_lastMs = 0.0f;
    float m_rms = 0.0f;
    float m_minJ = 1.0f;
};
