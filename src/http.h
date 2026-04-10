#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>

struct HttpResponse {
  char *data;
  size_t size;
  long status;
};

int http_get(const char *url, const char *user_agent, struct HttpResponse *out);
void http_response_free(struct HttpResponse *res);

#endif
