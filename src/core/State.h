#pragma once

#include <vector>
#include "Body.h"

struct Keyframe {
    float pos[3];
    float fwd[3];
    float right[3];
    float up[3];
    float pitch, yaw, roll;
    float spin, q, acc, bright, dark, redden, sat, color[3], radius, bhSize, rot, jetBright, jetLength, jetWidth;
    float time;
};

struct vec4 { float x,y,z,w; };

// окна, запросы из меню, вид кадра
struct WindowState {
    bool showSettings = true;
    bool resetRequest = false;       // Сцена -> Сбросить
    bool quitRequest = false;
    bool fullscreenRequest = false;
    float gpuTraceMs = 0.0f;         // время трассировки для строки состояния
    int placeClick = -1;        // нажать кнопку вкладки «Места» по счёту (--set place=)
    int openTab = -1;           // какую вкладку панели открыть при запуске (--set tab=)
    bool showMonitor = false;
    bool takeScreenshot = false;
    bool recording = false;
    char lastSavedVideo[256] = "";
    float videoSavedTimer = 0.0f;
    // Viewport
    int windowWidth = 1280;
    int windowHeight = 720;
    // область окна, где рисуется сцена (справа от панели, между меню и строкой состояния)
    int viewX = 0, viewY = 0, viewW = 1280, viewH = 720;
    vec4 mouse = {0.0f, 0.0f, -1.0f, -1.0f};
    // Recording features
    bool offlineRender = true; // при записи: полное разрешение и ровные 30 кадров
};

// разрешение, качество, эффекты кадра
struct RenderSettings {
    bool bakeAll = false;             // запекать все планеты сразу (снимки --shot)
    int fpsCap = 60;            // предел кадров: без него видеокарта всегда на 100% и гудит (0 - без предела)
    int fpsIdle = 20;           // пока камера стоит и кадр уже накоплен - реже
    bool turbo = false;         // МЕГА ТУРБО ОПТИМИЗОН: туманности плоские, шагов меньше, рендер мельче
    float reliefK = 1.7f;       // глубина кратеров и гор: 1 - почти как в жизни
    bool variants = true;       // свой облегчённый шейдер под сцену с одной дырой (TracePrograms.h)
    float chromAb = 0.0f;
    bool thermalMode = false;
    bool telescopeMode = false;
    int  viewMode = 0;          // чем смотрим: 0 глаз, 1 рентген, 2 дешёвая труба, 3 Sky-Watcher, 4 Хаббл (ViewModes.glsl)
    bool hubbleSho = false;     // узкополосная палитра Хаббла
    bool pixelateMode = false;
    float renderScale = 1.0f;
    bool  autoQuality = true;        // сам снижает разрешение рендера, чтобы держать FPS
    float targetFps = 30.0f;
    float autoScale = 1.0f;          // текущий масштаб от авто-качества
    int   resPreset = 0;             // 0 - авто (без лагов), иначе рендер фиксированной высоты
    int   resHeight = 1080;          // высота кадра рендера в пикселях для фиксированного режима
    float quality = 1.0f;
    int layerShow = 0;               // что показать: 0 кадр, 1 компактные источники, 2 объём и фон, 3 поверхности, 4 всё без свечения
    float stopBackground = 0.0f;
};

// небо, объекты в пространстве и перелёты к ним
struct SkySettings {
    bool showBackground = true;
    int skySeed = 0;            // номер процедурного неба: где какие туманности и галактики
    int skyObject = 0;          // выбранный объект неба (SkyObjects.h)
    bool skyVolumes = true;     // галактики и туманности - объёмные облака в пространстве (DeepSky.glsl)
    bool skyPhotos = false;     // мелкие далёкие галактики по снимкам (иначе по формулам)
    float teleportNear = 1.0f;    // доля обычного расстояния телепорта (меньше - ближе)
    float teleportOrbit = 0.0f;   // градусы: телепорт смотрит на объект сбоку (для тестовых видов)
    int flyRequest = -1;          // плавно долететь до объекта неба
    float flyT = -1.0f;           // ход перелёта 0..1, меньше нуля - не летим
    float flyHold = -1.0f;        // для проверки: остановить перелёт на этой доле пути
    float skyFade = 0.0f;         // в середине перелёта полоса Млечного Пути гаснет, и рисунок неба меняется незаметно
    int teleportRequest = -1;   // из панели: перенести камеру к объекту неба
    int skyMode = 4;            // 1 - небо NASA, 0 - процедурный фон, 2 - реликтовый, 3 - «Туманности», 4 - «Глубокий космос» (оба SkyBake.glsl)
    float skyExposure = 2.5f;
    float skyYaw = 0.0f;        // поворот неба вокруг вертикали, градусы
    bool nameShow = true;            // название туманности или галактики в углу кадра
    int skyPlaceHold = 0;            // кадров после телепорта: камера ещё не доехала, место не сбрасываем
    int skyPlace = 0;                // у какого объекта стоим: от места зависит рисунок Млечного Пути
};

