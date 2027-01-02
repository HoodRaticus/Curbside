/* Curbside, a car dealership mod: the plugin. Copyright (c) 2026 HoodRaticus.
 *
 * A phone store that buys and sells new and used cars. The script
 * curbside.luau shows it and asks (store.h), buy.h and remove.h do it,
 * meet.h brings a buyer to a meeting, sounds.h gives them a voice, keys.h helps with the phone, used.h makes up the used cars, wrecks.h counts accidents, standard.h makes store cars the standard version, and world.h finds the physical car.
 * It installs no hooks. Results go to vise.log.
 *
 * How the game stores cars was worked out by PandaMart (Copyright (c) 2026
 * Leering and contributors) and Vice All You Can Buy. This file is adapted
 * from their code and is GPL-3.0-or-later.
 */
#include "vise.h"

#ifdef _WIN32
__declspec(dllimport) void *__stdcall GetCurrentProcess(void);
static void let_go(void);
__declspec(dllimport) int __stdcall ReadProcessMemory(void *, const void *, void *, size_t, size_t *);
int __stdcall DllMain(void *module, unsigned long reason, void *reserved)
{
    (void)module; (void)reserved;
    if (!reason) let_go(); /* never leave a key held down */
    return 1;
}
int _fltused = 1;
/* No C runtime is linked, and the compiler may ask for these. */
void *memset(void *to, int value, size_t n)
{
    volatile unsigned char *p = to;
    while (n--) *p++ = (unsigned char)value;
    return to;
}
void *memcpy(void *to, const void *from, size_t n)
{
    volatile unsigned char *p = to;
    const unsigned char *q = from;
    while (n--) *p++ = *q++;
    return to;
}
#else
int test_read(uint64_t from, void *to, size_t n);
#endif

#include "car_names.h"
#include "prices.h"

/* 1: writes down every car and person at a dealer, and what the game does with a sold car afterwards. For mapping new
 * places only: it costs time and fills the log. build with -DDETAIL=1 */
#ifndef DETAIL
#define DETAIL 0
#endif
#define BUILD_STAMP 1794606036u /* game build 1.0.2.1 */
#define KEY_SCAN 0xDEu          /* ' on a US keyboard: lists the player's cars. Only with DETAIL */
#define SHOP_SERIAL 0x5bd1e995u /* our cars and PandaMart's: serial = last word of item ID ^ this */
#define HUD_SECONDS 20.0
#define MAX_CARS 128
#define MAX_CHILDREN 1024
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

/* Lookup functions, by their hash in this build. */
#define PLAYER_PED_ID     0x6471F11FF69D8A77ull
#define INVENTORY_OF_PED  0x5C09919CEC2DCB5Dull
#define GET_ITEM          0x3B546F7668FF1710ull
#define GET_CHILD         0xD4C7C4BB3265B7A0ull
#define FIND_ITEM         0xE7A37576779202C1ull
#define GET_ITEM_DATA     0x4FC0409EFDA5E4E0ull

typedef struct { uint32_t w[4]; } Guid;
typedef struct { Guid guid; uint32_t id; Guid parent; uint32_t slot; int64_t count; } Item;
typedef struct { Guid guid; uint32_t id, item_a, item_b, serial, slot, flags, property; int parked; } Car;

static const Guid STORAGE_CITY = {{0x80000000u, 0, 0x40d8afd4u, 0xcf457ea7u}};
static const Guid PROPERTIES_CITY = {{0x80000000u, 0, 0x40d8afd4u, 0xcf457eaau}};

static const vise_host_api_v1 *host;
static int32_t scan_wanted;
static int failed; /* a lookup failed during this scan */
static char hud_line[160] = "Curbside: open it on your phone, or press Numpad +";
static double hud_time = DETAIL ? 0 : HUD_SECONDS; /* the script says it once per save */
static Car cars[MAX_CARS], before[MAX_CARS];
static int car_count, before_count, too_many;
static uint32_t story_group; /* the third word of the storage's ID. Cars the story gave have it too, seen in one save */

/* ---- text ---- */

typedef struct { char text[240]; size_t len; } Line;

