/* Who drives which kart; see ../include/kart/lineup.h. Portable C11, integers only.
 * Byte order: plain integers in the machine's own order. */
#include "../include/kart/lineup.h"

void lineup_begin(struct lineup *l, const int connected[LINEUP_PADS]) {
  int n = 0;
  for (int i = 0; i < RACE_MAX_KARTS; i++) l->pad[i] = 0;
  for (int i = 0; i < LINEUP_PADS && n < RACE_MAX_KARTS; i++)
    if (connected[i]) l->pad[n++] = i;
  l->players = n > 0 ? n : 1;
}

/* The players' pads, then every other connected pad. Returns 1 when that changed anything. */
static int join_pads(struct lineup *l, const int connected[LINEUP_PADS]) {
  const int before = l->players, first = l->pad[0];
  /* With no pad at the start, player 1 was given pad 0 as a stand-in: the first pads to connect replace it. */
  int n = before == 1 && !connected[first] ? 0 : before;
  for (int i = 0; i < LINEUP_PADS && n < RACE_MAX_KARTS; i++) {
    int known = !connected[i];
    for (int p = 0; p < n; p++)
      if (l->pad[p] == i) known = 1;
    if (!known) l->pad[n++] = i;
  }
  if (n > before) l->players = n;
  return n > before || l->pad[0] != first;
}

int lineup_join_select(struct lineup *l, const int connected[LINEUP_PADS]) {
  const int before = l->players;
  if (!join_pads(l, connected)) return -1;
  for (int p = before; p < l->players; p++) l->choice[p] = 0;
  return before;
}

/* 1 when one of the first count karts, other than kart self, has driver d. */
static int has_driver(const struct lineup *l, int count, int self, int d) {
  for (int i = 0; i < count; i++)
    if (i != self && l->driver[i] == d) return 1;
  return 0;
}

void lineup_start(struct lineup *l, int drivers) {
  for (int p = 0; p < l->players; p++) l->driver[p] = l->choice[p];
  for (int i = l->players; i < RACE_MAX_KARTS; i++) {
    int d = 0;
    while (d < drivers && has_driver(l, i, i, d)) d++;
    l->driver[i] = d < drivers ? d : i % drivers;
  }
}

int lineup_join_race(struct lineup *l, const int connected[LINEUP_PADS]) {
  const int before = l->players;
  if (!join_pads(l, connected)) return -1;
  for (int p = before; p < l->players; p++) {
    if (has_driver(l, RACE_MAX_KARTS, p, l->choice[p])) l->choice[p] = l->driver[p];
    else l->driver[p] = l->choice[p];
  }
  return before;
}

int lineup_all_finished(const struct race *r, int players) {
  for (int p = 0; p < players; p++)
    if (!r->karts[p].finished) return 0;
  return 1;
}

int lineup_seconds_left(const struct race *r) {
  if (r->state != RACE_RACING || r->first_finish < 0) return 0;
  return (r->first_finish + RACE_OVER_AFTER_TICKS - r->timer + KART_TICK_HZ - 1) / KART_TICK_HZ;
}

int lineup_next_track(int track, int tracks, int players, const int ready[RACE_MAX_KARTS],
                      const int pressed[RACE_MAX_KARTS]) {
  for (int p = 0; p < players; p++)
    if (pressed[p] && !ready[p]) track = (track + 1) % tracks;
  return track;
}

int lineup_next_level(int level, int levels, int players, const int ready[RACE_MAX_KARTS], const int step[RACE_MAX_KARTS]) {
  if (players >= RACE_MAX_KARTS) return level;
  for (int p = 0; p < players; p++) {
    const int next = level + step[p];
    if (!ready[p] && next >= 0 && next < levels) level = next;
  }
  return level;
}

int lineup_stick(int x, int y, int edge) {
  const int across = x < 0 ? -x : x, along = y < 0 ? -y : y;
  if (across >= along) return across <= edge ? LINEUP_CENTRE : x < 0 ? LINEUP_LEFT : LINEUP_RIGHT;
  return along <= edge ? LINEUP_CENTRE : y < 0 ? LINEUP_UP : LINEUP_DOWN;
}

int lineup_stick_press(int *last, int x, int y, int edge) {
  const int dir = lineup_stick(x, y, edge);
  const int press = *last == LINEUP_CENTRE ? dir : LINEUP_CENTRE;
  *last = dir;
  return press;
}
