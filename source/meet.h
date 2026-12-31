/* Meeting a private buyer (test 10).
 *
 * A spot by a road a short drive away is marked on the map. The buyer is only put there
 * while the player is near, and taken away again when the player leaves. remove.h does the
 * sale itself. Then the buyer gets in and drives off, and both are deleted out of sight.
 * If the game will not make a person, the car can still be handed over at the spot.
 *
 * If the car was crashed on the way, the buyer still comes, complains and pays less. The
 * script works out the lower price, and good_ask checks it like any other.
 *
 * About one look a second, and none without a meeting. A new person arrives hidden, and
 * only one that was claimed can be deleted: both worked out by the VISE project.
 * Included by plugin.c after blips.h and used.h.
 */
#define NEAREST_ROAD    0x34DBCCABDC3002B3ull /* GET_CLOSEST_VEHICLE_NODE_WITH_HEADING */
#define ROAD_HERE       0x03AC94F6EDA40B54ull /* IS_POINT_ON_ROAD */
#define LOAD_GROUND     0x9D5FCC36F5C8DF0Eull /* REQUEST_COLLISION_AT_COORD */
#define MOVE_TO         0x53E25C7ADC65CCAEull /* SET_ENTITY_COORDS_NO_OFFSET */
#define ROAD_KIND       0x578EFCBCA05A775Eull /* GET_VEHICLE_NODE_PROPERTIES */
#define SAFE_PLACE      0x75BE663549E37178ull /* GET_SAFE_COORD_FOR_PED */
#define GROUND_HEIGHT   0x9CE61954D5D63565ull
#define MAKE_PED        0x5649534554525031ull /* VISE::_CREATE_PED_TRACKED */
#define MAKE_RESULT     0x5649534554525231ull
#define MAKE_RELEASE    0x5649534554525831ull
#define SHOW_ENTITY     0x37B27ED0E86B4B03ull
#define ENTITY_ALPHA    0xE2618458F20896D4ull
#define IGNORE_EVENTS   0x9268240B607556B2ull /* so a horn or a shot doesn't scare them off */
#define KEEP_TASK       0xF043FD1068E2C789ull
#define FACE_ENTITY     0xEEACAC53A52DC2BFull /* TASK_TURN_PED_TO_FACE_ENTITY */
#define FACE_HEADING    0x6780E0C26C46C5C8ull /* TASK_ACHIEVE_HEADING, in radians */
#define POINTS_TO       0xA44F6468DBED263Full /* GET_ENTITY_FORWARD_VECTOR */
#define TURN_TRIES      6
#define TURN_WAIT       2   /* looks, about a second each, before asking again */
#define FACES_PED       0xF5ABA55C28E9B624ull /* within some degrees */
#define STAND_STILL     0x126CE6A66E641EC1ull
#define ENTER_VEHICLE   0xB92F63573DF1AF55ull
#define PUT_IN_VEHICLE  0x61E3F9C208A4F29Dull
#define DRIVE_AROUND    0x62CC82FFB7FEBD6Aull /* TASK_VEHICLE_DRIVE_WANDER */
#define ENGINE_ON       0x3465D18749B305EBull
#define LOCK_DOORS      0xF8A2AA2669087595ull
#define PED_DEAD        0x7736AFC7CCE82124ull
#define ON_SCREEN       0x272487E09EC3EA2Aull
#define DELETE_PED      0x066C9A3A33F10EBFull
#define RELEASE_PED     0xC9AB631CDA6A22BDull
#define RELEASE_VEHICLE 0xBE729DC69D64058Bull
#define WALK_AROUND     0xD8B095E444631F88ull /* TASK_WANDER_STANDARD */
#define STOP_TASKS      0xE9500D321E10C3EDull
#define GO_STRAIGHT     0xB0E190742894A84Bull /* TASK_GO_STRAIGHT_TO_COORD */
#define HAND_OVER       0x7446FD70077FF260ull /* _TASK_HANDOVER */

#define ISLAND          14  /* meters further out without a road, then it is the side of the road */
#define SPOT_NEAREST    120 /* meters from the player */
#define SPOT_FURTHEST   900
#define LONG_WAY        20  /* percent of the spots that are further away than that (HoodRaticus) */
#define LONG_FURTHEST   1500 /* the game keeps nearly all roads loaded up to here (recordings) */
#define BUYER_COMES     120 /* the buyer is made when the player is this close */
#define BUYER_GOES      300
#define FLOOR_SECONDS   5   /* near the buyer but on another floor for this long: told so */
#define ARRIVED         40
#define HAND_DISTANCE   25  /* from the car to the buyer, or to the spot without one */
#define TOO_CLOSE       20  /* closer than this a buyer is not moved any more */
#define SETTLE_TRIES    60
#define TALKS           15  /* close enough to hear the buyer */
#define SETTLE_SECONDS  10.0 /* after a teleport the game is still loading the place */
#define GIVE_SECONDS    3.0
#define MAKE_SECONDS    15.0
#define WALK_SECONDS    20.0
#define DRIVE_SECONDS   120.0
#define DRIVE_SPEED     12.0f /* meters per second */
#define ROBBER_SPEED    20.0f
#define CHASE_SECONDS   300.0 /* how long you can follow a robber before the car counts as lost */
#define DRIVE_FLAGS     0x104083u /* the game's own: stop for cars, people and lights */
/* A robber is in a hurry (HoodRaticus, 30 December 2026: slightly). The calm style also keeps to the speed limit, 10 mph in a lot
 * or garage. Names of the bits: found by their hashes in the game. Still stops for people and cars, and steers around
 * them and around things; no speed limits, no traffic lights. */
#define DF_STOP_CARS     0x1u
#define DF_STOP_PEOPLE   0x2u
#define DF_STEER_CARS    0x4u
#define DF_STEER_PEOPLE  0x10u
#define DF_STEER_THINGS  0x20u
#define DF_CHANGE_LANES  0x100000u
#define ROBBER_FLAGS (DF_STOP_CARS | DF_STOP_PEOPLE | DF_STEER_CARS | DF_STEER_PEOPLE | DF_STEER_THINGS | DF_CHANGE_LANES)

/* People from this game's own list of pedestrians. */
static const uint64_t BUYERS[] = {
    0x6F4A92E77592F563ull, 0x359C45C3DC9C9E9Cull, 0x1DAA0FB76A94FC2Cull, 0x2BCA866CE8670F3Eull,
    0x66EC502F0BDDFF4Bull, 0xA2BA3CCB97F41210ull, 0x09F52475B7518AE5ull, 0xB18C7DFA250214B5ull,
};

typedef enum { NOBODY, COMING, STANDING, ALONE } Buyer; /* ALONE: no person could be made */

