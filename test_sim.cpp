// Headless tests of the game rules.  Run:  g++ -std=c++17 test_sim.cpp -o test_sim && ./test_sim
#include "sim.h"
using namespace gv;

static int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static World w;
static Sector& S() { return w.s[0]; }
static void fresh() {
    newWorld(w, 1);
    std::memset(S().ore, 0, sizeof S().ore);
    for (int& q : S().stock) q = 1000;
    S().px = S().py = 16;
    events.clear();
}
static int put(int kind, int x, int y, int dir = 0) { return place(S(), kind, x, y, dir); }
static uint8_t slot(int x, int y, int u = 0) { return S().b[bdAt(S(), x, y)].item[u]; }
static void give(int x, int y, int mat, int u = 0, int from = 0) {
    Bd& b = S().b[bdAt(S(), x, y)];
    b.item[u] = mat + 1;
    b.from[u] = from;
}
static void beat(int n = 1) { while (n--) pulse(w); }
static int itemsOnBoard() {
    int n = 0;
    for (const Bd& b : S().b)
        if (b.kind) for (int u = 0; u < 4; u++) n += b.item[u] != 0;
    return n;
}

// Lays a waldo route: {x, y, op}. Arrows are set toward the next waypoint.
struct WP { int x, y, op; };
static void route(Rx& r, int k, std::vector<WP> p) {
    for (size_t i = 0; i < p.size(); i++) {
        int c = p[i].y * RW + p[i].x;
        if (p[i].op) r.code[k][c] = p[i].op;
        const WP& n = p[(i + 1) % p.size()];
        int d = n.x > p[i].x ? 0 : n.y > p[i].y ? 1 : n.x < p[i].x ? 2 : 3;
        CHECK(n.x == p[i].x || n.y == p[i].y);
        r.arrow[k][c] = d + 1;
    }
}

static void testPipes() {
    fresh();
    for (int x = 2; x < 6; x++) put(PIPE, x, 2);
    give(2, 2, MFE);
    beat();
    CHECK(slot(3, 2) == MFE + 1 && !slot(2, 2) && !slot(4, 2));   // one tile per pulse
    give(2, 2, MCU);
    beat();
    CHECK(slot(4, 2) == MFE + 1 && slot(3, 2) == MCU + 1);
    beat(5);                                                       // dead end: jam, nothing lost
    CHECK(slot(5, 2) == MFE + 1 && slot(4, 2) == MCU + 1 && itemsOnBoard() == 2);

    // a full line advances together
    fresh();
    for (int x = 2; x < 7; x++) put(PIPE, x, 2);
    for (int x = 2; x < 6; x++) give(x, 2, MFE);
    beat();
    for (int x = 3; x < 7; x++) CHECK(slot(x, 2) == MFE + 1);
    CHECK(!slot(2, 2));

    // a full ring rotates
    fresh();
    put(PIPE, 2, 2, 0); put(PIPE, 3, 2, 1); put(PIPE, 3, 3, 2); put(PIPE, 2, 3, 3);
    give(2, 2, MFE); give(3, 2, MCU); give(3, 3, MP); give(2, 3, MC);
    beat();
    CHECK(slot(3, 2) == MFE + 1 && slot(3, 3) == MCU + 1 && slot(2, 3) == MP + 1 && slot(2, 2) == MC + 1);

    // a ring rotates even when another line is pushing into it
    fresh();
    put(PIPE, 2, 2, 0); put(PIPE, 3, 2, 1); put(PIPE, 3, 3, 2); put(PIPE, 2, 3, 3); put(PIPE, 2, 1, 1);
    give(2, 1, MHYD); give(2, 2, MFE); give(3, 2, MCU); give(3, 3, MP); give(2, 3, MC);
    beat();
    CHECK(slot(3, 2) == MFE + 1 && slot(2, 2) == MC + 1 && slot(2, 1) == MHYD + 1 && itemsOnBoard() == 5);

    // a long line advances together in one pulse, whatever the processing order
    fresh();
    for (int x = 1; x < 45; x++) put(PIPE, x, 2);
    for (int x = 1; x < 44; x++) give(x, 2, x % 2 ? MFE : MCU);
    beat();
    for (int x = 2; x < 45; x++) CHECK(slot(x, 2) == ((x - 1) % 2 ? MFE : MCU) + 1);
    beat(2);
    CHECK(itemsOnBoard() == 43);

    // head-on pipes do not exchange items
    fresh();
    put(PIPE, 2, 2, 0); put(PIPE, 3, 2, 2);
    give(2, 2, MFE);
    beat(3);
    CHECK(slot(2, 2) == MFE + 1 && !slot(3, 2));
}

