#include "MapPanel.h"
#include "Binary.h"
#include "Star.h"
#include "Tde.h"
#include "Bodies.h"
#include "SheetStars.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
const ImU32 kColHorizon = IM_COL32(225, 225, 220, 0), kColPhoton = IM_COL32(190, 190, 185, 0), kColIsco = IM_COL32(190, 190, 185, 0);
ImU32 KelvinCol(float T, int alpha) {
    // та же формула, что KelvinToRgb в шейдере
    float t = (T - 6500.0f) / (6500.0f * T * 2.2f);
    float r = std::exp(2.05539304e4f * t), g = std::exp(2.63463675e4f * t), b = std::exp(3.30145739e4f * t);
    float k = 1.0f / std::fmax(std::fmax(1.5f * r, g), b);
    auto c = [](float v) { return (int)std::fmin(255.0f, std::fmax(0.0f, std::pow(v, 0.8f) * 255.0f)); };
    return IM_COL32(c(r * k * 1.3f), c(g * k * 1.3f), c(b * k * 1.3f), alpha);
}

ImU32 BodyCol(const Body& b, int alpha) {
    switch (b.type) {
        case bodies::Pulsar: return IM_COL32(170, 205, 255, alpha);
        case bodies::Magnetar: return IM_COL32(200, 170, 255, alpha);
        case bodies::Planet: {
            static const int c[8][3] = {{150, 148, 145}, {200, 110, 70}, {80, 130, 210}, {215, 185, 140}, {225, 205, 150}, {80, 120, 230}, {150, 210, 220}, {230, 205, 150}};
            int l = b.look < 0 ? 0 : (b.look > 7 ? 7 : b.look);
            return IM_COL32(c[l][0], c[l][1], c[l][2], alpha);
        }
        default: return KelvinCol(b.temp, alpha);
    }
}

// точка вращающейся системы звезды -> оси дыры (как StarUnrot в шейдере)
void StarUnrot(float phase, const float* p, float* out) {
    float c = std::cos(phase), s = std::sin(phase);
    out[0] = p[0] * c + p[2] * s; out[1] = p[1]; out[2] = -p[0] * s + p[2] * c;
}
}

// ---------- проекция ----------
ImVec2 MapPanel::Proj::P(const double* q, float* depth) const {
    float p[3] = {(float)(q[0] - o3[0]), (float)(q[1] - o3[1]), (float)(q[2] - o3[2])};
    return Pl(p, depth);
}
ImVec2 MapPanel::Proj::P(const float* q, float* depth) const {
    double d[3] = {q[0], q[1], q[2]};
    return P(d, depth);
}
ImVec2 MapPanel::Proj::P(float x, float y, float z, float* depth) const {
    double p[3] = {x, y, z};
    return P(p, depth);
}
ImVec2 MapPanel::Proj::Pl(const float* p, float* depth) const {
    float vx = p[0] * cy - p[2] * sy, vz = p[0] * sy + p[2] * cy;
    float up = p[1] * cp + vz * sp;
    float dz = vz * cp - p[1] * sp;
    float k = 1.0f / (1.0f + 0.22f * dz / ext);
    if (depth) *depth = dz;
    return ImVec2(c.x + vx * scale * k, c.y - up * scale * k);
}

bool MapPanel::Proj::Unproject(ImVec2 m, double Y, double out[3]) const {
    // Pl: vx = x cy - z sy, vz = x sy + z cy, up = y cp + vz sp, dz = vz cp - y sp,
    // k = 1 / (1 + q dz), экран = c + (vx k, -up k) * scale. Решаем для vz, потом vx.
    double y = Y - o3[1];
    double u = (m.x - c.x) / scale, v = -(m.y - c.y) / scale;
    double q = 0.22 / ext;
    double den = v * q * cp - sp;
    if (std::fabs(den) < 1e-9) return false;
    double vz = (y * cp + v * q * y * sp - v) / den;
    double k = 1.0 / (1.0 + q * (vz * cp - y * sp));
    if (k <= 0.0) return false;
    double vx = u / k;
    out[0] = vx * cy + vz * sy + o3[0];
    out[1] = Y;
    out[2] = -vx * sy + vz * cy + o3[2];
    return true;
}

// ---------- кадр карты ----------
void MapPanel::Draw(SimulationState& st) {
    if (!st.showMap) return;
    s = &st;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16, io.DisplaySize.y - 16), ImGuiCond_Always, ImVec2(1, 1));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::SetNextWindowBgAlpha(0.90f);
    ImGui::Begin("map", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    dl = ImGui::GetWindowDrawList();
    o = ImGui::GetWindowPos();

    HandleMouse();
    Layout();
    HandlePlace();
    dl->PushClipRect(o, ImVec2(o.x + W, o.y + H), true);
    if (real) DrawOrbits(); else DrawSheet();

    // всё, что над листом, рисуем от дальнего к ближнему
    std::vector<Item> items;
    float dz;
    if (s->bhOn) {
        pr.P(h1, &dz); items.push_back({dz, kHole, 0});
        if (s->binary) { pr.P(h2, &dz); items.push_back({dz, kHole, 1}); }
        if (s->starOn) {
            star::Derived d = star::Compute(*s, false);
            float c0[3] = {d.a, 0, 0}, c[3];
            StarUnrot(s->starPhase, c0, c);
            pr.P(c, &dz); items.push_back({dz, kDonor, 0});
        }
        const tde::Sim& g = tde::G();
        if (s->tdeOn && g.active) { pr.P(g.sx, &dz); items.push_back({dz, kTdeStar, 0}); }
    }
    for (int i = 0; i < (int)s->bodies.size(); i++) { pr.P(s->bodies[i].pos, &dz); items.push_back({dz, kBody, i}); }
    pr.P(s->camPos, &dz); items.push_back({dz, kCamera, 0});
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth > b.depth; });

    dots.clear();
    labels.clear();
    // место под подпись выбранного тела занято заранее - остальные её обходят
    if (real && s->bodySel >= 0 && s->bodySel < (int)s->bodies.size()) {
        ImVec2 c = pr.P(s->bodies[s->bodySel].pos);
        ImVec2 ts = ImGui::CalcTextSize(s->bodies[s->bodySel].name);
        labels.push_back(ImVec4(c.x + 8, c.y - 8, c.x + 8 + ts.x, c.y - 8 + ts.y));
    }
    for (const Item& it : items) {
        switch (it.kind) {
            case kHole: DrawHole(it.idx); break;
            case kBody: DrawBody(it.idx); break;
            case kDonor: DrawDonor(); break;
            case kTdeStar: DrawTde(); break;
            default: DrawCamera(); break;
        }
    }
    DrawEdgeArrow();
    DrawPlace();
    dl->PopClipRect();
    PickBody();
    DrawCaptions();
    ImGui::End();
}

