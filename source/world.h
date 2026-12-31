/* The physical car standing in the world, as opposed to the inventory item.
 *
 * Every physical car that belongs to someone holds that inventory's number and
 * the item's ID. That link finds the one car to clear away in a sale. How to read the link and the list of
 * vehicles comes from Vice All You Can Buy (GPL-3.0-or-later). Addresses are for
 * game build 1.0.2.1 only, which plugin.c checks. Included by plugin.c.
 */
#define VEHICLE_POOL      0xabbe8c8u /* pointer to the list of all vehicles */
#define VEHICLE_OF_HANDLE 0xd35050u
#define HANDLE_OF_ENTITY  0x2a6520u
#define VEHICLE_EXTENSION 0x50da490u
#define TIE               0x1030u    /* in the extension: owner, then item ID */

#define PLACE           0x6C660BB25792A0F9ull /* GET_ENTITY_COORDS */
#define ENTITY_EXISTS   0xD1F0E9882BD42914ull
#define IS_MISSION      0xB24B442EEC7E6F09ull
#define CLAIM_ENTITY    0xF7D1A79123E63D77ull /* SET_ENTITY_AS_MISSION_ENTITY */
#define PED_IN_SEAT     0x8F49AC9944BF22DDull
#define DELETE_VEHICLE  0x73B58F071DF56F62ull

typedef struct { uint64_t handle[2], entity, model; } Body; /* entity 0: none found */

static uint64_t image_base;

static uint32_t half(uint64_t v, int high) { return (uint32_t)(high ? v >> 32 : v); }

static uint64_t entity_of(const uint64_t handle[2])
{
    uint64_t (*of)(const uint64_t *) = (uint64_t (*)(const uint64_t *))(uintptr_t)(image_base + VEHICLE_OF_HANDLE);
    _Alignas(16) uint64_t h[2] = {handle[0], handle[1]};
    return of(h);
}

static uint64_t model_of(uint64_t entity)
{
    uint64_t type = 0, model = 0;
    return safe_read(entity + 0x20, &type, 8) && safe_read(type + 0x60, &model, 8) ? model : 0;
}

/* The game's list of all vehicles. */
typedef struct { uint64_t cars, state; uint32_t stride, room, mask; } Pool;

static int open_pool(Pool *p)
{
    uint64_t at = 0, pool[7];
    if (!safe_read(image_base + VEHICLE_POOL, &at, 8) || !safe_read(at, pool, sizeof pool)) return 0;
    p->cars = pool[0];
    p->state = pool[5];
    p->stride = half(pool[1], 0);
    p->room = half(pool[1], 1);
    p->mask = half(pool[6], 0);
    return p->stride >= 0xa0 && p->stride <= 0x4000 && p->room >= 4 && p->room <= 20000 && p->mask;
}

/* The car in place i, or 0 if there is none. */
static uint64_t pool_entity(const Pool *p, uint32_t i)
{
    uint32_t state;
    if (!safe_read(p->state + 4ull * i, &state, 4) || (state & p->mask) != p->mask) return 0;
    return p->cars + (uint64_t)i * p->stride;
}

/* Which inventory and item the car belongs to. */
static int tie_of(uint64_t entity, uint32_t tie[6])
{
    void *(*extension)(uint32_t) = (void *(*)(uint32_t))(uintptr_t)(image_base + VEHICLE_EXTENSION);
    uint32_t number;
    if (!safe_read(entity + 0x9c, &number, 4)) return 0;
    uint64_t more = address(extension(number));
    return more && safe_read(more + TIE, tie, 6 * 4);
}

static int body_of(uint64_t entity, Body *body)
{
    void (*handle_of)(uint64_t, uint64_t *, int) =
        (void (*)(uint64_t, uint64_t *, int))(uintptr_t)(image_base + HANDLE_OF_ENTITY);
    _Alignas(16) uint64_t h[2] = {0, 0};
    handle_of(entity, h, 2);
    if ((!h[0] && !h[1]) || entity_of(h) != entity) return 0;
    body->handle[0] = h[0];
    body->handle[1] = h[1];
    body->entity = entity;
    body->model = model_of(entity);
    return body->model != 0;
}