// вид диска «Интерстеллар»: ползунки в панели дыры
struct FilmLook {
    float warm = 2.4f;      // тёплый оттенок полос и краёв (0 - белый диск)
    float haze = 0.15f;      // свечение вокруг дыры
    float thick = 1.0f;     // толщина
    float ragged = 1.25f;    // рваность краёв и клочья
    float inner = 1.0f;     // внутренний край: больше - шире тёмный зазор у кольца
    float outer = 0.16f;    // яркость внешних полос
    float sky = 0.15f;      // яркость звёзд и неба за диском
    float bloom = 0.3f;     // ореол от яркого диска
};

// главная дыра, её диск и джеты
struct DiskSettings {
    float diskColor[3] = {1.0f, 1.0f, 1.0f};
    float spin = 0.997f;
    float q = 0.0f;
    float accretionRate = 5e-4f;
    bool  diskOn = true, jetsOn = true;      // выключенный диск появится, если дыру накормить (Feeding.h)
    bool  feedRequest = false, diskSnap = true;
    float meal = 0.0f;                       // сколько газа ещё не съедено, в порциях
    float diskLevel = 1.0f, jetLevel = 1.0f; // насколько диск и струи сейчас разгорелись
    float brightmut = 1.0f;
    float darkmut = 0.5f;
    float reddening = 0.3f;
    float saturation = 0.5f;
    float jetBrightmut = 1.0f;
    float jetLength = 1.0f;
    float jetWidth = 1.0f;
    float outerRadiusRs = 20.0f;
    float diskThick = 1.0f;          // толщина тонкого диска и квазара
    int   jetMode = 0;               // 0 - первые джеты, ровные; 1 - с волокнами, у квазара
    FilmLook film;
    int   diskMode = 0;              // 0 - тонкий диск, 1 - квазар, 2 - «Интерстеллар»
    bool  quasarViewRequest = false; // отодвинуть камеру, чтобы диск квазара был виден целиком
    int   quasarSky = 1; bool quasarVol = true;
    float quasarSaved[8] = {-1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.3f, 0.0f};   // небо и джеты до входа в квазар
    float bhSize = 1.0f;
    float diskRotSpeed = 14.0f;
    double diskPhase = 0.0;          // набежавший поворот: ползунок скорости не дёргает узор
    bool  bhOn = true;           // есть ли в сцене чёрная дыра
    bool  dopplerColor = false;  // доплер цветом: к нам - синее, от нас - краснее
    float dopplerStrength = 0.8f;
};

// вторая дыра и слияние
struct BinarySettings {
    // Двойная система: вторая ЧД без вращения кружит в плоскости диска главной.
    bool  binary = false;
    float bh2Mass = 0.45f;     // масса в долях главной
    float bh2Dist = 26.0f;     // расстояние между дырами, Rs главной
    float orbitSpeed = 1.0f;   // множитель к кеплеровой скорости орбиты
    bool  bh2Disk = true;
    float bh2DiskOuter = 7.0f; // внешний край диска второй ЧД, Rs главной
    float bh2Phase = 0.6f;     // текущий угол орбиты, радианы (считается в Application)
    float bh2Spin = 0.6f;      // спин второй, a/M
    bool  inspiral = false;    // сближение из-за гравитационных волн
    float gwBoost = 30.0f;     // ускорение сближения (иначе слияние ждать годы)
    float bh2DistStart = 26.0f;
    bool  bh2Jets = true;      // джеты второй дыры
    float bh2Tint[3] = {1.35f, 0.82f, 0.52f}; // оттенок диска второй (меньше дыра - другой цвет)
    struct Merge { bool happened = false; float mass = 0, spin = 0, radiated = 0, timer = 0;
                   float ringOmega = 0, ringTau = 0, ringAmp = 0, ringT = 0; } merged;
    bool  binViewRequest = false;   // поставить камеру сбоку от пары
};

