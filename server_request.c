#include "server_request.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define REQUEST_READER_INITIAL_CAPACITY 1024
static enum server_request_read_result fail_read(
    struct server_request_parse_error* error,
    enum server_request_read_result code,
    enum server_request_parse_result parse_code, size_t offset) {
  if (error != NULL) {
    error->code = parse_code;
    error->offset = offset;
  }
  return code;
}

static enum server_request_parse_result fail_parse(
    struct server_request_parse_error* error,
    enum server_request_parse_result code, size_t offset) {
  if (error != NULL) {
    error->code = code;
    error->offset = offset;
  }
  return code;
}

static enum server_request_parse_result parse_request_line(
    const char* request_line, size_t request_line_size,
    struct server_request* request, size_t request_line_offset,
    struct server_request_parse_error* error) {
  if (request_line_size == 0) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE,
                      request_line_offset);
  }

  const char* method = request_line;
  const char* method_end = memchr(method, ' ', request_line_size);
  if (method_end == NULL || method_end == method) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE,
                      request_line_offset);
  }

  const char* path = method_end + 1;
  const char* path_end =
      memchr(path, ' ', request_line_size - (size_t)(path - request_line));
  if (path_end == NULL || path_end == path) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE,
                      request_line_offset + (size_t)(path - request_line));
  }

  const char* version = path_end + 1;
  size_t version_size = request_line_size - (size_t)(version - request_line);
  if (version_size == 0) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE,
                      request_line_offset + (size_t)(version - request_line));
  }

  size_t method_size = (size_t)(method_end - method);
  size_t path_size = (size_t)(path_end - path);

  request->method = strndup(method, method_size);
  if (request->method == NULL) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                      request_line_offset);
  }

  request->path = strndup(path, path_size);
  if (request->path == NULL) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                      request_line_offset + (size_t)(path - request_line));
  }

  request->http_version = strndup(version, version_size);
  if (request->http_version == NULL) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                      request_line_offset + (size_t)(version - request_line));
  }

  return SERVER_REQUEST_PARSE_RESULT_OK;
}

static enum server_request_parse_result parse_header_line(
    const char* header_line, size_t header_line_size,
    struct server_request* req, size_t line_offset,
    struct server_request_parse_error* error) {
  const char* name = header_line;
  const char* name_end = memchr(name, ':', header_line_size);
  if (name_end == NULL || name_end == name) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_INVALID_HEADER,
                      line_offset);
  }

  const char* value = name_end + 1;
  const char* header_line_end = header_line + header_line_size;
  while (value < header_line_end && *value == ' ') value++;

  size_t name_size = (size_t)(name_end - name);
  size_t value_size = (size_t)(header_line_end - value);

  char* header_name = strndup(name, name_size);
  if (header_name == NULL) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                      line_offset);
  }

  char* header_value = strndup(value, value_size);
  if (header_value == NULL) {
    free(header_name);
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                      line_offset + (size_t)(value - header_line));
  }

  header_table_add(req->headers, header_name, header_value);

  free(header_name);
  free(header_value);
  return SERVER_REQUEST_PARSE_RESULT_OK;
}

static enum server_request_parse_result parse_content_length(
    const struct server_request* request, size_t offset, size_t* out_length,
    struct server_request_parse_error* error) {
  const char* content_length =
      header_table_get(request->headers, "Content-Length");
  if (content_length == NULL) {
    *out_length = 0;
    return SERVER_REQUEST_PARSE_RESULT_OK;
  }

  errno = 0;
  char* content_length_end = NULL;
  long body_length = strtol(content_length, &content_length_end, 10);
  if (errno != 0 || content_length_end == content_length ||
      *content_length_end != '\0' || body_length < 0) {
    return fail_parse(error, SERVER_REQUEST_PARSE_RESULT_INVALID_CONTENT_LENGTH,
                      offset);
  }

  *out_length = (size_t)body_length;
  return SERVER_REQUEST_PARSE_RESULT_OK;
}

