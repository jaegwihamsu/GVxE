// GVxE - C++17 + SDL2.  Screens, input, HUD, audio.  Rules: sim.h.  Drawing: art.h.
// Read GVXE.txt before changing anything, and record your change there.
#include <atomic>
#include <csignal>
#include <cstdarg>
#include <ctime>
#include <exception>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#include "art.h"
using namespace gv;

// ================================================================ error log
static char logPath[1024] = "gvxe.log";
static void logMsg(const char* fmt, ...) {
    FILE* f = std::fopen(logPath, "a");
    if (!f) return;
    char when[32];
    time_t t = time(nullptr);
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", localtime(&t));
    std::fprintf(f, "[%s] ", when);
    va_list a;
    va_start(a, fmt);
    std::vfprintf(f, fmt, a);
    va_end(a);
    std::fputc('\n', f);
    std::fclose(f);
}
static void crashHandler(int sig) {
    int fd = open(logPath, O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (fd >= 0) {
        const char m[] = "\n*** CRASH - backtrace follows ***\n";
        if (write(fd, m, sizeof m - 1) > 0) {
            void* bt[40];
            backtrace_symbols_fd(bt, backtrace(bt, 40), fd);
        }
        close(fd);
    }
    signal(sig, SIG_DFL);
    raise(sig);
}
static void fatal(const char* what, const char* detail) {
    logMsg("FATAL %s: %s", what, detail);
    string m = string(what) + ": " + detail + "\nSee " + logPath;
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "GVxE", m.c_str(), nullptr);
    std::fprintf(stderr, "%s\n", m.c_str());
}

// ================================================================ state
enum Screen { S_MENU, S_FIELD, S_MAP, S_REACTOR, S_BOOK };
static World w;
static Screen screen = S_MENU, bookBack = S_FIELD;
static SDL_Window* win;
static int mx, my, tool = NONE, rot = 0, category = 1, slotNo = 1, picker = -1, openBd = -1;
static bool clk, rclk, freeCam, paused, fullscreen, quitGame, testing;
static Uint32 buttons;
static float camx, camy, zoom = 1, acc, phase = 1, toastT, fireCd, muzzle, confirmT, barX = 640, barW;
static bool fireTap;
static int speed = 0, confirmDel = 0;
static const float PERIOD[3] = {.4f, .2f, .1f};
static string tip, tip2, toast;
static Rx testRx;
static SDL_Texture* terrain[NSEC];
static std::atomic<float> sfx{0}, thumpA{0}, bang{0};
static std::atomic<bool> music{true};

struct Part { float x, y, vx, vy, life, max, r; uint32_t c; int kind; float x2, y2; };   // 0 puff 1 spark 2 tracer 3 decal
static std::vector<Part> parts;
struct Flake { float x, y, v, s; };
static Flake flakes[170];

static float rnd(float a, float b) { return a + (b - a) * (std::rand() % 1000) / 1000.f; }
struct Prog { uint8_t code[2][RCELLS], arrow[2][RCELLS]; };
static std::vector<Prog> undoStack, redoStack;
static void addPart(Part p) {
    if (parts.size() < 1400) parts.push_back(p);
}
static void puffs(float x, float y, int n, uint32_t c, float r) {
    for (int i = 0; i < n; i++) {
        float l = rnd(.8f, 1.7f);
        addPart({x + rnd(-4, 4), y + rnd(-4, 4), rnd(-6, 16), rnd(-34, -14), l, l, r * rnd(.6f, 1.3f), c, 0, 0, 0});
    }
}
static void sparks(float x, float y, int n, uint32_t c, float v) {
    for (int i = 0; i < n; i++) {
        float l = rnd(.15f, .45f);
        addPart({x, y, rnd(-v, v), rnd(-v, v), l, l, rnd(1, 2.5f), c, 1, 0, 0});
    }
}

// ================================================================ small UI helpers
static bool hover(float x, float y, float wd, float h) { return mx >= x && mx < x + wd && my >= y && my < y + h; }
static bool click(float x, float y, float wd, float h) {
    if (!clk || !hover(x, y, wd, h)) return false;
    clk = false;
    sfx = .12f;
    return true;
}
static void hudPanel(float x, float y, float wd, float h) {
    box(x, y, wd, h, 0x0b0c0de0);
    frame(x, y, wd, h, 0x55585cff, 2);
}
static bool hudBtn(float x, float y, float wd, float h, const string& label, bool on = false) {
    bool hv = hover(x, y, wd, h);
    box(x, y, wd, h, on ? 0x4a3c22ff : hv ? 0x2c3034ff : 0x17191bff);
    frame(x, y, wd, h, on ? 0xffd37fff : 0x4c5054ff, 2);
    textC(label, x + wd / 2, y + h / 2 - 8, on ? 0xffd37fff : 0xd8d4c4ff);
    return click(x, y, wd, h);
}
static std::vector<string> wrap(const string& s, size_t n) {
    std::vector<string> out;
    string line, word;
    for (size_t i = 0; i <= s.size(); i++) {
        if (i < s.size() && s[i] != ' ') { word += s[i]; continue; }
        if (!line.empty() && line.size() + 1 + word.size() > n) out.push_back(line), line.clear();
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    }
    if (!line.empty()) out.push_back(line);
    return out;
}
static void drawTooltip() {
    if (tip.empty()) return;
    float wd = std::max(textW(tip), textW(tip2)) + 16, h = tip2.empty() ? 24 : 42;
    float x = std::min<float>(mx + 16, 1276 - wd), y = my + 18;
    if (y + h > 716) y = my - h - 6;
    hudPanel(x, y, wd, h);
    text(tip, x + 8, y + 4, 0xffd37fff);
    text(tip2, x + 8, y + 22, 0xc8c8c0ff);
}
static void snowfall(float dt) {
    for (Flake& f : flakes) {
        f.y += f.v * dt;
        f.x += (18 + std::sin(clockT + f.v) * 14) * dt;
        if (f.y > 720) f.y = -4, f.x = rnd(-100, 1280);
        if (f.x > 1280) f.x = -4;
        box(f.x, f.y, f.s, f.s, 0xf0f6ff90);
    }
}
static const char* matName(int item) { return item ? MATS[item - 1].name : "nothing"; }
static string rxStatus(const Rx& r) {
    if (r.error) return string("Error: ") + ERRTXT[r.error];
    if (!r.running) return "Stopped - press RUN";
    static const char* wt[] = {"", "Waiting for input α", "Waiting for input beta", "Waiting: output psi full",
                               "Waiting: output omega full", "Waiting on SYNC"};
    for (int k = 0; k < 2; k++)
        if (r.w[k].on && r.w[k].wait) return string(k ? "Blue: " : "Red: ") + wt[r.w[k].wait];
    if (r.warn) return "Molecule not in the handbook";
    return "Running";
}

// ================================================================ game management
static string savePath(int n) {
    char* p = SDL_GetPrefPath("linhadecinzas", "jogo");
    string s = string(p ? p : "") + "slot" + std::to_string(n) + ".gvx";
    SDL_free(p);
    return s;
}
static void save() {
    if (saveWorld(w, savePath(slotNo))) notice = "Game saved";
    else {
        notice = "Could not save - see gvxe.log";
        logMsg("save failed: %s", savePath(slotNo).c_str());
    }
}
static bool exists(const string& p) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (f) std::fclose(f);
    return f != nullptr;
}
static void resetView() {
    for (SDL_Texture*& t : terrain)
        if (t) SDL_DestroyTexture(t), t = nullptr;
    parts.clear();
    events.clear();
    tool = NONE;
    picker = openBd = -1;
    testing = freeCam = paused = false;
    acc = 0;
}
static void startGame(int n) {
    slotNo = n;
    if (exists(savePath(n))) {
        string why;
        if (!loadWorld(w, savePath(n), why)) {
            notice = "Cannot load this save (" + why + ")";
            logMsg("load %s: %s", savePath(n).c_str(), why.c_str());
            return;
        }
    } else newWorld(w, SDL_GetTicks());
    resetView();
    screen = S_FIELD;
}
static void openHandbook() {
    bookBack = screen;
    screen = S_BOOK;
}

