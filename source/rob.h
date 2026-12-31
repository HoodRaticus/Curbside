/* A robbery (test 14): the buyer pulls a gun when the player goes to hand the car over.
 *
 * The script decides who is a robber and rolls every chance. This part only plays it: the
 * buyer gets a gun or a knife (guns.h) and holds the player up. Then one of these:
 * - paid or refused: they shoot (or use the knife), or take the car and go
 * - the player pulls a gun: they shoot, or run away without the car
 * - the player runs: they take the car. Getting into the car makes them shoot
 * Pulled out of the car, they shoot or run. Cash you paid stays on them until you loot them.
 * The car stays the player's until the robber is out of sight. Stop them before that and it is
 * still yours. Only then does start_steal (remove.h) take it off the player,
 * after the script has confirmed that no other save was loaded in the meantime.
 *
 * No game calls without a robbery, and about four looks a second during one.
 * How to give a person a gun comes from the VISE project. Included by plugin.c after guns.h.
 */
#define WALK_AIMING    0x2CADEF1668B9A779ull /* TASK_GO_TO_ENTITY_WHILE_AIMING_AT_ENTITY */
#define FORCE_AIM      0x5B0D5C1759968CECull
#define IS_AIMING      0x4A3021953243129Dull
#define IS_SHOOTING    0x32F80E5ECB9E97D7ull
#define TARGETS_PED    0xE9977585D8076023ull /* IS_PLAYER_TARGETTING_ENTITY */
#define AIMS_AT_PED    0x978EC2DA73983EE3ull /* IS_PLAYER_FREE_AIMING_AT_ENTITY */
#define TALKS_TO       0x3CD0DB1EC11E0857ull /* GET_PLAYER_INTERACTION_TARGET_ENTITY */
#define FIGHT_PED      0xF8453B7B0E991B7Bull
#define IN_COMBAT      0x9959D871B7A60E03ull
#define FLEE_PED       0x9202831602BAE8A5ull
#define SET_ACCURACY   0xE2B62149851047A3ull
#define IS_LOOTED      0xFD17A8A9721BE166ull /* _IS_ENTITY_FULLY_LOOTED, set by the game when you search them */

#define GUN_SECONDS    4.0
#define AIM_SECONDS    2.5   /* between tries to make them aim */
#define AIM_TRIES      6
#define HOLD_SECONDS   45.0  /* the script answers for the player long before this */
#define ATTACK_SECONDS 2.5   /* between tries to make them fight */
#define ATTACK_TRIES   6     /* then they run instead */
#define QUIET_SECONDS  8.0   /* in a fight without a shot this long: told again */
#define FIGHT_SECONDS  180.0
#define RAN_AWAY       15    /* meters further off than the player has been */
#define FIGHT_ENDS     100
#define AGAIN_SECONDS  3.0   /* asks the script again whether the car may go */
#define AGAIN_TRIES    5
#define LOOT_SECONDS   300.0 /* after the robbery is over */
#define LOOT_FAR       150
#define LEAST_SUM      200
#define MOST_SUM       2000

static struct {
    int on, focus, fights, armed, nearest, tries, close, aimed, fired, fell, claims, cash;
    enum { GETS_GUN, HOLDS_UP, SHOOTS, TAKES_CAR, IS_AWAY, STEALS } stage;
    double time, wait, step;
    uint32_t a, b;
    int64_t price, sum, paid;
    uint32_t outfit; /* what they wear, see clothes.h */
    int weapon;  /* in WEAPONS */
    int face;    /* who it is, and what the car looks like: for getting it back, see hunt.h */
    Outfit look;
    Body car;
    uint64_t ped[2];
} rob;
static int32_t rob_answer; /* 1 paid, 3 refused, one more if they shoot. Set by on_ask, on any thread */
static int32_t rob_cancel; /* another save was loaded */

/* The robber who has the player's cash. */
static struct { int on, read, by_hand, down; int64_t sum; double time, wait; uint64_t ped[2]; } loot;

static void send_rob(const char *state, int64_t sum, int can, const char *text);
static void robber_down(void);

static int has_your_cash(const uint64_t who[2]) { return loot.on && loot.ped[0] == who[0] && loot.ped[1] == who[1]; }

static int player_ped(uint64_t me[2])
{
    vise_native_ctx_v1 c = {0};
    if (!look_up(PLAYER_PED_ID, &c)) return 0;
    me[0] = c.returns[0];
    me[1] = c.returns[1];
    return me[0] || me[1];
}

