#include "Sky.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr float kPi = 3.14159265358979f;

float smoothstep(float a, float b, float x)
{
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

SkyState computeSkyState(float hours, float azimuthDeg)
{
    SkyState s;
    // 6h sunrise, 12h highest, 18h sunset. The arc is tilted so the sun
    // peaks at ~62 degrees instead of passing straight overhead.
    float a = (hours - 6.0f) / 24.0f * 2.0f * kPi;
    float az = azimuthDeg * kPi / 180.0f;
    glm::vec3 east(std::sin(az), 0.0f, std::cos(az));
    glm::vec3 north(std::cos(az), 0.0f, -std::sin(az));
    glm::vec3 arcUp = glm::normalize(glm::vec3(0, 0.88f, 0) + 0.47f * north);
    s.sunDir = glm::normalize(std::cos(a) * east + std::sin(a) * arcUp);
    s.moonDir = glm::normalize(-s.sunDir + glm::vec3(0.0f, 0.15f, 0.0f));

    float h = s.sunDir.y;
    glm::vec3 low(1.0f, 0.40f, 0.14f), high(1.0f, 0.95f, 0.88f);
    s.sunColor = glm::mix(low, high, smoothstep(0.0f, 0.45f, h)) * 3.2f;

    float sunVis = smoothstep(-0.03f, 0.08f, h);
    float moonVis = smoothstep(-0.03f, 0.12f, s.moonDir.y);
    if (h > -0.02f) {
        s.lightDir = s.sunDir;
        s.lightColor = s.sunColor * sunVis;
    } else {
        s.lightDir = s.moonDir;
        s.lightColor = glm::vec3(0.32f, 0.38f, 0.52f) * 0.35f * moonVis;
    }
    s.night = 1.0f - smoothstep(-0.20f, 0.04f, h);
    return s;
}

Sky::~Sky()
{
    if (m_cube) glDeleteTextures(1, &m_cube);
    if (m_fbo) glDeleteFramebuffers(1, &m_fbo);
    if (m_emptyVao) glDeleteVertexArrays(1, &m_emptyVao);
}

bool Sky::init(int faceSize)
{
    m_size = faceSize;
    m_mips = 1;
    while ((faceSize >> m_mips) > 0) ++m_mips;

    glGenTextures(1, &m_cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cube);
    for (int f = 0; f < 6; ++f)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA16F, faceSize, faceSize, 0,
                     GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    glGenFramebuffers(1, &m_fbo);
    glGenVertexArrays(1, &m_emptyVao);
    return reloadShaders();
}

bool Sky::reloadShaders()
{
    bool ok = m_gen.load("fullscreen.vert", "sky_gen.frag");
    ok = m_bg.load("fullscreen.vert", "skybox.frag") && ok;
    return ok;
}

void Sky::render(const SkyState& s)
{
    GLint prevFbo = 0, vp[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, vp);

    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glViewport(0, 0, m_size, m_size);
    glDisable(GL_DEPTH_TEST);

    m_gen.use();
    m_gen.set("uSize", float(m_size));
    m_gen.set("uSunDir", s.sunDir);
    m_gen.set("uMoonDir", s.moonDir);
    m_gen.set("uSunColor", s.sunColor);
    m_gen.set("uNight", s.night);
    m_gen.set("uCloudCover", s.cloudCover);
    m_gen.set("uCloudTime", s.cloudTime);
    glBindVertexArray(m_emptyVao);
    for (int f = 0; f < 6; ++f) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, m_cube, 0);
        m_gen.set("uFace", f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindVertexArray(0);

    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cube);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glEnable(GL_DEPTH_TEST);
}

void Sky::drawBackground(const glm::mat4& invViewProj, const glm::vec3& camPos, float exposure)
{
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    m_bg.use();
    m_bg.set("uInvViewProj", invViewProj);
    m_bg.set("uCamPos", camPos);
    m_bg.set("uExposure", exposure);
    m_bg.set("uSky", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cube);
    glBindVertexArray(m_emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}
