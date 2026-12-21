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
void VolSpiral(vec3 p, vec4 B, inout vec3 em, inout vec3 ext) {
    float r = length(p.xy);
    if (r > 0.995) return;
    int kind = int(B.y + 0.5);
    bool irr = kind == 7 || kind == 8, hoag = kind == 6;            // неправильные; объект Хога - кольцо и шар
    // Мелкий рисунок берём там, где луч протыкает плоскость диска: иначе толщина слоя
    // размазывает рукава. Под скользящим углом - уже в самой точке, там видна толщина.
    vec2 xy = mix(p.xy, gGalCross.xy, gGalCross.z);
    float cr = cos(B.x), sr = sin(B.x);
    vec2 q = vec2(cr * xy.x - sr * xy.y, sr * xy.x + cr * xy.y);
    if (B.z > 0.5) q.x = -q.x;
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
    float z = p.z;
    // у неправильных нет плоского диска: облака звёзд лежат на разной глубине
    if (irr) z -= 0.11 * SkyFbmN(vec3(p.xy * 2.6, B.x), 2) + 0.05 * SkyFbmN(vec3(p.xy * 9.0, B.x + 3.0), 2);
    float zH = irr ? 0.035 : 0.004 + 0.005 * r;
    float thin = exp(-abs(z) / zH) / (2.0 * zH);
    float bw = hoag ? 0.24 : 0.15;                     // размер балджа
    float zB = irr ? 0.12 : 0.017 + 0.012 * r + (hoag ? 0.16 : 0.085) * exp(-VSq(r / bw));
    float thick = exp(-VSq(z / zB)) / (zB * 1.7725);
    float fb = irr ? 0.30 : max((hoag ? 0.95 : 0.55) * exp(-VSq(r / (bw * 0.8))), hoag ? 0.0 : 0.34);   // доля старых звёзд толстого слоя
    float slant = pow(max(gGalCos, 0.05), irr ? 0.25 : 0.6);
    m.rgb = mix(vec3(dot(m.rgb, vec3(0.3, 0.55, 0.15))), m.rgb, hoag ? 0.5 : 0.76);
    sm = mix(vec3(dot(sm, vec3(0.3, 0.55, 0.15))), sm, hoag ? 0.5 : 0.76);
    // снимок NGC 4449 обрезан кадром сверху: край гасим неровно, по кругу
    if (kind == 7) { float ev = smoothstep(0.62, 0.36, length(q * vec2(0.72, 1.12) + 0.07 * vec2(SkyFbmN(vec3(q * 5.0, 1.0), 3), SkyFbmN(vec3(q * 5.0, 7.0), 3)))); m *= ev; sm *= ev; }
    // местный контраст: рукава, прожилки пыли и узлы скоплений чётче, ядро не выгорает
    float mL = dot(m.rgb, vec3(0.3, 0.55, 0.15)), nL = dot(textureLod(g_diskTex, uv, max(gl, 0.0) + 3.5).rgb, vec3(0.3, 0.55, 0.15));
    // звёзды нашей Галактики на снимке M31 при развороте диска вытянулись бы в чёрточки
    if (kind == 10) { float mx = nL * mix(1.45, 1.12, smoothstep(0.3, 0.6, r)) + 0.008; if (mL > mx) { m.rgb *= mx / mL; mL = mx; } }
    m.rgb *= clamp(pow((mL + 0.004) / (nL + 0.004), 0.55), 0.45, 2.2);
    m.rgb *= 1.0 - 0.42 * smoothstep(0.15, 0.8, dot(sm, vec3(0.3, 0.55, 0.15)));
    vec3 c = PhotoColumn(min(m.rgb, vec3(0.96)), 0.88);
    // вплотную снимка не хватает - дальше зерно отдельных звёзд
    if (gGalLod <= 0.0) c *= 0.75 + 0.5 * smoothstep(-0.2, 0.5, SkyFbmN(p * 420.0 + B.x, 2));
    // балдж почти круглый: его яркость от угла не зависит. С лица толстый слой берёт резкий снимок
    vec3 cs = mix(PhotoColumn(sm, 0.80), c, 0.75 * gGalCross.z);
    em += c * (1.0 - fb) * thin * slant + cs * fb * thick * mix(slant, 1.0, exp(-VSq(r / (bw * 1.3))) * 0.8);
    // слой пыли рваный: клочья, просветы, выбросы над плоскостью; к краю диска сходит на нет
    // ребром это главная примета галактики: тёмная клочковатая полоса поверх свечения диска
    float side = 1.0 - smoothstep(0.1, 0.5, gGalCos);  // с лица пыль уже есть на снимке
    float w = SkyFbmN(vec3(p.xy * 14.0, p.z * 40.0) + B.x, 3) + side * 0.6 * SkyFbmN(vec3(p.xy * 46.0, p.z * 110.0) + B.x + 5.0, 2);
    float zd = (0.0035 + 0.006 * r) * (1.0 + 0.9 * w) * (irr ? 5.0 : 1.0);
    zd = max(zd, 0.0015);
    float tau = 0.45 * m.a + 0.62 * side * smoothstep(0.004, 0.06, dot(sm, vec3(0.3, 0.55, 0.15)));
    tau *= (0.35 + 1.6 * smoothstep(-0.25, 0.5, w)) * smoothstep(0.92, 0.45, r) * mix(0.34, 1.0, smoothstep(0.0, 0.35, gGalCos));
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
    return s * path * smoothstep(1.0, 0.6, sqrt(R2)) * (2.5 / max(g_skyExposure, 1e-3)) * 0.4;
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
    else if (type == VT_QSO) {
        // слабая галактика-хозяин и струя
        float rr = length(p);
        em += C_OLD * min(exp(-7.67 * (pow(max(rr, 1e-4) / 0.12, 0.25) - 1.0)), 100.0) * 0.08;
        if (p.z > 0.0 && p.z < 0.8) em += C_SYN * exp(-VSq(length(p.xy) / (0.006 + 0.02 * p.z))) * 3.0 * (0.5 + 0.8 * VSq4(0.5 + 0.5 * sin(p.z * 40.0)));
    }
}

