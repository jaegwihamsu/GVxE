// GVxE - drawing: primitives, text, Siberian terrain and building sprites. All art is drawn by code.
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <unordered_map>
#include "sim.h"

using std::string;

static SDL_Renderer* R;
static TTF_Font *F, *FBIG;
static float GA = 1;           // global alpha (used for placement ghosts)
static float clockT = 0;       // seconds, for animation

// ---------------------------------------------------------------- primitives (colors are 0xRRGGBBAA)
static void color(uint32_t c) { SDL_SetRenderDrawColor(R, c >> 24, c >> 16, c >> 8, Uint8((c & 255) * GA)); }
static void box(float x, float y, float w, float h, uint32_t c) {
    color(c);
    SDL_FRect r{x, y, w, h};
    SDL_RenderFillRectF(R, &r);
}
static void frame(float x, float y, float w, float h, uint32_t c, float t = 1) {
    box(x, y, w, t, c);
    box(x, y + h - t, w, t, c);
    box(x, y + t, t, h - 2 * t, c);
    box(x + w - t, y + t, t, h - 2 * t, c);
}
static void stroke(float x1, float y1, float x2, float y2, float w, uint32_t c) {
    if (std::fabs(y1 - y2) < .5f) { box(std::min(x1, x2), y1 - w / 2, std::fabs(x2 - x1), w, c); return; }
    if (std::fabs(x1 - x2) < .5f) { box(x1 - w / 2, std::min(y1, y2), w, std::fabs(y2 - y1), c); return; }
    float dx = x2 - x1, dy = y2 - y1, l = std::hypot(dx, dy), nx = -dy / l, ny = dx / l;
    color(c);
    for (float o = -w / 2; o <= w / 2; o += .7f)
        SDL_RenderDrawLineF(R, x1 + nx * o, y1 + ny * o, x2 + nx * o, y2 + ny * o);
}
static void ring(float x, float y, float r, float t, uint32_t c) {
    for (float d = -r; d < r; d += 1) {
        float yy = d + .5f, o = std::sqrt(std::max(0.f, r * r - yy * yy)), ir = r - t;
        float in = std::fabs(yy) < ir ? std::sqrt(ir * ir - yy * yy) : 0;
        if (in > 0) {
            box(x - o, y + d, o - in, 1, c);
            box(x + in, y + d, o - in, 1, c);
        } else box(x - o, y + d, 2 * o, 1, c);
    }
}
static void disc(float x, float y, float r, uint32_t c) {
    for (float d = -r; d < r; d += 1) {
        float yy = d + .5f, h = std::sqrt(std::max(0.f, r * r - yy * yy));
        box(x - h, y + d, 2 * h, 1, c);
    }
}
static void tri(float ax, float ay, float bx, float by, float cx, float cy, uint32_t c) {
    float lo = std::min({ay, by, cy}), hi = std::max({ay, by, cy});
    for (float y = lo; y < hi; y += 1) {
        float x0 = 1e9f, x1 = -1e9f, yy = y + .5f;
        auto edge = [&](float px, float py, float qx, float qy) {
            if ((yy < py) == (yy < qy)) return;
            float x = px + (qx - px) * (yy - py) / (qy - py);
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
        };
        edge(ax, ay, bx, by);
        edge(bx, by, cx, cy);
        edge(cx, cy, ax, ay);
        if (x1 > x0) box(x0, y, x1 - x0, 1, c);
    }
}
static void arrowHead(float x, float y, int d, float s, uint32_t c) {   // triangle pointing in direction d
    float fx = gv::DX[d], fy = gv::DY[d];
    tri(x + fx * s, y + fy * s, x - fx * s - fy * s, y - fy * s + fx * s, x - fx * s + fy * s, y - fy * s - fx * s, c);
}

// ---------------------------------------------------------------- text (cached textures)
struct Tex { SDL_Texture* t; int w, h; };
static std::unordered_map<string, Tex> texCache;
static void text(const string& s, float x, float y, uint32_t c = 0xd8d4c4ff, TTF_Font* f = nullptr) {
    if (s.empty()) return;
    if (!f) f = F;
    string key = s + '\n' + std::to_string(c >> 8) + (f == FBIG ? "B" : "");
    auto it = texCache.find(key);
    if (it == texCache.end()) {
        SDL_Color k{Uint8(c >> 24), Uint8(c >> 16), Uint8(c >> 8), 255};
        SDL_Surface* u = TTF_RenderUTF8_Solid(f, s.c_str(), k);
        if (!u) return;
        Tex t{SDL_CreateTextureFromSurface(R, u), u->w, u->h};
        SDL_FreeSurface(u);
        if (texCache.size() > 700) {
            for (auto& e : texCache) SDL_DestroyTexture(e.second.t);
            texCache.clear();
        }
        it = texCache.emplace(key, t).first;
    }
    SDL_SetTextureAlphaMod(it->second.t, Uint8((c & 255) * GA));
    SDL_FRect r{std::floor(x), std::floor(y), (float)it->second.w, (float)it->second.h};
    SDL_RenderCopyF(R, it->second.t, nullptr, &r);
}
static float textW(const string& s, TTF_Font* f = nullptr) {
    int w = 0, h = 0;
    TTF_SizeUTF8(f ? f : F, s.c_str(), &w, &h);
    return w;
}
static void textC(const string& s, float cx, float y, uint32_t c = 0xd8d4c4ff, TTF_Font* f = nullptr) {
    text(s, cx - textW(s, f) / 2, y, c, f);
}

