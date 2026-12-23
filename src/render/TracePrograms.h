#pragma once
#include <glad/glad.h>
#include <map>
#include <string>
#include "Shader.h"
#include "State.h"

// Главный шейдер умеет всё сразу: двойные, звёзды, тела, волны, лист кривизны. Когда в сцене
// одна дыра, это лишний код: он занимает регистры, и видеокарта считает кадр заметно дольше.
// Здесь под такую сцену собирается свой вариант, где ненужное выключено при сборке, а картинка
// та же. Сборка идёт в фоне, до её конца работает общий шейдер.
class TracePrograms {
public:
    void Load(const std::string& code);
    GLuint Pick(const SimulationState& state);
    // съёмка: сразу дождаться своего варианта и написать об этом в журнал
    void Shooting(bool waitVariant) { wait = waitVariant; log = true; }
private:
    GLuint Common();
    static std::string Defines(const SimulationState& state);   // пусто - нужен общий шейдер
    struct Variant { PendingProgram job; GLuint prog = 0; bool done = false; };
    std::string source;
    GLuint common = 0;
    std::map<std::string, Variant> variants;
    bool wait = false, log = false;
};
