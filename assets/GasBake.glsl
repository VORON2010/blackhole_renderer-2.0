#version 330 core
// Облачные планеты: газовые и ледяные гиганты, мини-нептуны, миры под сплошной пеленой.
// Рисунок не нарисован, а получен течением: струи по широтам, вихри и турбулентность
// несут вещество, и для каждой точки карты путь прослеживается назад к исходным поясам.
// Завитки, волны на границах струй и обтекание штормов выходят сами.
//
// Проход 0: функция тока (r - струи, вихри и первое поле турбулентности, g - второе).
// Проход 1: скорости (на восток и на север) для обоих полей: rg и ba.
// Проход 2: прослеживание назад, цвет. o0 - альбедо (sRGB), o1 - рельеф (ровный).
layout(location = 0) out vec4 o0;
layout(location = 1) out vec4 o1;

uniform int u_pass;
uniform int u_look;
uniform float u_seed;
uniform float u_teq;
uniform vec4 u_gen1;
uniform vec2 u_size;
uniform sampler2D u_tex;

const float PI = 3.14159265;

uvec3 Pcg3(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
vec3 H3(vec3 c) { return vec3(Pcg3(uvec3(ivec3(floor(c)) + 65536))) * (1.0 / 4294967295.0); }
float SU(float k) { return H3(vec3(u_seed, k, 191.0)).x; }
float Noise(vec3 p) {
    vec3 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float r = 0.0;
    for (int k = 0; k < 8; k++) {
        vec3 o = vec3(k & 1, (k >> 1) & 1, k >> 2);
        vec3 g = H3(i + o) * 2.0 - 1.0;
        vec3 w = mix(1.0 - u, u, o);
        r += w.x * w.y * w.z * dot(g, f - o);
    }
    return r * 1.5;
}
const mat3 ROT = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float Fbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < oct; k++) { s += a * Noise(p); p = ROT * p * 2.03 + 7.1; a *= 0.5; }
    return s;
}

vec3 DirOf(vec2 frag) {
    vec2 uv = frag / u_size;
    float lon = (uv.x - 0.5) * 2.0 * PI, lat = (0.5 - uv.y) * PI;
    return vec3(cos(lat) * cos(lon), sin(lat), -cos(lat) * sin(lon));
}
vec2 UVof(vec3 d) { return vec2(atan(-d.z, d.x) / (2.0 * PI) + 0.5, 0.5 - asin(clamp(d.y, -1.0, 1.0)) / PI); }

bool Icy() { return u_look == 16 || u_look == 30; }
bool Haze() { return u_look == 29; }
// струй у быстрых гигантов много, у ледяных и медленных миров под пеленой - две-три
float Jets() { return Haze() ? mix(1.6, 2.6, SU(1.0)) : (Icy() ? mix(2.0, 4.0, SU(1.0)) : mix(5.0, 9.5, SU(1.0))); }

