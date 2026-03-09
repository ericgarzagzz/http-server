#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>
#include <stddef.h>

bool resolve_request_path(const char* www_dir, const char* request_path,
                          char* fs_path, size_t fs_path_size);

#endif /* UTILS_H */
