// Вспомогательные классы для работы с OpenGL: шейдеры, текстуры, сетки.
#pragma once
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

// Шейдерная программа из вершинного и фрагментного шейдера.
class Shader {
public:
    GLuint id = 0;
    bool load(const std::string& vertPath, const std::string& fragPath);
    void use() const { glUseProgram(id); }
    GLint loc(const char* name) const { return glGetUniformLocation(id, name); }
    void setInt(const char* n, int v) const { glUniform1i(loc(n), v); }
    void setFloat(const char* n, float v) const { glUniform1f(loc(n), v); }
    void setVec2(const char* n, const glm::vec2& v) const { glUniform2fv(loc(n), 1, &v[0]); }
    void setVec3(const char* n, const glm::vec3& v) const { glUniform3fv(loc(n), 1, &v[0]); }
    void setMat3(const char* n, const glm::mat3& m) const { glUniformMatrix3fv(loc(n), 1, GL_FALSE, &m[0][0]); }
    void setMat4(const char* n, const glm::mat4& m) const { glUniformMatrix4fv(loc(n), 1, GL_FALSE, &m[0][0]); }
};

// Вершина: позиция, нормаль, текстурные координаты.
struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
};

// Сетка в видеопамяти (VAO + VBO + EBO).
class Mesh {
public:
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
    void upload(const std::vector<Vertex>& v, const std::vector<unsigned>& idx);
    void draw() const;
};

// Генераторы примитивов. Все размеры в метрах (1 единица сцены = 1 м).
namespace shapes {
// Параллелепипед с центром основания в начале координат.
// tile — размер плитки текстуры в метрах (u, v); 0 — растянуть 0..1 на грань.
// faces — битовая маска граней: 1 +X, 2 -X, 4 +Y, 8 -Y, 16 +Z, 32 -Z.
Mesh box(float sx, float sy, float sz, glm::vec2 tile = {0, 0}, int faces = 63);
// Горизонтальный прямоугольник в плоскости XZ (нормаль +Y) с центром в начале координат.
Mesh plane(float sx, float sz, float uRepeat, float vRepeat);
// Цилиндр вдоль оси Y, основание в начале координат.
Mesh cylinder(float r, float h, int seg, bool caps = true, float uRepeat = 1.0f);
// Сфера с центром в начале координат.
Mesh sphere(float r, int seg, int rings);
// Конус вдоль оси Y, основание в начале координат.
Mesh cone(float r, float h, int seg);
// Треугольная призма (двускатная крыша): ширина по X, высота конька, длина по Z.
Mesh prism(float sx, float h, float sz, glm::vec2 tile);
}  // namespace shapes

GLuint loadTexture(const std::string& path, bool repeat = true);
GLuint whiteTexture();
GLuint loadCubemap(const std::string& dir);
std::string readFile(const std::string& path);