static enum server_request_read_result server_request_reader_fill(
    struct server_request_reader* reader) {
  if (reader == NULL) return SERVER_REQUEST_READ_RESULT_IO_ERROR;

  if (reader->cursor > 0) {
    size_t unread_size = reader->buffer_size - reader->cursor;
    if (unread_size > 0) {
      memmove(reader->buffer, reader->buffer + reader->cursor, unread_size);
    }
    reader->buffer_size = unread_size;
    reader->cursor = 0;
  }

  if (reader->buffer_capacity == reader->buffer_size) {
    size_t new_capacity = reader->buffer_capacity == 0
                              ? REQUEST_READER_INITIAL_CAPACITY
                              : reader->buffer_capacity * 2;
    char* new_buffer = realloc(reader->buffer, new_capacity);
    if (new_buffer == NULL) {
      return SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY;
    }
    reader->buffer = new_buffer;
    reader->buffer_capacity = new_capacity;
  }

  for (;;) {
    ssize_t bytes_read = read(reader->fd, reader->buffer + reader->buffer_size,
                              reader->buffer_capacity - reader->buffer_size);
    if (bytes_read > 0) {
      reader->buffer_size += (size_t)bytes_read;
      return SERVER_REQUEST_READ_RESULT_OK;
    }
    if (bytes_read == 0) {
      return SERVER_REQUEST_READ_RESULT_CLOSED;
    }
    if (errno == EINTR) continue;
    return SERVER_REQUEST_READ_RESULT_IO_ERROR;
  }
}

static enum server_request_read_result server_request_read_request_line(
    struct server_request_reader* reader, struct server_request* request,
    struct server_request_parse_error* error) {
  if (reader == NULL || request == NULL) {
    return fail_read(error, SERVER_REQUEST_READ_RESULT_PARSE_ERROR,
                     SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE, 0);
  }

  while (true) {
    const char* unread =
        reader->buffer == NULL ? NULL : reader->buffer + reader->cursor;
    size_t unread_size = reader->buffer_size - reader->cursor;
    const char* request_line_end =
        unread_size == 0 ? NULL : memmem(unread, unread_size, "\r\n", 2);
    if (request_line_end != NULL) {
      size_t request_line_size = (size_t)(request_line_end - unread);
      enum server_request_parse_result parse_result = parse_request_line(
          unread, request_line_size, request, reader->cursor, error);
      if (parse_result != SERVER_REQUEST_PARSE_RESULT_OK) {
        enum server_request_read_result read_result =
            parse_result == SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY
                ? SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY
                : SERVER_REQUEST_READ_RESULT_PARSE_ERROR;
        return fail_read(error, read_result, parse_result,
                         error == NULL ? reader->cursor : error->offset);
      }

      reader->cursor += request_line_size + 2;
      reader->stage = SERVER_REQUEST_STAGE_HEADERS;
      return SERVER_REQUEST_READ_RESULT_OK;
    }

    enum server_request_read_result fill_result =
        server_request_reader_fill(reader);
    if (fill_result == SERVER_REQUEST_READ_RESULT_OK) continue;
    if (fill_result == SERVER_REQUEST_READ_RESULT_CLOSED) {
      if (reader->buffer_size == 0) return SERVER_REQUEST_READ_RESULT_CLOSED;
      return fail_read(error, SERVER_REQUEST_READ_RESULT_INCOMPLETE,
                       SERVER_REQUEST_PARSE_RESULT_INCOMPLETE,
                       reader->buffer_size);
    }
    if (fill_result == SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY) {
      return fail_read(error, fill_result,
                       SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                       reader->buffer_size);
    }
    return fail_read(error, fill_result,
                     SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE,
                     reader->buffer_size);
  }
}

