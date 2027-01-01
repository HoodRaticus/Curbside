/* The game's own dealerships. The cars parked there can be bought: the script offers the one the player stands at, and
 * buys it like a new car from the phone (buy.h). The parked car itself is only looked at, never touched. At some dealers the cars are used
 * ones: cheaper and worn, see used_here() and used.h.
 *
 * HoodRaticus, 30 December 2026: use the real dealerships, starting with Marlin Motors. The game parks cars with sale stickers
 * there. Display cars have a lock of their own (0x14, seen at three dealers).
 * The ones parked outside have the lock of any parked car (7, traffic has 1). Those go by the sticker, a part of the car, since
 * customers, workers and a plumber park between them (HoodRaticus). Showroom cars need no sticker (HoodRaticus, at Sunrise). Positions of the first four come from Vice All You Can Buy (GPL-3.0-or-later),
 * the others from Google (GTADB), not checked.
 * The player's place is asked when they get out of a car (wrecks.h sees that), and every 10 seconds on foot, so that walking
 * there or loading a save there is noticed too (HoodRaticus allowed it). Within 150 m of a dealer: every 2 seconds. In a car: never. Included by plugin.c after rob.h.
 */
#include "model_keys.h"
#define HEADING_OF    0x91D0AAF83DCF226Aull /* radians */
#define ROOM_OF       0xA89B909E4BE89767ull /* GET_INTERIOR_FROM_ENTITY */
#define LOCK_OF       0xB0DB962C379802EBull
#define KIND_OF       0x492847A4521D779Dull /* GET_ENTITY_POPULATION_TYPE */
#define PEDS_NEAR     0x8173B594DC070A03ull
#define ROLE_OF       0xD2089D29DD0ED348ull
#define ROLE_AREA_OF  0x21C0E8FEBFE08354ull
#define DEALER_NEAR   80  /* meters from its middle: its cars. Marlin Motors' back row is 70 m away */
#define ON_FOOT_CHECK 10  /* seconds */
#define DEALER_LEFT   150 /* gone: the next visit counts as new */
#define WELCOME_AFTER 1.0 /* seconds on the grounds. HoodRaticus: within 3 to 5 seconds of stepping onto the lot */
#define WELCOME_AGAIN 60  /* seconds, for the same dealer: the four in the row share borders */
#define LOOK_FIRST    3.0 /* seconds, for the cars to appear */
#define LOOK_AGAIN    20.0
#define LOOK_SECOND   8.0 /* after a load only a few cars are there at the first look (6 of 56) */
#define LOOKS         6   /* in one visit */
#define MOST_STOCK    256 /* Karin had 115, with the traffic around it */
#define MOST_LINES    72  /* car lines in one look */
#define MOST_STAFF    12
#define BESIDE        1.6f /* meters from the player to the side of a car */
#define DISPLAY_LOCK  0x14
#define PARKED_LOCK   7
#define ROCK_LOCK     3    /* the Baller on the rock in front of Gallivanter, which has a sticker */
#define NO_LOCK_YET   0    /* right after a save is loaded, all of them, for a while (30 December 2026) */
#define JUDGE_AGAIN   5    /* seconds, while the player stays at a car that did not look for sale */
#define STICKER       0x197f4ed5u /* a part all cars Marlin Motors sells have, Ubermacht's parked ones too, and no other car (30 December 2026) */
#define MOST_SHOWN    12  /* cars whose parts are written down */

static const struct { const char *name; float at[2]; int reach; } DEALERS[] = { /* reach: meters, if not DEALER_NEAR */
    {"Marlin Motors", {-1646.2f, -1745.4f}, 0},
    {"Sunrise Premium Autos", {-1638.5f, -1787.7f}, 0},
    {"Southside Ubermacht", {-1625.1f, -1876.8f}, 0},
    /* HoodRaticus showed it. Not its true middle, but the border with Ubermacht has to run between their rows of cars (y -1900 and -1910). */
    {"Sell With A Click", {-1625.1f, -1933.2f}, 0},
    {"Status Auto Imports", {-574.3f, 1455.3f}, 0},
    {"Gallivanter", {-1590, -2325}, 0},
    {"Southside Vapid", {-1960, -2335}, 0},
    {"Fontana Motorsports", {-6320, 276}, 0},
    {"Vice City Karin", {-1573, -2141}, 95}, /* the name on its sign */
    {"Coil", {-170, 2132}, 40}, /* a small lot on a corner */
    {"Leonida Auto World", {-2600, 835}, 130}, /* used cars. Gate in the west (-2669, 826), door at (-2642, 826), lot to the east */
};

