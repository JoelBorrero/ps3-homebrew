/* Host test for ticket 037's SDL2 wrappers (translator/runtime/sdl.c): subsystem counts, time, the event queue, both
 * waits, joysticks and controllers. No SDL is involved. As in sdl_wrappers_test.c, the wrappers run inside a hand-made
 * guest program started through rt_start. The pads and the quit request come from this file's hooks; the clock is the
 * runtime's virtual one, which some checks set. Every expected value was worked out by hand from the rules in
 * docs/translator.md, "SDL2 events, controllers and timers (037)"; the comments give the working. The calls that must
 * stop (exit 3) run in a child process, and what they write to stderr is checked too.
 * tests/big-endian/sdl_input_test.c runs the same file on a big-endian CPU. Prints what it checks; exits 0 only when
 * every check passes.
 *
 * Events are compared as text, one word each, oldest first: A<which> controller added; +<which>.<button> and
 * -<which>.<button> a joystick button; a<which>.<axis>=<value> a joystick axis; the same after a C for a controller;
 * Q quit; U<code> a user event. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define EV (MAIN_ADDR + 0x200)   /* the SDL_Event the polls write */
#define MINE (MAIN_ADDR + 0x280) /* the one the program pushes */
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */
#define MS UINT64_C(1000000)     /* ns */

#define TIMER 0x1u
#define AUDIO 0x10u
#define VIDEO 0x20u
#define JOYSTICK 0x200u
#define HAPTIC 0x1000u
#define CONTROLLER 0x2000u
#define EVENTS 0x4000u
#define SENSOR 0x8000u
#define NOPARACHUTE 0x100000u
#define EVERYTHING 0xf231u /* the eight above */

#define QUIT 0x100u
#define JAXIS 0x600u
#define JDOWN 0x603u
#define JUP 0x604u
#define JBATTERY 0x607u
#define CAXIS 0x650u
#define CDOWN 0x651u
#define CUP 0x652u
#define ADDED 0x653u
#define SENTINEL 0x7f00u
#define USER 0x8000u

#define ALL_ADDED "A0 A1 A2 A3 A4 A5 A6 A7"

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* ---- The hooks */

static rt_sdl_pad pads[8];
static int plugged[8], pad_reads;
static int running, pumps; /* pumps with VIDEO running: calls of the running hook */
static int press_at;       /* the pump at which pad 0's A goes down, or 0 */
static int jump_at;        /* the pump at which the clock jumps 10 ms, or 0; every later one asks the program to quit */

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  pad_reads++;
  *pad = pads[index]; /* an unplugged pad's values must not count */
  return plugged[index];
}

int rt_nx_host_running(void)
{
  if (++pumps == press_at)
    pads[0].buttons = 1;
  if (pumps == jump_at)
    sdl_clock += 10 * MS;
  return running && !(jump_at && pumps > jump_at);
}

uint64_t rt_nx_host_buttons(void)
{
  return 0;
}

void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
}

/* ---- Short names for the calls. ints and Uint32s go with garbage above their type's bits. */

typedef void wrapper(guest_cpu *, uint64_t);

static uint64_t call(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  fn(cpu, MAIN_ADDR);
  return cpu->x[0];
}

static uint64_t arg(int64_t v)
{
  return GARBAGE | (uint32_t)v;
}

static int32_t result(uint64_t x)
{
  return (int32_t)(uint32_t)x;
}

static void init(guest_cpu *cpu, uint32_t flags) { call(cpu, rt_sdl_SDL_Init, GARBAGE | flags, 0); }
static void quit_sub(guest_cpu *cpu, uint32_t flags) { call(cpu, rt_sdl_SDL_QuitSubSystem, GARBAGE | flags, 0); }
static void quit(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_Quit, 0, 0); }
static uint32_t was(guest_cpu *cpu, uint32_t flags)
{
  return (uint32_t)call(cpu, rt_sdl_SDL_WasInit, GARBAGE | flags, 0);
}
static uint64_t jopen(guest_cpu *cpu, int i) { return call(cpu, rt_sdl_SDL_JoystickOpen, arg(i), 0); }
static void jclose(guest_cpu *cpu, uint64_t j) { call(cpu, rt_sdl_SDL_JoystickClose, j, 0); }
static uint64_t copen(guest_cpu *cpu, int i) { return call(cpu, rt_sdl_SDL_GameControllerOpen, arg(i), 0); }
static void cclose(guest_cpu *cpu, uint64_t c) { call(cpu, rt_sdl_SDL_GameControllerClose, c, 0); }
static int jbutton(guest_cpu *cpu, uint64_t j, int b)
{
  return result(call(cpu, rt_sdl_SDL_JoystickGetButton, j, arg(b)));
}
static int jaxis(guest_cpu *cpu, uint64_t j, int a)
{
  return result(call(cpu, rt_sdl_SDL_JoystickGetAxis, j, arg(a)));
}
static int cbutton(guest_cpu *cpu, uint64_t c, int b)
{
  return result(call(cpu, rt_sdl_SDL_GameControllerGetButton, c, arg(b)));
}
static int caxis(guest_cpu *cpu, uint64_t c, int a)
{
  return result(call(cpu, rt_sdl_SDL_GameControllerGetAxis, c, arg(a)));
}
static int state(guest_cpu *cpu, uint32_t type, int s)
{
  return result(call(cpu, rt_sdl_SDL_EventState, GARBAGE | type, arg(s)));
}
static int poll(guest_cpu *cpu, uint64_t event) { return result(call(cpu, rt_sdl_SDL_PollEvent, event, 0)); }
static int wait_for(guest_cpu *cpu, uint64_t event, int ms)
{
  return result(call(cpu, rt_sdl_SDL_WaitEventTimeout, event, arg(ms)));
}

static uint32_t type_at(uint64_t event)
{
  return (uint32_t)g_ld32(event, 0);
}

/* Pushes a user event with a code. */
static int push(guest_cpu *cpu, int code)
{
  memset(rt_ptr(MINE, 56), 0, 56);
  g_st32(MINE, USER, 0);
  g_st32(MINE + 12, (uint32_t)code, 0);
  return result(call(cpu, rt_sdl_SDL_PushEvent, MINE, 0));
}

/* Whether the event at EV is the user event with a code. */
static int user(int code)
{
  return type_at(EV) == USER && (uint32_t)g_ld32(EV + 12, 0) == (uint32_t)code;
}

/* Polls until 0 and compares what came with the words in want. */
static int drain(guest_cpu *cpu, const char *want)
{
  static char got[4096];
  size_t n = 0;
  got[0] = 0;
  while (poll(cpu, EV) && n < sizeof got - 64) {
    const unsigned char *e = rt_ptr(EV, 56);
    const uint32_t type = type_at(EV);
    const unsigned which = (unsigned)g_ld32(EV + 8, 0);
    const int value = (int16_t)(uint16_t)(e[16] | e[17] << 8);
    char *to = got + n;
    const size_t room = sizeof got - n;
    const char *sp = n ? " " : "", *c = type >= CAXIS && type <= CUP ? "C" : "";
    if (type == ADDED)
      n += (size_t)snprintf(to, room, "%sA%u", sp, which);
    else if (type == QUIT)
      n += (size_t)snprintf(to, room, "%sQ", sp);
    else if (type == USER)
      n += (size_t)snprintf(to, room, "%sU%d", sp, (int)(uint32_t)g_ld32(EV + 12, 0));
    else if (type == JAXIS || type == CAXIS)
      n += (size_t)snprintf(to, room, "%s%sa%u.%u=%d", sp, c, which, (unsigned)e[12], value);
    else if (type == JDOWN || type == JUP || type == CDOWN || type == CUP)
      n += (size_t)snprintf(to, room, "%s%s%c%u.%u", sp, c, e[13] ? '+' : '-', which, (unsigned)e[12]);
    else
      n += (size_t)snprintf(to, room, "%s?%x", sp, (unsigned)type);
  }
  if (!strcmp(got, want))
    return 1;
  printf("     got [%s], not [%s]\n", got, want);
  return 0;
}