// ---------------------------------------------------------------- объём по снимку
// Настоящий снимок (Хаббл, Webb, ESO) - это свет, сложенный вдоль луча зрения. Каждый
// его пиксель раскладываем по глубине в столбик газа с нормированным профилем: с той
// стороны, откуда снимали, сумма по лучу даёт ровно снимок, а сбоку видна толщина.
// Туманность - толстое облако, рельеф по яркости и шуму; галактика - наклонный диск
// с толстым балджем; эллиптическая - эллипсоид.
// Свои координаты: x - вправо по снимку, -y - вверх, z - вглубь от Земли.
const float PH_S = 1.2;   // половина снимка = радиус / PH_S
// точка съёмки: туда же ставит камеру телепорт. Столбики сходятся в неё, поэтому оттуда
// снимок точный при любой толщине
const float PH_V = 1.55;

vec3 PhotoTex(vec2 uv, float layer, float lod) {
    if (max(abs(uv.x), abs(uv.y)) >= 1.0) return vec3(0.0);
    return textureLod(g_galTex, vec3(uv.x * 0.5 + 0.5, 0.5 - uv.y * 0.5, layer), lod).rgb;
}

// Объёмы туманностей заранее собраны tools/make_deepsky_volumes.py: у каждой точки
// пространства свой цвет и яркость (160^3), сумма вдоль любой из двух осей - настоящий
// снимок. g_dsVol - стопка объёмов, хранит кубический корень яркости.
// A.x - слот, A.y - поворот, A.z - отражение; B.y - слой атласа с резким снимком,
// |B.z| - масштаб яркости объёма, знак минус - сбоку резкого вида нет.
vec3 VolLight(vec3 p, float slot) {
    vec3 u = p * PH_S * 0.5 + 0.5;
    if (any(greaterThan(abs(u - 0.5), vec3(0.5)))) return vec3(0.0);
    u.z = clamp(u.z, 0.5 / g_dsVolD, 1.0 - 0.5 / g_dsVolD);
    vec3 c = texture(g_dsVol, vec3(u.xy, (slot + u.z) / float(g_dsVolN))).rgb;
    return c * c * c;
}
// во сколько раз снимок в этом месте ярче себя, размытого до точек объёма
vec3 PhotoSharp(vec2 q, float layer, float lod) {
    vec2 uv = q * PH_S;
    vec3 hi = PhotoTex(uv, layer, lod), lo = PhotoTex(uv, layer, max(lod, 2.7));
    return clamp((PhotoColumn(hi, 0.8) + 0.004) / (PhotoColumn(lo, 0.8) + 0.004), 0.15, 6.0);
}

