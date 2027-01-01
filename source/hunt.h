/* Getting a stolen car back (test 15).
 *
 * The stolen car itself is gone for good, like a sold one. The script keeps what it was, rolls every chance
 * and says when it is found. This part marks a place on the map, and once the player is near it makes a car
 * like it, with the robber next to it and maybe one or two friends. They shoot when the player comes close, aims,
 * fires or gets in. Then:
 * - driven away from there: the player has it back. When they get out, the script asks for one in the
 *   garage (start_back), and once that is there this one fades away. Left standing, it was taken for a third
 *   car, with an icon that asks for a registration fee (HoodRaticus, 30 December 2026)
 * - all of them beaten and the car won't drive: it is towed, which comes to the same
 * - the player leaves: all is cleared away, and made again next time. Whoever was beaten stays away
 *
 * One look a second on the way there, two or four near it, none without a hunt.
 * Included by plugin.c after rob.h.
 */
#define MAKE_VEHICLE    0x5649534554525631ull /* VISE::_CREATE_VEHICLE_TRACKED */
#define REQUEST_MODEL   0x9DB903CF05D701C5ull
#define MODEL_LOADED    0x622A2E49ED7C4747ull
#define MODEL_DONE      0xD742B065B5269106ull
#define SET_ON_GROUND   0xFE1F80AD8D9CCCDAull

#define HUNT_NEAREST    250  /* meters from the player */
#define HUNT_FURTHEST   1600
#define HUNT_PLACES     1200 /* alleys and lots at most this far */
#define HUNT_LOADS      200  /* the model is asked for */
#define HUNT_COMES      120  /* the car is made */
#define HUNT_GROUND     35   /* this close the car comes even if the ground can't be read */
#define HUNT_GOES       250
#define HUNT_SEES       12   /* they notice the player this close to them, or to the car */
#define HUNT_BLIND      1.0  /* seconds without seeing the player, then they run to them */
#define HUNT_RUNS       15.0 /* at most this long at a time */
#define HUNT_RUN_FAR    60
#define HUNT_HEARS      50   /* a shot or a gun pointed at them */
#define HUNT_WON        60   /* driven this far from where it stood */
#define HUNT_GONE       25   /* the car is taken away once the player is this far off and does not see it */
#define HUNT_TRIES      3
#define HUNT_WAIT       20.0
#define HUNT_ATTACKS    8
#define HUNT_CHECK      1.0  /* seconds after deleting the car, to look whether it is gone */
#define HUNT_DELETES    5
#define HUNT_REFUSALS   40

typedef struct {
    int made, tries, fights, attacks, armed, runs, weapon;
    enum { NOT_YET, ASKED, THERE, BEATEN } state;
    uint32_t request;
    double time, down, quiet, blind, ran;
    float place[4];
    uint64_t ped[2];
} Thug;

#define GANG 3 /* the robber and up to two friends (HoodRaticus: two was too easy) */

typedef struct { uint32_t a, b, outfit; uint64_t model; int face, friends, weapons[GANG]; int64_t cash; Outfit look; } Stolen;

static struct {
    enum { NO_HUNT, MARKED, CAR_COMING, THUGS_COMING, GUARDED, FIGHT, FREE_CAR, DRIVEN, LEFT_IT } stage;
    Stolen what;
    float spot[4], at[4], heading, side;
    int place; /* STREET, LOT or ALLEY */
    int routed, loading, tries, told, dressing, stuck, out_of_it, fade, sat, forgotten, deletes, refusals, watched;
    uint32_t blip, request, serial;
    uint64_t home; /* the vehicle list's entry, to know it is still that car */
    double wait, time, left, deleted;
    Body car;
    Dresser dresser;
    Thug thugs[GANG];
    int friend_face; /* the robber has the face of the robbery, the friends any */
    Clothes clothes;
} hunt;
static Stolen hunt_ask;      /* left by on_ask */
static int loading_save;    /* what the scripts keep is another save's now */
static int32_t hunt_asked;   /* 1 start, 2 stop, 3 another save was loaded */
static uint32_t late_car;    /* a car asked for by a hunt that is over */
static uint32_t late_thugs[GANG];
static int any_late(void) { for (int i = 0; i < GANG; i++) if (late_thugs[i]) return 1; return 0; }

static void send_hunt(const char *state, const char *text, int meters);

static void hunt_say(const char *what, int n, const char *then)
{
    Line l = {{0}, 0};
    add(&l, "HUNT ");
    add(&l, what);
    if (n >= 0) add_number(&l, n);
    add(&l, then);
    say(VISE_LOG_INFO, l.text);
}

static int by_model(uint64_t native, uint64_t model)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    c.args[0] = model;
    return look_up(native, &c) && (c.returns[0] & 0xff);
}

