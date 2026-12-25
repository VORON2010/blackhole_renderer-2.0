#version 330 core
// Ближайшая туманность в крупном объёме: считается на видеокарте один раз, при подлёте.
// Из assets/sky/volumes берётся только грубая раскладка (где газ, какого он состава, где
// тела пыли), вся структура - турбулентность, волокна, прожилки, тени - считается здесь.
//
// Проход 0: rgb - излучение газа до освещения, a - поглощение пылью.
// Проход 1: свет звёзд скопления сквозь эту пыль: ионизация, кромки, рассеяние.
// Проход 2: калибровка. Смотрим на готовый объём спереди и сравниваем цвет зон (сетка
// 40 x 40) с замерами снимка (tools/make_zone_targets.py). Проход 3: поправка в объём.
// Срез объёма за вызов, z - u_z.
layout(location = 0) out vec4 o0;

uniform int u_pass;
uniform float u_z;
uniform float u_size;
uniform int u_slot;
uniform int u_cls;
uniform float u_seed;
uniform sampler3D u_vol;      // грубые объёмы, слоты друг за другом
uniform float u_volN, u_volD;
uniform sampler3D u_surf;
uniform sampler3D u_noise;
uniform sampler3D u_a;        // результат прошлого прохода
uniform sampler2D u_zones;    // замеры цвета зон, 9 плиток
uniform sampler2D u_cal;      // поправка из прохода 2
uniform float u_rim;          // Кошачий Глаз: белёсая кромка больших пузырей и оболочки
uniform float u_gain;         // яркость грубого объёма (kVolGain)

float N(vec3 p) {
    vec3 q = p * 4.0, i = floor(q), f = q - i;
    f = mix(f, f * f * (3.0 - 2.0 * f), 0.5);
    return textureLod(u_noise, (mod(i, 256.0) + f + 0.5) / 256.0, 0.0).r;
}
vec3 N3(vec3 p) { return vec3(N(p), N(p + vec3(8.3, 2.8, 21.4)), N(p + vec3(4.1, 26.6, 9.0))); }
const mat3 Q = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float Fbm(vec3 p, int oct, float g) { float a = 1.0, s = 0.0; for (int k = 0; k < oct; k++) { s += a * N(p); p = Q * p * 2.07 + 3.7; a *= g; } return s; }
// гребни: острые там, где шум проходит через ноль; каждый следующий масштаб живёт на предыдущем
float Ridge(vec3 p, int oct) {
    float a = 0.55, s = 0.0, w = 1.0;
    for (int k = 0; k < oct; k++) { float r = 1.0 - min(abs(N(p)) * 2.6, 1.0); r *= r; s += a * r * w; w = clamp(r * 1.8, 0.0, 1.0); p = Q * p * 2.13 + 5.1; a *= 0.56; }
    return s;
}
vec4 Coarse(vec3 c) {
    // сами объёмы сняты в квадрате и к его краю гаснут: дальше середины берём цвет ближней зоны
    float m = max(abs(c.x), max(abs(c.y), abs(c.z))); c *= min(1.0, (0.58 + 0.10 * smoothstep(0.58, 1.0, m)) / max(m, 1e-3));
    vec3 u = clamp(c * 0.5 + 0.5, 0.5 / u_volD, 1.0 - 0.5 / u_volD);
    vec4 v = textureLod(u_vol, vec3(u.xy, (float(u_slot) + u.z) / u_volN), 0.0);
    return vec4(v.rgb * v.rgb * v.rgb, v.a * v.a * 60.0);
}
vec3 Surf(vec3 c) {
    vec3 u = clamp(c * 0.5 + 0.5, 0.004, 0.996);
    return (textureLod(u_surf, vec3(u.xy, (float(u_slot > 14 ? u_slot - 6 : u_slot) + u.z) / 15.0), 0.0).rgb * 2.0 - 1.0) * 0.12;
}
bool Gold() { return u_slot == 3 || u_slot == 28; }      // столпы и Мистическая гора: золотистая кромка
bool Solid() { return u_cls == 1 || u_cls == 3; }
// предел плотности пыли в канале a: тела столпов вчетверо плотнее прочих облаков (то же в DeepSky.glsl)
float DM() { return Solid() ? 420.0 : 120.0; }
// клубы: выпуклые комья с резкими складками между ними

// Тела пыли - цепочки сужающихся капсул; положение и толщина сняты со снимков (x, y кадра),
// глубина - своя. xyz - точка, w - радиус; w < 0 - начало новой цепочки.
const int BP = 20, BH = 22, BM = 24;
const vec4 PIL[20] = vec4[20](
    vec4(-0.20, -0.72, -0.16, -0.115), vec4(-0.32, -0.42, -0.14, 0.095), vec4(-0.36, -0.10, -0.10, 0.125), vec4(-0.33, 0.20, -0.05, 0.225), vec4(-0.33, 0.46, 0.00, 0.19),
    vec4(0.19, -0.46, -0.26, -0.060), vec4(0.12, -0.14, -0.22, 0.105), vec4(0.05, 0.20, -0.14, 0.140), vec4(0.14, 0.52, -0.05, 0.16),
    vec4(0.39, -0.16, 0.10, -0.045), vec4(0.42, 0.10, 0.12, 0.050), vec4(0.33, 0.40, 0.06, 0.115), vec4(0.24, 0.66, 0.02, 0.18),
    vec4(0.10, 0.04, -0.16, -0.05), vec4(0.40, 0.04, 0.08, 0.045),
    vec4(-0.43, 0.56, 0.10, -0.045), vec4(-0.38, 0.86, 0.10, 0.20), vec4(0.00, 0.80, -0.02, 0.24), vec4(0.34, 0.92, 0.05, 0.24), vec4(0.34, 1.10, 0.05, 0.30));
const vec4 HOR[22] = vec4[22](
    vec4(-0.10, -0.68, 0.00, -0.055), vec4(0.00, -0.55, 0.02, 0.130), vec4(0.20, -0.46, 0.06, 0.150), vec4(0.40, -0.47, 0.10, 0.115), vec4(0.55, -0.28, 0.14, 0.085), vec4(0.46, -0.05, 0.08, 0.180), vec4(0.30, 0.25, 0.03, 0.220),
    vec4(0.02, -0.48, 0.02, -0.240), vec4(-0.16, -0.44, -0.05, 0.230), vec4(-0.32, -0.35, -0.09, 0.200), vec4(-0.46, -0.24, -0.12, 0.160), vec4(-0.55, -0.15, -0.13, 0.105),
    vec4(0.24, -0.36, 0.04, -0.230), vec4(0.26, -0.08, 0.02, 0.270), vec4(0.22, 0.20, 0.00, 0.270), vec4(0.06, 0.52, 0.00, 0.290), vec4(0.00, 0.90, 0.00, 0.40),
    vec4(-0.62, 0.86, 0.05, -0.220), vec4(-0.25, 0.80, 0.00, 0.260), vec4(0.30, 0.86, -0.02, 0.280), vec4(0.75, 0.92, 0.05, 0.250), vec4(0.95, 1.00, 0.05, 0.250));
// Мистическая гора в Киле: шпиль, левый горб, плечо справа и рукав, который ветер звёзд оттянул вбок
const vec4 MYS[24] = vec4[24](
    vec4(0.05, -0.44, -0.10, -0.030), vec4(0.04, -0.28, -0.10, 0.062), vec4(0.03, -0.10, -0.08, 0.085), vec4(0.00, 0.12, -0.04, 0.170), vec4(0.02, 0.42, 0.00, 0.225), vec4(0.02, 0.80, 0.02, 0.300), vec4(0.00, 1.15, 0.02, 0.380),
    vec4(-0.12, -0.17, -0.20, -0.040), vec4(-0.16, 0.02, -0.20, 0.105), vec4(-0.20, 0.20, -0.16, 0.130), vec4(-0.15, 0.55, -0.08, 0.200),
    vec4(0.22, -0.13, 0.04, -0.026), vec4(0.19, 0.01, 0.02, 0.070), vec4(0.12, 0.16, 0.00, 0.130),
    vec4(0.16, 0.06, 0.05, -0.085), vec4(0.34, 0.075, 0.10, 0.062), vec4(0.52, 0.07, 0.14, 0.042), vec4(0.68, -0.01, 0.17, 0.032), vec4(0.84, -0.13, 0.20, 0.018),
    vec4(0.17, 0.28, -0.36, -0.035), vec4(0.19, 0.48, -0.34, 0.070), vec4(0.14, 0.85, -0.28, 0.120),
    vec4(-0.55, 0.62, 0.22, -0.060), vec4(-0.36, 0.86, 0.16, 0.170));
float Billow(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < oct; k++) { s += a * min(abs(N(p)) * 2.4, 1.0); p = Q * p * 2.03 + 4.3; a *= 0.53; }
    return s;
}
float BodyD(vec3 p) {
    float d = 9.0; int n = u_slot == 3 ? BP : (u_slot == 28 ? BM : BH); vec4 a = vec4(0.0);
    for (int i = 0; i < n; i++) {
        vec4 b = u_slot == 3 ? PIL[i] : (u_slot == 28 ? MYS[i] : HOR[i]);
        if (b.w > 0.0) {
            vec3 ab = b.xyz - a.xyz, ap = p - a.xyz; float h = clamp(dot(ap, ab) / dot(ab, ab), 0.0, 1.0);
            float x = length(ap - ab * h) - mix(abs(a.w), b.w, h) * (u_slot == 3 ? 0.78 : 1.0), k = 0.045, m = clamp(0.5 + 0.5 * (d - x) / k, 0.0, 1.0);
            d = mix(d, x, m) - k * m * (1.0 - m);
        }
        a = b;
    }
    return d;
}
bool Shell() { return u_cls >= 5 && u_cls <= 7; }
bool Fil() { return u_cls == 0 || u_cls == 8; }
// где горячие звёзды (в кубе -1..1)
vec3 Star(int k) {
    vec3 s = u_cls == 3 ? vec3(0.12, -0.90, -0.30) : (u_cls == 1 ? vec3(0.18, -0.92, 0.05) : (u_cls == 2 ? vec3(0.14, -0.19, 0.06) : vec3(0.0, -0.06, -0.04)));
    if (k == 1) s += u_cls == 2 ? vec3(-0.42, 0.22, 0.15) : (u_cls == 4 ? vec3(0.10, 0.12, 0.05) : vec3(-0.35, 0.02, 0.25));
    return s;
}

