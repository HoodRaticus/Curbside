/* Buying. The phone store asks, this file does it.
 *
 * The money is taken first, through VISE's use of the game's own bank
 * transaction. Once the bank balance has really gone down, the car is added
 * with the game's own free cost key, gets its garage record and is parked. If
 * no car arrives, the money is paid back. No hooks, and no game data tables are
 * changed. No request is ever sent twice.
 *
 * The requests are adapted from Vice All You Can Buy (GPL-3.0-or-later), which
 * is adapted from PandaMart. Included by plugin.c.
 */
#define ADD_ITEM      0xFE42D314AE5BFD32ull /* INVENTORY::_INVENTORY_COMMIT_ITEM_CHANGE */
#define SET_ITEM_DATA 0x14CF9C31606769B5ull /* INVENTORY::_INVENTORY_UNEQUIP_ITEM */
#define MOVE_ITEM     0x6B17F62D4AAF7658ull /* INVENTORY::_INVENTORY_MOVE_INVENTORY_ITEM */
#define COST_COUNT    0x6D2FBEBBFE02252Cull
#define COST_BY_INDEX 0x985DA88A988D57C3ull
#define BANK_BALANCE  0x5649534542414E4Bull /* VISE::_GET_BANK_BALANCE: the phone's figure */
#define BANK_ROOM     0x56495345424B524Dull /* VISE::_BANK_ROOM: how much still fits */
#define BANK_CREDIT   0x56495345424B4352ull /* VISE::_BANK_CREDIT: pays in, returns the amount */
#define BANK_DEBIT    0x56495345424B4442ull /* VISE::_BANK_DEBIT: all or nothing, returns the amount */

#define FREE_COST    0x82f1e033u /* the game's cost key that takes nothing */
#define STEP_SECONDS 10.0
#define MAX_DEALS    64

static const uint32_t CAR_SLOTS[3] = {0x2255fa35u, 0x1142580eu, 0}; /* the third is hashed when used */

typedef struct {
    uint32_t inventory;
    Guid storage, garage;
    uint32_t storage_slot, garage_slot, property;
    uint64_t record_type;
    Guid had[MAX_CARS]; /* what storage held before */
    int had_count;
} Plan;

/* The game reads requests after we return, so each deal gets its own memory
 * that is never used again. */
typedef struct {
    uint64_t kind[4], place[10], to[8], request[16];
    uint64_t data_kind[4], data_request[16], data_record[14];
    uint64_t move_kind[4], move_request[16];
} Deal;

/* One deal at a time, buying or selling. The last three are in remove.h. */
typedef enum { IDLE, PAYING, ADDING, SETTING, MOVING, REFUNDING, REMOVING, PAID, CLEARING, SWAPPING } Step; /* SWAPPING: trade.h */

static Step step;
static double step_time, poll_time;
static Deal deals[MAX_DEALS], *deal;
static int deals_used;
static const Price *car_price; /* the model being bought or sold */
static int64_t amount;         /* what it is bought or sold for */
static int64_t bank_before;
static Plan plan;
static Guid bought;
static int turned_down;
static int stealing; /* a robber takes the car, so nothing is paid. See rob.h */
static int giving_back; /* a stolen car was got back, so nothing is paid. See hunt.h */
static int got_back;    /* and it is in the garage now */
static int gadget;      /* a GPS tracker is bought, not a car */
static int charged; /* the bank has been asked for this deal's money */
/* A trade going on (trade.h): the new car is being bought, the old one has to go next, or is on its way out. */
enum { T_BUYING = 1, T_WAITING, T_TAKING };
static struct { int on, told; uint32_t a, b; int64_t value, price; const Price *old, *got; double time; } trade;
static int traded; /* for the answer: the old car is gone */
static uint64_t spare_type[8] = {0, 0x1a1, 0x97d4e296cbede33aull, 0x09728d110abcull, 0, 0, 0, 0};

#define GPS_PRICE 1000 /* HoodRaticus's prices */
#define GPS_ADVANCED 2500

