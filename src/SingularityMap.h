#pragma once
// Окно «Карта сингулярности» (клавиша K).
// Слева - диаграмма Пенроуза-Картера для ЧД Керра: где сейчас камера
// (снаружи, между горизонтами, у кольца или уже в тессеракте).
// Справа - проекция 10-мерного куба: 1024 вершины, 5120 рёбер, поворот
// тот же, что у среза в шейдере. Подсвечена вершина клетки, где стоит камера.
#include "State.h"
#include "Tesseract.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>

namespace singmap {

enum Region { OUTSIDE, BETWEEN, INNER, TESSERACT };

inline Region CurrentRegion(const SimulationState& s, float& rOut, float& rPlus, float& rMinus) {
    float m = 0.5f * s.bhSize;
    float a = s.spin * m, q = s.q * m;
    float disc = m * m - a * a - q * q;
    rPlus = disc > 0.0f ? m + std::sqrt(disc) : 0.0f;
    rMinus = disc > 0.0f ? m - std::sqrt(disc) : 0.0f;
    // радиус Керра-Шильда для точки камеры (y - ось вращения)
    float x = s.camPos[0], y = s.camPos[1], z = s.camPos[2];
    float b = x * x + y * y + z * z - a * a;
    float r2 = 0.5f * (b + std::sqrt(b * b + 4.0f * a * a * y * y));
    rOut = std::sqrt(r2 > 0.0f ? r2 : 0.0f);
    if (s.tessBlend > 0.5f) return TESSERACT;
    if (rOut > rPlus) return OUTSIDE;
    if (rOut > rMinus) return BETWEEN;
    return INNER;
}

inline void Diamond(ImDrawList* dl, ImVec2 c, float h, ImU32 fill, ImU32 line) {
    ImVec2 p[4] = {{c.x, c.y - h}, {c.x + h, c.y}, {c.x, c.y + h}, {c.x - h, c.y}};
    if (fill) dl->AddQuadFilled(p[0], p[1], p[2], p[3], fill);
    dl->AddQuad(p[0], p[1], p[2], p[3], line, 1.2f);
}

inline void Wavy(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
    // сингулярность рисуем зубчатой линией, как принято на таких диаграммах
    const int n = 14;
    ImVec2 prev = a;
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n;
        float off = (i % 2 ? 4.0f : -4.0f);
        ImVec2 p(a.x + (b.x - a.x) * t + off, a.y + (b.y - a.y) * t);
        if (i == n) p = b;
        dl->AddLine(prev, p, col, 1.5f);
        prev = p;
    }
}

