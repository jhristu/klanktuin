// Road projection and race structure adapted from
// PartiallyFrozen/tilt-a-tron (games/racer/racer.c and tools/make_sprites.py).
// Distributed under LICENSE.upstream.
#include "grand_prix.h"
#include "pixel_ui.h"
#include "content.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace kt {
namespace {
using wc::Gfx;
using wc::rgb;
using wc::Color;
constexpr int CX = Gfx::CX, Horizon = 190;
constexpr float Segment = 200, RoadHalf = 2200, CameraHeight = 1000, Depth = 0.84f;
constexpr float PlayerZ = CameraHeight * Depth;
constexpr float MaxSpeed = 8800;
constexpr float SpinTime = 1.05f, BoostTime = 1.5f;
enum class Surface { Turbo, Oil };
struct RoadMark { int start, length; float lane; Surface surface; };
constexpr RoadMark Marks[] = {
    {164, 10, 0, Surface::Turbo}, {270, 7, -0.55f, Surface::Oil},
    {365, 10, 0.55f, Surface::Turbo}, {465, 7, 0, Surface::Oil},
    {555, 10, -0.55f, Surface::Turbo}
};
constexpr float LaneLimit = 1.32f, CarHalfWidth = 0.15f;
constexpr float ShoulderEdge = 1.19f;
constexpr int DrawDistance = 84;
constexpr auto Ink = seaside::ink, White = seaside::cream;
constexpr auto Steel = rgb(65, 81, 92), Smoke = rgb(156, 181, 185);
constexpr auto Gold = seaside::sun, Mint = seaside::glass, Red = seaside::coral;

struct Ramp { Color shade, base, light; };
constexpr Ramp Liveries[] = {
    {rgb(32, 63, 130), rgb(47, 105, 207), rgb(127, 197, 250)},
    {rgb(143, 79, 32), rgb(232, 158, 47), rgb(255, 224, 120)},
    {rgb(30, 94, 79), rgb(59, 169, 116), rgb(146, 232, 156)},
    {rgb(83, 55, 125), rgb(154, 98, 199), rgb(218, 172, 245)},
    {rgb(141, 65, 36), rgb(227, 119, 62), rgb(255, 188, 120)},
    {rgb(125, 35, 50), rgb(219, 58, 60), rgb(255, 126, 95)},
};

uint32_t nextRandom(uint32_t &seed) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

// Narrow the frame's contact window to the time spent overlapping on one axis.
bool overlap(float offset, float velocity, float reach, float &enter, float &leave) {
    if (velocity == 0) return std::abs(offset) < reach;
    const float t0 = (-reach - offset) / velocity;
    const float t1 = (reach - offset) / velocity;
    enter = std::max(enter, std::min(t0, t1));
    leave = std::min(leave, std::max(t0, t1));
    return enter < leave;
}

void span(Gfx &g, int y, float from, float to, Color color) {
    if (to <= 0 || from >= Gfx::W) return;
    const int left = int(std::lround(from)), right = int(std::lround(to));
    if (left < right) g.hline(left, y, right - left, color);
}

void roadEdges(Gfx &g, int y, float x, float outer, float inner, Color color) {
    span(g, y, x - outer, x - inner, color);
    span(g, y, x + inner, x + outer, color);
}

void drawMark(Gfx &g, int y, float x, float w, Surface surface, float t) {
    if (surface == Surface::Turbo) {
        span(g, y, x-w, x+w, rgb(255, 171, 13));
        span(g, y, x-w*0.91f, x+w*0.91f, rgb(255, 232, 46));
        // Three forward chevrons, evaluated in road space.
        const float row = (1-t)*3;
        const float edge = (row-int(row))*1.6f;
        roadEdges(g, y, x, w*std::min(0.82f, edge), w*std::max(0.0f, edge-0.65f), Ink);
    } else {
        const float v = 2*t-1;
        const float r = w*std::sqrt(std::max(0.0f, 1-v*v));
        x += w*(t < 0.32f ? -0.14f : t > 0.69f ? 0.12f : 0);
        span(g, y, x-r, x+r, rgb(12, 12, 26));
        span(g, y, x-r*0.82f, x+r*0.78f, rgb(39, 28, 64));
        if (t > 0.48f && t < 0.85f)
            span(g, y, x-r*0.78f, x-r*0.48f, rgb(132, 182, 232));
        if (t > 0.18f && t < 0.36f)
            span(g, y, x+r*0.18f, x+r*0.68f, rgb(187, 109, 207));
    }
}

struct Point { int x, y; };

// Fill a projected face with one whole-pixel span per row.
template <std::size_t N>
void fillFace(Gfx &g, const Point (&screen)[N], Color color) {
    int top = Gfx::H, bottom = 0;
    for (const auto &point : screen) {
        top = std::min(top, point.y);
        bottom = std::max(bottom, point.y);
    }
    for (int row = std::max(0, top); row < std::min(Gfx::H, bottom); ++row) {
        int left = Gfx::W, right = 0;
        for (std::size_t i = 0; i < N; ++i) {
            auto a = screen[i], b = screen[(i + 1) % N];
            if (a.y > b.y) std::swap(a, b);
            if (row < a.y || row >= b.y) continue;
            const int edge = a.x + (row - a.y) * (b.x - a.x) / (b.y - a.y);
            left = std::min(left, edge);
            right = std::max(right, edge);
        }
        if (left < right) g.hline(left, row, right - left, color);
    }
}

struct Shape {
    Gfx &g;
    float x, y, scale;

    template <std::size_t N>
    void face(const Point (&points)[N], Color color) const {
        Point screen[N];
        for (std::size_t i = 0; i < N; ++i) {
            const auto [u, v] = points[i];
            screen[i] = {int(std::lround(x + u * scale)), int(std::lround(y + v * scale))};
        }
        fillFace(g, screen, color);
    }

    void box(int left, int top, int right, int bottom, Color color) const {
        const int x0 = int(std::lround(x + left * scale)), x1 = int(std::lround(x + right * scale));
        const int y0 = int(std::lround(y + top * scale)), y1 = int(std::lround(y + bottom * scale));
        g.fillRect(x0, y0, x1 - x0, y1 - y0, color);
    }
};

struct CarPoint { int x, y, depth = 0; };

struct CarView {
    Shape shape;
    float sine, cosine;

    template <std::size_t N>
    void face(const CarPoint (&points)[N], Color color, int plane = 0) const {
        Point screen[N];
        for (std::size_t i = 0; i < N; ++i) {
            const auto [u, v, offset] = points[i];
            const int depth = plane + offset;
            // v already includes the chase camera's pitch at zero yaw. Apply
            // just the change in depth caused by rotating around the vertical axis.
            const float rotatedX = u * cosine + depth * sine;
            const float depthChange = depth * (cosine - 1) - u * sine;
            screen[i] = {int(std::lround(shape.x + rotatedX * shape.scale)),
                         int(std::lround(shape.y + (v - 0.32f * depthChange) * shape.scale))};
        }
        fillFace(shape.g, screen, color);
    }

