#include "OceanGrid.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

void OceanGrid::build(int cells, float extent, float centerSpacing)
{
    release();
    m_cells = cells;
    m_extent = extent;
    m_centerSpacing = centerSpacing;

    const int half = cells / 2;
    const float du = 1.0f / float(half);
    const float c = centerSpacing / du;  // slope of the mapping at u = 0
    const float d = extent - c;

    auto map = [&](float u) {
        float a = std::fabs(u);
        float v = c * a + d * std::pow(a, 6.0f);
        return u < 0.0f ? -v : v;
    };
    auto slope = [&](float u) {
        float a = std::fabs(u);
        return c + 6.0f * d * std::pow(a, 5.0f);
    };

    const int n = cells + 1;
    std::vector<float> verts;
    verts.reserve(size_t(n) * n * 3);
    for (int j = 0; j < n; ++j) {
        float uz = -1.0f + j * du;
        for (int i = 0; i < n; ++i) {
            float ux = -1.0f + i * du;
            verts.push_back(map(ux));
            verts.push_back(map(uz));
            verts.push_back(std::max(slope(ux), slope(uz)) * du);
        }
    }

    std::vector<uint32_t> idx;
    idx.reserve(size_t(cells) * cells * 6);
    for (int j = 0; j < cells; ++j) {
        for (int i = 0; i < cells; ++i) {
            uint32_t a = j * n + i;
            uint32_t b = a + 1;
            uint32_t c2 = a + n;
            uint32_t d2 = c2 + 1;
            // counter-clockwise seen from above (+Y)
            idx.insert(idx.end(), {a, c2, b, b, c2, d2});
        }
    }
    m_indexCount = idx.size();

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ebo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(uint32_t), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glBindVertexArray(0);
}

void OceanGrid::draw() const
{
    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, GLsizei(m_indexCount), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

void OceanGrid::release()
{
    if (m_ebo) glDeleteBuffers(1, &m_ebo);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    m_vao = m_vbo = m_ebo = 0;
    m_indexCount = 0;
}
