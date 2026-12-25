// Оболочка вокруг звезды из сцены «Жизнь звезды» (LifeDirector.cpp).
// g_shellA - центр и радиус; g_shellB - вид (1 планетарная, 2 сверхновая, 3 облако протозвезды),
// яркость, возраст 0..1, зерно; g_shellC - ось и вытянутость.
// Складывается со светом неба в конце: rgb - своё свечение, a - сколько света прошло насквозь.
float LsWeb(vec3 p, float k) { float n = GNoise(p); n = 1.0 / (1.0 + k * n * n); return n * n; }      // шум проходит через ноль - тонкая нить

vec4 LsPlanetary(vec3 q, float r, vec3 d, float age, float el, vec3 so) {
    float z = dot(d, g_shellC.xyz), Rs = 0.74 * (1.0 + el * (z * z - 0.45)) * (1.0 + 0.13 * GNoise(d * 1.7 + so));
    float x = r / Rs, n = 0.0, fil = 0.0, wall = 0.0;
    if (x > 0.60 && x < 1.55) {      // газ только у стенки, в пустоте шум не считаем
    vec3 w = GWarp(q * 3.4 + so, 0.45); n = GFbm(w, 4);
    fil = LsWeb(w * 0.9 + 4.0, 60.0) + 0.6 * LsWeb(w * 2.2 + 9.0, 45.0);
    // изнутри край резкий, наружу сходит долго; у полюсов стенка тоньше
    wall = (x < 1.0 ? exp(-pow((1.0 - x) / 0.17, 2.0)) : exp(-(x - 1.0) / 0.085)) * mix(1.0, 0.16, pow(abs(z), 1.4));
    wall *= clamp(0.30 + 2.6 * n, 0.02, 2.4) * 0.50 + 1.90 * fil * clamp(0.5 + 2.0 * n, 0.08, 2.0);
    }
    // узлы с хвостами: только тонкий слой по внутреннему краю, хвосты смотрят от звезды
    float spoke = smoothstep(0.66, 0.80, x) * smoothstep(1.22, 0.86, x); if (spoke > 0.01) spoke *= smoothstep(0.16, 0.52, GNoise(d * 19.0 + so) * 0.6 + GNoise(d * 41.0 + so) * 0.4);
    float halo = 0.055 * exp(-pow((r - 0.93) / 0.12, 2.0)); if (halo > 0.002) halo *= 0.5 + 1.6 * max(GFbm(d * 4.0 + so + 9.0, 3) + 0.15, 0.0);
    float ion = clamp((x - 0.70) / 0.58 + 0.30 * n, 0.0, 1.0);
    vec3 c = mix(vec3(0.09, 0.36, 0.72), vec3(0.24, 0.70, 0.66), smoothstep(0.0, 0.34, ion));
    c = mix(c, vec3(0.95, 0.60, 0.26), smoothstep(0.30, 0.56, ion)); c = mix(c, vec3(0.74, 0.17, 0.08), smoothstep(0.52, 0.86, ion));
    // головы узлов - отдельные крупинки с хвостами, не сплошная щётка
    vec3 ci = floor(d * 17.0), hh = Hash33(ci + so), cc = ci + 0.25 + 0.5 * hh; float lc = length(cc);
    if (abs(lc - 17.0) < 0.42 && hh.y > 0.58) {
        float kx = x - 0.70 - 0.16 * hh.x, a = length(d - cc / lc) * r, w = 0.0075 + 0.005 * hh.z, tw = w * (0.8 + 5.0 * max(kx, 0.0));
        spoke = 0.35 * spoke + (2.6 * exp(-a * a / (w * w)) * exp(-pow(kx / 0.030, 2.0)) + 1.1 * exp(-a * a / (tw * tw)) * smoothstep(0.0, 0.02, kx) * exp(-max(kx, 0.0) / 0.13)) * (0.5 + hh.z);
    } else spoke *= 0.35;
    vec3 e = c * wall + vec3(0.07, 0.26, 0.52) * 0.09 * smoothstep(0.98, 0.55, x) * (0.7 + 0.9 * n) + vec3(0.85, 0.52, 0.34) * spoke * 0.38 + vec3(0.42, 0.15, 0.12) * halo;
    return vec4(e * 2.5 * smoothstep(1.12, 0.90, r), 0.9 * spoke + 0.45 * wall);
}

