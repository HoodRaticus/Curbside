/* Clearing away the copy the game makes of a car we sold.
 *
 * The game keeps its own note of which cars are out, and nothing we know of clears it.
 * Some time after the sold car is deleted, a new one can stand there, without a link to
 * the sold item (test 9f). So for two minutes after a sale we look once a second, and
 * delete a car only if ALL of this holds:
 *   - it is the same model, and was not there when the sale began
 *   - it is near the place of the sale
 *   - nobody is in it
 *   - it is not linked to anything the player still owns, or to another inventory
 *   - it was all of that three times in a row
 * A car that fails once is left alone for good. Included by plugin.c after buy.h, world.h.
 */
#define COPY_SECONDS  120.0
#define COPY_DISTANCE 40 /* meters from the sale */
#define COPY_LOOKS    3  /* a requested car may get its link a moment late */
#define MAX_COPIES    5  /* deletions before giving up */
#define MAX_KNOWN     64

static struct {
    int on, looks, tries, deleting, known_count;
    double time, wait;
    uint32_t inventory;
    uint64_t model;
    float place[4];
    const char *name;
    Body known[MAX_KNOWN], copy;
} watch;

static int same_car(const Body *a, const Body *b)
{
    return a->entity == b->entity && a->handle[0] == b->handle[0] && a->handle[1] == b->handle[1];
}

static int is_known(const Body *car)
{
    for (int i = 0; i < watch.known_count; i++)
        if (same_car(&watch.known[i], car)) return 1;
    return 0;
}

static int leave_alone(const Body *car)
{
    if (watch.known_count == MAX_KNOWN) return 0;
    watch.known[watch.known_count++] = *car;
    return 1;
}

/* Before the sale changes anything: notes the place and every other car of this model.
 * Returns 0 if it can't, and then there is no watch afterwards. */
static int copies_prepare(uint32_t inventory, const Body *car, const char *name)
{
    Pool pool;
    Body other;
    watch.on = watch.looks = watch.tries = watch.deleting = watch.known_count = 0;
    watch.time = watch.wait = 0;
    watch.model = 0;
    watch.inventory = inventory;
    watch.name = name;
    if (!place_of(car->handle, watch.place) || !open_pool(&pool)) return 0;
    for (uint32_t i = 0; i < pool.room; i++) {
        uint64_t entity = pool_entity(&pool, i);
        if (!entity || entity == car->entity || model_of(entity) != car->model) continue;
        if (!body_of(entity, &other) || !leave_alone(&other)) return 0;
    }
    watch.model = car->model;
    return 1;
}

static void copies_start(void) { watch.on = watch.model != 0; }

static void copy_line(const char *what, const uint32_t tie[6], int away)
{
    Line l = {{0}, 0};
    add(&l, "COPY ");
    add(&l, watch.name);
    add(&l, " ");
    if (away >= 0) add_number(&l, away); else add(&l, "?");
    add(&l, " meters from the sale after ");
    add_number(&l, (int)watch.time);
    add(&l, " seconds, owner ");
    add_hex(&l, tie[0]);
    add(&l, " item ");
    static const int ORDER[4] = {3, 2, 5, 4};
    for (int i = 0; i < 4; i++) { if (i) add(&l, ":"); add_hex(&l, tie[ORDER[i]]); }
    add(&l, ": ");
    add(&l, what);
    say(VISE_LOG_INFO, l.text);
}

static void copies_stop(const char *why, int bad)
{
    watch.on = 0;
    Line l = {{0}, 0};
    add(&l, "COPY ");
    add(&l, why);
    add(&l, " Deleted ");
    add_number(&l, watch.tries);
    say(bad ? VISE_LOG_ERROR : VISE_LOG_INFO, l.text);
}

/* Why this car is not a copy, or 0 if it may be one. */
static const char *not_a_copy(const Body *car, const uint32_t tie[6], int away)
{
    Guid of = {{tie[3], tie[2], tie[5], tie[4]}}, none = {{0}};
    Item item;
    if (tie[0] == watch.inventory && !same_guid(of, none) && get_item(watch.inventory, of, &item))
        return "it is one of yours";
    if (tie[0] != watch.inventory && normal_inventory(tie[0])) return "it is someone else's";
    if (away < 0 || away > COPY_DISTANCE) return "too far from the sale";
    return occupied(car) ? "someone is in it" : 0;
}

static void look_for_copy(void)
{
    Pool pool;
    Body car;
    uint32_t inventory;
    if (open_inventory(&inventory)) return;
    if (inventory != watch.inventory) { copies_stop("the save or character changed, so the watch ended.", 0); return; }
    if (watch.deleting && !same_body(&watch.copy)) {
        if (failed) return;
        watch.deleting = 0;
        say(VISE_LOG_INFO, "COPY it is gone");
    }
    if (!open_pool(&pool)) { copies_stop("could not read the cars around you.", 1); return; }
    for (uint32_t i = 0; i < pool.room; i++) {
        uint64_t entity = pool_entity(&pool, i);
        if (!entity || model_of(entity) != watch.model || !body_of(entity, &car) || is_known(&car)) continue;
        uint32_t tie[6] = {0};
        float at[4];
        if (!tie_of(entity, tie)) for (int k = 0; k < 6; k++) tie[k] = 0;
        int away = place_of(car.handle, at) ? meters_between(at, watch.place) : -1;
        const char *why = not_a_copy(&car, tie, away);
        if (failed) return; /* a lookup failed: decide nothing now */
        if (why) {
            copy_line(why, tie, away);
            if (!leave_alone(&car)) { copies_stop("too many cars like it around.", 1); return; }
            continue;
        }
        if (!watch.looks || !same_car(&car, &watch.copy)) {
            watch.copy = car;
            watch.looks = 1;
            copy_line("looks like a copy", tie, away);
            return;
        }
        if (++watch.looks < COPY_LOOKS) return;
        if (watch.tries == MAX_COPIES) { copies_stop("it keeps coming back, giving up.", 1); return; }
        watch.tries++;
        const char *left = delete_body(&car);
        copy_line(left ? left : "deleting it", tie, away);
        watch.deleting = 1;
        watch.looks = 0;
        return;
    }
    watch.looks = 0;
}

/* No game calls unless a car was just sold. */
static void copies_tick(double dt)
{
    if (!watch.on) return;
    watch.time += dt;
    watch.wait += dt;
    if (watch.wait < 1) return;
    watch.wait = 0;
    if (step != IDLE) return; /* busy with another deal */
    if (watch.time >= COPY_SECONDS) { copies_stop("watched for 120 seconds.", 0); return; }
    int before_us = failed;
    failed = 0;
    look_for_copy();
    failed = before_us;
}