void MapPanel::HandleMouse() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("mapdrag", ImVec2(W, H));
    if (s->placeType < 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
        s->mapYaw -= io.MouseDelta.x * 0.01f;
        s->mapPitch = std::fmin(std::fmax(s->mapPitch + io.MouseDelta.y * 0.008f, 0.05f), 1.5f);
        s->mapFollow = false;
    }
    if (ImGui::IsItemHovered()) {
        if (io.MouseWheel != 0.0f) s->mapZoom = std::fmin(std::fmax(s->mapZoom * std::pow(1.15f, io.MouseWheel), 0.2f), s->realUnits ? 4000.0f : 8.0f);
        if (s->placeType < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { s->mapFollow = true; s->mapZoom = 1.0f; s->mapCenter = -1; }
        // правая кнопка: поворот карты в режиме расстановки, а щелчок - выйти из него
        if (s->placeType >= 0 && ImGui::IsMouseDragging(ImGuiMouseButton_Right, 1.0f)) {
            s->mapYaw -= io.MouseDelta.x * 0.01f;
            s->mapPitch = std::fmin(std::fmax(s->mapPitch + io.MouseDelta.y * 0.008f, 0.05f), 1.5f);
            s->mapFollow = false;
        }
        if (s->placeType >= 0 && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[1] < 16.0f) s->placeType = -1;
    }
    // вслед за камерой: то, куда она смотрит, на карте уходит вглубь
    if (s->mapFollow) s->mapYaw = std::atan2(s->camFwd[0], s->camFwd[2]);
}

// Центр и размер карты: все тела, диск, звезда и камера, если она не слишком далеко.
// В реальном масштабе центр карты - главная звезда, лист не рисуем (прогиб там ничтожный).
void MapPanel::Layout() {
    binary::Derived bd = binary::Compute(*s);
    for (int i = 0; i < 3; i++) { h1[i] = s->binary ? bd.r1[i] : 0.0f; h2[i] = bd.r2[i]; }
    m1 = bd.m1; m2 = bd.m2;
    disk1 = s->binary ? std::fmax(bd.disk1Outer, 3.0f * s->bhSize) : s->outerRadiusRs;
    disk2 = bd.disk2Outer;

    pr = Proj();
    real = s->realUnits;
    if (s->mapCenter >= (int)s->bodies.size()) s->mapCenter = -1;
    mapC = -1;
    if (real) {
        int ci = -1; float best = 0.0f;
        for (int i = 0; i < (int)s->bodies.size(); i++) if (bodies::Emits(s->bodies[i]) && s->bodies[i].mass > best) { best = s->bodies[i].mass; ci = i; }
        mapC = s->mapCenter >= 0 ? s->mapCenter : ci;
        if (mapC >= 0) for (int k = 0; k < 3; k++) pr.o3[k] = s->bodies[mapC].pos[k];
    }
    // родитель каждого тела (для орбит и для охвата карты вокруг выбранного тела)
    par.assign(s->bodies.size(), -1);
    if (real) for (int i = 0; i < (int)s->bodies.size(); i++) par[i] = bodies::OrbitParent(*s, i);

    ext = s->bhOn ? std::fmax(s->outerRadiusRs * 1.3f, 20.0f * s->bhSize) : 12.0f;
    if (s->binary) ext = std::fmax(ext, s->bh2Dist * 1.1f);
    if (s->bhOn && s->starOn) {
        star::Derived d = star::Compute(*s, false);
        ext = std::fmax(ext, 1.12f * (d.a + d.bound));
    }
    if (s->bhOn && s->tdeOn && tde::G().active) {
        const double* x = tde::G().sx;
        ext = std::fmax(ext, 1.1f * (float)std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]) + tde::G().ghostR);
    }
    if (real && s->mapCenter >= 0) {
        // вокруг тела: его спутники
        ext = 30.0f * s->bodies[s->mapCenter].radius;
        for (int i = 0; i < (int)s->bodies.size(); i++) if (par[i] == s->mapCenter) {
            double d2 = 0; for (int k = 0; k < 3; k++) d2 += (s->bodies[i].pos[k] - pr.o3[k]) * (s->bodies[i].pos[k] - pr.o3[k]);
            ext = std::fmax(ext, 1.15f * (float)std::sqrt(d2));
        }
    }
    else for (const Body& b : s->bodies) {
        double q[3] = {b.pos[0] - pr.o3[0], b.pos[1] - pr.o3[1], b.pos[2] - pr.o3[2]};
        float d = (float)std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        float reach = (b.type == bodies::Pulsar || b.type == bodies::Magnetar) ? 0.4f * b.beamLen : 2.0f * b.radius;
        ext = std::fmax(ext, 1.15f * (d + reach));
    }
    double cq[3] = {s->camPos[0] - pr.o3[0], s->camPos[1] - pr.o3[1], s->camPos[2] - pr.o3[2]};
    camR = (float)std::sqrt(cq[0] * cq[0] + cq[1] * cq[1] + cq[2] * cq[2]);
    if (camR < 2.5f * ext && !(real && s->mapCenter >= 0)) ext = std::fmax(ext, 1.08f * camR);
    ext /= s->mapZoom;

    pr.c = ImVec2(o.x + W * 0.5f, o.y + H * 0.52f);
    pr.ext = ext;
    pr.scale = 0.46f * W / ext;
    pr.cy = std::cos(s->mapYaw); pr.sy = std::sin(s->mapYaw);
    pr.cp = std::cos(s->mapPitch); pr.sp = std::sin(s->mapPitch);

    edge = bodies::SheetEdge(*s);
    y0 = s->sheetY * s->bhSize;
    // в самой сцене лист лежит низко под диском; на карте поднимаем его к телам
    lift = real ? 0.0f : std::fmax(-0.16f * ext - y0, 0.0f);
    y0 += lift;
    floorY = y0 - 1.1f * ext;   // горло дыры обрезаем, иначе уходит за край
    if (!real) {
        pr.c.y = o.y + H * 0.42f;
        yTop = -1e9f;            // самый высокий край листа - от него и считаем прогиб
        for (int i = 0; i < 8; i++) yTop = std::fmax(yTop, sheet::Height(*s, ext * std::cos(0.785398f * i), ext * std::sin(0.785398f * i), edge) + lift);
    }
}

