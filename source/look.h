/* A car's look (test 15). A stolen car is taken off the player for good, like a sold one. To give it back,
 * a new car of the same model gets the old one's looks. In this game paint and tuning are all parts, and
 * a car's parts can be listed, added and taken off one by one. That they stay after parking and after a
 * restart was seen in the game (HoodRaticus, 30 December 2026).
 *
 * - take_look: which parts a car has, without the ones the game changes by itself
 * - dress: makes a car have those parts, a few at a time
 * - dress jobs: cars the player got back. Each is dressed the first time it comes out, or as soon as the player
 *   sees it in the garage (HoodRaticus, 30 December 2026: it stood there in plain silver). If the game makes
 *   it anew it is dressed again, and if the player changes it, it is left alone for good
 *
 * No game calls without such a car. Included by plugin.c after standard.h.
 */
#define ADD_PART    0xF8D9720AB9633C40ull /* VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE */
#define SLOT_OF_PART 0xAC7E989CA0303B7Aull /* VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT */
#define REMOVE_PART 0xBAF45734DD937C4Eull /* VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE */

enum { PARTS_PER_TICK = 10, DRESS_ROUNDS = 3, MOST_KEPT = 300, MOST_JOBS = 3 };
#define DRESS_WAIT 3.0 /* parts take a moment to arrive */

typedef struct { int n; uint32_t parts[MOST_KEPT]; } Outfit;
typedef struct { int checks, rounds, touched, blind, asked_n; double wait; uint32_t asked[MOST_KEPT]; } Dresser;

static struct {
    enum { NO_JOB, WAITS_OUT, DRESSING, DRESSED } state;
    uint32_t a, b;
    int away, odd, tries, lost;
    uint64_t seen;
    Outfit want;
    Dresser dresser;
} jobs[MOST_JOBS];
static double jobs_time;

static void send_dressed(uint32_t a, uint32_t b);

static int is_tracker(uint32_t p) { return p == 0x8bc8be8du || p == 0x3a402c7eu || p == 0xbcd8a25fu || p == 0x2147f71cu || p == 0x6cfddd3eu; }

/* The game changes these by itself, so they say nothing about the look: wear, dirt and the like. */
static int own_part(uint32_t p)
{
    static const uint32_t slots[] = {0x75939b79u, 0xfde34ad2u, 0x2a69584du, 0x542b6530u, 0x369585aau, 0x2c29ea96u, 0x082beb2bu, 0x18824e6bu};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    c.args[0] = p;
    if (is_tracker(p)) return 1;
    if (!look_up(SLOT_OF_PART, &c)) return 0;
    for (size_t i = 0; i < COUNT(slots); i++) if ((uint32_t)c.returns[0] == slots[i]) return 1;
    return 0;
}

static int has_part(const uint32_t *parts, int n, uint32_t p)
{
    for (int i = 0; i < n; i++) if (parts[i] == p) return 1;
    return 0;
}

static void look_line(const char *what, int n, const char *then, int m, const char *end)
{
    Line l = {{0}, 0};
    add(&l, "LOOK ");
    add(&l, what);
    add_number(&l, n);
    add(&l, then);
    if (m >= 0) add_number(&l, m);
    add(&l, end);
    say(VISE_LOG_INFO, l.text);
}

/* n is 0 if it could not be read. */
static void take_look(const Body *car, Outfit *out)
{
    static uint32_t parts[MOST_PARTS];
    int before_us = failed, n;
    failed = 0;
    out->n = 0;
    n = car_list(PARTS_ON, car, parts);
    for (int i = 0; i < n && out->n < MOST_KEPT; i++)
        if (!has_part(out->parts, out->n, parts[i]) && !own_part(parts[i])) out->parts[out->n++] = parts[i];
    if (failed) out->n = 0;
    failed = before_us;
    look_line("noted. Parts: ", out->n, " of ", n, "");
}

static void change_part(uint64_t native, const Body *car, uint32_t part)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = native == ADD_PART ? 4 : 3;
    c.args[0] = car->handle[0];
    c.args[1] = car->handle[1];
    c.args[2] = part;
    look_up(native, &c);
}

/* What the car is missing and what it has too many of. */
static void compare(const Outfit *want, const uint32_t *parts, int n, int *missing, int *extra)
{
    *missing = *extra = 0;
    for (int i = 0; i < want->n; i++) *missing += !has_part(parts, n, want->parts[i]) && !own_part(want->parts[i]);
    for (int i = 0; i < n; i++) *extra += !has_part(want->parts, want->n, parts[i]) && !own_part(parts[i]);
}

static void log_differences(const Outfit *want, const uint32_t *parts, int n)
{
    static uint32_t odd[MOST_PARTS];
    int m = 0;
    for (int i = 0; i < want->n; i++) if (!has_part(parts, n, want->parts[i]) && !own_part(want->parts[i])) odd[m++] = want->parts[i];
    if (m) { say(VISE_LOG_INFO, "LOOK missing:"); log_parts(odd, m); }
    m = 0;
    for (int i = 0; i < n; i++) if (!has_part(want->parts, want->n, parts[i]) && !own_part(parts[i])) odd[m++] = parts[i];
    if (m) { say(VISE_LOG_INFO, "LOOK too many:"); log_parts(odd, m); }
}

static void dress_start(Dresser *d) { d->checks = d->rounds = d->touched = d->blind = d->asked_n = 0; d->wait = 0; }

/* One small step. 0: not done yet, 1: the car looks the same, -1: some parts would not change.
 * Adding comes first: a part usually takes the place of the old one. */
