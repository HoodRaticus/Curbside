/* Talks to the phone store, curbside.luau.
 *
 * The script sends "dealership7.ask" with one of:
 *   list                          answered by "dealership7.list"
 *   buy|model|price               answered by "dealership7.result"
 *   used|day|slot|price           answered by "dealership7.result"
 *   sell|item|item|price          answered by "dealership7.result"
 *   swap|item|item|worth|model|price      trade one in for a new one, answered by "dealership7.result" (trade.h)
 *   lotswap|item|item|worth|day|slot|price   the same for a used one
 * "dealership7.trade" is sent if the old one can't be taken yet, with the reason.
 *   forget                        clears what we know about used cars
 *   car|item|item|day*10+slot|worn   a car the player bought used (worn: 0, 1 or 2). From a dealership: slot*10000000+day*10+9
 * A purchase may be the listed price or that plus the rush fee.
 *   quick|item|item|price|claims   sell at the asking price without meeting the buyer
 *   meet|item|item|place     mark a meeting spot (place: 0 street, 1 lot, 2 alley), answered by "dealership7.meet"
 *   unmeet                   the meeting is off
 *   hand|item|item|price|claims|cash   hand the car to the buyer at the meeting (cash: 0 or 1)
 *   rob|item|item|price|claims|cash|fights|weapon   the same, but the buyer is a robber (fights: 1 if they shoot
 *                            when you pull a gun, 0 if they run. weapon: which one, see guns.h)
 *   pay|shoots, refuse|shoots   the player's answer to the robber (shoots: 0 or 1)
 *   take|item|item           the script agrees that the robber got away with the car
 * "dealership7.rob" says how a robbery goes: gun (with the sum), focus (2: on the robber, 1: only facing them, 0: not), paid, shoot, leaves, ran, flees, kept, down
 * (with the cash you get back), away (waits for "take"), gone or failed. See rob.h.
 *   key|1 or key|2           press accept or back on the game's phone (keys.h)
 * "dealership7.meet" says how a meeting goes: set, none, here, hello (you are next to the buyer), alone, angry (the car was
 * crashed on the way) or lost.
 *   gps|item|item|which      buy a GPS tracker for a car (0 normal, 1 advanced, 2 advanced for normal), answered by "dealership7.result"
 *   hunt|item|item|model|model|face|outfit|friends|weapons|cash|parts   a stolen car was found: mark it on the map (hunt.h)
 *                            (weapons: the robber's + 16 * the friend's, see guns.h)
 *   unhunt                   it is no longer looked for
 *   back|model               the player got it back: put it in the garage, answered by "dealership7.result"
 *   dress|item|item|parts    that car still has to get the look of the stolen one (look.h)
 * "dealership7.hunt" says how a hunt goes: set, none, near, fight, cash, clear, away, won, towed, nocar or left.
 * "dealership7.dressed" is sent once a car has its look for good.
 *   look|item|item|1         a car that still has to become the standard version (0: not any more)
 * "dealership7.standard" is sent once that is done.
 *   wreck|item|item|count    how many wrecks a car has on record
 * "dealership7.wreck" is sent when a car gets one more.
 *   title|item|item|n        what is wrong with its title: 1 stolen off the street, 2 a buyer caught the lie, 3 both
 *   extra|item|item|body|body|n|parts   the upgrades a car was last seen with (upgrades.h): dollars of bodywork now and when it
 *                            was registered, then the other parts: n of now, the rest of then
 * "dealership7.extras" is sent when that changes.
 * "dealership7.street" is sent a few seconds after the player drives off in a car that is not theirs but could be sold.
 * "dealership7.registered" is sent when a car off the street becomes the player's (registered.h). No name: we can't sell it.
 * "dealership7.arrived" is sent once, when a used car first shows up.
 * Models and items are hexadecimal, prices are decimal. The script only shows
 * things. Every price and rule is checked again here. Included by plugin.c.
 */
#define EVENT_ASK "dealership7.ask"
#define MOST_BODYWORK 100000 /* dollars, more than any car can carry */

static char reply[32768];
static size_t reply_len;
static struct { char kind; uint32_t a, b; int64_t price; int claims, cash, fights, weapon; uint32_t c, d; int64_t worth; } wanted;
static signed char supplied[COUNT(PRICES)]; /* 1 yes, 0 no */
static int supply_known;