/* Everything as at the start: SDL quit, 8 plugged pads at rest whose last values are at rest, the clock at 0. */
static void fresh(guest_cpu *cpu)
{
  quit(cpu);
  memset(pads, 0, sizeof pads);
  memset(sdl_pads, 0, sizeof sdl_pads);
  for (int i = 0; i < 8; i++)
    plugged[i] = 1;
  running = 1;
  pumps = pad_reads = press_at = jump_at = 0;
  sdl_clock = 0;
}

/* Runs a call in a child process; whether it exits with status 3 (the runtime's stop) after writing text to stderr. */
static int stops(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1, const char *text)
{
  int fds[2];
  char said[512];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    call(cpu, fn, a0, a1);
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  int status = 0;
  if (pid < 0 || waitpid(pid, &status, 0) != pid)
    return 0;
  if (WIFEXITED(status) && WEXITSTATUS(status) == 3 && strstr(said, text))
    return 1;
  printf("     status 0x%x, stderr: %s\n", (unsigned)status, said);
  return 0;
}

/* ---- Subsystems */

static void subsystems(guest_cpu *cpu)
{
  fresh(cpu);
  expect(was(cpu, 0) == 0 && result(call(cpu, rt_sdl_SDL_NumJoysticks, 0, 0)) == 8,
         "before any init: SDL_WasInit(0) is 0 and SDL_NumJoysticks 8");
  init(cpu, TIMER | NOPARACHUTE);
  expect(result(cpu->x[0]) == 0 && was(cpu, 0) == TIMER, "TIMER and NOPARACHUTE: 0, and only TIMER runs");
  quit_sub(cpu, TIMER);
  expect(was(cpu, 0) == 0, "TIMER ends");

  /* EVENTS: one count implied, and one each of VIDEO's and JOYSTICK's own: 3. */
  init(cpu, VIDEO | CONTROLLER);
  expect(was(cpu, 0) == (VIDEO | JOYSTICK | CONTROLLER | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 3,
         "VIDEO | GAMECONTROLLER: JOYSTICK and EVENTS run too, EVENTS with a count of 3");
  expect(was(cpu, VIDEO | AUDIO | TIMER) == VIDEO && was(cpu, SENSOR) == 0, "SDL_WasInit gives only the flags asked");
  expect(drain(cpu, ALL_ADDED), "starting GAMECONTROLLER queues 8 added events, which 0 to 7");
  quit_sub(cpu, CONTROLLER);
  push(cpu, 5);
  expect(was(cpu, 0) == (VIDEO | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 1 && drain(cpu, "U5"),
         "then quitting GAMECONTROLLER: VIDEO keeps EVENTS (count 1) and polling works");
  quit_sub(cpu, VIDEO);
  expect(was(cpu, 0) == 0, "then quitting VIDEO: nothing runs");

  init(cpu, JOYSTICK);
  init(cpu, JOYSTICK);
  expect(sdl_counts[SDL_SUB_JOYSTICK] == 2 && sdl_counts[SDL_SUB_EVENTS] == 3, "JOYSTICK twice: counts 2 and 3");
  quit_sub(cpu, JOYSTICK);
  expect(was(cpu, 0) == (JOYSTICK | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 2, "one quit: both still run");
  quit_sub(cpu, JOYSTICK);
  expect(was(cpu, 0) == 0, "two quits: both ended");

  /* VIDEO: EVENTS 2. Quitting JOYSTICK, which does not run, still takes the implied count off EVENTS. */
  init(cpu, VIDEO);
  quit_sub(cpu, JOYSTICK);
  expect(sdl_counts[SDL_SUB_JOYSTICK] == 0 && sdl_counts[SDL_SUB_EVENTS] == 1,
         "quitting JOYSTICK when it does not run: its count stays 0, EVENTS loses one");
  quit_sub(cpu, EVENTS);
  expect(was(cpu, 0) == VIDEO, "quitting EVENTS more often than it was named ends it under VIDEO");
  quit_sub(cpu, VIDEO);
  expect(was(cpu, 0) == 0 && sdl_counts[SDL_SUB_EVENTS] == 0, "ending VIDEO then: no count goes below 0");

  /* VIDEO: EVENTS 2. */
  init(cpu, VIDEO);
  quit_sub(cpu, HAPTIC | SENSOR);
  expect(was(cpu, 0) == (VIDEO | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 2, "quitting HAPTIC and SENSOR does nothing");
  quit_sub(cpu, AUDIO);
  expect(was(cpu, 0) == (VIDEO | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 1, "quitting AUDIO takes 1 off EVENTS");
  quit_sub(cpu, EVERYTHING);
  expect(was(cpu, 0) == 0, "quitting SDL_INIT_EVERYTHING ends what runs");

  fresh(cpu);
  init(cpu, CONTROLLER);
  call(cpu, rt_sdl_SDL_InitSubSystem, GARBAGE | CONTROLLER, 0);
  expect(result(cpu->x[0]) == 0 && drain(cpu, ALL_ADDED), "GAMECONTROLLER twice: the added events come once");
  quit_sub(cpu, CONTROLLER);
  quit_sub(cpu, CONTROLLER);
  init(cpu, CONTROLLER);
  expect(drain(cpu, ALL_ADDED), "ended and started again: they come again");
  init(cpu, VIDEO | CONTROLLER | TIMER);
  init(cpu, VIDEO | CONTROLLER | TIMER);
  quit(cpu);
  expect(was(cpu, 0) == 0, "SDL_Quit ends all, whatever the counts");
  init(cpu, CONTROLLER);
  expect(sdl_counts[SDL_SUB_GAMECONTROLLER] == 1 && drain(cpu, ALL_ADDED), "SDL_Init after SDL_Quit starts again");
}

static void endings(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, VIDEO);
  init(cpu, EVENTS);
  cpu->x[2] = 0;
  cpu->x[3] = 1280;
  cpu->x[4] = 720;
  const uint64_t win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0);
  cpu->x[2] = 0;
  const uint64_t ren = call(cpu, rt_sdl_SDL_CreateRenderer, win, arg(-1));
  const uint64_t before = sdl_clock;
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0);
  expect(sdl_clock - before == 16666667, "SDL_RenderPresent moves the virtual clock on by 16,666,667 ns");
  quit_sub(cpu, VIDEO);
  expect(sdl_find(win)->dead && sdl_find(ren)->dead && was(cpu, 0) == EVENTS,
         "ending VIDEO destroys the window and its renderer; EVENTS, started by itself too, goes on");

  fresh(cpu);
  init(cpu, EVENTS);
  state(cpu, USER + 1, 0);
  push(cpu, 1);
  quit_sub(cpu, EVENTS);
  init(cpu, EVENTS);
  expect(state(cpu, USER + 1, -1) == 1 && drain(cpu, ""),
         "ending EVENTS empties the queue and forgets SDL_EventState's changes");

  fresh(cpu);
  init(cpu, CONTROLLER);
  init(cpu, JOYSTICK);
  const uint64_t j = jopen(cpu, 3), c = copen(cpu, 2), both = copen(cpu, 3);
  copen(cpu, 2);
  jopen(cpu, 3);
  const uint64_t under = call(cpu, rt_sdl_SDL_GameControllerGetJoystick, c, 0);
  quit_sub(cpu, CONTROLLER);
  expect(sdl_find(c)->dead && sdl_find(both)->dead && sdl_find(under)->dead && !sdl_find(j)->dead,
         "ending GAMECONTROLLER closes every controller, whatever its count, and its joystick once");
  quit_sub(cpu, JOYSTICK);
  expect(sdl_find(j)->dead && was(cpu, 0) == 0, "ending JOYSTICK closes every joystick, whatever its count");
  expect(stops(cpu, rt_sdl_SDL_JoystickGetAttached, j, 0, "SDL_JoystickGetAttached: a call without SDL_INIT_JOYSTICK"),
         "a joystick used after JOYSTICK ended stops");
  init(cpu, JOYSTICK);
  expect(stops(cpu, rt_sdl_SDL_JoystickName, j, 0, "was destroyed"), "and after it started again");

  fresh(cpu);
  init(cpu, CONTROLLER);
  copen(cpu, 0);
  expect(stops(cpu, rt_sdl_SDL_QuitSubSystem, JOYSTICK, 0, "ending SDL_INIT_JOYSTICK while a controller is open"),
         "ending JOYSTICK under an open controller stops");
  init(cpu, JOYSTICK);
  quit_sub(cpu, JOYSTICK);
  expect(was(cpu, 0) == (JOYSTICK | CONTROLLER | EVENTS), "taking off a count that does not end it does not");
  quit_sub(cpu, CONTROLLER);
  expect(was(cpu, 0) == 0, "ending GAMECONTROLLER with a controller open ends both");
}

/* ---- Time. A read of the virtual clock returns it, then adds 1,000 ns. */

static void times(guest_cpu *cpu)
{
  fresh(cpu);
  /* The first call reads the clock twice: 0 for the start, then 1,000. */
  expect(call(cpu, rt_sdl_SDL_GetTicks, 0, 0) == 0 && sdl_clock == 2000, "SDL_GetTicks starts the ticks: 0 ms");
  sdl_clock = MS - 1;
  expect(call(cpu, rt_sdl_SDL_GetTicks64, 0, 0) == 0, "999,999 ns is 0 ms");
  sdl_clock = MS;
  expect(call(cpu, rt_sdl_SDL_GetTicks64, 0, 0) == 1 && sdl_clock == MS + 1000, "1,000,000 ns is 1 ms");
  sdl_clock = ((UINT64_C(1) << 32) + 5) * MS;
  expect(call(cpu, rt_sdl_SDL_GetTicks64, 0, 0) == (UINT64_C(1) << 32) + 5, "SDL_GetTicks64 goes past 32 bits");
  expect(call(cpu, rt_sdl_SDL_GetTicks, 0, 0) == 5, "SDL_GetTicks is its low 32 bits");
  quit(cpu);
  expect(call(cpu, rt_sdl_SDL_GetTicks64, 0, 0) == 0, "SDL_Quit makes the next one start again");
  quit(cpu);
  sdl_clock = 3 * MS;
  init(cpu, 0);
  sdl_clock = 10 * MS;
  expect(call(cpu, rt_sdl_SDL_GetTicks, 0, 0) == 7, "an init starts them too: 10 ms - 3 ms");
  quit_sub(cpu, EVENTS);
  expect(call(cpu, rt_sdl_SDL_GetTicks, 0, 0) == 7, "SDL_QuitSubSystem does not");

  quit(cpu);
  sdl_clock = 625; /* 625 * 12 / 625 */
  expect(call(cpu, rt_sdl_SDL_GetPerformanceCounter, 0, 0) == 12, "the counter at 625 ns is 12");
  expect(sdl_clock == 1625, "and it reads the clock once");
  sdl_clock = 1000; /* 19.2 */
  expect(call(cpu, rt_sdl_SDL_GetPerformanceCounter, 0, 0) == 19, "at 1,000 ns 19");
  sdl_clock = 1000 * MS;
  expect(call(cpu, rt_sdl_SDL_GetPerformanceCounter, 0, 0) == 19200000 &&
             call(cpu, rt_sdl_SDL_GetPerformanceFrequency, 0, 0) == 19200000,
         "at 1 s 19,200,000, the frequency");
  /* (2^64 - 1) * 12 = 221360928884514619380; / 625 = 354177486215223391.008 */
  sdl_clock = UINT64_MAX;
  expect(call(cpu, rt_sdl_SDL_GetPerformanceCounter, 0, 0) == UINT64_C(354177486215223391),
         "at 2^64 - 1 ns 354177486215223391: no overflow");
  sdl_clock = 5 * MS;
  expect(call(cpu, rt_sdl_SDL_GetTicks, 0, 0) == 0, "the counter does not start the ticks");

  sdl_clock = 0;
  call(cpu, rt_sdl_SDL_Delay, arg(16), 0);
  expect(sdl_clock == 16 * MS, "SDL_Delay(16) moves the clock on by 16 ms");
  sdl_clock = 0;
  call(cpu, rt_sdl_SDL_Delay, arg(-1), 0);
  expect(sdl_clock == UINT64_C(4294967295) * MS, "SDL_Delay takes a Uint32: 0xffffffff is 4,294,967,295 ms");
}

/* ---- The bytes of each event */

static unsigned char want[56];

/* want = an event of a type at 0x01020304 ms, with its which. */
static void event(unsigned lo, unsigned hi, unsigned which)
{
  memset(want, 0, sizeof want);
  want[0] = (unsigned char)lo;
  want[1] = (unsigned char)hi;
  want[4] = 4;
  want[5] = 3;
  want[6] = 2;
  want[7] = 1;
  want[8] = (unsigned char)which;
}

static int next_is_want(guest_cpu *cpu)
{
  memset(rt_ptr(EV, 60), 0xee, 60);
  poll(cpu, EV);
  const unsigned char *e = rt_ptr(EV, 60);
  return !memcmp(e, want, 56) && e[56] == 0xee;
}

static void bytes(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, VIDEO | EVENTS);
  sdl_clock = 0x01020304 * MS; /* the ticks started at 0, so every event below is stamped 0x01020304 */
  init(cpu, CONTROLLER);
  event(0x53, 0x06, 0);
  int ok = 1;
  for (unsigned i = 0; i < 8; i++) {
    want[8] = (unsigned char)i;
    ok &= next_is_want(cpu);
  }
  expect(ok, "SDL_CONTROLLERDEVICEADDED's 56 bytes, which 0 to 7");
  event(0x00, 0x7f, 0);
  expect(next_is_want(cpu), "the sentinel's, left in *event by the poll that gives 0");
  copen(cpu, 5);
  pads[5].axis[3] = 1000;
  drain(cpu, "");
  pads[5].axis[3] = -2; /* 1,002 away: the initial value first, then -2 */
  pads[5].buttons = 1u << 13;
  event(0x50, 0x06, 5);
  want[12] = 3;
  want[16] = 0xe8; /* 1000 is 0x03e8 */
  want[17] = 0x03;
  expect(next_is_want(cpu), "SDL_CONTROLLERAXISMOTION's");
  want[0] = 0x00;
  expect(next_is_want(cpu), "SDL_JOYAXISMOTION's");
  want[0] = 0x50;
  want[16] = 0xfe;
  want[17] = 0xff;
  expect(next_is_want(cpu), "a negative value: 16 bits, two's complement");
  poll(cpu, EV);
  event(0x51, 0x06, 5);
  want[12] = 11;
  want[13] = 1;
  expect(next_is_want(cpu), "SDL_CONTROLLERBUTTONDOWN's");
  event(0x03, 0x06, 5);
  want[12] = 13;
  want[13] = 1;
  expect(next_is_want(cpu), "SDL_JOYBUTTONDOWN's");
  poll(cpu, EV);
  pads[5].buttons = 0;
  event(0x52, 0x06, 5);
  want[12] = 11;
  expect(next_is_want(cpu), "SDL_CONTROLLERBUTTONUP's");
  event(0x04, 0x06, 5);
  want[12] = 13;
  expect(next_is_want(cpu), "SDL_JOYBUTTONUP's");
  poll(cpu, EV);
  running = 0;
  event(0x00, 0x01, 0);
  expect(next_is_want(cpu), "SDL_QUIT's");
  running = 1;
  poll(cpu, EV);

  /* A pushed event: all 56 bytes are kept but the timestamp, which the program's own event gets too. */
  unsigned char *mine = rt_ptr(MINE, 56);
  for (int i = 0; i < 56; i++)
    mine[i] = want[i] = (unsigned char)(0x80 + i);
  mine[0] = want[0] = 0x34; /* type 0x9234 */
  mine[1] = want[1] = 0x92;
  mine[2] = want[2] = mine[3] = want[3] = 0;
  want[4] = 4;
  want[5] = 3;
  want[6] = 2;
  want[7] = 1;
  expect(result(call(cpu, rt_sdl_SDL_PushEvent, MINE, 0)) == 1 && !memcmp(mine, want, 56),
         "SDL_PushEvent gives 1 and stamps the program's event");
  expect(next_is_want(cpu), "and queues a copy of its 56 bytes");

  /* The joystick's event is stamped before the controller's: reads at 5,999,999 ns and 1,000 later. */
  drain(cpu, "");
  pads[5].buttons = 1;
  sdl_clock = 6 * MS - 1;
  call(cpu, rt_sdl_SDL_JoystickUpdate, 0, 0);
  poll(cpu, EV);
  ok = type_at(EV) == CDOWN && g_ld32(EV + 4, 0) == 6;
  poll(cpu, EV);
  expect(ok && type_at(EV) == JDOWN && g_ld32(EV + 4, 0) == 5,
         "a controller's event comes before its joystick's, which was stamped first");
}

/* ---- The queue, SDL's sentinel and the waits */

static void sentinel(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, VIDEO);
  expect(poll(cpu, EV) == 0 && pumps == 1 && type_at(EV) == SENTINEL,
         "an empty poll: one pump, the sentinel in *event");
  expect(poll(cpu, EV) == 0 && pumps == 2, "the next poll pumps again");
  push(cpu, 1);
  push(cpu, 2);
  int ok = poll(cpu, EV) == 1 && user(1) && pumps == 3;
  push(cpu, 3); /* behind the sentinel */
  ok &= poll(cpu, EV) == 1 && user(2) && poll(cpu, EV) == 0 && pumps == 3;
  expect(ok, "one drain pumps once, and ends before an event pushed in its middle");
  expect(poll(cpu, EV) == 1 && user(3) && pumps == 4 && poll(cpu, EV) == 0 && pumps == 4, "the next drain gives it");

  push(cpu, 4);
  expect(poll(cpu, 0) == 1 && poll(cpu, 0) == 1 && pumps == 5, "SDL_PollEvent(NULL): 1, and takes nothing");
  expect(poll(cpu, EV) == 1 && user(4) && poll(cpu, 0) == 0 && pumps == 5 && !sdl_nevents,
         "SDL_PollEvent(NULL) at the sentinel: 0, and removes it");
  call(cpu, rt_sdl_SDL_PumpEvents, 0, 0);
  expect(pumps == 6 && !sdl_nevents, "SDL_PumpEvents pumps and queues no sentinel");

  running = 0;
  expect(drain(cpu, "Q") && drain(cpu, "Q"), "one SDL_QUIT at every pump while the platform asks for it");
  state(cpu, QUIT, 0);
  expect(drain(cpu, "Q"), "even with SDL_QUIT disabled");
  quit(cpu);
  init(cpu, EVENTS);
  pumps = 0;
  expect(drain(cpu, "") && pumps == 0, "without VIDEO there is no SDL_QUIT");
}

