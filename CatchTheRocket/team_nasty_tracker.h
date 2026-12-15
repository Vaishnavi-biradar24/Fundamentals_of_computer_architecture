// ===== TEAM NASTY TRACKER FOR LEVEL 5 =====
// Do not modify this tracker during the test.

static uint32_t trackerSeed = 987654321u;

static uint32_t trackerRand() {
  trackerSeed = trackerSeed * 1664525u + 1013904223u;
  return trackerSeed;
}

float nextAltitude() {
  const int64_t H0 = 1200000;   // 12000 m
  const int64_t V0 =  12000;    // 120 m/s
  const int64_t G  =    3000;   // 30 m/s^2
  const int64_t TD =    8000;   // deploy at 8 seconds
  const int64_t VD =  -11000;   // -110 m/s after parachute

  static int64_t t = 0;
  static int quiet = 0;

  int64_t tc = (t < TD) ? t : TD;

  int64_t h =
      H0
      + V0 * tc / 1000
      - G * tc * tc / 2000000;

  if (t > TD) {
    h += VD * (t - TD) / 1000;
  }

  uint32_t r = trackerRand();

  if (quiet > 0)
    quiet--;

  if (TRACKER_GLITCHES &&
      t >= 1000 &&
      quiet == 0 &&
      (r >> 24) < 2) {

    quiet = 10;

    int64_t off = 5000 + (int64_t)((r >> 4) % 25001);

    h += ((r >> 3) & 1) ? off : -off;

    if (h < 0)
      h += 2 * off;

  } else {

    h += (int64_t)((r >> 8) % 401) - 200;
  }

  t++;

  return (float)h / 100.0f;
}