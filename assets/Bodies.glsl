// Тела сцены: звёзды, белые карлики, пульсары, магнетары, планеты (src/Bodies.h).
// Подставляется в BufferA на место //@bodies, перед TraceRay.
//
// g_bodyP[i] = центр (в осях главной дыры), радиус
// g_bodyM[i] = масса, тип, температура, яркость
// g_bodyS[i] = ось вращения, угол поворота
// g_bodyG[i] = магнитная ось, длина лучей
// g_bodyV[i] = скорость, ширина лучей
// g_bodyF[i] = магнитосфера, туманность, корона, вариант раскраски
// g_bodyX[i] = период вращения (с), вспышка маяка (луч смотрит на камеру), запаздывание
//              луча (рад на единицу длины), -

#define BT_STAR 0
#define BT_WD 1
#define BT_PULSAR 2
#define BT_MAGNETAR 3
#define BT_PLANET 4

int BodyType(int i) { return int(g_bodyM[i].y + 0.5); }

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

// размер пикселя (угол) и камера - для выбора мипа текстур и ширины линий сетки
float gPixAng = 0.001;
vec3 gCamPos = vec3(0.0);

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

// ---------- поверхности ----------

vec3 StarSurface(int i, vec3 n, float mu, float g) {
    vec3 S = g_bodyS[i].xyz;
    float T = g_bodyM[i].z;
    // узор крутится вместе со звездой, экватор быстрее полюсов
    float lat = dot(n, S);
    vec3 q = BodyRot(n, S, -g_bodyS[i].w * (1.0 - 0.25 * lat * lat));
    bool wd = BodyType(i) == BT_WD;
    float sc = wd ? 6.0 : 13.0;
    float t = iTime * 0.08;
    float gr = mix(StarGran(q * sc, fract(t)), StarGran(q * sc + 7.0, fract(t + 0.5)), abs(fract(t) * 2.0 - 1.0));
    float Tl = T * (0.93 + 0.12 * gr);
    // пятна у холодных звёзд, у пояса широт
    if (!wd) {
        float belt = smoothstep(0.75, 0.2, abs(lat));
        float spot = smoothstep(0.45, 0.75, BN(q * 2.6 + 3.1)) * smoothstep(-0.1, 0.4, BN(q * 5.3 - 1.7)) * belt * smoothstep(9000.0, 4000.0, T);
        Tl *= 1.0 - 0.3 * spot;
    }
    // потемнение к краю: у Солнца u ~ 0.6
    float limb = 1.0 - (wd ? 0.35 : 0.62) * (1.0 - sqrt(max(mu, 0.0)));
    vec3 col = KelvinToRgb(clamp(Tl * g, 1200.0, 40000.0));
    float lum = pow(clamp(T / 5800.0, 0.4, 5.0), 0.35);
    // яркость по Стефану-Больцману: горячее зерно светит как T^4
    float sb = pow(Tl / T, 4.0);
    // на снимках в видимом свете звёзды не серые: цвет чуть насыщеннее, к краю теплее
    col = mix(vec3(dot(col, vec3(0.3, 0.5, 0.2))), col, 1.7);
    col *= mix(vec3(1.0, 0.82, 0.62), vec3(1.0), sqrt(max(mu, 0.0)));
    return max(col, 0.0) * limb * lum * sb * pow(g, 1.5) * 0.85 * g_bodyM[i].w;
}