static void model_wanted(int on)
{
    if (hunt.loading == on) return;
    hunt.loading = on;
    by_model(on ? REQUEST_MODEL : MODEL_DONE, hunt.what.model);
}

/* ---- the place ---- */

static int pick_hiding(const float me[4])
{
    int luck = roll((int)(meet_clock * 100), (int)meet.seed + 1, 25, 100); /* as for shady buyers: half in alleys */
    for (hunt.place = luck < 50 ? ALLEY : luck < 80 ? LOT : STREET; hunt.place > STREET; hunt.place--) {
        int away = find_place(hunt.place, me, 0, 0, HUNT_NEAREST, HUNT_PLACES, 0, 26, hunt.spot, &hunt.heading);
        if (away) return away;
    }
    static const float WAY[8][2] = {{1, 0}, {.7f, .7f}, {0, 1}, {-.7f, .7f}, {-1, 0}, {-.7f, -.7f}, {0, -1}, {.7f, -.7f}};
    static const int FAR[5] = {900, 1200, 650, 450, 300};
    int first = roll((int)(meet_clock * 100), (int)++meet.seed, 22, 8);
    for (int pass = 0; pass < 3; pass++)
        for (int d = 0; d < 5; d++)
            for (int k = 0; k < 8 && !failed; k++) {
                const float *way = WAY[(first + k * 3) % 8];
                float want[4] = {me[0] + way[0] * (float)FAR[d], me[1] + way[1] * (float)FAR[d], me[2], 0};
                if (!street_near(want, pass, hunt.spot, &hunt.heading)) continue;
                int away = meters_between(me, hunt.spot);
                if (away >= HUNT_NEAREST && away <= HUNT_FURTHEST) return away;
            }
    return 0;
}

/* Beside the curb: a car's width inside the edge of the road, on the right if there is one. */
static void find_curb(void)
{
    float x = sine(hunt.heading + 1.5707963f), y = sine(hunt.heading);
    float off = 5;
    int found = 0;
    hunt.side = 1;
    if (hunt.place != STREET) { off = hunt.place == ALLEY ? 1.2f : 2; found = 1; } /* no traffic there, and walls or parked cars beside it */
    for (int turn = 0; turn < 4 && !found; turn++) /* right, left. If there is more road behind both edges: again, any edge */
        for (int d = 3, s = turn & 1 ? -1 : 1; d <= 14 && !found; d++) {
            float p[4] = {hunt.spot[0] + (float)(s * d) * x, hunt.spot[1] + (float)(s * d) * y, hunt.spot[2], 0};
            if ((turn < 2 ? !beside_road(hunt.spot, p) : on_road(p)) || failed) continue;
            found = 1;
            off = (float)d - 1.5f;
            hunt.side = (float)s;
        }
    hunt.at[0] = hunt.spot[0] + hunt.side * off * x;
    hunt.at[1] = hunt.spot[1] + hunt.side * off * y;
    hunt.at[2] = hunt.spot[2];
    hunt.at[3] = 0;
}

/* ---- people ---- */

/* Close to the car, with no wall or bush in between: beside it on the curb, at its nose or tail, or on the road side. */
static void find_post(int i, float at[4])
{
    static const float POST[][2] = {{2.5f, 1.5f}, {2.5f, -1.5f}, {2, 3.5f}, {2, -3.5f}, {0, 3.8f}, {0, -3.8f}, {-2.5f, 1.5f}, {-2.5f, -1.5f}};
    static const float NONE_CLEAR[GANG][2] = {{0, 3.8f}, {0, -3.8f}, {0, 5.3f}}; /* the nose or tail, the car got there too */
    float x = sine(hunt.heading + 1.5707963f), y = sine(hunt.heading);
    for (int k = 0; k <= (int)COUNT(POST); k++) {
        const float *post = k < (int)COUNT(POST) ? POST[k ^ i] : NONE_CLEAR[i];
        float side = hunt.side * post[0], ground;
        at[0] = hunt.at[0] + side * x - post[1] * y;
        at[1] = hunt.at[1] + side * y + post[1] * x;
        at[2] = hunt.at[2];
        at[3] = 0;
        if (k == (int)COUNT(POST)) {
            say(VISE_LOG_WARN, "HUNT no clear place at the car, so they stand in front of it or behind it");
            if (ground_under(at, &ground)) at[2] = ground;
            return;
        }
        int taken = 0;
        for (int o = 0; o < GANG; o++) {
            const Thug *other = &hunt.thugs[o];
            float dx = at[0] - other->place[0], dy = at[1] - other->place[1];
            taken |= o != i && (other->state == ASKED || other->state == THERE) && dx * dx + dy * dy < 1;
        }
        if (taken) continue;
        if (!open_place(hunt.at, at, hunt.car.handle)) continue;
        if (k) hunt_say("not every place at the car is clear, so they take place ", k + 1, "");
        return;
    }
}

