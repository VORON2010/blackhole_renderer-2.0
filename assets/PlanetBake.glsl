#version 330 core
// Запекание процедурной планеты в карту 2048x1024 (равнопромежуточная проекция).
// Делается один раз, когда планета появляется: тут можно позволить себе то, что в
// трассировке на каждый пиксель кадра слишком дорого - десятки октав, плиты, эрозию.
//
// Проход 0: высота и служебные поля в RGBA32F.
//   x - высота в радиусах планеты (0 - уровень моря), y - «материковость» (крупный
//   масштаб, для климата), z - пояса гор / маска бурь, w - альбедо кратеров / расплав.
// Проход 1: по соседям из прохода 0 - наклоны, цвет, облака.
//   out0 (sRGB) - альбедо, в альфе облака; out1 - наклон на восток и на север
//   (t / (1 + |t|)), высота (0.5 + h / hScale / 2), в альфе вода (у лавы - расплав).

layout(location = 0) out vec4 o0;
layout(location = 1) out vec4 o1;

uniform int u_pass;
uniform int u_look;
uniform float u_seed;
uniform float u_teq;
uniform float u_rkm;        // радиус планеты, км
uniform vec4 u_gen0;        // океан (доля), тектоника, кратеры, лёд
uniform vec4 u_gen1;        // оттенок, облачность, жизнь, сколько полос / вариант
uniform vec2 u_size;
uniform float u_hScale;     // перепад высот, который помещается в 8 бит рельефа
uniform sampler2D u_height;
// настоящие карты (Renderer::Init): u_maps - альбедо (0 Луна, 1 Марс, 2 Меркурий,
// 4 Юпитер, 5 Сатурн), u_earth - Земля (облака в альфе слоя 0), u_rel - рельеф
// (B - высота: 0 Луна LOLA, 1 Марс MOLA)
uniform sampler2DArray u_maps;
uniform sampler2DArray u_earth;
uniform sampler2DArray u_rel;
uniform sampler2DArray u_moons;

#define L_ROCK 10
#define L_DESERT 11
#define L_TERRA 12
#define L_ICE 13
#define L_LAVA 14
#define L_GAS 15
#define L_ICEGIANT 16
#define L_OCEAN 26
#define L_EYEBALL 27
#define L_SNOWBALL 28
#define L_HAZY 29
#define L_SUBNEP 30

const float PI = 3.14159265;

// ---------- шум ----------
// Целочисленный хеш (pcg3d): у sin-хешей на больших координатах видна сетка.
uvec3 Pcg3(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}
vec3 H3(vec3 c) { return vec3(Pcg3(uvec3(ivec3(c) + 65536))) * (1.0 / 4294967295.0); }
float H1(float a, float b) { return H3(vec3(floor(a * 997.0), b, 17.0)).x; }

float Noise(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec3 a = vec3(1, 0, 0), b = vec3(0, 1, 0), c = vec3(0, 0, 1);
    float n000 = dot(H3(i) * 2.0 - 1.0, f), n100 = dot(H3(i + a) * 2.0 - 1.0, f - a);
    float n010 = dot(H3(i + b) * 2.0 - 1.0, f - b), n110 = dot(H3(i + a + b) * 2.0 - 1.0, f - a - b);
    float n001 = dot(H3(i + c) * 2.0 - 1.0, f - c), n101 = dot(H3(i + a + c) * 2.0 - 1.0, f - a - c);
    float n011 = dot(H3(i + b + c) * 2.0 - 1.0, f - b - c), n111 = dot(H3(i + a + b + c) * 2.0 - 1.0, f - a - b - c);
    return 1.6 * mix(mix(mix(n000, n100, u.x), mix(n010, n110, u.x), u.y), mix(mix(n001, n101, u.x), mix(n011, n111, u.x), u.y), u.z);
}
// октавы с поворотом между ними - иначе видна ориентация решётки
const mat3 ROT = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float Fbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < 14; k++) { if (k >= oct) break; s += a * Noise(p); p = ROT * p * 2.03 + 1.7; a *= 0.5; }
    return s;
}
float Ridged(vec3 p, int oct) {
    float a = 0.5, s = 0.0, w = 1.0;
    for (int k = 0; k < 14; k++) {
        if (k >= oct) break;
        float n = 1.0 - abs(Noise(p));
        n *= n * w;
        w = clamp(n * 1.8, 0.0, 1.0);
        s += a * n; p = ROT * p * 2.07 + 5.3; a *= 0.5;
    }
    return s;
}
vec3 Warp(vec3 p, float k) {
    return p + k * vec3(Noise(p + vec3(1.7, 0.0, 3.1)), Noise(p + vec3(8.3, 2.8, 0.4)), Noise(p + vec3(4.1, 6.6, 9.0)));
}
// F1, F2 и номер ячейки
vec3 Worley(vec3 p) {
    vec3 ip = floor(p), fp = fract(p);
    float f1 = 9.0, f2 = 9.0, id = 0.0;
    for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec3 o = vec3(x, y, z);
        vec3 h = H3(ip + o);
        float d = length(o + h - fp);
        if (d < f1) { f2 = f1; f1 = d; id = H3(ip + o + 31.0).x; }
        else if (d < f2) f2 = d;
    }
    return vec3(f1, f2, id);
}

// Перевод «единиц» в радиусы: горы до ~1.5% радиуса у мелких, ~0.15% у суперземель.
float Relief() { return clamp(9.0 / max(u_rkm, 300.0), 0.0006, 0.012); }

vec3 SO;    // сдвиг по зерну
float SU(float k) { return H3(vec3(u_seed, k, 91.0)).x; }

// ---------- настоящие карты как исходник ----------
// Шум, как его ни крути, выдаёт себя: одинаковые завитки, ровная «мраморность».
// Поэтому основа - настоящие данные: материки - затопленный рельеф Марса или Луны
// (береговые линии и бассейны природные), облака - снимок облаков Земли, полосы
// гигантов - снимки Юпитера и Сатурна. Карты повёрнуты, отражены, перемасштабированы
// и перекрашены под планету; шум только добавляет мелочь поверх.
// Доли площади ниже высоты (процентили по площади, шаг 1/16) - для уровня моря.
const float MARS_P[17] = float[17](0.000, 0.141, 0.176, 0.200, 0.243, 0.294, 0.349, 0.408, 0.471, 0.522, 0.549, 0.576, 0.596, 0.620, 0.651, 0.722, 1.000);
const float MOON_P[17] = float[17](0.000, 0.216, 0.275, 0.306, 0.329, 0.353, 0.376, 0.400, 0.424, 0.451, 0.482, 0.522, 0.565, 0.620, 0.690, 0.780, 1.000);
const float EARTH_P[17] = float[17](0.000, 0.101, 0.112, 0.123, 0.134, 0.145, 0.157, 0.171, 0.189, 0.221, 0.324, 0.465, 0.553, 0.589, 0.624, 0.685, 0.954);
mat3 RT;        // поворот исходной карты
mat3 RT2;       // поворот второй карты (каменные: смесь двух снимков)
float SRC;      // рельеф: 0 - Луна, 1 - Марс

vec2 UVof(vec3 d) { return vec2(atan(-d.z, d.x) / (2.0 * PI) + 0.5, 0.5 - asin(clamp(d.y, -1.0, 1.0)) / PI); }
float Pct(float p) {
    float x = clamp(p, 0.0, 1.0) * 16.0;
    int i = min(int(x), 15);
    float f = x - float(i);
    if (SRC > 7.5) return mix(EARTH_P[i], EARTH_P[i + 1], f);
    return SRC > 0.5 ? mix(MARS_P[i], MARS_P[i + 1], f) : mix(MOON_P[i], MOON_P[i + 1], f);
}
float DemH(vec3 d, float lod) { return textureLod(u_rel, vec3(UVof(RT * d), SRC), lod).b; }
vec2 DemS(vec3 d, float lod) { return textureLod(u_rel, vec3(UVof(RT * d), SRC), lod).rg - 0.5; }
// Спутниковый снимок Земли как образец поверхности: k - какая местность. Кусок снимка
// кладётся с трёх сторон и зеркально повторяется, поэтому швов нет, а леса, дюны и русла -
// настоящие.
vec3 Donor(vec3 q, int k) {
    // центр (долгота, широта) и полуразмер в градусах
    vec4 r = k == 0 ? vec4(13.0, 23.5, 13.0, 5.0)        // Сахара
           : k == 1 ? vec4(133.0, -25.5, 11.0, 4.5)      // Австралия
           : k == 2 ? vec4(-62.0, -4.5, 7.0, 4.5)        // Амазония
           : k == 3 ? vec4(16.0, 11.0, 15.0, 2.6)        // Сахель, саванна
           : k == 4 ? vec4(45.0, 55.0, 14.0, 4.0)        // Русская равнина
           : k == 5 ? vec4(108.0, 66.5, 18.0, 3.5)       // Сибирь, тундра
           : vec4(-41.0, 73.0, 6.0, 4.5);                // Гренландия
    vec3 w = pow(abs(q), vec3(6.0)); w /= w.x + w.y + w.z;
    vec3 p = q * 2.7 + SO;                               // размер местности на планете близок к настоящему
    vec3 c = vec3(0.0);
    for (int a = 0; a < 3; a++) {
        vec2 u = a == 0 ? p.yz : (a == 1 ? p.zx : p.xy);
        vec2 s = abs(fract(u * 0.5) * 2.0 - 1.0) * 2.0 - 1.0;
        vec2 g = r.xy + s * r.zw;
        c += textureLod(u_earth, vec3(g.x / 360.0 + 0.5, 0.5 - g.y / 180.0, 0.0), 1.0).rgb * (a == 0 ? w.x : (a == 1 ? w.y : w.z));
    }
    return c;
}
// яркость исходного альбедо относительно среднего по карте
float MapL(vec3 d, float layer, float lod) {
    vec3 c = textureLod(u_maps, vec3(UVof(RT * d), layer), lod).rgb;
    float m = layer < 0.5 ? 0.297 : (layer < 1.5 ? 0.21 : 0.229);
    return dot(c, vec3(0.3, 0.55, 0.15)) / m;
}
// альбедо каменных: Луна или Меркурий (у Меркурия моря не такие контрастные)
float RockLayer() { return SU(207.0) < 0.4 ? 0.0 : 2.0; }
// Смесь двух снимков под разными поворотами, граница - крупный искажённый шум. Один и
// тот же снимок у всех каменных планет узнавался: те же моря, те же лучи.
float RockMix(vec3 q) { return smoothstep(-0.18, 0.18, Fbm(Warp(q * 1.1 + SO + 50.0, 0.7), 4) + (SU(212.0) - 0.5) * 0.5); }
float RockL(vec3 q) {
    float m = RockMix(q);
    float a = MapL(q, RockLayer(), 0.0);
    vec3 c2 = textureLod(u_maps, vec3(UVof(RT2 * q), 2.0 - RockLayer()), 0.0).rgb;
    float b = dot(c2, vec3(0.3, 0.55, 0.15)) / (RockLayer() < 1.0 ? 0.229 : 0.297);
    return mix(a, b, m);
}
mat3 RotY(float a) { float c = cos(a), s = sin(a); return mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c); }
mat3 RotX(float a) { float c = cos(a), s = sin(a); return mat3(1.0, 0.0, 0.0, 0.0, c, s, 0.0, -s, c); }
// лёгкое искажение, чтобы материки не повторяли исходник один в один
// (рельеф Земли гнём сильнее: свои материки узнаются сразу)
vec3 SrcWarp(vec3 q) { return normalize(q + (SRC > 7.5 ? 0.34 : 0.03) * vec3(Noise(q * 3.0 + SO), Noise(q * 3.0 + SO + 7.1), Noise(q * 3.0 + SO + 3.3))); }

