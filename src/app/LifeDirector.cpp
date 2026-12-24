#include "LifeDirector.h"
#include "Bodies.h"
#include <cmath>
#include <cstdio>

// Настоящие размеры на экран не положить: от белого карлика до сверхгиганта сто тысяч раз.
// Рисуем корень третьей степени: порядок и рост видны, а в кадр помещается всё.
static float ShowR(float rsun) { return std::fmax(1.5f * std::pow(rsun, 0.33f), 0.34f); }

void LifeDirector::Enter() {
    active = true; hole = false;
    saved = {state.bhOn, state.diskOn, state.brightmut, state.jetBrightmut, state.darkmut, state.outerRadiusRs, state.bhSize, state.diskMode};
    if (state.diskMode == 1) SetDiskMode(state, 0);
    state.binary = false; state.starOn = false; state.tdeOn = false; state.realUnits = false;
    state.bodies.clear(); state.followBody = -1; state.bodySel = -1;
    state.life.place = true;
}

void LifeDirector::Leave() {
    active = false;
    state.life.shellB[0] = 0.0f;
    state.bhOn = saved.bhOn; state.diskOn = saved.diskOn; state.diskSnap = true; state.brightmut = saved.bright; state.jetBrightmut = saved.jet; state.darkmut = saved.dark;
    state.outerRadiusRs = saved.outer; state.bhSize = saved.size;
    if (saved.mode != state.diskMode) SetDiskMode(state, saved.mode);
}

void LifeDirector::Update(float dt) {
    StarLife& L = state.life;
    // выбрали другую сцену - уступаем
    if (active && (state.bodyPresetRequest >= 0 || state.teleportRequest >= 0 || state.tessBlend > 0.01f)) L.on = false;
    if (!L.on) { if (active) { state.bodies.clear(); Leave(); } return; }
    if (!active) Enter();
    if (mass != L.mass || metal != L.metal || rot != L.rot) {
        // другая звезда - та же стадия жизни
        mass = L.mass; metal = L.metal; rot = L.rot;
        evo.Set(mass, metal, rot);
    }
    Advance(dt);
    clock += dt;
    const life::Sample a = evo.At(L.phase);
    L.finalHole = evo.Final().type == life::RemnantType::BlackHole;
    const bool gone = a.stage == life::Stage::Remnant || (a.stage == life::Stage::Supernova && a.u > 0.10f);
    if (gone && evo.Final().type != life::RemnantType::WhiteDwarf) PutRemnant(a.stage == life::Stage::Remnant ? 1.0f : a.u);
    else PutStar(a);
    Shell(a);
    Camera(dt);
}

void LifeDirector::Advance(float dt) {
    StarLife& L = state.life;
    if (L.toFinale) { L.toFinale = false; L.phase = std::fmax(evo.FinalePhase() - 0.012f, 0.0f); L.play = true; }
    if (!L.play) return;
    const life::Sample a = evo.At(L.phase);
    // спокойные стадии идут быстро, перед взрывом и во время него время тянется
    float rate = 0.022f;
    if (a.stage == life::Stage::Supernova) rate = a.u < 0.12f ? 0.0085f : 0.012f;
    else if (a.stage == life::Stage::PlanetaryNebula) rate = 0.009f;
    else if (a.stage == life::Stage::HeFlash) rate = 0.006f;
    else if (a.stage == life::Stage::Remnant) rate = 0.010f;
    L.phase += dt * rate * L.speed;
    if (L.phase >= 1.0f) { L.phase = 1.0f; L.play = false; }
}

