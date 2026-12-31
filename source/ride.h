/* Is the player in the car the buyer wants?
 *
 * With two cars alike it is easy to bring the wrong one. wrecks.h already looks once a second at what the player
 * drives, and at which car of theirs it is. This compares that with the car of the meeting, by the car's own item, not
 * its model, and tells the script when it changes. No game calls of its own. Included by plugin.c after wrecks.h and meet.h.
 */
enum { ON_FOOT, RIGHT_CAR, WRONG_CAR };
static struct { double wait; int seen, told; uint32_t a, b; } rides = {0, -1, -1, 0, 0};

static void send_ride(int state, const char *name);

static void ride_tick(double dt)
{
    rides.wait += dt;
    if (rides.wait < 1) return;
    rides.wait = 0;
    if (!meet.on) { rides.told = rides.seen = -1; return; }
    if (step != IDLE || wear.busy) return;
    if (rides.a != meet.a || rides.b != meet.b) { rides.told = rides.seen = -1; rides.a = meet.a; rides.b = meet.b; }
    int now = !in_vehicle ? ON_FOOT : ride.ours && ride.a == meet.a && ride.b == meet.b ? RIGHT_CAR : WRONG_CAR;
    int twice = now == rides.seen;
    rides.seen = now;
    if (!twice || now == rides.told) return;
    rides.told = now;
    send_ride(now, now == WRONG_CAR && ride.ours ? ride.price->name : "");
}