// ================================================================ main menu
static void menuScreen(float dt) {
    for (int i = 0; i < 90; i++) box(0, i * 8, 1280, 8, (uint32_t)((10 + i / 3) << 24 | (14 + i / 8) << 16 | (20 + i / 9) << 8 | 255));
    for (int i = 0; i < 9; i++) {
        float x = i * 150 - 20, h = 110 + (i * 67) % 140;
        box(x, 720 - h, 110, h, 0x0b0d10ff);
        box(x + 62, 720 - h - 70, 22, 70, 0x0b0d10ff);
        box(x + 62, 720 - h - 62, 22, 6, 0x7a1f18ff);
        for (int j = 0; j < 6; j++) {
            float t = std::fmod(clockT * .25f + j / 6.f + i * .13f, 1.f);
            disc(x + 73 + t * 70, 720 - h - 78 - t * 140, 9 + t * 30, 0x9a949000 | (uint32_t)(70 * (1 - t)));
        }
        for (int j = 0; j < 4; j++) box(x + 14 + j * 24, 720 - h + 24, 8, 12, (i + j) % 3 ? 0xc89a3cff : 0x2a2418ff);
    }
    star(640, 74, 46, 0xb8261eff);
    star(640, 74, 24, 0xffd23fff);
    textC("GVxE", 640, 122, 0xf0e8d8ff, FBIG);
    textC("the dance of the machines", 640, 162, 0xc8b898ff);
    flag(150, 470, 4);
    for (int n = 1; n <= 3; n++) {
        float y = 130 + n * 66;
        bool has = exists(savePath(n));
        if (hudBtn(440, y, 290, 54, (has ? "Continue save " : "New game ") + std::to_string(n))) startGame(n);
        if (has && hudBtn(740, y, 100, 54, confirmDel == n ? "Sure?" : "Delete", confirmDel == n)) {
            if (confirmDel == n) std::remove(savePath(n).c_str()), confirmDel = 0;
            else confirmDel = n, confirmT = 3;
        }
    }
    if (hudBtn(440, 420, 400, 46, fullscreen ? "Fullscreen: ON" : "Fullscreen: OFF")) {
        fullscreen = !fullscreen;
        SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
    if (hudBtn(440, 474, 400, 46, music ? "Music: ON" : "Music: OFF")) music = !music;
    if (hudBtn(440, 528, 400, 46, "Quit")) quitGame = true;
    snowfall(dt);
}

// ================================================================ field (sector view)
static float sX(float x) { return (x - camx) * zoom + 640; }
static float sY(float y) { return (y - camy) * zoom + 360; }
static const std::vector<int> CATS[4] = {{DRILL}, {PIPE, ROUTER, JUNCTION, SORTER, GATE, BRIDGE, UNLOADER},
                                         {TURRET, WALL, STEELWALL}, {SYNTH, SPLITTER}};
static bool overUI() {
    if (hover(8, 8, 270, 106) || hover(1116, 8, 156, 108) || hover(1016, 464, 256, 248) || hover(8, 648, 300, 64)) return true;
    if (hover(barX, 8, barW, 42)) return true;
    return picker >= 0 && hover(420, 520, 440, 110);
}
static void walk(float dt) {
    Sector& s = w.s[w.cur];
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    float vx = k[SDL_SCANCODE_D] - k[SDL_SCANCODE_A], vy = k[SDL_SCANCODE_S] - k[SDL_SCANCODE_W];
    auto step = [&](float dx, float dy) {
        float x = s.px + dx, y = s.py + dy;
        for (int c = 0; c < 4; c++)
            if (!walkable(s, x + (c % 2 ? 6 : -6), y + (c / 2 ? 6 : -6))) return;
        s.px = x;
        s.py = y;
    };
    float ox = s.px, oy = s.py;
    step(vx * 100 * dt, 0);
    step(0, vy * 100 * dt);
    static float trail = 0;
    trail += std::hypot(s.px - ox, s.py - oy);
    if (trail > 11) {
        trail = 0;
        addPart({s.px + rnd(-3, 3), s.py + 6, 0, 0, 5, 5, 2.5f, 0x20242c70, 3, 0, 0});
    }
    float ax = k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT], ay = k[SDL_SCANCODE_DOWN] - k[SDL_SCANCODE_UP];
    if (ax || ay) freeCam = true, camx += ax * 520 * dt / zoom, camy += ay * 520 * dt / zoom;
    if (!freeCam) camx = s.px, camy = s.py;
    camx = std::clamp(camx, 0.f, (float)MW * TILE);
    camy = std::clamp(camy, 0.f, (float)MH * TILE);
    fireCd -= dt;
    muzzle -= dt;
    if ((fireTap || k[SDL_SCANCODE_SPACE]) && fireCd <= 0 && !paused) {
        if (shoot(w, std::atan2((my - 360) / zoom + camy - s.py, (mx - 640) / zoom + camx - s.px))) {
            bang = .35f;
            muzzle = .06f;
            fireCd = .22f;
        } else fireCd = .8f;
    }
    fireTap = false;
}
static void reveal(Sector& s, int cx, int cy, int r) {
    for (int y = std::max(0, cy - r); y < std::min(MH, cy + r); y++)
        for (int x = std::max(0, cx - r); x < std::min(MW, cx + r); x++)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r) s.seen[y][x] = 1;
}
static void itemIcon(float x, float y, int item) {
    disc(x, y, 10 * zoom, 0x101113ff);
    disc(x, y, 8.6f * zoom, 0x3a3f44ff);
    molIcon(item - 1, x, y, MATS[item - 1].na > 1 ? 15 * zoom : 14 * zoom);
}
static bool onScreen(const Bd& b) {
    float s = KIND[b.kind].size * TILE * zoom, x = sX(b.x * TILE), y = sY(b.y * TILE);
    return x > -s - 60 && y > -s - 60 && x < 1340 && y < 780;
}
static void drawItems(const Sector& s, bool logistic) {
    float t = std::min(1.f, phase / .45f), ease = 1 - (1 - t) * (1 - t) * (1 - t);
    for (const Bd& b : s.b) {
        if (!b.kind || isLogistic(b.kind) != logistic || !onScreen(b)) continue;
        for (int u = 0; u < 4; u++) {
            if (!b.item[u]) continue;
            float x = b.x * TILE + 16, y = b.y * TILE + 16;
            if (logistic) {
                float back = b.hop[u] * TILE * (1 - ease);
                x -= DX[b.from[u]] * back;
                y -= DY[b.from[u]] * back;
            } else {
                Port p[4];
                int n = ports(b.kind, b.x, b.y, b.dir, p);
                for (int i = 0; i < n; i++)
                    if (!p[i].in && p[i].ch == u) x = p[i].x * TILE + 16 + DX[p[i].side] * 13, y = p[i].y * TILE + 16 + DY[p[i].side] * 13;
            }
            itemIcon(sX(x), sY(y), b.item[u]);
        }
    }
}
static void drawEnemy(const Enemy& e, int i) {
    float x = sX(e.x), y = sY(e.y), z = zoom;
    disc(x + 3 * z, y + 4 * z, 10 * z, 0x00000066);
    for (int l = -1; l <= 1; l++) {
        float p = std::sin(clockT * 11 + l * 2 + i) * 4;
        for (int side = -1; side <= 1; side += 2) {
            float kx = x + side * 11 * z, ky = y + (l * 8 + p * side) * z;
            stroke(x, y + l * 3 * z, kx, ky - 3 * z, 2.5f * z, 0x120a08ff);
            stroke(kx, ky - 3 * z, kx + side * 5 * z, ky + 4 * z, 2 * z, 0x120a08ff);
        }
    }
    disc(x, y, 9 * z, 0x1c100dff);
    disc(x, y, 7.5f * z, 0x6e2a1cff);
    disc(x, y - 2 * z, 3 * z, 0xff8a30ff);
    box(x - 10 * z, y - 16 * z, 20 * z * e.hp / 40, 2.5f * z, 0xe0483cff);
}
static void drawPlayer(const Sector& s) {
    float x = sX(s.px), y = sY(s.py), z = zoom;
    float a = std::atan2(my - y, mx - x), c = std::cos(a), n = std::sin(a);
    disc(x + 3 * z, y + 4 * z, 11 * z, 0x00000077);
    disc(x, y, 10 * z, 0x14190fff);
    disc(x, y, 8.6f * z, 0x4a5a3cff);                                     // greatcoat
    stroke(x - n * 4 * z + c * 3 * z, y + c * 4 * z + n * 3 * z, x - n * 4 * z + c * 20 * z, y + c * 4 * z + n * 20 * z, 4 * z, 0x101010ff);
    stroke(x - n * 4 * z, y + c * 4 * z, x - n * 4 * z + c * 7 * z, y + c * 4 * z + n * 7 * z, 4.5f * z, 0x6a4426ff);
    disc(x + c * 2 * z, y + n * 2 * z, 6 * z, 0x2e241cff);                // ushanka
    disc(x + c * 2 * z, y + n * 2 * z, 4 * z, 0x6a5440ff);
    star(x + c * 4 * z, y + n * 4 * z, 2.8f * z, 0xe03028ff);
    if (muzzle > 0) disc(x - n * 4 * z + c * 23 * z, y + c * 4 * z + n * 23 * z, 4.5f * z, 0xffd060ff);
}
static void drawParts(float dt, bool ground) {
    for (Part& p : parts) {
        if ((p.kind == 3) != ground) continue;
        if (!paused) p.life -= dt, p.x += p.vx * dt, p.y += p.vy * dt;
        if (p.life <= 0) continue;
        float a = std::min(1.f, p.life / p.max * 1.6f);
        uint32_t c = (p.c & 0xffffff00) | uint32_t((p.c & 255) * a);
        if (p.kind == 0) disc(sX(p.x), sY(p.y), (p.r + (p.max - p.life) * 5) * zoom, c);
        else if (p.kind == 2) stroke(sX(p.x), sY(p.y), sX(p.x2), sY(p.y2), 2 * zoom, c);
        else if (p.kind == 3) disc(sX(p.x), sY(p.y), p.r * zoom, c);
        else box(sX(p.x), sY(p.y), p.r * zoom, p.r * zoom, c);
    }
}
static void ambient(const Sector& s, float dt) {
    static float t = 0;
    if ((t += dt) < .28f || paused) return;
    t = 0;
    for (const Bd& b : s.b) {
        if (!b.kind) continue;
        float x = b.x * TILE, y = b.y * TILE;
        if (b.kind == CORE) puffs(x + 17, y + 20, 1, 0x6a646060, 4);
        if (b.rx >= 0 && s.rx[b.rx].running && !s.rx[b.rx].w[0].wait) {
            puffs(x + 13, y + 6, 1, 0x50484490, 4);
            puffs(x + 115, y + 6, 1, 0x50484490, 4);
        }
        if (b.kind == DRILL && std::rand() % 3 == 0) puffs(x + 11, y + 10, 1, 0x3c363490, 3.5f);
    }
}
static void openOrPick(int k) {
    Bd& b = w.s[w.cur].b[k];
    if (isReactor(b.kind)) {
        openBd = k;
        testing = false;
        undoStack.clear();
        redoStack.clear();
        screen = S_REACTOR;
        picker = -1;
    } else if (b.kind == SORTER || b.kind == UNLOADER || b.kind == TERMINAL) picker = k;
}
static void buildAndSelect() {                 // placing, demolishing, double-click
    Sector& s = w.s[w.cur];
    float wx = (mx - 640) / zoom + camx, wy = (my - 360) / zoom + camy;
    int hx = (int)std::floor(wx / TILE), hy = (int)std::floor(wy / TILE);
    static int lx = -1, ly = -1, lastK = -1;
    static Uint32 lastT = 0;
    if (!(buttons & SDL_BUTTON_LMASK)) lx = -1;
    if (overUI()) return;
    int k = bdAt(s, hx, hy);
    if (buttons & SDL_BUTTON_RMASK) {
        if (k >= 0 && s.b[k].kind != CORE && s.b[k].kind != TERMINAL) {
            events.push_back({EV_BREAK, w.cur, (float)hx * TILE + 16, (float)hy * TILE + 16, 0, 0});
            demolish(s, k, true);
            if (picker == k) picker = -1;
        } else if (rclk && k < 0) tool = NONE, picker = -1;
        return;
    }
    if (tool) {
        int n = KIND[tool].size, tx = hx - (n - 1) / 2, ty = hy - (n - 1) / 2;
        auto put = [&](int x, int y, int dir) {
            if (place(s, tool, x, y, dir) >= 0) {
                events.push_back({EV_PLACE, w.cur, (x + n * .5f) * TILE, (y + n * .5f) * TILE, 0, 0});
                sfx = .18f;
            }
        };
        if (clk) {
            put(tx, ty, rot);
            lx = tx;
            ly = ty;
            clk = false;
        } else if (lx >= 0 && (tool == PIPE || tool == WALL || tool == STEELWALL)) {
            for (int guard = 0; (lx != tx || ly != ty) && guard < 90; guard++) {   // no gaps on fast drags
                int d = lx < tx ? 0 : lx > tx ? 2 : ly < ty ? 1 : 3;
                if (tool == PIPE) {
                    int j = bdAt(s, lx, ly);
                    if (j >= 0 && s.b[j].kind == PIPE) s.b[j].dir = d;
                }
                lx += DX[d];
                ly += DY[d];
                if (bdAt(s, lx, ly) < 0) put(lx, ly, tool == PIPE ? d : rot);
            }
        }
    } else if (clk) {
        if (k >= 0) {
            if (k == lastK && SDL_GetTicks() - lastT < 450) openOrPick(k), lastK = -1;
            else lastK = k, lastT = SDL_GetTicks();
        } else picker = -1;
        clk = false;
    }
}
static void hoverField() {
    if (overUI()) return;
    Sector& s = w.s[w.cur];
    float wx = (mx - 640) / zoom + camx, wy = (my - 360) / zoom + camy;
    int tx = (int)std::floor(wx / TILE), ty = (int)std::floor(wy / TILE);
    for (const Enemy& e : s.e)
        if (e.hp > 0 && std::hypot(e.x - wx, e.y - wy) < 13) {
            tip = "Tundra crawler";
            tip2 = "Health " + std::to_string((int)e.hp);
            return;
        }
    if (std::hypot(s.px - wx, s.py - wy) < 11) {
        tip = "Commissar (you)";
        tip2 = "Aim: mouse   Fire: Space";
        return;
    }
    int k = bdAt(s, tx, ty);
    if (k >= 0) {
        const Bd& b = s.b[k];
        tip = KIND[b.kind].name;
        switch (b.kind) {
            case DRILL: tip2 = string("Mining ") + matName(b.filter); break;
            case PIPE: case ROUTER: case JUNCTION: case BRIDGE: case GATE: {
                int it = b.item[0] | b.item[1] | b.item[2] | b.item[3];
                for (int u = 0; u < 4; u++) if (b.item[u]) it = b.item[u];
                tip2 = it ? string("Carrying ") + matName(it) : "Empty";
                break;
            }
            case SORTER: case UNLOADER: tip2 = string("Item: ") + matName(b.filter) + " (double-click)"; break;
            case TURRET: tip2 = b.ammo ? "Ammo " + std::to_string(b.ammo) : "No ammo: pipe in Fe or steel"; break;
            case SYNTH: case SPLITTER: tip2 = rxStatus(s.rx[b.rx]) + " (double-click)"; break;
            case TERMINAL: {
                int l = terminalLink(w.cur, b);
                tip2 = (l >= 0 ? string("To ") + SECNAME[partner(l, w.cur)] : string()) +
                       ", sends from stock: " + matName(b.filter);
                break;
            }
            case CORE: tip2 = "Health " + std::to_string((int)b.hp) + " - stores resources"; break;
            default: tip2 = "Health " + std::to_string((int)b.hp);
        }
        return;
    }
    if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return;
    if (!s.seen[ty][tx]) tip = "Unexplored";
    else if (s.ore[ty][tx]) tip = string(matName(s.ore[ty][tx])) + " vein", tip2 = "Place a drill here";
}
static void drawCost(int kind, float x, float y) {
    const Sector& s = w.s[w.cur];
    for (const Cost& c : KIND[kind].cost) {
        if (!c.n) continue;
        molIcon(c.mat, x + 10, y + 8, 18);
        string t = std::to_string(c.n) + " " + MATS[c.mat].formula;
        text(t, x + 24, y, s.stock[c.mat] >= c.n ? 0x8ee6a0ff : 0xff6050ff);
        x += 40 + textW(t);
    }
}
static void hud() {
    Sector& s = w.s[w.cur];
    // top-left: tools and wave box
    hudPanel(8, 8, 270, 106);
    const char* tips[] = {"Menu (saves)", "Sector map (M)", "Handbook (B)", "Pause", "Pulse speed"};
    for (int i = 0; i < 5; i++) {
        float x = 14 + i * 52, y = 14;
        bool hit = hudBtn(x, y, 48, 36, "", i == 3 && paused);
        float cx = x + 24, cy = y + 18;
        if (i == 0) for (int l = -1; l <= 1; l++) box(cx - 10, cy + l * 7 - 1, 20, 3, 0xd8d4c4ff);
        if (i == 1) {
            stroke(cx - 9, cy + 7, cx + 9, cy - 7, 2, 0xd8d4c4ff);
            disc(cx - 9, cy + 7, 4, 0xffd37fff);
            disc(cx + 9, cy - 7, 4, 0xffd37fff);
        }
        if (i == 2) box(cx - 11, cy - 9, 10, 18, 0xd8d4c4ff), box(cx + 1, cy - 9, 10, 18, 0xd8d4c4ff), box(cx - 1, cy - 9, 2, 20, 0xb8261eff);
        if (i == 3) {
            if (paused) tri(cx - 6, cy - 9, cx - 6, cy + 9, cx + 9, cy, 0xffd37fff);
            else box(cx - 7, cy - 9, 5, 18, 0xd8d4c4ff), box(cx + 2, cy - 9, 5, 18, 0xd8d4c4ff);
        }
        if (i == 4) textC(string("x") + std::to_string(1 << speed), cx, cy - 8);
        if (hover(x, y, 48, 36)) tip = tips[i];
        if (!hit) continue;
        if (i == 0) save(), screen = S_MENU;
        if (i == 1) screen = S_MAP;
        if (i == 2) openHandbook();
        if (i == 3) paused = !paused;
        if (i == 4) speed = (speed + 1) % 3, acc = 0;
    }
    int alive = s.queued;
    for (const Enemy& e : s.e) alive += e.hp > 0;
    text("WAVE " + std::to_string(w.waves), 18, 58, 0xffd37fff, FBIG);
    text(alive ? std::to_string(alive) + " enemies" : "All quiet", 18, 90, alive ? 0xff6050ff : 0x9a9a90ff);
    disc(152, 72, 7, phase < .3f && !paused ? 0xffd37fff : 0x3a3428ff);
    text("pulse", 130, 90, 0x6a6a62ff);
    if (hudBtn(178, 58, 92, 48, ">> CALL")) s.queued += 6 + w.waves * 2, w.waves++, notice = "Wave summoned";

    // top: stock of this sector
    std::vector<int> shown;
    for (int m = 0; m < NMAT; m++)
        if (m == MFE || s.stock[m] > 0) shown.push_back(m);
    float each = std::min(70.f, 700.f / shown.size()), total = 96 + each * shown.size(), x = 697 - total / 2;
    hudPanel(x, 8, total + 8, 42);
    barX = x;
    barW = total + 8;
    text(SECNAME[w.cur], x + 10, 21, 0xffd37fff);
    for (size_t i = 0; i < shown.size(); i++) {
        float ix = x + 96 + i * each;
        molIcon(shown[i], ix + 10, 29, 22);
        text(std::to_string(std::min(s.stock[shown[i]], 9999)), ix + 22, 21);
        if (hover(ix, 12, each, 34)) tip = MATS[shown[i]].name, tip2 = "In storage: " + std::to_string(s.stock[shown[i]]);
    }

    // minimap
    hudPanel(1116, 8, 156, 108);
    for (int y = 0; y < MH; y++)
        for (int mxx = 0; mxx < MW; mxx++) {
            uint32_t c = 0;
            int k = bdAt(s, mxx, y);
            if (!s.seen[y][mxx]) c = 0x111418ff;
            else if (k >= 0) c = s.b[k].kind == CORE ? 0xe03a2cff : isLogistic(s.b[k].kind) ? 0x9aa4acff : 0xffd37fff;
            else if (s.ore[y][mxx]) c = MATCOL[s.ore[y][mxx] - 1];
            else c = w.cur == 0 ? 0x78848eff : w.cur == 1 ? 0x666a66ff : 0x54483cff;
            box(1122 + mxx * 3, 14 + y * 3, 3, 3, c);
        }
    for (const Enemy& e : s.e)
        if (e.hp > 0) box(1122 + e.x / TILE * 3 - 2, 14 + e.y / TILE * 3 - 2, 4, 4, 0xff3020ff);
    box(1122 + s.px / TILE * 3 - 2, 14 + s.py / TILE * 3 - 2, 4, 4, 0xffffffff);

    // bottom-right: build menu
    hudPanel(1016, 464, 256, 248);
    if (tool) {
        float u = 40.f / (KIND[tool].size * 32);
        drawBuilding(tool, 0, 1026, 474, u, nullptr, nullptr);
        auto name = wrap(KIND[tool].name, 24);
        for (size_t i = 0; i < name.size(); i++) text(name[i], 1074, 472 + i * 16, 0xffd37fff);
        drawCost(tool, 1074, 504);
        auto help = wrap(KIND[tool].help, 30);
        for (size_t i = 0; i < help.size() && i < 4; i++) text(help[i], 1026, 524 + i * 16, 0xa8a8a0ff);
    } else {
        text("BUILD", 1026, 474, 0xffd37fff, FBIG);
        text("Pick a block below to see", 1026, 516, 0xa8a8a0ff);
        text("its price. R rotates it.", 1026, 534, 0xa8a8a0ff);
    }
    const int catIcon[4] = {DRILL, PIPE, TURRET, SYNTH};
    const char* catName[4] = {"Mining", "Logistics", "Defence", "Industry"};
    for (int c = 0; c < 4; c++) {
        float bx = 1024 + c * 60;
        if (hudBtn(bx, 590, 58, 34, "", category == c)) category = c;
        drawBuilding(catIcon[c], 0, bx + 16, 594, 26.f / (KIND[catIcon[c]].size * 32), nullptr, nullptr);
        if (hover(bx, 590, 58, 34)) tip = catName[c];
    }
    for (size_t i = 0; i < CATS[category].size(); i++) {
        int kind = CATS[category][i];
        float bx = 1024 + (i % 4) * 60, by = 628 + (i / 4) * 40;
        if (hudBtn(bx, by, 58, 38, "", tool == kind)) tool = tool == kind ? NONE : kind, picker = -1;
        drawBuilding(kind, 0, bx + 13, by + 3, 32.f / (KIND[kind].size * 32), nullptr, nullptr);
        if (hover(bx, by, 58, 38)) tip = KIND[kind].name;
    }

    // bottom-left: ammunition
    hudPanel(8, 648, 300, 64);
    text("AMMO " + std::to_string(w.ammo) + "/" + std::to_string(MAG), 18, 655, w.ammo ? 0xffd37fff : 0xff5040ff);
    for (int i = 0; i < MAG; i++) box(130 + i * 5.7f, 656, 4, 13, i < w.ammo ? 0xd8a840ff : 0x2a2a28ff);
    text("SPACE fire   Q reload (5 Fe)", 18, 686, 0x9a9a90ff);
    box(316, 692, 692, 22, 0x0b0c0db0);
    textC("WASD move | R rotate | RMB remove | F follow | wheel zoom | B book | M map", 662, 695, 0xb8b8b0ff);

    // item picker for sorter, unloader and rail terminal
    if (picker >= 0) {
        Bd& b = s.b[picker];
        if (b.kind != SORTER && b.kind != UNLOADER && b.kind != TERMINAL) { picker = -1; return; }
        hudPanel(420, 520, 440, 110);
        text(string(KIND[b.kind].name) + ": choose an item", 432, 527, 0xffd37fff);
        for (int i = 0; i <= NMAT; i++) {
            float bx = 430 + (i % 7) * 60, by = 546 + (i / 7) * 40;
            if (hudBtn(bx, by, 56, 36, i ? "" : "none", b.filter == i)) b.filter = i, picker = -1;
            if (i) molIcon(i - 1, bx + 28, by + 18, 28);
            if (i && hover(bx, by, 56, 36)) tip = MATS[i - 1].name;
            if (picker < 0) break;
        }
    }
}
static void fieldScreen(float dt) {
    Sector& s = w.s[w.cur];
    walk(dt);
    if (!terrain[w.cur]) terrain[w.cur] = makeTerrain(s, w.cur);
    box(0, 0, 1280, 720, 0x101316ff);
    SDL_FRect dst{sX(0), sY(0), MW * TILE * zoom, MH * TILE * zoom};
    SDL_RenderCopyF(R, terrain[w.cur], nullptr, &dst);
    for (int x = 0; x <= MW; x++) box(sX(x * TILE), sY(0), 1, MH * TILE * zoom, 0xffffff24);
    for (int y = 0; y <= MH; y++) box(sX(0), sY(y * TILE), MW * TILE * zoom, 1, 0xffffff24);
    drawParts(dt, true);
    reveal(s, int(s.px / TILE), int(s.py / TILE), 9);
    for (const Bd& b : s.b)
        if (b.kind) reveal(s, b.x + 1, b.y + 1, b.kind == CORE ? 12 : 6);
    for (const Bd& b : s.b)
        if (b.kind && isLogistic(b.kind) && onScreen(b))
            drawBuilding(b.kind, b.dir, sX(b.x * TILE), sY(b.y * TILE), zoom, &b, &s, phase, w.pulses);
    drawItems(s, true);
    for (const Bd& b : s.b)
        if (b.kind && !isLogistic(b.kind) && onScreen(b))
            drawBuilding(b.kind, b.dir, sX(b.x * TILE), sY(b.y * TILE), zoom, &b, &s, phase, w.pulses);
    drawItems(s, false);
    for (int k = 0; k < NB; k++) {                                    // overhead bridge spans
        const Bd& b = s.b[k];
        Cand c[4];
        if (b.kind != BRIDGE || !candidates(s, k, 0, c) || c[0].hop < 2) continue;
        float x = sX(b.x * TILE + 16), y = sY(b.y * TILE + 16), ex = sX(c[0].x * TILE + 16), ey = sY(c[0].y * TILE + 16);
        stroke(x, y, ex, ey, 9 * zoom, 0x101214b0);
        stroke(x, y, ex, ey, 5 * zoom, 0x9aa6b0b0);
    }
    for (int i = 0; i < NE; i++)
        if (s.e[i].hp > 0) drawEnemy(s.e[i], i);
    drawPlayer(s);
    for (const Bullet& b : s.bul)
        if (b.life > 0) stroke(sX(b.x), sY(b.y), sX(b.x - b.vx * .02f), sY(b.y - b.vy * .02f), 3 * zoom, 0xffe890ff);
    ambient(s, dt);
    drawParts(dt, false);
    for (int y = 0; y < MH; y++)                                      // fog of war, drawn in runs
        for (int x = 0; x < MW;) {
            if (s.seen[y][x]) { x++; continue; }
            int a = x;
            while (x < MW && !s.seen[y][x]) x++;
            float x0 = std::floor(sX(a * TILE)), y0 = std::floor(sY(y * TILE));
            box(x0, y0, std::floor(sX(x * TILE)) - x0, std::floor(sY((y + 1) * TILE)) - y0, 0x0e141cb8);
        }
    if (tool && !overUI()) {                                          // see the building before placing it
        int n = KIND[tool].size;
        int tx = (int)std::floor(((mx - 640) / zoom + camx) / TILE) - (n - 1) / 2;
        int ty = (int)std::floor(((my - 360) / zoom + camy) / TILE) - (n - 1) / 2;
        float x = sX(tx * TILE), y = sY(ty * TILE), sz = n * TILE * zoom;
        bool ok = !placeError(s, tool, tx, ty);
        box(x, y, sz, sz, ok ? 0x40d06040 : 0xe0302060);
        if (tool == TURRET) ring(x + sz / 2, y + sz / 2, 7 * TILE * zoom, 1.5f, 0xffd37f70);
        GA = .55f;
        drawBuilding(tool, rot, x, y, zoom, nullptr, nullptr);
        if (tool == PIPE || tool == WALL || tool == STEELWALL || tool == ROUTER || tool == JUNCTION)
            arrowHead(x + sz / 2, y + sz / 2, rot, 8 * zoom, 0xffd37fff);
        GA = 1;
        frame(x, y, sz, sz, ok ? 0x70ff90c0 : 0xff5040ff, 2);
    }
    snowfall(dt);
    hoverField();
    hud();
    buildAndSelect();
    if (paused) textC("PAUSED", 640, 60, 0xffd37fff, FBIG);
}

