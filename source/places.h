/* Back alleys and parking lots, from the game's own road map. Only read, never written.
 *
 * HoodRaticus, 30 December 2026: shady people meet in back alleys and parking lots, honest ones rather in the street, and a
 * stolen car should not stand in traffic. No list of places: any alley or lot around the player will do.
 *
 * The road map knows the kind of every road point. Checked in the game that day, in one lot and one alley of HoodRaticus's
 * choice (src/recorder/copy_roads.py, try_places.py): alleys are kind 6, the lanes of a parking lot kind 10, streets
 * 0 to 2. Kind 10 is also driveways and private roads. A lot has many such points close together and side by side.
 * Points that are switched off (closed gates) are left out.
 *
 * A lot with other floors above or below is a parking garage. HoodRaticus likes meeting there, on any floor, but not on a
 * ramp. A stolen car does not stand in one: there, places with another floor close by are still left out.
 *
 * A dead-end street with condominiums is kind 10 as well (HoodRaticus, the same day): it has a name and 25 mph, a lot neither.
 *
 * Looked through once, when a meeting is set or a stolen car is found, a few squares of the map around the player.
 * Included by plugin.c before meet.h.
 */
#define ROAD_MAP     0xa9e88c0u /* pointer to it */
#define ROAD_SQUARES 0xc30      /* in it: a pointer for each square, 60 to a row */
#define SQUARE       512.0f     /* meters */
#define WEST         -15360.0f
#define SOUTH        -20480.0f
#define ROW          60
#define ROWS         80
#define MOST_POINTS  4096       /* in a square. The fullest had 1777 */
#define MOST_ROADS    24576
#define WALKING_PACE 0x4500     /* 5 m/s. Lots and alleys have 10 mph, 4.5 */
#define CITY_SPEED   0x4C80     /* 18 m/s: 40 mph and less */
#define FROM_HIGHWAY 40         /* meters: a ramp, or a street right beside one */
#define ALLEY_DEEP 35           /* meters from the street, if there is such an alley (HoodRaticus: ideal, not a must) */
#define ALLEY_LEAST 20
#define LOT_LEAST 15
#define GARAGE_DEEP 30        /* on the street's level. At 15 a buyer stood on the sidewalk at the entrance (HoodRaticus) */
#define PLACE_TRIES  300

enum { STREET, LOT, ALLEY, GARAGE }; /* a garage is found by looking for a lot */

typedef struct {
    float at[3];
    uint8_t other[0x20 - 12];
    uint32_t street; /* its name, 0: none */
    uint16_t speed;  /* meters per second, a 16-bit float: those can be compared as numbers */
    uint8_t link[0x2b - 0x26], kind, links, busy, off, more[0x34 - 0x2f];
} RoadPoint;
_Static_assert(sizeof(RoadPoint) == 0x34 && __builtin_offsetof(RoadPoint, kind) == 0x2b, "road point");

static RoadPoint square[MOST_POINTS];
static struct { float at[3]; uint16_t kind; uint8_t type, quiet; } points[MOST_ROADS]; /* type: the game's. quiet: named, 40 mph at most */
static int points_n;
static int in_garage; /* good_place: what it looked at last has floors */

static const char *place_name(int kind) { return kind == GARAGE ? "garage" : kind == ALLEY ? "alley" : kind == LOT ? "lot" : "street"; }

static float flat2(const float a[3], const float b[3]) { return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]); }