// Вид с любой стороны - сам снимок: он лежит на плоскостях, повёрнутых через 45 градусов и
// закреплённых в облаке, работают те, что смотрят на нас. Плоскости не гладкие: яркое
// выступает к камере, тёмное утоплено, поэтому при облёте волокна сдвигаются друг
// относительно друга. Плоскость с земной стороны - это снимок как есть.
vec3 PhotoFace(vec3 lo, vec3 ld, vec3 v, float layer, float pixR, float bright, out float cover) {
    vec3 c = vec3(0.0);
    float ws = 0.0;
    cover = 0.0;
    vec3 vc = normalize(-lo);                          // от камеры к середине облака
    for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = 0; z <= 1; z++) {
        if (z == 0 && (x < 0 || (x == 0 && y <= 0))) continue;
        vec3 n = normalize(vec3(x, y, z));
        float cs = dot(n, vc);
        if (cs < 0.0) { n = -n; cs = -cs; }
        // самый большой просвет между направлениями - 27.4 градуса: одна плоскость есть всегда
        float w = pow(max(abs(cs) - 0.86, 0.0) / 0.14, 7.0);
        if (w <= 1e-7) continue;
        // лист почти повёрнут к камере, а его рельеф закреплён в облаке: соседние направления
        // при смене ракурса совпадают, и картинка не двоится
        vec3 nf = normalize(mix(n, vc, 0.8));
        vec3 e1 = normalize(cross(abs(nf.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0), nf)), e2 = -cross(nf, e1);
        vec3 sh = v - n * dot(v, n);
        vec2 par = vec2(dot(sh, e1), dot(sh, e2)) / max(dot(v, n), 0.5);
        float h = 0.0, t = 0.0;
        vec2 q = vec2(0.0);
        for (int k = 0; k < 4; k++) {
            t = -dot(lo, nf) / dot(ld, nf);
            vec3 p = lo + ld * t;
            q = vec2(dot(p, e1), dot(p, e2)) - par * h;
            if (k == 3) break;
            float l1 = dot(PhotoTex(q * PH_S, layer, 5.0), vec3(0.35, 0.45, 0.2)), l2 = dot(PhotoTex(q * PH_S, layer, 3.0), vec3(0.35, 0.45, 0.2));
            h = mix(h, (sqrt(l1) - 0.35) * 0.22 + (sqrt(l2) - sqrt(l1)) * 0.12, 0.7);
        }
        w *= smoothstep(0.0, 0.5, t);
        if (w <= 0.0) continue;
        float lod = log2(max(pixR * t * PH_S * 512.0, 1.0));
        // край кадра растворяется рвано, клочьями, а не ровным кругом
        vec3 qe = vec3(q * 0.55, layer * 1.7);
        float edge = 1.0 - smoothstep(0.42, 0.98, length(q) + 0.26 * GNoise(qe) + 0.13 * GNoise(qe * 2.7 + 5.0) + 0.06 * GNoise(qe * 7.0 + 9.0));
        // у компактных туманностей фон снимка чёрный, гасить там нечего
        if (layer > 32.5 && layer < 35.5 || layer < 28.5) edge = smoothstep(1.0, 0.72, length(q));
        vec3 s = PhotoTex(q * PH_S, layer, lod);
        c += PhotoColumn(s, bright) * edge * w;
        cover += smoothstep(0.02, 0.35, dot(PhotoTex(q * PH_S, layer, max(lod, 3.5)), vec3(0.35, 0.45, 0.2))) * edge * w;
        ws += w;
    }
    if (ws < 1e-7) return vec3(-1.0);
    cover /= ws;
    return c / ws;
}