    void box(int left, int top, int right, int bottom, Color color, int plane = 0) const {
        if (sine == 0 && cosine > 0) {
            shape.box(left, top, right, bottom, color);
        } else {
            face({{left,top}, {right,top}, {right,bottom}, {left,bottom}}, color, plane);
        }
    }
};

void cockpit(const CarView &shape, const Ramp &paint);
void spoiler(const CarView &shape, const Ramp &paint, float wing);
void diffuser(const CarView &shape);

void car(Gfx &g, float x, float bottom, float width, int livery, float yaw = 0,
         float wing = 0) {
    if (x + width < 0 || x - width >= Gfx::W || bottom - width * 0.63f >= Gfx::H) return;
    const auto &paint = Liveries[livery];
    if (width < 14) {
        g.fillRect(int(x - width / 2), int(bottom - width / 3), int(width), 2, paint.light);
        g.fillRect(int(x - width / 2), int(bottom - width / 3) + 2, int(width), 2, Ink);
        return;
    }
    const CarView shape{{g, x, bottom, width / 64}, std::sin(yaw), std::cos(yaw)};
    const int side = yaw < 0 ? -1 : 1;
    constexpr int RearAxle = 4, Engine = 16, Cockpit = 28, FrontAxle = 56;
    shape.face({{-34,-2}, {-26,-7,16}, {24,-7,16}, {36,-2}, {29,2}, {-28,2}}, rgb(31, 35, 44));
    shape.box(-24, -26, 24, -23, Steel, FrontAxle);
    for (int wheel : {-24, 24}) {
        shape.face({{wheel-4,-28}, {wheel-2,-30}, {wheel+2,-30}, {wheel+4,-27},
                    {wheel+4,-20}, {wheel+2,-18}, {wheel-2,-18}, {wheel-4,-21}}, Ink, FrontAxle);
        shape.box(wheel - 2, -27, wheel + 2, -22, Steel, FrontAxle);
    }
    if (yaw != 0) {
        // The side wall has no visible width in the straight-on view.
        const int edge = side * 18;
        shape.face({{edge,-17,8}, {edge,-23,41}, {edge,-20,47},
                    {edge,-14,38}, {edge,-9,10}}, side < 0 ? paint.base : paint.shade);
        shape.face({{edge,-17,8}, {edge,-23,41}, {edge,-20,47}, {edge,-15,14}}, paint.light);
    }
    for (int t : {-32, 17}) {
        if (yaw != 0) {
            const int edge = t + (side > 0 ? 15 : 0);
            shape.face({{edge,-17}, {edge,-23,18}, {edge,-21,23}, {edge,-11,23},
                        {edge,-6,16}, {edge,-3}}, rgb(38, 45, 54), RearAxle);
        }
        shape.face({{t,-17}, {t+3,-21}, {t+13,-21}, {t+15,-17},
                    {t+15,-3}, {t+12,0}, {t+2,0}, {t,-3}}, Ink, RearAxle);
        shape.box(t + 2, -17, t + 5, -4, rgb(60, 66, 77), RearAxle);
        shape.box(t + 5, -19, t + 12, -16, Steel, RearAxle);
        shape.box(t + 10, -15, t + 12, -4, rgb(38, 45, 54), RearAxle);
    }
    shape.face({{-26,-23}, {-15,-20}, {15,-20}, {26,-23}, {24,-14}, {-24,-14}}, Steel, RearAxle);
    shape.face({{-19,-12,RearAxle}, {-16,-21,Engine}, {-8,-24,Engine}, {-5,-30,Cockpit}, {5,-30,Cockpit},
                {8,-24,Engine}, {16,-21,Engine}, {19,-12,RearAxle}, {13,-4}, {-13,-4}}, paint.base);
    shape.face({{-19,-12,RearAxle}, {-16,-21,Engine}, {-6,-23,Engine}, {-10,-14,RearAxle}}, paint.light);
    shape.face({{8,-24,Engine}, {16,-21,Engine}, {19,-12,RearAxle}, {12,-7}, {10,-16,RearAxle}}, paint.shade);
    cockpit(shape, paint);
    spoiler(shape, paint, wing);
    diffuser(shape);
}

void cockpit(const CarView &shape, const Ramp &paint) {
    constexpr int Cockpit = 28;
    shape.face({{-7,-25}, {-6,-35}, {-3,-39}, {3,-39}, {7,-35}, {8,-25}}, Ink, Cockpit);
    shape.face({{-5,-35}, {-3,-38}, {3,-38}, {5,-35}}, paint.light, Cockpit);
    shape.box(-5, -35, 4, -33, Smoke, Cockpit);
}

void spoiler(const CarView &shape, const Ramp &paint, float wing) {
    // Fold the wing down to a single bright edge under boost.
    const int lift = int(std::lround(wing*4));
    shape.box(-22, -21, -19, -16, Steel);
    shape.box(19, -21, 22, -16, Ink);
    if (shape.sine != 0) {
        const int side = shape.sine < 0 ? -1 : 1;
        const int tip = side * 26;
        const int farTip = side * 23;
        shape.face({{tip,-21+lift}, {farTip,-24+lift,13}, {farTip,-20,13}, {tip,-17}}, paint.base);
    }
    shape.face({{-26,-21+lift}, {-23,-24+lift,13}, {23,-24+lift,13}, {26,-21+lift}}, paint.light);
    shape.box(-26, -21+lift, 26, -17, paint.shade);
    if (lift < 2) {
        shape.box(-20, -20+lift, 20, -18, paint.base);
        for (int xMark : {-15, 8}) shape.box(xMark, -20+lift, xMark + 7, -18, White);
    } else shape.box(-26, -18, 26, -16, Gold);
}

void diffuser(const CarView &shape) {
    shape.face({{-18,-10}, {-13,-14}, {13,-14}, {18,-10}, {14,-5}, {-14,-5}}, Ink);
    shape.box(-12, -12, 12, -10, Steel);
    shape.box(-4, -10, 4, -7, Red);
    shape.box(-2, -10, 2, -9, White);
    for (int xFin : {-9, -4, 3, 8}) shape.box(xFin, -6, xFin + 1, -3, Steel);
}

void turboRush(Gfx &g, float elapsed, float strength) {
    // Rays accelerate away from the vanishing point. Leave the racing line clear.
    for (int side : {-1, 1}) {
        for (int i = 0; i < 13; ++i) {
            const float phase = elapsed * (2.4f + 0.3f*(i%4)) + i*0.618f + side*0.23f + 1;
            const float t = phase - int(phase);
            const int near = 97 + int(153*t*t);
            const int far = near + int((20 + 51*t)*strength);
            const float slope = -0.5f + i*0.155f;
            const int y = Horizon + int(far*slope);
            fillFace(g, {{CX + side*near, Horizon + int(near*slope)},
                         {CX + side*far, y-2}, {CX + side*far, y+2}}, i%3 ? White : Gold);
        }
    }
}

void spinOut(Gfx &g, float t, int direction, int livery) {
    // A quick breakaway, a broad sideways slide, then a short countersteer.
    const float arc = std::sin(3.141593f*t);
    const float slide = direction * arc * std::cos(4.4f*t);
    const int cx = CX + int(54*slide), cy = Horizon + CX - 20 - int(14*arc);
    const float yaw = direction * 6.283185f * (t + 0.12f*arc);
    const float s = std::sin(yaw), c = std::cos(yaw);
    const auto &paint = Liveries[livery];
    for (int side : {-1, 1}) {
        int last = cx + side*42;
        for (int y=cy; y<Gfx::H; y+=3) {
            const float offset = (y-cy)*0.024f;
            const int x = cx + side*42 + int(arc*44*std::sin(offset-direction*3*t));
            span(g, y, std::min(last,x)-5, std::max(last,x)+5, Ink);
            g.fillRect(x-5,y+1,10,2,Ink);
            last = x;
        }
        for (int i=0; i<5; ++i) {
            const float age = 2*t + i/5.0f;
            const float p = age-int(age);
            const int x = cx + side*int(50 + 68*p), y = cy - int(24*p) + (i%3)*5;
            const int radius = int(arc*(13-9*p));
            if (radius < 2) continue;
            pixelui::chamfer(g,x-radius,y-radius,2*radius,2*radius,radius/2,Smoke);
            g.hline(x-radius/2,y-radius+1,radius,White);
        }
    }
    // Keep the chase camera's scale and rotate around the cockpit, 28 units
    // ahead of the rear wing. Use the regular car for the entry and recovery.
    constexpr float scale = 142.0f/64;
    const float x = cx - 28*scale*s, bottom = cy + 9*scale*c;
    if (c > 0.95f) {
        car(g,x,bottom,142,livery,std::atan2(s,c));
        return;
    }
    const CarView view{{g,x,bottom,scale},s,c};
    const int side = s < 0 ? -1 : 1;
    view.face({{-30,1}, {30,1}, {29,-18,60}, {19,-22,69}, {-19,-22,69}, {-29,-18,60}},
              rgb(31,35,44));
    // Tyre tread faces the camera, with a faceted sidewall exposed as it turns.
    const auto tyre = [&](int sign, bool front) {
        const int u = sign*24, z = front ? 55 : 9, v = front ? -26 : -12;
        const int r = front ? 8 : 10, w = front ? 6 : 8;
        const int edge = u + side*w;
        const int dz = c < 0 ? r : -r;
        const int y = v - dz/3;
        view.face({{u-w,y-r+3},{u-w+3,y-r},{u+w-3,y-r},{u+w,y-r+3},
                   {u+w,y+r-3},{u+w-3,y+r},{u-w+3,y+r},{u-w,y+r-3}},Ink,z+dz);
        view.box(u-w+2,y-r+4,u-w+5,y+r-3,rgb(60,66,77),z+dz);
        view.box(u-w+4,y-r+2,u+w-3,y-r+4,Steel,z+dz);
        view.face({{edge,v-r+5,-r},{edge,v-r+1,-5},{edge,v-r-2,5},{edge,v-r+1,r},
                   {edge,v+r-7,r},{edge,v+r-2,5},{edge,v+r+1,-5},{edge,v+r-1,-r}},Ink,z);
        view.face({{edge,v-3,-5},{edge,v-6,1},{edge,v-4,5},{edge,v+2,5},
                   {edge,v+5,-1},{edge,v+4,-5}},Steel,z);
        view.face({{edge,v-2,-2},{edge,v-3,2},{edge,v+1,2},{edge,v+2,-2}},Ink,z);
    };
    const auto nose = [&] {
        view.face({{-12,-27,34},{12,-27,34},{5,-28,68},{-5,-28,68}},paint.base);
        view.face({{-5,-28,68},{5,-28,68},{5,-25,68},{-5,-25,68}},paint.shade);
        view.face({{-3,-27,34},{3,-27,34},{2,-28,68},{-2,-28,68}},White);
        view.face({{-27,-25,62},{27,-25,62},{29,-27,71},{-29,-27,71}},paint.light);
        view.box(-29,-27,29,-23,paint.shade,71);
    };
    tyre(-side,false);
    tyre(-side,true);
    if (c < 0) spoiler(view,paint,0);
    else nose();
    const int edge = side*18;
    view.face({{-18,-16,6},{18,-16,6},{18,-26,39},{-18,-26,39}},paint.base);
    view.face({{edge,-16,6},{edge,-26,39},{edge,-23,46},{edge,-17,46},
               {edge,-7,8}},paint.shade);
    view.face({{edge,-16,6},{edge,-26,39},{edge,-23,46},{edge,-12,12}},paint.base);
    view.face({{edge,-16,6},{edge,-26,39},{edge,-24,39},{edge,-14,6}},paint.light);
    view.face({{-18,-16,6},{-7,-30,28},{7,-30,28},{18,-16,6},{13,-4},{-13,-4}},paint.base);
    view.face({{-18,-16,6},{-7,-30,28},{-4,-28,28},{-11,-13,6}},paint.light);
    const float hx = x + 28*scale*s, hy = bottom - 9*scale*(c-1);
    cockpit({{g,hx,hy,scale},0,1},paint);
    if (c >= 0) diffuser(view);
    tyre(side,false);
    tyre(side,true);
    if (c >= 0) spoiler(view,paint,0);
    else nose();
}

int wrap(int x, int period) { return (x % period + period) % period; }

struct Ridge {
    int step;
    int heights[16];
    Ramp rock;
    Color cap, capShade;
    int snowline, seam;
};

// The slope of each profile segment determines which facet sees the key.
// All seams and canopy cuts are in layer coordinates, so they scroll with the rock.
void ridge(Gfx &g, const Ridge &layer, int scroll) {
    for (int x = 0; x < Gfx::W; x += 2) {
        const int u = wrap(x + scroll, layer.step * 16);
        const int index = u / layer.step, t = u % layer.step;
        const int a = layer.heights[index], b = layer.heights[(index + 1) % 16];
        const int h = a + (b - a) * t / layer.step;
        const int top = Horizon - h;
        const bool lit = b > a, flat = std::abs(b - a) < 6;
        g.fillRect(x, top, 2, h, flat ? layer.rock.base : lit ? layer.rock.light : layer.rock.shade);
        if (layer.snowline) {
            const int cut = layer.snowline + (u / 4 % 7) + t / 4;
            g.fillRect(x, top, 2, h - cut, lit ? layer.cap : layer.capShade);
        } else if (layer.seam && h > layer.seam) {
            const int seam = Horizon - layer.seam + (u / 24) % 3;
            g.fillRect(x, seam, 2, 3, lit ? layer.cap : layer.capShade);
            if (top < seam - 17)
                g.fillRect(x, seam - 17, 2, 2, lit ? layer.cap : layer.capShade);
        } else if (!layer.seam) {
            const int crown = (u / 3 % 5 + index) % 5;
            g.fillRect(x, top - crown, 2, crown + 3, lit ? layer.cap : layer.capShade);
        }
    }
}

struct Scenery {
    Color sky[8], cloud, cloudShade, disc, discShade;
    int discX, discY, discRadius;
    Ridge far, mid;
    Ramp ground;
    Color shoulder, haze, shadow, asphalt, rubber;
};

constexpr Scenery Pine{
    {rgb(29,72,97), rgb(42,95,116), rgb(60,120,133), rgb(82,146,150),
     rgb(112,170,163), rgb(144,190,173), rgb(181,205,177), rgb(217,215,179)},
    rgb(231,227,195), rgb(161,193,177), rgb(255,224,151), rgb(245,191,129), 137, 111, 33,
    {36, {55,74,92,79,61,72,102,87,73,56,62,81,69,106,82,63},
     {rgb(91,136,137), rgb(112,151,145), rgb(138,171,153)}, rgb(153,181,160), rgb(103,147,143), 0, 44},
    {29, {27,41,53,43,35,22,32,49,42,30,24,46,57,38,33,23},
     {rgb(30,78,79), rgb(44,100,94), rgb(56,116,100)}, rgb(69,130,105), rgb(36,91,85), 0, 0},
    {rgb(52,97,73), rgb(69,122,79), rgb(104,145,86)}, rgb(151,152,105),
    rgb(91,115,111), rgb(32,75,64), rgb(62,72,81), rgb(52,63,73)
};
constexpr Scenery Canyon{
    {rgb(67,49,91), rgb(94,56,101), rgb(128,67,108), rgb(165,80,109),
     rgb(199,99,110), rgb(226,129,114), rgb(242,157,120), rgb(248,188,135)},
    rgb(255,193,145), rgb(213,125,120), rgb(255,228,158), rgb(255,190,118), 317, 108, 40,
    {39, {44,90,92,86,54,30,48,75,76,45,38,59,103,103,91,52},
     {rgb(144,79,98), rgb(169,91,104), rgb(190,104,108)}, rgb(220,135,118), rgb(176,96,109), 0, 40},
    {30, {25,24,53,54,54,35,18,31,42,43,27,19,23,58,56,33},
     {rgb(111,59,72), rgb(143,72,74), rgb(175,88,77)}, rgb(209,120,89), rgb(160,82,79), 0, 21},
    {rgb(142,78,65), rgb(171,96,69), rgb(203,129,82)}, rgb(218,144,99),
    rgb(149,100,99), rgb(110,62,59), rgb(79,66,77), rgb(70,58,68)
};
constexpr Scenery Alpine{
    {rgb(28,53,96), rgb(42,75,122), rgb(59,101,146), rgb(78,128,165),
     rgb(104,152,182), rgb(134,177,197), rgb(164,199,210), rgb(191,216,218)},
    rgb(221,232,224), rgb(178,207,218), rgb(239,244,218), rgb(190,217,220), 325, 92, 22,
    {33, {65,80,114,86,67,92,128,78,64,100,117,91,69,82,110,84},
     {rgb(77,102,145), rgb(102,132,161), rgb(127,160,184)}, rgb(236,241,222), rgb(168,200,215), 68, 0},
    {31, {29,48,55,33,26,38,53,66,40,28,44,55,31,21,36,43},
     {rgb(46,66,94), rgb(60,88,111), rgb(82,111,131)}, rgb(169,201,204), rgb(113,148,174), 38, 0},
    {rgb(69,91,105), rgb(97,123,136), rgb(151,184,184)}, rgb(180,198,195),
    rgb(106,133,147), rgb(48,68,88), rgb(59,73,91), rgb(53,66,82)
};

void landscape(Gfx &g, const Scenery &art, float scenery) {
    constexpr int Ends[] = {28, 53, 73, 97, 116, 137, 158, Horizon};
    int top = 0;
    for (std::size_t i = 0; i < std::size(Ends); ++i) {
        g.fillRect(0, top, Gfx::W, Ends[i] - top, art.sky[i]);
        top = Ends[i];
    }
    // The disk and cloud ribbons stay in the far sky plane as the chase camera turns.
    const int disc = wrap(art.discX + 95 - int(scenery * 0.12f), 650) - 95;
    const int r = art.discRadius;
    for (int y = -r; y < r; y += 2) {
        const int half = int(std::sqrt(float(r * r - y * y)));
        g.fillRect(disc - half, art.discY + y, half * 2, 2, y < r / 3 ? art.disc : art.discShade);
    }
    for (int i = 0; i < 5; ++i) {
        const int x = wrap(102 + i * 139 + i * i * 9 - int(scenery * 0.22f), 663) - 103;
        const int y = 78 + (i * 43) % 65;
        const int width = 46 + (i * 17) % 57;
        const Shape cloud{g, float(x), float(y), width / 64.0f};
        cloud.face({{0,3}, {12,0}, {19,-4}, {33,-4}, {41,-8}, {50,-8},
                    {63,1}, {73,2}, {63,5}, {11,5}}, art.cloudShade);
        cloud.face({{8,2}, {19,-4}, {33,-4}, {41,-8}, {50,-8}, {59,-1}, {46,2}}, art.cloud);
    }
    ridge(g, art.far, int(scenery * 0.36f));
    ridge(g, art.mid, int(scenery * 0.73f));
}

void tree(const Shape &s, int variant) {
    constexpr Ramp Needles{rgb(21,62,62), rgb(38,100,77), rgb(78,137,88)};
    s.box(-2, -13, 4, 0, rgb(89, 72, 53));
    for (int tier = 2; tier >= 0; --tier) {
        const int y = -64 + tier * 13, w = 12 + tier * 4 + variant;
        const int tip = (tier % 2 == 0 ? variant : -variant);
        s.face({{tip,y}, {w,y+26}, {w-4,y+29}, {-5,y+26}, {-w,y+30}, {-w+3,y+22}}, Needles.shade);
        s.face({{tip,y}, {3,y+22}, {-w,y+30}, {-w+3,y+22}}, Needles.base);
        s.face({{tip,y+4}, {-2,y+19}, {-w+5,y+24}}, Needles.light);
    }
}

constexpr Ramp CactusRibs{rgb(40,76,67), rgb(66,115,83), rgb(119,147,94)};

void cactusStem(const Shape &s, int x, int top, int half, int bottom) {
    s.face({{x-half,top+4}, {x-half+3,top}, {x+half-3,top}, {x+half,top+4},
            {x+half,bottom}, {x-half,bottom}}, CactusRibs.base);
    s.box(x - half + 1, top + 5, x - half + 3, bottom - 2, CactusRibs.light);
    s.box(x + half - 3, top + 5, x + half, bottom, CactusRibs.shade);
}

void saguaro(const Shape &s, int variant) {
    const int reach = 15 + variant, height = -49 + variant * 2;
    const int rightTip = -53 - variant;
    s.face({{-reach,height}, {-reach+6,height}, {-reach+6,-30}, {-2,-30},
            {-2,-21}, {-reach,-21}}, CactusRibs.shade);
    s.box(-reach, height + 2, -reach + 3, -23, CactusRibs.base);
    s.face({{1,-39}, {11,-39}, {11,rightTip}, {17,rightTip}, {17,-32}, {1,-29}}, CactusRibs.shade);
    s.box(11, rightTip + 2, 14, -34, CactusRibs.base);
    cactusStem(s, 1, -64, 7, 0);
}

void organPipe(const Shape &s, int variant) {
    cactusStem(s, 8, -38 + variant, 5, -2);
    cactusStem(s, -8, -31 - variant, 5, -3);
    cactusStem(s, 0, -53 + variant, 6, 0);
}

void cactusPad(const Shape &s, int x, int y, int width, int height, int tilt) {
    const int top = y - height;
    const int tip = x + tilt;
    s.face({{tip-width/2,top}, {tip+width/2,top}, {tip+width,top+5},
            {x+width/2,y-5}, {x,y}, {x-width/2,y-3}, {tip-width,top+5}}, CactusRibs.shade);
    s.face({{tip-width/2,top}, {tip+width/3,top}, {tip+width/2,top+4},
            {x,y-4}, {x-width/2,y-3}, {tip-width,top+5}}, CactusRibs.base);
    s.box(tip - width / 2, top + 4, tip, top + 7, CactusRibs.light);
}

void pricklyPear(const Shape &s, int variant) {
    cactusPad(s, -8, -5, 11, 23, -10 + variant);
    cactusPad(s, 11, -13, 9, 20, 10);
    cactusPad(s, -1, 0, 12, 27, -2);
    cactusPad(s, 0, -19, 9, 23 + variant, 2);
    s.box(1, -42 - variant, 5, -38 - variant, Gold);
}

void yucca(const Shape &s, int variant) {
    constexpr auto Shade = rgb(67,89,61), Tip = rgb(159,157,92);
    s.face({{-4,0}, {-29,-32}, {-13,-28}, {4,-2}}, Shade);
    s.face({{-4,0}, {-11,-18}, {-25,-17}, {-12,-12}, {0,0}}, Shade);
    s.face({{1,0}, {10,-29}, {27,-22}, {13,-19}, {6,0}}, Shade);
    s.face({{-3,-2}, {-14,-40+variant}, {0,-24}, {4,-3}}, Tip);
    s.face({{1,-2}, {7,-31}, {19,-38-variant}, {9,-19}, {6,-3}}, CactusRibs.base);
    s.face({{-9,-3}, {-26,-24}, {-7,-15}, {2,-2}}, CactusRibs.base);
    s.face({{2,-3}, {14,-16}, {29,-15}, {14,-9}, {7,-2}}, Tip);
}

constexpr auto StoneShade = rgb(58,79,100), StoneFace = rgb(107,139,154);
constexpr auto Snow = rgb(220,235,222), SnowShade = rgb(143,178,191);

void boulder(const Shape &s, int variant) {
    const int crest = -26 + variant;
    s.face({{-24,-3}, {-16,-20}, {-4,crest}, {13,crest+3}, {23,-14}, {28,-3}, {11,0}, {-12,0}},
           StoneShade);
    s.face({{-24,-3}, {-16,-20}, {-4,crest}, {6,-14}, {-2,-3}}, StoneFace);
    s.face({{-16,-20}, {-4,crest}, {13,crest+3}, {21,-15}, {8,-17}, {2,-13}, {-6,-19}},
           Snow);
    s.face({{2,-13}, {8,-17}, {21,-15}, {14,-10}}, SnowShade);
}

void talus(const Shape &s, int variant) {
    const int ledge = -18 + variant;
    s.face({{-29,-4}, {-19,ledge+5}, {4,ledge}, {19,ledge+5}, {24,-5}, {16,0}, {-17,0}}, StoneShade);
    s.face({{-29,-4}, {-19,ledge+5}, {4,ledge}, {19,ledge+5}, {-1,-8}, {-21,-6}}, StoneFace);
    s.face({{-14,ledge+6}, {4,ledge}, {19,ledge+5}, {3,ledge+7}}, Snow);
    s.face({{13,0}, {18,-9}, {27,-11}, {32,-4}, {28,1}}, SnowShade);
    s.face({{-31,2}, {-30,-3}, {-18,-5}, {-15,-1}, {-23,2}}, StoneFace);
}

void outcrop(const Shape &s, int variant) {
    const int crest = -49 - variant;
    s.face({{-20,-2}, {-15,-26}, {-7,crest+9}, {4,crest}, {10,-32}, {22,-26},
            {26,-4}, {15,0}, {-9,0}}, StoneShade);
    s.face({{-20,-2}, {-15,-26}, {-7,crest+9}, {4,crest}, {2,-27}, {-7,-19}, {-6,-5}}, StoneFace);
    s.face({{-2,-12}, {6,-24}, {13,-27}, {22,-26}, {12,-17}, {7,-3}}, rgb(85,109,128));
    s.face({{-7,crest+9}, {4,crest}, {10,-32}, {3,-34}, {-2,-31}, {-3,-37}}, Snow);
    s.face({{12,-26}, {22,-26}, {19,-22}, {11,-21}}, SnowShade);
}

void alpinePine(const Shape &s, int variant) {
    constexpr auto Needles = rgb(34,83,81), Light = rgb(79,123,115);
    s.face({{-5,0}, {-4,-19}, {2,-27}, {3,-16}, {1,0}}, rgb(89,80,66));
    s.face({{-16,-11}, {-4,-22}, {2,-35}, {16,-23}, {24,-12}, {4,-15}}, Needles);
    s.face({{-12,-19}, {1,-29}, {3,-48+variant}, {10,-34}, {21,-22}, {7,-23}}, Light);
    s.face({{1,-29}, {3,-48+variant}, {10,-34}, {14,-29}, {6,-31}}, Snow);
    s.face({{-16,-12}, {-4,-21}, {9,-19}, {15,-15}, {-1,-17}}, SnowShade);
}

struct Bend { int length, strength; };
struct RoadsideProp {
    void (*draw)(const Shape &, int);
    int size, sizeVariation; // Percentage of the projected roadside height.
    int shadowWidth;        // Half-width in the prop's local coordinates.
    int solidHalfWidth;     // Half-width of the trunk or rock, in the same coordinates.
};
constexpr RoadsideProp ForestProps[] = {{tree, 100, 0, 24, 4}};
constexpr RoadsideProp CanyonProps[] = {
    {saguaro, 95, 55, 14, 8}, {pricklyPear, 83, 54, 25, 16},
    {organPipe, 52, 36, 16, 13}, {yucca, 57, 34, 24, 13},
};
constexpr RoadsideProp AlpineProps[] = {
    {boulder, 95, 57, 24, 28}, {talus, 80, 46, 28, 32},
    {outcrop, 96, 43, 22, 26}, {alpinePine, 64, 45, 16, 5},
};

struct Track {
    const Scenery &art;
    const char *name;
    const char *number;
    Color accent;
    const RoadsideProp *props;
    std::size_t propCount;
    Bend bends[10];
};
constexpr Track Tracks[] = {
    {Pine, "DENNENBOS", "01", Mint, ForestProps, std::size(ForestProps), {}},
    {Canyon, "RODE CANYON", "02", Gold, CanyonProps, std::size(CanyonProps),
     {{100, 16}, {76, -21}, {96, 17}, {88, 0}, {105, -23}, {75, 18}}},
    {Alpine, "ALPENPAS", "03", rgb(167, 224, 242), AlpineProps, std::size(AlpineProps),
     {{48, -28}, {52, 30}, {50, -26}, {54, 25}, {62, 17}, {47, -30}, {50, 29}, {59, -21},
      {60, 0}, {58, 25}}},
};

struct RoadsideSite {
    const RoadsideProp &prop;
    float lane, height, halfWidth;
    int variant;
};

template <typename Visit>
void visitRoadside(const Track &track, int segment, Visit visit) {
    if (segment != 16 && (segment < 10 || segment % 7 != 3)) return;
    const int side = (segment / 7) % 2 ? 1 : -1;
    const int height = 1530 + (segment * 37) % 460;
    const int site = segment / 7 + (segment == 16);
    const auto place = [&](float lane, float baseHeight, int index, int seed) {
        const auto &prop = track.props[index % track.propCount];
        uint32_t variation = uint32_t(seed + 1) * 0x9e3779b9u;
        const int size = prop.size + int(nextRandom(variation) % (prop.sizeVariation + 1));
        const float propHeight = baseHeight * size / 100;
        const float halfWidth = propHeight * prop.solidHalfWidth / (64 * RoadHalf);
        // Keep even the largest rocks clear of the shoulder.
        const float offset = std::max(std::abs(lane), ShoulderEdge + halfWidth);
        visit(RoadsideSite{prop, std::copysign(offset, lane), propHeight, halfWidth, seed % 9 - 4});
    };
    place(side * 1.40f, height, site, segment);
    if (segment % 3 != 1)
        place(-side * 1.64f, height * 0.82f, site + 2, segment + 3);
}

void roadside(Gfx &g, const Track &track, int x, int y, int h, const RoadsideSite &site) {
    if (h < 4 || x < -h || x >= Gfx::W + h || y - h >= Gfx::H) return;
    const Shape prop{g, float(x), float(y), h / 64.0f};
    const int w = site.prop.shadowWidth;
    prop.face({{-w,-1}, {-w/2,-5}, {w/2-1,-5}, {w+7,0}, {w-2,3}, {-w/2-1,3}}, track.art.shadow);
    site.prop.draw(prop, site.variant);
}

void marker(Gfx &g, float x, int y, float scale, Color accent, bool right) {
    const Shape sign{g, x, float(y), scale};
    sign.box(-2, -19, 2, 0, Steel);
    sign.box(-12, -32, 12, -16, Ink);
    const int direction = right ? -1 : 1;
    sign.face({{-6*direction,-29}, {0,-29}, {7*direction,-24}, {0,-19},
               {-6*direction,-19}, {1*direction,-24}}, accent);
}

void gantry(Gfx &g, int x, int bottom, int halfRoad, const Track &track, int lights, bool go) {
    const int height = halfRoad, width = halfRoad * 7 / 3;
    const int post = std::max(2, height / 18), beam = std::max(4, height / 8);
    const int tile = std::max(2, beam / 3);
    const int left = x - width / 2, top = bottom - height;
    g.fillRect(left, top, post, height, Ink);
    g.fillRect(left + width - post, top, post, height, Ink);
    for (int p : {left, left + width - post}) {
        g.fillRect(p, top, std::max(1, post / 3), height, Steel);
        g.fillRect(p, bottom - beam, post, beam / 4, track.accent);
    }
    if (top + beam + tile <= 0) return;
    g.fillRect(left, top, width, beam, Ink);
    g.hline(left, top, width, Steel);
    for (int offset = tile; offset < width - tile; offset += 3 * tile) {
        g.line(left + offset, top + beam - 1, left + offset + tile, top + 1, Steel);
        g.line(left + offset + tile, top + 1, left + offset + 2 * tile, top + beam - 1, Steel);
    }
    g.fillRect(x - 6 * tile, top, 12 * tile, beam + tile, Ink);
    g.hline(x - 6 * tile, top, 12 * tile, track.accent);
    const int lamp = std::max(1, tile - 1);
    for (int i = 0; i < 3; ++i) {
        const int center = x + (i - 1) * 3 * tile, y = top + (beam + tile) / 2;
        const Color color = go ? Mint : i < lights ? Red : Steel;
        g.fillRect(center - lamp, y - lamp / 2, lamp * 2, lamp, color);
        if (lamp >= 3 && (go || i < lights)) {
            g.hline(center - lamp + 1, y - lamp / 2, lamp, White);
        }
    }
}

void panel(Gfx &g, int x, int y, int w, int h, Color accent) {
    pixelui::hud(g,x,y,w,h,accent);
}

void checks(Gfx &g, int x, int y, int unit, Color color) {
    for (int i = 0; i < 4; ++i)
        g.fillRect(x + i * unit, y + (i % 2) * unit, unit, unit, color);
}
}