static void put(const char *s)
{
    while (*s && reply_len + 1 < sizeof reply) reply[reply_len++] = *s++;
    reply[reply_len] = 0;
}

static void put_number(int64_t n)
{
    char out[24];
    int i = 23;
    if (n < 0) { put("-"); n = -n; }
    out[i] = 0;
    do { out[--i] = (char)('0' + n % 10); n /= 10; } while (n && i);
    put(out + i);
}

static void put_hex(uint32_t n)
{
    Line l = {{0}, 0};
    add_hex(&l, n);
    put(l.text);
}

static void emit(const char *name)
{
    if (host->emit_event(host->ctx, view(name), view(reply), VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF) != VISE_OK)
        say(VISE_LOG_ERROR, "FAIL could not answer the phone store");
}

/* Our texts never hold quotes or backslashes, so they fit in JSON as they are. */
static void put_item(uint32_t a, uint32_t b)
{
    put_hex(a);
    put("|");
    put_hex(b);
}

/* paid: money was taken, or a car removed, so the order is used up. */
static void send_result(int ok, const char *text, int paid)
{
    reply_len = 0;
    put(ok ? "{\"ok\":true,\"text\":\"" : "{\"ok\":false,\"text\":\"");
    put(text);
    put(paid ? "\",\"paid\":true,\"item\":\"" : "\",\"paid\":false,\"item\":\"");
    put_item(bought.w[2], bought.w[3]);
    put("\"");
    if (ok && cash_after >= 0) { put(",\"cash\":"); put_number(cash_after); }
    cash_after = -1;
    if (traded) put(",\"traded\":true");
    traded = 0;
    put("}");
    emit("dealership7.result");
}

static void send_rob(const char *state, int64_t sum, int can, const char *text)
{
    reply_len = 0;
    put("{\"state\":\"");
    put(state);
    put("\",\"item\":\"");
    put_item(rob.a, rob.b);
    put("\",\"sum\":");
    put_number(sum);
    put(can ? ",\"can\":true,\"text\":\"" : ",\"can\":false,\"text\":\"");
    put(text);
    if (state[0] == 'g' && state[1] == 'o') { /* gone: all the script needs to let the player find it again */
        put("\",\"id\":\"");
        put_hex(car_price->id);
        put("\",\"model\":\"");
        put_item((uint32_t)(rob.car.model >> 32), (uint32_t)rob.car.model);
        put("\",\"face\":\"");
        put_hex((uint32_t)rob.face);
        put("\",\"outfit\":\"");
        put_hex(rob.outfit);
        put("\",\"weapon\":\"");
        put_hex((uint32_t)rob.weapon); /* not always the one asked for */
        put("\",\"parts\":\"");
        for (int i = 0; i < rob.look.n; i++) put_hex(rob.look.parts[i]);
    }
    put("\"}");
    emit("dealership7.rob");
}

/* The player got into a car, or out, while a buyer waits: state as in ride.h. name: of theirs, if it is the wrong one. */
static void send_ride(int state, const char *name)
{
    reply_len = 0;
    put("{\"state\":");
    put_number(state);
    put(",\"item\":\"");
    put_item(meet.a, meet.b);
    put("\",\"name\":\"");
    put(name);
    put("\"}");
    emit("dealership7.ride");
}

/* What dealers.h saw: "seen" with the number of cars, "car" with the one next to the player, its price and whether it
 * is for sale here, or "none" when the player walks away from it. */
static void send_dealer(const char *state, const char *name, const Price *car, int number, int sale, const Used *used, int day, int slot)
{
    reply_len = 0;
    put("{\"state\":\"");
    put(state);
    put("\",\"name\":\"");
    put(name);
    put("\",\"car\":\"");
    put(car ? car->name : "");
    put("\",\"id\":\"");
    put_hex(car ? car->id : 0);
    put(sale ? "\",\"sale\":true" : "\",\"sale\":false");
    put(",\"number\":");
    put_number(used ? used->price + used->extra : car ? car->price : number);
    if (used) {
        put(",\"used\":true,\"day\":");
        put_number(day);
        put(",\"slot\":");
        put_number(slot);
        put(",\"miles\":");
        put_number(used->miles);
        put(",\"shown\":");
        put_number(used->shown);
        put(used->rebuilt ? ",\"rebuilt\":true" : ",\"rebuilt\":false");
    }
    if (my_trade && state[0] == 'c') { /* what the player came in, and could trade in */
        put(",\"mine\":\"");
        put_item(my_old->item_a, my_old->item_b);
        put("\",\"old\":\"");
        put(price_of(my_old->id)->name);
        put("\",\"worth\":");
        put_number(my_trade);
        put(",\"extra\":");
        put_number(upgrades_worth(my_old->item_a, my_old->item_b, 0));
        if (!shop_car(my_old)) put(",\"story\":true");
    }
    put("}");
    emit("dealership7.dealer");
}