vec4 LsSupernova(vec3 q, float r, vec3 d, float age, vec3 so) {
    // фронт бугристый: быстрые комья уходят вперёд
    float lob = 1.0 + 0.17 * GFbm(d * 2.3 + so, 3) + 0.06 * GNoise(d * 7.0 + so), x = r / (0.84 * lob);
    float hot = exp(-age * 9.0), cool = smoothstep(0.10, 0.65, age);
    float eo = exp(-pow((x - 0.93) / 0.055, 2.0)), ei = exp(-pow((x - 0.68) / 0.12, 2.0)), a = 0.0, b = 0.0, patchy = 0.0;
    vec3 w = q;
    if (eo + ei > 0.01) {        // вне двух оболочек волокон нет
    w = GWarp(q * 2.6 / lob + so, 0.45); w += 0.10 * vec3(GNoise(q * 11.0 + so), GNoise(q * 11.0 + so + 5.1), GNoise(q * 11.0 + so + 9.7));
    // сеть волокон на двух оболочках, рыжей снаружи и голубой внутри
    if (eo > 0.01) a = LsWeb(w * 1.6, 420.0) * 1.7 + LsWeb(w * 3.3 + 3.0, 300.0) * 1.1 + LsWeb(w * 7.0 + 7.0, 160.0) * 0.45;
    if (ei > 0.01) b = LsWeb(w * 2.2 + 21.0, 380.0) * 1.7 + LsWeb(w * 4.8 + 13.0, 220.0) * 0.9;
    patchy = clamp(0.62 + 2.0 * GFbm(q * 1.5 + so, 3), 0.06, 2.2);
    }
    float outer = eo * a * patchy, inner = ei * b * patchy, spikes = 0.0;
    if (x > 0.5 && age < 0.40) {
    // первые мгновения: иглы обломков пробивают оболочку наружу
    float side = GFbm(d * 1.3 + so + 2.0, 2), far_ = 1.12 + 0.42 * clamp(0.35 + 1.7 * side, 0.0, 1.0);
    float ray = pow(clamp(0.42 + 0.9 * GNoise(d * 13.0 + so) + 0.55 * GNoise(d * 31.0 + so), 0.0, 1.0), 5.0) * (0.25 + 1.7 * clamp(0.4 + 1.6 * side, 0.0, 1.0));
    spikes = ray * exp(-age * 30.0) * smoothstep(0.5, 0.9, x) * smoothstep(far_, 0.94, x);
    // сгустки: летят впереди фронта, каждый тянет след назад
    float kn = smoothstep(0.30, 0.62, GNoise(d * 9.0 + so + 31.0) + 0.45 * GNoise(d * 20.0 + so)), kx = 1.02 + 0.30 * fract(7.3 * GNoise(d * 2.0 + so));
    spikes += 0.55 * kn * exp(-age * 16.0) * smoothstep(kx + 0.015, kx - 0.01, x) * smoothstep(kx - 0.30, kx, x);
    }
    float fill = smoothstep(1.0, 0.75, x) * (0.022 + 0.13 * hot) * (1.0 - 0.85 * g_bhOn) * (0.6 + 0.8 * GFbm(q * 2.6 + so, 3)) + 0.10 * exp(-r * r * 9.0) * (1.0 - g_bhOn);
    if (g_bhOn > 0.5) fill *= 0.3 + 2.4 * smoothstep(-0.10, 0.45, GFbm(q * 6.5 + so + 11.0, 3));   // внутри рваный газ, а не ровная дымка
    // пульсар выдувает вокруг себя полость
    if (g_bhOn < 0.5) { float cav = mix(1.0, smoothstep(0.18, 0.62, r), smoothstep(0.12, 0.45, age)); inner *= cav; outer *= mix(0.45, 1.0, cav); fill *= cav; }
    vec3 cO = mix(vec3(1.25, 0.46, 0.15), vec3(0.72, 0.21, 0.12), cool), cI = mix(vec3(0.62, 0.50, 1.25), vec3(0.22, 0.42, 0.50), cool);
    vec3 e = cO * outer * 3.2 + mix(cI, vec3(1.0, 0.62, 0.85), 0.35 * (1.0 - cool) * smoothstep(0.6, 0.85, x)) * inner * 2.2;
    e += vec3(1.5, 0.30, 0.07) * spikes * 9.0 + mix(vec3(0.42, 0.55, 1.1), vec3(0.16, 0.24, 0.40), cool) * max(fill, 0.0);
    e *= mix(0.55, 2.6, hot);
    return vec4(e, (outer + inner) * 0.25 * cool);
}