/* A function about one person and another, with up to four more values. */
static void tell_two(uint64_t native, const uint64_t who[2], const uint64_t to[2], uint32_t n, uint32_t x, uint32_t y, uint32_t z, uint32_t w)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 4 + n;
    c.args[0] = who[0];
    c.args[1] = who[1];
    c.args[2] = to[0];
    c.args[3] = to[1];
    c.args[4] = x;
    c.args[5] = y;
    c.args[6] = z;
    c.args[7] = w;
    look_up(native, &c);
}

static int is_true(uint64_t native, const uint64_t who[2]) { return (tell_entity(native, who, 0, 0, 0, 0) & 0xff) != 0; }

static void rob_line(const char *what, int n, const char *then)
{
    Line l = {{0}, 0};
    add(&l, "ROB ");
    add(&l, what);
    if (n >= 0) add_number(&l, n);
    add(&l, then);
    say(VISE_LOG_INFO, l.text);
}

/* Two ways to make them point the gun at you, taken in turns. The log says which one worked. */
static void take_aim(const uint64_t me[2])
{
    int way = rob.tries++ % 2;
    if (!way) {
        vise_native_ctx_v1 c = {0};
        c.arg_count = 11;
        for (int i = 0; i < 2; i++) {
            c.args[i] = rob.ped[i];
            c.args[2 + i] = c.args[4 + i] = me[i];
        }
        c.args[6] = bits(2.0f);
        c.args[7] = bits(3.0f); /* the rest stays 0: don't shoot */
        look_up(WALK_AIMING, &c);
    } else {
        tell_entity(STOP_TASKS, rob.ped, 1, 0, 0, 0);
        tell_entity(FORCE_AIM, rob.ped, 1, 1, 0, 0);
        tell_two(FACE_ENTITY, rob.ped, me, 4, 0xffffffffu, 0, 0, 0);
    }
    rob.step = 0;
}

static void draw_gun(void) { hold_weapon(rob.ped, rob.weapon); }

/* A knife can't be aimed: they come up to you with it, and stay there. */
static void threaten(const uint64_t me[2], int away)
{
    rob.step = 0;
    if (away >= 0 && away <= KNIFE_REACH) {
        if (!rob.close) { tell_two(FACE_ENTITY, rob.ped, me, 4, 0xffffffffu, 0, 0, 0); rob_line("they stand in front of you with the knife", -1, ""); }
        rob.close = 1;
        return;
    }
    rob.close = 0;
    tell_two(GO_TO_THEM, rob.ped, me, 3, 0xffffffffu, bits(2), bits(1), 0); /* walks */
}

static void lower_gun(void)
{
    tell_entity(FORCE_AIM, rob.ped, 1, 0, 0, 0);
    tell_entity(STOP_TASKS, rob.ped, 1, 0, 0, 0);
}

/* No more chance to get the cash back. */
static void loot_over(const char *why, int tell)
{
    loot.on = 0;
    if (loot.down && exists(loot.ped)) give_up(RELEASE_PED, loot.ped);
    rob_line("cash not taken back: ", -1, why);
    if (tell) send_rob("lost", loot.sum, 0, "");
}

/* Once a second while a robber has the player's cash. */
static void loot_step(void)
{
    uint64_t me[2];
    float mine[4], theirs[4];
    int there = exists(loot.ped);
    if (failed) return;
    if (!there) { if (!rob.on) loot_over("they are gone", 1); return; }
    if (!player_ped(me)) return;
    int away = place_of(me, mine) && place_of(loot.ped, theirs) ? meters_between(mine, theirs) : -1;
    if (!rob.on && (away >= LOOT_FAR || loot.time >= LOOT_SECONDS)) { loot_over(away >= LOOT_FAR ? "too far away" : "too late", 1); return; }
    if (is_dead(me)) return;
    int dead = stays_down(loot.ped) > 0;
    if (failed) return;
    if (!dead && loot.down && !rob.on) { /* got up after all */
        loot.down = 0;
        say(VISE_LOG_INFO, "ROB they got up again and run");
        tell_two(FLEE_PED, loot.ped, me, 2, 0, 0, 0, 0);
        send_off(loot.ped, 1);
    }
    if (dead && !loot.down) { loot.down = 1; rob_line("down, with your cash on them: $", (int)loot.sum, ""); }
    vise_native_ctx_v1 c = {0};
    c.arg_count = 3;
    c.args[0] = loot.ped[0];
    c.args[1] = loot.ped[1];
    int looted = look_up(IS_LOOTED, &c) && (c.returns[0] & 0xff);
    if (!loot.read) {
        loot.read = 1;
        loot.by_hand = failed || looted; /* the mark says nothing: standing over the body has to do */
        rob_line("the game's looted mark works: ", !loot.by_hand, "");
    }
    failed = 0;
    if (loot.by_hand) looted = dead && away >= 0 && away <= 1;
    if (!looted) return;
    int64_t had = wallet(0);
    if (had < 0 || wallet(loot.sum) < 0) return;
    int64_t back = wallet(0) - had;
    if (back <= 0) return; /* wallet full: tried again until they are gone */
    loot.on = 0;
    rob.paid = 0;
    if (rob.on && rob.stage == SHOOTS) robber_down(); /* searched, so the fight is over */
    else if (loot.down) give_up(RELEASE_PED, loot.ped);
    play_cash_sound(back);
    rob_line("looted. Cash back: $", (int)back, "");
    send_rob("looted", back, 0, "");
}

