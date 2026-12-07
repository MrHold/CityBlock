// Курсовая работа по КГиГ: трёхмерная сцена «Городской квартал» на OpenGL 3.3.
// Точка входа: окно, камеры, обработка клавиатуры и мыши, главный цикл.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "scene.h"

using glm::vec3;

namespace {

enum CameraMode { FREE, CHASE, OVERVIEW };
const char* MODE_NAMES[] = {"свободная", "за автомобилем", "обзор"};

struct Camera {
    CameraMode mode = CHASE;
    // свободная камера
    vec3 pos{-35.0f, 8.0f, 18.0f};
    float yaw = -0.6f, pitch = -0.15f;       // рад; yaw = 0 смотрит вдоль -Z
    float fov = 60.0f;
    // камера за автомобилем
    float chaseDist = 9.0f, chaseOrbit = 0.0f, chaseLift = 0.32f;
    vec3 chasePos{0.0f}, chaseLook{0.0f};
    bool chaseInit = false;
    // обзорная камера
    float overAngle = 0.785f, overDist = 98.0f, overHeight = 60.0f;

    vec3 front() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), -std::cos(pitch) * std::cos(yaw)};
    }
};

Scene scene;
Camera cam;
bool rmbDown = false;
double lastX = 0, lastY = 0;
bool takeShot = false;

void framebufferSize(GLFWwindow*, int, int) {}

void mouseButton(GLFWwindow* w, int button, int action, int) {
    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        rmbDown = action == GLFW_PRESS;
        glfwGetCursorPos(w, &lastX, &lastY);
        glfwSetInputMode(w, GLFW_CURSOR, rmbDown ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }
}

void cursorPos(GLFWwindow*, double x, double y) {
    if (!rmbDown) return;
    float dx = float(x - lastX) * 0.0035f, dy = float(y - lastY) * 0.0035f;
    lastX = x;
    lastY = y;
    switch (cam.mode) {
    case FREE:
        cam.yaw += dx;
        cam.pitch = glm::clamp(cam.pitch - dy, -1.5f, 1.5f);
        break;
    case CHASE:
        cam.chaseOrbit -= dx;
        cam.chaseLift = glm::clamp(cam.chaseLift + dy, 0.05f, 1.3f);
        break;
    case OVERVIEW:
        cam.overAngle -= dx;
        cam.overHeight = glm::clamp(cam.overHeight + dy * 40.0f, 10.0f, 140.0f);
        break;
    }
}

void scroll(GLFWwindow*, double, double dy) {
    switch (cam.mode) {
    case FREE: cam.fov = glm::clamp(cam.fov - float(dy) * 3.0f, 20.0f, 90.0f); break;
    case CHASE: cam.chaseDist = glm::clamp(cam.chaseDist - float(dy), 4.0f, 30.0f); break;
    case OVERVIEW: cam.overDist = glm::clamp(cam.overDist - float(dy) * 6.0f, 30.0f, 200.0f); break;
    }
}

void key(GLFWwindow* w, int k, int, int action, int) {
    if (action != GLFW_PRESS) return;
    switch (k) {
    case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(w, 1); break;
    case GLFW_KEY_C:
        cam.mode = CameraMode((cam.mode + 1) % 3);
        if (cam.mode == FREE && cam.chaseInit) {
            // свободная камера начинает с того места, где была камера слежения
            cam.pos = cam.chasePos;
            vec3 d = glm::normalize(cam.chaseLook - cam.chasePos);
            cam.yaw = std::atan2(d.x, -d.z);
            cam.pitch = std::asin(d.y);
        }
        break;
    case GLFW_KEY_H: scene.car.headlights = !scene.car.headlights; break;
    case GLFW_KEY_N: scene.timeRunning = !scene.timeRunning; break;
    case GLFW_KEY_T: scene.timeSpeed = scene.timeSpeed < 0.5f ? 1.0f : 0.05f; break;
    case GLFW_KEY_1: scene.hour = 13.0f; break;
    case GLFW_KEY_2: scene.hour = 23.0f; break;
    case GLFW_KEY_3: scene.hour = 17.6f; break;
    case GLFW_KEY_F12: takeShot = true; break;
    }
}