static void ask_thug(int i)
{
    Thug *t = &hunt.thugs[i];
    float at[4];
    vise_native_ctx_v1 c = {0};
    find_post(i, at);
    failed = 0;
    for (int k = 0; k < 4; k++) t->place[k] = at[k];
    at[2] += 1;
    c.arg_count = 4;
    c.args[0] = BUYERS[i ? (hunt.friend_face + (i - 1) * 3) % (int)COUNT(BUYERS) : hunt.what.face];
    if (!i) clothes_ask(&hunt.clothes, BUYERS[hunt.what.face], hunt.what.outfit);
    put_place(&c, 1, at);
    c.args[3] = bits(hunt.heading);
    t->tries++;
    t->time = 0;
    t->request = look_up(MAKE_PED, &c) ? (uint32_t)c.returns[0] : 0;
    t->state = t->request ? ASKED : NOT_YET;
}

/* After the robber has their clothes on, so those can't cost them the gun. */
static void give_gun(Thug *t)
{
    t->armed = 1;
    if (give_weapon(t->ped, t->weapon)) hunt_say("one of them gets: ", -1, WEAPONS[t->weapon].name);
    else say(VISE_LOG_ERROR, "HUNT the game would not give one of them a gun");
    if (WEAPONS[t->weapon].knife) brave(t->ped, 1);
    failed = 0;
}

static void arm_thug(Thug *t)
{
    tell_entity(CLAIM_ENTITY, t->ped, 2, 1, 1, 0);
    tell_entity(SHOW_ENTITY, t->ped, 1, 1, 0, 0);
    tell_entity(ENTITY_ALPHA, t->ped, 2, 255, 0, 0);
    tell_entity(IGNORE_EVENTS, t->ped, 1, 1, 0, 0);
    tell_entity(KEEP_TASK, t->ped, 1, 1, 0, 0);
    tell_entity(STAND_STILL, t->ped, 1, 0xffffffffu, 0, 0);
    tell_entity(SET_ACCURACY, t->ped, 1, 40, 0, 0);
    tell_entity(SET_FIGHTING, t->ped, 2, 107, 1, 0);
    tell_entity(SET_FIGHTING, t->ped, 2, 8, 0, 0);
    tell_entity(COMBAT_MOVE, t->ped, 1, 2, 0, 0); /* comes closer */
    t->armed = 0;
    failed = 0;
    if (t != &hunt.thugs[0] || hunt.clothes.state != CLOTHES_LOAD) give_gun(t);
}

static void thug_attacks(Thug *t, const uint64_t me[2])
{
    hold_weapon(t->ped, t->weapon);
    tell_two(FIGHT_PED, t->ped, me, 4, 0, 16, 0, 0);
    tell_entity(KEEP_TASK, t->ped, 1, 1, 0, 0);
    t->attacks++;
    t->quiet = t->ran = 0;
    t->runs = 0;
}

/* Behind a wall or a bush they would just stand there. So they run to the player until they see them.
 * 1: running. */
static int thug_looks(Thug *t, const uint64_t me[2], double dt)
{
    float at[4], mine[4];
    if (!place_of(t->ped, at) || !place_of(me, mine) || meters_between(at, mine) > HUNT_RUN_FAR || clear_line(at, mine, 0.6f, SOLID_PLANTS, t->ped)) {
        failed = 0;
        t->blind = 0;
        if (t->runs) thug_attacks(t, me);
        return 0;
    }
    t->blind += dt;
    if (t->runs) {
        t->ran += dt;
        if (t->ran < HUNT_RUNS) return 1;
        t->runs = 0; /* no way to get there: back to the ordinary orders, which end some time */
        t->blind = -HUNT_RUNS;
        return 0;
    }
    if (t->blind < HUNT_BLIND) return 0;
    tell_two(GO_TO_THEM, t->ped, me, 3, 0xffffffffu, bits(2), bits(3), 0);
    tell_entity(KEEP_TASK, t->ped, 1, 1, 0, 0);
    failed = 0;
    t->runs = 1;
    t->ran = 0;
    hunt_say("something is in the way, so they run to you: ", (int)(t - hunt.thugs) + 1, "");
    return 1;
}

