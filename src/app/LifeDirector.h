#pragma once
#include "State.h"
#include "CameraRig.h"
#include "StarEvolution.h"

// Сцена «Жизнь звезды»: по массе и доле жизни ставит в сцену нужное тело или дыру,
// растит оболочку (туманность или сверхновую) и отводит камеру, когда всё это раздувается.
class LifeDirector {
public:
    LifeDirector(SimulationState& s, CameraRig& c) : state(s), cam(c) {}
    void Update(float dt);
private:
    void Enter();
    void Leave();
    void Advance(float dt);
    void PutStar(const life::Sample& a);
    void PutRemnant(float u);
    void Shell(const life::Sample& a);
    void Camera(float dt);

    SimulationState& state;
    CameraRig& cam;
    life::StarEvolution evo{1.0f, 1.0f, 0.05f};
    float mass = -1, metal = -1, rot = -1;
    bool active = false, hole = false;
    float starR = 1.5f, viewD = 0.0f, clock = 0.0f;
    // что было в сцене до нас
    struct { bool bhOn, diskOn; float bright, jet, dark, outer, size; int mode; } saved{};
};
