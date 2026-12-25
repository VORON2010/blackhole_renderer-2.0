#version 330 core
// Небо «Туманности»: газ и пыль на всей сфере, считается один раз в кубическую карту.
// Вокруг разбросаны облака ионизованного водорода, как M8 в Стрельце: внутри каждого молодая
// звезда, её свет идёт сквозь турбулентный газ и гаснет в плотном. Где света много, газ
// розовый и белёсый, у самой границы тени - узкий алый фронт, за ним бурая пыль.
// rgb - свет (кубический корень), a - сколько звёзд фона видно сквозь пыль. Сами звёзды - в BufferA.
layout(location = 0) out vec4 o0;
uniform int u_face;
uniform float u_size, u_seed;
uniform sampler3D u_noise;
uniform int u_style;          // 0 - «Туманности», 1 - «Глубокий космос»
uniform int u_k;              // сколько туманностей (граница снаружи, чтобы цикл не разворачивался)

float N(vec3 p) {
    vec3 q = p * 4.0, i = floor(q), f = q - i;
    f = mix(f, f * f * (3.0 - 2.0 * f), 0.5);
    return textureLod(u_noise, (mod(i, 256.0) + f + 0.5) / 256.0, 0.0).r;
}
vec3 N3(vec3 p) { return vec3(N(p), N(p + vec3(8.3, 2.8, 21.4)), N(p + vec3(4.1, 26.6, 9.0))); }
const mat3 Q = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float Fbm(vec3 p, int oct, float g) { float a = 1.0, s = 0.0; for (int k = 0; k < oct; k++) { s += a * N(p); p = Q * p * 2.07 + 3.7; a *= g; } return s; }
float Ridge(vec3 p, int oct) {
    float a = 0.55, s = 0.0, w = 1.0;
    for (int k = 0; k < oct; k++) { float r = 1.0 - min(abs(N(p)) * 2.6, 1.0); r *= r; s += a * r * w; w = clamp(r * 1.8, 0.0, 1.0); p = Q * p * 2.13 + 5.1; a *= 0.56; }
    return s;
}
vec3 H3(vec3 p) { return fract(sin(vec3(dot(p, vec3(127.1, 311.7, 74.7)), dot(p, vec3(269.5, 183.3, 246.1)), dot(p, vec3(113.5, 271.9, 124.6)))) * 43758.5453); }
vec3 HT(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.xxy + p.yxx) * p.zyx); }      // без синуса: у того на больших числах видны полосы
float Sq(float x) { return x * x; }

// плотность газа облака в его координатах: рыхлая середина, рваные края, полость у звезды
float Gas(vec3 s, vec3 so, vec3 st, int oct) {
    vec3 w = N3(s * 0.9 + so);
    float r = length(s * vec3(1.0, 1.0, 1.25)), f = Fbm(s * 1.35 + 0.55 * w + so, oct, 0.58);
    float env = smoothstep(1.15, 0.15, r + 0.42 * w.x + 0.20 * f);
    float cav = 0.12 + 0.88 * smoothstep(0.05, 0.50, length(s - st) + 0.14 * f);
    return env * cav * exp(2.7 * f - 0.35);
}
float Dust(vec3 s, vec3 so, float g, int oct) {
    float l = Ridge(s * 1.15 + 0.35 * N3(s * 1.7 + so) + so + 31.0, oct), b = Fbm(s * 2.6 + so + 57.0, oct, 0.60);
    return (smoothstep(0.52, 0.86, l + 0.20 * b) * 2.2 + smoothstep(0.55, 1.05, b) * 2.6) * min(g, 1.6);
}

