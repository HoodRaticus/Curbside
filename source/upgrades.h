/* Upgrades from the game's mod shops raise what a car brings (HoodRaticus, 1 January 2027).
 *
 * A dealer gives back half of an upgrade's shop price, a private buyer 65%: they pay more, and can rob you. Bodywork
 * counts for 25% and 35%. Paint, wheels, the interior and plates add nothing. Never the full price, so nobody can earn money
 * by fitting parts. Parts the standard version comes with are no upgrades, and for a car taken off the street nothing it had
 * when it was registered is one.
 *
 * What a car has can only be read while it stands in the world (extras.h). The script keeps the last answer in the save,
 * so a car in a garage has its price too. It is always read again before a sale.
 *
 * Used cars on the phone can be special editions: a version the game has for that model, with upgrades on it. They cost
 * more than those upgrades ever bring back. Included by plugin.c before used.h.
 */
#include "upgrade_list.h"
#ifndef TEST_BUILD /* build.ps1 -Test */
#define TEST_BUILD 0
#endif
enum { ENGINE = 1, BODYWORK = 9, MOST_UPGRADES = 8 };
#define EDITION_ONE_IN (TEST_BUILD ? 2 : 4) /* more of them in a test build */

typedef struct { int n; uint16_t rows[MOST_UPGRADES]; int body; } Upgrades; /* rows of UPGRADES, and dollars of bodywork */
/* had: what was on it when it was registered. */
typedef struct { uint32_t a, b; Upgrades now, had; } Extras;
static Extras extras[MAX_CARS];
static int extras_count;

static int upgrade_row(uint32_t part)
{
    int low = 0, high = (int)COUNT(UPGRADES) - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        if (UPGRADES[mid].part == part) return mid;
        if (UPGRADES[mid].part < part) low = mid + 1; else high = mid - 1;
    }
    return -1;
}

static int from_factory(uint32_t id, int row)
{
    for (size_t i = 0; i < COUNT(FACTORY); i++) if (FACTORY[i].id == id && FACTORY[i].row == (uint32_t)row) return 1;
    return 0;
}

static int shop_price(int row) { return (int)UPGRADES[row].fives * 5; }

static int has_row(const Upgrades *u, int row)
{
    for (int i = 0; i < u->n; i++) if (u->rows[i] == row) return 1;
    return 0;
}

static void add_upgrade(Upgrades *u, int row)
{
    if (UPGRADES[row].kind == BODYWORK) u->body += shop_price(row);
    else if (u->n < MOST_UPGRADES && !has_row(u, row)) u->rows[u->n++] = (uint16_t)row;
}

static Extras *extras_of(uint32_t a, uint32_t b)
{
    for (int i = 0; i < extras_count; i++) if (extras[i].a == a && extras[i].b == b) return &extras[i];
    return 0;
}

static void set_extras(uint32_t a, uint32_t b, const Upgrades *now, const Upgrades *had)
{
    Extras *e = extras_of(a, b);
    if (!e && extras_count == MAX_CARS) { /* the oldest one is most likely of a car that was sold */
        for (int i = 1; i < extras_count; i++) extras[i - 1] = extras[i];
        extras_count--;
    }
    if (!e) e = &extras[extras_count++];
    e->a = a;
    e->b = b;
    e->now = *now;
    e->had = *had;
}

/* What counts: on it now, and not when it was registered. */
static Upgrades upgrades_on(uint32_t a, uint32_t b)
{
    Upgrades u = {0, {0}, 0};
    const Extras *e = extras_of(a, b);
    if (!e) return u;
    for (int i = 0; i < e->now.n; i++) if (!has_row(&e->had, e->now.rows[i])) u.rows[u.n++] = e->now.rows[i];
    if (e->now.body > e->had.body) u.body = e->now.body - e->had.body;
    return u;
}

/* Each line is rounded down by itself, so the script's list adds up to the same total. */
static int64_t upgrades_worth(uint32_t a, uint32_t b, int buyer)
{
    Upgrades u = upgrades_on(a, b);
    int64_t sum = (int64_t)u.body * (buyer ? 35 : 25) / 100;
    for (int i = 0; i < u.n; i++) sum += (int64_t)shop_price(u.rows[i]) * (buyer ? 65 : 50) / 100;
    return sum;
}

static Upgrades edition_upgrades(int edition)
{
    Upgrades u = {0, {0}, 0};
    for (int i = 0; i < EDITIONS[edition].n; i++) add_upgrade(&u, EDITION_PARTS[EDITIONS[edition].first + i]);
    return u;
}

/* On top of a used car's price: 80% of what the upgrades cost in the shop, 50% for bodywork. A buyer gives 72% and 39% at most. */
static int64_t edition_price(int edition)
{
    Upgrades u = edition_upgrades(edition);
    int64_t sum = (int64_t)u.body * 50 / 100;
    for (int i = 0; i < u.n; i++) sum += (int64_t)shop_price(u.rows[i]) * 80 / 100;
    return (sum + 49) / 50 * 50;
}
