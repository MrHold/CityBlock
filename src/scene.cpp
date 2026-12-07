#include "scene.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>

using glm::mat4;
using glm::vec3;

static const float PI = 3.14159265358979f;

// ---------------------------------------------------------------------------
// Маршрут по кольцевой дороге
// ---------------------------------------------------------------------------

void Route::build(float offset, float radius, bool counterClockwise) {
    pts.clear();
    const float c = offset - radius;
    const float sx[4] = {1, -1, -1, 1}, sz[4] = {1, 1, -1, -1};
    for (int k = 0; k < 4; ++k) {
        vec3 center(sx[k] * c, 0.0f, sz[k] * c);
        for (int i = 0; i <= 8; ++i) {
            float a = (90.0f * k + 90.0f * i / 8.0f) * PI / 180.0f;
            pts.push_back(center + vec3(std::cos(a), 0.0f, std::sin(a)) * radius);
        }
    }
    if (!counterClockwise) std::reverse(pts.begin(), pts.end());
    acc.assign(pts.size(), 0.0f);
    for (size_t i = 1; i < pts.size(); ++i) acc[i] = acc[i - 1] + glm::length(pts[i] - pts[i - 1]);
    total = acc.back() + glm::length(pts.front() - pts.back());
}

glm::vec3 Route::point(float s, float* heading) const {
    s = std::fmod(s, total);
    if (s < 0) s += total;
    size_t n = pts.size();
    size_t i = 0;
    while (i + 1 < n && acc[i + 1] <= s) ++i;
    vec3 a = pts[i], b = pts[(i + 1) % n];
    float segStart = acc[i];
    float segLen = (i + 1 < n ? acc[i + 1] : total) - segStart;
    float k = segLen > 0 ? (s - segStart) / segLen : 0.0f;
    if (heading) *heading = std::atan2(b.x - a.x, b.z - a.z);
    return glm::mix(a, b, k);
}

float Route::nearest(const glm::vec3& p) const {
    float best = 1e9f, bestS = 0.0f;
    size_t n = pts.size();
    for (size_t i = 0; i < n; ++i) {
        vec3 a = pts[i], b = pts[(i + 1) % n];
        vec3 ab = b - a;
        float k = glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
        float d = glm::length(a + ab * k - p);
        if (d < best) {
            best = d;
            bestS = acc[i] + k * glm::length(ab);
        }
    }
    return bestS;
}

// ---------------------------------------------------------------------------
// Инициализация
// ---------------------------------------------------------------------------

// Куб для неба: 36 вершин, только позиции.
static Mesh makeSkyCube() {
    std::vector<Vertex> v;
    std::vector<unsigned> idx;
    const vec3 c[8] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
                       {-1, -1, 1},  {1, -1, 1},  {1, 1, 1},  {-1, 1, 1}};
    for (const vec3& p : c) v.push_back({p, -p, {0, 0}});
    idx = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 3, 7, 0, 7, 4,
           1, 5, 6, 1, 6, 2, 3, 2, 6, 3, 6, 7, 0, 4, 5, 0, 5, 1};
    Mesh m;
    m.upload(v, idx);
    return m;
}

bool Scene::init() {
    if (!sceneShader.load("shaders/scene.vert", "shaders/scene.frag")) return false;
    if (!shadowShader.load("shaders/shadow.vert", "shaders/shadow.frag")) return false;
    if (!skyShader.load("shaders/sky.vert", "shaders/sky.frag")) return false;

    const std::string T = "assets/textures/";
    texWhite = whiteTexture();
    texRoad = loadTexture(T + "road.png");
    texAsphalt = loadTexture(T + "asphalt.png");
    texSidewalk = loadTexture(T + "sidewalk.png");
    texGrass = loadTexture(T + "grass.png");
    texBrick = loadTexture(T + "facade_brick.png");
    texPanel = loadTexture(T + "facade_panel.png");
    texGlass = loadTexture(T + "facade_glass.png");
    texRoof = loadTexture(T + "roof.png");
    texRoofTiles = loadTexture(T + "roof_tiles.png");
    texBark = loadTexture(T + "bark.png");
    texLeaves = loadTexture(T + "leaves.png");
    texTire = loadTexture(T + "tire.png");
    texMetal = loadTexture(T + "metal.png");
    texPoster = loadTexture(T + "poster.png", false);
    skyMap = loadCubemap("assets/sky");

    // карта теней: текстура глубины в отдельном кадровом буфере
    glGenFramebuffers(1, &shadowFbo);
    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_FLOAT,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[4] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "Кадровый буфер карты теней не готов\n";
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // сетки
    ground = shapes::plane(2000, 2000, 500, 500);
    roadArm = shapes::plane(10, 35, 1, 1.75f);
    ringRoad = shapes::plane(8, 80, 1, 4);
    crossing = shapes::plane(10, 10, 2.5f, 2.5f);
    ringCorner = shapes::plane(8, 8, 2, 2);
    blockSlab = shapes::box(35, 0.15f, 35, {3, 3});
    parkLawn = shapes::plane(30, 30, 8, 8);
    parkPath = shapes::plane(30, 3, 10, 1);
    housePath = shapes::plane(2.5f, 7, 1, 2.8f);
    unitBox = shapes::box(1, 1, 1);
    unitCyl = shapes::cylinder(1, 1, 16);
    unitSphere = shapes::sphere(1, 18, 12);
    unitCone = shapes::cone(1, 1, 16);
    wheelMesh = shapes::cylinder(1, 1, 24, true, 6);
    skyCube = makeSkyCube();

    buildLayout();
    for (const Building& b : buildings) {
        buildingWalls.push_back(shapes::box(b.size.x, b.size.y, b.size.z, {6, 3}, 1 | 2 | 16 | 32));
        buildingRoofs.push_back(shapes::box(b.size.x, 0.2f, b.size.z, {4, 4}));
    }

    busRoute.build(42, 9, true);
    taxiRoute.build(46, 11, false);
    stopS = busRoute.nearest(vec3(42, 0, busStopPos.z));
    bus.cruise = 8.0f;
    taxi.cruise = 11.0f;
    placeBusAtStop(70.0f);
    taxi.s = 40.0f;
    updateRouteVehicle(taxi, taxiRoute, 0.0f, false);
    updateLighting();
    return true;
}

// Детерминированный генератор случайных чисел, чтобы сцена не менялась между запусками.
static unsigned rngState = 12345u;
static float rnd() {
    rngState = rngState * 1664525u + 1013904223u;
    return (rngState >> 8) / 16777216.0f;
}

