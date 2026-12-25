// The shaders of 3D scenes. The light, the studio, the shadows and the effects after drawing follow fframes' scene.wgsl and post.wgsl
// (MIT) formula by formula, so that a scene looks the same in both.
#define GLSL(...) "#version 330 core\n" #__VA_ARGS__

// A triangle that covers everything. `ndc` goes from -1 to 1.
static const char *const vs_all = GLSL(
    out vec2 ndc;
    void main() { ndc = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; gl_Position = vec4(ndc, 0.0, 1.0); }
);

// Every mesh, also when only its depth is wanted for a shadow (`row` is where the light sees it).
static const char *const vs_mesh = GLSL(
    layout(location = 0) in vec3 at; layout(location = 1) in vec3 way; layout(location = 2) in vec2 uv; layout(location = 3) in vec4 color;
    layout(location = 4) in vec4 bones; layout(location = 5) in vec4 pulls;
    layout(location = 6) in vec3 copy_x; layout(location = 7) in vec3 copy_y; layout(location = 8) in vec3 copy_z; layout(location = 9) in vec3 copy_at; layout(location = 10) in vec3 copy_color;
    uniform mat4 view; uniform vec3 camera; uniform vec3 model[4]; uniform int first_bone; uniform int morphs; uniform int points; uniform float weights[64];
    uniform bool casting; uniform vec4 row[3];
    uniform samplerBuffer bone_list; uniform samplerBuffer morph_list;
    centroid out vec3 rel; centroid out vec3 normal; centroid out vec2 place; centroid out vec4 tint; centroid out float away; out vec3 steady; out vec2 steady_place;
    // Normals go with the inverse transpose. Up to a length, it is made of these.
    mat3 turned(mat3 m) { return mat3(cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1])) * sign(dot(m[0], cross(m[1], m[2]))); }
    void main() {
        vec3 p = at; vec3 n = way;
        for (int i = 0; i < morphs; i++) {
            int k = (i * points + gl_VertexID) * 2;
            p += texelFetch(morph_list, k).xyz * weights[i];
            n += texelFetch(morph_list, k + 1).xyz * weights[i];
        }
        if (first_bone >= 0) {
            vec3 q = vec3(0.0); mat3 m = mat3(0.0);
            for (int i = 0; i < 4; i++) {
                int k = (first_bone + int(bones[i])) * 4;
                mat3 b = mat3(texelFetch(bone_list, k).xyz, texelFetch(bone_list, k + 1).xyz, texelFetch(bone_list, k + 2).xyz);
                q += (b * p + texelFetch(bone_list, k + 3).xyz) * pulls[i];
                m += b * pulls[i];
            }
            p = q;
            n = m * n;
        }
        mat3 inner = mat3(copy_x, copy_y, copy_z); mat3 outer = mat3(model[0], model[1], model[2]);
        rel = outer * (inner * p + copy_at) + (model[3] - camera);
        normal = turned(outer) * (turned(inner) * n);
        place = uv;
        steady = rel;
        steady_place = uv;
        tint = color * vec4(copy_color, 1.0);
        gl_Position = view * vec4(rel, 1.0);
        away = gl_Position.w;
        if (casting) { vec4 w = vec4(rel + camera, 1.0); gl_Position = vec4(dot(row[0], w), dot(row[1], w), dot(row[2], w), 1.0); }
    }
);
static const char *const fs_cast = GLSL(void main() {});

