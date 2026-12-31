/* The game's memory of a car the player took off the street.
 *
 * The car of the stolen-car mission (hunt.h) is no car of the player's, so once driven the game treats it like any
 * stolen one: a gray icon, with a registration fee. Deleting the car left the icon (HoodRaticus, 30 December 2026).
 * Read that day in a copy of the script memory, with a car taken off the street (src/recorder/list_street_car.py):
 * it is in the same lists as a car of the player's own, by a serial the game made up. It differs in three ways:
 *   - the note (notes.h) has no item, only zeros
 *   - the icon is another "map location", which caricon.h finds by itself
 *   - of the three lists of last cars, only two name it (lastcar.h)
 * So it gets the same clean-up as a sold car. As there is no item to go by, the note has to fit in more ways: the
 * link to this very car, the character playing, and the list of cars that are out must lead from the serial
 * to this note. If not, nothing is changed. Included by plugin.c after remove.h.
 */
static const Guid NO_ITEM;

/* The note of this car, and its serial. 0 unless there is exactly one. */
static uint64_t find_street_note(const Body *car, uint32_t who, uint32_t *serial)
{
    static _Alignas(16) uint64_t chunk[8192 + 2];
    uint32_t note[N_WORDS];
    uint64_t found = 0, at = note_memory;
    int count = 0;
    Region r;
    while (at && at - note_memory < MOST_MEMORY && VirtualQuery((const void *)(uintptr_t)at, &r, sizeof r) && r.allocation == note_memory) {
        uint64_t end = r.base + r.size;
        for (uint64_t from = r.base; r.state == 0x1000 && r.now == 4 && from + 16 <= end && from - note_memory < MOST_MEMORY; from += 65536) {
            size_t n = end - from < sizeof chunk ? (size_t)(end - from) : sizeof chunk;
            if (!safe_read(from, chunk, n)) continue;
            for (size_t i = 0; (i + 2) * 8 <= n && i < 8192; i++) {
                if (chunk[i] != car->handle[0] || chunk[i + 1] != car->handle[1]) continue;
                uint64_t start = from + i * 8 - N_CAR * 4;
                if (start < note_memory || !safe_read(start, note, sizeof note)) continue;
                if (note[N_ITEM] || note[N_ITEM + 1] || note[N_ITEM + 2] || note[N_ITEM + 3]) continue;
                if (note[N_WHO] != who || !note[N_SERIAL] || note[N_SERIAL] == ~0u) continue;
                *serial = note[N_SERIAL];
                found = start;
                count++;
            }
        }
        at = end;
    }
    return count == 1 ? found : 0;
}

/* The same without the car (the game cleared it away by itself): the list of cars that are out leads from the serial
 * to the note. Searching for the serial alone also fits the list of last cars. */
static uint64_t listed_street_note(uint32_t serial, uint32_t who)
{
    uint32_t v[6], note[N_WORDS];
    uint64_t found = 0;
    int count = 0;
    if (!find_last(NO_ITEM, serial)) return 0;
    for (int i = 0; i < last_place_count; i++) {
        if (!safe_read(last_places[i] - 8, v, sizeof v) || v[0] != (serial & 0x7fffffffu) || v[3]) continue;
        uint64_t at = pair(v[4], v[5]) + NOTE_START;
        if (at < note_memory || at - note_memory >= MOST_MEMORY || !read_note(at, NO_ITEM, serial, 0, note) || note[N_WHO] != who) continue;
        found = at;
        count++;
    }
    return count == 1 ? found : 0;
}

/* Any car of the player's leads to the memory block. */
static int find_note_memory(void)
{
    uint32_t inventory;
    Region r;
    note_memory = 0;
    if (collect(&inventory) || !normal_inventory(inventory) || !car_count) return 0;
    _Alignas(16) uint32_t key[16] = {cars[0].guid.w[0], cars[0].guid.w[1], cars[0].guid.w[2], cars[0].guid.w[3]};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = inventory;
    c.args[1] = address(key);
    if (!look_up(GET_ITEM_DATA, &c) || !c.returns[0]) return 0;
    if (!VirtualQuery((const void *)(uintptr_t)c.returns[0], &r, sizeof r)) return 0;
    note_memory = r.allocation;
    return 1;
}

/* The serial the game made up for a car the player drove, or 0. */
static uint32_t street_serial(const Body *car)
{
    uint32_t serial = 0, who = playing_now();
    return who && find_note_memory() && find_street_note(car, who, &serial) ? serial : 0;
}

/* Just before the car is deleted, like at a sale. Not during another deal, which uses the same places.
 * Without a car: it is gone already, and only its serial is known. */
static void forget_street_car(const Body *car, uint32_t serial)
{
    IconList list;
    uint32_t who = playing_now();
    int listed = 0;
    if (!who || !find_note_memory()) { say(VISE_LOG_ERROR, "STREET could not look for the game's note of the car. Its icon may stay until a restart"); return; }
    uint64_t note = car ? find_street_note(car, who, &serial) : listed_street_note(serial, who);
    if (!note) { say(VISE_LOG_INFO, "STREET the game has no note of the car, so there is nothing to clear"); return; }
    if (find_last(NO_ITEM, serial))
        for (int i = 0; i < last_place_count; i++) listed += out_entry(last_places[i], serial, note - NOTE_START, &list);
    if (listed != 1) { say(VISE_LOG_ERROR, "STREET the game's note of the car looks different, nothing changed. Its icon may stay until a restart"); return; }
    sale_who[0] = who;
    const char *wrong = wipe_note(note, NO_ITEM, serial, car);
    if (wrong == NOTE_GONE) { say(VISE_LOG_ERROR, "STREET the note changed meanwhile, nothing changed"); return; }
    Line l = {{0}, 0};
    add(&l, "STREET the game forgets the car, serial ");
    add_hex(&l, serial);
    if (wrong) { add(&l, ", but "); add(&l, wrong); }
    say(wrong ? VISE_LOG_ERROR : VISE_LOG_INFO, l.text);
    forget_last(NO_ITEM, serial);
    forget_icon(serial);
    out_later(note, NO_ITEM, serial);
}