// скорость струи на широте: неровный ряд, у экватора - самая сильная
float Jet(float lat) {
    float nb = Jets();
    float w = Noise(vec3(lat * nb * 0.8, u_seed * 0.13, 3.0)) * 0.9 + sin(lat * nb * 2.1 + 6.28 * SU(2.0)) * 0.55
            + 0.45 * Noise(vec3(lat * nb * 2.3, u_seed * 0.13, 8.0));
    float eq = exp(-pow(lat / 0.16, 2.0)) * mix(0.6, 1.3, SU(3.0));
    if (Haze()) w = 0.35 * w + 1.1 * cos(lat);      // сверхвращение: экватор обгоняет, полосы гнутся шевроном
    return (w + eq) * cos(lat);
}
// вихри: k - номер; возвращает центр, размер, знак
vec4 Spot(int k, out float sgn, out float kind) {
    float f = float(k), sl, so = SU(20.0 + f) * 2.0 * PI, sz;
    kind = 0.0;
    if (k == 0) { sl = (SU(10.0) < 0.6 ? -1.0 : 1.0) * mix(0.18, 0.55, SU(11.0)); sz = mix(0.05, 0.10, SU(12.0) * SU(12.0)); kind = 1.0; if (SU(13.0) < 0.35) sz *= 0.4; }
    else if (k < 9) {                                // цепочка овалов на одной широте
        sl = (SU(14.0) < 0.5 ? -1.0 : 1.0) * mix(0.45, 0.75, SU(15.0)) + 0.02 * (SU(40.0 + f) - 0.5);
        so = SU(16.0) * 6.28 + f * mix(0.35, 0.6, SU(17.0)) + 0.25 * SU(50.0 + f); sz = mix(0.010, 0.020, SU(30.0 + f)); kind = 0.6;
    } else { sl = (SU(60.0 + f) - 0.5) * 2.5; sz = mix(0.007, 0.026, pow(SU(30.0 + f), 2.0)); kind = SU(70.0 + f) < 0.5 ? 0.5 : -0.6; }
    sgn = (sl > 0.0 ? 1.0 : -1.0) * (kind > 0.0 ? 1.0 : -1.0);
    return vec4(cos(sl) * cos(so), sin(sl), -cos(sl) * sin(so), sz);
}
int SpotN() { return Haze() || (Icy() && SU(19.0) < 0.20) ? 0 : (Icy() ? 7 : 30); }
// расстояние до вихря в его размерах; овал вытянут по долготе
float SpotR(vec3 q, vec4 s, float asp) {
    vec3 d = q - s.xyz, e = normalize(vec3(s.z, 0.0, -s.x)), n = cross(s.xyz, e);
    return length(vec2(dot(d, e) / asp, dot(d, n))) / s.w;
}
float Asp(int k) { return k == 0 ? mix(1.4, 2.1, SU(18.0)) : 1.35; }

vec4 Psi(vec3 q) {
    float lat = asin(clamp(q.y, -1.0, 1.0));
    // турбулентность: сильнее на сдвиге между струями и у полюсов, местами полосы спокойные
    float calm = 0.5 + 0.9 * Noise(vec3(lat * 5.0, u_seed * 0.37, 1.0));
    float amp = (Haze() ? 0.55 : (Icy() ? 0.45 : 1.0)) * clamp(calm, 0.18, 1.2) * mix(1.0, 0.75, smoothstep(0.55, 0.9, abs(q.y)));
    amp *= mix(0.30, 0.95, SU(4.0) * SU(4.0));
    float a = 0.0, b = 0.0, f = Haze() ? 2.5 : 5.0;
    vec3 st = vec3(1.0, mix(1.8, 1.0, smoothstep(0.6, 0.9, abs(q.y))), 1.0);
    for (int k = 0; k < 6; k++) {
        float w = pow(f, -1.42) * (k == 0 ? 0.7 : 1.0);
        a += w * Noise(q * st * f + u_seed * 0.71 + float(k) * 9.0);
        b += w * Noise(q * st * f + u_seed * 0.71 + float(k) * 9.0 + 400.0);
        f *= 2.05;
    }
    a *= amp; b *= amp;
    float v = 0.0;
    for (int k = 0; k < SpotN(); k++) {
        float sg, kd; vec4 s = Spot(k, sg, kd);
        float r = SpotR(q, s, Asp(k));
        if (r > 4.0) continue;
        float g = exp(-0.5 * r * r);
        v += sg * g * s.w * (k == 0 ? 0.95 : 0.7);
        a *= 1.0 - 0.8 * g; b *= 1.0 - 0.8 * g;     // внутри шторма течение ровное
    }
    return vec4(a + v, b + v, 0.0, 1.0);
}

vec4 Vel(vec2 frag) {
    ivec2 ip = ivec2(frag); int W = int(u_size.x), Hh = int(u_size.y);
    float lat = (0.5 - frag.y / u_size.y) * PI, c = max(cos(lat), 0.02);
    int st = int(clamp(1.0 / c, 1.0, 24.0));
    vec2 E = texelFetch(u_tex, ivec2((ip.x + st) % W, ip.y), 0).rg, Wt = texelFetch(u_tex, ivec2((ip.x - st + W) % W, ip.y), 0).rg;
    vec2 Nn = texelFetch(u_tex, ivec2(ip.x, max(ip.y - 1, 0)), 0).rg, S = texelFetch(u_tex, ivec2(ip.x, min(ip.y + 1, Hh - 1)), 0).rg;
    vec2 dx = (E - Wt) / (2.0 * float(st) * 2.0 * PI / u_size.x * c), dy = (Nn - S) / (2.0 * PI / u_size.y);
    float u = Jet(lat) * (Haze() ? 0.9 : (Icy() ? 0.45 : 0.55));
    // u = -dpsi/dy, v = dpsi/dx
    return vec4(-dy.x + u, dx.x, -dy.y + u, dx.y);
}

