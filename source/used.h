/* Test 7: the used section.
 *
 * Each game day has its own used cars. They are worked out from the date, so
 * nothing is stored and the phone can't make up a price. A car sold as is has an
 * engine and a body anywhere from 40% to 95% (HoodRaticus's choice), whatever the seller
 * claims. Others arrive whole. Some are stolen. All that is only told once the car
 * shows up.
 * The phone script keeps which car came from which listing inside the player's
 * story save and tells us again after each load. Included by plugin.c.
 */
#define CLOCK_DAY   0x3ABB7F5A20D02869ull
#define CLOCK_MONTH 0x86154E53D2BB1703ull
#define CLOCK_YEAR  0x73B5B7451EC9235Dull
#define CLOCK_HOUR  0x3D4E6E6637D30DF7ull
#define GET_ENGINE  0xBC4DDF7E6F240053ull
#define SET_ENGINE  0x74B9AB107423A466ull
#define SET_BODY    0x0D73985FAA33551Bull
#define SET_DIRT    0x116EA2F58A73CB9Full
#define GET_BODY    0x81CC3E91BDEEC47Aull
#define ON_FIRE     0xAC4B03AA1BBE659Cull /* IS_VEHICLE_ON_FIRE */
#define DRIVEABLE   0xF09D8C864792D64Eull
#define REPAIR      0x562E51A9867EED7Dull /* SET_VEHICLE_FIXED */
#define NO_ENGINE_FIRE 0xD4F946A12EB911A0ull
#define NO_TANK_FIRE   0xE64FB50048F67954ull

#define USED_SLOTS   8
/* A used car at one of the game's dealerships has a slot of its own: LOT_SLOT times (its row in PRICES + 1), plus a number
 * from the spot it stands on. So the same car on the same day always has the same price and condition. */
#define LOT_SLOT     1000
#define RUSH_FEE     250
#define ORDER_DAYS   40 /* how old an order's listing may be */
#define MAX_HISTORY  64
#define WEAR_SECONDS 3.0
#define WEAR_WAIT    0.5 /* between two small hits */
#define WEAR_STEP    5   /* percent */
#define WEAR_MAX_HIT 40
#define WEAR_LOWEST  40  /* no engine or body is meant to end up below this */

typedef struct {
    const Price *car;
    int64_t price;
    int miles, shown, engine, body; /* shown: the condition the seller claims */
    int rebuilt, late_papers, as_is, hidden, stolen;
    int64_t clean; /* the price it would have with a clean title */
    int edition; /* a special one (upgrades.h): its row + 1, or 0 */
    int64_t extra; /* what that costs on top of the price */
} Used;

/* worn: 0 not delivered yet, 1 delivered, 2 delivered and worse than claimed */
typedef struct { uint32_t a, b; int day, slot, worn; } History;
static History history[MAX_HISTORY];
static int history_count;
static double wear_time;
static uint64_t wear_seen;

static int clock_part(uint64_t native)
{
    vise_native_ctx_v1 c = {0};
    return look_up(native, &c) ? (int)(int32_t)c.returns[0] : 0;
}

/* A number that goes up every day. Months are treated as 31 days long. */
static int today(void)
{
    return clock_part(CLOCK_YEAR) * 372 + clock_part(CLOCK_MONTH) * 31 + clock_part(CLOCK_DAY);
}

/* Always the same number below n for the same day, slot and question. */
static int roll(int day, int slot, int question, int n)
{
    uint32_t h = (uint32_t)day * 0x9e3779b1u ^ (uint32_t)(slot * 64 + question) * 0x85ebca6bu;
    h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16;
    return (int)(h % (uint32_t)n);
}

static int worse_than_claimed(int engine, int body, int shown) { return engine + body < 2 * shown - 20; }

/* The row in PRICES of a used car at a dealership, or -1. */
static int lot_row(int slot)
{
    int row = slot / LOT_SLOT - 1;
    return slot >= LOT_SLOT && row < (int)COUNT(PRICES) ? row : -1;
}

static int good_slot(int slot) { return (slot >= 0 && slot < USED_SLOTS) || lot_row(slot) >= 0; }

