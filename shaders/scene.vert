#version 330 core
// Вершинный шейдер объектов сцены.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 uModel;
uniform mat3 uNormalMat;   // transpose(inverse(mat3(uModel))), считается на CPU
uniform mat4 uView;
uniform mat4 uProj;
uniform mat4 uLightSpace;  // матрица источника света для карты теней

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = normalize(uNormalMat * aNormal);
    vUV = aUV;
    vLightSpacePos = uLightSpace * world;
    gl_Position = uProj * uView * world;
}