float G2(float x) { return exp(-x * x); }
float Sq_(float x) { return x * x; }
// стенка: изнутри резкая, наружу сходит плавно
float Wall(float x, float wi, float wo) { return G2(x / (x < 0.0 ? wi : wo)); }
// Расстояния до трёх ближайших точек: x - до ближней, y - 2-я минус 1-я (стенки ячеек), z - 3-я минус 1-я (рёбра)
vec3 Wor(vec3 p) {
    vec3 ip = floor(p), fp = p - ip; float a = 9.0, b = 9.0, c = 9.0;
    for (int k = 0; k < 27; k++) {
        vec3 o = vec3(k % 3, (k / 3) % 3, k / 9) - 1.0, h = fract((ip + o) * vec3(0.1031, 0.1030, 0.0973)); h += dot(h, h.yxz + 33.33); h = fract((h.xxy + h.yxx) * h.zyx);
        float d = length(o + 0.1 + 0.8 * h - fp);
        if (d < a) { c = b; b = a; a = d; } else if (d < b) { c = b; b = d; } else c = min(c, d);
    }
    return vec3(a, b - a, c - a);
}
float Seg(vec2 p, vec2 a, vec2 b) { vec2 d = b - a; return length(p - a - d * clamp(dot(p - a, d) / dot(d, d), 0.0, 1.0)); }
// Кольцо: внешний край рвётся языками вдоль лучей от звезды; больше нуля - язык наружу, меньше - вырез
float RingRag(vec3 c) {
    float r = length(c); vec3 d = c / max(r, 1e-3), so = vec3(u_seed) + 71.0;
    vec3 q = d + 0.10 * N3(c * 5.0 + so);
    float big = N(q * 2.3 + so), mid = N(q * 6.0 + c * 1.2 + so + 9.0), f = Ridge(q * 8.0 + c * 1.5 + so + 21.0, 5);
    return (0.20 * big + 0.17 * mid + 0.42 * (f - 0.42)) * smoothstep(0.30, 0.56, r);
}
int ZoneRow() { return u_slot <= 8 ? u_slot : (u_slot > 22 && u_slot < 26 ? u_slot - 14 : (u_slot == 9 || u_slot == 10 ? u_slot + 3 : -1)); }
bool Radio() { return u_slot == 9 || u_slot == 10; }
// Радиогалактики: эллипс старых звёзд, струи из ядра и раздутые ими доли плазмы.
void RadioGal(vec3 c, vec3 so, out vec3 e, out float du) {
    e = vec3(0.0); du = 0.0;
    vec3 w = N3(c * 3.0 + so), p = c + 0.030 * w + 0.012 * N3(c * 8.0 + so + 4.0);
    if (u_slot == 10) {
        // Геркулес A: струи длиной в полтора миллиона световых лет, в дальней доле - кольца,
        // следы прошлых вспышек ядра; у оболочек светится тонкий край
        vec3 o = vec3(0.02, -0.02, 0.0), ax = normalize(vec3(0.885, 0.445, 0.14)), m = c - o;
        float r = length(m * vec3(1.0, 1.25, 1.1)); e += vec3(1.25, 1.10, 0.85) * (2.2 * exp(-r / 0.022) + 0.25 * exp(-r / 0.075));
        for (int k = 0; k < 2; k++) {
            vec3 a = k == 0 ? -ax : ax; float h = dot(m, a);
            vec3 lc = k == 0 ? vec3(-0.60, -0.32, -0.08) : vec3(0.57, 0.29, 0.08), q = p - lc; float along = dot(q, a);
            vec3 pr = q - a * along; float E = length(vec3(along / (k == 0 ? 0.30 : 0.36), length(pr) / 0.255, 0.0)) + 0.16 * N(q * 4.5 + so + float(k) * 7.0) + 0.07 * N(q * 11.0 + so);
            float f1 = Ridge(q * vec3(3.2) + 0.8 * w + so, 6), f2 = Ridge(q * 7.0 + 1.2 * w + so + 20.0, 5);
            // оболочка: тонкая кожа и волокна внутри
            float f3 = Ridge(q * 13.0 + 1.6 * w + so + 41.0, 5), hot = smoothstep(0.95, 0.15, length(q - a * 0.10) / 0.30), En = E + 0.16 * (0.5 - f1) + 0.12 * (0.5 - f3);
            e += mix(vec3(1.35, 0.30, 0.46), vec3(1.50, 0.80, 0.86), hot * f2) * (0.10 * Wall(En - 0.95, 0.11, 0.05) + 0.24 * smoothstep(1.04, 0.45, En)) * (0.10 + 2.4 * f1 * f1 * f2 + 2.6 * f2 * f2 * f3 * (0.4 + hot));
            // кольца
            for (int j = 0; j < 3; j++) {
                float R = (k == 0 ? 0.13 : 0.10) + 0.075 * float(j); vec3 cq = q + a * (k == 0 ? 0.02 : 0.10 - 0.09 * float(j));
                float x = length(vec3(dot(cq, a) * 1.15, length(cq - a * dot(cq, a)), 0.0)) + 0.018 * N(q * 6.0 + so + float(j));
                e += vec3(1.45, 0.62, 0.74) * G2((x - R) / 0.010) * (k == 0 ? 0.35 : 1.0) * (0.35 + 1.2 * f2) * smoothstep(1.05, 0.9, E);
            }
            // струя: узкая, с узлами, к доле расходится факелом и вихрится
            float t = clamp(h / 0.66, 0.0, 1.0); vec3 off = m - a * h + (0.020 * N3(vec3(h * 5.0, float(k) * 9.0, 3.0)) + 0.05 * t * t * N3(c * 7.0 + so + 9.0)) * smoothstep(0.05, 0.5, h);
            float wd = 0.0045 + 0.012 * t + 0.100 * pow(t, 4.0), kn = 0.45 + 1.1 * smoothstep(0.0, 0.6, N(vec3(h * 11.0, 2.0, float(k) * 5.0)));
            e += vec3(1.55, 0.95, 1.05) * 1.8 * step(0.0, h) * smoothstep(k == 0 ? 0.86 : 0.76, 0.52, h) * G2(length(off) / wd) * kn * (0.6 + 1.2 * f2) * mix(2.6, k == 0 ? 1.7 : 1.0, t);
        }
    } else {
        // Центавр A: гигантский эллипс, поперёк - пылевой диск проглоченной спирали, изогнутый
        // как шляпа, со звёздными яслями по краю; из ядра - струи и доли
        vec3 m = c; float r = length(m * vec3(1.0, 0.94, 1.0));
        e += vec3(1.12, 0.98, 0.80) * (1.05 / (1.0 + pow(r / 0.040, 2.35)) + 0.012 * exp(-r / 0.26));
        vec3 n = normalize(vec3(0.50, 0.82, 0.17)), u = normalize(vec3(0.84, -0.52, 0.10)); u = normalize(u - n * dot(u, n)); vec3 v = cross(n, u);
        vec3 pd = c + 0.018 * w + 0.010 * N3(c * 9.0 + so); float x = dot(pd, u), y = dot(pd, v), rho = length(vec2(x, y)), ph = atan(y, x);
        float h = dot(pd, n) - 0.13 * rho * rho * sin(ph * 1.0 + 0.9) - 0.026 * smoothstep(0.1, 0.5, rho) * sin(2.0 * ph + 2.4 * rho * 3.0);
        float th = 0.008 + 0.022 * rho, band = smoothstep(0.045, 0.11, rho) * smoothstep(0.58, 0.36, rho + 0.10 * N(pd * 4.0 + so));
        float cl = Fbm(vec3(x, y, h * 2.2) * 10.5 + so, 6, 0.66), rd = Ridge(vec3(x, y, h * 2.0) * 13.0 + 0.7 * w + so + 14.0, 6);
        du = 230.0 * band * G2(h / th) * pow(clamp(0.60 + 1.25 * cl + 1.5 * (rd - 0.38), 0.0, 1.7), 1.5) + 30.0 * band * G2(h / (2.6 * th)) * smoothstep(0.55, 0.85, rd);
        // ясли: голубые скопления и розовый водород
        float st = pow(clamp(N(pd * 26.0 + so) * 1.7, 0.0, 1.0), 2.0) * G2((h - 0.004) / (0.9 * th)) * smoothstep(0.12, 0.25, rho) * band;
        e += st * mix(vec3(0.55, 0.80, 1.5), vec3(1.6, 0.42, 0.42), step(0.10, N(pd * 9.0 + 5.0))) * 0.30 + vec3(1.35, 0.72, 0.26) * 0.30 * band * G2(h / (1.4 * th)) * (0.4 + rd);
        for (int k = 0; k < 2; k++) {
            vec3 lc = k == 0 ? vec3(-0.33, -0.55, -0.10) : vec3(0.36, 0.46, 0.10), a = normalize(lc); float hh = dot(c, a);
            vec3 q = p - lc * 0.92; float al = dot(q, a), E = length(vec3(al / 0.24, length(q - a * al) / 0.150, 0.0)) + 0.75 * N(c * 3.4 + so + float(k) * 9.0) + 0.45 * N(c * 8.0 + so) + 0.25 * N(c * 19.0 + so);
            float f = Ridge(q * 5.0 + so + 0.9 * w, 6), f2 = Ridge(q * 13.0 + so + 1.4 * w, 5);
            e += (k == 0 ? vec3(1.30, 0.80, 0.32) : mix(vec3(1.25, 0.80, 0.38), vec3(0.42, 0.62, 1.25), smoothstep(0.6, 1.0, E))) * 0.42 * smoothstep(1.10, 0.10, E) * (0.12 + 1.6 * f * f + 2.4 * f * f2 * f2);
            vec3 off = c - a * hh + 0.016 * N3(vec3(hh * 7.0, 1.0, float(k) * 4.0)) * smoothstep(0.0, 0.3, hh);
            e += vec3(0.55, 0.75, 1.35) * step(0.0, hh) * smoothstep(0.42, 0.30, hh) * G2(length(off) / (0.006 + 0.035 * hh)) * (0.35 + 0.9 * smoothstep(-0.1, 0.4, N(vec3(hh * 14.0, 7.0, float(k))))) * (k == 0 ? 0.8 : 0.35);
        }
    }
    float cut = smoothstep(1.0, 0.86, length(c)); e *= cut; du *= cut;
}
// Планетарные туманности строим по их настоящему устройству, а не по пятну со снимка.
// Цвет - линии газа слоями: у звезды гелий и кислород, дальше водород с азотом.
void Planetary(vec3 c, vec3 so, out vec3 e, out float du) {
    e = vec3(0.0); du = 0.0;
    vec3 p = c + 0.045 * N3(c * 2.3 + so) + 0.018 * N3(c * 6.1 + so + 5.0) + 0.007 * N3(c * 15.0 + so + 9.0);
    float r = max(length(p), 1e-3); vec3 d = p / r;
    // лучи и нити: рисунок по направлению от звезды, вдоль луча почти не меняется
    float ray = Ridge(d * 4.6 + p * 0.55 + so, 6), web = Ridge(p * 5.5 + so + 13.0, 5);
    const vec3 OIII = vec3(0.16, 0.86, 1.10), HEL = vec3(0.16, 0.38, 1.05), HA = vec3(1.55, 0.34, 0.24), NII = vec3(1.35, 0.16, 0.10), GLD = vec3(1.35, 0.92, 0.34);
    if (u_slot == 25) {
        // Бабочка: звезду туго опоясывает тор пыли, ветер вырывается вдоль оси двумя крыльями;
        // стенки крыльев - веер волокон, дальние концы рвутся на языки
        vec3 o = vec3(0.10, -0.05, 0.0), ax = normalize(vec3(0.40, -0.91, 0.16)), m = p - o; float h = dot(m, ax), s = sign(h), H = abs(h);
        vec3 pr = m - ax * h; float q = length(pr); vec3 dq = pr / max(q, 1e-3);
        float fan = Ridge(vec3(dq * 2.6 + ax * s * 3.0) + p * 1.6 + so, 6), fine = Ridge(vec3(dq * 6.5) + ax * h * 2.2 + so + 8.0 + 0.5 * p, 5);
        float wv = N(dq * 1.7 + ax * s * 5.0 + so), Rw = 0.030 + 0.50 * pow(H, 0.72) * (1.0 + 0.85 * wv), x = (q + 0.05 * H * N(p * 7.0 + so)) / Rw - 1.0;
        float len = 0.86 + 0.55 * N(dq * 2.4 + ax * s * 7.0 + so) + 0.25 * fan, tip = smoothstep(len, len * 0.62, H);
        vec3 cw = mix(vec3(1.25, 0.90, 1.15), vec3(1.60, 0.52, 0.22), smoothstep(0.16, 0.62, H + 0.35 * (fan - 0.4)));
        e = cw * Wall(x, 0.22, 0.09) * (0.10 + 0.8 * fan * fan + 0.9 * fine * fine * fine + 1.7 * web * web) * tip / (0.20 + 1.4 * H);
        e += mix(vec3(0.95, 0.80, 1.20), vec3(0.16, 0.60, 0.50), smoothstep(0.12, 0.45, H)) * smoothstep(0.0, -0.35, x) * tip * (0.12 + 0.9 * web * web) * 0.55 / (0.25 + 1.6 * H);
        e += vec3(1.6, 0.42, 0.12) * tip * smoothstep(0.35, 0.8, H) * G2(x / 0.40) * pow(fine, 4.0) * 2.2;
        e += vec3(1.3, 1.1, 1.2) * 1.6 * G2(length(m) / 0.045);
        du = 50.0 * G2(h / 0.009) * smoothstep(0.02, 0.05, q) * smoothstep(0.15, 0.07, q) * (0.5 + web) + 14.0 * smoothstep(0.6, 0.9, web) * tip * smoothstep(0.35, 0.0, abs(x));
    } else if (u_slot == 24) {
        // Пузырь: ветер горячей звезды выдавливает вокруг себя газ облака. Где облако плотнее,
        // фронт отстал и смят, где реже - ушёл вперёд и рвётся; сама оболочка - несколько
        // перехлёстнутых листов, видных с ребра струйками.
        vec3 o = vec3(0.10, 0.10, 0.0), m = c - o, dm = normalize(m), w3 = N3(c * 2.3 + so), w4 = N3(c * 7.0 + so + 4.0);
        float rr_ = length(m), cs = dot(dm, normalize(vec3(-0.72, -0.62, 0.15)));      // к плотному облаку
        float R0 = 0.60 - 0.055 * smoothstep(0.1, 1.0, cs) + 0.085 * N(dm * 1.5 + so) + 0.060 * N(dm * 3.6 + so + 2.0) + 0.024 * N(dm * 9.0 + so);
        vec3 fp = dm * 2.2 + 0.40 * w3 + 0.10 * w4;
        float s1 = Ridge(fp * vec3(1.0, 1.0, 1.3) + so, 6), s2 = Ridge(fp * 2.7 + so + 31.0, 5), pt = smoothstep(-0.45, 0.35, N(dm * 1.9 + so + 17.0) + 0.55 * cs + 0.10);
        float sheets = 0.0;
        for (int k = 0; k < 4; k++) {
            float fk = float(k), Rk = R0 * (1.0 - 0.035 * fk) + 0.030 * N(dm * (2.4 + fk) + so + fk * 11.0) + 0.010 * N(c * 16.0 + so + fk), x = rr_ - Rk;
            float lk = smoothstep(-0.30, 0.45, N(dm * (2.2 + 0.7 * fk) + so + 50.0 + fk * 9.0) + 0.15);
            sheets += (k == 0 ? 1.0 : 0.55) * Wall(x, 0.017 + 0.010 * s1, 0.0055) * lk * (0.10 + 1.5 * s1 * s1 + 1.8 * s2 * s2 * s2);
        }
        float x0 = rr_ - R0, inn = smoothstep(0.01, -0.03, x0);
        vec3 cw = mix(vec3(0.95, 0.80, 0.62), vec3(0.42, 0.64, 1.25), smoothstep(-0.55, 0.25, cs + 0.3 * w3.x));
        e = cw * sheets * sheets / (0.55 + sheets) * (0.16 + 0.62 * pt);
        // тонкая плёнка по всей сфере: на просвет видна кольцом даже там, где листов нет
        e += mix(vec3(0.34, 0.52, 1.10), vec3(0.95, 0.52, 0.40), smoothstep(-0.2, 0.5, N(dm * 1.6 + so + 23.0))) * Wall(rr_ - R0, 0.020, 0.006) * (0.13 + 0.42 * s1 * s1);
        // за фронтом - остывающая бахрома, сорванная с оболочки внутрь
        e += cw * 0.16 * inn * exp(x0 / 0.10) * (0.10 + 2.0 * s2 * s2 * web) * (0.25 + pt);
        // полость у звезды: ветер светится клочьями
        e += vec3(0.42, 0.50, 1.20) * 0.26 * inn * exp(-length(c - vec3(-0.17, -0.10, 0.0)) / 0.15) * (0.10 + 2.4 * web * web * (0.5 + s2));
        e += vec3(0.16, 0.26, 0.62) * 0.022 * inn * (0.5 + 2.0 * web * web);
        // облако снаружи: сгустки с горящей кромкой к звезде, полость ветра в нём выдута
        float F = Fbm(c * 2.6 + 0.6 * w3 + so, 7, 0.62), fil = Ridge(c * 5.0 + 0.5 * w3 + so + 71.0, 6);
        float out_ = smoothstep(-0.015, 0.055, x0 + 0.030 * F), body = F + 1.25 * smoothstep(0.40, -0.70, c.x + 0.80 * c.y + 0.45) - 0.66;
        float g = smoothstep(0.0, 0.40, body) * out_, sk = G2((body - 0.06) / 0.10) * smoothstep(-0.25, 0.25, N(c * 2.2 + so + 3.0)) * out_;
        e += (vec3(1.20, 0.86, 0.26) * 1.5 * sk * (0.25 + 1.5 * fil * fil) + vec3(0.20, 0.42, 0.50) * 0.17 * g * (0.4 + 1.3 * fil));
        e += mix(vec3(0.13, 0.18, 0.46), vec3(0.55, 0.32, 0.18), smoothstep(-0.3, 0.3, F + 0.4 * c.y)) * 0.050 * exp(1.5 * F) * out_;
        // сжатый газ сразу перед фронтом
        e += vec3(0.62, 0.52, 0.46) * 0.16 * out_ * exp(-max(x0, 0.0) / 0.055) * fil * (0.4 + pt);
        // узел плотного газа внутри, его испаряет звезда
        for (int k = 0; k < 2; k++) {
            vec3 kq = p + 0.035 * w4; float f_ = k == 0 ? Seg(kq.xy, vec2(0.00, -0.14), vec2(0.10, -0.40)) : Seg(kq.xy, vec2(-0.07, -0.18), vec2(-0.10, -0.24));
            float kr = length(vec2(f_, kq.z)) + 0.030 * (0.5 - fil);
            e += vec3(1.45, 0.95, 0.34) * (1.7 * Wall(kr - 0.022, 0.014, 0.008) + 0.35 * exp(-kr / 0.030)) * (0.15 + 1.8 * web * web); du += 90.0 * smoothstep(0.022, 0.008, kr);
        }
        du += 34.0 * g * (1.0 - 0.7 * sk);
    } else if (u_slot == 5) {
        // Улитка: два кольца под большим углом друг к другу, внутри - тысячи кометных узлов
        vec3 a1 = normalize(vec3(0.30, 0.18, 0.94)), a2 = normalize(vec3(-0.62, 0.34, 0.70));
        float h1 = dot(p, a1), q1 = length(p - h1 * a1), h2 = dot(p, a2), q2 = length(p - h2 * a2);
        float arc = smoothstep(-0.25, 0.35, N(d * 1.1 + so + 3.0) + 0.45 * d.x);
        float k1 = Wall(q1 - 0.37, 0.045, 0.12) * G2(h1 / 0.12), k2 = Wall(q2 - 0.57, 0.030, 0.075) * G2(h2 / 0.075) * (0.15 + 0.85 * arc);
        float st = 0.35 + 0.35 * ray * ray + 2.6 * web * web * web;
        float t = (q1 - 0.37) / 0.13 + 0.45 * (ray - 0.45) + 0.35 * N(p * 6.0 + so);
        vec3 c1 = mix(OIII * 0.9, vec3(1.25, 0.72, 0.62), smoothstep(-0.55, -0.15, t)); c1 = mix(c1, HA, smoothstep(0.05, 0.40, t)); c1 = mix(c1, NII, smoothstep(0.8, 1.4, t));
        e = c1 * k1 * st * 0.80 + mix(HA, NII, 0.5) * k2 * st * 0.40;
        e += OIII * 0.42 * smoothstep(0.42, 0.20, q1) * G2(h1 / 0.22) * (0.5 + web);
        // холодный внешний газ: редкие лучи и обрывки дуг
        e += NII * 0.20 * smoothstep(0.42, 0.62, r) * smoothstep(0.98, 0.60, r) * pow(ray, 3.0) * 0.9 * G2(h1 / 0.40);
        e += HA * 0.16 * Wall(r - 0.80 - 0.06 * N(d * 1.7 + so), 0.018, 0.05) * smoothstep(0.1, 0.5, N(d * 1.3 + so + 30.0) + 0.2);
    } else if (u_slot == 26) {
        // Гантель: толстое тело, перетянутое поперёк оси; по двум концам - яркие рыжие шапки,
        // между ними зелёно-голубой кислород, по бокам бледные крылья почти до круга
        vec3 ax = normalize(vec3(0.42, -0.90, 0.10)), q0 = c + 0.030 * N3(c * 3.0 + so) + 0.014 * N3(c * 8.0 + so + 3.0); float h = dot(q0, ax), H = abs(h);
        vec3 pr = q0 - ax * h; float q = length(pr); vec3 dq = pr / max(q, 1e-3);
        float F = Fbm(q0 * 4.2 + so, 7, 0.60), fil = Ridge(q0 * 6.0 + 0.5 * N3(q0 * 4.0 + so) + so + 12.0, 6), fr = Ridge(q0 * 13.0 + so + 27.0, 5);
        // дальше от звезды газ вытянут её светом в лучи
        float rl = smoothstep(0.12, 0.42, r); fil = mix(fil, Ridge(d * 3.6 + r * 1.3 + 0.30 * N3(q0 * 3.0 + so) + so + 14.0, 6), 0.65 * rl); fr = mix(fr, Ridge(d * 8.5 + r * 3.0 + 0.25 * N3(q0 * 6.0 + so) + so + 29.0, 5), 0.60 * rl);
        float Rb = 0.20 + 0.34 * smoothstep(0.02, 0.44, H) + 0.030 * N(dq * 2.0 + so), xb = q / Rb - 1.0 + 0.26 * F + 0.20 * (0.45 - fil), cap = 0.47 + 0.030 * N(dq * 2.4 + ax * h * 3.0 + so);
        float in_ = smoothstep(0.30, -0.42, xb) * smoothstep(cap + 0.03, cap - 0.05, H);
        e = mix(vec3(0.20, 0.92, 0.86), vec3(0.34, 0.62, 1.10), smoothstep(0.25, 0.0, r + 0.1 * F)) * in_ * (0.03 + 1.6 * fil * fil * fil + 2.4 * fr * fil * fil) * 0.95 * exp(0.9 * F);
        // шапки: рваный фронт азота, снаружи резкий
        float xc = H - cap + 0.035 * F, capm = smoothstep(1.12, 0.75, q / 0.52);
        e += mix(vec3(1.60, 0.50, 0.24), vec3(1.55, 0.18, 0.13), smoothstep(-0.05, 0.03, xc)) * Wall(xc, 0.075, 0.014) * capm * (0.03 + 2.2 * fil * fil * fil + 3.2 * fr * fr * fil) * 0.62;
        // стенка тела с боков
        e += mix(vec3(1.45, 0.50, 0.30), vec3(0.30, 0.90, 0.85), smoothstep(0.35, 0.10, H)) * Wall(xb, 0.18, 0.05) * smoothstep(cap, cap - 0.08, H) * (0.05 + 1.2 * fil * fil * fr) * 0.75;
        // крылья и слабая внешняя оболочка
        float E = length(vec3(q / 0.72, h / 0.60, 0.0)) + 0.06 * F;
        e += mix(vec3(0.22, 0.62, 0.95), vec3(1.20, 0.30, 0.24), smoothstep(0.70, 1.02, E)) * smoothstep(1.00, 0.86, E) * (0.006 + 0.34 * fil * fil * (0.35 + 1.3 * fr) + 0.34 * Wall(E - 0.98, 0.10, 0.04) * fr) * exp(1.1 * F) * smoothstep(0.0, 0.25, q) * 0.42;
        // край оболочки: тонкая сеть волокон, лежащих на самой поверхности, а не вата
        float z1 = N(q0 * 6.5 + so + 71.0) + 0.42 * N(q0 * 15.0 + so + 5.0) + 0.18 * N(q0 * 34.0 + so), z2 = N(q0 * 8.5 + so + 90.0) + 0.42 * N(q0 * 19.0 + so + 8.0);
        float l1 = exp(-z1 * z1 / 0.0016), l2 = exp(-z2 * z2 / 0.0016), Es = length(vec3(q / 0.72, h / 0.60, 0.0)) + 0.17 * N(q0 * 2.4 + so + 20.0) + 0.07 * N(q0 * 7.0 + so + 33.0);
        e += mix(vec3(1.45, 0.42, 0.28), vec3(1.50, 0.85, 0.55), l1 * l2) * Wall(Es - 0.94, 0.060, 0.018) * (l1 + 0.7 * l2 + 3.0 * l1 * l2) * smoothstep(0.10, 0.35, q) * (0.12 + 0.88 * smoothstep(-0.10, 0.40, N(d * 1.9 + so + 47.0) + 0.5 * F)) * 0.24;
        e += vec3(1.10, 0.24, 0.18) * 0.05 * smoothstep(0.62, 0.74, r) * smoothstep(0.92, 0.74, r) * pow(fil, 2.5) * smoothstep(-0.1, 0.4, N(d * 1.6 + so));
        // тёмные прожилки и узлы пыли
        du = 46.0 * in_ * smoothstep(0.60, 0.86, Ridge(q0 * 9.0 + so + 55.0, 5)) + 26.0 * smoothstep(0.62, 0.9, fr) * Wall(xc, 0.09, 0.02) * capm;
        e += vec3(0.85, 0.95, 1.3) * 7.0 * G2(length(c) / 0.007);
    } else if (u_slot == 27) {
        // Гомункул вокруг Эты Киля: взрыв 1843 года. Две доли пыли, зеркально от звезды, корка
        // потрескалась; между ними веер обломков, снаружи - старый газ: синий магний, красный азот.
        vec3 g = c / 1.25, w1 = N3(g * 4.0 + so), w2 = N3(g * 11.0 + so + 4.0), w3 = N3(g * 27.0 + so + 8.0);
        vec3 ax = normalize(vec3(-0.150, 0.122, -0.150)); float rg = length(g), rr = length(g.xy);
        const vec3 WHT = vec3(0.80, 0.90, 1.55), RST = vec3(0.95, 0.36, 0.38);
        float sh_ = 0.0;
        for (int k = 0; k < 2; k++) {
            float fk = float(k), s = k == 0 ? 1.0 : -1.0; vec3 o = k == 0 ? vec3(-0.150, 0.118, -0.150) : vec3(0.150, -0.138, 0.150), m = g - o, dm = normalize(m);
            // корка бугристая, как цветная капуста
            vec3 pd = m / 0.21 + 0.16 * N3(m * 9.0 + so + fk * 5.0) + 0.060 * N3(m * 30.0 + so);     // по месту, а не по направлению: иначе корка в лучах
            vec3 c1 = Wor(pd * 5.2 + so + fk * 7.0), c2 = Wor(pd * 11.0 + so + 3.0); float fb = Fbm(pd * 1.7 + so + fk * 9.0, 6, 0.62), cx = Ridge(pd * 1.5 + so + 21.0, 6);
            float R0 = (k == 0 ? 0.226 : 0.232) * (1.0 + 0.150 * N(dm * 1.6 + so + fk * 9.0) + 0.075 * N(dm * 4.0 + so) + 0.030 * N(dm * 9.0 + so) + 0.030 * min(c1.y, 0.4) - 0.05 * cx * cx);
            float E = length(m - ax * dot(m, ax) * 0.07) / R0, in_ = smoothstep(1.07, 0.93, E + 0.05 * fb), wall = smoothstep(0.76, 0.84, E) * in_;
            float crk = 1.0 - 0.85 * exp(-c1.y / 0.034) * (0.45 + 0.75 * smoothstep(-0.3, 0.3, fb)) - 0.42 * exp(-c2.y / 0.070) - 0.18 * smoothstep(0.70, 1.0, cx);
            crk = clamp(crk + 0.38 * fb, 0.05, 1.12);
            float near_ = exp(-rg / 0.13), skin = smoothstep(0.93, 0.995, E);
            vec3 cc = mix(WHT, RST, clamp((k == 0 ? -0.12 : 0.42) + 0.35 * skin + 0.90 * smoothstep(0.85, 0.25, crk) + (k == 0 ? 0.50 : 0.40) * smoothstep(0.24, 0.42, rg + 0.05 * fb) - 0.6 * near_, 0.0, 1.0));
            e += cc * wall * (0.10 + 0.90 * crk * crk) * (k == 0 ? 13.5 : 10.0) * (1.0 - 0.35 * skin) * (0.86 + 0.12 * near_);
            // пыль сдувает с корки: рыхлая дымка поверх, край тонет в ней
            float hz = exp(-max(E - 1.0, 0.0) / 0.10) * smoothstep(0.94, 1.04, E) * smoothstep(-0.25, 0.45, N(m * 13.0 + so + 5.0) + 0.6 * fb);
            e += mix(WHT, RST, k == 0 ? 0.55 : 0.85) * hz * 1.5; du += hz * 5.0;
            du += wall * 42.0 + 14.0 * smoothstep(0.80, 0.60, E); sh_ = max(sh_, in_);
        }
        float out_ = 1.0 - sh_;
        // веер обломков в плоскости между долями
        float hp = dot(g, ax); vec3 pq = g - ax * hp; float rq = length(pq); vec3 dq = pq / max(rq, 1e-3);
        float fan = pow(Ridge(dq * 3.4 + so + 41.0 + 0.4 * pq, 6), 1.6) * G2(hp / (0.012 + 0.16 * rq)) * smoothstep(0.02, 0.06, rq) * smoothstep(0.26, 0.10, rq + 0.07 * N(dq * 3.0 + so));
        e += out_ * fan * mix(vec3(1.30, 1.05, 1.15), vec3(1.10, 0.46, 0.44), smoothstep(0.08, 0.20, rq)) * 3.0;
        // узкий сноп света вверх-влево и бледное облачко у его корня
        vec3 j0 = vec3(-0.075, -0.125, 0.0), jd = vec3(-0.215, -0.415, -0.03); float jt = dot(g - j0, jd) / dot(jd, jd), jr = length(g - j0 - jd * jt + 0.006 * w2);
        float jw = 0.017 + 0.010 * jt; e += out_ * mix(vec3(0.42, 0.62, 1.30), vec3(0.55, 0.60, 0.95), jt) * G2(jr / jw) * smoothstep(-0.03, 0.05, jt) * smoothstep(1.06, 0.95, jt) * (1.5 - 0.95 * jt) * (0.55 + 0.9 * Ridge(vec3(jr / jw * 1.2, jt * 2.2, 3.0) + so, 4));
        e += out_ * vec3(0.55, 0.88, 1.10) * 1.1 * G2(length((g - vec3(-0.128, -0.165, 0.0)) * vec3(1.0, 0.75, 1.0) + 0.030 * w1 + 0.016 * w2) / 0.040);
        // старые выбросы: синее свечение двумя крыльями поперёк долей
        vec3 dg = g / max(rg, 1e-3); vec2 d2 = g.xy / max(rr, 1e-3); float zf = G2((g.z + 0.10 * w1.z) / 0.20);
        float strk = Ridge(vec3(d2 * 3.0, rr * 4.0 + g.z) + so + 60.0 + 0.30 * w1 + 0.16 * w2, 7), clp = Ridge(g * 7.0 + 0.30 * w1 + so + 71.0, 7), gf = Fbm(g * 6.0 + so + 80.0, 7, 0.68);
        float wb = pow(max(dot(d2, normalize(vec2(0.76, -0.65))), 0.0), 4.0) + 0.95 * pow(max(dot(d2, normalize(vec2(-0.72, 0.69))), 0.0), 3.5);
        float eb = smoothstep(0.16, 0.30, rr) * smoothstep(0.66, 0.40, rr + 0.13 * w1.x + 0.07 * w2.y + 0.10 * (0.45 - strk));
        e += out_ * mix(vec3(0.10, 0.22, 1.15), vec3(0.16, 0.52, 1.40), smoothstep(0.30, 0.75, strk + 0.35 * gf)) * wb * eb * G2((g.z - 0.08 * dot(d2, vec2(0.76, -0.65)) + 0.08 * w1.z) / 0.15) * (0.22 + 0.9 * strk * strk + 0.7 * clp * clp) * exp(1.3 * gf) * 1.25;
        // сиреневый туман под всем этим
        e += out_ * vec3(0.26, 0.17, 0.80) * 0.085 * exp(-Sq_(rr / 0.36)) * zf * (0.3 + 1.6 * strk);
        // красная оболочка: рваные клочья справа и снизу, слева и сверху - редкие
        float wr = smoothstep(-0.10, 0.62, dot(d2, normalize(vec2(0.70, 0.71))) + 0.22 * N(vec3(d2 * 1.6, 3.0) + so)), rs = rr + 0.090 * w1.y + 0.050 * w2.x + 0.022 * w3.x;
        float ring = smoothstep(0.26, 0.43, rs) * smoothstep(0.60, 0.50, rs), rag = pow(clp, 1.7) * exp(1.4 * gf);
        e += out_ * mix(mix(vec3(1.35, 0.13, 0.11), vec3(1.45, 0.30, 0.24), smoothstep(0.35, 0.85, clp)), vec3(1.25, 0.34, 0.50), smoothstep(0.47, 0.32, rs)) * (0.035 + wr) * ring * zf * (0.02 + 2.2 * rag) * 0.32;
        // дальние обрывки
        float fr_ = smoothstep(0.05, 0.35, N(vec3(d2 * 2.4, rr * 2.0) + so + 33.0)) * smoothstep(0.42, 0.56, rr) * smoothstep(0.86, 0.66, rr);
        e += out_ * vec3(1.25, 0.24, 0.12) * fr_ * zf * pow(clp, 2.6) * 0.55;
        e += out_ * vec3(0.95, 0.42, 0.22) * G2(length((g.xy - vec2(-0.255, -0.500)) * vec2(0.9, 1.3) + 0.09 * w1.xy + 0.04 * w2.xy) / 0.105) * zf * (0.05 + 1.9 * clp * clp) * 0.40;
        du += out_ * 5.0 * ring * wr * clp;
        // у самой звезды всё залито светом
        e += vec3(1.05, 1.02, 1.15) * (1.6 * exp(-rg / 0.013) + 0.10 * exp(-rg / 0.045));
        e *= 0.25;      // яркая корка не влезает в запись, недостачу возвращает gain в DeepSky
    } else if (u_slot == 6) {
        // Кольцо: смотрим вдоль оси вытянутого бочонка; стенка плотная у пояса
        float ca = 0.86, sa = 0.51; vec3 m = vec3(ca * p.x + sa * p.y, -sa * p.x + ca * p.y, p.z);
        float E = length(m / vec3(0.43, 0.345, 0.62)), x = E - 1.0 + 0.05 * (web - 0.4) + 0.13 * N(d * 2.7 + so + 61.0) + 0.09 * N(p * 13.0 + so + 5.0);
        float pole = 0.45 + 0.55 * G2(m.z / 0.24), st = 0.28 + 1.95 * web * web + 0.45 * ray * ray;
        float lop = dot(d, normalize(vec3(-0.80, -0.45, 0.2))); x -= 0.12 * lop * lop * lop * smoothstep(0.0, 0.3, x);
        x -= 1.5 * RingRag(c) * smoothstep(0.0, 0.25, x);
        float t = x + 0.13 * (ray - 0.45) + 0.09 * N(p * 9.0 + so) + 0.05 * N(p * 21.0 + so);
        vec3 vo = Wor(m * 11.0 + 0.5 * N3(m * 7.0 + so) + so); float cell = exp(-vo.y / 0.10);
        float w = Wall(x, 0.11, 0.42) * pole * smoothstep(1.02, 0.50, t + 0.55 * (0.42 - ray) + 0.26 * N(p * 5.0 + so) + 0.16 * N(p * 14.0 + so + 9.0)) * (0.62 + 0.95 * cell * smoothstep(0.05, 0.4, t));
        w += 0.16 * smoothstep(0.25, 0.60, x) * smoothstep(1.25, 0.60, x) * pole * (0.2 + 2.0 * ray * ray);
        vec3 cw = mix(OIII, vec3(0.62, 1.12, 0.62), smoothstep(-0.10, 0.12, t)); cw = mix(cw, GLD, smoothstep(0.20, 0.36, t)); cw = mix(cw, vec3(1.5, 0.52, 0.10), smoothstep(0.42, 0.58, t)); cw = mix(cw, NII, smoothstep(0.80, 1.05, t));
        e = cw * w * st * 0.85 + mix(HEL, vec3(0.55, 0.40, 0.55), 0.55 * smoothstep(0.05, 0.5, N(vec3(c.x * 1.4 + c.y * 0.6, c.y * 5.0 - c.x * 1.2, c.z * 2.0) + so))) * 0.50 * smoothstep(1.06, 0.80, E) * (0.35 + 1.5 * web * web + 0.5 * smoothstep(-0.2, 0.5, N(p * 4.0 + so))) + vec3(0.7, 0.85, 1.3) * 0.5 * exp(-r / 0.030);
        // тёмные волокна пыли в стенке
        du = 11.0 * smoothstep(0.62, 0.86, Ridge(m * vec3(9.0, 9.0, 5.0) + so + 51.0, 5)) * Wall(x + 0.02, 0.10, 0.10);
        // гало: лепестки прежних выбросов и частые тонкие дуги между ними
        float lob = abs(N(d * 2.4 + so + 8.0)), r1 = length(m / vec3(1.10, 0.95, 1.0));
        float pet = Wall(r1 - 0.60 - 0.16 * lob, 0.05, 0.010) + 0.6 * Wall(r1 - 0.82 - 0.10 * lob, 0.06, 0.012);
        float arcs = G2((fract(r1 * 26.0 + 1.2 * lob) - 0.5) / 0.17) * smoothstep(0.50, 0.58, r1) * smoothstep(0.92, 0.70, r1);
        e += mix(HA, NII, 0.4) * (0.17 * pet + 0.055 * arcs) * (0.35 + 1.5 * ray * ray);
        e += HA * 0.30 * smoothstep(1.10, 1.25, E) * smoothstep(0.62, 0.42, r1) * pow(ray, 3.0) * 1.8;
    } else {
        // Кошачий Глаз, размеры сняты со снимка (Q - пиксели от звезды, x вправо, y вниз):
        // внутренний пузырь в сетке жилок, две малые доли на его концах, два больших пузыря
        // крест-накрест, общая прозрачная оболочка, шапки со струями и ровные кольца гало.
        vec3 Q = (c + 0.017 * N3(c * 2.6 + so) + 0.009 * N3(c * 6.0 + so) + 0.005 * N3(c * 15.0 + so) + 0.003 * N3(c * 34.0 + so)) * 700.0;
        // стенки пузырей не стеклянные: свет собран в волокна, местами стенки нет вовсе
        float wf = Ridge(c * 6.5 + 0.35 * N3(c * 4.0 + so) + so + 61.0, 6), wg = 0.34 + 0.95 * smoothstep(-0.35, 0.35, N(c * 3.1 + so + 27.0)) * (0.30 + 1.5 * wf * wf);
        float n1 = N(c * 4.0 + so), n2 = N(c * 10.0 + so + 3.0), kn = smoothstep(-0.05, 0.50, Fbm(c * 13.0 + 0.4 * n1 + so + 9.0, 6, 0.66)), sm = 0.25 + 1.5 * smoothstep(-0.35, 0.55, Fbm(c * 5.0 + so, 6, 0.62));
        const vec3 BLU = vec3(0.26, 0.74, 1.40), MIL = vec3(0.98, 0.56, 0.98), ORG = vec3(1.75, 0.66, 0.26);
        // внутренний пузырь
        vec3 a0 = Q - vec3(-2.0, 4.0, 0.0); a0.xy = vec2(0.985 * a0.x + 0.174 * a0.y, -0.174 * a0.x + 0.985 * a0.y);
        float E0 = length(a0 / vec3(114.0, 162.0, 118.0)) - 1.0 + 0.045 * n1 + 0.018 * n2;
        vec3 vo = Wor(normalize(a0) * 3.4 + so + 0.35 * N3(normalize(a0) * 2.5 + so)); float net = exp(-vo.y / 0.055) + 0.35 * exp(-Wor(normalize(a0) * 7.0 + so).y / 0.06);
        // тонкая плёнка: по краю яркое бирюзовое кольцо, сквозь середину видно звезду
        e = mix(BLU, vec3(0.42, 1.25, 1.05), smoothstep(-0.05, 0.30, n1 + 0.4 * n2)) * Wall(E0, 0.070, 0.030) * (0.30 + 0.80 * wg) * (0.22 + 3.6 * net) * (0.55 + 0.9 * sm) * 2.7 + vec3(0.22, 0.30, 1.05) * 0.20 * smoothstep(0.02, -0.10, E0) * exp(2.0 * min(E0, 0.0));
        for (int k = 0; k < 2; k++) {
            float s_ = k == 0 ? 1.0 : -1.0, dep = 55.0 * s_;
            // малая доля на конце внутреннего пузыря
            vec3 b1 = Q - (k == 0 ? vec3(12.0, -168.0, 14.0) : vec3(-34.0, 152.0, -14.0));
            float E1 = length(b1 / vec3(97.0, 82.0, 88.0)) - 1.0 + 0.045 * n1, o1 = smoothstep(-0.02, 0.06, E0);
            e += o1 * (BLU * 1.7 * wg * wg * Wall(E1, 0.090, 0.035) * (0.5 + 1.2 * exp(-Wor(normalize(b1) * 3.6 + so + 5.0).y / 0.09)) + BLU * 0.20 * sm * smoothstep(0.02, -0.15, E1));
            // большой пузырь: вытянут к своему концу, на дальнем краю - рыжие узлы азота
            vec3 b2 = Q - vec3(26.0 * s_, -128.0 * s_, dep); b2.xy = vec2(0.90 * b2.x + 0.436 * b2.y, -0.436 * b2.x + 0.90 * b2.y);
            float E2 = length(b2 / vec3(246.0, 206.0, 212.0)) - 1.0 + 0.030 * n1 + 0.010 * n2, fr = smoothstep(0.15, 0.85, -b2.y * s_ / 226.0);
            float far_ = 0.12 + 0.88 * smoothstep(-0.55, 0.35, -b2.y * s_ / 226.0);
            e += o1 * far_ * (mix(MIL, vec3(1.45, 0.48, 0.50), fr) * ((1.70 + 0.8 * u_rim) * wg * Wall(E2, 0.042, 0.016) + mix(0.22, 0.60, u_rim) * wg * exp(E2 / 0.16) * step(E2, 0.0)) * sm + mix(ORG, vec3(1.55, 0.72, 0.95), smoothstep(0.2, 0.8, n2 + 0.5)) * fr * fr * 5.5 * Wall(E2 + 0.03, 0.075, 0.030) * (0.12 + 1.1 * kn * kn) + mix(vec3(0.34, 0.58, 1.45), vec3(1.15, 0.50, 0.95), fr) * 0.13 * sm * smoothstep(0.01, -0.22, E2));
            // шапка на конце оси: прозрачный купол, под ним рыжее облако
            vec3 b3 = Q - vec3(78.0 * s_, -352.0 * s_, 0.4 * dep); float E3 = length(b3 / vec3(165.0, 122.0, 130.0)) - 1.0 + 0.08 * n1;
            float o2 = smoothstep(-0.05, 0.10, E2);
            e += o2 * (vec3(0.85, 0.72, 0.75) * ((0.10 + 0.10 * u_rim) * wg * Wall(E3, 0.12, 0.045) + 0.040 * wf * smoothstep(0.05, -0.3, E3)) * sm + ORG * 3.2 * G2(length((Q - vec3(100.0 * s_, -400.0 * s_, 0.0)) / vec3(74.0, 66.0, 60.0) + 0.45 * vec3(n2, n1, n2))) * (0.10 + kn) * sm);
            // струя: узкий рыжий язык наружу
            vec3 jd = normalize(vec3(0.62 * s_, -0.78 * s_, 0.10 * s_)), jq = Q - vec3(285.0 * s_, -455.0 * s_, 0.0); float al = dot(jq, jd);
            e += ORG * 5.0 * G2(length(jq - jd * al + 12.0 * vec3(n2, n1, n2)) / (10.0 + 0.07 * max(-al, 0.0))) * smoothstep(85.0, 60.0, al) * smoothstep(-190.0, -40.0, al) * (0.35 + 1.2 * kn);
        }
        // общая оболочка
        vec3 b4 = Q; b4.xy = vec2(0.985 * b4.x - 0.174 * b4.y, 0.174 * b4.x + 0.985 * b4.y); float E4 = length(b4 / vec3(272.0, 368.0, 275.0)) - 1.0 + 0.035 * n1;
        e += vec3(0.60, 0.76, 1.12) * ((0.05 + 0.10 * u_rim) * wg * Wall(E4, 0.090, 0.028) + 0.030 * smoothstep(0.01, -0.2, E4)) * sm;
        // гало: звезда сбрасывала оболочки раз в полторы тысячи лет - ровные кольца, слабые лучи
        float rr = length(Q) / 700.0; vec3 hw = N3(c * 1.7 + so + 5.0), hq = c + 0.035 * hw + 0.018 * N3(c * 4.2 + so) + 0.008 * N3(c * 11.0 + so); float hr = length(hq * vec3(1.0, 0.97, 1.02));
        float hal = 0.75 * smoothstep(0.30, 0.50, rr) * exp(-pow(rr / (0.54 + 0.16 * n1), 2.2)), hf = Ridge(hq * 3.4 + so + 22.0, 6), hb = Fbm(hq * 2.6 + so + 8.0, 6, 0.62), arcs = 0.0;
        float fade = smoothstep(0.96, 0.42, rr + 0.22 * hb); hal *= fade;      // край дымки тает неровно, без границы круга
        for (int k = 0; k < 8; k++) {
            // слой цел только местами: радиус, толщина и яркость у каждого свои
            float fk = float(k), Rk = 0.415 + 0.050 * fk + 0.007 * sin(fk * 5.1), a_ = 0.30 + 0.70 * smoothstep(-0.20, 0.30, N(d * 2.3 + so + fk * 13.0));
            Rk += 0.016 * N(d * 1.3 + so + fk * 29.0);      // и центр у каждого слоя свой: колец-мишени не выходит
            arcs += a_ * (0.95 - 0.10 * fk) * Wall(hr - Rk, 0.026, 0.007 + 0.001 * fk) * (0.55 + 0.9 * hf * hf);
        }
        e += mix(vec3(0.55, 0.66, 0.92), vec3(0.22, 0.60, 0.66), smoothstep(0.42, 0.72, rr)) * hal * (0.016 * exp(0.9 * hb) + 0.900 * arcs + 0.090 * hf * hf * smoothstep(0.0, 0.5, hb + 0.15));
        e += vec3(0.12, 0.30, 0.62) * 0.030 * exp(-pow(rr / 0.42, 2.0)) * exp(0.5 * hb) * fade;      // голубая дымка вокруг
        e += vec3(1.30, 0.42, 0.26) * hal * 0.10 * pow(hf, 3.0) * smoothstep(0.1, 0.6, N(d * 2.0 + so + 44.0) + 0.2);
        e += vec3(1.3, 1.35, 1.5) * 9.0 * G2(length(c) * 700.0 / 4.5) * 62.0;
        e *= 0.62; du = 0.0;
    }
    float cut = smoothstep(1.0, u_slot == 27 ? 0.50 : (u_slot == 24 ? 0.70 : 0.86), length(c) + (u_slot == 27 ? 0.34 * N(c * 2.1 + so) + 0.20 * N(c * 5.5 + so) + 0.10 * N(c * 13.0 + so) : (u_slot == 24 ? 0.30 * N(c * 1.7 + so) : 0.0))); e *= cut; du *= cut;
}

