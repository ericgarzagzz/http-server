#ifndef SERVER_RESPONSE_H
#define SERVER_RESPONSE_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

#include "header_table.h"

enum server_response_status {
  RESPONSE_STATUS_OK = 200,
  RESPONSE_STATUS_NO_CONTENT = 204,
  RESPONSE_STATUS_BAD_REQUEST = 400,
  RESPONSE_STATUS_NOT_FOUND = 404,
  RESPONSE_STATUS_METHOD_NOT_ALLOWED = 405,
  RESPONSE_STATUS_INTERNAL_SERVER_ERROR = 500,
};

struct server_response {
  int fd;
  enum server_response_status status;
};

struct server_response* server_response_create();
void server_response_destroy(struct server_response* response);

ssize_t server_response_write_all(struct server_response* response,
                                  const void* data, size_t data_size);
const char* server_response_reason_phrase(
    enum server_response_status status_code);

bool server_response_send(struct server_response* response,
                          enum server_response_status status_code,
                          const struct header_table* headers, const void* body,
                          size_t body_size);

bool server_response_send_status(struct server_response* response,
                                 enum server_response_status status_code);

bool server_response_send_file(struct server_response* response,
                               const char* path, struct header_table* headers);

#endif /* SERVER_RESPONSE_H */