// орбиты в реальном масштабе: оскулирующие эллипсы; мелкие (спутники издалека) не рисуем - каша
void MapPanel::DrawOrbits() {
    for (int i = 0; i < (int)s->bodies.size(); i++) {
        int p = par[i];
        double nn[3], ev[3], a;
        if (p < 0 || !bodies::Osculating(*s, i, p, nn, ev, a)) continue;
        if (a * pr.scale < 5.0) continue;
        double e = std::sqrt(ev[0] * ev[0] + ev[1] * ev[1] + ev[2] * ev[2]);
        double pd[3];
        if (e > 1e-6) for (int k = 0; k < 3; k++) pd[k] = ev[k] / e;
        else {
            double r[3]; for (int k = 0; k < 3; k++) r[k] = s->bodies[i].pos[k] - s->bodies[p].pos[k];
            double l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
            for (int k = 0; k < 3; k++) pd[k] = r[k] / l;
        }
        double qd[3] = {nn[1] * pd[2] - nn[2] * pd[1], nn[2] * pd[0] - nn[0] * pd[2], nn[0] * pd[1] - nn[1] * pd[0]};
        e = std::fmin(e, 0.97);
        ImVec2 pts[129];
        for (int k = 0; k <= 128; k++) {
            double nu = 6.283185307 * k / 128.0, r = a * (1.0 - e * e) / (1.0 + e * std::cos(nu));
            double q[3]; for (int c = 0; c < 3; c++) q[c] = s->bodies[p].pos[c] + r * (std::cos(nu) * pd[c] + std::sin(nu) * qd[c]);
            pts[k] = pr.P(q);
        }
        bool moon = s->bodies[p].type == bodies::Planet;
        ImU32 col = i == s->bodySel ? IM_COL32(150, 190, 240, 150) : (moon ? IM_COL32(150, 160, 175, 55) : IM_COL32(110, 140, 190, 80));
        dl->AddPolyline(pts, 129, col, 0, 1.0f);
    }
}

float MapPanel::SheetY(float x, float z) const {
    float h = sheet::Height(*s, x, z, edge) + lift;
    if (real) return std::fmax(h, floorY);
    // глубину сжимаем плавно: у горла круто, но дно остаётся в окне
    float d = std::fmax(yTop - h, 0.0f), L = 0.62f * ext;
    return -0.10f * ext - L * (1.0f - std::exp(-d / (0.75f * ext)));
}

// Важные радиусы вокруг дыры (по экватору, в сторону вращения): фотонная орбита и последняя устойчивая
void MapPanel::HoleRadii(float m, float a, float& ph, float& isco) {
    a = std::fmin(std::fmax(a, -0.999f), 0.999f);
    ph = 2.0f * m * (1.0f + std::cos(2.0f / 3.0f * std::acos(-a)));
    float z1 = 1.0f + std::cbrt(1.0f - a * a) * (std::cbrt(1.0f + a) + std::cbrt(1.0f - a)), z2 = std::sqrt(3.0f * a * a + z1 * z1);
    isco = m * (3.0f + z2 - (a >= 0 ? 1.0f : -1.0f) * std::sqrt((3.0f - z1) * (3.0f + z1 + 2.0f * z2)));
}