// Поверхность нейтронной звезды: гладкая горячая плазма, на магнитных полюсах шапки
// (сюда частицы из магнитосферы бьют в кору): белое ядро и неровное кольцо вокруг,
// от шапок по магнитным меридианам тянутся следы линий поля. У магнетара светятся
// трещины коры (звездотрясения). Всё вращается вместе со звездой.
vec3 PulsarSurface(int i, vec3 n, float mu, float g) {
    vec3 M = g_bodyG[i].xyz;
    vec3 S = g_bodyS[i].xyz;
    bool mag = BodyType(i) == BT_MAGNETAR;
    vec3 q = BodyRot(n, S, -g_bodyS[i].w);
    vec3 e1 = cross(S, M);
    if (dot(e1, e1) < 1e-4) e1 = cross(abs(M.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), M);
    e1 = normalize(e1);
    vec3 e2 = cross(M, e1);
    float cm = dot(n, M);
    float phm = atan(dot(n, e2), dot(n, e1));
    vec3 base = mag ? vec3(0.62, 0.56, 0.95) : vec3(0.56, 0.72, 1.0);
    float f = GFbm(q * 3.5 + vec3(0.0, iTime * 0.04, 0.0), 4);
    vec3 col = base * (0.3 + 0.07 * f) * (0.8 + 0.3 * mu);
    // следы линий поля
    float warp = GNoise(q * 5.0 + 3.0);
    float merid = pow(abs(cos(phm * 6.0 + warp * 1.2)), 30.0);
    col += base * 0.4 * merid * smoothstep(0.12, 0.55, abs(cm)) * smoothstep(0.985, 0.88, abs(cm));
    // шапки
    float th = acos(clamp(abs(cm), 0.0, 1.0));
    float capR = 0.17;
    float core = exp(-th * th / (0.3 * capR * capR));
    float ax = (th - capR) / 0.045;
    float sparks = 0.55 + 0.45 * GNoise(vec3(cos(phm) * 4.0, sin(phm) * 4.0, iTime * 1.7 + sign(cm) * 7.0));
    float annulus = exp(-ax * ax) * sparks;
    vec3 hot = mag ? vec3(1.0, 0.92, 1.0) : vec3(0.92, 0.97, 1.0);
    col += hot * (2.2 * core + 0.9 * annulus) + base * 0.3 * exp(-th / 0.45);
    if (mag) {
        float cr = pow(1.0 - abs(GFbm(q * 2.5 + 2.0, 3)), 40.0);
        col += vec3(0.85, 0.6, 1.0) * cr * 0.45 * (0.75 + 0.25 * sin(iTime * 2.3 + dot(q, vec3(9.0, 4.0, 7.0))));
    }
    // маяк: когда луч смотрит на нас, звезда вспыхивает
    col *= 1.0 + 2.5 * g_bodyX[i].y;
    return col * pow(g, 1.5) * g_bodyM[i].w;
}

// Свет на планету: от звёзд сцены и от диска дыры. mainDir - на самый яркий источник
// (по нему тени колец и от колец).
vec3 PlanetLight(int i, vec3 p, vec3 n, out vec3 mainDir) {
    vec3 L = vec3(0.0);
    float best = -1.0;
    mainDir = vec3(0.0, 1.0, 0.0);
    for (int j = 0; j < g_bodyN; j++) {
        int tj = BodyType(j);
        if (j == i || tj == BT_PLANET) continue;
        vec3 d = g_bodyP[j].xyz - p;
        float r = length(d);
        float R = g_bodyP[j].w;
        vec3 c = (tj == BT_PULSAR || tj == BT_MAGNETAR) ? vec3(0.7, 0.8, 1.0) * 0.25 : KelvinToRgb(clamp(g_bodyM[j].z, 1200.0, 40000.0));
        // освещённость мягче, чем 1/r^2: иначе ближние планеты выгорают, а дальние чёрные
        float k = pow(R * R / (r * r), 0.35) * 3.0 * g_bodyM[j].w;
        // мягкий терминатор: звезда не точка
        float nl = clamp((dot(n, d / r) + 0.6 * R / r) / (1.0 + 0.6 * R / r), 0.0, 1.0);
        L += c * k * nl;
        if (k > best) { best = k; mainDir = d / r; }
    }
    if (g_bhOn > 0.5) {
        vec3 d = -p; float r = length(d);
        float k = iBrightmut * 18.0 * iOuterRadiusRs / (r * r + 1.0);
        L += vec3(1.0, 0.72, 0.45) * g_iDiskColor * k * clamp(dot(n, d / r) * 0.8 + 0.2, 0.0, 1.0);
        if (k > best) { best = k; mainDir = d / r; }
    }
    return L;
}

