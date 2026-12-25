
#define iHistoryTex iChannel3
#define textureQueryLod(s, d) vec2(0.0)
#define iFovRadians  (g_fovDeg * 0.01745329) 
#define iDEBUG                  0      
#define iPrepass                0      
#define iWhitehole              0      
#define iInWhichUniverse        0      
#define iGrid                   0      
#define iEnableHeatHaze         1      
#define iEnableShadowCulling    0      
#define iObserverMode           0      
#define iPolarization           0      
#define iQuality                1.0    
#define VOLUME_STEP_SCALE (1.8 / sqrt(max(iQuality, 0.1)))
#define CONST_M (0.5 * iBhSize)

#define iBlackHoleTime          (2.0 * g_diskPhase)
#define iBlackHoleMassSol       (1e7)     
#ifndef iSpin
#define iSpin                   0.997114514      
#endif
#ifndef iQ
#define iQ                      0.0       
#endif

#define iMu                     1.0       
#ifndef iAccretionRate
#define iAccretionRate          (5e-4)    
#endif

#define iBackShiftMax           2.0       
#define iInterRadiusRs          (2.0 * iBhSize) 
#ifndef iOuterRadiusRs
#define iOuterRadiusRs          20.0      
#endif
#define iThinRs                 (0.75 * g_diskThick)
#define iHopper                 0.24      
#ifndef iBrightmut
#define iBrightmut              1.0       
#endif
#ifndef iDarkmut
#define iDarkmut                0.5       
#endif
#ifndef iReddening
#define iReddening              0.3       
#endif
#ifndef iSaturation
#define iSaturation             0.5       
#endif
#define iBlackbodyIntensityExponent 0.5   
#define iRedShiftColorExponent      3.0   
#define iRedShiftIntensityExponent  4.0   

#define iPolarizationAngle      0.0       
#define iHeatHaze               1.0       
#define iBackgroundBrightmut    1.0       

#define iPhotonRingBoost             7.0  
#define iPhotonRingColorTempBoost    2.0  
#define iBoostRot                    0.75 

#define iJetRedShiftIntensityExponent 2.0 
#ifndef iJetBrightmut
#define iJetBrightmut           1.0       
#endif
#define iJetSaturation          0.0       
#define iJetShiftMax            3.0       

#define iBlendWeight            0.5       
#define iCameraVelocity         vec3(0.0) 

#define HAZE_STRENGTH           0.3     
#define HAZE_SCALE              5.2     
#define HAZE_DENSITY_THRESHOLD  0.1     
#define HAZE_LAYER_THICKNESS    0.8     
#define HAZE_RADIAL_EXPAND      0.8     
#define HAZE_ROT_SPEED          0.1     
#define HAZE_FLOW_SPEED         0.15    
#define HAZE_PROBE_STEPS        12      
#define HAZE_STEP_SIZE          0.06    
#define HAZE_DEBUG_MASK         0       
#define HAZE_DEBUG_VECTOR       0       
#define HAZE_DISK_DENSITY_REF   (iBrightmut * 30.0) 
#define HAZE_JET_DENSITY_REF    (iJetBrightmut * 1.0) 
#define SHADOW_SIZE_MULTIPLIER  0.995   

vec3 FragUvToDir(vec2 FragUv, float Fov, vec2 NdcResolution) {
    return normalize(vec3(Fov * (2.0 * FragUv.x - 1.0),
                          Fov * (2.0 * FragUv.y - 1.0) * NdcResolution.y / NdcResolution.x,
                          -1.0));
}

const float kPi          = 3.1415926535897932384626433832795;
const float k2Pi         = 6.283185307179586476925286766559;
const float EPSILON      = 1e-6;





float det3(vec3 a, vec3 b, vec3 c) {
    return dot(a, cross(b, c));
}
float RandomStep(vec2 Input, float Seed) {
    return fract(sin(dot(Input + fract(11.4514 * sin(Seed)), vec2(12.9898, 78.233))) * 43758.5453);
}
float CubicInterpolate(float x) {
    return 3.0 * pow(x, 2.0) - 2.0 * pow(x, 3.0);
}
// Шум значений с кубической интерполяцией. Раньше каждая выборка считала 8 хешей
// через sin; теперь значения в узлах лежат в 3D-текстуре 128^3 (Renderer::Init),
// а кубическая интерполяция делается сдвигом координаты перед линейной выборкой -
// результат тот же, но это одна выборка текстуры вместо восьми хешей.
float PerlinNoise(vec3 Position) {
    vec3 PosInt = floor(Position);      // текстура сама повторяется по кругу (GL_REPEAT)
    vec3 f = fract(Position);
    f = f * f * (3.0 - 2.0 * f);
    return textureLod(g_noise3D, (PosInt + f + 0.5) / 128.0, 0.0).r;
}
float SoftSaturate(float x) { return 1.0 - 1.0 / (max(x, 0.0) + 1.0); }
float PerlinNoise1D(float Position) {
    float PosInt   = floor(Position); float PosFloat = fract(Position);
    float v0 = 2.0 * fract(sin(PosInt * 12.9898) * 43758.5453) - 1.0;
    float v1 = 2.0 * fract(sin((PosInt + 1.0) * 12.9898) * 43758.5453) - 1.0;
    return v1 * CubicInterpolate(PosFloat) + v0 * CubicInterpolate(1.0 - PosFloat);
}
float GenerateAccretionDiskNoise(vec3 Position, float NoiseStartLevel, float NoiseEndLevel, float ContrastLevel) {
    float NoiseAccumulator = 10.0;
    int iStart = int(floor(NoiseStartLevel)); int iEnd = int(ceil(NoiseEndLevel));
    int maxIterations = iEnd - iStart;
    for (int delta = 0; delta < maxIterations; delta++) {
        int i = iStart + delta; float iFloat = float(i);
        float w = max(0.0, min(NoiseEndLevel, iFloat + 1.0) - max(NoiseStartLevel, iFloat));
        if (w <= 0.0) continue;
        float NoiseFrequency = pow(3.0, iFloat);
        float noise = PerlinNoise(NoiseFrequency * Position);
        NoiseAccumulator *= (1.0 + 0.1 * noise * w);
    }
    return log(1.0 + pow(0.1 * NoiseAccumulator, ContrastLevel));
}
float Vec2ToTheta(vec2 v1, vec2 v2) {
    float VecDot = dot(v1, v2); float VecCross = v1.x * v2.y - v1.y * v2.x;
    float Angle = asin(0.999999 * VecCross / (length(v1) * length(v2)));
    float Dx = step(0.0, VecDot); float Cx = step(0.0, VecCross);
    return mix(mix(-kPi - Angle, kPi - Angle, Cx), Angle, Dx);
}
float Shape(float x, float Alpha, float Beta) {
    float k = pow(Alpha + Beta, Alpha + Beta) / (pow(Alpha, Alpha) * pow(Beta, Beta));
    return k * pow(x, Alpha) * pow(1.0 - x, Beta);
}

// Поворот точки в плоскости диска против часовой стрелки (x -> z).
vec2 RotateXZ(vec2 p, float ang) {
    float c = cos(ang), s = sin(ang);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}

// Длина цикла смены слоёв (в единицах времени диска). Чем больше, тем дольше живёт
// один и тот же рисунок, но тем сильнее его успевает закрутить сдвиг по радиусу.
#define DISK_ROT_CYCLE   18.0
// Медленный снос вещества к центру (настоящая аккреция идёт в сотни раз медленнее вращения).
#define DISK_INFLOW      0.035

float DiskNoiseLayer(vec2 xz, float PosR, float PosY, float SpiralTheta, float RadShift,
                     float OuterRadius, float NoiseLevel, float Levelmut, float Conmut) {
    float th = Vec2ToTheta(xz.yx, vec2(cos(-SpiralTheta), sin(-SpiralTheta)));
    float ang = 0.02 * pow(OuterRadius, 0.7);
    vec3 c = vec3(0.1 * (PosR + RadShift), 0.1 * PosY, ang * th);
    float n = GenerateAccretionDiskNoise(c, NoiseLevel + 2.0 - Levelmut, NoiseLevel + 4.0 - Levelmut, 80.0 - Conmut);
    if (th + kPi < 0.1 * kPi) {
        // шов на -pi: подмешиваем значение с другой стороны, чтобы не было разреза
        float w = (th + kPi) / (0.1 * kPi);
        c.z = ang * (th + 2.0 * kPi);
        n = n * w + (1.0 - w) * GenerateAccretionDiskNoise(c, NoiseLevel + 2.0 - Levelmut, NoiseLevel + 4.0 - Levelmut, 80.0 - Conmut);
    }
    return n;
}

float DiskRotatingNoise(vec2 xz, float PosR, float PosY, float SpiralTheta, float Omega, float T,
                        float OuterRadius, float NoiseLevel, float Levelmut, float Conmut) {
    float cyc = T / DISK_ROT_CYCLE;
    float result = 0.0;
    float wsum = 0.0;
    // Большую часть цикла виден один слой, оба считаются только во время смены
    // (около трети времени) - так дешевле, чем всё время смешивать два.
    float w0 = 1.0 - smoothstep(0.32, 0.5, abs(fract(cyc) - 0.5));
    for (int k = 0; k < 2; k++) {
        float shifted = cyc + 0.5 * float(k);
        float ph = fract(shifted);
        float w = (k == 0) ? w0 : 1.0 - w0;
        if (w < 0.001) continue;
        float tk = (ph - 0.5) * DISK_ROT_CYCLE;
        // свой рисунок на каждый цикл, номер цикла держим маленьким ради точности шума
        float seed = mod(floor(shifted) * 17.0 + float(k) * 41.0, 223.0);
        // вещество идёт по часовой в плоскости xz, поэтому возвращаем точку назад на +Omega*t
        vec2 q = RotateXZ(xz, Omega * tk);
        float n = DiskNoiseLayer(q, PosR, PosY, SpiralTheta, DISK_INFLOW * tk + seed, OuterRadius, NoiseLevel, Levelmut, Conmut);
        result += w * n;
        wsum += w;
    }
    return result / max(wsum, 1e-4);
}




vec3 KelvinToRgb(float Kelvin) {
    if (Kelvin < 400.01) return vec3(0.0);
    float Teff = (Kelvin - 6500.0) / (6500.0 * Kelvin * 2.2);
    vec3 RgbColor = vec3(exp(2.05539304e4 * Teff), exp(2.63463675e4 * Teff), exp(3.30145739e4 * Teff));
    float BrightnessScale = 1.0 / max(max(1.5 * RgbColor.r, RgbColor.g), RgbColor.b);
    if (Kelvin < 1000.0) BrightnessScale *= (Kelvin - 400.0) / 600.0;
    return RgbColor * BrightnessScale;
}

vec3 WavelengthToRgb(float wavelength) {
    vec3 color = vec3(0.0);
    if (wavelength <= 380.0 ) { color.r = 1.0; color.g = 0.0; color.b = 1.0; } 
    else if (wavelength < 440.0) { color.r = -(wavelength - 440.0) / 60.0; color.g = 0.0; color.b = 1.0; } 
    else if (wavelength < 490.0) { color.r = 0.0; color.g = (wavelength - 440.0) / 50.0; color.b = 1.0; } 
    else if (wavelength < 510.0) { color.r = 0.0; color.g = 1.0; color.b = -(wavelength - 510.0) / 20.0; } 
    else if (wavelength < 580.0) { color.r = (wavelength - 510.0) / 70.0; color.g = 1.0; color.b = 0.0; } 
    else if (wavelength < 645.0) { color.r = 1.0; color.g = -(wavelength - 645.0) / 65.0; color.b = 0.0; } 
    else { color.r = 1.0; color.g = 0.0; color.b = 0.0; }
    
    float factor = 0.3;
    if (wavelength >= 380.0 && wavelength < 420.0) factor = 0.3 + 0.7 * (wavelength - 380.0) / 40.0;
    else if (wavelength >= 420.0 && wavelength < 645.0) factor = 1.0;
    else if (wavelength >= 645.0 && wavelength <= 750.0) factor = 0.3 + 0.7 * (750.0 - wavelength) / 105.0;
    return color * factor / pow(color.r * color.r + 2.25 * color.g * color.g + 0.36 * color.b * color.b, 0.5) * (0.1 * (color.r + color.g + color.b) + 0.9);
}

// Гравитационная волна от двойной меняет видимое направление на далёкие звёзды
// (астрометрический эффект плоской волны, Book & Flanagan 2011):
//   dn = (n + p) / (2 (1 + p.n)) * h(n, n) - h(n) / 2,
// p - направление распространения волны (от источника к камере), n - направление на звезду.
// h+ и hx для круговой орбиты с осью y, с запаздыванием на путь до камеры.
vec3 GwDeflect(vec3 n, vec3 camPos) {
    float R = max(length(camPos), 4.0);
    vec3 p = camPos / R;
    float cosI = p.y;
    vec3 ex = cross(vec3(0.0, 1.0, 0.0), p);
    ex = (length(ex) < 1e-3) ? vec3(1.0, 0.0, 0.0) : normalize(ex);
    vec3 ey = cross(p, ex);
    float phiObs = atan(p.z, p.x);
    float ph = g_gwPhase - g_gwOmega * R + 2.0 * phiObs;
    float A = g_gwAmpR / R;
    float hp = A * 0.5 * (1.0 + cosI * cosI) * cos(ph);
    float hx = A * cosI * sin(ph);
    float a = dot(ex, n), b = dot(ey, n);
    float hnn = hp * (a * a - b * b) + 2.0 * hx * a * b;
    vec3 hn = hp * (a * ex - b * ey) + hx * (b * ex + a * ey);
    vec3 dn = (n + p) / (2.0 * max(1.0 + dot(p, n), 0.05)) * hnn - 0.5 * hn;
    return normalize(n + dn);
}

// То же для пары тел (Gw.h): источник в c, ось орбиты ax, фаза ph0 = 2 * угол орбиты
// в базисе (e1, e2 = ax x e1).
void GwBasis(vec3 n, out vec3 e1, out vec3 e2) {
    vec3 t = abs(n.z) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
    e1 = normalize(t - dot(t, n) * n);
    e2 = cross(n, e1);
}
vec3 GwDeflectSrc(vec3 n, vec3 camPos, vec3 c, vec3 ax, float A0, float ph0, float om, float M) {
    vec3 d = camPos - c;
    float R = max(length(d), 4.0 * M);
    vec3 p = d / max(length(d), 1e-6);
    vec3 e1, e2; GwBasis(ax, e1, e2);
    float cosI = dot(p, ax);
    float phiObs = atan(dot(p, e2), dot(p, e1));
    float ph = ph0 - om * R - 2.0 * phiObs;
    float A = A0 / R;
    float hp = A * 0.5 * (1.0 + cosI * cosI) * cos(ph);
    float hx = A * cosI * sin(ph);
    vec3 ex = cross(ax, p);
    ex = length(ex) < 1e-3 ? e1 : normalize(ex);
    vec3 ey = cross(p, ex);
    float a = dot(ex, n), b = dot(ey, n);
    float hnn = hp * (a * a - b * b) + 2.0 * hx * a * b;
    vec3 hn = hp * (a * ex - b * ey) + hx * (b * ex + a * ey);
    vec3 dn = (n + p) / (2.0 * max(1.0 + dot(p, n), 0.05)) * hnn - 0.5 * hn;
    return normalize(n + dn);
}

// Высота гравволны на листе кривизны в точке pw (оси мира): h+ с запаздыванием -
// узор расходится спиралью. g_gw2C.z - усиление для глаза.
float GwSheetOne(vec3 pw, vec3 c, vec3 ax, float A, float ph0, float om, float M) {
    vec3 d = pw - c;
    float R = length(d);
    vec3 e1, e2; GwBasis(ax, e1, e2);
    float ci = dot(d, ax) / max(R, 1e-6);
    float phi = atan(dot(d, e2), dot(d, e1));
    float ph = ph0 - om * R - 2.0 * phi;
    float near_ = 1.0 - exp(-R * om);
    return A * 0.5 * (1.0 + ci * ci) * cos(ph) / max(R, 4.0 * M) * near_;
}
// История волны пары тел: отсчёт k - k единиц времени назад (= k единиц пути света).
float GwHA(int k) { return g_gwHA[k >> 2][k & 3]; }
float GwHP(int k) { return g_gwHP[k >> 2][k & 3]; }
void GwHist(float R, out float A, out float P) {
    float u = max(R, 0.0);
    int k = int(u);
    if (k >= 255) { A = GwHA(255); P = GwHP(255); return; }
    float f = u - float(k);
    A = mix(GwHA(k), GwHA(k + 1), f);
    P = mix(GwHP(k), GwHP(k + 1), f);
}
// Пара тел на листе: с запаздыванием, из истории.
float GwSheetHist(vec3 pw) {
    vec3 d = pw - g_gw2A.xyz;
    float R = length(d);
    float A, P; GwHist(R, A, P);
    vec3 ax = g_gw2B.xyz;
    vec3 e1, e2; GwBasis(ax, e1, e2);
    float ci = dot(d, ax) / max(R, 1e-6);
    float phi = atan(dot(d, e2), dot(d, e1));
    float M = g_gw2C.y;
    // 1/R, но не ближе ~12M: там ближняя зона, волны ещё нет (иначе центр пересвечен)
    return A * g_gw2A.w * 0.5 * (1.0 + ci * ci) * cos(P - 2.0 * phi) / max(R, 12.0 * M) * (1.0 - exp(-R / (6.0 * M)));
}

float GwSheet(vec3 pw) {
    if (g_gw2C.z <= 0.0) return 0.0;
    float h = 0.0;
    if (g_gwAmpR > 0.0) h += GwSheetOne(pw, vec3(0.0), vec3(0.0, -1.0, 0.0), g_gwAmpR, g_gw2C.w, g_gwOmega, CONST_M);
    if (g_gw2A.w > 0.0) h += GwSheetHist(pw);
    return h * g_gw2C.z;
}

// Небо NASA (Deep Star Maps 2020, равнопромежуточная проекция).
vec2 SkyUv(vec3 d) {
    d = g_skyRot * normalize(d);
    return vec2(0.5 + atan(d.z, d.x) / k2Pi, acos(clamp(d.y, -1.0, 1.0)) / kPi);
}

// Доплер и гравитационный сдвиг для цвета фона - тот же, что был у процедурного неба.
vec4 ShiftBackground(vec3 c, float Shift) {
    vec3 Rcolor = c.r * 1.0 * WavelengthToRgb(max(453.0, 645.0 / Shift));
    vec3 Gcolor = c.g * 1.5 * WavelengthToRgb(max(416.0, 510.0 / Shift));
    vec3 Bcolor = c.b * 0.6 * WavelengthToRgb(max(380.0, 440.0 / Shift));
    vec3 Scolor = Rcolor + Gcolor + Bcolor;
    float OStrength = 0.3 * c.r + 0.6 * c.g + 0.1 * c.b;
    float RStrength = 0.3 * Scolor.r + 0.6 * Scolor.g + 0.1 * Scolor.b;
    Scolor *= OStrength / max(RStrength, 0.001);
    return iBackgroundBrightmut * vec4(Scolor, 1.0) * pow(Shift, 4.0);
}

vec3 InvTone(vec3 y);
//@include Tone.glsl
// Свет звёзд неба копится отдельно: он идёт в слой компактных источников
vec3 gSkyStars = vec3(0.0);
float gBeamLight = 0.0;
float gVolSeen = 0.0;      // сколько туманности на луче
float gSpinBeam = 0.0;       // рядом крутится луч пульсара: старые кадры дают веер, их почти не берём
vec4 SampleSkyTexture(vec3 Dir, float Shift, vec2 uv, vec2 dx, vec2 dy) {
    if (g_showBackground == 0) return vec4(0.0);
    if (g_cmb == 1) {
        // карта температуры: на экране те же цвета, что в палитре, яркость неба её не меняет
        vec3 t = pow(textureGrad(g_sky, uv, dx, dy).rgb, vec3(1.0 / 2.2)) * 0.62;
        return ShiftBackground(InvTone(t), Shift);
    }
    // звёзды на карте - один-два текселя: билинейно они выходят крестиками. Сплайн
    // третьей степени (4 выборки) делает из них круглые точки, яркость потом возвращаем
    vec2 D = vec2(textureSize(g_sky, 0)), st = uv * D - 0.5, i = floor(st), f = st - i, q = 1.0 - f;
    vec2 w0 = q * q * q / 6.0, w1 = 2.0 / 3.0 - 0.5 * f * f * (2.0 - f), w3 = f * f * f / 6.0;
    vec2 g0 = w0 + w1, g1 = 1.0 - g0, a = (i - 0.5 + w1 / g0) / D, e = (i + 1.5 + w3 / g1) / D;
    vec3 t = vec3(0.0);
    for (int k = 0; k < 4; k++) {
        vec2 h = vec2(k & 1, k >> 1), w = mix(g0, g1, h);
        t += w.x * w.y * textureGrad(g_sky, mix(a, e, h), dx, dy).rgb;
    }
    t += 0.9 * max(t - textureGrad(g_sky, uv, dx * 12.0, dy * 12.0).rgb, 0.0);
    // чуть поднимаем слабый диффузный свет Млечного Пути, яркие звёзды почти не меняются
    vec3 c = pow(t, vec3(0.85)) * g_skyExposure;
    return ShiftBackground(c, Shift);
}

// ---------------------------------------------------------------------------
// Процедурное небо: звёзды трёх слоёв, полоса галактики с пылью, слабые туманности.
// variant = 0 - наша вселенная, 1 - вселенная r < 0 (своя галактика, другой цвет).
// ---------------------------------------------------------------------------
vec3 Hash33(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}

// Шум для неба: значения PerlinNoise лежат в -1..1. Между октавами поворачиваем
// координаты, иначе на высоких частотах видна сетка текстуры 128^3.
const mat3 kSkyRot = mat3(0.00, 0.80, 0.60, -0.80, 0.36, -0.48, -0.60, -0.48, 0.64);
float SkyFbmN(vec3 p, int oct) {
    float a = 0.5, f = 0.0;
    for (int i = 0; i < oct; i++) { if (g_turbo == 1 && i > 2) break; f += a * PerlinNoise(p); p = kSkyRot * p * 2.03 + vec3(17.1, 3.7, 9.2); a *= 0.5; }
    return f;
}
// гребни: тонкие волокна пыли и газа
float SkyRidge(vec3 p, int oct) {
    float a = 0.5, f = 0.0;
    for (int i = 0; i < oct; i++) { if (g_turbo == 1 && i > 2) break; float n = 1.0 - abs(PerlinNoise(p)); f += a * n * n; p = kSkyRot * p * 2.03 + vec3(5.3, 11.9, 1.4); a *= 0.5; }
    return f;
}

// Цвет звезды. Глазом звёзды почти белые, поэтому цвет чёрного тела наполовину
// разбавлен. Классы как у звёзд, видимых на небе: много F-G-K, немного горячих
// голубых и красных гигантов.
vec3 SkyStarColor(float h, float k) {
    float T;
    if (h < 0.15)      T = mix(10000.0, 26000.0, k);
    else if (h < 0.26) T = mix(7000.0, 10000.0, k);
    else if (h < 0.42) T = mix(5300.0, 7000.0, k);
    else if (h < 0.85) T = mix(3900.0, 5300.0, k);
    else               T = mix(3000.0, 4000.0, k);
    vec3 c = KelvinToRgb(T);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return mix(vec3(l), c, 0.85) / max(l, 1e-3);
}

// Слой звёзд: ячейки сетки вокруг направления, в ячейке не больше одной звезды.
// Поток по закону N(>F) ~ F^-1.5 (звёзды равномерно в пространстве): тусклых много,
// ярких единицы. Звезда - точка размером с пиксель (как на фото, при любом
// увеличении), яркие чуть крупнее и с ореолом.
vec3 SkyStars(vec3 d, float scale, float density, float fmin, float fcap, float seed, float pix) {
    vec3 p = d * scale;
    vec3 cell = floor(p);
    vec3 col = vec3(0.0);
    for (int i = 0; i < 27; i++) {
        vec3 c = cell + vec3(float(i % 3), float((i / 3) % 3), float(i / 9)) - 1.0;
        vec3 h = Hash33(c + seed);
        if (h.x > 1.6 * density) continue;      // часть звёзд отсекает следующая строка
        if (abs(length(c + h) - scale) > 0.6) continue;      // дальше соседних ячеек не ищем: такую звезду срезало бы по границе
        vec3 sp = normalize(c + h);
        vec3 dv = d - sp;
        float a2 = dot(dv, dv);
        if (a2 > 1000.0 * pix * pix + 0.0004) continue;
        vec3 h2 = Hash33(c * 1.7 + seed + 11.0);
        float F = min(fmin * pow(max(h2.y, 1e-4), -0.6667), fcap);
        float s = pix * (1.0 + 0.16 * log2(1.0 + F / fmin) * step(0.3, fmin));      // уже пикселя звезда выходит плюсиком, а не точкой
        float core = exp(-a2 / (2.0 * s * s));
        float ha = sqrt(a2) / pix, halo = F * smoothstep(0.35, 3.0, F) * smoothstep(31.0, 8.0, ha) * (0.050 * exp(-ha / 3.0) + 0.030 * exp(-ha / 9.0));
        vec3 sc = SkyStarColor(h.z, h2.x); sc = pow(max(sc, 0.0), vec3(1.45));
        col += mix(sc, vec3(max(sc.r, max(sc.g, sc.b))), 0.35 * smoothstep(0.6, 4.0, F)) * 0.80 * F * core + sc * halo;
    }
    return col;
}

// Далёкие галактики: мелкие пятнышки разной формы, видны вблизи и при узком обзоре.
vec3 SkyGalaxies(vec3 d, float pix) {
    vec3 p = d * 55.0;
    vec3 cell = floor(p);
    vec3 col = vec3(0.0);
    for (int i = 0; i < 27; i++) {
        vec3 c = cell + vec3(float(i % 3), float((i / 3) % 3), float(i / 9)) - 1.0;
        vec3 h = Hash33(c + 71.0);
        if (h.x > 0.045) continue;
        vec3 g = normalize(c + h);
        vec3 h2 = Hash33(c * 2.3 + 5.0);
        vec3 e1 = normalize(cross(g, normalize(h2 - 0.5 + vec3(0.0, 1e-3, 0.0))));
        vec3 e2 = cross(g, e1);
        float R = mix(0.0015, 0.006, h2.x * h2.x);
        vec2 uv = vec2(dot(d - g, e1), dot(d - g, e2)) / R;
        uv.y /= mix(0.25, 1.0, h2.y);                           // наклон диска
        float r = length(uv);
        if (r > 6.0) continue;
        float spiral = 0.75 + 0.25 * sin(2.0 * atan(uv.y, uv.x) + 5.0 * log(r + 0.05) + h.z * 6.28);
        float b = exp(-r * 3.0) * 1.6 + exp(-r * 1.3) * 0.35 * mix(1.0, spiral, step(0.4, h.z));
        vec3 tint = mix(vec3(1.0, 0.86, 0.7), vec3(0.85, 0.9, 1.0), smoothstep(0.3, 1.2, r) * step(0.4, h.z));
        col += tint * b * 0.035 * smoothstep(1.5, 4.0, R / pix);
    }
    return col;
}

// Большая спиральная галактика по соседству (как M31) и её спутники.
vec3 SkyNeighbourGalaxy(vec3 d, vec3 g, vec3 up, float incl, vec3 warm, vec3 cool) {
    vec3 e1 = normalize(cross(g, up));
    vec3 e2 = cross(e1, g);
    vec3 dv = d - g;
    if (dot(dv, dv) > 0.09) return vec3(0.0);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / 0.06;
    vec2 disk = vec2(uv.x, uv.y / incl);
    float r = length(disk);
    float th = atan(disk.y, disk.x);
    float arms = 0.5 + 0.5 * sin(2.0 * th - 4.2 * log(r + 0.03));
    arms = pow(arms, 2.0);
    float clump = 0.7 + 0.6 * SkyFbmN(vec3(disk * 9.0, 3.1), 3);
    float core = exp(-r * 9.0);
    float diskL = exp(-r * 2.6) * (0.35 + 0.9 * arms * clump);
    // пылевые рукава видны на ближней к нам стороне диска
    float lane = smoothstep(0.0, 0.25, uv.y) * (1.0 - arms) * exp(-r * 1.5) * smoothstep(0.08, 0.3, r);
    vec3 c = warm * core * 2.2 + mix(warm, cool, smoothstep(0.15, 0.7, r)) * diskL * 1.1;
    c *= 1.0 - 0.6 * lane;
    // HII-области на рукавах
    c += vec3(1.0, 0.35, 0.45) * pow(arms, 3.0) * smoothstep(0.3, 0.8, clump - 0.5) * exp(-r * 2.0) * 0.25;
    // два спутника-эллиптики
    c += warm * 0.35 * exp(-length(uv - vec2(0.55, -0.25)) * 26.0);
    c += warm * 0.25 * exp(-length((uv - vec2(-0.2, 0.9)) * vec2(1.0, 1.7)) * 14.0);
    return c * 0.12 * smoothstep(1.7, 1.0, r);
}

// Неправильная карликовая галактика (как Магеллановы облака): клочья звёзд и газа.
vec3 SkyDwarf(vec3 d, vec3 g, float size, float seed) {
    vec3 dv = d - g;
    float r = length(dv) / size;
    if (r > 2.5) return vec3(0.0);
    vec3 q = dv / size * 1.6 + seed;
    float n = SkyFbmN(q * 2.0, 5);
    float bar = exp(-pow(length((dv / size).xz * vec2(1.0, 2.6)), 2.0) * 2.0);
    float m = exp(-r * r * 1.4) * (0.6 + 0.9 * n) + 0.6 * bar;
    vec3 c = vec3(0.88, 0.9, 1.0) * max(m, 0.0) * 0.03;
    c += vec3(1.0, 0.3, 0.4) * smoothstep(0.25, 0.55, SkyFbmN(q * 4.0 + 9.0, 4)) * exp(-r * r) * 0.05;
    return c;
}

// Большая туманность на небе: объём (шар радиуса 1 в своих осях), просвеченный лучом
// взгляда. Газ светится (внутри - кислород, сине-зелёный; снаружи - водород и азот,
// красно-рыжий), пыль в нём поглощает. Форма - оболочка с рваным краем: радиус
// искажён шумом, по ней волокна; внутри - клочья. Как планетарные туманности и
// остатки вспышек, только крупно.
//   c - направление на центр, R - угловой радиус, up - поворот, seed - форма,
//   inner/outer - цвета, shellR/shellW - где оболочка, fillK - насколько полна середина,
//   dust - сколько пыли, star - яркость звезды в центре.
struct Nebula { vec3 c; float R; vec3 up; float seed; vec3 inner; float shellR; vec3 outer; float shellW; float fillK; float dust; float star; float bright; };

float NebDensity(Nebula nb, vec3 p, out float rr, out float dustD) {
    vec3 q = p * 1.25 + nb.seed;
    vec3 w = vec3(SkyFbmN(q, 3), SkyFbmN(q + 4.1, 3), SkyFbmN(q + 8.3, 3));
    // Форма у каждой своя: вытянутая, сплюснутая или двухлопастная (как «песочные
    // часы» у планетарных туманностей - газ уходит вдоль оси, а у экватора тор).
    // Круглые одинаковые шары с звездой ровно в центре выдают генератор.
    float fa = fract(nb.seed * 0.618), fb = fract(nb.seed * 0.377);
    vec3 ps = p * vec3(1.0, mix(0.55, 1.25, fa), mix(0.8, 1.3, fb));
    float bip = step(0.55, fract(nb.seed * 0.913));
    // две лопасти: по оси y радиус больше, у экватора - перетяжка
    float yy = ps.y / max(length(ps), 1e-3);
    ps *= mix(1.0, 0.75 + 0.75 * (1.0 - yy * yy), bip);
    rr = length(ps + 0.55 * w);
    float shell = exp(-pow((rr - nb.shellR) / nb.shellW, 2.0));
    float fill = exp(-rr * rr * nb.fillK);
    float turb = SkyFbmN(q * 3.2 + 1.6 * w, 5);
    float fil = SkyRidge(q * 4.6 + 2.2 * w, 5);
    // газ клочьями: где шум мал - пусто, видны звёзды сквозь
    float d = (shell + 0.45 * fill) * smoothstep(-0.25, 0.55, turb) * (0.15 + 2.2 * pow(fil, 3.0));
    d *= smoothstep(1.0, 0.6, rr);
    // пыль - тёмные прожилки и облака, гуще у оболочки
    float dn = SkyFbmN(q * 2.1 + 11.0 + 0.8 * w, 4);
    dustD = nb.dust * smoothstep(0.05, 0.45, dn) * (shell + 0.4 * fill) * (0.6 + 1.6 * pow(SkyRidge(q * 5.0 + 3.0, 3), 3.0));
    return d;
}

vec3 SkyNebula(vec3 d, Nebula nb, float pix) {
    vec3 dv = d - nb.c;
    float a2 = dot(dv, dv);
    if (a2 > nb.R * nb.R * 1.1) return vec3(0.0);
    vec3 e1 = normalize(cross(nb.c, nb.up));
    vec3 e2 = cross(e1, nb.c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / nb.R;
    float r2 = dot(uv, uv);
    if (r2 >= 1.0) return vec3(0.0);
    float hz = sqrt(1.0 - r2);
    // луч взгляда через шар: от дальней стороны к ближней, свет копится с поглощением
    const int N = 20;
    float ds = 2.0 * hz / float(N);
    float jit = fract(sin(dot(uv, vec2(12.9898, 78.233))) * 43758.5453);
    vec3 col = vec3(0.0);
    float T = 1.0;
    for (int i = 0; i < N; i++) {
        float z = hz - (float(i) + jit) * ds;
        vec3 p = vec3(uv, z);
        float rr, dust;
        float dens = NebDensity(nb, p, rr, dust);
        // цвет: от внутреннего к внешнему по радиусу, с разводами
        float cm = smoothstep(nb.shellR - 1.2 * nb.shellW, nb.shellR + 0.3 * nb.shellW, rr + 0.18 * SkyFbmN(p * 3.0 + nb.seed + 20.0, 3));
        vec3 c = mix(nb.inner, nb.outer, cm);
        // свет звезды в центре подсвечивает ближние к ней слои
        c *= 1.0 + nb.star * 0.8 * exp(-rr * rr * 6.0);
        col += T * c * dens * ds;
        T *= exp(-dust * ds * 3.0);
    }
    col *= nb.bright * 1.1;
    // мягкий потолок, чтобы середина не выгорала в белое пятно
    col = (1.0 - exp(-col * 2.5)) / 2.5;
    // звезда в центре: точка с ореолом
    float rs = sqrt(a2);
    col += vec3(1.0, 0.95, 0.9) * nb.star * (exp(-a2 / (2.0 * pix * pix * 1.4)) * 6.0 + 0.4 * exp(-rs / (nb.R * 0.06)));
    // край растворяется в небе
    return col * smoothstep(1.0, 0.7, sqrt(r2));
}

// Область звездообразования (как Орёл, Киль, Конская голова): светится газ, а перед
// ним - тёмная пыль. Звёзды скопления выдувают в газе полость и «обгладывают» пыль:
// остаются столбы, смотрящие на скопление, а край пыли со стороны звёзд горит
// (фронт ионизации). Это видно на снимках «Хаббла» и «Уэбба», поэтому так и рисуем:
// слой свечения, слой пыли, яркий край там, где пыль кончается в сторону звёзд.
//   pal: 0 - палитра «Хаббла» (голубая полость, золотой газ, бурая пыль),
//        1 - малиновый водород с голубым центром, 2 - красное полотно с тёмным
//        облаком снизу (как Конская голова), без полости.
float HiiDust(vec2 uv, vec2 sc, float seed, int pal) {
    vec2 rel = uv - sc;
    // общий изгиб, чтобы столбы не шли ровными лучами от центра
    vec3 P = vec3(uv * 2.2, seed);
    vec2 w = vec2(SkyFbmN(P, 3), SkyFbmN(P + 6.1, 3));
    rel += 0.18 * w;
    float rs = length(rel);
    float ang = atan(rel.y, rel.x);
    // столбы: шум, растянутый вдоль направления на звёзды (по углу частый, по радиусу редкий)
    float pill = SkyFbmN(vec3(cos(ang) * 1.6, sin(ang) * 1.6, rs * 0.9) * 2.0 + seed * 1.7, 5);
    float big = SkyFbmN(vec3(uv * 1.6, seed + 11.0) + vec3(w, 0.0) * 0.6, 5);
    float fine = SkyFbmN(vec3(uv * 9.0, seed + 4.0) + vec3(w, 0.0) * 1.5, 4);
    float D;
    if (pal == 2) {
        // тёмное облако снизу с неровным краем и столб-«голова», выросший из него
        float edgeY = -0.2 + 0.12 * SkyFbmN(vec3(uv.x * 2.5, 0.0, seed), 4) + 0.05 * fine;
        D = smoothstep(edgeY + 0.04, edgeY - 0.06, uv.y);
        // голова: вытянутый наклонный эллипс (морда вниз-влево), над ним «грива»
        vec2 hp = uv - vec2(0.1, 0.06);
        float ca = cos(0.7), sa = sin(0.7);
        hp = vec2(ca * hp.x + sa * hp.y, -sa * hp.x + ca * hp.y) * vec2(0.85, 1.7);
        float head = smoothstep(0.13, 0.09, length(hp + 0.05 * vec2(fine, w.x)));
        float mane = smoothstep(0.1, 0.06, length((uv - vec2(0.17, 0.13)) * vec2(1.6, 1.0) + 0.04 * fine));
        head = max(head, mane);
        float neck = smoothstep(0.07, 0.035, abs(uv.x - 0.15 - 0.12 * uv.y + 0.03 * fine)) * smoothstep(0.08, -0.15, uv.y);
        D = max(D, max(head, neck));
        D = max(D, smoothstep(0.35, 0.6, big + 0.3 * fine) * 0.6);
    } else {
        // у звёзд пыли нет; дальше её всё больше, и раньше всего - в столбах
        // пыль только с части сторон (крупная маска), а не кольцом вокруг полости
        // Столбы - только с одной стороны от скопления (там, где осталось облако, из
        // которого оно родилось), а не лучами во все стороны.
        float a0 = seed * 2.4;
        float sector = smoothstep(0.0, 0.6, cos(ang - a0) + 0.25 * w.x);
        float th = 0.25 - 1.0 * (rs - 0.3);
        D = smoothstep(th + 0.2, th - 0.2, -(pill * 0.9 + 0.35 * big + 0.12 * fine)) * sector;
        // и отдельные облака пыли перед газом, без привязки к направлению
        D = max(D, smoothstep(0.3, 0.65, big + 0.2 * fine) * smoothstep(0.45, 0.9, rs));
    }
    return clamp(D, 0.0, 1.0);
}

vec3 SkyHII(vec3 d, vec3 c, float R, vec3 up, float seed, int pal, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > R * R * 1.1) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up));
    vec3 e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    float r = length(uv);
    if (r >= 1.0) return vec3(0.0);
    vec2 sc = pal == 2 ? vec2(0.1, 0.9) : vec2(0.18 * sin(seed), 0.12 * cos(seed * 1.3));
    vec2 rel = uv - sc;
    float rs = length(rel);
    vec2 toS = -rel / max(rs, 1e-3);
    vec3 P = vec3(uv * 3.0, seed);
    vec3 w = vec3(SkyFbmN(P, 3), SkyFbmN(P + 5.2, 3), 0.0);
    // край области рваный, не круг
    float outer = smoothstep(1.0, 0.35, r + 0.35 * SkyFbmN(P * 0.6 + 9.0, 3));
    float em = (0.35 + 0.65 * smoothstep(-0.45, 0.6, SkyFbmN(P * 1.2 + w * 0.9, 6))) * outer;
    float wisp = SkyRidge(P * 1.8 + w * 1.4, 4);
    em *= 0.7 + 0.6 * wisp * wisp;
    float cav = pal == 2 ? 0.0 : exp(-rs * rs / 0.14) * outer;
    // красное полотно: вертикальные прожилки, как у IC 434
    if (pal == 2) em *= 0.6 + 0.7 * SkyRidge(vec3(uv.x * 7.0, uv.y * 1.2, seed) + w * 0.4, 4) * smoothstep(-0.3, 0.6, uv.y + 0.3);
    float D = HiiDust(uv, sc, seed, pal) * outer;
    // фронт ионизации: пыль здесь есть, а чуть ближе к звёздам - нет
    float Dn = HiiDust(uv + toS * 0.04, sc, seed, pal) * outer;
    float rim = clamp(D - Dn, 0.0, 1.0) * (pal == 2 ? 0.5 : 1.0) * (0.6 + 0.6 * wisp);
    vec3 emC, cavC, rimC, dustC;
    // цвета - по линиям излучения: водород (H-альфа с H-бета) розово-красный, кислород
    // OIII бирюзовый - у горячих звёзд, где газ ионизован сильнее; на фронте
    // ионизации светятся азот и сера - темнее и краснее; пыль бурая
    if (pal == 0) { emC = vec3(1.0, 0.3, 0.42); cavC = vec3(0.4, 0.85, 0.82); rimC = vec3(1.0, 0.38, 0.4); dustC = vec3(0.07, 0.045, 0.03); }
    else if (pal == 1) { emC = vec3(0.95, 0.3, 0.62); cavC = vec3(0.45, 0.7, 1.0); rimC = vec3(1.0, 0.42, 0.72); dustC = vec3(0.05, 0.03, 0.07); }
    else { emC = vec3(1.0, 0.24, 0.28); cavC = vec3(0.0); rimC = vec3(1.0, 0.45, 0.4); dustC = vec3(0.03, 0.015, 0.015); }
    vec3 glow = emC * em * 0.8 + cavC * cav * 0.6 + mix(emC, cavC, 0.5) * cav * em * 0.3;
    // пыль закрывает свечение почти целиком, но сама чуть подсвечена
    vec3 col = glow * (1.0 - 0.9 * D) + dustC * D * (0.3 + 0.7 * em) + rimC * rim * 1.3;
    // отражательная туманность (голубая) у яркой звезды
    if (pal == 2) {
        vec2 rp = uv - vec2(-0.3, -0.55);
        col += vec3(0.35, 0.55, 1.0) * exp(-dot(rp, rp) / 0.02) * (0.6 + 0.4 * SkyFbmN(vec3(rp * 9.0, seed), 4)) * 0.5;
        col += vec3(0.8, 0.9, 1.0) * exp(-dot(rp, rp) * R * R / (1.4 * pix * pix)) * 8.0;
    }
    // звёзды скопления в полости
    for (int k = 0; k < 7; k++) {
        float fk = float(k);
        vec2 sp = sc + 0.16 * vec2(sin(seed * 3.1 + fk * 2.4), cos(seed * 1.7 + fk * 1.9)) * (0.3 + 0.7 * fract(fk * 0.618 + seed));
        vec2 dq = (uv - sp) * R;
        float b = 2.0 + 6.0 * fract(fk * 0.37 + seed * 0.1);
        col += vec3(0.85, 0.92, 1.0) * b * (exp(-dot(dq, dq) / (1.4 * pix * pix)) * (1.0 - D) + 0.004 * exp(-length(dq) / (3.0 * pix)));
    }
    col *= 0.24;
    return (1.0 - exp(-col * 2.0)) / 2.0;
}

// Планетарная туманность-кольцо (как M57): голубой кислород внутри, к краю жёлто-
// зелёный, по краю - рыжий и красный водород и азот; снаружи слабый рваный ореол.
vec3 SkyRingNeb(vec3 d, vec3 c, float R, vec3 up, float seed, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > R * R * 2.0) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up));
    vec3 e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    vec2 ue = uv * vec2(1.0, 1.3);
    float r = length(ue);
    if (r > 1.4) return vec3(0.0);
    float a = atan(ue.y, ue.x);
    float n = SkyFbmN(vec3(ue * 5.0, seed), 4);
    float rr = r + 0.05 * n;
    // радиальные тёмные «спицы» - узлы газа в кольце
    float spokes = 0.75 + 0.25 * SkyFbmN(vec3(cos(a) * 9.0, sin(a) * 9.0, rr * 4.0 + seed), 3);
    float inner = smoothstep(0.72, 0.15, rr) * 0.35;
    float ring = exp(-pow((rr - 0.6) / 0.15, 2.0)) * spokes;
    float halo = smoothstep(1.35, 0.8, rr) * smoothstep(0.7, 0.85, rr) * 0.12 * (0.5 + SkyRidge(vec3(ue * 7.0, seed + 2.0), 3));
    vec3 cIn = vec3(0.25, 0.5, 1.0);
    vec3 cRing = mix(mix(vec3(0.55, 0.8, 0.6), vec3(1.0, 0.8, 0.3), smoothstep(0.42, 0.56, rr)), vec3(1.0, 0.35, 0.12), smoothstep(0.6, 0.74, rr));
    vec3 col = cIn * inner + cRing * ring + vec3(0.9, 0.25, 0.2) * halo;
    // белый карлик в центре - тусклая голубая точка
    vec2 dq = uv * R;
    col += vec3(0.8, 0.88, 1.0) * 2.0 * exp(-dot(dq, dq) / (1.4 * pix * pix));
    col *= 0.25;
    return (1.0 - exp(-col * 2.0)) / 2.0;
}


// ---------- случайные туманности ----------
// Отражательная (как у Плеяд): пыль рядом с яркой голубой звездой рассеивает её свет,
// синий - сильнее (поэтому голубая); видны тонкие волокна пыли.
vec3 SkyReflection(vec3 d, vec3 c, float R, vec3 up, float seed, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > R * R) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up)), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    float r = length(uv);
    vec3 P = vec3(uv * 3.0, seed);
    vec3 w = vec3(SkyFbmN(P, 3), SkyFbmN(P + 4.0, 3), 0.0);
    // волокна вытянуты в одну сторону (поле или движение облака)
    float fil = SkyRidge(vec3(uv.x * 2.0, uv.y * 7.0, seed) + w * 0.8, 5);
    float cloud = smoothstep(-0.3, 0.5, SkyFbmN(P * 1.4 + w, 5));
    float I = cloud * (0.35 + 1.2 * fil * fil) * exp(-r * 2.6) * smoothstep(1.0, 0.6, r);
    vec3 col = vec3(0.42, 0.62, 1.0) * I * 0.5;
    // несколько ярких горячих звёзд
    for (int k = 0; k < 4; k++) {
        float fk = float(k);
        vec2 sp = 0.3 * vec2(sin(seed * 2.3 + fk * 2.1), cos(seed * 1.9 + fk * 1.3)) * fract(fk * 0.71 + seed);
        vec2 dq = (uv - sp) * R;
        col += vec3(0.78, 0.86, 1.0) * (4.0 + 6.0 * fract(fk * 0.39 + seed)) * (exp(-dot(dq, dq) / (1.4 * pix * pix)) + 0.003 * exp(-length(dq) / (4.0 * pix)));
        col += vec3(0.4, 0.6, 1.0) * 0.15 * exp(-length(uv - sp) * 7.0);
    }
    col *= 0.25;
    return (1.0 - exp(-col * 2.0)) / 2.0;
}

// Остаток сверхновой (как Вуаль, Петля Лебедя): ударная волна - тонкая рваная
// оболочка из волокон. Кислород светится у самого фронта (снаружи), водород чуть
// позади; внутри почти пусто.
vec3 SkySNR(vec3 d, vec3 c, float R, vec3 up, float seed, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > R * R * 1.3) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up)), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    vec3 P = vec3(uv * 2.5, seed);
    vec3 w = vec3(SkyFbmN(P, 4), SkyFbmN(P + 7.0, 4), 0.0);
    float r = length(uv + 0.12 * w.xy);
    float rs = 0.75 + 0.14 * SkyFbmN(vec3(normalize(uv + 1e-4) * 2.0, seed + 3.0), 3);
    // фронт сохранился не везде: часть оболочки погасла
    float alive = smoothstep(0.0, 0.45, SkyFbmN(vec3(normalize(uv + 1e-4) * 1.5, seed + 9.0), 3) + 0.08 * w.x);
    float fil = SkyRidge(P * 2.4 + w * 2.0, 5);
    fil = pow(fil, 2.5);
    float front = exp(-pow((r - rs) / 0.07, 2.0));
    float behind = exp(-pow((r - rs + 0.08) / 0.1, 2.0));
    float inner = smoothstep(rs, 0.2, r) * 0.08;
    vec3 col = (vec3(0.25, 0.85, 0.85) * front * 1.2 + vec3(1.0, 0.25, 0.32) * behind) * fil * alive * 2.5
             + vec3(1.0, 0.3, 0.35) * inner * (0.3 + fil);
    // остатки вспышек на небе слабые - заметны, но не ярче областей звездообразования
    col *= 0.09;
    return (1.0 - exp(-col * 2.0)) / 2.0;
}

// Биполярная планетарная туманность («песочные часы», как M27 или Бабочка): звезда
// сбрасывает оболочку, у экватора её держит плотный тор - газ уходит в две лопасти.
vec3 SkyBipolar(vec3 d, vec3 c, float R, vec3 up, float seed, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > R * R * 1.5) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up)), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    float n = SkyFbmN(vec3(uv * 6.0, seed), 4);
    vec2 q = vec2(uv.x, abs(uv.y));
    // лопасть: эллипс, растущий от центра вдоль оси
    float lobe = length(vec2(q.x / (0.25 + 0.55 * q.y), (q.y - 0.5) / 0.55)) + 0.08 * n;
    float tex = 0.45 + 0.9 * SkyRidge(vec3(uv * 7.0, seed + 4.0), 4);
    float shell = exp(-pow((lobe - 0.85) / 0.22, 2.0)) * tex;
    float fillL = smoothstep(1.05, 0.3, lobe) * 0.22 * (0.6 + 0.8 * max(n, 0.0));
    float waist = exp(-uv.y * uv.y / 0.004) * exp(-uv.x * uv.x / 0.06);
    vec3 col = vec3(0.35, 0.75, 0.75) * fillL + mix(vec3(0.45, 0.78, 0.72), vec3(0.95, 0.3, 0.3), smoothstep(0.65, 1.0, lobe)) * shell * 0.7;
    col *= smoothstep(1.3, 0.9, lobe);
    col *= 1.0 - 0.7 * waist;
    vec2 dq = uv * R;
    col += vec3(0.8, 0.9, 1.0) * 2.0 * exp(-dot(dq, dq) / (1.4 * pix * pix));
    col *= 0.25;
    return (1.0 - exp(-col * 2.0)) / 2.0;
}

// Поле туманностей: небо разбито на ячейки, в каждой с некоторой вероятностью - одна
// туманность своего типа. Области звездообразования и тёмные облака лежат в диске
// Галактики (у её плоскости их много), планетарные и остатки вспышек - где угодно.
vec3 SkyNebulaField(vec3 d, vec3 gN, float seed, float pix) {
    const float S = 2.3;
    vec3 p = d * S;
    vec3 cell = floor(p);
    vec3 col = vec3(0.0);
    for (int i = 0; i < 27; i++) {
        vec3 cc = cell + vec3(float(i % 3), float((i / 3) % 3), float(i / 9)) - 1.0;
        vec3 h = Hash33(cc + seed * 1.618 + 101.0);
        vec3 nc = normalize(cc + 0.2 + 0.6 * h);
        // в ячейке точка вне сферы направлений - пропуск (иначе на гранях куба густо)
        if (abs(length(cc + 0.5) - S) > 1.2) continue;
        // центр на сфере должен лежать в своей ячейке: иначе туманность может оказаться
        // дальше соседних ячеек и обрежется по их границе
        if (any(notEqual(floor(nc * S), cc))) continue;
        float b = asin(clamp(dot(nc, gN), -1.0, 1.0));
        float disk = exp(-abs(b) / 0.22);
        vec3 h2 = Hash33(cc * 1.37 + seed + 55.0);
        float t = h2.x;
        // тип: у плоскости - звездообразование и пыль, вдали - планетарные и остатки
        int ty;
        // вне полосы Млечного Пути туманностей мало: там мало газа и молодых звёзд
        float t0 = 0.16 * disk, t1 = t0 + 0.004 + 0.02 * disk, t2 = t1 + 0.015, t3 = t2 + 0.004 + 0.025 * disk, t4 = t3 + 0.008;
        if (t < t0) ty = h2.z < 0.62 ? 0 : 1;      // HII / тёмное облако
        else if (t < t1) ty = 2;                   // отражательная
        else if (t < t2) ty = 3;                   // планетарная
        else if (t < t3) ty = 4;                   // остаток сверхновой
        else if (t < t4) ty = 5;                   // объёмный шар
        else continue;
        float R = ty == 3 ? mix(0.008, 0.035, h2.y * h2.y) : (ty == 0 ? mix(0.08, 0.26, h2.y) : (ty == 4 ? mix(0.12, 0.3, h2.y) : mix(0.05, 0.2, h2.y)));
        vec3 dv = d - nc;
        if (dot(dv, dv) > R * R * 1.5) continue;
        vec3 up = normalize(Hash33(cc + 7.0) - 0.5);
        float sd = h.z * 97.0 + seed * 3.1;
        if (ty == 0) col += SkyHII(d, nc, R, up, sd, h.y < 0.6 ? 0 : 1, pix);
        else if (ty == 1) col += SkyHII(d, nc, R, up, sd, 2, pix);
        else if (ty == 2) col += SkyReflection(d, nc, R, up, sd, pix);
        else if (ty == 3) col += h.y < 0.5 ? SkyRingNeb(d, nc, R, up, sd, pix) : SkyBipolar(d, nc, R, up, sd, pix);
        else if (ty == 4) col += SkySNR(d, nc, R, up, sd, pix);
        else {
            // объёмный шар газа вокруг звезды: внутри кислород, снаружи водород
            float k = fract(sd * 0.37);
            vec3 inC = mix(vec3(0.4, 0.85, 0.8), vec3(1.0, 0.75, 0.6), step(0.6, k));
            Nebula nb = Nebula(nc, R, up, sd, inC, mix(0.45, 0.65, k), vec3(1.0, 0.28, 0.35), mix(0.15, 0.3, h.x), mix(0.4, 2.0, h.y), mix(0.4, 1.4, k), 0.6, 0.5);
            col += SkyNebula(d, nb, pix);
        }
    }
    return col;
}

// ---------- галактики ----------
// Модель галактики в своих координатах (uv - в радиусах диска, ось x - большая).
// t: 0 - эллиптическая (Серсик, n ~ 3), 1 - линзовидная, 2 - спираль, 3 - спираль с
// перемычкой, 4 - кольцевая (как объект Хога), 5 - неправильная.
// Спирали: логарифмические рукава с шагом 10-25 градусов; в рукавах молодые голубые
// скопления и розовые облака водорода; пыль - тёмные полосы с внутренней стороны
// рукавов (там газ сжимается ударной волной); балдж старый, жёлто-оранжевый.
vec3 GalaxyModel(vec2 uv, int t, float incl, float seed, float detail) {
    vec3 oldC = vec3(1.0, 0.8, 0.58), youngC = vec3(0.6, 0.75, 1.0), hiiC = vec3(1.0, 0.36, 0.5);
    float rb = length(uv * vec2(1.0, 1.0 / mix(1.0, max(incl, 0.5), 0.6)));
    if (t == 0) {
        float q = length(vec2(uv.x, uv.y / mix(0.45, 1.0, fract(seed * 3.7))));
        return oldC * exp(-5.0 * pow(q / 0.6, 0.38)) * 1.6;
    }
    vec2 dk = vec2(uv.x, uv.y / max(incl, 0.06));
    float r = length(dk), th = atan(dk.y, dk.x);
    float bulge = exp(-pow(rb / mix(0.05, 0.12, fract(seed * 5.3)), 0.7)) * 1.4;
    if (t == 1) return oldC * (bulge + exp(-r / 0.3) * 0.5);
    vec3 P = vec3(dk * 2.5, seed);
    float wv = SkyFbmN(P, 3);
    float cl1 = SkyFbmN(vec3(dk * 11.0, seed + 2.0), 4) * detail;
    float cl2 = SkyFbmN(vec3(dk * 17.0, seed + 5.0), 3) * detail;
    vec3 c;
    if (t == 4) {
        // ядро-эллиптическая, пустой зазор, кольцо из молодых скоплений
        float ring = exp(-pow((r - 0.7 - 0.03 * wv) / 0.09, 2.0));
        c = oldC * exp(-5.0 * pow(rb / 0.25, 0.45)) * 1.6
          + youngC * ring * (0.35 + 1.1 * max(cl1, 0.0)) + hiiC * ring * pow(max(cl2, 0.0), 3.0) * 2.0;
        return c;
    }
    if (t == 5) {
        float m = exp(-r / 0.35) * smoothstep(-0.3, 0.4, wv + 0.3);
        return youngC * m * (0.5 + 1.2 * max(cl1, 0.0)) + hiiC * m * pow(max(cl2, 0.0), 2.0) * 2.5;
    }
    float pitch = mix(0.18, 0.42, fract(seed * 1.37));
    float m = fract(seed * 2.1) < 0.75 ? 2.0 : 3.0;
    float ph0 = seed * 6.2831853;
    float rIn = 0.04;
    float barL = 0.0;
    if (t == 3) {
        barL = mix(0.18, 0.3, fract(seed * 4.1));
        rIn = barL;
    }
    float phi = th - log(max(r, rIn) / rIn) / tan(pitch);
    float spiral = cos(m * (phi + ph0) + 0.9 * wv);
    float arm = pow(0.5 + 0.5 * spiral, 2.5);
    float lane = pow(0.5 + 0.5 * cos(m * (phi + ph0) + 0.8 + 0.9 * wv), 9.0);
    // флоккулентные (рваные) рукава у части галактик
    float floc = fract(seed * 6.9) < 0.3 ? 1.0 : 0.0;
    arm = mix(arm, smoothstep(-0.1, 0.6, SkyFbmN(vec3(cos(phi * m) , sin(phi * m), r * 4.0) * 2.0 + seed, 4)), floc * 0.7);
    float diskP = exp(-r / 0.38) * smoothstep(rIn * 0.6, rIn * 1.4, r);
    c = oldC * exp(-r / 0.35) * 0.8;
    c += youngC * diskP * (0.25 + arm * (0.9 + 2.2 * max(cl1, 0.0)));
    c += hiiC * diskP * arm * pow(max(cl2, 0.0), 2.5) * 5.0;
    if (t == 3) {
        vec2 bp = dk;
        float bar = exp(-(bp.x * bp.x) / (barL * barL * 0.5) - (bp.y * bp.y) / (barL * barL * 0.03));
        c += oldC * bar * 0.9;
        // у концов перемычки рукава начинаются сгустками
        c += youngC * 0.4 * exp(-pow((r - barL) / 0.05, 2.0)) * max(cl1, 0.0) * arm;
    }
    // пыль: полосы вдоль рукавов и, у почти ребром, тёмная полоса по середине диска
    float dust = lane * smoothstep(0.05, 0.18, r) * exp(-r / 0.9) * (0.7 + 0.9 * max(SkyFbmN(vec3(dk * 8.0, seed + 9.0), 3), 0.0)) * (0.5 + 0.8 * detail);
    float edgeOn = smoothstep(0.35, 0.08, incl);
    float mid = edgeOn * exp(-abs(uv.y + 0.012 * wv) / (0.012 + 0.03 * incl)) * smoothstep(0.03, 0.12, abs(uv.x)) * (0.7 + 0.5 * SkyFbmN(vec3(uv * 20.0, seed + 3.0), 3));
    c *= 1.0 - clamp(0.8 * dust + 0.9 * mid, 0.0, 0.95);
    // балдж: перед ним пыль только с ближней стороны
    c += oldC * bulge * (1.0 - 0.7 * mid) * (1.0 - 0.4 * dust * step(0.0, uv.y));
    return c;
}

// Галактика по настоящему снимку (атлас g_galTex: Хаббл, ESA/NASA; Андромеда - Adam
// Evans). R - половина стороны квадрата снимка. Снимок поворачиваем и отражаем, чтобы
// одна и та же галактика в разных местах неба не узнавалась сразу.
// Обратная кривая к тонмаппингу Image.glsl: какая линейная яркость даст на экране y.
// Тогда снимок выходит на экран таким, каким его сделал телескоп - без пересвета ядра
// и без кислотных цветов, которые даёт покомпонентная кривая сцены с дырой.
vec3 InvTone(vec3 y) {
    y = clamp(y, 0.0, 0.97);
    if (g_bhOn < 0.5) {
        vec3 t = pow(y, vec3(2.2));
        float Y = dot(t, vec3(0.2126, 0.7152, 0.0722));
        return t * (ToneInvY(Y) / max(Y, 1e-6));
    }
    vec3 c = pow(y, vec3(2.2 / 0.7)) / 1.01;
    c = pow(c, 1.0 / vec3(1.3, 1.2, 1.0));
    c = 0.5 - sin(asin(clamp(1.0 - 2.0 * c, -1.0, 1.0)) / 3.0);   // обратная к c*c*(3-2c)
    c = pow(c, vec3(1.5));
    c = c / max(1.0 - c, 1e-3);
    return pow(c, vec3(1.0 / 1.5));
}

// Галактика по настоящему снимку (атлас g_galTex: Хаббл, ESA/NASA; Андромеда - Adam
// Evans). R - половина стороны квадрата снимка, k - яркость на экране относительно
// снимка. Снимок поворачиваем и отражаем, чтобы одна и та же галактика в разных
// местах неба не узнавалась сразу.
vec3 SkyGalaxyPhoto(vec3 d, vec3 c, vec3 up, float R, float layer, float flip, float pix, float k) {
    vec3 dv = d - c;
    if (dot(dv, dv) > 2.0 * R * R || g_galN <= 0) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up)), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    if (max(abs(uv.x), abs(uv.y)) >= 1.0) return vec3(0.0);
    if (flip > 0.5) uv.x = -uv.x;
    uv.y = -uv.y;   // строки снимка идут сверху вниз: верх снимка - к up
    // уровень детализации: сколько пикселей снимка приходится на пиксель экрана
    float lod = log2(max(pix / (2.0 * R / 1024.0), 1.0));
    vec3 c0 = textureLod(g_galTex, vec3(uv * 0.5 + 0.5, layer), lod).rgb;
    if (max(c0.r, max(c0.g, c0.b)) < 1e-5) return vec3(0.0);
    // снимки Хаббла чуть насыщеннее, чем видит глаз
    c0 = max(mix(vec3(dot(c0, vec3(0.2126, 0.7152, 0.0722))), c0, 0.7), 0.0);
    vec3 disp = pow(c0, vec3(1.0 / 2.2)) * k * (g_skyExposure / 2.5);
    return pow(1.0 - exp(-0.25 * InvTone(disp)), vec3(1.0 / 2.2)) / max(g_skyExposure, 1e-3);
}

// Одна галактика на небе: c - направление, R - угловой радиус диска.
vec3 SkyGalaxyAt(vec3 d, vec3 c, vec3 up, float R, int t, float incl, float seed, float pix) {
    vec3 dv = d - c;
    float ext = t == 0 ? 2.6 : 2.2;
    if (dot(dv, dv) > ext * ext * R * R) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up)), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    // мелочь меньше пикселя - без деталей
    float detail = smoothstep(2.0, 12.0, R / pix);
    if (R < 2.5 * pix) {
        float q = length(vec2(uv.x, uv.y / max(incl, 0.3)));
        vec3 tint = t == 0 || t == 1 ? vec3(1.0, 0.82, 0.62) : vec3(0.82, 0.86, 1.0);
        return tint * exp(-q * q * 4.0) * 1.2;
    }
    vec3 g = GalaxyModel(uv, t, incl, seed, detail);
    return g * smoothstep(ext, ext * 0.6, length(uv));
}

// Пара сталкивающихся спиралей с приливными хвостами (как NGC 2207 и IC 2163).
vec3 SkyGalaxyPair(vec3 d, vec3 c, vec3 up, float R, float seed, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > 9.0 * R * R) return vec3(0.0);
    vec3 e1 = normalize(cross(c, up)), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    float detail = smoothstep(2.0, 12.0, R / pix);
    vec2 a = uv - vec2(-0.55, 0.05), b = uv - vec2(0.6, -0.08);
    float cr = cos(0.6), sr = sin(0.6);
    vec2 bR = vec2(cr * b.x + sr * b.y, -sr * b.x + cr * b.y);
    vec3 col = GalaxyModel(a / 0.75, 2, 0.6, seed, detail) + GalaxyModel(bR / 0.65, 2, 0.75, seed + 1.3, detail);
    // хвосты: вытянутые приливом рукава - длинные слабые голубые ленты
    for (int k = 0; k < 2; k++) {
        vec2 o = k == 0 ? a : b;
        float rr = length(o), th = atan(o.y, o.x) + (k == 0 ? 0.0 : 3.1);
        float phi = th - log(max(rr, 0.2) / 0.2) / tan(0.22);
        float tail = pow(0.5 + 0.5 * cos(phi + seed), 10.0) * smoothstep(0.4, 0.9, rr) * exp(-rr / 0.9) * smoothstep(2.6, 1.6, rr);
        float knots = max(SkyFbmN(vec3(o * 9.0, seed + float(k)), 3), 0.0);
        col += vec3(0.6, 0.72, 1.0) * tail * (0.5 + 1.5 * knots) * 0.5 + vec3(1.0, 0.36, 0.5) * tail * pow(knots, 2.5) * 1.5;
    }
    return col;
}

// Поле галактик: мелких много, крупных единицы (число растёт как размер^-2). Тип по
// случаю: спирали чаще, эллиптические, редко кольцевые, неправильные и пары.
// слои атласа (tools/make_galaxy_atlas.py): 0-23 - галактики для случайного неба
const int GAL_RANDOM = 24, GAL_M31 = 24, GAL_CLUSTER = 25;

// Знаменитые объекты на своих настоящих галактических координатах (l, b в градусах;
// при другом номере неба - в случайных местах, туманности - у плоскости Галактики).
// Размер - половина стороны снимка в радианах, крупнее настоящего в 2-3 раза: так они
// выглядят на снимках с длинной выдержкой.
vec3 SkyFamous(vec3 d, vec3 gC, vec3 gN, vec3 gE, float sk, float pix, vec3 ext) {
    if (g_galN < 44 || g_volN > 0) return vec3(0.0); // объёмные объекты рисует DeepSky
    // слой, l, b, размер, яркость, туманность ли (её не гасит пыль на луче - она в ней)
    const int NF = 14;
    const vec4 F[NF] = vec4[NF](
        vec4(26.0, 133.6, -31.3, 0.03),    // Треугольник M33
        vec4(27.0, -50.5, 19.4, 0.014),    // Центавр A
        vec4(28.0, -175.4, -5.8, 0.006),   // Крабовидная
        vec4(29.0, -153.1, -16.6, 0.012),  // Конская Голова
        vec4(30.0, -72.4, -0.6, 0.06),     // Карина
        vec4(31.0, 17.0, 0.8, 0.007),      // Столпы Творения (M16)
        vec4(32.0, -151.0, -19.4, 0.03),   // Орион M42
        vec4(33.0, 36.2, -57.1, 0.01),     // Улитка
        vec4(34.0, 63.2, 14.0, 0.003),     // Кольцо M57
        vec4(35.0, 96.5, 29.9, 0.0025),    // Кошачий Глаз
        vec4(36.0, 74.0, -8.5, 0.02),      // Вуаль
        vec4(41.0, 31.2, 29.0, 0.008),     // Геркулес A: джеты в миллион световых лет
        vec4(42.0, -70.0, 64.4, 0.003),    // квазар 3C 273
        vec4(43.0, -76.8, 74.5, 0.016));   // M87
    vec3 col = vec3(0.0);
    for (int i = 0; i < NF; i++) {
        float l = radians(F[i].y), b = radians(F[i].z);
        if (g_skySeed > 0.5) {
            vec3 h = Hash33(vec3(sk, float(i) * 7.1, 41.0));
            l = 6.2831853 * h.x;
            // туманности - в полосе Млечного Пути, галактики - вдали от неё
            bool gal = i < 2 || i > 10;
            b = gal ? sign(h.y - 0.5) * mix(0.35, 1.4, abs(h.y - 0.5) * 2.0) : (i > 6 && i != 10 ? (h.y - 0.5) * 1.4 : (h.y - 0.5) * 0.25);
        }
        vec3 c = normalize(cos(b) * (cos(l) * gC + sin(l) * gE) + sin(b) * gN);
        vec3 dv = d - c;
        float R = F[i].w;
        if (dot(dv, dv) > 2.0 * R * R) continue;
        vec3 up = normalize(gN + 0.6 * (Hash33(vec3(float(i), 3.0, sk)) - 0.5));
        bool galaxy = i < 2 || i > 10;
        vec3 g = SkyGalaxyPhoto(d, c, up, R, F[i].x, 0.0, pix, galaxy ? 0.7 : 0.75);
        // галактики за пылью Млечного Пути тускнеют; туманности сами в ней
        col += galaxy ? g * (0.15 + 0.85 * ext.b) : g;
    }
    return col;
}

vec3 SkyGalaxyLayer(vec3 d, float S, float dens, float Rmin, float Rmax, float seed, float pix) {
    vec3 p = d * S;
    vec3 cell = floor(p);
    vec3 col = vec3(0.0);
    for (int i = 0; i < 27; i++) {
        vec3 cc = cell + vec3(float(i % 3), float((i / 3) % 3), float(i / 9)) - 1.0;
        vec3 h = Hash33(cc + seed);
        if (h.x > dens) continue;
        vec3 g = normalize(cc + h);
        if (any(notEqual(floor(g * S), cc))) continue;
        vec3 h2 = Hash33(cc * 2.3 + seed + 5.0);
        float R = Rmin * pow(Rmax / Rmin, h2.x * h2.x);
        vec3 dv = d - g;
        if (dot(dv, dv) > 9.0 * R * R) continue;
        vec3 up = normalize(h2 - 0.5 + vec3(0.0, 1e-3, 0.0));
        float tt = h2.y;
        float incl = mix(0.08, 1.0, h.z);
        float sd = h.y * 91.0 + seed;
        vec3 gc;
        // эллиптические и линзовидные гладкие - их точно описывает закон Серсика;
        // остальные - по снимкам настоящих галактик
        // снимок - только если галактика больше нескольких пикселей и целиком в соседних ячейках
        float Rp = min(R * 1.6, 0.65 / S);
        if (g_galN < GAL_RANDOM || Rp < 6.0 * pix) {
            int t = tt < 0.25 ? 0 : (tt < 0.35 ? 1 : 2);
            gc = SkyGalaxyAt(d, g, up, R, t, incl, sd, pix) * 0.11;
        } else {
            // около трети галактик - эллиптические и линзовидные, остальные - спирали,
            // неправильные и сливающиеся
            float u = fract(h.y * 7.31 + h.z);
            float layer = tt < 0.3 ? (u < 0.4 ? 22.0 : (u < 0.65 ? 21.0 : (u < 0.85 ? 10.0 : 7.0)))
                                   : (u < 0.8 ? floor(u / 0.8 * 21.999) : 37.0 + floor((u - 0.8) / 0.2 * 3.999));
            if (tt >= 0.3 && (layer == 10.0 || layer == 21.0)) layer = 23.0;
            gc = SkyGalaxyPhoto(d, g, up, Rp, layer, step(0.5, fract(h.z * 3.7)), pix, 0.55);
        }
        col += gc;
    }
    return col;
}

// Скопление галактик (как в «глубоких полях» Хаббла): много жёлтых эллиптических
// вокруг гигантской в центре, и вокруг него - дуги: так тяготение скопления
// растягивает изображения далёких галактик за ним (гравитационное линзирование).
vec3 SkyGalaxyCluster(vec3 d, vec3 c, float R, float seed, float pix) {
    vec3 dv = d - c;
    if (dot(dv, dv) > R * R) return vec3(0.0);
    if (g_galN > GAL_CLUSTER) return SkyGalaxyPhoto(d, c, vec3(0.0, 1.0, 0.1), R, float(GAL_CLUSTER), 0.0, pix, 0.8);
    // гуще к центру скопления
    float cf = smoothstep(R, 0.1 * R, length(dv));
    vec3 col = SkyGalaxyLayer(d, 260.0, 0.3 * cf, 0.0008, 0.004, seed + 3.0, pix) * 1.2;
    vec3 e1 = normalize(cross(c, vec3(0.0, 1.0, 0.1))), e2 = cross(e1, c);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / R;
    float r = length(uv);
    // центральная гигантская эллиптическая
    col += vec3(1.0, 0.8, 0.55) * exp(-5.0 * pow(r / 0.06, 0.4)) * 0.12;
    // дуги вокруг центра на радиусе Эйнштейна
    float a = atan(uv.y, uv.x);
    for (int k = 0; k < 4; k++) {
        float fk = float(k);
        float a0 = fract(seed * 0.3 + fk * 0.618) * 6.2831853;
        float rE = 0.22 + 0.1 * fract(fk * 0.37 + seed);
        float da = abs(mod(a - a0 + 3.14159, 6.2831853) - 3.14159);
        float arc = exp(-pow((r - rE) / 0.006, 2.0)) * smoothstep(0.25 + 0.15 * fract(fk * 0.71), 0.0, da);
        col += vec3(0.6, 0.72, 1.0) * arc * 0.08;
    }
    return col;
}

// Галактика среднего размера: спираль под любым наклоном (incl - сжатие диска: 1 -
// плашмя, ~0.1 - ребром, с пылевой полосой) или эллиптическая (arms = 0).
vec3 SkyGalaxy(vec3 d, vec3 g, vec3 up, float size, float incl, float arms, float seed, vec3 warm, vec3 cool) {
    vec3 dv = d - g;
    if (dot(dv, dv) > 9.0 * size * size) return vec3(0.0);
    vec3 e1 = normalize(cross(g, up));
    vec3 e2 = cross(e1, g);
    vec2 uv = vec2(dot(dv, e1), dot(dv, e2)) / size;
    vec2 dk = vec2(uv.x, uv.y / incl);
    float r = length(dk);
    float th = atan(dk.y, dk.x);
    float spiral = pow(0.5 + 0.5 * sin(2.0 * th - 4.6 * log(r + 0.04) + seed), 2.2);
    float clump = 0.6 + 0.8 * SkyFbmN(vec3(dk * 7.0, seed), 4);
    float core = exp(-r * 10.0) * 1.4 + exp(-r * 4.0) * 0.4;
    float disk = exp(-r * 2.4) * mix(0.8, 0.25 + 1.2 * spiral * clump, arms);
    vec3 c = warm * core + mix(warm, cool, arms * smoothstep(0.1, 0.6, r)) * disk;
    // ребром: тёмная полоса пыли посередине
    float lane = arms * smoothstep(0.35, 0.05, incl) * exp(-abs(uv.y) / (0.04 + 0.03 * incl)) * smoothstep(0.03, 0.2, abs(uv.x)) * (0.7 + 0.5 * SkyFbmN(vec3(uv * 14.0, seed + 3.0), 3));
    // наклонная: пыль на ближней стороне
    lane += arms * smoothstep(0.0, 0.3, uv.y) * (1.0 - spiral) * exp(-r * 1.5) * smoothstep(0.1, 0.3, r) * smoothstep(0.2, 0.5, incl) * 0.6;
    c *= 1.0 - clamp(lane, 0.0, 0.85);
    c += vec3(1.0, 0.35, 0.45) * arms * pow(spiral, 3.0) * smoothstep(0.35, 0.8, clump - 0.4) * exp(-r * 2.2) * 0.35;
    return c * 0.16 * smoothstep(2.2, 1.2, r);
}

vec3 ProceduralSky(vec3 d, float variant) {
    d = normalize(d);
    float pix = max(2.0 * tan(iFovRadians * 0.5) / iResolution.x, 1e-4);
    if (g_skyDeep == 1) {
        // небо «Туманности»: газ и пыль из куба, звёзды - живые точки, гуще там, где пыли мало
        vec4 s = textureLod(g_deepSky, d, max(log2(pix * 1955.7), 0.0));
        float sd = variant > 0.5 ? 37.0 : g_skySeed * 3.1, v = s.a;
        for (int k = 0; k < min(5, g_volN * 1000 + 5); k++) {
            float sc = k == 0 ? 13.0 : (k == 1 ? 46.0 : (k == 2 ? 130.0 : (k == 3 ? 330.0 : 640.0)));
            float dn = k == 0 ? 0.07 : (k == 1 ? 0.022 + 0.10 * v : (k == 2 ? 0.004 + 0.24 * v * v : 0.36 * v * v * v));      // между звёздами виден чистый газ
            float f0 = k == 0 ? 0.30 : (k == 1 ? 0.050 : (k == 2 ? 0.034 : (k == 3 ? 0.027 : 0.020)));
            gSkyStars += SkyStars(d, sc, dn, f0, f0 * (k == 0 ? 22.0 : 16.0), 1.0 + sd + float(k) * 6.0, pix) * mix(vec3(1.0), vec3(1.0, 0.86, 0.70), k > 1 ? 0.8 * (1.0 - min(v * 1.6, 1.0)) : 0.0);
        }
        gSkyStars *= 1.0 - 0.9 * g_skyOut;
        // в кубе готовые цвета кадра: через обратную кривую на экране выходят ровно они
        vec3 disp = pow(s.rgb, vec3(3.0 / 2.2)) * (g_bhOn > 0.5 ? 0.80 : 1.0) * (g_skyExposure / 2.5);
        return pow(1.0 - exp(-0.25 * InvTone(disp)), vec3(1.0 / 2.2)) / max(g_skyExposure, 1e-3);
    }
    bool alt = variant > 0.5;
    // Плоскость галактики наклонена к оси дыры, как у нас к эклиптике.
    // центр галактики - за дырой при стартовом виде камеры
    vec3 gC = normalize(!alt ? vec3(0.09, 0.15, -0.98) : vec3(0.69, 0.48, 0.54));
    vec3 gN = normalize(!alt ? vec3(0.55, 0.8, 0.2) : vec3(-0.71, 0.21, 0.67));
    gN = normalize(gN - dot(gN, gC) * gC);
    vec3 gE = cross(gN, gC);
    float b = asin(clamp(dot(d, gN), -1.0, 1.0));            // галактическая широта
    float l = atan(dot(d, gE), dot(d, gC));                   // долгота, 0 - центр
    // у другого объекта - другое место в Галактике: центр в иной стороне и дальше
    if (g_skyPlace > 0.5) {
        float u = fract(g_skyPlace * 0.618034 + 0.21);
        l = mod(l + 1.2 + 3.9 * u + 3.14159265, 6.2831853) - 3.14159265;
    }
    float al = abs(l), inG = 1.0 - g_skyOut;
    float sd = (alt ? 37.0 : 0.0) + fract(g_skyPlace * 0.754877) * 61.0;

    // Звёздные облака: шум с искажением координат, чтобы были рваные края и рукава.
    vec3 q = d * 2.4 + sd;
    vec3 w = vec3(SkyFbmN(q, 4), SkyFbmN(q + 5.2, 4), SkyFbmN(q + 9.7, 4));
    vec3 qw = d * 3.2 + 1.1 * w + sd;
    float clouds = SkyFbmN(qw * 2.0, 6);

    // Тонкий диск: экспонента по широте, к центру ярче и толще; плюс балдж-«арахис».
    float bw = b + 0.035 * w.x;
    float hb = mix(0.10, 0.055, smoothstep(0.0, 2.2, al));
    float disk = exp(-abs(bw) / hb) * (0.28 + 0.72 * exp(-al / 1.1));
    float bulge = exp(-2.4 * pow(length(vec2(l / 0.32, b / 0.25)), 1.1));
    float light = disk * (0.45 + 1.1 * smoothstep(-0.35, 0.55, clouds)) + 1.3 * bulge * (0.85 + 0.3 * clouds);
    // мелкая зернистость: свет миллионов неразрешённых звёзд
    float grain = SkyFbmN(d * 140.0 + sd, 3);
    light *= 1.0 + 0.45 * grain * smoothstep(0.02, 0.3, disk);

    // Пыль: полоса по середине диска, волокна и крупные тёмные облака. Поглощение
    // сильнее в синем, поэтому края пылевых облаков рыжеют.
    float fil = SkyRidge(qw * 3.6 + 11.0, 5);
    float big = smoothstep(-0.15, 0.45, SkyFbmN(qw * 1.5 + 3.0, 5));
        float lane = exp(-abs(b - 0.015 * sin(l * 2.3) + 0.025 * w.y) / 0.045);
    float tau = lane * (0.6 + 3.0 * fil * big) * (0.7 + 0.8 * exp(-al / 1.6));
    // Большой разлом: тёмная река, которая делит полосу надвое от центра в одну сторону
    float rift = exp(-abs(b - 0.025 - 0.03 * sin(l * 3.0 + 2.0 * w.z)) / 0.022) * smoothstep(1.9, 0.15, l) * smoothstep(-0.25, 0.05, l);
    tau += rift * (0.8 + 2.5 * fil);
    tau += exp(-abs(b) / 0.2) * pow(fil, 4.0) * 2.2 * big;         // перистые облака над плоскостью
    vec3 ext = exp(-tau * vec3(0.5, 0.72, 1.0));

    vec3 diskCol  = alt ? vec3(0.75, 0.9, 1.0) : vec3(1.0, 0.9, 0.78);
    vec3 bulgeCol = alt ? vec3(0.65, 0.85, 1.0) : vec3(1.0, 0.72, 0.45);
    vec3 youngCol = alt ? vec3(1.0, 0.8, 0.95) : vec3(0.86, 0.9, 1.0);
    vec3 starlight = mix(diskCol, youngCol, smoothstep(0.2, 0.6, clouds) * (1.0 - bulge)) * disk
                   * (0.45 + 1.1 * smoothstep(-0.35, 0.55, clouds)) + bulgeCol * 1.3 * bulge * (0.85 + 0.3 * clouds);
    starlight *= light / max(disk * (0.45 + 1.1 * smoothstep(-0.35, 0.55, clouds)) + 1.3 * bulge * (0.85 + 0.3 * clouds), 1e-4);
    vec3 col = starlight * ext * 0.125 * (g_skyPlace > 0.5 ? 0.72 : 1.0);

    // Эмиссионные туманности (водород, красно-розовые) и отражательные (голубые),
    // у плоскости галактики, частично за пылью.
    // далеко от плоскости их нет - не считаем
    if (abs(b) < 0.35) {
    float nebMask = smoothstep(0.05, 0.35, SkyFbmN(d * 3.5 + 40.0 + sd, 3));
    float hii = smoothstep(0.25, 0.7, SkyFbmN(qw * 7.0 + 21.0, 5)) * exp(-abs(b) / 0.05) * nebMask;
    float hiiFil = SkyRidge(qw * 14.0 + 2.0, 3);
    vec3 hiiCol = alt ? vec3(0.3, 1.0, 0.8) : vec3(1.0, 0.27, 0.4);
    col += hiiCol * hii * (0.4 + 0.8 * hiiFil * hiiFil) * 0.25 * sqrt(ext);
    }
    if (abs(b) < 0.7) {
    float refl = smoothstep(0.35, 0.75, SkyFbmN(qw * 5.0 + 63.0, 4)) * exp(-abs(b) / 0.12)
               * smoothstep(0.35, 0.6, SkyFbmN(d * 2.7 + 77.0 + sd, 3));
    col += (alt ? vec3(1.0, 0.6, 0.9) : vec3(0.4, 0.6, 1.0)) * refl * 0.035 * sqrt(ext);
    }

    // Слабый фон далёких галактик и соседи.
    col *= inG;
    ext = mix(vec3(1.0), ext, inG); light *= inG;
    col += vec3(0.0012, 0.0013, 0.0016);
    float sk = g_skySeed * 13.7 + (alt ? 500.0 : 0.0);
    // за пылью Млечного Пути галактик почти не видно («зона избегания»)
    float clear_ = 0.15 + 0.85 * ext.b;
    // соседняя большая спираль (как M31) и её спутники-эллиптические (как M32 и M110)
    {
        vec3 aC = normalize(alt ? vec3(-0.4, 0.55, -0.73) : vec3(0.62, -0.18, 0.76));
        if (g_skySeed > 0.5) aC = normalize(Hash33(vec3(g_skySeed, 3.0, 9.0)) - 0.5);
        vec3 e1 = normalize(cross(aC, gN)), e2 = cross(e1, aC);
        col += SkyDwarf(d, normalize(-gN * 0.62 + gC * 0.25 - gE * 0.74), 0.09, 3.0 + sk);
        col += SkyDwarf(d, normalize(-gN * 0.8 + gC * 0.1 - gE * 0.58), 0.045, 8.0 + sk);
    }
    // далёкие галактики трёх размеров и одно скопление
    col += clear_ * SkyGalaxyLayer(d, 55.0, 0.035 * (1.0 + 2.5 * g_skyOut), 0.0015, 0.006, 71.0 + sk, pix);
    // настоящие размеры: кроме Андромеды и Магеллановых облаков все галактики меньше
    // градуса, большинство - пятнышки в угловые минуты
    col += clear_ * SkyGalaxyLayer(d, 12.0, 0.06, 0.003, 0.013, 171.0 + sk, pix);
    col += clear_ * SkyGalaxyCluster(d, normalize(Hash33(vec3(sk, 17.0, 5.0)) - 0.5 + gN * 0.8), 0.015, sk, pix);

    // туманности: случайное поле, у плоскости Галактики их больше
    // туманности в пространстве (DeepSky.glsl) заменяют нарисованные на небе
    // (OLD_SKY - прежнее плоское небо; вместе с объёмами не влезает в предел инструкций)
#ifdef OLD_SKY
    if (g_volN == 0) col += SkyNebulaField(d, gN, sk, pix);
    col += SkyFamous(d, gC, gN, gE, sk, pix, ext);
#endif

    // Звёзды: у полосы их больше, далёкие слои гаснут за пылью.
    float dens = clamp(0.25 + 1.6 * light, 0.25, 2.2);
    float hs = mix(1.0, 0.30, g_skyOut);           // между галактиками звёзд почти нет
    gSkyStars += SkyStars(d, 22.0, 0.06 * hs, 0.10, 5.0, 1.0 + sd, pix);
    // как на настоящем небе: тусклых звёзд тьма, ярких единицы
    gSkyStars += SkyStars(d, 70.0, 0.22 * hs * min(dens, 1.6), 0.016, 1.2, 7.0 + sd, pix) * mix(vec3(1.0), ext, 0.5);
    gSkyStars += SkyStars(d, 200.0, 0.24 * hs * min(dens, 2.2) / 2.2, 0.004, 0.2, 13.0 + sd, pix) * ext;
    gSkyStars += SkyStars(d, 520.0, 0.22 * smoothstep(0.15, 1.6, light), 0.0025, 0.03, 19.0 + sd, pix) * ext;
    return col;
}

vec4 SampleBackground(vec3 Dir, float Shift, float Status) {
    if (g_showBackground == 0) return vec4(0.0);
    float variant = (mod(floor(Status + 0.01), 3.0) == 2.0) ? 1.0 : 0.0;
    vec3 sky = ProceduralSky(Dir, variant) * g_skyExposure;
    gSkyStars = ShiftBackground(gSkyStars * g_skyExposure, Shift).rgb;
    return ShiftBackground(sky, Shift);
}

// Мягкий потолок: до 0.7 ничего не меняем, выше сжимаем плавно. Без него вблизи дыры
// всё ярче 1.0 обрезалось в одинаковый белый и доплеровская разница сторон диска пропадала.
vec3 SoftKnee(vec3 x) {
    vec3 k = 0.7 + 0.29 * (1.0 - exp(-(x - 0.7) / 0.29 * 0.35));
    return mix(x, k, step(0.7, x));
}
vec4 ApplyToneMapping(vec4 Result,float shift) {
    Result.rgb = SoftKnee(max(Result.rgb, 0.0));
    float RedFactor   = 3.0 * Result.r / (Result.r + Result.b + Result.g + 1e-6);
    float BlueFactor  = 3.0 * Result.b / (Result.r + Result.b + Result.g + 1e-6);
    float GreenFactor = 3.0 * Result.g / (Result.r + Result.b + Result.g + 1e-6);
    float BloomMax    = max(8.0, shift) + log(max(shift - 8.0 + 1.0, 1.0));
    vec4 Mapped;
    Mapped.r = min(-4.0 * log(1.0 - pow(clamp(Result.r, 0.0, 0.999), 2.2)), BloomMax * RedFactor);
    Mapped.g = min(-4.0 * log(1.0 - pow(clamp(Result.g, 0.0, 0.999), 2.2)), BloomMax * GreenFactor);
    Mapped.b = min(-4.0 * log(1.0 - pow(clamp(Result.b, 0.0, 0.999), 2.2)), BloomMax * BlueFactor);
    Mapped.a = min(-4.0 * log(1.0 - pow(clamp(Result.a, 0.0, 0.999), 2.2)), 4.0);
    return Mapped;
}





float GetKeplerianAngularVelocity(float Radius, float Rs, float PhysicalSpinA, float PhysicalQ) {
    float M = 0.5 * Rs; 
    float Mr_minus_Q2 = M * Radius - PhysicalQ * PhysicalQ;
    if (Mr_minus_Q2 < 0.0) return 0.0;
    float sqrt_Term = sqrt(Mr_minus_Q2);
    float denominator = Radius * Radius + PhysicalSpinA * sqrt_Term;
    return sqrt_Term / max(EPSILON, denominator);
}

float KerrSchildRadius(vec3 p, float PhysicalSpinA, float r_sign) {
    float r_sign_len = r_sign * length(p);
    if (PhysicalSpinA == 0.0) return r_sign_len; 
    float a2 = PhysicalSpinA * PhysicalSpinA;
    float rho2 = dot(p.xz, p.xz);
    float y2 = p.y * p.y;
    float b = rho2 + y2 - a2;
    float det = sqrt(b * b + 4.0 * a2 * y2);
    float r2;
    if (b >= 0.0) r2 = 0.5 * (b + det);
    else r2 = (2.0 * a2 * y2) / max(1e-20, det - b);
    return r_sign * sqrt(r2);
}

float GetZamoOmega(float r, float a, float Q, float y) {
    float r2 = r * r; float a2 = a * a; float y2 = y * y;
    float cos2 = min(1.0, y2 / (r2 + 1e-9)); float sin2 = 1.0 - cos2;
    float Delta = r2 - r + a2 + Q * Q;
    float Sigma = r2 + a2 * cos2;
    float A_metric = (r2 + a2) * (r2 + a2) - Delta * a2 * sin2;
    return a * (r - Q * Q) / max(1e-9, A_metric);
}

vec2 IntersectKerrEllipsoid(vec3 O, vec3 D, float r, float a) {
    float r2 = r * r; float a2 = a * a;
    float A = r2 + a2; float B = r2;
    float qa = B * (D.x * D.x + D.z * D.z) + A * D.y * D.y;
    float qb = 2.0 * (B * (O.x * D.x + O.z * D.z) + A * O.y * D.y);
    float qc = B * (O.x * O.x + O.z * O.z) + A * O.y * O.y - A * B;
    if (abs(qa) < 1e-9) return vec2(-1.0);
    float disc = qb * qb - 4.0 * qa * qc;
    if (disc < 0.0) return vec2(-1.0);
    float sqrtDisc = sqrt(disc);
    return vec2((-qb - sqrtDisc) / (2.0 * qa), (-qb + sqrtDisc) / (2.0 * qa));
}

struct KerrGeometry {
    float r; float r2; float a2; float f;              
    vec3 grad_r; vec3 grad_f;         
    vec4 l_up; vec4 l_down;
    float inv_r2_a2; float inv_den_f; float num_f;          
};

void ComputeGeometryScalars(vec3 X, float PhysicalSpinA, float PhysicalQ, float fade, float r_sign, bool isOutgoing, out KerrGeometry geo) {
    geo.a2 = PhysicalSpinA * PhysicalSpinA;
    float dirSign = isOutgoing ? -1.0 : 1.0;
    if (PhysicalSpinA == 0.0) {
        geo.r = r_sign * length(X);
        geo.r2 = geo.r * geo.r;
        float inv_r = 1.0 / geo.r;
        float inv_r2 = inv_r * inv_r;
        geo.l_up = vec4(dirSign * X * inv_r, -1.0);
        geo.l_down = vec4(dirSign * X * inv_r, 1.0);
        geo.num_f = (2.0 * CONST_M * geo.r - PhysicalQ * PhysicalQ);
        geo.f = (2.0 * CONST_M * inv_r - (PhysicalQ * PhysicalQ) * inv_r2) * fade;
        geo.inv_r2_a2 = inv_r2; 
        geo.inv_den_f = inv_r2 * inv_r2; 
        return;
    }
    geo.r = KerrSchildRadius(X, PhysicalSpinA, r_sign);
    geo.r2 = geo.r * geo.r;
    float r3 = geo.r2 * geo.r;
    float z_coord = X.y; float z2 = z_coord * z_coord;
    geo.inv_r2_a2 = 1.0 / (geo.r2 + geo.a2);
    
    float lx = (dirSign * geo.r * X.x - PhysicalSpinA * X.z) * geo.inv_r2_a2;
    float ly = (dirSign * X.y) / geo.r;
    float lz = (dirSign * geo.r * X.z + PhysicalSpinA * X.x) * geo.inv_r2_a2;
    
    geo.l_up = vec4(lx, ly, lz, -1.0);
    geo.l_down = vec4(lx, ly, lz, 1.0); 
    geo.num_f = 2.0 * CONST_M * r3 - PhysicalQ * PhysicalQ * geo.r2;
    float den_f = geo.r2 * geo.r2 + geo.a2 * z2;
    geo.inv_den_f = 1.0 / max(1e-20, den_f);
    geo.f = (geo.num_f * geo.inv_den_f) * fade;
}

void ComputeGeometryGradients(vec3 X, float PhysicalSpinA, float PhysicalQ, float fade, inout KerrGeometry geo) {
    if (PhysicalSpinA == 0.0) {
        float inv_r = 1.0 / geo.r; float inv_r2 = inv_r * inv_r;
        geo.grad_r = X * inv_r;
        float df_dr = (-2.0 * CONST_M + 2.0 * PhysicalQ * PhysicalQ * inv_r) * inv_r2 * fade;
        geo.grad_f = df_dr * geo.grad_r;
        return;
    }
    float inv_denom_grad = geo.r * geo.inv_den_f;
    geo.grad_r = vec3(X.x * geo.r2, X.y * (geo.r2 + geo.a2), X.z * geo.r2) * inv_denom_grad;
    float z_coord = X.y; float z2 = z_coord * z_coord;
    float term_M  = -2.0 * CONST_M * geo.r2 * geo.r2 * geo.r;
    float term_Q  = 2.0 * PhysicalQ * PhysicalQ * geo.r2 * geo.r2;
    float term_Ma = 6.0 * CONST_M * geo.a2 * geo.r * z2;
    float term_Qa = -2.0 * PhysicalQ * PhysicalQ * geo.a2 * z2;
    float df_dr_num_reduced = term_M + term_Q + term_Ma + term_Qa;
    float df_dr = (geo.r * df_dr_num_reduced) * (geo.inv_den_f * geo.inv_den_f);
    float df_dy = -(geo.num_f * 2.0 * geo.a2 * z_coord) * (geo.inv_den_f * geo.inv_den_f);
    geo.grad_f = df_dr * geo.grad_r; geo.grad_f.y += df_dy; geo.grad_f *= fade;
}

vec4 RaiseIndex(vec4 P_cov, KerrGeometry geo) {
    vec4 P_flat = vec4(P_cov.xyz, -P_cov.w); 
    float L_dot_P = dot(geo.l_up, P_cov);
    return P_flat - geo.f * L_dot_P * geo.l_up;
}
vec4 LowerIndex(vec4 P_contra, KerrGeometry geo) {
    vec4 P_flat = vec4(P_contra.xyz, -P_contra.w);
    float L_dot_P = dot(geo.l_down, P_contra);
    return P_flat + geo.f * L_dot_P * geo.l_down;
}

vec4 GetInitialMomentum(vec3 RayDir, vec4 X, int obsMode, float universesign, float PhysicalSpinA, float PhysicalQ, float GravityFade, bool isOutgoing) {
    KerrGeometry geo;
    ComputeGeometryScalars(X.xyz, PhysicalSpinA, PhysicalQ, GravityFade, universesign, isOutgoing, geo);
    vec4 U_up;
    float g_tt = -1.0 + geo.f;
    float time_comp = 1.0 / sqrt(max(1e-9, -g_tt));
    U_up = vec4(0.0, 0.0, 0.0, time_comp);
    if (obsMode == 1) {
        float r = geo.r; float r2 = geo.r2; float a = PhysicalSpinA; float a2 = geo.a2; float y_phys = X.y; 
        float rho2 = r2 + a2 * (y_phys * y_phys) / (r2 + 1e-9);
        float Q2 = PhysicalQ * PhysicalQ;
        float MassChargeTerm = 2.0 * CONST_M * r - Q2;
        float Xi = sqrt(max(0.0, MassChargeTerm * (r2 + a2)));
        float DenomPhi = rho2 * (MassChargeTerm + Xi);
        float U_phi_KS = (abs(DenomPhi) > 1e-9) ? (-MassChargeTerm * a / DenomPhi) : 0.0;
        float U_r_KS = -Xi / max(1e-9, rho2);
        float inv_r2_a2 = 1.0 / (r2 + a2);
        float Ux_rad = (r * X.x - a * X.z) * inv_r2_a2 * U_r_KS;
        float Uz_rad = (r * X.z + a * X.x) * inv_r2_a2 * U_r_KS;
        float Uy_rad = (X.y / r) * U_r_KS;
        float Ux_tan =  X.z * U_phi_KS;
        float Uz_tan = -X.x * U_phi_KS;
        vec3 U_spatial = vec3(Ux_rad + Ux_tan, Uy_rad, Uz_rad + Uz_tan);
        float l_dot_u_spatial = dot(geo.l_down.xyz, U_spatial);
        float U_spatial_sq = dot(U_spatial, U_spatial);
        float A = -1.0 + geo.f; float B = 2.0 * geo.f * l_dot_u_spatial;
        float C = U_spatial_sq + geo.f * (l_dot_u_spatial * l_dot_u_spatial) + 1.0; 
        float Det = max(0.0, B*B - 4.0 * A * C); float sqrtDet = sqrt(Det);
        float Ut = (abs(A) < 1e-7) ? (-C / max(1e-19, B)) : ((B < 0.0) ? (2.0 * C / (-B + sqrtDet)) : ((-B - sqrtDet) / (2.0 * A)));
        U_up = mix(vec4(0.0, 0.0, 0.0, time_comp), vec4(U_spatial, Ut), GravityFade);
    } else if (obsMode == 2 || obsMode == 3) {
        vec3 v_in = (obsMode == 2) ? iCameraVelocity : -iCameraVelocity;
        if (any(isnan(v_in)) || any(isinf(v_in))) v_in = vec3(0.0);
        vec4 V_up = vec4(v_in, 1.0); vec4 V_down = LowerIndex(V_up, geo);
        float V_sq = dot(V_up, V_down);
        if (V_sq < 0.0) U_up = V_up * inversesqrt(-V_sq);
        else return vec4(114514.0);
    }
       
    vec4 U_down = LowerIndex(U_up, geo);
    vec3 m_r = -normalize(X.xyz);
    vec3 WorldUp = vec3(0.0, 1.0, 0.0);
    if (abs(dot(m_r, WorldUp)) > 0.999) WorldUp = vec3(1.0, 0.0, 0.0);
    vec3 m_phi = normalize(cross(WorldUp, m_r)); 
    vec3 m_theta = cross(m_phi, m_r); 
    float k_r = dot(RayDir, m_r); float k_theta = dot(RayDir, m_theta); float k_phi = dot(RayDir, m_phi);

vec4 e1 = vec4(m_r, 0.0);
    e1 += dot(e1, U_down) * U_up; 
    vec4 e1_d = LowerIndex(e1, geo);
    float n1 = sqrt(max(1e-9, dot(e1, e1_d)));
    e1 /= n1; e1_d /= n1;

    vec4 e2 = vec4(m_theta, 0.0);
    e2 += dot(e2, U_down) * U_up;
    e2 -= dot(e2, e1_d) * e1;
    vec4 e2_d = LowerIndex(e2, geo);
    float n2 = sqrt(max(1e-9, dot(e2, e2_d)));
    e2 /= n2; e2_d /= n2;

    vec4 e3 = vec4(m_phi, 0.0);
    e3 += dot(e3, U_down) * U_up;
    e3 -= dot(e3, e1_d) * e1;
    e3 -= dot(e3, e2_d) * e2;
    vec4 e3_d = LowerIndex(e3, geo);
    float n3 = sqrt(max(1e-9, dot(e3, e3_d)));
    e3 /= n3;
    vec4 P_up = U_up - (k_r * e1 + k_theta * e2 + k_phi * e3);
    return LowerIndex(P_up, geo);
}

vec3 DebugInitialMomentum(vec4 P_cov, vec4 X, int obsMode, float universesign, float PhysicalSpinA, float PhysicalQ, float GravityFade, bool isOutgoing, vec3 CameraVelocity) {
    if (P_cov == vec4(114514.0)) return vec3(0.0);
    KerrGeometry geo; ComputeGeometryScalars(X.xyz, PhysicalSpinA, PhysicalQ, GravityFade, universesign, isOutgoing, geo);
    vec4 P_up = RaiseIndex(P_cov, geo); float norm_sq = dot(P_cov, P_up);
    
    vec4 U_up; float g_tt = -1.0 + geo.f; float time_comp = 1.0 / sqrt(max(1e-9, -g_tt)); U_up = vec4(0.0, 0.0, 0.0, time_comp);
    if (obsMode == 1) {
        float r = geo.r; float r2 = geo.r2; float a = PhysicalSpinA; float a2 = geo.a2; float y_phys = X.y; 
        float rho2 = r2 + a2 * (y_phys * y_phys) / (r2 + 1e-9); float Q2 = PhysicalQ * PhysicalQ;
        float MassChargeTerm = 2.0 * CONST_M * r - Q2; float Xi = sqrt(max(0.0, MassChargeTerm * (r2 + a2))); float DenomPhi = rho2 * (MassChargeTerm + Xi);
        float U_phi_KS = (abs(DenomPhi) > 1e-9) ? (-MassChargeTerm * a / DenomPhi) : 0.0; float U_r_KS = -Xi / max(1e-9, rho2);
        float inv_r2_a2 = 1.0 / (r2 + a2);
        float Ux_rad = (r * X.x - a * X.z) * inv_r2_a2 * U_r_KS; float Uz_rad = (r * X.z + a * X.x) * inv_r2_a2 * U_r_KS; float Uy_rad = (X.y / r) * U_r_KS;
        float Ux_tan =  X.z * U_phi_KS; float Uz_tan = -X.x * U_phi_KS; vec3 U_spatial = vec3(Ux_rad + Ux_tan, Uy_rad, Uz_rad + Uz_tan);
        float l_dot_u_spatial = dot(geo.l_down.xyz, U_spatial); float U_spatial_sq = dot(U_spatial, U_spatial);
        float A = -1.0 + geo.f; float B = 2.0 * geo.f * l_dot_u_spatial; float C = U_spatial_sq + geo.f * (l_dot_u_spatial * l_dot_u_spatial) + 1.0; 
        float Det = max(0.0, B*B - 4.0 * A * C); float Ut = (abs(A) < 1e-7) ? (-C / max(1e-19, B)) : ((B < 0.0) ? (2.0 * C / (-B + sqrt(Det))) : ((-B - sqrt(Det)) / (2.0 * A)));
        U_up = mix(vec4(0.0, 0.0, 0.0, time_comp), vec4(U_spatial, Ut), GravityFade);
    } else if (obsMode == 2) {
        vec3 v_in = CameraVelocity; if (any(isnan(v_in)) || any(isinf(v_in))) v_in = vec3(0.0);
        vec4 V_up = vec4(v_in, 1.0); vec4 V_down = LowerIndex(V_up, geo);
        if (dot(V_up, V_down) < 0.0) U_up = V_up * inversesqrt(-dot(V_up, V_down));
    }
    vec4 U_down = LowerIndex(U_up, geo);
    vec3 m_r = -normalize(X.xyz); vec3 WorldUp = vec3(0.0, 1.0, 0.0); if (abs(dot(m_r, WorldUp)) > 0.999) WorldUp = vec3(1.0, 0.0, 0.0);
    vec3 m_phi = normalize(cross(WorldUp, m_r)); vec3 m_theta = cross(m_phi, m_r); 
    vec4 e1 = vec4(m_r, 0.0); e1 += dot(e1, U_down) * U_up; vec4 e1_d = LowerIndex(e1, geo); e1 /= sqrt(max(1e-9, dot(e1, e1_d))); e1_d /= sqrt(max(1e-9, dot(e1, e1_d)));
    vec4 e2 = vec4(m_theta, 0.0); e2 += dot(e2, U_down) * U_up; e2 -= dot(e2, e1_d) * e1; vec4 e2_d = LowerIndex(e2, geo); e2 /= sqrt(max(1e-9, dot(e2, e2_d))); e2_d /= sqrt(max(1e-9, dot(e2, e2_d)));
    vec4 e3 = vec4(m_phi, 0.0); e3 += dot(e3, U_down) * U_up; e3 -= dot(e3, e1_d) * e1; e3 -= dot(e3, e2_d) * e2; vec4 e3_d = LowerIndex(e3, geo); e3 /= sqrt(max(1e-9, dot(e3, e3_d)));

    vec3 p_local = vec3(dot(P_cov, e1), dot(P_cov, e2), dot(P_cov, e3)); vec3 local_dir = normalize(p_local); 
    float valid_r = (abs(norm_sq) < 1e-4) ? 1.0 : 0.0;
    return vec3(valid_r, local_dir.x * 0.5 + 0.5, local_dir.y * 0.5 + 0.5);
}

void transformKerrSchild_YSpin(inout vec4 X, in float r_sign, inout vec4 P, float M, float a, float Q, bool out_to_in) {
    float x = X.x, y = X.y, z = X.z, t = X.w;
    float px = P.x, py = P.y, pz = P.z, pt = P.w;
    float a2 = a * a; float M2 = M * M; float Q2 = Q * Q;

    float R2 = x*x + y*y + z*z; float u = R2 - a2; float v = 4.0 * a2 * y * y; 
    float r2; if (u >= 0.0) r2 = 0.5 * (u + sqrt(u*u + v)); else r2 = 0.5 * v / max(1e-20, sqrt(u*u + v) - u);
    float r = r_sign * sqrt(max(r2, 0.0));

    float Delta = r*r - 2.0*M*r + a2 + Q2;
    float safe_Delta = sign(Delta) * max(abs(Delta), 1e-16); if (safe_Delta == 0.0) safe_Delta = 1e-16;

    float r3 = r * r * r; float D = r3 * r + a2 * y * y; float safe_D = max(D, 1e-12);

    vec3 grad_r = vec3(r3 * x / safe_D, r * (r*r + a2) * y / safe_D, r3 * z / safe_D);

    float delta_disc = M2 - a2 - Q2; float F_r = 0.0; float g_r = 0.0; float abs_Delta_safe = max(abs(Delta), 1e-16);

    if (delta_disc > 1e-16) {
        float K = sqrt(delta_disc); float r_plus = M + K; float r_minus = M - K;
        float frac = abs(r - r_plus) / max(abs(r - r_minus), 1e-16);
        F_r = 2.0 * M * log(abs_Delta_safe) + ((2.0 * M2 - Q2) / K) * log(max(frac, 1e-16));
        g_r = (a / K) * log(max(frac, 1e-16));
    } else if (delta_disc < -1e-16) {
        float K = sqrt(-delta_disc); float atan_arg = atan((r - M) / K);
        F_r = 2.0 * M * log(abs_Delta_safe) + (2.0 * (2.0 * M2 - Q2) / K) * atan_arg;
        g_r = (2.0 * a / K) * atan_arg;
    } else {
        float rM = r - M; float safe_rM = sign(rM) * max(abs(rM), 1e-16); if (safe_rM == 0.0) safe_rM = 1e-16;
        F_r = 4.0 * M * log(max(abs(rM), 1e-16)) - 2.0 * (2.0 * M2 - Q2) / safe_rM;
        g_r = -2.0 * a / safe_rM;
    }
    g_r += 2.0 * atan(a, r); 
    
    float F_prime = 2.0 * (2.0 * M * r - Q2) / safe_Delta;
    float g_prime = 2.0 * a / safe_Delta - 2.0 * a / (r * r + a * a);
    float Ly = z * px - x * pz; 
    float K_p = F_prime * pt + g_prime * Ly;
    float dir = out_to_in ? -1.0 : 1.0; 
    
    float angle = -dir * g_r; float time_shift = -dir * F_r;
    vec3 P_tilde = vec3(px, py, pz) + dir * grad_r * K_p;

    float cos_a = cos(angle); float sin_a = sin(angle);
    X.x = x * cos_a + z * sin_a; X.y = y; X.z = z * cos_a - x * sin_a; X.w = t + time_shift;
    P.x = P_tilde.z * sin_a + P_tilde.x * cos_a; P.y = P_tilde.y; P.z = - P_tilde.x * sin_a + P_tilde.z * cos_a; P.w = pt;
}

vec2 GetWalkerPenrose(vec4 X, vec4 P_cov, vec4 F_cov, float Physicala, float PhysicalQ, float r) {
    if (abs(r) < 1e-6) return vec2(0.0);
    float a = Physicala; float Q = PhysicalQ; float a2 = a * a; float r2 = r * r; float r2a2 = r2 + a2; float sqrt_r2a2 = sqrt(r2a2);
    float x = X.x, y = X.y, z = X.z;
    float R2 = x * x + z * z; float R = sqrt(R2);
    float sinTheta = R / sqrt_r2a2; float cosTheta = clamp(y / r, -1.0, 1.0); float sinTheta2 = sinTheta * sinTheta;
    bool onAxis = (R < 1e-12);   
    float Delta = r2 - r + a2 + Q * Q; float Sigma = r2 + a2 * cosTheta * cosTheta;
    float invSigma = 1.0 / max(1e-20, Sigma); float invDelta = 1.0 / max(1e-20, Delta);

    float P_t = P_cov.w; float P_x = P_cov.x, P_y = P_cov.y, P_z = P_cov.z;
    float P_r_BL = (r2a2) * invDelta * P_t + (x * r / r2a2) * P_x + (y / r) * P_y + (z * r / r2a2) * P_z;
    float P_phi_BL = x * P_z - z * P_x;
    float P_theta_BL = onAxis ? 0.0 : (cosTheta * sqrt_r2a2 * ((x * P_x + z * P_z) / R) - r * sinTheta * P_y);

    float f_t = F_cov.w; float f_x = F_cov.x, f_y = F_cov.y, f_z = F_cov.z;
    float f_r_BL = (r2a2) * invDelta * f_t + (x * r / r2a2) * f_x + (y / r) * f_y + (z * r / r2a2) * f_z;
    float f_phi_BL = x * f_z - z * f_x;
    float f_theta_BL = onAxis ? 0.0 : (cosTheta * sqrt_r2a2 * ((x * f_x + z * f_z) / R) - r * sinTheta * f_y);

    float g_tphi = -a * (r - Q * Q) * invSigma * invDelta; float g_tt = -((r2a2) * (r2a2) - Delta * a2 * sinTheta2) * invSigma * invDelta;
    float g_rr = Delta * invSigma; float g_thth = invSigma;

    float P_t_con = g_tt * P_t + g_tphi * P_phi_BL; float P_r_con = g_rr * P_r_BL; float P_theta_con = g_thth * P_theta_BL;
    float f_t_con = g_tt * f_t + g_tphi * f_phi_BL; float f_r_con = g_rr * f_r_BL; float f_theta_con = g_thth * f_theta_BL;

    float P_phi_s1 = 0.0, P_phi_s2 = 0.0; float f_phi_s1 = 0.0, f_phi_s2 = 0.0;
    if (!onAxis) {
        float invR = 1.0 / R; float common_ = (Delta - a2 * sinTheta2) * invSigma * invDelta;
        P_phi_s2 = sinTheta2 * g_tphi * P_t + common_ * P_phi_BL;
        P_phi_s1 = sinTheta  * g_tphi * P_t + common_ * (sqrt_r2a2 * (x * P_z - z * P_x) * invR);
        f_phi_s2 = sinTheta2 * g_tphi * f_t + common_ * f_phi_BL;
        f_phi_s1 = sinTheta  * g_tphi * f_t + common_ * (sqrt_r2a2 * (x * f_z - z * f_x) * invR);
    }

    float tr = P_t_con * f_r_con - P_r_con * f_t_con;
    float ttheta = P_t_con * f_theta_con - P_theta_con * f_t_con;
    float rphi2 = P_r_con * f_phi_s2 - P_phi_s2 * f_r_con;
    float thetaphi1 = P_theta_con * f_phi_s1 - P_phi_s1 * f_theta_con;

    float K_re = r * tr + a2 * cosTheta * sinTheta * ttheta + a * r * rphi2 + a * (r2a2) * cosTheta * thetaphi1;
    float K_im = a * cosTheta * tr - a * r * sinTheta * ttheta + a2 * cosTheta * rphi2 - r * (r2a2) * thetaphi1;

    return vec2(K_re, K_im);
}

vec2 SolvePolarization(vec2 K_photon, vec2 K_right, vec2 K_up) {
    float det = K_right.x * K_up.y - K_right.y * K_up.x;
    if (abs(det) < 1e-25) return vec2(1.0, 0.0); 
    float inv_det = 1.0 / det;
    float alpha = ( K_up.y * K_photon.x - K_up.x * K_photon.y) * inv_det;
    float beta  = (-K_right.y * K_photon.x + K_right.x * K_photon.y) * inv_det;
    vec2 result = vec2(alpha, beta);
    float mag = length(result);
    return (mag > 1e-19) ? (result / mag) : vec2(1.0, 0.0);
}




struct State { vec4 X; vec4 P; };

// Вторая ЧД. Метрика берётся как сумма двух добавок Керра-Шильда:
// g = eta + f1 l1 l1 + f2 l2 l2. Для далёких друг от друга дыр это хорошее
// приближение (так строят начальные данные двойных в численной ОТО), а уравнения
// луча остаются линейными по каждой добавке. Вторая дыра - Керр со своим спином
// вдоль той же оси y. Её движение за время полёта луча не учитываем.
#define BH2_ON (g_binary == 1)

// Радиус Керра-Шильда для второй дыры (y - ось вращения).
float Bh2Radius(vec3 y, float a) {
    float b = dot(y, y) - a * a;
    return sqrt(max(0.5 * (b + sqrt(b * b + 4.0 * a * a * y.y * y.y)), 1e-8));
}

void Bh2Terms(vec3 X, float fade, out vec3 l2, out float f2, out float r2) {
    vec3 y = X - g_bh2Pos;
    float a = g_bh2Spin;
    r2 = max(Bh2Radius(y, a), 1e-4);
    float ir = 1.0 / (r2 * r2 + a * a);
    l2 = vec3((r2 * y.x - a * y.z) * ir, y.y / r2, (r2 * y.z + a * y.x) * ir);
    f2 = 2.0 * g_bh2Mass * r2 * r2 * r2 / (r2 * r2 * r2 * r2 + a * a * y.y * y.y) * fade;
}

// Вклад второй дыры в уравнения луча (те же формулы, что у главной, но со своими M и a).
void Bh2Deriv(vec4 X, vec4 P, float fade, inout State deriv) {
    vec3 y = X.xyz - g_bh2Pos;
    float a = g_bh2Spin, m = g_bh2Mass;
    float r = max(Bh2Radius(y, a), 1e-4), r2 = r * r;
    float ir = 1.0 / (r2 + a * a);
    float den = r2 * r2 + a * a * y.y * y.y;
    float iden = 1.0 / max(den, 1e-20);
    vec3 l = vec3((r * y.x - a * y.z) * ir, y.y / r, (r * y.z + a * y.x) * ir);
    float f = 2.0 * m * r2 * r * iden * fade;

    vec3 grad_r = vec3(y.x * r2, y.y * (r2 + a * a), y.z * r2) * (r * iden);
    float df_dr = r * (-2.0 * m * r2 * r2 * r + 6.0 * m * a * a * r * y.y * y.y) * iden * iden;
    float df_dy = -(2.0 * m * r2 * r * 2.0 * a * a * y.y) * iden * iden;
    vec3 grad_f = (df_dr * grad_r + vec3(0.0, df_dy, 0.0)) * fade;

    vec3 grad_A = (-2.0 * r * ir) * ir * grad_r;
    vec3 gx = y.x * grad_r; gx.x += r; gx.z -= a;
    vec3 grad_lx = ir * gx + (r * y.x - a * y.z) * grad_A;
    vec3 grad_ly = (r * iden) * vec3(-y.x * y.y, r2 - y.y * y.y, -y.z * y.y);
    vec3 gz = y.z * grad_r; gz.z += r; gz.x += a;
    vec3 grad_lz = ir * gz + (r * y.z + a * y.x) * grad_A;
    vec3 P_grad_l = P.x * grad_lx + P.y * grad_ly + P.z * grad_lz;

    float lp = dot(l, P.xyz) - P.w;           // l_up = (l, -1)
    deriv.X -= f * lp * vec4(l, -1.0);
    deriv.P.xyz += 0.5 * (lp * lp * grad_f + 2.0 * f * lp * P_grad_l);
}

// Тела сцены (звёзды, пульсары...) тоже гнут свет: каждое добавляет к метрике
// свою добавку Керра-Шильда без вращения, f = 2m/r, l = (x - c)/r. Внутрь тела луч
// не заходит (останавливается на поверхности), r снизу ограничен.
#define BODIES_ON (g_bodyN > 0)
void BodyTerm(int i, vec3 X, out vec3 l, out float f) {
    vec3 y = X - g_bodyP[i].xyz;
    float r = max(length(y), 0.7 * g_bodyP[i].w + 1e-4);
    l = y / r;
    f = 2.0 * g_bodyM[i].x / r;
}

// Гнут свет заметно только нейтронные звёзды (R ~ 3 rs). У Солнца отклонение у края
// 1.75 угловой секунды, у белого карлика - доли градуса на самом краю: глазом не видно.
bool gBodyForceOff = false;   // на последнем прямом шаге тела луч не тянут
bool BodyLenses(int i) { int t = int(g_bodyM[i].y + 0.5); return t == 2 || t == 3 || t == 5; }

// Тянет ли тело луч: кольца искажённого неба вокруг нейтронной звезды нужны только рядом с дырой
bool BodyPulls(int i) { return BodyLenses(i) && (g_bodyLens == 1 || g_bodyM[i].y > 4.5); }

void BodiesDeriv(vec4 X, vec4 P, inout State deriv) {
    for (int i = 0; i < g_bodyN; i++) {
        if (!BodyPulls(i)) continue;
        vec3 y = X.xyz - g_bodyP[i].xyz;
        float r = max(length(y), 0.7 * g_bodyP[i].w + 1e-4);
        float m = g_bodyM[i].x;
        vec3 l = y / r;
        float f = 2.0 * m / r;
        vec3 grad_f = -2.0 * m / (r * r) * l;
        float lpS = dot(l, P.xyz);
        vec3 P_grad_l = (P.xyz - lpS * l) / r;
        float lp = lpS - P.w;
        deriv.X -= f * lp * vec4(l, -1.0);
        deriv.P.xyz += 0.5 * (lp * lp * grad_f + 2.0 * f * lp * P_grad_l);
    }
}

void ApplyHamiltonianCorrection(inout vec4 P, vec4 X, float E, float PhysicalSpinA, float PhysicalQ, float fade, float r_sign, bool isOutgoing) {
    P.w = -E; vec3 p = P.xyz;    
    KerrGeometry geo; ComputeGeometryScalars(X.xyz, PhysicalSpinA, PhysicalQ, fade, r_sign, isOutgoing, geo);
    float L_dot_p_s = dot(geo.l_up.xyz, p); float Pt = P.w; 
    float p2 = dot(p, p);
    float Coeff_A = p2 - geo.f * L_dot_p_s * L_dot_p_s;
    float Coeff_B = 2.0 * geo.f * L_dot_p_s * Pt;
    float Coeff_C = -Pt * Pt * (1.0 + geo.f);
    if (BH2_ON) {
        vec3 l2; float f2, r2; Bh2Terms(X.xyz, fade, l2, f2, r2);
        float L2 = dot(l2, p);
        Coeff_A -= f2 * L2 * L2;
        Coeff_B += 2.0 * f2 * L2 * Pt;
        Coeff_C -= Pt * Pt * f2;
    }
    for (int i = 0; i < g_bodyN; i++) {
        if (!BodyPulls(i)) continue;
        vec3 lb; float fb; BodyTerm(i, X.xyz, lb, fb);
        float Lb = dot(lb, p);
        Coeff_A -= fb * Lb * Lb;
        Coeff_B += 2.0 * fb * Lb * Pt;
        Coeff_C -= Pt * Pt * fb;
    }
    float disc = Coeff_B * Coeff_B - 4.0 * Coeff_A * Coeff_C;
    if (disc >= 0.0) {
        float sqrtDisc = sqrt(disc); float denom = 2.0 * Coeff_A;
        if (abs(denom) > 1e-9) {
            float k1 = (-Coeff_B + sqrtDisc) / denom; float k2 = (-Coeff_B - sqrtDisc) / denom;
            float k = (abs(k1 - 1.0) < abs(k2 - 1.0)) ? k1 : k2;
            P.xyz *= mix(k, 1.0, clamp(abs(k - 1.0) / 0.1 - 1.0, 0.0, 1.0));
        }
    }
}

State GetDerivativesAnalytic(State S, float PhysicalSpinA, float PhysicalQ, float fade, bool isOutgoing, inout KerrGeometry geo) {
    State deriv;
    ComputeGeometryGradients(S.X.xyz, PhysicalSpinA, PhysicalQ, fade, geo);
    float l_dot_P = dot(geo.l_up.xyz, S.P.xyz) + geo.l_up.w * S.P.w;
    vec4 P_flat = vec4(S.P.xyz, -S.P.w); 
    deriv.X = P_flat - geo.f * l_dot_P * geo.l_up;
    vec3 grad_A = (-2.0 * geo.r * geo.inv_r2_a2) * geo.inv_r2_a2 * geo.grad_r;
    float dirSign = isOutgoing ? -1.0 : 1.0;
    float rx_az = dirSign * geo.r * S.X.x - PhysicalSpinA * S.X.z;
    float rz_ax = dirSign * geo.r * S.X.z + PhysicalSpinA * S.X.x;
    vec3 d_num_lx = dirSign * S.X.x * geo.grad_r; d_num_lx.x += dirSign * geo.r; d_num_lx.z -= PhysicalSpinA;
    vec3 grad_lx = geo.inv_r2_a2 * d_num_lx + rx_az * grad_A;
    vec3 grad_ly = dirSign * (geo.r * geo.inv_den_f) * vec3(-S.X.x * S.X.y, geo.r2 - S.X.y * S.X.y, -S.X.z * S.X.y);
    vec3 d_num_lz = dirSign * S.X.z * geo.grad_r; d_num_lz.z += dirSign * geo.r; d_num_lz.x += PhysicalSpinA;
    vec3 grad_lz = geo.inv_r2_a2 * d_num_lz + rz_ax * grad_A;
    vec3 P_dot_grad_l = S.P.x * grad_lx + S.P.y * grad_ly + S.P.z * grad_lz;
    vec3 Force = 0.5 * ( (l_dot_P * l_dot_P) * geo.grad_f + (2.0 * geo.f * l_dot_P) * P_dot_grad_l );
    deriv.P = vec4(Force, 0.0); 
    if (BH2_ON) Bh2Deriv(S.X, S.P, fade, deriv);
    if (BODIES_ON && !gBodyForceOff) BodiesDeriv(S.X, S.P, deriv);
    return deriv;
}

float GetIntermediateSign(vec4 StartX, vec4 CurrentX, float CurrentSign, float PhysicalSpinA) {
    if (StartX.y * CurrentX.y < 0.0) {
        float t = StartX.y / (StartX.y - CurrentX.y);
        float rho_cross = length(mix(StartX.xz, CurrentX.xz, t));
        if (rho_cross < abs(PhysicalSpinA)) return -CurrentSign;
    }
    return CurrentSign;
}

void StepGeodesicRK4_Optimized(inout vec4 X, inout vec4 P, float E, float dt, float PhysicalSpinA, float PhysicalQ, float fade, float r_sign, bool isOutgoing, KerrGeometry geo0, State k1) {
    State s0; s0.X = X; s0.P = P;
    State s1; s1.X = s0.X + 0.5 * dt * k1.X; s1.P = s0.P + 0.5 * dt * k1.P;
    float sign1 = GetIntermediateSign(s0.X, s1.X, r_sign, PhysicalSpinA);
    KerrGeometry geo1; ComputeGeometryScalars(s1.X.xyz, PhysicalSpinA, PhysicalQ, fade, sign1, isOutgoing, geo1);
    State k2 = GetDerivativesAnalytic(s1, PhysicalSpinA, PhysicalQ, fade, isOutgoing, geo1);
    
    State s2; s2.X = s0.X + 0.5 * dt * k2.X; s2.P = s0.P + 0.5 * dt * k2.P;
    float sign2 = GetIntermediateSign(s0.X, s2.X, r_sign, PhysicalSpinA);
    KerrGeometry geo2; ComputeGeometryScalars(s2.X.xyz, PhysicalSpinA, PhysicalQ, fade, sign2, isOutgoing, geo2);
    State k3 = GetDerivativesAnalytic(s2, PhysicalSpinA, PhysicalQ, fade, isOutgoing, geo2);
    
    State s3; s3.X = s0.X + dt * k3.X; s3.P = s0.P + dt * k3.P;
    float sign3 = GetIntermediateSign(s0.X, s3.X, r_sign, PhysicalSpinA);
    KerrGeometry geo3; ComputeGeometryScalars(s3.X.xyz, PhysicalSpinA, PhysicalQ, fade, sign3, isOutgoing, geo3);
    State k4 = GetDerivativesAnalytic(s3, PhysicalSpinA, PhysicalQ, fade, isOutgoing, geo3);
    
    vec4 finalX = s0.X + (dt / 6.0) * (k1.X + 2.0 * k2.X + 2.0 * k3.X + k4.X);
    vec4 finalP = s0.P + (dt / 6.0) * (k1.P + 2.0 * k2.P + 2.0 * k3.P + k4.P);
    
    float finalSign = GetIntermediateSign(s0.X, finalX, r_sign, PhysicalSpinA);
    if(finalSign > 0.0) ApplyHamiltonianCorrection(finalP, finalX, E, PhysicalSpinA, PhysicalQ, fade, finalSign, isOutgoing);
    X = finalX; P = finalP;
}





float HazeNoise01(vec3 p) { return PerlinNoise(p) * 0.5 + 0.5; }
float GetBaseNoise(vec3 p) {
    float baseScale = HAZE_SCALE * 0.4; vec3 pos = p * baseScale;
    const mat3 rotNoise = mat3(0.80, 0.60, 0.00, -0.48, 0.64, 0.60, -0.36, 0.48, -0.80);
    pos = rotNoise * pos;
    return HazeNoise01(pos) * 0.6 + HazeNoise01(pos * 3.0 + vec3(13.5, -2.4, 4.1)) * 0.4; 
}
float GetDiskHazeMask(vec3 pos_Rg, float InterRadius, float OuterRadius, float Thin, float Hopper) {
    float r = length(pos_Rg.xz); float y = abs(pos_Rg.y);
    float boundaryY = max(0.2, (Thin + max(0.0, (r - 3.0) * Hopper)) * HAZE_LAYER_THICKNESS);
    return (1.0 - smoothstep(boundaryY * 0.5, boundaryY * 1.5, y)) * smoothstep(InterRadius * 0.3, InterRadius * 0.8, r) * (1.0 - smoothstep(OuterRadius * HAZE_RADIAL_EXPAND * 0.75, OuterRadius * HAZE_RADIAL_EXPAND, r));
}
float GetJetHazeMask(vec3 pos_Rg, float InterRadius, float OuterRadius) {
    float r = length(pos_Rg.xz); float y = abs(pos_Rg.y);
    float maxJetRadius = max(sqrt(2.0 * InterRadius * InterRadius + 0.03 * 0.03 * y * y), 1.3 * InterRadius + 0.25 * y) * 1.2;
    return (1.0 - smoothstep(maxJetRadius * 0.8, maxJetRadius * 1.1, r)) * (1.0 - smoothstep(OuterRadius * 0.8 * 0.75, OuterRadius * 0.8 * 1.0, y)) * smoothstep(InterRadius * 0.5, InterRadius * 1.5, y);
}
bool IsInHazeBoundingVolume(vec3 pos, float probeDist, float OuterRadius) {
    return (length(pos) <= OuterRadius * 1.2 + probeDist);
}
vec3 GetHazeForce(vec3 pos_Rg, float time, float PhysicalSpinA, float PhysicalQ, float InterRadius, float OuterRadius, float Thin, float Hopper, float AccretionRate) {
    float dFactorAbs = clamp(log(HAZE_DISK_DENSITY_REF/20.0) / 2.302585, 0.0, 1.0);
    float dFactorRel = (HAZE_JET_DENSITY_REF > 1e-20) ? clamp(log(HAZE_DISK_DENSITY_REF/HAZE_JET_DENSITY_REF) / 2.302585, 0.0, 1.0) : 1.0;
    float diskHazeStrength = dFactorAbs * dFactorRel;
    float jetHazeStrength = (AccretionRate >= 1e-6) ? clamp((log(AccretionRate) - log(1e-6)) / (log(1.0) - log(1e-6)), 0.0, 1.0) : 0.0;

    if (diskHazeStrength <= 0.001 && jetHazeStrength <= 0.001) return vec3(0.0);

    vec3 totalForce = vec3(0.0); float eps = 0.1;
    float rotSpeedBase = 100.0 * HAZE_ROT_SPEED * g_diskRotSpeed; float jetSpeedBase = 50.0 * HAZE_FLOW_SPEED;
    float ReferenceOmega = GetKeplerianAngularVelocity(6.0 * iBhSize, iBhSize, PhysicalSpinA, PhysicalQ);
    float AdaptiveFrequency = max(abs(ReferenceOmega * rotSpeedBase) / (2.0 * kPi * 5.14), 0.1);
    float flowTime = time * AdaptiveFrequency;
    
    float phase1 = fract(flowTime); float phase2 = fract(flowTime + 0.5);
    float weight1 = 1.0 - abs(2.0 * phase1 - 1.0); float weight2 = 1.0 - abs(2.0 * phase2 - 1.0);
    bool doLayer1 = weight1 > 0.05; bool doLayer2 = weight2 > 0.05;
    float wTotal = (doLayer1 ? weight1 : 0.0) + (doLayer2 ? weight2 : 0.0);
    float w1_norm = (doLayer1 && wTotal > 0.0) ? (weight1 / wTotal) : 0.0;
    float w2_norm = (doLayer2 && wTotal > 0.0) ? (weight2 / wTotal) : 0.0;
    float t_offset1 = phase1 - 0.5; float t_offset2 = phase2 - 0.5;
    
    if (diskHazeStrength > 0.001) {
        float maskDisk = GetDiskHazeMask(pos_Rg, InterRadius, OuterRadius, Thin, Hopper);
        if (maskDisk > 0.001) {
            float omega = GetKeplerianAngularVelocity(length(pos_Rg.xz), iBhSize, PhysicalSpinA, PhysicalQ);
            vec3 gradWorldCombined = vec3(0.0); float valCombined = 0.0;
            if (doLayer1) {
                float angle1 = omega * rotSpeedBase * t_offset1; float c1 = cos(angle1); float s1 = sin(angle1);
                vec3 pos1 = vec3(pos_Rg.x * c1 - pos_Rg.z * s1, pos_Rg.y, pos_Rg.x * s1 + pos_Rg.z * c1);
                float val1 = GetBaseNoise(pos1); vec3 grad1 = vec3(GetBaseNoise(pos1 + vec3(eps, 0.0, 0.0)) - val1, GetBaseNoise(pos1 + vec3(0.0, eps, 0.0)) - val1, GetBaseNoise(pos1 + vec3(0.0, 0.0, eps)) - val1);
                gradWorldCombined += vec3(grad1.x * c1 + grad1.z * s1, grad1.y, -grad1.x * s1 + grad1.z * c1) * w1_norm; valCombined += val1 * w1_norm;
            }
            if (doLayer2) {
                float angle2 = omega * rotSpeedBase * t_offset2; float c2 = cos(angle2); float s2 = sin(angle2);
                vec3 pos2 = vec3(pos_Rg.x * c2 - pos_Rg.z * s2, pos_Rg.y, pos_Rg.x * s2 + pos_Rg.z * c2);
                float val2 = GetBaseNoise(pos2); vec3 grad2 = vec3(GetBaseNoise(pos2 + vec3(eps, 0.0, 0.0)) - val2, GetBaseNoise(pos2 + vec3(0.0, eps, 0.0)) - val2, GetBaseNoise(pos2 + vec3(0.0, 0.0, eps)) - val2);
                gradWorldCombined += vec3(grad2.x * c2 + grad2.z * s2, grad2.y, -grad2.x * s2 + grad2.z * c2) * w2_norm; valCombined += val2 * w2_norm;
            }
            totalForce += gradWorldCombined * maskDisk * pow(max(0.0, valCombined - HAZE_DENSITY_THRESHOLD) / (1.0 - HAZE_DENSITY_THRESHOLD), 1.5) * diskHazeStrength;
        }
    }

    if (jetHazeStrength > 0.001) {
        float maskJet = GetJetHazeMask(pos_Rg, InterRadius, OuterRadius);
        if (maskJet > 0.001) {
            float v_jet_mag = 0.9; vec3 gradCombined = vec3(0.0); float valCombined = 0.0;
            if (doLayer1) {
                vec3 pos1 = pos_Rg; pos1.y -= sign(pos_Rg.y) * v_jet_mag * jetSpeedBase * t_offset1;
                float val1 = GetBaseNoise(pos1); vec3 grad1 = vec3(GetBaseNoise(pos1 + vec3(eps, 0.0, 0.0)) - val1, GetBaseNoise(pos1 + vec3(0.0, eps, 0.0)) - val1, GetBaseNoise(pos1 + vec3(0.0, 0.0, eps)) - val1);
                gradCombined += grad1 * w1_norm; valCombined += val1 * w1_norm;
            }
            if (doLayer2) {
                vec3 pos2 = pos_Rg; pos2.y -= sign(pos_Rg.y) * v_jet_mag * jetSpeedBase * t_offset2;
                float val2 = GetBaseNoise(pos2); vec3 grad2 = vec3(GetBaseNoise(pos2 + vec3(eps, 0.0, 0.0)) - val2, GetBaseNoise(pos2 + vec3(0.0, eps, 0.0)) - val2, GetBaseNoise(pos2 + vec3(0.0, 0.0, eps)) - val2);
                gradCombined += grad2 * w2_norm; valCombined += val2 * w2_norm;
            }
            totalForce += gradCombined * maskJet * pow(max(0.0, valCombined - 0.3 - 0.7*HAZE_DENSITY_THRESHOLD) / clamp(1.0 - 0.3 - 0.7*HAZE_DENSITY_THRESHOLD, 0.0, 1.0), 1.5) * jetHazeStrength;
        }
    }
    return totalForce;
}

// Множитель времени диска. У второй дыры её диск считается в её собственных единицах
// (координаты делятся на отношение масс), там и время идёт быстрее во столько же раз.
float gDiskTimeMul = 1.0;
vec3 gDiskTint = vec3(1.0);

// Доплер цветом (по желанию): сторона, где газ летит к нам, синеет, обратная краснеет.
// g - во сколько раз частота у нас выше, чем у газа.
float gDiskArgG = 0.0, gDiskInG = 1.0, gDiskOutG = 10.0, gDiskZExpG = 1.0;
vec3 DopplerTint(float g);
// Газ звезды, подходя к диску, принимает его цвет: та же температура по радиусу,
// тот же оттенок и доплер, что у диска. Яркость оставляем свою - меняется только цвет.
vec3 GasToDisk(vec3 col, float r, float g) {
    if (gDiskArgG <= 0.0) return col;
    float w = smoothstep(gDiskOutG * 1.25, gDiskOutG * 0.45, r);
    if (w <= 0.0) return col;
    float rr = max(r, gDiskInG * 1.05);
    float Td = pow(gDiskArgG * pow(1.0 / rr, 3.0) * max(1.0 - sqrt(gDiskInG / rr), 1e-6), 0.25) * pow(max(g, 1e-3), gDiskZExpG);
    vec3 dc = KelvinToRgb(Td) * g_iDiskColor * DopplerTint(g);
    vec3 lw = vec3(0.2126, 0.7152, 0.0722);
    float l0 = dot(col, lw), l1 = max(dot(dc, lw), 1e-6);
    return mix(col, dc * (l0 / l1), w);
}
vec3 DopplerTint(float g) {
    if (g_dopplerColor <= 0.0) return vec3(1.0);
    float s = clamp(abs(log2(max(g, 1e-3))) * 1.6, 0.0, 1.0) * g_dopplerColor;
    vec3 c = g >= 1.0 ? vec3(0.45, 0.68, 1.45) : vec3(1.45, 0.62, 0.32);
    return mix(vec3(1.0), c, s);
}

vec4 DiskColor(vec4 BaseColor, vec4 RayPos, vec4 LastRayPos, vec4 iP_cov, vec4 lastiP_cov, float iE_obs,
               float InterRadius, float OuterRadius, float Thin, float Hopper, float Brightmut, float Darkmut, float Reddening, float Saturation, float DiskTemperatureArgument,
               float BlackbodyIntensityExponent, float RedShiftColorExponent, float RedShiftIntensityExponent,
               float PeakTemperature, float ShiftMax, float PhysicalSpinA, float PhysicalQ, bool isoutgoing,
               float ThetaInShell, inout float RayMarchPhase, vec2 WP_CamX, vec2 WP_CamY, inout vec2 StokesQU) 
{
    vec4 CurrentResult = BaseColor;
    float MaxDiskHalfHeight = Thin + max(0.0, Hopper * OuterRadius) + 2.0; 
    if ((LastRayPos.y > MaxDiskHalfHeight && RayPos.y > MaxDiskHalfHeight) || (LastRayPos.y < -MaxDiskHalfHeight && RayPos.y < -MaxDiskHalfHeight)) return BaseColor;

    vec2 P0 = LastRayPos.xz; vec2 P1 = RayPos.xz; vec2 V = P1 - P0; float LenSq = dot(V, V);
    vec2 ClosestPoint = P0 + V * ((LenSq > 1e-8) ? clamp(-dot(P0, V) / LenSq, 0.0, 1.0) : 0.0);
    if (dot(ClosestPoint, ClosestPoint) > (OuterRadius * 1.1) * (OuterRadius * 1.1)) return BaseColor;

    vec3 StartPos = LastRayPos.xyz; vec3 EndPos = RayPos.xyz; vec3 ChordDelta = EndPos - StartPos;
    vec3 ChordDir = length(ChordDelta) > 1e-8 ? normalize(ChordDelta) : vec3(0.0, 1.0, 0.0);

    
    vec3 MidPos = 0.5 * (StartPos + EndPos);
    KerrGeometry geo_mid; ComputeGeometryScalars(MidPos, PhysicalSpinA, PhysicalQ, 1.0, 1.0, isoutgoing, geo_mid);
    float proper_dist = sqrt(max(1e-9, dot(ChordDelta, ChordDelta) + geo_mid.f * pow(dot(geo_mid.l_down.xyz, ChordDelta), 2.0)));

    if (max(KerrSchildRadius(StartPos, PhysicalSpinA, 1.0), KerrSchildRadius(EndPos, PhysicalSpinA, 1.0)) < InterRadius * 0.9) return BaseColor;

    float TotalDist = proper_dist; float TraveledDist = 0.0;
    int SafetyLoopCount = 0; const int MaxLoops = 600;   // у голой сингулярности длина по метрике огромная - без предела видеокарта зависала

    while (TraveledDist < TotalDist && SafetyLoopCount < MaxLoops) {
        if (CurrentResult.a > 0.99) break; SafetyLoopCount++;

        vec3 CurrentPos = mix(StartPos, EndPos, clamp(TraveledDist / max(1e-9, TotalDist), 0.0, 1.0));
        float DistanceToBlackHole = length(CurrentPos); 
        float SmallStepBoundary = max(OuterRadius, 12.0); float StepSize = 1.0; 
        
        StepSize *= 0.15 + 0.25 * min(max(0.0, 0.5 * (0.5 * DistanceToBlackHole / max(10.0 , SmallStepBoundary) - 1.0)), 1.0);
        if ((DistanceToBlackHole) >= 2.0 * SmallStepBoundary) StepSize *= DistanceToBlackHole;
        else if ((DistanceToBlackHole) >= 1.0 * SmallStepBoundary) StepSize *= ((1.0 + 0.25 * max(DistanceToBlackHole - 12.0, 0.0)) * (2.0 * SmallStepBoundary - DistanceToBlackHole) + DistanceToBlackHole * (DistanceToBlackHole - SmallStepBoundary)) / SmallStepBoundary;
        else StepSize *= min(1.0 + 0.25 * max(DistanceToBlackHole - 12.0, 0.0), DistanceToBlackHole);
        // шаг выборки в объёме: x1.8 почти не меняет картинку (фаза шага случайная и
        // кадры накапливаются), а стоит вдвое дешевле; ползунок качества его уменьшает
        StepSize = max(0.01, StepSize * VOLUME_STEP_SCALE); 
        {   // над диском, под ним и за краем пусто: идём сразу несколькими шагами, фаза шага та же
            float void_ = max((abs(CurrentPos.y) - 1.5 * (Thin + max(0.0, length(CurrentPos.xz) - 3.0) * Hopper)) / (1.0 + 1.5 * Hopper), DistanceToBlackHole - OuterRadius - 0.6);
            StepSize *= max(1.0, floor(0.95 * void_ / StepSize));
        }

        float DistToNextSample = RayMarchPhase * StepSize;
        float NextTarget = min(TotalDist, TraveledDist + DistToNextSample);

        vec3 PosPrev = mix(StartPos, EndPos, clamp(TraveledDist / max(1e-9, TotalDist), 0.0, 1.0));
        vec3 PosNext = mix(StartPos, EndPos, clamp(NextTarget / max(1e-9, TotalDist), 0.0, 1.0));

        bool crossed = (PosPrev.y * PosNext.y < 0.0); bool shouldSample = false; vec3 SamplePos = PosNext; crossed = false;

        if (crossed) {
            float t_cross = abs(PosPrev.y) / max(1e-9, abs(PosPrev.y) + abs(PosNext.y));
            vec3 CPoint = mix(PosPrev, PosNext, t_cross);
            SamplePos = CPoint + min(Thin, length(CPoint - PosPrev)) * ChordDir * (-1.0 + 2.0 * RandomStep(10000.0 * (CPoint.zx / OuterRadius), fract(iTime * 1.0 + 0.5)));
            shouldSample = true; RayMarchPhase = 1.0; TraveledDist = NextTarget; 
        } else {
            if (NextTarget < TotalDist) { shouldSample = true; RayMarchPhase = 1.0; TraveledDist = NextTarget; }
            else { RayMarchPhase = max(0.0, RayMarchPhase - (TotalDist - TraveledDist) / StepSize); TraveledDist = TotalDist; }
        }

        if (shouldSample) {
            float TimeInterpolant = min(1.0, TraveledDist / max(1e-9, TotalDist));
            vec4 Sample_X = vec4(SamplePos, mix(LastRayPos.w, RayPos.w, TimeInterpolant));
            vec4 Sample_P_cov = mix(lastiP_cov, iP_cov, TimeInterpolant);
            
            if (isoutgoing) transformKerrSchild_YSpin(Sample_X, 1.0, Sample_P_cov, 0.5, PhysicalSpinA, PhysicalQ, true);
            SamplePos = Sample_X.xyz; float EmissionTime = iBlackHoleTime * gDiskTimeMul + Sample_X.w;

            float PosR = KerrSchildRadius(SamplePos, PhysicalSpinA, 1.0); float PosY = SamplePos.y;
            float GeometricThin = Thin + max(0.0, (length(SamplePos.xz) - 3.0) * Hopper);
            float InnerCloudBound = max(GeometricThin, Thin * 1.0) * max(0.0, 1.0 - 5.0 * pow((PosR - InterRadius) / min(OuterRadius - InterRadius, 12.0), 2.0));
            
            if (abs(PosY) < max(GeometricThin * 1.5, max(0.0, InnerCloudBound)) && PosR < OuterRadius && PosR > InterRadius) {
                 KerrGeometry geo_emit; ComputeGeometryScalars(SamplePos, PhysicalSpinA, PhysicalQ, 1.0, 1.0, false, geo_emit);
                 vec3 local_Dir = normalize(RaiseIndex(Sample_P_cov, geo_emit).xyz);

                 float NoiseLevel = max(0.0, 2.0 - 0.6 * GeometricThin);
                 float x = (PosR - InterRadius) / max(1e-6, OuterRadius - InterRadius); float a_param = max(1.0, (OuterRadius - InterRadius) / 10.0);
                 float EffectiveRadius = (a_param == 1.0) ? x : (-1.0 + sqrt(max(0.0, 1.0 + 4.0 * a_param * a_param * x - 4.0 * x * a_param))) / (2.0 * a_param - 2.0);
                 float DenAndThiFactor = Shape(EffectiveRadius, 0.9, 1.5);
                 // Неровности толщины крутятся целиком со скоростью орбиты на 6 Rs, без сноса к центру.
                 vec2 ThickXZ = RotateXZ(SamplePos.xz, GetKeplerianAngularVelocity(6.0, 1.0, PhysicalSpinA, PhysicalQ) * EmissionTime);
                 float PosLogTheta_ForThick = Vec2ToTheta(ThickXZ.yx, vec2(cos(-2.0 * log(max(1e-6, PosR))), sin(-2.0 * log(max(1e-6, PosR)))));
                 float PerturbedThickness = max(1e-6, GeometricThin * DenAndThiFactor * (0.4 + 0.6 * clamp(GeometricThin - 0.5, 0.0, 2.5) / 2.5 + (1.0 - (0.4 + 0.6 * clamp(GeometricThin - 0.5, 0.0, 2.5) / 2.5)) * SoftSaturate(GenerateAccretionDiskNoise(vec3(1.5 * PosLogTheta_ForThick, PosR, 0.0), -0.7 + NoiseLevel, 1.3 + NoiseLevel, 80.0))));

                 if ((abs(PosY) < PerturbedThickness) || (abs(PosY) < InnerCloudBound)) {
                     float AngularVelocity = GetKeplerianAngularVelocity(max(InterRadius, PosR), 1.0, PhysicalSpinA, PhysicalQ);
                     float u = sqrt(max(1e-6, PosR)); float k_cubed = PhysicalSpinA * 0.70710678; float SpiralTheta;
                     if (abs(k_cubed) < 0.001 * u * u * u) SpiralTheta = -16.9705627 / u * (1.0 - 0.25 * k_cubed * pow(1.0/u, 3.0) + 0.142857 * pow(k_cubed * pow(1.0/u, 3.0), 2.0));
                     else SpiralTheta = (5.6568542 / (sign(k_cubed) * pow(abs(k_cubed), 0.33333333))) * (0.5 * log(max(1e-9, (PosR - (sign(k_cubed) * pow(abs(k_cubed), 0.33333333))*u + pow(sign(k_cubed) * pow(abs(k_cubed), 0.33333333), 2.0)) / max(1e-9, pow(u+(sign(k_cubed) * pow(abs(k_cubed), 0.33333333)), 2.0)))) + 1.7320508 * (atan(2.0*u - (sign(k_cubed) * pow(abs(k_cubed), 0.33333333)), 1.7320508 * (sign(k_cubed) * pow(abs(k_cubed), 0.33333333))) - 1.5707963));
                     float PosLogarithmicTheta = Vec2ToTheta(SamplePos.zx, vec2(cos(-2.0 * log(max(1e-6, PosR))), sin(-2.0 * log(max(1e-6, PosR)))));
                     
                     float inv_r = 1.0 / max(1e-6, PosR);
                     float inv_r2 = inv_r * inv_r;
                     float V_pot = inv_r - (PhysicalQ * PhysicalQ) * inv_r2;
                     
                     float g_tt = -(1.0 - V_pot);
                     float g_tphi = -PhysicalSpinA * V_pot; 
                     float g_phiphi = PosR * PosR + PhysicalSpinA * PhysicalSpinA + PhysicalSpinA * PhysicalSpinA * V_pot;
                     float norm_metric = g_tt + 2.0 * AngularVelocity * g_tphi + AngularVelocity * AngularVelocity * g_phiphi;
                     
                     float min_norm = -0.01; 
                     float u_t = inversesqrt(max(abs(min_norm), -norm_metric));
                     
                     float P_phi = - SamplePos.x * Sample_P_cov.z + SamplePos.z * Sample_P_cov.x;
                     float E_emit = u_t * (iE_obs - AngularVelocity * P_phi);
                     float FreqRatio = 1.0 / max(1e-6, E_emit);
                     float VisionTemperature = pow(DiskTemperatureArgument * pow(1.0 / max(1e-6, PosR), 3.0) * max(1.0 - sqrt(InterRadius / max(1e-6, PosR)), 0.000001), 0.25) * pow(FreqRatio, RedShiftColorExponent); 
                     float BrightWithoutRedshift = (0.05 * min(OuterRadius / 1000.0, 1000.0 / OuterRadius) + 0.55 / exp(5.0 * EffectiveRadius) * mix(0.2 + 0.8 * abs(local_Dir.y), 1.0, clamp(GeometricThin - 0.8, 0.2, 1.0))) * pow(pow(DiskTemperatureArgument * pow(1.0 / max(1e-6, PosR), 3.0) * max(1.0 - sqrt(InterRadius / max(1e-6, PosR)), 0.000001), 0.25) / PeakTemperature, BlackbodyIntensityExponent); 
                     
                     float Density = DenAndThiFactor; vec4 SampleColor = vec4(0.0);

                     if (abs(PosY) < PerturbedThickness) {
                         float Levelmut = 0.91 * log(1.0 + (0.06 / 0.91 * max(0.0, min(1000.0, PosR) - 10.0))); float Conmut = 80.0 * log(1.0 + (0.1 * 0.06 * max(0.0, min(1000000.0, PosR) - 10.0)));
                         // Узор плазмы вращается с кеплеровой скоростью своего радиуса (внутри быстрее).
                         // Два слоя со сдвигом фазы на полцикла: пока один закручивается, второй
                         // проявляется заново, поэтому спираль не наматывается в полосы.
                         SampleColor = vec4(DiskRotatingNoise(SamplePos.xz, PosR, PosY, SpiralTheta, AngularVelocity * pow(max(PosR / InterRadius, 1.0), 0.3), EmissionTime, OuterRadius, NoiseLevel, Levelmut, Conmut));
                         if(PosR > max(0.15379 * OuterRadius, 0.15379 * 64.0)) {
                             float TimeShiftedRadiusTerm = PosR * (4.65114e-6) - 0.1 / 3.0 * EmissionTime;
                             float Spir = (GenerateAccretionDiskNoise(vec3(0.1 * (TimeShiftedRadiusTerm - 0.08 * OuterRadius * PosLogarithmicTheta), 0.1 * PosY, 0.02 * pow(OuterRadius, 0.7) * PosLogarithmicTheta), NoiseLevel + 2.0 - Levelmut, NoiseLevel + 3.0 - Levelmut, 80.0 - Conmut)); 
                             if(PosLogarithmicTheta + kPi < 0.1 * kPi) { Spir *= (PosLogarithmicTheta + kPi) / (0.1 * kPi); Spir += (1.0 - ((PosLogarithmicTheta + kPi) / (0.1 * kPi))) * (GenerateAccretionDiskNoise(vec3(0.1 * (TimeShiftedRadiusTerm - 0.08 * OuterRadius * (PosLogarithmicTheta + 2.0 * kPi)), 0.1 * PosY, 0.02 * pow(OuterRadius, 0.7) * (PosLogarithmicTheta + 2.0 * kPi)), NoiseLevel + 2.0 - Levelmut, NoiseLevel + 3.0 - Levelmut, 80.0 - Conmut)); }
                             SampleColor *= mix(1.0, clamp(0.7 * Spir * 1.5 - 0.5, 0.0, 3.0), 0.5 + 0.5 * max(-1.0, 1.0 - exp(-1.5 * 0.1 * (100.0 * PosR / max(OuterRadius, 64.0) - 20.0))));
                         }
                         Density *= 0.7 * max(0.0, 1.0 - abs(PosY) / PerturbedThickness);
                         SampleColor.xyz *= Density * 1.4 * max(0.0, (0.2 + 2.0 * sqrt(max(0.0, clamp(abs(PosY) / PerturbedThickness, 0.0, 1.0) * clamp(abs(PosY) / PerturbedThickness, 0.0, 1.0) + 0.001))));
                         SampleColor.a *= (Density * Density) / 0.3;
                     }
        
                     SampleColor.xyz *= 1.0 + clamp(iPhotonRingBoost, 0.0, 10.0) * clamp(0.3 * ThetaInShell - 0.1, 0.0, 1.0);
                     VisionTemperature *= 1.0 + clamp(iPhotonRingColorTempBoost, 0.0, 10.0) * clamp(0.3 * ThetaInShell - 0.1, 0.0, 1.0);
                     
                     float InnerCloudTimePhase = kPi / (kPi / max(1e-6, GetKeplerianAngularVelocity(max(3.0, InterRadius), 1.0, PhysicalSpinA, PhysicalQ))) * EmissionTime; 
                     if (abs(PosY) < InnerCloudBound) {
                         float DustIntensity = max(1.0 - pow(PosY / (GeometricThin * max(1.0 - 5.0 * pow((PosR - InterRadius) / min(OuterRadius - InterRadius, 12.0), 2.0), 0.0001)), 2.0), 0.0);
                         if (DustIntensity > 0.0) SampleColor += 0.02 * vec4(vec3(DustIntensity * GenerateAccretionDiskNoise(vec3(1.5 * fract((1.5 * Vec2ToTheta(SamplePos.zx, vec2(cos(0.666666 * InnerCloudTimePhase), sin(0.666666 * InnerCloudTimePhase))) + InnerCloudTimePhase) / 2.0 / kPi) * 2.0 * kPi, PosR, PosY), 0.0, 6.0, 80.0)), 0.2 * DustIntensity * GenerateAccretionDiskNoise(vec3(1.5 * fract((1.5 * Vec2ToTheta(SamplePos.zx, vec2(cos(0.666666 * InnerCloudTimePhase), sin(0.666666 * InnerCloudTimePhase))) + InnerCloudTimePhase) / 2.0 / kPi) * 2.0 * kPi, PosR, PosY), 0.0, 6.0, 80.0)) * sqrt(max(0.0, 1.0001 - local_Dir.y * local_Dir.y));
                     }

                     SampleColor.xyz *= BrightWithoutRedshift * KelvinToRgb(VisionTemperature) * min(pow(FreqRatio, RedShiftIntensityExponent), ShiftMax) * min(1.0, 1.3 * (OuterRadius - PosR) / (OuterRadius - InterRadius)); SampleColor.xyz *= g_iDiskColor * gDiskTint * DopplerTint(FreqRatio); SampleColor.a *= 0.125;
#ifdef g_diskMode
                     { float ew = PosR / OuterRadius + 0.10 * PerlinNoise(vec3(SamplePos.xz * 0.45, 3.0)), eo = smoothstep(1.0, 0.62, ew), ei = smoothstep(0.98, 1.22, PosR / InterRadius);
                       SampleColor.a *= eo * eo * (0.25 + 0.75 * ei); SampleColor.rgb *= (0.35 + 0.65 * eo) * (0.45 + 0.55 * ei); }
#endif
                     float DilutionOuterRadius = mix(min(OuterRadius, 25.0), OuterRadius, smoothstep(6.0, max(0.05*OuterRadius,12.0), PosR));
                     SampleColor *= max(mix(vec4(5.0 / (max(Thin, 0.2) + (Hopper * 0.5) * DilutionOuterRadius)), vec4(vec3(0.3 + 0.7 * 5.0 / (Thin + (Hopper * 0.5) * DilutionOuterRadius)), 1.0), 0.0), mix(vec4(100.0 / DilutionOuterRadius), vec4(vec3(0.3 + 0.7 * 100.0 / DilutionOuterRadius), 1.0), exp(-pow(20.0 * PosR / DilutionOuterRadius, 2.0))));

                     float InnerBrightenFac = mix(3.0,2.0,clamp((OuterRadius - 50.0)/50.0,0.0,1.0));
                     float InnerBrightenRatio = 1.0-clamp(6.0*(PosR - InterRadius) / (OuterRadius - InterRadius),0.0,1.0);
                     InnerBrightenRatio *= InnerBrightenRatio;
                     SampleColor.xyz *= mix(1.0, max(1.0, abs(local_Dir.y) / 0.2), clamp(0.3 - 0.6 * (PerturbedThickness / max(1e-6, Density) - 1.0), 0.0, 0.3)) * (1.0 + 1.2 * max(0.0, max(0.0, min(1.0, 3.0 - 2.0 * Thin)) * min(0.5, 1.0 - 5.0 * Hopper))) * Brightmut * (1.0 + InnerBrightenFac*InnerBrightenRatio);
                     SampleColor.a *= Darkmut * (1.0 + (1.0+InnerBrightenFac)*InnerBrightenRatio);
                     if (u_t * (iE_obs - AngularVelocity * (-SamplePos.x * Sample_P_cov.z + SamplePos.z * Sample_P_cov.x)) < 0.0) {
                         SampleColor.rgb = vec3(max(max(SampleColor.r, SampleColor.g), SampleColor.b) + min(min(SampleColor.r, SampleColor.g), SampleColor.b)) - SampleColor.rgb;
                         if(iWhitehole == 0) SampleColor.rgba = vec4(0.0);
                     }

                     vec4 StepColor = SampleColor * StepSize;

                     if (iPolarization != 0) {
                         vec4 B_up = normalize(vec4(-SamplePos.z, 0.0, SamplePos.x, 0.0)) * cos(-0.7) + normalize(vec4(SamplePos.x, SamplePos.y, SamplePos.z, 0.0)) * sin(-0.7); B_up.w = 0.0;
                         vec4 u_up_fluid = vec4(AngularVelocity * (-SamplePos.z), 0.0, AngularVelocity * SamplePos.x, 1.0) * u_t;
                         vec4 f_down = vec4(det3(u_up_fluid.yzw, RaiseIndex(Sample_P_cov, geo_emit).yzw, B_up.yzw), -det3(u_up_fluid.xzw, RaiseIndex(Sample_P_cov, geo_emit).xzw, B_up.xzw), det3(u_up_fluid.xyw, RaiseIndex(Sample_P_cov, geo_emit).xyw, B_up.xyw), -det3(u_up_fluid.xyz, RaiseIndex(Sample_P_cov, geo_emit).xyz, B_up.xyz));
                         f_down /= sqrt(max(1e-12, abs(dot(RaiseIndex(f_down, geo_emit), f_down))));
                         vec2 ScreenAmps = SolvePolarization(GetWalkerPenrose(vec4(SamplePos, EmissionTime), Sample_P_cov, f_down, PhysicalSpinA, PhysicalQ, PosR), WP_CamX, WP_CamY);
                         float weight = (SampleColor.r + SampleColor.g + SampleColor.b) * StepSize * pow(1.0 - CurrentResult.a, 1.0);
                         StokesQU.x += (ScreenAmps.x * ScreenAmps.x - ScreenAmps.y * ScreenAmps.y) * weight; StokesQU.y += (2.0 * ScreenAmps.x * ScreenAmps.y) * weight;
                     }

                     float aR = 1.0 + Reddening * 0.0; float aG = 1.0 + Reddening * 2.0; float aB = 1.0 + Reddening * 5.0;
                     float Denominator = StepColor.r * pow(1.0 - CurrentResult.a, aR) + StepColor.g * pow(1.0 - CurrentResult.a, aG) + StepColor.b * pow(1.0 - CurrentResult.a, aB);
                     if (Denominator > 0.000001) {
                         float Sum_rgb = (StepColor.r + StepColor.g + StepColor.b) * pow(1.0 - CurrentResult.a, aG);
                         CurrentResult.r += Sum_rgb * StepColor.r * pow(1.0 - CurrentResult.a, aR) / Denominator * pow(3.0 * (Sum_rgb * StepColor.r * pow(1.0 - CurrentResult.a, aR) / Denominator) / ((Sum_rgb * StepColor.r * pow(1.0 - CurrentResult.a, aR) / Denominator) + (Sum_rgb * StepColor.g * pow(1.0 - CurrentResult.a, aG) / Denominator) + (Sum_rgb * StepColor.b * pow(1.0 - CurrentResult.a, aB) / Denominator)), Saturation);
                         CurrentResult.g += Sum_rgb * StepColor.g * pow(1.0 - CurrentResult.a, aG) / Denominator * pow(3.0 * (Sum_rgb * StepColor.g * pow(1.0 - CurrentResult.a, aG) / Denominator) / ((Sum_rgb * StepColor.r * pow(1.0 - CurrentResult.a, aR) / Denominator) + (Sum_rgb * StepColor.g * pow(1.0 - CurrentResult.a, aG) / Denominator) + (Sum_rgb * StepColor.b * pow(1.0 - CurrentResult.a, aB) / Denominator)), Saturation);
                         CurrentResult.b += Sum_rgb * StepColor.b * pow(1.0 - CurrentResult.a, aB) / Denominator * pow(3.0 * (Sum_rgb * StepColor.b * pow(1.0 - CurrentResult.a, aB) / Denominator) / ((Sum_rgb * StepColor.r * pow(1.0 - CurrentResult.a, aR) / Denominator) + (Sum_rgb * StepColor.g * pow(1.0 - CurrentResult.a, aG) / Denominator) + (Sum_rgb * StepColor.b * pow(1.0 - CurrentResult.a, aB) / Denominator)), Saturation);
                     }
                     CurrentResult.a += StepColor.a * (1.0 - CurrentResult.a);
                 }
            }
        }
    }
    return CurrentResult;
}

// Излучение для режима EHT (230 ГГц). На этой частоте светит не тонкий диск, а
// горячий разреженный поток вокруг дыры: он прозрачен, поэтому яркость копится
// вдоль всего луча, и лучи, которые много раз обходят дыру у фотонной сферы,
// собирают больше всего - отсюда кольцо. Модель как в простых RIAF-картинках:
// излучательность ~ r^-4, толщина H/R ~ 0.45, газ крутится медленнее кеплеровского
// (0.75 Omega_K), яркость умножается на g^3 (доплер + гравитационное смещение).
#define EHT_SCALE 200.0
float EhtPoint(vec3 p, vec4 P, float E, float a, float rH) {
    float M = CONST_M;
    float r = KerrSchildRadius(p, a, 1.0);
    if (r < rH * 1.005 || r > 40.0 * M) return 0.0;
    float ct = clamp(p.y / max(r, 1e-4), -1.0, 1.0);
    float s2 = 1.0 - ct * ct;
    // у самого горизонта газ проваливается и редеет - излучение гаснет внутри ~4M
    float x = r / M, xi = 4.5 / x;
    float j = pow(x, -4.0) * exp(-xi * xi) * exp(-ct * ct / (2.0 * 0.35 * 0.35)) * (1.0 - smoothstep(8.0, 14.0, x));

    // метрика Бойера-Линдквиста в точке: нужны только t и phi
    float Sig = r * r + a * a * ct * ct;
    float gtt = -(1.0 - 2.0 * M * r / Sig);
    float gtp = -2.0 * M * a * r * s2 / Sig;
    float gpp = (r * r + a * a + 2.0 * M * a * a * r * s2 / Sig) * s2;
    float om = 0.75 * GetKeplerianAngularVelocity(max(r, 2.0 * M), 2.0 * M, a, 0.0);
    float nrm = gtt + 2.0 * om * gtp + om * om * gpp;
    if (nrm > -0.01) {
        // слишком быстро для этого места (внутри эргосферы) - газ вращается вместе с пространством
        om = -gtp / max(gpp, 1e-6);
        nrm = gtt + om * gtp;
        if (nrm > -1e-4) return 0.0;
    }
    float ut = inversesqrt(-nrm);
    float Pphi = -p.x * P.z + p.z * P.x;
    float g = 1.0 / max(ut * (E - om * Pphi), 1e-3);
    return j * min(g * g * g, 40.0);
}

// Шаг луча длинный, поэтому внутри него берём несколько точек со случайным сдвигом
// (кадры копятся, так что сдвиг усредняется и полос от шагов не остаётся).
float EhtEmission(vec4 X, vec4 LX, vec4 P, float E, float a, float rH, float jit) {
    if (any(isnan(X)) || any(isnan(LX)) || any(isnan(P)) || any(isinf(LX))) return 0.0;
    float ds = length(X.xyz - LX.xyz);
    if (ds < 1e-6 || ds > 50.0) return 0.0;
    float sum = 0.0;
    const int K = 6;
    for (int k = 0; k < K; k++)
        sum += EhtPoint(mix(LX.xyz, X.xyz, (float(k) + jit) / float(K)), P, E, a, rH);
    float v = EHT_SCALE * sum * (ds / CONST_M) / float(K);
    return (isnan(v) || isinf(v)) ? 0.0 : v;
}

// ---------- диск квазара ----------
// Второй режим аккреции: огромный пухлый диск, который расширяется с радиусом, со
// спиральными рукавами и покраснением в пыли. По шейдеру квазара пользователя
// (папка quasar), переведён на нашу метрику: красное смещение - керровское.
vec3 gJetCam = vec3(0.0);     // камера и угол пикселя - чтобы не считать волокна мельче пикселя
float gJetPix = 0.001;
// летящий на нас край диска вчетверо ярче прочего: в сцене жизни звезды пик мягко прижат, чтобы не выгорал
float DopplerRoll(float x) {
#ifdef STAR_LIFE
    return x < 0.8 ? x : 0.8 + 0.55 * (1.0 - exp(-(x - 0.8) / 0.55));
#else
    return x;
#endif
}
vec4 QuasarDisk(vec4 Base, vec4 X, vec4 LastX, vec4 P, vec4 LastP, float E, float Rin, float Rout,
                float SpinA, float Q, bool isoutgoing, inout float Phase) {
    vec4 Res = Base;
    vec3 A = LastX.xyz, B = X.xyz, D = B - A;
    float Len = length(D);
    if (Len < 1e-8 || min(length(A), length(B)) > Rout * 1.05 + Len) return Res;
    float Trav = 0.0;
    for (int it = 0; it < 400; it++) {
        if (Trav >= Len || Res.a > 0.99) break;
        vec3 C = A + D * (Trav / Len);
        float dC = length(C);
        float Step = max(0.02, 0.15 * min(1.0 + 0.25 * max(dC - 12.0, 0.0), dC) * VOLUME_STEP_SCALE / 1.8);
        // над диском и под ним пусто: быстрее идём к слою
        float HalfC = 0.5 * g_diskThick * (8.0 + max(0.0, length(C.xz) - 3.0) * 1.5);
        Step = max(Step * (abs(C.y) < HalfC ? 0.7 : 1.0), 0.4 * (abs(C.y) - HalfC));
        float To = Trav + Phase * Step;
        if (To > Len) { Phase = max(0.0, Phase - (Len - Trav) / Step); break; }
        Trav = To; Phase = 1.0;
        float k = Trav / Len;
        vec4 SX = mix(LastX, X, k), SP = mix(LastP, P, k);
        if (isoutgoing) transformKerrSchild_YSpin(SX, 1.0, SP, 0.5, SpinA, Q, true);
        vec3 p = SX.xyz;
        float r = length(p), y = p.y;
        if (r >= Rout || r <= Rin) continue;
        float Thin = g_diskThick * (8.0 + max(0.0, (length(p.xz) - 3.0) * 1.5)) * (0.5 + 0.5 * exp(-30.0 * pow(r / Rout, 4.0)));
        float Eff;
        if (r < 5.0 + Rin) Eff = 1.0 - (r - Rin) / 9.0 * 0.5;
        else Eff = 1.0 - (0.2777778 + ((r - Rin) / (Rout - Rin) - 5.0 / (Rout - Rin)) / (1.0 - 5.0 / (Rout - Rin)) * 0.2222222);
        float Dens = max(0.0, Shape(Eff, 4.0, 0.9));
        float Thick = 0.5 * Thin * Dens;
        if (abs(y) >= Thick) continue;
#ifdef g_diskMode
        // верх диска - не гладкая крышка, а гряды облаков разной высоты
        float wp = 0.007 * g_diskPhase + 2.0 * log(r); vec2 pp_ = vec2(p.x * cos(wp) - p.z * sin(wp), p.x * sin(wp) + p.z * cos(wp)) / r;
        float hill = PerlinNoise(vec3(pp_ * 1.7, 8.0 * log(r))), hillIn = PerlinNoise(vec3(pp_ * 1.7, 8.0 * log(r) - 0.45));
        Thick *= mix(1.0, 0.80 + 0.45 * hill, smoothstep(0.05, 0.20, r / Rout));
        if (abs(y) >= Thick) continue;
#endif
        float Mix = 1.0 - abs(y) / Thick;
        Dens *= 0.7 * Mix * Dens;

        float tq = iBlackHoleTime * gDiskTimeMul * 0.004 * Rout + SX.w;
        float Spiral = 24.0 / 1.7320508 * atan(sqrt(max(0.6666666 * r - 1.0, 0.0)));
        // спиральный узор вращается целиком, по ходу газа (v = Omega (z,-x)); скорость - из панели
        float wr = 0.007 * g_diskPhase, cw = cos(wr), sw = sin(wr);
        vec2 pz = vec2(p.z * cw + p.x * sw, p.x * cw - p.z * sw);
        float Th = Vec2ToTheta(pz, vec2(cos(-Spiral), sin(-Spiral)));
        float lg = 2.0 * log(r);
        float ThL = Vec2ToTheta(pz, vec2(cos(-lg), sin(-lg)));
        float angK = 0.02 * pow(Rout, 0.7);
        float lv = 0.91 * log(1.0 + 0.0659341 * max(0.0, r - 10.0));
        float ct = 80.0 - 80.0 * log(1.0 + 0.006 * max(0.0, r * min(1.0, 300.0 / Rout) - 10.0));   // у большого диска узор тянется до края
        ct = max(ct, 6.0);
        float rr = r + 0.1 * tq;
        float n = GenerateAccretionDiskNoise(vec3(0.1 * rr, 0.1 * y, angK * Th), 2.0 - lv, 4.0 - lv, ct);
        float seam = (Th + kPi) / (0.1 * kPi);
        if (seam < 1.0) n = mix(GenerateAccretionDiskNoise(vec3(0.1 * rr, 0.1 * y, angK * (Th + 2.0 * kPi)), 2.0 - lv, 4.0 - lv, ct), n, seam);
        if (r > 0.15379 * Rout) {
            float rs = r - 0.0333333 * tq;
            float sp = GenerateAccretionDiskNoise(vec3(0.1 * (rs - 0.08 * Rout * ThL), 0.1 * y, angK * ThL), 2.0 - lv, 3.0 - lv, ct);
            float sm = (ThL + kPi) / (0.1 * kPi);
            if (sm < 1.0) sp = mix(GenerateAccretionDiskNoise(vec3(0.1 * (rs - 0.08 * Rout * (ThL + 2.0 * kPi)), 0.1 * y, angK * (ThL + 2.0 * kPi)), 2.0 - lv, 3.0 - lv, ct), sp, sm);
            n *= mix(1.0, clamp(1.05 * sp - 0.5, 0.0, 3.0), 0.5 + 0.5 * max(-1.0, 1.0 - exp(-0.15 * (100.0 * r / Rout - 20.0))));
        }
        vec3 col = vec3(n * Dens * 1.4 * (0.2 + 4.0 * sqrt(y * y / (Thin * Thin) + 0.001)));
#ifdef g_diskMode      // только в варианте под одну дыру: общий шейдер у предела инструкций
        // тонкие волокна вдоль той же спирали: гребни шума двух размеров, на малом экране гаснут
        vec2 sd = vec2(cos(Th), sin(Th));
        float fpx = gJetPix * length(p - gJetCam) / r;
        float f1 = PerlinNoise(vec3(sd * 5.0, 11.0 * log(r) + 0.02 * y)), f2 = PerlinNoise(vec3(sd * 11.0 + 7.0, 27.0 * log(r)));
        float fib = exp(-f1 * f1 / 0.030) * smoothstep(0.030, 0.012, fpx) + 0.7 * exp(-f2 * f2 / 0.035) * smoothstep(0.012, 0.005, fpx);
        n *= mix(1.0, 0.62 + 1.35 * fib, smoothstep(0.03, 0.15, r / Rout));
#endif
        float al = n * Dens * Dens / 0.3 * exp(-3.2 * smoothstep(0.30, 0.75, r / Rout));      // самый край прозрачный, иначе на светлом небе виден чёрным силуэтом

        // частота: газ на круговой орбите в поле Керра
        float Om = GetKeplerianAngularVelocity(max(Rin, r), 1.0, SpinA, Q);
        float ir = 1.0 / r, Vp = ir - Q * Q * ir * ir;
        float nm = -(1.0 - Vp) - 2.0 * Om * SpinA * Vp + Om * Om * (r * r + SpinA * SpinA * (1.0 + Vp));
        float ut = inversesqrt(max(0.01, -nm));
        float g = 1.0 / max(ut * (E - Om * (-p.x * SP.z + p.z * SP.x)), 1e-3);
        g = clamp(g, 0.05, 4.0);
        // 20 эддингтоновских темпов, 1.5e7 масс Солнца: внутри десятки тысяч градусов
        float T = 1.05e5 * pow(pow(ir, 3.0) * max(1.0 - sqrt(Rin * ir), 1e-6), 0.25);
#ifdef g_diskMode
        T *= pow(max(r / 18.0, 1.0), 0.07);        // дальше от дыры газ греет уже свет самого ядра: спад положе, r^-1/2
#endif
        if (T > 1000.0) T = max(1000.0, T * g * g * g);
        float br = 0.7 * exp(-(r - Rin) / (0.12 * (Rout * 0.9 - Rin)));
#ifdef g_diskMode
        br *= mix(0.26, 1.0, smoothstep(1.5 * Rin, 0.17 * Rout, r));      // выдержка по середине диска: у дыры не выгорает, виден тёмный силуэт
#endif
        col *= br * KelvinToRgb(T) * DopplerRoll(clamp(g * g * g * g, g_diskMode == 1 ? 0.30 : 0.08, 2.4)) * g_iDiskColor * gDiskTint * DopplerTint(g);
#ifdef g_diskMode
        {
            // свет ядра падает на гряды вскользь: склон к ядру ярче, за гребнем лежит тень,
            // а тонкий газ у самой кромки просвечивает бело-голубым
            float far_ = smoothstep(0.06, 0.22, r / Rout), big_ = PerlinNoise(vec3(pp_ * 1.1 + 4.0, 3.4 * log(r))) - PerlinNoise(vec3(pp_ * 1.1 + 4.0, 3.4 * log(r) - 0.50)), sl = clamp(1.0 + 1.9 * (hill - hillIn) + 1.9 * big_, 0.45, 2.2);
            col *= mix(1.0, sl, far_) * mix(1.15, 2.1, smoothstep(0.05, 0.30, r / Rout));      // накал: белая середина, дальше золото, а не розовый
            float edge_ = pow(1.0 - Mix, 2.0) * n * Dens;
            col += vec3(0.62, 0.78, 1.25) * edge_ * br * 1.6 * sl * far_ * exp(-3.0 * r / Rout) * g_iDiskColor;
        }
#endif
        float sparse = clamp(Rout / 100.0 - 1.0, 0.0, 1.0), inr = clamp((r - 18.0) * 0.3, 0.0, 1.0);
        al *= 0.5 * mix(inr, 1.0, 0.5 + 0.5 * sparse);
        col *= mix(inr, 1.0, 0.64 + 0.36 * sparse);
        vec4 S = vec4(col * iBrightmut, al * iDarkmut * 2.0) * (100.0 / Rout) * Step;
        // свет и поглощение внутри шага - точно: иначе цвет решает одна случайная проба, и диск зернит
        float od = max(S.a, 1e-5), op = 1.0 - exp(-od);
        S.rgb *= op / od;

        // пыль: синий гаснет раньше красного
        vec3 Tr = pow(vec3(1.0 - Res.a), vec3(1.0, 1.0 + iReddening * 1.5, 1.0 + iReddening * 3.5));
        vec3 c3 = S.rgb * Tr;
        float sum = c3.r + c3.g + c3.b;
        if (sum > 1e-7) Res.rgb += c3 * pow(3.0 * c3 / sum, vec3(iSaturation));
        Res.a += (1.0 - Res.a) * op;
    }
    Res.a = min(Res.a, 0.985);        // луч идёт дальше: за диском ещё струя
    return Res;
}

float GNoise(vec3 p);
// ---------- диск «Интерстеллар» ----------
// Третий режим: шейдер с рабочего стола (Buffer A: GasDisc + Haze). Числа те же; длина в его
// единицах, шаг - доля исходного (15/200), поэтому яркость от шага лучей не зависит. Отличия:
// свет гнёт настоящая метрика, а угол замкнут по кругу - у оригинала сзади был шов.
float FilmCurve(float x) { return 10.34 * pow(max(x, 0.0), 4.0) * pow(max(1.0 - x, 0.0), 0.9); }     // pcurve(x, 4, 0.9)
float gPixAng = 0.001;
// Шум по кругу: по углу период per клеток, соседние слои по углу берём двумя чтениями текстуры
float FilmNoise(vec3 x, float per) {
    vec3 p = floor(x), f = x - p; f = f * f * (3.0 - 2.0 * f);
    vec2 u = (mod(p.xz, 128.0) + f.xz + 0.5) / 128.0, v = (vec2(mod(p.y, per), mod(p.y + 1.0, per)) + 0.5) / 128.0;
    return 0.5 + 0.5 * mix(textureLod(g_noise3D, vec3(u.x, v.x, u.y), 0.0).r, textureLod(g_noise3D, vec3(u.x, v.y, u.y), 0.0).r, f.y);
}
vec4 FilmDisk(vec4 Base, vec4 X, vec4 LastX, float Rin, float Rout, float Phase) {
    vec3 A = LastX.xyz, D = X.xyz - A;
    float Len = length(D), R0 = 1.15 * Rin * g_filmB.x, sc = 5.3 / max(Rout - R0, 0.5), hm = 0.30 * max(g_filmA.z, 0.3) / sc;     // sc - единиц шейдера в одном Rs
    if (Len < 1e-8 || Base.a > 0.995) return Base;
    if (min(abs(A.y), abs(X.y)) > hm && A.y * X.y > 0.0) return Base;
    float iy = 1.0 / (abs(D.y) > 1e-7 ? D.y : 1e-7), k0 = (-hm - A.y) * iy, k1 = (hm - A.y) * iy;
    float a = clamp(min(k0, k1), 0.0, 1.0), b = clamp(max(k0, k1), 0.0, 1.0);
    if (b <= a) return Base;
    // дальше края диска вещества уже нет
    vec3 pa = A + D * a, pb = A + D * b;
    if (min(length(pa.xz), length(pb.xz)) - 0.5 * length(pb.xz - pa.xz) > R0 + 9.0 / sc) return Base;
    // проб столько, сколько требует длина отрезка: у дыры шаги луча крошечные
    float L = (b - a) * Len * sc; int K = int(clamp(ceil(L / 0.035), 1.0, 40.0));
    float stp = L / float(K) / 0.075, tm = g_diskPhase / 14.0 * gDiskTimeMul * 0.06;
    float px = gPixAng * length(0.5 * (pa + pb) - gJetCam) * sc * 1.45;          // пиксель в клетках шума
    for (int i = 0; i < K; i++) {
        vec3 p = A + D * mix(a, b, (float(i) + Phase) / float(K));
        vec3 q = p * sc; float ro = length(p), r = 0.55 + (ro - R0) * sc;
        if (ro < 1.02 || r > 9.0) continue;
        float rg = 1.0 - clamp((r - 0.55) / 5.3 * 0.5, 0.0, 1.0), pc = FilmCurve(min(rg, 0.9995));
        float cov = clamp(pc * clamp(1.0 - abs(q.y) / (0.1 * rg * g_filmA.z), 0.0, 1.0) * 0.7, 0.0, 1.0);
        float fd = abs(r - 0.55) + 0.4, fade = fd * fd * fd * fd * 0.04, bl = 1.0 / (q.y * q.y * 40.0 + fade + 0.00002);
        float cv = clamp(cov + bl * bl * 0.1, 0.0, 1.0);
        vec3 c = vec3(0.0);
        if (cv >= 0.01) {
            float glow = 8.2 / ((1.0 - rg) * (1.0 - rg) * 290.0 + 0.002);
            c = vec3(bl * sqrt(bl)) * mix(vec3(1.7, 1.1, 1.0), vec3(0.5, 0.6, 1.0), rg * rg) * mix(vec3(1.7, 0.5, 0.1), vec3(1.0), sqrt(rg));
            c = mix(vec3(glow), c * 150.0, 1.0 - cov);
            vec3 rc = vec3(r * 1.5 + 0.55, atan(-p.x, -p.z) / 6.2831853 * 9.0, q.y * 1.5); rc.xz *= 0.95;
            float n1 = 1.0, n2 = 2.0, tx = 0.0;
            // четыре слоя для света, шесть для плотности, три - вместо текстуры iChannel1
            for (int j = 0; j < min(13, g_volN * g_volN + 13); j++) {
                int m = j < 4 ? j : (j < 10 ? j - 4 : j - 10);
                float fr = 3.0 * exp2(float(m)), n = 0.5; bool sh = j < 4 ? (m & 1) == 0 : (j < 10 ? (m & 1) == 1 : false);
                float fine = smoothstep(1.1, 0.5, px * fr);        // мельче пикселя - среднее значение
                if (fine > 0.0) {
                    vec3 u = rc + (j >= 4 ? 30.0 : 0.0); u.y -= sh ? tm : (j >= 10 ? 0.5 * tm : 0.0);
                    n = mix(0.5, FilmNoise(u * fr * (j >= 10 ? vec3(2.0, 1.0, 0.0) : vec3(1.0)), 9.0 * fr), fine);
                }
                if (j < 4) n1 *= n; else if (j < 10) n2 *= n; else tx += n * (m == 0 ? 0.45 : (m == 1 ? 0.33 : 0.22));
            }
            // у раскалённого края белый, наружу - сливочный и бурый, пыль в тёмных местах краснее
            vec3 wm = mix(vec3(1.0, 0.50, 0.24), vec3(1.0, 0.90, 0.76), smoothstep(0.66, 0.99, rg));
            wm = pow(wm, vec3(1.0 + 1.2 * clamp(0.55 - tx, 0.0, 0.5)));
            wm = pow(wm, vec3(g_filmA.x));
            n2 = 0.031 * pow(max(n2, 1e-5) / 0.031, g_filmA.w);
            c *= 0.02 * (n1 * 0.998 + 0.002) * 4.0 * tx * tx * wm * mix(g_filmB.y, 1.0, smoothstep(0.60, 0.95, rg));
            cov = clamp(cv * n2 * 6.0, 0.0, 1.0) * pc;
            cov = 1.0 - pow(1.0 - min(cov, 0.999), stp * 2.0 * iDarkmut);
            c *= cov;
        } else cov = 0.0;
        vec2 to = vec2(r - 1.0, q.y - 0.05); float td = length(to) - 0.01;
        c += g_filmA.y * 0.02 * 0.0145 / (td * td + 0.004) * stp;
        // цвет, яркость, насыщенность, покраснение и доплер - из панели, как у других дисков
        c *= iBrightmut * g_iDiskColor * gDiskTint;
        float be = sqrt(0.5 / max(ro, 1.6)), g = sqrt(1.0 - be * be) / (1.0 - be * dot(normalize(vec3(p.z, 0.0, -p.x)), -D / Len));
        c *= DopplerTint(g);
        vec3 Tr = pow(vec3(1.0 - Base.a), vec3(1.0, 1.0 + iReddening * 0.6, 1.0 + iReddening * 1.4));
        float Y = dot(c, vec3(0.3333)); c = max(mix(vec3(Y), c, 0.5 + iSaturation), 0.0);
        Base.rgb += Tr * c;
        Base.a += (1.0 - Base.a) * cov;
        if (Base.a > 0.995) break;
    }
    return Base;
}

// ---------- джет ----------
// Струя, как у M87: у дыры широкая, дальше сжимается в параболу (ширина ~ z^0.58).
// Ярче всего стенки (быстрое ядро светит мимо нас), по ним винтом идут волокна
// магнитного поля, внутри бегут узлы, а в двух местах стоят ударные волны сжатия.
// u - длина вдоль струи в её собственных ширинах: узор в этих единицах переносится
// ровно, поэтому дальше от дыры всё крупнее и летит быстрее, и нигде не рвётся.
float JetN(vec3 p) { return clamp(PerlinNoise(p), -1.0, 1.0); }

float JetWidthAt(float z, float r0) { return 0.46 * r0 * pow(1.0 + z / r0, 0.58) * iJetWidth; }

// возвращает плотность свечения; heat - насколько горячее место (узлы и волны белее)
#ifdef g_diskMode
#define JET_BEND 2.3
#define JET_RAG vec2(0.30, 0.52)
#define JET_LONG 0.80
#else
#define JET_BEND 0.55
#define JET_RAG vec2(0.10, 0.22)
#define JET_LONG 0.30
#endif
float JetEmission(vec3 p, float r0, float L, float t, float lod, out float heat) {
    heat = 0.0;
    float z = abs(p.y);
    float side = p.y < 0.0 ? 0.6 : 0.0;      // выбросы парные: узлы в обеих струях на одних местах
    if (z > 1.9 * L) return 0.0;
    float w = JetWidthAt(z, r0);
#ifdef g_diskMode
    // струю то сжимает, то отпускает внешнее давление; вверх и вниз - по-разному
    w *= 1.0 + (0.30 * JetN(vec3(1.7 * log(1.0 + z / r0), side * 9.0, 13.0)) + 0.16 * JetN(vec3(4.6 * log(1.0 + z / r0), side * 9.0, 19.0)) - 0.10 * step(0.1, side)) * smoothstep(1.0, 6.0, z / r0);
#endif
    float u = pow(1.0 + z / r0, 0.42) / (0.42 * 0.46 * iJetWidth);
    float flow = 0.035 * t;
    // изгиб: у основания прямая, дальше струю ведёт из стороны в сторону
    float far_ = smoothstep(0.1, 1.2, z / L);
    vec2 bend = vec2(JetN(vec3(u * 0.22 - flow * 0.5, side, 3.0)), JetN(vec3(u * 0.22 - flow * 0.5, side, 9.0)));
    vec2 q = (p.xz - bend * w * JET_BEND * far_) / w;
    float s = length(q);
    if (s > 2.4) return 0.0;
    float a = 0.42 * u - 1.6 * flow;               // шаг винта
    float ca = cos(a), sa = sin(a);
    vec2 qr = vec2(q.x * ca - q.y * sa, q.x * sa + q.y * ca);
    vec3 c = vec3(qr * 1.5, u * 0.42 - flow) + side;
    // рваный край: неустойчивость Кельвина-Гельмгольца, дальше от дыры сильнее
    float edge = JetN(c * 1.3 + 5.0);
    float se = s * (1.0 + edge * (JET_RAG.x + JET_RAG.y * far_));
#ifdef g_diskMode
    // стенка не сплошная: пятнами вдоль струи, край мягкий
    float wp = 0.5 + 0.5 * JetN(vec3(qr * 0.9, u * 0.16 - flow * 0.6) + 17.0 + side);
    // край рассеивается: чем дальше от дыры, тем шире и рванее, мелкие языки уходят наружу
    float lick = JetN(vec3(qr * 2.6, u * 0.9 - 1.5 * flow) + 51.0 + side);
    se *= 1.0 + (0.12 + 0.30 * far_) * lick;
    float wall = exp(-pow((se - 0.72) / (0.38 + 0.24 * far_), 2.0)) * (0.25 + 1.5 * wp * wp) * (0.85 - 0.25 * far_);
#else
    float wall = exp(-pow((se - 0.80) / 0.24, 2.0)) * 0.7;
#endif
    float spine = exp(-se * se / 0.045);
    float body = exp(-pow(se / 0.95, 4.0));
    // волокна: гребни шума, вытянутые вдоль винта
    float fil = 0.0, amp = 0.6, fr = 1.7;
    for (int k = 0; k < 4; k++) {
        if (float(k) > 2.5 - lod) break;
        float n = 1.0 - abs(JetN(vec3(c.xy * fr, c.z * fr * JET_LONG) + float(k) * 7.3));
        n *= n;
        fil += amp * n * n;
        fr *= 2.1; amp *= 0.55;
    }
    // узлы: сгустки, выброшенные дырой, догоняют друг друга
    float kn = 0.5 + 0.5 * JetN(vec3(u * 0.55 - 1.5 * flow, side + 1.0, 21.0));
    kn = pow(kn, 3.0);
    // стоячие волны сжатия: на одном месте, струя там уже и ярче
    float x1 = (z / L - 0.30) / 0.11, x2 = (z / L - 0.72) / 0.14;
    float shock = exp(-x1 * x1) + 0.7 * exp(-x2 * x2);
    float e = wall * (0.07 + 1.05 * fil * fil) + spine * (0.70 + 0.9 * kn) * (0.5 + 0.8 * fil) + body * (0.07 + 0.95 * fil * fil * fil + 0.5 * kn * fil);
#ifdef g_diskMode
    float gp = JetN(vec3(u * 0.95 - 2.2 * flow, side + 5.0, 33.0)) + 0.5 * JetN(vec3(qr * 0.8, u * 1.7 - 3.0 * flow) + 41.0);
    e *= 0.32 + 1.55 * smoothstep(-0.35, 0.55, gp);      // сгустки и разрежения по длине
#endif
    e *= 1.0 + 0.7 * shock * exp(-se * se * 1.4) + 0.4 * kn;
    heat = clamp(0.30 * kn + 0.28 * shock + 0.40 * spine, 0.0, 1.0);
    // светит меньше по мере расширения; у самой дыры струя ещё не разогрелась
    e *= pow(r0 / (r0 + w), 0.8) * exp(-1.4 * z * z / (L * L)) * (1.0 - exp(-z * z / (r0 * r0 * 40.0)));
    return e / w * 1.7 * (0.22 + 0.78 * smoothstep(1.0, 14.0, abs(p.y) / r0));
}

vec4 JetColor(vec4 BaseColor, vec4 RayPos, vec4 LastRayPos, vec4 iP_cov, vec4 lastiP_cov, float iE_obs, float InterRadius, float OuterRadius, float JetRedShiftIntensityExponent, float JetBrightmut, float JetReddening, float JetSaturation, float AccretionRate, float JetShiftMax, float PhysicalSpinA, float PhysicalQ, bool isoutgoing, inout float RayMarchPhase) 
{
    vec4 CurrentResult = BaseColor;
    vec3 StartPos = LastRayPos.xyz; vec3 EndPos = RayPos.xyz;
    if (any(isnan(StartPos)) || any(isinf(StartPos))) return BaseColor;

    vec3 ChordDelta = EndPos - StartPos; vec3 MidPos = 0.5 * (StartPos + EndPos);
    KerrGeometry geo_mid; ComputeGeometryScalars(MidPos, PhysicalSpinA, PhysicalQ, 1.0, 1.0, isoutgoing, geo_mid);
    float proper_dist = sqrt(max(1e-9, dot(ChordDelta, ChordDelta) + geo_mid.f * pow(dot(geo_mid.l_down.xyz, ChordDelta), 2.0)));
    float TotalDist = proper_dist; float TraveledDist = 0.0;
    
    if (max(length(StartPos.xz), length(RayPos.xz)) > OuterRadius * 1.5 && max(abs(StartPos.y), abs(RayPos.y)) < OuterRadius) return BaseColor;

    int SafetyLoopCount = 0; const int MaxLoops = 600;   // у голой сингулярности длина по метрике огромная - без предела видеокарта зависала
    while (TraveledDist < TotalDist && SafetyLoopCount < MaxLoops) {
        if (CurrentResult.a > 0.99) break; SafetyLoopCount++;

        vec3 CurrentPos = mix(StartPos, EndPos, clamp(TraveledDist / max(1e-9, TotalDist), 0.0, 1.0));
        float DistanceToBlackHole = length(CurrentPos); 
        float SmallStepBoundary = max(OuterRadius, 12.0); float StepSize = 1.0; 
        
        StepSize *= 0.15 + 0.25 * min(max(0.0, 0.5 * (0.5 * DistanceToBlackHole / max(10.0 , SmallStepBoundary) - 1.0)), 1.0);
        if ((DistanceToBlackHole) >= 2.0 * SmallStepBoundary) StepSize *= DistanceToBlackHole;
        else if ((DistanceToBlackHole) >= 1.0 * SmallStepBoundary) StepSize *= ((1.0 + 0.25 * max(DistanceToBlackHole - 12.0, 0.0)) * (2.0 * SmallStepBoundary - DistanceToBlackHole) + DistanceToBlackHole * (DistanceToBlackHole - SmallStepBoundary)) / SmallStepBoundary;
        else StepSize *= min(1.0 + 0.25 * max(DistanceToBlackHole - 12.0, 0.0), DistanceToBlackHole);
        // шаг выборки в объёме: x1.8 почти не меняет картинку (фаза шага случайная и
        // кадры накапливаются), а стоит вдвое дешевле; ползунок качества его уменьшает
        StepSize = max(0.01, StepSize * VOLUME_STEP_SCALE); 
        if (g_jetMode == 0) {   // мимо струй - тоже несколькими шагами
            float jk_ = 0.45 * max(iJetWidth, 1.0);
            StepSize *= max(1.0, floor(0.95 * (length(CurrentPos.xz) - 2.3 * InterRadius * max(iJetWidth, 1.0) - jk_ * abs(CurrentPos.y)) / (1.0 + jk_) / StepSize));
        }

        // внутри струи шаг не больше трети её ширины, иначе стенки и волокна рассыпаются
        float JetR0 = InterRadius;
        float JetWs = JetWidthAt(abs(CurrentPos.y), JetR0);
        float JetRho = length(CurrentPos.xz);
        if (g_jetMode == 1) StepSize = clamp(StepSize, 0.01, max(0.3 * JetWs * VOLUME_STEP_SCALE / 1.8, 0.45 * (JetRho - 2.2 * JetWs)));

        float DistToNextSample = RayMarchPhase * StepSize;
        float NextTarget = min(TotalDist, TraveledDist + DistToNextSample);

        bool shouldSample = false;
        if (NextTarget < TotalDist) { shouldSample = true; RayMarchPhase = 1.0; TraveledDist = NextTarget; }
        else { RayMarchPhase = max(0.0, RayMarchPhase - (TotalDist - TraveledDist) / StepSize); TraveledDist = TotalDist; }

        if (shouldSample) {
            float TimeInterpolant = min(1.0, TraveledDist / max(1e-9, TotalDist));
            vec4 Sample_X = vec4(mix(StartPos, EndPos, TimeInterpolant), mix(LastRayPos.w, RayPos.w, TimeInterpolant));
            vec4 Sample_P_cov = mix(lastiP_cov, iP_cov, TimeInterpolant);
            if (isoutgoing) transformKerrSchild_YSpin(Sample_X, 1.0, Sample_P_cov, 0.5, PhysicalSpinA, PhysicalQ, true);
            vec3 SamplePos = Sample_X.xyz; float EmissionTime = iBlackHoleTime * gDiskTimeMul + Sample_X.w;

            float PosR = KerrSchildRadius(SamplePos, PhysicalSpinA, 1.0); float PosY = SamplePos.y; float RhoSq = dot(SamplePos.xz, SamplePos.xz); float Rho = sqrt(RhoSq);
            vec4 AccumColor = vec4(0.0); bool InJet = false;
            float JetHeat = 0.0;
            float JetL = max(OuterRadius * 1.35, 24.0) * iJetLength;
            if (g_jetMode == 0) {
                // первые джеты: ровный столб и расходящийся конус вокруг него
                if (RhoSq < 2.0 * InterRadius * InterRadius + pow(0.03 * iJetWidth, 2.0) * PosY * PosY && PosR < sqrt(2.0) * OuterRadius * iJetLength) {
                    InJet = true; float ShapeVal = 1.0 / sqrt(max(1e-9, InterRadius * InterRadius + pow(0.02 * iJetWidth, 2.0) * PosY * PosY));
                    AccumColor += vec4(1.0, 1.0, 1.0, 0.5) * max(0.0, 1.0 - 5.0 * ShapeVal * abs(1.0 - pow(Rho * ShapeVal, 2.0))) * ShapeVal * mix(0.7 + 0.3 * PerlinNoise1D(0.3 * (EmissionTime - 1.0 / 0.8 * abs(abs(PosY) + 100.0 * (RhoSq / max(0.1, PosR)))) / max(1e-6, (OuterRadius / 100.0)) / (1.0 / 0.8)), 1.0, exp(-0.01 * 0.01 * PosY * PosY)) * max(0.0, 1.0 - 1.0 * exp(-0.0001 * PosY / max(1e-6, InterRadius) * PosY / max(1e-6, InterRadius))) * exp(-4.0 / (2.0) * PosR / max(1e-6, OuterRadius * iJetLength) * PosR / max(1e-6, OuterRadius * iJetLength)) * 0.5 * StepSize; 
                }

                float Wid = abs(PosY);
                if (Rho < (1.3 * InterRadius + 0.25 * Wid) * iJetWidth && Rho > (0.7 * InterRadius + 0.15 * Wid) * iJetWidth && PosR < 30.0 * InterRadius * iJetLength) {
                    InJet = true; float ShapeVal = 1.0 / max(1e-9, (InterRadius + 0.2 * Wid * iJetWidth));
                    vec2 TwistedPos = SamplePos.xz + 0.2 * iJetWidth * (1.1 - exp(-0.1 * 0.1 * PosY * PosY)) * (PerlinNoise1D(0.35 * (EmissionTime - 1.0 / 0.8 * abs(PosY)) / (1.0 / 0.8)) - 0.5) * vec2(cos(0.666666 * 2.0 * GetKeplerianAngularVelocity(InterRadius, 1.0, PhysicalSpinA, PhysicalQ) * (EmissionTime - 1.0 / 0.8 * abs(PosY))), -sin(0.666666 * 2.0 * GetKeplerianAngularVelocity(InterRadius, 1.0, PhysicalSpinA, PhysicalQ) * (EmissionTime - 1.0 / 0.8 * abs(PosY))));
                    AccumColor += vec4(1.0, 1.0, 1.0, 0.5) * max(0.0, 1.0 - 2.0 * abs(1.0 - pow(length(TwistedPos) * ShapeVal, 2.0))) * ShapeVal * (1.0 - exp(-PosY / max(1e-6, InterRadius) * PosY / max(1e-6, InterRadius))) * exp(-0.005 * PosY / max(1e-6, InterRadius * iJetLength) * PosY / max(1e-6, InterRadius * iJetLength)) * 0.5 * StepSize; 
                }
#ifdef g_diskMode
                if (Rho < 2.2 * (InterRadius + 0.2 * abs(PosY) * iJetWidth) && PosR < 1.4 * OuterRadius * iJetLength) {
                    // плазма летит вдоль струи рваными прядями, к краю и вдаль они редеют
                    float jw = InterRadius + 0.2 * abs(PosY) * iJetWidth, jz = 7.0 * log(1.0 + abs(PosY) / InterRadius) - 0.45 * EmissionTime;
                    vec3 jq = vec3(SamplePos.xz / jw * 1.4, jz * 1.0 + 9.0 * step(PosY, 0.0));
                    float j1 = PerlinNoise(jq), j2 = PerlinNoise(vec3(jq.xy * 2.4, jq.z * 2.1) + 5.0);
                    // от ровных конусов оставляем след, остальное - сама струя: гнутая, с узлами и мягким краем
                    vec2 jo = SamplePos.xz / jw + 0.30 * smoothstep(1.0, 9.0, abs(PosY) / InterRadius) * vec2(PerlinNoise1D(jz * 0.5 + 3.0), PerlinNoise1D(jz * 0.5 + 40.0));
                    float jr = length(jo) * (1.0 + 0.55 * j1 + 0.35 * j2), jk = smoothstep(-0.30, 0.60, PerlinNoise(vec3(jz * 0.8, 9.0 * step(PosY, 0.0), 2.5)));
                    float jy = PosY / max(1e-6, InterRadius), jb = (0.58 * exp(-jr * jr / 0.75) + 0.85 * exp(-jr * jr / 0.15)) * (0.18 + 1.6 * jk * jk);
                    InJet = true;
                    AccumColor.rgb = 0.10 * AccumColor.rgb + vec3(jb / jw * (1.0 - exp(-jy * jy / 9.0)) * exp(-0.0022 * jy * jy / (iJetLength * iJetLength)) * 0.52 * StepSize);
                    AccumColor.rgb *= max(0.10 + 1.5 * smoothstep(-0.45, 0.65, j1 + 0.45 * j2) + 0.7 * exp(-j2 * j2 / 0.03) * smoothstep(-0.2, 0.4, j1), 0.0) * smoothstep(1.4, 0.8, PosR / (OuterRadius * iJetLength));
                } else AccumColor.rgb *= 0.0;            // за концом струи ровные конусы тоже кончаются
#endif
            } else {
                float JetE = JetEmission(SamplePos, JetR0, JetL, EmissionTime, clamp(log2(max(length(SamplePos - gJetCam) * gJetPix * 24.0 / JetWidthAt(abs(PosY), JetR0), 1.0)), 0.0, 3.0), JetHeat);
                if (g_diskMode == 1 && PosY * gJetCam.y < 0.0) JetE *= 1.35;      // дальняя струя проступает из-под диска постепенно
                if (JetE > 1e-5) { InJet = true; AccumColor = vec4(vec3(JetE), 0.0) * StepSize; }
            }

            if (InJet) {
                KerrGeometry geo_sample; ComputeGeometryScalars(SamplePos, PhysicalSpinA, PhysicalQ, 1.0, 1.0, false, geo_sample);
                vec3 U_spatial = vec3(0.0, sign(PosY) * 1.6666667 * 0.8, 0.0);
                float l_dot_u_sp = dot(geo_sample.l_down.xyz, U_spatial); float U_sp_sq = dot(U_spatial, U_spatial);
                float A = -1.0 + geo_sample.f; float B = 2.0 * geo_sample.f * l_dot_u_sp; float C = U_sp_sq + geo_sample.f * l_dot_u_sp * l_dot_u_sp + 1.0; 
                float Det = B * B - 4.0 * A * C;
                if (Det < 0.0) { U_spatial = (A < 0.0) ? U_spatial * 0.5 : -1.5 * geo_sample.grad_r; l_dot_u_sp = dot(geo_sample.l_down.xyz, U_spatial); U_sp_sq = dot(U_spatial, U_spatial); C = U_sp_sq + geo_sample.f * l_dot_u_sp * l_dot_u_sp + 1.0; B = 2.0 * geo_sample.f * l_dot_u_sp; Det = max(0.0, B * B - 4.0 * A * C); }
                float Ut = (abs(A) < 1e-7) ? (-C / max(1e-19, B)) : ((B < 0.0) ? (2.0 * C / (-B + sqrt(Det))) : ((-B - sqrt(Det)) / (2.0 * A)));
                
                float E_emit = -dot(Sample_P_cov, vec4(U_spatial, Ut)); float FreqRatio = 1.0 / max(1e-6, E_emit);
                vec3 JetTint = g_jetMode == 0 ? KelvinToRgb(min(100000.0 * FreqRatio, 100000.0)) : mix(mix(vec3(0.34, 0.58, 1.12), vec3(0.62, 0.40, 0.95), smoothstep(0.25, 1.2, abs(PosY) / JetL)), vec3(1.05, 0.98, 0.95), JetHeat * JetHeat * (3.0 - 2.0 * JetHeat));
                AccumColor.xyz *= JetTint * min(pow(FreqRatio, JetRedShiftIntensityExponent * (g_jetMode == 1 && FreqRatio < 1.0 ? 0.45 : 1.0)), JetShiftMax) * JetBrightmut; AccumColor.xyz *= g_iDiskColor * DopplerTint(FreqRatio); AccumColor.a *= 0.0; 
                
                if (E_emit <= 0.0) AccumColor.rgb = vec3(max(max(AccumColor.r, AccumColor.g), AccumColor.b) + min(min(AccumColor.r, AccumColor.g), AccumColor.b)) - AccumColor.rgb;

                // дальнюю струю квазара диск закрывает целиком; из-за рваной кромки она выходит постепенно
                float JetTr = 1.0 - CurrentResult.a, JetRd = JetReddening;
                if (g_diskMode == 1 && PosY * gJetCam.y < 0.0) {
                    // где прямая от камеры к струе пересекает плоскость диска
                    vec3 jc = mix(gJetCam, SamplePos, gJetCam.y / (gJetCam.y - PosY)); float jl = length(jc.xz) / OuterRadius;
                    JetTr *= mix(0.004, 1.0, smoothstep(0.36, 0.60, jl + 0.16 * PerlinNoise(vec3(jc.xz / OuterRadius * 7.0, 3.0))));
                }
                float aR = 1.0; float aG = 1.0 + JetRd * 2.0; float aB = 1.0 + JetRd * 5.0;
                float Denominator = AccumColor.r * pow(JetTr, aR) + AccumColor.g * pow(JetTr, aG) + AccumColor.b * pow(JetTr, aB);
                if (Denominator > 0.000001) {
                    float Sum_rgb = (AccumColor.r + AccumColor.g + AccumColor.b) * pow(JetTr, aG);
                    CurrentResult.r += Sum_rgb * AccumColor.r * pow(JetTr, aR) / Denominator * pow(3.0 * (Sum_rgb * AccumColor.r * pow(JetTr, aR) / Denominator) / ((Sum_rgb * AccumColor.r * pow(JetTr, aR) / Denominator) + (Sum_rgb * AccumColor.g * pow(JetTr, aG) / Denominator) + (Sum_rgb * AccumColor.b * pow(JetTr, aB) / Denominator)), JetSaturation);
                    CurrentResult.g += Sum_rgb * AccumColor.g * pow(JetTr, aG) / Denominator * pow(3.0 * (Sum_rgb * AccumColor.g * pow(JetTr, aG) / Denominator) / ((Sum_rgb * AccumColor.r * pow(JetTr, aR) / Denominator) + (Sum_rgb * AccumColor.g * pow(JetTr, aG) / Denominator) + (Sum_rgb * AccumColor.b * pow(JetTr, aB) / Denominator)), JetSaturation);
                    CurrentResult.b += Sum_rgb * AccumColor.b * pow(JetTr, aB) / Denominator * pow(3.0 * (Sum_rgb * AccumColor.b * pow(JetTr, aB) / Denominator) / ((Sum_rgb * AccumColor.r * pow(JetTr, aR) / Denominator) + (Sum_rgb * AccumColor.g * pow(JetTr, aG) / Denominator) + (Sum_rgb * AccumColor.b * pow(JetTr, aB) / Denominator)), JetSaturation);
                }
                CurrentResult.a += AccumColor.a * (1.0 - CurrentResult.a);
            }
        }
    }
    return CurrentResult;
}

vec4 GridColorSimple(vec4 BaseColor, vec4 RayPos, vec4 LastRayPos, float PhysicalSpinA, float PhysicalQ, bool isoutgoing, float EndStepSign) {
    vec4 CurrentResult = BaseColor; if (CurrentResult.a > 0.99) return CurrentResult;
    float SignedGridRadii[5]; vec3 GridColors[5]; int GridCount = 0; float StartStepSign = EndStepSign; bool bHasCrossed = false; float t_cross = -1.0; vec3 DiskHitPos = vec3(0.0);
    if (LastRayPos.y * RayPos.y < 0.0) {
        float denom = (LastRayPos.y - RayPos.y);
        if(abs(denom) > 1e-9) { t_cross = LastRayPos.y / denom; DiskHitPos = mix(LastRayPos.xyz, RayPos.xyz, t_cross); if (length(DiskHitPos.xz) < abs(PhysicalSpinA)) { StartStepSign = -EndStepSign; bHasCrossed = true; } }
    }
    bool CheckPositive = (StartStepSign > 0.0) || (EndStepSign > 0.0); bool CheckNegative = (StartStepSign < 0.0) || (EndStepSign < 0.0);
    float HorizonDiscrim = CONST_M * CONST_M - PhysicalSpinA * PhysicalSpinA - PhysicalQ * PhysicalQ;
    if (CheckPositive) {
        SignedGridRadii[GridCount] = 70.0; GridColors[GridCount++] = 0.3*vec3(0.0, 1.0, 1.0); 
        if (HorizonDiscrim >= 0.0) { SignedGridRadii[GridCount] = (CONST_M + sqrt(HorizonDiscrim)) * 1.06; GridColors[GridCount++] = 0.3*vec3(0.0, 1.0, 0.0); SignedGridRadii[GridCount] = (CONST_M - sqrt(HorizonDiscrim)) * 0.94; GridColors[GridCount++] = 0.3*vec3(1.0, 0.0, 0.0); }
    }
    if (CheckNegative) { SignedGridRadii[GridCount] = -70.0; GridColors[GridCount++] = 0.3*vec3(1.0, 0.0, 1.0); }
    vec3 O = LastRayPos.xyz; vec3 D_vec = RayPos.xyz - LastRayPos.xyz;
    for (int i = 0; i < GridCount; i++) {
        if (CurrentResult.a > 0.99) break;
        float TargetSignedR = SignedGridRadii[i]; float TargetGeoR = abs(TargetSignedR); 
        vec2 roots = IntersectKerrEllipsoid(O, D_vec, TargetGeoR, PhysicalSpinA);
        float t_hits[2] = float[](roots.x, roots.y); if (t_hits[0] > t_hits[1]) { float temp = t_hits[0]; t_hits[0] = t_hits[1]; t_hits[1] = temp; }
        for (int j = 0; j < 2; j++) {
            float t = t_hits[j];
            if (t >= 0.0 && t <= 1.0) {
                float HitPointSign = bHasCrossed ? ((t > t_cross) ? EndStepSign : StartStepSign) : StartStepSign;
                if (HitPointSign * TargetSignedR < 0.0) continue;
                vec3 HitPos = O + D_vec * t; if (abs(KerrSchildRadius(HitPos, PhysicalSpinA, HitPointSign) - TargetSignedR) > 0.1 * TargetGeoR + 0.1) continue; 
                vec3 PatternPos = HitPos; float PatternTime = mix(LastRayPos.w, RayPos.w, t);
                if (isoutgoing) { vec4 tempX = vec4(HitPos, PatternTime); vec4 dummyP = vec4(0.0); transformKerrSchild_YSpin(tempX, HitPointSign, dummyP, 0.5, PhysicalSpinA, PhysicalQ, true); PatternPos = tempX.xyz; PatternTime = tempX.w; }
                float Omega = GetZamoOmega(TargetSignedR, PhysicalSpinA, PhysicalQ, PatternPos.y);
                float Phi = Vec2ToTheta(normalize(PatternPos.zx), vec2(0.0, 1.0)) + Omega * PatternTime + iBlackHoleTime*GetZamoOmega(TargetSignedR, PhysicalSpinA, PhysicalQ, 0.0);
                float CosTheta = clamp(PatternPos.y / TargetGeoR, -1.0, 1.0);
                if (max(smoothstep(clamp(0.002 * min(20.0,length(PatternPos)), 0.01, 0.15) / max(0.005, sqrt(max(0.0, 1.0 - CosTheta * CosTheta))), 0.0, abs(fract(Phi / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.002 * min(20.0,length(PatternPos)), 0.01, 0.15), 0.0, abs(fract(acos(CosTheta) / kPi * 13.0) - 0.5))) > 0.01) {
                    CurrentResult.rgb += vec4(GridColors[i] * 2.0, 1.0).rgb * (max(smoothstep(clamp(0.002 * min(20.0,length(PatternPos)), 0.01, 0.15) / max(0.005, sqrt(max(0.0, 1.0 - CosTheta * CosTheta))), 0.0, abs(fract(Phi / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.002 * min(20.0,length(PatternPos)), 0.01, 0.15), 0.0, abs(fract(acos(CosTheta) / kPi * 13.0) - 0.5))) * 0.8) * (1.0 - CurrentResult.a);
                    CurrentResult.a += (max(smoothstep(clamp(0.002 * min(20.0,length(PatternPos)), 0.01, 0.15) / max(0.005, sqrt(max(0.0, 1.0 - CosTheta * CosTheta))), 0.0, abs(fract(Phi / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.002 * min(20.0,length(PatternPos)), 0.01, 0.15), 0.0, abs(fract(acos(CosTheta) / kPi * 13.0) - 0.5))) * 0.8) * (1.0 - CurrentResult.a);
                }
            }
        }
    }
    if (bHasCrossed && CurrentResult.a < 0.99) {
        vec3 PatternPosDisk = DiskHitPos;
        if (isoutgoing) { vec4 tempX = vec4(DiskHitPos, mix(LastRayPos.w, RayPos.w, t_cross)); vec4 dummyP = vec4(0.0); transformKerrSchild_YSpin(tempX, (length(DiskHitPos.xz) < abs(PhysicalSpinA)) ? -StartStepSign : StartStepSign, dummyP, 0.5, PhysicalSpinA, PhysicalQ, true); PatternPosDisk = tempX.xyz; }
        if (max(smoothstep(clamp(0.002 * length(DiskHitPos), 0.01, 0.1) / max(0.1, length(DiskHitPos.xz) / abs(PhysicalSpinA)), 0.0, abs(fract(Vec2ToTheta(normalize(PatternPosDisk.zx), vec2(0.0, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.002 * length(DiskHitPos), 0.01, 0.1), 0.0, abs(fract((length(DiskHitPos.xz) / max(1e-6, abs(PhysicalSpinA))) * 5.0) - 0.5))) > 0.01) {
            CurrentResult.rgb += vec4(0.3*vec3(1.0, 1.0, 1.0) * 5.0, 1.0).rgb * (max(smoothstep(clamp(0.002 * length(DiskHitPos), 0.01, 0.1) / max(0.1, length(DiskHitPos.xz) / abs(PhysicalSpinA)), 0.0, abs(fract(Vec2ToTheta(normalize(PatternPosDisk.zx), vec2(0.0, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.002 * length(DiskHitPos), 0.01, 0.1), 0.0, abs(fract((length(DiskHitPos.xz) / max(1e-6, abs(PhysicalSpinA))) * 5.0) - 0.5))) * 0.8) * (1.0 - CurrentResult.a);
            CurrentResult.a += (max(smoothstep(clamp(0.002 * length(DiskHitPos), 0.01, 0.1) / max(0.1, length(DiskHitPos.xz) / abs(PhysicalSpinA)), 0.0, abs(fract(Vec2ToTheta(normalize(PatternPosDisk.zx), vec2(0.0, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.002 * length(DiskHitPos), 0.01, 0.1), 0.0, abs(fract((length(DiskHitPos.xz) / max(1e-6, abs(PhysicalSpinA))) * 5.0) - 0.5))) * 0.8) * (1.0 - CurrentResult.a);
        }
    }
    return CurrentResult;
}

vec4 GridColor(vec4 BaseColor, vec4 RayPos, vec4 LastRayPos, vec4 iP_cov, float iE_obs, float PhysicalSpinA, float PhysicalQ, bool isoutgoing, float EndStepSign) {
    vec4 CurrentResult = BaseColor; if (CurrentResult.a > 0.99) return CurrentResult;
    float SignedGridRadii[12]; int GridCount = 0; float StartStepSign = EndStepSign; bool bHasCrossed = false; float t_cross = -1.0; vec3 DiskHitPos = vec3(0.0);
    if (LastRayPos.y * RayPos.y < 0.0) {
        float denom = (LastRayPos.y - RayPos.y);
        if(abs(denom) > 1e-9) { t_cross = LastRayPos.y / denom; DiskHitPos = mix(LastRayPos.xyz, RayPos.xyz, t_cross); if (length(DiskHitPos.xz) < abs(PhysicalSpinA)) { StartStepSign = -EndStepSign; bHasCrossed = true; } }
    }
    float HorizonDiscrim = CONST_M * CONST_M - PhysicalSpinA * PhysicalSpinA - PhysicalQ * PhysicalQ;
    if (StartStepSign > 0.0 || EndStepSign > 0.0) { SignedGridRadii[GridCount++] = (CONST_M + sqrt(max(0.0, HorizonDiscrim))) * 1.06; SignedGridRadii[GridCount++] = 20.0; if (HorizonDiscrim >= 0.0) { SignedGridRadii[GridCount++] = (CONST_M - sqrt(HorizonDiscrim)) * 0.94; } }
    if (StartStepSign < 0.0 || EndStepSign < 0.0) { SignedGridRadii[GridCount++] = -3.0; SignedGridRadii[GridCount++] = -10.0; }
    vec3 O = LastRayPos.xyz; vec3 D_vec = RayPos.xyz - LastRayPos.xyz;
    for (int i = 0; i < GridCount; i++) {
        if (CurrentResult.a > 0.99) break;
        float TargetSignedR = SignedGridRadii[i]; float TargetGeoR = abs(TargetSignedR); 
        vec2 roots = IntersectKerrEllipsoid(O, D_vec, TargetGeoR, PhysicalSpinA);
        float t_hits[2] = float[](roots.x, roots.y); if (t_hits[0] > t_hits[1]) { float temp = t_hits[0]; t_hits[0] = t_hits[1]; t_hits[1] = temp; }
        for (int j = 0; j < 2; j++) {
            float t = t_hits[j];
            if (t >= 0.0 && t <= 1.0) {
                float HitPointSign = bHasCrossed ? ((t > t_cross) ? EndStepSign : StartStepSign) : StartStepSign;
                if (HitPointSign * TargetSignedR < 0.0) continue;
                vec3 HitPos = O + D_vec * t; if (abs(KerrSchildRadius(HitPos, PhysicalSpinA, HitPointSign) - TargetSignedR) > 0.1 * TargetGeoR + 0.1) continue; 
                float HitTime = mix(LastRayPos.w, RayPos.w, t);
                float Omega = GetZamoOmega(TargetSignedR, PhysicalSpinA, PhysicalQ, HitPos.y);
                KerrGeometry geo_hit; ComputeGeometryScalars(HitPos, PhysicalSpinA, PhysicalQ, 1.0, HitPointSign, isoutgoing, geo_hit);
                vec4 U_zamo_unnorm = vec4(Omega * vec3(HitPos.z, 0.0, -HitPos.x), 1.0); 
                float Shift = 1.0 / max(1e-6, abs(-dot(iP_cov, U_zamo_unnorm / sqrt(max(1e-9, abs(dot(U_zamo_unnorm, LowerIndex(U_zamo_unnorm, geo_hit)))))))); 
                vec3 PatternPos = HitPos; float PatternTime = HitTime;
                if (isoutgoing) { vec4 tempX = vec4(HitPos, HitTime); vec4 dummyP = vec4(0.0); transformKerrSchild_YSpin(tempX, HitPointSign, dummyP, 0.5, PhysicalSpinA, PhysicalQ, true); PatternPos = tempX.xyz; PatternTime = tempX.w; }
                float CosTheta = clamp(PatternPos.y / TargetGeoR, -1.0, 1.0);
                if (max(smoothstep(clamp(0.001 * length(PatternPos), 0.01, 0.1) / max(0.005, sqrt(max(0.0, 1.0 - CosTheta * CosTheta))), 0.0, abs(fract((Vec2ToTheta(normalize(PatternPos.zx), vec2(0.0, 1.0)) + Omega * PatternTime + iBlackHoleTime*GetZamoOmega(TargetSignedR, PhysicalSpinA, PhysicalQ, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.001 * length(PatternPos), 0.01, 0.1), 0.0, abs(fract(acos(CosTheta) / kPi * 12.0) - 0.5))) > 0.01) {
                    CurrentResult.rgb += vec4(KelvinToRgb(6500.0 * Shift) * min(1.5 * pow(Shift, 4.0), 20.0), 1.0).rgb * (max(smoothstep(clamp(0.001 * length(PatternPos), 0.01, 0.1) / max(0.005, sqrt(max(0.0, 1.0 - CosTheta * CosTheta))), 0.0, abs(fract((Vec2ToTheta(normalize(PatternPos.zx), vec2(0.0, 1.0)) + Omega * PatternTime + iBlackHoleTime*GetZamoOmega(TargetSignedR, PhysicalSpinA, PhysicalQ, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.001 * length(PatternPos), 0.01, 0.1), 0.0, abs(fract(acos(CosTheta) / kPi * 12.0) - 0.5))) * 0.5) * (1.0 - CurrentResult.a);
                    CurrentResult.a += (max(smoothstep(clamp(0.001 * length(PatternPos), 0.01, 0.1) / max(0.005, sqrt(max(0.0, 1.0 - CosTheta * CosTheta))), 0.0, abs(fract((Vec2ToTheta(normalize(PatternPos.zx), vec2(0.0, 1.0)) + Omega * PatternTime + iBlackHoleTime*GetZamoOmega(TargetSignedR, PhysicalSpinA, PhysicalQ, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.001 * length(PatternPos), 0.01, 0.1), 0.0, abs(fract(acos(CosTheta) / kPi * 12.0) - 0.5))) * 0.5) * (1.0 - CurrentResult.a);
                }
            }
        }
    }
    if (bHasCrossed && CurrentResult.a < 0.99) {
        vec3 PatternPosDisk = DiskHitPos;
        if (isoutgoing) { vec4 tempX = vec4(DiskHitPos, mix(LastRayPos.w, RayPos.w, t_cross)); vec4 dummyP = vec4(0.0); transformKerrSchild_YSpin(tempX, (length(DiskHitPos.xz) < abs(PhysicalSpinA)) ? -StartStepSign : StartStepSign, dummyP, 0.5, PhysicalSpinA, PhysicalQ, true); PatternPosDisk = tempX.xyz; }
        if (max(smoothstep(clamp(0.001 * length(DiskHitPos), 0.01, 0.1) / max(0.1, length(DiskHitPos.xz) / abs(PhysicalSpinA)), 0.0, abs(fract(Vec2ToTheta(normalize(PatternPosDisk.zx), vec2(0.0, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.001 * length(DiskHitPos), 0.01, 0.1), 0.0, abs(fract((length(DiskHitPos.xz) / max(1e-6, abs(PhysicalSpinA))) * 5.0) - 0.5))) > 0.01) {
            float Shift = 1.0 / max(1e-6, abs(-dot(iP_cov, vec4(0.0, 0.0, 0.0, 1.0))));
            CurrentResult.rgb += vec4(KelvinToRgb(6500.0 * Shift) * min(2.0 * pow(Shift, 4.0), 30.0), 1.0).rgb * (max(smoothstep(clamp(0.001 * length(DiskHitPos), 0.01, 0.1) / max(0.1, length(DiskHitPos.xz) / abs(PhysicalSpinA)), 0.0, abs(fract(Vec2ToTheta(normalize(PatternPosDisk.zx), vec2(0.0, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.001 * length(DiskHitPos), 0.01, 0.1), 0.0, abs(fract((length(DiskHitPos.xz) / max(1e-6, abs(PhysicalSpinA))) * 5.0) - 0.5))) * 0.5) * (1.0 - CurrentResult.a);
            CurrentResult.a += (max(smoothstep(clamp(0.001 * length(DiskHitPos), 0.01, 0.1) / max(0.1, length(DiskHitPos.xz) / abs(PhysicalSpinA)), 0.0, abs(fract(Vec2ToTheta(normalize(PatternPosDisk.zx), vec2(0.0, 1.0)) / k2Pi * 24.0) - 0.5)), smoothstep(clamp(0.001 * length(DiskHitPos), 0.01, 0.1), 0.0, abs(fract((length(DiskHitPos.xz) / max(1e-6, abs(PhysicalSpinA))) * 5.0) - 0.5))) * 0.5) * (1.0 - CurrentResult.a);
        }
    }
    return CurrentResult;
}





bool IsAccretionDiskVisible(float InterR, float OuterR, float Thin, float Hopper, float Bright, float Dark) {
    if (InterR >= OuterR) return false;
    if (Thin <= 0.0 && Hopper == 0.0) return false;
    if (Bright <= 0.0 && Dark < 0.0) return false;
    return true;
}

bool IsJetVisible(float AccretionRate, float JetBright) {
    if (JetBright <= 0.0) return false;
    return true;
    return true;
}

float SolveCubicMaxReal(float P, float K) {
    if (P >= 0.0) return 0.0;
    return 2.0 * sqrt(-P / 3.0) * cos(acos(clamp((3.0 * K) / (2.0 * P) * sqrt(-3.0 / P), -1.0, 1.0)) / 3.0);
}

float SolveQuarticU(float M, float Q, float a, float sign_term, bool is_max_root) {
    float M2 = M * M; float Q2 = Q * Q;
    float c2 = 2.0 * Q2 - 3.0 * M2; float c1 = sign_term * (-2.0 * a * M2); float c0 = Q2 * Q2 - M2 * Q2;
    float u = is_max_root ? 2.2 * M : 0.8 * M; 
    for(int i=0; i<8; i++) {
        float f  = u*u*u*u + c2*u*u + c1*u + c0;
        float df = 4.0*u*u*u + 2.0*c2*u + c1;
        if (abs(df) < 1e-6) break;
        u = u - f / df;
    }
    return abs(u); 
}

float GetDropFrameAngle(float SinThetaStat, float CosThetaStat, float r, float M, float Q, float a, int ObserverMode) {
    if (ObserverMode == 0) return atan(SinThetaStat, CosThetaStat);
    float v_sq = (1.0+0.05*a)*min(0.9999, max(0.0, (2.0 * M * r - Q * Q) * (r*r + a*a) / max(1e-9, r*r * (r*r + a*a) + a*a * (2.0 * M * r - Q * Q)))); 
    return atan(SinThetaStat * sqrt(max(0.0, 1.0 - v_sq)), CosThetaStat + sqrt(v_sq));
}

float GetShadowHalfAngleRN(float r, float M, float Q, int ObserverMode) {
    float r_ps = 0.5 * (3.0 * M + sqrt(max(0.0, 9.0 * M*M - 8.0 * Q*Q)));
    float sin_theta_stat = (r_ps / sqrt(max(1e-6, 1.0 - 2.0 * M / r_ps + Q*Q / (r_ps * r_ps))) / r) * sqrt(max(0.0, 1.0 - 2.0 * M / r + Q*Q / (r*r)));
    return GetDropFrameAngle(sin_theta_stat, ((r >= r_ps - 1e-4) ? 1.0 : -1.0) * sqrt(max(0.0, 1.0 - sin_theta_stat * sin_theta_stat)), r, M, Q, 0.0, ObserverMode);
}





struct TraceResult {
    vec3  EscapeDir;      
    float FreqShift;      
    float Status;         
    vec4  AccumColor;     
    float CurrentSign;    
};

// ---------------------------------------------------------------------------
// Звезда-донор и поток газа с неё (параметры считает src/Star.h).
// Всё задано во вращающейся вместе с орбитой системе: дыра в начале координат,
// звезда на оси +x. Форма звезды - поверхность равного потенциала Роша, поэтому
// заполнившая полость звезда вытянута к дыре каплей с остриём в точке L1.
// Лучи идут по геодезическим, звезда и поток проверяются на каждом их отрезке -
// линзирование (вторые изображения за дырой) получается само.
// размер пикселя (угол) и камера - для мипов текстур и ширины линий
vec3 gCamPos = vec3(0.0);
// Сколько радиусов звезды занимает пиксель в точке попадания. Узор мельче
// пикселя не рисуем, а заменяем его средним - иначе он рябит и шумит.
float gStarFp = 0.0;
// вес узора с частотой f (периодов шума на радиус)
float StarAa(float f) { return 1.0 - smoothstep(0.2, 0.7, f * gStarFp); }

vec3 StarCorot(vec3 p) { float c = cos(g_starD.x), s = sin(g_starD.x); return vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c); }
vec3 StarUnrot(vec3 p) { float c = cos(g_starD.x), s = sin(g_starD.x); return vec3(p.x * c + p.z * s, p.y, -p.x * s + p.z * c); }

float RochePhi(vec3 p, out vec3 grad) {
    float a = g_starA.x, m2 = g_starA.y, w = g_starA.z, xcm = g_starA.w;
    vec3 d2 = p - vec3(a, 0.0, 0.0);
    float r1 = max(length(p), 1e-3), r2 = max(length(d2), 1e-4);
    vec3 c = vec3(p.x - xcm, 0.0, p.z);
    grad = CONST_M * p / (r1 * r1 * r1) + m2 * d2 / (r2 * r2 * r2) - w * w * c;
    return -CONST_M / r1 - m2 / r2 - 0.5 * w * w * dot(c, c);
}

float StarFbm(vec3 p, int oct) {
    float a = 0.5, f = 0.0;
    for (int i = 0; i < oct; i++) { f += a * PerlinNoise(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return f;
}

// erf (Winitzki), точности хватает
float LayerErf(float x) {
    float x2 = x * x;
    return sign(x) * sqrt(1.0 - exp(-x2 * (1.2732395 + 0.147 * x2) / (1.0 + 0.147 * x2)));
}
// Слой газа толщины H у плоскости y = 0: плотность по высоте exp(-y^2/H^2).
// Сколько такого газа на отрезке луча a->b (в единицах длины). Считаем через erf,
// поэтому соседние шаги луча делят столб ровно - ни щелей, ни ступенек, и сбоку
// слой выглядит толстым, а не листом.
float LayerColumn(vec3 a, vec3 b, float H) {
    float L = length(b - a);
    float dy = b.y - a.y;
    if (abs(dy) < 1e-3 * H) { float y = 0.5 * (a.y + b.y) / H; return exp(-y * y) * L; }
    return 0.8862269 * H * abs(LayerErf(b.y / H) - LayerErf(a.y / H)) * L / abs(dy);
}
// Где на куске шага брать узор: случайная точка (кадры копятся) - иначе на косом
// взгляде шаги луча складывались в регулярную штриховку.
float gLayerJit = 0.5;
// Точка отрезка, ближайшая к плоскости: там берём узор и температуру.
vec3 LayerPoint(vec3 a, vec3 b) {
    if (a.y * b.y <= 0.0 && abs(a.y - b.y) > 1e-9) return mix(a, b, a.y / (a.y - b.y));
    return abs(a.y) < abs(b.y) ? a : b;
}

// Частота, с которой свет газа приходит к нам, делённая на испущенную.
// v - скорость газа в осях дыры, p - точка в осях дыры.
float StarFreqRatio(vec3 p, vec3 v, vec4 P, float E) {
    float r = max(length(p), 1.0);
    float ut = inversesqrt(max(1e-3, 1.0 - 2.0 * CONST_M / r - dot(v, v)));
    return 1.0 / max(ut * (E - dot(P.xyz, v)), 1e-3);
}

// Температура точки поверхности. n - направление от центра звезды (система звезды:
// звезда повёрнута к дыре всегда одной стороной). gRatio - ускорение силы тяжести
// относительно полюса: у острия L1 оно почти ноль, там звезда темнее и холоднее.
// Ячейки (Ворлей): расстояния до ближайшей и второй точки. Края ячеек - тёмная сетка,
// как хромосферная сеть на снимках Солнца.
vec2 Worley3(vec3 p) {
    vec3 ip = floor(p), fp = fract(p);
    float F1 = 8.0, F2 = 8.0;
    for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        vec3 o = vec3(float(x), float(y), float(z));
        vec3 r = o + Hash33(ip + o) - fp;
        float d = dot(r, r);
        if (d < F1) { F2 = F1; F1 = d; } else if (d < F2) F2 = d;
    }
    return sqrt(vec2(F1, F2));
}

// Температура точки поверхности. n - направление от центра (в осях звезды),
// gRatio - сила тяжести относительно полюса (у острия L1 она почти ноль),
// neckDir - куда тянутся волокна (к L1), 0 - никуда.
vec3 StarRotY(vec3 v, float a) { float c = cos(a), s = sin(a); return vec3(c * v.x - s * v.z, v.y, s * v.x + c * v.z); }

// Зерно конвекции в фазе ph: гребни шума на трёх масштабах (без ячеек Ворлея)
// Среднее (1-|шум|)^2 для нашего шума - 0.53, им и заменяем то, что мельче пикселя.
const float STAR_GRAN_MEAN = 0.53;
float StarGranOct(vec3 p, float w) {
    if (w <= 0.0) return STAR_GRAN_MEAN;
    float r = 1.0 - abs(PerlinNoise(p));
    return mix(STAR_GRAN_MEAN, r * r, w);
}
float StarGran(vec3 pg, float ph, vec3 w) {
    vec3 o = vec3(ph * 17.3, ph * 7.1, ph * 11.9);
    return 0.5 * StarGranOct(pg + o, w.x) + 0.3 * StarGranOct(pg * 2.3 + 11.0 - o, w.y)
         + 0.2 * StarGranOct(pg * 5.1 + 23.0 + o, w.z);
}

// Карта хромосферы Солнца (SDO, 304 А) на другой звезде: 1 - спокойная поверхность,
// 2-4 - активные области, меньше 0.6 - тёмные волокна. seed крутит и зеркалит карту,
// чтобы у звёзд не было одинаковых лиц.
float StarMapI(vec3 q, float seed, float fp) {
    vec3 h = Hash33(vec3(seed, 3.7, 8.1));
    float lon = atan(q.z, q.x) / 6.2831853 * (h.x > 0.5 ? 1.0 : -1.0) + h.y;
    float lat = asin(clamp(q.y, -1.0, 1.0)) / 3.14159265 * (h.z > 0.5 ? 1.0 : -1.0);
    float r = textureLod(g_sunMap, vec2(lon + 0.5, 0.5 - lat), log2(max(fp / (6.2831853 / 4096.0), 1e-3))).r;
    return r * r * 4.0;
}
float StarSeed() { return floor(g_starC.y * 0.01) + (g_tdeOn != 0 ? g_tdeMisc.z : 0.0); }

// Яркость поверхности: снимок Солнца плюс живая рябь; n - направление от центра звезды.
float StarSurfaceI(vec3 n, float gRatio, vec3 neckDir) {
    float irr = length(neckDir) > 0.5 ? max(dot(n, neckDir), 0.0) : 0.0;
    // Дифференциальное вращение: экватор обгоняет полюса
    n = StarRotY(n, iTime * 0.02 * (1.0 - 0.2 * n.y * n.y));
    float t = iTime * 0.05;
    // плазма ползёт: две копии карты со сдвигом сменяют друг друга
    vec3 cw = vec3(PerlinNoise(n * 14.0 + vec3(3.0, 0.0, t * 2.0)), PerlinNoise(n * 14.0 + vec3(9.0, t * 2.0, 0.0)), PerlinNoise(n * 14.0 + 17.0));
    float I = StarMapI(normalize(n + cw * 0.006), StarSeed(), gStarFp);
    // сетка хромосферы: мелкие зёрна дрожат и перетекают
    float ph = iTime * 0.22, fi = floor(ph), w = smoothstep(0.0, 1.0, ph - fi);
    vec3 pg = n * 95.0 + cw * 3.0;
    vec3 gw = vec3(StarAa(95.0), StarAa(95.0 * 2.3), StarAa(95.0 * 5.1));
    float gran = (mix(StarGran(pg, fi, gw), StarGran(pg, fi + 1.0, gw), w) - STAR_GRAN_MEAN) / sqrt(w * w + (1.0 - w) * (1.0 - w));
    I *= 1.0 + 0.30 * gran;
    // сторону к дыре греет излучение диска
    I *= 1.0 + 0.9 * irr * irr * smoothstep(0.0, 0.3, g_starC.w + 0.1);
    return I * pow(max(gRatio, 0.03), 0.3);   // гравитационное потемнение (фон Цейпель)
}

// Цвет по температуре чуть насыщеннее: тонмаппинг потом съедает насыщенность,
// и звезда 4-5 тысяч К выходила бежевой, а не оранжевой.
vec3 DonorColorK(float T, float k) {
    vec3 c = KelvinToRgb(T);
    float m = max(max(c.r, c.g), max(c.b, 1e-4));
    return pow(c / m, vec3(k)) * m;
}
vec3 DonorColor(float T) { return DonorColorK(T, 1.8); }

void SegSegClosest(vec3 p1, vec3 q1, vec3 p2, vec3 q2, out float s, out float t) {
    vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
    float c = dot(d1, r), b = dot(d1, d2);
    float den = a * e - b * b;
    s = (den > 1e-9) ? clamp((b * f - c * e) / den, 0.0, 1.0) : 0.0;
    t = (b * s + f) / max(e, 1e-9);
    if (t < 0.0) { t = 0.0; s = clamp(-c / max(a, 1e-9), 0.0, 1.0); }
    else if (t > 1.0) { t = 1.0; s = clamp((b - c) / max(a, 1e-9), 0.0, 1.0); }
}

// Поток на отрезке луча a->b (система звезды). Возвращает цвет и непрозрачность,
// sOut - где на отрезке (0..1) луч ближе всего к струе.
vec4 StreamSample(vec3 a, vec3 b, vec3 Aw, vec4 P, float E, out float sOut) {
    sOut = 2.0;
    float flow = g_starC.w;
    if (flow <= 0.001) return vec4(0.0);
    float wmax = g_streamV[0].w * 3.5;
    if (min(a.y, b.y) > wmax || max(a.y, b.y) < -wmax) return vec4(0.0);
    vec3 ab = b - a;
    float tc = clamp(dot(g_streamC.xyz - a, ab) / max(dot(ab, ab), 1e-9), 0.0, 1.0);
    if (length(a + ab * tc - g_streamC.xyz) > g_streamC.w + wmax) return vec4(0.0);

    float best = 1e9, bs = 0.0, bt = 0.0; int bi = 0;
    for (int i = 0; i < 31; i++) {
        float s, t;
        SegSegClosest(a, b, g_streamP[i].xyz, g_streamP[i + 1].xyz, s, t);
        float w = mix(g_streamV[i].w, g_streamV[i + 1].w, t);
        float d = length(a + ab * s - mix(g_streamP[i].xyz, g_streamP[i + 1].xyz, t)) / w;
        if (d < best) { best = d; bs = s; bt = t; bi = i; }
    }
    if (best > 3.2) return vec4(0.0);
    vec3 P0 = g_streamP[bi].xyz, P1 = g_streamP[bi + 1].xyz;
    float w = mix(g_streamV[bi].w, g_streamV[bi + 1].w, bt);
    vec3 pc = mix(P0, P1, bt);
    vec3 tg = normalize(P1 - P0);
    vec3 dr = length(ab) > 1e-6 ? normalize(ab) : tg;
    float sinT = max(length(cross(dr, tg)), 0.18);
    // доля столба на этот шаг луча (erf): шаги делят столб без щелей и двойного счёта
    float Lc = length(ab);
    float x0 = dot(pc - a, dr);
    vec3 cp = a + dr * x0;
    best = length(cp - pc) / w;
    float kk = sinT / w;
    float fCore = 0.5 * (LayerErf(kk * 1.265 * (Lc - x0)) - LayerErf(-kk * 1.265 * x0));
    float fGlow = 0.5 * (LayerErf(kk * 0.674 * (Lc - x0)) - LayerErf(-kk * 0.674 * x0));
    vec3 o = (cp - pc) / w;
    vec3 n1 = vec3(0.0, 1.0, 0.0), n2 = normalize(cross(tg, n1));
    float u = (float(bi) + bt) / 31.0;

    // метка газа - когда он сорвался с L1; узор плывёт вместе с газом и разгоняется к диску
    float tau = mix(g_streamP[bi].w, g_streamP[bi + 1].w, bt);
    float tauEnd = max(g_streamP[31].w, 1.0);
    float label = (g_starD.y - tau) * 6.0 / tauEnd;
    float c1 = dot(o, n1), c2 = dot(o, n2);
    float tw = label * 0.7;                                    // струя слегка закручена
    vec2 cr = vec2(c1 * cos(tw) - c2 * sin(tw), c1 * sin(tw) + c2 * cos(tw));
    float nz = PerlinNoise(vec3(label * 0.7, cr * 2.2)) + 0.55 * PerlinNoise(vec3(label * 1.4 + 5.0, cr * 4.8));
    float sr = max(1.0 - abs(PerlinNoise(vec3(label * 0.45 + 21.0, cr * 3.0))) * 1.7, 0.0);
    float dens = 0.07 + 0.50 * smoothstep(-0.35, 0.7, nz) + 0.95 * sr * sr * sr;
    // плотное горячее ядро и светящаяся оболочка; в начале струя толще, дальше редеет
    // у диска струя расплывается (Star.h) - то же вещество на большей ширине, реже
    float sp = max((u - 0.8) / 0.2, 0.0);
    float spread = 1.0 + 2.2 * sp * sp;
    float core = exp(-best * best * 1.6) * dens * mix(1.6, 0.6, u) / (spread * spread);
    float tauOpt = core * fCore * flow * 4.6 / sinT;
    float glowA = 0.17 * exp(-best * best / 2.2) * (0.6 + 0.4 * dens) * fGlow * flow / sinT / spread;
    float alpha = 1.0 - exp(-tauOpt);

    vec3 vel = StarUnrot(mix(g_streamV[bi].xyz, g_streamV[bi + 1].xyz, bt));
    vec3 pw = StarUnrot(pc);
    float g = StarFreqRatio(pw, vel, P, E);
    // газ греется, пока падает: у звезды её цвет, к диску жёлто-оранжевый
    float T = mix(g_starC.y * 0.94, 10500.0, u * u) + 3500.0 * sp;   // разогревается, падая, и у диска тормозится
    float hot = 0.84 + 0.3 * exp(-best * best * 1.6) * dens;     // к краю холоднее и краснее
    float gs = exp(0.6 * log(max(g, 1e-3)));
    float br = min(gs * gs * gs, 1.8) * g_starC.z * 0.8 * min(spread * spread * 0.45, 1.8) * (1.15 + 1.3 * u * u);
    // у горла это ещё вещество фотосферы: тот же насыщенный цвет и яркость, что у
    // поверхности, иначе основание струи ложилось на звезду серым пятном
    float base = 1.0 - smoothstep(0.0, 0.3, u);
    float ks = mix(1.8, 2.6, base);
    br *= 1.0 + 0.35 * base;
    vec3 col = GasToDisk(DonorColorK(T * gs * hot, ks) * br * alpha + DonorColorK(T * gs * 0.78, ks) * br * glowA * (1.0 - alpha), length(pw.xz), g);
    sOut = clamp(x0 / max(Lc, 1e-6), 0.0, 1.0);
    // у диска газ светится поверх него и почти не заслоняет: вдоль струи сбоку
    // набиралась большая толщина, и она ложилась на яркий диск тёмной копотью
    float wd = gDiskArgG > 0.0 ? smoothstep(gDiskOutG * 1.9, gDiskOutG * 1.05, length(pw.xz)) : 0.0;
    // газ разреженный: светит сильнее, чем заслоняет - перед звездой не серая пелена
    return vec4(col, alpha * 0.45 * (1.0 - 0.85 * wd));
}

// Горячее пятно, где струя врезается в край диска: ровное свечение, без вспышек.
vec4 HotSpotSample(vec3 a, vec3 b, vec4 P, float E, out float sOut) {
    sOut = 2.0;
    if (g_starC.w <= 0.001) return vec4(0.0);
    vec3 ab = b - a;
    // удар растекается по орбите: пятно вытянуто вдоль движения газа втрое
    vec3 hc = g_starHot.xyz;
    vec3 tg = normalize(vec3(hc.z, 0.0, -hc.x) + 1e-5);
    hc += tg * g_starHot.w * 1.2;                     // и чуть снесено вперёд
    float L = length(ab);
    if (L < 1e-6) return vec4(0.0);
    vec3 dr = ab / L;
    // ближайшая точка на прямой луча (не обрезая отрезком), а доля пятна на этот шаг -
    // через erf: шаги делят пятно без щелей и двойного счёта (были полумесяцы на стыках)
    float x0 = dot(hc - a, dr);
    vec3 dv = a + dr * x0 - hc;
    float along = dot(dv, tg);
    float d = length(vec2(along / 3.0, length(dv - along * tg))) / g_starHot.w;
    if (d > 3.0) return vec4(0.0);
    float wr = g_starHot.w * mix(1.0, 3.0, abs(dot(dr, tg)));
    float frac = 0.5 * (LayerErf((L - x0) / wr) - LayerErf(-x0 / wr));
    if (frac < 1e-4) return vec4(0.0);
    float s = clamp(x0 / L, 0.0, 1.0);
    float tz = PerlinNoise(vec3(along / g_starHot.w * 0.8 + g_starD.y * 0.02, dv.y / g_starHot.w, 3.3));
    float tauOpt = 0.6 * exp(-d * d) * (0.7 + 0.3 * tz) * g_starC.w * frac;
    float alpha = 1.0 - exp(-tauOpt);
    vec3 pw = StarUnrot(g_starHot.xyz);
    float g = StarFreqRatio(pw, StarUnrot(g_streamV[31].xyz), P, E);
    // ударный фронт: газ сжат и нагрет - в центре бело-голубой, к краям остывает в цвет диска
    float heat = exp(-d * d * 1.5);
    vec3 shock = KelvinToRgb(mix(7000.0, 14000.0, heat) * g) * min(g * g * g, 2.0) * g_starC.z * (0.07 + 0.09 * heat);
    vec3 col = mix(GasToDisk(shock, length(pw.xz), g), shock, 0.6 * heat);
    sOut = s;
    return vec4(col * alpha, alpha * 0.3);
}


// Газ струи, врезавшись в диск, не останавливается: он кружит по кеплеровым
// орбитам и медленно уходит внутрь - наматывается на диск витками до самой дыры.
// Радиальная скорость kappa * v_orb даёт логарифмическую спираль; во вращающейся
// со звездой системе её форма неподвижна, а газ течёт вдоль неё.
// Это слой газа с толщиной ~0.07 r: в нём спиральные рукава, между ними - разреженный газ.
// Плотность рукава в точке p (система звезды), заодно температура и скорость.
float SpiralDensity(vec3 p, out float T, out vec3 v) {
    float rE = g_spiral.x, phiE = g_spiral.y, kap = g_spiral.z, left = g_spiral.w;
    float rIn = g_spiral2.x, wE = g_spiral2.y;
    T = 0.0; v = vec3(0.0);
    float r = length(p.xz);
    if (r > rE + 3.0 * wE || r < rIn) return 0.0;
    float rr = min(r, rE);
    float sqM = sqrt(CONST_M);
    float Wo = g_starA.z;
    // время пути от края и угол, на который газ успел провернуться (во вращающейся системе)
    float tauR = (2.0 / 3.0) * (pow(rE, 1.5) - pow(rr, 1.5)) / (kap * sqM);
    float phiS = phiE + log(rE / rr) / kap - Wo * tauR;
    float phi = atan(-p.z, p.x);
    float dphi = phi - phiS;
    dphi -= 6.2831853 * floor(dphi / 6.2831853 + 0.5);
    float dphidr = 1.0 / (kap * rr) + Wo * sqrt(rr) / (kap * sqM);
    float sp = 1.0 / (rr * dphidr);                      // тангенс угла закрутки
    float d = rr * dphi * sp * inversesqrt(1.0 + sp * sp);
    float w = wE * pow(rr / rE, 0.6) * (0.8 + 0.4 * left);
    float dn = d / w;
    float edge = smoothstep(rE + 2.0 * wE, rE - wE, r);
    float merge = smoothstep(rIn, rIn + 0.35 * (rE - rIn), rr);
    // узор течёт вместе с газом; по высоте свой, чтобы край слоя был клочковатым
    // метка газа: у края спирали она меняется по радиусу очень быстро - частота
    // маленькая, иначе там вылезала «гребёнка» из полос
    float label = (g_starD.y - tauR) * 0.012;
    float hz = p.y / (0.07 * rr + 0.3);
    float nz = PerlinNoise(vec3(label, dn * 1.1, hz * 1.2)) + 0.6 * PerlinNoise(vec3(label * 1.7 + 9.0, dn * 2.4, hz * 2.4 + 1.7))
             + 0.3 * PerlinNoise(vec3(p.x, p.y * 2.0, p.z) * (5.0 / rr) + label);
    float dens = 0.25 + 0.75 * smoothstep(-0.6, 0.75, nz);
    // Сдвиг вытягивает турбулентность в нити вдоль потока: поперёк рукава частые,
    // вдоль - длинные. Плюс сгустки, которые плывут по витку к дыре.
    float s1 = 1.0 - abs(PerlinNoise(vec3(label * 0.35 + 3.0, dn * 3.2, hz * 1.6)));
    float s2 = 1.0 - abs(PerlinNoise(vec3(label * 0.6 + 8.0, dn * 7.5, hz * 2.5 + 4.0)));
    float strand = 0.55 + 0.3 * s1 * s1 * s1 + 0.25 * s2 * s2 * s2;
    float clump = 0.8 + 0.4 * smoothstep(-0.2, 0.6, PerlinNoise(vec3(label * 2.2, dn * 0.6, 7.7)));
    // передний край витка сжат ударом о внутренний газ, задний расплывается
    float prof = dn > 0.0 ? dn * dn * 1.3 : dn * dn * 0.45;
    float arm = exp(-prof) * dens * strand * clump + 0.14 * exp(-dn * dn / 6.0) * (0.5 + 0.5 * dens);
    // между витками - разреженный газ: получается диск со спиралью, а не одна линия
    float sheet = 0.07 * (0.4 + 0.6 * dens) * smoothstep(rE, 0.7 * rE, r);
    float rho = (arm + sheet) * merge * edge * min(left * 1.5, 1.0);
    vec3 pw = StarUnrot(p);
    float Om = sqrt(CONST_M / (rr * rr * rr));
    v = Om * vec3(pw.z, 0.0, -pw.x) - kap * sqrt(CONST_M / rr) * normalize(pw);
    // газ греется, уходя внутрь: от оранжевого к жёлто-белому, без синевы
    float x = 1.0 - rr / rE;
    T = mix(4700.0, 7600.0, x * x) * mix(0.9, 1.04, dens) * (0.96 + 0.06 * strand);
    // внутренние витки греются трением - светят ярче, но уже цветом диска (GasToDisk)
    return rho * (1.0 + 0.25 * x * x) * 0.8;
}
vec4 SpiralSample(vec3 a, vec3 b, vec4 P, float E, out float sOut) {
    sOut = 2.0;
    if (g_spiralOn == 0) return vec4(0.0);
    float rE = g_spiral.x;
    float Hmax = 0.07 * rE + 0.3;
    if (min(a.y, b.y) > 3.0 * Hmax || max(a.y, b.y) < -3.0 * Hmax) return vec4(0.0);
    float rmin = min(length(a.xz), length(b.xz));
    if (rmin > rE * 1.3 && length((b - a).xz) < rmin * 0.5) return vec4(0.0);
    // длинный косой отрезок делим: узор берётся в одной точке на кусок
    float rm = max(length(LayerPoint(a, b).xz), 1.0);
    int n = clamp(int(ceil(length((b - a).xz) / max(0.12 * rm, 0.4))), 1, 4);
    vec3 em = vec3(0.0); float tau = 0.0;
    for (int k = 0; k < 4; k++) {
        if (k >= n) break;
        vec3 a2 = mix(a, b, float(k) / float(n)), b2 = mix(a, b, float(k + 1) / float(n));
        vec3 pm = mix(a2, b2, gLayerJit);
        float r = length(pm.xz);
        float H = 0.07 * r + 0.3;
        if (min(a2.y, b2.y) > 3.0 * H || max(a2.y, b2.y) < -3.0 * H) continue;
        float T; vec3 v;
        float rho = SpiralDensity(pm, T, v);
        if (rho < 1e-4) continue;
        float dt = rho * 1.3 / H * LayerColumn(a2, b2, H);
        float g = StarFreqRatio(StarUnrot(pm), v, P, E);
        float gs = exp(0.6 * log(max(g, 1e-3)));     // доплер мягче: без белого пересвета
        // над диском газ светится как диск и почти не заслоняет его - иначе ложился
        // тёмной серой полосой поперёк яркого диска
        float wd = smoothstep(gDiskOutG * 2.0, gDiskOutG * 0.9, r);
        vec3 c = GasToDisk(DonorColor(T * gs) * min(gs * gs * gs, 1.8) * g_starC.z * 0.4 * (1.0 + 0.4 * wd), r, g);
        float a = 1.0 - exp(-dt);
        em += c * a * exp(-tau);
        tau += dt * (1.0 - wd);        // над диском - только свечение, иначе сбоку копоть
    }
    if (dot(em, vec3(1.0)) < 1e-6 && tau < 1e-5) return vec4(0.0);
    sOut = 0.5;
    return vec4(em, 1.0 - exp(-tau));
}

// Цвет точки поверхности: потемнение и покраснение к краю, доплер и красное смещение.
// Яркость -> цвет: тёмный густой тон звезды, её цвет, почти белый. У звезды в 4-6 тысяч
// градусов это рыже-золотое Солнце, у холодной - тёмно-красная, у горячей - голубая.
vec3 StarRamp(float x, float T) {
    vec3 k = KelvinToRgb(T);
    k /= max(max(k.r, k.g), max(k.b, 1e-4));
    vec3 h = pow(k, vec3(4.0));
    vec3 c = mix(h * h * 0.3, h * 0.92, smoothstep(0.0, 0.45, x));
    c = mix(c, mix(h, k * k, 0.45), smoothstep(0.35, 0.8, x));
    c = mix(c, mix(k * k, k, 0.5), smoothstep(0.75, 1.25, x));
    c = mix(c, mix(k, vec3(1.0), 0.6), smoothstep(1.2, 1.9, x));
    return c * (0.35 + 0.65 * min(x, 1.6));
}
vec3 StarSurfaceColor(float I, float mu, float g) {
    I *= 0.85 + 0.35 * (1.0 - mu) * (1.0 - mu);          // хромосфера к краю светлее: слой толще
    return StarRamp(pow(max(I, 0.0), 1.25) * 0.55, clamp(g_starC.y * g, 1500.0, 30000.0)) * min(pow(g, 3.0), 4.0) * g_starC.z * 0.85;
}

// Свечение над поверхностью на единицу длины (в радиусах): хромосфера, рваная плазма
// и редкие высокие выбросы (протуберанцы), сверху широкое красное сияние.
vec3 StarHalo(vec3 n, float hs) {
    // у гиганта хромосфера тусклая на фоне фотосферы: светлой каймы по краю нет
    float chromo = exp(-hs / 0.012) * 0.35;
    float plasma = 0.0;
    if (hs < 0.6) {
        float tt = g_starD.y * 0.004 + iTime * 0.03;
        float rn = StarFbm(n * 16.0 + vec3(0.0, tt, hs * 3.0), 3) * 0.5 + 0.5;
        float tong = StarFbm(n * 5.0 + vec3(tt * 0.5, 0.0, 0.0), 2) * 0.5 + 0.5;
        float prom = smoothstep(0.62, 0.8, StarFbm(n * 3.0 + vec3(3.0, tt * 0.3, 0.0), 3) * 0.5 + 0.5);
        float H = 0.02 + 0.06 * rn * rn * tong + 0.1 * prom * rn;
        plasma = exp(-hs / H) * (0.25 + 0.75 * rn) * 0.4;
    }
    float glow = 0.03 * exp(-hs / 0.35) + 0.02 * exp(-hs / 0.08);
    return (StarRamp(0.5, g_starC.y) * (chromo + plasma) + DonorColor(g_starC.y * 0.62) * glow) * g_starC.z * 0.9;
}

vec4 StarBlend(vec4 R, vec4 c) {
    R.rgb += (1.0 - R.a) * c.rgb;
    R.a += (1.0 - R.a) * c.a;
    return R;
}

// Звезда, её хромосфера и поток на отрезке геодезической A->B (оси дыры, A ближе к камере).
vec4 StarColor(vec4 Result, vec3 A, vec3 B, vec4 P, float E, float phase) {
    vec3 a = StarCorot(A), b = StarCorot(B);
    gLayerJit = phase;
    float sStr, sHot;
    vec4 str = StreamSample(a, b, A, P, E, sStr);
    vec4 hot = HotSpotSample(a, b, P, E, sHot);
    float sSp; vec4 spi = SpiralSample(a, b, P, E, sSp);
    // спираль лежит в плоскости диска, звезда далеко от неё - кладём сразу
    if (sSp < 1.5) Result = StarBlend(Result, spi);
    // пятно и струя - что ближе к камере, то раньше
    if (sHot < sStr) { vec4 t4 = str; str = hot; hot = t4; float ts = sStr; sStr = sHot; sHot = ts; }

    vec3 S = vec3(g_starA.x, 0.0, 0.0);
    float R0 = g_starB.z, bound = g_starC.x;
    vec3 ab = b - a; float L = length(ab);
    if (L < 1e-6 || R0 < 1e-3) {
        if (sStr < 1.5) Result = StarBlend(Result, str);
        if (sHot < 1.5) Result = StarBlend(Result, hot);
        return Result;
    }
    vec3 dir = ab / L;
    vec3 oc = a - S;
    float bb = dot(oc, dir), cc = dot(oc, oc) - bound * bound, disc = bb * bb - cc;
    float t0 = 2.0 * L, t1 = -1.0;
    if (disc > 0.0) { float sq = sqrt(disc); t0 = max(-bb - sq, 0.0); t1 = min(-bb + sq, L); }

    if (t1 > t0) {
        float phiS = g_starB.y, gS = g_starB.w, xL1 = g_starB.x;
        float t = t0;
        float lastF = 1.0; float lastT = t0;
        vec3 halo = vec3(0.0);
        for (int i = 0; i < 110; i++) {
            if (t > t1) break;
            vec3 p = a + dir * t;
            vec3 gr; float phi = RochePhi(p, gr);
            // высота над поверхностью в радиусах звезды: по местной силе тяжести, а не
            // по полюсной - у L1 тяжесть почти ноль, и широкая зона вокруг горла
            // считалась «у самой поверхности» и светилась плитой
            float h = (phi - phiS) / max(length(gr), 0.12 * gS) / R0;
            bool behindL1 = p.x < xL1;             // за L1 - уже полость дыры, без скачка на плоскости
            if (behindL1) h = max(h, (xL1 - p.x) / R0 + 1e-3);
            if (h < 0.0) {
                // попали в поверхность: уточняем делением пополам
                float lo = lastT, hi = t;
                for (int k = 0; k < 6; k++) {
                    float m = 0.5 * (lo + hi); vec3 gm;
                    if (RochePhi(a + dir * m, gm) < phiS) hi = m; else lo = m;
                }
                vec3 ps = a + dir * hi;
                vec3 gs; RochePhi(ps, gs);
                vec3 N = normalize(gs);
                float mu = clamp(dot(N, -dir), 0.0, 1.0);
                vec3 n = normalize(ps - S);
                vec3 pw = StarUnrot(ps);
                gStarFp = length(pw - gCamPos) * gPixAng / (R0 * max(mu, 0.2));
                float T = StarSurfaceI(n, length(gs) / gS, vec3(-1.0, 0.0, 0.0));
                vec3 v = g_starA.z * vec3(pw.z, 0.0, -pw.x);               // звезда кружит как целое
                float g = StarFreqRatio(pw, v, P, E);
                vec3 col = StarSurfaceColor(T, mu, g);
                float sHit = (t0 + hi) / L;
                Result.rgb += (1.0 - Result.a) * halo;
                if (sStr < sHit) Result = StarBlend(Result, str);
                if (sHot < sHit) Result = StarBlend(Result, hot);
                Result.rgb += (1.0 - Result.a) * col;
                Result.a = 1.0;
                return Result;
            }
            vec3 n = normalize(p - S);
            float hs = max(h, 0.0);
            float stp = clamp(hs * R0 * 0.4, 0.004 * R0, 0.08 * R0);
            float ds = min(stp, t1 - t + 1e-4);
            halo += StarHalo(n, hs) * (ds / R0);
            lastT = t;
            t += (i == 0) ? ds * phase : ds;
        }
        Result.rgb += (1.0 - Result.a) * halo;
    }
    if (sStr < 1.5) Result = StarBlend(Result, str);
    if (sHot < 1.5) Result = StarBlend(Result, hot);
    return Result;
}


// ---------------------------------------------------------------------------
// Приливное разрушение (src/Tde.h). Звезда - эллипсоид, вытянутый к дыре, потом
// растворяется в струе. Струя - цепочка кусков газа из текстуры g_tdeTex:
// строка 0 - позиция и толщина (минус - разрыв), 1 - скорость и температура,
// 2 - плотность и метка вещества, 3 - шары отсечения по 16 отрезков.
vec4 TdeTex(int row, int i) { return texelFetch(g_tdeTex, ivec2(i, row), 0); }
// У перицентра звезда летит ~0.3c: честный доплер g^4 делал одну сторону чёрной.
// Сдвиг оставляем, но мягче (в логарифме вдвое).
float TdeSoftG(float g) { return exp(0.45 * log(max(g, 1e-3))); }

float TdeField(vec3 p, out vec3 N, out vec3 nUnit) {
    vec3 c = g_tdeStar.xyz; float R = g_tdeStar.w;
    vec3 e = g_tdeAxis.xyz; float s = max(g_tdeAxis.w, 1.0);
    vec3 q = p - c; float al = dot(q, e); vec3 pe = q - al * e;
    float sp = inversesqrt(s);                 // поперёк сжимается: объём тот же
    vec3 u = e * (al / s) + pe / sp;
    float rho = length(u);
    nUnit = u / max(rho, 1e-6);
    N = normalize(e * al / (s * s) + pe / (sp * sp) + 1e-7);
    return rho - R;
}

vec4 TdeStarColor(vec4 Result, vec3 a, vec3 b, vec4 P, float E, float phase) {
    float fade = g_tdeMisc.y;
    if (fade <= 0.002) return Result;
    float R0 = g_tdeStar.w, s = max(g_tdeAxis.w, 1.0);
    vec3 ab = b - a; float L = length(ab);
    if (L < 1e-6) return Result;
    vec3 dir = ab / L;
    float bound = R0 * s * 1.05 + 0.5 * R0;
    vec3 oc = a - g_tdeStar.xyz;
    float bb = dot(oc, dir), cc = dot(oc, oc) - bound * bound, disc = bb * bb - cc;
    if (disc <= 0.0) return Result;
    float sq = sqrt(disc);
    float t0 = max(-bb - sq, 0.0), t1 = min(-bb + sq, L);
    if (t1 <= t0) return Result;
    vec3 halo = vec3(0.0);
    float t = t0, lastT = t0;
    for (int i = 0; i < 110; i++) {
        if (t > t1) break;
        vec3 p = a + dir * t;
        vec3 N, nu; float F = TdeField(p, N, nu);
        float h = F / R0;
        if (h < 0.0) {
            float lo = lastT, hi = t;
            for (int k = 0; k < 6; k++) {
                float m = 0.5 * (lo + hi); vec3 N2, n2;
                if (TdeField(a + dir * m, N2, n2) < 0.0) hi = m; else lo = m;
            }
            vec3 ps = a + dir * hi;
            TdeField(ps, N, nu);
            float mu = clamp(dot(N, -dir), 0.0, 1.0);
            gStarFp = length(ps - gCamPos) * gPixAng / (R0 * max(mu, 0.2));
            float T = StarSurfaceI(nu, 1.0, vec3(0.0));
            float g = TdeSoftG(StarFreqRatio(ps, g_tdeStarVel.xyz, P, E));
            vec3 col = StarSurfaceColor(T, mu, g);
            Result.rgb += (1.0 - Result.a) * halo * fade;
            Result.rgb += (1.0 - Result.a) * col * fade;
            Result.a += (1.0 - Result.a) * fade;
            return Result;
        }
        float hs = max(h, 0.0);
        float stp = clamp(hs * R0 * 0.4, 0.004 * R0, 0.08 * R0);
        float ds = min(stp, t1 - t + 1e-4);
        halo += StarHalo(nu, hs) * (ds / R0);
        lastT = t;
        t += (i == 0) ? ds * phase : ds;
    }
    Result.rgb += (1.0 - Result.a) * halo * fade;
    return Result;
}

// erf (Winitzki), точности хватает
float TdeErf(float x) {
    float x2 = x * x;
    return sign(x) * sqrt(1.0 - exp(-x2 * (1.2732395 + 0.147 * x2) / (1.0 + 0.147 * x2)));
}
// Доля столба гауссовой трубки, которая приходится на шаг луча длины L: x0 - где
// вдоль шага луч ближе всего к оси, k = sin(угла)/толщина. Сумма по шагам = 1,
// поэтому ни щелей, ни двойного счёта на стыках шагов при любой их длине.
float TdeColumnPart(float x0, float L, float k) {
    return 0.5 * (TdeErf(k * (L - x0)) - TdeErf(-k * x0));
}

// Вклад одного отрезка струи (i -> i+1) в отрезок луча a->b.
vec4 TdeSegContribution(vec3 a, vec3 b, int i, float s, float t, float dn, out float hot, out float glow) {
    vec4 p0 = TdeTex(0, i), p1 = TdeTex(0, i + 1);
    vec3 ab = b - a;
    vec3 dr = normalize(ab);
    float w = mix(p0.w, abs(p1.w), t);
    vec3 pc = mix(p0.xyz, p1.xyz, t);
    // направление струи плавно меняется вдоль отрезка, иначе на стыках скачет яркость
    vec3 tg = p1.xyz - p0.xyz;
    vec4 pm = TdeTex(0, max(i - 1, 0)), pn = TdeTex(0, min(i + 2, 511));
    vec3 tg0 = pm.w > 0.0 ? p1.xyz - pm.xyz : tg, tg1 = p1.w > 0.0 ? pn.xyz - p0.xyz : tg;
    if (length(tg0) > 1e-6 && length(tg1) > 1e-6) tg = mix(normalize(tg0), normalize(tg1), t);
    tg = length(tg) > 1e-6 ? normalize(tg) : dr;
    float sinT = max(length(cross(dr, tg)), 0.2);
    // где луч ближе всего к оси (вдоль шага, без зажима) и насколько близко
    float Lc = length(ab);
    float x0 = dot(pc - a, dr);
    vec3 cp = a + dr * x0;
    dn = length(cp - pc) / w;
    float kk = sinT / w;
    float fCore = TdeColumnPart(x0, Lc, kk * 1.265);           // ядро exp(-1.6 d^2)
    float fGlow = TdeColumnPart(x0, Lc, kk * 0.674);           // свечение exp(-d^2/2.2)
    float fShell = TdeColumnPart(x0, Lc, kk * 0.577);          // оболочка exp(-d^2/3)
    vec4 q0 = TdeTex(2, i), q1 = TdeTex(2, i + 1);
    float sig = mix(q0.x, q1.x, t);
    float lab = mix(q0.y, q1.y, t) * 512.0;
    vec3 n1 = normalize(cross(tg, abs(tg.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec3 n2 = cross(tg, n1);
    vec3 o = (cp - pc) / w;
    // волокна закручены вдоль струи, как жгут: поворачиваем сечение по метке
    float tw = lab * 0.05;
    float c1 = dot(o, n1) * cos(tw) - dot(o, n2) * sin(tw);
    float c2 = dot(o, n1) * sin(tw) + dot(o, n2) * cos(tw);
    float nz = PerlinNoise(vec3(lab * 0.012, c1 * 1.6, c2 * 1.6)) + 0.6 * PerlinNoise(vec3(lab * 0.03 + 5.0, c1 * 4.0, c2 * 4.0))
             + 0.35 * PerlinNoise(vec3(lab * 0.07 + 9.0, c1 * 8.0, c2 * 8.0));
    // тонкие яркие жгуты - сжатый газ вдоль магнитного поля
    float sr = max(1.0 - abs(PerlinNoise(vec3(lab * 0.02 + 21.0, c1 * 3.1, c2 * 3.1))) * 1.6, 0.0);
    float dens = 0.10 + 0.62 * smoothstep(-0.4, 0.7, nz) + 1.1 * sr * sr * sr * sr;
    float edge = smoothstep(3.0, 2.0, dn);
    // плотное горячее ядро и разреженная светящаяся оболочка
    float core = exp(-dn * dn * 1.6);
    float tj = sig * (dens * core * 2.0 * fCore + 0.05 * exp(-dn * dn / 3.0) * edge * fShell) / sinT;
    hot = 0.82 + 0.38 * core * dens;                      // к краю газ холоднее и краснее
    glow = sig * 0.46 * exp(-dn * dn / 2.2) * edge * (0.6 + 0.4 * dens) * fGlow / sinT;
    return vec4(pc, tj);
}

vec4 TdeStreamSample(vec3 a, vec3 b, vec4 P, float E, vec3 dp) {
    float sf = g_tdeMisc.x;
    if (sf <= 0.001) return vec4(0.0);
    vec3 ab = b - a; float L2 = max(dot(ab, ab), 1e-12);
    // Ищем ближайший к лучу отрезок и, если есть, второй - с другой петли струи.
    // Если складывать все отрезки рядом, на изгибах стыки считались дважды (штриховка).
    float d1 = 1e9, d2 = 1e9; int i1 = -1, i2 = -1; float s1 = 0.0, t1 = 0.0, s2 = 0.0, t2 = 0.0;
    for (int sc = 0; sc < 8; sc++) {
      vec4 ss = g_tdeSup[sc];
      if (ss.w <= 0.0) continue;
      float tq = clamp(dot(ss.xyz - a, ab) / L2, 0.0, 1.0);
      if (length(a + ab * tq - ss.xyz) > ss.w) continue;
      for (int cc = 0; cc < 8; cc++) {
        int ch = sc * 8 + cc;
        vec4 bs = TdeTex(3, ch);
        if (bs.w <= 0.0) continue;
        float tc = clamp(dot(bs.xyz - a, ab) / L2, 0.0, 1.0);
        if (length(a + ab * tc - bs.xyz) > bs.w) continue;
        // капсула куска - точнее шара для длинных отрезков
        vec4 ca = TdeTex(3, 64 + 2 * ch), cb = TdeTex(3, 65 + 2 * ch);
        float cs, ct; SegSegClosest(a, b, ca.xyz, cb.xyz, cs, ct);
        if (length(a + ab * cs - mix(ca.xyz, cb.xyz, ct)) > ca.w) continue;
        for (int j = 0; j < 8; j++) {
            int i = ch * 8 + j;
            if (i >= 511) break;
            vec4 p0 = TdeTex(0, i);
            if (p0.w <= 0.0) continue;            // мёртвый кусок или разрыв к следующему
            vec4 p1 = TdeTex(0, i + 1);
            float s, t; SegSegClosest(a, b, p0.xyz, p1.xyz, s, t);
            vec3 pc = mix(p0.xyz, p1.xyz, t);
            float dn = length(a + ab * s - pc) / mix(p0.w, abs(p1.w), t);
            if (dn > 3.0) continue;
            if (dn < d1) {
                if (i1 >= 0 && abs(i1 - i) > 6) { d2 = d1; i2 = i1; s2 = s1; t2 = t1; }
                d1 = dn; i1 = i; s1 = s; t1 = t;
            } else if (dn < d2 && abs(i1 - i) > 6) { d2 = dn; i2 = i; s2 = s; t2 = t; }
        }
      }
    }
    if (i1 < 0) return vec4(0.0);
    float tau = 0.0; vec3 em = vec3(0.0), gl = vec3(0.0);
    for (int k = 0; k < 2; k++) {
        int i = (k == 0) ? i1 : i2;
        if (i < 0) continue;
        float s = (k == 0) ? s1 : s2, t = (k == 0) ? t1 : t2, dn = (k == 0) ? d1 : d2;
        float hot, glow;
        vec4 c = TdeSegContribution(a, b, i, s, t, dn, hot, glow);
        vec4 v0 = TdeTex(1, i), v1 = TdeTex(1, i + 1);
        vec3 vel = mix(v0.xyz, v1.xyz, t);
        float T = mix(v0.w, v1.w, t);
        float g = TdeSoftG(StarFreqRatio(c.xyz, vel, P, E));
        float heat = clamp(T / g_starC.y, 1.0, 2.0);
        float bright = mix(0.9, 0.5, clamp(heat - 1.0, 0.0, 1.0)) * g_starC.z * min(g * g * g, 2.0);
        tau += c.w;
        float rc = length(c.xyz);
        // свежесорванный газ - ещё звезда (её цвет), в цвет диска уходит только после удара
        float dk = mix(TdeTex(2, i).z, TdeTex(2, i + 1).z, t);
        // ядро не выбеливаем: у газа тот же цвет, что был у звезды
        // у дыры газ сжат приливом и раскалён: от цвета звезды на хвостах до бело-голубого
        float near_ = exp(-max(rc - 9.0, 0.0) / 11.0);
        T *= (1.0 + 2.1 * near_) * mix(0.76, 1.0, exp(-max(rc - 9.0, 0.0) / 34.0)); bright *= 1.10 + 1.25 * near_;
        vec3 cs = DonorColorK(T * g * hot, 2.0) * bright, cg = DonorColorK(T * g * 0.80, 2.2) * bright;
        em += mix(cs, GasToDisk(cs, rc, g), dk) * c.w;
        gl += mix(cg, GasToDisk(cg, rc, g), dk) * glow;  // оболочка только светит, не заслоняет
    }
    tau *= sf; em *= sf; gl *= sf;
    float alpha = 1.0 - exp(-tau);
    vec3 col = (tau > 1e-5 ? em / tau * alpha : vec3(0.0)) + gl * (1.0 - alpha);
    return vec4(col, alpha);
}

// Кольцо из газа, который ударился сам о себя: тонкий слой в плоскости диска.
// Плотность по радиусу - из частиц (g_tdeRing), узор крутится по Кеплеру и
// закручен в спираль, как у самого диска.
float TdeRingAt(float r) {
    float b = (r - g_tdeRingP.x) / (g_tdeRingP.y - g_tdeRingP.x) * 32.0 - 0.5;
    int b0 = int(floor(b)); float f = b - float(b0);
    float v0 = (b0 >= 0 && b0 < 32) ? g_tdeRing[b0] : 0.0;
    float v1 = (b0 + 1 >= 0 && b0 + 1 < 32) ? g_tdeRing[b0 + 1] : 0.0;
    return mix(v0, v1, f);
}
float TdeRingDensity(vec3 p, out float T) {
    float r = length(p.xz);
    T = 0.0;
    if (r < g_tdeRingP.x || r > g_tdeRingP.y) return 0.0;
    float rho = TdeRingAt(r);
    if (rho < 1e-4) return 0.0;
    float Om = sqrt(CONST_M / (r * r * r));
    float lr = log(r);
    float hz = p.y / (0.08 * r + 0.3);
    // Узор крутится вместе с газом (внутри быстрее). За долгое время он намотался бы
    // в тонкие кольца, поэтому, как у диска, два слоя по очереди проявляются заново.
    float Tc = 260.0;
    float cyc = g_tdeRingP.z / Tc;
    float w0 = 1.0 - smoothstep(0.32, 0.5, abs(fract(cyc) - 0.5));
    float nz = 0.0;
    for (int k = 0; k < 2; k++) {
        float wk = (k == 0) ? w0 : 1.0 - w0;
        if (wk < 0.001) continue;
        float sh = cyc + 0.5 * float(k);
        float tk = (fract(sh) - 0.5) * Tc;
        float seed = mod(floor(sh) * 13.0 + float(k) * 29.0, 97.0);
        float phi = atan(p.z, p.x) + Om * tk;
        vec2 q = vec2(cos(phi), sin(phi));
        float sp = phi + 3.0 * lr;                                // закрутка
        float n = PerlinNoise(vec3(q * 2.2 + seed, lr * 4.0 + hz * 0.8)) * 0.6
                + PerlinNoise(vec3(cos(sp) * 3.0 + seed, sin(sp) * 3.0 + hz * 1.2, lr * 7.0)) * 0.5
                + PerlinNoise(vec3(cos(sp) * 8.0, sin(sp) * 8.0 + seed, lr * 12.0 + hz * 2.5)) * 0.25;
        nz += wk * n;
    }
    float dens = rho * (0.3 + 0.7 * smoothstep(-0.55, 0.75, nz));
    int bi = clamp(int((r - g_tdeRingP.x) / (g_tdeRingP.y - g_tdeRingP.x) * 32.0), 0, 31);
    T = g_tdeRingT[bi] * mix(0.92, 1.05, smoothstep(-0.4, 0.6, nz));
    // внешний край мягкий: газ там редкий; внутри газ уже стал диском - растворяем
    return dens * smoothstep(g_tdeRingP.y, g_tdeRingP.y * 0.6, r) * smoothstep(g_tdeRingP.w * 0.35, g_tdeRingP.w, r);
}
// Кольцо - слой газа толщиной ~0.08 r, тем же способом, что и спираль у звезды-донора.
vec4 TdeRingSample(vec3 a, vec3 b, vec4 P, float E) {
    float Hmax = 0.08 * g_tdeRingP.y + 0.3;
    if (min(a.y, b.y) > 3.0 * Hmax || max(a.y, b.y) < -3.0 * Hmax) return vec4(0.0);
    float rm = max(length(LayerPoint(a, b).xz), 1.0);
    int n = clamp(int(ceil(length((b - a).xz) / max(0.12 * rm, 0.4))), 1, 4);
    vec3 em = vec3(0.0); float tau = 0.0;
    for (int k = 0; k < 4; k++) {
        if (k >= n) break;
        vec3 a2 = mix(a, b, float(k) / float(n)), b2 = mix(a, b, float(k + 1) / float(n));
        vec3 pm = mix(a2, b2, gLayerJit);
        float r = length(pm.xz);
        float H = 0.08 * r + 0.3;
        if (min(a2.y, b2.y) > 3.0 * H || max(a2.y, b2.y) < -3.0 * H) continue;
        float T;
        float rho = TdeRingDensity(pm, T);
        if (rho < 1e-4) continue;
        float dt = rho * 0.32 / (1.7724539 * H) * LayerColumn(a2, b2, H);
        float Om = sqrt(CONST_M / (r * r * r));
        vec3 v = Om * vec3(pm.z, 0.0, -pm.x);
        float g = TdeSoftG(StarFreqRatio(pm, v, P, E));
        float wd = smoothstep(gDiskOutG * 1.6, gDiskOutG * 0.8, r);
        vec3 c = GasToDisk(DonorColor(T * g * 0.78) * min(g * g * g, 1.8) * g_starC.z * 0.52 * (1.0 + 0.5 * wd), r, g);
        em += c * (1.0 - exp(-dt)) * exp(-tau);
        tau += dt * (1.0 - 0.75 * wd);
    }
    if (tau < 1e-5) return vec4(0.0);
    return vec4(em, 1.0 - exp(-tau));
}

vec4 TdeColor(vec4 Result, vec3 A, vec3 B, vec4 P, float E, float phase, vec3 dp) {
    Result = StarBlend(Result, TdeStreamSample(A, B, P, E, dp));
    return TdeStarColor(Result, A, B, P, E, phase);
}

//@include Bodies.glsl
#ifdef STAR_LIFE
//@include LifeShell.glsl
#endif
//@include DeepSky.glsl

TraceResult TraceRay(vec2 FragUv, vec2 Resolution, mat4 iInverseCamRot, vec4 iBlackHoleRelativePosRs, vec4 iBlackHoleRelativeDiskNormal, vec4 iBlackHoleRelativeDiskTangen, float iUniverseSign)
{
    TraceResult res; res.EscapeDir = vec3(0.0); res.FreqShift = 0.0; res.Status = 0.0; res.AccumColor = vec4(0.0);
    bool bDeferredShadowCulling = false;

    float Fov = tan(iFovRadians / 2.0);
    vec2 Jitter = vec2(RandomStep(FragUv, fract(iTime * 1.0 + 0.5)), RandomStep(FragUv, fract(iTime * 1.0))) / Resolution;
    vec3 ViewDirLocal = FragUvToDir(FragUv + 0.25 * Jitter, Fov, Resolution); 

    float iSpinclamp = clamp(iSpin, -0.99, 0.99); float a2 = iSpinclamp * iSpinclamp; float abs_a = abs(iSpinclamp);
    float common_term = pow(1.0 - a2, 1.0/3.0); float Z1 = 1.0 + common_term * (pow(1.0 + abs_a, 1.0/3.0) + pow(1.0 - abs_a, 1.0/3.0));
    float Rms_M = 3.0 + sqrt(3.0 * a2 + Z1 * Z1) - (sign(iSpinclamp) * sqrt(max(0.0, (3.0 - Z1) * (3.0 + Z1 + 2.0 * sqrt(3.0 * a2 + Z1 * Z1))))); 
    float AccretionEffective = sqrt(max(0.001, 1.0 - (2.0 / 3.0) / Rms_M));

    float DiskArgument = 1.52491e30 / iBlackHoleMassSol * (iMu / AccretionEffective) * (iAccretionRate);
    gDiskArgG = DiskArgument; gDiskInG = iInterRadiusRs; gDiskOutG = iOuterRadiusRs; gDiskZExpG = iRedShiftColorExponent;
    float PeakTemperature = pow(DiskArgument * 0.05665278, 0.25);

    float PhysicalSpinA = iSpin * CONST_M; float PhysicalQ = iQ * CONST_M; 
    // без дыры: её метрика выключена (fade = 0), кольца и горизонта нет
    bool bNoHole = g_bhOn < 0.5;
    // Без дыры и без нейтронных звёзд свет ничто не гнёт: луч прямой, и весь путь
    // проходится одним шагом - тела, атмосферы и свечение считаются на нём точно.
    bool bStraight = bNoHole && !BH2_ON && BODIES_ON;
    for (int bi = 0; bi < g_bodyN; bi++) if (BodyLenses(bi)) bStraight = false;
    if (bNoHole) { PhysicalSpinA = 0.0; PhysicalQ = 0.0; }
    float HorizonDiscrim = CONST_M * CONST_M - PhysicalSpinA * PhysicalSpinA - PhysicalQ * PhysicalQ;
    float EventHorizonR = CONST_M + sqrt(max(0.0, HorizonDiscrim));
    float InnerHorizonR = CONST_M - sqrt(max(0.0, HorizonDiscrim));
    bool bIsNakedSingularity = HorizonDiscrim < 0.0;

    float RaymarchingBoundary = max(max(iOuterRadiusRs * (g_diskMode == 1 ? 2.4 : 1.0) + 1.0, 501.0), iSpin * 2.0);     // у квазара джеты длиннее диска
    // без дыры пространство плоское: лучи идут далеко (Солнечная система - миллионы единиц)
    if (g_bhOn < 0.5 && BODIES_ON) RaymarchingBoundary = 1e9;
    float ShiftMax = 4.0;   // потолок усиления g^4: при 1.0 сторона, летящая к нам, не становилась ярче
    float CurrentUniverseSign = iUniverseSign;
    if (iBlackHoleMassSol < 0.0) CurrentUniverseSign = -CurrentUniverseSign;

    vec3 CamToBHVecVisual = (iInverseCamRot * vec4(iBlackHoleRelativePosRs.xyz, 0.0)).xyz;
    vec3 RayPosWorld = -CamToBHVecVisual; 
    vec3 DiskNormalWorld = normalize((iInverseCamRot * vec4(iBlackHoleRelativeDiskNormal.xyz, 0.0)).xyz);
    vec3 DiskTangentWorld = normalize((iInverseCamRot * vec4(iBlackHoleRelativeDiskTangen.xyz, 0.0)).xyz);
    
    vec3 BH_Y = normalize(DiskNormalWorld); vec3 BH_X = normalize(DiskTangentWorld); BH_X = normalize(BH_X - dot(BH_X, BH_Y) * BH_Y); vec3 BH_Z = normalize(cross(BH_X, BH_Y));           
    mat3 LocalToWorldRot = mat3(BH_X, BH_Y, BH_Z); mat3 WorldToLocalRot = transpose(LocalToWorldRot);
    
    vec3 RayPosLocal = WorldToLocalRot * RayPosWorld;
    vec3 CamLocal = RayPosLocal;
    gCamPos = CamLocal;
    gAtmDone = 0; gLimbDone = 0; gRingDone = 0; gHitBody = -1; gOrbDone = 0; gDotDone = 0;
    gPixAng = 2.0 * Fov / Resolution.x;
    gJetCam = CamLocal; gJetPix = gPixAng;
    vec3 RayDirWorld_Geo = WorldToLocalRot * normalize((iInverseCamRot * vec4(ViewDirLocal, 0.0)).xyz);

    vec4 Result = vec4(0.0); bool bShouldContinueMarchRay = true; bool bWaitCalBack = false;
    // орбиты и далёкие тела-точки: вне нейтронных звёзд лучи прямые, считаем сразу по
    // прямому лучу из камеры (на шагах марша далёкие плоскости терялись на стыках)
    if (BODIES_ON && g_bhOn < 0.5) Result = BodiesFar(Result, CamLocal, RayDirWorld_Geo);
    float DistanceToBlackHole = length(RayPosLocal);
    
    if (DistanceToBlackHole > RaymarchingBoundary) {
        vec3 O = RayPosLocal; vec3 D = RayDirWorld_Geo; float r = RaymarchingBoundary - 1.0; 
        float b = dot(O, D); float c = dot(O, O) - r * r; float delta = b * b - c; 
        if (delta < 0.0) { bShouldContinueMarchRay = false; bWaitCalBack = true; } 
        else {
            float tEnter = -b - sqrt(delta); 
            if (tEnter > 0.0) RayPosLocal = O + D * tEnter;
            else if (-b + sqrt(delta) <= 0.0) { bShouldContinueMarchRay = false; bWaitCalBack = true; }
        }
    }

    vec4 X = vec4(RayPosLocal, 0.0); vec4 P_cov = vec4(0.0,0.0,0.0,-1.0);
    float E_conserved = 1.0; vec3 RayDir = RayDirWorld_Geo; vec3 LastDir = RayDir; vec3 LastPos = RayPosLocal;
    float GravityFade = CubicInterpolate(max(min(1.0 - (length(RayPosLocal) - 100.0) / (RaymarchingBoundary - 100.0), 1.0), 0.0)) * g_bhOn;
    
    if (iEnableHeatHaze == 1 && iInWhichUniverse==0 && CurrentUniverseSign>0.0) {
        vec3 pos_Rg_Start = X.xyz; vec3 rayDirNorm = normalize(RayDir);
        float totalProbeDist = float(HAZE_PROBE_STEPS) * HAZE_STEP_SIZE;
        float hazeTime = mod(iBlackHoleTime, 1000.0); 

        if (IsInHazeBoundingVolume(pos_Rg_Start, totalProbeDist, iOuterRadiusRs)) {
            vec3 accumulatedForce = vec3(0.0); float totalWeight = 0.0;
            for (int i = 0; i < HAZE_PROBE_STEPS; i++) {
                float t = float(i+1) / float(HAZE_PROBE_STEPS);
                float weight = min(min(3.0*t, 1.0), 3.05 - 3.0*t);
                accumulatedForce += GetHazeForce(pos_Rg_Start + rayDirNorm * (float(i + 1) * HAZE_STEP_SIZE), hazeTime, PhysicalSpinA, PhysicalQ, iInterRadiusRs, iOuterRadiusRs, iThinRs, iHopper, iAccretionRate) * weight;
                totalWeight += weight;
            }
            vec3 avgHazeForce = accumulatedForce / max(0.001, totalWeight);
            if (dot(avgHazeForce, avgHazeForce) > 1e-10) {
                RayDir = normalize(RayDir + (avgHazeForce - dot(avgHazeForce, rayDirNorm) * rayDirNorm) * HAZE_STRENGTH * 25.0 * 0.1); 
                LastDir = RayDir;
            }
        }
    }
    
    bool isoutgoing = false; 
    if (bShouldContinueMarchRay) {
       P_cov = GetInitialMomentum(RayDir, X, iObserverMode, iUniverseSign, PhysicalSpinA, PhysicalQ, GravityFade, isoutgoing);
       if (P_cov == vec4(114514.0) && iWhitehole == 1) {
           isoutgoing = true; 
           P_cov = GetInitialMomentum(RayDir, X, iObserverMode, iUniverseSign, PhysicalSpinA, PhysicalQ, GravityFade, isoutgoing);
       }
    }
    if (P_cov == vec4(114514.0)) { bShouldContinueMarchRay = false; bWaitCalBack = false; Result = vec4(0.0,0.0,0.0,1.0); }

    vec2 WP_CamX = vec2(0.0); vec2 WP_CamY = vec2(0.0); vec2 StokesQU = vec2(0.0);

    if (bShouldContinueMarchRay && iPolarization != 0) {
        vec4 X_wp = X; vec4 P_cov_wp = P_cov;
        if (isoutgoing) transformKerrSchild_YSpin(X_wp, CurrentUniverseSign, P_cov_wp, CONST_M, PhysicalSpinA, PhysicalQ, true);
        KerrGeometry geo_wp; ComputeGeometryScalars(X_wp.xyz, PhysicalSpinA, PhysicalQ, GravityFade, CurrentUniverseSign, false, geo_wp);
        vec4 P_up_wp = RaiseIndex(P_cov_wp, geo_wp);

        vec4 U_up; float g_tt = -1.0 + geo_wp.f; U_up = vec4(0.0, 0.0, 0.0, 1.0 / sqrt(max(1e-9, -g_tt)));
        if (iObserverMode == 1) { 
            float r = geo_wp.r; float a = PhysicalSpinA; float y_phys = X_wp.y; 
            float rho2 = geo_wp.r2 + geo_wp.a2 * (y_phys * y_phys) / (geo_wp.r2 + 1e-9);
            float MassChargeTerm = 2.0 * CONST_M * r - PhysicalQ * PhysicalQ;
            float Xi = sqrt(max(0.0, MassChargeTerm * (geo_wp.r2 + geo_wp.a2)));
            float DenomPhi = rho2 * (MassChargeTerm + Xi);
            float U_phi_KS = (abs(DenomPhi) > 1e-9) ? (-MassChargeTerm * a / DenomPhi) : 0.0;
            float U_r_KS = -Xi / max(1e-9, rho2);
            float inv_r2_a2 = 1.0 / (geo_wp.r2 + geo_wp.a2);
            vec3 U_spatial = vec3((r * X_wp.x - a * X_wp.z) * inv_r2_a2 * U_r_KS + X_wp.z * U_phi_KS, (X_wp.y / r) * U_r_KS, (r * X_wp.z + a * X_wp.x) * inv_r2_a2 * U_r_KS - X_wp.x * U_phi_KS);
            float l_dot_u_spatial = dot(geo_wp.l_down.xyz, U_spatial); float U_spatial_sq = dot(U_spatial, U_spatial);
            float A = -1.0 + geo_wp.f; float B = 2.0 * geo_wp.f * l_dot_u_spatial; float C = U_spatial_sq + geo_wp.f * (l_dot_u_spatial * l_dot_u_spatial) + 1.0; 
            float Det = max(0.0, B*B - 4.0 * A * C);
            U_up = mix(vec4(0.0, 0.0, 0.0, 1.0 / sqrt(max(1e-9, -g_tt))), vec4(U_spatial, (abs(A) < 1e-7) ? (-C / max(1e-19, B)) : ((B < 0.0) ? (2.0 * C / (-B + sqrt(Det))) : ((-B - sqrt(Det)) / (2.0 * A)))), GravityFade);
        } else if (iObserverMode == 2 || iObserverMode == 3) { 
            vec3 v_in = (iObserverMode == 2) ? iCameraVelocity : -iCameraVelocity; if (any(isnan(v_in)) || any(isinf(v_in))) v_in = vec3(0.0);
            vec4 V_up = vec4(v_in, 1.0); vec4 V_down = LowerIndex(V_up, geo_wp);
            if (dot(V_up, V_down) < 0.0) U_up = V_up * inversesqrt(-dot(V_up, V_down));
        }
        vec4 U_down = LowerIndex(U_up, geo_wp); float E_obs = -dot(P_up_wp, U_down); 

        vec4 R_up = vec4(WorldToLocalRot * (iInverseCamRot * vec4(vec3(1.0, 0.0, 0.0), 0.0)).xyz, 0.0);
        vec4 Y_up = vec4(WorldToLocalRot * (iInverseCamRot * vec4(vec3(0.0, 1.0, 0.0), 0.0)).xyz, 0.0);
        
        R_up += dot(R_up, U_down) * U_up; Y_up += dot(Y_up, U_down) * U_up;
        vec4 D_down = LowerIndex(P_up_wp - E_obs * U_up, geo_wp);
        float invE2 = 1.0 / max(1e-12, E_obs * E_obs); 

        vec4 FX_up = R_up - (dot(R_up, D_down) * invE2) * (P_up_wp - E_obs * U_up);
        vec4 FY_up = Y_up - (dot(Y_up, D_down) * invE2) * (P_up_wp - E_obs * U_up);
        vec4 FX_down = LowerIndex(FX_up, geo_wp); vec4 FY_down = LowerIndex(FY_up, geo_wp);

        FX_down /= sqrt(max(1e-12, dot(FX_up, FX_down))); FY_down /= sqrt(max(1e-12, dot(FY_up, FY_down)));
        float r_start = KerrSchildRadius(X_wp.xyz, PhysicalSpinA, CurrentUniverseSign);
        WP_CamX = GetWalkerPenrose(X_wp, P_cov_wp, FX_down, PhysicalSpinA, PhysicalQ, r_start);
        WP_CamY = GetWalkerPenrose(X_wp, P_cov_wp, FY_down, PhysicalSpinA, PhysicalQ, r_start);
    }

    E_conserved = -P_cov.w;
    float TerminationR = -1.0; float CameraStartR = KerrSchildRadius(RayPosLocal, PhysicalSpinA, CurrentUniverseSign);
    
    if (CurrentUniverseSign > 0.0 && !bNoHole) {
        if (iObserverMode == 0) {
            float CosThetaSq = (RayPosLocal.y * RayPosLocal.y) / (CameraStartR * CameraStartR + 1e-20);
            float SL_Discrim = 0.25 - PhysicalQ * PhysicalQ - PhysicalSpinA * PhysicalSpinA * CosThetaSq;
            if (SL_Discrim >= 0.0 && CameraStartR < 0.5 + sqrt(SL_Discrim) && CameraStartR > 0.5 - sqrt(SL_Discrim)) { bShouldContinueMarchRay = false; bWaitCalBack = false; Result = vec4(0.0, 0.0, 0.0, 1.0); }
        }
        if (!bIsNakedSingularity && CurrentUniverseSign > 0.0 && iWhitehole==0) {
            if (CameraStartR > EventHorizonR) TerminationR = EventHorizonR; 
            else if (CameraStartR > InnerHorizonR) TerminationR = InnerHorizonR;
        }
    }
    
    float AbsSpin = abs(CONST_M * iSpin); float Q2 = iQ * iQ * CONST_M * CONST_M; 
    float r = 2.0 * CONST_M * (1.0 + cos(0.66666667 * acos(clamp(-abs(iSpin), -1.0, 1.0)))); 
    for(int k=0; k<3; k++) {
        float sqrt_term = sqrt(max(0.0001, CONST_M * r - Q2)); 
        float f = r*r - 3.0*CONST_M*r + 2.0*Q2 + 2.0 * AbsSpin * sqrt_term;
        float df = 2.0*r - 3.0*CONST_M + AbsSpin * CONST_M / sqrt_term;
        if(abs(df) < 0.00001) break; r = r - f / df;
    }
    float ProgradePhotonRadius = r;

    
    float AbsSpinA = abs(CONST_M * iSpin); bool bIsRot = AbsSpinA > 1e-5;
    if (!bIsNakedSingularity && CurrentUniverseSign > 0.0 && bShouldContinueMarchRay && iGrid==0 && iWhitehole==0 && (iObserverMode==0 || iObserverMode==1) && iEnableShadowCulling==1) {
        float CullingStartRadius = bIsRot ? ((SolveQuarticU(CONST_M, PhysicalQ, AbsSpinA, 1.0, true)*SolveQuarticU(CONST_M, PhysicalQ, AbsSpinA, 1.0, true) + PhysicalQ * PhysicalQ) / CONST_M + 0.05) : (1.005 * EventHorizonR);
        if (CameraStartR > CullingStartRadius) {
            vec3 ToCenterDir = -normalize(RayPosLocal); float CosAlpha = dot(normalize(RayDir), ToCenterDir); float RayAngle = acos(clamp(CosAlpha, -1.0, 1.0));
            if (RayAngle < (2.5 + 1.1 * abs(iSpin) - 0.5*iQ) * (2.0 * CONST_M) / max(1e-6, CameraStartR) || CameraStartR < 3.0*EventHorizonR) {
                bool bHitShadow = false; 
                if (!bIsRot) {
                    if (RayAngle < GetShadowHalfAngleRN(CameraStartR, CONST_M, PhysicalQ, iObserverMode) * SHADOW_SIZE_MULTIPLIER) bHitShadow = true;
                } else {
                    float M = CONST_M; float Q = PhysicalQ; float a = PhysicalSpinA; float a_abs = AbsSpinA; float r_p = M + SolveCubicMaxReal(a_abs*a_abs + 2.0*Q*Q - 3.0*M*M, 2.0*Q*Q*M + 2.0*M*a_abs*a_abs - 2.0*M*M*M);
                    float SinOF_Stat = sqrt(max(0.0, (2.0*r_p*(r_p*r_p + a_abs*a_abs))/(r_p - M))) * sqrt(max(0.0, CameraStartR*CameraStartR - 2.0*M*CameraStartR + a_abs*a_abs + Q*Q)) / (CameraStartR*CameraStartR + a_abs*a_abs);
                    float AngleOF = GetDropFrameAngle(SinOF_Stat, sqrt(max(0.0, 1.0 - SinOF_Stat * SinOF_Stat)), CameraStartR, M, Q, a_abs, iObserverMode);
                    float LatFactor = abs(X.y) / length(X.xyz);
                    if (LatFactor > 0.99999) { if (RayAngle < AngleOF * SHADOW_SIZE_MULTIPLIER) bHitShadow = true; }
                    else {
                        float u_A = SolveQuarticU(M, Q, a_abs, -1.0, true); float r_A_rad = (u_A * u_A + Q*Q) / M;
                        float u_B = SolveQuarticU(M, Q, a_abs, 1.0, true); float r_B_rad = (u_B * u_B + Q*Q) / M;
                        float safe_a = max(1e-5, a_abs);
                        float xi_A = (r_A_rad * r_A_rad * (3.0 * M - r_A_rad) - a_abs*a_abs * (M + r_A_rad) - 2.0 * Q*Q * r_A_rad) / max(1e-9, safe_a * (r_A_rad - M));
                        float xi_B = (r_B_rad * r_B_rad * (3.0 * M - r_B_rad) - a_abs*a_abs * (M + r_B_rad) - 2.0 * Q*Q * r_B_rad) / max(1e-9, safe_a * (r_B_rad - M));
                        float g_tt_stat = -(1.0 - (2.0 * M * CameraStartR - Q*Q) / (CameraStartR * CameraStartR));
                        float gtphi_stat = -a_abs * (2.0 * M * CameraStartR - Q*Q) / (CameraStartR * CameraStartR); 
                        float InvSqrtD = 1.0 / sqrt(max(1e-9, gtphi_stat * gtphi_stat - g_tt_stat * ((CameraStartR * CameraStartR) + a_abs*a_abs + (2.0 * M * CameraStartR - Q*Q) * a_abs*a_abs / (CameraStartR * CameraStartR))));
                        float TwistCorrection = safe_a * CameraStartR / max(1e-5, CameraStartR*CameraStartR - 2.0*M*CameraStartR + a_abs*a_abs + Q*Q);
                        
                        float AngleOA0 = GetDropFrameAngle(abs((xi_A + TwistCorrection) * g_tt_stat + gtphi_stat) * InvSqrtD, sqrt(max(0.0, 1.0 - pow(abs((xi_A + TwistCorrection) * g_tt_stat + gtphi_stat) * InvSqrtD, 2.0))), CameraStartR, M, Q, a_abs, iObserverMode);
                        float AngleOB0 = GetDropFrameAngle(abs((xi_B + TwistCorrection) * g_tt_stat + gtphi_stat) * InvSqrtD, sqrt(max(0.0, 1.0 - pow(abs((xi_B + TwistCorrection) * g_tt_stat + gtphi_stat) * InvSqrtD, 2.0))), CameraStartR, M, Q, a_abs, iObserverMode);
                        float AngleOE0 = GetDropFrameAngle(abs(((1.6666-2.0/CameraStartR) * safe_a + TwistCorrection) * g_tt_stat + gtphi_stat) * InvSqrtD, sqrt(max(0.0, 1.0 - pow(abs(((1.6666-2.0/CameraStartR) * safe_a + TwistCorrection) * g_tt_stat + gtphi_stat) * InvSqrtD, 2.0))), CameraStartR, M, Q, a_abs, iObserverMode);
                        
                        float AngleOA = mix(AngleOA0, AngleOF, clamp(tan(LatFactor*1.48)/10.98338,0.0,1.0));
                        float AngleOB = mix(AngleOB0, AngleOF, pow(LatFactor, 2.5));
                        float AngleEC = mix(GetShadowHalfAngleRN(CameraStartR, M, Q, iObserverMode), AngleOF, pow(LatFactor, 0.75));
                        float AngleOE = mix(AngleOE0, 0.0, pow(LatFactor, 6.0));

                        float AberrationShift = (iObserverMode == 1) ? 2.0*0.6666*a_abs*GetDropFrameAngle(abs(gtphi_stat) * InvSqrtD * sqrt(max(0.0, 1.0 - LatFactor * LatFactor)), sqrt(max(0.0, 1.0 - pow(abs(gtphi_stat) * InvSqrtD * sqrt(max(0.0, 1.0 - LatFactor * LatFactor)), 2.0))), CameraStartR, M, Q, a_abs, iObserverMode) : 0.0;
                        
                        vec3 ScreenUp = normalize(vec3(0.0, 1.0, 0.0) - dot(vec3(0.0, 1.0, 0.0), ToCenterDir) * ToCenterDir);
                        float dx = dot(normalize(RayDir - dot(RayDir, ToCenterDir) * ToCenterDir), cross(ToCenterDir, ScreenUp)) * RayAngle - ((abs(a) < 1e-9 ? 1.0 : sign(a)) * (AngleOE + AberrationShift));
                        
                        float CurrentHRadius = (dx * (abs(a) < 1e-9 ? 1.0 : sign(a)) > 0.0) ? max(1e-5, AngleOB - AngleOE) : (0.99*(AngleOA + AngleOE) * (1.0+25.0*clamp(1.0-((CameraStartR-30.0)/(80.0-30.0)),0.0,1.0)*(1.0-2.0*LatFactor)*(1.0-pow(abs(iQ),0.1))*pow(clamp(a_abs / CONST_M - 0.98,0.0,0.02),2.0)));
                        float CurrentVRadius = AngleEC * ((dx * (abs(a) < 1e-9 ? 1.0 : sign(a)) > 0.0) ? 1.0 : (1.0 + 0.36 * pow(clamp(abs(dx) / (0.99*(AngleOA + AngleOE)), 0.0, 1.0), 3.5) * pow(1.0 - LatFactor, 1.0) * clamp((a_abs / CONST_M - 0.9) / 0.1, 0.0, 1.0) * clamp(1.0-((CameraStartR-30.0)/(80.0-30.0)),0.0,1.0)));
                        
                        if ((dx*dx) / (CurrentHRadius*CurrentHRadius) + (dot(normalize(RayDir - dot(RayDir, ToCenterDir) * ToCenterDir), ScreenUp) * RayAngle * dot(normalize(RayDir - dot(RayDir, ToCenterDir) * ToCenterDir), ScreenUp) * RayAngle) / (CurrentVRadius*CurrentVRadius) < SHADOW_SIZE_MULTIPLIER * SHADOW_SIZE_MULTIPLIER) bHitShadow = true;
                    }
                }
                if (bHitShadow) {
                    if (!IsAccretionDiskVisible(iInterRadiusRs, iOuterRadiusRs, iThinRs, iHopper, iBrightmut, iDarkmut) && !IsJetVisible(iAccretionRate, iJetBrightmut)) {
                        res.AccumColor = vec4(0.0, 0.0, 0.0, 1.0); res.Status = 3.0; res.CurrentSign = CurrentUniverseSign; res.EscapeDir = vec3(0.0); res.FreqShift = 1.0; return res; 
                    } else if (max(iInterRadiusRs, 1.05 * EventHorizonR) > TerminationR) {
                        TerminationR = max(iInterRadiusRs, 1.05 * EventHorizonR); bDeferredShadowCulling = true; 
                    }
                }
            }
        }
    }

    float MaxStep = (iWhitehole==1) ? 1145.0 : ((bIsNakedSingularity) ? 450.0 : (150.0+300.0/(1.0+1000.0*pow(1.0-iSpin*iSpin-iQ*iQ, 2.0))));
    int Count = 0; float lastR = 0.0; bool bIntoOutHorizon = false; bool bIntoInHorizon = false; bool bEscapeOutHorizon = false; bool bEscapeInHorizon = false; int universeoffset=0;
    if(iWhitehole == 1 && !bIsNakedSingularity && CameraStartR < InnerHorizonR) universeoffset++;
    float LastDr = 0.0; int RadialTurningCounts = 0; float RayMarchPhase = RandomStep(FragUv, iTime); float RayMarchPhase2 = RandomStep(FragUv + 0.37, iTime); float ThetaInShell=0.0; bool shiftinout=false;
    vec4 LastX_ingoing; vec4 X_ingoing = X; vec4 P_cov_ingoing = P_cov; vec4 LastP_cov_ingoing = P_cov_ingoing;
    if(P_cov == vec4(0.0,0.0,0.0,-1.0)) { P_cov_ingoing.xyz = -RayDir; } else {
        if (isoutgoing) transformKerrSchild_YSpin(X_ingoing, CurrentUniverseSign, P_cov_ingoing, CONST_M, PhysicalSpinA, PhysicalQ, isoutgoing);
        LastX_ingoing = X_ingoing; LastP_cov_ingoing = P_cov_ingoing;
    }

    vec3 TdeLast = X.xyz; vec3 TdeDir = vec3(0.0);
    float SheetLastF = 1e9;   // высота над листом кривизны в начале шага (с прошлого шага)
    while (bShouldContinueMarchRay) {
        DistanceToBlackHole = length(X.xyz);
        if (DistanceToBlackHole > RaymarchingBoundary) { bShouldContinueMarchRay = false; bWaitCalBack = true; break; }
        
        KerrGeometry geo; ComputeGeometryScalars(X.xyz, PhysicalSpinA, PhysicalQ, GravityFade, CurrentUniverseSign, isoutgoing, geo);
        if (CurrentUniverseSign > 0.0 && geo.r < TerminationR && !bIsNakedSingularity && TerminationR != -1.0 && iWhitehole==0) { bShouldContinueMarchRay = false; bWaitCalBack = false; break; }
        if (Count > int(float(MaxStep)*iQuality*(1.0+0.3*iQuality))) { bShouldContinueMarchRay = false; bWaitCalBack = false; if(bIsNakedSingularity&&RadialTurningCounts <= 2) bWaitCalBack = true; break; }

        State s0; s0.X = X; s0.P = P_cov; State k1 = GetDerivativesAnalytic(s0, PhysicalSpinA, PhysicalQ, GravityFade, isoutgoing, geo);
        float CurrentDr = dot(geo.grad_r, k1.X.xyz); shiftinout = false;
        if (Count > 0 && CurrentDr * LastDr < 0.0) RadialTurningCounts++;
        if (Count==0) lastR = geo.r;

        if (!bNoHole && geo.r < 6.0) {      // дальше от дыры обе записи координат одинаково хороши
            vec4 P_contra = RaiseIndex(P_cov, geo); float current_Sum = dot(abs(P_contra), vec4(1.0));
            vec4 test_X = X; vec4 test_P = P_cov; transformKerrSchild_YSpin(test_X, CurrentUniverseSign, test_P, CONST_M, PhysicalSpinA, PhysicalQ, isoutgoing);
            KerrGeometry test_geo; ComputeGeometryScalars(test_X.xyz, PhysicalSpinA, PhysicalQ, GravityFade, CurrentUniverseSign, !isoutgoing, test_geo);
            if (current_Sum > 2.0 * dot(abs(RaiseIndex(test_P, test_geo)), vec4(1.0))) {
                X = test_X; P_cov = test_P; isoutgoing = !isoutgoing; geo = test_geo;
                s0.X = X; s0.P = P_cov; k1 = GetDerivativesAnalytic(s0, PhysicalSpinA, PhysicalQ, GravityFade, isoutgoing, geo); CurrentDr = dot(geo.grad_r, k1.X.xyz); shiftinout = true;
            }
        }
        LastDr = CurrentDr;
        if(geo.r < InnerHorizonR && lastR > InnerHorizonR) bEscapeInHorizon = true;    
        if(geo.r < EventHorizonR && lastR > EventHorizonR) bEscapeOutHorizon = true;   
        if(iWhitehole == 1 && !bIsNakedSingularity && geo.r < InnerHorizonR && lastR > InnerHorizonR) universeoffset++;    

        // рядом со второй дырой луч может несколько раз поменять знак dr относительно первой
        if (iWhitehole==0 && RadialTurningCounts > ((BH2_ON || BODIES_ON) ? 8 : 2)) { bShouldContinueMarchRay = false; bWaitCalBack = false; break;}
        else if((bIsNakedSingularity&&RadialTurningCounts > 4) || (!bIsNakedSingularity&&universeoffset>3)) { bShouldContinueMarchRay = false; bWaitCalBack = false; break; }

        if(iGrid==0 && iWhitehole==0 && !bNoHole) {
            if(geo.r > InnerHorizonR && lastR < InnerHorizonR) bIntoInHorizon = true;   
            if(geo.r > EventHorizonR && lastR < EventHorizonR) bIntoOutHorizon = true;  
            if (CurrentUniverseSign > 0.0 && !bIsNakedSingularity) {
                if (geo.r < min(iInterRadiusRs, min(min(CameraStartR - 0.001, TerminationR + 0.2), ProgradePhotonRadius - 0.001))) {
                    if (dot(geo.grad_r, k1.X.xyz) > 1e-4) { bShouldContinueMarchRay = false; bWaitCalBack = false; break; }
                }
            }
        }
        
        float rho = length(X.xz); float DistRing = bNoHole ? 1e30 : sqrt(X.y * X.y + pow(rho - abs(PhysicalSpinA), 2.0));
        float dLambda = max(0.5 * (bIsNakedSingularity ? 1.0 : mix(max(abs(iSpin),0.1), 1.0, clamp((geo.r - InnerHorizonR) / (CONST_M - InnerHorizonR), 0.0, 1.0))) * (1.0 / (1.0 + 1.0 * ((PhysicalQ * PhysicalQ) / (geo.r2 + 0.01)))) * min(DistRing / (length(k1.X) + 1e-9), length(P_cov) / (length(k1.P) + 1e-15)), 1e-7); 

        if (BH2_ON) {
            vec3 l2; float f2, r2; Bh2Terms(X.xyz, 1.0, l2, f2, r2);
            if (r2 < g_bh2Horizon * 1.01) { bShouldContinueMarchRay = false; bWaitCalBack = false; Result.a = 1.0; break; }
            // шаг не больше доли расстояния до второй дыры, иначе луч проскакивает её линзу
            dLambda = min(dLambda, mix(0.12, 0.30, smoothstep(4.0, 16.0, r2 / g_bh2Horizon)) * max(r2 - 0.75 * g_bh2Horizon, 0.05) / (length(k1.X.xyz) + 1e-9));
        }
        // у тел шаг - доля расстояния до центра: иначе луч проскакивает линзу,
        // лучи пульсара и свечение
        for (int bi = 0; bi < g_bodyN; bi++) {
            if (bStraight) break;
            float db = length(X.xyz - g_bodyP[bi].xyz);
            // планеты и звёзды без линзы: отрезок до них прямой, атмосфера и поверхность
            // считаются точно; мелкий шаг нужен только для свечения у звезды
            if (!BodyLenses(bi) && !(g_bodyM[bi].y > 1.5 && g_bodyM[bi].y < 3.5)) {
                if (g_bodyM[bi].y < 3.5 && db < 5.0 * g_bodyP[bi].w) dLambda = min(dLambda, 0.35 * max(db, 0.3 * g_bodyP[bi].w) / (length(k1.X.xyz) + 1e-9));
                continue;
            }
            // у самой звезды линза сильная - шаг мелкий; дальше шире. Лучи и свечение
            // режут длинный шаг на части сами, мелкий шаг для них не нужен.
            float near_ = db < 12.0 * g_bodyP[bi].w ? 0.14 : 0.35;
            dLambda = min(dLambda, near_ * max(db, 0.3 * g_bodyP[bi].w) / (length(k1.X.xyz) + 1e-9));
        }
        if (bNoHole) dLambda = min(dLambda, max(0.25 * length(X.xyz), 2.0) / (length(k1.X.xyz) + 1e-9));
        if (bStraight) dLambda = 2.5 * RaymarchingBoundary / (length(k1.X.xyz) + 1e-9);
        else if (bNoHole && !BH2_ON) {
            // луч уже улетает от всех нейтронных звёзд и далеко от них: дальше он
            // отклонится меньше чем на 0.2 градуса - остаток пути проходим одним шагом
            bool away = true;
            vec3 mv = -k1.X.xyz;
            for (int bi = 0; bi < g_bodyN; bi++) {
                if (!BodyLenses(bi)) continue;
                vec3 y = X.xyz - g_bodyP[bi].xyz;
                // у дыры радиус - горизонт, линза достаёт дальше
                float far_ = g_bodyM[bi].y > 4.5 ? 1e5 : 1e4;
                if (dot(y, y) < far_ * g_bodyP[bi].w * g_bodyP[bi].w || dot(y, mv) < 0.0) { away = false; break; }
            }
            if (away) { dLambda = 2.5 * RaymarchingBoundary / (length(k1.X.xyz) + 1e-9); gBodyForceOff = true; k1.P = vec4(0.0, 0.0, 0.0, k1.P.w); }
        }
        vec4 LastX = X; vec4 LastP_cov=P_cov; LastX_ingoing = X_ingoing; LastP_cov_ingoing = P_cov_ingoing; 
        GravityFade = CubicInterpolate(max(min(1.0 - ( DistanceToBlackHole - 100.0) / (RaymarchingBoundary - 100.0), 1.0), 0.0)) * g_bhOn;
        
        if (RaiseIndex(P_cov, geo).w > 10000.0*iQuality && !bIsNakedSingularity && CurrentUniverseSign > 0.0) { bShouldContinueMarchRay = false; bWaitCalBack = false; break; }
        StepGeodesicRK4_Optimized(X, P_cov, E_conserved, -dLambda/iQuality, PhysicalSpinA, PhysicalQ, GravityFade, CurrentUniverseSign, isoutgoing, geo, k1);
        float deltar = geo.r - lastR;

        X_ingoing = X; P_cov_ingoing = P_cov;
        if (isoutgoing) transformKerrSchild_YSpin(X_ingoing, CurrentUniverseSign, P_cov_ingoing, CONST_M, PhysicalSpinA, PhysicalQ, isoutgoing);
        
        vec3 StepVec_ingoing = X_ingoing.xyz - LastX_ingoing.xyz; float ActualStepLength_ingoing = length(StepVec_ingoing);
        if( geo.r < (1.6 + pow(abs(iSpin), 0.666666)) * (2.0 * CONST_M)) ThetaInShell += ActualStepLength_ingoing / (0.5*lastR + 0.5*geo.r) / (1.0 + 1000.0*pow(deltar / max(ActualStepLength_ingoing, 1e-9), 2.0)) * clamp(1.0 + iBoostRot * dot(-StepVec_ingoing, vec3(X_ingoing.z, 0.0, -X_ingoing.x)) / ActualStepLength_ingoing / length(X_ingoing.xz) * clamp(iSpin, -1.0, 1.0), 0.0, 2.0) * clamp(11.0 - 10.0*(iSpin*iSpin + iQ*iQ), 0.0, 1.0);
        lastR = geo.r;
        
        if (LastX.y * X.y < 0.0) { if (length(mix(LastX.xz, X.xz, LastX.y / (LastX.y - X.y))) < abs(PhysicalSpinA)) CurrentUniverseSign *= -1.0; }

        if (g_ehtMode == 1 && CurrentUniverseSign > 0.0)
            Result.rgb += vec3(EhtEmission(X_ingoing, LastX_ingoing, P_cov_ingoing, E_conserved, PhysicalSpinA, EventHorizonR, fract(RayMarchPhase + 0.618 * float(Count))));
        else if (CurrentUniverseSign > 0.0 && iBlackHoleMassSol > 0.0 && !bNoHole && int(33+iInWhichUniverse-universeoffset)%3==0) {
           // Диск и джеты второй дыры - та же функция, что у главной, поэтому один цикл: иначе
           // код встраивается дважды и шейдер не влезает. ОТО не зависит от масштаба: делим
           // координаты на отношение масс k и получаем дыру массы CONST_M. Импульс не трогаем -
           // красное смещение считается без поправок (E и Omega*P_phi масштабируются одинаково).
           for (int hd = 0; hd < min(2, g_volN * g_volN + 2); hd++) {
               bool sec = hd == 1;
               if (sec && !(BH2_ON && (g_bh2Disk == 1 || g_bh2Jets == 1))) break;
               float k = sec ? g_bh2Mass / CONST_M : 1.0;
               vec4 XD = sec ? vec4((X.xyz - g_bh2Pos) / k, X.w / k) : X, LD = sec ? vec4((LastX.xyz - g_bh2Pos) / k, LastX.w / k) : LastX;
               float aD = sec ? g_bh2Spin / k : PhysicalSpinA, qD = sec ? 0.0 : PhysicalQ, oD = sec ? g_bh2DiskOuter / k : iOuterRadiusRs, phD = sec ? RayMarchPhase2 : RayMarchPhase;
               bool og = !sec && isoutgoing;
               gDiskTimeMul = 1.0 / k; gDiskTint = sec ? g_bh2Tint : vec3(1.0);
               if (!sec && g_diskMode == 1) Result = QuasarDisk(Result, X, LastX, P_cov, LastP_cov, E_conserved, iInterRadiusRs, iOuterRadiusRs, PhysicalSpinA, PhysicalQ, isoutgoing, phD);
               else if (g_diskMode == 2) { if (!sec || g_bh2Disk == 1) Result = FilmDisk(Result, sec ? XD : X_ingoing, sec ? LD : LastX_ingoing, iInterRadiusRs, oD, fract(phD + 0.618 * float(Count))); }
               else if ((!sec || g_bh2Disk == 1) && IsAccretionDiskVisible(iInterRadiusRs, oD, iThinRs, iHopper, iBrightmut, iDarkmut))
                   Result = DiskColor(Result, XD, LD, P_cov, LastP_cov, E_conserved, iInterRadiusRs, oD, iThinRs, iHopper, iBrightmut, iDarkmut, iReddening, iSaturation, DiskArgument, iBlackbodyIntensityExponent, iRedShiftColorExponent, iRedShiftIntensityExponent, PeakTemperature, ShiftMax, aD, qD, og, sec ? 0.0 : ThetaInShell, phD, WP_CamX, WP_CamY, StokesQU);
               if (g_diskMode != 2 && (!sec || g_bh2Jets == 1) && IsJetVisible(iAccretionRate, iJetBrightmut))
                   Result = JetColor(Result, XD, LD, P_cov, LastP_cov, E_conserved, iInterRadiusRs, oD, iJetRedShiftIntensityExponent, iJetBrightmut, iReddening, iJetSaturation, iAccretionRate, iJetShiftMax, clamp(aD, -0.049, 0.049), qD, og, phD);
               if (sec) RayMarchPhase2 = phD; else RayMarchPhase = phD;
           }
           gDiskTimeMul = 1.0; gDiskTint = vec3(1.0);
        }

        if (g_tdeOn == 1 && CurrentUniverseSign > 0.0 && g_ehtMode == 0 && Result.a < 0.99) {
            // у дыры шаги луча крошечные; струя проверяется по хордам ~0.1 r - иначе
            // сотни проверок на луч (кадр считался втрое дольше)
            if (Count == 0) TdeLast = LastX_ingoing.xyz;
            // кольцо - на каждом шаге: у дыры хорда пересекает плоскость не там, где луч
            // кольцо лежит посреди диска; жёстко умножать на его непрозрачность нельзя -
            // проступали ступеньки, которыми диск копит непрозрачность
            gLayerJit = fract(RayMarchPhase + 0.53 * float(Count));
            vec4 rs = TdeRingSample(LastX_ingoing.xyz, X_ingoing.xyz, P_cov_ingoing, E_conserved);
            float rk = pow(max(1.0 - Result.a, 0.0), 0.15);
            Result.rgb += rs.rgb * rk;
            Result.a += (1.0 - Result.a) * rs.a * 0.6;
            if (length(X_ingoing.xyz - TdeLast) > max(2.5, 0.4 * length(X_ingoing.xyz))) {
                Result = TdeColor(Result, TdeLast, X_ingoing.xyz, P_cov_ingoing, E_conserved, fract(RayMarchPhase + 0.61 * float(Count)), TdeDir);
                TdeDir = normalize(X_ingoing.xyz - TdeLast);
                TdeLast = X_ingoing.xyz;
            }
        }
        if ((g_starOn == 1 || g_spiralOn == 1) && CurrentUniverseSign > 0.0 && g_ehtMode == 0 && Result.a < 0.99)
            Result = StarColor(Result, LastX_ingoing.xyz, X_ingoing.xyz, P_cov_ingoing, E_conserved, fract(RayMarchPhase + 0.37 * float(Count)));
        if (BODIES_ON && CurrentUniverseSign > 0.0 && Result.a < 0.99) {
            bool bodyHit = false;
            Result = BodiesColor(Result, LastX_ingoing.xyz, X_ingoing.xyz, P_cov_ingoing, E_conserved, fract(RayMarchPhase + 0.43 * float(Count)), bodyHit);
            if (bodyHit) { bShouldContinueMarchRay = false; bWaitCalBack = false; break; }
        }
        if (g_grid == 2 && CurrentUniverseSign > 0.0 && Result.a < 0.99) Result = SheetColor(Result, LastX_ingoing.xyz, X_ingoing.xyz, CamLocal, SheetLastF);
        if(iGrid==1) Result = GridColor(Result, X, LastX, P_cov, E_conserved, PhysicalSpinA, PhysicalQ, isoutgoing, CurrentUniverseSign);
        else if(iGrid==2) Result = GridColorSimple(Result, X, LastX, PhysicalSpinA, PhysicalQ, isoutgoing, CurrentUniverseSign);

        if (Result.a > 0.99) { bShouldContinueMarchRay = false; bWaitCalBack = false; break; }
        Count++;
    }

    // за границей счёта лист продолжается до горизонта
    if (g_grid == 2 && bWaitCalBack && CurrentUniverseSign > 0.0 && Result.a < 0.99)
        Result = SheetFar(Result, X_ingoing.xyz, -normalize(P_cov_ingoing.xyz), CamLocal, SheetLastF);
    res.CurrentSign = CurrentUniverseSign; res.AccumColor = Result;
    
    float PolIntensity = length(StokesQU);
    if (iPolarization==1) {
        res.AccumColor = vec4(clamp(abs(fract((0.5 * atan(StokesQU.y, StokesQU.x) + kPi/2.0) / kPi + vec3(3.0, 2.0, 1.0)/3.0) * 6.0 - 3.0) - 1.0, 0.0, 1.0) * PolIntensity, Result.a);
    } else if (iPolarization==2) {
        res.AccumColor.rgb *= 0.5 + 0.5 * (StokesQU.x * cos(2.0 * iPolarizationAngle) + StokesQU.y * sin(2.0 * iPolarizationAngle)) / max(PolIntensity, 1e-12);
    }

    if (bDeferredShadowCulling && !bIsNakedSingularity) {
        if (length(X.xyz) <= TerminationR + 0.1 || !bShouldContinueMarchRay) { res.AccumColor.a = 1.0; res.Status = 3.0; return res; }
    }

    if (Result.a > 0.99) { res.Status = 3.0; res.EscapeDir = vec3(0.0); res.FreqShift = 0.0; } 
    else if (bWaitCalBack) {
        KerrGeometry geo_sky; ComputeGeometryScalars(X_ingoing.xyz, PhysicalSpinA, PhysicalQ, GravityFade, CurrentUniverseSign, false, geo_sky);
        res.EscapeDir = LocalToWorldRot * normalize(-RaiseIndex(P_cov_ingoing, geo_sky).xyz);
        if (DistanceToBlackHole > RaymarchingBoundary ) res.EscapeDir = LocalToWorldRot * normalize(-P_cov_ingoing.xyz);
        if (any(isnan(res.EscapeDir)) || any(isinf(res.EscapeDir))) res.EscapeDir = LocalToWorldRot * normalize(RayDir);
        res.FreqShift = clamp(1.0 / max(1e-14, abs(E_conserved)), 1.0/iBackShiftMax, iBackShiftMax);
        
        if (CurrentUniverseSign > 0.0) res.Status = 1.0; else res.Status = 2.0; 
        if (iWhitehole == 1 && !bIsNakedSingularity && universeoffset>0) {
            if (res.Status == 1.0) res.Status = 1.0+3.0*float(universeoffset);
            else if (res.Status == 2.0) res.Status = 2.0+3.0*float(universeoffset);
        }
    } else { res.Status = 0.0; res.EscapeDir = vec3(0.0); res.FreqShift = 0.0; }
    res.Status += (E_conserved >= 0.0) ? 0.0 : 0.2;    

    return res;
}

// ---------------------------------------------------------------------------
// Пространство за горизонтом: фрактал, освещённый трассировкой путей (path marching),
// по образцу "Path marching experimental" (michael0884, shadertoy.com/view/tdGSRd).
// Свет приходит снаружи: всё, что падало в дыру следом, догоняет нас сверху,
// поэтому небо здесь - звёздная карта, сжатая и посиневшая от падения.
#define INT_STEPS    90
#define INT_BOUNCES  1
#define INT_FAR      60.0

mat2 IntRot(float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c); }

float IntHash(float x) { return fract(sin(x * 12.9898) * 43758.5453); }
vec3 IntRand3(float s) { return vec3(IntHash(s), IntHash(s + 17.13), IntHash(s + 41.7)); }

//@include InteriorMap.glsl

vec3 IntNormal(vec3 p, float h) {
    vec2 e = vec2(1.0, -1.0) * max(h, 1e-4);
    return normalize(e.xyy * IntMap(p + e.xyy).w + e.yyx * IntMap(p + e.yyx).w +
                     e.yxy * IntMap(p + e.yxy).w + e.xxx * IntMap(p + e.xxx).w);
}

// Шагаем по сфере, точность падает с расстоянием (конус пикселя).
bool IntTrace(vec3 ro, vec3 rd, float cone, out vec3 hit, out float t, int steps) {
    t = 0.0;
    for (int i = 0; i < INT_STEPS; i++) {
        if (i >= steps) break;
        vec3 p = ro + rd * t;
        float h = IntMap(p).w;
        if (h < cone * t + 1e-4) { hit = p; return true; }
        t += h * 0.9;
        if (t > INT_FAR) break;
    }
    hit = ro + rd * t;
    return false;
}

// Свет снаружи: звёздное небо, стянутое вверх по ходу падения и посиневшее.
vec3 TessHaze(vec3 rd) {
    // тессеракт: решётка уходит в тёплую янтарную дымку, внизу темнее
    return mix(vec3(0.05, 0.03, 0.018), vec3(0.42, 0.26, 0.12), smoothstep(-0.6, 0.8, rd.y));
}
vec3 IntSky(vec3 rd) {
    if (g_interior == 0) return TessHaze(rd);
    // Внутри дыры звёзд нет: весь внешний свет падает следом сверху узким пучком.
    float c = rd.y;
    return vec3(0.75, 0.8, 0.9) * (pow(max(c, 0.0), 6.0) * 0.9 + 0.25 * max(c + 0.4, 0.0)) + vec3(0.015, 0.015, 0.018);
}

vec3 IntCosDir(vec3 n, float seed) {
    vec3 r = IntRand3(seed);
    float a = 6.2831853 * r.x, z = 2.0 * r.y - 1.0;
    vec3 s = vec3(sqrt(1.0 - z * z) * vec2(cos(a), sin(a)), z);
    return normalize(n + s);
}

float TessPanel(vec3 ro, vec3 rd, float T, out vec3 panelCol) {
    // Окна в прошлое: в части комнат на грани третьей оси висит кадр, который камера
    // видела снаружи. Ищем ближайшее по лучу пересечение с такой гранью.
    float tPanel = 1e9; panelCol = vec3(0.0);
    {
        vec3 U2 = g_tessU[2];
        float d2 = dot(U2, rd);
        if (abs(d2) > 1e-4) {
            float x2o = dot(U2, ro) + g_tessO[2];
            float sgn = sign(d2);
            float k = (sgn > 0.0) ? floor(x2o - 0.5) + 1.0 : ceil(x2o - 0.5) - 1.0;
            for (int i = 0; i < 14; i++, k += sgn) {
                float tt = (k + 0.5 - x2o) / d2;
                if (tt < 0.03) continue;
                if (tt > 40.0) break;
                vec3 p = ro + rd * tt;
                float x0 = dot(g_tessU[0], p) + g_tessO[0];
                float x1 = dot(g_tessU[1], p) + g_tessO[1];
                vec2 c = floor(vec2(x0, x1));
                float h = fract(sin(dot(vec3(c, k), vec3(12.9898, 78.233, 45.164))) * 43758.5453);
                if (h > 0.09) continue;
                vec2 f = vec2(x0, x1) - c - 0.5;
                vec2 half_ = vec2(0.34, 0.2);
                if (abs(f.x) > half_.x || abs(f.y) > half_.y) continue;
                vec2 uv = f / (2.0 * half_) + 0.5;
                vec3 img;
                if (g_snapCount > 0) {
                    float layer = floor(fract(h * 157.31) * float(g_snapCount));
                    img = texture(g_snaps, vec3(uv, layer)).rgb;
                    img = mix(img, img * vec3(1.08, 0.92, 0.74), 0.45);     // тёплая плёнка
                    img *= 0.85 + 0.15 * sin(uv.y * 360.0 + T * 3.0);          // строки, как на старом экране
                } else {
                    img = vec3(0.05, 0.035, 0.025);                          // пока нечего вспомнить
                }
                float edge = max(abs(f.x) / half_.x, abs(f.y) / half_.y);
                img += vec3(1.0, 0.62, 0.3) * smoothstep(0.88, 1.0, edge) * 0.7; // рамка
                tPanel = tt; panelCol = img;
                break;
            }
        }
    }

    return tPanel;
}

vec3 RenderFractalInterior(vec3 ro, vec3 rd, vec2 uv) {
    float seed = fract(sin(dot(uv, vec2(12.9898, 78.233)) + iTime * 7.13) * 43758.5453) * 100.0;
    float cone = 0.6 / iResolution.y;
    vec3 throughput = vec3(1.0), light = vec3(0.0);
    vec3 p = ro, d = rd;
    vec3 lampPos = ro + vec3(0.0, 0.12, 0.0);
    float firstT = 1e3;
    int bounces = (g_interior == 0 || g_camMoving > 0.5) ? 1 : INT_BOUNCES;   // в полёте - один отскок, без лагов
    for (int b = 0; b <= INT_BOUNCES; b++) {
        if (b > bounces) break;
        vec3 hit; float t;
        bool ok = IntTrace(p, d, cone, hit, t, b == 0 ? INT_STEPS : INT_STEPS / 2);
        if (!ok) {
            // после отскока звёзды дают только шум - берём ровное свечение неба
            light += throughput * IntSky(d);
            break;
        }
        vec4 m = IntMap(hit);
        vec3 n = IntNormal(hit, cone * t);
        if (m.r < 0.0) {
            // нить светится сама: её свет и есть ответ, дальше не отражаем
            // дальние нити тоньше пикселя и рябят - гасим их в дымку
            float fade = exp(-0.45 * t);
            vec3 em = -m.rgb * fade;
            if (b == 0) {
                light += em;
                // сквозь погасшую нить видно то, что за ней
                if (fade < 0.6) { p = hit + d * (3.0 * cone * t + 0.02); firstT = t; continue; }
                firstT = t;
            } else light += throughput * em * 0.6;
            break;
        }
        if (b == 0) firstT = t;
        // светятся участки определённого цвета, как в исходнике
        float e1 = exp(-300.0 * dot(m.rgb - vec3(0.2, 0.3, 0.75), m.rgb - vec3(0.2, 0.3, 0.75)));
        float e2 = exp(-300.0 * dot(m.rgb - vec3(0.3, 0.8, 0.3), m.rgb - vec3(0.3, 0.8, 0.3)));
        e1 *= e1; e2 *= e2;
        if (g_interior == 1) { e1 = 0.0; e2 = 0.0; }   // у фрактала своего свечения нет
        light += throughput * (vec3(0.55, 0.75, 1.3) * e1 * 2.5 + vec3(0.6, 1.0, 0.55) * e2 * 1.5);
        throughput *= m.rgb;
        p = hit + n * (2.0 * cone * t + 2e-4);
        // свет сверху: туда стянулось всё внешнее небо
        {
            vec3 sd = normalize(vec3(0.35, 1.0, 0.25) + 0.03 * (IntRand3(seed + 3.7) - 0.5));
            float nds = dot(n, sd);
            if (nds > 0.0) {
                vec3 sh; float ts;
                if (!IntTrace(p, sd, cone, sh, ts, 32))
                    light += throughput * (g_interior == 0 ? vec3(1.1, 0.8, 0.5) : vec3(0.85, 0.92, 1.1)) * 1.3 * nds;
            }
        }
        // фонарь у камеры (как шар света в исходнике): прямой свет с проверкой тени
        vec3 toL = lampPos - p;
        float dl = length(toL);
        vec3 ld = toL / dl;
        float ndl = dot(n, ld);
        if (ndl > 0.0 && b == 0) {
            vec3 sh; float ts;
            if (!IntTrace(p, ld, cone, sh, ts, 28) || ts > dl)
                light += throughput * vec3(1.0, 0.86, 0.7) * 1.6 * ndl / (1.0 + dl * dl * 0.6);
        }
        seed += 1.618;
        if (IntHash(seed * 1.41) < 0.15) d = normalize(reflect(d, n) + 0.08 * (IntRand3(seed) - 0.5));
        else d = IntCosDir(n, seed);
        cone *= 1.6;
        if (dot(throughput, vec3(1.0)) < 0.02) break;
    }
    light = min(light, vec3(4.0));   // редкие яркие отскоки дают белые точки - срезаем
    if (g_interior == 0) {
        // окна в прошлое: кадры, которые камера видела снаружи, висят на гранях комнат
        vec3 pc;
        float tp = TessPanel(ro, rd, g_tessTime, pc);
        if (tp < firstT) { light = pc * 1.15; firstT = tp; }
    }
    if (g_interior == 0) light = mix(light, TessHaze(rd), 1.0 - exp(-firstT * 0.11));   // дымка вдаль
    return light;
}

// Тессеракт: срез 10-мерной кубической решётки (оси и сдвиги считает Tesseract.h).
#ifdef TESS_ONLY
// Решётка балок: каждая сложена из тысяч нитей - следов вещей, вытянутых вдоль времени.
// q - координаты решётки, сдвинутые на полклетки: узлы в серединах клеток. Балки идут через узлы по трём осям.
const float TW = 0.17;      // полутолщина балки
// нити поперёк балки: x - яркость, y - оттенок, z - насколько нить выступает
vec3 TessStrand(float u, float along, float id, float fp, float T) {
    vec3 s = vec3(0.0); float a = 1.0, f = 34.0, ws = 0.0;
    for (int k = 0; k < 4; k++) {
        float x = u * f + 0.35 * sin(along * (0.7 + 0.4 * float(k)) + id + float(k) * 2.0), i = floor(x), g = x - i;
        vec3 h0 = Hash33(vec3(i, id, float(k))), h1 = Hash33(vec3(i + 1.0, id, float(k)));
        // вдоль нити яркость медленно меняется: вещь то ближе к свету, то дальше
        float l0 = h0.x * (0.55 + 0.45 * sin(along * (1.0 + 3.0 * h0.y) - T * 0.35 + 6.28 * h0.z)), l1 = h1.x * (0.55 + 0.45 * sin(along * (1.0 + 3.0 * h1.y) - T * 0.35 + 6.28 * h1.z));
        float vis = 1.0 - smoothstep(0.35, 1.1, fp * f), m = smoothstep(0.72, 1.0, g);
        vec3 v = mix(vec3(l0, h0.y, h0.z), vec3(l1, h1.y, h1.z), m);
        v.x *= 1.0 - 0.55 * smoothstep(0.30, 0.5, abs(g - 0.5));
        s += a * mix(vec3(0.27, 0.5, 0.5), v, vis); ws += a; a *= 0.70; f *= 2.9;
    }
    return s / ws;
}
float N3Tess(vec3 p) { return 0.5 + 0.5 * sin(p.x + 1.7 * sin(p.y * 1.3)) * sin(p.z * 1.1 + 1.3 * sin(p.x * 0.7)); }
vec3 TessPaint(vec3 s) {    // выцветшие вещи: дерево, бумага, ткань, пыль
    vec3 c = mix(vec3(0.115, 0.092, 0.074), vec3(0.215, 0.185, 0.155), smoothstep(0.2, 0.6, s.y));
    c = mix(c, vec3(0.105, 0.118, 0.130), smoothstep(0.58, 0.70, s.y));
    c = mix(c, vec3(0.235, 0.165, 0.095), smoothstep(0.74, 0.86, s.y));
    return c * (0.25 + 2.6 * s.x * s.x + 0.5 * s.x);
}
// изнанка полки в проёме: книги стоят к нам обрезом, между ними и над ними щели света
vec2 TessShelf(vec2 f, float id, float fp) {        // x - сколько света проходит, y - яркость самих книг
    float yr = (f.y + 0.5) * 4.6 + 0.3, row = floor(yr), y = yr - row;
    float x = (f.x + 0.5) * 25.0 + 3.0 * Hash33(vec3(row, id, 2.0)).x, sh = 0.0; x += 0.55 * sin(x * 0.8 + row * 4.0 + id);
    float i = floor(x), g = x - i; vec3 h = Hash33(vec3(i, row, id));
    float lean = (h.z - 0.5) * 0.35 * step(0.8, h.y), top = 0.62 + 0.30 * h.x;
    g += lean * (y - 0.4);
    float aa = max(fp * 25.0, 0.02), gap = (1.0 - smoothstep(0.03, 0.03 + aa, min(g, 1.0 - g))) * step(0.45, h.z) * smoothstep(0.0, 0.3, y);
    float over = smoothstep(top, top + 0.02 + fp * 4.6, y), hole = step(0.93, h.y);            // вынутая книга
    float board = 1.0 - smoothstep(0.075, 0.075 + 0.02 + fp * 4.6, y);
    float L = max(max(gap * 0.75, over), hole) * (1.0 - board), far = smoothstep(0.3, 1.0, fp * 25.0);
    return vec2(mix(L, 0.27, far), (1.0 - board * 0.5) * (0.35 + 0.65 * h.y));
}
vec3 RenderTesseract(vec3 ro, vec3 rd, float T) {
    float pix = 2.0 * tan(iFovRadians * 0.5) / iResolution.y;
    vec3 q0, qd;
    for (int i = 0; i < 3; i++) { q0[i] = dot(g_tessU[i], ro) + g_tessO[i] + 0.5; qd[i] = dot(g_tessU[i], rd); }
    qd = mix(qd, vec3(1e-5), lessThan(abs(qd), vec3(1e-5)));
    vec3 inv = 1.0 / qd, sg = sign(qd), cell = floor(q0), nt = (cell + 0.5 + 0.5 * sg - q0) * inv, acc = vec3(0.0);
    float tr = 1.0, t0 = 0.0, tHit = 1e9;
    vec3 col = vec3(0.0);
    for (int s = 0; s < 64; s++) {
        float t1 = min(nt.x, min(nt.y, nt.z));
        if (t0 > 30.0 || tr < 0.02) break;
        vec3 ce = cell + 0.5, tc = (ce - q0) * inv, th = TW * abs(inv), ta = tc - th, tb = tc + th;
        // ближайшая из трёх балок клетки
        float tH = 1e9; int ax = 0, fc = 0;
        for (int k = 0; k < 3; k++) {
            int a = k == 0 ? 1 : 0, b = k == 2 ? 1 : 2;
            float n = max(ta[a], ta[b]), f = min(tb[a], tb[b]);
            if (n < f && n >= t0 && n < min(t1, tH) && n > 0.012) { tH = n; ax = k; fc = ta[a] > ta[b] ? a : b; }
        }
        // проёмы между балками: плоскости через узлы, в части из них стоят полки
        for (int k = 0; k < 3; k++) {
            float t = tc[k];
            if (k == 1 || t <= t0 || t >= min(t1, tH) || t < 0.02) continue;
            vec3 q = q0 + qd * t, w = floor(q - 0.5); w[k] = cell[k];
            vec3 h = Hash33(w + float(k) * 19.0 + 7.0);
            if (h.x > 0.42) continue;
            vec2 f = k == 0 ? fract(q.zy - 0.5) - 0.5 : fract(q.xy - 0.5) - 0.5;
            float fp = t * pix / max(abs(qd[k]), 0.08) * 1.5;
            vec2 sh = TessShelf(f / (1.0 - 2.0 * TW), floor(h.y * 91.0), fp);
            vec3 back = vec3(0.40, 0.345, 0.275) * (0.35 + 0.65 * h.z) * (0.75 + 0.5 * N3Tess(vec3(q * 3.1)));
            if (g_snapCount > 0) back = mix(back, 1.3 * texture(g_snaps, vec3(f / (1.0 - 2.0 * TW) + 0.5, floor(h.y * 0.999 * float(g_snapCount)))).rgb, 0.65);
            back *= max(1.0 - 2.6 * dot(f, f), 0.12);
            vec3 body = mix(vec3(0.085, 0.066, 0.050), vec3(0.052, 0.055, 0.056), step(0.6, sh.y)) * sh.y * (0.55 + 2.2 / (1.0 + 2.0 * t * t)) + back * 0.07;
            float fog = exp(-0.13 * t);
            acc += tr * mix(vec3(0.105, 0.092, 0.075), mix(body, back, sh.x), fog);
            tr = 0.0; tHit = t; break;
        }
        if (tr <= 0.0) break;
        if (tH < 1e8) {
            vec3 q = q0 + qd * tH, l = q - ce;
            int a = fc == ax ? 0 : 3 - fc - ax;                    // поперёк балки по этой грани
            float fp = tH * pix / max(abs(qd[fc]), 0.06), u = l[a], along = q[ax];
            float id = dot(cell, vec3(7.0, 31.0, 57.0)) - 0.0 + float(ax * 5 + fc) * 3.1 + sg[fc];
            id -= cell[ax] * vec3(7.0, 31.0, 57.0)[ax];            // нить идёт через все клетки, не прерываясь
            vec3 st = TessStrand(u, along, id, fp, T);
            // выступы нитей: смотрим вскользь - нижние закрыты верхними
            float du = qd[a] / max(abs(qd[fc]), 0.25) * 0.010 * (1.0 - st.z);
            st = TessStrand(u + du, along, id, fp, T);
            float ed = TW - abs(u), cr = abs(l[ax]) - TW;          // край балки и место, где в неё входит поперечная
            float ao = (0.45 + 0.55 * smoothstep(0.0, 0.05, ed)) * (0.35 + 0.65 * smoothstep(0.0, 0.20, cr)) * (0.7 + 0.3 * st.z);
            // свет - из середин комнат и немного сверху
            float room = 0.35 + 0.9 * smoothstep(0.0, 0.33, cr), side = fc == 1 ? (sg.y < 0.0 ? 1.15 : 0.55) : (fc == 0 ? 0.85 : 0.70);
            vec3 L = vec3(1.0, 0.90, 0.76) * (room * side * 2.5 + 1.6 / (1.0 + 1.3 * tH * tH));
            col = TessPaint(st) * L * ao;
            float fog = exp(-0.13 * tH);
            acc += tr * mix(vec3(0.105, 0.092, 0.075), col, fog); tr = 0.0; tHit = tH; break;
        }
        // свободные нити: тянутся через пустоту рядом с балками
        for (int k = 0; k < 3; k++) {
            int a = k == 0 ? 1 : 0, b = k == 2 ? 1 : 2;
            vec3 hh = Hash33(vec3(cell[a], cell[b], float(k) * 11.0));
            for (int j = 0; j < 2; j++) {
                vec3 h = fract(hh * (3.7 + 5.1 * float(j)) + 0.13 * float(j));
                vec2 c2 = vec2(cell[a], cell[b]) + 0.5 + sign(h.xy - 0.5) * (TW + 0.02 + 0.30 * fract(h.xy * 7.3)), o = vec2(q0[a], q0[b]) - c2, d = vec2(qd[a], qd[b]);
                float dd = max(dot(d, d), 1e-6), t = -dot(o, d) / dd;
                if (t < max(t0, 0.03) || t > t1) continue;
                float ds = length(o + d * t), w = 0.0008, ww = max(w, 0.7 * t * pix);
                acc += tr * vec3(0.62, 0.56, 0.48) * (0.35 + 0.65 * h.z) * exp(-ds * ds / (ww * ww)) * w / ww * exp(-0.13 * t) * 0.8;
            }
        }
        t0 = t1; vec3 m = step(nt, vec3(t1)); cell += sg * m; nt += abs(inv) * m;
    }
    return acc + tr * vec3(0.105, 0.092, 0.075);
}
#else
// пока свой вариант шейдера собирается, внутри видна только тёплая дымка
vec3 RenderTesseract(vec3 ro, vec3 rd, float T) { return 0.35 * TessHaze(rd); }
#endif

bool BadFloat4(vec4 v) {
    uvec4 b = floatBitsToUint(v) & uvec4(0x7F800000u);
    return any(equal(b, uvec4(0x7F800000u)));
}

// сдвиг начала луча. Обычно узор меняется каждый кадр; при записи ролика проходы делят шаг поровну
float RayJitter(vec2 p) {
    float f = g_accum.x > 0.0 ? 0.0 : float(iFrame % 64);
    float j = fract(52.9829189 * fract(dot(p + 5.588238 * f, vec2(0.06711056, 0.00583715))));
    return g_accum.x > 0.0 ? fract(j + 0.61803399 / g_accum.x) : j;
}

void mainImage( out vec4 FragColor, in vec2 FragCoord )
{
    vec2 iResolution = iResolution.xy;
    vec2 Uv = (FragCoord.xy + g_accum.yz) / iResolution.xy;      // при записи ролика луч ходит внутри пикселя: сглаживание


    int iBufWidth = int(iResolution.x);

    vec3 CamPosWorld   = texelFetch(iChannel2, ivec2(iBufWidth - 3, 0), 0).xyz;
    vec3 CamRightWorld = texelFetch(iChannel2, ivec2(iBufWidth - 2, 0), 0).xyz;
    vec3 CamUpWorld    = texelFetch(iChannel2, ivec2(iBufWidth - 1, 0), 0).xyz;
    float iUniverseSign = texelFetch(iChannel2, ivec2(iBufWidth - 6, 0), 0).y;

    if (iUniverseSign == 0.0) iUniverseSign = 1.0;
    if (iFrame <= 5 || length(CamRightWorld) < 0.01) {
        CamPosWorld = vec3(-2.0, -3.6, 22.0);
        vec3 fwd = vec3(0.0, 0.15, -1.0);
        CamRightWorld = normalize(cross(fwd, vec3(-0.5, 1.0, 0.0)));
        CamUpWorld    = normalize(cross(CamRightWorld, fwd));
    }
    vec3 CamBackWorld = normalize(cross(CamRightWorld, CamUpWorld));
    g_volRight = CamRightWorld; g_volUp = CamUpWorld;   // лучи и блики звёзд внутри туманностей

    mat3 CamRotMat = mat3(CamRightWorld, CamUpWorld, CamBackWorld);
    mat4 iInverseCamRot = mat4(CamRotMat);

    // трассировщик считает от главной дыры, а она сама кружит вокруг центра масс
    vec3 CamPosBH = CamPosWorld - (BH2_ON ? g_bh1Pos : vec3(0.0));
    vec3 RelPos = transpose(CamRotMat) * (-CamPosBH);
    vec4 iBlackHoleRelativePosRs = vec4(RelPos, 0.0);

    vec3 DiskNormalWorld = vec3(0.0, 1.0, 0.0);
    vec3 DiskTangentWorld = vec3(1.0, 0.0, 0.0);
    vec4 iBlackHoleRelativeDiskNormal = vec4(transpose(CamRotMat) * DiskNormalWorld, 0.0);
    vec4 iBlackHoleRelativeDiskTangen = vec4(transpose(CamRotMat) * DiskTangentWorld, 0.0);

    vec2 Jitter = vec2(RandomStep(Uv, fract(iTime * 1.0 + 0.5)), RandomStep(Uv, fract(iTime * 1.0))) / iResolution;

    vec4 FinalColor = vec4(0.0);
    vec3 Points = vec3(0.0);                 // свет компактных источников, линейный
    float CurrentShift = 1.0;
    float TessMix = smoothstep(0.42, 0.9, g_tessBlend);
    if (TessMix < 0.999) {
        // при падении картинка снаружи стягивается к центру, будто всё уходит в точку
        float fall = g_tessBlend * g_tessBlend;
        vec2 FallUv = 0.5 + (Uv - 0.5) * (1.0 - 0.55 * fall);
        TraceResult res = TraceRay(FallUv + 0.5 * Jitter, iResolution,
                                   iInverseCamRot, iBlackHoleRelativePosRs,
                                   iBlackHoleRelativeDiskNormal, iBlackHoleRelativeDiskTangen,
                                   iUniverseSign);

        FinalColor = res.AccumColor;
        float CurrentStatus = res.Status;
        vec3 CurrentDir = res.EscapeDir;
        CurrentShift = res.FreqShift;
        if (g_gwAmpR > 0.0 && length(CurrentDir) > 0.5) CurrentDir = GwDeflect(CurrentDir, CamPosWorld);
        if (g_gw2A.w > 0.0 && length(CurrentDir) > 0.5) {
            // у камеры - волна, излучённая R назад
            float hA, hP; GwHist(length(CamPosWorld - g_gw2A.xyz), hA, hP);
            if (hA > 0.0) CurrentDir = GwDeflectSrc(CurrentDir, CamPosWorld, g_gw2A.xyz, g_gw2B.xyz, hA * g_gw2A.w, hP, 0.0, g_gw2C.y);
        }

        // Сетка на небесной сфере: широты и долготы через 15 градусов по направлению ухода луча.
        if (g_grid == 1) {
            vec3 gd = length(CurrentDir) > 0.5 ? normalize(CurrentDir) : vec3(0.0, 0.0, 1.0);
            vec2 ll = vec2(atan(gd.z, gd.x), asin(clamp(gd.y, -1.0, 1.0))) / (3.14159265 / 12.0);
            vec2 ll2 = vec2(fract(ll.x / 24.0 + 0.5) * 24.0, ll.y);
            vec2 fw = min(fwidth(ll), fwidth(ll2)) + 1e-4;
            vec2 dd = abs(fract(ll + 0.5) - 0.5) / fw;
            float gl = 1.0 - smoothstep(0.6, 1.6, min(dd.x, dd.y));
            if (CurrentStatus > 0.5 && CurrentStatus < 20.0 && CurrentStatus != 3.0)
                FinalColor.rgb += (1.0 - FinalColor.a) * vec3(0.4, 0.6, 0.8) * gl * 0.35;
        }

        // отсюда кадр линейный: дальше слои складываются как свет
        vec3 Raw = max(FinalColor.rgb, 0.0);
        bool film = g_diskMode == 2 && g_bhOn > 0.5;                 // у «Интерстеллара» своя кривая в Image.glsl, вторая не нужна
        FinalColor = max(ApplyToneMapping(max(FinalColor, vec4(0.0)), CurrentShift), vec4(FinalColor.rgb * 0.0, FinalColor.a));
        if (film) FinalColor.rgb = min(Raw, vec3(60.0));
        FinalColor.a = clamp(res.AccumColor.a, 0.0, 1.0);

        // uv неба и его градиенты по экрану. Считаем до ветвления, иначе dFdx не определён.
        // Шов по долготе: берём производную и от сдвинутой на полоборота копии.
        vec2 SkyUV = SkyUv(length(CurrentDir) > 0.5 ? CurrentDir : vec3(1.0, 0.0, 0.0));
        vec2 SkyUV2 = vec2(fract(SkyUV.x + 0.5), SkyUV.y);
        vec2 sdx = dFdx(SkyUV), sdx2 = dFdx(SkyUV2);
        vec2 sdy = dFdy(SkyUV), sdy2 = dFdy(SkyUV2);
        if (abs(sdx2.x) < abs(sdx.x)) sdx.x = sdx2.x;
        if (abs(sdy2.x) < abs(sdy.x)) sdy.x = sdy2.x;
        // у края тени соседний пиксель может смотреть в другую сторону неба - не размываем всё
        sdx = clamp(sdx, vec2(-0.02), vec2(0.02));
        sdy = clamp(sdy, vec2(-0.02), vec2(0.02));

        if (CurrentStatus > 0.5 && CurrentStatus < 20.0 && CurrentStatus != 3.0 && g_showBackground == 1)
        {
            bool OtherUniverse = mod(floor(CurrentStatus + 0.01), 3.0) == 2.0;
            vec4 Bg = (g_skyMode == 1 && !OtherUniverse) ? SampleSkyTexture(CurrentDir, CurrentShift, SkyUV, sdx, sdy)
                                       : SampleBackground(CurrentDir, CurrentShift, CurrentStatus);
            // у дыры джет и диск складываются с небом до кривой: на этом держится их яркость
            float Tr = 1.0 - FinalColor.a;
            vec3 Trv = vec3(Tr, pow(Tr, 1.6), pow(Tr, 2.5));
            Bg.rgb = max(Bg.rgb, 0.0);
            if (g_bhOn > 0.5 && !film) Bg.rgb = Raw + 0.9999 * Bg.rgb * Trv;
            Bg.rgb = ApplyToneMapping(vec4(Bg.rgb, 1.0), CurrentShift).rgb;
            Bg.rgb = g_bhOn > 0.5 && !film ? max(Bg.rgb - FinalColor.rgb, 0.0) : Bg.rgb * Trv;
            vec3 st = max(gSkyStars, 0.0);
            Points = 4.0 * pow(st, vec3(2.2));
            // галактики и туманности в пространстве: фон за ними гаснет в их пыли
#ifndef FAR_VOLUMES
            if (g_volN > 0 && g_skyMode == 0 && !OtherUniverse && length(CurrentDir) > 0.5) {
                vec3 VE, VT, VS;
                float jit = RayJitter(FragCoord.xy);      // узор каждый кадр сдвигается и усредняется, штриховки не видно
                DeepSky(CamPosWorld, normalize(CurrentDir), gPixAng, jit, VE, VT, VS);
                gVolSeen = smoothstep(0.02, 0.15, 1.0 - min(VT.r, min(VT.g, VT.b)) + dot(VE, vec3(0.5)));
                Bg.rgb = Bg.rgb * VT + VE * g_skyExposure * Trv;
                Points = Points * VT + VS;
            }
#endif
            FinalColor.rgb += Bg.rgb * (film ? g_filmB.z : 1.0);            // выдержка под яркий диск: фон темнее
            Points *= Trv;
        }
        Points += gLayer.rgb;
#ifdef STAR_LIFE
        {
            // оболочка звезды: до поверхности тела, у пойманного дырой луча - до самой дыры
            bool esc = length(CurrentDir) > 0.5;
            vec3 ld = esc ? normalize(CurrentDir) : normalize(CamRotMat * FragUvToDir(Uv + 0.5 * Jitter, tan(iFovRadians / 2.0), iResolution));
            float lt = gHitBody >= 0 ? gHitDist : (esc ? 1e9 : length(CamPosWorld - g_shellA.xyz));
            vec4 sh = LifeShell(CamPosWorld, ld, lt, RayJitter(FragCoord.xy));
            if (!esc && gHitBody < 0) sh.rgb *= 0.22;          // перед тенью только ближняя стенка, тень остаётся тёмной
            FinalColor.rgb = FinalColor.rgb * sh.a + sh.rgb;
            Points *= sh.a;
            gVolSeen = max(gVolSeen, 0.8 * smoothstep(0.0, 0.05, g_shellB.y));
        }
#endif
    }
    if (TessMix > 0.001) {
        vec3 rdT = normalize(CamRotMat * FragUvToDir(Uv + 0.5 * Jitter, tan(iFovRadians / 2.0), iResolution));
        vec3 Tess;
        if (g_interior == 1) {
            // путь света даёт яркость без верхней границы, а тонмаппинг ниже ждёт 0..1
            Tess = RenderFractalInterior(CamPosWorld, rdT, Uv);
            Tess = 0.8 * Tess / (1.0 + Tess);
        } else Tess = RenderTesseract(CamPosWorld, rdT, g_tessTime);
        // проявляется от центра кадра к краям
        float reveal = smoothstep(0.0, 1.0, TessMix * 1.6 - length(Uv - 0.5) * 0.9);
        Tess = ApplyToneMapping(vec4(max(Tess, 0.0), 1.0), 1.0).rgb;
        FinalColor = mix(FinalColor, vec4(Tess, 1.0), clamp(reveal, 0.0, 1.0));
        Points *= 1.0 - clamp(reveal, 0.0, 1.0);
        // короткая тёплая вспышка в момент перехода
        float flash = exp(-pow((g_tessBlend - 0.62) / 0.07, 2.0)) * max(0.0, 1.0 - 1.6 * length(Uv - 0.5));
        FinalColor.rgb += vec3(0.5, 0.38, 0.26) * flash * 0.22;
        CurrentShift = 1.0;
    }

    FinalColor = max(FinalColor, vec4(0.0));
    vec4 PrevColor = vec4(0.0);
    if(iFrame > 0) {
        PrevColor = texelFetch(iHistoryTex, ivec2(FragCoord.xy), 0);
    }

    // Страховка: пиксель с NaN через bloom и накопление кадров расползся бы на весь экран.
    // проверка по битам: isnan драйвер может выкинуть при оптимизации
    if (BadFloat4(FinalColor)) FinalColor = vec4(0.0, 0.0, 0.0, 1.0);
    if (BadFloat4(PrevColor)) PrevColor = FinalColor;
    // внутри фрактала один луч на пиксель шумит - копим кадры дольше
    // тессеракт поворачивается со временем: чем быстрее, тем меньше копим, иначе нити смазываются
    float bwStill = g_interior == 1 ? 0.06 : mix(0.25, 0.55, clamp(g_tessTwist, 0.0, 1.0));
    float bw = (TessMix > 0.99) ? mix(bwStill, 0.8, g_camMoving) : mix(iBlendWeight, 0.75, g_camMoving);   // в полёте старые кадры не копим, иначе смаз
    // планета вращается или летит: если поверхность сдвинулась за кадр больше чем на
    // полпикселя, старый кадр смазал бы её (огни городов тянулись хвостами)
    if (gHitBody >= 0) bw = max(bw, clamp(g_bodyY[gHitBody].w / max(gHitDist * gPixAng, 1e-9) * 0.8, 0.0, 1.0));
    bw = mix(bw, max(bw, 0.97), gSpinBeam);
    if (gBeamLight > 0.0) bw = min(bw, mix(bw, 0.10, gBeamLight * clamp(1.0 - g_camMoving, 0.0, 1.0)));
    // туманность при стоящей камере копим дольше: иначе от шага луча остаётся штриховка
    if (gHitBody < 0) bw = min(bw, mix(bw, 0.12, gVolSeen * clamp(1.0 - g_camMoving, 0.0, 1.0)));
    if (g_diskMode == 1 && g_bhOn > 0.5) bw = min(bw, mix(bw, 0.16, clamp(1.0 - g_camMoving, 0.0, 1.0)));      // струи квазара: зерно выборки уходит за десяток кадров
    if (g_camMoving > 1.2) bw = 1.0;
    if (g_accum.x > 0.0) bw = g_accum.x;                          // запись: ровное среднее по проходам, прошлый кадр не нужен
    // слой точек: своя история, в альфе - где поверхность тела
    vec4 PrevL = iFrame > 0 ? texelFetch(g_layerTex, ivec2(FragCoord.xy), 0) : vec4(0.0);
    gLayer = vec4(min(max(Points, 0.0), vec3(4000.0)), gHitBody >= 0 ? 1.0 : 0.0);
    if (BadFloat4(gLayer)) gLayer = vec4(0.0);
    if (BadFloat4(PrevL)) PrevL = gLayer;
    // точки ярче кадра в тысячи раз: при долгом накоплении след звезды с прошлого места
    // висел белым обломком. Поэтому их копим коротко
    gLayer = mix(PrevL, gLayer, g_accum.x > 0.0 ? bw : max(bw, g_camMoving > 0.5 ? 1.0 : 0.5));
    FragColor = bw * FinalColor + (1.0 - bw) * PrevColor;
}