static enum server_request_read_result server_request_read_headers(
    struct server_request_reader* reader, struct server_request* request,
    struct server_request_parse_error* error) {
  if (reader == NULL || request == NULL) {
    return fail_read(error, SERVER_REQUEST_READ_RESULT_PARSE_ERROR,
                     SERVER_REQUEST_PARSE_RESULT_INVALID_HEADER, 0);
  }

  while (true) {
    const char* unread =
        reader->buffer == NULL ? NULL : reader->buffer + reader->cursor;
    size_t unread_size = reader->buffer_size - reader->cursor;
    const char* header_end =
        unread_size == 0 ? NULL : memmem(unread, unread_size, "\r\n", 2);
    if (header_end == NULL) {
      enum server_request_read_result fill_result =
          server_request_reader_fill(reader);
      if (fill_result == SERVER_REQUEST_READ_RESULT_OK) continue;
      if (fill_result == SERVER_REQUEST_READ_RESULT_CLOSED) {
        return fail_read(error, SERVER_REQUEST_READ_RESULT_INCOMPLETE,
                         SERVER_REQUEST_PARSE_RESULT_INCOMPLETE,
                         reader->buffer_size);
      }
      if (fill_result == SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY) {
        return fail_read(error, fill_result,
                         SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                         reader->buffer_size);
      }
      return fail_read(error, fill_result,
                       SERVER_REQUEST_PARSE_RESULT_INVALID_HEADER,
                       reader->buffer_size);
    }

    size_t header_size = (size_t)(header_end - unread);
    if (header_size == 0) {
      reader->cursor += 2;

      size_t body_size = 0;
      enum server_request_parse_result parse_result =
          parse_content_length(request, reader->cursor, &body_size, error);
      if (parse_result != SERVER_REQUEST_PARSE_RESULT_OK) {
        enum server_request_read_result read_result =
            parse_result == SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY
                ? SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY
                : SERVER_REQUEST_READ_RESULT_PARSE_ERROR;
        return fail_read(error, read_result, parse_result,
                         error == NULL ? reader->cursor : error->offset);
      }

      reader->expected_body_size = body_size;
      reader->stage = body_size == 0 ? SERVER_REQUEST_STAGE_DONE
                                     : SERVER_REQUEST_STAGE_BODY;
      return SERVER_REQUEST_READ_RESULT_OK;
    }

    enum server_request_parse_result parse_result =
        parse_header_line(unread, header_size, request, reader->cursor, error);
    if (parse_result != SERVER_REQUEST_PARSE_RESULT_OK) {
      enum server_request_read_result read_result =
          parse_result == SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY
              ? SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY
              : SERVER_REQUEST_READ_RESULT_PARSE_ERROR;
      return fail_read(error, read_result, parse_result,
                       error == NULL ? reader->cursor : error->offset);
    }

    reader->cursor += header_size + 2;
  }
}

static enum server_request_read_result server_request_read_body(
    struct server_request_reader* reader, struct server_request* request,
    struct server_request_parse_error* error) {
  if (reader == NULL || request == NULL) {
    return fail_read(error, SERVER_REQUEST_READ_RESULT_PARSE_ERROR,
                     SERVER_REQUEST_PARSE_RESULT_INCOMPLETE, 0);
  }

  while ((reader->buffer_size - reader->cursor) < reader->expected_body_size) {
    enum server_request_read_result fill_result =
        server_request_reader_fill(reader);
    if (fill_result == SERVER_REQUEST_READ_RESULT_OK) continue;
    if (fill_result == SERVER_REQUEST_READ_RESULT_CLOSED) {
      return fail_read(error, SERVER_REQUEST_READ_RESULT_INCOMPLETE,
                       SERVER_REQUEST_PARSE_RESULT_INCOMPLETE,
                       reader->buffer_size);
    }
    if (fill_result == SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY) {
      return fail_read(error, fill_result,
                       SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY,
                       reader->buffer_size);
    }
    return fail_read(error, fill_result, SERVER_REQUEST_PARSE_RESULT_INCOMPLETE,
                     reader->buffer_size);
  }

  request->body = malloc(reader->expected_body_size + 1);
  if (request->body == NULL) {
    return fail_read(error, SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY,
                     SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY, reader->cursor);
  }

  memcpy(request->body, reader->buffer + reader->cursor,
         reader->expected_body_size);
  request->body[reader->expected_body_size] = '\0';
  request->body_size = reader->expected_body_size;
  reader->cursor += reader->expected_body_size;
  reader->stage = SERVER_REQUEST_STAGE_DONE;
  return SERVER_REQUEST_READ_RESULT_OK;
}

