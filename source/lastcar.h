/* The game's "last car of each character".
 *
 * The game's scripts keep the car each character drove last in several places, and a car sold by
 * this mod stayed in them. Seen on 29 December 2026 in copies of the script memory: with
 * the icon showing, after driving another car, and after Pay 'n' Spray bought the last car. We do
 * what Pay 'n' Spray did to these. Three lists, with an entry for each character:
 *   1. {serial, 0, model, model, character, 0}: all cleared
 *   2. {check, next, character, serial}:        serial 0
 *   3. {serial, character}:                     serial -1
 * And a record for each character, with the car they drove or requested last:
 *   {two fixed item IDs, the car's item ID, one more fixed ID, character, 1}: ID cleared, 1 becomes 0
 * A car off the street (street.h) has no item: only lists 2 and 3 name it, and there is no record.
 * Clearing these (tests 12b and 12c) left the icon on the map. That one is switched off in caricon.h.
 *
 * Checked for the character being played when the sale starts, and for the car's owner if that is
 * someone else. No character is named here, so it does not depend on Jason or Lucia. A list is only
 * touched if its header, its size, the character and the serial all fit, and only if each of a
 * character's three lists fits in exactly one place. A record is recognized by all 18 of its words.
 * While selling, the game makes short-lived copies of it, which are cleared as well.
 * Included by plugin.c after notes.h.
 */
enum { LAST_LISTS = 3, LIST_HEAD = 10, LONGEST_LIST = 16, MOST_PLACES = 128, RECORD_ID = 8, MOST_RECORDS = 8 };

/* Each array starts with an address in the game's own code. Its upper half was 7fff in every recording until 31 December
 * 2026, when it was 7ff8: Windows picks a new place now and then. Sold cars then kept their icon and their place on the lists. */
static int code_address(uint32_t upper) { return upper >> 4 == 0x7ff; }

static const struct { int size, serial; } LAST[LAST_LISTS] = {{6, 0}, {4, 3}, {2, 0}}; /* in words */

#define PERSCHAR_OF_PED 0xC2AFEF69CD5E1C47ull /* PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX */
#define PERSCHAR_HASH   0xE14D40F7F7B2B95Dull /* PERSCHAR::_GET_PERSCHAR_INFO_HASH */

static uint32_t sale_who[2]; /* the character playing, and the car's owner. 0: unknown, or the same */

static uint64_t last_places[MOST_PLACES], last_records[MOST_RECORDS];
static uint32_t last_record_who[MOST_RECORDS];
static int last_place_count, last_record_count;

/* The character being played, asked the way the game's scripts do. 0 if there is none. */
static uint32_t playing_now(void)
{
    vise_native_ctx_v1 me = {0}, one = {0}, hash = {0};
    me.arg_count = 0;
    if (!look_up(PLAYER_PED_ID, &me) || (!me.returns[0] && !me.returns[1])) return 0;
    one.arg_count = 2;
    one.args[0] = me.returns[0];
    one.args[1] = me.returns[1];
    if (!look_up(PERSCHAR_OF_PED, &one) || (!one.returns[0] && !one.returns[1])) return 0;
    hash.arg_count = 2;
    hash.args[0] = one.returns[0];
    hash.args[1] = one.returns[1];
    return look_up(PERSCHAR_HASH, &hash) ? half(hash.returns[0], 0) : 0;
}

/* Is the word at this place the sold car in list `kind`? Returns where its entry starts, or 0. */
static uint64_t last_entry(uint64_t at, int kind, uint32_t serial, uint32_t who)
{
    uint32_t v[6], head[LIST_HEAD];
    int size = LAST[kind].size;
    uint64_t entry = at - (uint64_t)LAST[kind].serial * 4;
    if (!safe_read(entry, v, (size_t)size * 4) || v[LAST[kind].serial] != serial) return 0;
    if (kind == 0 && (v[1] || v[4] != who || v[5])) return 0;
    if (kind == 1 && (v[2] != who || v[0] != (who & 0x7fffffffu))) return 0;
    if (kind == 2 && v[1] != who) return 0;
    for (uint32_t before = 0; before < LONGEST_LIST; before++) {
        if (!safe_read(entry - ((uint64_t)before * (uint64_t)size + LIST_HEAD) * 4, head, sizeof head)) return 0;
        if (code_address(head[1]) && head[2] == head[3] && before < head[2] && head[2] <= LONGEST_LIST
            && head[4] == (uint32_t)size * 4 && !head[5]) return entry;
    }
    return 0;
}