static uint64_t pair(uint32_t low, uint32_t high) { return low | (uint64_t)high << 32; }

static void next(Step to)
{
    step = to;
    step_time = 0;
    poll_time = 0;
}

static void rob_finished(int ok, const char *text);

/* The deal is over: tell the player, the log and the phone store. */
static void finish(int ok, const char *a, const char *b, const char *c)
{
    Line l = {{0}, 0};
    add(&l, a);
    add(&l, b);
    add(&l, c);
    next(IDLE);
    say(ok ? VISE_LOG_INFO : VISE_LOG_ERROR, l.text);
    if (trade.on == T_BUYING && ok) { trade.on = T_WAITING; charged = 1; next(SWAPPING); return; }
    traded = ok && trade.on == T_TAKING;
    trade.on = 0;
    if (ok && giving_back) got_back = 1;
    giving_back = gadget = 0;
    if (stealing) { stealing = 0; rob_finished(ok, l.text); return; }
    send_result(ok, l.text, charged);
}

static const Price *price_of(uint32_t id)
{
    for (size_t i = 0; i < COUNT(PRICES); i++)
        if (PRICES[i].id == id) return &PRICES[i];
    return 0;
}

/* ---- reading ---- */

static uint32_t car_slot(int i) { return i < 2 ? CAR_SLOTS[i] : name_hash("slotid_vehicle_2"); }

/* VISE answers -1 when it can't read the money. */
static int64_t bank_cash(void)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    if (!look_up(BANK_BALANCE, &c) || (int64_t)c.returns[0] < 0) { failed = 1; return 0; }
    return (int64_t)c.returns[0];
}

static int64_t bank_move(uint64_t native, int64_t n)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    c.args[0] = (uint64_t)n;
    return look_up(native, &c) ? (int64_t)c.returns[0] : -1;
}

/* The first free spot in the player's garages, and the type of a parked car's record. */
static void find_space(Plan *p, Guid collection)
{
    const uint32_t container = name_hash("slotid_garage_container");
    const uint32_t garage_slot = name_hash("slotid_garage");
    Item property, holder, garage, car;
    for (int a = 0; get_child(p->inventory, collection, a, &property); a++)
        for (int b = 0; get_child(p->inventory, property.guid, b, &holder); b++) {
            if (holder.slot != container) continue;
            for (int g = 0; get_child(p->inventory, holder.guid, g, &garage); g++) {
                if (garage.slot != garage_slot || !is_garage(garage.id)) continue;
                int room = garage.id == 0xb614395bu ? 1 : garage.id == 0x87d55cdeu ? 2 : 3;
                int used = 0, taken[3] = {0, 0, 0};
                for (int i = 0; get_child(p->inventory, garage.guid, i, &car); i++) {
                    uint64_t record[14];
                    used++;
                    for (int s = 0; s < 3; s++) taken[s] |= car.slot == car_slot(s);
                    if (!p->record_type && vehicle_record(p->inventory, car.guid, record))
                        p->record_type = record[0];
                }
                if (p->garage_slot || used >= room || !property.id) continue;
                for (int s = 0; s < room && !p->garage_slot; s++)
                    if (!taken[s]) {
                        p->garage = garage.guid;
                        p->garage_slot = car_slot(s);
                        p->property = property.id;
                    }
            }
        }
}

/* Whether the game lets this car be added without a price of its own. */
static int can_supply(uint32_t id)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = id;
    if (!look_up(COST_COUNT, &c)) return 0;
    uint32_t n = (uint32_t)c.returns[0];
    for (uint32_t i = 0; i < n && i < 32; i++) {
        _Alignas(16) uint64_t out[64] = {0};
        vise_native_ctx_v1 k = {0};
        k.arg_count = 5;
        k.args[0] = id;
        k.args[1] = i;
        k.args[2] = address(out);
        if (look_up(COST_BY_INDEX, &k) && (k.returns[0] & 0xff) && (uint32_t)out[0] == FREE_COST) return 1;
    }
    return 0;
}