// The studio, blurred as a surface of `rough` reflects it, laid out as a panorama.
static const char *const fs_studio = GLSL(
    in vec2 ndc; uniform vec3 sky; uniform vec3 horizon; uniform vec3 ground; uniform int boxes; uniform vec4 box[16]; uniform float rough;
    out vec4 color;
    float inside(float angle, float half_size, float soft) { return 1.0 - smoothstep(half_size - soft * 0.5, half_size + soft, angle); }
    void main() {
        float around = ndc.x * 3.14159265; float up = -ndc.y * 3.14159265 * 0.5;
        vec3 d = vec3(cos(up) * cos(around), sin(up), cos(up) * sin(around));
        float blur = rough * rough * 1.4; float soft = blur + 0.015; float width = 0.08 + blur * 0.6;
        vec3 sum = d.y >= 0.0 ? mix(horizon, sky, smoothstep(0.0, width + 0.35, d.y)) : mix(horizon, ground, smoothstep(0.0, width, -d.y));
        for (int i = 0; i < boxes; i++) {
            vec3 b = box[i * 2].xyz; vec2 h = vec2(box[i * 2].w, box[i * 2 + 1].w);
            float front = dot(d, b);
            if (front <= -0.2) continue;
            vec3 u = cross(b, vec3(0.0, 1.0, 0.0));
            u = length(u) > 1e-5 ? normalize(u) : vec3(1.0, 0.0, 0.0);
            float mask = inside(abs(atan(dot(d, u), front)), h.x, soft) * inside(abs(atan(dot(d, cross(u, b)), front)), h.y, soft);
            // A soft edge spreads the light over more room; this keeps its sum.
            sum += box[i * 2 + 1].rgb * mask * (h.x * h.y) / ((h.x + soft * 0.75) * (h.y + soft * 0.75));
        }
        color = vec4(sum, 1.0);
    }
);

