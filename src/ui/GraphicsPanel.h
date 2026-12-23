#pragma once
#include "Panel.h"

// Вкладка «Графика»: качество, небо, сетки, эффекты кадра.
class GraphicsPanel : public Panel {
public:
    void Draw(SimulationState& state) override;
};
