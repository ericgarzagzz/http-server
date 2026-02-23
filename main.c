#include "header_table.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

struct server_request
{
  char *method;
  char *path;
  char *http_version;
  struct header_table *headers;
};
struct server_request *server_request_create ();
void server_request_destroy (struct server_request *r);

void parse_request (char *request_buff, struct server_request *request);
void parse_request_line (char *request_line, struct server_request *request);
void parse_request_header (char *request_header_line,
                           struct server_request *request);

int
main ()
{
  printf ("Hello world!\n");

  int server_fd = socket (AF_INET, SOCK_STREAM, 0);

  // Ignore TIME_WAIT and allow to rebind immediately after exiting the server
  int optval = 1;
  if (setsockopt (server_fd, SOL_SOCKET, SO_REUSEADDR, &optval,
                  sizeof (optval))
      < 0)
    {
      perror ("setsockopt(SO_REUSEADDR) failed");
    }

  struct sockaddr_in address;
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = inet_addr ("127.0.0.1");
  address.sin_port = htons (8080);
  bind (server_fd, (struct sockaddr *)&address, sizeof (address));

  listen (server_fd, 3);

  printf ("Server is running and listening on port 8080...\n");

  int addrlen = sizeof (address);
  int new_socket
      = accept (server_fd, (struct sockaddr *)&address, (socklen_t *)&addrlen);

  if (new_socket < 0)
    {
      perror ("Failed to accept connection");
      return -1;
    }

  char buffer[1024] = { 0 };
  read (new_socket, buffer, 1024);

  struct server_request *request = server_request_create ();
  parse_request (buffer, request);

  header_table_print (request->headers);

  char *response = "HTTP/1.1 200 OK\r\nContent-Type: "
                   "text/html\r\n\r\n<html><head><title>Hello "
                   "World</title></head><h1>Hello World Page</h1></html>";
  write (new_socket, response, strlen (response));

  time_t now = time (NULL);
  struct tm *t = localtime (&now);
  char time_formatted[100];
  strftime (time_formatted, sizeof (time_formatted), "%Y-%m-%d %H:%M:%S", t);

  printf ("%s \"%s %s %s\" 200\n", time_formatted, request->method,
          request->path, request->http_version);

  server_request_destroy (request);

  close (new_socket);
  printf ("Connection closed.\n");

  close (server_fd);

  return 0;
}

struct server_request *
server_request_create ()
{
  struct server_request *r = malloc (sizeof (struct server_request));
  memset (r, 0, sizeof (struct server_request));
  r->headers = header_table_create ();
  return r;
}

void
server_request_destroy (struct server_request *r)
{
  if (r == NULL)
    return;

  free (r->method);
  free (r->path);
  free (r->http_version);
  header_table_destroy (r->headers);

  free (r);
}

void
parse_request (char *request_buff, struct server_request *request)
{
  char *original = strdup (request_buff);
  char *token;

  bool request_line_parsed = false;
  while ((token = strsep (&original, "\r\n")) != NULL)
    {
      if (!request_line_parsed)
        {
          parse_request_line (token, request);
          request_line_parsed = true;
          continue;
        }

      if (strcmp (token, "") == 0)
        {
          continue;
        }

      parse_request_header (token, request);
    }

  free (original);
}

void
parse_request_line (char *request_line, struct server_request *request)
{
  char *line_original = strdup (request_line);
  char *line_token;

  // TODO: Refactor
  int current_part = 0;
  while ((line_token = strsep (&line_original, " ")) != NULL)
    {
      if (current_part == 0)
        {
          request->method = strdup (line_token);
        }
      else if (current_part == 1)
        {
          request->path = strdup (line_token);
        }
      else if (current_part == 2)
        {
          request->http_version = strdup (line_token);
        }

      ++current_part;
    }
  free (line_original);
}

void
parse_request_header (char *request_header_line,
                      struct server_request *request)
{
  char *header_name;
  char *header_value;

  char *original;
  char *token, *rest;

  original = strdup (request_header_line);
  rest = original;

  while (token = strtok_r (rest, ":", &rest))
    {
      header_name = strdup (token);
      char *value = rest;
      if (value[0] == ' ')
        {
          value = &value[1];
        }
      header_value = strdup (value);
      break;
    }

  header_table_add (request->headers, header_name, header_value);
}
