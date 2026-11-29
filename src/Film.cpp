#include "Film.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>

const FilmFormat kFilmFormats[] = {
    {"Super 16", 12.52f},
    {"35mm", 36.0f},
    {"65mm", 52.48f},
    {"6x7 (120)", 70.0f},
};
const int kFilmFormatCount = int(sizeof(kFilmFormats) / sizeof(kFilmFormats[0]));

namespace {

constexpr int kNoiseSize = 512;

// spektrafilm defaults (runtime/params_schema.py)
const glm::vec3 kHalationStrength(0.05f, 0.015f, 0.0f);  // R, G, B layers
constexpr float kHalationSigmaUM = 65.0f;                 // first bounce

GLuint makeTexture2D(int w, int h, GLenum internal, GLenum filter)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

GLuint makeFbo(GLuint tex)
{
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    return f;
}

} // namespace

FilmPass::~FilmPass()
{
    releaseTargets();
    for (auto& st : m_stocks) {
        glDeleteTextures(1, &st.lut);
        glDeleteTextures(1, &st.curve);
    }
    if (m_noise) glDeleteTextures(1, &m_noise);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
}

bool FilmPass::init(const std::string& assetDir)
{
    glGenVertexArrays(1, &m_vao);

    // --- film stocks baked by tools/bake_film.py -----------------------------
    std::ifstream list(assetDir + "/stocks.txt");
    std::string line;
    while (std::getline(list, line)) {
        size_t bar = line.find('|');
        if (bar == std::string::npos) continue;
        Stock st;
        st.slug = line.substr(0, bar);
        st.label = line.substr(bar + 1);
        if (!st.label.empty() && st.label.back() == '\r') st.label.pop_back();
        if (loadStock(assetDir + "/" + st.slug, st))
            m_stocks.push_back(st);
    }
    if (m_stocks.empty())
        std::fprintf(stderr, "[film] no film stocks found in %s; film mode disabled\n", assetDir.c_str());
    else
        std::printf("[film] loaded %d stocks from %s\n", int(m_stocks.size()), assetDir.c_str());

    // --- grain noise: unit Gaussian per layer, blurred like spektrafilm -----
    // (grain.blur = 0.65 px), then rescaled back to unit variance. The blur
    // lowers the physical noise level; m_noiseBlurGain keeps that factor.
    const int n = kNoiseSize;
    std::mt19937 rng(1234);
    std::normal_distribution<float> gauss(0.0f, 1.0f);
    std::vector<float> raw(size_t(n) * n * 3), tmp(raw.size()), out(raw.size());
    for (auto& v : raw) v = gauss(rng);

    const float sigma = 0.65f;
    float k[5], ksum = 0.0f;
    for (int i = -2; i <= 2; ++i) ksum += k[i + 2] = std::exp(-0.5f * i * i / (sigma * sigma));
    for (float& v : k) v /= ksum;
    auto at = [n](int x, int y) { return ((size_t((y + n) % n) * n) + size_t((x + n) % n)) * 3; };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            for (int c = 0; c < 3; ++c) {
                float s = 0.0f;
                for (int i = -2; i <= 2; ++i) s += k[i + 2] * raw[at(x + i, y) + c];
                tmp[at(x, y) + c] = s;
            }
    double var = 0.0;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            for (int c = 0; c < 3; ++c) {
                float s = 0.0f;
                for (int i = -2; i <= 2; ++i) s += k[i + 2] * tmp[at(x, y + i) + c];
                out[at(x, y) + c] = s;
                var += double(s) * s;
            }
    float sd = float(std::sqrt(var / double(out.size())));
    m_noiseBlurGain = sd;  // raw noise had unit variance
    std::vector<float> rgba(size_t(n) * n * 4, 0.0f);
    for (size_t i = 0; i < size_t(n) * n; ++i)
        for (int c = 0; c < 3; ++c) rgba[i * 4 + c] = out[i * 3 + c] / sd;

    glGenTextures(1, &m_noise);
    glBindTexture(GL_TEXTURE_2D, m_noise);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, n, n, 0, GL_RGBA, GL_FLOAT, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    return reloadShaders();
}

bool FilmPass::reloadShaders()
{
    bool ok = m_blur.load("fullscreen.vert", "blur.frag");
    ok = m_final.load("fullscreen.vert", "film.frag") && ok;
    return ok;
}