void Scene::buildLayout() {
    // дома: центр основания (на тротуаре высотой 0.15 м), размеры, фасад, сторона входа
    buildings.push_back({{22, 0.15f, 24}, {18, 15, 12}, 0, 1});                  // кирпичный дом, 5 этажей
    buildings.push_back({{-22, 0.15f, 24}, {12, 36, 12}, 2, 1, false, true});    // офисная башня, 12 этажей
    buildings.push_back({{-23, 0.15f, -22}, {24, 27, 12}, 1, 0});                // панельный дом, 9 этажей
    buildings.push_back({{27, 0.15f, -31.5f}, {12, 6, 6}, 0, 0, true});          // домик в парке

    // фонари вдоль улиц: кронштейн направлен к проезжей части
    const float H = PI / 2;
    lamps = {{{6.3f, 0.15f, 14}, -H},  {{-6.3f, 0.15f, 30}, H},   {{-6.3f, 0.15f, -14}, H},
             {{6.3f, 0.15f, -30}, -H}, {{14, 0.15f, -6.3f}, 0},   {{30, 0.15f, 6.3f}, PI},
             {{-14, 0.15f, 6.3f}, PI}, {{-30, 0.15f, -6.3f}, 0},  {{38.8f, 0.15f, 30}, H},
             {{-38.8f, 0.15f, -30}, -H}, {{30, 0.15f, -38.8f}, PI}, {{-30, 0.15f, 38.8f}, 0}};

    // светофоры на углах перекрёстка, каждый смотрит навстречу своему потоку
    trafficLights = {{{-6.2f, 0.15f, 6.2f}, -H, 0},
                     {{6.2f, 0.15f, -6.2f}, H, 0},
                     {{-6.2f, 0.15f, -6.2f}, PI, 1},
                     {{6.2f, 0.15f, 6.2f}, 0, 1}};

    // деревья в парке (четвёртый квартал) с обходом дорожки, дома и остановки
    for (float x = 9.5f; x < 37; x += 4.5f)
        for (float z = -37; z < -8; z += 4.5f) {
            float px = x + (rnd() - 0.5f) * 2.4f, pz = z + (rnd() - 0.5f) * 2.4f;
            float keep = rnd();
            if (std::fabs(pz + 20) < 2.8f) continue;                              // дорожка
            if (px > 19 && px < 35 && pz < -26) continue;                         // дом
            if (std::fabs(px - 27) < 2.5f && pz < -20) continue;                  // дорожка к дому
            if (px > 33 && pz > -27 && pz < -17) continue;                        // остановка
            if (keep > 0.75f) continue;
            trees.push_back({{px, 0.15f, pz}, 0.8f + rnd() * 0.5f, rnd() * 6.28f, rnd() < 0.2f});
        }
    // ряды деревьев вдоль улиц
    const vec3 street[] = {{9, 0, 18}, {9, 0, 30}, {18, 0, 9}, {34, 0, 9},  {-9, 0, 16},
                           {-9, 0, 36}, {-18, 0, 9}, {-34, 0, 9}, {-16, 0, -9}, {-24, 0, -9}, {-36, 0, -9}};
    for (vec3 p : street) trees.push_back({{p.x, 0.15f, p.z}, 0.9f + rnd() * 0.3f, rnd() * 6.28f, false});
    // ельник за кольцевой дорогой
    for (int i = 0; i < 90; ++i) {
        float a = rnd() * 2 * PI, r = 55 + rnd() * 60;
        vec3 p(std::cos(a) * r, 0, std::sin(a) * r);
        if (std::max(std::fabs(p.x), std::fabs(p.z)) < 53) continue;
        trees.push_back({{p.x, -0.03f, p.z}, 1.0f + rnd() * 0.8f, rnd() * 6.28f, true});
    }

    benches = {{12, -17.4f, PI}, {19, -17.4f, PI}, {13, -22.6f, 0}, {20, -22.6f, 0}};
}

// ---------------------------------------------------------------------------
// Анимация
// ---------------------------------------------------------------------------

void Scene::update(float dt, const CarInput& in) {
    t += dt;
    if (timeRunning) {
        hour += timeSpeed * dt;
        if (hour >= 24) hour -= 24;
    }
    updateLighting();
    updateCar(dt, in);
    updateRouteVehicle(bus, busRoute, dt, true);
    updateRouteVehicle(taxi, taxiRoute, dt, false);
}

void Scene::updateLighting() {
    // солнце обходит небо за сутки: восход в 6 ч на востоке (+X), закат в 18 ч
    float a = (hour - 6.0f) / 24.0f * 2 * PI;
    sunDir = glm::normalize(vec3(std::cos(a), std::sin(a), 0.35f));
    float elev = sunDir.y;
    float day = glm::smoothstep(-0.1f, 0.25f, elev);
    float noon = glm::smoothstep(0.05f, 0.4f, elev);
    night = 1.0f - glm::smoothstep(-0.15f, 0.1f, elev);

    float sunK = glm::smoothstep(-0.02f, 0.15f, elev);
    float moonK = glm::smoothstep(0.02f, 0.2f, -elev);
    if (elev > 0) {
        lightDir = sunDir;
        lightColor = glm::mix(vec3(1.0f, 0.5f, 0.25f), vec3(1.0f, 0.95f, 0.86f), noon) * 2.4f * sunK;
    } else {
        lightDir = -sunDir;   // луна напротив солнца
        lightColor = vec3(0.35f, 0.42f, 0.62f) * 0.28f * moonK;
    }
    ambient = glm::mix(vec3(0.018f, 0.024f, 0.045f), glm::mix(vec3(0.32f, 0.24f, 0.24f), vec3(0.36f, 0.4f, 0.48f), noon),
                       day);
    skyTint = glm::mix(vec3(0.05f, 0.07f, 0.14f), glm::mix(vec3(1.0f, 0.6f, 0.45f) * 0.85f, vec3(1.0f), noon), day);
    fogColor = glm::mix(vec3(0.02f, 0.025f, 0.05f), glm::mix(vec3(0.85f, 0.55f, 0.42f), vec3(0.7f, 0.78f, 0.9f), noon),
                        day);
}

// Точка лежит на проезжей части (крест улиц или кольцевая дорога).
static bool onRoad(float x, float z) {
    float ax = std::fabs(x), az = std::fabs(z);
    if (ax > 48 || az > 48) return false;
    return ax < 5 || az < 5 || ax > 40 || az > 40;
}

