// Форма пространства за сингулярностью: тессеракт и N-мерная губка.
// Подставляется и в BufferA (рисуем), и в BufferB (камера упирается в стены).

// Тессеракт объёмом: решётка из сплошных балок. Балка - там, где сходятся грани двух
// семейств из N измерений (оси и сдвиги среза считает Tesseract.h). Балки наших трёх
// осей - тёплые и твёрдые, балки лишних измерений тоньше и светятся холодным.
vec4 TessMap(vec3 p) {
    int N = clamp(g_tessDims, 3, 10);
    float T = g_tessTime;
    float d1 = 1e9, d2 = 1e9, d3 = 1e9; int i1 = 0, i2 = 1;
    for (int i = 0; i < 10; i++) {
        if (i >= N) break;
        float x = dot(g_tessU[i], p) + g_tessO[i];
        float di = abs(x - floor(x + 0.5)) / max(length(g_tessU[i]), 0.06);
        if (di < d1) { d3 = d2; d2 = d1; i2 = i1; d1 = di; i1 = i; }
        else if (di < d2) { d3 = d2; d2 = di; i2 = i; }
        else if (di < d3) { d3 = di; }
    }
    bool mainPair = (i1 < 3 && i2 < 3);
    // Свои балки - квадратные со скруглёнными рёбрами, на стыках узлы.
    // Чужие измерения - тонкие нити. Отрицательный цвет = нить светится сама (это её свет).
    vec2 qb = vec2(d1, d2) - 0.04;
    float beam = mainPair ? length(max(qb, 0.0)) + min(max(qb.x, qb.y), 0.0) - 0.012
                          : length(vec2(d1, d2)) - 0.007;
    if (!mainPair) {
        // почти параллельные семейства граней пересекаются густо и сливаются в светящийся
        // лист - такие нити не рисуем
        vec3 u1 = g_tessU[i1], u2 = g_tessU[i2];
        float sinA = length(cross(u1, u2)) / max(length(u1) * length(u2), 1e-6);
        if (sinA < 0.45) beam = 0.25;
    }
    float node = mainPair ? length(vec3(d1, d2, d3)) - 0.075 : 1e9;
    float d = min(beam, node);
    vec3 col;
    if (mainPair) {
        // тёмный полированный орех: волокна вдоль балки и стыки досок
        vec3 ax = normalize(cross(g_tessU[i1], g_tessU[i2]));
        float along = dot(p, ax);
        float grain = 0.5 + 0.5 * sin(along * 11.0 + 4.0 * sin(along * 1.3 + d1 * 70.0) + d2 * 40.0);
        float joint = smoothstep(0.0, 0.03, abs(fract(along * 0.5) - 0.5));
        col = mix(vec3(0.32, 0.19, 0.1), vec3(0.55, 0.36, 0.2), grain) * (0.55 + 0.45 * joint);
        if (node < beam) col = vec3(0.62, 0.48, 0.3);   // узлы - латунь
    } else {
        // по нитям бегут импульсы света - «нити времени»
        vec3 dir = cross(g_tessU[i1], g_tessU[i2]);
        float along = dot(p, dir / max(length(dir), 1e-4));
        float pulse = pow(0.5 + 0.5 * sin(along * 1.7 - T * 1.4 + float(i1 * 7 + i2 * 3)), 10.0);
        col = -vec3(1.0, 0.72, 0.38) * (0.25 + 3.5 * pulse);
    }
    return vec4(col, d * 0.8);
}

