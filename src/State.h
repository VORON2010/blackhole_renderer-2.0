#pragma once

#include <vector>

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

// Тело сцены (Bodies.h): звезда, белый карлик, пульсар, магнетар, планета.
// Единицы как у дыры: G = c = 1, масса главной M1 = 0.5 * bhSize.
// В реальном масштабе (Солнечная система) 1 единица = 1000 км, масса - GM/c^2 в тех же
// единицах (Солнце 1.4766e-3), время - 1000 км / c = 3.34 мс.
struct Body {
    int   type = 0;              // bodies::Type
    double pos[3] = {0, 0, 0};   // в системе центра масс (как у Binary.h)
    double vel[3] = {0, 0, 0};
    float mass = 0.05f;          // в тех же единицах, что M1
    float radius = 2.0f;
    float temp = 5800.0f;        // температура поверхности, К
    float bright = 1.0f;
    float tint[3] = {1.0f, 1.0f, 1.0f};   // свой оттенок поверхности (панель)
    float albedo = 1.0f;         // множитель отражения (тёмный Фобос, светлый Энцелад)
    float period = 1.2f;         // период вращения, секунды на экране (в реальном масштабе - настоящие секунды; < 0 - обратное вращение)
    float magTilt = 40.0f;       // угол магнитной оси к оси вращения, градусы
    float axisTilt = 15.0f;      // наклон оси вращения к вертикали, градусы
    float axisYaw = 30.0f;
    float beamLen = 30.0f;       // длина лучей пульсара
    float beamWidth = 1.0f;
    float magneto = 0.5f;        // яркость магнитосферы
    float nebula = 0.6f;         // туманность ветра пульсара (тор и струи)
    float corona = 0.5f;         // свечение вокруг звезды
    float bend = 0.0f;           // насколько лучи пульсара закручиваются (запаздывание света)
    int   look = 0;              // вид планеты: 0-9 по картам, 10 и дальше - процедурные (bodies::Look)
    int   seed = 0;              // для процедурных планет
    float rotPhase = 0.0f;       // угол поворота вокруг оси
    float meridian[3] = {0, 0, 0};   // куда смотрит нулевой меридиан при rotPhase = 0 (0 - любой)
    float teq = 0.0f;            // равновесная температура планеты, К (считается каждый кадр)
    float teqBake = 0.0f;        // температура, с которой планета запечена (климат на карте)
    // процедурная планета (запекается в карту, PlanetBake.glsl):
    // gen[0..3] - доля океана, тектоника, кратеры, лёд; gen[4..7] - оттенок, облачность, жизнь, вариант
    float gen[8] = {0.5f, 0.6f, 0.0f, 0.5f, 0.3f, 0.5f, 1.0f, 0.0f};
    // атмосфера: рэлеевская толщина (в долях земной), высота однородной атмосферы (доли R),
    // толщина дымки, её высота; цвет дымки (rgb), асимметрия рассеяния. atm[0] <= 0 - по виду
    float atm[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.9f, 0.9f, 0.9f, 0.7f};
    bool  locked = false;        // приливный захват: к звезде всегда одна сторона
    // свои кольца: внутренний и внешний радиус (в радиусах планеты), зерно узора, плотность.
    // ring[1] = 0 - колец нет (у Сатурна - свои, по снимку)
    float ring[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float age = 0.0f;
    char  name[32] = "";
    static const int kTrail = 96;
    float trail[kTrail][3] = {};
    int   trailN = 0, trailHead = 0;
    float trailTimer = 0.0f;
};

struct SimulationState {
    bool bakeAll = false;             // запекать все планеты сразу (снимки --shot)
    bool showSettings = true;
    bool resetRequest = false;       // Сцена -> Сбросить
    bool quitRequest = false;
    bool fullscreenRequest = false;
    float gpuTraceMs = 0.0f;         // время трассировки для строки состояния
    bool showMap = false;
    bool showBackground = true;
    int skySeed = 0;            // номер процедурного неба: где какие туманности и галактики
    int skyObject = 0;          // выбранный объект неба (SkyObjects.h)
    int openTab = -1;           // какую вкладку панели открыть при запуске (--set tab=)
    bool turbo = false;         // МЕГА ТУРБО ОПТИМИЗОН: туманности плоские, шагов меньше, рендер мельче
    float reliefK = 1.7f;       // глубина кратеров и гор: 1 - почти как в жизни
    bool skyVolumes = true;     // галактики и туманности - объёмные облака в пространстве (DeepSky.glsl)
    bool skyPhotos = false;     // мелкие далёкие галактики по снимкам (иначе по формулам)
    float teleportNear = 1.0f;    // доля обычного расстояния телепорта (меньше - ближе)
    float teleportOrbit = 0.0f;   // градусы: телепорт смотрит на объект сбоку (для тестовых видов)
    int flyRequest = -1;          // плавно долететь до объекта неба
    float flyT = -1.0f;           // ход перелёта 0..1, меньше нуля - не летим
    float flyHold = -1.0f;        // для проверки: остановить перелёт на этой доле пути
    float skyFade = 0.0f;         // в середине перелёта полоса Млечного Пути гаснет, и рисунок неба меняется незаметно
    int teleportRequest = -1;   // из панели: перенести камеру к объекту неба
    int skyMode = 1;            // 1 - небо NASA, 0 - старый процедурный фон
    float skyExposure = 2.5f;
    float skyYaw = 0.0f;        // поворот неба вокруг вертикали, градусы
    bool showMonitor = false; bool captureImGui = false;
    
