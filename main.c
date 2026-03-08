#include <arpa/inet.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "content_type.h"
#include "header_table.h"
#include "server_http_context.h"
#include "server_request.h"
#include "server_response.h"
#include "utils.h"

#define PATH_MAX 4096

typedef void (*handler_fn)(const struct server_http_context* ctx);

void staticFilesHandler(const struct server_http_context* ctx);
void notFoundHandler(const struct server_http_context* ctx);
void methodNotAllowedHandler(const struct server_http_context* ctx);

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

    struct server_http_context* ctx = server_http_context_create();
    struct server_request_reader reader;
    server_request_reader_init(&reader, new_socket);

    struct server_request_parse_error parse_error = {
        .code = SERVER_REQUEST_PARSE_RESULT_OK, .offset = 0};
    enum server_request_read_result read_result =
        server_request_read_from_fd(&reader, ctx->request, &parse_error);

    ctx->response->fd = new_socket;
    ctx->response->status = RESPONSE_STATUS_NOT_FOUND;

    // Manual routing
    if (read_result == SERVER_REQUEST_READ_RESULT_CLOSED) {
      server_request_reader_destroy(&reader);
      server_http_context_destroy(ctx);
      close(new_socket);
      continue;
    }

    if (read_result != SERVER_REQUEST_READ_RESULT_OK) {
      server_response_send_status(ctx->response, RESPONSE_STATUS_BAD_REQUEST);
    } else {
      handler_fn handler;

      char fs_path[PATH_MAX];

      if (!resolve_request_path(www_dir, ctx->request->path, fs_path,
                                sizeof(fs_path))) {
        handler = notFoundHandler;
      } else {
        int fd = open(fs_path, O_RDONLY);
        if (fd == -1) {
          handler = notFoundHandler;
        } else {
          ctx->data = (const void*)fs_path;
          close(fd);
          handler = staticFilesHandler;
        }
      }

      handler(ctx);
    }

    server_request_reader_destroy(&reader);

    server_http_context_log(ctx);

    server_http_context_destroy(ctx);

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

void staticFilesHandler(const struct server_http_context* ctx) {
  const char* full_path = (const char*)ctx->data;

  server_response_send_file(ctx->response, full_path, NULL);
}

void notFoundHandler(const struct server_http_context* ctx) {
  server_response_send_status(ctx->response, RESPONSE_STATUS_NOT_FOUND);
}

void methodNotAllowedHandler(const struct server_http_context* ctx) {
  server_response_send_status(ctx->response,
                              RESPONSE_STATUS_METHOD_NOT_ALLOWED);
}