// Проверка, попадает ли точка в повёрнутый прямоугольник (полуразмеры hx, hz).
static bool insideOBB(vec3 p, vec3 center, float heading, float hx, float hz) {
    vec3 d = p - center;
    float lz = d.x * std::sin(heading) + d.z * std::cos(heading);
    float lx = d.x * std::cos(heading) - d.z * std::sin(heading);
    return std::fabs(lx) < hx && std::fabs(lz) < hz;
}

static void corners(vec3 c, float heading, float hx, float hz, vec3 out[4]) {
    vec3 f(std::sin(heading), 0, std::cos(heading)), r(std::cos(heading), 0, -std::sin(heading));
    out[0] = c + f * hz + r * hx;
    out[1] = c + f * hz - r * hx;
    out[2] = c - f * hz + r * hx;
    out[3] = c - f * hz - r * hx;
}

bool Scene::carBlocked(const glm::vec3& pos, float heading) const {
    vec3 cc[4];
    corners(pos, heading, 0.95f, 2.15f, cc);
    for (vec3 p : cc) {
        if (!onRoad(p.x, p.z)) return true;
        if (insideOBB(p, bus.pos, bus.heading, 1.3f, 6.1f)) return true;
        if (insideOBB(p, taxi.pos, taxi.heading, 0.95f, 2.15f)) return true;
    }
    // углы автобуса и такси внутри машины
    vec3 bc[4];
    corners(bus.pos, bus.heading, 1.3f, 6.1f, bc);
    for (vec3 p : bc)
        if (insideOBB(p, pos, heading, 0.95f, 2.15f)) return true;
    corners(taxi.pos, taxi.heading, 0.95f, 2.15f, bc);
    for (vec3 p : bc)
        if (insideOBB(p, pos, heading, 0.95f, 2.15f)) return true;
    return false;
}

void Scene::updateCar(float dt, const CarInput& in) {
    Car& c = car;
    c.braking = false;
    if (in.handbrake) {
        c.speed -= glm::sign(c.speed) * std::min(std::fabs(c.speed), 15.0f * dt);
        c.braking = true;
    } else if (in.forward) {
        if (c.speed < -0.1f) {
            c.speed += 12.0f * dt;
            c.braking = true;
        } else {
            c.speed += 6.0f * (1.0f - c.speed / 20.0f) * dt;
        }
    } else if (in.back) {
        if (c.speed > 0.1f) {
            c.speed -= 12.0f * dt;
            c.braking = true;
        } else {
            c.speed -= 4.0f * dt;
        }
    } else {
        // качение с сопротивлением
        c.speed -= glm::sign(c.speed) * std::min(std::fabs(c.speed), 1.5f * dt);
    }
    c.speed = glm::clamp(c.speed, -6.0f, 20.0f);

    // руль поворачивается плавно, на скорости угол ограничен сильнее
    float maxSteer = 0.55f / (1.0f + std::fabs(c.speed) * 0.09f);
    float target = ((in.left ? 1.0f : 0.0f) - (in.right ? 1.0f : 0.0f)) * maxSteer;
    float rate = 2.5f * dt;
    c.steer += glm::clamp(target - c.steer, -rate, rate);

    // кинематическая модель: скорость поворота = v / L * tg(угла колёс)
    const float L = 2.7f;
    float newHeading = c.heading + c.speed / L * std::tan(c.steer) * dt;
    vec3 newPos = c.pos + vec3(std::sin(newHeading), 0, std::cos(newHeading)) * c.speed * dt;
    if (carBlocked(newPos, newHeading)) {
        c.speed = -c.speed * 0.25f;   // удар об препятствие: отскок
    } else {
        c.pos = newPos;
        c.heading = newHeading;
    }
    c.wheelSpin += c.speed * dt / 0.33f;
}

void Scene::updateRouteVehicle(RouteVehicle& v, const Route& r, float dt, bool stops) {
    if (v.wait > 0) {
        v.wait -= dt;
        v.speed = 0;
    } else {
        float target = v.cruise;
        if (stops) {
            float ahead = std::fmod(stopS - v.s + 2 * r.total, r.total);
            if (!v.served && ahead < 0.3f) {
                v.wait = 4.0f;
                v.served = true;
                v.speed = 0;
                target = 0;
            } else {
                if (ahead > 30) v.served = false;
                // равнозамедленное торможение к остановке: v = sqrt(2·a·s), a = 1.6 м/с²
                if (!v.served && ahead < 30) target = glm::clamp(std::sqrt(2.0f * 1.6f * ahead), 0.8f, v.cruise);
            }
        }
        // не наезжать на машину игрока и на соседний транспорт
        vec3 f(std::sin(v.heading), 0, std::cos(v.heading)), rt(std::cos(v.heading), 0, -std::sin(v.heading));
        float myHalf = (&v == &bus) ? 6.0f : 2.1f;
        struct Obs {
            vec3 p;
            float half;
        } obs[2] = {{car.pos, 2.1f}, {(&v == &bus) ? taxi.pos : bus.pos, (&v == &bus) ? 2.1f : 6.0f}};
        for (const Obs& o : obs) {
            vec3 d = o.p - v.pos;
            float along = glm::dot(d, f), lateral = glm::dot(d, rt);
            if (along > 0 && along < 20 && std::fabs(lateral) < 2.2f) {
                float gap = along - myHalf - o.half;
                target = std::min(target, glm::clamp((gap - 1.5f) * 0.8f, 0.0f, v.cruise));
            }
        }
        if (v.wait <= 0) {
            if (v.speed < target)
                v.speed = std::min(target, v.speed + 2.5f * dt);
            else
                v.speed = std::max(target, v.speed - 6.0f * dt);
        }
        v.s = std::fmod(v.s + v.speed * dt, r.total);
    }
    v.wheelSpin += v.speed * dt / 0.5f;
    v.pos = r.point(v.s, nullptr);
    vec3 a = r.point(v.s + 2.0f, nullptr), b = r.point(v.s - 2.0f, nullptr);
    v.heading = std::atan2(a.x - b.x, a.z - b.z);
}

void Scene::placeBusAtStop(float before) {
    bus.s = std::fmod(stopS - before + busRoute.total, busRoute.total);
    bus.speed = before > 0.5f ? bus.cruise : 0.0f;
    bus.served = before <= 0.5f;
    bus.wait = before <= 0.5f ? 4.0f : 0.0f;
    updateRouteVehicle(bus, busRoute, 0.0f, false);
}

