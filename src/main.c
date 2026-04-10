#include "clip.h"
#include "yt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

static void print_usage(const char *prog) {
  fprintf(stderr,
          "Usage: %s [--lang <code>] [--copy|--no-copy] [url]\n"
          "\n"
          "If no URL is provided, you'll be prompted to paste one.\n",
          prog);
}

static char *read_line(FILE *in) {
  char *line = NULL;
  size_t cap = 0;
  ssize_t n = getline(&line, &cap, in);
  if (n <= 0) {
    free(line);
    return NULL;
  }
  line[strcspn(line, "\r\n")] = '\0';
  return line;
}

int main(int argc, char **argv) {
  const char *lang = NULL;
  int copy_mode = -1; // -1 prompt, 0 no, 1 yes
  const char *url_arg = NULL;

  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
      print_usage(argv[0]);
      return 0;
    }
    if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
      lang = argv[++i];
      continue;
    }
    if (strcmp(argv[i], "--copy") == 0) {
      copy_mode = 1;
      continue;
    }
    if (strcmp(argv[i], "--no-copy") == 0) {
      copy_mode = 0;
      continue;
    }
    if (argv[i][0] == '-') {
      fprintf(stderr, "Unknown option: %s\n", argv[i]);
      print_usage(argv[0]);
      return 1;
    }
    url_arg = argv[i];
  }

  char *url = NULL;
  if (url_arg) {
    url = strdup(url_arg);
  } else {
    fprintf(stderr, "Paste YouTube URL: ");
    url = read_line(stdin);
  }

  if (!url || url[0] == '\0') {
    fprintf(stderr, "No URL provided.\n");
    free(url);
    return 1;
  }

  char *video_id = yt_extract_video_id(url);
  if (!video_id) {
    fprintf(stderr, "Could not extract a video id from that URL.\n");
    free(url);
    return 1;
  }

  char *err_msg = NULL;
  char *transcript = yt_fetch_transcript(video_id, lang, &err_msg);
  if (!transcript) {
    fprintf(stderr, "%s\n", err_msg ? err_msg : "Failed to fetch transcript.");
    free(err_msg);
    free(video_id);
    free(url);
    return 1;
  }

  printf("%s\n", transcript);

  int do_copy = copy_mode;
  if (do_copy == -1) {
    fprintf(stderr, "Copy to clipboard? [y/N]: ");
    char *answer = read_line(stdin);
    if (answer && (answer[0] == 'y' || answer[0] == 'Y')) {
      do_copy = 1;
    } else {
      do_copy = 0;
    }
    free(answer);
  }

  if (do_copy == 1) {
    if (clip_copy(transcript) != 0) {
      fprintf(stderr, "Failed to copy to clipboard.\n");
    } else {
      fprintf(stderr, "Copied to clipboard.\n");
    }
  }

  free(transcript);
  free(err_msg);
  free(video_id);
  free(url);

  return 0;
}
