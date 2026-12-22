// GVxE - simulation core: pure C++17, no SDL, so it can be tested headless (test_sim.cpp).
// Read GVXE.txt before changing anything, and record your change there.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace gv {

constexpr int MW = 48, MH = 32, TILE = 32, NSEC = 3;
constexpr int NB = 900, NRX = 48, NE = 80, NBUL = 48, NAT = 40;
constexpr int RW = 10, RH = 8, RCELLS = RW * RH, MAG = 30;
inline constexpr int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};   // 0=E 1=S 2=W 3=N
inline int opp(int d) { return (d + 2) & 3; }

// ------------------------------------------------------------------ chemistry
enum Element : uint8_t { EH, EC, EO, EP, EFE, ECU, NEL };
struct ElementInfo { const char* sym; const char* name; int valence; uint32_t color; const char* source; };
inline constexpr ElementInfo ELEM[NEL] = {
    {"H", "Hydrogen", 1, 0xf4f4f4ff, "Split from ice"},
    {"C", "Carbon", 4, 0xc4e8a8ff, "Coal: Kola, Baku"},
    {"O", "Oxygen", 2, 0xf2a8b2ff, "Split from ice"},
    {"P", "Phosphorus", 3, 0xecdc70ff, "Mined: Kola"},
    {"Fe", "Iron", 3, 0xaab4c2ff, "Mined: all sectors"},
    {"Cu", "Copper", 1, 0xe48c48ff, "Mined: Norilsk"}};

struct MAtom { uint8_t el; int8_t x, y; };
struct MBond { uint8_t a, b, order; };
struct Material { const char* formula; const char* name; int na; MAtom a[5]; int nb; MBond b[4]; };
// Everything that can travel in a pipe. To add a compound, add it here (and to the enum).
// Bonded atoms must be side by side; the whole shape must fit in 3x3.
enum Mat { MFE, MCU, MP, MC, MICE, MHYD, MO, MH2, MO2, MCO2, MCH4, MCU3P, MSTEEL, NMAT };
inline const Material MATS[NMAT] = {
    {"Fe", "Iron", 1, {{EFE, 0, 0}}, 0, {}},
    {"Cu", "Copper", 1, {{ECU, 0, 0}}, 0, {}},
    {"P", "Phosphorus", 1, {{EP, 0, 0}}, 0, {}},
    {"C", "Coal (carbon)", 1, {{EC, 0, 0}}, 0, {}},
    {"H2O", "Ice (water)", 3, {{EO, 0, 0}, {EH, 1, 0}, {EH, 0, 1}}, 2, {{0, 1, 1}, {0, 2, 1}}},
    {"H", "Hydrogen atom", 1, {{EH, 0, 0}}, 0, {}},
    {"O", "Oxygen atom", 1, {{EO, 0, 0}}, 0, {}},
    {"H2", "Hydrogen gas", 2, {{EH, 0, 0}, {EH, 1, 0}}, 1, {{0, 1, 1}}},
    {"O2", "Oxygen gas", 2, {{EO, 0, 0}, {EO, 1, 0}}, 1, {{0, 1, 2}}},
    {"CO2", "Carbon dioxide", 3, {{EO, 0, 0}, {EC, 1, 0}, {EO, 2, 0}}, 2, {{0, 1, 2}, {1, 2, 2}}},
    {"CH4", "Methane", 5, {{EC, 1, 1}, {EH, 1, 0}, {EH, 0, 1}, {EH, 2, 1}, {EH, 1, 2}}, 4,
        {{0, 1, 1}, {0, 2, 1}, {0, 3, 1}, {0, 4, 1}}},
    {"Cu3P", "Copper phosphide", 4, {{EP, 1, 0}, {ECU, 0, 0}, {ECU, 2, 0}, {ECU, 1, 1}}, 3,
        {{0, 1, 1}, {0, 2, 1}, {0, 3, 1}}},
    {"Fe3C", "Steel", 4, {{EC, 1, 0}, {EFE, 0, 0}, {EFE, 2, 0}, {EFE, 1, 1}}, 3,
        {{0, 1, 1}, {0, 2, 1}, {0, 3, 1}}}};

// A molecule is known if the list of (element, number of bonds) matches a material.
inline int identifySig(std::vector<int> sig) {
    std::sort(sig.begin(), sig.end());
    for (int m = 0; m < NMAT; m++) {
        const Material& M = MATS[m];
        if ((int)sig.size() != M.na) continue;
        std::vector<int> want;
        for (int i = 0; i < M.na; i++) {
            int deg = 0;
            for (int j = 0; j < M.nb; j++)
                if (M.b[j].a == i || M.b[j].b == i) deg += M.b[j].order;
            want.push_back(M.a[i].el * 16 + deg);
        }
        std::sort(want.begin(), want.end());
        if (want == sig) return m;
    }
    return -1;
}

// ------------------------------------------------------------------ buildings
enum Kind : uint8_t { NONE, DRILL, PIPE, ROUTER, JUNCTION, SORTER, GATE, BRIDGE, UNLOADER,
                      WALL, STEELWALL, TURRET, SYNTH, SPLITTER, TERMINAL, CORE, NKIND };