static void testDrillAndCore() {
    fresh();
    for (int j = 14; j < 16; j++)
        for (int i = 16; i < 18; i++) S().ore[j][i] = MCU + 1;
    CHECK(put(DRILL, 16, 14, 0) >= 0);
    for (int x = 18; x < 22; x++) put(PIPE, x, 14);     // out port is the upper right cell
    put(PIPE, 18, 15);                                  // not an output: must stay empty
    int before = S().stock[MCU];
    bool side = false;
    for (int i = 0; i < 40; i++) beat(), side = side || slot(18, 15);
    CHECK(!side);
    CHECK(S().stock[MCU] == before);                    // row 14 meets no core port
    S().b[bdAt(S(), 21, 14)].dir = 1;
    put(PIPE, 21, 15, 0);                               // core west port is (22,15)
    beat(20);
    CHECK(S().stock[MCU] > before);
}

static void testLogistics() {
    fresh();                                             // router shares out
    put(PIPE, 2, 5); put(ROUTER, 3, 5); put(PIPE, 4, 5); put(PIPE, 3, 4, 3); put(PIPE, 3, 6, 1);
    for (int i = 0; i < 3; i++) { give(2, 5, MFE); beat(2); }
    CHECK(slot(4, 5) && slot(3, 4) && slot(3, 6) && itemsOnBoard() == 3);

    fresh();                                             // junction crosses
    put(PIPE, 2, 5, 0); put(JUNCTION, 3, 5); put(PIPE, 4, 5, 0); put(PIPE, 3, 4, 1); put(PIPE, 3, 6, 1);
    give(2, 5, MFE); give(3, 4, MCU);
    beat(2);
    CHECK(slot(4, 5) == MFE + 1 && slot(3, 6) == MCU + 1);

    fresh();                                             // sorter
    put(PIPE, 2, 5); int so = put(SORTER, 3, 5); put(PIPE, 4, 5); put(PIPE, 3, 4, 3); put(PIPE, 3, 6, 1);
    S().b[so].filter = MCU + 1;
    give(2, 5, MCU); beat(2);
    CHECK(slot(4, 5) == MCU + 1);
    give(2, 5, MFE); beat(2);
    CHECK(slot(3, 4) == MFE + 1 || slot(3, 6) == MFE + 1);

    fresh();                                             // overflow gate
    put(PIPE, 2, 5); put(GATE, 3, 5); put(PIPE, 4, 5); put(PIPE, 3, 4, 3);
    give(2, 5, MFE); beat(2);
    CHECK(slot(4, 5) == MFE + 1);
    give(2, 5, MCU); beat(2);
    CHECK(slot(3, 4) == MCU + 1);

    fresh();                                             // bridge jumps a 3-tile gap
    put(BRIDGE, 2, 8); put(PIPE, 4, 8, 1); put(BRIDGE, 6, 8); put(PIPE, 7, 8);
    give(2, 8, MFE); beat();
    CHECK(slot(6, 8) == MFE + 1 && !slot(4, 8));
    beat();
    CHECK(slot(7, 8) == MFE + 1);

    fresh();                                             // unloader
    int u = put(UNLOADER, 21, 14, 2);                    // faces west, back touches the core
    put(PIPE, 20, 14, 2);
    S().b[u].filter = MFE + 1;
    int before = S().stock[MFE];
    beat(3);
    CHECK(slot(20, 14) == MFE + 1 && S().stock[MFE] < before);
}

static void testSplitter() {
    fresh();
    int k = put(SPLITTER, 10, 10, 0);
    Rx& r = S().rx[S().b[k].rx];
    route(r, 0, {{0, 0, OP_START}, {1, 0, OP_INA}, {1, 1, OP_GRAB}, {4, 1, 0}, {4, 3, OP_UNBOND}, {3, 3, 0}, {3, 0, 0},
                 {7, 0, OP_DROP}, {8, 0, OP_OUTA}, {8, 2, 0}, {5, 2, 0}, {5, 3, OP_GRAB}, {7, 3, OP_DROP},
                 {8, 3, OP_OUTA}, {8, 4, 0}, {4, 4, OP_GRAB}, {4, 5, 0}, {7, 5, OP_DROP}, {8, 5, OP_OUTB},
                 {8, 7, 0}, {0, 7, 0}});
    for (int y = 11; y < 12; y++) put(PIPE, 9, 11);          // input port (10,11) west
    put(PIPE, 14, 10); put(PIPE, 15, 10);                    // psi
    put(PIPE, 14, 13); put(PIPE, 15, 13);                    // omega
    give(9, 11, MICE);
    beat();
    CHECK(r.inN[0] == 1);
    CHECK(rxStart(r));
    for (int i = 0; i < 80 && !r.error; i++) beat();
    CHECK(!r.error);
    CHECK(r.made == 3);
    CHECK(slot(15, 10) == MO + 1);
    CHECK(slot(14, 10) == MHYD + 1);
    CHECK(slot(14, 13) == MHYD + 1 || slot(15, 13) == MHYD + 1);
}