int Scene::trafficPhase(int group) const {
    float c = std::fmod(t, 20.0f);
    if (group == 0) return c < 8 ? 2 : (c < 10 ? 1 : 0);
    return c < 10 ? 0 : (c < 18 ? 2 : 1);
}

// ---------------------------------------------------------------------------
// Отрисовка
// ---------------------------------------------------------------------------

void Scene::render(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& cam, int width, int height) {
    camPos = cam;

    // 1. Проход теней: сцена из источника света в текстуру глубины
    vec3 up = std::fabs(lightDir.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    mat4 lightView = glm::lookAt(lightDir * 150.0f, vec3(0), up);
    mat4 lightProj = glm::ortho(-72.0f, 72.0f, -72.0f, 72.0f, 1.0f, 320.0f);
    lightSpace = lightProj * lightView;

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
    shadowShader.use();
    shadowShader.setMat4("uLightSpace", lightSpace);
    pass = SHADOW;
    drawScene();
    glDisable(GL_POLYGON_OFFSET_FILL);

    // 2. Основной проход: непрозрачные объекты
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(fogColor.r, fogColor.g, fogColor.b, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Shader& s = sceneShader;
    s.use();
    s.setMat4("uView", view);
    s.setMat4("uProj", proj);
    s.setMat4("uLightSpace", lightSpace);
    s.setVec3("uLightDir", lightDir);
    s.setVec3("uLightColor", lightColor);
    s.setVec3("uAmbient", ambient);
    s.setVec3("uCamPos", camPos);
    s.setVec3("uFogColor", fogColor);
    s.setFloat("uFogDensity", 0.0045f);
    s.setFloat("uNight", night);
    s.setVec3("uSkyTint", skyTint);
    s.setInt("uTex", 0);
    s.setInt("uShadowMap", 1);
    s.setInt("uSky", 2);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyMap);

    // точечные источники: фонари вечером и ночью
    int nPoint = 0;
    float lampOn = glm::smoothstep(0.15f, 0.6f, night);
    if (lampOn > 0) {
        for (const Lamp& l : lamps) {
            if (nPoint >= 16) break;
            vec3 dir(std::sin(l.angle), 0, std::cos(l.angle));
            vec3 p = l.pos + dir * 1.35f + vec3(0, 5.55f, 0);
            std::string i = std::to_string(nPoint);
            s.setVec3(("uPointPos[" + i + "]").c_str(), p);
            s.setVec3(("uPointColor[" + i + "]").c_str(), vec3(1.0f, 0.78f, 0.5f) * 3.2f * lampOn);
            ++nPoint;
        }
    }
    s.setInt("uNumPoint", nPoint);

    // прожекторы: фары машины игрока и автобуса
    int nSpot = 0;
    auto addSpot = [&](vec3 p, vec3 d, float k) {
        std::string i = std::to_string(nSpot);
        s.setVec3(("uSpotPos[" + i + "]").c_str(), p);
        s.setVec3(("uSpotDir[" + i + "]").c_str(), glm::normalize(d));
        s.setVec3(("uSpotColor[" + i + "]").c_str(), vec3(1.0f, 0.95f, 0.85f) * k);
        ++nSpot;
    };
    bool carLights = car.headlights != (night > 0.5f);
    if (carLights) {
        vec3 f = car.forward(), r(std::cos(car.heading), 0, -std::sin(car.heading));
        for (int side = -1; side <= 1; side += 2)
            addSpot(car.pos + f * 2.2f + r * (0.58f * side) + vec3(0, 0.68f, 0), f + vec3(0, -0.1f, 0), 9.0f);
    }
    if (night > 0.5f) {
        vec3 f(std::sin(bus.heading), 0, std::cos(bus.heading)), r(std::cos(bus.heading), 0, -std::sin(bus.heading));
        for (int side = -1; side <= 1; side += 2)
            addSpot(bus.pos + f * 6.1f + r * (0.85f * side) + vec3(0, 0.75f, 0), f + vec3(0, -0.12f, 0), 9.0f);
    }
    s.setInt("uNumSpot", nSpot);
    s.setFloat("uSpotCosInner", std::cos(glm::radians(13.0f)));
    s.setFloat("uSpotCosOuter", std::cos(glm::radians(26.0f)));

    pass = OPAQUE_PASS;
    transparent.clear();
    drawScene();

    // 3. Небо: рисуется после непрозрачных объектов там, где глубина осталась 1
    glDepthFunc(GL_LEQUAL);
    skyShader.use();
    skyShader.setMat4("uView", mat4(glm::mat3(view)));
    skyShader.setMat4("uProj", proj);
    skyShader.setInt("uSky", 2);
    skyShader.setVec3("uSkyTint", skyTint);
    skyShader.setVec3("uSunDir", sunDir);
    skyShader.setFloat("uNight", night);
    skyShader.setVec3("uFogColor", fogColor);
    skyCube.draw();
    glDepthFunc(GL_LESS);

    // 4. Прозрачные объекты от дальних к ближним, без записи глубины
    std::sort(transparent.begin(), transparent.end(), [](const TItem& a, const TItem& b) { return a.dist > b.dist; });
    s.use();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    pass = TRANSPARENT_PASS;
    for (const TItem& it : transparent) drawMesh(*it.mesh, it.model, it.mat);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Scene::drawMesh(const Mesh& m, const glm::mat4& model, const Material& mat) {
    if (pass == SHADOW) {
        if (mat.alpha < 1.0f) return;   // стекло тень не отбрасывает
        shadowShader.setMat4("uModel", model);
        m.draw();
        return;
    }
    if (pass == OPAQUE_PASS && mat.alpha < 1.0f) {
        transparent.push_back({&m, model, mat, glm::length(camPos - vec3(model[3]))});
        return;
    }
    Shader& s = sceneShader;
    s.setMat4("uModel", model);
    s.setMat3("uNormalMat", glm::transpose(glm::inverse(glm::mat3(model))));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mat.tex ? mat.tex : texWhite);
    s.setVec3("uColor", mat.color);
    s.setFloat("uAlpha", mat.alpha);
    s.setFloat("uSpecular", mat.specular);
    s.setFloat("uShininess", mat.shininess);
    s.setFloat("uReflect", mat.reflect);
    s.setVec3("uEmissive", mat.emissive);
    s.setFloat("uSelfLit", mat.selfLit);
    s.setInt("uWindowMode", mat.windowMode);
    m.draw();
}

// Единичный куб с центром основания в pos, растянутый до size.
void Scene::drawBox(const glm::mat4& base, glm::vec3 pos, glm::vec3 size, const Material& mat) {
    drawMesh(unitBox, base * glm::scale(glm::translate(mat4(1), pos), size), mat);
}

void Scene::drawScene() {
    drawGround();
    for (size_t i = 0; i < buildings.size(); ++i) drawBuilding((int)i);
    for (const Lamp& l : lamps) drawLamp(l);
    for (const Tree& tr : trees) drawTree(tr);
    for (const TrafficLight& tl : trafficLights) drawTrafficLight(tl);
    for (vec3 b : benches) drawBench(glm::rotate(glm::translate(mat4(1), vec3(b.x, 0.15f, b.y)), b.z, vec3(0, 1, 0)));
    drawBusStop();

    bool carLights = car.headlights != (night > 0.5f);
    mat4 carM = glm::rotate(glm::translate(mat4(1), car.pos), car.heading, vec3(0, 1, 0));
    drawCar(carM, vec3(0.7f, 0.05f, 0.04f), car.wheelSpin, car.steer, carLights, car.braking);

    mat4 taxiM = glm::rotate(glm::translate(mat4(1), taxi.pos), taxi.heading, vec3(0, 1, 0));
    drawCar(taxiM, vec3(0.95f, 0.72f, 0.08f), taxi.wheelSpin, 0.0f, night > 0.5f, taxi.speed < 1.0f);
    Material sign;
    sign.color = vec3(0.95f, 0.9f, 0.7f);
    sign.emissive = vec3(1.2f, 1.0f, 0.4f) * night;
    drawBox(taxiM, vec3(0, 1.57f, -0.3f), vec3(0.6f, 0.18f, 0.25f), sign);

    drawBus();
}

void Scene::drawGround() {
    Material grass;
    grass.tex = texGrass;
    grass.specular = 0.04f;
    drawMesh(ground, glm::translate(mat4(1), vec3(0, -0.03f, 0)), grass);

    Material road;
    road.tex = texRoad;
    road.specular = 0.12f;
    road.shininess = 24;
    Material asphalt = road;
    asphalt.tex = texAsphalt;

    const vec3 Y(0, 1, 0);
    drawMesh(crossing, mat4(1), asphalt);
    drawMesh(roadArm, glm::translate(mat4(1), vec3(0, 0, 22.5f)), road);
    drawMesh(roadArm, glm::rotate(glm::translate(mat4(1), vec3(0, 0, -22.5f)), PI, Y), road);
    drawMesh(roadArm, glm::rotate(glm::translate(mat4(1), vec3(22.5f, 0, 0)), PI / 2, Y), road);
    drawMesh(roadArm, glm::rotate(glm::translate(mat4(1), vec3(-22.5f, 0, 0)), -PI / 2, Y), road);

    drawMesh(ringRoad, glm::translate(mat4(1), vec3(44, 0, 0)), road);
    drawMesh(ringRoad, glm::translate(mat4(1), vec3(-44, 0, 0)), road);
    drawMesh(ringRoad, glm::rotate(glm::translate(mat4(1), vec3(0, 0, 44)), PI / 2, Y), road);
    drawMesh(ringRoad, glm::rotate(glm::translate(mat4(1), vec3(0, 0, -44)), PI / 2, Y), road);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) drawMesh(ringCorner, glm::translate(mat4(1), vec3(44 * sx, 0, 44 * sz)), asphalt);

    // кварталы — приподнятые плиты тротуара
    Material walk;
    walk.tex = texSidewalk;
    walk.specular = 0.08f;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            drawMesh(blockSlab, glm::translate(mat4(1), vec3(22.5f * sx, 0, 22.5f * sz)), walk);

    // парк: газон и дорожки
    Material lawn = grass;
    lawn.color = vec3(0.9f, 1.0f, 0.85f);
    drawMesh(parkLawn, glm::translate(mat4(1), vec3(22.5f, 0.16f, -22.5f)), lawn);
    drawMesh(parkPath, glm::translate(mat4(1), vec3(22.5f, 0.17f, -20)), walk);
    drawMesh(housePath, glm::translate(mat4(1), vec3(27, 0.17f, -25)), walk);

    // пешеходные переходы («зебра») на всех четырёх подходах к перекрёстку
    Material white;
    white.color = vec3(0.85f);
    white.specular = 0.1f;
    for (int i = 0; i < 10; ++i) {
        float a = -4.5f + i;
        drawBox(mat4(1), vec3(a, 0, 7.5f), vec3(0.5f, 0.012f, 3), white);
        drawBox(mat4(1), vec3(a, 0, -7.5f), vec3(0.5f, 0.012f, 3), white);
        drawBox(mat4(1), vec3(7.5f, 0, a), vec3(3, 0.012f, 0.5f), white);
        drawBox(mat4(1), vec3(-7.5f, 0, a), vec3(3, 0.012f, 0.5f), white);
    }
}

