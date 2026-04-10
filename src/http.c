#include "http.h"

#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

struct Memory {
  char *data;
  size_t size;
};

static size_t write_cb(void *contents, size_t size, size_t nmemb, void *userp) {
  size_t real_size = size * nmemb;
  struct Memory *mem = (struct Memory *)userp;

  char *ptr = realloc(mem->data, mem->size + real_size + 1);
  if (!ptr) {
    return 0;
  }

  mem->data = ptr;
  memcpy(&(mem->data[mem->size]), contents, real_size);
  mem->size += real_size;
  mem->data[mem->size] = '\0';

  return real_size;
}

int http_get(const char *url, const char *user_agent, struct HttpResponse *out) {
  if (!url || !out) {
    return 1;
  }

  static int curl_inited = 0;
  if (!curl_inited) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != 0) {
      return 1;
    }
    curl_inited = 1;
  }

  CURL *curl = curl_easy_init();
  if (!curl) {
    return 1;
  }

  struct Memory chunk;
  chunk.data = malloc(1);
  chunk.size = 0;

  curl_easy_setopt(curl, CURLOPT_URL, url);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent ? user_agent : "Mozilla/5.0");
  curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

  CURLcode res = curl_easy_perform(curl);
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

  curl_easy_cleanup(curl);

  if (res != CURLE_OK) {
    free(chunk.data);
    return 1;
  }

  out->data = chunk.data;
  out->size = chunk.size;
  out->status = status;

  return 0;
}

void http_response_free(struct HttpResponse *res) {
  if (!res) {
    return;
  }
  free(res->data);
  res->data = NULL;
  res->size = 0;
  res->status = 0;
}
