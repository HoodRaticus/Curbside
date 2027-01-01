/* Selling one car, chosen on the phone.
 *
 * A car bought with this mod or PandaMart can be sold, one stolen and registered (registered.h), and a few from the
 * story, never during a mission (is_story). The stores give a car a
 * serial worked out from its item ID, which story cars don't have. In Pay 'n' Spray's
 * order: the game lets go of the car (notes.h), then the item is removed, and only once it is
 * really gone from the car list is the money paid into the bank, through VISE's use of the
 * game's own bank transaction. The physical car is cleared away last.
 * copies.h checks that no copy comes back. No garage space is needed. Included by plugin.c after copies.h.
 *
 * _REMOVE_INVENTORY_ITEM_BY_GUID (3785B81DE362C478) only accepts weapons. The
 * function below takes any item.
 *
 * At a meeting (meet.h) the buyer can pay cash instead, and drives the car away.
 *
 * Only a car that is out of the garage is sold, with the player standing by it. Selling
 * two cars out of a garage left it unable to take any more until a restart, even from
 * a block away. Driving a car out makes the game free the space itself.
 */
#define REMOVE_ITEM 0x57630A15EAAA0AC4ull /* INVENTORY::_INVENTORY_USE_STACKABLE_ITEM */
#define REMOVE_TYPE 0x5c1d1191fbc36cf7ull /* the request type it insists on */
#define REMOVE_WHY  0x2580f5bbu /* a reason it accepts; some are refused */

static uint32_t remove_inventory;
static Car kept[MAX_CARS]; /* every car before the removal */
static int kept_count;
static Guid target;
static Body body;
static int64_t cash_before;
static int missing; /* checks in a row that did not find the item */
static int deleting;
static uint64_t note_at;
static uint32_t target_serial;
static int in_person, in_cash; /* handed to a buyer at a meeting, paid into the wallet */
static uint32_t target_icon;
static int64_t cash_after = -1; /* told to the phone after a cash sale */

#define ADD_CASH  0x5649534543415331ull /* VISE::_ADD_CASH: the new amount, or -1 */
#define WALLET    0x96F2DE61u
#define MOST_CASH 999999999

/* Adds to the money in the player's pocket. 0 only reads it. */
static int64_t wallet(int64_t n)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = WALLET;
    c.args[1] = (uint64_t)n;
    return look_up(ADD_CASH, &c) ? (int64_t)c.returns[0] : -1;
}

/* Bought with this mod or PandaMart. */
static int shop_car(const Car *car) { return car->serial == (car->item_b ^ SHOP_SERIAL); }

/* Those, a few story cars, and cars the player stole and registered. The script says which, but never one that looks like the story's. */
static int can_sell(const Car *car)
{
    if (shop_car(car)) return 1;
    if (car->serial && is_story(car->id, car->item_a)) return 1;
    return car->serial && car->item_a != story_group && price_of(car->id) && (title_of(car->item_a, car->item_b) & FROM_STREET);
}

/* If the game won't say, it counts as a mission. */
static int mission_runs(void)
{
    vise_native_ctx_v1 c = {0};
    int before_us = failed, told = look_up(0x5649534553544F02ull, &c); /* MISSION_RUNS in dealers.h */
    failed = before_us;
    return !told || (c.returns[0] & 0xff);
}

#define TO_DEALER -1
#define TO_TRADE  -2 /* trade.h */

/* A GPS tracker for one of the player's store cars. The script keeps which car has one.
 * which: 0 the normal one, 1 the advanced one, 2 the advanced one instead of the normal one it has. */