struct Cost { uint8_t mat, n; };
struct KindInfo { const char* name; int size, hp; Cost cost[2]; const char* help; };
inline const KindInfo KIND[NKIND] = {
    {"", 0, 0, {}, ""},
    {"Drill", 2, 120, {{MFE, 12}}, "Place on a vein. Mines 1 unit every 4 pulses into its OUT port."},
    {"Pipe", 1, 60, {{MFE, 1}}, "Moves items 1 tile per pulse. Drag to lay a path."},
    {"Router", 1, 80, {{MFE, 3}}, "Hands items out to every side in turn."},
    {"Junction", 1, 80, {{MFE, 3}}, "Two lines cross without mixing."},
    {"Sorter", 1, 80, {{MFE, 4}}, "Chosen item goes straight, others turn aside. Double-click."},
    {"Overflow gate", 1, 80, {{MFE, 4}}, "Goes straight. Turns aside only when the way is full."},
    {"Bridge pipe", 1, 80, {{MFE, 4}, {MCU, 1}}, "Jumps a gap of up to 3 tiles to the next bridge."},
    {"Unloader", 1, 80, {{MFE, 8}}, "Back against the Core. Double-click to pick an item."},
    {"Wall", 1, 300, {{MFE, 3}}, "Holds back the creatures."},
    {"Steel wall", 1, 900, {{MSTEEL, 1}}, "A far tougher wall of reactor steel."},
    {"Turret", 2, 160, {{MFE, 25}}, "Fires only when fed Fe or steel through its IN port."},
    {"Synthesis reactor", 4, 220, {{MFE, 40}}, "2 IN, 1 OUT. Makes and breaks bonds. Double-click."},
    {"Splitter reactor", 4, 220, {{MFE, 40}}, "1 IN, 2 OUT. Only breaks bonds. Double-click."},
    {"Rail terminal", 2, 300, {}, "Carries items to the linked sector."},
    {"Core silo", 3, 900, {}, "Stores all resources. 4 IN ports."}};

inline bool isReactor(int k) { return k == SYNTH || k == SPLITTER; }
inline bool isLogistic(int k) { return k >= PIPE && k <= UNLOADER; }

struct Port { int x, y, side, in, ch; };   // building cell, outward side, input?, channel
// Ports are defined for a building facing east, then rotated with it.
inline int ports(int kind, int bx, int by, int dir, Port* out) {
    static const Port drill[] = {{1, 0, 0, 0, 0}};
    static const Port unl[] = {{0, 0, 0, 0, 0}};
    static const Port sort[] = {{0, 0, 2, 1, 0}};
    static const Port turret[] = {{0, 1, 2, 1, 0}};
    static const Port synth[] = {{0, 0, 2, 1, 0}, {0, 3, 2, 1, 1}, {3, 2, 0, 0, 0}};
    static const Port split[] = {{0, 1, 2, 1, 0}, {3, 0, 0, 0, 0}, {3, 3, 0, 0, 1}};
    static const Port term[] = {{1, 0, 0, 1, 0}, {1, 1, 0, 0, 0}};
    static const Port core[] = {{1, 0, 3, 1, 0}, {2, 1, 0, 1, 0}, {1, 2, 1, 1, 0}, {0, 1, 2, 1, 0}};
    const Port* p = nullptr;
    int n = 0;
    switch (kind) {
        case DRILL: p = drill; n = 1; break;
        case UNLOADER: p = unl; n = 1; break;
        case SORTER: case GATE: p = sort; n = 1; break;
        case TURRET: p = turret; n = 1; break;
        case SYNTH: p = synth; n = 3; break;
        case SPLITTER: p = split; n = 3; break;
        case TERMINAL: p = term; n = 2; break;
        case CORE: p = core; n = 4; dir = 0; break;
        default: return 0;
    }
    int size = KIND[kind].size;
    for (int i = 0; i < n; i++) {
        Port q = p[i];
        for (int r = 0; r < dir; r++) {
            int nx = size - 1 - q.y;
            q.y = q.x;
            q.x = nx;
            q.side = (q.side + 1) & 3;
        }
        q.x += bx;
        q.y += by;
        out[i] = q;
    }
    return n;
}

// Items are stored as (material + 1); 0 means empty.
struct Bd {
    uint8_t kind, dir, filter, rr, x, y, timer, ammo, steel;
    int8_t rx;                        // reactor program slot, -1 if none
    float hp, cd, aim, flash;
    uint8_t item[4], from[4], hop[4]; // hop > 0: moved this pulse (used for animation)
    uint8_t queue[NMAT];              // rail terminal: items waiting to come out
};

// ------------------------------------------------------------------ reactor
enum Op : uint8_t { OP_NONE, OP_START, OP_INA, OP_INB, OP_OUTA, OP_OUTB, OP_GRAB, OP_DROP,
                    OP_BOND, OP_UNBOND, OP_ROTCW, OP_ROTCCW, OP_SYNC, NOP };
enum { W_NONE, W_INA, W_INB, W_OUTA, W_OUTB, W_SYNC };
enum { E_NONE, E_INPUT, E_COLLIDE, E_BOTH, E_FULL };
inline const char* const ERRTXT[] = {"", "Input area is blocked", "Collision",
                                     "Both waldos pull one molecule", "Too many atoms"};

struct Atom { uint8_t el; int8_t x, y, px, py; uint8_t bond[4]; };
struct Waldo { int8_t x, y, px, py; uint8_t dir, on, hold, wait; };
struct Rx {
    uint8_t used, splitter, running, error, warn;
    uint8_t code[2][RCELLS], arrow[2][RCELLS];   // arrow = direction + 1
    Atom at[NAT];
    uint8_t na;
    Waldo w[2];
    uint32_t cycles, made;
    uint8_t in[2], inN[2], last[2], sample[2];   // input buffers, last products, test reagents
};

inline bool opAllowed(int op, bool splitter) {
    if (splitter) return op != OP_BOND && op != OP_INB;
    return op != OP_OUTA;
}
inline bool isBonder(int x, int y) { return (x == 4 || x == 5) && (y == 3 || y == 4); }
inline int atomAt(const Rx& r, int x, int y) {
    for (int i = 0; i < r.na; i++)
        if (r.at[i].x == x && r.at[i].y == y) return i;
    return -1;
}
inline int degree(const Atom& a) { return a.bond[0] + a.bond[1] + a.bond[2] + a.bond[3]; }

