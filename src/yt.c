#include "yt.h"

#include "http.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define USER_AGENT "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0 Safari/537.36"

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
  if (!sb) {
    return 1;
  }
  size_t needed = sb->len + add + 1;
  if (needed <= sb->cap) {
    return 0;
  }
  size_t new_cap = sb->cap * 2;
  while (new_cap < needed) {
    new_cap *= 2;
  }
  char *ptr = realloc(sb->data, new_cap);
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
  if (!s) {
    return 1;
  }
  size_t n = strlen(s);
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
  } else if (cp <= 0x7FF) {
    if (sb_ensure(sb, 2) != 0) {
      return 1;
    }
    sb->data[sb->len++] = (char)(0xC0 | (cp >> 6));
    sb->data[sb->len++] = (char)(0x80 | (cp & 0x3F));
    sb->data[sb->len] = '\0';
    return 0;
  } else if (cp <= 0xFFFF) {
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

static char *dup_range(const char *start, const char *end) {
  if (!start || !end || end < start) {
    return NULL;
  }
  size_t len = (size_t)(end - start);
  char *out = malloc(len + 1);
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
  if (!input) {
    return NULL;
  }

  const char *s = input;
  while (*s && isspace((unsigned char)*s)) {
    s++;
  }
  const char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)*(e - 1))) {
    e--;
  }

  size_t len = (size_t)(e - s);
  if (len == 11) {
    int ok = 1;
    for (size_t i = 0; i < len; i++) {
      if (!is_id_char(s[i])) {
        ok = 0;
        break;
      }
    }
    if (ok) {
      return dup_range(s, e);
    }
  }

  const char *p = strstr(s, "v=");
  if (p) {
    p += 2;
    const char *end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  p = strstr(s, "youtu.be/");
  if (p) {
    p += strlen("youtu.be/");
    const char *end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  p = strstr(s, "/shorts/");
  if (p) {
    p += strlen("/shorts/");
    const char *end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  p = strstr(s, "/embed/");
  if (p) {
    p += strlen("/embed/");
    const char *end = p;
    while (end < e && is_id_char(*end)) {
      end++;
    }
    if (end > p) {
      return dup_range(p, end);
    }
  }

  return NULL;
}

static const char *find_matching_brace(const char *start) {
  if (!start || *start != '{') {
    return NULL;
  }
  int depth = 0;
  int in_str = 0;
  int esc = 0;

  for (const char *p = start; *p; p++) {
    char c = *p;
    if (in_str) {
      if (esc) {
        esc = 0;
      } else if (c == '\\') {
        esc = 1;
      } else if (c == '"') {
        in_str = 0;
      }
      continue;
    }

    if (c == '"') {
      in_str = 1;
      continue;
    }

    if (c == '{') {
      depth++;
    } else if (c == '}') {
      depth--;
      if (depth == 0) {
        return p;
      }
    }
  }

  return NULL;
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
  if (!s) {
    return NULL;
  }

  struct StrBuf sb;
  if (sb_init(&sb, len + 1) != 0) {
    return NULL;
  }

  for (size_t i = 0; i < len; i++) {
    char c = s[i];
    if (c != '\\' || i + 1 >= len) {
      sb_append_char(&sb, c);
      continue;
    }

    char n = s[++i];
    switch (n) {
      case '"':
        sb_append_char(&sb, '"');
        break;
      case '\\':
        sb_append_char(&sb, '\\');
        break;
      case '/':
        sb_append_char(&sb, '/');
        break;
      case 'b':
        sb_append_char(&sb, '\b');
        break;
      case 'f':
        sb_append_char(&sb, '\f');
        break;
      case 'n':
        sb_append_char(&sb, '\n');
        break;
      case 'r':
        sb_append_char(&sb, '\r');
        break;
      case 't':
        sb_append_char(&sb, '\t');
        break;
      case 'u': {
        if (i + 4 >= len) {
          sb_append_char(&sb, 'u');
          break;
        }
        int h1 = hex_val(s[i + 1]);
        int h2 = hex_val(s[i + 2]);
        int h3 = hex_val(s[i + 3]);
        int h4 = hex_val(s[i + 4]);
        if (h1 < 0 || h2 < 0 || h3 < 0 || h4 < 0) {
          sb_append_char(&sb, 'u');
          break;
        }
        unsigned int cp = (unsigned int)((h1 << 12) | (h2 << 8) | (h3 << 4) | h4);
        sb_append_utf8(&sb, cp);
        i += 4;
        break;
      }
      default:
        sb_append_char(&sb, n);
        break;
    }
  }

  return sb.data;
}

static char *json_extract_string(const char *start, const char *end, const char *key) {
  if (!start || !end || !key) {
    return NULL;
  }

  size_t key_len = strlen(key);
  const char *p = start;

  while (p < end) {
    if (*p == '"' && (size_t)(end - p) > key_len + 2 &&
        strncmp(p + 1, key, key_len) == 0 && p[1 + key_len] == '"') {
      const char *q = p + 2 + key_len;
      while (q < end && *q != ':') {
        q++;
      }
      if (q >= end || *q != ':') {
        p = q;
        continue;
      }
      q++;
      while (q < end && isspace((unsigned char)*q)) {
        q++;
      }
      if (q >= end || *q != '"') {
        p = q;
        continue;
      }
      q++;
      const char *val_start = q;
      int esc = 0;
      for (; q < end; q++) {
        char c = *q;
        if (esc) {
          esc = 0;
          continue;
        }
        if (c == '\\') {
          esc = 1;
          continue;
        }
        if (c == '"') {
          break;
        }
      }
      if (q >= end) {
        return NULL;
      }
      size_t len = (size_t)(q - val_start);
      return json_unescape(val_start, len);
    }
    p++;
  }

  return NULL;
}

static int lang_matches(const char *code, const char *lang) {
  if (!code || !lang) {
    return 0;
  }
  size_t len = strlen(lang);
  return strncmp(code, lang, len) == 0;
}

static char *find_caption_track_base_url(const char *tracks, const char *lang, char **fallback) {
  if (!tracks) {
    return NULL;
  }

  const char *p = strchr(tracks, '[');
  if (!p) {
    return NULL;
  }

  p++;
  while (*p) {
    if (*p == '{') {
      const char *end = find_matching_brace(p);
      if (!end) {
        break;
      }

      char *base_url = json_extract_string(p, end + 1, "baseUrl");
      char *code = json_extract_string(p, end + 1, "languageCode");

      if (base_url && fallback && !*fallback) {
        *fallback = strdup(base_url);
      }

      if (base_url && code && lang_matches(code, lang)) {
        free(code);
        return base_url;
      }

      free(base_url);
      free(code);

      p = end + 1;
      continue;
    }
    if (*p == ']') {
      break;
    }
    p++;
  }

  return NULL;
}

static char *html_entity_decode(const char *s) {
  if (!s) {
    return NULL;
  }

  struct StrBuf sb;
  if (sb_init(&sb, strlen(s) + 1) != 0) {
    return NULL;
  }

  size_t len = strlen(s);
  for (size_t i = 0; i < len; i++) {
    if (s[i] != '&') {
      sb_append_char(&sb, s[i]);
      continue;
    }

    size_t semi = i + 1;
    while (semi < len && semi - i <= 12 && s[semi] != ';') {
      semi++;
    }

    if (semi >= len || s[semi] != ';') {
      sb_append_char(&sb, s[i]);
      continue;
    }

    size_t ent_len = semi - i - 1;
    if (ent_len == 0 || ent_len >= 16) {
      sb_append_char(&sb, s[i]);
      continue;
    }

    char ent[16];
    memcpy(ent, s + i + 1, ent_len);
    ent[ent_len] = '\0';

    if (strcmp(ent, "amp") == 0) {
      sb_append_char(&sb, '&');
    } else if (strcmp(ent, "quot") == 0) {
      sb_append_char(&sb, '"');
    } else if (strcmp(ent, "apos") == 0) {
      sb_append_char(&sb, '\'');
    } else if (strcmp(ent, "lt") == 0) {
      sb_append_char(&sb, '<');
    } else if (strcmp(ent, "gt") == 0) {
      sb_append_char(&sb, '>');
    } else if (ent[0] == '#') {
      unsigned int cp = 0;
      if (ent[1] == 'x' || ent[1] == 'X') {
        for (size_t k = 2; k < ent_len; k++) {
          int hv = hex_val(ent[k]);
          if (hv < 0) {
            cp = 0;
            break;
          }
          cp = (cp << 4) | (unsigned int)hv;
        }
      } else {
        for (size_t k = 1; k < ent_len; k++) {
          if (!isdigit((unsigned char)ent[k])) {
            cp = 0;
            break;
          }
          cp = (cp * 10) + (unsigned int)(ent[k] - '0');
        }
      }
      if (cp > 0) {
        sb_append_utf8(&sb, cp);
      }
    } else {
      sb_append_char(&sb, s[i]);
      continue;
    }

    i = semi;
  }

  return sb.data;
}

static char *strip_tags(const char *s) {
  if (!s) {
    return NULL;
  }

  struct StrBuf sb;
  if (sb_init(&sb, strlen(s) + 1) != 0) {
    return NULL;
  }

  int in_tag = 0;
  for (const char *p = s; *p; p++) {
    if (*p == '<') {
      in_tag = 1;
      continue;
    }
    if (*p == '>') {
      in_tag = 0;
      continue;
    }
    if (!in_tag) {
      sb_append_char(&sb, *p);
    }
  }

  return sb.data;
}

static char *collapse_whitespace(const char *s) {
  if (!s) {
    return NULL;
  }

  struct StrBuf sb;
  if (sb_init(&sb, strlen(s) + 1) != 0) {
    return NULL;
  }

  int in_space = 1;
  for (const char *p = s; *p; p++) {
    if (isspace((unsigned char)*p)) {
      if (!in_space) {
        sb_append_char(&sb, ' ');
        in_space = 1;
      }
    } else {
      sb_append_char(&sb, *p);
      in_space = 0;
    }
  }

  if (sb.len > 0 && sb.data[sb.len - 1] == ' ') {
    sb.data[sb.len - 1] = '\0';
    sb.len--;
  }

  return sb.data;
}

static char *extract_text_from_xml(const char *xml) {
  if (!xml) {
    return NULL;
  }

  struct StrBuf out;
  if (sb_init(&out, 1024) != 0) {
    return NULL;
  }

  const char *p = xml;
  while ((p = strstr(p, "<text")) != NULL) {
    const char *gt = strchr(p, '>');
    if (!gt) {
      break;
    }
    const char *end = strstr(gt, "</text>");
    if (!end) {
      break;
    }

    char *segment = dup_range(gt + 1, end);
    char *decoded = html_entity_decode(segment);
    char *stripped = strip_tags(decoded);

    if (stripped && stripped[0] != '\0') {
      if (out.len > 0) {
        sb_append_char(&out, ' ');
      }
      sb_append_str(&out, stripped);
    }

    free(segment);
    free(decoded);
    free(stripped);

    p = end + strlen("</text>");
  }

  char *collapsed = collapse_whitespace(out.data);
  sb_free(&out);
  return collapsed;
}

static void set_err(char **err_msg, const char *msg) {
  if (!err_msg || !msg) {
    return;
  }
  size_t len = strlen(msg);
  char *out = malloc(len + 1);
  if (!out) {
    return;
  }
  memcpy(out, msg, len + 1);
  *err_msg = out;
}

char *yt_fetch_transcript(const char *video_id, const char *lang, char **err_msg) {
  if (!video_id) {
    set_err(err_msg, "Missing video id.");
    return NULL;
  }

  char watch_url[512];
  snprintf(watch_url, sizeof(watch_url), "https://www.youtube.com/watch?v=%s", video_id);

  struct HttpResponse page = {0};
  if (http_get(watch_url, USER_AGENT, &page) != 0 || page.status >= 400) {
    http_response_free(&page);
    set_err(err_msg, "Failed to load YouTube page.");
    return NULL;
  }

  const char *tracks = strstr(page.data, "\"captionTracks\"");
  if (!tracks) {
    http_response_free(&page);
    set_err(err_msg, "No captions found for this video.");
    return NULL;
  }

  char *fallback = NULL;
  const char *desired_lang = lang ? lang : "en";
  char *base_url = find_caption_track_base_url(tracks, desired_lang, &fallback);
  if (!base_url && fallback) {
    base_url = fallback;
    fallback = NULL;
  }
  if (!base_url) {
    http_response_free(&page);
    set_err(err_msg, "No caption track was available.");
    return NULL;
  }

  struct HttpResponse captions = {0};
  if (http_get(base_url, USER_AGENT, &captions) != 0 || captions.status >= 400) {
    http_response_free(&page);
    http_response_free(&captions);
    free(base_url);
    set_err(err_msg, "Failed to fetch captions.");
    return NULL;
  }

  char *transcript = extract_text_from_xml(captions.data);

  http_response_free(&page);
  http_response_free(&captions);
  free(base_url);

  if (!transcript || transcript[0] == '\0') {
    free(transcript);
    set_err(err_msg, "Transcript was empty after parsing.");
    return NULL;
  }

  return transcript;
}
