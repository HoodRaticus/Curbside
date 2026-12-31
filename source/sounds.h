/* Voices (test 11) and the cash sound (test 12).
 *
 * A person is asked to say one of the game's own lines: a greeting, a thank you, a
 * complaint. Not every voice has every line, so there is a second choice, and silence is
 * no fault. The request is filled the way the game's scripts do it, from the VISE project's
 * notes. The cash sound is the one the game plays when you pick up cash, seen in our own recording
 * of 29 December 2026: two sounds, the second about a second after the first. How to call it comes from VISE's phone sounds (MIT licence).
 * No game calls unless something was just said or paid. Included by meet.h.
 */
#define SPEAK          0xD72BDB9D71FB0122ull /* PLAY_PED_AMBIENT_SPEECH_NATIVE */
#define SPEAKING       0x56C92433B5671DD7ull /* the line playing now, 0 when silent */
#define SAY_HELLO      0x9123729Au
#define SAY_HI         0x9C023ECAu
#define SAY_THANKS     0x697B520Fu
#define SAY_BYE        0x9AE2B3FCu
#define SAY_INSULT     0xA2BF3AD2u
#define SAY_TAUNT      0x7544FF0Bu

#define BANK_MAKE      0x75974C32670BA685ull
#define BANK_DROP      0x8CEF1452C8BFAFA2ull
#define SOUND_MAKE     0xEA8BDD2E7DA931BAull
#define SOUND_READY    0x7D02B81E75B54F63ull
#define SOUND_NUMBER   0xEF0DACEE0FEC2E10ull
#define SOUND_PLAY     0x8EC3AB43B3C128B2ull
#define SOUND_DROP     0x06400395719392FDull
#define CASH_SOUNDS    0x5043C51Eu /* cash in hand. 0x7B002D09, bank_cash_sounds, is the BuckMe one */
#define CASH_AMOUNT    0x81DBF0B9u /* the sound goes with how much it is */
#define CASH_WAIT      1.0         /* seconds: about when the money changes hands */
#define CASH_GAP       1.0         /* from the first sound to the second: 0.94 and 1.17 in the game */
#define CASH_LENGTH    4.0

static struct { int on; double time; uint64_t who[2]; const char *what; } voice;
static struct { int on, playing, started; double time; float dollars; int bank[2], sound[2]; } cash_sound;

static int say_line(const uint64_t who[2], const uint64_t to[2], uint32_t line)
{
    static _Alignas(16) uint64_t cell[14]; /* the game wants it 8 bytes past a 16-byte step */
    uint64_t *r = cell + 1;
    for (int i = 0; i < 14; i++) cell[i] = 0;
    r[2] = line;
    r[3] = 0xA7D938A5FFFFFFFFull;
    r[4] = 0x400000000ull;
    r[5] = 2 | to[0] << 32; /* who it is said to starts in the middle of a cell */
    r[6] = to[0] >> 32 | to[1] << 32;
    r[7] = to[1] >> 32;
    r[8] = 0x0001010100000002ull;
    vise_native_ctx_v1 c = {0};
    c.arg_count = 3;
    c.args[0] = who[0];
    c.args[1] = who[1];
    c.args[2] = address(r);
    return look_up(SPEAK, &c) && (c.returns[0] & 0xff);
}

/* Says one of two lines to the player. */
static void speak(const uint64_t who[2], uint32_t first, uint32_t second, const char *what)
{
    int before_us = failed;
    vise_native_ctx_v1 me = {0};
    if (look_up(PLAYER_PED_ID, &me)) {
        int done = say_line(who, me.returns, first) ? 1 : say_line(who, me.returns, second) ? 2 : 0;
        Line l = {{0}, 0};
        add(&l, "VOICE ");
        add(&l, what);
        add(&l, done == 1 ? ": accepted" : done ? ": accepted the second line" : ": the game has no such line for this person");
        say(VISE_LOG_INFO, l.text);
        voice.on = done != 0;
        voice.time = 0;
        voice.who[0] = who[0];
        voice.who[1] = who[1];
        voice.what = what;
    }
    failed = before_us;
}