static void waits(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, VIDEO);
  push(cpu, 1);
  expect(result(call(cpu, rt_sdl_SDL_WaitEvent, EV, 0)) == 1 && user(1) && pumps == 1,
         "SDL_WaitEvent with an event queued: one pump, then the event");
  expect(poll(cpu, EV) == 0 && pumps == 1, "a poll after it meets the wait's sentinel: 0, no pump");
  push(cpu, 1);
  push(cpu, 2);
  wait_for(cpu, EV, 5);
  expect(pumps == 2 && wait_for(cpu, EV, 5) == 1 && user(2) && pumps == 2,
         "a wait with a sentinel queued does not pump");
  push(cpu, 3); /* behind the sentinel */
  expect(wait_for(cpu, EV, -7) == 1 && user(3) && pumps == 2 && !sdl_nevents,
         "a wait goes past a sentinel, removing it");
  push(cpu, 4);
  expect(wait_for(cpu, EV, 0) == 1 && user(4) && wait_for(cpu, EV, 0) == 0 && pumps == 3, "a timeout of 0 is a poll");

  /* 3 ms from 10 ms. The first pump's sentinel and the end (10 + 3) read the clock: 10.002. Each round reads it twice
   * more (a sentinel, then 10, 11, 12 and 13) with a delay of 1 ms after the first three: 13.010 after 5 pumps. */
  pumps = 0;
  sdl_clock = 10 * MS;
  expect(wait_for(cpu, EV, 3) == 0 && pumps == 5 && sdl_clock == 13 * MS + 10000,
         "a timeout of 3 ms: 0 after 5 pumps and 3 delays of 1 ms");
  expect(type_at(EV) == SENTINEL && !sdl_nevents, "*event holds a sentinel, and the queue is empty");
  /* The end is 2^32 - 1 + 2 = 1 in 32 bits: 4,294,967,295, then 2^32 and 2^32 + 1 (0 and 1). */
  pumps = 0;
  sdl_clock = UINT64_C(4294967295) * MS;
  expect(wait_for(cpu, EV, 2) == 0 && pumps == 4, "a wait over the end of the 32-bit ticks: 4 pumps");
  /* The end is 15 ms; the 2nd pump moves the clock from 10 to 20. A wait that went on would get an SDL_QUIT. */
  pumps = 0;
  jump_at = 2;
  sdl_clock = 10 * MS;
  expect(wait_for(cpu, EV, 5) == 0 && pumps == 2, "a clock that jumps past the end ends the wait");
  jump_at = 0;

  pumps = 0;
  expect(wait_for(cpu, 0, 1) == 0 && pumps == 3 && sdl_nevents == 1, "a NULL wait that times out leaves the sentinel");
  expect(poll(cpu, EV) == 0 && pumps == 3, "so a poll after it does not pump");
  push(cpu, 5);
  expect(wait_for(cpu, 0, 1) == 1 && result(call(cpu, rt_sdl_SDL_WaitEvent, 0, 0)) == 1 && drain(cpu, "U5"),
         "a NULL wait with an event queued: 1, and takes nothing");

  init(cpu, JOYSTICK);
  jopen(cpu, 0);
  pumps = 0;
  press_at = 4;
  expect(result(call(cpu, rt_sdl_SDL_WaitEvent, EV, 0)) == 1 && type_at(EV) == JDOWN && pumps == 4,
         "SDL_WaitEvent waits until a button goes down, here at the 4th pump");
}