static const signed char OPEN[COUNT(DEALERS)] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}; /* where cars can be bought */
enum { MARLIN = 0, CLICK = 3, STATUS = 4, LEONIDA = 10 };
/* Shut while this story mission is being played, and only then (HoodRaticus). */
static const struct { int dealer; uint32_t step; } SHUT[] = {
    {STATUS, 0x5B2FAC83u},  /* Company Cars */
    {LEONIDA, 0x1EC7958Du}, /* Delivery Day, starts at its front door */
};

/* The grounds, checked with every car seen there: src/recorder/dealer_outline.py. A dealer without them goes by distance
 * until somebody maps it. The first four lie in a row and share one outline: along the sidewalk of El Joven Blvd (y goes
 * north), then around the back. */
static const float IN_THE_ROW[][2] = {
    {-1668, -1712}, {-1668.5f, -1742}, {-1665.5f, -1760}, {-1662, -1778}, {-1656.5f, -1796}, {-1650, -1830}, {-1643.5f, -1860},
    {-1638.5f, -1900}, {-1635.5f, -1937}, {-1562, -1937}, {-1562, -1850}, {-1580, -1790}, {-1580, -1684}, {-1626, -1684},
};

static const float GALLIVANTER[][2] = {
    {-1616, -2250}, {-1556, -2250}, {-1556, -2282}, {-1563, -2325}, {-1571, -2355}, {-1583, -2400}, {-1615.5f, -2400}, {-1614.5f, -2315},
};
static const float VAPID[][2] = {
    {-1937, -2306}, {-1943, -2296.5f}, {-1990, -2296.5f}, {-1990, -2368.5f}, {-1937, -2368.5f},
};
/* Fontana: its road curves around the lot from the west to the north. */
static const float FONTANA[][2] = {
    {-6359.5f, 262}, {-6358.5f, 275}, {-6352.5f, 302}, {-6347.5f, 319}, {-6341.5f, 328}, {-6334, 332.5f}, {-6320, 332.5f},
    {-6307, 330.5f}, {-6296, 312}, {-6296, 215}, {-6350, 215}, {-6357, 240},
};
/* Karin: hedge in the north, El Joven Blvd in the west, a street in the south, the strip under the raised highway in the east. */
static const float KARIN[][2] = {
    {-1617, -2069.5f}, {-1541, -2069.5f}, {-1536, -2100}, {-1529.5f, -2130}, {-1529.5f, -2206}, {-1560, -2213.5f}, {-1616, -2213.5f},
};
static const float COIL[][2] = {{-183, 2123}, {-183, 2139}, {-163, 2141.5f}, {-156.5f, 2136}, {-156.5f, 2123}};
/* Status Auto Imports, with its showroom. Cars are parked along the curb of the streets around it. */
static const float STATUS_LOT[][2] = {{-633.6f, 1447.4f}, {-556.2f, 1512.3f}, {-514.7f, 1462.9f}, {-592.1f, 1398.0f}};
/* Leonida: a road that bends around it from the south-west to the highway in the north, the arch, the ramp of a bridge in the
 * south, a canal in the south-east. The canal side is a guess (30 December 2026). The arch is at (-2676, 815). Where the welcome
 * comes: LEONIDA_HELLO. */
static const float LEONIDA_LOT[][2] = {
    {-2703, 862}, {-2703.5f, 853}, {-2702, 846}, {-2699, 838}, {-2694, 827}, {-2685, 823.5f}, {-2673, 825.5f},
    {-2661, 806}, {-2667, 797}, {-2658, 785}, {-2620, 768}, {-2545, 795}, {-2500, 870}, {-2500, 885}, {-2560, 892},
    {-2605, 891.5f}, {-2633, 886.5f}, {-2655, 881}, {-2672, 878.5f}, {-2690, 876}, {-2697, 870},
};
static const struct { int first, last, corners; float top; const float (*line)[2]; } GROUNDS[] = {
    {0, 3, COUNT(IN_THE_ROW), 40, IN_THE_ROW},
    {5, 5, COUNT(GALLIVANTER), 8.5f, GALLIVANTER}, /* top: the raised highway next to it is higher (z 10 to 15), the lot is at 4 to 5 */
    {6, 6, COUNT(VAPID), 40, VAPID},
    {7, 7, COUNT(FONTANA), 40, FONTANA},
    {STATUS, STATUS, COUNT(STATUS_LOT), 40, STATUS_LOT},
    {9, 9, COUNT(COIL), 40, COIL},
    {LEONIDA, LEONIDA, COUNT(LEONIDA_LOT), 6.5f, LEONIDA_LOT}, /* top: the bridge and the highway are at z 7 and up */
    {8, 8, COUNT(KARIN), 9, KARIN}, /* top: the highway above it is at z 10 to 15, the lot at 3.6 to 5 */
};

