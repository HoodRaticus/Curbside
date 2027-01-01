/* Test 8: accident history.
 *
 * While the player drives a car bought in a store, its speed and condition are read
 * four times a second. Losing 5 m/s (11 mph) between two looks, with damage to show
 * for it, is a wreck. It was 8 at first, which missed crashes (HoodRaticus, 30 December 2026). Recorded then:
 * braking as hard as it goes 3.8 to 4.4 a look (at most 15 a second), taps at 10 to 14 mph 2.9 to 3.5, hitting a wall
 * at 20 mph and more 8.1 to 13.2. Shown by src/recorder/read_crash_watch.py. A cutscene that
 * stops the car does no damage. On foot, or in any other car, the only work is one
 * check a second of what the player is driving.
 *
 * The count belongs to the item ID, so it stays with the car through repairs and new
 * deliveries. The phone script keeps it in the story save. Included by plugin.c.
 */
#define DRIVING    0xE5D157829F6B52FEull /* GET_VEHICLE_PED_IS_USING */
#define VELOCITY   0x27306B56B7FA2D4Eull

#define LOOK_IDLE    1.0  /* seconds */
#define LOOK_DRIVING 0.25
#define LOOK_TOO_OLD 0.6  /* after a stutter or pause the last speed means nothing */
#define WRECK_LOSS   5.0f /* meters per second between two looks */
#define BRAKES       18.0f /* meters per second, each second: no brakes are that good. For looks further apart */
#define DAMAGE_TIME  1.0  /* damage can show a moment after the hit */
#define SAME_WRECK   5.0  /* seconds: bouncing off a second wall is the same accident */
#define BODY_HIT     10   /* percent of the body gone within a second is a wreck too (HoodRaticus, 30 December 2026): scrapes, side hits */
#define JOLT         2.0f /* but only with a sudden change of speed, so bullets are no wreck */
#define BODY_LOOKS   4
#define MAX_WRECKED  64
#define MOST_WRECKS  99

typedef struct { uint32_t a, b; int count; } Wrecked;
static Wrecked wrecked[MAX_WRECKED];
static int wrecked_count;

static struct {
    int ours, known;
    double time, quiet, waiting; /* waiting: a hit that has not shown damage yet */
    float speed, lost;
    int whole, whole_before, whole_at_hit; /* engine + body, percent */
    int body[BODY_LOOKS], bodies; /* the last looks, about a second */
    double jolt;
    Body car;
    uint32_t a, b;
    const Price *price;
} ride;

static int in_vehicle; /* any vehicle, at the last look */

static int wrecks_of(uint32_t a, uint32_t b)
{
    for (int i = 0; i < wrecked_count; i++) if (wrecked[i].a == a && wrecked[i].b == b) return wrecked[i].count;
    return 0;
}

static void set_wrecks(uint32_t a, uint32_t b, int count)
{
    if (count > MOST_WRECKS) count = MOST_WRECKS;
    int i = 0;
    while (i < wrecked_count && (wrecked[i].a != a || wrecked[i].b != b)) i++;
    if (i == MAX_WRECKED) return;
    if (i == wrecked_count) wrecked_count++;
    Wrecked w = {a, b, count};
    wrecked[i] = w;
}

/* Percent off the sale price: 10 for the first wreck, 5 for each one after, 25 at most. */
static int wreck_cut(int count) { return count <= 0 ? 0 : count >= 4 ? 25 : 5 + 5 * count; }

static void send_wreck(uint32_t a, uint32_t b, const Price *car, int count);
static void upset_buyer(uint32_t a, uint32_t b);
static void street_seen(const uint64_t handle[2]); /* registered.h */

/* Cars the story gives the player that Pay 'n' Spray buys too (HoodRaticus looked, 31 December 2026). Any other story car
 * is never for sale here, because the story could still need it. What they share is the storage's own group. */