static int normal_inventory(uint32_t inventory)
{
    return (inventory & 0xfffffff0u) == 0xc0000000u && inventory >= 0xc0000002u;
}

/* Works out where the car goes without changing anything. Returns 0 when it
 * can go ahead, or the reason it can't. */
static const char *make_plan(Plan *p)
{
    static const Plan empty;
    *p = empty;
    failed = 0;
    const char *why = open_inventory(&p->inventory);
    if (why) return why;
    if (!normal_inventory(p->inventory)) return "FAIL not your normal inventory. Finish the mission first";

    Guid properties, second, top, none = {{0}};
    if (!find_collections(p->inventory, &p->storage, &properties))
        return "FAIL could not find where this save keeps cars";
    find_space(p, properties);
    if (find_item(p->inventory, none, 0x48c58e62u, 0xa1212100u, &top)
        && find_item(p->inventory, top, 0xf773fc77u, 0x7802a00fu, &second) && !same_guid(second, properties))
        find_space(p, second);
    if (!p->garage_slot && !failed) return "FAIL your garages are full. Free a space first. Nothing was taken";

    int taken[2] = {0, 0};
    Item item;
    for (int i = 0; get_child(p->inventory, p->storage, i, &item); i++) {
        if (p->had_count == MAX_CARS) return "FAIL too many vehicles are out. Nothing was taken";
        p->had[p->had_count++] = item.guid;
        for (int s = 0; s < 2; s++) taken[s] |= item.slot == car_slot(s);
    }
    if (taken[0] && taken[1]) return "FAIL you have two cars out. Put one in a garage first. Nothing was taken";
    p->storage_slot = car_slot(taken[0] ? 1 : 0);
    if (!p->record_type) p->record_type = address(spare_type);
    return failed ? "FAIL a lookup failed, so nothing was bought" : 0;
}

/* ---- changing ---- */

/* Sends one request. Returns its number, or 0 if the game turned it down. */
static uint32_t send(uint64_t native, uint32_t inventory, const uint64_t *request)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = inventory;
    c.args[1] = address(request);
    return look_up(native, &c) ? (uint32_t)c.returns[0] : 0;
}

/* A one-entry array the way game scripts lay it out. The entry starts at [5]. */
static void one_entry(uint64_t *array, uint32_t size)
{
    array[1] = pair(1, 1);
    array[2] = size;
}

static uint32_t send_add(void)
{
    Deal *d = deal;
    d->kind[2] = 0xf6d4fcb9b1a6f05full;
    one_entry(d->place, 0x14); /* where: parent and slot */
    d->place[5] = pair(plan.storage.w[0], plan.storage.w[1]);
    d->place[6] = pair(plan.storage.w[2], plan.storage.w[3]);
    d->place[7] = plan.storage_slot;
    one_entry(d->to, 0x10);
    d->to[6] = address(d->place);
    d->request[0] = address(d->kind);
    d->request[1] = 0x05a6c39du;
    d->request[2] = pair(0, car_price->id);
    d->request[3] = pair(1, FREE_COST);
    d->request[5] = address(d->to);
    return send(ADD_ITEM, plan.inventory, d->request);
}

static uint32_t new_serial(void) { return bought.w[3] ^ SHOP_SERIAL; }

static uint32_t send_data(void)
{
    Deal *d = deal;
    d->data_record[0] = plan.record_type;
    d->data_record[1] = pair(0, plan.garage_slot);
    d->data_record[2] = pair(0, new_serial());
    d->data_record[4] = pair(0, 0x60);
    d->data_record[5] = plan.property;
    d->data_record[6] = pair(0, 1);
    d->data_kind[2] = 0ull - 0x79458ebd7706446full;
    d->data_request[0] = address(d->data_kind);
    d->data_request[1] = 0x5fc0cebbu;
    d->data_request[2] = pair(0x74b31be3u, bought.w[0]);
    d->data_request[3] = pair(bought.w[1], bought.w[2]);
    d->data_request[4] = pair(bought.w[3], 0);
    d->data_request[5] = address(d->data_record);
    return send(SET_ITEM_DATA, plan.inventory, d->data_request);
}