void Scene::drawBuilding(int i) {
    const Building& b = buildings[i];
    Material wall;
    wall.windowMode = 1;
    wall.specular = 0.1f;
    if (b.facade == 0) wall.tex = texBrick;
    if (b.facade == 1) wall.tex = texPanel;
    if (b.facade == 2) {
        wall.tex = texGlass;
        wall.specular = 0.5f;
        wall.shininess = 64;
        wall.reflect = 0.1f;
    }
    mat4 base = glm::translate(mat4(1), b.center);
    drawMesh(buildingWalls[i], base, wall);

    float top = b.size.y;
    Material concrete;
    concrete.color = vec3(0.55f, 0.54f, 0.52f);
    Material metal;
    metal.tex = texMetal;
    metal.color = vec3(0.6f, 0.62f, 0.65f);
    metal.specular = 0.6f;
    metal.shininess = 48;
    metal.reflect = 0.15f;

    if (b.pitchedRoof) {
        Material tiles;
        tiles.tex = texRoofTiles;
        tiles.specular = 0.15f;
        mat4 roofM = glm::rotate(glm::translate(base, vec3(0, top, 0)), PI / 2, vec3(0, 1, 0));
        static Mesh pitched;
        static bool made = false;
        if (!made) {
            pitched = shapes::prism(b.size.z + 0.8f, 2.6f, b.size.x + 0.8f, {2, 2});
            made = true;
        }
        drawMesh(pitched, roofM, tiles);
        Material brick;
        brick.tex = texBrick;
        brick.color = vec3(0.8f);
        drawBox(base, vec3(3, top + 0.6f, -1), vec3(0.7f, 2.4f, 0.7f), brick);   // печная труба
    } else {
        Material roof;
        roof.tex = texRoof;
        roof.specular = 0.05f;
        drawMesh(buildingRoofs[i], glm::translate(base, vec3(0, top, 0)), roof);
        // парапет по краю крыши
        float hx = b.size.x / 2, hz = b.size.z / 2;
        Material& par = b.facade == 2 ? metal : concrete;
        drawBox(base, vec3(0, top, hz - 0.15f), vec3(b.size.x, 0.9f, 0.3f), par);
        drawBox(base, vec3(0, top, -hz + 0.15f), vec3(b.size.x, 0.9f, 0.3f), par);
        drawBox(base, vec3(hx - 0.15f, top, 0), vec3(0.3f, 0.9f, b.size.z), par);
        drawBox(base, vec3(-hx + 0.15f, top, 0), vec3(0.3f, 0.9f, b.size.z), par);
        // вентиляционные будки и лифтовая шахта
        drawBox(base, vec3(-hx * 0.4f, top, 0), vec3(3, 2.4f, 3), concrete);
        drawBox(base, vec3(hx * 0.5f, top, hz * 0.3f), vec3(1.2f, 1.0f, 1.2f), metal);
    }

    if (b.antenna) {
        drawMesh(unitCyl, glm::scale(glm::translate(base, vec3(2, top + 2.4f, 2)), vec3(0.12f, 9, 0.12f)), metal);
        Material beacon;
        beacon.color = vec3(0.6f, 0.05f, 0.05f);
        bool on = std::fmod(t, 1.6f) < 0.25f;
        beacon.emissive = on ? vec3(5, 0.2f, 0.1f) : vec3(0.15f, 0, 0);
        drawMesh(unitSphere, glm::scale(glm::translate(base, vec3(2, top + 11.6f, 2)), vec3(0.3f)), beacon);
    }

    // вход: дверь, козырёк и ступень
    const float ang[4] = {0, PI, PI / 2, -PI / 2};
    float depth = (b.doorSide < 2) ? b.size.z : b.size.x;
    mat4 door = glm::rotate(base, ang[b.doorSide], vec3(0, 1, 0));
    door = glm::translate(door, vec3(0, 0, depth / 2));
    Material dark;
    dark.color = vec3(0.08f, 0.1f, 0.12f);
    dark.specular = 0.9f;
    dark.shininess = 96;
    dark.reflect = 0.35f;
    drawBox(door, vec3(0, 0, 0.06f), vec3(2.2f, 2.5f, 0.12f), dark);
    drawBox(door, vec3(0, 2.75f, 0.75f), vec3(3.4f, 0.15f, 1.5f), b.facade == 2 ? metal : concrete);
    drawBox(door, vec3(0, -0.15f, 0.7f), vec3(3.0f, 0.15f, 1.4f), concrete);
    Material lamp;
    lamp.color = vec3(1.0f, 0.9f, 0.7f);
    lamp.emissive = vec3(2.0f, 1.6f, 1.0f) * night;
    drawBox(door, vec3(0, 2.68f, 1.2f), vec3(0.5f, 0.06f, 0.2f), lamp);
}