// Остаток сверхновой (Вуаль, Медуза). Ударная волна - тонкий мятый лист: где он повёрнут к нам
// ребром, луч идёт вдоль него дольше, и складка видна яркой нитью; плашмя его почти не видно.
// Перед фронтом пусто, сразу за ним светит кислород, дальше газ остывает: водород и сера.
void Remnant(vec3 c, vec3 so, out vec3 e, out float du) {
    const vec3 HY = vec3(1.50, 0.27, 0.24), SU = vec3(1.42, 0.50, 0.14), GO = vec3(1.22, 0.68, 0.20), GR = vec3(0.24, 0.66, 0.24), KN = vec3(1.25, 1.10, 1.45);
    vec3 OX = mix(vec3(0.30, 0.47, 1.28), vec3(0.24, 0.80, 1.02), smoothstep(0.05, 0.40, N(c * 1.9 + so + 71.0)));      // фронт синий с сиренью, местами бирюзовый
    vec3 t = vec3(0.866, -0.500, 0.0), n_ = vec3(0.500, 0.866, 0.0);      // вдоль фронта и назад, вглубь остатка
    e = vec3(0.0); du = 0.0;
    // крупный изгиб общий для всех листов, мелкая рябь у каждого своя
    vec3 bw = N3(c * 1.15 + so); float dens = 0.0;
    for (int k = 0; k < 13; k++) {
        float fk = float(k); vec3 h = fract(sin(vec3(fk * 12.99 + 1.7, fk * 78.23 + 4.1, fk * 37.7 + 9.2) + so) * 43758.5);
        bool lead = k < 3;                                   // три главных фронта, остальные - обрывки за ними
        bool stray = k > 9;                                  // одинокие дуги, ушедшие вперёд фронта
        float an = lead ? (fk - 1.0) * 0.10 : (stray ? 0.75 + 0.8 * h.x : (h.x - 0.5) * 1.1), ca = cos(an), sa = sin(an);
        vec3 p = vec3(ca * c.x - sa * c.y, sa * c.x + ca * c.y, c.z);
        float u = dot(p, t), v = dot(p, n_), z0 = lead ? (fk - 1.0) * 0.34 : (h.y - 0.5) * 1.1, v0 = lead ? (k == 0 ? 0.20 : (k == 1 ? -0.17 : 0.02)) : (stray ? -0.52 + 0.20 * h.z : mix(-0.12, 0.34, h.z));
        // место на листе сносит вихрями: рябь перекручена и не повторяется
        vec2 s = vec2(u, c.z) + 0.070 * vec2(N(vec3(u * 2.3, c.z * 2.1, fk * 3.0) + so), N(vec3(u * 2.3, c.z * 2.1, fk * 3.0 + 9.0) + so)); s += 0.024 * vec2(N(vec3(s * 7.0, fk + 21.0) + so), N(vec3(s * 7.0, fk + 33.0) + so));
        float H = v0 + 0.105 * bw.x + 0.120 * N(vec3(s * vec2(1.3, 1.5), fk * 5.0) + so) + 0.066 * N(vec3(s * vec2(3.1, 5.5), fk * 5.0 + 2.0) + so)
                + 0.036 * N(vec3(s * vec2(7.0, 12.5), fk * 5.0 + 4.0) + so) + 0.017 * N(vec3(s * vec2(16.0, 27.0), fk * 5.0 + 6.0) + so) + 0.0075 * N(vec3(s * vec2(37.0, 56.0), fk * 5.0 + 8.0) + so);
        float x = v - H, blur = lead && k < 2 ? 1.0 : 1.35;
        float zw = G2((c.z - z0 - 0.12 * bw.y) / (lead ? 0.30 : 0.17)), lim = smoothstep(1.02, 0.45, abs(u) + 0.25 * h.y);
        float pat = smoothstep(lead ? -0.42 : -0.05, 0.42, N(vec3(s * 1.9, fk * 7.0 + 1.0) + so) + 0.35 * N(vec3(s * 5.5, fk * 7.0 + 3.0) + so) + (lead ? 0.12 : 0.0));
        // по самому листу газ собран в пряди
        float th = Ridge(vec3(s * vec2(3.2, 8.5), fk * 7.0 + 15.0) + so, 6); pat *= 0.10 + 2.6 * th * th * th;
        float amp = zw * lim * pat * (lead ? (k == 1 ? 2.4 : (k == 0 ? 1.8 : 1.0)) : (stray ? 0.34 : 0.60)); if (amp < 1e-3 || x < -0.05 || x > 0.5) continue;
        float on = smoothstep(-0.0045 * blur, 0.0035 * blur, x);      // кромка резкая только со стороны удара
        float ox = on * (exp(-x / (0.0058 * blur)) + 0.022 * exp(-x / 0.050));
        // где газ успел остыть, загорается водород: второй лист следом, рваный
        float lag = 0.018 + 0.030 * smoothstep(-0.3, 0.4, N(vec3(s * 3.1, fk * 7.0 + 5.0) + so)), y = x - lag;
        float cool = smoothstep(-0.12, 0.30, N(vec3(s * 2.4, fk * 7.0 + 11.0) + so) + 0.30 * N(vec3(s * 8.0, fk * 7.0 + 13.0) + so));
        float br = Ridge(vec3(s * vec2(5.0, 6.0), x * 9.0 + fk) + so, 4);
        float hy = smoothstep(-0.006, 0.004, y) * (0.95 * exp(-max(y, 0.0) / 0.0062) + 0.045 * exp(-max(y, 0.0) / 0.100) * (0.25 + 1.8 * br * br)) * cool;
        float su = on * 0.030 * exp(-x / 0.170) * br * br * br * 2.0;
        e += amp * (OX * ox * 5.6 * (1.0 - 0.55 * cool) + HY * hy * 5.6 + SU * su);
        // узел: листы сошлись, газ плотный
        float d_ = amp * (ox + hy), m_ = min(dens, d_); e += KN * 8.0 * smoothstep(0.03, 0.30, m_) * m_; dens += d_;
        // холодная пыль за фронтом: угольные прожилки, больше на ближней стороне
        du += min(amp, 1.2) * on * 60.0 * exp(-x / 0.13) * smoothstep(0.50, 0.80, br + 0.12 * bw.z) * smoothstep(0.25, -0.20, c.z);
    }
    // разреженный газ внутри остатка: еле видный, раздельно красный и голубой
    vec3 q = c + 0.16 * bw; float back = smoothstep(-0.10, 0.45, c.z), f = Fbm(q * 2.0 + so + 17.0, 6, 0.60), v = dot(q, n_), in_ = smoothstep(-0.24, 0.05, v) * smoothstep(0.75, 0.25, v);
    e += in_ * back * exp(2.2 * f) * mix(vec3(0.20, 0.34, 0.95) * 0.022, HY * 0.018, smoothstep(-0.10, 0.10, N(q * 1.4 + so + 41.0)));
    // между фронтами остывший газ собрался в сеть перекрученных жгутов: рыжих, золотых, ниже - зеленоватых
    vec3 qn = c + 0.10 * bw + 0.055 * N3(c * 4.3 + so + 3.0) + 0.022 * N3(c * 11.0 + so + 6.0) + 0.009 * N3(c * 27.0 + so + 9.0);
    float vn = dot(qn, n_) - 0.10 * bw.x, un = dot(qn, t), mid_ = smoothstep(-0.20, -0.08, vn) * smoothstep(0.34, 0.18, vn), low_ = smoothstep(0.16, 0.30, vn) * smoothstep(0.74, 0.42, vn);
    float s1 = N(qn * vec3(5.2) + so + 51.0) + 0.42 * N(qn * 12.0 + so + 53.0) + 0.18 * N(qn * 29.0 + so + 55.0), s2 = N(qn * 6.1 + so + 57.0) + 0.42 * N(qn * 14.0 + so + 59.0) + 0.18 * N(qn * 33.0 + so + 61.0);
    float a1 = exp(-s1 * s1 / 0.0030), a2 = exp(-s2 * s2 / 0.0034), web = a1 * exp(-abs(s2) / 0.16) + 0.8 * a2 * exp(-abs(s1) / 0.16) + 1.6 * a1 * a2 + 0.045 * exp(-abs(s1) / 0.15);
    float pa = smoothstep(-0.28, 0.32, Fbm(c * 2.4 + so + 63.0, 5, 0.6)), hu = N(c * 2.1 + so + 67.0) + 0.45 * N(c * 6.0 + so + 69.0) + 0.6 * vn;
    vec3 wc = mix(HY, SU, smoothstep(-0.22, 0.12, hu)); wc = mix(wc, GO, 0.85 * smoothstep(0.16, 0.48, hu)); vec3 lc = mix(mix(GO, SU, smoothstep(0.0, -0.25, hu)), GR, smoothstep(-0.10, 0.20, N(c * 1.7 + so + 73.0)));
    float zb = G2((c.z - 0.08 * bw.z) / 0.34) * smoothstep(1.0, 0.5, abs(un));
    e += zb * web * pa * (wc * 1.45 * mid_ + lc * 0.55 * low_ * smoothstep(0.25, 0.75, pa));
    du += zb * (mid_ + 0.7 * low_) * 9.0 * web * smoothstep(0.1, -0.2, c.z);
    float cut = smoothstep(1.0, 0.72, length(c) + 0.22 * N(c * 2.0 + so)); e *= cut; du *= cut;
}
void Pass0(vec3 c) {
    vec3 so = vec3(fract(u_seed * 0.137), fract(u_seed * 0.319), fract(u_seed * 0.577)) * 60.0;
    if ((u_slot >= 5 && u_slot <= 7) || (u_slot > 23 && u_slot < 28) || Radio()) {
        vec3 e; float du; if (Radio()) RadioGal(c, so, e, du); else Planetary(c, so, e, du);
        o0 = vec4(pow(clamp(e * 0.25, 0.0, 1.0), vec3(1.0 / 3.0)), sqrt(clamp(du / 120.0, 0.0, 1.0))); return;
    }
    // Турбулентность: точку сносит вихрями от крупных к мелким. Газ вытягивается в волокна,
    // а край облака рвётся на пряди, а не обрезается
    vec3 q = c, big = vec3(0.0);
    float f = 1.15, a = Shell() ? 0.050 : (Solid() ? 0.060 : 0.120);
    for (int k = 0; k < 6; k++) {
        vec3 w = N3(q * f + so + float(k) * 11.0);
        if (k < 3) big += w * a;
        q += w * a; f *= 1.95; a *= 0.53;
    }
    vec4 v = Coarse(q), vb = Coarse(c + big);
    if (u_slot == 1 || u_slot == 3) {
        // фон за телами - только крупные зоны цвета, без следов силуэта
        v = vec4(0.0);
        v.rgb = u_slot == 1 ? vec3(0.030, 0.012, 0.016) : vec3(0.010, 0.020, 0.024);
        v.a = 0.0;
        // светящийся газ - стена позади тел, перед ними его почти нет
        v.rgb *= mix(0.012, 1.0, smoothstep(-0.05, 0.25, c.z + 0.4 * big.z) * smoothstep(0.80, 0.45, c.z));
    }
    if (!Solid() && ZoneRow() >= 0) v.rgb = v.rgb * 0.7 + 0.012;      // замер у края снимка гаснет, газ - нет
    if (u_slot == 28) {
        // газ за горой и вокруг: бирюзовые занавеси кислорода, бурая пыль, рыжие языки водорода
        vec3 g = c + 0.9 * big; float lo_ = Fbm(g * 0.75 + so, 3, 0.55), mi = Fbm(g * vec3(2.2, 1.1, 2.0) + so + 11.0, 6, 0.62);
        float cur = Ridge(g * vec3(2.4, 0.9, 1.8) + 0.4 * N3(g * 1.6 + so) + so + 5.0, 6);
        vec3 k_ = mix(vec3(0.085, 0.150, 0.155), vec3(0.150, 0.088, 0.055), smoothstep(-0.25, 0.30, lo_ + 0.45 * c.x));
        k_ = mix(k_, vec3(0.230, 0.092, 0.035), smoothstep(0.15, 0.55, lo_ + 0.5 * abs(c.x) + 0.3 * c.y - 0.1)); k_ = mix(k_, vec3(0.105, 0.075, 0.105), smoothstep(0.1, 0.6, N(g * 1.3 + so + 40.0)));
        float back = mix(0.10, 1.0, smoothstep(-0.10, 0.30, c.z));
        v.rgb = k_ * back * (0.25 + 1.1 * clamp(0.45 + 1.3 * mi, 0.0, 1.8)) * (0.30 + 3.0 * cur * cur * cur + 0.9 * pow(Ridge(g * vec3(4.6, 1.5, 3.0) + so + 51.0, 6), 3.0)) * 1.25;
        v.a = 3.4 * back * smoothstep(0.05, 0.75, Fbm(g * 1.8 + so + 23.0, 6, 0.6) + 0.1);
        // струи новорождённых звёзд у вершины шпиля и у левого горба
        for (int k = 0; k < 2; k++) {
            vec3 j0 = k == 0 ? vec3(0.055, -0.475, -0.12) : vec3(-0.125, -0.215, -0.22), jd = k == 0 ? normalize(vec3(1.0, -0.10, 0.15)) : normalize(vec3(-0.92, -0.36, 0.1));
            vec3 jp = c - j0; float h = dot(jp, jd), a = length(jp - jd * h + 0.010 * N3(vec3(h * 9.0, float(k) * 7.0, 1.0))), L_ = k == 0 ? 0.15 : 0.12, w_ = 0.0055 + 0.035 * abs(h);
            v.rgb += vec3(1.1, 1.05, 1.15) * G2(a / w_) * smoothstep(L_, L_ * 0.5, abs(h)) * (0.5 + 1.0 * max(N(vec3(h * 40.0, 3.0, 1.0)) + 0.3, 0.0)) * 1.6;
            float bx = abs(h) - L_; v.rgb += vec3(0.75, 0.95, 1.15) * G2((bx + 9.0 * a * a) / 0.010) * G2(a / 0.045) * 1.1;      // головная волна
        }
    }
    float env = max(v.r, max(v.g, v.b));
    float rc = length(c + 0.8 * big);
    // куб снимка не виден: у края всё сходит на нет по рваной сфере
    float edge = 1.0;
    vec3 e = v.rgb * edge; float du = v.a * edge;
    vec3 qs = q;
    if (u_slot == 5 || u_slot == 6) {
        // планетарные: ветер звезды выдувает узлы с хвостами от центра
        float r = length(c); vec3 d = c / max(r, 1e-3);
        qs = mix(q * 1.1, d * 1.05 + q * 0.42, smoothstep(0.16, 0.42, r));
    } else if (u_cls == 0) qs = q * 1.05;
    else if (u_cls == 8) {
        // фронт ударной волны: нити тянутся вдоль него
        vec3 t = normalize(vec3(0.86, -0.50, 0.08)); qs = (q - t * dot(q, t) * 0.52) * 0.80;
    } else if (Solid()) qs = q * vec3(1.15, 0.72, 1.15);
    float F = Fbm(qs * 3.1 + so, 7, 0.62), R = Ridge(qs * 2.6 + so + 31.0, 6);
    if (Fil()) {
        // остаток сверхновой: тонкие листы сжатого газа, видимые с ребра как нити
        float s1 = N(qs * 2.6 + so) + 0.38 * N(qs * 6.1 + so + 7.0) + 0.22 * N(qs * 14.0 + so + 3.0) + 0.10 * N(qs * 33.0 + so);
        float s2 = N(qs * 3.3 + so + 40.0) + 0.45 * N(qs * 7.4 + so + 17.0) + 0.22 * N(qs * 17.0 + so + 13.0) + 0.10 * N(qs * 39.0 + so);
        float w1 = u_cls == 0 ? 0.024 : 0.018, w2 = u_cls == 0 ? 0.026 : 0.020;
        float l1 = exp(-s1 * s1 / (w1 * w1)), l2 = exp(-s2 * s2 / (w2 * w2)), h1 = exp(-abs(s1) / 0.09), h2 = exp(-abs(s2) / 0.11);
        float fil = 4.2 * l1 * (0.35 + h2) + 2.8 * l2 * (0.25 + h1) + 10.0 * l1 * l2 + (u_cls == 8 ? 0.10 : 0.16) * h1 * h2 + 0.012;
        // каждый лист светит своей линией: фронт - кислородом, за ним остывший газ - водородом и серой
        float ln = N(qs * 1.9 + so + 61.0) + 0.35 * N(qs * 5.0 + so + 66.0);
        vec3 t1 = u_cls == 0 ? vec3(1.45, 0.85, 0.34) : vec3(0.22, 0.42, 2.10), t2 = u_cls == 0 ? vec3(0.62, 1.10, 0.45) : vec3(2.00, 0.26, 0.40), t3 = u_cls == 0 ? vec3(1.60, 0.42, 0.18) : vec3(1.60, 1.15, 0.06);
        vec3 tl = (t1 * (4.2 * l1 * (0.35 + h2) + 0.2 * h1 * h2) + mix(t2, t3, smoothstep(-0.05, 0.05, ln)) * (3.4 * l2 * (0.25 + h1)) + (u_cls == 0 ? 9.0 : 3.0) * l1 * l2 + 0.012) / max(fil, 1e-3);
        e = mix(e, vec3(dot(e, vec3(0.3333))) * tl, 0.92) * fil * exp(1.3 * F) * (u_cls == 0 ? 1.7 : 1.35);
        // у Краба внутри - ровный синхротронный свет пульсарного ветра, нити снаружи пыльные
        if (u_cls == 0) {
            vec3 em_ = vec3(0.80 * c.x - 0.60 * c.y, 0.60 * c.x + 0.80 * c.y, c.z) + 0.8 * big;
            float el = length(em_ / vec3(0.98, 0.70, 0.74));
            // выброс собран в сеть: крупные ячейки, их рёбра - яркие жгуты, внутрь от них свисают пальцы
            vec3 dc = em_ / max(length(em_), 1e-3); float fall_ = smoothstep(0.30, 0.95, el);
            vec3 wq = em_ * 2.7 + 0.34 * N3(q * 2.2 + so) + 0.15 * N3(q * 6.0 + so + 3.0) + 0.055 * N3(q * 16.0 + so);
            vec3 W1 = Wor(wq + so), W2 = Wor(wq * 2.7 + so + 5.0), W3 = Wor(wq * 6.3 + so + 9.0);
            float net = 26.0 * exp(-W1.z / 0.036) * (0.4 + 1.2 * exp(-W3.y / 0.10)) + 0.9 * exp(-W1.y / 0.011) * (0.2 + exp(-W2.y / 0.08)) + 9.0 * exp(-W2.z / 0.050) * fall_ + 2.2 * exp(-W3.z / 0.075) * fall_;
            net *= c.z + big.z < 0.02 ? 1.0 : 0.30;       // дальняя стенка тонет в синем свечении
            float Lz = dot(v.rgb, vec3(0.3333)) + 0.004;
            e = 0.10 * e + Lz * net * mix(vec3(1.05, 1.15, 0.85), mix(vec3(0.75, 1.20, 0.45), vec3(1.65, 0.50, 0.18), smoothstep(-0.10, 0.12, ln)), fall_) * 1.5;
            du += 30.0 * exp(-W1.z / 0.055) * fall_ * smoothstep(1.05, 0.9, el);
            e *= 0.02 + 1.9 * G2((el - 0.82) / (el < 0.82 ? 0.15 : 0.11)) + 0.35 * l1 * l2;
            float syn = exp(-pow(length(c * vec3(1.0, 1.25, 1.1) + big) / 0.60, 2.0)) * (0.8 + 0.5 * F);
            e += vec3(0.42, 0.62, 1.0) * syn * 0.028 * max(vb.r + vb.g + vb.b, 0.0) / max(vb.r + vb.g + vb.b + 0.02, 1e-3);
            du += 16.0 * l1 * h2 * edge * smoothstep(0.0, 0.02, env);
        }
    } else {
        // газ сжат ударными волнами: логнормальная плотность, свет - как её квадрат
        float k = Shell() ? 1.55 : (u_slot == 1 ? 0.55 : (Gold() ? 0.85 : (u_slot == 2 ? 1.75 : 2.35)));
        float g = exp(k * (F + 0.75 * (R - 0.42)) - 0.16 * k * k);
        e *= clamp(g, 0.02, 9.0);
        if (u_cls == 7) {
            // Кошачий Глаз и пузыри: звезда сбрасывала оболочки раз в ~1500 лет - тонкие
            // концентрические сферы, внутри - перекрученные яркие стенки
            float r = length(c + 0.35 * big), x = r * 17.0, sh = exp(-pow((fract(x) - 0.5) / 0.16, 2.0));
            float w = N(q * 3.6 + so + 60.0) + 0.4 * N(q * 8.1 + so), w2 = N(q * 4.4 + so + 90.0) + 0.4 * N(q * 9.7 + so + 5.0);
            e *= (0.75 + 0.55 * sh * smoothstep(0.30, 0.45, r)) * (0.70 + smoothstep(0.55, 0.25, r) * (2.0 * exp(-w * w / 0.0030) + 1.5 * exp(-w2 * w2 / 0.0022)));
        }
        if (!Shell()) {
            // ионизованный газ собран в тонкие листы; с ребра они видны как резкие волокна
            float w = N(qs * 2.9 + so + 23.0) + 0.45 * N(qs * 6.7 + so + 4.0) + 0.24 * N(qs * 15.0 + so + 8.0) + 0.12 * N(qs * 35.0 + so);
            e *= 0.62 + (u_slot == 1 ? 0.06 : (Gold() ? 0.16 : (u_slot == 23 ? 0.40 : (u_slot == 2 ? 0.38 : 1.0)))) * (2.6 * exp(-w * w / 0.0011) + 0.55 * exp(-abs(w) / 0.07));
            // холодная пыль лежит волокнами между нами и газом и внутри него
            float D = Ridge(q * vec3(1.5, 1.7, 1.5) + so + 77.0, 6), D2 = Fbm(q * 1.3 + so + 50.0, 4, 0.55);
            // край у перемычек резкий: пыль плотная, почти чёрная
            float lane = smoothstep(0.66, 0.78, D + 0.34 * D2) + 0.35 * smoothstep(0.76, 0.90, Ridge(q * 4.6 + so + 15.0, 5) + 0.40 * D2) + 0.10 * smoothstep(0.45, 0.70, D);
            du += (Solid() ? 9.0 : 62.0) * lane * smoothstep(-0.12, 0.30, D2 + 0.25 * N(c * 1.1 + so + 41.0)) * edge * smoothstep(0.0, 0.03, env) * (0.35 + 0.65 * smoothstep(0.15, -0.35, c.z));
            if (u_slot == 4) du *= 0.45;
            if (u_slot == 2) {
                // тёмная буква V и отвесная борозда под ней - по ним Киль и узнают
                vec2 s = c.xy + 0.9 * big.xy + 0.060 * vec2(N(c * 4.0 + so), N(c * 4.0 + so + 8.0)) + 0.030 * vec2(N(c * 11.0 + so), N(c * 11.0 + so + 8.0)), J = vec2(-0.03, 0.08);
                float a1 = min(Seg(s, J, vec2(-0.28, -0.28)), Seg(s, vec2(-0.28, -0.28), vec2(-0.80, -0.32))) / 0.085;
                float a2 = min(Seg(s, J, vec2(0.18, -0.12)), min(Seg(s, vec2(0.18, -0.12), vec2(0.40, -0.46)), Seg(s, vec2(0.40, -0.46), vec2(0.88, -0.98)) * 0.8)) / 0.070;
                float a3 = min(Seg(s, J, vec2(-0.05, 0.49)), Seg(s, vec2(-0.05, 0.49), vec2(0.01, 0.80))) / 0.032;
                float a4 = min(Seg(s, vec2(0.34, -0.30), vec2(0.62, -0.36)), Seg(s, vec2(0.62, -0.36), vec2(0.90, -0.56))) / 0.026, a5 = Seg(s, vec2(-0.72, 0.60), vec2(-0.48, 0.38)) / 0.024;
                float ln_ = min(min(a1, a2), min(a3, min(a4, a5))) + 1.1 * F + 1.3 * (R - 0.42) + 0.8 * N(c * 9.0 + so + 9.0) + 0.6 * N(c * 21.0 + so);
                du = 0.55 * du + 95.0 * G2((c.z + 0.22) / 0.20) * smoothstep(1.35, 0.60, ln_) * (0.35 + 0.65 * smoothstep(0.2, 0.7, D));
            }
            if (u_slot == 23) {
                // три пылевые борозды сходятся у звезды - за них туманность и назвали Тройной
                vec2 s = c.xy + 1.1 * big.xy + 0.085 * vec2(N(c * 4.0 + so), N(c * 4.0 + so + 8.0)) + 0.040 * vec2(N(c * 10.0 + so), N(c * 10.0 + so + 8.0)); vec2 J = vec2(-0.08, 0.085);
                float dl = min(min(Seg(s, J, vec2(-0.74, 0.0)), Seg(s, J, vec2(0.52, 0.0))), min(Seg(s, J, vec2(0.10, -0.40)), Seg(s, J, vec2(-0.17, 0.46))));
                float wl = 0.010 + 0.024 * smoothstep(0.05, 0.7, length(s - J)), z_ = G2((c.z + 0.26) / 0.16);
                du = 0.08 * du + 150.0 * z_ * smoothstep(1.25, 0.45, dl / wl + 1.5 * F + 1.6 * (R - 0.42) + 1.5 * N(c * 7.0 + so + 9.0) + 1.1 * N(c * 17.0 + so + 2.0) + 0.6 * N(c * 38.0 + so) - 0.15) + 46.0 * z_ * pow(smoothstep(0.45, 0.80, D), 2.0) * smoothstep(0.30, 0.04, dl);
            }
            du *= exp(0.9 * F);
        } else du += 5.0 * smoothstep(0.55, 0.9, R) * smoothstep(0.0, 0.05, env);
    }
    if (Solid()) {
        // Тело пыли. Крупные изгибы, на них клубы, на клубах мелкие; к звезде край срезан
        // испарением и острый, в тени от него тянутся рыхлые хвосты
        float d, away;
        vec3 bp = c + 0.8 * big + 0.045 * N3(c * 2.7 + so + 70.0), sd = normalize(Star(0) - c);
        if (u_slot == 20) { d = Surf(c + 0.7 * big).x; away = 0.35; }
        else { d = BodyD(bp / 0.97); away = smoothstep(0.35, -0.75, (BodyD(bp / 0.97 + sd * 0.05) - d) / 0.05); }
        vec3 st = c + 0.35 * big + 0.034 * N3(c * 5.0 + so) + 0.012 * N3(c * 14.0 + so); st -= sd * dot(st, sd) * (Gold() ? 0.45 : 0.25);   // складки вытянуты от звезды
        float bl = Billow(st * 1.7 + so, 7), cr = Ridge(st * 4.2 + so + 33.0, 5);
        d -= (u_slot == 1 ? 0.150 : (u_slot == 28 ? 0.115 : 0.130)) * (bl - 0.47) + (Gold() ? 0.050 : 0.028) * (cr - 0.40) + away * 0.055 * F;
        float w = mix(0.008, u_slot == 1 ? 0.080 : 0.030, away * away), body = smoothstep(w, -w, d);
        du = mix(du, 260.0 * exp(0.25 * F) * (u_slot == 1 ? mix(1.0, 0.9, away) : 1.0), body * body);
        // рыхлая шуба: пряди пыли, которые сдувает с тела
        du += (u_slot == 1 ? 36.0 : 26.0) * exp(-max(d, 0.0) / (0.014 + (u_slot == 1 ? 0.046 : 0.040) * away)) * pow(clamp(Ridge(st * 3.0 + so + 60.0, 6) * 1.35, 0.0, 1.0), 2.0) * (1.0 - body);
        // у самой кромки - испаряющийся газ
        du += 5.0 * exp(-max(d, 0.0) / 0.030) * (1.0 - body);
        e *= 1.0 - body;
    }
    if (u_cls == 8) Remnant(c, so, e, du);
    o0 = vec4(pow(clamp(e * 0.25, 0.0, 1.0), vec3(1.0 / 3.0)), sqrt(clamp(du / DM(), 0.0, 1.0)));
}