static void testSynth() {
    fresh();
    int k = put(SYNTH, 10, 10, 0);
    Rx& r = S().rx[S().b[k].rx];
    route(r, 0, {{0, 0, OP_START}, {1, 0, OP_INA}, {1, 1, OP_GRAB}, {4, 1, 0}, {4, 3, OP_DROP}, {4, 4, 0},
                 {1, 4, OP_INB}, {1, 5, OP_GRAB}, {5, 5, 0}, {5, 3, OP_BOND}, {7, 3, OP_DROP}, {8, 3, OP_OUTB},
                 {8, 7, 0}, {0, 7, 0}});
    put(PIPE, 9, 10); put(PIPE, 9, 13); put(PIPE, 14, 12);
    give(9, 10, MHYD); give(9, 13, MHYD);
    beat();
    CHECK(rxStart(r));
    for (int i = 0; i < 60 && !r.error; i++) beat();
    CHECK(!r.error && r.made == 1);
    CHECK(slot(14, 12) == MH2 + 1);
}

static void testReactorRules() {
    Rx r{};
    r.used = 1;
    // rotate clockwise: an east neighbour ends up south
    route(r, 0, {{1, 1, OP_START}, {3, 1, OP_GRAB}, {3, 3, OP_ROTCW}, {3, 5, OP_DROP}, {0, 5, 0}, {0, 1, 0}});
    r.code[0][1 * RW + 3] = OP_GRAB;
    CHECK(rxStart(r));
    r.at[0] = {EH, 3, 1, 3, 1, {1, 0, 0, 0}};
    r.at[1] = {EH, 4, 1, 4, 1, {0, 0, 1, 0}};
    r.na = 2;
    uint8_t out[2] = {};
    for (int i = 0; i < 5; i++) rxStep(r, out);
    CHECK(!r.error);
    int a = atomAt(r, 3, 4), b = atomAt(r, 3, 5);      // grabbed atom moved on, partner is below it
    CHECK(a >= 0 && b >= 0);
    if (a >= 0 && b >= 0) CHECK(r.at[a].bond[1] == 1 && r.at[b].bond[3] == 1);

    // collision stops the reactor
    Rx c{};
    c.used = 1;
    route(c, 0, {{1, 1, OP_START}, {2, 1, OP_GRAB}, {6, 1, 0}});
    CHECK(rxStart(c));
    c.at[0] = {EH, 2, 1, 2, 1, {}};
    c.at[1] = {EH, 4, 1, 4, 1, {}};
    c.na = 2;
    for (int i = 0; i < 5; i++) rxStep(c, out);
    CHECK(c.error == E_COLLIDE && !c.running);

    // every material is recognised, and only with the right bonds
    for (int m = 0; m < NMAT; m++) {
        Rx t{};
        rxSpawn(t, m, 0);
        std::vector<int> sig;
        for (int i = 0; i < t.na; i++) {
            sig.push_back(t.at[i].el * 16 + degree(t.at[i]));
            CHECK(degree(t.at[i]) <= ELEM[t.at[i].el].valence);
        }
        CHECK(identifySig(sig) == m);
    }
    // bonding respects valence: H cannot take a second bond
    Rx v{};
    v.at[0] = {EH, 4, 3, 4, 3, {}};
    v.at[1] = {EH, 5, 3, 5, 3, {}};
    v.na = 2;
    rxBond(v, 1); rxBond(v, 1);
    CHECK(v.at[0].bond[0] == 1);
    rxBond(v, -1); rxBond(v, -1);
    CHECK(v.at[0].bond[0] == 0 && v.at[1].bond[2] == 0);
}