// ---------- лоскутный синтез ----------
// Поверхность собрана из кусков настоящих карт (рельеф LOLA, MOLA, MLA, снимки «Галилео» и
// «Кассини»): у каждого лоскута свой источник, место, поворот, зеркало и масштаб, стыки рваные.
// Кратеры, гряды и разломы настоящие, а целиком такого мира нет - узнавать нечего.
const int PN = 20;
struct Lay { float alb; float rel; float amp; float med; };   // альбедо: < 100 - u_moons, >= 100 - u_maps; рельеф (-1 нет), сила, середина высот
Lay LayOf(int fam, float r) {
    if (fam == 0) return r < 0.45 ? Lay(100.0, 0.0, 1.00, 0.424) : Lay(102.0, 2.0, 0.62, 0.45);          // камень: Луна и Меркурий
    if (fam == 1) return Lay(101.0, 1.0, 1.0, 0.471);                                                     // Марс
    if (fam == 2) return r < 0.80 ? Lay(1.0, -1.0, 0.0, 0.0) : Lay(2.0, -1.0, 0.0, 0.0);                  // Европа, немного Ганимеда
    if (fam == 3) return r < 0.60 ? Lay(2.0, 0.0, 0.45, 0.424) : Lay(3.0, 0.0, 0.55, 0.424);              // Ганимед, Каллисто
    if (fam == 6) return Lay(0.0, -1.0, 0.0, 0.0);                                                       // Ио
    if (fam == 4) return r < 0.55 ? Lay(5.0, 2.0, 0.14, 0.45) : Lay(9.0, 0.0, 0.26, 0.424);               // Энцелад, Диона
    return r < 0.5 ? Lay(8.0, 0.0, 0.85, 0.424) : Lay(10.0, 2.0, 0.70, 0.45);                              // Рея, Тефия
}
vec3 LayTex(float l, vec2 uv, float lod) { return l > 99.5 ? textureLod(u_maps, vec3(uv, l - 100.0), lod).rgb : textureLod(u_moons, vec3(uv, l), lod).rgb; }
// h - высота (около 0, размах порядка 1), возвращает цвет относительно среднего по источнику
vec3 Patches(vec3 q, int fam, float lodAdd, out float h) {
    vec3 w = vec3(Noise(q * 3.1 + SO), Noise(q * 3.1 + SO + 19.0), Noise(q * 3.1 + SO + 37.0)) * 0.20
           + vec3(Noise(q * 13.0 + SO), Noise(q * 13.0 + SO + 11.0), Noise(q * 13.0 + SO + 23.0)) * 0.055 + vec3(Noise(q * 47.0 + SO), Noise(q * 47.0 + SO + 5.0), Noise(q * 47.0 + SO + 9.0)) * 0.018;
    vec3 qw = normalize(q + w);
    float D[PN], dm = 9.0; vec3 C[PN];
    for (int i = 0; i < PN; i++) {
        float f = float(i), y = 1.0 - 2.0 * (f + 0.5) / float(PN), a = f * 2.3999632 + 6.28 * SU(400.0);
        vec3 c = vec3(sqrt(1.0 - y * y) * cos(a), y, sqrt(1.0 - y * y) * sin(a)) + 0.42 * (H3(vec3(u_seed, f, 401.0)) - 0.5);
        C[i] = normalize(c); D[i] = 1.0 - dot(qw, C[i]); dm = min(dm, D[i]);
    }
    vec3 col = vec3(0.0); h = 0.0; float W = 0.0;
    for (int i = 0; i < PN; i++) {
        float wt = exp(-(D[i] - dm) * 70.0) - 0.03;
        if (wt <= 0.0) continue;
        vec3 c = C[i], r1 = H3(vec3(u_seed, float(i), 402.0)), r2 = H3(vec3(u_seed, float(i), 403.0));
        vec3 t1 = normalize(cross(c, abs(c.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), t2 = cross(c, t1);
        float sp = r1.x * 6.2831853, sc = fam == 9 ? mix(0.85, 1.5, r2.y) : mix(1.0, 1.9, r2.y), g = max(dot(q, c), 0.2);
        vec2 v = vec2(dot(q, t1), dot(q, t2)) * sc / g;
        v = vec2(v.x * cos(sp) - v.y * sin(sp), v.x * sin(sp) + v.y * cos(sp)); if (r2.z < 0.5) v.x = -v.x;
        float la = (r1.y - 0.5) * (fam == 1 ? 1.0 : 1.3), lo = r1.z * 6.2831853;
        vec3 c2 = vec3(cos(la) * cos(lo), sin(la), -cos(la) * sin(lo)), e = vec3(c2.z, 0.0, -c2.x) / cos(la), n = cross(c2, e);
        vec2 uv = UVof(normalize(c2 + e * v.x + n * v.y));
        float lod = log2(sc) + lodAdd;
        if (fam == 9) h += wt * textureLod(u_rel, vec3(uv, 8.0), lod).b;
        else {
            Lay L = LayOf(fam, r2.x);
            vec3 m = LayTex(L.alb, vec2(0.5, 0.5), 11.0), a = LayTex(L.alb, uv, lod);
            // крупные пятна источника (моря, материки) приглушены: их рисунок - самое узнаваемое
            vec3 big = LayTex(L.alb, uv, 6.5);
            a *= mix(vec3(1.0), m / max(big, 0.02), 0.35);
            col += wt * a / max(m, 0.01);
            if (L.rel > -0.5) h += wt * (textureLod(u_rel, vec3(uv, L.rel), lod).b - L.med) * L.amp * 2.0;
        }
        W += wt;
    }
    h /= W;
    return col / W;
}
int IceFam() { return 2 + min(int(SU(410.0) * 4.0), 3); }

// ---------- кратеры ----------
// Профиль как у настоящих: чаша, вал, пологий выброс; у крупных плоское дно и горка.
vec2 CraterOct(vec3 p, float sc, float dens, float big) {
    vec3 ip = floor(p), fp = fract(p);
    float h = 0.0, alb = 1.0;
    for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec3 o = vec3(x, y, z);
        vec3 hs = H3(ip + o + 71.0);
        if (hs.x > dens) continue;
        vec3 hs2 = H3(ip + o + 13.0);
        float rr = 0.1 + 0.34 * hs.y * hs.y * hs.y;
        vec3 cv = o + 0.15 + 0.7 * hs2 - fp;
        float d = length(cv) / rr;
        if (d > 2.4) continue;
        // старые оплывают: вал ниже, дно мельче (их большинство)
        float age = sqrt(fract(hs.z * 7.31));
        float cav = d * d - 1.0;
        float rx = min(d - 1.6, 0.0);
        float rim = 0.5 * rx * rx;
        float fl = -mix(0.95, 0.45, big);
        float k1 = 0.25, hh = clamp(0.5 + 0.5 * (fl - cav) / k1, 0.0, 1.0);
        float sh = mix(fl, cav, hh) + k1 * hh * (1.0 - hh);          // плавный max
        float k2 = 0.3, h2 = clamp(0.5 + 0.5 * (rim - sh) / k2, 0.0, 1.0);
        sh = mix(rim, sh, h2) - k2 * h2 * (1.0 - h2);                 // плавный min
        sh += big * 0.35 * exp(-d * d / 0.02);
        sh *= mix(1.0, 0.2, age * age);
        h += sh * 0.45 * rr / sc;
        float fresh = smoothstep(0.25, 0.0, age);
        // лучи выброса у самых свежих
        float ray = fresh * pow(0.5 + 0.5 * Noise(normalize(cv) * 9.0 + hs * 50.0), 6.0) * exp(-max(d - 1.0, 0.0) * 0.9) * smoothstep(1.0, 1.15, d) * smoothstep(2.4, 1.7, d);
        // свежие (редкие) - светлее с лучами, старые почти не отличаются по цвету
        fresh *= step(0.85, hs2.x);
        alb *= 1.0 + fresh * (0.22 * smoothstep(1.2, 0.5, d) + 0.18 * exp(-max(d - 1.0, 0.0) * 1.6) * smoothstep(2.4, 1.8, d)) + ray * 0.5
                   - 0.04 * (1.0 - fresh) * smoothstep(1.0, 0.5, d);
    }
    return vec2(h, alb);
}
vec2 Craters(vec3 q, float dens, int nOct) {
    vec2 acc = vec2(0.0, 1.0);
    float sc = 3.2;
    for (int k = 0; k < 9; k++) {
        if (k >= nOct) break;
        vec2 c = CraterOct(q * sc + SO + float(k) * 17.0, sc, min(dens * (0.06 + 0.16 * float(k)), 0.95), clamp(1.0 - 0.45 * float(k), 0.0, 1.0));
        acc.x += c.x;
        acc.y *= c.y;
        sc *= 2.3;
    }
    // у крупных тел кратеры мельче относительно радиуса
    acc.x *= clamp(Relief() / 0.004, 0.2, 1.0);
    return acc;
}

// ---------- рельеф каменных планет ----------
// Материки: искажённый шум крупного масштаба плюс плиты (ячейки Ворлея): на границах
// плит - горные пояса и срединные хребты в океане. Возвращает высоту в «единицах»
// (порядка -0.4..1), cont - насколько далеко вглубь материка, belt - близость к границе плит.
float TerraBase(vec3 q, out float cont, out float belt) {
    float lvl = Pct(u_gen0.x), tect = u_gen0.y;
    // рельеф Земли лоскутами: берега, шельфы и хребты настоящие, материки - свои
    float d0, d5; Patches(q, 9, 0.0, d0); Patches(q, 9, 5.5, d5);
    float bias = 0.16 * Fbm(Warp(q * 1.3 + SO + 90.0, 0.5), 4);
    float e = (d0 + bias - lvl) * 4.0;
    cont = (d5 + bias - lvl) * 2.5;
    belt = clamp(abs(d0 - d5) * 6.0 * smoothstep(lvl, lvl + 0.15, d0), 0.0, 1.0);
    float land = smoothstep(-0.04, 0.1, e);
    // мелочь, которой нет в исходнике (точка ~5 км): гребни на склонах, холмы
    float rid = Ridged(Warp(q * 9.0 + SO * 0.7, 0.25), 7);
    float hills = Fbm(q * 22.0 + SO * 1.9, 6);
    float h = e * 0.35 + (rid * rid * 0.12 * (0.4 + belt * tect) + 0.04 * hills) * land;
    h += (1.0 - land) * 0.03 * hills;
    return h;
}

// Овраги и долины вдоль склона (фильтр эрозии): в ячейках вокруг точки - косинусы
// вдоль направления стока; на крутых склонах они складываются в ветвистые промоины.
float Gullies(vec3 p, vec3 dir) {
    vec3 ip = floor(p), fp = fract(p);
    float va = 0.0, wt = 0.0;
    for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec3 o = vec3(x, y, z);
        vec3 pp = fp - o - H3(ip + o) * 0.6;
        float w = exp(-dot(pp, pp) * 2.2);
        float m = dot(pp, dir);
        va += cos(m * 2.0 * PI) * w;
        wt += w;
    }
    return va / max(wt, 1e-4);
}