static Used used_car(int day, int slot)
{
    static const Used none;
    Used u = none;
    int n = 0;
    for (size_t i = 0; i < COUNT(PRICES); i++) n += PRICES[i].kind == CAR;
    /* Steps of the same size never land on one car twice (67 is prime). */
    int pick = (roll(day, 0, 1, n) + slot * (1 + roll(day, 0, 2, n - 1))) % n;
    for (size_t i = 0; i < COUNT(PRICES); i++)
        if (PRICES[i].kind == CAR && pick-- == 0) u.car = &PRICES[i];
    int lot = lot_row(slot);
    if (lot >= 0) u.car = &PRICES[lot];
    u.miles = 4000 + roll(day, slot, 3, 1360) * 100;
    u.shown = 98 - u.miles / 4000 - roll(day, slot, 4, 10);
    u.rebuilt = roll(day, slot, 5, 6) == 0;
    u.stolen = roll(day, slot, 7, 8) == 0;
    /* Late papers are a warning sign. An honest seller can have them too. */
    u.as_is = roll(day, slot, 6, 5) == 0 || roll(day, slot, 8, 4) == 0;
    u.late_papers = u.stolen || roll(day, slot, 9, 6) == 0;
    if (lot >= 0) { u.stolen = u.late_papers = 0; u.as_is = 1; } /* a real dealer has the papers; always random wear (HoodRaticus) */
    u.engine = u.as_is ? 40 + roll(day, slot, 11, 56) : 100;
    u.body = u.as_is ? 40 + roll(day, slot, 12, 56) : 100;
    /* The seller lied if the car is clearly worse than claimed. */
    u.hidden = worse_than_claimed(u.engine, u.body, u.shown);
    int percent = 20 + u.shown / 2 - 15 * u.rebuilt - 5 * u.as_is - 10 * u.late_papers;
    u.price = (int64_t)u.car->price * percent / 100 / 50 * 50;
    if (u.price < 300) u.price = 300;
    u.clean = (int64_t)u.car->price * (percent + 15 * u.rebuilt + 10 * u.stolen) / 100 / 50 * 50;
    if (u.clean < u.price) u.clean = u.price;
    /* With both of those its page is full. What is at a dealership stands there as it is. */
    if (lot < 0 && !(u.late_papers && u.as_is) && roll(day, slot, 13, EDITION_ONE_IN) == 0) {
        int has = 0, first = 0;
        for (size_t i = 0; i < COUNT(EDITIONS); i++) if (EDITIONS[i].id == u.car->id && !has++) first = (int)i;
        if (has) u.edition = 1 + first + roll(day, slot, 14, has); /* those of one model are next to each other */
        if (has) u.extra = edition_price(u.edition - 1);
    }
    return u;
}

/* The car behind an order, if it was for sale on that day at that price. */
static const Price *check_used(int day, int slot, int64_t price)
{
    failed = 0;
    int now = today();
    if (failed || !good_slot(slot) || day > now || day < now - ORDER_DAYS) return 0;
    Used u = used_car(day, slot);
    /* Without the extra too: an order from before 1.5. */
    return price == u.price || price == u.price + RUSH_FEE || price == u.price + u.extra || price == u.price + u.extra + RUSH_FEE ? u.car : 0;
}

static const Price *check_new(uint32_t id, int64_t price)
{
    const Price *car = price_of(id);
    return car && (price == car->price || price == car->price + RUSH_FEE) ? car : 0;
}

static void remember(uint32_t a, uint32_t b, int day, int slot, int worn)
{
    if (!good_slot(slot) || history_count == MAX_HISTORY) return;
    for (int i = 0; i < history_count; i++) if (history[i].a == a && history[i].b == b) return;
    History h = {a, b, day, slot, worn};
    history[history_count++] = h;
    wear_seen = 0;
}

static int wrecks_of(uint32_t a, uint32_t b);
static int wreck_cut(int count);

/* What the script knows about a car's title, kept in the save. street: the player took it off the street and
 * registered it. caught: a buyer found out that the ad lied, so nobody believes a clean title any more. */
/* UNSEEN: found among the player's cars, without having seen it registered (registered.h). Never in the save. */
enum { FROM_STREET = 1, CAUGHT = 2, UNSEEN = 4 };
typedef struct { uint32_t a, b; int is; } Title;
static Title titles[MAX_CARS];
static int title_count;

static int title_of(uint32_t a, uint32_t b)
{
    for (int i = 0; i < title_count; i++) if (titles[i].a == a && titles[i].b == b) return titles[i].is;
    return 0;
}

static void set_title(uint32_t a, uint32_t b, int is)
{
    int i = 0;
    while (i < title_count && (titles[i].a != a || titles[i].b != b)) i++;
    if (i == MAX_CARS) return;
    if (i == title_count) title_count++;
    titles[i].a = a;
    titles[i].b = b;
    titles[i].is = is;
}

/* What a car is worth and what is known about it. worn: worse than it looks. clean: worth with a clean title. */
typedef struct { int64_t value, clean; int used, seen, secret, rebuilt, stolen, worn, street, caught; } Worth;