// Labels connected molecules; returns how many there are.
inline int molecules(const Rx& r, int* lab) {
    int n = 0, stack[NAT];
    for (int i = 0; i < r.na; i++) lab[i] = -1;
    for (int i = 0; i < r.na; i++) {
        if (lab[i] >= 0) continue;
        int top = 0;
        stack[top++] = i;
        lab[i] = n;
        while (top) {
            const Atom& a = r.at[stack[--top]];
            for (int d = 0; d < 4; d++) {
                if (!a.bond[d]) continue;
                int j = atomAt(r, a.x + DX[d], a.y + DY[d]);
                if (j >= 0 && lab[j] < 0) {
                    lab[j] = n;
                    stack[top++] = j;
                }
            }
        }
        n++;
    }
    return n;
}

inline void rxClear(Rx& r) {      // empties the board; input buffers are kept
    r.na = 0;
    r.cycles = r.made = 0;
    r.running = r.error = r.warn = 0;
    std::memset(r.w, 0, sizeof r.w);
    for (int k = 0; k < 2; k++)
        for (int c = 0; c < RCELLS; c++)
            if (r.code[k][c] == OP_START) {
                Waldo& w = r.w[k];
                w.on = 1;
                w.x = w.px = c % RW;
                w.y = w.py = c / RW;
                w.dir = r.arrow[k][c] ? r.arrow[k][c] - 1 : 0;
                break;
            }
}
inline bool rxStart(Rx& r) {
    rxClear(r);
    r.running = r.w[0].on || r.w[1].on;
    return r.running;
}

// Spawns material m in input zone z (0 = alpha, 1 = beta).
inline void rxSpawn(Rx& r, int m, int z) {
    const Material& M = MATS[m];
    int ox = 1, oy = z ? 5 : 1, base = r.na;
    if (r.na + M.na > NAT) { r.error = E_FULL; return; }
    for (int i = 0; i < M.na; i++)
        if (atomAt(r, ox + M.a[i].x, oy + M.a[i].y) >= 0) { r.error = E_INPUT; return; }
    for (int i = 0; i < M.na; i++) {
        Atom a{};
        a.el = M.a[i].el;
        a.x = a.px = ox + M.a[i].x;
        a.y = a.py = oy + M.a[i].y;
        r.at[r.na++] = a;
    }
    for (int i = 0; i < M.nb; i++) {
        Atom &a = r.at[base + M.b[i].a], &b = r.at[base + M.b[i].b];
        for (int d = 0; d < 4; d++)
            if (a.x + DX[d] == b.x && a.y + DY[d] == b.y) a.bond[d] = b.bond[opp(d)] = M.b[i].order;
    }
}

inline void rxBond(Rx& r, int delta) {
    for (int i = 0; i < r.na; i++) {
        Atom& a = r.at[i];
        if (!isBonder(a.x, a.y)) continue;
        for (int d = 0; d < 2; d++) {             // only E and S, so each pair is visited once
            if (!isBonder(a.x + DX[d], a.y + DY[d])) continue;
            int j = atomAt(r, a.x + DX[d], a.y + DY[d]);
            if (j < 0) continue;
            Atom& b = r.at[j];
            if (delta > 0 && a.bond[d] < 3 && degree(a) < ELEM[a.el].valence && degree(b) < ELEM[b.el].valence) {
                a.bond[d]++;
                b.bond[opp(d)]++;
            } else if (delta < 0 && a.bond[d]) {
                a.bond[d]--;
                b.bond[opp(d)]--;
            }
        }
    }
}

inline void rxRotate(Rx& r, int k, bool cw) {
    Waldo& w = r.w[k];
    int i = atomAt(r, w.x, w.y);
    if (!w.hold || i < 0) return;
    int lab[NAT];
    molecules(r, lab);
    const Waldo& o = r.w[1 - k];
    if (o.on && o.hold) {
        int j = atomAt(r, o.x, o.y);
        if (j >= 0 && lab[j] == lab[i]) { r.error = E_BOTH; return; }
    }
    int nx[NAT], ny[NAT];
    for (int a = 0; a < r.na; a++) {
        nx[a] = r.at[a].x;
        ny[a] = r.at[a].y;
        if (lab[a] != lab[i]) continue;
        int dx = r.at[a].x - w.x, dy = r.at[a].y - w.y;
        nx[a] = w.x + (cw ? -dy : dy);
        ny[a] = w.y + (cw ? dx : -dx);
        if (nx[a] < 0 || ny[a] < 0 || nx[a] >= RW || ny[a] >= RH) { r.error = E_COLLIDE; return; }
    }
    for (int a = 0; a < r.na; a++)
        for (int b = a + 1; b < r.na; b++)
            if (nx[a] == nx[b] && ny[a] == ny[b]) { r.error = E_COLLIDE; return; }
    for (int a = 0; a < r.na; a++) {
        Atom& t = r.at[a];
        if (lab[a] != lab[i]) continue;
        uint8_t old[4];
        std::memcpy(old, t.bond, 4);
        for (int d = 0; d < 4; d++) t.bond[(d + (cw ? 1 : 3)) & 3] = old[d];
        t.x = nx[a];
        t.y = ny[a];
    }
}

inline void rxOutput(Rx& r, int k, int op, uint8_t* out) {
    bool splitter = r.splitter;
    int slot = (splitter && op == OP_OUTB) ? 1 : 0;
    int y0 = (splitter && slot) ? 4 : 0, y1 = (splitter && !slot) ? 4 : RH;
    int lab[NAT], n = molecules(r, lab);
    for (int m = 0; m < n; m++) {
        std::vector<int> sig;
        bool ok = true;
        for (int i = 0; i < r.na; i++) {
            if (lab[i] != m) continue;
            const Atom& a = r.at[i];
            ok = ok && a.x >= 6 && a.y >= y0 && a.y < y1;
            for (const Waldo& w : r.w)
                if (w.on && w.hold && w.x == a.x && w.y == a.y) ok = false;
            sig.push_back(a.el * 16 + degree(a));
        }
        if (!ok) continue;
        int mat = identifySig(sig);
        if (mat < 0) { r.warn = 1; continue; }      // not in the handbook: stays on the board
        if (out[slot]) { r.w[k].wait = op == OP_OUTB ? W_OUTB : W_OUTA; return; }
        out[slot] = r.last[slot] = mat + 1;
        r.made++;
        r.warn = 0;
        int c = 0;
        for (int i = 0; i < r.na; i++)
            if (lab[i] != m) r.at[c++] = r.at[i];
        r.na = c;
        return;
    }
}