static const char *const fs_mesh = GLSL(
    const float PI = 3.14159265;
    centroid in vec3 rel; centroid in vec3 normal; centroid in vec2 place; centroid in vec4 tint; centroid in float away; in vec3 steady; in vec2 steady_place;
    uniform vec3 camera; uniform vec3 forward; uniform bool flat_view; uniform vec2 size;
    uniform int env; uniform float env_power; uniform float env_turn; uniform float env_levels; uniform sampler2D env_map;
    uniform vec3 sky; uniform vec3 horizon; uniform vec3 ground; uniform int boxes; uniform vec4 box[16];
    uniform vec3 ambient; uniform vec3 above; uniform vec3 below;
    uniform int fog; uniform vec3 fog_color; uniform vec2 fog_range;
    uniform int lamps; uniform vec4 lamp[64];
    uniform sampler2DShadow shadow_a; uniform sampler2DShadow shadow_b; uniform vec4 light_row[6]; uniform vec4 shadow_look[2]; uniform vec2 shadow_size[2];
    uniform bool mirrored; uniform vec4 mirror; uniform sampler2D mirror_map; uniform float mirror_levels;
    uniform int shading; uniform vec4 base; uniform vec3 emissive; uniform vec4 pbr; uniform float coat_rough; uniform float env_share; uniform float mirror_share;
    uniform bool faceted; uniform bool additive; uniform bool blended; uniform bool fogged; uniform bool receives; uniform float bump;
    uniform vec4 lie[5]; uniform int maps;
    uniform sampler2D color_map; uniform sampler2D glow_map; uniform sampler2D rough_map; uniform sampler2D bump_map; uniform sampler2D shade_map;
    layout(location = 0) out vec4 color; layout(location = 1) out vec4 key;

    vec3 unit(vec3 v, vec3 other) { float l = length(v); return l > 1e-8 ? v / l : other; }
    vec3 spin(vec3 v, float a) { float s = sin(a); float c = cos(a); return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z); }
    vec2 panorama(vec3 d) { d = unit(d, vec3(0.0, 1.0, 0.0)); return vec2(atan(d.z, d.x) / (2.0 * PI) + 0.5, 0.5 - asin(clamp(d.y, -1.0, 1.0)) / PI); }
    vec3 around(vec3 d, float rough) { return textureLod(env_map, panorama(spin(d, -env_turn)), sqrt(clamp(rough, 0.0, 1.0)) * (env_levels - 1.0)).rgb * env_power; }
    vec3 soft_light(vec3 n) {
        n = spin(n, -env_turn);
        if (env == 2) return textureLod(env_map, panorama(n), env_levels - 1.0).rgb * env_power;
        vec3 sum = n.y >= 0.0 ? mix(horizon, sky, smoothstep(0.0, 1.03, n.y)) : mix(horizon, ground, smoothstep(0.0, 0.68, -n.y));
        for (int i = 0; i < boxes; i++) sum += box[i * 2 + 1].rgb * (4.0 * sin(box[i * 2].w) * sin(box[i * 2 + 1].w) * max(dot(n, box[i * 2].xyz), 0.0) / PI);
        return sum * env_power;
    }
    vec4 reflection(float rough) { return textureLod(mirror_map, gl_FragCoord.xy / size, sqrt(clamp(rough, 0.0, 1.0)) * (mirror_levels - 1.0)); }

    float ggx(float nh, float a) { float a2 = a * a; float d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
    float smith(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-6); }
    vec2 env_brdf(float rough, float nv) {
        vec4 r = vec4(-1.0, -0.0275, -0.572, 0.022) * rough + vec4(1.0, 0.0425, 1.04, -0.04);
        float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
        return vec2(a * -1.04 + r.z, a * 1.04 + r.w);
    }
    // 1 where the light reaches, the mean of 16 soft comparisons. The point moves out along the normal, further for softer shadows
    // and flatter light, so that no surface shades itself.
    float lit(int i, vec3 world, vec3 n, float nl) {
        vec4 look = shadow_look[i];
        vec4 w = vec4(world + n * look.x * (1.0 + 1.42 * (look.z + 0.5) * sqrt(1.0 - min(nl * nl, 1.0))), 1.0);
        vec3 p = vec3(dot(light_row[i * 3], w), dot(light_row[i * 3 + 1], w), dot(light_row[i * 3 + 2], w)) * 0.5 + 0.5;
        if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0) return 1.0;
        // The map ends behind the last thing that throws a shadow, and the shadow goes on.
        p.z = min(p.z, 1.0) - shadow_size[i].x * look.y;
        float sum = 0.0;
        for (int k = 0; k < 16; k++) {
            vec3 q = p + vec3((vec2(k & 3, k >> 2) - 1.5) / 1.5 * look.z / shadow_size[i].y, 0.0);
            sum += i == 0 ? textureLod(shadow_a, q, 0.0) : textureLod(shadow_b, q, 0.0);
        }
        return 1.0 - look.w * (1.0 - sum / 16.0);
    }
    vec4 seen(sampler2D map, int i) { return textureGrad(map, place * lie[i].xy + lie[i].zw, dFdx(steady_place) * lie[i].xy, dFdy(steady_place) * lie[i].xy); }

    void main() {
        vec3 world = rel + camera;
        if (mirrored && dot(mirror.xyz, world) + mirror.w < 0.0) discard;
        vec3 smooth_n = unit(normal, vec3(0.0, 1.0, 0.0));
        // At the edge of a triangle `rel` jumps to stay inside it, so steps are taken from a place that does not.
        // Steps between pixels can be millionths of a metre. Only their direction matters, so they are brought to about 1.
        vec3 dx = dFdx(steady); vec3 dy = dFdy(steady);
        vec3 big = max(abs(dx), abs(dy)); float k = 1.0 / max(max(big.x, max(big.y, big.z)), 1e-30);
        dx *= k; dy *= k;
        vec3 turn_x = dFdx(smooth_n); vec3 turn_y = dFdy(smooth_n);
        float wobble = dot(turn_x, turn_x) + dot(turn_y, turn_y);
        vec4 paint = base * tint; vec3 glow = emissive; float metal = pbr.x; float rough = pbr.y; float shade = 1.0;
        if ((maps & 1) != 0) paint *= seen(color_map, 0);
        if ((maps & 2) != 0) glow *= seen(glow_map, 1).rgb;
        if ((maps & 4) != 0) { vec4 t = seen(rough_map, 2); rough *= t.g; metal *= t.b; }
        if ((maps & 16) != 0) shade = seen(shade_map, 4).r;
        vec3 bent = vec3(0.0, 0.0, 1.0); vec3 along_u = vec3(0.0); vec3 along_v = vec3(0.0);
        if ((maps & 8) != 0) {
            vec2 p = steady_place * lie[3].xy;
            bent = seen(bump_map, 3).rgb * 2.0 - 1.0;
            vec2 ux = dFdx(p); vec2 uy = dFdy(p);
            float side = sign(ux.x * uy.y - uy.x * ux.y);
            along_u = (dx * uy.y - dy * ux.y) * side;
            along_v = (dy * ux.x - dx * uy.x) * side;
            float most = max(max(abs(ux.x), abs(ux.y)), max(abs(uy.x), abs(uy.y)));
            along_u /= max(most, 1e-30); along_v /= max(most, 1e-30);
        }

        float far_off = length(rel);
        vec3 v = flat_view ? -forward : -rel / max(far_off, 1e-6);
        vec3 face = unit(cross(dx, dy), smooth_n);
        if (dot(face, v) < 0.0) face = -face;
        vec3 n = faceted ? face : smooth_n;
        if ((maps & 8) != 0) {
            vec3 t = unit(along_u - n * dot(n, along_u), vec3(0.0)); vec3 b = unit(along_v - n * dot(n, along_v), vec3(0.0));
            n = unit(t * (bent.x * bump) - b * (bent.y * bump) + n * bent.z, n);
        }
        if (dot(n, face) < 0.0) n = -n;
        float nv = max(dot(n, v), 1e-4);
        float alpha = blended ? paint.a : 1.0;
        key = vec4(alpha / max(away, 1e-4), 0.0, 0.0, alpha);

        vec2 light = vec2(1.0);
        if (receives || shading == 2) for (int i = 0; i < lamps; i++) {
            int s = int(lamp[i * 4 + 3].z);
            if (s < 0) continue;
            float nl = dot(face, -lamp[i * 4 + 2].xyz);
            if (nl > 0.0) light[s] = lit(s, world, face, nl);
        }
        if (shading == 2) { float a = (1.0 - light.x * light.y) * base.a; color = vec4(0.0, 0.0, 0.0, a); key = vec4(a / max(away, 1e-4), 0.0, 0.0, a); return; }

        vec3 sum;
        if (shading == 1) sum = paint.rgb + glow;
        else if (shading == 3) sum = n * 0.5 + 0.5;
        else {
            rough = clamp(rough, 0.045, 1.0); metal = clamp(metal, 0.0, 1.0);
            float a = rough * rough; float coat = pbr.z; float rough_c = clamp(coat_rough, 0.045, 1.0); float a_c = rough_c * rough_c;
            // A normal that turns within a pixel widens the highlight, so that it does not sparkle (Kaplanyan 2016).
            float spread = min(0.3 * wobble, 0.04);
            a = sqrt(min(a * a + spread, 1.0)); rough = sqrt(a);
            a_c = sqrt(min(a_c * a_c + spread, 1.0)); rough_c = sqrt(a_c);
            vec3 f0 = mix(vec3(0.04), paint.rgb, metal); vec3 body = paint.rgb * (1.0 - metal);
            vec3 all = (ambient + mix(below, above, n.y * 0.5 + 0.5)) / PI;
            if (env != 0) all += soft_light(n) * env_share;
            sum = body * all;
            vec2 e = env_brdf(rough, nv);
            if (env != 0) {
                vec3 r = reflect(-v, n);
                float low = clamp(1.0 + dot(unit(mix(r, n, a), n), face), 0.0, 1.0); low *= low;
                vec3 back = around(mix(r, n, a), rough) * env_share;
                if (mirror_share > 0.0) { vec4 m = reflection(rough); back = mix(back, m.rgb + back * (1.0 - m.a), mirror_share); }
                sum += back * low * (f0 * e.x + e.y);
                if (coat > 0.0) {
                    vec2 c = env_brdf(rough_c, nv); float share = (0.04 * c.x + c.y) * coat;
                    vec3 top = around(r, rough_c) * env_share;
                    if (mirror_share > 0.0) { vec4 m = reflection(rough_c); top = mix(top, m.rgb + top * (1.0 - m.a), mirror_share); }
                    sum = sum * (1.0 - share) + top * low * share;
                }
            } else {
                if (mirror_share > 0.0) { vec4 m = reflection(rough); sum += m.rgb * mirror_share * (f0 * e.x + e.y); }
                sum += all * (f0 * e.x + e.y) * 0.5;
            }
            sum *= shade;
            for (int i = 0; i < lamps; i++) {
                vec4 what = lamp[i * 4]; vec4 at = lamp[i * 4 + 1]; vec4 way = lamp[i * 4 + 2]; vec4 more = lamp[i * 4 + 3];
                vec3 l = -way.xyz; vec3 power = what.rgb;
                if (what.w == 0.0) { if (more.z >= 0.0) power *= light[int(more.z)]; }
                else {
                    vec3 d = (at.xyz - camera) - rel; float dist = length(d);
                    l = d / max(dist, 1e-6);
                    float fade = 1.0 / pow(max(dist, 0.01), way.w);
                    if (at.w > 0.0) { float x = clamp(1.0 - pow(dist / at.w, 4.0), 0.0, 1.0); fade *= x * x; }
                    power *= fade;
                    if (what.w == 2.0) power *= smoothstep(more.x, more.y, dot(-l, way.xyz));
                }
                float nl = dot(n, l);
                if (nl <= 0.0) continue;
                vec3 h = unit(l + v, n); float nh = max(dot(n, h), 0.0); float vh = max(dot(v, h), 0.0);
                vec3 f = f0 + (1.0 - f0) * pow(max(1.0 - vh, 0.0), 5.0);
                vec3 one = (body * (1.0 - f) / PI + f * (ggx(nh, a) * smith(nl, nv, a))) * power * nl;
                if (coat > 0.0) { float c = (0.04 + 0.96 * pow(max(1.0 - vh, 0.0), 5.0)) * coat; one = one * (1.0 - c) + power * (ggx(nh, a_c) * smith(nl, nv, a_c) * c * nl); }
                sum += one;
            }
            sum += glow;
        }
        if (fogged && fog > 0) {
            float f = fog == 1 ? clamp((far_off - fog_range.x) / (fog_range.y - fog_range.x), 0.0, 1.0) : 1.0 - exp(-pow(fog_range.x * far_off, 2.0));
            sum = additive ? sum * (1.0 - f) : mix(sum, fog_color, f);
        }
        color = vec4(clamp(sum, 0.0, 30000.0) * alpha, additive ? 0.0 : alpha);
        if (additive) key = vec4(0.0);
    }
);