// Положение и направление камеры за автомобилем с плавным догоном.
void updateChase(float dt, bool snap) {
    const Car& c = scene.car;
    float a = c.heading + 3.14159265f + cam.chaseOrbit;
    vec3 target = c.pos + vec3(std::sin(a) * std::cos(cam.chaseLift), std::sin(cam.chaseLift), std::cos(a) * std::cos(cam.chaseLift)) * cam.chaseDist;
    target.y = std::max(target.y, 0.8f);
    vec3 look = c.pos + vec3(0, 1.2f, 0) + c.forward() * 2.0f;
    float k = snap || !cam.chaseInit ? 1.0f : 1.0f - std::exp(-dt * 5.0f);
    cam.chasePos += (target - cam.chasePos) * k;
    cam.chaseLook += (look - cam.chaseLook) * k;
    cam.chaseInit = true;
}

void updateFree(GLFWwindow* w, float dt) {
    float sp = (glfwGetKey(w, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 40.0f : 12.0f) * dt;
    vec3 f = cam.front();
    vec3 r = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
    if (glfwGetKey(w, GLFW_KEY_W) == GLFW_PRESS) cam.pos += f * sp;
    if (glfwGetKey(w, GLFW_KEY_S) == GLFW_PRESS) cam.pos -= f * sp;
    if (glfwGetKey(w, GLFW_KEY_D) == GLFW_PRESS) cam.pos += r * sp;
    if (glfwGetKey(w, GLFW_KEY_A) == GLFW_PRESS) cam.pos -= r * sp;
    if (glfwGetKey(w, GLFW_KEY_E) == GLFW_PRESS) cam.pos.y += sp;
    if (glfwGetKey(w, GLFW_KEY_Q) == GLFW_PRESS) cam.pos.y -= sp;
    cam.pos.y = std::max(cam.pos.y, 0.4f);
}

void viewMatrix(glm::mat4& view, vec3& eye, float& fov) {
    switch (cam.mode) {
    case FREE:
        eye = cam.pos;
        view = glm::lookAt(eye, eye + cam.front(), vec3(0, 1, 0));
        fov = cam.fov;
        break;
    case CHASE:
        eye = cam.chasePos;
        view = glm::lookAt(eye, cam.chaseLook, vec3(0, 1, 0));
        fov = 60.0f;
        break;
    case OVERVIEW:
        eye = vec3(std::sin(cam.overAngle) * cam.overDist, cam.overHeight, std::cos(cam.overAngle) * cam.overDist);
        view = glm::lookAt(eye, vec3(0, 0, 0), vec3(0, 1, 0));
        fov = 55.0f;
        break;
    }
}

bool saveScreenshot(int w, int h, const std::string& path) {
    std::vector<unsigned char> px(size_t(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), w, h, 3, px.data(), w * 3) != 0;
}

std::string timestampName() {
    std::time_t now = std::time(nullptr);
    char buf[64];
    std::strftime(buf, sizeof buf, "screenshots/shot_%Y%m%d_%H%M%S.png", std::localtime(&now));
    return buf;
}

// Готовые ракурсы для иллюстраций к пояснительной записке.
struct Shot {
    const char* name;
    float hour;
    vec3 eye, look;
    float fov;
    vec3 carPos;
    float carHeading;
    bool headlights;
    float busBefore;     // < 0 — автобус не переставлять
    float warmup;        // сколько секунд прогнать анимацию до снимка
};

int runShots(GLFWwindow* w, const std::string& dir) {
    std::filesystem::create_directories(dir);
    const Shot shots[] = {
        {"01_overview_day", 13.0f, {78, 62, 78}, {0, 0, 0}, 55, {-20, 0, 2.5f}, 1.5708f, false, 30, 3.0f},
        {"02_street_car", 11.0f, {-30, 3.2f, -2.5f}, {-12, 1.5f, 3}, 60, {-18, 0, 2.5f}, 1.5708f, false, -1, 2.0f},
        {"03_glass_tower", 15.0f, {-2, 2.0f, 8}, {-22, 14, 24}, 62, {-8, 0, 2.5f}, 1.5708f, false, -1, 1.0f},
        {"04_park_bus", 10.0f, {46.5f, 3.5f, -7}, {37, 1.6f, -24}, 60, {12, 0, -2.5f}, -1.5708f, false, 0, 1.0f},
        {"05_sunset", 17.7f, {-60, 12, -60}, {0, 8, 0}, 58, {-20, 0, 2.5f}, 1.5708f, false, 50, 1.0f},
        {"06_night_street", 22.5f, {-34, 2.6f, -1.5f}, {-14, 1.2f, 3}, 62, {-24, 0, 2.5f}, 1.5708f, true, -1, 2.0f},
        {"07_night_overview", 23.0f, {70, 55, 70}, {0, 0, 0}, 55, {-20, 0, 2.5f}, 1.5708f, true, 40, 2.0f},
        {"08_shadows_trees", 9.0f, {12, 9, -12}, {24, 0, -26}, 60, {2.5f, 0, -20}, 3.1416f, false, -1, 1.0f},
    };
    int fbw, fbh;
    glfwGetFramebufferSize(w, &fbw, &fbh);
    CarInput none;
    for (const Shot& s : shots) {
        scene.hour = s.hour;
        scene.timeRunning = false;
        scene.car = Car();
        scene.car.pos = s.carPos;
        scene.car.heading = s.carHeading;
        scene.car.headlights = false;
        if (s.busBefore >= 0) scene.placeBusAtStop(s.busBefore);
        for (float tt = 0; tt < s.warmup; tt += 1.0f / 60.0f) scene.update(1.0f / 60.0f, none);
        // фары машины: в сцене включаются как «ручной режим XOR ночь»
        scene.car.headlights = s.headlights != (scene.night > 0.5f);
        scene.update(0.0f, none);
        glm::mat4 view = glm::lookAt(s.eye, s.look, vec3(0, 1, 0));
        glm::mat4 proj = glm::perspective(glm::radians(s.fov), float(fbw) / fbh, 0.1f, 600.0f);
        scene.render(view, proj, s.eye, fbw, fbh);
        glFinish();
        std::string path = dir + "/" + s.name + ".png";
        std::printf("%s %s\n", saveScreenshot(fbw, fbh, path) ? "сохранён" : "ОШИБКА", path.c_str());
        glfwSwapBuffers(w);
        glfwPollEvents();
    }
    return 0;
}

// Проверка анимации и управления без участия человека: имитация нажатий клавиш.
int runSelfTest(GLFWwindow* w, const std::string& dir) {
    std::filesystem::create_directories(dir);
    int fbw, fbh;
    glfwGetFramebufferSize(w, &fbw, &fbh);
    scene.timeRunning = false;
    scene.hour = 12.0f;
    scene.placeBusAtStop(25.0f);
    const float dt = 1.0f / 60.0f;
    struct Step { const char* what; float sec; CarInput in; };
    CarInput gas, gasRight, brake, none, gasLeft;
    gas.forward = true;
    gasRight.forward = gasRight.right = true;
    gasLeft.forward = gasLeft.left = true;
    brake.back = true;
    const Step steps[] = {
        {"газ 2.2 с", 2.2f, gas},        {"газ + вправо 1.5 с", 1.5f, gasRight},
        {"газ 2 с", 2.0f, gas},          {"тормоз 1.5 с", 1.5f, brake},
        {"газ + влево 1.0 с", 1.0f, gasLeft}, {"накат 2 с", 2.0f, none},
    };
    int frame = 0;
    for (const Step& s : steps) {
        bool busWaited = false;
        for (float tt = 0; tt < s.sec; tt += dt) {
            scene.update(dt, s.in);
            busWaited |= scene.bus.wait > 0;
            updateChase(dt, false);
        }
        const Car& c = scene.car;
        std::printf("%-20s машина (%6.1f, %6.1f) курс %4.0f° скорость %5.1f км/ч руль %5.2f | автобус s=%6.1f v=%4.1f%s\n",
                    s.what, c.pos.x, c.pos.z, glm::degrees(c.heading), c.speed * 3.6f, c.steer, scene.bus.s,
                    scene.bus.speed, busWaited ? " (стоял на остановке)" : "");
        glm::mat4 view = glm::lookAt(cam.chasePos, cam.chaseLook, vec3(0, 1, 0));
        glm::mat4 proj = glm::perspective(glm::radians(60.0f), float(fbw) / fbh, 0.1f, 600.0f);
        scene.render(view, proj, cam.chasePos, fbw, fbh);
        glFinish();
        saveScreenshot(fbw, fbh, dir + "/drive_" + std::to_string(++frame) + ".png");
        glfwSwapBuffers(w);
        glfwPollEvents();
    }
    return 0;
}

void printHelp() {
    std::printf(
        "Городской квартал — управление\n"
        "  Стрелки        — газ, тормоз/задний ход, руль\n"
        "  Пробел         — ручной тормоз\n"
        "  H              — фары\n"
        "  C              — смена камеры (за автомобилем / свободная / обзор)\n"
        "  W A S D Q E    — полёт свободной камеры, Shift — быстрее\n"
        "  Правая кнопка  — поворот камеры мышью, колесо — масштаб\n"
        "  N              — остановить/запустить время суток, T — ускорить время\n"
        "  1 / 2 / 3      — день / ночь / закат\n"
        "  F12            — снимок экрана в папку screenshots\n"
        "  Esc            — выход\n");
}

}  // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(65001);

    std::string shotsDir, testDir;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--shots" && i + 1 < argc) shotsDir = argv[++i];
        else if (a == "--selftest" && i + 1 < argc) testDir = argv[++i];
    }

    // ресурсы ищем рядом с текущей папкой или уровнем выше (запуск из build/)
    if (!std::filesystem::exists("shaders/scene.vert") && std::filesystem::exists("../shaders/scene.vert"))
        std::filesystem::current_path("..");

    if (!glfwInit()) {
        std::fprintf(stderr, "Не удалось инициализировать GLFW\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    GLFWwindow* w = glfwCreateWindow(1600, 900, "Городской квартал", nullptr, nullptr);
    if (!w) {
        std::fprintf(stderr, "Не удалось создать окно OpenGL 3.3\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(w);
    if (!gladLoadGL(glfwGetProcAddress)) {
        std::fprintf(stderr, "Не удалось загрузить функции OpenGL\n");
        return 1;
    }
    glfwSwapInterval(1);
    glfwSetFramebufferSizeCallback(w, framebufferSize);
    glfwSetMouseButtonCallback(w, mouseButton);
    glfwSetCursorPosCallback(w, cursorPos);
    glfwSetScrollCallback(w, scroll);
    glfwSetKeyCallback(w, key);

    std::printf("OpenGL %s, %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    if (!scene.init()) {
        std::fprintf(stderr, "Ошибка загрузки сцены\n");
        return 1;
    }

    if (!shotsDir.empty() || !testDir.empty()) {
        int rc = shotsDir.empty() ? runSelfTest(w, testDir) : runShots(w, shotsDir);
        glfwTerminate();
        return rc;
    }

    printHelp();
    double prev = glfwGetTime(), titleTimer = 0;
    while (!glfwWindowShouldClose(w)) {
        double now = glfwGetTime();
        float dt = float(std::min(now - prev, 0.05));
        prev = now;

        CarInput in;
        in.forward = glfwGetKey(w, GLFW_KEY_UP) == GLFW_PRESS;
        in.back = glfwGetKey(w, GLFW_KEY_DOWN) == GLFW_PRESS;
        in.left = glfwGetKey(w, GLFW_KEY_LEFT) == GLFW_PRESS;
        in.right = glfwGetKey(w, GLFW_KEY_RIGHT) == GLFW_PRESS;
        in.handbrake = glfwGetKey(w, GLFW_KEY_SPACE) == GLFW_PRESS;
        scene.update(dt, in);

        if (cam.mode == FREE) updateFree(w, dt);
        updateChase(dt, false);

        int fbw, fbh;
        glfwGetFramebufferSize(w, &fbw, &fbh);
        if (fbw > 0 && fbh > 0) {
            glm::mat4 view;
            vec3 eye;
            float fov = 60.0f;
            viewMatrix(view, eye, fov);
            glm::mat4 proj = glm::perspective(glm::radians(fov), float(fbw) / fbh, 0.1f, 600.0f);
            scene.render(view, proj, eye, fbw, fbh);
            if (takeShot) {
                takeShot = false;
                std::filesystem::create_directories("screenshots");
                std::string path = timestampName();
                if (saveScreenshot(fbw, fbh, path)) std::printf("Снимок: %s\n", path.c_str());
            }
        }
        glfwSwapBuffers(w);
        glfwPollEvents();

        titleTimer += dt;
        if (titleTimer > 0.25) {
            titleTimer = 0;
            int hh = int(scene.hour), mm = int((scene.hour - hh) * 60);
            char title[160];
            std::snprintf(title, sizeof title, "Городской квартал — камера: %s — %02d:%02d%s — %.0f км/ч",
                          MODE_NAMES[cam.mode], hh, mm, scene.timeRunning ? "" : " (пауза)",
                          std::fabs(scene.car.speed) * 3.6f);
            glfwSetWindowTitle(w, title);
        }
    }
    glfwTerminate();
    return 0;
}
