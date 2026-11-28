#pragma once

#include <glad/glad.h>

#include <cstddef>

// A square grid of (cells x cells) quads centred on the origin.
//
// Vertices are packed tightly near the centre and spread out towards the edge:
//     x = sign(u) * (c*|u| + (R - c)*|u|^6),   u in [-1, 1]
// so the camera (which the grid follows) always has ~0.4 m detail close by
// while the far edge still reaches R metres. Each vertex also stores its local
// spacing so the vertex shader can drop waves that the grid can't represent.
class OceanGrid {
public:
    ~OceanGrid() { release(); }

    void build(int cells, float extent, float centerSpacing);
    void draw() const;
    void release();

    int cells() const { return m_cells; }
    float extent() const { return m_extent; }
    float centerSpacing() const { return m_centerSpacing; }
    size_t triangleCount() const { return m_indexCount / 3; }

private:
    GLuint m_vao = 0, m_vbo = 0, m_ebo = 0;
    size_t m_indexCount = 0;
    int m_cells = 0;
    float m_extent = 0.0f;
    float m_centerSpacing = 0.0f;
};
