/* The game's own note about a car that is out.
 *
 * One of the game's scripts keeps a note for each car of the player's that is out: its item, serial, where
 * it stands, a link to the physical car, and a timer. If the car vanishes while the
 * note still points at it, the script builds it again from a saved state, about every 40
 * seconds. That is why sold cars came back (tests 9e to 9h).
 *
 * Recorded with src/recorder on 29 December 2026: when Pay 'n' Spray buys a car, the game
 * deletes the saved state, gives back the area lock, unlinks the car and stops the
 * timers. wipe_note() does the same. It has to happen BEFORE the item is taken away: done after
 * it (tests 9i to 11), the game ties the sold item to the car once more. The game still keeps the note
 * until a restart (test 12), which does no harm that we know of: the icon on the map comes from
 * elsewhere (lastcar.h). note_watch() logs whether the note is there. The note lives in the memory of the game's scripts, where vehicle
 * records are too. It counts as found only if item, serial and the link to the car next to
 * the player all match, and only once. Word 8 was 1 in the first notes seen, but 0 for a
 * car just driven out (test 9i), so it is not checked. Included by plugin.c after world.h.
 */
#define FORGET_STATE 0xBCFFB9AACDAD9EAEull /* VEHICLE::_REMOVE_VEHICLE_CACHED_STATE */
#define RELEASE_LOCK 0x1BB6E1EE02013391ull /* VOLUME::_RELEASE_LOCK_VOLUME */
#define STOP_TIMER   0x6E17E8E6D54EB2D2ull /* SCRIPT::_STOP_SCRIPT_TIMER, takes the timer's address */

/* Places in the note, counted in 32-bit words. */
#define LET_GO       0xBE729DC69D64058Bull /* SET_VEHICLE_AS_NO_LONGER_NEEDED, takes the address of the link */

enum { N_TIMER = 0, N_LOCK = 5, N_STATE = 11, N_ITEM = 14, N_TIMER2 = 21, N_CAR = 30, N_FLOAT = 41, N_WHO = 42, N_SERIAL = 45, N_WORDS = 46,
       N_KIND = 47 }; /* read for the log only: seems to be the number of doors */

#define MOST_MEMORY (256ull << 20) /* it was 13 MB */

typedef struct { uint64_t base, allocation; uint32_t protect, pad; uint64_t size; uint32_t state, now, kind, pad2; } Region;
#ifdef _WIN32
__declspec(dllimport) size_t __stdcall VirtualQuery(const void *, Region *, size_t);
#else
static size_t VirtualQuery(const void *at, Region *r, size_t n) { (void)at; (void)r; (void)n; return 0; }
#endif

static uint32_t note_who;    /* the character the sold car belongs to */
static uint64_t note_memory; /* start of the memory block the notes are in */
static int note_seen[2];     /* places with the item, and with its serial too. For the log */

static int read_note(uint64_t at, Guid item, uint32_t serial, const Body *car, uint32_t note[N_WORDS])
{
    if (!safe_read(at, note, N_WORDS * 4)) return 0;
    for (int i = 0; i < 4; i++)
        if (note[N_ITEM + i] != item.w[i]) return 0;
    note_seen[0]++;
    if (note[N_SERIAL] != serial) return 0;
    note_seen[1]++;
    if (!car) return 1;
    return pair(note[N_CAR], note[N_CAR + 1]) == car->handle[0] && pair(note[N_CAR + 2], note[N_CAR + 3]) == car->handle[1];
}

/* The address of the car's note, or 0 unless there is exactly one. Without a car: any note of the item. */
static uint64_t find_note(Guid item, uint32_t serial, const Body *car)
{
    static _Alignas(16) uint64_t chunk[8192 + 2];
    uint32_t note[N_WORDS];
    uint64_t found = 0, at = note_memory;
    int count = 0;
    Region r;
    note_seen[0] = note_seen[1] = 0;
    while (at && at - note_memory < MOST_MEMORY && VirtualQuery((const void *)(uintptr_t)at, &r, sizeof r) && r.allocation == note_memory) {
        uint64_t end = r.base + r.size;
        /* Committed, readable and writable. */
        for (uint64_t from = r.base; r.state == 0x1000 && r.now == 4 && from + 16 <= end && from - note_memory < MOST_MEMORY; from += 65536) {
            size_t n = end - from < sizeof chunk ? (size_t)(end - from) : sizeof chunk;
            if (!safe_read(from, chunk, n)) continue;
            for (size_t i = 0; (i + 2) * 8 <= n && i < 8192; i++)
                if (chunk[i] == pair(item.w[0], item.w[1]) && chunk[i + 1] == pair(item.w[2], item.w[3])
                    && read_note(from + i * 8 - N_ITEM * 4, item, serial, car, note)) {
                    found = from + i * 8 - N_ITEM * 4;
                    count++;
                }
        }
        at = end;
    }
    if (count == 1 || !car) return found;
    Line l = {{0}, 0};
    add(&l, "NOTE item seen ");
    add_number(&l, note_seen[0]);
    add(&l, " times, with its serial ");
    add_number(&l, note_seen[1]);
    add(&l, ", linked to this car ");
    add_number(&l, count);
    add(&l, note_memory ? "" : ". No memory block");
    say(VISE_LOG_ERROR, l.text);
    return 0;
}