static void send_extras(const Extras *e)
{
    reply_len = 0;
    put("{\"item\":\"");
    put_item(e->a, e->b);
    put("\",\"body\":");
    put_number(e->now.body);
    put(",\"had\":");
    put_number(e->had.body);
    put(",\"n\":");
    put_number(e->now.n);
    put(",\"parts\":\"");
    for (int i = 0; i < e->now.n; i++) put_hex(UPGRADES[e->now.rows[i]].part);
    for (int i = 0; i < e->had.n; i++) put_hex(UPGRADES[e->had.rows[i]].part);
    put("\"}");
    emit("dealership7.extras");
}

/* For the script's list: kind:level:shop price, with a comma between. */
static void put_upgrades(const Upgrades *u)
{
    for (int i = 0; i < u->n; i++) {
        if (i) put(",");
        put_number(UPGRADES[u->rows[i]].kind);
        put(":");
        put_number(UPGRADES[u->rows[i]].level);
        put(":");
        put_number(shop_price(u->rows[i]));
    }
    if (!u->body) return;
    put(u->n ? ",9:0:" : "9:0:");
    put_number(u->body);
}

/* A trade can't go on yet. */
static void send_trade(const char *why)
{
    reply_len = 0;
    put("{\"text\":\"");
    put(why);
    put("\"}");
    emit("dealership7.trade");
}

/* The game is done with the sold car, so another one can be called. */
static void send_free(void)
{
    reply_len = 0;
    put("{\"free\":true}");
    emit("dealership7.free");
}

static void send_arrived(uint32_t a, uint32_t b, const Used *u, int engine, int body)
{
    reply_len = 0;
    put("{\"item\":\"");
    put_item(a, b);
    put("\",\"name\":\"");
    put(u->car->name);
    put("\",\"engine\":");
    put_number(engine);
    put(",\"body\":");
    put_number(body);
    put(u->as_is ? ",\"as_is\":true" : ",\"as_is\":false");
    put(u->hidden ? ",\"hidden\":true" : ",\"hidden\":false");
    put(u->stolen ? ",\"stolen\":true}" : ",\"stolen\":false}");
    emit("dealership7.arrived");
}

static void send_dressed(uint32_t a, uint32_t b)
{
    reply_len = 0;
    put("{\"item\":\"");
    put_item(a, b);
    put("\"}");
    emit("dealership7.dressed");
}

static void send_hunt(const char *state, const char *text, int meters)
{
    reply_len = 0;
    put("{\"state\":\"");
    put(state);
    put("\",\"item\":\"");
    put_item(hunt.what.a, hunt.what.b);
    put("\",\"text\":\"");
    put(text);
    put("\",\"meters\":");
    put_number(meters);
    put(",\"mark\":"); /* on the map: the script gives it a name */
    put_number(hunt.blip);
    put("}");
    emit("dealership7.hunt");
}

/* The player has been driving a car off the street that could be sold. */
static void send_street(void)
{
    reply_len = 0;
    put("{\"sell\":true}");
    emit("dealership7.street");
}

/* car: 0 if it is none we can sell. */
static void send_registered(const Car *item, const Price *car, int never)
{
    reply_len = 0;
    put("{\"item\":\"");
    put_item(item->item_a, item->item_b);
    put("\",\"name\":\"");
    put(car ? car->name : "");
    put(never ? "\",\"never\":true}" : "\"}");
    emit("dealership7.registered");
}

static void send_standard(uint32_t a, uint32_t b, uint32_t now)
{
    reply_len = 0;
    put("{\"item\":\"");
    put_item(a, b);
    put("\"");
    if (now) {
        Line l = {{0}, 0};
        add_hex(&l, now);
        put(",\"now\":\"");
        put(l.text);
        put("\"");
    }
    put("}");
    emit("dealership7.standard");
}

