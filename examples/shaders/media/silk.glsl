// Cloth that never lies still: waves bend waves, and the slope of the result catches two lights.
uniform vec3 deep;
uniform vec3 warm;
uniform vec3 cool;

float cloth(vec2 p) {
    float t = iTime * 0.35;
    p += 0.45 * sin(p.yx * 1.3 + vec2(t, -0.8 * t));
    p += 0.25 * sin(p.yx * 2.7 + vec2(-1.1 * t, 0.7 * t) + 2.0);
    return 0.6 * sin(p.x * 1.6 + p.y * 2.4 + t) + 0.25 * sin(p.x * 3.4 - p.y * 1.9 - 1.3 * t);
}

void mainImage(out vec4 color, in vec2 coord) {
    vec2 p = (2.0 * coord - iResolution.xy) / iResolution.y;
    vec2 step = vec2(0.004, 0.0);
    float here = cloth(p);
    vec2 slope = vec2(cloth(p + step.xy) - here, cloth(p + step.yx) - here) / step.x;
    vec3 normal = normalize(vec3(-slope, 2.2));

    float glow = pow(max(dot(normal, normalize(vec3(0.7, 0.5, 0.6))), 0.0), 3.0);
    float edge = pow(max(dot(normal, normalize(vec3(-0.8, -0.3, 0.5))), 0.0), 4.0);
    float shine = pow(max(dot(normal, normalize(vec3(0.35, 0.55, 1.0))), 0.0), 60.0);
    vec3 c = deep * (0.7 + 0.5 * here) + warm * glow * 0.75 + cool * edge * 0.55 + shine * 0.22;

    c *= 1.0 - 0.28 * dot(p * vec2(0.55, 0.8), p * vec2(0.55, 0.8));
    // A little grain hides the steps between dark shades.
    c += (fract(sin(dot(coord, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 160.0;
    color = vec4(c, 1.0);
}