static size_t length(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

static vise_str_view_t view(const char *s)
{
    vise_str_view_t v = {s, length(s)};
    return v;
}

static void add(Line *l, const char *s)
{
    while (*s && l->len + 1 < sizeof l->text) l->text[l->len++] = *s++;
    l->text[l->len] = 0;
}

static void add_hex(Line *l, uint32_t n)
{
    char out[9];
    for (int i = 0; i < 8; i++) out[i] = "0123456789abcdef"[n >> (28 - 4 * i) & 15];
    out[8] = 0;
    add(l, out);
}

static void add_number(Line *l, int n)
{
    char out[12];
    int i = 11;
    out[i] = 0;
    do { out[--i] = (char)('0' + n % 10); n /= 10; } while (n && i);
    add(l, out + i);
}

static void add_money(Line *l, int64_t n)
{
    char out[32];
    int i = 31, digits = 0;
    if (n < 0) { add(l, "-"); n = -n; }
    out[i] = 0;
    do {
        if (digits && digits % 3 == 0) out[--i] = ',';
        out[--i] = (char)('0' + n % 10);
        n /= 10;
        digits++;
    } while (n && i > 2);
    add(l, "$");
    add(l, out + i);
}

static void say(vise_log_level_t level, const char *text)
{
    Line l = {{0}, 0};
    add(&l, "[curbside] ");
    add(&l, text);
    host->log(host->ctx, level, view(l.text));
}

static void show(const char *text)
{
    size_t i = 0;
    for (; text[i] && i + 1 < sizeof hud_line; i++) hud_line[i] = text[i];
    hud_line[i] = 0;
    hud_time = 0;
}

/* ---- game lookups ---- */

static uint32_t name_hash(const char *s)
{
    uint32_t h = 0;
    for (; *s; s++) { h += (unsigned char)*s; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

static uint64_t address(const void *p) { return (uint64_t)(uintptr_t)p; }

static int same_guid(Guid a, Guid b)
{
    return a.w[0] == b.w[0] && a.w[1] == b.w[1] && a.w[2] == b.w[2] && a.w[3] == b.w[3];
}

static int look_up(uint64_t hash, vise_native_ctx_v1 *c)
{
    c->size = sizeof *c;
    c->flags = 0;
    vise_status_t status = host->invoke_native(host->ctx, hash, c);
    if (status == VISE_OK) return 1;
    if (!failed) {
        Line l = {{0}, 0};
        add(&l, "FAIL lookup ");
        add_hex(&l, (uint32_t)(hash >> 32));
        add_hex(&l, (uint32_t)hash);
        add(&l, ": ");
        add(&l, vise_status_name(status));
        say(VISE_LOG_ERROR, l.text);
    }
    failed = 1;
    return 0;
}

/* Buffers are larger than what the game reads or writes. */
static int read_item(uint64_t hash, uint32_t inventory, Guid guid, int child, Item *item)
{
    _Alignas(16) uint32_t key[16] = {guid.w[0], guid.w[1], guid.w[2], guid.w[3]};
    _Alignas(16) uint32_t out[64] = {0};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 4;
    c.args[0] = inventory;
    c.args[1] = address(key);
    if (child < 0) {
        c.args[2] = address(out);
    } else {
        c.args[2] = (uint64_t)child;
        c.args[3] = address(out);
    }
    if (!look_up(hash, &c) || !(c.returns[0] & 0xff) || out[0] != 0x80000000u) return 0;
    for (int i = 0; i < 4; i++) {
        item->guid.w[i] = out[i];
        item->parent.w[i] = out[5 + i];
    }
    item->id = out[4];
    item->slot = out[9];
    item->count = (int64_t)(out[12] | (uint64_t)out[13] << 32);
    return 1;
}

static int get_item(uint32_t inventory, Guid guid, Item *item)
{
    return read_item(GET_ITEM, inventory, guid, -1, item);
}

static int get_child(uint32_t inventory, Guid parent, int index, Item *item)
{
    return index < MAX_CHILDREN && !failed && read_item(GET_CHILD, inventory, parent, index, item);
}

static int find_item(uint32_t inventory, Guid parent, uint32_t id, uint32_t slot, Guid *found)
{
    _Alignas(16) uint32_t key[16] = {parent.w[0], parent.w[1], parent.w[2], parent.w[3]};
    _Alignas(16) uint32_t out[64] = {0};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 5;
    c.args[0] = inventory;
    c.args[1] = address(key);
    c.args[2] = id;
    c.args[3] = slot;
    c.args[4] = address(out);
    if (!look_up(FIND_ITEM, &c) || !(c.returns[0] & 0xff) || out[0] != 0x80000000u) return 0;
    for (int i = 0; i < 4; i++) found->w[i] = out[i];
    return 1;
}

/* Copies game memory. A bad address fails instead of crashing. */
static int safe_read(uint64_t at, void *to, size_t n)
{
    if (at < 0x10000 || at >> 47) return 0;
#ifdef _WIN32
    size_t got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (const void *)(uintptr_t)at, to, n, &got) && got == n;
#else
    return test_read(at, to, n);
#endif
}

/* The game's 0x70-byte vehicle record. */
static int vehicle_record(uint32_t inventory, Guid guid, uint64_t record[14])
{
    _Alignas(16) uint32_t key[16] = {guid.w[0], guid.w[1], guid.w[2], guid.w[3]};
    vise_native_ctx_v1 c = {0};
    c.arg_count = 2;
    c.args[0] = inventory;
    c.args[1] = address(key);
    if (!look_up(GET_ITEM_DATA, &c)) return 0;
    return safe_read(c.returns[0], record, 14 * 8) && record[0] != 0;
}

/* ---- the scan ---- */

static void add_car(uint32_t inventory, const Item *item, int parked, uint32_t property)
{
    uint64_t record[14];
    if (!vehicle_record(inventory, item->guid, record)) return;
    for (int i = 0; i < car_count; i++)
        if (cars[i].item_a == item->guid.w[2] && cars[i].item_b == item->guid.w[3]) return;
    if (car_count == MAX_CARS) { too_many = 1; return; }
    Car *car = &cars[car_count++];
    car->guid = item->guid;
    car->id = item->id;
    car->item_a = item->guid.w[2];
    car->item_b = item->guid.w[3];
    car->serial = (uint32_t)(record[2] >> 32);
    car->flags = (uint32_t)(record[4] >> 32);
    car->slot = item->slot;
    car->parked = parked;
    car->property = property;
}

static int is_garage(uint32_t id)
{
    return id == 0xb614395bu || id == 0x87d55cdeu || id == 0xfb904456u;
}

static void scan_properties(uint32_t inventory, Guid collection)
{
    const uint32_t container = name_hash("slotid_garage_container");
    const uint32_t garage_slot = name_hash("slotid_garage");
    Item property, holder, garage, item;
    for (int p = 0; get_child(inventory, collection, p, &property); p++)
        for (int h = 0; get_child(inventory, property.guid, h, &holder); h++) {
            if (holder.slot != container) continue; /* the other kind is scenery */
            for (int g = 0; get_child(inventory, holder.guid, g, &garage); g++) {
                if (garage.slot != garage_slot || !is_garage(garage.id)) continue;
                for (int i = 0; get_child(inventory, garage.guid, i, &item); i++)
                    add_car(inventory, &item, 1, property.id);
            }
        }
}

/* Both collections: fixed IDs on some saves, else searched for from the top. */
static int find_collections(uint32_t inventory, Guid *storage, Guid *properties)
{
    Item item;
    if (get_item(inventory, STORAGE_CITY, &item) && get_item(inventory, PROPERTIES_CITY, &item)) {
        *storage = STORAGE_CITY;
        *properties = PROPERTIES_CITY;
        return 1;
    }
    Guid none = {{0}}, top, middle;
    return find_item(inventory, none, 0x48c58e62u, 0xa1212100u, &top)
        && find_item(inventory, top, 0x87c367a9u, 0x54952067u, &middle)
        && find_item(inventory, middle, 0x9d966c16u, 0x55a21112u, storage)
        && find_item(inventory, top, 0xbad2e902u, 0x7802a00fu, properties);
}

static const Car *seen_before(const Car *car)
{
    for (int i = 0; i < before_count; i++)
        if (before[i].item_a == car->item_a && before[i].item_b == car->item_b) return &before[i];
    return 0;
}

static void log_car(const Car *car)
{
    Line l = {{0}, 0};
    const char *name = "unnamed";
    for (size_t i = 0; i < COUNT(CAR_NAMES); i++)
        if (CAR_NAMES[i].id == car->id) name = CAR_NAMES[i].name;
    add(&l, "CAR ");
    add(&l, name);
    add(&l, " model=");
    add_hex(&l, car->id);
    add(&l, " item=");
    add_hex(&l, car->item_a);
    add(&l, ":");
    add_hex(&l, car->item_b);
    add(&l, " serial=");
    add_hex(&l, car->serial);
    add(&l, car->parked ? " where=garage" : " where=out");
    if (car->parked) {
        add(&l, " property=");
        add_hex(&l, car->property);
    }
    add(&l, " flags=");
    add_hex(&l, car->flags);
    /* PandaMart derives a car's serial from its item ID this way. */
    add(&l, car->serial == (car->item_b ^ SHOP_SERIAL) ? " pandamart=yes" : " pandamart=no");
    if (before_count) {
        const Car *old = seen_before(car);
        if (!old) add(&l, " NEW since last scan");
        else {
            if (old->parked != car->parked) add(&l, " MOVED");
            add(&l, old->serial == car->serial ? " same serial" : " SERIAL CHANGED");
        }
    }
    say(VISE_LOG_INFO, l.text);
}

static void stop(const char *why)
{
    say(VISE_LOG_ERROR, why);
    show("Garage list failed, see vise.log");
}

/* Returns 0, or why the inventory can't be read. */
static const char *open_inventory(uint32_t *inventory)
{
    vise_native_ctx_v1 c = {0}, inv = {0};
    if (!look_up(PLAYER_PED_ID, &c)) return "FAIL could not find the player";
    if (!c.returns[0] && !c.returns[1]) return "FAIL no player yet, load a save first";
    inv.arg_count = 2;
    inv.args[0] = c.returns[0];
    inv.args[1] = c.returns[1];
    if (!look_up(INVENTORY_OF_PED, &inv)) return "FAIL could not open the inventory";
    *inventory = (uint32_t)inv.returns[0];
    return 0;
}

/* Fills cars[] with everything the player owns. Returns 0, or why it can't. */
static const char *collect(uint32_t *inventory)
{
    failed = 0;
    too_many = 0;
    car_count = 0;
    const char *why = open_inventory(inventory);
    if (why) return why;

    Guid storage, properties, second, top, none = {{0}};
    if (!find_collections(*inventory, &storage, &properties))
        return "FAIL could not find where this save keeps cars";
    story_group = storage.w[2];
    Item item;
    for (int i = 0; get_child(*inventory, storage, i, &item); i++) add_car(*inventory, &item, 0, 0);
    scan_properties(*inventory, properties);
    /* Some garages sit in a second collection. Not every save has one. */
    if (find_item(*inventory, none, 0x48c58e62u, 0xa1212100u, &top)
        && find_item(*inventory, top, 0xf773fc77u, 0x7802a00fu, &second)
        && !same_guid(second, properties))
        scan_properties(*inventory, second);
    return failed ? "FAIL a lookup failed, so this list would be incomplete" : 0;
}

/* shown: put the count on the screen too. */
static void scan(int shown)
{
    uint32_t inventory;
    const char *why = collect(&inventory);
    if (why) { stop(why); return; }

    int parked = 0;
    for (int i = 0; i < car_count; i++) parked += cars[i].parked;
    Line l = {{0}, 0};
    add(&l, "SCAN ");
    add_number(&l, car_count);
    add(&l, " vehicles, ");
    add_number(&l, parked);
    add(&l, " in garages, ");
    add_number(&l, car_count - parked);
    add(&l, " out");
    if (too_many) add(&l, " (list was cut short)");
    say(VISE_LOG_INFO, l.text);
    for (int i = 0; i < car_count; i++) log_car(&cars[i]);
    if (shown) show(l.text);

    for (int i = 0; i < car_count; i++) before[i] = cars[i];
    before_count = car_count;
}

static void send_result(int ok, const char *text, int paid);

#include "keys.h"
#include "buy.h"
#include "world.h"
#include "upgrades.h"
#include "used.h"
#include "standard.h"
#include "look.h"
#include "wrecks.h"
#include "notes.h"
#include "lastcar.h"
#include "caricon.h"
#include "outlist.h"
#include "blips.h"
#include "places.h"
#include "meet.h"
#include "copies.h"
#include "remove.h"
#include "trade.h"
#include "extras.h"
#include "street.h"
#include "clothes.h"
#include "guns.h"
#include "rob.h"
#include "sight.h"
#include "hunt.h"
#include "ride.h"
#include "registered.h"
#include "dealers.h"
#include "store.h"

/* ---- VISE callbacks ---- */

static void VISE_CALL on_tick(void *user, double dt)
{
    (void)user;
    if (__atomic_exchange_n(&scan_wanted, 0, __ATOMIC_ACQ_REL)) scan(1);
    store_tick();
    deal_tick(dt);
    copies_tick(dt);
    notes_tick(dt);
    out_tick(dt);
    meet_tick(dt);
    leave_tick(dt);
    rob_tick(dt);
    going_tick(dt);
    blips_tick(dt);
    sounds_tick(dt);
    keys_tick(dt);
    standard_tick(dt);
    jobs_tick(dt);
    hunt_tick(dt);
    wear_tick(dt);
    wreck_tick(dt);
    ride_tick(dt);
    extras_tick(dt);
    registered_tick(dt);
    dealers_tick(dt);
    if (hud_time < HUD_SECONDS && step == IDLE) hud_time += dt;
}

/* May run on another thread, so it only leaves a note for on_tick. */
static void VISE_CALL on_key(void *user, uint32_t key, int32_t down, uint32_t mods)
{
    (void)user;
    if (!down || (mods & VISE_KEY_MOD_REPEAT)) return;
    if (key == KEY_SCAN) __atomic_store_n(&scan_wanted, 1, __ATOMIC_RELEASE);
}

static void VISE_CALL on_hud(void *user, const vise_draw_api_v1 *draw)
{
    (void)user;
    if (hud_time >= HUD_SECONDS) return;
    draw->draw_text(draw->ctx, 40, 200, view(hud_line), 1, 1, 1, 1, 1, VISE_TEXT_ALIGN_LEFT);
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1 *api, vise_plugin_info_v1 *info)
{
    /* Everything used here exists since VISE's plugin interface 1.4. */
    if (!api || api->abi_major != 1 || api->abi_minor < 4
        || api->size < offsetof(vise_host_api_v1, unregister_key) + sizeof(void *))
        return VISE_ERR_ABI_MISMATCH;
    host = api;
    info->size = sizeof *info;
    info->abi_major = 1;
    info->abi_minor = 4;
    info->name = view("Curbside");
    info->version = view("1.5.3");
    info->author = view("HoodRaticus");

    vise_target_image_info_v1 image = {0};
    image.size = sizeof image;
    if (host->target_image(host->ctx, &image) != VISE_OK || image.coff_timestamp != BUILD_STAMP) {
        say(VISE_LOG_ERROR, "FAIL this is not game build 1.0.2.1, so it will not run");
        return VISE_ERR_NOT_SUPPORTED;
    }
    image_base = image.base_address;
    vise_handle_t handle;
    vise_status_t status = host->register_tick(host->ctx, on_tick, 0, &handle);
    if (DETAIL && status == VISE_OK) status = host->register_key(host->ctx, on_key, 0, &handle);
    if (status == VISE_OK) status = host->subscribe_event(host->ctx, view(EVENT_ASK), on_ask, 0, &handle);
    if (status != VISE_OK) {
        say(VISE_LOG_ERROR, "FAIL could not start: no tick, keyboard or event access");
        return status;
    }
    host->register_hud(host->ctx, on_hud, 0, &handle); /* fine without it: the log has everything */
    say(VISE_LOG_INFO, "Ready. Curbside 1.5.3");
    return VISE_OK;
}
