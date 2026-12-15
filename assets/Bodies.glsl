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

int BodyType(int i) { return int(g_bodyM[i].y + 0.5); }
bool IsCompact(int i) { int t = BodyType(i); return t == BT_PULSAR || t == BT_MAGNETAR; }
int BodyLook(int i) { return int(g_bodyF[i].w + 0.5); }

// шум со знаком, примерно -1..1 (PerlinNoise даёт ~0.3..0.7 вокруг 0.5)
float BN(vec3 p) { return clamp((PerlinNoise(p) - 0.5) * 4.0, -1.0, 1.0); }

// Градиентный шум (гладкий, без «кирпичей» шума значений) - для поверхностей.
vec3 GHash(vec3 p) {
    p = vec3(dot(p, vec3(127.1, 311.7, 74.7)), dot(p, vec3(269.5, 183.3, 246.1)), dot(p, vec3(113.5, 271.9, 124.6)));
    return -1.0 + 2.0 * fract(sin(p) * 43758.5453123);
}
float GNoise(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec3 a = vec3(1.0, 0.0, 0.0), b = vec3(0.0, 1.0, 0.0), c = vec3(0.0, 0.0, 1.0);
    float n000 = dot(GHash(i), f), n100 = dot(GHash(i + a), f - a);
    float n010 = dot(GHash(i + b), f - b), n110 = dot(GHash(i + a + b), f - a - b);
    float n001 = dot(GHash(i + c), f - c), n101 = dot(GHash(i + a + c), f - a - c);
    float n011 = dot(GHash(i + b + c), f - b - c), n111 = dot(GHash(i + a + b + c), f - a - b - c);
    return 1.6 * mix(mix(mix(n000, n100, u.x), mix(n010, n110, u.x), u.y), mix(mix(n001, n101, u.x), mix(n011, n111, u.x), u.y), u.z);
}
float GFbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int k = 0; k < oct; k++) { s += a * GNoise(p); p = p * 2.03 + vec3(1.7, 9.2, 3.1); a *= 0.5; }
    return s;
}
// гребни: горы, трещины, разломы
float GRidged(vec3 p, int oct) {
    float a = 0.5, s = 0.0, w = 1.0;
    for (int k = 0; k < oct; k++) {
        float n = 1.0 - abs(GNoise(p));
        n *= n * w;
        w = clamp(n * 1.6, 0.0, 1.0);
        s += a * n; p = p * 2.07 + vec3(5.3, 1.1, 7.7); a *= 0.5;
    }
    return s;
}
vec3 GWarp(vec3 p, float k) {
    return p + k * vec3(GNoise(p + vec3(1.7, 0.0, 3.1)), GNoise(p + vec3(8.3, 2.8, 0.4)), GNoise(p + vec3(4.1, 6.6, 9.0)));
}
vec3 SeedOff(float s) { return vec3(fract(s * 0.1031), fract(s * 0.11369), fract(s * 0.13787)) * 97.0; }
float SeedU(float s, float k) { return fract(sin(s * 12.9898 + k * 78.233) * 43758.5453); }

// gPixAng и gCamPos объявлены в BufferA (нужны ещё звезде-донору)
// какие атмосферы и кольца этот луч уже прошёл (по битам тел)
int gAtmDone = 0;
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

// Поверхность звезды. fp - размер пикселя на поверхности в радиусах: мелкую
// грануляцию, которую не различить, заменяем средним (иначе рябь).
vec3 StarSurface(int i, vec3 n, float mu, float g, float fp) {
    vec3 S = g_bodyS[i].xyz;
    float T = g_bodyM[i].z;
    bool wd = BodyType(i) == BT_WD;
    // узор крутится вместе со звездой, экватор быстрее полюсов
    float lat = dot(n, S);
    vec3 q = BodyRot(n, S, -g_bodyS[i].w * (1.0 - 0.25 * lat * lat));
    vec3 o = SeedOff(float(i) * 3.7 + 1.0);
    float t = iTime * 0.02;
    // грануляция: светлые ячейки всплывающего газа, тёмные межгранульные дорожки
    float gs = wd ? 30.0 : 120.0;
    vec2 wg = Worley3(q * gs + o + vec3(0.0, t * 6.0, 0.0));
    float gran = 0.78 + 0.32 * smoothstep(0.0, 0.25, wg.y - wg.x) - 0.12 * wg.x;
    gran = mix(1.0, gran, smoothstep(3.0 / gs, 0.6 / gs, fp));
    // супергрануляция: по краям больших ячеек поле собирается в яркую сетку
    vec2 ws = Worley3(GWarp(q * 14.0 + o, 0.35));
    float net = (1.0 - smoothstep(0.0, 0.09, ws.y - ws.x)) * (0.55 + 0.45 * GFbm(q * 40.0 + o, 3));
    float mottle = GFbm(GWarp(q * 6.0 + o + vec3(t, 0.0, 0.0), 0.6) * 3.0, 6);
    float I = gran * (0.7 + 0.35 * mottle) + 0.4 * net;
    if (!wd) {
        // активные области в поясах широт 5-35°: яркие флоккулы, в середине пятна
        float alat = abs(lat);
        float belt = smoothstep(0.05, 0.15, alat) * smoothstep(0.62, 0.42, alat);
        float act = smoothstep(0.18, 0.42, GFbm(q * 1.7 + o + 31.0, 4)) * belt;
        float plage = act * smoothstep(-0.1, 0.5, GFbm(q * 22.0 + o + 5.0, 4));
        I += 0.75 * plage;
        vec2 wsp = Worley3(q * 9.0 + o + 77.0);
        float core = act * step(0.55, act);
        float umbra = smoothstep(0.075, 0.045, wsp.x) * core;
        float pen = smoothstep(0.15, 0.085, wsp.x) * core;
        // полутень - волокна по радиусу от пятна
        float fib = 0.75 + 0.25 * GNoise(vec3(atan(wsp.x, 0.01) * 40.0, wsp.x * 60.0, 3.0));
        I = mix(I, I * 0.55 * fib, pen);
        I = mix(I, 0.12, umbra);
    }
    // потемнение к краю: у Солнца u ~ 0.6 в видимом свете
    float limb = 1.0 - (wd ? 0.35 : 0.6) * (1.0 - sqrt(max(mu, 0.0)));
    float lum = pow(clamp(T / 5800.0, 0.4, 5.0), 0.35);
    vec3 col;
    if (StarFiltered(i)) {
        // в фильтре край не тёмный, а наоборот светится хромосферой
        float x = I * mix(0.72, 1.0, limb) + 0.25 * pow(1.0 - mu, 6.0);
        col = FilterRamp(pow(x, 1.6) * 0.8);
        // горячие и холодные звёзды в фильтре - чуть разного оттенка
        col *= mix(vec3(1.0), normalize(KelvinToRgb(clamp(T, 2000.0, 40000.0)) + 0.4) * 1.6, 0.25);
    } else {
        // глазом: яркость как T^4, цвет по температуре ячейки
        float Tl = T * pow(max(I, 0.05), 0.25);
        col = KelvinToRgb(clamp(Tl * g, 1200.0, 40000.0)) * I * limb;
        col *= mix(vec3(1.0, 0.85, 0.7), vec3(1.0), sqrt(max(mu, 0.0)));
    }
    return max(col, 0.0) * lum * pow(g, 1.5) * 0.85 * g_bodyM[i].w * g_bodyC[i].rgb;
}