static void queue(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, EVENTS);
  int ok = 1;
  for (int i = 0; i < 65535; i++)
    ok &= push(cpu, i) == 1;
  expect(ok, "65,535 events fit");
  sdl_clock = 7 * MS;
  expect(push(cpu, 65535) == -1 && g_ld32(MINE + 4, 0) == 7, "the next push gives -1, its event stamped all the same");
  ok = 1;
  for (int i = 0; i < 65535; i++)
    ok &= poll(cpu, EV) == 1 && user(i);
  expect(ok && poll(cpu, EV) == 0, "a full queue drops the sentinel; the events come in order, then 0");

  push(cpu, 1);
  g_st32(MINE, USER + 1, 0);
  call(cpu, rt_sdl_SDL_PushEvent, MINE, 0);
  push(cpu, 2);
  call(cpu, rt_sdl_SDL_FlushEvent, GARBAGE | (USER + 1), 0);
  expect(drain(cpu, "U1 U2"), "SDL_FlushEvent removes every event of one type");

  expect(state(cpu, 0x201, -1) == 0 && state(cpu, 0x302, -1) == 0 && state(cpu, 0x303, -1) == 0,
         "SDL_SYSWMEVENT, SDL_TEXTEDITING and SDL_TEXTINPUT start disabled");
  push(cpu, 1);
  expect(state(cpu, USER, -1) == 1 && state(cpu, USER, 2) == 1 && drain(cpu, "U1"), "asking changes nothing");
  push(cpu, 1);
  expect(state(cpu, USER, 0) == 1 && state(cpu, USER, -1) == 0 && drain(cpu, ""), "state 0: disabled and flushed");
  push(cpu, 2);
  expect(drain(cpu, "U2"), "SDL_PushEvent does not look at it");
  push(cpu, 3);
  expect(state(cpu, USER, 0) == 0 && drain(cpu, "U3"), "state 0 again: flushes nothing");
  expect(state(cpu, USER, 1) == 0 && state(cpu, USER, 1) == 1, "state 1: enabled; the old states 0, then 1");
  state(cpu, ADDED, 0);
  init(cpu, CONTROLLER);
  expect(drain(cpu, ALL_ADDED), "the added events come even when their type is disabled");
}