static void read_square(uint64_t map, int column, int row, const float me[4], float far)
{
    uint64_t at = 0;
    struct { uint64_t points; uint16_t n; } head = {0, 0};
    if (column < 0 || row < 0 || column >= ROW || row >= ROWS) return;
    if (!safe_read(map + ROAD_SQUARES + 8ull * (uint64_t)(row * ROW + column), &at, 8) || !at || !safe_read(at, &head, 10)) return;
    if (!head.n || head.n > MOST_POINTS || !safe_read(head.points, square, head.n * sizeof *square)) return;
    float x = WEST + SQUARE * (float)column, y = SOUTH + SQUARE * (float)row;
    for (int i = 0; i < head.n && points_n < MOST_ROADS; i++) {
        const RoadPoint *p = &square[i];
        int kind = p->kind == 6 ? ALLEY : p->kind == 10 ? LOT : p->kind <= 2 ? STREET : -1;
        if (kind < 0 || p->off) continue;
        if (kind != STREET && p->speed > WALKING_PACE) kind = STREET;
        if (kind == LOT && p->street) kind = STREET;
        /* not in its square: this is not the road map we know */
        if (!(p->at[0] >= x - 2 && p->at[0] <= x + SQUARE + 2 && p->at[1] >= y - 2 && p->at[1] <= y + SQUARE + 2)) continue;
        if (!(p->at[2] > -500 && p->at[2] < 3000) || flat2(p->at, me) > far * far) continue;
        for (int k = 0; k < 3; k++) points[points_n].at[k] = p->at[k];
        points[points_n].type = p->kind;
        points[points_n].quiet = p->kind == 2 && p->street && p->speed <= CITY_SPEED;
        points[points_n++].kind = (uint16_t)kind;
    }
}

/* Everything within `far` meters. 0: there is no road map to read. */
static int read_roads(const float me[4], float far)
{
    uint64_t map = 0;
    points_n = 0;
    if (!(me[0] > WEST && me[0] < WEST + SQUARE * ROW && me[1] > SOUTH && me[1] < SOUTH + SQUARE * ROWS)) return 0;
    if (!safe_read(image_base + ROAD_MAP, &map, 8) || !map) return 0;
    int left = (int)((me[0] - far - WEST) / SQUARE), right = (int)((me[0] + far - WEST) / SQUARE);
    int low = (int)((me[1] - far - SOUTH) / SQUARE), high = (int)((me[1] + far - SOUTH) / SQUARE);
    for (int row = low; row <= high; row++)
        for (int column = left; column <= right; column++) read_square(map, column, row, me, far);
    return points_n;
}

/* Is this point of that kind in a real alley, or in a real lot, `street` meters from any street?
 * around: points like it close by, on all floors. garages: those will do too. */
static int good_place(int i, float street, int garages, int *around)
{
    const float *p = points[i].at;
    int kind = (int)points[i].kind, n = 0, floors = 0, over = 0, ramp = 0, uneven = 0, entrance = 0;
    float x = 0, y = 0, xx = 0, yy = 0, xy = 0;
    for (int k = 0; k < points_n; k++) {
        float d = flat2(points[k].at, p), up = points[k].at[2] - p[2], a = points[k].at[0] - p[0], b = points[k].at[1] - p[1];
        if (d >= 1600) continue;
        if (points[k].kind == STREET && d < street * street) return 0;
        if (points[k].kind == STREET && d < GARAGE_DEEP * GARAGE_DEEP && up < 2.5f && up > -2.5f) entrance = 1;
        if ((int)points[k].kind != kind) continue;
        int other = up > 2.5f || up < -2.5f;
        floors += other;
        uneven += up > 1.2f || up < -1.2f; /* halfway up a ramp no floor is a whole floor away */
        over |= other && d < 144;
        ramp |= !other && d < 100 && (up > 0.5f || up < -0.5f);
        if (up > 4 || up < -4) continue;
        n++;
        x += a; y += b; xx += a * a; yy += b * b; xy += a * b;
    }
    in_garage = kind == LOT && garages && floors >= 8;
    if (kind == LOT && uneven >= 8 && ramp) return 0;
    if (in_garage ? entrance : over) return 0;
    *around = in_garage && floors > n ? floors : n;
    if (kind == ALLEY) return n >= 4;
    if (n < 15) return 0;
    float m = (float)n;
    xx = xx / m - x * x / (m * m);
    yy = yy / m - y * y / (m * m);
    xy = xy / m - x * y / (m * m);
    return xx * yy - xy * xy >= 40 * (xx + yy); /* wide both ways, not a long private road */
}

/* What road is this? From the game's road map, whose kind 0 is an interstate, 1 a highway or a ramp, 2 any other street
 * (checked with the copies in recordings: 31 December 2026, a buyer waited on a highway the game's flags did not name).
 * 3: a quiet street. 2: some other road, or not known. 1: a street close to a highway, or a ramp. 0: a highway. */