static Worth worth_of(const Car *item, const Price *car)
{
    Worth w = {car->price, car->price, 0, 1, 0, 0, 0, 0, 0, 0};
    int title = title_of(item->item_a, item->item_b);
    w.street = title & FROM_STREET;
    w.caught = (title & CAUGHT) != 0;
    if (w.street) { w.stolen = w.secret = 1; return w; }
    for (int i = 0; i < history_count; i++) {
        if (history[i].a != item->item_a || history[i].b != item->item_b) continue;
        Used u = used_car(history[i].day, history[i].slot);
        if (u.car != car) continue;
        w.value = u.price;
        w.clean = u.clean;
        w.used = 1;
        w.seen = history[i].worn != 0;
        w.rebuilt = u.rebuilt;
        w.stolen = u.stolen;
        /* Once delivered, what the car really is counts, not what was planned. */
        w.worn = w.seen ? history[i].worn == 2 : u.hidden;
        w.secret = w.worn || u.stolen;
    }
    return w;
}

#define STREET_DEALER 20 /* percent of the store price for a car stolen off the street */
#define STREET_HONEST 30

/* The dealer: 70% of the store price, or of what a used car cost. 45% if it has a
 * secret. He checks the papers, so there is no lying to him. Then something off for the wrecks it had since. */
static int64_t sale_price(const Car *item, const Price *car)
{
    Worth w = worth_of(item, car);
    int64_t price = w.value * (w.street ? STREET_DEALER : w.secret ? 45 : 70) * (100 - wreck_cut(wrecks_of(item->item_a, item->item_b)));
    /* Caught with a fake title: a quarter less, so 15% for a stolen car (HoodRaticus). Then the low offer of the buyer
     * who noticed, 60% of the honest price, beats the dealer. */
    if (w.caught) price = price * 3 / 4;
    return price / 10000 / 50 * 50 + upgrades_worth(item->item_a, item->item_b, 0);
}

/* In a trade (HoodRaticus): 77%, or 50% if it is worse than the seller said, with the same cut for wrecks. 0: dealers don't
 * take stolen cars. */
static int64_t trade_price(const Car *item, const Price *car)
{
    Worth w = worth_of(item, car);
    if (w.street || w.stolen) return 0;
    int64_t price = w.value * (w.worn ? 50 : 77) * (100 - wreck_cut(wrecks_of(item->item_a, item->item_b)));
    if (w.caught) price = price * 3 / 4;
    return price / 10000 / 50 * 50 + upgrades_worth(item->item_a, item->item_b, 0);
}

/* ---- ads: selling to a private buyer ----
 *
 * The fair price is 85% of the car's worth, or 60% with a secret, less the cut for
 * wrecks. Each true claim in the ad adds to it: HoodRaticus's $500 and $1,000, but no more
 * than 10% and 20% of the worth, or a cheap car would sell for several times its price.
 * A car bought new never brings in more than the store asks, or buying and selling
 * the same car would print money.
 *
 * A clean title may be a lie (HoodRaticus, 31 December 2026): then it brings as much as a real one. If the buyer
 * finds out it is worth two thirds of the honest price from then on. Wrecks are never lied about, and a lie needs a
 * meeting, or nobody could find out.
 * Upgrades come on top of all that.
 */
#define CLEAN_TITLE  1
#define NEVER_WRECK  2
#define NO_MEETING   4 /* sold from a distance: HoodRaticus's choice, for a bit less */
#define ASK_MOST     110 /* percent of the fair price */

static int64_t least(int64_t a, int64_t b) { return a < b ? a : b; }

/* Returns 0 if the ad would not be true, or the car has not been delivered yet. */
static int64_t fair_price(const Car *item, const Price *car, int claims)
{
    Worth w = worth_of(item, car);
    int count = wrecks_of(item->item_a, item->item_b);
    if (!w.seen || claims < 0 || claims > (CLEAN_TITLE | NEVER_WRECK | NO_MEETING)) return 0;
    int lie = (claims & CLEAN_TITLE) && (w.rebuilt || w.stolen);
    if (lie && (w.caught || (claims & NO_MEETING))) return 0;
    if ((claims & NEVER_WRECK) && (w.rebuilt || count)) return 0;
    int percent = (lie ? w.worn : w.secret) ? 60 : 85;
    if (w.street && !lie) percent = STREET_HONEST;
    int64_t fair = (lie ? w.clean : w.value) * percent * (100 - wreck_cut(count)) / 10000;
    if (w.caught) fair = fair * 2 / 3;
    if (claims & CLEAN_TITLE) fair += least(500, w.clean / 10);
    if (claims & NEVER_WRECK) fair += least(1000, w.value / 5);
    if (!w.used) fair = least(fair, w.value * 95 / 100);
    fair += upgrades_worth(item->item_a, item->item_b, 1);
    if (claims & NO_MEETING) fair = fair * 90 / 100;
    return fair / 50 * 50;
}

