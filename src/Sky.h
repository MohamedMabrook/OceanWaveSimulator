#pragma once

#include "Shader.h"

#include <glm/glm.hpp>

// Everything the sky / lighting needs for one frame.
struct SkyState {
    glm::vec3 sunDir{0, 1, 0};
    glm::vec3 moonDir{0, -1, 0};
    glm::vec3 sunColor{1.0f};     // sun radiance before horizon fade
    glm::vec3 lightDir{0, 1, 0};  // whichever of sun/moon lights the water
    glm::vec3 lightColor{1.0f};
    float night = 0.0f;           // 0 = day, 1 = full night
    float cloudCover = 0.45f;
    float cloudTime = 0.0f;
};

// Computes the sun/moon position for a time of day (hours) and azimuth (deg).
SkyState computeSkyState(float hours, float azimuthDeg);

// Procedural sky rendered into a cube map each frame (so the day/night cycle and
// drifting clouds also show up in the water reflections), plus the background pass.
class Sky {
public:
    ~Sky();
    bool init(int faceSize);
    bool reloadShaders();

    void render(const SkyState& s);  // regenerate the 6 faces + mipmaps
    void drawBackground(const glm::mat4& invViewProj, const glm::vec3& camPos, float exposure);

    GLuint cubemap() const { return m_cube; }
    int mipLevels() const { return m_mips; }

private:
    Shader m_gen, m_bg;
    GLuint m_cube = 0, m_fbo = 0, m_emptyVao = 0;
    int m_size = 0, m_mips = 1;
};
