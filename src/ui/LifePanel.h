#pragma once
#include "Panel.h"

// Раздел «Жизнь звезды»: масса, возраст, остаток, диаграмма Герцшпрунга - Рассела.
class LifePanel : public Panel {
public:
    void Draw(SimulationState& s) override;
    void Scale(SimulationState& s);      // линейка размеров поверх кадра
private:
    void Diagram(SimulationState& s);
};