static int good_ask(const Car *item, const Price *car, int claims, int64_t ask)
{
    Worth w = worth_of(item, car);
    int64_t most = fair_price(item, car, claims) * ASK_MOST / 100;
    if (!w.used) most = least(most, w.value + upgrades_worth(item->item_a, item->item_b, 1));
    return ask > 0 && ask % 50 == 0 && ask <= most;
}

/* ---- wear: how a used car is made worse the first time it is delivered ----
 *
 * HoodRaticus's rule: only the first delivery is worn. Scooter Bros repairs every car it
 * brings, and that stays a normal part of the game, so a car is never worn twice.
 * It has to be out of the garage first. Otherwise seeing it parked would use up the
 * wear, and the first request would repair it.
 *
 * SET_VEHICLE_ENGINE_HEALTH and SET_VEHICLE_BODY_HEALTH don't set a level. Read
 * from the game's code: they send 1 - health as damage to every part of the
 * group, on top of what is there, a moment later. In test 7 one hit of 23% to
 * each was followed by a fire and a destroyed car. So the damage goes in small
 * steps, and the car is looked at after each one. If it burns or can't be
 * driven any more it is repaired at once and tried again, stopping earlier.
 * In test 7b a 5% hit made an engine read 75% and more hits of 5% did nothing.
 * So a hit that changes nothing is followed by a bigger one, up to WEAR_MAX_HIT,
 * and it stops when another drop like the last would end further from the goal.
 */
static struct {
    int busy, tries, drivable;
    int sent, too_far; /* sent: 0 nothing, 1 engine, 2 body */
    int goal[2], seen[2], hit[2], drop[2]; /* engine, body */
    uint32_t a, b;
    Body car;
    Used used;
} wear;

static uint64_t about_car(uint64_t native, const Body *car, uint32_t args, uint32_t value)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2 + args;
    c.args[0] = car->handle[0];
    c.args[1] = car->handle[1];
    if (args) c.args[2] = value;
    if (args > 1) c.args[3] = value;
    return look_up(native, &c) ? c.returns[0] : 0;
}

static void set_level(uint64_t native, const Body *car, int percent)
{
    union { float f; uint32_t u; } level = {(float)percent / 100.0f};
    about_car(native, car, 1, level.u);
}

static int get_level(uint64_t native, const Body *car)
{
    union { uint32_t u; float f; } level = {(uint32_t)about_car(native, car, 0, 0)};
    if (failed || !(level.f >= -10 && level.f <= 1.01f)) { failed = 1; return 0; }
    return level.f <= 0 ? 0 : (int)(level.f * 100 + 0.5f);
}

static int is_drivable(const Body *car) { return (about_car(DRIVEABLE, car, 2, 1) & 0xff) != 0; }

static int look_first(uint32_t a, uint32_t b);
static void send_arrived(uint32_t a, uint32_t b, const Used *u, int engine, int body);

static void log_wear(const char *what)
{
    Line l = {{0}, 0};
    add(&l, "USED ");
    add(&l, wear.used.car->name);
    add(&l, " ");
    add(&l, what);
    add(&l, ": engine ");
    add_number(&l, wear.seen[0]);
    add(&l, "% (goal ");
    add_number(&l, wear.goal[0]);
    add(&l, "%), body ");
    add_number(&l, wear.seen[1]);
    add(&l, "% (goal ");
    add_number(&l, wear.goal[1]);
    add(&l, "%)");
    say(VISE_LOG_INFO, l.text);
}

static void wear_restart(void)
{
    wear.sent = 0;
    for (int i = 0; i < 2; i++) { wear.hit[i] = WEAR_STEP; wear.drop[i] = 0; }
}

static void wear_done(void)
{
    wear.busy = 0;
    wear.used.hidden = worse_than_claimed(wear.seen[0], wear.seen[1], wear.used.shown);
    for (int i = 0; i < history_count; i++)
        if (history[i].a == wear.a && history[i].b == wear.b) history[i].worn = 1 + wear.used.hidden;
    log_wear("is ready");
    send_arrived(wear.a, wear.b, &wear.used, wear.seen[0], wear.seen[1]);
}