static struct {
    int on, routed, told, tries, face, upset, greeted, settling, moves, turns, turn_wait;
    int place;                   /* STREET, LOT, ALLEY or GARAGE */
    int floor;                   /* the player was told to go 1 up, -1 down */
    double floor_from;           /* since when they are near, on another floor. 0: they are not */
    int blind, walks, walking;   /* looks without seeing the player, times they came over, looks left of coming over */
    Buyer state;
    uint32_t a, b, blip, request, seed;
    double wait, time;
    float spot[4], heading;
    float last[4];               /* where the player was at the last look */
    double last_look, calm_from; /* no buyer is made before calm_from */
    uint64_t buyer[2];
} meet;
static uint32_t late_request; /* a person asked for by a meeting that is over */
static int32_t meet_cancel;   /* 1 another save, 2 called off. Set by on_ask, on any thread */
static double meet_clock;

static struct { int on, robbed; enum { GIVING, TO_CAR, ON_ROAD, REMOVED } stage; int placed; double time, wait; Body car; uint64_t ped[2]; } leaving;

static void rob_over(int gone, const char *why); /* rob.h */
static int has_your_cash(const uint64_t who[2]);  /* rob.h */
static void send_meet(const char *state, const char *text, int meters);
static int open_place(const float car[4], float at[4], const uint64_t ignore[2]); /* sight.h */
static int no_car_there(const float from[4], const float at[4], const uint64_t ignore[2]);
static int comes_over(const float me[4]);

static uint32_t bits(float f) { union { float f; uint32_t u; } v = {f}; return v.u; }

/* Calls a function on a person or car, with up to three more values. */
static uint64_t tell_entity(uint64_t native, const uint64_t who[2], uint32_t n, uint32_t x, uint32_t y, uint32_t z)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2 + n;
    c.args[0] = who[0];
    c.args[1] = who[1];
    if (n > 0) c.args[2] = x;
    if (n > 1) c.args[3] = y;
    if (n > 2) c.args[4] = z;
    return look_up(native, &c) ? c.returns[0] : 0;
}

/* These want the address of the handle, and write over it. */
static void give_up(uint64_t native, const uint64_t who[2])
{
    static _Alignas(16) uint64_t cell[4];
    vise_native_ctx_v1 c = {0};
    cell[0] = who[0];
    cell[1] = who[1];
    c.arg_count = 1;
    c.args[0] = address(cell);
    look_up(native, &c);
}

static int exists(const uint64_t who[2]) { return (who[0] || who[1]) && (tell_entity(ENTITY_EXISTS, who, 0, 0, 0, 0) & 0xff); }
static int is_dead(const uint64_t who[2]) { return (tell_entity(PED_DEAD, who, 1, 1, 0, 0) & 0xff) != 0; }

#define PED_DOWNED     0xD9AFB32292EBFD3Bull /* _IN_DOWNED_MOTION_STATE */
#define PED_KNOCKED    0x153112DE9E89808Cull /* WAS_PED_KNOCKED_OUT */
#define PED_LIMP       0xA7E3A4AAB81B1688ull /* IS_PED_RAGDOLL */

/* Dead, dying on the ground, or knocked out. Someone shot down is not always dead for the game. */
static int is_beaten(const uint64_t who[2])
{
    return is_dead(who) || (tell_entity(PED_DOWNED, who, 0, 0, 0, 0) & 0xff)
        || ((tell_entity(PED_KNOCKED, who, 0, 0, 0, 0) & 0xff) && (tell_entity(PED_LIMP, who, 0, 0, 0, 0) & 0xff));
}

/* Knocked over is not beaten: someone who hits their head on the way out of a car gets up again.
 * 1: dead, or down for a few seconds. -1: on the ground, too early to tell. 0: on their feet. */
#define DOWN_SECONDS  6.0 /* a fall can take a while. Up sooner, they go on at once */
#define STAND_SECONDS 2.0
#define IS_ARMED     0xF5C1568E3496F097ull
#define ANY_GUN      6 /* guns and explosives, not fists or knives */
static struct { int on, wrong; double since; uint64_t ped[2]; } fallen;
static int stays_down(const uint64_t who[2])
{
    if (is_dead(who)) return 1;
    int same = fallen.on && fallen.ped[0] == who[0] && fallen.ped[1] == who[1];
    if (same && fallen.wrong) return 0;
    if (!is_beaten(who)) {
        if (same) { fallen.on = 0; if (!failed) say(VISE_LOG_INFO, "ROB back on their feet"); }
        return 0;
    }
    if (!same) {
        fallen.on = 1;
        fallen.wrong = 0;
        fallen.since = meet_clock;
        fallen.ped[0] = who[0];
        fallen.ped[1] = who[1];
        say(VISE_LOG_INFO, (tell_entity(PED_DOWNED, who, 0, 0, 0, 0) & 0xff) ? "ROB on the ground: downed" : "ROB on the ground: knocked over");
    }
    double lies = meet_clock - fallen.since;
    if (lies < STAND_SECONDS) return -1;
    /* Fresh out of the car, not limp and holding a gun: standing there, whatever the game calls it. */
    if (leaving.on && leaving.robbed && !(tell_entity(PED_LIMP, who, 0, 0, 0, 0) & 0xff)
        && (tell_entity(IS_ARMED, who, 1, ANY_GUN, 0, 0) & 0xff) && !failed) {
        fallen.wrong = 1;
        say(VISE_LOG_INFO, "ROB called down, but they stand there with a gun");
        return 0;
    }
    return lies >= DOWN_SECONDS ? 1 : -1;
}

#include "sounds.h"

static int player_place(float at[4])
{
    vise_native_ctx_v1 c = {0};
    return look_up(PLAYER_PED_ID, &c) && (c.returns[0] || c.returns[1]) && place_of(c.returns, at);
}

/* Close enough for stepping a few meters to the side. */
static float sine(float x)
{
    while (x > 3.1415927f) x -= 6.2831853f;
    while (x < -3.1415927f) x += 6.2831853f;
    return x * (1.2732395f - 0.4052847f * (x < 0 ? -x : x));
}

/* ---- the spot ---- */

