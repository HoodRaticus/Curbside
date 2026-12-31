/* The game's list of the player's cars that are out.
 *
 * One of the game's scripts keeps a dictionary: serial -> its note of the car (notes.h). Pay 'n' Spray
 * takes the sold car out of it. We did not (tests 9 to 12d), so the game went on thinking the car
 * was out: asking for another car brought back the sold one's icon, and the other car did not come.
 * Taking it out in the running game cured that (HoodRaticus, 29 December 2026).
 *
 * While a car is out, one task of the script is busy with its note. It stops soon after the game lets go of
 * the car. A stopped task has -2 behind its link to the note. We wait for that, so no task loses its car
 * halfway. While a buyer drives off, that takes a while, so we remember where the task is
 * and read only that, five times a second. The big search runs again once it stops. src/recorder/out_list.py is the same removal, compared there with what the game did itself.
 * Included by plugin.c after caricon.h.
 */
enum { MOST_SALES = 4, MOST_TASKS = 8, NOTE_START = 0x80 }; /* our note starts 0x80 into the game's */
#define OUT_FIRST 1.0   /* seconds after the sale */
#define OUT_LAST  120.0
#define OUT_PEEK  0.2   /* between two looks at the tasks we know of */
#define OUT_AGAIN 1.0   /* between two big searches */
static struct {
    int on, tasks;
    double time, next;
    uint64_t note, task[MOST_TASKS]; /* where the busy tasks keep their link to the note */
    Guid item;
    uint32_t serial, who[2];
} out_sale[MOST_SALES];

/* Is the serial at this place the key of an entry {check, next, serial, 0, address of the note}? */
static int out_entry(uint64_t at, uint32_t serial, uint64_t note, IconList *list)
{
    uint32_t v[6];
    if (!safe_read(at - 8, v, sizeof v) || v[0] != (serial & 0x7fffffffu) || v[2] != serial || v[3] || pair(v[4], v[5]) != note) return 0;
    list->key = serial;
    list->width = 6;
    return entry_array(at - 8, list);
}

static int task_busy(uint64_t at, uint64_t note)
{
    uint64_t link;
    uint32_t state;
    return safe_read(at, &link, 8) && link == note && (!safe_read(at + 8, &state, 4) || state != ~1u);
}

/* How many tasks are still busy with the note, and where the first few are. */
static int note_users(uint64_t note, uint64_t own, uint64_t task[MOST_TASKS])
{
    static _Alignas(16) uint64_t chunk[8192];
    uint64_t at = note_memory;
    int busy = 0;
    Region r;
    while (at && at - note_memory < MOST_MEMORY && VirtualQuery((const void *)(uintptr_t)at, &r, sizeof r) && r.allocation == note_memory) {
        uint64_t end = r.base + r.size;
        for (uint64_t from = r.base; r.state == 0x1000 && r.now == 4 && from < end && from - note_memory < MOST_MEMORY; from += sizeof chunk) {
            size_t n = end - from < sizeof chunk ? (size_t)(end - from) : sizeof chunk;
            if (!safe_read(from, chunk, n)) continue;
            for (size_t i = 0; i < n / 8; i++) {
                if (chunk[i] != note || from + i * 8 == own || !task_busy(from + i * 8, note)) continue;
                if (busy < MOST_TASKS) task[busy] = from + i * 8;
                busy++;
            }
        }
        at = end;
    }
    return busy;
}

static void out_later(uint64_t note, Guid item, uint32_t serial)
{
    for (int i = 0; i < MOST_SALES; i++) {
        if (out_sale[i].on) continue;
        out_sale[i].on = 1;
        out_sale[i].tasks = 0;
        out_sale[i].time = 0;
        out_sale[i].next = OUT_FIRST;
        out_sale[i].note = note - NOTE_START;
        out_sale[i].item = item;
        out_sale[i].serial = serial;
        out_sale[i].who[0] = sale_who[0];
        out_sale[i].who[1] = sale_who[1];
        return;
    }
    say(VISE_LOG_ERROR, "OUT too many sales at once. The sold car stays on the list of cars that are out");
}

static void send_free(void); /* store.h */

/* One look. Returns 1 when done with this car. */
static int out_look(int s)
{
    IconList list, one;
    Line l = {{0}, 0};
    int found = 0, busy;
    if (!note_memory) return 0; /* another sale is just being looked up */
    if (!find_last(out_sale[s].item, out_sale[s].serial)) last_place_count = 0;
    for (int i = 0; i < last_place_count; i++)
        if (out_entry(last_places[i], out_sale[s].serial, out_sale[s].note, &one)) { list = one; found++; }
    if (!found) {
        say(VISE_LOG_INFO, "OUT the sold car is not on the list of cars that are out");
        return 1;
    }
    busy = note_users(out_sale[s].note, list.entries + (uint64_t)list.slot * 24 + 16, out_sale[s].task);
    out_sale[s].tasks = busy < MOST_TASKS ? busy : MOST_TASKS;
    if (busy && out_sale[s].time < OUT_LAST) return 0;
    if (busy) add(&l, "OUT the game is still busy with the sold car after ");
    else if (found > 1 || icon_object(&list) != 1 || !icon_remove(&list)) add(&l, "OUT the list looks different, nothing changed. Seconds: ");
    else {
        add(&l, "OUT the sold car is off the list of cars that are out, like at Pay 'n' Spray. Seconds: ");
        add_number(&l, (int)out_sale[s].time);
        say(VISE_LOG_INFO, l.text);
        /* If the game put the icon back meanwhile, it goes again. */
        uint32_t who[2] = {sale_who[0], sale_who[1]}; /* the next sale can be under way */
        sale_who[0] = out_sale[s].who[0];
        sale_who[1] = out_sale[s].who[1];
        for (int i = 0; i < last_place_count; i++)
            if (icon_entry(last_places[i], out_sale[s].serial, &one)) { forget_icon(out_sale[s].serial); break; }
        sale_who[0] = who[0];
        sale_who[1] = who[1];
        return 1;
    }
    add_number(&l, (int)out_sale[s].time);
    say(VISE_LOG_ERROR, l.text);
    return 1;
}

static void out_tick(double dt)
{
    for (int s = 0; s < MOST_SALES; s++) {
        if (!out_sale[s].on) continue;
        out_sale[s].time += dt;
        if (out_sale[s].time < out_sale[s].next) continue;
        int busy = 0;
        for (int i = 0; i < out_sale[s].tasks; i++) busy |= task_busy(out_sale[s].task[i], out_sale[s].note);
        out_sale[s].next = out_sale[s].time + (busy ? OUT_PEEK : OUT_AGAIN);
        if (busy && out_sale[s].time < OUT_LAST) continue;
        if (!out_look(s)) continue;
        out_sale[s].on = 0;
        int more = 0;
        for (int i = 0; i < MOST_SALES; i++) more |= out_sale[i].on;
        if (!more) send_free();
    }
}
