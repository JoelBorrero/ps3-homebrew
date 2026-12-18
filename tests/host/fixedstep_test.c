/* Host test for engine/src/fixedstep.c, with simulated clocks only: 60 Hz gives exactly 600 steps in 10 simulated
 * seconds at several frame rates (even, uneven and jittered), the first call, a clock going backwards, the backlog
 * cap and the dropped count, the 10-second gap cap, fixedstep_alpha, and the refused values. Prints one line per
 * failure and a summary; exits 0 only when every check passes. */
#include <stdint.h>
#include <stdio.h>

#include "../../engine/src/fixedstep.c"

static int failures, checks;

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

/* Runs 10 s from start_us in frames of the given lengths (repeated), returns the steps. */
static uint64_t run_10s(uint64_t start_us, const uint64_t *frame_us, int n, uint32_t max_steps, uint64_t *dropped) {
  struct fixedstep f;
  fixedstep_init(&f, 60, max_steps);
  uint64_t now = start_us, steps = 0;
  steps += (uint64_t)fixedstep_advance(&f, now);
  for (int i = 0; now < start_us + 10000000u; i++) {
    uint64_t dt = frame_us[i % n];
    if (now + dt > start_us + 10000000u) dt = start_us + 10000000u - now;
    now += dt;
    const int s = fixedstep_advance(&f, now);
    if (s < 0 || (uint32_t)s > max_steps) return 0;
    steps += (uint64_t)s;
  }
  if (dropped != NULL) *dropped = f.dropped;
  return steps;
}

static void exact_rate(void) {
  static const uint64_t frame60[] = {16667, 16666, 16667};
  static const uint64_t frame30[] = {33333};
  static const uint64_t frame144[] = {6944};
  static const uint64_t frame25ms[] = {25000, 29000, 27000};
  static const uint64_t jitter[] = {16554, 16664, 16680, 3, 40000, 1, 0, 16700};
  static const uint64_t odd[] = {7, 13, 1000003};
  struct {
    const uint64_t *f;
    int n;
    const char *what;
  } runs[] = {{frame60, 3, "about 60 fps"},     {frame30, 1, "30 fps"},          {frame144, 1, "144 fps"},
              {frame25ms, 3, "25 to 29 ms frames"}, {jitter, 8, "jittered frames"}, {odd, 3, "odd frames"}};
  for (size_t i = 0; i < sizeof runs / sizeof runs[0]; i++) {
    uint64_t dropped = 99;
    const uint64_t steps = run_10s(1234567u, runs[i].f, runs[i].n, 100, &dropped);
    checks++;
    if (steps != 600 || dropped != 0) {
      failures++;
      printf("FAIL 10 s at 60 Hz with %s gave %llu steps, %llu dropped (want 600, 0)\n", runs[i].what,
             (unsigned long long)steps, (unsigned long long)dropped);
    }
  }
  /* A start time near the top of the 64-bit range does not matter either. */
  expect(run_10s(UINT64_MAX - 20000000u, frame60, 3, 5, NULL) == 600, "600 steps late in the clock's range");
}

static void rules(void) {
  struct fixedstep f;
  expect(fixedstep_init(&f, 0, 5) == -1 && fixedstep_init(&f, 1001, 5) == -1, "hz 0 and 1001 are refused");
  expect(fixedstep_init(&f, 60, 0) == -1 && fixedstep_init(&f, 60, 101) == -1, "max_steps 0 and 101 are refused");
  expect(fixedstep_init(NULL, 60, 5) == -1, "a NULL fixedstep is refused");
  expect(fixedstep_init(&f, 1, 1) == 0 && fixedstep_init(&f, 1000, 100) == 0, "hz 1 and 1000, max 1 and 100 are taken");

  fixedstep_init(&f, 60, 5);
  expect(fixedstep_advance(&f, 5000000u) == 0, "the first call returns 0");
  expect(fixedstep_advance(&f, 5000000u + 16666u) == 0, "16,666 us is not yet a 60 Hz step");
  expect(fixedstep_advance(&f, 5000000u + 16667u) == 1, "16,667 us is one 60 Hz step");
  expect(fixedstep_alpha(&f) == 0, "alpha right after a step is 0");
  expect(fixedstep_advance(&f, 5000000u + 16667u + 8333u) == 0 && fixedstep_alpha(&f) == 500,
         "half a step later alpha is 500 thousandths");

  /* Backwards: no time, and the new time is kept. */
  fixedstep_init(&f, 60, 5);
  fixedstep_advance(&f, 1000000u);
  expect(fixedstep_advance(&f, 500000u) == 0, "a clock going backwards counts as no time");
  expect(fixedstep_advance(&f, 500000u + 16667u) == 1, "time counts again from the earlier time");

  /* Backlog: 1 s due at once runs 5 and drops 55, keeping the fraction. */
  fixedstep_init(&f, 60, 5);
  fixedstep_advance(&f, 0);
  expect(fixedstep_advance(&f, 1000000u + 5000u) == 5 && f.dropped == 55, "1 s at once runs 5 and drops 55");
  expect(fixedstep_alpha(&f) == 300, "the fraction of a step is kept after dropping (5 ms is 300 thousandths)");
  expect(fixedstep_advance(&f, 1000000u + 5000u + 11667u) == 1 && f.dropped == 55, "the next step comes on time");

  /* A gap longer than 10 s counts as 10 s: 600 due, 100 run, 500 dropped. */
  fixedstep_init(&f, 60, 100);
  fixedstep_advance(&f, 0);
  expect(fixedstep_advance(&f, 3600000000ull) == 100 && f.dropped == 500, "an hour's gap counts as 10 s");
  expect(fixedstep_advance(&f, UINT64_MAX) == 100 && f.dropped == 1000, "a gap to the clock's end counts as 10 s");

  /* 1000 Hz with the largest gap does not overflow and keeps exact counts. */
  fixedstep_init(&f, 1000, 100);
  fixedstep_advance(&f, 0);
  expect(fixedstep_advance(&f, 10000000u) == 100 && f.dropped == 9900, "1000 Hz, 10 s: 100 run, 9,900 dropped");
  expect(fixedstep_advance(NULL, 1) == 0 && fixedstep_alpha(NULL) == 0, "NULL gives 0");
}

int main(void) {
  exact_rate();
  rules();
  printf("fixedstep_test: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
