#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <unordered_map>

// Folder that shader files are loaded from (set once in main).
extern std::string g_shaderDir;

// Small GLSL program wrapper. Supports `#include "file.glsl"` lines so the
// wave functions can be shared between the vertex and fragment stages.
class Shader {
public:
    ~Shader();

    bool load(const std::string& vertFile, const std::string& fragFile);
    bool reload();  // keeps the old program if the new one fails to compile

    void use() const { glUseProgram(m_id); }
    GLuint id() const { return m_id; }

    void set(const char* name, int v);
    void set(const char* name, float v);
    void set(const char* name, const glm::vec2& v);
    void set(const char* name, const glm::vec3& v);
    void set(const char* name, const glm::vec4& v);
    void set(const char* name, const glm::mat4& m);
    void setArray(const char* name, const glm::vec4* v, int count);

private:
    GLint location(const char* name);

    GLuint m_id = 0;
    std::string m_vertFile, m_fragFile;
    std::unordered_map<std::string, GLint> m_locations;
};