// звезда-донор (Star.h)
struct DonorStar {
    // Звезда-донор (Star.h): заполняет полость Роша, газ через L1 падает на диск.
    bool  starOn = false;
    float starDist = 58.0f;      // расстояние от дыры, Rs
    float starDist0 = 58.0f;     // откуда началось поглощение
    float starQ = 0.15f;         // масса звезды в долях массы дыры
    float starFill = 1.0f;       // насколько звезда заполняет полость (1 - газ течёт)
    float starTemp = 4700.0f;    // температура поверхности, К
    bool starRandomColor = true; // каждая брошенная звезда - своего цвета
    float starBright = 1.0f;
    float starOrbitSpeed = 1.0f;
    float starPhase = 2.3f;      // угол орбиты
    float starTime = 0.0f;       // время звезды, ед. M
    float starLife = 1.0f;       // сколько вещества звезды осталось
    bool  starConsume = false;   // поглощение: орбита сжимается, звезда перетекает в диск
    float starConsumeSpeed = 1.0f;
    bool  starViewRequest = false;
    bool  staticEatRequest = false;
    bool  starStatic = false;        // поглощение без сжатия орбиты  // статичное поедание: звезда у дыры постоянно отдаёт газ
    float spiralLeft = 0.0f;     // сколько газа ещё наматывается на диск (после звезды докручивается)
    float feed = 0.0f;           // сколько уже съедено: диск понемногу разгорается
};

// разрыв звезды дырой (Tde.h)
struct DisruptionSettings {
    int tdeCount = 0;
    // Разрыв звезды дырой (Tde.h)
    bool  tdeOn = false;
    bool  tdeRequest = false;    // начать заново
    float tdeSkip = 0.0f;        // для тестов: сразу промотать столько ед. времени
    float tdeSpeed = 35.0f;
    int   tdeMode = 0;           // 0 - кино (долгий разрыв, время у события тянется), 1 - реализм      // ед. M в секунду
    float tdeStarR = 3.0f;       // радиус звезды, Rs
    float tdeTidalR = 15.0f;     // приливный радиус, Rs
    float tdeBeta = 1.3f;        // во сколько раз перицентр глубже приливного радиуса
    float tdeStartR = 90.0f;
    float tdeIncl = 22.0f;       // наклон орбиты к диску, градусы
    float tdeOmega = 40.0f;      // поворот орбиты вокруг оси
    float tdeCirc = 1.0f;        // как быстро газ закручивается в кольцо
    bool  tdeViewRequest = false;
    bool  tdeFollow = true;      // камера сама следит за событием
};

// сетки кривизны и карта (M)
struct GridSettings {
    bool showMap = false;
    // гравитационные волны: видимость на небе и звук
    int   gridMode = 0;          // сетка: 0 нет, 1 небесная сфера, 2 лист кривизны, 3 поверхности Керра
    float sheetY = -7.0f;        // лист кривизны: высота ровной части, Rs
    float sheetDepth = 2.5f;     // во сколько раз углубить прогиб (по Фламму)
    float sheetStep = 1.5f;      // шаг клеток, Rs
    float sheetBright = 1.0f;
    // карта (M): 3D-вид листа кривизны
    float mapYaw = 0.6f, mapPitch = 0.55f, mapZoom = 1.0f;
    int   mapCenter = -1;        // в реальном масштабе: вокруг какого тела карта (-1 - главная звезда)
    bool  mapFollow = true;      // карта поворачивается вслед за камерой
};