typedef struct { Body body; float at[4], turn; int again, sale, written; } Stock;

/* Cars a dealer shows outside without a sticker, which the game calls ordinary parked cars. Only this model on this spot:
 * the others without a sticker are customers' (HoodRaticus). */
static const struct { uint32_t id; float at[2]; } SHOWN_OUTSIDE[] = {
    {0xaf9d338fu, {-1607.5f, -1891.7f}}, /* the Rebla GTS alone by Southside Ubermacht's entrance */
    {0xe7f24dfcu, {-6313.8f, 306.8f}},   /* the Coquette D10 and the Furia side by side in front of Fontana (HoodRaticus) */
    {0x7a068821u, {-6310.2f, 305.9f}},
    {0xea61b00bu, {-6322.8f, 254.3f}},   /* the Zorrusso by itself there, on both visits (HoodRaticus) */
    {0x2c9fe006u, {-580.1f, 1445.4f}},   /* Status: the five in front of the building, by the doors (HoodRaticus) */
    {0x2c9fe006u, {-577.6f, 1443.7f}},
    {0xeef17f72u, {-575.4f, 1441.2f}},
    {0xf578f9d4u, {-598.3f, 1464.9f}},
    {0xf578f9d4u, {-596.4f, 1462.0f}},
};
/* Never for sale, whatever the game says. HoodRaticus looked at them. */
static const struct { uint32_t id; float at[2]; } KEPT[] = {
    {0x82b26445u, {-6330.5f, 328.4f}},   /* Fontana's own Animus in its colors, on the lawn at the corner */
};
/* A car for sale, but a used one, at a dealer that sells new ones. */
static const struct { uint32_t id; float at[2]; } SOLD_USED[] = {
    {0x35aa3a7cu, {-6301.9f, 219.8f}},   /* Fontana: an old, rusty Coquette '64 with the lock of a display car (HoodRaticus) */
};
/* Leonida welcomes at the spot between its arch and the front door (HoodRaticus stood on it, 31 December 2026, second choice), or once the
 * player is past it. Its row of cars in the west lies before that spot: cars are sold there without the welcome. */
#define LEONIDA_DOORSTEP 6 /* meters around the spot */
static const float LEONIDA_HELLO[2] = {-2661.9f, 816.5f};
static double welcomed[COUNT(DEALERS)]; /* seconds until that dealer may welcome the player again */
static int visit_over; /* set when another save was loaded (store.h) */
static Stock stock[MOST_STOCK];
static int stock_n;
static struct {
    int drove, on, said;              /* said: the player was told about the car */
    double wait, time, judged, here;  /* judged: how long ago the car was looked at; here: seconds on the grounds, up to the welcome */
    int at, looks, staff_due, staff_n, shown_n;
    uint64_t beside, told;            /* cars, by their address */
    uint64_t staff[MOST_STAFF * 2], shown[MOST_SHOWN];
} visit = {0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, {0}, {0}};

static void send_dealer(const char *state, const char *name, const Price *car, int number, int sale, const Used *used, int day, int slot); /* store.h */

static void add_tenths(Line *l, float v)
{
    if (!(v > -30000 && v < 30000)) { add(l, "?"); return; }
    if (v < 0) { add(l, "-"); v = -v; }
    int n = (int)(v * 10 + 0.5f);
    add_number(l, n / 10);
    add(l, ".");
    add_number(l, n % 10);
}

static uint32_t id_of_model(uint64_t key)
{
    for (size_t i = 0; i < COUNT(MODEL_KEYS); i++) if (MODEL_KEYS[i].key == key) return MODEL_KEYS[i].id;
    return 0;
}

static const Price *price_of_model(uint64_t key)
{
    uint32_t id = id_of_model(key);
    for (size_t i = 0; id && i < COUNT(PRICES); i++) if (PRICES[i].id == id) return &PRICES[i];
    return 0;
}