void PhotoVol(vec3 lo, vec3 ld, float t0, float t1, float R, vec4 A, vec4 B, float pix, float jit,
              out vec3 Eo, out vec3 To) {
    Eo = vec3(0.0); To = vec3(1.0);
    if (g_dsVolN <= 0) return;
    float cr = cos(A.y), sr = sin(A.y);
    mat2 rt = mat2(cr, sr, -sr, cr);
    lo.xy = rt * lo.xy; ld.xy = rt * ld.xy;
    if (A.z > 0.5) { lo.x = -lo.x; ld.x = -ld.x; }
    vec3 v = normalize(ld);
    float gain = abs(B.z) * B.w / 0.8 * (2.5 / max(g_skyExposure, 1e-3)) * 0.4;
    // резкость: где луч протыкает середину облака поперёк той оси, вдоль которой смотрим
    float wf = smoothstep(0.80, 0.97, abs(v.z)), ws = B.z > 0.0 ? smoothstep(0.80, 0.97, abs(v.x)) : 0.0;
    float tf = -lo.z / (abs(ld.z) > 1e-9 ? ld.z : 1e-9), ts = -lo.x / (abs(ld.x) > 1e-9 ? ld.x : 1e-9);
    vec3 sharp = vec3(1.0);
    // точно с земной стороны сумма объёма обязана совпасть со снимком: пыль внутри облака
    // чуть меняет её, поэтому остаток поправляем по самому снимку
    vec3 snap = vec3(0.0); float kSnap = 0.0;
    if (wf > 0.0 && tf > 0.0) {
        vec3 p = lo + ld * tf;
        float lp = log2(max(pix * tf * PH_S * 512.0 / R, 1.0));
        sharp = mix(sharp, PhotoSharp(vec2(p.x, -p.y), B.y, lp), wf);
        kSnap = smoothstep(0.89, 0.985, abs(v.z)) * 0.9;
        if (kSnap > 0.0) snap = PhotoColumn(PhotoTex(vec2(p.x, -p.y) * PH_S, B.y, lp), B.w) * smoothstep(1.0, 0.8, length(p.xy));
    }
    if (ws > 0.0 && ts > 0.0) {
        vec3 p = lo + ld * ts;
        sharp = mix(sharp, PhotoSharp(vec2(-p.z, -p.y), B.y, log2(max(pix * ts * PH_S * 512.0 / R, 1.0))), ws);
    }
    if (g_turbo == 1) {
        // МЕГА ТУРБО ОПТИМИЗОН: плоский снимок, один выбор на луч
        if (tf <= 0.0) return;
        vec3 p = lo + ld * tf;
        vec3 c0 = PhotoTex(vec2(p.x, -p.y) * PH_S, B.y, log2(max(pix * tf * PH_S * 512.0 / R, 1.0)));
        Eo = PhotoColumn(c0, B.w) * smoothstep(0.02, 0.25, abs(v.z));
        return;
    }
    // мелкому на экране облаку сто шагов не нужны
    int N = int(mix(110.0, 18.0, smoothstep(1.0, 5.0, log2(max(pix * length(lo) / length(ld) / R * 400.0, 1.0)))));
    float dt = (t1 - t0) / float(N), dsl = dt / R;
    // под прочими углами мелкие волокна даёт турбулентность: сдвиг точки и рябь плотности
    float ob = (1.0 - wf) * (1.0 - ws);
    // снаружи облака - снимок на плоскостях, внутри - объём
    vec3 face = vec3(0.0); float kFace = 0.0, cover = 0.0;
    float out_ = smoothstep(0.85, 1.25, length(lo));
    if (out_ > 0.0) {
        face = PhotoFace(lo, ld / length(ld), v, B.y, pix, B.w, cover);
        kFace = face.r < 0.0 ? 0.0 : 0.92 * out_;
        // рисунок уже есть на снимке, объёму остаётся слабое свечение: шагов нужно меньше
        N = max(int(float(N) * mix(1.0, 0.3, kFace)), 10);
        dt = (t1 - t0) / float(N); dsl = dt / R;
    }
    for (int s = 0; s < min(N, g_volN * 1000); s++) {
        float t = t0 + (float(s) + jit) * dt;
        vec3 p = lo + ld * t;
        if (max(abs(p.x), max(abs(p.y), abs(p.z))) * PH_S > 1.0) continue;
        float tex = 1.0;
        if (ob > 0.01) {
            float lodn = log2(max(pix * t * 60.0 / R, 1.0));
            vec3 w = vec3(GNoise(p * 9.0 + 3.0), GNoise(p * 9.0 + 17.0), GNoise(p * 9.0 + 31.0));
            p += ob * 0.035 * w;
            float n = 1.0 - abs(GNoise(p * 22.0 + 2.0 * w)) * 1.6 + 0.6 * GNoise(p * 55.0 + w) * clamp(1.0 - lodn * 0.5, 0.0, 1.0);
            tex = mix(1.0, clamp(0.35 + 1.1 * n, 0.2, 2.2), ob * 0.75);
        }
        vec3 e = VolLight(p, A.x) * tex;
        Eo += To * e * dsl * gain;
        // плотный газ заслоняет то, что за ним: от этого и видна глубина
        To *= exp(-vec3(0.9, 1.0, 1.15) * dot(e, vec3(0.33)) * abs(B.z) * dsl * 0.55);
    }
    Eo *= sharp;
    {
        float Le = dot(Eo, vec3(0.35, 0.45, 0.2)) * g_skyExposure;
        Eo *= mix(1.0, 1.0 / (1.0 + 0.55 * Le), ob);
    }
    Eo = mix(Eo, snap, kSnap * (1.0 - kFace));
    Eo = mix(Eo, face, kFace);
    // Облако газа и пыли непрозрачно: далёкие галактики и слабые звёзды за ним не видны
    float Lo = dot(Eo, vec3(0.35, 0.45, 0.2)) * g_skyExposure;
    To *= exp(-vec3(3.2, 3.6, 4.1) * max(cover * kFace, smoothstep(0.004, 0.12, Lo)));
}

