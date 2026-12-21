// Объёмные объекты дальнего космоса. Подставляется в BufferA на место //@deepsky.
// Галактики и туманности стоят в пространстве на конечном расстоянии: луч от камеры
// проходит сквозь облако газа, пыли и звёзд, свет копится с поглощением. Поэтому к
// ним можно подлететь, облететь, увидеть галактику ребром, а туманность - сбоку.
// Центры, размеры и оси считает Renderer (по тем же направлениям, что SkyObjects.h).

// g_volN, g_vol[16] (центр, радиус), g_volA[16] (ось, тип), g_volB[16] (зерно, параметры,
// яркость) объявлены в заголовке шейдера (Shader.cpp)

const int VT_SPIRAL = 0, VT_ELLIPT = 1, VT_HII = 2, VT_PN = 3, VT_SNR = 4, VT_DARK = 5, VT_QSO = 6, VT_PHOTO = 7;

// цвета линий излучения газа (как их видит глаз и цветная камера, без «палитры Хаббла»)
const vec3 C_HA = vec3(1.0, 0.2, 0.3);     // водород H-альфа и H-бета: розово-красный
const vec3 C_O3 = vec3(0.2, 0.85, 0.8);    // дважды ионизованный кислород: бирюзовый
const vec3 C_N2 = vec3(1.0, 0.12, 0.15);   // азот: густо-красный, у края планетарных
const vec3 C_SYN = vec3(0.55, 0.68, 1.0);  // синхротрон: голубовато-белый
const vec3 C_OLD = vec3(1.0, 0.78, 0.52);  // старые звёзды: жёлто-оранжевые
const vec3 C_YNG = vec3(0.6, 0.74, 1.0);   // молодые горячие звёзды: голубые

float VSq(float x) { return x * x; }
float VSq4(float x) { x *= x; return x * x; }

// тонкие детали только там, где их различит пиксель: дальние объекты дешевле и без ряби
int VolOct(float lod, int full) { return clamp(full - int(lod), 1, full); }

// цвет столбика: снимок в линейный свет, который после тонмаппинга вернётся к снимку
vec3 PhotoColumn(vec3 c0, float k) {
    if (max(c0.r, max(c0.g, c0.b)) < 1e-5) return vec3(0.0);
    vec3 disp = pow(c0, vec3(1.0 / 2.2)) * k * (g_skyExposure / 2.5);
    return InvTone(disp) / max(g_skyExposure, 1e-3);
}