/* One look at the car and at most one small hit. */
static void wear_step(void)
{
    failed = 0;
    if (!same_body(&wear.car)) { wear.busy = 0; return; } /* gone: start over next time */
    int before[2] = {wear.seen[0], wear.seen[1]};
    wear.seen[0] = get_level(GET_ENGINE, &wear.car);
    wear.seen[1] = get_level(GET_BODY, &wear.car);
    int burning = (about_car(ON_FIRE, &wear.car, 0, 0) & 0xff) != 0;
    int broken = burning || (wear.drivable && !is_drivable(&wear.car));
    if (failed) { wear.busy = 0; return; }
    if (broken) {
        log_wear(burning ? "caught fire, repairing" : "can't be driven, repairing");
        about_car(REPAIR, &wear.car, 0, 0);
        wear_restart();
        if (wear.tries++) { /* twice is enough: leave it whole */
            wear.goal[0] = wear.goal[1] = 100;
            if (wear.tries > 3) wear_done();
            return;
        }
        /* Stay clear of where it broke. */
        int low = before[0] < before[1] ? before[0] : before[1];
        for (int i = 0; i < 2; i++) if (wear.goal[i] < low + 10) wear.goal[i] = low + 10 > 100 ? 100 : low + 10;
        return;
    }
    if (wear.sent) {
        int i = wear.sent - 1;
        if (wear.seen[i] >= before[i]) wear.hit[i] += WEAR_STEP;
        else wear.drop[i] = before[i] - wear.seen[i];
        if (wear.seen[i] < WEAR_LOWEST - 3 && before[i] >= WEAR_LOWEST - 3) {
            /* One hit went below what was promised: go back and stop before it. */
            log_wear("went too far, repairing");
            about_car(REPAIR, &wear.car, 0, 0);
            wear_restart();
            wear.goal[i] = before[i];
            if (++wear.too_far > 3) wear.goal[0] = wear.goal[1] = 100;
            return;
        }
    }
    wear.sent = 0;
    for (int i = 0; i < 2; i++) {
        int left = wear.seen[i] - wear.goal[i];
        if (left < 3 || left * 2 < wear.drop[i] || wear.hit[i] > WEAR_MAX_HIT) continue;
        set_level(i ? SET_BODY : SET_ENGINE, &wear.car, 100 - (left < WEAR_STEP && wear.hit[i] == WEAR_STEP ? left : wear.hit[i]));
        wear.sent = i + 1;
        log_wear(i ? "body step" : "engine step");
        return;
    }
    wear_done();
}

/* Out of the garage: the game keeps those cars in a collection of their own. */
static int is_out(uint32_t inventory, Guid guid)
{
    Guid storage, properties;
    Item item;
    return find_collections(inventory, &storage, &properties) && get_item(inventory, guid, &item)
        && same_guid(item.parent, storage);
}

/* Makes no game calls unless a used car is still waiting to be delivered. */
static void wear_tick(double dt)
{
    int waiting = 0;
    wear_time += dt;
    if (step != IDLE) return;
    if (wear.busy) {
        if (wear_time >= WEAR_WAIT) { wear_time = 0; wear_step(); }
        return;
    }
    for (int i = 0; i < history_count; i++) waiting += !history[i].worn;
    if (!waiting || wear_time < WEAR_SECONDS) return;
    wear_time = 0;
    uint32_t inventory;
    failed = 0;
    if (open_inventory(&inventory) || !normal_inventory(inventory)) return;
    for (int i = 0; i < history_count; i++) {
        History *h = &history[i];
        Body car;
        Guid item = {{0x80000000u, 0, h->a, h->b}};
        if (h->worn || look_first(h->a, h->b)) continue; /* standard.h goes first */
        if (!find_body(inventory, item, &car)) return;
        if (!car.entity || !is_out(inventory, item)) continue;
        /* Seen twice, so the game has finished setting it up. */
        if (wear_seen != car.entity) { wear_seen = car.entity; return; }
        Used u = used_car(h->day, h->slot);
        set_level(SET_DIRT, &car, 100 - u.shown);
        wear.used = u;
        wear.car = car;
        wear.a = h->a;
        wear.b = h->b;
        wear.goal[0] = u.engine;
        wear.goal[1] = u.body;
        wear.tries = wear.too_far = 0;
        wear_restart();
        if (u.as_is) {
            about_car(NO_ENGINE_FIRE, &car, 1, 1);
            about_car(NO_TANK_FIRE, &car, 1, 1);
            wear.drivable = is_drivable(&car);
        }
        wear.seen[0] = get_level(GET_ENGINE, &car);
        wear.seen[1] = get_level(GET_BODY, &car);
        if (failed) return;
        if (u.as_is) wear.busy = 1;
        else wear_done();
        return;
    }
}
