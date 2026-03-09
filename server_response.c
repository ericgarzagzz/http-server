#include "server_response.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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

static bool server_response_write_status_line(
    struct server_response* response, enum server_response_status status_code) {
  if (response == NULL) return false;

  const char* reason = server_response_reason_phrase(status_code);

  char line[256];
  int n =
      snprintf(line, sizeof(line), "HTTP/1.1 %d %s\r\n", status_code, reason);
  if (n < 0 || (size_t)n >= sizeof(line)) return false;
  if (server_response_write_all(response, line, (size_t)n) < 0) return false;

  return true;
}

static bool server_response_write_content_length(
    struct server_response* response, size_t content_length) {
  char line[256];

  int n =
      snprintf(line, sizeof(line), "Content-Length: %zu\r\n", content_length);
  if (n < 0 || (size_t)n >= sizeof(line)) return false;
  if (server_response_write_all(response, line, (size_t)n) < 0) return false;

  return true;
}

static bool server_response_write_headers(struct server_response* response,
                                          const struct header_table* headers) {
  if (headers == NULL) return false;

  struct send_headers_context ctx = {.response = response, .ok = true};
  header_table_foreach(headers, send_header_callback, &ctx);
  if (!ctx.ok) return false;

  return true;
}

static bool server_response_write_head(struct server_response* response,
                                       enum server_response_status status_code,
                                       size_t content_length,
                                       const struct header_table* headers) {
  if (!server_response_write_status_line(response, status_code)) return false;
  if (!server_response_write_content_length(response, content_length))
    return false;
  if (headers != NULL) {
    if (!server_response_write_headers(response, headers)) return false;
  }
  if (server_response_write_all(response, "\r\n", 2) < 0) return false;

  return true;
}

static bool server_response_write_body(struct server_response* response,
                                       const void* body, size_t body_size) {
  return server_response_write_all(response, body, body_size) >= 0;
}

static bool server_response_write_body_from_fd(struct server_response* response,
                                               int body_fd) {
  char buffer[4096];

  for (;;) {
    ssize_t bytes_read = read(body_fd, buffer, sizeof(buffer));
    if (bytes_read > 0) {
      if (server_response_write_all(response, buffer, (size_t)bytes_read) < 0)
        return false;
      continue;
    }
    if (bytes_read == 0) return true;
    if (errno == EINTR) continue;
    return false;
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

  if (!server_response_write_head(response, status_code, body_size, headers))
    return false;

  if (!server_response_write_body(response, body, body_size)) return false;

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

  struct stat sb;

  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    return server_response_send_status(response,
                                       RESPONSE_STATUS_INTERNAL_SERVER_ERROR);
  }

  if (fstat(fd, &sb) < 0) {
    close(fd);
    return server_response_send_status(response,
                                       RESPONSE_STATUS_INTERNAL_SERVER_ERROR);
  }

  if (sb.st_size < 0 || (uintmax_t)sb.st_size > (uintmax_t)SIZE_MAX) {
    close(fd);
    return server_response_send_status(response,
                                       RESPONSE_STATUS_INTERNAL_SERVER_ERROR);
  }

  size_t file_size = (size_t)sb.st_size;

  if (file_size == 0) {
    close(fd);
    return server_response_send_status(response, RESPONSE_STATUS_NO_CONTENT);
  }

  bool destroy_headers = headers == NULL;
  if (headers == NULL) {
    headers = header_table_create();
    if (headers == NULL) {
      close(fd);
      return server_response_send_status(response,
                                         RESPONSE_STATUS_INTERNAL_SERVER_ERROR);
    }
  }

  const char* content_type = resolve_content_type(path, strlen(path));
  if (content_type != NULL) {
    header_table_add(headers, "Content-Type", content_type);
  }

  if (!server_response_write_head(response, RESPONSE_STATUS_OK, file_size,
                                  headers)) {
    close(fd);
    if (destroy_headers) {
      header_table_destroy(headers);
    }
    return false;
  }

  if (!server_response_write_body_from_fd(response, fd)) {
    close(fd);
    if (destroy_headers) {
      header_table_destroy(headers);
    }
    return false;
  }

  close(fd);
  if (destroy_headers) {
    header_table_destroy(headers);
  }

  response->status = RESPONSE_STATUS_OK;
  return true;
}