float Du(vec3 c, float lod) { float a = textureLod(u_a, c * 0.5 + 0.5, lod).a; return a * a * DM(); }
vec3 Grad(vec3 c, float h, float lod) {
    vec2 o = vec2(h, 0.0);
    return vec3(Du(c + o.xyy, lod) - Du(c - o.xyy, lod), Du(c + o.yxy, lod) - Du(c - o.yxy, lod), Du(c + o.yyx, lod) - Du(c - o.yyx, lod)) / DM();
}
// Цвет поверхности тела: свет звезды по нормали, своя тень, темнота в складках, отсвет газа.
// Считается в ближайшей точке поверхности, поэтому кожа тела одного цвета на всю толщину.
vec3 Skin(vec3 c) {
    float vx = 2.0 / u_size; vec3 so = vec3(fract(u_seed * 0.137), fract(u_seed * 0.319), fract(u_seed * 0.577)) * 60.0;
    vec3 n0 = -normalize(Grad(c, 3.0 * vx, 2.0) + vec3(1e-6));
    for (int k = 0; k < 9; k++) { if (Du(c, 0.0) < 0.35 * DM()) break; c += n0 * vx; }
    vec3 n = -normalize(0.8 * Grad(c, 2.0 * vx, 1.0) + 0.9 * Grad(c, 3.0 * vx, 1.6) + 0.5 * Grad(c, 8.0 * vx, 3.0) + vec3(1e-6));
    float ao = 1.0;
    for (int k = 0; k < 4; k++) { float h = vx * 3.0 * exp2(float(k)); ao *= 1.0 - 0.62 * clamp(Du(c + n * h, float(k) * 0.9 + 0.6) / (0.55 * DM()), 0.0, 1.0); }
    vec3 s = Star(0) - c; float L = length(s); s /= L;
    float t = 2.5 * vx, tau = 0.0; vec3 c1 = c + n * 2.5 * vx;
    for (int j = 0; j < 22; j++) { float dt = 0.0055 * pow(1.19, float(j)); if (t + dt > L) break; tau += Du(c1 + s * (t + 0.5 * dt), clamp(log2(dt / 0.0055), 0.0, 4.0)) * dt; t += dt; }
    float T = exp(-0.16 * tau), nl = dot(n, s), dir = T * max(nl * 0.85 + 0.15, 0.0), graze = T * pow(clamp(1.0 - abs(n.z), 0.0, 1.0), 3.0);
    float up = 0.5 + 0.5 * dot(n, normalize(vec3(-0.25, -0.75, -0.60))), str = Fbm(c * vec3(7.0, 3.0, 7.0) + so, 5, 0.6);
    float cav = Gold() ? ao * ao * ao : ao * ao, haze = clamp(0.80 + 0.95 * str, 0.25, 1.8);
    if (Gold()) {
        // освещённая сторона золотистая, в тени пыль бурая, а в глубине почти чёрная
        vec3 shd = mix(vec3(0.125, 0.030, 0.017), vec3(0.082, 0.056, 0.048), smoothstep(-0.5, 0.6, str + 0.9 * up - 0.45 - 0.8 * c.y));
        // Гора в Киле холоднее Столпов: кремовый камень с розовиной, тени сизые
        if (u_slot == 28) return (vec3(0.80, 0.57, 0.46) * pow(dir, 1.6) * 0.54 + vec3(1.0, 0.87, 0.74) * graze * 0.85 + mix(shd, vec3(0.074, 0.062, 0.078), 0.65) * cav * (0.07 + 1.0 * up * up)) * haze + vec3(0.03, 0.06, 0.08) * cav * (1.0 - up);
        return (vec3(0.96, 0.70, 0.46) * pow(dir, 1.5) * 0.74 + vec3(1.0, 0.86, 0.48) * graze * 0.95 + shd * vec3(1.05, 0.72, 0.62) * cav * (0.04 + 0.72 * up * up)) * haze + vec3(0.02, 0.05, 0.06) * cav * (1.0 - up);
    }
    // Конская Голова: угольно-бурая пыль, светлее только гребни; справа просвечивает водород
    float red = smoothstep(0.25, 0.0, length((c.xy - vec2(0.42, 0.05)) * vec2(1.0, 0.55)) - 0.12 - 0.15 * str);
    vec3 shd = mix(vec3(0.0125, 0.0135, 0.0105), vec3(0.070, 0.024, 0.019), 0.40 * red) * mix(1.0, 0.45, smoothstep(0.3, 0.9, c.y));
    return (vec3(0.36, 0.34, 0.27) * pow(dir, 1.9) * 0.20 + vec3(1.0, 0.64, 0.54) * (0.30 * graze + 2.1 * graze * graze) + shd * cav * (0.10 + 1.15 * up * up)) * haze;
}
void Pass1(vec3 c, ivec2 ip) {
    vec4 v = texelFetch(u_a, ivec3(ip, int(u_z)), 0);
    vec3 e = v.rgb * v.rgb * v.rgb * 4.0; float du = v.a * v.a * DM(), dk = Solid() ? 0.30 : 1.0;
    if (!Fil() && !Radio()) {
        int ns = Shell() ? 1 : 2;
        float Tsum = 0.0, tau0 = 0.0; vec3 sc = vec3(0.0);
        for (int k = 0; k < ns; k++) {
            vec3 s = Shell() ? vec3(0.0) : Star(k), d = s - c; float L = length(d); d /= max(L, 1e-4);
            // шаги растут: рядом с точкой важна каждая складка, дальше - только общая тень
            float t = 0.004, tau = 0.0;
            for (int j = 0; j < 22; j++) {
                float dt = 0.0055 * pow(1.19, float(j));
                if (t + dt > L) break;
                tau += Du(c + d * (t + 0.5 * dt), clamp(log2(dt / 0.0055), 0.0, 4.0)) * dt; t += dt;
            }
            if (k == 0) tau0 = tau * dk;
            float T = exp(-0.62 * dk * tau), fall = 1.0 / (0.10 + L * L);
            Tsum += T * (k == 0 ? 1.0 : 0.45);
            sc += (k == 0 ? vec3(0.72, 0.84, 1.10) : vec3(0.90, 0.92, 1.0)) * T * fall * (k == 0 ? 1.0 : 0.45);
        }
        if (Shell()) e *= 0.35 + 0.80 * Tsum;
        else {
            float ion = Tsum / 1.45;
            // в тени газ нейтрален и не светится; на границе света и тени - яркий фронт
            float mean = Solid() ? 0.35 * Du(c, 3.0) + 0.65 * Du(c, 1.6) : 0.5 * (Du(c, 3.0) + Du(c, 2.0)), front = clamp(mean * 0.045 * dk, 0.0, 1.0) * ion * exp(-du * 0.035);
            float L0 = dot(e, vec3(0.35, 0.45, 0.20));
            e *= 0.22 + 0.95 * ion;
            // Линии слоями, как в узких фильтрах: сколько света звезды дошло, тем и светится
            // газ. Кислород OIII у звезды, дальше водород, на самой границе тени - сера и азот
            float x = 0.55 * tau0 + 1.25 * length(c - Star(0)) + 0.35 * N(c * 3.0 + 7.0) + 0.16 * N(c * 8.0 + 3.0);
            vec3 ln = mix(vec3(0.30, 1.08, 1.30), vec3(1.65, 0.42, 0.50), smoothstep(0.72, 0.92, x));
            ln = mix(ln, vec3(1.55, 0.66, 0.22), smoothstep(1.55, 1.80, x));
            e = mix(e, L0 * ln, Solid() ? 0.18 : 0.46);
            vec4 z4 = textureLod(u_a, c * 0.5 + 0.5, 4.0); vec3 amb = z4.rgb * z4.rgb * z4.rgb * 4.0;
            float la = dot(amb, vec3(0.3333)) + 0.004;
            if (u_slot == 1 || Gold()) la = 0.012;
            vec3 rimc = u_slot == 28 ? vec3(1.12, 0.96, 0.86) : Gold() ? vec3(1.25, 0.95, 0.55) : vec3(1.45, 0.62, 0.50);
            e += rimc * front * la * (Gold() ? 46.0 : (Solid() ? 20.0 : 4.6));
            // пыль рассеивает звёздный свет: синеватый у молодых скоплений, бурый в глубине тел
            vec3 dust = Solid() ? (Gold() ? vec3(1.0, 0.60, 0.36) : vec3(0.72, 0.62, 0.52)) : vec3(0.70, 0.66, 0.72);
            float sh = exp(-0.012 * dk * Du(c, 4.0));
            e += min(du, 40.0) * (Gold() ? 0.10 : (Solid() ? 0.05 : (u_slot == 23 || u_slot == 2 ? 0.0010 : 0.007))) * la * dust * (sc * 0.55 + (Solid() ? 0.10 : 0.06) * sh);
            if (u_slot == 2) { e = mix(e, dot(e, vec3(0.3333)) * vec3(0.40, 0.62, 1.15), 0.75 * smoothstep(6.0, 34.0, du)); e += min(du, 40.0) * 0.004 * la * vec3(0.24, 0.45, 1.0); }      // перед Килем пыль отражает свет горячих звёзд: борозды синие
            if (Solid()) { if (du > 6.0) e = mix(e, du * Skin(c) / 3.0, smoothstep(4.0, 24.0, du)); e /= 1.0 + 0.1 * du; }
        }
    }
    o0 = vec4(pow(clamp(e * 0.25, 0.0, 1.0), vec3(1.0 / 3.0)), v.a);
}