// Лист: сплошная ткань с тенями и сеткой поверх. Прогиб в том же масштабе, что и в кадре.
// У дыры узлы гуще, поэтому горло круглое, а не рубленое. Всё сортируется от дальнего к
// ближнему: передний склон закрывает то, что за ним.
void MapPanel::DrawSheet() {
    const int N = 72;
    static float X[N + 1], Z[N + 1], Y[N + 1][N + 1], D[N + 1][N + 1];
    static ImVec2 Q[N + 1][N + 1];
    static ImU32 C[N + 1][N + 1];
    float cx = s->bhOn ? h1[0] : 0.0f, cz = s->bhOn ? h1[2] : 0.0f;
    auto fade = [&](float x, float z) {       // к краю карты ткань тает
        float r = std::hypot(x, z) / ext;
        return 1.0f - std::fmin(std::fmax((r - 0.84f) / 0.20f, 0.0f), 1.0f);
    };
    auto hgt = [&](float x, float z) { return SheetY(x, z); };
    for (int i = 0; i <= N; i++) {
        float t = -1.0f + 2.0f * i / N, w = (t < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(t), 1.9f) * ext * 1.04f;
        X[i] = cx + w; Z[i] = cz + w;
    }
    for (int i = 0; i <= N; i++) for (int j = 0; j <= N; j++) {
        Y[i][j] = hgt(X[i], Z[j]);
        Q[i][j] = pr.P(X[i], Y[i][j], Z[j], &D[i][j]);
    }
    // Чертёж: сама ткань не закрашена, она только прячет линии за собой. Чуть светлее на
    // склоне, обращённом к зрителю, иначе воронка читается как плоская мишень
    for (int i = 0; i <= N; i++) for (int j = 0; j <= N; j++) {
        int i0 = std::max(i - 1, 0), i1 = std::min(i + 1, N), j0 = std::max(j - 1, 0), j1 = std::min(j + 1, N);
        float gx = (Y[i1][j] - Y[i0][j]) / (X[i1] - X[i0]), gz = (Y[i][j1] - Y[i][j0]) / (Z[j1] - Z[j0]);
        float to = (gx * pr.sy + gz * pr.cy) / std::sqrt(1.0f + gx * gx + gz * gz);
        int v = (int)(27.0f + 13.0f * to);
        C[i][j] = IM_COL32(v, v, v + 1, (int)(240 * fade(X[i] - cx, Z[j] - cz)));
    }

    // куски ткани и отрезки линий в одном списке
    struct Prim { float d; int i, j; ImVec2 a, b; ImU32 c; float w; };
    static std::vector<Prim> pv;
    pv.clear();
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++)
        pv.push_back({0.25f * (D[i][j] + D[i + 1][j] + D[i][j + 1] + D[i + 1][j + 1]), i, j, ImVec2(), ImVec2(), 0, 0});
    float bias = 0.035f * ext;
    auto line = [&](const std::vector<ImVec2>& xz, ImU32 col, float alpha, float w, bool byFade) {
        ImVec2 prev; float pd = 0, pf = 0; bool has = false;
        for (const ImVec2& v : xz) {
            float d; ImVec2 q = pr.P(v.x, hgt(v.x, v.y) + 0.002f * ext, v.y, &d);
            float f = byFade ? fade(v.x - cx, v.y - cz) : 1.0f;
            if (s->bhOn && std::hypot(v.x - h1[0], v.y - h1[2]) < 1.98f * m1) f = 0.0f;
            if (has && std::fmin(f, pf) > 0.01f) {
                float nearK = std::fmin(std::fmax(0.6f - 0.4f * d / ext, 0.25f), 1.0f);
                pv.push_back({0.5f * (d + pd) - bias, -1, 0, prev, q, (col & 0x00FFFFFFu) | ((ImU32)(alpha * std::fmin(f, pf) * nearK) << 24), w});
            }
            prev = q; pd = d; pf = f; has = true;
        }
    };
    std::vector<ImVec2> pts;
    marks.clear();
    if (s->bhOn && !s->binary && !s->starOn && !s->tdeOn && s->bodies.empty()) {
        // одна дыра: круги круглых радиусов и лучи
        const float rs = 2.0f * m1;
        static const float R[] = {1.5f, 2, 3, 4, 5, 7, 10, 15, 20, 30, 40, 50, 70, 100, 150, 200, 300, 400, 500, 700, 1000};
        for (float q : R) {
            if (q * rs > ext) break;
            bool named = q == 2 || q == 5 || q == 10 || q == 20 || q == 50 || q == 100 || q == 200 || q == 500;
            pts.clear();
            for (int k = 0; k <= 120; k++) pts.push_back(ImVec2(cx + q * rs * std::cos(6.2831853f * k / 120), cz + q * rs * std::sin(6.2831853f * k / 120)));
            line(pts, IM_COL32(205, 205, 200, 0), named ? 150.0f : 70.0f, 1.0f, true);
            // подпись - на ближнем к зрителю краю
            float mx = cx - q * rs * pr.sy, mz = cz - q * rs * pr.cy;
            if (named && q * rs > 0.20f * ext) marks.push_back({pr.P(mx, SheetY(mx, mz), mz), q});
        }
        for (int k = 0; k < 24; k++) {
            float a = 6.2831853f * k / 24, c = std::cos(a), n = std::sin(a);
            pts.clear();
            float r0 = (k % 2 ? 3.0f : 1.0f) * rs;
            for (int j = 0; j <= 60; j++) { float r = r0 + (ext - r0) * std::pow(j / 60.0f, 2.2f); pts.push_back(ImVec2(cx + r * c, cz + r * n)); }
            line(pts, IM_COL32(205, 205, 200, 0), k % 6 == 0 ? 110.0f : 62.0f, 1.0f, true);
        }
    } else {
    // сетка с круглым шагом, каждая пятая линия ярче
    float raw = ext / 11.0f, p10 = std::pow(10.0f, std::floor(std::log10(raw)));
    float step = raw / p10 > 5 ? 10 * p10 : (raw / p10 > 2 ? 5 * p10 : 2 * p10);
    int n0 = (int)std::ceil(-ext / step), n1 = (int)std::floor(ext / step);
    for (int dir = 0; dir < 2; dir++) for (int k = n0; k <= n1; k++) {
        pts.clear();
        float u = k * step;
        for (int j = 0; j <= 96; j++) {
            float t = -1.0f + 2.0f * j / 96, v = (t < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(t), 1.5f) * ext;
            pts.push_back(dir == 0 ? ImVec2(cx + u, cz + v) : ImVec2(cx + v, cz + u));
        }
        line(pts, IM_COL32(205, 205, 200, 0), k % 5 == 0 ? 150.0f : 80.0f, k % 5 == 0 ? 1.4f : 1.0f, true);
    }
    }
    // кольца вокруг дыры лежат на самой ткани
    if (s->bhOn) {
        float ph, is; HoleRadii(m1, s->spin, ph, is);
        auto ring = [&](float r, ImU32 col, float a, float w) {
            pts.clear();
            for (int k = 0; k <= 96; k++) pts.push_back(ImVec2(h1[0] + r * std::cos(6.2831853f * k / 96), h1[2] + r * std::sin(6.2831853f * k / 96)));
            line(pts, col, a, w, false);
        };
        ring(2.0f * m1, kColHorizon, 235, 1.6f);
        if (ph > 2.1f * m1) ring(ph, kColPhoton, 120, 1.0f);
        if (is > 2.1f * m1) ring(is, kColIsco, 120, 1.0f);
    }
    std::sort(pv.begin(), pv.end(), [](const Prim& a, const Prim& b) { return a.d > b.d; });

    // у сглаженных треугольников видны швы, поэтому ткань рисуем без сглаживания краёв
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    for (const Prim& p : pv) {
        if (p.i < 0) { dl->AddLine(p.a, p.b, p.c, p.w); continue; }
        int i = p.i, j = p.j;
        if (((C[i][j] | C[i + 1][j] | C[i][j + 1] | C[i + 1][j + 1]) >> 24) == 0) continue;
        dl->PrimReserve(6, 4);
        ImDrawIdx v0 = (ImDrawIdx)dl->_VtxCurrentIdx;
        dl->PrimWriteIdx(v0); dl->PrimWriteIdx((ImDrawIdx)(v0 + 1)); dl->PrimWriteIdx((ImDrawIdx)(v0 + 2));
        dl->PrimWriteIdx(v0); dl->PrimWriteIdx((ImDrawIdx)(v0 + 2)); dl->PrimWriteIdx((ImDrawIdx)(v0 + 3));
        dl->PrimWriteVtx(Q[i][j], uv, C[i][j]); dl->PrimWriteVtx(Q[i + 1][j], uv, C[i + 1][j]);
        dl->PrimWriteVtx(Q[i + 1][j + 1], uv, C[i + 1][j + 1]); dl->PrimWriteVtx(Q[i][j + 1], uv, C[i][j + 1]);
    }
    for (const Mark& m : marks) {
        char t[16]; std::snprintf(t, sizeof(t), "%g", m.r);
        ImVec2 ts = ImGui::CalcTextSize(t), p(m.p.x - 0.5f * ts.x, m.p.y - 0.5f * ts.y);
        dl->AddRectFilled(ImVec2(p.x - 2, p.y), ImVec2(p.x + ts.x + 2, p.y + ts.y), IM_COL32(27, 27, 28, 255));
        dl->AddText(p, IM_COL32(200, 200, 195, 200), t);
    }
}

