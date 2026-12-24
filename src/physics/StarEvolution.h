#pragma once
// Жизнь одиночной звезды от сжатия облака до остатка. Полный расчёт строения не делаем:
// светимость, радиус и сроки - по подгонкам к моделям, дальше трек идёт через опорные точки.
//   Главная последовательность: L и R - Tout et al. 1996, срок - Hurley et al. 2000 (Z = 0.02).
//   Масса белого карлика - Kalirai et al. 2008, яркость на асимптотической ветви - Paczynski 1970.
//   Другая металличность и вращение - множители «в ту сторону и примерно настолько».
#include <algorithm>
#include <cmath>
#include <vector>

namespace life {

enum class Stage { Protostar, MainSequence, Subgiant, RedGiant, HeFlash, HeBurning, Agb, Supergiant, WolfRayet, PlanetaryNebula, Supernova, Remnant };
enum class RemnantType { WhiteDwarf, NeutronStar, BlackHole };

struct StellarPreset { const char* name; float mass, metal, rot; };
inline const StellarPreset kPresets[] = {
    {u8"Красный карлик", 0.2f, 1.0f, 0.1f}, {u8"Солнце", 1.0f, 1.0f, 0.05f}, {u8"Сириус", 2.1f, 1.0f, 0.2f},
    {u8"Бетельгейзе", 16.0f, 1.0f, 0.1f}, {u8"Ригель", 21.0f, 1.0f, 0.2f}, {u8"Эта Киля", 100.0f, 1.0f, 0.3f}, {u8"Звезда без металлов", 60.0f, 0.02f, 0.4f}};

// Во что звезда превращается
struct RemnantState { RemnantType type; float mass; float radiusKm; float ejecta; bool fizzled; };

struct Sample {
    Stage stage; float phase, u;            // вся жизнь 0..1 и доля внутри стадии
    double ageMyr; float mass, L, T, R;     // Msun, Lsun, К, Rsun
    float pulse;                            // размах пульсаций, доля радиуса
};

inline const char* StageName(Stage s, float mass) {
    switch (s) {
        case Stage::Protostar: return u8"протозвезда, набирает массу";
        case Stage::MainSequence: return mass < 0.5f ? u8"красный карлик, горит водород" : u8"главная последовательность, горит водород";
        case Stage::Subgiant: return mass > 8.0f ? u8"уходит с последовательности" : u8"субгигант";
        case Stage::RedGiant: return u8"красный гигант";
        case Stage::HeFlash: return u8"гелиевая вспышка";
        case Stage::HeBurning: return u8"горит гелий";
        case Stage::Agb: return u8"асимптотическая ветвь, пульсирует";
        case Stage::Supergiant: return u8"сверхгигант";
        case Stage::WolfRayet: return u8"Вольф — Райе, оболочку сдуло";
        case Stage::PlanetaryNebula: return u8"сбрасывает оболочку";
        case Stage::Supernova: return u8"коллапс ядра";
        default: return u8"остаток";
    }
}

inline float ZamsL(float M) {
    double m = M;
    return (float)((0.39704170 * std::pow(m, 5.5) + 8.52762600 * std::pow(m, 11)) /
        (0.00025546 + m * m * m + 5.43288900 * std::pow(m, 5) + 5.56357900 * std::pow(m, 7) + 0.78866060 * std::pow(m, 8) + 0.00586685 * std::pow(m, 9.5)));
}
inline float ZamsR(float M) {
    double m = M;
    return (float)((1.71535900 * std::pow(m, 2.5) + 6.59778800 * std::pow(m, 6.5) + 10.08855000 * std::pow(m, 11) + 1.01249500 * std::pow(m, 19) + 0.07490166 * std::pow(m, 19.5)) /
        (0.01077422 + 3.08223400 * m * m + 17.84778000 * std::pow(m, 8.5) + std::pow(m, 18.5) + 0.00022582 * std::pow(m, 19.5)));
}
inline double MainSequenceMyr(float M) {
    double m = M;
    return 0.95 * (1593.890 + 2706.708 * std::pow(m, 4) + 146.6143 * std::pow(m, 5.5) + std::pow(m, 7)) / (0.04141960 * m * m + 0.3426349 * std::pow(m, 7));
}
inline float TeffOf(float L, float R) { return 5772.0f * std::pow(L / (R * R), 0.25f); }
inline float RadiusOf(float L, float T) { float k = 5772.0f / T; return std::sqrt(L) * k * k; }

inline RemnantState Remnant(float M, float metal) {
    RemnantState r{};
    if (M < 8.0f) {
        r.type = RemnantType::WhiteDwarf;
        r.mass = M < 0.5f ? 0.85f * M : std::fmin(0.109f * M + 0.394f, 1.30f);
        r.radiusKm = 8770.0f * std::cbrt(0.6f / r.mass);
    } else if (M < 20.0f) {
        r.type = RemnantType::NeutronStar;
        r.mass = 1.25f + 0.05f * (M - 8.0f); r.radiusKm = 12.0f;
    } else {
        // чем меньше металлов, тем слабее ветер и тем больше остаётся на дыру
        float wind = std::pow(std::fmin(std::fmax(metal, 0.001f), 3.0f), 0.35f);
        r.type = RemnantType::BlackHole;
        r.mass = std::fmax(5.0f, M / (1.0f + 0.055f * M * wind) * 0.95f);
        r.radiusKm = 2.953f * r.mass;
    }
    // между 25 и 40 массами взрыв ещё есть, выше ядро почти всё проваливается молча
    r.fizzled = r.type == RemnantType::BlackHole && M > 40.0f;
    float preSn = M < 28.0f ? 0.85f * M : std::fmax(r.mass * 1.15f, 0.45f * M);
    r.ejecta = std::fmax((M < 8.0f ? M : preSn) - r.mass, 0.05f) * (r.fizzled ? 0.25f : 1.0f);
    return r;
}

class StarEvolution {
public:
    StarEvolution(float mass, float metal, float rot) { Set(mass, metal, rot); }