/* Beaten: the game may clear them away, unless they still have the player's cash. */
static void thug_out(int i)
{
    Thug *t = &hunt.thugs[i];
    t->state = BEATEN;
    if (failed) return;
    int there = exists(t->ped);
    hunt_say("out of the fight: ", i + 1, "");
    if (!there) return;
    if (!i && hunt.what.cash > 0 && !loot.on && !rob.on) {
        loot.on = loot.down = 1;
        loot.read = loot.by_hand = 0;
        loot.sum = hunt.what.cash;
        loot.time = loot.wait = 0;
        loot.ped[0] = t->ped[0];
        loot.ped[1] = t->ped[1];
        fallen.on = 0;
        hunt.what.cash = 0;
        hunt_say("your cash is on the robber: $", (int)loot.sum, "");
        send_hunt("cash", "", (int)loot.sum);
        return;
    }
    give_up(RELEASE_PED, t->ped);
}

/* A fall is not the end: beaten means dead, or down for as long as in a robbery. */
static int thug_down(Thug *t, double dt)
{
    if (!exists(t->ped)) return !failed;
    if (is_dead(t->ped)) return !failed;
    if (!is_beaten(t->ped)) {
        if (t->down > 0 && !failed) { t->quiet = QUIET_SECONDS; t->fights = 1; } /* back up: told again at once */
        t->down = 0;
        return 0;
    }
    t->down += dt;
    return t->down >= DOWN_SECONDS && !failed;
}

/* ---- clearing away ---- */

static void drop_thugs(int all)
{
    for (int i = 0; i < GANG; i++) {
        Thug *t = &hunt.thugs[i];
        if (t->state == ASKED) { late_thugs[i] = t->request; t->state = NOT_YET; }
        if (t->state != THERE) continue;
        if (all) remove_ped(t->ped);
        else if (exists(t->ped)) give_up(RELEASE_PED, t->ped);
        t->state = NOT_YET;
        t->tries = t->attacks = 0;
        t->down = t->quiet = t->blind = t->ran = 0;
        t->runs = 0;
    }
}

/* 1 if it is gone. now: don't wait for a deal to end. */
static int drop_car(int now)
{
    if (!hunt.car.entity) return 1;
    int there = same_body(&hunt.car);
    if (failed) return 0;
    if (there && hunt.sat && !hunt.forgotten && !loading_save && !(now && step != IDLE)) { /* the player drove it: the game keeps an icon of it */
        if (step != IDLE) return 0; /* a deal uses the same places */
        if (occupied(&hunt.car)) return 0;
        hunt.forgotten = 1;
        forget_street_car(&hunt.car, 0);
        failed = 0;
    }
    if (there && delete_body(&hunt.car)) return 0;
    hunt.car.entity = 0;
    return 1;
}

static void drop_mark(void)
{
    if (hunt.routed) stop_route();
    hunt.routed = 0;
    if (hunt.blip) drop_blip(hunt.blip, "of your stolen car");
    hunt.blip = 0;
}

static void hunt_end(const char *why)
{
    failed = 0;
    drop_mark();
    drop_thugs(1);
    if (hunt.stage == CAR_COMING) late_car = hunt.request;
    if (!drop_car(1) && same_body(&hunt.car)) give_up(RELEASE_VEHICLE, hunt.car.handle); /* you are in it: the game's now */
    hunt.car.entity = 0;
    model_wanted(0);
    clothes_back(&hunt.clothes);
    hunt.stage = NO_HUNT;
    hunt_say(why, -1, "");
}

/* The player went away: back to only a mark on the map. */
static void pack_up(void)
{
    drop_thugs(1);
    if (!drop_car(0)) return;
    model_wanted(0);
    clothes_back(&hunt.clothes);
    hunt.stage = MARKED;
    hunt.tries = 0;
    hunt.told = 0;
    if (!hunt.blip) hunt.blip = mark_place(hunt.spot);
    hunt.routed = 1;
    hunt_say("you left, so all is cleared away", -1, "");
    send_hunt("away", "", 0);
}

/* ---- start ---- */