static int dress(Dresser *d, const Outfit *want, const Body *car, double dt)
{
    static uint32_t parts[MOST_PARTS];
    int missing, extra, done = 0;
    d->wait -= dt;
    if (d->wait > 0) return 0;
    int n = car_list(PARTS_ON, car, parts);
    if (!n || failed) { d->wait = 1; return ++d->blind < 10 ? 0 : -1; }
    if (!d->checks) {
        for (int i = 0; i < want->n && done < PARTS_PER_TICK && d->asked_n < MOST_KEPT; i++) {
            uint32_t p = want->parts[i];
            if (has_part(parts, n, p) || has_part(d->asked, d->asked_n, p) || own_part(p)) continue;
            change_part(ADD_PART, car, p);
            d->asked[d->asked_n++] = p;
            done++;
        }
        d->touched |= done > 0;
        if (done) return 0;
        d->checks = 1;
        d->wait = d->touched ? DRESS_WAIT : 0;
        return 0;
    }
    compare(want, parts, n, &missing, &extra);
    look_line("now. Missing: ", missing, ", too many: ", extra, "");
    if (!missing && !extra) return 1;
    if (++d->rounds >= DRESS_ROUNDS) { log_differences(want, parts, n); return -1; }
    for (int i = 0; i < n; i++) if (!has_part(want->parts, want->n, parts[i]) && !own_part(parts[i])) change_part(REMOVE_PART, car, parts[i]);
    d->touched = 1;
    d->asked_n = 0;
    d->checks = !missing;
    d->wait = DRESS_WAIT;
    return 0;
}

/* ---- cars the player got back ---- */

static void add_job(uint32_t a, uint32_t b, const Outfit *want)
{
    int at = -1;
    for (int i = 0; i < MOST_JOBS; i++) {
        if (jobs[i].state && jobs[i].a == a && jobs[i].b == b) return;
        if (at < 0 && !jobs[i].state) at = i;
    }
    if (at < 0 || !want->n) return;
    jobs[at].want = *want;
    jobs[at].a = a;
    jobs[at].b = b;
    jobs[at].seen = 0;
    jobs[at].lost = 0;
    jobs[at].state = WAITS_OUT;
}

static void drop_jobs(void) { for (int i = 0; i < MOST_JOBS; i++) jobs[i].state = NO_JOB; }

static void job_done(int i, const char *why)
{
    say(VISE_LOG_INFO, why);
    jobs[i].state = NO_JOB;
    send_dressed(jobs[i].a, jobs[i].b);
}

static void job_step(int i, uint32_t inventory, double dt)
{
    static uint32_t parts[MOST_PARTS];
    Guid guid = {{0x80000000u, 0, jobs[i].a, jobs[i].b}};
    Item item;
    Body car = {{0, 0}, 0, 0};
    failed = 0;
    if (!get_item(inventory, guid, &item)) {
        if (++jobs[i].lost > 60) jobs[i].state = NO_JOB; /* sold or stolen */
        return;
    }
    jobs[i].lost = 0;
    int out = is_out(inventory, guid);
    if (failed) return;
    int there = find_body(inventory, guid, &car) && car.entity; /* in a garage: only while the player is in it */
    if (!out && !there) {
        if (jobs[i].state == DRESSING) jobs[i].state = WAITS_OUT;
        jobs[i].away = 1;
        jobs[i].seen = 0;
        return;
    }
    if (!there) return;
    if (jobs[i].seen != car.entity) {
        if (!out) jobs[i].away = 1; /* made for the garage, so a difference is not the player's doing */
        jobs[i].seen = car.entity; jobs[i].tries = 0; return; } /* seen twice: the game has finished setting it up */
    if (jobs[i].state == WAITS_OUT) { dress_start(&jobs[i].dresser); jobs[i].state = DRESSING; }
    int missing, extra;
    if (jobs[i].state == DRESSING) {
        int done = dress(&jobs[i].dresser, &jobs[i].want, &car, dt);
        if (!done) return;
        if (!out) say(VISE_LOG_INFO, "LOOK put on in the garage");
        else if (done > 0 && !jobs[i].dresser.touched) { job_done(i, "LOOK the car came out with its own look, so that is settled"); return; }
        say(done > 0 ? VISE_LOG_INFO : VISE_LOG_WARN, done > 0 ? "LOOK the car you got back looks as it did" : "LOOK the car you got back looks nearly as it did");
        int n = car_list(PARTS_ON, &car, parts);
        compare(&jobs[i].want, parts, n, &missing, &extra);
        jobs[i].odd = missing + extra;
        jobs[i].state = DRESSED;
        jobs[i].away = jobs[i].tries = 0;
        return;
    }
    int n = car_list(PARTS_ON, &car, parts);
    if (!n || failed) return;
    compare(&jobs[i].want, parts, n, &missing, &extra);
    if (missing + extra <= jobs[i].odd) {
        jobs[i].tries = 0;
        if (jobs[i].away && out) job_done(i, "LOOK the look stayed after parking, so that is settled");
        return;
    }
    if (++jobs[i].tries < 3) return;
    if (!jobs[i].away) { job_done(i, "LOOK changed by the player, so it is left alone"); return; }
    say(VISE_LOG_INFO, "LOOK the game made the car anew, so it is dressed again");
    dress_start(&jobs[i].dresser);
    jobs[i].state = DRESSING;
}

static void jobs_tick(double dt)
{
    uint32_t inventory;
    int any = 0;
    for (int i = 0; i < MOST_JOBS; i++) any |= jobs[i].state != NO_JOB;
    jobs_time += dt;
    if (!any || jobs_time < 1 || step != IDLE) return;
    double since = jobs_time;
    jobs_time = 0;
    int before_us = failed;
    failed = 0;
    if (!open_inventory(&inventory) && normal_inventory(inventory))
        for (int i = 0; i < MOST_JOBS; i++) if (jobs[i].state) job_step(i, inventory, since);
    failed = before_us;
}