// облако, из которого звезда ещё растёт: плоский диск пыли, рваный кокон и две струи
vec4 LsCocoon(vec3 q, float r, vec3 d, float age, vec3 so) {
    float z = dot(q, g_shellC.xyz), rho = sqrt(max(r * r - z * z, 1e-6)), t = STAR_T * 0.05;
    vec3 e1 = normalize(cross(g_shellC.xyz, vec3(0.13, 0.0, 1.0))), e2 = cross(g_shellC.xyz, e1);
    float ph = atan(dot(q, e2), dot(q, e1)) + 1.1 * log(rho + 0.05);
    float h = 0.009 + 0.085 * rho * sqrt(rho);
    float disk = exp(-z * z / (h * h)), n = disk > 0.004 && rho < 0.90 ? 1.0 : 0.0;
    if (n > 0.5) {
        // внутри диск крутится быстрее, и один узор навился бы в кольца: ведём два и плавно меняем их местами
        float tp = t / 1.6, f0 = fract(tp), f1 = fract(tp + 0.5), w0 = 1.0 - abs(2.0 * f0 - 1.0), a0 = ph - 1.6 * (f0 - 0.5) / (rho + 0.12), a1 = ph - 1.6 * (f1 - 0.5) / (rho + 0.12);
        n = mix(GFbm(vec3(cos(a1) * rho * 5.0, sin(a1) * rho * 5.0, z * 6.0) + so + 7.0 * floor(tp + 0.5), 4), GFbm(vec3(cos(a0) * rho * 5.0, sin(a0) * rho * 5.0, z * 6.0) + so + 7.0 * floor(tp) + 3.5, 4), w0) * 1.2;
    }
    disk *= smoothstep(0.88, 0.80, rho) * smoothstep(0.09, 0.14, rho) * smoothstep(0.88, 0.45, rho) * clamp(0.60 + 1.9 * n, 0.05, 2.2);
    vec3 w = q * 2.2 + so; w += 0.35 * vec3(GNoise(w), GNoise(w.yzx + 5.0), GNoise(w.zxy + 9.0));
    float env = (1.0 - age) * smoothstep(1.0, 0.35, r) * max(GFbm(w, 3) + 0.05, 0.0) * smoothstep(0.10, 0.35, rho / (abs(z) + 0.15));
    float jw = 0.016 + 0.055 * abs(z), jet = exp(-rho * rho / (jw * jw)) * smoothstep(0.06, 0.14, abs(z)) * smoothstep(0.98, 0.25, abs(z));
    if (jet > 0.004) jet *= 0.35 + 1.3 * pow(0.5 + 0.5 * sin(abs(z) * 34.0 - t * 40.0 + 2.0 * GNoise(q * 6.0 + so)), 3.0);
    // пыль диска светится жаром у звезды, дальше её только подсвечивает; щели прочистили зародыши планет
    disk *= 1.0 - 0.75 * exp(-pow((rho - 0.36) / 0.022, 2.0)) - 0.6 * exp(-pow((rho - 0.56) / 0.028, 2.0));
    vec3 e = mix(vec3(1.30, 0.66, 0.26), vec3(0.50, 0.24, 0.13), smoothstep(0.10, 0.60, rho)) * disk * (3.4 + 0.70 / (rho * rho + 0.02)) * clamp(0.42 + 2.6 * n, 0.10, 2.4);     // плотные рукава светлее: пыль непрозрачна, иначе фактуры не видно
    // струи вычистили в коконе две воронки, их стенки освещены изнутри
    float cw = 0.07 + 0.50 * pow(abs(z), 0.72), cv = exp(-pow((rho - cw) / (0.035 + 0.09 * abs(z)), 2.0)) * smoothstep(0.05, 0.16, abs(z)) * smoothstep(0.95, 0.25, r);
    e += vec3(0.62, 0.40, 0.25) * cv * (cv > 0.01 ? clamp(0.45 + 1.7 * GFbm(w * 1.7 + 8.0, 3), 0.0, 1.8) : 0.0) * (1.0 - 0.8 * age) * 0.95;
    e += vec3(0.34, 0.19, 0.12) * env * 0.80 + vec3(0.80, 0.34, 0.30) * jet * 3.4 * (1.0 - smoothstep(0.75, 1.0, age));
    return vec4(e, 22.0 * disk + 1.4 * env);
}

