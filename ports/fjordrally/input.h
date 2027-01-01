/* The controllers (ticket 062), in place of upstream's file, which reads a keyboard and RetroPie's settings. Buttons are the Switch's
 * by position, as SDL names them: A is Cross, B Circle, X Square, Y Triangle, BACK SELECT (apps/sdlrender/source/padmap.h). */
#ifndef FJORDRALLY_INPUT_H
#define FJORDRALLY_INPUT_H

enum {
  B_GAS = 1, B_BRAKE = 2, B_DRIFT = 4, B_ITEM = 8, B_START = 16, B_SEL = 32, B_UP = 64, B_DOWN = 128, B_LEFT = 256, B_RIGHT = 512,
  B_TURBO = 1024, B_OK = B_GAS | B_START, B_BACK = B_ITEM | B_SEL
};
#define PADS 8

typedef struct {
  int now, edge; /* the buttons that are down, and those that went down in this step */
  float steer;
} Ctl;
static Ctl ctl[4];

static SDL_GameController *pads[PADS];
static int slot[4] = {-1, -1, -1, -1}; /* player p's pad, or -1 */
static int npads;

static void pads_scan(void)
{
  for (int i = 0; i < PADS && i < SDL_NumJoysticks(); i++)
    if (!pads[i])
      pads[i] = SDL_GameControllerOpen(i);
}

static int attached(int i)
{
  return pads[i] && SDL_GameControllerGetAttached(pads[i]);
}

static int pad_on(int p)
{
  return slot[p] >= 0;
}

/* A pad that is out leaves its place empty, and a new one takes the first empty place. With close_up the players after an empty place
 * move up: only where nobody has a kart yet. */
static void slots_update(int close_up)
{
  for (int p = 0; p < 4; p++)
    if (slot[p] >= 0 && !attached(slot[p]))
      slot[p] = -1;
  if (close_up)
    for (int p = 0, n = 0; p < 4; p++)
      if (slot[p] >= 0) {
        const int s = slot[p];
        slot[p] = -1;
        slot[n++] = s;
      }
  for (int i = 0; i < PADS; i++) {
    int has = !attached(i);
    for (int p = 0; p < 4; p++)
      has |= slot[p] == i;
    for (int p = 0; p < 4 && !has; p++)
      if (slot[p] < 0) {
        slot[p] = i;
        has = 1;
      }
  }
  npads = 0;
  for (int p = 0; p < 4; p++)
    npads += slot[p] >= 0;
}

/* Players p and q change places. */
static void slots_swap(int p, int q)
{
  const int s = slot[p];
  const Ctl c = ctl[p];
  slot[p] = slot[q];
  slot[q] = s;
  ctl[p] = ctl[q];
  ctl[q] = c;
}

static int pad_buttons(SDL_GameController *g, float *steer)
{
  static const struct { int button, b; } map[] = {
      {SDL_CONTROLLER_BUTTON_A, B_GAS}, {SDL_CONTROLLER_BUTTON_X, B_BRAKE}, {SDL_CONTROLLER_BUTTON_B, B_ITEM},
      {SDL_CONTROLLER_BUTTON_Y, B_TURBO}, {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, B_TURBO}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, B_DRIFT},
      {SDL_CONTROLLER_BUTTON_START, B_START}, {SDL_CONTROLLER_BUTTON_BACK, B_SEL}, {SDL_CONTROLLER_BUTTON_DPAD_UP, B_UP},
      {SDL_CONTROLLER_BUTTON_DPAD_DOWN, B_DOWN}, {SDL_CONTROLLER_BUTTON_DPAD_LEFT, B_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, B_RIGHT}};
  int b = 0;
  for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
    if (SDL_GameControllerGetButton(g, map[i].button))
      b |= map[i].b;
  if (SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000)
    b |= B_DRIFT;
  if (SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000)
    b |= B_TURBO;
  const float x = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTX) / 32767.f;
  const float y = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTY) / 32767.f;
  b |= y < -.6f ? B_UP : y > .6f ? B_DOWN : 0;
  b |= x < -.6f ? B_LEFT : x > .6f ? B_RIGHT : 0;
  *steer = fabsf(x) >= .18f ? clampf(x, -1, 1) : b & B_LEFT ? -1 : b & B_RIGHT ? 1 : 0;
  return b;
}

/* Reads all pads, once for each step of the game. */
static void input_poll(int close_up)
{
  slots_update(close_up);
  for (int p = 0; p < 4; p++) {
    float steer = 0;
    const int b = slot[p] >= 0 ? pad_buttons(pads[slot[p]], &steer) : 0;
    ctl[p].edge = b & ~ctl[p].now;
    ctl[p].now = b;
    ctl[p].steer = steer;
  }
}

#endif