struct server_request* server_request_create() {
  struct server_request* request = malloc(sizeof(struct server_request));
  if (request == NULL) return NULL;
  memset(request, 0, sizeof(struct server_request));
  request->headers = header_table_create();
  if (request->headers == NULL) {
    free(request);
    return NULL;
  }
  return request;
}

void server_request_destroy(struct server_request* request) {
  if (request == NULL) return;

  free(request->method);
  free(request->path);
  free(request->http_version);
  free(request->body);
  header_table_destroy(request->headers);
  free(request);
}

void server_request_reset(struct server_request* request) {
  if (request == NULL) return;

  free(request->method);
  free(request->path);
  free(request->http_version);
  free(request->body);

  request->method = NULL;
  request->path = NULL;
  request->http_version = NULL;
  request->body = NULL;
  request->body_size = 0;

  header_table_destroy(request->headers);
  request->headers = header_table_create();
}

void server_request_reader_init(struct server_request_reader* reader, int fd) {
  if (reader == NULL) return;

  memset(reader, 0, sizeof(struct server_request_reader));
  reader->fd = fd;
  reader->stage = SERVER_REQUEST_STAGE_REQUEST_LINE;
}

void server_request_reader_reset(struct server_request_reader* reader, int fd) {
  if (reader == NULL) return;

  free(reader->buffer);
  memset(reader, 0, sizeof(struct server_request_reader));
  reader->fd = fd;
  reader->stage = SERVER_REQUEST_STAGE_REQUEST_LINE;
}

void server_request_reader_destroy(struct server_request_reader* reader) {
  if (reader == NULL) return;

  free(reader->buffer);
  reader->buffer = NULL;
  reader->buffer_size = 0;
  reader->buffer_capacity = 0;
  reader->cursor = 0;
  reader->stage = SERVER_REQUEST_STAGE_REQUEST_LINE;
  reader->expected_body_size = 0;
}

void server_request_print(const struct server_request* request) {
  if (request == NULL) return;

  const char* method = request->method == NULL ? "-" : request->method;
  const char* path = request->path == NULL ? "-" : request->path;
  const char* http_version =
      request->http_version == NULL ? "-" : request->http_version;

  printf("%s %s %s\n", method, path, http_version);
  header_table_print(request->headers);
  if (request->body != NULL) {
    printf("Body (%zu bytes): %s\n", request->body_size, request->body);
  }
}

enum server_request_read_result server_request_read_from_fd(
    struct server_request_reader* reader, struct server_request* request,
    struct server_request_parse_error* error) {
  if (reader == NULL || request == NULL) {
    return fail_read(error, SERVER_REQUEST_READ_RESULT_PARSE_ERROR,
                     SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE, 0);
  }

  if (reader->stage == SERVER_REQUEST_STAGE_REQUEST_LINE &&
      reader->cursor == 0 && reader->buffer_size == 0) {
    server_request_reset(request);
    if (request->headers == NULL) {
      return fail_read(error, SERVER_REQUEST_READ_RESULT_OUT_OF_MEMORY,
                       SERVER_REQUEST_PARSE_RESULT_OUT_OF_MEMORY, 0);
    }
  }

  if (error != NULL) {
    error->code = SERVER_REQUEST_PARSE_RESULT_OK;
    error->offset = 0;
  }

  while (reader->stage != SERVER_REQUEST_STAGE_DONE) {
    enum server_request_read_result result;
    switch (reader->stage) {
      case SERVER_REQUEST_STAGE_REQUEST_LINE:
        result = server_request_read_request_line(reader, request, error);
        break;
      case SERVER_REQUEST_STAGE_HEADERS:
        result = server_request_read_headers(reader, request, error);
        break;
      case SERVER_REQUEST_STAGE_BODY:
        result = server_request_read_body(reader, request, error);
        break;
      case SERVER_REQUEST_STAGE_DONE:
        result = SERVER_REQUEST_READ_RESULT_OK;
        break;
      default:
        return fail_read(error, SERVER_REQUEST_READ_RESULT_PARSE_ERROR,
                         SERVER_REQUEST_PARSE_RESULT_INVALID_REQUEST_LINE, 0);
    }

    if (result != SERVER_REQUEST_READ_RESULT_OK) return result;
  }

  return SERVER_REQUEST_READ_RESULT_OK;
}
