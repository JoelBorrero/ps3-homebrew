/* What main.c gives to the files that have nothing of the game in them: sound.c, text.c (ticket 063). pads.c and match.c need nothing. */
#ifndef MALLARD_MAIN_H
#define MALLARD_MAIN_H

#include <SDL.h>
#include <stddef.h>
#include <stdint.h>

extern SDL_Renderer *ren;

/* Ends the program with a message on the TTY. */
void fail(const char *what, const char *name);
/* romfs:/<dir>/<name><ext>. Never NULL: the program ends instead. */
uint8_t *read_file(const char *dir, const char *name, const char *ext, size_t *size);
SDL_Texture *texture(int access, int w, int h, SDL_BlendMode blend);

#endif