/* careful 1: only a normal street, so no highway, tunnel, junction or dirt road. -1: anything but a highway. 0: anything. */
static int road_near(const float want[4], int careful, float out[4], float *heading)
{
    _Alignas(16) float at[8] = {0};
    _Alignas(16) float turn[4] = {0};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 5;
    put_place(&c, 0, want);
    c.args[2] = address(at);
    c.args[3] = address(turn);
    c.args[4] = careful > 0 ? 0 : 1;
    if (!look_up(NEAREST_ROAD, &c) || !(c.returns[0] & 0xff)) return 0;
    if (careful) {
        _Alignas(16) uint32_t busy[4] = {0}, kind[4] = {0};
        vise_native_ctx_v1 k = {0};
        k.arg_count = 4;
        put_place(&k, 0, at);
        k.args[2] = address(busy);
        k.args[3] = address(kind);
        if (!look_up(ROAD_KIND, &k) || !(k.returns[0] & 0xff) || (kind[0] & (careful > 0 ? 0x40u | 0x10 | 0x80 | 0x01 : 0x40u))) return 0;
    }
    for (int i = 0; i < 3; i++) out[i] = at[i];
    out[3] = 0;
    *heading = turn[0] > -7 && turn[0] < 7 ? turn[0] : 0;
    return 1;
}

/* The road close to `want` to wait at. pass 0: a quiet street. 1: a normal one, away from highways. 2: whatever is no highway. */
static int street_near(const float want[4], int pass, float out[4], float *heading)
{
    static const int LEAST[3] = {3, 2, 1};
    return road_near(want, pass < 2 ? 1 : -1, out, heading) && street_kind(out) >= LEAST[pass];
}

/* The spots this buyer was already asked to change, the newest first. With only the last one left out, asking again went
 * back and forth between the same two or three streets (HoodRaticus, 31 December 2026). */
#define MOST_REFUSED 8
static float refused[MOST_REFUSED][4];
static int refused_n;

static void refuse(const float at[4])
{
    if (refused_n < MOST_REFUSED) refused_n++;
    for (int i = refused_n - 1; i > 0; i--)
        for (int k = 0; k < 4; k++) refused[i][k] = refused[i - 1][k];
    for (int k = 0; k < 4; k++) refused[0][k] = at[k];
}

/* Which refused spot is this? 0 is the last one, -1 none. */
static int which_refused(const float at[4])
{
    for (int i = 0; i < refused_n; i++)
        if (meters_between(refused[i], at) < 100) return i;
    return -1;
}

/* Other directions and distances each time. If every street around was refused already, the one from longest ago. */
static int pick_spot(const float me[4], int long_way, float out[4], float *heading)
{
    static const float WAY[2][8][2] = {
        {{1, 0}, {.7f, .7f}, {0, 1}, {-.7f, .7f}, {-1, 0}, {-.7f, -.7f}, {0, -1}, {.7f, -.7f}},
        {{.92f, .38f}, {.38f, .92f}, {-.38f, .92f}, {-.92f, .38f}, {-.92f, -.38f}, {-.38f, -.92f}, {.38f, -.92f}, {.92f, -.38f}},
    };
    static const int FAR[5] = {400, 550, 280, 180, 700}, LONG[5] = {1200, 1100, 1300, 1000, 1400};
    int first = roll((int)(meet_clock * 100), (int)++meet.seed, 21, 16), oldest = 0, back = 0;
    float scale = .8f + .05f * (float)roll((int)(meet_clock * 100), (int)meet.seed, 27, 9), other[4] = {0}, turn = 0;
    for (int pass = long_way ? -1 : 0; pass < 3 && !back; pass++) /* -1: far away, and only where the road map knows the street */
        for (int d = 0; d < 5; d++)
            for (int k = 0; k < 8 && !failed; k++) {
                const float *way = WAY[(first / 8 + d) % 2][(first + k * 3) % 8];
                float far = pass < 0 ? (float)LONG[d] : (float)FAR[d] * scale, want[4] = {me[0] + way[0] * far, me[1] + way[1] * far, me[2], 0};
                if (!street_near(want, pass < 0 ? 0 : pass, out, heading)) continue;
                int away = meters_between(me, out), before = which_refused(out);
                if (away < (pass < 0 ? SPOT_FURTHEST : SPOT_NEAREST) || away > (pass < 0 ? LONG_FURTHEST : SPOT_FURTHEST)) continue;
                if (before < 0) return away;
                if (pass < 0) continue;
                if (before <= oldest) continue;
                oldest = before;
                back = away;
                turn = *heading;
                for (int i = 0; i < 4; i++) other[i] = out[i];
            }
    for (int i = 0; back && i < 4; i++) out[i] = other[i];
    if (back) *heading = turn;
    return back;
}

/* The kind of place this buyer wants. No alley around here: a lot, and no lot: the street. A spot from before only comes
 * back when there is nothing else, and never the last one. */
static int pick_meeting(int *place, const float me[4], float out[4], float *heading)
{
    int long_way = roll((int)(meet_clock * 100), (int)++meet.seed, 28, 100) < LONG_WAY;
    for (int kind = *place; kind > STREET; kind--) {
        int away = long_way ? find_place(kind, me, refused, refused_n, SPOT_FURTHEST, LONG_FURTHEST, 1, 24, out, heading) : 0;
        if (!away) away = find_place(kind, me, refused, refused_n, SPOT_NEAREST, SPOT_FURTHEST, 1, 24, out, heading);
        if (!away && refused_n > 1) away = find_place(kind, me, refused, 1, SPOT_NEAREST, SPOT_FURTHEST, 1, 24, out, heading);
        if (away) { *place = kind == LOT && in_garage ? GARAGE : kind; return away; }
    }
    *place = STREET;
    return pick_spot(me, long_way, out, heading);
}

static int on_road(const float at[4])
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    put_place(&c, 0, at);
    return look_up(ROAD_HERE, &c) && (c.returns[0] & 0xff);
}

/* Beside the road, seen from `from`: no road here, and none further out either. The painted island between two directions is
 * no road to the game, and a buyer stood on one (HoodRaticus, 31 December 2026). */
static int beside_road(const float from[4], const float at[4])
{
    if (on_road(at)) return 0;
    float x = at[0] - from[0], y = at[1] - from[1], long2 = x * x + y * y;
    if (long2 < 1) return 1;
    float one = 1 / root(long2);
    for (int d = 2; d <= ISLAND; d += 2) {
        float p[4] = {at[0] + (float)d * one * x, at[1] + (float)d * one * y, at[2], 0};
        if (on_road(p)) return 0;
    }
    return 1;
}

/* The ground under a point. Only known once the game has loaded the place. */
static int ground_under(const float at[4], float *height)
{
    _Alignas(16) float ground[4] = {0};
    float from[4] = {at[0], at[1], at[2] + 1, 0};
    vise_native_ctx_v1 g = {0};
    g.arg_count = 4;
    put_place(&g, 0, from);
    g.args[2] = address(ground);
    if (!look_up(GROUND_HEIGHT, &g) || !(g.returns[0] & 0xff)) return 0;
    float up = ground[0] - at[2];
    if (!(up > -6 && up < 6)) return 0;
    *height = ground[0];
    return 1;
}

