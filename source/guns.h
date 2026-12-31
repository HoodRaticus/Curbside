/* What a robber can have in their hand. The script picks one by its place in this list, and keeps it with
 * a stolen car in the save: so the order never changes, new ones go at the end.
 * The numbers and names come from the VISE project's weapon list. Included by plugin.c before rob.h.
 */
#define GIVE_ITEM      0x5649534547495631ull /* VISE::_GIVE_ITEM_TO_PED. Slow, so asked once */
#define HAS_WEAPON     0x770BD74372134FD0ull
#define HOLD_WEAPON    0xAB6883F352096D4Dull /* SET_CURRENT_PED_WEAPON */
#define SET_FIGHTING   0xF86A1FE660886B8Cull /* SET_PED_COMBAT_ATTRIBUTES */
#define GO_TO_THEM     0x14F2E77D95F8EDBAull /* TASK_GO_TO_ENTITY */
#define COMBAT_MOVE    0x65042FA8B2635EFFull /* SET_PED_COMBAT_MOVEMENT */
#define ALWAYS_FIGHTS  7
#define CAN_CHARGE     16
#define FIGHTS_ARMED   23 /* also someone with a gun, when they have none */
#define KNIFE_REACH    3  /* meters. In a knife fight this close they are left to it */

static const struct { uint32_t id; int knife; const char *name; } WEAPONS[] = {
    {0x5875B5DCu, 0, "Klose K17"}, /* what every robber had in 1.0 */
    {0x63701876u, 0, "Duke 1922"},
    {0xA0F6D6A7u, 0, "Scorpio Nipper .38"},
    {0xB0942FB7u, 0, "Hawk & Little .38"},
    {0x63900E61u, 0, "Duke Mustang .357"},
    {0x3DEF9F33u, 1, "Switchblade"},
    {0x6B992EEEu, 1, "Hunting Knife"},
    {0x241C85A2u, 0, "Wortham W-10"},
    {0xF6A49C8Cu, 0, "Shrewsbury Hobo"},
};

/* The game hands it over a moment later. */
static int give_weapon(const uint64_t who[2], int weapon)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 4;
    c.args[0] = who[0];
    c.args[1] = who[1];
    c.args[2] = WEAPONS[weapon].id;
    c.args[3] = 1;
    int given = look_up(GIVE_ITEM, &c) && (int32_t)c.returns[0] == 1;
    failed = 0;
    return given;
}

static void hold_weapon(const uint64_t who[2], int weapon)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 8;
    c.args[0] = who[0];
    c.args[1] = who[1];
    c.args[2] = WEAPONS[weapon].id;
    c.args[3] = 1; /* at once */
    look_up(HOLD_WEAPON, &c);
}

/* With a knife they would keep away from a player with a gun. */
static void brave(const uint64_t who[2], int on)
{
    static const uint32_t WAYS[] = {ALWAYS_FIGHTS, CAN_CHARGE, FIGHTS_ARMED};
    for (int i = 0; i < (int)COUNT(WAYS); i++) tell_entity(SET_FIGHTING, who, 2, WAYS[i], (uint32_t)on, 0);
}