/* The robber leaves on foot. The car is still the player's. */
static void run_off(const char *state)
{
    uint64_t me[2];
    if (leaving.robbed) leaving.on = 0;
    rob.on = 0;
    if (exists(rob.ped)) {
        lower_gun();
        if (WEAPONS[rob.weapon].knife) brave(rob.ped, 0);
        if (player_ped(me)) tell_two(FLEE_PED, rob.ped, me, 2, 0, 0, 0, 0);
        send_off(rob.ped, 1);
    }
    rob_line("over, the robber runs and you keep the car: ", -1, state);
    send_rob(state, rob.paid, 0, "");
}

/* Killed: the car stays. The cash is on them. */
static void robber_down(void)
{
    if (leaving.robbed) leaving.on = 0;
    rob.on = 0;
    int there = exists(rob.ped);
    if (there && !loot.on) give_up(RELEASE_PED, rob.ped);
    rob_line("over, the robber is down. Cash on them: $", (int)rob.paid, "");
    send_rob("down", there ? rob.paid : 0, 0, "");
}

/* Someone just pulled out of a car does not always take it in the first time. */
static void attack(const uint64_t me[2])
{
    draw_gun(); /* it is put away in a car */
    if (WEAPONS[rob.weapon].knife) {
        brave(rob.ped, 1);
        tell_entity(COMBAT_MOVE, rob.ped, 1, 2, 0, 0); /* comes closer */
    }
    tell_two(FIGHT_PED, rob.ped, me, 4, 0, 16, 0, 0);
    tell_entity(KEEP_TASK, rob.ped, 1, 1, 0, 0);
    rob.tries++;
    rob.step = 0;
}

static void start_fight(const char *state)
{
    uint64_t me[2];
    lower_gun();
    rob.tries = rob.aimed = rob.fired = rob.fell = 0;
    if (player_ped(me)) attack(me);
    rob.stage = SHOOTS;
    rob.time = 0;
    int knife = WEAPONS[rob.weapon].knife;
    rob_line(knife ? "they come at you with the knife: " : "they shoot: ", -1, state);
    send_rob(state, 0, 0, knife ? "knife" : "");
}

/* Into the car and off, with the same steps as a buyer who paid. */
static void take_car(const char *state)
{
    if (!same_body(&rob.car)) { if (!failed) run_off("kept"); return; }
    if (leaving.on) leave_alone_now("LEAVE the last buyer was still around, handed to the game", 0);
    lower_gun();
    if (WEAPONS[rob.weapon].knife) brave(rob.ped, 0);
    leaving.car = rob.car;
    leaving.ped[0] = rob.ped[0];
    leaving.ped[1] = rob.ped[1];
    leaving.on = leaving.robbed = 1;
    leaving.placed = 0;
    leaving.wait = 0;
    tell_entity(LOCK_DOORS, rob.car.handle, 1, 1, 0, 0);
    speak(rob.ped, SAY_INSULT, SAY_TAUNT, "insult");
    get_in();
    rob.stage = TAKES_CAR;
    rob_line("they take the car: ", -1, state);
    send_rob(state, 0, 0, "");
}

/* From leave_step: they got away with it, or did not. 1: away, 0: stopped,
 * -1: out of the car, which makes them shoot or run. */