// ---------------------------------------------------------------- спиральная галактика
// Рукава, скопления, розовые области и пыль - с настоящих снимков, выпрямленных до вида
// плашмя (g_diskTex, tools/make_galaxy_disks.py; в альфе - пыль). По толщине: молодой тонкий
// диск, пухлый балдж старых звёзд и ещё более тонкий слой пыли, он виден ребром полосой.
float gGalLod = 0.0, gGalCos = 1.0, gGalStep = 0.0;
vec3 gGalCross = vec3(0.0);   // где луч протыкает плоскость диска, z - вес этой точки
vec3 gBulge = vec3(0.0, 0.05, 0.7), gBulgeC = vec3(0.0);   // доля света, размер, сжатие; цвет ядра со снимка
void BulgeOf(int kind) {
    // M101, M51, NGC 1232, M83, NGC 1300, NGC 6744, Хога, две неправильные, M33, Андромеда
    const vec3 K[11] = vec3[11](vec3(0.75, 0.042, 0.75), vec3(0.85, 0.050, 0.75), vec3(0.8, 0.048, 0.75), vec3(0.8, 0.045, 0.7),
        vec3(0.85, 0.055, 0.65), vec3(0.9, 0.060, 0.7), vec3(0.42, 0.050, 0.95), vec3(0.0, 0.05, 0.7), vec3(0.0, 0.05, 0.7),
        vec3(0.45, 0.035, 0.7), vec3(1.0, 0.070, 0.68));
    gBulge = K[clamp(kind, 0, 10)];
    vec3 cc = textureLod(g_diskTex, vec3(0.5, 0.5, float(kind)), 6.5).rgb;
    gBulgeC = PhotoColumn(min(mix(vec3(dot(cc, vec3(0.3, 0.55, 0.15))), cc, kind == 6 ? 0.45 : 0.8), vec3(0.93)), 0.8);
}
// Галактики каталога (B.x > 100) сделаны из тех же дисков, но каждая закручена по-своему:
// угол рукавов, доля балджа, вытянутость, возраст звёзд. Всё гладко, снимок не рвётся.
vec4 gGV = vec4(0.5), gGV2 = vec4(0.5);
bool gGVar = false;
void GalVar(vec4 B) {
    gGVar = B.x > 100.0;
    vec3 a = Hash33(vec3(B.x * 0.173, 4.1, B.y + 2.0)), b = Hash33(vec3(B.y + 7.0, B.x * 0.391, 1.3));
    gGV = vec4(a, b.x); gGV2 = vec4(b.yz, fract(a.x * 17.0), fract(b.x * 23.0));
}
vec2 GalUV(vec2 xy, vec4 B) {
    int kind = int(B.y + 0.5);
    float an = B.x;
    if (gGVar) {
        float r = max(length(xy), 1e-4);
        an += (kind == 4 ? 0.35 : (kind > 8 ? 0.30 : 1.15)) * (gGV.x - 0.5) * log(r + 0.10);
        an += 0.10 * sin(2.0 * atan(xy.y, xy.x) + 6.28 * gGV.w) * smoothstep(0.1, 0.5, r);
        xy *= pow(r, (kind > 8 ? 0.3 : 1.0) * mix(-0.13, 0.16, gGV.y));
    }
    float cr = cos(an), sr = sin(an);
    vec2 q = vec2(cr * xy.x - sr * xy.y, sr * xy.x + cr * xy.y);
    if (gGVar) q.x *= 1.0 + 0.22 * gGV.z * smoothstep(0.0, 0.3, length(xy));
    if (B.z > 0.5) q.x = -q.x;
    return q;
}
// Диск не плоский: к краю он выгнут, как шляпа, с одной стороны вверх, с другой вниз
float GalWarp(vec2 xy, vec4 B) {
    float r2 = dot(xy, xy), k = gGVar ? 0.02 + 0.075 * gGV2.x * gGV2.x : 0.030;
    return k * r2 * sqrt(r2) * sin(atan(xy.y, xy.x) + B.x * 1.7 + 0.8 * sqrt(r2));
}
void VolSpiral(vec3 p, vec4 B, inout vec3 em, inout vec3 ext) {
    float r = length(p.xy);
    if (r > 0.995) return;
    p.z -= GalWarp(p.xy, B);
    int kind = int(B.y + 0.5);
    bool irr = kind == 7 || kind == 8, hoag = kind == 6;            // неправильные; объект Хога - кольцо и шар
    // Мелкий рисунок берём там, где луч протыкает плоскость диска: иначе толщина слоя
    // размазывает рукава. Под скользящим углом - уже в самой точке, там видна толщина.
    vec2 xy = mix(p.xy, gGalCross.xy, gGalCross.z);
    vec2 q = GalUV(xy, B);
    if (irr) q += p.z * vec2(0.55, -0.4) * (1.0 - gGalCross.z);   // наклонные столбцы, без вертикальных полос
    vec3 uv = vec3(q * 0.5 + 0.5, float(kind));
    // над плоскостью диска скопления расплываются шаром, а не тянутся вверх полосками
    float gl = max(gGalLod, (1.0 - smoothstep(0.03, 0.14, gGalCos)) * log2(1.0 + max(abs(p.z) * 1600.0, gGalStep * 700.0)));
    if (kind == 10) gl = max(gl, 4.2 * smoothstep(0.35, 0.62, r));
    vec4 m = textureLod(g_diskTex, uv, gl);
    vec3 sm = textureLod(g_diskTex, uv, max(gGalLod, 6.5)).rgb;
    if (kind == 10) {
        // снимок Андромеды сделан с усиленным красным: глазом ядро кремовое, рукава голубовато-серые
        vec3 wb = mix(vec3(0.98, 1.0, 1.10), vec3(0.72, 0.98, 1.42), smoothstep(0.12, 0.75, r));
        m.rgb = mix(vec3(dot(m.rgb, vec3(0.3, 0.55, 0.15))), m.rgb, 0.55) * wb;
        sm = mix(vec3(dot(sm, vec3(0.3, 0.55, 0.15))), sm, 0.55) * wb;
    }
    if (gGVar && !hoag) {
        // возраст звёзд: одни диски голубые, другие уже пожелтели
        vec3 tc = mix(vec3(0.84, 0.97, 1.30), vec3(1.16, 0.96, 0.74), gGV2.y);
        tc = mix(tc, vec3(1.0), 0.75 * exp(-VSq(r / 0.16)));
        m.rgb *= tc; sm *= tc;
    }
    if (hoag) { m.rgb *= mix(vec3(1.0), vec3(1.5, 2.0, 3.1), smoothstep(0.35, 0.5, r)); sm *= 1.6; }
    float z = p.z;
    // у неправильных нет плоского диска: облака звёзд лежат на разной глубине
    if (irr) z -= 0.11 * SkyFbmN(vec3(p.xy * 2.6, B.x), 2) + 0.05 * SkyFbmN(vec3(p.xy * 9.0, B.x + 3.0), 2);
    if (irr) m.rgb *= clamp(1.0 + 1.5 * SkyFbmN(vec3(p.xy, p.z * 1.6) * 7.0 + B.x, 3), 0.25, 2.2);   // клочья и в глубину
    // звёзд зелёного цвета не бывает: зелень на снимках - от фильтров, сводим её к тёплому и голубому
    m.g = min(m.g, max(0.53 * (m.r + m.b), min(m.g, m.r * 0.93))); sm.g = min(sm.g, max(0.53 * (sm.r + sm.b), min(sm.g, sm.r * 0.93)));
    // диск тоньше к краю: ребром галактика - чечевица, а не доска
    float zH = irr ? 0.13 * sqrt(max(1.0 - r * r, 0.02)) : 0.0145 * (1.0 - 0.62 * r) * (0.75 + 0.9 * fract(float(kind) * 0.381 + 0.13));
    float thin = exp(-abs(z) / zH) / (2.0 * zH);
    float bw = hoag ? 0.24 : 0.15;                     // размер балджа
    float zB = irr ? 0.22 * sqrt(max(1.0 - r * r, 0.02)) : 0.034 * (1.0 - 0.72 * r) + 0.05 * exp(-VSq(r / bw));
    float thick = exp(-VSq(z / zB)) / (zB * 1.7725);
    float fb = irr ? 0.30 : max(0.55 * exp(-VSq(r / (bw * 0.8))), hoag ? 0.0 : mix(0.34, 0.62, 1.0 - smoothstep(0.02, 0.35, gGalCos)));   // доля старых звёзд толстого слоя
    // ребром видна вся толща диска, в ней больше старых звёзд: середина теплеет, край голубее
    float edgeOn = irr ? 0.0 : 1.0 - smoothstep(0.03, 0.40, gGalCos);
    vec3 oldT = mix(vec3(1.0), mix(vec3(1.32, 1.0, 0.66), vec3(1.0, 0.98, 0.98), smoothstep(0.12, 0.80, r)), edgeOn);
    m.rgb = mix(m.rgb, vec3(dot(m.rgb, vec3(0.3, 0.55, 0.15))), 0.55 * edgeOn) * oldT;
    sm = mix(sm, vec3(dot(sm, vec3(0.3, 0.55, 0.15))), 0.45 * edgeOn) * oldT;
    float slant = pow(max(gGalCos, 0.05), irr ? 0.25 : 0.6);
    m.rgb = mix(vec3(dot(m.rgb, vec3(0.3, 0.55, 0.15))), m.rgb, hoag ? 0.5 : 0.98);
    sm = mix(vec3(dot(sm, vec3(0.3, 0.55, 0.15))), sm, hoag ? 0.5 : 0.98);
    // снимок NGC 4449 обрезан кадром сверху: край гасим неровно, по кругу
    if (kind == 7) { float ev = smoothstep(0.62, 0.36, length(q * vec2(0.72, 1.12) + 0.07 * vec2(SkyFbmN(vec3(q * 5.0, 1.0), 3), SkyFbmN(vec3(q * 5.0, 7.0), 3)))); m *= ev; sm *= ev; }
    // местный контраст: рукава, прожилки пыли и узлы скоплений чётче, ядро не выгорает
    float mL = dot(m.rgb, vec3(0.3, 0.55, 0.15)), nL = dot(textureLod(g_diskTex, uv, max(gl, 0.0) + 3.5).rgb, vec3(0.3, 0.55, 0.15));
    // звёзды нашей Галактики на снимке M31 при развороте диска вытянулись бы в чёрточки
    if (kind == 10) { float mx = nL * mix(1.45, 1.12, smoothstep(0.3, 0.6, r)) + 0.008; if (mL > mx) { m.rgb *= mx / mL; mL = mx; } }
    m.rgb *= clamp(pow((mL + 0.004) / (nL + 0.004), 0.55), 0.45, 2.2);
    m.rgb *= 1.0 - 0.42 * smoothstep(0.15, 0.8, dot(sm, vec3(0.3, 0.55, 0.15)));
    // контраст снимка: ядро светится, межрукавье уходит в темноту
    m.rgb *= 1.25 * pow(clamp(dot(m.rgb, vec3(0.3, 0.55, 0.15)) / 0.40, 0.02, 1.6), 0.32);
    vec3 c = PhotoColumn(min(m.rgb, vec3(0.96)), 0.88);
    // вплотную снимка не хватает - дальше зерно отдельных звёзд
    if (gGalLod <= 0.0) c *= 0.75 + 0.5 * smoothstep(-0.2, 0.5, SkyFbmN(p * 420.0 + B.x, 2));
    // балдж почти круглый: его яркость от угла не зависит. С лица толстый слой берёт резкий снимок
    vec3 cs = mix(PhotoColumn(sm, 0.80), c, 0.75 * gGalCross.z);
    // Балдж - настоящий шар старых звёзд вокруг ядра: он одинаково выпуклый с любой стороны,
    // а диск под ним притушен, чтобы в сумме с лица осталась яркость снимка
    float bs = gBulge.x, hb = gBulge.y;
    if (gGVar && !hoag) { bs *= 0.55 + 0.75 * gGV2.z; hb *= 0.75 + 0.6 * gGV2.w; }
    if (hoag) { bs = 1.0; hb = 0.060; }
    float cut = 1.0 - min(bs, 0.92) * exp(-VSq(r / (hb * 1.9)));
    if (hoag) cut = smoothstep(0.30, 0.42, r);
    em += (c * (1.0 - fb) * thin * slant + cs * fb * thick * mix(slant, 1.0, exp(-VSq(r / (bw * 1.3))) * 0.8)) * cut * mix(1.0, 0.42, 1.0 - smoothstep(0.02, 0.30, gGalCos));   // вдоль плоскости луч собирает больше света: не даём выгореть
    float rb = length(vec3(p.xy, p.z / gBulge.z));
    if (bs > 0.0 && rb < 0.45) em += (hoag ? vec3(1.0, 0.80, 0.50) * max(gBulgeC.r, 0.35) : gBulgeC * vec3(1.16, 1.0, 0.76)) * bs * exp(-rb / hb) / (2.0 * hb * gBulge.z) * smoothstep(0.45, 0.25, rb);
    // слой пыли рваный: клочья, просветы, выбросы над плоскостью; к краю диска сходит на нет
    // ребром это главная примета галактики: тёмная клочковатая полоса поверх свечения диска
    float side = 1.0 - smoothstep(0.1, 0.5, gGalCos);  // с лица пыль уже есть на снимке
    float w = SkyFbmN(vec3(p.xy * 14.0, p.z * 40.0) + B.x, 3) + side * 0.6 * SkyFbmN(vec3(p.xy * 46.0, p.z * 110.0) + B.x + 5.0, 2);
    if (side > 0.0 && !irr) {
        float kn = smoothstep(0.30, 0.62, SkyFbmN(vec3(p.xy * 30.0, p.z * 34.0) + B.x + 9.0, 2)) * smoothstep(0.97, 0.75, r) * smoothstep(0.10, 0.25, r);
        float lm = dot(cs, vec3(0.3, 0.55, 0.15));
        em += side * lm * thin * (mix(vec3(0.50, 0.72, 1.25), vec3(1.5, 0.40, 0.55), step(0.55, fract(floor(p.x * 15.0) * 0.37 + floor(p.y * 15.0) * 0.61))) * kn * 0.8 + vec3(0.30, 0.42, 0.70) * smoothstep(0.35, 0.8, r) * 0.10);
    }
    float zd = (0.0035 + 0.006 * r) * (1.0 + 0.9 * w) * (irr ? 5.0 : 1.0);
    zd = max(zd, 0.0015);
    // полоса не по линейке: вспучивается и рвётся на облака
    z -= side * (0.0060 + 0.006 * r) * 1.9 * SkyFbmN(vec3(p.xy * 6.0, B.x + 2.0), 2);
    float tau = 0.45 * m.a + 0.62 * side * smoothstep(0.004, 0.06, dot(sm, vec3(0.3, 0.55, 0.15)));
    tau *= mix(0.35 + 1.6 * smoothstep(-0.25, 0.5, w), 0.10 + 2.6 * VSq(smoothstep(-0.30, 0.65, w)), side) * smoothstep(0.86, 0.35, r) * mix(0.34, 1.0, smoothstep(0.0, 0.35, gGalCos));
    tau *= mix(1.0, 0.45, smoothstep(0.08, 0.25, gGalCos) * (1.0 - smoothstep(0.35, 0.6, gGalCos)));   // под углом пыль уже видна на снимке
    if (hoag) tau *= smoothstep(0.35, 0.5, r) * 0.5;
    ext += vec3(0.80, 1.0, 1.28) * tau * exp(-VSq(z / zd)) / (zd * 1.7725);
}