// The environment behind everything.
static const char *const fs_behind = GLSL(
    in vec2 ndc; uniform mat4 view; uniform float env_power; uniform float env_turn; uniform float env_levels; uniform float blur; uniform sampler2D env_map;
    layout(location = 0) out vec4 color; layout(location = 1) out vec4 key;
    void main() {
        mat4 back = inverse(view); vec4 a = back * vec4(ndc, -1.0, 1.0); vec4 b = back * vec4(ndc, 1.0, 1.0);
        vec3 d = normalize(b.xyz / b.w - a.xyz / a.w); float s = sin(-env_turn); float c = cos(-env_turn);
        d = vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
        color = vec4(textureLod(env_map, vec2(atan(d.z, d.x) / 6.2831853 + 0.5, 0.5 - asin(clamp(d.y, -1.0, 1.0)) / 3.14159265), sqrt(blur) * (env_levels - 1.0)).rgb * env_power, 1.0);
        key = vec4(0.0);
    }
);

// Round dots. One smaller than a pixel is drawn larger and dimmer, so that it does not flicker.
static const char *const vs_dot = GLSL(
    layout(location = 0) in vec4 at; layout(location = 1) in vec4 tint;
    uniform mat4 view; uniform vec3 camera; uniform vec2 size; uniform float focal; uniform bool flat_view;
    flat out vec2 middle; flat out float radius; flat out vec4 paint;
    void main() {
        vec4 c = view * vec4(at.xyz - camera, 1.0);
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0); middle = vec2(0.0); radius = 1.0; paint = vec4(0.0);
        if (c.w <= 0.0 || c.z < -c.w) return;
        middle = (c.xy / c.w * 0.5 + 0.5) * size;
        float r = at.w * focal / (flat_view ? 1.0 : c.w);
        radius = max(r, 0.6);
        paint = vec4(tint.rgb * tint.a, tint.a) * (r / radius) * (r / radius);
        vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
        gl_Position = vec4((middle + corner * (radius + 1.0)) / size * 2.0 - 1.0, c.z / c.w, 1.0);
    }
);
static const char *const fs_dot = GLSL(
    flat in vec2 middle; flat in float radius; flat in vec4 paint; uniform bool additive;
    layout(location = 0) out vec4 color; layout(location = 1) out vec4 key;
    void main() {
        float a = 1.0 - clamp((distance(gl_FragCoord.xy, middle) - radius * 0.3) / (radius * 0.7 + 0.5), 0.0, 1.0);
        color = paint * a * a;
        if (additive) color.a = 0.0;
        key = vec4(0.0);
    }
);