// ---- Большая туманность прямо по курсу: облик M8 (Лагуна). Раскладка - таблица вытянутых
// облаков газа и пыли (assets/sky/lagoon.txt, числа сняты со снимка скриптом
// tools/fit_lagoon.py), всё мельче - рваные края, волокна, клочья пыли - считается здесь.
uniform sampler2D u_lag;                     // строки 0-1 газ: x y a b | c r g b, 2-3 пыль: x y a b | c k
uniform int u_gasN, u_dustN, u_starN;        // строки 4-5 - яркие звёзды: x y яркость r | g b
vec3 LagGas(vec2 p) {
    vec3 e = vec3(0.0);
    for (int i = 0; i < u_gasN; i++) { vec4 A = texelFetch(u_lag, ivec2(i, 0), 0), B = texelFetch(u_lag, ivec2(i, 1), 0); vec2 d = p - A.xy; e += B.yzw * exp(-(A.z * d.x * d.x + 2.0 * A.w * d.x * d.y + B.x * d.y * d.y)); }
    return e;
}
float LagDust(vec2 p) {
    float t = 0.0;
    for (int i = 0; i < u_dustN; i++) { vec4 A = texelFetch(u_lag, ivec2(i, 2), 0); vec2 B = texelFetch(u_lag, ivec2(i, 3), 0).xy, d = p - A.xy; t += B.y * exp(-(A.z * d.x * d.x + 2.0 * A.w * d.x * d.y + B.x * d.y * d.y)); }
    return t;
}
float LagLum(vec2 p) { return dot(LagGas(p), vec3(0.45, 0.35, 0.20)) * exp(-LagDust(p)); }
// Тёмная пыль перед газом: сама не светится, только гасит. Рваные перистые клочья сидят
// группами вдоль нескольких гряд (раскладка гряд - по снимку), между группами чисто.
// Границы резкие, как у настоящих холодных облаков; отдельно - мелкие глобулы Бока.
float LagSeg(vec2 p, vec2 a, vec2 b, float w) { vec2 d = b - a; float h = clamp(dot(p - a, d) / dot(d, d), 0.0, 1.0); return exp(-Sq(length(p - a - d * h) / (1.75 * w * (0.45 + 0.9 * sin(3.1416 * clamp(h, 0.08, 0.92)))))); }
float LagLanes(vec2 p) {
    vec3 q = vec3(p, 21.0);
    vec2 a = p + 0.014 * vec2(N(q * 6.0), N(q * 6.0 + 17.0)) + 0.0065 * vec2(N(q * 15.0 + 3.0), N(q * 15.0 + 29.0)) + 0.0034 * vec2(N(q * 36.0 + 5.0), N(q * 36.0 + 31.0)) + 0.0018 * vec2(N(q * 83.0), N(q * 83.0 + 13.0));
    // гряды: дуга вокруг ядра, столбик слева, кромка снизу, жила справа
    float G = 1.15 * LagSeg(a, vec2(-0.062, 0.108), vec2(-0.052, 0.140), 0.011) + 1.10 * LagSeg(a, vec2(-0.052, 0.140), vec2(-0.022, 0.176), 0.009) + 0.95 * LagSeg(a, vec2(-0.022, 0.176), vec2(0.030, 0.196), 0.007)
            + 1.05 * LagSeg(a, vec2(-0.184, 0.096), vec2(-0.166, 0.160), 0.008) + 1.00 * LagSeg(a, vec2(-0.290, 0.170), vec2(-0.255, 0.215), 0.012) + 1.20 * LagSeg(a, vec2(-0.255, 0.215), vec2(-0.275, 0.290), 0.017)
            + 1.00 * LagSeg(a, vec2(-0.200, 0.262), vec2(-0.110, 0.292), 0.012) + 1.05 * LagSeg(a, vec2(-0.142, 0.230), vec2(-0.132, 0.250), 0.007) + 1.00 * LagSeg(a, vec2(-0.045, 0.262), vec2(-0.036, 0.285), 0.010)
            + 1.00 * LagSeg(a, vec2(0.120, 0.140), vec2(0.200, 0.180), 0.011) + 0.95 * LagSeg(a, vec2(0.090, 0.030), vec2(0.165, 0.008), 0.018) + 1.10 * LagSeg(a, vec2(0.320, -0.090), vec2(0.385, -0.020), 0.013) + 1.15 * LagSeg(a, vec2(0.442, -0.100), vec2(0.420, -0.010), 0.011)
            + 0.85 * LagSeg(a, vec2(0.020, 0.008), vec2(0.058, 0.052), 0.007) + 0.90 * LagSeg(a, vec2(0.036, 0.200), vec2(0.004, 0.236), 0.007) + 1.10 * LagSeg(a, vec2(-0.495, -0.058), vec2(-0.470, -0.060), 0.012);
    G = min(G, 1.25);
    float pch = smoothstep(0.10, 0.55, N(vec3(p * 5.2, 90.0)) + 0.3 * N(vec3(a * 13.0, 91.0)));       // редкие группы сами по себе
    // перья: гребни в восемь масштабов, порог режет их резким краем
    float fe = 0.9 * Ridge(vec3(a * 11.0, 3.0), 8) + 0.40 * Fbm(vec3(a * 24.0, 13.0), 7, 0.66);
    // середина клочка плотная, к краю прозрачнее - виден газ за ним
    float x = 0.80 * fe + 0.46 * G, y = 0.80 * fe + 0.34 * pch;
    float t = 1.0 * smoothstep(0.66, 0.92, x) + 2.0 * Sq(smoothstep(0.82, 1.16, x)) + 0.28 * smoothstep(0.2, 1.0, G) * (0.3 + fe);
    t += 0.7 * smoothstep(0.78, 0.98, y) + 1.3 * Sq(smoothstep(0.88, 1.20, y));
    // глобулы: одиночные чёрные капли в пару пикселей снимка
    t += 1.9 * smoothstep(0.80, 0.96, Fbm(vec3(a * vec2(44.0, 34.0), 77.0), 4, 0.50) + 0.22 * pch);
    return t;
}
// p - в ширинах кадра, y вниз. a - прозрачность для звёзд за туманностью
vec4 Lagoon(vec2 p) {
    vec3 q = vec3(p, 3.7);
    // рваность: границы сдвигает турбулентность всех масштабов, амплитуда падает вместе с размером
    vec2 w = vec2(0.0); float a = 0.0042, f = 7.0;
    for (int k = 0; k < 8; k++) { w += a * vec2(N(q * f + 11.0 * float(k)), N(q * f + 11.0 * float(k) + 37.0)); a *= 0.60; f *= 2.03; }
    vec2 pg = p + w, pd = p + 1.35 * w.yx * vec2(1.0, -1.0), core_ = vec2(0.012, 0.150);
    vec3 E = LagGas(pg);
    E.gb = max(E.gb, E.r * vec2(0.13, 0.17));                       // чистого красного у газа не бывает, к водороду подмешан свет звёзд
    { float l0 = dot(E, vec3(0.45, 0.35, 0.20)); E *= 1.0 / (1.0 + 1.1 * max(l0 - 0.16, 0.0)); }      // середина не выгорает
    float L = dot(E, vec3(0.45, 0.35, 0.20)), tau = LagDust(pd);
    // течение: вдоль линий равной яркости газ вытянут в тонкие нити
    float h = 0.006; vec2 g = vec2(LagLum(pg + vec2(h, 0.0)) - LagLum(pg - vec2(h, 0.0)), LagLum(pg + vec2(0.0, h)) - LagLum(pg - vec2(0.0, h)));
    float gl = length(g) / (L + 0.004); vec2 t = normalize(vec2(-g.y, g.x) + 1e-5 * vec2(1.0, 0.3) + 0.0008 * vec2(N(q * 1.5), N(q * 1.5 + 9.0)));
    float fib = 0.0, ws = 0.0;
    for (int i = -6; i <= 6; i++) { float x = float(i) / 6.0, ww = exp(-2.0 * x * x); fib += ww * Fbm(vec3(pg + t * x * 0.012, 5.1) * 46.0, 3, 0.70); ws += ww; }
    fib /= ws;
    // нити - гребни: узкие светлые складки ударных фронтов, живут на крупных и рвутся на мелкие
    vec2 pr = p + 0.020 * vec2(N(q * 5.0 + 2.0), N(q * 5.0 + 19.0)) + 1.6 * w;
    float r1 = Ridge(vec3(pr, 8.2) * 4.2, 8), r2 = Ridge(vec3(pr * mat2(0.8, 0.6, -0.6, 0.8), 2.2) * 11.0, 7), cl = Fbm(vec3(pr, 4.4) * 4.0, 8, 0.55);
    float neb = smoothstep(0.010, 0.10, E.r - 1.2 * E.g), core = smoothstep(0.20, 0.75, L), rc = length((p - core_) * vec2(1.0, 1.15));
    // середина светится ровно - там рисует пыль; к краям газ рвётся сильнее
    float m = 0.34 * fib + (0.62 * (r1 - 0.40) + 0.55 * (r2 - 0.36)) * mix(0.45, 1.45, neb) * mix(1.0, 0.95, core) + 0.24 * cl;
    m *= 0.85 + min(gl * 1.1, 0.5);
    vec3 col = E * exp(m * vec3(0.95, 1.12, 1.05) - 0.10 * m * m);
    // пыль: крупная раскладка из таблицы с рваным краем плюс резкие жилы и глобулы
    float ed = Ridge(vec3(pd, 2.4) * 9.0, 7), bl = Fbm(vec3(pd, 6.6) * 13.0, 7, 0.62);
    tau *= exp(0.60 * bl + 0.80 * (ed - 0.42));
    float whr = mix(0.45, 1.0, neb) * mix(1.0, 0.65, smoothstep(0.045, 0.01, rc));
    float D = LagLanes(p) * whr * 0.62; vec2 to = normalize(core_ - p + 1e-5) * 0.0016;
    // сторона облачка к звёздам горит тонкой каймой, обратная тонет в тени
    float rimL = clamp(D - LagLanes(p + to) * whr * 0.62, 0.0, 1.0);
    // между клочьями - тонкая полупрозрачная паутина пыли
    float th = Fbm(vec3(pr * 9.0 + 0.5 * N(q * 13.0), 31.0), 8, 0.66), tf = Ridge(vec3(pr, 33.0) * 19.0, 7); tau += D + 0.85 * smoothstep(0.05, 0.75, th + 0.35 * (tf - 0.4)) * (0.4 + 0.6 * neb);
    vec3 T = exp(-tau * vec3(0.72, 1.0, 1.12));
    col = col * T + E * vec3(1.05, 0.55, 0.50) * rimL * 0.55;
    // чёрная точка: межзвёздная тьма темнеет, газ остаётся
    float Lc = dot(col, vec3(0.45, 0.35, 0.20)); col *= pow(clamp(Lc / 0.085, 0.0, 1.0), 0.45);
    // Песочные Часы у Гершеля 36: самое яркое место, тёпло-белое, вокруг голубоватый кислород
    float hg = exp(-Sq(rc / 0.013)) * (0.7 + 0.5 * fib), hz = exp(-rc / 0.045);
    col += (vec3(1.00, 0.95, 0.88) * 0.46 * hg + vec3(0.36, 0.25, 0.30) * 0.42 * hz) * exp(-0.7 * D);
    col = max(mix(vec3(dot(col, vec3(0.45, 0.35, 0.20))), col, 1.22), 0.0);
    return vec4(col, exp(-tau));
}

