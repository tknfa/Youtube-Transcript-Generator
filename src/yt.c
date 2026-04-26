#include "yt.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

struct StrBuf {
  char *data;
  size_t len;
  size_t cap;
};

static int sb_init(struct StrBuf *sb, size_t cap) {
  if (!sb) {
    return 1;
  }
  if (cap < 64) {
    cap = 64;
  }
  sb->data = malloc(cap);
  if (!sb->data) {
    return 1;
  }
  sb->len = 0;
  sb->cap = cap;
  sb->data[0] = '\0';
  return 0;
}

static void sb_free(struct StrBuf *sb) {
  if (!sb) {
    return;
  }
  free(sb->data);
  sb->data = NULL;
  sb->len = 0;
  sb->cap = 0;
}

static int sb_ensure(struct StrBuf *sb, size_t add) {
  size_t needed;
  size_t new_cap;
  char *ptr;

  if (!sb) {
    return 1;
  }

  needed = sb->len + add + 1;
  if (needed <= sb->cap) {
    return 0;
  }

  new_cap = sb->cap * 2;
  while (new_cap < needed) {
    new_cap *= 2;
  }

  ptr = realloc(sb->data, new_cap);
  if (!ptr) {
    return 1;
  }

  sb->data = ptr;
  sb->cap = new_cap;
  return 0;
}

static int sb_append_char(struct StrBuf *sb, char c) {
  if (sb_ensure(sb, 1) != 0) {
    return 1;
  }
  sb->data[sb->len++] = c;
  sb->data[sb->len] = '\0';
  return 0;
}