int FilmPass::findStock(const std::string& slug) const
{
    for (int i = 0; i < int(m_stocks.size()); ++i)
        if (m_stocks[i].slug == slug) return i;
    return -1;
}

bool FilmPass::loadStock(const std::string& dir, Stock& st)
{
    // .cube (Adobe): header lines, then size^3 RGB rows with red changing fastest
    std::ifstream cube(dir + "/lut.cube");
    if (!cube) {
        std::fprintf(stderr, "[film] missing %s/lut.cube\n", dir.c_str());
        return false;
    }
    int size = 0;
    std::vector<float> data;
    std::string line;
    while (std::getline(cube, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("LUT_3D_SIZE", 0) == 0) {
            size = std::atoi(line.c_str() + 11);
            data.reserve(size_t(size) * size * size * 3);
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(line[0]))) continue;  // TITLE, DOMAIN_*
        std::istringstream ss(line);
        float r, g, b;
        if (ss >> r >> g >> b) data.insert(data.end(), {r, g, b});
    }
    if (size < 2 || data.size() != size_t(size) * size * size * 3) {
        std::fprintf(stderr, "[film] bad cube in %s\n", dir.c_str());
        return false;
    }
    glGenTextures(1, &st.lut);
    glBindTexture(GL_TEXTURE_3D, st.lut);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGB32F, size, size, size, 0, GL_RGB, GL_FLOAT, data.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_3D, 0);

    // characteristic curves: "log10E dR dG dB" per line, evenly spaced in log E
    std::ifstream cf(dir + "/curve.txt");
    std::vector<glm::vec4> curve;
    float le, r, g, b;
    while (std::getline(cf, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        if (ss >> le >> r >> g >> b) {
            if (curve.empty()) st.logMin = le;
            st.logMax = le;
            curve.emplace_back(r, g, b, 0.0f);
            st.dmax = glm::max(curve.size() == 1 ? glm::vec3(0.0f) : st.dmax, glm::vec3(r, g, b));
        }
    }
    if (curve.size() < 2) {
        std::fprintf(stderr, "[film] bad curve.txt in %s\n", dir.c_str());
        return false;
    }
    glGenTextures(1, &st.curve);
    glBindTexture(GL_TEXTURE_2D, st.curve);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, GLsizei(curve.size()), 1, 0, GL_RGBA, GL_FLOAT, curve.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void FilmPass::createTargets(int w, int h)
{
    releaseTargets();
    m_w = w;
    m_h = h;

    // 4x MSAA HDR scene target
    glGenFramebuffers(1, &m_msFbo);
    glGenRenderbuffers(1, &m_msColor);
    glGenRenderbuffers(1, &m_msDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA16F, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_msColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_msDepth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::fprintf(stderr, "[film] MSAA framebuffer incomplete\n");

    // resolved scene, with mips so the shader can read the average for auto exposure
    m_sceneTex = makeTexture2D(w, h, GL_RGBA16F, GL_LINEAR_MIPMAP_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    m_sceneFbo = makeFbo(m_sceneTex);
    m_sceneMips = 1 + int(std::floor(std::log2(float(std::max(w, h)))));

    m_tmpTex = makeTexture2D(w, h, GL_RGBA16F, GL_LINEAR);
    m_tmpFbo = makeFbo(m_tmpTex);
    for (int i = 0; i < 3; ++i) {
        m_haloTex[i] = makeTexture2D(w, h, GL_RGBA16F, GL_LINEAR);
        m_haloFbo[i] = makeFbo(m_haloTex[i]);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void FilmPass::releaseTargets()
{
    GLuint fbos[] = {m_msFbo, m_sceneFbo, m_tmpFbo, m_haloFbo[0], m_haloFbo[1], m_haloFbo[2]};
    GLuint texs[] = {m_sceneTex, m_tmpTex, m_haloTex[0], m_haloTex[1], m_haloTex[2]};
    GLuint rbs[] = {m_msColor, m_msDepth};
    for (GLuint f : fbos) if (f) glDeleteFramebuffers(1, &f);
    for (GLuint t : texs) if (t) glDeleteTextures(1, &t);
    for (GLuint r : rbs) if (r) glDeleteRenderbuffers(1, &r);
    m_msFbo = m_sceneFbo = m_tmpFbo = m_msColor = m_msDepth = m_sceneTex = m_tmpTex = 0;
    for (int i = 0; i < 3; ++i) m_haloFbo[i] = m_haloTex[i] = 0;
}

void FilmPass::beginScene(int width, int height)
{
    if (width != m_w || height != m_h) createTargets(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msFbo);
    glViewport(0, 0, width, height);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void FilmPass::endScene()
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_sceneFbo);
    glBlitFramebuffer(0, 0, m_w, m_h, 0, 0, m_w, m_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, m_sceneTex);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void FilmPass::blur(GLuint src, GLuint dstFbo, GLuint tmpFbo, GLuint tmpTex, float sigmaPx)
{
    m_blur.use();
    m_blur.set("uSource", 0);
    m_blur.set("uSigma", sigmaPx);
    glActiveTexture(GL_TEXTURE0);

    glBindFramebuffer(GL_FRAMEBUFFER, tmpFbo);
    glBindTexture(GL_TEXTURE_2D, src);
    m_blur.set("uDir", glm::vec2(1.0f, 0.0f));
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, dstFbo);
    glBindTexture(GL_TEXTURE_2D, tmpTex);
    m_blur.set("uDir", glm::vec2(0.0f, 1.0f));
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void FilmPass::present(const FilmSettings& s, int mode, int frameIndex)
{
    if (mode == 0 && m_stocks.empty()) mode = 1;
    const FilmFormat& fmt = kFilmFormats[std::clamp(s.format, 0, kFilmFormatCount - 1)];
    const float pixelUM = fmt.widthMM * 1000.0f / float(std::max(m_w, m_h));

    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(m_vao);
    glViewport(0, 0, m_w, m_h);

    // Halation: light that passes the emulsion, reflects off the film base and
    // comes back. spektrafilm models N bounces as Gaussians of width
    // sigma*sqrt(k); blurring the previous bounce by sigma again gives exactly
    // that, so each bounce costs one separable blur.
    const bool halation = mode == 0 && s.halation && s.halationAmount > 0.0f;
    if (halation) {
        float sigmaPx = kHalationSigmaUM / pixelUM;
        blur(m_sceneTex, m_haloFbo[0], m_tmpFbo, m_tmpTex, sigmaPx);
        blur(m_haloTex[0], m_haloFbo[1], m_tmpFbo, m_tmpTex, sigmaPx);
        blur(m_haloTex[1], m_haloFbo[2], m_tmpFbo, m_tmpTex, sigmaPx);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_w, m_h);
    m_final.use();
    m_final.set("uMode", mode);
    m_final.set("uScene", 0);
    m_final.set("uHalo0", 1);
    m_final.set("uHalo1", 2);
    m_final.set("uHalo2", 3);
    m_final.set("uLut", 4);
    m_final.set("uCurve", 5);
    m_final.set("uNoise", 6);
    m_final.set("uSceneMaxLod", float(m_sceneMips - 1));
    m_final.set("uAutoExposure", s.autoExposure ? 1 : 0);
    m_final.set("uExposureEV", s.exposureEV);
    m_final.set("uHalation", halation ? 1 : 0);
    m_final.set("uHalationStrength", kHalationStrength * s.halationAmount);
    m_final.set("uGrain", (mode == 0 && s.grain && s.grainAmount > 0.0f) ? 1 : 0);
    m_final.set("uGrainAmount", s.grainAmount * m_noiseBlurGain);
    m_final.set("uPixelUM", pixelUM);

    // move the grain pattern every frame, like a new frame of film
    std::mt19937 rng(unsigned(frameIndex) * 2654435761u);
    m_final.set("uNoiseOffset", glm::vec2(float(rng() % kNoiseSize), float(rng() % kNoiseSize)));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_sceneTex);
    for (int i = 0; i < 3; ++i) {
        glActiveTexture(GL_TEXTURE1 + i);
        glBindTexture(GL_TEXTURE_2D, m_haloTex[i]);
    }
    if (!m_stocks.empty()) {
        const Stock& st = m_stocks[std::clamp(s.stock, 0, int(m_stocks.size()) - 1)];
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_3D, st.lut);
        glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_2D, st.curve);
        m_final.set("uCurveRange", glm::vec2(st.logMin, st.logMax));
        m_final.set("uDmax", st.dmax);
    }
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, m_noise);
    glActiveTexture(GL_TEXTURE0);

    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}