// One pulse of the reactor. out[0..1] are the output buffers on the building.
inline void rxStep(Rx& r, uint8_t* out) {
    for (int i = 0; i < r.na; i++) r.at[i].px = r.at[i].x, r.at[i].py = r.at[i].y;
    for (Waldo& w : r.w) w.px = w.x, w.py = w.y;
    if (!r.running) return;
    int code[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        Waldo& w = r.w[k];
        if (!w.on) continue;
        int c = w.y * RW + w.x;
        if (r.arrow[k][c]) w.dir = r.arrow[k][c] - 1;
        code[k] = opAllowed(r.code[k][c], r.splitter) ? r.code[k][c] : (int)OP_NONE;
        w.wait = W_NONE;
    }
    // Phases: input, grab/drop, bonds, rotation, output, sync.
    for (int phase = 0; phase < 6 && !r.error; phase++)
        for (int k = 0; k < 2 && !r.error; k++) {
            Waldo& w = r.w[k];
            int op = code[k];
            if (phase == 0 && (op == OP_INA || op == OP_INB)) {
                int z = op == OP_INB;
                if (!r.inN[z]) { w.wait = z ? W_INB : W_INA; continue; }
                rxSpawn(r, r.in[z] - 1, z);
                if (!r.error && --r.inN[z] == 0) r.in[z] = 0;
            } else if (phase == 1 && op == OP_GRAB) {
                if (atomAt(r, w.x, w.y) >= 0) w.hold = 1;
            } else if (phase == 1 && op == OP_DROP) {
                w.hold = 0;
            } else if (phase == 2 && (op == OP_BOND || op == OP_UNBOND)) {
                rxBond(r, op == OP_BOND ? 1 : -1);
            } else if (phase == 3 && (op == OP_ROTCW || op == OP_ROTCCW)) {
                rxRotate(r, k, op == OP_ROTCW);
            } else if (phase == 4 && (op == OP_OUTA || op == OP_OUTB)) {
                rxOutput(r, k, op, out);
            } else if (phase == 5 && op == OP_SYNC) {
                if (!(r.w[1 - k].on && code[1 - k] == OP_SYNC)) w.wait = W_SYNC;
            }
        }
    if (r.error) { r.running = 0; return; }

    // Movement: both waldos and everything they hold move at the same time.
    int lab[NAT], n = molecules(r, lab);
    std::vector<int> mask(n, 0);
    bool mv[2] = {false, false};
    for (int k = 0; k < 2; k++) {
        Waldo& w = r.w[k];
        if (!w.on) continue;
        if (w.hold) {
            int i = atomAt(r, w.x, w.y);
            if (i < 0) w.hold = 0;
            else mask[lab[i]] |= 1 << k;
        }
        int nx = w.x + DX[w.dir], ny = w.y + DY[w.dir];
        mv[k] = !w.wait && nx >= 0 && ny >= 0 && nx < RW && ny < RH;
    }
    int ax[NAT], ay[NAT];
    for (int i = 0; i < r.na; i++) {
        int m = mask[lab[i]], who = -1;
        if (m == 1 && mv[0]) who = 0;
        if (m == 2 && mv[1]) who = 1;
        if (m == 3) {
            if (mv[0] != mv[1] || (mv[0] && r.w[0].dir != r.w[1].dir)) { r.error = E_BOTH; r.running = 0; return; }
            if (mv[0]) who = 0;
        }
        ax[i] = r.at[i].x + (who < 0 ? 0 : DX[r.w[who].dir]);
        ay[i] = r.at[i].y + (who < 0 ? 0 : DY[r.w[who].dir]);
        if (ax[i] < 0 || ay[i] < 0 || ax[i] >= RW || ay[i] >= RH) r.error = E_COLLIDE;
    }
    for (int i = 0; i < r.na && !r.error; i++)
        for (int j = i + 1; j < r.na; j++) {
            bool same = ax[i] == ax[j] && ay[i] == ay[j];
            bool swap = ax[i] == r.at[j].x && ay[i] == r.at[j].y && ax[j] == r.at[i].x && ay[j] == r.at[i].y;
            if (same || swap) { r.error = E_COLLIDE; break; }
        }
    if (r.error) { r.running = 0; return; }
    for (int i = 0; i < r.na; i++) r.at[i].x = ax[i], r.at[i].y = ay[i];
    for (int k = 0; k < 2; k++)
        if (mv[k]) r.w[k].x += DX[r.w[k].dir], r.w[k].y += DY[r.w[k].dir];
    r.cycles++;
}

// ------------------------------------------------------------------ world
struct Enemy { float x, y, hp; };
struct Bullet { float x, y, vx, vy, life; };
struct Sector {
    uint8_t ore[MH][MW];       // material + 1
    uint16_t grid[MH][MW];     // building index + 1
    uint8_t seen[MH][MW];
    Bd b[NB];
    Rx rx[NRX];
    Enemy e[NE];
    Bullet bul[NBUL];
    int stock[NMAT];
    int queued;
    float spawnCd, px, py;
};
struct World {
    Sector s[NSEC];
    int cur, link[3], ammo, waves;
    uint32_t pulses;
};

enum EvType { EV_MINE, EV_MADE, EV_SHOT, EV_HIT, EV_DEATH, EV_PLACE, EV_BREAK, EV_BREACH };
struct Event { int type, sector; float x, y, x2, y2; };
inline std::vector<Event> events;   // drained by the renderer (particles, sound)
inline std::string notice;          // message for the player