/* fair: the new fair price without and with "clean title", for a buyer who is waiting. */
static void send_wreck(uint32_t a, uint32_t b, const Price *car, int count)
{
    Car item = {0};
    item.item_a = a;
    item.item_b = b;
    reply_len = 0;
    put("{\"item\":\"");
    put_item(a, b);
    put("\",\"name\":\"");
    put(car->name);
    put("\",\"count\":");
    put_number(count);
    put(",\"fair\":[");
    put_number(fair_price(&item, car, 0));
    put(",");
    put_number(fair_price(&item, car, CLEAN_TITLE));
    put("]}");
    emit("dealership7.wreck");
}

static void send_meet(const char *state, const char *text, int meters)
{
    reply_len = 0;
    put("{\"state\":\"");
    put(state);
    put("\",\"item\":\"");
    put_item(meet.a, meet.b);
    put("\",\"text\":\"");
    put(text);
    put("\",\"meters\":");
    put_number(meters);
    put(",\"mark\":");
    put_number(meet.blip);
    put("}");
    emit("dealership7.meet");
}

/* For the log: what the game asks for a car it won't supply. */
static void why_not(const Price *car)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = car->id;
    uint32_t n = look_up(COST_COUNT, &c) ? (uint32_t)c.returns[0] : 0;
    Line l = {{0}, 0};
    add(&l, "STORE can't supply ");
    add(&l, car->name);
    add(&l, ", ways to pay ");
    add_number(&l, (int)n);
    for (uint32_t i = 0; i < n && i < 4; i++) {
        _Alignas(16) uint64_t out[64] = {0};
        vise_native_ctx_v1 k = {0};
        k.arg_count = 5;
        k.args[0] = car->id;
        k.args[1] = i;
        k.args[2] = address(out);
        if (!look_up(COST_BY_INDEX, &k) || !(k.returns[0] & 0xff)) continue;
        add(&l, " ");
        add_hex(&l, (uint32_t)out[0]);
    }
    failed = 0;
    say(VISE_LOG_INFO, l.text);
}

/* Asks the game once per session which cars it can supply. */
static void find_supply(void)
{
    int n = 0;
    if (supply_known) return;
    failed = 0;
    for (size_t i = 0; i < COUNT(PRICES); i++) n += supplied[i] = (signed char)can_supply(PRICES[i].id);
    if (failed) return;
    supply_known = 1;
    Line l = {{0}, 0};
    add(&l, "STORE the game can supply ");
    add_number(&l, n);
    add(&l, " of ");
    add_number(&l, (int)COUNT(PRICES));
    add(&l, " vehicles we have prices for");
    say(VISE_LOG_INFO, l.text);
    for (size_t i = 0; i < COUNT(PRICES); i++) if (!supplied[i]) why_not(&PRICES[i]);
}

/* VISE drops a message with more than 512 values in it (1.21's list had about 590, so the store never opened).
 * So each car is one text here, with "|" between its parts, and the script takes them apart. All new cars share one text (16 KB at most). */
/* The car the player is sitting in comes first under Sell a Car (HoodRaticus). wrecks.h knows which one that is.
 * Returns whether there is one: then the script puts it first in My Listings too. */
static int put_first(uint32_t a, uint32_t b)
{
    for (int i = 0; (a || b) && i < car_count; i++) {
        if (cars[i].item_a != a || cars[i].item_b != b) continue;
        Car driven = cars[i];
        for (; i > 0; i--) cars[i] = cars[i - 1];
        cars[0] = driven;
        return can_sell(&driven) && price_of(driven.id);
    }
    return 0;
}

static int driven_first(void) { return ride.ours && put_first(ride.a, ride.b); }

