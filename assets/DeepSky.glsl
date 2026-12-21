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

// ---------------------------------------------------------------- спиральная галактика
// диск звёзд с экспоненциальным профилем, рукава - логарифмические спирали,
// голубые молодые звёзды и розовые области HII в рукавах, тонкий слой пыли по
// внутреннему краю рукавов, балдж по закону де Вокулёра, у части - перемычка
void VolSpiral(vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    float r = length(p.xy);
    float seed = B.x;
    float th = atan(p.y, p.x);
    float arms = floor(B.y);
    float bar = fract(B.y);                // доля - сила перемычки
    float floc = B.z;                      // 0 чёткие рукава .. 1 клочковатые (как M33)
    vec3 q = p * 5.0 + seed;
    float w = SkyFbmN(q * 0.6, 2);
    float pitch = 0.28 + 0.12 * fract(seed * 0.37);
    float lr = log(max(r, 0.015));
    // за перемычкой рукава начинаются с её концов
    float psi = arms * (th - lr / pitch) + w * mix(1.2, 3.5, floc) + seed;
    float arm = pow(0.5 + 0.5 * cos(psi), mix(5.0, 2.0, floc));
    float armIn = pow(0.5 + 0.5 * cos(psi + 0.6), 7.0);
    float zH = 0.009 + 0.012 * r;          // диск толще к краю
    float rim = smoothstep(1.0, 0.7, r);
    float disk = exp(-r / 0.27) * exp(-abs(p.z) / zH) * rim;
    float rb = length(vec3(p.xy, p.z * 1.6));
    float bulge = min(exp(-7.67 * (pow(max(rb, 1e-4) / 0.05, 0.25) - 1.0)), 300.0) * (1.0 - floc * 0.8);
    vec2 bq = vec2(p.x * cos(seed) + p.y * sin(seed), -p.x * sin(seed) + p.y * cos(seed));
    float barD = bar * exp(-VSq(bq.x / 0.17) - VSq(bq.y / 0.045) - abs(p.z) / 0.025) * 3.0;
    float clump = 0.45 + 1.1 * smoothstep(-0.15, 0.5, SkyFbmN(p * 45.0 + seed, oct));
    em += C_OLD * (disk * (0.55 + 0.45 * arm) * 1.3 + bulge * 0.22 + barD);
    em += C_YNG * disk * arm * clump * 2.4;
    float hii = smoothstep(0.55, 0.85, SkyFbmN(p * 80.0 + seed * 3.1, oct) * 0.8 + arm * 0.45) * arm * disk;
    em += C_HA * hii * 7.0;
    float dz = exp(-abs(p.z) / (zH * 0.45));
    float dust = dz * exp(-r / 0.32) * rim * (0.2 + 1.5 * armIn) * (0.35 + 1.3 * VSq(SkyRidge(p * 22.0 + seed, oct)));
    ext += dust * vec3(50.0, 64.0, 82.0); // синий гаснет сильнее: свет за пылью краснеет
}