// Подписи к ткани: что за кольца, шкала крутизны и что под курсором
void MapPanel::DrawLegend() {
    const ImU32 cT = IM_COL32(200, 205, 215, 170);
    float x = o.x + 12, y = o.y + 28;
    char t[96];
    if (s->bhOn) {
        float ph, is; HoleRadii(m1, s->spin, ph, is);
        auto row = [&](const char* name, float r) {
            std::snprintf(t, sizeof(t), u8"%s  %.2f Rs", name, r / (2.0f * m1));
            dl->AddText(ImVec2(x - 2, y), cT, t); y += 16;
        };
        row(u8"горизонт", m1 * (1.0f + std::sqrt(std::fmax(1.0f - s->spin * s->spin, 0.0f))));
        if (ph > 2.1f * m1) row(u8"орбита света", ph);
        if (is > 2.1f * m1) row(u8"край диска", is);
    }
    // под курсором: расстояние и насколько там медленнее идут часы
    ImVec2 m = ImGui::GetIO().MousePos; double q[3];
    if (!s->bhOn || s->placeType >= 0 || m.x < o.x || m.x > o.x + W || m.y < o.y || m.y > o.y + H || !pr.Unproject(m, y0, q)) return;
    float r = (float)std::hypot(q[0] - h1[0], q[2] - h1[2]);
    if (r > 1.05f * ext) return;
    float f = 1.0f - 2.0f * m1 / std::fmax(r, 1e-3f);
    if (s->binary) f -= 2.0f * m2 / std::fmax((float)std::hypot(q[0] - h2[0], q[2] - h2[2]), 1e-3f);
    if (f > 0.0f) std::snprintf(t, sizeof(t), u8"%.1f Rs, часы идут на %.0f%% от далёких", r / (2.0f * m1), 100.0f * std::sqrt(f));
    else std::snprintf(t, sizeof(t), u8"%.1f Rs, под горизонтом", r / (2.0f * m1));
    dl->AddText(ImVec2(o.x + 10, o.y + H - 38), cT, t);
}

// пунктир до листа - видно, где тело над сеткой
template <class T> void MapPanel::DropLine(const T* p) {
    float ys = real ? (float)pr.o3[1] : SheetY((float)p[0], (float)p[2]);
    ImVec2 a = pr.P(p), b = pr.P((float)p[0], ys, (float)p[2]);
    float L = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    int n = (int)(L / 6.0f);
    for (int k = 0; k < n; k += 2) {
        float t0 = (float)k / n, t1 = (float)(k + 1) / n;
        dl->AddLine(ImVec2(a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0), ImVec2(a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1), IM_COL32(255, 255, 255, 50));
    }
    dl->AddCircleFilled(b, 2.0f, IM_COL32(255, 255, 255, 70));
}

void MapPanel::Label(ImVec2 c, float rp, const char* name, bool force) {
    ImVec2 ts = ImGui::CalcTextSize(name);
    ImVec4 r(c.x + rp + 4, c.y - 8, c.x + rp + 4 + ts.x, c.y - 8 + ts.y);
    if (!force) for (const ImVec4& q : labels)
        if (r.x < q.z && r.z > q.x && r.y < q.w && r.w > q.y) return;
    dl->AddText(ImVec2(r.x, r.y), IM_COL32(205, 210, 218, 165), name);
    labels.push_back(r);
}

void MapPanel::DrawHole(int idx) {
    const float* hp = idx == 0 ? h1 : h2;
    float m = idx == 0 ? m1 : m2;
    float rout = idx == 0 ? disk1 : disk2;
    bool disk = idx == 0 ? s->brightmut > 0.0f : s->bh2Disk;
    DropLine(hp);
    if (disk) {
        ImVec2 pts[49];
        for (int k = 0; k <= 48; k++) {
            float a = 6.2831853f * k / 48;
            pts[k] = pr.P(hp[0] + rout * std::cos(a), hp[1], hp[2] + rout * std::sin(a));
        }
        for (int k = 0; k < 48; k += 2) dl->AddLine(pts[k], pts[k + 1], IM_COL32(214, 172, 120, 170), 1.0f);
    }
    ImVec2 c = pr.P(hp);
    float rp = std::fmax(2.0f * m * pr.scale, 4.0f);
    dl->AddCircleFilled(c, rp, IM_COL32(0, 0, 0, 255), 24);
    dl->AddCircle(c, rp, IM_COL32(225, 225, 220, 220), 24, 1.0f);
}