static void rob_over(int gone, const char *why)
{
    rob_line(why, -1, gone > 0 ? ". They got away" : "");
    if (gone < 0 && rob.fights && exists(rob.ped) && !stays_down(rob.ped)) {
        leaving.on = 0;
        start_fight("shoot");
        return;
    }
    if (gone <= 0) {
        if (exists(rob.ped) && !stays_down(rob.ped)) run_off("kept");
        else robber_down();
        return;
    }
    leaving.on = 0;
    rob.stage = IS_AWAY;
    rob.tries = 1;
    rob.step = 0;
    send_rob("away", 0, 0, "");
}

/* The car is off the player's list, or that failed. */
static void rob_finished(int ok, const char *text)
{
    rob.on = 0;
    send_rob(ok ? "gone" : "failed", ok ? rob.paid : 0, 0, text);
}

static void reach(void)
{
    if (give_weapon(rob.ped, rob.weapon)) rob_line("the buyer reaches for: ", -1, WEAPONS[rob.weapon].name);
    else say(VISE_LOG_ERROR, "ROB the game would not give them a gun");
}

/* The player confirmed the deal with a robber. Everything a sale needs is checked first, so the
 * gun only comes out when the car really could change hands. */
static void start_rob(uint32_t a, uint32_t b, int64_t price, int claims, int cash, int fights, int weapon)
{
    if (meet.state != STANDING) { start_sell(a, b, price, claims, 1, cash); return; } /* nobody there to rob you */
    charged = 0;
    const char *why = check_target(a, b, price, claims, 1, cash);
    if (why) { finish(0, why, "", ""); return; }
    rob.on = 1;
    rob.stage = GETS_GUN;
    rob.time = rob.wait = 0;
    rob.a = a;
    rob.b = b;
    rob.price = price;
    rob.claims = claims;
    rob.cash = cash;
    rob.fights = fights;
    rob.weapon = weapon;
    rob.paid = 0;
    rob.car = body;
    rob.face = meet.face;
    take_look(&body, &rob.look);
    rob.ped[0] = meet.buyer[0];
    rob.ped[1] = meet.buyer[1];
    rob.outfit = outfit_of(rob.ped);
    __atomic_store_n(&rob_answer, 0, __ATOMIC_RELEASE);
    reach();
}

/* They have the gun. From here on they are no longer the buyer of the meeting. */
static void hold_up(void)
{
    uint64_t me[2];
    float mine[4], theirs[4];
    if (!player_ped(me)) return;
    int64_t carried = wallet(0);
    rob.sum = carried / 2 / 50 * 50;
    if (rob.sum < LEAST_SUM) rob.sum = LEAST_SUM;
    if (rob.sum > MOST_SUM) rob.sum = MOST_SUM;
    meet_end(1);
    if (loot.on) loot_over("another robber", 1);
    draw_gun();
    tell_entity(SET_ACCURACY, rob.ped, 1, 40, 0, 0);
    rob.close = 0;
    tell_entity(SET_FIGHTING, rob.ped, 2, 107, 1, 0); /* never reloads for lack of bullets */
    tell_entity(SET_FIGHTING, rob.ped, 2, 8, 0, 0);   /* does not flee by itself */
    rob.armed = (tell_entity(IS_ARMED, me, 1, ANY_GUN, 0, 0) & 0xff) != 0;
    rob.nearest = place_of(me, mine) && place_of(rob.ped, theirs) ? meters_between(mine, theirs) : 0;
    rob.stage = HOLDS_UP;
    rob.time = 0;
    rob.tries = rob.aimed = rob.focus = 0;
    if (WEAPONS[rob.weapon].knife) threaten(me, rob.nearest);
    else take_aim(me);
    speak(rob.ped, SAY_TAUNT, SAY_INSULT, "threat");
    rob_line("held up, they want $", (int)rob.sum, rob.armed ? ". You already hold a gun" : "");
    send_rob("gun", rob.sum, carried >= rob.sum, "");
}

/* The player hands over the cash. Whatever really left the wallet counts. */
static void take_cash(void)
{
    int64_t had = wallet(0);
    if (had < rob.sum) return;
    wallet(-rob.sum);
    int64_t now = wallet(0);
    rob.paid = now >= 0 && now < had ? had - now : 0;
    rob_line("cash taken: $", (int)rob.paid, "");
    if (rob.paid) {
        loot.on = 1;
        loot.read = loot.by_hand = loot.down = 0;
        loot.sum = rob.paid;
        loot.time = loot.wait = 0;
        loot.ped[0] = rob.ped[0];
        loot.ped[1] = rob.ped[1];
    }
    send_rob("paid", rob.paid, 0, "");
}