static int is_story(uint32_t model, uint32_t item_a)
{
    static const uint32_t CARS[] = {0x35aa3a7c, 0xca1cb05d, 0x981cf7ea, 0x53700765, 0xa2b0b1d7}; /* coquette2, hustler, gauntlet4, kamacho, jugular */
    for (size_t i = 0; i < COUNT(CARS); i++) if (CARS[i] == model) return story_group && item_a == story_group;
    return 0;
}

/* Is this physical car one the player bought in a store, stole and registered, or got from the story? */
static int is_ours(const uint64_t handle[2])
{
    uint32_t number, tie[6], inventory;
    uint64_t record[14], entity = entity_of(handle);
    Item item;
    if (!entity || !safe_read(entity + 0x9c, &number, 4)) return 0;
    void *(*extension)(uint32_t) = (void *(*)(uint32_t))(uintptr_t)(image_base + VEHICLE_EXTENSION);
    uint64_t more = address(extension(number));
    if (!more || !safe_read(more + TIE, tie, sizeof tie) || !normal_inventory(tie[0])) return 0;
    if (open_inventory(&inventory) || inventory != tie[0]) return 0;
    Guid guid = {{tie[3], tie[2], tie[5], tie[4]}}; /* the same order as in find_body */
    if (!get_item(inventory, guid, &item) || !vehicle_record(inventory, guid, record)) return 0;
    if (!story_group) { /* no list was made yet in this save */
        Guid storage, properties;
        if (find_collections(inventory, &storage, &properties)) story_group = storage.w[2];
    }
    if ((uint32_t)(record[2] >> 32) != (guid.w[3] ^ SHOP_SERIAL) && !(title_of(guid.w[2], guid.w[3]) & FROM_STREET)
        && !is_story(item.id, guid.w[2])) return 0;
    ride.price = price_of(item.id);
    ride.a = guid.w[2];
    ride.b = guid.w[3];
    ride.car.entity = entity;
    ride.car.handle[0] = handle[0];
    ride.car.handle[1] = handle[1];
    return ride.price != 0;
}

/* Meters per second, squared: there is no square root without a C library. */
static float speed_squared(const Body *car)
{
    vise_native_ctx_v1 c = {0};
    union { uint64_t u[2]; float f[4]; } v;
    c.arg_count = 3;
    c.args[0] = car->handle[0];
    c.args[1] = car->handle[1];
    if (!look_up(VELOCITY, &c)) return 0;
    v.u[0] = c.returns[0];
    v.u[1] = c.returns[1];
    return v.f[0] * v.f[0] + v.f[1] * v.f[1] + v.f[2] * v.f[2];
}

static float root(float n)
{
    float r = n > 1 ? n : 1;
    if (!(n > 0 && n < 1e6f)) return 0; /* also catches a reading that is not a number */
    for (int i = 0; i < 20; i++) r = (r + n / r) / 2;
    return r;
}

static void add_wreck(void)
{
    int count = wrecks_of(ride.a, ride.b) + 1;
    set_wrecks(ride.a, ride.b, count);
    count = wrecks_of(ride.a, ride.b);
    Line l = {{0}, 0};
    add(&l, "WRECK ");
    add_number(&l, count);
    add(&l, " for the ");
    add(&l, ride.price->name);
    add(&l, ": lost ");
    add_number(&l, (int)(ride.lost + 0.5f));
    add(&l, " m/s, engine and body together ");
    add_number(&l, ride.whole_at_hit / 2);
    add(&l, "% before, ");
    add_number(&l, ride.whole / 2);
    add(&l, "% now");
    say(VISE_LOG_INFO, l.text);
    upset_buyer(ride.a, ride.b);
    if (count) send_wreck(ride.a, ride.b, ride.price, count);
}