static void send_list(void)
{
    uint32_t inventory;
    int comma = 0, driven = 0;
    reply_len = 0;
    /* The one that could be traded in right here, which comes first there (HoodRaticus). Asked before the list is made, because it
     * makes its own. */
    const Car *beside = 0, *any = 0;
    uint32_t near_a = 0, near_b = 0, any_a = 0, any_b = 0;
    int trades = near_cars(&beside, &any) != 0;
    reply_len = 0; /* it may have sent what it found on a car */
    if (any) { any_a = any->item_a; any_b = any->item_b; } /* first under Sell a Car (HoodRaticus), unless they sit in another one */
    if (trades) {
        near_a = beside->item_a;
        near_b = beside->item_b;
    }
    const char *why = collect(&inventory);
    if (!why && !normal_inventory(inventory)) why = "FAIL not your normal inventory. Finish the mission first";
    if (!why) { find_supply(); find_unseen(); put_first(any_a, any_b); driven = driven_first(); }
    int64_t bank = why ? 0 : bank_cash();
    int day = why ? 0 : today();
    if (!why && failed) why = "FAIL could not read your bank, the date or the car list";
    if (why) {
        say(VISE_LOG_ERROR, why);
        put("{\"why\":\"");
        put(why);
        put("\"}");
        emit("dealership7.list");
        return;
    }
    float me[4];
    int before_us = failed;
    int here = meet.on && meet.told && player_place(me) && meters_between(me, meet.spot) <= ARRIVED;
    failed = before_us;
    put(here ? "{\"here\":true," : "{"); /* at the buyer, so the app opens on that car */
    if (beside) { put("\"near\":\""); put_item(near_a, near_b); put("\","); }
    if (any_a || any_b) put("\"beside\":true,"); /* the first one to sell is the nearest one that is out */
    put(driven ? "\"driven\":true,\"bank\":" : "\"bank\":"); /* the first one to sell is the one they are sitting in */
    put_number(bank);
    put(",\"day\":");
    put_number(day);
    put(",\"rush\":");
    put_number(RUSH_FEE);
    put(",\"buy\":\"");
    for (size_t i = 0; i < COUNT(PRICES); i++) {
        if (!supplied[i] || PRICES[i].kind == DEALER_ONLY) continue;
        if (comma++) put(";");
        put_hex(PRICES[i].id);
        put("|");
        put(PRICES[i].name);
        put("|");
        put_number(PRICES[i].price);
        put("|");
        put_number(PRICES[i].type);
    }
    /* slot, name, price, miles, condition, rebuilt, papers later, as is, upgrades of a special edition */
    put("\",\"used\":[");
    comma = 0;
    for (int slot = 0; slot < USED_SLOTS; slot++) {
        Used u = used_car(day, slot);
        if (!supplied[u.car - PRICES]) continue;
        put(comma++ ? ",\"" : "\"");
        put_number(slot);
        put("|");
        put(u.car->name);
        put("|");
        put_number(u.price + u.extra);
        put("|");
        put_number(u.miles);
        put("|");
        put_number(u.shown);
        put(u.rebuilt ? "|1" : "|0");
        put(u.late_papers ? "|1" : "|0");
        put(u.as_is ? "|1|" : "|0|");
        if (u.edition) { Upgrades on = edition_upgrades(u.edition - 1); put_upgrades(&on); }
        put("\"");
    }
    put("],\"sell\":[");
    comma = 0;
    /* item (that is two parts), name, price, in a garage, wrecks, price cut, fair prices, best price, title, worth in a trade,
     * what the upgrades add at a dealer and with a buyer, upgrades */
    for (int i = 0; i < car_count; i++) {
        const Price *car = price_of(cars[i].id);
        if (!car || !can_sell(&cars[i])) continue;
        put(comma++ ? ",\"" : "\"");
        put_item(cars[i].item_a, cars[i].item_b);
        put("|");
        put(car->name);
        put("|");
        put_number(sale_price(&cars[i], car));
        put(cars[i].parked ? "|1|" : "|0|");
        int count = wrecks_of(cars[i].item_a, cars[i].item_b);
        put_number(count);
        put("|");
        put_number(wreck_cut(count));
        /* The fair price for each set of claims, 0 if they aren't true. Then the most
         * a car bought new can bring, and what is wrong with the title. */
        for (int claims = 0; claims < 8; claims++) {
            put(claims ? "," : "|");
            put_number(fair_price(&cars[i], car, claims));
        }
        Worth w = worth_of(&cars[i], car);
        put("|");
        int64_t buyer = upgrades_worth(cars[i].item_a, cars[i].item_b, 1);
        put_number(w.used ? 0 : w.value + buyer);
        put(title_of(cars[i].item_a, cars[i].item_b) & UNSEEN ? "|Found|" : w.street ? "|Street|" : !shop_car(&cars[i]) ? "|Story|" : w.seen && w.stolen ? "|Stolen|" : w.seen && w.rebuilt ? "|Rebuilt|" : "|Clean|");
        put_number(trade_price(&cars[i], car));
        put("|");
        put_number(upgrades_worth(cars[i].item_a, cars[i].item_b, 0));
        put("|");
        put_number(buyer);
        put("|");
        Upgrades on = upgrades_on(cars[i].item_a, cars[i].item_b);
        put_upgrades(&on);
        put("\"");
    }
    put("]}");
    emit("dealership7.list");
}