/* Is this the start of the car's item ID in a character's record? Returns the character, or 0. */
static uint32_t last_record(uint64_t at, Guid item)
{
    uint32_t v[18]; /* fixed ID, fixed ID, car, fixed ID, character, 1 */
    if (!safe_read(at - RECORD_ID * 4, v, sizeof v)) return 0;
    for (int i = 0; i < 4; i++)
        if (v[RECORD_ID + i] != item.w[i]) return 0;
    for (int i = 0; i < 16; i += 4)
        if (v[i] != 0x80000000u || v[i + 1]) return 0;
    return v[17] == 1 && (v[16] == sale_who[0] || v[16] == sale_who[1]) ? v[16] : 0;
}

/* Collects every place with the serial, and every record with the item. Returns 0 if there are
 * more than we know what to do with. */
static int find_last(Guid item, uint32_t serial)
{
    static uint32_t chunk[16384];
    uint64_t at = note_memory;
    Region r;
    last_place_count = last_record_count = 0;
    if (!serial || serial == ~0u) return 0;
    while (at && at - note_memory < MOST_MEMORY && VirtualQuery((const void *)(uintptr_t)at, &r, sizeof r) && r.allocation == note_memory) {
        uint64_t end = r.base + r.size;
        for (uint64_t from = r.base; r.state == 0x1000 && r.now == 4 && from < end && from - note_memory < MOST_MEMORY; from += sizeof chunk) {
            size_t n = end - from < sizeof chunk ? (size_t)(end - from) : sizeof chunk;
            if (!safe_read(from, chunk, n)) continue;
            for (size_t i = 0; i < n / 4; i++) {
                uint64_t here = from + i * 4;
                if (chunk[i] == serial) {
                    if (last_place_count == MOST_PLACES) return 0;
                    last_places[last_place_count++] = here;
                } else if (item.w[0] && chunk[i] == item.w[3]) {
                    uint32_t who = last_record(here - 12, item);
                    if (!who) continue;
                    if (last_record_count == MOST_RECORDS) return 0;
                    last_records[last_record_count] = here - 12;
                    last_record_who[last_record_count++] = who;
                }
            }
        }
        at = end;
    }
    return 1;
}

/* The car is sold and paid: nobody drove it last any more. */
static void forget_last(Guid item, uint32_t serial)
{
    int from = item.w[0] ? 0 : 1; /* the first list that has to name it */
    sale_who[1] = note_who == sale_who[0] ? 0 : note_who;
    if (!find_last(item, serial)) {
        say(VISE_LOG_ERROR, "LAST the sold car is in too many places. Nothing changed");
        last_place_count = 0; /* caricon.h uses them next */
        return;
    }
    for (int w = 0; w < 2; w++) {
        if (!sale_who[w]) continue;
        uint64_t found[LAST_LISTS] = {0, 0, 0};
        int lists = 0, records = 0, each[LAST_LISTS] = {0, 0, 0};
        for (int k = 0; k < LAST_LISTS; k++) {
            int fits = 0;
            for (int i = 0; i < last_place_count; i++) {
                uint64_t entry = last_entry(last_places[i], k, serial, sale_who[w]);
                if (entry) { found[k] = entry; fits++; }
            }
            lists += fits == 1;
            each[k] = fits;
        }
        /* All or nothing, so the lists never disagree more than they did. */
        int fits = lists == LAST_LISTS - from && !(from && found[0]);
        if (fits) {
            for (int i = 0; !from && i < 6; i++) ((volatile uint32_t *)(uintptr_t)found[0])[i] = 0;
            ((volatile uint32_t *)(uintptr_t)found[1])[3] = 0;
            ((volatile uint32_t *)(uintptr_t)found[2])[0] = ~0u;
        }
        for (int r = 0; r < last_record_count; r++) {
            if (last_record_who[r] != sale_who[w]) continue;
            volatile uint32_t *record = (volatile uint32_t *)(uintptr_t)last_records[r];
            record[9] = 0;
            for (int i = 0; i < 4; i++) record[i] = 0;
            records++;
        }
        Line l = {{0}, 0};
        add(&l, w ? "LAST owner " : "LAST player ");
        add_hex(&l, sale_who[w]);
        add(&l, ": lists that name the sold car: ");
        add_number(&l, lists);
        add(&l, fits ? " of 3, cleared. Records cleared: " : lists ? " of 3, NOT changed. Records cleared: " : " of 3. Records cleared: ");
        add_number(&l, records);
        if (lists && !fits) { /* 0: that list names no car like this, more than 1: could be either */
            add(&l, ". Times in each list:");
            for (int k = 0; k < LAST_LISTS; k++) { add(&l, " "); add_number(&l, each[k]); }
        }
        say(lists && !fits ? VISE_LOG_ERROR : VISE_LOG_INFO, l.text);
    }
}
