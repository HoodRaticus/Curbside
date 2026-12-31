/* What is between two points: a wall, a fence, a tall bush.
 *
 * HoodRaticus, 30 December 2026: a robber stood on the other side of a tall bush next to the car, and did not see him. So
 * whoever guards a car gets a place with nothing between them and it, and one who can't see the player runs to them
 * (hunt.h). The probe is called the way VISE's own menu does it. What stops it: 1 the world, 16 objects, 256 plants (the
 * numbers of the older games, a guess here). HoodRaticus: you walk through small bushes, tall ones you have to climb. So tall
 * ones should count as solid. Plants only count at eye height: a small bush hides nobody.
 * Included by plugin.c before hunt.h.
 */
#define PROBE        0x5CE1AA79C886F927ull /* START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE */
#define PROBE_RESULT 0xAEF704E212175383ull
#define INTERIOR_AT  0xA3B96F8F322C9361ull
#define GO_TO_THEM   0x14F2E77D95F8EDBAull /* TASK_GO_TO_ENTITY */
#define COMBAT_MOVE  0x65042FA8B2635EFFull /* SET_PED_COMBAT_MOVEMENT */
#define SOLID        (1 | 16)
#define SOLID_PLANTS (1 | 16 | 256)
#define CARS         2 /* as in the older games, a guess here */

/* 1: nothing in between, 0: something, -1: the game does not say. up: meters above both points. */
static int clear_line(const float from[4], const float to[4], float up, uint32_t stops, const uint64_t ignore[2])
{
    _Alignas(16) float where[4] = {0}, normal[4] = {0};
    _Alignas(16) uint64_t what[2] = {0, 0};
    _Alignas(16) int32_t hit[4] = {0};
    float a[4] = {from[0], from[1], from[2] + up, 0}, b[4] = {to[0], to[1], to[2] + up, 0};
    vise_native_ctx_v1 c = {0}, r = {0};
    int before_us = failed, answer = -1;
    failed = 0;
    c.arg_count = 8;
    put_place(&c, 0, a);
    put_place(&c, 2, b);
    c.args[4] = stops;
    c.args[5] = ignore[0];
    c.args[6] = ignore[1];
    c.args[7] = 7;
    if (look_up(PROBE, &c) && (int32_t)c.returns[0] != 0) {
        r.arg_count = 6;
        r.args[0] = (uint32_t)c.returns[0];
        r.args[1] = address(hit);
        r.args[2] = address(where);
        r.args[3] = address(normal);
        r.args[4] = address(what);
        if (look_up(PROBE_RESULT, &r) && (uint32_t)r.returns[0] == 2) answer = !hit[0];
    }
    failed = before_us;
    return answer;
}

/* Parked cars in a lot: not in one, nor behind one. */
static int no_car_there(const float from[4], const float at[4], const uint64_t ignore[2]) { return clear_line(from, at, 0.7f, CARS, ignore) != 0; }

static int room_at(const float ground[4])
{
    vise_native_ctx_v1 c = {0};
    float inside[4] = {ground[0], ground[1], ground[2] + 1, 0};
    c.arg_count = 2;
    put_place(&c, 0, inside);
    int room = look_up(INTERIOR_AT, &c) ? (int32_t)c.returns[0] : 0;
    failed = 0;
    return room;
}

/* Can somebody stand at `at`, next to a car at `car` (both on the ground)? Puts at[2] on the ground there. */
static int open_place(const float car[4], float at[4], const uint64_t ignore[2])
{
    float ground = at[2];
    if (!ground_under(at, &ground)) return 0;
    if (ground - car[2] > 1 || ground - car[2] < -1) return 0;
    at[2] = ground;
    int room = room_at(at);
    if (room > 0 && room != room_at(car)) return 0; /* a covered garage may count as one: fine if the car is in it too */
    return clear_line(car, at, 0.7f, SOLID, ignore) && clear_line(car, at, 1.6f, SOLID_PLANTS, ignore);
}

/* A buyer the player can't see from close by comes over to them (HoodRaticus, 30 December 2026). Looked at once a second.
 * 1: on their way, so they are not turned meanwhile. */
#define COMES_FROM  25 /* the player is this close to the spot, or to them */
#define COMES_LOOKS 3  /* looks in a row without seeing each other */
#define COMES_LASTS 15
#define COMES_TIMES 3
static int comes_over(const float me[4])
{
    float at[4];
    vise_native_ctx_v1 p = {0};
    if (meet.state != STANDING || !meet.told || !place_of(meet.buyer, at)) return 0;
    int away = meters_between(at, me), spot = meters_between(meet.spot, me);
    if (meet.walking) {
        if (--meet.walking && away > 4) return 1;
        meet.walking = 0;
        tell_entity(STAND_STILL, meet.buyer, 1, 0xffffffffu, 0, 0);
        return 0;
    }
    if (meet.walks >= COMES_TIMES || away < 0 || away > 60 || (away > COMES_FROM && spot > COMES_FROM) || away <= 4) { meet.blind = 0; return 0; }
    int clear = clear_line(at, me, 0.6f, SOLID_PLANTS, meet.buyer);
    failed = 0;
    if (clear) { meet.blind = 0; return 0; }
    if (++meet.blind < COMES_LOOKS || !look_up(PLAYER_PED_ID, &p)) return 0;
    meet.blind = meet.settling = 0;
    meet.walks++;
    meet.walking = COMES_LASTS;
    tell_two(GO_TO_THEM, meet.buyer, p.returns, 3, 0xffffffffu, bits(2), bits(3), 0);
    tell_entity(KEEP_TASK, meet.buyer, 1, 1, 0, 0);
    say(VISE_LOG_INFO, "MEET something is between you and the buyer, so they come over");
    return 1;
}