static void start_gps(uint32_t item_a, uint32_t item_b, int which)
{
    static const Guid none;
    static const int PRICE[] = {GPS_PRICE, GPS_ADVANCED, GPS_ADVANCED - GPS_PRICE};
    const Car *found = 0;
    charged = 0;
    bought = none;
    const char *why = collect(&plan.inventory);
    if (!why && !normal_inventory(plan.inventory)) why = "FAIL not your normal inventory. Finish the mission first";
    for (int i = 0; !why && i < car_count; i++) if (cars[i].item_a == item_a && cars[i].item_b == item_b) found = &cars[i];
    if (!why && (!found || !can_sell(found) || !price_of(found->id))) why = "FAIL that car can't have a tracker. Nothing was taken";
    bank_before = why ? 0 : bank_cash();
    if (!why && failed) why = "FAIL could not read your bank. Nothing was taken";
    if (!why && bank_before < PRICE[which]) why = "You can't afford a tracker. It is paid from your bank";
    if (why) { finish(0, why, "", ""); return; }
    car_price = price_of(found->id);
    amount = PRICE[which];
    gadget = 1;
    int64_t taken = bank_move(BANK_DEBIT, amount);
    charged = taken > 0;
    if (taken == amount) { next(PAYING); return; }
    finish(0, "FAIL the bank turned the payment down. Try again in a moment", "", "");
}
static void note_upgrades(uint32_t a, uint32_t b, uint32_t id, const Body *car, int registered); /* extras.h */
#define SELL_DISTANCE 20 /* meters */
#define TRADE_DISTANCE 100 /* a lot is big, and the player parks somewhere beside it */

/* Remembers every car, and returns the one asked for. */
static const Car *keep_list(uint32_t item_a, uint32_t item_b)
{
    const Car *found = 0;
    for (int i = 0; i < car_count; i++) {
        kept[i] = cars[i];
        if (cars[i].item_a == item_a && cars[i].item_b == item_b) found = &cars[i];
    }
    kept_count = car_count;
    return found;
}

/* Finds the car without changing anything. Returns 0, or why it can't be sold.
 * claims: what its ad says, TO_DEALER or TO_TRADE. person: at a meeting. cash: paid in cash. */
static const char *check_target(uint32_t item_a, uint32_t item_b, int64_t price, int claims, int person, int cash)
{
    const char *const FETCH = claims == TO_TRADE ? "Bring your old one here first" : "Stand next to it first";
    const char *why = collect(&remove_inventory);
    if (why) return why;
    if (!normal_inventory(remove_inventory)) return "FAIL not your normal inventory. Finish the mission first";
    if (too_many) return "FAIL too many vehicles to check safely. Nothing was sold";
    const Car *found;
    found = keep_list(item_a, item_b);
    if (!found) return "FAIL that car is no longer yours. Nothing was sold";
    if (!can_sell(found)) return "FAIL Curbside can't sell that car. Nothing was sold";
    if (!shop_car(found) && is_story(found->id, found->item_a) && mission_runs()) return "Finish your mission first. Then you can sell a story car";
    car_price = price_of(found->id);
    /* What is on it now counts, not what the phone last heard. */
    Body stands = {{0, 0}, 0, 0};
    if (car_price && !found->parked && find_body(remove_inventory, found->guid, &stands) && stands.entity)
        note_upgrades(item_a, item_b, found->id, &stands, 0);
    failed = 0;
    if (claims == TO_TRADE) {
        int64_t now = car_price ? trade_price(found, car_price) : 0;
        if (car_price && !now) return "Dealers don't take stolen cars";
        if (!now || price != now) return "FAIL the price changed. Nothing was sold";
    } else if (claims != TO_DEALER) {
        if (!car_price || !good_ask(found, car_price, claims, price)) return "FAIL the ad is out of date. Nothing was sold";
    } else if (!car_price || price != sale_price(found, car_price)) return "FAIL the price changed. Nothing was sold";
    if (person && !meeting_for(item_a, item_b)) return "Set a meeting with your buyer first";
    if (found->parked) return "Drive it out of the garage first";
    target = found->guid;
    target_serial = found->serial;
    if (!find_body(remove_inventory, target, &body)) return "FAIL could not check the cars around you. Nothing was sold";
    if (!body.entity) return FETCH;
    int away = meters_to(&body);
    if (away < 0) return "FAIL could not tell how far the car is. Nothing was sold";
    Line l = {{0}, 0};
    add(&l, "SELL the car is ");
    add_number(&l, away);
    add(&l, " meters away");
    if (trade.on != T_WAITING) say(VISE_LOG_INFO, l.text); /* that one is asked twice a second */
    if (away > (claims == TO_TRADE ? TRADE_DISTANCE : SELL_DISTANCE)) return FETCH;
    if (occupied(&body)) return "Nobody can be sitting in or on it";
    float car_at[4] = {0};
    if (!place_of(body.handle, car_at)) return "FAIL could not tell where the car is. Nothing was sold";
    if (person && (why = check_meeting(car_at))) return why;
    if (cash) {
        int64_t now = wallet(0);
        if (now < 0) return "FAIL could not read your cash. Take BuckMe instead. Nothing was sold";
        if (now + price > MOST_CASH) return "FAIL you can't carry that much cash. Take BuckMe instead. Nothing was sold";
    }
    bank_before = bank_cash();
    vise_native_ctx_v1 c = {0};
    if (!look_up(BANK_ROOM, &c) || failed || (int64_t)c.returns[0] < 0)
        return "FAIL could not read your bank. Nothing was sold";
    if ((int64_t)c.returns[0] < price) return "FAIL your bank has no room for that much. Nothing was sold";
    note_at = find_note_first(remove_inventory, target, target_serial, &body);
    if (!note_at) return "FAIL could not find the game's own note of that car. Nothing was sold";
    target_icon = icon_of(&body, car_at);
    return 0;
}

