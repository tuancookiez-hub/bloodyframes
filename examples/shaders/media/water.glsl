// Water that mirrors all that is drawn above it, with rings around the drops that fall in.
uniform shader uBackdrop;
uniform float2 iResolution;
uniform float iTime;
uniform float3 drops[3]; // where one falls in, and how many seconds ago that was

// How steep the water is at p. Far waves look flat and close together, so the depth divides.
float2 slope(float2 p) {
    float depth = 1.0 / (0.06 + p.y / iResolution.y);
    float2 q = float2((p.x - iResolution.x * 0.5) * depth * 0.004, depth * 2.2);
    float2 s = float2(0.0);
    for (int i = 0; i < 5; i++) {
        float n = float(i), turn = 1.3 + 0.5 * sin(n * 2.4);
        float2 way = float2(cos(turn), sin(turn));
        s += way * cos(dot(q, way) * (1.6 + n * 1.3) + iTime * (1.1 + 0.5 * n) + n * 1.7) / (1.4 + n);
    }
    for (int i = 0; i < 3; i++) {
        float2 to = (p - drops[i].xy) * float2(1.0, 3.2);
        float far = length(to), age = drops[i].z, behind = far - 190.0 * age;
        if (age > 0.0) s += to / max(far, 1.0) * 6.0 * cos(behind * 0.16) * exp(-behind * behind * 0.0006 - age * 0.9);
    }
    return s;
}

half4 main(float2 p) {
    float near = p.y / iResolution.y;
    float2 s = slope(p);
    // The point above the shore is as far from it as p is below.
    float2 from = float2(p.x, -p.y) + s * float2(7.0, 24.0) * (0.12 + near);
    half4 mirrored = uBackdrop.eval(float2(from.x, -abs(from.y)));
    half3 color = mirrored.rgb * mix(0.92, 0.6, near) + half3(0.0, 0.015, 0.05);
    color += half3(1.0, 0.85, 0.7) * 0.09 * pow(saturate(s.y * 0.6), 3.0) * (0.3 + near);
    return half4(color * smoothstep(0.0, 3.0, p.y + 1.5), 1.0);
}