// ================================================================ sector map
static void mapScreen(float dt) {
    box(0, 0, 1280, 720, 0x171b1eff);
    for (int i = 0; i < 1280; i += 40) box(i, 0, 1, 720, 0x2a3034ff), box(0, i, 1280, 1, 0x2a3034ff);
    box(0, 0, 1280, 64, 0x7a1c16ff);
    star(44, 32, 22, 0xffd23fff);
    text("INDUSTRIAL UNION MAP", 80, 16, 0xf0e4c8ff, FBIG);
    const float px[] = {130, 130, 730}, py[] = {96, 420, 258};
    for (int l = 0; l < 3; l++) {                                    // railways
        float a = px[LK[l][0]] + 210, b = py[LK[l][0]] + 115, c = px[LK[l][1]] + 210, d = py[LK[l][1]] + 115;
        uint32_t col = w.link[l] ? 0xd0a428ff : 0x50585cff;
        float len = std::hypot(c - a, d - b), nx = -(d - b) / len * 8, ny = (c - a) / len * 8;
        for (float t = 0; t < len; t += 18) {
            float x = a + (c - a) * t / len, y = b + (d - b) * t / len;
            stroke(x - nx * 1.4f, y - ny * 1.4f, x + nx * 1.4f, y + ny * 1.4f, 4, 0x3a2e24ff);
        }
        stroke(a + nx, b + ny, c + nx, d + ny, 3, col);
        stroke(a - nx, b - ny, c - nx, d - ny, 3, col);
    }
    for (int n = 0; n < NSEC; n++) {
        Sector& s = w.s[n];
        float x = px[n], y = py[n];
        box(x, y, 420, 232, 0x0e1011ff);
        frame(x, y, 420, 232, 0x55585cff, 2);
        box(x + 4, y + 4, 412, 40, n == w.cur ? 0x7a1c16ff : 0x262b2fff);
        text(SECNAME[n], x + 14, y + 8, 0xffd23fff, FBIG);
        text(SECDESC[n], x + 406 - textW(SECDESC[n]), y + 16, 0xb8b8b0ff);
        for (int m = 0; m < NMAT; m++) {
            float ix = x + 12 + (m % 5) * 80, iy = y + 50 + (m / 5) * 34;
            molIcon(m, ix + 15, iy + 15, 30);
            text(std::to_string(s.stock[m]), ix + 34, iy + 7, s.stock[m] ? 0xe8e4d4ff : 0x5a5e62ff);
            if (hover(ix, iy, 76, 32)) tip = MATS[m].name;
        }
        int builds = 0, foes = s.queued;
        for (const Bd& b : s.b) builds += b.kind && b.kind != CORE;
        for (const Enemy& e : s.e) foes += e.hp > 0;
        text(std::to_string(builds) + " buildings", x + 14, y + 158);
        text(std::to_string(foes) + " enemies", x + 14, y + 180, foes ? 0xff6050ff : 0x9a9a90ff);
        if (hudBtn(x + 226, y + 170, 180, 48, n == w.cur ? "RETURN" : "TRAVEL")) {
            w.cur = n;
            screen = S_FIELD;
            freeCam = false;
            tool = NONE;
            picker = -1;
            parts.clear();
        }
    }
    const float bx[] = {600, 600, 232}, by[] = {200, 505, 352};
    for (int l = 0; l < 3; l++)
        if (!w.link[l] && hudBtn(bx[l], by[l], 216, 44, "Build rail: 40 Fe")) buildLink(w, l);
    if (hudBtn(1010, 10, 250, 44, "Handbook (B)")) openHandbook();
    text("Rail terminals carry items between sectors. Pipe items in, or double-click one to send from stock.", 130, 670, 0xb8b8b0ff);
    text("Paid from the sector you are in. You are in: " + string(SECNAME[w.cur]), 130, 690, 0x8a8a84ff);
    snowfall(dt);
}