// Half the size, each pixel from four soft samples.
static const char *const fs_down = GLSL(
    in vec2 ndc; uniform sampler2D src; uniform vec2 texel; uniform float level; out vec4 color;
    void main() {
        vec2 p = ndc * 0.5 + 0.5;
        color = (textureLod(src, p + texel * vec2(-1.0, -1.0), level) + textureLod(src, p + texel * vec2(1.0, -1.0), level) + textureLod(src, p + texel * vec2(-1.0, 1.0), level) + textureLod(src, p + texel, level)) * 0.25;
    }
);
// The bright parts at half size, with a soft start.
static const char *const fs_bright = GLSL(
    in vec2 ndc; uniform sampler2D src; uniform vec2 texel; uniform float threshold; out vec4 color;
    void main() {
        vec2 p = ndc * 0.5 + 0.5; vec2 d = texel * 0.5;
        vec3 c = (texture(src, p - d).rgb + texture(src, p + d).rgb + texture(src, p + vec2(d.x, -d.y)).rgb + texture(src, p + vec2(-d.x, d.y)).rgb) * 0.25;
        float most = max(c.r, max(c.g, c.b)); float knee = threshold * 0.5 + 1e-4;
        float soft = clamp(most - threshold + knee, 0.0, 2.0 * knee);
        color = vec4(c * max(max(soft * soft / (4.0 * knee), most - threshold) / max(most, 1e-4), 0.0), 0.0);
    }
);
static const char *const fs_up = GLSL(
    in vec2 ndc; uniform sampler2D src; uniform vec2 texel; uniform float weight; out vec4 color;
    void main() {
        vec2 p = ndc * 0.5 + 0.5; vec3 sum = vec3(0.0);
        for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) sum += texture(src, p + vec2(x, y) * texel).rgb * float((2 - abs(x)) * (2 - abs(y)));
        color = vec4(sum * weight / 16.0, 0.0);
    }
);
static const char *const fs_add = GLSL(uniform sampler2D src; uniform float weight; out vec4 color; void main() { color = texelFetch(src, ivec2(gl_FragCoord.xy), 0) * weight; });