void GrandPrix::start(uint32_t seed) {
    seed_ = seed ? seed : 1;
    newRace();
}

void GrandPrix::newRace() {
    track_ = nextRandom(seed_) % std::size(Tracks);
    // Keep the grid and the run-in straight; ease both ends of each bend.
    std::fill_n(curves_, TrackSegments, 0);
    int start = 60;
    const auto addBend = [&](int length, int strength) {
        for (int i = 0; i < length; ++i) {
            const float ease = std::clamp(std::min(i, length - 1 - i) / 15.0f, 0.0f, 1.0f);
            curves_[start + i] = int8_t(std::lround(strength * ease * ease * (3 - 2 * ease)));
        }
        start += length;
    };
    if (track_ == 0) {
        int side = nextRandom(seed_) & 1 ? 1 : -1;
        for (int section = 0; section < 10; ++section) {
            addBend(54, side * (17 + int(nextRandom(seed_) % 13)));
            if (nextRandom(seed_) % 4 != 0) side = -side;
        }
    } else {
        const int direction = nextRandom(seed_) & 1 ? 1 : -1;
        for (const auto &bend : Tracks[track_].bends)
            addBend(bend.length, direction * bend.strength);
    }
    for (int i = 0; i < Rivals; ++i) {
        const float lane = i % 2 ? 0.49f : -0.49f;
        rivals_[i] = {(i + 1) * 950.0f, lane, MaxSpeed * (0.72f + i * 0.06f),
                      lane, 4.5f + i * 0.85f};
    }
    phase_ = Phase::Ready;
    paused_ = false;
    lap_ = 1;
    place_ = Rivals + 1;
    lights_ = 3;
    clock_ = lapTime_ = bestLap_ = distance_ = speed_ = lane_ = steer_ = scenery_ = bumpWait_ = 0;
    lapCueTime_ = rebound_ = 0;
    skidWait_ = boost_ = spin_ = 0;
    hardSteering_ = false;
}

