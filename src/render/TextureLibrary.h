#pragma once
#include <glad/glad.h>

// Всё, что грузится с диска или считается один раз при запуске: карты планет, небо,
// объёмы туманностей, шум. Дальше только читается.
class TextureLibrary {
public:
    void Load();
    // снимок M87* (EHT 2019) для сравнения, 0 если файла нет
    GLuint Eht(int& w, int& h);

    GLuint skyTex = 0, cmbTex = 0;
    bool   skyLoaded = false;
    GLuint planetArr = 0;     // карты планет (assets/planets), слои - см. LoadPlanets
    GLuint earthArr = 0;      // Земля 4k: день с облаками и ночь
    GLuint moonArr = 0;       // карты спутников и карликовых планет (assets/planets/moons)
    GLuint reliefArr = 0;     // рельеф планет: наклоны и высота
    GLuint giantArr = 0;      // карты планет-гигантов (Хаббл, OPAL)
    GLuint sunMap = 0;        // карта Солнца по снимкам SDO
    GLuint galArr = 0;        // снимки галактик (Хаббл и др.) - для процедурного неба
    int    galLayers = 0;
    GLuint diskArr = 0;       // диски спиральных галактик по снимкам
    GLuint dsVol = 0;         // объёмы туманностей (tools/make_nebula_volumes.py)
    GLuint dsSurf = 0;        // расстояния до их тонких поверхностей, первые 9 туманностей
    int    dsVolN = 0, dsVolD = 1;
    GLuint noiseTex = 0;      // значения шума 128^3
    GLuint gnoiseTex = 0;     // градиентный шум 256^3

private:
    void LoadSky();
    void LoadPlanets();
    void BuildNoise();
    GLuint ehtTex = 0;
    int ehtW = 0, ehtH = 0;
    bool ehtTried = false;
};