/* Off the road: where the game says people can stand, tried from the middle of the road outwards on both sides, or
 * else plain steps to the side. In an alley or a lot closer by. Never with a wall or a tall bush between them and
 * the spot, once the ground is loaded and that can be told.
 * 1: a good place. 3: off the road, but with more road behind it. 2: the closest in plain view, maybe on the road. 0: nothing is known, so the edge. */
static int find_stand(float at[4])
{
    static const int FAR_OFF[11] = {0, 7, -7, 10, -10, 13, -13, 16, -16, 20, -20}, CLOSE_BY[11] = {0, 3, -3, 4, -4, 5, -5, 6, -6, 7, -7};
    const int *side = meet.place == STREET ? FAR_OFF : CLOSE_BY;
    float x = sine(meet.heading + 1.5707963f), y = sine(meet.heading), ground = meet.spot[2];
    vise_native_ctx_v1 who = {0};
    int known = ground_under(meet.spot, &ground) && look_up(PLAYER_PED_ID, &who);
    float middle[4] = {meet.spot[0], meet.spot[1], ground, 0};
    for (int turn = 0; turn < (meet.place == STREET ? 4 : 2); turn++) /* on a street first where no more road follows further out */
        for (int plain = turn & 1, i = plain; i < 11 && !failed; i++) {
            _Alignas(16) float out[8] = {0};
            float want[4] = {meet.spot[0] + (float)side[i] * x, meet.spot[1] + (float)side[i] * y, meet.spot[2], 0};
            if (!plain) {
                vise_native_ctx_v1 c = {0};
                c.arg_count = 5;
                put_place(&c, 0, want);
                c.args[2] = 1;
                c.args[3] = address(out);
                if (!look_up(SAFE_PLACE, &c) || !(c.returns[0] & 0xff)) continue;
                int away = meters_between(meet.spot, out);
                if (away < 0 || away > (meet.place == STREET ? 22 : 9)) continue;
                if (meet.place != STREET && flat2(meet.spot, out) < 4) continue; /* the car goes there */
                for (int k = 0; k < 3; k++) want[k] = out[k];
            }
            if (meet.place == STREET && turn < 2 ? !beside_road(meet.spot, want) : on_road(want)) continue;
            float below = want[2] - (plain ? 0 : 1); /* the game's safe place is already a meter up (log, 30 December) */
            ground_under(want, &below);
            want[2] = below;
            if (known && !open_place(middle, want, who.returns)) continue;
            if (known && (meet.place == LOT || meet.place == GARAGE) && !no_car_there(middle, want, who.returns)) continue;
            for (int k = 0; k < 2; k++) at[k] = want[k];
            at[2] = below + 1; /* the middle of a person, not the feet */
            return turn < 2 ? 1 : 3;
        }
    for (int d = 6; known && d >= 2; d--)
        for (int s = 1; s >= -1; s -= 2) {
            float want[4] = {meet.spot[0] + (float)(s * d) * x, meet.spot[1] + (float)(s * d) * y, ground, 0};
            if (!open_place(middle, want, who.returns)) continue;
            for (int k = 0; k < 2; k++) at[k] = want[k];
            at[2] = want[2] + 1;
            return 2;
        }
    float off = meet.place == STREET ? 6 : 2;
    at[0] = meet.spot[0] + off * x;
    at[1] = meet.spot[1] + off * y;
    at[2] = meet.spot[2];
    ground = meet.spot[2];
    ground_under(at, &ground);
    at[2] = ground + 1;
    return 0;
}

/* Is there a wall or a tall bush between the spot and the buyer? Only told once the ground there is loaded. */
static int out_of_view(const float at[4])
{
    float ground, below, stands[4] = {at[0], at[1], at[2] - 1, 0}, middle[4] = {meet.spot[0], meet.spot[1], meet.spot[2], 0};
    vise_native_ctx_v1 who = {0};
    if (!ground_under(middle, &ground) || !ground_under(stands, &below) || !look_up(PLAYER_PED_ID, &who)) return 0;
    middle[2] = ground;
    stands[2] = below;
    return !open_place(middle, stands, who.returns);
}

/* ---- the buyer ---- */

static void ask_buyer(void)
{
    float at[4] = {0};
    vise_native_ctx_v1 c = {0};
    find_stand(at);
    c.arg_count = 4;
    meet.face = (int)((meet.seed * 3 + (uint32_t)meet.tries) % COUNT(BUYERS));
    c.args[0] = BUYERS[meet.face];
    put_place(&c, 1, at);
    c.args[3] = bits(meet.heading);
    meet.tries++;
    meet.time = 0;
    meet.request = look_up(MAKE_PED, &c) ? (uint32_t)c.returns[0] : 0;
    meet.state = meet.request ? COMING : NOBODY;
}

/* 1 still coming, 2 here, 3 failed. */
static int buyer_state(uint32_t request, uint64_t who[2])
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    c.args[0] = request;
    if (!look_up(MAKE_RESULT, &c)) return 3;
    int state = (int)(int32_t)c.returns[0];
    if (state == 1) return 1;
    who[0] = c.returns[1];
    who[1] = c.returns[2];
    vise_native_ctx_v1 r = {0};
    r.arg_count = 1;
    r.args[0] = request;
    look_up(MAKE_RELEASE, &r); /* only drops the number, not the person */
    return state == 2 && (who[0] || who[1]) ? 2 : 3;
}

static void set_up_buyer(void)
{
    tell_entity(CLAIM_ENTITY, meet.buyer, 2, 1, 1, 0);
    tell_entity(SHOW_ENTITY, meet.buyer, 1, 1, 0, 0);
    tell_entity(ENTITY_ALPHA, meet.buyer, 2, 255, 0, 0);
    tell_entity(IGNORE_EVENTS, meet.buyer, 1, 1, 0, 0);
    tell_entity(KEEP_TASK, meet.buyer, 1, 1, 0, 0);
    tell_entity(STAND_STILL, meet.buyer, 1, 0xffffffffu, 0, 0);
}

static void remove_ped(const uint64_t who[2]) { if (exists(who)) give_up(DELETE_PED, who); }

static void meet_end(int keep_buyer)
{
    if (!meet.on) return;
    if (meet.routed) stop_route();
    drop_blip(meet.blip, "of the meeting spot");
    if (meet.state == COMING) late_request = meet.request;
    if (meet.state == STANDING && !keep_buyer) remove_ped(meet.buyer);
    meet.on = meet.routed = 0;
    meet.state = NOBODY;
    meet.blip = meet.request = 0;
}

/* ---- going away on foot ---- */

/* Someone we are done with. Test 13 let go of them in the same moment they were told to walk, and
 * they stayed where they were. So now they are held until they are really gone, and get another
 * push every 3 seconds they have not moved. */