float GrandPrix::curve(int segment) const {
    return curves_[segment % TrackSegments] * 0.1f;
}

bool GrandPrix::moving() const {
    return !paused_ && roundInProgress();
}

bool GrandPrix::roundInProgress() const {
    return phase_ == Phase::Countdown || phase_ == Phase::Racing;
}

uint16_t GrandPrix::tap() {
    switch (phase_) {
    case Phase::Ready:
        phase_ = Phase::Countdown;
        clock_ = 0;
        return beepClip;
    case Phase::Countdown:
    case Phase::Racing:
        paused_ = !paused_;
        steer_ = 0;
        break;
    case Phase::Finished:
        newRace();
        break;
    }
    return NoClip;
}

uint16_t GrandPrix::step(float dt, float xTilt, float yTilt) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    if (!moving() || dt == 0) return NoClip;
    clock_ += dt;
    if (phase_ == Phase::Countdown) {
        if (clock_ < 1) return NoClip;
        clock_ -= 1;
        if (--lights_ > 0) return beepClip;
        phase_ = Phase::Racing;
        return raceGoClip;
    }

    // Use wheel angle upright and side-to-side tilt when held nearly flat.
    constexpr float FullLock = 0.60f, DeadZone = 0.05f;
    const float angle = yTilt >= 0.3f ? std::atan2(xTilt, yTilt) : xTilt / 0.4f;
    const float input = std::copysign(std::clamp((std::abs(angle) - DeadZone) / FullLock, 0.0f, 1.0f), angle);
    boost_ = std::max(0.0f, boost_ - dt);
    spin_ = std::max(0.0f, spin_ - dt);
    steer_ += ((spin_ > 0 ? 0 : input) - steer_) * (dt / (0.12f + dt));

    const float bend = curve(int(distance_ / Segment));
    const float pace = speed_ / MaxSpeed;
    const float centering = 0.20f * lane_ * (1 - std::abs(steer_));
    const float drift = bend * pace * 0.265f;
    const float previousLane = lane_;
    const float sideways = spin_ > 0 ? 0 : (steer_ * 1.65f - drift - centering) * pace + rebound_;
    const float nextLane = previousLane + sideways * dt;
    lane_ = std::clamp(nextLane, -LaneLimit, LaneLimit);
    rebound_ *= 1 - 5 * dt;
    // The outside tyres reach the kerb before the middle of the car does.
    constexpr float RunoffStart = 0.84f;
    const float runoff = std::clamp((std::abs(lane_) - RunoffStart) / 0.30f, 0.0f, 1.0f);
    const float target = MaxSpeed * (spin_ > 0 ? 0.5f : boost_ > 0 ? 1.2f : 1.0f) * (1 - 0.23f * runoff);
    speed_ += std::clamp(target - speed_, -2700 * dt, 4300 * dt);
    scenery_ += bend * pace * dt * 30;

    constexpr float TrackLength = TrackSegments * Segment, Finish = Laps * TrackLength;
    bumpWait_ = std::max(0.0f, bumpWait_ - dt);
    lapCueTime_ = std::max(0.0f, lapCueTime_ - dt);
    uint16_t sound = NoClip;
    skidWait_ = std::max(0.0f, skidWait_ - dt);
    const float lock = std::abs(steer_);
    if (lock < 0.55f) hardSteering_ = false;
    if (!hardSteering_ && lock > 0.85f) {
        hardSteering_ = true;
        if (pace > 0.75f && runoff == 0 && skidWait_ == 0 && bumpWait_ == 0 && lapCueTime_ == 0) {
            sound = raceSkidClip;
            skidWait_ = 5.0f;
        }
    }
    // Allow time to complete a lane change before a faster car catches up.
    float laneVelocity[Rivals];
    for (int i = 0; i < Rivals; ++i) {
        auto &rival = rivals_[i];
        if (clock_ >= rival.nextChange) {
            const float clearance = 900 + 1.5f * std::abs(speed_ - rival.speed);
            if (std::abs(rival.distance - distance_) > clearance) {
                rival.targetLane = -rival.targetLane;
                rival.nextChange = clock_ + 4.8f + i * 0.45f;
            } else rival.nextChange = clock_ + 0.5f;
        }
        laneVelocity[i] = std::clamp((rival.targetLane - rival.lane) / dt, -0.7f, 0.7f);
    }
    const float frameEnd = std::min(dt, (Finish - distance_) / speed_);
    float impactTime = frameEnd, impactEdge = 0;
    if (std::abs(nextLane) > LaneLimit) {
        const float edge = std::copysign(LaneLimit, nextLane);
        const float time = (edge - previousLane) / sideways;
        if (time <= impactTime) {
            impactTime = time;
            impactEdge = edge;
        }
    }
    if (std::max(std::abs(previousLane), std::abs(lane_)) >= ShoulderEdge - CarHalfWidth) {
        // Sweep across the nearby slices: at top speed a frame can pass a whole prop.
        constexpr float PropReach = 220;
        const int first = std::max(0, int((distance_ - PropReach) / Segment));
        const int last = int((distance_ + speed_ * frameEnd + PropReach) / Segment);
        for (int slice = first; slice <= last; ++slice) {
            visitRoadside(Tracks[track_], slice % TrackSegments, [&](const RoadsideSite &site) {
                float enter = 0, leave = impactTime;
                const float reach = site.halfWidth + CarHalfWidth;
                if (!overlap(distance_ - slice * Segment, speed_, PropReach, enter, leave) ||
                    !overlap(previousLane - site.lane, sideways, reach, enter, leave)) return;
                impactTime = enter;
                impactEdge = site.lane - std::copysign(reach, site.lane);
            });
        }
    }
    if (impactEdge != 0) {
        const float side = std::copysign(1.0f, impactEdge);
        lane_ = side * (std::abs(impactEdge) - 0.05f);
        rebound_ = -side * 3.2f;
        speed_ *= 0.62f;
        if (bumpWait_ == 0) {
            bumpWait_ = 0.8f;
            if (lapCueTime_ == 0) sound = beepClip;
        }
    } else if (bumpWait_ == 0) {
        const float lateralSpeed = (lane_ - previousLane) / dt;
        for (int i = 0; i < Rivals; ++i) {
            const auto &rival = rivals_[i];
            if (rival.distance >= Finish) continue;
            float enter = 0, leave = std::min(frameEnd, (Finish - rival.distance) / rival.speed);
            const float side = previousLane - rival.lane;
            const float relative = lateralSpeed - laneVelocity[i];
            if (!overlap(rival.distance - distance_, rival.speed - speed_, 190, enter, leave) ||
                !overlap(side, relative, 0.26f, enter, leave)) continue;

            const float contactSide = side + relative * enter;
            const float direction = contactSide == 0 ? -rival.lane : contactSide;
            lane_ = std::clamp(rival.lane + laneVelocity[i]*enter + std::copysign(0.32f, direction),
                               -RunoffStart, RunoffStart);
            speed_ *= 0.62f;
            bumpWait_ = 0.8f;
            // Effects replace the current one-shot, so keep bumps from cutting off a lap cue.
            if (lapCueTime_ == 0) sound = beepClip;
            break;
        }
    }

    // Rank at the instant we reach the finish, including rivals that already finished.
    const float timeToFinish = (Finish - distance_) / speed_;
    const bool finished = timeToFinish <= dt;
    const float elapsed = std::min(dt, timeToFinish);
    const float before = distance_ - (lap_-1)*TrackLength;
    distance_ = finished ? Finish : distance_ + speed_ * elapsed;
    // Test the swept path, including a late steer onto the end of a strip.
    for (const auto &mark : Marks) {
        const float end = (mark.start + mark.length)*Segment;
        if (before >= end || before + speed_*elapsed < mark.start*Segment) continue;
        float enter = std::max(0.0f, (mark.start*Segment - before)/speed_);
        float leave = std::min(elapsed, (end - before)/speed_);
        if (!overlap(previousLane - mark.lane, sideways, 0.29f, enter, leave)) continue;
        if (mark.surface == Surface::Turbo && boost_ == 0) {
            boost_ = BoostTime;
            if (lapCueTime_ == 0) sound = raceTurboClip;
        } else if (mark.surface == Surface::Oil && spin_ == 0) {
            boost_ = 0;
            spin_ = SpinTime;
            bumpWait_ = SpinTime + 0.2f;
            speed_ *= 0.5f;
            if (lapCueTime_ == 0) sound = raceSkidClip;
        }
    }
    lapTime_ += elapsed;
    place_ = 1;
    for (int i = 0; i < Rivals; ++i) {
        auto &rival = rivals_[i];
        rival.lane += laneVelocity[i]*elapsed;
        rival.distance += rival.speed * elapsed;
        if (rival.distance > distance_) ++place_;
    }
    if (finished || (lap_ < Laps && distance_ >= lap_ * TrackLength)) {
        const float carry = (distance_ - lap_ * TrackLength) / speed_;
        const float completedLap = lapTime_ - carry;
        bestLap_ = bestLap_ == 0 ? completedLap : std::min(bestLap_, completedLap);
        lapTime_ = carry;
        if (finished) {
            phase_ = Phase::Finished;
            speed_ = 0;
            return raceFinishClip;
        }
        ++lap_;
        const uint16_t cue = lap_ == Laps ? raceFinalLapClip : raceLapClip;
        const auto &clip = clips[cue]; // Lap cues are stored as 16-bit mono PCM.
        lapCueTime_ = float(clip.bytes) / (2 * clip.rate);
        return cue;
    }
    return sound;
}