// ================================================================ handbook
static void bookScreen() {
    box(0, 0, 1280, 720, 0x141618ff);
    for (int i = 0; i < 1280; i += 32) box(i, 0, 1, 720, 0x202428ff), box(0, i, 1280, 1, 0x202428ff);
    text("HANDBOOK OF ELEMENTS AND COMPOUNDS", 30, 18, 0xffd23fff, FBIG);
    for (int e = 0; e < NEL; e++) {
        float x = 30 + (e % 2) * 180, y = 70 + (e / 2) * 184;
        hudPanel(x, y, 172, 172);
        disc(x + 40, y + 40, 28, ELEM[e].color);
        textC(ELEM[e].sym, x + 40, y + 24, 0x101010ff, FBIG);
        text("max", x + 100, y + 20, 0x9a9a90ff);
        text("bonds " + std::to_string(ELEM[e].valence), x + 100, y + 40);
        textC(ELEM[e].name, x + 86, y + 88, 0xffd37fff);
        auto src = wrap(ELEM[e].source, 19);
        for (size_t i = 0; i < src.size(); i++) textC(src[i], x + 86, y + 116 + i * 18, 0xa8a8a0ff);
    }
    const int comp[] = {MICE, MHYD, MO, MH2, MO2, MCO2, MCH4, MCU3P, MSTEEL};
    const char* use[] = {"Mined in Norilsk", "Split from ice", "Split from ice", "H + H", "O = O (double)",
                         "C + 2 O (doubles)", "C + 4 H", "P + 3 Cu", "C + 3 Fe: walls, ammo"};
    for (int i = 0; i < 9; i++) {
        float x = 400 + (i % 4) * 214, y = 70 + (i / 4) * 184;
        hudPanel(x, y, 206, 172);
        molIcon(comp[i], x + 103, y + 62, MATS[comp[i]].na > 2 ? 104 : MATS[comp[i]].na == 2 ? 90 : 56);
        textC(string(MATS[comp[i]].formula) + " " + (comp[i] == MCU3P ? "" : MATS[comp[i]].name), x + 103, y + 122, 0xffd37fff);
        textC(use[i], x + 103, y + 146, 0xa8a8a0ff);
    }
    const char* notes[] = {"Put atoms side by side on two bonder pads, then BOND +",
                           "or BOND -. Each atom has a maximum number of bonds.  ",
                           "OUTPUT only takes molecules listed here (or one atom).",
                           "Mined: Fe, Cu, P, C (coal) and ice. The rest is made."};
    for (int i = 0; i < 4; i++) text(notes[i], 640, 462 + i * 22 + 184 * 0, 0xd8d4c4ff);
    if (hudBtn(1060, 650, 190, 48, "BACK (Esc)")) screen = bookBack;
}