// ---- Небо «Глубокий космос»: почти чёрное, светят сами звёзды (их рисует ProceduralSky, гуще
// там, где альфа больше). Поперёк - узкая полоса галактики с резким краем пыли, над ней шаровые
// скопления россыпью, по углам еле заметные цветные пятна разреженного газа.
vec4 DeepSpace(vec3 d, vec3 sd, vec3 gC, vec3 gN, vec3 gE) {
    // у каждого номера неба полоса лежит по-своему
    vec3 r0 = H3(vec3(u_seed + 2.0, 31.0, 8.0)), r1 = H3(vec3(u_seed + 9.0, 5.0, 44.0));
    vec3 cam = gC; gN = normalize(gN + 1.3 * (r0 - 0.5)); gC = normalize(gC - dot(gC, gN) * gN); gE = cross(gN, gC);
    vec3 w = N3(d * 0.9 + sd), w2 = N3(d * 2.6 + sd + 7.0), q = d * 1.5 + 0.30 * w + 0.08 * w2 + sd;
    float b0 = asin(clamp(dot(d, gN), -1.0, 1.0)) + 0.10 * (r1.x - 0.3), l = atan(dot(d, gE), dot(d, gC)) + 0.7 * (r1.y - 0.5);
    float b = b0 + 0.050 * w.x + 0.014 * w2.y, cen = exp(-Sq(l / 0.62)), far_ = exp(-Sq(l / 1.7));
    float cl = Fbm(q * 2.2 + 7.0, 7, 0.55), mid = Fbm(q * 7.0 + 13.0, 6, 0.55);
    // свет полосы широкий и мягкий, к краям сходит в черноту; вдоль неё то гуще, то реже
    float disk = exp(-pow(abs(b) / (0.135 + 0.045 * cen + 0.030 * w.z), 1.7)) * (0.22 + 0.78 * far_) * (0.80 + 0.45 * w2.z), halo = exp(-abs(b) / 0.30) * (0.25 + 0.75 * far_);
    // звёздные облака: серые, местами голубоватые, местами тёплые
    float cloud = smoothstep(-0.35, 0.75, cl + 0.35 * mid);
    vec3 tint = mix(vec3(0.80, 0.86, 1.00), vec3(1.00, 0.84, 0.66), smoothstep(-0.35, 0.40, w2.x + 0.5 * cen + 0.4 * cl));
    // пыль полупрозрачная: плотность гуляет на всех масштабах, твёрдого края у неё нет.
    // Где тоньше - охра, гуще - ржавое, в самой толще почти чёрное
    float dk = Fbm(q * 2.6 + 0.45 * N3(q * 2.2 + 5.0) + 19.0, 11, 0.60), dk2 = Fbm(q * 9.0 + 0.4 * w2 + 31.0, 9, 0.62);
    float lay = exp(-Sq((b + 0.020 + 0.030 * w2.x) / (0.075 + 0.022 * w.y)));
    float tau = 1.75 * lay * exp(2.1 * dk + 1.0 * dk2) + 0.55 * exp(-Sq(b / 0.20)) * exp(2.6 * dk + 1.2 * dk2);
    vec3 T = exp(-tau * mix(vec3(0.42, 0.90, 1.75), vec3(0.50, 0.88, 1.35), smoothstep(-0.3, 0.4, w.x + 0.6 * w2.y)));
    vec3 col = tint * 0.175 * disk * (0.16 + 1.15 * cloud * cloud) * exp(0.45 * mid) * T;
    col += vec3(0.66, 0.55, 0.40) * 0.0032 * halo * exp(1.1 * cl) * T;
    // сама пыль чуть подсвечена звёздами вокруг: оттенок от охры до тёмно-красного
    vec3 dc = mix(vec3(0.024, 0.0085, 0.0030), vec3(0.026, 0.0150, 0.0075), smoothstep(-0.35, 0.45, dk2 + 0.6 * w2.z));
    col += dc * (1.0 - exp(-0.8 * tau)) * exp(-Sq(b / 0.15)) * (0.10 + 0.90 * far_) * exp(1.1 * dk2 - 0.9 * dk) * 0.66;
    // цветные пятна: еле заметные и рваные
    float p1 = smoothstep(0.08, 0.75, N(d * 2.3 + sd + 60.0) + 0.5 * cl), p2 = smoothstep(0.10, 0.75, N(d * 2.6 + sd + 83.0) + 0.5 * mid), p3 = smoothstep(0.15, 0.75, N(d * 2.0 + sd + 97.0) + 0.5 * cl);
    col += (vec3(0.060, 0.014, 0.007) * p1 + vec3(0.004, 0.022, 0.025) * p2 + vec3(0.010, 0.013, 0.030) * p3) * (0.45 + 0.7 * halo) * exp(1.2 * cl) * T * 0.52;
    float vis = clamp((0.05 + 0.07 * halo + 0.20 * disk * (0.4 + cloud)) * exp(0.8 * cl), 0.0, 0.45) * dot(T, vec3(0.35, 0.40, 0.25));
    // шаровые скопления: первое - недалеко от того места, куда смотрит камера вначале
    for (int k = 0; k < 3; k++) {
        vec3 h = H3(vec3(u_seed + 4.0, float(k) + 70.0, 6.0)), h2 = H3(vec3(float(k) + 21.0, u_seed + 6.0, 15.0));
        vec3 c = k == 0 ? normalize(cam + 0.75 * (h - 0.5)) : normalize(h - 0.5); float R = k == 0 ? 0.030 + 0.040 * h2.x : 0.010 + 0.022 * h2.x * h2.x;
        float a = length(d - c) / R, pr = 1.0 / pow(1.0 + a * a * 1.6, 1.15);
        vec3 gold = mix(vec3(1.00, 0.72, 0.27), vec3(1.00, 0.84, 0.58), h2.y);
        col += gold * (0.16 * pow(pr, 1.5) + 0.012 * pr) * mix(vec3(1.0), T, 0.85); vis = max(vis, clamp(1.25 * pow(pr, 0.62), 0.0, 1.0) * mix(1.0, T.g, 0.9));
    }
    // области водорода
    for (int k = 0; k < min(u_k, 7); k++) {
        float fk = float(k); vec3 h = H3(vec3(fk + 2.0, u_seed + 5.0, 3.0)), h2 = H3(vec3(u_seed + 1.0, fk + 8.0, 6.0));
        float lo_ = k == 0 ? 0.62 : 2.39996 * fk + 0.8 * h.x + 0.7 * u_seed, z = k == 0 ? 0.30 : (h.y - 0.5) * 0.9;
        vec3 c = normalize((gC * cos(lo_) + gE * sin(lo_)) * sqrt(1.0 - z * z) + gN * z); float R = k == 0 ? 0.50 : 0.17 + 0.20 * h.z, ca = dot(d, c);
        if (ca < 0.2) continue;
        vec3 ex = normalize(cross(c, abs(c.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), ey = cross(c, ex), so = h2 * 37.0 + sd;
        vec3 s = vec3(dot(d, ex), dot(d, ey), 0.0) / (ca * R), sw = s + 0.22 * N3(s * 0.9 + so) + 0.10 * N3(s * 2.3 + so + 4.0) + 0.045 * N3(s * 5.5 + so + 8.0) + 0.020 * N3(s * 13.0 + so);
        float r = length(sw), env = smoothstep(1.25, 0.15, r + 0.25 * N(s * 1.3 + so + 9.0)); if (env <= 0.0) continue;
        // пузыри: внутри пусто и видно звёзды, стенка яркая
        float hole = 1.0, wall = 0.0;
        for (int j = 0; j < 6; j++) {
            vec3 hb = H3(vec3(float(j) + 1.0, fk * 3.0 + u_seed, 9.0)); float rb = 0.085 + 0.15 * hb.z + (j == 0 ? 0.08 : 0.0);
            vec2 bc = (hb.xy - 0.5) * 0.78, o = (sw.xy - bc) * mat2(cos(6.0 * hb.z), sin(6.0 * hb.z), -sin(6.0 * hb.z), cos(6.0 * hb.z)) * vec2(1.0, 1.0 + 0.7 * hb.x);
            float x = length(o) / rb + 0.95 * N(sw * 3.6 + so + float(j) * 5.0) + 0.55 * N(sw * 8.5 + so + float(j)) + 0.28 * N(sw * 20.0 + so); hole *= 0.10 + 0.90 * smoothstep(0.72, 1.06, x);
            wall += exp(-Sq((x - 1.12) / (x < 1.12 ? 0.16 : 0.42))) * (0.4 + hb.y) * smoothstep(-0.35, 0.35, N(sw * 2.9 + so + float(j) * 11.0));
        }
        float f1 = Ridge(sw * 2.3 + so + 3.0, 9), f2 = Ridge(sw * 6.5 + so + 17.0, 7), cb = Fbm(sw * 2.7 + so + 29.0, 9, 0.62), core = exp(-Sq(r / 0.42));
        float f3 = Ridge(sw * 15.0 + so + 5.0, 6), web = (0.015 + 1.3 * f1 * f1 * f1 + 1.5 * f1 * f2 * f2 + 0.9 * f1 * f2 * f3) * exp(1.7 * cb);
        vec3 red = mix(vec3(0.78, 0.055, 0.030), vec3(0.95, 0.20, 0.085), smoothstep(0.35, 0.95, f1 + 0.5 * cb)), lil = vec3(0.60, 0.50, 0.66);
        // у каждой свой газ: водород, отражённый голубой, кислород с золотом, розовая, янтарная с фиолетовым
        if (k == 1) { red = mix(vec3(0.10, 0.24, 0.80), vec3(0.34, 0.60, 1.00), smoothstep(0.35, 0.95, f1 + 0.5 * cb)); lil = vec3(0.62, 0.74, 1.00); }
        if (k == 2) { red = mix(vec3(0.72, 0.34, 0.08), vec3(0.95, 0.66, 0.26), smoothstep(0.35, 0.95, f1 + 0.5 * cb)); lil = vec3(0.12, 0.66, 0.72); }
        if (k == 3) { red = mix(vec3(0.70, 0.08, 0.30), vec3(1.00, 0.34, 0.56), smoothstep(0.35, 0.95, f1 + 0.5 * cb)); lil = vec3(0.52, 0.46, 0.95); }
        if (k == 4) { red = mix(vec3(0.05, 0.42, 0.46), vec3(0.28, 0.78, 0.74), smoothstep(0.35, 0.95, f1 + 0.5 * cb)); lil = vec3(0.90, 0.42, 0.40); }
        vec3 E = red * web * env * hole * 0.62 + mix(red, lil, 0.35 + 0.65 * core) * wall * (0.25 + 1.3 * f1) * (0.25 + core) * env * 0.38 + lil * core * hole * (0.20 + 0.9 * f2) * exp(0.8 * cb) * 0.36;
        float du = env * (1.6 * smoothstep(0.1, 0.9, cb) * f1 + 0.5 * web) * hole; float br = k == 0 ? 0.20 : 0.12 + 0.14 * h2.z;
        col = col * exp(-du * vec3(0.7, 1.1, 1.5)) + E * br; vis = clamp(vis * exp(-0.9 * du) + 0.25 * core, 0.0, 1.0);
    }
    float m = max(col.r, max(col.g, col.b)); col *= (1.0 - exp(-m * 1.5)) / max(m * 1.5, 1e-5) * 1.35;
    m = dot(col, vec3(0.35, 0.40, 0.25)); col = max(mix(vec3(m), col, 1.22), 0.0) * pow(clamp(m / 0.012, 0.0, 1.0), 0.50);
    // за Гомункулом тёмное облако: на снимках он висит почти на чёрном
    float ek = acos(clamp(dot(d, normalize(gC * 0.302 - gE * 0.953 - gN * 0.011)), -1.0, 1.0)), dkc = smoothstep(0.35, 1.05, ek + 0.16 * w2.x);
    return vec4(col * mix(0.10, 1.0, dkc), vis * mix(0.45, 1.0, dkc));
}

void main() {
    if (u_face < 0) { vec4 l = Lagoon((gl_FragCoord.xy / u_size - vec2(0.5, 0.33477)) * vec2(1.0, 1.0)); o0 = vec4(pow(clamp(l.rgb, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); return; }   // стенд
    vec2 uv = gl_FragCoord.xy / u_size * 2.0 - 1.0;
    vec3 d = normalize(u_face == 0 ? vec3(1.0, -uv.y, -uv.x) : (u_face == 1 ? vec3(-1.0, -uv.y, uv.x) : (u_face == 2 ? vec3(uv.x, 1.0, uv.y)
           : (u_face == 3 ? vec3(uv.x, -1.0, -uv.y) : (u_face == 4 ? vec3(uv.x, -uv.y, 1.0) : vec3(-uv.x, -uv.y, -1.0))))));
    vec3 sd = vec3(fract(u_seed * 0.37 + 0.11), fract(u_seed * 0.71 + 0.43), fract(u_seed * 0.13 + 0.79)) * 50.0;
    vec3 gC = normalize(vec3(0.09, 0.15, -0.98)), gN = normalize(vec3(0.55, 0.8, 0.2)); gN = normalize(gN - dot(gN, gC) * gC);
    vec3 gE = cross(gN, gC);

    if (u_style == 1) { vec4 v = DeepSpace(d, sd, gC, gN, gE); o0 = vec4(pow(clamp(v.rgb, 0.0, 1.0), vec3(1.0 / 3.0)), v.a); return; }
    // ---- звёздный фон: свет неразличимых звёзд, бурые облака пыли, слабая водородная дымка
    vec3 w = N3(d * 0.8 + sd), q = d * 1.2 + 0.30 * w + sd;
    float b = asin(clamp(dot(d, gN), -1.0, 1.0)) + 0.10 * w.x, band = exp(-Sq(b / 0.42));
    float cl = Fbm(q * 1.3 + 7.0, 8, 0.56), fine = Fbm(d * 9.0 + sd, 6, 0.62);
    float dk = Fbm(q * 1.7 + 0.35 * N3(q * 2.0) + 19.0, 9, 0.60), fil = Ridge(q * 1.9 + 23.0, 8);
    float tau = (0.35 + 0.9 * band) * (2.2 * smoothstep(-0.05, 0.95, dk) + 2.6 * fil * fil * smoothstep(-0.4, 0.5, dk));
    vec3 T = exp(-tau * vec3(0.62, 0.95, 1.40));
    float light = (0.10 + 0.90 * band) * exp(0.95 * cl) * (1.0 + 0.30 * fine);
    vec3 col = mix(vec3(0.95, 0.84, 0.70), vec3(1.0, 0.70, 0.44), smoothstep(-0.2, 0.7, w.y)) * light * T * 0.050;
    // пыль сама чуть светится рассеянным светом: не чёрная, а бурая и местами синеватая
    col += (vec3(0.040, 0.021, 0.014) * smoothstep(0.1, 1.6, tau) + vec3(0.010, 0.014, 0.024) * smoothstep(0.2, 0.8, w.z)) * (0.35 + band) * (0.7 + 0.5 * fine) * 0.42;
    float veil = smoothstep(-0.10, 0.75, Fbm(q * 0.9 + 41.0, 5, 0.55)), hv = Ridge(q * 2.6 + 0.4 * w + 47.0, 8);
    col += vec3(0.80, 0.13, 0.11) * veil * (0.25 + band) * (0.012 + 0.060 * hv * hv) * sqrt(T);
    float vis = dot(T, vec3(0.35, 0.40, 0.25)) * (0.30 + 0.70 * band) * exp(0.6 * cl);

    // ---- туманности: раскиданы золотым углом, гуще к Млечному Пути
    for (int k = 1; k < u_k; k++) {
        float fk = float(k); vec3 h = H3(vec3(fk + 1.0, u_seed + 3.0, 7.0)), h2 = H3(vec3(u_seed + 11.0, fk + 5.0, 2.0)), h3 = H3(vec3(fk, 9.0, u_seed + 1.0));
        float l = 2.39996 * fk + 0.5 * h.x + 0.9 * u_seed, z = (h.y * 2.0 - 1.0); z = sign(z) * pow(abs(z), 1.7) * 0.92;
        vec3 c = normalize((gC * cos(l) + gE * sin(l)) * sqrt(1.0 - z * z) + gN * z);
        float R = 0.10 + 0.32 * h.z * h.z + (k < 6 ? 0.10 : 0.0), ca = dot(d, c);
        if (ca < cos(1.35 * R)) continue;
        vec3 so = h2 * 43.0 + sd, st = vec3((h3.xy - 0.5) * 0.55, -0.10), ex = normalize(cross(c, abs(c.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), ey = cross(c, ex);
        // свой состав: чаще розовый водород, реже золото с серой, лазурный кислород, синяя отражательная
        float kd = h2.x; vec3 HOT = vec3(1.00, 0.62, 0.92), MID = vec3(1.00, 0.30, 0.47), RIM = vec3(1.00, 0.115, 0.085);
        if (kd > 0.76) { if (kd < 0.86) { HOT = vec3(0.50, 0.92, 1.05); MID = vec3(0.92, 0.46, 0.50); RIM = vec3(1.0, 0.30, 0.10); } else if (kd < 0.92) { HOT = vec3(0.50, 0.70, 1.25); MID = vec3(0.40, 0.46, 0.95); RIM = vec3(0.85, 0.16, 0.24); } else { HOT = vec3(1.10, 0.86, 0.62); MID = vec3(1.05, 0.50, 0.22); RIM = vec3(0.95, 0.17, 0.08); } }
        vec3 E = vec3(0.0), Tr = vec3(1.0);
        float jit = H3(vec3(gl_FragCoord.xy, fk)).x; const int NS = 30; float ds = 2.2 / float(NS);
        for (int i = 0; i < NS; i++) {
            float zz = -1.1 + (float(i) + jit) * ds;
            vec3 s = vec3(dot(d, ex), dot(d, ey), 0.0) * (1.0 + zz * R * 0.6) / (R * max(ca, 0.2)); s.z = zz;
            if (dot(s, s) > 2.2) continue;
            float g = Gas(s, so, st, 8); if (g < 0.004) continue;
            float du = Dust(s, so, g, 6);
            // тень: сколько газа и пыли между точкой и звездой
            vec3 sl = st - s; float Ls = length(sl), ts = 0.0; float hk = jit;
            for (int j = 0; j < 7; j++) { float u = (float(j) + 0.3 + 0.7 * hk) / 7.0; ts += Gas(s + sl * u * u, so, st, 5) * 2.0 * u; }
            ts *= Ls / 7.0; float ion = exp(-1.55 * ts), J = 1.0 / (0.09 + Ls * Ls);
            // фронт: газ ещё ионизован, но уже плотный - узкая алая кромка
            float fr = smoothstep(0.02, 0.22, ion) * smoothstep(0.62, 0.20, ion) * smoothstep(0.35, 1.3, g);
            vec3 cc = mix(RIM, MID, smoothstep(0.10, 0.50, ion)); cc = mix(cc, HOT, smoothstep(0.52, 0.92, ion) * smoothstep(1.0, 0.25, Ls));
            float n2 = g * g / (1.0 + 0.35 * g);
            E += Tr * ds * (cc * n2 * (0.05 + ion) * min(J, 5.0) * 0.36 + RIM * fr * g * 0.75 + HOT * g * ion * exp(-Ls / 0.16) * 1.3);
            E += Tr * ds * du * (vec3(0.20, 0.075, 0.050) * 0.05 + HOT * 0.10 * ion * min(J, 3.0) * 0.3);
            Tr *= exp(-ds * (du * 2.6 + g * 0.22) * vec3(0.70, 1.0, 1.30));
        }
        // края облака сходят на нет сами; из круга ничего не вырезано
        float rim = smoothstep(1.35, 1.0, acos(clamp(ca, -1.0, 1.0)) / R); E *= rim; Tr = mix(vec3(1.0), Tr, rim);
        float br = 0.07 + 0.13 * h3.z;
        col = col * Tr + E * br;
        vis = vis * dot(Tr, vec3(0.35, 0.40, 0.25)) * mix(1.0, 0.75, clamp(dot(E, vec3(0.5)), 0.0, 1.0));
    }
    // мягкий предел: самое яркое подходит к белому, но не срезается
    float m = max(col.r, max(col.g, col.b)); col *= (1.0 - exp(-m * 1.5)) / max(m * 1.5, 1e-5) * 1.35;
    // чёрная точка: пустое небо чёрное, а не серо-бурое; яркие облака не трогаем
    m = dot(col, vec3(0.35, 0.40, 0.25)); col = mix(vec3(m), col, 1.15) * pow(clamp(m / 0.085, 0.0, 1.0), 0.75); col = max(col, 0.0);
    // ---- Лагуна прямо по курсу стартовой камеры, за дырой: 74 градуса в ширину, края рваные
    {
        vec3 c = normalize(vec3(0.05, 0.18, -1.0)), ex = normalize(cross(c, vec3(0.0, 1.0, 0.0))), ey = cross(ex, c);
        float ca = dot(d, c);
        if (ca > 0.45) {
            vec2 p = vec2(dot(d, ex), -dot(d, ey)) / (ca * 1.5);
            float e_ = max(abs(p.x) / 0.50, abs(p.y) / 0.335) + 0.20 * Fbm(d * 3.0 + 71.0, 5, 0.6), k = smoothstep(1.06, 0.72, e_);
            if (k > 0.0) {
                vec4 L = Lagoon(p);
                for (int i = 0; i < u_starN; i++) {
                    vec4 A = texelFetch(u_lag, ivec2(i, 4), 0); vec2 B = texelFetch(u_lag, ivec2(i, 5), 0).xy, dd = p - A.xy; float r2 = dot(dd, dd);
                    if (r2 < 4e-4) L.rgb += vec3(A.w, B) * A.z * (1.6 * exp(-r2 / 1.0e-6) + 0.10 * exp(-r2 / 1.2e-5));
                }
                col = mix(col, L.rgb, k); vis = mix(vis, 0.85 * L.a, k);
            }
        }
    }
    o0 = vec4(pow(clamp(col, 0.0, 1.0), vec3(1.0 / 3.0)), clamp(vis, 0.0, 1.0));
}