/* Reads "|" and a number of at most `most` digits. Returns 0 if it isn't there. */
static int long_field(const char **at, const char *end, int base, uint64_t *out, int most)
{
    const char *p = *at;
    int digits = 0;
    *out = 0;
    if (p == end || *p++ != '|') return 0;
    for (; p < end; p++, digits++) {
        int d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 : 99;
        if (d >= base) break;
        if (digits == most) return 0;
        *out = *out * (uint64_t)base + (uint64_t)d;
    }
    *at = p;
    return digits > 0;
}

static int field(const char **at, const char *end, int base, uint64_t *out) { return long_field(at, end, base, out, 9); }

static int starts(const char **at, const char *end, const char *word)
{
    const char *p = *at;
    while (*word) if (p == end || *p++ != *word++) return 0;
    *at = p;
    return 1;
}

/* Reads "|" and a car's parts, 8 letters each, up to the end. None at all is fine. */
static int parts_field(const char **at, const char *end, Outfit *out)
{
    const char *p = *at;
    out->n = 0;
    if (p == end || *p++ != '|' || (end - p) % 8 || (end - p) / 8 > MOST_KEPT) return 0;
    for (; p < end; p += 8) {
        uint32_t part = 0;
        for (int i = 0; i < 8; i++) {
            int d = p[i] >= '0' && p[i] <= '9' ? p[i] - '0' : p[i] >= 'a' && p[i] <= 'f' ? p[i] - 'a' + 10 : 99;
            if (d > 15) return 0;
            part = part << 4 | (uint32_t)d;
        }
        out->parts[out->n++] = part;
    }
    *at = p;
    return 1;
}

/* What the save says about a car's upgrades. */
static int read_extras(uint32_t a, uint32_t b, const char **p, const char *end)
{
    static Outfit parts;
    uint64_t body, had, n;
    Upgrades u[2] = {{0, {0}, 0}, {0, {0}, 0}};
    if (!field(p, end, 10, &body) || !field(p, end, 10, &had) || !field(p, end, 10, &n) || !parts_field(p, end, &parts) || *p != end) return 0;
    if (body > MOST_BODYWORK || had > MOST_BODYWORK || n > (uint64_t)parts.n) return 0;
    for (int i = 0; i < parts.n; i++) {
        int row = upgrade_row(parts.parts[i]);
        if (row >= 0 && UPGRADES[row].kind != BODYWORK) add_upgrade(&u[i >= (int)n], row);
    }
    u[0].body = (int)body;
    u[1].body = (int)had;
    set_extras(a, b, &u[0], &u[1]);
    return 1;
}

/* A stolen car that was found. */
static int read_hunt(const char **p, const char *end)
{
    static Stolen s;
    uint64_t v[9];
    for (int i = 0; i < 8; i++) if (!field(p, end, 16, &v[i]) || v[i] >> 32) return 0;
    if (!field(p, end, 10, &v[8]) || v[4] >= COUNT(BUYERS) || v[6] >= GANG || v[7] >> 4 * GANG || v[8] > MOST_SUM || !(v[2] | v[3])) return 0;
    for (int i = 0; i < GANG; i++) if ((v[7] >> 4 * i & 15) >= COUNT(WEAPONS)) return 0;
    if (!parts_field(p, end, &s.look)) return 0;
    s.a = (uint32_t)v[0];
    s.b = (uint32_t)v[1];
    s.model = v[2] << 32 | v[3];
    s.face = (int)v[4];
    s.outfit = (uint32_t)v[5];
    s.friends = (int)v[6];
    for (int i = 0; i < GANG; i++) s.weapons[i] = (int)(v[7] >> 4 * i & 15);
    s.cash = (int64_t)v[8];
    hunt_ask = s;
    return 1;
}

