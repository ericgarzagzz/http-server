#ifndef SERVER_HTTP_CONTEXT_H
#define SERVER_HTTP_CONTEXT_H

#include "server_request.h"
#include "server_response.h"

struct server_http_context {
  struct server_request* request;
  struct server_response* response;
  const void* data;
};

struct server_http_context* server_http_context_create();
void server_http_context_destroy(struct server_http_context* ctx);
void server_http_context_log(const struct server_http_context* ctx);

#endif /* SERVER_HTTP_CONTEXT_H */