static uint32_t send_move(void)
{
    Deal *d = deal;
    d->move_kind[2] = 0x9d558bedbaf47087ull;
    d->move_request[0] = address(d->move_kind);
    d->move_request[1] = 0xdfadcfb3u;
    d->move_request[2] = pair(0x74b31be3u, bought.w[0]);
    d->move_request[3] = pair(bought.w[1], bought.w[2]);
    d->move_request[4] = pair(bought.w[3], plan.garage.w[0]);
    d->move_request[5] = pair(plan.garage.w[1], plan.garage.w[2]);
    d->move_request[6] = pair(plan.garage.w[3], plan.garage_slot);
    d->move_request[7] = 1;
    return send(MOVE_ITEM, plan.inventory, d->move_request);
}

/* ---- the purchase, one small step at a time ---- */

static void log_bank(const char *when)
{
    int64_t now = bank_cash();
    Line l = {{0}, 0};
    add(&l, when);
    add(&l, ": bank before ");
    add_money(&l, bank_before);
    add(&l, ", now ");
    add_money(&l, now);
    say(VISE_LOG_INFO, l.text);
}

/* The car is 0 if what the phone asked for is not for sale at that price. */
static void start_buy(const Price *car, int64_t price)
{
    static const Guid none;
    charged = 0;
    bought = none;
    if (!car) { finish(0, "FAIL that car is not for sale", "", ""); return; }
    if (deals_used == MAX_DEALS) { finish(0, "FAIL that is a lot of deals. Restart the game to make more", "", ""); return; }
    const char *why = make_plan(&plan);
    if (why) { finish(0, why, "", ""); return; }
    if (!can_supply(car->id)) { finish(0, "FAIL the game will not supply the ", car->name, ". Nothing was taken"); return; }
    bank_before = bank_cash();
    if (failed) { finish(0, "FAIL could not read your bank. Nothing was taken", "", ""); return; }
    if (bank_before < price) { finish(0, "You can't afford the ", car->name, ". It is paid from your bank, not cash in hand"); return; }

    car_price = car;
    amount = price;
    deal = &deals[deals_used++];
    turned_down = 0;
    Line l = {{0}, 0};
    add(&l, "BUY paying ");
    add_money(&l, price);
    add(&l, " for the ");
    add(&l, car->name);
    say(VISE_LOG_INFO, l.text);
    if (!price) { /* a trade that covers it */
        next(ADDING);
        turned_down = !send_add();
        return;
    }
    int64_t taken = bank_move(BANK_DEBIT, price);
    charged = taken > 0;
    if (taken == price) { next(PAYING); return; }
    log_bank(taken ? "BUY the bank could not run the payment" : "BUY the bank turned the payment down");
    finish(0, taken ? "FAIL the bank is busy. Nothing was bought. Try again in a moment"
                    : "FAIL your bank account does not hold enough. Nothing was taken", "", "");
}

/* A stolen car the player got back: the same way as a bought one, only nothing is paid. */
static void start_back(const Price *car)
{
    static const Guid none;
    charged = 0;
    bought = none;
    if (!car) { finish(0, "FAIL unknown model", "", ""); return; }
    if (deals_used == MAX_DEALS) { finish(0, "FAIL that is a lot of deals. Restart the game", "", ""); return; }
    const char *why = make_plan(&plan);
    if (why) { finish(0, why, "", ""); return; }
    bank_before = bank_cash();
    if (failed) { finish(0, "FAIL could not read your bank", "", ""); return; }
    car_price = car;
    amount = 0;
    giving_back = 1;
    deal = &deals[deals_used++];
    Line l = {{0}, 0};
    add(&l, "BACK giving back the ");
    add(&l, car->name);
    say(VISE_LOG_INFO, l.text);
    next(ADDING);
    turned_down = !send_add();
    if (turned_down) say(VISE_LOG_ERROR, "BACK the game turned the car down");
}