void GrandPrix::drawRoad(Gfx &g) const {
    const auto &track = Tracks[track_];
    const auto &art = track.art;
    struct Slice { float z, center; };
    Slice slices[DrawDistance + 1];
    constexpr float TrackLength = TrackSegments * Segment;
    // distance_ follows the car; project from a camera one car-length behind it.
    const float camera = distance_ + TrackLength - PlayerZ;
    const int base = int(camera / Segment);
    const float fraction = (camera - base * Segment) / Segment;
    float center = 0, turn = -curve(base) * fraction;
    for (int i = 0; i <= DrawDistance; ++i) {
        slices[i] = {(i - fraction) * Segment, center};
        center += turn;
        turn += curve(base + i);
    }

    // Invert the projection once per scanline; paint and material marks share the same world coordinates.
    g.hline(0, Horizon, Gfx::W, art.haze);
    for (int y = Horizon + 1; y < Gfx::H; ++y) {
        const float scale = (y - Horizon) / CameraHeight;
        const float z = Depth * CX / scale;
        const float index = z / Segment + fraction;
        if (index >= DrawDistance) {
            g.hline(0, y, Gfx::W, art.haze);
            continue;
        }
        const int i = int(index), segment = (base + i) % TrackSegments;
        const float along = index - i;
        const float worldX = slices[i].center + (slices[i + 1].center - slices[i].center) * along;
        const float x = CX + (worldX - lane_ * RoadHalf) * scale, w = RoadHalf * scale;
        const bool stripe = (segment / 3) % 2;
        const bool distant = y < Horizon + 32;
        const Color ground = distant ? art.haze : stripe ? art.ground.shade : art.ground.base;
        span(g, y, 0, x - w * ShoulderEdge, ground);
        span(g, y, x + w * ShoulderEdge, Gfx::W, ground);
        if (!distant) {
            // Stagger gravel/grass clusters in the verge. Their widths grow with projection.
            if (segment % 4 != 0 && along < 0.62f) {
                for (int side : {-1, 1}) {
                    const float offset = 1.26f + ((segment * 13 + side * 19) & 31) * 0.035f;
                    const float edge = x + w * offset * side;
                    span(g, y, edge - w * 0.068f, edge + w * 0.068f, art.ground.light);
                    span(g, y, edge + w * 0.085f, edge + w * 0.132f, art.ground.light);
                }
            }
        }
        roadEdges(g, y, x, w * ShoulderEdge, w * 1.09f, distant ? art.haze : art.shoulder);
        if (stripe) {
            roadEdges(g, y, x, w * 1.09f, w * 1.014f, rgb(217, 74, 65));
            roadEdges(g, y, x, w * 1.014f, w * 0.993f, White);
        } else {
            roadEdges(g, y, x, w * 1.09f, w * 0.993f, White);
        }
        const Color asphalt = distant ? rgb(90, 99, 110) : art.asphalt;
        span(g, y, x - w * 0.993f, x + w * 0.993f, asphalt);
        if (y >= Horizon + 44) {
            for (float line : {-0.63f, -0.07f, 0.57f})
                span(g, y, x + w * (line - 0.035f), x + w * (line + 0.035f), art.rubber);
            if (along > 0.24f && along < 0.35f) {
                // Small repaired patches on the asphalt, stretched across the road surface.
                const float patch = ((segment * 29) % 31 - 15) * 0.05f;
                span(g, y, x + w * (patch - 0.08f), x + w * patch, art.rubber);
                span(g, y, x + w * (patch + 0.026f), x + w * (patch + 0.057f), art.rubber);
            }
        }
        for (const auto &mark : Marks) {
            if (segment >= mark.start && segment < mark.start + mark.length)
                drawMark(g, y, x + w*mark.lane, w*0.22f, mark.surface,
                         (segment - mark.start + along)/mark.length);
        }
        if (segment == 0) {
            for (int tile = 0; tile < 12; ++tile) {
                if ((tile + (along >= 0.5f)) % 2 == 0)
                    span(g, y, x - w + tile * w / 6, x - w + (tile + 1) * w / 6, White);
            }
        } else {
            if (stripe) {
                for (float line : {-1.0f / 3, 1.0f / 3})
                    span(g, y, x + w * (line - 0.015f), x + w * (line + 0.015f), White);
            }
            if (segment >= 3 && segment <= 12) {
                const float grid = (segment / 2) % 2 ? 0.49f : -0.49f;
                if (segment % 2 && along > 0.55f)
                    span(g, y, x + w * (grid - 0.15f), x + w * (grid + 0.15f), Smoke);
                else if (segment % 2 == 0) {
                    for (float side : {grid - 0.15f, grid + 0.15f})
                        span(g, y, x + w * (side - 0.012f), x + w * (side + 0.012f), Smoke);
                }
            }
        }
    }

    // Scenery and rivals are drawn back to front; no scene buffer or textures needed.
    for (int i = DrawDistance - 1; i >= 1; --i) {
        const auto &slice = slices[i];
        if (slice.z < 300) break;
        const int segment = (base + i) % TrackSegments;
        const float scale = Depth * CX / slice.z;
        const float x = CX + (slice.center - lane_ * RoadHalf) * scale;
        const int bottom = Horizon + int(CameraHeight * scale);
        if (segment == 14)
            gantry(g, int(x), bottom, int(RoadHalf * scale), track, lights_, phase_ == Phase::Racing);
        if (segment % 9 == 4 && segment >= 58) {
            const float bend = curve(base + i + 8);
            if (std::abs(bend) > 0.5f) {
                const int side = bend < 0 ? 1 : -1;
                marker(g, x + side * RoadHalf * 1.24f * scale, bottom, 33 * scale, track.accent, side > 0);
            }
        }
        visitRoadside(track, segment, [&](const RoadsideSite &site) {
            roadside(g, track, int(x + site.lane * RoadHalf * scale), bottom, int(site.height * scale), site);
        });
        // Several cars can share a slice. Order them by exact distance for occlusion.
        int order[Rivals], count = 0;
        for (int r = 0; r < Rivals; ++r) {
            const float z = rivals_[r].distance - distance_ + PlayerZ;
            if (z < slice.z || z >= slices[i + 1].z) continue;
            int slot = count++;
            while (slot > 0 && rivals_[order[slot - 1]].distance < rivals_[r].distance) {
                order[slot] = order[slot - 1];
                --slot;
            }
            order[slot] = r;
        }
        for (int slot = 0; slot < count; ++slot) {
            const int r = order[slot];
            const auto &rival = rivals_[r];
            const float z = rival.distance - distance_ + PlayerZ;
            if (z < PlayerZ - 180) continue;
            const float t = (z - slice.z) / Segment;
            const float worldX = slice.center + (slices[i + 1].center - slice.center) * t;
            const float zoom = Depth * CX / z;
            car(g, CX + (worldX + (rival.lane - lane_) * RoadHalf) * zoom,
                Horizon + CameraHeight * zoom, 620 * zoom, r,
                std::clamp(rival.targetLane - rival.lane, -0.13f, 0.13f));
        }
    }
}

