#pragma once
#include "Panel.h"

// Вкладка «Дыра»: диск и джеты, двойная, звезда рядом, что за сингулярностью.
class HolePanel : public Panel {
public:
    void Draw(SimulationState& state) override;
};