inline const char* const SECNAME[NSEC] = {"NORILSK", "KOLA", "BAKU"};
inline const char* const SECDESC[NSEC] = {"Fe, Cu, ice", "Fe, P, coal", "Fe, coal (refinery)"};
inline constexpr int LK[3][2] = {{0, 2}, {1, 2}, {0, 1}};
inline constexpr int TPOS[3][2][2] = {{{46, 15}, {0, 8}}, {{46, 15}, {0, 22}}, {{23, 30}, {23, 0}}};

inline int bdAt(const Sector& s, int x, int y) {
    if (x < 0 || y < 0 || x >= MW || y >= MH) return -1;
    return (int)s.grid[y][x] - 1;
}
inline uint8_t oreUnder(const Sector& s, int x, int y, int n) {
    int cnt[NMAT + 1] = {}, best = 0;
    for (int j = y; j < y + n; j++)
        for (int i = x; i < x + n; i++)
            if (i >= 0 && j >= 0 && i < MW && j < MH && s.ore[j][i]) cnt[s.ore[j][i]]++;
    for (int m = 1; m <= NMAT; m++)
        if (cnt[m] > cnt[best] || (!best && cnt[m])) best = m;
    return best;
}
inline bool canAfford(const Sector& s, int kind) {
    for (const Cost& c : KIND[kind].cost)
        if (c.n && s.stock[c.mat] < c.n) return false;
    return true;
}
// Returns nullptr when the building may be placed, otherwise the reason.
inline const char* placeError(const Sector& s, int kind, int x, int y, bool free = false) {
    int n = KIND[kind].size;
    if (x < 0 || y < 0 || x + n > MW || y + n > MH) return "Outside the sector";
    for (int j = y; j < y + n; j++)
        for (int i = x; i < x + n; i++)
            if (s.grid[j][i]) return "Space is occupied";
    if (free) return nullptr;
    if (!isLogistic(kind) && s.px >= x * TILE && s.px < (x + n) * TILE && s.py >= y * TILE && s.py < (y + n) * TILE)
        return "You are standing there";
    if (kind == DRILL && !oreUnder(s, x, y, n)) return "The drill needs a vein";
    if (isReactor(kind)) {
        int used = 0;
        for (const Rx& r : s.rx) used += r.used;
        if (used >= NRX) return "Reactor limit reached";
    }
    if (!canAfford(s, kind)) return "Not enough resources";
    return nullptr;
}
inline int place(Sector& s, int kind, int x, int y, int dir, bool free = false) {
    const char* err = placeError(s, kind, x, y, free);
    if (err) { notice = err; return -1; }
    int k = 0;
    while (k < NB && s.b[k].kind) k++;
    if (k == NB) { notice = "Building limit reached"; return -1; }
    if (!free)
        for (const Cost& c : KIND[kind].cost)
            if (c.n) s.stock[c.mat] -= c.n;
    Bd& b = s.b[k];
    b = Bd{};
    b.kind = kind;
    b.x = x;
    b.y = y;
    b.dir = kind == CORE ? 0 : dir;
    b.hp = KIND[kind].hp;
    b.rx = -1;
    b.aim = b.dir * 1.5708f;
    if (kind == DRILL) b.filter = oreUnder(s, x, y, 2);
    if (isReactor(kind))
        for (int i = 0; i < NRX; i++)
            if (!s.rx[i].used) {
                s.rx[i] = Rx{};
                s.rx[i].used = 1;
                s.rx[i].splitter = kind == SPLITTER;
                s.rx[i].sample[0] = kind == SPLITTER ? MICE + 1 : MHYD + 1;
                s.rx[i].sample[1] = MHYD + 1;
                b.rx = i;
                break;
            }
    for (int j = y; j < y + KIND[kind].size; j++)
        for (int i = x; i < x + KIND[kind].size; i++) s.grid[j][i] = k + 1;
    return k;
}
inline void demolish(Sector& s, int k, bool refund) {
    Bd& b = s.b[k];
    if (!b.kind) return;
    if (refund)
        for (const Cost& c : KIND[b.kind].cost) s.stock[c.mat] += c.n / 2;
    if (b.rx >= 0) s.rx[b.rx].used = 0;
    for (int j = b.y; j < b.y + KIND[b.kind].size; j++)
        for (int i = b.x; i < b.x + KIND[b.kind].size; i++) s.grid[j][i] = 0;
    b = Bd{};
}

