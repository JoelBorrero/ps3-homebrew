/* SDL2 input test program (ticket 037), written for this project. It prints every event it polls, draws the state of
 * two controllers and a bar that SDL_GetTicks moves, and runs until SDL_QUIT. The translator replaces every SDL call
 * with a wrapper in the runtime (translator/runtime/sdl.c); the lanes give it a pad script and a virtual clock
 * (tests/switch-host/xlat_sdlinput/input.h) and hash frames 1, 2, 30, 60 and 120. On a console the pads and the time
 * are real (apps/sdlrender).
 *
 * It calls each of the 37 functions of docs/translator.md, "SDL2 events, controllers and timers (037)". It polls at the
 * top of its loop and leaves on SDL_QUIT before drawing, and calls SDL_WaitEvent only after pushing an event of its
 * own. Event lines are "event <frame> <name> which <n>", then " button <n>" or " axis <n> value <n>" or nothing, "event
 * <frame> user <code>" and "event <frame> quit"; <frame> is the number of frames drawn before. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL.h>

#define W 1280
#define H 720
#define PLAYERS 2

/* The layout the runtime writes. */
#define AT(field, offset) _Static_assert(offsetof(SDL_Event, field) == (offset), "SDL_Event." #field)
_Static_assert(sizeof(SDL_Event) == 56, "SDL_Event");
AT(type, 0);
AT(common.timestamp, 4);
AT(jaxis.which, 8);
AT(jaxis.axis, 12);
AT(jaxis.value, 16);
AT(jbutton.which, 8);
AT(jbutton.button, 12);
AT(jbutton.state, 13);
AT(caxis.which, 8);
AT(caxis.axis, 12);
AT(caxis.value, 16);
AT(cbutton.which, 8);
AT(cbutton.button, 12);
AT(cbutton.state, 13);
AT(cdevice.which, 8);
AT(user.code, 12);

static SDL_GameController *pads[PLAYERS];
static int frame;

/* Its low 32 bits are 0; the compiler cannot know. */
static volatile uint64_t dirty = UINT64_C(0x5a5a5a5a00000000);

/* SDL_GameControllerGetButton with a button whose register's upper half is not clean: AAPCS64 allows it. noipa keeps
 * GCC from narrowing the parameter. */
static __attribute__((noipa)) int button_dirty(SDL_GameController *pad, uint64_t button)
{
  return SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button);
}

static void push_user(int code)
{
  SDL_Event e = {0};
  e.type = SDL_USEREVENT;
  e.user.code = code;
  if (SDL_PushEvent(&e) != 1)
    printf("SDL_PushEvent failed\n");
}

/* Prints an event and opens the first two controllers as they are announced; whether it is SDL_QUIT. */
static int handle(const SDL_Event *e)
{
  switch (e->type) {
  case SDL_QUIT:
    printf("event %d quit\n", frame);
    return 1;
  case SDL_CONTROLLERDEVICEADDED:
    printf("event %d cdevice-added which %d\n", frame, (int)e->cdevice.which);
    if (e->cdevice.which < PLAYERS)
      pads[e->cdevice.which] = SDL_GameControllerOpen(e->cdevice.which);
    break;
  case SDL_JOYAXISMOTION:
    printf("event %d jaxis which %d axis %d value %d\n", frame, (int)e->jaxis.which, e->jaxis.axis, e->jaxis.value);
    break;
  case SDL_CONTROLLERAXISMOTION:
    printf("event %d caxis which %d axis %d value %d\n", frame, (int)e->caxis.which, e->caxis.axis, e->caxis.value);
    break;
  case SDL_JOYBUTTONDOWN:
  case SDL_JOYBUTTONUP:
    printf("event %d jbutton-%s which %d button %d\n", frame, e->jbutton.state == SDL_PRESSED ? "down" : "up",
           (int)e->jbutton.which, e->jbutton.button);
    break;
  case SDL_CONTROLLERBUTTONDOWN:
  case SDL_CONTROLLERBUTTONUP:
    printf("event %d cbutton-%s which %d button %d\n", frame, e->cbutton.state == SDL_PRESSED ? "down" : "up",
           (int)e->cbutton.which, e->cbutton.button);
    break;
  case SDL_USEREVENT:
    printf("event %d user %d\n", frame, (int)e->user.code);
    break;
  default:
    printf("event %d type 0x%x\n", frame, (unsigned)e->type);
    break;
  }
  return 0;
}

