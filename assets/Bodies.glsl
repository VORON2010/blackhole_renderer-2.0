// Тела сцены: звёзды, белые карлики, пульсары, магнетары, планеты (src/Bodies.h).
// Подставляется в BufferA на место //@bodies, перед TraceRay.
//
// g_bodyP[i] = центр (в осях главной дыры), радиус
// g_bodyM[i] = масса, тип, температура, яркость
// g_bodyS[i] = ось вращения, угол поворота
// g_bodyG[i] = магнитная ось, длина лучей
// g_bodyV[i] = скорость, ширина лучей
// g_bodyF[i] = магнитосфера, туманность, корона, вариант раскраски

#define BT_STAR 0
#define BT_WD 1
#define BT_PULSAR 2
#define BT_MAGNETAR 3
#define BT_PLANET 4

int BodyType(int i) { return int(g_bodyM[i].y + 0.5); }

// шум со знаком, примерно -1..1 (PerlinNoise даёт ~0.3..0.7 вокруг 0.5)
float BN(vec3 p) { return clamp((PerlinNoise(p) - 0.5) * 4.0, -1.0, 1.0); }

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

vec3 PulsarSurface(int i, vec3 n, float mu, float g) {
    vec3 M = g_bodyG[i].xyz;
    vec3 S = g_bodyS[i].xyz;
    bool mag = BodyType(i) == BT_MAGNETAR;
    vec3 q = BodyRot(n, S, -g_bodyS[i].w);
    // кора: мелкая рябь, у магнетара - трещины
    float crust = 0.93 + 0.05 * BN(q * 6.0) + 0.03 * BN(q.zxy * 15.0 + 3.0);
    if (mag) crust *= 0.8 + 0.35 * smoothstep(0.12, 0.0, abs(BN(q * 6.0 + 2.0)));
    vec3 base = mag ? vec3(0.78, 0.74, 1.0) : vec3(0.72, 0.84, 1.0);
    // горячие шапки у магнитных полюсов
    float c = abs(dot(n, M));
    float cap = exp(-(1.0 - c) * 55.0);
    float halo = exp(-(1.0 - c) * 9.0);
    vec3 col = base * crust * (0.3 + 0.12 * mu) + vec3(1.0, 0.97, 0.95) * (1.6 * cap) + base * 0.3 * halo;
    return col * pow(g, 1.5) * g_bodyM[i].w;
}

// Свет на планету: от звёзд сцены и от диска дыры.
vec3 PlanetLight(int i, vec3 p, vec3 n) {
    vec3 L = vec3(0.0);
    for (int j = 0; j < g_bodyN; j++) {
        int tj = BodyType(j);
        if (j == i || tj == BT_PLANET) continue;
        vec3 d = g_bodyP[j].xyz - p;
        float r = length(d);
        float R = g_bodyP[j].w;
        vec3 c = (tj == BT_PULSAR || tj == BT_MAGNETAR) ? vec3(0.7, 0.8, 1.0) * 0.25 : KelvinToRgb(clamp(g_bodyM[j].z, 1200.0, 40000.0));
        float k = R * R / (r * r) * 60.0 * g_bodyM[j].w;
        // мягкий терминатор: звезда не точка
        float nl = clamp((dot(n, d / r) + 0.6 * R / r) / (1.0 + 0.6 * R / r), 0.0, 1.0);
        L += c * k * nl;
    }
    if (g_bhOn > 0.5) {
        vec3 d = -p; float r = length(d);
        float k = iBrightmut * 18.0 * iOuterRadiusRs / (r * r + 1.0);
        L += vec3(1.0, 0.72, 0.45) * g_iDiskColor * k * clamp(dot(n, d / r) * 0.8 + 0.2, 0.0, 1.0);
    }
    return L;
}