// ---------------------------------------------------------------- эллиптическая
// Эллипсоид старых звёзд. Распределение света снято с фотографий ESO 325-G004 и NGC 1132
// (Хаббл) и разложено на шесть трёхмерных гауссиан: их сумма вдоль луча считается точно,
// без шагов, поэтому нет ни шума, ни полос. B.y - чей профиль, B.z - сжатие.
const vec3 ELL_C[12] = vec3[12](
    vec3(0.0737, 0.1964, 0.2264), vec3(0.1047, 0.0964, 0.0219), vec3(0.3363, 0.1743, 0.1738),
    vec3(0.2473, 0.2392, 0.1053), vec3(0.2217, 0.1414, 0.0854), vec3(0.0358, 0.0084, 0.0032),
    vec3(0.1583, 0.1790, 0.1193), vec3(0.1087, 0.0405, 0.0954), vec3(0.2736, 0.2411, 0.1390),
    vec3(0.0689, 0.1025, 0.1786), vec3(0.3687, 0.3380, 0.2753), vec3(0.0675, 0.0531, 0.0204));
float gEllPix = 0.001;   // пиксель в радиусах галактики
vec3 EllLight(vec3 lo, vec3 ld, vec4 B) {
    vec3 ax = vec3(1.0, 1.0 / mix(1.0, B.z, 0.35), 1.0 / B.z);
    vec3 o = lo * ax, d = ld * ax;
    float dd = dot(d, d), tm = -dot(o, d) / dd;
    float R2 = dot(o + d * tm, o + d * tm), path = length(ld) / sqrt(dd);
    vec3 s = vec3(0.0);
    float sg = 0.012;
    int k0 = B.y > 0.5 ? 6 : 0;
    for (int k = 0; k < 6; k++) {
        // изнутри галактики видна только часть перед камерой
        float x = tm * sqrt(dd) / (sg * 1.2);
        float vis = 0.5 + 0.5 * x / sqrt(1.0 + x * x);
        s += ELL_C[k0 + k] * exp(-R2 / (2.0 * sg * sg)) * vis;
        sg *= 2.036;
    }
    s *= path * smoothstep(1.0, 0.6, sqrt(R2)) * (2.5 / max(g_skyExposure, 1e-3)) * 0.4;
    // у каждой свой возраст и состав звёзд, свои следы прошлых слияний
    vec3 h = Hash33(vec3(B.x * 0.37, 2.0, 7.7)), h2 = Hash33(vec3(5.1, B.x * 0.53, 1.9));
    s *= mix(vec3(1.10, 1.0, 0.92), vec3(1.16, 0.99, 0.74), h.x);
    vec3 pm = lo + ld * tm; float rm = length(pm);
    if (rm > 1e-4 && rm < 0.95) {
        // оболочки: дуги, оставшиеся от проглоченных спутников, - снаружи резкий край, внутрь плавно
        vec3 ax_ = normalize(h2 - 0.5); float ca = dot(pm / rm, ax_), sh = 0.0;
        for (int k = 0; k < 4; k++) {
            float rk = 0.17 + 0.125 * float(k) + 0.05 * fract(h.y * 17.0 + float(k) * 0.618), x = (rk - rm - 0.012 * SkyFbmN(pm * 7.0 + B.x, 2)) / 0.055;
            sh += smoothstep(-0.05, 0.03, x) * exp(-max(x, 0.0) * 1.6) * smoothstep(0.25, 0.85, (k & 1) == 0 ? ca : -ca);
        }
        s *= 1.0 + (0.08 + 0.16 * h.z) * sh * smoothstep(0.12, 0.3, rm) * smoothstep(0.75, 0.45, rm);
    }
    if (h2.y > 0.80) {
        // тонкий пылевой диск у ядра: закрывает только то, что за ним
        vec3 nd = normalize(h - 0.5); float dn = dot(ld, nd), tp = -dot(lo, nd) / (abs(dn) > 1e-9 ? dn : 1e-9);
        vec3 pp = lo + ld * tp; float rp = length(pp), Rd = 0.05 + 0.08 * h2.z;
        float ta = tp > 0.0 ? smoothstep(1.15 * Rd, 0.25 * Rd, rp) * 1.5 * VSq(smoothstep(-0.30, 0.55, SkyFbmN(vec3(rp / Rd * 4.0, pp.xy / Rd * 2.6) + B.x, 4))) : 0.0;
        ta /= max(abs(dn) / length(ld), 0.25);
        s *= mix(vec3(1.0), exp(-vec3(0.8, 1.0, 1.25) * ta), 0.62);
    }
    s = mix(vec3(dot(s, vec3(0.3, 0.55, 0.15))), s, 0.52);     // степень ниже сама усиливает цвет
    vec3 L = 4.0 * pow(max(s * g_skyExposure, 0.0), vec3(2.2));
    // шаровые скопления: сгущаются к центру, у большинства цвет старых звёзд
    float px = gEllPix;
    if (px < 0.006) for (int k = 0; k < 46; k++) {
        vec3 g = Hash33(vec3(float(k) * 1.37 + 0.5, B.x, 3.0)), g2 = Hash33(vec3(B.x, float(k) * 2.11, 9.0));
        vec3 sp = normalize(g - 0.5) * (0.05 + 0.62 * g2.x * g2.x) / ax;
        vec3 rl = sp - lo; float tq = dot(rl, ld) / dot(ld, ld);
        float an = length(rl - ld * tq) / px;
        if (tq > 0.0 && an < 5.0) L += mix(vec3(0.85, 0.92, 1.1), vec3(1.15, 0.88, 0.60), step(0.3, g2.y)) * (0.03 + 0.45 * pow(g2.z, 5.0)) * exp(-an * an * 0.8);
    }
    return L / max(g_skyExposure, 1e-3);
}
// ---------------------------------------------------------------- область HII
// Облако молекулярного газа, в нём молодое скопление. Ультрафиолет звёзд ионизует газ,
// пока не упрётся в плотное: там, где облако смотрит на звёзды, стоит тонкая яркая
// кромка (фронт ионизации), за ней - тёмная пыль в тени. Поэтому свет считаем не по
// формуле, а по тени: от точки к скоплению идём по плотности и смотрим, сколько газа
// заслоняет звёзды. Свечение рекомбинации растёт как квадрат плотности - отсюда резкие
// яркие края и слабое сияние разреженного газа в полости.
// B: x - зерно, y - радиус полости, z - вид (0 Орион, 1 Карина, 2 Столпы, 3 случайная)
vec3 HiiCluster(vec4 B) {
    int kind = int(B.z + 0.5);
    if (kind == 0) return vec3(0.05, -0.05, -0.28);   // Трапеция перед «чашей» облака
    if (kind == 2) return vec3(-0.1, -0.85, -0.25);    // скопление над столбами, за кадром
    return vec3(0.1, 0.08, -0.12) * (0.5 + fract(B.x * 0.31));
}

