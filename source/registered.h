/* A car off the street that becomes the player's: registered at Pay 'n' Spray.
 *
 * Recorded twice on 31 December 2026: before, the physical car is tied to no inventory, and the game has no extension
 * for it at all, so tie_of() fails (read in the running game: 528 of 529 vehicles). After, it is the very
 * same car (same handle), tied to the player's inventory and a normal item. So wrecks.h, which looks once a second at
 * what the player drives, hands over every car that is not the player's, and the last few are looked at again once a
 * second until they are. That only reads memory: no game calls until one is registered. The script keeps in the save
 * that the car is stolen. Cars the story gives have the storage's own group in their item ID (remove.h) and are left
 * alone. Included by plugin.c after street.h.
 */
enum { MOST_STREET = 4, REGISTER_TRIES = 30, HINT_AFTER = 5, HINT_AGAIN = 30, MOST_HINTS = 4 };
static struct { Body car; int tries, seen, told; } street_cars[MOST_STREET];
static int street_count;
static double street_wait;

static void drop_street(int i)
{
    for (street_count--; i < street_count; i++) street_cars[i] = street_cars[i + 1];
}

static uint32_t id_of_model(uint64_t key); /* dealers.h */
static void send_street(void);             /* store.h */

/* After a few seconds in a car that could be sold once it is registered: tell the script, which says so once per save. A few
 * times at most, because it may be busy. Not during a mission, and not in the player's own stolen car (hunt.h). */
static void street_hint(int i)
{
    int seen = ++street_cars[i].seen;
    const Body *car = &street_cars[i].car;
    if (seen % HINT_AGAIN != HINT_AFTER || street_cars[i].told >= MOST_HINTS) return;
    if (hunt.car.entity && hunt.car.handle[0] == car->handle[0] && hunt.car.handle[1] == car->handle[1]) return;
    uint32_t id = id_of_model(car->model);
    if (!id || !price_of(id) || mission_runs()) return;
    street_cars[i].told++;
    send_street();
}

/* The player drives this car, and it is none of theirs. Called about once a second. */
static void street_seen(const uint64_t handle[2])
{
    uint32_t tie[6];
    Body car = {{handle[0], handle[1]}, entity_of(handle), 0};
    if (!car.entity || (tie_of(car.entity, tie) && normal_inventory(tie[0]))) return;
    car.model = model_of(car.entity);
    for (int i = 0; i < street_count; i++)
        if (street_cars[i].car.handle[0] == handle[0] && street_cars[i].car.handle[1] == handle[1]) { street_hint(i); return; }
    if (street_count == MOST_STREET) drop_street(0);
    street_cars[street_count].car = car;
    street_cars[street_count].seen = street_cars[street_count].told = 0;
    street_cars[street_count++].tries = 0;
    say(VISE_LOG_INFO, "STREET you drive a car that is not yours. Watching whether you register it");
}

#include "never_keys.h"
static void send_registered(const Car *item, const Price *car, int never); /* store.h */

/* Buses, police, army and rescue vehicles and aircraft: Curbside will never sell those. Anything else may come. */
static int never_sold(uint64_t model)
{
    for (size_t i = 0; i < COUNT(NEVER_KEYS); i++) if (NEVER_KEYS[i] == model) return 1;
    return 0;
}

/* Returns 1 when done with this car. */
static int registered_look(const Body *body, int *tries)
{
    uint32_t tie[6], inventory;
    if (entity_of(body->handle) != body->entity || model_of(body->entity) != body->model) {
        say(VISE_LOG_INFO, "STREET the car you drove is gone, and was not yours yet");
        return 1;
    }
    if (!tie_of(body->entity, tie) || !normal_inventory(tie[0]) || step != IDLE || wear.busy || rob.on) return 0;
    Guid guid = {{tie[3], tie[2], tie[5], tie[4]}}; /* the same order as in find_body */
    if (++*tries > REGISTER_TRIES) {
        say(VISE_LOG_INFO, "STREET a car became yours, but is not on the list of your cars");
        return 1;
    }
    if (collect(&inventory) || inventory != tie[0]) return 0;
    for (int i = 0; i < car_count; i++) {
        if (!same_guid(cars[i].guid, guid)) continue;
        if (!cars[i].serial || shop_car(&cars[i]) || cars[i].item_a == story_group) {
            say(VISE_LOG_INFO, "STREET a car became yours, but not by registering it:");
            log_car(&cars[i]);
            return 1;
        }
        const Price *car = price_of(cars[i].id);
        Line l = {{0}, 0};
        add(&l, "REGISTERED a car off the street: ");
        add(&l, car ? car->name : "not one we have a price for, model ");
        if (!car) add_hex(&l, cars[i].id);
        say(VISE_LOG_INFO, l.text);
        set_title(cars[i].item_a, cars[i].item_b, FROM_STREET);
        note_upgrades(cars[i].item_a, cars[i].item_b, cars[i].id, body, 1);
        send_registered(&cars[i], can_sell(&cars[i]) ? car : 0, !car && never_sold(body->model));
        return 1;
    }
    return 0;
}

static void street_log(const char *what, const Car *car)
{
    say(VISE_LOG_INFO, what);
    if (car) log_car(car);
}

/* cars[] has just been filled. A car that no store sold and the story did not give must have been registered, for example
 * before this mod was installed, or one that another mod brought. The script asks the player before it is sold: on another
 * save the rule for story cars could be wrong, so their models stay out. */
static void find_unseen(void)
{
    for (int i = 0; i < car_count; i++) {
        const Car *c = &cars[i];
        const Price *price = price_of(c->id);
        if (!c->serial || !price || shop_car(c) || !story_group || c->item_a == story_group || is_story(c->id, story_group)) continue;
        if (title_of(c->item_a, c->item_b) & FROM_STREET) continue;
        set_title(c->item_a, c->item_b, title_of(c->item_a, c->item_b) | FROM_STREET | UNSEEN);
        street_log("REGISTERED without us seeing it:", c);
    }
}

static void registered_tick(double dt)
{
    if (!street_count) return;
    street_wait += dt;
    if (street_wait < 1) return;
    street_wait = 0;
    for (int i = street_count - 1; i >= 0; i--)
        if (registered_look(&street_cars[i].car, &street_cars[i].tries)) drop_street(i);
}
