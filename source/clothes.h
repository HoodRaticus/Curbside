/* The robber looks the same when the player finds them again.
 *
 * The game gives a new person one of the outfits their model comes with, at random: clothes, and with most
 * models the head and hair too. The outfit has a number. rob.h notes it, the script keeps it in the save,
 * and the person made next to the stolen car gets the same model and that outfit (HoodRaticus, 30 December 2026:
 * "it needs to be that same NPC"). The way to do it is from VISE's cookbook ("Dressing a Ped in a Model's Outfit"):
 * ask for the outfit, wait until it is loaded, put it on. It is given back only once the mission is over: given back
 * right away, the game took parts of the clothes off again (VISE's notes, 22 December).
 * No game calls before the robber is made and none after they are dressed. Included by plugin.c before rob.h.
 */
#define WORN_OUTFIT     0xC876053467457493ull /* PED::_GET_EQUIPPED_OUTFIT_FOR_PED */
#define ASK_OUTFIT      0x564953454D4F5231ull /* VISE::_REQUEST_MODEL_OUTFIT */
#define OUTFIT_LOADED   0xFCB8DFE9665755DBull
#define PUT_ON_OUTFIT   0x33E80177B03DA5B6ull /* INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED */
#define OUTFIT_BACK     0x73D9CF64D8561193ull /* MISC::_RELEASE_OUTFIT_REQUEST */
#define CLOTHES_SECONDS 8.0

typedef struct { enum { NO_CLOTHES, CLOTHES_LOAD, CLOTHES_DONE } state; uint32_t outfit; uint64_t request[2]; double time; } Clothes;

/* 0: not known. */
static uint32_t outfit_of(const uint64_t who[2])
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = who[0];
    c.args[1] = who[1];
    uint32_t outfit = look_up(WORN_OUTFIT, &c) ? (uint32_t)c.returns[0] : 0;
    failed = 0;
    return outfit;
}

static void clothes_say(int good, const char *what, uint32_t outfit)
{
    Line l = {{0}, 0};
    add(&l, "CLOTHES ");
    add(&l, what);
    add_hex(&l, outfit);
    say(good ? VISE_LOG_INFO : VISE_LOG_ERROR, l.text);
}

static void clothes_back(Clothes *w)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = w->request[0];
    c.args[1] = w->request[1];
    if (w->request[0] || w->request[1]) look_up(OUTFIT_BACK, &c);
    w->request[0] = w->request[1] = 0;
    w->state = NO_CLOTHES;
    failed = 0;
}

static void clothes_ask(Clothes *w, uint64_t model, uint32_t outfit)
{
    vise_native_ctx_v1 c = {0};
    clothes_back(w);
    w->state = CLOTHES_DONE;
    if (!outfit) return;
    c.arg_count = 2;
    c.args[0] = model;
    c.args[1] = outfit;
    if (look_up(ASK_OUTFIT, &c) && (c.returns[0] || c.returns[1])) {
        w->request[0] = c.returns[0];
        w->request[1] = c.returns[1];
        w->outfit = outfit;
        w->state = CLOTHES_LOAD;
        w->time = 0;
    } else clothes_say(0, "the game would not load the robber's outfit ", outfit);
    failed = 0;
}

/* Returns 1 once there is nothing left to do. */
static int clothes_step(Clothes *w, const uint64_t who[2], double dt)
{
    vise_native_ctx_v1 l = {0}, c = {0};
    if (w->state != CLOTHES_LOAD) return 1;
    w->time += dt;
    l.arg_count = 2;
    l.args[0] = w->request[0];
    l.args[1] = w->request[1];
    if (!look_up(OUTFIT_LOADED, &l) || !(l.returns[0] & 0xff)) {
        failed = 0;
        if (w->time < CLOTHES_SECONDS) return 0;
        clothes_say(0, "the robber's outfit did not load: ", w->outfit);
        w->state = CLOTHES_DONE;
        return 1;
    }
    w->state = CLOTHES_DONE;
    c.arg_count = 5; /* person, request, 0 */
    c.args[0] = who[0];
    c.args[1] = who[1];
    c.args[2] = w->request[0];
    c.args[3] = w->request[1];
    int on = look_up(PUT_ON_OUTFIT, &c) && (c.returns[0] & 0xff);
    failed = 0;
    clothes_say(on, on ? "the robber wears what they wore at the robbery: " : "the game would not put the outfit on: ", w->outfit);
    return 1;
}