/* Finds the memory block through the car's record, then the note in it. */
static uint64_t find_note_first(uint32_t inventory, Guid item, uint32_t serial, const Body *car)
{
    _Alignas(16) uint32_t key[16] = {item.w[0], item.w[1], item.w[2], item.w[3]};
    vise_native_ctx_v1 c = {0};
    Region r;
    note_memory = 0;
    c.arg_count = 2;
    c.args[0] = inventory;
    c.args[1] = address(key);
    if (!look_up(GET_ITEM_DATA, &c) || !c.returns[0]) return 0;
    if (!VirtualQuery((const void *)(uintptr_t)c.returns[0], &r, sizeof r)) return 0;
    note_memory = r.allocation;
    return find_note(item, serial, car);
}

static int stop_timer(uint64_t at)
{
    vise_native_ctx_v1 c = {0};
    uint32_t left = 1;
    c.arg_count = 1;
    c.args[0] = at;
    return look_up(STOP_TIMER, &c) && safe_read(at, &left, 4) && !left;
}

static void add_note(Line *l, uint64_t at)
{
    uint32_t note[N_KIND + 1];
    if (!safe_read(at, note, sizeof note)) { add(l, "unreadable"); return; }
    add(l, "kind ");
    add_number(l, note[N_KIND]);
    add(l, ", timer ");
    add_hex(l, note[N_TIMER]);
    add(l, ", link ");
    add_hex(l, note[N_CAR + 2]);
    add(l, ", words 8 34 35 ");
    add_hex(l, note[8]);
    add(l, " ");
    add_hex(l, note[34]);
    add(l, " ");
    add_hex(l, note[35]);
}

static const char NOTE_GONE[] = "the note is gone or changed";

/* Makes the game let go of the car, in the order Pay 'n' Spray does, just before the item is
 * taken away. Returns 0, or what went wrong. NOTE_GONE: nothing was touched. */
static const char *wipe_note(uint64_t at, Guid item, uint32_t serial, const Body *car)
{
    uint32_t note[N_WORDS];
    if (!read_note(at, item, serial, car, note)) return NOTE_GONE;
    note_who = note[N_WHO];
    Line l = {{0}, 0};
    add(&l, "NOTE before: ");
    add_note(&l, at);
    say(VISE_LOG_INFO, l.text);
    const char *wrong = 0;
    if (note[N_STATE] && note[N_STATE] != ~0u) {
        vise_native_ctx_v1 c = {0};
        c.arg_count = 1;
        c.args[0] = note[N_STATE];
        if (!look_up(FORGET_STATE, &c)) wrong = "the saved state was not deleted";
    }
    if (note[N_LOCK]) {
        vise_native_ctx_v1 c = {0};
        c.arg_count = 2;
        c.args[0] = note[N_LOCK];
        if (!look_up(RELEASE_LOCK, &c)) wrong = "the area lock was not released";
    }
    volatile uint32_t *live = (volatile uint32_t *)(uintptr_t)at;
    live[N_LOCK] = 0;
    vise_native_ctx_v1 c = {0};
    c.arg_count = 1;
    c.args[0] = at + N_CAR * 4;
    if (!look_up(LET_GO, &c)) wrong = "the car was not let go";
    for (int i = 0; i < 4; i++) live[N_CAR + i] = 0;
    live[N_FLOAT] = 0;
    if (!stop_timer(at + N_TIMER * 4) || !stop_timer(at + N_TIMER2 * 4)) wrong = "a timer did not stop";
    return wrong;
}

/* After a sale: did the game drop the note? For the log only. One read of memory at each of these
 * times, one search the first time it looks gone, and no game calls. */
static const int NOTE_LOOKS[4] = {1, 5, 30, 120}; /* seconds */
static struct { int on, look; double time; uint64_t at; Guid item; uint32_t serial; } after_sale;

static void note_watch(uint64_t at, Guid item, uint32_t serial)
{
    after_sale.on = DETAIL;
    after_sale.look = 0;
    after_sale.time = 0;
    after_sale.at = at;
    after_sale.item = item;
    after_sale.serial = serial;
}

static void notes_tick(double dt)
{
    uint32_t note[N_WORDS];
    if (!after_sale.on) return;
    after_sale.time += dt;
    if (after_sale.time < NOTE_LOOKS[after_sale.look]) return;
    int there = read_note(after_sale.at, after_sale.item, after_sale.serial, 0, note);
    if (!there) { /* gone, or the game moved it */
        uint64_t at = find_note(after_sale.item, after_sale.serial, 0);
        if (at) after_sale.at = at;
        there = at != 0;
    }
    Line l = {{0}, 0};
    add(&l, "NOTE ");
    add_number(&l, NOTE_LOOKS[after_sale.look]);
    add(&l, there ? " seconds after the sale: STILL THERE, " : " seconds after the sale: gone, the game dropped the sold car");
    if (there) add_note(&l, after_sale.at);
    say(VISE_LOG_INFO, l.text);
    if (!there || ++after_sale.look == 4) after_sale.on = 0;
}