// звёзды и планеты сцены (Bodies.h)
struct BodiesState {
    bool bodyLens = false;           // линзирование неба нейтронными звёздами (у дыры включено всегда)
    float atmGlow = 2.4f;            // во сколько раз атмосферы выше настоящих (1 - как в жизни)
    int   sceneViewRequest = 0;      // 1 - встать в кольцо планеты, 2 - в пояс астероидов
    bool  asteroidBelt = true;       // пояс астероидов в Солнечной системе
    float plasmaSpeed = 4.0f;        // скорость арок и короны звёзд
    // Тела: звёзды, пульсары и т.д. (Bodies.h)
    std::vector<Body> bodies;
    int   bodySel = -1;          // какое тело правим в панели
    bool  bodiesPause = false;
    float bodiesSpeed = 1.0f;    // множитель к времени орбит тел
    int   bodyPresetRequest = -1;
    int   bodyAddRequest = -1;   // добавить тело этого типа перед камерой
    int   bodyPresetView = -1;   // к какому телу подойти, когда сцена готова
    int   bodyViewRequest = -1;  // поставить камеру к телу
    // реальный масштаб: 1 единица = 1000 км, время идёт с ускорением timeWarp
    float pulsarSlow = 1.0f;     // во сколько раз замедлить показ вращения пульсаров
    bool  showOrbits = true;     // линии орбит в сцене
    bool  realUnits = false;
    double timeWarp = 1.0;       // секунд в секунду
    double jd = 2461390.0;       // юлианская дата (15.12.2026, 12:00): никто из спутников не в тени
    int   followBody = -1;       // камера летит вместе с этим телом
    double originShift[3] = {0, 0, 0};   // сдвиг начала координат на этом кадре (буфер B двигает камеру)
    // добавление тела по массе
    float addMass = 1.0f;
    int   addMassUnit = 0;       // 0 массы Земли, 1 Юпитера, 2 Солнца
    float addDist = 1.0f;        // а.е. от выбранного тела (в реальном масштабе)
    bool  addAroundSel = true;
    int   addSeed = 1;
    bool  bodyAddByMass = false;
    // расстановка тел мышью на карте: какой тип ставить (-1 - не ставим)
    int   placeType = -1;
    bool  placeCircular = true;  // скорость - как на круговой орбите (иначе - по стрелке)
};

// экспозиция: глаз привыкает к яркости
struct ExposureState {
    // экспозиция: как глаз или камера подстраиваются под яркость того, на что смотришь
    bool  autoExposure = true;
    float exposure = 1.0f;       // текущая (множитель к свету тел)
    float exposureBias = 0.0f;   // поправка, ступени
    float skyGain = 1.0f;        // небо тускнеет, когда в кадре яркое тело (глаз прикрылся)
};

// как видит Event Horizon Telescope
struct EhtSettings {
    bool  ehtMode = false;       // как видит Event Horizon Telescope
    bool  ehtCompare = true;     // окно со снимком M87*
    bool  ehtViewRequest = false;
    float ehtRoll = -1.5707963f;    // поворот кадра для вида как на M87*
    float ehtSigmaPx = 8.0f;     // ширина луча телескопа на экране (считается в Application)
};

// гравитационные волны и звук
struct WaveState {
    bool  gwShow = true;
    float gwVisBoost = 40.0f;    // во сколько раз усилить смещение звёзд (настоящее ~1e-21)
    bool  gwSound = true;
    bool  droneSound = true;     // гул: тон по физике (как идёт время снаружи для тебя)
    float droneVolume = 0.5f;
    float droneShift = 1.0f;     // во сколько раз выше/ниже звучит сейчас (для панели)
    float gwPitch = 12000.0f;    // множитель частоты волны до слышимой
    float gwVolume = 0.25f;
    // волны от пары тел (дыры, нейтронные звёзды): центр масс, ось орбиты, амплитуда h*R, фаза 2*угол, частота волны
    float gw2Amp = 0.0f, gw2Phase = 0.0f, gw2Omega = 0.0f, gw2M = 0.0f;
    float gw2Pos[3] = {0, 0, 0}, gw2Axis[3] = {0, 1, 0};
    float gwMergeFlash = 0.0f;   // 1 - только что слились две дыры (звенит, затухая)
    float gwSheet = 0.0f;        // высота волн на листе кривизны (0 - лист как раньше, без ряби)
    float gwAmp = 0.0f;          // амплитуда h * R (без усиления), для шейдера и звука
    float gwPhase = 0.0f;        // фаза волны 2*Phi у источника
    float gwOmega = 0.0f;        // угловая частота волны, 1/ед. времени
};

