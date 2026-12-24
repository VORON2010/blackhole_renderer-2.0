#pragma once
// Карта (M): маленький 3D-вид листа кривизны, как в gravity_sim - сетка, которую
// продавливает каждая масса, над ней дыры, звёзды и тела со следами орбит, камера
// и её обзор. Мышью: тянуть - повернуть, колесо - масштаб, двойной щелчок - снова
// вслед за камерой.
#include "Panel.h"
#include <imgui.h>
#include <vector>

class MapPanel : public Panel {
public:
    void Draw(SimulationState& s) override;

    // проекция сцены на карту
    struct Proj {
        ImVec2 c; float scale = 1, cy = 1, sy = 0, cp = 1, sp = 0, ext = 1;
        double o3[3] = {0, 0, 0};   // центр карты в координатах сцены
        ImVec2 P(const double* q, float* depth = nullptr) const;
        ImVec2 P(const float* q, float* depth = nullptr) const;
        ImVec2 P(float x, float y, float z, float* depth = nullptr) const;
        ImVec2 Pl(const float* p, float* depth = nullptr) const;   // в осях карты (уже без центра)
        // обратно: точка экрана -> точка плоскости y = Y (оси сцены); false - мимо плоскости
        bool Unproject(ImVec2 m, double Y, double out[3]) const;
    };

private:
    enum Kind { kHole, kBody, kCamera, kDonor, kTdeStar };
    struct Item { float depth; int kind, idx; };
    struct Dot { ImVec2 c; int idx; float r; };

    void HandleMouse();
    void HandlePlace();     // расстановка тел мышью
    void DrawPlace();
    void Layout();
    void DrawOrbits();
    void DrawSheet();
    float SheetY(float x, float z) const;
    void DrawLegend();
    static void HoleRadii(float m, float a, float& ph, float& isco);
    void DrawHole(int idx);
    void DrawBody(int idx);
    void DrawDonor();
    void DrawTde();
    void DrawCamera();
    void DrawEdgeArrow();
    void PickBody();
    void DrawCaptions();
    template <class T> void DropLine(const T* p);
    void Label(ImVec2 c, float rp, const char* name, bool force);

    // на время одного кадра
    SimulationState* s = nullptr;
    ImDrawList* dl = nullptr;
    ImVec2 o;
    float W = 560.0f, H = 390.0f;
    Proj pr;
    float ext = 1.0f, camR = 0.0f;
    bool real = false;
    int mapC = -1;
    std::vector<int> par;
    float edge = 0.0f, y0 = 0.0f, floorY = 0.0f, lift = 0.0f, yTop = 0.0f;   // lift - на сколько лист поднят к телам, чтобы влезал в окно
    float h1[3] = {0, 0, 0}, h2[3] = {0, 0, 0}, m1 = 0.5f, m2 = 0.0f, disk1 = 0.0f, disk2 = 0.0f;
    std::vector<Dot> dots;
    struct Mark { ImVec2 p; float r; };
    std::vector<Mark> marks;      // подписи радиусов на листе
    std::vector<ImVec4> labels;   // занятые подписями прямоугольники
    bool placing = false;          // кнопка зажата: точка поставлена, тянем скорость
    ImVec2 placeFrom;
    double placePos[3] = {0, 0, 0};
};
