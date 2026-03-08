#include "utils.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define REALLOC_RATIO 2
#define BUFFER_SIZE 1024
#define REQUEST_PATH_BUFFER_SIZE 4096
#define INDEX_FILE "index.html"

static bool contains_dotdot_segment(const char* p) {
  if (p == NULL) return true;

  const char* s = p;
  while (*s) {
    while (*s == '/') s++;

    const char* seg = s;
    while (*s && *s != '/') s++;

    size_t seg_len = (size_t)(s - seg);
    if (seg_len == 2 && seg[0] == '.' && seg[1] == '.') return true;
  }
  return false;
}

char* read_entire_file(const char* path, size_t* out_size) {
  assert(path != NULL);
  assert(out_size != NULL);

  *out_size = 0;

  int fd = open(path, O_RDONLY);
  if (fd == -1) return NULL;

  char* contents_buffer = NULL;
  size_t contents_buffer_capacity = 0;
  size_t contents_buffer_size = 0;
  char buff[BUFFER_SIZE];

  ssize_t bytes_read;
  while ((bytes_read = read(fd, buff, BUFFER_SIZE)) > 0) {
    size_t needed_size = contents_buffer_size + (size_t)bytes_read;

    if (contents_buffer_capacity < needed_size) {
      size_t new_capacity =
          contents_buffer_capacity ? contents_buffer_capacity : BUFFER_SIZE;
      while (new_capacity < needed_size) new_capacity *= REALLOC_RATIO;

      void* tmp = realloc(contents_buffer, new_capacity);
      if (!tmp) goto error;
      contents_buffer = tmp;
      contents_buffer_capacity = new_capacity;
    }

    memcpy(contents_buffer + contents_buffer_size, buff, (size_t)bytes_read);
    contents_buffer_size += (size_t)bytes_read;
  }

  if (bytes_read < 0) goto error;

  // Empty file
  if (contents_buffer == NULL) {
    contents_buffer = malloc(1);
    if (!contents_buffer) goto error;
  }

  close(fd);
  *out_size = contents_buffer_size;
  return contents_buffer;

error:
  free(contents_buffer);
  close(fd);
  return NULL;
}

bool resolve_request_path(const char* www_dir, const char* request_path,
                          char* fs_path, size_t fs_path_size) {
  if (!www_dir || !request_path || !fs_path || fs_path_size == 0) return false;
  if (www_dir[0] == '\0') return false;
  if (request_path[0] != '/') return false;
  if (contains_dotdot_segment(request_path)) return false;

  const char* web_path = request_path;
  char tmp[REQUEST_PATH_BUFFER_SIZE];

  if (strcmp(request_path, "/") == 0) {
    web_path = "/index.html";
  } else {
    size_t len = strlen(request_path);
    if (len > 0 && request_path[len - 1] == '/') {
      int w = snprintf(tmp, sizeof(tmp), "%s%s", request_path, INDEX_FILE);
      if (w < 0 || (size_t)w >= sizeof(tmp)) return false;
      web_path = tmp;
    }
  }

  size_t root_len = strlen(www_dir);
  bool root_ends_with_slash = (root_len > 0 && www_dir[root_len - 1] == '/');
  bool web_starts_with_slash = (web_path[0] == '/');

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