/* Prints when the pad of an open controller was plugged in or pulled out (053). */
static void print_attached(void)
{
  static int was[PLAYERS];
  for (int i = 0; i < PLAYERS; i++) {
    const int now = SDL_GameControllerGetAttached(pads[i]) ? 1 : 0;
    if (now != was[i])
      printf("event %d attached which %d %d\n", frame, i, now);
    was[i] = now;
  }
}

/* The calls that need no window, printed as facts that hold with a real clock and real pads too. */
static void print_facts(void)
{
  printf("before init: %d joysticks, running 0x%x\n", SDL_NumJoysticks(), (unsigned)SDL_WasInit(0));
  SDL_InitSubSystem(SDL_INIT_JOYSTICK);
  printf("joystick: running 0x%x, controllers", (unsigned)SDL_WasInit(0));
  for (int i = -1; i <= 8; i++)
    printf(" %d", SDL_IsGameController(i) ? 1 : 0);
  printf("\n");
  SDL_Joystick *joy = SDL_JoystickOpen(6);
  printf("joystick %d: \"%s\" attached %d axes %d buttons %d hats %d\n", (int)SDL_JoystickInstanceID(joy),
         SDL_JoystickName(joy), SDL_JoystickGetAttached(joy) ? 1 : 0, SDL_JoystickNumAxes(joy),
         SDL_JoystickNumButtons(joy), SDL_JoystickNumHats(joy));
  SDL_JoystickClose(joy);
  SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
  printf("after its quit: running 0x%x\n", (unsigned)SDL_WasInit(0));

  const Uint32 start = SDL_GetTicks();
  const Uint64 start64 = SDL_GetTicks64(), count = SDL_GetPerformanceCounter();
  SDL_Delay(20);
  printf("a delay of 20 ms: ticks %s, ticks64 %s, counter %s at %llu Hz\n",
         SDL_GetTicks() - start >= 19 ? "ok" : "short", SDL_GetTicks64() - start64 >= 19 ? "ok" : "short",
         SDL_GetPerformanceCounter() - count >= SDL_GetPerformanceFrequency() / 1000 * 19 ? "ok" : "short",
         (unsigned long long)SDL_GetPerformanceFrequency());
}

/* The queue, with events of the program's own only: controllers have not started yet. */
static void print_queue(void)
{
  SDL_Event e = {0};
  const int first = SDL_WaitEventTimeout(&e, 3);
  printf("a wait of 3 ms: %d, *event 0x%x\n", first, (unsigned)e.type);
  push_user(-1);
  SDL_WaitEvent(&e);
  handle(&e);
  while (SDL_PollEvent(&e)) /* takes the end mark the wait left, which would hide the events pushed now */
    handle(&e);
  push_user(-2);
  SDL_FlushEvent(SDL_USEREVENT);
  push_user(-3);
  SDL_PumpEvents();
  while (SDL_PollEvent(&e))
    handle(&e);
  const int old = SDL_EventState(SDL_USEREVENT, SDL_DISABLE), now = SDL_EventState(SDL_USEREVENT, SDL_ENABLE);
  printf("user events were %d, then %d\n", old, now);
}

static void fill(SDL_Renderer *ren, int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b)
{
  const SDL_Rect rect = {x, y, w, h};
  SDL_SetRenderDrawColor(ren, r, g, b, 255);
  SDL_RenderFillRect(ren, &rect);
}

/* A stick: a frame, and a square where it is pushed to. */
static void draw_stick(SDL_Renderer *ren, SDL_GameController *pad, int x, int y, SDL_GameControllerAxis first)
{
  const int dx = SDL_GameControllerGetAxis(pad, first) * 60 / 32767;
  const int dy = SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)(first + 1)) * 60 / 32767;
  fill(ren, x, y, 160, 160, 50, 50, 70);
  fill(ren, x + 70 + dx, y + 70 + dy, 20, 20, 240, 220, 80);
}

