// Drops of oil that meet and part, on nothing: the alpha is 0 around them, so the scene shows behind.
float join(float a, float b, float k) {
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}

float shape(vec3 p) {
    float d = length(p) - 0.62;
    for (int i = 0; i < 5; i++) {
        float n = float(i), t = iTime * (0.55 + 0.07 * n) + n * 2.4;
        vec3 at = 0.78 * vec3(sin(t), cos(t * 0.8 + n), 0.7 * sin(t * 0.6 + 2.0 * n));
        d = join(d, length(p - at) - 0.2 - 0.045 * n, 0.55);
    }
    return d;
}

vec3 normalAt(vec3 p) {
    vec2 e = vec2(0.001, -0.001);
    return normalize(e.xyy * shape(p + e.xyy) + e.yyx * shape(p + e.yyx) + e.yxy * shape(p + e.yxy) + e.xxx * shape(p + e.xxx));
}

vec3 room(vec3 d) {
    vec3 c = mix(vec3(0.10, 0.04, 0.16), vec3(1.0, 0.62, 0.42), smoothstep(-0.5, 0.9, d.y));
    c += vec3(1.0, 0.95, 0.85) * smoothstep(0.90, 0.96, dot(d, normalize(vec3(-0.5, 0.75, 0.45)))) * 1.6;
    return c + vec3(0.15, 0.75, 0.75) * pow(max(dot(d, normalize(vec3(0.9, -0.3, 0.2))), 0.0), 5.0);
}

void mainImage(out vec4 color, in vec2 coord) {
    vec2 p = (2.0 * coord - iResolution.xy) / iResolution.y * 1.45;
    vec3 from = vec3(p, 3.0), way = vec3(0.0, 0.0, -1.0);
    float far = 0.0, nearest = 9.0, d = 0.0;
    for (int i = 0; i < 90; i++) {
        d = shape(from + way * far);
        nearest = min(nearest, d);
        if (d < 0.0005 || far > 6.0) break;
        far += d * 0.8;
    }
    // How close a ray came to the drop gives a smooth edge.
    float pixel = 2.9 / iResolution.y;
    float cover = 1.0 - smoothstep(0.0, 1.5 * pixel, nearest);
    if (cover <= 0.0) { color = vec4(0.0); return; }

    vec3 n = normalAt(from + way * min(far, 4.5));
    float facing = clamp(n.z, 0.0, 1.0), rim = pow(1.0 - facing, 2.5);
    // A thin film: its colour turns with the angle and slides along the surface.
    vec3 film = 0.5 + 0.5 * cos(6.2832 * (1.1 * facing + 0.25 * n.y + 0.06 * iTime + vec3(0.0, 0.33, 0.67)));
    vec3 c = mix(vec3(0.10, 0.03, 0.14), film, 0.35 + 0.4 * rim) * (0.45 + 0.55 * facing) + room(reflect(way, n)) * (0.28 + 0.6 * rim);
    color = vec4(c, cover * mix(0.9, 1.0, rim));
}
