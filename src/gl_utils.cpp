#include "gl_utils.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::cerr << "Не удалось открыть файл: " << path << "\n";
        return {};
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static GLuint compile(GLenum type, const std::string& src, const std::string& name) {
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::cerr << "Ошибка компиляции " << name << ":\n" << log << "\n";
    }
    return s;
}

bool Shader::load(const std::string& vertPath, const std::string& fragPath) {
    GLuint vs = compile(GL_VERTEX_SHADER, readFile(vertPath), vertPath);
    GLuint fs = compile(GL_FRAGMENT_SHADER, readFile(fragPath), fragPath);
    id = glCreateProgram();
    glAttachShader(id, vs);
    glAttachShader(id, fs);
    glLinkProgram(id);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(id, sizeof(log), nullptr, log);
        std::cerr << "Ошибка компоновки программы:\n" << log << "\n";
        return false;
    }
    return true;
}

void Mesh::upload(const std::vector<Vertex>& v, const std::vector<unsigned>& idx) {
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Vertex), v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned), idx.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);
    count = (GLsizei)idx.size();
}

void Mesh::draw() const {
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
}

namespace shapes {

static const float PI = 3.14159265358979f;

// Добавляет четырёхугольник (две грани-треугольника) a-b-c-d против часовой стрелки.
static void quad(std::vector<Vertex>& v, std::vector<unsigned>& idx, glm::vec3 a, glm::vec3 b, glm::vec3 c,
                 glm::vec3 d, glm::vec3 n, glm::vec2 uvMax) {
    unsigned base = (unsigned)v.size();
    v.push_back({a, n, {0, 0}});
    v.push_back({b, n, {uvMax.x, 0}});
    v.push_back({c, n, {uvMax.x, uvMax.y}});
    v.push_back({d, n, {0, uvMax.y}});
    idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

Mesh box(float sx, float sy, float sz, glm::vec2 tile, int faces) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    float x = sx / 2, z = sz / 2;
    auto rep = [&](float w, float h) {
        return tile.x > 0 ? glm::vec2(w / tile.x, h / tile.y) : glm::vec2(1, 1);
    };
    if (faces & 16) quad(v, idx, {-x, 0, z}, {x, 0, z}, {x, sy, z}, {-x, sy, z}, {0, 0, 1}, rep(sx, sy));
    if (faces & 32) quad(v, idx, {x, 0, -z}, {-x, 0, -z}, {-x, sy, -z}, {x, sy, -z}, {0, 0, -1}, rep(sx, sy));
    if (faces & 1) quad(v, idx, {x, 0, z}, {x, 0, -z}, {x, sy, -z}, {x, sy, z}, {1, 0, 0}, rep(sz, sy));
    if (faces & 2) quad(v, idx, {-x, 0, -z}, {-x, 0, z}, {-x, sy, z}, {-x, sy, -z}, {-1, 0, 0}, rep(sz, sy));
    if (faces & 4) quad(v, idx, {-x, sy, z}, {x, sy, z}, {x, sy, -z}, {-x, sy, -z}, {0, 1, 0}, rep(sx, sz));
    if (faces & 8) quad(v, idx, {-x, 0, -z}, {x, 0, -z}, {x, 0, z}, {-x, 0, z}, {0, -1, 0}, rep(sx, sz));
    Mesh m;
    m.upload(v, idx);
    return m;
}

Mesh plane(float sx, float sz, float uRepeat, float vRepeat) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    float x = sx / 2, z = sz / 2;
    quad(v, idx, {-x, 0, z}, {x, 0, z}, {x, 0, -z}, {-x, 0, -z}, {0, 1, 0}, {uRepeat, vRepeat});
    Mesh m;
    m.upload(v, idx);
    return m;
}