static void start_hunt(void)
{
    static Stolen now;
    uint32_t inventory;
    float me[4];
    now = hunt_ask;
    failed = 0;
    if (hunt.stage && hunt.what.a == now.a && hunt.what.b == now.b) { /* asked again: the same place, marked again */
        if (hunt.stage != MARKED) { send_hunt("near", "", 0); return; }
        drop_mark();
        hunt.blip = mark_place(hunt.spot);
        hunt.routed = 1;
        send_hunt("set", "", player_place(me) ? meters_between(me, hunt.spot) : 0);
        return;
    }
    if (hunt.stage) hunt_end("another one is looked for now");
    hunt.what = now;
    const char *why = open_inventory(&inventory);
    if (!why && !normal_inventory(inventory)) why = "Finish the mission first";
    if (!why && (meet.on || rob.on)) why = "Finish with your buyer first";
    if (!why && !player_place(me)) why = "FAIL could not tell where you are";
    int away = why ? 0 : pick_hiding(me);
    if (!why && !away) why = "No trace of it around here";
    if (why) { hunt_say("not started: ", -1, why); send_hunt("none", why, 0); return; }
    hunt.stage = MARKED;
    hunt.tries = hunt.told = hunt.dressing = hunt.stuck = hunt.out_of_it = hunt.loading = 0;
    hunt.request = 0;
    hunt.wait = hunt.time = hunt.left = 0;
    hunt.car.entity = 0;
    hunt.friend_face = roll((int)(meet_clock * 100), (int)meet.seed, 23, (int)COUNT(BUYERS));
    for (int i = 0; i < GANG; i++) {
        static const Thug nobody;
        hunt.thugs[i] = nobody;
        hunt.thugs[i].made = i <= hunt.what.friends;
        hunt.thugs[i].weapon = hunt.what.weapons[i];
    }
    hunt.blip = mark_place(hunt.spot);
    hunt.routed = 1;
    hunt_say("a place ", away, hunt.what.friends > 1 ? " meters away, three of them" : hunt.what.friends ? " meters away, two of them" : " meters away, the robber alone");
    hunt_say("it stands in this kind of place: ", -1, place_name(hunt.place));
    look_line("to give it: ", hunt.what.look.n, " parts", -1, "");
    send_hunt("set", "", away);
}

/* ---- step by step ---- */

static int player_drives(const uint64_t me[2])
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 3;
    c.args[0] = hunt.car.handle[0];
    c.args[1] = hunt.car.handle[1];
    c.args[2] = 0xffffffffu;
    return look_up(PED_IN_SEAT, &c) && c.returns[0] == me[0] && c.returns[1] == me[1];
}

/* It is theirs again. towed: it won't drive. */
static void hunt_won(int towed)
{
    drop_mark();
    drop_thugs(0);
    hunt.stage = towed ? LEFT_IT : DRIVEN;
    got_back = 0;
    hunt.fade = 255;
    hunt.left = 0;
    hunt.out_of_it = 0;
    hunt_say(towed ? "all beaten, but the car won't drive, so it is towed" : "driven away, so it is the player's again", -1, "");
    send_hunt(towed ? "towed" : "won", "", 0);
}

/* The game would not make a car. That must not cost the player theirs. */
static void hunt_no_car(void)
{
    say(VISE_LOG_ERROR, "HUNT the game would not make the car, so the player gets it back without a fight");
    drop_mark();
    model_wanted(0);
    clothes_back(&hunt.clothes);
    hunt.stage = NO_HUNT;
    send_hunt("nocar", "", 0);
}

static void make_car(int away)
{
    float ground;
    if (away > HUNT_LOADS) { model_wanted(0); hunt.time = 0; return; }
    model_wanted(1);
    if (away > HUNT_COMES) { hunt.time = 0; return; }
    if (!by_model(MODEL_LOADED, hunt.what.model) && hunt.time < HUNT_WAIT) return;
    if (!hunt.told) { find_curb(); hunt.told = 1; }
    vise_native_ctx_v1 l = {0}, c = {0};
    if (!ground_under(hunt.at, &ground)) {
        l.arg_count = 2;
        put_place(&l, 0, hunt.at);
        look_up(LOAD_GROUND, &l);
        if (away > HUNT_GROUND) return;
        ground = hunt.at[2];
    }
    if (hunt.tries >= HUNT_TRIES) { hunt_no_car(); return; }
    hunt.at[2] = ground;
    float at[4] = {hunt.at[0], hunt.at[1], ground + 0.5f, 0};
    c.arg_count = 4;
    c.args[0] = hunt.what.model;
    put_place(&c, 1, at);
    c.args[3] = bits(hunt.heading);
    hunt.tries++;
    hunt.time = 0;
    hunt.request = look_up(MAKE_VEHICLE, &c) ? (uint32_t)c.returns[0] : 0;
    if (hunt.request) hunt.stage = CAR_COMING;
}