// ================================================================ reactor (programming view)
struct Pal { SDL_Keycode key; const char* keyName; int brush; const char* name; const char* help; };
// brush: 0..3 arrow direction, 100 + op, 200 erase
static const Pal PAL[16] = {
    {SDLK_q, "Q", 100 + OP_START, "Start", "Where this waldo begins."},
    {SDLK_w, "W", 3, "Arrow up", "Turns the waldo up."},
    {SDLK_e, "E", 100 + OP_GRAB, "Grab", "Holds the atom under the waldo."},
    {SDLK_r, "R", 100 + OP_INA, "Input alpha", "Brings in one item from pipe alpha."},
    {SDLK_t, "T", 100 + OP_SYNC, "Sync", "Waits for the other waldo."},
    {SDLK_y, "Y", 100 + OP_ROTCW, "Rotate clockwise", "Turns the held molecule."},
    {SDLK_u, "U", 100 + OP_BOND, "Bond +", "Adds bonds between atoms on pads."},
    {SDLK_i, "I", 100 + OP_OUTA, "Output psi", "Sends a molecule out."},
    {SDLK_a, "A", 2, "Arrow left", "Turns the waldo left."},
    {SDLK_s, "S", 1, "Arrow down", "Turns the waldo down."},
    {SDLK_d, "D", 0, "Arrow right", "Turns the waldo right."},
    {SDLK_f, "F", 100 + OP_INB, "Input beta", "Brings in one item from pipe beta."},
    {SDLK_g, "G", 100 + OP_DROP, "Drop", "Lets go of the molecule."},
    {SDLK_h, "H", 100 + OP_ROTCCW, "Rotate counter", "Turns the held molecule back."},
    {SDLK_j, "J", 100 + OP_UNBOND, "Bond -", "Removes bonds between atoms on pads."},
    {SDLK_k, "K", 100 + OP_OUTB, "Output omega", "Sends a molecule out."}};
static int brush = -1, layer = 0;
static const float GX = 310, GY = 16, CELL = 66;