// ---------------------------------------------------------------- точечные звёзды объекта
// (молодое скопление, белый карлик, пульсар, квазар): положение в своих координатах и блеск
int VolStars(int type, vec4 B, int k, out vec3 sp, out vec3 sl) {
    sp = vec3(0.0); sl = vec3(0.0);
#ifndef OLD_SKY
    return 0;                                        // у галактик отдельных звёзд нет
#endif
    if (type == VT_HII) {
        if (k >= 18) return 0;
        vec3 h = Hash33(vec3(float(k), B.x, 7.0));
        sp = HiiCluster(B) + (h - 0.5) * 0.12 * (0.4 + h.z);
        float L = pow(h.y, 6.0) * 6.0 + 0.4;
        sl = mix(vec3(0.7, 0.8, 1.0), vec3(1.0, 0.95, 0.9), h.x) * L;
        return 1;
    }
    if (k > 0) return 0;
    if (type == VT_PN) { sl = vec3(0.75, 0.85, 1.0) * 2.0; return 1; }
    if (type == VT_SNR && B.y < 0.5) { sl = vec3(0.8, 0.85, 1.0) * 1.2; return 1; }
    if (type == VT_QSO) { sl = vec3(0.75, 0.85, 1.0) * 60.0; return 1; }
    if (type == VT_DARK) { sp = vec3(0.5, 0.75, 0.2); sl = vec3(0.7, 0.8, 1.0) * 25.0; return 1; }
    return 0;
}

void VolSample(int type, vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    if (type == VT_SPIRAL) VolSpiral(p, B, em, ext);
#ifdef OLD_SKY
    else if (type == VT_QSO) {
        // слабая галактика-хозяин и струя
        float rr = length(p);
        em += C_OLD * min(exp(-7.67 * (pow(max(rr, 1e-4) / 0.12, 0.25) - 1.0)), 100.0) * 0.08;
        if (p.z > 0.0 && p.z < 0.8) em += C_SYN * exp(-VSq(length(p.xy) / (0.006 + 0.02 * p.z))) * 3.0 * (0.5 + 0.8 * VSq4(0.5 + 0.5 * sin(p.z * 40.0)));
    }
#endif
}

// ---------------------------------------------------------------- туманности
// Полностью трёхмерные, без снимков: tools/make_nebula_volumes.py считает плотность газа и
// пыли, тени от звезды и свечение (224^3), а для
// тонкого - расстояния до поверхностей. Здесь - только луч сквозь этот объём и волокна
// мельче его точек. Всё закреплено в пространстве, поэтому с любой стороны и с любого
// расстояния это один и тот же объект.
const float SURF_N = 15.0;   // столько объёмов с картой поверхностей
const float PH_S = 1.2;   // куб объёма занимает |x|,|y|,|z| < радиус / PH_S

// Выборка объёма. Вблизи - кубический сплайн (8 проб): у линейной видны грани точек.
// v.rgb - свечение (доля от наибольшего), v.a - плотность пыли (у Краба - синий туман),
// sf - расстояния до трёх поверхностей. Одним циклом: предел инструкций шейдера близко.
void VolFetch(vec3 u, float slot, bool cubic, out vec4 v, out vec3 sf) {
    vec3 D = vec3(g_dsVolD), st = u * D;
    vec3 i = floor(st - 0.5), f = st - 0.5 - i, q = 1.0 - f;
    vec3 w1 = 2.0 / 3.0 - 0.5 * f * f * (2.0 - f), w3 = f * f * f / 6.0;
    vec3 g0 = q * q * q / 6.0 + w1, g1 = 1.0 - g0;
    vec3 a = i - 0.5 + w1 / g0, b = i + 1.5 + w3 / g1;
    v = vec4(0.0); sf = vec3(0.0);
    float so = slot > 14.5 ? 6.0 : 0.0;              // у слотов 9-14 поверхностей нет
    int n = cubic ? 8 : 1;
    for (int k = 0; k < n; k++) {
        vec3 h = vec3(k & 1, (k >> 1) & 1, k >> 2);
        vec3 x = cubic ? mix(a, b, h) : st, wh = mix(g0, g1, h);
        float w = cubic ? wh.x * wh.y * wh.z : 1.0;
        x = vec3(x.xy / D.xy, slot + clamp(x.z, 0.5, D.z - 0.5) / D.z);
        v += w * textureLod(g_dsVol, vec3(x.xy, x.z / float(g_dsVolN)), 0.0);
        sf += w * textureLod(g_dsSurf, vec3(x.xy, (x.z - so) / SURF_N), 0.0).rgb;
    }
    v = vec4(v.rgb * v.rgb * v.rgb, v.a * v.a * 60.0);
    sf = (sf * 2.0 - 1.0) * 0.12;
}

// Средняя яркость листа толщиной w (профиль sech^2) на шаге, где расстояние до него меняется
// от a до b. Интеграл точный, поэтому лист резкий и не рвётся при любом шаге.
vec3 Sheet(vec3 a, vec3 b, vec3 w, float px) {
    vec3 q = max(w, vec3(0.8 * px)), d = b - a;
    d = mix(d, vec3(0.05) * q, lessThan(abs(d), 0.05 * q));       // почти вдоль листа: разность через малый отрезок
    vec3 m = 0.5 * (a + b), x0 = clamp((m - 0.5 * d) / q, -12.0, 12.0), x1 = clamp((m + 0.5 * d) / q, -12.0, 12.0);
    return 2.0 * w * (1.0 / (1.0 + exp(2.0 * x0)) - 1.0 / (1.0 + exp(2.0 * x1))) / d;
}
// Звёзды внутри туманности: молодые скопления, а в остатках - пульсар или белый карлик.
// Слоты 15-20 рисуются по тем же правилам, что похожие на них первые девять:
// бабочка и гантель - как планетарные, розетка - как Карина, пузырь - как Кошачий Глаз,
// медуза - как Вуаль, хобот - как Конская Голова.
int NebClass(int slot) { return slot < 15 || slot > 20 ? slot : (slot < 17 ? 5 : (slot == 17 ? 2 : (slot == 18 ? 7 : (slot == 19 ? 8 : 1)))); }
// Тонкая струя из ядра: синхротронный свет, узлы сжатия, дальше от ядра шире и слабее.
// Считается по наименьшему расстоянию луча до оси, поэтому резкая с любого расстояния.
vec3 JetLight(vec3 lo, vec3 ld, float pixR, int slot) {
    float L = length(ld); vec3 n = ld / L, sum = vec3(0.0);
    for (int k = 0; k < 2; k++) {
        if (k == 1 && slot != 10) break;
        vec3 a = vec3(k == 0 ? 1.0 : -1.0, 0.0, 0.0);
        float b = dot(n, a), e = dot(a, lo), den = max(1.0 - b * b, 1e-3), tc = (b * e - dot(n, lo)) / den, h = e + b * tc;
        float len = slot == 10 ? 0.62 : (slot == 11 ? 0.70 : 0.66);
        if (tc <= 0.0 || h <= 0.0 || h > len * 1.08) continue;
        vec3 of = lo + n * tc - a * h;
        of.y -= (slot == 10 ? 0.010 : 0.005) * GNoise(vec3(h * 9.0, float(k) * 7.0, float(slot))) * smoothstep(0.0, 0.3, h);
        of.z -= 0.006 * GNoise(vec3(h * 14.0, 3.0, float(slot + k))) * smoothstep(0.0, 0.3, h);
        float w0 = (slot == 10 ? 0.0030 : 0.0022) + 0.012 * h, px = pixR * tc / L, w = sqrt(w0 * w0 + px * px);
        // узлы: своя цепочка у каждого объекта, сгустки сплюснуты поперёк струи
        float x = h / len, kn = 0.0;
        for (int j = 0; j < 9; j++) {
            float fj = float(j), r1 = fract(sin(fj * 12.99 + float(slot) * 4.1) * 43758.5), r2 = fract(sin(fj * 78.23 + float(slot)) * 24634.6);
            float xc = slot == 11 ? 0.42 + 0.58 * (fj + 0.6 * r1) / 9.0 : (fj + 0.3 + 0.5 * r1) / 9.0;
            kn += (0.25 + 1.6 * r2 * r2) * exp(-VSq((x - xc) / (0.010 + 0.016 * r1)));
        }
        if (slot == 12) kn += 2.4 * exp(-VSq((x - 0.66) / 0.020));
        float fil = 0.7 + 0.5 * GNoise(vec3(h * 60.0, of.y / w0 * 1.3, of.z / w0 * 1.3));
        float base = slot == 11 ? 0.55 * smoothstep(0.32, 0.5, x) : 0.42 * exp(-1.3 * x);
        float I = (base * fil + 0.9 * kn) * smoothstep(1.08, 0.96, x) * smoothstep(0.0, 0.03, h) / sqrt(den);
        float q = dot(of, of) / (w * w);
        vec3 col = slot == 10 ? vec3(0.86, 0.50, 0.72) : mix(vec3(0.42, 0.60, 1.0), vec3(0.85, 0.92, 1.0), exp(-2.0 * q));
        sum += col * I * (exp(-q) + 0.10 * exp(-q / 9.0)) * (w0 / w);
    }
    return sum;
}
int PhotoStars(int slot, float seed, int k, out vec3 sp, out vec3 sl) {
    sp = vec3(0.0); sl = vec3(0.0);
    bool pn = slot >= 5 && slot <= 7, snr = slot == 0 || slot == 8;
    if (slot == 11) { if (k > 0) return 0; sl = vec3(1.0, 1.05, 1.25) * 5.0; return 1; }   // сам квазар ярче всей галактики
    if (slot == 12) { if (k > 0) return 0; sl = vec3(1.1, 1.0, 0.85) * 1.2; return 1; }
    if (slot > 8 && slot < 15) return 0;
    slot = NebClass(slot);
    if (pn) { if (k > 0) return 0; sl = vec3(0.72, 0.85, 1.25) * 0.9; return 1; }      // белый карлик
    if (snr) { if (k > 0) return 0; sl = vec3(0.75, 0.85, 1.2) * 0.7; return 1; }      // пульсар
    if (k >= 14) return 0;
    vec3 h = Hash33(vec3(float(k) * 1.7, seed, 7.0)), h2 = Hash33(vec3(seed, float(k) * 2.3, 3.0));
    if (k < 5) { sp = (slot == 3 ? vec3(0.10, -0.74, -0.05) : (slot == 1 ? vec3(0.15, -0.70, 0.1) : (slot == 2 ? vec3(0.12, -0.16, 0.05) : vec3(0.0, -0.05, 0.0)))) + (h - 0.5) * 0.10; sl = mix(vec3(0.7, 0.82, 1.25), vec3(1.0), h2.x) * (0.35 + 1.1 * h2.y * h2.y); }
    else { sp = (h - 0.5) * 1.15; sl = mix(vec3(0.75, 0.85, 1.2), vec3(1.2, 0.8, 0.5), h2.x) * (0.1 + 0.5 * h2.y * h2.y); }
    return 1;
}

