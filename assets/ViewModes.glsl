// Чем смотрим на небо. Кадр сюда приходит в линейном свете, до кривой.
//   1 - рентген (как Чандра): светит только горячее, холодный газ и пыль не видны
//   2 - дешёвая труба 70 мм, глазом: мутно, цветная кайма, воздух дрожит, слабое - серое
//   3 - Sky-Watcher 200 мм с камерой: цвет есть, но мешают воздух, шум и засветка
//   4 - Хаббл: воздуха нет, только предел зеркала и кресты от растяжек
float VmHash(vec2 p) { vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float VmLum(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 VmSrc(vec2 uv) { return max(texture(iChannel0, uv).rgb + texture(g_layerTex, uv).rgb, 0.0); }

// размытие гауссианой, s - сигма в пикселях окна
vec3 VmBlur(vec2 uv, float s, float cut) {
    vec3 sum = vec3(0.0); float ws = 0.0;
    float rot = 6.2831853 * VmHash(floor(uv * iResolution.xy));
    for (int i = 0; i < 40; i++) {
        float r = sqrt((float(i) + 0.5) / 40.0) * 2.4 * s, a = float(i) * 2.39996323 + rot, w = exp(-0.5 * r * r / (s * s));
        sum += w * min(VmSrc(uv + vec2(cos(a), sin(a)) * r / iResolution.xy), vec3(cut)); ws += w;
    }
    return sum / ws;
}

// кресты от растяжек вторичного зеркала. Берём только точечные источники
vec3 VmSpikes(vec2 uv, float turn, float len, float thr) {
    vec3 sum = vec3(0.0);
    float c = cos(turn), s = sin(turn);
    for (int d = 0; d < 4; d++) {
        vec2 dir = d == 0 ? vec2(c, s) : d == 1 ? vec2(-c, -s) : d == 2 ? vec2(-s, c) : vec2(s, -c);
        for (int i = 1; i <= 44; i++) {
            float x = float(i) / 44.0;
            vec3 l = texture(g_layerTex, uv + dir * x * len / iResolution.xy).rgb;
            // длина луча у каждого цвета своя: дифракция шире в красном
            sum += max(l - thr, 0.0) * exp(-x * vec3(4.2, 4.8, 5.6)) * (0.75 + 0.25 * cos(x * 60.0));
        }
    }
    return sum;
}

vec2 VmAir(vec2 uv, float amp) {   // воздух: картинка плывёт и дышит
    vec2 p = uv * vec2(iResolution.x / iResolution.y, 1.0) * 9.0; float t = iTime * 2.3;
    vec2 o = vec2(sin(p.y * 1.7 + t) + 0.6 * sin(p.x * 2.9 - 1.7 * t + 1.3), cos(p.x * 1.9 - 1.2 * t) + 0.6 * sin(p.y * 3.1 + 1.4 * t));
    return uv + o * amp / iResolution.xy;
}

vec3 VmXray(vec2 uv) {
    // пиксель детектора крупнее нашего
    float cell = max(iResolution.y / 420.0, 1.0);
    vec2 id = floor(uv * iResolution.xy / cell), q = (id + 0.5) * cell / iResolution.xy;
    float s = max(iResolution.y / 520.0, 1.0);
    vec3 c = VmBlur(q, s, 40.0);
    // жёсткость: у горячего газа и синхротрона синий не слабее красного
    float hard = c.b / max(c.r + 0.35 * c.g, 1e-4);
    float w = 0.02 + 0.98 * smoothstep(0.42, 1.25, hard);
    // освещённые Солнцем поверхности в рентгене почти чёрные
    float surf = texture(g_layerTex, q).a, L = VmLum(c);
    w *= mix(1.0, 0.03 + 0.97 * smoothstep(1.0, 6.0, L), surf);
    float I = 1.05 * (L * 0.6 + c.b * 0.6) * w;
    I = max(I, 0.9 * smoothstep(6.0, 16.0, L));                // раскалённое добела - это уже миллионы градусов
    // счёт отдельных фотонов
    float n = I * 90.0 + 0.15;
    I = max(n + sqrt(n) * (VmHash(id + floor(iTime * 3.0) * 7.3) + VmHash(id * 1.7 + 31.0) - 1.0) * 0.9 - 0.25, 0.0) / 90.0;
    float x = 1.0 - exp(-1.9 * pow(I, 0.62));
    vec3 col = mix(vec3(0.0), vec3(0.0, 0.015, 0.42), smoothstep(0.0, 0.22, x));
    col = mix(col, vec3(0.0, 0.30, 0.96), smoothstep(0.18, 0.52, x));
    col = mix(col, vec3(0.42, 0.80, 1.0), smoothstep(0.50, 0.76, x));
    return mix(col, vec3(1.0, 0.97, 0.94), smoothstep(0.76, 0.97, x));
}

// линейный свет -> линейный свет, дальше общая кривая
vec3 VmScope(vec2 uv, vec2 frag) {
    float h = iResolution.y / 1080.0;
    vec2 v = (uv - 0.5) * vec2(iResolution.x / iResolution.y, 1.0);
    float r = length(v);
    if (g_viewMode == 2) {
        vec2 a = VmAir(uv, 2.6 * h), off = v * 0.0042;
        vec3 c;
        c.g = VmBlur(a, 2.6 * h, 6.0).g;
        c.r = VmBlur(a + off, 3.0 * h, 6.0).r;
        c.b = VmBlur(a - off, 4.4 * h, 6.0).b;                      // синий у ахромата не в фокусе
        c *= 0.80;                                                 // мало света
        float L = VmLum(c), cone = smoothstep(0.04, 0.45, L);       // слабое глаз видит без цвета
        c = mix(vec3(0.92, 1.0, 1.04) * L * smoothstep(0.004, 0.05, L), c, cone);
        c += vec3(0.0065, 0.0060, 0.0062);                         // городское небо
        float edge = 1.0 - smoothstep(0.462, 0.476, r);            // поле окуляра
        return c * edge * (1.0 - 0.45 * smoothstep(0.20, 0.47, r));
    }
    if (g_viewMode == 3) {
        vec2 a = VmAir(uv, 0.5 * h);
        // кома параболы: к краю звёзды тянутся наружу
        vec3 c = 0.65 * VmBlur(a, 1.25 * h, 20.0) + 0.35 * VmBlur(a - v * 0.0035 * r, 1.7 * h, 20.0);
        c += VmSpikes(uv, 0.0, 46.0 * h, 0.5) * 0.020;
        c = c * 1.15 + mix(vec3(0.0050, 0.0042, 0.0040), vec3(0.0095, 0.0070, 0.0052), 1.0 - uv.y);   // засветка от горизонта
        vec3 n = vec3(VmHash(frag), VmHash(frag + 37.0), VmHash(frag + 91.0)) + vec3(VmHash(frag + 11.0), VmHash(frag + 53.0), VmHash(frag + 71.0)) - 1.0;
        c += n * sqrt(c * 0.0011 + 0.0000045);
        return max(c, 0.0) * (1.0 - 0.30 * r * r);
    }
    // Хаббл: чуть резче и глубже, чем глаз
    vec3 c = VmSrc(uv), b = VmBlur(uv, 2.2 * h, 4.0);
    float Lc = VmLum(min(c, vec3(4.0))), Lb = VmLum(b);
    c *= clamp(pow((Lc + 0.02) / (Lb + 0.02), 0.45), 0.75, 1.45);
    c *= 1.0 + 0.45 * exp(-Lb * 6.0);
    if (g_hubbleSho == 1) {
        // узкие фильтры: сера - красный, водород - зелёный, кислород - синий
        float Ha = c.r, O3 = 0.5 * (c.g + c.b), S2 = max(c.r - 0.55 * c.b, 0.0);
        vec3 p = vec3(1.05 * S2 + 0.30 * Ha, 0.62 * Ha + 0.30 * O3, 1.05 * O3);
        c = mix(p * VmLum(c) / max(VmLum(p), 1e-5), c, smoothstep(0.6, 3.0, Lc));
    }
    c += VmSpikes(uv, 0.7853982, 90.0 * h, 0.35) * 0.030;
    return c;
}
