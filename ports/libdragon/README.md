# A stand-in for libdragon's drawing (ticket 060)

Games for the Nintendo 64 draw with libdragon. The stand-in has the calls that a game in `ports/` makes, with SDL2 behind them, so that
the game's own files stay as they are. Hydra Harmonics is the first one.

- `libdragon.h`: the types and calls. `n64.c`: what they do.
- Written for this project from the games' calls and from what their pictures must show. Nothing is copied from libdragon, and its code and
  headers were not opened. A call that no game makes is not here.

| Call | What it does here |
|---|---|
| `sprite_load`, `sprite_free`, `sprite_get_pixels`, `sprite_get_palette` | a sprite is one RGBA texture, made by the build from the PNG |
| `rdpq_sprite_upload`, `rdpq_tex_upload`, `rdpq_tex_upload_sub` | remember the picture and the part of it for a tile |
| `rdpq_sprite_blit` | `SDL_RenderCopy` with part, scale and centre. One turned by 1/32 radian or more goes through `SDL_RenderCopyEx`; less cannot be seen |
| `rdpq_texture_rectangle` | copies side by side, with repeat and mirror |
| `rdpq_set_mode_fill`, `rdpq_fill_rectangle` | fill with a colour |
| the palette calls and the other modes | nothing: the palette is in the texture already, and what is clear in a picture stays clear |

- There is no depth: what is called later is in front.
- A row of a sprite without a hole is copied without blending. That looks the same and costs a quarter.
- `rdpq_triangle` is only declared. A game that calls it brings its own: Hydra Harmonics' knows that game's floor (`ports/hydra/floor.c`).
- The game sets `n64_renderer` and has two functions, `n64_read_sprite` and `n64_bad_sprite`. `n64.c` checks each file's size.
- Not here: controllers, sound, files and text. They are in `ports/hydra/main.c`. They move here when a second game needs them.
- `tests/switch-host/xlat_hydra` checks it, with the hashes of the game's pictures.