static void testLinksCombatSave() {
    fresh();
    CHECK(buildLink(w, 2));                              // Norilsk <-> Kola
    CHECK(w.link[2] == 1);
    for (int& q : w.s[1].stock) q = 0;
    put(PIPE, 23, 29, 1);                                // terminal at (23,30) faces north
    int k = bdAt(S(), 23, 30);
    Port p[4];
    CHECK(ports(TERMINAL, 23, 30, S().b[k].dir, p) == 2 && p[0].side == 3 && p[1].side == 3);
    S().b[bdAt(S(), 23, 29)] = S().b[bdAt(S(), 23, 29)];
    int px = p[0].x, py = p[0].y - 1;
    if (bdAt(S(), px, py) < 0) put(PIPE, px, py, 1);
    give(px, py, MCU);
    beat(3);
    CHECK(w.s[1].stock[MCU] == 1);                       // nothing attached there: goes to storage

    fresh();                                             // turret needs ammo
    int t = put(TURRET, 10, 10);
    CHECK(S().b[t].ammo == 0);
    S().e[0] = {13.f * TILE, 11.f * TILE, 40};
    update(w, 0, .02f);
    CHECK(S().e[0].hp == 40);
    put(PIPE, 9, 11);
    give(9, 11, MFE);
    beat();
    CHECK(S().b[t].ammo == 5);
    update(w, 0, .02f);
    CHECK(S().e[0].hp < 40 && S().b[t].ammo == 4);

    fresh();                                             // gun needs ammo
    w.ammo = 1;
    CHECK(shoot(w, 0));
    CHECK(!shoot(w, 0));
    int fe = S().stock[MFE];
    CHECK(reload(w) && w.ammo == MAG && S().stock[MFE] == fe - 5);

    w.pulses = 77;
    CHECK(saveWorld(w, "t.sav"));
    static World q;
    std::string why;
    CHECK(loadWorld(q, "t.sav", why) && q.pulses == 77);
    FILE* f = std::fopen("t.sav", "wb");
    std::fputs("old save", f);
    std::fclose(f);
    CHECK(!loadWorld(q, "t.sav", why) && q.pulses == 77);
    std::remove("t.sav");
}

// Random building and random reactor programs: nothing may crash or go out of range.
static void testFuzz() {
    for (unsigned seed = 1; seed <= 40; seed++) {
        fresh();
        std::srand(seed);
        buildLink(w, 0);
        for (int i = 0; i < 600; i++) {
            int kind = 1 + std::rand() % (CORE - 2);
            if (kind == DRILL) S().ore[5][5] = MFE + 1;
            place(S(), kind, std::rand() % MW, std::rand() % MH, std::rand() % 4);
            for (int& q : S().stock) q = 1000;
        }
        for (Bd& b : S().b) {
            if (!b.kind) continue;
            b.filter = 1 + std::rand() % NMAT;
            if (b.rx >= 0) {
                Rx& r = S().rx[b.rx];
                for (int k = 0; k < 2; k++)
                    for (int c = 0; c < RCELLS; c++) {
                        r.code[k][c] = std::rand() % 3 ? 0 : std::rand() % NOP;
                        r.arrow[k][c] = std::rand() % 4 ? 0 : 1 + std::rand() % 4;
                    }
                rxStart(r);
            }
        }
        for (int i = 0; i < 400; i++) {
            for (Bd& b : S().b)
                if (b.kind && isLogistic(b.kind) && !b.item[0] && std::rand() % 6 == 0) b.item[0] = 1 + std::rand() % NMAT;
            for (Rx& r : S().rx)
                if (r.used) {
                    for (int z = 0; z < 2; z++)
                        if (!r.inN[z]) r.in[z] = 1 + std::rand() % NMAT, r.inN[z] = 1;
                    if (!r.running && std::rand() % 20 == 0) rxStart(r);
                }
            beat();
            if (i % 50 == 0) S().queued += 3;
            for (int f = 0; f < 10; f++) update(w, 0, .05f);
            for (const Rx& r : S().rx) {
                CHECK(r.na <= NAT);
                for (int a = 0; a < r.na; a++) {
                    const Atom& t = r.at[a];
                    if (!(t.x >= 0 && t.x < RW && t.y >= 0 && t.y < RH && degree(t) <= ELEM[t.el].valence)) CHECK(false);
                    for (int d = 0; d < 4; d++)
                        if (t.bond[d]) {
                            int n = atomAt(r, t.x + DX[d], t.y + DY[d]);
                            if (n < 0 || r.at[n].bond[opp(d)] != t.bond[d]) CHECK(false);
                        }
                }
            }
            events.clear();
        }
    }
}

int main() {
    testPipes();
    testDrillAndCore();
    testLogistics();
    testSplitter();
    testSynth();
    testReactorRules();
    testLinksCombatSave();
    testFuzz();
    std::printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
