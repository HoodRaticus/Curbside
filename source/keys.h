/* Enter and Backspace on the game's phone (test 11).
 *
 * The phone only listens to Space (accept) and Left Ctrl (back), and ignores the actions a
 * plugin can send it. So while the phone is out, the script asks for one of those two keys,
 * and it is pressed here for a moment, like the player would. Only with the game in front,
 * so nothing is ever typed into another program. Included by plugin.c.
 */
#define KEY_HOLD 0.08 /* seconds: long enough for the game to see it */

typedef struct { uint32_t type, gap; uint16_t key, scan; uint32_t flags, time, gap2; uint64_t extra, unused; } KeyInput;
#ifdef _WIN32
__declspec(dllimport) void *__stdcall GetForegroundWindow(void);
__declspec(dllimport) uint32_t __stdcall GetWindowThreadProcessId(void *, uint32_t *);
__declspec(dllimport) uint32_t __stdcall GetCurrentProcessId(void);
__declspec(dllimport) uint32_t __stdcall SendInput(uint32_t, KeyInput *, int);
#endif
_Static_assert(sizeof(KeyInput) == 40, "the size Windows expects");

static int32_t key_wanted; /* 1 accept, 2 back. Set by on_ask, on any thread */
static int key_down, keys_said;
static double key_time;

static int press_key(int which, int up)
{
    static const uint16_t KEY[3] = {0, 0x20, 0xA2}, SCAN[3] = {0, 0x39, 0x1D}; /* Space, Left Ctrl */
    KeyInput in = {1, 0, KEY[which], SCAN[which], up ? 2u : 0u, 0, 0, 0, 0};
    return SendInput(1, &in, (int)sizeof in) == 1;
}

static int game_in_front(void)
{
    uint32_t owner = 0;
    void *window = GetForegroundWindow();
    return window && GetWindowThreadProcessId(window, &owner) && owner == GetCurrentProcessId();
}

static void let_go(void)
{
    if (key_down) press_key(key_down, 1);
    key_down = 0;
}

static void keys_tick(double dt)
{
    if (key_down) {
        key_time += dt;
        if (key_time >= KEY_HOLD) let_go();
        return;
    }
    int which = __atomic_exchange_n(&key_wanted, 0, __ATOMIC_ACQ_REL);
    if (!which) return;
    int sent = game_in_front() && press_key(which, 0);
    if (sent) { key_down = which; key_time = 0; }
    if (keys_said < 6) {
        keys_said++;
        say(VISE_LOG_INFO, !sent ? "KEY not sent, the game is not the window in front" : which == 1 ? "KEY Enter: sent accept to the phone" : "KEY Backspace: sent back to the phone");
    }
}
