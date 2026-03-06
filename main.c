#include <arpa/inet.h>
#include <assert.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "content_type.h"
#include "header_table.h"
#include "utils.h"

#define BUFFER_SIZE 1024
#define STATIC_FILE_BUFFER_SIZE 1024

#define PATH_MAX 4096

#define INDEX_FILE "index.html"

enum response_status {
  RESPONSE_STATUS_OK = 200,
  RESPONSE_STATUS_NO_CONTENT = 204,
  RESPONSE_STATUS_BAD_REQUEST = 400,
  RESPONSE_STATUS_NOT_FOUND = 404,
  RESPONSE_STATUS_METHOD_NOT_ALLOWED = 405,
  RESPONSE_STATUS_INTERNAL_SERVER_ERROR = 500,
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
struct server_response* server_response_create();
void server_response_destroy(struct server_response* r);

struct server_http_context {
  struct server_request* request;
  struct server_response* response;
  const void* data;  // Arbitrary data to mimic middleware funcionality
};
struct server_http_context* server_http_context_create();
void server_http_context_destroy(struct server_http_context* ctx);

typedef void (*handler_fn)(const struct server_http_context* ctx);

void staticFilesHandler(const struct server_http_context* ctx);
void notFoundHandler(const struct server_http_context* ctx);
void methodNotAllowedHandler(const struct server_http_context* ctx);

bool parse_request(const char* request_buff, size_t request_buff_size,
                   struct server_request* request);
void parse_request_line(const char* request_line, size_t request_line_size,
                        struct server_request* request);
bool parse_request_header(char* request_header_line,
                          size_t request_header_line_size,
                          struct server_request* request);

bool resolve_request_path(const char* www_dir, const char* request_path,
                          char* fs_path, size_t fs_path_size);

int main(int argc, char** argv) {
  if (argc < 3) {
    goto exit_due_to_invalid_args;
  }

  if (strcmp(argv[1], "--dir") != 0 || strlen(argv[2]) <= 0) {
    goto exit_due_to_invalid_args;
  }

  char* www_dir = argv[2];

  // Request path should already come with leading slash
  if (www_dir[strlen(www_dir) - 1] == '/') {
    www_dir[strlen(www_dir) - 1] = '\0';
  }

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

    struct server_http_context* ctx = server_http_context_create();

    bool valid_request =
        parse_request(full_request_buffer, current_request_size, ctx->request);

    ctx->response->fd = new_socket;
    ctx->response->status = RESPONSE_STATUS_NOT_FOUND;

    // Manual routing
    if (!valid_request) {
      char* response = "HTTP/1.1 400 Bad Request\r\n";
      write(new_socket, response, strlen(response));
      ctx->response->status = RESPONSE_STATUS_BAD_REQUEST;
    } else {
      handler_fn handler;

      char fs_path[PATH_MAX];

      if (!resolve_request_path(www_dir, ctx->request->path, fs_path,
                                sizeof(fs_path))) {
        handler = notFoundHandler;
      }

      int fd = open(fs_path, O_RDONLY);
      if (fd == -1) {
        handler = notFoundHandler;
      } else {
        ctx->data = (const void*)fs_path;
        close(fd);
        handler = staticFilesHandler;
      }

      handler(ctx);
    }

    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char time_formatted[100];
    strftime(time_formatted, sizeof(time_formatted), "%Y-%m-%d %H:%M:%S", t);

    printf("%s \"%s %s %s\" %d\n", time_formatted, ctx->request->method,
           ctx->request->path, ctx->request->http_version,
           ctx->response->status);

    server_http_context_destroy(ctx);
    free(full_request_buffer);

    close(new_socket);
  }

  close(server_fd);  // TODO: This is never reached, find a better way to
                     // terminate on infinite loop

