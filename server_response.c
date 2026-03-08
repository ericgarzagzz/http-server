#include "server_response.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "content_type.h"
#include "utils.h"

struct send_headers_context {
  struct server_response* response;
  bool ok;
};

static void send_header_callback(const char* name, const char* value,
                                 void* user_data) {
  struct send_headers_context* ctx = user_data;
  if (ctx == NULL || !ctx->ok) return;

  char line[256];
  int n = snprintf(line, sizeof(line), "%s: %s\r\n", name, value);
  if (n < 0 || (size_t)n >= sizeof(line)) {
    ctx->ok = false;
    return;
  }

  if (server_response_write_all(ctx->response, line, (size_t)n) < 0) {
    ctx->ok = false;
  }
}

struct server_response* server_response_create() {
  struct server_response* response = malloc(sizeof(struct server_response));
  if (response == NULL) return NULL;
  memset(response, 0, sizeof(struct server_response));
  return response;
}

void server_response_destroy(struct server_response* response) {
  if (response == NULL) return;
  free(response);
}

ssize_t server_response_write_all(struct server_response* response,
                                  const void* data, size_t data_size) {
  if (response == NULL || data == NULL) return -1;

  const char* ptr = data;
  size_t total_written = 0;

  while (total_written < data_size) {
    ssize_t written =
        write(response->fd, ptr + total_written, data_size - total_written);
    if (written < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (written == 0) {
      return -1;
    }
    total_written += (size_t)written;
  }

  return (ssize_t)total_written;
}

const char* server_response_reason_phrase(
    enum server_response_status status_code) {
  switch (status_code) {
    case 200:
      return "OK";
    case 204:
      return "No Content";
    case 400:
      return "Bad Request";
    case 404:
      return "Not Found";
    case 405:
      return "Method Not Allowed";
    case 500:
      return "Internal Server Error";
    default:
      return "Unknown";
  }
}

bool server_response_send(struct server_response* response,
                          enum server_response_status status_code,
                          const struct header_table* headers, const void* body,
                          size_t body_size) {
  if (response == NULL) return false;

  const char* reason = server_response_reason_phrase(status_code);

  char line[256];
  int n =
      snprintf(line, sizeof(line), "HTTP/1.1 %d %s\r\n", status_code, reason);
  if (n < 0 || (size_t)n >= sizeof(line)) return false;
  if (server_response_write_all(response, line, (size_t)n) < 0) return false;

  n = snprintf(line, sizeof(line), "Content-Length: %zu\r\n",
               body ? body_size : 0);
  if (n < 0 || (size_t)n >= sizeof(line)) return false;
  if (server_response_write_all(response, line, (size_t)n) < 0) return false;

  if (headers != NULL) {
    struct send_headers_context ctx = {.response = response, .ok = true};
    header_table_foreach(headers, send_header_callback, &ctx);
    if (!ctx.ok) return false;
  }

  if (server_response_write_all(response, "\r\n", 2) < 0) return false;

  if (body != NULL && body_size > 0) {
    if (server_response_write_all(response, body, body_size) < 0) return false;
  }

  response->status = status_code;
  return true;
}

bool server_response_send_status(struct server_response* response,
                                 enum server_response_status status_code) {
  return server_response_send(response, status_code, NULL, NULL, 0);
}

bool server_response_send_file(struct server_response* response,
                               const char* path, struct header_table* headers) {
  assert(response != NULL);
  assert(path != NULL);

  bool result = false;

  size_t file_size = 0;
  char* file_contents = read_entire_file(path, &file_size);

  if (file_contents == NULL) {
    result = server_response_send_status(response,
                                         RESPONSE_STATUS_INTERNAL_SERVER_ERROR);
    free(file_contents);
    return result;
  } else if (file_size == 0) {
    result = server_response_send_status(response, RESPONSE_STATUS_NO_CONTENT);
    free(file_contents);
    return result;
  }

  if (headers == NULL) {
    headers = header_table_create();
  }

  const char* content_type = resolve_content_type(path, strlen(path));
  if (content_type != NULL) {
    header_table_add(headers, "Content-Type", content_type);
  }

  result = server_response_send(response, RESPONSE_STATUS_OK, headers,
                                file_contents, file_size);

  header_table_destroy(headers);
  free(file_contents);

  return result;
}