#define PUSH_SECONDS 3.0
#define PUSHES       6
#define GOING_SECONDS 120.0
static struct { int on, runs, pushes, seen; double time, wait, still; uint64_t ped[2]; float from[4]; } going;

static void let_walk(const char *why)
{
    going.on = 0;
    if (exists(going.ped)) give_up(RELEASE_PED, going.ped);
    say(VISE_LOG_INFO, why);
}

/* Straight away from the player, or to a side if that way is blocked. */
static void push_on(const float me[4], const float at[4])
{
    union { float f[4]; uint32_t u[4]; } to = {{0}};
    float x = at[0] - me[0], y = at[1] - me[1], far = root(x * x + y * y);
    if (!(far > 0.1f)) { x = far = 1; y = 0; }
    int side = going.pushes++ % 3; /* 0 ahead, 1 left, 2 right */
    to.f[0] = at[0] + 60 * (side == 0 ? x : side == 1 ? -y : y) / far;
    to.f[1] = at[1] + 60 * (side == 0 ? y : side == 1 ? x : -x) / far;
    to.f[2] = at[2];
    vise_native_ctx_v1 c = {0};
    c.arg_count = 12; /* the person, then a block of 80 bytes */
    c.args[0] = going.ped[0];
    c.args[1] = going.ped[1];
    c.args[2] = pair(to.u[0], to.u[1]);
    c.args[3] = to.u[2];
    c.args[4] = pair(bits(going.runs ? 3.0f : 1.0f), 60000); /* speed, and milliseconds */
    c.args[6] = bits(40000.0f); /* facing any way */
    look_up(GO_STRAIGHT, &c);
}

/* They have been told to walk or run. From here on this looks after them. */
static void send_off(const uint64_t who[2], int runs)
{
    if (going.on) let_walk("GOING someone else is leaving now, the last one is handed to the game");
    going.on = 1;
    going.runs = runs;
    going.pushes = going.seen = 0;
    going.time = going.wait = going.still = 0;
    going.ped[0] = who[0];
    going.ped[1] = who[1];
    tell_entity(KEEP_TASK, who, 1, 1, 0, 0);
    if (!place_of(who, going.from)) let_walk("GOING could not tell where they are, handed to the game");
}

static void going_step(void)
{
    float me[4], at[4];
    int there = exists(going.ped);
    if (failed) return;
    if (!there) { going.on = 0; return; }
    int carries = has_your_cash(going.ped); /* then rob.h looks after the body */
    int down = carries ? stays_down(going.ped) : is_dead(going.ped);
    if (down < 0) { going.still = 0; return; }
    if (down) { if (carries) going.on = 0; else let_walk("GOING they died on the way"); return; }
    if (!player_place(me) || !place_of(going.ped, at)) return;
    int away = meters_between(me, at);
    if (away >= 150 || (away >= 60 && !carries && !(tell_entity(ON_SCREEN, going.ped, 0, 0, 0, 0) & 0xff) && !failed)) {
        remove_ped(going.ped);
        going.on = 0;
        say(VISE_LOG_INFO, "GOING out of sight, cleared away");
        return;
    }
    if (going.time >= GOING_SECONDS) { let_walk("GOING still near after 2 minutes, handed to the game"); return; }
    if (going.still < PUSH_SECONDS) return;
    going.still = 0;
    int moved = meters_between(going.from, at);
    for (int i = 0; i < 4; i++) going.from[i] = at[i];
    if (moved >= 2) {
        if (!going.seen) {
            Line l = {{0}, 0};
            add(&l, "GOING they are on their way. Pushes needed: ");
            add_number(&l, going.pushes);
            say(VISE_LOG_INFO, l.text);
        }
        going.seen = 1;
    } else if (going.pushes < PUSHES) push_on(me, at);
}

/* No game calls unless someone is walking off. */
static void going_tick(double dt)
{
    if (!going.on) return;
    going.time += dt;
    going.wait += dt;
    going.still += dt;
    if (going.wait < 1) return;
    going.wait = 0;
    int before_us = failed;
    failed = 0;
    going_step();
    failed = before_us;
}

/* In a garage: is the spot on a floor above (1) or below (-1)? It would be close by through the ceiling. */
static int floors_off(const float me[4])
{
    float up = meet.spot[2] - me[2];
    return meet.place != GARAGE ? 0 : up > 2.5f ? 1 : up < -2.5f ? -1 : 0;
}

/* The player called it off: a buyer in view walks away instead of vanishing. */
static void walk_away(void)
{
    float me[4];
    int away = meet.state == STANDING && player_place(me) ? meters_between(me, meet.spot) : -1;
    if (away < 0 || away > BUYER_COMES || !exists(meet.buyer) || is_dead(meet.buyer)) { meet_end(0); return; }
    speak(meet.buyer, SAY_TAUNT, SAY_BYE, "leaving");
    tell_entity(IGNORE_EVENTS, meet.buyer, 1, 0, 0, 0);
    tell_entity(STOP_TASKS, meet.buyer, 1, 0, 0, 0);
    tell_entity(WALK_AROUND, meet.buyer, 2, bits(10.0f), 10, 0);
    send_off(meet.buyer, 0);
    meet_end(1);
    say(VISE_LOG_INFO, "MEET called off, the buyer walks away");
}

static int meeting_for(uint32_t a, uint32_t b) { return meet.on && meet.a == a && meet.b == b; }

static void start_meet(uint32_t a, uint32_t b, int place)
{
    uint32_t inventory;
    Item item;
    Guid guid = {{0x80000000u, 0, a, b}};
    float me[4] = {0}, at[4] = {0}, heading = 0;
    failed = 0;
    const char *why = open_inventory(&inventory);
    if (!why && !normal_inventory(inventory)) why = "Finish the mission first";
    if (!why && !get_item(inventory, guid, &item)) why = "FAIL that car is no longer yours";
    if (!why && !player_place(me)) why = "FAIL could not tell where you are";
    int upset = meeting_for(a, b) && meet.upset;
    if (!meeting_for(a, b)) refused_n = 0; /* another buyer */
    if (meet.on) refuse(meet.spot);
    int away = why ? 0 : pick_meeting(&place, me, at, &heading);
    if (!why && !away) why = "No good meeting spot around here. Try again somewhere else";
    if (why) { say(VISE_LOG_ERROR, why); send_meet("none", why, 0); return; }
    meet_end(0);
    __atomic_store_n(&meet_cancel, 0, __ATOMIC_RELEASE);
    for (int i = 0; i < 4; i++) meet.spot[i] = at[i];
    meet.heading = heading;
    meet.a = a;
    meet.b = b;
    meet.told = meet.tries = meet.greeted = meet.blind = meet.walks = meet.walking = meet.floor = 0;
    meet.floor_from = 0;
    meet.place = place;
    meet.upset = upset;
    for (int i = 0; i < 4; i++) meet.last[i] = me[i];
    meet.last_look = meet_clock;
    meet.calm_from = 0;
    meet.wait = meet.time = 0;
    meet.on = meet.routed = 1;
    meet.blip = mark_place(at);
    Line l = {{0}, 0};
    add(&l, "MEET a spot ");
    add_number(&l, away);
    add(&l, " meters away, icon ");
    add_hex(&l, meet.blip);
    add(&l, ", place: ");
    add(&l, place_name(place));
    say(VISE_LOG_INFO, l.text);
    send_meet("set", place_name(place), away);
}