// Greek zone letters are drawn as shapes: 0 alpha, 1 beta, 2 psi, 3 omega.
static void greek(int g, float cx, float cy, float s, uint32_t c, float w) {
    static const std::vector<std::vector<float>> shape[4] = {
        {{.9f, -.8f, .4f, -.1f, -.1f, .55f, -.5f, .75f, -.85f, .35f, -.85f, -.35f, -.5f, -.75f, -.1f, -.55f, .4f, .1f, .9f, .8f}},
        {{-.55f, 1.3f, -.55f, -.7f, -.2f, -1.1f, .3f, -1.05f, .5f, -.65f, .3f, -.2f, -.15f, -.05f, .35f, .05f, .65f, .4f, .45f, .85f, 0, 1.0f, -.55f, .7f}},
        {{0, -1.1f, 0, 1.2f}, {-.85f, -.75f, -.75f, .05f, -.4f, .45f, 0, .55f, .4f, .45f, .75f, .05f, .85f, -.75f}},
        {{-.55f, -.7f, -.9f, -.1f, -.85f, .5f, -.45f, .8f, -.1f, .6f, 0, 0, .1f, .6f, .45f, .8f, .85f, .5f, .9f, -.1f, .55f, -.7f}}};
    for (const auto& p : shape[g])
        for (size_t i = 0; i + 3 < p.size(); i += 2) {
            stroke(cx + p[i] * s, cy + p[i + 1] * s, cx + p[i + 2] * s, cy + p[i + 3] * s, w, c);
            if (w > 3) disc(cx + p[i + 2] * s, cy + p[i + 3] * s, w / 2, c);
        }
}

static const uint32_t MATCOL[gv::NMAT] = {0xb08a74ff, 0xe4833cff, 0xe6d84cff, 0x45464eff, 0xbfe6ffff, 0xf4f4f4ff, 0xf2a8b2ff,
                                          0xdfe8ffff, 0xf0808cff, 0x9ab0a0ff, 0x9fe0b0ff, 0x4fd0a0ff, 0x8fa0b8ff};
// A molecule drawn to fit in a square of side `size`.
static void molIcon(int m, float cx, float cy, float size) {
    const gv::Material& M = gv::MATS[m];
    int mx = 0, my = 0;
    for (int i = 0; i < M.na; i++) mx = std::max<int>(mx, M.a[i].x), my = std::max<int>(my, M.a[i].y);
    float cell = size / std::max(std::max(mx, my) + 1.f, 1.25f), r = cell * .46f;
    auto px = [&](int i) { return cx + (M.a[i].x - mx / 2.f) * cell; };
    auto py = [&](int i) { return cy + (M.a[i].y - my / 2.f) * cell; };
    for (int i = 0; i < M.nb; i++) {
        int a = M.b[i].a, b = M.b[i].b, n = M.b[i].order;
        bool hor = M.a[a].y == M.a[b].y;
        for (int o = 0; o < n; o++) {
            float off = (o - (n - 1) / 2.f) * r * .7f;
            stroke(px(a) + (hor ? 0 : off), py(a) + (hor ? off : 0), px(b) + (hor ? 0 : off), py(b) + (hor ? off : 0),
                   std::max(1.5f, r * .3f), 0xe8e8e8ff);
        }
    }
    for (int i = 0; i < M.na; i++) {
        float rr = M.na > 1 ? std::max(r * .78f, size * .15f) : r;
        disc(px(i), py(i), rr, 0x101010ff);
        disc(px(i), py(i), rr - std::max(1.f, rr * .12f), M.na > 1 ? gv::ELEM[M.a[i].el].color : MATCOL[m]);
        if (rr >= 10) {
            const char* sym = gv::ELEM[M.a[i].el].sym;
            textC(sym, px(i), py(i) - 8, m == gv::MC ? 0xf0f0f0ff : 0x101010ff);
        }
    }
}