static int street_kind(const float at[4])
{
    int best = -1, close = 0;
    float least = 100;
    if (!read_roads(at, FROM_HIGHWAY)) return 2;
    for (int i = 0; i < points_n; i++) {
        float up = points[i].at[2] - at[2], d = flat2(points[i].at, at) + 4 * up * up;
        close |= points[i].type <= 1;
        if (d < least) { least = d; best = i; }
    }
    if (best < 0) return close ? 1 : 2;
    return points[best].type <= 1 ? 0 : close ? 1 : points[best].quiet ? 3 : 2;
}

static double meet_clock; /* meet.h */
static int road_near(const float want[4], int careful, float out[4], float *heading); /* meet.h */

static float heading_to(const float at[4], const float to[4]); /* meet.h */

/* Which way the lane goes: to the closest other point like it. */
static float lane_heading(int i)
{
    int best = -1;
    float least = 1600;
    for (int k = 0; k < points_n; k++) {
        float d = flat2(points[k].at, points[i].at);
        if (points[k].kind != points[i].kind || d < 1 || d >= least) continue;
        least = d;
        best = k;
    }
    return best < 0 ? 0 : heading_to(points[i].at, points[best].at);
}

static void place_line(int kind, int choices, int tries, int away, const char *how)
{
    Line l = {{0}, 0};
    add(&l, "PLACE wanted: ");
    add(&l, place_name(kind));
    add(&l, ", road points read ");
    add_number(&l, points_n);
    add(&l, ", of that kind ");
    add_number(&l, choices);
    add(&l, ", tries ");
    add_number(&l, tries);
    add(&l, away ? ", meters away " : ", none found");
    if (away) add_number(&l, away);
    add(&l, how);
    say(VISE_LOG_INFO, l.text);
}

/* Any such place between `near` and `far` meters away, big lots no likelier than small ones. The meters, or 0. */
/* Within 100 m of one of the places in the list? */
static int near_any(const float (*list)[4], int n, const float at[4])
{
    for (int i = 0; i < n; i++)
        if (meters_between(list[i], at) < 100) return 1;
    return 0;
}

/* old: the places not to go to again. */
static int find_place(int kind, const float me[4], const float (*old)[4], int olds, int near, int far, int garages, int question, float out[4], float *heading)
{
    static uint32_t turn;
    int choices = 0, around = 0, k = 0, last = kind == ALLEY ? 2 * PLACE_TRIES : PLACE_TRIES;
    if (!read_roads(me, (float)far + 40)) { place_line(kind, 0, 0, 0, ", no road map"); return 0; }
    for (int i = 0; i < points_n; i++) choices += (int)points[i].kind == kind;
    for (; choices && k < last && !failed; k++) {
        int pick = roll((int)(meet_clock * 100) + (int)(me[0] * 10) + (int)(me[1] * 10) * 7, (int)++turn, question, choices), i = 0;
        for (;; i++) if ((int)points[i].kind == kind && !pick--) break;
        float at[4] = {points[i].at[0], points[i].at[1], points[i].at[2], 0};
        int away = meters_between(me, at);
        if (away < near || away > far || near_any(old, olds, at)) continue;
        if (!good_place(i, kind != ALLEY ? LOT_LEAST : k < PLACE_TRIES ? ALLEY_DEEP : ALLEY_LEAST, garages, &around)) continue;
        if (roll(k, (int)turn, question + 1, around) >= (kind == ALLEY ? 4 : 15)) continue;
        /* the game says which way the lane goes. If it names another road instead, the map does */
        int same = road_near(at, 0, out, heading) && flat2(out, at) <= 9 && out[2] - at[2] < 1 && at[2] - out[2] < 1; /* not another floor */
        failed = 0;
        if (!same) {
            for (int n = 0; n < 4; n++) out[n] = at[n];
            *heading = lane_heading(i);
        }
        place_line(kind == LOT && in_garage ? GARAGE : kind, choices, k + 1, away, same ? ", the game knows it" : ", from the map only");
        return away;
    }
    place_line(kind, choices, k, 0, "");
    return 0;
}
