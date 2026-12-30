/* What ports/libdragon/libdragon.h needs of SDL2 to compile (ticket 060). The host lane has no SDL, and this test draws nothing. */
#ifndef HYDRA_RULES_SDL_H
#define HYDRA_RULES_SDL_H

typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_Renderer SDL_Renderer;

#endif