void LifeDirector::PutStar(const life::Sample& a) {
    if (hole) { hole = false; state.bhSize = saved.size; }
    state.bhOn = false;
    if (state.bodies.size() != 1) { state.bodies.assign(1, bodies::Make(bodies::Star)); }
    Body& b = state.bodies[0];
    const bool wd = a.stage == life::Stage::Remnant || (a.stage == life::Stage::PlanetaryNebula && a.R < 0.12f);
    b.type = wd ? bodies::WhiteDwarf : bodies::Star;
    for (int k = 0; k < 3; k++) { b.pos[k] = 0; b.vel[k] = 0; }
    b.mass = 0.02f;
    // пульсации: у мирид период около года, здесь - несколько секунд, рост быстрее спада
    float w = std::sin(clock * 1.15f + 0.45f * std::sin(clock * 1.15f)), p = a.pulse * w;
    b.radius = ShowR(a.R) * (1.0f + p);
    b.temp = std::fmin(a.T * (1.0f - 0.45f * p), 60000.0f);
    b.bright = 1.0f;
    b.corona = a.stage == life::Stage::Protostar ? 0.15f : 0.35f + 0.25f * std::fmin(a.L * 1e-5f, 1.0f);
    b.period = wd ? 20.0f : 60.0f / (0.6f + 6.0f * state.life.rot);
    if (a.stage == life::Stage::Supernova) {
        // последние часы: ядро дожигает кремний, звезду лихорадит всё чаще, потом она проседает
        float u = a.u / 0.10f, f = std::pow(std::fmax(std::sin(u * u * 38.0f), 0.0f), 4.0f);
        b.radius *= (1.0f + 0.05f * f * u) * (u > 0.86f ? 1.0f - 0.55f * (u - 0.86f) / 0.14f : 1.0f);
        b.temp = std::fmin(b.temp * (1.0f + 0.5f * f * u + 1.6f * u * u * u), 60000.0f);
        b.bright = 1.0f + 0.8f * f * u + 1.2f * u * u * u;
    }
    std::snprintf(b.name, sizeof(b.name), "%s", wd ? u8"Белый карлик" : u8"Звезда");
    starR = b.radius;
    state.life.bodyR = starR;
}

void LifeDirector::PutRemnant(float u) {
    const life::RemnantState& r = evo.Final();
    if (r.type == life::RemnantType::NeutronStar) {
        state.bhOn = false; hole = false;
        const int type = state.life.rot > 0.75f ? bodies::Magnetar : bodies::Pulsar;     // быстрое ядро накручивает магнитное поле
        if (state.bodies.size() != 1 || state.bodies[0].type != type) {
            Body b = bodies::Make(type);
            b.axisTilt = 32.0f; b.magTilt = 48.0f; b.period = 1.1f - 0.6f * state.life.rot;
            state.bodies.assign(1, b);
        }
        Body& b = state.bodies[0];
        float on = std::fmin(std::fmax((u - 0.35f) / 0.4f, 0.0f), 1.0f);        // сперва всё закрыто обломками
        b.beamLen = 2.0f + 26.0f * on; b.nebula = 0.7f * on; b.magneto = 0.5f * on; b.radius = 0.08f + 0.42f * on;
        state.life.bodyR = b.radius;
        return;
    }
    if (!hole) { hole = true; state.meal = 0.0f; state.diskLevel = state.jetLevel = 0.0f; state.brightmut = 0.42f; state.jetBrightmut = 0.7f; state.bodies.clear(); state.bodySel = -1; state.followBody = -1; }
    state.bhOn = true;
    state.bhSize = 0.75f * std::cbrt(r.mass / 5.0f);
    state.outerRadiusRs = 16.0f;
    // спящая: ни диска, ни струй, видно только искажённое небо и тонкое кольцо света
    state.diskOn = state.life.awake && u > 0.5f;
    state.life.bodyR = 2.0f * state.bhSize;
}

