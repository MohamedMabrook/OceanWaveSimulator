#include "Shader.h"

#include <glm/gtc/type_ptr.hpp>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

std::string g_shaderDir = "shaders";

namespace {

bool readSource(const std::string& file, std::string& out, int depth = 0)
{
    if (depth > 8) {
        std::fprintf(stderr, "[shader] include depth exceeded at %s\n", file.c_str());
        return false;
    }
    std::ifstream in(g_shaderDir + "/" + file);
    if (!in) {
        std::fprintf(stderr, "[shader] cannot open %s/%s\n", g_shaderDir.c_str(), file.c_str());
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        size_t p = line.find("#include");
        if (p != std::string::npos && line.find_first_not_of(" \t") == p) {
            size_t a = line.find('"', p);
            size_t b = line.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos) {
                std::fprintf(stderr, "[shader] bad include in %s: %s\n", file.c_str(), line.c_str());
                return false;
            }
            if (!readSource(line.substr(a + 1, b - a - 1), out, depth + 1))
                return false;
            out += "\n";
        } else {
            out += line;
            out += "\n";
        }
    }
    return true;
}

GLuint compile(GLenum type, const std::string& src, const std::string& name)
{
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len + 1);
        glGetShaderInfoLog(s, len, nullptr, log.data());
        std::fprintf(stderr, "[shader] %s failed to compile:\n%s\n", name.c_str(), log.data());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

} // namespace

Shader::~Shader()
{
    if (m_id) glDeleteProgram(m_id);
}

bool Shader::load(const std::string& vertFile, const std::string& fragFile)
{
    m_vertFile = vertFile;
    m_fragFile = fragFile;
    return reload();
}

bool Shader::reload()
{
    std::string vsrc, fsrc;
    if (!readSource(m_vertFile, vsrc) || !readSource(m_fragFile, fsrc))
        return false;

    GLuint vs = compile(GL_VERTEX_SHADER, vsrc, m_vertFile);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsrc, m_fragFile);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len + 1);
        glGetProgramInfoLog(prog, len, nullptr, log.data());
        std::fprintf(stderr, "[shader] link failed (%s + %s):\n%s\n",
                     m_vertFile.c_str(), m_fragFile.c_str(), log.data());
        glDeleteProgram(prog);
        return false;
    }

    if (m_id) glDeleteProgram(m_id);
    m_id = prog;
    m_locations.clear();
    return true;
}

GLint Shader::location(const char* name)
{
    auto it = m_locations.find(name);
    if (it != m_locations.end()) return it->second;
    GLint loc = glGetUniformLocation(m_id, name);
    m_locations.emplace(name, loc);
    return loc;
}

void Shader::set(const char* n, int v)               { glUniform1i(location(n), v); }
void Shader::set(const char* n, float v)             { glUniform1f(location(n), v); }
void Shader::set(const char* n, const glm::vec2& v)  { glUniform2fv(location(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::vec3& v)  { glUniform3fv(location(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::vec4& v)  { glUniform4fv(location(n), 1, glm::value_ptr(v)); }
void Shader::set(const char* n, const glm::mat4& m)  { glUniformMatrix4fv(location(n), 1, GL_FALSE, glm::value_ptr(m)); }
void Shader::setArray(const char* n, const glm::vec4* v, int count)
{
    glUniform4fv(location(n), count, glm::value_ptr(v[0]));
}