/* The closest dealer within `far` meters (DEALER_NEAR: within its reach), or -1. Height is not known for all, so it does not count. */
static int dealer_at(const float at[4], float far)
{
    int best = -1;
    float least = 1e12f;
    for (int i = 0; i < (int)COUNT(DEALERS); i++) {
        float d = flat2(DEALERS[i].at, at);
        float most = far == DEALER_NEAR && DEALERS[i].reach ? DEALERS[i].reach : far;
        if (d < least && d < most * most) { least = d; best = i; }
    }
    return best;
}

/* The dealer whose grounds the player is on, or -1. Not from across the street (HoodRaticus). */
static int on_grounds(const float at[4])
{
    int i = dealer_at(at, DEALER_NEAR), inside = 0;
    size_t g = 0;
    while (g < COUNT(GROUNDS) && (i < GROUNDS[g].first || i > GROUNDS[g].last)) g++;
    if (i < 0 || g == COUNT(GROUNDS)) return i;
    for (int k = 0, last = GROUNDS[g].corners - 1; k < GROUNDS[g].corners; last = k++) {
        const float *a = GROUNDS[g].line[last], *b = GROUNDS[g].line[k];
        if ((a[1] > at[1]) != (b[1] > at[1]) && at[0] < (b[0] - a[0]) * (at[1] - a[1]) / (b[1] - a[1]) + a[0]) inside = !inside;
    }
    return inside && at[2] < GROUNDS[g].top ? i : -1;
}

/* A number about somebody or something. If the game won't say: 0, and that spoils nothing else. */
static uint32_t about_it(uint64_t native, const uint64_t who[2])
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = who[0];
    c.args[1] = who[1];
    uint32_t v = look_up(native, &c) ? (uint32_t)c.returns[0] : 0;
    failed = 0;
    return v;
}

/* In Randy's building at Leonida Auto World. Those are cars the player brought him, never for sale (HoodRaticus), not even one with
 * a sticker. The game gives a room only once the building is loaded, so the main hall goes by its place too. */
static int with_randy(const Stock *s)
{
    if (visit.at != LEONIDA) return 0;
    float x = s->at[0] + 2642, y = s->at[1] - 826; /* from the door */
    float in = x * 0.816f + y * 0.578f, along = x * 0.578f - y * 0.816f;
    return (in > -3 && in < 26 && along > -40 && along < 40) || about_it(ROOM_OF, s->body.handle);
}

/* Is this one sold as a used car? HoodRaticus: all at Sell With A Click and Leonida, and Marlin's back row, not its whole back lot. */
static int used_here(const Stock *s, const Price *p)
{
    if (visit.at == CLICK || visit.at == LEONIDA) return 1;
    if (visit.at == MARLIN && s->at[0] > -1596 && s->at[1] > -1730 && s->at[1] < -1699) return 1;
    for (size_t i = 0; i < COUNT(SOLD_USED); i++)
        if (p->id == SOLD_USED[i].id && flat2(SOLD_USED[i].at, s->at) < 4) return 1;
    return 0;
}

/* Its slot: see LOT_SLOT. Cars stand still, so a spot of 1 meter is steady enough. */
static int lot_slot(const Stock *s, const Price *p)
{
    uint32_t h = (uint32_t)(int32_t)(s->at[0] + 20000) * 7919u + (uint32_t)(int32_t)(s->at[1] + 20000) * 104729u;
    return (int)(p - PRICES + 1) * LOT_SLOT + (int)((h ^ h >> 13) % LOT_SLOT);
}

/* Is it a car this dealer sells? MAYBE: only if it has a sticker, which is looked at once the player stands there. */
enum { NOT_SOLD, SOLD, MAYBE };
static int for_sale(const Stock *s, uint32_t lock)
{
    uint32_t tie[6] = {0};
    if (tie_of(s->body.entity, tie) && tie[0]) return NOT_SOLD; /* somebody's own */
    if (with_randy(s)) return NOT_SOLD;
    const Price *p = price_of_model(s->body.model);
    for (size_t i = 0; p && i < COUNT(KEPT); i++)
        if (p->id == KEPT[i].id && flat2(KEPT[i].at, s->at) < 4) return NOT_SOLD;
    if (lock == DISPLAY_LOCK) return SOLD;
    if (lock == ROCK_LOCK && about_it(ROOM_OF, s->body.handle)) return SOLD; /* on a stand in the showroom: Status has four */
    if (lock != PARKED_LOCK && lock != ROCK_LOCK && lock != NO_LOCK_YET) return NOT_SOLD;
    for (size_t i = 0; p && i < COUNT(SHOWN_OUTSIDE); i++)
        if (p->id == SHOWN_OUTSIDE[i].id && flat2(SHOWN_OUTSIDE[i].at, s->at) < 4) return SOLD;
    return MAYBE;
}

