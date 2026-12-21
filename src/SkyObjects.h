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
        bool gal = k < 2 || k > 10;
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
    {4, VT_PHOTO, 270000.0f, 1.3f, 28, 0, 0.8f, 0.0f, 0.0f},       // Крабовидная
    {5, VT_PHOTO, 270000.0f, 1.3f, 29, 0, 0.8f, 0.0f, 0.0f},       // Конская Голова
    {6, VT_PHOTO, 270000.0f, 1.4f, 30, 0, 0.8f, 0.0f, 0.0f},       // Карина
    {7, VT_PHOTO, 270000.0f, 1.6f, 31, 0, 0.8f, 0.0f, 0.0f},       // Столпы Творения
    {8, VT_PHOTO, 270000.0f, 1.4f, 32, 0, 0.8f, 0.0f, 0.0f},       // Орион
    {9, VT_PHOTO, 270000.0f, 1.2f, 33, 0, 0.8f, 0.0f, 0.0f},       // Улитка
    {10, VT_PHOTO, 270000.0f, 1.2f, 34, 0, 0.8f, 0.0f, 0.0f},      // Кольцо
    {11, VT_PHOTO, 270000.0f, 1.2f, 35, 0, 0.8f, 0.0f, 0.0f},      // Кошачий Глаз
    {12, VT_PHOTO, 270000.0f, 1.3f, 36, 0, 0.8f, 0.0f, 0.0f},      // Вуаль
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
};
// слот объёма в assets/sky/volumes (порядок как в tools/make_deepsky_volumes.py)
inline int PhotoSlot(int obj) {
    static const int s[16] = {-1, -1, -1, 9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12};
    if (obj == 23) return 13;          // неправильные галактики - тоже облака
    if (obj == 24) return 14;
    return obj >= 0 && obj < 16 ? s[obj] : -1;
}
// диск: наклон плоскости (глубина = a*x + b*y) и толщина; объём: номер слота
// Масштаб яркости объёмов (печатает tools/make_nebula_volumes.py, порядок слотов тот же).

inline const float kVolGain[15] = {21.9109f, 2.4763f, 45.0000f, 9.3357f, 22.2196f, 13.4375f, 13.3761f, 7.3909f, 30.1997f, 45.0000f, 10.3423f, 45.0000f, 34.7140f, 8.3755f, 9.0962f};
inline void PhotoShape(const VolDesc& v, float out[3]) {
    out[0] = (float)PhotoSlot(v.obj); out[1] = 0.0f; out[2] = 0.0f;
}
constexpr int kVolN = sizeof(kVols) / sizeof(kVols[0]);

struct VolPlace { V3 c; float R; V3 axis; };
// где стоит объект: центр, радиус, ось
inline VolPlace Place(const VolDesc& v, int skySeed) {
    float ang = 0.01f;
    V3 dir = Dir(v.obj, skySeed, ang);
    VolPlace p;
    p.c = dir * v.dist;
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
    // слот объёма, слой снимка, угловой размер (от, до), доля, на кого похожа (номер объекта)
    struct Kind { int slot, layer; float a0, a1, w; int like; };
    static const Kind K[] = {
        {2, 30, 0.004f, 0.014f, 0.16f, 6}, {4, 32, 0.004f, 0.013f, 0.16f, 8}, {3, 31, 0.003f, 0.009f, 0.10f, 7},
        {1, 29, 0.003f, 0.009f, 0.10f, 5}, {5, 33, 0.002f, 0.005f, 0.10f, 9}, {6, 34, 0.002f, 0.004f, 0.10f, 10},
        {7, 35, 0.002f, 0.004f, 0.08f, 11}, {0, 28, 0.003f, 0.007f, 0.10f, 4}, {8, 36, 0.004f, 0.012f, 0.10f, 12},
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
        r.bright = 1.0f; r.seed = 6.2831853f * Fract(h.z * 17.3f);
        if (h.z < 0.14f) {                                              // эллиптические
            r.type = VT_ELLIPT; r.p1 = h3.x > 0.5f ? 1.0f : 0.0f; r.p2 = 0.55f + 0.4f * h3.y;
            r.like = r.p1 > 0.5f ? 26 : 25;
        } else if (h.z < 0.30f) {                                       // неправильные
            int k = h3.x > 0.5f ? 1 : 0;
            r.type = VT_PHOTO; r.axis = {13.0f + k, h2.y * 6.2831853f, h3.y > 0.5f ? 1.0f : 0.0f};
            r.p1 = 37.0f + k; r.p2 = kVolGain[13 + k]; r.bright = 0.7f; r.like = 23 + k;
        } else {
            static const int kinds[] = {0, 1, 2, 3, 4, 5, 9, 10, 0, 1, 2, 5};
            int k = Fract(h.z * 31.7f) < 0.03f ? 6 : kinds[(int)(Fract(h3.z * 13.9f) * 11.99f)];
            r.type = VT_SPIRAL; r.p1 = (float)k; r.p2 = h3.y > 0.5f ? 1.0f : 0.0f;
            r.like = likeSpiral[k];
        }
        return r;
    }
    float b = (h.y < 0.5f ? -1.0f : 1.0f) * std::fmin(-0.10f * std::log(std::fmax(1e-3f, h2.y)), 1.0f);
    V3 d = Norm((gC * std::cos(l) + gE * std::sin(l)) * std::cos(b) + gN * std::sin(b));
    float acc = 0.0f;
    int k = 0;
    for (int j = 0; j < 9; j++) { acc += K[j].w; k = j; if (h.z < acc) break; }
    float dist = 150000.0f + 400000.0f * h2.z;
    r.c = d * dist;
    r.R = (K[k].a0 + (K[k].a1 - K[k].a0) * h2.x * h2.x) * 1.4f * dist;
    r.axis = {(float)K[k].slot, h3.y * 6.2831853f, h3.x < 0.5f ? 1.0f : 0.0f};
    r.type = VT_PHOTO;
    r.p1 = (float)K[k].layer; r.p2 = kVolGain[K[k].slot];
    r.bright = 0.6f + 0.25f * h3.z;
    r.seed = (float)(i * 13 % 29) + 0.37f * (float)skySeed + 3.0f;
    r.like = K[k].like;
    return r;
}
constexpr int kAll = kCount + kRandNebN;
// имя в списке: сначала известные, потом каталог этого неба
inline const char* NameAll(int i, int skySeed) {
    if (i < kCount) return Name(i);
    static char buf[160];
    int k = i - kCount;
    RandNeb r = CatalogObj(k, skySeed);
    const char* t = k >= kRandGalN ? u8"Туманность" : (r.type == VT_SPIRAL ? u8"Спиральная галактика" : (r.type == VT_ELLIPT ? u8"Эллиптическая галактика" : u8"Неправильная галактика"));
    std::snprintf(buf, sizeof buf, u8"%s %03d, вид: %s", t, k + 1, r.like >= 0 ? Name(r.like) : "");
    return buf;
}

inline int VolOf(int obj) {
    for (int i = 0; i < kVolN; i++) if (kVols[i].obj == obj) return i;
    return -1;
}

} // namespace skyobj