/* From here on the game has let go of the car, so a sale that stops halfway is not harmless. */
static void say_kept(const char *wrong)
{
    Line l = {{0}, 0};
    add(&l, wrong ? "SELL the game may bring the car back: " : "SELL the game let go of the car");
    if (wrong) add(&l, wrong);
    say(wrong ? VISE_LOG_ERROR : VISE_LOG_INFO, l.text);
}

/* Asks the game to take the item away. poll_removing watches what comes of it. */
static void send_removal(int watching)
{
    deal = &deals[deals_used++];
    deal->kind[2] = REMOVE_TYPE;
    deal->request[0] = address(deal->kind);
    deal->request[1] = REMOVE_WHY;
    deal->request[2] = pair(0, car_price->id);
    deal->request[3] = pair(target.w[0], target.w[1]);
    deal->request[4] = pair(target.w[2], target.w[3]);
    deal->request[5] = 1; /* how many */

    Line l = {{0}, 0};
    add(&l, stealing ? "ROB losing the " : "SELL the ");
    add(&l, car_price->name);
    add(&l, " for ");
    add_money(&l, amount);
    if (!watching)
        say(VISE_LOG_ERROR, "COPY could not note the cars around you, so no watch after this sale");
    next(REMOVING);
    uint32_t answer = send(REMOVE_ITEM, remove_inventory, deal->request);
    add(&l, ", the game answered ");
    add_hex(&l, answer);
    say(VISE_LOG_INFO, l.text);
    /* 0 means turned down. Still watch the car, in case it went anyway. */
}

/* Takes the car check_target found, and pays this much for it. Returns 0 if nothing was done. */
static int take_target(int64_t pays, int person, int cash)
{
    amount = pays;
    in_person = person;
    in_cash = cash;
    cash_after = -1;
    missing = 0;
    deleting = 0;
    after_sale.on = 0;
    int watching = copies_prepare(remove_inventory, &body, car_price->name);
    sale_who[0] = playing_now();
    const char *wrong = wipe_note(note_at, target, target_serial, &body);
    if (wrong == NOTE_GONE) return 0;
    failed = 0;
    say_kept(wrong);
    send_removal(watching);
    return 1;
}

static void start_sell(uint32_t item_a, uint32_t item_b, int64_t price, int claims, int person, int cash)
{
    charged = 0;
    if (deals_used == MAX_DEALS) { finish(0, "FAIL that is a lot of deals. Restart the game to make more", "", ""); return; }
    const char *why = check_target(item_a, item_b, price, claims, person, cash);
    if (why) { finish(0, why, "", ""); return; }
    if (!take_target(price, person, cash)) finish(0, "FAIL the game's own note of that car changed. Nothing was sold", "", "");
}

/* A robber got away with the car. The same as a sale, without money. The car may be too far off
 * to exist any more, and then the game may have dropped its note already. Ends in rob_finished. */