/* The car is only added once the money has really gone. */
static void poll_paying(void)
{
    int64_t now = bank_cash();
    int late = step_time >= STEP_SECONDS;
    if (failed || (now > bank_before - amount && !(late && now < bank_before))) {
        if (!late) return;
        log_bank("BUY payment not seen");
        finish(0, gadget ? "FAIL the payment did not go through, so no tracker. Check your bank before saving"
                         : "FAIL the payment did not go through, so no car was bought. Check your bank before saving", "", "");
        return;
    }
    log_bank(gadget ? "GPS paid" : "BUY paid");
    if (gadget) { finish(1, "OK fitted a tracker to the ", car_price->name, ""); return; }
    next(ADDING);
    turned_down = !send_add();
    if (turned_down) say(VISE_LOG_ERROR, "BUY the game turned the car down");
}

static void poll_adding(void)
{
    Item item;
    for (int i = 0; get_child(plan.inventory, plan.storage, i, &item); i++) {
        int old = item.id != car_price->id;
        for (int h = 0; h < plan.had_count; h++) old |= same_guid(plan.had[h], item.guid);
        if (old) continue;
        bought = item.guid;
        next(SETTING);
        if (!send_data()) finish(0, "FAIL you own the ", car_price->name, ", but its garage record was refused");
        return;
    }
    if (step_time < (turned_down ? 2 : STEP_SECONDS)) return;
    log_bank("BUY no car arrived");
    next(REFUNDING);
}

static void poll_refunding(void)
{
    int64_t now = bank_cash();
    /* If the money is back already, an older save was loaded. Don't add more. */
    if (!failed && now >= bank_before) { finish(0, "FAIL the game refused the ", car_price->name, ". Your money is all there"); return; }
    int64_t back = failed ? 0 : bank_move(BANK_CREDIT, amount);
    if (back > 0) amount -= back;
    if (amount <= 0) finish(0, "FAIL the game refused the ", car_price->name, ". You got your money back");
    else if (step_time >= STEP_SECONDS)
        finish(0, "FAIL you paid but no car arrived, and the refund failed. Don't save. Load your backup", "", "");
}

static void poll_setting(void)
{
    uint64_t record[14];
    if (vehicle_record(plan.inventory, bought, record) && (uint32_t)(record[2] >> 32) == new_serial()
        && (uint32_t)(record[1] >> 32) == plan.garage_slot) {
        next(MOVING);
        if (!send_move()) finish(0, "FAIL you own the ", car_price->name, ", but the garage move was refused");
    } else if (step_time >= STEP_SECONDS)
        finish(0, "FAIL you own the ", car_price->name, ", but its garage record did not stick");
}

static void poll_moving(void)
{
    Item item;
    if (get_item(plan.inventory, bought, &item) && item.id == car_price->id
        && same_guid(item.parent, plan.garage) && item.slot == plan.garage_slot) {
        log_bank("BUY done");
        scan(0);
        finish(1, giving_back ? "OK you got back the " : "OK bought the ", car_price->name, ". It is in your garage. Request it from My Vehicles");
    } else if (step_time >= STEP_SECONDS)
        finish(0, "FAIL you own the ", car_price->name, ", but it did not reach the garage");
}

static void poll_buy(void)
{
    uint32_t inventory;
    failed = 0;
    if (open_inventory(&inventory) || inventory != plan.inventory) {
        if (step_time >= STEP_SECONDS)
            finish(0, "FAIL the save or character changed. Check your money and garage", "", "");
        return;
    }
    if (step == PAYING) poll_paying();
    else if (step == ADDING) poll_adding();
    else if (step == SETTING) poll_setting();
    else if (step == MOVING) poll_moving();
    else poll_refunding();
}
