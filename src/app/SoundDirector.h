#pragma once
#include "State.h"
#include "GwAudio.h"

// Что слышно: гравитационная волна и гул внешнего мира, смещённый для наблюдателя.
class SoundDirector {
public:
    void Start();
    void Update(SimulationState& state);
private:
    GwAudio audio;
};
