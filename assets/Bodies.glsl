// Тела сцены: звёзды, белые карлики, пульсары, магнетары, планеты (src/Bodies.h).
// Подставляется в BufferA на место //@bodies, перед TraceRay.
//
// g_bodyP[i] = центр (в осях главной дыры), радиус
// g_bodyM[i] = масса, тип, температура, яркость
// g_bodyS[i] = ось вращения, угол поворота
// g_bodyG[i] = магнитная ось, длина лучей
// g_bodyV[i] = скорость, ширина лучей
// g_bodyF[i] = магнитосфера, туманность, корона, вид планеты
// g_bodyX[i] = пульсар: период (с), вспышка маяка, запаздывание луча (рад на единицу длины), -
//              остальные: нулевой меридиан (xyz), есть ли кольца
// g_bodyY[i] = зерно, равновесная температура, номер главной звезды, сдвиг поверхности за кадр
// g_exposure - экспозиция (как глаз): множитель ко всему свету тел

#define BT_STAR 0
#define BT_WD 1
#define BT_PULSAR 2
#define BT_MAGNETAR 3
#define BT_PLANET 4
#define BT_HOLE 5

int BodyType(int i) { return int(g_bodyM[i].y + 0.5); }
int BodyLook(int i) { return int(g_bodyF[i].w + 0.5); }

// Градиентный шум (гладкий, без «кирпичей» шума значений) - для поверхностей.
// Посчитан заранее в текстуру (Renderer::Init): 4 точки на клетку, период 64 клетки.
// Вставленный сюда формулой он не помещался в предел инструкций видеокарты.
float GNoise(vec3 p) {
    vec3 q = p * 4.0, i = floor(q), f = q - i;
    f = mix(f, f * f * (3.0 - 2.0 * f), 0.5);
    return textureLod(g_gnoise, (mod(i, 256.0) + f + 0.5) / 256.0, 0.0).r;
}
float GFbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < oct; k++) { s += a * GNoise(p); p = p * 2.03 + vec3(1.7, 9.2, 3.1); a *= 0.5; }
    return s;
}
vec3 GWarp(vec3 p, float k) {
    return p + k * vec3(GNoise(p + vec3(1.7, 0.0, 3.1)), GNoise(p + vec3(8.3, 2.8, 0.4)), GNoise(p + vec3(4.1, 6.6, 9.0)));
}
// fbm с отсечкой по пикселю: fpp - размер пикселя в единицах p. Октавы мельче пикселя не
// считаем (рябь), последнюю гасим плавно.
float GFbmL(vec3 p, int oct, float fpp) {
    float a = 0.5, s = 0.0, wl = 1.0;
    for (int k = 0; k < 10; k++) {
        if (k >= oct) break;
        float f = smoothstep(1.0, 3.0, wl / max(fpp, 1e-7));
        if (f <= 0.0) break;
        s += a * GNoise(p) * f;
        p = p * 2.03 + vec3(1.7, 9.2, 3.1); a *= 0.5; wl /= 2.03;
    }
    return s;
}
vec3 SeedOff(float s) { return vec3(fract(s * 0.1031), fract(s * 0.11369), fract(s * 0.13787)) * 97.0; }
float SeedU(float s, float k) { return fract(sin(s * 12.9898 + k * 78.233) * 43758.5453); }

// gPixAng и gCamPos объявлены в BufferA (нужны ещё звезде-донору)
// какие атмосферы и кольца этот луч уже прошёл (по битам тел)
int gAtmDone = 0;
int gLimbDone = 0;    // тела, мимо гор которых луч прошёл у края диска
int gRingDone = 0;
int gOrbDone = 0;   // чьи орбиты и точки луч уже прошёл
int gDotDone = 0;
// в какое тело упёрся луч и на каком расстоянии (накопление кадров у вращающихся планет)
int gHitBody = -1;
float gHitDist = 0.0;

// поворот вектора вокруг оси k на угол a (Родригес)
vec3 BodyRot(vec3 v, vec3 k, float a) {
    float c = cos(a), s = sin(a);
    return v * c + cross(k, v) * s + k * dot(k, v) * (1.0 - c);
}

// Частота приходящего света к испущенной: доплер от скорости тела и красное
// смещение из ям дыры и самого тела.
float BodyFreq(int i, vec3 p, vec4 P, float E) {
    vec3 v = g_bodyV[i].xyz;
    float pot = 2.0 * g_bodyM[i].x / max(length(p - g_bodyP[i].xyz), g_bodyP[i].w);
    pot += g_bhOn * 2.0 * CONST_M / max(length(p), 2.2 * CONST_M);
    float ut = inversesqrt(max(1e-3, 1.0 - pot - dot(v, v)));
    return 1.0 / max(ut * (E - dot(P.xyz, v)), 1e-3);
}

// ---------- звёзды ----------

// Свет с единицы поверхности звезды (то же считает Bodies.h::StarRadiance).
vec3 StarLightCol(int j) {
    float T = g_bodyM[j].z;
    return KelvinToRgb(clamp(T, 1200.0, 40000.0)) * pow(clamp(T / 5800.0, 0.4, 5.0), 0.35) * 0.85 * g_bodyM[j].w;
}

// Как смотреть на звезду (поле «вид» у звезды): 0 - телескоп с узким фильтром
// (H-альфа, как на снимках Солнца: видна хромосфера, сетка, протуберанцы), 1 - глазом
// (белый диск, цвет по температуре).
bool StarFiltered(int i) { return BodyType(i) == BT_STAR && BodyLook(i) == 0; }

// Цвет в фильтре: яркость -> от тёмно-красного через оранжевый к жёлто-белому.
vec3 FilterRamp(float x) {
    x = max(x, 0.0);
    vec3 c = mix(vec3(0.3, 0.03, 0.0), vec3(0.95, 0.28, 0.02), smoothstep(0.0, 0.45, x));
    c = mix(c, vec3(1.0, 0.56, 0.08), smoothstep(0.35, 0.8, x));
    c = mix(c, vec3(1.0, 0.86, 0.4), smoothstep(0.75, 1.25, x));
    c = mix(c, vec3(1.0, 0.97, 0.88), smoothstep(1.2, 1.8, x));
    return c * (0.35 + 0.65 * min(x, 1.6));
}

// Палитра фильтра снята с Солнца. У других звёзд сдвигаем её к их температуре: красный
// карлик - багровый, голубой гигант - голубой, яркие места уходят в белый.
vec3 StarHue(int i, vec3 c) {
    float T = g_bodyM[i].z, w = clamp(abs(log(T / 5778.0)) * 3.5, 0.0, 1.0);
    if (w < 0.02) return c;
    vec3 kc = KelvinToRgb(clamp(T, 1500.0, 40000.0));
    // оттенок усиливаем: белая A, голубоватая B, синяя O должны отличаться
    kc = pow(kc, vec3(T < 7000.0 ? 3.0 : mix(0.7, 1.0, smoothstep(8000.0, 34000.0, T))));
    float L = dot(c, vec3(0.5, 0.4, 0.1));
    return mix(c, mix(kc / max(kc.r, kc.b), vec3(1.0), 0.75 * smoothstep(0.25, 1.1, L)) * L * 1.6, w);
}

// ---------- Солнце по снимкам SDO ----------
// g_sunMap - карта всей сферы, собранная из четырёх снимков SDO (май 2024, NASA):
// R - хромосфера в 304 А (корень из I/4, где 1 - средний уровень), G - фотосфера HMI
// (1 - фон, пятна темнее; *200/255). Потемнение к краю из снимков убрано.
// Ниже - активные области и волокна, найденные на этой карте (tools/sun_map).
#define SUN_NA 16
#define SUN_NF 5
const vec4 SUN_RC[21] = vec4[](
    vec4(-0.3655, 0.8870, 0.2821, 0.2792),
    vec4(0.0607, -0.9427, -0.3281, 0.1647),
    vec4(-0.8299, -0.4262, 0.3599, 0.1040),
    vec4(-0.7400, 0.6291, -0.2381, 0.1126),
    vec4(-0.4998, 0.8483, -0.1750, 0.0961),
    vec4(-0.5245, -0.6714, 0.5236, 0.0747),
    vec4(0.4910, -0.8587, 0.1466, 0.0876),
    vec4(0.3515, 0.9171, -0.1878, 0.0867),
    vec4(-0.7064, 0.5559, 0.4382, 0.0911),
    vec4(0.7152, -0.5358, 0.4487, 0.0481),
    vec4(0.5213, 0.8457, -0.1142, 0.0882),
    vec4(-0.4920, 0.7269, 0.4790, 0.0566),
    vec4(-0.7753, 0.4680, 0.4241, 0.0959),
    vec4(0.5545, -0.7385, 0.3836, 0.0608),
    vec4(0.8497, -0.1754, 0.4972, 0.0396),
    vec4(0.8802, -0.4391, 0.1801, 0.0331),
    vec4(0.6334, -0.0994, -0.7674, 0.0781),
    vec4(0.8974, -0.1392, -0.4188, 0.0900),
    vec4(-0.2311, -0.8615, 0.4522, 0.0663),
    vec4(0.9471, -0.0522, -0.3168, 0.0711),
    vec4(0.1486, 0.9667, -0.2082, 0.0876)
);
const vec4 SUN_RA[21] = vec4[](
    vec4(0.9089, 0.4055, -0.0975, 1.000),
    vec4(-0.9638, -0.1409, 0.2265, 1.000),
    vec4(-0.5517, 0.5318, -0.6425, 0.986),
    vec4(0.6278, 0.5190, -0.5801, 0.980),
    vec4(0.8230, 0.5281, 0.2093, 1.000),
    vec4(-0.8417, 0.3161, -0.4378, 0.699),
    vec4(-0.7708, -0.3498, 0.5324, 0.824),
    vec4(0.9174, -0.2975, 0.2643, 0.718),
    vec4(0.4880, -0.0658, 0.8703, 0.537),
    vec4(-0.6684, -0.7121, 0.2149, 0.655),
    vec4(-0.5146, 0.4182, 0.7485, 0.949),
    vec4(0.6452, 0.6739, -0.3599, 0.515),
    vec4(0.4040, -0.1485, 0.9026, 0.510),
    vec4(-0.7529, -0.6415, -0.1469, 0.486),
    vec4(-0.2979, -0.9378, 0.1784, 0.664),
    vec4(-0.4598, -0.6950, 0.5527, 0.470),
    vec4(-0.3706, -0.9096, -0.1880, 1.000),
    vec4(0.4385, 0.3873, 0.8110, 1.000),
    vec4(-0.7949, -0.1008, -0.5983, 1.000),
    vec4(-0.2416, -0.7657, -0.5961, 1.000),
    vec4(0.6602, 0.0597, 0.7487, 1.000)
);


// Спокойные протуберанцы (не из карты): живут минуты показа, иногда уходят в выброс.
#define STAR_NQ 6
#define STAR_NR (SUN_NA + SUN_NF + STAR_NQ)

#define DYN(n) min(n, g_bodyN * 1000 + 1)
// Часы плазмы: на Солнце арка живёт часами, при честной скорости всё стоит.
#define STAR_T (iTime * g_plasma)
struct SReg { vec3 c; vec3 ax; vec3 pe; float sep; float rate; float life; float flare; float sd; int kind; float erupt; };

vec3 StarE1(vec3 S) { return normalize(cross(S, abs(S.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))); }
// из осей карты (x - нулевая долгота, z - север) в оси звезды
vec3 SunMapDir(vec3 v, vec3 S) { vec3 e1 = StarE1(S); return v.x * e1 + v.y * cross(S, e1) + v.z * S; }
vec2 SunMapUV(vec3 q, vec3 S) {
    vec3 e1 = StarE1(S);
    float lon = atan(dot(q, cross(S, e1)), dot(q, e1));
    float lat = asin(clamp(dot(q, S), -1.0, 1.0));
    return vec2(lon / 6.2831853 + 0.5, 0.5 - lat / 3.14159265);
}

// kind 0 - активная область (с карты), 1 - волокно с карты, 2 - спокойный протуберанец
// У Солнца свои пятна, у каждой другой звезды - тот же настоящий рисунок, но повёрнутый,
// отражённый и с другим набором активных областей. x - поворот, y - знак широты, z - зерно, w - чужая ли
vec4 StarVar(int i) {
    float T = g_bodyM[i].z;
    if (abs(T - 5778.0) < 60.0) return vec4(0.0, 1.0, 0.0, 0.0);
    float s = floor(T * 0.1) + float(i) * 7.0;
    return vec4(6.2831853 * SeedU(s, 91.0), SeedU(s, 92.0) < 0.5 ? -1.0 : 1.0, s, 1.0);
}
// Горячее ~7500 K у звезды нет бурлящего слоя: ни пятен, ни петель, ни протуберанцев
float StarActive(int i) { return smoothstep(8000.0, 6900.0, g_bodyM[i].z); }
vec3 StarVarDir(vec3 v, vec3 S, vec4 va) { v -= S * dot(v, S) * (1.0 - va.y); return va.w > 0.5 ? BodyRot(v, S, va.x) : v; }

SReg StarRegion(int i, int k) {
    SReg r;
    vec3 S = g_bodyS[i].xyz;
    float sd = float(i) * 17.31 + float(k) * 3.713;
    r.flare = 0.0; r.erupt = 0.0;
    if (k < SUN_NA + SUN_NF) {
        r.kind = k < SUN_NA ? 0 : 1;
        r.c = normalize(SunMapDir(SUN_RC[k].xyz, S));
        vec3 a = normalize(SunMapDir(SUN_RA[k].xyz, S));
        // у волокна поперёк - ось пары полярностей, вдоль - само волокно
        r.ax = r.kind == 0 ? a : normalize(cross(a, r.c));
        vec4 va = StarVar(i);
        r.c = StarVarDir(r.c, S, va); r.ax = StarVarDir(r.ax, S, va);
        r.sep = r.kind == 0 ? clamp(SUN_RC[k].w * 0.6, 0.03, 0.075) : clamp(SUN_RC[k].w * 0.55, 0.06, 0.2);
        r.life = r.kind == 0 ? clamp(SUN_RA[k].w, 0.45, 1.0) : 1.0;
        if (r.kind == 1) r.life *= 0.45;
        if (va.w > 0.5) { float u = SeedU(va.z, 100.0 + float(k)); r.life *= step(r.kind == 1 ? 0.75 : 0.45, u); r.sep *= 0.6 + 0.9 * u; }
        r.sd = sd;
        if (r.kind == 0) {
            // вспышки: раз в пару минут в какой-нибудь области
            float T = 90.0 + 80.0 * SeedU(sd, 1.0);
            float tt = STAR_T / T + SeedU(sd, 2.0);
            float s2 = sd + floor(tt) * 7.137;
            float dtf = (fract(tt) - 0.3 - 0.4 * SeedU(s2, 9.0)) * T;
            if (SeedU(s2, 10.0) < 0.4) r.flare = smoothstep(-1.5, 0.0, dtf) * exp(-max(dtf, 0.0) / 10.0);
        }
    } else {
        r.kind = 2;
        float T = 150.0 + 120.0 * SeedU(sd, 1.0);
        float tt = STAR_T / T + SeedU(sd, 2.0);
        float ph = fract(tt);
        float s2 = sd + floor(tt) * 7.137 + StarVar(i).z * 0.173;
        r.sd = s2;
        float hemi = SeedU(s2, 5.0) < 0.5 ? -1.0 : 1.0;
        float lat = (0.25 + 0.8 * SeedU(s2, 4.0)) * hemi;
        float lon = 6.2831853 * SeedU(s2, 6.0);
        vec3 e1 = StarE1(S), e2 = cross(S, e1);
        r.c = cos(lat) * (cos(lon) * e1 + sin(lon) * e2) + sin(lat) * S;
        vec3 east = normalize(cross(S, r.c)), north = cross(r.c, east);
        float tilt = (SeedU(s2, 7.0) - 0.5) * 2.4;
        r.ax = normalize(east * cos(tilt) - north * sin(tilt));
        r.sep = 0.1 + 0.2 * SeedU(s2, 8.0);
        r.life = step(SeedU(s2, 3.0), StarVar(i).w > 0.5 ? 0.18 : 0.35) * smoothstep(0.0, 0.15, ph) * smoothstep(1.0, 0.8, ph);
        // треть протуберанцев в конце жизни срывается и улетает
        if (SeedU(s2, 11.0) < 0.35) {
            r.erupt = smoothstep(0.55, 1.0, ph);
            r.life = step(SeedU(s2, 3.0), StarVar(i).w > 0.5 ? 0.18 : 0.35) * smoothstep(0.0, 0.15, ph) * (1.0 - smoothstep(0.85, 1.0, ph));
        }
    }
    r.pe = cross(r.c, r.ax);
    float sl = dot(r.c, S);
    r.rate = 1.0 - 0.25 * sl * sl;
    return r;
}

// Поверхность звезды. fp - размер пикселя на поверхности в радиусах: мелочь, которую не
// различить, заменяем средним (иначе рябь).
vec3 StarSurface(int i, vec3 n, float mu, float g, float fp) {
    vec3 S = g_bodyS[i].xyz;
    float T = g_bodyM[i].z;
    bool wd = BodyType(i) == BT_WD;
    float lat = dot(n, S);
    vec3 q = BodyRot(n, S, -g_bodyS[i].w * (1.0 - 0.25 * lat * lat));
    vec3 o = SeedOff(float(i) * 3.7 + 1.0);
    float t = STAR_T * 0.02;
    bool filt = StarFiltered(i);
    vec4 va = StarVar(i);
    float actS = wd ? 0.0 : StarActive(i);
    vec2 uv = SunMapUV(StarVarDir(q, S, vec4(-va.x * va.y, va.yzw)), S);
    float lod = log2(max(fp / (6.2831853 / 4096.0), 1e-3));
    // у полюсов карта сходится в клин: там берём ровный средний уровень
    vec3 sm = textureLod(g_sunMap, uv, lod).rgb;
    float pol = smoothstep(0.90, 0.975, abs(lat));
    if (pol > 0.0) sm = mix(sm, textureLod(g_sunMap, vec2(0.5, uv.y < 0.5 ? 0.16 : 0.84), 7.0).rgb * (1.0 + 0.45 * GFbmL(GWarp(q * 26.0 + o, 0.8), 5, fp * 26.0)), pol);
    float I;
    if (filt) {
        float a = sm.r * sm.r * 4.0;
        // живая рябь поверх снимка: мелкие яркие точки сетки дрожат и перетекают
        float fl = GFbmL(GWarp(q * 260.0 + o + vec3(t * 3.0, 0.0, t * 2.0), 0.6), 4, fp * 260.0);
        a *= 1.0 + 0.22 * fl;
        // к краю смотрим вскользь: видны верхние, холодные слои - свет и рисунок гаснут вместе
        a = mix(0.9, a, 0.30 + 0.70 * sqrt(max(mu, 0.0)));
        I = a * (0.34 + 0.66 * pow(max(mu, 0.0), 0.55)) * 1.12;
        // у красного гиганта зёрна размером с четверть диска (Бетельгейзе, снимки VLTI)
        float Rst = g_bodyP[i].w;
        if (T < 4300.0 && (Rst > 7000.0 || (Rst > 3.5 && Rst < 60.0))) {
            float gc = GFbmL(GWarp(q * 1.5 + o + t * 0.2, 0.8) * 1.3, 5, fp * 2.0);
            I = mix(I, (0.30 + 0.70 * pow(max(mu, 0.0), 0.8)) * (0.82 + 1.25 * gc) * (0.9 + 0.12 * a), 0.80);
        }
        // холодные звёзды пятнистее; горячие гладкие: только потемнение к краю и слабые разводы
        if (T < 4200.0) I *= mix(1.0, 0.45 + 0.9 * smoothstep(-0.35, 0.25, GFbmL(q * 3.0 + o, 4, fp * 3.0)), smoothstep(4200.0, 3300.0, T));
        float calm = (0.10 + 1.02 * pow(max(mu, 0.0), 0.85)) * (1.0 + 0.10 * GFbmL(GWarp(q * 5.0 + o + t * 0.3, 0.8), 5, fp * 5.0) + 0.05 * fl);
        // железная зона горячих звёзд бурлит под поверхностью: крупные вихри и мелкая зернь,
        // к краю контраст гаснет вместе со светом
        vec3 qh = GWarp(q * 3.2 + o + vec3(0.0, t * 0.4, 0.0), 1.3);
        float hv = GFbmL(qh * 2.0, 6, fp * 7.0), hr = 1.0 - abs(GFbmL(qh * 3.5 + 7.0, 5, fp * 11.0));
        float hg = GFbmL(GWarp(q * 38.0 + o, 0.9), 4, fp * 38.0);
        vec2 wh = Worley3(GWarp(q * 24.0 + o + vec3(0.0, t * 0.8, 0.0), 0.9));
        float cel = smoothstep(0.02, 0.32, wh.y - wh.x);
        calm *= 1.0 + (0.42 * hv + 0.30 * (hr - 0.80) + 0.16 * hg + 0.09 * (cel - 0.7)) * (0.25 + 0.75 * mu);
        calm *= 0.86;
        // быстрое вращение: у экватора тяжесть слабее, он темнее полюсов (фон Цейпель, Вега)
        calm *= 1.12 - 0.34 * (1.0 - lat * lat) * (0.4 + 0.6 * SeedU(va.z, 95.0));
        I = mix(calm, I, actS);
    } else {
        float hm = sm.g * 255.0 / 200.0;
        // грануляция (зёрна ~1000 км): светлые ячейки и тёмные дорожки
        float gs = wd ? 30.0 : 520.0;
        vec2 wg = Worley3(q * gs + o + vec3(0.0, t * 6.0, 0.0));
        if (wd) wg = vec2(0.0, 0.17);          // у белого карлика зёрен с такого расстояния не видно
        float gran = 0.84 + 0.24 * smoothstep(0.0, 0.3, wg.y - wg.x) - 0.08 * wg.x;
        gran = mix(1.0, gran, smoothstep(2.5 / gs, 0.6 / gs, fp));
        I = (wd ? 1.0 : hm) * gran;
        // факелы у края: светлые поля вокруг групп, видны ближе к лимбу
        if (!wd) I += (1.0 - mu) * 0.5 * smoothstep(1.4, 2.4, sm.r * sm.r * 4.0);
    }
    if (!wd && g_bodyF[i].z > 0.0) {
        // ленты вспышек - по обе стороны от линии раздела полярностей
        for (int k = 0; k < SUN_NA; k++) {
            SReg rg = StarRegion(i, k);
            if (rg.flare < 0.01) continue;
            vec3 qk = BodyRot(n, S, -g_bodyS[i].w * rg.rate);
            vec3 dv = qk - rg.c;
            float x = dot(dv, rg.ax) / rg.sep, y = dot(dv, rg.pe) / rg.sep;
            float rib = exp(-pow((abs(x) - 0.25) / 0.08, 2.0)) * exp(-y * y / 0.4) * (0.6 + 0.4 * GNoise(qk * 300.0 + rg.sd)) * actS;
            I += (filt ? 3.0 : 0.3) * rib * rg.flare;
        }
    }
    float lum = pow(clamp(T / 5800.0, 0.4, 5.0), 0.35);
    vec3 col;
    if (filt) {
        col = FilterRamp(pow(max(I, 0.0), 1.25) * 0.52);
        col = StarHue(i, col);
    } else {
        // потемнение к краю: у Солнца u ~ 0.6 в видимом свете; цвет по температуре
        float limb = 1.0 - (wd ? 0.80 : 0.6) * (1.0 - sqrt(max(mu, 0.0)));
        // пульсации белого карлика (ZZ Кита): тёплые и холодные области в пол-диска
        if (wd) limb *= 1.0 + 0.30 * GFbmL(GWarp(q * 1.7 + o + t * 0.1, 0.9) * 1.4, 5, fp * 2.4) + 0.10 * GFbmL(q * 30.0 + o, 3, fp * 30.0);
        float Tl = T * pow(max(I, 0.05), 0.25);
        col = KelvinToRgb(clamp(Tl * g, 1200.0, 40000.0)) * I * limb;
        col *= mix(vec3(1.0, 0.85, 0.7), vec3(1.0), sqrt(max(mu, 0.0)));
    }
    // у белого карлика своя экспозиция: яркость на единицу площади огромная, в общей он
    // выжигался в ровный круг без потемнения к краю
    if (wd) col *= min(1.0, 0.80 / max(lum * 0.85 * g_bodyM[i].w * g_exposure, 1e-6));
    return max(col, 0.0) * lum * pow(g, 1.5) * 0.85 * g_bodyM[i].w * g_bodyC[i].rgb;
}