static void start_steal(uint32_t item_a, uint32_t item_b)
{
    static const Body NO_BODY;
    float car_at[4] = {0};
    stealing = 1;
    charged = 0;
    if (deals_used == MAX_DEALS) { finish(0, "FAIL too many deals. The car stays yours", "", ""); return; }
    const char *why = collect(&remove_inventory);
    if (!why && (!normal_inventory(remove_inventory) || too_many)) why = "FAIL could not check your cars. The car stays yours";
    const Car *found = why ? 0 : keep_list(item_a, item_b);
    if (!why && (!found || !can_sell(found))) why = "FAIL that car is not one that can be stolen";
    if (!why && found->parked) why = "FAIL the car is back in your garage";
    if (!why) car_price = price_of(found->id);
    if (!why && !car_price) why = "FAIL unknown model. The car stays yours";
    if (why) { finish(0, why, "", ""); return; }
    target = found->guid;
    target_serial = found->serial;
    if (!find_body(remove_inventory, target, &body)) { finish(0, "FAIL could not check the cars around you. The car stays yours", "", ""); return; }
    if (!body.entity) body = NO_BODY;
    note_at = find_note_first(remove_inventory, target, target_serial, body.entity ? &body : 0);
    if (body.entity && !note_at) { finish(0, "FAIL could not find the game's own note of that car. The car stays yours", "", ""); return; }
    amount = 0;
    in_person = in_cash = 0;
    cash_after = -1;
    missing = deleting = 0;
    after_sale.on = 0;
    watch.on = watch.model = 0;
    int watching = !body.entity || copies_prepare(remove_inventory, &body, car_price->name);
    target_icon = body.entity && place_of(body.handle, car_at) ? icon_of(&body, car_at) : 0;
    sale_who[0] = playing_now();
    const char *wrong = note_at ? wipe_note(note_at, target, target_serial, body.entity ? &body : 0) : 0;
    if (wrong == NOTE_GONE) { finish(0, "FAIL the game's own note of that car changed. The car stays yours", "", ""); return; }
    failed = 0;
    say_kept(wrong);
    send_removal(watching);
}

/* How many of the other cars are missing or changed. */
static int others_changed(void)
{
    int changed = 0;
    for (int i = 0; i < kept_count; i++) {
        if (same_guid(kept[i].guid, target)) continue;
        int same = 0;
        for (int k = 0; k < car_count; k++)
            same |= same_guid(cars[k].guid, kept[i].guid) && cars[k].serial == kept[i].serial;
        changed += !same;
    }
    return changed;
}

/* Pays for the car. Returns 1 only if the full price was accepted. Cash that is clearly
 * refused goes to the bank instead. If it is not clear, nothing is paid twice. */
static int pay(void)
{
    Line l = {{0}, 0};
    int64_t paid = 0;
    if (!amount) return 1; /* a trade: the whole worth went into the new car */
    if (in_cash) {
        cash_before = wallet(0);
        int64_t now = cash_before < 0 ? -1 : wallet(amount);
        if (now < 0) now = wallet(0);
        if (cash_before >= 0 && now == cash_before + amount) paid = amount;
        else if (now >= 0 && now == cash_before) in_cash = 0;
        else if (cash_before < 0) in_cash = 0; /* never asked for */
        if (!in_cash) say(VISE_LOG_ERROR, "SELL the cash was refused, paying into the bank");
    }
    if (!in_cash) paid = bank_move(BANK_CREDIT, amount);
    add(&l, in_cash ? "SELL the car is gone. The wallet accepted " : "SELL the car is gone. The bank accepted ");
    add_money(&l, paid);
    say(VISE_LOG_INFO, l.text);
    return paid == amount;
}

static void poll_removing(void)
{
    uint32_t inventory;
    int late = step_time >= STEP_SECONDS;
    if (collect(&inventory) || inventory != remove_inventory) {
        if (late) finish(0, "FAIL could not check the result. Don't save. Check My Vehicles", "", "");
        return;
    }
    int here = 0;
    for (int i = 0; i < car_count; i++) here |= same_guid(cars[i].guid, target);
    int changed = others_changed();
    /* Pay only after two checks in a row agree that it is gone. */
    missing = here || changed ? 0 : missing + 1;
    if (missing == 1) return;
    if (missing) {
        if (stealing || pay()) next(PAID);
        else finish(0, "FAIL the ", car_price->name, " is gone but you were not paid. Don't save. Load your backup");
        return;
    }
    if (!late) return; /* the list can take a moment to settle */
    scan(0);
    if (changed) finish(0, "FAIL another car changed too. Don't save. Load your backup", "", "");
    else finish(0, "FAIL the game did not remove the ", car_price->name, ". You were not paid. Don't save. Load your backup");
}