// Над поверхностью: хромосфера с иглами спикул, протуберанцы над активными областями,
// слабая корона.
vec3 StarGlow(int i, vec3 d, float r) {
    float R = g_bodyP[i].w;
    float k = g_bodyF[i].z;
    if (k <= 0.0) return vec3(0.0);
    vec3 n = d / r;
    vec3 S = g_bodyS[i].xyz;
    float lat = dot(n, S);
    vec3 q = BodyRot(n, S, -g_bodyS[i].w * (1.0 - 0.25 * lat * lat));
    vec3 o = SeedOff(float(i) * 3.7 + 1.0);
    float x = max(r - R, 0.0) / R;
    float t = iTime;
    // спикулы: тонкие иглы плазмы, у каждой своя высота
    float sp = 0.006 + 0.01 * (0.5 + 0.5 * GNoise(q * 160.0 + vec3(0.0, 0.0, t * 0.05)));
    float chrom = exp(-x / 0.004) * 1.6 + exp(-x / sp) * 0.9;
    // протуберанцы: петли и языки над активными долготами, медленно меняются
    float act = smoothstep(0.1, 0.45, GFbm(q * 1.7 + o + 31.0, 4));
    vec3 pq = q * 7.0 + vec3(0.0, 0.0, x * 16.0) + vec3(t * 0.01);
    float strand = 1.0 - abs(GNoise(GWarp(pq, 0.5)));
    strand = pow(strand, 7.0) * (0.6 + 0.4 * GFbm(pq * 2.3, 3));
    float h = exp(-x / 0.045) * smoothstep(0.0, 0.006, x);
    float prom = strand * h * act * 3.5;
    // корона: лучи вдоль поля
    float str = 0.6 + 0.4 * GNoise(vec3(q.xz * 3.0, 1.0) + q * 2.0);
    float corona = exp(-x / (0.25 * str)) * 0.05;
    vec3 c;
    if (StarFiltered(i)) c = vec3(1.0, 0.34, 0.05) * (chrom * 3.0 + prom * 4.0) + vec3(1.0, 0.45, 0.15) * corona;
    else {
        vec3 kc = KelvinToRgb(clamp(g_bodyM[i].z, 1500.0, 40000.0));
        // глазом хромосфера и протуберанцы видны только розовой каймой при затмении
        c = vec3(1.0, 0.45, 0.5) * (chrom * 0.25 + prom * 0.4) + kc * corona * 1.5;
    }
    return c * k * g_bodyM[i].w * g_bodyC[i].rgb / R;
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
    float vein = 1.0 - abs(GNoise(GWarp(q * 4.5 + vec3(t * 0.2, 0.0, 0.0), 0.7)));
    vein = pow(vein, 9.0);
    float vein2 = pow(1.0 - abs(GNoise(flow * 7.0 + 3.0)), 12.0);
    // ячейки конвекции в плазме
    vec2 wc = Worley3(flow * 5.0);
    float cell = smoothstep(0.0, 0.3, wc.y - wc.x);
    // основа - сама плазма (перепады мягкие), жгуты - тонкие и не ярче шапок
    float I = Tm * (0.5 + 0.22 * f + 0.08 * cell) + (mag ? 0.07 : 0.22) * vein + (mag ? 0.03 : 0.1) * vein2;
    if (mag) {
        // у магнетара поле закручено: жгуты вытянуты вдоль широт
        vec3 e1 = normalize(cross(S, abs(S.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
        float la = asin(clamp(dot(q, S), -1.0, 1.0)), lo = atan(dot(q, cross(S, e1)), dot(q, e1));
        float tw = la * 5.0 + 0.9 * sin(lo + la * 2.0);
        float twist = pow(1.0 - abs(GNoise(vec3(cos(lo) * 1.2, sin(lo) * 1.2, tw * 3.0) + vec3(0.0, 0.0, t * 0.15))), 6.0);
        I += 0.04 * twist;
    }
    // горячие шапки там, где в кору бьют частицы из магнитосферы
    I += 0.6 * exp(-th * th / 0.025) * (0.8 + 0.2 * GNoise(q * 20.0 + t));
    // плотная атмосфера светится и с краю: мягкое потемнение, центр ярче
    I *= 0.62 + 0.38 * pow(max(mu, 0.0), 0.5);
    // маяк: когда луч смотрит на нас, звезда вспыхивает
    I *= 1.0 + 1.2 * g_bodyX[i].y;
    vec3 c0 = mag ? vec3(0.1, 0.02, 0.35) : vec3(0.0, 0.06, 0.32);
    vec3 c1 = mag ? vec3(0.45, 0.2, 1.0) : vec3(0.05, 0.38, 0.95);
    vec3 c2c = mag ? vec3(0.85, 0.6, 1.0) : vec3(0.3, 0.85, 1.0);
    vec3 c3 = vec3(0.92, 0.97, 1.0);
    vec3 col = mix(c0, c1, smoothstep(0.15, 0.6, I));
    col = mix(col, c2c, smoothstep(0.6, 1.0, I));
    col = mix(col, c3, smoothstep(1.0, 1.5, I));
    col *= (0.25 + 0.5 * min(I, 1.6)) * 0.7;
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
            if (mag) strand *= 0.6 + 0.4 * (0.5 + 0.5 * GNoise(vec3(L * 0.9, ph * 2.0, t * 0.6)));
            // плотность падает как поле ~ 1/r^3, к краю магнитосферы мягко гаснет
            float dens = strand * pow(R / r, 2.2) * smoothstep(Lmax * 1.5, Lmax * 0.6, L) * smoothstep(1.05 * R, 1.6 * R, L);
            col += (mag ? vec3(0.62, 0.48, 1.0) : vec3(0.48, 0.64, 1.0)) * dens * g_bodyF[i].x * 0.55 / R;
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
            float th = 0.05 * Rt * (0.7 + 0.6 * (0.5 + 0.5 * GNoise(vec3(cos(ph), sin(ph), 1.0) * 4.0)));
            float x1 = (rho - ringR) / th, y1 = h / (0.7 * th);
            float ring = exp(-x1 * x1 - y1 * y1);
            float knots = 0.0;
            if (ring > 1e-3) { float kn = 0.5 + 0.5 * GNoise(vec3(cos(ph) * 5.0, sin(ph) * 5.0, t * 0.08)); knots = 0.3 + 0.7 * kn * kn; }
            // тор: клочья
            float x2 = (rho - Rt) / (0.34 * Rt), y2 = h / (0.27 * Rt);
            float tor = exp(-x2 * x2 - y2 * y2);
            float turb = 0.0;
            if (tor > 2e-3) { turb = 0.5 + 0.5 * GFbm(d / Rt * 3.5 + vec3(0.0, t * 0.02, 0.0), 4); turb *= turb; }
            // струи вдоль оси вращения, с изгибом
            float jw = 0.04 * Rt + 0.06 * abs(h);
            float jet = 0.0;
            if (rho < 4.0 * jw + 0.12 * Rt) {
                vec3 jo = 0.08 * Rt * vec3(GNoise(vec3(h / Rt * 2.0, 0.0, 1.0)), 0.0, GNoise(vec3(h / Rt * 2.0, 3.0, 1.0)));
                float jr = length(pr - (jo - dot(jo, S) * S));
                jet = exp(-jr * jr / (jw * jw)) * exp(-abs(h) / (0.7 * Rt)) * smoothstep(0.6 * R, 2.0 * R, abs(h));
                if (jet > 1e-4) jet *= 0.55 + 0.45 * (0.5 + 0.5 * GNoise(vec3(abs(h) * 0.6 - t * 2.0, jr, 1.7)));
            }
            vec3 c = vec3(0.85, 0.9, 1.0) * ring * knots * 0.8 * boost
                   + vec3(0.36, 0.42, 0.95) * tor * turb * 0.05 * mix(1.0, boost, 0.5)
                   + vec3(0.6, 0.72, 1.0) * jet * 1.0;
            col += c * g_bodyF[i].y / max(Rt * 0.12, 0.2);
        }
    }
    // ореол у самой звезды
    col += (mag ? vec3(0.7, 0.6, 1.0) : vec3(0.6, 0.75, 1.0)) * (exp(-(r - R) / (0.25 * R)) * 0.3 + exp(-(r - R) / (1.2 * R)) * 0.05) / R * (1.0 + g_bodyX[i].y);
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
    vec3 cs = mag ? vec3(0.62, 0.4, 1.0) : vec3(0.42, 0.56, 1.0);
    vec3 w0 = A - c;
    float rmid = length(w0 + Dn * (0.5 * segLen));
    float fast = smoothstep(0.3, 0.1, g_bodyX[i].x);
    vec3 M = BodyRot(g_bodyG[i].xyz, S, -g_bodyX[i].z * rmid);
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
            float wmax = 1.15 * (0.7 * R + h * 0.09 * wb);
            if (q0 > 16.0 * wmax * wmax) continue;
            // луч расходится и рвётся: ширина и плотность гуляют вдоль длины
            float wob = GNoise(vec3(h * 0.12 - iTime * 0.6, side * 3.1, 2.2));
            float w = (0.7 * R + h * 0.09 * wb) * (0.8 + 0.35 * wob);
            float along = exp(-1.4 * h / Lb) * smoothstep(0.9 * R, 1.6 * R, h) * smoothstep(4.0 * Lb, 2.5 * Lb, h);
            float knots = 0.6 + 0.4 * (0.5 + 0.5 * GNoise(vec3(h * 0.3 - iTime * 5.0, side * 5.3, sqrt(q0) / w * 1.5)));
            float sc = 0.4 * w;
            float dens = exp(-q0 / (sc * sc)) * 2.2 + exp(-q0 / (w * w)) * 0.9 + exp(-q0 / (4.0 * w * w)) * 0.15;
            col += mix(cs, cc, exp(-q0 / (sc * sc))) * dens * along * knots * (0.55 / w) * (segLen / 3.0) * (1.0 - fast);
        }
        fast = max(fast, 0.0);
    } else if (fast < 1.0) for (int s = 0; s < 2; s++) {
        vec3 a = s == 0 ? M : -M;
        float b = dot(Dn, a), dd = dot(Dn, w0), e = dot(a, w0);
        float den = max(1.0 - b * b, 1e-4);
        float tc = (b * e - dd) / den;               // где прямая луча ближе всего к оси
        float h = e + b * clamp(tc, 0.0, segLen);    // высота над звездой вдоль оси там
        if (h < 0.9 * R) continue;
        vec3 pc = w0 + Dn * tc;
        float q0 = max(dot(pc, pc) - (e + b * tc) * (e + b * tc), 0.0);
        float w = 0.55 * R + h * 0.06 * wb;
        if (q0 > 12.0 * w * w || h > 5.0 * Lb) continue;   // мимо луча
        float along = exp(-h / Lb) * smoothstep(0.9 * R, 1.6 * R, h) * smoothstep(5.0 * Lb, 3.5 * Lb, h);
        // сгустки плазмы бегут вдоль луча
        float knots = 0.72 + 0.28 * GNoise(vec3(h * 0.25 - iTime * 5.0, float(s) * 5.3, 0.7));
        float sd = sqrt(den);
        float sc = 0.42 * w;
        float core = exp(-q0 / (sc * sc)) * sc / sd * 0.8862269 * (LayerErf((segLen - tc) * sd / sc) - LayerErf(-tc * sd / sc));
        float sh = exp(-q0 / (w * w)) * w / sd * 0.8862269 * (LayerErf((segLen - tc) * sd / w) - LayerErf(-tc * sd / w));
        col += (cc * core * 2.0 + cs * sh * 0.9) * along * knots * (0.55 / w) * (1.0 - fast);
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
            col += mix(cs, cc, 0.5) * (0.55 / w) * wall * duty * along * streak * segLen * 0.5 * fast * 0.9;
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
    if (l == 2) { a.hR = 0.001256; a.hM = 0.000188; tR = vec3(0.0465, 0.1085, 0.2649); tM = vec3(0.0048); albM = vec3(0.9); tO = vec3(0.0052, 0.015, 0.0007); a.g = 0.76; }
    else if (l == 1) { a.hR = 0.00327; a.hM = 0.00327; tR = vec3(0.002, 0.005, 0.012); tM = vec3(0.45, 0.5, 0.58); albM = vec3(0.95, 0.78, 0.6); a.g = 0.65; }
    else if (l == 7) { a.hR = 0.0012; a.hM = 0.0012; tR = vec3(0.06, 0.14, 0.34); tM = vec3(0.35); albM = vec3(0.98, 0.93, 0.78); a.g = 0.7; }
    else if (l == 3) { a.hR = 0.00039; a.hM = 0.00039; tR = vec3(0.03, 0.07, 0.17); tM = vec3(0.08); albM = vec3(0.95, 0.85, 0.7); a.g = 0.7; }
    else if (l == 4) { a.hR = 0.001; a.hM = 0.001; tR = vec3(0.03, 0.07, 0.17); tM = vec3(0.12); albM = vec3(0.96, 0.9, 0.75); a.g = 0.7; }
    else if (l == 5) { a.hR = 0.0008; a.hM = 0.0008; tR = vec3(0.07, 0.16, 0.38); tM = vec3(0.03); albM = vec3(0.8, 0.9, 1.0); a.g = 0.7; }
    else if (l == 6) { a.hR = 0.0011; a.hM = 0.0011; tR = vec3(0.06, 0.14, 0.33); tM = vec3(0.04); albM = vec3(0.85, 0.95, 0.95); a.g = 0.7; }
    else if (l == 9) { a.hR = 0.04; a.hM = 0.04; tR = vec3(0.004, 0.009, 0.022); tM = vec3(0.002); a.g = 0.6; }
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
    a.on = 1.0;
    a.bR = tR / a.hR;
    a.bMe = tM / a.hM;
    a.bMs = a.bMe * albM;
    a.bO = tO / a.hR;
    a.top = 9.0 * max(a.hR, a.hM);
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
    vec3 E = StarLightCol(li) * (Rl * Rl) / max(D * D, Rl * Rl);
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

// ---------- процедурные поверхности ----------
// q - точка на сфере в осях планеты (уже повёрнута), y - синус широты.
// Возвращают альбедо; em - собственное свечение (лава), cl - облака.

vec3 SurfRock(vec3 q, float sd, float lod) {
    vec3 o = SeedOff(sd);
    float h = GFbm(GWarp(q * 2.0 + o, 0.6) * 1.5, 6);
    vec3 c1 = mix(vec3(0.36, 0.34, 0.32), vec3(0.46, 0.38, 0.3), SeedU(sd, 1.0));
    vec3 c2 = c1 * vec3(0.55, 0.55, 0.58);
    vec3 alb = mix(c2, c1, smoothstep(-0.25, 0.15, h));
    // кратеры трёх размеров: тёмное дно, светлый вал, у молодых - лучи
    float cr = 1.0;
    for (int k = 0; k < 3; k++) {
        float sc = 4.0 * pow(2.6, float(k));
        if (lod > 9.0 - 2.5 * float(k)) break;
        vec2 w = Worley3(q * sc + o + float(k) * 13.0);
        float d = w.x;
        cr *= 1.0 - 0.18 * smoothstep(0.25, 0.08, d) + 0.22 * smoothstep(0.2, 0.26, d) * smoothstep(0.34, 0.26, d);
    }
    alb *= cr;
    alb *= 0.9 + 0.2 * GNoise(q * 40.0 + o);
    return alb;
}

vec3 SurfDesert(vec3 q, float y, float sd, float teq) {
    vec3 o = SeedOff(sd);
    // цвет пыли: от ржавого до серо-бежевого - по зерну
    float hue = SeedU(sd, 2.0);
    vec3 sand = mix(mix(vec3(0.66, 0.4, 0.24), vec3(0.72, 0.58, 0.42), hue), vec3(0.6, 0.58, 0.55), step(0.8, hue) * 0.7);
    // крупные тёмные области (базальт без пыли) - четверть поверхности, с рваным краем
    float big = GFbm(GWarp(q * 1.2 + o, 0.7) * 1.1, 6);
    float dark = smoothstep(0.12, 0.3, big);
    vec3 alb = mix(sand, sand * vec3(0.55, 0.52, 0.52), dark * 0.75);
    // светлые нагорья, каньоны вдоль разломов
    float rid = GRidged(q * 2.2 + o + 5.0, 5);
    alb *= 0.92 + 0.14 * smoothstep(0.35, 0.85, rid);
    float canyon = smoothstep(0.93, 0.99, GRidged(GWarp(q * 1.4 + o + 9.0, 0.3), 3)) * step(0.4, SeedU(sd, 7.0));
    alb *= 1.0 - 0.4 * canyon;
    // кратеры
    vec2 w = Worley3(q * 7.0 + o);
    alb *= 1.0 - 0.12 * smoothstep(0.22, 0.08, w.x) + 0.08 * smoothstep(0.2, 0.26, w.x) * smoothstep(0.32, 0.26, w.x);
    alb *= 0.94 + 0.12 * GNoise(q * 40.0 + o);
    // полярные шапки: чем холоднее, тем больше
    float cap = clamp((260.0 - teq) / 140.0, 0.0, 0.7);
    float lat = abs(y) + 0.05 * GFbm(q * 6.0 + o, 3);
    alb = mix(alb, vec3(0.9, 0.9, 0.92), smoothstep(1.0 - cap * 0.35 - 0.03, 1.0 - cap * 0.35 + 0.01, lat));
    return alb;
}

vec3 SurfTerra(vec3 q, float y, float sd, float teq, out float water, out float cl) {
    vec3 o = SeedOff(sd);
    float sea = mix(-0.08, 0.12, SeedU(sd, 5.0));
    float e = GFbm(GWarp(q * 1.4 + o, 0.9) * 1.3, 7) - sea;
    float moist = 0.5 + 0.5 * GFbm(q * 2.3 + o + 11.0, 4);
    // температура: по широте, высоте и общему теплу планеты
    float T = teq + 35.0 - 70.0 * y * y - 120.0 * max(e, 0.0);
    vec3 alb;
    water = 0.0;
    if (e < 0.0) {
        water = 1.0;
        alb = mix(vec3(0.04, 0.11, 0.19), vec3(0.012, 0.035, 0.09), smoothstep(0.0, -0.18, e));
        if (T < 255.0) { alb = mix(alb, vec3(0.82, 0.86, 0.9), smoothstep(255.0, 245.0, T)); water = smoothstep(245.0, 255.0, T); }
    } else {
        vec3 forest = vec3(0.06, 0.11, 0.04), grass = vec3(0.17, 0.19, 0.08), desert = vec3(0.6, 0.47, 0.32);
        vec3 tundra = vec3(0.28, 0.26, 0.2), rock = vec3(0.32, 0.29, 0.26), snow = vec3(0.86, 0.88, 0.92);
        vec3 green = mix(grass, forest, smoothstep(0.45, 0.7, moist));
        alb = mix(desert, green, smoothstep(0.32, 0.5, moist + 0.25 * smoothstep(300.0, 280.0, T)));
        alb = mix(alb, tundra, smoothstep(272.0, 258.0, T));
        alb = mix(alb, rock, smoothstep(0.18, 0.35, e) * 0.7);
        alb = mix(alb, snow, smoothstep(252.0, 244.0, T));
        alb *= 0.85 + 0.3 * GNoise(q * 30.0 + o);
        // мелководье у берега
        alb = mix(vec3(0.06, 0.16, 0.2), alb, smoothstep(0.0, 0.015, e));
    }
    // облака: полосы у экватора и в средних широтах, завихрения
    float drift = iTime * 0.004;
    vec3 qc = BodyRot(q, vec3(0.0, 1.0, 0.0), 0.0);
    float c = GFbm(GWarp(qc * 2.5 + o + vec3(drift, 0.0, 0.0), 1.1) * 2.0, 6);
    float band = 0.12 * cos(y * 9.0) + 0.1 * smoothstep(0.3, 0.0, abs(abs(y) - 0.5));
    float cover = mix(0.05, 0.25, SeedU(sd, 6.0));
    cl = smoothstep(0.0, 0.35, c + band + cover - 0.15);
    return alb;
}

vec3 SurfIce(vec3 q, float sd) {
    vec3 o = SeedOff(sd);
    vec3 base = mix(vec3(0.84, 0.82, 0.78), vec3(0.74, 0.8, 0.86), SeedU(sd, 2.0));
    // пятна «хаоса»: лёд ломался и вмерзал заново, там он бурый
    float chaos = smoothstep(0.15, 0.45, GFbm(GWarp(q * 1.8 + o, 0.5) * 1.6, 6));
    vec3 alb = mix(base, base * vec3(0.78, 0.66, 0.56), chaos * 0.8);
    alb *= 0.93 + 0.1 * GFbm(q * 9.0 + o, 4);
    // линии как на Европе: длинные пологие дуги (почти большие круги) через полпланеты,
    // местами двойные, не завитушки
    float lin = 0.0;
    for (int k = 0; k < 9; k++) {
        float fk = float(k);
        vec3 ax = normalize(vec3(SeedU(sd, 50.0 + fk), SeedU(sd, 60.0 + fk), SeedU(sd, 70.0 + fk)) * 2.0 - 1.0);
        vec3 qw = q + 0.06 * vec3(GNoise(q * 1.3 + fk), GNoise(q * 1.3 + fk + 4.0), GNoise(q * 1.3 + fk + 8.0));
        float d = abs(dot(qw, ax));
        float w = 0.0035 + 0.003 * SeedU(sd, 80.0 + fk);
        float twin = exp(-pow((d - w * 1.6) / w, 2.0)) + exp(-pow((d + w * 1.6 - 2.0 * w * 1.6 * step(0.0, d)) / w, 2.0)) * 0.0;
        float line = max(exp(-d * d / (w * w)) * 0.6, twin);
        // дуга не опоясывает всю планету
        line *= smoothstep(-0.1, 0.3, GNoise(q * 0.9 + fk * 3.7));
        lin = max(lin, line);
    }
    alb = mix(alb, vec3(0.52, 0.34, 0.24), lin * 0.6);
    return alb;
}

vec3 SurfLava(vec3 q, float sd, float teq, out vec3 em) {
    vec3 o = SeedOff(sd);
    float h = GFbm(GWarp(q * 2.0 + o, 0.8) * 1.6, 6);
    vec3 alb = mix(vec3(0.06, 0.055, 0.05), vec3(0.16, 0.13, 0.11), smoothstep(-0.2, 0.3, h));
    // светящиеся разломы и озёра: чем горячее планета, тем их больше
    float r = GRidged(q * 3.5 + o, 5);
    float hot = smoothstep(0.75, 0.95, r) + smoothstep(-0.25, -0.4, h);
    float Tl = 1100.0 + 300.0 * GNoise(q * 6.0 + o);
    em = KelvinToRgb(Tl) * pow(Tl / 5800.0, 4.0) * 0.85 * clamp(hot, 0.0, 1.0) * clamp((teq - 500.0) / 600.0, 0.3, 1.5);
    return alb;
}

vec3 SurfGas(vec3 q, vec3 e1, vec3 S, float sd, float teq, bool icy) {
    vec3 o = SeedOff(sd);
    vec3 e2 = cross(S, e1);
    float y = dot(q, S);
    float lon = atan(dot(q, e2), dot(q, e1));
    // полосы по широте, края полос закручены сдвигом ветра
    float nb = mix(6.0, 13.0, SeedU(sd, 1.0));
    vec3 pq = vec3(dot(q, e1), y * 3.0, dot(q, e2));
    float turb = GFbm(GWarp(pq * 3.0 + o, 0.5) * 2.0, 5);
    // ветер сдвигает вихри вдоль полос: шум растянут по долготе
    float shear = GFbm(vec3(dot(q, e1) * 2.0, y * 40.0, dot(q, e2) * 2.0) + o, 4);
    float yb = y + 0.03 * turb + 0.006 * shear;
    float b1 = 0.5 + 0.5 * sin(yb * nb * 3.14159 + SeedU(sd, 2.0) * 6.0);
    float b2 = 0.5 + 0.5 * sin(yb * nb * 7.3 + SeedU(sd, 3.0) * 6.0);
    vec3 cA, cB, cC;
    if (icy) {
        vec3 base = mix(vec3(0.58, 0.8, 0.84), vec3(0.26, 0.42, 0.8), SeedU(sd, 4.0));
        cA = base; cB = base * vec3(0.92, 0.96, 1.02); cC = base * 1.12;
    } else if (teq > 900.0) {
        // горячий юпитер: облаков из аммиака нет, тёмный, с бурым оттенком
        cA = vec3(0.16, 0.12, 0.13); cB = vec3(0.26, 0.17, 0.14); cC = vec3(0.34, 0.26, 0.22);
    } else if (teq > 350.0) {
        // теплее Юпитера: облака из воды, белёсые
        cA = vec3(0.72, 0.74, 0.76); cB = vec3(0.6, 0.62, 0.66); cC = vec3(0.86, 0.87, 0.88);
    } else {
        float hh = SeedU(sd, 5.0);
        cA = mix(vec3(0.82, 0.74, 0.6), vec3(0.86, 0.8, 0.62), hh);
        cB = mix(vec3(0.66, 0.48, 0.34), vec3(0.72, 0.6, 0.42), hh);
        cC = vec3(0.92, 0.9, 0.84);
    }
    b1 = smoothstep(0.2, 0.8, b1);
    vec3 alb = mix(cB, cA, b1);
    alb = mix(alb, cC, (icy ? 0.15 : 0.35) * b2 * b2);
    alb *= 1.0 + (icy ? 0.03 : 0.08) * shear;
    // вихри на границах полос
    float edge = 1.0 - abs(b1 * 2.0 - 1.0);
    float swirl = GFbm(GWarp(pq * 9.0 + o + 3.0, 0.9), 4);
    alb *= 1.0 + (icy ? 0.04 : 0.12) * swirl * edge;
    // большие овальные бури
    for (int k = 0; k < 3; k++) {
        float sl = (SeedU(sd, 10.0 + float(k)) - 0.5) * 1.2, so = SeedU(sd, 20.0 + float(k)) * 6.2831853 - 3.14159;
        float sz = mix(0.04, 0.12, SeedU(sd, 30.0 + float(k)));
        float dlon = lon - so; dlon = dlon - 6.2831853 * floor((dlon + 3.14159) / 6.2831853);
        vec2 dd = vec2(dlon * sqrt(1.0 - y * y) / (sz * 2.0), (y - sl) / sz);
        float r = length(dd);
        if (r < 1.6) {
            float a = atan(dd.y, dd.x) + 3.0 * (1.0 - r);
            float spiral = 0.5 + 0.5 * sin(a * 2.0 + r * 8.0);
            vec3 sc = icy ? vec3(0.12, 0.2, 0.5) : (k == 0 ? vec3(0.72, 0.4, 0.28) : vec3(0.92, 0.9, 0.86));
            alb = mix(alb, sc * (0.85 + 0.15 * spiral), smoothstep(1.0, 0.6, r) * (k == 0 ? 0.85 : 0.6));
        }
    }
    // полярные области темнее и однороднее
    alb *= mix(1.0, 0.75, smoothstep(0.75, 0.95, abs(y)));
    return alb;
}

// Кратеры трёх размеров: тёмное дно, светлый вал, у самых свежих - светлые лучи.
float Craters(vec3 q, vec3 o, float lod, float rays) {
    float cr = 1.0;
    for (int k = 0; k < 3; k++) {
        float sc = 5.0 * pow(2.7, float(k));
        if (lod > 9.0 - 2.5 * float(k)) break;
        vec2 w = Worley3(q * sc + o + float(k) * 13.0);
        float d = w.x;
        cr *= 1.0 - 0.16 * smoothstep(0.24, 0.07, d) + 0.2 * smoothstep(0.19, 0.25, d) * smoothstep(0.33, 0.25, d);
    }
    if (rays > 0.0) {
        // пара молодых кратеров с лучами выброса
        vec2 w = Worley3(q * 3.0 + o + 51.0);
        float ray = pow(0.5 + 0.5 * GNoise(normalize(q) * 60.0 + o), 3.0) * smoothstep(0.45, 0.05, w.x);
        cr += rays * ray * step(0.7, fract(sin(dot(floor(q * 3.0 + o + 51.0), vec3(12.9, 78.2, 37.7))) * 43758.5));
    }
    return cr;
}

// Спутники Солнечной системы - по снимкам зондов. q - точка в осях спутника,
// S - ось, e1 - нулевой меридиан (смотрит на планету).
vec3 SurfMoon(int look, vec3 q, vec3 S, vec3 e1, float sd, float lod) {
    vec3 o = SeedOff(sd);
    vec3 e2 = cross(S, e1);
    float y = dot(q, S);
    float lon = atan(dot(q, e2), dot(q, e1));
    vec3 alb;
    if (look == 17) {
        // Ио: сера и иней SO2 (жёлто-белый), красно-бурые полюса, чёрные кальдеры вулканов,
        // вокруг некоторых - красные кольца выброса (как у Пеле)
        float f = GFbm(GWarp(q * 2.5 + o, 0.6) * 2.0, 6);
        alb = mix(vec3(0.86, 0.78, 0.42), vec3(0.93, 0.9, 0.75), smoothstep(-0.1, 0.3, f));
        alb = mix(alb, vec3(0.82, 0.56, 0.24), smoothstep(0.2, 0.5, GFbm(q * 4.0 + o + 9.0, 4)) * 0.6);
        alb = mix(alb, vec3(0.5, 0.36, 0.25), smoothstep(0.55, 0.85, abs(y) + 0.1 * f));
        vec2 w = Worley3(q * 7.0 + o);
        float id = fract(sin(dot(floor(q * 7.0 + o), vec3(12.9, 78.2, 37.7))) * 43758.5);
        float cal = smoothstep(0.09, 0.05, w.x) * step(0.35, id);
        float ring = exp(-pow((w.x - 0.26) / 0.06, 2.0)) * step(0.82, id);
        alb = mix(alb, vec3(0.75, 0.32, 0.12), ring * 0.7);
        alb = mix(alb, vec3(0.08, 0.06, 0.05), cal);
        alb *= 0.93 + 0.12 * GNoise(q * 50.0 + o);
    } else if (look == 18) {
        alb = SurfIce(q, sd) * vec3(1.02, 1.0, 0.97);
    } else if (look == 19) {
        // Ганимед: тёмные древние области и светлые борозды молодого льда; полярный иней
        float f = GFbm(GWarp(q * 1.6 + o, 0.7) * 1.5, 6);
        float light = smoothstep(-0.05, 0.12, f);
        vec3 dark = vec3(0.33, 0.29, 0.25), bright = vec3(0.62, 0.6, 0.57);
        // борозды: у каждой полосы своё направление
        vec2 wc = Worley3(q * 3.0 + o + 17.0);
        vec3 cid = floor(q * 3.0 + o + 17.0);
        vec3 dir = normalize(vec3(fract(sin(dot(cid, vec3(1.0, 57.0, 113.0))) * 43758.5), fract(sin(dot(cid, vec3(7.0, 3.0, 91.0))) * 24634.6), fract(sin(dot(cid, vec3(5.0, 41.0, 17.0))) * 12345.6)) - 0.5);
        float gro = 0.5 + 0.5 * sin(dot(q, dir) * 260.0 + GNoise(q * 8.0) * 3.0);
        gro = mix(0.5, gro, smoothstep(8.0, 4.0, lod));
        alb = mix(dark * (0.9 + 0.2 * GNoise(q * 20.0 + o)), bright * (0.88 + 0.12 * gro), light);
        alb *= Craters(q, o, lod, 0.5);
        alb = mix(alb, vec3(0.8, 0.8, 0.82), smoothstep(0.7, 0.85, abs(y)) * 0.6);
    } else if (look == 20) {
        // Каллисто: самая избитая поверхность в системе - тёмная, с яркими пятнами кратеров
        float f = GFbm(q * 2.0 + o, 5);
        alb = vec3(0.27, 0.24, 0.21) * (0.9 + 0.25 * f);
        for (int k = 0; k < 3; k++) {
            vec2 w = Worley3(q * (9.0 + 9.0 * float(k)) + o + float(k) * 7.0);
            alb = mix(alb, vec3(0.62, 0.6, 0.58), smoothstep(0.12, 0.04, w.x) * 0.7);
        }
        // Валгалла: многокольцевой бассейн
        vec3 vc = normalize(e1 * 0.3 + e2 * 0.9 + S * 0.3);
        float dv = acos(clamp(dot(q, vc), -1.0, 1.0));
        alb = mix(alb, vec3(0.5, 0.47, 0.43), (smoothstep(0.28, 0.0, dv) * 0.6 + 0.25 * smoothstep(0.9, 0.3, dv) * (0.5 + 0.5 * sin(dv * 60.0))));
        alb *= Craters(q, o, lod, 0.0);
    } else if (look == 21) {
        // Титан под дымкой: светлые нагорья, тёмные дюны у экватора, озёра метана на севере
        float f = GFbm(GWarp(q * 1.7 + o, 0.8) * 1.6, 6);
        alb = mix(vec3(0.26, 0.21, 0.15), vec3(0.55, 0.46, 0.32), smoothstep(-0.1, 0.25, f));
        float dunes = smoothstep(0.45, 0.0, abs(y)) * (0.5 + 0.5 * sin(lon * 90.0 + GNoise(q * 6.0) * 4.0));
        alb = mix(alb, vec3(0.2, 0.16, 0.12), dunes * 0.5 * smoothstep(0.2, -0.1, f));
        float lake = smoothstep(0.55, 0.75, y) * smoothstep(0.05, 0.2, GFbm(q * 3.0 + o + 3.0, 5) + (y - 0.75) * 0.8);
        alb = mix(alb, vec3(0.03, 0.035, 0.045), lake);
    } else if (look == 22) {
        // Энцелад: самая белая поверхность, на юге «тигровые полосы» - разломы с гейзерами
        alb = vec3(0.95, 0.96, 0.97) * (0.95 + 0.05 * GFbm(q * 6.0 + o, 4));
        alb *= mix(Craters(q, o, lod, 0.0), 1.0, smoothstep(0.2, -0.3, y));
        float sp = 0.0;
        for (int k = 0; k < 4; k++) {
            float yy = y + 0.86 + 0.035 * float(k);
            float wv = sin(lon * 1.0 + float(k)) * 0.02;
            sp = max(sp, exp(-pow((yy + wv) / 0.005, 2.0)) * smoothstep(1.2, 0.6, abs(lon - 0.3)));
        }
        alb = mix(alb, vec3(0.6, 0.72, 0.78), sp * 0.7);
    } else if (look == 23) {
        // Тритон: розоватая южная шапка азотного льда с тёмными полосами от гейзеров,
        // к северу - «кожура дыни» из ячеек
        float edge = 0.05 + 0.12 * GFbm(q * 3.0 + o, 4);
        float cap = smoothstep(edge + 0.05, edge - 0.05, y);
        vec3 capc = vec3(0.88, 0.78, 0.72) * (0.92 + 0.1 * GFbm(q * 8.0 + o, 3));
        float streak = pow(0.5 + 0.5 * GNoise(vec3(lon * 9.0, y * 1.5, 2.0)), 6.0) * smoothstep(-0.3, -0.7, y);
        capc = mix(capc, vec3(0.35, 0.3, 0.28), streak * 0.7);
        vec2 w = Worley3(q * 14.0 + o);
        vec3 cant = vec3(0.62, 0.63, 0.57) * (0.8 + 0.25 * smoothstep(0.0, 0.2, w.y - w.x));
        alb = mix(cant, capc, cap);
    } else if (look == 24) {
        // Харон: серый, кратеры, красно-бурая шапка Мордора на севере, пояс каньонов
        alb = vec3(0.48, 0.47, 0.46) * (0.9 + 0.2 * GFbm(q * 3.0 + o, 5));
        alb *= Craters(q, o, lod, 0.3);
        alb = mix(alb, vec3(0.36, 0.22, 0.15), smoothstep(0.72, 0.9, y + 0.05 * GFbm(q * 5.0 + o, 3)) * 0.85);
        float can = smoothstep(0.92, 0.99, GRidged(GWarp(q * 2.0 + o, 0.2), 3)) * smoothstep(0.35, 0.1, abs(y - 0.15));
        alb *= 1.0 - 0.35 * can;
    } else {
        // ледяные спутники (Рея, Титания, Оберон): светлый лёд, плотно избит кратерами;
        // у некоторых на одном полушарии светлые обрывы-«перья»
        float f = GFbm(q * 2.5 + o, 5);
        alb = vec3(0.72, 0.71, 0.7) * (0.88 + 0.18 * f);
        alb *= Craters(q, o, lod, 0.5);
        float hemi = smoothstep(-0.2, 0.4, dot(q, -e2));
        float wisp = pow(1.0 - abs(GNoise(GWarp(q * 3.5 + o, 0.3))), 10.0) * hemi * step(0.5, SeedU(sd, 3.0));
        alb = mix(alb, vec3(0.92, 0.92, 0.93), wisp * 0.7);
    }
    return alb;
}

vec3 SurfPluto(vec3 q, vec3 S, vec3 e1) {
    float h = GFbm(GWarp(q * 2.0 + 5.0, 0.6) * 1.5, 6);
    vec3 alb = mix(vec3(0.56, 0.44, 0.34), vec3(0.78, 0.7, 0.6), smoothstep(-0.3, 0.3, h));
    // светлое «сердце» из азотного льда и тёмный красный пояс у экватора
    vec3 heart = normalize(e1 * 0.55 + cross(S, e1) * 0.8 + S * 0.25);
    float hd = acos(clamp(dot(q, heart), -1.0, 1.0)) + 0.12 * GNoise(q * 5.0);
    alb = mix(alb, vec3(0.93, 0.9, 0.86), smoothstep(0.55, 0.45, hd));
    float eq = abs(dot(q, S)) + 0.08 * GNoise(q * 4.0 + 2.0);
    alb = mix(alb, vec3(0.24, 0.12, 0.08), smoothstep(0.22, 0.1, eq) * smoothstep(0.5, 0.7, hd) * 0.8);
    return alb;
}

// Поверхность планеты: цвет с освещением (без атмосферы на пути к камере).
// p - точка на поверхности, n - нормаль, V - к камере, Tsun - пропускание до звезды.
vec3 PlanetSurface(int i, vec3 p, vec3 n, vec3 V, Atm A, vec3 Tv) {
    vec3 c = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    vec3 S = g_bodyS[i].xyz;
    vec3 e1 = g_bodyX[i].xyz;
    vec3 q = BodyRot(n, S, -g_bodyS[i].w);
    int look = BodyLook(i);
    float sd = g_bodyY[i].x, teq = g_bodyY[i].y;
    float mu = clamp(dot(n, V), 0.0, 1.0);
    // мип по размеру пикселя на поверхности
    float fp = length(p - gCamPos) * gPixAng / (R * max(mu, 0.15));
    float lod = log2(max(fp / (6.2831853 / 2048.0), 1e-3));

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
                float u = (length(p + Ldir * t - c) / R - 1.24) / 1.03;
                if (u > 0.0 && u < 1.0) Tsun *= 1.0 - 0.85 * textureLod(g_planets, vec3(u, 0.5, 9.0), 2.0).a;
            }
        }
    }
    float mus = SoftMu(mu0, angL);
    vec3 alb = vec3(0.3), em = vec3(0.0);
    float water = 0.0, cl = 0.0;
    vec3 col;
    if (look == 2) {
        vec2 uv = PlanetUV(i, q);
        float elod = log2(max(fp / (6.2831853 / 4096.0), 1e-3));
        vec4 tx = textureLod(g_earth, vec3(uv, 0.0), elod);
        alb = tx.rgb;
        water = smoothstep(0.09, 0.03, alb.r) * step(alb.r * 1.2, alb.b);
        // облака плывут чуть быстрее поверхности
        float drift = iTime * 0.0015;
        cl = smoothstep(0.1, 0.75, textureLod(g_earth, vec3(uv + vec2(drift, 0.0), 0.0), elod).a);
    } else if (look <= 9 && look != 9) {
        vec2 uv = PlanetUV(i, q);
        alb = textureLod(g_planets, vec3(uv, float(PlanetLayer(look))), lod).rgb;
        // карта Марса раскрашена сочнее, чем он выглядит глазом: ржаво-охристый, не алый
        if (look == 1) alb = mix(vec3(dot(alb, vec3(0.3, 0.55, 0.15))), alb, 0.85);
        // мелкая деталь, когда карта уже размыта (подлетели близко)
        float det = clamp(-lod * 0.5, 0.0, 1.0);
        if (det > 0.0 && (look == 0 || look == 1 || look == 8)) {
            vec3 o = SeedOff(float(look) * 7.0);
            alb *= 1.0 + det * (0.16 * GFbm(q * 300.0 + o, 4) + 0.1 * (smoothstep(0.2, 0.26, Worley3(q * 220.0 + o).x) - 0.5));
        }
    } else if (look == 9) alb = SurfPluto(q, S, e1);
    else if (look == 10) alb = SurfRock(q, sd, lod);
    else if (look == 11) alb = SurfDesert(q, dot(q, S), sd, teq);
    else if (look == 12) alb = SurfTerra(q, dot(q, S), sd, teq, water, cl);
    else if (look == 13) alb = SurfIce(q, sd);
    else if (look == 14) alb = SurfLava(q, sd, teq, em);
    else if (look >= 17) alb = SurfMoon(look, q, S, e1, sd, lod);
    else alb = SurfGas(q, e1, S, sd, teq, look == 16);
    // свой оттенок и отражательная способность из панели
    alb *= g_bodyC[i].rgb * g_bodyC[i].w;

    bool airless = look == 0 || look == 8 || look == 9 || look == 10 || look == 13 || (look >= 17 && look != 21);
    bool giant = look == 3 || look == 4 || look == 5 || look == 6 || look == 15 || look == 16;
    float diff;
    if (airless) {
        // реголит рассеивает назад: полная Луна почти без потемнения к краю
        float ls = 2.0 * mus / (max(mus, 0.0) + mu + 1e-3);
        diff = mix(mus, ls, 0.7);
    } else if (giant) {
        diff = pow(max(mus, 0.0), 1.1) * pow(max(mu, 0.05), 0.1);
    } else diff = mus;
    // рассеянный свет неба на дневной стороне
    vec3 sky = A.on > 0.5 ? (1.0 - exp(-(A.bR * A.hR + A.bMs * A.hM))) * 0.35 * smoothstep(-0.15, 0.3, mu0) : vec3(0.0);
    vec3 Ls = E * Tsun;
    vec3 ground = alb * (Ls * diff + E * sky);
    if (water > 0.0) {
        // солнечный блик: GGX, шероховатость от ветра, Френель воды
        vec3 h = normalize(Ldir + V);
        float nh = max(dot(n, h), 0.0);
        float a2 = 0.12 * 0.12;
        float D = a2 / (3.14159 * pow(nh * nh * (a2 - 1.0) + 1.0, 2.0));
        float F = 0.02 + 0.98 * pow(1.0 - max(dot(h, V), 0.0), 5.0);
        float G = mus * mu / max(mus + mu - mus * mu, 1e-3);
        ground += Ls * water * (1.0 - cl) * D * F * G / max(4.0 * mu, 0.05);
    }
    if (cl > 0.0) {
        // облака выше поверхности: освещены чуть дальше терминатора, отбрасывают тень
        vec3 Lq = BodyRot(Ldir, S, -g_bodyS[i].w);
        float shift = 0.0015 * sqrt(max(1.0 - mu0 * mu0, 0.0)) / max(mu0, 0.2);
        vec3 qs = normalize(q + (Lq - dot(Lq, q) * q) * shift);
        float clS = look == 2 ? smoothstep(0.1, 0.75, textureLod(g_earth, vec3(PlanetUV(i, qs), 0.0), lod).a) : cl;
        ground *= 1.0 - 0.5 * clS * (1.0 - cl);
        float cmu = SoftMu(mu0 + 0.03, angL + 0.02);
        // верх облаков на высоте ~1-2 шкал: воздуха над ними втрое меньше
        vec3 Tc = A.on > 0.5 ? exp(-SunTau(A, 1.0 + 1.2 * A.hR, mu0)) : vec3(1.0);
        vec3 cloud = vec3(0.9) * (E * Tc * (0.15 + 0.85 * cmu) * smoothstep(-0.05, 0.1, mu0) + E * sky);
        col = mix(ground * Tv, cloud * pow(Tv, vec3(0.33)), cl);
    } else col = ground * Tv;
    // огни городов на ночной стороне
    if (look == 2) {
        float night = smoothstep(0.08, -0.12, mu0);
        vec3 lights = textureLod(g_earth, vec3(PlanetUV(i, q), 1.0), max(lod - 1.0, 0.0)).rgb;
        lights = max(lights - 0.03, 0.0);
        col += lights * lights * vec3(1.0, 0.78, 0.48) * night * (1.0 - 0.75 * cl) * length(E) * 0.35 * Tv;
    }
    // свет звёзд и отражённый свет соседей: ночная сторона не совсем чёрная
    col += alb * length(E) * 0.0025 * Tv;
    col += em * Tv;
    // свет диска дыры
    if (g_bhOn > 0.5) {
        vec3 d = -p; float r = length(d);
        float k = iBrightmut * 18.0 * iOuterRadiusRs / (r * r + 1.0);
        col += alb * vec3(1.0, 0.72, 0.45) * g_iDiskColor * k * clamp(dot(n, d / r) * 0.8 + 0.2, 0.0, 1.0);
    }
    return col;
}

