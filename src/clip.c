#include "clip.h"

#include <stdio.h>

int clip_copy(const char *text) {
  if (!text) {
    return 1;
  }

  FILE *pipe = popen("pbcopy", "w");
  if (!pipe) {
    return 1;
  }

  fputs(text, pipe);
  int rc = pclose(pipe);
  return rc == 0 ? 0 : 1;
}
