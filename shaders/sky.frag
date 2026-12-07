#version 330 core
in vec3 vDir;
out vec4 FragColor;

uniform samplerCube uSky;
uniform vec3 uSkyTint;     // окраска неба по времени суток
uniform vec3 uSunDir;      // направление на солнце
uniform float uNight;
uniform vec3 uFogColor;

float hash(vec3 p) {
    return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
}

void main() {
    vec3 d = normalize(vDir);
    vec3 col = texture(uSky, d).rgb * uSkyTint;

    // диск солнца и ореол
    float s = max(dot(d, normalize(uSunDir)), 0.0);
    col += vec3(1.0, 0.85, 0.6) * (pow(s, 900.0) * 6.0 + pow(s, 12.0) * 0.25) * (1.0 - uNight);

    // диск луны напротив солнца
    float m = max(dot(d, -normalize(uSunDir)), 0.0);
    col += vec3(0.8, 0.85, 1.0) * smoothstep(0.9994, 0.9996, m) * uNight;

    // звёзды ночью
    vec3 cell = floor(d * 300.0);
    float star = step(0.9985, hash(cell)) * smoothstep(0.0, 0.25, d.y);
    col += vec3(star) * uNight * 0.9;

    // дымка у горизонта совпадает с цветом тумана
    col = mix(col, uFogColor, smoothstep(0.25, 0.0, abs(d.y)) * 0.85);

    col = col / (1.0 + col * 0.15);
    FragColor = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
}
