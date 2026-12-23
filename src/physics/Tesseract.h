#pragma once
// Срез 10-мерной кубической решётки трёхмерным пространством.
//
// Берём трёхмерную плоскость внутри R^10 (три ортонормированных столбца длиной 10).
// Точка p нашего пространства переходит в x = U p + o, где строка U_i - это
// проекция i-й оси 10D на наше пространство. Грани решётки x_i = целое в срезе
// выглядят как семейства параллельных плоскостей с шагом 1/|U_i|, а их попарные
// пересечения - как балки. Первые три оси почти лежат в срезе и дают обычные
// кубические комнаты, остальные семь наклонены и медленно поворачиваются.
#include "State.h"
#include <cmath>

namespace tess {

inline void ComputeFrame(SimulationState& s) {
    const int N = 10;
    int dims = s.tessDims < 3 ? 3 : (s.tessDims > N ? N : s.tessDims);
    float t = 0.35f * s.tessTime * s.tessTwist;   // медленно: быстрый поворот гонит ближние нити полосами через кадр

    // Начальная матрица 10x3: единичная сверху, плавающие наклоны снизу.
    double M[N][3] = {};
    for (int i = 0; i < 3; i++) M[i][i] = 1.0;
    for (int j = 3; j < dims; j++) {
        for (int k = 0; k < 3; k++) {
            double w = 0.11 + 0.037 * j + 0.023 * k;            // свои частоты у каждой пары
            double ph = 1.7 * j + 2.3 * k;
            double amp = 0.17 + 0.09 * std::sin(0.05 * t + j);  // наклон то растёт, то спадает
            M[j][k] = amp * std::sin(w * t + ph);
        }
    }
    // Грам-Шмидт по столбцам: получаем честную трёхмерную плоскость в R^10.
    for (int k = 0; k < 3; k++) {
        for (int m = 0; m < k; m++) {
            double d = 0;
            for (int i = 0; i < N; i++) d += M[i][k] * M[i][m];
            for (int i = 0; i < N; i++) M[i][k] -= d * M[i][m];
        }
        double l = 0;
        for (int i = 0; i < N; i++) l += M[i][k] * M[i][k];
        l = std::sqrt(l > 1e-12 ? l : 1e-12);
        for (int i = 0; i < N; i++) M[i][k] /= l;
    }
    for (int i = 0; i < N; i++) {
        for (int k = 0; k < 3; k++) s.tessU[i][k] = (i < dims) ? (float)M[i][k] : 0.0f;
        // сдвиг среза по лишним измерениям: плоскость плывёт сквозь решётку
        s.tessO[i] = (i < 3) ? 0.0f : (float)std::fmod(0.5 + 0.031 * t * (1.0 + 0.17 * i), 1.0);
    }
}

// Номера клеток 10D-решётки, в которых сейчас находится камера.
inline void CellOf(const SimulationState& s, const float p[3], int out[10]) {
    for (int i = 0; i < 10; i++) {
        float x = s.tessU[i][0] * p[0] + s.tessU[i][1] * p[1] + s.tessU[i][2] * p[2] + s.tessO[i];
        out[i] = (int)std::floor(x);
    }
}

} // namespace tess
