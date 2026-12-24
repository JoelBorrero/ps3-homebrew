/* cheapbig: a program that loads and frees "levels" as a game does (ticket 044). Written for this project. With the heap of
 * ticket 023, 32 MiB whose freed blocks served only their own size, the second level did not fit. Each malloc is checked, and
 * what did not fit is said. It prints checksums and counts, never an address. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PICTURES 8
#define SLOTS 4096
#define CALLS 60000
#define LIVE (10u << 20)

static volatile uint32_t seed = 12345;

static uint32_t next_rand(uint32_t *s)
{
  *s = *s * 1103515245u + 12345u;
  return (*s >> 8) & 0xffffffu;
}

/* A byte in every 1,024 and the last one: a level is too large to add up byte by byte. */
static uint32_t sample(const unsigned char *p, size_t n)
{
  uint32_t sum = 0;
  size_t i;
  for (i = 0; i < n; i += 1024)
    sum = sum * 31 + p[i];
  return sum * 31 + p[n - 1];
}

/* count blocks of size bytes, all there at once, then freed. */
static void level(const char *name, unsigned count, size_t size)
{
  unsigned char *p[PICTURES];
  uint32_t sum = 0;
  unsigned i, have = 0;
  while (have < count && (p[have] = malloc(size)))
    have++;
  for (i = 0; i < have; i++)
    memset(p[i], (int)(i * 37 + 1), size);
  for (i = 0; i < have; i++)
    sum = sum * 31 + sample(p[i], size);
  for (i = 0; i < have; i++)
    free(p[i]);
  if (have < count)
    printf("%s: block %u of %u, %lu bytes, did not fit\n", name, have + 1, count, (unsigned long)size);
  else
    printf("%s: %u blocks of %lu bytes, checksum %u\n", name, count, (unsigned long)size, (unsigned)sum);
}

static uint32_t some_size(uint32_t *s)
{
  const uint32_t kind = next_rand(s) % 100;
  if (kind < 60)
    return 16 + next_rand(s) % 240;
  if (kind < 90)
    return 256 + next_rand(s) % 8000;
  if (kind < 98)
    return 8192 + next_rand(s) % 120000;
  return 200000 + next_rand(s) % 1500000;
}

/* Blocks of many sizes made and freed at random, about 10 MiB of them there at any time. */
static void mix(void)
{
  static unsigned char *p[SLOTS];
  static uint32_t size[SLOTS];
  uint32_t s = seed, live = 0, sum = 0;
  unsigned have = 0, made = 0, i;
  for (i = 0; i < CALLS; i++) {
    if (have == SLOTS || live > LIVE) {
      const unsigned k = next_rand(&s) % have;
      sum = sum * 31 + p[k][0] + p[k][size[k] - 1];
      live -= size[k];
      free(p[k]);
      have--;
      p[k] = p[have];
      size[k] = size[have];
    } else {
      const uint32_t n = some_size(&s);
      p[have] = malloc(n);
      if (!p[have]) {
        printf("mix: %u bytes did not fit, with %u bytes in %u blocks\n", (unsigned)n, (unsigned)live, have);
        break;
      }
      p[have][0] = (unsigned char)made;
      p[have][n - 1] = (unsigned char)(made >> 8);
      size[have++] = n;
      live += n;
      made++;
    }
  }
  if (i == CALLS)
    printf("mix: %u blocks made, %u bytes in %u blocks at the end, checksum %u\n", made, (unsigned)live, have, (unsigned)sum);
  while (have)
    free(p[--have]);
}

int main(void)
{
  level("menu", 7, 1280 * 720 * 4);
  level("race", 3, 1920 * 1080 * 4);
  level("music", 1, 20u << 20);
  mix();
  level("menu again", 7, 1280 * 720 * 4);
  return 0;
}