inline void DrawPenrose(ImDrawList* dl, ImVec2 o, float W, float H, Region reg, float time) {
    float h = std::fmin(W / 6.4f, H / 5.2f);    // полудиагональ ромба
    float cx = o.x + W * 0.5f, base = o.y + H - h * 0.6f;
    auto at = [&](float gx, float gy) { return ImVec2(cx + gx * h, base - gy * h); };

    ImU32 line = IM_COL32(150, 140, 125, 200);
    ImU32 dim = IM_COL32(40, 36, 32, 160);
    ImU32 hot = IM_COL32(205, 150, 80, 110);
    auto fill = [&](Region r) { return r == reg ? hot : dim; };

    Diamond(dl, at(1, 1), h, fill(OUTSIDE), line);        // I: наша вселенная
    Diamond(dl, at(-1, 1), h, dim, line);                 // I': вселенная с другой стороны
    Diamond(dl, at(0, 2), h, fill(BETWEEN), line);        // II: между горизонтами
    Diamond(dl, at(1, 3), h, fill(INNER), line);          // III: под внутренним горизонтом
    Diamond(dl, at(-1, 3), h, dim, line);
    Diamond(dl, at(0, 4), h, dim, line);                  // II': белая дыра в следующую вселенную

    ImU32 sing = IM_COL32(220, 90, 70, 230);
    Wavy(dl, at(2, 2), at(2, 4), sing);                   // кольцевая сингулярность r = 0
    Wavy(dl, at(-2, 2), at(-2, 4), sing);

    ImU32 txt = IM_COL32(200, 190, 175, 255);
    dl->AddText(ImVec2(at(1, 1).x - 6, at(1, 1).y - 7), txt, "I");
    dl->AddText(ImVec2(at(0, 2).x - 7, at(0, 2).y - 7), txt, "II");
    dl->AddText(ImVec2(at(1, 3).x - 10, at(1, 3).y - 7), txt, "III");
    dl->AddText(ImVec2(at(0, 4).x - 7, at(0, 4).y - 7), txt, "II'");
    dl->AddText(ImVec2(at(2, 4).x - 10, at(2, 4).y - 22), sing, "r=0");

    // тессеракт - за кольцом, на диаграмме его нет, рисуем рядом с сингулярностью
    ImVec2 tc = at(2.75f, 3.0f);
    float ts = h * 0.32f, rot = time * 0.4f;
    ImU32 tcol = reg == TESSERACT ? IM_COL32(235, 170, 90, 255) : IM_COL32(120, 110, 100, 200);
    ImVec2 v[8];
    for (int i = 0; i < 8; i++) {
        float x = (i & 1) ? 1.f : -1.f, y = (i & 2) ? 1.f : -1.f, z = (i & 4) ? 1.f : -1.f;
        float c = std::cos(rot), s = std::sin(rot);
        float rx = x * c - z * s, rz = x * s + z * c;
        float k = 1.0f / (2.6f - rz * 0.6f);
        v[i] = ImVec2(tc.x + rx * ts * k * 1.6f, tc.y + y * ts * k * 1.6f);
    }
    for (int i = 0; i < 8; i++)
        for (int b = 1; b < 8; b <<= 1)
            if (!(i & b)) dl->AddLine(v[i], v[i | b], tcol, 1.0f);

    // где мы: точка с ореолом
    ImVec2 me;
    switch (reg) {
        case OUTSIDE: me = at(1.35f, 1.0f); break;
        case BETWEEN: me = at(0.25f, 2.1f); break;
        case INNER: me = at(1.45f, 3.0f); break;
        default: me = tc; break;
    }
    float pulse = 0.5f + 0.5f * std::sin(time * 4.0f);
    dl->AddCircleFilled(me, 6.0f + 3.0f * pulse, IM_COL32(255, 200, 120, 50));
    dl->AddCircleFilled(me, 3.5f, IM_COL32(255, 230, 190, 255));
}

// ---------------------------------------------------------------------------
// Вкладка 10D
// ---------------------------------------------------------------------------

// Цвет оси: три «наших» - тёплые, семь лишних - холодные, но не кислотные.
inline ImU32 AxisColor(int i, int alpha) {
    static const unsigned char pal[10][3] = {
        {232, 164, 92}, {214, 128, 84}, {222, 190, 118},          // x y z среза
        {120, 160, 220}, {110, 190, 200}, {150, 140, 225}, {100, 200, 160},
        {190, 150, 210}, {130, 180, 240}, {170, 200, 150}};
    return IM_COL32(pal[i][0], pal[i][1], pal[i][2], alpha);
}

struct View10D {
    int mode = 0;          // 0 Петри, 1 как в срезе, 2 смесь
    float rot = 0.0f;      // поворот мышью
    float tilt = 0.0f;     // второй угол мышью: смешивает проекцию с соседней
    int hoverAxis = -1;
    bool showAll = true;
    // след камеры: последние вершины куба, через которые она прошла
    int trail[48] = {};
    int trailLen = 0;
    int lastCell[10] = {};
    bool hasLast = false;
};
inline View10D& V() { static View10D v; return v; }

inline void AxisBasis(const SimulationState& s, int n, float bx[10], float by[10]) {
    View10D& v = V();
    float spin = s.tessTime * 0.03f * s.tessTwist + v.rot;
    for (int i = 0; i < n; i++) {
        // Петри: оси равномерно по полукругу, куб выглядит правильным 2n-угольником
        float a = 3.14159265f * i / n + spin;
        float px = std::cos(a), py = std::sin(a);
        // вторая проекция, сдвинутая на полшага: при наклоне куб «поворачивается» в 10D
        float a2 = 3.14159265f * (i + 0.5f) / n * 3.0f + spin;
        px = px * std::cos(v.tilt) + std::cos(a2) * std::sin(v.tilt) * 0.6f;
        py = py * std::cos(v.tilt) + std::sin(a2) * std::sin(v.tilt) * 0.6f;
        // как в срезе: длина проекции оси - насколько ось лежит в нашем пространстве
        float sx = s.tessU[i][0] + 0.55f * s.tessU[i][2], sy = s.tessU[i][1] - 0.35f * s.tessU[i][2];
        float m = v.mode == 0 ? 0.0f : (v.mode == 1 ? 1.0f : 0.5f);
        bx[i] = px * (1.0f - m) + sx * m * 1.6f;
        by[i] = py * (1.0f - m) + sy * m * 1.6f;
    }
}