float TerraH(vec3 q, out float cont, out float belt) {
    float h0 = TerraBase(q, cont, belt);
    // направление стока по крупному рельефу
    vec3 t1 = normalize(cross(q, abs(q.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0)));
    vec3 t2 = cross(q, t1);
    float e = 0.004, c2, b2;
    float hx = TerraBase(normalize(q + t1 * e), c2, b2);
    float hy = TerraBase(normalize(q + t2 * e), c2, b2);
    vec3 g = (t1 * (hx - h0) + t2 * (hy - h0)) / e;
    float gl = length(g);
    if (gl > 1e-4 && h0 > 0.0) {
        vec3 dir = g / gl;
        float amp = 0.035 * smoothstep(0.0, 2.5, gl);
        float f = 26.0, a = 1.0, s = 0.0;
        for (int k = 0; k < 4; k++) {
            s += a * Gullies(q * f + SO, dir);
            f *= 2.1; a *= 0.5;
        }
        h0 += amp * s * smoothstep(0.0, 0.04, h0);
    }
    return h0;
}


// ---------- остальные каменистые ----------
float MareMask(vec3 q) {
    float mare = 0.0;
    int nb = int(SU(1.0) * 5.99);
    for (int k = 0; k < 5; k++) {
        if (k >= nb) break;
        float fk = float(k);
        vec3 dir = normalize(vec3(SU(10.0 + fk), SU(20.0 + fk), SU(30.0 + fk)) - 0.5);
        float r = 0.2 + 0.4 * SU(40.0 + fk);
        float ang = acos(clamp(dot(q, dir), -1.0, 1.0)) + 0.32 * Fbm(Warp(q * 2.2 + SO + fk * 5.0, 0.6), 7);
        mare = max(mare, smoothstep(r, r - 0.08, ang) * smoothstep(-0.35, 0.1, Fbm(q * 5.0 + SO + fk, 6) + 0.25));
    }
    return mare;
}

float RockH() { return clamp(0.011 * 2500.0 / max(u_rkm, 900.0), 0.0035, 0.012); }     // размах рельефа: на лёгких телах горы выше
vec4 HeightRock(vec3 q) {
    float h; Patches(q, 0, 0.0, h);
    // крупные бассейны свои, поверх - россыпь свежих кратеров
    vec2 cr = Craters(q, 0.10 + 0.22 * u_gen0.z, 6);
    float big = Fbm(Warp(q * 1.6 + SO, 0.5), 4);
    return vec4((h + 0.35 * big) * RockH() + cr.x * 0.30, MareMask(q), 0.0, cr.y);
}
vec4 HeightDesert(vec3 q) {
    float h; Patches(q, 1, 0.0, h);
    vec2 cr = Craters(q + 5.0, 0.05 + 0.18 * u_gen0.z, 5);
    float big = Fbm(Warp(q * 1.4 + SO, 0.6), 5);
    return vec4((h * 1.3 + 0.5 * big) * RockH() + cr.x * 0.16, smoothstep(-0.2, 0.25, big), 0.0, cr.y);
}

float IceLines(vec3 q) {
    float lin = 0.0;
    for (int k = 0; k < 14; k++) {
        float fk = float(k);
        vec3 ax = normalize(vec3(SU(50.0 + fk), SU(60.0 + fk), SU(70.0 + fk)) * 2.0 - 1.0);
        vec3 qw = q + 0.05 * vec3(Noise(q * 1.3 + fk), Noise(q * 1.3 + fk + 4.0), Noise(q * 1.3 + fk + 8.0));
        float d = abs(dot(qw, ax));
        float w = 0.002 + 0.003 * SU(80.0 + fk);
        // двойной гребень с бороздой посередине
        float line = exp(-d * d / (w * w)) * (1.0 - 0.6 * exp(-d * d / (0.1 * w * w)));
        line *= smoothstep(-0.2, 0.3, Noise(q * 0.9 + fk * 3.7));
        lin = max(lin, line);
    }
    return lin;
}
vec4 HeightIce(vec3 q) {
    int fam = IceFam();
    float h; vec3 a = Patches(q, fam, 0.0, h);
    float L = dot(a, vec3(0.3333));
    vec2 cr = Craters(q, fam == 2 ? 0.02 : 0.06 + 0.12 * u_gen0.z, 6);
    float lin = fam == 2 ? IceLines(q) : 0.0;
    // у Европы тёмные линии - двойные хребты, у остальных светлое - ледяные обрывы
    float tx = clamp(L - 1.0, -0.6, 0.6) * (fam == 2 ? -0.05 : 0.03);
    return vec4((h + tx) * RockH() * 0.8 + cr.x * 0.20, L, lin * 0.35, cr.y);
}

vec3 LavaPlates(vec3 q, float sc) {
    vec3 p = Warp(q * sc + SO + 40.0, 0.35);
    return Worley(p);
}
float LavaVents(vec3 q, out float flowM, out float pit) {
    float hot = 0.0; flowM = 0.0; pit = 0.0;
    int nv = 5 + int(SU(170.0) * 6.0);
    for (int k = 0; k < 11; k++) {
        if (k >= nv) break;
        float fk = float(k);
        vec3 dir = normalize(vec3(SU(160.0 + fk), SU(161.0 + fk), SU(162.0 + fk)) - 0.5);
        float a = acos(clamp(dot(q, dir), -1.0, 1.0));
        float rr = 0.012 + 0.035 * pow(SU(163.0 + fk), 2.0);
        // край чаши неровный
        float ang = a / rr + 0.35 * Noise(q * 40.0 + fk * 7.0 + SO);
        pit = max(pit, smoothstep(1.0, 0.75, ang));
        hot = max(hot, exp(-pow((ang - 0.95) / 0.12, 2.0)) * (0.5 + 0.5 * Noise(q * 90.0 + fk)));
        // поток: лента вниз по склону в одну сторону, рваная, остывает к концу
        vec3 fdir = normalize(cross(dir, normalize(vec3(SU(164.0 + fk), SU(165.0 + fk), SU(166.0 + fk)) - 0.5)));
        vec3 dv = q - dir;
        float along = dot(dv, fdir) / rr, side = length(dv - fdir * dot(dv, fdir)) / rr;
        float len = 3.0 + 6.0 * SU(167.0 + fk);
        side += 0.8 * Noise(q * 60.0 + fk * 3.0 + SO) * (along / len);
        float fl = step(0.0, along) * smoothstep(len, len * 0.5, along) * smoothstep(0.35 + 0.08 * along, 0.0, abs(side));
        flowM = max(flowM, fl * smoothstep(len, 0.0, along));
    }
    return hot;
}
// Мир лавы. Горячий (у самой звезды) - кора с морями расплава в низинах; холодный - спутник,
// разогретый приливами, как Ио: сера, наплывы и отдельные кальдеры.
bool IoLike() { return u_teq < 400.0; }
vec4 HeightLava(vec3 q) {
    float h; vec3 a = Patches(q, IoLike() ? 6 : 0, 0.0, h);
    float big = Fbm(Warp(q * 1.5 + SO, 0.7), 5), age = clamp(0.5 + 0.9 * Fbm(Warp(q * 2.3 + SO + 60.0, 0.8), 6), 0.0, 1.0);
    if (IoLike()) {
        // кальдеры: тёмные провалы с горячим пятном у стенки
        float melt = 0.0, pit = 0.0;
        for (int k = 0; k < 40; k++) {
            vec3 d = normalize(H3(vec3(u_seed, float(k), 501.0)) - 0.5); float r = mix(0.006, 0.026, pow(H3(vec3(u_seed, float(k), 502.0)).x, 3.0));
            float x = length(q - d); if (x > 3.0 * r) continue;
            x = x / r + 0.9 * Fbm(q * 60.0 + SO, 4);
            pit = max(pit, smoothstep(1.05, 0.85, x));
            if (H3(vec3(u_seed, float(k), 503.0)).y < 0.45) melt = max(melt, smoothstep(0.75, 0.45, x) * smoothstep(-0.05, 0.25, Fbm(q * 150.0 + SO, 4) + 0.1) * 0.9);
        }
        float L = dot(a, vec3(0.3333));
        return vec4((0.05 * (L - 1.0) + 0.3 * big - 0.12 * pit) * RockH(), age, pit, melt);
    }
    float hot = clamp((u_teq - 400.0) / 1500.0, 0.0, 1.0);
    // Где кора тоньше: тепло поднимается из недр широкими пятнами. Между ними кора толстая и тёмная
    vec3 w0 = Warp(q * 1.25 + SO + 11.0, 0.9);
    float heat = 0.5 + 1.25 * Fbm(w0, 5) + 0.10 * Fbm(q * 14.0 + SO, 4) + 0.30 * (hot - 0.4);
    float lake = smoothstep(0.70, 0.78, heat + 0.10 * Fbm(Warp(q * 9.0 + SO + 5.0, 0.8), 6));
    // плиты коры трёх размеров, раскалённые швы между ними
    float melt = 0.0, rim = 0.0;
    for (int k = 0; k < 3; k++) {
        float f = k == 0 ? 4.0 : (k == 1 ? 10.5 : 27.0);
        vec3 c3 = Worley(Warp(q * f + SO + 40.0 + float(k) * 9.0, 0.55));
        float d = c3.y - c3.x + 0.05 * Fbm(q * f * 5.0 + SO, 4);
        // шов то расходится, то закрыт застывшей пробкой
        float open_ = smoothstep(0.34 + 0.10 * float(k), 0.92, heat + 0.55 * Fbm(q * f * 0.8 + SO + 70.0 + float(k), 4));
        float wd = (k == 0 ? 0.040 : (k == 1 ? 0.050 : 0.065)) * (0.35 + 1.3 * open_);
        melt = max(melt, exp(-max(d, 0.0) / wd) * open_ * (k == 0 ? 0.92 : (k == 1 ? 0.74 : 0.55)));
        rim += exp(-max(d, 0.0) / 0.16) * (k == 0 ? 0.5 : 0.25);
    }
    // озёра: расплав в круговороте, на нём тонкие тёмные плоты, у берега ярче
    vec3 fl = Warp(Warp(q * 7.0 + SO + 90.0, 0.9), 0.5), rf = Worley(Warp(q * 19.0 + SO + 15.0, 0.9));
    float sw = 0.5 + 0.9 * Fbm(fl, 6), raft = smoothstep(0.10, 0.24, rf.y - rf.x) * smoothstep(0.35, 0.60, rf.z + 0.5 * Fbm(q * 5.0 + SO, 4));
    float lava = clamp(0.40 + 0.42 * sw, 0.0, 1.0) * (1.0 - 0.72 * raft) + 0.25 * exp(-pow((heat - 0.74) / 0.05, 2.0));
    melt = clamp(max(melt, lake * lava), 0.0, 1.0);
    vec2 cr = Craters(q, 0.02, 4);
    float hh = 0.55 * h + 0.6 * big + 0.35 * rim + 0.10 * Fbm(q * 40.0 + SO, 5);
    return vec4(mix(hh * RockH() + cr.x * 0.08, -0.35 * RockH(), lake), clamp(age + 0.35 * rim - 0.2, 0.0, 1.0), lake, melt);
}

