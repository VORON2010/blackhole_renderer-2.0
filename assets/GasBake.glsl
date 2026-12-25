#version 330 core
// Облачные планеты: газовые и ледяные гиганты, мини-нептуны, миры под сплошной пеленой.
// Рисунок не нарисован, а получен течением: струи по широтам, вихри и турбулентность
// несут вещество, и для каждой точки карты путь прослеживается назад к исходным поясам.
// Завитки, волны на границах струй и обтекание штормов выходят сами.
//
// Проход 0: функция тока (r - струи, вихри и первое поле турбулентности, g - второе).
// Проход 1: скорости (на восток и на север) для обоих полей: rg и ba.
// Проход 2: прослеживание назад: цвет (линейный) и высота облаков.
// Проход 3: наклоны и затенение борозд по высоте. o0 - альбедо (sRGB), o1 - рельеф.
// Юпитер, Сатурн и Уран - настоящие карты: течение строится по самому снимку (вдоль линий
// равной яркости), и мелкие струйки ложатся по его же полосам и вихрям.
layout(location = 0) out vec4 o0;
layout(location = 1) out vec4 o1;

uniform int u_pass;
uniform int u_look;
uniform float u_seed;
uniform float u_teq;
uniform vec4 u_gen1;
uniform vec2 u_size;
uniform sampler2D u_tex;
uniform sampler2DArray u_maps;      // карты планет
uniform sampler2DArray u_giants;    // карты гигантов (Хаббл)

const float PI = 3.14159265;
const float NEP_LON = -0.25;
const float LAY_JUP = 4.0, LAY_SAT = 5.0;     // слои как в PlanetLayer (Bodies.glsl)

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

// шум, из которого убраны частоты мельче точки карты: w - насколько далеко расходятся соседние точки
float Keep(float w) { return smoothstep(0.55, 0.14, w); }
float FbmW(vec3 p, int oct, float w) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < oct; k++) { float m = Keep(w); if (m <= 0.0) break; s += a * m * Noise(p); p = ROT * p * 2.03 + 7.1; w *= 2.03; a *= 0.5; }
    return s;
}

vec3 DirOf(vec2 frag) {
    vec2 uv = frag / u_size;
    float lon = (uv.x - 0.5) * 2.0 * PI, lat = (0.5 - uv.y) * PI;
    return vec3(cos(lat) * cos(lon), sin(lat), -cos(lat) * sin(lon));
}
vec2 UVof(vec3 d) { return vec2(atan(-d.z, d.x) / (2.0 * PI) + 0.5, 0.5 - asin(clamp(d.y, -1.0, 1.0)) / PI); }

bool Nep() { return u_look == 5; }
bool Real() { return u_look == 3 || u_look == 4 || u_look == 6; }
vec3 RealAlb(vec2 uv, float lod) { return u_look == 6 ? textureLod(u_giants, vec3(uv, 7.0), lod).rgb : textureLod(u_maps, vec3(uv, u_look == 3 ? LAY_JUP : LAY_SAT), lod).rgb; }
bool Icy() { return u_look == 16 || u_look == 30 || u_look == 5 || u_look == 6; }
bool Haze() { return u_look == 29; }
// струй у быстрых гигантов много, у ледяных и медленных миров под пеленой - две-три
float Jets() { return Nep() ? 3.1 : Haze() ? mix(1.6, 2.6, SU(1.0)) : (Icy() ? mix(2.0, 4.0, SU(1.0)) : mix(5.0, 9.5, SU(1.0))); }