// Кольцо: от 1.24 до 2.27 радиуса планеты (как у Сатурна). Цвет и непрозрачность.
vec4 RingTex(int i, float rho, float R, float lod) {
    float u = (rho / R - 1.24) / 1.03;
    if (u < 0.0 || u > 1.0) return vec4(0.0);
    vec4 t = textureLod(g_planets, vec3(u, 0.5, 9.0), lod);
    if (BodyLook(i) != 4) {
        // у чужих гигантов кольца свои: другой оттенок и плотность
        float sd = g_bodyY[i].x;
        t.rgb = mix(t.rgb, t.rgb * mix(vec3(0.7, 0.75, 0.85), vec3(1.0, 0.85, 0.7), SeedU(sd, 40.0)), 0.7);
        t.a *= mix(0.25, 0.9, SeedU(sd, 41.0));
    }
    return t;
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
        if ((gDotDone & (1 << i)) != 0 || t < -1e-3 * segEnd || t > segEnd * 1.001) continue;
        float dcam = length(c - gCamPos);
        float pix = dcam * gPixAng;
        float R = g_bodyP[i].w;
        if (R > 1.5 * pix) continue;
        float perp = length(A + Dn * t - c);
        if (perp > 2.5 * pix) continue;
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
        else L = vec3(0.5, 0.7, 1.0) * g_bodyM[i].w;
        float k = R * R / (pix * pix) * exp(-perp * perp / (pix * pix));
        add += L * k * g_exposure * smoothstep(1.5, 0.8, R / pix);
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
        if ((gOrbDone & (1 << i)) != 0 || t < -1e-3 * segEnd || t > segEnd * 1.001) continue;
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
        float proj = length(rad - Dn * dot(rad, Dn));
        float dcam = length(p - gCamPos);
        float px = abs(rl - rr) * max(proj, 0.02) / max(dcam * gPixAng, 1e-12);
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
        if (disc < 0.0) continue;
        float t0 = cc < 0.0 ? 0.0 : -b - sqrt(disc);
        if (t0 >= 0.0 && t0 < segEnd) segEnd = t0;
    }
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
        if (ty == BT_PLANET) continue;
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
            vec3 e = (ty == BT_PULSAR || ty == BT_MAGNETAR) ? PulsarGlow(i, d, r) : StarGlow(i, d, r);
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
    Result = BodiesGlow(Result, A, Dn, segEnd, jit);
    float tCur = -1.0;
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
                if (t0 > tCur && t0 <= len && t0 < tBest && -b + sqrt(disc) > 0.0) { tBest = t0; iBest = i; kind = top > 0.0 ? 1 : 0; }
            }
            if (planet && g_bodyX[i].w > 0.5 && (gRingDone & (1 << i)) == 0) {
                vec3 S = g_bodyS[i].xyz;
                float dn = dot(Dn, S);
                if (abs(dn) > 1e-6) {
                    float t = dot(g_bodyP[i].xyz - A, S) / dn;
                    if (t > tCur && t <= len && t < tBest) {
                        float rho = length(A + Dn * t - g_bodyP[i].xyz) / R;
                        if (rho > 1.24 && rho < 2.27) { tBest = t; iBest = i; kind = 2; }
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
            float lod = clamp(log2(max(length(pr - gCamPos) * gPixAng / max(abs(dot(Dn, S)), 0.03) / (1.03 * R / 2048.0), 1.0)), 0.0, 10.0);
            vec4 rt = RingTex(i, length(pr - c), R, lod);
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
                vec3 rc = rt.rgb * El * lit * ph * abs(dot(Ldir, S)) / max(abs(dot(V, S)), 0.15) * 0.9;
                Result.rgb += (1.0 - Result.a) * rc * rt.a * expo;
                Result.a += (1.0 - Result.a) * rt.a;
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
            vec3 add = Sc * El;
            float aT = 1.0 - dot(T, vec3(0.3333));
            if (surf) {
                vec3 p = c + (o + Dn * tB) * R;
                vec3 n = normalize(p - c);
                vec3 col = PlanetSurface(i, p, n, V, am, T);
                Result.rgb += (1.0 - Result.a) * min((col + add) * expo, vec3(3e4));
                Result.a = 1.0;
                hit = true;
                gHitBody = i; gHitDist = length(p - gCamPos);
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
        if (ty == BT_PULSAR || ty == BT_MAGNETAR) col = PulsarSurface(i, n, mu, g);
        else if (ty == BT_PLANET) { Atm none = PlanetAtmo(i); none.on = 0.0; col = PlanetSurface(i, p, n, V, none, vec3(1.0)); }
        else col = StarSurface(i, n, mu, g, length(p - gCamPos) * gPixAng / (R * max(mu, 0.15)));
        Result.rgb += (1.0 - Result.a) * min(col * expo, vec3(3e4));
        Result.a = 1.0;
        hit = true;
        gHitBody = i; gHitDist = length(p - gCamPos);
        break;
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
    return min(z - zE, 0.0);
}

float SheetH(vec2 xz) {
    float edge = g_sheet.z;
    float h = 0.0;
    if (g_bhOn > 0.5) {
        h += SheetDent(length(xz), CONST_M, 2.0 * CONST_M, edge);
        if (BH2_ON) h += SheetDent(length(xz - g_bh2Pos.xz), g_bh2Mass, 2.0 * g_bh2Mass, edge);
    }
    for (int i = 0; i < g_bodyN; i++) h += SheetDent(length(xz - g_bodyP[i].xz), g_bodyM[i].x, g_bodyP[i].w, edge);
    return g_sheet.x + g_sheet.y * h;
}

vec4 SheetColor(vec4 Result, vec3 A, vec3 B, vec3 cam, inout float lastF) {
    float fa = lastF > 1e8 ? A.y - SheetH(A.xz) : lastF;
    float fb = B.y - SheetH(B.xz);
    lastF = fb;
    if (fa * fb > 0.0) return Result;
    // пересечение - делением пополам
    float t0 = 0.0, t1 = 1.0;
    for (int k = 0; k < 7; k++) {
        float tm = 0.5 * (t0 + t1);
        vec3 pm = mix(A, B, tm);
        float fm = pm.y - SheetH(pm.xz);
        if (fm * fa > 0.0) { t0 = tm; fa = fm; } else t1 = tm;
    }
    vec3 p = mix(A, B, 0.5 * (t0 + t1));
    vec2 uv = p.xz - g_sheetC.xz;
    float rc = length(uv);
    float edge = g_sheet.z;
    if (rc > edge) return Result;
    // у горла дыры воронка уходит вниз - там сетка гаснет в темноту
    float throat = 1.0;
    if (g_bhOn > 0.5) throat *= smoothstep(1.02, 1.8, length(p.xz) / (2.0 * CONST_M));
    if (BH2_ON) throat *= smoothstep(1.02, 1.8, length(p.xz - g_bh2Pos.xz) / (2.0 * g_bh2Mass));

    // нормаль листа - по соседним высотам
    float step_ = g_sheet.w;
    float e = 0.04 * step_;
    float hx = SheetH(p.xz + vec2(e, 0.0)) - SheetH(p.xz - vec2(e, 0.0));
    float hz = SheetH(p.xz + vec2(0.0, e)) - SheetH(p.xz - vec2(0.0, e));
    vec3 n = normalize(vec3(-hx / (2.0 * e), 1.0, -hz / (2.0 * e)));
    vec3 V = cam - p;
    float dist = length(V);
    V /= dist;
    float cosv = max(abs(dot(n, V)), 0.06);
    // сколько единиц листа (в проекции на xz) приходится на пиксель
    float fp = dist * gPixAng / cosv * max(n.y, 0.25);

    // три уровня клеток: мелкие проступают вблизи, крупные видны издалека
    float lines = 0.0;
    for (int k = 0; k < 3; k++) {
        float sp = step_ * (k == 0 ? 0.2 : (k == 1 ? 1.0 : 5.0));
        float wgt = k == 0 ? 0.35 : (k == 1 ? 0.7 : 1.0);
        vec2 cell = abs(fract(uv / sp + 0.5) - 0.5) * sp;
        float hw = max(0.6 * fp, 0.012 * sp * (k == 2 ? 1.4 : 1.0));
        float l = 1.0 - smoothstep(0.5 * hw, 1.5 * hw, min(cell.x, cell.y));
        // линия тоньше пикселя - гасим её яркость по доле покрытия, дальше сливаются - убираем
        l *= min(hw / max(fp, 1e-5), 1.0);
        l *= smoothstep(0.35 * sp, 0.1 * sp, fp);
        lines = max(lines, l * wgt);
    }

    // глубина ямы: чем глубже, тем холоднее, у самого горла - фиолетовое свечение
    float depth = clamp((g_sheet.x - p.y) / max(6.0 * g_sheet.y * sqrt(2.0 * CONST_M * edge), 1.0), 0.0, 1.0);
    vec3 col = mix(vec3(0.8, 0.87, 0.96), vec3(0.4, 0.58, 1.0), depth);
    col = mix(col, vec3(0.62, 0.42, 1.0), smoothstep(0.6, 1.0, depth) * 0.6);
    // крутые стенки чуть ярче - так лучше читается изгиб
    col *= 0.85 + 0.45 * (1.0 - n.y);

    // свет звёзд и диска на листе
    vec3 Ls = vec3(0.0);
    for (int j = 0; j < g_bodyN; j++) {
        int tj = BodyType(j);
        if (tj == BT_PLANET) continue;
        vec3 d = g_bodyP[j].xyz - p;
        float r2 = dot(d, d);
        float R = g_bodyP[j].w;
        vec3 c = (tj == BT_PULSAR || tj == BT_MAGNETAR) ? vec3(0.5, 0.65, 1.0) * 4.0 : KelvinToRgb(clamp(g_bodyM[j].z, 1200.0, 40000.0));
        Ls += c * g_bodyM[j].w * R * R / r2 * (0.35 + 0.65 * max(dot(n, d * inversesqrt(r2)), 0.0)) * 14.0;
    }
    if (g_bhOn > 0.5) {
        vec3 d = -p; float r2 = dot(d, d);
        Ls += vec3(1.0, 0.7, 0.42) * g_iDiskColor * iBrightmut * iOuterRadiusRs * 2.5 / (r2 + 4.0) * (0.35 + 0.65 * max(dot(n, d * inversesqrt(r2)), 0.0));
    }
    Ls = Ls / (1.0 + dot(Ls, vec3(0.33)));   // мягкий потолок, без пересвета

    float fade = smoothstep(edge, 0.7 * edge, rc) * throat;
    float a = lines * fade * (1.0 - 0.35 * depth);
    vec3 lineCol = (col * 0.5 + Ls * 0.8) * g_sheetC.w;
    float fill = 0.045 * fade;
    Result.rgb += (1.0 - Result.a) * (lineCol * a + Ls * fill * 0.6);
    Result.a += (1.0 - Result.a) * (a * 0.5 + fill);
    return Result;
}