// ---------- газовые гиганты ----------
// Полосы по широте с встречными ветрами: облака вытянуты вдоль долготы, на границах
// полос - волны и завитки. Вихри закручивают всё вокруг себя (поворот точки перед
// выборкой полос), поэтому полосы огибают их, как на снимках «Юноны» и «Кассини».
// профиль полос по широте: шум (полосы разной ширины), а не синус
float GasBand(float L, float nb) {
    float bv = 0.0;
    for (int k = 0; k < 3; k++) {
        float fk = float(k);
        bv += Noise(vec3(L * nb * (0.55 + 0.6 * fk), SU(2.0 + fk) * 40.0, fk * 7.0)) * (0.75 / (1.0 + 1.3 * fk));
    }
    return bv + 0.3 * sin(L * nb * 0.9 + SU(9.0) * 6.28);
}

vec4 HeightGas(vec3 q) {
    bool icy = u_look == L_ICEGIANT || u_look == L_SUBNEP;
    float storm = 0.0;
    // вихри: первый крупный, остальные мельче; по широтам - чередуются
    int ns = icy ? 3 : 9;
    for (int k = 0; k < 12; k++) {
        if (k >= ns) break;
        float fk = float(k);
        float sl = (SU(10.0 + fk) - 0.5) * 1.5;
        float so = SU(20.0 + fk) * 2.0 * PI;
        float sz = k == 0 ? mix(0.07, 0.13, SU(30.0)) : mix(0.015, 0.05, SU(30.0 + fk));
        vec3 cc = vec3(cos(sl) * cos(so), sin(sl), -cos(sl) * sin(so));
        float d = acos(clamp(dot(q, cc), -1.0, 1.0));
        // овальные: вытянуты по долготе
        vec3 east = normalize(cross(vec3(0, 1, 0), cc));
        vec3 north = cross(cc, east);
        vec3 dv = q - cc;
        vec2 l = vec2(dot(dv, east) / 1.7, dot(dv, north)) / sz;
        float r = length(l);
        float sw = (sl > 0.0 ? 1.0 : -1.0) * (k == 0 ? -1.0 : 1.0) * 2.6 * exp(-r * r * 0.6);
        // поворот вокруг центра вихря
        q = normalize(q * cos(sw) + cross(cc, q) * sin(sw) + cc * dot(cc, q) * (1.0 - cos(sw)));
        float m = smoothstep(1.0, 0.7, r);
        storm = max(storm, k == 0 ? m : m * 0.6);
    }
    float lat = asin(clamp(q.y, -1.0, 1.0));
    float lon = atan(-q.z, q.x);
    float nb = mix(6.0, 12.0, SU(1.0)) * (icy ? 0.6 : 1.0);
    // Течение: точку несёт поле скоростей, вытянутое вдоль параллелей. На границах полос
    // ветры встречные (сдвиг) - там снос сильнее, и край полосы рвётся в завитки и
    // перья, а середина полосы остаётся спокойной, как на снимках Юпитера.
    vec2 P = vec2(lon, lat);
    float turb = 0.0;
    for (int k = 0; k < 6; k++) {
        float fk = float(k);
        float f = 1.7 * pow(2.0, fk);
        float cy = cos(P.y);
        vec3 sp = vec3(cy * cos(P.x) * f, P.y * f * 3.5, cy * sin(P.x) * f) + SO + fk * 7.3;
        float edge = 1.0 - smoothstep(0.0, 0.3, abs(GasBand(P.y, nb)));
        float amp = (icy ? 0.45 : 1.0) * 0.05 / pow(f, 0.65) * (0.3 + 1.6 * edge);
        float n1 = Noise(sp), n2 = Noise(sp + vec3(31.0, 17.0, 5.0));
        P.y += amp * n1;
        P.x += amp * 4.0 * n2 / max(cy, 0.2);
        turb += edge * abs(n1) / (1.0 + fk);
    }
    float bv = GasBand(P.y, nb);
    // полосы - ровные плато с резким краем
    float v = bv / (0.16 + abs(bv));
    // внутри полос - длинные прожилки по ветру
    float cy = cos(P.y);
    float streak = Fbm(vec3(cy * cos(P.x) * 3.0, P.y * 70.0, cy * sin(P.x) * 3.0) + SO + 3.0, 6);
    v += (icy ? 0.18 : 0.38) * streak;
    // номер полосы для оттенка: у каждой своя примесь
    float id = Noise(vec3(P.y * nb * 0.7, 5.0, 3.0) + SO);
    // полюса: россыпь циклонов
    float pol = smoothstep(0.78, 0.95, abs(q.y));
    vec3 wc = Worley(q * 16.0 + SO);
    float cyc = smoothstep(0.4, 0.1, wc.x) * pol;
    // y: целая часть - сила вихрей x100, дробная - оттенок полосы
    return vec4(v, floor(clamp(turb, 0.0, 1.0) * 100.0) + clamp(id * 0.5 + 0.5, 0.0, 0.99), storm, pol + cyc * 0.5);
}

// ---------- проход 0 ----------
vec3 DirOf(vec2 frag) {
    vec2 uv = frag / u_size;
    float lon = (uv.x - 0.5) * 2.0 * PI;
    float lat = (0.5 - uv.y) * PI;
    // как PlanetUV в Bodies.glsl: e1 = +x, ось = +y, e2 = ось x e1 = -z
    return vec3(cos(lat) * cos(lon), sin(lat), -cos(lat) * sin(lon));
}

vec4 Pass0(vec3 q) {
    if (u_look == L_GAS || u_look == L_ICEGIANT || u_look == L_SUBNEP) return HeightGas(q);
    if (u_look == L_ROCK) return HeightRock(q);
    if (u_look == L_DESERT) return HeightDesert(q);
    if (u_look == L_ICE) return HeightIce(q);
    if (u_look == L_LAVA) return HeightLava(q);
    // земного типа: терра, океаны, глаз, снежок, под облаками
    float cont, belt;
    float h = TerraH(q, cont, belt);
    float cr = 1.0;
    if (u_gen0.z > 0.05) {
        vec2 c = Craters(q, u_gen0.z * 0.5, 6);
        h += c.x / max(Relief(), 1e-5) * smoothstep(-0.05, 0.05, h) * 0.6;
        cr = c.y;
    }
    return vec4(h * Relief(), cont, belt, cr);
}

// ---------- цвет ----------
vec3 ToSrgb(vec3 c) { c = clamp(c, 0.0, 1.0); return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }

// «Клубы»: 1 - |шум| даёт округлые вспухания, как верх кучевых облаков
float Billow(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < 8; k++) { if (k >= oct) break; s += a * (1.0 - abs(Noise(p))); p = ROT * p * 2.11 + 3.1; a *= 0.5; }
    return s;
}

// Облака. С орбиты это плотные белые массы с резким краем и тёмными просветами:
// фронты тянутся длинными дугами от циклонов, у экватора - пояс грозовых скоплений,
// в субтропиках ясно, над холодным океаном - поля мелких ячеек. Края рваные, но не
// волокнистые: волокна бывают только у перистых, и их немного.
// порог снимка облаков Земли, при котором облака закрывают долю fc неба
float CloudT(float fc) {
    return fc > 0.631 ? mix(0.1, 0.05, (fc - 0.631) / 0.119)
         : fc > 0.536 ? mix(0.15, 0.1, (fc - 0.536) / 0.095)
         : fc > 0.455 ? mix(0.2, 0.15, (fc - 0.455) / 0.081)
         : fc > 0.325 ? mix(0.3, 0.2, (fc - 0.325) / 0.13)
         : fc > 0.22 ? mix(0.4, 0.3, (fc - 0.22) / 0.105)
         : mix(0.5, 0.4, clamp((fc - 0.139) / 0.081, 0.0, 1.0));
}