// ---------------------------------------------------------------- эллиптическая
// гладкий шар старых звёзд (Серсик n = 4), у Центавра A - полоса пыли с молодыми
// звёздами (след проглоченной спиральной), у M87 и Геркулеса A - струи и радиопузыри
void VolEllipt(vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    float flat_ = B.y;
    int feat = int(B.z + 0.5);
    float rr = length(vec3(p.xy, p.z / flat_));
    // эффективный радиус - четверть облака: свет старых звёзд тянется далеко от ядра
    float I = min(exp(-7.67 * (pow(max(rr, 1e-4) / 0.22, 0.25) - 1.0)), 400.0);
    em += C_OLD * I * 0.5 * smoothstep(1.0, 0.6, rr);
    if ((feat & 1) != 0) {
        // полоса пыли поперёк, изогнутая: диск лежит под углом к оси галактики
        vec3 dp = vec3(p.x, p.y * 0.94 + p.z * 0.34, -p.y * 0.34 + p.z * 0.94);
        float r = length(dp.xy);
        float th = atan(dp.y, dp.x);
        float zw = dp.z - 0.05 * r * sin(2.0 * th + 0.7);
        float lane = exp(-abs(zw) / 0.025) * exp(-r / 0.22) * smoothstep(0.55, 0.3, r);
        float ridge = 0.4 + 1.2 * VSq(SkyRidge(dp * 14.0 + B.x, oct));
        ext += lane * ridge * vec3(70.0, 88.0, 110.0);
        float yng = lane * smoothstep(0.5, 0.8, SkyFbmN(dp * 60.0 + B.x, oct));
        em += (C_YNG * 0.8 + C_HA * 0.6) * yng * 2.5;
    }
    if ((feat & 2) != 0 || (feat & 4) != 0) {
        // струя: тонкая, с узлами, расширяется с расстоянием
        for (int s = 0; s < 2; s++) {
            if (s == 1 && (feat & 4) == 0) break;
            float z = s == 0 ? p.z : -p.z;
            float jl = (feat & 8) != 0 ? 0.7 : 0.45;
            if (z < 0.0 || z > jl) continue;
            float rj = length(p.xy + vec2(0.01 * sin(z * 18.0), 0.0));
            float wj = 0.004 + 0.03 * z;
            float knots = 0.5 + 0.8 * VSq4(0.5 + 0.5 * sin(z * 70.0 + B.x));
            em += C_SYN * exp(-VSq(rj / wj)) * knots * smoothstep(jl, jl * 0.6, z) * 12.0;
        }
    }
    if ((feat & 8) != 0) {
        // радиопузыри на концах струй (Геркулес A): кольца ударных волн, на снимках розовые
        for (int s = -1; s <= 1; s += 2) {
            vec3 lp = (p - vec3(0.0, 0.0, 0.78 * float(s))) / vec3(0.25, 0.25, 0.22);
            float lr = length(lp);
            float rings = 0.5 + 0.5 * sin(lp.z * 22.0 + SkyFbmN(lp * 3.0 + B.x, 2) * 3.0);
            float lobe = exp(-lr * lr * 2.5) * (0.4 + 0.9 * rings) * smoothstep(-0.1, 0.5, SkyFbmN(lp * 4.0 + B.x, oct));
            em += vec3(0.9, 0.45, 0.85) * lobe * 0.9;
        }
    }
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

// плотность газа и пыли (0 - пусто), oct - сколько октав деталей
float HiiDens(vec3 p, vec4 B, int oct, out float fil) {
    float seed = B.x;
    int kind = int(B.z + 0.5);
    vec3 sc = HiiCluster(B);
    vec3 q = kSkyRot * (p * 1.7) + vec3(seed * 1.7, seed * 0.6, -seed);
    // крупный вихрь сдвигает всё: облака не круглые, а рваные и вытянутые потоками
    vec3 w = vec3(SkyFbmN(q * 0.7, 3), SkyFbmN(q * 0.7 + 5.2, 3), SkyFbmN(q * 0.7 + 9.7, 3));
    vec3 pw = p + 0.32 * w;
    float env = smoothstep(1.0, 0.55, length(pw)) * smoothstep(1.0, 0.8, length(p));
    if (env <= 0.0) { fil = 0.0; return 0.0; }
    // турбулентный газ: крупные облака + волокна на всех масштабах
    float big = SkyFbmN(q * 1.9 + 1.6 * w, 3);
    float det = oct > 2 ? SkyFbmN(q * 7.0 + 2.6 * w, oct) : 0.0;
    fil = pow(SkyRidge(q * 4.2 + 3.0 * w, oct), 3.0);
    float d = big + 0.5 * det + 0.45 * fil - 0.1;
    vec3 dv = pw - sc;
    float rs = length(dv);
    float cav = B.y * (0.8 + 0.4 * SkyFbmN(dv / max(rs, 1e-4) * 2.2 + seed, 3));
    float th = 0.08;
    if (kind == 0) {
        // Орион: звёзды стоят перед вогнутой стенкой облака, мы смотрим в чашу
        float bowl = pw.z - sc.z - 0.12 - 0.55 * dot(pw.xy - sc.xy, pw.xy - sc.xy);
        d += 0.55 * smoothstep(-0.05, 0.25, bowl) - 0.4;
        th = 0.0;
    } else if (kind == 2) {
        // столбы: три колонны холодного газа растут из облака внизу к скоплению наверху;
        // свет звёзд объедает их вершины, оставляя пальцы и капли (испаряющиеся глобулы)
        float col = 0.0;
        for (int k = 0; k < 3; k++) {
            float fk = float(k);
            vec3 base = vec3(-0.42 + 0.4 * fk + 0.05 * sin(seed + fk), 0.75, 0.05 * fk - 0.05);
            vec3 tip = vec3(base.x * 0.7 + 0.04 * cos(seed * 1.3 + fk), -0.05 - (k == 0 ? 0.4 : k == 1 ? 0.15 : 0.0), base.z);
            vec3 ba = tip - base;
            vec3 pa = pw - base;
            float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
            float rad = mix(0.15, 0.065, h) * (k == 0 ? 1.15 : 0.9);
            float dd = length(pa - ba * h) - rad * (1.0 + 0.45 * SkyFbmN(pw * 9.0 + seed + fk * 5.0, 3));
            col = max(col, smoothstep(0.03, -0.04, dd));
        }
        // облако, из которого они растут, и слабый газ позади
        float floor_ = smoothstep(0.45, 0.8, pw.y + 0.15 * big);
        float back = 0.35 * smoothstep(0.1, 0.4, pw.z) * smoothstep(-0.2, 0.6, big + 0.3 * det);
        d = max(col * (1.0 + 0.3 * det), max(floor_ * (0.8 + 0.4 * det), back));
        th = 0.0;
    }
    // внутри полости газ выметен ветром звёзд
    float inside = smoothstep(cav * 0.7, cav * 1.1, rs);
    // резкие края облаков: плотность растёт быстрее порога шума
    float dn = max(d - th, 0.0);
    dn = dn * dn * 6.0 + dn * 0.6;
    // разреженный газ полости: он ионизован насквозь и даёт ровное сияние вокруг звёзд
    float haze = 0.06 * smoothstep(-0.4, 0.4, big + 0.5 * det) * smoothstep(cav * 1.6, cav * 0.5, rs);
    return (dn * mix(0.03, 1.0, inside) + haze) * env;
}

void VolHII(vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    float fil;
    float dens = HiiDens(p, B, oct, fil);
    vec3 sc = HiiCluster(B);
    vec3 toS = sc - p;
    float L = length(toS);
    // тень: сколько газа между точкой и скоплением (грубо, крупные формы)
    float tau = 0.0;
    float dummy;
    for (int k = 1; k <= 4; k++) tau += HiiDens(p + toS * (float(k) / 5.0), B, 2, dummy);
    tau *= L / 5.0;
    float ion = exp(-tau * 16.0) / (1.0 + VSq(L / 0.6));
    if (dens <= 0.0) {
        return;
    }
    // излучает ионизованный газ: n^2; у горячих звёзд - кислород, дальше водород, на самой
    // кромке - сера (густо-красная)
    float o3w = exp(-VSq(L / (0.22 + 0.5 * B.y)));
    float front = smoothstep(0.02, 0.4, tau) * ion * 4.0;
    float rec = dens * dens * ion;
    // на настоящих цветных снимках водород не алый: H-альфа с H-бета и азотом дают
    // розово-красный, в ярком - почти белый
    vec3 ha = vec3(1.0, 0.36, 0.42);
    em += (ha * (1.0 - 0.6 * o3w) + vec3(0.35, 0.9, 0.78) * o3w * 0.8) * (rec * 5.0 + dens * ion * 0.8);
    em += vec3(1.0, 0.25, 0.22) * front * dens * 0.9;
    // нейтральный газ - это пыль: гасит свет позади, синий сильнее
    float dust = dens * (1.0 - min(ion * 3.0, 0.9));
    ext += dust * vec3(14.0, 17.0, 22.0);
    // пыль отражает свет звёзд: у скопления голубоватая, в глубине - тёплая
    float lit = exp(-tau * 4.0) / (1.0 + VSq(L / 0.45));
    em += mix(vec3(0.75, 0.55, 0.38), vec3(0.42, 0.55, 0.95), exp(-L * 3.0)) * dust * lit * 0.7;
}

// ---------------------------------------------------------------- планетарная туманность
// оболочка, сброшенная умирающей звездой. Внутри - горячий кислород, снаружи - водород
// и азот. Кольцо - вытянутая оболочка, видимая с торца; Улитка - толстый тор с
// кометными узлами; Кошачий Глаз - вложенные оболочки и две лопасти
void VolPN(vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    int kind = int(B.y + 0.5);
    float seed = B.x;
    float n = SkyFbmN(p * 7.0 + seed, oct);
    vec3 ps = p / vec3(1.0, 1.0, B.z);
    float r = length(ps) + 0.05 * n;
    float dens = 0.0;
    if (kind == 0) {
        dens = exp(-VSq((r - 0.55) / 0.11)) * (0.7 + 0.6 * smoothstep(-0.3, 0.5, n)) + 0.25 * exp(-r * r * 6.0);
        dens += 0.06 * exp(-VSq((r - 0.82) / 0.1)) * smoothstep(-0.1, 0.4, SkyFbmN(p * 12.0, oct));
    } else if (kind == 1) {
        float cyl = length(ps.xy);
        dens = exp(-VSq((r - 0.58) / 0.16)) * smoothstep(0.15, 0.6, cyl / max(r, 1e-3));
        // кометные узлы: плотные капли с хвостами наружу
        vec3 cell = floor(p * 14.0);
        vec3 h = Hash33(cell + seed);
        vec3 kp = (cell + 0.2 + 0.6 * h) / 14.0;
        float kr = length(kp);
        if (abs(kr - 0.5) < 0.12 && h.x > 0.45) {
            vec3 dk = p - kp;
            vec3 radial = kp / max(kr, 1e-3);
            float al = dot(dk, radial);
            float perp = length(dk - radial * al);
            float knot = exp(-VSq(perp / 0.008)) * exp(-max(al, 0.0) / 0.05) * step(-0.012, al);
            ext += knot * vec3(25.0);
            em += C_HA * knot * 3.0;
        }
        dens *= 0.6 + 0.7 * smoothstep(-0.3, 0.5, n);
        // внутренняя полость заполнена разреженным горячим кислородом
        dens += 0.7 * exp(-r * r * 5.0) * (0.6 + 0.8 * smoothstep(-0.3, 0.5, n));
    } else {
        // вложенные оболочки и вытянутые лопасти
        // внешние кольца - следы прежних вспышек, в сотни раз слабее ядра и рваные
        dens = 0.0;
        float rl = length(p) + 0.015 * n;
        float brk = 0.4 + 0.6 * smoothstep(-0.4, 0.4, SkyFbmN(p * 5.0 + seed + 3.0, 3));
        for (int k = 1; k <= 5; k++) dens += 0.035 * brk * exp(-VSq((rl - 0.14 * float(k) - 0.2) / 0.014));
        dens += 0.006 * exp(-rl * rl * 4.0);
        // ядро: две пары лопастей под разными углами и эллиптическая оболочка вокруг
        vec3 lp = vec3(p.x * 0.9 + p.y * 0.4, -p.x * 0.4 + p.y * 0.9, p.z);
        vec3 lq = vec3(p.x * 0.6 - p.y * 0.8, p.x * 0.8 + p.y * 0.6, p.z);
        float lobes = exp(-VSq(length(vec2(lp.y, lp.z) / vec2(0.1, 0.09))) - VSq4(lp.x / 0.3));
        lobes += 0.6 * exp(-VSq(length(vec2(lq.y, lq.z) / vec2(0.08, 0.07))) - VSq4(lq.x / 0.24));
        float shell = exp(-VSq((length(lp / vec3(0.26, 0.13, 0.11)) - 0.9) / 0.12));
        float fil = 0.5 + 1.2 * VSq(SkyRidge(p * 18.0 + seed, oct));
        dens += (lobes * 0.35 + shell * 1.1) * fil * (0.7 + 0.6 * smoothstep(-0.3, 0.5, n));
    }
    float cm = kind == 2 ? smoothstep(0.12, 0.3, r + 0.04 * n) : smoothstep(0.42, 0.66, r + 0.06 * n);
    vec3 c = mix(C_O3 * 1.1, C_HA * 0.6 + C_N2 * 0.5, cm);
    em += c * dens * 4.0 * smoothstep(1.0, 0.85, length(p));
}

// ---------------------------------------------------------------- остаток сверхновой
// Краб: облако синхротронного свечения вокруг пульсара, оплетённое сетью волокон
// (водород и азот - красные, кислород и сера - жёлтые). Вуаль: тонкая морщинистая
// оболочка ударной волны, видимая только там, где мы смотрим вдоль неё
void VolSNR(vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    float seed = B.x;
    if (B.y < 0.5) {
        vec3 ps = p / vec3(1.0, 0.72, 0.66);
        float r = length(ps);
        float syn = exp(-r * r * 3.5) * (0.6 + 0.5 * SkyFbmN(p * 4.0 + seed, 3));
        em += C_SYN * syn * 0.9;
        vec3 w = vec3(SkyFbmN(p * 2.0 + seed, 2), SkyFbmN(p * 2.0 + seed + 4.0, 2), 0.0);
        float fil = pow(SkyRidge(p * 4.5 + seed + w * 1.5, oct), 7.0);
        float shell = smoothstep(0.3, 0.6, r) * smoothstep(1.0, 0.8, r);
        float hue = smoothstep(-0.2, 0.3, SkyFbmN(p * 3.0 + seed + 9.0, 2));
        em += mix(vec3(1.0, 0.35, 0.2), vec3(1.0, 0.85, 0.4), hue) * fil * shell * 14.0;
        ext += fil * shell * vec3(3.0);
    } else {
        vec3 w = vec3(SkyFbmN(p * 1.7 + seed, 3), SkyFbmN(p * 1.7 + seed + 3.0, 3), SkyFbmN(p * 1.7 + seed + 6.0, 3));
        float r = length(p + 0.12 * w);
        float shell = exp(-VSq((r - 0.8) / 0.035));
        float part = smoothstep(-0.15, 0.25, SkyFbmN(normalize(p) * 1.8 + seed, 2));
        float fil = pow(SkyRidge(p * 7.0 + w * 2.0 + seed, oct), 6.0);
        float side = smoothstep(0.76, 0.84, r + 0.02 * w.x);  // снаружи фронт - кислород
        vec3 c = mix(C_HA * 0.9, C_O3 * 1.1, side);
        em += c * shell * part * (0.15 + 3.0 * fil) * 3.0;
    }
}

// ---------------------------------------------------------------- тёмная туманность
// Конская Голова: столб холодной пыли поднимается из тёмного облака на фоне светящегося
// водорода; голова - изгиб вершины столба. Края пыли подсвечены
float HorseSdf(vec3 p, float seed) {
    vec3 a = vec3(0.04, -0.35, 0.0), b = vec3(0.0, 0.02, 0.0), c = vec3(-0.17, -0.04, 0.0);
    vec3 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
    float neck = length(pa - ba * h) - 0.085;
    vec3 pb = p - b, cb = c - b;
    float h2 = clamp(dot(pb, cb) / dot(cb, cb), 0.0, 1.0);
    float head = length(pb - cb * h2) - mix(0.08, 0.045, h2);
    float cloud = p.y + 0.3 + 0.07 * SkyFbmN(vec3(p.x * 3.0, 0.0, p.z * 3.0) + seed, 3);
    float k = 0.06;
    float sn = min(neck, head);
    float hh = clamp(0.5 + 0.5 * (cloud - sn) / k, 0.0, 1.0);
    return mix(cloud, sn, hh) - k * hh * (1.0 - hh);
}

void VolDark(vec3 p, vec4 B, int oct, inout vec3 em, inout vec3 ext) {
    float seed = B.x;
    p.y = -p.y; // верх кадра - вверх по небу
    // светящийся лист водорода позади, в волокнах, ярче к верху
    float back = smoothstep(0.35, -0.1, p.z) * smoothstep(-0.9, -0.2, p.z);
    float g = smoothstep(-0.3, 0.6, SkyFbmN(p * 2.5 + seed, oct)) * (0.5 + 1.2 * pow(SkyRidge(p * vec3(1.5, 4.0, 1.5) + seed, oct), 3.0));
    em += C_HA * back * g * 1.6 * smoothstep(-0.6, 0.4, p.y);
    float sd = HorseSdf(p + 0.04 * vec3(SkyFbmN(p * 6.0 + seed, oct), SkyFbmN(p * 6.0 + seed + 2.0, oct), 0.0), seed);
    float dust = smoothstep(0.02, -0.03, sd) * smoothstep(0.25, 0.05, abs(p.z));
    ext += dust * vec3(40.0, 46.0, 55.0);
    // подсвеченная кромка
    em += C_HA * exp(-VSq(sd / 0.012)) * smoothstep(0.25, 0.05, abs(p.z)) * 1.2;
    // отражательная туманность у яркой звезды внизу слева: голубая
    vec3 rp = p - vec3(-0.45, -0.55, 0.1);
    em += vec3(0.4, 0.55, 1.0) * exp(-dot(rp, rp) * 18.0) * 2.0 * smoothstep(-0.2, 0.4, SkyFbmN(p * 5.0 + seed, oct));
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
    if (type == VT_SPIRAL) VolSpiral(p, B, oct, em, ext);
    else if (type == VT_ELLIPT) VolEllipt(p, B, oct, em, ext);
    else if (type == VT_HII) VolHII(p, B, oct, em, ext);
    else if (type == VT_PN) VolPN(p, B, oct, em, ext);
    else if (type == VT_SNR) VolSNR(p, B, oct, em, ext);
    else if (type == VT_DARK) VolDark(p, B, oct, em, ext);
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

// цвет столбика: снимок в линейный свет, который после тонмаппинга вернётся к снимку
vec3 PhotoColumn(vec3 c0, float k) {
    if (max(c0.r, max(c0.g, c0.b)) < 1e-5) return vec3(0.0);
    vec3 disp = pow(c0, vec3(1.0 / 2.2)) * k * (g_skyExposure / 2.5);
    return InvTone(disp) / max(g_skyExposure, 1e-3);
}

// Объёмы туманностей и эллиптических заранее собраны tools/make_deepsky_volumes.py:
// g_dsVol хранит, как свет пикселя снимка распределён по глубине (по столбику сумма 1).
// Слоты стопкой по z, у каждого g_dsVolD слоёв от z = -1 (к Земле) до +1.
float PhotoShape(vec2 uv, float z, float slot) {
    float k = clamp((z + 1.0) * 0.5, 0.5 / g_dsVolD, 1.0 - 0.5 / g_dsVolD);
    return texture(g_dsVol, vec3(uv.x * 0.5 + 0.5, 0.5 - uv.y * 0.5, (slot + k) / float(g_dsVolN))).r;
}

void PhotoVol(vec3 lo, vec3 ld, float t0, float t1, float R, vec4 A, vec4 B, float pix, float jit,
              out vec3 Eo, out vec3 To) {
    Eo = vec3(0.0); To = vec3(1.0);
    int kind = int(B.z + 0.5);
    bool disk = kind == 1;
    if (!disk && g_dsVolN <= 0) return;
    float ta = t0, tb = t1;
    if (disk) {
        // у диска идём только через слой у его плоскости
        vec3 np = vec3(-A.x, A.y, 1.0);
        float f0 = dot(lo, np), f1 = dot(ld, np);
        float Hs = (0.03 + 0.42) * length(np);
        if (abs(f1) > 1e-7) {
            float u0 = (-Hs - f0) / f1, u1 = (Hs - f0) / f1;
            ta = max(ta, min(u0, u1)); tb = min(tb, max(u0, u1));
        } else if (abs(f0) > Hs) return;
        if (tb <= ta) return;
    }
    // насколько смотрим сбоку: 0 - с линии съёмки, 1 - поперёк
    float side = disk ? 0.0 : smoothstep(0.05, 0.5, 1.0 - abs(normalize(ld).z));
    const int N = 64;
    float dt = (tb - ta) / float(N);
    float dsl = dt / R;
    float layer = B.y;
    for (int s = 0; s < N; s++) {
        float t = ta + (float(s) + jit) * dt;
        vec3 p = lo + ld * t;
        // случайные туманности: снимок повёрнут и отражён (у известных A.y = A.z = 0)
        if (!disk) {
            float cr = cos(A.y), sr = sin(A.y);
            p.xy = vec2(cr * p.x - sr * p.y, sr * p.x + cr * p.y);
            if (A.z > 0.5) p.x = -p.x;
        }
        float zv = p.z + PH_V;
        if (zv < 0.05) continue;
        // столбики сходятся в точку съёмки: оттуда вид в точности снимок
        vec2 q = vec2(p.x, -p.y) * (PH_V / zv);
        float lod = log2(max(pix * t * PH_S * 512.0 / R, 1.0));
        // сбоку цвет столбика вытянулся бы в полосы: путаем его вихрем вдоль глубины.
        // С линии съёмки вихря нет, вид точный
        if (side > 0.0) {
            vec3 wq = p * 5.0 + B.x;
            q += side * 0.06 * vec2(SkyFbmN(wq, 3), SkyFbmN(wq + 7.3, 3));
            lod += side * 2.5;   // сбоку мелкий узор снимка не виден: форму даёт сам объём
        }
        vec2 uv = q * PH_S;
        if (max(abs(uv.x), abs(uv.y)) >= 1.0) continue;
        float prof;
        if (disk) {
            float h = dot(q, A.xy);
            float th = A.z + 0.14 * exp(-VSq(length(q) / 0.12));
            float x = (p.z - h) / th;
            if (abs(x) > 3.0) continue;
            prof = exp(-x * x) / (th * 1.7724539);
        } else {
            prof = PhotoShape(uv, p.z, A.x);
            if (prof < 1e-4) continue;
        }
        // по лучу из точки съёмки путь через столбик длиннее в 1/cos раз
        prof *= zv / length(vec3(p.xy, zv));
        vec3 c0 = PhotoTex(uv, layer, lod);
        Eo += PhotoColumn(c0, B.w) * prof * dsl;
        // фон за плотным газом гаснет; свой свет не гасим - снимок уже итог
        To *= exp(-vec3(1.2) * smoothstep(0.01, 0.15, dot(c0, vec3(0.3, 0.55, 0.15))) * prof * dsl);
    }
}

// Луч из O в направлении d через все объекты: E - свет, T - пропускание
void DeepSky(vec3 O, vec3 d, float pix, float jit, out vec3 E, out vec3 T) {
    E = vec3(0.0);
    T = vec3(1.0);
    for (int i = 0; i < 32; i++) {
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
        // у плоской галактики идём только через слой у диска и балдж
        float ta = t0, tb = t1;
        if (type == VT_SPIRAL) {
            float H = 0.07;
            float s0 = lo.z + ld.z * t0;
            if (abs(ld.z) > 1e-6) {
                float u0 = (-H - lo.z) / ld.z, u1 = (H - lo.z) / ld.z;
                float sa = max(min(u0, u1), t0), sb = min(max(u0, u1), t1);
                // балдж - шар радиуса 0.3
                float bb = dot(lo, ld), bc = dot(lo, lo) - 0.09, bd = bb * bb - bc * dot(ld, ld);
                float ba = 1e9, bz = -1e9;
                if (bd > 0.0) { float sb2 = sqrt(bd); ba = (-bb - sb2) / dot(ld, ld); bz = (-bb + sb2) / dot(ld, ld); }
                ta = min(sa < sb ? sa : 1e9, ba);
                tb = max(sa < sb ? sb : -1e9, bz);
                ta = max(ta, t0); tb = min(tb, t1);
            } else if (abs(s0) > H) continue;
            if (tb <= ta) continue;
        }
        int N = type == VT_HII ? 72 : 48;
        float dt = (tb - ta) / float(N);
        float dsl = dt / R;                            // длина шага в своих единицах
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
            float fade = smoothstep(1.0, 0.85, length(p));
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