/* Only leaves a note for on_tick. The text arrives in quotes. */
static void VISE_CALL on_ask(void *user, vise_str_view_t name, vise_str_view_t text)
{
    (void)user; (void)name;
    if (!text.data || text.len < 3 || text.data[0] != '"' || text.data[text.len - 1] != '"') return;
    const char *p = text.data + 1, *end = text.data + text.len - 1;
    uint64_t a = 0, b = 0, price = 0, worn = 0, claims = 0, fights = 0, weapon = 0;
    uint64_t worth = 0, c = 0, d = 0;
    char kind = 0;
    static Outfit dressed;
    if (starts(&p, end, "list")) kind = 'l';
    else if (starts(&p, end, "swap") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &worth) && field(&p, end, 16, &c)
             && field(&p, end, 10, &price)) kind = 'S';
    else if (starts(&p, end, "lotswap") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &worth) && field(&p, end, 10, &c)
             && field(&p, end, 10, &d) && field(&p, end, 10, &price)) kind = 'U';
    else if (starts(&p, end, "extra")) {
        if (field(&p, end, 16, &a) && field(&p, end, 16, &b) && !(a >> 32) && !(b >> 32)) read_extras((uint32_t)a, (uint32_t)b, &p, end);
        return;
    }
    else if (starts(&p, end, "buy") && field(&p, end, 16, &a) && field(&p, end, 10, &price)) kind = 'b';
    else if (starts(&p, end, "sell") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price)) kind = 's';
    else if (starts(&p, end, "used") && field(&p, end, 10, &a) && field(&p, end, 10, &b) && field(&p, end, 10, &price)) kind = 'u';
    else if (starts(&p, end, "forget")) kind = 'f';
    else if (starts(&p, end, "car") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && long_field(&p, end, 10, &price, 14)
             && field(&p, end, 10, &worn)) {
        /* car|item|item|day and slot as one number|worn */
        kind = 'c';
    }
    else if (starts(&p, end, "quick") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price)
             && field(&p, end, 10, &claims) && (claims & NO_MEETING) && claims < 8) kind = 'q'; /* a buyer answered the ad */
    else if (starts(&p, end, "hand") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price)
             && field(&p, end, 10, &claims) && claims < 4 && field(&p, end, 10, &worn) && worn < 2) kind = 'h';
    else if (starts(&p, end, "rob") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price)
             && field(&p, end, 10, &claims) && claims < 4 && field(&p, end, 10, &worn) && worn < 2
             && field(&p, end, 10, &fights) && fights < 2 && field(&p, end, 10, &weapon) && weapon < COUNT(WEAPONS)) kind = 'r';
    else if (starts(&p, end, "take") && field(&p, end, 16, &a) && field(&p, end, 16, &b)) kind = 't';
    else if (starts(&p, end, "pay") && field(&p, end, 10, &a) && a < 2) kind = 'y';
    else if (starts(&p, end, "refuse") && field(&p, end, 10, &a) && a < 2) kind = 'n';
    else if (starts(&p, end, "gps") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price) && price < 3) kind = 'g';
    else if (starts(&p, end, "back") && field(&p, end, 16, &a)) kind = 'a';
    else if (starts(&p, end, "hunt") && read_hunt(&p, end)) kind = 'j';
    else if (starts(&p, end, "unhunt")) kind = 'z';
    else if (starts(&p, end, "dress") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && parts_field(&p, end, &dressed)) kind = 'd';
    else if (starts(&p, end, "meet") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && (p == end || field(&p, end, 10, &price)) && price <= ALLEY) kind = 'm';
    else if (starts(&p, end, "unmeet")) kind = 'x';
    else if (starts(&p, end, "wreck") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price)) kind = 'w';
    else if (starts(&p, end, "look") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price) && price < 2
             && (p == end || field(&p, end, 16, &worn)) && !(worn >> 32)) kind = 'v'; /* and its parts as the standard version */
    else if (starts(&p, end, "title") && field(&p, end, 16, &a) && field(&p, end, 16, &b) && field(&p, end, 10, &price)
             && price <= (FROM_STREET | CAUGHT)) kind = 'i'; /* what is wrong with its title */
    else if (starts(&p, end, "key") && field(&p, end, 10, &a) && (a == 1 || a == 2)) kind = 'k';
    if (!kind || p != end || a >> 32 || b >> 32 || c >> 32) return;
    if (kind == 'k') { __atomic_store_n(&key_wanted, (int32_t)a, __ATOMIC_RELEASE); return; }
    if (kind == 'y' || kind == 'n') { __atomic_store_n(&rob_answer, (int32_t)a + (kind == 'y' ? 1 : 3), __ATOMIC_RELEASE); return; }
    if (kind == 'j' || kind == 'z') { if (p == end) __atomic_store_n(&hunt_asked, kind == 'j' ? 1 : 2, __ATOMIC_RELEASE); return; }
    if (kind == 'd') { add_job((uint32_t)a, (uint32_t)b, &dressed); return; }
    if (kind == 'x' || kind == 'f') {
        if (wanted.kind == 'm' || wanted.kind == 't' || wanted.kind == 'r') wanted.kind = 0;
        if (kind == 'f') { __atomic_store_n(&rob_cancel, 1, __ATOMIC_RELEASE); __atomic_store_n(&hunt_asked, 3, __ATOMIC_RELEASE); __atomic_store_n(&visit_over, 1, __ATOMIC_RELEASE); drop_jobs(); }
        __atomic_store_n(&meet_cancel, kind == 'x' ? 2 : 1, __ATOMIC_RELEASE);
    }
    if (kind == 'x') return;
    if (kind == 'f') { history_count = wrecked_count = waiting_looks = title_count = street_count = extras_count = last_drive.in = 0; story_group = 0; return; }
    if (kind == 'i') { set_title((uint32_t)a, (uint32_t)b, (int)price); return; }
    if (kind == 'v') { set_look((uint32_t)a, (uint32_t)b, (int)price, (uint32_t)worn); return; }
    if (kind == 'w') { set_wrecks((uint32_t)a, (uint32_t)b, (int)price); return; }
    if (kind == 'c') {
        int low = (int)(price % 10000000), lot = low % 10 == 9;
        if (lot ? price / 10000000 > 0x7fffffff : price >= 1000000000) return;
        remember((uint32_t)a, (uint32_t)b, lot ? low / 10 : (int)(price / 10), lot ? (int)(price / 10000000) : (int)(price % 10), worn > 2 ? 1 : (int)worn);
        return;
    }
    /* Nothing replaces a deal that is waiting to start. */
    if (wanted.kind && wanted.kind != 'l') return;
    wanted.kind = kind;
    wanted.a = (uint32_t)a;
    wanted.b = (uint32_t)b;
    wanted.price = (int64_t)price;
    wanted.claims = (int)claims;
    wanted.cash = (int)worn;
    wanted.fights = (int)fights;
    wanted.weapon = (int)weapon;
    wanted.worth = (int64_t)worth;
    wanted.c = (uint32_t)c;
    wanted.d = (uint32_t)d;
}

