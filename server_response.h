#ifndef SERVER_RESPONSE_H
#define SERVER_RESPONSE_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

#include "header_table.h"

struct server_response {
  int fd;
  int status;
};

struct server_response* server_response_create();
void server_response_destroy(struct server_response* response);

ssize_t server_response_write_all(struct server_response* response,
                                  const void* data, size_t data_size);
const char* server_response_reason_phrase(int status_code);

bool server_response_send(struct server_response* response, int status_code,
                          const struct header_table* headers, const void* body,
                          size_t body_size);

bool server_response_send_status(struct server_response* response,
                                 int status_code);

#endif /* SERVER_RESPONSE_H */