// скорость струи на широте: неровный ряд, у экватора - самая сильная
float Jet(float lat) {
    // Нептун: на экваторе ветер встречный, к полюсам - попутный (Sromovsky и др. 1993)
    if (Nep()) return (-0.75 + 2.1 * pow(abs(sin(lat)), 1.6)) * cos(lat) + 0.16 * Noise(vec3(lat * 9.0, 4.0, 3.0));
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
    if (Nep()) {                                     // Большое тёмное пятно и малое пятно на юге
        sl = k == 0 ? -0.36 : -0.94; so = k == 0 ? NEP_LON : NEP_LON - 0.75; sz = k == 0 ? 0.105 : 0.036; kind = 1.0; sgn = -1.0;
        return vec4(cos(sl) * cos(so), sin(sl), -cos(sl) * sin(so), sz);
    }
    if (k == 0) { sl = (SU(10.0) < 0.6 ? -1.0 : 1.0) * mix(0.18, 0.55, SU(11.0)); sz = mix(0.05, 0.10, SU(12.0) * SU(12.0)); kind = 1.0; if (SU(13.0) < 0.35) sz *= 0.4; }
    else if (k < 9) {                                // цепочка овалов на одной широте
        sl = (SU(14.0) < 0.5 ? -1.0 : 1.0) * mix(0.45, 0.75, SU(15.0)) + 0.02 * (SU(40.0 + f) - 0.5);
        so = SU(16.0) * 6.28 + f * mix(0.35, 0.6, SU(17.0)) + 0.25 * SU(50.0 + f); sz = mix(0.010, 0.020, SU(30.0 + f)); kind = 0.6;
    } else { sl = (SU(60.0 + f) - 0.5) * 2.5; sz = mix(0.007, 0.026, pow(SU(30.0 + f), 2.0)); kind = SU(70.0 + f) < 0.5 ? 0.5 : -0.6; }
    sgn = (sl > 0.0 ? 1.0 : -1.0) * (kind > 0.0 ? 1.0 : -1.0);
    return vec4(cos(sl) * cos(so), sin(sl), -cos(sl) * sin(so), sz);
}
int SpotN() { return Nep() ? 2 : Haze() || Real() || (Icy() && SU(19.0) < 0.20) ? 0 : (Icy() ? 7 : 30); }
// расстояние до вихря в его размерах; овал вытянут по долготе
float SpotR(vec3 q, vec4 s, float asp) {
    vec3 d = q - s.xyz, e = normalize(vec3(s.z, 0.0, -s.x)), n = cross(s.xyz, e);
    return length(vec2(dot(d, e) / asp, dot(d, n))) / s.w;
}
float Asp(int k) { return Nep() ? (k == 0 ? 2.0 : 1.5) : k == 0 ? mix(1.4, 2.1, SU(18.0)) : 1.35; }