// ------------------------------------------------------------------ transport
struct Cand { int x, y, d, hop; };
// Where may the item in slot `sub` of building k go? Returns the candidates in order of preference.
inline int candidates(const Sector& s, int k, int sub, Cand* c) {
    const Bd& b = s.b[k];
    auto ahead = [&](int d, int hop) { return Cand{b.x + DX[d] * hop, b.y + DY[d] * hop, d, hop}; };
    switch (b.kind) {
        case PIPE: c[0] = ahead(b.dir, 1); return 1;
        case JUNCTION: c[0] = ahead(sub, 1); return 1;
        case BRIDGE: {
            for (int h = 1; h <= 4; h++) {
                int j = bdAt(s, b.x + DX[b.dir] * h, b.y + DY[b.dir] * h);
                if (j >= 0 && s.b[j].kind == BRIDGE && s.b[j].dir == b.dir) { c[0] = ahead(b.dir, h); return 1; }
            }
            c[0] = ahead(b.dir, 1);
            return 1;
        }
        case ROUTER: {
            int n = 0;
            for (int i = 0; i < 4; i++) {
                int d = (b.rr + i) & 3;
                if (d != opp(b.from[0])) c[n++] = ahead(d, 1);
            }
            return n;
        }
        case SORTER: case GATE: {
            int a = (b.dir + ((b.rr & 1) ? 1 : 3)) & 3, z = opp(a), n = 0;
            if (b.kind == GATE || b.item[0] == b.filter) c[n++] = ahead(b.dir, 1);
            if (b.kind == GATE || b.item[0] != b.filter) c[n++] = ahead(a, 1), c[n++] = ahead(z, 1);
            return n;
        }
        default: {
            Port p[4];
            int np = ports(b.kind, b.x, b.y, b.dir, p);
            for (int i = 0; i < np; i++)
                if (!p[i].in && p[i].ch == sub) {
                    c[0] = {p[i].x + DX[p[i].side], p[i].y + DY[p[i].side], p[i].side, 1};
                    return 1;
                }
            return 0;
        }
    }
}
// Does the tile accept an item moving in direction d? Fills the building, slot/channel and sink flag.
inline bool target(const Sector& s, int tx, int ty, int d, int& k, int& sub, bool& sink) {
    k = bdAt(s, tx, ty);
    if (k < 0) return false;
    const Bd& q = s.b[k];
    sink = false;
    sub = 0;
    switch (q.kind) {
        case PIPE: case BRIDGE: return d != opp(q.dir);
        case ROUTER: return true;
        case JUNCTION: sub = d; return true;
        case SORTER: case GATE: return d == q.dir;
        case TURRET: case SYNTH: case SPLITTER: case CORE: case TERMINAL: {
            Port p[4];
            int np = ports(q.kind, q.x, q.y, q.dir, p);
            for (int i = 0; i < np; i++)
                if (p[i].in && p[i].x == tx && p[i].y == ty && p[i].side == opp(d)) {
                    sub = p[i].ch;
                    sink = true;
                    return true;
                }
            return false;
        }
        default: return false;
    }
}
inline int partner(int link, int sn) { return LK[link][0] == sn ? LK[link][1] : LK[link][0]; }
inline int terminalLink(int sn, const Bd& b) {
    for (int l = 0; l < 3; l++)
        for (int e = 0; e < 2; e++)
            if (LK[l][e] == sn && TPOS[l][e][0] == b.x && TPOS[l][e][1] == b.y) return l;
    return -1;
}
inline Bd* linkedTerminal(World& w, int sn, const Bd& b) {
    int l = terminalLink(sn, b);
    if (l < 0 || !w.link[l]) return nullptr;
    for (Bd& q : w.s[partner(l, sn)].b)
        if (q.kind == TERMINAL && terminalLink(partner(l, sn), q) == l) return &q;
    return nullptr;
}
inline int queueTotal(const Bd& b) {
    int n = 0;
    for (int m = 0; m < NMAT; m++) n += b.queue[m];
    return n;
}
// Feeds item (material + 1) into a sink building. False if it has no room.
inline bool sinkPush(World& w, int sn, int k, int ch, int item) {
    Sector& s = w.s[sn];
    Bd& b = s.b[k];
    int m = item - 1;
    switch (b.kind) {
        case CORE: s.stock[m]++; return true;
        case TURRET: {
            int gain = m == MFE ? 5 : m == MSTEEL ? 10 : 0;
            if (!gain || b.ammo + gain > 40) return false;
            b.ammo += gain;
            b.steel = m == MSTEEL;
            return true;
        }
        case SYNTH: case SPLITTER: {
            Rx& r = s.rx[b.rx];
            if (r.inN[ch] && (r.in[ch] != item || r.inN[ch] >= 4)) return false;
            r.in[ch] = item;
            r.inN[ch]++;
            return true;
        }
        case TERMINAL: {
            Bd* o = linkedTerminal(w, sn, b);
            if (!o || queueTotal(*o) >= 30) return false;
            o->queue[m]++;
            return true;
        }
        default: return false;
    }
}
inline bool outputConnected(const Sector& s, int k, int sub = 0) {
    Cand c[4];
    int j, js;
    bool sink;
    return candidates(s, k, sub, c) && target(s, c[0].x, c[0].y, c[0].d, j, js, sink);
}