// Blur away from the focus. First the largest blur in every tile of 16 pixels, then the largest that reaches into it, then the gathering.
static const char *const fs_tile = GLSL(
    uniform sampler2D keys; uniform vec3 focus; out vec4 color;
    float blur(float k) { return min(focus.y * abs(1.0 - focus.x * k), focus.z); }
    void main() {
        ivec2 from = ivec2(gl_FragCoord.xy) * 16; ivec2 last = textureSize(keys, 0) - 1; float a = 0.0; float b = 1e30;
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { float k = texelFetch(keys, min(from + ivec2(x, y), last), 0).r; a = max(a, k); b = min(b, k); }
        color = vec4(max(blur(a), blur(b)), 0.0, 0.0, 1.0);
    }
);
static const char *const fs_reach = GLSL(
    uniform sampler2D src; uniform vec3 focus; out vec4 color;
    void main() {
        ivec2 last = textureSize(src, 0) - 1; int r = int(ceil(focus.z / 16.0)); float m = 0.0;
        for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) m = max(m, texelFetch(src, clamp(ivec2(gl_FragCoord.xy) + ivec2(x, y), ivec2(0), last), 0).r);
        color = vec4(m, 0.0, 0.0, 1.0);
    }
);
static const char *const fs_focus = GLSL(
    uniform sampler2D src; uniform sampler2D keys; uniform sampler2D tiles; uniform vec3 focus; out vec4 color;
    float blur(float k) { return min(focus.y * abs(1.0 - focus.x * k), focus.z); }
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy); ivec2 last = textureSize(src, 0) - 1;
        float most = texelFetch(tiles, p / 16, 0).r; vec4 sum = texelFetch(src, p, 0);
        color = sum;
        if (most < 0.5) return;
        float own = texelFetch(keys, p, 0).r; float own_blur = blur(own); float count = 1.0; float angle = 0.0;
        // Along a spiral. A sample counts when its own blur reaches this pixel; one that lies behind blurs only a little into a sharp one.
        for (float r = 0.8; r < most; r += (r < 6.0 ? 1.6 : 3.2) / r) {
            ivec2 q = clamp(ivec2(round(vec2(p) + vec2(cos(angle), sin(angle)) * r)), ivec2(0), last);
            float k = texelFetch(keys, q, 0).r; float b = blur(k);
            if (k < own) b = min(b, own_blur * 2.0);
            sum += mix(sum / count, texelFetch(src, q, 0), clamp(b - r + 0.5, 0.0, 1.0));
            count += 1.0;
            angle += 2.399963;
        }
        color = sum / count;
    }
);