// ветер горячей звезды: комья газа летят от неё лучами, снаружи - сгребённый ими пузырь
vec4 LsWind(vec3 q, float r, vec3 d, float strong, vec3 so) {
    float r0 = g_bodyP[0].w / g_shellA.w, t = iTime * 0.055, k = r0 / max(r, r0);
    vec3 p = d * (3.0 + 1.5 * r) + d * (r - t) * 5.0;      // узор уносит наружу
    float n = GFbm(p + so, 3), cl = max(0.45 + 2.0 * n, 0.0);
    float str = 0.5 + 0.9 * max(GNoise(d * 6.0 + so) + 0.5 * GNoise(d * 15.0 + so), -0.4);
    float wind = k * k * smoothstep(1.0, 0.5, r) * cl * str;
    float x = r / (0.80 * (1.0 + 0.19 * GNoise(d * 1.9 + so)));
    vec3 w = q * 3.4 + so; if (abs(x - 1.0) < 0.26) w = GWarp(w, 0.5);
    float ring = max(strong * strong, 0.55) * exp(-pow((x - 1.0) / (x < 1.0 ? 0.10 : 0.05), 2.0)) * (abs(x - 1.0) < 0.26 ? (LsWeb(w, 150.0) + 0.7 * LsWeb(w * 2.1 + 6.0, 90.0)) * clamp(0.4 + 2.2 * GFbm(q * 1.4 + so, 2), 0.0, 2.0) : 0.0);
    vec3 e = vec3(0.50, 0.68, 1.0) * wind * (1.5 + 2.2 * strong) + mix(vec3(0.18, 0.55, 0.62), vec3(0.80, 0.25, 0.22), smoothstep(0.92, 1.08, x)) * ring * 1.5;
    return vec4(e, 0.0);
}

// Красный гигант: края у него толком нет. Конвекция выпирает атмосферу буграми, с одного бока рвётся пыльный выброс
vec4 LsGiant(vec3 q, float r, vec3 d, vec3 so) {
    float r0 = g_bodyP[0].w / g_shellA.w, t = iTime * 0.02, y = r / r0 - 1.0;
    float big = GFbm(d * 1.5 + so + t, 3), side = smoothstep(0.35, 0.95, dot(d, normalize(vec3(-0.62, 0.55, 0.45))) + 0.35 * GNoise(d * 3.0 + so));
    float hgt = 0.012 + 0.34 * max(big + 0.04, 0.0) + 0.05 * max(GNoise(d * 6.0 + so + t), 0.0) + 0.10 * side;
    float atm = exp(-max(y, 0.0) / (0.30 * hgt)) * smoothstep(hgt * 1.7, hgt * 0.5, y);
    float w = 0.0; if (y < 0.95) { vec3 p = GWarp(q / r0 * 1.7 + so - d * t, 0.6); w = max(GFbm(p, 4) + 0.06, 0.0); }
    float dust = w * exp(-y / 0.30) * smoothstep(0.98, 0.55, y) * (0.10 + 1.6 * side);
    return vec4(vec3(1.30, 0.36, 0.09) * atm * 2.6 * smoothstep(0.02, 0.13, hgt) + vec3(0.80, 0.30, 0.12) * dust * 2.4, 2.0 * dust);
}

