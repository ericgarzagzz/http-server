#include "server_http_context.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct server_http_context* server_http_context_create() {
  struct server_http_context* ctx = malloc(sizeof(struct server_http_context));
  if (ctx == NULL) return NULL;

  memset(ctx, 0, sizeof(struct server_http_context));

  ctx->request = server_request_create();
  if (ctx->request == NULL) {
    free(ctx);
    return NULL;
  }

  ctx->response = server_response_create();
  if (ctx->response == NULL) {
    server_request_destroy(ctx->request);
    free(ctx);
    return NULL;
  }

  return ctx;
}

void server_http_context_destroy(struct server_http_context* ctx) {
  if (ctx == NULL) return;

  server_request_destroy(ctx->request);
  server_response_destroy(ctx->response);
  free(ctx);
}

void server_http_context_log(const struct server_http_context* ctx) {
  if (ctx == NULL) return;

  time_t now = time(NULL);
  struct tm* t = localtime(&now);
  char time_formatted[100];
  strftime(time_formatted, sizeof(time_formatted), "%Y-%m-%d %H:%M:%S", t);

  const char* method = ctx->request != NULL && ctx->request->method != NULL
                           ? ctx->request->method
                           : "-";
  const char* path = ctx->request != NULL && ctx->request->path != NULL
                         ? ctx->request->path
                         : "-";
  const char* http_version =
      ctx->request != NULL && ctx->request->http_version != NULL
          ? ctx->request->http_version
          : "-";
  int status = ctx->response != NULL ? ctx->response->status : 0;

  printf("%s \"%s %s %s\" %d\n", time_formatted, method, path, http_version,
         status);
}
