#pragma once
// Цвет чёрного тела в линейном sRGB: закон Планка через кривые глаза CIE 1931
// (подгонка Wyman, Sloan, Shirley 2013). Таблица по логарифму температуры, 800..200000 К.
#include <cmath>

class SpectralLUT {
public:
    // rgb нормирован: большая составляющая 1
    static void Color(float T, float rgb[3]) {
        static const SpectralLUT lut;
        float x = std::log(std::fmin(std::fmax(T, 800.0f), 200000.0f) / 800.0f) / std::log(250.0f) * (N - 1);
        int i = (int)x; if (i > N - 2) i = N - 2; x -= i;
        for (int k = 0; k < 3; k++) rgb[k] = lut.t[i][k] + (lut.t[i + 1][k] - lut.t[i][k]) * x;
    }
private:
    static const int N = 96;
    float t[N][3];
    SpectralLUT() {
        auto g = [](double l, double m, double a, double b) { double q = (l - m) * (l < m ? a : b); return std::exp(-0.5 * q * q); };
        for (int i = 0; i < N; i++) {
            double T = 800.0 * std::pow(250.0, i / (N - 1.0)), X = 0, Y = 0, Z = 0;
            for (double l = 385; l < 760; l += 5) {
                double B = 1.0 / (std::pow(l * 1e-3, 5) * (std::exp(std::fmin(1.4387769e7 / (l * T), 600.0)) - 1.0));
                X += B * (1.056 * g(l, 599.8, 0.0264, 0.0323) + 0.362 * g(l, 442.0, 0.0624, 0.0374) - 0.065 * g(l, 501.1, 0.0490, 0.0382));
                Y += B * (0.821 * g(l, 568.8, 0.0213, 0.0247) + 0.286 * g(l, 530.9, 0.0613, 0.0322));
                Z += B * (1.217 * g(l, 437.0, 0.0845, 0.0278) + 0.681 * g(l, 459.0, 0.0385, 0.0725));
            }
            double c[3] = {3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0557 * X - 0.2040 * Y + 1.0570 * Z};
            double mx = std::fmax(c[0], std::fmax(c[1], c[2]));
            for (int k = 0; k < 3; k++) t[i][k] = (float)std::fmax(c[k] / mx, 0.0);
        }
    }
};