// Bloom, exposure and tone mapping, then premultiplied sRGB with a little pattern against bands. Turns the picture over: rows go down.
static const char *const fs_finish = GLSL(
    uniform sampler2D src; uniform sampler2D glow; uniform float glow_power; uniform float exposure; uniform int tone; out vec4 color;
    vec3 aces(vec3 c) {
        const mat3 from = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
        const mat3 to = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
        vec3 v = from * (c / 0.6);
        return to * ((v * (v + 0.0245786) - 0.000090537) / (v * (0.983729 * v + 0.432951) + 0.238081));
    }
    vec3 neutral(vec3 c) {
        float x = min(c.r, min(c.g, c.b));
        c -= x < 0.08 ? x - 6.25 * x * x : 0.04;
        float most = max(c.r, max(c.g, c.b));
        if (most < 0.76) return c;
        float new_most = 1.0 - 0.0576 / (most + 0.24 - 0.76);
        c *= new_most / most;
        return mix(c, vec3(new_most), 1.0 - 1.0 / (0.15 * (most - new_most) + 1.0));
    }
    void main() {
        ivec2 size = textureSize(src, 0); ivec2 p = ivec2(gl_FragCoord.xy); ivec2 q = ivec2(p.x, size.y - 1 - p.y);
        vec4 c = texelFetch(src, q, 0);
        if (glow_power > 0.0) c.rgb += texture(glow, (vec2(q) + 0.5) / vec2(size)).rgb * glow_power;
        c.rgb = max(c.rgb, 0.0) * exposure;
        // Light without a surface behind it becomes partly solid.
        float a = clamp(max(c.a, min(max(c.r, max(c.g, c.b)), 1.0)), 0.0, 1.0);
        if (a <= 0.0) { color = vec4(0.0); return; }
        vec3 m = c.rgb / a;
        m = clamp(tone == 1 ? aces(m) : tone == 2 ? neutral(m) : m, 0.0, 1.0);
        m = mix(1.055 * pow(m, vec3(1.0 / 2.4)) - 0.055, m * 12.92, vec3(lessThanEqual(m, vec3(0.0031308))));
        int x = p.x & 3; int y = p.y & 3;
        int fine = 2 * ((x & 1) ^ (y & 1)) + (y & 1); int coarse = 2 * (((x >> 1) & 1) ^ ((y >> 1) & 1)) + ((y >> 1) & 1);
        a = floor(a * 255.0 + 0.5) / 255.0;
        color = vec4(clamp((m + ((float(4 * fine + coarse) + 0.5) / 16.0 - 0.5) / 255.0) * a, 0.0, a), a);
    }
);