void Scene::drawCar(const glm::mat4& base, glm::vec3 color, float spin, float steer, bool lights, bool braking) {
    Material paint;
    paint.color = color;
    paint.specular = 0.9f;
    paint.shininess = 96;
    paint.reflect = 0.25f;
    Material plastic;
    plastic.color = vec3(0.04f);
    plastic.specular = 0.2f;
    Material glass;
    glass.color = vec3(0.2f, 0.25f, 0.3f);
    glass.alpha = 0.38f;
    glass.specular = 1.0f;
    glass.shininess = 128;
    glass.reflect = 0.7f;
    Material metal;
    metal.tex = texMetal;
    metal.color = vec3(0.8f);
    metal.specular = 0.8f;
    metal.shininess = 64;
    metal.reflect = 0.3f;

    drawBox(base, vec3(0, 0.32f, 0), vec3(1.8f, 0.62f, 4.2f), paint);           // кузов
    drawBox(base, vec3(0, 0.28f, 2.12f), vec3(1.78f, 0.22f, 0.12f), plastic);   // бамперы
    drawBox(base, vec3(0, 0.28f, -2.12f), vec3(1.78f, 0.22f, 0.12f), plastic);
    drawBox(base, vec3(0, 0.94f, -0.25f), vec3(1.62f, 0.56f, 2.1f), glass);     // салон со стёклами
    drawBox(base, vec3(0, 1.5f, -0.3f), vec3(1.64f, 0.07f, 1.8f), paint);       // крыша
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            drawBox(base, vec3(0.78f * sx, 0.94f, -0.25f + 0.98f * sz), vec3(0.07f, 0.56f, 0.08f), paint);
    for (int sx = -1; sx <= 1; sx += 2)
        drawBox(base, vec3(0.97f * sx, 0.95f, 0.75f), vec3(0.16f, 0.1f, 0.06f), paint);   // зеркала

    // колёса: вращение вокруг оси, передние поворачиваются
    Material tire;
    tire.tex = texTire;
    tire.specular = 0.15f;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            mat4 w = glm::translate(base, vec3(0.83f * sx, 0.33f, 1.35f * sz));
            if (sz > 0) w = glm::rotate(w, steer, vec3(0, 1, 0));
            w = glm::rotate(w, spin, vec3(1, 0, 0));
            w = glm::rotate(w, -PI / 2, vec3(0, 0, 1));
            drawMesh(wheelMesh, glm::scale(glm::translate(w, vec3(0, -0.12f, 0)), vec3(0.33f, 0.24f, 0.33f)), tire);
            drawMesh(unitCyl, glm::scale(glm::translate(w, vec3(0, 0.12f * sx, 0)), vec3(0.2f, 0.012f, 0.2f)), metal);
        }

    // фары и задние фонари
    Material head;
    head.color = vec3(0.9f);
    head.specular = 1.0f;
    head.emissive = lights ? vec3(4.0f, 3.8f, 3.4f) : vec3(0.0f);
    Material tail;
    tail.color = vec3(0.5f, 0.04f, 0.04f);
    tail.emissive = braking ? vec3(3.0f, 0.1f, 0.05f) : (lights ? vec3(0.8f, 0.02f, 0.02f) : vec3(0.0f));
    for (int sx = -1; sx <= 1; sx += 2) {
        drawBox(base, vec3(0.58f * sx, 0.6f, 2.1f), vec3(0.36f, 0.14f, 0.04f), head);
        drawBox(base, vec3(0.6f * sx, 0.62f, -2.12f), vec3(0.36f, 0.12f, 0.04f), tail);
    }
}

