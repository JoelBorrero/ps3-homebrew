/* tiny.h: the minimal runtime of the translator's C test programs (written for this project; see
 * docs/translator.md). No C library: tiny.c gives _start, the write and exit system calls, line-buffered printing
 * and the four memory functions GCC may call. */
#ifndef TINY_H
#define TINY_H

#include <stddef.h>
#include <stdint.h>

/* Printing appends to a line buffer, which is written with one write system call at each newline (or when full). */
void print_str(const char *s);
void print_u64(uint64_t v);  /* decimal */
void print_hex(uint64_t v);  /* 16 hex digits */
void print_nl(void);

/* Flushes the line buffer and ends the program with exit_group(code). */
_Noreturn void tiny_exit(int code);

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);

int main(void);

#endif
