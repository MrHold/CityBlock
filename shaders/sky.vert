#version 330 core
// Небесный куб: вершины куба используются как направления выборки из кубической карты.
layout(location = 0) in vec3 aPos;
uniform mat4 uView;   // без переноса, только поворот камеры
uniform mat4 uProj;
out vec3 vDir;

void main() {
    vDir = aPos;
    vec4 p = uProj * uView * vec4(aPos, 1.0);
    gl_Position = p.xyww;  // глубина = 1, небо всегда позади объектов
}