/* Does the player focus on the robber? 2: the game says so. 1: only turned towards them, so the script
 * also wants the right mouse button held. */
static int focus_on(const uint64_t me[2])
{
    static _Alignas(16) uint64_t out[4];
    vise_native_ctx_v1 t = {0}, a = {0}, i = {0}, f = {0};
    t.arg_count = 4;
    a.arg_count = 3;
    t.args[1] = a.args[1] = rob.ped[0];
    t.args[2] = a.args[2] = rob.ped[1];
    if (look_up(TARGETS_PED, &t) && (t.returns[0] & 0xff)) return 2;
    if (look_up(AIMS_AT_PED, &a) && (a.returns[0] & 0xff)) return 2;
    out[0] = out[1] = 0;
    i.arg_count = 4;
    i.args[1] = address(out);
    if (look_up(TALKS_TO, &i) && (i.returns[0] & 0xff) && out[0] == rob.ped[0] && out[1] == rob.ped[1]) return 1;
    f.arg_count = 5;
    for (int k = 0; k < 2; k++) { f.args[k] = me[k]; f.args[2 + k] = rob.ped[k]; }
    f.args[4] = bits(40.0f); /* degrees */
    return look_up(FACES_PED, &f) && (f.returns[0] & 0xff);
}

static void hold_step(const uint64_t me[2], int away)
{
    int answer = __atomic_exchange_n(&rob_answer, 0, __ATOMIC_ACQ_REL);
    int armed = (tell_entity(IS_ARMED, me, 1, ANY_GUN, 0, 0) & 0xff) != 0;
    int threatens = armed && (!rob.armed || is_true(IS_AIMING, me) || is_true(IS_SHOOTING, me));
    if (!armed) rob.armed = 0;
    int moved = !same_body(&rob.car), sits = !moved && occupied(&rob.car);
    if (failed) return;
    if (is_dead(me)) { take_car("leaves"); return; }
    if (is_true(IS_SHOOTING, rob.ped)) { start_fight("shoot"); return; }
    if (threatens) {
        say(VISE_LOG_INFO, "ROB you pulled a gun");
        if (rob.fights) start_fight("shoot");
        else run_off("flees");
        return;
    }
    if (moved) { run_off("kept"); return; }
    if (sits) { say(VISE_LOG_INFO, "ROB you got into the car"); start_fight("shoot"); return; }
    if (away >= 0 && away < rob.nearest) rob.nearest = away;
    if (away >= rob.nearest + RAN_AWAY) { take_car("ran"); return; }
    if (answer) {
        if (answer <= 2) take_cash();
        if (answer % 2 == 0) start_fight("shoot");
        else take_car("leaves");
        return;
    }
    if (rob.time >= HOLD_SECONDS) { take_car("leaves"); return; }
    int focus = focus_on(me);
    if (focus != rob.focus) {
        rob.focus = focus;
        rob_line("your focus on them: ", focus, "");
        send_rob("focus", focus, 0, "");
    }
    if (WEAPONS[rob.weapon].knife) {
        if (away >= 0 && (rob.step >= AIM_SECONDS || (!rob.close && away <= KNIFE_REACH))) threaten(me, away);
        return;
    }
    if (rob.step < AIM_SECONDS || rob.aimed) return;
    if (is_true(IS_AIMING, rob.ped)) {
        rob.aimed = 1;
        rob_line("they point the gun at you, try ", rob.tries, "");
    } else if (rob.tries < AIM_TRIES) take_aim(me);
    else { rob.aimed = 1; say(VISE_LOG_ERROR, "ROB they would not point the gun"); }
}