static void car_comes(void)
{
    uint64_t who[2];
    int state = buyer_state(hunt.request, who);
    if (state == 1 && hunt.time < HUNT_WAIT) return;
    if (state != 2) {
        if (state == 1) late_car = hunt.request;
        hunt_say("no car, try ", hunt.tries, "");
        hunt.stage = MARKED;
        hunt.time = 0;
        return;
    }
    hunt.car.handle[0] = who[0];
    hunt.car.handle[1] = who[1];
    hunt.car.entity = entity_of(who);
    hunt.car.model = model_of(hunt.car.entity);
    if (!hunt.car.entity || !hunt.car.model) { hunt.car.entity = 0; hunt.stage = MARKED; hunt.time = 0; return; }
    if (watch.on) leave_alone(&hunt.car); /* not a copy of the car they took */
    tell_entity(CLAIM_ENTITY, who, 2, 1, 1, 0);
    tell_entity(SHOW_ENTITY, who, 1, 1, 0, 0);
    tell_entity(ENTITY_ALPHA, who, 2, 255, 0, 0);
    tell_entity(SET_ON_GROUND, who, 3, 0, 0, 0);
    tell_entity(LOCK_DOORS, who, 1, 1, 0, 0);
    failed = 0;
    model_wanted(0);
    dress_start(&hunt.dresser);
    hunt.dressing = hunt.what.look.n > 0;
    hunt.stuck = 0;
    hunt.sat = hunt.forgotten = hunt.deletes = hunt.refusals = hunt.watched = 0;
    hunt.serial = 0;
    hunt.stage = THUGS_COMING;
    hunt.time = 0;
    hunt_say("the car is there", -1, "");
}

static void thugs_come(double dt)
{
    int waiting = 0;
    for (int i = 0; i < GANG; i++) {
        Thug *t = &hunt.thugs[i];
        if (!t->made || t->state == THERE || t->state == BEATEN) continue;
        t->time += dt;
        if (t->state == ASKED) {
            int state = buyer_state(t->request, t->ped);
            if (state == 2) { t->state = THERE; arm_thug(t); continue; }
            if (state == 1 && t->time < MAKE_SECONDS) { waiting = 1; continue; }
            if (state == 1) late_thugs[i] = t->request;
            t->state = NOT_YET;
        }
        if (t->tries >= HUNT_TRIES) { t->made = 0; say(VISE_LOG_ERROR, "HUNT the game would not make one of them"); continue; }
        ask_thug(i);
        waiting = 1;
    }
    if (waiting) return;
    int n = 0;
    for (int i = 0; i < GANG; i++) n += hunt.thugs[i].state == THERE;
    hunt.stage = n ? GUARDED : FREE_CAR;
    hunt_say("at the car: ", n, "");
}

static void start_shooting(const uint64_t me[2], const char *why)
{
    hunt.stage = FIGHT;
    for (int i = 0; i < GANG; i++) if (hunt.thugs[i].state == THERE && !hunt.thugs[i].armed) give_gun(&hunt.thugs[i]);
    for (int i = 0; i < GANG; i++) if (hunt.thugs[i].state == THERE) {
        thug_attacks(&hunt.thugs[i], me);
        hunt.thugs[i].blind = HUNT_BLIND / 2;
    }
    hunt_say("they fight: ", -1, why);
    send_hunt("fight", "", 0);
}

static void guard_step(const uint64_t me[2], const float mine[4])
{
    int near = 9999, car = meters_to(&hunt.car);
    if (failed) return;
    for (int i = 0; i < GANG; i++) {
        float at[4];
        Thug *t = &hunt.thugs[i];
        if (t->state != THERE) continue;
        int there = exists(t->ped);
        if (failed) return;
        if (!there || is_beaten(t->ped)) { start_shooting(me, "one of them is down"); return; }
        int away = place_of(t->ped, at) ? meters_between(mine, at) : -1;
        if (away >= 0 && away < near) near = away;
    }
    if (failed) return;
    if (near <= HUNT_SEES) start_shooting(me, "you are close");
    else if (car >= 0 && car <= HUNT_SEES) start_shooting(me, "you are close to the car");
    else if (player_drives(me)) start_shooting(me, "you are in the car");
    else if (near <= HUNT_HEARS && (is_true(IS_SHOOTING, me) || (is_true(IS_AIMING, me) && (tell_entity(IS_ARMED, me, 1, ANY_GUN, 0, 0) & 0xff))))
        start_shooting(me, "your gun");
}