    void Set(float mass, float metal, float rot) {
        M = std::fmin(std::fmax(mass, 0.08f), 120.0f); Z = metal; W = rot;
        rem = life::Remnant(M, Z);
        Build();
    }

    // Состояние в доле жизни ph. Величины идут в логарифме, стыки стадий без изломов
    Sample At(float ph) const {
        ph = std::fmin(std::fmax(ph, 0.0f), 1.0f);
        size_t i = 0;
        while (i + 2 < keys.size() && keys[i + 1].ph <= ph) i++;
        const Key& a = keys[i]; const Key& b = keys[i + 1];
        float x = (ph - a.ph) / std::fmax(b.ph - a.ph, 1e-6f), e = x * x * (3.0f - 2.0f * x);
        Sample s{};
        s.stage = a.stage; s.phase = ph;
        s.ageMyr = a.t + (b.t - a.t) * x;
        s.L = std::exp(std::log(a.L) + (std::log(b.L) - std::log(a.L)) * e);
        s.T = std::exp(std::log(a.T) + (std::log(b.T) - std::log(a.T)) * e);
        s.mass = a.m + (b.m - a.m) * e;
        s.R = RadiusOf(s.L, s.T);
        s.pulse = a.pulse + (b.pulse - a.pulse) * x;
        float p0 = a.ph, p1 = b.ph;          // границы стадии, а не отрезка
        for (size_t k = i; k > 0 && keys[k - 1].stage == s.stage; k--) p0 = keys[k - 1].ph;
        for (size_t k = i + 1; k + 1 < keys.size() && keys[k].stage == s.stage; k++) p1 = keys[k + 1].ph;
        s.u = (ph - p0) / std::fmax(p1 - p0, 1e-6f);
        return s;
    }
    float PhaseAtAge(double myr) const {     // обратный ход: возраст -> доля жизни
        for (size_t i = 0; i + 1 < keys.size(); i++)
            if (myr <= keys[i + 1].t) return keys[i].ph + (keys[i + 1].ph - keys[i].ph) * (float)((myr - keys[i].t) / std::fmax(keys[i + 1].t - keys[i].t, 1e-12));
        return 1.0f;
    }
    float FinalePhase() const { return finale; }        // начало сброса оболочки или коллапса
    const RemnantState& Final() const { return rem; }
    double TotalMyr() const { return keys.back().t; }
    float Mass() const { return M; }

private:
    struct Key { float ph; double t; float L, T, m, pulse; Stage stage; };
    std::vector<Key> keys;
    RemnantState rem{};
    float M = 1.0f, Z = 1.0f, W = 0.0f, finale = 0.7f;