inline void UpdateTrail(const SimulationState& s) {
    View10D& v = V();
    int cell[10]; tess::CellOf(s, s.camPos, cell);
    bool changed = !v.hasLast;
    for (int i = 0; i < 10 && !changed; i++) changed = cell[i] != v.lastCell[i];
    if (!changed) return;
    for (int i = 0; i < 10; i++) v.lastCell[i] = cell[i];
    v.hasLast = true;
    int vert = 0;
    for (int i = 0; i < 10; i++) if (cell[i] & 1) vert |= (1 << i);
    if (v.trailLen < 48) v.trail[v.trailLen++] = vert;
    else { for (int i = 1; i < 48; i++) v.trail[i - 1] = v.trail[i]; v.trail[47] = vert; }
}

inline void DrawHypercube(ImDrawList* dl, ImVec2 o, float W, float H, const SimulationState& s) {
    View10D& v = V();
    int n = s.tessDims < 3 ? 3 : (s.tessDims > 10 ? 10 : s.tessDims);
    ImVec2 c(o.x + W * 0.5f, o.y + H * 0.5f);
    float bx[10], by[10];
    AxisBasis(s, n, bx, by);
    // масштаб по самой дальней вершине, а не по сумме осей (та сильно завышена)
    float ext = 0.1f;
    for (int vert = 0; vert < (1 << n); vert++) {
        float x = 0, y = 0;
        for (int i = 0; i < n; i++) { float t = (vert >> i & 1) ? 0.5f : -0.5f; x += t * bx[i]; y += t * by[i]; }
        ext = std::fmax(ext, std::sqrt(x * x + y * y));
    }
    float scale = std::fmin(W, H) * 0.44f / ext;

    int cell[10]; tess::CellOf(s, s.camPos, cell);
    int here = 0;
    for (int i = 0; i < n; i++) if (cell[i] & 1) here |= (1 << i);

    auto P = [&](int vert) {
        float x = 0, y = 0;
        for (int i = 0; i < n; i++) { float t = (vert >> i & 1) ? 0.5f : -0.5f; x += t * bx[i]; y += t * by[i]; }
        return ImVec2(c.x + x * scale, c.y + y * scale);
    };

    // все рёбра, цвет - по оси, вдоль которой идёт ребро
    int count = 1 << n;
    int baseAlpha = n >= 9 ? 16 : (n >= 7 ? 26 : 50);
    if (v.showAll) {
        for (int vert = 0; vert < count; vert++) {
            ImVec2 a = P(vert);
            for (int i = 0; i < n; i++) {
                if (vert >> i & 1) continue;
                int al = (v.hoverAxis < 0) ? baseAlpha : (i == v.hoverAxis ? 90 : baseAlpha / 3);
                dl->AddLine(a, P(vert | (1 << i)), AxisColor(i, al), 1.0f);
            }
        }
    }
    // вершины - точками, чтобы было видно 2^n углов
    if (n <= 8) for (int vert = 0; vert < count; vert++) dl->AddCircleFilled(P(vert), 1.2f, IM_COL32(220, 210, 190, 70));

    // след камеры по клеткам
    for (int i = 1; i < v.trailLen; i++) {
        int al = 40 + 180 * i / v.trailLen;
        dl->AddLine(P(v.trail[i - 1] & (count - 1)), P(v.trail[i] & (count - 1)), IM_COL32(255, 225, 180, al), 1.8f);
    }

    // рёбра из клетки камеры: все n направлений, по которым можно уйти
    ImVec2 me = P(here);
    for (int i = 0; i < n; i++) {
        float w = (v.hoverAxis == i) ? 3.0f : 1.8f;
        dl->AddLine(me, P(here ^ (1 << i)), AxisColor(i, 235), w);
    }
    float pulse = 0.5f + 0.5f * std::sin((float)ImGui::GetTime() * 4.0f);
    dl->AddCircleFilled(me, 6.0f + 3.0f * pulse, IM_COL32(255, 210, 150, 45));
    dl->AddCircleFilled(me, 4.0f, IM_COL32(255, 235, 200, 255));

    // подписи осей у концов их рёбер из нашей вершины
    for (int i = 0; i < n; i++) {
        ImVec2 e = P(here ^ (1 << i));
        ImVec2 d(e.x - me.x, e.y - me.y);
        float l = std::sqrt(d.x * d.x + d.y * d.y) + 1e-3f;
        char t[4]; std::snprintf(t, sizeof(t), "%d", i + 1);
        dl->AddText(ImVec2(e.x + d.x / l * 7.0f - 3.0f, e.y + d.y / l * 7.0f - 7.0f), AxisColor(i, 255), t);
    }
}

