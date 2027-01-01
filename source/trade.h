/* Trading in: one of the player's cars for another one, and only the difference is paid (HoodRaticus, 1 January 2027).
 *
 * Checked first, without changing anything: the old car can go, and the new one can come. Then the new one is bought in
 * the usual way (buy.h), for the difference. Only once it is in the garage does the old one go, in the usual way (remove.h).
 * So whatever goes wrong, the player is never left with neither. If the old one can't be taken any more by then, because
 * somebody sits in it, the player is told and gets some time. After that they keep it, and pay the rest.
 * Included by plugin.c after remove.h.
 */
#define TRADE_TIME 20.0 /* seconds to get out of the old car */
#define TRADE_LOOK 0.5

static void note_upgrades(uint32_t a, uint32_t b, uint32_t id, const Body *car, int registered); /* extras.h */

static void send_trade(const char *why);
static const Car *my_old; /* at a dealer: what the player could trade in, and its worth */
static int64_t my_trade;

static void start_trade(uint32_t a, uint32_t b, int64_t value, const Price *car, int64_t price)
{
    charged = 0;
    if (!car) { finish(0, "FAIL that car is not for sale", "", ""); return; }
    if (deals_used + 2 > MAX_DEALS) { finish(0, "FAIL that is a lot of deals. Restart the game to make more", "", ""); return; }
    const char *why = check_target(a, b, value, TO_TRADE, 0, 0);
    if (why) { finish(0, why, "", ""); return; }
    trade.a = a;
    trade.b = b;
    trade.value = value;
    trade.price = price;
    trade.old = car_price;
    trade.got = car;
    trade.time = 0;
    trade.told = 0;
    Line l = {{0}, 0};
    add(&l, "TRADE the ");
    add(&l, trade.old->name);
    add(&l, " for ");
    add_money(&l, value);
    add(&l, ", toward the ");
    add(&l, car->name);
    add(&l, " for ");
    add_money(&l, price);
    say(VISE_LOG_INFO, l.text);
    trade.on = T_BUYING;
    start_buy(car, price > value ? price - value : 0);
}

/* The new one is there, so the old one stays: then what was taken off the price is due after all. */
static void trade_kept(const char *why)
{
    int64_t owed = least(trade.price, trade.value), bank = bank_cash(), paid = 0;
    if (!failed && owed > bank) owed = bank;
    if (!failed && owed > 0) paid = bank_move(BANK_DEBIT, owed);
    failed = 0;
    Line l = {{0}, 0};
    add(&l, "TRADE the old car could not be taken: ");
    add(&l, why);
    add(&l, ". Paid instead: ");
    add_money(&l, paid);
    say(VISE_LOG_WARN, l.text);
    trade.on = 0;
    car_price = trade.got;
    finish(1, "OK you kept the ", trade.old->name, ". So the full price was taken from your bank");
}

static void poll_trade(void)
{
    uint32_t inventory;
    int there = 0;
    trade.time += TRADE_LOOK;
    failed = 0;
    if (!collect(&inventory) && inventory == plan.inventory)
        for (int i = 0; i < car_count; i++) there |= same_guid(cars[i].guid, bought);
    if (!there) { /* another save was loaded: that one has nothing to do with this trade */
        if (trade.time < STEP_SECONDS) return;
        trade.on = 0;
        finish(0, "FAIL the save or character changed. Check your money and garage", "", "");
        return;
    }
    const char *why = check_target(trade.a, trade.b, trade.value, TO_TRADE, 0, 0);
    if (!why) {
        trade.on = T_TAKING;
        if (take_target(trade.value > trade.price ? trade.value - trade.price : 0, 0, 0)) return;
        trade.on = T_WAITING;
        why = "the game's own note of it changed";
    }
    failed = 0;
    if (trade.time >= TRADE_TIME) { trade_kept(why); return; }
    if (trade.told || trade.time < 1.5) return;
    trade.told = 1;
    send_trade(why);
}

/* The car of the player that is out and near, for the offer at a dealer. Returns its worth in a trade, or 0.
 * any: the nearest one that can be sold, also if dealers don't take it. */
static int64_t near_cars(const Car **which, const Car **any)
{
    uint32_t inventory;
    int64_t best = 0;
    int nearest = TRADE_DISTANCE + 1, nearest_any = nearest, was_failed = failed;
    failed = 0;
    if (!collect(&inventory) && normal_inventory(inventory))
        for (int i = 0; i < car_count; i++) {
            const Price *p = cars[i].parked || !can_sell(&cars[i]) ? 0 : price_of(cars[i].id);
            Body at = {{0, 0}, 0, 0};
            if (!p || !find_body(inventory, cars[i].guid, &at) || !at.entity) continue;
            note_upgrades(cars[i].item_a, cars[i].item_b, p->id, &at, 0);
            int64_t value = trade_price(&cars[i], p);
            int away = meters_to(&at);
            if (failed || away < 0) { failed = 0; continue; }
            if (away < nearest_any) { nearest_any = away; *any = &cars[i]; }
            if (!value || away >= nearest) continue;
            nearest = away;
            best = value;
            *which = &cars[i];
        }
    failed = was_failed;
    return best;
}

static int64_t near_trade(const Car **which)
{
    const Car *any = 0;
    return near_cars(which, &any);
}