float Clouds(vec3 q, float cover, float sub) {
    if (sub > -1.5) {
        // глаз (приливный захват): тот же снимок, но облака сгущаются к подсолнечной
        // точке - там поднимается влажный воздух, у терминатора ясно
        // и закручиваются в один огромный вихрь
        float tw = 2.6 * exp(-(1.0 - sub) * 3.0) * (SU(224.0) < 0.5 ? -1.0 : 1.0);
        vec3 qv = RotX(tw) * q;
        vec3 qe = RotX(0.9 + 4.0 * SU(225.0)) * (RotY(SU(223.0) * 2.0 * PI) * qv);
        qe = normalize(qe + 0.05 * vec3(Noise(q * 4.0 + SO), Noise(q * 4.0 + SO + 3.0), Noise(q * 4.0 + SO + 6.0)));
        float c = textureLod(u_earth, vec3(UVof(qe), 0.0), 1.5).a;
        float fc = clamp(mix(0.06, 0.58, smoothstep(0.25, 0.95, sub)) + (cover - 0.5) * 0.25, 0.12, 0.62);
        float t = CloudT(fc);
        return pow(clamp((c - t) / max(1.0 - t, 0.05) * 1.25, 0.0, 1.0), 0.8);
    }
    if (sub < -1.5) {
        // снимок облаков Земли: повёрнут по долготе и, может быть, отражён (широтные
        // пояса и циклоны остаются на своих широтах)
        mat3 R1 = RotY(SU(220.0) * 2.0 * PI);
        vec3 q1 = R1 * vec3(q.x, SU(221.0) < 0.5 ? q.y : -q.y, q.z);
        // своя погода: снимок сильно гнём крупным шумом и закручиваем в нескольких вихрях
        q1 = normalize(q1 + 0.16 * vec3(Noise(q * 2.3 + SO + 2.0), 0.6 * Noise(q * 2.3 + SO + 9.0), Noise(q * 2.3 + SO + 5.0))
                          + 0.035 * vec3(Noise(q * 9.0 + SO + 1.0), Noise(q * 9.0 + SO + 4.0), Noise(q * 9.0 + SO + 7.0)));
        for (int k = 0; k < 5; k++) {
            float fk = float(k), hs = SU(230.0 + fk) < 0.5 ? -1.0 : 1.0, cl = (0.35 + 0.6 * SU(235.0 + fk)) * hs, cn = 6.2831853 * SU(240.0 + fk);
            vec3 cc = vec3(cos(cl) * cos(cn), sin(cl), -cos(cl) * sin(cn));
            float r = 0.05 + 0.13 * SU(245.0 + fk), dd = acos(clamp(dot(q1, cc), -1.0, 1.0)), a = hs * 2.6 * exp(-dd / r);
            q1 = normalize(q1 * cos(a) + cross(cc, q1) * sin(a) + cc * dot(cc, q1) * (1.0 - cos(a)));
        }
        float c = textureLod(u_earth, vec3(UVof(q1), 0.0), 1.5).a;
        // для пасмурных - второй снимок поверх (другой поворот)
        if (cover > 0.7) {
            vec3 q2 = RotY(SU(222.0) * 2.0 * PI) * vec3(q.x, -q1.y, q.z);
            c = max(c, textureLod(u_earth, vec3(UVof(q2), 0.0), 1.5).a * smoothstep(0.7, 1.0, cover));
        }
        // нужная доля неба под облаками -> порог по распределению снимка
        float fc = mix(0.18, 0.78, clamp(cover, 0.0, 1.0));
        float t = CloudT(fc);
        // от кисеи до плотных масс - плавно, как на снимке, а не по резкой границе
        t *= 0.55;
        float a = clamp((c - t) / max(1.0 - t, 0.05) * 1.1, 0.0, 1.0);
        return pow(a, 1.45) * 0.96;
    }
    vec3 qc = q;
    // циклоны: закручиваем точку вокруг центра, сильнее у середины - получаются
    // спиральные рукава с «глазом»
    int nc = 2 + int(SU(99.0) * 3.99);
    for (int k = 0; k < 5; k++) {
        if (k >= nc) break;
        float fk = float(k);
        float hs = SU(110.0 + fk) < 0.5 ? -1.0 : 1.0;
        float cl = (0.3 + 0.65 * SU(100.0 + fk)) * hs;
        float clon = 2.0 * PI * SU(120.0 + fk);
        vec3 cc = vec3(cos(cl) * cos(clon), sin(cl), -cos(cl) * sin(clon));
        float r = 0.04 + 0.08 * SU(130.0 + fk);
        float dd = acos(clamp(dot(qc, cc), -1.0, 1.0));
        float a = hs * 5.0 * exp(-dd / r) * smoothstep(4.0 * r, 0.0, dd);
        qc = normalize(qc * cos(a) + cross(cc, qc) * sin(a) + cc * dot(cc, qc) * (1.0 - cos(a)));
    }
    float lat = asin(clamp(qc.y, -1.0, 1.0));
    // крупная погода: двойное искажение (поле течения), чуть вытянуто по ветру
    vec3 p = vec3(qc.x, qc.y * 1.5, qc.z) * 1.25 + SO + 40.0;
    vec3 w = vec3(Fbm(p, 4), Fbm(p + vec3(5.2, 1.3, 2.8), 4), Fbm(p + vec3(1.7, 9.2, 4.4), 4));
    vec3 w2 = vec3(Fbm(p + 1.4 * w + vec3(1.7, 3.1, 0.2), 4), Fbm(p + 1.4 * w + vec3(8.3, 2.8, 6.1), 4), Fbm(p + 1.4 * w + vec3(4.1, 0.6, 9.0), 4));
    float big = Fbm(p + 1.5 * w2, 6);
    // климат по широте: экваториальный пояс, ясные субтропики, пояса штормов
    float zones = 0.2 * exp(-pow(lat / 0.1, 2.0)) - 0.24 * exp(-pow((abs(lat) - 0.4) / 0.13, 2.0))
                + 0.14 * exp(-pow((abs(lat) - 0.9) / 0.2, 2.0)) - 0.1 * smoothstep(1.25, 1.5, abs(lat));
    if (sub > -1.5) zones = 0.5 * (sub - 0.25);   // глаз: облака над подсолнечной точкой
    float cov = 1.15 * big + zones + (cover - 0.5) * 0.75 - 0.05;
    // средний масштаб: клубы, несутся тем же течением
    vec3 pm = vec3(qc.x, qc.y * 1.3, qc.z) * 6.0 + 1.6 * w2 + SO;
    float bil = Billow(pm, 6) - 0.62;
    // фронты: длинные гребни вдоль течения
    float front = Ridged(vec3(qc.x, qc.y * 2.2, qc.z) * 2.4 + 1.2 * w2 + SO + 17.0, 4);
    // мелкая эрозия края
    float fine = Fbm(qc * 38.0 + 2.5 * w2 + SO, 5);
    // край изрезан мелко: эрозия сильнее всего у границы массива, в середине слабее
    float edgeZ = 1.0 - smoothstep(0.0, 0.25, abs(cov + 0.3 * bil - 0.1));
    float fine2 = Billow(qc * 90.0 + 4.0 * w2 + SO + 5.0, 4) - 0.62;
    float d = cov + 0.3 * bil + 0.16 * (front * front - 0.25) + (0.07 + 0.1 * edgeZ) * fine + 0.12 * edgeZ * fine2;
    // ячейки над океаном в ясных зонах (открытые ячейки слоисто-кучевых)
    vec3 wc = Worley(qc * 70.0 + 3.0 * w + SO);
    float cells = smoothstep(0.75, 0.35, wc.x) * (0.75 + 0.25 * Noise(qc * 160.0 + SO));
    float cellZone = smoothstep(-0.22, -0.1, cov) * smoothstep(0.06, -0.06, cov) * smoothstep(0.3, 0.7, abs(lat)) * smoothstep(1.3, 1.0, abs(lat));
    // край мягкий: от кисеи до плотного массива - широкий переход
    float a = smoothstep(-0.06, 0.42, d);
    a *= a * (1.6 - 0.6 * a);
    a = max(a, smoothstep(0.3, 0.7, cells) * cellZone * 0.45);
    // перистые: тонкая кисея по краю погодных систем
    float cir = smoothstep(0.55, 0.95, Fbm(vec3(qc.x * 6.0, qc.y * 22.0, qc.z * 6.0) + 0.8 * w2 + SO + 60.0, 5))
              * smoothstep(-0.12, 0.05, cov) * smoothstep(1.35, 1.1, abs(lat)) * 0.3;
    a = max(a, cir);
    // толстые массивы - почти непрозрачные, край - полупрозрачный
    // внутри тоже неоднородно: клубы плотнее, между ними тоньше
    a *= 0.62 + 0.38 * smoothstep(0.1, 0.55, d + 0.25 * bil);
    return clamp(a, 0.0, 1.0);
}

// растительность: зелёная, а у красных карликов - тёмно-бордовая или почти чёрная
vec3 Plant(float k) {
    float v = u_gen1.x;
    vec3 a = vec3(0.03, 0.065, 0.025), b = vec3(0.1, 0.12, 0.045);   // лес, трава
    if (v > 0.62 && v < 0.82) { a = vec3(0.09, 0.025, 0.03); b = vec3(0.2, 0.08, 0.06); }
    else if (v >= 0.82 && v < 0.92) { a = vec3(0.12, 0.085, 0.02); b = vec3(0.26, 0.2, 0.06); }
    else if (v >= 0.92) { a = vec3(0.02, 0.025, 0.03); b = vec3(0.06, 0.07, 0.06); }
    return mix(a, b, k);
}