    bool takeScreenshot = false;
    bool recording = false;
    
    float diskColor[3] = {1.0f, 1.0f, 1.0f};
    float moveSpeed = 10.0f;
    float chromAb = 0.0f;
    bool thermalMode = false;
    bool telescopeMode = false;
    bool pixelateMode = false;

    float renderScale = 1.0f;
    bool  autoQuality = true;        // сам снижает разрешение рендера, чтобы держать FPS
    float targetFps = 30.0f;
    float autoScale = 1.0f;          // текущий масштаб от авто-качества
    int   resPreset = 0;             // 0 - авто (без лагов), иначе рендер фиксированной высоты
    int   resHeight = 1080;          // высота кадра рендера в пикселях для фиксированного режима
    float quality = 1.0f;
    
    float spin = 0.997f;
    float q = 0.0f;
    float accretionRate = 5e-4f;
    float brightmut = 1.0f;
    float darkmut = 0.5f;
    float reddening = 0.3f;
    float saturation = 0.5f;
    float jetBrightmut = 1.0f;
    float jetLength = 1.0f;
    float jetWidth = 1.0f;
    float outerRadiusRs = 20.0f;
    int layerShow = 0;               // что показать: 0 кадр, 1 компактные источники, 2 объём и фон, 3 поверхности, 4 всё без свечения
    bool bodyLens = false;           // линзирование неба нейтронными звёздами (у дыры включено всегда)
    int skyPlace = 0;                // у какого объекта стоим: от места зависит рисунок Млечного Пути
    float atmGlow = 2.4f;            // во сколько раз атмосферы выше настоящих (1 - как в жизни)
    int   sceneViewRequest = 0;      // 1 - встать в кольцо планеты, 2 - в пояс астероидов
    bool  asteroidBelt = true;       // пояс астероидов в Солнечной системе
    float plasmaSpeed = 4.0f;        // скорость арок и короны звёзд
    int   diskMode = 0;              // 0 - тонкий диск, 1 - квазар
    bool  quasarViewRequest = false; // отодвинуть камеру, чтобы диск квазара был виден целиком
    char lastSavedVideo[256] = "";
    float videoSavedTimer = 0.0f;
    float bhSize = 1.0f;
    float diskRotSpeed = 14.0f;
    float stopBackground = 0.0f;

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
    // Звезда-донор (Star.h): заполняет полость Роша, газ через L1 падает на диск.
    bool  starOn = false;
    float starDist = 58.0f;      // расстояние от дыры, Rs
    float starDist0 = 58.0f;     // откуда началось поглощение
    float starQ = 0.15f;         // масса звезды в долях массы дыры
    float starFill = 1.0f;       // насколько звезда заполняет полость (1 - газ течёт)
    float starTemp = 4700.0f;    // температура поверхности, К
    bool starRandomColor = true; // каждая брошенная звезда - своего цвета
    int tdeCount = 0;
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
    float spiralLeft = 0.0f;     // сколько газа ещё наматывается на диск (после звезды докручивается)
    float feed = 0.0f;           // сколько уже съедено: диск понемногу разгорается
    // гравитационные волны: видимость на небе и звук
    int   gridMode = 0;          // сетка: 0 нет, 1 небесная сфера, 2 лист кривизны, 3 поверхности Керра
    float sheetY = -7.0f;        // лист кривизны: высота ровной части, Rs
    float sheetDepth = 2.5f;     // во сколько раз углубить прогиб (по Фламму)
    float sheetStep = 1.5f;      // шаг клеток, Rs
    float sheetBright = 1.0f;
    // Тела: звёзды, пульсары и т.д. (Bodies.h)
    std::vector<Body> bodies;
    int   bodySel = -1;          // какое тело правим в панели
    bool  bhOn = true;           // есть ли в сцене чёрная дыра
    bool  bodiesPause = false;
    float bodiesSpeed = 1.0f;    // множитель к времени орбит тел
    int   bodyPresetRequest = -1;
    int   bodyAddRequest = -1;   // добавить тело этого типа перед камерой
    int   bodyViewRequest = -1;  // поставить камеру к телу
    // карта (M): 3D-вид листа кривизны
    float mapYaw = 0.6f, mapPitch = 0.55f, mapZoom = 1.0f;
    // реальный масштаб: 1 единица = 1000 км, время идёт с ускорением timeWarp
    float pulsarSlow = 1.0f;     // во сколько раз замедлить показ вращения пульсаров
    bool  showOrbits = true;     // линии орбит в сцене
    bool  realUnits = false;
    double timeWarp = 1.0;       // секунд в секунду
    double jd = 2461388.5;       // юлианская дата (14.12.2026)
    int   followBody = -1;       // камера летит вместе с этим телом
    double originShift[3] = {0, 0, 0};   // сдвиг начала координат на этом кадре (буфер B двигает камеру)
    bool  autoCamSpeed = true;   // скорость камеры по расстоянию до ближайшей поверхности
    float camSpeedEff = 10.0f;   // какая скорость ушла в буфер B
    // экспозиция: как глаз или камера подстраиваются под яркость того, на что смотришь
    bool  autoExposure = true;
    float exposure = 1.0f;       // текущая (множитель к свету тел)
    float exposureBias = 0.0f;   // поправка, ступени
    float skyGain = 1.0f;        // небо тускнеет, когда в кадре яркое тело (глаз прикрылся)
    // добавление тела по массе
    float addMass = 1.0f;
    int   addMassUnit = 0;       // 0 массы Земли, 1 Юпитера, 2 Солнца
    float addDist = 1.0f;        // а.е. от выбранного тела (в реальном масштабе)
    bool  addAroundSel = true;
    int   addSeed = 1;
    bool  bodyAddByMass = false;
    int   mapCenter = -1;        // в реальном масштабе: вокруг какого тела карта (-1 - главная звезда)
    bool  mapFollow = true;      // карта поворачивается вслед за камерой
    bool  ehtMode = false;       // как видит Event Horizon Telescope
    bool  ehtCompare = true;     // окно со снимком M87*
    bool  ehtViewRequest = false;
    bool  binViewRequest = false;   // поставить камеру сбоку от пары
    float ehtRoll = -1.5707963f;    // поворот кадра для вида как на M87*
    float ehtSigmaPx = 8.0f;     // ширина луча телескопа на экране (считается в Application)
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
    // расстановка тел мышью на карте: какой тип ставить (-1 - не ставим)
    int   placeType = -1;
    bool  placeCircular = true;  // скорость - как на круговой орбите (иначе - по стрелке)
    float gwAmp = 0.0f;          // амплитуда h * R (без усиления), для шейдера и звука
    float gwPhase = 0.0f;        // фаза волны 2*Phi у источника
    float gwOmega = 0.0f;        // угловая частота волны, 1/ед. времени