/* Damage that was not counted: with the numbers, so a crash that is missed again can be looked into. */
static void small_hit(float speed, int whole)
{
    Line l = {{0}, 0};
    add(&l, "WRECK not counted: from ");
    add_number(&l, (int)(ride.speed + 0.5f));
    add(&l, " to ");
    add_number(&l, (int)(speed + 0.5f));
    add(&l, " m/s, engine and body together ");
    add_number(&l, ride.whole);
    add(&l, " before, ");
    add_number(&l, whole);
    add(&l, " now, of 200");
    say(VISE_LOG_INFO, l.text);
}

static void wreck_tick(double dt)
{
    ride.time += dt;
    if (ride.time < (ride.ours ? LOOK_DRIVING : LOOK_IDLE)) return;
    double gap = ride.time;
    ride.time = 0;
    if (ride.quiet > 0) ride.quiet -= gap;
    /* A deal is running, or a used car is being worn down: that is not a wreck. */
    if (step != IDLE || wear.busy) { ride.known = 0; return; }

    failed = 0;
    vise_native_ctx_v1 me = {0}, c = {0};
    if (!look_up(PLAYER_PED_ID, &me) || (!me.returns[0] && !me.returns[1])) { ride.ours = in_vehicle = 0; return; }
    c.arg_count = 3;
    c.args[0] = me.returns[0];
    c.args[1] = me.returns[1];
    if (!look_up(DRIVING, &c) || (!c.returns[0] && !c.returns[1])) { ride.ours = in_vehicle = 0; return; }
    in_vehicle = 1;
    if (!ride.ours || c.returns[0] != ride.car.handle[0] || c.returns[1] != ride.car.handle[1]) {
        ride.known = 0;
        ride.ours = is_ours(c.returns);
        if (!ride.ours) street_seen(c.returns);
        return;
    }

    float speed = root(speed_squared(&ride.car));
    int body = get_level(GET_BODY, &ride.car), whole = get_level(GET_ENGINE, &ride.car) + body;
    if (failed) { ride.known = ride.ours = 0; return; }
    if (!ride.known || gap > LOOK_TOO_OLD) {
        ride.known = 1;
        ride.waiting = ride.jolt = 0;
        ride.bodies = 0;
        ride.whole = whole;
    } else if (ride.waiting <= 0 && ride.quiet <= 0 && ride.speed - speed >= WRECK_LOSS && ride.speed - speed >= BRAKES * (float)gap) {
        ride.waiting = DAMAGE_TIME;
        ride.lost = ride.speed - speed;
        /* The hit can fall between two looks, with some damage already in the last one. */
        ride.whole_at_hit = ride.whole > ride.whole_before ? ride.whole : ride.whole_before;
    } else if (ride.waiting > 0) ride.waiting -= gap;
    else if (ride.quiet <= 0 && whole < ride.whole) small_hit(speed, whole);
    /* The body drops at once, with a jolt too light for the rule above. */
    float change = ride.bodies ? ride.speed - speed : 0;
    int most = body;
    if (change >= JOLT || change <= -JOLT) ride.jolt = DAMAGE_TIME;
    else if (ride.jolt > 0) ride.jolt -= gap;
    for (int i = 0; i < ride.bodies; i++) if (ride.body[i] > most) most = ride.body[i];
    for (int i = BODY_LOOKS - 1; i > 0; i--) ride.body[i] = ride.body[i - 1];
    ride.body[0] = body;
    if (ride.bodies < BODY_LOOKS) ride.bodies++;
    if (most - body >= BODY_HIT && ride.jolt > 0 && ride.waiting <= 0 && ride.quiet <= 0) {
        ride.waiting = DAMAGE_TIME;
        ride.lost = change > 0 ? change : 0;
        ride.whole_at_hit = whole + most - body;
    }
    ride.whole_before = ride.whole;
    ride.whole = whole;
    ride.speed = speed;
    /* A car that is a wreck already has nothing left to show. */
    if (ride.waiting > 0 && (whole < ride.whole_at_hit || whole < 5)) {
        ride.waiting = 0;
        ride.quiet = SAME_WRECK;
        add_wreck();
    }
}