// ---------------------------------------------------------------- terrain
static float hashf(int x, int y, int s) {
    uint32_t h = x * 374761393u + y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65535.f;
}
static float vnoise(float x, float y, int s) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hashf(ix, iy, s), b = hashf(ix + 1, iy, s), c = hashf(ix, iy + 1, s), d = hashf(ix + 1, iy + 1, s);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
// One texture per sector at 16 px per tile: snow, dead ground, frozen lakes, dead trees and ore.
static SDL_Texture* makeTerrain(const gv::Sector& s, int sn) {
    const int W = gv::MW * 16, H = gv::MH * 16;
    std::vector<uint32_t> px(W * H);
    auto set = [&](int x, int y, int r, int g, int b) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        auto cl = [](int v) { return (uint32_t)std::clamp(v, 0, 255); };
        px[y * W + x] = cl(r) << 24 | cl(g) << 16 | cl(b) << 8 | 255;
    };
    const float snowCut[3] = {.62f, .52f, .36f};
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float n = vnoise(x / 90.f, y / 90.f, sn * 7 + 1) * .7f + vnoise(x / 24.f, y / 24.f, sn * 7 + 2) * .3f;
            float d = vnoise(x / 9.f, y / 9.f, 5), g = hashf(x, y, sn) - .5f;
            float lake = vnoise(x / 70.f, y / 70.f, sn * 7 + 4);
            if (lake > .76f) {
                int k = (int)(d * 18 + g * 8);
                bool crack = std::fabs(vnoise(x / 17.f, y / 17.f, 11) - .5f) < .018f;
                set(x, y, 88 + k + crack * 60, 116 + k + crack * 60, 136 + k + crack * 60);
            } else if (n + g * .06f < snowCut[sn]) {
                int k = (int)(d * 26 + g * 10) - 13;
                set(x, y, 164 + k, 174 + k, 184 + k);
                if (hashf(x, y, 91) > .996f) set(x, y, 228, 234, 240);
            } else {
                int k = (int)(d * 26 + g * 22) - 16;
                if (sn == 2) set(x, y, 82 + k, 70 + k, 58 + k);
                else set(x, y, 84 + k, 80 + k, 68 + k);
                if (n + g * .2f < snowCut[sn] + .05f && hashf(x, y, 3) > .55f) set(x, y, 146, 154, 162);
            }
        }
    auto nearBase = [&](int tx, int ty) { return tx >= 19 && tx < 28 && ty >= 11 && ty < 21; };
    for (int i = 0; i < 260; i++) {                      // tufts of dead grass, stones
        int x = hashf(i, 1, sn + 20) * W, y = hashf(i, 2, sn + 20) * H;
        if (i % 3) {
            for (int b = -2; b <= 2; b++)
                for (int j = 0; j < 4 - std::abs(b); j++) set(x + b * 2 + (j > 1 ? b / 2 : 0), y - j, 138, 118, 74);
        } else {
            for (int j = -3; j <= 2; j++)
                for (int k = -4; k <= 4; k++)
                    if (k * k + j * j * 2 < 17) set(x + k, y + j, j < -1 ? 156 : 92, j < -1 ? 156 : 94, j < -1 ? 158 : 100);
        }
    }
    for (int i = 0; i < 110; i++) {                      // dead trees and snowy conifers
        int x = hashf(i, 3, sn + 40) * W, y = hashf(i, 4, sn + 40) * H;
        int tx = x / 16, ty = y / 16;
        if (tx < 0 || ty < 0 || tx >= gv::MW || ty >= gv::MH || s.ore[ty][tx] || nearBase(tx, ty)) continue;
        for (int j = -3; j < 4; j++)
            for (int k = -2; k < 11; k++)
                if (k * k / 36.f + j * j / 9.f < 1) set(x + k, y + j + 1, 66, 70, 76);   // shadow
        if (i % 3 == 0) {
            for (int h = 0; h < 22; h++) {
                int half = 1 + (22 - h) / 3 - (h % 6) / 2;
                for (int k = -half; k <= half; k++) set(x + k, y - h, 34, 52 + (k < 0 ? 14 : 0), 44);
                if (h % 6 == 5)
                    for (int k = -half; k <= 0; k++) set(x + k, y - h, 196, 206, 214);
            }
        } else {
            for (int h = 0; h < 19; h++) set(x, y - h, 40, 32, 28), set(x + 1, y - h, 62, 50, 42);
            for (int b = 5; b < 18; b += 4)
                for (int k = 1; k < 9 - b / 3; k++) {
                    int side = (b / 4 + i) % 2 ? 1 : -1;
                    set(x + side * k, y - b - k / 2, 40, 32, 28);
                    set(x - side * (k / 2), y - b - 2 - k / 2, 40, 32, 28);
                }
        }
    }
    for (int ty = 0; ty < gv::MH; ty++)                // ore veins
        for (int tx = 0; tx < gv::MW; tx++) {
            if (!s.ore[ty][tx]) continue;
            uint32_t c = MATCOL[s.ore[ty][tx] - 1];
            int cr = c >> 24, cg = (c >> 16) & 255, cb = (c >> 8) & 255;
            for (int i = 0; i < 4; i++) {
                int x = tx * 16 + 3 + int(hashf(tx, ty, i * 2 + 60) * 10), y = ty * 16 + 3 + int(hashf(tx, ty, i * 2 + 61) * 10);
                int sz = 2 + (i % 2);
                for (int j = -sz - 1; j <= sz + 1; j++)
                    for (int k = -sz - 1; k <= sz + 1; k++) {
                        int m = std::abs(j) + std::abs(k);
                        if (m > sz + 1) continue;
                        int light = (j + k < 0) ? 38 : -20;
                        if (m == sz + 1) set(x + k, y + j, 28, 26, 26);
                        else set(x + k, y + j, cr + light, cg + light, cb + light);
                    }
            }
        }
    SDL_Surface* u = SDL_CreateRGBSurfaceWithFormatFrom(px.data(), W, H, 32, W * 4, SDL_PIXELFORMAT_RGBA8888);
    if (!u) return nullptr;
    SDL_Texture* t = SDL_CreateTextureFromSurface(R, u);
    SDL_FreeSurface(u);
    return t;
}

