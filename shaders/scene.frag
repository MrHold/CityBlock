#version 330 core
// Фрагментный шейдер: модель освещения Блинна-Фонга, направленный свет с тенью,
// точечные источники (фонари), прожекторы (фары), отражение неба, туман.
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;

out vec4 FragColor;

// материал
uniform sampler2D uTex;
uniform vec3 uColor;        // множитель цвета (альбедо)
uniform float uAlpha;       // непрозрачность (меньше 1 — стекло)
uniform float uSpecular;    // сила зеркального блика
uniform float uShininess;   // показатель блеска
uniform float uReflect;     // доля отражения неба
uniform vec3 uEmissive;     // собственное свечение
uniform float uSelfLit;     // подсветка текстуры изнутри
uniform int uWindowMode;    // 1 — альфа текстуры задаёт окна фасада

// направленный свет (солнце или луна)
uniform vec3 uLightDir;     // направление НА источник
uniform vec3 uLightColor;
uniform vec3 uAmbient;
uniform sampler2D uShadowMap;

// точечные источники
#define MAX_POINT 16
uniform int uNumPoint;
uniform vec3 uPointPos[MAX_POINT];
uniform vec3 uPointColor[MAX_POINT];

// прожекторы
#define MAX_SPOT 4
uniform int uNumSpot;
uniform vec3 uSpotPos[MAX_SPOT];
uniform vec3 uSpotDir[MAX_SPOT];
uniform vec3 uSpotColor[MAX_SPOT];
uniform float uSpotCosInner;
uniform float uSpotCosOuter;

uniform samplerCube uSky;
uniform vec3 uSkyTint;
uniform vec3 uCamPos;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uNight;       // 0 — день, 1 — ночь

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// Тень с фильтрацией PCF 5x5.
float shadowFactor(vec3 n) {
    vec3 p = vLightSpacePos.xyz / vLightSpacePos.w * 0.5 + 0.5;
    if (p.z > 1.0) return 1.0;
    float bias = max(0.0012 * (1.0 - dot(n, uLightDir)), 0.0004);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float lit = 0.0;
    for (int x = -2; x <= 2; ++x)
        for (int y = -2; y <= 2; ++y) {
            float d = texture(uShadowMap, p.xy + vec2(x, y) * texel).r;
            lit += (p.z - bias > d) ? 0.0 : 1.0;
        }
    return lit / 25.0;
}

vec3 blinnPhong(vec3 n, vec3 v, vec3 l, vec3 lightColor, vec3 albedo, float spec) {
    float diff = max(dot(n, l), 0.0);
    vec3 h = normalize(l + v);
    float s = pow(max(dot(n, h), 0.0), uShininess) * spec;
    return lightColor * (diff * albedo + s * step(0.0, dot(n, l)));
}

void main() {
    vec4 tex = texture(uTex, vUV);
    vec3 albedo = tex.rgb * uColor;
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 v = normalize(uCamPos - vWorldPos);

    float spec = uSpecular;
    float reflectK = uReflect;
    vec3 emissive = uEmissive;
    float window = 0.0;
    if (uWindowMode == 1) {
        // окно: стекло блестит и отражает небо, ночью часть окон светится
        window = 1.0 - tex.a;
        spec = mix(spec, 1.0, window);
        reflectK = mix(reflectK, 0.35, window);
        // точку сдвигаем внутрь здания, чтобы номер ячейки не прыгал на грани
        vec2 cell = floor(vUV * vec2(2.0, 1.0)) + floor((vWorldPos.xz - n.xz * 0.5) * 0.1) * 17.0;
        float on = step(0.5, hash(cell));
        vec3 warm = mix(vec3(1.0, 0.75, 0.45), vec3(0.85, 0.9, 1.0), hash(cell + 3.1));
        emissive += window * on * uNight * warm * 0.75;
        albedo *= mix(1.0, 0.35, window);
    }

    // направленный свет с тенью
    float sh = shadowFactor(n);
    vec3 color = uAmbient * albedo;
    color += sh * blinnPhong(n, v, uLightDir, uLightColor, albedo, spec);

    // точечные источники: затухание 1 / (1 + k1*d + k2*d^2)
    for (int i = 0; i < uNumPoint; ++i) {
        vec3 d = uPointPos[i] - vWorldPos;
        float dist = length(d);
        float att = 1.0 / (1.0 + 0.14 * dist + 0.07 * dist * dist);
        color += att * blinnPhong(n, v, d / dist, uPointColor[i], albedo, spec);
    }

    // прожекторы (фары) с плавной границей конуса
    for (int i = 0; i < uNumSpot; ++i) {
        vec3 d = uSpotPos[i] - vWorldPos;
        float dist = length(d);
        vec3 l = d / dist;
        float theta = dot(-l, normalize(uSpotDir[i]));
        float cone = clamp((theta - uSpotCosOuter) / (uSpotCosInner - uSpotCosOuter), 0.0, 1.0);
        float att = 1.0 / (1.0 + 0.05 * dist + 0.012 * dist * dist);
        color += cone * att * blinnPhong(n, v, l, uSpotColor[i], albedo, spec);
    }

    // отражение кубической карты неба с поправкой Френеля (приближение Шлика)
    if (reflectK > 0.0) {
        vec3 r = reflect(-v, n);
        vec3 env = texture(uSky, r).rgb * uSkyTint;
        float fresnel = reflectK + (1.0 - reflectK) * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        color = mix(color, env, clamp(fresnel * reflectK * 2.0, 0.0, 0.9));
    }

    color += emissive + albedo * uSelfLit;

    // экспоненциальный туман
    float dist = length(uCamPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    color = mix(color, uFogColor, fog);

    // тональная компрессия и гамма-коррекция
    color = color / (1.0 + color * 0.15);
    FragColor = vec4(pow(color, vec3(1.0 / 2.2)), uAlpha);
}