/* The car was crashed on the way to the meeting. */
static void upset_buyer(uint32_t a, uint32_t b)
{
    if (!meeting_for(a, b)) return;
    meet.upset = 1;
    meet.greeted = 0;
}

/* Further than anything can drive: the player was moved, and the place is still loading. */
static void notice_jump(const float me[4])
{
    int moved = meters_between(meet.last, me);
    if (moved > 50 + (int)(100 * (meet_clock - meet.last_look))) {
        meet.calm_from = meet_clock + SETTLE_SECONDS;
        say(VISE_LOG_INFO, "MEET you were moved a long way at once, so the buyer comes 10 seconds later");
    }
    for (int i = 0; i < 4; i++) meet.last[i] = me[i];
    meet.last_look = meet_clock;
}

/* Says something once the player is close enough to hear it. */
static void greet(const float me[4])
{
    float at[4];
    if (meet.greeted || meet.state != STANDING || !meet.told || !place_of(meet.buyer, at)) return;
    int away = meters_between(me, at);
    if (away < 0 || away > TALKS) return;
    meet.greeted = 1;
    if (!meet.upset) { speak(meet.buyer, SAY_HELLO, SAY_HI, "hello"); send_meet("hello", "", away); return; }
    speak(meet.buyer, SAY_INSULT, SAY_TAUNT, "complaint");
    send_meet("angry", "", away);
}

static void put_buyer(const float at[4])
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 8;
    c.args[0] = meet.buyer[0];
    c.args[1] = meet.buyer[1];
    put_place(&c, 2, at);
    look_up(MOVE_TO, &c);
}

/* A buyer is made while you are still far off, often before the game has loaded the ground there. They
 * hung in the air until it did. So this looks once a second, sets them down, and gets them off the road. */
static void settle_buyer(const float me[4])
{
    float at[4], to[4] = {0}, ground;
    if (!place_of(meet.buyer, at)) return;
    int away = meters_between(me, at);
    if (away <= TOO_CLOSE) { meet.settling = 0; return; }
    if (--meet.settling <= 0) say(VISE_LOG_INFO, "MEET the ground at the buyer never loaded");
    if (meet.moves < 3) {
        int on = on_road(at), hidden = out_of_view(at), road = on || (meet.place == STREET && !beside_road(meet.spot, at));
        if (road || hidden) {
            meet.moves++;
            int found = find_stand(to);
            if (found == 1 || (found && hidden) || (found == 3 && on)) {
                put_buyer(to);
                say(VISE_LOG_INFO, hidden ? "MEET something was between the buyer and the spot, moved" : "MEET the buyer was on the road, moved to the side");
                return;
            }
        }
    }
    if (!ground_under(at, &ground)) {
        vise_native_ctx_v1 c = {0};
        c.arg_count = 2;
        put_place(&c, 0, at);
        look_up(LOAD_GROUND, &c);
        return;
    }
    int cm = (int)((at[2] - ground) * 100);
    Line l = {{0}, 0};
    add(&l, "MEET the buyer's height above the ground in cm: ");
    if (cm < 0) add(&l, "-");
    add_number(&l, cm < 0 ? -cm : cm);
    if (cm > 85 && cm < 110) meet.settling = 0;
    else {
        for (int i = 0; i < 2; i++) to[i] = at[i];
        to[2] = ground + 1;
        put_buyer(to);
        add(&l, ", set down");
    }
    say(VISE_LOG_INFO, l.text);
}

/* Someone waiting for you turns towards you when you walk around them. Once a second, only close by. */
/* 1 if they are turned towards the place, within 30 degrees. 0 not, -1 unknown.
 * Worked out from where they point: the game's own question wants its angle in another unit, so it always said yes. */
static int turned_to(const uint64_t who[2], const float at[4], const float to[4])
{
    union { uint64_t u[2]; float f[4]; } v;
    vise_native_ctx_v1 c = {0};
    float x = to[0] - at[0], y = to[1] - at[1];
    c.arg_count = 2;
    c.args[0] = who[0];
    c.args[1] = who[1];
    if (!look_up(POINTS_TO, &c)) return -1;
    v.u[0] = c.returns[0];
    v.u[1] = c.returns[1];
    float ahead = v.f[0] * x + v.f[1] * y, all = (v.f[0] * v.f[0] + v.f[1] * v.f[1]) * (x * x + y * y);
    if (!(all > 0.01f && all < 1e6f)) return -1;
    return ahead > 0 && ahead * ahead > 0.75f * all;
}

/* The heading from one place to another, as the game counts it: 0 is north, a quarter turn is west. In radians. */
static float heading_to(const float at[4], const float to[4])
{
    float x = to[1] - at[1], y = at[0] - to[0], angle;
    __asm__("fpatan" : "=t"(angle) : "0"(x), "u"(y) : "st(1)");
    return angle < 0 ? angle + 6.2831853f : angle;
}

/* Two ways to turn them, taken in turns every few seconds. The log says which one worked. */
static void face_player(const float me[4])
{
    float at[4];
    vise_native_ctx_v1 p = {0}, t = {0};
    if (meet.state != STANDING || !meet.told || !place_of(meet.buyer, at)) return;
    int away = meters_between(me, at);
    if (away < 0 || away > TALKS || !look_up(PLAYER_PED_ID, &p)) { meet.turns = meet.turn_wait = 0; return; }
    int faces = turned_to(meet.buyer, at, me);
    if (faces) {
        if (faces > 0 && meet.turns) {
            Line l = {{0}, 0};
            add(&l, "MEET the buyer faces you, tries ");
            add_number(&l, meet.turns);
            say(VISE_LOG_INFO, l.text);
        }
        if (faces > 0) meet.turns = meet.turn_wait = 0;
        return;
    }
    if (meet.turn_wait-- > 0 || meet.turns >= TURN_TRIES) return;
    meet.turn_wait = TURN_WAIT;
    if (meet.turns++ % 2) {
        tell_entity(FACE_HEADING, meet.buyer, 2, bits(heading_to(at, me)), 3000, 0);
    } else {
        t.arg_count = 8;
        for (int i = 0; i < 2; i++) { t.args[i] = meet.buyer[i]; t.args[2 + i] = p.returns[i]; }
        t.args[4] = 0xffffffffu;
        look_up(FACE_ENTITY, &t);
    }
    if (meet.turns == TURN_TRIES) say(VISE_LOG_ERROR, "MEET the buyer does not turn to you");
}