// ---------------------------------------------------------------- sprites
static void star(float x, float y, float r, uint32_t c) {
    float px[10], py[10];
    for (int i = 0; i < 10; i++) {
        float a = -1.5708f + i * .62832f, q = i % 2 ? r * .42f : r;
        px[i] = x + std::cos(a) * q;
        py[i] = y + std::sin(a) * q;
    }
    for (int i = 0; i < 10; i++) tri(x, y, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], c);
}
static float segDist(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    return std::hypot(px - ax - t * dx, py - ay - t * dy);
}
static bool emblem(float u, float v) {      // hammer and sickle in an 18x18 square
    float dx = u - 9.5f, dy = v - 8, d = std::hypot(dx, dy), a = std::atan2(dy, dx) * 57.3f;
    if (d > 4.6f && d < 6.5f && a > -105 && a < 130) return true;
    return segDist(u, v, 5.6f, 12.6f, 3.4f, 15) < 1.2f || segDist(u, v, 6, 7, 14.5f, 15.5f) < 1.0f ||
           segDist(u, v, 4, 8.2f, 8, 4.2f) < 1.6f;
}
// Waving red flag on a pole whose foot is at (x, y).
static void flag(float x, float y, float u) {
    box(x - 1.5f * u, y - 50 * u, 3 * u, 50 * u, 0x2a2a2cff);
    box(x - .5f * u, y - 50 * u, u, 50 * u, 0x9a9a92ff);
    disc(x, y - 51 * u, 2.5f * u, 0xd8b040ff);
    for (int col = 0; col < 40; col++) {
        float off = std::sin(col * .2f - clockT * 5) * 2.6f * u * (col / 40.f);
        float top = y - 49 * u + off, px = x + 1.5f * u + col * u;
        float shade = std::cos(col * .2f - clockT * 5);
        box(px, top, u + .6f, 26 * u, shade > .3f ? 0xd23228ff : shade < -.3f ? 0x931d18ff : 0xb8261eff);
        if (col >= 2 && col < 20)
            for (int row = 0; row < 18; row++)
                if (emblem(col - 2, row)) box(px, top + (row + 6) * u, u + .6f, u + .4f, 0xffd23fff);
    }
    star(x + 13 * u, y - 46 * u, 3.4f * u, 0xffd23fff);
}
static void slab(float x, float y, float s, float u, uint32_t face) {   // concrete base with bevel and rivets
    box(x + 4 * u, y + 5 * u, s, s, 0x00000066);
    box(x, y, s, s, 0x15171aff);
    box(x + 1.5f * u, y + 1.5f * u, s - 3 * u, s - 3 * u, 0x8a8a7cff);
    box(x + 3 * u, y + 3 * u, s - 4.5f * u, s - 4.5f * u, face);
    for (int i = 0; i < 4; i++) disc(x + (i % 2 ? s - 5.5f * u : 5.5f * u), y + (i / 2 ? s - 5.5f * u : 5.5f * u), 1.4f * u, 0x1c1c1cff);
}
static void stripes(float x, float y, float w, float h) {
    box(x, y, w, h, 0xd0a428ff);
    for (float i = 0; i + h / 2 < w; i += h * 1.6f) box(x + i, y, h * .8f, h, 0x151515ff);
}
// A straight piece of pipe from the centre of a tile to side d.
static void pipeArm(float cx, float cy, int d, float u, float swell, bool flange = true) {
    float ex = cx + gv::DX[d] * 16 * u, ey = cy + gv::DY[d] * 16 * u;
    stroke(cx, cy, ex, ey, (17 + swell) * u, 0x17181aff);
    stroke(cx, cy, ex, ey, (13 + swell) * u, 0x8c949aff);
    float ox = d % 2 ? -3 * u : 0, oy = d % 2 ? 0 : -3 * u;
    stroke(cx + ox, cy + oy, ex + ox, ey + oy, 3 * u, 0xd2d8dcff);
    if (!flange) return;
    float fx = ex - gv::DX[d] * 2.5f * u, fy = ey - gv::DY[d] * 2.5f * u;
    float w = d % 2 ? 21 * u : 5 * u, h = d % 2 ? 5 * u : 21 * u;
    box(fx - w / 2, fy - h / 2, w, h, 0x17181aff);
    box(fx - w / 2 + u, fy - h / 2 + u, w - 2 * u, h - 2 * u, 0x70787eff);
}
static void drawPipe(float x, float y, float u, int mask, int out, float phase) {
    float cx = x + 16 * u, cy = y + 16 * u, swell = phase < .18f ? 1.5f : 0;
    for (int d = 0; d < 4; d++)
        if (mask >> d & 1) pipeArm(cx, cy, d, u, swell);
    disc(cx, cy, (9 + swell / 2) * u, 0x17181aff);
    disc(cx, cy, (7.2f + swell / 2) * u, 0x8c949aff);
    arrowHead(cx, cy, out, 4.2f * u, phase < .3f ? 0xffd37fff : 0x5a4a2aff);
}
// Port markers: green arrow = input, orange arrow = output.
static void drawPorts(int kind, int dir, float x, float y, float u) {
    gv::Port p[4];
    int n = gv::ports(kind, 0, 0, dir, p);
    auto mark = [&](int cellx, int celly, int side, bool in) {
        float cx = x + (cellx * 32 + 16 + gv::DX[side] * 14) * u, cy = y + (celly * 32 + 16 + gv::DY[side] * 14) * u;
        float w = side % 2 ? 16 * u : 8 * u, h = side % 2 ? 8 * u : 16 * u;
        box(cx - w / 2, cy - h / 2, w, h, 0x101112ff);
        arrowHead(cx, cy, in ? gv::opp(side) : side, 4 * u, in ? 0x5ee684ff : 0xffa63aff);
    };
    for (int i = 0; i < n; i++) mark(p[i].x, p[i].y, p[i].side, p[i].in);
    if (kind == gv::SORTER || kind == gv::GATE) mark(0, 0, dir, false);
}
static void drawReactorCase(float x, float y, float s, float u, bool splitter, const gv::Rx* r, float phase) {
    slab(x, y, s, u, 0x4a4c46ff);
    float ix = x + 8 * u, iy = y + 16 * u, iw = s - 16 * u, ih = s - 34 * u, c = iw / gv::RW, rh = ih / gv::RH;
    box(ix - 2 * u, iy - 12 * u, iw + 4 * u, ih + 26 * u, 0xb4b4aaff);
    box(ix, iy - 10 * u, iw, ih + 22 * u, 0x07080aff);
    for (int i = 0; i < 2; i++) {                       // chimneys
        float cx = x + (i ? s - 13 * u : 13 * u);
        disc(cx, y + 7 * u, 7 * u, 0x17181aff);
        disc(cx, y + 7 * u, 5 * u, 0x8a3a26ff);
        disc(cx, y + 7 * u, 3 * u, 0x0a0a0aff);
    }
    auto CX = [&](float gx) { return ix + (gx + .5f) * c; };
    auto CY = [&](float gy) { return iy + (gy + .5f) * rh; };
    for (int i = 0; i < 4; i++) ring(ix + (4.5f + i % 2) * c, iy + (3.5f + i / 2) * rh, c * .42f, 1.5f * u, 0x6c6c6cff);
    greek(0, ix + 2 * c, iy + 2 * rh, 8 * u, 0x555555ff, 1.6f * u);
    greek(splitter ? 2 : 3, ix + 8 * c, iy + (splitter ? 2 : 4) * rh, 8 * u, 0x555555ff, 1.6f * u);
    greek(splitter ? 3 : 1, ix + (splitter ? 8 : 2) * c, iy + 6 * rh, 8 * u, 0x555555ff, 1.6f * u);
    if (r) {
        for (int k = 0; k < 2; k++) {
            uint32_t col = k ? 0x4d7cffff : 0xe8322dff;
            for (int q = 0; q < gv::RCELLS; q++) {
                int gx = q % gv::RW, gy = q / gv::RW;
                if (r->arrow[k][q]) {
                    int d = r->arrow[k][q] - 1;
                    stroke(CX(gx), CY(gy), CX(gx) + gv::DX[d] * c, CY(gy) + gv::DY[d] * rh, 1.2f * u, col);
                }
                if (r->code[k][q]) disc(CX(gx) + k * 2 * u, CY(gy) + k * 2 * u, 2.6f * u, col);
            }
            const gv::Waldo& w = r->w[k];
            if (w.on) ring(CX(w.px + (w.x - w.px) * phase), CY(w.py + (w.y - w.py) * phase), 5 * u, 1.5f * u, col);
        }
        for (int i = 0; i < r->na; i++) {
            const gv::Atom& a = r->at[i];
            disc(CX(a.px + (a.x - a.px) * phase), CY(a.py + (a.y - a.py) * phase), 4.6f * u, gv::ELEM[a.el].color);
        }
    }
    if (u >= .7f && GA > .9f) {
        textC(splitter ? "SPLITTER" : "SYNTHESIS", x + s / 2, y + s - 19 * u, 0xe8e4d4ff);
        if (r) {
            const char* st = r->error ? "ERROR" : !r->running ? "STOPPED" : (r->w[0].wait || r->w[1].wait) ? "WAITING" : "RUNNING";
            textC(st, x + s / 2, iy - 11 * u, r->error ? 0xff5040ff : !r->running ? 0xffd23fff : 0x70b0ffff);
        }
    }
}
static void drawCore(float x, float y, float u) {
    float s = 96 * u, cx = x + s / 2, cy = y + s / 2 + 3 * u;
    slab(x, y, s, u, 0x55574fff);
    stripes(x + 8 * u, y + s - 9 * u, s - 16 * u, 5 * u);
    for (int i = 0; i < 2; i++) {                       // side tanks and pipes
        float tx = x + (i ? s - 17 * u : 17 * u);
        stroke(tx, y + 20 * u, cx, cy, 7 * u, 0x2a2c2eff);
        stroke(tx, y + 20 * u, cx, cy, 4 * u, 0x8c949aff);
        disc(tx, y + 20 * u, 11 * u, 0x1c1e20ff);
        disc(tx, y + 20 * u, 9 * u, 0x6e756cff);
        disc(tx - 2 * u, y + 18 * u, 4 * u, 0x98a094ff);
    }
    disc(cx + 5 * u, cy + 6 * u, 35 * u, 0x00000077);   // silo
    disc(cx, cy, 35 * u, 0x1a1c1dff);
    disc(cx, cy, 33 * u, 0x63665eff);
    disc(cx - 3 * u, cy - 3 * u, 28 * u, 0x8b8e84ff);
    ring(cx, cy, 25 * u, 3 * u, 0x50534cff);
    for (int i = 0; i < 12; i++) {
        float a = i * .5236f;
        stroke(cx + std::cos(a) * 25 * u, cy + std::sin(a) * 25 * u, cx + std::cos(a) * 33 * u, cy + std::sin(a) * 33 * u, 2 * u, 0x3c3f3aff);
        disc(cx + std::cos(a + .26f) * 29 * u, cy + std::sin(a + .26f) * 29 * u, 1.4f * u, 0xcacabcff);
    }
    for (int i = 0; i < 5; i++) box(cx + (-20 + i * 9) * u, cy + 24 * u, 2.5f * u, (5 + i * 3 % 7) * u, 0x7a4428aa);   // rust
    for (int i = 0; i < 6; i++) box(cx + 14 * u, cy + (2 + i * 4) * u, 9 * u, 1.5f * u, 0x26282aff);                  // ladder
    disc(cx - 9 * u, cy + 9 * u, 9 * u, 0x2a2c2eff);
    ring(cx - 9 * u, cy + 9 * u, 7 * u, 2 * u, 0x9a9e94ff);
    star(cx + 9 * u, cy - 9 * u, 9 * u, 0xc0291fff);
    flag(cx - 8 * u, cy - 4 * u, u);
}