void MapPanel::DrawBody(int idx) {
    const Body& b = s->bodies[idx];
    // след орбиты (в реальном масштабе вместо него - эллипс)
    if (b.trailN > 1 && !real) {
        ImVec2 prev; bool has = false;
        for (int k = 0; k < b.trailN; k++) {
            int id = (b.trailHead - b.trailN + k + Body::kTrail) % Body::kTrail;
            ImVec2 q = pr.P(b.trail[id]);
            if (has) dl->AddLine(prev, q, BodyCol(b, (int)(20 + 110.0f * k / b.trailN)), 1.2f);
            prev = q; has = true;
        }
    }
    if (!real) DropLine(b.pos);
    ImVec2 c = pr.P(b.pos);
    if (b.type == bodies::Hole) {
        // дыра-тело: чёрный круг с горячим краем, как главная
        float rp = std::fmax(b.radius * pr.scale, 4.0f);
        dl->AddCircleFilled(c, rp, IM_COL32(0, 0, 0, 255), 24);
        dl->AddCircle(c, rp, IM_COL32(225, 225, 220, 220), 24, 1.0f);
        if (idx == s->bodySel) dl->AddCircle(c, rp + 4.0f, IM_COL32(255, 255, 255, 150), 24, 1.0f);
        dots.push_back({c, idx, rp});
        Label(c, rp, b.name, !real || idx == s->bodySel);
        return;
    }
    if (b.type == bodies::Pulsar || b.type == bodies::Magnetar) {
        float sp[3], mg[3];
        bodies::Axes(b, sp, mg);
        float L = 0.35f * b.beamLen;
        for (int sg = -1; sg <= 1; sg += 2) {
            ImVec2 e = pr.P((float)b.pos[0] + sg * L * mg[0], (float)b.pos[1] + sg * L * mg[1], (float)b.pos[2] + sg * L * mg[2]);
            dl->AddLine(c, e, BodyCol(b, 150), 2.0f);
        }
    }
    float rp;
    if (real) {
        // точка: размер по логарифму радиуса, без ореола; спутники, чья орбита
        // меньше пары пикселей, не рисуем вовсе
        int pp = par[idx];
        if (pp >= 0 && s->bodies[pp].type == bodies::Planet) {
            double d2 = 0; for (int k = 0; k < 3; k++) d2 += (b.pos[k] - s->bodies[pp].pos[k]) * (b.pos[k] - s->bodies[pp].pos[k]);
            if (std::sqrt(d2) * pr.scale < 5.0 && idx != s->bodySel) return;
        }
        rp = std::fmax(b.radius * pr.scale, 1.5f + 0.9f * std::log10(std::fmax(b.radius * 1000.0f, 10.0f)) - 1.0f);
        dl->AddCircleFilled(c, rp, BodyCol(b, 235), 16);
    } else {
        rp = std::fmax(b.radius * pr.scale, 3.5f);
        dl->AddCircleFilled(c, rp + 2.5f, BodyCol(b, 50), 20);
        dl->AddCircleFilled(c, rp, BodyCol(b, 255), 20);
    }
    if (idx == s->bodySel) dl->AddCircle(c, rp + 4.0f, IM_COL32(255, 255, 255, 150), 24, 1.0f);
    dots.push_back({c, idx, rp});
    if (s->bodies.size() <= 5 || real) Label(c, rp, b.name, !real || idx == s->bodySel);
}

// Звезда-донор: орбита вокруг центра масс, контур полости Роша (капля к L1)
// в плоскости орбиты и струя газа до диска.
void MapPanel::DrawDonor() {
    star::Derived d = star::Compute(*s, true);
    float ph = s->starPhase;
    auto W3 = [&](float x, float y, float z) {
        float p[3] = {x, y, z}, w[3];
        StarUnrot(ph, p, w);
        for (int i = 0; i < 3; i++) w[i] += h1[i];
        return pr.P(w);
    };
    ImU32 cs = KelvinCol(s->starTemp, 255), cGlow = KelvinCol(s->starTemp, 60);

    // орбита звезды вокруг общего центра масс
    {
        ImVec2 pts[65];
        float R = d.a - d.xcm;
        for (int k = 0; k <= 64; k++) {
            float a = 6.2831853f * k / 64;
            pts[k] = W3(d.xcm + R * std::cos(a), 0.0f, R * std::sin(a));
        }
        dl->AddPolyline(pts, 65, KelvinCol(s->starTemp, 70), 0, 1.0f);
    }
    // струя: точки во вращающейся системе
    if (d.flow > 0.0f) {
        ImVec2 pts[star::kStreamPts];
        for (int k = 0; k < star::kStreamPts; k++) pts[k] = W3(d.stream[k][0], d.stream[k][1], d.stream[k][2]);
        dl->AddPolyline(pts, star::kStreamPts, KelvinCol(s->starTemp, (int)(60 + 140 * d.flow)), 0, 2.0f);
    }
    float c0[3] = {d.a, 0, 0}, cw[3];
    StarUnrot(ph, c0, cw);
    for (int i = 0; i < 3; i++) cw[i] += h1[i];
    DropLine(cw);

    // контур поверхности в плоскости орбиты: по каждому направлению ищем, где
    // потенциал Роша доходит до поверхностного; к дыре не дальше L1
    const int K = 64;
    ImVec2 pts[K];
    for (int k = 0; k < K; k++) {
        double a = 6.283185307 * k / K, dx = std::cos(a), dz = std::sin(a);
        double hi = d.bound;
        if (dx < -1e-6) hi = std::fmin(hi, (d.a - d.xL1) / -dx);
        double lo = 0.0;
        for (int it = 0; it < 30; it++) {
            double m = 0.5 * (lo + hi);
            if (star::Phi(d, {d.a + m * dx, 0.0, m * dz}) < d.phiSurf) lo = m; else hi = m;
        }
        pts[k] = W3((float)(d.a + lo * dx), 0.0f, (float)(lo * dz));
    }
    // сквозь крошечную звезду на большой карте всё равно видна точка
    ImVec2 c = pr.P(cw);
    float rp = d.rPole * pr.scale;
    if (rp < 3.5f) {
        dl->AddCircleFilled(c, 6.0f, cGlow, 16);
        dl->AddCircleFilled(c, 3.5f, cs, 16);
        rp = 3.5f;
    } else {
        dl->AddConvexPolyFilled(pts, K, cGlow);
        for (int k = 0; k < K; k++) pts[k] = ImVec2(c.x + (pts[k].x - c.x) * 0.92f, c.y + (pts[k].y - c.y) * 0.92f);
        dl->AddConvexPolyFilled(pts, K, cs);
    }
    char name[48];
    if (s->starLife < 0.999f) std::snprintf(name, sizeof(name), u8"звезда %.0f%%", 100.0f * s->starLife);
    else std::snprintf(name, sizeof(name), u8"звезда");
    Label(c, rp, name, true);
}