static void draw_pad(SDL_Renderer *ren, SDL_GameController *pad, int x)
{
  /* Each controller button's place in the panel, by SDL_GameControllerButton. */
  static const Uint16 place[SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1][2] = {
      {440, 200}, {480, 160}, {400, 160}, {440, 120}, /* A, B, X, Y */
      {220, 160}, {260, 160}, {300, 160},             /* back, guide, start */
      {144, 452}, {384, 452}, {80, 60}, {440, 60},    /* the stick clicks, the shoulders */
      {80, 120},  {80, 200},  {40, 160}, {120, 160},  /* the D-pad: up, down, left, right */
  };
  fill(ren, x, 40, 560, 520, 30, 30, 45);
  if (!pad)
    return;
  for (int b = 0; b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT; b++) {
    const int down = button_dirty(pad, dirty + (unsigned)b);
    fill(ren, x + place[b][0], 40 + place[b][1], 32, 32, down ? 90 : 80, down ? 230 : 80, down ? 120 : 100);
  }
  fill(ren, x + 80, 60, 20 + SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) * 80 / 32767, 20, 220, 90,
       60);
  fill(ren, x + 440, 60, 20 + SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) * 80 / 32767, 20, 220,
       90, 60);
  draw_stick(ren, pad, x + 80, 330, SDL_CONTROLLER_AXIS_LEFTX);
  draw_stick(ren, pad, x + 320, 330, SDL_CONTROLLER_AXIS_RIGHTX);

  /* The joystick under it: its 28 buttons as a row, and its first axis as a bar from the middle. */
  SDL_Joystick *joy = SDL_GameControllerGetJoystick(pad);
  for (int b = 0; b < SDL_JoystickNumButtons(joy); b++)
    fill(ren, x + 14 + b * 19, 540, 15, 10, SDL_JoystickGetButton(joy, b) ? 255 : 60, 120, 160);
  const int v = SDL_JoystickGetAxis(joy, 0) * 250 / 32767;
  fill(ren, x + 280 + (v < 0 ? v : 0), 528, v < 0 ? -v : v, 6, 120, 200, 255);
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  print_facts();
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
    return 1;
  SDL_Window *win = SDL_CreateWindow("sdlinput", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  if (!win)
    return 1;
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ren)
    return 1;
  print_queue();
  SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
  printf("joystick events enabled: %d\n", SDL_JoystickEventState(SDL_QUERY));

  int quit = 0;
  for (;;) {
    SDL_Event e;
    while (SDL_PollEvent(&e))
      quit |= handle(&e);
    if (quit)
      break;
    print_attached();
    /* An event waited for in the middle of the loop. The end mark the wait leaves makes the next frame's drain end at
     * once, so that frame sees no pads: input.h's buttons keep clear of it. */
    if (frame > 0 && frame % 50 == 0) {
      push_user(frame);
      SDL_WaitEvent(&e);
      quit |= handle(&e);
    }
    SDL_SetRenderDrawColor(ren, 12, 14, 26, 255);
    SDL_RenderClear(ren);
    for (int i = 0; i < PLAYERS; i++)
      draw_pad(ren, pads[i], 40 + i * 640);
    fill(ren, (int)(SDL_GetTicks() / 2 % (W + 100)) - 100, 620, 100, 40, 200, 80, 200);
    SDL_RenderPresent(ren);
    frame++;
  }

  SDL_JoystickUpdate();
  printf("controller 0: \"%s\" attached %d, found by its id %d\n", SDL_GameControllerName(pads[0]),
         SDL_GameControllerGetAttached(pads[0]) ? 1 : 0, SDL_GameControllerFromInstanceID(0) == pads[0]);
  SDL_GameControllerClose(pads[0]);
  printf("closed: found by its id %d\n", SDL_GameControllerFromInstanceID(0) != NULL);
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER); /* closes the other one */
  printf("without controllers: running 0x%x\n", (unsigned)SDL_WasInit(0));
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  printf("after SDL_Quit: running 0x%x\n", (unsigned)SDL_WasInit(0));
  return 0;
}