static void stock_line(const Stock *s, uint64_t model)
{
    uint32_t tie[6] = {0};
    const Price *p = price_of_model(model);
    if (!tie_of(s->body.entity, tie)) for (int k = 0; k < 6; k++) tie[k] = 0;
    Line l = {{0}, 0};
    add(&l, "DEALER car ");
    if (p) { add(&l, p->name); add(&l, " $"); add_number(&l, p->price); }
    else { add(&l, "model "); add_hex(&l, half(model, 1)); add_hex(&l, half(model, 0)); }
    add(&l, " at ");
    for (int k = 0; k < 3; k++) { if (k) add(&l, " "); add_tenths(&l, s->at[k]); }
    add(&l, " turn ");
    add_number(&l, s->turn >= 0 && s->turn < 7 ? (int)(s->turn * 57.29578f) : 0);
    add(&l, " room ");
    add_hex(&l, about_it(ROOM_OF, s->body.handle));
    add(&l, " lock ");
    add_hex(&l, about_it(LOCK_OF, s->body.handle));
    add(&l, " kind ");
    add_hex(&l, about_it(KIND_OF, s->body.handle));
    add(&l, ask(IS_MISSION, &s->body) ? " mission" : "");
    add(&l, s->sale == SOLD ? " for sale" : "");
    failed = 0;
    add(&l, " owner ");
    add_hex(&l, tie[0]);
    add(&l, " item ");
    add_hex(&l, tie[5]);
    add_hex(&l, tie[4]);
    say(VISE_LOG_INFO, l.text);
}

/* Every car of this dealer without a driver. A few at a time: 200 cars in one frame were 1000 game calls at once. Until
 * it is through, the list from the look before stays in use. */
#define CARS_A_FRAME 10
static Stock next_stock[MOST_STOCK];
static struct { int on, quiet, n, again, lines, driven, known; uint32_t i; } sweep;

static void look_at_stock(int quiet)
{
    __builtin_memset(&sweep, 0, sizeof sweep);
    sweep.on = 1;
    sweep.quiet = quiet;
}

static void no_stock(void) { stock_n = sweep.on = 0; }

static void sweep_some(void)
{
    Pool pool;
    int room = CARS_A_FRAME;
    if (!open_pool(&pool)) { sweep.on = 0; say(VISE_LOG_ERROR, "DEALER could not read the cars around"); return; }
    for (; sweep.i < pool.room && sweep.n < MOST_STOCK; sweep.i++) {
        uint64_t entity = pool_entity(&pool, sweep.i);
        Stock *s = &next_stock[sweep.n];
        if (!entity || !body_of(entity, &s->body)) continue;
        if (!room--) return; /* this one first, next frame */
        int placed = place_of(s->body.handle, s->at);
        failed = 0;
        if (!placed || dealer_at(s->at, DEALER_NEAR) != visit.at) continue;
        if (occupied(&s->body)) { sweep.driven++; failed = 0; continue; }
        s->again = s->written = 0;
        for (int k = 0; k < stock_n && !s->again; k++)
            if (stock[k].body.model == s->body.model && meters_between(stock[k].at, s->at) == 0) {
                s->again = 1;
                s->turn = stock[k].turn;
                s->sale = stock[k].sale;
                s->written = stock[k].written;
            }
        if (!s->again) {
            union { uint32_t u; float f; } turn = {about_it(HEADING_OF, s->body.handle)};
            s->turn = turn.f;
            s->sale = for_sale(s, about_it(LOCK_OF, s->body.handle));
            failed = 0;
        }
        sweep.again += s->again;
        sweep.known += price_of_model(s->body.model) != 0;
        if (DETAIL && !sweep.quiet && !s->written && sweep.lines < MOST_LINES) { sweep.lines++; s->written = 1; stock_line(s, s->body.model); } /* the rest at the next look */
        sweep.n++;
    }
    /* Through. The car the player stands at may have been judged meanwhile. */
    int had = stock_n;
    for (int k = 0; k < stock_n; k++)
        for (int i = 0; stock[k].body.entity == visit.told && i < sweep.n; i++)
            if (next_stock[i].body.entity == visit.told) next_stock[i].sale = stock[k].sale;
    for (int i = 0; i < sweep.n; i++) stock[i] = next_stock[i];
    stock_n = sweep.n;
    sweep.on = 0;
    if (sweep.quiet) return;
    Line l = {{0}, 0};
    add(&l, "DEALER ");
    add(&l, DEALERS[visit.at].name);
    add(&l, ", look ");
    add_number(&l, visit.looks);
    add(&l, ": cars ");
    add_number(&l, stock_n);
    add(&l, ", in our store ");
    add_number(&l, sweep.known);
    add(&l, ", same as at the last look ");
    add_number(&l, sweep.again);
    add(&l, " of ");
    add_number(&l, had);
    add(&l, ", with people in them ");
    add_number(&l, sweep.driven);
    say(VISE_LOG_INFO, l.text);
}