// рваный край облака: куб нигде не виден
float Edge(vec3 c) {
    vec3 so = vec3(fract(u_seed * 0.137), fract(u_seed * 0.319), fract(u_seed * 0.577)) * 60.0 + 9.0;
    vec3 a = abs(c) * vec3(1.0, 1.0, 1.08); a *= a * a;
    float n = Fbm(c * 1.25 + 0.25 * N3(c * 2.6 + so) + so, 6, 0.60);
    float e = smoothstep(1.02, u_cls >= 1 && u_cls <= 4 ? 0.82 : 0.66, pow(a.x + a.y + a.z, 0.3333) + (Solid() ? 0.24 : 0.46) * n + 0.02);
    return e * mix(e, 1.0, 0.5) * smoothstep(1.0, 0.93, max(abs(c.x), max(abs(c.y), abs(c.z))));
}
uniform float u_dist;         // откуда смотрим при калибровке: камера в (0, 0, -u_dist)
// Кольцо - полая оболочка: на просвет стенка ярче, середина темнее и в прожилках
float RingHollow(vec3 c) {
    vec2 y = c.xy / (1.0 + c.z / u_dist), m = vec2(0.86 * y.x + 0.51 * y.y, -0.51 * y.x + 0.86 * y.y) / vec2(0.43, 0.345);
    float r = length(m) + 0.10 * N(c * 3.5 + u_seed), f = Ridge(vec3(m * 2.6, c.z * 1.5) + 0.3 * N3(c * 3.0 + u_seed) + u_seed + 33.0, 5);
    float in_ = smoothstep(0.80, 0.25, r);
    return (1.0 - 0.42 * in_ + 0.55 * G2((r - 0.92) / 0.20)) * mix(1.0, 0.45 + 1.25 * f, 0.75 * in_);
}
const float HI = 3.0;        // множитель яркости крупного объёма, тот же в DeepSky.glsl
vec3 Zone(vec2 uv) {
    vec3 a = vec3(0.0);
    for (int k = 0; k < 9; k++) {
        vec2 q = clamp(uv + (vec2(k % 3, k / 3) - 1.0) * 0.6 / 40.0, 0.5 / 40.0, 1.0 - 0.5 / 40.0);
        vec3 z = textureLod(u_zones, vec2(q.x, (float(ZoneRow()) + q.y) / 14.0), 0.0).rgb; a += z * z * z / 9.0;
    }
    return a;
}
void Calib() {
    if (u_cls == 8 || u_slot == 7 || u_slot == 28 || u_slot == 24 || u_slot == 26 || u_slot == 27) { o0 = vec4(1.0); return; }        // Кошачий Глаз задан своими цветами, по зонам не сверяем
    vec2 uv = gl_FragCoord.xy / 40.0;
    const vec3 K = vec3(0.85, 1.0, 1.2);
    vec3 I = vec3(0.0), I0 = vec3(0.0);
    for (int r = 0; r < 25; r++) {
        vec2 q = uv + (vec2(r % 5, r / 5) - 2.0) * 0.45 / 40.0;
        vec3 T = vec3(1.0), T0 = vec3(1.0); const float dp = 2.0 / 180.0 / 1.2;
        for (int k = 0; k < 180; k++) {
            float z = (float(k) + 0.5) / 180.0;
            vec2 qz = (q - 0.5) * (1.0 + (z * 2.0 - 1.0) / u_dist) + 0.5;     // лучи сходятся к камере
            if (max(abs(qz.x - 0.5), abs(qz.y - 0.5)) > 0.5) continue;
            vec4 v = textureLod(u_a, vec3(qz, z), 0.0);
            vec3 ab = exp(-K * v.a * v.a * 120.0 * dp);
            // тела светятся по-своему (Skin), сверяем со снимком только газ и сквозь пыль
            if (Solid()) { float d_ = v.a * v.a * DM(); v.rgb *= pow((1.0 + 0.1 * d_) * smoothstep(24.0, 4.0, d_), 1.0 / 3.0); ab = vec3(1.0); }
            I += T * v.rgb * v.rgb * v.rgb * 4.0 * HI * dp * (0.5 + 0.5 * ab); T *= ab;
            if (ZoneRow() < 0) { vec4 w = Coarse(vec3(qz, z) * 2.0 - 1.0); ab = exp(-K * w.a * dp); I0 += T0 * w.rgb * u_gain * dp * (0.5 + 0.5 * ab); T0 *= ab; }
        }
    }
    I /= 25.0; I0 /= 25.0;
    vec3 want = I0;
    if (ZoneRow() >= 0) {
        // обратная кривая вывода DeepSky.glsl: dl = 1.45 E / (1 + 0.45 max E)
        vec3 z = Zone(uv);
        if (Solid()) {
            // цвет газа - по окрестным зонам, где на снимке газ, а не пыль
            vec4 a = vec4(0.0);
            for (int k = 0; k < 121; k++) {
                vec2 o = vec2(k % 11, k / 11) - 5.0; vec3 y = Zone(clamp(uv + o * 1.5 / 40.0, 0.02, 0.98));
                float gs = u_slot == 1 ? smoothstep(0.05, 0.22, max(y.r, y.b)) : smoothstep(0.85, 1.5, y.b / max(y.r, 1e-3));
                a += vec4(y, 1.0) * exp(-dot(o, o) / 5.0) * (gs + 0.002);
            }
            z = a.rgb / a.a;
        }
        want = z / max(1.45 - 0.45 * max(z.r, max(z.g, z.b)), 0.2);
    }
    o0 = vec4(clamp((want + 5e-5) / (I + 3e-4), 0.0, u_slot == 1 || Gold() ? 30.0 : (Radio() ? 4.0 : 16.0)), 1.0);
}

