#include "SoundDirector.h"
#include <cmath>

void SoundDirector::Start() {
    if (!audio.LoadDrone("assets/sound/abyss_drone.wav")) audio.LoadDrone("../assets/sound/abyss_drone.wav");
    audio.Start();
}

void SoundDirector::Update(SimulationState& state) {
    if (state.gwSound && (state.gwAmp > 0.0f) && state.tessBlend < 0.5f) {
        // слышимая частота: частота волны (omega / 2pi в единицах времени) * множитель
        float f = state.gwOmega / 6.2831853f * state.gwPitch;
        float m = 0.5f * state.bhSize * (state.binary ? 1.0f + state.bh2Mass : 1.0f);
        float loud = std::fmin(state.gwAmp / (0.25f * m) * 2.5f, 1.0f);   // 1 - около слияния
        audio.Set(std::fmin(std::fmax(f, 20.0f), 4000.0f), state.gwVolume * loud);
    } else audio.Set(40.0f, 0.0f);
    {
        // Гул - внешний мир, каким ты его слышишь. Высота тона = во сколько раз
        // приходящий снаружи свет смещён для тебя:
        //  - на месте: dt/dτ (синее смещение для неподвижного у дыры);
        //  - в свободном падении: 1/(1 + sqrt(2M/r)) - свет, догоняющий сзади при
        //    радиальном падении с покоя на бесконечности; у горизонта ровно 1/2.
        float m = 0.5f * state.bhSize, r = std::fmax(std::fabs(state.readR), 1e-4f);
        float g;
        if (state.tessBlend > 0.5f) g = 0.5f;                  // за сингулярностью время стоит
        else if (state.ff.active || !state.readCanHover) g = 1.0f / (1.0f + std::sqrt(2.0f * m / r));
        else g = state.readDtdtau > 0.0f ? state.readDtdtau : 1.0f;
        g = std::fmin(std::fmax(g, 0.2f), 4.0f);
        state.droneShift = g;
        float closeK = std::exp(-r / (15.0f * m));               // у дыры громче
        const float base = 2.0f;                               // запись очень низкая - на октаву выше
        audio.SetDrone(base * g, state.droneSound ? state.droneVolume * (0.35f + 0.65f * closeK) : 0.0f);
    }
}