static void sold(const char *ending)
{
    copies_start();
    drop_blip(target_icon, "of the sold car");
    if (meeting_for(target.w[2], target.w[3])) meet_end(0);
    Line l = {{0}, 0};
    if (stealing) { finish(1, "OK the robber got away with the ", car_price->name, ""); return; }
    if (trade.on) {
        add(&l, " for the ");
        add(&l, trade.got->name);
        add(&l, ending);
        finish(1, "OK traded in the ", car_price->name, l.text);
        return;
    }
    add(&l, " for ");
    add_money(&l, amount);
    if (in_cash) { add(&l, " in cash"); play_cash_sound(amount); }
    add(&l, ending);
    finish(1, "OK sold the ", car_price->name, l.text);
}

/* The payment can take a moment to show up in the balance. */
static void poll_paid(void)
{
    failed = 0;
    int64_t now = in_cash ? wallet(0) : bank_cash();
    int paid = stealing || (!failed && now >= (in_cash ? cash_before : bank_before) + amount);
    if (!paid && step_time < STEP_SECONDS) return;
    if (in_cash) {
        Line w = {{0}, 0};
        add(&w, "SELL paid: cash before ");
        add_money(&w, cash_before);
        add(&w, ", now ");
        add_money(&w, now);
        say(VISE_LOG_INFO, w.text);
    } else if (!stealing) log_bank("SELL paid");
    scan(0);
    if (!paid) finish(0, "FAIL the ", car_price->name, " is gone but your money is not up by the full price. Check it");
    else {
        if (in_cash) cash_after = now;
        if (note_at) note_watch(note_at, target, target_serial);
        forget_last(target, target_serial);
        forget_icon(target_serial);
        if (note_at) out_later(note_at, target, target_serial);
        failed = 0;
        if (in_person && meet.state == STANDING && exists(meet.buyer) && !is_dead(meet.buyer) && same_body(&body) && !failed) {
            /* The buyer drives it away, so the watch must not take it for a copy. */
            if (!leave_alone(&body)) watch.model = 0;
            start_leaving(&body, in_cash);
            sold(". The buyer takes it away. Your other cars are unchanged");
        } else next(CLEARING);
    }
}

/* The money is settled by now, so nothing here can affect it. */
static void poll_clearing(void)
{
    static const char *const LEFT = ", but the car is still standing there. It is no longer yours";
    failed = 0;
    int there = body.entity && same_body(&body);
    if (failed) { sold(LEFT); return; }
    if (!there) {
        say(VISE_LOG_INFO, deleting ? "SELL the physical car is gone" : "SELL the game cleared the physical car itself");
        sold(" and cleared it away. Your other cars are unchanged");
        return;
    }
    if (!deleting) {
        if (step_time < 2) return; /* the game may clear it by itself */
        deleting = 1;
        const char *why = delete_body(&body);
        if (!why) return;
        Line l = {{0}, 0};
        add(&l, "SELL left the physical car alone: ");
        add(&l, why);
        say(VISE_LOG_ERROR, l.text);
    } else if (step_time < STEP_SECONDS) return;
    sold(LEFT);
}

static void poll_trade(void);

/* Makes no game calls unless a deal is under way. */
static void deal_tick(double dt)
{
    if (step == IDLE) return;
    step_time += dt;
    poll_time += dt;
    if (poll_time < (step == SWAPPING ? 0.5 : step >= REFUNDING ? 0.25 : 0.1)) return;
    poll_time = 0;
    if (step == SWAPPING) poll_trade();
    else if (step == REMOVING) poll_removing();
    else if (step == PAID) poll_paid();
    else if (step == CLEARING) poll_clearing();
    else poll_buy();
}
