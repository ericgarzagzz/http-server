#include "utils.h"

#include <stdio.h>
#include <string.h>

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
