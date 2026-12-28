/* Host test for the rivals' three levels on the second track: tests/host/kart_levels_test.c again. Easy rivals pass
 * each other about once a race here, so some seeds may give no pass: the test asks for one on each level in all races
 * together. The fastest time allowed is the first track's 57 s, longer as the lap is longer. Half as many races with a
 * casual player, so 90 in all, for the lane's 10 seconds. "Every rival finished" is closest here: a casual player who wins starts the 60 s,
 * and today's slowest rival has 0.6 s to spare. */
#define KART_TEST_TRACK TRACK_COPPER_QUARRY
#define CASUAL_SEEDS 6
#define MIN_PASSES 1
#define PASSES_TEXT "rivals pass each other on each level"
#define FASTEST (track.length / KART_ONE * 57 * KART_TICK_HZ / 627) /* 627 units: the first track's lap */
#define FASTEST_TEXT "no rival is faster than 57 s, as much longer as the lap is"
#include "kart_levels_test.c"