static void disabled_types(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, CONTROLLER);
  drain(cpu, ALL_ADDED);
  const uint64_t c = copen(cpu, 0), j = call(cpu, rt_sdl_SDL_GameControllerGetJoystick, c, 0);
  state(cpu, JDOWN, 0);
  pads[0].buttons = 1;
  expect(drain(cpu, "") && jbutton(cpu, j, 0) == 1 && cbutton(cpu, c, 1) == 1,
         "SDL_JOYBUTTONDOWN disabled: no controller event either, but the state changes");
  pads[0].buttons = 0;
  expect(drain(cpu, "C-0.1 -0.0"), "the release has its own type");
  state(cpu, JDOWN, 1);
  state(cpu, CDOWN, 0);
  state(cpu, CAXIS, 0);
  pads[0].buttons = 1 | 1u << 8;
  expect(drain(cpu, "+0.0 +0.8"), "controller types disabled: the joystick's events come alone");
  state(cpu, CDOWN, 1);
  state(cpu, CAXIS, 1);
  pads[0].buttons = 0;
  drain(cpu, "C-0.1 -0.0 Ca0.4=0 -0.8");

  /* The axis's states change while its type is disabled: 5000 (first), 6000 (would send), then 6001. */
  state(cpu, JAXIS, 0);
  pads[0].axis[0] = 5000;
  int ok = drain(cpu, "");
  pads[0].axis[0] = 6000;
  ok &= drain(cpu, "") && jaxis(cpu, j, 0) == 6000;
  state(cpu, JAXIS, 1);
  pads[0].axis[0] = 6001;
  expect(ok && drain(cpu, "Ca0.0=6001 a0.0=6001"), "SDL_JOYAXISMOTION disabled: the value and the rule's state change");

  expect(result(call(cpu, rt_sdl_SDL_JoystickEventState, arg(-1), 0)) == 1 &&
             result(call(cpu, rt_sdl_SDL_JoystickEventState, arg(0), 0)) == 0 &&
             result(call(cpu, rt_sdl_SDL_JoystickEventState, arg(-1), 0)) == 0,
         "SDL_JoystickEventState: asked 1, set to 0, asked 0");
  pad_reads = 0;
  pads[0].buttons = 2;
  expect(drain(cpu, "") && pad_reads == 0 && jbutton(cpu, j, 1) == 0, "with all 8 types disabled a pump reads no pad");
  call(cpu, rt_sdl_SDL_JoystickUpdate, 0, 0);
  expect(pad_reads == 1 && jbutton(cpu, j, 1) == 1 && drain(cpu, ""), "SDL_JoystickUpdate still does, without events");
  expect(state(cpu, JBATTERY, 1) == 0 && result(call(cpu, rt_sdl_SDL_JoystickEventState, arg(-1), 0)) == 1,
         "one enabled type is enough for a 1");
  pads[0].buttons = 0;
  expect(drain(cpu, "") && jbutton(cpu, j, 1) == 0, "and for the update");
  expect(result(call(cpu, rt_sdl_SDL_JoystickEventState, arg(1), 0)) == 1 && state(cpu, JAXIS, -1) == 1 &&
             state(cpu, 0x606, -1) == 1,
         "set to 1: all enabled");
  expect(result(call(cpu, rt_sdl_SDL_JoystickEventState, arg(7), 0)) == 7 && state(cpu, JAXIS, -1) == 1,
         "any other value comes back and changes nothing");
}

/* ---- Joysticks */

/* Moves axis 0 of joystick 0, opened anew at rest, through n values; each step's events must be the matching text.
 * Past 16384 the stick's button, 16 (left) or 18 (right), goes down too. Its value must end as last. */
typedef struct {
  int to;
  const char *events;
} step;

static void axis_case(guest_cpu *cpu, const step *steps, int n, int last, const char *what)
{
  int ok = 1;
  fresh(cpu);
  init(cpu, JOYSTICK);
  const uint64_t j = jopen(cpu, 0);
  for (int i = 0; i < n; i++) {
    pads[0].axis[0] = (int16_t)steps[i].to;
    ok &= drain(cpu, steps[i].events);
  }
  expect(ok && jaxis(cpu, j, 0) == last, what);
}

#define AXIS(last, what, ...)                                                   \
  do {                                                                          \
    static const step steps[] = {__VA_ARGS__};                                  \
    axis_case(cpu, steps, (int)(sizeof steps / sizeof steps[0]), last, what);   \
  } while (0)

static void axes(guest_cpu *cpu)
{
  AXIS(5000, "the first change makes no event, but sets the value", {5000, ""});
  AXIS(5000, "409 more: nothing, and the value stays", {5000, ""}, {5409, ""});
  AXIS(5410, "410 more: an event with the initial value comes first", {5000, ""}, {5410, "a0.0=5000 a0.0=5410"});
  AXIS(5410, "409 and then 410 from the kept value", {5000, ""}, {5409, ""}, {5410, "a0.0=5000 a0.0=5410"});
  AXIS(-5000, "409 less: nothing", {-5000, ""}, {-5409, ""});
  AXIS(-5410, "410 less: both events", {-5000, ""}, {-5410, "a0.0=-5000 a0.0=-5410"});
  AXIS(5000, "back to the value: nothing", {5000, ""}, {5300, ""}, {5000, ""});
  AXIS(6001, "after an event every change makes one", {5000, ""}, {6000, "a0.0=5000 a0.0=6000"}, {6001, "a0.0=6001"});
  AXIS(8190, "from 32767 to 8190: a first change again", {32767, "+0.18"}, {8190, "-0.18"});
  AXIS(8600, "and then 410 more", {32767, "+0.18"}, {8190, "-0.18"}, {8600, "a0.0=8190 a0.0=8600"});
  AXIS(8191, "from 32767 to 8191: both events", {32767, "+0.18"}, {8191, "a0.0=32767 a0.0=8191 -0.18"});
  AXIS(-8190, "from -32767 to -8190: a first change again", {-32767, "+0.16"}, {-8190, "-0.16"});
  AXIS(-8191, "from -32767 to -8191: both events", {-32767, "+0.16"}, {-8191, "a0.0=-32767 a0.0=-8191 -0.16"});
  AXIS(0, "a pad's -32768 is -32767", {-32768, "+0.16"}, {0, "-0.16"});
  AXIS(-32767, "and gives -32767", {-32768, "+0.16"}, {-32767, ""});
  AXIS(0, "from 32766 to 0: both events", {32766, "+0.18"}, {0, "a0.0=32766 a0.0=0 -0.18"});
  AXIS(100, "only the second change can be a first again", {32767, "+0.18"}, {32700, ""},
       {100, "a0.0=32767 a0.0=100 -0.18"});
}