void main() {
    if (u_pass == 2) { Calib(); return; }
    vec3 c0 = vec3(gl_FragCoord.xy, u_z + 0.5) / u_size * 2.0 - 1.0;
    if (u_pass == 3) {
        vec4 v = texelFetch(u_a, ivec3(ivec2(gl_FragCoord.xy), int(u_z)), 0);
        // резкость в самом объёме: волокно ярче своей ближней округи, просвет темнее
        vec3 l0 = v.rgb * v.rgb * v.rgb, av = vec3(0.0), px = vec3(2.5) / u_size, uc = c0 * 0.5 + 0.5;
        for (int k = 0; k < 6; k++) { vec3 o = vec3(0.0); o[k / 2] = (k & 1) == 0 ? 1.0 : -1.0; vec3 t = textureLod(u_a, uc + o * px, 0.0).rgb; av += t * t * t / 6.0; }
        vec3 b0 = vec3(0.0);
        for (int k = 0; k < 8; k++) { vec3 t = textureLod(u_a, uc + (vec3(k & 1, (k >> 1) & 1, k >> 2) - 0.5) * 0.62 / u_size, 0.0).rgb; b0 += t * t * t / 8.0; }
        v.rgb = pow(b0, vec3(1.0 / 3.0)); l0 = b0;       // рябь с шагом в точку сетки - долой, иначе видна «ткань»
        float s0 = dot(l0, vec3(0.3333)), s1 = dot(av, vec3(0.3333));
        v.rgb *= pow(clamp(1.0 + (Solid() ? 1.00 : (u_slot == 7 ? 0.45 : 1.25)) * (s0 - s1) / (s1 + 1e-5), 0.30, 2.6), 1.0 / 3.0);
        if (!Solid() && !Radio() && u_slot != 7) {
            vec3 a2 = vec3(0.0);
            for (int k = 0; k < 14; k++) { vec3 o = k < 6 ? vec3(0.0) : (vec3(k & 1, (k >> 1) & 1, (k >> 2) & 1) - 0.5) * 1.155; if (k < 6) o[k / 2] = (k & 1) == 0 ? 1.0 : -1.0; vec3 t = textureLod(u_a, uc + o * 13.0 / u_size, 0.0).rgb; a2 += t * t * t / 14.0; }
            v.rgb *= pow(clamp(pow((s0 + 2e-4) / (dot(a2, vec3(0.3333)) + 2e-4), Shell() ? 0.25 : 0.55), 0.45, 1.9), 1.0 / 3.0);
        }
        float vig = 1.0;
        if (Solid()) { vec2 y = c0.xy / (1.0 + c0.z / u_dist); y += 0.10 * N3(vec3(y * 1.6, 3.0) + u_seed).xy; float ly = length(y * (u_slot == 1 ? vec2(0.80, 0.86) : vec2(0.98, 0.90))), st_ = u_slot == 1 ? Ridge(vec3(c0.x * 4.2 + 0.7 * c0.y, c0.y * 0.55, c0.z * 1.2) + 0.12 * N3(c0 * 2.6 + u_seed) + u_seed, 6) : Ridge(c0 * vec3(1.5, 1.1, 1.3) + 0.2 * N3(c0 * 2.2 + u_seed) + u_seed, 6);
            vig = mix(1.0, 0.22 + 1.75 * st_, u_slot == 1 ? 0.34 : 0.45 + 0.35 * smoothstep(0.15, 0.85, ly)) * pow(smoothstep(u_slot == 1 ? 1.55 : 1.40, u_slot == 1 ? 0.72 : 0.62, ly + (u_slot == 1 ? 0.38 : 0.50) * Fbm(vec3(y * (u_slot == 1 ? 1.9 : 1.1), c0.z * 0.5) + u_seed, 7, 0.60)), 1.1) * smoothstep(u_slot == 1 ? 1.28 : 1.05, u_slot == 1 ? 0.55 : 0.66, (u_slot == 1 ? length(c0.xy) : pow(dot(c0.xy * c0.xy, c0.xy * c0.xy), 0.25)) + (u_slot == 1 ? 0.62 : 0.30) * N(vec3(c0.xy * 1.4, c0.z) + u_seed + 4.0) + 0.12 * N(c0 * 5.0 + u_seed));
            if (u_slot == 1) { float k1 = Ridge(vec3(c0.x * 6.0, c0.y * 2.2, c0.z * 2.0) + 0.5 * N3(c0 * 3.0 + u_seed) + u_seed + 9.0, 6); vig *= 0.92 + 0.8 * k1 * k1 + 0.35 * Fbm(c0 * 3.4 + u_seed + 2.0, 6, 0.6); vig = max(vig, 0.0); }
            if (Gold()) { float l3 = length(y * vec2(1.0, 0.80) - vec2(0.02, 0.0)) + 0.42 * Fbm(vec3(y * 1.7, c0.z * 0.6) + u_seed + 7.0, 6, 0.62) + 0.16 * (0.45 - st_); vig *= 1.30 * exp(-pow(max(l3, 0.0) / 0.80, 2.4)); } }
        if (u_slot == 2 || u_slot == 4 || u_slot == 23) {
            // Орион, Киль, Тройная: линии слоями по удалению от горячих звёзд - кислород, водород, сера с азотом
            vec3 l_ = v.rgb * v.rgb * v.rgb, w_ = N3(c0 * 1.7 + u_seed + 5.0); float L_ = dot(l_, vec3(0.35, 0.45, 0.20));
            float x_ = length((c0 - Star(0)) * vec3(1.0, 1.0, 0.6)) + 0.30 * w_.x + 0.13 * N(c0 * 5.0 + u_seed) + 0.05 * N(c0 * 14.0 + u_seed);
            vec3 ln = mix(vec3(0.52, 1.10, 1.22), vec3(1.72, 0.52, 0.72), smoothstep(0.16, 0.44, x_)); ln = mix(ln, vec3(1.75, 0.62, 0.30), smoothstep(0.62, 1.02, x_));
            l_ = mix(l_, L_ * ln, u_slot == 23 ? 0.30 : 0.45);
            // к Тройной с севера примыкает облако пыли без ионизации: оно лишь отражает голубой свет
            if (u_slot == 23) l_ = mix(l_, L_ * vec3(0.46, 0.86, 1.75), 0.80 * smoothstep(0.52, 0.18, length(c0.xy - vec2(-0.30, -0.60)) + 0.22 * w_.y + 0.10 * N(c0 * 5.0 + u_seed + 3.0)));
            v.rgb = pow(l_, vec3(1.0 / 3.0));
        }
        if (u_slot == 28) { vec2 y = c0.xy / (1.0 + c0.z / u_dist); vig = smoothstep(1.40, 0.55, length(y) + 0.45 * Fbm(vec3(y * 1.4, c0.z) + u_seed, 6, 0.6)); }
        if (u_slot == 5) {
            // полость Улитки прозрачная: светится стенка, а в середине только редкие пряди
            vec3 a1 = normalize(vec3(0.30, 0.18, 0.94)), w_ = c0 + 0.05 * N3(c0 * 3.0 + u_seed); float q1 = length(w_ - a1 * dot(w_, a1)), f_ = Ridge(w_ * vec3(3.2) + u_seed + 3.0, 5);
            v.rgb *= pow(mix(1.0, 0.07 + 0.80 * f_ * f_, smoothstep(0.42, 0.20, q1)), 1.0 / 3.0);
        }
        if (u_slot == 6) {
            // Кольцо: середину заполняет зеленоватый дым в полосах, стенку режут тёмные узлы, снаружи - ровные дуги прежних выбросов
            vec3 m = vec3(0.86 * c0.x + 0.51 * c0.y, -0.51 * c0.x + 0.86 * c0.y, c0.z), w_ = m + 0.05 * N3(m * 3.0 + u_seed); float E = length(m / vec3(0.43, 0.345, 0.62)), r1 = length(w_ / vec3(1.10, 0.92, 1.0));
            float s_ = Ridge(w_ * vec3(1.3, 6.0, 2.0) + u_seed + 17.0, 5), kn = Ridge(m * 8.0 + 0.4 * N3(m * 5.0 + u_seed) + u_seed + 51.0, 4), in_ = smoothstep(0.95, 0.55, E);
            vec3 g_ = mix(vec3(1.0), vec3(3.4, 1.75, 0.50) * (0.12 + 3.0 * s_ * s_), in_);
            g_ *= 1.0 - 0.80 * smoothstep(0.55, 0.85, kn) * smoothstep(0.70, 0.90, E) * smoothstep(1.35, 1.05, E);
            g_ *= mix(1.0, 0.30 + 2.2 * G2((fract(r1 * 15.0) - 0.5) / 0.20), 0.75 * smoothstep(1.35, 1.65, E));
            v.rgb *= pow(g_, vec3(1.0 / 3.0));
        }
        float bm = Solid() ? smoothstep(4.0, 24.0, v.a * v.a * DM()) : 0.0;
        float ed = Radio() ? pow(smoothstep(1.0, 0.30, length(c0)), 1.6) : Edge(c0);
        o0 = vec4(clamp(pow(ed, 1.0 / 3.0) * v.rgb * pow(textureLod(u_cal, c0.xy / (1.0 + c0.z / u_dist) * 0.5 * (u_slot == 6 ? 1.0 - clamp(RingRag(c0), -0.22, 0.34) : 1.0) + 0.5 + (u_slot == 5 || u_slot == 6 ? 0.040 * N3(c0 * 4.0 + u_seed).xy + 0.022 * N3(c0 * 11.0 + u_seed).xy : vec2(0.0)), 0.0).rgb, vec3((1.0 - bm) * (Solid() || Shell() ? 1.0 : 0.80) / 3.0)) * (Solid() ? pow(mix(1.35 * vig, smoothstep(1.02, 0.62, c0.y) * smoothstep(1.0, 0.80, abs(c0.x)), bm), 1.0 / 3.0) : (u_slot == 6 ? pow(max(RingHollow(c0), 0.0), 1.0 / 3.0) : 1.0)), 0.0, 1.0), v.a * sqrt(ed)); return;
    }
    vec3 c = vec3(gl_FragCoord.xy, u_z + 0.5) / u_size * 2.0 - 1.0;
    if (u_pass == 0) Pass0(c); else Pass1(c, ivec2(gl_FragCoord.xy));
}