// за горизонтом: тессеракт, фрактал, карта сингулярности
struct InteriorState {
    // Тессеракт за горизонтом.
    bool  tessEnabled = true;
    int   interiorMode = 2;      // что за сингулярностью: 0 - тессеракт, 1 - фрактал, 2 - по физике (ОТО до конца)
    bool  tessForce = false;     // включить сразу, без падения (кнопка в панели / --tess)
    float tessBlend = 0.0f;      // 0 снаружи, 1 полностью внутри
    float tessTime = 0.0f;       // время внутри
    float tessTwist = 1.0f;      // скорость поворота в высших измерениях
    int   tessDims = 10;
    int   fracDims = 5;        // из скольких измерений кубы фрактала (3..10)
    bool  showSingMap = false;   // окно карты сингулярности (K)
    float snapInterval = 4.0f;   // как часто запоминать кадры для тессеракта, секунды
    int   tessRequest = 0;       // из панели: +1 войти, -1 выйти
    float tessU[10][3] = {};     // проекции осей 10D на наше пространство (Tesseract.h)
    float tessO[10] = {};        // сдвиг среза по каждой оси
    bool  exitOtherUniverse = true;  // из тессеракта - через белую дыру во вселенную r < 0
};

// свободное падение (FreeFall.h) и часы
struct FallState {
    // Свободное падение по геодезической (FreeFall.h) и часы
    struct FreeFallState {
        bool active = false;
        bool hitSingularity = false;
        int hitHole = 0;
        double x[3] = {0, 0, 0};
        double p[4] = {0, 0, 0, -1};
        double rsign[2] = {1, 1};
        double tau = 0, t = 0;   // собственное время и время далёкого наблюдателя, в единицах
        double lastR = 1e9;      // r на прошлом шаге
        double entryX[3] = {0, 0, 0}, entryP[4] = {0, 0, 0, -1};
        bool hasEntry = false;   // как камера входила под горизонт
        int universe = 0;        // сколько раз вылетели через белую дыру
        float whiteHoleTimer = 0;
    } ff;
    bool  freeFall = false;      // G - включить/выключить
    float ffSpeed = 0.0f;        // начальная скорость, доли c (по взгляду)
    float ffTimeScale = 4.0f;    // единиц собственного времени в секунду
    float ffThrust = 0.02f;      // ускорение двигателя на WASD
    float uniSign = 1.0f;        // знак r главной дыры (из буфера B)
    float uniSignRequest = 0.0f; // попросить буфер B сменить вселенную
    bool  showClocks = true;
    int   ffRequest = 0;         // 1 начать падение, 2 круговая орбита, -1 стоп
    float readR = 0, readDtdtau = 1, readTidalG = 0;   // показания для панели
    bool  readCanHover = true;
    int   obsMode = 0;           // 0 неподвижный, 1 падает с нуля из бесконечности, 2 своя скорость
    double clockTau = 0, clockFar = 0;   // накопленные часы, секунды по-настоящему
    float massSun = 1.0e7f;      // масса для перевода в секунды и метры (как у диска)
};

// камера: где стоит и куда её просят поставить
struct CameraState {
    float moveSpeed = 10.0f;
    bool  autoCamSpeed = true;   // скорость камеры по расстоянию до ближайшей поверхности
    float camSpeedEff = 10.0f;   // какая скорость ушла в буфер B
    bool catRim = false;       // Кошачий Глаз: белёсая кромка вокруг больших пузырей
    bool helixKnots = false;   // Улитка: кометные узлы, мелкие точки с хвостами
    int accumPass = -1;        // --accum: номер прохода внутри кадра ролика, -1 - обычный показ
    float camMoving = 1.0f;    // 1 - камера движется, к 0 - стоит (для накопления кадров)
    float camPos[3] = {0, 0, 0}; // позиция камеры, читается из буфера B каждый кадр
    float camFwd[3] = {0, 0, -1};
    float camVel[3] = {0, 0, 0}; // dx/dt камеры для режима 2
    bool  forcePosOnly = false;  // буфер B берёт позицию с CPU, а поворот - от мыши
    bool forceCamPos = false;
    float fovDeg = 60.0f;        // горизонтальный угол обзора
    float overridePos[3] = {0,0,0};
    float overrideFwd[3] = {0,0,-1};
    float overrideRight[3] = {1,0,0};
    float overrideUp[3] = {0,1,0};
};