static void fight_step(const uint64_t me[2], double dt)
{
    int left = 0;
    for (int i = 0; i < GANG; i++) {
        Thug *t = &hunt.thugs[i];
        if (t->state != THERE) continue;
        int out = thug_down(t, dt);
        if (failed) return;
        if (out) { thug_out(i); failed = 0; continue; }
        left++;
        if (t->down > 0) { t->runs = 0; continue; }
        if (is_true(IS_SHOOTING, t->ped)) { t->quiet = 0; t->attacks = 0; continue; }
        if (thug_looks(t, me, dt)) continue;
        t->quiet += dt;
        if (t->quiet < (t->fights ? QUIET_SECONDS : ATTACK_SECONDS) || is_dead(me)) continue;
        vise_native_ctx_v1 c = {0};
        c.arg_count = 4;
        for (int k = 0; k < 2; k++) { c.args[k] = t->ped[k]; c.args[2 + k] = me[k]; }
        int fights = look_up(IN_COMBAT, &c) && (c.returns[0] & 0xff);
        if (fights && !t->fights) {
            t->fights = 1;
            t->quiet = 0;
            if (WEAPONS[t->weapon].knife) hunt_say("one of them comes at you with a knife: ", i + 1, "");
            continue;
        }
        float at[4], mine[4];
        if (fights && WEAPONS[t->weapon].knife && place_of(t->ped, at) && place_of(me, mine) && meters_between(at, mine) <= KNIFE_REACH) {
            t->quiet = 0;
            t->attacks = 0;
            continue;
        }
        if (t->attacks < HUNT_ATTACKS) { thug_attacks(t, me); continue; }
        hunt_say("would not fight any more, so they run: ", i + 1, ""); /* never a hunt that can't end */
        tell_two(FLEE_PED, t->ped, me, 2, 0, 0, 0, 0);
        give_up(RELEASE_PED, t->ped);
        t->state = BEATEN;
        left--;
    }
    if (left) return;
    hunt.stage = FREE_CAR;
    hunt_say("nobody left at the car", -1, "");
    send_hunt("clear", "", 0);
}

/* The player has it back. Once they are out of it, the script asks for it in the garage. */
static void driven_step(const uint64_t me[2])
{
    int there = same_body(&hunt.car), inside = there && player_drives(me);
    if (failed) return;
    hunt.out_of_it = inside ? 0 : hunt.out_of_it + 1;
    if (hunt.out_of_it < 2) return;
    hunt.stage = LEFT_IT;
    hunt.left = 0;
    got_back = 0;
    if (there) tell_entity(LOCK_DOORS, hunt.car.handle, 1, 2, 0, 0); /* 2 is locked: it is about to go */
    failed = 0;
    if (there && step == IDLE) hunt.serial = street_serial(&hunt.car);
    failed = 0;
    hunt_say("the player got out", -1, "");
    send_hunt("left", "", 0);
}

/* The mission is over. gone: we looked, and the car is not there any more. */
static void hunt_over(int gone)
{
    int clearing = 0;
    for (int i = 0; i < MOST_SALES; i++) clearing |= out_sale[i].on;
    if (gone && hunt.watched) copies_start(); /* if the game makes it again within 2 minutes, that one goes too */
    if (gone) hunt_say("checked: the car is gone. Deleted: ", hunt.deletes, "");
    else say(VISE_LOG_ERROR, "HUNT the car could not be cleared away and is STILL THERE");
    hunt.car.entity = 0;
    clothes_back(&hunt.clothes);
    hunt.stage = NO_HUNT;
    send_hunt(gone ? "gone" : "stays", "", clearing);
}

/* Fades as soon as the one in the garage is there. No room in the garage: once out of sight, or after a
 * while anyway. Never with somebody in it. It only counts as gone after a look a second later. */
static void left_step(const uint64_t me[2], double dt)
{
    hunt.left += dt;
    int there = same_body(&hunt.car);
    if (failed) return;
    if (!there) {
        if (!hunt.deletes && hunt.sat && !hunt.forgotten && hunt.serial) {
            /* The game cleared it away by itself. It would make it again from its note. */
            if (step != IDLE) return;
            hunt.forgotten = 1;
            forget_street_car(0, hunt.serial);
            failed = 0;
        }
        if (!hunt.deletes || hunt.left - hunt.deleted >= HUNT_CHECK) hunt_over(1);
        return;
    }
    int away = meters_to(&hunt.car);
    int seen = ask(ON_SCREEN, &hunt.car);
    int inside = player_drives(me);
    if (failed || away < 0 || inside) return;
    if (got_back && hunt.fade > 0) {
        hunt.fade = hunt.fade > 64 ? hunt.fade - 64 : 0;
        tell_entity(ENTITY_ALPHA, hunt.car.handle, 2, (uint32_t)hunt.fade, 0, 0);
        failed = 0;
        return;
    }
    if (!got_back && !(away >= HUNT_GONE && !seen) && away < 80 && hunt.left < 60) return;
    if (step != IDLE || (hunt.deletes && hunt.left - hunt.deleted < HUNT_CHECK)) return;
    if (occupied(&hunt.car)) { failed = 0; return; }
    if (hunt.deletes >= HUNT_DELETES || hunt.refusals >= HUNT_REFUSALS) {
        give_up(RELEASE_VEHICLE, hunt.car.handle);
        hunt_over(0);
        return;
    }
    uint32_t inventory;
    if (!hunt.watched && !watch.on && !open_inventory(&inventory)) hunt.watched = copies_prepare(inventory, &hunt.car, "mission car");
    failed = 0;
    Body car = hunt.car;
    if (!drop_car(0)) { hunt.refusals++; return; }
    hunt.car = car; /* to look whether it is really gone */
    hunt.deletes++;
    hunt.deleted = hunt.left;
}