/* The people around the player who are indoors or belong to a business. The game makes a list, good only right now. */
static void look_at_staff(const uint64_t me[2])
{
    struct { uint32_t head[2], n, room, size, more[5]; } list;
    static uint64_t who[64];
    _Alignas(16) uint64_t out[2] = {0, 0};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 4;
    c.args[0] = me[0];
    c.args[1] = me[1];
    c.args[2] = address(out);
    c.args[3] = 0xffffffffu;
    int worked = look_up(PEDS_NEAR, &c);
    failed = 0;
    if (!worked || !out[0] || !safe_read(out[0], &list, sizeof list) || list.size != 16 || !list.n || list.n > 32) return;
    if (!safe_read(out[0] + 0x28, who, list.n * 16ull)) return;
    for (uint32_t i = 0; i < list.n && visit.staff_n < MOST_STAFF; i++) {
        const uint64_t *one = &who[i * 2];
        float at[4];
        int seen = 0;
        for (int k = 0; k < visit.staff_n; k++) seen |= visit.staff[k * 2] == one[0] && visit.staff[k * 2 + 1] == one[1];
        if (seen || !place_of(one, at) || dealer_at(at, DEALER_NEAR) != visit.at) { failed = 0; continue; }
        uint32_t room = about_it(ROOM_OF, one), area = about_it(ROLE_AREA_OF, one);
        if (!room && !area) continue;
        visit.staff[visit.staff_n * 2] = one[0];
        visit.staff[visit.staff_n++ * 2 + 1] = one[1];
        Line l = {{0}, 0};
        add(&l, "DEALER person at ");
        for (int k = 0; k < 3; k++) { if (k) add(&l, " "); add_tenths(&l, at[k]); }
        add(&l, " room ");
        add_hex(&l, room);
        add(&l, " business ");
        add_hex(&l, area);
        add(&l, " role ");
        add_hex(&l, about_it(ROLE_OF, one));
        say(VISE_LOG_INFO, l.text);
    }
}

/* Reads the parts of a car the player stands at: does it have a sale sticker? -1: could not be read. Written down once for each car. */
static int stickered(const Stock *s)
{
    static uint32_t parts[MOST_PARTS];
    int n = car_list(PARTS_ON, &s->body, parts), yes = failed || !n ? -1 : has_part(parts, n, STICKER);
    failed = 0;
    if (!DETAIL || visit.shown_n == MOST_SHOWN) return yes;
    for (int i = 0; i < visit.shown_n; i++) if (visit.shown[i] == s->body.entity) return yes;
    visit.shown[visit.shown_n++] = s->body.entity;
    log_parts(parts, n);
    failed = 0;
    return yes;
}

static float part_of(float v, float most) { v = v < 0 ? -v : v; return v > most ? v - most : 0; }

/* How well the player stands at a car: meters to its side, more if they look away from it. Cars are about 4.6 by 2 m.
 * Headings go against the clock from north. The middle of a car won't do: between two cars it names the wrong one. */
static float beside_score(const Stock *s, const float me[4], float face)
{
    float x = me[0] - s->at[0], y = me[1] - s->at[1], up = s->at[2] - me[2], away = flat2(s->at, me);
    if (!(away < 36) || up > 2.5f || up < -2.5f) return 99;
    float fx = -sine(s->turn), fy = sine(s->turn + 1.5707963f);
    float ahead = part_of(x * fx + y * fy, 2.3f), aside = part_of(x * fy - y * fx, 1.0f), far = ahead * ahead + aside * aside;
    if (far > BESIDE * BESIDE) return 99;
    float look = -(x * -sine(face) + y * sine(face + 1.5707963f)) / root(away > 1 ? away : 1); /* 1: right at it */
    return (far > 1 ? root(far) : far) - look;
}