static Prog getProg(const Rx& r) {
    Prog p;
    std::memcpy(p.code, r.code, sizeof p.code);
    std::memcpy(p.arrow, r.arrow, sizeof p.arrow);
    return p;
}
static void setProg(Rx& r, const Prog& p) {
    std::memcpy(r.code, p.code, sizeof p.code);
    std::memcpy(r.arrow, p.arrow, sizeof p.arrow);
    testing = false;
    rxClear(r);
}
static void undoRedo(Rx& r, std::vector<Prog>& from, std::vector<Prog>& to) {
    if (from.empty()) return;
    to.push_back(getProg(r));
    setProg(r, from.back());
    from.pop_back();
}
static void opIcon(float x, float y, float r, int op, uint32_t c) {
    const uint32_t W = 0xffffffff;
    disc(x, y, r, 0x000000ff);
    disc(x, y, r - 1, W);
    disc(x, y, r - 3, c);
    switch (op) {
        case OP_START: tri(x - 6, y - 10, x - 6, y + 10, x + 11, y, W); break;
        case OP_INA: case OP_INB: textC("IN", x, y - 17, W); greek(op == OP_INB, x, y + 7, 7, W, 2); break;
        case OP_OUTA: case OP_OUTB: textC("OUT", x, y - 17, W); greek(op == OP_OUTA ? 2 : 3, x, y + 7, 7, W, 2); break;
        case OP_GRAB: textC("GRAB", x, y - 8, W); break;
        case OP_DROP: textC("DROP", x, y - 8, W); break;
        case OP_SYNC: textC("SYNC", x, y - 8, W); break;
        case OP_BOND: case OP_UNBOND:
            textC("BOND", x, y - 15, W);
            box(x - 7, y + 7, 14, 3, W);
            if (op == OP_BOND) box(x - 1.5f, y + 1.5f, 3, 14, W);
            break;
        case OP_ROTCW: case OP_ROTCCW: {
            float dir = op == OP_ROTCW ? 1 : -1;
            for (float a = -2.4f; a < 2.0f; a += .12f) disc(x + dir * std::cos(a) * 10, y + std::sin(a) * 10, 2, W);
            float ex = x + dir * std::cos(2.0f) * 10, ey = y + std::sin(2.0f) * 10;
            tri(ex - dir * 7, ey - 1, ex + dir * 3, ey - 7, ex + dir * 2, ey + 6, W);
            break;
        }
        default: break;
    }
}
// The dotted route a waldo will follow, as in a schematic.
static void drawPath(const Rx& r, int k, float alpha) {
    int sc = -1;
    for (int c = 0; c < RCELLS; c++)
        if (r.code[k][c] == OP_START) { sc = c; break; }
    uint32_t col = ((k ? 0x4d7cff00 : 0xe8322d00) | uint32_t(255 * alpha));
    float off = k ? 5 : -5;
    auto CX = [&](int x) { return GX + x * CELL + CELL / 2 + off; };
    auto CY = [&](int y) { return GY + y * CELL + CELL / 2 + off; };
    if (sc >= 0) {
        bool seen[RCELLS][4] = {};
        int x = sc % RW, y = sc / RW, d = r.arrow[k][sc] ? r.arrow[k][sc] - 1 : 0;
        for (;;) {
            int c = y * RW + x;
            if (r.arrow[k][c]) d = r.arrow[k][c] - 1;
            int nx = x + DX[d], ny = y + DY[d];
            if (seen[c][d] || nx < 0 || ny < 0 || nx >= RW || ny >= RH) break;
            seen[c][d] = true;
            stroke(CX(x), CY(y), CX(nx), CY(ny), 3, col);
            disc(CX(x), CY(y), 1.5f, col);
            x = nx;
            y = ny;
        }
    }
    for (int c = 0; c < RCELLS; c++)
        if (r.arrow[k][c]) {
            int d = r.arrow[k][c] - 1;
            arrowHead(CX(c % RW) + DX[d] * 26, CY(c / RW) + DY[d] * 26, d, 7, col);
        }
}
static void miniMolecule(int mat, float x, float y) {      // the 4x4 preview box
    box(x, y, 112, 112, 0x000000ff);
    for (int i = 0; i <= 4; i++) box(x + i * 28, y, 1, 113, 0x3c3c3cff), box(x, y + i * 28, 113, 1, 0x3c3c3cff);
    if (mat >= 0) molIcon(mat, x + 56, y + 56, MATS[mat].na > 2 ? 90 : MATS[mat].na == 2 ? 66 : 38);
}
static void scPanel(float x, float y, float wd, float h) {
    box(x, y, wd, h, 0x151515ff);
    frame(x, y, wd, h, 0x4a4a4aff, 2);
}
static void reactorScreen() {
    Sector& s = w.s[w.cur];
    if (openBd < 0 || s.b[openBd].rx < 0 || !s.b[openBd].kind) { screen = S_FIELD; return; }
    Bd& b = s.b[openBd];
    Rx& live = s.rx[b.rx];
    bool split = live.splitter;
    Rx& r = testing ? testRx : live;
    box(0, 0, 1280, 720, 0x000000ff);
    float t = paused || !r.running ? 1 : std::min(1.f, phase / .6f), ease = t * t * (3 - 2 * t);

    for (int y = 0; y < RH; y++)
        for (int x = 0; x < RW; x++) {
            float px = GX + x * CELL, py = GY + y * CELL;
            uint32_t shade = x >= 6 ? 0x212121ff : x >= 4 ? 0x161616ff : 0x1b1b1bff;
            box(px + 2, py + 2, CELL - 3, CELL - 3, shade);
            box(px - 1, py - 1, 4, 4, 0x000000ff);
        }
    auto zone = [&](int g, float cx, float cy, const char* label, bool on) {
        greek(g, cx, cy - 10, 38, on ? 0x565656ff : 0x2e2e2eff, 8);
        textC(on ? label : "disabled", cx, cy + 46, on ? 0x6a6a6aff : 0x3c3c3cff, FBIG);
    };
    zone(0, GX + 2 * CELL, GY + 2 * CELL, "input", true);
    zone(1, GX + 2 * CELL, GY + 6 * CELL, "input", !split);
    if (split) zone(2, GX + 8 * CELL, GY + 2 * CELL, "output", true);
    zone(3, GX + 8 * CELL, GY + (split ? 6 : 4) * CELL, "output", true);
    float bx0 = GX + 4.5f * CELL, by0 = GY + 3.5f * CELL;            // bonder pads
    stroke(bx0, by0, bx0 + CELL, by0, 5, 0x6e6e6eff);
    stroke(bx0, by0 + CELL, bx0 + CELL, by0 + CELL, 5, 0x6e6e6eff);
    stroke(bx0, by0, bx0, by0 + CELL, 5, 0x6e6e6eff);
    stroke(bx0 + CELL, by0, bx0 + CELL, by0 + CELL, 5, 0x6e6e6eff);
    for (int i = 0; i < 4; i++) {
        float x = bx0 + (i % 2) * CELL, y = by0 + (i / 2) * CELL;
        disc(x, y, 29, 0x161616ff);
        ring(x, y, 28, 8, 0x767676ff);
        textC(split ? "-" : "±", x, y - 8, 0xb0b0b0ff);
    }

    drawPath(r, 1 - layer, .45f);
    drawPath(r, layer, 1);
    const uint32_t WC[2] = {0xe8322dff, 0x4d7cffff};
    for (int k = 0; k < 2; k++)                                      // start rings
        for (int c = 0; c < RCELLS; c++)
            if (r.code[k][c] == OP_START) {
                float x = GX + (c % RW) * CELL + 33, y = GY + (c / RW) * CELL + 33;
                ring(x, y, 35, 7, (WC[k] & 0xffffff00) | 0x90);
                box(x - 3, y - 36, 6, 9, 0x000000ff);
                box(x - 3, y + 27, 6, 9, 0x000000ff);
            }
    for (int pass = 0; pass < 2; pass++) {
        int k = pass ? layer : 1 - layer;
        for (int c = 0; c < RCELLS; c++) {
            if (!r.code[k][c]) continue;
            bool both = r.code[1 - k][c];
            float x = GX + (c % RW) * CELL + 33 + (both ? (k ? 10 : -10) : 0);
            float y = GY + (c / RW) * CELL + 33 + (both ? (k ? 10 : -10) : 0);
            uint32_t col = pass ? WC[k] : k ? 0x2a427aff : 0x7a221fff;
            opIcon(x, y, both ? 20 : 22, r.code[k][c], col);
        }
    }
    auto ax = [&](const Atom& a) { return GX + (a.px + (a.x - a.px) * ease) * CELL + 33; };
    auto ay = [&](const Atom& a) { return GY + (a.py + (a.y - a.py) * ease) * CELL + 33; };
    for (int i = 0; i < r.na; i++)
        for (int d = 0; d < 2; d++) {
            const Atom& a = r.at[i];
            int j = atomAt(r, a.x + DX[d], a.y + DY[d]);
            if (!a.bond[d] || j < 0) continue;
            for (int o = 0; o < a.bond[d]; o++) {
                float off = (o - (a.bond[d] - 1) / 2.f) * 11;
                stroke(ax(a) + (d ? off : 0), ay(a) + (d ? 0 : off), ax(r.at[j]) + (d ? off : 0), ay(r.at[j]) + (d ? 0 : off), 6,
                       0xe6e6e6ff);
            }
        }
    for (int i = 0; i < r.na; i++) {
        const Atom& a = r.at[i];
        disc(ax(a), ay(a), 23, 0x000000ff);
        disc(ax(a), ay(a), 21, ELEM[a.el].color);
        textC(ELEM[a.el].sym, ax(a), ay(a) - 16, a.el == EC ? 0x102010ff : 0x101010ff, FBIG);
    }
    for (int k = 0; k < 2; k++) {                                    // waldos
        const Waldo& a = r.w[k];
        if (!a.on) continue;
        float x = GX + (a.px + (a.x - a.px) * ease) * CELL + 33, y = GY + (a.py + (a.y - a.py) * ease) * CELL + 33;
        float rr = a.hold ? 27 : 32;
        ring(x, y, rr, 6, WC[k]);
        box(x - 4, y - rr - 1, 8, 8, 0x000000ff);
        box(x - 4, y + rr - 7, 8, 8, 0x000000ff);
        box(x - rr - 1, y - 4, 8, 8, 0x000000ff);
        box(x + rr - 7, y - 4, 8, 8, 0x000000ff);
    }

    // hover and editing on the grid
    int infoAtom = -1, infoOp = -1;
    if (hover(GX, GY, RW * CELL, RH * CELL)) {
        int gx = int((mx - GX) / CELL), gy = int((my - GY) / CELL), c = gy * RW + gx;
        infoAtom = atomAt(r, gx, gy);
        int op = r.code[layer][c] ? r.code[layer][c] : r.code[1 - layer][c];
        if (infoAtom >= 0) tip = ELEM[r.at[infoAtom].el].name;
        else if (op)
            for (int i = 0; i < 16; i++)
                if (PAL[i].brush == 100 + op) tip = PAL[i].name, infoOp = i;
        frame(GX + gx * CELL + 2, GY + gy * CELL + 2, CELL - 3, CELL - 3, (WC[layer] & 0xffffff00) | 0xc0, 2);
        if (clk || rclk) {
            Prog before = getProg(live), p = before;
            int br = rclk ? 200 : brush;
            if (br >= 100 && br != 200 && !opAllowed(br - 100, split)) br = -1, notice = "This reactor cannot do that";
            if (br == 200) p.code[layer][c] = p.arrow[layer][c] = 0;
            else if (br >= 0 && br < 4) p.arrow[layer][c] = br + 1;
            else if (br >= 100) {
                if (br == 100 + OP_START) {
                    for (int q = 0; q < RCELLS; q++)
                        if (p.code[layer][q] == OP_START) p.code[layer][q] = 0;
                    if (!p.arrow[layer][c]) p.arrow[layer][c] = 1;
                }
                p.code[layer][c] = br - 100;
            }
            if (std::memcmp(&before, &p, sizeof p)) {
                undoStack.push_back(before);
                if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
                redoStack.clear();
                setProg(live, p);
                sfx = .12f;
            }
            clk = rclk = false;
        }
    }

    // title and input panels (left)
    text(split ? "SPLITTER REACTOR" : "SYNTHESIS REACTOR", 24, 16, 0xe8e8e8ff);
    auto status = wrap(testing ? "TEST RUN: " + rxStatus(r) : rxStatus(r), 33);
    for (size_t i = 0; i < status.size() && i < 2; i++)
        text(status[i], 24, 38 + i * 18, r.error ? 0xff5040ff : r.running ? 0x70d0ffff : 0xffd23fff);
    for (int z = 0; z < 2; z++) {
        float y = 84 + z * 232;
        scPanel(24, y, 262, 220);
        greek(z, 48, y + 22, 9, 0xe0e0e0ff, 2);
        text(z ? "INPUT beta" : "INPUT alpha", 68, y + 14);
        if (z && split) {
            textC("DISABLED", 155, y + 90, 0x808080ff);
            textC("This input is off.", 155, y + 112, 0x606060ff);
            continue;
        }
        int buffered = live.inN[z], shown = buffered ? live.in[z] - 1 : live.sample[z] - 1;
        miniMolecule(shown, 99, y + 40);
        textC(MATS[shown].name, 155, y + 158, buffered ? 0xe8e8e8ff : 0x909090ff);
        textC(buffered ? "from pipe: " + std::to_string(buffered) : "pipe empty", 155, y + 178, buffered ? 0x70e090ff : 0xc08040ff);
        textC("click: test item", 155, y + 198, 0x707070ff);
        bool left = click(24, y, 262, 220), right = rclk && hover(24, y, 262, 220);
        if (left || right) {
            live.sample[z] = (live.sample[z] - 1 + (left ? 1 : NMAT - 1)) % NMAT + 1;
            testing = false;
        }
    }

    // output panels (right)
    for (int o = 0; o < 2; o++) {
        float y = 16 + o * 232;
        bool on = split || o == 1;
        int slot = split ? o : 0;
        scPanel(994, y, 262, 220);
        greek(o ? 3 : 2, 1018, y + 22, 9, 0xe0e0e0ff, 2);
        text(o ? "OUTPUT omega" : "OUTPUT psi", 1038, y + 14);
        if (!on) {
            textC("DISABLED", 1125, y + 90, 0x808080ff);
            textC("This output is off.", 1125, y + 112, 0x606060ff);
            continue;
        }
        int m = r.last[slot] - 1;
        miniMolecule(m, 1069, y + 40);
        textC(m >= 0 ? MATS[m].name : "nothing yet", 1125, y + 160, 0xc8c8c8ff);
        if (!testing && b.item[slot]) textC("port full: add a pipe", 1125, y + 184, 0xffa63aff);
    }
    scPanel(994, 484, 262, 62);
    for (int i = 0; i < 8; i++) {
        float a = i * .785398f - 1.5708f;
        disc(1030 + std::cos(a) * 17, 515 + std::sin(a) * 17, 7, i < (int)r.made ? 0xd02820ff : 0x3a1c1aff);
    }
    text("Produced " + std::to_string(r.made), 1070, 496);
    text("Cycles " + std::to_string(r.cycles), 1070, 520);

    // bottom bar
    box(0, 552, 1280, 168, 0x0a0a0aff);
    box(0, 552, 1280, 2, 0x3c3c3cff);
    auto sbtn = [&](float x, float y, float wd, float h, const string& label, bool on, const char* help) {
        if (hover(x, y, wd, h)) tip = help;
        return hudBtn(x, y, wd, h, label, on);
    };
    bool stop = sbtn(12, 562, 62, 46, "", false, "Stop and clear the board");
    bool pause = sbtn(80, 562, 62, 46, "", false, "Pause");
    bool run = sbtn(148, 562, 62, 46, "", r.running, "Run with items from the pipes");
    bool step = sbtn(216, 562, 72, 46, "STEP", false, "One step");
    box(34, 576, 18, 18, 0xd8d4c4ff);
    box(100, 576, 7, 18, 0xd8d4c4ff);
    box(114, 576, 7, 18, 0xd8d4c4ff);
    tri(170, 574, 170, 596, 190, 585, 0xd8d4c4ff);
    if (stop) testing = false, rxClear(live);
    if (pause) r.running = 0;
    if (run) {
        testing = false;
        paused = false;
        if (live.error || (!live.cycles && !live.na)) {
            if (!rxStart(live)) notice = "Place a START instruction first";
        } else live.running = 1;
    }
    if (step) {
        Rx& c = testing ? testRx : live;
        if (c.error || (!c.cycles && !c.na)) rxStart(c);
        c.running = 1;
        uint8_t dummy[2] = {0, 0};
        if (testing)
            for (int z = 0; z < 2; z++)
                if (!c.inN[z]) c.in[z] = c.sample[z], c.inN[z] = 1;
        rxStep(c, testing ? dummy : b.item);
        c.running = 0;
    }
    if (sbtn(12, 614, 138, 46, "TEST", testing, "Free trial run: uses no resources")) {
        testRx = live;
        testRx.in[0] = testRx.in[1] = testRx.inN[0] = testRx.inN[1] = 0;
        testing = rxStart(testRx);
        paused = false;
        if (!testing) notice = "Place a START instruction first";
    }
    if (sbtn(156, 614, 64, 46, "Undo", false, "Undo the last edit")) undoRedo(live, undoStack, redoStack);
    if (sbtn(224, 614, 64, 46, "Redo", false, "Redo")) undoRedo(live, redoStack, undoStack);
    if (sbtn(12, 666, 138, 46, "Handbook", false, "Elements and compounds (B)")) openHandbook();
    if (sbtn(156, 666, 64, 46, "Exit", false, "Back to the sector (Esc)")) screen = S_FIELD, testing = false;
    if (sbtn(224, 666, 64, 46, "x" + std::to_string(1 << speed), false, "Pulse speed")) speed = (speed + 1) % 3, acc = 0;

    for (int i = 0; i < 16; i++) {                                   // instruction palette
        float x = 304 + (i % 8) * 66, y = 560 + (i / 8) * 78;
        const Pal& p = PAL[i];
        bool allowed = p.brush < 100 || opAllowed(p.brush - 100, split);
        box(x, y, 62, 74, brush == p.brush ? 0x5a5a5aff : 0x1c2a40ff);
        frame(x, y, 62, 74, brush == p.brush ? 0xffffffff : 0x3c5478ff, 2);
        if (!allowed) GA = .25f;
        if (p.brush < 4) {
            disc(x + 31, y + 29, 22, WC[layer]);
            arrowHead(x + 31, y + 29, p.brush, 11, 0xffffffff);
        } else opIcon(x + 31, y + 29, 22, p.brush - 100, WC[layer]);
        textC(p.keyName, x + 31, y + 54, 0xc0c8d8ff);
        GA = 1;
        if (hover(x, y, 62, 74)) tip = p.name, infoOp = i;
        if (allowed && click(x, y, 62, 74)) brush = p.brush;
    }
    for (int k = 0; k < 2; k++) {
        float y = 560 + k * 56;
        box(838, y, 96, 52, layer == k ? WC[k] : 0x202020ff);
        frame(838, y, 96, 52, WC[k], 3);
        textC(k ? "BLUE" : "RED", 886, y + 18, 0xffffffff);
        if (click(838, y, 96, 52)) layer = k;
    }
    if (hudBtn(838, 674, 96, 38, "Erase X", brush == 200)) brush = 200;
    scPanel(942, 560, 326, 152);
    if (infoAtom >= 0) {
        const Atom& a = r.at[infoAtom];
        disc(982, 600, 28, ELEM[a.el].color);
        textC(ELEM[a.el].sym, 982, 584, 0x101010ff, FBIG);
        text(ELEM[a.el].name, 1022, 582);
        text("bonds " + std::to_string(degree(a)) + " of " + std::to_string(ELEM[a.el].valence), 1022, 606, 0xa0a0a0ff);
    } else {
        string head = infoOp >= 0 ? PAL[infoOp].name : "Tab: red/blue waldo";
        string body = infoOp >= 0 ? PAL[infoOp].help
                                  : "Pick an instruction, then click a cell. Right click erases. Mouse over things to see them.";
        text(head, 954, 570, 0xffd23fff);
        auto lines = wrap(body, 38);
        for (size_t i = 0; i < lines.size() && i < 5; i++) text(lines[i], 954, 594 + i * 18, 0xc0c0c0ff);
    }
    int symbols = 0;
    for (int k = 0; k < 2; k++)
        for (int c = 0; c < RCELLS; c++) symbols += (live.code[k][c] != 0) + (live.arrow[k][c] != 0);
    text("Symbols " + std::to_string(symbols), 954, 690, 0x909090ff);
}