    void Add(Stage st, float ph, double t, float L, float T, float m, float pulse = 0.0f) { keys.push_back({ph, t, L, T, m, pulse, st}); }

    void Build() {
        keys.clear();
        const float z = std::fmin(std::fmax(Z, 0.001f), 3.0f);
        // бедные металлами звёзды прозрачнее: ярче, компактнее и живут меньше; вращение подмешивает топливо
        const float L0 = ZamsL(M) * std::pow(z, -0.08f), R0 = ZamsR(M) * std::pow(z, 0.06f), T0 = TeffOf(L0, R0);
        const double tms = MainSequenceMyr(M) * std::pow(z, 0.08f) * (1.0 + 0.25 * W);
        const double tp = std::fmin(30.0 * std::pow((double)M, -2.3), 400.0);
        const float Rp = R0 * (M < 2.0f ? 4.5f : 3.0f), Tp = std::fmin(3000.0f + 450.0f * std::sqrt(M), 5200.0f);
        auto lum = [](float R, float T) { return R * R * std::pow(T / 5772.0f, 4.0f); };

        Add(Stage::Protostar, 0.0f, 0.0, lum(Rp, Tp * 0.62f), Tp * 0.62f, 0.25f * M);
        Add(Stage::Protostar, 0.045f, 0.1 * tp, lum(Rp * 0.8f, Tp), Tp, 0.85f * M, 0.02f);
        Add(Stage::MainSequence, 0.10f, tp, L0, T0, M);
        const bool small = M < 1.2f;
        const float L1 = L0 * (small ? 2.2f : 2.7f), T1 = T0 * (small ? 1.0f : 0.84f);
        double t = tp + tms;

        if (M < 0.5f) {                     // перемешана целиком: гигантом не станет, под конец голубеет
            Add(Stage::MainSequence, 0.55f, t, L0 * 4.0f, T0 * 1.55f, M);
            Add(Stage::MainSequence, 0.66f, t * 1.08, L0 * 6.0f, T0 * 2.1f, M);
            finale = 0.70f;
            Add(Stage::Remnant, finale, t * 1.12, 0.02f, 9000.0f, rem.mass);
            WhiteDwarfTail(t * 1.12);
            return;
        }
        Add(Stage::MainSequence, 0.36f, tp + 0.93 * tms, L1, T1, M);
        if (M < 8.0f) {
            const float Ltip = M < 2.0f ? 2300.0f : 900.0f * std::pow(M / 2.0f, 1.6f), Lb = std::fmax(L1 * 1.6f, 4.0f);
            const float Lhe = M < 2.0f ? 52.0f : 30.0f * std::pow(M / 2.0f, 3.1f) + 25.0f;
            const float The = z < 0.2f && M < 2.0f ? 8500.0f : 4800.0f + 900.0f * std::fmax(M - 2.5f, 0.0f);
            const float Lagb = std::fmax(59250.0f * (rem.mass - 0.522f), 3200.0f), mE = std::fmax(rem.mass + 0.02f, 0.55f * M);
            Add(Stage::Subgiant, 0.38f, tp + tms, Lb, 5000.0f, M);
            Add(Stage::RedGiant, 0.43f, tp + tms * 1.03, Lb * 1.4f, 4700.0f, M);
            Add(M < 2.0f ? Stage::HeFlash : Stage::HeBurning, 0.515f, tp + tms * 1.09, Ltip, M < 2.0f ? 3150.0f : 3900.0f, 0.93f * M, 0.03f);
            Add(Stage::HeBurning, 0.525f, tp + tms * 1.0901, Lhe, The, 0.93f * M);
            Add(Stage::Agb, 0.60f, tp + tms * 1.18, Lhe * 1.8f, 4600.0f, 0.92f * M, 0.02f);
            Add(Stage::Agb, 0.67f, tp + tms * 1.195, Lagb * 0.8f, 3000.0f, 0.75f * M, 0.12f);
            finale = 0.70f;
            t = tp + tms * 1.1952;
            Add(Stage::PlanetaryNebula, finale, t, Lagb, 2900.0f, mE, 0.16f);
            Add(Stage::PlanetaryNebula, 0.735f, t + 0.003, Lagb, 26000.0f, rem.mass);
            Add(Stage::PlanetaryNebula, 0.78f, t + 0.012, Lagb * 0.25f, 115000.0f, rem.mass);
            Add(Stage::Remnant, 0.82f, t + 0.03, lum(rem.radiusKm / 695700.0f, 62000.0f), 62000.0f, rem.mass);
            WhiteDwarfTail(t + 0.03);
            return;
        }
        // массивные: гелий и всё после него - десятая часть жизни
        const float Lsg = L1 * 1.7f, mE = std::fmax(rem.mass * 1.1f, 0.5f * M);
        finale = 0.66f;
        if (M < 28.0f) {
            Add(Stage::Subgiant, 0.38f, tp + tms, L1 * 1.2f, 0.72f * T1, 0.95f * M);
            Add(Stage::Supergiant, 0.43f, tp + tms * 1.012, Lsg, 4300.0f, 0.93f * M, 0.03f);
            if (M < 14.0f) Add(Stage::Supergiant, 0.52f, tp + tms * 1.06, Lsg, 8200.0f, 0.90f * M);     // голубая петля
            Add(Stage::Supergiant, 0.60f, tp + tms * 1.10, Lsg * 1.35f, 3550.0f, 0.86f * M, 0.07f);
            t = tp + tms * 1.105;
            Add(Stage::Supernova, finale, t, Lsg * 1.5f, 3450.0f, 0.85f * M, 0.0f);
        } else {
            Add(Stage::Supergiant, 0.38f, tp + tms, L1 * 1.3f, 16000.0f, 0.85f * M, 0.02f);
            Add(Stage::Supergiant, 0.46f, tp + tms * 1.02, Lsg * 1.2f, 8800.0f, 0.70f * M, 0.09f);
            Add(Stage::WolfRayet, 0.53f, tp + tms * 1.035, Lsg, 42000.0f, 0.58f * M);
            Add(Stage::WolfRayet, 0.60f, tp + tms * 1.09, Lsg * 0.85f, 95000.0f, mE);
            t = tp + tms * 1.10;
            Add(Stage::Supernova, finale, t, Lsg * 0.9f, 120000.0f, mE);
        }
        const float Rn = rem.type == RemnantType::NeutronStar ? rem.radiusKm / 695700.0f : 1e-5f;
        Add(Stage::Remnant, 0.82f, t + 0.001, lum(Rn, 1.2e6f), 1.2e6f, rem.mass);
        Add(Stage::Remnant, 1.0f, t + 100.0, lum(Rn, 1.0e5f), 1.0e5f, rem.mass);
    }
    void WhiteDwarfTail(double t) {          // остывает миллиарды лет
        const float R = rem.radiusKm / 695700.0f;
        auto L = [&](float T) { return R * R * std::pow(T / 5772.0f, 4.0f); };
        Add(Stage::Remnant, 0.90f, t + 700.0, L(14000.0f), 14000.0f, rem.mass);
        Add(Stage::Remnant, 1.0f, t + 9000.0, L(4600.0f), 4600.0f, rem.mass);
    }
};

} // namespace life
