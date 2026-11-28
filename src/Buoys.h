#pragma once

#include "Shader.h"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

// Floating marker buoys. Each one is tied to a water particle (its rest
// position x0) and follows that particle's orbit, then eases its height and
// tilt towards the surface so it looks like it has some mass.
class Buoys {
public:
    // sampler(x0) -> displacement (xyz) and surface normal
    using Sampler = std::function<void(glm::vec2 x0, glm::vec3& disp, glm::vec3& normal)>;

    ~Buoys();
    bool init();
    bool reloadShader() { return m_shader.reload(); }

    void scatter(int count, glm::vec2 center, unsigned seed);
    void update(float dt, const Sampler& sample);
    Shader& shader() { return m_shader; }
    void draw(float time);  // shader uniforms other than the model matrix must be set first

    int count() const { return int(m_items.size()); }

private:
    struct Item {
        glm::vec2 anchor;
        glm::vec3 pos;
        glm::vec3 up{0, 1, 0};
        float yaw = 0.0f;
        float blinkPhase = 0.0f;
        bool settled = false;
    };

    void buildMesh();

    std::vector<Item> m_items;
    Shader m_shader;
    GLuint m_vao = 0, m_vbo = 0;
    GLsizei m_vertexCount = 0;
};