// Губка Менгера в N измерениях (3..10). Наше пространство - трёхмерный срез, наклонённый
// к лишним осям и медленно в них поворачивающийся: стены перетекают, коридоры открываются
// там, где их не было. При N = 3 это обычный куб Менгера.
// Координаты лежат в vec4 + vec4 + vec2. Неиспользуемые оси держим равными 1: для складки
// это неподвижная точка (|1|*3 - 2 = 1), а в расстояние до куба она ничего не добавляет.
// Подкуб остаётся, если по центру не больше K осей. Сортировка не нужна: решают K
// наименьших координат. K растёт с N, чтобы губка была такой же плотной, как кубик
// Менгера в 3D (иначе в 7-10D от неё остаётся пыль).
#define INT_WORLD 4.0
float IntMin4(vec4 v) { return min(min(v.x, v.y), min(v.z, v.w)); }
vec4 IntMap(vec3 pw) {
    if (g_interior == 0) return TessMap(pw);
    int N = clamp(g_fracDims, 3, 10);
    float T = g_tessTime * g_tessTwist;
    vec3 p3 = pw / INT_WORLD;
    int K = N < 5 ? 1 : (N < 7 ? 2 : (N < 8 ? 3 : (N < 9 ? 4 : (N < 10 ? 5 : 6))));
    // Сдвиг среза по лишней оси. K-1 лишних осей проходят по центру слоя, остальные - по краю:
    // тогда на первом уровне срез устроен как кубик Менгера, и в середине остаётся полость.
    // Каждая лишняя ось k наклонена к одной из x, y, z (по очереди) - без массивов, они медленные.
    vec3 P = p3;
    vec4 A = vec4(0.0, 0.0, 0.0, 1.0), B = vec4(1.0);
    vec2 C = vec2(1.0);
    #define INT_EXTRA(k, axis, out_) if (N > k) { \
        float fk = float(k); \
        float o = (k - 3 < K - 1) ? 0.1 * sin(fk * 2.31 + 0.7) : 0.66 + 0.12 * sin(fk * 1.37); \
        float ang = 0.33 * sin(fk * 1.7) + 0.05 * sin(0.03 * T + fk); \
        float c = cos(ang), sn = sin(ang); \
        float x = P.axis; P.axis = c * x - sn * o; out_ = sn * x + c * o; }
    INT_EXTRA(3, x, A.w)
    INT_EXTRA(4, y, B.x)
    INT_EXTRA(5, z, B.y)
    INT_EXTRA(6, x, B.z)
    INT_EXTRA(7, y, B.w)
    INT_EXTRA(8, z, C.x)
    INT_EXTRA(9, x, C.y)
    #undef INT_EXTRA
    A.xyz = P;
    // губка повторяется по всем осям: края у неё нет, ты всегда внутри
    A = mod(A + 1.0, 2.0) - 1.0; B = mod(B + 1.0, 2.0) - 1.0; C = mod(C + 1.0, 2.0) - 1.0;
    float scale = 1.0;
    float trapA = 1e3, trapB = 1e3;
    for (int it = 0; it < 4; it++) {
        A = abs(A); B = abs(B); C = abs(C);
        A = 3.0 * A - 2.0; B = 3.0 * B - 2.0; C = 3.0 * C - 2.0;
        // K наименьших координат, если они ближе к центру, уходят в центральный подкуб
        vec4 lA = vec4(lessThan(A, vec4(-1.0))), lB = vec4(lessThan(B, vec4(-1.0)));
        vec2 lC = vec2(lessThan(C, vec2(-1.0)));
        float cnt = dot(lA, vec4(1.0)) + dot(lB, vec4(1.0)) + lC.x + lC.y;
        if (cnt <= float(K)) {
            // все, кто тянется к центру, помещаются - сдвигаем разом
            A += 2.0 * lA; B += 2.0 * lB; C += 2.0 * lC;
        } else {
        vec4 MA = vec4(0.0), MB = vec4(0.0); vec2 MC = vec2(0.0);
        for (int r = 0; r < 6; r++) {
            if (r >= K) break;
            vec4 a4 = A + 1e3 * MA, b4 = B + 1e3 * MB; vec2 c2 = C + 1e3 * MC;
            float m = min(min(IntMin4(a4), IntMin4(b4)), min(c2.x, c2.y));
            if (m >= -1.0) break;
            vec4 eA = vec4(equal(a4, vec4(m))), eB = vec4(equal(b4, vec4(m))); vec2 eC = vec2(equal(c2, vec2(m)));
            A += 2.0 * eA; B += 2.0 * eB; C += 2.0 * eC;
            MA += eA; MB += eB; MC += eC;
        }
        }
        scale *= 3.0;
        trapA = min(trapA, abs(A.y));
        trapB = min(trapB, abs(A.z));
    }
    vec4 bA = abs(A) - 1.0, bB = abs(B) - 1.0;
    vec2 bC = abs(C) - 1.0;
    float o = dot(max(bA, 0.0), max(bA, 0.0)) + dot(max(bB, 0.0), max(bB, 0.0)) + dot(max(bC, 0.0), max(bC, 0.0));
    float mm = max(max(max(bA.x, bA.y), max(bA.z, bA.w)), max(max(max(bB.x, bB.y), max(bB.z, bB.w)), max(bC.x, bC.y)));
    float d = (sqrt(o) + min(mm, 0.0)) / scale * INT_WORLD;
    // камень: светлее на гранях крупных кубов, темнее в мелких щелях
    vec3 col = mix(vec3(0.5, 0.48, 0.46), vec3(0.74, 0.7, 0.65), smoothstep(0.0, 0.6, trapA));
    col *= 0.7 + 0.3 * smoothstep(0.0, 0.3, trapB);
    return vec4(col, d);
}