void Scene::drawBus() {
    mat4 base = glm::rotate(glm::translate(mat4(1), bus.pos), bus.heading, vec3(0, 1, 0));
    Material paint;
    paint.color = vec3(0.9f, 0.62f, 0.06f);
    paint.specular = 0.6f;
    paint.shininess = 64;
    paint.reflect = 0.15f;
    Material white = paint;
    white.color = vec3(0.88f, 0.88f, 0.86f);
    Material glass;
    glass.color = vec3(0.15f, 0.2f, 0.25f);
    glass.alpha = 0.42f;
    glass.specular = 1.0f;
    glass.shininess = 128;
    glass.reflect = 0.7f;
    Material dark;
    dark.color = vec3(0.05f, 0.06f, 0.07f);
    dark.specular = 0.8f;

    drawBox(base, vec3(0, 0.45f, 0), vec3(2.5f, 1.3f, 12), paint);       // нижняя часть кузова
    drawBox(base, vec3(0, 2.7f, 0), vec3(2.5f, 0.45f, 12), white);       // крыша
    drawBox(base, vec3(0, 1.75f, 0), vec3(2.44f, 0.95f, 11.92f), glass); // окна
    for (float z = -5.5f; z <= 5.6f; z += 2.2f)                          // стойки между окнами
        for (int sx = -1; sx <= 1; sx += 2) drawBox(base, vec3(1.21f * sx, 1.75f, z), vec3(0.07f, 0.95f, 0.14f), white);
    drawBox(base, vec3(-1.26f, 0.45f, 3.8f), vec3(0.03f, 2.2f, 1.2f), dark);   // двери справа
    drawBox(base, vec3(-1.26f, 0.45f, -0.8f), vec3(0.03f, 2.2f, 1.2f), dark);

    // освещение салона ночью
    Material ceiling;
    ceiling.color = vec3(0.9f);
    ceiling.emissive = vec3(1.6f, 1.45f, 1.1f) * night;
    drawBox(base, vec3(0, 2.62f, 0), vec3(0.4f, 0.06f, 10.5f), ceiling);

    Material tire;
    tire.tex = texTire;
    tire.specular = 0.15f;
    const float axles[2] = {4.0f, -3.6f};
    for (float az : axles)
        for (int sx = -1; sx <= 1; sx += 2) {
            mat4 w = glm::translate(base, vec3(1.1f * sx, 0.5f, az));
            w = glm::rotate(w, bus.wheelSpin, vec3(1, 0, 0));
            w = glm::rotate(w, -PI / 2, vec3(0, 0, 1));
            drawMesh(wheelMesh, glm::scale(glm::translate(w, vec3(0, -0.16f, 0)), vec3(0.5f, 0.32f, 0.5f)), tire);
        }

    bool lights = night > 0.5f;
    Material head;
    head.color = vec3(0.9f);
    head.emissive = lights ? vec3(4.0f, 3.8f, 3.4f) : vec3(0.0f);
    Material tail;
    tail.color = vec3(0.5f, 0.04f, 0.04f);
    tail.emissive = (bus.speed < 2.0f || lights) ? vec3(2.5f, 0.08f, 0.04f) : vec3(0.0f);
    for (int sx = -1; sx <= 1; sx += 2) {
        drawBox(base, vec3(0.85f * sx, 0.7f, 6.01f), vec3(0.4f, 0.2f, 0.04f), head);
        drawBox(base, vec3(0.9f * sx, 0.8f, -6.01f), vec3(0.3f, 0.3f, 0.04f), tail);
    }
    Material route;
    route.color = vec3(1.0f, 0.6f, 0.1f);
    route.emissive = vec3(1.5f, 0.8f, 0.1f) * (0.3f + night);
    drawBox(base, vec3(0, 2.78f, 6.02f), vec3(1.3f, 0.3f, 0.03f), route);
}

void Scene::drawLamp(const Lamp& l) {
    mat4 base = glm::rotate(glm::translate(mat4(1), l.pos), l.angle, vec3(0, 1, 0));
    Material pole;
    pole.tex = texMetal;
    pole.color = vec3(0.3f, 0.33f, 0.36f);
    pole.specular = 0.5f;
    pole.shininess = 32;
    drawBox(base, vec3(0), vec3(0.32f, 0.5f, 0.32f), pole);
    drawMesh(unitCyl, glm::scale(base, vec3(0.09f, 6.0f, 0.09f)), pole);
    drawBox(base, vec3(0, 5.9f, 0.7f), vec3(0.08f, 0.08f, 1.4f), pole);
    drawBox(base, vec3(0, 5.78f, 1.35f), vec3(0.36f, 0.16f, 0.62f), pole);
    Material bulb;
    bulb.color = vec3(1.0f, 0.95f, 0.85f);
    bulb.emissive = vec3(1.0f, 0.8f, 0.55f) * 6.0f * glm::smoothstep(0.15f, 0.6f, night);
    drawBox(base, vec3(0, 5.74f, 1.35f), vec3(0.28f, 0.04f, 0.5f), bulb);
}