// Moves every item at most one step. Lines advance together; full rings rotate.
inline void transport(World& w, int sn) {
    Sector& s = w.s[sn];
    for (int k = 0; k < NB; k++) {
        Bd& b = s.b[k];
        if (b.kind == UNLOADER && !b.item[0] && b.filter && s.stock[b.filter - 1] > 0) {
            int j = bdAt(s, b.x - DX[b.dir], b.y - DY[b.dir]);
            if (j >= 0 && s.b[j].kind == CORE && outputConnected(s, k)) {
                s.stock[b.filter - 1]--;
                b.item[0] = b.filter;
                b.from[0] = b.dir;
            }
        }
        if (b.kind == TERMINAL) {
            bool conn = outputConnected(s, k);
            for (int m = 0; m < NMAT; m++) {
                if (!conn) s.stock[m] += b.queue[m], b.queue[m] = 0;   // nothing attached: store it
                else if (b.queue[m] && !b.item[0]) b.queue[m]--, b.item[0] = m + 1, b.from[0] = b.dir;
            }
            Bd* o = linkedTerminal(w, sn, b);
            if (o && b.filter && s.stock[b.filter - 1] > 0 && queueTotal(*o) < 10) {
                s.stock[b.filter - 1]--;
                o->queue[b.filter - 1]++;
            }
        }
    }
    std::vector<int> slots;
    for (int k = 0; k < NB; k++)
        if (s.b[k].kind)
            for (int u = 0; u < 4; u++)
                if (s.b[k].item[u]) slots.push_back(k * 4 + u);
    if (w.pulses & 1) std::reverse(slots.begin(), slots.end());   // fair merging
    std::vector<char> done(NB * 4, 0);           // this slot's item already moved this pulse
    std::vector<int> head(NB * 4, -1);           // who is waiting for each occupied slot
    std::vector<std::pair<int, int>> waiting;    // {slot that waits, next in list}
    std::vector<int> work = slots;
    for (size_t q = 0; q < work.size(); q++) {   // each freed slot wakes only its own waiters
        int id = work[q];
        Bd& b = s.b[id / 4];
        if (!b.item[id % 4] || done[id]) continue;
        Cand c[4];
        int n = candidates(s, id / 4, id % 4, c);
        for (int i = 0; i < n; i++) {
            int j, sub;
            bool sink;
            if (!target(s, c[i].x, c[i].y, c[i].d, j, sub, sink)) continue;
            if (sink) {
                if (!sinkPush(w, sn, j, sub, b.item[id % 4])) continue;
                b.item[id % 4] = 0;
            } else {
                int tid = j * 4 + sub;
                Bd& t = s.b[j];
                if (t.item[sub]) {
                    if (!done[tid]) waiting.push_back({id, head[tid]}), head[tid] = (int)waiting.size() - 1;
                    continue;
                }
                t.item[sub] = b.item[id % 4];
                t.from[sub] = c[i].d;
                t.hop[sub] = c[i].hop;
                b.item[id % 4] = 0;
                done[tid] = 1;
            }
            if (b.kind == ROUTER) b.rr = (c[i].d + 1) & 3;
            if (b.kind == SORTER || b.kind == GATE) b.rr++;
            for (int e = head[id]; e >= 0; e = waiting[e].second) work.push_back(waiting[e].first);
            head[id] = -1;
            break;
        }
    }
    // Rings with no free tile: everyone in the ring steps forward at once.
    std::vector<int> mark(NB * 4, -1);
    for (size_t walk = 0; walk < slots.size(); walk++) {
        int cur = slots[walk];
        if (!s.b[cur / 4].item[cur % 4] || done[cur] || mark[cur] >= 0) continue;
        std::vector<int> path{cur};
        std::vector<Cand> step;
        mark[cur] = (int)walk;
        for (;;) {
            Cand c[4];
            int j, sub;
            bool sink;
            if (!candidates(s, cur / 4, cur % 4, c) || !target(s, c[0].x, c[0].y, c[0].d, j, sub, sink) || sink) break;
            int t = j * 4 + sub;
            if (!s.b[j].item[sub] || done[t]) break;
            step.push_back(c[0]);
            if (mark[t] < 0) {
                mark[t] = (int)walk;
                path.push_back(t);
                cur = t;
                continue;
            }
            if (mark[t] != (int)walk) break;      // already examined
            size_t first = std::find(path.begin(), path.end(), t) - path.begin(), len = path.size() - first;
            std::vector<uint8_t> val;
            for (size_t i = first; i < path.size(); i++) val.push_back(s.b[path[i] / 4].item[path[i] % 4]);
            for (size_t i = 0; i < len; i++) {
                int to = path[first + (i + 1) % len];
                s.b[to / 4].item[to % 4] = val[i];
                s.b[to / 4].from[to % 4] = step[first + i].d;
                s.b[to / 4].hop[to % 4] = step[first + i].hop;
                done[to] = 1;
            }
            break;
        }
    }
}

// The global heartbeat: reactors, drills and pipes all act on it.
inline void pulse(World& w) {
    w.pulses++;
    for (int sn = 0; sn < NSEC; sn++) {
        Sector& s = w.s[sn];
        for (Bd& b : s.b) {
            if (!b.kind) continue;
            std::memset(b.hop, 0, sizeof b.hop);
            float cx = (b.x + KIND[b.kind].size * .5f) * TILE, cy = (b.y + KIND[b.kind].size * .5f) * TILE;
            if (b.rx >= 0) {
                Rx& r = s.rx[b.rx];
                uint32_t before = r.made;
                rxStep(r, b.item);
                if (r.made > before) events.push_back({EV_MADE, sn, cx, cy, 0, 0});
            }
            if (b.kind == DRILL) {
                if (b.timer < 4) b.timer++;
                if (b.timer >= 4 && !b.item[0]) {
                    b.item[0] = b.filter;
                    b.from[0] = b.dir;
                    b.timer = 0;
                    events.push_back({EV_MINE, sn, cx, cy, 0, 0});
                }
            }
        }
        transport(w, sn);
    }
}

// ------------------------------------------------------------------ combat (continuous time)
inline bool walkable(const Sector& s, float x, float y) {
    if (x < 0 || y < 0 || x >= MW * TILE || y >= MH * TILE) return false;
    int k = bdAt(s, int(x) / TILE, int(y) / TILE);
    return k < 0 || isLogistic(s.b[k].kind);
}
inline void hurt(int sn, Enemy& e, float dmg) {
    if (e.hp <= 0) return;
    e.hp -= dmg;
    if (e.hp <= 0) events.push_back({EV_DEATH, sn, e.x, e.y, 0, 0});
}
// The player's gun: one round per shot, fired toward angle (radians).
inline bool shoot(World& w, float angle) {
    Sector& s = w.s[w.cur];
    if (w.ammo <= 0) { notice = "Out of ammo - press Q to reload (5 Fe)"; return false; }
    for (Bullet& b : s.bul)
        if (b.life <= 0) {
            float c = std::cos(angle), n = std::sin(angle);
            b = {s.px + c * 14, s.py + n * 14, c * 460, n * 460, .5f};
            w.ammo--;
            return true;
        }
    return false;
}
inline bool reload(World& w) {
    Sector& s = w.s[w.cur];
    if (w.ammo >= MAG) { notice = "Magazine is full"; return false; }
    if (s.stock[MFE] < 5) { notice = "Reloading needs 5 Fe in this sector"; return false; }
    s.stock[MFE] -= 5;
    w.ammo = MAG;
    return true;
}
inline void update(World& w, int sn, float dt) {
    Sector& s = w.s[sn];
    for (Bd& b : s.b) {
        if (b.kind != TURRET) continue;
        b.cd -= dt;
        b.flash -= dt;
        if (b.cd > 0 || !b.ammo) continue;
        float x = (b.x + 1) * TILE, y = (b.y + 1) * TILE, best = 7 * TILE;
        Enemy* t = nullptr;
        for (Enemy& e : s.e) {
            float d = std::hypot(e.x - x, e.y - y);
            if (e.hp > 0 && d < best) best = d, t = &e;
        }
        if (!t) continue;
        b.aim = std::atan2(t->y - y, t->x - x);
        b.cd = .6f;
        b.ammo--;
        b.flash = .1f;
        events.push_back({EV_SHOT, sn, x, y, t->x, t->y});
        hurt(sn, *t, b.steel ? 18 : 10);
    }
    for (Bullet& b : s.bul) {
        if (b.life <= 0) continue;
        b.life -= dt;
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        for (Enemy& e : s.e)
            if (e.hp > 0 && std::hypot(e.x - b.x, e.y - b.y) < 13) {
                events.push_back({EV_HIT, sn, b.x, b.y, 0, 0});
                hurt(sn, e, 14);
                b.life = 0;
                break;
            }
    }
    s.spawnCd -= dt;
    if (s.queued > 0 && s.spawnCd <= 0)
        for (Enemy& e : s.e)
            if (e.hp <= 0) {
                int d = std::rand() % 4;
                e.x = (d == 0 ? 0 : d == 1 ? MW - 1 : std::rand() % MW) * TILE + 16;
                e.y = (d == 2 ? 0 : d == 3 ? MH - 1 : std::rand() % MH) * TILE + 16;
                e.hp = 40;
                s.queued--;
                s.spawnCd = .8f;
                break;
            }
    for (Enemy& e : s.e) {
        if (e.hp <= 0) continue;
        float ax = 23.5f * TILE - e.x, ay = 15.5f * TILE - e.y, l = std::hypot(ax, ay) + .1f, v = 28 * dt;
        float nx = e.x + ax / l * v, ny = e.y + ay / l * v;
        int k = bdAt(s, int(nx + ax / l * 10) / TILE, int(ny + ay / l * 10) / TILE);
        if (k >= 0 && !isLogistic(s.b[k].kind) && s.b[k].kind != TERMINAL) {
            Bd& b = s.b[k];
            b.hp -= 7 * dt;
            if (b.hp > 0) continue;
            if (b.kind == CORE) {
                b.hp = KIND[CORE].hp;
                for (int& q : s.stock) q /= 2;
                for (Enemy& z : s.e) z.hp = 0;
                s.queued = 0;
                notice = std::string("Core breached in ") + SECNAME[sn] + ": half the stock lost";
                events.push_back({EV_BREACH, sn, e.x, e.y, 0, 0});
            } else {
                events.push_back({EV_BREAK, sn, (b.x + .5f) * TILE, (b.y + .5f) * TILE, 0, 0});
                demolish(s, k, false);
            }
        } else {
            e.x = nx;
            e.y = ny;
        }
    }
}