vec4 ColorTerra(vec3 q, vec4 H, float slope, out float water) {
    float h = H.x, cont = H.y, belt = H.z;
    float hr = h / max(Relief(), 1e-6);
    float y = q.y;
    float lat = asin(clamp(y, -1.0, 1.0));
    bool eye = u_look == L_EYEBALL;
    // температура: от экватора к полюсам, выше - холоднее (6.5 К на км)
    float T;
    float sub = -2.0;
    if (eye) {
        // приливный захват: тепло только с дневной стороны, подсолнечная точка на +x
        float mu = q.x;
        sub = mu;
        // незамёрзшее пятно под звездой, вокруг - кольцо льдин, ночная сторона подо льдом
        T = 183.0 + 112.0 * pow(max(mu, 0.0), 0.50) + 0.30 * (u_teq - 270.0);
    } else T = u_teq + u_gen1.w * 100.0 + 14.0 - 78.0 * y * y;
    T -= 6.5 * max(h, 0.0) * u_rkm;
    // погода и течения: холодные и тёплые языки на тысячи км
    T += (eye ? 13.0 : 18.0) * Fbm(Warp(q * 2.6 + SO + 23.0, 0.6), 6) + 3.0 * Fbm(q * 8.0 + SO, 3);
    // влажность: экватор мокрый, у 25-30° - пояс пустынь, вглубь материков суше
    float moist = 0.5 + 0.5 * Fbm(Warp(q * 2.2 + SO + 11.0, 0.5), 6)
                + 0.3 * exp(-pow(lat / 0.2, 2.0)) - 0.35 * exp(-pow((abs(lat) - 0.47) / 0.12, 2.0))
                + 0.1 * exp(-pow((abs(lat) - 0.9) / 0.2, 2.0))
                - 0.4 * smoothstep(0.08, 0.6, cont) + 0.12 * smoothstep(0.2, 0.0, cont);
    if (eye) moist = 0.4 + 0.4 * Fbm(q * 2.5 + SO, 5) + 0.3 * smoothstep(0.2, 0.8, sub) - 0.4 * smoothstep(0.05, 0.4, cont);
    float life = u_gen1.z;
    vec3 alb;
    water = 0.0;
    bool frozenSea = u_look == L_SNOWBALL;
    // вода и суша считаются обе и смешиваются по высоте: иначе берег - ступеньки текселей
    vec3 albW = vec3(0.0), albL = vec3(0.0);
    float waterW = 0.0;
    {
        water = 1.0;
        float depth = -hr;
        // шельф бирюзовый и мутный у устьев, глубина - тёмно-синяя
        vec3 shelf = mix(vec3(0.035, 0.130, 0.165), vec3(0.060, 0.130, 0.120), smoothstep(0.2, 0.6, moist));
        vec3 deep = mix(vec3(0.010, 0.030, 0.070), vec3(0.011, 0.040, 0.062), SU(14.0));
        alb = mix(shelf, deep, smoothstep(0.0, 0.05, depth + 0.012 * Fbm(q * 30.0 + SO, 5)));
        // фитопланктон и взвесь - едва заметными разводами
        alb *= 0.92 + 0.16 * Fbm(Warp(q * 6.0 + SO, 0.9), 5);
        // морской лёд: кромка рваная (крупные языки и отдельные поля льдин), а не ровная полоса
        // крупные языки льда (течения) и мелкая рябь кромки
        float Ti = T + 12.0 * Fbm(Warp(q * 1.6 + SO + 51.0, 0.8), 5) + 6.0 * Fbm(q * 18.0 + SO, 4);
        vec3 fl = Worley(Warp(q * 20.0 + SO, 0.5));
        float floe = smoothstep(0.03, 0.09, fl.y - fl.x) * step(0.25, fl.z);
        float ice = smoothstep(270.0, 267.0, Ti) * mix(floe, 1.0, smoothstep(267.0, 262.0, Ti));
        if (frozenSea) ice = max(ice, 0.9);
        vec3 icec = mix(vec3(0.75, 0.82, 0.88), vec3(0.88, 0.9, 0.92), smoothstep(-0.2, 0.3, Fbm(q * 40.0 + SO, 5)));
        // трещины и торосы в паковом льду
        float crack = smoothstep(0.93, 0.99, Ridged(Warp(q * 14.0 + SO, 0.3), 5));
        icec = mix(icec, vec3(0.3, 0.42, 0.52), crack * 0.6);
        alb = mix(alb, icec, ice);
        water = 1.0 - ice;
        albW = alb; waterW = water;
    }
    {
        float rockK = smoothstep(0.35, 0.9, slope) + smoothstep(0.25, 0.7, belt * hr);
        // голые породы и пески разных оттенков по планете
        // минералы: охра, ржавчина, светлый песок, серый базальт - у каждой планеты свои
        vec3 sandA = mix(mix(vec3(0.5, 0.4, 0.27), vec3(0.47, 0.3, 0.19), SU(8.0)), vec3(0.42, 0.38, 0.34), step(0.85, SU(8.5)));
        vec3 sandB = mix(vec3(0.62, 0.55, 0.43), vec3(0.45, 0.33, 0.25), SU(9.0));
        vec3 desert = 0.72 * mix(Donor(q, 0), Donor(q, 1), smoothstep(-0.15, 0.15, Fbm(Warp(q * 1.6 + SO, 0.6), 7) + SU(8.0) - 0.5)) * mix(vec3(1.0), sandA / dot(sandA, vec3(0.333)), 0.25);
        vec3 rock = mix(vec3(0.2, 0.18, 0.16), vec3(0.24, 0.2, 0.17), SU(12.0)) * (0.8 + 0.4 * Fbm(q * 40.0 + SO, 4));
        vec3 tundra = Donor(q, 5), snow = vec3(0.84, 0.87, 0.91) * (0.75 + 0.25 * dot(Donor(q, 6), vec3(0.4)));
        vec3 savanna = Donor(q, 3);
        // цвет растений: у земных - сам снимок, у чужих - тот же снимок в другом тоне
        bool green = u_gen1.x <= 0.62;
        vec3 fA = Donor(q, 2), fB = Donor(q, 4);
        if (!green) { fA = Plant(0.0) * dot(fA, vec3(0.333)) / 0.045; fB = Plant(1.0) * dot(fB, vec3(0.333)) / 0.09; }
        alb = mix(desert, savanna, smoothstep(0.15, 0.5, moist) * life);
        alb = mix(alb, fB, smoothstep(0.35, 0.65, moist) * life * smoothstep(255.0, 268.0, T) * 0.9);
        alb = mix(alb, fA, smoothstep(0.55, 0.85, moist) * life * smoothstep(265.0, 285.0, T));
        // без жизни - камень и реголит вместо травы
        alb = mix(alb, mix(desert, rock, 0.5), (1.0 - life) * smoothstep(0.4, 0.7, moist) * 0.6);
        alb = mix(alb, tundra, smoothstep(274.0, 260.0, T) * (0.4 + 0.6 * life));
        alb = mix(alb, rock, rockK * 0.75);
        // снег: на холоде и на высоких склонах; на крутых - не держится
        float snowK = smoothstep(262.0, 250.0, T) * (1.0 - 0.6 * smoothstep(0.6, 1.2, slope));
        alb = mix(alb, snow, snowK);
        // русла и поймы тёмные, промоины - текстура
        alb *= H.w;
        // пятна пород и почв из настоящего альбедо (те же координаты, что у рельефа);
        // под растительностью слабее
        if (SRC < 7.5) alb *= mix(1.0, clamp(MapL(SrcWarp(q), SRC > 0.5 ? 1.0 : 0.0, 0.0), 0.45, 1.7), (0.55 - 0.3 * life) * (1.0 - snowK));
        // у самого берега в тепле - светлая полоса песка; со льдом и снегом - ничего
        float beach = (1.0 - smoothstep(0.0, 0.012, hr)) * (1.0 - snowK) * smoothstep(268.0, 280.0, T);
        alb = mix(alb, mix(alb, vec3(0.55, 0.5, 0.4), 0.5), beach * 0.6);
        albL = alb;
    }
    float wk = smoothstep(0.004, -0.004, hr);
    alb = mix(albL, albW, wk);
    water = waterW * wk;
    bool titan = u_look == L_HAZY && u_gen1.y < 0.5;
    if (u_look == L_HAZY && !titan) {
        // под облаками - тёмный базальт и следы лав
        alb = mix(vec3(0.12, 0.1, 0.09), vec3(0.2, 0.15, 0.11), smoothstep(-0.2, 0.3, Fbm(q * 6.0 + SO, 7)));
        water = 0.0;
    }
    if (titan) {
        // как Титан: рыжие нагорья из органики, тёмные поля дюн у экватора, озёра и
        // моря жидкого метана - почти чёрные и гладкие
        float f = Fbm(Warp(q * 1.7 + SO, 0.8) * 1.6, 9);
        alb = mix(vec3(0.3, 0.2, 0.1), vec3(0.62, 0.44, 0.22), smoothstep(-0.15, 0.3, f));
        float dunes = smoothstep(0.5, 0.0, abs(q.y)) * (0.5 + 0.5 * sin(atan(q.z, q.x) * 140.0 + Noise(q * 9.0) * 5.0));
        alb = mix(alb, vec3(0.18, 0.12, 0.07), dunes * 0.45 * smoothstep(0.2, -0.1, f));
        if (h < 0.0) { alb = mix(vec3(0.02, 0.022, 0.026), vec3(0.08, 0.06, 0.04), smoothstep(-0.01, 0.0, hr)); water = 1.0; }
        // сквозь толстую дымку поверхность едва видна: Титан в видимом свете - ровный рыжий шар
        alb = mix(alb, vec3(0.32, 0.22, 0.12), 0.65);
    }
    float cl;
    if (u_look == L_HAZY && !titan) {
        // сплошная пелена с едва заметными «Y»-образными разводами
        float lat2 = asin(clamp(q.y, -1.0, 1.0));
        float v = Fbm(Warp(vec3(q.x * 2.0, lat2 * 3.0, q.z * 2.0) + SO, 1.0), 8);
        // тёмный «Y»: облака у экватора убегают вперёд быстрее, чем у полюсов,
        // поэтому тёмные полосы изгибаются шевроном
        float lon2 = atan(-q.z, q.x);
        float chev = 0.5 + 0.5 * sin(lon2 * 1.0 + abs(lat2) * 2.6 + SU(320.0) * 6.28 + 0.6 * v);
        float zon = 0.5 + 0.5 * sin(lat2 * 9.0 + 1.2 * v);
        cl = 0.8 + 0.12 * smoothstep(-0.4, 0.4, v) + 0.05 * zon - 0.1 * chev * chev * smoothstep(1.2, 0.2, abs(lat2));
    } else cl = Clouds(q, titan ? 0.15 : u_gen1.y, sub) * (titan ? 0.6 : 1.0);
    return vec4(alb, cl);
}

