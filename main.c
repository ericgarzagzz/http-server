#include <arpa/inet.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "header_table.h"

#define BUFFER_SIZE 1024

enum response_status {
  RESPONSE_STATUS_OK = 200,
  RESPONSE_STATUS_NOT_FOUND = 404,
  RESPONSE_STATUS_BAD_REQUEST = 400,
  RESPONSE_STATUS_METHOD_NOT_ALLOWED = 405,
};

struct server_request {
  char* method;
  char* path;
  char* http_version;
  struct header_table* headers;
  char* body;
};
struct server_request* server_request_create();
void server_request_destroy(struct server_request* r);
void server_request_print(struct server_request* r);

struct server_response {
  int fd;
  enum response_status status;
};

typedef void (*handler_fn)(const struct server_request*,
                           struct server_response*);

void invalidRequestHandler(const struct server_request* req
                           __attribute__((unused)),
                           struct server_response* res);
void homeHandler(const struct server_request* req __attribute__((unused)),
                 struct server_response* res);
void echoHandler(const struct server_request* req __attribute__((unused)),
                 struct server_response* res);
void notFoundHandler(const struct server_request* req __attribute__((unused)),
                     struct server_response* res);
void methodNotAllowedHandler(const struct server_request* req
                             __attribute__((unused)),
                             struct server_response* res);

bool parse_request(const char* request_buff, size_t request_buff_size,
                   struct server_request* request);
void parse_request_line(const char* request_line, size_t request_line_size,
                        struct server_request* request);
bool parse_request_header(char* request_header_line,
                          size_t request_header_line_size,
                          struct server_request* request);

int main() {
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);

  // Ignore TIME_WAIT and allow to rebind immediately after exiting the server
  int optval = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) <
      0) {
    perror("setsockopt(SO_REUSEADDR) failed");
  }

  struct sockaddr_in address;
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = inet_addr("127.0.0.1");
  address.sin_port = htons(8080);
  bind(server_fd, (struct sockaddr*)&address, sizeof(address));

  listen(server_fd, 3);

  printf("Server is running and listening on port 8080...\n");

  for (;;) {
    int addrlen = sizeof(address);
    int new_socket =
        accept(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen);

    if (new_socket < 0) {
      perror("Failed to accept connection");
      return -1;
    }

    size_t current_request_size = 0;
    int package_number = 0;
    char* full_request_buffer = NULL;

    char buffer[BUFFER_SIZE] = {0};
    size_t bytes_read;
    while ((bytes_read = read(new_socket, buffer, BUFFER_SIZE)) > 0) {
      package_number++;
      if (full_request_buffer == NULL) {
        full_request_buffer = malloc(BUFFER_SIZE);
      } else if ((current_request_size + bytes_read) > BUFFER_SIZE) {
        full_request_buffer =
            realloc(full_request_buffer, BUFFER_SIZE * package_number);
      }

      memcpy(full_request_buffer + current_request_size, buffer, bytes_read);
      current_request_size += bytes_read;

      if (bytes_read < BUFFER_SIZE) {
        full_request_buffer[current_request_size] = '\0';
        current_request_size += 1;
        break;
      }

      memset(buffer, 0, BUFFER_SIZE);
    }

    struct server_request* request = server_request_create();
    bool valid_request =
        parse_request(full_request_buffer, current_request_size, request);

    struct server_response res = {new_socket, RESPONSE_STATUS_NOT_FOUND};

    // Manual routing
    if (!valid_request) {
      char* response = "HTTP/1.1 400 Bad Request\r\n";
      write(new_socket, response, strlen(response));
      res.status = RESPONSE_STATUS_BAD_REQUEST;
    } else {
      handler_fn handler;

      if (strcmp(request->path, "/") == 0) {
        if (strcmp(request->method, "GET") == 0) {
          handler = homeHandler;
        } else {
          handler = methodNotAllowedHandler;
        }
      } else if (strcmp(request->path, "/echo") == 0) {
        if (strcmp(request->method, "POST") == 0) {
          handler = echoHandler;
        } else {
          handler = methodNotAllowedHandler;
        }
      } else {
        handler = notFoundHandler;
      }

      handler(request, &res);
    }

    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char time_formatted[100];
    strftime(time_formatted, sizeof(time_formatted), "%Y-%m-%d %H:%M:%S", t);

    printf("%s \"%s %s %s\" %d\n", time_formatted, request->method,
           request->path, request->http_version, res.status);

    server_request_destroy(request);
    free(full_request_buffer);

    close(new_socket);
  }

  close(server_fd);  // TODO: This is never reached, find a better way to
                     // terminate on infinite loop

  return 0;
}

struct server_request* server_request_create() {
  struct server_request* r = malloc(sizeof(struct server_request));
  memset(r, 0, sizeof(struct server_request));
  r->headers = header_table_create();
  return r;
}

void server_request_destroy(struct server_request* r) {
  if (r == NULL) return;

  free(r->method);
  free(r->path);
  free(r->http_version);
  free(r->body);
  header_table_destroy(r->headers);

  free(r);
}

void server_request_print(struct server_request* r) {
  printf("%s %s %s\n", r->method, r->path, r->http_version);
  header_table_print(r->headers);
  if (r->body != NULL) {
    printf("Body: %s\n", r->body);
  }
}