static void buyer_step(const float me[4], int away)
{
    if (meet.state == NOBODY && away <= BUYER_COMES) {
        if (meet_clock < meet.calm_from) return;
        if (meet.tries >= 4) {
            say(VISE_LOG_ERROR, "MEET the game would not make a buyer. The car can be handed over at the spot");
            meet.state = ALONE;
        } else ask_buyer();
    } else if (meet.state == COMING) {
        int state = buyer_state(meet.request, meet.buyer);
        if (state == 2) {
            set_up_buyer();
            meet.settling = SETTLE_TRIES;
            meet.moves = 0;
            meet.state = STANDING;
            say(VISE_LOG_INFO, "MEET the buyer is there");
        } else if (state == 3) meet.state = NOBODY;
        else if (meet.time > MAKE_SECONDS) { late_request = meet.request; meet.state = NOBODY; }
    } else if (meet.state == STANDING) {
        if (!exists(meet.buyer)) { if (!failed) meet.state = NOBODY; }
        else if (is_dead(meet.buyer)) {
            give_up(RELEASE_PED, meet.buyer);
            meet_end(1);
            say(VISE_LOG_INFO, "MEET the buyer died, so the meeting is off");
            send_meet("lost", "", 0);
        } else if (away > BUYER_GOES) {
            remove_ped(meet.buyer);
            meet.state = NOBODY;
            meet.tries = 0;
        } else if (meet.settling > 0) settle_buyer(me);
    }
}

static void meet_tick(double dt)
{
    meet_clock += dt;
    if (!meet.on && !late_request) { __atomic_store_n(&meet_cancel, 0, __ATOMIC_RELEASE); return; }
    int before_us = failed;
    failed = 0;
    int cancel = __atomic_exchange_n(&meet_cancel, 0, __ATOMIC_ACQ_REL);
    if (cancel == 2) walk_away();
    else if (cancel) meet_end(0);
    meet.wait += dt;
    meet.time += dt;
    if (meet.wait >= (meet.state == COMING ? 0.25 : 1) && step == IDLE) {
        float me[4];
        meet.wait = 0;
        if (late_request) {
            uint64_t who[2];
            int state = buyer_state(late_request, who);
            if (state != 1) late_request = 0;
            if (state == 2) {
                tell_entity(CLAIM_ENTITY, who, 2, 1, 1, 0);
                remove_ped(who);
            }
        }
        int away = meet.on && player_place(me) ? meters_between(me, meet.spot) : -1;
        if (away >= 0) {
            notice_jump(me);
            int off = floors_off(me);
            int near_it = off && !meet.told && away <= ARRIVED;
            if (!near_it) meet.floor_from = 0;
            else if (meet.floor_from <= 0) meet.floor_from = meet_clock;
            /* not while they drive up the last ramp: HoodRaticus read it when he already stood next to the buyer */
            if (near_it && off != meet.floor && meet_clock - meet.floor_from >= FLOOR_SECONDS) {
                meet.floor = off;
                send_meet("floor", off > 0 ? "up" : "down", away);
            }
            if (away <= ARRIVED && !off && meet.routed) { stop_route(); meet.routed = 0; }
            buyer_step(me, away);
            if (meet.on && !meet.told && !off && away <= ARRIVED && (meet.state == STANDING || meet.state == ALONE)) {
                meet.told = 1;
                send_meet(meet.state == STANDING ? "here" : "alone", "", away);
            }
            if (meet.on && !off) greet(me);
            if (meet.on && (off || !comes_over(me))) face_player(me);
        }
    }
    failed = before_us;
}

/* Why the car can't be handed over yet, or 0. */
static const char *check_meeting(const float car_at[4])
{
    float at[4];
    if (meet.on && floors_off(car_at)) return "Your buyer is on another floor";
    if (meet.state != STANDING)
        return meters_between(car_at, meet.spot) <= HAND_DISTANCE && meters_between(car_at, meet.spot) >= 0
            ? 0 : "Drive the car to the meeting spot first";
    if (!exists(meet.buyer) || is_dead(meet.buyer)) return "Your buyer is gone";
    if (!place_of(meet.buyer, at)) return "FAIL could not tell where the buyer is. Nothing was sold";
    int away = meters_between(car_at, at);
    return away >= 0 && away <= HAND_DISTANCE ? 0 : "Bring the car closer to the buyer first";
}

/* ---- driving off ---- */

/* 0 nobody, 1 the buyer, 2 someone else. */
static int who_drives(void)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 3;
    c.args[0] = leaving.car.handle[0];
    c.args[1] = leaving.car.handle[1];
    c.args[2] = 0xffffffffu;
    if (!look_up(PED_IN_SEAT, &c) || (!c.returns[0] && !c.returns[1])) return 0;
    return c.returns[0] == leaving.ped[0] && c.returns[1] == leaving.ped[1] ? 1 : 2;
}

/* Hands both back to the game, which clears them away like any traffic. */
static void leave_alone_now(const char *why, int bad)
{
    leaving.on = 0;
    if (same_body(&leaving.car)) give_up(RELEASE_VEHICLE, leaving.car.handle);
    if (exists(leaving.ped)) give_up(RELEASE_PED, leaving.ped);
    say(bad ? VISE_LOG_ERROR : VISE_LOG_INFO, why);
}

static void get_in(void)
{
    vise_native_ctx_v1 c = {0};
    leaving.stage = TO_CAR;
    leaving.time = 0;
    c.arg_count = 8;
    c.args[0] = leaving.ped[0];
    c.args[1] = leaving.ped[1];
    c.args[2] = leaving.car.handle[0];
    c.args[3] = leaving.car.handle[1];
    c.args[4] = (uint32_t)(WALK_SECONDS * 1000); /* 0 would do nothing at all */
    c.args[5] = 0xffffffffu; /* the driver's seat */
    c.args[6] = bits(leaving.robbed ? 2.0f : 1.0f);
    look_up(ENTER_VEHICLE, &c);
    say(VISE_LOG_INFO, leaving.robbed ? "LEAVE the robber runs to the car" : "LEAVE the buyer walks to the car");
}