// Луч из O в направлении d через все объекты: E - свет, T - пропускание
void DeepSky(vec3 O, vec3 d, float pix, float jit, out vec3 E, out vec3 T) {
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
            vec3 Eo, To;
            PhotoVol(lo, ld, t0, t1, R, g_volA[i], B, pix, jit, Eo, To);
            E += T * Eo;
            T *= To;
            continue;
        }
        if (type == VT_ELLIPT) { E += T * EllLight(lo, ld, B) * B.w; continue; }
        // у плоской галактики идём только через слой у диска и балдж
        float ta = t0, tb = t1;
        if (type == VT_SPIRAL) {
            float H = (B.y > 6.5 && B.y < 8.5) ? 0.26 : 0.07;
            float s0 = lo.z + ld.z * t0;
            if (abs(ld.z) > 1e-6 * length(ld)) {
                float u0 = (-H - lo.z) / ld.z, u1 = (H - lo.z) / ld.z;
                float sa = max(min(u0, u1), t0), sb = min(max(u0, u1), t1);
                // балдж - шар радиуса 0.18
                float bb = dot(lo, ld), bc = dot(lo, lo) - (abs(B.y - 6.0) < 0.5 ? 0.2 : 0.0324), bd = bb * bb - bc * dot(ld, ld);
                float ba = 1e9, bz = -1e9;
                if (bd > 0.0) { float sb2 = sqrt(bd); ba = (-bb - sb2) / dot(ld, ld); bz = (-bb + sb2) / dot(ld, ld); }
                ta = min(sa < sb ? sa : 1e9, ba);
                tb = max(sa < sb ? sb : -1e9, bz);
                ta = max(ta, t0); tb = min(tb, t1);
            } else if (abs(s0) > (abs(B.y - 6.0) < 0.5 ? 0.45 : 0.18)) continue;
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
            float crB = cos(B.x), srB = sin(B.x), hz = 0.0;
            float up = lo.z > 0.0 ? 1.0 : -1.0;
            for (int k = 0; k < 6; k++) {
                float tk = (up * hz - lo.z) / ld.z;
                vec2 xy = lo.xy + ld.xy * tk;
                gGalCross.xy = xy;
                vec2 qk = vec2(crB * xy.x - srB * xy.y, srB * xy.x + crB * xy.y);
                if (B.z > 0.5) qk.x = -qk.x;
                vec3 uk = vec3(qk * 0.5 + 0.5, floor(B.y + 0.5));
                float a1 = dot(textureLod(g_diskTex, uk, 5.0).rgb, vec3(0.3, 0.55, 0.15)), a2 = dot(textureLod(g_diskTex, uk, 7.0).rgb, vec3(0.3, 0.55, 0.15));
                float hk = 0.055 * exp(-dot(xy, xy) / 0.028) + 0.075 * clamp(a1 - 0.55 * a2, 0.0, 0.5);
                hz = mix(hz, hk * (B.y > 5.5 && B.y < 8.5 ? 0.3 : 1.0), 0.65);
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