// ================================================================ audio: an original synthesized march
static void audio(void*, Uint8* out, int len) {
    static double t = 0, f1 = 0, f2 = 0, f3 = 0;
    static unsigned seed = 1;
    const int mel[] = {57, 57, 60, 64, 62, 60, 59, 56, 57, 0, 64, 65, 64, 62, 60, 59, 57, 57, 60, 64, 69, 67, 65, 64, 62, 65, 64, 60, 59, 56, 57, 0};
    float* o = (float*)out;
    float noise = sfx, th = thumpA, bg = bang;
    bool on = music;
    for (int i = 0; i < len / 4; i++) {
        t += 1. / 44100;
        int p = int(t * 3.4);
        double q = std::fmod(t * 3.4, 1.);
        seed = seed * 1103515245 + 12345;
        float n = (seed >> 16 & 1023) / 512.f - 1, v = 0;
        if (on) {
            int m = mel[p % 32];
            f1 += m ? 440 * std::pow(2, (m - 69) / 12.) / 44100 : 0;
            f2 += (p % 4 < 2 ? 55 : 82.4) / 44100;
            if (m) v += (std::fmod(f1, 1.) < .5 ? .035f : -.035f) * (1 - q * .6);
            v += (std::fabs(std::fmod(f2, 1.) - .5) - .25) * .28f * (1 - q);
            if (p % 2) v += n * .04f * std::exp(-q * 14);
        }
        f3 += 62. / 44100;
        v += std::sin(f3 * 6.28318) * th * .22f + n * (noise * .25f + bg * .5f);
        noise *= .9993f;
        th *= .9992f;
        bg *= .9988f;
        o[i] = v;
    }
    sfx = noise;
    thumpA = th;
    bang = bg;
}