static int sb_append_str(struct StrBuf *sb, const char *s) {
  size_t n;

  if (!sb || !s) {
    return 1;
  }

  n = strlen(s);
  if (sb_ensure(sb, n) != 0) {
    return 1;
  }
  memcpy(sb->data + sb->len, s, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
  return 0;
}

static int sb_append_utf8(struct StrBuf *sb, unsigned int cp) {
  if (cp <= 0x7F) {
    return sb_append_char(sb, (char)cp);
  }
  if (cp <= 0x7FF) {
    if (sb_ensure(sb, 2) != 0) {
      return 1;
    }
    sb->data[sb->len++] = (char)(0xC0 | (cp >> 6));
    sb->data[sb->len++] = (char)(0x80 | (cp & 0x3F));
    sb->data[sb->len] = '\0';
    return 0;
  }
  if (cp <= 0xFFFF) {
    if (sb_ensure(sb, 3) != 0) {
      return 1;
    }
    sb->data[sb->len++] = (char)(0xE0 | (cp >> 12));
    sb->data[sb->len++] = (char)(0x80 | ((cp >> 6) & 0x3F));
    sb->data[sb->len++] = (char)(0x80 | (cp & 0x3F));
    sb->data[sb->len] = '\0';
    return 0;
  }
  if (sb_ensure(sb, 4) != 0) {
    return 1;
  }
  sb->data[sb->len++] = (char)(0xF0 | (cp >> 18));
  sb->data[sb->len++] = (char)(0x80 | ((cp >> 12) & 0x3F));
  sb->data[sb->len++] = (char)(0x80 | ((cp >> 6) & 0x3F));
  sb->data[sb->len++] = (char)(0x80 | (cp & 0x3F));
  sb->data[sb->len] = '\0';
  return 0;
}

static char *sb_take(struct StrBuf *sb) {
  char *data;

  if (!sb) {
    return NULL;
  }

  data = sb->data;
  sb->data = NULL;
  sb->len = 0;
  sb->cap = 0;
  return data;
}

static char *dup_range(const char *start, const char *end) {
  size_t len;
  char *out;

  if (!start || !end || end < start) {
    return NULL;
  }

  len = (size_t)(end - start);
  out = malloc(len + 1);
  if (!out) {
    return NULL;
  }
  memcpy(out, start, len);
  out[len] = '\0';
  return out;
}

static int is_id_char(char c) {
  return isalnum((unsigned char)c) || c == '-' || c == '_';
}

char *yt_extract_video_id(const char *input) {
  const char *s;
  const char *e;
  const char *p;
  size_t len;

  if (!input) {
    return NULL;
  }

  s = input;
  while (*s && isspace((unsigned char)*s)) {
    s++;
  }

  e = s + strlen(s);
  while (e > s && isspace((unsigned char)*(e - 1))) {
    e--;
  }

  len = (size_t)(e - s);
  if (len == 11) {
    size_t i;
    int ok = 1;
    for (i = 0; i < len; i++) {
      if (!is_id_char(s[i])) {
        ok = 0;
        break;
      }
    }
    if (ok) {
      return dup_range(s, e);
    }
  }

  p = strstr(s, "v=");
  if (p) {
    const char *end;
    p += 2;
    end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  p = strstr(s, "youtu.be/");
  if (p) {
    const char *end;
    p += strlen("youtu.be/");
    end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  p = strstr(s, "/shorts/");
  if (p) {
    const char *end;
    p += strlen("/shorts/");
    end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  p = strstr(s, "/embed/");
  if (p) {
    const char *end;
    p += strlen("/embed/");
    end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  return NULL;
}

static void set_err(char **err_msg, const char *msg) {
  size_t len;
  char *out;

  if (!err_msg || !msg) {
    return;
  }

  len = strlen(msg);
  out = malloc(len + 1);
  if (!out) {
    return;
  }
  memcpy(out, msg, len + 1);
  *err_msg = out;
}

static int hex_val(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return 10 + (c - 'a');
  }
  if (c >= 'A' && c <= 'F') {
    return 10 + (c - 'A');
  }
  return -1;
}

static char *json_unescape(const char *s, size_t len) {
  struct StrBuf out;
  size_t i;

  if (!s) {
    return NULL;
  }

  if (sb_init(&out, len + 1) != 0) {
    return NULL;
  }

  for (i = 0; i < len; i++) {
    char c = s[i];
    if (c != '\\' || i + 1 >= len) {
      sb_append_char(&out, c);
      continue;
    }

    c = s[++i];
    switch (c) {
      case '"':
        sb_append_char(&out, '"');
        break;
      case '\\':
        sb_append_char(&out, '\\');
        break;
      case '/':
        sb_append_char(&out, '/');
        break;
      case 'b':
        sb_append_char(&out, '\b');
        break;
      case 'f':
        sb_append_char(&out, '\f');
        break;
      case 'n':
        sb_append_char(&out, '\n');
        break;
      case 'r':
        sb_append_char(&out, '\r');
        break;
      case 't':
        sb_append_char(&out, '\t');
        break;
      case 'u': {
        int h1;
        int h2;
        int h3;
        int h4;
        unsigned int cp;
        if (i + 4 >= len) {
          sb_append_char(&out, 'u');
          break;
        }
        h1 = hex_val(s[i + 1]);
        h2 = hex_val(s[i + 2]);
        h3 = hex_val(s[i + 3]);
        h4 = hex_val(s[i + 4]);
        if (h1 < 0 || h2 < 0 || h3 < 0 || h4 < 0) {
          sb_append_char(&out, 'u');
          break;
        }
        cp = (unsigned int)((h1 << 12) | (h2 << 8) | (h3 << 4) | h4);
        sb_append_utf8(&out, cp);
        i += 4;
        break;
      }
      default:
        sb_append_char(&out, c);
        break;
    }
  }

  return sb_take(&out);
}

static char *html_entity_decode(const char *s) {
  struct StrBuf out;
  size_t len;
  size_t i;

  if (!s) {
    return NULL;
  }

  if (sb_init(&out, strlen(s) + 1) != 0) {
    return NULL;
  }

  len = strlen(s);
  for (i = 0; i < len; i++) {
    if (s[i] != '&') {
      sb_append_char(&out, s[i]);
      continue;
    }

    {
      size_t semi = i + 1;
      size_t ent_len;
      char ent[16];

      while (semi < len && semi - i <= 12 && s[semi] != ';') {
        semi++;
      }
      if (semi >= len || s[semi] != ';') {
        sb_append_char(&out, s[i]);
        continue;
      }

      ent_len = semi - i - 1;
      if (ent_len == 0 || ent_len >= sizeof(ent)) {
        sb_append_char(&out, s[i]);
        continue;
      }

      memcpy(ent, s + i + 1, ent_len);
      ent[ent_len] = '\0';

      if (strcmp(ent, "amp") == 0) {
        sb_append_char(&out, '&');
      } else if (strcmp(ent, "quot") == 0) {
        sb_append_char(&out, '"');
      } else if (strcmp(ent, "apos") == 0) {
        sb_append_char(&out, '\'');
      } else if (strcmp(ent, "lt") == 0) {
        sb_append_char(&out, '<');
      } else if (strcmp(ent, "gt") == 0) {
        sb_append_char(&out, '>');
      } else if (ent[0] == '#') {
        unsigned int cp = 0;
        size_t k;
        if (ent[1] == 'x' || ent[1] == 'X') {
          for (k = 2; k < ent_len; k++) {
            int hv = hex_val(ent[k]);
            if (hv < 0) {
              cp = 0;
              break;
            }
            cp = (cp << 4) | (unsigned int)hv;
          }
        } else {
          for (k = 1; k < ent_len; k++) {
            if (!isdigit((unsigned char)ent[k])) {
              cp = 0;
              break;
            }
            cp = (cp * 10) + (unsigned int)(ent[k] - '0');
          }
        }
        if (cp > 0) {
          sb_append_utf8(&out, cp);
        }
      } else {
        sb_append_char(&out, s[i]);
        continue;
      }

      i = semi;
    }
  }

  return sb_take(&out);
}

static char *strip_tags(const char *s) {
  struct StrBuf out;
  const char *p;
  int in_tag = 0;

  if (!s) {
    return NULL;
  }

  if (sb_init(&out, strlen(s) + 1) != 0) {
    return NULL;
  }

  for (p = s; *p; p++) {
    if (*p == '<') {
      in_tag = 1;
      continue;
    }
    if (*p == '>') {
      in_tag = 0;
      continue;
    }
    if (!in_tag) {
      sb_append_char(&out, *p);
    }
  }

  return sb_take(&out);
}

static char *collapse_whitespace(const char *s) {
  struct StrBuf out;
  const char *p;
  int in_space = 1;

  if (!s) {
    return NULL;
  }

  if (sb_init(&out, strlen(s) + 1) != 0) {
    return NULL;
  }

  for (p = s; *p; p++) {
    if (isspace((unsigned char)*p)) {
      if (!in_space) {
        sb_append_char(&out, ' ');
        in_space = 1;
      }
    } else {
      sb_append_char(&out, *p);
      in_space = 0;
    }
  }

  if (out.len > 0 && out.data[out.len - 1] == ' ') {
    out.data[out.len - 1] = '\0';
    out.len--;
  }

  return sb_take(&out);
}

static char *normalize_snippet_text(const char *text) {
  char *decoded;
  char *stripped;
  char *collapsed;

  if (!text) {
    return NULL;
  }

  decoded = html_entity_decode(text);
  stripped = strip_tags(decoded ? decoded : text);
  collapsed = collapse_whitespace(stripped ? stripped : text);

  free(decoded);
  free(stripped);
  return collapsed;
}

static char *extract_text_from_json3(const char *json) {
  struct StrBuf out;
  const char *p;

  if (!json) {
    return NULL;
  }

  if (sb_init(&out, strlen(json) + 1) != 0) {
    return NULL;
  }

  p = json;
  while ((p = strstr(p, "\"utf8\"")) != NULL) {
    const char *q = p + strlen("\"utf8\"");
    const char *val_start;
    int esc = 0;
    char *decoded;
    char *normalized;

    while (*q && *q != ':') {
      q++;
    }
    if (*q != ':') {
      break;
    }

    q++;
    while (*q && isspace((unsigned char)*q)) {
      q++;
    }
    if (*q != '"') {
      p = q;
      continue;
    }
    q++;
    val_start = q;

    for (; *q; q++) {
      if (esc) {
        esc = 0;
        continue;
      }
      if (*q == '\\') {
        esc = 1;
        continue;
      }
      if (*q == '"') {
        break;
      }
    }
    if (*q != '"') {
      break;
    }

    decoded = json_unescape(val_start, (size_t)(q - val_start));
    normalized = normalize_snippet_text(decoded ? decoded : "");
    if (normalized && normalized[0] != '\0') {
      if (out.len > 0) {
        sb_append_char(&out, ' ');
      }
      sb_append_str(&out, normalized);
    }

    free(decoded);
    free(normalized);
    p = q + 1;
  }

  {
    char *collapsed = collapse_whitespace(out.data);
    sb_free(&out);
    return collapsed;
  }
}

static int line_is_timestamp(const char *line) {
  return strstr(line, "-->") != NULL;
}

static int line_is_sequence_number(const char *line) {
  const char *p = line;
  if (!line || !*line) {
    return 0;
  }
  while (*p) {
    if (!isdigit((unsigned char)*p)) {
      return 0;
    }
    p++;
  }
  return 1;
}

static char *extract_text_from_vtt(const char *vtt) {
  struct StrBuf out;
  const char *p;

  if (!vtt) {
    return NULL;
  }

  if (sb_init(&out, strlen(vtt) + 1) != 0) {
    return NULL;
  }

  p = vtt;
  while (*p) {
    const char *line_end = p;
    char *line;
    char *normalized;

    while (*line_end && *line_end != '\n') {
      line_end++;
    }

    line = dup_range(p, line_end);
    if (!line) {
      sb_free(&out);
      return NULL;
    }

    while (*line && (line[strlen(line) - 1] == '\r' || line[strlen(line) - 1] == '\n')) {
      line[strlen(line) - 1] = '\0';
    }

    if (line[0] != '\0' &&
        strcmp(line, "WEBVTT") != 0 &&
        strncmp(line, "Kind:", 5) != 0 &&
        strncmp(line, "Language:", 9) != 0 &&
        strncmp(line, "NOTE", 4) != 0 &&
        !line_is_timestamp(line) &&
        !line_is_sequence_number(line)) {
      normalized = normalize_snippet_text(line);
      if (normalized && normalized[0] != '\0') {
        if (out.len > 0) {
          sb_append_char(&out, ' ');
        }
        sb_append_str(&out, normalized);
      }
      free(normalized);
    }

    free(line);
    p = *line_end == '\n' ? line_end + 1 : line_end;
  }

  {
    char *collapsed = collapse_whitespace(out.data);
    sb_free(&out);
    return collapsed;
  }
}

static char *read_text_file(const char *path) {
  FILE *fp;
  struct StrBuf out;
  char buffer[4096];

  if (!path) {
    return NULL;
  }

  fp = fopen(path, "rb");
  if (!fp) {
    return NULL;
  }

  if (sb_init(&out, 4096) != 0) {
    fclose(fp);
    return NULL;
  }

  while (!feof(fp)) {
    size_t n = fread(buffer, 1, sizeof(buffer), fp);
    if (n > 0) {
      if (sb_ensure(&out, n) != 0) {
        sb_free(&out);
        fclose(fp);
        return NULL;
      }
      memcpy(out.data + out.len, buffer, n);
      out.len += n;
      out.data[out.len] = '\0';
    }
    if (ferror(fp)) {
      sb_free(&out);
      fclose(fp);
      return NULL;
    }
  }

  fclose(fp);
  return sb_take(&out);
}

static int has_suffix(const char *name, const char *suffix) {
  size_t name_len;
  size_t suffix_len;

  if (!name || !suffix) {
    return 0;
  }

  name_len = strlen(name);
  suffix_len = strlen(suffix);
  if (suffix_len > name_len) {
    return 0;
  }

  return strcmp(name + name_len - suffix_len, suffix) == 0;
}

static char *join_path(const char *dir, const char *name) {
  size_t dir_len;
  size_t name_len;
  char *path;

  if (!dir || !name) {
    return NULL;
  }

  dir_len = strlen(dir);
  name_len = strlen(name);
  path = malloc(dir_len + name_len + 2);
  if (!path) {
    return NULL;
  }

  memcpy(path, dir, dir_len);
  path[dir_len] = '/';
  memcpy(path + dir_len + 1, name, name_len + 1);
  return path;
}

static char *find_subtitle_file(const char *dir) {
  DIR *dp;
  struct dirent *entry;
  char *fallback = NULL;

  if (!dir) {
    return NULL;
  }

  dp = opendir(dir);
  if (!dp) {
    return NULL;
  }

  while ((entry = readdir(dp)) != NULL) {
    if (entry->d_name[0] == '.') {
      continue;
    }
    if (has_suffix(entry->d_name, ".json3")) {
      char *path = join_path(dir, entry->d_name);
      closedir(dp);
      free(fallback);
      return path;
    }
    if (!fallback &&
        (has_suffix(entry->d_name, ".vtt") || has_suffix(entry->d_name, ".srt"))) {
      fallback = join_path(dir, entry->d_name);
    }
  }

  closedir(dp);
  return fallback;
}

static void cleanup_temp_dir(const char *dir) {
  DIR *dp;
  struct dirent *entry;

  if (!dir) {
    return;
  }

  dp = opendir(dir);
  if (!dp) {
    return;
  }

  while ((entry = readdir(dp)) != NULL) {
    char *path;
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
      continue;
    }
    path = join_path(dir, entry->d_name);
    if (path) {
      unlink(path);
      free(path);
    }
  }

  closedir(dp);
  rmdir(dir);
}

static const char *yt_dlp_binary(void) {
  if (access("/opt/homebrew/bin/yt-dlp", X_OK) == 0) {
    return "/opt/homebrew/bin/yt-dlp";
  }
  if (access("/usr/local/bin/yt-dlp", X_OK) == 0) {
    return "/usr/local/bin/yt-dlp";
  }
  return "yt-dlp";
}

static char *shell_escape(const char *s) {
  struct StrBuf out;
  const char *p;

  if (!s) {
    return NULL;
  }

  if (sb_init(&out, strlen(s) * 4 + 3) != 0) {
    return NULL;
  }

  sb_append_char(&out, '\'');
  for (p = s; *p; p++) {
    if (*p == '\'') {
      sb_append_str(&out, "'\\''");
    } else {
      sb_append_char(&out, *p);
    }
  }
  sb_append_char(&out, '\'');
  return sb_take(&out);
}

static char *read_command_output(FILE *pipe) {
  struct StrBuf out;
  char buffer[1024];

  if (!pipe) {
    return NULL;
  }

  if (sb_init(&out, 1024) != 0) {
    return NULL;
  }

  while (fgets(buffer, sizeof(buffer), pipe) != NULL) {
    sb_append_str(&out, buffer);
  }

  return sb_take(&out);
}

static char *last_nonempty_line(const char *text) {
  const char *p;
  const char *line_start = NULL;
  const char *line_end = NULL;

  if (!text) {
    return NULL;
  }

  p = text + strlen(text);
  while (p > text) {
    const char *start = p;
    while (start > text && start[-1] != '\n') {
      start--;
    }
    if (p > start) {
      const char *trim_end = p;
      while (trim_end > start && (trim_end[-1] == '\n' || trim_end[-1] == '\r')) {
        trim_end--;
      }
      while (trim_end > start && isspace((unsigned char)trim_end[-1])) {
        trim_end--;
      }
      if (trim_end > start) {
        line_start = start;
        line_end = trim_end;
        break;
      }
    }
    if (start == text) {
      break;
    }
    p = start - 1;
  }

  if (!line_start || !line_end) {
    return NULL;
  }
  return dup_range(line_start, line_end);
}

static char *build_lang_spec(const char *lang) {
  const char *chosen = lang && lang[0] != '\0' ? lang : "en";
  size_t len = strlen(chosen);
  char *spec = malloc(len + 1);

  if (!spec) {
    return NULL;
  }

  memcpy(spec, chosen, len + 1);
  return spec;
}

char *yt_fetch_transcript(const char *video_id, const char *lang, char **err_msg) {
  char dir_template[] = "/tmp/ytx.XXXXXX";
  char watch_url[256];
  const char *bin = yt_dlp_binary();
  char *lang_spec = NULL;
  char *escaped_bin = NULL;
  char *escaped_langs = NULL;
  char *escaped_output = NULL;
  char *escaped_url = NULL;
  char *command = NULL;
  FILE *pipe = NULL;
  char *output = NULL;
  char *subtitle_path = NULL;
  char *subtitle_text = NULL;
  char *transcript = NULL;
  char *last_line = NULL;
  char *tmpdir;
  int status;
  size_t cmd_len;

  if (!video_id) {
    set_err(err_msg, "Missing video id.");
    return NULL;
  }

  tmpdir = mkdtemp(dir_template);
  if (!tmpdir) {
    set_err(err_msg, "Failed to create a temporary directory.");
    return NULL;
  }

  snprintf(watch_url, sizeof(watch_url), "https://www.youtube.com/watch?v=%s", video_id);

  lang_spec = build_lang_spec(lang);
  escaped_bin = shell_escape(bin);
  escaped_langs = shell_escape(lang_spec ? lang_spec : "en");

  {
    char output_template[512];
    snprintf(output_template, sizeof(output_template), "%s/%%(id)s", tmpdir);
    escaped_output = shell_escape(output_template);
  }

  escaped_url = shell_escape(watch_url);

  if (!lang_spec || !escaped_bin || !escaped_langs || !escaped_output || !escaped_url) {
    set_err(err_msg, "Failed to prepare yt-dlp arguments.");
    goto cleanup;
  }

  cmd_len = strlen(escaped_bin) + strlen(escaped_langs) + strlen(escaped_output) +
            strlen(escaped_url) + 256;
  command = malloc(cmd_len);
  if (!command) {
    set_err(err_msg, "Failed to allocate the yt-dlp command.");
    goto cleanup;
  }

  snprintf(command,
           cmd_len,
           "%s --skip-download --write-subs --write-auto-subs "
           "--sub-langs %s --sub-format 'json3/vtt/best' --no-progress "
           "--output %s %s 2>&1",
           escaped_bin,
           escaped_langs,
           escaped_output,
           escaped_url);

  pipe = popen(command, "r");
  if (!pipe) {
    set_err(err_msg, "Failed to launch yt-dlp.");
    goto cleanup;
  }

  output = read_command_output(pipe);
  status = pclose(pipe);
  pipe = NULL;

  if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    last_line = last_nonempty_line(output);
    if (last_line && strstr(last_line, "no subtitles") != NULL) {
      set_err(err_msg, "No subtitles were available for this video.");
    } else if (last_line && strstr(last_line, "Sign in") != NULL) {
      set_err(err_msg, "yt-dlp could not access the subtitles for this video.");
    } else if (last_line) {
      set_err(err_msg, last_line);
    } else {
      set_err(err_msg, "yt-dlp failed to download subtitles.");
    }
    goto cleanup;
  }

  subtitle_path = find_subtitle_file(tmpdir);
  if (!subtitle_path) {
    set_err(err_msg, "yt-dlp did not produce a subtitle file for this video.");
    goto cleanup;
  }

  subtitle_text = read_text_file(subtitle_path);
  if (!subtitle_text) {
    set_err(err_msg, "Failed to read the subtitle file produced by yt-dlp.");
    goto cleanup;
  }

  if (has_suffix(subtitle_path, ".json3")) {
    transcript = extract_text_from_json3(subtitle_text);
  } else {
    transcript = extract_text_from_vtt(subtitle_text);
  }

  if (!transcript || transcript[0] == '\0') {
    free(transcript);
    transcript = NULL;
    set_err(err_msg, "Subtitle file was downloaded, but no plain-text transcript could be parsed.");
  }

cleanup:
  if (pipe) {
    pclose(pipe);
  }
  cleanup_temp_dir(tmpdir);
  free(lang_spec);
  free(escaped_bin);
  free(escaped_langs);
  free(escaped_output);
  free(escaped_url);
  free(command);
  free(output);
  free(subtitle_path);
  free(subtitle_text);
  free(last_line);
  return transcript;
}