void PhotoVol(vec3 lo, vec3 ld, float t0, float t1, float R, vec4 A, vec4 B, float pix, float jit, mat3 W3,
              out vec3 Eo, out vec3 To, out vec3 Es) {
    Eo = vec3(0.0); To = vec3(1.0); Es = vec3(0.0);
    if (g_dsVolN <= 0) return;
    float cr = cos(A.y), sr = sin(A.y);
    mat2 rt = mat2(cr, sr, -sr, cr);
    lo.xy = rt * lo.xy; ld.xy = rt * ld.xy;
    W3 = mat3(rt[0].x, rt[0].y, 0.0, rt[1].x, rt[1].y, 0.0, 0.0, 0.0, 1.0) * W3;
    if (A.z > 0.5) { lo.x = -lo.x; ld.x = -ld.x; W3 = mat3(-1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0) * W3; }
    // Туманность каталога (B.x > 500): тот же каркас, но свой разворот, пропорции, изгиб,
    // выгрызы и состав газа - двух одинаковых на небе нет
    int slot = int(A.x + 0.5), cls = NebClass(slot);
    bool irrG = slot == 13 || slot == 14 || slot > 20, smoothG = slot >= 9 && slot <= 12, solid = cls == 1 || cls == 3;
    bool vary = B.x > 500.0;
    vec3 vh = Hash33(vec3(B.x, 1.7, 9.1)), vh2 = Hash33(vec3(3.3, B.x, 5.9)), vh3 = Hash33(vec3(8.2, 2.4, B.x));
    vec3 vs = vec3(1.0), va = vec3(1.0), vb = vec3(1.0); float vk = 0.0, vw = 0.0;
    if (vary) {
        float yw = solid ? (vh.x - 0.5) * 2.4 : vh.x * 6.2831853, pt = (vh.y - 0.5) * (solid ? 0.35 : 2.4);
        float cy = cos(yw), sy = sin(yw), cp = cos(pt), sp = sin(pt);
        mat3 V = mat3(cy, 0.0, -sy, 0.0, 1.0, 0.0, sy, 0.0, cy) * mat3(1.0, 0.0, 0.0, 0.0, cp, sp, 0.0, -sp, cp);
        lo = V * lo; ld = V * ld; W3 = V * W3;
        vs = solid ? 1.06 + 0.22 * vh2 : 1.12 + 0.40 * vh2;
        vw = irrG ? 0.6 : (solid ? 0.55 : 1.0);
        // линии газа: водород, кислород, азот, сера, отражённый свет звёзд
        const vec3 LN[7] = vec3[7](vec3(2.15, 0.36, 0.45), vec3(0.24, 1.30, 1.50), vec3(0.42, 0.85, 2.30), vec3(1.90, 0.66, 0.20), vec3(1.50, 0.95, 0.30), vec3(1.70, 0.58, 0.95), vec3(1.05, 0.62, 1.70));
        const int LO[4] = int[4](0, 3, 4, 5), HI[4] = int[4](1, 2, 6, 5);
        vb = LN[LO[int(vh3.x * 3.99)]]; va = LN[HI[int(vh3.y * 3.99)]];                  // у звезды - дважды ионизованный кислород, на краю - водород, азот, сера
        vk = irrG ? 0.25 * vh3.z : (solid ? 0.85 * vh3.z : 0.80 * smoothstep(0.12, 0.6, vh3.z));
    }
    float gain = abs(B.z) * B.w / 0.8;
    // газ есть только внутри куба
    vec3 inv = 1.0 / (ld + vec3(equal(ld, vec3(0.0))) * 1e-12);
    vec3 ka = (-1.0 / PH_S - lo) * inv, kb = (1.0 / PH_S - lo) * inv;
    vec3 kn = min(ka, kb), kx = max(ka, kb);
    t0 = max(t0, max(kn.x, max(kn.y, kn.z)));
    t1 = min(t1, min(kx.x, min(kx.y, kx.z)));
    if (t1 <= t0) return;
    // мелкому на экране облаку сто шагов не нужны
    float far_ = smoothstep(1.0, 5.0, log2(max(pix * length(lo) / length(ld) / R * 400.0, 1.0)));
    float span = (t1 - t0) * length(ld);
    int N = int(mix(g_turbo == 1 ? 64.0 : (g_camMoving > 0.5 ? 130.0 : 260.0), 24.0, far_) * clamp(span / 1.6, 0.35, 1.0));
    float dt = (t1 - t0) / float(N), dsl = dt / R;
    if (slot == 11) gain *= 0.10;
    float bright = B.w / 0.8;
    vec3 sPrev = vec3(0.0); bool have = false;        // расстояния в конце прошлого шага
    vec3 wS = cls == 0 ? vec3(0.0035) : cls == 8 ? vec3(0.003, 0.003, 0.0025) : cls == 7 ? vec3(0.005) :
              cls == 5 || cls == 6 ? vec3(0.007, 0.004, 0.006) : solid ? vec3(0.006, 0.006, 0.005) : vec3(0.0045, 0.0045, 0.004);
    vec3 sunP = cls == 3 ? vec3(0.10, -0.80, -0.05) : vec3(0.15, -0.75, 0.10);
    int starI[14]; vec3 starL[14]; int ns = 0;
    for (int k = 0; k < 14; k++) {
        vec3 sp, sl;
        if (PhotoStars(slot, B.x, k, sp, sl) == 0) break;
        vec3 rel = sp - lo;
        float ts = dot(rel, ld) / dot(ld, ld);
        if (ts <= 0.0) continue;
        vec3 off = (rel - ld * ts) * R / max(ts, 1e-3);     // угловой промах
        float ang = length(off) / pix;
        // издалека звезда тонет в туманности, вблизи разгорается
        float L = clamp(0.35 * R / ts, 0.15, 3.0);
        starI[ns] = int(floor((ts - t0) / dt - jit + 0.5));
        starL[ns] = sl * L * (exp(-ang * ang / 2.0) * 1.5 + 0.10 / (1.0 + ang * ang * 0.5) * exp(-ang / 14.0));
        // вблизи звезда слепит: мягкий ореол
        if (slot == 11) {
            // ядро квазара - точка в тысячи раз ярче галактики, лучи добавит оптика
            float a = length(off);
            starL[ns] = vec3(0.86, 0.93, 1.10) * (9.0 * exp(-a * a / (3.0 * pix * pix)) + 0.42 * exp(-a / 0.004) + 0.17 * exp(-a / 0.022));
            ns++; continue;
        }
        float near_ = smoothstep(1.4, 0.2, ts / R) * min(dot(sl, vec3(0.33)), 0.6);
        if (near_ > 0.0) {
            float a = length(off), size = 0.007 + 0.008 * near_;
            starL[ns] += sl * near_ * 1.4 * exp(-a * a / (size * size * 0.03));
        }
        ns++;
    }
    for (int s = 0; s < min(N, g_volN * 1000); s++) {
        float t = t0 + (float(s) + jit) * dt;
        vec3 p = lo + ld * t;
        float px = pix * t / R;
        vec3 p0 = p;
        if (vary) {
            p *= vs;
            if (slot == 15 || slot == 16) {
                float ca = slot == 15 ? 0.9004 : 0.8776, sa = slot == 15 ? 0.4350 : -0.4794;
                vec3 ax0 = slot == 15 ? normalize(vec3(ca * 0.9004, sa, -0.39)) : normalize(vec3(sa, ca, -0.24));
                float h_ = dot(p, ax0), op = mix(0.62, 1.75, vh3.x);
                p = ax0 * h_ * (1.0 + 0.35 * (vh.z - 0.5) * sign(h_)) + (p - ax0 * h_) * mix(1.0, op, smoothstep(0.0, 0.25, abs(h_)));
            } else if (!solid) p += 0.16 * (vh2 - 0.5) * dot(p, p) * 2.0;
            p += vw * (0.055 * sin(p.yzx * 4.3 + 6.28 * vh3) + 0.026 * sin(p.zxy * 9.1 + 6.28 * vh2.zxy + 2.0 * p.yzx));
        }
        vec3 u = p * PH_S * 0.5 + 0.5;
        bool cubic = px * PH_S * 0.5 * g_dsVolD < 0.7;
        vec4 v; vec3 sf;
        VolFetch(u, A.x, cubic, v, sf);
        if (irrG || slot == 12) {
            // Отдельные звёзды: в каждой ячейке одна, видна точкой; рядом - розовые облака водорода.
            // У M87 так же рассыпаны шаровые скопления.
            float F = irrG ? 46.0 : 13.0;
            const mat3 QS = mat3(0.36, 0.48, -0.80, -0.80, 0.60, 0.00, 0.48, 0.64, 0.60);   // ячейки под углом к лучу, без рядов
            vec3 ci = floor(QS * p0 * F);
            if (any(notEqual(ci, floor(QS * (p0 - ld * dt) * F)))) {
                vec3 h = Hash33(ci + B.x + 40.0), sp = transpose(QS) * ((ci + 0.12 + 0.76 * h) / F);
                float dn = irrG ? pow(dot(v.rgb, vec3(0.4, 0.9, 1.6)) * gain, 1.5) * 0.45 : 0.9 * exp(-length(p0) * 5.0);
                float pick = fract(h.x * 91.7 + h.y * 13.1);
                if (pick < dn) {
                    vec3 rel = sp - lo; float tq = dot(rel, ld) / dot(ld, ld), mi = length(rel - ld * tq), an = mi * R / max(tq, 1e-3) / pix;
                    float br = pow(fract(h.z * 57.3), irrG ? 16.0 : 7.0);
                    vec3 sc = irrG ? mix(vec3(0.66, 0.80, 1.20), vec3(1.2, 0.78, 0.50), step(0.72, fract(h.y * 31.7))) : vec3(1.1, 0.88, 0.62);
                    Es += To * sc * (irrG ? 0.012 + 0.65 * br : 0.02 + 0.28 * br) * (exp(-an * an * 0.9) + 0.04 * br / (1.0 + an * an));
                    if (irrG && fract(h.x * 7.7) < 0.022) { float rh = (0.10 + 0.22 * h.y) / F; Eo += To * vec3(1.0, 0.16, 0.30) * 0.55 * exp(-mi * mi / (rh * rh)); }
                }
            }
        }
        vec3 e = v.rgb, own = vec3(0.0);              // own - свет в экранных единицах, мимо gain
        float du = v.a;
        vec3 src = vec3(0.0);                         // чем светится сама пыль
        if ((slot == 9 && du > 1e-4) || (slot == 10 && dot(e, vec3(1.0)) > 1e-6)) {
            vec3 w = vec3(GNoise(p * 7.0), GNoise(p * 7.0 + 11.0), GNoise(p * 7.0 + 23.0));
            float a1 = GNoise(p * vec3(20.0, 34.0, 20.0) + 1.6 * w), a2 = GNoise(p * vec3(52.0, 90.0, 52.0) + 2.4 * w.yzx), a3 = GNoise(p * 170.0 + 3.0 * w.zxy) * (1.0 - smoothstep(0.001, 0.004, px));
            if (slot == 9) { du *= clamp(exp(1.7 * a1 + 1.4 * a2 + 1.0 * a3 - 0.2), 0.03, 5.0); e *= clamp(exp(-0.4 * a1), 0.5, 1.5); }
            else e = mix(vec3(dot(e, vec3(0.3, 0.55, 0.15))), e, 0.55) * 0.55 * clamp(2.6 * exp(-5.0 * abs(a1)) + 1.7 * exp(-6.0 * abs(a2)) + 0.12, 0.1, 4.0);
        }
        if (smoothG || (!solid && max(e.r, max(e.g, e.b)) + du < 2e-5)) { have = false; if (!smoothG) { for (int k = 0; k < ns; k++) if (starI[k] == s) Es += To * starL[k]; continue; } }
        else {
            // мелочь тоньше точек объёма: каждый слой повёрнут по-своему, чтобы решётки не складывались
            float k1 = 1.0 - smoothstep(0.006, 0.02, px), k2 = 1.0 - smoothstep(0.0025, 0.009, px), k3 = 1.0 - smoothstep(0.0009, 0.0035, px);
            // где света почти нет, мелочь всё равно не видна - не считаем её
            float seen = max(e.r, max(e.g, e.b)) * gain * dsl * To.g + (solid || cls == 0 ? 1.0 : du * dsl);
            if (seen < 2.5e-4) { k2 = 0.0; k3 = 0.0; if (seen < 6e-5 && cls != 8) k1 = 0.0; }
            if (solid && sf.x > 0.10) { k2 = 0.0; k3 = 0.0; }
            const mat3 Q = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
            vec3 pn = p;
            float amp = cls == 0 || cls == 8 ? 0.0 : (cls == 7 ? 0.45 : (solid ? 0.80 : 1.05));
            // у планетарных туманностей волокна - хвосты, вытянутые от оси кольца
            if (slot == 5 || slot == 6) {
                float ct = slot == 5 ? 0.9553 : 0.9689, sn = slot == 5 ? 0.2955 : 0.2474;
                vec3 a = vec3(p.x, -p.y * ct - p.z * sn, -p.y * sn + p.z * ct);
                float rl = length(a.xy); pn = vec3(a.xy / max(rl, 1e-3) * 0.42, a.z) + a * 0.18; amp = 1.15 * smoothstep(0.18, 0.36, rl);
            }
            if (solid) pn = p * vec3(1.35, 0.50, 1.35);
            if (vary) pn += vh * 5.0;
            vec3 p1 = Q * pn, p2 = Q * p1, p3 = Q * p2;
            float n0 = 0.0, n1 = 0.0, n2 = 0.0, n3 = 0.0;
            if (k1 > 0.0) {
                vec3 w = vec3(GNoise(p * 9.0 + 3.0), GNoise(p * 9.0 + 17.0), GNoise(p * 9.0 + 31.0));
                n0 = w.x + 0.5 * w.y;
                n1 = k1 * GNoise((irrG ? p1 * 35.0 : p1 * 27.0) + 2.6 * w);
                if (k2 > 0.0) n2 = k2 * GNoise((irrG ? p2 * 80.0 : p2 * 64.0) + 3.6 * w.yzx);
                if (k3 > 0.0 && g_turbo == 0) n3 = k3 * GNoise((irrG ? p3 * 190.0 : p3 * 160.0) + 4.5 * w.zxy);
            }
            float rid = k1 * 0.36 - 1.9 * abs(n1) + k2 * 0.36 - 1.9 * abs(n2) + k3 * 0.32 - 1.7 * abs(n3);
            // цвета линий как на снимках: Столпы на бирюзовом газе, Орион рыжий с тёплым сердцем,
            // у Краба зелёные нити внутри и оранжевые снаружи
            if (slot == 3) e *= vec3(0.80, 1.50, 1.45);
            else if (slot == 1) e *= vec3(1.35, 0.95, 0.85);
            else if (slot == 4) e *= vec3(1.15, 1.20, 0.62);
            else if (slot == 0 && !vary) e = mix(e, dot(e, vec3(0.35, 0.45, 0.20)) * mix(vec3(0.68, 1.16, 0.52), vec3(1.80, 0.66, 0.20), smoothstep(-0.25, 0.35, n0 + 2.2 * (length(p) - 0.42))), 0.62);
            if (irrG) e *= clamp(exp(0.6 * n1 + 1.2 * n2 + 1.6 * n3), 0.08, 3.0);
            else {
                if (amp > 0.0) e *= clamp(exp(amp * rid), 0.03, 4.5);
                if (solid) sf.x += 0.030 * n0 + 0.36 * (0.014 * abs(n1) + 0.005 * abs(n2) - 0.004);       // крупные складки, мелочи немного
                else sf += 0.010 * n1 * vec3(1.0, -0.8, 0.9) + 0.0055 * n2 * vec3(-0.9, 1.0, 0.8) + 0.0026 * n3;
                if (!have) sPrev = sf;
                vec3 S = Sheet(sPrev, sf, wS, px);
                if (cls == 0) {
                    // нити - там, где пересекаются листы; три семейства сходятся в узлах, выходит сеть
                    vec3 g = exp(-sf * sf / 1.69e-4);
                    float F = dot(S, g.yzx);
                    e *= F + 0.03 * (S.x + S.y);
                    float fog = v.a / 60.0;
                    own = mix(vec3(0.05, 0.24, 0.72), vec3(0.34, 0.72, 1.0), smoothstep(0.15, 0.8, fog)) * fog * 3.0;
                    du = 20.0 * F;
                } else if (cls == 8) {
                    vec3 O = Sheet(sPrev - 0.009, sf - 0.009, wS, px);
                    e = e.r * (S.x + 0.7 * S.y + 0.3 * S.z) * vec3(1.05, 0.24, 0.10) + e.g * (O.x + 0.7 * O.y + 0.3 * O.z) * vec3(0.18, 0.40, 1.10) + 1.8 * e.b * S.z * vec3(1.0, 0.66, 0.16);
                    du = 0.0;
                } else if (cls == 7) {
                    e *= 0.15 + 7.0 * (S.x + S.y + S.z);
                } else if (cls == 5 || cls == 6) {
                    e *= 0.55 + 4.0 * S.x + 9.0 * S.y + 6.0 * S.z;
                } else if (!solid) {
                    float ins = smoothstep(0.012, -0.03, sf.y);
                    e *= (0.35 + 8.0 * S.x + 4.0 * S.z) * (1.0 - 0.9 * ins);
                    du += 40.0 * ins;
                    src = vec3(0.016, 0.007, 0.006) * ins;
                } else {
                    // твёрдое тело: пыль, освещённая звездой сверху, с тонкой испаряющейся кромкой
                    // край рваный: шум сильнее у поверхности, вглубь тело сплошное
                    sf.x += (0.010 * n0 + 0.0130 * n1 + 0.0075 * n2 + 0.0040 * n3) * smoothstep(-0.035, -0.004, sf.x);
                    float d = smoothstep(0.002 + px, -0.003 - px, sf.x), out_ = max(sf.x, 0.0);
                    float lit = clamp(sf.y / 0.24 + 0.5, 0.0, 1.0);
                    if (d > 0.02 && To.g > 0.03) {
                        // наклон поверхности к звезде даёт лепку
                        vec3 ua = u + normalize(sunP - p) * 0.022 * PH_S * 0.5;
                        float ahead = textureLod(g_dsSurf, vec3(ua.xy, (A.x - (A.x > 14.5 ? 6.0 : 0.0) + clamp(ua.z, 0.01, 0.99)) / SURF_N), 0.0).r * 0.24 - 0.12;
                        lit *= clamp(0.35 + 0.75 * (ahead - sf.x) / 0.022, 0.05, 1.1);
                    }
                    // тень не чёрная: её подсвечивает газ позади, и видна крупная лепка тела
                    float amb = 0.0;
                    if (d > 0.02 && To.g > 0.03) {
                        vec3 ub = u + normalize(vec3(-0.45, 0.35, 0.55) - 0.9 * ld / max(length(ld), 1e-5)) * 0.030 * PH_S * 0.5;
                        float s2 = textureLod(g_dsSurf, vec3(ub.xy, (A.x - (A.x > 14.5 ? 6.0 : 0.0) + clamp(ub.z, 0.01, 0.99)) / SURF_N), 0.0).r * 0.24 - 0.12;
                        amb = clamp(0.25 + 0.9 * (s2 - sf.x) / 0.030, 0.0, 1.2);
                    }
                    float grain = clamp(1.0 + 0.5 * n0 + (0.35 + 0.65 * lit) * (0.75 * n1 + 0.60 * n2 + 0.45 * n3), 0.35, 1.7);   // в тени фактуры не видно
                    e *= (slot == 1 ? 0.95 + 0.7 * S.z : 0.85 + 1.4 * S.z) * (1.0 - d);
                    du = mix(30.0, 110.0, smoothstep(0.0, -0.014, sf.x)) * d + (2.0 + 9.0 * VSq(max(0.5 + 0.7 * n0 + 0.6 * n1 + 0.6 * n2 + 0.5 * n3, 0.0))) * exp(-out_ / 0.010);      // край размыт: пыль сходит на нет бахромой
                    src = (slot == 3 ? mix(vec3(0.040, 0.013, 0.006), vec3(0.62, 0.33, 0.14), lit) : mix(vec3(0.010, 0.0045, 0.0050), vec3(0.150, 0.078, 0.058), lit)) * grain * d;
                    src += (slot == 3 ? vec3(0.060, 0.024, 0.015) : vec3(0.022, 0.0085, 0.0095)) * amb * amb * max(1.0 + 0.8 * n0 + 0.9 * n1 + 0.7 * n2, 0.15) * d;
                    own = (slot == 3 ? vec3(9.0, 6.4, 3.0) : vec3(6.0, 2.6, 2.2)) * lit * S.x * (1.0 - d * 0.5);
                }
                sPrev = sf; have = true;
            }
        }
        if (vary && !smoothG) {
            float g1 = sin(dot(p, vh - 0.5) * 9.0 + 9.0 * vh.x), g2 = sin(dot(p, vh2 - 0.5) * 8.0 + 9.0 * vh2.y);
            vec3 tn = mix(va, vb, smoothstep(0.12, 0.62, length(p) + 0.10 * g1 + 0.06 * g2));
            const vec3 LM = vec3(0.35, 0.45, 0.20);
            e = mix(e, dot(e, LM) * tn, vk); own = mix(own, dot(own, LM) * tn, solid ? 0.35 * vk : 0.8 * vk);
            if (!solid && !irrG) { float er = mix(1.0, 1.35 * smoothstep(-1.1, 0.6, g1 + g2), 0.35 + 0.5 * vh2.z); e *= er; own *= er; }
        }
        vec3 ab = exp(-vec3(0.85, 1.0, 1.2) * du * dsl);
        Eo += To * ((e * gain + own * bright) * dsl * mix(vec3(1.0), ab, 0.5) + src * bright * (1.0 - ab));
        To *= ab;
        for (int k = 0; k < ns; k++) if (starI[k] == s) Es += To * starL[k];
    }
    for (int k = 0; k < ns; k++) if (starI[k] < 0 || starI[k] >= N) Es += (starI[k] < 0 ? vec3(1.0) : To) * starL[k];
    // Облако газа и пыли непрозрачно: далёкие галактики и слабые звёзды за ним не видны
    // Общий тонмаппинг рассчитан на диск дыры и выжигает газ добела, поэтому задаём, как
    // облако должно выглядеть на экране: яркое плавно насыщается, цвет остаётся.
    if (slot >= 10 && slot <= 12) Eo += To * JetLight(lo, ld, pix / R, slot);
    float mxE = max(Eo.r, max(Eo.g, Eo.b));
    vec3 disp = 1.0 - exp(-Eo * 0.85);
    disp = mix(disp, Eo / max(mxE, 1e-5) * (1.0 - exp(-mxE * 0.85)), 0.55);
    float Lo = dot(disp, vec3(0.35, 0.45, 0.2));
    disp = pow(max(disp, 0.0), vec3(1.0 / 2.2));
    disp = mix(disp, disp * disp * (3.0 - 2.0 * disp), 0.55);        // контраст: тени глубже, света ярче
    disp = clamp(mix(vec3(dot(disp, vec3(0.3, 0.5, 0.2))), disp, 1.22), 0.0, 1.0);
    if (slot < 9 || (slot > 14 && slot < 21)) {
        // туманности ярче: поднимаем середину, яркое только подходит к белому и не срезается
        float Y0 = dot(disp, vec3(0.3, 0.5, 0.2)), Y1 = 1.0 - pow(1.0 - min(Y0, 1.0), 1.45);
        disp = min(disp * (Y1 / max(Y0, 1e-4)), 1.0);
        disp = max(mix(vec3(Y1), disp, 1.10), 0.0);
    }
    disp *= 0.92 * clamp(g_skyExposure / 2.5, 0.0, 1.05);
    Eo = InvTone(disp) / max(g_skyExposure, 1e-3);
    Es = 4.0 * pow(max(Es * g_skyExposure, 0.0), vec3(2.2));      // линейный свет точек
    To *= exp(-vec3(3.2, 3.6, 4.1) * smoothstep(0.004, 0.12, Lo));
}