static void joystick_states(guest_cpu *cpu)
{
  fresh(cpu);
  pads[0].buttons = 1; /* held at the init */
  init(cpu, JOYSTICK);
  uint64_t j = jopen(cpu, 0);
  int ok = drain(cpu, "") && jbutton(cpu, j, 0) == 0;
  pads[0].buttons = 0;
  expect(ok && drain(cpu, "") && jbutton(cpu, j, 0) == 0,
         "a button held at the init: no event, reads 0, and no event on its release");
  jclose(cpu, j);
  pads[0].buttons = 2; /* since the init */
  pads[0].axis[1] = 700;
  j = jopen(cpu, 0);
  expect(jbutton(cpu, j, 1) == 1 && jaxis(cpu, j, 1) == 700 && drain(cpu, "+0.1"),
         "a button pressed since then: the open's update makes its event");
  jclose(cpu, j);
  j = jopen(cpu, 0);
  ok = jbutton(cpu, j, 1) == 0 && jaxis(cpu, j, 1) == 0;
  pads[0].buttons = 0;
  expect(ok && drain(cpu, ""), "held over a close and a new open: reads 0, no event on the release");
  pads[0].axis[1] = 7000; /* the new joystick's first change */
  expect(drain(cpu, "") && jaxis(cpu, j, 1) == 7000, "a stick held over a close starts again with its first change");
  quit(cpu);
  pads[0].axis[1] = 9000;
  init(cpu, JOYSTICK);
  j = jopen(cpu, 0);
  expect(jaxis(cpu, j, 1) == 9000, "a pad's axes are not read again at an init: the open sees the change");
  quit(cpu);
  init(cpu, JOYSTICK);
  j = jopen(cpu, 0);
  expect(jaxis(cpu, j, 1) == 0, "and its last ones outlive SDL_Quit: no change, so 0");

  fresh(cpu);
  init(cpu, JOYSTICK);
  j = jopen(cpu, 0);
  pads[0].buttons = pads[1].buttons = 1;
  const uint64_t k = jopen(cpu, 1);
  expect(jbutton(cpu, j, 0) == 0 && jbutton(cpu, k, 0) == 1, "opening one joystick updates that one only");
  expect(drain(cpu, "+1.0 +0.0"), "the open's event comes first");
  pads[0].buttons = pads[1].buttons = 0;
  expect(jopen(cpu, 1) == k && jbutton(cpu, k, 0) == 1, "opening an open one: the same handle, no update");
  expect(drain(cpu, "-1.0 -0.0"), "a pump updates the newest joystick first");
  jclose(cpu, j);
  j = jopen(cpu, 0);
  pads[0].buttons = pads[1].buttons = 1;
  call(cpu, rt_sdl_SDL_JoystickUpdate, 0, 0);
  expect(drain(cpu, "+0.0 +1.0"), "so does SDL_JoystickUpdate, a closed and opened one being the newest");

  jclose(cpu, k);
  expect(call(cpu, rt_sdl_SDL_JoystickGetAttached, k, 0) == 1, "opened twice, closed once: still open");
  jclose(cpu, k);
  expect(stops(cpu, rt_sdl_SDL_JoystickGetButton, k, 0, "SDL_JoystickGetButton: the joystick"), "closed twice: closed");
  const uint64_t again = jopen(cpu, 1);
  expect(again != k && jbutton(cpu, again, 0) == 0, "opened again: a new handle, its own states 0");

  const uint64_t s = call(cpu, rt_sdl_SDL_JoystickName, j, 0);
  expect(!strcmp((const char *)rt_ptr(s, 18), "Switch Controller"), "SDL_JoystickName");
  expect(result(call(cpu, rt_sdl_SDL_JoystickInstanceID, again, 0)) == 1 &&
             result(call(cpu, rt_sdl_SDL_JoystickNumAxes, j, 0)) == 4 &&
             result(call(cpu, rt_sdl_SDL_JoystickNumButtons, j, 0)) == 28 &&
             result(call(cpu, rt_sdl_SDL_JoystickNumHats, j, 0)) == 0,
         "the instance id is the index; 4 axes, 28 buttons, 0 hats");
  pads[0].buttons = 0xffffffffu; /* only bits 0 to 15 count */
  pads[0].axis[3] = 12000;
  drain(cpu, "+0.1 +0.2 +0.3 +0.4 +0.5 +0.6 +0.7 +0.8 +0.9 +0.10 +0.11 +0.12 +0.13 +0.14 +0.15");
  expect(jbutton(cpu, j, 15) == 1 && jbutton(cpu, j, 16) == 0 && jbutton(cpu, j, 27) == 0 && jbutton(cpu, j, 28) == 0 &&
             jbutton(cpu, j, -1) == 0 && jbutton(cpu, j, 32) == 0 && jaxis(cpu, j, 3) == 12000 &&
             jaxis(cpu, j, 4) == 0 && jaxis(cpu, j, -1) == 0,
         "a button or an axis out of range is 0, and so are the hook's other bits");
}

/* Buttons 16 to 23: the left then the right stick pushed left, up, right, down. */
static void sticks(guest_cpu *cpu)
{
  static const struct {
    int axis, sign, button;
  } pushes[8] = {{0, -1, 16}, {1, -1, 17}, {0, 1, 18}, {1, 1, 19}, {2, -1, 20}, {3, -1, 21}, {2, 1, 22}, {3, 1, 23}};
  int ok = 1;
  for (int i = 0; i < 8; i++) {
    fresh(cpu);
    init(cpu, CONTROLLER);
    drain(cpu, ALL_ADDED);
    char text[16];
    const uint64_t c = copen(cpu, 0), j = call(cpu, rt_sdl_SDL_GameControllerGetJoystick, c, 0);
    pads[0].axis[pushes[i].axis] = (int16_t)(pushes[i].sign * 16383);
    ok &= drain(cpu, "");
    pads[0].axis[pushes[i].axis] = (int16_t)(pushes[i].sign * 16384); /* 1 more: inside the axis's 409 */
    snprintf(text, sizeof text, "+0.%d", pushes[i].button);
    ok &= drain(cpu, text);
    for (int b = 0; b < 28; b++)
      ok &= jbutton(cpu, j, b) == (b == pushes[i].button);
    for (int b = 0; b < 21; b++)
      ok &= cbutton(cpu, c, b) == 0;
  }
  expect(ok, "each stick direction is its button from 16384 on, not at 16383, and makes no controller event");
}

/* ---- Controllers */