bool parse_request(const char* request_buff, size_t request_buff_size,
                   struct server_request* request) {
  char* request_line_end =
      (char*)memmem(request_buff, request_buff_size, "\r\n", 2);
  if (request_line_end == NULL) {
    return false;
  }
  size_t request_line_size = request_line_end - request_buff;

  parse_request_line(request_buff, request_line_size, request);

  char* start_headers = request_line_end + 2;  // Trailing \r\n
  char* end_headers =
      memmem(start_headers, request_buff_size - (start_headers - request_buff),
             "\r\n\r\n", 4);

  if (end_headers == NULL) {
    return false;
  }

  size_t headers_size = end_headers - start_headers;

  if (headers_size > 4) {  // \r\n\r\n
    char* current_header_start = start_headers;
    char* current_header_end = memmem(
        current_header_start,
        request_buff_size - (current_header_start - request_buff), "\r\n", 2);
    size_t current_header_size = current_header_end - current_header_start;

    while (current_header_end <= end_headers) {
      parse_request_header(current_header_start, current_header_size, request);

      current_header_start = current_header_end + 2;  // Trailing \r\n
      current_header_end = memmem(
          current_header_start,
          request_buff_size - (current_header_start - request_buff), "\r\n", 2);
      current_header_size = current_header_end - current_header_start;
    }
  }

  char* start_body = end_headers + 4;  // Trailing \r\n\r\n

  // NOTE: This is only compatible with HTTP/1.0
  // https://developer.mozilla.org/en-US/docs/Web/HTTP/Reference/Headers/Content-Length
  const char* content_length =
      header_table_get(request->headers, "Content-Length");
  if (content_length == NULL) {
    return true;
  }

  long body_length = atol(content_length);

  size_t max_body_length = request_buff_size - (start_body - request_buff);
  if ((size_t)body_length > max_body_length) {
    body_length = max_body_length;  // Just read as much info as the buffer has
  }

  if (body_length <= 0) {
    return true;
  }

  char* body = strndup(start_body, body_length);
  request->body = body;

  return true;
}

void parse_request_line(const char* request_line, size_t request_line_size,
                        struct server_request* request) {
  if (request_line_size <= 0) {
    return;
  }

  const char* method = request_line;
  const char* method_end = memchr(method, ' ', request_line_size);
  if (method_end == NULL) {
    return;
  }
  size_t method_size = method_end - method;
  if (method_size == 0) return;

  request->method = malloc(method_size + 1);
  if (request->method == NULL) return;
  memcpy(request->method, method, method_size);
  request->method[method_size] = '\0';

  const char* path = method_end + 1;
  const char* path_end =
      memchr(path, ' ', request_line_size - (path - request_line));
  if (path_end == NULL) {
    return;
  }
  size_t path_size = path_end - path;
  if (path_size == 0) return;

  request->path = malloc(path_size + 1);
  if (request->path == NULL) return;
  memcpy(request->path, path, path_size);
  request->path[path_size] = '\0';

  const char* version = path_end + 1;
  size_t version_size = request_line_size - (version - request_line);
  if (version_size == 0) return;

  request->http_version = malloc(version_size + 1);
  if (request->http_version == NULL) return;
  memcpy(request->http_version, version, version_size);
  request->http_version[version_size] = '\0';
}

bool parse_request_header(char* request_header_line,
                          size_t request_header_line_size,
                          struct server_request* request) {
  if (request_header_line == NULL) return false;

  // TODO: Remove leading and trailing spaces on name and value
  char* name = request_header_line;
  char* name_end = memchr(name, ':', request_header_line_size);
  if (name_end == NULL) return false;
  size_t name_size = name_end - name;
  if (name_size == 0) return false;

  char* value = name_end + 2;  // Trailing : and space
  size_t value_size = request_header_line_size - name_size - 2;

  char header_name[name_size + 1];
  char header_value[value_size + 1];

  memcpy(header_name, name, name_size);
  memcpy(header_value, value, value_size);

  header_name[name_size] = '\0';
  header_value[value_size] = '\0';

  // TODO: Is it wise to let hash table strdup name and value?
  header_table_add(request->headers, header_name, header_value);

  return true;
}

void homeHandler(const struct server_request* req __attribute__((unused)),
                 struct server_response* res) {
  char* response =
      "HTTP/1.1 200 OK\r\nContent-Type: "
      "text/html\r\n\r\n<html><head><title>Hello "
      "World</title></head><h1>Hello World Page</h1></html>";
  write(res->fd, response, strlen(response));
  res->status = RESPONSE_STATUS_OK;
}

void echoHandler(const struct server_request* req __attribute__((unused)),
                 struct server_response* res) {
  const char* request_content_type =
      header_table_get(req->headers, "Content-Type");
  char* content_type;
  if (request_content_type != NULL) {
    content_type = strdup(request_content_type);
  } else {
    content_type = "text/plain";
  }

  if (req->body == NULL) {
    dprintf(res->fd, "HTTP/1.1 200 OK\r\n");
  } else {
    dprintf(res->fd,
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %ld\r\n"
            "\r\n"
            "%s",
            content_type, strlen(req->body), req->body);
  }

  res->status = RESPONSE_STATUS_OK;

  if (request_content_type != NULL) {
    free(content_type);
  }
}

void notFoundHandler(const struct server_request* req __attribute__((unused)),
                     struct server_response* res) {
  char* response = "HTTP/1.1 404 Not Found\r\n";
  write(res->fd, response, strlen(response));
  res->status = RESPONSE_STATUS_NOT_FOUND;
}

void methodNotAllowedHandler(const struct server_request* req
                             __attribute__((unused)),
                             struct server_response* res) {
  // TODO: Send Allow header with allowed methods for the resource
  char* response = "HTTP/1.1 405 Method Not Allowed\r\n";
  write(res->fd, response, strlen(response));
  res->status = RESPONSE_STATUS_METHOD_NOT_ALLOWED;
}