// Звезда, брошенная в дыру: остаток звезды и струя кусков газа.
void MapPanel::DrawTde() {
    const tde::Sim& g = tde::G();
    // струя: соседние живые куски соединяем, на разрывах линию рвём
    ImVec2 prev; bool has = false; double lp[3] = {0, 0, 0};
    for (int i = 0; i < (int)g.p.size(); i += 2) {
        const tde::Piece& q = g.p[i];
        if (!q.alive || !q.free) { has = false; continue; }
        double w[3] = {q.x[0] + h1[0], q.x[1] + h1[1], q.x[2] + h1[2]};
        ImVec2 c = pr.P(w);
        double jump = std::sqrt((w[0] - lp[0]) * (w[0] - lp[0]) + (w[1] - lp[1]) * (w[1] - lp[1]) + (w[2] - lp[2]) * (w[2] - lp[2]));
        if (has && jump < 0.15 * ext) dl->AddLine(prev, c, KelvinCol(std::fmax(q.T, 2500.0f), q.shocked ? 170 : 120), 1.6f);
        prev = c; has = true;
        for (int k = 0; k < 3; k++) lp[k] = w[k];
    }
    if (g.starFade < 0.03f) return;
    double w[3] = {g.sx[0] + h1[0], g.sx[1] + h1[1], g.sx[2] + h1[2]};
    if (!real) DropLine(w);
    ImVec2 c = pr.P(w);
    int al = (int)(255 * std::fmin(g.starFade, 1.0f));
    float rp = std::fmax(g.ghostR * std::sqrt(std::fmax(g.stretch, 1.0f)) * pr.scale, 3.5f);
    dl->AddCircleFilled(c, rp + 2.5f, KelvinCol(s->starTemp, al / 5), 20);
    dl->AddCircleFilled(c, rp, KelvinCol(s->starTemp, al), 20);
    Label(c, rp, u8"звезда", true);
}

// камера и её обзор (по горизонтали)
void MapPanel::DrawCamera() {
    ImVec2 c = pr.P(s->camPos);
    float L = 0.16f * ext;
    float fx = s->camFwd[0], fz = s->camFwd[2], fy = s->camFwd[1];
    float ca = std::cos(0.5f * s->fovDeg * 0.01745329f), sa = std::sin(0.5f * s->fovDeg * 0.01745329f);
    float lx = fx * ca - fz * sa, lz = fx * sa + fz * ca, rx = fx * ca + fz * sa, rz = -fx * sa + fz * ca;
    ImVec2 l = pr.P(s->camPos[0] + L * lx, s->camPos[1] + L * fy, s->camPos[2] + L * lz);
    ImVec2 r = pr.P(s->camPos[0] + L * rx, s->camPos[1] + L * fy, s->camPos[2] + L * rz);
    dl->AddTriangleFilled(c, l, r, IM_COL32(255, 255, 255, 35));
    dl->AddLine(c, l, IM_COL32(255, 255, 255, 110));
    dl->AddLine(c, r, IM_COL32(255, 255, 255, 110));
    if (!real) DropLine(s->camPos);
    dl->AddCircleFilled(c, real ? 3.0f : 4.0f, IM_COL32(255, 255, 255, 255), 12);
}

// камера за краем карты - стрелка у края
void MapPanel::DrawEdgeArrow() {
    ImVec2 c = pr.P(s->camPos);
    if (c.x >= o.x && c.x <= o.x + W && c.y >= o.y && c.y <= o.y + H) return;
    float dx = c.x - pr.c.x, dy = c.y - pr.c.y, l = std::sqrt(dx * dx + dy * dy) + 1e-3f;
    ImVec2 tip(pr.c.x + dx / l * (0.42f * H), pr.c.y + dy / l * (0.42f * H));
    ImVec2 b1(tip.x - dx / l * 12 - dy / l * 6, tip.y - dy / l * 12 + dx / l * 6);
    ImVec2 b2(tip.x - dx / l * 12 + dy / l * 6, tip.y - dy / l * 12 - dx / l * 6);
    dl->AddTriangleFilled(tip, b1, b2, IM_COL32(255, 255, 255, 160));
}