void LifeDirector::Shell(const life::Sample& a) {
    StarLife& L = state.life;
    const life::RemnantState& r = evo.Final();
    float kind = 0, R = 0, br = 0, age = 0;
    const float f = evo.FinalePhase();
    if (a.stage == life::Stage::Protostar) {
        kind = 3; age = a.u; R = 24.0f; br = 1.0f - std::pow(age, 3.0f);
    } else if (a.stage == life::Stage::WolfRayet || (a.stage == life::Stage::Supergiant && a.T > 7500.0f)) {
        // горячий сверхгигант сдувает сам себя; у Вольфа - Райе ветер плотнее и вокруг сгребённая оболочка
        kind = 4; R = std::fmax(15.0f, 3.4f * L.bodyR); age = a.stage == life::Stage::WolfRayet ? 1.0f : 0.35f;
        br = a.stage == life::Stage::WolfRayet ? std::fmin(0.4f + 3.0f * a.u, 1.0f) : 0.8f * std::fmin(3.0f * a.u, 1.0f);
    } else if (a.R > 15.0f && a.T < 5200.0f && a.phase <= f) {
        // раздутая холодная звезда: рыхлая атмосфера и выброс пыли
        kind = 5; R = 2.0f * L.bodyR; br = std::fmin((a.R - 15.0f) / 40.0f, 1.0f);
    } else if (r.type == life::RemnantType::WhiteDwarf && evo.Mass() >= 0.5f && a.phase > f) {
        // планетарная туманность: чем больше сброшено, тем она крупнее и гуще
        kind = 1; age = (a.phase - f) / (1.0f - f);
        float g = std::cbrt(r.ejecta / 0.5f);
        R = 2.0f + 15.0f * g * (1.0f - std::exp(-3.2f * age));
        br = std::fmin(age / 0.07f, 1.0f) * std::pow(1.0f - std::fmin(age / 0.95f, 1.0f), 1.3f) * (0.8f + 0.2f * g);
    } else if (r.type != life::RemnantType::WhiteDwarf && a.phase > f) {
        // сверхновая. Взрыв - на десятой доле стадии коллапса
        const float t0 = f + 0.10f * (0.82f - f);
        if (a.phase > t0) {
            kind = 2; age = (a.phase - t0) / (1.0f - t0);
            float g = std::pow(r.ejecta / 10.0f, 0.22f);
            R = 1.5f + 27.0f * g * (1.0f - std::exp(-6.0f * age)) + 9.0f * age;
            br = std::pow(1.0f - std::fmin(age, 1.0f), 1.1f) * (r.fizzled ? 0.35f : 1.0f);
        }
    }
    L.shellA[0] = L.shellA[1] = L.shellA[2] = 0.0f; L.shellA[3] = R;
    L.shellB[0] = kind; L.shellB[1] = br; L.shellB[2] = age; L.shellB[3] = 3.0f + std::fmod(evo.Mass() * 7.31f, 50.0f);
    // планетарную ставим почти торцом: видно и кольцо, и голубую середину
    const float ax[3] = {kind == 1 ? 0.45f : (kind == 3 ? 0.40f : 0.30f), kind == 1 ? 0.38f : 0.88f, kind == 1 ? 0.81f : (kind == 3 ? 0.10f : 0.42f)};      // диск протозвезды - почти ребром
    // ось оболочки - ось вращения звезды; вытянутость растёт с вращением
    const float n = 1.0f / std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    for (int k = 0; k < 3; k++) L.shellC[k] = ax[k] * n; L.shellC[3] = std::fmin(0.12f + 0.6f * L.rot, 0.6f);
}

void LifeDirector::Camera(float dt) {
    StarLife& L = state.life;
    const float sh = L.shellB[0] > 0.0f && L.shellB[0] < 2.5f ? std::fmin(L.shellB[1] * 3.0f, 1.0f) : (L.shellB[0] > 3.5f ? 0.80f : (L.shellB[0] > 2.5f ? 0.8f : 0.0f));
    float want = std::fmax(hole ? 17.0f * state.bhSize : (state.bodies.size() && state.bodies[0].type >= bodies::Pulsar ? 26.0f : 3.2f * L.bodyR + 6.5f), 2.45f * L.shellA[3] * sh);
    if (L.place) {
        L.place = false; viewD = want;
        float p[3] = {0.28f * want, 0.24f * want, 0.93f * want}, t[3] = {0, 0, 0};
        cam.Place(p, t); cam.releaseFrames = 3;
        return;
    }
    if (!L.camera) { viewD = want; return; }
    float k = 1.0f - std::exp(-dt * 1.3f), next = viewD + (want - viewD) * k;
    if (std::fabs(next / viewD - 1.0f) < 4e-4f) return;
    // отъезжаем по своему же лучу: ракурс, который выбрал зритель, остаётся
    float q = next / viewD, p[3], t[3];
    viewD = next;
    for (int i = 0; i < 3; i++) { p[i] = state.camPos[i] * q; t[i] = p[i] + 10.0f * state.camFwd[i]; }
    cam.Place(p, t); cam.releaseFrames = 2;
}