vec4 LifeShell(vec3 ro, vec3 rd, float tMax, float jit) {
    float kind = g_shellB.x, R = g_shellA.w, br = g_shellB.y, age = g_shellB.z;
    if (kind < 0.5 || br <= 0.001) return vec4(0.0, 0.0, 0.0, 1.0);
    vec3 o = (ro - g_shellA.xyz) / R, so = SeedOff(g_shellB.w); tMax /= R;
    float b = dot(o, rd), lim = kind > 1.5 && kind < 2.5 ? 1.42 : 1.12, c = dot(o, o) - lim * lim, dd = b * b - c;
    vec3 E = vec3(0.0); float T = 1.0;
    if (dd > 0.0) {
        float s = sqrt(dd), t0 = max(-b - s, 0.0), t1 = min(-b + s, tMax);
        int N = kind < 1.5 || (kind > 2.5 && kind < 3.5) ? 120 : 80;
        float dt = (t1 - t0) / float(N);
        if (dt > 0.0) for (int i = 0; i < N; i++) {
            vec3 q = o + rd * (t0 + (float(i) + jit) * dt); float r = max(length(q), 1e-4); vec3 d = q / r;
            if (r > lim) continue;
            vec4 v = kind < 1.5 ? LsPlanetary(q, r, d, age, g_shellC.w, so) : kind < 2.5 ? LsSupernova(q, r, d, age, so) : kind < 3.5 ? LsCocoon(q, r, d, age, so) : kind < 4.5 ? LsWind(q, r, d, age, so) : LsGiant(q, r, d, so);
            E += T * v.rgb * dt; T *= exp(-v.a * dt * (kind > 2.5 ? 1.0 : br));
        }
        E *= kind > 1.5 && kind < 2.5 ? 1.0 : 1.6;
    }
    if (kind < 1.5) {
        // ореол у самой звезды: её ультрафиолет жжёт остатки газа
        vec3 pc = o + rd * max(-b, 0.0); float x = length(pc);
        E += vec3(0.34, 0.62, 1.0) * (0.10 * exp(-x / 0.045) + 0.035 * exp(-x / 0.16)) * (max(-b, 0.0) <= tMax + 0.2 ? 1.0 : 0.0);
    }
    if (kind > 1.5 && kind < 2.5) {
        // Вспышка: раскалённый шар, вокруг него короткие лучи. Слепит недолго, потом стягивается в точку
        vec3 pc = o + rd * max(-b, 0.0); float x = length(pc); vec3 dn = pc / max(x, 1e-4);
        float fl = exp(-age * 26.0) * smoothstep(0.0, 0.010, age), tail = exp(-age * 7.0) * (1.0 - g_bhOn), sz = 0.10 + 0.52 * fl;
        if (g_bhOn > 0.5) fl *= exp(-max(age - 0.012, 0.0) * 75.0);   // дыра уже есть: иначе линза размажет вспышку в ровное кольцо
        float st = 0.65 + 0.7 * GNoise(dn * 9.0 + so) + 0.35 * GNoise(dn * 21.0 + so);
        float core = exp(-x * x / (sz * sz)) * (5.5 * fl + 0.9 * tail) + 0.35 * tail * max(st, 0.0) * exp(-x / (0.16 + 0.30 * fl));
        E += mix(vec3(0.50, 0.68, 1.0), vec3(1.0, 0.95, 0.92), clamp(core, 0.0, 1.0)) * core;
    }
    return vec4(E * br, mix(1.0, T, kind > 2.5 ? br : 1.0));
}