static void hunt_step(double dt)
{
    uint64_t me[2];
    float mine[4];
    if (!player_ped(me) || !place_of(me, mine)) return;
    if (hunt.stage == DRIVEN) { driven_step(me); return; }
    if (hunt.stage == LEFT_IT) { left_step(me, dt); return; }
    int away = meters_between(mine, hunt.spot);
    if (away < 0) return;
    if (away <= ARRIVED && hunt.routed) { stop_route(); hunt.routed = 0; }
    if (hunt.stage == MARKED) { make_car(away); return; }
    if (hunt.stage == CAR_COMING) { car_comes(); return; }
    int there = same_body(&hunt.car);
    if (failed) return;
    if (!there) { /* the game took it away */
        hunt.car.entity = 0;
        if (away > HUNT_COMES) { pack_up(); return; }
        say(VISE_LOG_ERROR, "HUNT the car is gone, so it is made again");
        drop_thugs(1);
        hunt.stage = MARKED;
        hunt.time = 0;
        hunt.told = 0;
        return;
    }
    int drives = player_drives(me);
    if (drives) hunt.sat = 1;
    float now[4];
    if (failed) return;
    if (drives && hunt.stage >= GUARDED && place_of(hunt.car.handle, now) && meters_between(now, hunt.at) >= HUNT_WON) { hunt_won(0); return; }
    if (away >= HUNT_GOES && !drives) { pack_up(); return; }
    if (hunt.dressing && dress(&hunt.dresser, &hunt.what.look, &hunt.car, dt)) hunt.dressing = 0;
    failed = 0;
    if (hunt.thugs[0].state == THERE && !hunt.thugs[0].armed && clothes_step(&hunt.clothes, hunt.thugs[0].ped, dt)) give_gun(&hunt.thugs[0]);
    if (hunt.stage == THUGS_COMING) { thugs_come(dt); return; }
    if (hunt.told < 2 && away <= ARRIVED) { hunt.told = 2; send_hunt("near", "", hunt.stage == GUARDED); }
    if (hunt.stage == GUARDED) guard_step(me, mine);
    else if (hunt.stage == FIGHT) fight_step(me, dt);
    else if (hunt.stage == FREE_CAR) {
        int runs = is_drivable(&hunt.car);
        if (failed) return;
        hunt.stuck = runs ? 0 : hunt.stuck + 1;
        if (hunt.stuck >= 6) hunt_won(1);
    }
}

/* People and cars asked for by a hunt that is over come after all: cleared away at once. */
static void late_ones(void)
{
    uint64_t who[2];
    for (int i = 0; i < GANG; i++) {
        if (!late_thugs[i]) continue;
        int state = buyer_state(late_thugs[i], who);
        if (state != 1) late_thugs[i] = 0;
        if (state == 2) { tell_entity(CLAIM_ENTITY, who, 2, 1, 1, 0); remove_ped(who); }
    }
    if (!late_car) return;
    int state = buyer_state(late_car, who);
    if (state != 1) late_car = 0;
    if (state != 2) return;
    Body car = {{who[0], who[1]}, entity_of(who), 0};
    if (car.entity) delete_body(&car);
}

/* No game calls unless a stolen car is being looked for. */
static void hunt_tick(double dt)
{
    int asked = __atomic_exchange_n(&hunt_asked, 0, __ATOMIC_ACQ_REL);
    if (!asked && !hunt.stage && !late_car && !any_late()) return;
    int before_us = failed;
    failed = 0;
    if (asked == 3) { /* a sale in the save before is no longer true */
        watch.on = after_sale.on = 0;
        for (int s = 0; s < MOST_SALES; s++) out_sale[s].on = 0;
    }
    loading_save = asked == 3;
    if (asked == 1) start_hunt();
    else if (asked && hunt.stage && !(asked == 2 && hunt.stage >= DRIVEN)) hunt_end(asked == 2 ? "called off" : "another save was loaded, so it is over");
    hunt.wait += dt;
    hunt.time += dt;
    double every = hunt.stage == MARKED || (hunt.stage >= DRIVEN && !(hunt.stage == LEFT_IT && got_back)) ? 1 : hunt.stage == GUARDED || hunt.stage == FIGHT ? 0.5 : 0.25;
    if (hunt.wait >= every) {
        double since = hunt.wait;
        hunt.wait = 0;
        failed = 0;
        if (late_car || any_late()) late_ones();
        failed = 0;
        if (hunt.stage) hunt_step(since);
    }
    failed = before_us;
}
