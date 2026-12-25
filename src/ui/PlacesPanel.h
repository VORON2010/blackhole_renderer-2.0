#pragma once
#include "Panel.h"

// Вкладка «Места»: к дыре, планете, туманности или галактике в одно нажатие.
class PlacesPanel : public Panel {
public:
    void Draw(SimulationState& state) override;
private:
    void Sky(SimulationState& state, const int* obj, int n);
    bool fly = false;      // лететь или сразу оказаться на месте
};