static void play_cash_sound(int64_t dollars)
{
    if (cash_sound.on) return;
    cash_sound.on = 1;
    cash_sound.playing = 0;
    cash_sound.time = 0;
    cash_sound.dollars = (float)dollars;
}

/* One of the two sounds of getting cash. 1 if it started. */
static int start_sound(int i, uint32_t name)
{
    static _Alignas(16) uint64_t options[12]; /* all zero, like the game's */
    union { float f; uint32_t u; } dollars = {cash_sound.dollars};
    vise_native_ctx_v1 b = {0}, m = {0}, n = {0}, r = {0}, p = {0};
    for (int k = 0; k < 12; k++) options[k] = 0;
    cash_sound.bank[i] = cash_sound.sound[i] = -1;
    b.arg_count = 2;
    b.args[0] = CASH_SOUNDS;
    if (!look_up(BANK_MAKE, &b) || (int32_t)b.returns[0] < 0) return 0;
    cash_sound.bank[i] = (int32_t)b.returns[0];
    m.arg_count = 3;
    m.args[0] = b.returns[0];
    m.args[1] = name;
    m.args[2] = address(options + 1);
    if (!look_up(SOUND_MAKE, &m) || (int32_t)m.returns[0] < 0) return 0;
    cash_sound.sound[i] = (int32_t)m.returns[0];
    n.arg_count = 3;
    n.args[0] = m.returns[0];
    n.args[1] = CASH_AMOUNT;
    n.args[2] = dollars.u;
    look_up(SOUND_NUMBER, &n);
    r.arg_count = 1;
    r.args[0] = m.returns[0];
    look_up(SOUND_READY, &r);
    p.arg_count = 2;
    p.args[0] = m.returns[0];
    p.args[1] = address(options + 1);
    return look_up(SOUND_PLAY, &p);
}

static void drop_sound(uint64_t native, int id)
{
    vise_native_ctx_v1 c = {0};
    if (id < 0) return;
    c.arg_count = 1;
    c.args[0] = (uint32_t)id;
    look_up(native, &c);
}

static void sounds_tick(double dt)
{
    if (!voice.on && !cash_sound.on) return;
    int before_us = failed;
    voice.time += dt;
    if (voice.on && voice.time >= 0.5) {
        vise_native_ctx_v1 c = {0};
        voice.on = 0;
        c.arg_count = 2;
        c.args[0] = voice.who[0];
        c.args[1] = voice.who[1];
        if (exists(voice.who) && look_up(SPEAKING, &c)) {
            Line l = {{0}, 0};
            add(&l, "VOICE ");
            add(&l, voice.what);
            add(&l, (uint32_t)c.returns[0] ? ": being said, line " : ": nothing is being said ");
            add_hex(&l, (uint32_t)c.returns[0]);
            say(VISE_LOG_INFO, l.text);
        }
    }
    cash_sound.time += dt;
    if (cash_sound.on && !cash_sound.playing && cash_sound.time >= CASH_WAIT) {
        cash_sound.bank[1] = cash_sound.sound[1] = -1;
        cash_sound.started = start_sound(0, 0x61C5E079u);
        cash_sound.playing = 1;
        cash_sound.time = 0;
    } else if (cash_sound.on && cash_sound.playing == 1 && cash_sound.time >= CASH_GAP) {
        int both = start_sound(1, 0xC6B980D9u) && cash_sound.started;
        cash_sound.playing = 2;
        say(both ? VISE_LOG_INFO : VISE_LOG_ERROR, both ? "SOUND the cash sound was started" : "SOUND the cash sound did not start");
    } else if (cash_sound.on && cash_sound.playing == 2 && cash_sound.time >= CASH_LENGTH) {
        for (int i = 0; i < 2; i++) { drop_sound(BANK_DROP, cash_sound.bank[i]); drop_sound(SOUND_DROP, cash_sound.sound[i]); }
        cash_sound.on = 0;
    }
    failed = before_us;
}