static void controllers(guest_cpu *cpu)
{
  /* Joystick button b: its controller button, or -4 and -5 for the triggers;
   * and the events of a press and a release. */
  static const struct {
    int mapped;
    const char *down, *up;
  } map[16] = {
      {1, "C+0.1 +0.0", "C-0.1 -0.0"},            {0, "C+0.0 +0.1", "C-0.0 -0.1"},
      {3, "C+0.3 +0.2", "C-0.3 -0.2"},            {2, "C+0.2 +0.3", "C-0.2 -0.3"},
      {7, "C+0.7 +0.4", "C-0.7 -0.4"},            {8, "C+0.8 +0.5", "C-0.8 -0.5"},
      {9, "C+0.9 +0.6", "C-0.9 -0.6"},            {10, "C+0.10 +0.7", "C-0.10 -0.7"},
      {-4, "Ca0.4=32767 +0.8", "Ca0.4=0 -0.8"},   {-5, "Ca0.5=32767 +0.9", "Ca0.5=0 -0.9"},
      {6, "C+0.6 +0.10", "C-0.6 -0.10"},          {4, "C+0.4 +0.11", "C-0.4 -0.11"},
      {13, "C+0.13 +0.12", "C-0.13 -0.12"},       {11, "C+0.11 +0.13", "C-0.11 -0.13"},
      {14, "C+0.14 +0.14", "C-0.14 -0.14"},       {12, "C+0.12 +0.15", "C-0.12 -0.15"},
  };
  fresh(cpu);
  init(cpu, CONTROLLER);
  drain(cpu, ALL_ADDED);
  uint64_t c = copen(cpu, 0), j = call(cpu, rt_sdl_SDL_GameControllerGetJoystick, c, 0);
  for (int b = 0; b < 16; b++) {
    char text[80];
    pads[0].buttons = 1u << b;
    int ok = drain(cpu, map[b].down);
    for (int i = -1; i < 29; i++)
      ok &= jbutton(cpu, j, i) == (i == b) && cbutton(cpu, c, i) == (i >= 0 && i == map[b].mapped);
    for (int a = -1; a < 7; a++)
      ok &= caxis(cpu, c, a) == (a > 0 && a == -map[b].mapped ? 32767 : 0);
    pads[0].buttons = 0;
    ok &= drain(cpu, map[b].up) && !jbutton(cpu, j, b) && !cbutton(cpu, c, map[b].mapped) &&
          !caxis(cpu, c, -map[b].mapped);
    snprintf(text, sizeof text, "joystick button %d down and up, through both APIs", b);
    expect(ok, text);
  }

  pads[0].axis[1] = pads[0].axis[3] = 1000;
  int ok = drain(cpu, "");
  pads[0].axis[1] = 2000;
  pads[0].axis[3] = -3000;
  pads[0].buttons = 1u << 1 | 1u << 8;
  expect(ok && drain(cpu, "Ca0.1=1000 a0.1=1000 Ca0.1=2000 a0.1=2000 Ca0.3=1000 a0.3=1000 Ca0.3=-3000 a0.3=-3000 "
                          "C+0.0 +0.1 Ca0.4=32767 +0.8"),
         "an update: the axes, then the buttons, each controller event before its joystick event");
  expect(caxis(cpu, c, 0) == 0 && caxis(cpu, c, 1) == 2000 && caxis(cpu, c, 2) == 0 && caxis(cpu, c, 3) == -3000,
         "SDL_GameControllerGetAxis: axes 0 to 3 are the joystick's");
  expect(!strcmp((const char *)rt_ptr(call(cpu, rt_sdl_SDL_GameControllerName, c, 0), 18), "Switch Controller"),
         "SDL_GameControllerName");

  /* Counts. The controller holds one count of its joystick, however often it is opened. */
  expect(copen(cpu, 0) == c && jopen(cpu, 0) == j, "opening both again: the same handles");
  jclose(cpu, j);
  expect(stops(cpu, rt_sdl_SDL_JoystickClose, j, 0, "closing the joystick of an open controller"),
         "a close that would close a controller's joystick stops");
  cclose(cpu, c);
  expect(call(cpu, rt_sdl_SDL_GameControllerGetAttached, c, 0) == 1 &&
             call(cpu, rt_sdl_SDL_GameControllerFromInstanceID, arg(0), 0) == c,
         "opened twice, closed once: still open");
  cclose(cpu, c);
  expect(sdl_find(c)->dead && sdl_find(j)->dead, "closed twice: closed, and its joystick with it");
  expect(stops(cpu, rt_sdl_SDL_GameControllerGetAxis, c, 0, "SDL_GameControllerGetAxis: the controller"),
         "a closed controller stops");
  j = jopen(cpu, 0);
  c = copen(cpu, 0);
  cclose(cpu, c);
  expect(sdl_find(c)->dead && call(cpu, rt_sdl_SDL_JoystickGetAttached, j, 0) == 1,
         "a joystick the program opened too outlives the controller");
  pads[0].buttons = 0;
  expect(drain(cpu, ""), "buttons held over the new open: no events");
  pads[0].buttons = 1;
  expect(drain(cpu, "+0.0"), "without a controller there are joystick events only");
  jclose(cpu, j);

  pads[2].buttons = 1;
  c = copen(cpu, 2);
  expect(cbutton(cpu, c, 1) == 1 && drain(cpu, "+2.0"),
         "the update inside SDL_GameControllerOpen comes before the controller counts as open");
  pads[2].buttons = 0;
  expect(drain(cpu, "C-2.1 -2.0"), "a pump after it does not");
  expect(call(cpu, rt_sdl_SDL_GameControllerFromInstanceID, arg(2), 0) == c &&
             call(cpu, rt_sdl_SDL_GameControllerFromInstanceID, arg(3), 0) == 0 &&
             call(cpu, rt_sdl_SDL_GameControllerFromInstanceID, arg(8), 0) == 0 &&
             call(cpu, rt_sdl_SDL_GameControllerFromInstanceID, arg(-1), 0) == 0,
         "SDL_GameControllerFromInstanceID: the open controller, or NULL");
}

static void unplugged(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, CONTROLLER);
  drain(cpu, ALL_ADDED);
  const uint64_t c = copen(cpu, 0);
  pads[0].axis[2] = 5000;
  int ok = drain(cpu, "");
  pads[0].axis[2] = 20000;
  pads[0].buttons = 2;
  ok &= drain(cpu, "Ca0.2=5000 a0.2=5000 Ca0.2=20000 a0.2=20000 C+0.0 +0.1 +0.22");
  plugged[0] = 0; /* the hook still writes the old values */
  expect(ok && drain(cpu, "Ca0.2=0 a0.2=0 C-0.0 -0.1 -0.22"), "an unplugged pad: the stick at 0 and every release");
  plugged[7] = 0;
  const uint64_t j = call(cpu, rt_sdl_SDL_GameControllerGetJoystick, c, 0), unplugged7 = copen(cpu, 7);
  expect(call(cpu, rt_sdl_SDL_GameControllerGetAttached, c, 0) == 0 && call(cpu, rt_sdl_SDL_JoystickGetAttached, j, 0) == 0,
         "neither it nor its joystick is attached");
  expect(unplugged7 != 0 && call(cpu, rt_sdl_SDL_GameControllerGetAttached, unplugged7, 0) == 0,
         "one that was never plugged in can be opened, and is not attached");
  plugged[0] = 1;
  expect(call(cpu, rt_sdl_SDL_GameControllerGetAttached, c, 0) == 0, "plugged in again: not before the next update");
  expect(drain(cpu, "Ca0.2=20000 a0.2=20000 C+0.0 +0.1 +0.22"), "plugged in again with both held");
  expect(call(cpu, rt_sdl_SDL_GameControllerGetAttached, c, 0) == 1 && call(cpu, rt_sdl_SDL_JoystickGetAttached, j, 0) == 1 &&
             call(cpu, rt_sdl_SDL_GameControllerGetAttached, unplugged7, 0) == 0,
         "after it attached again, and only that one");
}

/* ---- Stops */