// ---------- арки плазмы ----------

// Ближайшая к лучу o + d t точка отрезка P0-P1: x - квадрат расстояния, y - где на отрезке,
// z - где на луче, w - смещение поперёк (со знаком). sn - синус угла луча и отрезка.
vec4 SegNear(vec3 o, vec3 d, vec3 P0, vec3 P1, out float sn) {
    vec3 E = P1 - P0;
    float el2 = dot(E, E);
    vec3 r = o - P0;
    float b = dot(d, E), c = dot(d, r), e = dot(E, r);
    float den = el2 - b * b;
    float s = clamp(den > 1e-7 * el2 ? (e - b * c) / den : 0.5, 0.0, 1.0);
    vec3 ps = P0 + E * s;
    float t = dot(ps - o, d);
    vec3 pv = o + d * t - ps;
    sn = max(sqrt(max(1.0 - b * b / el2, 0.0)), 0.05);
    return vec4(dot(pv, pv), s, t, dot(pv, normalize(cross(d, E) + 1e-9)));
}

// Гауссова трубка: сколько её луч проходит (в толщинах w) - ядро (x) и ореол втрое шире (y).
// Вдоль луча через erf: за краем диска и у конца шага без ступенек.
vec2 TubeColumn(vec4 nr, float sn, float w, float tEnd) {
    float sig = w / sn;
    float t = nr.z;
    float part = 0.5 * (LayerErf((tEnd - t) / sig) - LayerErf(-t / sig));
    float partH = 0.5 * (LayerErf((tEnd - t) / (3.0 * sig)) - LayerErf(-t / (3.0 * sig)));
    return vec2(exp(-nr.x / (w * w)) * part, 3.0 * exp(-nr.x / (9.0 * w * w)) * partH) * 1.7724539 / sn;
}

// Точка петли: дуга-полуэллипс от A до B (th от 0 до пи), плюс смещение нити вокруг оси:
// rad - на сколько, ang - под каким углом (для перекрученного жгута).
vec3 LoopPt(vec3 mc, vec3 bl, vec3 up, vec3 nrm, float hgt, float th, float rad, float ang) {
    vec3 P = mc - bl * cos(th) + up * (hgt * sin(th));
    if (rad <= 0.0) return P;
    vec3 T = normalize(bl * sin(th) + up * (hgt * cos(th)));
    vec3 R2 = cross(T, nrm);
    return P + rad * (cos(ang) * nrm + sin(ang) * R2);
}

// Ближайшая к лучу точка нити (по половинам: луч может пройти сквозь обе ноги).
// Возвращает столб (ядро, ореол); sAt - где на нити ярче всего (0..1), csAt - поперёк.
vec2 StrandColumn(vec3 o, vec3 d, float tEnd, vec3 mc, vec3 bl, vec3 up, vec3 nrm, float hgt, float w,
                  float rad, float tw, float ph, out float sAt, out float csAt) {
    vec2 col = vec2(0.0);
    float best = 0.0;
    sAt = 0.5; csAt = 0.0;
    for (int hf = 0; hf < 2; hf++) {
        vec4 nb = vec4(1e9, 0.0, 0.0, 0.0);
        float snb = 1.0, mb = 0.0;
        float th0 = 3.14159265 * float(hf * 6) / 12.0;
        vec3 P0 = LoopPt(mc, bl, up, nrm, hgt, th0, rad, ph + tw * th0);
        for (int m = 1; m <= 6; m++) {
            float th = 3.14159265 * float(hf * 6 + m) / 12.0;
            vec3 P1 = LoopPt(mc, bl, up, nrm, hgt, th, rad, ph + tw * th);
            float sn;
            vec4 nr = SegNear(o, d, P0, P1, sn);
            if (nr.x < nb.x) { nb = nr; snb = sn; mb = float(hf * 6 + m - 1); }
            P0 = P1;
        }
        if (nb.x > 16.0 * w * w) continue;
        vec2 cc = TubeColumn(nb, snb, w, tEnd);
        col += cc;
        if (cc.y > best) { best = cc.y; sAt = (mb + nb.y) / 12.0; csAt = nb.w / w; }
    }
    return col;
}

// Цвет плазмы по яркости x (как раскраска снимков 304): слабое - тёмно-рыжее, плотное -
// оранжевое, ядра - жёлто-белые. Ноль - чёрный.
vec3 PlasmaRamp(float x) {
    x = max(x, 0.0);
    vec3 c = mix(vec3(0.5, 0.06, 0.0), vec3(1.0, 0.32, 0.03), smoothstep(0.0, 0.5, x));
    c = mix(c, vec3(1.0, 0.62, 0.12), smoothstep(0.4, 1.0, x));
    c = mix(c, vec3(1.0, 0.88, 0.5), smoothstep(0.9, 1.8, x));
    c = mix(c, vec3(1.0, 0.97, 0.9), smoothstep(1.6, 3.0, x));
    return c * x;
}

// Арки и протуберанцы над звездой на отрезке луча [0, segEnd]. Свет добавляется к Result;
// протуберанцы ещё и закрывают то, что за ними (alpha).
vec4 StarLoops(int i, vec4 Result, vec3 A, vec3 Dn, float segEnd) {
    if (BodyType(i) != BT_STAR || g_bodyF[i].z <= 0.0 || StarActive(i) <= 0.0) return Result;
    vec3 C = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    vec3 S = g_bodyS[i].xyz;
    float act = clamp(g_bodyF[i].z / 0.35, 0.0, 2.0);
    act *= smoothstep(0.24, 0.45, R / max(length(C - gCamPos), 1e-6));   // мельче - выглядят бородавками
    if (act <= 0.0) return Result;
    bool filt = StarFiltered(i);
    float T = g_bodyM[i].z;
    float lum = pow(clamp(T / 5800.0, 0.4, 5.0), 0.35);
    vec3 scale = lum * 0.85 * g_bodyM[i].w * g_bodyC[i].rgb * min(g_exposure, 4.0);
    float tEnd = segEnd / R;
    float Ih = 0.0, Ip = 0.0, Ig = 0.0, tauAll = 0.0;
    for (int k = 0; k < STAR_NR; k++) {
        SReg rg = StarRegion(i, k);
        if (rg.life <= 0.001) continue;
        float rot = -g_bodyS[i].w * rg.rate;
        vec3 o = BodyRot((A - C) / R, S, rot);
        vec3 d = BodyRot(Dn, S, rot);
        float grow = 1.0 + 2.5 * rg.erupt * rg.erupt;
        float hmax = (rg.kind == 0 ? rg.sep * 2.6 : rg.sep * 1.0) * grow;
        vec3 cb = rg.c * (1.0 + 0.5 * hmax);
        float rb = (rg.kind == 0 ? rg.sep * 2.4 : rg.sep * 1.2) * grow + 0.6 * hmax + 0.03;
        vec3 oc = o - cb;
        float bq = dot(oc, d), cq = dot(oc, oc) - rb * rb;
        float disc = bq * bq - cq;
        if (disc < 0.0) continue;
        float sq = sqrt(disc);
        if (-bq - sq > tEnd || -bq + sq < 0.0) continue;
        if (rg.kind == 0) {
            // светящаяся дымка над областью (горячий газ между петлями)
            vec3 gc = rg.c * (1.0 + 0.7 * rg.sep);
            float tg = clamp(dot(gc - o, d), 0.0, tEnd);
            vec3 pg = o + d * tg - gc;
            float gs = 1.1 * rg.sep;
            Ig += exp(-dot(pg, pg) / (gs * gs)) * gs * rg.life * (1.0 + 2.0 * rg.flare);
            // пучок тонких петель: внутренние низкие, внешние высокие и тусклее.
            // Каждая нить живёт своё время: зажигается, светит, гаснет - аркада живая.
            float lean0 = (SeedU(rg.sd, 59.0) - 0.5) * 0.6;
            for (int j = 0; j < 14; j++) {
                float fj = float(j);
                float Tj = 25.0 + 30.0 * SeedU(rg.sd, 150.0 + fj);
                float tj = STAR_T / Tj + SeedU(rg.sd, 160.0 + fj);
                float ss = rg.sd + fj * 1.37 + floor(tj) * 5.13;
                float pj = fract(tj);
                float lifej = smoothstep(0.0, 0.2, pj) * smoothstep(1.0, 0.7, pj);
                if (lifej < 0.01) continue;
                float u1 = SeedU(ss, 1.0), u2 = SeedU(ss, 2.0), u3 = SeedU(ss, 3.0), u4 = SeedU(ss, 4.0);
                bool fan = j >= 11;
                float f = fan ? 1.0 + 0.5 * u1 : 0.25 + 0.85 * (fj / 10.0) + 0.12 * (u1 - 0.5);
                float off = (u4 - 0.5) * 1.4;
                vec3 PA = normalize(rg.c + rg.sep * (-rg.ax * f + rg.pe * off * 0.6));
                vec3 PB = normalize(rg.c + rg.sep * (rg.ax * f * (0.85 + 0.3 * u2) + rg.pe * (off * 0.6 + 0.3 * (u3 - 0.5))));
                float hgt = 0.5 * length(PB - PA) * (fan ? 1.05 + 0.4 * u3 : 0.65 + 0.45 * u3);
                float w = fan ? 0.0012 + 0.0009 * u2 : 0.0009 + 0.0011 * u2;
                float lean = lean0 + (u3 - 0.5) * 0.25;
                // петля качается и дышит: поле под ней всё время перестраивается
                lean += 0.16 * sin(STAR_T * (0.22 + 0.2 * u4) + 6.28 * u2);
                hgt *= 1.0 + 0.10 * sin(STAR_T * (0.17 + 0.15 * u1) + 6.28 * u3) + 0.25 * (pj - 0.3);
                vec3 mc = 0.5 * (PA + PB), bl = 0.5 * (PB - PA);
                vec3 M = normalize(PA + PB), bn = normalize(bl);
                vec3 up = M * cos(lean) + cross(bn, M) * sin(lean);
                // мимо нити - не считаем
                vec3 sc = mc + up * (0.5 * hgt) - o;
                float sr = max(length(bl), hgt) + 4.0 * w;
                float stc = dot(sc, d);
                if (dot(sc, sc) - stc * stc > sr * sr) continue;
                vec3 nrm = normalize(cross(bn, up));
                float sAt, csAt;
                vec2 col = StrandColumn(o, d, tEnd, mc, bl, up, nrm, hgt, w, 0.0, 0.0, 0.0, sAt, csAt);
                if (col.y < 1e-4) continue;
                // по нити сгустками течёт плазма; основания ярче; внутри - волокна
                float v = 0.05 + 0.08 * u1;
                float blob = 0.5 + 0.5 * sin(6.2831853 * (sAt * (2.0 + 3.0 * u4) - STAR_T * v) + fj);
                float foot = exp(-min(sAt, 1.0 - sAt) * 8.0);
                float fib = 0.6 + 0.4 * smoothstep(-0.5, 0.5, GNoise(vec3(csAt * 2.2, sAt * 3.0 + fj * 3.1, ss)));
                // настоящая петля светится кусками: где плазмы больше
                float patch = 0.35 + 0.9 * smoothstep(-0.45, 0.55, GNoise(vec3(sAt * 4.0, ss, STAR_T * 0.04)));
                float I = (0.55 + 0.6 * blob * blob + 0.7 * foot) * fib * patch * (fan ? 0.45 : 1.0);
                Ih += (col.x * I * 0.42 + col.y * 0.13) * lifej * rg.life * (1.0 + 2.5 * rg.flare);
            }
        }
        // протуберанец: перекрученный жгут из нитей над линией раздела полярностей
        bool prom = rg.kind != 0 || SeedU(rg.sd, 70.0) < 0.10;
        if (!prom) continue;
        {
            float u1 = SeedU(rg.sd, 21.0), u2 = SeedU(rg.sd, 31.0), u3 = SeedU(rg.sd, 41.0);
            float L = rg.kind == 0 ? rg.sep * (1.0 + 0.5 * u1) : rg.sep;
            vec3 PA = normalize(rg.c - rg.pe * L), PB = normalize(rg.c + rg.pe * L);
            float hgt = L * (rg.kind == 0 ? 0.55 + 0.4 * u2 : 0.5 + 0.55 * u2) * grow;
            float W = (rg.kind == 0 ? 0.006 : 0.009) * (0.8 + 0.5 * u3) * (1.0 + 1.5 * rg.erupt);
            float lean = (SeedU(rg.sd, 61.0) - 0.5) * 0.6 + 0.10 * sin(STAR_T * 0.13 + 6.28 * u1);
            hgt *= 1.0 + 0.07 * sin(STAR_T * 0.10 + 6.28 * u3);
            vec3 mc = 0.5 * (PA + PB), bl = 0.5 * (PB - PA);
            vec3 M = normalize(PA + PB), bn = normalize(bl);
            vec3 up = M * cos(lean) + cross(bn, M) * sin(lean);
            // при выбросе арка ещё и отрывается от поверхности
            mc += M * (rg.erupt * rg.erupt * L * 0.8);
            vec3 nrm = normalize(cross(bn, up));
            float tau = 0.0, Ipr = 0.0;
            // Объёмный протуберанец: идём по лучу сквозь облако. Ось арки искажена
            // шумом (настоящие не ровные), толщина растёт к вершине, плазма лежит
            // клочьями и медленно стекает по ногам. Под аркой висит рваная завеса из
            // вертикальных прядей. Края мягкие: свет плотной части рассеивается вокруг.
            float a = length(bl);
            vec3 pc = mc + up * (0.45 * hgt);
            float rB = max(a, hgt) * 1.15 + 6.0 * W;
            vec3 oc2 = o - pc;
            float b2 = dot(oc2, d), c2 = dot(oc2, oc2) - rB * rB, h2 = b2 * b2 - c2;
            if (h2 > 0.0) {
                float sq2 = sqrt(h2);
                float t0 = max(-b2 - sq2, 0.0), t1 = min(-b2 + sq2, tEnd);
                if (t1 > t0) {
                    const int NS = 40;
                    float dt = (t1 - t0) / float(NS);
                    float jit = 0.5 + 0.35 * (fract(sin(dot(d.xy + o.zx, vec2(12.9898, 78.233))) * 43758.5453) - 0.5);
                    float sc = 1.0 / max(a, 1e-3);
                    float flow = STAR_T * 0.02;
                    float Tr = 1.0;
                    for (int m = 0; m < NS; m++) {
                        vec3 X = o + d * (t0 + (float(m) + jit) * dt) - mc;
                        // крупная кривизна оси и мелкая рябь
                        vec3 Xs = X * sc;
                        vec3 wv = vec3(GNoise(Xs * 1.6 + rg.sd), GNoise(Xs * 1.6 + rg.sd + 4.3), GNoise(Xs * 1.6 + rg.sd + 8.9));
                        X += wv * (0.09 * a) + vec3(GNoise(Xs * 7.0 + rg.sd + 2.0), GNoise(Xs * 7.0 + rg.sd + 6.0), 0.0) * (1.6 * W);
                        float u = dot(X, bn) / a, v = dot(X, up) / hgt, z = dot(X, nrm);
                        if (v < -0.04) continue;
                        float re = length(vec2(u, v));
                        float th = atan(max(v, 0.0), -u);              // 0..пи вдоль арки
                        float sA = th / 3.14159265;
                        float rad = mix(a, hgt, clamp(v / max(re, 1e-3), 0.0, 1.0));
                        float dr = (re - 1.0) * rad;
                        // толщина: у ног тоньше, на вершине пухлее
                        float wS = W * (1.4 + 2.4 * sin(3.14159265 * sA)) * (1.0 + 1.2 * rg.erupt);
                        float core = exp(-(dr * dr + z * z) / (wS * wS));
                        // клочья: плазма течёт вниз по обеим ногам
                        float down = min(sA, 1.0 - sA);
                        vec3 cq = vec3(sA * 9.0, dr / wS * 0.7, z / wS * 0.7) + vec3(0.0, 0.0, rg.sd);
                        cq.x += (sA < 0.5 ? 1.0 : -1.0) * flow * 9.0;
                        float clump = GNoise(cq) * 0.6 + GNoise(cq * 2.3 + 5.0) * 0.3 + GNoise(cq * 5.1 + 9.0) * 0.15;
                        float dens = core * (0.08 + 0.92 * smoothstep(-0.45, 0.5, clump) * smoothstep(-0.45, 0.5, clump)) * (0.7 + 0.6 * exp(-down * 6.0));
                        // завеса под аркой: тонкие вертикальные пряди в плоскости арки
                        if (re < 1.0) {
                            float sw = W * 2.2;
                            float strands = GNoise(vec3(u * a * 220.0, v * 3.0 + flow * 6.0, rg.sd + 1.0));
                            strands = smoothstep(0.0, 0.8, strands) + 0.35 * smoothstep(-0.3, 0.5, GNoise(vec3(u * a * 60.0, v * 1.5, rg.sd + 3.0)));
                            float holes = smoothstep(-0.3, 0.35, GNoise(vec3(u * 4.0, v * 3.0, rg.sd + flow)));
                            float body = smoothstep(1.0, 0.7, re) * smoothstep(-0.04, 0.1, v);
                            dens += 0.7 * body * strands * holes * exp(-z * z / (sw * sw)) * (0.4 + 0.6 * re);
                        }
                        // плотная плазма горячее и ярче, рыхлая - тусклее
                        float e = dens * (0.7 + 0.6 * dens);
                        Ipr += Tr * e * dt / W * 0.3;
                        float dtau = dens * dt / W * 0.18;
                        tau += dtau;
                        Tr *= exp(-dtau);
                        if (Tr < 0.02) break;
                    }
                    // мягкое свечение вокруг: рассеянный свет плотной части
                    vec3 gq = pc - o;
                    float tq = clamp(dot(gq, d), 0.0, tEnd);
                    vec3 pq = o + d * tq - pc;
                    float gr = max(a, hgt) * 0.9;
                    Ipr += 0.12 * exp(-dot(pq, pq) / (gr * gr)) * gr / W * 0.05;
                }
            }
            float lf = rg.life * act;
            Ip += Ipr * lf;
            // волокно с карты на диске уже тёмное - не темним второй раз
            tauAll += tau * lf * (rg.kind == 1 ? 0.35 : 1.0);
        }
    }
    vec3 em;
    if (filt) em = StarHue(i, PlasmaRamp(Ip * 0.60) + PlasmaRamp(Ih * 0.30) * vec3(1.0, 1.05, 1.15) + PlasmaRamp(Ig * 0.5) * 0.6);
    else em = (vec3(1.0, 0.36, 0.45) * Ip * 0.3 + vec3(1.0, 0.6, 0.65) * Ih * 0.12 + vec3(1.0, 0.8, 0.7) * Ig * 0.04);
    Result.rgb += (1.0 - Result.a) * em * act * scale;
    Result.a += (1.0 - Result.a) * (1.0 - exp(-tauAll));
    return Result;
}

// Край звезды: хромосфера с рваной бахромой спикул и слабая корона с лучами-стримерами.
// Считается сразу по прицельному расстоянию луча, без выборок.
vec3 StarLimb(int i, vec3 A, vec3 Dn, float segEnd) {
    float k = g_bodyF[i].z;
    if (k <= 0.0) return vec3(0.0);
    vec3 C = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    float tcu = dot(C - A, Dn);
    if (tcu < 0.0 || tcu > segEnd) return vec3(0.0);
    vec3 pc = A + Dn * tcu - C;
    float b = length(pc) / R;
    if (b < 1.0) return vec3(0.0);
    float x = b - 1.0;
    if (x > 3.0) return vec3(0.0);
    vec3 S = g_bodyS[i].xyz;
    vec3 nd = BodyRot(pc / (b * R), S, -g_bodyS[i].w);
    // спикулы: иглы плазмы, у каждой своя высота, бегают вверх-вниз
    float sp = 0.5 + 0.5 * GNoise(nd * 420.0 + vec3(0.0, 0.0, STAR_T * 0.15));
    float sp2 = 0.5 + 0.5 * GNoise(nd * 1300.0 + vec3(STAR_T * 0.3, 0.0, 0.0));
    k *= mix(0.45, 1.0, StarActive(i));
    float hc = 0.0018 + 0.0055 * sp * sp + 0.002 * sp2;
    // кайма неровная: над активными местами выше и ярче, над спокойными почти не видна
    float act = smoothstep(-0.15, 0.55, GNoise(nd * 3.4 + 2.0) + 0.5 * GNoise(nd * 9.0));
    float chrom = exp(-x / (hc * (0.6 + 0.9 * act))) * (0.10 + 0.55 * act);
    chrom *= StarActive(i);
    // корона: стримеры над поясами активности, у полюсов - тонкие лучи
    float lat = dot(nd, S);
    float str = 0.5 + 0.5 * GNoise(vec3(nd.xz * 2.5, lat * 1.5) + vec3(7.0, 7.0 + STAR_T * 0.012, 7.0));
    str = mix(str, 0.3 + 0.7 * pow(0.5 + 0.5 * GNoise(nd * 18.0), 3.0), smoothstep(0.6, 0.85, abs(lat)));
    float corona = exp(-x / (0.12 + 0.3 * str)) * 0.05 * (0.5 + str);
    // по лучам короны наружу бегут сгустки солнечного ветра
    float puff = GFbmL(vec3(nd * 7.0) + nd * (log(1.0 + 9.0 * x) * 2.2 - STAR_T * 0.05), 3, 0.0);
    corona *= max(0.25, 1.0 + 1.1 * puff) * mix(0.15, 1.0, StarActive(i));
    vec3 c;
    // горячая звезда вместо петель дует ветром: широкое ровное сияние
    corona += (1.0 - StarActive(i)) * (0.025 * exp(-x / 0.05) + 0.045 * exp(-x / 0.22) + 0.02 * exp(-x / 0.8)) * 0.55;
    if (StarFiltered(i)) c = StarHue(i, vec3(1.0, 0.32, 0.06) * chrom * 0.9 + vec3(1.0, 0.45, 0.15) * corona);
    else {
        vec3 kc = KelvinToRgb(clamp(g_bodyM[i].z, 1500.0, 40000.0));
        // глазом хромосфера видна только розовой каймой
        c = vec3(1.0, 0.42, 0.5) * chrom * 0.12 + kc * corona * 1.5;
    }
    float lum = pow(clamp(g_bodyM[i].z / 5800.0, 0.4, 5.0), 0.35);
    return c * (k / 0.35) * lum * 0.85 * g_bodyM[i].w * g_bodyC[i].rgb;
}