static void leave_car(void)
{
    if (visit.said) send_dealer("none", DEALERS[visit.at].name, 0, 0, 0, 0, 0, 0);
    visit.said = 0;
    visit.told = visit.beside = 0;
}

/* Told after two looks in a row, so not while walking past. A car that does not look for sale is judged again now and
 * then: right after a load its lock and parts are not there yet, and then nothing was for sale until the player left (HoodRaticus). */
static void look_beside(const uint64_t ped[2], const float me[4], double since)
{
    union { uint32_t u; float f; } face = {about_it(HEADING_OF, ped)};
    int best = -1;
    float least = 50;
    for (int i = 0; i < stock_n; i++) {
        float v = beside_score(&stock[i], me, face.f);
        if (v < 50 && stock[i].body.entity == visit.told) v -= 0.5f; /* no jumping back and forth */
        if (v < least) { least = v; best = i; }
    }
    if (best >= 0) {
        int there = same_body(&stock[best].body);
        failed = 0;
        if (!there) { stock[best] = stock[--stock_n]; leave_car(); return; }
    }
    uint64_t now = best >= 0 ? stock[best].body.entity : 0, before = visit.beside;
    if (visit.told && now != visit.told) leave_car();
    visit.beside = now;
    if (!now || now != before) return;
    int again = now == visit.told;
    visit.judged += since;
    if (again && (visit.said || visit.judged < JUDGE_AGAIN)) return;
    visit.judged = 0;
    visit.told = now;
    Stock *s = &stock[best];
    if (s->sale != SOLD) s->sale = for_sale(s, about_it(LOCK_OF, s->body.handle));
    failed = 0;
    int sticker = stickered(s);
    if (s->sale == MAYBE && sticker < 0) return;
    if (s->sale == MAYBE) s->sale = sticker ? SOLD : NOT_SOLD;
    const Price *p = price_of_model(s->body.model);
    int ours = p && s->sale && OPEN[visit.at], can = ours && can_supply(p->id);
    int worn = can && used_here(s, p), day = worn ? today() : 0, slot = worn ? lot_slot(s, p) : 0;
    if (failed) can = worn = 0;
    failed = 0;
    if (again && !s->sale) return; /* still not */
    Used u;
    if (worn) u = used_car(day, slot);
    Line l = {{0}, 0};
    add(&l, "DEALER you are next to ");
    add(&l, p ? p->name : "a car we don't sell");
    add(&l, worn ? ", offered used" : can ? ", offered" : ours ? ", but the game can't supply it" : s->sale ? ", a sale car" : ", not a sale car");
    say(VISE_LOG_INFO, l.text);
    if (!s->sale) return; /* the player's own, a customer's, one in the street (HoodRaticus): no word about it */
    visit.said = 1;
    my_trade = can ? near_trade(&my_old) : 0;
    send_dealer("car", DEALERS[visit.at].name, p, 0, can, worn ? &u : 0, day, slot);
}

/* Is the mission this dealer is shut for being played right now? HoodRaticus: only then, not before or after it, and never by the name of the save.
 * The game says whether any mission runs; the story's list of steps says which. A step can be on the list because the
 * mission is on offer, so both must be true. No list during a mission: shut, to be safe. If the game won't say: as before. */
#define MISSION_RUNS 0x5649534553544F02ull
#define STEPS        0x5649534553544F06ull
#define STEP_AT      0x5649534553544F07ull
static int shut_now(int dealer)
{
    static int all_before[COUNT(SHUT)]; /* 0: not asked yet, else 1 + what it was */
    size_t which = 0;
    while (which < COUNT(SHUT) && SHUT[which].dealer != dealer) which++;
    if (which == COUNT(SHUT)) return 0;
    int before = all_before[which] - 1;
    vise_native_ctx_v1 c = {0};
    int was_failed = failed, runs = 0, shut = 0;
    uint32_t n = 0;
    failed = 1; /* quiet: this is asked every second there */
    int told = look_up(MISSION_RUNS, &c);
    if (told) runs = (c.returns[0] & 0xff) != 0;
    Line l = {{0}, 0};
    add(&l, runs ? "DEALER a mission is running, story steps:" : "DEALER no mission is running");
    if (runs) {
        vise_native_ctx_v1 count = {0};
        if (look_up(STEPS, &count)) n = (uint32_t)count.returns[0];
        if (n > 64) n = 64;
        shut = !n;
        for (uint32_t i = 0; i < n; i++) {
            vise_native_ctx_v1 one = {0};
            one.arg_count = 1;
            one.args[0] = i;
            uint32_t step_id = look_up(STEP_AT, &one) ? (uint32_t)one.returns[0] : 0;
            shut |= step_id == SHUT[which].step;
            if (i < 16) { add(&l, " "); add_hex(&l, step_id); }
        }
        add(&l, ", ");
        add(&l, DEALERS[dealer].name);
        add(&l, shut ? " is shut" : " stays open");
    }
    failed = was_failed;
    if (!told) return before > 0 && (before & 1);
    if (before != runs * 2 + shut) say(VISE_LOG_INFO, l.text);
    all_before[which] = 1 + runs * 2 + shut;
    return shut;
}