static void store_tick(void)
{
    char kind = wanted.kind;
    if (!kind) return;
    wanted.kind = 0;
    if (kind == 'l') {
        hud_time = HUD_SECONDS; /* our text would sit on the store's title */
        send_list();
        return;
    }
    if (kind == 't') { if (step == IDLE) robber_keeps(wanted.a, wanted.b); return; } /* rob.h asks again */
    if (rob.on) {
        static const char ROBBED[] = "Deal with the robber first";
        if (kind == 'm') send_meet("none", ROBBED, 0);
        else send_result(0, ROBBED, 0);
        return;
    }
    if (step != IDLE) { send_result(0, "Still finishing the last deal. Try again in a moment", 0); return; }
    if (kind == 'm') { start_meet(wanted.a, wanted.b, (int)wanted.price); return; }
    if (kind == 'r') { start_rob(wanted.a, wanted.b, wanted.price, wanted.claims, wanted.cash, wanted.fights, wanted.weapon); return; }
    if (kind == 'g') { start_gps(wanted.a, wanted.b, (int)wanted.price); return; }
    if (kind == 'a') { start_back(price_of(wanted.a)); return; }
    if (kind == 'S') { start_trade(wanted.a, wanted.b, wanted.worth, check_new(wanted.c, wanted.price), wanted.price); return; }
    if (kind == 'U') { start_trade(wanted.a, wanted.b, wanted.worth, check_used((int)wanted.c, (int)wanted.d, wanted.price), wanted.price); return; }
    if (kind == 'b') start_buy(check_new(wanted.a, wanted.price), wanted.price);
    else if (kind == 'u') start_buy(check_used((int)wanted.a, (int)wanted.b, wanted.price), wanted.price);
    else start_sell(wanted.a, wanted.b, wanted.price, kind == 's' ? TO_DEALER : wanted.claims, kind == 'h', wanted.cash);
}