inline void AxisTable(const SimulationState& s) {
    View10D& v = V();
    int n = s.tessDims < 3 ? 3 : (s.tessDims > 10 ? 10 : s.tessDims);
    int cell[10]; tess::CellOf(s, s.camPos, cell);
    v.hoverAxis = -1;
    ImGui::TextDisabled(u8"ось   в срезе       координата");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < n; i++) {
        float u = std::sqrt(s.tessU[i][0] * s.tessU[i][0] + s.tessU[i][1] * s.tessU[i][1] + s.tessU[i][2] * s.tessU[i][2]);
        float x = s.tessU[i][0] * s.camPos[0] + s.tessU[i][1] * s.camPos[1] + s.tessU[i][2] * s.camPos[2] + s.tessO[i];
        float fr = x - std::floor(x);

        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float rowH = ImGui::GetTextLineHeight() + 4.0f;
        float rowW = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("row", ImVec2(rowW, rowH));
        if (ImGui::IsItemHovered()) v.hoverAxis = i;
        ImGui::PopID();

        if (v.hoverAxis == i) dl->AddRectFilled(p, ImVec2(p.x + rowW, p.y + rowH), IM_COL32(255, 255, 255, 14), 3.0f);
        dl->AddRectFilled(ImVec2(p.x + 2, p.y + 4), ImVec2(p.x + 12, p.y + rowH - 4), AxisColor(i, 255), 2.0f);
        char t[8]; std::snprintf(t, sizeof(t), "%d", i + 1);
        dl->AddText(ImVec2(p.x + 18, p.y + 2), IM_COL32(200, 190, 175, 255), t);
        // насколько ось лежит в нашем трёхмерном срезе (1 - целиком, 0 - перпендикулярна)
        float bx0 = p.x + 40, bw = 70;
        dl->AddRectFilled(ImVec2(bx0, p.y + 6), ImVec2(bx0 + bw, p.y + rowH - 6), IM_COL32(40, 36, 32, 255), 2.0f);
        dl->AddRectFilled(ImVec2(bx0, p.y + 6), ImVec2(bx0 + bw * std::fmin(u, 1.0f), p.y + rowH - 6), AxisColor(i, 200), 2.0f);
        // клетка и положение внутри неё
        char cs[32]; std::snprintf(cs, sizeof(cs), "%+d", cell[i]);
        dl->AddText(ImVec2(bx0 + bw + 10, p.y + 2), IM_COL32(200, 190, 175, 255), cs);
        float fx0 = bx0 + bw + 50, fw = std::fmax(rowW - (fx0 - p.x) - 6, 30.0f);
        dl->AddLine(ImVec2(fx0, p.y + rowH * 0.5f), ImVec2(fx0 + fw, p.y + rowH * 0.5f), IM_COL32(70, 64, 58, 255), 1.0f);
        dl->AddCircleFilled(ImVec2(fx0 + fw * fr, p.y + rowH * 0.5f), 3.5f, AxisColor(i, 255));
    }
    ImGui::Spacing();
    ImGui::TextDisabled(u8"полоса - доля оси в нашем 3D");
    ImGui::TextDisabled(u8"число - клетка, точка - где в ней");
}