static void dealers_tick(double dt)
{
    vise_native_ctx_v1 c = {0};
    float me[4];
    if (__atomic_exchange_n(&visit_over, 0, __ATOMIC_ACQ_REL)) { /* or no welcome after loading a save made here (HoodRaticus) */
        leave_car();
        visit.at = -1;
        visit.on = visit.drove = visit.looks = 0;
        no_stock();
        visit.wait = 0;
        for (size_t i = 0; i < COUNT(DEALERS); i++) welcomed[i] = 0;
    }
    if (visit.drove && !in_vehicle && !visit.on) { visit.on = 1; visit.wait = 2; }
    visit.drove = in_vehicle;
    if (!visit.on && in_vehicle) { visit.wait = 0; return; }
    if (sweep.on && visit.at >= 0 && step == IDLE && !rob.on) {
        int was_failed = failed;
        failed = 0;
        sweep_some();
        failed = was_failed;
    }
    visit.wait += dt;
    if (!visit.on && visit.wait < ON_FOOT_CHECK) return;
    if (visit.wait < 1) return;
    double since = visit.wait;
    visit.wait = 0;
    if (step != IDLE || rob.on) return;
    int before_us = failed;
    failed = 0;
    int here = look_up(PLAYER_PED_ID, &c) && (c.returns[0] || c.returns[1]) && place_of(c.returns, me);
    failed = before_us;
    if (!here) { leave_car(); return; }
    visit.on = dealer_at(me, DEALER_LEFT) >= 0;
    for (size_t i = 0; i < COUNT(DEALERS); i++) welcomed[i] = visit.on && welcomed[i] > since ? welcomed[i] - since : 0;
    int now = on_grounds(me);
    /* Just off the grounds: the visit goes on, so no new welcome after a step onto the sidewalk. */
    if (now < 0 && visit.at >= 0 && flat2(DEALERS[visit.at].at, me) < (float)DEALER_LEFT * DEALER_LEFT) now = visit.at;
    if (now >= 0 && shut_now(now)) now = -1; /* as if nobody was there */
    if (now != visit.at) {
        leave_car();
        visit.at = now;
        visit.time = visit.here = 0;
        visit.looks = visit.staff_n = visit.staff_due = visit.shown_n = 0;
        no_stock();
        return;
    }
    if (now < 0) return;
    visit.time += since;
    int hello = now != LEONIDA || me[0] > LEONIDA_HELLO[0] || flat2(LEONIDA_HELLO, me) < (float)LEONIDA_DOORSTEP * LEONIDA_DOORSTEP;
    if (hello && visit.here < WELCOME_AFTER && (visit.here += since) >= WELCOME_AFTER) { /* before the look at the cars, which has to wait for them */
        if (!welcomed[now]) send_dealer("seen", DEALERS[now].name, 0, 0, OPEN[now], 0, 0, 0);
        welcomed[now] = WELCOME_AGAIN;
    }
    if (visit.time >= (visit.looks > 1 ? LOOK_AGAIN : visit.looks ? LOOK_SECOND : LOOK_FIRST)) {
        int quiet = visit.looks >= LOOKS; /* still looks, but no longer writes it down */
        visit.time = 0;
        if (!quiet) visit.looks++;
        look_at_stock(quiet);
        visit.staff_due = DETAIL && !quiet;
    } else if (visit.looks) {
        if (DETAIL && visit.staff_due) look_at_staff(c.returns);
        visit.staff_due = 0;
        if (in_vehicle) leave_car();
        else look_beside(c.returns, me, since);
    }
    failed = before_us;
}