vec4 Psi(vec3 q) {
    float lat = asin(clamp(q.y, -1.0, 1.0));
    // турбулентность: сильнее на сдвиге между струями и у полюсов, местами полосы спокойные
    float calm = 0.5 + 0.9 * Noise(vec3(lat * 5.0, u_seed * 0.37, 1.0));
    float amp = (Haze() ? 0.55 : (Icy() ? 0.45 : 1.0)) * clamp(calm, 0.18, 1.2) * mix(1.0, 0.75, smoothstep(0.55, 0.9, abs(q.y)));
    amp *= Nep() ? 0.15 : (Real() ? 0.22 : mix(0.17, 0.34, SU(4.0)));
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
    if (Real()) {
        // вещество течёт вдоль границ полос и вокруг вихрей, то есть по линиям равной яркости
        vec2 uv = UVof(q);
        float L = 0.6 * dot(RealAlb(uv, 3.0), vec3(0.3333)) + 0.4 * dot(RealAlb(uv, 4.5), vec3(0.3333));
        v = L * (u_look == 3 ? 0.055 : 0.03);
    }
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
    if (Nep()) {
        // глубина синяя: красный свет съедает метан; дымка повыше - голубая
        p[0] = vec3(0.026, 0.086, 0.215); p[1] = vec3(0.046, 0.140, 0.305); p[2] = vec3(0.082, 0.222, 0.372); p[3] = vec3(0.138, 0.312, 0.450); p[4] = vec3(0.235, 0.425, 0.545);
        spot = vec3(0.014, 0.044, 0.140);
        return;
    }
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
float Band(float lat, float w) {
    float nb = Jets(), s = u_seed * 0.29;
    float b = 0.95 * Noise(vec3(lat * nb * 1.05, s, 2.0)) + 0.60 * Noise(vec3(lat * nb * 2.4, s, 5.0)) + 0.32 * Keep(w * nb * 6.0) * Noise(vec3(lat * nb * 6.0, s, 9.0)) + 0.15 * Keep(w * nb * 15.0) * Noise(vec3(lat * nb * 15.0, s, 12.0));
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

// Складки: линии уровня того, что принесло течение. Там, где струи сдвигают воздух, они
// ложатся тесными рядами, в вихрях закручиваются. 1 - гребень, 0 - борозда.
float Fold(float x) { float f = abs(fract(x) * 2.0 - 1.0); return 1.0 - f * f * (3.0 - 2.0 * f); }
float Folds(vec3 q0, vec3 qm, float l0, float lm, float so, float n1, float n2, float w0, float wm) {
    float jt = Jets();
    float a = Fold(l0 * jt * 2.6 + 1.7 * Noise(q0 * 3.1 + so + 11.0) + 0.9 * n1);
    float b = Fold(l0 * jt * 6.5 + 2.6 * Noise(q0 * 7.0 + so + 17.0) + 1.4 * n1);
    float c = Fold(lm * jt * 15.0 + 4.0 * Noise(qm * 11.0 + so + 23.0) + 2.2 * n2);
    a = mix(0.5, a, Keep(w0 * jt * 5.2)); b = mix(0.5, b, Keep(w0 * jt * 13.0)); c = mix(0.5, c, Keep(wm * jt * 30.0));
    // не везде: где-то воздух перемешан, где-то лежит слоями
    float w1 = smoothstep(-0.30, 0.35, Noise(q0 * 4.0 + so + 41.0)), w2 = smoothstep(-0.35, 0.30, Noise(qm * 9.0 + so + 47.0));
    return 0.50 * a + mix(0.10, 0.34, w1) * b + mix(0.04, 0.20, w2) * c;
}

// rgb - цвет (линейный), a - высота верхней границы облаков
vec4 Shade(vec2 frag) {
    vec3 q = DirOf(frag), qm, qs;
    vec3 q0 = Trace(q, qm, qs);
    float w0 = length(max(abs(dFdx(q0)), abs(dFdy(q0)))), wm = length(max(abs(dFdx(qm)), abs(dFdy(qm))));
    vec3 pal[5]; float con; vec3 spot;
    Palette(pal, con, spot);
    float l0 = asin(clamp(q0.y, -1.0, 1.0)), lm = asin(clamp(qm.y, -1.0, 1.0)), so = u_seed * 0.53;
    // состав воздуха: пояс, из которого он пришёл, и неоднородности внутри пояса
    float wv = mix(0.018, 0.085, smoothstep(0.45, 1.05, abs(l0)));
    l0 += wv * (Noise(q0 * 2.3 + so + 90.0) + 0.55 * Noise(q0 * 5.5 + so + 120.0)) + 0.35 * wv * Noise(qm * 12.0 + so + 150.0);
    float b = Band(l0, w0);
    float n1 = FbmW(vec3(q0.x * 5.0, l0 * 14.0, q0.z * 5.0) + so, 5, w0 * 14.0);
    float n2 = FbmW(vec3(qm.x * 16.0, lm * 40.0, qm.z * 16.0) + so + 30.0, 5, wm * 40.0);
    float n3 = Fbm(mix(qs, qm, 0.5) * vec3(42.0, 95.0, 42.0) + so + 60.0, 4);
    float fold = Folds(q0, qm, l0, lm, so, n1, n2, w0, wm), h = 0.0;
    if (Real()) {
        // цвет - со снимка, мелочь - из течения: гребни светлее, борозды гуще
        vec2 uv = UVof(q);
        vec3 a = RealAlb(uv, 0.0), m = RealAlb(uv, 4.0);
        float L = dot(a, vec3(0.3, 0.55, 0.15)), Lm = dot(m, vec3(0.3, 0.55, 0.15));
        float k = u_look == 3 ? 1.0 : (u_look == 4 ? 0.12 : 0.13);
        // светлые зоны Юпитера - ровная ледяная пелена, бурлит в тёмных поясах, и то не везде
        float zone_ = u_look == 3 ? smoothstep(0.26, 0.50, Lm) : 0.0;
        k *= mix(1.0, 0.30, zone_) * mix(0.55, 1.20, smoothstep(-0.25, 0.30, Noise(q * vec3(2.6, 9.0, 2.6) + so)));
        float d = 0.62 * (fold - 0.45) + 0.75 * n2 + 0.55 * n3;
        a *= pow(vec3(clamp(1.0 + 0.55 * k * d, 0.5, 1.6)), vec3(0.85, 1.0, 1.18));
        if (u_look == 3) a = mix(vec3(dot(a, vec3(0.3, 0.55, 0.15))) * vec3(1.06, 1.0, 0.88), a, 0.70) * mix(vec3(0.98, 0.90, 0.80), vec3(1.05, 1.0, 0.90), zone_);
        else if (u_look == 4) {
            // Сатурн: десятки тонких ровных полос под золотистой дымкой
            float ly = asin(clamp(q.y, -1.0, 1.0)) + 0.006 * Noise(q * vec3(5.0, 14.0, 5.0)) + 0.0022 * Noise(q * vec3(19.0, 50.0, 19.0));
            float st_ = 0.55 * Noise(vec3(ly * 13.0, 3.0, 7.0)) + 0.40 * Noise(vec3(ly * 31.0, 5.0, 9.0)) + 0.26 * Noise(vec3(ly * 74.0, 8.0, 2.0)) + 0.15 * Noise(vec3(ly * 170.0, 1.0, 4.0));
            a = mix(vec3(dot(a, vec3(0.3, 0.55, 0.15))), a, 0.72) * 0.80 * pow(vec3(clamp(1.0 + 0.42 * st_ * (0.75 + 0.8 * Noise(q * vec3(3.0, 11.0, 3.0) + 31.0)) + 0.10 * n1, 0.65, 1.35)), vec3(0.75, 1.0, 1.55));
            a *= mix(vec3(1.0), vec3(0.80, 0.92, 1.05), smoothstep(0.72, 0.98, abs(q.y)));
        }
        else a = mix(dot(a, vec3(0.3, 0.55, 0.15)) * vec3(0.84, 1.05, 1.08), a, 0.30) * 0.72;
        h = 1.6 * (L - Lm) / max(Lm, 0.05) + k * (0.55 * fold + 0.55 * n2 + 0.35 * n3);
        return vec4(a, h);
    }
    float x = 0.5 + b * (Icy() ? 0.95 : 1.65) + n1 * 0.26 + n2 * 0.16 + n3 * (Icy() ? 0.04 : 0.05);
    if (Haze()) x = 0.5 + b * 0.45 + n1 * 0.75 + n2 * 0.30 + n3 * 0.05;
    if (Nep()) x = 0.48 + b * 0.62 + n1 * 0.15 + n2 * 0.055 + (fold - 0.45) * 0.035 + n3 * 0.008 - 0.20 * smoothstep(-0.95, -1.25, lm) + 0.10 * exp(-pow(lm / 0.30, 2.0));
    else if (!Icy() && !Haze()) x += 0.34 * (fold - 0.45);
    else x += 0.12 * (fold - 0.45);
    h = 0.9 * x + (Haze() ? 0.35 : (Nep() ? 0.09 : Icy() ? 0.40 : 1.0)) * (0.80 * fold + 0.26 * n2 + 0.09 * n3);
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
        float sw = Nep() ? 0.98 + 0.05 * sin(r * 5.0 + 5.0 * n1) : 0.88 + 0.22 * sin(r * 9.0 + 5.0 * n1);
        vec3 sc = k == 0 ? spot : (kd > 0.0 ? pal[4] : pal[0] * 1.15);
        if (Icy()) sc = k == 0 ? spot : pal[4] * 1.15;
        c = mix(c, sc * sw, in_ * (Nep() ? (k == 0 ? 0.80 : 0.65) : Icy() ? 0.38 : (k == 0 ? 0.80 : 0.62)));
        c *= 1.0 - (Icy() ? 0.05 : 0.28) * rim * (kd > 0.0 ? 1.0 : 0.3);
        if (!Nep()) c = mix(c, pal[4], col * (k == 0 ? 0.45 : 0.12));
        h += (Nep() ? -0.55 : 0.5 * kd) * in_ - 0.25 * rim;
    }
    if (Nep()) {
        // Белые облака из метанового льда стоят на полсотни километров выше синей глубины:
        // спутники Большого пятна у его южной кромки, «Скутер», полосы штрихов вдоль ветра.
        float cb = 0.0;
        float lb = mix(asin(clamp(q.y, -1.0, 1.0)), lm, 0.30);      // облака молодые: ветер ещё не скрутил их в молнии
        vec3 qw = normalize(mix(q, qm, 0.45));
        float wisp = Fbm(vec3(qw.x * 4.5, lb * 46.0, qw.z * 4.5) + so + 5.0, 6) + 0.30 * Fbm(vec3(qs.x * 34.0, qs.y * 190.0, qs.z * 34.0) + so, 5);
        for (int k = 0; k < 2; k++) {
            float sg, kd; vec4 s = Spot(k, sg, kd);
            vec3 d = q - s.xyz, e = normalize(vec3(s.z, 0.0, -s.x)), n = cross(s.xyz, e);
            vec2 g = vec2(dot(d, e) / 2.0, dot(d, n)) / s.w;
            float r = length(g), south = smoothstep(0.05, -0.75, g.y / max(r, 0.2));
            if (k == 0) cb += exp(-pow((r - 1.32 - 0.20 * wisp) / 0.20, 2.0)) * south * smoothstep(-0.10, 0.42, wisp + 0.10);
            else cb += 0.9 * exp(-pow(r / 0.42, 2.0)) * smoothstep(-0.25, 0.30, wisp);
        }
        float lw[5] = float[5](-0.70, -0.52, 0.47, -1.16, 0.62), aw[5] = float[5](1.0, 0.75, 0.80, 0.55, 0.50);
        for (int k = 0; k < 5; k++) {
            float fk = float(k), pt = Noise(vec3(qw.x * 2.6, fk * 7.0 + so, qw.z * 2.6));
            cb += aw[k] * exp(-pow((lb - lw[k] - 0.05 * pt) / 0.046, 2.0)) * (0.80 * smoothstep(0.10, 0.62, wisp + 0.75 * pt - 0.03) + 0.16 * smoothstep(-0.25, 0.45, pt + 0.4 * wisp));
        }
        cb = clamp(cb, 0.0, 1.0);
        c = mix(c, vec3(0.62, 0.74, 0.88), cb * 0.86);
        h += 1.3 * cb;
    } else if (Icy()) {
        // перистые облака метанового льда: короткие яркие штрихи вдоль ветра
        float cb = 0.0;
        for (int k = 0; k < 5; k++) {
            float fk = float(k), bl = (SU(140.0 + fk) - 0.5) * 2.0;
            cb += exp(-pow((lm - bl) / 0.045, 2.0)) * smoothstep(0.22, 0.60, Fbm(vec3(qm.x * 3.0, lm * 50.0, qm.z * 3.0) + so + fk * 9.0, 6) + 0.16 * SU(150.0 + fk));
        }
        c = mix(c, vec3(0.82, 0.87, 0.90), clamp(cb, 0.0, 1.0) * (u_look == 30 ? 0.35 : 0.8));
        h += 0.9 * clamp(cb, 0.0, 1.0);
    }
    return vec4(c, h);
}

float HAt(ivec2 p, vec2 d) {
    ivec2 q = p + ivec2(floor(d + 0.5)), z = ivec2(u_size);
    return texelFetch(u_tex, ivec2((q.x % z.x + z.x) % z.x, clamp(q.y, 0, z.y - 1)), 0).a;
}

void main() {
    if (u_pass == 0) { o0 = Psi(DirOf(gl_FragCoord.xy)); o1 = vec4(0.0); return; }
    if (u_pass == 1) { o0 = Vel(gl_FragCoord.xy); o1 = vec4(0.0); return; }
    if (u_pass == 2) { o0 = 0.5 * (Shade(gl_FragCoord.xy + vec2(0.23, -0.23)) + Shade(gl_FragCoord.xy + vec2(-0.23, 0.23))); o1 = vec4(0.0); return; }
    ivec2 ip = ivec2(gl_FragCoord.xy);
    vec4 v = texelFetch(u_tex, ip, 0);
    float lat = (0.5 - gl_FragCoord.y / u_size.y) * PI, st = clamp(1.0 / max(cos(lat), 0.02), 1.0, 40.0);
    // у полюсов точки карты сжаты по долготе - шаг берём шире
    float hE = HAt(ip, vec2(st, 0.0)), hW = HAt(ip, vec2(-st, 0.0)), hN = HAt(ip, vec2(0.0, -1.0)), hS = HAt(ip, vec2(0.0, 1.0));
    float K = u_look == 3 ? 0.46 : (u_look == 4 ? 0.16 : (u_look == 6 ? 0.20 : (Nep() ? 0.34 : (Haze() ? 0.30 : (Icy() ? 0.45 : 0.62)))));
    vec2 sl = vec2(hE - hW, hN - hS) * K;
    // борозду закрывают соседние гребни: света в ней меньше, и до глаза он идёт сквозь дымку
    float occ = 0.0;
    for (int k = 0; k < 24; k++) {
        float r = k < 8 ? 3.0 : (k < 16 ? 8.0 : 19.0), a = float(k) * 0.7854 + float(k / 8) * 0.26;
        occ += max(HAt(ip, vec2(cos(a) * st, sin(a)) * r) - v.a, 0.0) / (0.10 + 0.012 * r);
    }
    float ao = exp(-occ / 24.0 * K * 0.85);
    vec3 c = v.rgb * pow(vec3(ao), vec3(0.88, 1.0, 1.10)) * (1.0 + 0.18 * K);
    o0 = vec4(ToSrgb(c), 0.0);
    sl = sl / (1.0 + abs(sl));
    o1 = vec4(sl * 0.5 + 0.5, clamp(0.5 + 0.25 * v.a, 0.0, 1.0), 0.0);
}
