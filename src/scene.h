// Сцена «Городской квартал»: объекты, их состояние, анимация и отрисовка.
#pragma once
#include <cmath>
#include <glm/glm.hpp>
#include <vector>

#include "gl_utils.h"

// Параметры материала поверхности.
struct Material {
    GLuint tex = 0;               // 0 — белая текстура 1x1 (только цвет)
    glm::vec3 color{1.0f};        // альбедо (множитель цвета текстуры)
    float alpha = 1.0f;           // непрозрачность
    float specular = 0.15f;       // сила блика
    float shininess = 16.0f;      // показатель блеска
    float reflect = 0.0f;         // доля отражения неба
    glm::vec3 emissive{0.0f};     // собственное свечение
    float selfLit = 0.0f;         // подсветка текстуры изнутри (рекламный щит)
    int windowMode = 0;           // 1 — фасад с окнами в альфа-канале
};

// Управляемый автомобиль (кинематическая «велосипедная» модель).
struct Car {
    glm::vec3 pos{-20.0f, 0.0f, 2.5f};
    float heading = 1.5708f;      // угол поворота вокруг Y; вперёд = (sin, 0, cos)
    float speed = 0.0f;           // м/с, отрицательная — задний ход
    float steer = 0.0f;           // угол поворота передних колёс, рад
    float wheelSpin = 0.0f;       // угол вращения колёс, рад
    bool braking = false;
    bool headlights = false;      // фары включены вручную (клавиша H)
    glm::vec3 forward() const { return {std::sin(heading), 0.0f, std::cos(heading)}; }
};

// Замкнутый маршрут по кольцевой дороге (ломаная со скруглёнными углами).
struct Route {
    std::vector<glm::vec3> pts;
    std::vector<float> acc;       // накопленная длина до каждой точки
    float total = 0.0f;
    void build(float offset, float radius, bool counterClockwise);
    glm::vec3 point(float s, float* heading) const;
    float nearest(const glm::vec3& p) const;
};

// Транспорт, который едет по маршруту сам (автобус, такси).
struct RouteVehicle {
    float s = 0.0f;               // пройденный путь вдоль маршрута, м
    float speed = 0.0f;
    float cruise = 9.0f;          // крейсерская скорость, м/с
    float wait = 0.0f;            // оставшееся время стоянки, с
    bool served = false;          // остановка уже обслужена на этом круге
    float wheelSpin = 0.0f;
    glm::vec3 pos{0.0f};
    float heading = 0.0f;
};

// Входные команды управления автомобилем за кадр.
struct CarInput {
    bool forward = false, back = false, left = false, right = false, handbrake = false;
};

struct Building {
    glm::vec3 center;             // центр основания
    glm::vec3 size;               // ширина (X), высота (Y), глубина (Z)
    int facade;                   // 0 — кирпич, 1 — панель, 2 — стекло
    int doorSide;                 // грань со входом: 0 +Z, 1 -Z, 2 +X, 3 -X
    bool pitchedRoof = false;
    bool antenna = false;
};

struct Lamp {
    glm::vec3 pos;                // основание опоры
    float angle;                  // направление кронштейна (рад, вокруг Y)
};

struct Tree {
    glm::vec3 pos;
    float scale;
    float phase;
    bool fir;
};

struct TrafficLight {
    glm::vec3 pos;
    float angle;                  // лицевая сторона смотрит по (sin, 0, cos)
    int group;                    // 0 — для движения вдоль X, 1 — вдоль Z
};

class Scene {
public:
    // состояние
    float hour = 14.0f;           // время суток, ч
    bool timeRunning = true;
    float timeSpeed = 0.05f;      // игровых часов в секунду
    float t = 0.0f;               // общее время анимации, с
    Car car;
    RouteVehicle bus, taxi;

    // вычисленные параметры освещения
    glm::vec3 sunDir{0, 1, 0}, lightDir{0, 1, 0}, lightColor{1}, ambient{0.3f};
    glm::vec3 skyTint{1}, fogColor{0.7f};
    float night = 0.0f;

    bool init();
    void update(float dt, const CarInput& in);
    void render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& camPos, int width, int height);
    void placeBusAtStop(float before);   // поставить автобус за before метров до остановки

private:
    Shader sceneShader, shadowShader, skyShader;
    GLuint shadowFbo = 0, shadowTex = 0;
    static const int SHADOW_SIZE = 4096;
    glm::mat4 lightSpace{1.0f};

    // сетки
    Mesh ground, roadArm, ringRoad, crossing, ringCorner, blockSlab, parkLawn, parkPath, housePath;
    Mesh unitBox, unitCyl, unitSphere, unitCone, wheelMesh, skyCube;
    std::vector<Mesh> buildingWalls, buildingRoofs;

    // текстуры
    GLuint texWhite, texRoad, texAsphalt, texSidewalk, texGrass, texBrick, texPanel, texGlass, texRoof,
        texRoofTiles, texBark, texLeaves, texTire, texMetal, texPoster, skyMap;

    std::vector<Building> buildings;
    std::vector<Lamp> lamps;
    std::vector<Tree> trees;
    std::vector<TrafficLight> trafficLights;
    std::vector<glm::vec3> benches;   // x, z, угол
    glm::vec3 busStopPos{38.4f, 0.15f, -22.0f};

    Route busRoute, taxiRoute;
    float stopS = 0.0f;

    // отрисовка
    enum Pass { SHADOW, OPAQUE_PASS, TRANSPARENT_PASS };
    Pass pass = OPAQUE_PASS;
    glm::vec3 camPos{0.0f};
    struct TItem {
        const Mesh* mesh;
        glm::mat4 model;
        Material mat;
        float dist;
    };
    std::vector<TItem> transparent;

    void buildLayout();
    void updateLighting();
    void updateCar(float dt, const CarInput& in);
    void updateRouteVehicle(RouteVehicle& v, const Route& r, float dt, bool stops);
    bool carBlocked(const glm::vec3& pos, float heading) const;
    int trafficPhase(int group) const;   // 0 красный, 1 жёлтый, 2 зелёный

    void drawMesh(const Mesh& m, const glm::mat4& model, const Material& mat);
    void drawBox(const glm::mat4& base, glm::vec3 pos, glm::vec3 size, const Material& mat);
    void drawScene();
    void drawGround();
    void drawBuilding(int i);
    void drawCar(const glm::mat4& base, glm::vec3 color, float spin, float steer, bool lights, bool braking);
    void drawBus();
    void drawLamp(const Lamp& l);
    void drawTree(const Tree& tr);
    void drawTrafficLight(const TrafficLight& tl);
    void drawBench(const glm::mat4& base);
    void drawBusStop();
};