// Луч из O в направлении d через все объекты: E - свет, T - пропускание
void DeepSky(vec3 O, vec3 d, float pix, float jit, out vec3 E, out vec3 T, out vec3 Ps) {
    Ps = vec3(0.0);
    E = vec3(0.0);
    T = vec3(1.0);
    for (int i = 0; i < 48; i++) {
        if (i >= g_volN) break;
        vec3 C = g_vol[i].xyz;
        float R = g_vol[i].w;
        vec3 oc = O - C;
        float b = dot(oc, d);
        float cc = dot(oc, oc) - R * R;
        float disc = b * b - cc;
        if (disc <= 0.0) continue;
        float sq = sqrt(disc);
        float t0 = max(-b - sq, 0.0), t1 = -b + sq;
        if (t1 <= 0.0) continue;
        int type = int(g_volA[i].w + 0.5);
        vec4 B = g_volB[i];
        // у снимка ось - луч зрения с Земли (из начала координат)
        vec3 n = type == VT_PHOTO ? normalize(C) : normalize(g_volA[i].xyz);
        vec3 ex = normalize(cross(n, abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
        vec3 ey = cross(n, ex);
        mat3 W = transpose(mat3(ex, ey, n));          // мир -> свои координаты
        vec3 lo = W * oc / R, ld = W * d / R;          // ld - шаг в своих единицах на единицу t
        // размер пикселя в своих единицах там, где луч ближе всего к центру
        float tc = max(-b, 1e-3);
        float lod = log2(max(pix * tc / R * 400.0, 1.0));
        int oct = VolOct(lod, 5);
        if (type == VT_PHOTO) {
            vec3 Eo, To, Es;
            PhotoVol(lo, ld, t0, t1, R, g_volA[i], B, pix, jit, W, Eo, To, Es);
            Ps += T * Es;
            E += T * Eo;
            T *= To;
            continue;
        }
        if (type == VT_ELLIPT) { gEllPix = pix * tc / R; E += T * EllLight(lo, ld, B) * B.w; continue; }
        // у плоской галактики идём только через слой у диска и балдж
        float ta = t0, tb = t1;
        if (type == VT_SPIRAL) {
            float H = (B.y > 6.5 && B.y < 8.5) ? 0.45 : 0.10;
            BulgeOf(int(B.y + 0.5)); GalVar(B);
            float s0 = lo.z + ld.z * t0;
            if (abs(ld.z) > 1e-6 * length(ld)) {
                float u0 = (-H - lo.z) / ld.z, u1 = (H - lo.z) / ld.z;
                float sa = max(min(u0, u1), t0), sb = min(max(u0, u1), t1);
                // балдж - шар радиуса 0.45
                float bb = dot(lo, ld), bc = dot(lo, lo) - ((B.y > 6.5 && B.y < 8.5) ? 0.03 : 0.2), bd = bb * bb - bc * dot(ld, ld);
                float ba = 1e9, bz = -1e9;
                if (bd > 0.0) { float sb2 = sqrt(bd); ba = (-bb - sb2) / dot(ld, ld); bz = (-bb + sb2) / dot(ld, ld); }
                ta = min(sa < sb ? sa : 1e9, ba);
                tb = max(sa < sb ? sb : -1e9, bz);
                ta = max(ta, t0); tb = min(tb, t1);
            } else if (abs(s0) > 0.45) continue;
            if (tb <= ta) continue;
        }
        int N = type == VT_HII ? 72 : (type == VT_SPIRAL ? (g_turbo == 1 ? 26 : 90) : 48);
        if (type == VT_SPIRAL && abs(B.y - 6.0) < 0.5 && g_turbo == 0) N = 150;
        if (type == VT_SPIRAL) N = int(mix(float(N), 16.0, smoothstep(1.0, 5.0, lod)));
        float dt = (tb - ta) / float(N);
        float dsl = dt / R;                            // длина шага в своих единицах
        float tx = -lo.z / (abs(ld.z) > 1e-9 ? ld.z : 1e-9);
        gGalCross = vec3(lo.xy + ld.xy * tx, 0.0);
        gGalStep = dt * length(ld);
        gGalCos = abs(ld.z) / max(length(ld), 1e-20);
        gGalCross.z = tx > 0.0 ? smoothstep(0.05, 0.16, gGalCos) : 0.0;
        if (type == VT_SPIRAL && gGalCross.z > 0.0) {
            // Диск не плоский лист: балдж вздут, рукава - валы, пыль между ними - ложбины.
            // Ищем, где луч входит в этот рельеф, поэтому наклонённая галактика выглядит объёмной
            float hz = 0.0;
            float up = lo.z > 0.0 ? 1.0 : -1.0;
            for (int k = 0; k < 6; k++) {
                float tk = (up * hz - lo.z) / ld.z;
                vec2 xy = lo.xy + ld.xy * tk;
                gGalCross.xy = xy;
                vec2 qk = GalUV(xy, B);
                vec3 uk = vec3(qk * 0.5 + 0.5, floor(B.y + 0.5));
                float a1 = dot(textureLod(g_diskTex, uk, 5.0).rgb, vec3(0.3, 0.55, 0.15)), a2 = dot(textureLod(g_diskTex, uk, 7.0).rgb, vec3(0.3, 0.55, 0.15));
                float hk = 0.085 * clamp(a1 - 0.55 * a2, 0.0, 0.5);
                hz = mix(hz, hk * (B.y > 5.5 && B.y < 9.5 ? 0.3 : (gGVar ? 0.55 : 1.0)), 0.65);
            }
        }
        vec3 Eo = vec3(0.0);
        vec3 To = vec3(1.0);
        // звёзды объекта: где они на луче и как близко к нему
        int starI[18];
        vec3 starL[18];
        int ns = 0;
        for (int k = 0; k < 18; k++) {
            vec3 sp, sl;
            if (VolStars(type, B, k, sp, sl) == 0) break;
            vec3 rel = sp - lo;
            float ts = dot(rel, ld) / dot(ld, ld);
            float miss = length(rel - ld * ts) * R;    // в мировых единицах
            float ang = miss / max(ts, 1e-3);
            float psf = exp(-VSq(ang / (pix * 0.9))) + 0.02 * pix * pix / (ang * ang + pix * pix);
            starI[ns] = int(floor((ts - ta) / dt - jit + 0.5)); // на каком шаге луч проходит мимо звезды
            starL[ns] = sl * psf;
            ns++;
        }
        for (int s = 0; s < N; s++) {
            float t = ta + (float(s) + jit) * dt;
            vec3 p = lo + ld * t;
            float fade = type == VT_SPIRAL ? 1.0 : smoothstep(1.0, 0.85, length(p));
            gGalLod = log2(max(pix * t / R * 2048.0, 1.0));
            vec3 em = vec3(0.0), ext = vec3(0.0);
            VolSample(type, p, B, oct, em, ext);
            Eo += To * em * fade * dsl;
            To *= exp(-ext * fade * dsl);
            for (int k = 0; k < ns; k++)
                if (starI[k] == s) Eo += To * starL[k];
        }
        for (int k = 0; k < ns; k++) {
            if (starI[k] < 0) Eo += starL[k];          // перед облаком
            else if (starI[k] >= N) Eo += To * starL[k]; // за ним
        }
        E += T * Eo * B.w;
        T *= To;
    }
}