static void rob_step(void)
{
    uint64_t me[2];
    float mine[4], theirs[4];
    if (rob.stage == GETS_GUN) {
        if (!meeting_for(rob.a, rob.b) || meet.state != STANDING) { rob.on = 0; finish(0, "Your buyer is gone", "", ""); return; }
        if (!exists(rob.ped) || is_dead(rob.ped)) return; /* buyer_step ends the meeting in a moment */
        if (tell_entity(HAS_WEAPON, rob.ped, 3, WEAPONS[rob.weapon].id, 0, 0) & 0xff) { hold_up(); return; }
        if (rob.time < GUN_SECONDS) return;
        if (rob.weapon) { /* the one that has always worked */
            rob_line("they did not get it: ", -1, WEAPONS[rob.weapon].name);
            rob.weapon = 0;
            rob.time = 0;
            reach();
            return;
        }
        rob.on = 0;
        say(VISE_LOG_ERROR, "ROB no gun, so it is an ordinary sale");
        start_sell(rob.a, rob.b, rob.price, rob.claims, 1, rob.cash);
        return;
    }
    if (rob.stage == IS_AWAY) {
        if (rob.step < AGAIN_SECONDS) return;
        rob.step = 0;
        if (rob.tries++ < AGAIN_TRIES) send_rob("away", 0, 0, "");
        else run_off("kept");
        return;
    }
    if (rob.stage != HOLDS_UP && rob.stage != SHOOTS) return; /* leave_step or remove.h is at it */
    int there = exists(rob.ped);
    if (failed) return;
    int down = there ? stays_down(rob.ped) : 1;
    if (failed) return;
    if (down > 0) { robber_down(); return; }
    if (down < 0) { rob.fell = 1; rob.aimed = 0; return; }
    if (!player_ped(me)) return;
    int away = place_of(me, mine) && place_of(rob.ped, theirs) ? meters_between(mine, theirs) : -1;
    if (rob.stage == HOLDS_UP) { hold_step(me, away); return; }
    if (is_dead(me)) { say(VISE_LOG_INFO, "ROB you were shot"); take_car("leaves"); }
    else if (failed) return;
    else if (away >= FIGHT_ENDS && same_body(&rob.car) && meters_to(&rob.car) < 10 && occupied(&rob.car)) run_off("kept"); /* you drove off in it */
    else if (away >= FIGHT_ENDS) take_car("ran");
    else if (rob.time >= FIGHT_SECONDS) take_car("leaves");
    else if (rob.fell) { rob.fell = 0; attack(me); } /* back up: told again at once */
    else if (is_true(IS_SHOOTING, rob.ped)) {
        if (!rob.fired) say(VISE_LOG_INFO, "ROB they fired at you");
        rob.fired = rob.aimed = 1;
        rob.step = 0;
    } else if (rob.step >= (rob.aimed ? QUIET_SECONDS : ATTACK_SECONDS)) {
        vise_native_ctx_v1 c = {0};
        c.arg_count = 4;
        for (int i = 0; i < 2; i++) { c.args[i] = rob.ped[i]; c.args[2 + i] = me[i]; }
        int was = rob.aimed;
        rob.aimed = look_up(IN_COMBAT, &c) && (c.returns[0] & 0xff);
        if (rob.aimed && !was) { rob_line("they fight, try ", rob.tries, ""); rob.tries = 0; rob.step = 0; }
        else if (rob.aimed && WEAPONS[rob.weapon].knife && away >= 0 && away <= KNIFE_REACH) rob.step = 0; /* told again, they would stop in mid-stab */
        else if (rob.tries < ATTACK_TRIES || rob.aimed) {
            if (was) say(VISE_LOG_INFO, "ROB no shot for a while, told to fight again");
            attack(me);
        } else if (is_true(PED_KNOCKED, rob.ped)) { say(VISE_LOG_INFO, "ROB out cold"); robber_down(); }
        else { say(VISE_LOG_ERROR, "ROB they would not fight, so they run"); run_off("kept"); }
    }
}

static void rob_tick(double dt)
{
    int cancel = __atomic_exchange_n(&rob_cancel, 0, __ATOMIC_ACQ_REL);
    if (!rob.on && !loot.on) return;
    int before_us = failed;
    failed = 0;
    if (loot.on) {
        if (!rob.on) loot.time += dt;
        loot.wait += dt;
        if (cancel) loot_over("another save was loaded", 0);
        else if (loot.wait >= 1) { loot.wait = 0; loot_step(); failed = 0; }
    }
    if (!rob.on) { failed = before_us; return; }
    if (cancel && rob.stage != STEALS) {
        rob.on = 0;
        if (leaving.robbed) leaving.on = 0;
        if (rob.stage != GETS_GUN) remove_ped(rob.ped);
        say(VISE_LOG_INFO, "ROB another save was loaded, so it is over");
    }
    rob.time += dt;
    rob.step += dt;
    rob.wait += dt;
    if (rob.on && rob.wait >= 0.25) { rob.wait = 0; rob_step(); }
    failed = before_us;
}

/* The script agrees that the car is lost. */
static void robber_keeps(uint32_t a, uint32_t b)
{
    if (!rob.on || rob.stage != IS_AWAY || rob.a != a || rob.b != b) return;
    rob.stage = STEALS;
    if (loot.on) loot_over("gone with the car", 0);
    remove_ped(rob.ped);
    failed = 0;
    start_steal(a, b);
}