vec3 ToSrgb(vec3 c) { c = clamp(c, 0.0, 1.0); return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }

// Палитра: пять тонов от глубоких разрывов до высоких светлых облаков (линейный свет)
void Palette(out vec3 p[5], out float con, out vec3 spot) {
    float h = SU(80.0), v = SU(81.0);
    con = 1.0; spot = vec3(0.50, 0.20, 0.11);
    if (Haze()) {
        con = 0.55;
        bool org = u_gen1.y < 0.5;
        if (org) { p[0] = vec3(0.30, 0.17, 0.07); p[1] = vec3(0.38, 0.23, 0.10); p[2] = vec3(0.46, 0.29, 0.13); p[3] = vec3(0.52, 0.35, 0.17); p[4] = vec3(0.57, 0.41, 0.22); }
        else {
            p[0] = vec3(0.44, 0.38, 0.28); p[1] = vec3(0.55, 0.49, 0.38); p[2] = vec3(0.64, 0.58, 0.46); p[3] = vec3(0.71, 0.66, 0.55); p[4] = vec3(0.77, 0.74, 0.65);
            vec3 t = h < 0.35 ? vec3(1.0) : (h < 0.6 ? vec3(0.86, 0.94, 1.12) : (h < 0.8 ? vec3(1.02, 0.90, 0.78) : vec3(0.93, 0.98, 0.88)));
            for (int k = 0; k < 5; k++) p[k] *= t * 0.9;
        }
        return;
    }
    if (Icy()) {
        // метан съедает красное; чем глубже видно, тем синее, высокие облака белёсые
        vec3 a = mix(vec3(0.13, 0.24, 0.37), vec3(0.27, 0.41, 0.45), h), b = mix(vec3(0.33, 0.46, 0.56), vec3(0.47, 0.59, 0.60), h);
        if (u_look == 30) {
            // мини-нептуны: фотохимическая дымка поверх метана или водяных облаков
            if (v < 0.35) { a = vec3(0.24, 0.33, 0.44); b = vec3(0.55, 0.63, 0.70); }
            else if (v < 0.60) { a = vec3(0.30, 0.38, 0.36); b = vec3(0.60, 0.66, 0.60); }
            else if (v < 0.80) { a = vec3(0.36, 0.32, 0.36); b = vec3(0.66, 0.62, 0.64); }
            else { a = vec3(0.42, 0.31, 0.21); b = vec3(0.72, 0.62, 0.48); }
        }
        if (u_teq > 500.0) { a = mix(a, vec3(0.20, 0.17, 0.17), 0.6); b = mix(b, vec3(0.46, 0.42, 0.40), 0.6); }
        for (int k = 0; k < 5; k++) p[k] = mix(a, b, float(k) / 4.0);
        con = u_look == 30 ? mix(0.35, 0.75, SU(82.0)) : mix(0.75, 1.15, SU(82.0));
        spot = a * 0.55;
        return;
    }
    if (u_teq > 1400.0) { p[0] = vec3(0.050, 0.026, 0.024); p[1] = vec3(0.10, 0.058, 0.050); p[2] = vec3(0.17, 0.115, 0.10); p[3] = vec3(0.25, 0.19, 0.165); p[4] = vec3(0.34, 0.28, 0.25); spot = vec3(0.28, 0.17, 0.13); }
    else if (u_teq > 900.0) { p[0] = vec3(0.018, 0.014, 0.018); p[1] = vec3(0.038, 0.028, 0.032); p[2] = vec3(0.065, 0.050, 0.052); p[3] = vec3(0.10, 0.082, 0.080); p[4] = vec3(0.155, 0.135, 0.130); spot = vec3(0.13, 0.08, 0.06); }
    else if (u_teq > 350.0) { p[0] = vec3(0.028, 0.055, 0.135); p[1] = vec3(0.055, 0.105, 0.215); p[2] = vec3(0.105, 0.180, 0.315); p[3] = vec3(0.21, 0.30, 0.43); p[4] = vec3(0.45, 0.52, 0.60); spot = vec3(0.30, 0.36, 0.46); }
    else if (u_teq > 170.0) { p[0] = vec3(0.23, 0.25, 0.29); p[1] = vec3(0.38, 0.39, 0.41); p[2] = vec3(0.56, 0.56, 0.55); p[3] = vec3(0.72, 0.71, 0.68); p[4] = vec3(0.86, 0.85, 0.83); spot = vec3(0.60, 0.47, 0.38); }
    else if (h < 0.55) { p[0] = vec3(0.13, 0.075, 0.055); p[1] = vec3(0.33, 0.185, 0.115); p[2] = vec3(0.53, 0.38, 0.26); p[3] = vec3(0.72, 0.61, 0.47); p[4] = vec3(0.85, 0.80, 0.71); }
    else if (h < 0.85) { p[0] = vec3(0.33, 0.24, 0.135); p[1] = vec3(0.48, 0.37, 0.22); p[2] = vec3(0.61, 0.50, 0.32); p[3] = vec3(0.71, 0.61, 0.42); p[4] = vec3(0.79, 0.71, 0.54); con = 0.7; }
    else { p[0] = vec3(0.17, 0.13, 0.13); p[1] = vec3(0.32, 0.245, 0.225); p[2] = vec3(0.49, 0.41, 0.37); p[3] = vec3(0.64, 0.58, 0.53); p[4] = vec3(0.78, 0.74, 0.70); }
    vec3 t = 1.0 + 0.16 * (vec3(SU(83.0), SU(84.0), SU(85.0)) - 0.5);
    for (int k = 0; k < 5; k++) p[k] *= t;
    con *= mix(0.75, 1.15, SU(86.0));
}
vec3 Ramp(vec3 p[5], float x) {
    x = clamp(x, 0.0, 1.0) * 4.0; int i = min(int(x), 3); float f = x - float(i);
    return mix(p[i], p[i + 1], f * f * (3.0 - 2.0 * f));
}
// исходные пояса по широте: 0 - глубина, 1 - высокие светлые облака
float Band(float lat) {
    float nb = Jets(), s = u_seed * 0.29;
    float b = 0.95 * Noise(vec3(lat * nb * 1.05, s, 2.0)) + 0.60 * Noise(vec3(lat * nb * 2.4, s, 5.0)) + 0.32 * Noise(vec3(lat * nb * 6.0, s, 9.0)) + 0.15 * Noise(vec3(lat * nb * 15.0, s, 12.0));
    return b;
}

