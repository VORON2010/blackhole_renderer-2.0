#pragma once
#include "Panel.h"

// Раздел панели «Звёзды, планеты и пульсары»: готовые сцены, добавить тело, правка выбранного.
class BodiesPanel : public Panel {
public:
    void Draw(SimulationState& s) override;
};