// Вид планеты -> слой карты (Renderer::Init) и цвет атмосферы.
// 0 луна, 1 марс, 2 земля, 3 юпитер, 4 сатурн с кольцами, 5 нептун, 6 уран, 7 венера
int PlanetLayer(int look) {
    if (look == 0) return 0;
    if (look == 1) return 1;
    if (look == 2) return 2;
    if (look == 3) return 4;
    if (look == 4) return 5;
    if (look == 5) return 6;
    if (look == 6) return 7;
    return 8;
}
vec3 PlanetAtm(int look) {
    if (look == 0) return vec3(0.0);
    if (look == 1) return vec3(0.75, 0.5, 0.38) * 0.35;
    if (look == 2) return vec3(0.3, 0.52, 1.0);
    if (look == 3) return vec3(0.9, 0.8, 0.65) * 0.45;
    if (look == 4) return vec3(0.92, 0.86, 0.68) * 0.45;
    if (look == 5) return vec3(0.3, 0.5, 1.0);
    if (look == 6) return vec3(0.5, 0.82, 0.9);
    return vec3(0.95, 0.85, 0.6) * 0.8;
}

// Карта в осях планеты: S - север, мип по размеру пикселя на поверхности.
vec4 PlanetTex(float layer, vec3 q, vec3 S, float lod) {
    vec3 e1 = normalize(cross(S, abs(S.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec3 e2 = cross(S, e1);
    float lon = atan(dot(q, e2), dot(q, e1));
    float lat = asin(clamp(dot(q, S), -1.0, 1.0));
    return textureLod(g_planets, vec3(lon / 6.2831853 + 0.5, 0.5 - lat / 3.14159265, layer), lod);
}

float PlanetLod(int i, vec3 p, float mu) {
    float fp = length(p - gCamPos) * gPixAng / max(mu, 0.12);
    float texel = 6.2831853 * g_bodyP[i].w / 2048.0;
    return clamp(log2(max(fp / texel, 1.0)), 0.0, 10.0);
}

// Кольцо (как у Сатурна: от 1.24 до 2.27 радиуса планеты). Возвращает цвет и непрозрачность.
vec4 RingTex(float rho, float R, float lod) {
    float u = (rho - 1.24 * R) / (1.03 * R);
    if (u < 0.0 || u > 1.0) return vec4(0.0);
    return textureLod(g_planets, vec3(u, 0.5, 9.0), lod);
}

vec3 PlanetSurface(int i, vec3 p, vec3 n, float mu, vec3 V) {
    vec3 c = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    vec3 S = g_bodyS[i].xyz;
    vec3 q = BodyRot(n, S, -g_bodyS[i].w);
    int look = int(g_bodyF[i].w + 0.5);
    float lod = PlanetLod(i, p, mu);
    vec3 mainDir;
    vec3 Lc = PlanetLight(i, p, n, mainDir);
    // тень колец на планете
    if (look == 4) {
        float dn = dot(mainDir, S);
        if (abs(dn) > 1e-3) {
            float t = -dot(p - c, S) / dn;
            if (t > 0.0) Lc *= 1.0 - 0.7 * RingTex(length(p + mainDir * t - c), R, 2.0).a;
        }
    }
    vec4 tx = PlanetTex(float(PlanetLayer(look)), q, S, lod);
    vec3 alb = tx.rgb;
    vec3 col;
    if (look == 2) {
        // облака плывут чуть быстрее поверхности
        float cl = smoothstep(0.12, 0.95, PlanetTex(2.0, BodyRot(q, S, -iTime * 0.01), S, lod).a);
        float water = smoothstep(0.08, 0.02, alb.r) * step(alb.r, alb.b);
        alb = mix(alb * 1.1, vec3(0.95), cl);
        col = alb * Lc;
        // блик солнца на океане
        vec3 h = normalize(mainDir + V);
        col += Lc * water * (1.0 - cl) * pow(max(dot(n, h), 0.0), 80.0) * 0.35;
        // огни городов на ночной стороне
        float night = smoothstep(0.15, -0.1, dot(n, mainDir));
        col += PlanetTex(3.0, q, S, lod).rgb * vec3(1.0, 0.85, 0.6) * night * (1.0 - 0.7 * cl) * 1.4;
    } else {
        col = alb * Lc;
    }
    // атмосфера к краю: рассеянный свет на дневной стороне
    vec3 atm = PlanetAtm(look);
    float rim = pow(1.0 - mu, 3.0);
    float day = clamp(dot(n, mainDir) * 0.7 + 0.35, 0.0, 1.0);
    col = mix(col, atm * dot(Lc, vec3(0.33)) * 1.4, rim * day * length(atm));
    return col;
}

// Ореол атмосферы над краем планеты.
vec3 PlanetGlow(int i, vec3 d, float r) {
    int look = int(g_bodyF[i].w + 0.5);
    vec3 atm = PlanetAtm(look);
    float R = g_bodyP[i].w;
    float x = (r - R) / R;
    vec3 n = d / r, mainDir;
    vec3 Lc = PlanetLight(i, g_bodyP[i].xyz + d, n, mainDir);
    return atm * dot(Lc, vec3(0.33)) * exp(-x / 0.022) * 1.6 / R;
}

// ---------- свечение вокруг ----------

// Пульсар: два луча вдоль магнитной оси, магнитосфера (замкнутые линии диполя),
// туманность ветра (кольцо, тор и струи вдоль оси вращения, как у Крабовидной).
vec3 PulsarGlow(int i, vec3 d, float r) {
    float R = g_bodyP[i].w;
    vec3 M = g_bodyG[i].xyz, S = g_bodyS[i].xyz;
    bool mag = BodyType(i) == BT_MAGNETAR;
    float Lb = g_bodyG[i].w, wb = g_bodyV[i].w;
    vec3 col = vec3(0.0);
    float t = iTime;

    // магнитосфера: L = r / sin^2(theta) постоянно вдоль линии поля
    float Lmax = (mag ? 9.0 : 5.0) * R;
    if (r < Lmax && g_bodyF[i].x > 0.0) {
        float ct = dot(d, M) / r;
        float s2 = max(1.0 - ct * ct, 1e-3);
        float L = r / s2;
        if (L > 1.1 * R && L < Lmax) {
            vec3 e1 = cross(S, M);
            if (dot(e1, e1) < 1e-4) e1 = cross(vec3(0.0, 0.0, 1.0), M);
            e1 = normalize(e1);
            vec3 e2 = cross(M, e1);
            float ph = atan(dot(d, e2), dot(d, e1));
            float shells = pow(0.5 + 0.5 * cos(6.2831853 * L / (0.9 * R)), 8.0);
            float lines = pow(0.5 + 0.5 * cos(ph * 8.0), 16.0);
            float tw = mag ? 0.6 + 0.4 * BN(vec3(L * 0.8, ph * 2.0, t * 0.7)) : 1.0;
            float dens = (0.15 * shells + lines * shells) * exp(-(L - R) / ((mag ? 3.0 : 1.6) * R)) * smoothstep(Lmax, 0.7 * Lmax, L) * tw;
            col += (mag ? vec3(0.62, 0.45, 1.0) : vec3(0.45, 0.62, 1.0)) * dens * g_bodyF[i].x * 0.8 / R;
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
            // внутреннее кольцо с узлами
            float ringR = 0.5 * Rt;
            float x1 = (rho - ringR) / (0.05 * Rt), y1 = h / (0.035 * Rt);
            float ring = exp(-x1 * x1 - y1 * y1);
            float kn = 0.5 + 0.5 * BN(vec3(cos(ph) * 3.0, sin(ph) * 3.0, t * 0.15));
            float knots = 0.35 + 0.65 * kn * kn;
            // тор, пушистый
            float x2 = (rho - Rt) / (0.32 * Rt), y2 = h / (0.26 * Rt);
            float tor = exp(-x2 * x2 - y2 * y2);
            float turb = 0.4 + 0.6 * (0.5 + 0.5 * BN(d / Rt * 3.0 + vec3(0.0, t * 0.05, 0.0)));
            // струи вдоль оси вращения
            float jw = 0.04 * Rt + 0.06 * abs(h);
            float jet = exp(-rho * rho / (jw * jw)) * exp(-abs(h) / (0.7 * Rt)) * smoothstep(0.6 * R, 2.0 * R, abs(h));
            jet *= 0.6 + 0.4 * BN(vec3(abs(h) * 0.6 - t * 3.0, rho, 1.7));
            vec3 c = vec3(0.85, 0.9, 1.0) * ring * knots * 0.9
                   + vec3(0.34, 0.4, 0.95) * tor * turb * 0.03
                   + vec3(0.6, 0.72, 1.0) * jet * 1.2;
            col += c * g_bodyF[i].y / max(Rt * 0.12, 0.2);
        }
    }
    // ореол у самой звезды
    col += (mag ? vec3(0.7, 0.6, 1.0) : vec3(0.6, 0.75, 1.0)) * exp(-(r - R) / (0.35 * R)) * 0.3 / R;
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
    if (fast < 1.0) for (int s = 0; s < 2; s++) {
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
        float along = exp(-h / Lb) * smoothstep(0.9 * R, 1.6 * R, h);
        float knots = 0.7 + 0.3 * BN(vec3(h * 0.3 - iTime * 6.0, float(s) * 5.3 + g_bodyS[i].w * 0.3, 0.7));
        float sd = sqrt(den);
        float sc = 0.3 * w;
        float core = exp(-q0 / (sc * sc)) * sc / sd * 0.8862269 * (LayerErf((segLen - tc) * sd / sc) - LayerErf(-tc * sd / sc));
        float sh = exp(-q0 / (w * w)) * w / sd * 0.8862269 * (LayerErf((segLen - tc) * sd / w) - LayerErf(-tc * sd / w));
        col += (cc * core * 6.0 + cs * sh * 1.1) * along * knots * (0.55 / w) * (1.0 - fast);
    }
    if (fast > 0.0) {
        // усреднённый за оборот луч: яркость размазана по окружности конуса
        vec3 d = w0 + Dn * (segLen * fract(jit));
        float r = length(d);
        float cosA = abs(dot(g_bodyG[i].xyz, S));
        float alpha = acos(clamp(cosA, 0.0, 1.0));
        float w = 0.55 * R + r * 0.06 * wb;
        float dl = w / max(r, 1e-3);
        float th = acos(clamp(abs(dot(d, S)) / max(r, 1e-4), 0.0, 1.0));
        float x = (th - alpha) / dl;
        float duty = dl * 1.7725 / (6.2831853 * max(sin(alpha), 0.12));
        float along = exp(-r / Lb) * smoothstep(0.9 * R, 1.6 * R, r);
        col += mix(cs, cc, 0.45) * (0.55 / w) * exp(-x * x) * duty * along * segLen * fast * 0.9;
    }
    return col;
}

// Корона звезды / белого карлика: тонкий светящийся слой над поверхностью.
vec3 StarGlow(int i, vec3 d, float r) {
    float R = g_bodyP[i].w;
    float k = g_bodyF[i].z;
    if (k <= 0.0) return vec3(0.0);
    vec3 n = d / r;
    vec3 q = BodyRot(n, g_bodyS[i].xyz, -g_bodyS[i].w);
    float x = (r - R) / R;
    // неровная корона: стримеры
    float str = 0.65 + 0.35 * BN(q * 3.0 + vec3(0.0, 0.0, iTime * 0.05));
    float glow = exp(-x / 0.06) * 2.0 + exp(-x / (0.35 * str)) * 0.5;
    vec3 c = KelvinToRgb(clamp(g_bodyM[i].z * 1.15, 1500.0, 40000.0));
    return c * glow * k * g_bodyM[i].w / R;
}

// Сколько тело светится вокруг себя: дальше этого радиуса свечение не считаем.
float BodyReach(int i) {
    int t = BodyType(i);
    float R = g_bodyP[i].w;
    // туманность ~0.66 длины луча, магнитосфера ~5-9 R (лучи считаются отдельно)
    if (t == BT_PULSAR || t == BT_MAGNETAR) return max(g_bodyF[i].y > 0.0 ? 0.7 * g_bodyG[i].w : 0.0, 10.0 * R);
    if (t == BT_PLANET) return length(PlanetAtm(int(g_bodyF[i].w + 0.5))) > 0.0 ? 1.12 * R : 0.0;
    return R * 4.0;
}

// Луч от A до B (прямой отрезок): свечение тел по пути и попадание в поверхность.
vec4 BodiesColor(vec4 Result, vec3 A, vec3 B, vec4 P, float E, float jit, out bool hit) {
    hit = false;
    vec3 D = B - A;
    float len = length(D);
    if (len < 1e-7) return Result;
    vec3 Dn = D / len;
    // ближайшее попадание в поверхность
    float tHit = 1e9; int iHit = -1;
    for (int i = 0; i < g_bodyN; i++) {
        vec3 oc = A - g_bodyP[i].xyz;
        float R = g_bodyP[i].w;
        float b = dot(oc, Dn), c = dot(oc, oc) - R * R;
        float disc = b * b - c;
        if (disc < 0.0) continue;
        float t0 = -b - sqrt(disc);
        if (c < 0.0) t0 = 0.0;       // начало уже внутри
        if (t0 >= 0.0 && t0 <= len && t0 < tHit) { tHit = t0; iHit = i; }
    }
    float segEnd = min(tHit, len);

    // свечение: две точки на отрезке со сдвигом от кадра к кадру
    vec3 glow = vec3(0.0);
    for (int i = 0; i < g_bodyN; i++) {
        int ty = BodyType(i);
        vec3 c = g_bodyP[i].xyz;
        float tc = clamp(dot(c - A, Dn), 0.0, segEnd);
        float dmin = length(A + Dn * tc - c);
        if ((ty == BT_PULSAR || ty == BT_MAGNETAR) && dmin < 3.5 * g_bodyG[i].w) {
            // вдоль длинного шага ширина и яркость луча меняются - режем шаг на части
            // при закрученных лучах ось заметно поворачивается вдоль шага - частей больше
            int parts = g_bodyX[i].z * segEnd > 0.04 ? 10 : 4;
            float part = segEnd / float(parts);
            for (int k = 0; k < parts; k++) glow += PulsarBeams(i, A + Dn * (part * float(k)), Dn, part, jit + 0.27 * float(k));
        }
        if (ty == BT_PLANET && int(g_bodyF[i].w + 0.5) == 4) {
            // кольцо: где отрезок пересекает плоскость экватора планеты
            vec3 S = g_bodyS[i].xyz;
            float dn = dot(Dn, S);
            if (abs(dn) > 1e-5) {
                float t = dot(c - A, S) / dn;
                if (t >= 0.0 && t <= segEnd) {
                    vec3 pr = A + Dn * t;
                    float R = g_bodyP[i].w;
                    float lod = clamp(log2(max(length(pr - gCamPos) * gPixAng / max(abs(dn), 0.05) / (1.03 * R / 2048.0), 1.0)), 0.0, 10.0);
                    vec4 rt = RingTex(length(pr - c), R, lod);
                    if (rt.a > 0.002) {
                        vec3 mainDir;
                        vec3 Lc = PlanetLight(i, pr, S, mainDir);
                        // лёд колец рассеивает почти одинаково под любым углом
                        Lc = PlanetLight(i, pr, mainDir, mainDir);
                        // тень планеты на кольце
                        vec3 oc = pr - c;
                        float b = dot(oc, mainDir), cq = dot(oc, oc) - R * R;
                        if (b < 0.0 && b * b - cq > 0.0) Lc *= 0.05;
                        Result.rgb += (1.0 - Result.a) * (glow * 0.5 + rt.rgb * Lc * 3.0) * rt.a;
                        glow *= 1.0 - rt.a;
                        Result.a += (1.0 - Result.a) * rt.a;
                    }
                }
            }
        }
        float reach = BodyReach(i);
        if (reach <= 0.0 || dmin > reach) continue;
        for (int k = 0; k < 2; k++) {
            float tt = segEnd * (float(k) + fract(jit + 0.5 * float(k))) * 0.5;
            vec3 d = A + Dn * tt - c;
            float r = max(length(d), g_bodyP[i].w);
            vec3 e = (ty == BT_PULSAR || ty == BT_MAGNETAR) ? PulsarGlow(i, d, r) : (ty == BT_PLANET ? PlanetGlow(i, d, r) : StarGlow(i, d, r));
            glow += e * (segEnd * 0.5);
        }
    }
    Result.rgb += glow * (1.0 - Result.a) * 0.5;

    if (iHit >= 0) {
        int i = iHit;
        vec3 p = A + Dn * tHit;
        vec3 n = normalize(p - g_bodyP[i].xyz);
        float mu = clamp(dot(n, -Dn), 0.0, 1.0);
        float g = clamp(BodyFreq(i, p, P, E), 0.3, 3.0);
        int ty = BodyType(i);
        vec3 col;
        if (ty == BT_PULSAR || ty == BT_MAGNETAR) col = PulsarSurface(i, n, mu, g);
        else if (ty == BT_PLANET) col = PlanetSurface(i, p, n, mu, -Dn);
        else col = StarSurface(i, n, mu, g);
        Result.rgb += (1.0 - Result.a) * col;
        Result.a = 1.0;
        hit = true;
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