vec3 PlanetSurface(int i, vec3 p, vec3 n) {
    vec3 S = g_bodyS[i].xyz;
    vec3 q = BodyRot(n, S, -g_bodyS[i].w);
    int look = int(g_bodyF[i].w + 0.5);
    vec3 alb;
    float lat = dot(q, S);
    if (look == 2) {
        // газовый гигант: полосы по широте, завихрения
        float w = BN(q * vec3(3.0, 9.0, 3.0) + 4.0);
        float b = sin(lat * 15.0 + w * 2.2) * 0.5 + 0.5;
        float b2 = sin(lat * 37.0 + w * 4.0) * 0.5 + 0.5;
        alb = mix(vec3(0.72, 0.58, 0.42), vec3(0.93, 0.86, 0.72), b);
        alb = mix(alb, vec3(0.55, 0.38, 0.28), 0.35 * b2 * b2);
    } else if (look == 1) {
        float h = BN(q * 2.2 + 1.3) + 0.5 * BN(q * 5.0 - 2.0);
        float land = smoothstep(0.05, 0.15, h);
        alb = mix(vec3(0.05, 0.13, 0.32), mix(vec3(0.22, 0.32, 0.14), vec3(0.45, 0.38, 0.26), smoothstep(0.5, 0.9, h)), land);
        alb = mix(alb, vec3(0.95), smoothstep(0.8, 0.92, abs(lat)));
        float cl = BN(BodyRot(q, S, -iTime * 0.02) * 4.0 + 9.0) + 0.4 * BN(q * 9.0 - 3.0);
        alb = mix(alb, vec3(0.92), smoothstep(0.15, 0.6, cl) * 0.8);
    } else {
        float h = BN(q * 3.0) + 0.5 * BN(q * 7.0 + 5.0) + 0.25 * BN(q * 15.0);
        alb = mix(vec3(0.33, 0.3, 0.28), vec3(0.55, 0.47, 0.38), smoothstep(-0.2, 0.8, h));
        // кратеры: тёмные пятна с ярким краем
        vec2 w = Worley3(q * 6.0);
        alb *= 0.85 + 0.25 * smoothstep(0.08, 0.16, w.x) - 0.15 * smoothstep(0.16, 0.05, w.x);
    }
    return alb * PlanetLight(i, p, n);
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
vec3 PulsarBeams(int i, vec3 A, vec3 Dn, float segLen) {
    vec3 c = g_bodyP[i].xyz;
    float R = g_bodyP[i].w;
    vec3 M = g_bodyG[i].xyz;
    float Lb = g_bodyG[i].w, wb = g_bodyV[i].w;
    bool mag = BodyType(i) == BT_MAGNETAR;
    vec3 cc = mag ? vec3(0.95, 0.85, 1.0) : vec3(0.85, 0.93, 1.0);
    vec3 cs = mag ? vec3(0.62, 0.4, 1.0) : vec3(0.42, 0.56, 1.0);
    vec3 w0 = A - c;
    vec3 col = vec3(0.0);
    for (int s = 0; s < 2; s++) {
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
        col += (cc * core * 6.0 + cs * sh * 1.1) * along * knots * (0.55 / w);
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
    if (t == BT_PLANET) return 0.0;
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
            float part = segEnd * 0.25;
            for (int k = 0; k < 4; k++) glow += PulsarBeams(i, A + Dn * (part * float(k)), Dn, part);
        }
        float reach = BodyReach(i);
        if (reach <= 0.0 || dmin > reach) continue;
        for (int k = 0; k < 2; k++) {
            float tt = segEnd * (float(k) + fract(jit + 0.5 * float(k))) * 0.5;
            vec3 d = A + Dn * tt - c;
            float r = max(length(d), g_bodyP[i].w);
            vec3 e = (ty == BT_PULSAR || ty == BT_MAGNETAR) ? PulsarGlow(i, d, r) : StarGlow(i, d, r);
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
        else if (ty == BT_PLANET) col = PlanetSurface(i, p, n);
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
    // у горла дыры воронка уходит вниз - туда сетку не рисуем
    float throat = 1.0;
    if (g_bhOn > 0.5) throat *= smoothstep(1.02, 1.6, length(p.xz) / (2.0 * CONST_M));
    if (BH2_ON) throat *= smoothstep(1.02, 1.6, length(p.xz - g_bh2Pos.xz) / (2.0 * g_bh2Mass));

    float step_ = g_sheet.w;
    float dist = length(p - cam);
    float w = 0.012 + 0.0011 * dist;
    vec2 cell = abs(fract(uv / step_ + 0.5) - 0.5) * step_;
    float line = 1.0 - smoothstep(0.0, w, min(cell.x, cell.y));
    vec2 cellM = abs(fract(uv / (5.0 * step_) + 0.5) - 0.5) * 5.0 * step_;
    float major = 1.0 - smoothstep(0.0, w * 1.4, min(cellM.x, cellM.y));
    // дальние линии сливаются - гасим, чтобы не рябило
    float far = smoothstep(0.35 * step_, 0.12 * step_, w);
    line = max(line * 0.6 * far, major * mix(0.5, 1.0, far));
    float fade = smoothstep(edge, 0.7 * edge, rc) * throat;
    // чем глубже яма, тем холоднее и тусклее
    float depth = clamp((g_sheet.x - p.y) / max(6.0 * g_sheet.y * sqrt(2.0 * CONST_M * edge), 1.0), 0.0, 1.0);
    vec3 col = mix(vec3(0.82, 0.88, 0.95), vec3(0.42, 0.6, 0.95), depth) * 0.5 * g_sheetC.w;
    float a = line * fade * (1.0 - 0.45 * depth);
    float fill = 0.05 * fade;
    Result.rgb += (1.0 - Result.a) * col * a;
    Result.a += (1.0 - Result.a) * (a * 0.5 + fill);
    return Result;
}