// Издалека звезда - слепящая точка: свет рассеивается в глазу и объективе и спадает от неё
// плавно, как 1/a^2, без лучей и без края. Чем дальше звезда, тем слабее и уже это сияние.
// Пока диск крупный - ничего не добавляем. Свет идёт в слой компактных источников.
vec3 StarGlare(int i, vec3 A, vec3 Dn, float segEnd) {
    vec3 C = g_bodyP[i].xyz;
    float R = g_bodyP[i].w, D = length(C - gCamPos), aR = R / max(D, 1e-6);
    float g = smoothstep(14.0 * gPixAng, 3.0 * gPixAng, aR);
    if (g <= 0.0) return vec3(0.0);
    float tcu = dot(C - A, Dn);
    bool hit = tcu > segEnd && length(A + Dn * segEnd - C) < 1.02 * R;
    if (tcu < 0.0 || (tcu > segEnd && !hit)) return vec3(0.0);
    float a = length(A + Dn * tcu - C) / D;
    if (a > 0.25) return vec3(0.0);
    float s = max(aR, 0.9 * gPixAng), x = a / s;
    float flux = pow(aR * aR / 2.2e-5, 0.30);          // 1 - Солнце с орбиты Земли
    float core = 30.0 * exp(-x * x * 1.3);
    float q = a / (0.0045 + s), aur = 1.5 / (1.0 + q * q) + 0.05 * exp(-a / 0.05);
    aur *= clamp(flux, 0.0, 1.5) * smoothstep(0.25, 0.0, a);
    vec3 kc = KelvinToRgb(clamp(g_bodyM[i].z, 1500.0, 40000.0));
    return (mix(kc, vec3(1.0), 0.6) * core + mix(kc, vec3(1.0), 0.15) * aur) * g;
}

// ---------- пульсары ----------

