/* Reads which upgrades a car of the player has (upgrades.h), from the car itself. That happens when the phone store is opened
 * with the car around, at a dealer, right before a sale, and once when the player gets out of it, for example after a visit to
 * the mod shop. No game calls apart from those. Included by plugin.c after trade.h. */
static void send_extras(const Extras *e); /* store.h */
static struct { int in; uint32_t a, b, id; Body car; double wait; } last_drive;

static int same_upgrades(const Upgrades *x, const Upgrades *y)
{
    int same = x->n == y->n && x->body == y->body;
    for (int i = 0; same && i < x->n; i++) same = has_row(y, x->rows[i]);
    return same;
}

/* Returns 0 if the car could not be read. */
static int read_upgrades(uint32_t id, const Body *car, Upgrades *out)
{
    static uint32_t parts[MOST_PARTS];
    static const Upgrades NONE;
    int before_us = failed;
    failed = 0;
    int n = car_list(PARTS_ON, car, parts), bad = failed || !n, known = standard_row(id) >= 0;
    failed = before_us;
    *out = NONE;
    if (bad) return 0;
    for (int i = 0; i < n; i++) {
        int row = has_part(parts, i, parts[i]) ? -1 : upgrade_row(parts[i]);
        if (row < 0 || from_factory(id, row)) continue;
        if (!known && UPGRADES[row].kind == BODYWORK) continue; /* then nobody knows which of it came with the car */
        add_upgrade(out, row);
    }
    return 1;
}

/* registered: it became the player's just now, so what it has is not their work. */
static void note_upgrades(uint32_t a, uint32_t b, uint32_t id, const Body *car, int registered)
{
    static const Upgrades NONE;
    Upgrades now;
    if (look_first(a, b)) return; /* the game's own choice of version is still on it */
    for (int i = 0; i < MOST_JOBS; i++) /* one they got back, which does not have its parts yet */
        if (jobs[i].state && jobs[i].state != DRESSED && jobs[i].a == a && jobs[i].b == b) return;
    if (!read_upgrades(id, car, &now)) return;
    const Extras *e = extras_of(a, b);
    Upgrades had = registered ? now : e ? e->had : NONE;
    if (e ? same_upgrades(&now, &e->now) && same_upgrades(&had, &e->had) : !now.n && !now.body) return;
    set_extras(a, b, &now, &had);
    send_extras(extras_of(a, b));
    Line l = {{0}, 0};
    const Price *price = price_of(id);
    add(&l, "UPGRADES on the ");
    add(&l, price ? price->name : "car");
    add(&l, registered ? " when it was registered: " : ": ");
    add_number(&l, now.n);
    add(&l, " parts and bodywork for ");
    add_money(&l, now.body);
    add(&l, ". They add ");
    add_money(&l, upgrades_worth(a, b, 0));
    add(&l, " at a dealer, ");
    add_money(&l, upgrades_worth(a, b, 1));
    add(&l, " from a buyer");
    say(VISE_LOG_INFO, l.text);
}

/* wrecks.h knows what the player drives. Once they are out, the car is read one time. */
static void extras_tick(double dt)
{
    if (ride.ours && in_vehicle) {
        last_drive.in = 1;
        last_drive.a = ride.a;
        last_drive.b = ride.b;
        last_drive.id = ride.price->id;
        last_drive.car = ride.car;
        last_drive.wait = 0;
        return;
    }
    if (!last_drive.in || in_vehicle) return;
    last_drive.wait += dt;
    if (last_drive.wait < 1 || step != IDLE) return;
    last_drive.in = 0;
    if (entity_of(last_drive.car.handle) == last_drive.car.entity) note_upgrades(last_drive.a, last_drive.b, last_drive.id, &last_drive.car, 0);
}
