#pragma once
#include <string>
#include <vector>

// --views FILE: несколько кадров за один запуск. Строка: файл px py pz lx ly lz fov [ключ=значение ...]
struct ShotView { std::string out; float p[3], l[3], fov; std::vector<std::string> sets; };

// Всё, что задаётся из командной строки помимо состояния сцены: что снимать и откуда смотреть.
struct ShotOptions {
    std::string shotPath;            // --shot: отрендерить N кадров в скрытом окне и сохранить последний
    int shotFrames = 40;
    bool shotCam = false;
    float shotPos[3] = {-2.0f, 3.0f, 26.0f};
    float shotTarget[3] = {0.0f, 0.0f, 0.0f};
    float startTime = 0.0f;
    bool autoqTest = false;
    bool asyncVariants = false;      // проверка: собирать вариант шейдера в фоне, как в обычном запуске
    bool panelArg = false;
    int quietMs = 0;                 // --quiet N: пауза между кадрами, чтобы съёмка не мешала другим программам

    int ringBody = -1;               // к чьим кольцам лететь (--set ringview=N); -1 - выбранное тело или первое с кольцами
    int lookAt = -1;                 // вид с тела bodyview на другое тело (со стороны, обращённой к нему)
    float viewPhase = -1.0f, viewDist = 0.0f, viewUp = 0.25f, viewAim = 0.0f;   // вид на тело: угол от направления на звезду, расстояние в радиусах
    int enterAtFrame = 0;
    int holdKeyFrom = 0;             // тест: с этого кадра держим W (проверка стен за сингулярностью)

    float seqFps = 30.0f;            // --fps: шаг времени между кадрами серии
    std::string seqDir;              // --seq: записать кадры подряд (для роликов)
    int seqAccum = 1;                // --accum: сколько проходов усреднять в одном кадре серии
    int seqWarm = 20;
    int SeqPass(int frame) const { return !seqDir.empty() && frame >= seqWarm ? (frame - seqWarm) % seqAccum : 0; }
    int SeqIndex(int frame) const { return frame >= seqWarm ? (frame - seqWarm) / seqAccum : 0; }
    // --gallery DIR: снимки всех планет случайных систем подряд за один запуск
    // (шейдер компилируется один раз); --gn - сколько систем, --gseed - первое семя
    std::string galleryDir;
    int galleryN = 4, gallerySeed = 0;
    std::vector<ShotView> views;
    int viewHold = 16;

    bool Live() const { return shotPath.empty(); }     // обычный запуск, не съёмка
};
