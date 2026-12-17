/* cmem: memory work in compiled C (translator test, written for this project; see docs/translator.md). A byte-wise
 * CRC-32, string reversal and comparison, a struct array sorted by key, a linked list in a static pool, and
 * memset/memcpy/memmove with overlapping ranges. */
#include "tiny.h"

static void show(const char *label, uint64_t v)
{
  print_str(label);
  print_str(" ");
  print_hex(v);
  print_nl();
}

/* CRC-32 (IEEE 802.3, reflected, polynomial 0xedb88320), one bit at a time. */
__attribute__((noinline)) static uint32_t crc32(const unsigned char *p, size_t n)
{
  uint32_t crc = 0xffffffffu;
  int k;
  while (n--) {
    crc ^= *p++;
    for (k = 0; k < 8; k++)
      crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

static size_t str_len(const char *s)
{
  size_t n = 0;
  while (s[n])
    n++;
  return n;
}

__attribute__((noinline)) static void str_reverse(char *s)
{
  size_t i, n = str_len(s);
  for (i = 0; i < n / 2; i++) {
    char t = s[i];
    s[i] = s[n - 1 - i];
    s[n - 1 - i] = t;
  }
}

__attribute__((noinline)) static int str_cmp(const char *a, const char *b)
{
  while (*a && *a == *b) {
    a++;
    b++;
  }
  return (unsigned char)*a - (unsigned char)*b;
}

struct rec {
  uint16_t key;
  int8_t delta;
  uint32_t value;
  char name[5];
};

__attribute__((noinline)) static void sort_recs(struct rec *r, int n)
{
  int i, j;
  for (i = 1; i < n; i++) {
    struct rec t = r[i];
    for (j = i - 1; j >= 0 && r[j].key > t.key; j--)
      r[j + 1] = r[j];
    r[j + 1] = t;
  }
}

struct node {
  uint32_t value;
  struct node *next;
};

static struct node pool[32];
static int pool_used;

static struct node *push_sorted(struct node *head, uint32_t value)
{
  struct node *n = &pool[pool_used++], **link = &head;
  n->value = value;
  while (*link && (*link)->value < value)
    link = &(*link)->next;
  n->next = *link;
  *link = n;
  return head;
}

static unsigned char buf[96];

static void show_buf(const char *label, int from, int count)
{
  int i;
  print_str(label);
  for (i = from; i < from + count; i++) {
    print_str(" ");
    print_hex(buf[i]);
  }
  print_nl();
}

int main(void)
{
  static const char text[] = "Kart racers on a split screen, four players, one console.";
  char s[64];
  struct rec recs[9];
  struct node *head = 0, *n;
  uint32_t x = 7;
  int i;

  show("crc32 text", crc32((const unsigned char *)text, sizeof text - 1));
  show("crc32 123456789", crc32((const unsigned char *)"123456789", 9));
  show("crc32 empty", crc32((const unsigned char *)"", 0));

  memcpy(s, text, sizeof text);
  str_reverse(s);
  print_str(s);
  print_nl();
  str_reverse(s);
  show("cmp same", (uint64_t)(int64_t)str_cmp(s, text));
  s[5] = 'X';
  show("cmp less", (uint64_t)(int64_t)str_cmp(s, text));
  show("cmp more", (uint64_t)(int64_t)str_cmp(text, s));
  show("cmp prefix", (uint64_t)(int64_t)str_cmp("Kart", text));
  show("memcmp", (uint64_t)(int64_t)memcmp(s, text, 5));

  for (i = 0; i < 9; i++) {
    x = x * 2654435761u + 1u;
    recs[i].key = (uint16_t)(x >> 20);
    recs[i].delta = (int8_t)(x >> 8);
    recs[i].value = x;
    recs[i].name[0] = (char)('a' + i);
    recs[i].name[1] = (char)('A' + (x & 15));
    recs[i].name[2] = 0;
  }
  sort_recs(recs, 9);
  for (i = 0; i < 9; i++) {
    print_str("rec ");
    print_str(recs[i].name);
    print_str(" ");
    print_u64(recs[i].key);
    print_str(" ");
    print_hex((uint64_t)(int64_t)recs[i].delta);
    print_str(" ");
    print_hex(recs[i].value);
    print_nl();
  }

  for (i = 0; i < 20; i++) {
    x = x * 1664525u + 1013904223u;
    head = push_sorted(head, x % 1000);
  }
  print_str("list");
  for (n = head; n; n = n->next) {
    print_str(" ");
    print_u64(n->value);
  }
  print_nl();

  for (i = 0; i < 96; i++)
    buf[i] = (unsigned char)(i * 37 + 11);
  memset(buf + 3, 0xa5, 7);
  show_buf("memset", 0, 12);
  memmove(buf + 20, buf + 16, 24);
  show_buf("memmove up", 16, 16);
  memmove(buf + 50, buf + 57, 20);
  show_buf("memmove down", 48, 16);
  memcpy(buf + 80, buf + 1, 15);
  show_buf("memcpy", 78, 18);
  memmove(buf + 5, buf + 5, 10);
  show("crc32 buf", crc32(buf, sizeof buf));
  return 0;
}