// ================================================================ main loop
static void heartbeat() {
    pulse(w);
    if (testing) {
        for (int z = 0; z < 2; z++)
            if (!testRx.inN[z]) testRx.in[z] = testRx.sample[z], testRx.inN[z] = 1;
        uint8_t dummy[2] = {0, 0};
        rxStep(testRx, dummy);
    }
    for (const Bd& b : w.s[w.cur].b)
        if (b.kind == DRILL && b.hop[0] == 0 && b.timer == 0) {
            thumpA = .25f;
            break;
        }
}
static void consumeEvents() {
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Part& q) { return q.life <= 0; }), parts.end());
    for (const Event& e : events) {
        if (e.sector != w.cur || screen != S_FIELD) continue;
        switch (e.type) {
            case EV_MINE: puffs(e.x - 21, e.y - 22, 3, 0x4a4240b0, 4); sparks(e.x, e.y, 4, 0xc8a070ff, 70); break;
            case EV_MADE: puffs(e.x, e.y - 40, 6, 0xd8dcdc90, 7); sfx = .2f; break;
            case EV_SHOT:
                addPart({e.x, e.y, 0, 0, .09f, .09f, 0, 0xffe890ff, 2, e.x2, e.y2});
                sparks(e.x2, e.y2, 5, 0xffb040ff, 80);
                bang = .15f;
                break;
            case EV_HIT: sparks(e.x, e.y, 8, 0xffa040ff, 100); break;
            case EV_DEATH:
                addPart({e.x, e.y, 0, 0, 14, 14, 11, 0x1a0c0aa0, 3, 0, 0});
                sparks(e.x, e.y, 14, 0x8a2a18ff, 90);
                sfx = .3f;
                break;
            case EV_PLACE: puffs(e.x, e.y, 4, 0xb8c0c870, 4); break;
            case EV_BREAK: puffs(e.x, e.y, 6, 0x60585290, 6); sparks(e.x, e.y, 10, 0x9a9a90ff, 90); sfx = .25f; break;
            case EV_BREACH: puffs(23.5f * TILE, 15.5f * TILE, 30, 0x302824c0, 12); sfx = 1; break;
        }
    }
    events.clear();
}
static void keyDown(SDL_Keycode c) {
    if (c == SDLK_ESCAPE) {
        if (screen == S_FIELD) {
            if (picker >= 0) picker = -1;
            else if (tool) tool = NONE;
            else save(), screen = S_MENU;
        } else if (screen == S_BOOK) screen = bookBack;
        else if (screen != S_MENU) screen = S_FIELD, testing = false;
        return;
    }
    if (screen == S_MENU) return;
    if (c == SDLK_b) {
        if (screen == S_BOOK) screen = bookBack;
        else openHandbook();
    }
    if (c == SDLK_m && (screen == S_FIELD || screen == S_MAP)) screen = screen == S_MAP ? S_FIELD : S_MAP;
    if (screen == S_FIELD) {
        if (c == SDLK_f) freeCam = false;
        if (c == SDLK_SPACE) fireTap = true;
        if (c == SDLK_r) rot = (rot + 1) % 4;
        if (c == SDLK_q && reload(w)) notice = "Reloaded", sfx = .3f;
    } else if (screen == S_REACTOR) {
        if (c == SDLK_TAB) layer ^= 1;
        if (c == SDLK_x) brush = 200;
        for (const Pal& p : PAL)
            if (p.key == c) brush = p.brush;
    }
}

int main(int, char**) {
    char* base = SDL_GetBasePath();
    string dir = base ? base : "";
    SDL_free(base);
    std::snprintf(logPath, sizeof logPath, "%sgvxe.log", dir.c_str());
    signal(SIGSEGV, crashHandler);
    signal(SIGABRT, crashHandler);
    signal(SIGFPE, crashHandler);
    signal(SIGBUS, crashHandler);
    std::set_terminate([] {
        logMsg("unhandled C++ exception");
        std::abort();
    });
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fatal("SDL_Init", SDL_GetError()); return 1; }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) logMsg("audio unavailable: %s", SDL_GetError());
    if (TTF_Init() != 0) { fatal("TTF_Init", SDL_GetError()); return 1; }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    win = SDL_CreateWindow("GVxE", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_RESIZABLE);
    if (!win) { fatal("window", SDL_GetError()); return 1; }
    R = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!R) {
        logMsg("no accelerated renderer (%s), using software", SDL_GetError());
        R = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!R) { fatal("renderer", SDL_GetError()); return 1; }
    SDL_RenderSetLogicalSize(R, 1280, 720);
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
    string font = dir + "Mx437_DOS-V_TWN16.ttf";
    F = TTF_OpenFont(font.c_str(), 16);
    FBIG = TTF_OpenFont(font.c_str(), 32);
    if (!F || !FBIG) { fatal("font not found", font.c_str()); return 1; }
    SDL_AudioSpec a{};
    a.freq = 44100;
    a.format = AUDIO_F32SYS;
    a.channels = 1;
    a.samples = 1024;
    a.callback = audio;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &a, nullptr, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
    else logMsg("no audio device: %s", SDL_GetError());
    for (Flake& f : flakes) f = {rnd(0, 1280), rnd(0, 720), rnd(22, 60), rnd(1.5f, 3)};
    logMsg("game started");

    Uint32 before = SDL_GetTicks();
    while (!quitGame) {
        clk = rclk = false;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quitGame = true;
            if (e.type == SDL_MOUSEBUTTONDOWN) {
                mx = e.button.x;
                my = e.button.y;
                if (e.button.button == SDL_BUTTON_LEFT) clk = true;
                if (e.button.button == SDL_BUTTON_RIGHT) rclk = true;
            }
            if (e.type == SDL_MOUSEMOTION) mx = e.motion.x, my = e.motion.y;
            if (e.type == SDL_MOUSEWHEEL && screen == S_FIELD && e.wheel.y)
                zoom = std::clamp(zoom * (e.wheel.y > 0 ? 1.15f : .87f), .5f, 2.2f);
            if (e.type == SDL_KEYDOWN && !e.key.repeat) keyDown(e.key.keysym.sym);
        }
        buttons = SDL_GetMouseState(nullptr, nullptr);
        Uint32 now = SDL_GetTicks();
        float dt = std::min(.05f, (now - before) / 1000.f);
        before = now;
        clockT += dt;
        toastT -= dt;
        if ((confirmT -= dt) < 0) confirmDel = 0;
        if (screen != S_MENU && !paused) {
            acc += dt;
            while (acc >= PERIOD[speed]) acc -= PERIOD[speed], heartbeat();
            for (int n = 0; n < NSEC; n++) update(w, n, dt);
        }
        phase = paused ? 1 : std::min(1.f, acc / PERIOD[speed]);
        consumeEvents();
        tip.clear();
        tip2.clear();
        switch (screen) {
            case S_MENU: menuScreen(dt); break;
            case S_FIELD: fieldScreen(dt); break;
            case S_MAP: mapScreen(dt); break;
            case S_REACTOR: reactorScreen(); break;
            case S_BOOK: bookScreen(); break;
        }
        if (!notice.empty()) toast = notice, toastT = 3.5f, notice.clear();
        if (toastT > 0) {
            float wd = textW(toast) + 28, y = screen == S_REACTOR ? 522 : screen == S_FIELD ? 98 : 640;
            box(640 - wd / 2, y, wd, 28, 0x5a1812f0);
            frame(640 - wd / 2, y, wd, 28, 0xffd37fff, 2);
            textC(toast, 640, y + 6, 0xffe8b0ff);
        }
        drawTooltip();
        SDL_RenderPresent(R);
        Uint32 used = SDL_GetTicks() - now;
        if (used < 15) SDL_Delay(15 - used);
    }
    if (screen != S_MENU && !saveWorld(w, savePath(slotNo))) logMsg("save on exit failed");
    logMsg("game closed");
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}