// Draws a building. b and s are null for menu icons and placement ghosts.
static void drawBuilding(int kind, int dir, float x, float y, float u, const gv::Bd* b, const gv::Sector* s,
                         float phase = 1, uint32_t pulses = 0) {
    using namespace gv;
    float sz = KIND[kind].size * 32 * u, cx = x + sz / 2, cy = y + sz / 2;
    switch (kind) {
        case PIPE: {
            int mask = 1 << dir;
            if (s && b)
                for (int d = 0; d < 4; d++) {             // connect the arms that actually feed this pipe
                    int j = bdAt(*s, b->x + DX[d], b->y + DY[d]);
                    if (j < 0 || d == dir) continue;
                    const Bd& q = s->b[j];
                    int toMe = opp(d);
                    bool feeds = ((q.kind == PIPE || q.kind == BRIDGE) && q.dir == toMe) ||
                                 ((q.kind == SORTER || q.kind == GATE) && q.dir != opp(toMe)) ||
                                 q.kind == ROUTER || q.kind == JUNCTION;
                    Port p[4];
                    int n = ports(q.kind, q.x, q.y, q.dir, p);
                    for (int i = 0; i < n; i++)
                        if (!p[i].in && p[i].side == toMe && p[i].x == b->x + DX[d] && p[i].y == b->y + DY[d]) feeds = true;
                    if (feeds) mask |= 1 << d;
                }
            if (mask == (1 << dir)) mask |= 1 << opp(dir);
            drawPipe(x, y, u, mask, dir, phase);
            return;
        }
        case JUNCTION:
            slab(x, y, sz, u, 0x44463fff);
            pipeArm(cx, cy, 1, u, 0); pipeArm(cx, cy, 3, u, 0);
            box(x + 2 * u, cy - 11 * u, 28 * u, 22 * u, 0x00000066);
            pipeArm(cx, cy, 0, u, 0); pipeArm(cx, cy, 2, u, 0);
            return;
        case ROUTER:
            slab(x, y, sz, u, 0x565048ff);
            for (int d = 0; d < 4; d++) pipeArm(cx, cy, d, u, 0, false);
            disc(cx, cy, 11 * u, 0x17181aff);
            disc(cx, cy, 9 * u, 0xa0522aff);
            arrowHead(cx, cy, b ? b->rr & 3 : 0, 5 * u, 0xffd37fff);
            return;
        case SORTER: case GATE: {
            slab(x, y, sz, u, kind == SORTER ? 0x3c5046ff : 0x50463cff);
            pipeArm(cx, cy, opp(dir), u, 0, false);
            pipeArm(cx, cy, dir, u, 0, false);
            disc(cx, cy, 10 * u, 0x141516ff);
            if (kind == SORTER) {
                if (b && b->filter) molIcon(b->filter - 1, cx, cy, 15 * u);
                else text("?", cx - 4, cy - 8, 0xffd37fff);
            } else {
                arrowHead(cx + DX[dir] * 3 * u, cy + DY[dir] * 3 * u, dir, 5 * u, 0xffd37fff);
                arrowHead(cx - DX[dir] * 5 * u, cy - DY[dir] * 5 * u, (dir + 1) & 3, 3 * u, 0x8c949aff);
            }
            drawPorts(kind, dir, x, y, u);
            return;
        }
        case BRIDGE: {
            slab(x, y, sz, u, 0x3f4a52ff);
            pipeArm(cx, cy, opp(dir), u, 0); pipeArm(cx, cy, dir, u, 0);
            int side = (dir + 1) & 3;
            for (int i = -1; i <= 1; i += 2)
                box(cx + DX[side] * i * 11 * u - 3 * u, cy + DY[side] * i * 11 * u - 3 * u, 6 * u, 6 * u, 0xc03a28ff);
            arrowHead(cx, cy, dir, 5 * u, 0xffd37fff);
            return;
        }
        case UNLOADER:
            slab(x, y, sz, u, 0x5a3430ff);
            pipeArm(cx, cy, dir, u, 0);
            stroke(cx - DX[dir] * 14 * u, cy - DY[dir] * 14 * u, cx, cy, 5 * u, 0xd0a428ff);
            disc(cx, cy, 10 * u, 0x141516ff);
            if (b && b->filter) molIcon(b->filter - 1, cx, cy, 15 * u);
            else text("?", cx - 4, cy - 8, 0xffd37fff);
            drawPorts(kind, dir, x, y, u);
            return;
        case WALL:
            slab(x, y, sz, u, 0x6a6a62ff);
            box(x + 4 * u, y + 15 * u, 24 * u, 2 * u, 0x3a3a36ff);
            box(x + 15 * u, y + 4 * u, 2 * u, 11 * u, 0x3a3a36ff);
            box(x + 9 * u, y + 17 * u, 2 * u, 11 * u, 0x3a3a36ff);
            stripes(x + 3 * u, y + 24 * u, 26 * u, 4 * u);
            return;
        case STEELWALL:
            slab(x, y, sz, u, 0x3c454eff);
            stroke(x + 6 * u, y + 6 * u, x + 26 * u, y + 26 * u, 3 * u, 0x6c7884ff);
            stroke(x + 26 * u, y + 6 * u, x + 6 * u, y + 26 * u, 3 * u, 0x6c7884ff);
            star(cx, cy, 6 * u, 0xb0281eff);
            return;
        case DRILL: {
            disc(cx + 4 * u, cy + 6 * u, 36 * u, 0x14100c44);   // soot
            slab(x, y, sz, u, 0x5e4636ff);
            stripes(x + 7 * u, y + sz - 10 * u, sz - 14 * u, 5 * u);
            disc(cx, cy, 20 * u, 0x131415ff);
            disc(cx, cy, 17 * u, 0x3a3d40ff);
            float step = b ? (pulses + std::min(1.f, phase * 2.5f)) * .7f : 0;
            float thump = b && phase < .2f ? 2 * u : 0;
            for (int i = 0; i < 3; i++) {
                float a = step + i * 2.0944f;
                stroke(cx, cy, cx + std::cos(a) * (16 * u - thump), cy + std::sin(a) * (16 * u - thump), 5 * u, 0xb8c0c4ff);
            }
            disc(cx, cy, 7 * u + thump, 0x202224ff);
            disc(cx, cy, 4.5f * u, b && b->filter ? MATCOL[b->filter - 1] : 0x80807aff);
            disc(x + 11 * u, y + 11 * u, 6 * u, 0x17181aff);
            disc(x + 11 * u, y + 11 * u, 3.5f * u, 0x080808ff);
            for (int i = 0; i < 4; i++)
                box(x + (10 + i * 5) * u, y + sz - 17 * u, 3 * u, 3 * u, b && b->timer > i ? 0x5ee684ff : 0x26282aff);
            drawPorts(kind, dir, x, y, u);
            return;
        }
        case TURRET: {
            slab(x, y, sz, u, 0x55574fff);
            disc(cx, cy, 25 * u, 0x1c1e20ff);
            disc(cx, cy, 22 * u, 0x74786eff);
            float a = b ? b->aim : dir * 1.5708f, ex = std::cos(a), ey = std::sin(a);
            disc(cx, cy, 14 * u, 0x8e2a20ff);
            for (int i = -1; i <= 1; i += 2)
                stroke(cx - ey * i * 4 * u, cy + ex * i * 4 * u, cx + ex * 31 * u - ey * i * 4 * u, cy + ey * 31 * u + ex * i * 4 * u, 4.5f * u, 0x151617ff);
            disc(cx, cy, 8 * u, 0x3a3d40ff);
            star(cx, cy, 6 * u, 0xd0a428ff);
            if (b && b->flash > 0) disc(cx + ex * 35 * u, cy + ey * 35 * u, 6 * u, 0xffd060ff);
            if (b) {
                box(x + 8 * u, y + sz - 9 * u, 48 * u, 4 * u, 0x151617ff);
                box(x + 8 * u, y + sz - 9 * u, b->ammo * 1.2f * u, 4 * u, b->steel ? 0x9fc4e8ff : 0x5ee684ff);
                if (!b->ammo) text("NO AMMO", cx - 28, y - 2, 0xff5040ff);
            }
            drawPorts(kind, dir, x, y, u);
            return;
        }
        case SYNTH: case SPLITTER:
            drawReactorCase(x, y, sz, u, kind == SPLITTER, s && b && b->rx >= 0 ? &s->rx[b->rx] : nullptr, phase);
            drawPorts(kind, dir, x, y, u);
            return;
        case TERMINAL:
            slab(x, y, sz, u, 0x474b52ff);
            stripes(x + 5 * u, y + 5 * u, sz - 10 * u, 5 * u);
            for (int i = 0; i < 2; i++) box(x + 6 * u, y + (26 + i * 16) * u, sz - 12 * u, 3 * u, 0xaeb4baff);
            for (int i = 0; i < 7; i++) box(x + (8 + i * 7.5f) * u, y + 23 * u, 3 * u, 24 * u, 0x3a2c22ff);
            box(x + 18 * u, y + 20 * u, 28 * u, 30 * u, 0x8e2a20ff);
            frame(x + 18 * u, y + 20 * u, 28 * u, 30 * u, 0x1a1c1dff, 2 * u);
            star(cx, y + 35 * u, 9 * u, 0xffd23fff);
            drawPorts(kind, dir, x, y, u);
            return;
        case CORE:
            drawCore(x, y, u);
            drawPorts(kind, 0, x, y, u);
            return;
        default: return;
    }
}