void Scene::drawTree(const Tree& tr) {
    mat4 base = glm::scale(glm::translate(mat4(1), tr.pos), vec3(tr.scale));
    Material bark;
    bark.tex = texBark;
    bark.color = vec3(0.85f, 0.78f, 0.7f);
    bark.specular = 0.05f;
    Material leaves;
    leaves.tex = texLeaves;
    leaves.specular = 0.08f;

    // покачивание кроны на ветру: поворот вокруг основания ствола
    float sway = std::sin(t * 1.1f + tr.phase) * 0.03f + std::sin(t * 2.3f + tr.phase * 1.7f) * 0.012f;
    mat4 crown = glm::rotate(base, sway, glm::normalize(vec3(1, 0, 0.4f)));

    if (tr.fir) {
        leaves.color = vec3(0.35f, 0.55f, 0.42f);
        drawMesh(unitCyl, glm::scale(base, vec3(0.2f, 1.2f, 0.2f)), bark);
        drawMesh(unitCone, glm::scale(glm::translate(crown, vec3(0, 0.8f, 0)), vec3(2.2f, 3.6f, 2.2f)), leaves);
        drawMesh(unitCone, glm::scale(glm::translate(crown, vec3(0, 2.7f, 0)), vec3(1.7f, 3.0f, 1.7f)), leaves);
        drawMesh(unitCone, glm::scale(glm::translate(crown, vec3(0, 4.4f, 0)), vec3(1.1f, 2.6f, 1.1f)), leaves);
        return;
    }
    float k = std::fmod(tr.phase, 1.0f);
    leaves.color = glm::mix(vec3(0.75f, 0.95f, 0.6f), vec3(1.0f, 0.9f, 0.55f), k);
    drawMesh(unitCyl, glm::scale(base, vec3(0.18f, 2.9f, 0.18f)), bark);
    drawMesh(unitSphere, glm::scale(glm::translate(crown, vec3(0, 3.6f, 0)), vec3(1.6f)), leaves);
    drawMesh(unitSphere, glm::scale(glm::translate(crown, vec3(0.8f, 3.1f, 0.3f)), vec3(1.15f)), leaves);
    drawMesh(unitSphere, glm::scale(glm::translate(crown, vec3(-0.7f, 3.2f, -0.4f)), vec3(1.25f)), leaves);
}

void Scene::drawTrafficLight(const TrafficLight& tl) {
    mat4 base = glm::rotate(glm::translate(mat4(1), tl.pos), tl.angle, vec3(0, 1, 0));
    Material pole;
    pole.tex = texMetal;
    pole.color = vec3(0.25f, 0.27f, 0.3f);
    pole.specular = 0.4f;
    drawMesh(unitCyl, glm::scale(base, vec3(0.07f, 3.2f, 0.07f)), pole);
    Material box;
    box.color = vec3(0.06f);
    box.specular = 0.3f;
    drawBox(base, vec3(0, 3.1f, 0), vec3(0.36f, 1.05f, 0.28f), box);

    int phase = trafficPhase(tl.group);
    const vec3 cols[3] = {{1.0f, 0.08f, 0.04f}, {1.0f, 0.62f, 0.05f}, {0.1f, 1.0f, 0.35f}};
    const float ys[3] = {3.92f, 3.62f, 3.32f};
    for (int i = 0; i < 3; ++i) {
        Material m;
        bool on = (i == 0 && phase == 0) || (i == 1 && phase == 1) || (i == 2 && phase == 2);
        m.color = on ? cols[i] : cols[i] * 0.12f;
        m.specular = 0.8f;
        m.shininess = 64;
        m.emissive = on ? cols[i] * 4.0f : vec3(0.0f);
        drawMesh(unitSphere, glm::scale(glm::translate(base, vec3(0, ys[i], 0.13f)), vec3(0.11f)), m);
    }
}

void Scene::drawBench(const glm::mat4& base) {
    Material wood;
    wood.tex = texBark;
    wood.color = vec3(0.75f, 0.5f, 0.3f);
    wood.specular = 0.1f;
    Material iron;
    iron.color = vec3(0.1f);
    iron.specular = 0.4f;
    drawBox(base, vec3(0, 0.45f, 0), vec3(1.7f, 0.06f, 0.45f), wood);
    drawBox(base, vec3(0, 0.6f, -0.22f), vec3(1.7f, 0.4f, 0.05f), wood);
    for (int sx = -1; sx <= 1; sx += 2) drawBox(base, vec3(0.75f * sx, 0, 0), vec3(0.06f, 0.45f, 0.45f), iron);
}

void Scene::drawBusStop() {
    // павильон смотрит на дорогу (+X)
    mat4 base = glm::rotate(glm::translate(mat4(1), busStopPos), PI / 2, vec3(0, 1, 0));
    Material frame;
    frame.tex = texMetal;
    frame.color = vec3(0.32f, 0.35f, 0.38f);
    frame.specular = 0.6f;
    frame.shininess = 48;
    frame.reflect = 0.1f;
    Material glass;
    glass.color = vec3(0.55f, 0.7f, 0.75f);
    glass.alpha = 0.28f;
    glass.specular = 1.0f;
    glass.shininess = 128;
    glass.reflect = 0.6f;

    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) drawBox(base, vec3(2.1f * sx, 0, 0.8f * sz), vec3(0.08f, 2.6f, 0.08f), frame);
    drawBox(base, vec3(0, 2.6f, 0.05f), vec3(4.6f, 0.12f, 2.0f), frame);
    drawBox(base, vec3(0, 0.3f, -0.8f), vec3(4.2f, 2.2f, 0.04f), glass);   // задняя стенка
    drawBox(base, vec3(2.1f, 0.3f, 0), vec3(0.04f, 2.2f, 1.5f), glass);    // боковая стенка

    // рекламный щит с подсветкой
    drawBox(base, vec3(-2.1f, 0.3f, 0), vec3(0.12f, 2.2f, 1.5f), frame);
    Material poster;
    poster.tex = texPoster;
    poster.specular = 0.5f;
    poster.shininess = 64;
    poster.selfLit = 0.15f + 1.1f * night;
    for (int s = -1; s <= 1; s += 2) {
        mat4 m = glm::rotate(glm::translate(base, vec3(-2.1f + 0.07f * s, 0.45f, 0)), s * PI / 2, vec3(0, 1, 0));
        drawMesh(unitBox, glm::scale(m, vec3(1.3f, 1.9f, 0.01f)), poster);
    }
    drawBench(glm::translate(base, vec3(0, 0, -0.45f)));

    // знак остановки
    drawMesh(unitCyl, glm::scale(glm::translate(base, vec3(2.7f, 0, 0.9f)), vec3(0.05f, 3.0f, 0.05f)), frame);
    Material sign;
    sign.color = vec3(0.1f, 0.45f, 0.2f);
    sign.specular = 0.4f;
    sign.emissive = vec3(0.05f, 0.2f, 0.08f) * night;
    drawBox(base, vec3(2.7f, 2.6f, 0.95f), vec3(0.6f, 0.6f, 0.04f), sign);
    Material letter;
    letter.color = vec3(0.95f, 0.9f, 0.2f);
    drawBox(base, vec3(2.7f, 2.75f, 0.975f), vec3(0.18f, 0.3f, 0.02f), letter);
}
