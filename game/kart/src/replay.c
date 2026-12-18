/* Replays and the race hash; see ../include/kart/replay.h. Portable C11, integers only.
 * Byte order: each hashed value is written as 4 bytes, least significant first, by shifts of a uint32_t, so the hash
 * does not depend on the machine's byte order. */
#include "../include/kart/replay.h"

void replay_start(struct replay *p, const struct replay_event *events, int32_t count) {
  p->events = events;
  p->count = count;
  p->next = 0;
  for (int i = 0; i < RACE_MAX_KARTS; i++) {
    p->inputs[i].throttle = 0;
    p->inputs[i].brake = 0;
    p->inputs[i].steer = 0;
  }
}

const struct kart_input *replay_inputs(struct replay *p, int32_t tick) {
  while (p->next < p->count && p->events[p->next].tick <= tick) {
    const struct replay_event *e = &p->events[p->next++];
    if (e->player < 0 || e->player >= RACE_MAX_KARTS) continue;
    p->inputs[e->player].throttle = e->throttle;
    p->inputs[e->player].brake = e->brake;
    p->inputs[e->player].steer = e->steer;
  }
  return p->inputs;
}

#define FNV_PRIME 0x100000001b3ull

static uint64_t put32(uint64_t h, uint32_t v) {
  for (int i = 0; i < 4; i++) {
    h ^= (v >> (8 * i)) & 0xffu;
    h *= FNV_PRIME;
  }
  return h;
}

static uint64_t put_i32(uint64_t h, int32_t v) {
  return put32(h, (uint32_t)v); /* modulo 2^32: the two's complement bits on every machine */
}

uint64_t race_hash(const struct race *r) {
  uint64_t h = RACE_HASH_START;
  h = put_i32(h, r->karts_count);
  h = put_i32(h, r->state);
  h = put_i32(h, r->tick);
  h = put_i32(h, r->countdown);
  h = put_i32(h, r->timer);
  h = put_i32(h, r->first_finish);
  h = put_i32(h, r->finishers);
  h = put32(h, r->contacts);
  h = put32(h, r->events);
  for (int i = 0; i < r->karts_count; i++) {
    const struct kart *k = &r->karts[i];
    h = put_i32(h, k->x);
    h = put_i32(h, k->z);
    h = put_i32(h, k->speed);
    h = put_i32(h, k->heading);
    h = put_i32(h, k->on_track);
    h = put_i32(h, k->seg);
    h = put_i32(h, k->dist);
    h = put_i32(h, k->quarter);
    h = put_i32(h, k->checkpoint);
    h = put_i32(h, k->lap);
    h = put_i32(h, k->progress);
    h = put_i32(h, k->finished);
    h = put_i32(h, k->finish_time);
    h = put_i32(h, k->place);
  }
  return h;
}
