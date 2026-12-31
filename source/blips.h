/* Map icons.
 *
 * Two uses: the mark on a meeting spot, and the game's own icon of a car we sold. The
 * game can leave that one behind (seen in test 9j, gone after a restart). REMOVE_BLIP
 * only works while the script that made the icon happens to be the one we run in, so it
 * is asked again once a second until the icon is really gone. Included by plugin.c after world.h.
 */
#define ADD_BLIP         0x09692FFDAAB262ACull /* BLIP_ADD_FOR_COORDS */
#define REMOVE_BLIP      0xB8555AB50D3C3625ull /* takes the address of the icon's number */
#define BLIP_PLACE       0x684259FCDFE3CE68ull /* GET_BLIP_COORDS, 0,0,0 once it is gone */
#define BLIP_OF_ENTITY   0x4292902F92D3BE57ull /* GET_BLIP_FROM_ENTITY */
#define BLIP_CARS        0xEA2BE367u           /* what the game's scripts ask it for */
#define STYLE_OBJECTIVE  0x1857A152u
#define COLOR_OBJECTIVE  0x0490DEB3u
#define START_ROUTE      0x5649534547505331ull /* VISE::_START_GPS_ROUTE */
#define STOP_ROUTE       0xFD65655FBAC675BEull
#define ROUTE_SLOT       3   /* 0 is the player's own, 1 the missions' */
#define BLIP_TRIES       30
#define MAX_UNWANTED     8

static struct { uint32_t id; int tries; const char *what; } unwanted[MAX_UNWANTED];
static int unwanted_count;
static double blip_wait;

static void put_place(vise_native_ctx_v1 *c, int cell, const float at[4])
{
    union { float f[4]; uint64_t u[2]; } v = {{at[0], at[1], at[2], 0}};
    c->args[cell] = v.u[0];
    c->args[cell + 1] = v.u[1];
}

/* 1 and its place, 0 if there is no such icon, -1 if it can't be read. */
static int blip_place(uint32_t id, float at[4])
{
    vise_native_ctx_v1 c = {0};
    union { uint64_t u[2]; float f[4]; } v;
    c.arg_count = 1;
    c.args[0] = id;
    if (!look_up(BLIP_PLACE, &c)) return -1;
    v.u[0] = c.returns[0];
    v.u[1] = c.returns[1];
    for (int i = 0; i < 3; i++) at[i] = v.f[i];
    at[3] = 0;
    return at[0] != 0 || at[1] != 0 || at[2] != 0;
}

static void blip_line(const char *what, const char *then, uint32_t id, int number, const char *end, int bad)
{
    Line l = {{0}, 0};
    add(&l, "ICON ");
    add(&l, what);
    add(&l, " ");
    add_hex(&l, id);
    add(&l, then);
    add_number(&l, number);
    add(&l, end);
    say(bad ? VISE_LOG_ERROR : VISE_LOG_INFO, l.text);
}

static void drop_blip(uint32_t id, const char *what)
{
    if (!id || unwanted_count == MAX_UNWANTED) return;
    unwanted[unwanted_count].id = id;
    unwanted[unwanted_count].tries = 0;
    unwanted[unwanted_count++].what = what;
    blip_wait = 1; /* the first try is at once */
}

/* The game's icon of this car, or 0. Only one that really is where the car stands. */
static uint32_t icon_of(const Body *car, const float car_at[4])
{
    static const uint32_t KINDS[2] = {BLIP_CARS, 0};
    int before_us = failed;
    uint32_t found = 0;
    for (int i = 0; i < 2 && !found; i++) {
        vise_native_ctx_v1 c = {0};
        float at[4];
        c.arg_count = 3;
        c.args[0] = car->handle[0];
        c.args[1] = car->handle[1];
        c.args[2] = KINDS[i];
        if (!look_up(BLIP_OF_ENTITY, &c) || (int32_t)c.returns[0] <= 0) continue;
        uint32_t id = (uint32_t)c.returns[0];
        int away = blip_place(id, at) == 1 ? meters_between(at, car_at) : -1;
        blip_line("of the car is", ", meters from it ", id, away < 0 ? 9999 : away, "", 0);
        if (away >= 0 && away <= 30) found = id;
    }
    if (!found) say(VISE_LOG_INFO, "ICON the game names no icon for this car");
    failed = before_us;
    return found;
}

/* No game calls unless an icon has to go. */
static void blips_tick(double dt)
{
    if (!unwanted_count) return;
    blip_wait += dt;
    if (blip_wait < 1) return;
    blip_wait = 0;
    int before_us = failed;
    for (int i = unwanted_count - 1; i >= 0; i--) {
        static _Alignas(16) uint64_t cell[2];
        float at[4];
        int there = blip_place(unwanted[i].id, at);
        if (there == 1 && unwanted[i].tries < BLIP_TRIES) {
            vise_native_ctx_v1 c = {0};
            cell[0] = unwanted[i].id;
            cell[1] = 0;
            c.arg_count = 1;
            c.args[0] = address(cell);
            unwanted[i].tries++;
            look_up(REMOVE_BLIP, &c);
            there = blip_place(unwanted[i].id, at);
            if (there == 1) continue;
        }
        blip_line(unwanted[i].what, there ? " is still there after tries: " : " is gone after tries: ",
                  unwanted[i].id, unwanted[i].tries, "", there);
        unwanted[i] = unwanted[--unwanted_count];
    }
    failed = before_us;
}

static uint32_t mark_place(const float at[4])
{
    vise_native_ctx_v1 c = {0}, r = {0};
    c.arg_count = 3;
    c.args[0] = STYLE_OBJECTIVE;
    put_place(&c, 1, at);
    uint32_t id = look_up(ADD_BLIP, &c) ? (uint32_t)c.returns[0] : 0;
    r.arg_count = 7;
    r.args[0] = ROUTE_SLOT;
    r.args[1] = COLOR_OBJECTIVE;
    put_place(&r, 3, at);
    look_up(START_ROUTE, &r); /* fine without it: the mark is on the map */
    return id;
}

static void stop_route(void)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    c.args[0] = ROUTE_SLOT;
    look_up(STOP_ROUTE, &c);
}