// щелчок по телу на карте: выбрать его и поставить в центр карты
void MapPanel::PickBody() {
    if (!real || s->placeType >= 0 || !ImGui::IsItemHovered() || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
    ImVec2 m = ImGui::GetIO().MousePos;
    int hit = -1; float bd2 = 1e9f;
    for (const Dot& d : dots) {
        float dx = m.x - d.c.x, dy = m.y - d.c.y, r = std::fmax(d.r, 6.0f);
        if (dx * dx + dy * dy < r * r && dx * dx + dy * dy < bd2) { bd2 = dx * dx + dy * dy; hit = d.idx; }
    }
    if (hit >= 0) { s->bodySel = hit; s->mapCenter = bodies::Emits(s->bodies[hit]) ? -1 : hit; s->mapZoom = 1.0f; }
}

void MapPanel::DrawCaptions() {
    const ImU32 cText = IM_COL32(200, 205, 215, 190);
    char t[96];
    if (s->tessBlend > 0.5f) std::snprintf(t, sizeof(t), u8"камера: за сингулярностью");
    else if (s->bhOn) std::snprintf(t, sizeof(t), u8"камера: r = %.1f Rs", s->readR / (2.0f * m1));
    else if (real) {
        double au = camR / bodies::kAU;
        if (au >= 0.01) std::snprintf(t, sizeof(t), u8"камера: %.2f а.е. от центра", au);
        else std::snprintf(t, sizeof(t), u8"камера: %.0f тыс. км от центра", camR);
    }
    else std::snprintf(t, sizeof(t), u8"камера: %.1f от центра", camR);
    dl->AddText(ImVec2(o.x + 10, o.y + H - 20), cText, t);
    const char* hint = s->mapFollow ? u8"тянуть - повернуть" : u8"двойной щелчок - за камерой";
    dl->AddText(ImVec2(o.x + W - 10 - ImGui::CalcTextSize(hint).x, o.y + H - 20), IM_COL32(200, 205, 215, 110), hint);
    if (!real) {
        DrawLegend();
        dl->AddText(ImVec2(o.x + 10, o.y + 8), IM_COL32(200, 205, 215, 150), u8"кривизна, радиусы в Rs");
        return;
    }
    // линейка масштаба: круглое число а.е. или км, около четверти ширины
    double want = 0.25 * W / pr.scale;
    double au = want / bodies::kAU;
    char lab[48]; double len;
    if (au >= 0.05) {
        double p10 = std::pow(10.0, std::floor(std::log10(au)));
        double v = au / p10 >= 5 ? 5 * p10 : (au / p10 >= 2 ? 2 * p10 : p10);
        len = v * bodies::kAU; std::snprintf(lab, sizeof(lab), u8"%g а.е.", v);
    } else {
        double km = want * 1000.0, p10 = std::pow(10.0, std::floor(std::log10(km)));
        double v = km / p10 >= 5 ? 5 * p10 : (km / p10 >= 2 ? 2 * p10 : p10);
        len = v / 1000.0; std::snprintf(lab, sizeof(lab), u8"%g тыс. км", v / 1000.0);
    }
    float x0 = o.x + 12, y0b = o.y + H - 36, x1 = x0 + (float)(len * pr.scale);
    dl->AddLine(ImVec2(x0, y0b), ImVec2(x1, y0b), IM_COL32(200, 205, 215, 150));
    dl->AddLine(ImVec2(x0, y0b - 3), ImVec2(x0, y0b + 3), IM_COL32(200, 205, 215, 150));
    dl->AddLine(ImVec2(x1, y0b - 3), ImVec2(x1, y0b + 3), IM_COL32(200, 205, 215, 150));
    dl->AddText(ImVec2(x1 + 6, y0b - 7), IM_COL32(200, 205, 215, 150), lab);
    const char* cn = mapC >= 0 ? s->bodies[mapC].name : "";
    char hd[80]; std::snprintf(hd, sizeof(hd), u8"система: %s", cn);
    dl->AddText(ImVec2(o.x + 10, o.y + 8), IM_COL32(200, 205, 215, 150), hd);
}

// Расстановка: щелчок по карте ставит тело выбранного типа на плоскость карты
// (плоскость диска, в реальном масштабе - плоскость центра карты). Если тянуть,
// стрелка задаёт скорость: её длина в четверть карты - скорость круговой орбиты.
void MapPanel::HandlePlace() {
    if (s->placeType < 0) { placing = false; return; }
    ImGuiIO& io = ImGui::GetIO();
    double Y = real ? pr.o3[1] : 0.0;
    bool hov = io.MousePos.x >= o.x && io.MousePos.x < o.x + W && io.MousePos.y >= o.y && io.MousePos.y < o.y + H;
    if (!placing && hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (pr.Unproject(io.MousePos, Y, placePos)) { placing = true; placeFrom = io.MousePos; }
    }
    if (!placing || !ImGui::IsMouseReleased(ImGuiMouseButton_Left)) return;
    placing = false;
    if ((int)s->bodies.size() >= bodies::kMax) return;
    Body b = bodies::MakeAt(*s, s->placeType, placePos);
    s->bodies.push_back(b);
    Body& nb = s->bodies.back();
    int me = (int)s->bodies.size() - 1;
    double vc[3];
    bodies::CircularVelocity(*s, nb.pos, me, vc);
    double end[3];
    float drag = std::hypot(io.MousePos.x - placeFrom.x, io.MousePos.y - placeFrom.y);
    if (drag > 6.0f && pr.Unproject(io.MousePos, Y, end)) {
        // скорость по стрелке относительно того, кто здесь сильнее тянет
        double ap[3], av[3], am = 0; bool hole = false;
        bodies::Dominant(*s, nb.pos, me, ap, av, am, hole);
        double vcl = 0, dl2 = 0, d[3];
        for (int k = 0; k < 3; k++) { double rel = vc[k] - av[k]; vcl += rel * rel; d[k] = end[k] - nb.pos[k]; dl2 += d[k] * d[k]; }
        vcl = std::sqrt(vcl);
        double k = vcl / (0.25 * ext);
        for (int j = 0; j < 3; j++) nb.vel[j] = av[j] + d[j] * k;
    } else for (int j = 0; j < 3; j++) nb.vel[j] = vc[j];
    s->bodySel = me;
}

void MapPanel::DrawPlace() {
    if (s->placeType < 0) return;
    ImGuiIO& io = ImGui::GetIO();
    if (placing) {
        ImVec2 a = pr.P(placePos);
        dl->AddCircleFilled(a, 4.0f, IM_COL32(255, 255, 255, 200), 12);
        ImVec2 b = io.MousePos;
        float L = std::hypot(b.x - a.x, b.y - a.y);
        if (L > 6.0f) {
            dl->AddLine(a, b, IM_COL32(120, 190, 255, 230), 2.0f);
            float ux = (b.x - a.x) / L, uy = (b.y - a.y) / L;
            dl->AddTriangleFilled(b, ImVec2(b.x - 9 * ux + 5 * uy, b.y - 9 * uy - 5 * ux), ImVec2(b.x - 9 * ux - 5 * uy, b.y - 9 * uy + 5 * ux), IM_COL32(120, 190, 255, 230));
        }
    }
    char t[160];
    std::snprintf(t, sizeof(t), u8"ставим: %s - щелчок по карте, тянуть - скорость; правая кнопка - выход", bodies::TypeName(s->placeType));
    dl->AddText(ImVec2(o.x + 10, o.y + H - 40), IM_COL32(190, 215, 255, 230), t);
}