static void no_init(guest_cpu *cpu)
{
  static const struct {
    wrapper *fn;
    const char *text;
  } calls[] = {
      {rt_sdl_SDL_PumpEvents, "SDL_PumpEvents: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_PollEvent, "SDL_PollEvent: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_WaitEvent, "SDL_WaitEvent: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_WaitEventTimeout, "SDL_WaitEventTimeout: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_PushEvent, "SDL_PushEvent: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_FlushEvent, "SDL_FlushEvent: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_EventState, "SDL_EventState: a call without SDL_INIT_EVENTS"},
      {rt_sdl_SDL_JoystickOpen, "SDL_JoystickOpen: a call without SDL_INIT_JOYSTICK"},
      {rt_sdl_SDL_JoystickUpdate, "SDL_JoystickUpdate: a call without SDL_INIT_JOYSTICK"},
      {rt_sdl_SDL_JoystickEventState, "SDL_JoystickEventState: a call without SDL_INIT_JOYSTICK"},
      {rt_sdl_SDL_IsGameController, "SDL_IsGameController: a call without SDL_INIT_JOYSTICK"},
  };
  int ok = 1;
  fresh(cpu);
  for (size_t i = 0; i < sizeof calls / sizeof calls[0]; i++)
    ok &= stops(cpu, calls[i].fn, 0, 0, calls[i].text);
  expect(ok, "event and joystick calls without their subsystem stop");
  init(cpu, JOYSTICK);
  expect(stops(cpu, rt_sdl_SDL_GameControllerOpen, 0, 0,
               "SDL_GameControllerOpen: a call without SDL_INIT_GAMECONTROLLER") &&
             stops(cpu, rt_sdl_SDL_GameControllerFromInstanceID, 0, 0,
                   "SDL_GameControllerFromInstanceID: a call without SDL_INIT_GAMECONTROLLER"),
         "controller calls with only JOYSTICK stop");
  ok = 1;
  for (int i = -1; i < 9; i++)
    ok &= result(call(cpu, rt_sdl_SDL_IsGameController, arg(i), 0)) == (i >= 0 && i < 8);
  expect(ok, "SDL_IsGameController needs only JOYSTICK: 1 for 0 to 7, 0 for -1 and 8");
  quit(cpu);
  call(cpu, rt_sdl_SDL_JoystickClose, 0, 0);
  call(cpu, rt_sdl_SDL_GameControllerClose, 0, 0);
  expect(call(cpu, rt_sdl_SDL_JoystickGetAttached, 0, 0) == 0 &&
             call(cpu, rt_sdl_SDL_GameControllerGetAttached, 0, 0) == 0,
         "a close and a GetAttached of NULL need no subsystem");
}

/* 038: the three subsystems 037 did not have, and the runtime's default sound device, which this test uses
 * (sdl_audio_test.c has its own). */
static void sound(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, AUDIO | HAPTIC | SENSOR);
  expect(was(cpu, 0) == (AUDIO | HAPTIC | SENSOR | EVENTS), "an init of AUDIO, HAPTIC and SENSOR runs them, and EVENTS");

  /* S16LSB stereo, 256 frames (1024 bytes) a block. The first service makes 3584 frames, so it reads 3585: 15 blocks,
   * the queue's 3 first. 3072 bytes more stay until 6 ms later: 288 frames are gone, 512 wanted, 255 left in the block:
   * 2 more blocks. */
  const uint64_t spec = MAIN_ADDR + 0x300, data = MAIN_ADDR + 0x400;
  memset(rt_ptr(spec, 32), 0, 32);
  g_st32(spec, 48000, 0);
  g_st16(spec + 8, 256, 0);
  cpu->x[2] = spec;
  cpu->x[3] = cpu->x[4] = 0;
  uint64_t t = sdl_clock;
  int ok = result(call(cpu, rt_sdl_SDL_OpenAudioDevice, 0, 0)) == 2 && sdl_clock == t + 1000;
  call(cpu, rt_sdl_SDL_PauseAudioDevice, 2, 0);
  for (int i = 0; i < 2; i++) {
    cpu->x[2] = 3072;
    call(cpu, rt_sdl_SDL_QueueAudio, 2, data);
    ok &= call(cpu, rt_sdl_SDL_GetQueuedAudioSize, 2, 0) == (i ? 3072 : 0) && sdl_sim_audio.held == 3584;
  }
  call(cpu, rt_sdl_SDL_Delay, 6, 0);
  ok &= sdl_audio.queued == 1024 && sdl_sim_audio.held == 3584 - 288 + 512;
  t = sdl_clock;
  quit(cpu);
  expect(ok && !sdl_audio.id && sdl_clock - t >= 80 * MS, "AUDIO on the default device: 48 frames a ms, 3584 held");
}

static void other_stops(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, CONTROLLER);
  const uint64_t j = jopen(cpu, 0), c = copen(cpu, 1);
  expect(stops(cpu, rt_sdl_SDL_JoystickOpen, 8, 0, "SDL_JoystickOpen: joystick index 8") &&
             stops(cpu, rt_sdl_SDL_JoystickOpen, arg(-1), 0, "SDL_JoystickOpen: joystick index -1") &&
             stops(cpu, rt_sdl_SDL_GameControllerOpen, 8, 0, "SDL_GameControllerOpen: joystick index 8"),
         "an index out of range stops");
  static wrapper *const of_joystick[] = {
      rt_sdl_SDL_JoystickInstanceID, rt_sdl_SDL_JoystickName,       rt_sdl_SDL_JoystickGetAxis,
      rt_sdl_SDL_JoystickGetButton,  rt_sdl_SDL_JoystickNumAxes,    rt_sdl_SDL_JoystickNumButtons,
      rt_sdl_SDL_JoystickNumHats};
  static wrapper *const of_controller[] = {rt_sdl_SDL_GameControllerName, rt_sdl_SDL_GameControllerGetJoystick,
                                           rt_sdl_SDL_GameControllerGetAxis, rt_sdl_SDL_GameControllerGetButton};
  int ok = 1;
  for (size_t i = 0; i < sizeof of_joystick / sizeof of_joystick[0]; i++)
    ok &= stops(cpu, of_joystick[i], 0, 0, "0x0 is not a joystick") &&
          stops(cpu, of_joystick[i], c, 0, "is not a joystick");
  for (size_t i = 0; i < sizeof of_controller / sizeof of_controller[0]; i++)
    ok &= stops(cpu, of_controller[i], 0, 0, "0x0 is not a controller") &&
          stops(cpu, of_controller[i], j, 0, "is not a controller");
  expect(ok, "a NULL handle and one of the other kind stop");
  expect(stops(cpu, rt_sdl_SDL_JoystickClose, c, 0, "is not a joystick") &&
             stops(cpu, rt_sdl_SDL_GameControllerClose, j, 0, "is not a controller"),
         "and so does a close of one");

  static const uint32_t types[] = {0x600, 0x601, 0x602, 0x603, 0x604, 0x605, 0x606, 0x201, SENTINEL, 0x10000};
  ok = 1;
  for (size_t i = 0; i < sizeof types / sizeof types[0]; i++) {
    char text[64];
    g_st32(MINE, types[i], 0);
    snprintf(text, sizeof text, "SDL_PushEvent: event type 0x%x", (unsigned)types[i]);
    ok &= stops(cpu, rt_sdl_SDL_PushEvent, MINE, 0, text);
  }
  expect(ok, "pushing 0x600 to 0x606, SDL_SYSWMEVENT, the sentinel or a type above 0xffff stops");
  expect(stops(cpu, rt_sdl_SDL_PushEvent, 0, 0, "recomp:"), "pushing NULL stops");
  expect(stops(cpu, rt_sdl_SDL_EventState, SENTINEL, 0, "SDL_EventState: disabling SDL_POLLSENTINEL") &&
             state(cpu, SENTINEL, -1) == 1,
         "disabling the sentinel stops, asking does not");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  subsystems(cpu);
  endings(cpu);
  times(cpu);
  bytes(cpu);
  sentinel(cpu);
  waits(cpu);
  queue(cpu);
  disabled_types(cpu);
  axes(cpu);
  joystick_states(cpu);
  sticks(cpu);
  controllers(cpu);
  unplugged(cpu);
  no_init(cpu);
  sound(cpu);
  other_stops(cpu);
  quit(cpu);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x1000];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 1, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu cpu;
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