Mesh cylinder(float r, float h, int seg, bool caps, float uRepeat) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    for (int i = 0; i <= seg; ++i) {
        float a = 2 * PI * i / seg;
        glm::vec3 n(std::cos(a), 0, std::sin(a));
        float u = uRepeat * (float)i / seg;
        v.push_back({n * r, n, {u, 0}});
        v.push_back({n * r + glm::vec3(0, h, 0), n, {u, 1}});
    }
    for (int i = 0; i < seg; ++i) {
        unsigned b = i * 2;
        idx.insert(idx.end(), {b, b + 1, b + 3, b, b + 3, b + 2});
    }
    if (caps) {
        for (int cap = 0; cap < 2; ++cap) {
            float y = cap ? h : 0;
            glm::vec3 n(0, cap ? 1.f : -1.f, 0);
            unsigned c = (unsigned)v.size();
            v.push_back({{0, y, 0}, n, {0.5f, 0.5f}});
            for (int i = 0; i <= seg; ++i) {
                float a = 2 * PI * i / seg;
                v.push_back({{std::cos(a) * r, y, std::sin(a) * r}, n,
                             {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
            }
            for (int i = 0; i < seg; ++i) {
                if (cap)
                    idx.insert(idx.end(), {c, c + 2 + i, c + 1 + i});
                else
                    idx.insert(idx.end(), {c, c + 1 + i, c + 2 + i});
            }
        }
    }
    Mesh m;
    m.upload(v, idx);
    return m;
}

Mesh sphere(float r, int seg, int rings) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    for (int j = 0; j <= rings; ++j) {
        float t = PI * j / rings;
        for (int i = 0; i <= seg; ++i) {
            float p = 2 * PI * i / seg;
            glm::vec3 n(std::sin(t) * std::cos(p), std::cos(t), std::sin(t) * std::sin(p));
            v.push_back({n * r, n, {2.0f * i / seg, 1.0f * j / rings}});
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            unsigned a = j * (seg + 1) + i, b = a + seg + 1;
            idx.insert(idx.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    Mesh m;
    m.upload(v, idx);
    return m;
}

Mesh cone(float r, float h, int seg) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    float k = r / h;
    for (int i = 0; i <= seg; ++i) {
        float a = 2 * PI * i / seg;
        glm::vec3 n = glm::normalize(glm::vec3(std::cos(a), k, std::sin(a)));
        v.push_back({{std::cos(a) * r, 0, std::sin(a) * r}, n, {2.0f * i / seg, 0}});
        v.push_back({{0, h, 0}, n, {2.0f * i / seg, 1}});
    }
    for (int i = 0; i < seg; ++i) {
        unsigned b = i * 2;
        idx.insert(idx.end(), {b, b + 1, b + 2});
    }
    unsigned c = (unsigned)v.size();
    v.push_back({{0, 0, 0}, {0, -1, 0}, {0.5f, 0.5f}});
    for (int i = 0; i <= seg; ++i) {
        float a = 2 * PI * i / seg;
        v.push_back({{std::cos(a) * r, 0, std::sin(a) * r}, {0, -1, 0}, {0.5f, 0.5f}});
    }
    for (int i = 0; i < seg; ++i) idx.insert(idx.end(), {c, c + 1 + i, c + 2 + i});
    Mesh m;
    m.upload(v, idx);
    return m;
}

Mesh prism(float sx, float h, float sz, glm::vec2 tile) {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    float x = sx / 2, z = sz / 2;
    float slope = std::sqrt(x * x + h * h);
    glm::vec3 nr = glm::normalize(glm::vec3(h, x, 0)), nl = glm::normalize(glm::vec3(-h, x, 0));
    glm::vec2 rep(sz / tile.x, slope / tile.y);
    quad(v, idx, {x, 0, z}, {x, 0, -z}, {0, h, -z}, {0, h, z}, nr, rep);
    quad(v, idx, {-x, 0, -z}, {-x, 0, z}, {0, h, z}, {0, h, -z}, nl, rep);
    // фронтоны
    for (int s = 0; s < 2; ++s) {
        float zz = s ? -z : z;
        glm::vec3 n(0, 0, s ? -1.f : 1.f);
        unsigned b = (unsigned)v.size();
        v.push_back({{-x, 0, zz}, n, {0, 0}});
        v.push_back({{x, 0, zz}, n, {sx / tile.x, 0}});
        v.push_back({{0, h, zz}, n, {sx / tile.x / 2, h / tile.y}});
        if (s)
            idx.insert(idx.end(), {b, b + 2, b + 1});
        else
            idx.insert(idx.end(), {b, b + 1, b + 2});
    }
    Mesh m;
    m.upload(v, idx);
    return m;
}

}  // namespace shapes

GLuint loadTexture(const std::string& path, bool repeat) {
    int w, h, ch;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
    if (!data) {
        std::cerr << "Не удалось загрузить текстуру: " << path << "\n";
        return whiteTexture();
    }
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // анизотропная фильтрация (ядро OpenGL 4.6 / расширение EXT_texture_filter_anisotropic)
    float maxAniso = 1.0f;
    glGetFloatv(0x84FF /*GL_MAX_TEXTURE_MAX_ANISOTROPY*/, &maxAniso);
    if (maxAniso > 1.0f) glTexParameterf(GL_TEXTURE_2D, 0x84FE /*GL_TEXTURE_MAX_ANISOTROPY*/, std::min(8.0f, maxAniso));
    while (glGetError() != GL_NO_ERROR) {}
    stbi_image_free(data);
    return tex;
}

GLuint whiteTexture() {
    static GLuint tex = 0;
    if (tex) return tex;
    unsigned char px[4] = {255, 255, 255, 255};
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

GLuint loadCubemap(const std::string& dir) {
    const char* names[6] = {"px", "nx", "py", "ny", "pz", "nz"};
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_CUBE_MAP, tex);
    stbi_set_flip_vertically_on_load(false);
    for (int i = 0; i < 6; ++i) {
        int w, h, ch;
        std::string p = dir + "/" + names[i] + ".png";
        unsigned char* data = stbi_load(p.c_str(), &w, &h, &ch, 3);
        if (!data) {
            std::cerr << "Не удалось загрузить грань неба: " << p << "\n";
            continue;
        }
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_SRGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
        stbi_image_free(data);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    return tex;
}