vec3 Trace(vec3 q, out vec3 qm, out vec3 qs) {
    const int NS = 110;
    float T = Haze() ? 1.5 : (Icy() ? 1.1 : 1.15), dt = T / float(NS);
    qm = q; qs = q;
    for (int s = 0; s < NS; s++) {
        float tau = float(s) / float(NS), c = max(sqrt(max(1.0 - q.y * q.y, 0.0)), 1e-3);
        vec4 V = textureLod(u_tex, UVof(q), 0.0);
        vec2 v = mix(V.xy, V.zw, 0.5 + 0.5 * sin(tau * 7.5 + 1.0));     // поле меняется со временем - струйки складываются
        vec3 e = vec3(q.z, 0.0, -q.x) / c, n = cross(q, e);
        q = normalize(q - (e * v.x + n * v.y) * dt);
        if (s == 9) qs = q;
        if (s == 38) qm = q;
    }
    return q;
}

vec3 Shade(vec2 frag) {
    vec3 q = DirOf(frag), qm, qs;
    vec3 q0 = Trace(q, qm, qs);
    vec3 pal[5]; float con; vec3 spot;
    Palette(pal, con, spot);
    float l0 = asin(clamp(q0.y, -1.0, 1.0)), lm = asin(clamp(qm.y, -1.0, 1.0)), so = u_seed * 0.53;
    // состав воздуха: пояс, из которого он пришёл, и неоднородности внутри пояса
    float wv = mix(0.018, 0.085, smoothstep(0.45, 1.05, abs(l0)));
    l0 += wv * (Noise(q0 * 2.3 + so + 90.0) + 0.55 * Noise(q0 * 5.5 + so + 120.0)) + 0.35 * wv * Noise(qm * 12.0 + so + 150.0);
    float b = Band(l0);
    float n1 = Fbm(vec3(q0.x * 5.0, l0 * 14.0, q0.z * 5.0) + so, 5);
    float n2 = Fbm(vec3(qm.x * 16.0, lm * 40.0, qm.z * 16.0) + so + 30.0, 5);
    float n3 = Fbm(qs * vec3(60.0, 110.0, 60.0) + so + 60.0, 4);
    float x = 0.5 + b * 0.80 + n1 * 0.32 + n2 * 0.22 + n3 * (Icy() ? 0.05 : 0.13);
    if (Haze()) x = 0.5 + b * 0.45 + n1 * 0.75 + n2 * 0.30 + n3 * 0.05;
    // полюс темнее и ровнее: сверху дымка
    float pol = smoothstep(0.80, 0.97, abs(q.y));
    x = mix(x, 0.32 + 0.4 * n2 + 0.35 * n1, pol * 0.6);
    vec3 c = Ramp(pal, 0.5 + (x - 0.5) * con);
    // примеси: в одних поясах больше рыжего, в других серо-голубого
    float ch = Noise(vec3(l0 * Jets() * 1.3, so, 21.0)) + 0.6 * n1;
    float cs = Icy() || Haze() ? 0.05 : 0.12;
    c *= 1.0 + cs * vec3(ch, 0.15 * ch, -1.1 * ch);
    // штормы: овал с тёмным ободом и светлым воротником
    for (int k = 0; k < SpotN(); k++) {
        float sg, kd; vec4 s = Spot(k, sg, kd);
        float r = SpotR(qs, s, Asp(k)) + 0.35 * n2;
        if (r > 3.0) continue;
        float in_ = smoothstep(1.25, 0.75, r), rim = exp(-pow((r - 1.35) / 0.22, 2.0)), col = exp(-pow((r - 1.8) / 0.35, 2.0));
        float sw = 0.88 + 0.22 * sin(r * 9.0 + 5.0 * n1);
        vec3 sc = k == 0 ? spot : (kd > 0.0 ? pal[4] : pal[0] * 1.15);
        if (Icy()) sc = k == 0 ? spot : pal[4] * 1.15;
        c = mix(c, sc * sw, in_ * (Icy() ? 0.38 : (k == 0 ? 0.80 : 0.62)));
        c *= 1.0 - (Icy() ? 0.05 : 0.28) * rim * (kd > 0.0 ? 1.0 : 0.3);
        c = mix(c, pal[4], col * (k == 0 ? 0.45 : 0.12));
    }
    if (Icy()) {
        // перистые облака метанового льда: короткие яркие штрихи вдоль ветра
        float cb = 0.0;
        for (int k = 0; k < 5; k++) {
            float fk = float(k), bl = (SU(140.0 + fk) - 0.5) * 2.0;
            cb += exp(-pow((lm - bl) / 0.045, 2.0)) * smoothstep(0.22, 0.60, Fbm(vec3(qm.x * 3.0, lm * 50.0, qm.z * 3.0) + so + fk * 9.0, 6) + 0.16 * SU(150.0 + fk));
        }
        c = mix(c, vec3(0.82, 0.87, 0.90), clamp(cb, 0.0, 1.0) * (u_look == 30 ? 0.35 : 0.8));
    }
    return c;
}

void main() {
    if (u_pass == 0) { o0 = Psi(DirOf(gl_FragCoord.xy)); o1 = vec4(0.0); return; }
    if (u_pass == 1) { o0 = Vel(gl_FragCoord.xy); o1 = vec4(0.0); return; }
    vec3 c = 0.5 * (Shade(gl_FragCoord.xy + vec2(0.23, -0.23)) + Shade(gl_FragCoord.xy + vec2(-0.23, 0.23)));
    o0 = vec4(ToSrgb(c), 0.0);
    o1 = vec4(0.5, 0.5, 0.5, 0.0);
}