/* The buyer reaches out to the player. Only for show: the money is paid by now. */
static int give_cash(void)
{
    static _Alignas(16) uint32_t how[24];
    vise_native_ctx_v1 me = {0}, c = {0};
    float mine[4], theirs[4];
    if (!look_up(PLAYER_PED_ID, &me) || !place_of(me.returns, mine) || !place_of(leaving.ped, theirs)) return 0;
    int away = meters_between(mine, theirs);
    if (away < 0 || away > 10) return 0;
    for (int i = 0; i < 24; i++) how[i] = 0;
    for (int i = 0; i < 4; i++) how[4 + i] = half(me.returns[i / 2], i % 2);
    how[13] = 2; /* to a person, not a place */
    c.arg_count = 3;
    c.args[0] = leaving.ped[0];
    c.args[1] = leaving.ped[1];
    c.args[2] = address(how);
    int done = look_up(HAND_OVER, &c) && (c.returns[0] & 0xff);
    say(VISE_LOG_INFO, done ? "LEAVE the buyer hands you the cash" : "LEAVE the game would not play the hand-over");
    return done;
}

/* The car is sold and paid. The buyer of the meeting takes it. */
static void start_leaving(const Body *car, int cash)
{
    int upset = meet.upset;
    if (leaving.on) leave_alone_now("LEAVE the last buyer was still around, handed to the game", 0);
    leaving.car = *car;
    leaving.ped[0] = meet.buyer[0];
    leaving.ped[1] = meet.buyer[1];
    leaving.on = 1;
    leaving.robbed = 0;
    leaving.placed = 0;
    leaving.time = leaving.wait = 0;
    meet_end(1);
    tell_entity(CLAIM_ENTITY, car->handle, 2, 1, 1, 0);
    tell_entity(LOCK_DOORS, car->handle, 1, 1, 0, 0); /* 1 is unlocked */
    if (!upset) speak(leaving.ped, SAY_THANKS, SAY_BYE, "thanks");
    if (cash && give_cash()) leaving.stage = GIVING;
    else get_in();
}

static void drive_off(void)
{
    vise_native_ctx_v1 c = {0};
    tell_entity(ENGINE_ON, leaving.car.handle, 3, 1, 1, 0);
    c.arg_count = 7;
    c.args[0] = leaving.ped[0];
    c.args[1] = leaving.ped[1];
    c.args[2] = leaving.car.handle[0];
    c.args[3] = leaving.car.handle[1];
    c.args[4] = bits(leaving.robbed ? ROBBER_SPEED : DRIVE_SPEED);
    c.args[5] = leaving.robbed ? ROBBER_FLAGS : DRIVE_FLAGS;
    look_up(DRIVE_AROUND, &c);
    tell_entity(KEEP_TASK, leaving.ped, 1, 1, 0, 0);
    leaving.stage = ON_ROAD;
    leaving.time = 0;
    say(VISE_LOG_INFO, "LEAVE the buyer drives off");
}

static void clear_both(const char *why)
{
    say(VISE_LOG_INFO, why);
    remove_ped(leaving.ped);
    leaving.stage = REMOVED;
    leaving.time = 0;
}

static void leave_step(void)
{
    int there = same_body(&leaving.car);
    if (failed) return;
    if (leaving.stage == REMOVED) {
        const char *why = there ? delete_body(&leaving.car) : 0;
        if (!there) { leaving.on = 0; say(VISE_LOG_INFO, "LEAVE the sold car and the buyer are gone"); }
        else if (leaving.time > 5) leave_alone_now(why ? why : "LEAVE the sold car would not go, handed to the game", 1);
        return;
    }
    if (!there && leaving.robbed) { rob_over(1, "the car is out of reach"); return; }
    if (!there) { leave_alone_now("LEAVE the game took the sold car away itself", 0); return; }
    int gone = !exists(leaving.ped), down = gone ? 0 : leaving.robbed ? stays_down(leaving.ped) : is_dead(leaving.ped);
    if (down < 0) return; /* they may get up, and then they shoot or run */
    if (gone || down) {
        if (failed) return;
        if (leaving.robbed) rob_over(0, "stopped");
        else leave_alone_now("LEAVE the buyer is gone, so the car is the game's now", 0);
        return;
    }
    int driver = who_drives();
    if (failed) return;
    if (driver == 2 && leaving.robbed) { rob_over(-1, "someone else is at the wheel"); return; }
    if (driver == 2) { leave_alone_now("LEAVE someone else is driving the sold car", 0); return; }
    if (leaving.stage == GIVING) { if (leaving.time >= GIVE_SECONDS) get_in(); return; }
    if (leaving.stage == TO_CAR) {
        if (driver == 1) drive_off();
        else if (leaving.time >= WALK_SECONDS && !leaving.placed) {
            leaving.placed = 1;
            say(VISE_LOG_INFO, "LEAVE the buyer did not get in, so is put in the seat");
            vise_native_ctx_v1 c = {0};
            c.arg_count = 5;
            c.args[0] = leaving.ped[0];
            c.args[1] = leaving.ped[1];
            c.args[2] = leaving.car.handle[0];
            c.args[3] = leaving.car.handle[1];
            c.args[4] = 0xffffffffu;
            look_up(PUT_IN_VEHICLE, &c);
        } else if (leaving.time >= WALK_SECONDS + 4 && leaving.robbed) rob_over(0, "they can't get in");
        else if (leaving.time >= WALK_SECONDS + 4) clear_both("LEAVE the buyer can't get in, so both are cleared away");
        return;
    }
    int away = meters_to(&leaving.car);
    if (leaving.robbed) {
        if (away >= 150 || (away >= 60 && !ask(ON_SCREEN, &leaving.car) && !failed)) rob_over(1, "out of sight");
        else if (!driver && leaving.time > 3) rob_over(-1, "they got out");
        else if (leaving.time >= CHASE_SECONDS) rob_over(1, "followed for 5 minutes");
        return;
    }
    if (away >= 150 || (away >= 60 && !ask(ON_SCREEN, &leaving.car) && !failed)) clear_both("LEAVE out of sight, clearing both away");
    else if (!driver && leaving.time > 3) leave_alone_now("LEAVE the buyer got out, so the car is the game's now", 0);
    else if (leaving.time >= DRIVE_SECONDS) leave_alone_now("LEAVE still near after 2 minutes, handed to the game", 0);
}

/* No game calls unless a buyer is on the way out. */
static void leave_tick(double dt)
{
    if (!leaving.on) return;
    leaving.time += dt;
    leaving.wait += dt;
    if (leaving.wait < (leaving.stage == ON_ROAD ? 1 : 0.5)) return;
    leaving.wait = 0;
    int before_us = failed;
    failed = 0;
    leave_step();
    failed = before_us;
}