// Поверхность нейтронной звезды: плотная горячая плазма с медленными течениями, к краю
// темнее (атмосфера звезды). На магнитных полюсах горячие шапки - сюда частицы из
// магнитосферы бьют в кору. У магнетара кора разбита на плиты, по швам слабо светится
// (звездотрясения). Всё вращается вместе со звездой.
vec3 PulsarSurface(int i, vec3 n, float mu, float g) {
    vec3 M = g_bodyG[i].xyz;
    vec3 S = g_bodyS[i].xyz;
    bool mag = BodyType(i) == BT_MAGNETAR;
    // Верхний слой нейтронной звезды - плазма в миллион градусов, прижатая полем.
    // Если оборот быстрее 0.3 с, глаз видит только усреднённое по кругу - узор не крутим
    // (иначе он мелькал бы полосами), при медленном показе крутится вместе со звездой.
    float ph = g_bodyX[i].x >= 0.3 ? g_bodyS[i].w : 0.0;
    vec3 q = BodyRot(n, S, -ph);
    float t = iTime;
    // тепло идёт вдоль поля: полюса горячее, у магнитного экватора тёмный пояс
    float cm = dot(n, M);
    float c2 = cm * cm;
    float Tm = pow(c2 + 0.12 * (1.0 - c2), 0.25);
    float th = acos(clamp(abs(cm), 0.0, 1.0));
    // течения плазмы: вихри вдоль поля, быстро перетекают
    vec3 flow = GWarp(q * 2.6 + vec3(0.0, t * 0.12, t * 0.07), 1.1);
    float f = GFbm(flow * 2.2, 6);
    // яркие жгуты - токи вдоль силовых линий
    float vein = max(1.0 - abs(GNoise(GWarp(q * 4.5 + vec3(t * 0.2, 0.0, 0.0), 0.7))), 0.0);   // шум бывает чуть больше 1
    vein = pow(vein, 9.0);
    float vein2 = pow(max(1.0 - abs(GNoise(flow * 7.0 + 3.0)), 0.0), 12.0);
    // ячейки конвекции в плазме
    vec2 wc = Worley3(flow * 5.0);
    float cell = smoothstep(0.0, 0.3, wc.y - wc.x);
    // основа - сама плазма (перепады мягкие), жгуты - тонкие и не ярче шапок
    float I = Tm * (0.62 + 0.30 * f + 0.05 * cell) + (mag ? 0.04 : 0.09) * vein + (mag ? 0.03 : 0.05) * vein2;
    if (mag) {
        // у магнетара поле закручено: жгуты вытянуты вдоль широт
        vec3 e1 = normalize(cross(S, abs(S.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
        float la = asin(clamp(dot(q, S), -1.0, 1.0)), lo = atan(dot(q, cross(S, e1)), dot(q, e1));
        float tw = la * 5.0 + 0.9 * sin(lo + la * 2.0);
        float twist = pow(max(1.0 - abs(GNoise(vec3(cos(lo) * 1.2, sin(lo) * 1.2, tw * 3.0) + vec3(0.0, 0.0, t * 0.15))), 0.0), 6.0);
        I += 0.04 * twist;
    }
    // горячие шапки там, где в кору бьют частицы из магнитосферы
    I += 0.75 * exp(-th * th / 0.018) * (0.8 + 0.2 * GNoise(q * 20.0 + t));
    // плотная атмосфера светится и с краю: мягкое потемнение, центр ярче
    I *= 0.40 + 0.60 * pow(max(mu, 0.0), 0.55);
    // маяк: когда луч смотрит на нас, звезда вспыхивает
    I *= 1.0 + 1.2 * g_bodyX[i].y;
    vec3 c0 = mag ? vec3(0.16, 0.06, 0.55) : vec3(0.04, 0.16, 0.62);
    vec3 c1 = mag ? vec3(0.50, 0.32, 1.0) : vec3(0.22, 0.55, 1.0);
    vec3 c2c = mag ? vec3(0.86, 0.74, 1.0) : vec3(0.66, 0.88, 1.0);
    vec3 c3 = vec3(0.96, 0.98, 1.0);
    if (mag) {
        // кора треснула под полем в сто триллионов гаусс: по швам плит светится недра,
        // после звездотрясения шов разгорается и остывает
        vec3 qc = GWarp(q * 2.4, 0.35);
        vec2 pl = Worley3(qc);
        float seam = 1.0 - smoothstep(0.0, 0.012 + 0.030 * (0.5 + 0.5 * GNoise(q * 9.0)), pl.y - pl.x);
        float hot = 0.5 + 0.5 * GNoise(q * 1.7 + vec3(0.0, t * 0.25, 5.0));
        hot = smoothstep(0.45, 0.85, hot);
        I += seam * 0.05 * hot + 0.05 * hot;
    }
    I *= mag ? 0.95 : 1.12;
    vec3 col = mix(c0, c1, smoothstep(0.15, 0.55, I));
    col = mix(col, c2c, smoothstep(0.5, 0.95, I));
    col = mix(col, c3, smoothstep(0.9, 1.5, I));
    // середина диска слепит: туда смотрит самый горячий слой
    col = mix(col, c3, 0.22 * mu * mu * smoothstep(0.3, 0.9, I));
    col *= 0.5 + 1.3 * min(I, 2.0);
    return col * pow(g, 1.5) * g_bodyM[i].w * g_bodyC[i].rgb;
}

// Пульсар: магнитосфера (плазма вдоль линий диполя), туманность ветра (кольцо, тор и
// струи вдоль оси вращения, как у Крабовидной).
vec3 PulsarGlow(int i, vec3 d, float r) {
    float R = g_bodyP[i].w;
    vec3 M = g_bodyG[i].xyz, S = g_bodyS[i].xyz;
    bool mag = BodyType(i) == BT_MAGNETAR;
    float Lb = g_bodyG[i].w;
    vec3 col = vec3(0.0);
    float t = iTime;

    // магнитосфера: на линии поля L = r / sin^2(theta) постоянно. Шум по (L, долгота)
    // одинаков вдоль всей линии - получаются волокна, которые идут за полем.
    float Lmax = (mag ? 9.0 : 5.5) * R;
    if (r < Lmax && g_bodyF[i].x > 0.0) {
        float ct = dot(d, M) / r;
        float s2 = max(1.0 - ct * ct, 1e-3);
        float L = r / s2;
        if (L > 1.05 * R && L < 1.6 * Lmax) {
            vec3 e1 = cross(S, M);
            if (dot(e1, e1) < 1e-4) e1 = cross(abs(M.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), M);
            e1 = normalize(e1);
            vec3 e2 = cross(M, e1);
            float ph = atan(dot(d, e2), dot(d, e1));
            vec3 fl = vec3(cos(ph) * 2.2, sin(ph) * 2.2, L / R * 0.9);
            float strand = 0.5 + 0.5 * GNoise(fl * 2.0 + vec3(0.0, 0.0, t * 0.05));
            strand = strand * strand * (0.4 + 0.6 * (0.5 + 0.5 * GNoise(fl * 5.0 + 3.0)));
            float fil = pow(max(1.0 - abs(GNoise(vec3(cos(ph) * 4.0, sin(ph) * 4.0, L / R * 1.3 + t * 0.03))), 0.0), 14.0);
            strand = strand * 0.5 + fil * (mag ? 2.2 : 1.2);
            if (mag) strand *= 0.6 + 0.4 * (0.5 + 0.5 * GNoise(vec3(L * 0.9, ph * 2.0, t * 0.6)));
            // плотность падает как поле ~ 1/r^3, к краю магнитосферы мягко гаснет
            float dens = strand * pow(R / r, 2.2) * smoothstep(Lmax * 1.5, Lmax * 0.6, L) * smoothstep(1.05 * R, 1.6 * R, L);
            col += (mag ? vec3(0.62, 0.48, 1.0) : vec3(0.48, 0.64, 1.0)) * dens * g_bodyF[i].x * (mag ? 0.26 : 0.40) / R;
        }
    }

    // туманность ветра
    if (g_bodyF[i].y > 0.0) {
        float Rt = 0.3 * Lb;
        float h = dot(d, S);
        vec3 pr = d - h * S;
        float rho = length(pr);
        if (rho < 2.2 * Rt && abs(h) < 1.8 * Rt) {
            vec3 e1 = normalize(cross(S, abs(S.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
            float ph = atan(dot(pr, cross(S, e1)), dot(pr, e1));
            // Ветер летит от звезды со скоростью ~0.5 c: сторона, летящая к нам, ярче
            // (релятивистское усиление D^3), поэтому у Крабовидной кольцо ярче с одного бока.
            vec3 vdir = pr / max(rho, 1e-4);
            vec3 toCam = normalize(gCamPos - (g_bodyP[i].xyz + d));
            float beta = 0.5, gam = 1.1547;
            float Dop = 1.0 / (gam * (1.0 - beta * dot(vdir, toCam)));
            float boost = Dop * Dop * Dop;
            // внутреннее кольцо: объёмное, неровной толщины, с узлами
            float ringR = 0.5 * Rt * (1.0 + 0.06 * GNoise(vec3(cos(ph), sin(ph), 0.0) * 3.0 + t * 0.03));
            float th = 0.05 * Rt * (0.5 + 1.6 * (0.5 + 0.5 * GNoise(vec3(cos(ph), sin(ph), 1.0) * 4.0)));
            float x1 = (rho - ringR) / th, y1 = h / (0.7 * th);
            float ring = exp(-x1 * x1 - y1 * y1);
            float knots = 0.0;
            if (ring > 1e-3) { float kn = 0.5 + 0.5 * GNoise(vec3(cos(ph) * 5.0, sin(ph) * 5.0, t * 0.08)); knots = 0.04 + 1.5 * kn * kn * kn; }
            // тор: клочья
            float x2 = (rho - Rt) / (0.34 * Rt), y2 = h / (0.27 * Rt);
            float tor = exp(-x2 * x2 - y2 * y2);
            float turb = 0.0;
            if (tor > 2e-3) { turb = 0.5 + 0.5 * GFbm(d / Rt * 3.5 + vec3(0.0, t * 0.02, 0.0), 4); turb *= turb; }
            // струи вдоль оси вращения, с изгибом
            float jw = 0.009 * Rt + 0.013 * abs(h);
            float jet = 0.0;
            if (rho < 4.0 * jw + 0.12 * Rt) {
                vec3 jo = 0.08 * Rt * vec3(GNoise(vec3(h / Rt * 2.0, 0.0, 1.0)), 0.0, GNoise(vec3(h / Rt * 2.0, 3.0, 1.0)));
                float jr = length(pr - (jo - dot(jo, S) * S));
                jet = exp(-jr * jr / (jw * jw)) * exp(-abs(h) / (0.7 * Rt)) * smoothstep(0.6 * R, 2.0 * R, abs(h));
                if (jet > 1e-4) jet *= 0.55 + 0.45 * (0.5 + 0.5 * GNoise(vec3(abs(h) * 0.6 - t * 2.0, jr, 1.7)));
            }
            vec3 c = vec3(0.85, 0.9, 1.0) * ring * knots * 0.22 * boost
                   + vec3(0.36, 0.42, 0.95) * tor * turb * 0.05 * mix(1.0, boost, 0.5)
                   + vec3(0.6, 0.72, 1.0) * jet * 1.0;
            col += c * g_bodyF[i].y / max(Rt * 0.12, 0.2);
        }
    }
    // ореол у самой звезды
    // (яркая кайма и широкое фиолетовое сияние)
    float hr = max(r - R, 0.0) / R;
    col += ((mag ? vec3(0.78, 0.68, 1.0) : vec3(0.66, 0.82, 1.0)) * exp(-hr / 0.05) * 0.22
          + (mag ? vec3(0.55, 0.26, 1.0) : vec3(0.34, 0.34, 1.0)) * (exp(-hr / 0.6) * 0.030 + exp(-hr / 2.6) * 0.006)) / R * (1.0 + g_bodyX[i].y);
    return col;
}

// Лучи пульсара: гауссов столб вокруг магнитной оси. Интеграл вдоль отрезка луча
// берём точно, через erf (как у струи TDE): на длинных шагах нет зерна.
// Свет идёт с конечной скоростью: что дальше от звезды, то испущено раньше, когда ось
// смотрела в другую сторону, - лучи закручиваются спиралью, как струя поливалки.
// При быстром вращении (миллисекундные пульсары, Краб) отдельный луч глаз не
// различает - видно усреднённое: полый конус вокруг оси вращения.
vec3 PulsarBeams(int i, vec3 A, vec3 Dn, float segLen, float jit) {
    vec3 c = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    vec3 S = g_bodyS[i].xyz;
    float Lb = g_bodyG[i].w, wb = g_bodyV[i].w;
    bool mag = BodyType(i) == BT_MAGNETAR;
    vec3 cc = mag ? vec3(0.95, 0.85, 1.0) : vec3(0.85, 0.93, 1.0);
    vec3 cs = mag ? vec3(0.62, 0.34, 1.0) : vec3(0.40, 0.44, 1.0);
    vec3 w0 = A - c;
    float rmid = length(w0 + Dn * (0.5 * segLen));
    float fast = smoothstep(0.3, 0.1, g_bodyX[i].x);
    float smear = min(6.2831853 * iTimeDelta / max(g_bodyX[i].x, 0.05), 0.6);
    vec3 M = BodyRot(g_bodyG[i].xyz, S, -g_bodyX[i].z * rmid);
    // частицы летят почти со скоростью света: луч, направленный к нам, ярче и белее обратного
    float face = dot(M, normalize(gCamPos - c));
    vec2 beam = vec2(1.0) / pow(vec2(1.0) - 0.42 * vec2(face, -face), vec2(2.5));
    beam = clamp(beam, 0.25, 2.6);
    vec3 col = vec3(0.0);
    if (fast < 1.0 && abs(g_bodyX[i].z) * rmid > 0.02) {
        // закрученный луч: в каждой точке своя ось (свет испущен раньше), считаем
        // плотность в точках со сдвигом от кадра к кадру - без ступенек на дугах
        for (int k = 0; k < 3; k++) {
            float tt = segLen * (float(k) + fract(jit * 1.618 + 0.37 * float(k))) / 3.0;
            vec3 d = w0 + Dn * tt;
            float r = length(d);
            vec3 Mk = BodyRot(g_bodyG[i].xyz, S, -g_bodyX[i].z * r);
            float h = dot(d, Mk);
            float side = sign(h);
            h = abs(h);
            if (h < 0.9 * R || h > 4.0 * Lb) continue;
            float q0 = max(r * r - h * h, 0.0);
            // далеко от оси - шум не считаем: даже самый широкий край даёт там ноль
            float wmax = 1.15 * (0.34 * R + h * 0.030 * wb);
            if (q0 > 16.0 * wmax * wmax) continue;
            // луч расходится и рвётся: ширина и плотность гуляют вдоль длины
            float wob = GNoise(vec3(h * 0.12 - iTime * 0.6, side * 3.1, 2.2));
            float w = (0.34 * R + h * 0.030 * wb) * (0.8 + 0.35 * wob);
            float along = exp(-1.4 * h / Lb) * smoothstep(0.9 * R, 1.6 * R, h) * smoothstep(4.0 * Lb, 2.5 * Lb, h);
            float kb = 0.5 + 0.5 * GNoise(vec3(h * 0.22 - iTime * 2.0, side * 5.3, 0.8));
            float knots = (0.45 + 1.5 * kb * kb * kb) * (side > 0.0 ? beam.x : beam.y);
            float sc = 0.4 * w;
            float dens = exp(-q0 / (sc * sc)) * 2.2 + exp(-q0 / (w * w)) * 0.9 ;
            col += mix(cs, cc, exp(-q0 / (sc * sc))) * dens * along * knots * (0.55 / w) * (segLen / 3.0) * (1.0 - fast);
        }
        fast = max(fast, 0.0);
    } else if (fast < 1.0) for (int s = 0; s < 12; s++) {
        // за время кадра луч успевает повернуться: шесть положений внутри кадра вместо веера
        vec3 a = BodyRot(M, S, -smear * (float(s >> 1) + fract(jit * 7.31)) / 6.0) * ((s & 1) == 0 ? 1.0 : -1.0);
        float b = dot(Dn, a), dd = dot(Dn, w0), e = dot(a, w0);
        float den = max(1.0 - b * b, 1e-4);
        float tc = (b * e - dd) / den;               // где прямая луча ближе всего к оси
        float h = e + b * clamp(tc, 0.0, segLen);    // высота над звездой вдоль оси там
        if (h < 0.9 * R) continue;
        vec3 pc = w0 + Dn * tc;
        float q0 = max(dot(pc, pc) - (e + b * tc) * (e + b * tc), 0.0);
        float w = 0.11 * R + h * 0.007 * wb;
        if (q0 > 12.0 * w * w || h > 5.0 * Lb) continue;   // мимо луча
        float along = exp(-1.5 * h / Lb) * smoothstep(0.9 * R, 1.3 * R, h) * smoothstep(5.0 * Lb, 3.5 * Lb, h);
        // сгустки плазмы бегут вдоль луча
        float kb = 0.5 + 0.5 * GNoise(vec3(h * 0.22 - iTime * 2.0, float(s & 1) * 5.3, 0.7));
        float knots = (0.45 + 1.5 * kb * kb * kb) * ((s & 1) == 0 ? beam.x : beam.y) / 6.0;
        float sd = sqrt(den);
        float sc = 0.42 * w;
        float core = exp(-q0 / (sc * sc)) * sc / sd * 0.8862269 * (LayerErf((segLen - tc) * sd / sc) - LayerErf(-tc * sd / sc));
        float sh = exp(-q0 / (w * w)) * w / sd * 0.8862269 * (LayerErf((segLen - tc) * sd / w) - LayerErf(-tc * sd / w));
        col += (cc * core * 2.6 + cs * sh * 0.8) * along * knots * (0.32 / w) * (1.0 - fast);
    }
    if (fast > 0.0) {
        // усреднённый за оборот луч: яркость размазана по стенке конуса. Стенка
        // считается в точке отрезка со сдвигом от кадра к кадру - накопление сглаживает.
        float cosA = abs(dot(g_bodyG[i].xyz, S));
        float alpha = acos(clamp(cosA, 0.0, 1.0));
        for (int k = 0; k < 2; k++) {
            vec3 d = w0 + Dn * (segLen * (float(k) + fract(jit + 0.5 * float(k))) * 0.5);
            float r = length(d);
            float w = 0.4 * R + r * 0.045 * wb;
            float dl = w / max(r, 1e-3);
            float th = acos(clamp(abs(dot(d, S)) / max(r, 1e-4), 0.0, 1.0));
            float x = (th - alpha) / dl;
            if (abs(x) > 3.0) continue;
            float duty = dl * 1.7725 / (6.2831853 * max(sin(alpha), 0.12));
            float along = exp(-r / Lb) * smoothstep(0.9 * R, 1.6 * R, r) * smoothstep(5.5 * Lb, 3.5 * Lb, r);
            float wall = exp(-x * x) + 0.6 * exp(-x * x * 9.0);
            float streak = 0.75 + 0.25 * GNoise(vec3(r * 0.2 - iTime * 3.0, atan(dot(d, cross(S, M)), dot(d, M)) * 3.0, 2.0));
            col += mix(cs, cc, 0.5) * (0.55 / w) * wall * duty * along * streak * segLen * 0.5 * fast * 0.45;
        }
    }
    return col;
}

// ---------- планеты ----------

// Атмосфера (в единицах радиуса планеты): Рэлей, Ми и озон. Коэффициенты - это
// бета * R, высоты однородной атмосферы - доли R. Для Земли: бета Рэлея
// (5.8, 13.6, 33.1) * 1e-6 / м, H = 8 км; Ми 4e-6 / м, H = 1.2 км.
struct Atm { vec3 bR; float hR; vec3 bMs; vec3 bMe; float hM; float g; vec3 bO; float top; float on; };

Atm PlanetAtmo(int i) {
    Atm a;
    a.bR = vec3(0.0); a.hR = 0.001; a.bMs = vec3(0.0); a.bMe = vec3(0.0); a.hM = 0.001; a.g = 0.76; a.bO = vec3(0.0); a.top = 0.0; a.on = 0.0;
    int l = BodyLook(i);
    float sd = g_bodyY[i].x;
    // задаём через оптическую толщину по вертикали tau = beta * H
    vec3 tR = vec3(0.0), tM = vec3(0.0), albM = vec3(0.9), tO = vec3(0.0);
    // своя атмосфера (сгенерированные планеты, Bodies.h::Genome): толщина Рэлея в долях
    // земной, высоты, дымка своего цвета
    bool own = g_bodyA[i].x > 0.0 || g_bodyA[i].z > 0.0;
    if (own) {
        // высота однородной атмосферы - как есть: с удвоенной край расплывался в ореол,
        // а у настоящих планет на снимках он чёткий, дымка - тонкая кайма
        a.hR = max(g_bodyA[i].y, 1e-4); a.hM = max(g_bodyA[i].w, 1e-4);
        tR = vec3(0.0465, 0.1085, 0.2649) * g_bodyA[i].x;
        tM = vec3(g_bodyA[i].z); albM = g_bodyH[i].rgb; a.g = g_bodyH[i].w;
        // у миров под сплошными облаками сами облака уже в карте: дымка над ними тонкая
        if (l == 29) { tM *= 0.3; tR *= 0.5; }
        if (l == 12 || l == 26 || l == 27) tO = vec3(0.0052, 0.015, 0.0007) * g_bodyA[i].x;
    }
    else if (l == 2) { a.hR = 0.001256; a.hM = 0.000188; tR = vec3(0.0465, 0.1085, 0.2649); tM = vec3(0.0048); albM = vec3(0.9); tO = vec3(0.0052, 0.015, 0.0007); a.g = 0.76; }
    else if (l == 1) { a.hR = 0.00327; a.hM = 0.00327; tR = vec3(0.002, 0.005, 0.012); tM = vec3(0.26, 0.28, 0.31); albM = vec3(0.95, 0.78, 0.6); a.g = 0.65; }
    else if (l == 7) { a.hR = 0.0012; a.hM = 0.0012; tR = vec3(0.06, 0.14, 0.34); tM = vec3(0.35); albM = vec3(0.98, 0.93, 0.78); a.g = 0.7; }
    else if (l == 3) { a.hR = 0.00039; a.hM = 0.00039; tR = vec3(0.03, 0.07, 0.17); tM = vec3(0.08); albM = vec3(0.95, 0.92, 0.86); a.g = 0.7; }
    else if (l == 4) { a.hR = 0.001; a.hM = 0.001; tR = vec3(0.03, 0.07, 0.17); tM = vec3(0.12); albM = vec3(0.95, 0.93, 0.87); a.g = 0.7; }
    else if (l == 5) { a.hR = 0.0008; a.hM = 0.0008; tR = vec3(0.07, 0.16, 0.38); tM = vec3(0.03); albM = vec3(0.8, 0.9, 1.0); a.g = 0.7; }
    else if (l == 6) { a.hR = 0.0011; a.hM = 0.0011; tR = vec3(0.06, 0.14, 0.33); tM = vec3(0.04); albM = vec3(0.85, 0.95, 0.95); a.g = 0.7; }
    else if (l == 9) { a.hR = 0.04; a.hM = 0.04; tR = vec3(0.0012, 0.0027, 0.0066); tM = vec3(0.0008); a.g = 0.6; }
    // Титан: толстая оранжевая дымка из органики (H ~ 40 км) и над ней тонкий синий слой
    // мелких частиц - отсюда голубая кайма на краю диска
    else if (l == 21) { a.hR = 0.04; a.hM = 0.016; tR = vec3(0.05, 0.12, 0.35); tM = vec3(0.9, 1.4, 2.6); albM = vec3(0.96, 0.72, 0.38); a.g = 0.55; }
    // Тритон: очень разреженный азот с дымкой
    else if (l == 23) { a.hR = 0.006; a.hM = 0.006; tR = vec3(0.002, 0.004, 0.01); tM = vec3(0.003); a.g = 0.6; }
    else if (l == 12) {
        float k = 0.6 + 1.0 * SeedU(sd, 3.0);
        a.hR = 0.0013 * (0.8 + 0.5 * SeedU(sd, 4.0)); a.hM = a.hR * 0.15;
        tR = vec3(0.0465, 0.1085, 0.2649) * k; tM = vec3(0.006) * k; tO = vec3(0.0052, 0.015, 0.0007) * k;
    } else if (l == 11) {
        float k = SeedU(sd, 3.0);
        a.hR = 0.003; a.hM = 0.003;
        tR = vec3(0.003, 0.008, 0.02) * (1.0 + 6.0 * k); tM = vec3(0.3, 0.36, 0.45) * (0.4 + 1.2 * k); albM = vec3(0.95, 0.8, 0.62); a.g = 0.65;
    } else if (l == 14) { a.hR = 0.002; a.hM = 0.002; tR = vec3(0.01, 0.02, 0.05); tM = vec3(0.15); albM = vec3(0.7, 0.55, 0.45); }
    else if (l == 15) {
        a.hR = 0.0006; a.hM = 0.0006; tR = vec3(0.03, 0.07, 0.17); tM = vec3(0.1);
        albM = g_bodyY[i].y > 600.0 ? vec3(0.6, 0.5, 0.5) : vec3(0.95, 0.88, 0.75); a.g = 0.7;
    } else if (l == 16) { a.hR = 0.001; a.hM = 0.001; tR = vec3(0.07, 0.16, 0.38); tM = vec3(0.03); albM = vec3(0.85, 0.95, 1.0); }
    else return a;
    // У гигантов цвет карты - уже тот, что видно с орбиты (у Урана и Нептуна синий от
    // поглощения метаном, а не от рассеяния). Полная рэлеевская толщина поверх него
    // съедала синий: Уран выходил жёлто-зелёным, белые облака Нептуна - рыжими.
    // Оставляем рассеяние для каймы у края, а пропускание почти серое.
    if (l == 3 || l == 4 || l == 5 || l == 6 || l == 15 || l == 16 || l == 30) tR *= 0.10;
    if (l == 21) tR *= 0.22;
    if (l == 30) tM *= 0.2;
    // Честная атмосфера Земли - 0.1% радиуса, из космоса это волосок. Растягиваем её по
    // высоте (толщина по вертикали та же, поэтому цвет диска и закатов не меняется).
    {
        float gk = g_atmGlow;
        if (own && g_bodyA[i].z > 0.08) gk = min(gk, 1.3);      // густая дымка: край чёткий, растянутая она - ватный ободок
        if (l == 3 || l == 15) gk *= 1.2;
        else if (l == 4 || l == 5 || l == 6 || l == 16) gk *= 1.5;
        else if (l == 21) gk = 0.38;
        else if (l == 9) gk = 1.0 + (gk - 1.0) * 0.25;
        a.hR *= gk; a.hM *= gk;
    }
    a.on = 1.0;
    a.bR = tR / a.hR;
    a.bMe = tM / a.hM;
    a.bMs = a.bMe * albM;
    a.bO = tO / a.hR;
    a.top = 9.0 * max(a.hR, a.hM);
    // у Земли - до 320 км: выше идут полярные сияния
    if (l == 2) a.top = max(a.top, 0.05);
    return a;
}

// Оптическая толщина от высоты h (в шкалах высоты) до бесконечности по направлению с
// косинусом зенитного угла cz; X = R / H. Приближение функции Чепмена (Schüler, 2012).
float Chapman(float X, float h, float cz) {
    float c = sqrt(X + h);
    if (cz >= 0.0) return c / (c * cz + 1.0) * exp(-h);
    float x0 = sqrt(max(1.0 - cz * cz, 0.0)) * (X + h);
    float c0 = sqrt(x0);
    return min(2.0 * c0 * exp(min(X - x0, 60.0)) - c / (1.0 - c * cz) * exp(-h), 1e6);
}

// путь до звезды сквозь атмосферу из точки на высоте r (в R) с косинусом cz
vec3 SunTau(Atm a, float r, float cz) {
    float h = max(r - 1.0, 0.0);
    float cR = Chapman(1.0 / a.hR, h / a.hR, cz) * a.hR;
    float cM = Chapman(1.0 / a.hM, h / a.hM, cz) * a.hM;
    return (a.bR + a.bO) * cR + a.bMe * cM;
}

float PhaseR(float mu) { return 0.0596831 * (1.0 + mu * mu); }
float PhaseM(float mu, float g) {
    float g2 = g * g;
    return 0.1193662 * (1.0 - g2) * (1.0 + mu * mu) / ((2.0 + g2) * pow(max(1.0 + g2 - 2.0 * g * mu, 1e-4), 1.5));
}

// Рассеянный свет вдоль хорды [tA, tB] (o, d - в осях планеты, R = 1) и пропускание.
// L - направление на звезду. Свет звезды - отдельным множителем снаружи.
void AtmChord(Atm a, vec3 o, vec3 d, float tA, float tB, vec3 L, float jit, out vec3 S, out vec3 T) {
    // плотность растёт к поверхности как exp(-h/H), а H в сотни раз меньше хорды:
    // точки сгущаем к самому низкому месту луча (u^2 от него в обе стороны)
    const int N = 32;
    float tm = clamp(-dot(o, d), tA, tB);
    vec3 tau = vec3(0.0);
    S = vec3(0.0);
    float mu = dot(d, L);
    float pR = PhaseR(mu), pM = PhaseM(mu, a.g);
    // в густой дымке случайный сдвиг точек давал зерно по всему диску: там шаги и так
    // мелкие у поверхности, берём середину шага
    float thick = max(max(a.bMe.r, a.bMe.g), a.bMe.b) * a.hM;
    jit = mix(jit, 0.5, smoothstep(0.02, 0.3, thick));
    for (int k = 0; k < N; k++) {
        bool first = k < N / 2;
        float j = float(first ? k : k - N / 2);
        float u0 = j / float(N / 2), u1 = (j + 1.0) / float(N / 2), um = (j + jit) / float(N / 2);
        float t, dt;
        if (first) { float sp = tm - tA; t = tA + sp * (1.0 - (1.0 - um) * (1.0 - um)); dt = sp * ((1.0 - u0) * (1.0 - u0) - (1.0 - u1) * (1.0 - u1)); }
        else { float sp = tB - tm; t = tm + sp * um * um; dt = sp * (u1 * u1 - u0 * u0); }
        vec3 p = o + d * t;
        float r = length(p);
        float h = max(r - 1.0, 0.0);
        float dR = exp(-h / a.hR), dM = exp(-h / a.hM);
        vec3 ext = ((a.bR + a.bO) * dR + a.bMe * dM) * dt;
        vec3 sun = exp(-SunTau(a, r, dot(p, L) / r));
        // немного многократного рассеяния, чтобы сумерки не были чёрными
        // в толстой дымке (Титан, Венера) свет рассеивается много раз и выходит почти
        // во все стороны: часть фазовой функции заменяем изотропной
        vec3 tv = a.bMe * a.hM;
        vec3 ms = clamp(tv / (1.0 + tv), 0.0, 0.75);
        vec3 scat = (a.bR * dR * (pR + 0.02) + a.bMs * dM * mix(vec3(pM + 0.02), vec3(0.0796), ms) * (1.0 + 1.5 * ms)) * dt;
        // свет, рассеянный внутри шага, тоже ослаблен этим шагом: (1 - e^-x) / x
        vec3 w = (1.0 - exp(-ext)) / max(ext, vec3(1e-6));
        S += exp(-tau) * w * scat * sun;
        tau += ext;
    }
    T = exp(-tau);
}

// Свет главной звезды в точке: освещённость, направление, угловой радиус звезды,
// затмения другими телами (полутень по перекрытию дисков).
vec3 BodyLight(int self, vec3 p, out vec3 Ldir, out float angL) {
    int li = int(g_bodyY[max(self, 0)].z + 0.5);
    Ldir = vec3(0.0, 1.0, 0.0); angL = 0.005;
    if (self < 0 || g_bodyY[self].z < -0.5 || li < 0 || li >= g_bodyN) return vec3(0.0);
    vec3 dl = g_bodyP[li].xyz - p;
    float D = length(dl);
    float Rl = g_bodyP[li].w;
    Ldir = dl / D;
    angL = asin(clamp(Rl / D, 0.0, 1.0));
    // глаз (и камера) подстраивается под цвет звезды: у красного карлика облака всё равно
    // белые, лишь чуть тёплые. Оставляем пятую часть настоящего оттенка.
    // Яркость - как считает экспозиция на CPU (StarRadiance), цвет - почти белый.
    float Tl = g_bodyM[li].z;
    vec3 kc = KelvinToRgb(clamp(Tl, 1200.0, 40000.0));
    float kl = max(dot(kc, vec3(0.2126, 0.7152, 0.0722)), 1e-4);
    float rad = pow(clamp(Tl / 5800.0, 0.4, 5.0), 0.35) * 0.85 * g_bodyM[li].w;
    vec3 E = mix(vec3(1.0), kc / kl, 0.2) * rad * (Rl * Rl) / max(D * D, Rl * Rl);
    float vis = 1.0;
    for (int k = 0; k < g_bodyN; k++) {
        if (k == li || k == self || BodyType(k) != BT_PLANET) continue;
        vec3 oc = g_bodyP[k].xyz - p;
        float along = dot(oc, Ldir);
        if (along <= 0.0 || along > D) continue;
        float dk = length(oc);
        float ak = asin(clamp(g_bodyP[k].w / dk, 0.0, 1.0));
        float sep = acos(clamp(along / dk, -1.0, 1.0));
        // доля диска звезды под диском тела (грубо, но с полутенью)
        float ov = clamp((ak + angL - sep) / (2.0 * min(ak, angL) + 1e-6), 0.0, 1.0);
        vis *= 1.0 - ov * min(ak * ak / (angL * angL), 1.0);
    }
    return E * vis;
}

// Самоосвещённая сторона пропадает плавно: звезда не точка.
float SoftMu(float mu0, float angL) {
    return mu0 > angL ? mu0 : max(mu0 + angL, 0.0) * max(mu0 + angL, 0.0) / (4.0 * max(angL, 1e-4));
}

// Карта: долгота/широта в осях планеты (S - север, e1 - нулевой меридиан).
vec2 PlanetUV(int i, vec3 q) {
    vec3 S = g_bodyS[i].xyz, e1 = g_bodyX[i].xyz;
    vec3 e2 = cross(S, e1);
    float lon = atan(dot(q, e2), dot(q, e1));
    float lat = asin(clamp(dot(q, S), -1.0, 1.0));
    return vec2(lon / 6.2831853 + 0.5, 0.5 - lat / 3.14159265);
}
int PlanetLayer(int look) {
    if (look == 0) return 0;
    if (look == 1) return 1;
    if (look == 8) return 2;
    if (look == 3) return 4;
    if (look == 4) return 5;
    if (look == 5) return 6;
    if (look == 6) return 7;
    return 8;
}

// ---------- рельеф ----------

// наклон из карты рельефа: там записано t / (1 + |t|)
vec2 ReliefSlope(vec2 e) { e = e * 2.0 - 1.0; return e / max(1.0 - abs(e), 0.02); }

// Нормаль с рельефом: s - наклон поверхности на восток и на север.
vec3 TiltNormal(vec3 n, vec3 S, vec2 s) {
    vec3 east = cross(S, n);
    float el = length(east);
    if (el < 1e-4) return n;
    east /= el;
    vec3 north = cross(n, east);
    return normalize(n - east * s.x - north * s.y);
}

// ---------- процедурные поверхности ----------
// q - точка на сфере в осях планеты (уже повёрнута), fp - размер пикселя на поверхности
// (в радиусах). H* - высота в радиусах планеты, по ней считается нормаль и тени.

// Газовые гиганты. Полосы по широте (светлые зоны и тёмные пояса), на их границах дуют
// встречные ветры: облака вытянуты вдоль долготы, у границ - волны и завитки. Овальные
// бури, у полюсов - россыпь циклонов. Ледяные гиганты (как Уран, Нептун) - почти ровные,
// голубые из-за метана, с яркими перистыми облаками и тёмным пятном.

// перепады высот измеренных карт в радиусах тела (печатает tools/make_relief_maps.py)
#define REL_MERCURY 0.0035
#define REL_CERES   0.0333
#define REL_VESTA   0.1534
#define REL_CHARON  0.0313
#define REL_PLUTO   0.0064
// Какая настоящая карта у тела. Спутники - свои; у случайных миров - поверхность одного из
// снятых тел: по долготе повёрнута, отражена, со своим оттенком. Полюса карты не трогаем,
// иначе кратеры у них растянет.
struct RMap { float lay; float rel; float k; float hr; vec2 flip; float off; vec3 tint; float con; float sat; };
// lay: < 100 - слой g_moons, >= 100 - слой g_planets; rel - слой g_relief (-1 нет);
// k - усиление рельефа, hr - перепад высот карты в радиусах тела
void RMapBody(inout RMap m, int b) {
    if (b == 0) { m.lay = 100.0; m.rel = 0.0; m.k = 1.7; m.hr = 0.008; }         // Луна
    else if (b == 1) { m.lay = 102.0; m.rel = 2.0; m.k = 2.2; m.hr = REL_MERCURY; } // Меркурий
    else if (b == 2) { m.lay = 3.0; }                                              // Каллисто
    else if (b == 3) { m.lay = 14.0; m.rel = 4.0; m.k = 1.0; m.hr = REL_CERES; }
    else if (b == 4) { m.lay = 15.0; m.rel = 5.0; m.k = 0.6; m.hr = REL_VESTA; }
    else if (b == 5) { m.lay = 101.0; m.rel = 1.0; m.k = 2.6; m.hr = 0.0053; }    // Марс
    else if (b == 6) { m.lay = 7.0; m.rel = 6.0; m.k = 1.0; m.hr = REL_CHARON; }
    else if (b == 7) { m.lay = 13.0; m.rel = 7.0; m.k = 1.6; m.hr = REL_PLUTO; }
    else m.lay = float(b - 10);                                                    // слой g_moons
    // сила рельефа из панели; у мелких угловатых тел он и так велик
    m.k *= g_reliefK;
    if (m.hr > 0.0) m.k = min(m.k, 0.11 / m.hr);
}
bool RealMap(int look, float sd, float teq, out RMap m) {
    m.lay = -1.0; m.rel = -1.0; m.k = 1.0; m.hr = 0.0; m.flip = vec2(1.0); m.off = 0.0; m.tint = vec3(1.0); m.con = 1.0; m.sat = 1.0;
    if (look == 0) RMapBody(m, 0);
    else if (look == 1) RMapBody(m, 5);
    else if (look == 8) RMapBody(m, 1);
    else if (look == 9) RMapBody(m, 7);
    else if (look == 24) RMapBody(m, 6);
    else if (look >= 17 && look <= 23) RMapBody(m, 10 + look - 17);
    else if (look == 25) RMapBody(m, 18 + int(mod(sd, 4.0)));
    else if (look == 5 || look == 6) m.lay = look == 5 ? 205.0 : 207.0;      // Нептун и Уран: Хаббл, OPAL
    else if (look == 15 || look == 16 || look == 30) {
        // чужие гиганты: настоящие карты Юпитера, Сатурна, Нептуна и Урана за разные годы
        float u = SeedU(sd, 50.0), v = SeedU(sd, 51.0), hot = smoothstep(500.0, 1300.0, teq);
        // у Хаббла экватор Сатурна в узких фильтрах жёлтый - берём снимок «Кассини»
        if (look == 15 && u > 0.8) m.lay = 105.0;
        else m.lay = 200.0 + (look == 15 ? floor(u * 4.99) : (u < 0.22 ? 5.0 : (u < 0.30 ? 7.0 : floor((u - 0.30) / 0.70 * 3.99))));
        // холодные гиганты: рисунок облаков - настоящий, с карт Юпитера, а цвет даёт метан
        if (look != 15) m.sat = m.lay < 203.5 ? 0.10 : 0.55;
        m.flip = vec2(1.0, SeedU(sd, 53.0) < 0.5 ? -1.0 : 1.0);
        m.off = SeedU(sd, 54.0);
        // оттенок по температуре: холодные бледнее, горячие - тёмные, рыжие
        if (look == 15) m.tint = mix(mix(vec3(1.05, 0.98, 0.88), vec3(0.92, 0.96, 1.02), v), vec3(0.62, 0.42, 0.34), hot * 0.8);
        else m.tint = mix(mix(vec3(0.34, 0.62, 1.10), vec3(0.45, 0.88, 1.0), v), vec3(0.85, 0.75, 0.72), hot);
        if (look == 30) {
            // у мини-нептунов дымка своего цвета: голубая, бирюзовая, лиловая, персиковая
            vec3 hz = v < 0.35 ? vec3(0.50, 0.78, 1.12) : (v < 0.6 ? vec3(0.45, 0.92, 0.90) : (v < 0.8 ? vec3(0.78, 0.72, 1.05) : vec3(1.10, 0.80, 0.56)));
            m.tint = mix(hz, hz * vec3(1.15, 0.92, 0.75), hot * 0.6);
        }
        m.con = 0.9 + 0.35 * SeedU(sd, 56.0) ;
        if (look != 15) m.con = m.lay < 203.5 ? 0.62 : 1.3;
    }
    else if (look == 29) {
        // сплошные облака: снимок облаков Венеры, у каждой планеты свой оттенок дымки
        float u = SeedU(sd, 50.0), v = SeedU(sd, 51.0);
        m.lay = 108.0;
        m.flip = vec2(SeedU(sd, 52.0) < 0.5 ? -1.0 : 1.0, v < 0.5 ? -1.0 : 1.0);
        m.off = SeedU(sd, 54.0);
        m.tint = (u < 0.4 ? vec3(0.95, 0.90, 0.80) : (u < 0.7 ? vec3(0.95, 0.72, 0.46) : (u < 0.85 ? vec3(0.80, 0.86, 0.92) : vec3(0.86, 0.80, 0.58)))) * 0.75;
        // Венера глазом почти бесцветная: рыжий - только у миров с органикой
        m.tint = u < 0.3 ? vec3(0.80, 0.75, 0.66) : (u < 0.5 ? vec3(0.84, 0.62, 0.40) : (u < 0.7 ? vec3(0.60, 0.70, 0.80) : (u < 0.85 ? vec3(0.72, 0.72, 0.60) : vec3(0.74, 0.62, 0.66))));
        m.con = 1.15; m.sat = 0.12 + 0.3 * SeedU(sd, 57.0);
    }
    else if (look == 10 || look == 11 || look == 13 || look == 14 || look == 28) {
        float u = SeedU(sd, 50.0), v = SeedU(sd, 51.0);
        // только тела с измеренным рельефом: Луна, Меркурий, Церера, Веста, Харон
        if (look == 10 && (abs(sd - 18.0) < 0.1 || abs(sd - 19.0) < 0.1)) {
            RMapBody(m, 4); m.k = 0.27 / m.hr; m.off = sd * 0.31; m.tint = vec3(2.1, 1.95, 1.8); m.con = 0.7;
            m.flip = vec2(sd > 18.5 ? -1.0 : 1.0, sd > 18.5 ? -1.0 : 1.0);
            return true;
        }
        if (look == 10) RMapBody(m, u < 0.10 ? 0 : (u < 0.55 ? 1 : (u < 0.80 ? 3 : (u < 0.90 ? 4 : 1))));
        else if (look == 11) RMapBody(m, 5);                        // Марс; у Титана полюса не сняты
        else if (look == 14) RMapBody(m, u < 0.5 ? 0 : 1);           // остывшая корка с рельефом Луны или Меркурия
        else if (look == 28) RMapBody(m, u < 0.55 ? 11 : 15);   // замёрзший океан: Европа, Энцелад (у Плутона юг не снят)
        else {
            int c = int(u * 10.99);
            RMapBody(m, c < 1 ? 15 : (c < 3 ? 12 : (c < 5 ? 18 : (c == 5 ? 11 : (c == 6 ? 15 : (c == 7 ? 19 : (c == 8 ? 20 : 1)))))));
        }
        m.flip = vec2(SeedU(sd, 52.0) < 0.5 ? -1.0 : 1.0, SeedU(sd, 53.0) < 0.5 ? -1.0 : 1.0);
        m.off = SeedU(sd, 54.0);
        vec3 warm = vec3(1.12, 0.97, 0.80), cool = vec3(0.90, 0.98, 1.10);
        m.tint = mix(cool, warm, v) * (0.8 + 0.4 * SeedU(sd, 55.0));
        if (look == 10 && (m.lay == 14.0 || m.lay == 15.0)) m.tint *= 1.7;   // угольно-чёрные Церера и Веста
        if (look == 11) m.tint = mix(vec3(1.0), mix(vec3(1.15, 0.86, 0.62), vec3(0.95, 0.93, 0.88), v), 0.8);
        m.con = 0.85 + 0.25 * SeedU(sd, 56.0);
        if (look == 28) { m.tint = mix(vec3(0.92, 0.98, 1.06), vec3(1.0), v); m.con = 0.8; }
        if (look == 14) m.tint = vec3(1.0);
    } else return false;
    return true;
}
vec2 RMapUV(RMap m, vec2 uv) { return vec2(uv.x * m.flip.x + m.off, m.flip.y < 0.0 ? 1.0 - uv.y : uv.y); }
vec3 RMapAlb(RMap m, vec2 uv, float lod) {
    if (m.lay >= 199.5) {
        vec3 c = textureLod(g_giants, vec3(uv, m.lay - 200.0), lod).rgb;
        return m.lay > 205.5 ? mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, 0.62) : c;
    }
    return m.lay >= 99.5 ? textureLod(g_planets, vec3(uv, m.lay - 100.0), lod).rgb : textureLod(g_moons, vec3(uv, m.lay), lod).rgb;
}
float RMapH(RMap m, vec2 uv, float lod) { return textureLod(g_relief, vec3(uv, m.rel), lod).b; }

vec4 RingTex(int i, float rho, float R, float lod);

// У самого края диска луч может пройти между горами и уйти в небо: тогда край не ровная
// окружность, а настоящий профиль валов и впадин по карте высот.
bool LimbMiss(int i, vec3 n, vec3 V) {
    RMap rm;
    if (!RealMap(BodyLook(i), g_bodyY[i].x, g_bodyY[i].y, rm) || rm.rel < -0.5) return false;
    float dep = rm.hr * rm.k, mu = dot(n, V);
    if (mu * mu * 0.5 > dep) return false;             // хорда глубже самых низких мест
    vec3 S = g_bodyS[i].xyz;
    float rot = g_bodyS[i].w;
    vec3 q = BodyRot(n, S, -rot), Vq = BodyRot(V, S, -rot);
    float lod = log2(max(gPixAng * length(g_bodyP[i].xyz - gCamPos) / g_bodyP[i].w / (6.2831853 / 4096.0), 1.0));
    for (int s = 1; s < DYN(28); s++) {
        vec3 x = q - Vq * (2.0 * mu * float(s) / 28.0);
        float lx = length(x);
        if (1.0 - lx >= (1.0 - RMapH(rm, RMapUV(rm, PlanetUV(i, x / lx)), lod)) * dep) return false;
    }
    return true;
}

// Поверхность планеты: цвет с освещением (без атмосферы на пути к камере).
// p - точка на поверхности, n - нормаль, V - к камере, Tv - пропускание к камере.
vec3 PlanetSurface(int i, vec3 p, vec3 n, vec3 V, Atm A, vec3 Tv) {
    vec3 c = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    vec3 S = g_bodyS[i].xyz;
    vec3 e1 = g_bodyX[i].xyz;
    float rot = g_bodyS[i].w;
    vec3 q = BodyRot(n, S, -rot);
    int look = BodyLook(i);
    float sd = g_bodyY[i].x, teq = g_bodyY[i].y;
    float mu = clamp(dot(n, V), 0.0, 1.0);
    // размер пикселя на поверхности (в радиусах) и мип карт 4096
    float fp = length(p - gCamPos) * gPixAng / (R * max(mu, 0.15));
    float lod = log2(max(fp / (6.2831853 / 4096.0), 1e-3));

    vec3 Ldir; float angL;
    vec3 E = BodyLight(i, p, Ldir, angL);
    float mu0 = dot(n, Ldir);
    // свет у поверхности после атмосферы
    vec3 Tsun = A.on > 0.5 ? exp(-SunTau(A, 1.0, mu0)) : vec3(1.0);
    // тень от колец
    if (g_bodyX[i].w > 0.5) {
        float dn = dot(Ldir, S);
        if (abs(dn) > 1e-3) {
            float t = -dot(p - c, S) / dn;
            if (t > 0.0) {
                // кольцо F в тень не идёт: его тень на диске - едва заметная нитка, а
                // у нас выходила пунктирной царапиной
                float rho = length(p + Ldir * t - c);
                if (rho < 2.3 * R) Tsun *= 1.0 - 0.85 * RingTex(i, rho, R, 2.0).a;
            }
        }
    }
    vec3 alb = vec3(0.3), em = vec3(0.0);
    float water = 0.0, cl = 0.0;
    vec3 nN = n;            // нормаль с рельефом
    float shadow = 1.0;     // тени гор и валов у терминатора
    RMap rm;
    bool real = RealMap(look, sd, teq, rm);
    if (real && rm.rel > -0.5) {
        // Кратеры объёмные: сфера - верхняя граница гор, луч идёт под неё и ищет, где
        // упрётся в карту высот. Валы заслоняют дно, у края диска видно профиль.
        float dep = rm.hr * rm.k;
        float vis = smoothstep(0.5, 0.12, fp / dep);
        if (vis > 0.0) {
            vec3 Vq = BodyRot(V, S, -rot);
            float tMax = dep / max(mu, 0.09), t0 = 0.0, d0 = 0.0;
            const int NP = 20;
            for (int s = 1; s <= DYN(NP); s++) {
                float t = tMax * float(s) / float(NP);
                vec3 x = q - Vq * t;
                float lx = length(x);
                float dn = 1.0 - lx;                       // насколько луч ниже вершины гор
                float dg = (1.0 - RMapH(rm, RMapUV(rm, PlanetUV(i, x / lx)), lod)) * dep;
                float df = dn - dg;
                if (df >= 0.0) { t0 = mix(t0, t, d0 / min(d0 - df, -1e-9)); break; }
                t0 = t; d0 = df;
            }
            vec3 qh = normalize(q - Vq * t0 * vis);
            q = qh; n = BodyRot(q, S, rot); nN = n;
            mu0 = dot(n, Ldir); mu = clamp(dot(n, V), 0.0, 1.0);
        }
    }
    vec2 uv = PlanetUV(i, q);
    vec3 col;
    // запечённая карта (процедурные планеты, PlanetBake.glsl)
    float slot = g_bodyK[i].x;
    bool baked = slot > -0.5;
    bool gasB = look == 15 || look == 16 || look == 30;
    if (baked) {
        float blod = log2(max(fp / (6.2831853 / 2048.0), 1e-3));
        vec4 ta = textureLod(g_bakeAlb, vec3(uv, slot), blod);
        vec4 tr = textureLod(g_bakeRel, vec3(uv, slot), blod);
        alb = ta.rgb;
        if (look == 29) alb *= vec3(0.74, 0.66, 0.52);   // облака из кислоты и пыли, как у Венеры, а не из снега
        float hS = g_bodyK[i].y;
        if (look == 14) {
            // расплав в трещинах и озёрах: светится и сквозь ночь
            float melt = smoothstep(0.05, 0.7, tr.a);
            // расплав 1300-1500 К светится оранжево-красным; жёлто-белым - только
            // самые горячие точки, и то ненадолго (корка затягивается)
            float Tl = 1000.0 + 80.0 * GNoise(q * 40.0 + SeedOff(sd)) + 220.0 * melt * melt * clamp((teq - 200.0) / 800.0, 0.2, 1.0);
            em = KelvinToRgb(Tl) * pow(Tl / 5800.0, 4.0) * 0.6 * melt * clamp((teq - 300.0) / 600.0, 0.12, 1.2);
            alb *= 1.0 - 0.6 * melt;
        } else {
            // вблизи карта крупнее пикселя: край воды ломаем мелким шумом, иначе ступеньки
            float wn = GFbmL(q * 2600.0 + SeedOff(sd), 4, fp * 2600.0) * clamp(-blod * 0.5, 0.0, 1.0);
            water = smoothstep(0.2, 0.8, tr.a + 0.22 * wn);
        }
        if (gasB && teq > 1200.0) {
            // горячий юпитер светится сам: ночная сторона тёмно-красная
            float Tn = teq * 0.85;
            em = KelvinToRgb(Tn) * pow(Tn / 5800.0, 4.0) * 0.85 * 0.6 * (0.7 + 0.6 * dot(alb, vec3(0.6)));
        }
        if (!gasB) {
            const float K = 1.5;
            vec2 sl = ReliefSlope(tr.rg) * K;
            // ближе карты - мелкий рельеф шумом, чтобы вблизи не было мыла
            float det = clamp(-blod * 0.6, 0.0, 1.0) * (1.0 - water);
            vec3 o = SeedOff(sd);
            if (det > 0.0) {
                vec3 eq = normalize(cross(S, q) + vec3(1e-6));
                vec3 nq = cross(q, eq);
                float fq = 900.0, e = max(fp, 2e-5);
                float a0 = GFbmL(q * fq + o, 6, fp * fq);
                float aE = GFbmL(normalize(q + eq * e) * fq + o, 6, fp * fq);
                float aN = GFbmL(normalize(q + nq * e) * fq + o, 6, fp * fq);
                float amp = 0.25 / fq * (look == 10 || look == 13 ? 1.0 : 0.7);
                sl += vec2(aE - a0, aN - a0) / e * amp * det;
                alb *= 1.0 + det * 0.16 * a0;
            }
            nN = TiltNormal(n, S, sl);
            // тени гор у терминатора: высота в сторону звезды
            if (mu0 < 0.45 && mu0 > -0.06) {
                vec3 Lt = normalize(Ldir - n * dot(Ldir, n));
                float tanE = mu0 / sqrt(max(1.0 - mu0 * mu0, 1e-4));
                float h0 = (tr.b - 0.5) * 2.0 * hS * K;
                for (int s = 0; s < 5; s++) {
                    float dist = clamp(fp * (3.0 + 5.0 * float(s) * float(s)), 0.0008, 0.08);
                    vec3 qs = BodyRot(normalize(n + Lt * dist), S, -rot);
                    float hs = (textureLod(g_bakeRel, vec3(PlanetUV(i, qs), slot), blod + 1.0).b - 0.5) * 2.0 * hS * K;
                    // ширина перехода - не меньше шага 8-битной высоты, иначе тени лесенкой
                    float sw = max(0.0008, hS * K * 0.035);
                    shadow = min(shadow, smoothstep(-sw, sw, h0 + dist * tanE - (hs - 0.5 * dist * dist)));
                }
            }
        }
        // облака плывут чуть быстрее поверхности; у планеты с захватом - стоят
        float drift = g_bodyK[i].z > 0.5 ? 0.0 : iTime * 0.0012;
        cl = textureLod(g_bakeAlb, vec3(uv + vec2(drift, 0.0), slot), blod).a;
        cl = smoothstep(0.03, 0.9, cl);
    } else if (look == 2) {
        float elod = lod;
        vec4 tx = textureLod(g_earth, vec3(uv, 0.0), elod);
        alb = tx.rgb;
        vec4 rl = textureLod(g_relief, vec3(uv, 3.0), elod);
        water = smoothstep(0.3, 0.7, rl.b);
        nN = TiltNormal(n, S, ReliefSlope(rl.rg) * 0.9 * (1.0 - water));
        // облака плывут чуть быстрее поверхности; тонкие - полупрозрачные
        float drift = iTime * 0.0015;
        cl = smoothstep(0.04, 0.85, textureLod(g_earth, vec3(uv + vec2(drift, 0.0), 0.0), elod).a);
    } else if (real) {
        vec2 mu_ = RMapUV(rm, uv);
        alb = RMapAlb(rm, mu_, lod);
        // карта Марса пересыщена: глазом он охристо-бурый, а не кирпично-алый
        // карта Ио - в усиленных цветах; глазом она бледно-жёлтая
        if (rm.lay == 0.0) alb = mix(vec3(dot(alb, vec3(0.3, 0.55, 0.15))), alb, 0.42) * vec3(1.0, 0.98, 0.9);
        // Титан глазом ровный: сквозь дымку поверхность не видна (карта снята в инфракрасном)
        if (look == 21) alb = mix(vec3(0.42, 0.27, 0.12), alb, 0.12);
        if (look == 9) alb *= vec3(0.62, 0.64, 0.68);
        if (rm.lay == 101.0) alb = mix(vec3(dot(alb, vec3(0.3, 0.55, 0.15))), alb, 0.5) * vec3(1.0, 0.95, 0.9);
        float ml = dot(RMapAlb(rm, mu_, 9.0), vec3(0.3333));
        if (rm.sat < 0.999) {
            // тон зависит от глубины: тёмные разрывы гуще, высокие облака почти белые
            float La = dot(alb, vec3(0.3, 0.55, 0.15));
            alb = mix(vec3(La), alb, rm.sat);
            alb = max(mix(vec3(ml), alb, rm.con), 0.004) * pow(rm.tint, vec3(clamp(1.9 - La / max(ml, 0.01), 0.35, 1.5)));
        } else alb = max(mix(vec3(ml), alb, rm.con), 0.004) * rm.tint;
        // случайные пустыни: охра и песок, а не алый (оттенок карты и свой складывались)
        if (look == 11) alb = mix(vec3(dot(alb, vec3(0.3, 0.55, 0.15))) * vec3(1.05, 1.0, 0.9), alb, 0.55);
        // Подлетели ближе, чем снимал аппарат: добавляем мелочь с самой же Луны - тот же
        // снимок и рельеф LRO, повторённые мельче. Не шум: настоящие кратеры и гряды.
        float det = clamp(-lod * 0.45, 0.0, 1.0);
        vec2 sl = vec2(0.0);
        if (rm.rel > -0.5) sl = ReliefSlope(textureLod(g_relief, vec3(mu_, rm.rel), lod).rg) * rm.k * rm.flip * vec2(1.0, 1.0);
        if ((look == 10 || look == 13 || look == 14) && (rm.lay == 100.0 || rm.lay == 102.0 || rm.lay < 20.0)) {
            // чужой мир не должен быть узнаваемой Луной: поверх его карты ложится вторая,
            // от другого тела и с другим поворотом - и пятнами, и кратерами
            float o2 = rm.lay == 102.0 ? 0.0 : 2.0;
            vec2 u2 = vec2(uv.x + SeedU(sd, 58.0), SeedU(sd, 59.0) < 0.5 ? uv.y : 1.0 - uv.y);
            vec3 b2 = textureLod(g_planets, vec3(u2, o2), lod).rgb;
            float m2 = dot(textureLod(g_planets, vec3(u2, o2), 9.0).rgb, vec3(0.3333));
            float r2 = clamp(dot(b2, vec3(0.3333)) / max(m2, 0.01), 0.3, 2.2);
            // тёмные моря Луны - главная примета: приглушаем крупные пятна, мелкое оставляем
            if (rm.lay == 100.0) {
                float big = dot(RMapAlb(rm, mu_, max(lod, 6.5)), vec3(0.3333)) * dot(rm.tint, vec3(0.3333));
                alb *= mix(1.0, clamp(ml / max(big, 0.01), 0.6, 2.2), 0.6);
            }
            alb *= mix(1.0, r2, 0.55);
            sl += ReliefSlope(textureLod(g_relief, vec3(u2, o2), lod).rg) * 1.1 * (u2.y == uv.y ? vec2(1.0) : vec2(1.0, -1.0));
        }
        if (det > 0.0 && look != 21 && rm.lay < 199.0) {
            for (int o = 0; o < DYN(2); o++) {
                float fr = o == 0 ? 11.0 : 83.0;
                vec2 du = uv * vec2(fr, fr) + vec2(0.37, 0.21) * float(o + 1);
                float dl = max(lod + log2(fr), 0.0);
                // у Луны полюса растянуты - берём только пояс средних широт
                du.y = 0.2 + 0.6 * abs(fract(du.y * 0.5) * 2.0 - 1.0);
                float w = det * smoothstep(5.0, 1.0, dl) * (o == 0 ? 1.0 : 0.8);
                if (w <= 0.0) continue;
                float dv = dot(textureLod(g_planets, vec3(du, 0.0), dl).rgb, vec3(0.3333)) / 0.19;
                alb *= mix(1.0, clamp(dv, 0.55, 1.6), 0.28 * w);
                if (look != 18) sl += ReliefSlope(textureLod(g_relief, vec3(du, 0.0), dl).rg) * 0.9 * w;
            }
        }
        nN = TiltNormal(n, S, sl);
        if (look == 14) {
            // мир лавы: расплав залил низины - дно кратеров и бассейны по настоящей карте
            // высот; чем горячее планета, тем выше уровень. На озёрах - остывающая корка:
            // её рисунок взят со снимка бурлящей поверхности Солнца
            float heat = clamp((teq - 300.0) / 1200.0, 0.0, 1.0);
            float lv = rm.rel < 0.5 ? mix(0.24, 0.35, heat) : mix(0.42, 0.54, heat);
            float hh = RMapH(rm, mu_, lod) + 0.012 * GFbmL(q * 60.0 + SeedOff(sd), 4, fp * 60.0);
            float lk = smoothstep(lv + 0.006, lv - 0.006, hh);
            float shore = exp(-pow((hh - lv) / 0.018, 2.0));
            alb = vec3(dot(alb, vec3(0.3333))) * mix(vec3(0.55, 0.47, 0.42), vec3(0.30, 0.25, 0.23), heat);
            // по широте снимок повторяется зеркально, поэтому стыков нет
            vec2 s1 = vec2(uv.x * 4.0 + 0.13, 0.12 + 0.76 * abs(fract(uv.y) * 2.0 - 1.0));
            vec2 s2 = vec2(uv.x * 9.0 + 0.41, 0.12 + 0.76 * abs(fract(uv.y * 2.5) * 2.0 - 1.0));
            float c1 = textureLod(g_sunMap, s1, max(lod + 1.5, 0.0)).r;
            float c2 = textureLod(g_sunMap, s2, max(lod + 2.7, 0.0)).r;
            float cr = smoothstep(0.12, 0.75, 0.6 * c1 + 0.4 * c2);
            // корка почти чёрная, в разломах и у берега - красное, в самых горячих местах жёлтое.
            // Яркость - относительно света звезды: глаз подстроен под дневную сторону
            float ht = clamp(0.03 + 0.95 * pow(cr, 5.0) + 0.55 * shore * cr, 0.0, 1.0);
            vec3 hot = mix(vec3(0.045, 0.006, 0.002), vec3(0.36, 0.036, 0.005), smoothstep(0.05, 0.50, ht));
            hot = mix(hot, vec3(1.50, 0.58, 0.11), smoothstep(0.38, 0.90, ht));
            em = hot * dot(E, vec3(0.3333)) * lk;
            // зарево на склонах вокруг озёр
            em += vec3(0.10, 0.014, 0.003) * dot(E, vec3(0.3333)) * smoothstep(0.07, 0.0, hh - lv) * (1.0 - lk);
            alb *= 1.0 - 0.75 * lk;
            nN = normalize(mix(nN, n, lk));
        }
        // тени валов и гор: идём к звезде по карте высот
        if (rm.rel > -0.5 && mu0 < 0.6 && mu0 > -0.08) {
            float dep = rm.hr * rm.k;
            vec3 Lq = BodyRot(Ldir, S, -rot);
            vec3 Lt = normalize(Lq - q * dot(Lq, q));
            float tanE = mu0 / sqrt(max(1.0 - mu0 * mu0, 1e-4));
            float h0 = RMapH(rm, mu_, lod) * dep;
            float far_ = min(1.2 * dep / max(tanE, 0.03), 0.12);
            float st = max(fp * 1.5, 0.0012);
            for (int s = 0; s < DYN(14); s++) {
                float x = (float(s) + 1.0) / 14.0;
                float dist = st + far_ * x * x;
                float hs = RMapH(rm, RMapUV(rm, PlanetUV(i, normalize(q + Lt * dist))), max(lod, log2(max(far_ * x * 0.12 / 0.00153, 1.0)))) * dep;
                float soft = 0.0004 + dist * (angL + 0.01);
                shadow = min(shadow, smoothstep(-soft, soft, h0 + dist * tanE + 0.5 * dist * dist - hs));
            }
        }
    } else if (look <= 8) {
        alb = textureLod(g_planets, vec3(uv, float(PlanetLayer(look))), lod).rgb;
        // карта Марса пересыщена: глазом он охристо-бурый, а не кирпично-алый
        if (look == 1) alb = mix(vec3(dot(alb, vec3(0.3, 0.55, 0.15))), alb, 0.42) * vec3(1.0, 0.95, 0.9);
        // Юпитер: карта в усиленных цветах, глазом пояса кремовые и бурые, без голубого
        if (look == 3) { float jl = dot(alb, vec3(0.3, 0.55, 0.15)); alb = mix(vec3(jl) * vec3(1.06, 1.0, 0.88), alb, 0.45); }
        // Сатурн глазом бледно-золотистый, карта желтее
        if (look == 4) alb = mix(vec3(dot(alb, vec3(0.3, 0.55, 0.15))), alb, 0.55);
        // Венера глазом - почти ровная кремовая: узоры облаков видны только в ультрафиолете
        if (look == 7) alb = vec3(0.92, 0.86, 0.7) * (0.84 + 0.55 * (dot(alb, vec3(0.3, 0.5, 0.2)) - 0.54));
        // мелкая деталь, когда карта уже размыта (подлетели близко)
        float det = clamp(-lod * 0.5, 0.0, 1.0);
        if (det > 0.0) {
            vec3 o = SeedOff(float(look) * 7.0);
            if (look == 0 || look == 1 || look == 8) alb *= 1.0 + det * 0.18 * GFbmL(q * 300.0 + o, 5, fp * 300.0);
            if (look == 3 || look == 4) {
                vec3 e2 = cross(S, e1);
                alb *= 1.0 + det * 0.12 * GFbmL(GWarp(vec3(dot(q, e1) * 60.0, asin(clamp(dot(q, S), -1.0, 1.0)) * 500.0, dot(q, e2) * 60.0) + o, 0.6), 5, fp * 500.0);
            }
        }
    }
    // запечь ещё не успели или не хватило места: берём карту похожей планеты
    else alb = textureLod(g_planets, vec3(uv, float(PlanetLayer(look == 15 ? 3 : (look == 16 || look == 30 ? 5 : 1)))), lod).rgb;
    // свой оттенок и отражательная способность из панели
    alb *= g_bodyC[i].rgb * g_bodyC[i].w;

    if (look == 29) water = 0.0;
    bool giant = look == 3 || look == 4 || look == 5 || look == 6 || look == 15 || look == 16 || look == 30;
    bool airless = look == 0 || look == 8 || look == 9 || look == 10 || look == 13 || (look >= 17 && look <= 25 && look != 21)
                || (baked && !giant && A.on < 0.5);
    float mus = SoftMu(mu0, angL);
    // склон к звезде светлее, от неё темнее; дальше терминатора шара свет не заходит
    float muN0 = dot(nN, Ldir);
    float musN = SoftMu(muN0, angL) * smoothstep(-angL - 0.03, angL + 0.01, mu0) * shadow;
    float muNv = clamp(dot(nN, V), 0.0, 1.0);
    float diff;
    if (airless) {
        // реголит рассеивает назад: полная Луна почти без потемнения к краю
        float ls = 2.0 * musN / (max(musN, 0.0) + muNv + 1e-3);
        diff = mix(musN, ls, 0.7);
        // эффект оппозиции: в полнолуние поверхность заметно ярче
        diff *= 1.0 + 0.3 * pow(max(dot(V, Ldir), 0.0), 40.0);
    } else if (giant) {
        diff = pow(max(mus, 0.0), 1.1) * pow(max(mu, 0.05), 0.12);
    } else diff = musN;
    // рассеянный свет неба на дневной стороне
    vec3 sky = A.on > 0.5 ? (1.0 - exp(-(A.bR * A.hR + A.bMs * A.hM))) * 0.35 * smoothstep(-0.15, 0.3, mu0) : vec3(0.0);
    if (baked) {
        // свет, рассеянный по дороге, приходит на землю синевой неба: снег у полюсов белый
        Tsun = mix(Tsun, vec3(dot(Tsun, vec3(0.3333))), 0.65);
        Tv = mix(Tv, vec3(dot(Tv, vec3(0.3333))), 0.5);
    }
    vec3 Ls = E * Tsun;
    vec3 ground = alb * (Ls * diff + E * sky);
    if (water > 0.0) {
        // солнечный блик: GGX, шероховатость от ветра, Френель воды
        vec3 h = normalize(Ldir + V);
        float nh = max(dot(n, h), 0.0);
        float a2 = 0.1 * 0.1;
        float D = a2 / (3.14159 * pow(nh * nh * (a2 - 1.0) + 1.0, 2.0));
        float F = 0.02 + 0.98 * pow(1.0 - max(dot(h, V), 0.0), 5.0);
        float G = mus * mu / max(mus + mu - mus * mu, 1e-3);
        ground += Ls * water * (1.0 - cl) * D * F * G / max(4.0 * mu, 0.05);
        // небо отражается в воде у края
        ground += E * sky * water * F * 0.6;
    }
    if (cl > 0.0) {
        // облака выше поверхности: освещены чуть дальше терминатора, отбрасывают тень
        vec3 Lq = BodyRot(Ldir, S, -rot);
        float shift = 0.0015 * sqrt(max(1.0 - mu0 * mu0, 0.0)) / max(mu0, 0.2);
        vec3 qs = normalize(q + (Lq - dot(Lq, q) * q) * shift);
        float clS;
        if (baked) clS = smoothstep(0.03, 0.9, textureLod(g_bakeAlb, vec3(PlanetUV(i, qs) + vec2(g_bodyK[i].z > 0.5 ? 0.0 : iTime * 0.0012, 0.0), slot), lod).a);
        else clS = look == 2 ? smoothstep(0.04, 0.85, textureLod(g_earth, vec3(PlanetUV(i, qs), 0.0), lod).a) : cl;
        ground *= 1.0 - 0.55 * clS * (1.0 - cl);
        float cmu = SoftMu(mu0 + 0.03, angL + 0.02);
        // верх облаков на высоте ~1-2 шкал: воздуха над ними втрое меньше
        vec3 Tc = A.on > 0.5 ? exp(-SunTau(A, 1.0 + 1.2 * A.hR, mu0)) : vec3(1.0);
        // облака освещены и сверху, и рассеянным в них самих светом - край не чёрный
        // объём: сторона клуба к звезде светлее, обратная в собственной тени (у
        // терминатора тени длиннее - рельеф облаков виден сильнее)
        float clR = clS;
        if (baked) {
            float sr = 0.005 * (1.0 + 2.0 * sqrt(max(1.0 - mu0 * mu0, 0.0)));
            vec3 qr = normalize(q + (Lq - dot(Lq, q) * q) * sr);
            clR = smoothstep(0.03, 0.9, textureLod(g_bakeAlb, vec3(PlanetUV(i, qr) + vec2(g_bodyK[i].z > 0.5 ? 0.0 : iTime * 0.0012, 0.0), slot), lod + 0.5).a);
        }
        float relief = clamp(1.0 + 1.4 * (cl - clR), 0.55, 1.2);
        vec3 cloud = vec3(0.92) * (E * Tc * (0.12 + 0.88 * cmu) * smoothstep(-0.06, 0.1, mu0) * relief + E * sky * 1.3);
        // путь к камере над облаками короче; потерянный синий частью возвращает многократное рассеяние
        vec3 Tcv = pow(Tv, vec3(0.33));
        Tcv = mix(Tcv, vec3(dot(Tcv, vec3(0.3333))), 0.5);
        col = mix(ground * Tv, cloud * Tcv, cl);
    } else col = ground * Tv;
    // огни городов на ночной стороне
    if (look == 2) {
        float night = smoothstep(0.08, -0.12, mu0);
        vec3 lights = textureLod(g_earth, vec3(uv, 1.0), max(lod - 1.0, 0.0)).rgb;
        lights = max(lights - 0.03, 0.0);
        col += lights * lights * vec3(1.0, 0.78, 0.48) * night * (1.0 - 0.75 * cl) * length(E) * 0.35 * Tv;
    }
    // свет звёзд и отражённый свет соседей: ночная сторона не совсем чёрная
    col += alb * length(E) * 0.0025 * Tv;
    if (look == 2) {
        // лунная ночь: видны облака и берега, под овалом сияния они зеленеют
        float nt = smoothstep(0.05, -0.20, mu0);
        vec3 S = g_bodyS[i].xyz, e1 = g_bodyX[i].xyz, e2 = cross(S, e1);
        vec3 Mq = cos(1.4084) * (cos(-1.2688) * e1 + sin(-1.2688) * e2) + sin(1.4084) * S;
        float cl0 = acos(clamp(abs(dot(n, BodyRot(Mq, S, g_bodyS[i].w))), 0.0, 1.0));
        vec3 sc = mix(alb, vec3(0.75), cl);
        col += sc * length(E) * nt * (vec3(0.70, 0.85, 1.15) * 0.020 * (0.35 + 0.65 * max(dot(nN, normalize(S + 0.8 * e2)), 0.0))
             + vec3(0.10, 0.85, 0.36) * 0.016 * exp(-pow((cl0 - 0.375) / 0.065, 2.0))) * Tv;
    }
    // лава светится и сквозь ночь; через облака - размыто
    col += em * Tv * (1.0 - 0.6 * cl);
    // свет диска дыры
    if (g_bhOn > 0.5) {
        vec3 d = -p; float r = length(d);
        float k = iBrightmut * 18.0 * iOuterRadiusRs / (r * r + 1.0);
        col += alb * vec3(1.0, 0.72, 0.45) * g_iDiskColor * k * clamp(dot(nN, d / r) * 0.8 + 0.2, 0.0, 1.0);
    }
    return col;
}

// Полярные сияния и свечение верхней атмосферы Земли. Видно на ночной стороне и над краем.
// o, d - луч в осях планеты (R = 1), [tA, tB] - его кусок в атмосфере.
vec3 EarthGlow(int i, vec3 o, vec3 d, float tA, float tB, vec3 L, float jit) {
    vec3 S = g_bodyS[i].xyz, e1 = g_bodyX[i].xyz, e2 = cross(S, e1);
    // магнитный полюс: 80.7° с. ш., 72.7° з. д., крутится вместе с Землёй
    vec3 Mq = cos(1.4084) * (cos(-1.2688) * e1 + sin(-1.2688) * e2) + sin(1.4084) * S;
    vec3 M = BodyRot(Mq, S, g_bodyS[i].w);
    vec3 col = vec3(0.0);
    // свечение кислорода на ~95 км: тонкий зелёный слой. Столб - по прицельному расстоянию.
    float tm = clamp(-dot(o, d), tA, tB);
    float rho = length(o + d * tm);
    for (int l = 0; l < 2; l++) {
        float ra = 1.0 + (l == 0 ? 95.0 : 250.0) / 6371.0, sg = (l == 0 ? 5.0 : 40.0) / 6371.0;
        float cA;
        if (rho >= ra) cA = exp(-pow((rho - ra) / sg, 2.0)) * 2.5 * sqrt(ra * sg);
        else {
            float ci = sqrt(max(1.0 - rho * rho / (ra * ra), 0.0));
            cA = sg * 1.7725 / max(ci, 1.41 * sqrt(sg / ra));
            // если луч упёрся в землю - только ближнее пересечение
            cA *= tB < -dot(o, d) ? 1.0 : 2.0;
        }
        col += (l == 0 ? vec3(0.3, 1.0, 0.42) * 0.9 : vec3(1.0, 0.3, 0.25) * 0.12) * cA * smoothstep(0.1, -0.1, dot(normalize(o + d * tm), L));
    }
    // Сияние - тонкие (~20 км) занавеси вдоль силовых линий, а не лента: луч камеры
    // протыкает каждую, вклад прокола берём точно, через erf, поэтому складки резкие.
    float r0 = 1.0 + 88.0 / 6371.0, r1 = 1.0 + 420.0 / 6371.0;
    float b = dot(o, d), c1 = dot(o, o) - r1 * r1, D1 = b * b - c1;
    if (D1 <= 0.0) return col;
    float sa = max(-b - sqrt(D1), tA), sb = min(-b + sqrt(D1), tB);
    if (sb <= sa) return col;
    vec3 me1 = normalize(cross(M, abs(M.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), me2 = cross(M, me1);
    const int NA = 72;
    float t = iTime, dt = (sb - sa) / float(NA);
    vec3 Fp = vec3(0.0), au = vec3(0.0);
    bool have = false;
    for (int k = 0; k <= NA; k++) {
        float tt = sa + dt * clamp(float(k) + jit - 0.5, 0.0, float(NA));      // сдвиг против полос, зерно убирает накопление
        vec3 pp = o + d * tt;
        float r = length(pp);
        vec3 nn = pp / r;
        float hemi = dot(nn, M) < 0.0 ? -1.0 : 1.0, colat = acos(clamp(abs(dot(nn, M)), 0.0, 1.0));
        float dark = smoothstep(0.10, -0.10, dot(nn, L));          // днём сияние тонет в свете неба
        if (r < r0 || dark <= 0.0 || colat < 0.14 || colat > 0.66) { have = false; continue; }
        // вихри: занавес сминается в складки и завитки, они медленно ползут
        vec3 q = nn + 0.055 * vec3(GNoise(nn * 7.0 + t * 0.010), GNoise(nn * 7.0 + 5.3 + t * 0.012), GNoise(nn * 7.0 + 9.1))
                    + 0.0085 * vec3(GNoise(nn * 24.0 + t * 0.03), GNoise(nn * 24.0 + 4.7), GNoise(nn * 24.0 + 8.3 - t * 0.03))
                    + 0.0012 * vec3(GNoise(nn * 80.0 + t * 0.08), GNoise(nn * 80.0 + 3.1), GNoise(nn * 80.0 + 6.9));
        q = normalize(q);
        float cq = acos(clamp(abs(dot(q, M)), 0.0, 1.0));
        vec2 P = normalize(vec2(dot(q, me1), dot(q, me2)) + 1e-6);
        // ночью овал дальше от полюса
        float c0 = 0.335 - 0.055 * dot(nn, L);
        // линии диполя с высотой расходятся к экватору: занавес наклонён, сверху видна его высота
        vec3 F = cq - 0.5 * tan(cq) * (r - 1.0) - c0 - vec3(-0.022, 0.004, 0.034);              // три дуги
        float hk = (r - 1.0) * 6371.0;
        // рассеянный фон овала
        float df = exp(-pow((cq - c0) / 0.045, 2.0));
        au += vec3(0.16, 0.85, 0.36) * df * dark * smoothstep(92.0, 112.0, hk) * exp(-max(hk - 112.0, 0.0) / 45.0) * dt * 0.020;
        if (have) {
            for (int a = 0; a < 3; a++) {
                float w = a == 1 ? 0.0042 : 0.0030, dF = F[a] - Fp[a];
                float cr = abs(dF) > 1e-4 * w ? 0.8862269 * w / dF * (LayerErf(F[a] / w) - LayerErf(Fp[a] / w)) : exp(-(F[a] * F[a]) / (w * w));
                if (cr < 1e-3) continue;
                // точка прокола: высота и лучи берутся в ней, а не в узле шага
                float u = abs(dF) > 1e-6 ? clamp(F[a] / dF, 0.0, 1.0) : 0.5, h = (length(pp - d * dt * u) - 1.0) * 6371.0;
                float fa = float(a) * 7.3 + hemi * 3.0;
                float act = smoothstep(-0.30, 0.45, GNoise(vec3(P * 1.9, fa + t * 0.015)));
                act *= 0.35 + 0.65 * smoothstep(-0.4, 0.4, GNoise(vec3(P * 7.0, fa + 3.0 + t * 0.05)));
                float pxr = max(tt, 0.0) * gPixAng * 3.0;           // лучи мельче пикселя не рисуем
                float ra1 = GNoise(vec3(P * 42.0, fa + t * 0.20)), ra2 = GNoise(vec3(P * 150.0, fa + 1.0 + t * 0.45)) * smoothstep(0.004, 0.001, pxr);
                float ray = clamp(0.5 + 0.75 * ra1 + 0.55 * ra2, 0.0, 1.4);
                ray *= ray;
                // снизу резкий край, вверх луч тянется тем выше, чем он ярче
                float low = smoothstep(97.0, 106.0, h), g_ = low * exp(-max(h - 106.0, 0.0) / (30.0 + 105.0 * ray));
                float rd = smoothstep(150.0, 235.0, h) * exp(-max(h - 235.0, 0.0) / 70.0) * smoothstep(318.0, 262.0, h);
                float pk = smoothstep(88.0, 94.0, h) * smoothstep(106.0, 97.0, h);
                float sun = smoothstep(-0.32, -0.08, dot(nn, L)) * smoothstep(130.0, 220.0, h);      // верх на солнце - сиреневый
                vec3 e = vec3(0.24, 0.92, 0.46) * g_ * (0.30 + 0.85 * ray) + vec3(1.0, 0.13, 0.22) * rd * (0.10 + 0.22 * ray)
                       + vec3(1.0, 0.25, 0.75) * pk * act * ray * 0.35 + vec3(0.45, 0.32, 1.0) * sun * ray * 0.25;
                au += e * cr * dt * act * dark * (a == 1 ? 1.0 : 0.6);
            }
        }
        Fp = F; have = true;
    }
    gBeamLight = max(gBeamLight, smoothstep(0.0, 0.004, au.g));      // такие пиксели копим дольше
    return col + au * 130.0;
}

// Где кольца (в радиусах планеты): свои у сгенерированных, иначе как у Сатурна.
vec2 RingRange(int i) { return g_bodyR[i].y > 0.0 ? g_bodyR[i].xy : (BodyLook(i) == 6 ? vec2(1.54, 2.02) : (BodyLook(i) == 5 ? vec2(1.66, 2.56) : vec2(1.24, BodyLook(i) == 4 ? 2.345 : 2.27))); }

// Свои кольца: сотни колечек и щели между ними, как на снимках «Кассини» -
// плотность из шума по радиусу на нескольких масштабах, щели расчищены спутниками-пастухами.
// Мельче пикселя слои не считаем (иначе муар), их среднее остаётся.
vec4 RingProc(int i, float x, float lod) {
    vec4 r4 = g_bodyR[i];
    float u = (x - r4.x) / (r4.y - r4.x);
    if (u < 0.0 || u > 1.0) return vec4(0.0);
    float sd = r4.z;
    // размер пикселя в долях ширины колец
    float fu = exp2(lod) * 1.03 / 4096.0 / (r4.y - r4.x);
    float d = 0.5;
    float f = 4.0, a = 0.32;
    for (int k = 0; k < 7; k++) {
        float vis = smoothstep(1.0, 4.0, 1.0 / (f * max(fu, 1e-7)));
        d += a * GNoise(vec3(u * f, sd * 1.37, float(k) * 3.1)) * vis;
        f *= 2.6; a *= 0.72;
    }
    // щели: узкие, разной ширины
    for (int k = 0; k < 9; k++) {
        float fk = float(k);
        float g = SeedU(sd, 60.0 + fk);
        float w = mix(0.002, 0.025, SeedU(sd, 70.0 + fk) * SeedU(sd, 71.0 + fk));
        w = max(w, fu * 0.7);
        d *= 1.0 - exp(-pow((u - g) / w, 2.0)) * mix(0.7, 1.0, SeedU(sd, 80.0 + fk));
    }
    // широкие просветы, расчищенные спутниками, с рваным дном
    for (int k = 0; k < 4; k++) {
        float fk = float(k), g = 0.12 + 0.22 * (fk + 0.8 * SeedU(sd, 90.0 + fk)), w = mix(0.008, 0.034, SeedU(sd, 95.0 + fk));
        float in_ = 1.0 - smoothstep(w - max(0.0015, fu), w + max(0.0015, fu), abs(u - g));
        d *= 1.0 - in_ * (0.90 + 0.08 * GNoise(vec3(u * 300.0, sd, 3.0)));
    }
    // волны плотности от резонансов: гребни всё чаще и слабее наружу
    for (int k = 0; k < 7; k++) {
        float fk = float(k), g = SeedU(sd, 110.0 + fk), x1 = u - g, L = 0.035 + 0.05 * SeedU(sd, 120.0 + fk);
        if (x1 < 0.0 || x1 > 3.0 * L) continue;
        float fr = 60.0 + 1800.0 * x1;
        d *= 1.0 + 0.55 * sin(x1 * (60.0 + 900.0 * x1) * 6.2831853) * exp(-x1 / L) * smoothstep(0.5, 0.2, fr * fu);
    }
    // плотная середина, разреженные края
    d *= smoothstep(0.0, 0.06, u) * smoothstep(1.0, 0.85, u) * (0.6 + 0.6 * sin(3.14159 * pow(u, 0.8)));
    float op = clamp(d, 0.0, 1.0) * r4.w;
    // цвет: от ледяного серо-белого до пыльного рыжего; к краям пыльнее
    vec3 ice = vec3(0.86, 0.84, 0.8), dust = mix(vec3(0.78, 0.52, 0.3), vec3(0.62, 0.45, 0.38), SeedU(sd, 5.0));
    float mixk = SeedU(sd, 6.0);
    vec3 col = mix(ice, dust, clamp(mixk + 0.35 * GNoise(vec3(u * 9.0, sd, 7.0)) + 0.3 * (u - 0.5), 0.0, 1.0));
    col *= 0.85 + 0.3 * GNoise(vec3(u * 40.0, sd, 9.0)) * smoothstep(1.0, 4.0, 1.0 / (40.0 * max(fu, 1e-7)));
    return vec4(col * vec3(0.52, 0.55, 0.57), op);
}

// Кольцо: цвет и непрозрачность на расстоянии rho от центра планеты.
// Узкая щель в кольце: c - радиус, w - ширина (в радиусах планеты), pix - размер пикселя.
// Если щель уже пикселя, она не пропадает, а размазывается: прозрачность по доле ширины.
float RingGap(float x, float c, float w, float pix) {
    float hw = 0.5 * max(w, pix);
    float inside = 1.0 - smoothstep(hw - 0.3 * pix, hw + 0.3 * pix, abs(x - c));
    return 1.0 - (w / max(w, pix)) * inside;
}

// Тонкое колечко: c - радиус, w - ширина (в радиусах планеты), op - непрозрачность.
// Уже пикселя - размазываем на пиксель, яркость падает во столько же раз.
float RingLine(float x, float c, float w, float op, float pix) {
    float s = max(w, pix * 1.2);
    return op * w / s * (1.0 - smoothstep(0.35, 0.65, abs(x - c) / s));
}
// Кольца Урана (открыты в 1977-м, снимал «Вояджер-2») и Нептуна: измеренные радиусы.
// Настоящая ширина - от 2 до 96 км, поэтому нитки чуть усилены, иначе их не увидеть.
vec4 RingThin(int look, float x, float pix) {
    float a = 0.0;
    if (look == 6) {
        a += RingLine(x, 1.6370, 0.0009, 0.8, pix) + RingLine(x, 1.6524, 0.0010, 0.8, pix) + RingLine(x, 1.6660, 0.0010, 0.8, pix); // 6, 5, 4
        a += RingLine(x, 1.7497, 0.0022, 0.9, pix) + RingLine(x, 1.7866, 0.0022, 0.8, pix);      // альфа, бета
        a += RingLine(x, 1.8459, 0.0010, 0.7, pix) + RingLine(x, 1.8634, 0.0012, 0.95, pix);     // эта, гамма
        a += RingLine(x, 1.8897, 0.0018, 0.85, pix) + RingLine(x, 1.9570, 0.0010, 0.3, pix);     // дельта, лямбда
        a += RingLine(x, 2.0012, 0.0060, 0.95, pix);                                             // эпсилон - самое яркое
        a = a * 1.6 + 0.012 * smoothstep(1.54, 1.60, x) * smoothstep(2.02, 1.98, x);             // пыль между кольцами
        return vec4(vec3(0.34, 0.33, 0.32), clamp(a, 0.0, 0.95));
    }
    a += RingLine(x, 2.5412, 0.0030, 0.35, pix) + RingLine(x, 2.1482, 0.0040, 0.25, pix);        // Адамса, Леверье
    a += 0.010 * smoothstep(1.66, 1.70, x) * smoothstep(1.78, 1.74, x) + 0.008 * smoothstep(2.148, 2.16, x) * smoothstep(2.32, 2.30, x); // Галле, Лассел
    return vec4(vec3(0.42, 0.36, 0.32), clamp(a, 0.0, 0.6));
}

vec4 RingTex(int i, float rho, float R, float lod) {
    int lk = BodyLook(i);
    if (lk == 5 || lk == 6) return RingThin(lk, rho / R, exp2(lod) * 1.03 / 4096.0);
    if (g_bodyR[i].y > 0.0) return RingProc(i, rho / R, lod);
    float x = rho / R;
    float u = (x - 1.24) / 1.03;
    bool sat = BodyLook(i) == 4;
    // кольцо F (140 180 км): за краем текстуры, ядро ~50 км и пыльная оболочка
    if (sat && u > 1.0) {
        float pix = exp2(lod) * 1.03 / 4096.0;
        float dx = x - 2.326;
        float s = max(0.0006, pix * 0.7);
        float a = 0.4 * (0.0006 / s) * exp(-dx * dx / (s * s)) + 0.04 * exp(-pow(dx / 0.006, 2.0));
        // ядро неровное: сгустки и пряди
        a *= 0.75 + 0.5 * GNoise(vec3(x * 3000.0, 4.1, 2.3)) * smoothstep(0.003, 0.0005, pix);
        return vec4(vec3(0.55, 0.53, 0.5), clamp(a, 0.0, 1.0));
    }
    if (u < 0.0 || u > 1.0) return vec4(0.0);
    vec4 t = textureLod(g_planets, vec3(u, 0.5, 9.0), lod);
    // В картинке цвет уже умножен на непрозрачность (и до перевода из sRGB): без этого
    // разреженные кольцо C и деление Кассини выходили почти чёрными, а при наложении
    // умножались на неё второй раз. Снимаем, и поднимаем до настоящей яркости: кольцо B
    // почти такое же светлое, как сам Сатурн (I/F ~0.5), чуть теплее.
    t.rgb = t.rgb / pow(max(t.a, 0.12), 2.2);
    t.rgb = min(t.rgb * vec3(1.85, 1.72, 1.5), vec3(0.75));
    // кольцо C и деление Кассини - серые, темнее (в картинке синеватые)
    float lumR = dot(t.rgb, vec3(0.3, 0.55, 0.15));
    float grey = 1.0 - smoothstep(1.5, 1.56, x) + smoothstep(1.95, 1.97, x) * (1.0 - smoothstep(2.01, 2.03, x));
    // оттенок у колец один на всех - бежевый; полосы отличаются яркостью, а не цветом
    t.rgb = mix(vec3(lumR) * vec3(1.06, 0.99, 0.88), vec3(lumR) * vec3(0.95, 0.95, 0.97) * 0.75, grey);
    if (sat) {
        float pix = exp2(lod) * 1.03 / 4096.0;
        // Тысячи колечек, которых нет в текстуре (точка ~15 км): шум по радиусу, октавы
        // появляются, только когда пиксель меньше их шага - вдали не рябит.
        float fn = 0.0, f = 4000.0, a = 0.5;
        for (int k = 0; k < 6; k++) {
            float vis = smoothstep(0.5, 0.12, pix * f);
            fn += a * GNoise(vec3(x * f, float(k) * 3.1, 1.7)) * vis;
            f *= 2.3; a *= 0.72;
        }
        // в плотном кольце B колечки видны по яркости, в прозрачных C и A - по плотности
        t.rgb *= 1.0 + 0.28 * fn;
        t.a = clamp(t.a * (1.0 + 0.6 * fn * (1.0 - 0.6 * t.a)), 0.0, 1.0);
        // плато кольца C: ступеньки плотности с резкими краями
        if (x < 1.527) {
            float pl = smoothstep(0.55, 0.62, GNoise(vec3(x * 160.0, 9.0, 4.0)) * 0.5 + 0.5);
            t.a = clamp(t.a * (1.0 + 1.2 * pl), 0.0, 1.0);
        }
        // щели по данным «Кассини» (радиусы / 60 268 км)
        t.a *= RingGap(x, 1.2909, 0.0025, pix);   // Коломбо
        t.a *= RingGap(x, 1.4517, 0.0045, pix);   // Максвелл
        t.a *= RingGap(x, 1.9590, 0.0047, pix);   // Гюйгенс (в делении Кассини)
        t.a *= RingGap(x, 2.2165, 0.0054, pix);   // Энке
        t.a *= RingGap(x, 2.2647, 0.0007, pix);   // Килер
    }
    if (BodyLook(i) != 4) {
        // у чужих гигантов кольца свои: другой оттенок и плотность
        float sd = g_bodyY[i].x;
        t.rgb = mix(t.rgb, t.rgb * mix(vec3(0.7, 0.75, 0.85), vec3(1.0, 0.85, 0.7), SeedU(sd, 40.0)), 0.7);
        t.a *= mix(0.25, 0.9, SeedU(sd, 41.0));
    }
    return t;
}

// ---------- камни: кольца вблизи и пояс астероидов ----------
// Граница цикла зависит от uniform - драйвер не разворачивает его целиком: иначе сборка
// шейдера съедает гигабайты памяти.
vec3 RkHash(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
// Идём по клеткам; в клетке с вероятностью dens лежит глыба - эллипсоид со своими осями и
// поворотом. n - нормаль с кратерами Луны, cr - оттенок камня.
bool RockField(vec3 o, vec3 d, float tMin, float tMax, float s, float dens, float rMax, int steps, out float tH, out vec3 n, out float cr) {
    tH = 0.0; n = vec3(0.0, 1.0, 0.0); cr = 1.0;
    vec3 p = (o + d * tMin) / s;
    vec3 c = floor(p);
    vec3 sg = mix(vec3(1.0), vec3(-1.0), lessThan(d, vec3(0.0)));
    vec3 dd = 1.0 / max(abs(d), vec3(1e-7));
    vec3 tn = mix(c + 1.0 - p, p - c, lessThan(d, vec3(0.0))) * dd;
    float t = 0.0, tEnd = (tMax - tMin) / s;
    bool found = false;
    vec3 h = vec3(0.0), g = vec3(0.0), lo = vec3(0.0), ld = vec3(0.0), ax = vec3(1.0);
    mat3 M = mat3(1.0);
    float th = 0.0;
    for (int k = 0; k < DYN(steps); k++) {
        if (t > tEnd) break;
        h = RkHash(c + 0.5);
        if (h.x < dens) {
            g = RkHash(c.zxy + 71.5);
            // мелких много, крупных мало
            float r = rMax * (0.12 + 0.88 * h.y * h.y * h.y);
            vec3 v = p - (c + 0.5 + (g - 0.5) * (1.0 - 2.0 * r));
            vec3 a1 = normalize(g - 0.5 + 1e-3), a2 = normalize(cross(a1, h.zxy - 0.3));
            M = mat3(a1, a2, cross(a1, a2));
            ax = r * vec3(1.0, 0.62 + 0.33 * h.z, 0.5 + 0.35 * g.x);
            lo = (v * M) / ax; ld = (d * M) / ax;
            float qa = dot(ld, ld), qb = dot(lo, ld), qd = qb * qb - qa * (dot(lo, lo) - 1.0);
            th = qd > 0.0 ? (-qb - sqrt(qd)) / qa : -1.0;
            if (th > 0.0 && th < tEnd) { found = true; break; }
        }
        vec3 st = step(tn.xyz, tn.yzx) * step(tn.xyz, tn.zxy);
        st = st.x > 0.5 ? vec3(1.0, 0.0, 0.0) : (st.y > 0.5 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0));
        t = dot(tn, st);
        tn += st * dd; c += st * sg;
    }
    if (!found) return false;
    vec3 u = lo + ld * th;
    // бугры и вмятины глыбы, на них - кратеры с лунной карты
    vec3 q = u * 2.3 + g * 40.0, w = vec3(0.0);
    float am = 0.55;
    for (int k = 0; k < DYN(2); k++) {
        w += am * vec3(GNoise(q), GNoise(q + 7.0), GNoise(q + 13.0));
        q *= 3.0; am *= 0.5;
    }
    n = normalize(M * normalize(normalize(u / ax) + w));
    vec3 un = normalize(u);
    vec2 uv = vec2(atan(un.y, un.x) / 6.2831853 + g.y, 0.25 + 0.5 * acos(clamp(un.z, -1.0, 1.0)) / 3.14159);
    cr = clamp(dot(textureLod(g_planets, vec3(uv, 0.0), 3.0).rgb, vec3(0.3333)) / 0.19, 0.45, 1.7) * (0.75 + 0.5 * g.z);
    tH = tMin + th * s;
    return true;
}

// Кольца вблизи: слой глыб льда. Настоящий слой тоньше 100 м, его было бы не увидеть из
// корабля размером с планету - он утолщён, остальное как у «Кассини»: плотность по той же
// карте кольца, свет Солнца и тень планеты.
const float RING_CELL = 1.6e-4;      // клетка, радиусов планеты
float RingNear(float dist, float R) { return 1.0 - smoothstep(35.0, 85.0, dist / (RING_CELL * R)); }
// Главный пояс астероидов: 2.1-3.3 а.е. от Солнца, с провалами Кирквуда (резонансы с
// Юпитером). g_belt: xyz - Солнце, w - номер звезды + 1 (0 - пояса нет).
const float AU_ = 149597.87;
float BeltDens(float a) {
    float k = smoothstep(2.06, 2.2, a) * smoothstep(3.4, 3.15, a);
    k *= 1.0 - 0.92 * exp(-pow((a - 2.502) / 0.022, 2.0));
    k *= 1.0 - 0.80 * exp(-pow((a - 2.825) / 0.020, 2.0));
    k *= 1.0 - 0.75 * exp(-pow((a - 2.958) / 0.018, 2.0));
    return k;
}
vec3 BeltLight(vec3 p, out vec3 Ld) {
    int li = int(g_belt.w - 0.5);
    vec3 dl = g_bodyP[li].xyz - p;
    float D = length(dl);
    Ld = dl / D;
    float Rl = g_bodyP[li].w;
    return vec3(1.0, 0.98, 0.95) * pow(clamp(g_bodyM[li].z / 5800.0, 0.4, 5.0), 0.35) * 0.85 * g_bodyM[li].w * Rl * Rl / (D * D);
}
// издалека: каждый астероид - точка не мельче пикселя
vec3 BeltDots(vec3 A, vec3 Dn, float segEnd) {
    if (g_belt.w < 0.5) return vec3(0.0);
    vec3 rel = A - g_belt.xyz;
    vec3 add = vec3(0.0);
    // точки видны только со стороны: изнутри системы слои сливаются в полосы на небе, да и
    // настоящий пояс с Земли глазом не виден
    float away = smoothstep(0.25, 0.9, abs(rel.y) / AU_);
    if (away <= 0.0) return add;
    for (int l = 0; l < DYN(9); l++) {
        float yl = (float(l) - 4.0) * 0.052 * AU_;
        if (abs(Dn.y) < 1e-5) break;
        float t = (yl - rel.y) / Dn.y;
        if (t <= 0.0 || t > segEnd) continue;
        vec3 p = rel + Dn * t;
        float a = length(p.xz) / AU_;
        if (a < 2.0 || a > 3.5) continue;
        float fl = float(l) - 4.0;
        float k = BeltDens(a) * exp(-fl * fl * 0.13);
        float g = 0.016 * AU_, pix = t * gPixAng;
        vec2 cc = floor(p.xz / g);
        vec3 h = RkHash(vec3(cc, float(l) * 7.0 + 3.0));
        // клетка мельче пикселя - остаётся ровное слабое сияние
        float fine = smoothstep(0.5, 0.15, pix / g);
        float mean = 0.0016 * k;
        if (h.x < 0.12 * k && fine > 0.0) {
            vec3 q = vec3((cc.x + 0.25 + 0.5 * h.y) * g, yl, (cc.y + 0.25 + 0.5 * h.z) * g) - rel;
            float off = length(q - Dn * dot(q, Dn)) / max(length(q) * gPixAng, 1e-9);
            float mag = 0.03 + 0.5 * pow(fract(h.x * 971.3), 6.0);
            add += vec3(0.95, 0.88, 0.78) * mag * exp(-off * off / 0.9) * fine;
        }
        add += vec3(0.9, 0.84, 0.76) * mean * (1.0 - fine);
    }
    return add * away;
}
// Глыбы вокруг камеры: кольцо, в слое которого она стоит, или пояс астероидов (в
// кино-плотности: настоящие астероиды разделяют миллионы километров).
bool NearRocks(vec3 A, vec3 Dn, float segEnd, out float tH, out vec3 col) {
    tH = 1e30; col = vec3(0.0);
    int ir = -1;
    for (int i = 0; i < g_bodyN; i++) {
        if (BodyType(i) != BT_PLANET || g_bodyX[i].w < 0.5) continue;
        vec3 rel = A - g_bodyP[i].xyz;
        float y = dot(rel, g_bodyS[i].xyz), R = g_bodyP[i].w;
        if (abs(y) > 90.0 * RING_CELL * R) continue;
        float rho = length(rel - g_bodyS[i].xyz * y) / R;
        vec2 rr = RingRange(i);
        if (rho > rr.x - 0.02 && rho < rr.y + 0.02) { ir = i; break; }
    }
    vec3 o, d = Dn, c = vec3(0.0), S = vec3(0.0, 1.0, 0.0), e1 = vec3(1.0, 0.0, 0.0), e2 = vec3(0.0, 0.0, 1.0);
    float s, t0 = 0.0, t1, dens, rMax, H = 1.0, R = 1.0;
    if (ir >= 0) {
        c = g_bodyP[ir].xyz; S = g_bodyS[ir].xyz; e1 = g_bodyX[ir].xyz; e2 = cross(S, e1);
        R = g_bodyP[ir].w; s = RING_CELL * R; H = 2.0 * s;   // целое число клеток: глыбы не режутся
        vec3 rel = A - c;
        o = vec3(dot(rel, e1), dot(rel, S), dot(rel, e2)); d = vec3(dot(Dn, e1), dot(Dn, S), dot(Dn, e2));
        t1 = min(90.0 * s, segEnd);
        float dy = abs(d.y) > 1e-6 ? d.y : 1e-6;
        float a = (-H - o.y) / dy, b = (H - o.y) / dy;
        t0 = max(t0, min(a, b)); t1 = min(t1, max(a, b));
        if (t1 <= t0) return false;
        dens = RingTex(ir, length((o + d * mix(t0, t1, 0.4)).xz), R, 2.0).a;
        if (dens < 0.01) return false;
        rMax = 0.42;
    } else {
        if (g_belt.w < 0.5) return false;
        vec3 rel = A - g_belt.xyz;
        float k = BeltDens(length(rel.xz) / AU_) * exp(-pow(rel.y / (0.15 * AU_), 2.0));
        if (k < 0.02) return false;
        // точность: клетки считаем от ближайшего крупного узла, а не от Солнца
        s = 6.0;
        o = rel - floor(rel / (s * 4096.0)) * (s * 4096.0);
        t1 = min(segEnd, 70.0 * s); dens = 0.07 * k; rMax = 0.26;
    }
    vec3 n = vec3(0.0, 1.0, 0.0); float cr = 1.0;
    // у кольца вторая сетка - мелочь между крупными
    for (int k = 0; k < (ir >= 0 ? 2 : 1); k++) {
        float sc = k == 0 ? 1.0 : 0.25, dk = ir < 0 ? dens : (k == 0 ? 0.1 + 0.6 * dens : 0.7 * dens);
        float tE = min(min(t1, tH), k == 0 ? 1e30 : 26.0 * s);
        if (tE <= t0) continue;
        float tk, ck; vec3 nk;
        if (RockField(o + vec3(3.7, 0.25, 1.9) * s * float(k), d, t0, tE, s * sc, dk, rMax, 96, tk, nk, ck) && tk < tH) { tH = tk; n = nk; cr = ck; }
    }
    if (tH > 1e29) return false;
    vec3 nw = n.x * e1 + n.y * S + n.z * e2, p = A + Dn * tH, Ld;
    if (ir < 0) {
        vec3 E = BeltLight(p, Ld);
        vec3 tone = mix(vec3(0.16, 0.145, 0.13), vec3(0.34, 0.27, 0.21), step(1.0, cr));
        col = tone * cr * E * (max(dot(nw, Ld), 0.0) + 0.02) * 1.5;
        return true;
    }
    float aL;
    vec3 E = BodyLight(ir, p, Ld, aL);
    vec3 oc = p - c;
    float b = dot(oc, Ld);
    if (b < 0.0) E *= smoothstep(R * 0.97, R * 1.03, length(oc - Ld * b));
    // соседние глыбы заслоняют свет: в глубине слоя темнее
    float yy = clamp(dot(oc, S) * sign(dot(Ld, S)) / H * 0.5 + 0.5, 0.0, 1.0);
    vec3 ice = RingTex(ir, length(oc), R, 3.0).rgb;
    col = ice * 1.15 * cr * E * (max(dot(nw, Ld), 0.0) * mix(1.0, 0.25 + 0.75 * yy, dens) + 0.05);
    return true;
}

// ---------- сбор ----------

// Сколько тело светится вокруг себя: дальше этого радиуса свечение не считаем.
float BodyReach(int i) {
    int t = BodyType(i);
    float R = g_bodyP[i].w;
    if (t == BT_PULSAR || t == BT_MAGNETAR) return max(g_bodyF[i].y > 0.0 ? 0.7 * g_bodyG[i].w : 0.0, 10.0 * R);
    if (t == BT_PLANET) return 0.0;
    return R * 4.0;
}

// Линии орбит: оскулирующий эллипс вокруг родителя (g_bodyO - нормаль и номер родителя,
// g_bodyE - вектор эксцентриситета и большая полуось). Толщина - около пикселя,
// яркость не зависит от экспозиции (это разметка, а не свет).
vec4 OrbitLines(vec4 Result, vec3 A, vec3 Dn, float segEnd) {
    vec3 add = vec3(0.0);
    // Тела меньше пикселя: точка с тем же потоком, что дал бы диск (иначе далёкие
    // планеты и Солнце издалека просто исчезают). Поток = яркость диска * (R/пиксель)^2.
    for (int i = 0; i < g_bodyN; i++) {
        vec3 c = g_bodyP[i].xyz;
        float t = dot(c - A, Dn);
        if ((gDotDone & (1 << i)) != 0 || t <= 0.0 || t > segEnd * 1.001) continue;
        float dcam = length(c - gCamPos);
        float pix = dcam * gPixAng;
        float R = g_bodyP[i].w;
        // точкой - до 1.5 пикселя, ореол (рассеяние в глазу/оптике) - пока тело мельче 5
        if (R > 5.0 * pix) continue;
        if (BodyType(i) == BT_STAR || BodyType(i) == BT_WD) continue;      // звезду издалека рисует StarGlare
        float perp = length(A + Dn * t - c);
        if (perp > 10.0 * pix) continue;
        gDotDone |= 1 << i;
        int ty = BodyType(i);
        vec3 L;
        if (ty == BT_PLANET) {
            vec3 Ld; float aL;
            vec3 E = BodyLight(i, c, Ld, aL);
            vec3 V = normalize(gCamPos - c);
            float ph = 0.5 * (1.0 + dot(V, Ld));       // освещённая доля диска
            L = E * 0.3 * ph * g_bodyC[i].rgb * g_bodyC[i].w;
        } else if (ty == BT_STAR || ty == BT_WD) L = StarLightCol(i) * g_bodyC[i].rgb;
        else if (ty == BT_HOLE) L = vec3(0.0);
        else L = vec3(0.5, 0.7, 1.0) * g_bodyM[i].w;
        float flux = R * R / (pix * pix);
        float k = flux * exp(-perp * perp / (pix * pix)) * smoothstep(1.5, 0.8, R / pix);
        // ореол: мягкий, с долей потока ~10%; у диска только снаружи края
        float h = flux * 0.022 * exp(-perp / (1.7 * pix)) * smoothstep(5.0, 2.0, R / pix) * smoothstep(0.7 * R, 1.3 * R, perp + 0.5 * pix);
        add += L * (k + h) * g_exposure;
    }
    Result.rgb += min(add, vec3(60.0)) * (1.0 - Result.a);
    add = vec3(0.0);
    if (g_orbits == 0) return Result;
    for (int i = 0; i < g_bodyN; i++) {
        int par = int(g_bodyO[i].w + 0.5);
        if (g_bodyO[i].w < -0.5 || par >= g_bodyN) continue;
        vec3 nrm = g_bodyO[i].xyz;
        float den = dot(Dn, nrm);
        if (abs(den) < 1e-5) continue;
        vec3 c = g_bodyP[par].xyz;
        float t = dot(c - A, nrm) / den;
        // допуск на стыке шагов: на миллионах единиц float теряет точность
        if ((gOrbDone & (1 << i)) != 0 || t <= 0.0 || t > segEnd * 1.001) continue;
        gOrbDone |= 1 << i;
        vec3 p = A + Dn * t;
        vec3 rel = p - c;
        float rl = length(rel);
        vec3 ev = g_bodyE[i].xyz;
        float e = min(length(ev), 0.98);
        float a = g_bodyE[i].w;
        float cn = e > 1e-5 ? dot(rel, ev) / (rl * length(ev)) : 1.0;
        float rr = a * (1.0 - e * e) / (1.0 + e * cn);
        vec3 rad = rel / max(rl, 1e-9);
        // точка эллипса под тем же углом, что и пересечение: её расстояние до луча на
        // экране (делить на её собственную дальность - при взгляде вскользь пересечение
        // уходит далеко за эллипс, и с его дальностью линия рассыпалась в шум)
        vec3 wq = (c - A) + rad * rr;   // не p + rad*(rr - rl): при далёком p вычитание съедает точность
        float px = dot(wq, Dn) <= 0.0 ? 1e9 : length(wq - Dn * dot(wq, Dn)) / max(length(A + wq - gCamPos) * gPixAng, 1e-12);
        // Орбита почти ребром: луч пересекает плоскость далеко от эллипса, и оценка
        // выше рвёт линию в пунктир. Тогда берём точки, где проекция луча на плоскость
        // пересекает эллипс, и меряем от них до луча на экране.
        if (px > 1.0) {
            vec3 nu = normalize(nrm);
            vec3 Ac = A - c;
            float hA = dot(Ac, nu);
            vec3 Ap = Ac - nu * hA, Dp = Dn - nu * dot(Dn, nu);
            vec3 eh = e > 1e-5 ? ev / length(ev) : vec3(0.0);
            float ell = a * (1.0 - e * e);
            float u0 = dot(Ap, eh), u1 = dot(Dp, eh), K = ell - e * u0;
            float qa = dot(Dp, Dp) - e * e * u1 * u1;
            float qb = 2.0 * (dot(Ap, Dp) + e * u1 * K);
            float qc = dot(Ap, Ap) - K * K;
            float qd = qb * qb - 4.0 * qa * qc;
            if (qa > 1e-12 && qd >= 0.0) {
                float sq = sqrt(qd);
                for (int r = 0; r < 2; r++) {
                    // устойчивая форма корней: без вычитания близких чисел
                    float qq = -0.5 * (qb + (qb >= 0.0 ? sq : -sq));
                    float tr = r == 0 ? qq / qa : (abs(qq) > 1e-30 ? qc / qq : -1.0);
                    if (tr < 0.0 || tr > segEnd || K - e * u1 * tr < 0.0) continue;
                    vec3 w = Dp * tr - nu * hA;            // от A до точки эллипса
                    if (dot(w, Dn) <= 0.0) continue;       // за спиной
                    float off = length(w - Dn * dot(w, Dn));
                    float dq = length(A + w - gCamPos);
                    px = min(px, off / max(dq * gPixAng, 1e-12));
                }
            }
        }
        if (px > 3.0) continue;
        // ~1.5 пикселя: тоньше - на пологих участках центры пикселей проскакивают мимо
        float line = exp(-px * px / 1.7) * 0.75;
        // у самого тела линия гаснет, чтобы не резала его
        float db = length(p - g_bodyP[i].xyz);
        line *= smoothstep(1.5, 6.0, db / max(g_bodyP[i].w, 1e-6));
        bool moon = BodyType(par) == BT_PLANET;
        vec3 col = moon ? vec3(0.42, 0.46, 0.5) : vec3(0.32, 0.46, 0.7);
        add += col * line * (moon ? 0.5 : 0.7);
    }
    Result.rgb += add * (1.0 - Result.a);
    return Result;
}

// Для прямого луча из камеры: где он упрётся в первую поверхность.
vec4 BodiesFar(vec4 Result, vec3 A, vec3 Dn) {
    float segEnd = 1e12;
    for (int i = 0; i < g_bodyN; i++) {
        vec3 oc = A - g_bodyP[i].xyz;
        float R = g_bodyP[i].w;
        float b = dot(oc, Dn), cc = dot(oc, oc) - R * R;
        float disc = b * b - cc;
        float t0 = disc < 0.0 ? -1.0 : (cc < 0.0 ? 0.0 : -b - sqrt(disc));
        if (t0 >= 0.0 && t0 < segEnd) segEnd = t0;
        // у самого кольца глыбы сплошные: далёкие точки сквозь них не видны
        if (BodyType(i) == BT_PLANET && g_bodyX[i].w > 0.5) {
            float dn = dot(Dn, g_bodyS[i].xyz), tr = -dot(oc, g_bodyS[i].xyz) / (abs(dn) > 1e-6 ? dn : 1e-6);
            if (tr > 0.0 && tr < segEnd && RingNear(tr, R) > 0.5) {
                float rho = length(oc + Dn * tr) / R; vec2 rr = RingRange(i);
                if (rho > rr.x && rho < rr.y) segEnd = tr;
            }
        }
    }
    Result.rgb += (1.0 - Result.a) * BeltDots(A, Dn, segEnd);
    return OrbitLines(Result, A, Dn, segEnd);
}

// Свечение звёзд и пульсаров на отрезке [0, segEnd]: две точки со сдвигом от кадра к кадру.
vec4 BodiesGlow(vec4 Result, vec3 A, vec3 Dn, float segEnd, float jit) {
    vec3 glow = vec3(0.0);
    float expo = g_exposure;
    // свечение звёзд и пульсаров не выжигаем вместе с поверхностью: глаз видит ореол
    float gexp = min(expo, 4.0);
    for (int i = 0; i < g_bodyN; i++) {
        int ty = BodyType(i);
        if (ty == BT_PLANET || ty == BT_HOLE) continue;
        vec3 c = g_bodyP[i].xyz;
        float tc = clamp(dot(c - A, Dn), 0.0, segEnd);
        float dmin = length(A + Dn * tc - c);
        if ((ty == BT_PULSAR || ty == BT_MAGNETAR) && dmin < 5.5 * g_bodyG[i].w) {
            // вдоль длинного шага ширина, яркость и (у закрученных лучей) поворот оси
            // меняются - режем шаг на части; частей столько, чтобы ось за часть
            // повернулась меньше, чем на треть ширины луча
            float rr = length(A + Dn * (0.5 * segEnd) - c) + 1.0;
            float wb = 0.55 * g_bodyP[i].w + rr * 0.06 * g_bodyV[i].w;
            float turn = g_bodyX[i].z * segEnd * rr;
            // прямой луч считается через erf точно, ему хватает двух частей
            // лучи есть только у звезды: берём лишь ту часть отрезка, что рядом с ней
            float Lw = 5.5 * g_bodyG[i].w;
            float b0 = max(tc - Lw, 0.0), b1 = min(tc + Lw, segEnd);
            float bl = max(b1 - b0, 0.0);
            turn = g_bodyX[i].z * bl * rr;
            int parts = int(clamp(ceil(turn / (0.3 * wb)), abs(turn) < 0.02 * wb ? 2.0 : 3.0, 10.0));
            float part = bl / float(parts);
            for (int k = 0; k < 24; k++) {
                if (k >= parts || bl <= 0.0) break;
                glow += PulsarBeams(i, A + Dn * (b0 + part * float(k)), Dn, part, jit + 0.27 * float(k));
            }
        }
        if (ty == BT_STAR || ty == BT_WD) {
            // край и арки считаются точно, без выборок
            Result.rgb += (1.0 - Result.a) * StarLimb(i, A, Dn, segEnd) * gexp;
            gLayer.rgb += (1.0 - Result.a) * StarGlare(i, A, Dn, segEnd);
            if (dmin < 2.0 * g_bodyP[i].w) Result = StarLoops(i, Result, A, Dn, segEnd);
            continue;
        }
        float reach = BodyReach(i);
        if (reach <= 0.0 || dmin > reach) continue;
        int ns = (ty == BT_STAR || ty == BT_WD) ? 4 : 2;
        // выборки только там, где свечение есть: на длинном прямом отрезке иначе
        // почти все они уходят в пустоту
        float w0 = max(tc - reach, 0.0), w1 = min(tc + reach, segEnd);
        float wl = max(w1 - w0, 0.0);
        for (int k = 0; k < 4; k++) {
            if (k >= ns || wl <= 0.0) break;
            float tt = w0 + wl * (float(k) + fract(jit + 0.618 * float(k))) / float(ns);
            vec3 d = A + Dn * tt - c;
            float r = max(length(d), g_bodyP[i].w);
            vec3 e = PulsarGlow(i, d, r);
            // atan(0, 0) на оси диполя у некоторых драйверов даёт NaN - пиксель чернел навсегда
            if (any(isnan(e)) || any(isinf(e))) e = vec3(0.0);
            glow += e * (wl / float(ns));
        }
    }
    Result.rgb += glow * (1.0 - Result.a) * 0.5 * gexp;
    return Result;
}

// Луч от A до B (прямой отрезок): свечение тел по пути, атмосферы, кольца и попадание
// в поверхность. События на отрезке идут по порядку, ближнее первым.
vec4 BodiesColor(vec4 Result, vec3 A, vec3 B, vec4 P, float E, float jit, out bool hit) {
    hit = false;
    vec3 D = B - A;
    float len = length(D);
    if (len < 1e-7) return Result;
    vec3 Dn = D / len;
    vec3 V = -Dn;
    float expo = g_exposure;
    // где луч упрётся в непрозрачную поверхность: свечение считаем только до неё
    float segEnd = len;
    for (int i = 0; i < g_bodyN; i++) {
        vec3 oc = A - g_bodyP[i].xyz;
        float R = g_bodyP[i].w;
        float b = dot(oc, Dn), cc = dot(oc, oc) - R * R;
        float disc = b * b - cc;
        if (disc < 0.0) continue;
        float t0 = cc < 0.0 ? 0.0 : -b - sqrt(disc);
        if (t0 >= 0.0 && t0 < segEnd) segEnd = t0;
    }
    // глыбы вокруг камеры: кольца и пояс астероидов
    bool rock = false; vec3 rc = vec3(0.0);
    if (length(A - gCamPos) < 1e-3 * len + 1e-6 && Result.a < 0.5) {
        float tR; vec3 cR;
        if (NearRocks(A, Dn, segEnd, tR, cR)) { rock = true; segEnd = tR; rc = min(cR * expo, vec3(3e4)); }
    }
    Result = BodiesGlow(Result, A, Dn, segEnd, jit);
    if (rock) {
        Result.rgb += (1.0 - Result.a) * rc;
        Result.a = 1.0;
        hit = true;
        return Result;
    }
    float tCur = -1.0;
    // поверхность планеты считаем после цикла: функция большая, вызов должен быть один
    int sI = -1; vec3 sP = vec3(0.0), sN = vec3(0.0), sT = vec3(1.0), sAdd = vec3(0.0); Atm sAm = PlanetAtmo(0);
    for (int it = 0; it < 4; it++) {
        // ближайшее событие после tCur: 0 - поверхность, 1 - атмосфера, 2 - кольцо
        float tBest = 1e30; int iBest = -1, kind = -1;
        for (int i = 0; i < g_bodyN; i++) {
            vec3 oc = A - g_bodyP[i].xyz;
            float R = g_bodyP[i].w;
            bool planet = BodyType(i) == BT_PLANET;
            Atm am; float top = 0.0;
            if (planet) { am = PlanetAtmo(i); top = am.on > 0.5 && (gAtmDone & (1 << i)) == 0 ? am.top : 0.0; }
            float Rs = R * (1.0 + top);
            float b = dot(oc, Dn), cc = dot(oc, oc) - Rs * Rs;
            float disc = b * b - cc;
            if (disc >= 0.0) {
                float t0 = -b - sqrt(disc);
                if (cc < 0.0) t0 = 0.0;
                if ((gLimbDone & (1 << i)) == 0 && t0 > tCur && t0 <= len && t0 < tBest && -b + sqrt(disc) > 0.0) { tBest = t0; iBest = i; kind = top > 0.0 ? 1 : 0; }
            }
            if (planet && g_bodyX[i].w > 0.5 && (gRingDone & (1 << i)) == 0) {
                vec3 S = g_bodyS[i].xyz;
                float dn = dot(Dn, S);
                if (abs(dn) > 1e-6) {
                    float t = dot(g_bodyP[i].xyz - A, S) / dn;
                    if (t > tCur && t <= len && t < tBest) {
                        float rho = length(A + Dn * t - g_bodyP[i].xyz) / R;
                        vec2 rr = RingRange(i);
                        if (rho > rr.x && rho < rr.y) { tBest = t; iBest = i; kind = 2; }
                    }
                }
            }
        }
        if (iBest < 0) break;
        int i = iBest;
        vec3 c = g_bodyP[i].xyz;
        float R = g_bodyP[i].w;
        tCur = tBest;
        if (kind == 2) {
            gRingDone |= 1 << i;
            vec3 pr = A + Dn * tBest;
            vec3 S = g_bodyS[i].xyz;
            float lod = clamp(log2(max(length(pr - gCamPos) * gPixAng / max(abs(dot(Dn, S)), 0.03) / (1.03 * R / 4096.0), 1.0)), 0.0, 10.0);
            vec4 rt = RingTex(i, length(pr - c), R, lod);
            // рядом с камерой кольцо уже нарисовано глыбами - плоскую картинку убираем
            rt.a *= 1.0 - 0.93 * RingNear(length(pr - gCamPos), R);
            if (rt.a > 0.002) {
                vec3 Ldir; float angL;
                vec3 El = BodyLight(i, pr, Ldir, angL);
                // тень планеты на кольце (BodyLight пропускает саму планету)
                vec3 oc = pr - c;
                float b = dot(oc, Ldir), cq = dot(oc, oc) - R * R;
                if (b < 0.0) El *= smoothstep(R * 0.97, R * 1.03, length(oc - Ldir * b));
                // освещённая сторона ярче; с тёмной - только то, что просочилось
                float lit = sign(dot(Ldir, S)) == sign(dot(V, S)) ? 1.0 : 0.18 + 0.5 * (1.0 - rt.a);
                float ph = 0.8 + 0.4 * pow(max(dot(-V, Ldir), 0.0), 4.0);
                // слой с оптической толщиной tau (rt.a - непрозрачность при взгляде по
                // нормали): вскользь кольцо плотнее, а не ярче. Отражение слоя частиц -
                // Ломмель-Зеелигер: mu0 / (mu0 + mu) * (1 - exp(-tau (1/mu + 1/mu0)))
                float muV = max(abs(dot(V, S)), 0.02), muL = max(abs(dot(Ldir, S)), 0.02);
                float tau = -log(1.0 - clamp(rt.a, 0.0, 0.999));
                float aV = 1.0 - exp(-tau / muV);
                float refl = muL / (muL + muV) * (1.0 - exp(-tau * (1.0 / muV + 1.0 / muL)));
                vec3 rc = rt.rgb * El * lit * ph * refl * 1.8;
                Result.rgb += (1.0 - Result.a) * rc * expo;
                Result.a += (1.0 - Result.a) * aV;
            }
            continue;
        }
        if (kind == 1) {
            // атмосфера: вся хорда сразу (на её длине луч прямой), до поверхности или насквозь
            gAtmDone |= 1 << i;
            Atm am = PlanetAtmo(i);
            vec3 o = (A - c) / R;
            float b = dot(o, Dn), cT = dot(o, o) - (1.0 + am.top) * (1.0 + am.top);
            float dT = b * b - cT;
            float tA = max(-b - sqrt(max(dT, 0.0)), 0.0), tB = -b + sqrt(max(dT, 0.0));
            float cS = dot(o, o) - 1.0, dS = b * b - cS;
            bool surf = dS > 0.0 && -b - sqrt(dS) > 0.0;
            if (surf) tB = -b - sqrt(dS);
            vec3 Ldir; float angL;
            vec3 El = BodyLight(i, c + Dn * 0.0 + (o + Dn * tA) * R, Ldir, angL);
            vec3 Sc, T;
            AtmChord(am, o, Dn, tA, tB, Ldir, fract(jit * 7.31), Sc, T);
            // El - освещённость / pi (как у поверхности), а фазовая функция - на стерадиан
            vec3 add = Sc * El * 3.14159265;
            if (BodyLook(i) == 2) add += EarthGlow(i, o, Dn, tA, tB, Ldir, fract(jit * 3.7)) * length(El) * 0.15;
            float aT = 1.0 - dot(T, vec3(0.3333));
            if (surf) {
                vec3 p = c + (o + Dn * tB) * R;
                vec3 n = normalize(p - c);
                sI = i; sP = p; sN = n; sAm = am; sT = T; sAdd = add;
                break;
            }
            Result.rgb += (1.0 - Result.a) * min(add * expo, vec3(3e4));
            Result.a += (1.0 - Result.a) * aT;
            continue;
        }
        // поверхность без атмосферы (или звезда, пульсар)
        vec3 p = A + Dn * tBest;
        vec3 n = normalize(p - c);
        float mu = clamp(dot(n, V), 0.0, 1.0);
        float g = clamp(BodyFreq(i, p, P, E), 0.3, 3.0);
        int ty = BodyType(i);
        vec3 col;
        if (ty == BT_HOLE) col = vec3(0.0);   // горизонт: свет оттуда не выходит
        else if (ty == BT_PULSAR || ty == BT_MAGNETAR) col = PulsarSurface(i, n, mu, g);
        else if (ty == BT_PLANET && LimbMiss(i, n, V)) { gLimbDone |= 1 << i; continue; }
        else if (ty == BT_PLANET) { sI = i; sP = p; sN = n; sAm = PlanetAtmo(i); sAm.on = 0.0; break; }
        else col = StarSurface(i, n, mu, g, length(p - gCamPos) * gPixAng / (R * max(mu, 0.15)));
        Result.rgb += (1.0 - Result.a) * min(col * expo, vec3(3e4));
        Result.a = 1.0;
        hit = true;
        gHitBody = i; gHitDist = length(p - gCamPos);
        break;
    }
    if (sI >= 0) {
        vec3 col = PlanetSurface(sI, sP, sN, V, sAm, sT) + sAdd;
        Result.rgb += (1.0 - Result.a) * min(col * expo, vec3(3e4));
        Result.a = 1.0;
        hit = true;
        gHitBody = sI; gHitDist = length(sP - gCamPos);
    }
    return Result;
}

// ---------- лист кривизны ----------
// Как в gravity_sim: ровная сетка под сценой, каждая масса продавливает её по
// параболоиду Фламма z = 2 sqrt(rs (r - rs)). Лист - обычный предмет в пространстве,
// поэтому дыра его линзирует: за тенью видно и обратную сторону воронки.

float SheetDent(float rho, float m, float R, float edge) {
    if (m <= 0.0) return 0.0;
    float rs = 2.0 * m;
    float zE = 2.0 * sqrt(rs * max(edge - rs, 0.0));
    float z;
    if (rho >= R) z = 2.0 * sqrt(rs * max(rho - rs, 0.0));
    else {
        float zR = 2.0 * sqrt(rs * max(R - rs, 0.0));
        float slope = sqrt(rs / max(R - rs, 1e-3));
        z = zR - slope * (R * R - rho * rho) / (2.0 * R);
    }
    // к краю прогиб сходит на нет плавно, без излома: иначе там, где дальше
    // начинается ровный лист, линии сетки ломаются
    return min(z - zE, 0.0) * smoothstep(edge, 0.4 * edge, rho);
}

float SheetH(vec2 xz) {
    float edge = g_sheet.z;
    float h = 0.0;
    if (g_bhOn > 0.5) {
        h += SheetDent(length(xz), CONST_M, 2.0 * CONST_M, edge);
        if (BH2_ON) h += SheetDent(length(xz - g_bh2Pos.xz), g_bh2Mass, 2.0 * g_bh2Mass, edge);
    }
    for (int i = 0; i < g_bodyN; i++) {
        float rho = length(xz - g_bodyP[i].xz), R = g_bodyP[i].w;
        h += SheetDent(rho, g_bodyM[i].x, R, edge);
        // настоящий прогиб от планеты в миллионы раз меньше её размера и не виден;
        // на схемах его рисуют чашей шириной в несколько радиусов - так и тут
        if (BodyType(i) != BT_HOLE) h -= 1.1 * R * exp(-pow(rho / (3.0 * R), 2.0)) / max(g_sheet.y, 0.05);
    }
    for (int i = 0; i < 2; i++) h += SheetDent(length(xz - g_sheetS[i].xy), g_sheetS[i].z, g_sheetS[i].w, edge);
    // гравитационные волны рябят лист (точка - в осях мира: центр масс в g_sheetC)
    float w = GwSheet(vec3(xz.x, g_sheet.x, xz.y) - g_sheetC.xyz);
    return g_sheet.x + g_sheet.y * h + w;
}

// Цвет листа в точке p с нормалью n.
vec4 SheetShade(vec4 Result, vec3 p, vec3 n, vec3 cam) {
    vec2 uv = p.xz - g_sheetC.xz;
    float edge = g_sheet.z;
    // у горла дыры воронка уходит вниз - там сетка гаснет в темноту
    float throat = 1.0;
    // сетка уходит в горло до самого горизонта и только там гаснет
    if (g_bhOn > 0.5) throat *= smoothstep(1.0, 1.12, length(p.xz) / (2.0 * CONST_M));
    if (BH2_ON) throat *= smoothstep(1.0, 1.12, length(p.xz - g_bh2Pos.xz) / (2.0 * g_bh2Mass));

    float step_ = g_sheet.w;
    vec3 V = cam - p;
    float dist = length(V);
    V /= dist;
    float cosv = max(abs(dot(n, V)), 0.02);
    // сколько единиц листа приходится на пиксель: вдоль луча (вскользь клетки сжаты)
    // и поперёк; линии сглаживаем по худшему, иначе у горизонта муар
    float fpA = dist * gPixAng;
    float fp = fpA / cosv * max(n.y, 0.25);

    // ровная сетка, как на схемах кривизны. Где клетки мельче пары пикселей, их
    // сменяет сетка в 5 раз крупнее - так сетка видна и вблизи, и с высоты, без муара
    vec2 vx = normalize(V.xz + 1e-6);
    float fx = mix(fpA, fp, abs(vx.x)), fz = mix(fpA, fp, abs(vx.y));
    float lines = 0.0, carry = 1.0;
    for (int k = 0; k < 3; k++) {
        float sp = step_ * (k == 0 ? 1.0 : (k == 1 ? 5.0 : 25.0));
        vec2 cell = abs(fract(uv / sp + 0.5) - 0.5) * sp;
        float hw = clamp(0.9 * fpA, 0.035 * sp, 0.2 * sp);
        float lx = 1.0 - smoothstep(0.5 * hw - 0.5 * fx, 0.5 * hw + 0.5 * fx, cell.x);
        float lz = 1.0 - smoothstep(0.5 * hw - 0.5 * fz, 0.5 * hw + 0.5 * fz, cell.y);
        float blur = smoothstep(0.07 * sp, 0.2 * sp, max(fx, fz));   // клетки мельче пикселя
        lines += carry * (1.0 - blur) * max(lx, lz);
        carry *= blur;
    }
    lines += carry * 0.1;   // совсем вдали - ровный средний тон

    // глубина ямы: чем глубже, тем холоднее, у самого горла - фиолетовое свечение
    float depth = clamp((g_sheet.x - p.y) / max(6.0 * g_sheet.y * sqrt(2.0 * CONST_M * edge), 1.0), 0.0, 1.0);
    vec3 col = mix(vec3(0.62, 0.78, 0.9), vec3(0.42, 0.6, 0.95), depth);
    // крутые стенки чуть ярче - так лучше читается изгиб
    col *= 0.85 + 0.45 * (1.0 - n.y);

    // свет звёзд и диска на листе
    vec3 Ls = vec3(0.0);
    for (int j = 0; j < g_bodyN; j++) {
        int tj = BodyType(j);
        if (tj == BT_PLANET || tj == BT_HOLE) continue;
        vec3 d = g_bodyP[j].xyz - p;
        float r2 = dot(d, d);
        float R = g_bodyP[j].w;
        vec3 c = (tj == BT_PULSAR || tj == BT_MAGNETAR) ? vec3(0.5, 0.65, 1.0) * 4.0 : KelvinToRgb(clamp(g_bodyM[j].z, 1200.0, 40000.0));
        Ls += c * g_bodyM[j].w * R * R / r2 * (0.35 + 0.65 * max(dot(n, d * inversesqrt(r2)), 0.0)) * 14.0;
    }
    // донор и звезда, которую рвёт дыра, тоже подсвечивают лист под собой
    for (int j = 0; j < 2; j++) {
        if (g_sheetS[j].z <= 0.0) continue;
        vec3 d = vec3(g_sheetS[j].x, g_sheet.x + 2.0 * g_sheetS[j].w, g_sheetS[j].y) - p;
        float r2 = dot(d, d), R = g_sheetS[j].w;
        Ls += vec3(1.0, 0.72, 0.5) * R * R / (r2 + R * R) * 3.0 * (0.35 + 0.65 * max(dot(n, d * inversesqrt(r2)), 0.0));
    }
    if (g_bhOn > 0.5) {
        vec3 d = -p; float r2 = dot(d, d);
        Ls += vec3(1.0, 0.7, 0.42) * g_iDiskColor * iBrightmut * iOuterRadiusRs * 2.5 / (r2 + 4.0) * (0.35 + 0.65 * max(dot(n, d * inversesqrt(r2)), 0.0));
    }
    Ls = Ls / (1.0 + dot(Ls, vec3(0.33)));   // мягкий потолок, без пересвета

    // лист бесконечный: вдали растворяется, как в дымке, а не обрывается краем
    float far_ = 6.0 * edge;
    float fade = exp(-dist / (4.0 * far_)) * smoothstep(1.0, 0.75, dist / (5.0 * far_)) * throat;
    float a = lines * fade;
    vec3 lineCol = (col * 0.55 + Ls * 0.8) * g_sheetC.w;
    // гребни гравволн светятся, впадины темнее - спираль видна и там, где рябь пологая
    float gw = GwSheet(p - g_sheetC.xyz) / max(g_sheet.w, 1e-3);
    lineCol *= 1.0 + 0.6 * clamp(gw, -0.7, 0.9);
    Ls += vec3(0.3, 0.5, 1.0) * clamp(gw, 0.0, 1.0) * 0.25 * fade;
    // сам лист - тёмно-синяя ткань, почти непрозрачная: звёзды под ним не видны;
    // стенки воронки темнее (свет падает сверху), горло уходит в черноту
    float fill = 0.92 * smoothstep(1.0, 0.7, dist / (5.0 * far_)) * throat;
    vec3 fillCol = vec3(0.018, 0.03, 0.05) * (0.5 + 0.5 * n.y) + Ls * 0.05;
    Result.rgb += (1.0 - Result.a) * mix(fillCol * fill, lineCol, a);
    Result.a += (1.0 - Result.a) * max(fill, a);
    return Result;
}

vec4 SheetColor(vec4 Result, vec3 A, vec3 B, vec3 cam, inout float lastF) {
    // высоту в начале шага считаем заново: запомненная с прошлого шага бывает не от
    // этой точки (часть шагов лист пропускает) - тогда «пересечение» находилось там,
    // где его нет, и перед камерой вырастал клин
    float fa = A.y - SheetH(A.xz);
    float fb = B.y - SheetH(B.xz);
    lastF = fb;
    if (fa * fb > 0.0) return Result;
    // пересечение - делением пополам
    float t0 = 0.0, t1 = 1.0, f1 = fb;
    for (int k = 0; k < 9; k++) {
        float tm = 0.5 * (t0 + t1);
        vec3 pm = mix(A, B, tm);
        float fm = pm.y - SheetH(pm.xz);
        if (fm * fa > 0.0) { t0 = tm; fa = fm; } else { t1 = tm; f1 = fm; }
    }
    // последний шаг - по секущей: при взгляде вскользь ошибка вдоль луча иначе
    // больше ширины линии, и линии рвутся в пунктир
    float tc = t0 + (t1 - t0) * fa / (fa - f1 + sign(fa - f1) * 1e-9);
    vec3 p = mix(A, B, clamp(tc, t0, t1));
    // нормаль листа - по соседним высотам
    float e = 0.04 * g_sheet.w;
    float hx = SheetH(p.xz + vec2(e, 0.0)) - SheetH(p.xz - vec2(e, 0.0));
    float hz = SheetH(p.xz + vec2(0.0, e)) - SheetH(p.xz - vec2(0.0, e));
    vec3 n = normalize(vec3(-hx / (2.0 * e), 1.0, -hz / (2.0 * e)));
    return SheetShade(Result, p, n, cam);
}

// Луч ушёл за границу счёта: дальше лист ровный, пересечение - с плоскостью.
vec4 SheetFar(vec4 Result, vec3 o, vec3 d, vec3 cam, float lastF) {
    float y0 = g_sheet.x;
    float f = lastF > 1e8 ? o.y - y0 : lastF;
    if (f * d.y >= 0.0 || abs(d.y) < 1e-6) return Result;
    float t = -f / d.y;
    return SheetShade(Result, o + d * t, vec3(0.0, 1.0, 0.0), cam);
}
