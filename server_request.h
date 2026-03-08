#ifndef SERVER_REQUEST_H
#define SERVER_REQUEST_H

#include <stdbool.h>
#include <stddef.h>

#include "header_table.h"

enum server_request_parse_result {
  SERVER_REQUEST_PARSE_RESULT_OK = 0,
  SERVER_REQUEST_PARSE_RESULT_INCOMPLETE,
  SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE,
  SERVER_REQUEST_PARSE_RESULT_INVALID_HEADER,
  SERVER_REQUEST_PARSE_RESULT_INVALID_CONTENT_LENGTH,
  SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
};

enum server_request_read_result {
  SERVER_REQUEST_READ_RESULT_OK = 0,
  SERVER_REQUEST_READ_RESULT_CLOSED,
  SERVER_REQUEST_READ_RESULT_INCOMPLETE,
  SERVER_REQUEST_READ_RESULT_PARSE_ERROR,
  SERVER_REQUEST_READ_RESULT_IO_ERROR,
  SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY,
};

enum server_request_stage {
  SERVER_REQUEST_STAGE_REQUEST_LINE = 0,
  SERVER_REQUEST_STAGE_HEADERS,
  SERVER_REQUEST_STAGE_BODY,
  SERVER_REQUEST_STAGE_DONE,
};

struct server_request_parse_error {
  enum server_request_parse_result code;
  size_t offset;
};

struct server_request_reader {
  int fd;
  char* buffer;
  size_t buffer_size;
  size_t buffer_capacity;
  size_t cursor;
  enum server_request_stage stage;
  size_t expected_body_size;
};

struct server_request {
  char* method;
  char* path;
  char* http_version;
  struct header_table* headers;
  char* body;
  size_t body_size;
};

struct server_request* server_request_create();
void server_request_destroy(struct server_request* request);
void server_request_reset(struct server_request* request);
void server_request_print(const struct server_request* request);

void server_request_reader_init(struct server_request_reader* reader, int fd);
void server_request_reader_reset(struct server_request_reader* reader, int fd);
void server_request_reader_destroy(struct server_request_reader* reader);

enum server_request_read_result server_request_read_from_fd(
    struct server_request_reader* reader, struct server_request* request,
    struct server_request_parse_error* error);

#endif /* SERVER_REQUEST_H */