/* Finds the physical car of one inventory item. Returns 0 only if the list of
 * vehicles can't be read. A car far away has no body, which is fine. */
static int find_body(uint32_t inventory, Guid guid, Body *body)
{
    static const Body none;
    Pool pool;
    *body = none;
    if (!open_pool(&pool)) return 0;
    for (uint32_t i = 0; i < pool.room; i++) {
        uint32_t tie[6];
        uint64_t entity = pool_entity(&pool, i);
        if (!entity || !tie_of(entity, tie) || tie[0] != inventory) continue;
        /* Each half of the ID is stored the other way round. */
        Guid of = {{tie[3], tie[2], tie[5], tie[4]}};
        if (same_guid(of, guid)) return body_of(entity, body);
    }
    return 1;
}

/* Asks one yes/no question about an entity. Sets `failed` if it can't. */
static int ask(uint64_t native, const Body *body)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = body->handle[0];
    c.args[1] = body->handle[1];
    return look_up(native, &c) && (c.returns[0] & 0xff);
}

static int occupied(const Body *body)
{
    for (int seat = -1; seat < 3; seat++) {
        vise_native_ctx_v1 c = {0};
        c.arg_count = 3;
        c.args[0] = body->handle[0];
        c.args[1] = body->handle[1];
        c.args[2] = (uint32_t)seat;
        if (!look_up(PED_IN_SEAT, &c) || c.returns[0] || c.returns[1]) return 1;
    }
    return 0;
}

static int place_of(const uint64_t handle[2], float at[4])
{
    vise_native_ctx_v1 c = {0};
    union { uint64_t u[2]; float f[4]; } v;
    c.arg_count = 3;
    c.args[0] = handle[0];
    c.args[1] = handle[1];
    c.args[2] = 1;
    if (!look_up(PLACE, &c)) return 0;
    v.u[0] = c.returns[0];
    v.u[1] = c.returns[1];
    for (int i = 0; i < 3; i++) at[i] = v.f[i];
    return 1;
}

/* Whole meters between two places, or -1 if one is not a real place. */
static int meters_between(const float me[4], const float car[4])
{
    float sum = 0;
    for (int i = 0; i < 3; i++) sum += (me[i] - car[i]) * (me[i] - car[i]);
    if (!(sum >= 0 && sum < 1e10f)) return -1; /* also catches a reading that is not a number */
    int m = 0;
    while (m < 5000 && (float)(m + 1) * (float)(m + 1) <= sum) m++;
    return m;
}

/* From the player to the car, or -1 if it can't be read. */
static int meters_to(const Body *body)
{
    vise_native_ctx_v1 c = {0};
    float me[4], car[4];
    if (!look_up(PLAYER_PED_ID, &c) || !place_of(c.returns, me) || !place_of(body->handle, car)) return -1;
    return meters_between(me, car);
}

/* Still the very same car, not another one that took its place in the list. */
static int same_body(const Body *body)
{
    return ask(ENTITY_EXISTS, body) && entity_of(body->handle) == body->entity && model_of(body->entity) == body->model;
}

/* Clears the car away. The game must be told we are responsible for it first,
 * or deleting it crashes. Returns 0, or why it was left alone. */
static const char *delete_body(const Body *body)
{
    if (occupied(body)) return "someone is in it";
    vise_native_ctx_v1 claim = {0}, c = {0};
    claim.arg_count = 4;
    claim.args[0] = body->handle[0];
    claim.args[1] = body->handle[1];
    claim.args[2] = 1;
    claim.args[3] = 1;
    if (!look_up(CLAIM_ENTITY, &claim)) return "the game would not hand it over";
    static _Alignas(16) uint64_t cell[4];
    cell[0] = body->handle[0];
    cell[1] = body->handle[1];
    c.arg_count = 1;
    c.args[0] = address(cell);
    return look_up(DELETE_VEHICLE, &c) ? 0 : "the delete call failed";
}
