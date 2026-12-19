#pragma once
// Знаменитые объекты процедурного неба: где они на небе (повторяет ProceduralSky и
// SkyFamous в BufferA.glsl - менять вместе). Нужно для телепорта камеры к объекту.
#include <cmath>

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
    {u8"Туманность Карина", -72.4f, -0.6f, 0.06f},
    {u8"Столпы Творения", 17.0f, 0.8f, 0.007f},
    {u8"Туманность Ориона", -151.0f, -19.4f, 0.03f},
    {u8"Улитка", 36.2f, -57.1f, 0.01f},
    {u8"Кольцо M57", 63.2f, 14.0f, 0.003f},
    {u8"Кошачий Глаз", 96.5f, 29.9f, 0.0025f},
    {u8"Вуаль", 74.0f, -8.5f, 0.02f},
    {u8"Геркулес A (радиогалактика)", 31.2f, 29.0f, 0.008f},
    {u8"Квазар 3C 273", -70.0f, 64.4f, 0.003f},
    {u8"M87", -76.8f, 74.5f, 0.016f},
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
enum VolType { VT_SPIRAL = 0, VT_ELLIPT = 1, VT_HII = 2, VT_PN = 3, VT_SNR = 4, VT_DARK = 5, VT_QSO = 6 };
struct VolDesc { int obj, type; float dist, rk, p1, p2, bright, incl; };
inline const VolDesc kVols[] = {
    {0, VT_SPIRAL, 36000.0f, 0.95f, 2.0f, 0.1f, 3.5f, 74.0f},    // Андромеда: две спирали, сильно наклонена
    {2, VT_SPIRAL, 30000.0f, 1.1f, 3.0f, 0.85f, 4.0f, 50.0f},    // M33: клочковатые рукава
    {3, VT_ELLIPT, 30000.0f, 1.4f, 0.85f, 3.0f, 0.6f, 80.0f},    // Центавр A: пыль + струя
    {4, VT_SNR, 9000.0f, 1.3f, 0.0f, 0.0f, 0.12f, 60.0f},         // Краб
    {5, VT_DARK, 9000.0f, 1.0f, 0.0f, 0.0f, 0.5f, 0.0f},         // Конская Голова
    {6, VT_HII, 9000.0f, 1.0f, 0.45f, 1.0f, 0.5f, 50.0f},        // Карина
    {7, VT_HII, 9000.0f, 1.6f, 0.3f, 2.0f, 0.5f, 20.0f},         // Столпы Творения
    {8, VT_HII, 9000.0f, 1.0f, 0.35f, 0.0f, 0.5f, 40.0f},        // Орион
    {9, VT_PN, 9000.0f, 1.1f, 1.0f, 0.9f, 0.05f, 15.0f},          // Улитка
    {10, VT_PN, 9000.0f, 1.6f, 0.0f, 1.5f, 0.07f, 8.0f},          // Кольцо: вытянутая оболочка с торца
    {11, VT_PN, 9000.0f, 1.8f, 2.0f, 1.0f, 0.5f, 50.0f},         // Кошачий Глаз
    {12, VT_SNR, 9000.0f, 1.0f, 1.0f, 0.0f, 1.6f, 30.0f},        // Вуаль
    {13, VT_ELLIPT, 36000.0f, 1.5f, 0.8f, 14.0f, 0.5f, 85.0f},   // Геркулес A: струи и радиопузыри
    {14, VT_QSO, 36000.0f, 1.5f, 0.0f, 0.0f, 1.0f, 80.0f},       // квазар 3C 273
    {15, VT_ELLIPT, 36000.0f, 1.0f, 0.95f, 2.0f, 0.5f, 75.0f},   // M87 и его струя
};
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
inline int VolOf(int obj) {
    for (int i = 0; i < kVolN; i++) if (kVols[i].obj == obj) return i;
    return -1;
}

} // namespace skyobj