    // Тессеракт за горизонтом.
    bool  tessEnabled = true;
    int   interiorMode = 2;      // что за сингулярностью: 0 - тессеракт, 1 - фрактал, 2 - по физике (ОТО до конца)
    bool  dopplerColor = false;  // доплер цветом: к нам - синее, от нас - краснее
    float dopplerStrength = 0.8f;
    bool  tessForce = false;     // включить сразу, без падения (кнопка в панели / --tess)
    float tessBlend = 0.0f;      // 0 снаружи, 1 полностью внутри
    float tessTime = 0.0f;       // время внутри
    float tessTwist = 1.0f;      // скорость поворота в высших измерениях
    int   tessDims = 10;
    float camMoving = 1.0f;    // 1 - камера движется, к 0 - стоит (для накопления кадров)
    int   fracDims = 5;        // из скольких измерений кубы фрактала (3..10)
    bool  showSingMap = false;   // окно карты сингулярности (K)
    float snapInterval = 4.0f;   // как часто запоминать кадры для тессеракта, секунды
    int   tessRequest = 0;       // из панели: +1 войти, -1 выйти
    float camPos[3] = {0, 0, 0}; // позиция камеры, читается из буфера B каждый кадр
    float camFwd[3] = {0, 0, -1};
    float tessU[10][3] = {};     // проекции осей 10D на наше пространство (Tesseract.h)
    float tessO[10] = {};        // сдвиг среза по каждой оси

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
    bool  exitOtherUniverse = true;  // из тессеракта - через белую дыру во вселенную r < 0
    float readR = 0, readDtdtau = 1, readTidalG = 0;   // показания для панели
    bool  readCanHover = true;
    int   obsMode = 0;           // 0 неподвижный, 1 падает с нуля из бесконечности, 2 своя скорость
    float camVel[3] = {0, 0, 0}; // dx/dt камеры для режима 2
    bool  forcePosOnly = false;  // буфер B берёт позицию с CPU, а поворот - от мыши
    double clockTau = 0, clockFar = 0;   // накопленные часы, секунды по-настоящему
    float massSun = 1.0e7f;      // масса для перевода в секунды и метры (как у диска)

    bool forceCamPos = false;
    float fovDeg = 60.0f;        // горизонтальный угол обзора
    float overridePos[3] = {0,0,0};
    float overrideFwd[3] = {0,0,-1};
    float overrideRight[3] = {1,0,0};
    float overrideUp[3] = {0,1,0};

    // Viewport
    int windowWidth = 1280;
    int windowHeight = 720;
    // область окна, где рисуется сцена (справа от панели, между меню и строкой состояния)
    int viewX = 0, viewY = 0, viewW = 1280, viewH = 720;
    vec4 mouse = {0.0f, 0.0f, -1.0f, -1.0f};
    
    // Keyframes
    std::vector<Keyframe> keyframes;
    bool playCinematic = false;
    float cinematicTime = 0.0f;
    float cinematicSpeed = 1.0f;
    
    // Recording features
    bool offlineRender = true; // при записи: полное разрешение и ровные 30 кадров
};
