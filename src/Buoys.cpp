#include "Buoys.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>

namespace {

constexpr float kPi = 3.14159265358979f;

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 color;
    float emissive;
};

struct ProfilePoint {
    float r, y;
    glm::vec3 color;  // colour of the band from this point to the next one
    float emissive;
};

// Revolve a 2D profile (radius, height) around the Y axis. Each band gets its
// own normals so the edges between parts stay crisp.
void lathe(const std::vector<ProfilePoint>& prof, int segments, glm::vec3 offset,
           std::vector<Vertex>& out)
{
    for (size_t p = 0; p + 1 < prof.size(); ++p) {
        const auto& a = prof[p];
        const auto& b = prof[p + 1];
        glm::vec2 t(b.r - a.r, b.y - a.y);
        glm::vec2 n2 = glm::normalize(glm::vec2(t.y, -t.x));  // outward in (r, y)
        for (int s = 0; s < segments; ++s) {
            float a0 = 2.0f * kPi * s / segments, a1 = 2.0f * kPi * (s + 1) / segments;
            glm::vec3 d0(std::cos(a0), 0, std::sin(a0)), d1(std::cos(a1), 0, std::sin(a1));
            glm::vec3 n0 = glm::normalize(d0 * n2.x + glm::vec3(0, n2.y, 0));
            glm::vec3 n1 = glm::normalize(d1 * n2.x + glm::vec3(0, n2.y, 0));
            Vertex v00{offset + d0 * a.r + glm::vec3(0, a.y, 0), n0, a.color, a.emissive};
            Vertex v10{offset + d1 * a.r + glm::vec3(0, a.y, 0), n1, a.color, a.emissive};
            Vertex v01{offset + d0 * b.r + glm::vec3(0, b.y, 0), n0, a.color, a.emissive};
            Vertex v11{offset + d1 * b.r + glm::vec3(0, b.y, 0), n1, a.color, a.emissive};
            out.insert(out.end(), {v00, v01, v10, v10, v01, v11});
        }
    }
}

} // namespace

Buoys::~Buoys()
{
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
}

bool Buoys::init()
{
    buildMesh();
    return m_shader.load("buoy.vert", "buoy.frag");
}

void Buoys::buildMesh()
{
    const glm::vec3 red(0.55f, 0.06f, 0.04f);
    const glm::vec3 darkRed(0.22f, 0.04f, 0.03f);
    const glm::vec3 white(0.75f, 0.74f, 0.70f);
    const glm::vec3 yellow(0.80f, 0.55f, 0.06f);
    const glm::vec3 grey(0.10f, 0.10f, 0.11f);
    const glm::vec3 lamp(1.0f, 0.55f, 0.15f);

    std::vector<ProfilePoint> hull = {
        {0.00f, -1.10f, darkRed, 0}, {0.45f, -1.10f, darkRed, 0}, {0.85f, -0.50f, darkRed, 0},
        {0.92f, 0.05f, white, 0},    {0.92f, 0.32f, red, 0},      {0.92f, 0.45f, red, 0},
        {0.55f, 0.60f, red, 0},      {0.00f, 0.62f, red, 0},
    };
    std::vector<ProfilePoint> tower = {
        {0.00f, 0.60f, yellow, 0}, {0.16f, 0.60f, yellow, 0}, {0.16f, 1.10f, red, 0},
        {0.16f, 1.55f, yellow, 0}, {0.16f, 1.90f, grey, 0},   {0.34f, 1.92f, grey, 0},
        {0.34f, 2.00f, grey, 0},   {0.00f, 2.02f, grey, 0},
    };
    std::vector<ProfilePoint> light;
    for (int i = 0; i <= 8; ++i) {
        float a = -0.5f * kPi + kPi * i / 8.0f;
        light.push_back({0.13f * std::cos(a), 0.13f * std::sin(a), lamp, 1.0f});
    }

    std::vector<Vertex> verts;
    lathe(hull, 28, glm::vec3(0), verts);
    lathe(tower, 16, glm::vec3(0), verts);
    lathe(light, 12, glm::vec3(0, 2.15f, 0), verts);
    m_vertexCount = GLsizei(verts.size());

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, emissive));
    glBindVertexArray(0);
}

void Buoys::scatter(int count, glm::vec2 center, unsigned seed)
{
    m_items.clear();
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        // loose line of channel markers running away from the start view
        Item it;
        float along = 18.0f + i * 22.0f + u(rng) * 8.0f;
        float side = (i % 2 == 0 ? -1.0f : 1.0f) * (10.0f + u(rng) * 10.0f);
        it.anchor = center + glm::vec2(side, -along);
        it.yaw = u(rng) * 2.0f * kPi;
        it.blinkPhase = u(rng);
        m_items.push_back(it);
    }
}

void Buoys::update(float dt, const Sampler& sample)
{
    float kHeight = 1.0f - std::exp(-dt * 6.0f);
    float kTilt = 1.0f - std::exp(-dt * 2.5f);
    for (auto& it : m_items) {
        glm::vec3 disp, n;
        sample(it.anchor, disp, n);
        glm::vec3 target(it.anchor.x + disp.x, disp.y, it.anchor.y + disp.z);
        if (!it.settled) {
            it.pos = target;
            it.up = n;
            it.settled = true;
        } else {
            it.pos.x = target.x;
            it.pos.z = target.z;
            it.pos.y += (target.y - it.pos.y) * kHeight;
            it.up = glm::normalize(glm::mix(it.up, n, kTilt));
        }
    }
}

void Buoys::draw(float time)
{
    glBindVertexArray(m_vao);
    for (const auto& it : m_items) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), it.pos);
        glm::vec3 up(0, 1, 0);
        glm::vec3 axis = glm::cross(up, it.up);
        float s = glm::length(axis);
        if (s > 1e-5f) {
            float ang = std::atan2(s, glm::dot(up, it.up));
            m = glm::rotate(m, ang, axis / s);
        }
        m = glm::rotate(m, it.yaw, up);
        m_shader.set("uModel", m);
        // short flash every 4 seconds, offset per buoy
        float ph = std::fmod(time * 0.25f + it.blinkPhase, 1.0f);
        m_shader.set("uBlink", ph < 0.08f ? 1.0f : 0.0f);
        glDrawArrays(GL_TRIANGLES, 0, m_vertexCount);
    }
    glBindVertexArray(0);
}