// ролик по ключевым кадрам
struct CinematicState {
    bool captureImGui = false;     // снимать видео вместе с окнами
    // Keyframes
    std::vector<Keyframe> keyframes;
    bool playCinematic = false;
    float cinematicTime = 0.0f;
    float cinematicSpeed = 1.0f;
};

// Всё состояние сцены. Части сложены из тематических структур: коду, которому нужна одна
// тема, можно передать только её (например const SkySettings&).
// Сцена «Жизнь звезды» (LifeDirector.cpp, StarEvolution.h)
struct StarLife {
    bool  on = false, play = false, camera = true, awake = false;   // awake - дыра кормится
    float mass = 1.0f, metal = 1.0f, rot = 0.05f;                    // массы Солнца, доли солнечной металличности и предельного вращения
    float phase = 0.0f, speed = 1.0f;
    bool  toFinale = false, place = false;
    // считает LifeDirector
    bool  finalHole = false;
    float bodyR = 1.5f;
    float shellA[4] = {}, shellB[4] = {}, shellC[4] = {0, 1, 0, 0};
};

struct SimulationState :
    public WindowState,
    public RenderSettings,
    public SkySettings,
    public DiskSettings,
    public BinarySettings,
    public DonorStar,
    public DisruptionSettings,
    public GridSettings,
    public BodiesState,
    public ExposureState,
    public EhtSettings,
    public WaveState,
    public InteriorState,
    public FallState,
    public CameraState,
    public CinematicState { StarLife life; };

// Вид диска вместе со сценой: размер, камера, у квазара - тёмное небо и длинные яркие струи
inline void SetDiskMode(SimulationState& s, int mode) {
    if (mode == 1 && s.diskMode != 1) {
        s.quasarSaved[0] = s.skyExposure; s.quasarSaved[1] = s.jetBrightmut; s.quasarSaved[2] = s.jetLength;
        s.quasarSaved[3] = s.jetWidth; s.quasarSaved[4] = s.brightmut;
        s.quasarSaved[5] = s.saturation; s.quasarSaved[6] = s.reddening; s.quasarSaved[7] = (float)s.jetMode;
        s.quasarSky = s.skyMode; s.skyMode = 4;
        s.quasarVol = s.skyVolumes; s.skyVolumes = false;      // соседние галактики рядом с диском читаются как обломки
        s.skyExposure = 1.6f; s.jetBrightmut = 2.4f; s.jetLength = 1.4f; s.jetWidth = 1.35f; s.brightmut = 1.7f;
        s.saturation = 0.8f; s.reddening = 0.6f; s.diskThick = 1.0f; s.jetMode = 1;
    } else if (mode != 1 && s.diskMode == 1 && s.quasarSaved[0] >= 0.0f) {
        s.skyExposure = s.quasarSaved[0]; s.jetBrightmut = s.quasarSaved[1]; s.jetLength = s.quasarSaved[2];
        s.jetWidth = s.quasarSaved[3]; s.brightmut = s.quasarSaved[4];
        s.saturation = s.quasarSaved[5]; s.reddening = s.quasarSaved[6]; s.jetMode = (int)s.quasarSaved[7];
        s.quasarSaved[0] = -1.0f;
        if (s.skyMode == 4) s.skyMode = s.quasarSky;
        s.skyVolumes = s.quasarVol;
    }
    s.diskMode = mode;
    s.outerRadiusRs = mode == 1 ? 480.0f : (mode == 2 ? 12.0f : 20.0f);
    s.quasarViewRequest = true;
}