void GrandPrix::draw(Gfx &g) const {
    const auto &track = Tracks[track_];
    landscape(g, track.art, scenery_);
    drawRoad(g);
    constexpr float MaxCarYaw = 0.21f; // About 12 degrees at full steering lock.
    const int carX = CX + int(std::lround(steer_ * 24));
    const float carTurn = std::clamp(steer_ + rebound_ * 0.65f, -1.0f, 1.0f);
    const float elapsed = BoostTime - boost_;
    const float wing = std::min(1.0f, std::min(boost_, elapsed) / 0.16f);
    if (boost_ > 0) turboRush(g, elapsed, wing);
    if (spin_ > 0) {
        spinOut(g, 1-spin_/SpinTime, lane_ < 0 ? 1 : -1, Rivals);
    } else {
        car(g, carX, Horizon + CX - 12*wing, 142 - 14*wing, Rivals, carTurn * MaxCarYaw, wing);
    }
    if (boost_ > 0) {
        const Shape flame{g, float(carX), Horizon + CX - 12*wing - 13, wing};
        const int tip = 39 + int(elapsed*95)%13;
        flame.face({{-13,0},{13,0},{8,24},{0,tip},{-8,24}},rgb(255,94,12));
        flame.face({{-10,0},{10,0},{0,tip-9}},Gold);
        flame.face({{-6,0},{6,0},{0,20}},White);
    }
    if (phase_ == Phase::Racing && !paused_) {
        const int wheel = CX + int(steer_ * 48);
        pixelui::chamfer(g,CX-60,432,120,18,4,Ink);
        g.hline(CX - 48, 440, 97, Steel);
        for (int tick : {-48, -24, 0, 24, 48})
            g.vline(CX + tick, tick == 0 ? 435 : 437, tick == 0 ? 11 : 7, Smoke);
        g.fillRect(wheel - 3, 435, 7, 11, track.accent);
    }

    char text[32];
    panel(g, 123, 24, 220, 26, track.accent);
    g.textCentered(CX, 37, boost_ > 0 ? ">> TURBO <<" : "GRAND PRIX", boost_ > 0 ? Gold : White, 3, true);
    panel(g, 91, 52, 84, 46, Gold);
    panel(g, 177, 52, 112, 46, track.accent);
    panel(g, 291, 52, 84, 46, track.accent);
    std::snprintf(text, sizeof(text), "P%d", place_);
    g.textCentered(134, 75, text, Gold, 3, true);
    std::snprintf(text, sizeof(text), "%d KM/U", int(speed_ * 225 / MaxSpeed));
    g.textCentered(CX, 75, text, boost_ > 0 ? Gold : White, 2, true);
    std::snprintf(text, sizeof(text), "%d/%d", lap_, Laps);
    g.textCentered(332, 75, text, track.accent, 2, true);
    if (phase_ != Phase::Ready) {
        const int width = Gfx::textWidth(track.name, 1, true) + 22;
        g.fillRect(CX - width / 2, 101, width, 15, Ink);
        g.textCentered(CX, 108, track.name, Smoke, 1, true);
    }

    if (paused_) {
        panel(g, CX - 111, 212, 222, 72, track.accent);
        g.textCentered(CX, 239, "GEPAUZEERD", White, 3, true);
        g.textCentered(CX, 265, "TIK OM VERDER TE GAAN", Smoke, 1, true);
    } else if (phase_ == Phase::Ready) {
        panel(g, CX - 102, 207, 204, 83, track.accent);
        g.textCentered(CX, 221, track.name, Smoke, 1, true);
        g.text(300, 218, track.number, track.accent, 1, true);
        const Shape play{g, 185, 251, 1};
        play.face({{-6,-12}, {12,0}, {-6,12}}, track.accent);
        g.text(209, 241, "START", White, 3, true);
        g.textCentered(CX, 276, "KANTEL OM TE STUREN", Smoke, 1, true);
    } else if (phase_ == Phase::Countdown || (phase_ == Phase::Racing && clock_ < 0.65f)) {
        const bool go = phase_ == Phase::Racing;
        panel(g, CX - 64, 202, 128, 93, go ? Mint : Red);
        for (int i = 0; i < 3; ++i) {
            const int x = CX + (i - 1) * 22;
            g.fillRect(x - 7, 215, 14, 5, go ? Mint : i < lights_ ? Red : Steel);
        }
        std::snprintf(text, sizeof(text), "%d", lights_);
        g.textCentered(CX, 255, go ? "GO!" : text, go ? Mint : White, 7, true);
    } else if (phase_ == Phase::Finished) {
        const bool podium = place_ <= 3;
        const int titleY = podium ? 151 : 237;
        const int lapY = podium ? 331 : 270;
        if (podium) {
            panel(g, CX - 169, 124, 338, 240, track.accent);
            checks(g, CX - 149, titleY - 5, 5, track.accent);
            checks(g, CX + 129, titleY - 5, 5, track.accent);

            int order[Rivals];
            for (int i = 0; i < Rivals; ++i) order[i] = i;
            std::sort(order, order + Rivals, [this](int a, int b) {
                return rivals_[a].distance > rivals_[b].distance;
            });
            constexpr Color medals[] = {Gold, Smoke, rgb(221, 143, 89)};
            for (int rank = 1; rank <= 3; ++rank) {
                const int x = CX + (rank == 1 ? 0 : rank == 2 ? -98 : 98);
                const int top = 240 + (rank - 1) * 18;
                const bool player = rank == place_;
                const int livery = player ? Rivals : order[rank < place_ ? rank - 1 : rank - 2];
                car(g, x, top - 2, 78, livery);
                if (player) {
                    pixelui::chamfer(g, x - 26, top - 69, 52, 20, 4, White);
                    g.textCentered(x, top - 59, "JIJ", Ink, 2, true);
                }
                g.fillRect(x - 48, top, 96, 310 - top, medals[rank - 1]);
                g.fillRect(x - 48, top, 96, 3, White);
                std::snprintf(text, sizeof(text), "%d", rank);
                g.textCentered(x, top + 18, text, Ink, 3, true);
            }
        } else {
            panel(g, CX - 169, 195, 338, 106, track.accent);
            checks(g, CX - 29, 205, 5, track.accent);
            checks(g, CX + 9, 205, 5, track.accent);
        }
        std::snprintf(text, sizeof(text), "FINISH! P%d", place_);
        g.textCentered(CX, titleY, text, place_ == 1 ? Mint : White, 4, true);
        std::snprintf(text, sizeof(text), "BESTE RONDE %.1f S", double(bestLap_));
        g.textCentered(CX, lapY, text, Gold, 2, true);
        g.textCentered(CX, lapY + 19, "TIK VOOR DE VOLGENDE RACE", Smoke, 1, true);
    }
}
}