vec4 ColorRock(vec3 q, vec4 H) {
    // реголит: серая Луна, бурый Меркурий, угольные и красноватые примитивные тела, светлые силикаты
    float k = SU(208.0), h; vec3 a = Patches(q, 0, 0.0, h);
    vec3 tint = k < 0.30 ? vec3(0.150, 0.140, 0.128) : (k < 0.55 ? vec3(0.165, 0.138, 0.112) : (k < 0.72 ? vec3(0.088, 0.078, 0.070) : (k < 0.86 ? vec3(0.175, 0.125, 0.088) : vec3(0.27, 0.255, 0.235))));
    float L = dot(a, vec3(0.3, 0.55, 0.15));
    vec3 alb = tint * mix(vec3(L), a, 0.55);
    // свои лавовые моря: тёмные, чуть синее или рыжее, берега по рельефу
    float mare = H.y * smoothstep(0.35, -0.25, H.x / RockH());
    alb = mix(alb, tint * mix(0.42, 0.62, SU(4.0)) * mix(vec3(0.92, 0.97, 1.06), vec3(1.05, 0.97, 0.90), SU(5.0)) * mix(1.0, L, 0.5), mare * 0.85);
    // состав коры: слабые пятна на тысячи км
    float m = Fbm(Warp(q * 1.8 + SO + 30.0, 0.7), 6);
    alb *= 1.0 + m * vec3(0.34, 0.24, 0.12);
    alb *= mix(1.0, H.w, 0.85);
    return vec4(alb, 0.0);
}

vec4 ColorDesert(vec3 q, vec4 H) {
    float hue = u_gen1.x, h; vec3 a = Patches(q, 1, 0.0, h);
    float L = clamp(dot(a, vec3(0.3, 0.55, 0.15)), 0.25, 2.2);
    vec3 dust = hue < 0.35 ? vec3(0.43, 0.245, 0.135) : (hue < 0.6 ? vec3(0.44, 0.31, 0.19) : (hue < 0.8 ? vec3(0.47, 0.385, 0.27) : vec3(0.36, 0.33, 0.29)));
    vec3 basalt = mix(vec3(0.085, 0.066, 0.056), vec3(0.115, 0.082, 0.058), SU(4.0));
    // тёмный базальтовый песок лежит в низинах и за кратерами, светлая пыль - на плато
    float reg = Fbm(Warp(q * 1.7 + SO + 12.0, 0.8), 7);
    float t = clamp(smoothstep(0.45, 1.25, L) + 0.9 * reg + 0.15 * H.y, 0.0, 1.0);
    vec3 alb = mix(basalt * (0.7 + 0.45 * L), dust * (0.60 + 0.42 * L), t);
    // светлые осадочные породы и налёты солей пятнами
    float sed = smoothstep(0.30, 0.55, Fbm(Warp(q * 4.0 + SO + 80.0, 0.6), 7));
    alb = mix(alb, vec3(0.50, 0.42, 0.32) * (0.75 + 0.25 * L), sed * 0.45);
    alb *= mix(1.0, H.w, 0.5);
    // полярные шапки: у края - уступы и тёмные борозды слоистых отложений
    float cap = clamp((255.0 - u_teq) / 150.0, 0.0, 0.8) * (0.35 + 0.65 * u_gen0.w);
    float lat = abs(q.y) + 0.030 * Fbm(q * 5.0 + SO, 6) + 0.012 * clamp(H.x / RockH(), -1.0, 1.0);
    float c0 = 1.0 - cap * 0.17;
    float capm = smoothstep(c0 - 0.004, c0 + 0.006, lat);
    float tr = smoothstep(0.30, 0.55, Noise(vec3(lat * 160.0 + 2.0 * Noise(q * 9.0), atan(q.z, q.x) * 1.5, 4.0)) + 0.25);
    alb = mix(alb, mix(vec3(0.80, 0.80, 0.79), vec3(0.42, 0.33, 0.26), tr * smoothstep(c0 + 0.03, c0, lat) * 0.6), capm);
    float dc = smoothstep(0.30, 0.70, Fbm(Warp(q * 3.0 + SO + 70.0, 0.9), 8)) * u_gen1.y;
    return vec4(alb, dc * 0.35);
}

vec4 ColorIce(vec3 q, vec4 H) {
    int fam = IceFam(); float h; vec3 a = Patches(q, fam, 0.0, h);
    float L = dot(a, vec3(0.3, 0.55, 0.15)), v = u_gen1.x;
    vec3 base = fam == 2 ? vec3(0.60, 0.56, 0.49) : (fam == 3 ? vec3(0.32, 0.285, 0.245) : (fam == 4 ? vec3(0.72, 0.735, 0.75) : vec3(0.52, 0.51, 0.50)));
    base *= mix(vec3(0.94, 0.99, 1.06), vec3(1.07, 0.99, 0.90), v);
    vec3 alb = base * mix(vec3(L), a, 0.8);
    // тёмное полушарие, как у Япета: пыль с соседних лун оседает на одну сторону
    if (fam > 3 && SU(411.0) < 0.35) {
        vec3 d = normalize(H3(vec3(u_seed, 3.0, 412.0)) - 0.5);
        float s_ = smoothstep(-0.05, 0.30, dot(q, d) + 0.35 * Fbm(Warp(q * 2.5 + SO, 0.6), 7) + 0.05 * clamp(H.x / RockH(), -1.0, 1.0));
        alb = mix(alb, vec3(0.075, 0.055, 0.042) * (0.6 + 0.5 * L), s_ * 0.92);
    }
    // бурые соли в трещинах
    alb = mix(alb, vec3(0.27, 0.155, 0.090), clamp(H.z, 0.0, 1.0) * 0.55);
    float st = Fbm(Warp(q * 2.0 + SO + 9.0, 0.8), 6);
    alb = mix(alb, alb * vec3(0.92, 0.74, 0.55), smoothstep(-0.05, 0.40, st) * (fam == 2 ? 0.75 : 0.30));
    alb *= mix(1.0, H.w, 0.5);
    return vec4(alb, 0.0);
}

vec4 ColorLava(vec3 q, vec4 H) {
    float h; vec3 a = Patches(q, IoLike() ? 6 : 0, 0.0, h);
    float L = dot(a, vec3(0.3, 0.55, 0.15));
    if (IoLike()) {
        // сера разной температуры: бледно-жёлтая, зеленоватая, у полюсов бурая; иней SO2 белый
        vec3 alb = mix(vec3(0.56, 0.45, 0.225), vec3(0.62, 0.56, 0.42), smoothstep(-0.2, 0.35, Fbm(Warp(q * 2.6 + SO + 8.0, 0.8), 6))) * mix(vec3(L), a, 0.28);
        // рыжая сера кольцом вокруг самых сильных выбросов
        for (int k = 0; k < 5; k++) { vec3 d_ = normalize(H3(vec3(u_seed, float(k), 501.0)) - 0.5); float x_ = length(q - d_) + 0.03 * Fbm(q * 9.0 + SO, 5); alb = mix(alb, vec3(0.50, 0.19, 0.065) * L, 0.62 * exp(-pow((x_ - 0.17) / 0.05, 2.0)) * step(0.35, H3(vec3(u_seed, float(k), 505.0)).x)); }
        alb = mix(alb, vec3(0.30, 0.175, 0.095) * L, smoothstep(0.55, 0.95, abs(q.y) + 0.25 * Fbm(q * 3.0 + SO, 6)) * 0.7);
        alb = mix(alb, vec3(0.70, 0.69, 0.64), smoothstep(0.62, 0.85, H.y) * 0.5);
        alb = mix(alb, vec3(0.045, 0.036, 0.030), H.z * 0.9);
        return vec4(alb, 0.0);
    }
    vec3 old = mix(vec3(0.105, 0.098, 0.096), vec3(0.128, 0.104, 0.088), SU(173.0)), fresh = vec3(0.026, 0.025, 0.027);
    vec3 alb = mix(fresh, old, smoothstep(0.25, 0.75, H.y)) * (0.45 + 0.6 * L);
    alb = mix(alb, fresh * 0.8, H.z * 0.85);
    return vec4(alb, 0.0);
}

// Полосы из снимка Юпитера или Сатурна: широта растянута или сжата (другое число
// полос), карта сдвинута по долготе и, может быть, отражена. Ln - яркость 0..1.
vec3 GasSrc(vec3 q, out float Ln) {
    float lat = asin(clamp(q.y, -1.0, 1.0)), lon = atan(-q.z, q.x);
    float k = mix(0.8, 1.35, SU(301.0));
    float ls = lat * k + 0.05 * sin(lat * 4.0 + SU(303.0) * 6.28);
    if (SU(302.0) < 0.5) ls = -ls;
    // выше ~75° у исходников узнаваемое (шестиугольник Сатурна) - туда не заходим
    ls = clamp(ls, -1.3, 1.3);
    bool jup = SU(305.0) < 0.6;
    // сдвиг по долготе плавно меняется с широтой, как при дифференциальном вращении:
    // пятна и овалы исходника растягиваются в завитки и не узнаются
    float shear = 1.3 * Noise(vec3(ls * 3.0, SU(306.0) * 50.0, 1.0)) + 0.5 * Noise(vec3(ls * 9.0, SU(307.0) * 50.0, 2.0));
    vec2 uv = vec2((lon + SU(304.0) * 2.0 * PI + shear) / (2.0 * PI) + 0.5, 0.5 - ls / PI);
    vec3 c = textureLod(u_maps, vec3(uv, jup ? 4.0 : 5.0), 0.0).rgb;
    float L = dot(c, vec3(0.3, 0.55, 0.15));
    Ln = jup ? smoothstep(0.2, 0.72, L) : smoothstep(0.36, 0.88, L);
    return c;
}

