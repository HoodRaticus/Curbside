/* The car icon on the map.
 *
 * Each character's car icon is one of the game's "map locations", with its own number. A script
 * keeps a list of which car each icon stands for, as a .NET-style dictionary: icon -> serial.
 * Recorded and read on 29 December 2026: when Pay 'n' Spray buys the car, the game takes it out of that
 * list and calls the function below with the icon and 0. Our sales did neither, so the icon
 * stayed. Taking it out of the list alone (tried in the running game) left an icon named "Jason's Vehicle"
 * without the car's details, so both are needed.
 *
 * The icon is found through the sold car, so no character is named here. Nothing is changed unless
 * the list and all of its bookkeeping fit. src/recorder/icon_list.py is the same removal,
 * compared there with what the game did itself. Included by plugin.c after lastcar.h.
 */
#define SHOW_LOCATION 0x480014E54CD33903ull /* MISC::_SET_DISCOVERED_CONTENT_LOCATION(location, on) */

enum { O_BUCKETS = 0, O_ENTRIES = 2, O_COUNT = 4, O_VERSION = 5, O_FREE = 6, O_FREES = 7, O_WORDS = 8 };

/* buckets and entries: the first element. width: words in an entry, {check, next, key, value...} */
typedef struct { uint64_t object, buckets, entries; uint32_t key, slot, size, width; } IconList;

/* An array of `size` elements of `stride` bytes? */
static int is_array(uint64_t at, uint32_t size, uint32_t stride)
{
    uint32_t head[LIST_HEAD];
    return safe_read(at, head, sizeof head) && code_address(head[1]) && head[2] == size && head[3] == size && head[4] == stride && !head[5];
}

/* Fills in the array the entry at this place is in. key and width have to be set. */
static int entry_array(uint64_t at, IconList *list)
{
    uint32_t head[LIST_HEAD], stride = list->width * 4;
    for (uint32_t slot = 0; slot < LONGEST_LIST; slot++) {
        uint64_t start = at - (uint64_t)slot * stride;
        if (!safe_read(start - LIST_HEAD * 4, head, sizeof head)) return 0;
        if (slot >= head[2] || head[2] > LONGEST_LIST || !is_array(start - LIST_HEAD * 4, head[2], stride)) continue;
        list->entries = start;
        list->slot = slot;
        list->size = head[2];
        return 1;
    }
    return 0;
}

/* Is the serial at this place the value of an entry {check, next, icon, serial}? */
static int icon_entry(uint64_t at, uint32_t serial, IconList *list)
{
    uint32_t v[4];
    if (!safe_read(at - 12, v, sizeof v) || v[3] != serial || !v[2] || v[0] != (v[2] & 0x7fffffffu)) return 0;
    if (v[2] == sale_who[0] || v[2] == sale_who[1]) return 0; /* the list of last cars, see lastcar.h */
    list->key = v[2];
    list->width = 4;
    return entry_array(at - 12, list);
}

/* Finds the dictionary that uses this array. Returns how many there are. */
static int icon_object(IconList *list)
{
    static _Alignas(16) uint64_t chunk[8192];
    uint64_t at = note_memory, array = list->entries - LIST_HEAD * 4;
    int count = 0;
    Region r;
    while (at && at - note_memory < MOST_MEMORY && VirtualQuery((const void *)(uintptr_t)at, &r, sizeof r) && r.allocation == note_memory) {
        uint64_t end = r.base + r.size;
        for (uint64_t from = r.base; r.state == 0x1000 && r.now == 4 && from < end && from - note_memory < MOST_MEMORY; from += sizeof chunk) {
            size_t n = end - from < sizeof chunk ? (size_t)(end - from) : sizeof chunk;
            if (!safe_read(from, chunk, n)) continue;
            for (size_t i = 0; i < n / 8; i++) {
                uint64_t buckets;
                if (chunk[i] != array || !safe_read(from + i * 8 - 8, &buckets, 8) || !is_array(buckets, list->size, 4)) continue;
                list->object = from + i * 8 - 8;
                list->buckets = buckets + LIST_HEAD * 4;
                count++;
            }
        }
        at = end;
    }
    return count;
}

/* Takes the entry out the way the game's own Remove does. Returns 0 and changes nothing if the bookkeeping does not fit. */
static int icon_remove(const IconList *list)
{
    uint32_t o[O_WORDS], bucket[LONGEST_LIST], entry[LONGEST_LIST * 6], width = list->width;
    if (!safe_read(list->object, o, sizeof o) || !safe_read(list->buckets, bucket, list->size * 4)
        || !safe_read(list->entries, entry, list->size * width * 4)) return 0;
    uint32_t count = o[O_COUNT], nobody = ~0u, home = (list->key & 0x7fffffffu) % list->size, at = bucket[home], before = nobody;
    if (count > list->size || list->slot >= count || o[O_FREES] >= count) return 0;
    if (o[O_FREES] ? o[O_FREE] >= count : o[O_FREE] != nobody) return 0;
    for (uint32_t steps = 0; at != list->slot; steps++) {
        if (at >= count || steps == count) return 0;
        before = at;
        at = entry[at * width + 1];
    }
    volatile uint32_t *object = (volatile uint32_t *)(uintptr_t)list->object;
    volatile uint32_t *gone = (volatile uint32_t *)(uintptr_t)(list->entries + (uint64_t)at * width * 4);
    if (before == nobody) ((volatile uint32_t *)(uintptr_t)list->buckets)[home] = entry[at * width + 1];
    else ((volatile uint32_t *)(uintptr_t)(list->entries + (uint64_t)before * width * 4))[1] = entry[at * width + 1];
    gone[0] = nobody;
    gone[1] = o[O_FREE];
    for (uint32_t i = 2; i < width; i++) gone[i] = 0;
    object[O_VERSION] = o[O_VERSION] + 1;
    object[O_FREE] = at;
    object[O_FREES] = o[O_FREES] + 1;
    return 1;
}

/* The car is sold and paid: its icon goes. Uses the places forget_last() found. The car can be the
 * last one of both characters, so there can be two icons. */
static void forget_icon(uint32_t serial)
{
    IconList list;
    int icons = 0;
    for (int i = 0; i < last_place_count; i++) {
        if (!icon_entry(last_places[i], serial, &list)) continue;
        Line l = {{0}, 0};
        icons++;
        vise_native_ctx_v1 c = {0};
        c.arg_count = 2;
        c.args[0] = list.key;
        if (icon_object(&list) != 1 || !icon_remove(&list)) add(&l, "ICON the list of icons looks different, nothing changed: ");
        else if (!look_up(SHOW_LOCATION, &c)) add(&l, "ICON off the list, but the game did not switch it off: ");
        else {
            add(&l, "ICON switched off, like at Pay 'n' Spray: ");
            add_hex(&l, list.key);
            say(VISE_LOG_INFO, l.text);
            continue;
        }
        add_hex(&l, list.key);
        say(VISE_LOG_ERROR, l.text);
    }
    if (!icons) say(VISE_LOG_INFO, "ICON no icon stands for the sold car");
}