// ------------------------------------------------------------------ setup, links, saving
inline void newWorld(World& w, unsigned seed) {
    std::memset(&w, 0, sizeof w);
    std::srand(seed);
    struct Vein { int sec, x, y, mat; };
    const Vein veins[] = {
        {0, 12, 9, MFE}, {0, 31, 19, MFE}, {0, 31, 8, MCU}, {0, 11, 20, MCU}, {0, 22, 25, MICE}, {0, 38, 13, MICE},
        {1, 12, 9, MFE}, {1, 31, 19, MFE}, {1, 31, 8, MP}, {1, 11, 20, MP}, {1, 22, 25, MC}, {1, 38, 13, MC},
        {2, 12, 9, MFE}, {2, 31, 19, MFE}, {2, 31, 8, MC}, {2, 11, 20, MC}};
    for (const Vein& v : veins)
        for (int j = 0; j < 5; j++)
            for (int i = 0; i < 6; i++) {
                bool corner = (i == 0 || i == 5) && (j == 0 || j == 4);
                if (!corner) w.s[v.sec].ore[v.y + j][v.x + i] = v.mat + 1;
            }
    for (int n = 0; n < NSEC; n++) {
        Sector& s = w.s[n];
        s.stock[MFE] = n == 0 ? 200 : 100;
        s.px = 23.5f * TILE;
        s.py = 18.5f * TILE;
        place(s, CORE, 22, 14, 0, true);
    }
    w.ammo = MAG;
    notice.clear();
}
inline bool buildLink(World& w, int l) {
    if (w.link[l]) return false;
    Sector& a = w.s[w.cur];
    if (a.stock[MFE] < 40) { notice = "A rail link needs 40 Fe in this sector"; return false; }
    a.stock[MFE] -= 40;
    w.link[l] = 1;
    for (int e = 0; e < 2; e++) {
        Sector& s = w.s[LK[l][e]];
        int x = TPOS[l][e][0], y = TPOS[l][e][1];
        for (int j = y; j < y + 2; j++)
            for (int i = x; i < x + 2; i++)
                if (s.grid[j][i]) demolish(s, s.grid[j][i] - 1, true);
        int dir = x >= MW - 2 ? 2 : x == 0 ? 0 : y >= MH - 2 ? 3 : 1;   // ports face inward
        place(s, TERMINAL, x, y, dir, true);
        s.seen[y][x] = 1;
    }
    notice = "Rail terminals built at the edges of both sectors";
    return true;
}

constexpr uint32_t SAVE_VERSION = 2;
struct SaveHead { char magic[4]; uint32_t version, size; };
inline bool saveWorld(const World& w, const std::string& path) {
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    SaveHead h{{'G', 'V', 'X', 'E'}, SAVE_VERSION, (uint32_t)sizeof(World)};
    bool ok = std::fwrite(&h, sizeof h, 1, f) == 1 && std::fwrite(&w, sizeof w, 1, f) == 1;
    ok = std::fclose(f) == 0 && ok;
    return ok && std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline bool loadWorld(World& w, const std::string& path, std::string& why) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { why = "file not found"; return false; }
    SaveHead h{};
    static World tmp;
    bool ok = std::fread(&h, sizeof h, 1, f) == 1 && !std::memcmp(h.magic, "GVXE", 4) &&
              h.version == SAVE_VERSION && h.size == sizeof(World) && std::fread(&tmp, sizeof tmp, 1, f) == 1;
    std::fclose(f);
    if (!ok || tmp.cur < 0 || tmp.cur >= NSEC) { why = "damaged or from another version"; return false; }
    std::memcpy(&w, &tmp, sizeof w);
    return true;
}

}  // namespace gv
