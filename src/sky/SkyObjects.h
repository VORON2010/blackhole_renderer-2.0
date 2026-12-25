#pragma once
// Знаменитые объекты процедурного неба: где они на небе (повторяет ProceduralSky и
// SkyFamous в BufferA.glsl - менять вместе). Нужно для телепорта камеры к объекту.
#include <cmath>
#include <cstdio>

namespace skyobj {

struct V3 { float x, y, z; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 Norm(V3 a) { float l = std::sqrt(Dot(a, a)); return l > 0 ? a * (1.0f / l) : V3{0, 0, -1}; }
inline float Fract(float x) { return x - std::floor(x); }

// тот же хеш, что Hash33 в шейдере
inline V3 Hash33(V3 p) {
    p = {Fract(p.x * 0.1031f), Fract(p.y * 0.1030f), Fract(p.z * 0.0973f)};
    float d = p.x * (p.y + 33.33f) + p.y * (p.x + 33.33f) + p.z * (p.z + 33.33f);
    p = {p.x + d, p.y + d, p.z + d};
    return {Fract((p.x + p.y) * p.z), Fract((p.x + p.x) * p.y), Fract((p.y + p.x) * p.x)};
}

struct Obj { const char* name; float l, b, R; };   // R - половина стороны снимка, рад

// порядок = порядок F[] в SkyFamous
inline const Obj kFamous[] = {
    {u8"Треугольник M33", 133.6f, -31.3f, 0.03f},
    {u8"Центавр A (радиогалактика)", -50.5f, 19.4f, 0.014f},
    {u8"Крабовидная туманность", -175.4f, -5.8f, 0.006f},
    {u8"Конская Голова", -153.1f, -16.6f, 0.012f},
    {u8"Туманность Киля (Карина)", -72.4f, -0.6f, 0.06f},
    {u8"Столпы Творения", 17.0f, 0.8f, 0.007f},
    {u8"Туманность Ориона", -151.0f, -19.4f, 0.03f},
    {u8"Улитка", 36.2f, -57.1f, 0.01f},
    {u8"Кольцо M57", 63.2f, 14.0f, 0.003f},
    {u8"Кошачий Глаз", 96.5f, 29.9f, 0.0025f},
    {u8"Вуаль", 74.0f, -8.5f, 0.02f},
    {u8"Геркулес A (радиогалактика)", 31.2f, 29.0f, 0.008f},
    {u8"Квазар 3C 273", -70.0f, 64.4f, 0.003f},
    {u8"M87", -76.8f, 74.5f, 0.016f},
    {u8"Вертушка M101", 102.0f, 59.8f, 0.012f},
    {u8"Водоворот M51", 104.9f, 68.6f, 0.007f},
    {u8"Спираль NGC 1232", -151.2f, -57.8f, 0.006f},
    {u8"Южная Вертушка M83", -45.4f, 32.0f, 0.009f},
    {u8"Спираль с перемычкой NGC 1300", -151.8f, -55.2f, 0.006f},
    {u8"NGC 6744 (похожа на Млечный Путь)", -27.8f, -26.1f, 0.012f},
    {u8"Объект Хога (кольцевая)", 25.4f, 58.6f, 0.006f},
    {u8"NGC 4449 (неправильная)", 136.8f, 72.4f, 0.006f},
    {u8"NGC 1427A (неправильная)", -123.0f, -53.6f, 0.006f},
    {u8"ESO 325-G004 (эллиптическая)", -45.6f, 23.1f, 0.009f},
    {u8"NGC 1132 (эллиптическая)", 176.6f, -51.1f, 0.009f},
    {u8"Большое Магелланово Облако", -79.5f, -32.9f, 0.085f},
    {u8"Малое Магелланово Облако", -57.2f, -44.3f, 0.040f},
    {u8"Тройная туманность M20", 7.0f, -0.3f, 0.009f},
    {u8"Пузырь NGC 7635", 112.2f, 0.2f, 0.005f},
    {u8"Бабочка NGC 6302", -10.5f, 1.1f, 0.003f},
    {u8"Гантель M27", 60.8f, -3.7f, 0.005f},
    {u8"Гомункул (Эта Киля)", -72.4f, -0.63f, 0.004f},
    {u8"Мистическая гора (Киль)", -60.5f, 0.9f, 0.008f},
};
constexpr int kFamousN = sizeof(kFamous) / sizeof(kFamous[0]);
constexpr int kCount = kFamousN + 2;   // + Андромеда и скопление галактик

inline const char* Name(int i) {
    if (i == 0) return u8"Андромеда";
    if (i == 1) return u8"Скопление галактик Abell 2744";
    return kFamous[i - 2].name;
}

// направление на объект i (вариант неба 0) и его угловой размер R
inline V3 Dir(int i, int skySeed, float& R) {
    V3 gC = Norm({0.09f, 0.15f, -0.98f});
    V3 gN = Norm({0.55f, 0.8f, 0.2f});
    gN = Norm(gN - gC * Dot(gN, gC));
    V3 gE = Cross(gN, gC);
    float sk = (float)skySeed * 13.7f;
    if (i == 0) {
        R = 0.1f;
        V3 aC = Norm({0.62f, -0.18f, 0.76f});
        if (skySeed > 0) aC = Norm(Hash33({(float)skySeed, 3.0f, 9.0f}) - V3{0.5f, 0.5f, 0.5f});
        return aC;
    }
    if (i == 1) {
        R = 0.015f;
        return Norm(Hash33({sk, 17.0f, 5.0f}) - V3{0.5f, 0.5f, 0.5f} + gN * 0.8f);
    }
    int k = i - 2;
    const Obj& o = kFamous[k];
    R = o.R;
    float l = o.l * 0.017453293f, b = o.b * 0.017453293f;
    if (skySeed > 0) {
        V3 h = Hash33({sk, (float)k * 7.1f, 41.0f});
        l = 6.2831853f * h.x;
        bool gal = k < 2 || (k > 10 && k < 27);
        float s = h.y - 0.5f;
        float m = std::fabs(s) * 2.0f;
        b = gal ? (s > 0 ? 1.0f : (s < 0 ? -1.0f : 0.0f)) * (0.35f + (1.4f - 0.35f) * m)
                : ((k > 6 && k != 10) ? s * 1.4f : s * 0.25f);
    }
    return Norm((gC * std::cos(l) + gE * std::sin(l)) * std::cos(b) + gN * std::sin(b));
}

// Объёмные объекты (DeepSky.glsl): тип, расстояние, во сколько раз радиус облака больше
// углового размера снимка, параметры, яркость, наклон оси к лучу зрения (градусы)
enum VolType { VT_SPIRAL = 0, VT_ELLIPT = 1, VT_HII = 2, VT_PN = 3, VT_SNR = 4, VT_DARK = 5, VT_QSO = 6, VT_PHOTO = 7 };
// Для VT_PHOTO: p1 - слой атласа galaxies.jpg, p2 - форма (0 объём из assets/sky/volumes,
// 1 наклонный диск), incl и pa - наклон диска и угол его большой оси на снимке.
// Объекты стоят так далеко, что долететь можно только телепортом; изнутри - летай.
struct VolDesc { int obj, type; float dist, rk, p1, p2, bright, incl, pa; };
inline const VolDesc kVols[] = {
    {0, VT_SPIRAL, 1080000.0f, 1.0f, 10, 0, 1.0f, 74.0f, 0.0f},    // Андромеда
    {2, VT_SPIRAL, 900000.0f, 1.0f, 9, 0, 1.0f, 52.0f, 0.0f},      // Треугольник M33
    {3, VT_PHOTO, 900000.0f, 1.4f, 27, 0, 0.8f, 0.0f, 0.0f},       // Центавр A
    {4, VT_PHOTO, 270000.0f, 1.76f, 28, 0, 0.8f, 0.0f, 0.0f},       // Крабовидная
    {5, VT_PHOTO, 345000.0f, 1.76f, 29, 0, 0.8f, 0.0f, 0.0f},       // Конская Голова
    {6, VT_PHOTO, 270000.0f, 1.89f, 30, 0, 0.8f, 0.0f, 0.0f},       // Карина
    {7, VT_PHOTO, 270000.0f, 2.16f, 31, 0, 0.8f, 0.0f, 0.0f},       // Столпы Творения
    {8, VT_PHOTO, 270000.0f, 1.89f, 32, 0, 0.8f, 0.0f, 0.0f},       // Орион
    {9, VT_PHOTO, 270000.0f, 1.62f, 33, 0, 0.8f, 0.0f, 0.0f},       // Улитка
    {10, VT_PHOTO, 270000.0f, 1.62f, 34, 0, 0.8f, 0.0f, 0.0f},      // Кольцо
    {11, VT_PHOTO, 270000.0f, 1.62f, 35, 0, 0.8f, 0.0f, 0.0f},      // Кошачий Глаз
    {12, VT_PHOTO, 270000.0f, 1.76f, 36, 0, 0.8f, 0.0f, 0.0f},      // Вуаль
    {13, VT_PHOTO, 1080000.0f, 1.5f, 41, 0, 0.8f, 0.0f, 0.0f},     // Геркулес A
    {14, VT_PHOTO, 1080000.0f, 1.0f, 42, 0, 0.8f, 0.0f, 0.0f},     // квазар 3C 273
    {15, VT_PHOTO, 1080000.0f, 1.2f, 43, 0, 0.8f, 0.0f, 0.0f},     // M87
    // спирали: p1 - слой снимка-диска (assets/sky/disks), наклон - как на небе
    {16, VT_SPIRAL, 1080000.0f, 1.0f, 0, 0, 1.0f, 18.0f, 0.0f},
    {17, VT_SPIRAL, 1080000.0f, 1.0f, 1, 0, 1.0f, 20.0f, 0.0f},
    {18, VT_SPIRAL, 1080000.0f, 1.0f, 2, 0, 1.0f, 28.0f, 0.0f},
    {19, VT_SPIRAL, 1080000.0f, 1.0f, 3, 0, 1.0f, 24.0f, 0.0f},
    {20, VT_SPIRAL, 1080000.0f, 1.0f, 4, 0, 1.0f, 45.0f, 0.0f},
    {21, VT_SPIRAL, 1080000.0f, 1.0f, 5, 0, 1.0f, 48.0f, 0.0f},
    {22, VT_SPIRAL, 1080000.0f, 1.0f, 6, 0, 1.0f, 12.0f, 0.0f},    // объект Хога
    {23, VT_PHOTO, 1080000.0f, 1.3f, 37, 0, 0.8f, 0.0f, 0.0f},    // неправильные
    {24, VT_PHOTO, 1080000.0f, 1.3f, 38, 0, 0.8f, 0.0f, 0.0f},
    // эллиптические: p1 - чей профиль света, p2 - сжатие
    {25, VT_ELLIPT, 1080000.0f, 1.0f, 0, 0.82f, 1.0f, 60.0f, 0.0f},
    {26, VT_ELLIPT, 1080000.0f, 1.0f, 1, 0.68f, 1.0f, 75.0f, 0.0f},
    // спутники Млечного Пути: ближе прочих галактик, видны глазом
    {27, VT_SPIRAL, 420000.0f, 1.25f, 11, 0, 1.0f, 33.0f, 0.0f},
    {28, VT_SPIRAL, 470000.0f, 1.25f, 12, 0, 1.0f, 50.0f, 0.0f},
    {29, VT_PHOTO, 270000.0f, 1.76f, 32, 0, 0.8f, 0.0f, 0.0f},      // Тройная
    {30, VT_PHOTO, 270000.0f, 1.76f, 35, 0, 0.8f, 0.0f, 0.0f},      // Пузырь
    {31, VT_PHOTO, 270000.0f, 1.76f, 33, 0, 0.8f, 0.0f, 0.0f},      // Бабочка
    {32, VT_PHOTO, 270000.0f, 1.76f, 33, 0, 0.8f, 0.0f, 0.0f},      // Гантель
    {33, VT_PHOTO, 200000.0f, 1.3f, 33, 0, 0.8f, 0.0f, 0.0f},      // Гомункул: стоит ближе самой туманности Киля
    {34, VT_PHOTO, 270000.0f, 2.03f, 31, 0, 0.8f, 0.0f, 0.0f},      // Мистическая гора
};
// слот объёма в assets/sky/volumes (порядок как в tools/make_deepsky_volumes.py)
inline int PhotoSlot(int obj) {
    static const int s[16] = {-1, -1, -1, 9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12};
    if (obj == 23) return 13;          // неправильные галактики - тоже облака
    if (obj == 24) return 14;
    if (obj == 27 || obj == 28) return obj - 6;      // Магеллановы Облака
    if (obj >= 29 && obj <= 34) return obj - 6;
    return obj >= 0 && obj < 16 ? s[obj] : -1;
}
// цвет этих объёмов сверен со снимком по зонам (tools/make_zone_targets.py)
inline bool Zoned(int slot) { return (slot >= 0 && slot <= 10) || slot > 22; }
// эти при подлёте считаются крупно (NebBake.glsl)
inline bool HiBake(int slot) { return Zoned(slot) || (slot > 14 && slot < 21); }
// диск: наклон плоскости (глубина = a*x + b*y) и толщина; объём: номер слота
// Масштаб яркости объёмов (печатают tools/make_measured_volumes.py - слоты 0-8 - и
// tools/make_nebula_volumes.py - остальные; порядок слотов тот же).

inline const float kVolGain[29] = {6.9178f, 12.4099f, 6.5089f, 19.1676f, 5.8202f, 5.1969f, 7.8367f, 12.3090f, 8.8253f, 1.7244f, 3.0543f, 45.0000f, 33.7205f, 8.3755f, 9.0962f, 2.3312f, 2.5253f, 36.7596f, 2.3068f, 36.1073f, 2.7552f, 13.1556f, 10.0821f, 8.5420f, 2.7942f, 5.6665f, 2.5253f, 5.6665f, 19.1676f};
// туманность со снимка смотрим с такого расстояния (в её радиусах); отсюда же NebBake.glsl
// сверяет её цвет с замерами
constexpr float kNebView = 1.6f;
inline void PhotoShape(const VolDesc& v, float out[3]) {
    out[0] = (float)PhotoSlot(v.obj); out[1] = 0.0f; out[2] = 0.0f;
}
constexpr int kVolN = sizeof(kVols) / sizeof(kVols[0]);

// Объект, стоящий в начале координат (сцена «Пульсар в Крабовидной»), -1 - никакой. Рядом с
// телами координаты малы, иначе у float не хватает точности. Сдвиг в единицу задаёт разворот.
inline int gHomeObj = -1;
struct VolPlace { V3 c; float R; V3 axis; };
// где стоит объект: центр, радиус, ось
inline VolPlace Place(const VolDesc& v, int skySeed) {
    float ang = 0.01f;
    V3 dir = Dir(v.obj, skySeed, ang);
    VolPlace p;
    p.c = dir * (v.obj == gHomeObj ? 1.0f : v.dist);
    p.R = ang * v.dist * v.rk;
    V3 h = Hash33({(float)v.obj * 3.1f, 5.0f, (float)skySeed + 2.0f});
    V3 up = Norm(V3{0.55f, 0.8f, 0.2f} + (h - V3{0.5f, 0.5f, 0.5f}) * 1.2f);
    up = Norm(up - dir * Dot(up, dir));
    float a = v.incl * 0.017453293f;
    // ось под углом incl к лучу зрения (на нас - минус dir)
    p.axis = Norm(dir * (-std::cos(a)) + up * std::sin(a));
    return p;
}
// Каталог номера неба: 70 далёких галактик и 60 туманностей. Они маленькие на небе (глазом -
// пятнышки), зато к каждой можно телепортироваться. Рисунок - с одного из настоящих снимков,
// но повёрнут, отражён и другого размера.
struct RandNeb { V3 c; float R; V3 axis; int type; float p1, p2, bright, seed; int like; };
constexpr int kRandGalN = 70, kRandNebN = 130;
inline RandNeb CatalogObj(int i, int skySeed) {
    V3 gC = Norm({0.09f, 0.15f, -0.98f});
    V3 gN = Norm({0.55f, 0.8f, 0.2f});
    gN = Norm(gN - gC * Dot(gN, gC));
    V3 gE = Cross(gN, gC);
    // слот объёма, слой снимка, угловой размер (от, до), на кого похожа (100+ - своё имя)
    struct Kind { int slot, layer; float a0, a1; int like; };
    static const Kind K[] = {
        {2, 30, 0.005f, 0.014f, 6}, {15, 33, 0.002f, 0.005f, 100}, {8, 36, 0.004f, 0.012f, 12}, {17, 30, 0.004f, 0.012f, 102},
        {5, 33, 0.002f, 0.005f, 9}, {20, 29, 0.003f, 0.009f, 105}, {24, 35, 0.003f, 0.007f, 103}, {4, 32, 0.004f, 0.013f, 8},
        {7, 35, 0.002f, 0.004f, 11}, {19, 36, 0.004f, 0.010f, 104}, {3, 31, 0.004f, 0.009f, 7}, {6, 34, 0.002f, 0.005f, 10},
        {0, 28, 0.003f, 0.007f, 4}, {1, 29, 0.003f, 0.009f, 5}, {6, 34, 0.002f, 0.004f, 10},
        {23, 32, 0.004f, 0.011f, 29}, {24, 35, 0.003f, 0.007f, 30}, {25, 33, 0.002f, 0.005f, 31},
    };
    static const int likeSpiral[] = {16, 17, 18, 19, 20, 21, 22, -1, -1, 2, 0};
    V3 h = Hash33({(float)i * 7.13f + 1.0f, (float)skySeed * 3.7f + 11.0f, 5.3f});
    V3 h2 = Hash33({(float)i * 3.31f + 9.0f, 2.0f, (float)skySeed * 1.9f + 4.0f});
    V3 h3 = Hash33({(float)i * 5.77f + 3.0f, (float)skySeed * 2.3f + 7.0f, 8.1f});
    RandNeb r;
    float l = h.x * 6.2831853f;
    if (i < kRandGalN) {
        // галактики - вдали от полосы Млечного Пути: там их закрывает пыль
        float b = std::asin(0.25f + 0.74f * h2.y) * (h.y < 0.5f ? -1.0f : 1.0f);
        V3 d = Norm((gC * std::cos(l) + gE * std::sin(l)) * std::cos(b) + gN * std::sin(b));
        float dist = 700000.0f + 350000.0f * h2.z;
        r.c = d * dist; r.R = (0.0022f + 0.0075f * h2.x * h2.x) * dist;
        r.axis = Norm(h3 - V3{0.5f, 0.5f, 0.5f});
        r.bright = 1.0f; r.seed = 125.66371f + 6.2831853f * Fract(h.z * 17.3f) + 6.2831853f * i;
        if (h.z < 0.14f) {                                              // эллиптические
            r.type = VT_ELLIPT; r.p1 = h3.x > 0.5f ? 1.0f : 0.0f; r.p2 = 0.55f + 0.4f * h3.y;
            r.like = r.p1 > 0.5f ? 26 : 25;
        } else if (h.z < 0.30f) {                                       // неправильные
            int k = h3.x > 0.5f ? 1 : 0;
            r.type = VT_PHOTO; r.axis = {13.0f + k, h2.y * 6.2831853f, h3.y > 0.5f ? 1.0f : 0.0f};
            r.seed = 520.0f + 3.7f * i;
            r.p1 = 37.0f + k; r.p2 = kVolGain[13 + k]; r.bright = 0.7f; r.like = 23 + k;
        } else {
            static const int kinds[] = {0, 1, 2, 3, 4, 5, 9, 10, 0, 1, 2, 3};
            int k = Fract(h.z * 31.7f) < 0.03f ? 6 : kinds[(i * 5 + skySeed) % 12];
            r.type = VT_SPIRAL; r.p1 = (float)k; r.p2 = h3.y > 0.5f ? 1.0f : 0.0f;
            r.like = likeSpiral[k];
        }
        return r;
    }
    float b = (h.y < 0.5f ? -1.0f : 1.0f) * std::fmin(-0.10f * std::log(std::fmax(1e-3f, h2.y)), 1.0f);
    V3 d = Norm((gC * std::cos(l) + gE * std::sin(l)) * std::cos(b) + gN * std::sin(b));
    // виды чередуются, долгота идёт золотым углом: соседние номера не похожи и не налезают
    int n = i - kRandGalN, k = (n * 5 + n / 18 + skySeed) % 18;
    float ang = (K[k].a0 + (K[k].a1 - K[k].a0) * h2.x * h2.x) * 1.9f;
    l = 2.3999632f * n + 0.05f * h.x + 0.7f * skySeed;
    d = Norm((gC * std::cos(l) + gE * std::sin(l)) * std::cos(b) + gN * std::sin(b));
    for (int j = 0; j < kFamousN; j++) {
        float fr = 0.0f; V3 fd = Dir(j + 2, skySeed, fr);
        if (Dot(fd, d) > std::cos(1.6f * fr + 1.6f * ang + 0.02f)) d = Norm(d + gN * (b < 0 ? -0.22f : 0.22f));
    }
    float dist = 150000.0f + 400000.0f * h2.z;
    r.c = d * dist;
    r.R = ang * dist;
    // столпы, Голова и хобот стоят почти прямо: вверх ногами они не читаются
    bool solid = K[k].slot == 1 || K[k].slot == 3 || K[k].slot == 20;
    r.axis = {(float)K[k].slot, solid ? (h3.y - 0.5f) * 0.7f : h3.y * 6.2831853f, h3.x < 0.5f ? 1.0f : 0.0f};
    r.type = VT_PHOTO;
    r.p1 = (float)K[k].layer; r.p2 = kVolGain[K[k].slot];
    r.bright = 0.6f + 0.25f * h3.z;
    r.seed = 600.0f + (float)(i * 37 % 131) * 1.37f + 0.37f * (float)skySeed;
    r.like = K[k].like;
    return r;
}
// Скопление Abell 2744: гигантская эллиптическая в середине, вокруг рой старых жёлтых
// галактик, спирали - по окраинам. Стоит в пространстве, снимок на небе - вид издалека.
constexpr int kClusterN = 44;
struct ClusterPlace { V3 c; float R; };
inline ClusterPlace Cluster(int skySeed) { float a = 0.015f; V3 d = Dir(1, skySeed, a); return {d * 1080000.0f, 1.5f * a * 1080000.0f}; }
inline RandNeb ClusterObj(int i, int skySeed) {
    ClusterPlace cl = Cluster(skySeed);
    V3 h = Hash33({(float)i * 5.3f + 2.0f, 71.0f, (float)skySeed + 3.0f}), g = Hash33({31.0f, (float)i * 2.9f + 1.0f, (float)skySeed + 8.0f});
    RandNeb r;
    float z = 2.0f * h.x - 1.0f, f = 6.2831853f * h.y, q = std::sqrt(std::fmax(0.0f, 1.0f - z * z));
    float rad = i == 0 ? 0.0f : 0.10f + 0.85f * h.z * h.z;
    // два ядра: скопление - след столкновения
    V3 core = (i % 3 == 1) ? V3{0.34f, -0.10f, 0.12f} : V3{0.0f, 0.0f, 0.0f};
    r.c = cl.c + (V3{q * std::cos(f), z * 0.75f, q * std::sin(f)} * rad + core) * cl.R;
    bool sp = i > 6 && rad > 0.30f && g.z < 0.45f;
    r.R = cl.R * (i == 0 ? 0.40f : (i == 1 ? 0.27f : (sp ? 0.055f + 0.07f * g.x : 0.055f + 0.15f * g.x * g.x)));
    r.axis = Norm(g - V3{0.5f, 0.5f, 0.5f});
    r.like = -1; r.bright = 1.0f;
    r.seed = 125.66371f + 6.2831853f * (7.0f * i + g.y);
    static const int kinds[] = {0, 1, 2, 3, 4, 5, 10};
    if (sp) { r.type = VT_SPIRAL; r.p1 = (float)kinds[i % 7]; r.p2 = (float)(i & 1); r.bright = 0.85f; }
    else { r.type = VT_ELLIPT; r.p1 = i == 0 ? 1.0f : (float)(i & 1); r.p2 = 0.55f + 0.4f * g.y; r.bright = i == 0 ? 1.2f : 1.0f; }
    return r;
}
constexpr int kAll = kCount + kRandNebN;
// имя в списке: сначала известные, потом каталог этого неба
inline const char* NameAll(int i, int skySeed) {
    if (i < kCount) return Name(i);
    static char buf[160];
    static const char* kOwn[] = {u8"бабочка", u8"гантель", u8"розетка", u8"пузырь горячей звезды", u8"медуза (остаток взрыва)", u8"хобот слона"};
    int k = i - kCount;
    RandNeb r = CatalogObj(k, skySeed);
    const char* t = k >= kRandGalN ? u8"Туманность" : (r.type == VT_SPIRAL ? u8"Спиральная галактика" : (r.type == VT_ELLIPT ? u8"Эллиптическая галактика" : u8"Неправильная галактика"));
    std::snprintf(buf, sizeof buf, u8"%s %03d, вид: %s", t, k + 1, r.like >= 100 ? kOwn[r.like - 100] : (r.like >= 0 ? Name(r.like) : u8"своя"));
    return buf;
}

inline int VolOf(int obj) {
    for (int i = 0; i < kVolN; i++) if (kVols[i].obj == obj) return i;
    return -1;
}

} // namespace skyobj