  return 0;

exit_due_to_invalid_args:
  fprintf(stderr,
          "The program needs --dir [WWW_DIR] to serve static files inside "
          "[WWW_DIR]\n");
  return -1;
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

struct server_response* server_response_create() {
  struct server_response* r = malloc(sizeof(struct server_response));
  memset(r, 0, sizeof(struct server_response));
  return r;
}

void server_response_destroy(struct server_response* r) {
  if (r == NULL) return;

  free(r);
}

struct server_http_context* server_http_context_create() {
  struct server_http_context* ctx = malloc(sizeof(struct server_http_context));
  memset(ctx, 0, sizeof(struct server_http_context));
  ctx->request = server_request_create();
  ctx->response = server_response_create();
  return ctx;
}

void server_http_context_destroy(struct server_http_context* ctx) {
  if (ctx == NULL) return;

  server_request_destroy(ctx->request);
  server_response_destroy(ctx->response);

  free(ctx);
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

void staticFilesHandler(const struct server_http_context* ctx) {
  const char* full_path = (const char*)ctx->data;

  size_t file_size = 0;
  char* file_contents = read_entire_file(full_path, &file_size);

  if (file_contents == NULL) {
    char* response = "HTTP/1.1 500 Internal Server Error\r\n";
    write(ctx->response->fd, response, strlen(response));
    ctx->response->status = RESPONSE_STATUS_INTERNAL_SERVER_ERROR;
    return;
  } else if (file_size == 0) {
    char* response = "HTTP/1.1 204 No Content\r\n";
    write(ctx->response->fd, response, strlen(response));
    ctx->response->status = RESPONSE_STATUS_NO_CONTENT;
    return;
  }

  const char* content_type = resolve_content_type(full_path, strlen(full_path));

  char* response =
      "HTTP/1.1 200 OK\r\nContent-Length: %d\r\nContent-Type: %s\r\n\r\n%*s";
  dprintf(ctx->response->fd, response, file_size, content_type, file_size,
          file_contents);
  ctx->response->status = RESPONSE_STATUS_OK;
}

void notFoundHandler(const struct server_http_context* ctx) {
  char* response = "HTTP/1.1 404 Not Found\r\n";
  write(ctx->response->fd, response, strlen(response));
  ctx->response->status = RESPONSE_STATUS_NOT_FOUND;
}

void methodNotAllowedHandler(const struct server_http_context* ctx) {
  // TODO: Send Allow header with allowed methods for the resource
  char* response = "HTTP/1.1 405 Method Not Allowed\r\n";
  write(ctx->response->fd, response, strlen(response));
  ctx->response->status = RESPONSE_STATUS_METHOD_NOT_ALLOWED;
}

static bool contains_dotdot_segment(const char* p) {
  if (!p) return true;

  // Treat the string as a sequence of segments separated by '/'
  const char* s = p;
  while (*s) {
    // skip repeated slashes
    while (*s == '/') s++;

    const char* seg = s;
    while (*s && *s != '/') s++;

    size_t seg_len = (size_t)(s - seg);
    if (seg_len == 2 && seg[0] == '.' && seg[1] == '.') return true;
  }
  return false;
}

bool resolve_request_path(const char* www_dir, const char* request_path,
                          char* fs_path, size_t fs_path_size) {
  if (!www_dir || !request_path || !fs_path || fs_path_size == 0) return false;
  if (www_dir[0] == '\0') return false;
  if (request_path[0] != '/')
    return false;  // HTTP origin-form paths should start with '/'
  if (contains_dotdot_segment(request_path)) return false;

  // Determine the "web path" we want under the root (without www_dir yet)
  // Rule: "/" -> "/index.html"
  const char* web_path = request_path;
  char tmp[4096];

  if (strcmp(request_path, "/") == 0) {
    web_path = "/index.html";
  } else {
    size_t len = strlen(request_path);
    if (len > 0 && request_path[len - 1] == '/') {
      // append "index.html" to the request_path
      int w = snprintf(tmp, sizeof(tmp), "%s%s", request_path, INDEX_FILE);
      if (w < 0 || (size_t)w >= sizeof(tmp)) return false;
      web_path = tmp;
    }
  }

  // Join: www_dir + "/" + web_path (but avoid double slashes)
  size_t root_len = strlen(www_dir);
  bool root_ends_with_slash = (root_len > 0 && www_dir[root_len - 1] == '/');
  bool web_starts_with_slash = (web_path[0] == '/');

  // We want exactly one slash between root and web_path
  // Example:
  //   www_dir="/var/www" + web_path="/test" -> "/var/www/test"
  //   www_dir="/var/www/" + web_path="/test" -> "/var/www/test"
  //   www_dir="/var/www" + web_path="test" (shouldn't happen here) ->
  //   "/var/www/test"
  const char* web_part = web_path;
  if (root_ends_with_slash && web_starts_with_slash) web_part = web_path + 1;

  int written;
  if (root_ends_with_slash || web_part[0] == '/') {
    written = snprintf(fs_path, fs_path_size, "%s%s", www_dir, web_part);
  } else {
    written = snprintf(fs_path, fs_path_size, "%s/%s", www_dir, web_part);
  }

  return written >= 0 && (size_t)written < fs_path_size;
}