// Классы газовых гигантов по Сударскому: от температуры зависит, из чего облака.
vec4 ColorGas(vec3 q, vec4 H) {
    bool icy = u_look == L_ICEGIANT;
    bool sub = u_look == L_SUBNEP;
    float v = H.x, storm = H.z, pol = H.w;
    float turb = floor(H.y) / 100.0, id = fract(H.y) * 2.0 - 1.0;
    float lat = asin(clamp(q.y, -1.0, 1.0));
    float hv = u_gen1.x;
    vec3 alb;
    if (icy || sub) {
        // метан съедает красный: от бледно-бирюзового до лазурного; горячие - серо-зелёные
        vec3 base = mix(vec3(0.5, 0.76, 0.82), vec3(0.2, 0.4, 0.82), hv);
        if (sub) {
            // мини-нептуны: дымка своего цвета - голубая, бирюзовая, лавандовая, персиковая
            float k = SU(151.0);
            base = k < 0.3 ? vec3(0.45, 0.62, 0.85) : (k < 0.55 ? vec3(0.42, 0.72, 0.7) : (k < 0.78 ? vec3(0.62, 0.55, 0.85) : vec3(0.85, 0.66, 0.52)));
            base = mix(base, vec3(0.62, 0.68, 0.74), 0.35);
        }
        if (u_teq > 400.0) base = mix(base, vec3(0.55, 0.55, 0.5), 0.45);
        // полосы: тёмные пояса и светлые зоны; у каждой полосы свой оттенок
        // полосы из снимка, но очень мягко: метановая дымка их почти скрывает
        float Ln; GasSrc(q, Ln);
        alb = base * (0.8 + 0.32 * Ln);
        // яркие перистые облака метанового льда на своих широтах
        float cb = 0.0;
        for (int k = 0; k < 4; k++) {
            float fk = float(k);
            float bl = (SU(140.0 + fk) - 0.5) * 1.6;
            float strip = exp(-pow((lat - bl) / 0.05, 2.0));
            cb += strip * smoothstep(0.15, 0.6, Fbm(vec3(q.x * 1.5, lat * 60.0, q.z * 1.5) + SO + fk * 9.0, 7));
        }
        alb = mix(alb, vec3(0.93, 0.96, 0.97), clamp(cb, 0.0, 1.0) * (sub ? 0.3 : 0.85));
        // тёмное пятно со светлой каймой
        alb = mix(alb, alb * vec3(0.45, 0.55, 0.85), smoothstep(0.2, 0.8, storm) * (sub ? 0.2 : 0.7));
        alb = mix(alb, alb * 1.08, pol * 0.3);
        return vec4(alb, 0.0);
    }
    vec3 zone, belt, deep, blue, spot;
    if (u_teq > 1400.0) {
        // класс V: облака из силикатов и железа, тёмно-серо-красный, ночью светится
        zone = vec3(0.32, 0.26, 0.24); belt = vec3(0.2, 0.14, 0.13); deep = vec3(0.12, 0.07, 0.07); blue = vec3(0.25, 0.2, 0.2); spot = vec3(0.4, 0.3, 0.26);
    } else if (u_teq > 900.0) {
        // класс IV: натрий и калий съедают свет - почти чёрный, бурый
        zone = vec3(0.12, 0.09, 0.09); belt = vec3(0.07, 0.05, 0.05); deep = vec3(0.04, 0.03, 0.03); blue = vec3(0.08, 0.07, 0.09); spot = vec3(0.16, 0.12, 0.1);
    } else if (u_teq > 350.0) {
        // класс III: облаков нет, рэлеевское рассеяние - синий (как HD 189733 b)
        zone = vec3(0.3, 0.42, 0.68); belt = vec3(0.22, 0.32, 0.58); deep = vec3(0.15, 0.22, 0.45); blue = vec3(0.36, 0.48, 0.72); spot = vec3(0.45, 0.55, 0.78);
    } else if (u_teq > 160.0) {
        // класс II: облака из водяного пара - белые, высокое альбедо
        zone = vec3(0.86, 0.87, 0.88); belt = vec3(0.68, 0.7, 0.74); deep = vec3(0.55, 0.57, 0.62); blue = vec3(0.6, 0.64, 0.72); spot = vec3(0.92, 0.92, 0.93);
    } else if (hv < 0.5) {
        // класс I, как Юпитер: кремовые зоны, рыже-бурые пояса
        zone = vec3(0.86, 0.8, 0.68); belt = vec3(0.62, 0.42, 0.29); deep = vec3(0.44, 0.29, 0.21); blue = vec3(0.45, 0.48, 0.52); spot = vec3(0.72, 0.38, 0.24);
    } else {
        // класс I, как Сатурн: приглушённый, масляно-жёлтый
        zone = vec3(0.85, 0.77, 0.57); belt = vec3(0.72, 0.6, 0.4); deep = vec3(0.6, 0.48, 0.33); blue = vec3(0.6, 0.6, 0.56); spot = vec3(0.88, 0.82, 0.66);
    }
    // необычная химия верхних облаков (серо-фиолетовые, бирюзовые с охрой, сиреневые с
    // белым) - пары оттенков для зон и поясов
    if (u_gen1.w > 0.55 && u_teq < 900.0) {
        int k = int(SU(150.0) * 5.99);
        vec3 zA, bA;
        if (k == 0) { zA = vec3(0.78, 0.7, 0.95); bA = vec3(0.45, 0.3, 0.72); }          // сиреневый
        else if (k == 1) { zA = vec3(0.72, 0.66, 0.5); bA = vec3(0.25, 0.55, 0.58); }     // охра и бирюза
        else if (k == 2) { zA = vec3(0.86, 0.9, 0.96); bA = vec3(0.45, 0.58, 0.85); }     // бело-голубой
        else if (k == 3) { zA = vec3(0.92, 0.78, 0.82); bA = vec3(0.68, 0.42, 0.55); }    // розоватый
        else if (k == 4) { zA = vec3(0.7, 0.86, 0.8); bA = vec3(0.35, 0.58, 0.5); }       // зеленоватый
        else { zA = vec3(0.95, 0.82, 0.55); bA = vec3(0.7, 0.42, 0.22); }                 // янтарный
        // половина от обычной палитры класса: чистые сиреневые и мятные выглядят ненастоящими
        zone = mix(zone, zA, 0.5); belt = mix(belt, bA, 0.5); deep = mix(deep, bA * 0.6, 0.5); blue = mix(blue, mix(zA, bA, 0.5) * 0.9, 0.5); spot = mix(spot, mix(zA, vec3(1.0), 0.4), 0.5);
    }
    // яркость снимка -> палитра класса: тёмное - глубина и пояса, светлое - зоны
    float Ln;
    vec3 src = GasSrc(q, Ln);
    alb = Ln < 0.5 ? mix(deep, belt, Ln * 2.0) : mix(belt, zone, Ln * 2.0 - 1.0);
    // рыжее в исходнике (пятна, пояса) -> цвет пятна, синеватые разрывы -> глубина
    float sm = max(dot(src, vec3(0.3333)), 1e-3);
    float red = clamp((src.r - src.b) / sm - 0.35, 0.0, 1.0);
    float blu = clamp((src.b - src.r) / sm + 0.05, 0.0, 1.0);
    alb = mix(alb, spot, red * 0.55);
    alb = mix(alb, blue, blu * 0.7);
    alb = mix(alb, alb * vec3(0.74, 0.76, 0.82), smoothstep(0.0, 1.0, pol) * 0.7);
    return vec4(alb, 0.0);
}

void main() {
    vec2 frag = gl_FragCoord.xy;
    SO = H3(vec3(u_seed, 7.0, 3.0)) * 160.0;
    // какой исходник и как повёрнут: Марс - только по долготе (шапки у полюсов),
    // Луна - как угодно
    mat3 F = SU(202.0) < 0.5 ? mat3(1.0) : mat3(1.0, 0.0, 0.0, 0.0, -1.0, 0.0, 0.0, 0.0, 1.0);
    if (u_look == L_DESERT) SRC = 1.0;
    else if (u_look == L_ROCK || u_look == L_ICE || u_look == L_LAVA) SRC = 0.0;
    // земным - только Марс: затопленная Луна даёт «сыр» из круглых озёр-кратеров
    // земным - рельеф самой Земли: берега, шельфы и хребты, вырезанные водой
    else SRC = 8.0;
    // Землю - всегда зеркально: иначе на чужой планете узнаётся Африка
    if (SRC > 7.5) RT = RotX(SU(203.0) * 2.0 * PI) * RotY(SU(201.0) * 2.0 * PI) * mat3(-1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0);
    else if (SRC > 0.5) RT = RotX((SU(203.0) - 0.5) * 0.5) * RotY(SU(201.0) * 2.0 * PI) * F;
    // Луну ещё и отражаем: видимую сторону иначе узнать слишком легко
    else RT = RotX(SU(203.0) * PI) * RotY(SU(201.0) * 2.0 * PI) * F;
    RT2 = RotX(SU(213.0) * PI) * RotY(SU(214.0) * 2.0 * PI);
    if (u_pass == 0) {
        o0 = Pass0(DirOf(frag));
        o1 = vec4(0.0);
        return;
    }
    // строка картинки сверху вниз: v = 0 - северный полюс
    ivec2 ip = ivec2(frag);
    int W = int(u_size.x), Hh = int(u_size.y);
    vec4 H = texelFetch(u_height, ip, 0);
    vec3 q = DirOf(frag);
    bool gas = u_look == L_GAS || u_look == L_ICEGIANT || u_look == L_SUBNEP;
    // наклоны по соседям: на восток - вдоль строки, на север - к строке 0 (как у карт:
    // первая строка - северный полюс)
    float dlon = 2.0 * PI / u_size.x, dlat = PI / u_size.y;
    float cl = max(cos(asin(clamp(q.y, -1.0, 1.0))), 0.03);
    int st = int(clamp(1.0 / cl, 1.0, 16.0));
    float hE = texelFetch(u_height, ivec2((ip.x + st) % W, ip.y), 0).x;
    float hW = texelFetch(u_height, ivec2((ip.x - st + W) % W, ip.y), 0).x;
    float hN = texelFetch(u_height, ivec2(ip.x, max(ip.y - 1, 0)), 0).x;
    float hS = texelFetch(u_height, ivec2(ip.x, min(ip.y + 1, Hh - 1)), 0).x;
    vec2 s = vec2((hE - hW) / (2.0 * float(st) * dlon * cl), (hN - hS) / (2.0 * dlat));
    if (gas) s = vec2(0.0);
    float slope = length(s) / max(Relief(), 1e-6) * 0.02;
    float water = 0.0;
    vec4 c;
    if (gas) c = ColorGas(q, H);
    else if (u_look == L_ROCK) c = ColorRock(q, H);
    else if (u_look == L_DESERT) c = ColorDesert(q, H);
    else if (u_look == L_ICE) c = ColorIce(q, H);
    else if (u_look == L_LAVA) c = ColorLava(q, H);
    else c = ColorTerra(q, H, slope, water);
    o0 = vec4(ToSrgb(c.rgb), c.a);
    // у воды поверхность ровная: наклон дна в нормаль не идёт
    vec2 se = s * (1.0 - water);
    // под толстой дымкой рельеф не виден
    if (u_look == L_HAZY) se *= 0.15;
    float a = u_look == L_LAVA ? H.w : water;
    // для теней нужна высота поверхности, а у морей это уровень жидкости или льда, не
    // дно: иначе у терминатора бассейн целиком «в тени» берега и море выходит чёрным
    bool seas = !gas && u_look != L_ROCK && u_look != L_DESERT && u_look != L_ICE && u_look != L_LAVA;
    float hTop = seas ? max(H.x, 0.0) : H.x;
    o1 = vec4(0.5 + 0.5 * se / (1.0 + abs(se)), clamp(0.5 + 0.5 * hTop / u_hScale, 0.0, 1.0), a);
}
