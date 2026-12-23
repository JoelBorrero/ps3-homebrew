/* Runs a translated program in processes of its own, with a folder for what it saves (ticket 041), written for this
 * project. Shared by tests/switch-host/xlat_sdlsave/main.c and tests/switch-host/xlat_starfall_boss/main.c, which
 * define _XOPEN_SOURCE before the first system header. */
#ifndef XLAT_SDLSAVE_PROCESSES_H
#define XLAT_SDLSAVE_PROCESSES_H

#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Makes an empty folder under $TMPDIR, or /tmp, and writes its name. 0 when it could not. */
static int processes_folder(char *dir, size_t room)
{
  const char *tmp = getenv("TMPDIR");
  if (snprintf(dir, room, "%s/xlat_saves.XXXXXX", tmp && *tmp ? tmp : "/tmp") >= (int)room || !mkdtemp(dir)) {
    printf("cannot make a temporary folder\n");
    return 0;
  }
  return 1;
}

/* A file's bytes and a 0 after them, malloced; NULL when it is not there. */
static char *processes_read(const char *name, size_t *size)
{
  uint8_t *data;
  uint32_t n;
  if (romfs_load("", name, &data, &n) != 1)
    return NULL;
  char *text = realloc(data, (size_t)n + 1);
  text[n] = 0;
  if (size)
    *size = n;
  return text;
}

/* Runs fn in a child process with its output going to <dir>/<name>, and gives that output. Its exit status, or -1. */
static int processes_run(const char *dir, const char *name, int (*fn)(void), char **output)
{
  char file[700];
  int status;
  snprintf(file, sizeof file, "%s/%s", dir, name);
  fflush(NULL);
  const pid_t pid = fork();
  if (pid == 0) {
    const int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || dup2(fd, 1) < 0 || dup2(fd, 2) < 0)
      _exit(127);
    exit(fn());
  }
  const int rc = pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  *output = processes_read(file, NULL);
  return *output ? rc : -1;
}

static int processes_delete(const char *name, const struct stat *s, int kind, struct FTW *at)
{
  (void)s;
  (void)kind;
  (void)at;
  return remove(name);
}

/* Deletes the folder with all that is in it. 0 when something is left. */
static int processes_clean(const char *dir)
{
  return nftw(dir, processes_delete, 8, FTW_DEPTH | FTW_PHYS) == 0;
}

#endif
