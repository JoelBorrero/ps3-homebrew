/* xlat_starfall_boss (ticket 040): Starfall built with its developer tools (generate.sh) plays this folder's script.h:
 * the boss wave to the boss's end, the player's death, GAME OVER with a new high score, the title again, and SELECT to
 * quit. Everything else is ../xlat_starfall/main.c.
 *
 * The high score is saved (041): the game runs in a process of its own, with a folder made for this run, through
 * apps/sdlrender's saves.h, as on the PS3. After what it wrote, this prints the bytes of highscore.dat, and then what a
 * second process shows on the title's 60th frame, with that folder: its hash, and where it differs from the same frame of
 * a third process, whose folder is empty. That must be inside the high score's line, which the game draws from row 46 of
 * its 120 rows, 7 rows high, and 6 times larger on the screen: rows 276 to 317. */
#define _XOPEN_SOURCE 700
#define RT_HOST_SAVES
#define STARFALL_SCRIPT "../xlat_starfall_boss/script.h"
#define STARFALL_SHOWN
#include <stdint.h>
static void starfall_shown(uint32_t frame, const uint8_t *rgba, uint32_t stride);
#define main starfall_guest_main
#include "../xlat_starfall/main.c"
#undef main

#include "../../../apps/sdlrender/source/saves.h"
#include "../xlat_sdlsave/processes.h"

#define ROW (1280 * 4)
#define LINE_FROM (46 * 6)
#define LINE_TO ((46 + 7) * 6)

static char save_root[600], picture_file[600];

int rt_host_save_load(const char *path, uint8_t **data, uint32_t *size)
{
  return saves_load(save_root, path, data, size);
}

int rt_host_save_store(const char *path, const uint8_t *data, uint32_t size)
{
  return saves_store(save_root, path, data, size);
}

int rt_host_save_remove(const char *path)
{
  return saves_remove(save_root, path);
}

/* In the second and third process: writes the title's frame to picture_file. */
static void starfall_shown(uint32_t frame, const uint8_t *rgba, uint32_t stride)
{
  if (!starfall_title_only || frame != STARFALL_TITLE)
    return;
  FILE *f = fopen(picture_file, "wb");
  int ok = f != NULL;
  for (uint32_t y = 0; ok && y < FRAME_HEIGHT; y++)
    ok = fwrite(rgba + (size_t)y * stride, 1, ROW, f) == ROW;
  if (!ok || fclose(f) != 0)
    _exit(1);
}

/* Runs the game to the title's frame, with the folder <dir>/<saves>, and gives the picture. */
static uint8_t *title(const char *dir, const char *saves)
{
  char *said = NULL;
  size_t size = 0;
  snprintf(save_root, sizeof save_root, "%s/%s", dir, saves);
  snprintf(picture_file, sizeof picture_file, "%s/%s.rgba", dir, saves);
  const int status = processes_run(dir, "said", starfall_guest_main, &said);
  uint8_t *picture = (uint8_t *)processes_read(picture_file, &size);
  if (status == 0 && picture && size == (size_t)ROW * FRAME_HEIGHT) {
    free(said);
    return picture;
  }
  printf("the title with the folder %s: exit %d\n%s", saves, status, said ? said : "");
  free(said);
  free(picture);
  return NULL;
}

static int print_highscore(const char *dir)
{
  char name[700];
  size_t size;
  snprintf(name, sizeof name, "%s/save/highscore.dat", dir);
  char *text = processes_read(name, &size);
  if (!text) {
    printf("highscore.dat is not there\n");
    return 0;
  }
  printf("highscore.dat:");
  for (size_t i = 0; i < size; i++)
    printf(" %02x", (uint8_t)text[i]);
  printf(", %.*s\n", (int)strcspn(text, "\n"), text);
  free(text);
  return 1;
}

/* Prints the hash and where the title with the score differs from the one without. 0 when that is wrong. */
static int compare(const uint8_t *with, const uint8_t *without)
{
  int first = -1, last = -1;
  for (int y = 0; y < (int)FRAME_HEIGHT; y++) {
    if (!memcmp(with + (size_t)y * ROW, without + (size_t)y * ROW, ROW))
      continue;
    first = first < 0 ? y : first;
    last = y;
  }
  const int ok = first >= LINE_FROM && last < LINE_TO;
  printf("the title of a second process: frame %d hash %016llx, %s\n", STARFALL_TITLE,
         (unsigned long long)sdlrender_fnv1a64(with, (size_t)ROW * FRAME_HEIGHT),
         ok          ? "only the high score's line differs from a title without a file"
         : first < 0 ? "WRONG: the high score is not there"
                     : "WRONG: more than the high score's line differs");
  return ok;
}

int main(void)
{
  char dir[500], *said = NULL;
  int ok;
  if (!processes_folder(dir, sizeof dir))
    return 1;
  snprintf(save_root, sizeof save_root, "%s/save", dir);
  const int status = processes_run(dir, "said", starfall_guest_main, &said);
  printf("%s", said ? said : "");
  free(said);
  if (status != 0)
    printf("the game ended with %d\n", status);
  ok = status == 0 && print_highscore(dir);
  if (ok) {
    starfall_title_only = 1;
    uint8_t *with = title(dir, "save"), *without = title(dir, "empty");
    ok = with && without && compare(with, without);
    free(with);
    free(without);
  }
  if (!processes_clean(dir)) {
    printf("%s is not empty\n", dir);
    ok = 0;
  }
  return !ok;
}