inline void Window(SimulationState& s) {
    if (!s.showSingMap) return;
    UpdateTrail(s);
    ImGui::SetNextWindowSize(ImVec2(820, 520), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(u8"Карта сингулярности", &s.showSingMap)) { ImGui::End(); return; }

    float r, rp, rm;
    Region reg = CurrentRegion(s, r, rp, rm);
    const char* names[] = {u8"I - снаружи, до горизонта", u8"II - между горизонтами, назад пути нет",
                           u8"III - под внутренним горизонтом, рядом кольцо", u8"тессеракт - за кольцевой сингулярностью"};
    ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.45f, 1), "%s", names[reg]);

    if (ImGui::BeginTabBar("maptabs")) {
        if (ImGui::BeginTabItem(u8"Где я")) {
            if (reg != TESSERACT)
                ImGui::Text(u8"r = %.3f   r+ = %.3f   r- = %.3f   кольцо a = %.3f", r, rp, rm, s.spin * 0.5f * s.bhSize);
            else
                ImGui::Text(u8"измерений: %d   время внутри: %.1f с", s.tessDims, s.tessTime);
            ImVec2 avail = ImGui::GetContentRegionAvail();
            float h = std::fmax(avail.y - 26.0f, 140.0f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 o = ImGui::GetCursorScreenPos();
            dl->AddRectFilled(o, ImVec2(o.x + avail.x, o.y + h), IM_COL32(14, 12, 11, 255), 4.0f);
            DrawPenrose(dl, ImVec2(o.x + 6, o.y + 6), avail.x - 12, h - 12, reg, (float)ImGui::GetTime());
            dl->AddText(ImVec2(o.x + 8, o.y + 6), IM_COL32(140, 130, 120, 255), u8"диаграмма Пенроуза-Картера для дыры Керра");
            ImGui::Dummy(ImVec2(avail.x, h));
            if (reg != TESSERACT) ImGui::TextDisabled(u8"T - провалиться сразу, без полёта к центру");
            ImGui::EndTabItem();
        }
        // внутри тессеракта при первом открытии сразу показываем 10D
        static bool autoSelect = true;
        ImGuiTabItemFlags f10 = 0;
        if (reg == TESSERACT && autoSelect) { f10 = ImGuiTabItemFlags_SetSelected; autoSelect = false; }
        if (ImGui::BeginTabItem(u8"10D", nullptr, f10)) {
            View10D& v = V();
            ImGui::RadioButton(u8"Петри", &v.mode, 0); ImGui::SameLine();
            ImGui::RadioButton(u8"как в срезе", &v.mode, 1); ImGui::SameLine();
            ImGui::RadioButton(u8"смесь", &v.mode, 2); ImGui::SameLine();
            ImGui::Checkbox(u8"все рёбра", &v.showAll); ImGui::SameLine();
            if (ImGui::SmallButton(u8"сброс вида")) { v.rot = 0.0f; v.tilt = 0.0f; }
            ImGui::SameLine();
            if (ImGui::SmallButton(u8"стереть след")) v.trailLen = 0;

            ImVec2 avail = ImGui::GetContentRegionAvail();
            float tableW = 270.0f;
            float cw = std::fmax(avail.x - tableW - 10.0f, 200.0f), ch = std::fmax(avail.y - 4.0f, 200.0f);
            ImVec2 o = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(o, ImVec2(o.x + cw, o.y + ch), IM_COL32(14, 12, 11, 255), 4.0f);
            ImGui::InvisibleButton("cube", ImVec2(cw, ch));
            if (ImGui::IsItemActive()) {
                ImVec2 d = ImGui::GetIO().MouseDelta;
                v.rot += d.x * 0.006f;
                v.tilt = std::fmax(-1.5f, std::fmin(1.5f, v.tilt + d.y * 0.006f));
            }
            dl->PushClipRect(o, ImVec2(o.x + cw, o.y + ch), true);
            DrawHypercube(dl, ImVec2(o.x + 6, o.y + 6), cw - 12, ch - 12, s);
            char buf[96]; std::snprintf(buf, sizeof(buf), u8"%d-мерный куб: %d вершин, %d рёбер", s.tessDims, 1 << s.tessDims, s.tessDims << (s.tessDims - 1));
            dl->AddText(ImVec2(o.x + 8, o.y + 6), IM_COL32(140, 130, 120, 255), buf);
            dl->AddText(ImVec2(o.x + 8, o.y + ch - 20), IM_COL32(110, 102, 94, 255), u8"тяни мышью - поворот");
            dl->PopClipRect();

            ImGui::SameLine();
            ImGui::BeginChild("axes", ImVec2(tableW, ch), false);
            AxisTable(s);
            if (reg != TESSERACT) { ImGui::Spacing(); ImGui::TextDisabled(u8"(ты ещё снаружи - T, чтобы войти)"); }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace singmap
